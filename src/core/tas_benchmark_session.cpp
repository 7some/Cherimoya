// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/tas_benchmark_session.h"

#include <algorithm>
#include <utility>

#include "common/memory_numbers.h"
#include "input_common/drivers/tas_input.h"
#include "video_core/nx2_stutter_trace.h"

namespace Core {

namespace {

constexpr u64 MemorySampleIntervalNs = 250'000'000;
constexpr u64 MaxFrameTimeUs = 3'600'000'000;

u64 Delta(u64 current, u64 start) {
    return current >= start ? current - start : 0;
}

template <size_t N>
std::array<u64, N> ReadAtomics(const std::array<std::atomic<u64>, N>& values) {
    std::array<u64, N> result{};
    for (size_t i = 0; i < N; ++i) {
        result[i] = values[i].load(std::memory_order_relaxed);
    }
    return result;
}

} // namespace

TasBenchmarkSession::TasBenchmarkSession(InputCommon::TasInput::Tas* tas_) : tas{tas_} {}

TasBenchmarkSession::~TasBenchmarkSession() {
    Cancel();
}

bool TasBenchmarkSession::Start(Common::TasBenchmark::Metadata metadata, u64 target) {
    {
        std::scoped_lock lock{mutex};
        if (active) {
            return false;
        }
        report = {};
        report.metadata = std::move(metadata);
        completion_target = target;
        active = true;
        capturing = true;
        completed = false;
        has_previous = false;
        previous_timestamp_ns = 0;
        last_memory_sample_ns = 0;
        previous_stalls.fill(0);
        accumulated_stalls.fill(0);
        pipeline_start = ReadPipelineSnapshot();
        pipeline_last = pipeline_start;
#ifdef LICHII_ENABLE_VTX_HLE
        observer_attached = true;
#else
        observer_attached = false;
#endif
    }
#ifdef LICHII_ENABLE_VTX_HLE
    Common::FrameStats::SetPresentObserver(this);
#endif
    return true;
}

void TasBenchmarkSession::DetachObserver() {
    bool attached = false;
    {
        std::scoped_lock lock{mutex};
        attached = std::exchange(observer_attached, false);
    }
#ifdef LICHII_ENABLE_VTX_HLE
    if (attached) {
        Common::FrameStats::SetPresentObserver(nullptr);
    }
#else
    static_cast<void>(attached);
#endif
}

void TasBenchmarkSession::Cancel() {
    {
        std::scoped_lock lock{mutex};
        active = false;
        capturing = false;
        completed = false;
    }
    DetachObserver();
    std::scoped_lock lock{mutex};
    report = {};
}

Common::TasBenchmark::Report TasBenchmarkSession::Finish() {
    {
        std::scoped_lock lock{mutex};
        if (!active) {
            return report;
        }
        active = false;
        capturing = false;
    }
    DetachObserver();
    std::scoped_lock lock{mutex};
    FinalizeReportLocked();
    return report;
}

bool TasBenchmarkSession::IsActive() const {
    std::scoped_lock lock{mutex};
    return active;
}

bool TasBenchmarkSession::Completed() const {
    std::scoped_lock lock{mutex};
    return completed;
}

u64 TasBenchmarkSession::CapturedFrames() const {
    std::scoped_lock lock{mutex};
    return report.frame_times_us.size();
}

u64 TasBenchmarkSession::CompletionTarget() const {
    std::scoped_lock lock{mutex};
    return completion_target;
}

void TasBenchmarkSession::OnPresent(const Common::FrameStats::PresentSample& sample) {
    std::scoped_lock lock{mutex};
    if (!active || !capturing) {
        return;
    }
    if (tas != nullptr && completion_target != 0 &&
        tas->BenchmarkCompletionCount() >= completion_target) {
        completed = true;
        capturing = false;
        return;
    }

    pipeline_last = ReadPipelineSnapshot();

    if (!has_previous) {
        previous_timestamp_ns = sample.timestamp_ns;
        previous_stalls = sample.stalls;
        has_previous = true;
        report.memory_samples.push_back(SampleMemory(0));
        last_memory_sample_ns = sample.timestamp_ns;
        return;
    }

    if (sample.timestamp_ns > previous_timestamp_ns) {
        const u64 interval_ns = sample.timestamp_ns - previous_timestamp_ns;
        previous_timestamp_ns = sample.timestamp_ns;
        const u64 interval_us = std::clamp<u64>(interval_ns / 1000, 1, MaxFrameTimeUs);
        report.frame_times_us.push_back(static_cast<u32>(interval_us));
    }
    for (size_t i = 0; i < CauseCount; ++i) {
        const u64 total = sample.stalls[i];
        if (total >= previous_stalls[i]) {
            accumulated_stalls[i] += total - previous_stalls[i];
        }
        previous_stalls[i] = total;
    }

    const u64 frame = report.frame_times_us.size();
    if (sample.timestamp_ns >= last_memory_sample_ns &&
        sample.timestamp_ns - last_memory_sample_ns >= MemorySampleIntervalNs) {
        report.memory_samples.push_back(SampleMemory(frame));
        last_memory_sample_ns = sample.timestamp_ns;
    }
}

TasBenchmarkSession::PipelineSnapshot TasBenchmarkSession::ReadPipelineSnapshot() {
    PipelineSnapshot snapshot;
    snapshot.lookups = ReadAtomics(VideoCommon::StutterTrace::g_totals.lookups);
    snapshot.driver_builds = ReadAtomics(VideoCommon::StutterTrace::g_totals.driver_builds);
    snapshot.jit_compile_ns =
        VideoCommon::StutterTrace::g_totals.jit_compile_ns.load(std::memory_order_relaxed);
    snapshot.jit_blocks =
        VideoCommon::StutterTrace::g_totals.jit_blocks.load(std::memory_order_relaxed);
    snapshot.jit_clears =
        VideoCommon::StutterTrace::g_totals.jit_clears.load(std::memory_order_relaxed);
    snapshot.jit_invalidated =
        VideoCommon::StutterTrace::g_totals.jit_invalidated.load(std::memory_order_relaxed);
    return snapshot;
}

Common::TasBenchmark::MemorySample TasBenchmarkSession::SampleMemory(u64 frame) const {
    const Common::MemoryNumbers::Numbers numbers = Common::MemoryNumbers::Now();
    Common::TasBenchmark::MemorySample sample;
    sample.frame = frame;
    sample.ram_used = numbers.pc_lichii.value_or(0);
    sample.ram_limit = numbers.pc_limit.value_or(0);
    sample.ram_available = numbers.pc_left.value_or(0);
    sample.guest_committed = numbers.guest_memory_committed.value_or(0);
    sample.vram_used = numbers.graphics_used.value_or(0);
    sample.vram_budget = numbers.graphics_available.value_or(0);
    return sample;
}

void TasBenchmarkSession::FinalizeReportLocked() {
    using namespace Common::TasBenchmark;
    report.version = FormatVersion;
    report.stalls.clear();
    for (size_t i = 0; i < CauseCount; ++i) {
        if (accumulated_stalls[i] == 0) {
            continue;
        }
        report.stalls.push_back({Common::FrameStats::CauseNames[i], accumulated_stalls[i]});
    }
    std::stable_sort(report.stalls.begin(), report.stalls.end(),
                     [](const StallTotal& a, const StallTotal& b) {
                         return a.nanoseconds > b.nanoseconds;
                     });

    using Lookup = VideoCommon::StutterTrace::Lookup;
    using DriverBuild = VideoCommon::StutterTrace::DriverBuild;
    const auto lookup_delta = [this](Lookup lookup) {
        const size_t index = static_cast<size_t>(lookup);
        return Delta(pipeline_last.lookups[index], pipeline_start.lookups[index]);
    };
    const auto driver_delta = [this](DriverBuild build) {
        const size_t index = static_cast<size_t>(build);
        return Delta(pipeline_last.driver_builds[index], pipeline_start.driver_builds[index]);
    };
    PipelineCounts& pipelines = report.pipelines;
    pipelines = {};
    pipelines.graphics_prebuilt = lookup_delta(Lookup::GraphicsPrebuilt);
    pipelines.graphics_background = lookup_delta(Lookup::GraphicsBackground);
    pipelines.graphics_recorded = lookup_delta(Lookup::GraphicsRecorded);
    pipelines.graphics_new = lookup_delta(Lookup::GraphicsNew);
    pipelines.compute_prebuilt = lookup_delta(Lookup::ComputePrebuilt);
    pipelines.compute_new = lookup_delta(Lookup::ComputeNew);
    pipelines.program_hit = lookup_delta(Lookup::ProgramHit);
    pipelines.program_miss = lookup_delta(Lookup::ProgramMiss);
    pipelines.program_stale = lookup_delta(Lookup::ProgramStale);
    pipelines.driver_binary = driver_delta(DriverBuild::Binary);
    pipelines.driver_compiled = driver_delta(DriverBuild::Compiled);
    pipelines.driver_rejected = driver_delta(DriverBuild::Rejected);
    pipelines.jit_compile_ns = Delta(pipeline_last.jit_compile_ns, pipeline_start.jit_compile_ns);
    pipelines.jit_blocks = Delta(pipeline_last.jit_blocks, pipeline_start.jit_blocks);
    pipelines.jit_clears = Delta(pipeline_last.jit_clears, pipeline_start.jit_clears);
    pipelines.jit_invalidated =
        Delta(pipeline_last.jit_invalidated, pipeline_start.jit_invalidated);

    FillComputed(report);
}

} // namespace Core
