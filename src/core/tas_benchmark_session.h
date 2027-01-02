// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <mutex>

#include "common/frame_stats.h"
#include "common/tas_benchmark.h"
#include "video_core/nx2_stutter_trace.h"

namespace InputCommon::TasInput {
class Tas;
}

namespace Core {

/// Captures a TAS benchmark run from presented frames, always-on stall counters, memory
/// snapshots and renderer/JIT build counters. OnPresent runs on the presenting thread; Start,
/// Cancel, Finish and the status queries run on the UI thread.
class TasBenchmarkSession final : public Common::FrameStats::PresentObserver {
public:
    explicit TasBenchmarkSession(InputCommon::TasInput::Tas* tas = nullptr);
    ~TasBenchmarkSession() override;

    TasBenchmarkSession(const TasBenchmarkSession&) = delete;
    TasBenchmarkSession& operator=(const TasBenchmarkSession&) = delete;

    /// Starts a new capture. completion_target is the value Tas::BenchmarkCompletionCount()
    /// reaches when the script ends; 0 means the caller will decide when to finish.
    bool Start(Common::TasBenchmark::Metadata metadata, u64 completion_target = 0);

    /// Stops without producing a report.
    void Cancel();

    /// Stops capturing and returns the finished report.
    [[nodiscard]] Common::TasBenchmark::Report Finish();

    [[nodiscard]] bool IsActive() const;
    [[nodiscard]] bool Completed() const;
    [[nodiscard]] u64 CapturedFrames() const;
    [[nodiscard]] u64 CompletionTarget() const;

    void OnPresent(const Common::FrameStats::PresentSample& sample) override;

private:
    static constexpr size_t CauseCount = static_cast<size_t>(Common::FrameStats::Cause::Count);

    struct PipelineSnapshot {
        std::array<u64, VideoCommon::StutterTrace::LookupCount> lookups{};
        std::array<u64, VideoCommon::StutterTrace::DriverBuildCount> driver_builds{};
        u64 jit_compile_ns{};
        u64 jit_blocks{};
        u64 jit_clears{};
        u64 jit_invalidated{};
    };

    [[nodiscard]] static PipelineSnapshot ReadPipelineSnapshot();
    [[nodiscard]] Common::TasBenchmark::MemorySample SampleMemory(u64 frame) const;
    void DetachObserver();
    void FinalizeReportLocked();

    mutable std::mutex mutex;
    InputCommon::TasInput::Tas* tas{};
    u64 completion_target{};
    bool active{};
    bool capturing{};
    bool completed{};
    bool observer_attached{};
    bool has_previous{};
    u64 previous_timestamp_ns{};
    u64 last_memory_sample_ns{};
    std::array<u64, CauseCount> previous_stalls{};
    std::array<u64, CauseCount> accumulated_stalls{};
    PipelineSnapshot pipeline_start{};
    PipelineSnapshot pipeline_last{};
    Common::TasBenchmark::Report report;
};

} // namespace Core
