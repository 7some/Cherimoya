// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

/// Read-only access to the public game catalog on lichii.zortos.me.
///
/// Lookups are opt-in: a Client resolves nothing until it is enabled. Requests are plain
/// unauthenticated GETs of the search endpoint, with no cookies, credentials, redirects, HTTP
/// cache or automatic retries. Responses are capped in time and size, validated before use and
/// matched to a local game only when exactly one catalog title has the same normalized title.
namespace CompatibilityCatalog {

struct Game {
    qint64 sgdb_id{};
    QString slug;
    QString title;
    QString status;
    QString median;
    int report_count{};
    QString best_outcome;
    QString best_setup;
    QString latest_version;
    QString latest_at;
};

struct LookupResult {
    /// The normalized title that was looked up.
    QString key;
    /// True when the catalog returned a well-formed response.
    bool valid{false};
    /// True when exactly one catalog entry matched the title.
    bool matched{false};
    Game game;
};

struct ParseResult {
    /// True when the response has the expected shape.
    bool valid{false};
    bool matched{false};
    Game game;
};

/// Title comparison key: Unicode decomposition without combining marks, case folded, with
/// punctuation and symbols treated as word separators. Empty when the title has no text.
QString NormalizeTitle(QStringView title);

/// The GET request URL for a local title: page 1 of `/api/games`, sorted by title.
QUrl SearchUrl(const QString& title);

/// The public game page URL, or an empty URL when the slug does not form a safe HTTPS page URL
/// on the catalog site.
QUrl GamePageUrl(const QString& slug);

/// Validates a `/api/games` response and selects the entry whose normalized title equals
/// `NormalizeTitle(local_title)`. Zero or multiple equally matching entries select nothing.
ParseResult ParseSearchResponse(const QByteArray& body, int requested_page,
                                const QString& local_title);

class Client final : public QObject {
    Q_OBJECT

public:
    explicit Client(QObject* parent = nullptr);
    ~Client() override;

    /// Turns lookups on or off. Turning them off aborts pending requests and clears the session
    /// cache; no request is made while disabled.
    void SetEnabled(bool enabled);
    bool IsEnabled() const {
        return enabled_;
    }

    /// Forgets every cached result and aborts pending requests.
    void Clear();

    /// True when `normalized_key` has a completed lookup in the session cache. `matched` and
    /// `game` describe the cached result; failed lookups are cached as unmatched so they are
    /// not retried automatically.
    bool LookupCached(const QString& normalized_key, bool* matched = nullptr,
                      Game* game = nullptr) const;

    /// Queues one lookup of a local title. Duplicate titles, cached titles and disabled clients
    /// do nothing. At most two requests are in flight.
    void Resolve(const QString& title);

signals:
    void Resolved(const CompatibilityCatalog::LookupResult& result);

private:
    friend class ClientTest;
    explicit Client(QNetworkAccessManager* network, QObject* parent);

    struct Request {
        QString key;
        QString title;
    };
    struct CacheEntry {
        bool matched{false};
        Game game;
    };

    void StartNext();
    void Complete(const LookupResult& result);

    QNetworkAccessManager* network_ = nullptr;
    bool owns_network_ = false;
    bool enabled_ = false;
    QList<Request> queue_;
    QSet<QString> active_;
    QHash<QString, QPointer<QNetworkReply>> pending_;
    QHash<QString, CacheEntry> cache_;
};

} // namespace CompatibilityCatalog

Q_DECLARE_METATYPE(CompatibilityCatalog::Game)
Q_DECLARE_METATYPE(CompatibilityCatalog::LookupResult)
