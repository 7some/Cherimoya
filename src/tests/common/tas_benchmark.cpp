// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/tas_benchmark.h"

namespace {

using namespace Common::TasBenchmark;

Report MakeReport(double fps, u64 stutters, u64 new_pipelines) {
    Report report;
    report.metadata.program_id = 0x0400000000010000;
    report.metadata.game_title = "Test Game";
    report.metadata.tas_frames = 120;
    report.metadata.speed_limit_percent = 100;
    report.metadata.resolution_scale = 1.0;
    report.metadata.build_fullname = "Cherimoya test build";
    report.frame_times_us.assign(100, static_cast<u32>(1'000'000.0 / fps));
    for (u64 i = 0; i < stutters && i < report.frame_times_us.size(); ++i) {
        report.frame_times_us[report.frame_times_us.size() - 1 - i] = 60'000;
    }
    report.pipelines.graphics_new = new_pipelines;
    FillComputed(report);
    return report;
}

} // namespace

TEST_CASE("TAS benchmark stats keep averages, lows and stutter counts", "[tas_benchmark]") {
    std::vector<u32> frames;
    for (int i = 0; i < 99; ++i) {
        frames.push_back(10'000);
    }
    frames.push_back(50'000);

    const Stats stats = ComputeStats(frames);
    CHECK(stats.frames == 100);
    CHECK(stats.duration_s == Catch::Approx(1.04));
    CHECK(stats.average_ms == Catch::Approx(10.4));
    CHECK(stats.average_fps == Catch::Approx(1'000.0 / 10.4));
    CHECK(stats.low_1pct_fps == Catch::Approx(20.0));
    CHECK(stats.low_0_1pct_fps == Catch::Approx(20.0));
    CHECK(stats.min_ms == Catch::Approx(10.0));
    CHECK(stats.median_ms == Catch::Approx(10.0));
    CHECK(stats.p99_ms == Catch::Approx(10.4));
    CHECK(stats.max_ms == Catch::Approx(50.0));
    CHECK(stats.stutters_over_33ms == 1);
    CHECK(stats.stutters_over_50ms == 0);
    CHECK(stats.stutters_over_100ms == 0);
    CHECK(stats.stutter_percent == Catch::Approx(1.0));

    const Stats empty = ComputeStats({});
    CHECK(empty.frames == 0);
    CHECK(empty.average_fps == 0.0);
    CHECK(empty.p99_ms == 0.0);
}

TEST_CASE("TAS benchmark memory stats skip unavailable zero readings", "[tas_benchmark]") {
    const std::vector<MemorySample> samples{
        {.frame = 0, .ram_used = 0, .ram_available = 500, .vram_used = 100, .vram_budget = 800},
        {.frame = 10,
         .ram_used = 200,
         .ram_limit = 1000,
         .ram_available = 300,
         .guest_committed = 400,
         .vram_used = 300,
         .vram_budget = 800},
        {.frame = 20,
         .ram_used = 300,
         .ram_limit = 1000,
         .ram_available = 100,
         .guest_committed = 250,
         .vram_used = 0,
         .vram_budget = 800},
    };

    const MemoryStats stats = ComputeMemoryStats(samples);
    CHECK(stats.samples == 3);
    CHECK(stats.ram_peak == 300);
    CHECK(stats.ram_average == Catch::Approx(250.0));
    CHECK(stats.ram_limit == 1000);
    CHECK(stats.ram_available_low == 100);
    CHECK(stats.guest_peak == 400);
    CHECK(stats.vram_peak == 300);
    CHECK(stats.vram_average == Catch::Approx(200.0));
    CHECK(stats.vram_budget == 800);
}

TEST_CASE("TAS benchmark reports round-trip through JSON", "[tas_benchmark]") {
    Report report = MakeReport(60.0, 1, 2);
    report.metadata.game_version = "1.0.1";
    report.metadata.renderer = "Vulkan";
    report.metadata.gpu_model = "Test GPU";
    report.metadata.gpu_driver = "Test Driver";
    report.metadata.docked_mode = true;
    report.metadata.resolution_scale = 2.0;
    report.metadata.frame_rate_cap = 120;
    report.metadata.shader_precompilation = true;
    report.metadata.created_utc = "2026-01-01T00:00:00Z";
    report.metadata.tas_script = "script0-1.txt";
    report.metadata.notes = "named checkpoint";
    report.pipelines.compute_new = 1;
    report.pipelines.program_hit = 3;
    report.pipelines.program_miss = 4;
    report.pipelines.program_stale = 5;
    report.pipelines.driver_binary = 6;
    report.pipelines.driver_compiled = 7;
    report.pipelines.driver_rejected = 8;
    report.pipelines.jit_compile_ns = 9;
    report.pipelines.jit_blocks = 10;
    report.pipelines.jit_clears = 11;
    report.pipelines.jit_invalidated = 12;
    report.memory_samples = {
        {.frame = 0,
         .ram_used = 1000,
         .ram_limit = 2000,
         .ram_available = 500,
         .guest_committed = 600,
         .vram_used = 700,
         .vram_budget = 800},
    };
    report.stalls = {{"pipeline", 12'345'678}, {"guest_pace", 2'000'000}};
    FillComputed(report);

    const std::string json = ToJson(report);
    std::string error;
    const auto parsed = FromJson(json, &error);
    INFO(error);
    REQUIRE(parsed.has_value());

    CHECK(parsed->version == FormatVersion);
    CHECK(parsed->metadata.program_id == report.metadata.program_id);
    CHECK(parsed->metadata.game_title == report.metadata.game_title);
    CHECK(parsed->metadata.game_version == report.metadata.game_version);
    CHECK(parsed->metadata.renderer == report.metadata.renderer);
    CHECK(parsed->metadata.gpu_model == report.metadata.gpu_model);
    CHECK(parsed->metadata.docked_mode == report.metadata.docked_mode);
    CHECK(parsed->metadata.resolution_scale == Catch::Approx(2.0));
    CHECK(parsed->metadata.frame_rate_cap == 120);
    CHECK(parsed->metadata.shader_precompilation);
    CHECK(parsed->metadata.created_utc == report.metadata.created_utc);
    CHECK(parsed->metadata.tas_script == report.metadata.tas_script);
    CHECK(parsed->metadata.notes == report.metadata.notes);
    CHECK(parsed->frame_times_us == report.frame_times_us);
    CHECK(parsed->stats.average_fps == Catch::Approx(report.stats.average_fps));
    CHECK(parsed->stats.p99_ms == Catch::Approx(report.stats.p99_ms));
    REQUIRE(parsed->memory_samples.size() == 1);
    CHECK(parsed->memory_samples[0].vram_used == 700);
    CHECK(parsed->memory.vram_peak == 700);
    CHECK(parsed->pipelines.graphics_new == 2);
    CHECK(parsed->pipelines.compute_new == 1);
    CHECK(parsed->pipelines.ProgramLowerings() == 9);
    CHECK(parsed->pipelines.jit_compile_ns == 9);
    CHECK(parsed->pipelines.jit_invalidated == 12);
    REQUIRE(parsed->stalls.size() == 2);
    CHECK(StallNs(*parsed, "pipeline") == 12'345'678);
    CHECK(StallNs(*parsed, "missing") == 0);
    CHECK(TotalStallMs(*parsed) == Catch::Approx(14.345678));
}

TEST_CASE("TAS benchmark report parser rejects malformed input", "[tas_benchmark]") {
    std::string error;
    CHECK_FALSE(FromJson("not json", &error).has_value());
    CHECK_FALSE(error.empty());

    error.clear();
    CHECK_FALSE(FromJson(R"({"format":"other"})", &error).has_value());
    CHECK(error.find("Cherimoya") != std::string::npos);

    error.clear();
    CHECK_FALSE(FromJson(R"({"format":"cherimoya-tas-benchmark","version":99})", &error)
                   .has_value());
    CHECK(error.find("version") != std::string::npos);

    error.clear();
    CHECK_FALSE(
        FromJson(R"({"format":"cherimoya-tas-benchmark","frame_times_us":"bad"})", &error)
            .has_value());
    CHECK(error.find("frame_times_us") != std::string::npos);

    error.clear();
    CHECK_FALSE(FromJson(R"({"format":"cherimoya-tas-benchmark","frame_times_us":[-1]})", &error)
                   .has_value());

    error.clear();
    CHECK_FALSE(
        FromJson(R"({"format":"cherimoya-tas-benchmark","stalls":[{"ns":5}]})", &error)
            .has_value());
}

TEST_CASE("TAS benchmark comparison classifies improvements and notes mismatches",
          "[tas_benchmark]") {
    Report baseline = MakeReport(55.0, 2, 4);
    Report current = MakeReport(65.0, 0, 2);
    current.metadata.build_fullname = "Cherimoya newer build";

    const Comparison comparison = Compare(current, baseline, 3.0);
    CHECK(comparison.has_baseline);
    CHECK(comparison.comparable);
    CHECK(comparison.average_fps.verdict == Verdict::Better);
    CHECK(comparison.average_fps.unit == std::string{"fps"});
    CHECK(comparison.average_fps.delta_percent ==
          Catch::Approx((current.stats.average_fps - baseline.stats.average_fps) /
                        baseline.stats.average_fps * 100.0));
    CHECK(comparison.low_1pct_fps.verdict == Verdict::Better);
    CHECK(comparison.stutters_over_33ms.verdict == Verdict::Better);
    CHECK(comparison.new_pipelines.verdict == Verdict::Better);
    CHECK(comparison.p99_ms.verdict != Verdict::Worse);
    CHECK(comparison.notes.size() == 1);
    CHECK(comparison.notes[0].find("Comparing builds") != std::string::npos);
    CHECK(comparison.baseline_name.find("Cherimoya") != std::string::npos);

    // A change below the threshold counts as similar.
    Report almost = baseline;
    almost.frame_times_us = MakeReport(56.0, 2, 4).frame_times_us;
    FillComputed(almost);
    const Comparison similar = Compare(almost, baseline, 3.0);
    CHECK(similar.average_fps.verdict == Verdict::Similar);

    Report mismatched = current;
    mismatched.metadata.program_id = 0x0400000000020000;
    mismatched.metadata.tas_frames = 240;
    mismatched.metadata.speed_limit_percent = 0;
    mismatched.metadata.resolution_scale = 2.0;
    mismatched.metadata.docked_mode = true;
    mismatched.metadata.renderer = "Null";
    mismatched.metadata.gpu_model = "Other GPU";
    const Comparison different = Compare(mismatched, baseline, 3.0);
    CHECK_FALSE(different.comparable);
    bool saw_speed = false;
    bool saw_tas = false;
    bool saw_game = false;
    for (const auto& note : different.notes) {
        saw_speed |= note.find("unlimited") != std::string::npos;
        saw_tas |= note.find("TAS length") != std::string::npos;
        saw_game |= note.find("Different game") != std::string::npos;
    }
    CHECK(saw_speed);
    CHECK(saw_tas);
    CHECK(saw_game);

    Report empty_current = current;
    empty_current.frame_times_us.clear();
    FillComputed(empty_current);
    const Comparison empty = Compare(empty_current, baseline, 3.0);
    CHECK_FALSE(empty.comparable);
}

TEST_CASE("TAS benchmark recommendations follow the measured bottlenecks", "[tas_benchmark]") {
    Report steady = MakeReport(120.0, 0, 0);
    steady.memory = {.samples = 1,
                     .ram_peak = 4'000,
                     .ram_average = 4'000,
                     .ram_limit = 1'000'000,
                     .ram_available_low = 500'000,
                     .guest_peak = 2'000,
                     .vram_peak = 1'000,
                     .vram_average = 1'000,
                     .vram_budget = 1'000'000};
    CHECK(Recommend(steady).empty());

    Report troubled = MakeReport(24.0, 10, 5);
    troubled.metadata.speed_limit_percent = 50;
    troubled.metadata.frame_rate_cap = 24;
    troubled.pipelines.program_miss = 3;
    troubled.memory.vram_peak = 950;
    troubled.memory.vram_budget = 1000;
    troubled.memory.ram_limit = 1'000'000;
    troubled.memory.ram_available_low = 50'000;
    troubled.stalls = {{"pipeline", 20'000'000},
                       {"present_idle", 40'000'000},
                       {"guest_pace", 20'000'000}};
    const auto suggestions = Recommend(troubled);
    const auto has = [&](std::string_view title) {
        return std::any_of(suggestions.begin(), suggestions.end(),
                           [&](const Recommendation& r) { return r.title == title; });
    };
    CHECK(has("Shader pipeline stutter"));
    CHECK(has("VRAM is nearly full"));
    CHECK(has("Low system memory"));
    CHECK(has("Presentation wait"));
    CHECK(has("Low average frame rate"));
    CHECK(has("Speed limit changed"));
    CHECK(has("Frame rate is capped"));

    Report inconsistent = MakeReport(60.0, 10, 0);
    inconsistent.stalls = {{"pipeline", 20'000'000},
                           {"present_idle", 40'000'000},
                           {"guest_pace", 20'000'000}};
    const auto inconsistent_suggestions = Recommend(inconsistent);
    CHECK(std::any_of(inconsistent_suggestions.begin(), inconsistent_suggestions.end(),
                      [](const Recommendation& r) {
                          return r.title == "Frame time consistency";
                      }));
}
