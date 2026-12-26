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

#include "client/application/main_window.h"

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
        auto* hint = window.findChild<QLabel*>("gameHint");
        QTRY_VERIFY(game->hasFocus());
        QVERIFY(hint->text().contains("Z = A"));

        chat->setFocus();
        QVERIFY(hint->text().contains("Haz clic"));
        QTest::keyClick(chat, Qt::Key_Escape);
        QVERIFY(game->hasFocus());

        chat->setFocus();
        QTest::keyClick(chat, Qt::Key_Return); // enviar (o nada) devuelve al juego
        QVERIFY(game->hasFocus());
        // Las flechas no deben saltar a ningún botón de la pantalla de juego.
        QCOMPARE(button(window, "backFromGame")->focusPolicy(), Qt::NoFocus);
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
        QVERIFY(QFontDatabase::families().contains("Pixelify Sans"));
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
        QTRY_VERIFY(status->text().contains("verificando"));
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
        QCOMPARE(notice->text(), QString("ROM Pokémon Unbound cargada exitosamente"));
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
        QCOMPARE(labels, QStringList({"Intercambiar (próximamente)", "Combate (próximamente)"}));
        menu->close();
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
        QCOMPARE(sound->focusPolicy(), Qt::NoFocus);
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
