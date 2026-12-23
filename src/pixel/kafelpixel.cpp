#include "kafelpixel.h"

#include <QImage>
#include <QOpenGLContext>
#include <QOpenGLTexture>
#include <QQuickWindow>
#include <QSGRendererInterface>

#include <wayland-server-core.h>
#include <wayland-server-protocol.h>
#include "single-pixel-buffer-v1-server-protocol.h"

namespace {
struct PixelData { uchar rgba[4]; };

void bufferDestroy(wl_client *, wl_resource *resource) { wl_resource_destroy(resource); }
const struct wl_buffer_interface kPixelBufferImpl = { bufferDestroy };

void pixelDataFree(wl_resource *resource) { delete static_cast<PixelData *>(wl_resource_get_user_data(resource)); }

// kanał 32-bitowy z protokołu (0…0xffffffff) → 8 bitów z zaokrągleniem
uchar to8(uint32_t v) { return uchar((uint64_t(v) * 255 + 0x7fffffffu) / 0xffffffffu); }

void managerDestroy(wl_client *, wl_resource *resource) { wl_resource_destroy(resource); }

void managerCreateBuffer(wl_client *client, wl_resource *, uint32_t id, uint32_t red, uint32_t green, uint32_t blue,
                         uint32_t alpha)
{
    wl_resource *buffer = wl_resource_create(client, &wl_buffer_interface, 1, id);
    if (!buffer) {
        wl_client_post_no_memory(client);
        return;
    }
    auto *data = new PixelData { { to8(red), to8(green), to8(blue), to8(alpha) } };
    wl_resource_set_implementation(buffer, &kPixelBufferImpl, data, pixelDataFree);
}

const struct wp_single_pixel_buffer_manager_v1_interface kManagerImpl = { managerDestroy, managerCreateBuffer };

void managerBind(wl_client *client, void *, uint32_t version, uint32_t id)
{
    wl_resource *res = wl_resource_create(client, &wp_single_pixel_buffer_manager_v1_interface, int(version), id);
    if (!res) {
        wl_client_post_no_memory(client);
        return;
    }
    wl_resource_set_implementation(res, &kManagerImpl, nullptr, nullptr);
}
}

// ================= bufor =================

KafelPixelBuffer::KafelPixelBuffer(KafelPixelIntegration *integration, wl_resource *resource, const uchar rgba[4])
    : ClientBuffer(resource), m_integration(integration)
{
    for (int i = 0; i < 4; ++i) m_rgba[i] = rgba[i];
}

KafelPixelBuffer::~KafelPixelBuffer()
{
    if (m_texture) m_integration->orphanTexture(m_texture);
}

QImage KafelPixelBuffer::image() const
{
    QImage img(1, 1, QImage::Format_RGBA8888_Premultiplied);
    uchar *p = img.bits();
    for (int i = 0; i < 4; ++i) p[i] = m_rgba[i];
    return img;
}

QOpenGLTexture *KafelPixelBuffer::toOpenGlTexture(int plane)
{
    if (plane != 0) return nullptr;
    m_integration->deleteOrphanedTextures();
    if (!m_texture) {
        // dane wprost (bez konwersji QImage – ta zdjęłaby premnożenie alfy, a Qt rysuje bufory jako premnożone)
        m_texture = new QOpenGLTexture(QOpenGLTexture::Target2D);
        m_texture->setFormat(QOpenGLTexture::RGBA8_UNorm);
        m_texture->setSize(1, 1);
        m_texture->setMipLevels(1);
        m_texture->allocateStorage(QOpenGLTexture::RGBA, QOpenGLTexture::UInt8);
        m_texture->setData(QOpenGLTexture::RGBA, QOpenGLTexture::UInt8, m_rgba);
        m_texture->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
        m_texture->setWrapMode(QOpenGLTexture::ClampToEdge);
    }
    return m_texture;
}

// ================= integracja =================

void KafelPixelIntegration::initializeHardware(wl_display *display)
{
    // Qt Quick programowy (tryb zapasowy KMS, headless): QT_QUICK_BACKEND=software ustawia backend sceny, a
    // graphicsApi() zgłasza wtedy jeszcze domyślny OpenGL – sprawdzamy oba
    const QString backend = QQuickWindow::sceneGraphBackend().isEmpty() ? qEnvironmentVariable("QT_QUICK_BACKEND")
                                                                        : QQuickWindow::sceneGraphBackend();
    if (QQuickWindow::graphicsApi() != QSGRendererInterface::OpenGL || backend == QLatin1String("software")) {
        qInfo("kafel-pixel: rysowanie bez OpenGL – bufory jednopikselowe wyłączone (programy użyją wl_shm)");
        return;
    }
    m_global = wl_global_create(display, &wp_single_pixel_buffer_manager_v1_interface, 1, this, &managerBind);
}

bool kafelPixelColor(wl_resource *buffer, uchar rgba[4])
{
    if (!buffer || !wl_resource_instance_of(buffer, &wl_buffer_interface, &kPixelBufferImpl)) return false;
    const auto *data = static_cast<PixelData *>(wl_resource_get_user_data(buffer));
    for (int i = 0; i < 4; ++i) rgba[i] = data->rgba[i];
    return true;
}

QtWayland::ClientBuffer *KafelPixelIntegration::createBufferFor(wl_resource *buffer)
{
    if (!wl_resource_instance_of(buffer, &wl_buffer_interface, &kPixelBufferImpl))
        return nullptr;
    return new KafelPixelBuffer(this, buffer, static_cast<PixelData *>(wl_resource_get_user_data(buffer))->rgba);
}

void KafelPixelIntegration::orphanTexture(QOpenGLTexture *texture)
{
    QMutexLocker lock(&m_orphansMutex);
    m_orphans.append(texture);
}

void KafelPixelIntegration::deleteOrphanedTextures()
{
    QMutexLocker lock(&m_orphansMutex);
    if (!QOpenGLContext::currentContext()) return;
    qDeleteAll(m_orphans);
    m_orphans.clear();
}

QtWayland::ClientBufferIntegration *KafelPixelPlugin::create(const QString &key, const QStringList &)
{
    return key == QLatin1String("kafel-pixel") ? new KafelPixelIntegration : nullptr;
}
