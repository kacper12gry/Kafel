#pragma once

#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSizeF>
#include <QString>

#ifdef KAFEL_HAVE_LIBINPUT
class QSocketNotifier;
struct libinput;
#endif
#ifdef KAFEL_HAVE_WLGESTURES
#include <atomic>
#include <thread>
struct wl_display;
struct wl_event_queue;
struct wl_seat;
struct wl_pointer;
struct zwp_pointer_gestures_v1;
struct zwp_pointer_gesture_swipe_v1;
struct zwp_pointer_gesture_pinch_v1;
#endif

// Gesty dotykowe i gładzika.
//  * Ekran dotykowy (zdarzenia QTouchEvent z cage): przeciągnięcie od krawędzi ekranu (edgeSwipe) oraz przeciągnięcia
//    3/4 palcami (swipe).
//  * Gładzik: w sesji (tryb KMS) – KmsInput (libinput przez libseat); jako klient innego kompozytora – (1) jego
//    protokół zwp_pointer_gestures_v1; (2) zapasowo, gdy go nie ma, bezpośrednio libinput – tylko z dostępem do /dev/input.
class Gestures : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double sensitivity READ sensitivity WRITE setSensitivity NOTIFY sensitivityChanged)   // 0.5 .. 1.5
    Q_PROPERTY(QString touchpadStatus READ touchpadStatus NOTIFY touchpadStatusChanged)   // ok | no-access | no-touchpad | no-libinput
public:
    explicit Gestures(QObject *parent = nullptr);
    ~Gestures() override;

    double sensitivity() const { return m_sensitivity; }
    void setSensitivity(double s) { s = qBound(0.5, s, 1.5); if (!qFuzzyCompare(s, m_sensitivity)) { m_sensitivity = s; emit sensitivityChanged(); } }
    QString touchpadStatus() const { return m_touchpadStatus; }

    // Zdarzenia dotyku „z zewnątrz” (testy, symulacja): phase 0 = dotknięcie, 1 = ruch, 2 = puszczenie
    Q_INVOKABLE void feedTouch(int id, qreal x, qreal y, int phase);
    // Dotyk przejęła powłoka (palec przesuwa okno za pasek tytułu): przeciągnięcie od krawędzi nie zadziała
    // do puszczenia palca – inaczej ruch w dół od górnej krawędzi otworzyłby menu okna albo je zamknął.
    Q_INVOKABLE void cancelEdge();

    // Włączone źródła (ustawia powłoka z ustawień)
    Q_INVOKABLE void startTouchpad();
    // Tryb KMS: zdarzenia gładzika dostarcza KmsInput (wspólny libinput przez libseat) – bez własnego źródła
    void setExternalTouchpad();

    // wspólna logika swipe/pinch dla wszystkich źródeł gładzika (host sesji, własny libinput, KmsInput)
    void padSwipeBegin(int fingers);
    void padSwipeUpdate(double dx, double dy);
    void padPinchEnd(double scale, bool cancelled);

signals:
    void edgeSwipe(const QString &edge);                              // left | right | top | top-long | bottom
    void swipe(int fingers, const QString &direction, const QString &source);   // left | right | up | down; source: touch | touchpad
    void pinch(double scale, const QString &source);                  // scale < 1 = palce się schodzą
    void touchpadStatusChanged();
    void sensitivityChanged();
    // przeciągnięcie od krawędzi w toku: inward = przebyta odległość, threshold = próg działania, longThreshold = próg „daleko” (góra)
    void edgeProgress(const QString &edge, qreal inward, qreal threshold, qreal longThreshold);
    void edgeEnded(bool fired);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    QSizeF screenSize() const;
    void touchUpdate(int id, const QPointF &p, int phase);
    void touchReset();
    static QPointF centroid(const QHash<int, QPointF> &pts);
    static QString directionOf(const QPointF &d);

    // stan jednej sekwencji dotyku
    QHash<int, QPointF> m_pos;
    int m_maxPoints = 0;
    QPointF m_base;
    QString m_edge;            // kandydat na przeciągnięcie od krawędzi
    bool m_fired = false;
    qreal m_topDistance = 0;
    bool m_active = false;
    double m_sensitivity = 1.0;
    bool m_edgeShown = false;

    void writeStatusFile() const;
    int m_padFingers = 0;
    QPointF m_padSum;
    bool m_padFired = false;

    QString m_touchpadStatus = QStringLiteral("no-libinput");
    bool m_external = false;
#ifdef KAFEL_HAVE_WLGESTURES
    bool startWaylandGestures();
    void waylandLoop();
    wl_display *m_wlDisplay = nullptr;
    wl_event_queue *m_wlQueue = nullptr;
    zwp_pointer_gestures_v1 *m_wlGestures = nullptr;
    wl_seat *m_wlSeat = nullptr;
    wl_pointer *m_wlPointer = nullptr;
    zwp_pointer_gesture_swipe_v1 *m_wlSwipe = nullptr;
    zwp_pointer_gesture_pinch_v1 *m_wlPinch = nullptr;
    std::thread m_wlThread;
    std::atomic<bool> m_wlRun { false };
public:
    // wywoływane z callbacków Wayland (wątek odczytu)
    void wlSeatCaps(uint32_t caps);
    void wlSwipeBegin(int f) { QMetaObject::invokeMethod(this, [this, f] { padSwipeBegin(f); }, Qt::QueuedConnection); }
    void wlSwipeUpdate(double dx, double dy) { QMetaObject::invokeMethod(this, [this, dx, dy] { padSwipeUpdate(dx, dy); }, Qt::QueuedConnection); }
    void wlPinchEnd(double scale, bool c) { QMetaObject::invokeMethod(this, [this, scale, c] { padPinchEnd(scale, c); }, Qt::QueuedConnection); }
private:
#endif
#ifdef KAFEL_HAVE_LIBINPUT
    void dispatchLibinput();
    libinput *m_li = nullptr;
    QSocketNotifier *m_notifier = nullptr;
#endif
};
