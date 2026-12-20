// Podniesienie wersji globali ogłaszanych przez Qt Wayland Compositor (dla xwayland-satellite – programy X11).
//
//  - xdg_wm_base: Qt ogłasza wersję 1, satellite wymaga co najmniej 2. Wersja 2 dodaje tylko nowe wartości
//    wyliczenia stanów okna (tiled_*) – bez nowych żądań i zdarzeń, więc kod Qt obsługuje ją bez zmian.
//    Wersja 3 (xdg_popup.reposition – Qt go nie obsługuje, robi to Kafel) tylko z prywatnym API Qt; 4+ nie.
//  - wl_output: satellite zakłada, że każde wyjście przysyła nazwę (zdarzenie name z wersji 4) – bez niej
//    kończy się błędem przy pierwszym oknie. Ogłaszamy wersję 4 i wysyłamy name/description zaraz po
//    utworzeniu zasobu przez Qt (przechwycone wl_resource_create), czyli przed pierwszym done – tak wymaga
//    protokół; nazwa wysłana dopiero po done wywracała np. GStreamer (waylandsink). Wersja 4 nie dodaje
//    żądań (release jest od wersji 3).
//
// Qt tworzy globale przez wl_global_create z libwayland-server; definicja w pliku wykonywalnym przesłania
// tę z biblioteki (zwykła interpozycja ELF), a oryginał wołamy przez dlsym(RTLD_NEXT).
// KAFEL_QT_GLOBAL_VERSIONS=1 wyłącza zmiany (wersje jak w Qt).

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include "globalversion.h"

#include <algorithm>
#include <map>
#include <vector>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

namespace {

struct OutputBind
{
    wl_global_bind_func_t qtBind;
    void *qtData;
    char name[32];
};

// wyjście, którego bind właśnie obsługuje Qt (wątek kompozytora – jeden naraz)
const OutputBind *g_binding = nullptr;
// wszystkie wyjścia (nazwy ustawia kafelSetOutputName) i nazwy zamówione przed powstaniem globalu
std::vector<OutputBind *> g_outputs;
std::map<const void *, QByteArray> g_names;

void outputBind(wl_client *client, void *data, uint32_t version, uint32_t id)
{
    auto *ob = static_cast<OutputBind *>(data);
    g_binding = ob;
    ob->qtBind(client, ob->qtData, version, id);
    g_binding = nullptr;
}

bool named(const wl_interface *interface, const char *name)
{
    return interface && interface->name && std::strcmp(interface->name, name) == 0;
}

// wersja wl_data_device_manager związana przez program (0 = brak)
int dataDeviceManagerVersion(wl_client *client)
{
    int version = 0;
    wl_client_for_each_resource(client, [](wl_resource *r, void *v) {
        if (std::strcmp(wl_resource_get_class(r), "wl_data_device_manager") == 0)
            *static_cast<int *>(v) = std::max(*static_cast<int *>(v), wl_resource_get_version(r));
        return WL_ITERATOR_CONTINUE;
    }, &version);
    return version;
}

} // namespace

extern "C" {

WL_EXPORT struct wl_resource *wl_resource_create(struct wl_client *client, const struct wl_interface *interface,
                                                 int version, uint32_t id)
{
    using Fn = wl_resource *(*)(wl_client *, const wl_interface *, int, uint32_t);
    static Fn real = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "wl_resource_create"));
    if (!real)
        abort();
    // Qt tworzy wl_data_source/wl_data_device/wl_data_offer zawsze w wersji 1 – dla menedżera w wersji 3
    // (src/protocolcompat.cpp) obiekty muszą mieć wersję programu, inaczej set_actions to błąd protokołu
    if (version < 3 && client && (named(interface, "wl_data_source") || named(interface, "wl_data_device")
                                  || named(interface, "wl_data_offer")))
        version = std::max(version, std::min(3, dataDeviceManagerVersion(client)));
    wl_resource *res = real(client, interface, version, id);
    // po nazwie: Qt ma własną kopię tablic interfejsów (inny adres niż wl_output_interface z libwayland)
    if (g_binding && res && named(interface, "wl_output") && version >= int(WL_OUTPUT_NAME_SINCE_VERSION)) {
        const OutputBind *ob = g_binding;
        g_binding = nullptr;   // tylko zasób samego wyjścia
        wl_output_send_name(res, ob->name);
        wl_output_send_description(res, "Kafel");
    }
    return res;
}

WL_EXPORT struct wl_global *wl_global_create(struct wl_display *display, const struct wl_interface *interface,
                                             int version, void *data, wl_global_bind_func_t bind)
{
    using Fn = wl_global *(*)(wl_display *, const wl_interface *, int, void *, wl_global_bind_func_t);
    static Fn real = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "wl_global_create"));
    static const bool keep = std::getenv("KAFEL_QT_GLOBAL_VERSIONS") != nullptr;
    if (!real)
        abort();
    if (keep)
        return real(display, interface, version, data, bind);

    if (version == 1 && named(interface, "xdg_wm_base") && interface->version >= 2) {
#ifdef KAFEL_HAVE_POPUP_REPOSITION
        // v3: xdg_popup.reposition obsługuje Kafel (PopupGrab + PopupItem); nowe żądania pozycjonera
        // (set_reactive, set_parent_size, set_parent_configure) mają w kodzie Qt puste obsługi
        if (interface->version >= 3) return real(display, interface, 3, data, bind);
#endif
        return real(display, interface, 2, data, bind);
    }

    // wl_seat 5 (wl_pointer.frame) i wl_data_device_manager 3 (akcje przeciągania) – wymagane przez foot; brakujące
    // zachowanie (frame po zdarzeniach wskaźnika, negocjacja akcji) dokłada src/protocolcompat.cpp
    if (version < 5 && named(interface, "wl_seat") && interface->version >= 5)
        return real(display, interface, 5, data, bind);
    if (version < 3 && named(interface, "wl_data_device_manager") && interface->version >= 3)
        return real(display, interface, 3, data, bind);

    if (version < 4 && named(interface, "wl_output") && interface->version >= 4 && bind) {
        static int counter = 0;
        // żyje tyle co global wyjścia (Kafel ma jedno wyjście przez całą sesję)
        auto *ob = new OutputBind { bind, data, {} };
        ++counter;
        if (auto it = g_names.find(data); it != g_names.end()) std::snprintf(ob->name, sizeof ob->name, "%s", it->second.constData());
        else std::snprintf(ob->name, sizeof ob->name, "KAFEL-%d", counter);
        g_outputs.push_back(ob);
        return real(display, interface, 4, ob, outputBind);
    }
    return real(display, interface, version, data, bind);
}

}

void kafelSetOutputName(const void *qtBindData, const QByteArray &name)
{
    if (name.isEmpty()) return;
    g_names[qtBindData] = name;          // global wl_output może jeszcze nie istnieć (QML ustawia nazwę wcześniej)
    for (OutputBind *ob : g_outputs)
        if (ob->qtData == qtBindData) std::snprintf(ob->name, sizeof ob->name, "%s", name.constData());
}
