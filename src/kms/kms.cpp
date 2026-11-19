#include "kms.h"
#include "kmsinput.h"
#include "seat.h"
#include "../gestures.h"
#include "../sysconfig.h"

#include <QGuiApplication>
#include <QPointer>
#include <QWindow>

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
        if (const QString atlas = writeCursorAtlas(); !atlas.isEmpty())
            qputenv("QT_QPA_EGLFS_CURSOR", atlas.toLocal8Bit());
    qunsetenv("QT_QPA_EGLFS_HIDECURSOR");
    qputenv("QT_QPA_PLATFORM", "eglfs");
    qputenv("QT_QPA_EGLFS_INTEGRATION", "eglfs_kms");
    qputenv("QT_QPA_EGLFS_DISABLE_INPUT", "1");        // wejście: KmsInput (libinput przez libseat)
    qputenv("QT_QPA_EGLFS_ALWAYS_SET_MODE", "1");
    if (!qEnvironmentVariableIsSet("QT_QPA_EGLFS_KMS_ATOMIC")) qputenv("QT_QPA_EGLFS_KMS_ATOMIC", "0");
    fprintf(stderr, "kafel: tryb KMS – Kafel rysuje bezpośrednio (bez hosta sesji)\n");
    return true;
}

void start(Gestures *gestures, SystemConfig *config)
{
    auto *input = new KmsInput(gestures, qApp);
    auto applyKeymap = [input, config] {
        input->setKeymap(config->keyboardLayout(), config->keyboardVariant(), config->keyboardOptions());
    };
    applyKeymap();
    QObject::connect(config, &SystemConfig::keyboardChanged, input, applyKeymap);
    if (input->start() && gestures) gestures->setExternalTouchpad();
    Seat::instance()->startNotifier();

    // Inna konsola: przestajemy rysować (okno ukryte – brak klatek i wywołań frame dla klientów) i zamykamy wejście
    static QList<QPointer<QWindow>> hidden;
    QObject::connect(Seat::instance(), &Seat::paused, input, [input] {
        input->suspend();
        hidden.clear();
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (w->isVisible()) { hidden << w; w->hide(); }
    });
    QObject::connect(Seat::instance(), &Seat::resumed, input, [input] {
        if (software())
            restoreSoftwareMode();
        else
            resetModes();
        for (const QPointer<QWindow> &w : std::as_const(hidden))
            if (w) w->showFullScreen();
        hidden.clear();
        input->resume();
    });
}

}
