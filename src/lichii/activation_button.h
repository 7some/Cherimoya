// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractButton>
#include <QKeyEvent>

/// An abstract button that also activates on Enter and Return, which QAbstractButton leaves to
/// QDialog's default-button handling.
class ActivationButton : public QAbstractButton {
public:
    explicit ActivationButton(QWidget* parent = nullptr) : QAbstractButton(parent) {}

protected:
    void keyPressEvent(QKeyEvent* event) override {
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) &&
            (event->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier) {
            if (!event->isAutoRepeat() && isEnabled()) {
                click();
            }
            event->accept();
            return;
        }
        QAbstractButton::keyPressEvent(event);
    }
};
