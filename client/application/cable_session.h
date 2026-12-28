#ifndef PPW_APPLICATION_CABLE_SESSION_H
#define PPW_APPLICATION_CABLE_SESSION_H

#include <QElapsedTimer>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTimer>

#include <functional>
#include <memory>

#include "client/application/saves.h"
#include "client/emulator/core.h"
#include "client/games/profile.h"
#include "client/networking/websocket_client.h"
#include "link/direct_start.h"
#include "link/link_json.h"
#include "link/link_pipe.h"

// El cable virtual visto por el jugador: invitación, barra sobre el juego,
// acuerdo del retraso y corte. Los mensajes del servidor entran por handle().
class CableSession : public QObject {
public:
    CableSession(QWidget* window, WebSocketClient& network, EmulatorCore& emulator,
                 std::function<bool(const QString&)>& confirm)
        : QObject(window), window_(window), network_(network), emulator_(emulator), confirm_(confirm) {
        clock_.start();
        bar_ = new QFrame(window);
        bar_->setObjectName(QStringLiteral("cableBar"));
        // Va en la columna lateral: el texto arriba y los botones debajo.
        auto* column = new QVBoxLayout(bar_);
        column->setContentsMargins(0, 0, 0, 0);
        auto* row = new QHBoxLayout;
        status_ = new QLabel(bar_);
        status_->setObjectName(QStringLiteral("cableStatus"));
        status_->setWordWrap(true);
        column->addWidget(status_);
        column->addLayout(row);
        restart_ = button(row, "cableRestart", tr("Reiniciar juego"));
        action_ = button(row, "cableButton", {});
        connect(action_, &QPushButton::clicked, this, [this]() { actionClicked(); });
        connect(restart_, &QPushButton::clicked, this, [this]() {
            if (!confirm_(tr("El juego volverá a la última vez que guardaste. ¿Reiniciarlo?"))) return;
            if (restartGame) restartGame();
        });
        timeout_.setSingleShot(true);
        connect(&timeout_, &QTimer::timeout, this, [this]() { expired(); });
        bar_->hide();
    }

    std::function<void()> restartGame;

    QWidget* bar() const { return bar_; }
    // Hay una invitación o un cable en curso: no se puede empezar otro.
    bool busy() const { return state_ == State::Inviting || plugged(); }
    // Hay cable con alguien: perderlo afecta a las dos partidas.
    bool plugged() const { return state_ == State::Measuring || state_ == State::Connected; }

    // Con juego compatible; si no, se rechaza toda invitación.
    void setGame(const GameProfile* game, const QString& savePath) {
        supported_ = game && game->link;
        const DirectGame* direct = game ? directGame(game->id.toStdString()) : nullptr;
        automatic_ = direct != nullptr;
        direct_ = DirectStart(direct ? *direct : kEmeraldDirect);
        savePath_ = savePath;
    }
    bool supported() const { return supported_; }

    // El cable es el mismo para intercambiar y combatir; cambia a dónde ir en el juego.
    void invite(const QString& playerID, const QString& name, bool battle) {
        if (busy() || !supported_) return;
        battle_ = battle;
        peer_ = name;
        network_.inviteToLink(playerID);
        setState(State::Inviting, tr("Esperando a %1…").arg(peer_));
        timeout_.start(30000);
    }

    void handle(const QString& type, const QJsonObject& payload) {
        if (type == QStringLiteral("LINK_INVITATION")) invited(payload);
        else if (type == QStringLiteral("LINK_OPENED")) opened(payload);
        else if (type == QStringLiteral("LINK_DATA")) data(payload);
        else if (type == QStringLiteral("LINK_PING")) {
            if (plugged()) network_.sendLinkPong(static_cast<qint64>(payload.value("sent_ms").toDouble()));
        } else if (type == QStringLiteral("LINK_PONG")) pong(payload);
        else if (type == QStringLiteral("LINK_CLOSED")) closed(payload.value("reason").toString());
    }

    // El servidor no aceptó la invitación.
    void serverError(const QString& code) {
        if (state_ == State::Inviting && (code == QStringLiteral("link_busy") || code == QStringLiteral("not_in_room") ||
                                          code == QStringLiteral("client_outdated"))) {
            reset();
        }
    }

    // Se perdió la sala o la conexión.
    void roomLost() {
        if (invitation_) invitation_->deleteLater();
        if (state_ == State::Inviting) reset();
        else if (plugged()) lost(tr("Se cortó el cable con %1: ya no estás en la sala.").arg(peer_));
    }

    // Lo quita el propio jugador: al cambiar de juego o cerrar la aplicación.
    void leave() {
        if (busy()) network_.closeLink();
        reset();
    }

    // Por cada cuadro emulado con el cable puesto: en los juegos que lo admiten,
    // empieza la actividad cuando los dos caminan libres.
    void gameFrame() {
        if (state_ != State::Connected || !automatic_ || mineDone_) return;
        using Phase = DirectStart::Phase;
        if (direct_.phase() == Phase::Idle) {
            freeFrames_ = direct_.isFree(emulator_) ? freeFrames_ + 1 : 0;
            const bool ready = freeFrames_ > 30;
            if (ready != mineReady_) {
                mineReady_ = ready;
                network_.sendLinkData({{"ready", ready}});
                showProgress();
            }
            if (mineReady_ && theirReady_) {
                direct_.start(emulator_, battle_, localId_, delay_);
                showProgress();
            }
            return;
        }
        direct_.step(emulator_, pipe_->handshaking());
        if (direct_.phase() == Phase::Done) {
            mineDone_ = true;
            network_.sendLinkData({{"done", true}});
            finishIfBoth();
        } else if (direct_.phase() == Phase::Failed) {
            network_.closeLink();
            lost(tr("No se pudo empezar el %1 con %2.").arg(activity(), peer_));
        }
    }

    // Tras intentar avanzar el juego: envía lo pendiente y corta si no hay datos.
    void afterFrame(bool advanced) {
        if (state_ != State::Connected) return;
        for (const LinkPacket& packet : pipe_->takeOutgoing()) network_.sendLinkData(linkPacketToJson(packet));
        if (watchdog_.expired(advanced, clock_.elapsed())) {
            network_.closeLink();
            lost(tr("Se cortó el cable: %1 dejó de responder.").arg(peer_));
        }
    }

private:
    enum class State { Idle, Inviting, Measuring, Connected, Ended };
    static constexpr int kPings = 5;

    QPushButton* button(QHBoxLayout* row, const char* name, const QString& text) {
        auto* made = new QPushButton(text, bar_);
        made->setObjectName(QString::fromLatin1(name));
        made->setFocusPolicy(Qt::TabFocus); // un clic no le quita el teclado al juego
        row->addWidget(made);
        return made;
    }

    void setState(State state, const QString& text, bool offerRestart = false) {
        state_ = state;
        status_->setText(text);
        action_->setText(state == State::Inviting || state == State::Measuring ? tr("Cancelar")
                         : state == State::Connected ? tr("Desconectar") : tr("Cerrar"));
        restart_->setVisible(offerRestart);
        bar_->setVisible(state != State::Idle);
    }

    QString activity() const { return battle_ ? tr("combate") : tr("intercambio"); }

    QString connectedText() const {
        const QString latency = localId_ == 0 ? tr(" (%1 ms)").arg(worstRoundTrip_) : QString();
        return tr("Cable conectado con %1%2").arg(peer_, latency);
    }

    void showProgress() {
        QString next;
        if (direct_.phase() != DirectStart::Phase::Idle) {
            next = tr("%1 en curso").arg(activity());
        } else if (mineReady_) {
            next = tr("esperando a que %1 esté libre").arg(peer_);
        } else {
            next = tr("el %1 empieza cuando puedas caminar libremente").arg(activity());
        }
        status_->setText(connectedText() + QStringLiteral(": ") + next);
    }

    // Cortar antes de que el otro cierre su enlace le daría un error de comunicación.
    void finishIfBoth() {
        if (!mineDone_ || !theirDone_) return;
        network_.closeLink();
        unplug();
        setState(State::Ended, tr("%1 con %2 terminado.").arg(battle_ ? tr("Combate") : tr("Intercambio"), peer_));
    }

    void unplug() {
        timeout_.stop();
        direct_.abort(emulator_);
        emulator_.disconnectCable();
        pipe_.reset();
    }

    void reset() {
        unplug();
        setState(State::Idle, {});
    }

    // El cable se cortó sin que lo pidiera este jugador.
    void lost(QString text) {
        const bool inUse = pipe_ && !pipe_->handshaking();
        unplug();
        if (inUse) {
            text += QLatin1Char(' ') + tr("Hay una copia de tu partida de antes de conectar; restaurarla solo en un "
                                          "lado puede duplicar un Pokémon.");
        }
        setState(State::Ended, text, inUse);
    }

    void actionClicked() {
        if (state_ == State::Connected && !pipe_->handshaking() &&
            !confirm_(tr("El juego está usando el cable. Si lo desconectas ahora verás un error de "
                         "comunicación. ¿Desconectar?"))) {
            return;
        }
        leave();
    }

    void expired() {
        if (state_ == State::Inviting) {
            network_.closeLink();
            setState(State::Ended, tr("%1 no respondió.").arg(peer_));
        } else if (state_ == State::Measuring) {
            network_.closeLink();
            lost(tr("No se pudo medir la conexión con %1.").arg(peer_));
        }
    }

    void invited(const QJsonObject& payload) {
        const QString id = payload.value("player_id").toString();
        const QString name = payload.value("name").toString();
        if (!supported_ || plugged()) {
            network_.respondToLink(id, false);
            return;
        }
        if (invitation_) invitation_->deleteLater();
        auto* box = new QMessageBox(QMessageBox::Question, tr("Cable virtual"),
                                    tr("%1 quiere conectar el cable").arg(name), QMessageBox::NoButton, window_);
        box->setObjectName(QStringLiteral("linkInvitation"));
        box->setTextFormat(Qt::PlainText);
        auto* accept = box->addButton(tr("Aceptar"), QMessageBox::AcceptRole);
        box->addButton(tr("Rechazar"), QMessageBox::RejectRole);
        connect(box, &QMessageBox::buttonClicked, this, [this, box, accept, id](QAbstractButton* clicked) {
            network_.respondToLink(id, clicked == accept);
            box->deleteLater();
        });
        QTimer::singleShot(30000, box, &QObject::deleteLater); // ya habrá caducado
        invitation_ = box;
        box->open();
    }

    void opened(const QJsonObject& payload) {
        unplug();
        if (!supported_) {
            network_.closeLink();
            reset();
            return;
        }
        peer_ = payload.value("peer_name").toString();
        localId_ = payload.value("id").toInt();
        pings_ = 0;
        worstRoundTrip_ = 0;
        freeFrames_ = 0;
        mineReady_ = theirReady_ = mineDone_ = theirDone_ = false;
        setState(State::Measuring, tr("Midiendo la conexión con %1…").arg(peer_));
        if (!backupBeforeCable(savePath_.toStdString())) {
            network_.closeLink();
            lost(tr("No se conectó el cable: no se pudo copiar tu partida."));
            return;
        }
        timeout_.start(5000);
        if (localId_ == 0) network_.sendLinkPing(clock_.elapsed());
    }

    void pong(const QJsonObject& payload) {
        if (state_ != State::Measuring || localId_ != 0) return;
        const qint64 roundTrip = clock_.elapsed() - static_cast<qint64>(payload.value("sent_ms").toDouble());
        worstRoundTrip_ = std::max<qint64>(worstRoundTrip_, roundTrip);
        if (++pings_ < kPings) {
            network_.sendLinkPing(clock_.elapsed());
            return;
        }
        const int delay = linkDelayFrames(static_cast<int>(worstRoundTrip_));
        // El mismo retraso en los dos lados: lo decide quien invitó.
        network_.sendLinkData({{"delay", delay}, {"activity", battle_ ? "battle" : "trade"}});
        plug(delay);
    }

    void data(const QJsonObject& payload) {
        if (state_ == State::Measuring && localId_ == 1) {
            const int delay = payload.value("delay").toInt();
            if (delay >= 2 && delay <= 60) {
                battle_ = payload.value("activity").toString() == QStringLiteral("battle");
                plug(delay);
            }
        } else if (state_ == State::Connected && payload.contains("ready")) {
            theirReady_ = payload.value("ready").toBool();
        } else if (state_ == State::Connected && payload.contains("done")) {
            theirDone_ = true;
            finishIfBoth();
        } else if (state_ == State::Connected) {
            if (const auto packet = linkPacketFromJson(payload)) pipe_->receive(*packet);
        }
    }

    void plug(int delay) {
        timeout_.stop();
        pipe_ = std::make_unique<LinkPipe>(localId_, delay);
        if (!emulator_.connectCable(pipe_.get())) {
            network_.closeLink();
            lost(tr("No se pudo conectar el cable al juego."));
            return;
        }
        watchdog_ = LinkWatchdog{};
        delay_ = delay;
        setState(State::Connected, connectedText());
        if (automatic_) {
            showProgress();
        } else {
            const QString place = battle_ ? tr("al Coliseo del Centro Pokémon") : tr("al Centro Pokémon");
            status_->setText(connectedText() + tr(": ve %1").arg(place));
        }
    }

    void closed(const QString& reason) {
        if (reason == QStringLiteral("rejected")) {
            if (state_ == State::Inviting) {
                timeout_.stop();
                setState(State::Ended, tr("%1 no aceptó el cable.").arg(peer_));
            }
        } else if (reason != QStringLiteral("closed") && busy()) {
            lost(reason == QStringLiteral("peer_closed") ? tr("%1 desconectó el cable.").arg(peer_)
                                                         : tr("%1 salió de la sala o se desconectó.").arg(peer_));
        }
    }

    QWidget* window_;
    WebSocketClient& network_;
    EmulatorCore& emulator_;
    std::function<bool(const QString&)>& confirm_;
    QFrame* bar_ = nullptr;
    QLabel* status_ = nullptr;
    QPushButton* action_ = nullptr;
    QPushButton* restart_ = nullptr;
    QPointer<QMessageBox> invitation_;
    std::unique_ptr<LinkPipe> pipe_;
    LinkWatchdog watchdog_;
    QTimer timeout_;
    QElapsedTimer clock_;
    State state_ = State::Idle;
    bool supported_ = false;
    bool battle_ = false;
    bool automatic_ = false;
    DirectStart direct_;
    bool mineReady_ = false, theirReady_ = false, mineDone_ = false, theirDone_ = false;
    int freeFrames_ = 0;
    int delay_ = 2;
    QString savePath_;
    QString peer_;
    int localId_ = 0;
    int pings_ = 0;
    qint64 worstRoundTrip_ = 0;
};

#endif
