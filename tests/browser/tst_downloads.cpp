// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Real downloads, in all three ways of browsing. The disk that gets full has to be given
// with WAKABA_SMALL_DISK, a directory on a file system of about one megabyte.

#include "browserfortests.h"
#include "contexts_p.h"
#include "downloadlist.h"
#include "fileserver.h"
#include "openpages.h"
#include "pagedownloads.h"
#include "pageview.h"
#include "testfiles.h"
#include "publicationfortests.h"
#include <QSemaphore>
#include <QScopeGuard>
#include <QThreadPool>

#include "include/alloy/alloy_profile.h"
#include "include/alloy/alloy_request_context.h"

#include <QPointer>
#include <QStandardPaths>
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
    QTemporaryDir m_cache;
    QByteArray m_previousCache;
    SaveCopyStep m_copyStep;
    QMap<QString, QPointer<BrowsingContext>> m_contexts;
    CefRefPtr<AlloyProfile> m_profile;

    static QStringList filesIn(const QString &folder)
    {
        return QDir(folder).entryList(
                QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    }
    QStringList files() const { return filesIn(m_folder->path()); }
    QString stagingRoot() const
    {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                .filePath(u"downloads"_s);
    }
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
                && files().filter(u".part"_s).isEmpty() && filesIn(stagingRoot()).isEmpty();
        if (!clean)
            qWarning() << "left:" << temporary << files() << filesIn(stagingRoot());
        return clean;
    }

    std::unique_ptr<Opened> open(const QString &mode, const QUrl &address,
                                 const QString &folder = {})
    {
        auto opened = std::make_unique<Opened>();
        opened->list = std::make_unique<DownloadList>(
                QStringList{folder.isEmpty() ? m_folder->path() : folder}, nullptr, m_copyStep);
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
        QVERIFY(m_temporary.isValid() && m_profileFolder.isValid() && m_cache.isValid());
        m_previousCache = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", QFile::encodeName(m_cache.path()));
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
        if (m_previousCache.isNull())
            qunsetenv("XDG_CACHE_HOME");
        else
            qputenv("XDG_CACHE_HOME", m_previousCache);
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
        m_copyStep = {};
        forcePublicationCopy = false;
        forbidPublicationPrimitives = false;
        m_folder = std::make_unique<QTemporaryDir>();
        QVERIFY(m_folder->isValid());
        m_server.disposition = "attachment; filename=\"note.txt\"";
        m_server.filesAskedFor = 0;
        m_server.offline = false;
    }

    // No page or unaccounted staging file stays after a case.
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
        // Safe destinations own hidden staging on their own filesystem.
        QCOMPARE(QDir(m_folder->path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot),
                 QStringList());
        QVERIFY(!QFileInfo::exists(m_folder->filePath(opened->name())));
        const QStringList entries = files();
        QCOMPARE(entries.size(), 1);
        QVERIFY(entries.first().startsWith(u".wakaba-"_s));
        const QString staging = m_folder->filePath(entries.first());
        QVERIFY(QFileInfo(staging).isDir());
        QVERIFY(!filesIn(staging).isEmpty());
        opened->list->cancel(opened->id());
        QCOMPARE(opened->count(), 0);
        QTRY_VERIFY(!QFileInfo::exists(staging));
        QTRY_COMPARE(files(), QStringList());
        QTRY_VERIFY(nothingElseIsLeft());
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

    void heldPublicationLetsAnotherPageLoad_data()
    {
        QTest::addColumn<int>("end");
        QTest::newRow("finish") << 0;
        QTest::newRow("cancel") << 1;
        QTest::newRow("page ends") << 2;
    }

    void nativeCopyFullDisk_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("direct");
        for (const auto *mode : {"no profile", "guest", "password"}) {
            QTest::addRow("%s hidden", mode) << QString::fromLatin1(mode) << false;
            QTest::addRow("%s direct", mode) << QString::fromLatin1(mode) << true;
        }
    }

    void nativeCopyFullDisk()
    {
        QFETCH(QString, mode);
        QFETCH(bool, direct);
        const QString disk = qEnvironmentVariable("WAKABA_COPY_SMALL_DISK");
        if (disk.isEmpty())
            QSKIP("Needs the owned small shared filesystem fixture");
        forbidPublicationPrimitives = direct;
        const auto reset = qScopeGuard([] { forbidPublicationPrimitives = false; });
        const auto opened = start(mode, u"link"_s, u"/large"_s, disk);
        QVERIFY(opened);
        QTRY_COMPARE(opened->phase(), DownloadList::Asking);
        const QString final = QDir(disk).filePath(opened->name());
        opened->save();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Failed, filePatience);
        QVERIFY(opened->problem().startsWith(describe(SaveProblem::DiskFull)));
        const auto entries = filesIn(stagingRoot());
        QCOMPARE(entries.size(), 1);
        const QString kept = QDir(stagingRoot()).filePath(entries.first() + u"/.download.part"_s);
        QCOMPARE(readFile(kept), QByteArray(4'000'000, 'x'));
        if (direct) {
            QVERIFY(QFileInfo::exists(final));
            QCOMPARE(QFileInfo(final).size(), 0);
            QVERIFY(opened->problem().contains(u"incomplete entry"));
            QVERIFY(QFile::remove(final));
        } else {
            QVERIFY(!QFileInfo::exists(final));
        }
        QVERIFY(QDir(QFileInfo(kept).absolutePath()).removeRecursively());
        QCOMPARE(filesIn(disk), QStringList());
    }

    void nativeFatKeepsStagingOnDestination_data() { addModes(); }
    void nativeFatKeepsStagingOnDestination()
    {
        QFETCH(QString, mode);
        const QString fat = qEnvironmentVariable("WAKABA_TEST_FAT_FOLDER");
        if (fat.isEmpty())
            QSKIP("Needs the owned FAT filesystem fixture");
        QTemporaryDir destination(QDir(fat).filePath(u"native-XXXXXX"_s));
        QVERIFY(destination.isValid());
        std::atomic_bool copied = false;
        m_copyStep = [&](qint64) { copied = true; };
        const auto opened = startSlow(mode, destination.path());
        QVERIFY(opened);
        const QStringList entries = filesIn(destination.path());
        QCOMPARE(entries.size(), 1);
        QVERIFY(entries.first().startsWith(u".wakaba-"));
        QCOMPARE(filesIn(stagingRoot()), QStringList());
        m_server.sendRest();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QVERIFY(!copied);
        QCOMPARE(readFile(QDir(destination.path()).filePath(opened->name())), fileContent());
        QCOMPARE(filesIn(destination.path()), QStringList{opened->name()});
    }

    void heldPublicationLetsAnotherPageLoad()
    {
        QFETCH(int, end);
        QSemaphore entered, release;
        std::atomic_bool first = true;
        m_copyStep = [&](qint64) {
            if (first.exchange(false)) {
                entered.release();
                release.acquire();
            }
        };
        forcePublicationCopy = true;
        const auto reset = qScopeGuard([] { forcePublicationCopy = false; });
        const auto unblock = qScopeGuard([&] {
            release.release();
            QThreadPool::globalInstance()->waitForDone();
        });
        const auto opened = start(u"no profile"_s, u"link"_s, u"/large"_s);
        QVERIFY(opened);
        QTRY_COMPARE(opened->phase(), DownloadList::Asking);
        opened->save();
        QTRY_VERIFY(entered.available() > 0);
        QCOMPARE(opened->phase(), DownloadList::Saving);
        bool answered = false;
        QMetaObject::invokeMethod(this, [&] { answered = true; }, Qt::QueuedConnection);
        QTRY_VERIFY(answered);
        const auto other = open(u"no profile"_s, m_server.address(u"/page?kind=link"_s));
        QVERIFY(other);
        QTRY_VERIFY(other->window->findChild<PageView *>());
        auto *view = other->window->findChild<PageView *>();
        QTRY_COMPARE(view->title(), u"Downloads"_s);
        if (end == 1)
            opened->list->cancel(opened->id());
        if (end == 2) {
            QPointer<PageView> origin = opened->window->findChild<PageView *>();
            QVERIFY(origin);
            opened->closeTab();
            QTRY_VERIFY(!origin);
            QCOMPARE(opened->phase(), DownloadList::Saving);
        }
        release.release();
        if (end == 1)
            QTRY_COMPARE(opened->count(), 0);
        else {
            QTRY_COMPARE(opened->phase(), DownloadList::Saved);
            QCOMPARE(saved(opened->name()), QByteArray(4'000'000, 'x'));
        }
    }

    // A profile can still have it from before; see forgetOldRefusal().
    void refusalOfAnOlderAlloy()
    {
        const auto context = m_contexts.value(u"password"_s)->native().context;
        const std::string address = m_server.address(u"/"_s).toString().toStdString();
        constexpr auto several = CEF_CONTENT_SETTING_TYPE_AUTOMATIC_DOWNLOADS;
        const auto setting = [&] { return context->GetContentSetting(address, address, several); };
        const auto set = [&](cef_content_setting_values_t value) {
            context->SetContentSetting(address, address, several, value);
        };
        const auto usual = setting();
        set(CEF_CONTENT_SETTING_VALUE_ALLOW);
        forgetOldRefusal(context, address);
        QCOMPARE(setting(), CEF_CONTENT_SETTING_VALUE_ALLOW);
        set(CEF_CONTENT_SETTING_VALUE_BLOCK);
        QCOMPARE(setting(), CEF_CONTENT_SETTING_VALUE_BLOCK);
        forgetOldRefusal(context, address);
        QCOMPARE(setting(), usual);

        set(CEF_CONTENT_SETTING_VALUE_BLOCK);
        const auto opened = start(u"password"_s, u"three"_s);
        QVERIFY(opened);
        for (int row = 0; row < 3; ++row) {
            QTRY_COMPARE_WITH_TIMEOUT(opened->phase(row), DownloadList::Asking, filePatience);
            opened->save(row);
            QTRY_COMPARE_WITH_TIMEOUT(opened->phase(row), DownloadList::Saved, filePatience);
        }
        QCOMPARE(files().size(), 3);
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

    void contextEndsWithTheDownload_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("no profile") << u"no profile"_s;
        QTest::newRow("guest") << u"guest"_s;
    }

    // The tab and then even its window are gone, but the page waits for the download, and
    // the context for the page.
    void contextEndsWithTheDownload()
    {
        QFETCH(QString, mode);
        QPointer<BrowsingContext> context = m_engine.createNoProfileContext();
        if (mode == u"guest"_s) {
            CefRefPtr<ContextReady> ready = new ContextReady;
            AlloyCreateMemoryRequestContext(ready);
            QTRY_VERIFY_WITH_TIMEOUT(ready->context, filePatience);
            auto native = std::make_unique<BrowsingContext::Native>();
            native->context = std::exchange(ready->context, nullptr);
            native->pages = context->native().pages;
            delete context;
            context = new BrowsingContext(std::move(native), &m_engine);
        }
        QTRY_VERIFY_WITH_TIMEOUT(context->isReady(), filePatience);
        m_contexts[u"own"_s] = context;
        const auto opened = startSlow(u"own"_s);
        QVERIFY(opened);
        context->endWith(opened->window);
        // Has the last reference once nobody else needs the context.
        const CefRefPtr<CefRequestContext> alloys = context->native().context;

        opened->closeTab();
        delete std::exchange(opened->window, nullptr);
        QTRY_VERIFY(!context);
        QTest::qWait(500);
        QVERIFY(!alloys->HasOneRef());
        QVERIFY(!noPageIsOpen());
        QCOMPARE(opened->phase(), DownloadList::Saving);

        m_server.sendRest();
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Saved, filePatience);
        QCOMPARE(saved(u"volcano.bin"_s), fileContent());
        QTRY_VERIFY_WITH_TIMEOUT(noPageIsOpen(), filePatience);
        QTRY_VERIFY_WITH_TIMEOUT(alloys->HasOneRef(), filePatience);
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

    void lockWhileSaving_data()
    {
        QTest::addColumn<bool>("tabCloses");
        QTest::newRow("tab open") << false;
        QTest::newRow("tab closed") << true;
    }

    // Nobody waits for a download then: the profile is locked, and nothing is left of it.
    void lockWhileSaving()
    {
        QFETCH(bool, tabCloses);
        QTemporaryDir folder;
        CefRefPtr<AlloyProfile> profile =
                AlloyCreateProfile(folder.filePath(u"profile"_s).toStdU16String(), "correct horse");
        QVERIFY(profile);
        CefRefPtr<ContextReady> ready = new ContextReady;
        QVERIFY(AlloyCreateEncryptedRequestContext(profile, nullptr, ready));
        QTRY_VERIFY_WITH_TIMEOUT(ready->context, firstPagePatience);
        auto *context =
                new BrowsingContext(m_contexts.value(u"no profile"_s)->native().pages, &m_engine);
        const_cast<BrowsingContext::Native &>(context->native()).context = ready->context;
        m_contexts[u"locked"_s] = context;
        const auto opened = startSlow(u"locked"_s);
        QVERIFY(opened);
        if (tabCloses) {
            opened->closeTab();
            QTest::qWait(500);
        }
        QCOMPARE(opened->phase(), DownloadList::Saving);

        delete context;
        ready = nullptr;
        CefRefPtr<ProfileLocked> locked = new ProfileLocked;
        QVERIFY(profile->LockAsync(locked));
        QTRY_VERIFY_WITH_TIMEOUT(locked->done, filePatience);
        QTRY_COMPARE_WITH_TIMEOUT(opened->phase(), DownloadList::Failed, filePatience);
        QTRY_COMPARE(files(), QStringList());
        QTRY_VERIFY_WITH_TIMEOUT(noPageIsOpen(), filePatience);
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
