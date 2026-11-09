// Testy geometrii okien (src/wm/windowgeometry). Uruchamianie: ctest --test-dir build-host
#include "../src/wm/windowgeometry.h"

#include <QTest>

class TestWindowGeometry : public QObject
{
    Q_OBJECT
    const QRectF area { 0, 0, 1920, 1152 };      // 1920×1200 bez paska zadań 48 px

private slots:
    void zones()
    {
        QCOMPARE(WindowGeometry::zoneAt({ 0, 500 }, area), QStringLiteral("left"));
        QCOMPARE(WindowGeometry::zoneAt({ 1919, 500 }, area), QStringLiteral("right"));
        QCOMPARE(WindowGeometry::zoneAt({ 900, 0 }, area), QStringLiteral("max"));
        QCOMPARE(WindowGeometry::zoneAt({ 0, 10 }, area), QStringLiteral("tl"));
        QCOMPARE(WindowGeometry::zoneAt({ 1919, 1140 }, area), QStringLiteral("br"));
        QCOMPARE(WindowGeometry::zoneAt({ 900, 500 }, area), QString());
        QCOMPARE(WindowGeometry::zoneRect(QStringLiteral("right"), area), QRectF(960, 0, 960, 1152));
        QCOMPARE(WindowGeometry::zoneRect(QStringLiteral("bl"), area), QRectF(0, 576, 960, 576));
        // nieparzysta szerokość: obie połowy razem pokrywają cały obszar
        const QRectF odd(0, 0, 1365, 720);
        QCOMPARE(WindowGeometry::zoneRect(QStringLiteral("left"), odd).width() + WindowGeometry::zoneRect(QStringLiteral("right"), odd).width(), 1365.0);
    }

    void tiledPosition()
    {
        // okno mniejsze niż strefa: prawa połowa – przy prawej krawędzi
        QCOMPARE(WindowGeometry::tiledPosition(QStringLiteral("right"), { 900, 1152 }, area), QPointF(1020, 0));
        // okno nie chce się zmniejszyć (szersze niż strefa) – wystaje w stronę środka, nie poza ekran
        QCOMPARE(WindowGeometry::tiledPosition(QStringLiteral("right"), { 1200, 1152 }, area), QPointF(720, 0));
        QCOMPARE(WindowGeometry::tiledPosition(QStringLiteral("br"), { 960, 700 }, area), QPointF(960, 452));
        // większe od całego obszaru – nigdy na minusie
        QCOMPARE(WindowGeometry::tiledPosition(QStringLiteral("right"), { 2500, 1152 }, area), QPointF(0, 0));
        QCOMPARE(WindowGeometry::tiledPosition(QStringLiteral("left"), { 900, 1152 }, area), QPointF(0, 0));
    }

    void placeNew()
    {
        // na środku
        QCOMPARE(WindowGeometry::placeNew({ 800, 600 }, area, {}), QPointF(560, 276));
        // drugie okno o tym samym rozmiarze – kaskada
        const QVariantList occ { QRectF(560, 276, 800, 600) };
        QCOMPARE(WindowGeometry::placeNew({ 800, 600 }, area, occ), QPointF(588, 304));
        // dialog: na środku rodzica
        QCOMPARE(WindowGeometry::placeNew({ 400, 200 }, area, {}, QRectF(100, 100, 1000, 800)), QPointF(400, 400));
        // dialog rodzica przy krawędzi – zostaje w obszarze
        QCOMPARE(WindowGeometry::placeNew({ 400, 200 }, area, {}, QRectF(1700, 1000, 300, 200)), QPointF(1520, 952));
        // okno większe od ekranu – lewy górny róg obszaru
        QCOMPARE(WindowGeometry::placeNew({ 2500, 1400 }, area, {}), QPointF(0, 0));
        // wiele okien – zawsze w obszarze
        QVariantList many;
        for (int i = 0; i < 30; ++i) {
            const QPointF p = WindowGeometry::placeNew({ 800, 600 }, area, many);
            QVERIFY(p.x() >= 0 && p.y() >= 0 && p.x() + 800 <= 1920 && p.y() + 600 <= 1152);
            many << QRectF(p, QSizeF(800, 600));
        }
    }

    void keepOnScreen()
    {
        // za daleko w prawo/dół (np. po zmianie rozdzielczości na mniejszą) – pasek tytułu wraca na ekran
        const QPointF p = WindowGeometry::keepOnScreen({ 3000, 2000 }, { 800, 600 }, area, 32);
        QCOMPARE(p, QPointF(1920 - 96, 1152 - 32));
        // pasek tytułu nad ekranem – w dół
        QCOMPARE(WindowGeometry::keepOnScreen({ 100, -50 }, { 800, 600 }, area, 32), QPointF(100, 0));
        // w lewo poza ekran – zostaje 96 px
        QCOMPARE(WindowGeometry::keepOnScreen({ -1000, 100 }, { 800, 600 }, area, 32), QPointF(-704, 100));
        // poprawne położenie bez zmian
        QCOMPARE(WindowGeometry::keepOnScreen({ 200, 300 }, { 800, 600 }, area, 32), QPointF(200, 300));
    }

    void resize()
    {
        const QSize none, minimum(160, 80);
        // prawa krawędź
        QCOMPARE(WindowGeometry::resizeTarget({ 800, 600 }, { 50, 0 }, WindowGeometry::Right, none, none, minimum), QSize(850, 600));
        // lewa krawędź: przesunięcie w lewo powiększa
        QCOMPARE(WindowGeometry::resizeTarget({ 800, 600 }, { -50, 0 }, WindowGeometry::Left, none, none, minimum), QSize(850, 600));
        // narożnik lewy górny
        QCOMPARE(WindowGeometry::resizeTarget({ 800, 600 }, { 20, 30 }, WindowGeometry::Left | WindowGeometry::Top, none, none, minimum), QSize(780, 570));
        // własne minimum
        QCOMPARE(WindowGeometry::resizeTarget({ 800, 600 }, { -1000, -1000 }, WindowGeometry::Right | WindowGeometry::Bottom, none, none, minimum), QSize(160, 80));
        // minimum i maksimum klienta
        QCOMPARE(WindowGeometry::resizeTarget({ 800, 600 }, { -500, 0 }, WindowGeometry::Right, QSize(400, 300), QSize(1000, 0), minimum), QSize(400, 600));
        QCOMPARE(WindowGeometry::resizeTarget({ 800, 600 }, { 500, 0 }, WindowGeometry::Right, QSize(400, 300), QSize(1000, 0), minimum), QSize(1000, 600));
        // limit (np. obszar roboczy)
        QCOMPARE(WindowGeometry::resizeTarget({ 800, 600 }, { 5000, 5000 }, WindowGeometry::Right | WindowGeometry::Bottom, none, none, minimum, QSizeF(1920, 1120)), QSize(1920, 1120));
        QVERIFY(!WindowGeometry::resizable(QSize(300, 200), QSize(300, 200)));
        QVERIFY(WindowGeometry::resizable(QSize(300, 200), QSize(0, 0)));
        QVERIFY(WindowGeometry::resizable(QSize(), QSize()));
    }

    void anchored()
    {
        const QRectF start(100, 100, 800, 600);
        // lewa krawędź: prawa zostaje w miejscu (900)
        QCOMPARE(WindowGeometry::anchoredPosition(start, { 850, 600 }, WindowGeometry::Left), QPointF(50, 100));
        // górna: dolna (700) w miejscu
        QCOMPARE(WindowGeometry::anchoredPosition(start, { 800, 650 }, WindowGeometry::Top), QPointF(100, 50));
        // prawa/dolna: lewy górny róg w miejscu
        QCOMPARE(WindowGeometry::anchoredPosition(start, { 900, 700 }, WindowGeometry::Right | WindowGeometry::Bottom), QPointF(100, 100));
    }

    void unsnap()
    {
        // kursor w 3/4 szerokości zmaksymalizowanego paska → 3/4 szerokości okna normalnego
        QCOMPARE(WindowGeometry::unsnapOffset({ 1440, 10 }, QRectF(0, 0, 1920, 1152), 800, 32), QPointF(600, 10));
        // kursor nisko (okno z własną dekoracją) – przesunięcie ograniczone do paska
        QCOMPARE(WindowGeometry::unsnapOffset({ 960, 400 }, QRectF(0, 0, 1920, 1152), 800, 32), QPointF(400, 32));
    }

    void popupSimple()
    {
        // menu pod przyciskiem: kotwica dół-lewo, grawitacja dół-prawo
        const QRect r = WindowGeometry::popupGeometry(QRect(10, 0, 80, 30), Qt::BottomEdge | Qt::LeftEdge,
                                                      Qt::BottomEdge | Qt::RightEdge, QPoint(), QSize(200, 300), 0, 0, 0,
                                                      QRect(0, 0, 1000, 800));
        QCOMPARE(r, QRect(10, 30, 200, 300));
        // podpowiedź na środku kotwicy (brak krawędzi)
        QCOMPARE(WindowGeometry::popupGeometry(QRect(100, 100, 40, 20), 0, 0, QPoint(), QSize(60, 20), 0, 0, 0, QRect()),
                 QRect(90, 100, 60, 20));
    }

    void popupFlip()
    {
        // menu przy dolnej krawędzi ekranu – odbicie w górę
        const QRect r = WindowGeometry::popupGeometry(QRect(10, 700, 80, 30), Qt::BottomEdge | Qt::LeftEdge,
                                                      Qt::BottomEdge | Qt::RightEdge, QPoint(), QSize(200, 300),
                                                      Qt::Vertical, 0, 0, QRect(0, 0, 1000, 800));
        QCOMPARE(r, QRect(10, 400, 200, 300));
        // podmenu przy prawej krawędzi – na lewo od menu
        const QRect s = WindowGeometry::popupGeometry(QRect(800, 100, 180, 24), Qt::TopEdge | Qt::RightEdge,
                                                      Qt::BottomEdge | Qt::RightEdge, QPoint(), QSize(200, 300),
                                                      Qt::Horizontal | Qt::Vertical, 0, 0, QRect(0, 0, 1000, 800));
        QCOMPARE(s, QRect(600, 100, 200, 300));
    }

    void popupSlideResize()
    {
        // nie mieści się po odbiciu ani bez – przesunięcie do krawędzi
        const QRect r = WindowGeometry::popupGeometry(QRect(950, 10, 20, 20), Qt::BottomEdge | Qt::LeftEdge,
                                                      Qt::BottomEdge | Qt::RightEdge, QPoint(), QSize(200, 100),
                                                      0, Qt::Horizontal, 0, QRect(0, 0, 1000, 800));
        QCOMPARE(r, QRect(800, 30, 200, 100));
        // za wysokie menu – zmniejszenie do dostępnej wysokości
        const QRect t = WindowGeometry::popupGeometry(QRect(10, 100, 20, 20), Qt::BottomEdge | Qt::LeftEdge,
                                                      Qt::BottomEdge | Qt::RightEdge, QPoint(), QSize(200, 1000),
                                                      0, 0, Qt::Vertical, QRect(0, 0, 1000, 800));
        QCOMPARE(t, QRect(10, 120, 200, 680));
        // bez dozwolonych poprawek – położenie bez ograniczeń (klient tak chciał)
        const QRect u = WindowGeometry::popupGeometry(QRect(950, 10, 20, 20), Qt::BottomEdge | Qt::LeftEdge,
                                                      Qt::BottomEdge | Qt::RightEdge, QPoint(), QSize(200, 100),
                                                      0, 0, 0, QRect(0, 0, 1000, 800));
        QCOMPARE(u, QRect(950, 30, 200, 100));
    }
};

QTEST_GUILESS_MAIN(TestWindowGeometry)
#include "tst_windowgeometry.moc"
