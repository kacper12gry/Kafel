#pragma once

#include <QJsonArray>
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
QString writeEglfsConfig(const QString &card);

}
