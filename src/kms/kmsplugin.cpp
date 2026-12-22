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
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmwindow_p.h>
#include <qpa/qplatformnativeinterface.h>
#include <qpa/qwindowsysteminterface.h>
#include <xf86drmMode.h>

#include <algorithm>
#include <cstring>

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

// Okno, któremu można wymienić powierzchnię (gbm + EGL) bez niszczenia go. QWindow::destroy() się nie nadaje: przy
// kilku ekranach eglfs zwalnia powierzchnię tylko jednego z okien, a ponowne utworzenie kończy się qFatal.
class KafelKmsWindow : public QEglFSKmsGbmWindow
{
public:
    using QEglFSKmsGbmWindow::QEglFSKmsGbmWindow;
    void releaseSurface() { invalidateSurface(); }      // zdejmuje też znacznik Created i główną powierzchnię ekranu,
    void renewSurface() { create(); }                   // więc create() tworzy je od nowa w rozmiarze ekranu
};

class KafelKmsIntegration : public QEglFSKmsGbmIntegration
{
public:
    QEglFSWindow *createWindow(QWindow *window) const override { return new KafelKmsWindow(window, this); }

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

bool swapMode(QScreen *screen, int mode)
{
    auto *target = screen ? dynamic_cast<KafelKmsScreen *>(screen->handle()) : nullptr;
    if (!target || mode < 0 || mode >= target->output().modes.size()) return false;

    QList<KafelKmsWindow *> windows;
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (auto *k = dynamic_cast<KafelKmsWindow *>(w->handle()); k && k->hasNativeWindow()) windows << k;

    target->waitForFlip();                     // karta oddała ostatni bufor – starą powierzchnię można zwolnić
    for (KafelKmsWindow *w : std::as_const(windows))
        if (w->QEglFSWindow::screen() == target) w->releaseSurface();
    const drmModeModeInfo &m = target->output().modes.at(mode);
    target->output().mode = mode;
    target->output().size = QSize(m.hdisplay, m.vdisplay);
    target->output().mode_set = false;
    for (KafelKmsWindow *w : std::as_const(windows))
        if (w->QEglFSWindow::screen() == target) w->renewSurface();

    // ekrany stoją obok siebie: te po prawej przesuwają się o różnicę szerokości (jak układ poziomy w Qt)
    QList<KafelKmsScreen *> screens;
    for (QScreen *s : QGuiApplication::screens())
        if (auto *k = dynamic_cast<KafelKmsScreen *>(s->handle())) screens << k;
    std::stable_sort(screens.begin(), screens.end(), [](KafelKmsScreen *a, KafelKmsScreen *b) { return a->geometry().x() < b->geometry().x(); });
    int x = 0;
    for (KafelKmsScreen *s : std::as_const(screens)) {
        s->setVirtualPosition(QPoint(x, 0));
        x += s->geometry().width();
        QWindowSystemInterface::handleScreenGeometryChange(s->screen(), s->geometry(), s->availableGeometry());
    }
    QWindowSystemInterface::handleScreenRefreshRateChange(screen, target->refreshRate());
    for (KafelKmsWindow *w : std::as_const(windows)) w->setGeometry(QRect());        // cały ekran, w nowym miejscu
    QWindowSystemInterface::flushWindowSystemEvents(QEventLoop::ExcludeUserInputEvents);
    return true;
}

bool modeOnScreen(QScreen *screen)
{
    auto *s = screen ? dynamic_cast<KafelKmsScreen *>(screen->handle()) : nullptr;
    if (!s) return false;
    const QKmsOutput &o = s->output();
    const int fd = int(reinterpret_cast<qintptr>(QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("dri_fd")));
    drmModeCrtc *c = drmModeGetCrtc(fd, o.crtc_id);
    const drmModeModeInfo &m = o.modes.at(o.mode);
    const bool same = c && c->mode_valid && c->mode.hdisplay == m.hdisplay && c->mode.vdisplay == m.vdisplay && c->mode.clock == m.clock
                      && c->mode.htotal == m.htotal && c->mode.vtotal == m.vtotal;
    if (c) drmModeFreeCrtc(c);
    return same;
}

bool hasPageFlipEvents(QScreen *screen)
{
    return screen && dynamic_cast<KafelKmsScreen *>(screen->handle()) != nullptr;
}

} // namespace Kms

#include "kmsplugin.moc"

// rejestracja statycznej wtyczki (Qt szuka integracji eglfs także wśród wtyczek statycznych)
Q_IMPORT_PLUGIN(KafelKmsIntegrationPlugin)
