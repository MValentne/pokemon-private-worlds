#include "client/networking/websocket_client.h"

#include <QJsonDocument>
#include <QJsonParseError>

WebSocketClient::WebSocketClient(QObject* parent) : QObject(parent) {
    reconnectTimer_.setSingleShot(true);
    reconnectTimer_.setInterval(3000);
    connect(&reconnectTimer_, &QTimer::timeout, this, [this]() {
        if (reconnectEnabled_ && socket_.state() == QAbstractSocket::UnconnectedState) {
            socket_.open(serverURL_);
        }
    });
    connect(&socket_, &QWebSocket::connected, this, [this]() {
        emit connected();
        if (createAccount_) {
            sendEnvelope(QStringLiteral("REGISTER"), {
                {QStringLiteral("player_name"), playerName_},
                {QStringLiteral("password"), password_},
                {QStringLiteral("password_confirmation"), passwordConfirmation_},
                {QStringLiteral("protocol"), kProtocolVersion}
            });
        } else {
            sendEnvelope(QStringLiteral("LOGIN"), {
                {QStringLiteral("player_name"), playerName_},
                {QStringLiteral("password"), password_},
                {QStringLiteral("protocol"), kProtocolVersion}
            });
        }
    });
    connect(&socket_, &QWebSocket::disconnected, this, [this]() {
        emit disconnected();
        if (reconnectEnabled_) reconnectTimer_.start();
    });
    connect(&socket_, &QWebSocket::textMessageReceived, this, [this](const QString& text) {
        QJsonParseError parseError;
        const auto doc = QJsonDocument::fromJson(text.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            emit errorOccurred(tr("El servidor envió un mensaje JSON inválido."));
            return;
        }
        const auto envelope = doc.object();
        const QString type = envelope.value(QStringLiteral("type")).toString();
        const QJsonObject payload = envelope.value(QStringLiteral("payload")).toObject();
        if (type == QStringLiteral("AUTHENTICATED")) {
            authenticationPending_ = false;
            playerName_ = payload.value(QStringLiteral("player_name")).toString();
            createAccount_ = false;
            passwordConfirmation_.clear();
            requestRooms();
            sendEnvelope(QStringLiteral("CHAT_HISTORY"));
            if (!roomID_.isEmpty()) joinRoom(roomID_, roomSHA256_);
        } else if (type == QStringLiteral("ROOM_JOINED")) {
            roomID_ = payload.value(QStringLiteral("room_id")).toString();
        } else if (type == QStringLiteral("ROOM_DELETED") || type == QStringLiteral("ROOM_KICKED")) {
            if (roomID_ == payload.value(QStringLiteral("room_id")).toString()) {
                roomID_.clear();
                roomSHA256_.clear();
            }
        } else if (type == QStringLiteral("ERROR")) {
            const QString code = payload.value(QStringLiteral("code")).toString();
            if (code == QStringLiteral("banned_from_room") || code == QStringLiteral("room_not_found") || code == QStringLiteral("wrong_package_hash")) {
                roomID_.clear();
                roomSHA256_.clear();
            }
        }
        emit messageReceived(type, payload);
        if (type == QStringLiteral("ERROR") && authenticationPending_) {
            // The WebSocket transport opened, but the account was not accepted.
            // Stop retries and close so UI cannot mistake transport for a session.
            authenticationPending_ = false;
            reconnectEnabled_ = false;
            socket_.close();
        }
    });
    connect(&socket_, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit errorOccurred(socket_.errorString());
    });
}

WebSocketClient::~WebSocketClient() {
    // socket_ se destruye después que reconnectTimer_ y al cerrarse avisaría
    // "desconectado", que volvería a arrancar un temporizador ya destruido.
    socket_.disconnect(this);
    reconnectTimer_.stop();
}

void WebSocketClient::connectToServer(const QUrl& url, const QString& playerName,
                                      const QString& password, bool createAccount,
                                      const QString& passwordConfirmation) {
    serverURL_ = url;
    playerName_ = playerName.trimmed();
    password_ = password;
    passwordConfirmation_ = passwordConfirmation;
    createAccount_ = createAccount;
    reconnectEnabled_ = true;
    authenticationPending_ = true;
    reconnectTimer_.stop();
    socket_.open(url);
}

void WebSocketClient::disconnectFromServer() {
    reconnectEnabled_ = false;
    authenticationPending_ = false;
    reconnectTimer_.stop();
    roomID_.clear();
    roomSHA256_.clear();
    socket_.close();
}
bool WebSocketClient::isConnected() const { return socket_.state() == QAbstractSocket::ConnectedState; }
void WebSocketClient::requestRooms() { sendEnvelope(QStringLiteral("GET_SERVERS")); }

void WebSocketClient::createRoom(const QString& name, const QString& packageID,
                                 const QString& packageVersion, const QString& resultSHA256) {
    sendEnvelope(QStringLiteral("CREATE_ROOM"), {
        {QStringLiteral("name"), name},
        {QStringLiteral("package_id"), packageID},
        {QStringLiteral("package_version"), packageVersion},
        {QStringLiteral("result_sha256"), resultSHA256},
        {QStringLiteral("max_players"), 32}
    });
}

void WebSocketClient::editRoom(const QString& roomID, const QString& name, int maxPlayers) {
    sendEnvelope(QStringLiteral("EDIT_ROOM"), {
        {QStringLiteral("room_id"), roomID},
        {QStringLiteral("name"), name},
        {QStringLiteral("max_players"), maxPlayers}
    });
}

void WebSocketClient::deleteRoom(const QString& roomID) {
    sendEnvelope(QStringLiteral("DELETE_ROOM"), {{QStringLiteral("room_id"), roomID}});
}

void WebSocketClient::joinRoom(const QString& roomID, const QString& resultSHA256) {
    roomID_ = roomID;
    roomSHA256_ = resultSHA256;
    sendEnvelope(QStringLiteral("JOIN_ROOM"), {
        {QStringLiteral("room_id"), roomID},
        {QStringLiteral("result_sha256"), resultSHA256}
    });
}

void WebSocketClient::leaveRoom() {
    sendEnvelope(QStringLiteral("LEAVE_ROOM"));
    roomID_.clear();
    roomSHA256_.clear();
}
void WebSocketClient::sendChat(const QString& text, bool roomOnly) {
    QJsonObject payload{{QStringLiteral("text"), text}};
    if (roomOnly) payload.insert(QStringLiteral("scope"), QStringLiteral("room"));
    sendEnvelope(QStringLiteral("CHAT_MESSAGE"), payload);
}

void WebSocketClient::moderatePlayer(const QString& playerID, const QString& action) {
    sendEnvelope(QStringLiteral("MODERATE_PLAYER"), {
        {QStringLiteral("player_id"), playerID}, {QStringLiteral("action"), action}});
}

void WebSocketClient::sendPlayerState(const QString& jsonPayload) {
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(jsonPayload.toUtf8(), &parseError);
    if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
        sendEnvelope(QStringLiteral("PLAYER_STATE_UPDATE"), doc.object());
    }
}

void WebSocketClient::inviteToLink(const QString& playerID) {
    sendEnvelope(QStringLiteral("LINK_INVITE"), {{QStringLiteral("player_id"), playerID}});
}
void WebSocketClient::respondToLink(const QString& playerID, bool accept) {
    sendEnvelope(QStringLiteral("LINK_RESPOND"),
                 {{QStringLiteral("player_id"), playerID}, {QStringLiteral("accept"), accept}});
}
void WebSocketClient::sendLinkData(const QJsonObject& packet) {
    sendEnvelope(QStringLiteral("LINK_DATA"), packet);
}
void WebSocketClient::sendLinkPing(qint64 sentMs) {
    sendEnvelope(QStringLiteral("LINK_PING"), {{QStringLiteral("sent_ms"), sentMs}});
}
void WebSocketClient::sendLinkPong(qint64 sentMs) {
    sendEnvelope(QStringLiteral("LINK_PONG"), {{QStringLiteral("sent_ms"), sentMs}});
}
void WebSocketClient::closeLink() { sendEnvelope(QStringLiteral("LINK_CLOSE")); }

void WebSocketClient::sendEnvelope(const QString& type, const QJsonObject& payload) {
    if (!isConnected()) return;
    QJsonObject envelope{{QStringLiteral("type"), type}};
    if (!payload.isEmpty()) envelope.insert(QStringLiteral("payload"), payload);
    socket_.sendTextMessage(QString::fromUtf8(QJsonDocument(envelope).toJson(QJsonDocument::Compact)));
}
