/*
 *   SPDX-FileCopyrightText: 2026 Muhtasham Nawr al-Mahmud <muhtaseem2005@gmail.com>
 *
 *   SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QPointer>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUrl>

#include <flatpak.h>

#include <resources/AbstractResource.h>
#include <resources/AbstractResourcesBackend.h>
#include <resources/AbstractSourcesBackend.h>
#include <resources/ResourcesModel.h>
#include <resources/ResourcesProxyModel.h>
#include <resources/SourcesModel.h>

using namespace Qt::StringLiterals;

namespace
{
struct Remote {
    QString name;
    QString url;
    int prio = 1;
    bool user = false;
    QStringList appIds = {};
    QString releaseDate = {};
};

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
}

bool createInstallation(const QString &dir, const QList<Remote> &remotes)
{
    const QString arch = QString::fromUtf8(flatpak_get_default_arch());
    for (const auto &sub : {u"/repo/objects"_s,
                            u"/repo/refs/heads"_s,
                            u"/repo/refs/mirrors"_s,
                            u"/repo/refs/remotes"_s,
                            u"/repo/state"_s,
                            u"/repo/extensions"_s,
                            u"/repo/tmp/cache"_s}) {
        if (!QDir().mkpath(dir + sub)) {
            return false;
        }
    }

    QString cfg = u"[core]\nrepo_version=1\nmode=bare-user-only\n"_s;
    for (const Remote &r : remotes) {
        cfg += u"\n[remote \"%1\"]\nurl=%2\ngpg-verify=false\nxa.title=%1\nxa.prio=%3\n"_s.arg(r.name, r.url).arg(r.prio);
        const QString base = dir + u"/appstream/"_s + r.name + u'/' + arch;
        if (!QDir().mkpath(base + u"/active"_s) || !writeFile(base + u"/.timestamp"_s, "0\n")) {
            return false;
        }
        QString xml = u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<components version=\"0.8\" origin=\"%1\">\n"_s.arg(r.name);
        const QString releases = r.releaseDate.isEmpty() ? QString() : u"<releases><release version=\"1.0\" date=\"%1\"/></releases>"_s.arg(r.releaseDate);
        for (const QString &id : r.appIds) {
            xml +=
                u"<component type=\"desktop-application\"><id>%1</id><name>Pomodoro %1</name>%2<bundle type=\"flatpak\">app/%1/%3/stable</bundle></component>\n"_s
                    .arg(id, releases, arch);
        }
        xml += u"</components>\n"_s;
        if (!writeFile(base + u"/active/appstream.xml"_s, xml.toUtf8())) {
            return false;
        }
    }
    return writeFile(dir + u"/repo/config"_s, cfg.toUtf8());
}

class ForeignResource : public AbstractResource
{
    Q_OBJECT
public:
    ForeignResource(AbstractResourcesBackend *parent, QString id)
        : AbstractResource(parent)
        , m_id(std::move(id))
    {
    }
    QString packageName() const override
    {
        return m_id;
    }
    QString name() const override
    {
        return m_id;
    }
    QString comment() override
    {
        return {};
    }
    QVariant icon() const override
    {
        return {};
    }
    bool canExecute() const override
    {
        return false;
    }
    void invokeApplication() const override
    {
    }
    State state() override
    {
        return None;
    }
    bool hasCategory(const QString &) const override
    {
        return false;
    }
    Type type() const override
    {
        return Application;
    }
    quint64 size() override
    {
        return 0;
    }
    QJsonArray licenses() override
    {
        return {};
    }
    QString installedVersion() const override
    {
        return {};
    }
    QString availableVersion() const override
    {
        return {};
    }
    QString longDescription() override
    {
        return {};
    }
    QString origin() const override
    {
        return u"distro"_s;
    }
    QString section() override
    {
        return {};
    }
    QString author() const override
    {
        return {};
    }
    QList<PackageState> addonsInformation() override
    {
        return {};
    }
    QString appstreamId() const override
    {
        return m_id;
    }
    QString sourceIcon() const override
    {
        return {};
    }
    QDate releaseDate() const override
    {
        return {};
    }
    void fetchChangelog() override
    {
    }

private:
    QString m_id;
};

class BatchReplayBackend : public AbstractResourcesBackend
{
    Q_OBJECT
public:
    QList<QVector<StreamResult>> batches;

    bool isValid() const override
    {
        return true;
    }
    bool hasApplications() const override
    {
        return true;
    }
    AbstractReviewsBackend *reviewsBackend() const override
    {
        return nullptr;
    }
    AbstractBackendUpdater *backendUpdater() const override
    {
        return nullptr;
    }
    int updatesCount() const override
    {
        return 0;
    }
    QString displayName() const override
    {
        return {};
    }
    int fetchingUpdatesProgress() const override
    {
        return 100;
    }
    using AbstractResourcesBackend::installApplication;
    Transaction *installApplication(AbstractResource *, const AddonList &) override
    {
        return nullptr;
    }
    Transaction *removeApplication(AbstractResource *) override
    {
        return nullptr;
    }
    void checkForUpdates() override
    {
    }

    ResultsStream *search(const Filters &) override
    {
        auto *stream = new ResultsStream(u"BatchReplay"_s);
        QTimer::singleShot(0, stream, [stream, batches = batches]() {
            for (const auto &batch : batches) {
                Q_EMIT stream->resourcesFound(batch);
            }
            stream->finish();
        });
        return stream;
    }
};
}

class FlatpakPriorityTest : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_root;
    std::unique_ptr<ResourcesModel> m_model;
    AbstractResourcesBackend *m_backend = nullptr;
    AbstractSourcesBackend *m_sources = nullptr;

    void resetBackend()
    {
        if (m_sources) {
            SourcesModel::global()->removeSourceModel(m_sources->sources());
            m_sources = nullptr;
        }
        m_backend = nullptr;
        m_model.reset();
    }

    bool loadRemotes(const QList<Remote> &remotes, const QList<Remote> &extraSystemRemotes = {})
    {
        resetBackend();
        const QString sys = m_root.path() + u"/system"_s;
        const QString usr = m_root.path() + u"/user"_s;
        const QString extra = m_root.path() + u"/extra-system"_s;
        QDir(sys).removeRecursively();
        QDir(usr).removeRecursively();
        QDir(extra).removeRecursively();
        QDir(m_root.path() + u"/xdg-cache/appstream"_s).removeRecursively();

        QList<Remote> sysRemotes, usrRemotes;
        for (const Remote &r : remotes) {
            (r.user ? usrRemotes : sysRemotes).append(r);
        }
        if (!createInstallation(sys, sysRemotes) || !createInstallation(usr, usrRemotes) || !createInstallation(extra, extraSystemRemotes)) {
            return false;
        }

        m_model = std::make_unique<ResourcesModel>(u"flatpak-backend"_s);
        m_backend = m_model->backends().value(0);
        if (!m_backend) {
            return false;
        }

        QSignalSpy initSpy(m_backend, SIGNAL(initialized()));
        if (!remotes.isEmpty()) {
            initSpy.wait(10000);
        }
        for (auto *sb : SourcesModel::global()->sources()) {
            if (sb->resourcesBackend() == m_backend) {
                m_sources = sb;
                break;
            }
        }
        return m_sources != nullptr;
    }

    QStringList sourceOrder() const
    {
        QStringList ids;
        auto *m = m_sources->sources();
        for (int i = 0; i < m->rowCount(); ++i) {
            ids << m->index(i, 0).data(AbstractSourcesBackend::DisambiguatedIdRole).toString();
        }
        return ids;
    }

    QVector<AbstractResource *> search(const AbstractResourcesBackend::Filters &filter)
    {
        auto *stream = m_backend->search(filter);
        QPointer<ResultsStream> guard(stream);
        QVector<AbstractResource *> res;
        connect(stream, &ResultsStream::resourcesFound, this, [&res](const QVector<StreamResult> &batch) {
            for (const auto &r : batch) {
                res.append(r.resource);
            }
        });
        Q_ASSERT(QTest::qWaitFor(
            [&] {
                return guard.isNull();
            },
            10000));
        return res;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(m_root.isValid());
        for (const auto &sub : {u"/config/installations.d"_s, u"/cache"_s, u"/xdg-cache"_s}) {
            QVERIFY(QDir().mkpath(m_root.path() + sub));
        }
        QVERIFY(writeFile(m_root.path() + u"/config/installations.d/extra.conf"_s,
                          u"[Installation \"extra\"]\nPath=%1/extra-system\nDisplayName=Extra\n"_s.arg(m_root.path()).toUtf8()));
        qunsetenv("FLATPAK_TEST_MODE");
        qputenv("FLATPAK_SYSTEM_DIR", (m_root.path() + u"/system"_s).toUtf8());
        qputenv("FLATPAK_USER_DIR", (m_root.path() + u"/user"_s).toUtf8());
        qputenv("FLATPAK_CONFIG_DIR", (m_root.path() + u"/config"_s).toUtf8());
        qputenv("FLATPAK_SYSTEM_CACHE_DIR", (m_root.path() + u"/cache"_s).toUtf8());
        qputenv("XDG_CACHE_HOME", (m_root.path() + u"/xdg-cache"_s).toUtf8());
    }

    void init()
    {
        KSharedConfig::openConfig()->deleteGroup(u"FlatpakSources"_s);
        KSharedConfig::openConfig()->sync();
    }

    void cleanup()
    {
        resetBackend();
    }

    void testCrossScopePriorities()
    {
        QVERIFY(loadRemotes({
            {u"sys-high"_s, u"https://dl.flathub.org/repo/"_s, 8, false},
            {u"sys-low"_s, u"https://dl.flathub.org/repo/"_s, 2, false},
            {u"user-top"_s, u"https://dl.flathub.org/repo/"_s, 10, true},
            {u"user-mid"_s, u"https://dl.flathub.org/repo/"_s, 5, true},
        }));
        QCOMPARE(sourceOrder(), QStringList({u"user-top-user"_s, u"sys-high-system"_s, u"user-mid-user"_s, u"sys-low-system"_s}));
        QCOMPARE(m_sources->firstDisambiguatedSourceId(), u"user-top-user"_s);
        QCOMPARE(m_sources->lastDisambiguatedSourceId(), u"sys-low-system"_s);

        // Multiple system installations with the same remote name must stay distinct
        QVERIFY(loadRemotes(
            {
                {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 5, false},
                {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 3, true, {u"org.kde.UserApp"_s}},
                {u"flathub-alt"_s, u"https://dl.flathub.org/repo/"_s, 1, true, {u"org.kde.AltApp"_s}},
            },
            {
                {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 10, false},
            }));
        QCOMPARE(sourceOrder(), QStringList({u"flathub-system-extra"_s, u"flathub-system"_s, u"flathub-user"_s, u"flathub-alt-user"_s}));

        // Removing a same-URL remote must leave its sibling intact and loaded
        QVERIFY(m_sources->removeSource(u"flathub-alt-user"_s));
        QCOMPARE(sourceOrder(), QStringList({u"flathub-system-extra"_s, u"flathub-system"_s, u"flathub-user"_s}));
        AbstractResourcesBackend::Filters f;
        f.resourceUrl = QUrl(u"appstream://org.kde.UserApp"_s);
        const auto kept = search(f);
        QCOMPARE(kept.count(), 1);
        QCOMPARE(kept[0]->disambiguatedOrigin(), u"flathub-user"_s);
    }

    void testPrioOverridesKConfigAndHandlesEqualZero()
    {
        KSharedConfig::openConfig()->group(u"FlatpakSources"_s).writeEntry("Sources", QStringList{u"flathub-user"_s, u"flathub-system"_s});
        QVERIFY(loadRemotes({
            {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 10, false},
            {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 1, true},
        }));
        QCOMPARE(sourceOrder(), QStringList({u"flathub-system"_s, u"flathub-user"_s}));

        resetBackend();
        KSharedConfig::openConfig()->deleteGroup(u"FlatpakSources"_s);
        QVERIFY(loadRemotes({
            {u"zero-usr"_s, u"https://z2.example/"_s, 0, true},
            {u"zero-b"_s, u"https://zb.example/"_s, 0, false},
            {u"zero-a"_s, u"https://za.example/"_s, 0, false},
        }));
        QCOMPARE(sourceOrder(), QStringList({u"zero-a-system"_s, u"zero-b-system"_s, u"zero-usr-user"_s}));
    }

    void testEqualPriorityDisambiguationPersists()
    {
        const QList<Remote> equal = {
            {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 1, false},
            {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 1, true},
        };
        QVERIFY(loadRemotes(equal));
        QCOMPARE(sourceOrder(), QStringList({u"flathub-system"_s, u"flathub-user"_s}));
        QVERIFY(m_sources->moveSource(u"flathub-user"_s, -1));

        // Reload persists disambiguated order; unknown equal-prio remote appends at end
        auto withExtra = equal;
        withExtra.append({u"extra"_s, u"https://extra.example/"_s, 1, true});
        QVERIFY(loadRemotes(withExtra));
        QCOMPARE(sourceOrder(), QStringList({u"flathub-user"_s, u"flathub-system"_s, u"extra-user"_s}));

        // Reload without moveSource() must not clobber saved order
        QVERIFY(loadRemotes({equal.constFirst()}));
        QVERIFY(loadRemotes(withExtra));
        QCOMPARE(sourceOrder(), QStringList({u"flathub-user"_s, u"flathub-system"_s, u"extra-user"_s}));

        // Legacy undisambiguated KConfig entries are normalised on load
        resetBackend();
        KSharedConfig::openConfig()->group(u"FlatpakSources"_s).writeEntry("Sources", QStringList{u"b"_s, u"a"_s});
        QVERIFY(loadRemotes({
            {u"a"_s, u"https://a.example/"_s, 1, false},
            {u"b"_s, u"https://b.example/"_s, 1, true},
        }));
        QCOMPARE(sourceOrder(), QStringList({u"b-user"_s, u"a-system"_s}));
    }

    void testSearchOrdersSameNamedRemotes_data()
    {
        QTest::addColumn<int>("sysPrio");
        QTest::addColumn<int>("usrPrio");
        QTest::addColumn<QString>("first");
        QTest::addColumn<QString>("second");
        QTest::newRow("system-first") << 10 << 1 << u"flathub-system"_s << u"flathub-user"_s;
        QTest::newRow("user-first") << 1 << 10 << u"flathub-user"_s << u"flathub-system"_s;
    }

    void testSearchOrdersSameNamedRemotes()
    {
        QFETCH(int, sysPrio);
        QFETCH(int, usrPrio);
        QFETCH(QString, first);
        QFETCH(QString, second);

        QStringList apps;
        for (int i = 0; i < 24; ++i) {
            apps << u"org.kde.Pomodoro%1"_s.arg(i, 2, 10, QLatin1Char('0'));
        }
        const QString arch = QString::fromUtf8(flatpak_get_default_arch());

        QVERIFY(loadRemotes({
            {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, sysPrio, false, apps},
            {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, usrPrio, true, apps},
        }));
        QCOMPARE(sourceOrder(), QStringList({first, second}));
        m_model->setCurrentApplicationBackend(m_backend, false);

        AbstractResourcesBackend::Filters f;
        f.search = u"Pomodoro"_s;
        const auto textRes = search(f);
        QCOMPARE(textRes.count(), apps.size() * 2);
        QHash<QString, QStringList> seen;
        for (auto *r : textRes) {
            seen[r->appstreamId()] << r->disambiguatedOrigin();
        }
        for (const QString &id : apps) {
            QCOMPARE(seen.value(id), QStringList({first, second}));
        }

        // ResourcesProxyModel must preserve priority order through stable_sort and deduplication
        ResourcesProxyModel dedup;
        dedup.setSearch(u"Pomodoro"_s);
        dedup.componentComplete();
        QVERIFY(QTest::qWaitFor(
            [&] {
                return !dedup.isBusy();
            },
            10000));
        QCOMPARE(dedup.rowCount(), apps.size());
        for (int i = 0; i < apps.size(); ++i) {
            QCOMPARE(dedup.resourceAt(i)->disambiguatedOrigin(), first);
        }

        ResourcesProxyModel all;
        all.setAllBackends(true);
        all.setSearch(u"Pomodoro"_s);
        all.componentComplete();
        QVERIFY(QTest::qWaitFor(
            [&] {
                return !all.isBusy();
            },
            10000));
        QCOMPARE(all.rowCount(), apps.size() * 2);
        all.invalidateSorting();
        for (int i = 0; i < apps.size(); ++i) {
            QCOMPARE(all.resourceAt(i * 2)->disambiguatedOrigin(), first);
            QCOMPARE(all.resourceAt(i * 2 + 1)->disambiguatedOrigin(), second);
        }

        // When another backend populates an app first, a preferred-backend batch must replace it with its highest-priority copy
        AbstractResourcesBackend::Filters uf;
        uf.resourceUrl = QUrl(u"appstream://"_s + apps.constFirst());
        const auto pair = search(uf);
        QCOMPARE(pair.count(), 2);
        QCOMPARE(pair[0]->disambiguatedOrigin(), first);
        QCOMPARE(pair[1]->disambiguatedOrigin(), second);

        BatchReplayBackend replay;
        ForeignResource foreign(&replay, apps.constFirst());
        replay.batches = {{{&foreign, 0}}, {{pair[0], 0}, {pair[1], 0}}};
        ResourcesProxyModel crossBatch;
        crossBatch.setBackendFilter(&replay);
        crossBatch.componentComplete();
        QVERIFY(QTest::qWaitFor(
            [&] {
                return !crossBatch.isBusy();
            },
            10000));
        QCOMPARE(crossBatch.rowCount(), 1);
        QCOMPARE(crossBatch.resourceAt(0)->backend(), m_backend);
        QCOMPARE(crossBatch.resourceAt(0)->disambiguatedOrigin(), first);

        for (const QString &id : {apps.constFirst(), apps.constLast()}) {
            for (const QUrl &url : {QUrl(u"appstream://"_s + id), QUrl(u"flatpak:app/"_s + id + u'/' + arch + u"/stable"_s)}) {
                AbstractResourcesBackend::Filters urlFilter;
                urlFilter.resourceUrl = url;
                const auto res = search(urlFilter);
                QCOMPARE(res.count(), 2);
                QCOMPARE(res[0]->disambiguatedOrigin(), first);
                QCOMPARE(res[1]->disambiguatedOrigin(), second);
            }
        }
    }

    void testDeduplicationRespectsPriorityOverSortRole()
    {
        const QStringList apps = {u"org.kde.PomodoroMeta"_s};
        QVERIFY(loadRemotes({
            {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 10, false, apps, u"2025-01-01"_s},
            {u"flathub"_s, u"https://dl.flathub.org/repo/"_s, 1, true, apps, u"2026-06-01"_s},
        }));
        m_model->setCurrentApplicationBackend(m_backend, false);

        ResourcesProxyModel proxy;
        proxy.setSortRole(ResourcesProxyModel::ReleaseDateRole);
        proxy.setSortOrder(Qt::DescendingOrder);
        proxy.setSearch(u"PomodoroMeta"_s);
        proxy.componentComplete();
        QVERIFY(QTest::qWaitFor(
            [&] {
                return !proxy.isBusy();
            },
            10000));
        QCOMPARE(proxy.rowCount(), 1);
        QCOMPARE(proxy.resourceAt(0)->disambiguatedOrigin(), u"flathub-system"_s);
    }

    void testRemoveSourceOriginCheck()
    {
        const QString arch = QString::fromUtf8(flatpak_get_default_arch());
        const QString mockRoot = m_root.path() + u"/mock-repo-root"_s;
        const QString repo = mockRoot + u"/repo"_s;
        const QString buildDir = mockRoot + u"/build"_s;
        QDir(mockRoot).removeRecursively();
        QVERIFY(QDir().mkpath(buildDir + u"/files"_s));
        QVERIFY(QDir().mkpath(buildDir + u"/usr"_s));
        QVERIFY(writeFile(
            buildDir + u"/metadata"_s,
            u"[Runtime]\nname=org.kde.DiscoverMock\nruntime=org.kde.DiscoverMock/%1/stable\nsdk=org.kde.DiscoverMock/%1/stable\n"_s.arg(arch).toUtf8()));

        const auto runFlatpak = [](const QStringList &args) {
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(u"flatpak"_s, args);
            if (!p.waitForStarted() || !p.waitForFinished(30000) || p.exitCode() != 0) {
                qWarning() << "flatpak failed:" << args << p.readAll();
                return false;
            }
            return true;
        };
        QVERIFY(runFlatpak({u"build-export"_s, u"--runtime"_s, u"--disable-sandbox"_s, u"--arch="_s + arch, repo, buildDir, u"stable"_s}));
        QVERIFY(runFlatpak({u"build-update-repo"_s, repo}));

        const QString repoUrl = QUrl::fromLocalFile(repo).toString();
        const QString refStr = u"runtime/org.kde.DiscoverMock/"_s + arch + u"/stable"_s;
        const auto isInstalled = [&arch]() {
            g_autoptr(FlatpakInstallation) user = flatpak_installation_new_user(nullptr, nullptr);
            if (!user) {
                return false;
            }
            g_autoptr(FlatpakInstalledRef) ref = flatpak_installation_get_installed_ref(user,
                                                                                        FLATPAK_REF_KIND_RUNTIME,
                                                                                        "org.kde.DiscoverMock",
                                                                                        arch.toUtf8().constData(),
                                                                                        "stable",
                                                                                        nullptr,
                                                                                        nullptr);
            return ref != nullptr;
        };

        // Case 1: ref installed from flathub; removing same-URL flathub-alt must not prompt or uninstall it
        const QList<Remote> pair = {
            {u"flathub"_s, repoUrl, 5, true, {u"org.kde.UserApp"_s}},
            {u"flathub-alt"_s, repoUrl, 1, true, {u"org.kde.AltApp"_s}},
        };
        QVERIFY(loadRemotes(pair));
        QVERIFY(runFlatpak({u"install"_s, u"--user"_s, u"--noninteractive"_s, u"flathub"_s, refStr}));
        QVERIFY(isInstalled());
        {
            QSignalSpy proceedSpy(m_sources, &AbstractSourcesBackend::proceedRequest);
            QVERIFY(m_sources->removeSource(u"flathub-alt-user"_s));
            QCOMPARE(proceedSpy.count(), 0);
            QCOMPARE(sourceOrder(), QStringList({u"flathub-user"_s}));
            QVERIFY(isInstalled());
        }

        // Case 2: ref installed from flathub-alt; removing flathub-alt prompts, and confirming uninstalls it while keeping flathub
        QVERIFY(loadRemotes(pair));
        QVERIFY(runFlatpak({u"install"_s, u"--user"_s, u"--noninteractive"_s, u"flathub-alt"_s, refStr}));
        QVERIFY(isInstalled());
        {
            QSignalSpy proceedSpy(m_sources, &AbstractSourcesBackend::proceedRequest);
            QVERIFY(!m_sources->removeSource(u"flathub-alt-user"_s));
            QCOMPARE(proceedSpy.count(), 1);
            m_sources->proceed();
            QCOMPARE(sourceOrder(), QStringList({u"flathub-user"_s}));
            QVERIFY(!isInstalled());

            AbstractResourcesBackend::Filters f;
            f.resourceUrl = QUrl(u"appstream://org.kde.UserApp"_s);
            const auto kept = search(f);
            QCOMPARE(kept.count(), 1);
            QCOMPARE(kept[0]->disambiguatedOrigin(), u"flathub-user"_s);
        }
    }
};

QTEST_GUILESS_MAIN(FlatpakPriorityTest)

#include "FlatpakPriorityTest.moc"
