// Tekstury buforów po zniknięciu kontekstu GL, w którym powstały (src/gltextures.h) – ekran odłączony, zamknięta pokrywa.
// Wymaga OpenGL (w kontenerze: Xvfb i rysowanie programowe); bez niego test jest pomijany.
#include <QOffscreenSurface>
#include <QtTest>

#include "../src/gltextures.h"

class TestGlTextures : public QObject
{
    Q_OBJECT
    QOffscreenSurface m_surface;
    std::unique_ptr<QOpenGLContext> m_main;

    std::unique_ptr<QOpenGLContext> context()
    {
        auto c = std::make_unique<QOpenGLContext>();
        c->setShareContext(m_main.get());
        return c->create() ? std::move(c) : nullptr;
    }
    static QOpenGLTexture *texture()
    {
        auto *t = new QOpenGLTexture(QOpenGLTexture::Target2D);
        t->setFormat(QOpenGLTexture::RGBA8_UNorm);
        t->setSize(1, 1);
        t->allocateStorage();
        return t;
    }
    bool exists(GLuint id) { return m_main->functions()->glIsTexture(id); }

private slots:
    void initTestCase()
    {
        m_surface.create();
        m_main = std::make_unique<QOpenGLContext>();
        if (!m_main->create() || !m_main->makeCurrent(&m_surface)) QSKIP("brak OpenGL");
    }

    void sameContext()
    {
        KafelGlOrphans orphans;
        QOpenGLTexture *t = texture();
        const GLuint id = t->textureId();
        QVERIFY(exists(id));
        orphans.add(t, KafelGlOwner::current());
        orphans.collect();
        QVERIFY(!exists(id));
    }

    // awaria z 2026-12-29: ~QOpenGLTexture sięga do kontekstu ekranu, którego już nie ma
    void deadContext()
    {
        KafelGlOrphans orphans;
        auto screen = context();
        QVERIFY(screen && screen->makeCurrent(&m_surface));
        QOpenGLTexture *t = texture();
        const GLuint id = t->textureId();
        const auto owner = KafelGlOwner::current();
        QVERIFY(owner->alive);
        screen.reset();
        QVERIFY(!owner->alive);
        QVERIFY(m_main->makeCurrent(&m_surface));
        QVERIFY(exists(id));                       // nazwy są wspólne – tekstura przeżyła swój kontekst
        if (qEnvironmentVariableIsSet("KAFEL_TEST_OLD_WAY")) delete t;       // jak przed poprawką
        orphans.add(t, owner);
        orphans.collect();
        QVERIFY(!exists(id));
    }

    // nowy kontekst pod adresem poprzedniego to inny właściciel
    void newContextSameAddress()
    {
        std::shared_ptr<KafelGlOwner> last;
        for (int i = 0; i < 20; ++i) {
            auto screen = context();
            QVERIFY(screen && screen->makeCurrent(&m_surface));
            const auto owner = KafelGlOwner::current();
            QVERIFY(owner->alive && owner != last);
            if (last) QVERIFY(!last->alive);
            last = owner;
        }
        QVERIFY(m_main->makeCurrent(&m_surface));
    }

    // kontekst innego, działającego ekranu: czeka na jego wątek, a gdy ten nic nie rysuje – zwalnia ją dowolny
    void otherContext()
    {
        KafelGlOrphans orphans;
        auto screen = context();
        QVERIFY(screen && screen->makeCurrent(&m_surface));
        QOpenGLTexture *a = texture(), *b = texture();
        const GLuint ida = a->textureId(), idb = b->textureId();
        const auto owner = KafelGlOwner::current();
        QVERIFY(m_main->makeCurrent(&m_surface));
        orphans.add(a, owner);
        orphans.collect();
        QVERIFY(exists(ida));
        QVERIFY(screen->makeCurrent(&m_surface));
        orphans.collect();
        QVERIFY(m_main->makeCurrent(&m_surface));
        QVERIFY(!exists(ida));
        orphans.add(b, owner);
        QTest::qWait(2100);
        orphans.collect();
        QVERIFY(!exists(idb));
    }
};

QTEST_MAIN(TestGlTextures)
#include "tst_gltextures.moc"
