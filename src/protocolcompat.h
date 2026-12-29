#pragma once

struct wl_display;
class QWaylandCompositor;

// Uzupełnienia rdzenia Wayland, których Qt Wayland Compositor nie robi, a nowsi klienci wymagają (foot wymaga
// wl_seat 5 i wl_data_device_manager 3 – inaczej się nie uruchamia):
//  - wl_seat 5: po zdarzeniach wskaźnika (enter/leave/motion/button/axis) zawsze wl_pointer.frame – klienci v5
//    (Qt, GTK, foot) obsługują zdarzenia dopiero po frame;
//    oraz opis przewijania: axis_source (kółko / gładzik), axis_discrete (ząbki kółka), axis_stop (palce podniesione) –
//    bez źródła Blender bierze gładzik za kółko, a bez ząbków kółko pomija;
//    ruch gładzika wysyłany z ułamkiem i czasem ruchu palców (Qt zaokrągla do całych jednostek);
//  - wl_keyboard i wl_touch: zdarzenia do wszystkich obiektów programu, nie tylko do ostatnio utworzonego (Firefox ma po
//    dwa – GTK i własny – i nie dało się w nim pisać);
//  - wl_touch: „up” dla palca, pod którym zniknęło okno albo menu (Qt go gubi, a program przez to następne stuknięcie);
//  - wl_data_device_manager 3: negocjacja akcji przeciągania (source_actions, action, dnd_drop_performed,
//    dnd_finished) – bez niej programy v3 (GTK, Qt) odrzucałyby upuszczenie;
//  - zxdg_output_v1 dla ekranu, który właśnie zniknął: pusty obiekt zamiast rozłączenia programu.
// Działa przez rejestrator protokołu libwayland (widzi żądania i zdarzenia), wersje globali podnosi
// src/globalversion.cpp.
namespace ProtocolCompat {
void install(wl_display *display, QWaylandCompositor *compositor);
// Powtarzanie klawiszy do już działających programów (Qt ogłasza je tylko przy podłączeniu klawiatury)
void sendRepeatInfo(int rate, int delay);
}
