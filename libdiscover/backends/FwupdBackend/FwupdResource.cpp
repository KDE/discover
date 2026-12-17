/*
 *   SPDX-FileCopyrightText: 2013 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
 *   SPDX-FileCopyrightText: 2018 Abhijeet Sharma <sharma.abhijeet2096@gmail.com>
 *
 *   SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "FwupdResource.h"

#include <KLocalizedString>
#include <QDesktopServices>
#include <QStringList>
#include <QTimer>
#include <Transaction/AddonList.h>

FwupdResource::FwupdResource(FwupdDevice *device, AbstractResourcesBackend *parent)
    : AbstractResource(parent)
    , m_name(QString::fromUtf8(fwupd_device_get_name(device)))
    , m_deviceID(QString::fromUtf8(fwupd_device_get_id(device)))
{
    Q_ASSERT(!m_name.isEmpty());
    setObjectName(m_name);
    setDeviceDetails(device);
    m_initialized = true;
}

QString FwupdResource::availableVersion() const
{
    return m_details.availableVersion;
}

bool FwupdResource::hasCategory(const QString &category) const
{
    return m_details.categories.contains(category);
}

QString FwupdResource::comment()
{
    return m_details.summary;
}

quint64 FwupdResource::size()
{
    return m_details.size;
}

QUrl FwupdResource::homepage()
{
    return m_details.homepage;
}

QUrl FwupdResource::helpURL()
{
    return {};
}

QUrl FwupdResource::bugURL()
{
    return {};
}

QUrl FwupdResource::donationURL()
{
    return {};
}

QVariant FwupdResource::icon() const
{
    return m_details.iconName;
}

QString FwupdResource::installedVersion() const
{
    return m_details.installedVersion;
}

QJsonArray FwupdResource::licenses()
{
    return {QJsonObject{{QStringLiteral("name"), m_details.license}}};
}

QString FwupdResource::longDescription()
{
    return m_details.description;
}

QString FwupdResource::name() const
{
    return m_details.displayName.isEmpty() ? m_name : m_details.displayName;
}

QString FwupdResource::vendor() const
{
    return m_details.vendor;
}

QString FwupdResource::origin() const
{
    return m_details.origin;
}

QString FwupdResource::packageName() const
{
    return m_name;
}

QString FwupdResource::section()
{
    return i18n("Firmware Updates");
}

AbstractResource::State FwupdResource::state()
{
    return m_state;
}

void FwupdResource::fetchChangelog()
{
    Q_EMIT changelogFetched(longDescription());
}

void FwupdResource::setState(AbstractResource::State state)
{
    if (m_state != state) {
        m_state = state;
        Q_EMIT stateChanged();
    }
}

void FwupdResource::notifyChanges(const Details &previous)
{
    if (!m_initialized)
        return;

    QVector<QByteArray> properties;
    if ((previous.displayName.isEmpty() ? m_name : previous.displayName) != name())
        properties.append("name");
    if (previous.summary != m_details.summary)
        properties.append("comment");
    if (previous.description != m_details.description) {
        properties.append("longDescription");
        Q_EMIT longDescriptionChanged();
    }
    if (previous.installedVersion != m_details.installedVersion || previous.availableVersion != m_details.availableVersion
        || previous.releaseDate != m_details.releaseDate) {
        if (previous.installedVersion != m_details.installedVersion)
            properties.append("installedVersion");
        if (previous.availableVersion != m_details.availableVersion)
            properties.append("availableVersion");
        if (previous.releaseDate != m_details.releaseDate)
            properties.append("releaseDate");
        Q_EMIT versionsChanged();
    }
    if (previous.license != m_details.license) {
        properties.append("licenses");
        Q_EMIT licensesChanged();
    }
    if (previous.origin != m_details.origin)
        properties.append("origin");
    if (previous.iconName != m_details.iconName) {
        properties.append("icon");
        Q_EMIT iconChanged();
    }
    if (previous.homepage != m_details.homepage)
        properties.append({"homepage", "url"});
    if (previous.size != m_details.size) {
        properties.append({"size", "sizeDescription"});
        Q_EMIT sizeChanged();
    }
    if (!properties.isEmpty())
        Q_EMIT backend()->resourcesChanged(this, properties);
}

void FwupdResource::setDescription(const QString &description)
{
    if (m_details.description == description)
        return;
    m_details.description = description;
    Q_EMIT longDescriptionChanged();
    Q_EMIT backend()->resourcesChanged(this, {"longDescription"});
}

void FwupdResource::invokeApplication() const
{
    qWarning() << "Not Launchable";
}

QUrl FwupdResource::url() const
{
    return m_details.homepage;
}

QString FwupdResource::executeLabel() const
{
    return QStringLiteral("Not Invocable");
}

void FwupdResource::setReleaseDetails(FwupdRelease *release)
{
    const auto previous = m_details;
    m_details.origin = QString::fromUtf8(fwupd_release_get_remote_id(release));
    m_details.summary = QString::fromUtf8(fwupd_release_get_summary(release));
    m_details.vendor = QString::fromUtf8(fwupd_release_get_vendor(release));
    m_details.size = fwupd_release_get_size(release);
    m_details.availableVersion = QString::fromUtf8(fwupd_release_get_version(release));
    m_details.description = QString::fromUtf8(fwupd_release_get_description(release));
    m_details.homepage = QUrl(QString::fromUtf8(fwupd_release_get_homepage(release)));
    m_details.license = QString::fromUtf8(fwupd_release_get_license(release));
    GPtrArray *locations = fwupd_release_get_locations(release);
    m_details.updateURI = locations->len == 0 ? QString() : QString::fromUtf8(static_cast<const char *>(g_ptr_array_index(locations, 0)));
    notifyChanges(previous);
}

void FwupdResource::setDeviceDetails(FwupdDevice *dev)
{
    const auto previous = m_details;
    Q_ASSERT(m_deviceID == QString::fromUtf8(fwupd_device_get_id(dev)));
    m_details.description.clear();
    m_details.installedVersion = QString::fromUtf8(fwupd_device_get_version(dev));
    m_details.categories.clear();
    m_details.license.clear();
    m_details.displayName.clear();
    m_details.homepage = {};
    m_details.size = 0;
    m_details.updateURI.clear();
    m_details.origin.clear();
    m_details.isDeviceLocked = false;
    m_details.needsReboot = fwupd_device_has_flag(dev, FWUPD_DEVICE_FLAG_NEEDS_REBOOT);

    if (fwupd_device_get_name(dev)) {
        QString vendorDesc = QString::fromUtf8(fwupd_device_get_name(dev));
        const QString vendorName = QString::fromUtf8(fwupd_device_get_vendor(dev));

        if (!vendorDesc.startsWith(vendorName))
            vendorDesc = vendorName + QLatin1Char(' ') + vendorDesc;
        m_details.displayName = vendorDesc;
    }
    m_details.summary = QString::fromUtf8(fwupd_device_get_summary(dev));
    m_details.vendor = QString::fromUtf8(fwupd_device_get_vendor(dev));
    m_details.releaseDate = QDateTime::fromSecsSinceEpoch(fwupd_device_get_created(dev)).date();
    m_details.availableVersion = m_details.installedVersion;

    if (fwupd_device_get_icons(dev)->len >= 1)
        m_details.iconName = QString::fromUtf8((const gchar *)g_ptr_array_index(fwupd_device_get_icons(dev), 0)); // Check whether given icon exists or not!
    else
        m_details.iconName = QStringLiteral("device-notifier");
    notifyChanges(previous);
    setState(None);
}

QString FwupdResource::cacheFile() const
{
    const auto filename_cache = FwupdBackend::cacheFile(QStringLiteral("fwupd"), QFileInfo(QUrl(m_details.updateURI).path()).fileName());
    Q_ASSERT(!filename_cache.isEmpty());
    return filename_cache;
}

#include "moc_FwupdResource.cpp"
