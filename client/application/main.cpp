#include <QApplication>

#include "client/application/main_window.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Pokemon Private Worlds");
    QApplication::setApplicationVersion(QStringLiteral(PPW_VERSION));
    MainWindow window;
    window.show();
    window.checkForUpdates();
    return QApplication::exec();
}
