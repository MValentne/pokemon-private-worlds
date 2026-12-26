#include <QApplication>

#include "client/application/main_window.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Pokemon Private Worlds");
    MainWindow window;
    window.show();
    return QApplication::exec();
}
