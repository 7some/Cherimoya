// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"

namespace Common::TasBenchmark {

/// Version of the saved benchmark report format.
inline constexpr u32 FormatVersion = 1;

/// Frame times over these thresholds (in microseconds) count as stutters.
inline constexpr u32 Stutter33Us = 33'400;
inline constexpr u32 Stutter50Us = 50'000;
inline constexpr u32 Stutter100Us = 100'000;

/// One memory reading taken while the benchmark ran. Zero means the value was unavailable.
struct MemorySample {
    u64 frame{};
    u64 ram_used{};
    u64 ram_limit{};
    u64 ram_available{};
    u64 guest_committed{};
    u64 vram_used{};
    u64 vram_budget{};
};

struct MemoryStats {
    u64 samples{};
    u64 ram_peak{};
    double ram_average{};
    u64 ram_limit{};
    u64 ram_available_low{};
    u64 guest_peak{};
    u64 vram_peak{};
    double vram_average{};
    u64 vram_budget{};
};

/// Pipeline, shader program and JIT activity counted during the benchmark.
struct PipelineCounts {
    u64 graphics_prebuilt{};
    u64 graphics_background{};
    u64 graphics_recorded{};
    u64 graphics_new{};
    u64 compute_prebuilt{};
    u64 compute_new{};
    u64 program_hit{};
    u64 program_miss{};
    u64 program_stale{};
    u64 driver_binary{};
    u64 driver_compiled{};
    u64 driver_rejected{};
    u64 jit_compile_ns{};
    u64 jit_blocks{};
    u64 jit_clears{};
    u64 jit_invalidated{};

    /// Graphics and compute pipelines that were not in the disk cache.
    [[nodiscard]] u64 NewPipelines() const {
        return graphics_new + compute_new;
    }
    /// Native programs lowered on this run because no record matched.
    [[nodiscard]] u64 ProgramLowerings() const {
        return program_miss + program_stale;
    }
    [[nodiscard]] u64 TotalBuilds() const {
        return NewPipelines() + ProgramLowerings() + driver_compiled;
    }
};

struct StallTotal {
    std::string name;
    u64 nanoseconds{};
};

struct Metadata {
    std::string game_title;
    std::string game_version;
    u64 program_id{};
    std::string build_fullname;
    std::string build_version;
    std::string scm_rev;
    std::string renderer;
    std::string gpu_vendor;
    std::string gpu_model;
    std::string gpu_driver;
    std::string platform;
    std::string created_utc;
    std::string tas_script;
    u64 tas_frames{};
    bool docked_mode{};
    double resolution_scale{1.0};
    int speed_limit_percent{100};
    u32 frame_rate_cap{};
    bool shader_precompilation{};
    std::string notes;
};

struct Stats {
    u64 frames{};
    double duration_s{};
    double average_fps{};
    double low_1pct_fps{};
    double low_0_1pct_fps{};
    double average_ms{};
    double median_ms{};
    double min_ms{};
    double p95_ms{};
    double p99_ms{};
    double max_ms{};
    u64 stutters_over_33ms{};
    u64 stutters_over_50ms{};
    u64 stutters_over_100ms{};
    double stutter_percent{};
};

struct Report {
    u32 version{FormatVersion};
    Metadata metadata;
    Stats stats;
    MemoryStats memory;
    PipelineCounts pipelines;
    /// Present-to-present intervals in microseconds, oldest first.
    std::vector<u32> frame_times_us;
    std::vector<MemorySample> memory_samples;
    /// Total stall time by FrameStats cause, only causes with time in them.
    std::vector<StallTotal> stalls;
};

[[nodiscard]] Stats ComputeStats(std::span<const u32> frame_times_us);
[[nodiscard]] MemoryStats ComputeMemoryStats(std::span<const MemorySample> samples);
/// Recomputes stats and memory summaries from the samples in the report.
void FillComputed(Report& report);

[[nodiscard]] std::string ToJson(const Report& report, int indent = 2);
[[nodiscard]] std::optional<Report> FromJson(std::string_view text,
                                             std::string* error = nullptr);

enum class Verdict {
    Better,
    Similar,
    Worse,
    Unknown,
};

struct MetricDelta {
    double baseline{};
    double current{};
    double delta{};
    double delta_percent{};
    Verdict verdict{Verdict::Unknown};
    const char* unit{""};
    bool higher_is_better{};
};

struct Comparison {
    bool has_baseline{};
    bool comparable{};
    std::string baseline_name;
    std::vector<std::string> notes;
    MetricDelta average_fps;
    MetricDelta low_1pct_fps;
    MetricDelta p99_ms;
    MetricDelta stutters_over_33ms;
    MetricDelta new_pipelines;
    MetricDelta program_lowerings;
    MetricDelta ram_peak;
    MetricDelta vram_peak;
    MetricDelta total_stall_ms;
};

/// Compares current against baseline. A change smaller than threshold_percent in the metric's
/// value (or between two zeros) is Similar.
[[nodiscard]] Comparison Compare(const Report& current, const Report& baseline,
                                 double threshold_percent = 3.0);

struct Recommendation {
    std::string title;
    std::string detail;
};

/// Suggestions for improving the measured run, including power/performance tuning hints.
[[nodiscard]] std::vector<Recommendation> Recommend(const Report& report);

/// Total stall time for a FrameStats cause name, 0 when absent.
[[nodiscard]] u64 StallNs(const Report& report, std::string_view name);
/// Total stall time over every cause, in milliseconds.
[[nodiscard]] double TotalStallMs(const Report& report);

} // namespace Common::TasBenchmark
