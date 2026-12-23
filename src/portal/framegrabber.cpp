#include "framegrabber.h"

#include <QImage>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRunnable>
#include <QScopeGuard>
#include <QSGTexture>
#include <QSGTextureProvider>

#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_READ_FRAMEBUFFER_BINDING
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#endif
#ifndef GL_PIXEL_PACK_BUFFER
#define GL_PIXEL_PACK_BUFFER 0x88EB
#endif
#ifndef GL_PIXEL_PACK_BUFFER_BINDING
#define GL_PIXEL_PACK_BUFFER_BINDING 0x88ED
#endif
#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif

FrameGrabber::FrameGrabber(QQuickWindow *window, QQuickItem *item, QObject *parent)
    : QObject(parent), m_item(item)
{
    m_software = window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
    if (item) {
        // okno: powierzchnia rysuje się przez warstwę – jej teksturę odczytujemy (bez okien na wierzchu)
        QQmlProperty layer(item, QStringLiteral("layer.enabled"));
        m_layerWasEnabled = layer.read().toBool();
        if (!m_software && !m_layerWasEnabled)
            layer.write(true);
        connect(item, &QObject::destroyed, this, &FrameGrabber::sourceGone);
        connect(item, &QQuickItem::windowChanged, this, &FrameGrabber::setWindow);
    }
    attach(window);
}

FrameGrabber::~FrameGrabber()
{
    {
        QMutexLocker lock(&m_renderMutex);     // czeka na klatkę odczytywaną właśnie w wątku renderowania
        m_stopping = true;
    }
    detach();
    if (m_item && !m_software && !m_layerWasEnabled)
        QQmlProperty(m_item, QStringLiteral("layer.enabled")).write(false);
}

void FrameGrabber::setWindow(QQuickWindow *window)
{
    if (window == m_window)
        return;
    detach();
    if (window)
        attach(window);
}

void FrameGrabber::attach(QQuickWindow *window)
{
    {
        QMutexLocker lock(&m_renderMutex);
        m_window = window;
    }
    if (m_software) {
        m_swapConn = connect(window, &QQuickWindow::frameSwapped, this, &FrameGrabber::grabSoftware);
    } else {
        m_syncConn = connect(window, &QQuickWindow::afterSynchronizing, this, [this] {
            // wątek renderowania, wątek główny czeka – bezpieczny dostęp do elementu
            updateCrop();
            QMutexLocker lock(&m_mutex);
            m_provider = m_item ? m_item->textureProvider() : nullptr;
        }, Qt::DirectConnection);
        m_conn = connect(window, &QQuickWindow::afterRendering, this, &FrameGrabber::afterRendering, Qt::DirectConnection);
    }
    // na ten czas scena musi być rysowana – bez wyświetlania programu wprost (kms/directscanout.h)
    window->setProperty("kafelCaptures", window->property("kafelCaptures").toInt() + 1);
    window->update();
}

void FrameGrabber::detach()
{
    disconnect(m_conn);
    disconnect(m_syncConn);
    disconnect(m_swapConn);
    QMutexLocker renderLock(&m_renderMutex);   // odczyt, który już trwa, kończy się na starym oknie
    {
        QMutexLocker lock(&m_mutex);
        m_provider = nullptr;                  // należy do kontekstu starego okna, tak jak bufor ramki
    }
    // bufor ramki usuwamy w wątku renderowania przy następnej klatce
    if (m_fbo && m_window) {
        const unsigned int fbo = m_fbo;
        m_window->scheduleRenderJob(QRunnable::create([fbo] {
            if (auto *ctx = QOpenGLContext::currentContext())
                ctx->functions()->glDeleteFramebuffers(1, &fbo);
        }), QQuickWindow::NoStage);
    }
    m_fbo = 0;
    if (m_window) m_window->setProperty("kafelCaptures", m_window->property("kafelCaptures").toInt() - 1);
    m_window = nullptr;
}

void FrameGrabber::setCrop(const QRect &crop)
{
    QMutexLocker lock(&m_mutex);
    m_crop = crop;
}

void FrameGrabber::setCropSource(QObject *source)
{
    m_cropSource = source;
    updateCrop();
}

void FrameGrabber::updateCrop()
{
    if (!m_cropSource)
        return;
    const bool has = m_cropSource->property("hasGeo").toBool();
    setCrop(has ? m_cropSource->property("geo").toRectF().toRect() : QRect());
}

QSize FrameGrabber::currentSize() const
{
    if (!m_window)
        return {};
    const qreal dpr = m_window->devicePixelRatio();
    QMutexLocker lock(&m_mutex);
    QSizeF s = m_item ? (m_crop.isEmpty() ? m_item->size() : QSizeF(m_crop.size())) : m_crop.isEmpty() ? QSizeF(m_window->size()) : QSizeF(m_crop.size());
    return (s * dpr).toSize();
}

bool FrameGrabber::due()
{
    if (m_paused)
        return false;
    if (m_last.isValid() && m_last.elapsed() < m_minIntervalMs) {
        // za szybko – ta zmiana trafi do strumienia z następną klatką; bez niej odświeżymy za chwilę
        if (m_window)
            QMetaObject::invokeMethod(m_window, [w = m_window] { if (w) w->update(); }, Qt::QueuedConnection);
        return false;
    }
    m_last.start();
    return true;
}

void FrameGrabber::afterRendering()
{
    QMutexLocker renderLock(&m_renderMutex);
    if (m_stopping || !m_window || !due())
        return;
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (!ctx)
        return;
    // Qt tylko zapisał polecenia tej klatki; bez wykonania ich teraz odczyt dałby starszą zawartość bufora
    m_window->beginExternalCommands();
    const auto end = qScopeGuard([this] { m_window->endExternalCommands(); });
    const qreal dpr = m_window->devicePixelRatio();
    QRect crop;
    QSGTextureProvider *provider;
    {
        QMutexLocker lock(&m_mutex);
        crop = m_crop;
        provider = m_provider;
    }
    if (!m_item) {
        // cały ekran: bufor okna (jeszcze przed zamianą buforów)
        const QSize s = (QSizeF(m_window->size()) * dpr).toSize();
        QRect rect(QPoint(0, 0), s);
        if (!crop.isEmpty()) rect &= QRect((QPointF(crop.topLeft()) * dpr).toPoint(), (QSizeF(crop.size()) * dpr).toSize());
        if (!rect.isEmpty()) readGl(0, s, rect, true, false);
        return;
    }
    QSGTexture *tex = provider ? provider->texture() : nullptr;
    auto *native = tex ? tex->nativeInterface<QNativeInterface::QSGOpenGLTexture>() : nullptr;
    if (!native || !native->nativeTexture())
        return;
    const QSize texSize = tex->textureSize();
    QRect rect(QPoint(0, 0), texSize);
    if (!crop.isEmpty())
        rect = QRect((QPointF(crop.topLeft()) * dpr).toPoint(), (QSizeF(crop.size()) * dpr).toSize()).intersected(rect);
    if (rect.isEmpty())
        return;
    // tekstura warstwy Qt Quick ma wiersze od góry (inaczej niż bufor okna)
    readGl(native->nativeTexture(), texSize, rect, false, true);
}

void FrameGrabber::readGl(unsigned int texture, QSize texSize, QRect rect, bool bottomUp, bool fromTexture)
{
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    QOpenGLExtraFunctions *gl = ctx->extraFunctions();
    const bool gl3 = ctx->format().majorVersion() >= 3;
    const bool bgra = !ctx->isOpenGLES() || ctx->hasExtension("GL_EXT_read_format_bgra");

    GLint readFbo = 0, packAlign = 4, packBuffer = 0;
    gl->glGetIntegerv(gl3 ? GL_READ_FRAMEBUFFER_BINDING : GL_FRAMEBUFFER_BINDING, &readFbo);
    gl->glGetIntegerv(GL_PACK_ALIGNMENT, &packAlign);
    if (gl3)
        gl->glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    const GLenum target = gl3 ? GL_READ_FRAMEBUFFER : GL_FRAMEBUFFER;

    if (fromTexture) {
        if (!m_fbo)
            gl->glGenFramebuffers(1, &m_fbo);
        gl->glBindFramebuffer(target, m_fbo);
        gl->glFramebufferTexture2D(target, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    } else {
        gl->glBindFramebuffer(target, ctx->defaultFramebufferObject());
    }
    if (gl3)
        gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);

    const int w = rect.width(), h = rect.height();
    QByteArray pixels(w * h * 4, Qt::Uninitialized);
    // bufor okna: OpenGL liczy wiersze od dołu; tekstura z wierszami od góry – współrzędne wprost
    const int glY = bottomUp ? texSize.height() - rect.y() - h : rect.y();
    gl->glReadPixels(rect.x(), glY, w, h, bgra ? GL_BGRA : GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    const bool ok = gl->glGetError() == GL_NO_ERROR;

    if (fromTexture)
        gl->glFramebufferTexture2D(target, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    gl->glBindFramebuffer(target, readFbo);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, packAlign);
    if (gl3)
        gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuffer);
    if (!ok)
        return;
    if (!bgra) {
        auto *p = reinterpret_cast<uchar *>(pixels.data());
        for (int i = 0; i < w * h; ++i)
            std::swap(p[i * 4], p[i * 4 + 2]);
    }
    emit frame(pixels, QSize(w, h), w * 4, bottomUp);   // do wątku głównego (połączenie kolejkowane)
}

void FrameGrabber::grabSoftware()
{
    if (!m_window || !due())
        return;
    updateCrop();
    QImage img = m_window->grabWindow().convertToFormat(QImage::Format_RGB32);   // w pamięci: B, G, R, X
    if (img.isNull())
        return;
    const qreal dpr = m_window->devicePixelRatio();
    if (m_item) {
        QRectF r = m_crop.isEmpty() ? QRectF(QPointF(0, 0), m_item->size()) : QRectF(m_crop);
        r = m_item->mapRectToScene(r);
        img = img.copy(QRectF(r.topLeft() * dpr, r.size() * dpr).toRect());
    } else if (const QRect area = this->crop(); !area.isEmpty()) {
        img = img.copy(QRectF(QPointF(area.topLeft()) * dpr, QSizeF(area.size()) * dpr).toRect() & img.rect());
    }
    QByteArray pixels(reinterpret_cast<const char *>(img.constBits()), int(img.sizeInBytes()));
    emit frame(pixels, img.size(), int(img.bytesPerLine()), false);
}
