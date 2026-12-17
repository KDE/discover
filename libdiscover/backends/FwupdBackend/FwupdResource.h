/*
 *   SPDX-FileCopyrightText: 2013 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
 *   SPDX-FileCopyrightText: 2018 Abhijeet Sharma <sharma.abhijeet2096@gmail.com>
 *
 *   SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#pragma once

#include "FwupdBackend.h"

#include <KLocalizedString>
#include <resources/AbstractResource.h>

class FwupdResource : public AbstractResource
{
    Q_OBJECT
public:
    explicit FwupdResource(FwupdDevice *device, AbstractResourcesBackend *parent);

    QList<PackageState> addonsInformation() override
    {
        return {};
    }
    QString section() override;
    QString origin() const override;
    QString longDescription() override;
    QString availableVersion() const override;
    QString installedVersion() const override;
    QJsonArray licenses() override;
    quint64 size() override;
    QUrl homepage() override;
    QUrl helpURL() override;
    QUrl bugURL() override;
    QUrl donationURL() override;
    bool hasCategory(const QString &category) const override;
    AbstractResource::State state() override;
    QVariant icon() const override;
    QString comment() override;
    QString name() const override;
    QString packageName() const override;
    QString vendor() const;
    AbstractResource::Type type() const override
    {
        return System;
    }
    bool canExecute() const override
    {
        return false;
    }
    void invokeApplication() const override;
    void fetchChangelog() override;
    QUrl url() const override;
    QString executeLabel() const override;
    QDate releaseDate() const override
    {
        return m_details.releaseDate;
    }
    QString sourceIcon() const override
    {
        return {};
    }
    QString author() const override
    {
        return {};
    }

    void setIsDeviceLocked(bool locked)
    {
        m_details.isDeviceLocked = locked;
    }
    void setDescription(const QString &description);
    void setState(AbstractResource::State state);
    void setDeviceDetails(FwupdDevice *device);
    void setReleaseDetails(FwupdRelease *release);

    QString deviceId() const
    {
        return m_deviceID;
    }

    QUrl updateURI() const
    {
        return QUrl(m_details.updateURI);
    }

    bool isDeviceLocked() const
    {
        return m_details.isDeviceLocked;
    }

    bool needsReboot() const
    {
        return m_details.needsReboot;
    }

    QString cacheFile() const;
    bool isRemovable() const override
    {
        return false;
    }

private:
    struct Details {
        QString displayName;
        QString summary;
        QString description;
        QString installedVersion;
        QString availableVersion;
        QString vendor;
        QStringList categories;
        QString license;
        QString origin;
        QString iconName;
        QDate releaseDate;
        QUrl homepage;
        quint64 size = 0;
        QString updateURI;
        bool isDeviceLocked = false; // True if device is locked!
        bool needsReboot = false; // True if device needs Reboot
    };
    void notifyChanges(const Details &previous);

    const QString m_name;
    const QString m_deviceID;
    Details m_details;
    AbstractResource::State m_state = None;
    bool m_initialized = false;
};
