#include "screenmirror.h"
#include "cursortheme.h"
#include "displays.h"

#include <QCursor>
#include <QMutex>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QPixmap>
#include <QQuickWindow>
#include <QRunnable>
#include <QSGSimpleTextureNode>
#include <QScopeGuard>
#include <QScreen>

namespace {
struct Frame {
    GLuint texture = 0;
    QSize size;
    quint64 number = 0;           // rośnie z każdą klatką; nowa tekstura może dostać dawny numer OpenGL
    GLsync written = nullptr;     // klatka gotowa (czeka na nią okno kopii)
    GLsync read = nullptr;        // okno kopii skończyło (czeka na nie okno źródłowe)
};
QList<ScreenMirror *> g_mirrors;
QPointer<QScreen> g_pointerScreen;
QPoint g_pointerAt;
// Nie zwykła zmienna globalna: QCursor sprzed QGuiApplication jest pusty i każde użycie kończy program
QCursor &lastCursor() { static auto *c = new QCursor(Qt::ArrowCursor); return *c; }

struct MirrorNode : QSGNode {
    QSGSimpleTextureNode *picture = nullptr, *cursor = nullptr;
    quint64 number = 0;
};
}

// Wspólne dla obu wątków rysowania; przeżywa element, gdy klatka jest właśnie kopiowana
struct ScreenMirror::Feed {
    QMutex lock;
    ScreenMirror *item = nullptr;
    Frame frames[3];              // pokazywana, najnowsza i wolna
    int latest = -1, shown = -1;
    quint64 count = 0;
    GLuint fbo = 0;

    // wątek okna źródłowego, klatka narysowana, jeszcze przed zamianą buforów
    void grab(QQuickWindow *window)
    {
        QOpenGLContext *ctx = QOpenGLContext::currentContext();
        QMutexLocker locker(&lock);
        if (!item || !ctx || ctx->format().majorVersion() < 3) return;
        const QSize size = (QSizeF(window->size()) * window->devicePixelRatio()).toSize();
        if (size.isEmpty()) return;
        window->beginExternalCommands();              // Qt dopiero zapisał polecenia tej klatki
        const auto end = qScopeGuard([window] { window->endExternalCommands(); });
        QOpenGLExtraFunctions *gl = ctx->extraFunctions();
        int free = 0;
        while (free == latest || free == shown) ++free;
        Frame &f = frames[free];
        if (f.read) { gl->glWaitSync(f.read, 0, GL_TIMEOUT_IGNORED); gl->glDeleteSync(f.read); f.read = nullptr; }
        if (f.written) { gl->glDeleteSync(f.written); f.written = nullptr; }

        GLint texture = 0, readFbo = 0;
        gl->glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        gl->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
        if (f.size != size) {
            if (f.texture) gl->glDeleteTextures(1, &f.texture);
            gl->glGenTextures(1, &f.texture);
            gl->glBindTexture(GL_TEXTURE_2D, f.texture);
            gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, size.width(), size.height(), 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            f.size = size;
        } else {
            gl->glBindTexture(GL_TEXTURE_2D, f.texture);
        }
        gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, ctx->defaultFramebufferObject());
        gl->glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, size.width(), size.height());
        gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(readFbo));
        gl->glBindTexture(GL_TEXTURE_2D, GLuint(texture));
        f.written = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        gl->glFlush();                                // bez tego drugi kontekst czekałby na barierę, której karta nie zna
        f.number = ++count;
        latest = free;
        QMetaObject::invokeMethod(item, &QQuickItem::update, Qt::QueuedConnection);
    }

    void release()
    {
        QOpenGLContext *ctx = QOpenGLContext::currentContext();
        if (!ctx) return;
        QOpenGLExtraFunctions *gl = ctx->extraFunctions();
        QMutexLocker locker(&lock);
        for (Frame &f : frames) {
            if (f.written) gl->glDeleteSync(f.written);
            if (f.read) gl->glDeleteSync(f.read);
            if (f.texture) gl->glDeleteTextures(1, &f.texture);
            f = Frame();
        }
        latest = shown = -1;
    }
};

ScreenMirror::ScreenMirror(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    g_mirrors << this;
}

ScreenMirror::~ScreenMirror()
{
    g_mirrors.removeAll(this);
    detach();
}

void ScreenMirror::setSource(QQuickWindow *window)
{
    if (window == m_source) return;
    detach();
    m_source = window;
    if (window) {
        m_feed = std::make_shared<Feed>();
        m_feed->item = this;
        m_conn = connect(window, &QQuickWindow::afterRendering, window, [feed = m_feed, window] { feed->grab(window); }, Qt::DirectConnection);
        // na ten czas scena musi być rysowana – bez wyświetlania programu wprost (kms/directscanout.h)
        window->setProperty("kafelCaptures", window->property("kafelCaptures").toInt() + 1);
        window->update();
    }
    updateCursor();
    update();
    emit sourceChanged();
}

void ScreenMirror::detach()
{
    disconnect(m_conn);
    if (m_feed) {
        {
            QMutexLocker locker(&m_feed->lock);       // czeka na klatkę kopiowaną właśnie w wątku rysowania
            m_feed->item = nullptr;
        }
        if (m_source) {
            m_source->scheduleRenderJob(QRunnable::create([feed = m_feed] { feed->release(); }), QQuickWindow::NoStage);
            m_source->setProperty("kafelCaptures", m_source->property("kafelCaptures").toInt() - 1);
            m_source->update();
        }
    }
    m_feed.reset();
    m_source = nullptr;
}

void ScreenMirror::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickItem::geometryChange(now, before);
    update();
}

void ScreenMirror::pointerMoved(QScreen *screen, const QPoint &pixels)
{
    if (g_pointerScreen == screen && g_pointerAt == pixels) return;
    const bool other = g_pointerScreen != screen;
    g_pointerScreen = screen;
    g_pointerAt = pixels;
    for (ScreenMirror *m : std::as_const(g_mirrors)) {
        if (other) m->updateCursor();
        m->m_at = pixels;
        m->update();
    }
}

void ScreenMirror::pointerShape(const QCursor &cursor)
{
    lastCursor() = cursor;
    for (ScreenMirror *m : std::as_const(g_mirrors)) m->updateCursor();
}

void ScreenMirror::updateCursor()
{
    m_cursor = QImage();
    m_cursorChanged = true;
    m_at = g_pointerAt;
    const QCursor &cursor = lastCursor();
    // kursor na innym monitorze (układ z trzecim ekranem) nie należy do kopii
    if (m_source && g_pointerScreen && g_pointerScreen == m_source->screen()) {
        if (cursor.shape() == Qt::BitmapCursor) {
            m_cursor = cursor.pixmap().toImage();
            m_hot = cursor.hotSpot();
        } else if (cursor.shape() != Qt::BlankCursor) {
            const int px = qRound(CursorTheme::baseSize() * m_source->devicePixelRatio());
            if (!CursorTheme::load(cursor.shape(), px, &m_cursor, &m_hot)) CursorTheme::load(Qt::ArrowCursor, px, &m_cursor, &m_hot);
        }
    }
    update();
}

QSGNode *ScreenMirror::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<MirrorNode *>(old);
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (!m_feed || !ctx || !window()) { delete node; return nullptr; }
    QOpenGLExtraFunctions *gl = ctx->extraFunctions();

    QMutexLocker locker(&m_feed->lock);
    Feed &feed = *m_feed;
    if (feed.latest < 0) { delete node; return nullptr; }
    if (feed.shown != feed.latest) {
        if (feed.shown >= 0) {
            // wszystko, co czytało poprzednią klatkę, to okno już zleciło karcie
            Frame &before = feed.frames[feed.shown];
            if (before.read) gl->glDeleteSync(before.read);
            before.read = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
            gl->glFlush();
        }
        feed.shown = feed.latest;
        if (const Frame &f = feed.frames[feed.shown]; f.written) gl->glWaitSync(f.written, 0, GL_TIMEOUT_IGNORED);
    }
    const Frame &frame = feed.frames[feed.shown];
    if (!node) {
        node = new MirrorNode;
        node->picture = new QSGSimpleTextureNode;
        node->picture->setOwnsTexture(true);
        node->picture->setFiltering(QSGTexture::Linear);
        node->picture->setTextureCoordinatesTransform(QSGSimpleTextureNode::MirrorVertically);      // wiersze od dołu
        node->appendChildNode(node->picture);
        m_cursorChanged = true;
    }
    if (node->number != frame.number) {
        node->number = frame.number;
        node->picture->setTexture(QNativeInterface::QSGOpenGLTexture::fromNative(frame.texture, window(), frame.size));
    }
    const QRectF at = ActiveScreens::fitted(frame.size, boundingRect().size());
    node->picture->setRect(at);

    if (m_cursorChanged) {
        m_cursorChanged = false;
        if (node->cursor) { node->removeChildNode(node->cursor); delete node->cursor; node->cursor = nullptr; }
        if (!m_cursor.isNull()) {
            node->cursor = new QSGSimpleTextureNode;
            node->cursor->setOwnsTexture(true);
            node->cursor->setFiltering(QSGTexture::Linear);
            node->cursor->setTexture(window()->createTextureFromImage(m_cursor, QQuickWindow::TextureHasAlphaChannel));
            node->appendChildNode(node->cursor);
        }
    }
    if (node->cursor) {
        // część wystająca za krawędź ekranu głównego nie wchodzi na pasy
        const QRectF whole(QPointF(m_at - m_hot), QSizeF(m_cursor.size()));
        const QRectF seen = whole & QRectF(QPointF(0, 0), QSizeF(frame.size));
        const qreal k = at.width() / frame.size.width();
        node->cursor->setRect(QRectF(at.topLeft() + seen.topLeft() * k, seen.size() * k));
        node->cursor->setSourceRect(seen.translated(-whole.topLeft()));
    }
    return node;
}
