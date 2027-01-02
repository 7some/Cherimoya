// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "common/tas_benchmark.h"
#include "lichii/spotlight/dialog.h"

class QGridLayout;
class QLabel;
class QVBoxLayout;

namespace TasBenchmarkFiles {

[[nodiscard]] std::filesystem::path BenchmarkDir();
[[nodiscard]] std::filesystem::path BaselinePath(u64 program_id);
[[nodiscard]] std::filesystem::path AutoReportPath(u64 program_id);
bool Save(const Common::TasBenchmark::Report& report, const std::filesystem::path& path,
          std::string* error = nullptr);
[[nodiscard]] std::optional<Common::TasBenchmark::Report> Load(
    const std::filesystem::path& path, std::string* error = nullptr);

} // namespace TasBenchmarkFiles

/// Shows the metrics of one TAS benchmark run, a frame-time graph, memory and pipeline
/// breakdowns, tuning hints and a comparison against a saved baseline.
class TasBenchmarkDialog final : public Spotlight::Dialog {
    Q_OBJECT

public:
    explicit TasBenchmarkDialog(Common::TasBenchmark::Report report, QWidget* parent = nullptr);

private:
    struct Look {
        bool active{};
        int px(int television, int tablet, int portrait) const;
    };

    void BuildUi(QWidget* body);
    void BuildSummary(QVBoxLayout* layout, const Look& look);
    void BuildComparison(QVBoxLayout* layout, const Look& look);
    void BuildRecommendations(QVBoxLayout* layout, const Look& look);
    void RefreshComparison();
    void SaveReport();
    void SaveAsBaseline();
    void LoadBaseline();

    [[nodiscard]] QLabel* MakeSectionTitle(const QString& text, const Look& look) const;
    [[nodiscard]] QLabel* MakeBodyText(const QString& text, const Look& look) const;

    Common::TasBenchmark::Report report;
    std::optional<Common::TasBenchmark::Report> baseline;
    std::string baseline_source;
    Look look;

    QLabel* comparison_summary{};
    QLabel* comparison_notes{};
    QWidget* comparison_body{};
    QGridLayout* comparison_grid{};
};
