// SPDX-License-Identifier: GPL-3.0-or-later

#include <memory>
#include <catch2/catch_test_macros.hpp>
#include "common/scope_exit.h"
#include "common/settings.h"

TEST_CASE("Display filter defaults use ScaleForce and FXAA", "[game_presets]") {
    auto settings = std::make_unique<Settings::Values>();
    CHECK(settings->scaling_filter.GetDefault() == Settings::ScalingFilter::ScaleForce);
    CHECK(settings->anti_aliasing.GetDefault() == Settings::AntiAliasing::Fxaa);
}

TEST_CASE("A game override keeps CPU inner invalidation on despite the skip hack",
          "[game_presets]") {
    auto& values = Settings::values;
    const bool skip = values.skip_cpu_inner_invalidation.GetValue();
    const bool keep = values.keep_cpu_inner_invalidation;
    values.skip_cpu_inner_invalidation.SetValue(true);
    values.keep_cpu_inner_invalidation = false;
    CHECK(Settings::SkipCpuInnerInvalidation());
    values.keep_cpu_inner_invalidation = true;
    CHECK_FALSE(Settings::SkipCpuInnerInvalidation());
    values.skip_cpu_inner_invalidation.SetValue(skip);
    values.keep_cpu_inner_invalidation = keep;
}

TEST_CASE("Safe mode ignores game tuning overrides without changing setting values",
          "[game_presets]") {
    auto& values = Settings::values;
    const bool old_safe = Settings::IsSafeMode();
    const bool old_reactive = values.use_reactive_flushing.GetValue();
    const bool old_force_reactive = values.force_reactive_flushing;
    const bool old_skip = values.skip_cpu_inner_invalidation.GetValue();
    const bool old_keep = values.keep_cpu_inner_invalidation;
    SCOPE_EXIT {
        Settings::SetSafeMode(old_safe);
        values.use_reactive_flushing.SetValue(old_reactive);
        values.force_reactive_flushing = old_force_reactive;
        values.skip_cpu_inner_invalidation.SetValue(old_skip);
        values.keep_cpu_inner_invalidation = old_keep;
    };

    values.use_reactive_flushing.SetValue(false);
    values.force_reactive_flushing = true;
    values.skip_cpu_inner_invalidation.SetValue(true);
    values.keep_cpu_inner_invalidation = true;
    CHECK(Settings::ReactiveFlushing());
    CHECK_FALSE(Settings::SkipCpuInnerInvalidation());

    Settings::SetSafeMode(true);
    CHECK_FALSE(Settings::ReactiveFlushing());
    CHECK(Settings::SkipCpuInnerInvalidation());
    CHECK_FALSE(values.use_reactive_flushing.GetValue());
    CHECK(values.force_reactive_flushing);
    CHECK(values.skip_cpu_inner_invalidation.GetValue());
    CHECK(values.keep_cpu_inner_invalidation);

    Settings::SetSafeMode(false);
    CHECK(Settings::ReactiveFlushing());
    CHECK_FALSE(Settings::SkipCpuInnerInvalidation());
}
