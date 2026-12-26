#include <QtTest/QtTest>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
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
        MainWindow window;
        window.resize(1200, 700);
        window.show();
        QApplication::processEvents();
        QVERIFY(button(window, "connectButton")->width() <= 420);

        window.findChild<QLineEdit*>("serverUrl")->setText("ws://127.0.0.1:1/ws");
        window.findChild<QLineEdit*>("playerName")->setText("Ash");
        auto* password = window.findChild<QLineEdit*>("password");
        password->setText("password123");
        QTest::keyClick(password, Qt::Key_Return);
        QVERIFY(window.findChild<QLabel*>("connectionStatus")->text().contains("Conectando"));
    }

    void TestAccountFieldsAreLockedDuringASession() {
        MainWindow window;
        window.handleMessage("AUTHENTICATED", QJsonObject{{"player_name", "Ash"}, {"player_id", "1"}});
        for (const char* name : {"serverUrl", "playerName", "password"}) {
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
};

QTEST_MAIN(UiTest)
#include "ui_test.moc"
