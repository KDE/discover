/*
 *   SPDX-FileCopyrightText: 2024 Lasath Fernando <devel@lasath.org>
 *
 *   SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "SystemdSysupdateBackend.h"
#include "SystemdSysupdateResource.h"
#include "SystemdSysupdateTransaction.h"
#include "SysupdateVarlink.h"
#include "libdiscover_systemdsysupdate_debug.h"

#include <AppStreamQt/metadata.h>
#include <KLocalizedString>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QNetworkReply>
#include <QTimer>
#include <QtPreprocessorSupport>
#include <appstream/AppStreamIntegration.h>
#include <resources/AbstractResource.h>
#include <resources/AbstractResourcesBackend.h>

DISCOVER_BACKEND_PLUGIN(SystemdSysupdateBackend)

#define SYSTEMDSYSUPDATE_LOG LIBDISCOVER_BACKEND_SYSTEMDSYSUPDATE_LOG

const auto path = QStringLiteral("/org/freedesktop/sysupdate1");

SystemdSysupdateBackend::SystemdSysupdateBackend(QObject *parent)
    : AbstractResourcesBackend(parent)
    , m_updater(new StandardBackendUpdater(this))
    , m_nam(new QNetworkAccessManager(this))
{
    const auto socket = qEnvironmentVariableIntValue("DISCOVER_TEST_SYSUPDATE") != 0 ? qEnvironmentVariable("DISCOVER_TEST_SYSUPDATE_VARLINK_SOCKET")
                                                                                     : QStringLiteral("/run/systemd/io.systemd.SysUpdate");
    if (!socket.isEmpty() && Sysupdate::VarlinkCall::supportsUpdates(socket)) {
        m_varlinkSocket = socket;
        m_valid = true;
        qCDebug(SYSTEMDSYSUPDATE_LOG) << "Using Varlink for sysupdate";
    } else {
        auto ping = org::freedesktop::DBus::Peer(SYSUPDATE1_SERVICE, path, OUR_BUS()).Ping();
        ping.waitForFinished();
        if (!ping.isError()) {
            qDBusRegisterMetaType<Sysupdate::Target>();
            qDBusRegisterMetaType<Sysupdate::TargetList>();
            m_manager = new org::freedesktop::sysupdate1::Manager(SYSUPDATE1_SERVICE, path, OUR_BUS(), this);
            connect(m_manager, &org::freedesktop::sysupdate1::Manager::JobRemoved, this, &SystemdSysupdateBackend::transactionRemoved);
            m_valid = true;
            qCDebug(SYSTEMDSYSUPDATE_LOG) << "Using D-Bus for sysupdate";
        }
    }
    connect(m_updater, &StandardBackendUpdater::updatesCountChanged, this, &SystemdSysupdateBackend::updatesCountChanged);
    if (m_valid) {
        QTimer::singleShot(0, this, &SystemdSysupdateBackend::checkForUpdates);
    }
}

int SystemdSysupdateBackend::updatesCount() const
{
    return m_updater->updatesCount();
}

bool SystemdSysupdateBackend::isValid() const
{
    return m_valid;
}

ResultsStream *SystemdSysupdateBackend::search(const AbstractResourcesBackend::Filters &filter)
{
    // We only support updates. All targeted searches are not applicable.
    if (!filter.resourceUrl.isEmpty()) {
        return new ResultsStream(QStringLiteral("systemd-sysupdate-empty"), {});
    }

    // Since we'll only ever have a handful of targets, we can just return all of them
    QVector<StreamResult> results;
    for (const auto &resource : std::as_const(m_resources)) {
        if (resource->state() < filter.state) {
            continue;
        }

        if (!filter.search.isEmpty() && !resource->name().contains(filter.search, Qt::CaseInsensitive)) {
            continue;
        }

        results << StreamResult(resource);
    }

    return new ResultsStream(QStringLiteral("systemd-sysupdate"), results);
}

AbstractBackendUpdater *SystemdSysupdateBackend::backendUpdater() const
{
    return m_updater;
}

AbstractReviewsBackend *SystemdSysupdateBackend::reviewsBackend() const
{
    return nullptr;
}

Transaction *SystemdSysupdateBackend::installApplication(AbstractResource *app)
{
    const auto resource = qobject_cast<SystemdSysupdateResource *>(app);
    if (!resource) {
        qCCritical(SYSTEMDSYSUPDATE_LOG) << "Failed to cast resource to SystemdSysupdateResource";
        return nullptr;
    }

    if (m_manager) {
        requireReboot();
    }
    return resource->update();
}

void SystemdSysupdateBackend::requireReboot()
{
    m_updater->setNeedsReboot(true);
}

Transaction *SystemdSysupdateBackend::installApplication(AbstractResource *app, const AddonList &addons)
{
    Q_UNUSED(addons);
    return installApplication(app);
}

Transaction *SystemdSysupdateBackend::removeApplication(AbstractResource *app)
{
    Q_UNUSED(app);
    return nullptr;
}

namespace
{
template<typename Reply, typename Callback>
void watchReply(QObject *context, const Reply &pending, Callback callback)
{
    auto watcher = new QDBusPendingCallWatcher(pending, context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, callback = std::move(callback)] {
        watcher->deleteLater();
        callback(Reply(*watcher));
    });
}
}

void SystemdSysupdateBackend::checkForUpdates()
{
    if (!m_valid || m_fetchOperationCount > 0) {
        return;
    }
    beginFetch();

    if (m_manager) {
        watchReply(this, m_manager->ListTargets(), [this](const auto &reply) {
            if (reply.isError()) {
                qCWarning(SYSTEMDSYSUPDATE_LOG) << "Failed to list targets:" << reply.error().message();
                endFetch();
                return;
            }
            clearResources();
            for (const auto &target : reply.value()) {
                m_pendingTargets.enqueue({target.name, target.objectPath.path(), {}});
            }
            checkNextTarget();
        });
        return;
    }

    Sysupdate::VarlinkCall::query(this, m_varlinkSocket, QStringLiteral("io.systemd.SysUpdate.ListTargets"), {}, [this](const auto &reply) {
        const auto targets = reply.parameters.value(QStringLiteral("targets"));
        if (!reply.error.isEmpty() || !targets.isArray()) {
            qCWarning(SYSTEMDSYSUPDATE_LOG) << "Failed to list Varlink targets:" << reply.message;
            endFetch();
            return;
        }
        clearResources();
        for (const auto &value : targets.toArray()) {
            const auto target = value.toObject();
            const auto id = target.value(QStringLiteral("id")).toObject();
            if (id.value(QStringLiteral("class")).toString().isEmpty() || target.value(QStringLiteral("currentVersion")).toString().isEmpty()
                || !target.value(QStringLiteral("enabled")).toBool(true)) {
                continue;
            }
            m_pendingTargets.enqueue({id.value(QStringLiteral("name")).toString(displayName()), {}, target});
        }
        checkNextTarget();
    });
}

void SystemdSysupdateBackend::clearResources()
{
    for (const auto &resource : std::as_const(m_resources)) {
        Q_EMIT resourceRemoved(resource);
    }
    m_resources.clear();
}

void SystemdSysupdateBackend::checkNextTarget()
{
    if (m_pendingTargets.isEmpty()) {
        endFetch();
        return;
    }

    const auto pending = m_pendingTargets.dequeue();
    if (m_manager) {
        checkDBusTarget(pending);
    } else {
        checkVarlinkTarget(pending);
    }
}

void SystemdSysupdateBackend::checkVarlinkTarget(const PendingTarget &pending)
{
    const auto id = pending.varlink.value(QStringLiteral("id")).toObject();
    Sysupdate::VarlinkCall::query(this,
                                  m_varlinkSocket,
                                  QStringLiteral("io.systemd.SysUpdate.CheckNew"),
                                  {{QStringLiteral("target"), id}},
                                  [this, pending, id](const auto &reply) {
                                      if (!reply.error.isEmpty() && reply.error != QLatin1StringView("io.systemd.SysUpdate.NoUpdateNeeded")) {
                                          qCWarning(SYSTEMDSYSUPDATE_LOG) << "Failed to check Varlink target" << id << reply.message;
                                      }
                                      const auto available = reply.parameters.value(QStringLiteral("available")).toString();
                                      if (!reply.error.isEmpty() || available.isEmpty()) {
                                          checkNextTarget();
                                          return;
                                      }
                                      QStringList urls;
                                      for (const auto &url : pending.varlink.value(QStringLiteral("appStream")).toArray()) {
                                          if (url.isString()) {
                                              urls.append(url.toString());
                                          }
                                      }
                                      const auto installed = pending.varlink.value(QStringLiteral("currentVersion")).toString();
                                      addTarget(pending.name, urls, {installed, available, false}, nullptr, id);
                                  });
}

void SystemdSysupdateBackend::checkDBusTarget(const PendingTarget &pending)
{
    auto target = new org::freedesktop::sysupdate1::Target(SYSUPDATE1_SERVICE, pending.dbusPath, OUR_BUS(), this);
    target->setInteractiveAuthorizationAllowed(true);
    watchReply(this, target->GetAppStream(), [this, target, name = pending.name](const auto &appStream) {
        if (appStream.isError()) {
            Q_EMIT passiveMessage(
                xi18nc("@info:status", "Failed to get appstream data for “%1”.<nl/><nl/>Error message: %2", name, appStream.error().message()));
            target->deleteLater();
            checkNextTarget();
            return;
        }
        watchReply(this, target->GetVersion(), [this, target, name, urls = appStream.value()](const auto &version) {
            const auto installed = version.value();
            if (installed.isEmpty()) {
                qCWarning(SYSTEMDSYSUPDATE_LOG) << "Failed to get installed version for target:" << name;
                target->deleteLater();
                checkNextTarget();
                return;
            }
            watchReply(this, target->CheckNew(), [this, target, name, urls, installed](const auto &check) {
                const auto available = check.value();
                if (available.isEmpty()) {
                    target->deleteLater();
                    checkNextTarget();
                    return;
                }
                watchReply(this, target->Describe(available, 0), [this, target, name, urls, installed, available](const auto &describe) {
                    const auto description = describe.value();
                    bool partial = false;
                    if (!description.isEmpty()) {
                        QJsonParseError error;
                        const auto json = QJsonDocument::fromJson(description.toUtf8(), &error).object();
                        if (error.error != QJsonParseError::NoError) {
                            qCWarning(SYSTEMDSYSUPDATE_LOG) << "Failed to parse Describe string to json" << error.errorString();
                        }
                        partial = json.value(QStringLiteral("partial")).toBool();
                    }
                    addTarget(name, urls, {installed, available, partial}, target, {});
                });
            });
        });
    });
}

struct SystemdSysupdateBackend::MetadataFetch {
    QString name;
    QStringList urls;
    Sysupdate::TargetInfo info;
    org::freedesktop::sysupdate1::Target *dbusTarget = nullptr;
    QJsonObject varlinkTarget;
    AppStream::Metadata metadata;
    qsizetype nextUrl = 0;
};

void SystemdSysupdateBackend::addTarget(QString name,
                                        QStringList urls,
                                        Sysupdate::TargetInfo info,
                                        org::freedesktop::sysupdate1::Target *dbusTarget,
                                        QJsonObject varlinkTarget)
{
    if (urls.isEmpty()) {
        Q_EMIT passiveMessage(i18nc("@info:status", "No appstream URLs found for target “%1”", name));
        if (dbusTarget) {
            dbusTarget->deleteLater();
        }
        checkNextTarget();
        return;
    }

    fetchMetadata(std::make_shared<MetadataFetch>(MetadataFetch{std::move(name), std::move(urls), std::move(info), dbusTarget, std::move(varlinkTarget), {}}));
}

void SystemdSysupdateBackend::fetchMetadata(const std::shared_ptr<MetadataFetch> &fetch)
{
    if (fetch->nextUrl == fetch->urls.size()) {
        const auto components = fetch->metadata.components();
        if (components.isEmpty()) {
            Q_EMIT passiveMessage(i18nc("@info:status", "No components found in appstream metadata for target “%1”", fetch->name));
            if (fetch->dbusTarget) {
                fetch->dbusTarget->deleteLater();
            }
        } else {
            if (components.size() > 1) {
                qCWarning(SYSTEMDSYSUPDATE_LOG) << "Multiple components found in appstream metadata for target:" << fetch->name << ". Using the first one.";
            }
            m_resources << new SystemdSysupdateResource(this, fetch->metadata.component(), fetch->info, fetch->dbusTarget, fetch->varlinkTarget);
        }
        checkNextTarget();
        return;
    }

    auto reply = m_nam->get(QNetworkRequest(QUrl(fetch->urls.at(fetch->nextUrl++))));
    connect(reply, &QNetworkReply::finished, this, [this, reply, fetch] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            qCWarning(SYSTEMDSYSUPDATE_LOG) << "Failed to fetch appstream:" << reply->errorString();
            Q_EMIT passiveMessage(xi18nc("@info:status",
                                         "Failed to fetch the updates from <a href='%1'>%1</a>.<nl/><nl/>Error message: %2",
                                         reply->url().toDisplayString(),
                                         reply->errorString()));
        } else {
            const auto data = QString::fromUtf8(reply->readAll()).trimmed();
            const auto format = data.startsWith(QLatin1Char('<')) ? AppStream::Metadata::FormatKindXml : AppStream::Metadata::FormatKindYaml;
            const auto error = fetch->metadata.parse(data, format);
            if (error != AppStream::Metadata::MetadataErrorNoError) {
                qCWarning(SYSTEMDSYSUPDATE_LOG) << "Failed to parse appstream metadata for target:" << fetch->name << fetch->metadata.lastError();
                Q_EMIT passiveMessage(xi18nc("@info:status", "Failed to parse update metadata.<nl/><nl/>Error message: %1", fetch->metadata.lastError()));
            }
        }
        fetchMetadata(fetch);
    });
}

QString SystemdSysupdateBackend::displayName() const
{
    return AppStreamIntegration::global()->osRelease()->prettyName();
}

void SystemdSysupdateBackend::beginFetch()
{
    m_fetchOperationCount++;
    if (m_fetchOperationCount == 1) {
        Q_EMIT fetchingUpdatesProgressChanged();
    }
}
void SystemdSysupdateBackend::endFetch()
{
    m_fetchOperationCount--;
    if (m_fetchOperationCount == 0) {
        Q_EMIT fetchingUpdatesProgressChanged();
        Q_EMIT contentsChanged();
    }
}

QDBusConnection SystemdSysupdateBackend::OUR_BUS()
{
    static const QDBusConnection connection =
        qEnvironmentVariableIntValue("DISCOVER_TEST_SYSUPDATE") != 0 ? QDBusConnection::sessionBus() : QDBusConnection::systemBus();
    return connection;
}

#include "SystemdSysupdateBackend.moc"

#include "moc_SystemdSysupdateBackend.cpp"
