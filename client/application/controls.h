#ifndef PPW_CLIENT_APPLICATION_CONTROLS_H
#define PPW_CLIENT_APPLICATION_CONTROLS_H

#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QFormLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVector>

#include <mgba/internal/gba/input.h>

// Teclas del jugador: las del juego y la que abre el chat. Se guardan en este equipo.
class Controls {
public:
    struct Action {
        const char* id;
        const char* label;
        int gbaKey; // -1: no es un botón del juego
        int fallback;
    };

    static const QVector<Action>& actions() {
        static const QVector<Action> list{
            {"up", "Arriba", GBA_KEY_UP, Qt::Key_Up},
            {"down", "Abajo", GBA_KEY_DOWN, Qt::Key_Down},
            {"left", "Izquierda", GBA_KEY_LEFT, Qt::Key_Left},
            {"right", "Derecha", GBA_KEY_RIGHT, Qt::Key_Right},
            {"a", "A", GBA_KEY_A, Qt::Key_Z},
            {"b", "B", GBA_KEY_B, Qt::Key_X},
            {"l", "L", GBA_KEY_L, Qt::Key_A},
            {"r", "R", GBA_KEY_R, Qt::Key_S},
            {"start", "Start", GBA_KEY_START, Qt::Key_Return},
            {"select", "Select", GBA_KEY_SELECT, Qt::Key_Backspace},
            {"chat", "Abrir chat", -1, Qt::Key_T},
        };
        return list;
    }

    Controls() {
        QSettings stored(path(), QSettings::IniFormat);
        for (const Action& action : actions()) keys_ << stored.value(action.id, action.fallback).toInt();
    }

    int key(int index) const { return keys_[index]; }
    int chatKey() const { return keys_.last(); }

    uint32_t gbaMask(int key) const {
        for (int i = 0; i < keys_.size(); ++i) {
            if (keys_[i] == key && actions()[i].gbaKey >= 0) return 1u << actions()[i].gbaKey;
        }
        return 0;
    }

    // Una tecla sirve para una sola acción: si ya estaba en uso, se intercambian.
    void assign(int index, int key) {
        const int other = keys_.indexOf(key);
        if (other >= 0) keys_[other] = keys_[index];
        keys_[index] = key;
        save();
    }

    void restoreDefaults() {
        for (int i = 0; i < keys_.size(); ++i) keys_[i] = actions()[i].fallback;
        save();
    }

    static QString keyName(int key) {
        switch (key) {
        case Qt::Key_Shift: return QStringLiteral("Shift");
        case Qt::Key_Control: return QStringLiteral("Ctrl");
        case Qt::Key_Alt: return QStringLiteral("Alt");
        case Qt::Key_Meta: return QStringLiteral("Meta");
        default: return QKeySequence(key).toString(QKeySequence::NativeText);
        }
    }

private:
    static QString path() {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
            .filePath(QStringLiteral("controls.ini"));
    }

    void save() const {
        QSettings stored(path(), QSettings::IniFormat);
        for (int i = 0; i < keys_.size(); ++i) stored.setValue(actions()[i].id, keys_[i]);
    }

    QVector<int> keys_;
};

// Un botón por acción: se pulsa y luego la tecla nueva. Esc cancela.
class ControlsDialog : public QDialog {
public:
    ControlsDialog(Controls& controls, QWidget* parent) : QDialog(parent), controls_(controls) {
        setObjectName(QStringLiteral("controlsDialog"));
        setWindowTitle(tr("Controles"));
        auto* form = new QFormLayout(this);
        for (int i = 0; i < Controls::actions().size(); ++i) {
            auto* button = make(QStringLiteral("key_") + Controls::actions()[i].id);
            button->setMinimumWidth(180);
            connect(button, &QPushButton::clicked, this, [this, i, button]() {
                stopCapture();
                capturing_ = i;
                button->setText(tr("Pulsa una tecla…"));
                button->grabKeyboard();
            });
            buttons_ << button;
            form->addRow(tr(Controls::actions()[i].label), button);
        }
        auto* restore = make(QStringLiteral("restoreControls"));
        restore->setText(tr("Restaurar"));
        connect(restore, &QPushButton::clicked, this, [this]() {
            stopCapture();
            controls_.restoreDefaults();
            refresh();
        });
        auto* close = make(QStringLiteral("closeControls"));
        close->setText(tr("Cerrar"));
        connect(close, &QPushButton::clicked, this, &QDialog::accept);
        form->addRow(restore, close);
        refresh();
    }

    ~ControlsDialog() override { stopCapture(); }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (capturing_ >= 0 && watched == buttons_[capturing_] && event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            // Esc y Tab quedan reservadas para moverse por la aplicación.
            if (key != Qt::Key_Escape && key != Qt::Key_Tab && key != Qt::Key_Backtab && key != 0 &&
                key != Qt::Key_unknown) {
                controls_.assign(capturing_, key);
            }
            stopCapture();
            refresh();
            return true;
        }
        return QDialog::eventFilter(watched, event);
    }

private:
    QPushButton* make(const QString& name) {
        auto* button = new QPushButton(this);
        button->setObjectName(name);
        button->setAutoDefault(false);
        button->installEventFilter(this);
        return button;
    }

    void stopCapture() {
        if (capturing_ < 0) return;
        buttons_[capturing_]->releaseKeyboard();
        capturing_ = -1;
        refresh();
    }

    void refresh() {
        for (int i = 0; i < buttons_.size(); ++i) buttons_[i]->setText(Controls::keyName(controls_.key(i)));
    }

    Controls& controls_;
    QVector<QPushButton*> buttons_;
    int capturing_ = -1;
};

#endif
