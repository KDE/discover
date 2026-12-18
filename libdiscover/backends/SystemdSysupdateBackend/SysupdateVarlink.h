// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#pragma once

#include <QJsonObject>
#include <QLocalSocket>
#include <functional>

namespace Sysupdate
{
struct VarlinkReply {
    QJsonObject parameters;
    QString error;
    QString message;
};

class VarlinkCall : public QObject
{
    Q_OBJECT

public:
    explicit VarlinkCall(QObject *parent = nullptr);
    void start(const QString &socket, const QString &method, const QJsonObject &parameters, bool more = false);
    VarlinkReply reply() const
    {
        return m_reply;
    }
    static bool supportsUpdates(const QString &socket);
    static void
    query(QObject *context, const QString &socket, const QString &method, const QJsonObject &parameters, std::function<void(VarlinkReply)> callback);

Q_SIGNALS:
    void progress(const QJsonObject &parameters);
    void finished();

private:
    void readReplies();
    void complete(VarlinkReply reply);

    QLocalSocket m_socket;
    QByteArray m_request;
    QByteArray m_buffer;
    VarlinkReply m_reply;
    bool m_finished = false;
    bool m_more = false;
};
}
