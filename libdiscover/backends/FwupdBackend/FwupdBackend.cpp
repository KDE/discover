/*
 *   SPDX-FileCopyrightText: 2013 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
 *   SPDX-FileCopyrightText: 2018 Abhijeet Sharma <sharma.abhijeet2096@gmail.com>
 *
 *   SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "FwupdBackend.h"
#include "../DiscoverVersion.h"
#include "FwupdResource.h"
#include "FwupdSourcesBackend.h"
#include "FwupdTransaction.h"
#include <Transaction/Transaction.h>
#include <Transaction/TransactionModel.h>
#include <resources/SourcesModel.h>
#include <resources/StandardBackendUpdater.h>

#include <KAboutData>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KPluginFactory>
#include <KSharedConfig>
#include <QCoreApplication>
#include <QPointer>
#include <functional>
#include <memory>

using FwupdCallback = std::function<void(GObject *, GAsyncResult *)>;

// The last request (or the caller, when there are none) completes the batch.
class FwupdRequestBatch
{
public:
    explicit FwupdRequestBatch(std::function<void()> finished)
        : m_finished(std::move(finished))
    {
    }

    ~FwupdRequestBatch()
    {
        m_finished();
    }

private:
    std::function<void()> m_finished;
};

static void fwupdCallback(GObject *source, GAsyncResult *result, gpointer data)
{
    std::unique_ptr<FwupdCallback> callback(static_cast<FwupdCallback *>(data));
    (*callback)(source, result);
}

DISCOVER_BACKEND_PLUGIN(FwupdBackend)

FwupdBackend::FwupdBackend(QObject *parent)
    : AbstractResourcesBackend(parent)
    , m_client(fwupd_client_new())
    , m_updater(new StandardBackendUpdater(this))
    , m_cancellable(g_cancellable_new())
{
    fwupd_client_connect_async(m_client.get(),
                               m_cancellable.get(),
                               fwupdCallback,
                               new FwupdCallback([guard = QPointer(this)](GObject *source, GAsyncResult *result) {
                                   g_autoptr(GError) error = nullptr;
                                   const bool connected = fwupd_client_connect_finish(FWUPD_CLIENT(source), result, &error);
                                   if (!guard)
                                       return;
                                   if (!connected) {
                                       guard->handleError(error);
                                       guard->m_isValid = false;
                                       Q_EMIT guard->invalidated();
                                       return;
                                   }
                                   fwupd_client_set_user_agent_for_package(guard->m_client.get(), "plasma-discover", version.data());
                                   connect(guard->m_updater, &StandardBackendUpdater::updatesCountChanged, guard, &FwupdBackend::updatesCountChanged);
                                   connect(TransactionModel::global(), &TransactionModel::lastTransactionFinished, guard, &FwupdBackend::refreshDevices);
                                   SourcesModel::global()->addSourcesBackend(new FwupdSourcesBackend(guard));
                                   QTimer::singleShot(0, guard, &FwupdBackend::checkForUpdates);
                                   Q_EMIT guard->contentsChanged();
                               }));
}

QMap<GChecksumType, QCryptographicHash::Algorithm> FwupdBackend::gchecksumToQChryptographicHash()
{
    static QMap<GChecksumType, QCryptographicHash::Algorithm> map;
    if (map.isEmpty()) {
        map.insert(G_CHECKSUM_SHA1, QCryptographicHash::Sha1);
        map.insert(G_CHECKSUM_SHA256, QCryptographicHash::Sha256);
        map.insert(G_CHECKSUM_SHA512, QCryptographicHash::Sha512);
        map.insert(G_CHECKSUM_MD5, QCryptographicHash::Md5);
    }
    return map;
}

FwupdBackend::~FwupdBackend()
{
    g_cancellable_cancel(m_cancellable.get());
}

void FwupdBackend::addResource(FwupdResource *res)
{
    res->setParent(this);
    auto &r = m_resources[res->packageName()];
    if (r) {
        Q_EMIT resourceRemoved(r);
        delete r;
    }
    r = res;
    Q_ASSERT(m_resources.value(res->packageName()) == res);
}

FwupdResource *FwupdBackend::createRelease(FwupdDevice *device)
{
    FwupdRelease *release = fwupd_device_get_release_default(device);
    FwupdResource *res = new FwupdResource(device, QString::fromUtf8(fwupd_release_get_appstream_id(release)), this);
    res->setReleaseDetails(release);

    /* the same as we have already */
    if (qstrcmp(fwupd_device_get_version(device), fwupd_release_get_version(release)) == 0) {
        qWarning() << "Fwupd Error: same firmware version as installed";
    }

    return res;
}

void FwupdBackend::addUpdates()
{
    fwupd_client_get_devices_async(
        m_client.get(),
        m_cancellable.get(),
        fwupdCallback,
        new FwupdCallback([guard = QPointer(this)](GObject *source, GAsyncResult *result) {
            g_autoptr(GError) error = nullptr;
            g_autoptr(GPtrArray) devices = fwupd_client_get_devices_finish(FWUPD_CLIENT(source), result, &error);
            if (!guard)
                return;
            auto self = guard.data();
            if (!devices) {
                if (!g_error_matches(error, FWUPD_ERROR, FWUPD_ERROR_NOTHING_TO_DO))
                    self->handleError(error);
                self->finishRefresh();
                return;
            }
            auto batch = std::make_shared<FwupdRequestBatch>([guard]() {
                if (guard)
                    guard->finishRefresh();
            });
            bool needsReboot = false;
            for (uint i = 0; i < devices->len; ++i) {
                auto device = std::shared_ptr<FwupdDevice>(FWUPD_DEVICE(g_object_ref(g_ptr_array_index(devices, i))), [](FwupdDevice *d) {
                    g_object_unref(d);
                });
                if (!fwupd_device_has_flag(device.get(), FWUPD_DEVICE_FLAG_SUPPORTED) || fwupd_device_has_flag(device.get(), FWUPD_DEVICE_FLAG_LOCKED)
                    || !fwupd_device_has_flag(device.get(), FWUPD_DEVICE_FLAG_UPDATABLE))
                    continue;
                needsReboot |= fwupd_device_get_update_state(device.get()) == FWUPD_UPDATE_STATE_NEEDS_REBOOT;
                fwupd_client_get_upgrades_async(
                    self->m_client.get(),
                    fwupd_device_get_id(device.get()),
                    self->m_cancellable.get(),
                    fwupdCallback,
                    new FwupdCallback([guard, device, batch](GObject *source, GAsyncResult *result) {
                        Q_UNUSED(batch);
                        g_autoptr(GError) error = nullptr;
                        g_autoptr(GPtrArray) rels = fwupd_client_get_upgrades_finish(FWUPD_CLIENT(source), result, &error);
                        if (!guard) {
                            return;
                        }
                        auto self = guard.data();
                        if (rels && rels->len > 0) {
                            fwupd_device_add_release(device.get(), FWUPD_RELEASE(g_ptr_array_index(rels, 0)));
                            auto res = self->createApp(device.get());
                            if (res) {
                                QStringList descriptions;
                                for (uint j = 0; j < rels->len; ++j) {
                                    auto release = FWUPD_RELEASE(g_ptr_array_index(rels, j));
                                    const QString description = QString::fromUtf8(fwupd_release_get_description(release));
                                    if (!description.isEmpty()) {
                                        const QString version = i18n("Version %1", QString::fromUtf8(fwupd_release_get_version(release)));
                                        descriptions << (rels->len == 1 ? description : QStringLiteral("### %1  <br/>\n\n%2").arg(version, description));
                                    }
                                }
                                res->setDescription(descriptions.join(QStringLiteral("\n\n")));
                                auto installed = self->m_resources.value(res->packageName());
                                if (installed)
                                    res->setInstalledVersion(installed->availableVersion());
                                self->addResource(res);
                            }
                        } else if (error && !g_error_matches(error, FWUPD_ERROR, FWUPD_ERROR_NOT_SUPPORTED)
                                   && !g_error_matches(error, FWUPD_ERROR, FWUPD_ERROR_NOTHING_TO_DO)) {
                            self->handleError(error);
                        }
                    }));
            }
            self->m_updater->setNeedsReboot(needsReboot);
        }));
}

void FwupdBackend::finishRefresh()
{
    m_fetching = false;
    if (m_refreshPending) {
        m_refreshPending = false;
        refreshDevices();
        return;
    }
    Q_EMIT fetchingUpdatesProgressChanged();
    Q_EMIT contentsChanged();
    Q_EMIT initialized();
}

QByteArray FwupdBackend::getChecksum(const QString &filename, QCryptographicHash::Algorithm hashAlgorithm)
{
    QFile f(filename);
    if (!f.open(QFile::ReadOnly)) {
        qWarning() << "could not open to check" << filename;
        return {};
    }

    QCryptographicHash hash(hashAlgorithm);
    if (!hash.addData(&f)) {
        qWarning() << "could not read to check" << filename;
        return {};
    }

    return hash.result().toHex();
}

FwupdResource *FwupdBackend::createApp(FwupdDevice *device)
{
    FwupdRelease *release = fwupd_device_get_release_default(device);
    std::unique_ptr<FwupdResource> app(createRelease(device));

    if (!app->isLiveUpdatable()) {
        qWarning() << "Fwupd Error: " << app->name() << "[" << app->id() << "]"
                   << "cannot be updated";
        return nullptr;
    }

    if (app->id().isNull()) {
        qWarning() << "Fwupd Error: No id for firmware";
        return nullptr;
    }

    if (app->availableVersion().isNull()) {
        qWarning() << "Fwupd Error: No version! for " << app->id();
        return nullptr;
    }

    GPtrArray *checksums = fwupd_release_get_checksums(release);
    if (checksums->len == 0) {
        qWarning() << "Fwupd Error: " << app->name() << "[" << app->id() << "] has no checksums, ignoring as unsafe";
        return nullptr;
    }

#if FWUPD_CHECK_VERSION(1, 5, 6)
    GPtrArray *locations = fwupd_release_get_locations(release);
    const QUrl update_uri(locations->len == 0 ? QString::fromUtf8("") : QString::fromUtf8((const gchar *)g_ptr_array_index(locations, 0)));
#else
    const QUrl update_uri(QString::fromUtf8(fwupd_release_get_uri(release)));
#endif
    if (!update_uri.isValid()) {
        qWarning() << "Fwupd Error: No Update URI available for" << app->name() << "[" << app->id() << "]";
        return nullptr;
    }

    /* Checking for firmware in the cache? */
    const QString filename_cache = app->cacheFile();
    if (QFile::exists(filename_cache)) {
        /* Currently LVFS supports SHA1 only*/
        const QByteArray checksum_tmp(fwupd_checksum_get_by_kind(checksums, G_CHECKSUM_SHA1));
        const QByteArray checksum = getChecksum(filename_cache, QCryptographicHash::Sha1);
        if (checksum_tmp != checksum) {
            QFile::remove(filename_cache);
        }
    }

    app->setState(AbstractResource::Upgradeable);
    return app.release();
}

void FwupdBackend::handleError(GError *perror)
{
    // TODO: localise the error message
    if (perror && !g_error_matches(perror, FWUPD_ERROR, FWUPD_ERROR_INVALID_FILE) && !g_error_matches(perror, FWUPD_ERROR, FWUPD_ERROR_NOT_SUPPORTED)
        && !g_error_matches(perror, FWUPD_ERROR, FWUPD_ERROR_NOTHING_TO_DO)) {
        const QString msg = QString::fromUtf8(perror->message);
        QTimer::singleShot(0, this, [this, msg]() {
            Q_EMIT passiveMessage(msg);
        });
        qWarning() << "Fwupd Error" << perror->code << perror->message;
    }
    // else
    //     qDebug() << "Fwupd skipped" << perror->code << perror->message;

    Q_EMIT contentsChanged();
}

QString FwupdBackend::cacheFile(const QString &kind, const QString &basename)
{
    const QDir cacheDir(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation));
    const QString cacheDirFile = cacheDir.filePath(kind);

    if (!QFileInfo::exists(cacheDirFile) && !cacheDir.mkpath(kind)) {
        qWarning() << "Fwupd Error: cannot make  cache directory!";
        return {};
    }

    return cacheDir.filePath(kind + QLatin1Char('/') + basename);
}

void FwupdBackend::setDevices(GPtrArray *devices)
{
    if (!devices) {
        finishRefresh();
        return;
    }
    auto batch = std::make_shared<FwupdRequestBatch>([guard = QPointer(this)]() {
        if (guard)
            guard->addUpdates();
    });
    for (uint i = 0; i < devices->len; ++i) {
        auto device = std::shared_ptr<FwupdDevice>(FWUPD_DEVICE(g_object_ref(g_ptr_array_index(devices, i))), [](FwupdDevice *d) {
            g_object_unref(d);
        });
        if (!fwupd_device_has_flag(device.get(), FWUPD_DEVICE_FLAG_SUPPORTED))
            continue;
        fwupd_client_get_releases_async(m_client.get(),
                                        fwupd_device_get_id(device.get()),
                                        m_cancellable.get(),
                                        fwupdCallback,
                                        new FwupdCallback([guard = QPointer(this), device, batch](GObject *source, GAsyncResult *result) {
                                            Q_UNUSED(batch);
                                            g_autoptr(GError) error = nullptr;
                                            g_autoptr(GPtrArray) releases = fwupd_client_get_releases_finish(FWUPD_CLIENT(source), result, &error);
                                            if (guard) {
                                                if (error && !g_error_matches(error, FWUPD_ERROR, FWUPD_ERROR_NOT_SUPPORTED)
                                                    && !g_error_matches(error, FWUPD_ERROR, FWUPD_ERROR_INVALID_FILE))
                                                    guard->handleError(error);
                                                if (!error
                                                    || (!g_error_matches(error, FWUPD_ERROR, FWUPD_ERROR_NOT_SUPPORTED)
                                                        && !g_error_matches(error, FWUPD_ERROR, FWUPD_ERROR_INVALID_FILE))) {
                                                    auto res = new FwupdResource(device.get(), guard);
                                                    for (uint i = 0; releases && i < releases->len; ++i) {
                                                        auto release = FWUPD_RELEASE(g_ptr_array_index(releases, i));
                                                        if (res->installedVersion() == QUtf8StringView(fwupd_release_get_version(release))) {
                                                            res->setReleaseDetails(release);
                                                            break;
                                                        }
                                                    }
                                                    guard->addResource(res);
                                                }
                                            }
                                        }));
    }
    g_ptr_array_unref(devices);
}

void FwupdBackend::setRemotes(GPtrArray *remotes)
{
    for (uint i = 0; remotes && i < remotes->len; i++) {
        FwupdRemote *remote = (FwupdRemote *)g_ptr_array_index(remotes, i);
        if (!fwupd_remote_has_flag(remote, FWUPD_REMOTE_FLAG_ENABLED))
            continue;

        if (fwupd_remote_get_kind(remote) == FWUPD_REMOTE_KIND_LOCAL || fwupd_remote_get_kind(remote) == FWUPD_REMOTE_KIND_DIRECTORY) {
            continue;
        }

#if FWUPD_CHECK_VERSION(2, 0, 0)
        fwupd_client_refresh_remote_async(m_client.get(),
                                          remote,
                                          FWUPD_CLIENT_DOWNLOAD_FLAG_NONE,
                                          m_cancellable.get(),
                                          fwupdCallback,
                                          new FwupdCallback([guard = QPointer(this)](GObject *source, GAsyncResult *result) {
                                              g_autoptr(GError) error = nullptr;
                                              const bool success = fwupd_client_refresh_remote_finish(FWUPD_CLIENT(source), result, &error);
                                              if (guard && !success)
                                                  guard->handleError(error);
                                          }));
#else
        fwupd_client_refresh_remote2_async(m_client.get(),
                                           remote,
                                           FWUPD_CLIENT_DOWNLOAD_FLAG_NONE,
                                           m_cancellable.get(),
                                           fwupdCallback,
                                           new FwupdCallback([guard = QPointer(this)](GObject *source, GAsyncResult *result) {
                                               g_autoptr(GError) error = nullptr;
                                               const bool success = fwupd_client_refresh_remote_finish(FWUPD_CLIENT(source), result, &error);
                                               if (guard && !success)
                                                   guard->handleError(error);
                                           }));
#endif
    }
}

void FwupdBackend::refreshDevices()
{
    if (m_fetching) {
        m_refreshPending = true;
        return;
    }

    m_fetching = true;
    Q_EMIT fetchingUpdatesProgressChanged();

    fwupd_client_get_devices_async(m_client.get(),
                                   m_cancellable.get(),
                                   fwupdCallback,
                                   new FwupdCallback([guard = QPointer(this)](GObject *source, GAsyncResult *result) {
                                       g_autoptr(GError) error = nullptr;
                                       auto devices = fwupd_client_get_devices_finish(FWUPD_CLIENT(source), result, &error);
                                       if (!guard) {
                                           if (devices)
                                               g_ptr_array_unref(devices);
                                           return;
                                       }
                                       if (error)
                                           guard->handleError(error);
                                       guard->setDevices(devices);
                                   }));
}

void FwupdBackend::checkForUpdates()
{
    if (m_fetching)
        return;

    refreshDevices();
    fwupd_client_get_remotes_async(m_client.get(),
                                   m_cancellable.get(),
                                   fwupdCallback,
                                   new FwupdCallback([guard = QPointer(this)](GObject *source, GAsyncResult *result) {
                                       g_autoptr(GError) error = nullptr;
                                       g_autoptr(GPtrArray) remotes = fwupd_client_get_remotes_finish(FWUPD_CLIENT(source), result, &error);
                                       if (!guard)
                                           return;
                                       if (error)
                                           guard->handleError(error);
                                       else
                                           guard->setRemotes(remotes);
                                   }));
}

int FwupdBackend::updatesCount() const
{
    return m_updater->updatesCount();
}

ResultsStream *FwupdBackend::search(const AbstractResourcesBackend::Filters &filter)
{
    if (!filter.resourceUrl.isEmpty()) {
        if (filter.resourceUrl.scheme() == QLatin1String("fwupd")) {
            return findResourceByPackageName(filter.resourceUrl);
        } else if (filter.resourceUrl.isLocalFile()) {
            return resourceForFile(filter.resourceUrl);
        }
        return new ResultsStream(QStringLiteral("FwupdStream-empty"), {});
    }

    auto stream = new ResultsStream(QStringLiteral("FwupdStream"));
    auto f = [this, stream, filter]() {
        QVector<StreamResult> ret;
        for (AbstractResource *r : std::as_const(m_resources)) {
            if (r->state() < filter.state)
                continue;

            if (filter.search.isEmpty() || r->name().contains(filter.search, Qt::CaseInsensitive)
                || r->comment().contains(filter.search, Qt::CaseInsensitive)) {
                ret += r;
            }
        }
        if (!ret.isEmpty())
            Q_EMIT stream->resourcesFound(ret);
        stream->finish();
    };
    if (m_fetching) {
        connect(this, &FwupdBackend::initialized, stream, f);
    } else {
        QTimer::singleShot(0, this, f);
    }
    return stream;
}

ResultsStream *FwupdBackend::findResourceByPackageName(const QUrl &search)
{
    auto res = search.scheme() == QLatin1String("fwupd") ? m_resources.value(search.host().replace(QLatin1Char('.'), QLatin1Char(' '))) : nullptr;
    if (!res) {
        return new ResultsStream(QStringLiteral("FwupdStream"), {});
    } else
        return new ResultsStream(QStringLiteral("FwupdStream"), {res});
}

AbstractBackendUpdater *FwupdBackend::backendUpdater() const
{
    return m_updater;
}

AbstractReviewsBackend *FwupdBackend::reviewsBackend() const
{
    return nullptr;
}

Transaction *FwupdBackend::installApplication(AbstractResource *app, const AddonList &addons)
{
    Q_ASSERT(addons.isEmpty());
    return installApplication(app);
}

Transaction *FwupdBackend::installApplication(AbstractResource *app)
{
    return new FwupdTransaction(qobject_cast<FwupdResource *>(app), this);
}

Transaction *FwupdBackend::removeApplication(AbstractResource * /*app*/)
{
    qWarning() << "should not have reached here, it's not possible to uninstall a firmware";
    return nullptr;
}

ResultsStream *FwupdBackend::resourceForFile(const QUrl &path)
{
    if (!path.isLocalFile() || !QMimeDatabase().mimeTypeForFile(path.toLocalFile()).inherits(QStringLiteral("application/vnd.ms-cab-compressed"))) {
        return new ResultsStream(QStringLiteral("FwupdStream-void"), {});
    }
    auto stream = new ResultsStream(QStringLiteral("FwupdStream-file"));
    fwupd_client_get_details_async(m_client.get(),
                                   path.toLocalFile().toUtf8().constData(),
                                   m_cancellable.get(),
                                   fwupdCallback,
                                   new FwupdCallback([guard = QPointer(this), streamGuard = QPointer(stream)](GObject *source, GAsyncResult *result) {
                                       g_autoptr(GError) error = nullptr;
                                       g_autoptr(GPtrArray) devices = fwupd_client_get_details_finish(FWUPD_CLIENT(source), result, &error);
                                       if (!streamGuard)
                                           return;
                                       if (guard && devices && devices->len > 0) {
                                           auto app = guard->createRelease(FWUPD_DEVICE(g_ptr_array_index(devices, 0)));
                                           app->setState(AbstractResource::None);
                                           guard->addResource(app);
                                           connect(app, &FwupdResource::stateChanged, guard, &FwupdBackend::updatesCountChanged);
                                           Q_EMIT streamGuard->resourcesFound({app});
                                       } else if (guard && error) {
                                           guard->handleError(error);
                                       }
                                       streamGuard->finish();
                                   }));
    return stream;
}

QString FwupdBackend::displayName() const
{
    return i18n("Firmware Updates");
}

bool FwupdBackend::hasApplications() const
{
    return false;
}

#include "FwupdBackend.moc"
#include "moc_FwupdBackend.cpp"
