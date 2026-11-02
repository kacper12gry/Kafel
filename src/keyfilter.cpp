#include "keyfilter.h"

#include <QKeyEvent>
#include <QKeySequence>

bool KeyFilter::eventFilter(QObject *obj, QEvent *event)
{
    // Każde zdarzenie klawiatury trafia najpierw do okna – reagujemy tylko tam, żeby nie liczyć podwójnie.
    if (!obj->isWindowType())
        return false;

    if (event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Meta || ke->key() == Qt::Key_Super_L || ke->key() == Qt::Key_Super_R) {
            if (!ke->isAutoRepeat()) {
                m_superDown = true;
                m_superUsed = false;
            }
            return false;
        }
        switch (ke->key()) {    // klawisze multimedialne / jasności (laptopy)
        case Qt::Key_VolumeUp: emit shortcut(QStringLiteral("VolumeUp")); return true;
        case Qt::Key_VolumeDown: emit shortcut(QStringLiteral("VolumeDown")); return true;
        case Qt::Key_VolumeMute: emit shortcut(QStringLiteral("VolumeMute")); return true;
        case Qt::Key_MonBrightnessUp: emit shortcut(QStringLiteral("BrightnessUp")); return true;
        case Qt::Key_MonBrightnessDown: emit shortcut(QStringLiteral("BrightnessDown")); return true;
        default: break;
        }
        if (m_superDown || (ke->modifiers() & Qt::MetaModifier)) {
            m_superUsed = true;
            const QString key = QKeySequence(ke->key()).toString();
            if (!key.isEmpty()) {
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
