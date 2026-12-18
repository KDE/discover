// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "../SysupdateVarlink.h"

#include <QLocalServer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class VarlinkTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void streamedReply();
    void failedReply_data();
    void failedReply();
};

void VarlinkTest::streamedReply()
{
    QTemporaryDir directory;
    QLocalServer server;
    const auto path = directory.filePath(u"sysupdate"_s);
    QVERIFY(server.listen(path));

    Sysupdate::VarlinkCall call;
    QSignalSpy progress(&call, &Sysupdate::VarlinkCall::progress);
    QSignalSpy finished(&call, &Sysupdate::VarlinkCall::finished);
    call.start(path, u"io.systemd.SysUpdate.Update"_s, {{u"target"_s, QJsonObject{{u"class"_s, u"host"_s}}}}, true);
    QTRY_VERIFY(server.hasPendingConnections());
    const auto peer = server.nextPendingConnection();
    QTRY_VERIFY(peer->bytesAvailable() > 0);
    const auto request = peer->readAll();
    QVERIFY(request.contains("\"more\":true"));
    QVERIFY(request.contains("\"target\":{\"class\":\"host\"}"));
    QVERIFY(request.endsWith('\0'));

    peer->write(R"({"continues":true,"parameters":{"overallProgress":)");
    peer->flush();
    QTest::qWait(10);
    QCOMPARE(progress.size(), 0);
    QByteArray frames = R"(42}})";
    frames.append('\0');
    frames.append(R"({"parameters":{"installed":true,"rebootNeeded":true}})");
    frames.append('\0');
    peer->write(frames);
    peer->flush();
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(progress.size(), 1);
    QCOMPARE(progress.first().first().toJsonObject().value(u"overallProgress"_s).toInt(), 42);
    QVERIFY(call.reply().error.isEmpty());
    QVERIFY(call.reply().parameters.value(u"rebootNeeded"_s).toBool());
}

void VarlinkTest::failedReply_data()
{
    QTest::addColumn<QByteArray>("frame");
    QTest::addColumn<QString>("error");
    QTest::newRow("unsupported") << QByteArray(R"({"error":"org.varlink.service.MethodNotFound"})") << u"org.varlink.service.MethodNotFound"_s;
    QTest::newRow("no-update") << QByteArray(R"({"error":"io.systemd.SysUpdate.NoUpdateNeeded"})") << u"io.systemd.SysUpdate.NoUpdateNeeded"_s;
    QTest::newRow("permission-denied") << QByteArray(R"({"error":"io.systemd.System","parameters":{"errno":13}})") << u"io.systemd.System"_s;
    QTest::newRow("invalid-json") << QByteArray("{") << u"protocol"_s;
    QTest::newRow("unexpected-stream") << QByteArray(R"({"continues":true,"parameters":{}})") << u"protocol"_s;
    QTest::newRow("disconnected") << QByteArray() << u"socket"_s;
}

void VarlinkTest::failedReply()
{
    QFETCH(QByteArray, frame);
    QFETCH(QString, error);

    QTemporaryDir directory;
    QLocalServer server;
    const auto path = directory.filePath(u"sysupdate"_s);
    QVERIFY(server.listen(path));
    Sysupdate::VarlinkCall call;
    QSignalSpy finished(&call, &Sysupdate::VarlinkCall::finished);
    call.start(path, u"io.systemd.SysUpdate.CheckNew"_s, {});
    QTRY_VERIFY(server.hasPendingConnections());
    const auto peer = server.nextPendingConnection();
    if (frame.isEmpty()) {
        peer->disconnectFromServer();
    } else {
        frame.append('\0');
        peer->write(frame);
        peer->flush();
    }
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(call.reply().error, error);
    QVERIFY(!call.reply().message.isEmpty());
}

QTEST_GUILESS_MAIN(VarlinkTest)

#include "VarlinkTest.moc"
