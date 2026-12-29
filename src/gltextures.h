#pragma once

#include <QDeadlineTimer>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLTexture>

#include <atomic>
#include <memory>

// Tekstury buforów programów a kontekst GL, w którym powstały. Każdy ekran ma swój kontekst (nazwy tekstur są wspólne),
// a QOpenGLTexture pamięta zwykły wskaźnik do swojego i sięga do niego jeszcze w destruktorze – po zniknięciu ekranu
// (odłączony, zamknięta pokrywa, powielanie) kończyło się to awarią Kafla.

// Kontekst, w którym powstała tekstura; alive = false od chwili jego niszczenia. Porównujemy, nigdy nie wołamy.
struct KafelGlOwner
{
    QOpenGLContext *ctx = nullptr;
    std::atomic<bool> alive { true };

    // bieżący kontekst (ten sam obiekt dla wszystkich jego tekstur)
    static std::shared_ptr<KafelGlOwner> current()
    {
        static QMutex mutex;
        static QHash<QOpenGLContext *, std::shared_ptr<KafelGlOwner>> owners;
        QOpenGLContext *ctx = QOpenGLContext::currentContext();
        if (!ctx) return {};
        QMutexLocker lock(&mutex);
        std::shared_ptr<KafelGlOwner> &o = owners[ctx];
        if (!o) {
            o = std::make_shared<KafelGlOwner>();
            o->ctx = ctx;
            QObject::connect(ctx, &QOpenGLContext::aboutToBeDestroyed, ctx, [ctx] {
                QMutexLocker l(&mutex);
                if (const auto gone = owners.take(ctx)) gone->alive = false;
            }, Qt::DirectConnection);
        }
        return o;
    }
};

// Tekstury do usunięcia: bufor znika w wątku GUI, a usuwać można tylko z aktywnym kontekstem GL
class KafelGlOrphans
{
public:
    void add(QOpenGLTexture *texture, const std::shared_ptr<KafelGlOwner> &owner)
    {
        if (!texture) return;
        QMutexLocker lock(&m_mutex);
        m_list.append({ texture, owner, QDeadlineTimer(2000) });
    }

    void collect()
    {
        QOpenGLContext *ctx = QOpenGLContext::currentContext();
        if (!ctx) return;
        QMutexLocker lock(&m_mutex);
        m_list.removeIf([ctx](const Orphan &o) {
            const bool alive = o.owner && o.owner->alive;
            if (alive && o.owner->ctx == ctx) { delete o.texture; return true; }
            if (alive && !o.wait.hasExpired()) return false;          // usunie ją wątek jej ekranu
            // Kontekstu już nie ma albo jego ekran nic nie rysuje: zwalniamy samą teksturę (nazwy są wspólne).
            // Mały obiekt Qt zostaje – jego destruktor sięgnąłby do tamtego kontekstu.
            const GLuint id = o.texture->textureId();
            if (id) ctx->functions()->glDeleteTextures(1, &id);
            return true;
        });
    }

private:
    struct Orphan { QOpenGLTexture *texture; std::shared_ptr<KafelGlOwner> owner; QDeadlineTimer wait; };
    QMutex m_mutex;
    QList<Orphan> m_list;
};
