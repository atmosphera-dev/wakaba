// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Real downloads, in all three ways of browsing. The disk that gets full has to be given
// with WAKABA_SMALL_DISK, a directory on a file system of about one megabyte.

#include "browserfortests.h"
#include "contexts_p.h"
#include "downloadlist.h"
#include "openpages.h"
#include "pageview.h"
#include "testfiles.h"

#include "include/alloy/alloy_profile.h"
#include "include/alloy/alloy_request_context.h"

#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <sys/xattr.h>

#include <memory>
#include <optional>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

constexpr int filePatience = 20000;
// The first page of a new password profile waits for the disk many times.
constexpr int firstPagePatience = 120000;

QByteArray fileContent()
{
    QByteArray bytes(5000, '\0');
    for (int i = 0; i < bytes.size(); ++i)
        bytes[i] = char(i * 7);
    return bytes;
}

// Sends files in the way a test wants, and can stop in the middle.
class FileServer : public QTcpServer
{
public:
    FileServer()
    {
        if (!listen(QHostAddress::LocalHost))
            qFatal("The file server can't listen");
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    QUrl address(const QString &path) const
    {
        return QUrl(u"http://127.0.0.1:%1%2"_s.arg(serverPort()).arg(path));
    }

    // The header that names the file.
    QByteArray disposition;
    int ticks = 0;
    int filesAskedFor = 0;

    // Whether nobody gets a file anymore.
    bool offline = false;

    // Both apply to what stopped in the middle.
    void sendRest()
    {
        for (const auto &socket : std::exchange(m_stopped, {})) {
            if (socket) {
                socket->write(fileContent().sliced(2500));
                socket->disconnectFromHost();
            }
        }
    }
    void loseConnection()
    {
        for (const auto &socket : std::exchange(m_stopped, {})) {
            if (socket)
                socket->abort();
        }
    }
    int stopped() const { return int(m_stopped.size()); }

    bool isHolding() const { return m_held != nullptr; }
    void letGo()
    {
        if (m_held)
            send(m_held, "text/plain", "now");
    }

private:
    static void send(QTcpSocket *socket, const QByteArray &type, const QByteArray &body,
                     const QByteArray &headers = {})
    {
        start(socket, type,
              "Content-Length: " + QByteArray::number(body.size()) + "\r\n" + headers);
        socket->write(body);
        socket->disconnectFromHost();
    }

    static void start(QTcpSocket *socket, const QByteArray &type, const QByteArray &headers)
    {
        socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store\r\n"
                      "Content-Type: "
                      + type + "\r\n" + headers + "\r\n");
    }

    void answer(QTcpSocket *socket)
    {
        if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
            return;
        const QByteArray request = socket->readAll();
        const QString path = QUrl::fromEncoded(request.split(' ').value(1)).path();
        const QByteArray size = "Content-Length: 5000\r\n";
        const QByteArray binary = "application/octet-stream";
        if (path == u"/page") {
            send(socket, "text/html", readFile(u":/pages/downloads.html"_s));
        } else if (path == u"/tick") {
            ++ticks;
            send(socket, "text/plain", {});
        } else if (path == u"/hold") {
            m_held = socket;
        } else if (path == u"/favicon.ico") {
            send(socket, "text/plain", {});
        } else if (path == u"/cookie") {
            const bool known = request.contains("kid=1");
            send(socket, "text/plain", known ? "known" : "unknown",
                 "Content-Disposition: attachment; filename=volcano.bin\r\n");
        } else {
            ++filesAskedFor;
            if (offline) {
                socket->abort();
            } else if (path == u"/file") {
                send(socket, binary, fileContent());
            } else if (path == u"/attached") {
                // Text could be shown, but isn't meant to be.
                send(socket, "text/plain", fileContent(),
                     "Content-Disposition: " + disposition + "\r\n");
            } else if (path == u"/volcano.zip") {
                send(socket, "application/zip", fileContent());
            } else if (path == u"/unsized") {
                start(socket, binary, {});
                socket->write(fileContent());
                socket->disconnectFromHost();
            } else if (path == u"/large") {
                send(socket, binary, QByteArray(4'000'000, 'x'));
            } else if (path == u"/slow") {
                start(socket, binary, size);
                socket->write(fileContent().first(2500));
                m_stopped << socket;
            } else {
                socket->abort();
            }
        }
    }

    QList<QPointer<QTcpSocket>> m_stopped;
    QPointer<QTcpSocket> m_held;
};

class ContextReady : public CefRequestContextHandler, public AlloyRequestContextCallback
{
public:
    void OnRequestContextInitialized(CefRefPtr<CefRequestContext> ready) override
    {
        context = ready;
    }
    void OnComplete(alloy_site_settings_result_t, CefRefPtr<CefRequestContext> ready) override
    {
        context = ready;
    }

    CefRefPtr<CefRequestContext> context;

    IMPLEMENT_REFCOUNTING(ContextReady);
};

class ProfileLocked : public AlloyProfileLockCallback
{
public:
    void OnComplete(alloy_site_settings_result_t) override { done = true; }

    bool done = false;

    IMPLEMENT_REFCOUNTING(ProfileLocked);
};

} // namespace

class TestDownloads : public QObject
{
    Q_OBJECT

public:
    explicit TestDownloads(Engine &engine) : m_engine(engine) { }

private:
    // A window with one tab and its own downloads, which go to a folder of the test.
    struct Opened
    {
        std::unique_ptr<DownloadList> list;
        QQmlApplicationEngine qml;
        QQuickWindow *window = nullptr;

        ~Opened() { delete window; }

        int count() const { return list ? list->rowCount() : 0; }
        QVariant value(DownloadList::Role role, int row = 0) const
        {
            return list->data(list->index(row), role);
        }
        int phase(int row = 0) const
        {
            return row < count() ? value(DownloadList::PhaseRole, row).toInt() : -1;
        }
        qint64 id(int row = 0) const { return value(DownloadList::IdRole, row).toLongLong(); }
        QString name(int row = 0) const
        {
            return value(DownloadList::FileNameRole, row).toString();
        }
        QString problem() const { return value(DownloadList::ProblemRole).toString(); }
        void save(int row = 0) { list->save(id(row), name(row), 0); }
        void closeTab() { window->setProperty("tabOpen", false); }
    };

    Engine &m_engine;
    FileServer m_server;
    std::unique_ptr<QTemporaryDir> m_folder;
    QTemporaryDir m_temporary;
    QTemporaryDir m_profileFolder;
    QMap<QString, QPointer<BrowsingContext>> m_contexts;
    CefRefPtr<AlloyProfile> m_profile;

    static QStringList filesIn(const QString &folder)
    {
        return QDir(folder).entryList(
                QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    }
    QStringList files() const { return filesIn(m_folder->path()); }
    QByteArray saved(const QString &name) const { return readFile(m_folder->filePath(name)); }

    // Also none that the user doesn't see.
    bool noPageIsOpen() const
    {
        return m_contexts.value(u"no profile"_s)->native().pages->isEmpty();
    }

    // Alloy's own files while it starts up have nothing to do with downloads.
    bool nothingElseIsLeft() const
    {
        const QStringList temporary = filesIn(m_temporary.path());
        const bool clean = temporary.filter(u"org.chromium"_s).isEmpty()
                && files().filter(u".part"_s).isEmpty();
        if (!clean)
            qWarning() << "left:" << temporary << files();
        return clean;
    }

    std::unique_ptr<Opened> open(const QString &mode, const QUrl &address,
                                 const QString &folder = {})
    {
        auto opened = std::make_unique<Opened>();
        opened->list = std::make_unique<DownloadList>(
                QStringList{folder.isEmpty() ? m_folder->path() : folder});
        opened->qml.setInitialProperties({
                {u"context"_s, QVariant::fromValue(m_contexts.value(mode).data())},
                {u"downloads"_s, QVariant::fromValue(opened->list.get())},
                {u"address"_s, address},
        });
        opened->qml.load(QUrl(u"qrc:/DownloadsWindow.qml"_s));
        if (opened->qml.rootObjects().isEmpty())
            qFatal("The window can't be loaded");
        opened->window = qobject_cast<QQuickWindow *>(opened->qml.rootObjects().front());
        return opened;
    }

    // Opens the page for this kind of download and starts it.
    std::unique_ptr<Opened> start(const QString &mode, const QString &kind,
                                  const QString &target = u"/file"_s, const QString &folder = {})
    {
        if (kind == u"tab")
            return open(mode, m_server.address(target), folder);
        auto opened = open(mode, m_server.address(u"/page?kind=%1&target=%2"_s.arg(kind, target)),
                           folder);
        const auto isPainted = [&] {
            const QImage picture = opened->window->grabWindow();
            return picture.valid(50, 50) && picture.pixelColor(50, 50) == QColor(0, 0xa0, 0);
        };
        if (!QTest::qWaitFor(isPainted, firstPagePatience))
            return nullptr;
        QTest::mouseMove(opened->window, {50, 50});
        QTest::mouseClick(opened->window, Qt::LeftButton, {}, {50, 50});
        return opened;
    }

    // A download that has stopped in the middle, being saved.
    std::unique_ptr<Opened> startSlow(const QString &mode, const QString &folder = {})
    {
        auto opened = start(mode, u"link"_s, u"/slow"_s, folder);
        if (!opened
            || !QTest::qWaitFor([&] { return opened->phase() == DownloadList::Asking; },
                                filePatience))
            return nullptr;
        opened->save();
        const auto isHalfway = [&] {
            return opened->value(DownloadList::ProgressRole).toDouble() == 0.5;
        };
        return QTest::qWaitFor(isHalfway, filePatience) ? std::move(opened) : nullptr;
    }

    static void addModes()
    {
        QTest::addColumn<QString>("mode");
        for (const char *mode : {"no profile", "guest", "password"})
            QTest::newRow(mode) << QString::fromLatin1(mode);
    }

    static void addKinds()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("target");
        QTest::addColumn<QString>("name");
        static const struct
        {
            const char *tag;
            QString kind;
            QString target;
            QString name;
        } kinds[] = {
                {"link", u"link"_s, u"/file"_s, u"volcano.bin"_s},
                {"attachment", u"visit"_s, u"/attached"_s, u"note.txt"_s},
                {"type that can't be shown", u"visit"_s, u"/volcano.zip"_s, u"volcano.zip"_s},
                {"blob", u"blob"_s, {}, u"volcano.bin"_s},
                {"blob without a name", u"blobVisit"_s, {}, {}},
                {"data", u"data"_s, {}, u"volcano.bin"_s},
                {"script", u"script"_s, {}, u"volcano.bin"_s},
                {"form", u"form"_s, u"/attached"_s, u"note.txt"_s},
                {"frame", u"frame"_s, u"/attached"_s, u"note.txt"_s},
                {"new tab", u"tab"_s, u"/attached"_s, u"note.txt"_s},
        };
        for (const char *mode : {"no profile", "guest", "password"}) {
            for (const auto &kind : kinds)
                QTest::addRow("%s, %s", mode, kind.tag)
                        << QString::fromLatin1(mode) << kind.kind << kind.target << kind.name;
        }
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_temporary.isValid() && m_profileFolder.isValid());
        // Where Alloy keeps what arrives before the user has answered.
        qputenv("TMPDIR", m_temporary.path().toLocal8Bit());

        auto *noProfile = m_engine.createNoProfileContext();
        QTRY_VERIFY_WITH_TIMEOUT(noProfile->isReady(), filePatience);
        m_contexts[u"no profile"_s] = noProfile;

        // Wakaba itself can't make these yet.
        const auto add = [&](const QString &mode, CefRefPtr<CefRequestContext> context) {
            auto *added = new BrowsingContext(noProfile->native().pages, &m_engine);
            const_cast<BrowsingContext::Native &>(added->native()).context = context;
            m_contexts[mode] = added;
        };
        CefRefPtr<ContextReady> guest = new ContextReady;
        AlloyCreateMemoryRequestContext(guest);
        QTRY_VERIFY_WITH_TIMEOUT(guest->context, filePatience);
        add(u"guest"_s, guest->context);

        m_profile = AlloyCreateProfile(m_profileFolder.filePath(u"profile"_s).toStdU16String(),
                                       "correct horse");
        QVERIFY(m_profile);
        CefRefPtr<ContextReady> password = new ContextReady;
        QVERIFY(AlloyCreateEncryptedRequestContext(m_profile, nullptr, password));
        QTRY_VERIFY_WITH_TIMEOUT(password->context, firstPagePatience);
        add(u"password"_s, password->context);
    }

    void cleanupTestCase()
    {
        for (const auto &context : std::as_const(m_contexts))
            delete context.data();
        if (!m_profile)
            return;
        CefRefPtr<ProfileLocked> locked = new ProfileLocked;
        QVERIFY(m_profile->LockAsync(locked));
        QTRY_VERIFY_WITH_TIMEOUT(locked->done, filePatience);
        m_profile = nullptr;
    }

    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        QVERIFY(m_folder->isValid());
        m_server.disposition = "attachment; filename=\"note.txt\"";
        m_server.filesAskedFor = 0;
        m_server.offline = false;
    }

    // Whatever happened, no page stays open and only whole files stay.
    void cleanup()
    {
        m_server.loseConnection();
        QTRY_VERIFY_WITH_TIMEOUT(noPageIsOpen(), filePatience);
        QTRY_VERIFY(nothingElseIsLeft());
    }

    void saving_data() { addKinds(); }

    void saving()
    {
        QFETCH(QString, mode);
        QFETCH(QString, kind);
        QFETCH(QString, target);
        QFETCH(QString, name);
        const auto opened = start(mode, kind, target);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        if (name.isEmpty())
            name = opened->name();
        QCOMPARE(opened->name(), name);
        QCOMPARE(files(), {});

        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QCOMPARE(files(), {name});
        QCOMPARE(saved(name), fileContent());
        const QString path = m_folder->filePath(name);
        QCOMPARE(QFileInfo(path).isExecutable(), false);
        // The address it came from isn't kept beside it.
        QCOMPARE(listxattr(path.toLocal8Bit().constData(), nullptr, 0), 0);
        // The page can still be used.
        const int before = m_server.ticks;
        if (kind != u"tab")
            QTRY_VERIFY(m_server.ticks > before + 1);
    }

    void refusing_data() { addKinds(); }

    void refusing()
    {
        QFETCH(QString, mode);
        QFETCH(QString, kind);
        QFETCH(QString, target);
        const auto opened = start(mode, kind, target);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        opened->list->cancel(opened->id());
        QCOMPARE(opened->count(), 0);
        QTRY_VERIFY(nothingElseIsLeft());
        QCOMPARE(files(), {});
        const int before = m_server.ticks;
        if (kind != u"tab")
            QTRY_VERIFY(m_server.ticks > before + 1);
    }

    void cancelling_data() { addModes(); }

    void cancelling()
    {
        QFETCH(QString, mode);
        const auto opened = startSlow(mode);
        QVERIFY(opened);
        QCOMPARE(files().size(), 2);
        opened->list->cancel(opened->id());
        QCOMPARE(opened->count(), 0);
        QTRY_COMPARE(files(), QStringList());
    }

    void losingTheConnection_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("comesBack");
        for (const char *mode : {"no profile", "guest", "password"}) {
            QTest::addRow("%s, for good", mode) << QString::fromLatin1(mode) << false;
            QTest::addRow("%s, for a moment", mode) << QString::fromLatin1(mode) << true;
        }
    }

    void losingTheConnection()
    {
        QFETCH(QString, mode);
        QFETCH(bool, comesBack);
        const auto opened = startSlow(mode);
        QVERIFY(opened);
        m_server.offline = !comesBack;
        m_server.loseConnection();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Failed, filePatience);
        QCOMPARE(opened->problem(), describe(SaveProblem::ConnectionLost));
        QTRY_COMPARE(files(), QStringList());
        // Then it is over, whatever Alloy tries.
        QTest::qWait(1500);
        QVERIFY(m_server.filesAskedFor <= 2);
        QCOMPARE(opened->count(), 1);
        QCOMPARE(opened->phase(), DownloadList::Failed);
        QCOMPARE(files(), {});
    }

    void losingTheConnectionBeforeTheAnswer_data() { addModes(); }

    // Alloy tells about it only once it knows where the file goes.
    void losingTheConnectionBeforeTheAnswer()
    {
        QFETCH(QString, mode);
        const auto opened = start(mode, u"link"_s, u"/slow"_s);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        m_server.offline = true;
        m_server.loseConnection();
        QTest::qWait(500);
        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Failed, filePatience);
        QCOMPARE(opened->problem(), describe(SaveProblem::ConnectionLost));
        QTRY_COMPARE(files(), QStringList());
    }

    void noPermission_data() { addModes(); }

    void noPermission()
    {
        QFETCH(QString, mode);
        const auto opened = start(mode, u"link"_s);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        QVERIFY(QFile::setPermissions(m_folder->path(), QFile::ReadOwner | QFile::ExeOwner));
        opened->save();
        QVERIFY(QFile::setPermissions(m_folder->path(),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QCOMPARE(opened->phase(), DownloadList::Failed);
        QCOMPARE(opened->problem(), describe(SaveProblem::NotAllowed));
        QCOMPARE(files(), {});
    }

    void fullDisk_data() { addModes(); }

    void fullDisk()
    {
        QFETCH(QString, mode);
        const QString disk = qEnvironmentVariable("WAKABA_SMALL_DISK");
        if (disk.isEmpty())
            QSKIP("WAKABA_SMALL_DISK doesn't name a small disk");
        const auto opened = start(mode, u"link"_s, u"/large"_s, disk);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        QCOMPARE(opened->value(DownloadList::SizeRole).toLongLong(), 4'000'000);
        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Failed, filePatience);
        QCOMPARE(opened->problem(), describe(SaveProblem::DiskFull));
        QTRY_COMPARE(filesIn(disk), QStringList());
    }

    void unknownSize_data() { addModes(); }

    void unknownSize()
    {
        QFETCH(QString, mode);
        const auto opened = start(mode, u"link"_s, u"/unsized"_s);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        QCOMPARE(opened->value(DownloadList::SizeRole).toLongLong(), -1);
        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QCOMPARE(saved(u"volcano.bin"_s), fileContent());
    }

    void cookies_data() { addModes(); }

    void cookies()
    {
        QFETCH(QString, mode);
        const auto opened = start(mode, u"visit"_s, u"/cookie"_s);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QCOMPARE(saved(u"volcano.bin"_s),
                 mode == u"no profile" ? QByteArray("unknown") : QByteArray("known"));
    }

    void closingTheTabWhileSaving_data() { addModes(); }

    void closingTheTabWhileSaving()
    {
        QFETCH(QString, mode);
        const auto opened = startSlow(mode);
        QVERIFY(opened);
        opened->closeTab();
        // The page itself ends: it asks for nothing anymore.
        QTRY_VERIFY_WITH_TIMEOUT(
                [&] {
                    const int before = m_server.ticks;
                    QTest::qWait(400);
                    return m_server.ticks == before;
                }(),
                filePatience);
        QCOMPARE(opened->phase(), DownloadList::Saving);
        m_server.sendRest();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QCOMPARE(files(), {u"volcano.bin"_s});
        QCOMPARE(saved(u"volcano.bin"_s), fileContent());
        QTRY_VERIFY_WITH_TIMEOUT(noPageIsOpen(), filePatience);
    }

    void closingTheTabWhileAsking_data() { addModes(); }

    // The strip belongs to the window, so the question can still be answered.
    void closingTheTabWhileAsking()
    {
        QFETCH(QString, mode);
        const auto opened = start(mode, u"three"_s);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        QTRY_COMPARE_WITH_TIMEOUT(m_server.filesAskedFor, 3, filePatience);
        QTest::qWait(300);
        const QString asked = opened->name();
        const QPointer<PageView> view = opened->window->findChild<PageView *>();
        opened->closeTab();
        QTRY_VERIFY(!view);
        QCOMPARE(opened->phase(), DownloadList::Asking);
        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        // The user never saw the other two.
        QCOMPARE(opened->count(), 1);
        QCOMPARE(files(), {asked});
        QCOMPARE(saved(asked), fileContent());
    }

    void closingTheWindowWhileSaving_data() { addModes(); }

    void closingTheWindowWhileSaving()
    {
        QFETCH(QString, mode);
        auto opened = startSlow(mode);
        QVERIFY(opened);
        QSignalSpy questioned(opened->window, SIGNAL(closingQuestioned()));
        opened->window->close();
        QCOMPARE(questioned.size(), 1);
        QVERIFY(opened->window->isVisible());
        QCOMPARE(opened->phase(), DownloadList::Saving);

        opened->window->setProperty("sure", true);
        opened->window->close();
        QCOMPARE(questioned.size(), 1);
        QVERIFY(!opened->window->isVisible());
        opened.reset();
        QTRY_COMPARE(files(), QStringList());
    }

    // As when the program ends without going through close().
    void losingTheListFirst()
    {
        auto opened = startSlow(u"guest"_s);
        QVERIFY(opened);
        opened->list.reset();
        QTRY_COMPARE(files(), QStringList());
        opened.reset();
    }

    void leavingThePageWhileSaving_data() { addModes(); }

    void leavingThePageWhileSaving()
    {
        QFETCH(QString, mode);
        const auto opened = startSlow(mode);
        QVERIFY(opened);
        opened->window->setProperty("address", m_server.address(u"/page?kind=blob"_s));
        const int before = m_server.ticks;
        QTRY_VERIFY(m_server.ticks > before + 20);
        m_server.sendRest();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QCOMPARE(saved(u"volcano.bin"_s), fileContent());
    }

    void pageThatClosesItself_data() { addModes(); }

    void pageThatClosesItself()
    {
        QFETCH(QString, mode);
        const auto opened = start(mode, u"closing"_s, u"/slow"_s);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        QSignalSpy closed(opened->window->findChild<PageView *>(), &PageView::closed);
        QTRY_VERIFY_WITH_TIMEOUT(m_server.isHolding(), filePatience);
        m_server.letGo();
        QTRY_COMPARE_WITH_TIMEOUT(closed.size(), 1, filePatience);
        const QString name = opened->name();
        opened->save();
        QTRY_COMPARE(opened->value(DownloadList::ProgressRole).toDouble(), 0.5);
        m_server.sendRest();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QCOMPARE(saved(name), fileContent());
        QTRY_VERIFY_WITH_TIMEOUT(noPageIsOpen(), filePatience);
    }

    void severalAtOnce_data() { addModes(); }

    void severalAtOnce()
    {
        QFETCH(QString, mode);
        const auto opened = start(mode, u"three"_s);
        QVERIFY(opened);
        QStringList names;
        for (int row = 0; row < 3; ++row) {
            QTRY_COMPARE_WITH_TIMEOUT(opened->phase(row), DownloadList::Asking, filePatience);
            QCOMPARE(opened->count(), row + 1);
            names << opened->name(row);
            // All get the same name, so the disk has to tell them apart.
            opened->list->save(opened->id(row), u"a.bin"_s, 0);
        }
        for (int row = 0; row < 3; ++row)
            QTRY_COMPARE_WITH_TIMEOUT(opened->phase(row), DownloadList::Saved, filePatience);
        names.sort();
        QCOMPARE(names, QStringList({u"one.bin"_s, u"three.bin"_s, u"two.bin"_s}));
        QCOMPARE(files(), QStringList({u"a (1).bin"_s, u"a (2).bin"_s, u"a.bin"_s}));
        for (const QString &name : files())
            QCOMPARE(saved(name), fileContent());
    }

    void existingFileStays()
    {
        QVERIFY(writeFile(m_folder->filePath(u"volcano.bin"_s), "mine"));
        const auto opened = start(u"guest"_s, u"link"_s);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QVERIFY(opened->value(DownloadList::PathRole).toString().endsWith(u"/volcano (1).bin"));
        QCOMPARE(saved(u"volcano.bin"_s), QByteArray("mine"));
        QCOMPARE(saved(u"volcano (1).bin"_s), fileContent());
    }

    // What a site can send to get out of the folder, or to look like something else. Alloy
    // cleans names too, so some characters are replaced where we would leave them out.
    void namesFromSites_data()
    {
        QTest::addColumn<QByteArray>("disposition");
        QTest::addColumn<QString>("name");
        const auto row = [](const char *tag, const char *value, const QString &name) {
            QTest::newRow(tag) << QByteArray("attachment; ") + value << name;
        };
        row("folder above", "filename=\"../../.bashrc\"", u"_.._.bashrc"_s);
        row("whole path", "filename=\"/etc/cron.d/job\"", u"_etc_cron.d_job"_s);
        row("encoded folders", "filename*=UTF-8''..%2F..%2F.ssh%2Fconfig", u"_.._.ssh_config"_s);
        row("hidden", "filename=\".profile\"", u"profile"_s);
        row("reversed", "filename*=UTF-8''volcano_%E2%80%AEfdp.exe", u"volcano__fdp.exe"_s);
        row("out of sight",
            "filename=\"volcano.pdf                                                        .exe\"",
            u"volcano.pdf .exe"_s);
        row("nul", "filename*=UTF-8''a.pdf%00.exe", u"a.pdf_.exe"_s);
        row("markup", "filename*=UTF-8''%3Cimg%20src%3Dx%3E.png", u"_img src=x_.png"_s);
        row("launcher", "filename=\"volcano.desktop\"", u"volcano.desktop"_s);
        QTest::newRow("long") << QByteArray("attachment; filename=\"") + QByteArray(3000, 'a')
                        + ".pdf\""
                              << QString(196, u'a') + u".pdf"_s;
    }

    void namesFromSites()
    {
        QFETCH(QByteArray, disposition);
        QFETCH(QString, name);
        m_server.disposition = disposition;
        const auto opened = start(u"guest"_s, u"visit"_s, u"/attached"_s);
        QVERIFY(opened);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Asking, filePatience);
        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QCOMPARE(files(), {opened->name()});
        QCOMPARE(QFileInfo(m_folder->filePath(files().front())).isExecutable(), false);
        QCOMPARE(opened->name(), name);
    }

    // Only the page the user is on may offer something.
    void pageOutOfSight()
    {
        const auto opened = open(u"guest"_s, m_server.address(u"/page?kind=visit&target=/slow"_s));
        const int before = m_server.ticks;
        QTRY_VERIFY_WITH_TIMEOUT(m_server.ticks > before + 2, filePatience);
        opened->window->setProperty("tabShown", false);
        auto *view = opened->window->findChild<PageView *>();
        QVERIFY(view);
        view->setAddress(m_server.address(u"/attached"_s));
        QTRY_COMPARE_WITH_TIMEOUT(m_server.filesAskedFor, 1, filePatience);
        QTest::qWait(500);
        QCOMPARE(opened->count(), 0);
        QCOMPARE(files(), {});
    }

    void withoutList()
    {
        const auto opened = open(u"guest"_s, m_server.address(u"/page?kind=blob"_s));
        const int before = m_server.ticks;
        QTRY_VERIFY_WITH_TIMEOUT(m_server.ticks > before + 2, filePatience);
        auto *view = opened->window->findChild<PageView *>();
        QVERIFY(view);
        view->setDownloads(nullptr);
        view->setAddress(m_server.address(u"/attached"_s));
        QTRY_COMPARE_WITH_TIMEOUT(m_server.filesAskedFor, 1, filePatience);
        QTest::qWait(500);
        QCOMPARE(opened->count(), 0);
        QCOMPARE(files(), {});
    }
};

WAKABA_BROWSER_TEST_MAIN(TestDownloads)
#include "tst_downloads.moc"
