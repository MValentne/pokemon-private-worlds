#ifndef PPW_CLIENT_APPLICATION_MAIN_WINDOW_H
#define PPW_CLIENT_APPLICATION_MAIN_WINDOW_H

#include <QPainter>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QProcess>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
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
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSet>
#include <QStandardItemModel>
#include <QVersionNumber>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <QStandardPaths>
#include <QSpinBox>
#include <QTimer>
#include <QUrl>

#include <memory>

#include "client/application/controls.h"
#include "client/application/keyboard_nav.h"
#include "client/application/updater.h"

#include "client/rendering/camera.h"
#include "client/rendering/name_labels.h"
#include "client/ui/scene.h"
#include "ui_MainWindow.h"
#include "client/emulator/core.h"
#include "client/application/audio_output.h"
#include "client/application/cable_session.h"
#include "client/application/frame_pacer.h"
#include "client/games/catalog.h"
#include "client/networking/session.h"
#include "client/networking/websocket_client.h"
#include "client/package-manager/verify.h"

namespace {
}

class MainWindow : public QMainWindow {
public:
    // Público para que los tests simulen mensajes del servidor.
    explicit MainWindow(QWidget* parent = nullptr)
        : QMainWindow(parent), ui_(new Ui::MainWindow), network_() {
        ui_->setupUi(this);
        applyTheme();
        confirm = [this](const QString& question) {
            return QMessageBox::question(this, tr("Cable virtual"), question,
                                         QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
        };
        cable_ = new CableSession(this, network_, emulator_, confirm);
        cable_->restartGame = [this]() { restartGame(); };
        buildPages();
        auto* keyboard = new KeyboardNav(this, gameFrame_);
        keyboard->back = [this]() { return escape(); };
        keyboard->activate = [this](QWidget* widget) { return activate(widget); };

        connect(connectButton_, &QPushButton::clicked, this, [this]() { toggleConnection(); });
        connect(registerButton_, &QPushButton::clicked, this, [this]() { showRegisterDialog(); });
        connect(createWorldButton_, &QPushButton::clicked, this, [this]() { createRoom(); });
        connect(refreshRoomsButton_, &QPushButton::clicked, this, [this]() { network_.requestRooms(); });
        connect(editRoomButton_, &QPushButton::clicked, this, [this]() { editSelectedRoom(); });
        connect(deleteRoomButton_, &QPushButton::clicked, this, [this]() { deleteSelectedRoom(); });
        connect(myRooms_, &QListWidget::itemSelectionChanged, this, [this]() { updateRoomActions(); });
        connect(rooms_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) { joinRoom(item); });
        connect(roomName_, &QLineEdit::returnPressed, this, [this]() { createRoom(); });
        connect(chatInput_, &QLineEdit::returnPressed, this, [this]() { sendChat(); });

        connect(&network_, &WebSocketClient::connected, this, [this]() {
            authenticated_ = false;
            ui_->connectionStatus->setText(tr("Comprobando tu cuenta…"));
            connectButton_->setText(tr("Cancelar"));
            registerButton_->setEnabled(false);
            createWorldButton_->setEnabled(false);
            refreshRoomsButton_->setEnabled(false);
            chatInput_->setEnabled(false);
            updateRoomActions();
            updateMenu();
        });
        connect(&network_, &WebSocketClient::disconnected, this, [this]() {
            authenticated_ = false;
            if (authRejectedDisconnect_) {
                ui_->connectionStatus->setText(tr("No se pudo iniciar sesión. Revisa el nombre y la contraseña."));
            } else if (userRequestedDisconnect_) {
                ui_->connectionStatus->setText(tr("Desconectado."));
            } else {
                ui_->connectionStatus->setText(tr("Se cortó la conexión. Reconectando…"));
            }
            authRejectedDisconnect_ = false;
            userRequestedDisconnect_ = false;
            connectButton_->setText(tr("Iniciar sesión"));
            connectButton_->setEnabled(true);
            registerButton_->setEnabled(true);
            createWorldButton_->setEnabled(false);
            refreshRoomsButton_->setEnabled(false);
            chatInput_->setEnabled(false);
            forgetRoom();
            updateRoomActions();
            updateMenu();
        });
        connect(&network_, &WebSocketClient::errorOccurred, this, [this](const QString& message) {
            ui_->statusbar->showMessage(message, 7000);
        });
        connect(&network_, &WebSocketClient::messageReceived, this,
                [this](const QString& type, const QJsonObject& payload) { handleMessage(type, payload); });

        frameTimer_.setTimerType(Qt::PreciseTimer);
        frameTimer_.setInterval(4);
        connect(&frameTimer_, &QTimer::timeout, this, [this]() { updateGame(); });
        frameTimer_.start();
        elapsed_.start();
    }

    // Pregunta de sí o no; las pruebas la sustituyen.
    std::function<bool(const QString&)> confirm;

    // Carga un juego ya verificado. false si no se cargó o el jugador no quiso
    // soltar el cable.
    // La memoria del juego en marcha.
    GameBus& gameMemory() { return emulator_; }

    bool openGame(const QString& path, const QString& savePath, const GameProfile& game) {
        if (!releaseCable(tr("Cargar otra ROM desconecta el cable. ¿Continuar?"))) return false;
        // Cambiar de juego saca de la sala: era de la ROM anterior.
        if (joinedRoom_ && game_ != &game) leaveCurrentRoom();
        if (!emulator_.loadROM(path.toStdString(), savePath.toStdString(), &game.sprites)) {
            QMessageBox::warning(this, tr("No se pudo cargar"),
                                 tr("No se pudo abrir la ROM o su partida guardada está dañada. El archivo de la partida sigue intacto."));
            return false;
        }
        game_ = &game;
        savePath_ = savePath;
        const DirectGame* addresses = directGame(game.id.toStdString());
        remotePlayers_.setBikeStep(game.bikeStepMs);
        emulator_.setMapCheck(addresses ? addresses->callback2 : 0, addresses ? addresses->overworld : 0);
        cable_->setGame(game_, savePath_);
        romPath_->setText(path);
        romLoaded_ = true;
        keys_ = 0;
        camera_ = CameraTracker{};
        adapter_ = std::make_unique<Gen3Adapter>(emulator_, game.memory, game.sha256.toStdString());
        createWorldButton_->setEnabled(authenticated_);
        gameHeading_->setText(game.name);
        refreshRoomItems();
        updateMenu();
        showRomLoaded(game.name);
        return true;
    }

    ~MainWindow() override {
        // El socket avisa su cierre al destruirse, cuando la interfaz ya no está.
        frameTimer_.stop();
        network_.disconnect(this);
        delete ui_;
    }

protected:
    void closeEvent(QCloseEvent* event) override {
        if (!releaseCable(tr("Cerrar la aplicación desconecta el cable. ¿Cerrar?"))) {
            event->ignore();
            return;
        }
        if (!emulator_.closeROM()) {
            QMessageBox::critical(this, tr("No se pudo guardar la partida"),
                                  tr("La partida no se guardó. Comprueba que haya espacio en el disco y permiso para escribir en la carpeta."));
            event->ignore();
            return;
        }
        event->accept();
    }

private:
    void applyTheme() {
        // La misma letra en los tres sistemas.
        QFontDatabase::addApplicationFont(QStringLiteral(":/ui/Lato-Regular.ttf"));
        QFontDatabase::addApplicationFont(QStringLiteral(":/ui/Lato-Bold.ttf"));
        setWindowIcon(QIcon(QStringLiteral(":/ui/emblem-256.png")));
        QFile theme(QStringLiteral(":/ui/theme.qss"));
        if (theme.open(QIODevice::ReadOnly)) setStyleSheet(QString::fromUtf8(theme.readAll()));
        // El paisaje va detrás de todas las pantallas menos la de juego, que
        // se redibuja en cada cuadro y necesita un fondo liso.
        for (int i = 0; i < ui_->pages->count(); ++i) {
            if (ui_->pages->widget(i) != ui_->pageGame) ui_->pages->widget(i)->installEventFilter(this);
        }
    }

    // Panel a la izquierda; el resto de la pantalla deja ver el paisaje.
    QVBoxLayout* addPanel(QWidget* page, int maximumWidth) {
        auto* root = qobject_cast<QVBoxLayout*>(page->layout());
        root->setContentsMargins(0, 0, 0, 0);
        auto* row = new QHBoxLayout;
        auto* panel = new QFrame(page);
        panel->setObjectName(QStringLiteral("panel"));
        panel->setMaximumWidth(maximumWidth);
        row->addWidget(panel, 100);
        row->addStretch(1);
        root->addLayout(row);
        auto* layout = new QVBoxLayout(panel);
        layout->setContentsMargins(20, 16, 20, 16);
        layout->setSpacing(10);
        return layout;
    }

    QHBoxLayout* addHeader(QVBoxLayout* layout, const QString& title, const QString& backName) {
        auto* header = new QHBoxLayout;
        auto* back = new QPushButton(tr("← Menú"), this);
        back->setObjectName(backName);
        back->setProperty("back", true);
        connect(back, &QPushButton::clicked, this, [this]() { showPage(ui_->pageMenu); });
        header->addWidget(back);
        auto* heading = new QLabel(title, this);
        heading->setObjectName(QStringLiteral("heading"));
        lastHeading_ = heading;
        header->addWidget(heading, 1);
        layout->addLayout(header);
        return header;
    }

    // Emblema y nombre del proyecto, para la entrada y el menú.
    void addBrand(QVBoxLayout* layout) {
        auto* row = new QHBoxLayout;
        row->setSpacing(14);
        auto* emblem = new QLabel(this);
        emblem->setObjectName(QStringLiteral("emblem"));
        // 32 px dibujados ×2: un múltiplo entero mantiene los píxeles nítidos.
        emblem->setPixmap(QPixmap(QStringLiteral(":/ui/emblem.png")).scaled(64, 64));
        row->addWidget(emblem);
        auto* name = new QLabel(tr("Pokémon\nPrivate Worlds"), this);
        name->setObjectName(QStringLiteral("brand"));
        row->addWidget(name, 1);
        layout->addLayout(row);
        layout->addSpacing(12);
    }

    QLabel* addHint(QBoxLayout* layout, const QString& text = {}) {
        auto* hint = new QLabel(text, this);
        hint->setObjectName(QStringLiteral("hint"));
        hint->setWordWrap(true);
        layout->addWidget(hint);
        return hint;
    }

    static void setPrimary(QPushButton* button, bool primary) {
        if (button->property("primary").toBool() == primary) return;
        button->setProperty("primary", primary);
        button->style()->unpolish(button);
        button->style()->polish(button);
    }

    QPushButton* addButton(QBoxLayout* layout, const char* name, const QString& text) {
        auto* button = new QPushButton(text, this);
        button->setObjectName(QString::fromLatin1(name));
        layout->addWidget(button);
        return button;
    }

    void buildPages() {
        buildLoginPage();
        buildMenuPage();
        buildRomPage();
        buildRoomsPages();
        buildChatAndGamePages();
        showPage(ui_->pageLogin);
        updateMenu();
    }

    void buildLoginPage() {
        auto* layout = addPanel(ui_->pageLogin, 360);
        addBrand(layout);
        const auto field = [&](const char* name, const QString& label) {
            auto* edit = new QLineEdit(this);
            edit->setObjectName(QString::fromLatin1(name));
            auto* caption = new QLabel(label, this);
            caption->setBuddy(edit);
            auto* group = new QVBoxLayout;
            group->setSpacing(4);
            group->addWidget(caption);
            group->addWidget(edit);
            layout->addLayout(group);
            connect(edit, &QLineEdit::returnPressed, this, [this]() {
                if (!network_.isConnected()) toggleConnection();
            });
            return edit;
        };
        playerName_ = field("playerName", tr("Nombre"));
        password_ = field("password", tr("Contraseña"));
        password_->setEchoMode(QLineEdit::Password);
        layout->addSpacing(6);
        connectButton_ = addButton(layout, "connectButton", tr("Iniciar sesión"));
        setPrimary(connectButton_, true);
        registerButton_ = addButton(layout, "registerButton", tr("Crear cuenta"));
        offlineButton_ = addButton(layout, "offlineButton", tr("Continuar sin sesión"));
        offlineButton_->setProperty("back", true);
        connect(offlineButton_, &QPushButton::clicked, this, [this]() { showPage(ui_->pageMenu); });
        layout->addStretch(1);
    }

    void buildMenuPage() {
        auto* layout = addPanel(ui_->pageMenu, 360);
        addBrand(layout);
        menuNotice_ = addHint(layout);
        menuNotice_->setObjectName(QStringLiteral("menuNotice"));
        menuNotice_->hide();
        updateNotice_ = addHint(layout);
        updateNotice_->setObjectName(QStringLiteral("updateNotice"));
        updateNotice_->setOpenExternalLinks(true);
        updateNotice_->hide();
        updateButton_ = addButton(layout, "updateButton", tr("Actualizar ahora"));
        updateButton_->hide();
        connect(updateButton_, &QPushButton::clicked, this, [this]() { downloadUpdate(); });
        auto* entries = new QVBoxLayout;
        entries->setSpacing(2);
        layout->addLayout(entries);
        const auto entry = [&](const char* name, const QString& text, QWidget* target) {
            auto* button = addButton(entries, name, text);
            button->setProperty("menu", true);
            button->setProperty("primary", false);
            connect(button, &QPushButton::clicked, this, [this, target]() { showPage(target); });
            return button;
        };
        menuPlay_ = entry("menuPlay", tr("Jugar"), ui_->pageGame);
        menuRom_ = entry("menuRom", tr("ROM"), ui_->pageRom);
        menuRooms_ = entry("menuRooms", tr("Salas"), ui_->pageRooms);
        menuMyRooms_ = entry("menuMyRooms", tr("Mis salas"), ui_->pageMyRooms);
        menuChat_ = entry("menuChat", tr("Chat"), ui_->pageChat);
        entry("menuAccount", tr("Cuenta"), ui_->pageLogin);
        auto* controls = addButton(entries, "menuControls", tr("Controles"));
        controls->setProperty("menu", true);
        controls->setProperty("primary", false);
        connect(controls, &QPushButton::clicked, this, [this]() { showControls(); });
        layout->addSpacing(4);
        menuHint_ = addHint(layout);
        layout->addStretch(1);
    }

    void buildRomPage() {
        auto* layout = addPanel(ui_->pageRom, 440);
        addHeader(layout, tr("ROM"), QStringLiteral("backFromRom"));
        addHint(layout, tr("Tus partidas se guardan en este equipo."));
        romPath_ = new QLineEdit(this);
        romPath_->setReadOnly(true);
        romPath_->setPlaceholderText(tr("Ninguna ROM cargada"));
        layout->addWidget(romPath_);
        auto* chooseROM = addButton(layout, "chooseRom", tr("Abrir ROM…"));
        setPrimary(chooseROM, true);
        connect(chooseROM, &QPushButton::clicked, this, [this]() { chooseROMFile(); });
        auto* supported = addButton(layout, "supportedRoms", tr("Ver ROMs soportados"));
        connect(supported, &QPushButton::clicked, this, [this]() { showSupportedGames(); });
        layout->addStretch(1);
    }

    void buildRoomsPages() {
        auto* layout = addPanel(ui_->pageRooms, 560);
        auto* header = addHeader(layout, tr("Salas"), QStringLiteral("backFromRooms"));
        refreshRoomsButton_ = addButton(header, "refreshRooms", tr("Actualizar"));
        refreshRoomsButton_->setEnabled(false);
        auto* hintRow = new QHBoxLayout;
        roomsHint_ = addHint(hintRow);
        hintRow->setStretch(0, 1);
        goToRom_ = addButton(hintRow, "goToRom", tr("Ir a ROM"));
        connect(goToRom_, &QPushButton::clicked, this, [this]() { showPage(ui_->pageRom); });
        layout->addLayout(hintRow);
        rooms_ = new QListWidget(this);
        rooms_->setObjectName(QStringLiteral("rooms"));
        layout->addWidget(rooms_, 1);
        roomsEmpty_ = new QLabel(tr("Todavía no hay salas. Crea la primera."), this);
        roomsEmpty_->setObjectName(QStringLiteral("roomsEmpty"));
        layout->addWidget(roomsEmpty_);
        joinButton_ = addButton(layout, "joinRoom", tr("Entrar a la sala"));
        setPrimary(joinButton_, true);
        connect(joinButton_, &QPushButton::clicked, this, [this]() { joinRoom(rooms_->currentItem()); });
        connect(rooms_, &QListWidget::itemSelectionChanged, this, [this]() { updateMenu(); });
        auto* createRow = new QHBoxLayout;
        roomName_ = new QLineEdit(this);
        roomName_->setPlaceholderText(tr("Nombre de tu sala nueva"));
        createRow->addWidget(roomName_, 1);
        createWorldButton_ = addButton(createRow, "createWorld", tr("Crear sala"));
        createWorldButton_->setEnabled(false);
        layout->addLayout(createRow);

        auto* mine = addPanel(ui_->pageMyRooms, 560);
        addHeader(mine, tr("Mis salas"), QStringLiteral("backFromMyRooms"));
        myRooms_ = new QListWidget(this);
        mine->addWidget(myRooms_, 1);
        myRoomsEmpty_ = new QLabel(tr("Todavía no creaste ninguna sala."), this);
        myRoomsEmpty_->setObjectName(QStringLiteral("myRoomsEmpty"));
        mine->addWidget(myRoomsEmpty_);
        auto* actions = new QHBoxLayout;
        editRoomButton_ = addButton(actions, "editRoom", tr("Editar sala"));
        deleteRoomButton_ = addButton(actions, "deleteRoom", tr("Eliminar sala"));
        deleteRoomButton_->setProperty("danger", true);
        editRoomButton_->setEnabled(false);
        deleteRoomButton_->setEnabled(false);
        mine->addLayout(actions);
    }

    void buildChatAndGamePages() {
        // Un solo chat, que se muda a la pantalla visible: también se ve jugando.
        chatBox_ = new QWidget(this);
        chatBox_->setObjectName(QStringLiteral("chatBox"));
        auto* chat = new QVBoxLayout(chatBox_);
        chat->setContentsMargins(0, 0, 0, 0);
        chatLog_ = new QPlainTextEdit(chatBox_);
        chatLog_->setReadOnly(true);
        chatInput_ = new QLineEdit(chatBox_);
        chatInput_->setObjectName(QStringLiteral("chatInput"));
        chatInput_->setPlaceholderText(tr("Mensaje"));
        chatInput_->setEnabled(false);
        players_ = new QListWidget(chatBox_);
        players_->setObjectName(QStringLiteral("players"));
        // Sin foco: elegir un jugador no le quita el teclado al juego.
        players_->setFocusPolicy(Qt::TabFocus);
        players_->setFixedHeight(130);
        connect(players_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) { showPlayerMenu(item); });
        chat->addWidget(players_);
        chat->addWidget(chatLog_, 1);
        chatScope_ = new QComboBox(chatBox_);
        chatScope_->setObjectName(QStringLiteral("chatScope"));
        chatScope_->setFocusPolicy(Qt::TabFocus);
        chatScope_->addItems({tr("Global"), tr("Sala")});
        chatScope_->setEnabled(false);
        auto* sendRow = new QHBoxLayout;
        sendRow->addWidget(chatScope_);
        sendRow->addWidget(chatInput_, 1);
        chat->addLayout(sendRow);
        chatPanel_ = addPanel(ui_->pageChat, 560);
        addHeader(chatPanel_, tr("Chat"), QStringLiteral("backFromChat"));
        chatPanel_->addWidget(chatBox_, 1);

        auto* layout = qobject_cast<QVBoxLayout*>(ui_->pageGame->layout());
        layout->setContentsMargins(12, 8, 12, 4);
        auto* gameHeader = addHeader(layout, tr("Juego"), QStringLiteral("backFromGame"));
        gameHeading_ = lastHeading_;
        auto* sound = addButton(gameHeader, "soundButton", tr("Sonido: sí"));
        sound->setCheckable(true);
        sound->setChecked(true);
        sound->setFocusPolicy(Qt::TabFocus);
        connect(sound, &QPushButton::toggled, this, [this, sound](bool on) {
            soundOn_ = on;
            sound->setText(on ? tr("Sonido: sí") : tr("Sonido: no"));
            if (!on) audio_.stop();
        });
        auto* controls = addButton(gameHeader, "controlsButton", tr("Controles"));
        controls->setFocusPolicy(Qt::TabFocus);
        connect(controls, &QPushButton::clicked, this, [this]() { showControls(); });
        gameRow_ = new QHBoxLayout;
        layout->addLayout(gameRow_, 1);
        gameFrame_ = new QLabel(tr("Abre una ROM para jugar."), this);
        gameFrame_->setObjectName(QStringLiteral("gameFrame"));
        gameFrame_->setAlignment(Qt::AlignCenter);
        gameFrame_->setFocusPolicy(Qt::StrongFocus);
        gameFrame_->setMinimumSize(400, 266);
        // La imagen escalada no debe fijar el tamaño mínimo de la ventana.
        gameFrame_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        gameFrame_->installEventFilter(this);
        gameRow_->addWidget(gameFrame_, 1);
        // Columna de ancho fijo: lo que aparece en ella (cable, jugadores, chat)
        // no cambia el tamaño del juego.
        auto* side = new QWidget(ui_->pageGame);
        side->setObjectName(QStringLiteral("gameSide"));
        side->setFixedWidth(280);
        gameSide_ = new QVBoxLayout(side);
        gameSide_->setContentsMargins(0, 0, 0, 0);
        gameSide_->addWidget(cable_->bar());
        gameRow_->addWidget(side);
        ui_->pageGame->findChild<QPushButton*>(QStringLiteral("backFromGame"))->setFocusPolicy(Qt::TabFocus);
    }

    void showPage(QWidget* page) {
        if (page != ui_->pageMenu) menuNotice_->hide();
        players_->setVisible(page == ui_->pageGame);
        if (page == ui_->pageGame) gameSide_->addWidget(chatBox_, 1);
        if (page == ui_->pageChat) chatPanel_->addWidget(chatBox_, 1);
        ui_->pages->setCurrentWidget(page);
        ui_->notice->setVisible(page != ui_->pageGame);
        // Cada pantalla empieza con el foco puesto, para seguir sin ratón.
        if (page == ui_->pageLogin) (authenticated_ ? connectButton_ : static_cast<QWidget*>(playerName_))->setFocus();
        if (page == ui_->pageMenu) (romLoaded_ ? menuPlay_ : menuRom_)->setFocus();
        if (page == ui_->pageRom) page->findChild<QPushButton*>(QStringLiteral("chooseRom"))->setFocus();
        if (page == ui_->pageGame) gameFrame_->setFocus();
        if (page == ui_->pageChat) chatInput_->setFocus();
        if (page == ui_->pageRooms) rooms_->setFocus();
        if (page == ui_->pageMyRooms) myRooms_->setFocus();
        if ((page == ui_->pageRooms || page == ui_->pageMyRooms) && network_.isConnected() && authenticated_) {
            network_.requestRooms();
        }
    }

    // Lo que no puede usarse todavía queda deshabilitado en el menú.
    void updateMenu() {
        menuPlay_->setEnabled(romLoaded_);
        setPrimary(menuPlay_, romLoaded_);
        setPrimary(menuRom_, !romLoaded_);
        menuRooms_->setEnabled(authenticated_);
        menuMyRooms_->setEnabled(authenticated_);
        menuChat_->setEnabled(authenticated_);
        QStringList missing;
        if (!authenticated_) missing << tr("Inicia sesión en Cuenta para usar las salas y el chat.");
        if (!romLoaded_) missing << tr("Abre una ROM para jugar.");
        menuHint_->setText(missing.join(QLatin1Char('\n')));

        for (QLineEdit* field : {playerName_, password_}) field->setEnabled(!authenticated_);
        registerButton_->setEnabled(!authenticated_);
        offlineButton_->setText(authenticated_ ? tr("← Menú") : tr("Continuar sin sesión"));

        const auto* selected = rooms_->currentItem();
        const bool mismatched = selected && !canJoin(selected);
        roomsHint_->setText(game_ ? tr("Esa sala usa otra ROM.") : tr("Abre una ROM para crear una sala o entrar."));
        roomsHint_->setVisible(!game_ || mismatched);
        goToRom_->setVisible(!romLoaded_ || mismatched);
        joinButton_->setEnabled(authenticated_ && canJoin(selected));
        if (!mismatched) joinButton_->setText(tr("Entrar a la sala"));
        else if (!selected->data(kKnownRole).toBool()) joinButton_->setText(tr("Juego no compatible"));
        else joinButton_->setText(tr("Necesita %1").arg(selected->data(kGameRole).toString()));
        createWorldButton_->setText(game_ ? tr("Crear sala de %1").arg(game_->name) : tr("Crear sala"));
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Paint && watched->parent() == ui_->pages) {
            auto* page = static_cast<QWidget*>(watched);
            const auto* panel = page->findChild<QFrame*>(QStringLiteral("panel"));
            scene_.paint(page, panel ? panel->geometry().right() + 1 : 0);
        }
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
            if (event->key() == controls_.chatKey() && chatInput_->isEnabled()) {
                chatInput_->setFocus();
                event->accept();
                return;
            }
            const uint32_t key = controls_.gbaMask(event->key());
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
            const uint32_t key = controls_.gbaMask(event->key());
            if (key) {
                keys_ &= ~key;
                emulator_.setKeys(keys_);
                event->accept();
                return;
            }
        }
        QMainWindow::keyReleaseEvent(event);
    }

    // Esc: en el juego sale a los botones y vuelve; en las demás pantallas, al menú.
    bool escape() {
        QWidget* page = ui_->pages->currentWidget();
        if (page == ui_->pageMenu) return false;
        if (page != ui_->pageGame) showPage(ui_->pageMenu);
        else if (focusWidget() == gameFrame_) page->findChild<QPushButton*>(QStringLiteral("backFromGame"))->setFocus();
        else gameFrame_->setFocus();
        return true;
    }

    // Enter sobre una lista hace lo que haría el ratón.
    bool activate(QWidget* widget) {
        if (widget == rooms_) joinRoom(rooms_->currentItem());
        else if (widget == myRooms_) editSelectedRoom();
        else if (widget == players_ && players_->currentItem()) showPlayerMenu(players_->currentItem());
        else return false;
        return true;
    }

    void showControls() {
        ControlsDialog dialog(controls_, this);
        dialog.exec();
        if (ui_->pages->currentWidget() == ui_->pageGame) gameFrame_->setFocus();
    }

    void toggleConnection() {
        if (network_.isConnected()) {
            userRequestedDisconnect_ = true;
            network_.disconnectFromServer();
            return;
        }
        const QUrl url = serverUrl();
        if (!url.isValid()) {
            QMessageBox::warning(this, tr("Dirección inválida"), tr("PPW_SERVER_URL debe ser una dirección ws:// o wss:// válida."));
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
        ui_->connectionStatus->setText(tr("Conectando… La primera vez puede tardar un minuto."));
    }

public:
    // PPW_SERVER_URL sirve para probar contra un servidor local.
    static QUrl serverUrl() {
        const QString configured = qEnvironmentVariable("PPW_SERVER_URL", QStringLiteral("wss://ppw-server-kexs.onrender.com/ws"));
        const QUrl url = QUrl::fromUserInput(configured.trimmed());
        if ((url.scheme() != QStringLiteral("ws") && url.scheme() != QStringLiteral("wss")) || url.host().isEmpty()) {
            return {};
        }
        return url;
    }

private:
    void showRegisterDialog() {
        if (network_.isConnected()) {
            QMessageBox::information(this, tr("Ya tienes la sesión iniciada"),
                                     tr("Ciérrala antes de crear otra cuenta."));
            return;
        }
        const QUrl url = serverUrl();
        if (!url.isValid()) {
            QMessageBox::warning(this, tr("Dirección inválida"), tr("PPW_SERVER_URL debe ser una dirección ws:// o wss:// válida."));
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
        name->setMinimumWidth(260);
        name->setPlaceholderText(tr("De 2 a 24 caracteres"));
        password->setPlaceholderText(tr("8 caracteres o más"));
        confirmation->setPlaceholderText(tr("Repite la contraseña"));
        form->addRow(tr("Nombre"), name);
        form->addRow(tr("Contraseña"), password);
        form->addRow(tr("Confirmar contraseña"), confirmation);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok, &dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Crear cuenta"));
        setPrimary(buttons->button(QDialogButtonBox::Ok), true);
        buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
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
        ui_->connectionStatus->setText(tr("Conectando… La primera vez puede tardar un minuto."));
    }

    void chooseROMFile() {
        const QString path = QFileDialog::getOpenFileName(this, tr("Elegir ROM"), {},
                                                          tr("Archivos GBA (*.gba);;Todos los archivos (*)"));
        if (!path.isEmpty()) loadVerifiedROM(path);
    }

    bool requireProfile() {
        if (!playerName_->text().trimmed().isEmpty()) return true;
        QMessageBox::warning(this, tr("Falta tu nombre"),
                             tr("Escríbelo en Cuenta antes de abrir la ROM: cada nombre tiene su propia partida."));
        return false;
    }

    static QString fileSha256(const QString& path) {
        QFile file(path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) return {};
        return QString::fromLatin1(hash.result().toHex());
    }

    // Sale del catálogo: un juego nuevo aparece aquí sin tocar la pantalla.
    void showSupportedGames() {
        QStringList lines;
        for (const auto& game : gameCatalog()) lines << QStringLiteral("• Pokémon %1 %2").arg(game.name, game.version);
        auto* box = new QMessageBox(QMessageBox::NoIcon, tr("ROMs soportados"), lines.join(QLatin1Char('\n')),
                                    QMessageBox::NoButton, this);
        box->setObjectName(QStringLiteral("supportedRomsList"));
        box->setTextFormat(Qt::PlainText);
        box->setInformativeText(tr("Tiene que ser exactamente esa versión."));
        box->setEscapeButton(box->addButton(tr("Cerrar"), QMessageBox::RejectRole));
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    }

    // Identifica la ROM por su hash exacto y la carga con el perfil del juego.
    void loadVerifiedROM(const QString& path) {
        const GameProfile* game = findGameBySha256(fileSha256(path));
        if (!game) {
            QMessageBox::warning(this, tr("ROM no compatible"),
                                 tr("Este archivo no es ninguno de los ROMs soportados. Mira la lista en «Ver ROMs soportados»."));
            return;
        }
        if (!requireProfile()) return;
        const QString profile = playerName_->text().trimmed();
        const QString saveDirectory = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                                          .filePath(QStringLiteral("saves"));
        if (!QDir().mkpath(saveDirectory)) {
            QMessageBox::warning(this, tr("No se puede guardar"),
                                 tr("No se pudo crear la carpeta de las partidas."));
            return;
        }
        const QByteArray profileHash = QCryptographicHash::hash(
            profile.toUtf8(), QCryptographicHash::Sha256).toHex().left(16);
        const QString savePath = QDir(saveDirectory).filePath(
            QStringLiteral("%1-%2-%3.sav")
                .arg(game->savePrefix, QString::fromLatin1(profileHash), game->sha256.left(12)));
        openGame(path, savePath, *game);
    }

    bool releaseCable(const QString& question) {
        if (cable_->plugged() && !confirm(question)) return false;
        cable_->leave();
        return true;
    }

    void restartGame() {
        cable_->leave();
        if (game_ && openGame(romPath_->text(), savePath_, *game_)) showPage(ui_->pageGame);
    }

    void leaveCurrentRoom() {
        if (network_.isConnected()) network_.leaveRoom();
        forgetRoom();
    }

    void createRoom() {
        if (!romLoaded_ || !authenticated_ || !game_) return;
        network_.createRoom(roomName_->text().trimmed(), game_->id, game_->version, game_->sha256);
    }

    void joinRoom(QListWidgetItem* item) {
        if (!authenticated_ || !item) return;
        if (!canJoin(item)) {
            ui_->statusbar->showMessage(tr("Para entrar carga la ROM de esa sala: %1.").arg(item->data(kGameRole).toString()), 7000);
            return;
        }
        network_.joinRoom(item->data(Qt::UserRole).toString(), game_->sha256);
    }

    void sendChat() {
        const QString text = chatInput_->text().trimmed();
        if (text.isEmpty() || !network_.isConnected()) return;
        network_.sendChat(text, joinedRoom_ && chatScope_->currentIndex() == 1);
        chatInput_->clear();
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
        name->setMinimumWidth(260);
        buttons->button(QDialogButtonBox::Save)->setText(tr("Guardar"));
        setPrimary(buttons->button(QDialogButtonBox::Save), true);
        buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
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
        QMessageBox question(QMessageBox::Question, tr("Eliminar sala"),
                             tr("¿Eliminar la sala «%1»? Los jugadores conectados saldrán de ella.").arg(roomName),
                             QMessageBox::Yes | QMessageBox::No, this);
        question.setDefaultButton(QMessageBox::No);
        question.button(QMessageBox::Yes)->setText(tr("Eliminar"));
        question.button(QMessageBox::No)->setText(tr("Cancelar"));
        if (question.exec() == QMessageBox::Yes) {
            network_.deleteRoom(roomID);
        }
    }

    void appendChat(const QJsonObject& payload) {
        const auto at = static_cast<qint64>(payload.value(QStringLiteral("timestamp_ms")).toDouble());
        QString line = at > 0 ? QDateTime::fromMSecsSinceEpoch(at).toString(QStringLiteral("HH:mm ")) : QString();
        if (payload.value(QStringLiteral("scope")).toString() == QStringLiteral("room")) line += tr("[Sala] ");
        const QString user = payload.value(QStringLiteral("user")).toString();
        // Todo lo que viene de fuera va escapado: es texto, no formato.
        chatLog_->appendHtml(QStringLiteral("<span style=\"white-space: pre-wrap\">%1<b style=\"color:%2\">%3</b>: %4</span>")
            .arg(line.toHtmlEscaped(), nameColor(user), user.toHtmlEscaped(),
                 payload.value(QStringLiteral("text")).toString().toHtmlEscaped()));
    }

    // El mismo nombre tiene siempre el mismo color, en todos los equipos.
    static QString nameColor(const QString& name) {
        static const char* const colors[] = {"#f29f99", "#f2c572", "#9fd98b", "#7fd4cf",
                                             "#8fb8f6", "#c3a6f5", "#f2a3d0", "#d9d97a"};
        uint32_t hash = 2166136261u;
        for (const char byte : name.toLower().toUtf8()) hash = (hash ^ static_cast<uint8_t>(byte)) * 16777619u;
        return QString::fromLatin1(colors[hash % 8]);
    }

    void setRoomChatAvailable(bool available) {
        if (!available) chatScope_->setCurrentIndex(0);
        chatScope_->setEnabled(available);
    }

    // Deja de estar en la sala: lista, avatares y opciones de sala.
    void forgetRoom() {
        joinedRoom_ = false;
        activeRoomID_.clear();
        roomOwner_.clear();
        muted_.clear();
        players_->clear();
        session_.reset();
        remotePlayers_ = RemotePlayerLayer{};
        setRoomChatAvailable(false);
        cable_->roomLost();
    }

    void addPlayer(const QJsonObject& player, bool self = false) {
        const QString id = player.value(QStringLiteral("player_id")).toString();
        removePlayerItem(id);
        const QString name = player.value(QStringLiteral("name")).toString();
        auto* item = new QListWidgetItem(self ? tr("%1 (tú)").arg(name) : name, players_);
        item->setData(Qt::UserRole, id);
    }

    void removePlayerItem(const QString& id) {
        for (int i = players_->count() - 1; i >= 0; --i) {
            if (players_->item(i)->data(Qt::UserRole).toString() == id) delete players_->takeItem(i);
        }
    }

    // Intercambio y combate, solo en juegos probados.
    void showPlayerMenu(QListWidgetItem* item) {
        if (item->data(Qt::UserRole).toString() == playerID_) return;
        auto* menu = new QMenu(this);
        menu->setObjectName(QStringLiteral("playerMenu"));
        menu->setAttribute(Qt::WA_DeleteOnClose);
        const QString peerID = item->data(Qt::UserRole).toString(), peerName = item->text();
        for (const bool battle : {false, true}) {
            QString text = battle ? tr("Combate") : tr("Intercambiar");
            if (!cable_->supported()) text += tr(" (no disponible)");
            else if (cable_->busy()) text += tr(" (ya hay un cable)");
            auto* action = menu->addAction(text);
            action->setEnabled(cable_->supported() && !cable_->busy());
            connect(action, &QAction::triggered, this,
                    [this, peerID, peerName, battle]() { cable_->invite(peerID, peerName, battle); });
        }
        if (!roomOwner_.isEmpty() && roomOwner_.compare(playerName_->text().trimmed(), Qt::CaseInsensitive) == 0) {
            const QString id = item->data(Qt::UserRole).toString();
            const bool muted = muted_.contains(id);
            menu->addSeparator();
            connect(menu->addAction(muted ? tr("Quitar silencio") : tr("Silenciar en la sala")), &QAction::triggered,
                    this, [this, id, muted]() {
                        network_.moderatePlayer(id, muted ? QStringLiteral("unmute") : QStringLiteral("mute"));
                    });
            connect(menu->addAction(tr("Expulsar de la sala")), &QAction::triggered, this,
                    [this, id]() { network_.moderatePlayer(id, QStringLiteral("kick")); });
        }
        menu->popup(players_->viewport()->mapToGlobal(players_->visualItemRect(item).bottomLeft()));
        // La primera opción queda señalada: Enter la elige sin ratón.
        for (QAction* action : menu->actions()) {
            if (action->isEnabled() && !action->isSeparator()) {
                menu->setActiveAction(action);
                break;
            }
        }
    }

    static QString selectedRoom(const QListWidget* list) {
        const auto* item = list->currentItem();
        return item ? item->data(Qt::UserRole).toString() : QString();
    }

    static void selectRoom(QListWidget* list, const QString& id) {
        for (int i = 0; !id.isEmpty() && i < list->count(); ++i) {
            if (list->item(i)->data(Qt::UserRole).toString() == id) list->setCurrentRow(i);
        }
    }

    static constexpr int kGameRole = Qt::UserRole + 5;
    static constexpr int kHashRole = Qt::UserRole + 6;
    static constexpr int kKnownRole = Qt::UserRole + 7;
    static constexpr int kLabelRole = Qt::UserRole + 8;

    bool canJoin(const QListWidgetItem* item) const {
        return item && romLoaded_ && game_ &&
               item->data(kHashRole).toString().compare(game_->sha256, Qt::CaseInsensitive) == 0;
    }

    static QIcon gameBadge(const QColor& color) {
        QPixmap badge(12, 12);
        badge.fill(color);
        return QIcon(badge);
    }

    void addRoomItem(QListWidget* list, const QJsonObject& room) {
        const QString name = room.value(QStringLiteral("name")).toString();
        const QString owner = room.value(QStringLiteral("owner_name")).toString();
        const QString hash = room.value(QStringLiteral("result_sha256")).toString();
        // El hash manda: el nombre del paquete lo declara quien creó la sala.
        const GameProfile* game = findGameBySha256(hash);
        const QString label = game ? QStringLiteral("%1 %2").arg(game->name, game->version)
                                   : tr("ROM desconocida (%1)").arg(room.value(QStringLiteral("package_id")).toString());
        auto* item = new QListWidgetItem(gameBadge(game ? game->color : QColor(QStringLiteral("#8d7590"))), QString(), list);
        item->setData(Qt::UserRole, room.value(QStringLiteral("id")).toString());
        item->setData(Qt::UserRole + 1, name);
        item->setData(Qt::UserRole + 2, owner);
        item->setData(Qt::UserRole + 3, room.value(QStringLiteral("players")).toInt());
        item->setData(Qt::UserRole + 4, room.value(QStringLiteral("max_players")).toInt());
        item->setData(kGameRole, game ? game->name : label);
        item->setData(kHashRole, hash);
        item->setData(kKnownRole, game != nullptr);
        item->setData(kLabelRole, label);
        describeRoom(item);
        if (!owner.isEmpty()) item->setToolTip(tr("Sala de %1").arg(owner));
    }

    // Segunda línea: el juego de la sala y si sirve la ROM cargada.
    void describeRoom(QListWidgetItem* item) {
        item->setText(QStringLiteral("%1  (%2/%3)\n%4%5")
                          .arg(item->data(Qt::UserRole + 1).toString())
                          .arg(item->data(Qt::UserRole + 3).toInt())
                          .arg(item->data(Qt::UserRole + 4).toInt())
                          .arg(item->data(kLabelRole).toString(),
                               item->listWidget() == rooms_ && canJoin(item) ? tr(", puedes entrar") : QString()));
    }

    void refreshRoomItems() {
        for (QListWidget* list : {rooms_, myRooms_}) {
            for (int i = 0; i < list->count(); ++i) describeRoom(list->item(i));
        }
    }

public:
    // Consulta el último release; se llama solo desde la aplicación, no en tests.
    void checkForUpdates() {
        auto* manager = &updates_;
        QNetworkRequest request(QUrl(QStringLiteral(
            "https://api.github.com/repos/MValentne/pokemon-private-worlds/releases/latest")));
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("ppw-client"));
        auto* reply = manager->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            if (reply->error() == QNetworkReply::NoError) {
                const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
                showLatestVersion(release.value(QStringLiteral("tag_name")).toString(), findUpdateAsset(release));
            }
            reply->deleteLater();
        });
    }

    void showLatestVersion(const QString& tag, const UpdateAsset& asset = {}) {
        const QString latest = tag.startsWith(QLatin1Char('v')) ? tag.mid(1) : tag;
        if (QVersionNumber::fromString(latest) <= QVersionNumber::fromString(QCoreApplication::applicationVersion())) return;
        updateNotice_->setText(tr("Hay una versión nueva (%1): <a style=\"color:#e98a86\" href=\"%2\">descargar</a>")
                                   .arg(latest.toHtmlEscaped(), QStringLiteral(
                                       "https://github.com/MValentne/pokemon-private-worlds/releases/latest")));
        updateNotice_->show();
        update_ = asset;
        updateButton_->setVisible(asset.valid() && canSelfUpdate());
    }

private:
    void downloadUpdate() {
        updateButton_->setEnabled(false);
        updateButton_->setText(tr("Descargando…"));
        QNetworkRequest request(update_.url);
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("ppw-client"));
        auto* reply = updates_.get(request);
        connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 done, qint64 total) {
            if (total > 0) updateButton_->setText(tr("Descargando… %1 %").arg(done * 100 / total));
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError || !installUpdate(reply->readAll())) {
                updateButton_->setEnabled(true);
                updateButton_->setText(tr("Actualizar ahora"));
                QMessageBox::warning(this, tr("No se pudo actualizar"),
                                     tr("La descarga falló. Tu versión actual sigue igual."));
            }
        });
    }

    // Las partidas y los controles viven aparte: actualizar no los toca.
    bool installUpdate(const QByteArray& data) {
        const QString appImage = qEnvironmentVariable("APPIMAGE");
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        const QString target = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                                   .filePath(update_.name);
#else
        const QString target = appImage;
#endif
        if (!writeUpdate(data, update_, target)) return false;
#if defined(Q_OS_MACOS)
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
        close();
#else
        // Cerrar primero guarda la partida; si el jugador se arrepiente, no se reinicia.
        if (close()) {
#if defined(Q_OS_WIN)
            QProcess::startDetached(target, {QStringLiteral("/SILENT"), QStringLiteral("/CLOSEAPPLICATIONS"),
                                             QStringLiteral("/RELAUNCH")});
#else
            QProcess::startDetached(target, {});
#endif
        }
#endif
        updateButton_->setText(tr("Actualizado: vuelve a abrir la aplicación"));
        return true;
    }

public:

    // Público para los tests, que no tienen una ROM que cargar.
    void showRomLoaded(const QString& name) {
        showPage(ui_->pageMenu);
        menuNotice_->setText(tr("ROM cargada: %1").arg(name));
        menuNotice_->show();
    }

    // Público para que los tests simulen mensajes del servidor.
    void handleMessage(const QString& type, const QJsonObject& payload) {
        if (type == QStringLiteral("AUTHENTICATED")) {
            authenticated_ = true;
            connectButton_->setText(tr("Desconectar"));
            playerName_->setText(payload.value(QStringLiteral("player_name")).toString());
            playerID_ = payload.value(QStringLiteral("player_id")).toString();
            roomName_->setText(tr("Sala de %1").arg(playerName_->text()));
            ui_->connectionStatus->setText(tr("Sesión iniciada como %1").arg(playerName_->text()));
            createWorldButton_->setEnabled(romLoaded_ && authenticated_);
            refreshRoomsButton_->setEnabled(true);
            chatInput_->setEnabled(true);
            updateRoomActions();
            updateMenu();
            if (ui_->pages->currentWidget() == ui_->pageLogin) showPage(ui_->pageMenu);
        } else if (type == QStringLiteral("SERVER_LIST")) {
            const QString selected = selectedRoom(rooms_), selectedMine = selectedRoom(myRooms_);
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
            selectRoom(rooms_, selected);
            selectRoom(myRooms_, selectedMine);
            updateRoomActions();
            roomsEmpty_->setVisible(rooms_->count() == 0);
            myRoomsEmpty_->setVisible(myRooms_->count() == 0);
            updateMenu();
        } else if (type == QStringLiteral("ROOM_CREATED")) {
            const auto room = payload.value(QStringLiteral("room")).toObject();
            if (game_) network_.joinRoom(room.value(QStringLiteral("id")).toString(), game_->sha256);
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_UPDATED")) {
            ui_->statusbar->showMessage(tr("Sala actualizada."), 5000);
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_LIST_CHANGED")) {
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_DELETED")) {
            const QString deletedID = payload.value(QStringLiteral("room_id")).toString();
            if (activeRoomID_ == deletedID) {
                forgetRoom();
                ui_->connectionStatus->setText(tr("La sala en la que estabas fue eliminada."));
            }
            ui_->statusbar->showMessage(tr("Sala eliminada."), 5000);
            network_.requestRooms();
        } else if (type == QStringLiteral("ROOM_JOINED")) {
            joinedRoom_ = true;
            activeRoomID_ = payload.value(QStringLiteral("room_id")).toString();
            session_.reset();
            players_->clear();
            muted_.clear();
            roomOwner_ = payload.value(QStringLiteral("owner_name")).toString();
            setRoomChatAvailable(true);
            addPlayer(QJsonObject{{"player_id", playerID_}, {"name", playerName_->text()}}, true);
            for (const auto& player : payload.value(QStringLiteral("players")).toArray()) addPlayer(player.toObject());
            showPage(ui_->pageGame);
            // Una sala recién creada todavía no está en la lista.
            QString roomName;
            for (int i = 0; i < rooms_->count(); ++i) {
                if (rooms_->item(i)->data(Qt::UserRole).toString() == activeRoomID_) {
                    roomName = rooms_->item(i)->data(Qt::UserRole + 1).toString();
                }
            }
            ui_->statusbar->showMessage(roomName.isEmpty() ? tr("Entraste a la sala.")
                                                           : tr("Entraste a %1.").arg(roomName), 5000);
        } else if (type == QStringLiteral("PLAYER_JOINED")) {
            session_.reset();
            addPlayer(payload);
            chatLog_->appendPlainText(tr("%1 entró a la sala").arg(payload.value(QStringLiteral("name")).toString()));
        } else if (type == QStringLiteral("PLAYER_MODERATED")) {
            const QString id = payload.value(QStringLiteral("player_id")).toString();
            const QString action = payload.value(QStringLiteral("action")).toString();
            const QString name = payload.value(QStringLiteral("name")).toString();
            if (action == QStringLiteral("mute")) muted_.insert(id);
            else muted_.remove(id);
            const QString text = action == QStringLiteral("mute") ? tr("%1 fue silenciado en la sala")
                : action == QStringLiteral("unmute") ? tr("%1 ya puede escribir en la sala")
                                                     : tr("%1 fue expulsado de la sala");
            chatLog_->appendPlainText(text.arg(name));
        } else if (type == QStringLiteral("ROOM_KICKED")) {
            forgetRoom();
            showPage(ui_->pageMenu);
            menuNotice_->setText(tr("El dueño te expulsó de la sala."));
            menuNotice_->show();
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
            player.state.look = static_cast<uint16_t>(payload.value(QStringLiteral("look")).toInt());
            player.state.valid = true;
            // Usa tiempo local de recepción para timeout/interpolación: el reloj del otro cliente
            // puede tener un desfase distinto aunque el payload incluya su timestamp.
            player.timestamp_ms = static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch());
            remotePlayers_.onPlayerStateUpdate(player);
        } else if (type == QStringLiteral("PLAYER_LEFT")) {
            remotePlayers_.removePlayer(payload.value(QStringLiteral("player_id")).toString().toStdString());
            removePlayerItem(payload.value(QStringLiteral("player_id")).toString());
            chatLog_->appendPlainText(tr("%1 salió de la sala").arg(payload.value(QStringLiteral("name")).toString()));
        } else if (type == QStringLiteral("CHAT_MESSAGE")) {
            appendChat(payload);
        } else if (type == QStringLiteral("CHAT_HISTORY")) {
            chatLog_->clear();
            for (const auto& message : payload.value(QStringLiteral("messages")).toArray()) appendChat(message.toObject());
        } else if (type.startsWith(QStringLiteral("LINK_"))) {
            cable_->handle(type, payload);
        } else if (type == QStringLiteral("ERROR")) {
            const QString code = payload.value(QStringLiteral("code")).toString();
            const QString message = code == QStringLiteral("room_name_taken")
                ? tr("Ya hay una sala con ese nombre.")
                : payload.value(QStringLiteral("message")).toString();
            ui_->statusbar->showMessage(message, 7000);
            cable_->serverError(code);
            if (!authenticated_ && network_.isConnected()) {
                authRejectedDisconnect_ = true;
                connectButton_->setText(tr("Cerrando…"));
                connectButton_->setEnabled(false);
                ui_->connectionStatus->setText(tr("El servidor no aceptó tus datos."));
                registerButton_->setEnabled(true);
                createWorldButton_->setEnabled(false);
                refreshRoomsButton_->setEnabled(false);
                chatInput_->setEnabled(false);
            }
        }
    }

private:
    void updateGame() {
        if (!emulator_.isLoaded() || !adapter_) return;
        // Primero avanza el juego: estado, gráfico del jugador e imagen quedan
        // del mismo frame.
        const int frames = pacer_.due(elapsed_.elapsed());
        if (frames == 0) return;
        bool advanced = false;
        for (int i = 0; i < frames && emulator_.stepFrame(); ++i) {
            advanced = true;
            cable_->gameFrame();
            const auto samples = emulator_.readAudio(AudioOutput::kRate);
            if (soundOn_) audio_.push(samples);
        }
        cable_->afterFrame(advanced);
        if (!advanced) return; // esperando al otro jugador
        auto state = adapter_->readGameState();
        const auto pose = emulator_.localPose(state);
        if (pose) {
            if (!pose->direction.empty()) state.direction = pose->direction;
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
            QPixmap scaled = QPixmap::fromImage(image).scaled(gameFrame_->contentsRect().size(), Qt::KeepAspectRatio,
                                                              Qt::FastTransformation);
            auto labels = SpriteOverlay::nameLabels(remotePlayers_, camera.first, camera.second, now,
                                                    frame.width, frame.height);
            // El propio solo cuando el personaje está en pantalla (no en combates).
            if (joinedRoom_ && pose) {
                labels.push_back(SpriteOverlay::localNameLabel(playerName_->text().trimmed().toStdString(),
                                                               frame.width, frame.height));
            }
            // Los nombres van por encima de la imagen: fuera los tapados.
            const bool onMap = emulator_.onMap();
            labels.erase(std::remove_if(labels.begin(), labels.end(), [&](const NameLabel& label) {
                return !onMap || emulator_.coveredByUI(label.x, label.y - 1);
            }), labels.end());
            QPainter painter(&scaled);
            paintNameLabels(painter, labels, static_cast<double>(scaled.width()) / frame.width);
            painter.end();
            gameFrame_->setPixmap(scaled);
        }
    }

    Ui::MainWindow* ui_;
    WebSocketClient network_;
    EmulatorCore emulator_;
    std::unique_ptr<Gen3Adapter> adapter_;
    const GameProfile* game_ = nullptr;
    QLabel* gameHeading_ = nullptr;
    QLabel* lastHeading_ = nullptr;
    RemotePlayerLayer remotePlayers_;
    CameraTracker camera_;
    Session session_;
    QElapsedTimer elapsed_;
    QTimer frameTimer_;
    QWidget* chatBox_ = nullptr;
    QPlainTextEdit* chatLog_ = nullptr;
    QLineEdit* chatInput_ = nullptr;
    QHBoxLayout* gameRow_ = nullptr;
    QVBoxLayout* gameSide_ = nullptr;
    Controls controls_;
    QNetworkAccessManager updates_;
    UpdateAsset update_;
    QPushButton* updateButton_ = nullptr;
    QPushButton* createWorldButton_ = nullptr;
    QPushButton* offlineButton_ = nullptr;
    QPushButton* goToRom_ = nullptr;
    QPushButton* joinButton_ = nullptr;
    QLabel* menuHint_ = nullptr;
    QLabel* roomsHint_ = nullptr;
    QLabel* roomsEmpty_ = nullptr;
    Scene scene_;
    QVBoxLayout* chatPanel_ = nullptr;
    QLabel* myRoomsEmpty_ = nullptr;
    QPushButton* menuRom_ = nullptr;
    QPushButton* menuPlay_ = nullptr;
    QPushButton* menuRooms_ = nullptr;
    QPushButton* menuMyRooms_ = nullptr;
    QPushButton* menuChat_ = nullptr;
    QLineEdit* playerName_ = nullptr;
    QLineEdit* password_ = nullptr;
    QLineEdit* romPath_ = nullptr;
    QListWidget* players_ = nullptr;
    QLabel* menuNotice_ = nullptr;
    QLabel* updateNotice_ = nullptr;
    QComboBox* chatScope_ = nullptr;
    AudioOutput audio_;
    CableSession* cable_ = nullptr;
    QString savePath_;
    FramePacer pacer_;
    bool soundOn_ = true;
    QString roomOwner_;
    QSet<QString> muted_;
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

#endif // PPW_CLIENT_APPLICATION_MAIN_WINDOW_H
