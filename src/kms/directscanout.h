#pragma once

// Bezpośrednie wyświetlanie pełnego ekranu: gdy najwyższą rzeczą na ekranie jest nieprzezroczysta powierzchnia
// programu w rozmiarze panelu (wideo, gra), karta wyświetla jej bufor dmabuf, a Kafel nie rysuje sceny. Mniej pracy
// GPU i pamięci, więc mniejsze zużycie baterii.
//
// Podział pracy: tu (wątek GUI) decyzja przed każdą klatką okna, w ekranie KMS (kmsplugin.cpp, wątek rysowania) page
// flip. Obraz w innym rozmiarze i wideo YUV skaluje i przelicza płaszczyzna karty (na czarnym tle). Pętla klatek Qt zostaje – scena jest tylko pusta (contentItem przezroczysty), a zamiast niej na ekran idzie
// bufor programu – więc wywołania frame, wp_presentation i kolejki klatek działają bez zmian. Cokolwiek nad oknem
// (dymek, menu, pasek), przechwytywanie obrazu, obrót ekranu albo odmowa karty = zwykłe składanie.
// KAFEL_NO_SCANOUT=1 wyłącza, KAFEL_SCANOUT_DEBUG=1 wypisuje, co przeszkadza.

#include "scanout.h"

#include <QHash>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QtWaylandCompositor/QWaylandBufferRef>

class QQuickItem;
class QQuickWindow;
class QWaylandQuickItem;
class QWaylandSurface;

class DirectScanout : public QObject
{
    Q_OBJECT
public:
    explicit DirectScanout(QQuickWindow *window);

    // Zrzut okna (grabWindow) rysuje scenę od razu, bez naszej decyzji przed klatką
    static void compose(QQuickWindow *window);

private:
    enum Mode { Compose, Direct, Repeat };
    QWaylandQuickItem *candidate();                       // powierzchnia, którą można wyświetlić wprost
    bool fits(QWaylandQuickItem *item, Kms::ScanoutPlace *place, quint64 *key, QString *why) const;
    bool black(QQuickItem *item);                         // tło obok filmu naprawdę czarne
    void decide();                                        // wątek GUI, przed klatką
    void latch();                                         // wątek rysowania, GUI czeka: bufor tej klatki
    void show(bool direct);
    void flipped(quint64 serial);
    void refused(quint64 key, int error);
    void retry();
    void note(const QString &why);

    QQuickWindow *m_window;
    QPointer<QWaylandQuickItem> m_item;                   // wyświetlana wprost
    QWaylandQuickItem *m_last = nullptr;                  // tylko do porównania
    int m_stable = 0;                                     // ile klatek z rzędu ta sama powierzchnia się nadaje
    bool m_direct = false;
    quint64 m_serial = 0;
    struct Held { quint64 serial; QWaylandBufferRef buffer; };
    QList<Held> m_held;                                   // bufory na ekranie i w drodze – program ich nie dostaje
    QMutex m_lock;
    QSet<quint64> m_refused;                              // format, modyfikator i ułożenie, których karta nie przyjęła
    quint64 m_lastKey = 0;
    bool m_lastCustom = false;
    QString m_lastWhat;                                   // do dziennika
    int m_backoff = 5000;                                 // skalowanie: odmowa bywa chwilowa (kursor na ekranie)
    QPointer<QWaylandSurface> m_ground;                   // ostatnio sprawdzone tło
    QMetaObject::Connection m_groundWatch;
    bool m_groundKnown = false, m_groundDirty = false, m_groundBlack = false;
    QString m_note;
};
