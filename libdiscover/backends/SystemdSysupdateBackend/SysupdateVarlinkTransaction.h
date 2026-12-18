// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#pragma once

#include <QJsonObject>
#include <Transaction/Transaction.h>

class SystemdSysupdateResource;

namespace Sysupdate
{
class VarlinkTransaction : public Transaction
{
public:
    VarlinkTransaction(SystemdSysupdateResource *resource, const QJsonObject &target);
    void cancel() override;

private:
    void completeUpdate(const QJsonObject &target, const QJsonObject &result, const QString &socket);
};
}
