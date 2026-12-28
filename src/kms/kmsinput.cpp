#include "kmsinput.h"
#include "../pointergestures.h"
#include "../osk.h"
#include "../powercontrol.h"
#include "seat.h"
#include "kms.h"
#include "../displays.h"
#include "../gestures.h"
#include "../keyfilter.h"
#include "../keyassist.h"
#include "../screenreader.h"
#include "../remoteinput.h"
#include "../inputcapture.h"

#include <QGuiApplication>
#include <QtMath>
#include <cmath>
#include <QPointingDevice>
#include <QScreen>
#include <QSocketNotifier>
#include <QWindow>
#include <QtGui/private/qguiapplication_p.h>
#include <QtGui/private/qhighdpiscaling_p.h>
#include <qpa/qplatformscreen.h>
#include <QtGui/private/qinputdevicemanager_p_p.h>
#include <QtGui/private/qxkbcommon_p.h>
#include "kms.h"
#include <qpa/qwindowsysteminterface.h>
#include <qpa/qwindowsysteminterface_p.h>

#include <cerrno>
#include <clocale>
#include <ctime>
#include <libinput.h>
#include <libudev.h>
#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>

namespace {
int openRestricted(const char *path, int, void *)
{
    const int fd = Seat::instance()->openDevice(QString::fromLocal8Bit(path));
    return fd >= 0 ? fd : -EACCES;
}
void closeRestricted(int fd, void *) { Seat::instance()->closeDevice(fd); }
const libinput_interface kInterface { openRestricted, closeRestricted };

Qt::MouseButton qtButton(uint code)
{
    switch (code) {
    case BTN_LEFT: return Qt::LeftButton;
    case BTN_RIGHT: return Qt::RightButton;
    case BTN_MIDDLE: return Qt::MiddleButton;
    case BTN_SIDE: return Qt::BackButton;
    case BTN_EXTRA: return Qt::ForwardButton;
    default: return Qt::NoButton;
    }
}
}

KmsInput::KmsInput(Gestures *gestures, QObject *parent) : QObject(parent), m_gestures(gestures)
{
    m_xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    // składanie znaków (Compose, martwe klawisze) według języka systemu; programy robią to same
    if (m_xkb) {
        // en_US.UTF-8 to tabela wspólna dla większości języków (także polskiego); „C” dałoby tylko znaki Latin-1
        const QByteArray locale = setlocale(LC_CTYPE, nullptr);
        for (const char *l : { locale.isEmpty() || locale == "C" || locale.startsWith("C.") ? "en_US.UTF-8" : locale.constData(), "en_US.UTF-8" })
            if (!m_composeTable) m_composeTable = xkb_compose_table_new_from_locale(m_xkb, l, XKB_COMPOSE_COMPILE_NO_FLAGS);
    }
    if (m_composeTable) m_compose = xkb_compose_state_new(m_composeTable, XKB_COMPOSE_STATE_NO_FLAGS);
    m_repeat.setSingleShot(false);
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        m_repeat.setInterval(1000 / qMax(1, m_repeatRate));      // pierwszy raz: opóźnienie, dalej: tempo
        if (m_repeatCode) sendKey(m_repeatCode, true, true);
    });
    m_repeat.setTimerType(Qt::PreciseTimer);
    // podpowiedź położenia po odblokowaniu wskaźnika przez program (src/pointerconstraints.*)
    KeyFilter::setTextFilter([this](quint32 sym, const QString &text, bool repeat) { return composed(sym, text, repeat); });
    PointerInput::setWarp([this](const QPointF &p) { warp(p); });
    // klawisze trwałe i mysz z klawiatury (Dostępność)
    KeyAssist::instance()->setOutput({
        [this](uint code, bool pressed) { sendKey(code, pressed, false); },
        [this](const QPointF &d) {
            timespec now {};
            clock_gettime(CLOCK_MONOTONIC, &now);
            handlePointerMotion({ d, d, quint64(now.tv_sec) * 1000000 + quint64(now.tv_nsec) / 1000 });
        },
        [this](Qt::MouseButton b, bool pressed) { pressButton(b, pressed); },
        [this](int steps) {
            if (QWindow *w = targetWindow(m_pos))
                QWindowSystemInterface::handleWheelEvent(w, QHighDpi::toNativeLocalPosition(m_pos - QPointF(w->geometry().topLeft()), w),
                                                         QHighDpi::toNativeGlobalPosition(m_pos, w), QPoint(), QPoint(0, steps * 120), modifiers());
        },
        [this] { return m_state && xkb_state_led_name_is_active(m_state, XKB_LED_NAME_NUM) > 0; } });
    // zdalne sterowanie (portal RemoteDesktop)
    RemoteInput &remote = RemoteInput::instance();
    remote.key = [this](uint code, bool pressed) {
        // zmiana konsoli tylko z prawdziwej klawiatury: ktoś z daleka zostałby na ekranie, którego nie widzi
        const xkb_keysym_t sym = m_state ? xkb_state_key_get_one_sym(m_state, code + 8) : XKB_KEY_NoSymbol;
        if (sym < XKB_KEY_XF86Switch_VT_1 || sym > XKB_KEY_XF86Switch_VT_12) sendKey(code, pressed, false);
    };
    remote.codes = [this](uint sym) { return codesFor(sym); };
    remote.move = [this, move = KeyAssist::instance()->mover()](const QPointF &d) { m_injected = true; move(d); m_injected = false; };
    InputCapture::instance().warp = [this](const QPointF &p) { warp(p); };
    remote.moveTo = [this](const QPointF &p) { warp(p); };
    remote.button = [this](int button, bool pressed) { if (const Qt::MouseButton b = qtButton(uint(button)); b != Qt::NoButton) pressButton(b, pressed); };
    remote.scroll = [this](const QPointF &d, bool stop) {
        // jak palce na gładziku: kąt to 12 × ruch; ułamki punktu przechodzą na następne zdarzenie
        m_remoteScroll = stop ? QPointF() : m_remoteScroll - d;
        const QPoint pixel(int(m_remoteScroll.x()), int(m_remoteScroll.y()));
        m_remoteScroll -= pixel;
        scroll(pixel, (-d * 12).toPoint(), stop);
    };
    remote.wheel = [this](int x, int y) { scroll({}, QPoint(-x, -y), false); };
    remote.flush = [] { QWindowSystemInterface::flushWindowSystemEvents(); };
    remote.keymap = [this] {
        char *text = m_keymap ? xkb_keymap_get_as_string(m_keymap, XKB_KEYMAP_FORMAT_TEXT_V1) : nullptr;
        const QByteArray out(text);
        free(text);
        return out;
    };
}

void KmsInput::scroll(const QPoint &pixel, const QPoint &angle, bool stop)
{
    if (QWindow *w = targetWindow(m_pos); w && (stop || !pixel.isNull() || !angle.isNull()))
        QWindowSystemInterface::handleWheelEvent(w, QHighDpi::toNativeLocalPosition(m_pos - QPointF(w->geometry().topLeft()), w), QHighDpi::toNativeGlobalPosition(m_pos, w),
                                                 pixel, angle, modifiers(), stop ? Qt::ScrollEnd : Qt::NoScrollPhase);
}

// Klawisz, który w bieżącym układzie daje ten symbol, poprzedzony Shiftem i AltGr, których jeszcze nikt nie trzyma. Puste = nie ma go w układzie
QList<uint> KmsInput::codesFor(uint sym) const
{
    if (!m_state) return {};
    const auto bit = [this](const char *name) { const xkb_mod_index_t i = xkb_keymap_mod_get_index(m_keymap, name); return i == XKB_MOD_INVALID ? 0u : 1u << i; };
    const xkb_mod_mask_t shift = bit(XKB_MOD_NAME_SHIFT), third = bit("Mod5"), held = xkb_state_serialize_mods(m_state, XKB_STATE_MODS_EFFECTIVE);
    const xkb_layout_index_t layout = xkb_state_serialize_layout(m_state, XKB_STATE_LAYOUT_EFFECTIVE);
    uint best = 0, bestNeed = 0, altGr = 0;
    int cost = 99;
    for (xkb_keycode_t kc = std::max<xkb_keycode_t>(9, xkb_keymap_min_keycode(m_keymap)); kc <= xkb_keymap_max_keycode(m_keymap); ++kc) {
        const xkb_layout_index_t count = xkb_keymap_num_layouts_for_key(m_keymap, kc);
        if (!count) continue;
        const xkb_layout_index_t at = layout < count ? layout : 0;
        for (xkb_level_index_t level = 0; level < xkb_keymap_num_levels_for_key(m_keymap, kc, at); ++level) {
            const xkb_keysym_t *syms = nullptr;
            if (xkb_keymap_key_get_syms_by_level(m_keymap, kc, at, level, &syms) != 1) continue;
            if (!altGr && level == 0 && syms[0] == XKB_KEY_ISO_Level3_Shift) altGr = kc;
            if (syms[0] != sym) continue;
            xkb_mod_mask_t masks[16];
            const size_t n = xkb_keymap_key_get_mods_for_level(m_keymap, kc, at, level, masks, 16);
            for (size_t i = 0; i < n; ++i) {
                const uint need = masks[i] & ~held;
                const int price = qPopulationCount(need) * 2 + int(level);
                if ((need & ~(shift | third)) || price >= cost) continue;
                best = kc; bestNeed = need; cost = price;
            }
        }
    }
    if (!best || ((bestNeed & third) && !altGr)) return {};
    QList<uint> out;
    if (bestNeed & shift) out << KEY_LEFTSHIFT;
    if (bestNeed & third) out << altGr - 8;
    return out << best - 8;
}

KmsInput::~KmsInput()
{
    const auto changed = RemoteInput::instance().changed;
    RemoteInput::instance() = {};
    RemoteInput::instance().changed = changed;
    InputCapture::instance().warp = nullptr;
    if (m_captureState) xkb_state_unref(m_captureState);
    PointerInput::setWarp({});
    KeyAssist::instance()->setOutput({});
    KeyFilter::setTextFilter({});
    if (m_compose) xkb_compose_state_unref(m_compose);
    if (m_composeTable) xkb_compose_table_unref(m_composeTable);
    if (m_li) libinput_unref(m_li);
    if (m_udev) udev_unref(m_udev);
    if (m_state) xkb_state_unref(m_state);
    if (m_keymap) xkb_keymap_unref(m_keymap);
    if (m_xkb) xkb_context_unref(m_xkb);
}

void KmsInput::setKeymap(const QString &layout, const QString &variant, const QString &options)
{
    const QByteArray l = (layout.isEmpty() ? QStringLiteral("us") : layout).toUtf8(), v = variant.toUtf8(), o = options.toUtf8();
    const xkb_rule_names names { "evdev", "pc105", l.constData(), v.constData(), o.constData() };
    xkb_keymap *km = xkb_keymap_new_from_names(m_xkb, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!km) {
        qWarning("kafel: KMS: nieprawidłowy układ klawiatury %s(%s) – zostaje poprzedni", l.constData(), v.constData());
        return;
    }
    if (m_keymap) xkb_keymap_unref(m_keymap);
    m_keymap = km;
    newState();
    // zmieniona mapa zaczyna od pierwszego układu – tak samo robi QWaylandKeyboard, więc programy i Kafel są zgodne
    const xkb_mod_mask_t locked = xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LOCKED);
    xkb_state_update_mask(m_state, 0, 0, locked, 0, 0, 0);
    updateLeds();
    if (const auto changed = RemoteInput::instance().changed) changed();
}

void KmsInput::newState()
{
    // Caps Lock, Num Lock i wybrany układ zostają – QWaylandKeyboard (stan u programów) też ich nie zeruje
    const xkb_mod_mask_t locked = m_state ? xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LOCKED) : 0;
    const xkb_layout_index_t layout = m_state ? xkb_state_serialize_layout(m_state, XKB_STATE_LAYOUT_LOCKED) : 0;
    if (m_state) xkb_state_unref(m_state);
    m_state = xkb_state_new(m_keymap);
    xkb_state_update_mask(m_state, 0, 0, locked, 0, 0, layout);
    if (m_compose) xkb_compose_state_reset(m_compose);
    KeyAssist::instance()->reset();
    ScreenReader::instance()->resetKeys();
}

void KmsInput::updateLeds()
{
    if (!m_state) return;
    int leds = 0;
    if (xkb_state_led_name_is_active(m_state, XKB_LED_NAME_CAPS) > 0) leds |= LIBINPUT_LED_CAPS_LOCK;
    if (xkb_state_led_name_is_active(m_state, XKB_LED_NAME_NUM) > 0) leds |= LIBINPUT_LED_NUM_LOCK;
    if (xkb_state_led_name_is_active(m_state, XKB_LED_NAME_SCROLL) > 0) leds |= LIBINPUT_LED_SCROLL_LOCK;
    for (auto it = m_deviceKinds.cbegin(); it != m_deviceKinds.cend(); ++it)
        if (it.value() & 2) libinput_device_led_update(static_cast<libinput_device *>(it.key()), libinput_led(leds));
}

void KmsInput::turnNumLockOn()
{
    // Zwykłą drogą klawisza: stan Num Lock mają osobno Kafel i QWaylandKeyboard (u programów), a ten drugi zmienia go
    // tylko po zdarzeniu. Potrzebne jest okno powłoki, więc czekamy, aż się pokaże.
    auto *t = new QTimer(this);
    connect(t, &QTimer::timeout, this, [this, t] {
        if (!m_state || !QGuiApplication::focusWindow()) return;
        t->deleteLater();
        t->stop();
        if (xkb_state_led_name_is_active(m_state, XKB_LED_NAME_NUM) != 0) return;     // już włączony albo układ go nie ma
        sendKey(KEY_NUMLOCK, true, false);
        sendKey(KEY_NUMLOCK, false, false);
    });
    t->start(100);
}

// Tekst klawisza po złożeniu: "" w trakcie, gotowy znak na końcu. Klawisz i tak idzie dalej, bo program z fokusem składa sam.
// Wołane z KeyFilter, a nie przed wysłaniem zdarzenia: QtWaylandCompositor po drodze liczy tekst klawisza od nowa.
QString KmsInput::composed(uint32_t sym, const QString &text, bool autoRepeat)
{
    if (autoRepeat) return m_composeText.isNull() ? text : m_composeText;
    m_composeText = QString();
    const QString out = feedCompose(sym, text);
    if (out != text) m_composeText = out.isNull() ? QStringLiteral("") : out;       // przytrzymany klawisz powtarza to samo
    return out;
}

QString KmsInput::feedCompose(uint32_t sym, const QString &text)
{
    if (!m_compose || xkb_compose_state_feed(m_compose, sym) == XKB_COMPOSE_FEED_IGNORED) return text;
    switch (xkb_compose_state_get_status(m_compose)) {
    case XKB_COMPOSE_COMPOSING: return QString();
    case XKB_COMPOSE_CANCELLED: xkb_compose_state_reset(m_compose); return QString();
    case XKB_COMPOSE_COMPOSED: {
        char buffer[64];
        const int n = xkb_compose_state_get_utf8(m_compose, buffer, sizeof buffer);
        xkb_compose_state_reset(m_compose);
        return QString::fromUtf8(buffer, qBound(0, n, int(sizeof buffer) - 1));
    }
    default: return text;
    }
}

void KmsInput::setKeyRepeat(int delay, int rate)
{
    m_repeatDelay = delay;
    m_repeatRate = rate;
    if (rate <= 0) { m_repeat.stop(); m_repeatCode = 0; }
}

void KmsInput::setPointerConfig(const QVariantMap &mouse, const QVariantMap &touchpad)
{
    m_mouseConfig = mouse;
    m_touchpadConfig = touchpad;
    for (auto it = m_deviceKinds.cbegin(); it != m_deviceKinds.cend(); ++it) configurePointer(static_cast<libinput_device *>(it.key()));
}

namespace {
bool isTouchpad(libinput_device *dev) { return libinput_device_config_tap_get_finger_count(dev) > 0; }
}

void KmsInput::configurePointer(libinput_device *dev) const
{
    // tablet graficzny: „leworęczny” obraca go o 180° – to nie jest ustawienie myszy
    if (!libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_POINTER)
        || libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_TABLET_TOOL)) return;
    const bool pad = isTouchpad(dev);
    const QVariantMap &c = pad ? m_touchpadConfig : m_mouseConfig;
    auto on = [&c](const char *key, bool def) { return c.value(QLatin1String(key), def).toBool(); };
    if (libinput_device_config_accel_is_available(dev)) {
        libinput_device_config_accel_set_speed(dev, c.value(QStringLiteral("speed"), 0.0).toDouble());
        if (!pad) {
            const auto profile = on("acceleration", true) ? LIBINPUT_CONFIG_ACCEL_PROFILE_ADAPTIVE : LIBINPUT_CONFIG_ACCEL_PROFILE_FLAT;
            if (libinput_device_config_accel_get_profiles(dev) & profile) libinput_device_config_accel_set_profile(dev, profile);
        }
    }
    if (libinput_device_config_scroll_has_natural_scroll(dev))
        libinput_device_config_scroll_set_natural_scroll_enabled(dev, on("natural", false));
    if (libinput_device_config_left_handed_is_available(dev)) libinput_device_config_left_handed_set(dev, on("leftHanded", false));
    if (!pad) return;
    libinput_device_config_tap_set_enabled(dev, on("tap", true) ? LIBINPUT_CONFIG_TAP_ENABLED : LIBINPUT_CONFIG_TAP_DISABLED);
    if (libinput_device_config_dwt_is_available(dev))
        libinput_device_config_dwt_set_enabled(dev, on("dwt", true) ? LIBINPUT_CONFIG_DWT_ENABLED : LIBINPUT_CONFIG_DWT_DISABLED);
    // naciśnięcie dwoma palcami = prawy przycisk; inaczej domyślnie dla urządzenia (zwykle prawy dolny róg)
    const auto click = on("clickFinger", false) ? LIBINPUT_CONFIG_CLICK_METHOD_CLICKFINGER : libinput_device_config_click_get_default_method(dev);
    if (libinput_device_config_click_get_methods(dev) & click) libinput_device_config_click_set_method(dev, click);
    if (libinput_device_config_send_events_get_modes(dev) & LIBINPUT_CONFIG_SEND_EVENTS_DISABLED_ON_EXTERNAL_MOUSE)
        libinput_device_config_send_events_set_mode(dev, on("offWithMouse", false) ? LIBINPUT_CONFIG_SEND_EVENTS_DISABLED_ON_EXTERNAL_MOUSE
                                                                                  : LIBINPUT_CONFIG_SEND_EVENTS_ENABLED);
}

bool KmsInput::start()
{
    if (!m_keymap) setKeymap(QString(), QString(), QString());
    m_udev = udev_new();
    m_li = libinput_udev_create_context(&kInterface, this, m_udev);
    if (!m_li || libinput_udev_assign_seat(m_li, Seat::instance()->name().toUtf8().constData()) != 0) {
        qWarning("kafel: KMS: libinput nie wystartował – brak wejścia");
        return false;
    }
    if (const QScreen *s = QGuiApplication::primaryScreen()) m_pos = s->geometry().center();
    m_notifier = new QSocketNotifier(libinput_get_fd(m_li), QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &KmsInput::dispatch);
    dispatch();

    if (!m_touchDevice) {
        m_touchDevice = new QPointingDevice(QStringLiteral("kafel-touch"), 1, QInputDevice::DeviceType::TouchScreen,
                                            QPointingDevice::PointerType::Finger,
                                            QInputDevice::Capability::Position | QInputDevice::Capability::Area, 10, 0,
                                            Seat::instance()->name(), QPointingDeviceUniqueId(), this);
        QWindowSystemInterface::registerInputDevice(m_touchDevice);
    }
    return true;
}

void KmsInput::suspend()
{
    if (const InputCapture &c = InputCapture::instance(); c.active) c.giveBack();
    m_repeat.stop();
    m_repeatCode = 0;
    m_buttons = Qt::NoButton;
    if (PointerGestures *app = PointerGestures::instance()) app->end(true);
    cancelTouch();
    if (m_li) libinput_suspend(m_li);
    // wciśnięte klawisze po powrocie zaczynają się od zera (puszczone Ctrl/Alt z kombinacji przełączania)
    if (m_keymap) newState();
}

void KmsInput::resume()
{
    if (m_li) libinput_resume(m_li);
    dispatch();
}

void KmsInput::dispatch()
{
    if (!m_li) return;
    libinput_dispatch(m_li);
    while (libinput_event *ev = libinput_get_event(m_li)) {
        handle(ev);
        libinput_event_destroy(ev);
    }
}

void KmsInput::handle(libinput_event *ev)
{
    const auto type = libinput_event_get_type(ev);
    if (type == LIBINPUT_EVENT_SWITCH_TOGGLE) {        // także przy wygaszonym ekranie; samo niczego nie budzi
        auto *sw = libinput_event_get_switch_event(ev);
        const bool on = libinput_event_switch_get_switch_state(sw) == LIBINPUT_SWITCH_STATE_ON;
        // laptop 2 w 1: ekran odchylony (tryb tabletu) – klawiatura ekranowa pokazuje się sama
        if (libinput_event_switch_get_switch(sw) == LIBINPUT_SWITCH_TABLET_MODE) Osk::instance()->setTabletMode(on);
        else if (PowerControl::instance()) PowerControl::instance()->setLidClosed(on);
        return;
    }
    if (Kms::blanked() && type != LIBINPUT_EVENT_DEVICE_ADDED && type != LIBINPUT_EVENT_DEVICE_REMOVED) {
        // wygaszony ekran: zdarzenie tylko budzi (klawisz, przycisk, ruch, dotyk), puszczenia są pomijane
        bool wakes = true;
        if (type == LIBINPUT_EVENT_KEYBOARD_KEY)
            wakes = libinput_event_keyboard_get_key_state(libinput_event_get_keyboard_event(ev)) == LIBINPUT_KEY_STATE_PRESSED;
        else if (type == LIBINPUT_EVENT_POINTER_BUTTON)
            wakes = libinput_event_pointer_get_button_state(libinput_event_get_pointer_event(ev)) == LIBINPUT_BUTTON_STATE_PRESSED;
        else if (type == LIBINPUT_EVENT_TOUCH_UP || type == LIBINPUT_EVENT_TOUCH_FRAME || type == LIBINPUT_EVENT_TOUCH_CANCEL)
            wakes = false;
        // Palce sprzed wygaszenia: ich podniesienia programy już nie zobaczą. Zapamiętane zostałyby na zawsze i każde
        // następne stuknięcie dochodziłoby jako dwa palce.
        if (type >= LIBINPUT_EVENT_TOUCH_DOWN && type <= LIBINPUT_EVENT_TOUCH_FRAME) cancelTouch();
        if (wakes) Kms::wake();
        return;
    }
    switch (type) {
    case LIBINPUT_EVENT_DEVICE_ADDED: deviceChanged(ev, true); break;
    case LIBINPUT_EVENT_DEVICE_REMOVED: deviceChanged(ev, false); break;
    case LIBINPUT_EVENT_TABLET_TOOL_PROXIMITY:
    case LIBINPUT_EVENT_TABLET_TOOL_AXIS:
    case LIBINPUT_EVENT_TABLET_TOOL_TIP:
    case LIBINPUT_EVENT_TABLET_TOOL_BUTTON: handleTablet(ev); break;
    case LIBINPUT_EVENT_KEYBOARD_KEY: handleKey(ev); break;
    case LIBINPUT_EVENT_POINTER_MOTION: {
        auto *p = libinput_event_get_pointer_event(ev);
        handlePointerMotion({ QPointF(libinput_event_pointer_get_dx(p), libinput_event_pointer_get_dy(p)),
                              QPointF(libinput_event_pointer_get_dx_unaccelerated(p),
                                      libinput_event_pointer_get_dy_unaccelerated(p)),
                              libinput_event_pointer_get_time_usec(p) });
        break;
    }
    case LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE: handlePointerAbsolute(ev); break;
    case LIBINPUT_EVENT_POINTER_BUTTON: handleButton(ev); break;
    case LIBINPUT_EVENT_POINTER_SCROLL_WHEEL:
    case LIBINPUT_EVENT_POINTER_SCROLL_FINGER:
    case LIBINPUT_EVENT_POINTER_SCROLL_CONTINUOUS: handleScroll(ev); break;
    case LIBINPUT_EVENT_TOUCH_DOWN:
    case LIBINPUT_EVENT_TOUCH_MOTION:
    case LIBINPUT_EVENT_TOUCH_UP:
    case LIBINPUT_EVENT_TOUCH_FRAME:
    case LIBINPUT_EVENT_TOUCH_CANCEL: handleTouch(ev); break;
    case LIBINPUT_EVENT_GESTURE_SWIPE_BEGIN:
    case LIBINPUT_EVENT_GESTURE_SWIPE_UPDATE:
    case LIBINPUT_EVENT_GESTURE_SWIPE_END:
    case LIBINPUT_EVENT_GESTURE_PINCH_BEGIN:
    case LIBINPUT_EVENT_GESTURE_PINCH_UPDATE:
    case LIBINPUT_EVENT_GESTURE_PINCH_END:
    case LIBINPUT_EVENT_GESTURE_HOLD_BEGIN:
    case LIBINPUT_EVENT_GESTURE_HOLD_END: handleGesture(ev); break;
    default: break;
    }
}

// Liczba urządzeń dla Qt: kursor sprzętowy eglfs pokazuje się tylko, gdy Qt „widzi” mysz (QInputDeviceManager);
// wejście eglfs jest wyłączone (obsługuje je KmsInput), więc liczby podajemy sami.
void KmsInput::deviceChanged(libinput_event *ev, bool added)
{
    libinput_device *dev = libinput_event_get_device(ev);
    if (added) {
        int kind = 0;
        if (libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_POINTER)
            || libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_TABLET_TOOL)) kind |= 1;
        if (libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_KEYBOARD)) kind |= 2;
        if (libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_TOUCH)) kind |= 4;
        m_deviceKinds.insert(dev, kind);
        if (kind & 2) updateLeds();
        if (libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_TABLET_TOOL)) TabletInput::deviceAdded(tabletDevice(dev));
        configurePointer(dev);
        // libinput zgłasza zaraz po dodaniu tylko pokrywę zamkniętą – po powrocie z innej konsoli stary stan mógł minąć
        if (PowerControl::instance() && libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_SWITCH)
            && libinput_device_switch_has_switch(dev, LIBINPUT_SWITCH_LID) > 0) PowerControl::instance()->setLidClosed(false);
        qInfo("kafel: KMS: urządzenie wejścia %s", libinput_device_get_name(dev));
    } else {
        if (libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_TABLET_TOOL)) TabletInput::deviceRemoved(dev);
        m_deviceKinds.remove(dev);
    }
    int pointers = 0, keyboards = 0, touch = 0;
    for (int k : std::as_const(m_deviceKinds)) {
        if (k & 1) ++pointers;
        if (k & 2) ++keyboards;
        if (k & 4) ++touch;
    }
    Osk::instance()->setTouchscreen(touch > 0);
    auto *mgr = QInputDeviceManagerPrivate::get(QGuiApplicationPrivate::inputDeviceManager());
    mgr->setDeviceCount(QInputDeviceManager::DeviceTypePointer, pointers);
    mgr->setDeviceCount(QInputDeviceManager::DeviceTypeKeyboard, keyboards);
    mgr->setDeviceCount(QInputDeviceManager::DeviceTypeTouch, touch);
}

// Ekran, na którym działa dotyk: panel, a gdy panel powtarza obraz głównego – główny
static const QScreen *touchTarget()
{
    const QScreen *panel = Kms::touchScreen();
    return ActiveScreens::isMirror(panel) ? QGuiApplication::primaryScreen() : panel;
}

// Ekran dotykowy i rysik pokrywają cały panel. Gdy tryb ma inne proporcje niż panel (np. 1920×1080 na 1920×1200),
// obraz zajmuje tylko część panelu (pasy) – Kms::panelImageArea() mówi którą; tu przeliczamy na ekran.
QPointF KmsInput::panelToScreen(double nx, double ny) const
{
    const QScreen *ts = Kms::touchScreen();
    const QScreen *target = touchTarget();
    const QRectF g = target ? QRectF(target->geometry()) : screenGeometry();
    const QRectF a = Kms::panelImageArea();
    QPointF at = Kms::toContent({ qBound(0.0, (nx - a.x()) / a.width(), 1.0), qBound(0.0, (ny - a.y()) / a.height(), 1.0) }, Kms::rotationOf(ts));
    if (target != ts && ts && target) {
        // panel powtarza obraz głównego: dotyk trafia w to, co pod palcem widać
        const QSizeF glass = ts->handle()->geometry().size();
        const QRectF p = ActiveScreens::fitted(target->handle()->geometry().size(), glass);
        at = QPointF(qBound(0.0, (at.x() * glass.width() - p.x()) / p.width(), 1.0), qBound(0.0, (at.y() * glass.height() - p.y()) / p.height(), 1.0));
    }
    return QPointF(g.left() + at.x() * (g.width() - 1), g.top() + at.y() * (g.height() - 1));
}

QRectF KmsInput::screenGeometry() const
{
    QRect r;
    for (const QScreen *s : ActiveScreens::list()) r |= s->geometry();
    return r.isEmpty() ? QRectF(0, 0, 1024, 768) : QRectF(r);
}

// Ruch myszy przy kilku ekranach: punkt poza wszystkimi ekranami (np. obok niższego monitora) zostaje na brzegu
// ekranu, z którego przyszedł
QPointF KmsInput::clampToScreens(const QPointF &from, const QPointF &to) const
{
    const QList<QScreen *> screens = ActiveScreens::list();
    if (screens.isEmpty()) return to;
    const QScreen *src = nullptr;
    for (const QScreen *s : screens)
        if (QRectF(s->geometry()).contains(from)) { src = s; break; }
    if (!src) src = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen() : screens.first();
    const QRectF g = src->geometry();
    if (g.contains(to)) return to;
    // na sąsiedni ekran: w pikselach, bo przy skali ekrany we współrzędnych Kafla nie stykają się (Qt skaluje
    // rozmiar ekranu, ale nie jego położenie)
    const QPointF pixels = g.topLeft() + (to - g.topLeft()) * src->devicePixelRatio();
    for (const QScreen *s : screens)
        if (s != src && QRectF(s->handle()->geometry()).contains(pixels)) return fromPixels(pixels);
    return QPointF(qBound(g.left(), to.x(), g.left() + g.width() - 1), qBound(g.top(), to.y(), g.top() + g.height() - 1));
}

QPointF KmsInput::fromPixels(const QPointF &pixels)
{
    const QScreen *best = nullptr;
    QPointF at;
    double distance = 0;
    for (const QScreen *s : ActiveScreens::list()) {
        const QRectF g = s->handle()->geometry();
        const QPointF in(qBound(g.left(), pixels.x(), g.right() - 1), qBound(g.top(), pixels.y(), g.bottom() - 1));
        const double d = QPointF(in - pixels).manhattanLength();
        if (!best || d < distance) { best = s; at = in; distance = d; }
    }
    if (!best) return pixels;
    const QPointF origin = best->handle()->geometry().topLeft();
    return QPointF(best->geometry().topLeft()) + (at - origin) / best->devicePixelRatio();
}

QWindow *KmsInput::targetWindow(const QPointF &global) const
{
    if (QWindow *w = QGuiApplication::topLevelAt(QPoint(qFloor(global.x()), qFloor(global.y())))) return w;
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (w->isVisible()) return w;
    return nullptr;
}

Qt::KeyboardModifiers KmsInput::modifiers() const
{
    return m_state ? QXkbCommon::modifiers(m_state) : Qt::NoModifier;
}

// ---------- klawiatura ----------
void KmsInput::handleKey(libinput_event *ev)
{
    auto *k = libinput_event_get_keyboard_event(ev);
    const uint32_t code = libinput_event_keyboard_get_key(k);
    const bool pressed = libinput_event_keyboard_get_key_state(k) == LIBINPUT_KEY_STATE_PRESSED;
    const uint32_t count = libinput_event_keyboard_get_seat_key_count(k);
    if ((pressed && count != 1) || (!pressed && count != 0)) return;     // ten sam klawisz na dwóch klawiaturach
    if (code == KEY_POWER) {
        // Laptopy zgłaszają jedno naciśnięcie z dwóch urządzeń (przycisk ACPI i klawiatura), a ACPI od razu z puszczeniem –
        // drugie zgłoszenie zamknęłoby menu zasilania otwarte przez pierwsze.
        libinput_device *dev = libinput_event_get_device(ev);
        const uint32_t now = libinput_event_keyboard_get_time(k);
        if (!pressed && dev == m_powerSkip) { m_powerSkip = nullptr; return; }
        if (pressed) {
            const bool echo = m_powerDevice && dev != m_powerDevice && now - m_powerTime < 1000;
            qInfo("kafel: przycisk zasilania: %s%s", libinput_device_get_name(dev), echo ? " (powtórka – pominięta)" : "");
            if (echo) { m_powerSkip = dev; return; }
            m_powerDevice = dev;
            m_powerTime = now;
        }
    }
    if (code != KEY_POWER && captureKey(code, pressed)) return;
    KeyAssist::instance()->key(code, pressed);
}

void KmsInput::beginCapture()
{
    if (m_captureState) xkb_state_unref(m_captureState);
    m_captureState = m_keymap ? xkb_state_new(m_keymap) : nullptr;
    if (!m_captureState) return;
    const xkb_mod_mask_t locked = xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LOCKED);
    const xkb_layout_index_t layout = xkb_state_serialize_layout(m_state, XKB_STATE_LAYOUT_LOCKED);
    xkb_state_update_mask(m_captureState, 0, 0, locked, 0, 0, layout);
    if (const auto &c = InputCapture::instance(); locked || layout) c.modifiers(0, 0, locked, layout);
}

bool KmsInput::captureKey(uint code, bool pressed)
{
    const InputCapture &c = InputCapture::instance();
    if (!pressed && !m_capturedKeys.remove(code)) return false;       // naciśnięty jeszcze na tym komputerze
    if (pressed) {
        if (!c.active) return false;
        const auto held = [this](uint a, uint b) { return m_capturedKeys.contains(a) || m_capturedKeys.contains(b); };
        const int console = code >= KEY_F1 && code <= KEY_F10 ? int(code - KEY_F1) + 1 : code == KEY_F11 ? 11 : code == KEY_F12 ? 12 : 0;
        const bool vt = console && held(KEY_LEFTCTRL, KEY_RIGHTCTRL) && held(KEY_LEFTALT, KEY_LEFTALT);
        const bool back = code == KEY_ESC && held(KEY_LEFTMETA, KEY_RIGHTMETA);
        m_capturedKeys.insert(code);
        if (back || vt) {                                             // te skróty należą do tego komputera zawsze
            c.giveBack();
            if (vt) Seat::instance()->switchSession(console);
            return true;
        }
    }
    if (!c.active) return true;
    c.key(code, pressed);
    if (m_captureState && xkb_state_update_key(m_captureState, code + 8, pressed ? XKB_KEY_DOWN : XKB_KEY_UP) & (XKB_STATE_MODS_EFFECTIVE | XKB_STATE_LAYOUT_EFFECTIVE))
        c.modifiers(xkb_state_serialize_mods(m_captureState, XKB_STATE_MODS_DEPRESSED), xkb_state_serialize_mods(m_captureState, XKB_STATE_MODS_LATCHED),
                    xkb_state_serialize_mods(m_captureState, XKB_STATE_MODS_LOCKED), xkb_state_serialize_layout(m_captureState, XKB_STATE_LAYOUT_EFFECTIVE));
    return true;
}

bool KmsInput::captureButton(uint code, bool pressed)
{
    const InputCapture &c = InputCapture::instance();
    if (pressed ? !c.active : !m_capturedButtons.remove(code)) return false;
    if (pressed) m_capturedButtons.insert(code);
    if (c.active) c.button(code, pressed);
    return true;
}

void KmsInput::sendKey(uint32_t code, bool pressed, bool autoRepeat)
{
    if (!m_state) return;
    const xkb_keycode_t kc = code + 8;
    const xkb_keysym_t sym = xkb_state_key_get_one_sym(m_state, kc);

    // Ctrl+Alt+F1…F12 (XF86Switch_VT_n w układzie evdev): przełączenie konsoli, nie trafia do programów
    if (pressed && !autoRepeat && sym >= XKB_KEY_XF86Switch_VT_1 && sym <= XKB_KEY_XF86Switch_VT_12) {
        Seat::instance()->switchSession(int(sym - XKB_KEY_XF86Switch_VT_1 + 1));
        return;
    }

    const QString text = QXkbCommon::lookupString(m_state, kc);
    // klawisz czytnika ekranu: bez zmiany stanu xkb (Caps Lock z poleceniem niczego nie przełącza) i bez programów
    if (ScreenReader *reader = ScreenReader::instance();
        reader->key(kc, sym, xkb_state_serialize_mods(m_state, XKB_STATE_MODS_EFFECTIVE), text, pressed, autoRepeat)) {
        if (!autoRepeat) repeatKey(code, pressed && !reader->isModifier(sym), pressed);
        return;
    }

    const Qt::KeyboardModifiers mods = QXkbCommon::modifiers(m_state, sym);
    const int qtKey = QXkbCommon::keysymToQtKey(sym, mods, m_state, kc);
    // nativeModifiers: bit 0x2 = Caps Lock włączony (jak LockMask w X11) – stan sprzed tego klawisza;
    // z tego KeyFilter wie, czy ostrzec o Caps Lock na ekranie blokady
    const quint32 nativeMods = xkb_state_mod_name_is_active(m_state, XKB_MOD_NAME_CAPS, XKB_STATE_MODS_LOCKED) > 0 ? 0x2 : 0;
    if (QWindow *w = QGuiApplication::focusWindow() ? QGuiApplication::focusWindow() : targetWindow(m_pos))
        QWindowSystemInterface::handleExtendedKeyEvent(w, pressed ? QEvent::KeyPress : QEvent::KeyRelease, qtKey, mods,
                                                       kc, sym, nativeMods, text, autoRepeat);
    if (autoRepeat) return;
    if (xkb_state_update_key(m_state, kc, pressed ? XKB_KEY_DOWN : XKB_KEY_UP) & XKB_STATE_LEDS) updateLeds();

    repeatKey(code, true, pressed);
}

void KmsInput::repeatKey(uint32_t code, bool repeats, bool pressed)
{
    if (pressed && repeats && m_repeatRate > 0 && xkb_keymap_key_repeats(m_keymap, code + 8)) {
        m_repeatCode = code;
        m_repeat.start(m_repeatDelay);
    } else if (!pressed && code == m_repeatCode) {
        m_repeat.stop();
        m_repeatCode = 0;
    }
}

// ---------- wskaźnik ----------
Kms::PointerAt KmsInput::pointerAt() const
{
    for (QScreen *s : ActiveScreens::list())
        if (QRectF(s->geometry()).contains(m_pos))
            return { s, ((m_pos - QPointF(s->geometry().topLeft())) * s->devicePixelRatio()).toPoint() + s->handle()->geometry().topLeft() };
    return {};
}

void KmsInput::holdPointer()
{
    m_heldScreen = nullptr;
    m_heldPixels = QPointF(-1, -1);
    for (QScreen *s : ActiveScreens::list())
        if (QRectF(s->geometry()).contains(m_pos)) {
            m_heldScreen = s;
            m_heldPixels = (m_pos - QPointF(s->geometry().topLeft())) * s->devicePixelRatio();
        }
}

void KmsInput::turnHeld(QScreen *screen, int from, int to)
{
    if (screen != m_heldScreen) return;
    const QSizeF before = screen->handle()->geometry().size();
    const QSizeF after = (from + to) % 180 ? before.transposed() : before;
    const QPointF at = Kms::toContent(Kms::toPanel({ m_heldPixels.x() / before.width(), m_heldPixels.y() / before.height() }, from), to);
    m_heldPixels = QPointF(at.x() * after.width(), at.y() * after.height());
}

void KmsInput::screensChanged()
{
    if (QScreen *s = m_heldScreen; s && ActiveScreens::isUsed(s)) m_pos = QPointF(s->geometry().topLeft()) + m_heldPixels / s->devicePixelRatio();
    else if (m_heldPixels != QPointF(-1, -1) && QGuiApplication::primaryScreen()) m_pos = QGuiApplication::primaryScreen()->geometry().center();
    m_heldScreen = nullptr;
    m_heldPixels = QPointF(-1, -1);
    m_pos = clampToScreens(m_pos, m_pos);
    sendMouse(Qt::NoButton, QEvent::MouseMove);
}

void KmsInput::sendMouse(Qt::MouseButton button, QEvent::Type type)
{
    // przycisk wciśnięty: wszystko do okna, w którym go wciśnięto (przeciąganie okna na drugi ekran)
    QWindow *w = m_grab ? m_grab.data() : targetWindow(m_pos);
    if (!w) return;
    if (type == QEvent::MouseButtonPress) {
        if (!m_grab) m_grab = w;
        // klawiatura idzie do okna z fokusem – kliknięcie na innym ekranie przenosi fokus do jego okna
        if (QGuiApplication::focusWindow() != w) QWindowSystemInterface::handleFocusWindowChanged(w, Qt::MouseFocusReason);
    }
    if (type == QEvent::MouseButtonRelease && m_buttons == Qt::NoButton) m_grab = nullptr;
    // Qt przyjmuje piksele i sam dzieli je przez skalę (KAFEL_SCALE)
    const QPointF local = QHighDpi::toNativeLocalPosition(m_pos - QPointF(w->geometry().topLeft()), w), global = QHighDpi::toNativeGlobalPosition(m_pos, w);
    if (m_tabletSync) {
        // rysik: zdarzenie przechodzi przez powłokę teraz, między TabletInput::begin i end (najpierw zaległe)
        QWindowSystemInterface::flushWindowSystemEvents();
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            w, local, global, m_buttons, button, type, modifiers());
        return;
    }
    QWindowSystemInterface::handleMouseEvent(w, local, global, m_buttons, button, type, modifiers());
}

void KmsInput::handlePointerMotion(const PointerInput::Motion &m)
{
    const InputCapture &c = InputCapture::instance();
    if (c.active && !m_injected) { c.motion(m.delta); return; }
    // ruch względny dla gier; zablokowany wskaźnik (kamera w grze) – kursor stoi, okno nie dostaje ruchu
    const QPointF to = PointerInput::motion(m_pos, m);
    if (PointerInput::locked()) return;
    const QPointF next = clampToScreens(m_pos, to);
    const auto screenOf = [](const QPointF &p) { return QGuiApplication::screenAt(QPoint(qFloor(p.x()), qFloor(p.y()))); };
    const bool out = next != to && screenOf(next) == screenOf(m_pos);      // ekran się skończył (przejście na sąsiedni to nie krawędź)
    m_pos = next;
    sendMouse(Qt::NoButton, QEvent::MouseMove);
    // przeciąganie zostaje na tym komputerze
    if (out && !m_injected && m_buttons == Qt::NoButton && c.crossed && c.crossed(next, to)) beginCapture();
}

void KmsInput::warp(const QPointF &global)
{
    const QScreen *under = QGuiApplication::screenAt(QPoint(qFloor(global.x()), qFloor(global.y())));
    m_pos = under && ActiveScreens::isUsed(under) ? global : clampToScreens(m_pos, global);
    sendMouse(Qt::NoButton, QEvent::MouseMove);
}

void KmsInput::handlePointerAbsolute(libinput_event *ev)
{
    auto *p = libinput_event_get_pointer_event(ev);
    if (InputCapture::instance().active) return;
    QRect all;
    for (const QScreen *s : ActiveScreens::list()) all |= s->handle()->geometry();
    const QRectF g = all.isEmpty() ? QRectF(0, 0, 1024, 768) : QRectF(all);
    QPointF at(libinput_event_pointer_get_absolute_x_transformed(p, 1000000) / 1000000.0, libinput_event_pointer_get_absolute_y_transformed(p, 1000000) / 1000000.0);
    // mysz bezwzględna (maszyna wirtualna) wskazuje miejsce na szkle – jak dotyk
    if (const auto screens = ActiveScreens::list(); screens.size() == 1) at = Kms::toContent(at, Kms::rotationOf(screens.first()));
    m_pos = QPointF(g.left() + at.x() * g.width(), g.top() + at.y() * g.height());
    m_pos = fromPixels(m_pos);
    sendMouse(Qt::NoButton, QEvent::MouseMove);
}

void KmsInput::handleButton(libinput_event *ev)
{
    auto *p = libinput_event_get_pointer_event(ev);
    if (captureButton(libinput_event_pointer_get_button(p), libinput_event_pointer_get_button_state(p) == LIBINPUT_BUTTON_STATE_PRESSED)) return;
    const Qt::MouseButton b = qtButton(libinput_event_pointer_get_button(p));
    if (b == Qt::NoButton) return;
    const bool pressed = libinput_event_pointer_get_button_state(p) == LIBINPUT_BUTTON_STATE_PRESSED;
    if (pressed) KeyAssist::instance()->mouseButton(true);
    pressButton(b, pressed);
    if (!pressed) KeyAssist::instance()->mouseButton(false);
}

void KmsInput::pressButton(Qt::MouseButton b, bool pressed)
{
    m_buttons.setFlag(b, pressed);
    sendMouse(b, pressed ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease);
}

void KmsInput::handleScroll(libinput_event *ev)
{
    auto *p = libinput_event_get_pointer_event(ev);
    const bool wheel = libinput_event_get_type(ev) == LIBINPUT_EVENT_POINTER_SCROLL_WHEEL;
    const double speed = (isTouchpad(libinput_event_get_device(ev)) ? m_touchpadConfig : m_mouseConfig)
                             .value(QStringLiteral("scrollSpeed"), 1.0).toDouble();
    if (const InputCapture &c = InputCapture::instance(); c.active) {
        const auto axis = [p](libinput_pointer_axis a, bool v120) {
            return !libinput_event_pointer_has_axis(p, a) ? 0.0 : v120 ? libinput_event_pointer_get_scroll_value_v120(p, a) : libinput_event_pointer_get_scroll_value(p, a);
        };
        const QPointF d(axis(LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL, wheel) * speed, axis(LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL, wheel) * speed);
        if (wheel) c.wheel(qRound(d.x()), qRound(d.y()));
        else c.scroll(d, d.isNull());
        return;
    }
    QPoint angle, pixel;
    // Reszty przechodzą na następne zdarzenie. Kółko: Qt wysyła programom kąt / 12 jako liczbę całkowitą, więc krok to 12.
    // Gładzik: kąt to 12 × ruch, a ProtocolCompat wysyła go programom dokładnie (z ułamkiem) – krok 1/12 punktu.
    auto step = [](double &rest, double v, int unit) {
        if (v == 0 || (rest > 0) != (v > 0)) rest = 0;       // koniec gestu (0) albo zmiana kierunku
        rest += v;
        const int out = int(rest / unit) * unit;
        rest -= out;
        return out;
    };
    for (auto axis : { LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL, LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL }) {
        if (!libinput_event_pointer_has_axis(p, axis)) continue;
        // libinput: dodatnie = w dół/w prawo; Qt: dodatnie = w górę/w lewo
        int a, px;
        if (wheel) {
            const double v = -libinput_event_pointer_get_scroll_value_v120(p, axis) * speed;      // 120 = jeden ząbek
            a = step(axis == LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL ? m_scrollAngle.ry() : m_scrollAngle.rx(), v, 12);
            px = a / 8;
        } else {
            const bool vertical = axis == LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL;
            const double v = -libinput_event_pointer_get_scroll_value(p, axis) * speed;
            px = step(vertical ? m_scrollPixel.ry() : m_scrollPixel.rx(), v, 1);
            a = step(vertical ? m_scrollAngle.ry() : m_scrollAngle.rx(), v * 12, 1);
        }
        if (axis == LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL) { angle.setY(a); pixel.setY(px); }
        else { angle.setX(a); pixel.setX(px); }
    }
    // Palce z gładzika podniesione: libinput daje zera. Faza ScrollEnd nie dochodzi do powłoki – ProtocolCompat zamienia ją
    // na wl_pointer.axis_stop (rozpęd przewijania w programach).
    auto still = [p](libinput_pointer_axis a) { return !libinput_event_pointer_has_axis(p, a) || libinput_event_pointer_get_scroll_value(p, a) == 0; };
    const bool stop = !wheel && still(LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL) && still(LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL);
    if (angle.isNull() && pixel.isNull() && !stop) return;
    QWindow *w = targetWindow(m_pos);
    if (!w) return;
    const bool finger = libinput_event_get_type(ev) == LIBINPUT_EVENT_POINTER_SCROLL_FINGER;
    // czas ruchu palców, nie chwili obsługi: zajęta powłoka obsługuje kilka zdarzeń naraz, a z odstępów programy liczą rozpęd
    timespec now {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    const qint64 age = qint64(now.tv_sec) * 1000 + now.tv_nsec / 1000000 - qint64(libinput_event_pointer_get_time(p));
    const ulong time = ulong(qMax<qint64>(0, QWindowSystemInterfacePrivate::eventTime.elapsed() - qBound(qint64(0), age, qint64(1000))));
    QWindowSystemInterface::handleWheelEvent(w, time, QHighDpi::toNativeLocalPosition(m_pos - QPointF(w->geometry().topLeft()), w), QHighDpi::toNativeGlobalPosition(m_pos, w),
                                             wheel ? QPoint() : pixel, angle, modifiers(),
                                             stop ? Qt::ScrollEnd : Qt::NoScrollPhase,
                                             finger || wheel ? Qt::MouseEventNotSynthesized : Qt::MouseEventSynthesizedBySystem);
}

// Gest gładzika trafia do powłoki (Gestures: pulpity, Start) i do programu pod kursorem (PointerGestures) – ten drugi
// sam pomija przesunięcia należące do powłoki
void KmsInput::handleGesture(libinput_event *ev)
{
    auto *g = libinput_event_get_gesture_event(ev);
    PointerGestures *app = PointerGestures::instance();
    const int fingers = libinput_event_gesture_get_finger_count(g);
    switch (libinput_event_get_type(ev)) {
    case LIBINPUT_EVENT_GESTURE_SWIPE_BEGIN:
        if (m_gestures) m_gestures->padSwipeBegin(fingers);
        if (app) app->begin(PadGesture::Swipe, fingers);
        break;
    case LIBINPUT_EVENT_GESTURE_PINCH_BEGIN: if (app) app->begin(PadGesture::Pinch, fingers); break;
    case LIBINPUT_EVENT_GESTURE_HOLD_BEGIN: if (app) app->begin(PadGesture::Hold, fingers); break;
    case LIBINPUT_EVENT_GESTURE_SWIPE_UPDATE: {
        const QPointF d(libinput_event_gesture_get_dx(g), libinput_event_gesture_get_dy(g));
        if (m_gestures) m_gestures->padSwipeUpdate(d.x(), d.y());
        if (app) app->update(d);
        break;
    }
    case LIBINPUT_EVENT_GESTURE_PINCH_UPDATE:
        if (app) app->update(QPointF(libinput_event_gesture_get_dx(g), libinput_event_gesture_get_dy(g)),
                             libinput_event_gesture_get_scale(g), libinput_event_gesture_get_angle_delta(g));
        break;
    case LIBINPUT_EVENT_GESTURE_PINCH_END:
        if (m_gestures) m_gestures->padPinchEnd(libinput_event_gesture_get_scale(g), libinput_event_gesture_get_cancelled(g));
        [[fallthrough]];
    default: if (app) app->end(libinput_event_gesture_get_cancelled(g)); break;
    }
}

// ---------- ekran dotykowy ----------
// Dotyk przerwany (rysik w zasięgu, wygaszony ekran, zmiana konsoli): żaden palec nie zostaje zapamiętany
void KmsInput::cancelTouch()
{
    if (m_touch.isEmpty()) return;
    if (QWindow *w = m_touchWindow ? m_touchWindow.data() : targetWindow(m_pos)) QWindowSystemInterface::handleTouchCancelEvent(w, m_touchDevice, modifiers());
    m_touch.clear();
    m_touchWindow = nullptr;
}

void KmsInput::handleTouch(libinput_event *ev)
{
    const auto type = libinput_event_get_type(ev);
    auto *t = libinput_event_get_touch_event(ev);
    const QScreen *ts = touchTarget();
    const QRectF g = ts ? QRectF(ts->geometry()) : screenGeometry();
    if (type == LIBINPUT_EVENT_TOUCH_CANCEL) {
        cancelTouch();
        return;
    }
    if (type != LIBINPUT_EVENT_TOUCH_FRAME) {
        const int slot = libinput_event_touch_get_seat_slot(t);
        // palec, którego położenia nikt nie widział (obudził ekran albo dotyk przerwano) – pomijamy do podniesienia
        if (type != LIBINPUT_EVENT_TOUCH_DOWN && !m_touch.contains(slot)) return;
        TouchSlot &s = m_touch[slot];
        if (type == LIBINPUT_EVENT_TOUCH_UP) {
            s.state = int(QEventPoint::State::Released);
        } else {
            s.pos = panelToScreen(libinput_event_touch_get_x_transformed(t, 100000) / 100000.0,
                                  libinput_event_touch_get_y_transformed(t, 100000) / 100000.0);
            s.state = int(type == LIBINPUT_EVENT_TOUCH_DOWN ? QEventPoint::State::Pressed : QEventPoint::State::Updated);
        }
        return;
    }
    // ramka: wszystkie punkty naraz
    QList<QWindowSystemInterface::TouchPoint> points;
    QWindow *w = nullptr;
    for (auto it = m_touch.begin(); it != m_touch.end(); ++it) {
        QWindowSystemInterface::TouchPoint tp;
        tp.id = it.key();
        tp.state = QEventPoint::State(it->state);
        tp.area = QRectF(it->pos - QPointF(4, 4), QSizeF(8, 8));
        tp.normalPosition = QPointF((it->pos.x() - g.left()) / g.width(), (it->pos.y() - g.top()) / g.height());
        tp.pressure = tp.state == QEventPoint::State::Released ? 0 : 1;
        points << tp;
        if (!w) w = m_touchWindow ? m_touchWindow.data() : targetWindow(it->pos);
    }
    if (w && !m_touchWindow) {
        m_touchWindow = w;
        if (QGuiApplication::focusWindow() != w) QWindowSystemInterface::handleFocusWindowChanged(w, Qt::OtherFocusReason);
    }
    if (w) for (auto &p : points) p.area = QHighDpi::toNativePixels(p.area, w);
    if (w && !points.isEmpty()) QWindowSystemInterface::handleTouchEvent(w, m_touchDevice, points, modifiers());
    for (auto it = m_touch.begin(); it != m_touch.end();) {
        if (it->state == int(QEventPoint::State::Released)) it = m_touch.erase(it);
        else { it->state = int(QEventPoint::State::Stationary); ++it; }
    }
    if (m_touch.isEmpty()) m_touchWindow = nullptr;
}

// ---------- rysik (tablet) ----------
TabletInput::Device KmsInput::tabletDevice(void *d)
{
    auto *dev = static_cast<libinput_device *>(d);
    TabletInput::Device out;
    out.handle = dev;
    out.name = QString::fromUtf8(libinput_device_get_name(dev));
    out.vid = libinput_device_get_id_vendor(dev);
    out.pid = libinput_device_get_id_product(dev);
    out.path = QStringLiteral("/dev/input/") + QString::fromUtf8(libinput_device_get_sysname(dev));
    return out;
}

// Rysik przechodzi przez powłokę jak mysz (tabletAsMouse). Programy, które znają zwp_tablet_v2, dostają zamiast
// myszy zdarzenia rysika z naciskiem i nachyleniem (src/tablet.*): zdarzenie myszy jest otoczone begin/end.
void KmsInput::handleTablet(libinput_event *ev)
{
    auto *t = libinput_event_get_tablet_tool_event(ev);
    const auto type = libinput_event_get_type(ev);
    libinput_tablet_tool *tool = libinput_event_tablet_tool_get_tool(t);

    TabletInput::Event e;
    switch (type) {
    case LIBINPUT_EVENT_TABLET_TOOL_PROXIMITY:
        e.kind = libinput_event_tablet_tool_get_proximity_state(t) == LIBINPUT_TABLET_TOOL_PROXIMITY_STATE_OUT
                     ? TabletInput::Kind::ProximityOut : TabletInput::Kind::ProximityIn;
        break;
    case LIBINPUT_EVENT_TABLET_TOOL_TIP:
        e.kind = TabletInput::Kind::Tip;
        e.tipDown = libinput_event_tablet_tool_get_tip_state(t) == LIBINPUT_TABLET_TOOL_TIP_DOWN;
        break;
    case LIBINPUT_EVENT_TABLET_TOOL_BUTTON:
        e.kind = TabletInput::Kind::Button;
        e.button = libinput_event_tablet_tool_get_button(t);
        e.buttonPressed = libinput_event_tablet_tool_get_button_state(t) == LIBINPUT_BUTTON_STATE_PRESSED;
        break;
    default:
        e.kind = TabletInput::Kind::Axis;
        break;
    }
    e.device = tabletDevice(libinput_event_get_device(ev));
    e.tool.handle = tool;
    switch (libinput_tablet_tool_get_type(tool)) {
    case LIBINPUT_TABLET_TOOL_TYPE_ERASER: e.tool.type = 0x141; break;
    case LIBINPUT_TABLET_TOOL_TYPE_BRUSH: e.tool.type = 0x142; break;
    case LIBINPUT_TABLET_TOOL_TYPE_PENCIL: e.tool.type = 0x143; break;
    case LIBINPUT_TABLET_TOOL_TYPE_AIRBRUSH: e.tool.type = 0x144; break;
    case LIBINPUT_TABLET_TOOL_TYPE_MOUSE: e.tool.type = 0x146; break;
    case LIBINPUT_TABLET_TOOL_TYPE_LENS: e.tool.type = 0x147; break;
    default: e.tool.type = 0x140; break;          // rysik (także totem – jak rysik)
    }
    e.tool.serial = libinput_tablet_tool_get_serial(tool);
    e.tool.hardwareId = libinput_tablet_tool_get_tool_id(tool);
    e.tool.tilt = libinput_tablet_tool_has_tilt(tool);
    e.tool.pressure = libinput_tablet_tool_has_pressure(tool);
    e.tool.distance = libinput_tablet_tool_has_distance(tool);
    e.tool.rotation = libinput_tablet_tool_has_rotation(tool);
    e.tool.slider = libinput_tablet_tool_has_slider(tool);
    e.tool.wheel = libinput_tablet_tool_has_wheel(tool);
    e.timeMs = libinput_event_tablet_tool_get_time(t);
    e.pressure = libinput_event_tablet_tool_get_pressure(t);
    e.distance = libinput_event_tablet_tool_get_distance(t);
    e.tiltX = libinput_event_tablet_tool_get_tilt_x(t);
    e.tiltY = libinput_event_tablet_tool_get_tilt_y(t);
    e.rotation = libinput_event_tablet_tool_get_rotation(t);
    if (const int turned = Kms::rotationOf(Kms::touchScreen())) {        // pochylenie i obrót rysika względem obrazu
        const double tx = e.tiltX, ty = e.tiltY;
        e.tiltX = turned == 90 ? ty : turned == 180 ? -tx : -ty;
        e.tiltY = turned == 90 ? -tx : turned == 180 ? -ty : tx;
        if (e.tool.rotation) e.rotation = std::fmod(e.rotation - turned + 360, 360);
    }
    e.slider = libinput_event_tablet_tool_get_slider_position(t);
    e.wheelDegrees = libinput_event_tablet_tool_get_wheel_delta(t);
    e.wheelClicks = libinput_event_tablet_tool_get_wheel_delta_discrete(t);
    if (e.kind != TabletInput::Kind::ProximityOut)
        m_pos = panelToScreen(libinput_event_tablet_tool_get_x_transformed(t, 100000) / 100000.0,
                              libinput_event_tablet_tool_get_y_transformed(t, 100000) / 100000.0);
    e.pos = m_pos;

    TabletInput::begin(e);
    m_tabletSync = TabletInput::enabled();
    tabletAsMouse(ev);
    m_tabletSync = false;
    TabletInput::end();
}

// Rysik jako mysz: dotknięcie = lewy przycisk, przycisk rysika = prawy, drugi przycisk = środkowy.
void KmsInput::tabletAsMouse(libinput_event *ev)
{
    auto *t = libinput_event_get_tablet_tool_event(ev);
    const auto type = libinput_event_get_type(ev);
    if (type == LIBINPUT_EVENT_TABLET_TOOL_PROXIMITY
        && libinput_event_tablet_tool_get_proximity_state(t) == LIBINPUT_TABLET_TOOL_PROXIMITY_STATE_OUT) {
        if (m_buttons) {          // rysik odsunięty w trakcie – puszczamy przyciski
            const Qt::MouseButtons held = m_buttons;
            m_buttons = Qt::NoButton;
            for (Qt::MouseButton b : { Qt::LeftButton, Qt::RightButton, Qt::MiddleButton })
                if (held & b) sendMouse(b, QEvent::MouseButtonRelease);
        }
        return;
    }
    if (type == LIBINPUT_EVENT_TABLET_TOOL_TIP) {
        const bool down = libinput_event_tablet_tool_get_tip_state(t) == LIBINPUT_TABLET_TOOL_TIP_DOWN;
        sendMouse(Qt::NoButton, QEvent::MouseMove);
        m_buttons.setFlag(Qt::LeftButton, down);
        sendMouse(Qt::LeftButton, down ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease);
        return;
    }
    if (type == LIBINPUT_EVENT_TABLET_TOOL_BUTTON) {
        const uint32_t code = libinput_event_tablet_tool_get_button(t);
        const Qt::MouseButton b = code == BTN_STYLUS ? Qt::RightButton : code == BTN_STYLUS2 ? Qt::MiddleButton : Qt::NoButton;
        if (b == Qt::NoButton) return;
        const bool pressed = libinput_event_tablet_tool_get_button_state(t) == LIBINPUT_BUTTON_STATE_PRESSED;
        m_buttons.setFlag(b, pressed);
        sendMouse(b, pressed ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease);
        return;
    }
    sendMouse(Qt::NoButton, QEvent::MouseMove);       // ruch nad ekranem / z dociśniętym rysikiem
}
