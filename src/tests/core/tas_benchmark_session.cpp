// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/tas_benchmark.h"
#include "core/tas_benchmark_session.h"

namespace {

Common::FrameStats::PresentSample MakeSample(u64 timestamp_ns, u64 pipeline_stall_ns) {
    Common::FrameStats::PresentSample sample;
    sample.timestamp_ns = timestamp_ns;
    sample.stalls[static_cast<size_t>(Common::FrameStats::Cause::PipelineCompile)] =
        pipeline_stall_ns;
    return sample;
}

} // namespace

TEST_CASE("TAS benchmark session accumulates present intervals and stalls", "[tas_benchmark]") {
    using namespace Common::TasBenchmark;

    Core::TasBenchmarkSession session;
    Metadata metadata;
    metadata.game_title = "Session Test";
    metadata.program_id = 0x0400000000010000;
    REQUIRE(session.Start(metadata, 0));
    CHECK(session.IsActive());
    CHECK_FALSE(session.Completed());
    CHECK(session.CapturedFrames() == 0);

    session.OnPresent(MakeSample(1'000'000'000, 100));
    session.OnPresent(MakeSample(1'010'000'000, 150));
    session.OnPresent(MakeSample(1'030'000'000, 250));
    CHECK(session.CapturedFrames() == 2);
    CHECK(session.IsActive());

    const Report report = session.Finish();
    CHECK_FALSE(session.IsActive());
    CHECK(report.version == FormatVersion);
    CHECK(report.metadata.game_title == "Session Test");
    REQUIRE(report.frame_times_us.size() == 2);
    CHECK(report.frame_times_us[0] == 10'000);
    CHECK(report.frame_times_us[1] == 20'000);
    CHECK(report.stats.frames == 2);
    CHECK(report.stats.average_ms == Catch::Approx(15.0));
    CHECK(StallNs(report, "pipeline") == 150);
    CHECK(report.memory_samples.size() >= 1);
    CHECK(session.Finish().stats.frames == 2);
}

TEST_CASE("TAS benchmark session cancel drops capture", "[tas_benchmark]") {
    Core::TasBenchmarkSession session;
    Common::TasBenchmark::Metadata metadata;
    REQUIRE(session.Start(metadata, 0));
    session.OnPresent(MakeSample(1'000'000'000, 0));
    session.OnPresent(MakeSample(1'010'000'000, 0));
    session.Cancel();
    CHECK_FALSE(session.IsActive());
    CHECK(session.CapturedFrames() == 0);
    CHECK(session.Finish().stats.frames == 0);
    // A session can start again after cancel or finish.
    REQUIRE(session.Start(metadata, 0));
    session.OnPresent(MakeSample(2'000'000'000, 0));
    session.OnPresent(MakeSample(2'010'000'000, 0));
    CHECK(session.Finish().stats.frames == 1);
}

TEST_CASE("TAS benchmark session rejects starts while active", "[tas_benchmark]") {
    Core::TasBenchmarkSession session;
    Common::TasBenchmark::Metadata metadata;
    REQUIRE(session.Start(metadata, 0));
    CHECK_FALSE(session.Start(metadata, 0));
    session.Cancel();
}
