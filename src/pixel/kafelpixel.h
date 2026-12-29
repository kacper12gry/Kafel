#pragma once

// Bufory jednopikselowe (wp_single_pixel_buffer_manager_v1): program prosi o wl_buffer 1×1 w jednym kolorze
// i rozciąga go przez wp_viewporter – tło, czarne pasy w odtwarzaczach (mpv), puste powierzchnie – bez pamięci
// na cały obraz. Integracja buforów Qt (jak kafel-dmabuf): Qt pyta ją o każdy bufor spoza wl_shm. Kolor trafia
// na ekran jako tekstura GL 1×1 (zrzuty i podglądy – QImage 1×1). Qt rysuje bufory spoza wl_shm tylko przez
// OpenGL, więc przy rysowaniu programowym (tryb zapasowy) protokołu nie ogłaszamy – programy użyją wl_shm.

#include <QtWaylandCompositor/private/qwlclientbuffer_p.h>
#include <QtWaylandCompositor/private/qwlclientbufferintegration_p.h>
#include <QtWaylandCompositor/private/qwlclientbufferintegrationplugin_p.h>

#include <QList>

#include "../gltextures.h"

struct wl_global;
struct wl_resource;

// Kolor bufora jednopikselowego (R, G, B, A z premnożoną alfą); false: to nie taki bufor
bool kafelPixelColor(wl_resource *buffer, uchar rgba[4]);

class QOpenGLTexture;
class KafelPixelIntegration;

class KafelPixelBuffer : public QtWayland::ClientBuffer
{
public:
    // kolor z premnożoną alfą, 8 bitów na kanał (R, G, B, A)
    KafelPixelBuffer(KafelPixelIntegration *integration, wl_resource *resource, const uchar rgba[4]);
    ~KafelPixelBuffer() override;

    QWaylandBufferRef::BufferFormatEgl bufferFormatEgl() const override { return QWaylandBufferRef::BufferFormatEgl_RGBA; }
    QSize size() const override { return QSize(1, 1); }
    QWaylandSurface::Origin origin() const override { return QWaylandSurface::OriginTopLeft; }
    QImage image() const override;
    QOpenGLTexture *toOpenGlTexture(int plane = 0) override;

private:
    KafelPixelIntegration *m_integration;
    uchar m_rgba[4];
    QOpenGLTexture *m_texture = nullptr;
    std::shared_ptr<KafelGlOwner> m_owner;      // kontekst, w którym powstała tekstura
    QList<QPair<QOpenGLTexture *, std::shared_ptr<KafelGlOwner>>> m_stale;      // z nieistniejących kontekstów (do końca bufora)
};

class KafelPixelIntegration : public QtWayland::ClientBufferIntegration
{
public:
    void initializeHardware(wl_display *display) override;
    QtWayland::ClientBuffer *createBufferFor(wl_resource *buffer) override;

    // tekstury buforów zniszczonych poza wątkiem renderowania – usuwane przy aktywnym kontekście GL
    void orphanTexture(QOpenGLTexture *texture, const std::shared_ptr<KafelGlOwner> &owner) { m_orphans.add(texture, owner); }
    void deleteOrphanedTextures() { m_orphans.collect(); }

private:
    wl_global *m_global = nullptr;
    KafelGlOrphans m_orphans;
};

class KafelPixelPlugin : public QtWayland::ClientBufferIntegrationPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QtWaylandClientBufferIntegrationFactoryInterface_iid FILE "kafel-pixel.json")
public:
    QtWayland::ClientBufferIntegration *create(const QString &key, const QStringList &paramList) override;
};
