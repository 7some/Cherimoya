// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/tas_benchmark.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <string>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

namespace Common::TasBenchmark {

namespace {

using json = nlohmann::json;

constexpr char FormatName[] = "cherimoya-tas-benchmark";

double PercentileMs(const std::vector<u64>& sorted_us, double fraction) {
    if (sorted_us.empty()) {
        return 0.0;
    }
    const double index = fraction * static_cast<double>(sorted_us.size() - 1);
    const size_t low = static_cast<size_t>(index);
    const size_t high = (std::min)(low + 1, sorted_us.size() - 1);
    const double value = static_cast<double>(sorted_us[low]) +
                         (static_cast<double>(sorted_us[high]) -
                          static_cast<double>(sorted_us[low])) *
                             (index - static_cast<double>(low));
    return value / 1000.0;
}

double LowFps(const std::vector<u64>& sorted_us, size_t count) {
    if (sorted_us.empty() || count == 0) {
        return 0.0;
    }
    count = (std::min)(count, sorted_us.size());
    const auto begin = sorted_us.end() - static_cast<std::ptrdiff_t>(count);
    double sum = 0.0;
    for (auto it = begin; it != sorted_us.end(); ++it) {
        sum += static_cast<double>(*it);
    }
    const double average_us = sum / static_cast<double>(count);
    return average_us > 0.0 ? 1'000'000.0 / average_us : 0.0;
}

std::string GetString(const json& object, const char* key) {
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

u64 GetU64(const json& object, const char* key, u64 fallback = 0) {
    const auto it = object.find(key);
    if (it == object.end()) {
        return fallback;
    }
    if (it->is_number_unsigned()) {
        return it->get<u64>();
    }
    if (it->is_number_integer()) {
        const s64 value = it->get<s64>();
        return value >= 0 ? static_cast<u64>(value) : fallback;
    }
    return fallback;
}

double GetDouble(const json& object, const char* key, double fallback = 0.0) {
    const auto it = object.find(key);
    return it != object.end() && it->is_number() ? it->get<double>() : fallback;
}

bool GetBool(const json& object, const char* key, bool fallback = false) {
    const auto it = object.find(key);
    return it != object.end() && it->is_boolean() ? it->get<bool>() : fallback;
}

MetricDelta MakeDelta(double baseline, double current, bool higher_is_better, double threshold,
                      const char* unit) {
    MetricDelta result;
    result.baseline = baseline;
    result.current = current;
    result.delta = current - baseline;
    if (baseline == 0.0) {
        result.delta_percent = current == 0.0 ? 0.0 : (current > 0.0 ? 100.0 : -100.0);
    } else {
        result.delta_percent = result.delta / baseline * 100.0;
    }
    result.higher_is_better = higher_is_better;
    result.unit = unit;
    const bool better = higher_is_better ? result.delta > 0.0 : result.delta < 0.0;
    const bool worse = higher_is_better ? result.delta < 0.0 : result.delta > 0.0;
    const bool significant =
        baseline == 0.0 ? current != 0.0 : std::abs(result.delta_percent) >= threshold;
    if (!significant || (!better && !worse)) {
        result.verdict = Verdict::Similar;
    } else {
        result.verdict = better ? Verdict::Better : Verdict::Worse;
    }
    return result;
}

void AddNoteIfDifferent(std::vector<std::string>& notes, bool& comparable, const char* what,
                        const std::string& baseline, const std::string& current) {
    if (!baseline.empty() && !current.empty() && baseline != current) {
        notes.push_back(fmt::format("{} differs: baseline {}, current {}", what, baseline, current));
        comparable = false;
    }
}

} // namespace

Stats ComputeStats(std::span<const u32> frame_times_us) {
    Stats stats;
    stats.frames = frame_times_us.size();
    if (frame_times_us.empty()) {
        return stats;
    }
    std::vector<u64> sorted;
    sorted.reserve(frame_times_us.size());
    double sum_us = 0.0;
    for (const u32 frame : frame_times_us) {
        sorted.push_back(frame);
        sum_us += static_cast<double>(frame);
        stats.stutters_over_33ms += frame > Stutter33Us;
        stats.stutters_over_50ms += frame > Stutter50Us;
        stats.stutters_over_100ms += frame > Stutter100Us;
    }
    std::sort(sorted.begin(), sorted.end());
    const double mean_us = sum_us / static_cast<double>(frame_times_us.size());
    stats.duration_s = sum_us / 1'000'000.0;
    stats.average_ms = mean_us / 1000.0;
    stats.average_fps = mean_us > 0.0 ? 1'000'000.0 / mean_us : 0.0;
    stats.low_1pct_fps = LowFps(sorted, std::max<size_t>(1, frame_times_us.size() / 100));
    stats.low_0_1pct_fps = LowFps(sorted, std::max<size_t>(1, frame_times_us.size() / 1000));
    stats.min_ms = static_cast<double>(sorted.front()) / 1000.0;
    stats.median_ms = PercentileMs(sorted, 0.50);
    stats.p95_ms = PercentileMs(sorted, 0.95);
    stats.p99_ms = PercentileMs(sorted, 0.99);
    stats.max_ms = static_cast<double>(sorted.back()) / 1000.0;
    stats.stutter_percent =
        static_cast<double>(stats.stutters_over_33ms) / static_cast<double>(stats.frames) * 100.0;
    return stats;
}

MemoryStats ComputeMemoryStats(std::span<const MemorySample> samples) {
    MemoryStats stats;
    stats.samples = samples.size();
    u64 ram_count = 0;
    u64 vram_count = 0;
    double ram_sum = 0.0;
    double vram_sum = 0.0;
    bool have_available = false;
    for (const MemorySample& sample : samples) {
        if (sample.ram_used != 0) {
            stats.ram_peak = (std::max)(stats.ram_peak, sample.ram_used);
            ram_sum += static_cast<double>(sample.ram_used);
            ++ram_count;
        }
        if (sample.ram_limit != 0) {
            stats.ram_limit = (std::max)(stats.ram_limit, sample.ram_limit);
        }
        if (sample.ram_available != 0) {
            stats.ram_available_low = !have_available
                                          ? sample.ram_available
                                          : (std::min)(stats.ram_available_low, sample.ram_available);
            have_available = true;
        }
        if (sample.guest_committed != 0) {
            stats.guest_peak = (std::max)(stats.guest_peak, sample.guest_committed);
        }
        if (sample.vram_used != 0) {
            stats.vram_peak = (std::max)(stats.vram_peak, sample.vram_used);
            vram_sum += static_cast<double>(sample.vram_used);
            ++vram_count;
        }
        if (sample.vram_budget != 0) {
            stats.vram_budget = (std::max)(stats.vram_budget, sample.vram_budget);
        }
    }
    stats.ram_average = ram_count != 0 ? ram_sum / static_cast<double>(ram_count) : 0.0;
    stats.vram_average = vram_count != 0 ? vram_sum / static_cast<double>(vram_count) : 0.0;
    return stats;
}

void FillComputed(Report& report) {
    report.stats = ComputeStats(report.frame_times_us);
    report.memory = ComputeMemoryStats(report.memory_samples);
}

std::string ToJson(const Report& report, int indent) {
    json metadata{
        {"game_title", report.metadata.game_title},
        {"game_version", report.metadata.game_version},
        {"program_id", report.metadata.program_id},
        {"build_fullname", report.metadata.build_fullname},
        {"build_version", report.metadata.build_version},
        {"scm_rev", report.metadata.scm_rev},
        {"renderer", report.metadata.renderer},
        {"gpu_vendor", report.metadata.gpu_vendor},
        {"gpu_model", report.metadata.gpu_model},
        {"gpu_driver", report.metadata.gpu_driver},
        {"platform", report.metadata.platform},
        {"created_utc", report.metadata.created_utc},
        {"tas_script", report.metadata.tas_script},
        {"tas_frames", report.metadata.tas_frames},
        {"docked_mode", report.metadata.docked_mode},
        {"resolution_scale", report.metadata.resolution_scale},
        {"speed_limit_percent", report.metadata.speed_limit_percent},
        {"frame_rate_cap", report.metadata.frame_rate_cap},
        {"shader_precompilation", report.metadata.shader_precompilation},
        {"notes", report.metadata.notes},
    };
    json stats{
        {"frames", report.stats.frames},
        {"duration_s", report.stats.duration_s},
        {"average_fps", report.stats.average_fps},
        {"low_1pct_fps", report.stats.low_1pct_fps},
        {"low_0_1pct_fps", report.stats.low_0_1pct_fps},
        {"average_ms", report.stats.average_ms},
        {"median_ms", report.stats.median_ms},
        {"min_ms", report.stats.min_ms},
        {"p95_ms", report.stats.p95_ms},
        {"p99_ms", report.stats.p99_ms},
        {"max_ms", report.stats.max_ms},
        {"stutters_over_33ms", report.stats.stutters_over_33ms},
        {"stutters_over_50ms", report.stats.stutters_over_50ms},
        {"stutters_over_100ms", report.stats.stutters_over_100ms},
        {"stutter_percent", report.stats.stutter_percent},
    };
    json memory{
        {"samples", report.memory.samples},
        {"ram_peak", report.memory.ram_peak},
        {"ram_average", report.memory.ram_average},
        {"ram_limit", report.memory.ram_limit},
        {"ram_available_low", report.memory.ram_available_low},
        {"guest_peak", report.memory.guest_peak},
        {"vram_peak", report.memory.vram_peak},
        {"vram_average", report.memory.vram_average},
        {"vram_budget", report.memory.vram_budget},
    };
    const PipelineCounts& p = report.pipelines;
    json pipelines{
        {"graphics_prebuilt", p.graphics_prebuilt},
        {"graphics_background", p.graphics_background},
        {"graphics_recorded", p.graphics_recorded},
        {"graphics_new", p.graphics_new},
        {"compute_prebuilt", p.compute_prebuilt},
        {"compute_new", p.compute_new},
        {"program_hit", p.program_hit},
        {"program_miss", p.program_miss},
        {"program_stale", p.program_stale},
        {"driver_binary", p.driver_binary},
        {"driver_compiled", p.driver_compiled},
        {"driver_rejected", p.driver_rejected},
        {"jit_compile_ns", p.jit_compile_ns},
        {"jit_blocks", p.jit_blocks},
        {"jit_clears", p.jit_clears},
        {"jit_invalidated", p.jit_invalidated},
    };
    json memory_samples = json::array();
    for (const MemorySample& sample : report.memory_samples) {
        memory_samples.push_back({
            {"frame", sample.frame},
            {"ram_used", sample.ram_used},
            {"ram_limit", sample.ram_limit},
            {"ram_available", sample.ram_available},
            {"guest_committed", sample.guest_committed},
            {"vram_used", sample.vram_used},
            {"vram_budget", sample.vram_budget},
        });
    }
    json stalls = json::array();
    for (const StallTotal& stall : report.stalls) {
        stalls.push_back({{"name", stall.name}, {"ns", stall.nanoseconds}});
    }
    json root{
        {"format", FormatName},
        {"version", report.version},
        {"metadata", std::move(metadata)},
        {"stats", std::move(stats)},
        {"memory", std::move(memory)},
        {"pipelines", std::move(pipelines)},
        {"frame_times_us", report.frame_times_us},
        {"memory_samples", std::move(memory_samples)},
        {"stalls", std::move(stalls)},
    };
    return root.dump(indent);
}

std::optional<Report> FromJson(std::string_view text, std::string* error) {
    const auto fail = [error](std::string message) -> std::optional<Report> {
        if (error != nullptr) {
            *error = std::move(message);
        }
        return std::nullopt;
    };
    try {
        const json root = json::parse(text.begin(), text.end());
        if (!root.is_object()) {
            return fail("report is not a JSON object");
        }
        if (const auto it = root.find("format"); it != root.end() && it->is_string() &&
            it->get<std::string>() != FormatName) {
            return fail("not a Cherimoya TAS benchmark report");
        }
        const u64 version = GetU64(root, "version", FormatVersion);
        if (version == 0 || version > FormatVersion) {
            return fail(fmt::format("unsupported report version {}", version));
        }
        Report report;
        report.version = static_cast<u32>(version);

        if (const auto it = root.find("metadata"); it != root.end() && it->is_object()) {
            const json& m = *it;
            Metadata& metadata = report.metadata;
            metadata.game_title = GetString(m, "game_title");
            metadata.game_version = GetString(m, "game_version");
            metadata.program_id = GetU64(m, "program_id");
            metadata.build_fullname = GetString(m, "build_fullname");
            metadata.build_version = GetString(m, "build_version");
            metadata.scm_rev = GetString(m, "scm_rev");
            metadata.renderer = GetString(m, "renderer");
            metadata.gpu_vendor = GetString(m, "gpu_vendor");
            metadata.gpu_model = GetString(m, "gpu_model");
            metadata.gpu_driver = GetString(m, "gpu_driver");
            metadata.platform = GetString(m, "platform");
            metadata.created_utc = GetString(m, "created_utc");
            metadata.tas_script = GetString(m, "tas_script");
            metadata.tas_frames = GetU64(m, "tas_frames");
            metadata.docked_mode = GetBool(m, "docked_mode");
            metadata.resolution_scale = GetDouble(m, "resolution_scale", 1.0);
            metadata.speed_limit_percent = static_cast<int>(GetU64(m, "speed_limit_percent", 100));
            metadata.frame_rate_cap = static_cast<u32>(GetU64(m, "frame_rate_cap"));
            metadata.shader_precompilation = GetBool(m, "shader_precompilation");
            metadata.notes = GetString(m, "notes");
        }
        if (const auto it = root.find("pipelines"); it != root.end() && it->is_object()) {
            const json& p = *it;
            PipelineCounts& pipelines = report.pipelines;
            pipelines.graphics_prebuilt = GetU64(p, "graphics_prebuilt");
            pipelines.graphics_background = GetU64(p, "graphics_background");
            pipelines.graphics_recorded = GetU64(p, "graphics_recorded");
            pipelines.graphics_new = GetU64(p, "graphics_new");
            pipelines.compute_prebuilt = GetU64(p, "compute_prebuilt");
            pipelines.compute_new = GetU64(p, "compute_new");
            pipelines.program_hit = GetU64(p, "program_hit");
            pipelines.program_miss = GetU64(p, "program_miss");
            pipelines.program_stale = GetU64(p, "program_stale");
            pipelines.driver_binary = GetU64(p, "driver_binary");
            pipelines.driver_compiled = GetU64(p, "driver_compiled");
            pipelines.driver_rejected = GetU64(p, "driver_rejected");
            pipelines.jit_compile_ns = GetU64(p, "jit_compile_ns");
            pipelines.jit_blocks = GetU64(p, "jit_blocks");
            pipelines.jit_clears = GetU64(p, "jit_clears");
            pipelines.jit_invalidated = GetU64(p, "jit_invalidated");
        }
        if (const auto it = root.find("frame_times_us"); it != root.end()) {
            if (!it->is_array()) {
                return fail("frame_times_us is not an array");
            }
            report.frame_times_us.reserve(it->size());
            for (const json& value : *it) {
                if (!value.is_number_integer() && !value.is_number_unsigned()) {
                    return fail("frame_times_us contains a non-number");
                }
                const s64 frame = value.get<s64>();
                if (frame < 0 || frame > std::numeric_limits<u32>::max()) {
                    return fail("frame_times_us is out of range");
                }
                report.frame_times_us.push_back(static_cast<u32>(frame));
            }
        }
        if (const auto it = root.find("memory_samples"); it != root.end()) {
            if (!it->is_array()) {
                return fail("memory_samples is not an array");
            }
            report.memory_samples.reserve(it->size());
            for (const json& value : *it) {
                if (!value.is_object()) {
                    return fail("memory_samples contains a non-object");
                }
                MemorySample sample;
                sample.frame = GetU64(value, "frame");
                sample.ram_used = GetU64(value, "ram_used");
                sample.ram_limit = GetU64(value, "ram_limit");
                sample.ram_available = GetU64(value, "ram_available");
                sample.guest_committed = GetU64(value, "guest_committed");
                sample.vram_used = GetU64(value, "vram_used");
                sample.vram_budget = GetU64(value, "vram_budget");
                report.memory_samples.push_back(sample);
            }
        }
        if (const auto it = root.find("stalls"); it != root.end()) {
            if (!it->is_array()) {
                return fail("stalls is not an array");
            }
            for (const json& value : *it) {
                if (!value.is_object()) {
                    return fail("stalls contains a non-object");
                }
                StallTotal stall;
                stall.name = GetString(value, "name");
                stall.nanoseconds = GetU64(value, "ns");
                if (stall.name.empty()) {
                    return fail("stall has no name");
                }
                report.stalls.push_back(std::move(stall));
            }
        }
        FillComputed(report);
        return report;
    } catch (const std::exception& exception) {
        return fail(exception.what());
    }
}

u64 StallNs(const Report& report, std::string_view name) {
    for (const StallTotal& stall : report.stalls) {
        if (stall.name == name) {
            return stall.nanoseconds;
        }
    }
    return 0;
}

double TotalStallMs(const Report& report) {
    u64 total = 0;
    for (const StallTotal& stall : report.stalls) {
        total += stall.nanoseconds;
    }
    return static_cast<double>(total) / 1'000'000.0;
}

Comparison Compare(const Report& current, const Report& baseline, double threshold_percent) {
    Comparison comparison;
    comparison.has_baseline = true;
    comparison.comparable = true;
    if (!baseline.metadata.build_version.empty()) {
        comparison.baseline_name = baseline.metadata.build_version;
    } else if (!baseline.metadata.build_fullname.empty()) {
        comparison.baseline_name = baseline.metadata.build_fullname;
    } else {
        comparison.baseline_name = baseline.metadata.created_utc;
    }
    if (!baseline.metadata.created_utc.empty() &&
        comparison.baseline_name != baseline.metadata.created_utc) {
        comparison.baseline_name += " · " + baseline.metadata.created_utc;
    }

    if (current.stats.frames == 0) {
        comparison.notes.emplace_back("The current run captured no frames.");
        comparison.comparable = false;
    }
    if (baseline.stats.frames == 0) {
        comparison.notes.emplace_back("The baseline captured no frames.");
        comparison.comparable = false;
    }
    if (current.metadata.program_id != 0 && baseline.metadata.program_id != 0 &&
        current.metadata.program_id != baseline.metadata.program_id) {
        comparison.notes.push_back(fmt::format(
            "Different game: baseline {:016X}, current {:016X}", baseline.metadata.program_id,
            current.metadata.program_id));
        comparison.comparable = false;
    }
    if (current.metadata.tas_frames != 0 && baseline.metadata.tas_frames != 0 &&
        current.metadata.tas_frames != baseline.metadata.tas_frames) {
        comparison.notes.push_back(fmt::format("Different TAS length: baseline {} frames, current {}",
                                               baseline.metadata.tas_frames,
                                               current.metadata.tas_frames));
        comparison.comparable = false;
    }
    const auto speed_text = [](int percent) {
        return percent == 0 ? std::string{"unlimited"} : fmt::format("{}%", percent);
    };
    if (current.metadata.speed_limit_percent != baseline.metadata.speed_limit_percent) {
        comparison.notes.push_back(fmt::format("Different speed limit: baseline {}, current {}",
                                               speed_text(baseline.metadata.speed_limit_percent),
                                               speed_text(current.metadata.speed_limit_percent)));
        comparison.comparable = false;
    }
    if (std::abs(current.metadata.resolution_scale - baseline.metadata.resolution_scale) > 0.001) {
        comparison.notes.push_back(
            fmt::format("Different resolution scale: baseline {:.2f}x, current {:.2f}x",
                        baseline.metadata.resolution_scale, current.metadata.resolution_scale));
        comparison.comparable = false;
    }
    if (current.metadata.docked_mode != baseline.metadata.docked_mode) {
        comparison.notes.push_back(fmt::format("Docked mode differs: baseline {}, current {}",
                                               baseline.metadata.docked_mode ? "docked"
                                                                             : "handheld",
                                               current.metadata.docked_mode ? "docked"
                                                                            : "handheld"));
        comparison.comparable = false;
    }
    if (current.metadata.frame_rate_cap != baseline.metadata.frame_rate_cap) {
        const auto cap_text = [](u32 cap) {
            return cap == 0 ? std::string{"unlimited"} : fmt::format("{} FPS", cap);
        };
        comparison.notes.push_back(fmt::format("Different frame rate cap: baseline {}, current {}",
                                               cap_text(baseline.metadata.frame_rate_cap),
                                               cap_text(current.metadata.frame_rate_cap)));
        comparison.comparable = false;
    }
    if (current.metadata.shader_precompilation != baseline.metadata.shader_precompilation) {
        comparison.notes.push_back(fmt::format(
            "Shader precompilation differs: baseline {}, current {}",
            baseline.metadata.shader_precompilation ? "on" : "off",
            current.metadata.shader_precompilation ? "on" : "off"));
        comparison.comparable = false;
    }
    AddNoteIfDifferent(comparison.notes, comparison.comparable, "Platform",
                       baseline.metadata.platform, current.metadata.platform);
    AddNoteIfDifferent(comparison.notes, comparison.comparable, "Renderer",
                       baseline.metadata.renderer, current.metadata.renderer);
    AddNoteIfDifferent(comparison.notes, comparison.comparable, "Game version",
                       baseline.metadata.game_version, current.metadata.game_version);
    AddNoteIfDifferent(comparison.notes, comparison.comparable, "GPU",
                       baseline.metadata.gpu_model, current.metadata.gpu_model);
    AddNoteIfDifferent(comparison.notes, comparison.comparable, "GPU driver",
                       baseline.metadata.gpu_driver, current.metadata.gpu_driver);
    if (!baseline.metadata.build_fullname.empty() && !current.metadata.build_fullname.empty() &&
        baseline.metadata.build_fullname != current.metadata.build_fullname) {
        comparison.notes.push_back(fmt::format("Comparing builds: baseline {}, current {}",
                                               baseline.metadata.build_fullname,
                                               current.metadata.build_fullname));
    }

    const Stats& b = baseline.stats;
    const Stats& c = current.stats;
    comparison.average_fps =
        MakeDelta(b.average_fps, c.average_fps, true, threshold_percent, "fps");
    comparison.low_1pct_fps =
        MakeDelta(b.low_1pct_fps, c.low_1pct_fps, true, threshold_percent, "fps");
    comparison.p99_ms = MakeDelta(b.p99_ms, c.p99_ms, false, threshold_percent, "ms");
    comparison.stutters_over_33ms = MakeDelta(static_cast<double>(b.stutters_over_33ms),
                                             static_cast<double>(c.stutters_over_33ms), false,
                                             threshold_percent, "frames");
    comparison.new_pipelines = MakeDelta(static_cast<double>(baseline.pipelines.NewPipelines()),
                                         static_cast<double>(current.pipelines.NewPipelines()),
                                         false, threshold_percent, "pipelines");
    comparison.program_lowerings = MakeDelta(
        static_cast<double>(baseline.pipelines.ProgramLowerings()),
        static_cast<double>(current.pipelines.ProgramLowerings()), false, threshold_percent,
        "programs");
    comparison.ram_peak =
        MakeDelta(static_cast<double>(baseline.memory.ram_peak),
                  static_cast<double>(current.memory.ram_peak), false, threshold_percent, "bytes");
    comparison.vram_peak =
        MakeDelta(static_cast<double>(baseline.memory.vram_peak),
                  static_cast<double>(current.memory.vram_peak), false, threshold_percent,
                  "bytes");
    comparison.total_stall_ms =
        MakeDelta(TotalStallMs(baseline), TotalStallMs(current), false, threshold_percent, "ms");
    return comparison;
}

std::vector<Recommendation> Recommend(const Report& report) {
    std::vector<Recommendation> recommendations;

    const u64 pipeline_stall_ns = StallNs(report, "pipeline");
    const u64 new_pipelines = report.pipelines.NewPipelines();
    const u64 lowerings = report.pipelines.ProgramLowerings();
    const double pipeline_ms = static_cast<double>(pipeline_stall_ns) / 1'000'000.0;
    if (new_pipelines > 0 || lowerings > 0 || pipeline_ms >= 5.0) {
        recommendations.push_back({
            "Shader pipeline stutter",
            fmt::format("{} new pipelines, {} lowered programs and {:.1f} ms of pipeline stalls "
                        "were recorded. Warm the shader cache before timing, or run the scene once "
                        "so later passes measure steady state.",
                        new_pipelines, lowerings, pipeline_ms),
        });
    }

    if (report.memory.vram_budget != 0 && report.memory.vram_peak != 0 &&
        static_cast<double>(report.memory.vram_peak) * 100.0 >=
            static_cast<double>(report.memory.vram_budget) * 90.0) {
        recommendations.push_back({
            "VRAM is nearly full",
            fmt::format("Peak VRAM use was {:.0f} MiB of a {:.0f} MiB budget. Lower the "
                        "resolution scale or texture quality to leave headroom for "
                        "transient allocations.",
                        static_cast<double>(report.memory.vram_peak) / 1048576.0,
                        static_cast<double>(report.memory.vram_budget) / 1048576.0),
        });
    }
    if (report.memory.ram_limit != 0 && report.memory.ram_available_low != 0 &&
        static_cast<double>(report.memory.ram_available_low) * 10.0 <
            static_cast<double>(report.memory.ram_limit)) {
        recommendations.push_back({
            "Low system memory",
            fmt::format("Available RAM and page file fell to {:.0f} MiB of {:.0f} MiB. Close "
                        "background applications or enlarge the page file.",
                        static_cast<double>(report.memory.ram_available_low) / 1048576.0,
                        static_cast<double>(report.memory.ram_limit) / 1048576.0),
        });
    }

    const double average_fps = report.stats.average_fps;
    if (report.stats.frames > 0 && average_fps > 0.0 && report.stats.low_1pct_fps > 0.0 &&
        report.stats.low_1pct_fps < average_fps * 0.60 && report.stats.stutters_over_33ms > 0) {
        recommendations.push_back({
            "Frame time consistency",
            fmt::format("Average {:.1f} FPS but the 1% low is {:.1f} FPS with {} frames over "
                        "33 ms. Look for compile or upload spikes first; a steadier cap can "
                        "make pacing smoother.",
                        average_fps, report.stats.low_1pct_fps, report.stats.stutters_over_33ms),
        });
    }

    const u64 present_wait_ns = StallNs(report, "present_idle") + StallNs(report, "present_acquire") +
                                StallNs(report, "guest_pace");
    const double total_ms = TotalStallMs(report);
    const double present_wait_ms = static_cast<double>(present_wait_ns) / 1'000'000.0;
    if (total_ms > 0.0 && present_wait_ms >= 20.0 && present_wait_ms >= total_ms * 0.25) {
        recommendations.push_back({
            "Presentation wait",
            fmt::format("{:.0f} ms of the run was spent waiting to present. This is expected "
                        "with VSync or a frame limiter; check the cap and VSync mode if you want "
                        "to measure the raw render rate.",
                        present_wait_ms),
        });
    }

    if (report.stats.frames > 0 && average_fps > 0.0 && average_fps < 30.0) {
        recommendations.push_back({
            "Low average frame rate",
            fmt::format("The run averaged {:.1f} FPS. Lower the resolution scale, reduce "
                        "effects, or check whether the current power profile is limiting the "
                        "GPU and CPU.",
                        average_fps),
        });
    }
    if (report.metadata.speed_limit_percent != 0 && report.metadata.speed_limit_percent != 100) {
        recommendations.push_back({
            "Speed limit changed",
            fmt::format("This run was measured at {}% speed. Return the speed limit to 100% "
                        "before comparing results with other builds.",
                        report.metadata.speed_limit_percent),
        });
    }
    if (report.metadata.frame_rate_cap != 0 && average_fps > 0.0 &&
        average_fps >= static_cast<double>(report.metadata.frame_rate_cap) * 0.95) {
        recommendations.push_back({
            "Frame rate is capped",
            fmt::format("The run averaged {:.1f} FPS against a {} FPS cap. Raise the cap to "
                        "measure the renderer's headroom.",
                        average_fps, report.metadata.frame_rate_cap),
        });
    }
    return recommendations;
}

} // namespace Common::TasBenchmark
