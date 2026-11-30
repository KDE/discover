/*
 *   SPDX-FileCopyrightText: 2014 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
 *   SPDX-FileCopyrightText: 2018 Abhijeet Sharma <sharma.abhijeet2096@gmail.com>
 *
 *   SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "FwupdSourcesBackend.h"

#include <KLocalizedString>
#include <QPointer>
#include <functional>
#include <memory>

using FwupdSourcesCallback = std::function<void(GObject *, GAsyncResult *)>;
static void sourcesCallback(GObject *source, GAsyncResult *result, gpointer data)
{
    std::unique_ptr<FwupdSourcesCallback> callback(static_cast<FwupdSourcesCallback *>(data));
    (*callback)(source, result);
}

class FwupdSourcesModel : public QStandardItemModel
{
    Q_OBJECT
public:
    FwupdSourcesModel(FwupdSourcesBackend *backend)
        : QStandardItemModel(backend)
        , m_backend(backend)
    {
    }

    bool setData(const QModelIndex &index, const QVariant &value, int role) override
    {
        if (role != Qt::CheckStateRole || !index.isValid())
            return QStandardItemModel::setData(index, value, role);
        if (value.toInt() == index.data(Qt::CheckStateRole).toInt())
            return true;
        auto item = itemFromIndex(index);
        m_backend->m_currentItem = item;
        if (value.toInt() == Qt::Checked && index.data(FwupdSourcesBackend::ApprovalRole).toBool()) {
            Q_EMIT m_backend->proceedRequest(i18n("Review EULA"),
                                             i18n("The remote %1 require that you accept their license:\n %2",
                                                  index.data(Qt::ToolTipRole).toString(),
                                                  index.data(FwupdSourcesBackend::AgreementRole).toString()));
        } else if (value.toInt() == Qt::Checked) {
            m_backend->proceed();
        } else {
            m_backend->setEnabled(item, false);
            m_backend->m_currentItem = nullptr;
        }
        return true;
    }

private:
    FwupdSourcesBackend *const m_backend;
};

FwupdSourcesBackend::FwupdSourcesBackend(AbstractResourcesBackend *parent)
    : AbstractSourcesBackend(parent)
    , backend(qobject_cast<FwupdBackend *>(parent))
    , m_sources(new FwupdSourcesModel(this))
{
    populateSources();
}

void FwupdSourcesBackend::populateSources()
{
    fwupd_client_get_remotes_async(backend->m_client.get(),
                                   nullptr,
                                   sourcesCallback,
                                   new FwupdSourcesCallback([guard = QPointer(this)](GObject *source, GAsyncResult *result) {
                                       g_autoptr(GError) error = nullptr;
                                       g_autoptr(GPtrArray) remotes = fwupd_client_get_remotes_finish(FWUPD_CLIENT(source), result, &error);
                                       if (!guard)
                                           return;
                                       if (!remotes) {
                                           qWarning() << "could not list fwupd remotes" << (error ? error->message : "unknown error");
                                           return;
                                       }
                                       for (uint i = 0; i < remotes->len; ++i) {
                                           auto remote = FWUPD_REMOTE(g_ptr_array_index(remotes, i));
                                           if (fwupd_remote_get_kind(remote) == FWUPD_REMOTE_KIND_LOCAL)
                                               continue;
                                           const QString id = QString::fromUtf8(fwupd_remote_get_id(remote));
                                           if (id.isEmpty())
                                               continue;
                                           auto item = new QStandardItem(id);
                                           item->setData(id, AbstractSourcesBackend::IdRole);
                                           item->setData(QString::fromUtf8(fwupd_remote_get_title(remote)), Qt::ToolTipRole);
                                           item->setData(fwupd_remote_has_flag(remote, FWUPD_REMOTE_FLAG_APPROVAL_REQUIRED), ApprovalRole);
                                           item->setData(QString::fromUtf8(fwupd_remote_get_agreement(remote)), AgreementRole);
                                           item->setCheckable(true);
                                           item->setCheckState(fwupd_remote_has_flag(remote, FWUPD_REMOTE_FLAG_ENABLED) ? Qt::Checked : Qt::Unchecked);
                                           guard->m_sources->appendRow(item);
                                       }
                                   }));
}

void FwupdSourcesBackend::setEnabled(QStandardItem *item, bool enabled)
{
    const QString id = item->data(AbstractSourcesBackend::IdRole).toString();
    item->setEnabled(false);
    fwupd_client_modify_remote_async(backend->m_client.get(),
                                     id.toUtf8().constData(),
                                     "Enabled",
                                     enabled ? "true" : "false",
                                     nullptr,
                                     sourcesCallback,
                                     new FwupdSourcesCallback([guard = QPointer(this), item, id, enabled](GObject *source, GAsyncResult *result) {
                                         g_autoptr(GError) error = nullptr;
                                         const bool success = fwupd_client_modify_remote_finish(FWUPD_CLIENT(source), result, &error);
                                         if (!guard)
                                             return;
                                         item->setEnabled(true);
                                         if (success) {
                                             item->setData(enabled ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
                                         } else {
                                             Q_EMIT guard->passiveMessage(
                                                 i18n("Could not change remote %1: %2", id, QString::fromUtf8(error ? error->message : "")));
                                         }
                                     }));
}

QAbstractItemModel *FwupdSourcesBackend::sources()
{
    return m_sources;
}
bool FwupdSourcesBackend::addSource(const QString &id)
{
    Q_UNUSED(id);
    return false;
}
bool FwupdSourcesBackend::removeSource(const QString &id)
{
    Q_UNUSED(id);
    return false;
}
QVariantList FwupdSourcesBackend::actions() const
{
    return {};
}
void FwupdSourcesBackend::cancel()
{
    m_currentItem = nullptr;
}
void FwupdSourcesBackend::proceed()
{
    if (m_currentItem)
        setEnabled(m_currentItem, true);
    m_currentItem = nullptr;
}

#include "FwupdSourcesBackend.moc"
#include "moc_FwupdSourcesBackend.cpp"
