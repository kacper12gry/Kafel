// Integracja eglfs „kafel_kms”: standardowa eglfs_kms (GBM) z Qt z jednym dodatkiem – ekran zgłasza zakończenie
// każdego page flip (numer i czas vblank od sterownika). Z tego Kafel wie, kiedy klatka naprawdę pojawiła się na
// ekranie: wp_presentation dla programów (src/presentation.*). Statyczna wtyczka w pliku kafel – bez osobnej
// biblioteki do instalowania; Qt znajduje ją po kluczu (QT_QPA_EGLFS_INTEGRATION=kafel_kms, kms.cpp).

#include "kms.h"
#include "rotatedtarget.h"
#include "scanout.h"
#ifdef KAFEL_HAVE_DMABUF
#include "directscanout.h"
#include "../dmabuf/kafeldmabuf.h"
#endif
#include "../displays.h"
#include "../screenmirror.h"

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
#include <drm_fourcc.h>
#include <gbm.h>
#include <sys/stat.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <QOpenGLFunctions>
#include <QQuickWindow>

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

// Bufor programu jako framebuffer karty. Uchwyty GEM trzyma gbm (karta liczy je wspólnie z Mesą – zamknięcie własnego
// uchwytu odebrałoby bufor sterownikowi OpenGL).
static std::atomic<bool> g_cardOpen { false };
// QKmsDevice::fd() nie jest eksportowane
static int cardFd(QEglFSKmsDevice *device) { return gbm_device_get_fd(static_cast<gbm_device *>(device->nativeDisplay())); }
struct Kms::ScanoutBuffer {
    int card = -1;
    gbm_bo *bo = nullptr;
    uint32_t fb = 0, format = 0;
    uint64_t modifier = 0;
    ~ScanoutBuffer()
    {
        if (!g_cardOpen) return;           // koniec sesji: karta zamknięta, urządzenia gbm już nie ma
        if (fb) drmModeRmFB(card, fb);
        if (bo) gbm_bo_destroy(bo);
    }
};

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
        const bool async = m_flipAsync.exchange(false);
        QEglFSKmsGbmScreen::pageFlipped(sequence, tv_sec, tv_usec);
        std::function<void(quint64)> flipped;
        quint64 serial = 0;
        {
            QMutexLocker lock(&m_scanoutLock);
            if (!m_flips.isEmpty()) { serial = m_flips.takeFirst(); flipped = m_events.flipped; }
        }
        if (flipped) flipped(serial);
        Kms::PageFlipHandler handler;
        {
            QMutexLocker lock(&g_flipLock);
            handler = g_flipHandler;
        }
        if (handler) handler(screen(), sequence, tv_sec, tv_usec, async);
    }

    // ---- bufor programu wprost na ekran (scanout.h) ----
    void setEvents(Kms::ScanoutEvents events) { QMutexLocker lock(&m_scanoutLock); m_events = std::move(events); }
    void setScanout(Kms::ScanoutMode mode, const Kms::ScanoutPtr &buffer, quint64 serial, const Kms::ScanoutPlace &place, bool async)
    {
        m_mode = mode;
        m_wantAsync = async;
        m_wantPlace = place;
        m_want = buffer;
        m_wantSerial = serial;
    }
    bool sceneWanted() const { return m_mode == Kms::ScanoutMode::Scene; }

    void waitForFlip() override
    {
        if (!m_waitDirect) {
            QEglFSKmsGbmScreen::waitForFlip();
            if (!m_direct && m_gbm_bo_current) m_shown.reset();        // na ekranie jest już scena
            return;
        }
        // czytnik zdarzeń DRM z Qt – ten sam, na który czeka zwykła klatka
        m_waitDirect = false;
        m_directMutex.lock();
        static_cast<QEglFSKmsGbmDevice *>(device())->eventReader()->startWaitFlip(static_cast<QEglFSKmsScreen *>(this), &m_directMutex, &m_directCond);
        m_directCond.wait(&m_directMutex);
        m_directMutex.unlock();
        if (m_next) {
            m_shown = std::move(m_next);
            m_next.reset();
            flipFinished();                    // bufor sceny zszedł z ekranu – wraca do gbm
        }
    }

    // zwykła klatka; po obrazie programu najpierw sama zamiana bufora, a gdy karta odmówi – ekran ustawiany od nowa
    void flip() override
    {
        if (m_direct) {
            const bool swap = canSwap();
            m_direct = false;
            if (swap && swapToScene()) return;
            output().mode_set = false;
        }
        queued(m_wantSerial);
        QEglFSKmsGbmScreen::flip();
        if (!m_gbm_bo_next) unqueued();
    }

    // zamiast zamiany buforów OpenGL, po waitForFlip()
    void flipDirect()
    {
        QKmsOutput &op(output());
        const int fd = cardFd(device());
        int error = 0;
        if (m_mode == Kms::ScanoutMode::Buffer && m_want) {
            const bool same = m_direct && op.mode_set && m_shown && m_shown->format == m_want->format && m_shown->modifier == m_want->modifier
                && m_shownPlace == m_wantPlace;
            if (!same && m_wantPlace.custom) {
                error = placePlane(fd);
                if (!error) m_direct = true;
            } else if (!same) {
                // Pierwszy bufor: najpierw sama zamiana. Pełne ustawienie czeka na odświeżenie (wątek główny stoi razem
                // z rysowaniem), ale przyjmuje też inny format – i to ono rozstrzyga, czy karta w ogóle pokaże ten bufor.
                if (canSwap()) {
                    queued(m_wantSerial);
                    const int ret = drmModePageFlip(fd, op.crtc_id, m_want->fb, DRM_MODE_PAGE_FLIP_EVENT, static_cast<QEglFSKmsScreen *>(this));
                    noteSwap(ret ? errno : 0);
                    if (ret == 0) {
                        m_direct = true;
                        m_shownPlace = m_wantPlace;
                        m_next = m_want;
                        m_waitDirect = true;
                        return;
                    }
                    unqueued();
                }
                if (drmModeSetCrtc(fd, op.crtc_id, m_want->fb, 0, 0, &op.connector_id, 1, &op.modes[op.mode]) == 0) {
                    if (!op.mode_set) setPowerState(PowerStateOn);
                    op.mode_set = true;
                    m_direct = true;
                } else error = errno ? errno : EINVAL;
            }
            if (!error) m_shownPlace = m_wantPlace;
            if (!error) {
                queued(m_wantSerial);
                if (same && m_wantAsync && m_want != m_shown && flipAsync(fd)) {
                    m_next = m_want;
                    m_waitDirect = true;
                    return;
                }
                if (drmModePageFlip(fd, op.crtc_id, m_want->fb, DRM_MODE_PAGE_FLIP_EVENT, static_cast<QEglFSKmsScreen *>(this)) == 0) {
                    m_next = m_want;
                    m_waitDirect = true;
                    return;
                }
                error = errno ? errno : EINVAL;
                unqueued();
                if (!same) { m_shown = m_want; flipFinished(); }       // samo ustawienie się udało: ten bufor już widać
            }
            std::function<void(int)> refused;
            {
                QMutexLocker lock(&m_scanoutLock);
                refused = m_events.refused;
            }
            if (refused) refused(error);
        }
        // jeszcze raz to, co na ekranie – klatka się liczy (zdarzenie page flip), obraz bez zmian
        if (drmModeCrtcPtr now = drmModeGetCrtc(fd, op.crtc_id)) {
            queued(0);
            if (now->buffer_id && drmModePageFlip(fd, op.crtc_id, now->buffer_id, DRM_MODE_PAGE_FLIP_EVENT, static_cast<QEglFSKmsScreen *>(this)) == 0)
                m_waitDirect = true;
            else unqueued();
            drmModeFreeCrtc(now);
        }
    }
    // Nowy bufor od razu, nawet w połowie odświeżania. Karta może odmówić (inny układ pamięci, sterownik bez tej
    // funkcji) – wtedy klatka idzie zwyczajnie, a próbujemy znowu po chwili.
    bool flipAsync(int fd)
    {
        if (!Kms::asyncFlips() || m_asyncPause > 0) { if (m_asyncPause > 0) --m_asyncPause; return false; }
        m_flipAsync = true;                      // przed zleceniem: zdarzenie może przyjść od razu, w innym wątku
        const bool ok = drmModePageFlip(fd, output().crtc_id, m_want->fb, DRM_MODE_PAGE_FLIP_EVENT | DRM_MODE_PAGE_FLIP_ASYNC,
                                        static_cast<QEglFSKmsScreen *>(this)) == 0;
        if (!ok) { m_flipAsync = false; m_asyncPause = 120; }
        if (int(ok) != m_asyncNow) {
            m_asyncNow = ok;
            qInfo("kafel: KMS: %s: %s", qPrintable(name()), ok ? "obraz gry bez czekania na odświeżenie" : "karta nie zmieniła obrazu od razu – klatki co odświeżenie");
        }
        return ok;
    }
    // Zamiana bufora (page flip) zostawia tryb i miejsce na ekranie: nie po zmianie konsoli ani po obrazie skalowanym przez kartę
    bool canSwap() { return output().mode_set && !(m_direct && m_shownPlace.custom); }
    // Powrót do sceny bez ustawiania trybu – jak QEglFSKmsGbmScreen::flip(), które po odmowie karty zgubiłoby klatkę.
    // false: nic nie wysłano, klatką zajmie się zwykłe flip().
    bool swapToScene()
    {
        static const bool atomic = qEnvironmentVariableIntValue("QT_QPA_EGLFS_KMS_ATOMIC");
        if (atomic || m_headless || m_cloneSource || !m_cloneDests.isEmpty() || !m_gbm_surface) return false;
        m_gbm_bo_next = gbm_surface_lock_front_buffer(m_gbm_surface);
        if (!m_gbm_bo_next) return false;
        FrameBuffer *fb = framebufferForBufferObject(m_gbm_bo_next);
        if (!fb) {
            gbm_surface_release_buffer(m_gbm_surface, m_gbm_bo_next);
            m_gbm_bo_next = nullptr;
            return true;                 // Qt też pomija taką klatkę
        }
        const int fd = cardFd(device());
        m_flipPending = true;
        const auto send = [&] { return drmModePageFlip(fd, output().crtc_id, fb->fb, DRM_MODE_PAGE_FLIP_EVENT, static_cast<QEglFSKmsScreen *>(this)) == 0 ? 0 : errno ? errno : EINVAL; };
        queued(m_wantSerial);            // przed zleceniem: zdarzenie może przyjść od razu, w innym wątku
        int error = send();
        noteSwap(error);
        if (error) {
            output().mode_set = false;
            ensureModeSet(fb->fb);
            error = send();
        }
        if (error) {
            qWarning("kafel: KMS: %s: klatka sceny odrzucona (%s)", qPrintable(name()), strerror(error));
            unqueued();
            m_flipPending = false;
            gbm_surface_release_buffer(m_gbm_surface, m_gbm_bo_next);
            m_gbm_bo_next = nullptr;
            output().mode_set = false;
        }
        return true;
    }
    // do dziennika tylko zmiana wyniku
    void noteSwap(int error)
    {
        if (error == m_swapNow) return;
        m_swapNow = error;
        if (error) qInfo("kafel: KMS: %s: przełączenie obrazu wymaga ustawienia trybu (%s)", qPrintable(name()), strerror(error));
        else qInfo("kafel: KMS: %s: przełączenie obrazu bez ustawiania trybu", qPrintable(name()));
    }
    // główna płaszczyzna ekranu
    struct Primary { uint32_t id = 0, formats = 0, matrix = 0, range = 0; uint64_t matrices[3] = {}, ranges[2] = {}; bool colors = false; };
    const Primary &primary()
    {
        if (m_primary.id) return m_primary;
        const int fd = cardFd(device());
        drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
        drmModePlaneResPtr planes = drmModeGetPlaneResources(fd);
        for (uint32_t i = 0; planes && i < planes->count_planes && !m_primary.id; ++i) {
            drmModePlanePtr plane = drmModeGetPlane(fd, planes->planes[i]);
            const bool ours = plane && (plane->possible_crtcs & (1u << output().crtc_index));
            if (plane) drmModeFreePlane(plane);
            drmModeObjectPropertiesPtr props = ours ? drmModeObjectGetProperties(fd, planes->planes[i], DRM_MODE_OBJECT_PLANE) : nullptr;
            Primary found;
            bool isPrimary = false;
            int known = 0;
            for (uint32_t p = 0; props && p < props->count_props; ++p) {
                drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[p]);
                if (!prop) continue;
                const QByteArray name(prop->name);
                if (name == "type") isPrimary = props->prop_values[p] == DRM_PLANE_TYPE_PRIMARY;
                else if (name == "IN_FORMATS") found.formats = uint32_t(props->prop_values[p]);
                else if (name == "COLOR_ENCODING" || name == "COLOR_RANGE") {
                    static const char *const matrices[] = { "ITU-R BT.601 YCbCr", "ITU-R BT.709 YCbCr", "ITU-R BT.2020 YCbCr" };
                    static const char *const ranges[] = { "YCbCr limited range", "YCbCr full range" };
                    const bool matrix = name == "COLOR_ENCODING";
                    (matrix ? found.matrix : found.range) = prop->prop_id;
                    for (int e = 0; e < prop->count_enums; ++e)
                        for (int k = 0; k < (matrix ? 3 : 2); ++k)
                            if (!strcmp(prop->enums[e].name, matrix ? matrices[k] : ranges[k])) { (matrix ? found.matrices : found.ranges)[k] = prop->enums[e].value; ++known; }
                }
                drmModeFreeProperty(prop);
            }
            if (props) drmModeFreeObjectProperties(props);
            if (!isPrimary) continue;
            found.id = planes->planes[i];
            found.colors = known == 5;
            m_primary = found;
        }
        if (planes) drmModeFreePlaneResources(planes);
        return m_primary;
    }
private:
    // bufor w wybranym miejscu ekranu, przeskalowany przez kartę; 0 albo błąd (karta nie umie – zostaje poprzedni obraz)
    int placePlane(int fd)
    {
        const Primary &p = primary();
        if (!p.id) return EOPNOTSUPP;
        if (!output().mode_set) return EAGAIN;               // po zmianie konsoli tryb ustawia najpierw zwykła klatka
        if (m_wantPlace.matrix >= 0) {
            // bez wyboru macierzy kolory byłyby zgadywane
            if (!p.colors) return EOPNOTSUPP;
            if (drmModeObjectSetProperty(fd, p.id, DRM_MODE_OBJECT_PLANE, p.matrix, p.matrices[m_wantPlace.matrix])
                || drmModeObjectSetProperty(fd, p.id, DRM_MODE_OBJECT_PLANE, p.range, p.ranges[m_wantPlace.fullRange ? 1 : 0])) return errno ? errno : EINVAL;
        }
        const QRect &t = m_wantPlace.target;
        const QRectF &s = m_wantPlace.source;
        const auto fixed = [](qreal v) { return uint32_t(qRound64(v * 65536)); };
        return drmModeSetPlane(fd, p.id, output().crtc_id, m_want->fb, 0, t.x(), t.y(), uint32_t(t.width()), uint32_t(t.height()),
                               fixed(s.x()), fixed(s.y()), fixed(s.width()), fixed(s.height())) == 0 ? 0 : errno ? errno : EINVAL;
    }
    Primary m_primary;
    Kms::ScanoutPlace m_wantPlace, m_shownPlace;
    bool m_wantAsync = false;
    int m_asyncNow = -1;                         // wynik ostatniej próby (-1: jeszcze żadnej) – do dziennika
    int m_swapNow = -1;                          // jw. dla przełączania program/scena bez ustawiania trybu
    int m_asyncPause = 0;                        // klatki do następnej próby po odmowie
    std::atomic<bool> m_flipAsync { false };     // rodzaj zamiany, na której koniec czekamy

    // numery klatek wysłanych na ekran, w kolejności zdarzeń page flip
    void queued(quint64 serial) { QMutexLocker lock(&m_scanoutLock); m_flips.append(serial); }
    void unqueued() { QMutexLocker lock(&m_scanoutLock); if (!m_flips.isEmpty()) m_flips.removeLast(); }

    QMutex m_scanoutLock;                // zdarzenia, numery klatek
    Kms::ScanoutEvents m_events;
    QList<quint64> m_flips;
    // wątek rysowania
    Kms::ScanoutMode m_mode = Kms::ScanoutMode::Scene;
    Kms::ScanoutPtr m_want, m_next, m_shown;
    quint64 m_wantSerial = 0;
    bool m_direct = false;               // na ekranie (albo w drodze) jest bufor programu
    bool m_waitDirect = false;
    QMutex m_directMutex;
    QWaitCondition m_directCond;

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
        g_cardOpen = true;
        return screen;
    }
    void close() override { g_cardOpen = false; QEglFSKmsGbmDevice::close(); }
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
    ScreenMirror::pointerShape(m_last);
    if (QPlatformCursor *c = g_device->globalCursor()) {
        QCursor shown = turnedCursor(m_last, g_device->cursorRotation);
        c->changeCursor(&shown, window);
    }
}
void KafelKmsCursor::setPos(const QPoint &pos)
{
    m_pos = pos;
    if (const Kms::PointerAt at = Kms::pointerAt(); at.screen) ScreenMirror::pointerMoved(at.screen, at.pixels - at.screen->handle()->geometry().topLeft());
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
        // zawsze, także po abandon(): wskaźnik do usuniętego okna na liście wywracał Kafla przy następnym podłączeniu ekranu
        QOpenGLCompositor::instance()->removeWindow(this);
        if (!hasNativeWindow() || m_surface == EGL_NO_SURFACE || !QPlatformWindow::screen() || screen()->primarySurface() != m_surface) return;
        static_cast<QEglFSKmsGbmScreen *>(screen())->waitForFlip();
        invalidateSurface();
    }
    // eglfs dopisuje podnoszone okno do listy, nawet gdy jest ukryte – okno odłączonego ekranu nie może na nią wrócić
    void raise() override { if (!gone()) QEglFSKmsGbmWindow::raise(); }
    void requestActivateWindow() override { if (!gone()) QEglFSKmsGbmWindow::requestActivateWindow(); }
    bool gone() const { return window()->property("kafelGone").toBool(); }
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
    static KafelKmsScreen *direct(QPlatformSurface *surface)
    {
        if (!surface || surface->surface()->surfaceClass() != QSurface::Window) return nullptr;
        auto *w = dynamic_cast<KafelKmsWindow *>(static_cast<QPlatformWindow *>(surface));
        if (!w || !w->hasNativeWindow() || !w->QPlatformWindow::screen()) return nullptr;
        auto *s = static_cast<KafelKmsScreen *>(w->QEglFSWindow::screen());
        return s->sceneWanted() ? nullptr : s;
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
        if (KafelKmsScreen *s = direct(surface)) {
            QOpenGLContext::currentContext()->functions()->glFlush();
            s->waitForFlip();
            s->flipDirect();
            return;
        }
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
    QEglFSWindow *createWindow(QWindow *window) const override
    {
#ifdef KAFEL_HAVE_DMABUF
        // okno ekranu może wystawić obraz programu na pełnym ekranie wprost z jego bufora
        if (auto *w = qobject_cast<QQuickWindow *>(window); w && !qEnvironmentVariableIsSet("KAFEL_NO_SCANOUT"))
            QTimer::singleShot(0, w, [w] {
                if (!w->findChild<DirectScanout *>(QString(), Qt::FindDirectChildrenOnly)) new DirectScanout(w);
            });
#endif
        return new KafelKmsWindow(window, this);
    }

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

static KafelKmsScreen *kmsScreen(const QScreen *screen) { return screen ? dynamic_cast<KafelKmsScreen *>(screen->handle()) : nullptr; }

bool canScanout(const QScreen *screen)
{
    auto *s = kmsScreen(screen);
    // bez czytnika zdarzeń (rysowanie w jednym wątku) Qt samo odbiera page flip w swoim oczekiwaniu
    return s && s->rotation() == 0 && static_cast<QEglFSKmsGbmDevice *>(s->device())->usesEventReader();
}

QSize panelSize(const QScreen *screen) { auto *s = kmsScreen(screen); return s ? s->rawGeometry().size() : QSize(); }
void setScanoutEvents(QScreen *screen, ScanoutEvents events) { if (auto *s = kmsScreen(screen)) s->setEvents(std::move(events)); }
void setScanout(QScreen *screen, ScanoutMode mode, const ScanoutPtr &buffer, quint64 serial, const ScanoutPlace &place, bool async)
{
    if (auto *s = kmsScreen(screen)) s->setScanout(mode, buffer, serial, place, async);
}

#ifdef KAFEL_HAVE_DMABUF
ScanoutPtr importScanout(QScreen *screen, const KafelDmabufAttributes &a)
{
    auto *s = kmsScreen(screen);
    if (!s || a.planes < 1) return nullptr;
    auto *gbm = static_cast<gbm_device *>(s->device()->nativeDisplay());
    auto out = std::make_shared<ScanoutBuffer>();
    out->card = cardFd(s->device());
    out->modifier = a.modifier;
    // nieprzezroczysta powierzchnia z kanałem alfa: karta ma go pominąć
    out->format = a.format == DRM_FORMAT_ARGB8888 ? DRM_FORMAT_XRGB8888 : a.format == DRM_FORMAT_ABGR8888 ? DRM_FORMAT_XBGR8888
                : a.format == DRM_FORMAT_ARGB2101010 ? DRM_FORMAT_XRGB2101010 : a.format == DRM_FORMAT_ABGR2101010 ? DRM_FORMAT_XBGR2101010 : a.format;
    const uint32_t w = uint32_t(a.size.width()), h = uint32_t(a.size.height());
    const bool plain = a.modifier == DRM_FORMAT_MOD_INVALID;
    if (plain) {
        if (a.planes != 1 || a.offset[0]) return nullptr;
        gbm_import_fd_data d { a.fd[0], w, h, a.stride[0], a.format };
        out->bo = gbm_bo_import(gbm, GBM_BO_IMPORT_FD, &d, GBM_BO_USE_SCANOUT);
    } else {
        gbm_import_fd_modifier_data d {};
        d.width = w; d.height = h; d.format = a.format; d.num_fds = uint32_t(a.planes); d.modifier = a.modifier;
        for (int i = 0; i < a.planes; ++i) { d.fds[i] = a.fd[i]; d.strides[i] = int(a.stride[i]); d.offsets[i] = int(a.offset[i]); }
        out->bo = gbm_bo_import(gbm, GBM_BO_IMPORT_FD_MODIFIER, &d, GBM_BO_USE_SCANOUT);
    }
    if (!out->bo) return nullptr;
    uint32_t handles[4] = {}, strides[4] = {}, offsets[4] = {};
    uint64_t modifiers[4] = {};
    for (int i = 0; i < a.planes; ++i) {
        const gbm_bo_handle handle = gbm_bo_get_handle_for_plane(out->bo, i);
        if (handle.s32 <= 0) return nullptr;
        handles[i] = handle.u32;
        strides[i] = a.stride[i];
        offsets[i] = a.offset[i];
        modifiers[i] = a.modifier;
    }
    const int ret = plain ? drmModeAddFB2(out->card, w, h, out->format, handles, strides, offsets, &out->fb, 0)
                          : drmModeAddFB2WithModifiers(out->card, w, h, out->format, handles, strides, offsets, modifiers, &out->fb, DRM_MODE_FB_MODIFIERS);
    if (ret) { out->fb = 0; return nullptr; }
    return out;
}
#endif

void composeScene(QQuickWindow *window)
{
#ifdef KAFEL_HAVE_DMABUF
    DirectScanout::compose(window);
#else
    Q_UNUSED(window);
#endif
}

ScanoutFormats scanoutFormats(QScreen *screen)
{
    ScanoutFormats out;
    auto *s = kmsScreen(screen);
    if (!s) return out;
    const int fd = cardFd(s->device());
    struct stat st {};
    if (fstat(fd, &st) == 0) out.device = st.st_rdev;
    const uint32_t blobId = s->primary().formats;
    drmModePropertyBlobPtr blob = blobId ? drmModeGetPropertyBlob(fd, blobId) : nullptr;
    if (!blob) return out;
    drmModeFormatModifierIterator it {};
    while (drmModeFormatModifierBlobIterNext(blob, &it)) out.formats.append({ it.fmt, it.mod });
    drmModeFreePropertyBlob(blob);
    return out;
}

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
        return std::tuple(!ActiveScreens::isUsed(s->screen()), i < 0 ? int(order.size()) : i, s->geometry().x());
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
            // Zaległe odsłonięcie narysowałoby okno na głównej powierzchni ekranu i zablokowało ją następcy (kms.cpp: setHidden).
            // Przy odłączeniu tak samo: Qt przeniesie okno na ekran główny, a zapalenie ekranu po śnie czeka w tej samej kolejce
            QWindowSystemInterface::flushWindowSystemEvents(QEventLoop::ExcludeUserInputEvents);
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
