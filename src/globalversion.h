#pragma once

#include <QByteArray>

// Nazwa wyjścia w wl_output.name (od wersji 4) – ta sama co w zxdg_output_v1 i na ekranie Kafla (eDP1, HDMI1…);
// programy (Spectacle: zrzut ekranu po nazwie QScreen) muszą widzieć jedną nazwę. qtBindData: obiekt
// QtWaylandServer::wl_output wyjścia (dane globalu Qt). Dotyczy programów, które połączą się później.
void kafelSetOutputName(const void *qtBindData, const QByteArray &name);

// Błąd protokołu wysyłany przez Qt na tym obiekcie zostaje pominięty (nullptr = koniec): żądanie obsłużył już Kafel
struct wl_resource;
void kafelIgnoreError(const wl_resource *resource);
