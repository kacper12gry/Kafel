#pragma once

// Klatki do udostępniania ekranu prosto z kompozytora (bez wlr-screencopy):
//  - cały ekran: w trybie GPU odczyt bufora okna powłoki w wątku renderowania, po narysowaniu klatki;
//  - jedno okno: powierzchnia programu (z podpowierzchniami, np. wideo) rysuje się przez warstwę (layer) do
//    tekstury – odczytujemy ją, więc inne okna na wierzchu ani powiadomienia nie trafiają do strumienia;
//  - tryb programowy (bez OpenGL): zrzut sceny w wątku głównym (wolniej, wystarcza w trybie awaryjnym).
// Klatki BGRx; tempo ograniczone do maxFps i tylko gdy coś się zmieniło (nowa klatka powłoki).

#include <QByteArray>
#include <QElapsedTimer>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QSize>

#include <QQuickItem>
class QQuickWindow;
class QSGTextureProvider;

class FrameGrabber : public QObject
{
    Q_OBJECT
public:
    // window: okno powłoki; item: powierzchnia okna programu (nullptr = cały ekran); crop: część elementu albo ekranu
    // (współrzędne logiczne, pusty = całość) – np. bez cienia rysowanego przez program
    FrameGrabber(QQuickWindow *window, QQuickItem *item, QObject *parent = nullptr);
    ~FrameGrabber() override;

    // Klatki z innego okna powłoki (monitor po zamianie głównego); nullptr = na razie żadne, strumień stoi.
    // Za udostępnianym oknem programu przeniesionym na inny monitor grabber idzie sam.
    void setWindow(QQuickWindow *window);
    QQuickWindow *window() const { return m_window; }

    void setCrop(const QRect &crop);
    // Obiekt z właściwościami hasGeo/geo (WindowChrome): wycinek odświeżany przy każdej klatce (zmiana rozmiaru)
    void setCropSource(QObject *source);
    void setMaxFps(int fps) { m_minIntervalMs = fps > 0 ? 1000 / fps : 0; }
    void setPaused(bool paused) { m_paused = paused; }   // np. ekran zablokowany
    QSize currentSize() const;                           // przewidywany rozmiar klatki (piksele)
    QQuickItem *sourceItem() const { return m_item; }    // udostępniane okno (nullptr = cały ekran)
    QRect crop() const { QMutexLocker lock(&m_mutex); return m_crop; }

signals:
    void frame(QByteArray pixels, QSize size, int stride, bool bottomUp);
    void sourceGone();       // okno zamknięte

private:
    void attach(QQuickWindow *window);
    void detach();
    void afterRendering();   // wątek renderowania
    void grabSoftware();     // wątek główny, tryb programowy
    bool due();
    void readGl(unsigned int texture, QSize texSize, QRect rect, bool bottomUp, bool fromTexture);

    QPointer<QQuickWindow> m_window;
    QPointer<QQuickItem> m_item;
    bool m_software = false;
    bool m_layerWasEnabled = false;
    QRect m_crop;
    QPointer<QObject> m_cropSource;
    void updateCrop();       // wątek główny albo renderowania przy wstrzymanym głównym
    mutable QMutex m_mutex;
    // Wątek renderowania trzyma go przez cały odczyt klatki; destruktor (wątek główny) ustawia m_stopping pod nim,
    // więc czeka na trwający odczyt i żaden nowy się nie zacznie – inaczej sygnał frame leciałby z usuwanego obiektu
    QMutex m_renderMutex;
    bool m_stopping = false;
    QElapsedTimer m_last;
    int m_minIntervalMs = 33;
    bool m_paused = false;
    bool m_dirty = true;
    unsigned int m_fbo = 0;
    QSGTextureProvider *m_provider = nullptr;   // wątek renderowania
    QMetaObject::Connection m_conn, m_swapConn, m_syncConn;
};
