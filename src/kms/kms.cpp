#include "kms.h"
#include "kmsinput.h"
#include "../keyassist.h"
#include "../screenreader.h"
#include "seat.h"
#include "../displays.h"
#include "../gestures.h"
#include "../sysconfig.h"

#include <QGuiApplication>
#include <QPointer>
#include <QTimer>
#include <QWindow>
#include <qpa/qwindowsysteminterface.h>

#include <cstdio>

namespace Kms {

bool requested() { return qEnvironmentVariableIntValue("KAFEL_KMS") == 1; }

bool prepare()
{
    // Bezpiecznik: wewnątrz innego pulpitu (zmienne jego wyświetlacza) nigdy nie przejmujemy karty graficznej
    if (!qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") || !qEnvironmentVariableIsEmpty("DISPLAY")) {
        fprintf(stderr, "kafel: KMS: działa inny pulpit (WAYLAND_DISPLAY/DISPLAY) – tryb KMS pominięty\n");
        return false;
    }
    if (!Seat::instance()->open()) return false;
    const QString card = pickCard();
    if (card.isEmpty()) {
        fprintf(stderr, "kafel: KMS: brak karty graficznej w /dev/dri\n");
        return false;
    }
    Seat::instance()->setDrmCard(card);         // open() tej ścieżki w Qt pójdzie przez libseat
    // plik konfiguracji czyta też linuxfb (wspólna obsługa KMS w Qt): karta i tryb z Ustawień
    if (!qEnvironmentVariableIsSet("QT_QPA_EGLFS_KMS_CONFIG"))
        qputenv("QT_QPA_EGLFS_KMS_CONFIG", writeEglfsConfig(card).toLocal8Bit());
    fprintf(stderr, "kafel: KMS: karta %s\n", qPrintable(card));
    if (software()) {
        // tryb awaryjny: bez GPU – Qt rysuje do bufora w pamięci, linuxfb kopiuje go do buforów DRM;
        // kursor programowy linuxfb, wejście jak zawsze z KmsInput
        qputenv("QT_QPA_PLATFORM", "linuxfb");
        qputenv("QT_QPA_FB_DRM", "1");
        qputenv("QT_QPA_FB_DISABLE_INPUT", "1");
        qputenv("QT_QUICK_BACKEND", "software");
        fprintf(stderr, "kafel: tryb programowy – obraz liczy procesor (bez EGL/GBM)\n");
        return true;
    }
    // kursor sprzętowy eglfs: obrazy z motywu kursorów systemu zamiast wbudowanych w Qt
    if (!qEnvironmentVariableIsSet("QT_QPA_EGLFS_CURSOR"))
        writeCursorAtlas(qEnvironmentVariable("KAFEL_SCALE").toDouble());
    qunsetenv("QT_QPA_EGLFS_HIDECURSOR");
    // eglfs z Qt z własnym kontekstem OpenGL – obracanie ekranu (kmsplugin.cpp)
    qputenv("QT_QPA_PLATFORM", "eglfs_kafel");
    // eglfs_kms z Qt rozszerzona o zgłaszanie page flip (kmsplugin.cpp) – czas wyświetlenia klatek dla programów
    qputenv("QT_QPA_EGLFS_INTEGRATION", "kafel_kms");
    qputenv("QT_QPA_EGLFS_DISABLE_INPUT", "1");        // wejście: KmsInput (libinput przez libseat)
    qputenv("QT_QPA_EGLFS_ALWAYS_SET_MODE", "1");
    // podłączenie/odłączenie monitora w trakcie pracy: Qt dodaje/usuwa ekran (powłoka tworzy dla niego okno)
    if (!qEnvironmentVariableIsSet("QT_QPA_EGLFS_HOTPLUG_ENABLED")) qputenv("QT_QPA_EGLFS_HOTPLUG_ENABLED", "1");
    if (!qEnvironmentVariableIsSet("QT_QPA_EGLFS_KMS_ATOMIC")) qputenv("QT_QPA_EGLFS_KMS_ATOMIC", "0");
    fprintf(stderr, "kafel: tryb KMS – Kafel rysuje bezpośrednio (bez hosta sesji)\n");
    return true;
}

namespace {
enum HideReason { Paused = 1, Blanked = 2, ModeSet = 4 };
int g_hideReasons = 0;
KmsInput *g_input = nullptr;
QList<QPointer<QWindow>> g_hidden;
std::function<void()> g_wake;

// Ukryte okno = brak klatek i wywołań frame dla klientów (nic nie rysujemy i nie przełączamy buforów)
void setHidden(int reason, bool on)
{
    const int before = g_hideReasons;
    g_hideReasons = on ? (g_hideReasons | reason) : (g_hideReasons & ~reason);
    if (!before && g_hideReasons) {
        g_hidden.clear();
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (w->isVisible()) { g_hidden << w; w->hide(); }
        // Zaległe zdarzenia odsłonięcia muszą dojść teraz: okno, które straci powierzchnię, narysowałoby się inaczej na
        // głównej powierzchni ekranu (QEglFSWindow::surface) i zablokowało ją oknu powłoki
        QWindowSystemInterface::flushWindowSystemEvents(QEventLoop::ExcludeUserInputEvents);
    } else if (before && !g_hideReasons) {
        if (software())
            restoreSoftwareMode();
        else
            resetModes();
        for (const QPointer<QWindow> &w : std::as_const(g_hidden))
            if (w && !w->property("kafelGone").toBool()) w->showFullScreen();
        g_hidden.clear();
        if (!software()) darkenOff();                    // konsola tekstowa mogła zapalić ekrany wyłączone w Ustawieniach
    }
}
}

bool blanked() { return g_hideReasons & Blanked; }

namespace { std::function<void()> g_leaving, g_back; }
void setConsoleHandlers(std::function<void()> leaving, std::function<void()> back)
{
    g_leaving = std::move(leaving);
    g_back = std::move(back);
}

bool showing() { return !g_hideReasons; }

bool setMode(QScreen *screen, int mode)
{
    if (software()) return false;
    holdPointer();
    setHidden(ModeSet, true);
    const bool ok = swapMode(screen, mode);
    setHidden(ModeSet, false);
    if (g_input) g_input->screensChanged();
    // niektóre sterowniki zerują krzywe gamma razem z trybem (światło nocne)
    if (ok) QTimer::singleShot(300, qApp, [] { if (g_back && !(g_hideReasons & Paused)) g_back(); });
    return ok;
}

namespace { QMap<QString, int> g_rotations; }
void loadRotations(const QMap<QString, int> &degrees) { g_rotations = degrees; }
int rotationFor(const QString &name) { return g_rotations.value(name, 0); }

void setRotations(const QMap<QString, int> &degrees)
{
    g_rotations = degrees;                               // także dla ekranów podłączonych później
    if (software()) return;
    QList<QScreen *> turn;
    for (QScreen *s : QGuiApplication::screens())
        if (rotationOf(s) != rotationFor(s->name())) turn << s;
    if (turn.isEmpty()) return;
    holdPointer();
    setHidden(ModeSet, true);
    for (QScreen *s : std::as_const(turn)) {
        qInfo("kafel: KMS: ekran %s obrócony o %d°", qPrintable(s->name()), rotationFor(s->name()));
        if (g_input) g_input->turnHeld(s, rotationOf(s), rotationFor(s->name()));
        swapRotation(s, rotationFor(s->name()));
    }
    arrange({});
    setHidden(ModeSet, false);
    Displays::refreshWindows();
    scaleChanged();
}

QPointF toContent(const QPointF &p, int degrees)
{
    switch (degrees) {
    case 90: return { p.y(), 1 - p.x() };
    case 180: return { 1 - p.x(), 1 - p.y() };
    case 270: return { 1 - p.y(), p.x() };
    }
    return p;
}
QPointF toPanel(const QPointF &c, int degrees) { return toContent(c, (360 - degrees) % 360); }

void holdPointer() { if (g_input) g_input->holdPointer(); }
PointerAt pointerAt() { return g_input ? g_input->pointerAt() : PointerAt(); }
void scaleChanged()
{
    if (!software()) reloadCursor();
    if (g_input) g_input->screensChanged();
}

void makePrimary(QScreen *screen)
{
    if (software() || !screen || screen == QGuiApplication::primaryScreen()) return;
    // Qt zgłasza primaryScreenChanged: najpierw followScreens (okna), potem Displays (model)
    QWindowSystemInterface::handlePrimaryScreenChanged(screen->handle());
}

void followScreens()
{
    if (software()) return;
    const auto follow = [](QScreen *primary) {
        QWindow *shell = nullptr;
        for (QWindow *w : QGuiApplication::topLevelWindows()) if (w->objectName() == QLatin1String("kafel-shell")) shell = w;
        if (!primary || !shell || shell->screen() == primary) return;
        setHidden(ModeSet, true);
        moveShellTo(primary);
        setHidden(ModeSet, false);
    };
    QObject::connect(qApp, &QGuiApplication::primaryScreenChanged, qApp, follow);
    // Podłączony ekran, który Qt uważa za główny (był nim przy logowaniu): Qt zgłasza screenAdded przed
    // primaryScreenChanged, a Displays już wtedy stawia okno na dawnym głównym – powłoka musi zejść wcześniej.
    // Nowy ekran dostaje na razie położenie 0,0, takie jak inny – okna trafiałyby na niewłaściwy.
    QObject::connect(qApp, &QGuiApplication::screenAdded, qApp, [follow](QScreen *) {
        arrange({});
        follow(QGuiApplication::primaryScreen());
    });
    // zanim Qt przeniesie okna odłączonego ekranu na główny (z powierzchnią, której już nie ma)
    QObject::connect(qApp, &QGuiApplication::screenRemoved, qApp, [](QScreen *s) { abandon(s); });
}

bool setGamma(double r, double g, double b)
{
    if (g_hideReasons & Paused) return false;          // kartę ma inna konsola
    return software() ? setSoftwareGamma(r, g, b) : setHardwareGamma(r, g, b);
}
void setWakeHandler(std::function<void()> handler) { g_wake = std::move(handler); }
void wake() { if (g_wake) g_wake(); }

void setBlanked(bool on)
{
    if (on == blanked()) return;
    if (on) {
        setHidden(Blanked, true);
        // na innej konsoli karty nie mamy – wyłączymy tylko stan, ekran pokazuje wtedy tamtą konsolę
        if (!(g_hideReasons & Paused)) {
            if (software()) setSoftwareOutputsPower(false);
            else setOutputsPower(false);
        }
    } else {
        if (!(g_hideReasons & Paused)) {
            if (software()) setSoftwareOutputsPower(true);
            else setOutputsPower(true);
        }
        setHidden(Blanked, false);       // ustawienie trybu przy pierwszej klatce i tak włącza ekran
    }
}

void start(Gestures *gestures, SystemConfig *config)
{
    auto *input = new KmsInput(gestures, qApp);
    g_input = input;
    followScreens();
    auto applyKeymap = [input, config] {
        input->setKeymap(config->keyboardLayout(), config->keyboardVariant(), config->keyboardOptions());
    };
    applyKeymap();
    if (config->numLock()) input->turnNumLockOn();
    QObject::connect(config, &SystemConfig::keyboardChanged, input, applyKeymap);
    auto applyRepeat = [input, config] { input->setKeyRepeat(config->repeatDelay(), config->repeatRate()); };
    auto applyPointer = [input, config] { input->setPointerConfig(config->mouse(), config->touchpad()); };
    applyRepeat();
    applyPointer();
    QObject::connect(config, &SystemConfig::keyRepeatChanged, input, applyRepeat);
    QObject::connect(config, &SystemConfig::pointerChanged, input, applyPointer);
    auto applyAssist = [config] { KeyAssist::instance()->configure(config->accessibility()); };
    applyAssist();
    ScreenReader::instance()->setDirect();
    QObject::connect(config, &SystemConfig::accessibilityChanged, input, applyAssist);
    if (input->start() && gestures) gestures->setExternalTouchpad();
    Seat::instance()->startNotifier();

    // Inna konsola: przestajemy rysować (okno ukryte – brak klatek i wywołań frame dla klientów) i zamykamy wejście
    QObject::connect(Seat::instance(), &Seat::paused, input, [input] {
        if (g_leaving) g_leaving();          // jeszcze mamy kartę (libseat czeka na nas)
        input->suspend();
        setHidden(Paused, true);
    });
    QObject::connect(Seat::instance(), &Seat::resumed, input, [input] {
        // powrót na konsolę Kafla to aktywność użytkownika – wygaszony ekran się budzi
        if (blanked()) wake();
        setHidden(Blanked, false);
        setHidden(Paused, false);
        input->resume();
        // po pierwszej klatce (tryb ustawiony od nowa) – inna konsola mogła zmienić krzywe
        if (g_back) QTimer::singleShot(300, qApp, [] { if (g_back && !(g_hideReasons & Paused)) g_back(); });
    });
}

}
