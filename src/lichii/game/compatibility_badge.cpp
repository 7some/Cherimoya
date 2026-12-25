// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>

#include <QCoreApplication>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QStringList>

#include "lichii/game/compatibility_badge.h"
#include "lichii/spotlight/theme.h"

namespace CompatibilityBadge {

namespace {

struct Metrics {
    int height;
    int padding;
    int pixel_size;
};
constexpr Metrics Full{Height, 8, 12};
constexpr Metrics Compact{CompactHeight, 6, 10};

const Metrics& MetricsFor(bool compact) {
    return compact ? Compact : Full;
}

const QFont& BadgeFont(bool compact) {
    static const QFont full = Spotlight::Font(Full.pixel_size, 600);
    static const QFont small = Spotlight::Font(Compact.pixel_size, 600);
    return compact ? small : full;
}

QString Description(const QString& status) {
    const auto text = [](const char* source) {
        return QCoreApplication::translate("CompatibilityBadge", source);
    };
    if (status == QStringLiteral("Perfect")) {
        return text("No issues found during testing.");
    }
    if (status == QStringLiteral("Playable")) {
        return text("Can be finished with minor issues.");
    }
    if (status == QStringLiteral("Runs")) {
        return text("Starts and plays, but major issues stop progress.");
    }
    if (status == QStringLiteral("Loads")) {
        return text("Reaches a menu or scene, then stops.");
    }
    if (status == QStringLiteral("Unplayable")) {
        return text("Crashes on boot or shows a black screen.");
    }
    if (status == QStringLiteral("Untested")) {
        return text("No compatibility reports yet.");
    }
    return {};
}

} // namespace

QString FilterLabel(Filter filter) {
    const auto text = [](const char* source) {
        return QCoreApplication::translate("CompatibilityBadge", source);
    };
    switch (filter) {
    case Filter::All:
        return text("All games");
    case Filter::Playable:
        return text("Playable");
    case Filter::Ingame:
        return text("Ingame");
    case Filter::Boots:
        return text("Boots");
    case Filter::Nothing:
        return text("Nothing");
    case Filter::HideUntested:
        return text("Hide untested");
    }
    return {};
}

bool MatchesFilter(const QString& status, Filter filter) {
    switch (filter) {
    case Filter::All:
        return true;
    case Filter::Playable:
        return status == QStringLiteral("Perfect") || status == QStringLiteral("Playable");
    case Filter::Ingame:
        return status == QStringLiteral("Runs");
    case Filter::Boots:
        return status == QStringLiteral("Loads");
    case Filter::Nothing:
        return status == QStringLiteral("Unplayable");
    case Filter::HideUntested:
        return !status.isEmpty() && status != QStringLiteral("Untested");
    }
    return false;
}

int SortRank(const QString& status) {
    if (status == QStringLiteral("Perfect")) {
        return 0;
    }
    if (status == QStringLiteral("Playable")) {
        return 1;
    }
    if (status == QStringLiteral("Runs")) {
        return 2;
    }
    if (status == QStringLiteral("Loads")) {
        return 3;
    }
    if (status == QStringLiteral("Unplayable")) {
        return 4;
    }
    if (status == QStringLiteral("Untested")) {
        return 5;
    }
    return 6;
}

QString Status(const CompatibilityCatalog::Game& game) {
    return game.status;
}

QColor Color(const QString& status) {
    if (status == QStringLiteral("Perfect")) {
        return QColor(0x25, 0xa5, 0x6f);
    }
    if (status == QStringLiteral("Playable")) {
        return QColor(0x77, 0xbf, 0x63);
    }
    if (status == QStringLiteral("Runs")) {
        return QColor(0xef, 0xb6, 0x38);
    }
    if (status == QStringLiteral("Loads")) {
        return QColor(0xef, 0x71, 0x33);
    }
    if (status == QStringLiteral("Unplayable")) {
        return QColor(0xb4, 0xb4, 0xc0);
    }
    return QColor(0x41, 0x41, 0x49);
}

QSize Size(const QString& status, bool compact) {
    const Metrics& metrics = MetricsFor(compact);
    const int text_width = static_cast<int>(
        std::ceil(QFontMetricsF(BadgeFont(compact)).horizontalAdvance(status)));
    return {text_width + metrics.padding * 2, metrics.height};
}

int Width(const QString& status, int max_width, bool compact) {
    if (max_width <= 0) {
        return 0;
    }
    const QSize natural = Size(status, compact);
    if (natural.width() <= max_width) {
        return natural.width();
    }
    return max_width >= natural.height() ? max_width : 0;
}

void Paint(QPainter& painter, const QRect& rect, const QString& status) {
    if (rect.isEmpty()) {
        return;
    }
    const bool compact = rect.height() <= CompactHeight;
    const Metrics& metrics = MetricsFor(compact);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(0, 0, 0, 0x28), 1));
    painter.setBrush(Color(status));
    painter.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5),
                            rect.height() / 2.0, rect.height() / 2.0);
    painter.setFont(BadgeFont(compact));
    // Dark text is readable on every bright status; the untested pill is the dark one.
    painter.setPen(status == QStringLiteral("Untested") ? QColor(0xf5, 0xf5, 0xf7)
                                                        : QColor(0x13, 0x15, 0x1a));
    const QRect text = rect.adjusted(metrics.padding, 0, -metrics.padding, 0);
    painter.drawText(text, Qt::AlignVCenter | Qt::AlignLeft,
                     QFontMetricsF(BadgeFont(compact))
                         .elidedText(status, Qt::ElideRight, std::max(0, text.width())));
    painter.restore();
}

QString ToolTip(const CompatibilityCatalog::Game& game) {
    const auto text = [](const char* source) {
        return QCoreApplication::translate("CompatibilityBadge", source);
    };
    QStringList lines;
    if (!game.status.isEmpty()) {
        const QString description = Description(game.status);
        lines.append(description.isEmpty()
                         ? text("Compatibility: %1").arg(game.status)
                         : text("Compatibility: %1 — %2").arg(game.status, description));
    }
    if (!game.median.isEmpty()) {
        lines.append(text("Median report outcome: %1").arg(game.median));
    }
    if (game.report_count > 0) {
        lines.append(QCoreApplication::translate("CompatibilityBadge",
                                                 "%n compatibility report(s)", nullptr,
                                                 game.report_count));
    } else if (!game.status.isEmpty() && game.status != QStringLiteral("Untested")) {
        lines.append(text("No compatibility reports yet."));
    }
    if (!game.best_outcome.isEmpty() && !game.best_setup.isEmpty()) {
        lines.append(text("Best result: %1 — %2").arg(game.best_outcome, game.best_setup));
    } else if (!game.best_outcome.isEmpty()) {
        lines.append(text("Best result: %1").arg(game.best_outcome));
    } else if (!game.best_setup.isEmpty()) {
        lines.append(text("Best setup: %1").arg(game.best_setup));
    }
    return lines.join(QLatin1Char('\n'));
}

QString AccessibleName(const CompatibilityCatalog::Game& game) {
    if (game.status.isEmpty()) {
        return {};
    }
    return QCoreApplication::translate("CompatibilityBadge", "Compatibility: %1")
        .arg(game.status);
}

} // namespace CompatibilityBadge
