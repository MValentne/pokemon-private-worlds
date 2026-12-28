#ifndef PPW_CLIENT_APPLICATION_KEYBOARD_NAV_H
#define PPW_CLIENT_APPLICATION_KEYBOARD_NAV_H

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSpinBox>
#include <QWidget>

#include <functional>

// Manejo sin ratón de la ventana y sus diálogos: las flechas van al control que
// está en esa dirección, Enter lo activa y Esc vuelve. Mientras el foco está en
// el juego no interviene, salvo Esc.
class KeyboardNav : public QObject {
public:
    KeyboardNav(QWidget* window, QWidget* game) : QObject(window), window_(window), game_(game) {
        qApp->installEventFilter(this);
    }

    std::function<bool()> back;              // Esc fuera de un diálogo
    std::function<bool(QWidget*)> activate;  // Enter sobre algo que no es un botón

    // Lleva el foco al control más cercano en la dirección de la flecha.
    static bool move(QWidget* from, int key) {
        QWidget* top = from->window();
        const QPoint at = from->mapTo(top, from->rect().center());
        const QRect here(from->mapTo(top, QPoint()), from->size());
        QWidget* best = nullptr;
        int bestScore = 0;
        for (QWidget* other : top->findChildren<QWidget*>()) {
            if (other == from || other->window() != top || !(other->focusPolicy() & Qt::TabFocus) ||
                !other->isVisible() || !other->isEnabled() || other->focusProxy() || from->isAncestorOf(other) ||
                other->isAncestorOf(from)) {
                continue;
            }
            const QRect there(other->mapTo(top, QPoint()), other->size());
            const bool vertical = key == Qt::Key_Up || key == Qt::Key_Down;
            // Separación en el sentido de la flecha y desvío a los lados.
            const int ahead = key == Qt::Key_Up ? here.top() - there.bottom()
                : key == Qt::Key_Down ? there.top() - here.bottom()
                : key == Qt::Key_Left ? here.left() - there.right()
                                      : there.left() - here.right();
            if (ahead < -4) continue;
            const int aside = vertical ? qMax(0, qMax(there.left() - here.right(), here.left() - there.right()))
                                       : qMax(0, qMax(there.top() - here.bottom(), here.top() - there.bottom()));
            const QPoint center = there.center();
            // Primero lo que está en la misma fila o columna.
            const int score = ((aside ? 10000 + 3 * aside : 0) + qMax(0, ahead)) * 1000 +
                              (vertical ? qAbs(center.x() - at.x()) : qAbs(center.y() - at.y()));
            if (!best || score < bestScore) {
                best = other;
                bestScore = score;
            }
        }
        if (!best) return false;
        best->setFocus(key == Qt::Key_Up || key == Qt::Key_Left ? Qt::BacktabFocusReason : Qt::TabFocusReason);
        return true;
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() != QEvent::KeyPress || !watched->isWidgetType()) return false;
        auto* widget = static_cast<QWidget*>(watched);
        // Solo el control con el foco, y nunca un menú abierto ni una tecla que
        // se está capturando.
        if (widget->window()->focusWidget() != widget || !belongs(widget) || QWidget::keyboardGrabber() ||
            widget->window()->windowType() == Qt::Popup) {
            return false;
        }
        const auto* press = static_cast<QKeyEvent*>(event);
        if (press->modifiers() & ~Qt::KeypadModifier) return false;
        const bool inDialog = qobject_cast<QDialog*>(widget->window());
        const int key = press->key();
        if (key == Qt::Key_Escape) return !inDialog && back && back();
        if (widget == game_) return false;
        switch (key) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (press->isAutoRepeat()) return false;
            if (auto* button = qobject_cast<QAbstractButton*>(widget)) {
                button->click();
                return true;
            }
            if (auto* combo = qobject_cast<QComboBox*>(widget)) {
                combo->showPopup();
                return true;
            }
            return activate && activate(widget);
        case Qt::Key_Up:
        case Qt::Key_Down:
            if (qobject_cast<QSpinBox*>(widget) || scrolls(widget, key == Qt::Key_Down)) return false;
            move(widget, key);
            return true;
        case Qt::Key_Left:
        case Qt::Key_Right:
            if (!qobject_cast<QAbstractButton*>(widget) && !qobject_cast<QComboBox*>(widget) &&
                !qobject_cast<QPlainTextEdit*>(widget)) {
                return false; // en un campo de texto mueven el cursor
            }
            move(widget, key);
            return true;
        default:
            return false;
        }
    }

private:
    bool belongs(const QWidget* widget) const {
        for (; widget; widget = widget->parentWidget()) {
            if (widget == window_) return true;
        }
        return false;
    }

    // Una lista o el historial usan la flecha mientras quede recorrido.
    static bool scrolls(QWidget* widget, bool down) {
        if (auto* list = qobject_cast<QAbstractItemView*>(widget)) {
            const int rows = list->model()->rowCount();
            const int row = list->currentIndex().row();
            return rows > 0 && (down ? row < rows - 1 : row > 0);
        }
        if (auto* text = qobject_cast<QPlainTextEdit*>(widget)) {
            const QScrollBar* bar = text->verticalScrollBar();
            return down ? bar->value() < bar->maximum() : bar->value() > bar->minimum();
        }
        return false;
    }

    QWidget* window_;
    QWidget* game_;
};

#endif
