// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lichii/tas_benchmark_dialog.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>
#include <vector>

#include <QDateTime>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QScrollArea>
#include <QVBoxLayout>

#include <fmt/format.h>

#include "common/fs/path_util.h"
#include "lichii/spotlight/theme.h"
#include "lichii/spotlight/widgets.h"
#include "lichii/tools_dialog_layout.h"

namespace TasBenchmarkFiles {

namespace {

QString TimestampNow() {
    return QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-hhmmss-zzz"));
}

} // namespace

std::filesystem::path BenchmarkDir() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::TASDir) / "benchmarks";
}

std::filesystem::path BaselinePath(u64 program_id) {
    return BenchmarkDir() / fmt::format("{:016X}_baseline.json", program_id);
}

std::filesystem::path AutoReportPath(u64 program_id) {
    const auto stamp = TimestampNow().toStdString();
    return BenchmarkDir() / fmt::format("{:016X}_{}.json", program_id, stamp);
}

bool Save(const Common::TasBenchmark::Report& report, const std::filesystem::path& path,
          std::string* error) {
    std::error_code ec;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            if (error != nullptr) {
                *error = fmt::format("could not create {}: {}", path.parent_path().string(),
                                     ec.message());
            }
            return false;
        }
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error != nullptr) {
            *error = fmt::format("could not open {} for writing", path.string());
        }
        return false;
    }
    const std::string text = Common::TasBenchmark::ToJson(report);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        if (error != nullptr) {
            *error = fmt::format("could not write {}", path.string());
        }
        return false;
    }
    return true;
}

std::optional<Common::TasBenchmark::Report> Load(const std::filesystem::path& path,
                                                 std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error != nullptr) {
            *error = fmt::format("could not open {}", path.string());
        }
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return Common::TasBenchmark::FromJson(buffer.str(), error);
}

} // namespace TasBenchmarkFiles

namespace {

using namespace Common::TasBenchmark;
namespace Color = Spotlight::Color;

constexpr int MetricCardColumns = 4;

QString Mib(u64 bytes) {
    return QStringLiteral("%1 MiB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f',
                                         0);
}

QString MibFromBytes(double bytes) {
    return QStringLiteral("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 0);
}

QString CauseLabel(const std::string& name) {
    static const std::pair<const char*, const char*> labels[] = {
        {"pipeline", "Pipeline compilation"},
        {"guest_pace", "Guest frame pacing"},
        {"present_idle", "Present idle"},
        {"present_acquire", "Present acquire"},
        {"present_blit", "Present blit"},
        {"present_handover", "Present handover"},
        {"tex_upload", "Texture upload"},
        {"upload_buffers", "Upload buffers"},
        {"upload_gpu_wait", "Upload GPU wait"},
        {"jit_compile", "JIT compile"},
        {"jit_wait", "JIT wait"},
        {"file_read", "File read"},
        {"guest_acquire", "Guest acquire wait"},
        {"guest_syncwait", "Guest sync wait"},
    };
    for (const auto& [key, label] : labels) {
        if (name == key) {
            return QString::fromUtf8(label);
        }
    }
    return QString::fromStdString(name);
}

QString VerdictText(Verdict verdict) {
    switch (verdict) {
    case Verdict::Better:
        return QObject::tr("Better");
    case Verdict::Worse:
        return QObject::tr("Worse");
    case Verdict::Similar:
        return QObject::tr("Similar");
    case Verdict::Unknown:
    default:
        return QObject::tr("Unknown");
    }
}

QColor VerdictColor(Verdict verdict) {
    switch (verdict) {
    case Verdict::Better:
        return Color::Success();
    case Verdict::Worse:
        return Color::Destructive();
    case Verdict::Similar:
        return Color::TextSecondary();
    case Verdict::Unknown:
    default:
        return Color::TextMuted();
    }
}

QColor VerdictBackground(Verdict verdict) {
    switch (verdict) {
    case Verdict::Better:
        return Color::WithAlpha(Color::Success(), 0x22);
    case Verdict::Worse:
        return Color::WithAlpha(Color::Destructive(), 0x22);
    default:
        return Color::FillFaint();
    }
}

QWidget* MakeMetricCard(const QString& title, const QString& value, const QString& detail,
                        const Spotlight::ToolsDialogLayout& ui_look) {
    auto* card = new QWidget;
    card->setAttribute(Qt::WA_StyledBackground);
    card->setObjectName(QStringLiteral("tasMetricCard"));
    const int radius = ui_look.active ? ui_look.Px(15, 12, 12) : 14;
    const int pad = ui_look.active ? ui_look.Px(16, 12, 12) : 14;
    card->setStyleSheet(
        QStringLiteral("#tasMetricCard { background: %1; border: 1px solid %2; border-radius: %3px; }")
            .arg(Spotlight::CssColor(Color::FillFaint()), Spotlight::CssColor(Color::StrokeSubtle()))
            .arg(radius));
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(ui_look.active ? ui_look.Px(6, 4, 4) : 4);

    auto* title_label = new QLabel(title, card);
    title_label->setFont(Spotlight::Font(ui_look.active ? ui_look.Px(16, 11, 12) : 11, 600));
    Spotlight::SetTextColor(title_label, Color::TextSecondary());
    layout->addWidget(title_label);

    auto* value_label = new QLabel(value, card);
    value_label->setFont(Spotlight::DisplayFont(ui_look.active ? ui_look.Px(28, 18, 20) : 21));
    value_label->setTextFormat(Qt::PlainText);
    Spotlight::SetTextColor(value_label, Color::Text());
    layout->addWidget(value_label);

    if (!detail.isEmpty()) {
        auto* detail_label = new QLabel(detail, card);
        detail_label->setFont(Spotlight::Font(ui_look.active ? ui_look.Px(15, 11, 12) : 11, 400));
        detail_label->setTextFormat(Qt::PlainText);
        detail_label->setWordWrap(true);
        Spotlight::SetTextColor(detail_label, Color::TextMuted());
        layout->addWidget(detail_label);
    }
    return card;
}

class FrameTimeGraph final : public QWidget {
public:
    explicit FrameTimeGraph(std::vector<u32> frame_times_us, QWidget* parent = nullptr)
        : QWidget(parent), times(std::move(frame_times_us)) {
        setMinimumHeight(190);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Color::StrokeSubtle(), 1));
        painter.setBrush(Color::PanelDeep());
        const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.drawRoundedRect(card, 14, 14);

        const QRectF plot = card.adjusted(58, 18, -18, -30);
        if (times.empty()) {
            painter.setPen(Color::TextMuted());
            painter.setFont(Spotlight::Font(13, 400));
            painter.drawText(plot, Qt::AlignCenter, tr("No frame times were captured."));
            return;
        }
        const auto [min_it, max_it] = std::minmax_element(times.begin(), times.end());
        const double max_ms = std::max(1.0, static_cast<double>(*max_it) / 1000.0);
        const double scale_ms = std::max(max_ms, 34.0);
        const double plot_height = plot.height();
        const auto y_for = [&](double ms) {
            return plot.bottom() - (ms / scale_ms) * plot_height;
        };

        painter.setFont(Spotlight::Font(10, 500));
        const std::array<std::pair<double, const char*>, 4> marks{{
            {16.7, "16.7"},
            {33.4, "33.4"},
            {50.0, "50"},
            {100.0, "100"},
        }};
        for (const auto& [ms, label] : marks) {
            if (ms > scale_ms) {
                continue;
            }
            const double y = y_for(ms);
            QColor line = ms <= 16.7 ? Color::WithAlpha(Color::Success(), 0x50)
                                     : ms <= 33.4 ? Color::WithAlpha(Color::Warning(), 0x60)
                                                  : Color::WithAlpha(Color::Destructive(), 0x70);
            QPen pen(line, 1, Qt::DashLine);
            painter.setPen(pen);
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
            painter.setPen(Color::TextMuted());
            painter.drawText(QRectF(4, y - 9, 50, 18), Qt::AlignRight | Qt::AlignVCenter,
                             QString::fromUtf8(label));
        }
        painter.setPen(Color::TextMuted());
        painter.drawText(QRectF(card.left() + 8, card.bottom() - 24, 60, 18),
                         Qt::AlignLeft | Qt::AlignVCenter, tr("%1 ms").arg(max_ms, 0, 'f', 1));

        const QRectF clip = plot.adjusted(-1, -1, 1, 1);
        painter.save();
        painter.setClipRect(clip);
        const qreal width = plot.width();
        const int columns = std::max(1, static_cast<int>(width));
        if (times.size() <= static_cast<size_t>(columns) * 2) {
            QPolygonF line;
            line.reserve(static_cast<int>(times.size()));
            for (size_t i = 0; i < times.size(); ++i) {
                const qreal x = times.size() == 1
                                    ? plot.center().x()
                                    : plot.left() + width * static_cast<qreal>(i) /
                                                         static_cast<qreal>(times.size() - 1);
                line << QPointF(x, y_for(static_cast<double>(times[i]) / 1000.0));
            }
            painter.setPen(QPen(Color::Accent(), 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawPolyline(line);
        } else {
            const size_t bucket = (times.size() + columns - 1) / columns;
            painter.setPen(QPen(Color::WithAlpha(Color::Accent(), 0x50), 1));
            for (int col = 0; col < columns; ++col) {
                const size_t begin = static_cast<size_t>(col) * bucket;
                if (begin >= times.size()) {
                    break;
                }
                const size_t end = std::min(times.size(), begin + bucket);
                const auto [lo, hi] = std::minmax_element(times.begin() + begin, times.begin() + end);
                const qreal x = plot.left() + static_cast<qreal>(col) + 0.5;
                const qreal y_lo = y_for(static_cast<double>(*lo) / 1000.0);
                const qreal y_hi = y_for(static_cast<double>(*hi) / 1000.0);
                painter.drawLine(QPointF(x, y_lo), QPointF(x, y_hi));
            }
            painter.setPen(QPen(Color::Accent(), 1.5));
            QPolygonF line;
            for (int col = 0; col < columns; ++col) {
                const size_t begin = static_cast<size_t>(col) * bucket;
                if (begin >= times.size()) {
                    break;
                }
                const size_t end = std::min(times.size(), begin + bucket);
                const auto hi = std::max_element(times.begin() + begin, times.begin() + end);
                const qreal x = plot.left() + static_cast<qreal>(col) + 0.5;
                line << QPointF(x, y_for(static_cast<double>(*hi) / 1000.0));
            }
            painter.setBrush(Qt::NoBrush);
            painter.drawPolyline(line);
        }
        painter.restore();

        painter.setPen(QPen(Color::StrokeSubtle(), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(plot.adjusted(-0.5, -0.5, 0.5, 0.5), 6, 6);
    }

private:
    std::vector<u32> times;
};

QString ValueText(double value, const char* unit, bool bytes) {
    if (bytes) {
        return MibFromBytes(value);
    }
    const QString u = QString::fromUtf8(unit);
    if (u == QStringLiteral("fps")) {
        return QStringLiteral("%1 FPS").arg(value, 0, 'f', 1);
    }
    if (u == QStringLiteral("ms")) {
        return QStringLiteral("%1 ms").arg(value, 0, 'f', 1);
    }
    if (value == std::round(value)) {
        return QStringLiteral("%1").arg(value, 0, 'f', 0);
    }
    return QStringLiteral("%1").arg(value, 0, 'f', 1);
}

} // namespace

int TasBenchmarkDialog::Look::px(int television, int tablet, int portrait) const {
    return active ? television : tablet > 0 ? tablet : portrait;
}

TasBenchmarkDialog::TasBenchmarkDialog(Common::TasBenchmark::Report report_, QWidget* parent)
    : Spotlight::Dialog(parent), report{std::move(report_)} {
    const Spotlight::ToolsDialogLayout ui_look(this);
    look.active = ui_look.active;
    setWindowTitle(tr("TAS Benchmark"));
    setObjectName(QStringLiteral("TasBenchmarkDialog"));
    SetIcon(u"gauge", Color::Accent());
    if (ui_look.active) {
        SetCardWidth(ui_look.CardWidth(940, 1120, 720));
    } else {
        setFixedWidth(900);
    }
    QString subtitle = QStringLiteral("%1 · %2 frames")
                           .arg(QString::fromStdString(report.metadata.game_title),
                                QString::number(report.stats.frames));
    if (!report.metadata.build_version.empty()) {
        subtitle += QStringLiteral(" · %1")
                        .arg(QString::fromStdString(report.metadata.build_version));
    }
    SetSubtitle(subtitle);

    const auto loaded = TasBenchmarkFiles::Load(
        TasBenchmarkFiles::BaselinePath(report.metadata.program_id));
    if (loaded) {
        baseline = loaded;
        baseline_source = TasBenchmarkFiles::BaselinePath(report.metadata.program_id).string();
    }

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMinimumHeight(560);
    auto* body = new QWidget(scroll);
    scroll->setWidget(body);
    root->addWidget(scroll, 1);

    BuildUi(body);
}

QLabel* TasBenchmarkDialog::MakeSectionTitle(const QString& text, const Look&) const {
    auto* label = new QLabel(text);
    label->setFont(Spotlight::Font(look.active ? 20 : 15, 600));
    label->setTextFormat(Qt::PlainText);
    Spotlight::SetTextColor(label, Color::Text());
    return label;
}

QLabel* TasBenchmarkDialog::MakeBodyText(const QString& text, const Look&) const {
    auto* label = new QLabel(text);
    label->setFont(Spotlight::Font(look.active ? 16 : 12, 400));
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    Spotlight::SetTextColor(label, Color::TextSecondary());
    return label;
}

void TasBenchmarkDialog::BuildUi(QWidget* body) {
    const Spotlight::ToolsDialogLayout ui_look(this);
    auto* layout = new QVBoxLayout(body);
    const int margin = ui_look.active ? ui_look.Px(26, 18, 16) : 4;
    layout->setContentsMargins(margin, margin / 2, margin, margin);
    layout->setSpacing(ui_look.active ? ui_look.Px(20, 14, 14) : 16);

    BuildSummary(layout, look);

    layout->addWidget(MakeSectionTitle(tr("Frame times"), look));
    layout->addWidget(new FrameTimeGraph(report.frame_times_us, body));

    layout->addWidget(MakeSectionTitle(tr("Stall causes"), look));
    QString stall_text;
    if (report.stalls.empty()) {
        stall_text = tr("No stall causes were counted during this run.");
    } else {
        const double total_ms = TotalStallMs(report);
        QStringList lines;
        lines.reserve(static_cast<qsizetype>(std::min<size_t>(report.stalls.size(), 8)));
        for (size_t i = 0; i < report.stalls.size() && i < 8; ++i) {
            const StallTotal& stall = report.stalls[i];
            const double ms = static_cast<double>(stall.nanoseconds) / 1'000'000.0;
            const double share = total_ms > 0.0 ? ms / total_ms * 100.0 : 0.0;
            lines.push_back(tr("%1: %2 ms (%3%)")
                                .arg(CauseLabel(stall.name))
                                .arg(ms, 0, 'f', 1)
                                .arg(share, 0, 'f', 0));
        }
        stall_text = lines.join(QStringLiteral("  ·  "));
    }
    auto* stalls = MakeBodyText(stall_text, look);
    layout->addWidget(stalls);

    BuildComparison(layout, look);
    BuildRecommendations(layout, look);

    auto* footer = new QHBoxLayout;
    footer->setContentsMargins(margin, 0, margin, margin);
    footer->setSpacing(10);
    auto* save_report = new Spotlight::PillButton(tr("Save Report…"), {}, Spotlight::PillButton::Kind::Control,
                                                 40, this);
    auto* save_baseline = new Spotlight::PillButton(tr("Save as Baseline"), {},
                                                    Spotlight::PillButton::Kind::Control, 40, this);
    auto* load_baseline = new Spotlight::PillButton(tr("Load Baseline…"), {},
                                                    Spotlight::PillButton::Kind::Control, 40, this);
    auto* close = new Spotlight::PillButton(tr("Close"), {}, Spotlight::PillButton::Kind::Accent, 40,
                                            this);
    connect(save_report, &QAbstractButton::clicked, this, &TasBenchmarkDialog::SaveReport);
    connect(save_baseline, &QAbstractButton::clicked, this, &TasBenchmarkDialog::SaveAsBaseline);
    connect(load_baseline, &QAbstractButton::clicked, this, &TasBenchmarkDialog::LoadBaseline);
    connect(close, &QAbstractButton::clicked, this, &QDialog::accept);
    footer->addWidget(save_report);
    footer->addWidget(save_baseline);
    footer->addWidget(load_baseline);
    footer->addStretch(1);
    footer->addWidget(close);
    layout->addLayout(footer);
}

void TasBenchmarkDialog::BuildSummary(QVBoxLayout* layout, const Look&) {
    const Spotlight::ToolsDialogLayout ui_look(this);
    auto* grid = new QGridLayout;
    grid->setSpacing(12);

    const Stats& s = report.stats;
    const MemoryStats& m = report.memory;
    const PipelineCounts& p = report.pipelines;
    const bool have_frames = s.frames != 0;

    const QString memory_detail =
        tr("Avg %1 · low available %2")
            .arg(Mib(static_cast<u64>(m.ram_average)), Mib(m.ram_available_low));
    const QString vram_detail =
        m.vram_budget != 0 ? tr("Avg %1 of %2 budget").arg(Mib(static_cast<u64>(m.vram_average)),
                                                           Mib(m.vram_budget))
                           : tr("Avg %1").arg(Mib(static_cast<u64>(m.vram_average)));
    const QString stutter_detail =
        tr("%1% of frames · >50 ms %2 · >100 ms %3")
            .arg(s.stutter_percent, 0, 'f', 1)
            .arg(s.stutters_over_50ms)
            .arg(s.stutters_over_100ms);
    const QString pipeline_detail =
        tr("Cached %1 · lowered programs %2")
            .arg(p.graphics_prebuilt + p.graphics_background + p.graphics_recorded +
                     p.compute_prebuilt)
            .arg(p.ProgramLowerings());
    const QString driver_detail =
        tr("%1 binaries · %2 rejected · JIT %3 blocks (%4 ms)")
            .arg(p.driver_binary)
            .arg(p.driver_rejected)
            .arg(p.jit_blocks)
            .arg(static_cast<double>(p.jit_compile_ns) / 1'000'000.0, 0, 'f', 1);

    const struct {
        QString title;
        QString value;
        QString detail;
    } cards[] = {
        {tr("Average FPS"), have_frames ? QStringLiteral("%1").arg(s.average_fps, 0, 'f', 1)
                                        : QStringLiteral("—"),
         tr("%1 frames in %2 s").arg(s.frames).arg(s.duration_s, 0, 'f', 2)},
        {tr("1% Low FPS"), have_frames ? QStringLiteral("%1").arg(s.low_1pct_fps, 0, 'f', 1)
                                       : QStringLiteral("—"),
         tr("0.1% low %1 FPS").arg(s.low_0_1pct_fps, 0, 'f', 1)},
        {tr("P99 frame time"), have_frames ? QStringLiteral("%1 ms").arg(s.p99_ms, 0, 'f', 2)
                                           : QStringLiteral("—"),
         tr("Median %1 · max %2 ms").arg(s.median_ms, 0, 'f', 2).arg(s.max_ms, 0, 'f', 2)},
        {tr("Stutters >33 ms"),
         have_frames ? QString::number(s.stutters_over_33ms) : QStringLiteral("—"),
         stutter_detail},
        {tr("RAM peak"), m.ram_peak != 0 ? Mib(m.ram_peak) : QStringLiteral("—"), memory_detail},
        {tr("VRAM peak"), m.vram_peak != 0 ? Mib(m.vram_peak) : QStringLiteral("—"),
         vram_detail},
        {tr("New pipelines"), QString::number(p.NewPipelines()), pipeline_detail},
        {tr("Driver compiles"), QString::number(p.driver_compiled), driver_detail},
    };

    int index = 0;
    for (const auto& card : cards) {
        const int column = index % MetricCardColumns;
        const int row = index / MetricCardColumns;
        grid->addWidget(MakeMetricCard(card.title, card.value, card.detail, ui_look), row, column);
        ++index;
    }
    for (int column = 0; column < MetricCardColumns; ++column) {
        grid->setColumnStretch(column, 1);
    }
    layout->addLayout(grid);
}

void TasBenchmarkDialog::BuildComparison(QVBoxLayout* layout, const Look&) {
    layout->addWidget(MakeSectionTitle(tr("Comparison"), look));
    comparison_summary = MakeBodyText(QString{}, look);
    layout->addWidget(comparison_summary);
    comparison_notes = MakeBodyText(QString{}, look);
    layout->addWidget(comparison_notes);
    comparison_body = new QWidget;
    comparison_grid = new QGridLayout(comparison_body);
    comparison_grid->setContentsMargins(0, 0, 0, 0);
    comparison_grid->setHorizontalSpacing(18);
    comparison_grid->setVerticalSpacing(8);
    layout->addWidget(comparison_body);
    RefreshComparison();
}

void TasBenchmarkDialog::RefreshComparison() {
    while (QLayoutItem* item = comparison_grid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    QStringList current_parts;
    if (!report.metadata.build_version.empty()) {
        current_parts.push_back(QString::fromStdString(report.metadata.build_version));
    }
    if (!report.metadata.created_utc.empty()) {
        current_parts.push_back(QString::fromStdString(report.metadata.created_utc));
    }
    if (!report.metadata.tas_script.empty()) {
        current_parts.push_back(QString::fromStdString(report.metadata.tas_script));
    }
    const QString current_line =
        tr("Current run: %1").arg(current_parts.join(QStringLiteral(" · ")));
    if (!baseline) {
        comparison_summary->setText(current_line);
        comparison_notes->setVisible(false);
        auto* none = MakeBodyText(tr("No baseline is saved for this game yet. Use Save as Baseline "
                                     "to keep this run for future comparisons."),
                                  look);
        comparison_grid->addWidget(none, 0, 0, 1, 5);
        return;
    }

    const Comparison comparison = Compare(report, *baseline, 3.0);
    QString summary = tr("Baseline: %1")
                          .arg(!comparison.baseline_name.empty()
                                   ? QString::fromStdString(comparison.baseline_name)
                                   : QString::fromStdString(baseline_source));
    if (!comparison.comparable) {
        summary += tr(" · settings differ, compare with care");
    }
    comparison_summary->setText(current_line + QLatin1Char('\n') + summary);
    if (!comparison.notes.empty()) {
        QStringList notes;
        for (const auto& note : comparison.notes) {
            notes.push_back(QString::fromStdString(note));
        }
        comparison_notes->setText(notes.join(QStringLiteral(" · ")));
        comparison_notes->setVisible(true);
    } else {
        comparison_notes->setVisible(false);
    }

    const QStringList headers{tr("Metric"), tr("Baseline"), tr("Current"), tr("Change"),
                              tr("Result")};
    for (int column = 0; column < headers.size(); ++column) {
        auto* label = new QLabel(headers[column]);
        label->setFont(Spotlight::Font(look.active ? 15 : 11, 600));
        Spotlight::SetTextColor(label, Color::TextMuted());
        comparison_grid->addWidget(label, 0, column);
    }

    struct Row {
        QString name;
        MetricDelta delta;
        bool bytes{};
    };
    const std::array<Row, 9> rows{{
        {tr("Average FPS"), comparison.average_fps, false},
        {tr("1% low FPS"), comparison.low_1pct_fps, false},
        {tr("P99 frame time"), comparison.p99_ms, false},
        {tr("Stutters >33 ms"), comparison.stutters_over_33ms, false},
        {tr("New pipelines"), comparison.new_pipelines, false},
        {tr("Program lowerings"), comparison.program_lowerings, false},
        {tr("Total stall time"), comparison.total_stall_ms, false},
        {tr("RAM peak"), comparison.ram_peak, true},
        {tr("VRAM peak"), comparison.vram_peak, true},
    }};
    int row_index = 1;
    for (const Row& row : rows) {
        auto* name = new QLabel(row.name);
        name->setFont(Spotlight::Font(look.active ? 16 : 12, 500));
        Spotlight::SetTextColor(name, Color::Text());
        comparison_grid->addWidget(name, row_index, 0);

        auto* base = new QLabel(ValueText(row.delta.baseline, row.delta.unit, row.bytes));
        base->setFont(Spotlight::Font(look.active ? 16 : 12, 500));
        Spotlight::SetTextColor(base, Color::TextSecondary());
        comparison_grid->addWidget(base, row_index, 1);

        auto* current = new QLabel(ValueText(row.delta.current, row.delta.unit, row.bytes));
        current->setFont(Spotlight::Font(look.active ? 16 : 12, 600));
        Spotlight::SetTextColor(current, Color::Text());
        comparison_grid->addWidget(current, row_index, 2);

        auto* change = new QLabel(QStringLiteral("%1%2%")
                                      .arg(row.delta.delta_percent >= 0 ? QStringLiteral("+")
                                                                        : QString{},
                                           QString::number(row.delta.delta_percent, 'f', 1)));
        change->setFont(Spotlight::Font(look.active ? 16 : 12, 500));
        Spotlight::SetTextColor(change, Color::TextSecondary());
        comparison_grid->addWidget(change, row_index, 3);

        auto* verdict = new QLabel(VerdictText(row.delta.verdict));
        verdict->setAlignment(Qt::AlignCenter);
        verdict->setFont(Spotlight::Font(look.active ? 15 : 11, 600));
        verdict->setContentsMargins(10, 3, 10, 3);
        verdict->setAttribute(Qt::WA_StyledBackground);
        verdict->setStyleSheet(QStringLiteral("background: %1; color: %2; border-radius: 10px;")
                                   .arg(Spotlight::CssColor(VerdictBackground(row.delta.verdict)),
                                        Spotlight::CssColor(VerdictColor(row.delta.verdict))));
        comparison_grid->addWidget(verdict, row_index, 4);
        ++row_index;
    }
    comparison_grid->setColumnStretch(0, 3);
    comparison_grid->setColumnStretch(1, 2);
    comparison_grid->setColumnStretch(2, 2);
    comparison_grid->setColumnStretch(3, 2);
    comparison_grid->setColumnStretch(4, 1);
}

void TasBenchmarkDialog::BuildRecommendations(QVBoxLayout* layout, const Look&) {
    layout->addWidget(MakeSectionTitle(tr("Tuning suggestions"), look));
    const auto suggestions = Recommend(report);
    if (suggestions.empty()) {
        layout->addWidget(
            MakeBodyText(tr("No tuning suggestions: the run was steady and stayed within memory "
                            "limits."),
                         look));
        return;
    }
    for (const Recommendation& recommendation : suggestions) {
        auto* title = new QLabel(QString::fromStdString(recommendation.title));
        title->setFont(Spotlight::Font(look.active ? 17 : 13, 600));
        Spotlight::SetTextColor(title, Color::Text());
        layout->addWidget(title);
        auto* detail = MakeBodyText(QString::fromStdString(recommendation.detail), look);
        layout->addWidget(detail);
    }
}

void TasBenchmarkDialog::SaveReport() {
    const QString suggested = QString::fromStdString(
        TasBenchmarkFiles::AutoReportPath(report.metadata.program_id).string());
    const QString path = QFileDialog::getSaveFileName(this, tr("Save Benchmark Report"), suggested,
                                                      tr("Cherimoya Benchmark (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    std::string error;
    if (!TasBenchmarkFiles::Save(report, std::filesystem::path{path.toStdString()}, &error)) {
        QMessageBox::warning(this, tr("Save Benchmark Report"),
                             tr("Could not save the report: %1")
                                 .arg(QString::fromStdString(error)));
        return;
    }
    comparison_summary->setToolTip(tr("Saved to %1").arg(path));
}

void TasBenchmarkDialog::SaveAsBaseline() {
    const auto path = TasBenchmarkFiles::BaselinePath(report.metadata.program_id);
    std::string error;
    if (!TasBenchmarkFiles::Save(report, path, &error)) {
        QMessageBox::warning(this, tr("Save Baseline"),
                             tr("Could not save the baseline: %1")
                                 .arg(QString::fromStdString(error)));
        return;
    }
    baseline = report;
    baseline_source = path.string();
    RefreshComparison();
}

void TasBenchmarkDialog::LoadBaseline() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load Benchmark Baseline"),
        QString::fromStdString(TasBenchmarkFiles::BenchmarkDir().string()),
        tr("Cherimoya Benchmark (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    std::string error;
    auto loaded = TasBenchmarkFiles::Load(std::filesystem::path{path.toStdString()}, &error);
    if (!loaded) {
        QMessageBox::warning(this, tr("Load Baseline"),
                             tr("Could not load the baseline: %1")
                                 .arg(QString::fromStdString(error)));
        return;
    }
    baseline = std::move(loaded);
    baseline_source = path.toStdString();
    RefreshComparison();
}
