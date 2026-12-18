// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "SysupdateVarlink.h"

#include <KLocalizedString>
#include <KSafeStringError>
#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace Sysupdate
{
VarlinkCall::VarlinkCall(QObject *parent)
    : QObject(parent)
{
    connect(&m_socket, &QLocalSocket::connected, this, [this] {
        if (m_socket.write(m_request) != m_request.size()) {
            complete({{}, u"socket"_s, m_socket.errorString()});
        }
    });
    connect(&m_socket, &QLocalSocket::readyRead, this, &VarlinkCall::readReplies);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
        readReplies();
        complete({{}, u"socket"_s, m_socket.errorString()});
    });
    connect(&m_socket, &QLocalSocket::disconnected, this, [this] {
        readReplies();
        complete({{}, u"socket"_s, i18n("The system update service closed the connection.")});
    });
}

void VarlinkCall::start(const QString &socket, const QString &method, const QJsonObject &parameters, bool more)
{
    QJsonObject request{{u"method"_s, method}, {u"parameters"_s, parameters}};
    if (more) {
        request.insert(u"more"_s, true);
    }
    m_more = more;
    m_request = QJsonDocument(request).toJson(QJsonDocument::Compact);
    m_request.append('\0');
    m_socket.connectToServer(socket);
}

void VarlinkCall::readReplies()
{
    constexpr qsizetype maxFrameSize = 16 * 1024 * 1024;
    if (m_finished || !m_socket.isOpen()) {
        return;
    }
    m_buffer.append(m_socket.readAll());
    while (!m_finished) {
        const auto end = m_buffer.indexOf('\0');
        if (end < 0 && m_buffer.size() <= maxFrameSize) {
            return;
        }
        const auto frame = end >= 0 && end <= maxFrameSize ? QJsonDocument::fromJson(m_buffer.first(end)) : QJsonDocument{};
        const auto message = frame.object();
        const auto error = message.value(u"error"_s);
        const auto parameters = message.value(u"parameters"_s);
        const auto continues = message.value(u"continues"_s);
        if (!frame.isObject() || (!error.isUndefined() && !error.isString()) || (!parameters.isUndefined() && !parameters.isObject())
            || (!continues.isUndefined() && !continues.isBool()) || (continues.toBool() && (!m_more || !error.isUndefined()))) {
            complete({{}, u"protocol"_s, i18n("The system update service sent an invalid reply.")});
            return;
        }
        m_buffer.remove(0, end + 1);
        if (error.isString()) {
            const auto details = parameters.toObject();
            const auto errorNumber = details.value(u"errno"_s).toInt();
            const auto errorMessage = errorNumber > 0 ? KSafeStringError::strerrorQString(errorNumber) : error.toString();
            complete({details, error.toString(), errorMessage});
        } else if (continues.toBool()) {
            Q_EMIT progress(parameters.toObject());
        } else {
            complete({parameters.toObject(), {}, {}});
        }
    }
}

void VarlinkCall::complete(VarlinkReply reply)
{
    if (m_finished) {
        return;
    }
    m_finished = true;
    m_reply = std::move(reply);
    m_socket.abort();
    Q_EMIT finished();
}

bool VarlinkCall::supportsUpdates(const QString &socket)
{
    using namespace std::chrono_literals;
    VarlinkCall call;
    QDeadlineTimer deadline(1s);
    call.start(socket, u"org.varlink.service.GetInterfaceDescription"_s, {{u"interface"_s, u"io.systemd.SysUpdate"_s}});
    if (!call.m_finished && call.m_socket.state() == QLocalSocket::ConnectingState) {
        call.m_socket.waitForConnected(deadline.remainingTime());
    }
    while (!call.m_finished && !deadline.hasExpired() && call.m_socket.state() == QLocalSocket::ConnectedState) {
        if (call.m_socket.bytesToWrite() && !call.m_socket.waitForBytesWritten(deadline.remainingTime())) {
            break;
        }
        call.m_socket.waitForReadyRead(deadline.remainingTime());
    }
    const auto description = call.m_reply.parameters.value(u"description"_s).toString();
    static const QRegularExpression list(u"(?m)^\\s*method\\s+ListTargets\\s*\\("_s);
    static const QRegularExpression check(u"(?m)^\\s*method\\s+CheckNew\\s*\\("_s);
    static const QRegularExpression update(u"(?m)^\\s*method\\s+Update\\s*\\("_s);
    return list.match(description).hasMatch() && check.match(description).hasMatch() && update.match(description).hasMatch();
}

void VarlinkCall::query(QObject *context,
                        const QString &socket,
                        const QString &method,
                        const QJsonObject &parameters,
                        std::function<void(VarlinkReply)> callback)
{
    using namespace std::chrono_literals;
    auto call = new VarlinkCall(context);
    connect(call, &VarlinkCall::finished, context, [call, callback = std::move(callback)] {
        call->deleteLater();
        callback(call->reply());
    });
    QTimer::singleShot(0ms, call, [call, socket, method, parameters] {
        call->start(socket, method, parameters);
    });
    QTimer::singleShot(120s, call, [call] {
        call->complete({{}, u"timeout"_s, i18n("The system update service did not reply in time.")});
    });
}
}

#include "moc_SysupdateVarlink.cpp"
