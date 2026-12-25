// SPDX-FileCopyrightText: Copyright 2026 Cherimoya Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cstring>
#include <memory>

#include <QApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPointer>
#include <QSignalSpy>
#include <QTest>
#include <QUrlQuery>

#include "lichii/compatibility_catalog.h"
#include "lichii/game/compatibility_badge.h"

namespace CompatibilityCatalog {

class FakeReply final : public QNetworkReply {
public:
    FakeReply(const QNetworkRequest& request, QObject* parent) : QNetworkReply(parent) {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    }

    void abort() override {
        if (aborted) {
            return;
        }
        aborted = true;
        setError(OperationCanceledError, QStringLiteral("Cancelled"));
        setFinished(true);
        emit finished();
    }

    void Complete(int status, QByteArray bytes) {
        data = std::move(bytes);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        emit readyRead();
        if (aborted) {
            return;
        }
        setFinished(true);
        emit finished();
    }

    void Fail(NetworkError error) {
        if (aborted) {
            return;
        }
        setError(error, QStringLiteral("Synthetic failure"));
        setFinished(true);
        emit finished();
    }

    qint64 bytesAvailable() const override {
        return data.size() - offset + QNetworkReply::bytesAvailable();
    }

    bool aborted{};

protected:
    qint64 readData(char* output, qint64 maximum) override {
        const auto count = std::min(maximum, qint64(data.size() - offset));
        if (count <= 0) {
            return -1;
        }
        std::memcpy(output, data.constData() + offset, size_t(count));
        offset += count;
        return count;
    }

private:
    QByteArray data;
    qint64 offset{};
};

class FakeNetwork final : public QNetworkAccessManager {
public:
    struct Request {
        Operation operation;
        QNetworkRequest request;
        QPointer<FakeReply> reply;
    };
    QList<Request> requests;

protected:
    QNetworkReply* createRequest(Operation operation, const QNetworkRequest& request,
                                 QIODevice*) override {
        auto* reply = new FakeReply(request, this);
        requests.append({operation, request, reply});
        return reply;
    }
};

class ClientTest final : public QObject {
    Q_OBJECT

private slots:
    void titleNormalizationAndUrls();
    void parsesValidResponse();
    void untestedEntryIsValid();
    void rejectsMalformedResponses_data();
    void rejectsMalformedResponses();
    void strictTitleMatching();
    void optInNoTrafficAndTransport();
    void resolvesCachesAndLimitsParallel();
    void clearAbortsPendingLookups();
    void disableClearsCacheAndAborts();
    void oversizedResponseAbortsAndCachesUnmatched();
    void badgePaletteGeometryAndToolTip();
    void compatibilityFilterAndSortHelpers();

private:
    static QJsonObject Entry(const QString& title = QStringLiteral("Synthetic Game"),
                             const QString& status = QStringLiteral("Perfect"));
    static QByteArray Response(QJsonArray games, int page = 1, int pages = 1);
    static QByteArray CompleteEntryBody(const QString& title = QStringLiteral("Alpha"));
    static QString RequestTitle(const FakeNetwork& network, qsizetype index);
};

QJsonObject ClientTest::Entry(const QString& title, const QString& status) {
    if (status == QStringLiteral("Untested")) {
        return QJsonObject{
            {QStringLiteral("sgdbId"), 12345},
            {QStringLiteral("slug"), QStringLiteral("synthetic-game")},
            {QStringLiteral("title"), title},
            {QStringLiteral("status"), status},
            {QStringLiteral("median"), QJsonValue::Null},
            {QStringLiteral("reportCount"), 0},
            {QStringLiteral("best"), QJsonValue::Null},
            {QStringLiteral("latestVersion"), QJsonValue::Null},
            {QStringLiteral("latestAt"), QJsonValue::Null},
        };
    }
    return QJsonObject{
        {QStringLiteral("sgdbId"), 12345},
        {QStringLiteral("slug"), QStringLiteral("synthetic-game")},
        {QStringLiteral("title"), title},
        {QStringLiteral("status"), status},
        {QStringLiteral("median"), QStringLiteral("Playable")},
        {QStringLiteral("reportCount"), 3},
        {QStringLiteral("best"),
         QJsonObject{{QStringLiteral("outcome"), QStringLiteral("Perfect")},
                     {QStringLiteral("setup"), QStringLiteral("Handheld, Vulkan")}}},
        {QStringLiteral("latestVersion"), QStringLiteral("1.0.0")},
        {QStringLiteral("latestAt"), QStringLiteral("2026-12-01T12:00:00Z")},
    };
}

QByteArray ClientTest::Response(QJsonArray games, int page, int pages) {
    return QJsonDocument(QJsonObject{
                             {QStringLiteral("games"), std::move(games)},
                             {QStringLiteral("page"), page},
                             {QStringLiteral("pageCount"), pages},
                             {QStringLiteral("total"), 1},
                         })
        .toJson();
}

QByteArray ClientTest::CompleteEntryBody(const QString& title) {
    return Response(QJsonArray{Entry(title)});
}

QString ClientTest::RequestTitle(const FakeNetwork& network, qsizetype index) {
    return QUrlQuery(network.requests.at(index).request.url()).queryItemValue(QStringLiteral("q"));
}

void ClientTest::titleNormalizationAndUrls() {
    QCOMPARE(NormalizeTitle(QStringLiteral("  Pokémon™: Legends—Z-A  ")),
             QStringLiteral("pokemon legends z a"));
    QCOMPARE(NormalizeTitle(QStringLiteral("Don't Stop!!")), QStringLiteral("don t stop"));
    QCOMPARE(NormalizeTitle(QStringLiteral("\t\n")), QString());
    QCOMPARE(NormalizeTitle(QStringLiteral("Mario + Rabbids")), QStringLiteral("mario rabbids"));
    QCOMPARE(NormalizeTitle(QStringLiteral("ゼルダの伝説")), QStringLiteral("ゼルダの伝説"));
    QCOMPARE(NormalizeTitle(QStringLiteral("Café")), QStringLiteral("cafe"));

    const QUrl search = SearchUrl(QStringLiteral("  Donkey Kong Bananza  "));
    QCOMPARE(search.scheme(), QStringLiteral("https"));
    QCOMPARE(search.host(), QStringLiteral("lichii.zortos.me"));
    QCOMPARE(search.path(), QStringLiteral("/api/games"));
    QVERIFY(!search.hasFragment());
    QVERIFY(search.hasQuery());
    const QUrlQuery query(search);
    QCOMPARE(query.queryItems().size(), 3);
    QCOMPARE(query.queryItemValue(QStringLiteral("q")), QStringLiteral("Donkey Kong Bananza"));
    QCOMPARE(query.queryItemValue(QStringLiteral("page")), QStringLiteral("1"));
    QCOMPARE(query.queryItemValue(QStringLiteral("sort")), QStringLiteral("title"));

    const QUrl page = GamePageUrl(QStringLiteral("donkey-kong-bananza"));
    QCOMPARE(page.toString(), QStringLiteral("https://lichii.zortos.me/games/donkey-kong-bananza"));
    for (const QString& slug :
         {QString(), QStringLiteral("-bad"), QStringLiteral("bad-"), QStringLiteral("bad--game"),
          QStringLiteral("bad/game"), QStringLiteral("bad?x=1"), QStringLiteral("bad#frag"),
          QStringLiteral("Bad Slug"), QStringLiteral("café"), QString(201, QLatin1Char('a'))}) {
        QVERIFY2(!GamePageUrl(slug).isValid(), qPrintable(slug));
    }
}

void ClientTest::parsesValidResponse() {
    const QByteArray body = Response(QJsonArray{Entry(QStringLiteral("Pokemon Legends Z-A"))});
    const ParseResult result =
        ParseSearchResponse(body, 1, QStringLiteral("  Pokémon™: Legends—Z-A "));
    QVERIFY(result.valid);
    QVERIFY(result.matched);
    QCOMPARE(result.game.sgdb_id, 12345);
    QCOMPARE(result.game.slug, QStringLiteral("synthetic-game"));
    QCOMPARE(result.game.title, QStringLiteral("Pokemon Legends Z-A"));
    QCOMPARE(result.game.status, QStringLiteral("Perfect"));
    QCOMPARE(result.game.median, QStringLiteral("Playable"));
    QCOMPARE(result.game.report_count, 3);
    QCOMPARE(result.game.best_outcome, QStringLiteral("Perfect"));
    QCOMPARE(result.game.best_setup, QStringLiteral("Handheld, Vulkan"));
    QCOMPARE(result.game.latest_version, QStringLiteral("1.0.0"));
    QCOMPARE(result.game.latest_at, QStringLiteral("2026-12-01T12:00:00Z"));
}

void ClientTest::untestedEntryIsValid() {
    const QByteArray body =
        Response(QJsonArray{Entry(QStringLiteral("New Game"), QStringLiteral("Untested"))});
    const ParseResult result = ParseSearchResponse(body, 1, QStringLiteral("New Game"));
    QVERIFY(result.valid);
    QVERIFY(result.matched);
    QCOMPARE(result.game.status, QStringLiteral("Untested"));
    QVERIFY(result.game.median.isEmpty());
    QCOMPARE(result.game.report_count, 0);
    QVERIFY(result.game.best_outcome.isEmpty());
    QVERIFY(result.game.best_setup.isEmpty());
    QVERIFY(result.game.latest_version.isEmpty());
    QVERIFY(result.game.latest_at.isEmpty());
}

void ClientTest::rejectsMalformedResponses_data() {
    QTest::addColumn<QByteArray>("body");
    QTest::addColumn<int>("requestedPage");

    const auto add = [](const char* name, const QJsonObject& object, int page = 1) {
        QTest::newRow(name) << QJsonDocument(object).toJson() << page;
    };
    const auto base = [](QJsonArray games = {}) {
        return QJsonObject{{QStringLiteral("games"), std::move(games)},
                           {QStringLiteral("page"), 1},
                           {QStringLiteral("pageCount"), 1}};
    };
    const auto with = [&](const char* name, const QJsonObject& entry, int page = 1) {
        add(name, base(QJsonArray{entry}), page);
    };

    QTest::newRow("malformed-json") << QByteArray("{") << 1;
    QTest::newRow("array-root") << QByteArray("[]") << 1;
    add("missing-games", QJsonObject{{QStringLiteral("page"), 1},
                                      {QStringLiteral("pageCount"), 1}});
    add("games-not-array",
        QJsonObject{{QStringLiteral("games"), QStringLiteral("no")},
                    {QStringLiteral("page"), 1},
                    {QStringLiteral("pageCount"), 1}});
    {
        QJsonArray many;
        for (int i = 0; i < 16; ++i) {
            many.append(Entry(QStringLiteral("Game %1").arg(i)));
        }
        add("too-many-games", base(many));
    }
    {
        auto object = base();
        object.insert(QStringLiteral("page"), 0);
        add("page-zero", object);
    }
    {
        auto object = base();
        object.insert(QStringLiteral("page"), 2);
        add("page-mismatch", object, 1);
    }
    {
        auto object = base();
        object.remove(QStringLiteral("pageCount"));
        add("missing-page-count", object);
    }
    {
        auto object = base();
        object.insert(QStringLiteral("pageCount"), 0);
        add("zero-page-count", object);
    }
    add("entry-not-object", base(QJsonArray{QStringLiteral("not an object")}));

    {
        auto entry = Entry();
        entry.insert(QStringLiteral("sgdbId"), 0);
        with("zero-sgdb-id", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("sgdbId"), 12.5);
        with("fractional-sgdb-id", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("sgdbId"), QStringLiteral("123"));
        with("string-sgdb-id", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("title"), QStringLiteral(" "));
        with("blank-title", entry);
    }
    {
        auto entry = Entry();
        entry.remove(QStringLiteral("title"));
        with("missing-title", entry);
    }
    {
        auto entry = Entry(QStringLiteral("Bad\u0001Title"));
        with("control-title", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("title"), QString(1001, QLatin1Char('a')));
        with("long-title", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("slug"), QStringLiteral("Unsafe Slug"));
        with("unsafe-slug", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("slug"), QStringLiteral("x/y"));
        with("slash-slug", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("slug"), QString(201, QLatin1Char('a')));
        with("long-slug", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("status"), QStringLiteral("Great"));
        with("unknown-status", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("median"), QStringLiteral("Great"));
        with("unknown-median", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("median"), 3);
        with("number-median", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("reportCount"), -1);
        with("negative-reports", entry);
    }
    {
        auto entry = Entry();
        entry.remove(QStringLiteral("reportCount"));
        with("missing-reports", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("best"), QStringLiteral("Perfect"));
        with("best-not-object", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("best"),
                     QJsonObject{{QStringLiteral("outcome"), QStringLiteral("Great")},
                                 {QStringLiteral("setup"), QStringLiteral("Vulkan")}});
        with("bad-best-outcome", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("best"),
                     QJsonObject{{QStringLiteral("outcome"), QStringLiteral("Perfect")},
                                 {QStringLiteral("setup"), QStringLiteral("Bad\u0007setup")}});
        with("control-best-setup", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("latestVersion"), 2);
        with("number-version", entry);
    }
    {
        auto entry = Entry();
        entry.insert(QStringLiteral("latestAt"), QStringLiteral("2026\u0001"));
        with("control-latest-at", entry);
    }
    {
        auto invalid = Entry(QStringLiteral("Bad"));
        invalid.remove(QStringLiteral("status"));
        add("one-invalid-entry", base(QJsonArray{Entry(QStringLiteral("Alpha")), invalid}));
    }
}

void ClientTest::rejectsMalformedResponses() {
    QFETCH(QByteArray, body);
    QFETCH(int, requestedPage);
    const ParseResult result = ParseSearchResponse(body, requestedPage, QStringLiteral("Alpha"));
    QVERIFY(!result.valid);
    QVERIFY(!result.matched);
    QCOMPARE(result.game.sgdb_id, 0);
    QVERIFY(result.game.slug.isEmpty());
    QVERIFY(result.game.status.isEmpty());
}

void ClientTest::strictTitleMatching() {
    {
        const auto result = ParseSearchResponse(
            Response(QJsonArray{Entry(QStringLiteral("Pokemon Legends Z-A"))}), 1,
            QStringLiteral("Pokémon™: Legends—Z-A"));
        QVERIFY(result.valid);
        QVERIFY(result.matched);
    }
    {
        const auto result = ParseSearchResponse(
            Response(QJsonArray{Entry(QStringLiteral("Alpha")),
                                Entry(QStringLiteral("Alpha!"))}),
            1, QStringLiteral("Alpha"));
        QVERIFY(result.valid);
        QVERIFY(!result.matched);
        QVERIFY(result.game.slug.isEmpty());
    }
    {
        const auto result = ParseSearchResponse(
            Response(QJsonArray{Entry(QStringLiteral("Synthetic Game Deluxe"))}), 1,
            QStringLiteral("Synthetic Game"));
        QVERIFY(result.valid);
        QVERIFY(!result.matched);
    }
    {
        const auto result = ParseSearchResponse(
            Response(QJsonArray{Entry(QStringLiteral("Synthetic Game")),
                                Entry(QStringLiteral("Other Game"))}),
            1, QStringLiteral("Synthetic Game"));
        QVERIFY(result.valid);
        QVERIFY(result.matched);
        QCOMPARE(result.game.title, QStringLiteral("Synthetic Game"));
    }
    {
        const auto result = ParseSearchResponse(Response(QJsonArray{Entry(QStringLiteral("Alpha"))}),
                                                1, QStringLiteral("!!!"));
        QVERIFY(result.valid);
        QVERIFY(!result.matched);
    }
}

void ClientTest::optInNoTrafficAndTransport() {
    FakeNetwork network;
    Client client(&network, nullptr);
    QSignalSpy resolved(&client, &Client::Resolved);
    QVERIFY(!client.IsEnabled());

    client.Resolve(QStringLiteral("Synthetic Game"));
    client.Resolve(QStringLiteral("Another Game"));
    QCOMPARE(network.requests.size(), 0);
    QCOMPARE(resolved.size(), 0);
    bool matched = true;
    QVERIFY(!client.LookupCached(QStringLiteral("synthetic game"), &matched));
    QVERIFY(matched);

    client.SetEnabled(true);
    client.Resolve(QStringLiteral("  Synthetic Game  "));
    QCOMPARE(network.requests.size(), 1);
    const auto& sent = network.requests.first();
    QCOMPARE(sent.operation, QNetworkAccessManager::GetOperation);
    QCOMPARE(sent.request.url(), SearchUrl(QStringLiteral("Synthetic Game")));
    QCOMPARE(RequestTitle(network, 0), QStringLiteral("Synthetic Game"));
    QCOMPARE(sent.request.attribute(QNetworkRequest::CookieLoadControlAttribute).toInt(),
             int(QNetworkRequest::Manual));
    QCOMPARE(sent.request.attribute(QNetworkRequest::CookieSaveControlAttribute).toInt(),
             int(QNetworkRequest::Manual));
    QCOMPARE(sent.request.attribute(QNetworkRequest::AuthenticationReuseAttribute).toInt(),
             int(QNetworkRequest::Manual));
    QCOMPARE(sent.request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
             int(QNetworkRequest::ManualRedirectPolicy));
    QCOMPARE(sent.request.attribute(QNetworkRequest::CacheLoadControlAttribute).toInt(),
             int(QNetworkRequest::AlwaysNetwork));
    QCOMPARE(sent.request.attribute(QNetworkRequest::CacheSaveControlAttribute).toBool(), false);
    QCOMPARE(sent.request.transferTimeout(), 20000);
    QCOMPARE(sent.request.rawHeader("Accept"), QByteArray("application/json"));
    for (const auto& header : {"Cookie", "Authorization", "Origin", "Referer"}) {
        QVERIFY(!sent.request.hasRawHeader(header));
    }
    sent.reply->Complete(200, CompleteEntryBody(QStringLiteral("Synthetic Game")));
    QCOMPARE(resolved.size(), 1);
}

void ClientTest::resolvesCachesAndLimitsParallel() {
    FakeNetwork network;
    Client client(&network, nullptr);
    client.SetEnabled(true);
    QSignalSpy resolved(&client, &Client::Resolved);

    client.Resolve(QStringLiteral("Alpha"));
    client.Resolve(QStringLiteral("Beta"));
    client.Resolve(QStringLiteral("Alpha!"));
    QCOMPARE(network.requests.size(), 2);
    QCOMPARE(RequestTitle(network, 0), QStringLiteral("Alpha"));
    QCOMPARE(RequestTitle(network, 1), QStringLiteral("Beta"));

    client.Resolve(QStringLiteral("Gamma"));
    QCOMPARE(network.requests.size(), 2);

    network.requests[0].reply->Complete(200, CompleteEntryBody(QStringLiteral("Alpha")));
    QCOMPARE(resolved.size(), 1);
    const auto first = resolved.takeFirst().at(0).value<LookupResult>();
    QCOMPARE(first.key, QStringLiteral("alpha"));
    QVERIFY(first.valid);
    QVERIFY(first.matched);
    QCOMPARE(first.game.title, QStringLiteral("Alpha"));
    QCOMPARE(network.requests.size(), 3);
    QCOMPARE(RequestTitle(network, 2), QStringLiteral("Gamma"));

    bool matched = false;
    Game cached;
    QVERIFY(client.LookupCached(QStringLiteral("alpha"), &matched, &cached));
    QVERIFY(matched);
    QCOMPARE(cached.slug, QStringLiteral("synthetic-game"));
    client.Resolve(QStringLiteral("Alpha"));
    client.Resolve(QStringLiteral("ALPHA!"));
    QCOMPARE(network.requests.size(), 3);

    network.requests[1].reply->Complete(200, QByteArray("{"));
    QCOMPARE(resolved.size(), 1);
    const auto second = resolved.takeFirst().at(0).value<LookupResult>();
    QCOMPARE(second.key, QStringLiteral("beta"));
    QVERIFY(!second.valid);
    QVERIFY(!second.matched);
    matched = true;
    QVERIFY(client.LookupCached(QStringLiteral("beta"), &matched));
    QVERIFY(!matched);
    client.Resolve(QStringLiteral("Beta"));
    QCOMPARE(network.requests.size(), 3);

    network.requests[2].reply->Complete(200, CompleteEntryBody(QStringLiteral("Other")));
    QCOMPARE(resolved.size(), 1);
    const auto third = resolved.takeFirst().at(0).value<LookupResult>();
    QCOMPARE(third.key, QStringLiteral("gamma"));
    QVERIFY(third.valid);
    QVERIFY(!third.matched);
    QVERIFY(client.LookupCached(QStringLiteral("gamma"), &matched));
    QVERIFY(!matched);

    client.Resolve(QStringLiteral("Delta"));
    QCOMPARE(network.requests.size(), 4);
    network.requests[3].reply->Fail(QNetworkReply::ConnectionRefusedError);
    QCOMPARE(resolved.size(), 1);
    const auto fourth = resolved.takeFirst().at(0).value<LookupResult>();
    QCOMPARE(fourth.key, QStringLiteral("delta"));
    QVERIFY(!fourth.valid);
    QVERIFY(!fourth.matched);
    QVERIFY(client.LookupCached(QStringLiteral("delta"), &matched));
    QVERIFY(!matched);
}

void ClientTest::clearAbortsPendingLookups() {
    FakeNetwork network;
    Client client(&network, nullptr);
    client.SetEnabled(true);
    QSignalSpy resolved(&client, &Client::Resolved);

    client.Resolve(QStringLiteral("Alpha"));
    client.Resolve(QStringLiteral("Beta"));
    client.Resolve(QStringLiteral("Gamma"));
    QCOMPARE(network.requests.size(), 2);
    const auto first = network.requests[0].reply;
    const auto second = network.requests[1].reply;
    QVERIFY(first && second);
    QVERIFY(!first->aborted);
    QVERIFY(!second->aborted);

    client.Clear();
    QVERIFY(first->aborted);
    QVERIFY(second->aborted);
    QCOMPARE(resolved.size(), 0);
    QVERIFY(!client.LookupCached(QStringLiteral("alpha")));
    QVERIFY(!client.LookupCached(QStringLiteral("beta")));
    QVERIFY(!client.LookupCached(QStringLiteral("gamma")));
    QCOMPARE(network.requests.size(), 2);

    client.Resolve(QStringLiteral("Alpha"));
    QCOMPARE(network.requests.size(), 3);
    QCOMPARE(RequestTitle(network, 2), QStringLiteral("Alpha"));
    QCOMPARE(resolved.size(), 0);
    network.requests[2].reply->Complete(200, CompleteEntryBody(QStringLiteral("Alpha")));
    QCOMPARE(resolved.size(), 1);
    QCOMPARE(network.requests.size(), 3);
}

void ClientTest::disableClearsCacheAndAborts() {
    FakeNetwork network;
    Client client(&network, nullptr);
    client.SetEnabled(true);
    QSignalSpy resolved(&client, &Client::Resolved);

    client.Resolve(QStringLiteral("Alpha"));
    network.requests[0].reply->Complete(200, CompleteEntryBody(QStringLiteral("Alpha")));
    QCOMPARE(resolved.size(), 1);
    bool matched = false;
    QVERIFY(client.LookupCached(QStringLiteral("alpha"), &matched));
    QVERIFY(matched);

    client.Resolve(QStringLiteral("Beta"));
    const auto pending = network.requests[1].reply;
    QVERIFY(pending);
    client.SetEnabled(false);
    QVERIFY(pending->aborted);
    QCOMPARE(resolved.size(), 1);
    QVERIFY(!client.LookupCached(QStringLiteral("alpha")));
    QVERIFY(!client.LookupCached(QStringLiteral("beta")));

    client.Resolve(QStringLiteral("Alpha"));
    QCOMPARE(network.requests.size(), 2);

    client.SetEnabled(true);
    client.Resolve(QStringLiteral("Alpha"));
    QCOMPARE(network.requests.size(), 3);
    network.requests[2].reply->Complete(200, CompleteEntryBody(QStringLiteral("Alpha")));
    QCOMPARE(resolved.size(), 2);
}

void ClientTest::oversizedResponseAbortsAndCachesUnmatched() {
    FakeNetwork network;
    Client client(&network, nullptr);
    client.SetEnabled(true);
    QSignalSpy resolved(&client, &Client::Resolved);

    client.Resolve(QStringLiteral("Huge"));
    QCOMPARE(network.requests.size(), 1);
    const auto reply = network.requests[0].reply;
    QVERIFY(reply);
    reply->Complete(200, QByteArray(256 * 1024 + 1, 'x'));
    QVERIFY(reply->aborted);
    QCOMPARE(resolved.size(), 1);
    const auto result = resolved.takeFirst().at(0).value<LookupResult>();
    QCOMPARE(result.key, QStringLiteral("huge"));
    QVERIFY(!result.valid);
    QVERIFY(!result.matched);
    bool matched = true;
    QVERIFY(client.LookupCached(QStringLiteral("huge"), &matched));
    QVERIFY(!matched);

    client.Resolve(QStringLiteral("Huge"));
    QCOMPARE(network.requests.size(), 1);
}

void ClientTest::badgePaletteGeometryAndToolTip() {
    QCOMPARE(CompatibilityBadge::Color(QStringLiteral("Perfect")), QColor(0x25, 0xa5, 0x6f));
    QCOMPARE(CompatibilityBadge::Color(QStringLiteral("Playable")), QColor(0x77, 0xbf, 0x63));
    QCOMPARE(CompatibilityBadge::Color(QStringLiteral("Runs")), QColor(0xef, 0xb6, 0x38));
    QCOMPARE(CompatibilityBadge::Color(QStringLiteral("Loads")), QColor(0xef, 0x71, 0x33));
    QCOMPARE(CompatibilityBadge::Color(QStringLiteral("Unplayable")), QColor(0xb4, 0xb4, 0xc0));
    QCOMPARE(CompatibilityBadge::Color(QStringLiteral("Untested")), QColor(0x41, 0x41, 0x49));
    QCOMPARE(CompatibilityBadge::Color(QStringLiteral("Unknown")), QColor(0x41, 0x41, 0x49));

    const QSize full = CompatibilityBadge::Size(QStringLiteral("Perfect"));
    const QSize compact = CompatibilityBadge::Size(QStringLiteral("Perfect"), true);
    QVERIFY(full.width() > full.height());
    QCOMPARE(full.height(), CompatibilityBadge::Height);
    QCOMPARE(compact.height(), CompatibilityBadge::CompactHeight);
    QCOMPARE(CompatibilityBadge::Width(QStringLiteral("Perfect"), full.width()), full.width());
    QVERIFY(CompatibilityBadge::Width(QStringLiteral("Perfect"), full.width() - 1) < full.width());
    QCOMPARE(CompatibilityBadge::Width(QStringLiteral("Perfect"), full.height() - 1), 0);
    QCOMPARE(CompatibilityBadge::Width(QStringLiteral("Perfect"), 0), 0);

    Game game;
    game.status = QStringLiteral("Perfect");
    game.median = QStringLiteral("Playable");
    game.report_count = 3;
    game.best_outcome = QStringLiteral("Perfect");
    game.best_setup = QStringLiteral("Handheld, Vulkan");
    const QString tip = CompatibilityBadge::ToolTip(game);
    QVERIFY(tip.contains(QStringLiteral("Compatibility: Perfect")));
    QVERIFY(tip.contains(QStringLiteral("No issues found during testing.")));
    QVERIFY(tip.contains(QStringLiteral("Median report outcome: Playable")));
    QVERIFY(tip.contains(QStringLiteral("compatibility report")));
    QVERIFY(tip.contains(QStringLiteral("Best result: Perfect — Handheld, Vulkan")));
    QCOMPARE(CompatibilityBadge::AccessibleName(game),
             QStringLiteral("Compatibility: Perfect"));
    QCOMPARE(CompatibilityBadge::AccessibleName(Game{}), QString());

    Game untested;
    untested.status = QStringLiteral("Untested");
    const QString untested_tip = CompatibilityBadge::ToolTip(untested);
    QVERIFY(untested_tip.contains(QStringLiteral("Compatibility: Untested")));
    QCOMPARE(untested_tip.count(QStringLiteral("No compatibility reports yet.")), 1);

    QImage image(96, 32, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        CompatibilityBadge::Paint(painter, QRect(2, 2, 80, CompatibilityBadge::Height),
                                  QStringLiteral("Perfect"));
    }
    QVERIFY(image.pixelColor(5, 12).alpha() > 0);
    QCOMPARE(image.pixelColor(5, 12).rgb(),
             CompatibilityBadge::Color(QStringLiteral("Perfect")).rgb());
}

void ClientTest::compatibilityFilterAndSortHelpers() {
    using CompatibilityBadge::Filter;
    const QStringList statuses{QStringLiteral("Perfect"),
                               QStringLiteral("Playable"),
                               QStringLiteral("Runs"),
                               QStringLiteral("Loads"),
                               QStringLiteral("Unplayable"),
                               QStringLiteral("Untested"),
                               QString{},
                               QStringLiteral("Unknown")};

    for (const auto filter : {Filter::All, Filter::Playable, Filter::Ingame, Filter::Boots,
                              Filter::Nothing, Filter::HideUntested}) {
        QVERIFY(!CompatibilityBadge::FilterLabel(filter).isEmpty());
    }
    QCOMPARE(CompatibilityBadge::FilterLabel(Filter::All), QStringLiteral("All games"));
    QCOMPARE(CompatibilityBadge::FilterLabel(Filter::HideUntested),
             QStringLiteral("Hide untested"));

    for (const auto& status : statuses) {
        QVERIFY(CompatibilityBadge::MatchesFilter(status, Filter::All));
    }
    const auto accepts = [](Filter filter, const QString& status) {
        return CompatibilityBadge::MatchesFilter(status, filter);
    };
    QVERIFY(accepts(Filter::Playable, QStringLiteral("Perfect")));
    QVERIFY(accepts(Filter::Playable, QStringLiteral("Playable")));
    for (const auto& status : statuses) {
        if (status != QStringLiteral("Perfect") && status != QStringLiteral("Playable")) {
            QVERIFY(!accepts(Filter::Playable, status));
        }
    }
    QVERIFY(accepts(Filter::Ingame, QStringLiteral("Runs")));
    QVERIFY(!accepts(Filter::Ingame, QStringLiteral("Playable")));
    QVERIFY(!accepts(Filter::Ingame, QStringLiteral("Loads")));
    QVERIFY(accepts(Filter::Boots, QStringLiteral("Loads")));
    QVERIFY(!accepts(Filter::Boots, QStringLiteral("Runs")));
    QVERIFY(accepts(Filter::Nothing, QStringLiteral("Unplayable")));
    QVERIFY(!accepts(Filter::Nothing, QStringLiteral("Untested")));
    for (const auto& status : statuses) {
        const bool expected = status != QStringLiteral("Untested") && !status.isEmpty();
        QCOMPARE(accepts(Filter::HideUntested, status), expected);
    }

    QCOMPARE(CompatibilityBadge::SortRank(QStringLiteral("Perfect")), 0);
    QCOMPARE(CompatibilityBadge::SortRank(QStringLiteral("Playable")), 1);
    QCOMPARE(CompatibilityBadge::SortRank(QStringLiteral("Runs")), 2);
    QCOMPARE(CompatibilityBadge::SortRank(QStringLiteral("Loads")), 3);
    QCOMPARE(CompatibilityBadge::SortRank(QStringLiteral("Unplayable")), 4);
    QCOMPARE(CompatibilityBadge::SortRank(QStringLiteral("Untested")), 5);
    QCOMPARE(CompatibilityBadge::SortRank(QString{}), 6);
    QCOMPARE(CompatibilityBadge::SortRank(QStringLiteral("Unknown")), 6);
}

} // namespace CompatibilityCatalog

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    CompatibilityCatalog::ClientTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "compatibility_catalog_test.moc"
