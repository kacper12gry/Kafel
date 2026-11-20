#include "osk.h"

#include <QGuiApplication>
#include <QHash>
#include <QInputDevice>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWaylandCompositor>
#include <QWaylandKeyboard>
#include <QWaylandSeat>
#include <QWaylandSurface>

namespace {

// Znaki osiągalne Shiftem na układzie polskim (programisty) = amerykańskim: znak → klawisz bez Shifta
const QHash<QChar, int> &shifted()
{
    static const QHash<QChar, int> map {
        { u'!', Qt::Key_1 }, { u'@', Qt::Key_2 }, { u'#', Qt::Key_3 }, { u'$', Qt::Key_4 }, { u'%', Qt::Key_5 },
        { u'^', Qt::Key_6 }, { u'&', Qt::Key_7 }, { u'*', Qt::Key_8 }, { u'(', Qt::Key_9 }, { u')', Qt::Key_0 },
        { u'_', Qt::Key_Minus }, { u'+', Qt::Key_Equal }, { u'{', Qt::Key_BracketLeft }, { u'}', Qt::Key_BracketRight },
        { u'|', Qt::Key_Backslash }, { u':', Qt::Key_Semicolon }, { u'"', Qt::Key_Apostrophe }, { u'<', Qt::Key_Comma },
        { u'>', Qt::Key_Period }, { u'?', Qt::Key_Slash }, { u'~', Qt::Key_QuoteLeft },
    };
    return map;
}

// Klawisz (bez modyfikatorów) dla znaku ASCII na pierwszym poziomie układu; 0 = brak
int plainKey(QChar c)
{
    const char16_t u = c.unicode();
    if (u >= 'a' && u <= 'z') return Qt::Key_A + (u - 'a');
    if (u >= '0' && u <= '9') return Qt::Key_0 + (u - '0');
    switch (u) {
    case ' ': return Qt::Key_Space;
    case '-': return Qt::Key_Minus;
    case '=': return Qt::Key_Equal;
    case '[': return Qt::Key_BracketLeft;
    case ']': return Qt::Key_BracketRight;
    case '\\': return Qt::Key_Backslash;
    case ';': return Qt::Key_Semicolon;
    case '\'': return Qt::Key_Apostrophe;
    case ',': return Qt::Key_Comma;
    case '.': return Qt::Key_Period;
    case '/': return Qt::Key_Slash;
    case '`': return Qt::Key_QuoteLeft;
    default: return 0;
    }
}

} // namespace

Osk *Osk::instance()
{
    static Osk *osk = new Osk;
    return osk;
}

Osk::Osk()
{
    m_forceTablet = qEnvironmentVariableIntValue("KAFEL_TEST_TABLET") == 1;
    if (qApp) qApp->installEventFilter(this);
}

void Osk::setCompositor(QWaylandCompositor *compositor)
{
    m_compositor = compositor;
    // poza trybem KMS (okno, testy) – ekran dotykowy z urządzeń Qt
    for (const QInputDevice *d : QInputDevice::devices())
        if (d->type() == QInputDevice::DeviceType::TouchScreen) setTouchscreen(true);
    auto hook = [this] {
        if (QWaylandSeat *seat = m_compositor->defaultSeat()) {
            connect(seat, &QWaylandSeat::keyboardFocusChanged, this,
                    [this](QWaylandSurface *now, QWaylandSurface *) { focusChanged(now); });
            // fokus znika także bez sygnału fotela (program zamknięty) – zmiana widoczna na klawiaturze
            if (seat->keyboard())
                connect(seat->keyboard(), &QWaylandKeyboard::focusChanged, this, &Osk::focusChanged);
        }
    };
    if (compositor->isCreated()) hook();
    else connect(compositor, &QWaylandCompositor::createdChanged, this, hook);
}

void Osk::focusChanged(QWaylandSurface *surface)
{
    if (surface == m_focus && surface) return;
    disconnect(m_imConn);
    disconnect(m_destroyConn);
    m_focus = surface;
    if (surface)
        m_destroyConn = connect(surface, &QWaylandSurface::surfaceDestroyed, this, [this] { focusChanged(nullptr); });
    // QWaylandInputMethodControl nie jest eksportowany z biblioteki – sygnał i właściwość przez metaobiekt
    if (surface && surface->inputMethodControl())
        m_imConn = connect(reinterpret_cast<QObject *>(surface->inputMethodControl()), SIGNAL(enabledChanged(bool)),
                           this, SLOT(updateTextField()));
    updateTextField();
}

void Osk::updateTextField()
{
    const bool on = m_focus && m_focus->inputMethodControl()
                    && reinterpret_cast<QObject *>(m_focus->inputMethodControl())->property("enabled").toBool();
    if (on == m_textField) return;
    m_textField = on;
    emit textFieldFocusedChanged();
}

void Osk::setTabletMode(bool on)
{
    if (on == m_tabletMode) return;
    m_tabletMode = on;
    qInfo("kafel: tryb tabletu %s", on ? "włączony" : "wyłączony");
    emit tabletModeChanged();
}

void Osk::setTouchscreen(bool present)
{
    if (present == m_touchscreen) return;
    m_touchscreen = present;
    emit touchscreenChanged();
}

void Osk::setLastTouch(bool touch)
{
    if (touch == m_lastTouch) return;
    m_lastTouch = touch;
    emit lastInputTouchChanged();
}

bool Osk::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchBegin:
        setLastTouch(true);
        break;
    case QEvent::MouseButtonPress:
        if (static_cast<QMouseEvent *>(event)->source() == Qt::MouseEventNotSynthesized) setLastTouch(false);
        break;
    case QEvent::KeyPress:
        setLastTouch(false);                 // fizyczna klawiatura (nasze klawisze idą prosto do programu)
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

bool Osk::typeText(const QString &text)
{
    QWaylandSeat *seat = m_compositor ? m_compositor->defaultSeat() : nullptr;
    if (!seat || !seat->keyboardFocus()) return false;
    const bool im = m_textField;
    for (const QChar c : text) {
        int key = 0;
        Qt::KeyboardModifiers mods;
        if (im) {
            // text-input: liczy się tekst; klawisz tylko informacyjnie
            key = plainKey(c.toLower()) ? plainKey(c.toLower()) : Qt::Key_unknown;
        } else if (const int k = plainKey(c)) {
            key = k;
        } else if (c.isUpper() && plainKey(c.toLower())) {
            key = plainKey(c.toLower());
            mods = Qt::ShiftModifier;
        } else if (shifted().contains(c)) {
            key = shifted().value(c);
            mods = Qt::ShiftModifier;
        } else {
            qInfo("kafel: klawiatura ekranowa: „%s” wymaga pola obsługującego text-input", qPrintable(QString(c)));
            continue;
        }
        // nativeScanCode = 0: przy włączonym text-input Qt wysyła commit_string, inaczej klawisz z układu
        QKeyEvent press(QEvent::KeyPress, key, mods, QString(c));
        QKeyEvent release(QEvent::KeyRelease, key, mods, QString(c));
        seat->sendFullKeyEvent(&press);
        seat->sendFullKeyEvent(&release);
        if (mods && seat->keyboard())
            seat->keyboard()->sendKeyModifiers(seat->keyboardFocus()->client(), m_compositor->nextSerial());
    }
    return true;
}

bool Osk::pressKey(int qtKey, bool ctrl)
{
    QWaylandSeat *seat = m_compositor ? m_compositor->defaultSeat() : nullptr;
    if (!seat || !seat->keyboardFocus() || !seat->keyboard()) return false;
    const uint code = seat->keyboard()->keyToScanCode(qtKey);
    if (!code) return false;
    const Qt::KeyboardModifiers mods = ctrl ? Qt::ControlModifier : Qt::NoModifier;
    // kod klawisza podany: zawsze zwykły klawisz (z pominięciem text-input – Backspace itp. nie mają tekstu)
    QKeyEvent press(QEvent::KeyPress, qtKey, mods, code, 0, 0);
    QKeyEvent release(QEvent::KeyRelease, qtKey, mods, code, 0, 0);
    seat->sendFullKeyEvent(&press);
    seat->sendFullKeyEvent(&release);
    if (ctrl)
        seat->keyboard()->sendKeyModifiers(seat->keyboardFocus()->client(), m_compositor->nextSerial());
    return true;
}
