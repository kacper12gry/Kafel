#include "kafeldmabuf.h"

#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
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

using ColorSurfaceBase = QtWaylandServer::wp_color_representation_surface_v1;

namespace {

// Formaty RGB importowane jako zwykła tekstura GL_TEXTURE_2D (modyfikatory mogą dodawać płaszczyzny metadanych).
const uint32_t kFormats[] = {
    DRM_FORMAT_ARGB8888, DRM_FORMAT_XRGB8888, DRM_FORMAT_ABGR8888, DRM_FORMAT_XBGR8888,
    DRM_FORMAT_ARGB2101010, DRM_FORMAT_XRGB2101010, DRM_FORMAT_ABGR2101010, DRM_FORMAT_XBGR2101010,
    DRM_FORMAT_RGB565,
};

// Formaty YUV (wideo): płaszczyzny importowane osobno, RGB liczy własny shader (kafelyuv.cpp).
const uint32_t kYuvFormats[] = {
    DRM_FORMAT_NV12, DRM_FORMAT_NV21, DRM_FORMAT_NV16, DRM_FORMAT_NV24,
    DRM_FORMAT_P010, DRM_FORMAT_P012, DRM_FORMAT_P016,
    DRM_FORMAT_YUV420, DRM_FORMAT_YVU420, DRM_FORMAT_YUV422, DRM_FORMAT_YUV444,
};

constexpr unsigned int kGlTexture2D = 0x0DE1;          // GL_TEXTURE_2D

constexpr uint32_t colorKey(uint32_t coefficients, uint32_t range, uint32_t chroma)
{
    return coefficients | (range << 8) | (chroma << 16);
}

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
                     !complete ? "niekompletny" : !supported ? "nieobsługiwany format" : "zły rozmiar");    // bez tłumaczenia
            if (bufferId == 0)
                send_failed(resource->handle);
            else
                wl_resource_post_error(resource->handle, 7 /* invalid_wl_buffer */, "nieobsługiwany bufor dmabuf");
            return;
        }
        auto *attrs = new KafelDmabufAttributes(m_attrs);
        attrs->color = std::make_shared<KafelColorTag>();
        attrs->scanout = std::make_shared<KafelScanoutSlot>();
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
class Feedback : public QObject, public QtWaylandServer::zwp_linux_dmabuf_feedback_v1
{
public:
    Feedback(KafelDmabufIntegration *owner, wl_client *client, uint32_t id, int version, QWaylandSurface *surface)
        : zwp_linux_dmabuf_feedback_v1(client, id, version), surface(surface), m_owner(owner) {}
    ~Feedback() override { m_owner->feedbackGone(this); }
    QPointer<QWaylandSurface> surface;
protected:
    void zwp_linux_dmabuf_feedback_v1_destroy_resource(Resource *) override { delete this; }
    void zwp_linux_dmabuf_feedback_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
private:
    KafelDmabufIntegration *m_owner;
};

} // namespace

static thread_local bool t_skipConversion = false;
void kafelDmabufSkipConversion(bool skip) { t_skipConversion = skip; }

bool kafelIsYuvFormat(uint32_t format)
{
    KafelYuvLayout layout;
    return kafelYuvLayout(format, &layout);
}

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
    m_integration->forget(this);
    m_integration->orphanTexture(m_texture, m_owner);
    for (QOpenGLTexture *t : m_planeTex)
        m_integration->orphanTexture(t, m_owner);
    for (const auto &s : std::as_const(m_stale))
        m_integration->orphanTexture(s.first, s.second);
    if (m_fbo)
        m_integration->orphanFramebuffer(m_fbo, m_fboCtx);
    if (m_image != EGL_NO_IMAGE_KHR)
        m_integration->destroyImage(m_image);
    for (EGLImageKHR image : m_planeImages)
        if (image != EGL_NO_IMAGE_KHR)
            m_integration->destroyImage(image);
    closeFds(m_attrs);
}

QWaylandBufferRef::BufferFormatEgl KafelDmabufBuffer::bufferFormatEgl() const
{
    // YUV też: Qt dostaje gotową teksturę RGBA po konwersji
    return QWaylandBufferRef::BufferFormatEgl_RGBA;
}

QWaylandSurface::Origin KafelDmabufBuffer::origin() const
{
    return (m_attrs.flags & 1 /* y_invert */) ? QWaylandSurface::OriginBottomLeft : QWaylandSurface::OriginTopLeft;
}

// Ekran, w którego kontekście powstały tekstury, zniknął: QOpenGLTexture odwołuje się do niego także przy bind(),
// więc bufor dostaje nowe tekstury w bieżącym kontekście
void KafelDmabufBuffer::dropDeadContext()
{
    if (!m_texture || !m_owner || m_owner->alive) return;
    m_stale.append({ m_texture, m_owner });
    m_texture = nullptr;
    for (QOpenGLTexture *&t : m_planeTex) {
        m_integration->orphanTexture(t, m_owner);
        t = nullptr;
    }
    if (m_image != EGL_NO_IMAGE_KHR) m_integration->destroyImage(m_image);
    m_image = EGL_NO_IMAGE_KHR;
    for (EGLImageKHR &image : m_planeImages) {
        if (image != EGL_NO_IMAGE_KHR) m_integration->destroyImage(image);
        image = EGL_NO_IMAGE_KHR;
    }
    if (m_fbo) m_integration->orphanFramebuffer(m_fbo, m_fboCtx);        // ma podpiętą dawną teksturę
    m_fbo = 0;
}

QOpenGLTexture *KafelDmabufBuffer::toOpenGlTexture(int plane)
{
    if (plane != 0)
        return nullptr;
    m_integration->deleteOrphanedTextures();
    dropDeadContext();
    if (!m_texture)
        m_owner = KafelGlOwner::current();
    KafelYuvLayout layout;
    if (kafelYuvLayout(m_attrs.format, &layout))
        return yuvTexture(layout);
    if (!m_texture) {
        // Qt zakłada, że tekstura jest zawsze (bez niej wywraca się dostawca tekstur) – przy nieudanym
        // imporcie zostaje pusta, okno jest czarne zamiast awarii kompozytora
        m_image = m_integration->createImage(m_attrs);
        m_texture = new QOpenGLTexture(QOpenGLTexture::Target2D);
        m_texture->create();
        m_texture->bind();
        if (m_image != EGL_NO_IMAGE_KHR)
            m_integration->bindTexture(kGlTexture2D, m_image);
        m_texture->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
        m_texture->setWrapMode(QOpenGLTexture::ClampToEdge);
        m_texture->release();
    }
    return m_texture;
}

QOpenGLTexture *KafelDmabufBuffer::yuvTexture(const KafelYuvLayout &layout)
{
    const QSize size = m_attrs.size;
    if (!m_texture) {
        for (int i = 0; i < layout.count; ++i) {
            const KafelYuvLayout::Plane &p = layout.plane[i];
            const QSize ps((size.width() + p.wdiv - 1) / p.wdiv, (size.height() + p.hdiv - 1) / p.hdiv);
            m_planeImages[i] = m_integration->createPlaneImage(m_attrs, p.source, p.fourcc, ps);
            m_planeTex[i] = new QOpenGLTexture(QOpenGLTexture::Target2D);
            m_planeTex[i]->create();
            m_planeTex[i]->bind();
            if (m_planeImages[i] != EGL_NO_IMAGE_KHR)
                m_integration->bindTexture(kGlTexture2D, m_planeImages[i]);
            m_planeTex[i]->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
            m_planeTex[i]->setWrapMode(QOpenGLTexture::ClampToEdge);
            m_planeTex[i]->release();
        }
        // wynik: RGBA 8 bitów, dla wideo 10-bitowego RGB10_A2 (bez utraty precyzji przed wyświetleniem)
        m_texture = new QOpenGLTexture(QOpenGLTexture::Target2D);
        // (QOpenGLTexture::RGB10A2 to w Qt GL_RGB10_A2UI – całkowitoliczbowy, sampler2D by go nie odczytał)
        m_texture->setFormat(layout.deep ? QOpenGLTexture::TextureFormat(0x8059 /* GL_RGB10_A2 */)
                                         : QOpenGLTexture::RGBA8_UNorm);
        m_texture->setSize(size.width(), size.height());
        m_texture->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
        m_texture->setWrapMode(QOpenGLTexture::ClampToEdge);
        m_texture->allocateStorage();
    }
    if (t_skipConversion) {
        m_integration->skipped(this, QOpenGLContext::currentContext());
        return m_texture;
    }
    bool ok = true;
    for (int i = 0; i < layout.count; ++i)
        ok = ok && m_planeImages[i] != EGL_NO_IMAGE_KHR;
    if (ok) {
        // zawartość bufora mogła się zmienić (program używa tych samych buforów na zmianę) – przeliczamy
        // przy każdym nowym commit, a reprezentację barw bierzemy z chwili commit
        const KafelGLuint planes[3] = { m_planeTex[0] ? m_planeTex[0]->textureId() : 0,
                                        m_planeTex[1] ? m_planeTex[1]->textureId() : 0,
                                        m_planeTex[2] ? m_planeTex[2]->textureId() : 0 };
        const uint32_t color = m_attrs.color ? m_attrs.color->key.load(std::memory_order_relaxed) : 0;
        QOpenGLContext *ctx = QOpenGLContext::currentContext();
        if (m_fbo && m_fboCtx != ctx) {          // okno przeszło na inny ekran (inny kontekst GL)
            m_integration->orphanFramebuffer(m_fbo, m_fboCtx);
            m_fbo = 0;
        }
        m_fboCtx = ctx;
        m_integration->yuvConverter().convert(layout, planes, color, m_texture->textureId(), m_fbo, size);
    }
    return m_texture;
}

// ================= integracja =================

static KafelDmabufIntegration *g_integration = nullptr;

const KafelDmabufAttributes *kafelDmabufAttributes(wl_resource *buffer)
{
    if (!buffer || !wl_resource_instance_of(buffer, &wl_buffer_interface, &kBufferImpl)) return nullptr;
    return static_cast<KafelDmabufAttributes *>(wl_resource_get_user_data(buffer));
}

void kafelDmabufPreferScanout(QWaylandSurface *surface, dev_t device, const QList<QPair<uint32_t, uint64_t>> &formats)
{
    if (g_integration) g_integration->preferScanout(surface, device, formats);
}

void kafelDmabufConvertSkipped() { if (g_integration) g_integration->convertSkipped(); }

void KafelDmabufIntegration::skipped(KafelDmabufBuffer *buffer, QOpenGLContext *ctx)
{
    QMutexLocker lock(&m_skippedMutex);
    m_skipped.insert(buffer, ctx);
}

void KafelDmabufIntegration::forget(KafelDmabufBuffer *buffer)
{
    QMutexLocker lock(&m_skippedMutex);
    m_skipped.remove(buffer);
}

void KafelDmabufIntegration::convertSkipped()
{
    // GUI czeka (synchronizacja), więc bufory nie znikną w trakcie
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    QList<KafelDmabufBuffer *> mine;
    {
        QMutexLocker lock(&m_skippedMutex);
        for (auto it = m_skipped.begin(); it != m_skipped.end();)
            if (it.value() == ctx) { mine << it.key(); it = m_skipped.erase(it); } else ++it;
    }
    for (KafelDmabufBuffer *b : std::as_const(mine)) b->toOpenGlTexture();
}

KafelDmabufIntegration::KafelDmabufIntegration() { g_integration = this; }

KafelDmabufIntegration::~KafelDmabufIntegration()
{
    g_integration = nullptr;
    {
        QMutexLocker lock(&m_yuvMutex);
        for (const QMetaObject::Connection &c : std::as_const(m_yuvWatch)) QObject::disconnect(c);
        qDeleteAll(m_yuv);
        m_yuv.clear();
    }
    m_colorRep.reset();
    if (m_tableFd >= 0)
        ::close(m_tableFd);
}

bool KafelDmabufIntegration::initEgl(wl_display *serverDisplay)
{
    Q_UNUSED(serverDisplay);
    // Kafel jako klient (np. w cage): ten sam wyświetlacz EGL, którego używa Qt Quick.
    // Tryb KMS (eglfs): wyświetlacz EGL na GBM karty, którym rysuje Qt Quick.
    auto *wl = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (QGuiApplication::platformName().startsWith(QLatin1String("eglfs"))) {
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
    // modyfikatory, z którymi sterownik umie próbkować format jako zwykłą teksturę (bez „external only”)
    auto modifiersOf = [&](uint32_t f) {
        QList<uint64_t> result;
        if (!formats.contains(EGLint(f)))
            return result;
        EGLint mcount = 0;
        queryModifiers(m_egl, f, 0, nullptr, nullptr, &mcount);
        QList<EGLuint64KHR> mods(mcount);
        QList<EGLBoolean> external(mcount);
        queryModifiers(m_egl, f, mcount, mods.data(), external.data(), &mcount);
        for (int i = 0; i < mcount; ++i)
            if (!external[i])
                result.append(mods[i]);
        result.append(DRM_FORMAT_MOD_INVALID);   // modyfikator domyślny (niejawny)
        return result;
    };
    for (uint32_t f : kFormats)
        for (uint64_t m : modifiersOf(f))
            m_formats.append({ f, m });
    const qsizetype rgbCount = m_formats.size();
    // YUV: modyfikator musi pasować do importu każdej płaszczyzny osobno (R8, GR88, R16, GR1616)
    if (!qEnvironmentVariableIsSet("KAFEL_NO_YUV")) {
        for (uint32_t f : kYuvFormats) {
            KafelYuvLayout layout;
            if (!kafelYuvLayout(f, &layout))
                continue;
            QList<uint64_t> mods = modifiersOf(layout.plane[0].fourcc);
            for (int i = 1; i < layout.count; ++i) {
                const QList<uint64_t> other = modifiersOf(layout.plane[i].fourcc);
                mods.removeIf([&](uint64_t m) { return !other.contains(m); });
            }
            for (uint64_t m : std::as_const(mods))
                m_formats.append({ f, m });
        }
    }
    if (m_formats.isEmpty())
        return false;
    if (qEnvironmentVariableIsSet("KAFEL_DMABUF_DEBUG"))
        for (const Format &f : std::as_const(m_formats))
            qInfo("kafel-dmabuf: format %.4s modyfikator 0x%llx", reinterpret_cast<const char *>(&f.format),
                  (unsigned long long)f.modifier);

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

    qInfo("kafel-dmabuf: aktywne – %lld kombinacji format/modyfikator (YUV: %lld), urządzenie %s",
          qlonglong(m_formats.size()), qlonglong(m_formats.size() - rgbCount), node.constData());
    return true;
}

void KafelDmabufIntegration::initializeHardware(wl_display *display)
{
    if (!initEgl(display))
        return;
    init(display, 4);   // zwp_linux_dmabuf_v1 w wersji 4 (feedback)
    bool anyYuv = false;
    for (const Format &f : std::as_const(m_formats))
        anyYuv = anyYuv || kafelIsYuvFormat(f.format);
    if (anyYuv)
        m_colorRep = std::make_unique<KafelColorRepresentation>(display);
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
    return importImage(a, 0, a.planes, a.format, a.size);
}

EGLImageKHR KafelDmabufIntegration::createPlaneImage(const KafelDmabufAttributes &a, int plane, uint32_t fourcc,
                                                     QSize size) const
{
    return importImage(a, plane, 1, fourcc, size);
}

// Obraz EGL z płaszczyzn [first, first + count) bufora, widzianych jako format fourcc o rozmiarze size.
EGLImageKHR KafelDmabufIntegration::importImage(const KafelDmabufAttributes &a, int first, int count, uint32_t fourcc,
                                                QSize size) const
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
        EGL_WIDTH, size.width(),
        EGL_HEIGHT, size.height(),
        EGL_LINUX_DRM_FOURCC_EXT, EGLint(fourcc),
    };
    for (int i = 0; i < count; ++i) {
        const int src = first + i;
        attribs << planeAttrs[i][0] << a.fd[src] << planeAttrs[i][1] << EGLint(a.offset[src])
                << planeAttrs[i][2] << EGLint(a.stride[src]);
        if (a.modifier != DRM_FORMAT_MOD_INVALID)
            attribs << planeAttrs[i][3] << EGLint(a.modifier & 0xffffffff)
                    << planeAttrs[i][4] << EGLint(a.modifier >> 32);
    }
    attribs << EGL_NONE;
    EGLImageKHR image = m_createImage(m_egl, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attribs.constData());
    if (image == EGL_NO_IMAGE_KHR)
        qWarning("kafel-dmabuf: import bufora nieudany (format 0x%x, %dx%d, płaszczyzna %d: 0x%x)",
                 fourcc, size.width(), size.height(), first, eglGetError());
    return image;
}

void KafelDmabufIntegration::destroyImage(EGLImageKHR image) const
{
    m_destroyImage(m_egl, image);
}

void KafelDmabufIntegration::bindTexture(unsigned int target, EGLImageKHR image) const
{
    m_imageTargetTexture(target, image);
}

void KafelDmabufIntegration::orphanFramebuffer(unsigned int fbo, QOpenGLContext *ctx)
{
    QMutexLocker lock(&m_orphansMutex);
    if (ctx) m_orphanFbos.append({ QPointer<QOpenGLContext>(ctx), fbo });     // kontekst zniknął = FBO razem z nim
}

KafelYuvConverter &KafelDmabufIntegration::yuvConverter()
{
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    QMutexLocker lock(&m_yuvMutex);
    KafelYuvConverter *&c = m_yuv[ctx];
    if (!c) {
        c = new KafelYuvConverter;
        // obiekty GL konwertera giną z kontekstem (ekran odłączony, okno powłoki zamknięte)
        if (ctx)
            m_yuvWatch << QObject::connect(ctx, &QOpenGLContext::aboutToBeDestroyed, ctx, [this, ctx] {
                QMutexLocker l(&m_yuvMutex);
                delete m_yuv.take(ctx);
            }, Qt::DirectConnection);
    }
    return *c;
}

void KafelDmabufIntegration::deleteOrphanedTextures()
{
    m_orphans.collect();
    QMutexLocker lock(&m_orphansMutex);
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (!ctx)
        return;
    for (qsizetype i = m_orphanFbos.size() - 1; i >= 0; --i) {
        const auto &o = m_orphanFbos.at(i);
        if (!o.first) { m_orphanFbos.removeAt(i); continue; }           // kontekst już zniszczony
        if (o.first != ctx) continue;                                   // usunie go wątek tamtego ekranu
        ctx->functions()->glDeleteFramebuffers(1, &o.second);
        m_orphanFbos.removeAt(i);
    }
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

void KafelDmabufIntegration::sendFeedback(wl_client *client, uint32_t id, int version, QWaylandSurface *surface)
{
    auto *fb = new Feedback(this, client, id, version, surface);
    if (surface) m_surfaceFeedback.append(fb);
    sendTranches(fb);
}

void KafelDmabufIntegration::sendTranches(QObject *feedback)
{
    auto *fb = static_cast<Feedback *>(feedback);
    wl_resource *h = fb->resource()->handle;
    fb->send_format_table(h, m_tableFd, m_tableSize);
    fb->send_main_device(h, m_mainDevice);
    // indeksy i urządzenie „na ekran” zapisane na powierzchni – obowiązują też w feedbacku pobranym później
    const QByteArray direct = fb->surface ? fb->surface->property("kafelScanoutIndices").toByteArray() : QByteArray();
    if (!direct.isEmpty()) {
        fb->send_tranche_target_device(h, fb->surface->property("kafelScanoutDevice").toByteArray());
        fb->send_tranche_formats(h, direct);
        fb->send_tranche_flags(h, Feedback::tranche_flags_scanout);
        fb->send_tranche_done(h);
    }
    fb->send_tranche_target_device(h, m_mainDevice);
    fb->send_tranche_formats(h, m_indices);
    fb->send_tranche_flags(h, 0);
    fb->send_tranche_done(h);
    fb->send_done(h);
}

void KafelDmabufIntegration::preferScanout(QWaylandSurface *surface, dev_t device,
                                           const QList<QPair<uint32_t, uint64_t>> &formats)
{
    QByteArray indices;
    for (uint16_t i = 0; i < uint16_t(m_formats.size()); ++i)
        if (formats.contains({ m_formats.at(i).format, m_formats.at(i).modifier }))
            indices.append(reinterpret_cast<const char *>(&i), sizeof(i));
    if (indices.isEmpty()) return;
    surface->setProperty("kafelScanoutIndices", indices);
    surface->setProperty("kafelScanoutDevice", QByteArray(reinterpret_cast<const char *>(&device), sizeof(device)));
    for (QObject *f : std::as_const(m_surfaceFeedback))
        if (static_cast<Feedback *>(f)->surface == surface) sendTranches(f);
}

void KafelDmabufIntegration::zwp_linux_dmabuf_v1_get_default_feedback(Resource *resource, uint32_t id)
{
    sendFeedback(resource->client(), id, resource->version());
}

void KafelDmabufIntegration::zwp_linux_dmabuf_v1_get_surface_feedback(Resource *resource, uint32_t id, wl_resource *surface)
{
    sendFeedback(resource->client(), id, resource->version(), QWaylandSurface::fromResource(surface));
}

// ================= wp_color_representation_v1 =================

namespace {
constexpr int kSurfaceAttach = 1;   // opkody żądań wl_surface
constexpr int kSurfaceCommit = 6;
}

class KafelColorSurface;

struct KafelColorRepresentation::SurfaceState {
    wl_listener destroyListener;      // pierwsze pole – reinterpret_cast z wl_listener*
    KafelColorRepresentation *owner = nullptr;
    wl_resource *surface = nullptr;
    KafelColorSurface *object = nullptr;   // nullptr: obiekt zniszczony (stan wraca do „brak”)
    uint32_t pending = 0, current = 0;
    bool pendingSet = false;
    bool attachPending = false;
    std::shared_ptr<KafelColorTag> pendingBuffer, currentBuffer;   // nullptr: bufor nie z kafel-dmabuf
};

class KafelColorSurface : public ColorSurfaceBase
{
public:
    KafelColorSurface(KafelColorRepresentation::SurfaceState *state, wl_client *client, uint32_t id, int version)
        : ColorSurfaceBase(client, id, version), m_state(state) {}

    // wl_surface zniszczona: obiekt bezczynny (każde żądanie poza destroy to błąd inert)
    void makeInert() { m_state = nullptr; }

protected:
    void wp_color_representation_surface_v1_destroy_resource(Resource *) override
    {
        if (m_state) {
            m_state->object = nullptr;
            m_state->pending = 0;       // zniszczenie usuwa metadane – przy następnym commit
            m_state->pendingSet = true;
        }
        delete this;
    }
    void wp_color_representation_surface_v1_destroy(Resource *resource) override
    {
        wl_resource_destroy(resource->handle);
    }
    void wp_color_representation_surface_v1_set_alpha_mode(Resource *resource, uint32_t mode) override
    {
        if (!checkActive(resource))
            return;
        // Qt Quick zakłada alfę przemnożoną (premultiplied_electrical) – tylko ten tryb ogłaszamy
        if (mode != alpha_mode_premultiplied_electrical)
            wl_resource_post_error(resource->handle, error_alpha_mode, "nieobsługiwany tryb alfy %u", mode);
    }
    void wp_color_representation_surface_v1_set_coefficients_and_range(Resource *resource, uint32_t coefficients,
                                                                       uint32_t range) override
    {
        if (!checkActive(resource))
            return;
        if (!supported(coefficients, range)) {
            wl_resource_post_error(resource->handle, error_coefficients,
                                   "nieobsługiwane współczynniki %u / zakres %u", coefficients, range);    // bez tłumaczenia
            return;
        }
        m_state->pending = (m_state->pending & 0xff0000) | colorKey(coefficients, range, 0);
        m_state->pendingSet = true;
    }
    void wp_color_representation_surface_v1_set_chroma_location(Resource *resource, uint32_t location) override
    {
        if (!checkActive(resource))
            return;
        if (location < chroma_location_type_0 || location > chroma_location_type_5) {
            wl_resource_post_error(resource->handle, error_chroma_location, "złe położenie chrominancji %u", location);
            return;
        }
        m_state->pending = (m_state->pending & 0xffff) | colorKey(0, 0, location);
        m_state->pendingSet = true;
    }

private:
    bool checkActive(Resource *resource)
    {
        if (m_state)
            return true;
        wl_resource_post_error(resource->handle, error_inert, "powierzchnia już nie istnieje");
        return false;
    }

    KafelColorRepresentation::SurfaceState *m_state;

public:
    static bool supported(uint32_t coefficients, uint32_t range)
    {
        return (coefficients == coefficients_bt601 || coefficients == coefficients_bt709
                || coefficients == coefficients_bt2020)
            && (range == range_full || range == range_limited);
    }
};

KafelColorRepresentation::KafelColorRepresentation(wl_display *display)
{
    init(display, 1);
    m_logger = wl_display_add_protocol_logger(display, &KafelColorRepresentation::logger, this);
    // wl_display_destroy nie zwalnia rejestratorów, a po nim lista jest nieważna – usuwamy go wcześniej
    m_displayDestroyed.self = this;
    m_displayDestroyed.listener.notify = [](wl_listener *listener, void *) {
        KafelColorRepresentation *self = reinterpret_cast<DisplayListener *>(listener)->self;
        wl_list_remove(&listener->link);
        wl_list_init(&listener->link);
        if (self->m_logger)
            wl_protocol_logger_destroy(self->m_logger);
        self->m_logger = nullptr;
    };
    wl_display_add_destroy_listener(display, &m_displayDestroyed.listener);
    qInfo("kafel-dmabuf: wp_color_representation_v1 aktywne (BT.601/709/2020, zakres pełny/ograniczony)");
}

KafelColorRepresentation::~KafelColorRepresentation()
{
    wl_list_remove(&m_displayDestroyed.listener.link);
    if (m_logger)
        wl_protocol_logger_destroy(m_logger);
    for (SurfaceState *st : std::as_const(m_surfaces)) {
        wl_list_remove(&st->destroyListener.link);
        if (st->object)
            st->object->makeInert();
        delete st;
    }
}

void KafelColorRepresentation::wp_color_representation_manager_v1_bind_resource(Resource *resource)
{
    send_supported_alpha_mode(resource->handle, ColorSurfaceBase::alpha_mode_premultiplied_electrical);
    for (uint32_t c : { ColorSurfaceBase::coefficients_bt601, ColorSurfaceBase::coefficients_bt709,
                        ColorSurfaceBase::coefficients_bt2020 })
        for (uint32_t r : { ColorSurfaceBase::range_full, ColorSurfaceBase::range_limited })
            send_supported_coefficients_and_ranges(resource->handle, c, r);
    send_done(resource->handle);
}

void KafelColorRepresentation::wp_color_representation_manager_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void KafelColorRepresentation::wp_color_representation_manager_v1_get_surface(Resource *resource, uint32_t id,
                                                                            wl_resource *surface)
{
    SurfaceState *st = m_surfaces.value(surface);
    if (st && st->object) {
        wl_resource_post_error(resource->handle, error_surface_exists, "powierzchnia ma już reprezentację barw");
        return;
    }
    if (!st) {
        st = new SurfaceState;
        st->owner = this;
        st->surface = surface;
        st->destroyListener.notify = &KafelColorRepresentation::surfaceDestroyed;
        wl_resource_add_destroy_listener(surface, &st->destroyListener);
        m_surfaces.insert(surface, st);
    }
    st->object = new KafelColorSurface(st, resource->client(), id, resource->version());
}

void KafelColorRepresentation::surfaceDestroyed(wl_listener *listener, void *)
{
    auto *st = reinterpret_cast<SurfaceState *>(listener);
    wl_list_remove(&st->destroyListener.link);
    if (st->object)
        st->object->makeInert();
    st->owner->m_surfaces.remove(st->surface);
    delete st;
}

void KafelColorRepresentation::logger(void *data, wl_protocol_logger_type direction, const wl_protocol_logger_message *message)
{
    if (direction != WL_PROTOCOL_LOGGER_REQUEST)
        return;
    auto *self = static_cast<KafelColorRepresentation *>(data);
    if (self->m_surfaces.isEmpty())
        return;
    const int opcode = message->message_opcode;
    if (opcode != kSurfaceAttach && opcode != kSurfaceCommit)
        return;
    // tylko powierzchnie z reprezentacją barw; inne obiekty mają inne wl_resource, więc nie trafią do mapy
    if (SurfaceState *st = self->m_surfaces.value(message->resource))
        self->surfaceRequest(st, opcode, message);
}

void KafelColorRepresentation::surfaceRequest(SurfaceState *st, int opcode, const wl_protocol_logger_message *message)
{
    if (opcode == kSurfaceAttach) {
        // wywołanie przed obsługą żądania: argumenty już rozwiązane na obiekty
        auto *buffer = message->arguments_count > 0 ? reinterpret_cast<wl_resource *>(message->arguments[0].o) : nullptr;
        st->pendingBuffer.reset();
        if (buffer && wl_resource_instance_of(buffer, &wl_buffer_interface, &kBufferImpl))
            st->pendingBuffer = static_cast<KafelDmabufAttributes *>(wl_resource_get_user_data(buffer))->color;
        st->attachPending = true;
        return;
    }
    // commit: stan oczekujący staje się bieżący, bieżący bufor dostaje reprezentację barw
    if (st->attachPending) {
        st->currentBuffer = std::move(st->pendingBuffer);
        st->attachPending = false;
    }
    if (st->pendingSet) {
        st->current = st->pending;
        st->pendingSet = false;
    }
    if (st->currentBuffer)
        st->currentBuffer->key.store(st->current, std::memory_order_relaxed);
}

QtWayland::ClientBufferIntegration *KafelDmabufPlugin::create(const QString &key, const QStringList &)
{
    return key == QLatin1String("kafel-dmabuf") ? new KafelDmabufIntegration : nullptr;
}
