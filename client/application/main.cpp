#include <QPainter>
#include <QApplication>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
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
#include <QStandardPaths>
#include <QSpinBox>
#include <QTimer>
#include <QUrl>

#include <memory>

#include <mgba/internal/gba/input.h>

#include "client/rendering/camera.h"
#include "client/rendering/name_labels.h"
#include "ui_MainWindow.h"
#include "client/emulator/core.h"
#include "client/networking/session.h"
#include "client/networking/websocket_client.h"
#include "client/package-manager/patch.h"
#include "client/package-manager/verify.h"

namespace {
constexpr auto kBaseSHA256 = "3d0c79f1627022e18765766f6cb5ea067f6b5bf7dca115552189ad65a5c3a8ac";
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
        auto* prepareROM = new QPushButton(tr("Preparar ROM…"), this);
        prepareROM->setToolTip(tr("Genera la ROM verificada a partir de tu ROM base y tu parche .ups. No modifica los originales."));
        romRow->addWidget(prepareROM);
        ui_->serversLayout->insertLayout(1, romRow);

        roomName_ = new QLineEdit(this);
        roomName_->setPlaceholderText(tr("Nombre de sala"));
        ui_->serversLayout->insertWidget(2, roomName_);
        refreshRoomsButton_ = new QPushButton(tr("Actualizar salas"), this);
        refreshRoomsButton_->setEnabled(false);
        ui_->serversLayout->insertWidget(3, refreshRoomsButton_);
        rooms_ = new QListWidget(this);
        ui_->serversLayout->insertWidget(4, rooms_, 1);

        ui_->settingsHint->setText(tr("Tus salas creadas aparecen aquí. Puedes cambiar su nombre y cupo o eliminarlas; las salas de otros jugadores son solo para entrar."));
        myRooms_ = new QListWidget(this);
        editRoomButton_ = new QPushButton(tr("Editar sala"), this);
        deleteRoomButton_ = new QPushButton(tr("Eliminar sala"), this);
        editRoomButton_->setEnabled(false);
        deleteRoomButton_->setEnabled(false);
        auto* roomActions = new QHBoxLayout;
        roomActions->addWidget(editRoomButton_);
        roomActions->addWidget(deleteRoomButton_);
        ui_->settingsLayout->addWidget(myRooms_, 1);
        ui_->settingsLayout->addLayout(roomActions);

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
        connect(chooseROM, &QPushButton::clicked, this, [this]() { chooseROMFile(); });
        connect(prepareROM, &QPushButton::clicked, this, [this]() { prepareROMFile(); });
        connect(ui_->createWorldButton, &QPushButton::clicked, this, [this]() { createRoom(); });
        connect(refreshRoomsButton_, &QPushButton::clicked, this, [this]() { network_.requestRooms(); });
        connect(editRoomButton_, &QPushButton::clicked, this, [this]() { editSelectedRoom(); });
        connect(deleteRoomButton_, &QPushButton::clicked, this, [this]() { deleteSelectedRoom(); });
        connect(myRooms_, &QListWidget::itemSelectionChanged, this, [this]() { updateRoomActions(); });
        connect(rooms_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) { joinRoom(item); });
        connect(ui_->tabs, &QTabWidget::currentChanged, this, [this](int) {
            if (ui_->tabs->currentWidget() == ui_->tabServers && network_.isConnected()) {
                network_.requestRooms();
            }
        });
        connect(ui_->chatInput, &QLineEdit::returnPressed, this, [this]() { sendChat(); });

        connect(&network_, &WebSocketClient::connected, this, [this]() {
            authenticated_ = false;
            ui_->connectionStatus->setText(tr("Conexión abierta; verificando credenciales…"));
            connectButton_->setText(tr("Cancelar"));
            registerButton_->setEnabled(false);
            ui_->createWorldButton->setEnabled(false);
            refreshRoomsButton_->setEnabled(false);
            ui_->chatInput->setEnabled(false);
            updateRoomActions();
        });
        connect(&network_, &WebSocketClient::disconnected, this, [this]() {
            authenticated_ = false;
            if (authRejectedDisconnect_) {
                ui_->connectionStatus->setText(tr("Sesión no iniciada. Revisa el nombre y la contraseña."));
            } else if (userRequestedDisconnect_) {
                ui_->connectionStatus->setText(tr("Desconectado."));
            } else {
                ui_->connectionStatus->setText(tr("Conexión interrumpida; intentando reconectar…"));
            }
            authRejectedDisconnect_ = false;
            userRequestedDisconnect_ = false;
            connectButton_->setText(tr("Iniciar sesión"));
            connectButton_->setEnabled(true);
            registerButton_->setEnabled(true);
            ui_->createWorldButton->setEnabled(false);
            refreshRoomsButton_->setEnabled(false);
            ui_->chatInput->setEnabled(false);
            joinedRoom_ = false;
            updateRoomActions();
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
            userRequestedDisconnect_ = true;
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
        if (!path.isEmpty()) loadVerifiedROM(path);
    }

    bool requireProfile() {
        if (!playerName_->text().trimmed().isEmpty()) return true;
        QMessageBox::warning(this, tr("Falta el perfil"),
                             tr("Escribe tu nombre de jugador antes de abrir el juego para mantener un guardado independiente."));
        return false;
    }

    void prepareROMFile() {
        if (!requireProfile()) return;
        const QString basePath = QFileDialog::getOpenFileName(this, tr("Elegir tu ROM base (sin parchear)"), {},
                                                              tr("Archivos GBA (*.gba);;Todos los archivos (*)"));
        if (basePath.isEmpty()) return;
        const QString patchPath = QFileDialog::getOpenFileName(this, tr("Elegir tu parche de Unbound"),
                                                               QFileInfo(basePath).absolutePath(),
                                                               tr("Parches UPS (*.ups);;Todos los archivos (*)"));
        if (patchPath.isEmpty()) return;

        const QDir romDirectory(QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                                    .filePath(QStringLiteral("roms")));
        if (!romDirectory.mkpath(QStringLiteral("."))) {
            QMessageBox::warning(this, tr("No se pudo preparar la ROM"),
                                 tr("No se pudo crear la carpeta local para la ROM. Revisa los permisos."));
            return;
        }
        const QString outPath = romDirectory.filePath(
            QStringLiteral("unbound-%1.gba").arg(QString::fromLatin1(kResultSHA256).left(12)));
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const PatchStatus status = applyUPSPatch(basePath, patchPath, outPath, kBaseSHA256, kResultSHA256);
        QApplication::restoreOverrideCursor();
        if (status != PatchStatus::Ok) {
            QMessageBox::warning(this, tr("No se pudo preparar la ROM"), patchErrorMessage(status));
            return;
        }
        loadVerifiedROM(outPath);
    }

    static QString patchErrorMessage(PatchStatus status) {
        switch (status) {
        case PatchStatus::BaseUnreadable: return tr("No se pudo leer la ROM base. Revisa que el archivo exista y sea una ROM GBA.");
        case PatchStatus::BaseMismatch: return tr("La ROM base no es la que requiere Unbound %1 (SHA-256 distinto). Elige la copia original sin parchear.").arg(kPackageVersion);
        case PatchStatus::PatchUnreadable: return tr("No se pudo leer el parche.");
        case PatchStatus::UnsupportedFormat: return tr("Formato de parche no soportado: se requiere un archivo .ups.");
        case PatchStatus::CorruptPatch: return tr("El parche está dañado o no corresponde a esta ROM base. Vuelve a obtenerlo.");
        case PatchStatus::ResultMismatch: return tr("El parche se aplicó, pero el resultado no es Unbound %1. Revisa la versión del parche.").arg(kPackageVersion);
        case PatchStatus::WriteFailed: return tr("No se pudo guardar la ROM preparada. Revisa permisos y espacio disponible.");
        case PatchStatus::Ok: break;
        }
        return {};
    }

    void loadVerifiedROM(const QString& path) {
        PackageVerifier verifier;
        if (!verifier.matches(path.toStdString(), kResultSHA256)) {
            QMessageBox::warning(this, tr("SHA-256 incorrecto"),
                                 tr("La ROM no coincide con el SHA-256 del paquete Unbound %1. La emulación y el ingreso a salas quedan bloqueados.").arg(kPackageVersion));
            return;
        }
        if (!requireProfile()) return;
        const QString profile = playerName_->text().trimmed();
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
        ui_->createWorldButton->setEnabled(authenticated_);
        ui_->statusbar->showMessage(tr("ROM verificada: SHA-256 coincide con el paquete Unbound %1.").arg(kPackageVersion), 5000);
    }

    void createRoom() {
        if (!romLoaded_ || !authenticated_) return;
        network_.createRoom(roomName_->text().trimmed(), QString::fromLatin1(kResultSHA256));
    }

    void joinRoom(QListWidgetItem* item) {
        if (!authenticated_ || !romLoaded_ || !item) return;
        network_.joinRoom(item->data(Qt::UserRole).toString(), QString::fromLatin1(kResultSHA256));
    }

    void sendChat() {
        const QString text = ui_->chatInput->text().trimmed();
        if (text.isEmpty() || !network_.isConnected()) return;
        network_.sendChat(text);
        ui_->chatInput->clear();
    }

    void updateRoomActions() {
        const auto* item = myRooms_->currentItem();
        const bool isOwner = item && item->data(Qt::UserRole + 2).toString().compare(
            playerName_->text().trimmed(), Qt::CaseInsensitive) == 0;
        editRoomButton_->setEnabled(authenticated_ && isOwner);
        deleteRoomButton_->setEnabled(authenticated_ && isOwner);
    }

    void editSelectedRoom() {
        auto* item = myRooms_->currentItem();
        if (!item || !editRoomButton_->isEnabled()) return;
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Editar sala"));
        auto* form = new QFormLayout(&dialog);
        auto* name = new QLineEdit(item->data(Qt::UserRole + 1).toString(), &dialog);
        auto* capacity = new QSpinBox(&dialog);
        capacity->setRange(item->data(Qt::UserRole + 3).toInt(), 32);
        capacity->setValue(item->data(Qt::UserRole + 4).toInt());
        form->addRow(tr("Nombre de la sala"), name);
        form->addRow(tr("Máximo de jugadores"), capacity);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save, &dialog);
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
            if (name->text().trimmed().isEmpty()) {
                QMessageBox::warning(&dialog, tr("Nombre inválido"), tr("El nombre de la sala no puede quedar vacío."));
                return;
            }
            dialog.accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() == QDialog::Accepted) {
            network_.editRoom(item->data(Qt::UserRole).toString(), name->text().trimmed(), capacity->value());
        }
    }

    void deleteSelectedRoom() {
        auto* item = myRooms_->currentItem();
        if (!item || !deleteRoomButton_->isEnabled()) return;
        const QString roomID = item->data(Qt::UserRole).toString();
        const QString roomName = item->data(Qt::UserRole + 1).toString();
        if (QMessageBox::question(this, tr("Eliminar sala"),
                                  tr("¿Eliminar la sala «%1»? Los jugadores conectados saldrán de ella.").arg(roomName),
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
            network_.deleteRoom(roomID);
        }
    }

    void appendChat(const QJsonObject& payload) {
        ui_->chatLog->appendPlainText(QStringLiteral("%1: %2")
            .arg(payload.value(QStringLiteral("user")).toString(), payload.value(QStringLiteral("text")).toString()));
    }

    void addRoomItem(QListWidget* list, const QJsonObject& room) {
        const QString name = room.value(QStringLiteral("name")).toString();
        const QString owner = room.value(QStringLiteral("owner_name")).toString();
        auto* item = new QListWidgetItem(QStringLiteral("%1  (%2/%3)")
            .arg(name)
            .arg(room.value(QStringLiteral("players")).toInt())
            .arg(room.value(QStringLiteral("max_players")).toInt()), list);
        item->setData(Qt::UserRole, room.value(QStringLiteral("id")).toString());
        item->setData(Qt::UserRole + 1, name);
        item->setData(Qt::UserRole + 2, owner);
        item->setData(Qt::UserRole + 3, room.value(QStringLiteral("players")).toInt());
        item->setData(Qt::UserRole + 4, room.value(QStringLiteral("max_players")).toInt());
        if (!owner.isEmpty()) item->setToolTip(tr("Sala de %1").arg(owner));
    }

    void handleMessage(const QString& type, const QJsonObject& payload) {
        if (type == QStringLiteral("AUTHENTICATED")) {
            authenticated_ = true;
            connectButton_->setText(tr("Desconectar"));
            playerName_->setText(payload.value(QStringLiteral("player_name")).toString());
            playerID_ = payload.value(QStringLiteral("player_id")).toString();
            roomName_->setText(tr("Sala de %1").arg(playerName_->text()));
            ui_->connectionStatus->setText(tr("Sesión iniciada como %1").arg(playerName_->text()));
            ui_->createWorldButton->setEnabled(romLoaded_ && authenticated_);
            refreshRoomsButton_->setEnabled(true);
            ui_->chatInput->setEnabled(true);
            updateRoomActions();
        } else if (type == QStringLiteral("SERVER_LIST")) {
            rooms_->clear();
            myRooms_->clear();
            const auto rooms = payload.value(QStringLiteral("rooms")).toArray();
            for (const auto& value : rooms) {
                const auto room = value.toObject();
                const QString owner = room.value(QStringLiteral("owner_name")).toString();
                addRoomItem(rooms_, room);
                if (owner.compare(playerName_->text().trimmed(), Qt::CaseInsensitive) == 0) {
                    addRoomItem(myRooms_, room);
                }
            }
            updateRoomActions();
        } else if (type == QStringLiteral("ROOM_CREATED")) {
            const auto room = payload.value(QStringLiteral("room")).toObject();
            network_.joinRoom(room.value(QStringLiteral("id")).toString(), QString::fromLatin1(kResultSHA256));
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_UPDATED")) {
            ui_->statusbar->showMessage(tr("Sala actualizada."), 5000);
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_LIST_CHANGED")) {
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_DELETED")) {
            const QString deletedID = payload.value(QStringLiteral("room_id")).toString();
            if (activeRoomID_ == deletedID) {
                activeRoomID_.clear();
                joinedRoom_ = false;
                session_.reset();
                remotePlayers_ = RemotePlayerLayer{};
                ui_->connectionStatus->setText(tr("La sala en la que estabas fue eliminada."));
            }
            ui_->statusbar->showMessage(tr("Sala eliminada."), 5000);
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_JOINED")) {
            joinedRoom_ = true;
            activeRoomID_ = payload.value(QStringLiteral("room_id")).toString();
            session_.reset();
            ui_->tabs->setCurrentWidget(ui_->tabChat);
            ui_->statusbar->showMessage(tr("Entraste a la sala %1").arg(payload.value(QStringLiteral("room_id")).toString()), 5000);
        } else if (type == QStringLiteral("PLAYER_JOINED")) {
            session_.reset();
        } else if (type == QStringLiteral("PLAYER_STATE_UPDATE")) {
            PlayerState player;
            player.player_id = payload.value(QStringLiteral("player_id")).toString().toStdString();
            player.name = payload.value(QStringLiteral("player_name")).toString().toStdString();
            player.state.map_id = static_cast<uint32_t>(payload.value(QStringLiteral("map_id")).toInt());
            player.state.x = static_cast<uint16_t>(payload.value(QStringLiteral("x")).toInt());
            player.state.y = static_cast<uint16_t>(payload.value(QStringLiteral("y")).toInt());
            player.state.direction = payload.value(QStringLiteral("direction")).toString().toStdString();
            player.state.movement = payload.value(QStringLiteral("movement")).toString().toStdString();
            const QString gender = payload.value(QStringLiteral("gender")).toString().trimmed();
            player.state.gender = gender.isEmpty() ? "unknown" : gender.toStdString();
            const QString avatarMode = payload.value(QStringLiteral("avatar_mode")).toString().trimmed();
            player.state.avatar_mode = avatarMode.isEmpty() ? "walk" : avatarMode.toStdString();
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
            const QString code = payload.value(QStringLiteral("code")).toString();
            const QString message = code == QStringLiteral("room_name_taken")
                ? tr("Ya existe una sala con ese nombre en este servidor.")
                : payload.value(QStringLiteral("message")).toString();
            ui_->statusbar->showMessage(message, 7000);
            if (!authenticated_ && network_.isConnected()) {
                authRejectedDisconnect_ = true;
                connectButton_->setText(tr("Cerrando sesión…"));
                connectButton_->setEnabled(false);
                ui_->connectionStatus->setText(tr("Autenticación rechazada; cerrando la conexión."));
                registerButton_->setEnabled(true);
                ui_->createWorldButton->setEnabled(false);
                refreshRoomsButton_->setEnabled(false);
                ui_->chatInput->setEnabled(false);
            }
        }
    }

    void updateGame() {
        if (!emulator_.isLoaded() || !adapter_) return;
        // Primero avanza el juego: estado, gráfico del jugador e imagen quedan
        // del mismo frame.
        emulator_.stepFrame();
        auto state = adapter_->readGameState();
        const auto pose = emulator_.localPose(state.gender);
        if (pose) {
            state.direction = pose->direction;
            state.avatar_mode = pose->mode;
        }
        const auto now = static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch());
        remotePlayers_.updateLocal(state);
        if (joinedRoom_ && network_.isConnected() && session_.shouldBroadcast(elapsed_.elapsed(), state, 50)) {
            PlayerState local{playerID_.toStdString(), state,
                              static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch())};
            network_.sendPlayerState(QString::fromStdString(session_.serializeStateUpdate(local)));
        }
        remotePlayers_.pruneStale(now);
        const auto scroll = emulator_.mapScroll();
        const auto camera = camera_.update(state, scroll.first, scroll.second);
        const auto frame = emulator_.composeFrame(remotePlayers_, camera.first, camera.second, now,
                                                  state.gender, state.direction);
        if (frame.pixels) {
            const QImage image(reinterpret_cast<const uchar*>(frame.pixels), frame.width, frame.height,
                               static_cast<int>(frame.stride * sizeof(uint32_t)), QImage::Format_RGBX8888);
            QPixmap scaled = QPixmap::fromImage(image).scaled(gameFrame_->size(), Qt::KeepAspectRatio,
                                                              Qt::FastTransformation);
            auto labels = SpriteOverlay::nameLabels(remotePlayers_, camera.first, camera.second, now,
                                                    frame.width, frame.height);
            // El propio solo cuando el personaje está en pantalla (no en combates).
            if (joinedRoom_ && pose) {
                labels.push_back(SpriteOverlay::localNameLabel(playerName_->text().trimmed().toStdString(),
                                                               frame.width, frame.height));
            }
            QPainter painter(&scaled);
            paintNameLabels(painter, labels, static_cast<double>(scaled.width()) / frame.width);
            painter.end();
            gameFrame_->setPixmap(scaled);
        }
    }

    Ui::MainWindow* ui_;
    WebSocketClient network_;
    EmulatorCore emulator_;
    std::unique_ptr<UnboundAdapter> adapter_;
    RemotePlayerLayer remotePlayers_;
    CameraTracker camera_;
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
    QPushButton* editRoomButton_ = nullptr;
    QPushButton* deleteRoomButton_ = nullptr;
    QListWidget* rooms_ = nullptr;
    QListWidget* myRooms_ = nullptr;
    QLabel* gameFrame_ = nullptr;
    QString playerID_;
    QString activeRoomID_;
    bool romLoaded_ = false;
    bool authenticated_ = false;
    bool joinedRoom_ = false;
    bool authRejectedDisconnect_ = false;
    bool userRequestedDisconnect_ = false;
    uint32_t keys_ = 0;
};

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Pokemon Private Worlds");
    MainWindow window;
    window.show();
    return QApplication::exec();
}
