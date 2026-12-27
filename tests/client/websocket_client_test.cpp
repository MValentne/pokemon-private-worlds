#include <QtTest/QtTest>
#include <QWebSocket>
#include <QWebSocketServer>
#include <memory>

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QWebSocket>
#include <QWebSocketServer>

#include "client/networking/websocket_client.h"

class WebSocketClientTest : public QObject {
    Q_OBJECT

private slots:
    void TestDestroyingAConnectedClientLeavesNoTimerBehind() {
        QWebSocketServer server("test", QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        auto client = std::make_unique<WebSocketClient>();
        client->connectToServer(server.serverUrl(), "Ash", "password123", false);
        QTRY_VERIFY(client->isConnected());
        // Si el socket avisa su cierre durante la destrucción, se rearma el
        // reintento sobre un temporizador que ya no existe.
        QSignalSpy closed(client.get(), &WebSocketClient::disconnected);
        client.reset();
        QCOMPARE(closed.size(), 0);
    }

    void TestCableMessagesFollowTheProtocol() {
        QWebSocketServer server(QStringLiteral("cable test"), QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QList<QJsonObject> received;
        connect(&server, &QWebSocketServer::newConnection, &server, [&]() {
            QWebSocket* peer = server.nextPendingConnection();
            connect(peer, &QWebSocket::textMessageReceived, peer, [&](const QString& text) {
                received.append(QJsonDocument::fromJson(text.toUtf8()).object());
            });
        });
        WebSocketClient client;
        client.connectToServer(server.serverUrl(), "Ash", "password123", false);
        QTRY_COMPARE(received.size(), 1); // el inicio de sesión
        QCOMPARE(received[0]["payload"].toObject()["protocol"].toInt(), 2);
        received.clear();

        client.inviteToLink("p2");
        client.respondToLink("p3", false);
        client.sendLinkData({{"kind", 1}, {"epoch", 4}});
        client.sendLinkPing(123);
        client.sendLinkPong(456);
        client.closeLink();
        QTRY_COMPARE(received.size(), 6);

        const auto message = [](const char* type, const QJsonObject& payload = {}) {
            QJsonObject envelope{{"type", type}};
            if (!payload.isEmpty()) envelope.insert("payload", payload);
            return envelope;
        };
        QCOMPARE(received[0], message("LINK_INVITE", {{"player_id", "p2"}}));
        QCOMPARE(received[1], message("LINK_RESPOND", {{"player_id", "p3"}, {"accept", false}}));
        QCOMPARE(received[2], message("LINK_DATA", {{"kind", 1}, {"epoch", 4}}));
        QCOMPARE(received[3], message("LINK_PING", {{"sent_ms", 123}}));
        QCOMPARE(received[4], message("LINK_PONG", {{"sent_ms", 456}}));
        QCOMPARE(received[5], message("LINK_CLOSE"));
        client.disconnectFromServer();
    }

    void TestRejectedLoginClosesTransportWithoutRetrying() {
        QWebSocketServer server(QStringLiteral("auth test"), QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        connect(&server, &QWebSocketServer::newConnection, &server, [&server]() {
            QWebSocket* peer = server.nextPendingConnection();
            connect(peer, &QWebSocket::textMessageReceived, peer, [peer](const QString&) {
                peer->sendTextMessage(QStringLiteral(
                    "{\"type\":\"ERROR\",\"payload\":{\"code\":\"invalid_credentials\",\"message\":\"nombre o contraseña incorrectos\"}}"));
            });
        });

        WebSocketClient client;
        QSignalSpy connectedSpy(&client, &WebSocketClient::connected);
        QSignalSpy disconnectedSpy(&client, &WebSocketClient::disconnected);
        QSignalSpy messageSpy(&client, &WebSocketClient::messageReceived);
        const QUrl url(QStringLiteral("ws://127.0.0.1:%1/ws").arg(server.serverPort()));
        client.connectToServer(url, QStringLiteral("Pikachu"), QStringLiteral("wrong-password-42"), false);

        QTRY_COMPARE_WITH_TIMEOUT(connectedSpy.count(), 1, 2000);
        QTRY_COMPARE_WITH_TIMEOUT(disconnectedSpy.count(), 1, 2000);
        QVERIFY(!client.isConnected());
        bool receivedAuthError = false;
        for (const auto& args : messageSpy) {
            if (args.size() >= 2 && args[0].toString() == QStringLiteral("ERROR") &&
                args[1].toJsonObject().value(QStringLiteral("code")).toString() == QStringLiteral("invalid_credentials")) {
                receivedAuthError = true;
            }
        }
        QVERIFY(receivedAuthError);
        QTest::qWait(50);
        QCOMPARE(connectedSpy.count(), 1); // El rechazo no programa una reconexión.
    }

    void TestSuccessfulLoginKeepsTransportOpen() {
        QWebSocketServer server(QStringLiteral("auth success test"), QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        connect(&server, &QWebSocketServer::newConnection, &server, [&server]() {
            QWebSocket* peer = server.nextPendingConnection();
            connect(peer, &QWebSocket::textMessageReceived, peer, [peer](const QString&) {
                peer->sendTextMessage(QStringLiteral(
                    "{\"type\":\"AUTHENTICATED\",\"payload\":{\"player_id\":\"p1\",\"player_name\":\"Pikachu\"}}"));
            });
        });

        WebSocketClient client;
        bool authenticated = false;
        connect(&client, &WebSocketClient::messageReceived, &client,
                [&authenticated](const QString& type, const QJsonObject&) {
            if (type == QStringLiteral("AUTHENTICATED")) authenticated = true;
        });
        const QUrl url(QStringLiteral("ws://127.0.0.1:%1/ws").arg(server.serverPort()));
        client.connectToServer(url, QStringLiteral("Pikachu"), QStringLiteral("correct-horse-42"), false);

        QTRY_VERIFY_WITH_TIMEOUT(authenticated, 2000);
        QVERIFY(client.isConnected());
        client.disconnectFromServer();
    }
};

QTEST_MAIN(WebSocketClientTest)
#include "websocket_client_test.moc"
