#pragma once

#include <QImage>
#include <QPointer>
#include <QQuickItem>

#include <memory>

class QCursor;
class QQuickWindow;
class QScreen;

// Kopia ekranu głównego na innym monitorze (klonowanie obrazu). Po narysowaniu klatki okna source karta kopiuje ją do
// tekstury (wątek rysowania tego okna), a ten element pokazuje ją w swoim oknie – z zachowaniem proporcji, więc
// monitory mogą mieć różną rozdzielczość, skalę i obrót. Teksturę można podać dalej bez kopiowania przez procesor, bo
// konteksty OpenGL okien są wspólne; kolejności między wątkami pilnują bariery (GLsync). Kursor sprzętowy nie jest
// częścią klatki, więc rysujemy go tu osobno. Tylko z OpenGL (tryb programowy zna jeden ekran).
class ScreenMirror : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QQuickWindow *source READ source WRITE setSource NOTIFY sourceChanged)
public:
    explicit ScreenMirror(QQuickItem *parent = nullptr);
    ~ScreenMirror() override;
    QQuickWindow *source() const { return m_source; }
    void setSource(QQuickWindow *window);

    // Z kursora sprzętowego (kmsplugin.cpp), wątek główny: miejsce w pikselach ekranu i kształt
    static void pointerMoved(QScreen *screen, const QPoint &pixels);
    static void pointerShape(const QCursor &cursor);

signals:
    void sourceChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    struct Feed;
    void detach();
    void updateCursor();

    QPointer<QQuickWindow> m_source;
    std::shared_ptr<Feed> m_feed;
    QMetaObject::Connection m_conn;
    QImage m_cursor;             // pusty = kursora nie widać
    QPoint m_hot, m_at;
    bool m_cursorChanged = false;
};
