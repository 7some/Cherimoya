// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QWidget>

#include "lichii/game/common.h"
#include "lichii/game/compatibility_badge.h"
#include "lichii/spotlight/big_picture.h"

class QAction;
class QAbstractButton;
class QActionGroup;
class QLabel;
class QMenu;

namespace Spotlight {

class LibraryHeader final : public QWidget {
    Q_OBJECT

public:
    LibraryHeader(QAction* grid, QAction* list, QMenu* artwork_size, QWidget* parent = nullptr);
    void SetCount(int games);
    void SetSort(Cherimoya::LibrarySort mode);
    void SetCompatibilityFilter(CompatibilityBadge::Filter filter);
    void SetCompatibilityAvailable(bool available);
    void SetFormFactor(BigPictureFormFactor factor, qreal tv_scale = 1.0);
    QWidget* ViewButtonsForPhone() const { return view_buttons; }

signals:
    void SortChanged(Cherimoya::LibrarySort sort);
    void CompatibilityFilterChanged(CompatibilityBadge::Filter filter);

private:
    QLabel* heading;
    QLabel* count;
    QAbstractButton* sort;
    QAbstractButton* compatibility_filter;
    QAbstractButton* size_button;
    QWidget* view_buttons;
    QActionGroup* sort_choices;
    QActionGroup* filter_choices;
    QAction* compatibility_sort_action = nullptr;
    bool compatibility_available = false;
    BigPictureFormFactor form_factor = BigPictureFormFactor::Desktop;
    qreal tv_scale = 1.0;
};

} // namespace Spotlight
