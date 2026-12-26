#include <QtTest/QtTest>
#include <QJsonObject>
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
};

QTEST_MAIN(UiTest)
#include "ui_test.moc"
