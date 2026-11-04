#pragma once

#include <QJsonArray>
#include <QRectF>
#include <QString>

class Gestures;
class SystemConfig;

// Tryb KMS: Kafel jest jedynym kompozytorem i rysuje prosto na karcie graficznej (bez kafel-host/cage).
// Włączany przez KAFEL_KMS=1 (skrypt kafel-session).
namespace Kms {

bool requested();                 // KAFEL_KMS=1
// Przed QGuiApplication: miejsce (libseat) i platforma eglfs z integracją kafel_kms. false = nie da się
// (np. konsola w tle, brak logind/seatd) – Kafel kończy się kodem 3, skrypt sesji użyje hosta.
bool prepare();
// Po QGuiApplication: wejście (libinput), gesty, układ klawiatury, wstrzymanie/wznowienie przy zmianie konsoli
void start(Gestures *gestures, SystemConfig *config);
// Po powrocie na konsolę: wymuś ustawienie trybu ekranu przy następnej klatce (inna konsola mogła go zmienić)
void resetModes();
QString pickCard();
// Wyjścia dla Ustawień → Wyświetlacz: [{name, description, enabled, current, modes, applyOnLogin}]
QJsonArray describeOutputs();
// Część panelu (współrzędne 0..1) zajęta przez obraz: przy trybie o innych proporcjach niż panel wbudowany
// sterownik dodaje pasy (zachowanie proporcji) albo wyśrodkowuje obraz – dotyk i rysik trzeba przeliczyć.
QRectF panelImageArea();
// Atlas kursorów eglfs z motywu kursorów systemu (np. Breeze) – przed QGuiApplication; ścieżka JSON albo ""
QString writeCursorAtlas();
QString writeEglfsConfig(const QString &card);

}
