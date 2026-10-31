#pragma once

// Integracja buforów klientów przez linux-dmabuf (zwp_linux_dmabuf_v1 v4 z feedbackiem).
//
// Qt na niektórych dystrybucjach (np. Fedora) nie ma wtyczki linux-dmabuf dla kompozytora, a nowe Mesy
// (>= 26) nie mają już EGL_WL_bind_wayland_display (wl_drm). Bez tego aplikacje OpenGL/Vulkan w Kaflu
// rysują programowo. Ta wtyczka udostępnia klientom protokół linux-dmabuf w wersji 4 (z tablicą formatów
// i głównym urządzeniem – tego wymaga Mesa) i importuje bufory jako tekstury GL bez kopiowania.

#include <QtWaylandCompositor/private/qwlclientbuffer_p.h>
#include <QtWaylandCompositor/private/qwlclientbufferintegration_p.h>
#include <QtWaylandCompositor/private/qwlclientbufferintegrationplugin_p.h>

#include <QByteArray>
#include <QList>
#include <QMutex>
#include <QSize>

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include "qwayland-server-linux-dmabuf-v1.h"

class QOpenGLTexture;
class KafelDmabufIntegration;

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
};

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
    KafelDmabufIntegration *m_integration;
    KafelDmabufAttributes m_attrs;   // deskryptory zduplikowane – bufor może przeżyć wl_buffer
    EGLImageKHR m_image = EGL_NO_IMAGE_KHR;
    QOpenGLTexture *m_texture = nullptr;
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
    void destroyImage(EGLImageKHR image) const;
    void bindTexture(EGLImageKHR image) const;
    // Tekstury buforów zniszczonych poza wątkiem renderującym – usuwane, gdy kontekst GL jest aktywny.
    void orphanTexture(QOpenGLTexture *texture);
    void deleteOrphanedTextures();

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
    void sendFeedback(wl_client *client, uint32_t id, int version);

    EGLDisplay m_egl = EGL_NO_DISPLAY;
    struct Format { uint32_t format; uint64_t modifier; };
    QList<Format> m_formats;
    int m_tableFd = -1;
    uint32_t m_tableSize = 0;
    QByteArray m_mainDevice;   // dev_t głównego urządzenia (render node)
    QByteArray m_indices;      // uint16 indeksy wszystkich wpisów tablicy

    PFNEGLCREATEIMAGEKHRPROC m_createImage = nullptr;
    PFNEGLDESTROYIMAGEKHRPROC m_destroyImage = nullptr;
    void (*m_imageTargetTexture)(unsigned int target, void *image) = nullptr;

    QMutex m_orphansMutex;
    QList<QOpenGLTexture *> m_orphans;
};

class KafelDmabufPlugin : public QtWayland::ClientBufferIntegrationPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QtWaylandClientBufferIntegrationFactoryInterface_iid FILE "kafel-dmabuf.json")
public:
    QtWayland::ClientBufferIntegration *create(const QString &key, const QStringList &paramList) override;
};
