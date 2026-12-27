#include "keyfilter.h"
#include "inputmethod.h"
#include "screenreader.h"
#include "shortcuts.h"

#include <QKeyEvent>
#include <QCursor>
#include <QGuiApplication>
#include <QKeySequence>
#include <QWindow>
#include <QMouseEvent>
#include <QTouchEvent>

#include <csignal>
#include <unistd.h>

static std::function<QString(quint32, const QString &, bool)> g_textFilter;
void KeyFilter::setTextFilter(std::function<QString(quint32, const QString &, bool)> f) { g_textFilter = std::move(f); }

namespace {
// Qt nie ma publicznej zmiany tekstu, a nowe zdarzenie zgubiłoby kody, z których korzysta QWaylandKeyboard
struct KeyText : QKeyEvent { static void set(QKeyEvent *e, const QString &t) { e->*(&KeyText::m_text) = t; } };
}

bool KeyFilter::eventFilter(QObject *obj, QEvent *event)
{
    // Każde zdarzenie klawiatury trafia najpierw do okna – reagujemy tylko tam, żeby nie liczyć podwójnie.
    if (!obj->isWindowType())
        return false;
    // metoda wprowadzania: widzi stan klawiatury zawsze, a klawisze dopiero po skrótach powłoki; oddane przez nią idą prosto do okna
    InputMethod *im = InputMethod::instance();
    if (im->injecting()) return false;
    const bool keyboard = event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease;
    if (keyboard) im->track(static_cast<QKeyEvent *>(event));
    return handle(event) || (keyboard && im->key(static_cast<QKeyEvent *>(event)));
}

bool KeyFilter::handle(QEvent *event)
{

    switch (event->type()) {   // aktywność użytkownika
    case QEvent::MouseMove: case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease:
    case QEvent::Wheel: case QEvent::KeyPress: case QEvent::TouchBegin:
        m_idle.restart();
        emit activity();
        break;
    default: break;
    }

    if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease
        || event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        // mysz syntetyzowana z dotyku: pozycję podaje już śledzenie dotyku
        if (me->source() != Qt::MouseEventNotSynthesized && m_touchId >= 0)
            return false;
        m_pointer = me->globalPosition();         // globalnie: okna powłoki są na kilku ekranach
        if (m_follow) emit pointerAt(m_pointer.x(), m_pointer.y(), false);
        if (m_track && event->type() != QEvent::MouseButtonPress) {
            if (event->type() == QEvent::MouseMove && me->buttons() != Qt::NoButton) emit pointerMoved(m_pointer.x(), m_pointer.y());
            else if (event->type() == QEvent::MouseButtonRelease ? me->buttons() == Qt::NoButton : m_touchId < 0)
                emit pointerReleased(m_pointer.x(), m_pointer.y());
        }
        return false;
    }

    if (event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate
        || event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel) {
        auto *te = static_cast<QTouchEvent *>(event);
        if (event->type() == QEvent::TouchCancel) {
            if (m_touchId >= 0 && m_track) emit pointerReleased(m_pointer.x(), m_pointer.y());
            m_touchId = -1;
            return false;
        }
        for (const QEventPoint &p : te->points()) {
            if (m_touchId < 0 && p.state() == QEventPoint::Pressed) m_touchId = p.id();
            if (p.id() != m_touchId) continue;
            m_pointer = p.globalPosition();
            if (m_follow && p.state() != QEventPoint::Released) emit pointerAt(m_pointer.x(), m_pointer.y(), true);
            if (p.state() == QEventPoint::Released) {
                m_touchId = -1;
                if (m_track) emit pointerReleased(m_pointer.x(), m_pointer.y());
            } else if (p.state() == QEventPoint::Updated && m_track) {
                emit pointerMoved(m_pointer.x(), m_pointer.y());
            }
        }
        return false;
    }

    if (event->type() == QEvent::Wheel && m_superDown && !m_inhibited && !m_capture) {        // Super + kółko: lupa
        const int turn = static_cast<QWheelEvent *>(event)->angleDelta().y();
        m_superUsed = true;
        if (turn && (turn > 0) != (m_zoomWheel > 0)) m_zoomWheel = 0;
        for (m_zoomWheel += turn; qAbs(m_zoomWheel) >= 120; m_zoomWheel += m_zoomWheel > 0 ? -120 : 120)
            emit triggered(m_zoomWheel > 0 ? QStringLiteral("zoomIn") : QStringLiteral("zoomOut"));
        return true;
    }

    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        // Kafel w oknie: klawisze czytnika ekranu (w sesji KMS zabiera je już KmsInput, zanim zmienią stan klawiatury)
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ScreenReader *r = ScreenReader::instance(); !r->direct()
            && r->key(ke->nativeScanCode(), ke->nativeVirtualKey(), ke->nativeModifiers() & 0xff, ke->text(), event->type() == QEvent::KeyPress, ke->isAutoRepeat())) return true;
    }
    if (event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        for (qsizetype i = 0; i < m_held.size(); ++i) {
            if (m_held.at(i).scan != ke->nativeScanCode()) continue;
            if (ke->isAutoRepeat()) return true;
            const Held h = m_held.takeAt(i);            // puszczenie się zgubiło
            if (h.down) emit programKey(h.action, false);
            break;
        }
        if (!ke->isAutoRepeat()) trackCapsLock(ke);
        if (g_textFilter) KeyText::set(ke, g_textFilter(ke->nativeVirtualKey(), ke->text(), ke->isAutoRepeat()));
        if (ke->key() == Qt::Key_Meta || ke->key() == Qt::Key_Super_L || ke->key() == Qt::Key_Super_R) {
            if (!ke->isAutoRepeat()) {
                m_superDown = true;
                m_superUsed = m_inhibited;     // skróty przejęte przez program: samo Super nie otwiera Startu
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
        case Qt::Key_VolumeUp: emit shortcut(QStringLiteral("VolumeUp")); return true;
        case Qt::Key_VolumeDown: emit shortcut(QStringLiteral("VolumeDown")); return true;
        case Qt::Key_VolumeMute: emit shortcut(QStringLiteral("VolumeMute")); return true;
        case Qt::Key_MicMute: emit shortcut(QStringLiteral("MicMute")); return true;
        case Qt::Key_MonBrightnessUp: emit shortcut(QStringLiteral("BrightnessUp")); return true;
        case Qt::Key_MonBrightnessDown: emit shortcut(QStringLiteral("BrightnessDown")); return true;
        default: break;
        }
        if (m_powerKeys) {      // także za blokadą i przy skrótach przejętych przez program
            QString name;
            switch (ke->key()) {
            case Qt::Key_PowerOff: case Qt::Key_PowerDown: name = QStringLiteral("power"); break;
            case Qt::Key_Sleep: case Qt::Key_Suspend: case Qt::Key_Standby: name = QStringLiteral("sleep"); break;
            case Qt::Key_Hibernate: name = QStringLiteral("hibernate"); break;
            default: break;
            }
            if (!name.isEmpty()) {
                if (!ke->isAutoRepeat()) emit powerKey(name);
                return true;
            }
        }
        // klawisze odtwarzacza: do odtwarzacza MPRIS, gdy jakiś jest; inaczej zostają dla programu z fokusem
        if (m_mediaKeys) {
            switch (ke->key()) {
            case Qt::Key_MediaPlay: case Qt::Key_MediaTogglePlayPause: case Qt::Key_MediaPause:
                emit shortcut(QStringLiteral("MediaPlayPause")); return true;
            case Qt::Key_MediaNext: emit shortcut(QStringLiteral("MediaNext")); return true;
            case Qt::Key_MediaPrevious: emit shortcut(QStringLiteral("MediaPrevious")); return true;
            case Qt::Key_MediaStop: emit shortcut(QStringLiteral("MediaStop")); return true;
            default: break;
            }
        }
        const bool super = m_superDown || (ke->modifiers() & Qt::MetaModifier);
        const QString combo = Shortcuts::combo(ke->key(), int(super ? ke->modifiers() | Qt::MetaModifier : ke->modifiers()), ke->nativeScanCode());
        QString action = m_bindings.value(combo);
        const bool program = action.startsWith(QLatin1String("program:"));
        if (program && !(m_programActive && m_programActive(action))) action.clear();      // program nie działa – klawisze wolne
        if (m_capture && !combo.isEmpty()) {
            const bool plain = !super && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier));
            const int k = ke->key();
            if (plain && (k == Qt::Key_Escape || k == Qt::Key_Tab || k == Qt::Key_Backtab || k == Qt::Key_Return || k == Qt::Key_Enter
                          || k == Qt::Key_Backspace || k == Qt::Key_Delete)) return false;     // obsługa okna
            m_superUsed = true;
            if (!ke->isAutoRepeat()) emit captured(combo);
            return true;
        }
        // QWaylandKeyboard porównuje modyfikatory zdarzenia ze swoim stanem, w którym są tylko Shift, Ctrl i Alt, i przy różnicy
        // wysyła programowi stan bez Super i Num Lock (klawisze numeryczne pisałyby strzałki, Super+X – samo X)
        ke->setModifiers(ke->modifiers() & ~(Qt::MetaModifier | Qt::KeypadModifier));
        // program przejął skróty (maszyna wirtualna, zdalny pulpit): wszystko do niego poza Super+Esc
        // (przywraca skróty Kafla) i Ctrl+Alt+Backspace; klawisze głośności i multimediów działają dalej
        if (m_inhibited) {
            if (ke->key() == Qt::Key_Escape && super) {
                m_superUsed = true;
                emit shortcut(QStringLiteral("RestoreShortcuts"));
                return true;
            }
            if (ke->key() == Qt::Key_Backspace && (ke->modifiers() & Qt::ControlModifier) && (ke->modifiers() & Qt::AltModifier)) {
                qInfo("kafel: Ctrl+Alt+Backspace");
                ::kill(::getpid(), SIGTERM);
                return true;
            }
            if (!action.isEmpty() && !m_recording && combo.endsWith(QLatin1String("Print"))) {
                if (!ke->isAutoRepeat()) emit triggered(action);
                return true;
            }
            return false;
        }
        if (super) m_superUsed = true;
        if (!action.isEmpty() && program) {
            if (!ke->isAutoRepeat()) {
                m_held.append({ ke->nativeScanCode(), action, super ? ke->modifiers() | Qt::MetaModifier : ke->modifiers(), true });
                emit programKey(action, true);
            }
            return true;
        }
        if (!action.isEmpty()) {
            // przytrzymany skrót powtarza się tylko tam, gdzie to przewijanie (inaczej Super+D migałby pulpitem)
            if (!ke->isAutoRepeat() || action == QLatin1String("workspacePrevious") || action == QLatin1String("workspaceNext")
                || action == QLatin1String("zoomIn") || action == QLatin1String("zoomOut")) emit triggered(action);
            return true;
        }
        if (super && !combo.isEmpty()) return true;      // Super+X bez działania nie trafia do aplikacji
        if ((ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab) && (ke->modifiers() & Qt::AltModifier)) {
            m_altSwitching = true;
            const bool back = ke->key() == Qt::Key_Backtab || (ke->modifiers() & Qt::ShiftModifier);
            emit shortcut(back ? QStringLiteral("AltShiftTab") : QStringLiteral("AltTab"));
            return true;
        }
        if (m_escapeCloses && ke->key() == Qt::Key_Escape && !m_altSwitching
            && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier | Qt::ShiftModifier))) {
            emit shortcut(QStringLiteral("Escape"));
            return true;
        }
        if (m_menuOpen && !m_altSwitching && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier | Qt::ShiftModifier))) {
            const char *name = nullptr;
            switch (ke->key()) {
            case Qt::Key_Up: name = "MenuUp"; break;
            case Qt::Key_Down: name = "MenuDown"; break;
            case Qt::Key_Home: name = "MenuHome"; break;
            case Qt::Key_End: name = "MenuEnd"; break;
            case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space: name = "MenuChoose"; break;
            default: break;
            }
            if (name) {
                if (!ke->isAutoRepeat() || ke->key() == Qt::Key_Up || ke->key() == Qt::Key_Down) emit shortcut(QLatin1String(name));
                return true;
            }
        }
        if (m_altSwitching && ke->key() == Qt::Key_Escape) {
            m_altSwitching = false;
            emit shortcut(QStringLiteral("AltEscape"));
            return true;
        }
        // Ctrl+Alt+Backspace: awaryjne zakończenie Kafla (jak w X11) – zawsze działa, także gdy powłoka
        // się zacięła albo nie widać menu; koniec sesji przez SIGTERM (procesy, środowisko, strażnik)
        if (ke->key() == Qt::Key_Backspace && (ke->modifiers() & Qt::ControlModifier) && (ke->modifiers() & Qt::AltModifier)) {
            qInfo("kafel: Ctrl+Alt+Backspace");
            ::kill(::getpid(), SIGTERM);
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::KeyRelease) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (!m_held.isEmpty()) {       // koniec skrótu programu: puszczony klawisz albo którykolwiek z modyfikatorów
            const quint32 sc = ke->nativeScanCode();
            Qt::KeyboardModifiers released;
            if (sc == 50 || sc == 62) released = Qt::ShiftModifier;
            else if (sc == 37 || sc == 105) released = Qt::ControlModifier;
            else if (sc == 64) released = Qt::AltModifier;
            else if (sc == 133 || sc == 134) released = Qt::MetaModifier;
            for (qsizetype i = 0; i < m_held.size(); ++i) {
                Held &h = m_held[i];
                const bool key = h.scan == sc;
                if (key && ke->isAutoRepeat()) return true;
                if (!key && !(h.mods & released)) continue;
                const QString ended = h.down ? h.action : QString();
                h.down = false;
                if (key) m_held.removeAt(i);
                if (!ended.isEmpty()) emit programKey(ended, false);
                if (key) return true;
            }
        }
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

void KeyFilter::releaseHeld()
{
    ScreenReader::instance()->resetKeys();
    InputMethod::instance()->resetKeys();
    const QList<Held> held = std::exchange(m_held, {});
    for (const Held &h : held) if (h.down) emit programKey(h.action, false);
}

void KeyFilter::trackCapsLock(const QKeyEvent *ke)
{
    bool caps = m_caps;
    static const bool exact = QGuiApplication::platformName() == QLatin1String("xcb")
                              || QGuiApplication::platformName().startsWith(QLatin1String("eglfs"));
    if (exact) {
        // stan sprzed klawisza: wciśnięty właśnie Caps Lock go odwraca
        caps = (ke->nativeModifiers() & 0x2) != 0;
        if (ke->key() == Qt::Key_CapsLock) caps = !caps;
    } else if (ke->key() == Qt::Key_CapsLock) {
        caps = !caps;
    } else if (ke->text().size() == 1 && ke->text().at(0).isLetter() && ke->text().toUpper() != ke->text().toLower()) {
        const bool upper = ke->text().at(0).isUpper();
        caps = upper != bool(ke->modifiers() & Qt::ShiftModifier);
    }
    if (caps != m_caps) { m_caps = caps; emit capsLockChanged(); }
}

bool KeyFilter::pointerHeld() const
{
    return QGuiApplication::mouseButtons() != Qt::NoButton || m_touchId >= 0;
}

void KeyFilter::setCursor(int shape)
{
    m_appliedCursor = shape;
    for (QWindow *w : QGuiApplication::topLevelWindows()) {
        w->setCursor(QCursor(shape < 0 ? Qt::ArrowCursor : Qt::CursorShape(shape)));
    }
}
