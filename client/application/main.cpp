#include <QApplication>
#include <QMainWindow>
#include <QMessageBox>

#include "ui_MainWindow.h"

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(QWidget* parent = nullptr) : QMainWindow(parent), ui_(new Ui::MainWindow) {
        ui_->setupUi(this);
        connect(ui_->createWorldButton, &QPushButton::clicked, this, [this]() {
            QMessageBox::information(this, tr("Crear mundo"),
                tr("La publicación de mundos se habilitará al conectar con el servicio central."));
        });
    }
    ~MainWindow() override { delete ui_; }

private:
    Ui::MainWindow* ui_;
};

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Pokemon Private Worlds");
    MainWindow window;
    window.show();
    return QApplication::exec();
}
