// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStringList>

#include "qt_common/game_list/game_list_p.h"

namespace Cherimoya {

enum class LibraryPlatform { All, Switch2, Switch1 };
enum class LibrarySort {
    Recent,
    Name,
    NameReverse,
    PlayTime,
    PlayTimeReverse,
    Size,
    SizeReverse,
    Console,
    ConsoleReverse,
    FileType,
    FileTypeReverse,
    Compatibility,
    CompatibilityReverse,
};

/// True for either direction of the compatibility sort.
inline bool IsCompatibilitySort(LibrarySort sort) {
    return sort == LibrarySort::Compatibility || sort == LibrarySort::CompatibilityReverse;
}

/// The sort menu key for compatibility sorting, shared by the list and its controls.
inline QString CompatibilitySortName() {
    return QCoreApplication::translate("Cherimoya", "Compatibility");
}

/// The short label shown on the library sort button.
inline QString LibrarySortButtonLabel(LibrarySort sort) {
    const auto text = [](const char* source) {
        return QCoreApplication::translate("Cherimoya", source);
    };
    switch (sort) {
    case LibrarySort::Recent:
        return text("Recently played");
    case LibrarySort::Name:
        return text("Name");
    case LibrarySort::NameReverse:
        return text("Name (Z–A)");
    case LibrarySort::PlayTime:
        return text("Play time");
    case LibrarySort::PlayTimeReverse:
        return text("Play time (least)");
    case LibrarySort::Size:
        return text("Size");
    case LibrarySort::SizeReverse:
        return text("Size (smallest)");
    case LibrarySort::Console:
        return text("Console");
    case LibrarySort::ConsoleReverse:
        return text("Console (Switch 1)");
    case LibrarySort::FileType:
        return text("File type");
    case LibrarySort::FileTypeReverse:
        return text("File type (Z–A)");
    case LibrarySort::Compatibility:
        return CompatibilitySortName();
    case LibrarySort::CompatibilityReverse:
        return text("Compatibility (worst)");
    }
    return {};
}

/// The full label shown in the sort menu and Big Picture sort choices.
inline QString LibrarySortMenuLabel(LibrarySort sort) {
    const auto text = [](const char* source) {
        return QCoreApplication::translate("Cherimoya", source);
    };
    switch (sort) {
    case LibrarySort::Recent:
        return text("Recently played");
    case LibrarySort::Name:
        return text("Name (A–Z)");
    case LibrarySort::NameReverse:
        return text("Name (Z–A)");
    case LibrarySort::PlayTime:
        return text("Play time (most first)");
    case LibrarySort::PlayTimeReverse:
        return text("Play time (least first)");
    case LibrarySort::Size:
        return text("Size (largest first)");
    case LibrarySort::SizeReverse:
        return text("Size (smallest first)");
    case LibrarySort::Console:
        return text("Console (Switch 2 first)");
    case LibrarySort::ConsoleReverse:
        return text("Console (Switch 1 first)");
    case LibrarySort::FileType:
        return text("File type (A–Z)");
    case LibrarySort::FileTypeReverse:
        return text("File type (Z–A)");
    case LibrarySort::Compatibility:
        return text("Compatibility (best first)");
    case LibrarySort::CompatibilityReverse:
        return text("Compatibility (worst first)");
    }
    return {};
}

inline LibraryPlatform PlatformOf(const QModelIndex& game) {
    if (game.data(GameListItemPath::ProgramIdRole).toULongLong() == 0) {
        return LibraryPlatform::All;
    }
    return game.data(GameListItemPath::Switch2Role).toBool() ? LibraryPlatform::Switch2
                                                             : LibraryPlatform::Switch1;
}

inline void CopyLibraryGames(QStandardItemModel& destination, const QStandardItemModel& library) {
    destination.clear();
    const auto copy = [&](const auto& visit, const QStandardItem* parent) -> void {
        for (int i = 0; i < parent->rowCount(); ++i) {
            const auto* item = parent->child(i);
            const auto type = item->data(GameListItem::TypeRole).value<GameListItemType>();
            if (type == GameListItemType::Game) {
                destination.appendRow(item->clone());
            } else if (type != GameListItemType::Favorites) {
                visit(visit, item);
            }
        }
    };
    copy(copy, library.invisibleRootItem());
}

inline bool ContainsAllWords(const QString& haystack, const QString& userinput) {
    const QStringList userinput_split = userinput.split(QLatin1Char{' '}, Qt::SkipEmptyParts);
    return std::all_of(userinput_split.begin(), userinput_split.end(),
                       [&haystack](const QString& s) { return haystack.contains(s); });
}

inline bool FilterMatches(const QString& filter, const QStandardItem* item) {
    if (filter.isEmpty())
        return true;

    auto const sluggify = [](const QString& s) {
        QString o(s.normalized(QString::NormalizationForm_D).toLower());
        return o.replace(QRegularExpression(QStringLiteral("[^a-z\\s]")), QStringLiteral(""));
    };

    const auto norm_filter = sluggify(filter);
    const auto program_id = item->data(GameListItemPath::ProgramIdRole).toULongLong();
    const QString file_path = sluggify(item->data(GameListItemPath::FullPathRole).toString());
    const QString file_title = sluggify(item->data(GameListItemPath::TitleRole).toString());
    const QString file_program_id = QStringLiteral("%1").arg(program_id, 16, 16, QLatin1Char{'0'});
    const QString file_name = sluggify(file_path.mid(file_path.lastIndexOf(QLatin1Char{'/'}) + 1) +
                                       QLatin1Char{' '} + file_title);
    return (ContainsAllWords(file_name, norm_filter) ||
            ContainsAllWords(file_title, norm_filter)) ||
           (file_program_id.size() == 16 && file_program_id.contains(norm_filter));
}

} // namespace Cherimoya

Q_DECLARE_METATYPE(Cherimoya::LibraryPlatform)
Q_DECLARE_METATYPE(Cherimoya::LibrarySort)
