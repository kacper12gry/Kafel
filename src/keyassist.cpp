#include "keyassist.h"

#include <QVariant>
#include <algorithm>
#include <cmath>
#include <linux/input-event-codes.h>

KeyAssist::KeyAssist(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(10);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &KeyAssist::tick);
}

KeyAssist *KeyAssist::instance()
{
    static KeyAssist self;
    return &self;
}

QString KeyAssist::modName(uint code)
{
    switch (code) {
    case KEY_LEFTSHIFT: case KEY_RIGHTSHIFT: return QStringLiteral("Shift");
    case KEY_LEFTCTRL: case KEY_RIGHTCTRL: return QStringLiteral("Ctrl");
    case KEY_LEFTALT: return QStringLiteral("Alt");
    case KEY_RIGHTALT: return QStringLiteral("AltGr");
    case KEY_LEFTMETA: case KEY_RIGHTMETA: return QStringLiteral("Super");
    default: return {};
    }
}

void KeyAssist::configure(const QVariantMap &a)
{
    m_speed = qBound(200.0, a.value(QStringLiteral("mouseKeysSpeed"), 800).toDouble(), 2000.0);
    const bool sticky = a.value(QStringLiteral("stickyKeys")).toBool(), mouse = a.value(QStringLiteral("mouseKeys")).toBool();
    if (m_mouse && !mouse && !m_pointerMode) stopMouse();
    m_mouse = mouse;
    if (sticky == m_sticky) return;
    m_sticky = sticky;
    if (sticky) return;
    for (const uint code : m_mods.keys())
        if (m_mods.value(code).state != Free && !m_mods.value(code).down) letGo(code);
    for (Mod &m : m_mods) m.state = Free;             // jeszcze trzymane puszczą się same
    emit heldChanged();
}

void KeyAssist::reset()
{
    m_mods.clear();
    m_plain.clear();
    m_eaten.clear();
    m_directions.clear();
    m_pressed = {};
    m_timer.stop();
    m_spent = false;
    emit heldChanged();
}

QVariantList KeyAssist::held() const
{
    QVariantList out;
    for (const uint code : { KEY_LEFTMETA, KEY_RIGHTMETA, KEY_LEFTCTRL, KEY_RIGHTCTRL, KEY_LEFTALT, KEY_RIGHTALT, KEY_LEFTSHIFT, KEY_RIGHTSHIFT })
        if (const Mod m = m_mods.value(code); m.state != Free)
            out << QVariantMap { { QStringLiteral("name"), modName(code) }, { QStringLiteral("locked"), m.state == Locked } };
    return out;
}

void KeyAssist::letGo(uint code)
{
    m_mods[code].state = Free;
    if (m_out.key) m_out.key(code, false);
}

void KeyAssist::use()
{
    for (Mod &m : m_mods) {
        if (m.down) m.used = true;
        if (m.state == Waiting) m_spent = true;
    }
}

void KeyAssist::spend()
{
    if (!m_spent || !m_plain.isEmpty() || m_pressed) return;
    m_spent = false;
    for (const uint code : m_mods.keys())
        if (m_mods.value(code).state == Waiting && !m_mods.value(code).down) letGo(code);
    emit heldChanged();
}

void KeyAssist::key(uint code, bool pressed)
{
    if (!m_out.key) return;
    if (!modName(code).isEmpty()) {
        if (!m_sticky) {
            // stan trzymany też bez klawiszy trwałych: strzałki z Ctrl/Alt/Super zostają skrótami w trybie wskaźnika
            m_mods[code].down = pressed;
            m_out.key(code, pressed);
            return;
        }
        if (pressed) {
            bool chord = !m_plain.isEmpty() || m_pressed;       // naciśnięty razem z innym: trzymanie jak zwykle
            for (Mod &o : m_mods) if (o.down) { o.used = true; chord = true; }
            Mod &m = m_mods[code];
            m.down = true;
            m.used = chord;
            if (m.state == Free) m_out.key(code, true);         // inaczej już jest wciśnięty
            return;
        }
        Mod &m = m_mods[code];
        if (!m.down && m.state == Free) { m_out.key(code, false); return; }      // wciśnięty przed włączeniem albo zerowaniem
        m.down = false;
        const bool super = code == KEY_LEFTMETA || code == KEY_RIGHTMETA;
        if (m.used ? m.state != Locked : (m.state == Locked || (m.state == Waiting && super))) letGo(code);
        else if (!m.used) m.state = m.state == Free ? Waiting : Locked;
        emit heldChanged();
        return;
    }
    if (mouseKey(code, pressed)) return;
    if (pressed) { m_plain.insert(code); use(); }
    else m_plain.remove(code);
    m_out.key(code, pressed);
    if (!pressed) spend();
}

void KeyAssist::mouseButton(bool pressed)
{
    if (pressed) use();
    else spend();
}

// ---------- mysz z klawiatury ----------
void KeyAssist::setPointerMode(bool on)
{
    if (on == m_pointerMode || (on && !available())) return;
    m_pointerMode = on;
    if (!on) stopMouse();
    emit pointerModeChanged();
}

void KeyAssist::stopMouse()
{
    m_directions.clear();
    m_timer.stop();
    for (Qt::MouseButton b : { Qt::LeftButton, Qt::RightButton, Qt::MiddleButton }) press(b, false);
}

void KeyAssist::press(Qt::MouseButton b, bool on)
{
    if (m_pressed.testFlag(b) == on) return;
    m_pressed.setFlag(b, on);
    if (on) use();
    if (m_out.button) m_out.button(b, on);
    if (!on) spend();
}

bool KeyAssist::mouseKey(uint code, bool pressed)
{
    if (!pressed && !m_eaten.contains(code)) return false;       // wciśnięty jako zwykły klawisz
    static const QHash<uint, QPointF> pad {
        { KEY_KP7, { -1, -1 } }, { KEY_KP8, { 0, -1 } }, { KEY_KP9, { 1, -1 } }, { KEY_KP4, { -1, 0 } }, { KEY_KP6, { 1, 0 } },
        { KEY_KP1, { -1, 1 } }, { KEY_KP2, { 0, 1 } }, { KEY_KP3, { 1, 1 } } };
    static const QHash<uint, QPointF> arrows { { KEY_LEFT, { -1, 0 } }, { KEY_RIGHT, { 1, 0 } }, { KEY_UP, { 0, -1 } }, { KEY_DOWN, { 0, 1 } } };
    if (!pressed) {
        m_eaten.remove(code);
        if (m_directions.contains(code)) setDirection(code, {}, false);
        else if (code == KEY_KP5) press(m_button, false);
        else if (code == KEY_ENTER) press(Qt::LeftButton, false);
        else if (code == KEY_DELETE) press(Qt::RightButton, false);
        return true;
    }
    bool command = false;          // Ctrl, Alt albo Super: strzałki to wtedy skrót, nie ruch
    for (auto it = m_mods.cbegin(); it != m_mods.cend(); ++it)
        if ((it->down || it->state != Free) && modName(it.key()) != QLatin1String("Shift")) command = true;

    const auto eat = [&] { m_eaten.insert(code); return true; };
    const auto click = [this](Qt::MouseButton b) { press(b, true); press(b, false); };
    if (m_mouse && !(m_out.numLock && m_out.numLock())) {
        if (pad.contains(code)) { setDirection(code, pad.value(code), true); return eat(); }
        switch (code) {
        case KEY_KP5: press(m_button, true); return eat();
        case KEY_KPPLUS: click(m_button); click(m_button); return eat();
        case KEY_KPSLASH: m_button = Qt::LeftButton; return eat();
        case KEY_KPASTERISK: m_button = Qt::MiddleButton; return eat();
        case KEY_KPMINUS: m_button = Qt::RightButton; return eat();
        case KEY_KP0: press(m_button, true); return eat();       // trzymaj: przeciąganie
        case KEY_KPDOT:
            for (Qt::MouseButton b : { Qt::LeftButton, Qt::RightButton, Qt::MiddleButton }) press(b, false);
            return eat();
        default: break;
        }
    }
    if (!m_pointerMode) return false;
    if (arrows.contains(code) && !command) { setDirection(code, arrows.value(code), true); return eat(); }
    switch (code) {
    case KEY_ENTER: press(Qt::LeftButton, true); return eat();
    case KEY_DELETE: if (command) return false; press(Qt::RightButton, true); return eat();
    case KEY_SPACE: if (command) return false; press(Qt::LeftButton, !m_pressed.testFlag(Qt::LeftButton)); return eat();
    case KEY_PAGEUP: case KEY_PAGEDOWN:
        if (command) return false;
        if (m_out.scroll) m_out.scroll(code == KEY_PAGEUP ? 3 : -3);
        return eat();
    case KEY_ESC: if (command) return false; setPointerMode(false); return eat();
    default: return false;
    }
}

void KeyAssist::setDirection(uint code, const QPointF &d, bool on)
{
    if (!on) {
        m_directions.remove(code);
        if (m_directions.isEmpty()) m_timer.stop();
        return;
    }
    const bool first = m_directions.isEmpty();
    m_directions.insert(code, d);
    if (!first) return;
    m_since.start();
    m_last.start();
    m_timer.start();
    if (m_out.move) m_out.move(d * 2);         // krótkie naciśnięcie = dokładny krok
}

double KeyAssist::speedAt(double seconds, double full)
{
    if (seconds < 0.15) return 0;              // przerwa, żeby pojedynczy krok został pojedynczy
    const double t = std::min(1.0, (seconds - 0.15) / 1.2);
    return 60 + (full - 60) * t * t;
}

void KeyAssist::tick()
{
    const double dt = std::min(0.05, m_last.nsecsElapsed() / 1e9);
    m_last.start();
    QPointF d;
    for (const QPointF &v : std::as_const(m_directions)) d += v;
    const double length = std::hypot(d.x(), d.y()), v = speedAt(m_since.nsecsElapsed() / 1e9, m_speed);
    if (length > 0 && v > 0 && m_out.move) m_out.move(d / length * v * dt);
}
