// Integracja eglfs „kafel_kms”: standardowa eglfs_kms (GBM) z Qt z jednym dodatkiem – ekran zgłasza zakończenie
// każdego page flip (numer i czas vblank od sterownika). Z tego Kafel wie, kiedy klatka naprawdę pojawiła się na
// ekranie: wp_presentation dla programów (src/presentation.*). Statyczna wtyczka w pliku kafel – bez osobnej
// biblioteki do instalowania; Qt znajduje ją po kluczu (QT_QPA_EGLFS_INTEGRATION=kafel_kms, kms.cpp).

#include "kms.h"
#include "rotatedtarget.h"
#include "../displays.h"

#include <QCursor>
#include <QGuiApplication>
#include <QMutex>
#include <QPixmap>
#include <QTransform>
#include <QtPlugin>
#include <QScreen>
#include <QTimer>
#include <QtEglFSDeviceIntegration/private/qeglfscontext_p.h>
#include <QtEglFSDeviceIntegration/private/qeglfsdeviceintegration_p.h>
#include <QtEglFSDeviceIntegration/private/qeglfshooks_p.h>
#include <QtEglFSDeviceIntegration/private/qeglfsintegration_p.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmcursor_p.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmdevice_p.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmintegration_p.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmscreen_p.h>
#include <qpa/qplatformcursor.h>
#include <QtEglFsKmsGbmSupport/private/qeglfskmsgbmwindow_p.h>
#include <QtOpenGL/private/qopenglcompositor_p.h>
#include <qpa/qplatformfontdatabase.h>
#include <qpa/qplatformintegrationplugin.h>
#include <qpa/qplatformnativeinterface.h>
#include <qpa/qplatformservices.h>
#include <qpa/qwindowsysteminterface.h>
#include <xf86drmMode.h>

#include <algorithm>
#include <atomic>
#include <tuple>

// Destruktor QKmsDevice nie jest eksportowany przez Qt (moduł KmsSupport jest wewnętrzny), a podklasa urządzenia
// odwołuje się do niego. Podajemy sam symbol (etykieta asemblera; definicja w C++ wciągnęłaby tablicę wirtualną
// QKmsDevice z kolejnymi ukrytymi metodami). Woła się raz – przy zamykaniu Kafla: tryb atomic jest wyłączony
// (kms.cpp), więc nie ma czego zwalniać na karcie; kilka pól klasy zostaje niezwolnionych przy wyjściu z programu.
extern "C" void kafelKmsDeviceBaseDtor(void *) __asm__("_ZN10QKmsDeviceD2Ev");
extern "C" void kafelKmsDeviceBaseDtor(void *) {}

// QFbVtHandler (QtFbSupport, wewnętrzny moduł Qt) jest polem QEglFSIntegration – jego klasy tu nie znamy, ale to
// QObject, więc destruktor wirtualny wystarcza
template <> void QScopedPointerDeleter<QFbVtHandler>::cleanup(QFbVtHandler *handler) noexcept { delete reinterpret_cast<QObject *>(handler); }

namespace {
QMutex g_flipLock;
Kms::PageFlipHandler g_flipHandler;
}

// Kursor sprzętowy, jeden na wszystkie ekrany. Qt liczy jego miejsce według ekranu okna, które dostaje zdarzenie
// (przy przeciąganiu – poprzedniego); tu decyduje ekran pod wskaźnikiem, także o rozmiarze (własna skala ekranu).
class KafelKmsCursor : public QPlatformCursor
{
public:
    void pointerEvent(const QMouseEvent &event) override;
    void changeCursor(QCursor *cursor, QWindow *window) override;
    void setPos(const QPoint &pos) override;
    QPoint pos() const override;
    void restore();                   // po utworzeniu kursora od nowa: ostatni kształt i miejsce
private:
    QCursor m_last;
    QPoint m_pos;
};

class KafelKmsScreen : public QEglFSKmsGbmScreen
{
public:
    ~KafelKmsScreen() override;
    QPlatformCursor *cursor() const override;
    KafelKmsScreen(QEglFSKmsDevice *device, const QKmsOutput &output, bool headless)
        : QEglFSKmsGbmScreen(device, output, headless), m_rotation(Kms::rotationFor(output.name)) {}

    // rozmiar po obrocie – tego używa Qt i cały Kafel; powierzchnia dla karty powstaje według rawGeometry()
    QRect geometry() const override
    {
        QRect r = rawGeometry();
        // Qt szuka ekranu dla kursora po geometry() i liczy w nim miejsce: na czas setPos – panel i tylko ten ekran
        if (s_cursorOn) return s_cursorOn == this ? r : QRect(-100000, -100000, 1, 1);
        if (rotation() % 180) r.setSize(r.size().transposed());
        return r;
    }
    QSizeF physicalSize() const override
    {
        const QSizeF s = QEglFSKmsGbmScreen::physicalSize();
        return rotation() % 180 ? s.transposed() : s;
    }
    int rotation() const { return m_rotation; }
    void setRotation(int degrees) { m_rotation = degrees; }
    static inline thread_local const KafelKmsScreen *s_cursorOn = nullptr;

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
private:
    std::atomic<int> m_rotation;         // czyta też wątek rysowania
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
    void dropCursor() { destroyGlobalCursor(); }
    // Qt czyta atlas tylko przy tworzeniu kursora, więc tworzymy go od nowa
    void recreateCursor(QEglFSKmsGbmScreen *screen)
    {
        destroyGlobalCursor();
        createGlobalCursor(screen);
    }
    qreal cursorScale = 0;             // skala i obrót, w których są obrazy kursora
    int cursorRotation = 0;
    QPlatformScreen *createHeadlessScreen() override
    {
        destroyGlobalCursor();
        return new KafelKmsScreen(this, QKmsOutput(), true);
    }
};

// Koniec sesji: Qt usuwa ekrany po kolei, a kursor przy swoim końcu chowa się na wszystkich – także już usuniętych.
// Dlatego znika z pierwszym z nich. (Przy odłączeniu monitora Qt samo przenosi go wcześniej na inny ekran.)
KafelKmsScreen::~KafelKmsScreen() { if (QCoreApplication::closingDown() && g_device) g_device->dropCursor(); }

static KafelKmsCursor *kmsCursor() { static auto *c = new KafelKmsCursor; return c; }
QPlatformCursor *KafelKmsScreen::cursor() const { return g_device && g_device->globalCursor() ? kmsCursor() : nullptr; }

void KafelKmsCursor::pointerEvent(const QMouseEvent &event)
{
    const Kms::PointerAt at = Kms::pointerAt();
    if (at.screen && (!qFuzzyCompare(at.screen->devicePixelRatio(), g_device->cursorScale) || Kms::rotationOf(at.screen) != g_device->cursorRotation)) Kms::reloadCursor();
    else setPos(at.screen ? at.pixels : event.globalPosition().toPoint());
}
// Własny kursor programu (obraz) na obróconym ekranie – zestaw motywu obraca writeCursorAtlas
static QCursor turnedCursor(const QCursor &cursor, int degrees)
{
    if (!degrees || cursor.shape() != Qt::BitmapCursor || cursor.pixmap().isNull()) return cursor;
    const QImage img = cursor.pixmap().toImage();
    const QPoint hot = cursor.hotSpot();
    const int right = img.width() - 1, bottom = img.height() - 1;
    const QPoint at = degrees == 90 ? QPoint(bottom - hot.y(), hot.x())
                    : degrees == 180 ? QPoint(right - hot.x(), bottom - hot.y()) : QPoint(hot.y(), right - hot.x());
    return QCursor(QPixmap::fromImage(img.transformed(QTransform().rotate(degrees))), at.x(), at.y());
}
void KafelKmsCursor::changeCursor(QCursor *cursor, QWindow *window)
{
    m_last = cursor ? *cursor : QCursor(Qt::ArrowCursor);
    if (QPlatformCursor *c = g_device->globalCursor()) {
        QCursor shown = turnedCursor(m_last, g_device->cursorRotation);
        c->changeCursor(&shown, window);
    }
}
void KafelKmsCursor::setPos(const QPoint &pos)
{
    m_pos = pos;
    QPlatformCursor *c = g_device->globalCursor();
    if (!c) return;
    for (QScreen *s : QGuiApplication::screens()) {
        auto *k = dynamic_cast<KafelKmsScreen *>(s->handle());
        const QRect g = k ? k->geometry() : QRect();
        if (!g.contains(pos)) continue;
        const QSize panel = k->rawGeometry().size();
        const QPoint at = pos - g.topLeft();
        const QPoint raw = k->rotation() == 90 ? QPoint(panel.width() - 1 - at.y(), at.x())
                         : k->rotation() == 180 ? QPoint(panel.width() - 1 - at.x(), panel.height() - 1 - at.y())
                         : k->rotation() == 270 ? QPoint(at.y(), panel.height() - 1 - at.x()) : at;
        KafelKmsScreen::s_cursorOn = k;
        c->setPos(k->rawGeometry().topLeft() + raw);
        KafelKmsScreen::s_cursorOn = nullptr;
        return;
    }
    c->setPos(pos);
}
QPoint KafelKmsCursor::pos() const { return m_pos; }
void KafelKmsCursor::restore()
{
    QPlatformCursor *c = g_device->globalCursor();
    if (!c) return;
    QCursor shown = turnedCursor(m_last, g_device->cursorRotation);
    c->changeCursor(&shown, nullptr);
    if (const Kms::PointerAt at = Kms::pointerAt(); at.screen) setPos(at.pixels);
}

// Okno, któremu można wymienić powierzchnię (gbm + EGL) bez niszczenia go. QWindow::destroy() się nie nadaje: przy
// kilku ekranach eglfs zwalnia powierzchnię tylko jednego z okien, a ponowne utworzenie kończy się qFatal.
class KafelKmsWindow : public QEglFSKmsGbmWindow
{
public:
    using QEglFSKmsGbmWindow::QEglFSKmsGbmWindow;
    // eglfs zwalnia powierzchnię tylko oknu, które utworzył jako ostatnie; reszta zostawiałaby ekran „zajęty”
    ~KafelKmsWindow() override
    {
        if (!hasNativeWindow() || m_surface == EGL_NO_SURFACE || !QPlatformWindow::screen() || screen()->primarySurface() != m_surface) return;
        QOpenGLCompositor::instance()->removeWindow(this);
        static_cast<QEglFSKmsGbmScreen *>(screen())->waitForFlip();
        invalidateSurface();
    }
    void releaseSurface() { invalidateSurface(); }      // zdejmuje też znacznik Created i główną powierzchnię ekranu,
    void renewSurface() { create(); }                   // więc create() tworzy je od nowa w rozmiarze ekranu
};

// Kontekst OpenGL okien: na obróconym ekranie „domyślny bufor” Qt to nasz bufor w rozmiarze po obrocie, więc cała
// reszta (scena, zrzuty, udostępnianie) nie wie o obrocie; przed oddaniem klatki trafia obrócony na ekran.
class KafelContext : public QEglFSContext
{
public:
    using QEglFSContext::QEglFSContext;
    static const KafelKmsScreen *turned(QPlatformSurface *surface)
    {
        if (!surface || surface->surface()->surfaceClass() != QSurface::Window) return nullptr;
        auto *w = dynamic_cast<KafelKmsWindow *>(static_cast<QPlatformWindow *>(surface));
        if (!w || !w->hasNativeWindow() || !w->QPlatformWindow::screen()) return nullptr;
        auto *s = static_cast<const KafelKmsScreen *>(w->QEglFSWindow::screen());
        return s->rotation() ? s : nullptr;
    }
    GLuint defaultFramebufferObject(QPlatformSurface *surface) const override
    {
        const KafelKmsScreen *s = turned(surface);
        QOpenGLContext *current = QOpenGLContext::currentContext();
        if (!s || !current || current->handle() != this) return 0;
        const QSize panel = s->rawGeometry().size();
        return m_target.ensure(s->rotation() % 180 ? panel.transposed() : panel);
    }
    void swapBuffers(QPlatformSurface *surface) override
    {
        if (const KafelKmsScreen *s = turned(surface)) m_target.blit(s->rotation(), s->rawGeometry().size());
        else if (m_target.isValid()) m_target.release();
        QEglFSContext::swapBuffers(surface);
    }
    void release() { m_target.release(); }
private:
    mutable RotatedTarget m_target;
};

class KafelEglfs : public QEglFSIntegration
{
public:
    // jak w QEglFSIntegration, tylko kontekst nasz
    QPlatformOpenGLContext *createPlatformOpenGLContext(QOpenGLContext *context) const override
    {
        auto *share = static_cast<QEGLPlatformContext *>(context->shareHandle());
        EGLDisplay dpy = share ? share->eglDisplay() : display();
        const QSurfaceFormat format = qt_egl_device_integration()->surfaceFormatFor(context->format());
        EGLConfig config = QEglFSDeviceIntegration::chooseConfig(dpy, format);
        auto *out = new KafelContext(format, share, dpy, &config);
        QObject::connect(context, &QOpenGLContext::aboutToBeDestroyed, context, [context, out] {
            if (QOpenGLContext::currentContext() == context) out->release();
        }, Qt::DirectConnection);
        return out;
    }
};

class KafelEglfsPlugin : public QPlatformIntegrationPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QPA.QPlatformIntegrationFactoryInterface.5.3" FILE "eglfs_kafel.json")
public:
    using QPlatformIntegrationPlugin::create;
    QPlatformIntegration *create(const QString &, const QStringList &) override { return new KafelEglfs; }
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
    if (!g_device || !screen) return;
    const PointerAt at = pointerAt();
    g_device->cursorScale = (at.screen ? at.screen : primary)->devicePixelRatio();
    g_device->cursorRotation = rotationOf(at.screen ? at.screen : primary);
    if (writeCursorAtlas(g_device->cursorScale, g_device->cursorRotation).isEmpty()) return;
    g_device->recreateCursor(screen);
    kmsCursor()->restore();
    if (qEnvironmentVariableIsSet("KAFEL_WM_STATE")) qInfo("kafel: KMS: kursor w skali %d%%", qRound(g_device->cursorScale * 100));     // testy
}

static QList<KafelKmsWindow *> kmsWindows()
{
    QList<KafelKmsWindow *> out;
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (auto *k = dynamic_cast<KafelKmsWindow *>(w->handle()); k && k->hasNativeWindow() && !w->property("kafelGone").toBool()) out << k;
    return out;
}

void arrange(const QStringList &order)
{
    QList<KafelKmsScreen *> screens;
    for (QScreen *s : QGuiApplication::screens())
        if (auto *k = dynamic_cast<KafelKmsScreen *>(s->handle())) screens << k;
    const auto rank = [&](KafelKmsScreen *s) {
        const int i = int(order.indexOf(s->name()));
        return std::tuple(ActiveScreens::isOff(s->screen()), i < 0 ? int(order.size()) : i, s->geometry().x());
    };
    std::stable_sort(screens.begin(), screens.end(), [&](KafelKmsScreen *a, KafelKmsScreen *b) { return rank(a) < rank(b); });
    int x = 0;
    for (KafelKmsScreen *s : std::as_const(screens)) {
        s->setVirtualPosition(QPoint(x, 0));
        x += s->geometry().width();
        QWindowSystemInterface::handleScreenGeometryChange(s->screen(), s->geometry(), s->availableGeometry());
    }
    for (KafelKmsWindow *w : kmsWindows()) w->setGeometry(QRect());                  // cały ekran, w nowym miejscu
    QWindowSystemInterface::flushWindowSystemEvents(QEventLoop::ExcludeUserInputEvents);
}

void moveShellTo(QScreen *primary)
{
    KafelKmsWindow *shell = nullptr, *other = nullptr;
    for (KafelKmsWindow *w : kmsWindows()) {
        if (w->window()->objectName() == QLatin1String("kafel-shell")) shell = w;
        else if (w->window()->screen() == primary) other = w;
    }
    if (!shell || shell->window()->screen() == primary) return;
    QScreen *old = shell->window()->screen();
    // Podłączany ekran Qt zgłasza, zanim dopisze go do rodzeństwa pozostałych – bez tego setScreen tworzyłby okno od nowa
    QList<QPlatformScreen *> all;
    for (QScreen *s : QGuiApplication::screens()) all << s->handle();
    for (QPlatformScreen *s : std::as_const(all))
        if (auto *k = dynamic_cast<KafelKmsScreen *>(s)) k->setVirtualSiblings(all);
    const bool oldStays = QGuiApplication::screens().contains(old);       // false: właśnie odłączany
    for (KafelKmsWindow *w : { shell, other })
        if (w) { static_cast<KafelKmsScreen *>(w->QEglFSWindow::screen())->waitForFlip(); w->releaseSurface(); }
    // rodzeństwo na jednej karcie: Qt zmienia tylko ekran, okna nie tworzy od nowa
    shell->window()->setScreen(primary);
    shell->renewSurface();
    if (other && oldStays) {
        other->window()->setScreen(old);
        other->renewSurface();
    } else if (other) {
        // Zniknie razem z wierszem Displays. Bez setScreen: odłączany ekran nie jest już rodzeństwem, więc Qt
        // utworzyłoby okno od nowa – drugie na ekranie powłoki (eglfs: koniec programu)
        other->window()->setProperty("kafelGone", true);
    }
    for (KafelKmsWindow *w : kmsWindows()) w->setGeometry(QRect());
    QWindowSystemInterface::flushWindowSystemEvents(QEventLoop::ExcludeUserInputEvents);
    Displays::refreshWindows();                                             // ekrany mogą mieć różną skalę
    qInfo("kafel: KMS: powłoka na ekranie %s", qPrintable(primary->name()));
}

void abandon(QScreen *screen)
{
    for (KafelKmsWindow *w : kmsWindows())
        if (w->window()->screen() == screen) {
            w->window()->setProperty("kafelGone", true);
            w->window()->hide();
            static_cast<KafelKmsScreen *>(w->QEglFSWindow::screen())->waitForFlip();
            w->releaseSurface();
        }
}

int rotationOf(const QScreen *screen)
{
    auto *s = screen ? dynamic_cast<const KafelKmsScreen *>(screen->handle()) : nullptr;
    return s ? s->rotation() : 0;
}

void swapRotation(QScreen *screen, int degrees)
{
    auto *target = screen ? dynamic_cast<KafelKmsScreen *>(screen->handle()) : nullptr;
    if (!target) return;
    target->waitForFlip();
    target->setRotation(degrees);              // powierzchnia dla karty zostaje; bufor okna powstaje z pierwszą klatką
}

bool swapMode(QScreen *screen, int mode)
{
    auto *target = screen ? dynamic_cast<KafelKmsScreen *>(screen->handle()) : nullptr;
    if (!target || mode < 0 || mode >= target->output().modes.size()) return false;

    const QList<KafelKmsWindow *> windows = kmsWindows();

    target->waitForFlip();                     // karta oddała ostatni bufor – starą powierzchnię można zwolnić
    for (KafelKmsWindow *w : std::as_const(windows))
        if (w->QEglFSWindow::screen() == target) w->releaseSurface();
    const drmModeModeInfo &m = target->output().modes.at(mode);
    target->output().mode = mode;
    target->output().size = QSize(m.hdisplay, m.vdisplay);
    target->output().mode_set = false;
    for (KafelKmsWindow *w : std::as_const(windows))
        if (w->QEglFSWindow::screen() == target) w->renewSurface();

    arrange({});
    QWindowSystemInterface::handleScreenRefreshRateChange(screen, target->refreshRate());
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
Q_IMPORT_PLUGIN(KafelEglfsPlugin)
