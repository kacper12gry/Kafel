#include "kafeldmabuf.h"

#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOpenGLTexture>

#include <drm_fourcc.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <qpa/qplatformnativeinterface.h>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

#ifndef EGL_DRM_RENDER_NODE_FILE_EXT
#define EGL_DRM_RENDER_NODE_FILE_EXT 0x3377
#endif

namespace {

// Formaty RGB importowane jako zwykła tekstura GL_TEXTURE_2D (modyfikatory mogą dodawać płaszczyzny metadanych).
const uint32_t kFormats[] = {
    DRM_FORMAT_ARGB8888, DRM_FORMAT_XRGB8888, DRM_FORMAT_ABGR8888, DRM_FORMAT_XBGR8888,
    DRM_FORMAT_ARGB2101010, DRM_FORMAT_XRGB2101010, DRM_FORMAT_ABGR2101010, DRM_FORMAT_XBGR2101010,
    DRM_FORMAT_RGB565,
};

// --- wl_buffer utworzony z parametrów dmabuf ---
void bufferDestroyRequest(wl_client *, wl_resource *resource) { wl_resource_destroy(resource); }
const struct wl_buffer_interface kBufferImpl = { bufferDestroyRequest };

void closeFds(KafelDmabufAttributes &a)
{
    for (int &fd : a.fd) {
        if (fd >= 0)
            ::close(fd);
        fd = -1;
    }
}

void bufferResourceDestroyed(wl_resource *resource)
{
    auto *attrs = static_cast<KafelDmabufAttributes *>(wl_resource_get_user_data(resource));
    closeFds(*attrs);
    delete attrs;
}

// --- zwp_linux_buffer_params_v1 ---
class Params : public QtWaylandServer::zwp_linux_buffer_params_v1
{
public:
    Params(KafelDmabufIntegration *integration, wl_client *client, uint32_t id, int version)
        : zwp_linux_buffer_params_v1(client, id, version), m_integration(integration) {}
    ~Params() override { closeFds(m_attrs); }

protected:
    void zwp_linux_buffer_params_v1_destroy_resource(Resource *) override { delete this; }
    void zwp_linux_buffer_params_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }

    void zwp_linux_buffer_params_v1_add(Resource *resource, int32_t fd, uint32_t planeIdx, uint32_t offset,
                                        uint32_t stride, uint32_t modifierHi, uint32_t modifierLo) override
    {
        if (m_used) {
            ::close(fd);
            wl_resource_post_error(resource->handle, 0 /* already_used */, "params już użyte");
            return;
        }
        if (planeIdx >= 4) {
            ::close(fd);
            wl_resource_post_error(resource->handle, 1 /* plane_idx */, "zły indeks płaszczyzny %u", planeIdx);
            return;
        }
        if (m_attrs.fd[planeIdx] >= 0) {
            ::close(fd);
            wl_resource_post_error(resource->handle, 2 /* plane_set */, "płaszczyzna %u już ustawiona", planeIdx);
            return;
        }
        m_attrs.fd[planeIdx] = fd;
        m_attrs.offset[planeIdx] = offset;
        m_attrs.stride[planeIdx] = stride;
        m_attrs.modifier = (uint64_t(modifierHi) << 32) | modifierLo;
        m_attrs.planes = qMax(m_attrs.planes, int(planeIdx) + 1);
    }

    void zwp_linux_buffer_params_v1_create(Resource *resource, int32_t width, int32_t height, uint32_t format,
                                           uint32_t flags) override
    {
        createBuffer(resource, 0, width, height, format, flags);
    }
    void zwp_linux_buffer_params_v1_create_immed(Resource *resource, uint32_t bufferId, int32_t width, int32_t height,
                                                 uint32_t format, uint32_t flags) override
    {
        createBuffer(resource, bufferId, width, height, format, flags);
    }

private:
    void createBuffer(Resource *resource, uint32_t bufferId, int32_t width, int32_t height, uint32_t format, uint32_t flags)
    {
        if (m_used) {
            wl_resource_post_error(resource->handle, 0 /* already_used */, "params już użyte");
            return;
        }
        m_used = true;
        // płaszczyzny muszą być ciągłe (0..n-1); dodatkowe płaszczyzny to np. metadane kompresji (DCC na AMD)
        bool complete = m_attrs.planes >= 1;
        for (int i = 0; i < m_attrs.planes; ++i)
            complete = complete && m_attrs.fd[i] >= 0;
        const bool supported = m_integration->supports(format, m_attrs.modifier);
        if (!complete || width <= 0 || height <= 0 || !supported) {
            qWarning("kafel-dmabuf: odrzucono bufor %dx%d format 0x%x modyfikator 0x%llx płaszczyzn %d (%s)",
                     width, height, format, (unsigned long long)m_attrs.modifier, m_attrs.planes,
                     !complete ? "niekompletny" : !supported ? "nieobsługiwany format" : "zły rozmiar");
            if (bufferId == 0)
                send_failed(resource->handle);
            else
                wl_resource_post_error(resource->handle, 7 /* invalid_wl_buffer */, "nieobsługiwany bufor dmabuf");
            return;
        }
        auto *attrs = new KafelDmabufAttributes(m_attrs);
        attrs->size = QSize(width, height);
        attrs->format = format;
        attrs->flags = flags;
        for (int &fd : m_attrs.fd)
            fd = -1;   // deskryptory przechodzą do bufora

        wl_client *client = wl_resource_get_client(resource->handle);
        wl_resource *buffer = wl_resource_create(client, &wl_buffer_interface, 1, bufferId);
        if (!buffer) {
            closeFds(*attrs);
            delete attrs;
            wl_client_post_no_memory(client);
            return;
        }
        wl_resource_set_implementation(buffer, &kBufferImpl, attrs, bufferResourceDestroyed);
        if (bufferId == 0)
            send_created(resource->handle, buffer);
    }

    KafelDmabufIntegration *m_integration;
    KafelDmabufAttributes m_attrs;
    bool m_used = false;
};

// --- zwp_linux_dmabuf_feedback_v1 ---
class Feedback : public QtWaylandServer::zwp_linux_dmabuf_feedback_v1
{
public:
    Feedback(wl_client *client, uint32_t id, int version) : zwp_linux_dmabuf_feedback_v1(client, id, version) {}
protected:
    void zwp_linux_dmabuf_feedback_v1_destroy_resource(Resource *) override { delete this; }
    void zwp_linux_dmabuf_feedback_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
};

} // namespace

// ================= bufor =================

KafelDmabufBuffer::KafelDmabufBuffer(KafelDmabufIntegration *integration, wl_resource *resource,
                                     const KafelDmabufAttributes &attrs)
    : ClientBuffer(resource), m_integration(integration), m_attrs(attrs)
{
    for (int i = 0; i < 4; ++i)
        m_attrs.fd[i] = attrs.fd[i] >= 0 ? ::fcntl(attrs.fd[i], F_DUPFD_CLOEXEC, 0) : -1;
}

KafelDmabufBuffer::~KafelDmabufBuffer()
{
    if (m_texture)
        m_integration->orphanTexture(m_texture);
    if (m_image != EGL_NO_IMAGE_KHR)
        m_integration->destroyImage(m_image);
    closeFds(m_attrs);
}

QWaylandBufferRef::BufferFormatEgl KafelDmabufBuffer::bufferFormatEgl() const
{
    return QWaylandBufferRef::BufferFormatEgl_RGBA;
}

QWaylandSurface::Origin KafelDmabufBuffer::origin() const
{
    return (m_attrs.flags & 1 /* y_invert */) ? QWaylandSurface::OriginBottomLeft : QWaylandSurface::OriginTopLeft;
}

QOpenGLTexture *KafelDmabufBuffer::toOpenGlTexture(int plane)
{
    if (plane != 0)
        return nullptr;
    m_integration->deleteOrphanedTextures();
    if (!m_texture) {
        m_image = m_integration->createImage(m_attrs);
        if (m_image == EGL_NO_IMAGE_KHR)
            return nullptr;
        m_texture = new QOpenGLTexture(QOpenGLTexture::Target2D);
        m_texture->create();
        m_texture->bind();
        m_integration->bindTexture(m_image);
        m_texture->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
        m_texture->setWrapMode(QOpenGLTexture::ClampToEdge);
        m_texture->release();
    }
    return m_texture;
}

// ================= integracja =================

KafelDmabufIntegration::KafelDmabufIntegration() = default;

KafelDmabufIntegration::~KafelDmabufIntegration()
{
    if (m_tableFd >= 0)
        ::close(m_tableFd);
}

bool KafelDmabufIntegration::initEgl(wl_display *serverDisplay)
{
    Q_UNUSED(serverDisplay);
    // Kafel jako klient (np. w cage): ten sam wyświetlacz EGL, którego używa Qt Quick.
    // Tryb KMS (eglfs): wyświetlacz EGL na GBM karty, którym rysuje Qt Quick.
    auto *wl = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (QGuiApplication::platformName() == QLatin1String("eglfs")) {
        m_egl = static_cast<EGLDisplay>(QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("egldisplay"));
    } else if (wl && wl->display()) {
        m_egl = eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, wl->display(), nullptr);
    } else {
        qInfo("kafel-dmabuf: platforma %s nieobsługiwana – wyłączone", qPrintable(QGuiApplication::platformName()));
        return false;
    }
    if (m_egl == EGL_NO_DISPLAY || !eglInitialize(m_egl, nullptr, nullptr)) {
        qWarning("kafel-dmabuf: brak wyświetlacza EGL");
        return false;
    }
    const QByteArray exts = eglQueryString(m_egl, EGL_EXTENSIONS);
    if (!exts.contains("EGL_EXT_image_dma_buf_import_modifiers") || !exts.contains("EGL_EXT_image_dma_buf_import")) {
        qWarning("kafel-dmabuf: brak EGL_EXT_image_dma_buf_import(_modifiers)");
        return false;
    }
    m_createImage = reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(eglGetProcAddress("eglCreateImageKHR"));
    m_destroyImage = reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(eglGetProcAddress("eglDestroyImageKHR"));
    m_imageTargetTexture = reinterpret_cast<void (*)(unsigned int, void *)>(eglGetProcAddress("glEGLImageTargetTexture2DOES"));
    auto queryFormats = reinterpret_cast<PFNEGLQUERYDMABUFFORMATSEXTPROC>(eglGetProcAddress("eglQueryDmaBufFormatsEXT"));
    auto queryModifiers = reinterpret_cast<PFNEGLQUERYDMABUFMODIFIERSEXTPROC>(eglGetProcAddress("eglQueryDmaBufModifiersEXT"));
    if (!m_createImage || !m_destroyImage || !m_imageTargetTexture || !queryFormats || !queryModifiers)
        return false;

    // formaty i modyfikatory obsługiwane przez sterownik (bez „external only”)
    EGLint count = 0;
    queryFormats(m_egl, 0, nullptr, &count);
    QList<EGLint> formats(count);
    queryFormats(m_egl, count, formats.data(), &count);
    for (uint32_t f : kFormats) {
        if (!formats.contains(EGLint(f)))
            continue;
        EGLint mcount = 0;
        queryModifiers(m_egl, f, 0, nullptr, nullptr, &mcount);
        QList<EGLuint64KHR> mods(mcount);
        QList<EGLBoolean> external(mcount);
        queryModifiers(m_egl, f, mcount, mods.data(), external.data(), &mcount);
        for (int i = 0; i < mcount; ++i)
            if (!external[i])
                m_formats.append({ f, mods[i] });
        m_formats.append({ f, DRM_FORMAT_MOD_INVALID });   // modyfikator domyślny (niejawny)
    }
    if (m_formats.isEmpty())
        return false;

    // tablica formatów dla feedbacku (v4): wpisy { u32 format, u32 pad, u64 modifier }
    QByteArray table;
    for (const Format &f : std::as_const(m_formats)) {
        const uint32_t fmt[2] = { f.format, 0 };
        table.append(reinterpret_cast<const char *>(fmt), sizeof(fmt));
        table.append(reinterpret_cast<const char *>(&f.modifier), sizeof(f.modifier));
    }
    m_tableFd = memfd_create("kafel-dmabuf-formats", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (m_tableFd < 0 || ::write(m_tableFd, table.constData(), table.size()) != table.size())
        return false;
    fcntl(m_tableFd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL);
    m_tableSize = uint32_t(table.size());
    for (uint16_t i = 0; i < uint16_t(m_formats.size()); ++i)
        m_indices.append(reinterpret_cast<const char *>(&i), sizeof(i));

    // główne urządzenie: render node GPU, na którym działa EGL
    QByteArray node;
    auto queryDisplayAttrib = reinterpret_cast<PFNEGLQUERYDISPLAYATTRIBEXTPROC>(eglGetProcAddress("eglQueryDisplayAttribEXT"));
    auto queryDeviceString = reinterpret_cast<PFNEGLQUERYDEVICESTRINGEXTPROC>(eglGetProcAddress("eglQueryDeviceStringEXT"));
    EGLAttrib device = 0;
    if (queryDisplayAttrib && queryDeviceString && queryDisplayAttrib(m_egl, EGL_DEVICE_EXT, &device) && device) {
        auto dev = reinterpret_cast<EGLDeviceEXT>(device);
        if (const char *s = queryDeviceString(dev, EGL_DRM_RENDER_NODE_FILE_EXT))
            node = s;
        else if (const char *s2 = queryDeviceString(dev, EGL_DRM_DEVICE_FILE_EXT))
            node = s2;
    }
    if (node.isEmpty())
        node = "/dev/dri/renderD128";
    struct stat st {};
    if (::stat(node.constData(), &st) != 0)
        return false;
    m_mainDevice = QByteArray(reinterpret_cast<const char *>(&st.st_rdev), sizeof(st.st_rdev));

    qInfo("kafel-dmabuf: aktywne – %lld kombinacji format/modyfikator, urządzenie %s",
          qlonglong(m_formats.size()), node.constData());
    return true;
}

void KafelDmabufIntegration::initializeHardware(wl_display *display)
{
    if (!initEgl(display))
        return;
    init(display, 4);   // zwp_linux_dmabuf_v1 w wersji 4 (feedback)
}

QtWayland::ClientBuffer *KafelDmabufIntegration::createBufferFor(wl_resource *buffer)
{
    if (!wl_resource_instance_of(buffer, &wl_buffer_interface, &kBufferImpl))
        return nullptr;
    auto *attrs = static_cast<KafelDmabufAttributes *>(wl_resource_get_user_data(buffer));
    return new KafelDmabufBuffer(this, buffer, *attrs);
}

bool KafelDmabufIntegration::supports(uint32_t format, uint64_t modifier) const
{
    for (const Format &f : m_formats)
        if (f.format == format && f.modifier == modifier)
            return true;
    return false;
}

EGLImageKHR KafelDmabufIntegration::createImage(const KafelDmabufAttributes &a) const
{
    static const EGLint planeAttrs[4][5] = {
        { EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE0_PITCH_EXT,
          EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT },
        { EGL_DMA_BUF_PLANE1_FD_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT,
          EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT },
        { EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE2_PITCH_EXT,
          EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT },
        { EGL_DMA_BUF_PLANE3_FD_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT,
          EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT },
    };
    QList<EGLint> attribs = {
        EGL_WIDTH, a.size.width(),
        EGL_HEIGHT, a.size.height(),
        EGL_LINUX_DRM_FOURCC_EXT, EGLint(a.format),
    };
    for (int i = 0; i < a.planes; ++i) {
        attribs << planeAttrs[i][0] << a.fd[i] << planeAttrs[i][1] << EGLint(a.offset[i])
                << planeAttrs[i][2] << EGLint(a.stride[i]);
        if (a.modifier != DRM_FORMAT_MOD_INVALID)
            attribs << planeAttrs[i][3] << EGLint(a.modifier & 0xffffffff)
                    << planeAttrs[i][4] << EGLint(a.modifier >> 32);
    }
    attribs << EGL_NONE;
    EGLImageKHR image = m_createImage(m_egl, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attribs.constData());
    if (image == EGL_NO_IMAGE_KHR)
        qWarning("kafel-dmabuf: import bufora nieudany (0x%x)", eglGetError());
    return image;
}

void KafelDmabufIntegration::destroyImage(EGLImageKHR image) const
{
    m_destroyImage(m_egl, image);
}

void KafelDmabufIntegration::bindTexture(EGLImageKHR image) const
{
    m_imageTargetTexture(0x0DE1 /* GL_TEXTURE_2D */, image);
}

void KafelDmabufIntegration::orphanTexture(QOpenGLTexture *texture)
{
    QMutexLocker lock(&m_orphansMutex);
    m_orphans.append(texture);
}

void KafelDmabufIntegration::deleteOrphanedTextures()
{
    QMutexLocker lock(&m_orphansMutex);
    if (!QOpenGLContext::currentContext())
        return;
    qDeleteAll(m_orphans);
    m_orphans.clear();
}

void KafelDmabufIntegration::zwp_linux_dmabuf_v1_bind_resource(Resource *resource)
{
    // Starsi klienci (v < 4) dostają listę formatów zdarzeniami; v4 pyta o feedback.
    if (resource->version() >= 4)
        return;
    for (const Format &f : std::as_const(m_formats)) {
        if (resource->version() >= 3)
            send_modifier(resource->handle, f.format, uint32_t(f.modifier >> 32), uint32_t(f.modifier & 0xffffffff));
        else if (f.modifier == DRM_FORMAT_MOD_INVALID)
            send_format(resource->handle, f.format);
    }
}

void KafelDmabufIntegration::zwp_linux_dmabuf_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void KafelDmabufIntegration::zwp_linux_dmabuf_v1_create_params(Resource *resource, uint32_t paramsId)
{
    new Params(this, resource->client(), paramsId, resource->version());
}

void KafelDmabufIntegration::sendFeedback(wl_client *client, uint32_t id, int version)
{
    auto *fb = new Feedback(client, id, version);
    wl_resource *h = fb->resource()->handle;
    fb->send_format_table(h, m_tableFd, m_tableSize);
    fb->send_main_device(h, m_mainDevice);
    fb->send_tranche_target_device(h, m_mainDevice);
    fb->send_tranche_formats(h, m_indices);
    fb->send_tranche_flags(h, 0);
    fb->send_tranche_done(h);
    fb->send_done(h);
}

void KafelDmabufIntegration::zwp_linux_dmabuf_v1_get_default_feedback(Resource *resource, uint32_t id)
{
    sendFeedback(resource->client(), id, resource->version());
}

void KafelDmabufIntegration::zwp_linux_dmabuf_v1_get_surface_feedback(Resource *resource, uint32_t id, wl_resource *)
{
    sendFeedback(resource->client(), id, resource->version());
}

QtWayland::ClientBufferIntegration *KafelDmabufPlugin::create(const QString &key, const QStringList &)
{
    return key == QLatin1String("kafel-dmabuf") ? new KafelDmabufIntegration : nullptr;
}
