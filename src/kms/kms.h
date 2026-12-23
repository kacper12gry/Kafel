#pragma once

#include <QJsonArray>
#include <QMap>
#include <QRectF>
#include <QString>
#include <functional>

class Gestures;
class QQuickWindow;
class QScreen;
class SystemConfig;

// Tryb KMS: Kafel jest jedynym kompozytorem i rysuje prosto na karcie graficznej (bez żadnego hosta sesji).
// Włączany przez KAFEL_KMS=1 (skrypt kafel-session). KAFEL_KMS_SOFTWARE=1: tryb awaryjny – ta sama karta
// i wejście, ale obraz liczy procesor (linuxfb na buforach DRM, Qt Quick „software”), bez EGL/GBM.
namespace Kms {

bool requested();                 // KAFEL_KMS=1
bool software();                  // KAFEL_KMS_SOFTWARE=1 (softkms.cpp)
// Tryb programowy: po powrocie na konsolę ponownie ustaw tryb ekranu z ostatnią klatką Kafla
void restoreSoftwareMode();
// Przed QGuiApplication: miejsce (libseat) i platforma eglfs z integracją kafel_kms. false = nie da się
// (np. konsola w tle, brak logind/seatd) – Kafel kończy się kodem 3, skrypt sesji użyje hosta.
bool prepare();
// Po QGuiApplication: wejście (libinput), gesty, układ klawiatury, wstrzymanie/wznowienie przy zmianie konsoli
void start(Gestures *gestures, SystemConfig *config);
// Wygaszenie ekranu: okna ukryte (brak klatek), wyjścia wyłączone przez DPMS; włączenie – tryb ustawiany od nowa.
// Działa razem z przełączaniem konsol (ekran ukryty, dopóki którykolwiek powód trwa).
void setBlanked(bool on);
// Przed grabWindow(): scena ma być narysowana, nawet gdy program jest wyświetlany wprost (directscanout.h)
void composeScene(QQuickWindow *window);
bool blanked();
// Wywoływane przez wejście, gdy użytkownik dotknie czegokolwiek przy wygaszonym ekranie (zdarzenie nie trafia
// do programów), oraz po powrocie na konsolę Kafla
void setWakeHandler(std::function<void()> handler);
void wake();
// DPMS wszystkich wyjść (kmsintegration.cpp: eglfs; softkms.cpp: tryb programowy)
void setOutputsPower(bool on);
void setSoftwareOutputsPower(bool on);
// Krzywe gamma (światło nocne): mnożniki kanałów 0..1; true = przynajmniej jedno wyjście je przyjęło.
// Tylko gdy Kafel jest panem karty (aktywna konsola). setGamma wybiera tryb GPU albo programowy.
bool setGamma(double r, double g, double b);
bool setHardwareGamma(double r, double g, double b);
bool setSoftwareGamma(double r, double g, double b);
// Wywoływane przy przejściu na inną konsolę (przed oddaniem karty) i po powrocie – np. barwy neutralne/ponownie
void setConsoleHandlers(std::function<void()> leaving, std::function<void()> back);
// Po powrocie na konsolę: wymuś ustawienie trybu ekranu przy następnej klatce (inna konsola mogła go zmienić)
void resetModes();
// Zmiana trybu ekranu w trakcie sesji (tylko eglfs). setMode chowa okna (rysowanie stoi), wymienia powierzchnię
// i pokazuje je z powrotem; sam tryb karta dostaje z pierwszą klatką – modeOnScreen mówi, czy go przyjęła.
bool setMode(QScreen *screen, int mode);         // mode: numer na liście trybów wyjścia (findMode)
bool swapMode(QScreen *screen, int mode);        // część w kmsplugin.cpp – tylko przy ukrytych oknach
bool modeOnScreen(QScreen *screen);
int findMode(QScreen *screen, int width, int height, double hz);     // -1 = nie ma takiego
int currentMode(QScreen *screen);
// Obrót ekranów w stopniach zgodnie z ruchem wskazówek (tylko eglfs). Karta dostaje obraz już obrócony
// (rotatedtarget.h); geometry() ekranu jest po obrocie, rawGeometry() – panelu. Od razu, tryb zostaje ten sam.
void setRotations(const QMap<QString, int> &degrees);
void loadRotations(const QMap<QString, int> &degrees);     // przed powstaniem ekranów
int rotationFor(const QString &name);
void swapRotation(QScreen *screen, int degrees);           // część w kmsplugin.cpp – tylko przy ukrytych oknach
int rotationOf(const QScreen *screen);
QString panelName();                             // ekran wbudowany; "" = nie ma
void setSensorAvailable(bool on);                // czujnik położenia – dla strony Wyświetlacz (describeOutputs)
QPointF toContent(const QPointF &panel, int degrees);      // miejsce na panelu 0..1 → miejsce w obrazie 0..1
QPointF toPanel(const QPointF &content, int degrees);
// Układ ekranów w trakcie sesji (tylko eglfs)
void arrange(const QStringList &order);          // obok siebie w tej kolejności, wyłączone na końcu
void makePrimary(QScreen *screen);               // powłoka przechodzi na ten ekran, okna się zamieniają
void darkenOff();                                // gasi ekrany wyłączone w Ustawieniach (ActiveScreens)
void followScreens();                            // okna przy zmianie ekranu głównego i odłączaniu – przed Displays
void moveShellTo(QScreen *primary);              // części w kmsplugin.cpp
void abandon(QScreen *screen, bool replaced = false);        // okno ekranu oddaje powierzchnię; replaced: zaraz powstanie tam inne
// Kursor zostaje w tym samym miejscu na szkle: przed zmianą zapamiętać, po zmianie ustawić
void holdPointer();
void scaleChanged();
struct PointerAt { QScreen *screen = nullptr; QPoint pixels; };
PointerAt pointerAt();                           // ekran i miejsce wskaźnika w pikselach
QScreen *screenNamed(const QString &name);
bool asyncFlips();                               // karta umie zmienić obraz bez czekania na odświeżenie
// Rodzaj treści dla monitora na HDMI (właściwość złącza „content type”): 0 = brak, 1 = zdjęcie, 2 = film, 3 = gra
void setContentType(const QString &screen, int content);
bool showing();                                  // Kafel ma kartę i ekran nie jest wygaszony
QString pickCard();
// Wyjścia dla Ustawień → Wyświetlacz: [{name, description, enabled, current, modes, applyOnLogin}]
QJsonArray describeOutputs();
// Część panelu (współrzędne 0..1) zajęta przez obraz: przy trybie o innych proporcjach niż panel wbudowany
// sterownik dodaje pasy (zachowanie proporcji) albo wyśrodkowuje obraz – dotyk i rysik trzeba przeliczyć.
QRectF panelImageArea();
// Ekran, który pokrywa ekran dotykowy i rysik: panel wbudowany (eDP/LVDS/DSI), inaczej główny
QScreen *touchScreen();
// Atlas kursorów eglfs z motywu kursorów systemu (np. Breeze) – przed QGuiApplication; ścieżka JSON albo ""
QString writeCursorAtlas(double scale, int degrees = 0);         // zestaw kursorów w tej skali i obrocie; ustawia też QT_QPA_EGLFS_CURSOR
// Po zmianie motywu kursora w trakcie sesji: nowy atlas i nowy kursor sprzętowy (tylko eglfs)
void reloadCursor();
QString writeEglfsConfig(const QString &card);
// Zakończony page flip ekranu (integracja kafel_kms, kmsplugin.cpp): numer vblank i czas (CLOCK_MONOTONIC).
// Wołane z wątku czytnika zdarzeń DRM – obsługa musi być bezpieczna wątkowo.
// async: obraz zmienił się w trakcie odświeżania – to nie jest chwila vblank.
using PageFlipHandler = std::function<void(QScreen *screen, unsigned sequence, unsigned sec, unsigned usec, bool async)>;
void setPageFlipHandler(PageFlipHandler handler);
// ekran zgłasza page flip (tryb KMS z GPU); inaczej – brak czasu z karty
bool hasPageFlipEvents(QScreen *screen);

}
