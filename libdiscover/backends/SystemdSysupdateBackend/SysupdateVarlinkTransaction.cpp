// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "SysupdateVarlinkTransaction.h"

#include "SystemdSysupdateBackend.h"
#include "SystemdSysupdateResource.h"
#include "SysupdateVarlink.h"
#include "libdiscover_systemdsysupdate_debug.h"

#include <KLocalizedString>
#include <QJsonArray>
#include <QTimer>

#include <cerrno>

using namespace Qt::StringLiterals;

namespace Sysupdate
{
VarlinkTransaction::VarlinkTransaction(SystemdSysupdateResource *resource, const QJsonObject &target)
    : Transaction(resource, InstallRole)
{
    setCancellable(false);
    setStatus(DownloadingStatus);
    const auto socket = static_cast<SystemdSysupdateBackend *>(resource->backend())->varlinkSocket();
    auto call = new VarlinkCall(this);
    connect(call, &VarlinkCall::progress, this, [this](const QJsonObject &parameters) {
        const auto phase = parameters.value(u"phase"_s).toString();
        if (phase == u"installing" || phase == u"notifying") {
            setStatus(CommittingStatus);
        } else if (phase == u"acquiring") {
            const auto percent = parameters.value(u"overallProgress"_s).toInt(-1);
            if (percent > progress() && percent <= 100) {
                setProgress(percent);
            }
        }
    });
    connect(call, &VarlinkCall::finished, this, [this, call, target, socket] {
        const auto reply = call->reply();
        call->deleteLater();
        if (!reply.error.isEmpty() || !reply.parameters.value(u"installed"_s).isBool()) {
            const bool unknown = reply.error.isEmpty() || reply.error == u"socket" || reply.error == u"protocol";
            auto message = reply.message;
            if (unknown) {
                message = i18n("The system update result is unknown. Check for updates again.");
            } else if (reply.parameters.value(u"errno"_s).toInt() == EUCLEAN) {
                message = i18n("A previous system update was partially installed. Clean up the incomplete update before trying again.");
            }
            Q_EMIT passiveMessage(message);
            setStatus(DoneWithErrorStatus);
            deleteLater();
            return;
        }
        completeUpdate(target, reply.parameters, socket);
    });
    QTimer::singleShot(0, call, [call, socket, target] {
        call->start(socket, u"io.systemd.SysUpdate.Update"_s, {{u"target"_s, target}, {u"allowInteractiveAuthentication"_s, true}}, true);
    });
}

void VarlinkTransaction::cancel()
{
    // systemd continues the update even if the client disconnects.
}

void VarlinkTransaction::completeUpdate(const QJsonObject &target, const QJsonObject &result, const QString &socket)
{
    VarlinkCall::query(this, socket, u"io.systemd.SysUpdate.ListTargets"_s, {}, [this, target, result](const VarlinkReply &reply) {
        auto resource = static_cast<SystemdSysupdateResource *>(this->resource());
        for (const auto &entry : reply.parameters.value(u"targets"_s).toArray()) {
            const auto details = entry.toObject();
            const auto id = details.value(u"id"_s).toObject();
            if (id.value(u"class"_s) == target.value(u"class"_s) && id.value(u"name"_s).toString() == target.value(u"name"_s).toString()) {
                const auto version = details.value(u"currentVersion"_s).toString();
                if (!version.isEmpty()) {
                    resource->updateInstalledVersion(version);
                }
                break;
            }
        }
        if (!reply.error.isEmpty()) {
            qCWarning(LIBDISCOVER_BACKEND_SYSTEMDSYSUPDATE_LOG) << "Failed to read the installed sysupdate version:" << reply.message;
        }
        const bool hostUpdated = target.value(u"class"_s).toString() == u"host" && result.value(u"installed"_s).toBool();
        if (result.value(u"rebootNeeded"_s).toBool(hostUpdated)) {
            static_cast<SystemdSysupdateBackend *>(resource->backend())->requireReboot();
        }
        setProgress(100);
        setStatus(DoneStatus);
        deleteLater();
    });
}
}
