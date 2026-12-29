#pragma once

// Integracja buforów klientów przez linux-dmabuf (zwp_linux_dmabuf_v1 v4 z feedbackiem).
//
// Qt na niektórych dystrybucjach (np. Fedora) nie ma wtyczki linux-dmabuf dla kompozytora, a nowe Mesy
// (>= 26) nie mają już EGL_WL_bind_wayland_display (wl_drm). Bez tego aplikacje OpenGL/Vulkan w Kaflu
// rysują programowo. Ta wtyczka udostępnia klientom protokół linux-dmabuf w wersji 4 (z tablicą formatów
// i głównym urządzeniem – tego wymaga Mesa) i importuje bufory jako tekstury GL bez kopiowania.
//
// Wideo YUV (NV12, P010, YUV420, YUV444…) też zostaje na GPU: płaszczyzny są importowane osobno, a RGB liczy
// własny shader (kafelyuv.cpp). Przestrzeń barw (BT.601/709/2020) i zakres program podaje przez własną
// implementację wp_color_representation_v1; bez niej Kafel zgaduje jak odtwarzacze (HD → BT.709).

#include <QtWaylandCompositor/private/qwlclientbuffer_p.h>
#include <QtWaylandCompositor/private/qwlclientbufferintegration_p.h>
#include <QtWaylandCompositor/private/qwlclientbufferintegrationplugin_p.h>

#include <QByteArray>
#include <QList>
#include <QHash>
#include <QMutex>
#include <QOpenGLContext>
#include <QPointer>
#include <QHash>
#include <QSize>

#include <atomic>
#include <memory>

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include "../gltextures.h"
#include "kafelyuv.h"
#include "qwayland-server-linux-dmabuf-v1.h"
#include "qwayland-server-color-representation-v1.h"

#include <wayland-server-core.h>

class QOpenGLTexture;
class KafelDmabufIntegration;
class KafelColorRepresentation;

// Reprezentacja barw bufora YUV, ustawiana przy wl_surface.commit powierzchni, do której bufor trafił.
// Spakowane: współczynniki | zakres << 8 | położenie chrominancji << 16 (wartości z protokołu, 0 = brak).
// Położenie chrominancji jest przyjmowane, ale shader go jeszcze nie uwzględnia (przesunięcie o pół piksela
// chrominancji – niewidoczne przy oglądaniu wideo).
struct KafelColorTag {
    std::atomic<uint32_t> key { 0 };
};

// Bufor zaimportowany do wyświetlania wprost (Kms::ScanoutBuffer); żyje tak długo jak wl_buffer
struct KafelScanoutSlot { std::shared_ptr<void> buffer; };

// Atrybuty bufora dmabuf (do 4 płaszczyzn: obraz + ewentualne metadane kompresji).
struct KafelDmabufAttributes {
    QSize size;
    uint32_t format = 0;
    uint32_t flags = 0;
    uint64_t modifier = 0;
    int planes = 0;
    int fd[4] = { -1, -1, -1, -1 };
    uint32_t offset[4] = {};
    uint32_t stride[4] = {};
    std::shared_ptr<KafelColorTag> color;   // wspólny z wl_buffer – zmienia się przy commit
    std::shared_ptr<KafelScanoutSlot> scanout;
};

bool kafelIsYuvFormat(uint32_t format);
const KafelDmabufAttributes *kafelDmabufAttributes(wl_resource *buffer);      // nullptr: bufor nie z linux-dmabuf
// Wątek rysowania: true na czas synchronizacji klatki bez rysowania sceny; przed zwykłą klatką – zaległe przeliczenia
void kafelDmabufSkipConversion(bool skip);
void kafelDmabufConvertSkipped();
// Powierzchnia na pełnym ekranie: w feedbacku najpierw formaty, które karta wyświetli wprost (tranche „scanout”)
void kafelDmabufPreferScanout(QWaylandSurface *surface, dev_t device, const QList<QPair<uint32_t, uint64_t>> &formats);

class KafelDmabufBuffer : public QtWayland::ClientBuffer
{
public:
    KafelDmabufBuffer(KafelDmabufIntegration *integration, wl_resource *resource, const KafelDmabufAttributes &attrs);
    ~KafelDmabufBuffer() override;

    QWaylandBufferRef::BufferFormatEgl bufferFormatEgl() const override;
    QSize size() const override { return m_attrs.size; }
    QWaylandSurface::Origin origin() const override;
    QOpenGLTexture *toOpenGlTexture(int plane = 0) override;

private:
    QOpenGLTexture *yuvTexture(const KafelYuvLayout &layout);
    void dropDeadContext();

    KafelDmabufIntegration *m_integration;
    KafelDmabufAttributes m_attrs;   // deskryptory zduplikowane – bufor może przeżyć wl_buffer
    EGLImageKHR m_image = EGL_NO_IMAGE_KHR;
    QOpenGLTexture *m_texture = nullptr;    // to, co rysuje Qt (dla YUV: wynik konwersji)
    // YUV: płaszczyzny jako osobne obrazy/tekstury i bufor ramki konwersji
    EGLImageKHR m_planeImages[3] = { EGL_NO_IMAGE_KHR, EGL_NO_IMAGE_KHR, EGL_NO_IMAGE_KHR };
    QOpenGLTexture *m_planeTex[3] = {};
    std::shared_ptr<KafelGlOwner> m_owner;  // kontekst, w którym powstały tekstury
    // tekstury z kontekstu, którego już nie ma: inny ekran może je jeszcze rysować – żyją do końca bufora
    QList<QPair<QOpenGLTexture *, std::shared_ptr<KafelGlOwner>>> m_stale;
    // bufor ramki konwersji: FBO nie są wspólne między kontekstami GL – każdy ekran ma swój kontekst, więc FBO
    // tworzymy w kontekście, w którym okno jest rysowane, i odtwarzamy po przejściu okna na inny ekran
    unsigned int m_fbo = 0;
    QPointer<QOpenGLContext> m_fboCtx;
};

class KafelDmabufIntegration : public QtWayland::ClientBufferIntegration,
                               public QtWaylandServer::zwp_linux_dmabuf_v1
{
public:
    KafelDmabufIntegration();
    ~KafelDmabufIntegration() override;

    void initializeHardware(wl_display *display) override;
    QtWayland::ClientBuffer *createBufferFor(wl_resource *buffer) override;

    bool supports(uint32_t format, uint64_t modifier) const;
    EGLImageKHR createImage(const KafelDmabufAttributes &attrs) const;
    EGLImageKHR createPlaneImage(const KafelDmabufAttributes &attrs, int plane, uint32_t fourcc, QSize size) const;
    // Konwerter YUV bieżącego kontekstu GL (VAO nie są wspólne, a każdy ekran rysuje w swoim wątku)
    KafelYuvConverter &yuvConverter();
    void destroyImage(EGLImageKHR image) const;
    void bindTexture(unsigned int target, EGLImageKHR image) const;
    // Tekstury buforów zniszczonych poza wątkiem renderującym – usuwane, gdy kontekst GL jest aktywny.
    void orphanTexture(QOpenGLTexture *texture, const std::shared_ptr<KafelGlOwner> &owner) { m_orphans.add(texture, owner); }
    // Klatka, w której sceny nikt nie rysuje (kms/directscanout.h): przeliczenie YUV czeka na następną zwykłą
    void skipped(KafelDmabufBuffer *buffer, QOpenGLContext *ctx);
    void forget(KafelDmabufBuffer *buffer);
    void convertSkipped();
    void orphanFramebuffer(unsigned int fbo, QOpenGLContext *ctx);
    void deleteOrphanedTextures();
    void preferScanout(QWaylandSurface *surface, dev_t device, const QList<QPair<uint32_t, uint64_t>> &formats);
    void feedbackGone(QObject *feedback) { m_surfaceFeedback.removeAll(feedback); }

    int formatTableFd() const { return m_tableFd; }
    uint32_t formatTableSize() const { return m_tableSize; }
    const QByteArray &mainDevice() const { return m_mainDevice; }
    const QByteArray &trancheIndices() const { return m_indices; }

protected:
    void zwp_linux_dmabuf_v1_bind_resource(Resource *resource) override;
    void zwp_linux_dmabuf_v1_destroy(Resource *resource) override;
    void zwp_linux_dmabuf_v1_create_params(Resource *resource, uint32_t params_id) override;
    void zwp_linux_dmabuf_v1_get_default_feedback(Resource *resource, uint32_t id) override;
    void zwp_linux_dmabuf_v1_get_surface_feedback(Resource *resource, uint32_t id, wl_resource *surface) override;

private:
    bool initEgl(wl_display *serverDisplay);
    EGLImageKHR importImage(const KafelDmabufAttributes &attrs, int first, int count, uint32_t fourcc, QSize size) const;
    void sendFeedback(wl_client *client, uint32_t id, int version, QWaylandSurface *surface = nullptr);
    void sendTranches(QObject *feedback);

    EGLDisplay m_egl = EGL_NO_DISPLAY;
    struct Format { uint32_t format; uint64_t modifier; };
    QList<Format> m_formats;
    int m_tableFd = -1;
    uint32_t m_tableSize = 0;
    QByteArray m_mainDevice;   // dev_t głównego urządzenia (render node)
    QByteArray m_indices;      // uint16 indeksy wszystkich wpisów tablicy
    QList<QObject *> m_surfaceFeedback;      // feedback powierzchni (get_surface_feedback)

    PFNEGLCREATEIMAGEKHRPROC m_createImage = nullptr;
    PFNEGLDESTROYIMAGEKHRPROC m_destroyImage = nullptr;
    void (*m_imageTargetTexture)(unsigned int target, void *image) = nullptr;

    QMutex m_skippedMutex;
    QHash<KafelDmabufBuffer *, QOpenGLContext *> m_skipped;
    QMutex m_orphansMutex;                   // m_orphanFbos
    KafelGlOrphans m_orphans;
    QList<QPair<QPointer<QOpenGLContext>, unsigned int>> m_orphanFbos;   // FBO usuwamy w kontekście, który je utworzył
    QMutex m_yuvMutex;
    QHash<QOpenGLContext *, KafelYuvConverter *> m_yuv;   // po jednym na kontekst (wątek renderowania ekranu)
    QList<QMetaObject::Connection> m_yuvWatch;

    std::unique_ptr<KafelColorRepresentation> m_colorRep;
};

// wp_color_representation_manager_v1: stan per wl_surface, podwójnie buforowany jak w protokole.
// Moment wl_surface.attach/commit widać przez rejestrator protokołu libwayland (przed obsługą przez Qt),
// więc bufor dostaje reprezentację barw, zanim Qt Quick go narysuje – bez prywatnego API powierzchni Qt.
class KafelColorRepresentation : public QtWaylandServer::wp_color_representation_manager_v1
{
public:
    explicit KafelColorRepresentation(wl_display *display);
    ~KafelColorRepresentation() override;

    struct SurfaceState;

protected:
    void wp_color_representation_manager_v1_bind_resource(Resource *resource) override;
    void wp_color_representation_manager_v1_destroy(Resource *resource) override;
    void wp_color_representation_manager_v1_get_surface(Resource *resource, uint32_t id, wl_resource *surface) override;

private:
    static void logger(void *data, wl_protocol_logger_type direction, const wl_protocol_logger_message *message);
    static void surfaceDestroyed(wl_listener *listener, void *data);
    void surfaceRequest(SurfaceState *state, int opcode, const wl_protocol_logger_message *message);

    wl_protocol_logger *m_logger = nullptr;
    struct DisplayListener { wl_listener listener; KafelColorRepresentation *self; } m_displayDestroyed {};
    QHash<wl_resource *, SurfaceState *> m_surfaces;   // wl_surface → stan
};

class KafelDmabufPlugin : public QtWayland::ClientBufferIntegrationPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QtWaylandClientBufferIntegrationFactoryInterface_iid FILE "kafel-dmabuf.json")
public:
    QtWayland::ClientBufferIntegration *create(const QString &key, const QStringList &paramList) override;
};
