#include <QtTest/QtTest>
#include <QComboBox>
#include <QDateTime>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSet>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QPushButton>
#include <QStackedWidget>

#include <QFile>
#include <QMessageBox>
#include <QRegularExpression>
#include <QTemporaryDir>

#include "client/application/main_window.h"

namespace {

// Servidor de mentira: guarda lo que el cliente envía.
struct FakeServer {
    QWebSocketServer server{"ui cable", QWebSocketServer::NonSecureMode};
    QList<QJsonObject> received;

    FakeServer() {
        server.listen(QHostAddress::LocalHost);
        QObject::connect(&server, &QWebSocketServer::newConnection, &server, [this]() {
            QWebSocket* peer = server.nextPendingConnection();
            QObject::connect(peer, &QWebSocket::textMessageReceived, peer, [this](const QString& text) {
                received.append(QJsonDocument::fromJson(text.toUtf8()).object());
            });
        });
        qputenv("PPW_SERVER_URL", server.serverUrl().toString().toUtf8());
    }
    QList<QJsonObject> of(const QString& type) const {
        QList<QJsonObject> found;
        for (const auto& message : received) {
            if (message["type"].toString() == type) found << message["payload"].toObject();
        }
        return found;
    }
};

// Jugador con sesión, en una sala con Misty y con una ROM homebrew cargada como
// si fuera el juego indicado.
struct CableSetup {
    GameProfile game; // la ventana guarda un puntero: se destruye después de ella
    QTemporaryDir dir;
    FakeServer server;
    MainWindow window;
    QString rom, save;

    explicit CableSetup(const char* gameID = "pokemon_emerald", bool link = true) : game(*findGameById(gameID)) {
        game.link = link;
        rom = dir.path() + "/homebrew.gba";
        save = dir.path() + "/partida.sav";
        QByteArray bytes(4096, 0);
        bytes[0] = char(0xEA);
        bytes[3] = char(0xEA);
        bytes[0xB2] = char(0x96);
        write(rom, bytes);
        write(save, QByteArray(131072, char(0xFF)));
        window.findChild<QLineEdit*>("playerName")->setText("Ash");
        window.findChild<QLineEdit*>("password")->setText("password123");
        window.findChild<QPushButton*>("connectButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!server.of("LOGIN").isEmpty(), 3000);
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        window.openGame(rom, save, game);
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}, {"players", QJsonArray{
            QJsonObject{{"player_id", "2"}, {"name", "Misty"}}}}});
        window.show();
    }
    static void write(const QString& path, const QByteArray& data) {
        QFile file(path);
        file.open(QIODevice::WriteOnly);
        file.write(data);
    }
    QStringList menu() {
        auto* list = window.findChild<QListWidget*>("players");
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(1)).center());
        auto* popup = window.findChild<QMenu*>("playerMenu");
        QStringList out;
        for (const auto* action : popup->actions()) {
            if (!action->isSeparator()) out << action->text() + (action->isEnabled() ? "" : " [no]");
        }
        popup->close();
        delete popup;
        return out;
    }
    void chooseTrade() { choose(0); }
    void chooseBattle() { choose(1); }
    void choose(int index) {
        auto* list = window.findChild<QListWidget*>("players");
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(1)).center());
        auto* popup = window.findChild<QMenu*>("playerMenu");
        popup->actions().at(index)->trigger();
        popup->close();
        delete popup;
    }
    bool barShown() { return !window.findChild<QWidget*>("cableBar")->isHidden(); }
    QString status() { return window.findChild<QLabel*>("cableStatus")->text(); }
    QPushButton* button(const char* name) { return window.findChild<QPushButton*>(name); }
    void open(int id) {
        window.handleMessage("LINK_OPENED", QJsonObject{{"peer_id", "2"}, {"peer_name", "Misty"}, {"id", id}});
    }
    // Deja el cable conectado como invitado.
    void connectAsGuest() {
        open(1);
        window.handleMessage("LINK_DATA", QJsonObject{{"delay", 4}});
    }
};

} // namespace

class UiTest : public QObject {
    Q_OBJECT

private:
    static QString page(const MainWindow& window) {
        const auto* pages = window.findChild<QStackedWidget*>("pages");
        return pages ? pages->currentWidget()->objectName() : QString();
    }
    static QPushButton* button(const MainWindow& window, const char* name) {
        return window.findChild<QPushButton*>(name);
    }
    static bool chatIsOn(const MainWindow& window, const char* pageName) {
        const auto* chat = window.findChild<QWidget*>("chatBox");
        return chat && window.findChild<QWidget*>(pageName)->isAncestorOf(chat);
    }

private slots:
    // Los controles se guardan en disco: nunca en la carpeta real.
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void TestOfflineNavigationThroughMenus() {
        MainWindow window;
        QCOMPARE(page(window), QString("pageLogin"));
        button(window, "offlineButton")->click();
        QCOMPARE(page(window), QString("pageMenu"));
        // Sin ROM no se juega; sin sesión no hay salas ni chat.
        for (const char* name : {"menuPlay", "menuRooms", "menuMyRooms", "menuChat"}) {
            QVERIFY2(!button(window, name)->isEnabled(), name);
        }
        button(window, "menuRom")->click();
        QCOMPARE(page(window), QString("pageRom"));
        button(window, "backFromRom")->click();
        QCOMPARE(page(window), QString("pageMenu"));
        button(window, "menuAccount")->click();
        QCOMPARE(page(window), QString("pageLogin"));
    }

    void TestTheSupportedRomsAreListedOnDemand() {
        MainWindow window;
        window.show();
        button(window, "offlineButton")->click();
        button(window, "menuRom")->click();
        const auto named = [](const QString& text) {
            for (const auto& game : gameCatalog()) {
                if (text.contains(game.name)) return true;
            }
            return false;
        };
        // La pantalla no los enumera: la lista crece con cada juego nuevo.
        for (const auto* label : window.findChild<QWidget*>("pageRom")->findChildren<QLabel*>()) {
            QVERIFY2(!named(label->text()), qPrintable(label->text()));
        }
        button(window, "supportedRoms")->click();
        auto* box = window.findChild<QMessageBox*>("supportedRomsList");
        QVERIFY(box && box->isVisible());
        for (const auto& game : gameCatalog()) {
            QVERIFY2(box->text().contains(game.name + ' ' + game.version), qPrintable(box->text()));
        }
        QTest::keyClick(box, Qt::Key_Escape);
        QTRY_VERIFY(!window.findChild<QMessageBox*>("supportedRomsList"));
    }

    void TestSessionOpensTheMenuAndRoomsOpenTheGame() {
        MainWindow window;
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        QCOMPARE(page(window), QString("pageMenu"));
        for (const char* name : {"menuRooms", "menuMyRooms", "menuChat"}) {
            QVERIFY2(button(window, name)->isEnabled(), name);
        }
        button(window, "menuMyRooms")->click();
        QCOMPARE(page(window), QString("pageMyRooms"));
        button(window, "backFromMyRooms")->click();
        button(window, "menuRooms")->click();
        QCOMPARE(page(window), QString("pageRooms"));

        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        QCOMPARE(page(window), QString("pageGame"));
        QVERIFY(chatIsOn(window, "pageGame")); // el chat se ve mientras juegas

        button(window, "backFromGame")->click();
        button(window, "menuChat")->click();
        QCOMPARE(page(window), QString("pageChat"));
        QVERIFY(chatIsOn(window, "pageChat"));
    }

    void TestFormsStayNarrowAndEnterSubmitsTheLogin() {
        qputenv("PPW_SERVER_URL", "ws://127.0.0.1:1/ws");
        MainWindow window;
        window.resize(1200, 700);
        window.show();
        QApplication::processEvents();
        QVERIFY(button(window, "connectButton")->width() <= 420);

        window.findChild<QLineEdit*>("playerName")->setText("Ash");
        auto* password = window.findChild<QLineEdit*>("password");
        password->setText("password123");
        QTest::keyClick(password, Qt::Key_Return);
        QVERIFY(window.findChild<QLabel*>("connectionStatus")->text().contains("Conectando"));
    }

    void TestAccountFieldsAreLockedDuringASession() {
        MainWindow window;
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        for (const char* name : {"playerName", "password"}) {
            QVERIFY2(!window.findChild<QLineEdit*>(name)->isEnabled(), name);
        }
        QVERIFY(!button(window, "registerButton")->isEnabled());
        QCOMPARE(button(window, "offlineButton")->text(), QString("← Menú"));
    }

    void TestRoomsExplainWhatIsMissing() {
        MainWindow window;
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        button(window, "menuRooms")->click();
        window.handleMessage("SERVER_LIST", QJsonObject{{"rooms", QJsonArray{}}});
        QVERIFY(!window.findChild<QLabel*>("roomsEmpty")->isHidden());

        window.handleMessage("SERVER_LIST", QJsonObject{{"rooms", QJsonArray{QJsonObject{
            {"id", "r1"}, {"name", "Sala"}, {"owner_name", "Misty"}, {"players", 1}, {"max_players", 8}}}}});
        QVERIFY(window.findChild<QLabel*>("roomsEmpty")->isHidden());
        window.findChild<QListWidget*>("rooms")->setCurrentRow(0);
        QVERIFY(!button(window, "joinRoom")->isEnabled()); // falta la ROM
        // Una actualización de la lista conserva la sala elegida.
        window.handleMessage("SERVER_LIST", QJsonObject{{"rooms", QJsonArray{
            QJsonObject{{"id", "r0"}, {"name", "Otra"}}, QJsonObject{{"id", "r1"}, {"name", "Sala"}}}}});
        const auto* list = window.findChild<QListWidget*>("rooms");
        QVERIFY(list->currentItem() != nullptr);
        QCOMPARE(list->currentItem()->data(Qt::UserRole).toString(), QString("r1"));
        button(window, "goToRom")->click();
        QCOMPARE(page(window), QString("pageRom"));
    }

    void TestKeyboardReturnsToTheGameAfterChatting() {
        MainWindow window;
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        auto* game = window.findChild<QLabel*>("gameFrame");
        auto* chat = window.findChild<QLineEdit*>("chatInput");
        QTRY_VERIFY(game->hasFocus());

        QTest::keyClick(game, Qt::Key_T); // la tecla de abrir el chat
        QVERIFY(chat->hasFocus());
        QVERIFY(chat->text().isEmpty());
        QTest::keyClick(chat, Qt::Key_Escape);
        QVERIFY(game->hasFocus());

        chat->setFocus();
        QTest::keyClick(chat, Qt::Key_Return); // enviar deja seguir escribiendo
        QVERIFY(chat->hasFocus());
        // Jugando, las flechas son del juego: no saltan a ningún botón.
        QTest::keyClick(chat, Qt::Key_Escape);
        QTest::keyClick(game, Qt::Key_Up);
        QVERIFY(game->hasFocus());
    }

    // Recorrido completo sin ratón: flechas, Enter y Esc.
    void TestEverythingWorksWithTheKeyboard() {
        MainWindow window;
        window.resize(1000, 700);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        const auto focused = [&]() { return window.focusWidget()->objectName(); };
        const auto press = [&](int key) { QTest::keyClick(window.focusWidget(), Qt::Key(key)); };

        QCOMPARE(focused(), QString("playerName"));
        press(Qt::Key_Down);
        QCOMPARE(focused(), QString("password"));
        press(Qt::Key_Down);
        QCOMPARE(focused(), QString("connectButton"));
        press(Qt::Key_Down);
        QCOMPARE(focused(), QString("registerButton"));
        press(Qt::Key_Down);
        QCOMPARE(focused(), QString("offlineButton"));
        press(Qt::Key_Return); // continuar sin sesión
        QCOMPARE(focused(), QString("menuRom"));
        press(Qt::Key_Down); // Salas y Chat están apagados: salta a Cuenta
        QCOMPARE(focused(), QString("menuAccount"));
        press(Qt::Key_Up);
        press(Qt::Key_Return);
        QCOMPARE(focused(), QString("chooseRom"));
        press(Qt::Key_Up); // la ruta de la ROM, que se puede copiar
        press(Qt::Key_Up);
        QCOMPARE(focused(), QString("backFromRom"));
        press(Qt::Key_Escape);
        QCOMPARE(focused(), QString("menuRom"));

        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        window.handleMessage("PLAYER_JOINED", QJsonObject{{"player_id", "2"}, {"name", "Misty"}});
        QTest::qWait(50);
        QCOMPARE(focused(), QString("gameFrame"));
        press(Qt::Key_Escape); // del juego a los botones
        QCOMPARE(focused(), QString("backFromGame"));
        press(Qt::Key_Right);
        QCOMPARE(focused(), QString("soundButton"));
        press(Qt::Key_Right);
        QCOMPARE(focused(), QString("controlsButton"));
        press(Qt::Key_Down);
        QCOMPARE(focused(), QString("players"));
        auto* players = window.findChild<QListWidget*>("players");
        press(Qt::Key_Down); // de «tú» a Misty
        QCOMPARE(players->currentItem()->text(), QString("Misty"));
        press(Qt::Key_Return); // menú del jugador
        auto* menu = window.findChild<QMenu*>("playerMenu");
        QVERIFY(menu && menu->isVisible());
        menu->close();
        press(Qt::Key_Escape);
        QCOMPARE(focused(), QString("gameFrame"));
        press(Qt::Key_Escape);
        press(Qt::Key_Return); // ← Menú
        QVERIFY(focused().startsWith("menu"));
    }

    void TestControlsCanBeRebound() {
        Controls controls;
        controls.restoreDefaults();
        ControlsDialog dialog(controls, nullptr);
        dialog.show();
        auto* a = dialog.findChild<QPushButton*>("key_a");
        a->click();
        QTest::keyClick(a, Qt::Key_X); // la de B: se intercambian
        QCOMPARE(a->text(), QString("X"));
        QCOMPARE(dialog.findChild<QPushButton*>("key_b")->text(), QString("Z"));
        QCOMPARE(Controls().gbaMask(Qt::Key_X), 1u << GBA_KEY_A); // quedó guardado
        a->click();
        QTest::keyClick(a, Qt::Key_Escape); // cancela sin cerrar
        QCOMPARE(a->text(), QString("X"));
        QVERIFY(dialog.isVisible());
        controls.restoreDefaults();
    }

    void TestTheGameKeepsItsSizeWhileTheSideColumnChanges() {
        MainWindow window;
        window.resize(1000, 700);
        window.show();
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        auto* game = window.findChild<QLabel*>("gameFrame");
        QTest::qWait(50);
        const QRect before = game->geometry();
        window.findChild<QFrame*>("cableBar")->show();
        window.findChild<QLabel*>("cableStatus")->setText(QString("Se cortó el cable con Misty. ").repeated(6));
        window.handleMessage("PLAYER_JOINED", QJsonObject{{"player_id", "2"}, {"name", "Misty"}});
        window.findChild<QLineEdit*>("chatInput")->setFocus();
        QTest::qWait(50);
        QCOMPARE(game->geometry(), before);
    }

    void TestChatNamesAreColouredAndEscaped() {
        MainWindow window;
        window.handleMessage("CHAT_MESSAGE", QJsonObject{{"user", "<i>Ash"}, {"text", "a  <b>b"}});
        auto* log = window.findChild<QPlainTextEdit*>();
        QVERIFY(log->toPlainText().contains("<i>Ash: a  <b>b"));
        QVERIFY(log->document()->toHtml().contains("color:"));
    }

    void TestAnUpdateIsOnlyWrittenWhenItsHashMatches() {
        const QByteArray data("paquete nuevo");
        const QString url = "https://github.com/MValentne/pokemon-private-worlds/releases/download/v9/x";
        QJsonObject asset{{"name", updatePackageName()}, {"browser_download_url", url},
                          {"digest", "sha256:" + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())}};
        const auto found = findUpdateAsset(QJsonObject{{"assets", QJsonArray{asset}}});
        QVERIFY(found.valid());
        asset["browser_download_url"] = "https://example.com/x";
        QVERIFY(!findUpdateAsset(QJsonObject{{"assets", QJsonArray{asset}}}).valid());

        QTemporaryDir dir;
        const QString path = dir.filePath("app");
        QFile old(path);
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write("viejo");
        old.close();
        QVERIFY(!writeUpdate("otra cosa", found, path));
        QVERIFY(old.open(QIODevice::ReadOnly));
        QCOMPARE(old.readAll(), QByteArray("viejo"));
        old.close();
        QVERIFY(writeUpdate(data, found, path));
        QVERIFY(old.open(QIODevice::ReadOnly));
        QCOMPARE(old.readAll(), data);
    }

    void TestGameScreenIsCompact() {
        MainWindow window;
        window.show();
        auto* notice = window.findChild<QLabel*>("notice");
        QVERIFY(!notice->isHidden());
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        QVERIFY(notice->isHidden());
        QVERIFY2(window.minimumSizeHint().width() <= 800, "debe caber en una pantalla chica");
        QVERIFY(window.minimumSizeHint().height() <= 600);
    }

    void TestThemeResourcesAreBundled() {
        MainWindow window;
        QVERIFY(!window.windowIcon().isNull());
        QVERIFY(!window.styleSheet().isEmpty());
        QVERIFY(QFontDatabase::families().contains("Lato"));
        QVERIFY(!window.findChild<QLabel*>("emblem")->pixmap().isNull());
    }

    void TestTheNextStepIsHighlighted() {
        MainWindow window;
        // Sin ROM, lo siguiente es cargarla; "Jugar" todavía no sirve.
        QVERIFY(button(window, "menuRom")->property("primary").toBool());
        QVERIFY(!button(window, "menuPlay")->property("primary").toBool());
    }

    void TestSceneryIsVisibleBesideThePanelButNeverBehindTheGame() {
        MainWindow window;
        window.resize(960, 640);
        window.show();
        QApplication::processEvents();
        const auto colors = [&](QWidget* area) {
            const QImage image = area->grab().toImage();
            QSet<QRgb> seen;
            for (int y = 0; y < image.height(); y += 4) seen.insert(image.pixel(image.width() - 3, y));
            return seen.size();
        };
        QVERIFY(colors(window.findChild<QWidget*>("pageLogin")) >= 4);

        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        QApplication::processEvents();
        QVERIFY(colors(window.findChild<QWidget*>("pageGame")) <= 2);
    }

    void TestChatFillsItsOwnScreenAndStaysNarrowInGame() {
        MainWindow window;
        window.resize(1100, 700);
        window.show();
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        button(window, "menuChat")->click();
        QApplication::processEvents();
        QVERIFY(window.findChild<QWidget*>("chatBox")->width() > 450);
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        QApplication::processEvents();
        QVERIFY(window.findChild<QWidget*>("chatBox")->width() <= 320);
    }

    void TestOpeningAScreenFocusesItsMainControl() {
        MainWindow window;
        window.show();
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        button(window, "menuChat")->click();
        QCOMPARE(window.focusWidget()->objectName(), QString("chatInput"));
        button(window, "backFromChat")->click();
        button(window, "menuRooms")->click();
        QCOMPARE(window.focusWidget()->objectName(), QString("rooms"));
    }

    void TestTheMoonIsNotCroppedByThePanel() {
        // Luna en x=113..159 del dibujo de 272: entra completa en el área libre.
        for (const QSize& area : {QSize(400, 580), QSize(600, 580), QSize(1560, 930)}) {
            const int scale = Scene::scaleFor(QSize(272, 160), area);
            const int left = Scene::offsetFor(272 * scale, area.width());
            QVERIFY(left <= 0 && left + 272 * scale >= area.width());
            QVERIFY(left + 113 * scale >= 0);
            QVERIFY(left + 159 * scale <= area.width());
        }
    }

    void TestEveryRoomSaysWhichGameItBelongsTo() {
        MainWindow window;
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        button(window, "menuRooms")->click();
        const auto room = [](const QString& id, const QString& package, const QString& hash) {
            return QJsonObject{{"id", id}, {"name", id}, {"package_id", package}, {"package_version", "9"},
                               {"result_sha256", hash}, {"players", 0}, {"max_players", 8}};
        };
        window.handleMessage("SERVER_LIST", QJsonObject{{"rooms", QJsonArray{
            room("hoenn", "pokemon_emerald", "a9dec84dfe7f62ab2220bafaef7479da0929d066ece16a6885f6226db19085af"),
            room("borrius", "pokemon_unbound", "7aa25bbf568f7cfcf6ee1cf2e9e6ff637350b3d0705c2375cabb6baa7d9739f7"),
            room("otra", "pokemon_crystal", QString(64, 'c'))}}});
        auto* list = window.findChild<QListWidget*>("rooms");
        QVERIFY(list->item(0)->text().contains("Emerald"));
        QVERIFY(list->item(1)->text().contains("Unbound"));
        QVERIFY(list->item(2)->text().contains("pokemon_crystal"));
        QVERIFY(!list->item(0)->icon().isNull());

        // Sin esa ROM cargada no se entra, y el botón dice cuál hace falta.
        list->setCurrentRow(0);
        QVERIFY(!button(window, "joinRoom")->isEnabled());
        QVERIFY(button(window, "joinRoom")->text().contains("Emerald"));
        list->setCurrentRow(2);
        QVERIFY(button(window, "joinRoom")->text().contains("no compatible"));
    }

    void TestClosingAConnectedWindowDoesNotTouchItsDestroyedInterface() {
        QWebSocketServer server("test", QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        qputenv("PPW_SERVER_URL", server.serverUrl().toString().toUtf8());
        auto window = std::make_unique<MainWindow>();
        window->findChild<QLineEdit*>("playerName")->setText("Ash");
        window->findChild<QLineEdit*>("password")->setText("password123");
        button(*window, "connectButton")->click();
        auto* status = window->findChild<QLabel*>("connectionStatus");
        QTRY_VERIFY(status->text().contains("Comprobando"));
        window.reset(); // antes: uso de memoria liberada en el aviso de desconexión
        QTest::qWait(50);
    }

    void TestTheServerIsRenderUnlessTheEnvironmentSaysOtherwise() {
        qunsetenv("PPW_SERVER_URL");
        QCOMPARE(MainWindow::serverUrl(), QUrl("wss://ppw-server-kexs.onrender.com/ws"));
        qputenv("PPW_SERVER_URL", "ws://127.0.0.1:8080/ws");
        QCOMPARE(MainWindow::serverUrl(), QUrl("ws://127.0.0.1:8080/ws"));
        qputenv("PPW_SERVER_URL", "http://no-es-websocket");
        QVERIFY(!MainWindow::serverUrl().isValid());
        MainWindow window;
        QVERIFY(!window.findChild<QLineEdit*>("serverUrl"));
    }

    void TestLoadingARomReturnsToTheMenuWithANotice() {
        MainWindow window;
        button(window, "menuRom")->click();
        window.showRomLoaded("Pokémon Unbound");
        QCOMPARE(page(window), QString("pageMenu"));
        auto* notice = window.findChild<QLabel*>("menuNotice");
        QCOMPARE(notice->text(), QString("ROM cargada: Pokémon Unbound"));
        QVERIFY(!notice->isHidden());
        button(window, "menuAccount")->click();
        QVERIFY(notice->isHidden());
    }

    void TestTheRoomListsEveryPlayerAndAnnouncesComingsAndGoings() {
        MainWindow window;
        window.show();
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}, {"players", QJsonArray{
            QJsonObject{{"player_id", "2"}, {"name", "Misty"}}}}});
        auto* list = window.findChild<QListWidget*>("players");
        const auto names = [&] {
            QStringList out;
            for (int i = 0; i < list->count(); ++i) out << list->item(i)->text();
            return out;
        };
        QVERIFY(list->isVisible());
        QCOMPARE(names(), QStringList({"Ash (tú)", "Misty"}));

        window.handleMessage("PLAYER_JOINED", QJsonObject{{"player_id", "3"}, {"name", "Brock"}});
        QCOMPARE(names(), QStringList({"Ash (tú)", "Misty", "Brock"}));
        window.handleMessage("PLAYER_LEFT", QJsonObject{{"player_id", "2"}, {"name", "Misty"}});
        QCOMPARE(names(), QStringList({"Ash (tú)", "Brock"}));
        const QString log = window.findChild<QPlainTextEdit*>()->toPlainText();
        QVERIFY(log.contains("Brock entró a la sala"));
        QVERIFY(log.contains("Misty salió de la sala"));

        window.handleMessage("ROOM_DELETED", QJsonObject{{"room_id", "r1"}});
        QCOMPARE(list->count(), 0);
        button(window, "backFromGame")->click();
        button(window, "menuChat")->click();
        QVERIFY(!list->isVisible()); // la lista solo acompaña al juego
    }

    void TestClickingAPlayerOffersTradeAndBattle() {
        MainWindow window;
        window.show();
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}, {"players", QJsonArray{
            QJsonObject{{"player_id", "2"}, {"name", "Misty"}}}}});
        auto* list = window.findChild<QListWidget*>("players");
        const auto click = [&](int row) {
            QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(row)).center());
        };
        click(0); // sobre uno mismo no hay nada que ofrecer
        QVERIFY(!window.findChild<QMenu*>("playerMenu"));
        click(1);
        auto* menu = window.findChild<QMenu*>("playerMenu");
        QVERIFY(menu);
        QStringList labels;
        for (const auto* action : menu->actions()) {
            labels << action->text();
            QVERIFY(!action->isEnabled());
        }
        QCOMPARE(labels, QStringList({"Intercambiar (no disponible)", "Combate (no disponible)"}));
        menu->close();
    }

    void TestTradeIsOfferedOnlyForTestedGames() {
        for (const char* id : {"pokemon_emerald", "pokemon_unbound", "pokemon_radical_red"}) {
            CableSetup s(id);
            QCOMPARE(s.menu(), QStringList({"Intercambiar", "Combate"}));
        }
        CableSetup s("pokemon_emerald", false);
        QCOMPARE(s.menu(), QStringList({"Intercambiar (no disponible) [no]", "Combate (no disponible) [no]"}));
    }

    void TestInvitingWaitsAndCanBeCancelled() {
        CableSetup s;
        QVERIFY(!s.barShown());
        s.chooseTrade();
        QTRY_COMPARE(s.server.of("LINK_INVITE").size(), 1);
        QCOMPARE(s.server.of("LINK_INVITE")[0]["player_id"].toString(), QString("2"));
        QVERIFY(s.barShown());
        QVERIFY(s.status().contains("Esperando a Misty"));
        QCOMPARE(s.menu(), QStringList({"Intercambiar (ya hay un cable) [no]", "Combate (ya hay un cable) [no]"}));
        s.button("cableButton")->click();
        QTRY_COMPARE(s.server.of("LINK_CLOSE").size(), 1);
        QVERIFY(!s.barShown());

        // Si el servidor no acepta la invitación, la barra se quita.
        s.chooseTrade();
        s.window.handleMessage("ERROR", QJsonObject{{"code", "link_busy"}, {"message", "ocupado"}});
        QVERIFY(!s.barShown());
        s.chooseTrade();
        s.window.handleMessage("LINK_CLOSED", QJsonObject{{"reason", "rejected"}});
        QVERIFY(s.status().contains("no aceptó"));
    }

    void TestAnInvitationCanBeAcceptedOrRejected() {
        CableSetup s;
        const QJsonObject invitation{{"player_id", "2"}, {"name", "Misty"}};
        for (const bool accept : {false, true}) {
            s.window.handleMessage("LINK_INVITATION", invitation);
            const QPointer<QMessageBox> box = s.window.findChild<QMessageBox*>("linkInvitation");
            QVERIFY(box && box->isVisible());
            QVERIFY(box->text().contains("Misty quiere conectar el cable"));
            for (auto* button : box->buttons()) {
                if (button->text() == (accept ? "Aceptar" : "Rechazar")) { button->click(); break; }
            }
            QTRY_COMPARE(s.server.of("LINK_RESPOND").size(), accept ? 2 : 1);
            QCOMPARE(s.server.of("LINK_RESPOND").last()["accept"].toBool(), accept);
            QTRY_VERIFY(box.isNull());
        }

        CableSetup other("pokemon_emerald", false);
        other.window.handleMessage("LINK_INVITATION", invitation);
        QVERIFY(!other.window.findChild<QMessageBox*>("linkInvitation"));
        QTRY_COMPARE(other.server.of("LINK_RESPOND").size(), 1);
        QVERIFY(!other.server.of("LINK_RESPOND")[0]["accept"].toBool());
    }

    void TestTheInviterMeasuresAgreesTheDelayAndBacksUp() {
        CableSetup s;
        s.chooseTrade();
        s.open(0);
        QVERIFY(s.status().contains("Midiendo"));
        QCOMPARE(QDir(s.dir.path()).entryList({"partida.sav.cable.*"}).size(), 1);
        for (int i = 1; i <= 5; ++i) {
            QTRY_COMPARE(s.server.of("LINK_PING").size(), i);
            s.window.handleMessage("LINK_PONG", s.server.of("LINK_PING").last());
        }
        QTRY_COMPARE(s.server.of("LINK_DATA").size(), 1);
        QVERIFY(s.status().contains("Cable conectado con Misty"));
        // El retraso sale de la latencia que se muestra.
        const auto shown = QRegularExpression("(\\d+) ms").match(s.status());
        QVERIFY2(shown.hasMatch(), qPrintable(s.status()));
        QCOMPARE(s.server.of("LINK_DATA")[0]["delay"].toInt(), linkDelayFrames(shown.captured(1).toInt()));
        QCOMPARE(s.button("cableButton")->text(), QString("Desconectar"));
    }

    void TestTheGuestAnswersPingsAndWaitsForTheDelay() {
        CableSetup s;
        s.open(1);
        QVERIFY(s.status().contains("Midiendo"));
        s.window.handleMessage("LINK_PING", QJsonObject{{"sent_ms", 7}});
        QTRY_COMPARE(s.server.of("LINK_PONG").size(), 1);
        QCOMPARE(s.server.of("LINK_PONG")[0]["sent_ms"].toInt(), 7);
        s.window.handleMessage("LINK_DATA", QJsonObject{{"delay", 500}}); // fuera de rango
        QVERIFY(s.status().contains("Midiendo"));
        s.window.handleMessage("LINK_DATA", QJsonObject{{"delay", 4}});
        QVERIFY(s.status().contains("Cable conectado con Misty"));
        QVERIFY2(s.status().contains("caminar libremente"), qPrintable(s.status()));
    }

    void TestTheInvitedPlayerLearnsWhetherItIsABattle() {
        CableSetup host;
        host.chooseBattle();
        host.open(0);
        for (int i = 1; i <= 5; ++i) {
            QTRY_COMPARE(host.server.of("LINK_PING").size(), i);
            host.window.handleMessage("LINK_PONG", host.server.of("LINK_PING").last());
        }
        QTRY_COMPARE(host.server.of("LINK_DATA").size(), 1);
        QCOMPARE(host.server.of("LINK_DATA")[0]["activity"].toString(), QString("battle"));
        QVERIFY2(host.status().contains("el combate empieza"), qPrintable(host.status()));

        CableSetup guest;
        guest.open(1);
        guest.window.handleMessage("LINK_DATA", QJsonObject{{"delay", 4}, {"activity", "battle"}});
        QVERIFY2(guest.status().contains("el combate empieza"), qPrintable(guest.status()));

        CableSetup trader;
        trader.connectAsGuest();
        QVERIFY(trader.status().contains("el intercambio empieza"));
    }

    // Con los dos caminando libres la actividad empieza sola en el juego.
    void TestTheActivityStartsWhenBothPlayersAreFree_data() {
        QTest::addColumn<QString>("id");
        for (const char* id : {"pokemon_emerald", "pokemon_unbound", "pokemon_radical_red"}) QTest::newRow(id) << id;
    }
    void TestTheActivityStartsWhenBothPlayersAreFree() {
        QFETCH(QString, id);
        const DirectGame& direct = *directGame(id.toStdString());
        CableSetup s(qPrintable(id));
        s.connectAsGuest();
        QVERIFY(s.server.of("LINK_DATA").isEmpty());
        GameBus& game = s.window.gameMemory();
        game.store32(direct.callback1, direct.overworldInput);
        game.store32(direct.callback2, direct.overworld);
        game.store8(direct.scriptStatus, DirectStart::kScriptStopped);
        game.store8(direct.partyCount, 1);
        QTRY_VERIFY_WITH_TIMEOUT(!s.server.of("LINK_DATA").isEmpty(), 5000);
        QCOMPARE(s.server.of("LINK_DATA")[0]["ready"].toBool(), true);
        QVERIFY(s.status().contains("esperando a que Misty esté libre"));
        QCOMPARE(game.load8(direct.controlsLocked), uint8_t(0));

        s.window.handleMessage("LINK_DATA", QJsonObject{{"ready", true}});
        QTRY_VERIFY_WITH_TIMEOUT(s.status().contains("intercambio en curso"), 5000);
        QCOMPARE(game.load8(direct.controlsLocked), uint8_t(1));

        // Si se desconecta antes de enlazar, el jugador recupera el control.
        s.window.findChild<QPushButton*>("cableButton")->click();
        QCOMPARE(game.load32(direct.scriptContext + 8), direct.freeRam);
        QCOMPARE(game.load8(direct.freeRam), uint8_t(0x23));
    }

    // Se aceptó y, antes de abrirse el cable, se cargó un juego sin él.
    void TestTheCableNeverPlugsIntoAnUntestedGame() {
        CableSetup s("pokemon_emerald", false);
        s.open(1);
        QTRY_COMPARE(s.server.of("LINK_CLOSE").size(), 1);
        QVERIFY(!s.barShown());
    }

    // El tema usa letra clara: los desplegables no pueden quedar con fondo claro.
    void TestDropdownsAndMenusAreReadable() {
        MainWindow window;
        window.show();
        const auto dark = [](QWidget* widget) {
            const QImage image = widget->grab().toImage();
            return QColor(image.pixel(4, image.height() / 2)).lightness() < 100;
        };
        auto* scope = window.findChild<QComboBox*>("chatScope");
        scope->resize(110, 34);
        QVERIFY(dark(scope));
        scope->setEnabled(true);
        QVERIFY(dark(scope));
        QMenu menu(&window);
        menu.addAction("Combate")->setEnabled(false);
        menu.ensurePolished();
        menu.resize(menu.sizeHint());
        QVERIFY(dark(&menu));
    }

    void TestLosingTheCableIsAnnounced() {
        CableSetup s;
        s.connectAsGuest();
        s.window.handleMessage("LINK_CLOSED", QJsonObject{{"reason", "left"}});
        QVERIFY(s.status().contains("Misty"));
        QCOMPARE(s.button("cableButton")->text(), QString("Cerrar"));
        QVERIFY(s.button("cableRestart")->isHidden()); // el juego no llegó a usar el cable
        s.button("cableButton")->click();
        QVERIFY(!s.barShown());

        s.connectAsGuest();
        s.window.handleMessage("ROOM_KICKED", QJsonObject{{"room_id", "r1"}});
        QCOMPARE(s.button("cableButton")->text(), QString("Cerrar"));
    }

    void TestChangingTheGameOrClosingAsksFirst() {
        CableSetup s;
        s.connectAsGuest();
        QStringList asked;
        bool answer = false;
        s.window.confirm = [&](const QString& question) { asked << question; return answer; };
        QVERIFY(!s.window.openGame(s.rom, s.save, *findGameById("pokemon_emerald")));
        QVERIFY(!s.window.close());
        QCOMPARE(asked.size(), 2);
        QVERIFY(s.status().contains("Cable conectado"));
        answer = true;
        QVERIFY(s.window.close());
        QTRY_COMPARE(s.server.of("LINK_CLOSE").size(), 1);
    }

    void TestChatMessagesCarryTheTimeAndTheRoomMark() {
        MainWindow window;
        const qint64 at = QDateTime(QDate(2026, 12, 26), QTime(9, 5)).toMSecsSinceEpoch();
        window.handleMessage("CHAT_MESSAGE", QJsonObject{{"user", "Misty"}, {"text", "hola"}, {"timestamp_ms", double(at)}});
        window.handleMessage("CHAT_MESSAGE", QJsonObject{
            {"user", "Ash"}, {"text", "ey"}, {"scope", "room"}, {"timestamp_ms", double(at)}});
        const QString log = window.findChild<QPlainTextEdit*>()->toPlainText();
        QVERIFY2(log.contains("09:05 Misty: hola"), qPrintable(log));
        QVERIFY2(log.contains("09:05 [Sala] Ash: ey"), qPrintable(log));
    }

    void TestRoomChatIsOnlyOfferedInsideARoom() {
        MainWindow window;
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        auto* scope = window.findChild<QComboBox*>("chatScope");
        QVERIFY(!scope->isEnabled());
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        QVERIFY(scope->isEnabled());
        scope->setCurrentIndex(1);
        window.handleMessage("ROOM_DELETED", QJsonObject{{"room_id", "r1"}});
        QVERIFY(!scope->isEnabled());
        QCOMPARE(scope->currentIndex(), 0);
    }

    void TestOnlyTheOwnerGetsModerationOptions() {
        for (const bool owner : {true, false}) {
            MainWindow window;
            window.show();
            window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
            window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}, {"owner_name", owner ? "ash" : "Oak"},
                {"players", QJsonArray{QJsonObject{{"player_id", "2"}, {"name", "Misty"}}}}});
            const auto labels = [&] {
                auto* list = window.findChild<QListWidget*>("players");
                QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(1)).center());
                auto* menu = window.findChild<QMenu*>("playerMenu");
                QStringList out;
                for (const auto* action : menu->actions()) {
                    if (action->isEnabled() && !action->isSeparator()) out << action->text();
                }
                menu->close();
                delete menu;
                return out;
            };
            QCOMPARE(labels(), owner ? QStringList({"Silenciar en la sala", "Expulsar de la sala"}) : QStringList());
            window.handleMessage("PLAYER_MODERATED", QJsonObject{{"player_id", "2"}, {"name", "Misty"}, {"action", "mute"}});
            QVERIFY(window.findChild<QPlainTextEdit*>()->toPlainText().contains("Misty fue silenciado"));
            if (owner) QCOMPARE(labels().first(), QString("Quitar silencio"));
        }
    }

    void TestBeingKickedLeavesTheRoom() {
        MainWindow window;
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        window.handleMessage("ROOM_JOINED", QJsonObject{{"room_id", "r1"}});
        window.handleMessage("ROOM_KICKED", QJsonObject{{"room_id", "r1"}});
        QCOMPARE(window.findChild<QListWidget*>("players")->count(), 0);
        QCOMPARE(page(window), QString("pageMenu"));
        QVERIFY(window.findChild<QLabel*>("menuNotice")->text().contains("expulsó"));
    }

    void TestANewerReleaseIsAnnouncedWithItsLink() {
        MainWindow window;
        auto* notice = window.findChild<QLabel*>("updateNotice");
        QVERIFY(notice->isHidden());
        QApplication::setApplicationVersion("0.2.0");
        window.showLatestVersion("v0.2.0");
        window.showLatestVersion("v0.1.9");
        QVERIFY(notice->isHidden());
        window.showLatestVersion("v0.10.0");
        QVERIFY(!notice->isHidden());
        QVERIFY(notice->text().contains("0.10.0"));
        QVERIFY(notice->text().contains("releases/latest"));
    }

    void TestSoundCanBeTurnedOff() {
        MainWindow window;
        auto* sound = button(window, "soundButton");
        QVERIFY(sound->isChecked());
        QCOMPARE(sound->focusPolicy(), Qt::TabFocus);
        sound->click();
        QCOMPARE(sound->text(), QString("Sonido: no"));
    }

    void TestEveryScreenFitsASmallWindow() {
        MainWindow window;
        window.show();
        QVERIFY2(window.minimumSizeHint().height() <= 560, qPrintable(QString::number(window.minimumSizeHint().height())));
        QVERIFY2(window.minimumSizeHint().width() <= 720, qPrintable(QString::number(window.minimumSizeHint().width())));
    }
};

QTEST_MAIN(UiTest)
#include "ui_test.moc"
