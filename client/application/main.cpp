#include <QApplication>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileDialog>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QPixmap>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <memory>

#include <mgba/internal/gba/input.h>

#include "ui_MainWindow.h"
#include "client/emulator/core.h"
#include "client/networking/session.h"
#include "client/networking/websocket_client.h"
#include "client/package-manager/verify.h"

namespace {
constexpr auto kResultSHA256 = "7aa25bbf568f7cfcf6ee1cf2e9e6ff637350b3d0705c2375cabb6baa7d9739f7";
constexpr auto kPackageVersion = "2.1.1+";
}

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(QWidget* parent = nullptr)
        : QMainWindow(parent), ui_(new Ui::MainWindow), network_() {
        ui_->setupUi(this);
        ui_->serversHint->setText(tr("Conecta con el servicio y carga una ROM resultante que coincida con el SHA-256 del paquete."));
        ui_->createWorldButton->setEnabled(false);
        ui_->chatInput->setEnabled(false);

        auto* connectionRow = new QHBoxLayout;
        serverURL_ = new QLineEdit(QStringLiteral("ws://127.0.0.1:8080/ws"), this);
        serverURL_->setPlaceholderText(tr("WebSocket del servidor"));
        playerName_ = new QLineEdit(this);
        playerName_->setPlaceholderText(tr("Nombre (2–24 caracteres)"));
        password_ = new QLineEdit(this);
        password_->setPlaceholderText(tr("Contraseña"));
        password_->setEchoMode(QLineEdit::Password);
        connectButton_ = new QPushButton(tr("Iniciar sesión"), this);
        registerButton_ = new QPushButton(tr("Crear cuenta"), this);
        connectionRow->addWidget(serverURL_, 2);
        connectionRow->addWidget(playerName_, 1);
        connectionRow->addWidget(password_, 1);
        connectionRow->addWidget(connectButton_);
        connectionRow->addWidget(registerButton_);
        ui_->serversLayout->insertLayout(0, connectionRow);

        auto* romRow = new QHBoxLayout;
        romPath_ = new QLineEdit(this);
        romPath_->setReadOnly(true);
        romPath_->setPlaceholderText(tr("ROM resultante verificada"));
        auto* chooseROM = new QPushButton(tr("Abrir ROM…"), this);
        romRow->addWidget(romPath_, 1);
        romRow->addWidget(chooseROM);
        ui_->serversLayout->insertLayout(1, romRow);

        roomName_ = new QLineEdit(this);
        roomName_->setPlaceholderText(tr("Nombre de sala"));
        ui_->serversLayout->insertWidget(2, roomName_);
        refreshRoomsButton_ = new QPushButton(tr("Actualizar salas"), this);
        refreshRoomsButton_->setEnabled(false);
        ui_->serversLayout->insertWidget(3, refreshRoomsButton_);
        rooms_ = new QListWidget(this);
        ui_->serversLayout->insertWidget(4, rooms_, 1);

        serverProfileLabel_ = new QLabel(this);
        serverList_ = new QListWidget(this);
        auto* serverActions = new QHBoxLayout;
        auto* addServerButton = new QPushButton(tr("Agregar servidor"), this);
        auto* editServerButton = new QPushButton(tr("Editar"), this);
        auto* removeServerButton = new QPushButton(tr("Eliminar"), this);
        auto* useServerButton = new QPushButton(tr("Usar como predeterminado"), this);
        serverActions->addWidget(addServerButton);
        serverActions->addWidget(editServerButton);
        serverActions->addWidget(removeServerButton);
        serverActions->addWidget(useServerButton);
        ui_->settingsHint->setText(tr("Administra los servidores guardados para cada cuenta. El servidor predeterminado se usa al iniciar sesión."));
        ui_->settingsLayout->addWidget(serverProfileLabel_);
        ui_->settingsLayout->addWidget(serverList_);
        ui_->settingsLayout->addLayout(serverActions);
        refreshServerProfiles();

        gameFrame_ = new QLabel(tr("Carga la ROM verificada para iniciar la emulación local."), this);
        gameFrame_->setAlignment(Qt::AlignCenter);
        gameFrame_->setFocusPolicy(Qt::StrongFocus);
        gameFrame_->setMinimumSize(480, 320);
        gameFrame_->setStyleSheet(QStringLiteral("background: #111; color: #eee; border: 1px solid #555;"));
        gameFrame_->setToolTip(tr("Controles: flechas, Z=A, X=B, Enter=Start, Backspace=Select, A=L, S=R. Haz clic en el juego para jugar."));
        gameFrame_->installEventFilter(this);
        ui_->rootLayout->insertWidget(0, gameFrame_);

        connect(connectButton_, &QPushButton::clicked, this, [this]() { toggleConnection(); });
        connect(registerButton_, &QPushButton::clicked, this, [this]() { showRegisterDialog(); });
        connect(addServerButton, &QPushButton::clicked, this, [this]() { addServerProfile(); });
        connect(editServerButton, &QPushButton::clicked, this, [this]() { editServerProfile(); });
        connect(removeServerButton, &QPushButton::clicked, this, [this]() { removeServerProfile(); });
        connect(useServerButton, &QPushButton::clicked, this, [this]() { useSelectedServer(); });
        connect(serverList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) { useSelectedServer(); });
        connect(playerName_, &QLineEdit::editingFinished, this, [this]() { refreshServerProfiles(); });
        connect(chooseROM, &QPushButton::clicked, this, [this]() { chooseROMFile(); });
        connect(ui_->createWorldButton, &QPushButton::clicked, this, [this]() { createRoom(); });
        connect(refreshRoomsButton_, &QPushButton::clicked, this, [this]() { network_.requestRooms(); });
        connect(rooms_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) { joinRoom(item); });
        connect(ui_->tabs, &QTabWidget::currentChanged, this, [this](int) {
            if (ui_->tabs->currentWidget() == ui_->tabServers && network_.isConnected()) {
                network_.requestRooms();
            }
        });
        connect(ui_->chatInput, &QLineEdit::returnPressed, this, [this]() { sendChat(); });

        connect(&network_, &WebSocketClient::connected, this, [this]() {
            ui_->connectionStatus->setText(tr("Conectado; verificando la cuenta…"));
            connectButton_->setText(tr("Desconectar"));
            registerButton_->setEnabled(false);
            ui_->createWorldButton->setEnabled(false);
            refreshRoomsButton_->setEnabled(false);
            ui_->chatInput->setEnabled(false);
        });
        connect(&network_, &WebSocketClient::disconnected, this, [this]() {
            ui_->connectionStatus->setText(tr("Conexión interrumpida; intentando reconectar…"));
            connectButton_->setText(tr("Iniciar sesión"));
            registerButton_->setEnabled(true);
            ui_->createWorldButton->setEnabled(false);
            refreshRoomsButton_->setEnabled(false);
            ui_->chatInput->setEnabled(false);
            joinedRoom_ = false;
        });
        connect(&network_, &WebSocketClient::errorOccurred, this, [this](const QString& message) {
            ui_->statusbar->showMessage(message, 7000);
        });
        connect(&network_, &WebSocketClient::messageReceived, this,
                [this](const QString& type, const QJsonObject& payload) { handleMessage(type, payload); });

        frameTimer_.setInterval(16);
        connect(&frameTimer_, &QTimer::timeout, this, [this]() { updateGame(); });
        frameTimer_.start();
        elapsed_.start();
    }

    ~MainWindow() override { delete ui_; }

protected:
    void closeEvent(QCloseEvent* event) override {
        if (!emulator_.closeROM()) {
            QMessageBox::critical(this, tr("No se pudo guardar la partida"),
                                  tr("La partida no se guardó. Revisa permisos y espacio disponible antes de cerrar."));
            event->ignore();
            return;
        }
        event->accept();
    }

private:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == gameFrame_ && event->type() == QEvent::FocusOut && keys_ != 0) {
            keys_ = 0;
            emulator_.setKeys(keys_);
        }
        return QMainWindow::eventFilter(watched, event);
    }

    void keyPressEvent(QKeyEvent* event) override {
        if (focusWidget() != gameFrame_) {
            QMainWindow::keyPressEvent(event);
            return;
        }
        if (!event->isAutoRepeat()) {
            const uint32_t key = gbaKeyForQt(event->key());
            if (key) {
                keys_ |= key;
                emulator_.setKeys(keys_);
                event->accept();
                return;
            }
        }
        QMainWindow::keyPressEvent(event);
    }

    void keyReleaseEvent(QKeyEvent* event) override {
        if (focusWidget() != gameFrame_) {
            QMainWindow::keyReleaseEvent(event);
            return;
        }
        if (!event->isAutoRepeat()) {
            const uint32_t key = gbaKeyForQt(event->key());
            if (key) {
                keys_ &= ~key;
                emulator_.setKeys(keys_);
                event->accept();
                return;
            }
        }
        QMainWindow::keyReleaseEvent(event);
    }

    static uint32_t gbaKeyForQt(int key) {
        switch (key) {
        case Qt::Key_Right: return 1u << GBA_KEY_RIGHT;
        case Qt::Key_Left: return 1u << GBA_KEY_LEFT;
        case Qt::Key_Up: return 1u << GBA_KEY_UP;
        case Qt::Key_Down: return 1u << GBA_KEY_DOWN;
        case Qt::Key_Z: return 1u << GBA_KEY_A;
        case Qt::Key_X: return 1u << GBA_KEY_B;
        case Qt::Key_Return: return 1u << GBA_KEY_START;
        case Qt::Key_Backspace: return 1u << GBA_KEY_SELECT;
        case Qt::Key_A: return 1u << GBA_KEY_L;
        case Qt::Key_S: return 1u << GBA_KEY_R;
        default: return 0;
        }
    }

    void toggleConnection() {
        if (network_.isConnected()) {
            network_.disconnectFromServer();
            return;
        }
        const QUrl url = serverUrl();
        if (!url.isValid()) {
            QMessageBox::warning(this, tr("Dirección inválida"), tr("Usa una dirección ws:// o wss:// válida."));
            return;
        }
        if (playerName_->text().trimmed().size() < 2 || playerName_->text().trimmed().size() > 24) {
            QMessageBox::warning(this, tr("Nombre inválido"), tr("El nombre debe tener entre 2 y 24 caracteres."));
            return;
        }
        if (password_->text().size() < 8 || password_->text().size() > 128) {
            QMessageBox::warning(this, tr("Contraseña inválida"),
                                 tr("La contraseña debe tener entre 8 y 128 caracteres."));
            return;
        }
        network_.connectToServer(url, playerName_->text(), password_->text(), false);
        ui_->connectionStatus->setText(tr("Conectando para iniciar sesión…"));
    }

    QUrl serverUrl() const {
        const QUrl url = QUrl::fromUserInput(serverURL_->text().trimmed());
        if ((url.scheme() != QStringLiteral("ws") && url.scheme() != QStringLiteral("wss")) || url.host().isEmpty()) {
            return {};
        }
        return url;
    }

    QString serverAccountKey() const {
        const QString account = playerName_->text().trimmed().toCaseFolded();
        return account.isEmpty() ? QString() : QStringLiteral("accounts/%1").arg(account);
    }

    QJsonArray savedServers() const {
        QSettings settings;
        const QByteArray raw = settings.value(serverAccountKey() + QStringLiteral("/servers")).toByteArray();
        const auto doc = QJsonDocument::fromJson(raw);
        return doc.isArray() ? doc.array() : QJsonArray{};
    }

    void saveServers(const QJsonArray& servers) {
        QSettings settings;
        settings.setValue(serverAccountKey() + QStringLiteral("/servers"), QJsonDocument(servers).toJson(QJsonDocument::Compact));
        settings.sync();
    }

    void refreshServerProfiles() {
        serverList_->clear();
        const QString account = playerName_->text().trimmed();
        if (account.isEmpty()) {
            serverProfileLabel_->setText(tr("Escribe un nombre de cuenta en la pestaña Servidores para administrar su lista."));
            return;
        }
        serverProfileLabel_->setText(tr("Servidores guardados para %1").arg(account));
        QSettings settings;
        QJsonArray servers = savedServers();
        if (!settings.contains(serverAccountKey() + QStringLiteral("/servers"))) {
            servers.append(QJsonObject{{QStringLiteral("name"), tr("Servidor local")},
                                       {QStringLiteral("url"), QStringLiteral("ws://127.0.0.1:8080/ws")}});
            saveServers(servers);
        }
        const QString defaultURL = settings.value(serverAccountKey() + QStringLiteral("/defaultServer")).toString();
        if (!defaultURL.isEmpty()) {
            serverURL_->setText(defaultURL);
        } else if (!servers.isEmpty()) {
            serverURL_->setText(servers.first().toObject().value(QStringLiteral("url")).toString());
        }
        for (const auto& value : servers) {
            const auto server = value.toObject();
            const QString name = server.value(QStringLiteral("name")).toString();
            const QString url = server.value(QStringLiteral("url")).toString();
            auto* item = new QListWidgetItem(QStringLiteral("%1 — %2%3")
                .arg(name, url, url == defaultURL || (defaultURL.isEmpty() && url == serverURL_->text())
                     ? tr("  (predeterminado)") : QString()), serverList_);
            item->setData(Qt::UserRole, url);
            item->setData(Qt::UserRole + 1, name);
        }
    }

    bool editServerDialog(QString& name, QString& url, const QString& title) {
        QDialog dialog(this);
        dialog.setWindowTitle(title);
        auto* form = new QFormLayout(&dialog);
        auto* nameEdit = new QLineEdit(name, &dialog);
        auto* urlEdit = new QLineEdit(url, &dialog);
        nameEdit->setPlaceholderText(tr("Mi servidor"));
        urlEdit->setPlaceholderText(tr("wss://servidor.example/ws"));
        form->addRow(tr("Nombre"), nameEdit);
        form->addRow(tr("Dirección WebSocket"), urlEdit);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save, &dialog);
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
            const QUrl candidate = QUrl::fromUserInput(urlEdit->text().trimmed());
            if (nameEdit->text().trimmed().isEmpty() || !candidate.isValid() || candidate.host().isEmpty() ||
                (candidate.scheme() != QStringLiteral("ws") && candidate.scheme() != QStringLiteral("wss"))) {
                QMessageBox::warning(&dialog, tr("Datos inválidos"), tr("Escribe un nombre y una dirección ws:// o wss:// válida."));
                return;
            }
            name = nameEdit->text().trimmed();
            url = candidate.toString();
            dialog.accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        return dialog.exec() == QDialog::Accepted;
    }

    void addServerProfile() {
        if (serverAccountKey().isEmpty()) {
            QMessageBox::information(this, tr("Falta el nombre"), tr("Escribe el nombre de cuenta en la pestaña Servidores primero."));
            return;
        }
        QString name;
        QString url;
        if (!editServerDialog(name, url, tr("Agregar servidor"))) return;
        auto servers = savedServers();
        servers.append(QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("url"), url}});
        saveServers(servers);
        refreshServerProfiles();
    }

    void editServerProfile() {
        auto* item = serverList_->currentItem();
        if (!item) return;
        QString name = item->data(Qt::UserRole + 1).toString();
        QString url = item->data(Qt::UserRole).toString();
        if (!editServerDialog(name, url, tr("Editar servidor"))) return;
        auto servers = savedServers();
        const int index = serverList_->row(item);
        const QString oldURL = item->data(Qt::UserRole).toString();
        servers.replace(index, QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("url"), url}});
        saveServers(servers);
        QSettings settings;
        if (settings.value(serverAccountKey() + QStringLiteral("/defaultServer")).toString() == oldURL) {
            settings.setValue(serverAccountKey() + QStringLiteral("/defaultServer"), url);
            settings.sync();
        }
        refreshServerProfiles();
    }

    void removeServerProfile() {
        auto* item = serverList_->currentItem();
        if (!item) return;
        auto servers = savedServers();
        const QString removedURL = item->data(Qt::UserRole).toString();
        servers.removeAt(serverList_->row(item));
        saveServers(servers);
        QSettings settings;
        if (settings.value(serverAccountKey() + QStringLiteral("/defaultServer")).toString() == removedURL) {
            const QString fallback = servers.isEmpty() ? QString() : servers.first().toObject().value(QStringLiteral("url")).toString();
            settings.setValue(serverAccountKey() + QStringLiteral("/defaultServer"), fallback);
            settings.sync();
        }
        refreshServerProfiles();
    }

    void useSelectedServer() {
        auto* item = serverList_->currentItem();
        if (!item) return;
        const QString url = item->data(Qt::UserRole).toString();
        serverURL_->setText(url);
        QSettings settings;
        settings.setValue(serverAccountKey() + QStringLiteral("/defaultServer"), url);
        settings.sync();
        refreshServerProfiles();
    }

    void showRegisterDialog() {
        if (network_.isConnected()) {
            QMessageBox::information(this, tr("Desconecta primero"),
                                     tr("Desconecta la sesión actual antes de crear otra cuenta."));
            return;
        }
        const QUrl url = serverUrl();
        if (!url.isValid()) {
            QMessageBox::warning(this, tr("Dirección inválida"), tr("Usa una dirección ws:// o wss:// válida."));
            return;
        }

        QDialog dialog(this);
        dialog.setWindowTitle(tr("Crear cuenta"));
        auto* form = new QFormLayout(&dialog);
        auto* name = new QLineEdit(playerName_->text().trimmed(), &dialog);
        auto* password = new QLineEdit(&dialog);
        auto* confirmation = new QLineEdit(&dialog);
        password->setEchoMode(QLineEdit::Password);
        confirmation->setEchoMode(QLineEdit::Password);
        name->setPlaceholderText(tr("Nombre (2–24 caracteres)"));
        password->setPlaceholderText(tr("8–128 caracteres"));
        confirmation->setPlaceholderText(tr("Repite la contraseña"));
        form->addRow(tr("Nombre"), name);
        form->addRow(tr("Contraseña"), password);
        form->addRow(tr("Confirmar contraseña"), confirmation);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok, &dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Crear cuenta"));
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
            if (name->text().trimmed().size() < 2 || name->text().trimmed().size() > 24) {
                QMessageBox::warning(&dialog, tr("Nombre inválido"), tr("El nombre debe tener entre 2 y 24 caracteres."));
                return;
            }
            if (password->text().size() < 8 || password->text().size() > 128) {
                QMessageBox::warning(&dialog, tr("Contraseña inválida"),
                                     tr("La contraseña debe tener entre 8 y 128 caracteres."));
                return;
            }
            if (password->text() != confirmation->text()) {
                QMessageBox::warning(&dialog, tr("No coincide"), tr("Las contraseñas no coinciden."));
                return;
            }
            dialog.accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() != QDialog::Accepted) return;

        playerName_->setText(name->text().trimmed());
        password_->setText(password->text());
        network_.connectToServer(url, name->text(), password->text(), true, confirmation->text());
        ui_->connectionStatus->setText(tr("Conectando para crear la cuenta…"));
    }

    void chooseROMFile() {
        const QString path = QFileDialog::getOpenFileName(this, tr("Elegir ROM resultante"), {},
                                                          tr("Archivos GBA (*.gba);;Todos los archivos (*)"));
        if (path.isEmpty()) return;
        PackageVerifier verifier;
        if (!verifier.matches(path.toStdString(), kResultSHA256)) {
            QMessageBox::warning(this, tr("SHA-256 incorrecto"),
                                 tr("La ROM no coincide con el SHA-256 del paquete Unbound %1. La emulación y el ingreso a salas quedan bloqueados.").arg(kPackageVersion));
            return;
        }
        const QString profile = playerName_->text().trimmed();
        if (profile.isEmpty()) {
            QMessageBox::warning(this, tr("Falta el perfil"),
                                 tr("Escribe tu nombre de jugador antes de abrir el juego para mantener un guardado independiente."));
            return;
        }
        const QString saveDirectory = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                                          .filePath(QStringLiteral("saves"));
        if (!QDir().mkpath(saveDirectory)) {
            QMessageBox::warning(this, tr("No se pudo preparar el guardado"),
                                 tr("No se pudo crear la carpeta local de guardados."));
            return;
        }
        const QByteArray profileHash = QCryptographicHash::hash(
            profile.toUtf8(), QCryptographicHash::Sha256).toHex().left(16);
        const QString savePath = QDir(saveDirectory).filePath(
            QStringLiteral("unbound-%1-%2.sav")
                .arg(QString::fromLatin1(profileHash), QString::fromLatin1(kResultSHA256).left(12)));
        if (!emulator_.loadROM(path.toStdString(), savePath.toStdString())) {
            QMessageBox::warning(this, tr("No se pudo cargar"),
                                 tr("mGBA no pudo cargar la ROM o el guardado local no coincide con el formato esperado. El archivo de guardado se conservó."));
            return;
        }
        romPath_->setText(path);
        romLoaded_ = true;
        adapter_ = std::make_unique<UnboundAdapter>(emulator_);
        ui_->createWorldButton->setEnabled(network_.isConnected());
        ui_->statusbar->showMessage(tr("ROM verificada: SHA-256 coincide con el paquete Unbound %1.").arg(kPackageVersion), 5000);
    }

    void createRoom() {
        if (!romLoaded_ || !network_.isConnected()) return;
        network_.createRoom(roomName_->text().trimmed(), QString::fromLatin1(kResultSHA256));
    }

    void joinRoom(QListWidgetItem* item) {
        if (!network_.isConnected() || !romLoaded_ || !item) return;
        network_.joinRoom(item->data(Qt::UserRole).toString(), QString::fromLatin1(kResultSHA256));
    }

    void sendChat() {
        const QString text = ui_->chatInput->text().trimmed();
        if (text.isEmpty() || !network_.isConnected()) return;
        network_.sendChat(text);
        ui_->chatInput->clear();
    }

    void appendChat(const QJsonObject& payload) {
        ui_->chatLog->appendPlainText(QStringLiteral("%1: %2")
            .arg(payload.value(QStringLiteral("user")).toString(), payload.value(QStringLiteral("text")).toString()));
    }

    void handleMessage(const QString& type, const QJsonObject& payload) {
        if (type == QStringLiteral("AUTHENTICATED")) {
            playerName_->setText(payload.value(QStringLiteral("player_name")).toString());
            playerID_ = payload.value(QStringLiteral("player_id")).toString();
            refreshServerProfiles();
            roomName_->setText(tr("Sala de %1").arg(playerName_->text()));
            ui_->connectionStatus->setText(tr("Sesión iniciada como %1").arg(playerName_->text()));
            ui_->createWorldButton->setEnabled(romLoaded_);
            refreshRoomsButton_->setEnabled(true);
            ui_->chatInput->setEnabled(true);
        } else if (type == QStringLiteral("SERVER_LIST")) {
            rooms_->clear();
            const auto rooms = payload.value(QStringLiteral("rooms")).toArray();
            for (const auto& value : rooms) {
                const auto room = value.toObject();
                auto* item = new QListWidgetItem(QStringLiteral("%1  (%2/%3)")
                    .arg(room.value(QStringLiteral("name")).toString())
                    .arg(room.value(QStringLiteral("players")).toInt())
                    .arg(room.value(QStringLiteral("max_players")).toInt()), rooms_);
                item->setData(Qt::UserRole, room.value(QStringLiteral("id")).toString());
            }
        } else if (type == QStringLiteral("ROOM_CREATED")) {
            const auto room = payload.value(QStringLiteral("room")).toObject();
            network_.joinRoom(room.value(QStringLiteral("id")).toString(), QString::fromLatin1(kResultSHA256));
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_JOINED")) {
            joinedRoom_ = true;
            session_.reset();
            ui_->tabs->setCurrentWidget(ui_->tabChat);
            ui_->statusbar->showMessage(tr("Entraste a la sala %1").arg(payload.value(QStringLiteral("room_id")).toString()), 5000);
        } else if (type == QStringLiteral("PLAYER_JOINED")) {
            session_.reset();
        } else if (type == QStringLiteral("PLAYER_STATE_UPDATE")) {
            PlayerState player;
            player.player_id = payload.value(QStringLiteral("player_id")).toString().toStdString();
            player.state.map_id = static_cast<uint32_t>(payload.value(QStringLiteral("map_id")).toInt());
            player.state.x = static_cast<uint16_t>(payload.value(QStringLiteral("x")).toInt());
            player.state.y = static_cast<uint16_t>(payload.value(QStringLiteral("y")).toInt());
            player.state.direction = payload.value(QStringLiteral("direction")).toString().toStdString();
            player.state.movement = payload.value(QStringLiteral("movement")).toString().toStdString();
            player.state.valid = true;
            // Usa tiempo local de recepción para timeout/interpolación: el reloj del otro cliente
            // puede tener un desfase distinto aunque el payload incluya su timestamp.
            player.timestamp_ms = static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch());
            remotePlayers_.onPlayerStateUpdate(player);
        } else if (type == QStringLiteral("PLAYER_LEFT")) {
            remotePlayers_.removePlayer(payload.value(QStringLiteral("player_id")).toString().toStdString());
        } else if (type == QStringLiteral("CHAT_MESSAGE")) {
            appendChat(payload);
        } else if (type == QStringLiteral("CHAT_HISTORY")) {
            ui_->chatLog->clear();
            for (const auto& message : payload.value(QStringLiteral("messages")).toArray()) appendChat(message.toObject());
        } else if (type == QStringLiteral("ERROR")) {
            ui_->statusbar->showMessage(payload.value(QStringLiteral("message")).toString(), 7000);
        }
    }

    void updateGame() {
        if (!emulator_.isLoaded() || !adapter_) return;
        const auto state = adapter_->readGameState();
        remotePlayers_.updateLocal(state);
        if (joinedRoom_ && network_.isConnected() && session_.shouldBroadcast(elapsed_.elapsed(), state)) {
            PlayerState local{playerID_.toStdString(), state,
                              static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch())};
            network_.sendPlayerState(QString::fromStdString(session_.serializeStateUpdate(local)));
        }
        const auto now = static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch());
        remotePlayers_.pruneStale(now);
        const auto frame = emulator_.renderFrame(remotePlayers_, state.x, state.y, now);
        if (frame.pixels) {
            const QImage image(reinterpret_cast<const uchar*>(frame.pixels), frame.width, frame.height,
                               static_cast<int>(frame.stride * sizeof(uint32_t)), QImage::Format_RGBX8888);
            gameFrame_->setPixmap(QPixmap::fromImage(image).scaled(gameFrame_->size(), Qt::KeepAspectRatio,
                                                                   Qt::FastTransformation));
        }
    }

    Ui::MainWindow* ui_;
    WebSocketClient network_;
    EmulatorCore emulator_;
    std::unique_ptr<UnboundAdapter> adapter_;
    RemotePlayerLayer remotePlayers_;
    Session session_;
    QElapsedTimer elapsed_;
    QTimer frameTimer_;
    QLineEdit* serverURL_ = nullptr;
    QLineEdit* playerName_ = nullptr;
    QLineEdit* password_ = nullptr;
    QLineEdit* romPath_ = nullptr;
    QLineEdit* roomName_ = nullptr;
    QPushButton* connectButton_ = nullptr;
    QPushButton* registerButton_ = nullptr;
    QPushButton* refreshRoomsButton_ = nullptr;
    QLabel* serverProfileLabel_ = nullptr;
    QListWidget* serverList_ = nullptr;
    QListWidget* rooms_ = nullptr;
    QLabel* gameFrame_ = nullptr;
    QString playerID_;
    bool romLoaded_ = false;
    bool joinedRoom_ = false;
    uint32_t keys_ = 0;
};

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Pokemon Private Worlds");
    QApplication::setOrganizationName("PokemonPrivateWorlds");
    MainWindow window;
    window.show();
    return QApplication::exec();
}
