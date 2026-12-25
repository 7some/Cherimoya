// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QRect>
#include <QSize>
#include <QString>

#include "lichii/compatibility_catalog.h"

class QPainter;

/// The pill that shows a game's community compatibility status from lichii.zortos.me.
/// Badges are only shown for entries that were explicitly allowed to be looked up and that
/// matched one local title uniquely.
namespace CompatibilityBadge {

inline constexpr int Height = 22;
inline constexpr int CompactHeight = 18;

/// The status the badge displays: the catalog entry's overall status.
QString Status(const CompatibilityCatalog::Game& game);

/// The palette color for a status; unknown statuses fall back to the untested color.
QColor Color(const QString& status);

/// The badge's natural size for a status.
QSize Size(const QString& status, bool compact = false);

/// The badge's width for a status in at most max_width: the whole label, an elided one, or 0
/// when even a compact pill does not fit.
int Width(const QString& status, int max_width, bool compact = false);

/// Paints a status pill in rect. The text is elided when rect is narrower than Size().
void Paint(QPainter& painter, const QRect& rect, const QString& status);

/// The tooltip with status, median, report count and best known setup.
QString ToolTip(const CompatibilityCatalog::Game& game);

/// The status for screen readers, which cannot see the pill's color.
QString AccessibleName(const CompatibilityCatalog::Game& game);

} // namespace CompatibilityBadge
