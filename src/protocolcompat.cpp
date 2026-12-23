#include "protocolcompat.h"

#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QWheelEvent>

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
struct Scrolled { uint32_t axes = 0, time = 0; };
QHash<wl_resource *, Scrolled> g_scrolled;             // wskaźniki przewijane gładzikiem – czekają na axis_stop

struct Watch { wl_listener listener; wl_resource *resource; };
QHash<wl_resource *, Watch *> g_watched;

void forget(wl_resource *r)
{
    g_pointersNeedingFrame.remove(r);
    g_sourceSent.remove(r);
    g_scrolled.remove(r);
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
void describeAxis(wl_resource *r, uint32_t time, uint32_t axis)
{
    if (axis > 1) return;
    g_sending = true;
    sendAxisSource(r);
    if (g_axisSource == WL_POINTER_AXIS_SOURCE_WHEEL && g_axisSteps[axis]) wl_pointer_send_axis_discrete(r, axis, g_axisSteps[axis]);
    g_sending = false;
    if (g_axisSource == WL_POINTER_AXIS_SOURCE_FINGER || g_axisSource == WL_POINTER_AXIS_SOURCE_CONTINUOUS) {
        Scrolled &s = g_scrolled[r];
        s.axes |= 1u << axis;
        s.time = time;
    }
}

void pointerEvent(wl_resource *r, const wl_protocol_logger_message *msg)
{
    const char *name = msg->message->name;
    if (std::strcmp(name, "frame") == 0) { g_pointersNeedingFrame.remove(r); g_sourceSent.remove(r); return; }   // Qt wysłał sam
    if (wl_resource_get_version(r) < WL_POINTER_FRAME_SINCE_VERSION) return;
    watch(r);
    if (std::strcmp(name, "axis") == 0) describeAxis(r, msg->arguments[0].u, msg->arguments[1].u);
    g_pointersNeedingFrame.insert(r);
    if (!g_flushScheduled) {
        // po bieżącej obsłudze wejścia (Qt właśnie wysyła zdarzenia tej ramki), przed powrotem do pętli
        g_flushScheduled = true;
        QMetaObject::invokeMethod(QCoreApplication::instance(), &flushFrames, Qt::QueuedConnection);
    }
}

class ScrollFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() != QEvent::Wheel || !obj->isWindowType()) return false;
        flushFrames();                       // poprzednie przewinięcie jako osobna ramka
        auto *e = static_cast<QWheelEvent *>(event);
        const bool end = e->phase() == Qt::ScrollEnd && e->angleDelta().isNull() && e->pixelDelta().isNull();
        g_axisSource = e->pixelDelta().isNull() && !end ? WL_POINTER_AXIS_SOURCE_WHEEL
                     : e->source() == Qt::MouseEventNotSynthesized ? WL_POINTER_AXIS_SOURCE_FINGER : WL_POINTER_AXIS_SOURCE_CONTINUOUS;
        if (end) {
            stop();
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
    static void stop()
    {
        const auto scrolled = g_scrolled;
        g_scrolled.clear();
        g_sending = true;
        for (auto it = scrolled.begin(); it != scrolled.end(); ++it) {
            sendAxisSource(it.key());
            for (uint32_t axis : { 0u, 1u })
                if (it->axes & (1u << axis)) wl_pointer_send_axis_stop(it.key(), it->time, axis);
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

void onRequest(const wl_protocol_logger_message *msg)
{
    wl_resource *r = msg->resource;
    const char *name = msg->message->name;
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
    }
}

void onEvent(const wl_protocol_logger_message *msg)
{
    wl_resource *r = msg->resource;
    const char *name = msg->message->name;
    if (is(r, "wl_pointer")) { pointerEvent(r, msg); return; }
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

void install(wl_display *display)
{
    if (!display || g_display) return;
    g_display = display;
    wl_display_add_protocol_logger(display, logger, nullptr);
    QCoreApplication::instance()->installEventFilter(new ScrollFilter(QCoreApplication::instance()));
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
