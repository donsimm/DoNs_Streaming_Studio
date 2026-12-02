// P16 A3: Emotes, GIFs und Symbole des Chats im Kern (Plan P16, 4.5), Kern als eigener Prozess
// mit --emote-testserver gegen den Emote-Stub (tests/emotestub.h, nie echtes Netz) und
// Nachrichten über test_event (--testereignisse). Geprüft: …/chat-bild/<key> liefert Emotes und
// GIFs nur, solange eine Nachricht sie zeigt, und nur an Overlays mit Chat-Quelle; GIFs nie in
// einem Zwischenspeicher; eigener Zwischenspeicher emotes-kern; ohne Chat-Quelle kein Abruf;
// Symbole nur mit den zwei Namen; ungültiger Testserver: Exit-Code 1. Nur erfundene Namen.

#include "emotestub.h"
#include "prozesshilfe.h"

#include "actionprotocol.h"
#include "browsersource.h"
#include "chatfeed.h"
#include "fontcatalog.h"
#include "overlaystore.h"
#include "protocol.h"

#include <QCryptographicHash>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using namespace dss;
using namespace testhelp;

namespace {

// Bild-Bytes mit den richtigen ersten Bytes; der Kern dekodiert nicht
const QByteArray kPng = QByteArray("\x89PNG\r\n\x1a\n", 8) + "dsstest-twitch";
const QByteArray kWebp = QByteArray("RIFF\x10\0\0\0WEBP", 12) + "dsstest-bttv";
const QByteArray kGif = "GIF89a-dsstest-gif";

const QString kTwitchEmoteUrl = QStringLiteral("https://static-cdn.jtvnw.net/emoticons/v2/25/static/dark/1.0");
// CiGrip aus tests/daten/emotes/bttv-global.json (animated false)
const QString kBttvEmoteUrl = QStringLiteral("https://cdn.betterttv.net/emote/54fa8fce01e468494b85b53c/1x.webp");
const QString kGifUrl = QStringLiteral("https://media4.giphy.com/media/dsstest/giphy.gif?cid=a&ct=g");

QString key(const QString &url)
{
    return QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex());
}

// Pfad der Anfrage beim Stub für eine echte Adresse
QByteArray route(const emotestub::HttpStub &stub, const QUrl &real)
{
    const QUrl mapped = stub.endpoints().map(real);
    return mapped.toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority);
}

// SourPls aus tests/daten/emotes/bttv-global.json (einziges animiertes), wie der Kern es lädt
QUrl sourPlsUrl()
{
    Emote e;
    e.provider = EmoteProvider::Bttv;
    e.id = QStringLiteral("566ca38765dbbdab32ec0560");
    e.name = QStringLiteral("SourPls");
    e.animated = true;
    return emoteImageUrl(e, true, true);
}

struct Response
{
    int status = 0;
    QHash<QByteArray, QByteArray> headers;
    QByteArray body;
};

// GET an den Overlay-Server des Kerns (eigener Prozess, die Ereignisschleife läuft hier weiter)
Response get(int port, const QByteArray &path)
{
    QTcpSocket s;
    s.connectToHost(QStringLiteral("127.0.0.1"), quint16(port));
    Response r;
    if (!QTest::qWaitFor([&] { return s.state() == QAbstractSocket::ConnectedState; }, 3000))
        return r;
    s.write("GET " + path + " HTTP/1.1\r\nHost: test\r\nConnection: close\r\n\r\n");
    QByteArray all;
    static_cast<void>(QTest::qWaitFor([&] {
        all += s.readAll();
        return s.state() == QAbstractSocket::UnconnectedState;
    }, 5000));
    all += s.readAll();
    const qsizetype end = all.indexOf("\r\n\r\n");
    if (end < 0)
        return r;
    const QList<QByteArray> lines = all.left(end).split('\n');
    r.status = lines.first().split(' ').value(1).toInt();
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const qsizetype colon = lines.at(i).indexOf(':');
        r.headers.insert(lines.at(i).left(colon).trimmed().toLower(), lines.at(i).mid(colon + 1).trimmed());
    }
    r.body = all.mid(end + 4);
    return r;
}

// Ereignis mit Kennung und Zeit (eventFromJson)
QJsonObject event(const QString &type, const QJsonObject &data)
{
    return {{QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces)},
            {QStringLiteral("type"), type},
            {QStringLiteral("origin"), QStringLiteral("twitch")},
            {QStringLiteral("time"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
            {QStringLiteral("origin_id"), QString()},
            {QStringLiteral("data"), data}};
}

QJsonObject fragment(const QString &type, const QString &text, const QJsonObject &extra = {})
{
    QJsonObject o{{QStringLiteral("type"), type}, {QStringLiteral("text"), text}};
    for (auto it = extra.begin(); it != extra.end(); ++it)
        o.insert(it.key(), it.value());
    return o;
}

// twitch.chat_message mit allen Feldern der Typenliste (eventtypes.h): Twitch-Emote, BTTV-Wort, GIF
QJsonObject chatEvent(const QString &messageId)
{
    const QJsonArray fragments{
        fragment(QStringLiteral("text"), QStringLiteral("Hallo ")),
        fragment(QStringLiteral("emote"), QStringLiteral("Kappa"),
                 {{QStringLiteral("emote_id"), QStringLiteral("25")},
                  {QStringLiteral("emote_format"), QJsonArray{QStringLiteral("static")}}}),
        fragment(QStringLiteral("text"), QStringLiteral(" CiGrip ")),
        fragment(QStringLiteral("gif"), QStringLiteral("dsstest"),
                 {{QStringLiteral("gif_id"), QStringLiteral("dsstest")}, {QStringLiteral("gif_url"), kGifUrl}})};
    const QJsonObject data{{QStringLiteral("message_id"), messageId},
                           {QStringLiteral("user_id"), QStringLiteral("900000001")},
                           {QStringLiteral("user_login"), QStringLiteral("zuschauer_dsstest")},
                           {QStringLiteral("user_name"), QStringLiteral("Zuschauer_DSSTest")},
                           {QStringLiteral("text"), QStringLiteral("Hallo Kappa CiGrip dsstest")},
                           {QStringLiteral("fragments"), fragments},
                           {QStringLiteral("color"), QStringLiteral("#1E90FF")},
                           {QStringLiteral("badges"), QJsonArray()},
                           {QStringLiteral("role"), 1},
                           {QStringLiteral("is_subscriber"), false},
                           {QStringLiteral("is_vip"), false},
                           {QStringLiteral("is_moderator"), false},
                           {QStringLiteral("is_broadcaster"), false},
                           {QStringLiteral("is_bot_account"), false},
                           {QStringLiteral("bits"), 0},
                           {QStringLiteral("reply_to"), QJsonValue::Null},
                           {QStringLiteral("reward_id"), QJsonValue::Null},
                           {QStringLiteral("message_type"), QStringLiteral("text")},
                           {QStringLiteral("is_highlight"), false},
                           {QStringLiteral("source_broadcaster_id"), QJsonValue::Null}};
    return event(QStringLiteral("twitch.chat_message"), data);
}

QJsonObject deletedEvent(const QString &messageId)
{
    return event(QStringLiteral("twitch.chat_message_deleted"),
                 {{QStringLiteral("message_id"), messageId}, {QStringLiteral("user_id"), QStringLiteral("900000001")}});
}

// Verbindung zum Kern nur für test_event
class CoreLink
{
public:
    explicit CoreLink(const QString &path)
    {
        m_socket.connectToServer(path);
        if (m_socket.waitForConnected(3000)) {
            m_socket.write(encodeMessage(helloMessage({QStringLiteral("tst_kernchat"), QStringLiteral("0"), kProtocolVersion})));
            m_socket.waitForBytesWritten(1000);
        }
    }
    // test_event schicken; true, wenn der Kern es auf den Fluss gelegt hat
    bool publish(const QJsonObject &event)
    {
        const qint64 id = m_next++;
        m_socket.write(encodeMessage(actionsRequestMessage({id, QStringLiteral("test_event"), {{QStringLiteral("event"), event}}})));
        m_socket.waitForBytesWritten(1000);
        const std::optional<QJsonObject> o = next([id](const QJsonObject &m) {
            return messageRequestId(m) == id && messageType(m) == QLatin1String(msg::kChangeResult);
        });
        if (o && !o->value(QStringLiteral("ok")).toBool())
            qWarning("test_event abgewiesen: %s", QJsonDocument(*o).toJson(QJsonDocument::Compact).constData());
        return o && o->value(QStringLiteral("ok")).toBool();
    }

    void send(const QJsonObject &message)
    {
        m_socket.write(encodeMessage(message));
        m_socket.waitForBytesWritten(1000);
    }

    // P16 A5: nächste Nachricht, die passt; was nicht passt, bleibt für spätere Aufrufe liegen
    std::optional<QJsonObject> next(const std::function<bool(const QJsonObject &)> &match, int timeoutMs = 5000)
    {
        const QDeadlineTimer deadline(timeoutMs);
        while (true) {
            for (qsizetype i = 0; i < m_received.size(); ++i) {
                if (match(m_received.at(i)))
                    return m_received.takeAt(i);
            }
            if (deadline.hasExpired() || m_socket.state() != QLocalSocket::ConnectedState)
                return std::nullopt;
            // Ereignisschleife laufen lassen: der Emote-Stub antwortet aus diesem Prozess
            if (m_socket.bytesAvailable() == 0)
                QTest::qWait(20);
            m_lines.append(m_socket.readAll());
            QByteArray line;
            while (m_lines.next(&line) == LineSplitter::Result::Line) {
                QJsonObject o;
                QString error;
                if (decodeMessage(line, &o, &error))
                    m_received.append(o);
            }
        }
    }

    // P16 A5: nächstes overlay_chat, dessen Quellen passen
    std::optional<QList<ChatSourceInfo>> nextChat(const std::function<bool(const QList<ChatSourceInfo> &)> &match)
    {
        std::optional<QList<ChatSourceInfo>> found;
        static_cast<void>(next([&](const QJsonObject &m) {
            QList<ChatSourceInfo> sources;
            QString error;
            if (messageType(m) != QLatin1String(msg::kOverlayChat) || !parseOverlayChat(m, &sources, &error)
                || !match(sources))
                return false;
            found = sources;
            return true;
        }));
        return found;
    }

private:
    QLocalSocket m_socket;
    LineSplitter m_lines;
    QList<QJsonObject> m_received;
    qint64 m_next = 1;
};

// P16 A5: Server-Sent Events einer Seite; nächstes Ereignis mit diesem Namen
class PageEvents
{
public:
    PageEvents(int port, const QByteArray &path)
    {
        m_socket.connectToHost(QStringLiteral("127.0.0.1"), quint16(port));
        if (m_socket.waitForConnected(3000))
            m_socket.write("GET " + path + " HTTP/1.1\r\nHost: test\r\n\r\n");
    }
    std::optional<QJsonObject> next(const QByteArray &name, const std::function<bool(const QJsonObject &)> &match,
                                    int timeoutMs = 5000)
    {
        const QDeadlineTimer deadline(timeoutMs);
        while (true) {
            qsizetype end;
            while ((end = m_buffer.indexOf("\n\n")) >= 0) {
                const QByteArray block = m_buffer.left(end);
                m_buffer.remove(0, end + 2);
                QByteArray event;
                QByteArray data;
                for (const QByteArray &line : block.split('\n')) {
                    if (line.startsWith("event: "))
                        event = line.mid(7);
                    else if (line.startsWith("data: "))
                        data = line.mid(6);
                }
                const QJsonObject o = QJsonDocument::fromJson(data).object();
                if (event == name && match(o))
                    return o;
            }
            if (deadline.hasExpired())
                return std::nullopt;
            if (m_socket.bytesAvailable() == 0)
                QTest::qWait(20);
            m_buffer += m_socket.readAll();
        }
    }

private:
    QTcpSocket m_socket;
    QByteArray m_buffer;
};

} // namespace

class TestKernChat : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_cache; // XDG_CACHE_HOME der Kerne
    std::unique_ptr<QTemporaryDir> m_run;

    struct Core
    {
        std::unique_ptr<QProcess> process;
        QString socket;
        QString configHome;
        QString log;
        int port = 0;
    };

    Core start(const QString &dataDir, const QStringList &extra, const QString &configHome = testConfigHome())
    {
        Core c;
        c.configHome = configHome;
        c.port = testPort(configHome);
        c.socket = m_run->path() + QStringLiteral("/kern-%1.sock").arg(c.port);
        writeEmptyActions(dataDir);
        c.process = startCore(dataDir, c.socket, configHome,
                              QStringList{QStringLiteral("--einsatz-verbindung"), m_run->path() + QStringLiteral("/einsatz.sock"),
                                          QStringLiteral("--testereignisse")}
                                  + extra);
        if (!waitForLog(c.process.get(), QStringLiteral("Verbindung offen"), &c.log))
            qWarning("Kern startet nicht: %s", qPrintable(c.log));
        return c;
    }

    static void stop(Core &c)
    {
        c.process->terminate();
        QVERIFY(c.process->waitForFinished(10000));
        c.log += QString::fromUtf8(c.process->readAllStandardError());
        QCOMPARE(c.process->exitStatus(), QProcess::NormalExit);
        QCOMPARE(c.process->exitCode(), 0);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_cache.isValid());
        // Zwischenspeicher der Kerne nie unter ~/.cache
        qputenv("XDG_CACHE_HOME", m_cache.path().toUtf8());
        m_run = runtimeDir();
        QVERIFY(m_run->isValid());
    }

    void invalidTestServer_data()
    {
        QTest::addColumn<QString>("url");
        QTest::newRow("fremder Rechner") << "http://192.0.2.1:8080";
        QTest::newRow("https") << "https://127.0.0.1:8080";
        QTest::newRow("ohne Port") << "http://127.0.0.1";
        QTest::newRow("mit Pfad") << "http://127.0.0.1:8080/x";
    }

    // Jede andere Adresse als http://127.0.0.1:PORT: Exit-Code 1 (Plan P16, 4.5)
    void invalidTestServer()
    {
        QFETCH(QString, url);
        QTemporaryDir data;
        auto p = startCore(data.path(), m_run->path() + QStringLiteral("/falsch.sock"), testConfigHome(),
                           {QStringLiteral("--emote-testserver"), url});
        QVERIFY(p->waitForFinished(10000));
        QCOMPARE(p->exitCode(), 1);
        QVERIFY(QString::fromUtf8(p->readAllStandardError()).contains(QStringLiteral("--emote-testserver")));
    }

    // Ohne Chat-Quelle lädt der Kern weder Listen noch Bilder, auch bei Nachrichten mit Emotes
    void noChatSourceNoRequests()
    {
        emotestub::HttpStub stub;
        QTemporaryDir data;
        {
            OverlayStore store(data.path());
            QString error;
            QVERIFY(store.load(&error));
            QVERIFY(!store.createOverlay(QStringLiteral("Ohne Chat"), 640, 360, &error).isNull());
        }
        Core core = start(data.path(), {QStringLiteral("--emote-testserver"), stub.url().toString()});
        CoreLink link(core.socket);
        QVERIFY(link.publish(chatEvent(QStringLiteral("nachricht-ohne-chat"))));
        QTest::qWait(500);
        QCOMPARE(stub.requests.size(), 0);
        stop(core);
    }

    void imagesOfMessages()
    {
        emotestub::HttpStub stub;
        stub.routes.insert(route(stub, emoteListUrl(EmoteProvider::Bttv, std::nullopt)),
                           {200, emotestub::readFile("bttv-global.json"), "Content-Type: application/json\r\n"});
        stub.routes.insert(route(stub, QUrl(kTwitchEmoteUrl)), {200, kPng, "Content-Type: image/png\r\nCache-Control: max-age=86400\r\n"});
        stub.routes.insert(route(stub, QUrl(kBttvEmoteUrl)), {200, kWebp, "Content-Type: image/webp\r\nCache-Control: max-age=86400\r\n"});
        stub.routes.insert(route(stub, QUrl(kGifUrl)), {200, kGif, "Content-Type: image/gif\r\nCache-Control: public, max-age=86400\r\n"});

        QTemporaryDir data;
        QByteArray page;
        QByteArray otherPage;
        {
            OverlayStore store(data.path());
            QString error;
            QVERIFY(store.load(&error));
            const QUuid id = store.createOverlay(QStringLiteral("Chat"), 1920, 1080, &error);
            QVERIFY2(!store.addChatSource(id, defaultTextFontFile(), defaultChatNameFontFile(), &error).isNull(),
                     qPrintable(error));
            const QUuid other = store.createOverlay(QStringLiteral("Ohne Chat"), 640, 360, &error);
            QVERIFY(!other.isNull());
            page = browserSourcePath(store.overlay(id)->address, store.token(id)).toUtf8();
            otherPage = browserSourcePath(store.overlay(other)->address, store.token(other)).toUtf8();
        }
        const QString configHome = testConfigHome();
        // Eigenes Symbol des Nutzers (erfunden, kein Markenlogo); twitch-farbig.svg kommt mitgeliefert
        const QString userSymbols = configHome + QStringLiteral("/dons-streaming-studio/symbole");
        QVERIFY(QDir().mkpath(userSymbols));
        const QByteArray ownSymbol = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 1 1\"/>";
        {
            QFile f(userSymbols + QStringLiteral("/youtube-farbig.svg"));
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(ownSymbol) > 0);
        }

        Core core = start(data.path(), {QStringLiteral("--emote-testserver"), stub.url().toString()}, configHome);
        QVERIFY(core.log.contains(QStringLiteral("--emote-testserver")));
        QVERIFY(QTest::qWaitFor([&] { return get(core.port, page).status == 200; }, 5000));
        const auto image = [&](const QByteArray &p, const QString &url) { return get(core.port, p + "chat-bild/" + key(url).toUtf8()); };

        // Vor der Nachricht: nichts
        QCOMPARE(image(page, kTwitchEmoteUrl).status, 404);
        CoreLink link(core.socket);
        QVERIFY(link.publish(chatEvent(QStringLiteral("nachricht-1"))));

        // Twitch-Emote (Fragment), BTTV-Wort (nach den Listen) und GIF
        Response r;
        QVERIFY(QTest::qWaitFor([&] { return (r = image(page, kTwitchEmoteUrl)).status == 200; }, 5000));
        QCOMPARE(r.body, kPng);
        QCOMPARE(r.headers.value("content-type"), QByteArray("image/png"));
        QCOMPARE(r.headers.value("cache-control"), QByteArray("max-age=86400"));
        QVERIFY(QTest::qWaitFor([&] { return (r = image(page, kBttvEmoteUrl)).status == 200; }, 5000));
        QCOMPARE(r.body, kWebp);
        QCOMPARE(r.headers.value("content-type"), QByteArray("image/webp"));
        QVERIFY(QTest::qWaitFor([&] { return (r = image(page, kGifUrl)).status == 200; }, 5000));
        QCOMPARE(r.body, kGif);
        QCOMPARE(r.headers.value("content-type"), QByteArray("image/gif"));
        QCOMPARE(r.headers.value("cache-control"), QByteArray("no-store"));
        // GIF-Adresse unverändert an den Server, ohne Token
        QCOMPARE(stub.count(route(stub, QUrl(kGifUrl))), 1);
        for (const emotestub::HttpStub::Request &request : std::as_const(stub.requests))
            QVERIFY(!request.head.toLower().contains("authorization"));

        // Nur an Overlays mit Chat-Quelle, nur bekannte Schlüssel
        QCOMPARE(image(otherPage, kTwitchEmoteUrl).status, 404);
        QCOMPARE(image(page, QStringLiteral("https://static-cdn.jtvnw.net/emoticons/v2/26/static/dark/1.0")).status, 404);
        QCOMPARE(get(core.port, page + "chat-bild/" + key(kGifUrl).toUpper().toUtf8()).status, 404);
        QCOMPARE(get(core.port, page + "chat-bild/../media").status, 404);

        // Symbole: nur die zwei Namen, zuerst aus dem Ordner des Nutzers
        r = get(core.port, page + "symbol/youtube-farbig.svg");
        QCOMPARE(r.status, 200);
        QCOMPARE(r.body, ownSymbol);
        QCOMPARE(r.headers.value("content-type"), QByteArray("image/svg+xml"));
        r = get(core.port, page + "symbol/twitch-farbig.svg");
        QCOMPARE(r.status, 200);
        QFile shipped(QStringLiteral(DSS_SYMBOL_DIR "/twitch-farbig.svg"));
        QVERIFY(shipped.open(QIODevice::ReadOnly));
        QCOMPARE(r.body, shipped.readAll());
        QCOMPARE(get(core.port, page + "symbol/obs.svg").status, 404);
        QCOMPARE(get(core.port, page + "symbol/../kern.ini").status, 404);
        QCOMPARE(get(core.port, otherPage + "symbol/twitch-farbig.svg").status, 404);

        // Gelöscht: kein Bild mehr, das GIF ist aus dem Arbeitsspeicher
        QVERIFY(link.publish(deletedEvent(QStringLiteral("nachricht-1"))));
        QVERIFY(QTest::qWaitFor([&] { return image(page, kGifUrl).status == 404; }, 3000));
        QCOMPARE(image(page, kTwitchEmoteUrl).status, 404);

        // Dieselbe Nachricht noch einmal: das GIF kommt wieder vom Server (kein Zwischenspeicher),
        // das Emote aus dem Zwischenspeicher des Kerns
        const int twitchBefore = stub.count(route(stub, QUrl(kTwitchEmoteUrl)));
        QVERIFY(link.publish(chatEvent(QStringLiteral("nachricht-2"))));
        QVERIFY(QTest::qWaitFor([&] { return image(page, kGifUrl).status == 200; }, 5000));
        QVERIFY(QTest::qWaitFor([&] { return image(page, kTwitchEmoteUrl).status == 200; }, 5000));
        QCOMPARE(stub.count(route(stub, QUrl(kGifUrl))), 2);
        QCOMPARE(stub.count(route(stub, QUrl(kTwitchEmoteUrl))), twitchBefore);
        stop(core);

        // Eigener Zwischenspeicher des Kerns, nicht der des Fensters; kein GIF darin
        const QString base = m_cache.path() + QStringLiteral("/dons-streaming-studio-entwicklung");
        QVERIFY(QFileInfo(base + QStringLiteral("/emotes-kern")).isDir());
        QVERIFY(!QFileInfo::exists(base + QStringLiteral("/emotes")));
        QDirIterator it(base + QStringLiteral("/emotes-kern"), QDir::Files, QDirIterator::Subdirectories);
        int files = 0;
        while (it.hasNext()) {
            QFile f(it.next());
            QVERIFY(f.open(QIODevice::ReadOnly));
            QVERIFY(!f.readAll().contains(kGif));
            ++files;
        }
        QVERIFY(files > 0);
        // Protokoll ohne Adressen der Bilder
        QVERIFY(!core.log.contains(QStringLiteral("dsstest/giphy.gif")));
    }

    // P16 A5: fertiger Stand als overlay_chat ans Fenster (nach hello und bei Änderung) und als
    // «event: chat» an die Seite: Kennung, Name, Farbe, Symbol, Zeilen mit Emote-Schlüsseln, GIF,
    // Bild-Adressen nur fürs Fenster, Lage im Kasten; Löschen leert beides.
    void chatStateToWindowAndPage()
    {
        emotestub::HttpStub stub;
        stub.routes.insert(route(stub, emoteListUrl(EmoteProvider::Bttv, std::nullopt)),
                           {200, emotestub::readFile("bttv-global.json"), "Content-Type: application/json\r\n"});
        stub.routes.insert(route(stub, QUrl(kTwitchEmoteUrl)), {200, kPng, "Content-Type: image/png\r\n"});
        stub.routes.insert(route(stub, QUrl(kBttvEmoteUrl)), {200, kWebp, "Content-Type: image/webp\r\n"});
        stub.routes.insert(route(stub, QUrl(kGifUrl)), {200, kGif, "Content-Type: image/gif\r\n"});

        QTemporaryDir data;
        QUuid overlayId;
        QUuid chatId;
        QByteArray page;
        {
            OverlayStore store(data.path());
            QString error;
            QVERIFY(store.load(&error));
            overlayId = store.createOverlay(QStringLiteral("Chat"), 1920, 1080, &error);
            chatId = store.addChatSource(overlayId, defaultTextFontFile(), defaultChatNameFontFile(), &error);
            QVERIFY2(!chatId.isNull(), qPrintable(error));
            page = browserSourcePath(store.overlay(overlayId)->address, store.token(overlayId)).toUtf8();
        }
        Core core = start(data.path(), {QStringLiteral("--emote-testserver"), stub.url().toString()});
        CoreLink link(core.socket);

        // Nach hello: die Quelle ohne Nachrichten
        std::optional<QList<ChatSourceInfo>> chat = link.nextChat([](const QList<ChatSourceInfo> &) { return true; });
        QVERIFY(chat);
        QCOMPARE(chat->size(), 1);
        QCOMPARE(chat->first().overlayId, overlayId);
        QCOMPARE(chat->first().source, chatId);
        QVERIFY(chat->first().messages.isEmpty());

        PageEvents events(core.port, page + "events");
        QVERIFY(link.publish(chatEvent(QStringLiteral("nachricht-1"))));
        // Warten, bis auch CiGrip (BTTV-Liste) erkannt ist
        const QString cigrip = key(kBttvEmoteUrl);
        const auto emoteKeys = [](const ChatMessageInfo &m) {
            QStringList keys;
            for (const ChatLineInfo &l : m.lines)
                for (const ChatRunInfo &r : l.runs)
                    keys.append(r.emote);
            return keys;
        };
        chat = link.nextChat([&](const QList<ChatSourceInfo> &s) {
            return s.size() == 1 && s.first().messages.size() == 1 && emoteKeys(s.first().messages.first()).contains(cigrip);
        });
        QVERIFY(chat);
        const ChatSourceInfo &source = chat->first();
        const ChatMessageInfo &m = source.messages.first();
        QCOMPARE(m.id, QStringLiteral("twitch:nachricht-1"));
        QCOMPARE(m.platform, QStringLiteral("twitch"));
        QCOMPARE(m.name, QStringLiteral("Zuschauer_DSSTest"));
        QVERIFY(m.nameColor.startsWith(QLatin1Char('#')) && m.nameColor.size() == 7);
        QVERIFY(m.icon); // twitch-farbig.svg kommt mitgeliefert
        QVERIFY(emoteKeys(m).contains(key(kTwitchEmoteUrl)));
        QCOMPARE(m.gifs.size(), 1);
        QCOMPARE(m.gifs.first().gif, key(kGifUrl));
        QCOMPARE(source.images.value(key(kTwitchEmoteUrl)), kTwitchEmoteUrl);
        QCOMPARE(source.images.value(cigrip), kBttvEmoteUrl);
        QCOMPARE(source.images.value(key(kGifUrl)), kGifUrl);
        QCOMPARE(m.fadeAtMs, std::optional<qint64>(60000)); // Standard fade_after_s 60
        QVERIFY(m.ageMs >= 0 && m.ageMs < 10000);
        QVERIFY(m.height > 0 && m.top >= 0 && m.top + m.height <= 1080);
        QVERIFY(!m.lines.isEmpty());

        // Die Seite: dieselbe Nachricht unter der Kennung der Quelle, ohne Bild-Adressen
        const std::optional<QJsonObject> sse = events.next("chat", [&](const QJsonObject &o) {
            const QJsonArray messages = o.value(QStringLiteral("sources")).toObject()
                                            .value(chatId.toString(QUuid::WithoutBraces)).toObject()
                                            .value(QStringLiteral("messages")).toArray();
            return messages.size() == 1 && QJsonDocument(o).toJson().contains(cigrip.toUtf8());
        });
        QVERIFY(sse);
        const QJsonObject pageSource = sse->value(QStringLiteral("sources")).toObject()
                                           .value(chatId.toString(QUuid::WithoutBraces)).toObject();
        QVERIFY(!pageSource.contains(QStringLiteral("images")));
        QCOMPARE(pageSource.value(QStringLiteral("messages")).toArray().at(0).toObject()
                     .value(QStringLiteral("id")).toString(), QStringLiteral("twitch:nachricht-1"));
        QVERIFY(!QJsonDocument(*sse).toJson().contains("giphy.gif"));

        // Kasten zu niedrig: die Nachricht passt nicht mehr (Plan 4.4: Änderung an der Quelle rechnet
        // neu); wieder hoch: sie ist zurück
        const auto setHeight = [&](int height) {
            ChangeRequest r;
            r.type = QString::fromLatin1(msg::kUpdateSource);
            r.requestId = 1000 + height;
            r.overlayId = overlayId;
            r.sourceId = chatId;
            r.changes.height = height;
            link.send(changeRequestMessage(r));
        };
        setHeight(20);
        QVERIFY(link.nextChat([](const QList<ChatSourceInfo> &s) { return s.size() == 1 && s.first().messages.isEmpty(); }));
        setHeight(1080);
        QVERIFY(link.nextChat([](const QList<ChatSourceInfo> &s) { return s.size() == 1 && s.first().messages.size() == 1; }));

        // P17 C1 (Plan 4.): Laufrichtung wechseln rechnet neu. Oben: die neueste oben bündig;
        // unten: wieder unten bündig. Fenster und Seite bekommen denselben Stand.
        const auto setNewestAt = [&](ChatNewestAt newestAt, qint64 requestId) {
            ChangeRequest r;
            r.type = QString::fromLatin1(msg::kUpdateSource);
            r.requestId = requestId;
            r.overlayId = overlayId;
            r.sourceId = chatId;
            r.changes.chatNewestAt = newestAt;
            link.send(changeRequestMessage(r));
        };
        // top und height der einzigen Nachricht auf der Seite, sonst -1
        const auto pageMessage = [&](const QJsonObject &o) {
            const QJsonArray messages = o.value(QStringLiteral("sources")).toObject()
                                            .value(chatId.toString(QUuid::WithoutBraces)).toObject()
                                            .value(QStringLiteral("messages")).toArray();
            const QJsonObject first = messages.size() == 1 ? messages.at(0).toObject() : QJsonObject();
            return std::pair{first.value(QStringLiteral("top")).toDouble(-1),
                             first.value(QStringLiteral("height")).toDouble(-1)};
        };
        setNewestAt(ChatNewestAt::Top, 2001);
        QVERIFY(link.nextChat([](const QList<ChatSourceInfo> &s) {
            return s.size() == 1 && s.first().messages.size() == 1 && s.first().messages.first().top == 0;
        }));
        QVERIFY(events.next("chat", [&](const QJsonObject &o) { return pageMessage(o).first == 0; }));
        // Kasten 1000 hoch (oben bündig ändert das nichts): Unten bündig gibt es so nur im neuen
        // Stand; ältere overlay_chat mit anderem Kasten können noch im Puffer liegen.
        setHeight(1000);
        setNewestAt(ChatNewestAt::Bottom, 2002);
        const auto bottomOf1000 = [](double top, double height) {
            return top > 0 && qFuzzyCompare(top, 1000 - height);
        };
        QVERIFY(link.nextChat([&](const QList<ChatSourceInfo> &s) {
            return s.size() == 1 && s.first().messages.size() == 1
                && bottomOf1000(s.first().messages.first().top, s.first().messages.first().height);
        }));
        QVERIFY(events.next("chat", [&](const QJsonObject &o) {
            const auto [top, height] = pageMessage(o);
            return bottomOf1000(top, height);
        }));

        // Gelöscht: beide leer
        QVERIFY(link.publish(deletedEvent(QStringLiteral("nachricht-1"))));
        QVERIFY(link.nextChat([](const QList<ChatSourceInfo> &s) { return s.size() == 1 && s.first().messages.isEmpty(); }));
        QVERIFY(events.next("chat", [&](const QJsonObject &o) {
            return o.value(QStringLiteral("sources")).toObject().value(chatId.toString(QUuid::WithoutBraces)).toObject()
                .value(QStringLiteral("messages")).toArray().isEmpty();
        }));
        stop(core);
    }

    // P16 A9 (Plan 4.6): Probelauf mit dss-core --vorfuehrung. get_demo_emotes nennt die globalen
    // Emotes (animierte zuerst); dss-cli probelauf-chat legt Nachrichten mit Twitch-Emote, Wörtern
    // daraus und GIF auf den Fluss, löscht eine und schickt einen Zuschauer in den Timeout.
    void demoRun()
    {
        const QString demoGifUrl = QStringLiteral("https://media4.giphy.com/media/joSNxeswxuc74Juo8X/giphy.gif");
        emotestub::HttpStub stub;
        stub.routes.insert(route(stub, emoteListUrl(EmoteProvider::Bttv, std::nullopt)),
                           {200, emotestub::readFile("bttv-global.json"), "Content-Type: application/json\r\n"});
        stub.routes.insert(route(stub, QUrl(kTwitchEmoteUrl)), {200, kPng, "Content-Type: image/png\r\n"});
        stub.routes.insert(route(stub, QUrl(demoGifUrl)), {200, kGif, "Content-Type: image/gif\r\n"});
        // P16 N1: Der Kern nennt nur geladene Bilder; die übrigen Wörter (ohne Route) bleiben Text
        stub.routes.insert(route(stub, sourPlsUrl()), {200, kGif, "Content-Type: image/gif\r\n"});

        QTemporaryDir data;
        QUuid overlayId;
        QUuid chatId;
        {
            OverlayStore store(data.path());
            QString error;
            QVERIFY(store.load(&error));
            overlayId = store.createOverlay(QStringLiteral("Chat"), 1920, 1080, &error);
            chatId = store.addChatSource(overlayId, defaultTextFontFile(), defaultChatNameFontFile(), &error);
            QVERIFY2(!chatId.isNull(), qPrintable(error));
        }
        Core core = start(data.path(), {QStringLiteral("--emote-testserver"), stub.url().toString(),
                                        QStringLiteral("--vorfuehrung")});
        QVERIFY2(core.log.contains(QStringLiteral("--vorfuehrung")), qPrintable(core.log));
        CoreLink link(core.socket);
        // Kasten über die ganze Höhe, damit alle Nachrichten passen
        ChangeRequest r;
        r.type = QString::fromLatin1(msg::kUpdateSource);
        r.requestId = 900;
        r.overlayId = overlayId;
        r.sourceId = chatId;
        r.changes.y = 0;
        r.changes.height = 1080;
        link.send(changeRequestMessage(r));

        // Emote-Namen: erst nach dem Laden der Liste, SourPls (einziges animiertes) zuerst
        QStringList names;
        const QDeadlineTimer deadline(5000);
        for (qint64 id = 1; names.isEmpty() && !deadline.hasExpired(); ++id) {
            link.send(actionsRequestMessage({id, QString::fromLatin1(msg::kGetDemoEmotes), {}}));
            const std::optional<QJsonObject> reply = link.next([id](const QJsonObject &m) {
                return messageRequestId(m) == id && messageType(m) == QLatin1String(msg::kDemoEmotes);
            });
            QVERIFY(reply);
            QString error;
            QVERIFY(parseDemoEmotesMessage(*reply, &names, &error));
            if (names.isEmpty())
                QTest::qWait(100);
        }
        QVERIFY(!names.isEmpty());
        QCOMPARE(names.first(), QStringLiteral("SourPls"));
        QVERIFY(names.contains(QStringLiteral("CiGrip")));
        QVERIFY(names.size() <= 40);

        // Falscher Aufruf
        QCOMPARE(runCliOnly({QStringLiteral("probelauf-chat"), QStringLiteral("--plattform"), QStringLiteral("mixer")}).exitCode, 2);
        QCOMPARE(runCliOnly({QStringLiteral("probelauf-chat"), QStringLiteral("--anzahl"), QStringLiteral("0")}).exitCode, 2);
        QCOMPARE(runCliOnly({QStringLiteral("overlay-liste"), QStringLiteral("--anzahl"), QStringLiteral("3")}).exitCode, 2);

        // Sieben Nachrichten: die 4. wird gelöscht, die 7. kommt von Timeout_Tobi
        QProcess cli;
        cli.start(QStringLiteral(DSS_CLI_BIN), {QStringLiteral("--verbindung"), core.socket, QStringLiteral("probelauf-chat"),
                                                QStringLiteral("--anzahl"), QStringLiteral("7"), QStringLiteral("--abstand"),
                                                QStringLiteral("0")});
        // Der Emote-Stub antwortet aus diesem Prozess: Ereignisschleife laufen lassen
        QVERIFY(QTest::qWaitFor([&] { return cli.state() == QProcess::NotRunning; }, 15000));
        const QString out = QString::fromUtf8(cli.readAllStandardOutput());
        QVERIFY2(cli.exitCode() == 0, qPrintable(out + QString::fromUtf8(cli.readAllStandardError())));
        QVERIFY(out.contains(QStringLiteral("Nachricht 7 von 7 (Twitch, Timeout_Tobi)")));
        QVERIFY(out.contains(QStringLiteral("Nachricht von Zugvogel gelöscht.")));
        QVERIFY(out.contains(QStringLiteral("Timeout für Timeout_Tobi.")));
        QVERIFY(out.contains(QStringLiteral("Probelauf fertig: 7 Nachrichten.")));

        // Stand: fünf Nachrichten, ohne die gelöschte und ohne Timeout_Tobi; Twitch-Emote, SourPls
        // und das GIF als Bilder
        const auto hasRun = [](const ChatSourceInfo &s, const QString &emoteKey) {
            for (const ChatMessageInfo &m : s.messages)
                for (const ChatLineInfo &l : m.lines)
                    for (const ChatRunInfo &run : l.runs)
                        if (run.emote == emoteKey)
                            return true;
            return false;
        };
        Emote sourPlsEmote;
        sourPlsEmote.provider = EmoteProvider::Bttv;
        sourPlsEmote.id = QStringLiteral("566ca38765dbbdab32ec0560"); // tests/daten/emotes/bttv-global.json
        sourPlsEmote.name = QStringLiteral("SourPls");
        sourPlsEmote.animated = true;
        const QString sourPls = key(emoteImageUrl(sourPlsEmote, true, true).toString());
        // Zwischenstände (vor dem Löschen) zählen nicht: ohne Zugvogel und Timeout_Tobi
        const std::optional<QList<ChatSourceInfo>> chat = link.nextChat([&](const QList<ChatSourceInfo> &s) {
            if (s.size() != 1 || s.first().messages.size() != 5)
                return false;
            for (const ChatMessageInfo &m : s.first().messages)
                if (m.name == QLatin1String("Zugvogel") || m.name == QLatin1String("Timeout_Tobi"))
                    return false;
            return hasRun(s.first(), sourPls) && s.first().images.contains(key(demoGifUrl));
        });
        QVERIFY(chat);
        QStringList authors;
        for (const ChatMessageInfo &m : chat->first().messages)
            authors.append(m.name);
        QCOMPARE(authors, (QStringList{QStringLiteral("Bergkristall"), QStringLiteral("Nachteule_42"),
                                       QStringLiteral("PixelPilotin"), QStringLiteral("Glitzerkatze"),
                                       QStringLiteral("Bergkristall")}));
        QVERIFY(hasRun(chat->first(), key(kTwitchEmoteUrl)));
        stop(core);
    }

    // P16 A13: Probelauf mit YouTube-Nachrichten durch den Kern. Löschen über youtube.message_deleted,
    // Timeout über youtube.user_banned; Namensfarbe aus der Liste nach Kanal-ID (YouTube hat keine
    // Farbe, auch nicht die Twitch-Farbe desselben erfundenen Zuschauers); Wörter von BTTV werden
    // auch in YouTube-Nachrichten Emotes. Ohne youtube-farbig.svg kein Symbol und der Name rückt
    // nach links; mit der Datei des Nutzers wieder ein Symbol.
    void demoRunYouTube()
    {
        emotestub::HttpStub stub;
        stub.routes.insert(route(stub, emoteListUrl(EmoteProvider::Bttv, std::nullopt)),
                           {200, emotestub::readFile("bttv-global.json"), "Content-Type: application/json\r\n"});
        stub.routes.insert(route(stub, sourPlsUrl()), {200, kGif, "Content-Type: image/gif\r\n"});

        QTemporaryDir data;
        QUuid overlayId;
        QUuid chatId;
        {
            OverlayStore store(data.path());
            QString error;
            QVERIFY(store.load(&error));
            overlayId = store.createOverlay(QStringLiteral("Chat"), 1920, 1080, &error);
            chatId = store.addChatSource(overlayId, defaultTextFontFile(), defaultChatNameFontFile(), &error);
            QVERIFY2(!chatId.isNull(), qPrintable(error));
        }
        const QString configHome = testConfigHome();
        Core core = start(data.path(), {QStringLiteral("--emote-testserver"), stub.url().toString(),
                                        QStringLiteral("--vorfuehrung")}, configHome);
        CoreLink link(core.socket);
        const auto setBox = [&](int requestId, int height) {
            ChangeRequest r;
            r.type = QString::fromLatin1(msg::kUpdateSource);
            r.requestId = requestId;
            r.overlayId = overlayId;
            r.sourceId = chatId;
            r.changes.y = 0;
            r.changes.height = height;
            link.send(changeRequestMessage(r));
        };
        setBox(900, 1080);

        // Sieben YouTube-Nachrichten: die 4. (Zugvogel) wird gelöscht, die 7. kommt von Timeout_Tobi
        QProcess cli;
        cli.start(QStringLiteral(DSS_CLI_BIN), {QStringLiteral("--verbindung"), core.socket, QStringLiteral("probelauf-chat"),
                                                QStringLiteral("--plattform"), QStringLiteral("youtube"),
                                                QStringLiteral("--anzahl"), QStringLiteral("7"), QStringLiteral("--abstand"),
                                                QStringLiteral("0")});
        QVERIFY(QTest::qWaitFor([&] { return cli.state() == QProcess::NotRunning; }, 15000));
        const QString out = QString::fromUtf8(cli.readAllStandardOutput());
        const QString errOut = QString::fromUtf8(cli.readAllStandardError());
        QVERIFY2(cli.exitCode() == 0, qPrintable(out + errOut));
        QVERIFY(!errOut.contains(QStringLiteral("weist der Kern ab")));
        QVERIFY(out.contains(QStringLiteral("Nachricht 1 von 7 (YouTube, Bergkristall)")));
        QVERIFY(out.contains(QStringLiteral("Nachricht 7 von 7 (YouTube, Timeout_Tobi)")));
        QVERIFY(out.contains(QStringLiteral("Nachricht von Zugvogel gelöscht.")));
        QVERIFY(out.contains(QStringLiteral("Timeout für Timeout_Tobi.")));
        QVERIFY(out.contains(QStringLiteral("Probelauf fertig: 7 Nachrichten.")));

        // SourPls nennt der Kern zuerst (einziges animiertes in tests/daten/emotes/bttv-global.json)
        Emote sourPls;
        sourPls.provider = EmoteProvider::Bttv;
        sourPls.id = QStringLiteral("566ca38765dbbdab32ec0560");
        sourPls.name = QStringLiteral("SourPls");
        sourPls.animated = true;
        const auto hasEmote = [](const ChatSourceInfo &s) {
            for (const ChatMessageInfo &m : s.messages)
                for (const ChatLineInfo &l : m.lines)
                    for (const ChatRunInfo &run : l.runs)
                        if (!run.emote.isEmpty())
                            return true;
            return false;
        };
        // Zwischenstände (vor dem Löschen und dem Timeout) zählen nicht
        std::optional<QList<ChatSourceInfo>> chat = link.nextChat([&](const QList<ChatSourceInfo> &s) {
            if (s.size() != 1 || s.first().messages.size() != 5)
                return false;
            for (const ChatMessageInfo &m : s.first().messages)
                if (m.name == QLatin1String("Zugvogel") || m.name == QLatin1String("Timeout_Tobi"))
                    return false;
            return hasEmote(s.first());
        });
        QVERIFY(chat);
        QStringList authors;
        double nameXWithout = -1;
        for (const ChatMessageInfo &m : chat->first().messages) {
            authors.append(m.name);
            QCOMPARE(m.platform, QStringLiteral("youtube"));
            QVERIFY(m.id.startsWith(QStringLiteral("youtube:probelauf-")));
            QVERIFY(!m.icon);
            QVERIFY(m.gifs.isEmpty());
            nameXWithout = m.nameX;
        }
        QCOMPARE(authors, (QStringList{QStringLiteral("Bergkristall"), QStringLiteral("Nachteule_42"),
                                       QStringLiteral("PixelPilotin"), QStringLiteral("Glitzerkatze"),
                                       QStringLiteral("Bergkristall")}));
        const ChatMessageInfo &first = chat->first().messages.first();
        QCOMPARE(first.nameColor, chatNameColor(QString(), QStringLiteral("UCdssprobelauf000000001")));
        QVERIFY(oklabLightness(first.nameColor) >= 0.62);
        QVERIFY(chat->first().images.values().contains(emoteImageUrl(sourPls, true, true).toString()));
        QCOMPARE(nameXWithout, 0.0);

        // Symbol des Nutzers für YouTube (erfunden, kein Markenlogo); neuer Umbruch über die Quelle
        const QString userSymbols = configHome + QStringLiteral("/dons-streaming-studio/symbole");
        QVERIFY(QDir().mkpath(userSymbols));
        {
            QFile f(userSymbols + QStringLiteral("/youtube-farbig.svg"));
            QVERIFY(f.open(QIODevice::WriteOnly)
                    && f.write("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 1 1\"/>") > 0);
        }
        setBox(901, 1079);
        chat = link.nextChat([](const QList<ChatSourceInfo> &s) {
            return s.size() == 1 && s.first().messages.size() == 5
                   && std::all_of(s.first().messages.cbegin(), s.first().messages.cend(),
                                  [](const ChatMessageInfo &m) { return m.icon; });
        });
        QVERIFY(chat);
        QVERIFY(chat->first().messages.first().nameX > nameXWithout);
        stop(core);
    }
};

QTEST_GUILESS_MAIN(TestKernChat)
#include "tst_kernchat.moc"
