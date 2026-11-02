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

// Gesty dotykowe i gładzika.
//  * Ekran dotykowy (zdarzenia QTouchEvent z cage): przeciągnięcie od krawędzi ekranu (edgeSwipe) oraz przeciągnięcia
//    3/4 palcami (swipe).
//  * Gładzik: cage nie udostępnia protokołu gestów, więc – jeśli proces ma dostęp do /dev/input (grupa „input”) –
//    czytamy gesty bezpośrednio przez libinput (swipe 3/4 palców, pinch). Bez dostępu gesty gładzika są niedostępne.
class Gestures : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString touchpadStatus READ touchpadStatus NOTIFY touchpadStatusChanged)   // ok | no-access | no-touchpad | no-libinput
public:
    explicit Gestures(QObject *parent = nullptr);
    ~Gestures() override;

    QString touchpadStatus() const { return m_touchpadStatus; }

    // Zdarzenia dotyku „z zewnątrz” (testy, symulacja): phase 0 = dotknięcie, 1 = ruch, 2 = puszczenie
    Q_INVOKABLE void feedTouch(int id, qreal x, qreal y, int phase);

    // Włączone źródła (ustawia powłoka z ustawień)
    Q_INVOKABLE void startTouchpad();

signals:
    void edgeSwipe(const QString &edge);                              // left | right | top | top-long | bottom
    void swipe(int fingers, const QString &direction, const QString &source);   // left | right | up | down; source: touch | touchpad
    void pinch(double scale, const QString &source);                  // scale < 1 = palce się schodzą
    void touchpadStatusChanged();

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

    QString m_touchpadStatus = QStringLiteral("no-libinput");
#ifdef KAFEL_HAVE_LIBINPUT
    void dispatchLibinput();
    libinput *m_li = nullptr;
    QSocketNotifier *m_notifier = nullptr;
    int m_gestFingers = 0;
    QPointF m_gestSum;
    bool m_gestFired = false;
#endif
};
