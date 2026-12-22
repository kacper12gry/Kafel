#pragma once

// Światło nocne: cieplejsze barwy ekranu (mniej niebieskiego) – krzywe gamma karty graficznej ustawiane przez
// Kafla w trybie KMS (sam steruje kartą, bez wlr-gamma-control i zewnętrznych programów).
//
// Tryby (Ustawienia → Wyświetlacz): wyłączone, według harmonogramu (np. 21:00–7:00, z 20-minutowym płynnym
// przejściem na początku i na końcu) albo zawsze. Przełącznik w zasobniku włącza/wyłącza je od razu – do
// najbliższej zmiany w harmonogramie. Przy przejściu na inną konsolę barwy wracają do neutralnych.

#include <QElapsedTimer>
#include <QObject>
#include <QTime>
#include <QTimer>

#include <functional>

class SystemConfig;

class NightLight : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)   // karta pozwala zmieniać barwy
    Q_PROPERTY(bool active READ active NOTIFY changed)                  // barwy teraz cieplejsze (lub w trakcie)
    Q_PROPERTY(bool wanted READ wanted NOTIFY changed)                  // docelowo włączone (stan przełącznika)
    Q_PROPERTY(int temperature READ temperature NOTIFY changed)         // bieżąca temperatura barwowa (K)
public:
    static constexpr int kNeutral = 6500;
    static constexpr int kRampMinutes = 20;

    explicit NightLight(SystemConfig *config, QObject *parent = nullptr);

    // Sprzęt: true = przynajmniej jedno wyjście przyjęło krzywe (r, g, b – mnożniki 0..1)
    void setApplier(std::function<bool(double, double, double)> apply) { m_apply = std::move(apply); reapply(); }
    void reapply();          // np. po powrocie na konsolę Kafla
    void neutral();          // barwy neutralne (wyjście na inną konsolę, koniec sesji) bez zmiany stanu

    bool available() const { return m_available; }
    bool active() const { return m_current < kNeutral - 1; }
    bool wanted() const;
    int temperature() const { return qRound(m_current); }
    Q_INVOKABLE void toggle();

    // --- obliczenia (testy: tests/tst_nightlight.cpp) ---
    // Udział światła nocnego 0..1 w chwili now dla okna [from, to) (przez północ, gdy to <= from), z przejściem
    static double scheduleFactor(QTime now, QTime from, QTime to, int rampMinutes = kRampMinutes);
    // Mnożniki kanałów dla temperatury barwowej (6500 K = 1, 1, 1)
    static void whitePoint(int kelvin, double *r, double *g, double *b);
    void update();           // co minutę i po zmianie ustawień: cel z harmonogramu/przełącznika

signals:
    void changed();
    void availableChanged();

private:
    void step();             // płynne przejście do celu
    double scheduled() const;
    void push();

    SystemConfig *m_config;
    std::function<bool(double, double, double)> m_apply;
    QTimer m_minute, m_anim;
    double m_current = kNeutral, m_from = kNeutral, m_target = kNeutral;
    QElapsedTimer m_animClock;
    int m_animMs = 0;
    int m_override = 0;      // przełącznik: 1 = wł., -1 = wył., 0 = harmonogram
    bool m_overrideSchedState = false;   // stan harmonogramu, przy którym ustawiono przełącznik
    bool m_available = false;
    int m_lastApplied = -1;
};
