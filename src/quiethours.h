#pragma once

#include <QObject>
#include <QTime>
#include <QTimer>

class SystemConfig;

// „Nie przeszkadzaj” według godzin. O wyznaczonej porze przestawia ten sam przełącznik, co użytkownik (zasobnik, skrót,
// Ustawienia) – ręczna zmiana obowiązuje więc do najbliższego początku albo końca, a Ustawienia pokazują stan faktyczny.
class QuietHours : public QObject
{
    Q_OBJECT
public:
    explicit QuietHours(SystemConfig *config, QObject *parent = nullptr);
    // now w oknie [from, to), także przez północ; równe godziny = puste okno
    static bool inside(QTime now, QTime from, QTime to);

private:
    void check();

    SystemConfig *m_config;
    QTimer m_timer;
    QString m_hours;            // ustawienie, dla którego zapamiętano m_inside; "" = wyłączone
    bool m_inside = false;
};
