#include "protocolcompat.h"
#include "globalversion.h"

#include <QCoreApplication>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QWheelEvent>
#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandKeyboard>
#include <QtWaylandCompositor/QWaylandOutput>
#include <QtWaylandCompositor/QWaylandQuickItem>
#include <QtWaylandCompositor/QWaylandSeat>
#include <QtWaylandCompositor/QWaylandSurface>
#include <QtWaylandCompositor/QWaylandView>

#include <cstring>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

namespace {

wl_display *g_display = nullptr;
bool g_sending = false;              // nasze zdarzenia też przechodzą przez rejestrator – bez rekurencji
bool g_flushScheduled = false;

// --- czas życia zasobów: przy zniszczeniu usuwamy je ze wszystkich tabel ---
QSet<wl_resource *> g_pointersNeedingFrame;
QHash<wl_resource *, uint32_t> g_sourceActions;        // wl_data_source → akcje (set_actions)
QHash<wl_resource *, wl_resource *> g_offerSource;     // wl_data_offer (przeciąganie) → wl_data_source
QHash<wl_resource *, wl_resource *> g_deviceOffer;     // wl_data_device celu → ostatnia oferta (enter)
wl_resource *g_dragSource = nullptr;                   // źródło bieżącego przeciągania

// Bieżące przewijanie (ScrollFilter widzi zdarzenie Qt tuż przed tym, jak element okna wyśle z niego wl_pointer.axis)
int g_axisSource = -1;                                 // wl_pointer.axis_source; -1 = nieznane
int g_axisSteps[2] = { 0, 0 };                         // pełne ząbki kółka [pion, poziom]
QSet<wl_resource *> g_sourceSent;                      // axis_source najwyżej raz na ramkę
QHash<wl_resource *, uint32_t> g_scrolled;             // wskaźniki przewijane gładzikiem (bity osi) – czekają na axis_stop
qint64 g_clockOffset = 0;                              // zegar kompozytora − czas zdarzeń Qt
bool g_clockKnown = false;

// Palce leżące według programów na ekranie (wl_touch → numery). Gdy okno albo menu zniknie pod palcem, Qt nie ma komu
// wysłać „up”, a program (GTK) gubi przez to następne stuknięcie – dosyłamy je sami.
QHash<wl_resource *, QSet<int>> g_touches;
uint32_t g_touchTime = 0;
bool g_touchEnded = false;

// Klawiatury programów: powierzchnia, o której fokusie wiedzą. Qt pisze tylko do jednej (g_keyboard), reszta dostaje kopie.
QHash<wl_resource *, wl_resource *> g_entered;
wl_resource *g_keyboard = nullptr;
QPointer<QWaylandCompositor> g_compositor;
void refocusKeyboard();

struct Watch { wl_listener listener; wl_resource *resource; };
QHash<wl_resource *, Watch *> g_watched;

void forget(wl_resource *r)
{
    g_pointersNeedingFrame.remove(r);
    g_sourceSent.remove(r);
    g_scrolled.remove(r);
    g_touches.remove(r);
    g_entered.remove(r);
    for (auto it = g_entered.begin(); it != g_entered.end();) it = it.value() == r ? g_entered.erase(it) : std::next(it);
    if (g_keyboard == r) {
        g_keyboard = nullptr;
        QMetaObject::invokeMethod(QCoreApplication::instance(), refocusKeyboard, Qt::QueuedConnection);
    }
    g_sourceActions.remove(r);
    g_offerSource.remove(r);
    g_deviceOffer.remove(r);
    for (auto it = g_offerSource.begin(); it != g_offerSource.end();) it = it.value() == r ? g_offerSource.erase(it) : std::next(it);
    for (auto it = g_deviceOffer.begin(); it != g_deviceOffer.end();) it = it.value() == r ? g_deviceOffer.erase(it) : std::next(it);
    if (g_dragSource == r) g_dragSource = nullptr;
}

void watch(wl_resource *r)
{
    if (!r || g_watched.contains(r)) return;
    auto *w = new Watch;
    w->resource = r;
    w->listener.notify = [](wl_listener *l, void *) {
        auto *w = reinterpret_cast<Watch *>(l);       // listener jest pierwszym polem
        forget(w->resource);
        g_watched.remove(w->resource);
        wl_list_remove(&w->listener.link);
        delete w;
    };
    wl_resource_add_destroy_listener(r, &w->listener);
    g_watched.insert(r, w);
}

bool is(wl_resource *r, const char *cls) { return r && std::strcmp(wl_resource_get_class(r), cls) == 0; }

// --- kilka wl_keyboard / wl_touch jednego programu ---
QList<wl_resource *> siblingsOf(wl_resource *r)
{
    struct Data { const char *cls; wl_resource *self; QList<wl_resource *> list; } data { wl_resource_get_class(r), r, {} };
    wl_client_for_each_resource(wl_resource_get_client(r), [](wl_resource *o, void *p) {
        auto *d = static_cast<Data *>(p);
        if (o != d->self && is(o, d->cls)) d->list << o;
        return WL_ITERATOR_CONTINUE;
    }, &data);
    return data.list;
}

void keyboardEvent(wl_resource *r, const wl_protocol_logger_message *msg)
{
    const char *name = msg->message->name;
    const auto *a = msg->arguments;
    const bool enter = std::strcmp(name, "enter") == 0, leave = std::strcmp(name, "leave") == 0,
               key = std::strcmp(name, "key") == 0, mods = std::strcmp(name, "modifiers") == 0;
    if (!enter && !leave && !key && !mods) return;            // keymap i repeat_info Qt wysyła każdej
    const auto others = siblingsOf(r);
    auto *surface = enter || leave ? reinterpret_cast<wl_resource *>(a[1].o) : nullptr;
    if (enter && !surface) return;
    if (enter) { watch(r); watch(surface); g_entered.insert(r, surface); g_keyboard = r; }
    if (leave) g_entered.remove(r);
    g_sending = true;
    for (wl_resource *o : others) {
        wl_resource *current = g_entered.value(o);
        if (enter && current != surface) {
            watch(o);
            if (current) wl_keyboard_send_leave(o, a[0].u, current);
            wl_keyboard_send_enter(o, a[0].u, surface, a[2].a);
            g_entered.insert(o, surface);
        } else if (leave && current) {
            wl_keyboard_send_leave(o, a[0].u, current);
            g_entered.remove(o);
        } else if (key && current) {
            wl_keyboard_send_key(o, a[0].u, a[1].u, a[2].u, a[3].u);
        } else if (mods) {
            wl_keyboard_send_modifiers(o, a[0].u, a[1].u, a[2].u, a[3].u, a[4].u);
        }
    }
    g_sending = false;
}

// Program usunął klawiaturę, do której pisał Qt, a ma inne: Qt sam nie wybierze następnej, dopóki okno ma fokus
void refocusKeyboard()
{
    QWaylandSeat *seat = g_compositor ? g_compositor->defaultSeat() : nullptr;
    QWaylandSurface *surface = seat ? seat->keyboardFocus() : nullptr;
    if (g_keyboard || !surface || !surface->client() || !surface->resource() || !seat->keyboard()) return;
    const auto entered = g_entered;
    g_entered.clear();
    g_sending = true;
    for (auto it = entered.begin(); it != entered.end(); ++it) wl_keyboard_send_leave(it.key(), wl_display_next_serial(g_display), it.value());
    g_sending = false;
    seat->keyboard()->setFocus(surface);
}

// --- wl_pointer.frame (wl_seat 5) ---
void flushFrames()
{
    g_flushScheduled = false;
    if (g_pointersNeedingFrame.isEmpty()) return;
    const auto pending = g_pointersNeedingFrame;
    g_pointersNeedingFrame.clear();
    g_sourceSent.clear();
    g_sending = true;
    for (wl_resource *r : pending) wl_pointer_send_frame(r);
    g_sending = false;
    if (g_display) wl_display_flush_clients(g_display);
}

void sendAxisSource(wl_resource *r)
{
    if (g_axisSource < 0 || g_sourceSent.contains(r)) return;
    g_sourceSent.insert(r);
    wl_pointer_send_axis_source(r, uint32_t(g_axisSource));
}

// przed wl_pointer.axis (rejestrator działa przed wysłaniem): w tej samej ramce skąd ruch i ile ząbków
void describeAxis(wl_resource *r, uint32_t axis)
{
    if (axis > 1) return;
    g_sending = true;
    sendAxisSource(r);
    if (g_axisSource == WL_POINTER_AXIS_SOURCE_WHEEL && g_axisSteps[axis]) wl_pointer_send_axis_discrete(r, axis, g_axisSteps[axis]);
    g_sending = false;
    if (g_axisSource == WL_POINTER_AXIS_SOURCE_FINGER || g_axisSource == WL_POINTER_AXIS_SOURCE_CONTINUOUS) {
        g_scrolled[r] |= 1u << axis;
    }
}

void pointerEvent(wl_resource *r, const wl_protocol_logger_message *msg)
{
    const char *name = msg->message->name;
    if (std::strcmp(name, "frame") == 0) { g_pointersNeedingFrame.remove(r); g_sourceSent.remove(r); return; }   // Qt wysłał sam
    if (wl_resource_get_version(r) < WL_POINTER_FRAME_SINCE_VERSION) return;
    watch(r);
    if (std::strcmp(name, "axis") == 0) describeAxis(r, msg->arguments[1].u);
    g_pointersNeedingFrame.insert(r);
    if (!g_flushScheduled) {
        // po bieżącej obsłudze wejścia (Qt właśnie wysyła zdarzenia tej ramki), przed powrotem do pętli
        g_flushScheduled = true;
        QMetaObject::invokeMethod(QCoreApplication::instance(), &flushFrames, Qt::QueuedConnection);
    }
}

void touchEvent(wl_resource *r, const wl_protocol_logger_message *msg)
{
    const char *name = msg->message->name;
    const auto *a = msg->arguments;
    g_sending = true;
    for (wl_resource *o : siblingsOf(r)) {
        if (std::strcmp(name, "down") == 0) wl_touch_send_down(o, a[0].u, a[1].u, reinterpret_cast<wl_resource *>(a[2].o), a[3].i, a[4].f, a[5].f);
        else if (std::strcmp(name, "up") == 0) wl_touch_send_up(o, a[0].u, a[1].u, a[2].i);
        else if (std::strcmp(name, "motion") == 0) wl_touch_send_motion(o, a[0].u, a[1].i, a[2].f, a[3].f);
        else if (std::strcmp(name, "frame") == 0) wl_touch_send_frame(o);
        else if (std::strcmp(name, "cancel") == 0) wl_touch_send_cancel(o);
    }
    g_sending = false;
    if (std::strcmp(name, "down") == 0) {
        watch(r);
        g_touchTime = msg->arguments[1].u;
        g_touches[r].insert(msg->arguments[3].i);
    } else if (std::strcmp(name, "up") == 0) {
        g_touchTime = msg->arguments[1].u;
        if (auto it = g_touches.find(r); it != g_touches.end()) it->remove(msg->arguments[2].i);
    } else if (std::strcmp(name, "motion") == 0) {
        g_touchTime = msg->arguments[0].u;
    } else if (std::strcmp(name, "cancel") == 0) {
        g_touches.remove(r);
    }
}

// Wszystkie palce podniesione, a program o którymś nie wie
void releaseLostTouches()
{
    g_touchEnded = false;
    const auto touches = g_touches;
    g_touches.clear();
    g_sending = true;
    for (auto it = touches.begin(); it != touches.end(); ++it) {
        if (it->isEmpty()) continue;
        for (wl_resource *r : siblingsOf(it.key()) << it.key()) {
            for (int id : *it) wl_touch_send_up(r, wl_display_next_serial(g_display), g_touchTime, id);
            wl_touch_send_frame(r);
        }
    }
    g_sending = false;
}

class TouchFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (!obj->isWindowType()) return false;
        if (event->type() == QEvent::TouchBegin) {
            if (g_touchEnded) releaseLostTouches();          // następny dotyk w tej samej porcji zdarzeń
        } else if (event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel) {
            g_touchEnded = true;                             // po dostarczeniu tego zdarzenia
            QMetaObject::invokeMethod(this, [] { if (g_touchEnded) releaseLostTouches(); }, Qt::QueuedConnection);
        }
        return false;
    }
};

class ScrollFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() != QEvent::Wheel) return false;
        if (!obj->isWindowType()) {
            auto *item = qobject_cast<QWaylandQuickItem *>(obj);
            return item && g_axisSource >= 0 && g_axisSource != WL_POINTER_AXIS_SOURCE_WHEEL && smooth(item, static_cast<QWheelEvent *>(event));
        }
        flushFrames();                       // poprzednie przewinięcie jako osobna ramka
        auto *e = static_cast<QWheelEvent *>(event);
        const bool end = e->phase() == Qt::ScrollEnd && e->angleDelta().isNull() && e->pixelDelta().isNull();
        g_axisSource = e->pixelDelta().isNull() && !end ? WL_POINTER_AXIS_SOURCE_WHEEL
                     : e->source() == Qt::MouseEventNotSynthesized ? WL_POINTER_AXIS_SOURCE_FINGER : WL_POINTER_AXIS_SOURCE_CONTINUOUS;
        if (end) {
            stop(uint32_t(qint64(e->timestamp()) + g_clockOffset));
            return true;
        }
        // Tylko pełne ząbki: programy, które dostaną axis_discrete, pomijają zwykłą wartość, więc ułamek (szybkość
        // przewijania inna niż 1, kółko o dużej rozdzielczości) policzyłyby jako cały ząbek
        auto steps = [](int angle) { return angle % 120 == 0 ? -angle / 120 : 0; };
        g_axisSteps[WL_POINTER_AXIS_VERTICAL_SCROLL] = steps(e->angleDelta().y());
        g_axisSteps[WL_POINTER_AXIS_HORIZONTAL_SCROLL] = steps(e->angleDelta().x());
        return false;
    }

private:
    // Gładzik: QWaylandPointer zaokrągla ruch do całych jednostek i podaje czas wysłania zamiast czasu ruchu palców –
    // powolne przewijanie skacze, a rozpęd liczony przez program z tych czasów szarpie. Wysyłamy sami, jak KWin.
    static bool smooth(QWaylandQuickItem *item, QWheelEvent *e)
    {
        QWaylandSurface *surface = item->surface();
        QWaylandCompositor *compositor = item->compositor();
        QWaylandSeat *seat = compositor ? compositor->seatFor(e) : nullptr;
        if (!surface || !surface->client() || !seat || !item->inputEventsEnabled() || !item->inputRegionContains(e->position())) return false;
        QWaylandView *focus = seat->mouseFocus();
        if (!focus || !focus->surface() || focus->surface()->client() != surface->client()) return false;
        // oba zegary idą równo, więc najmniejsza różnica to ta bez opóźnienia w obsłudze; skok = inne źródło czasu
        const qint64 offset = qint64(compositor->currentTimeMsecs()) - qint64(e->timestamp());
        if (!g_clockKnown || offset < g_clockOffset || offset > g_clockOffset + 1000) g_clockOffset = offset;
        g_clockKnown = true;
        struct Data { uint32_t time; QPoint angle; } data { uint32_t(qint64(e->timestamp()) + g_clockOffset), e->angleDelta() };
        wl_client_for_each_resource(surface->client()->client(), [](wl_resource *r, void *p) {
            const auto *d = static_cast<const Data *>(p);
            if (!is(r, "wl_pointer")) return WL_ITERATOR_CONTINUE;
            // ta sama skala co w Qt: 12 jednostek kąta = 1 punkt
            if (d->angle.x()) wl_pointer_send_axis(r, d->time, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_double(-d->angle.x() / 12.0));
            if (d->angle.y()) wl_pointer_send_axis(r, d->time, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_double(-d->angle.y() / 12.0));
            return WL_ITERATOR_CONTINUE;
        }, &data);
        e->accept();
        return true;
    }

    // Czas podniesienia palców, nie ostatniego ruchu: po zatrzymaniu palców na chwilę program nie może rozpędzić strony
    static void stop(uint32_t time)
    {
        const auto scrolled = g_scrolled;
        g_scrolled.clear();
        g_sending = true;
        for (auto it = scrolled.begin(); it != scrolled.end(); ++it) {
            sendAxisSource(it.key());
            for (uint32_t axis : { 0u, 1u })
                if (it.value() & (1u << axis)) wl_pointer_send_axis_stop(it.key(), time, axis);
            g_pointersNeedingFrame.insert(it.key());
        }
        g_sending = false;
        flushFrames();
    }
};

// --- negocjacja akcji przeciągania (wl_data_device_manager 3) ---
constexpr uint32_t kCopy = WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY;
constexpr uint32_t kMove = WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE;
constexpr uint32_t kAsk = WL_DATA_DEVICE_MANAGER_DND_ACTION_ASK;

uint32_t sourceActionsOf(wl_resource *source)
{
    if (!source) return 0;
    // źródło sprzed wersji 3 akcji nie podaje – zakładamy kopiowanie (protokół)
    if (wl_resource_get_version(source) < WL_DATA_SOURCE_SET_ACTIONS_SINCE_VERSION) return kCopy;
    return g_sourceActions.value(source, 0);
}

uint32_t chooseAction(uint32_t available, uint32_t preferred)
{
    if (preferred & available) return preferred;
    for (uint32_t a : { kCopy, kMove, kAsk })
        if (available & a) return a;
    return 0;
}

void offerAction(wl_resource *offer, uint32_t dndActions, uint32_t preferred)
{
    wl_resource *source = g_offerSource.value(offer);
    if (!source) return;
    const uint32_t action = chooseAction(sourceActionsOf(source) & dndActions, preferred);
    g_sending = true;
    if (wl_resource_get_version(offer) >= WL_DATA_OFFER_ACTION_SINCE_VERSION) wl_data_offer_send_action(offer, action);
    if (wl_resource_get_version(source) >= WL_DATA_SOURCE_ACTION_SINCE_VERSION) wl_data_source_send_action(source, action);
    g_sending = false;
}

// xdg_output dla ekranu, którego już nie ma: Qt 6.8 rozłącza program („output not found”), nowsze tylko ostrzega i nie tworzy
// obiektu, więc rozłączyłoby go następne żądanie (choćby destroy). Tworzymy pusty obiekt, zanim żądanie dostanie Qt.
void deadXdgOutput(const wl_protocol_logger_message *msg)
{
    auto *output = msg->arguments_count >= 2 ? reinterpret_cast<wl_resource *>(msg->arguments[1].o) : nullptr;
    const wl_interface *type = msg->message->types[0];
    if (!output || !type || QWaylandOutput::fromResource(output)) return;
    using Destroy = void (*)(wl_client *, wl_resource *);
    static const Destroy requests[] = { [](wl_client *, wl_resource *r) { wl_resource_destroy(r); } };     // jedyne żądanie zxdg_output_v1
    wl_client *client = wl_resource_get_client(msg->resource);
    if (wl_resource *r = wl_resource_create(client, type, wl_resource_get_version(msg->resource), msg->arguments[0].n))
        wl_resource_set_implementation(r, requests, nullptr, nullptr);
    kafelIgnoreError(msg->resource);           // do następnego żądania
}

void onRequest(const wl_protocol_logger_message *msg)
{
    wl_resource *r = msg->resource;
    const char *name = msg->message->name;
    kafelIgnoreError(nullptr);
    if (is(r, "wl_data_device") && std::strcmp(name, "start_drag") == 0) {
        g_dragSource = msg->arguments_count > 0 ? msg->arguments[0].o ? reinterpret_cast<wl_resource *>(msg->arguments[0].o) : nullptr : nullptr;
        watch(g_dragSource);
    } else if (is(r, "wl_data_source") && std::strcmp(name, "set_actions") == 0) {
        watch(r);
        g_sourceActions.insert(r, msg->arguments[0].u);
    } else if (is(r, "wl_data_offer") && std::strcmp(name, "set_actions") == 0) {
        offerAction(r, msg->arguments[0].u, msg->arguments[1].u);
    } else if (is(r, "wl_data_offer") && std::strcmp(name, "finish") == 0) {
        wl_resource *source = g_offerSource.value(r);
        if (source && wl_resource_get_version(source) >= WL_DATA_SOURCE_DND_FINISHED_SINCE_VERSION) {
            g_sending = true;
            wl_data_source_send_dnd_finished(source);
            g_sending = false;
        }
    } else if (is(r, "zxdg_output_manager_v1") && std::strcmp(name, "get_xdg_output") == 0) {
        deadXdgOutput(msg);
    }
}

void onEvent(const wl_protocol_logger_message *msg)
{
    wl_resource *r = msg->resource;
    const char *name = msg->message->name;
    if (is(r, "wl_pointer")) { pointerEvent(r, msg); return; }
    if (is(r, "wl_keyboard")) { keyboardEvent(r, msg); return; }
    if (is(r, "wl_touch")) { touchEvent(r, msg); return; }
    if (!is(r, "wl_data_device")) return;
    if (std::strcmp(name, "enter") == 0 && msg->arguments_count >= 5) {
        auto *offer = reinterpret_cast<wl_resource *>(msg->arguments[4].o);
        if (!offer || !g_dragSource) return;
        watch(offer);
        watch(r);
        g_offerSource.insert(offer, g_dragSource);
        g_deviceOffer.insert(r, offer);
        // przed „enter” (rejestrator działa przed wysłaniem): cel od razu wie, co źródło pozwala zrobić
        if (wl_resource_get_version(offer) >= WL_DATA_OFFER_SOURCE_ACTIONS_SINCE_VERSION) {
            g_sending = true;
            wl_data_offer_send_source_actions(offer, sourceActionsOf(g_dragSource));
            g_sending = false;
        }
    } else if (std::strcmp(name, "drop") == 0) {
        wl_resource *offer = g_deviceOffer.value(r);
        wl_resource *source = g_offerSource.value(offer);
        if (source && wl_resource_get_version(source) >= WL_DATA_SOURCE_DND_DROP_PERFORMED_SINCE_VERSION) {
            g_sending = true;
            wl_data_source_send_dnd_drop_performed(source);
            g_sending = false;
        }
    }
}

void logger(void *, wl_protocol_logger_type type, const wl_protocol_logger_message *msg)
{
    if (g_sending || !msg->resource) return;
    if (type == WL_PROTOCOL_LOGGER_REQUEST) onRequest(msg);
    else onEvent(msg);
}

} // namespace

namespace ProtocolCompat {

void install(wl_display *display, QWaylandCompositor *compositor)
{
    if (!display || g_display) return;
    g_display = display;
    g_compositor = compositor;
    wl_display_add_protocol_logger(display, logger, nullptr);
    QCoreApplication::instance()->installEventFilter(new ScrollFilter(QCoreApplication::instance()));
    QCoreApplication::instance()->installEventFilter(new TouchFilter(QCoreApplication::instance()));
}

} // namespace ProtocolCompat

void ProtocolCompat::sendRepeatInfo(int rate, int delay)
{
    if (!g_display) return;
    struct Info { int rate, delay; } info { rate, delay };
    wl_client *client = nullptr;
    wl_client_for_each(client, wl_display_get_client_list(g_display)) {
        wl_client_for_each_resource(client, [](wl_resource *r, void *data) {
            const auto *i = static_cast<const Info *>(data);
            if (is(r, "wl_keyboard") && wl_resource_get_version(r) >= WL_KEYBOARD_REPEAT_INFO_SINCE_VERSION)
                wl_keyboard_send_repeat_info(r, i->rate, i->delay);
            return WL_ITERATOR_CONTINUE;
        }, &info);
    }
    wl_display_flush_clients(g_display);
}
