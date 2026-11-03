#include "keyfilter.h"

#include <QKeyEvent>
#include <QCursor>
#include <QGuiApplication>
#include <QKeySequence>
#include <QWindow>
#include <QMouseEvent>

bool KeyFilter::eventFilter(QObject *obj, QEvent *event)
{
    // Każde zdarzenie klawiatury trafia najpierw do okna – reagujemy tylko tam, żeby nie liczyć podwójnie.
    if (!obj->isWindowType())
        return false;

    switch (event->type()) {   // aktywność użytkownika
    case QEvent::MouseMove: case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease:
    case QEvent::Wheel: case QEvent::KeyPress: case QEvent::TouchBegin:
        m_idle.restart();
        break;
    default: break;
    }

    if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(event);
        m_pointer = me->position();
        if (m_track) {
            if (event->type() == QEvent::MouseMove) emit pointerMoved(m_pointer.x(), m_pointer.y());
            else emit pointerReleased(m_pointer.x(), m_pointer.y());
        }
        return false;
    }

    if (event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Meta || ke->key() == Qt::Key_Super_L || ke->key() == Qt::Key_Super_R) {
            if (!ke->isAutoRepeat()) {
                m_superDown = true;
                m_superUsed = false;
            }
            return false;
        }
        if (!ke->isAutoRepeat()) {   // przełączanie układu (xkb robi swoje, my liczymy dla wskaźnika)
            // Drugi klawisz skrótu dociera już jako „nieznany” (xkb zamienił go na zmianę grupy), więc
            // rozpoznajemy go po kodzie skanowania (evdev + 8): Shift 50/62, Ctrl 37/105, Alt 64, Spacja 65, Caps 66.
            const quint32 sc = ke->nativeScanCode();
            const auto mods = ke->modifiers();
            const bool isShift = sc == 50 || sc == 62, isCtrl = sc == 37 || sc == 105, isAlt = sc == 64;
            bool toggled = false;
            if (m_layoutToggle == QLatin1String("alt_shift"))
                toggled = (isShift && (mods & Qt::AltModifier)) || (isAlt && (mods & Qt::ShiftModifier));
            else if (m_layoutToggle == QLatin1String("ctrl_shift"))
                toggled = (isShift && (mods & Qt::ControlModifier)) || (isCtrl && (mods & Qt::ShiftModifier));
            else if (m_layoutToggle == QLatin1String("win_space"))
                toggled = sc == 65 && (m_superDown || (mods & Qt::MetaModifier));
            else if (m_layoutToggle == QLatin1String("caps"))
                toggled = sc == 66;
            if (toggled) emit layoutToggled();
        }
        switch (ke->key()) {    // klawisze multimedialne / jasności (laptopy)
        case Qt::Key_Print: emit shortcut((ke->modifiers() & Qt::AltModifier) ? QStringLiteral("AltPrint") : QStringLiteral("Print")); return true;
        case Qt::Key_VolumeUp: emit shortcut(QStringLiteral("VolumeUp")); return true;
        case Qt::Key_VolumeDown: emit shortcut(QStringLiteral("VolumeDown")); return true;
        case Qt::Key_VolumeMute: emit shortcut(QStringLiteral("VolumeMute")); return true;
        case Qt::Key_MonBrightnessUp: emit shortcut(QStringLiteral("BrightnessUp")); return true;
        case Qt::Key_MonBrightnessDown: emit shortcut(QStringLiteral("BrightnessDown")); return true;
        default: break;
        }
        if (m_superDown || (ke->modifiers() & Qt::MetaModifier)) {
            m_superUsed = true;
            QString key = QKeySequence(ke->key()).toString();
            if (!key.isEmpty()) {
                // Super+Ctrl+X / Super+Shift+X (pulpity wirtualne)
                if (ke->modifiers() & Qt::ShiftModifier) key = QStringLiteral("Shift+") + key;
                if (ke->modifiers() & Qt::ControlModifier) key = QStringLiteral("Ctrl+") + key;
                emit shortcut(key);
                return true; // Super+X nie trafia do aplikacji
            }
        }
        if ((ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab) && (ke->modifiers() & Qt::AltModifier)) {
            m_altSwitching = true;
            const bool back = ke->key() == Qt::Key_Backtab || (ke->modifiers() & Qt::ShiftModifier);
            emit shortcut(back ? QStringLiteral("AltShiftTab") : QStringLiteral("AltTab"));
            return true;
        }
        if (m_altSwitching && ke->key() == Qt::Key_Escape) {
            m_altSwitching = false;
            emit shortcut(QStringLiteral("AltEscape"));
            return true;
        }
        if ((ke->modifiers() & Qt::ControlModifier) && (ke->modifiers() & Qt::AltModifier)
            && (ke->key() == Qt::Key_Left || ke->key() == Qt::Key_Right
                || (ke->key() >= Qt::Key_1 && ke->key() <= Qt::Key_4))) {
            emit shortcut(QStringLiteral("Ctrl+Alt+") + QKeySequence(ke->key()).toString());
            return true;
        }
        if (ke->key() == Qt::Key_Escape && (ke->modifiers() & Qt::ControlModifier) && (ke->modifiers() & Qt::ShiftModifier)) {
            emit shortcut(QStringLiteral("TaskManager"));
            return true;
        }
        if (ke->key() == Qt::Key_F2 && (ke->modifiers() & Qt::AltModifier)) {
            emit shortcut(QStringLiteral("Alt+F2"));
            return true;
        }
        if (ke->key() == Qt::Key_F4 && (ke->modifiers() & Qt::AltModifier)) {
            emit shortcut(QStringLiteral("Alt+F4"));
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::KeyRelease) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (m_altSwitching && ke->key() == Qt::Key_Alt && !ke->isAutoRepeat()) {
            m_altSwitching = false;
            emit shortcut(QStringLiteral("AltRelease"));
            return true;
        }
        if ((ke->key() == Qt::Key_Meta || ke->key() == Qt::Key_Super_L || ke->key() == Qt::Key_Super_R)
            && !ke->isAutoRepeat()) {
            const bool tapped = m_superDown && !m_superUsed;
            m_superDown = false;
            if (tapped)
                emit superTapped();
        }
    }
    return false;
}

void KeyFilter::setCursor(int shape)
{
    for (QWindow *w : QGuiApplication::topLevelWindows()) {
        w->setCursor(QCursor(shape < 0 ? Qt::ArrowCursor : Qt::CursorShape(shape)));
    }
}
