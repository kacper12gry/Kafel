#pragma once

#include <QObject>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QVariantList>

// Geometria okien – same obliczenia, bez stanu (testy: tests/tst_windowgeometry.cpp).
// Wszystkie decyzje „gdzie i jak duże” zapadają tutaj; QML (WindowChrome) tylko trzyma stan okna
// i woła te funkcje. Współrzędne: obszar roboczy (bez paska zadań) albo powierzchnia rodzica (menu).
//
// Rozmiar ramki = rozmiar treści klienta + dekoracja Kafla (pasek tytułu, obramowanie) albo sam rozmiar
// geometrii okna dla okien z własną dekoracją (GTK) – przelicza to WindowChrome.
class WindowGeometry : public QObject
{
    Q_OBJECT
public:
    explicit WindowGeometry(QObject *parent = nullptr) : QObject(parent) {}

    // Krawędzie zmiany rozmiaru (jak w WindowChrome): 1 lewo, 2 prawo, 4 góra, 8 dół
    enum Edge { Left = 1, Right = 2, Top = 4, Bottom = 8 };

    // --- przyciąganie ---
    // Strefa pod kursorem: krawędzie boczne = połowy, narożniki = ćwiartki, górna krawędź = "max", "" = brak
    Q_INVOKABLE static QString zoneAt(const QPointF &p, const QRectF &area);
    // Prostokąt strefy w obszarze roboczym ("max" = cały obszar)
    Q_INVOKABLE static QRectF zoneRect(const QString &zone, const QRectF &area);
    // Pozycja przyciągniętego okna o faktycznym rozmiarze ramki: strefy prawe/dolne trzymają się prawej/dolnej
    // krawędzi (okno, które nie chce się zmniejszyć, wystaje w stronę środka, nie poza ekran)
    Q_INVOKABLE static QPointF tiledPosition(const QString &zone, const QSizeF &frame, const QRectF &area);

    // --- rozmieszczanie ---
    // Nowe okno: dialog na środku rodzica (parent pusty = brak), inne na środku obszaru z przesunięciem
    // kaskadowym, gdy w tym miejscu jest już okno (occupied = lista QRectF ramek); zawsze w obszarze
    Q_INVOKABLE static QPointF placeNew(const QSizeF &frame, const QRectF &area, const QVariantList &occupied,
                                        const QRectF &parent = QRectF());
    // Utrzymanie okna na ekranie: pasek tytułu (grab px wysokości) w obszarze w pionie, z ramki widać co
    // najmniej min(szerokość, 96) px w poziomie. Okno większe od obszaru – lewy górny róg w obszarze.
    Q_INVOKABLE static QPointF keepOnScreen(const QPointF &pos, const QSizeF &frame, const QRectF &area, qreal grab);

    // --- zmiana rozmiaru ---
    // Docelowy rozmiar treści przy przeciąganiu krawędzi: start + przesunięcie, z ograniczeniami klienta
    // (min/max; 0 = brak), własnym minimum (minimum) i limitem (limit; pusty = brak)
    Q_INVOKABLE static QSize resizeTarget(const QSizeF &startContent, const QPointF &delta, int edges,
                                          const QSize &clientMin, const QSize &clientMax, const QSize &minimum,
                                          const QSizeF &limit = QSizeF());
    // Pozycja ramki po zmianie rozmiaru: krawędź przeciwna do przeciąganej zostaje w miejscu
    Q_INVOKABLE static QPointF anchoredPosition(const QRectF &startFrame, const QSizeF &frame, int edges);
    // Rozmiar ograniczony do min/max klienta (0 = brak ograniczenia)
    Q_INVOKABLE static QSize clampToClient(const QSize &size, const QSize &clientMin, const QSize &clientMax);
    // Czy klient pozwala zmieniać rozmiar (min == max = stały rozmiar, np. niektóre dialogi)
    Q_INVOKABLE static bool resizable(const QSize &clientMin, const QSize &clientMax);

    // --- przeciąganie okna zmaksymalizowanego/przyciągniętego ---
    // Okno wraca do rozmiaru normalnego, kursor zostaje w tym samym miejscu proporcjonalnie na pasku tytułu
    Q_INVOKABLE static QPointF unsnapOffset(const QPointF &pointer, const QRectF &frame, qreal normalWidth, qreal grabY);

    // --- menu i podpowiedzi (xdg_popup) ---
    // Położenie menu względem powierzchni rodzica wg xdg_positioner: kotwica (anchorEdges/gravityEdges jak
    // Qt::Edges), przesunięcie, a gdy nie mieści się w bounds – odbicie, przesunięcie, zmniejszenie
    // (flip/slide/resize jako Qt::Orientations). bounds: dostępny obszar w układzie rodzica.
    Q_INVOKABLE static QRect popupGeometry(const QRect &anchorRect, int anchorEdges, int gravityEdges, const QPoint &offset,
                                           const QSize &size, int flip, int slide, int resize, const QRect &bounds);
};
