// Integracja eglfs „kafel_kms”: standardowa eglfs_kms (GBM) z Qt z jednym dodatkiem – ekran zgłasza zakończenie
// każdego page flip (numer i czas vblank od sterownika). Z tego Kafel wie, kiedy klatka naprawdę pojawiła się na
// ekranie: wp_presentation dla programów (src/presentation.*). Statyczna wtyczka w pliku kafel – bez osobnej
// biblioteki do instalowania; Qt znajduje ją po kluczu (QT_QPA_EGLFS_INTEGRATION=kafel_kms, kms.cpp).

#include "kms.h"

#include <QCursor>
#include <QGuiApplication>
#include <QMutex>
#include <QtPlugin>
#include <QScreen>
#include <QTimer>
#include <QtEglFSDeviceIntegration/private/qeglfsdeviceintegration_p.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmcursor_p.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmdevice_p.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmintegration_p.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmscreen_p.h>

// Destruktor QKmsDevice nie jest eksportowany przez Qt (moduł KmsSupport jest wewnętrzny), a podklasa urządzenia
// odwołuje się do niego. Podajemy sam symbol (etykieta asemblera; definicja w C++ wciągnęłaby tablicę wirtualną
// QKmsDevice z kolejnymi ukrytymi metodami). Woła się raz – przy zamykaniu Kafla: tryb atomic jest wyłączony
// (kms.cpp), więc nie ma czego zwalniać na karcie; kilka pól klasy zostaje niezwolnionych przy wyjściu z programu.
extern "C" void kafelKmsDeviceBaseDtor(void *) __asm__("_ZN10QKmsDeviceD2Ev");
extern "C" void kafelKmsDeviceBaseDtor(void *) {}

namespace {
QMutex g_flipLock;
Kms::PageFlipHandler g_flipHandler;
}

class KafelKmsScreen : public QEglFSKmsGbmScreen
{
public:
    KafelKmsScreen(QEglFSKmsDevice *device, const QKmsOutput &output, bool headless)
        : QEglFSKmsGbmScreen(device, output, headless) {}

    // wątek czytnika zdarzeń DRM (albo wątek renderowania – bez czytnika); czas: CLOCK_MONOTONIC
    void pageFlipped(unsigned int sequence, unsigned int tv_sec, unsigned int tv_usec) override
    {
        QEglFSKmsGbmScreen::pageFlipped(sequence, tv_sec, tv_usec);
        Kms::PageFlipHandler handler;
        {
            QMutexLocker lock(&g_flipLock);
            handler = g_flipHandler;
        }
        if (handler) handler(screen(), sequence, tv_sec, tv_usec);
    }
};

class KafelKmsDevice;
static KafelKmsDevice *g_device = nullptr;

class KafelKmsDevice : public QEglFSKmsGbmDevice
{
public:
    using QEglFSKmsGbmDevice::QEglFSKmsGbmDevice;

    QPlatformScreen *createScreen(const QKmsOutput &output) override
    {
        auto *screen = new KafelKmsScreen(this, output, false);
        // jak w QEglFSKmsGbmDevice: kursor sprzętowy chwilę po ekranie (niektóre sterowniki nie lubią obu naraz)
        QTimer::singleShot(1, [screen, this] { createGlobalCursor(screen); });
        g_device = this;
        return screen;
    }
    // Qt czyta atlas tylko przy tworzeniu kursora, więc tworzymy go od nowa
    void recreateCursor(QEglFSKmsGbmScreen *screen)
    {
        destroyGlobalCursor();
        createGlobalCursor(screen);
        if (QPlatformCursor *c = globalCursor()) c->setPos(QCursor::pos());
    }
    QPlatformScreen *createHeadlessScreen() override
    {
        destroyGlobalCursor();
        return new KafelKmsScreen(this, QKmsOutput(), true);
    }
};

class KafelKmsIntegration : public QEglFSKmsGbmIntegration
{
protected:
    QKmsDevice *createDevice() override
    {
        // wybór karty, podłączanie monitorów i obserwacja pliku konfiguracji – jak w eglfs_kms; urządzenie – nasze
        QKmsDevice *base = QEglFSKmsGbmIntegration::createDevice();
        delete base;              // jeszcze nieotwarte
        // karta z pliku konfiguracji eglfs (Kafel zapisuje ją zawsze – writeEglfsConfig)
        QString path = screenConfig()->devicePath();
        if (path.isEmpty()) path = Kms::pickCard();
        return new KafelKmsDevice(screenConfig(), path);
    }
};

class KafelKmsIntegrationPlugin : public QEglFSDeviceIntegrationPlugin
{
    Q_OBJECT
    // IID dosłownie (= QEglFSDeviceIntegrationFactoryInterface_iid): moc nie widzi prywatnych nagłówków eglfs
    Q_PLUGIN_METADATA(IID "org.qt-project.qt.qpa.egl.QEglFSDeviceIntegrationFactoryInterface.5.5" FILE "kafel_kms.json")
public:
    QEglFSDeviceIntegration *create() override { return new KafelKmsIntegration; }
};

namespace Kms {

void setPageFlipHandler(PageFlipHandler handler)
{
    QMutexLocker lock(&g_flipLock);
    g_flipHandler = std::move(handler);
}

void reloadCursor()
{
    QScreen *primary = QGuiApplication::primaryScreen();
    auto *screen = primary ? dynamic_cast<KafelKmsScreen *>(primary->handle()) : nullptr;
    if (!g_device || !screen || writeCursorAtlas().isEmpty()) return;     // ścieżka atlasu się nie zmienia
    g_device->recreateCursor(screen);
}

bool hasPageFlipEvents(QScreen *screen)
{
    return screen && dynamic_cast<KafelKmsScreen *>(screen->handle()) != nullptr;
}

} // namespace Kms

#include "kmsplugin.moc"

// rejestracja statycznej wtyczki (Qt szuka integracji eglfs także wśród wtyczek statycznych)
Q_IMPORT_PLUGIN(KafelKmsIntegrationPlugin)
