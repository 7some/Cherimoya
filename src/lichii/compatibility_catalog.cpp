// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compatibility_catalog.h"

#include <cmath>
#include <memory>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStringList>
#include <QTimer>
#include <QUrlQuery>

namespace CompatibilityCatalog {

namespace {

constexpr auto Site = "https://lichii.zortos.me";
constexpr qsizetype ReplyLimit = 256 * 1024;
constexpr int RequestTimeoutMs = 20000;
constexpr int MaxParallelRequests = 2;
constexpr int MaxSearchTitle = 150;
constexpr int MaxResponseGames = 15;

const QStringList Outcomes{QStringLiteral("Perfect"), QStringLiteral("Playable"),
                           QStringLiteral("Runs"), QStringLiteral("Loads"),
                           QStringLiteral("Unplayable")};
const QStringList Statuses{QStringLiteral("Perfect"), QStringLiteral("Playable"),
                           QStringLiteral("Runs"), QStringLiteral("Loads"),
                           QStringLiteral("Unplayable"), QStringLiteral("Untested")};

bool HasControls(const QString& value) {
    for (const auto ch : value) {
        if (ch.category() == QChar::Other_Control && ch != QLatin1Char('\t') &&
            ch != QLatin1Char('\n') && ch != QLatin1Char('\r')) {
            return true;
        }
    }
    return false;
}

bool IsInteger(const QJsonValue& value, double minimum, double maximum, double* result = nullptr) {
    if (!value.isDouble()) {
        return false;
    }
    const double number = value.toDouble();
    if (!std::isfinite(number) || std::floor(number) != number || number < minimum ||
        number > maximum) {
        return false;
    }
    if (result != nullptr) {
        *result = number;
    }
    return true;
}

bool ReadRequiredText(const QJsonValue& value, int max_length, QString* out) {
    if (!value.isString()) {
        return false;
    }
    const QString text = value.toString();
    if (text.trimmed().isEmpty() || text.size() > max_length || HasControls(text)) {
        return false;
    }
    *out = text.trimmed();
    return true;
}

bool ReadNullableText(const QJsonValue& value, int max_length, QString* out) {
    if (value.isNull() || value.isUndefined()) {
        out->clear();
        return true;
    }
    if (!value.isString()) {
        return false;
    }
    const QString text = value.toString();
    if (text.size() > max_length || HasControls(text)) {
        return false;
    }
    *out = text.trimmed();
    return true;
}

bool ReadOutcome(const QJsonValue& value, QString* out) {
    if (!value.isString()) {
        return false;
    }
    const QString outcome = value.toString();
    if (!Outcomes.contains(outcome)) {
        return false;
    }
    *out = outcome;
    return true;
}

bool ValidSlug(const QString& slug) {
    if (slug.isEmpty() || slug.size() > 200) {
        return false;
    }
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9]+(?:-[A-Za-z0-9]+)*$"));
    return pattern.match(slug).hasMatch();
}

bool ParseGame(const QJsonValue& value, Game* game) {
    if (!value.isObject()) {
        return false;
    }
    const QJsonObject object = value.toObject();
    Game parsed;

    double number = 0;
    if (!IsInteger(object.value(QStringLiteral("sgdbId")), 1, 9007199254740991.0, &number)) {
        return false;
    }
    parsed.sgdb_id = static_cast<qint64>(number);

    if (!ReadRequiredText(object.value(QStringLiteral("title")), 1000, &parsed.title)) {
        return false;
    }
    if (!object.value(QStringLiteral("slug")).isString()) {
        return false;
    }
    parsed.slug = object.value(QStringLiteral("slug")).toString();
    if (!ValidSlug(parsed.slug)) {
        return false;
    }
    if (!object.value(QStringLiteral("status")).isString()) {
        return false;
    }
    parsed.status = object.value(QStringLiteral("status")).toString();
    if (!Statuses.contains(parsed.status)) {
        return false;
    }
    if (!ReadNullableText(object.value(QStringLiteral("median")), 100, &parsed.median)) {
        return false;
    }
    if (!parsed.median.isEmpty() && !Outcomes.contains(parsed.median)) {
        return false;
    }
    if (!IsInteger(object.value(QStringLiteral("reportCount")), 0, 1000000000.0, &number)) {
        return false;
    }
    parsed.report_count = static_cast<int>(number);

    const QJsonValue best = object.value(QStringLiteral("best"));
    if (!best.isNull() && !best.isUndefined()) {
        if (!best.isObject()) {
            return false;
        }
        const QJsonObject best_object = best.toObject();
        if (!ReadOutcome(best_object.value(QStringLiteral("outcome")), &parsed.best_outcome)) {
            return false;
        }
        if (!ReadNullableText(best_object.value(QStringLiteral("setup")), 300,
                              &parsed.best_setup)) {
            return false;
        }
    }
    if (!ReadNullableText(object.value(QStringLiteral("latestVersion")), 100,
                          &parsed.latest_version)) {
        return false;
    }
    if (!ReadNullableText(object.value(QStringLiteral("latestAt")), 64, &parsed.latest_at)) {
        return false;
    }

    *game = std::move(parsed);
    return true;
}

} // namespace

QString NormalizeTitle(QStringView title) {
    const QString source = title.toString();
    if (source.isEmpty()) {
        return {};
    }
    const QString decomposed = source.normalized(QString::NormalizationForm_D);
    QString normalized;
    normalized.reserve(decomposed.size());
    bool pending_space = false;
    for (const QChar ch : decomposed) {
        const auto category = ch.category();
        const bool mark = category == QChar::Mark_NonSpacing ||
                          category == QChar::Mark_SpacingCombining ||
                          category == QChar::Mark_Enclosing;
        if (mark) {
            // Accents on Latin letters are ignored so "Pokémon" matches "Pokemon", but marks
            // that change other scripts' letters, such as Japanese dakuten, are kept.
            if (!normalized.isEmpty() &&
                normalized.back().script() != QChar::Script_Latin) {
                normalized.append(ch);
            }
            continue;
        }
        if (ch.isLetterOrNumber()) {
            if (pending_space && !normalized.isEmpty()) {
                normalized.append(u' ');
            }
            normalized.append(ch);
            pending_space = false;
        } else if (!normalized.isEmpty()) {
            pending_space = true;
        }
    }
    return normalized.normalized(QString::NormalizationForm_C)
        .toCaseFolded()
        .normalized(QString::NormalizationForm_C)
        .trimmed();
}

QUrl SearchUrl(const QString& title) {
    QUrl url(QString::fromLatin1(Site) + QStringLiteral("/api/games"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("q"), title.trimmed());
    query.addQueryItem(QStringLiteral("page"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("sort"), QStringLiteral("title"));
    url.setQuery(query);
    return url;
}

QUrl GamePageUrl(const QString& slug) {
    if (!ValidSlug(slug)) {
        return {};
    }
    const QString path = QStringLiteral("/games/") + slug;
    const QUrl url(QString::fromLatin1(Site) + path);
    if (!url.isValid() || url.scheme() != QStringLiteral("https") ||
        url.host() != QStringLiteral("lichii.zortos.me") || url.port(-1) != -1 ||
        !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment() ||
        url.path() != path) {
        return {};
    }
    return url;
}

ParseResult ParseSearchResponse(const QByteArray& body, int requested_page,
                                const QString& local_title) {
    ParseResult result;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return result;
    }
    const QJsonObject object = document.object();
    if (!object.value(QStringLiteral("games")).isArray()) {
        return result;
    }
    const QJsonArray entries = object.value(QStringLiteral("games")).toArray();
    if (entries.size() > MaxResponseGames) {
        return result;
    }
    double number = 0;
    if (!IsInteger(object.value(QStringLiteral("page")), 1, 10000, &number) ||
        static_cast<int>(number) != requested_page) {
        return result;
    }
    if (!IsInteger(object.value(QStringLiteral("pageCount")), 1, 10000, &number)) {
        return result;
    }

    QList<Game> games;
    games.reserve(entries.size());
    for (const auto& entry : entries) {
        Game game;
        if (!ParseGame(entry, &game)) {
            return result;
        }
        games.append(std::move(game));
    }
    result.valid = true;

    const QString key = NormalizeTitle(local_title);
    if (key.isEmpty()) {
        return result;
    }
    int matches = 0;
    for (const auto& game : games) {
        if (NormalizeTitle(game.title) == key) {
            ++matches;
            result.matched = true;
            result.game = game;
        }
    }
    if (matches != 1) {
        result.matched = false;
        result.game = {};
    }
    return result;
}

Client::Client(QObject* parent)
    : QObject(parent), network_(new QNetworkAccessManager(this)), owns_network_(true) {
    qRegisterMetaType<CompatibilityCatalog::Game>();
    qRegisterMetaType<CompatibilityCatalog::LookupResult>();
}

Client::Client(QNetworkAccessManager* network, QObject* parent)
    : QObject(parent),
      network_(network ? network : new QNetworkAccessManager(this)),
      owns_network_(network == nullptr) {
    qRegisterMetaType<CompatibilityCatalog::Game>();
    qRegisterMetaType<CompatibilityCatalog::LookupResult>();
}

Client::~Client() {
    Clear();
    if (owns_network_ && network_ != nullptr) {
        delete network_;
    }
}

void Client::SetEnabled(bool enabled) {
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    if (!enabled) {
        Clear();
    }
}

void Client::Clear() {
    const auto replies = pending_.values();
    pending_.clear();
    active_.clear();
    queue_.clear();
    cache_.clear();
    for (const auto& reply : replies) {
        if (reply) {
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
        }
    }
}

bool Client::LookupCached(const QString& normalized_key, bool* matched, Game* game) const {
    const auto it = cache_.constFind(normalized_key);
    if (it == cache_.constEnd()) {
        return false;
    }
    if (matched != nullptr) {
        *matched = it->matched;
    }
    if (game != nullptr && it->matched) {
        *game = it->game;
    }
    return true;
}

void Client::Resolve(const QString& title) {
    if (!enabled_) {
        return;
    }
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty() || trimmed.size() > MaxSearchTitle || HasControls(trimmed)) {
        return;
    }
    const QString key = NormalizeTitle(trimmed);
    if (key.isEmpty() || cache_.contains(key) || active_.contains(key)) {
        return;
    }
    active_.insert(key);
    queue_.append({key, trimmed});
    StartNext();
}

void Client::StartNext() {
    if (!enabled_) {
        return;
    }
    while (pending_.size() < MaxParallelRequests && !queue_.isEmpty()) {
        const Request request = queue_.takeFirst();
        if (!enabled_) {
            active_.remove(request.key);
            return;
        }
        QNetworkRequest network_request(SearchUrl(request.title));
        network_request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                                    QNetworkRequest::ManualRedirectPolicy);
        network_request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,
                                    QNetworkRequest::Manual);
        network_request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,
                                    QNetworkRequest::Manual);
        network_request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,
                                    QNetworkRequest::Manual);
        network_request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                                    QNetworkRequest::AlwaysNetwork);
        network_request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
        network_request.setTransferTimeout(RequestTimeoutMs);
        network_request.setRawHeader("Accept", "application/json");

        auto* reply = network_->get(network_request);
        pending_.insert(request.key, reply);
        reply->setReadBufferSize(ReplyLimit + 1);
        auto body = std::make_shared<QByteArray>();
        auto oversized = std::make_shared<bool>(false);

        connect(reply, &QNetworkReply::readyRead, this,
                [this, key = request.key, reply, body, oversized] {
                    if (pending_.value(key) != reply || body->size() > ReplyLimit) {
                        return;
                    }
                    const qsizetype remaining = ReplyLimit + 1 - body->size();
                    if (remaining > 0) {
                        body->append(reply->read(remaining));
                    }
                    if (body->size() > ReplyLimit) {
                        *oversized = true;
                        reply->abort();
                    }
                });
        const QPointer<QNetworkReply> guarded(reply);
        QTimer::singleShot(RequestTimeoutMs, this, [this, key = request.key, guarded] {
            if (guarded && pending_.value(key) == guarded) {
                guarded->abort();
            }
        });
        connect(reply, &QNetworkReply::finished, this,
                [this, key = request.key, request, reply, body, oversized] {
                    reply->deleteLater();
                    if (pending_.value(key) != reply) {
                        return;
                    }
                    pending_.remove(key);
                    active_.remove(key);
                    if (!enabled_) {
                        return;
                    }
                    if (body->size() <= ReplyLimit) {
                        const qsizetype remaining = ReplyLimit + 1 - body->size();
                        if (remaining > 0) {
                            body->append(reply->read(remaining));
                        }
                    }
                    const bool too_large = *oversized || body->size() > ReplyLimit;
                    const int status =
                        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                    const bool error = reply->error() != QNetworkReply::NoError;
                    LookupResult result;
                    result.key = key;
                    if (!too_large && !error && status == 200) {
                        const ParseResult parsed =
                            ParseSearchResponse(*body, 1, request.title);
                        if (parsed.valid) {
                            result.valid = true;
                            result.matched = parsed.matched;
                            result.game = parsed.game;
                        }
                    }
                    // Terminal failures are cached as unmatched too: the client never retries on
                    // its own. Turning the feature off and on again starts with an empty cache.
                    cache_.insert(key, CacheEntry{result.valid && result.matched, result.game});
                    Complete(result);
                    StartNext();
                });
    }
}

void Client::Complete(const LookupResult& result) {
    if (!enabled_) {
        return;
    }
    emit Resolved(result);
}

} // namespace CompatibilityCatalog
