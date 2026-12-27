#ifndef PPW_WEBSOCKET_CLIENT_H
#define PPW_WEBSOCKET_CLIENT_H

#include <QObject>
#include <QJsonObject>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

// Transporte Qt del protocolo JSON definido por el servicio Go.
class WebSocketClient : public QObject {
    Q_OBJECT
public:
    explicit WebSocketClient(QObject* parent = nullptr);
    ~WebSocketClient() override;

    void connectToServer(const QUrl& url, const QString& playerName,
                         const QString& password, bool createAccount,
                         const QString& passwordConfirmation = {});
    void disconnectFromServer();
    bool isConnected() const;
    void requestRooms();
    void createRoom(const QString& name, const QString& packageID, const QString& packageVersion,
                    const QString& resultSHA256);
    void editRoom(const QString& roomID, const QString& name, int maxPlayers);
    void deleteRoom(const QString& roomID);
    void joinRoom(const QString& roomID, const QString& resultSHA256);
    void leaveRoom();
    // Debe coincidir con messages.ProtocolVersion del servidor.
    static constexpr int kProtocolVersion = 2;
    void sendChat(const QString& text, bool roomOnly = false);
    void moderatePlayer(const QString& playerID, const QString& action);
    void sendPlayerState(const QString& jsonPayload);
    // Cable virtual. Las respuestas llegan por messageReceived.
    void inviteToLink(const QString& playerID);
    void respondToLink(const QString& playerID, bool accept);
    void sendLinkData(const QJsonObject& packet);
    void sendLinkPing(qint64 sentMs);
    void sendLinkPong(qint64 sentMs);
    void closeLink();

signals:
    void connected();
    void disconnected();
    void messageReceived(const QString& type, const QJsonObject& payload);
    void errorOccurred(const QString& message);

private:
    void sendEnvelope(const QString& type, const QJsonObject& payload = {});
    QWebSocket socket_;
    QTimer reconnectTimer_;
    QString playerName_;
    QString password_;
    QString passwordConfirmation_;
    bool createAccount_ = false;
    QString roomID_;
    QString roomSHA256_;
    QUrl serverURL_;
    bool reconnectEnabled_ = false;
    bool authenticationPending_ = false;
};

#endif
