#pragma once

// Obrót ekranów: zapisany w Ustawieniach (na stałe, każdy ekran osobno) i automatyczny z czujnika położenia
// (iio-sensor-proxy, net.hadess.SensorProxy) dla wbudowanego panelu – domyślnie tylko w trybie tabletu, bo złożony
// laptop się obraca, a otwarty stoi. Tu decyzja, który ekran jak; samo obracanie robi tryb KMS (Kms::setRotations).
// Obrót w stopniach zgodnie z ruchem wskazówek: 90 = góra obrazu przy prawej krawędzi panelu.

#include <QMap>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>

class ScreenRotation : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)      // jest czujnik i panel, który może się obracać
    Q_PROPERTY(bool automatic READ automatic NOTIFY changed)      // czujnik teraz decyduje (albo decydowałby bez blokady)
    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY changed)      // „nie obracaj” z zasobnika, do końca sesji
public:
    using Apply = std::function<void(const QMap<QString, int> &)>;
    explicit ScreenRotation(QObject *parent = nullptr);
    void start(const QString &panel, Apply apply);                // panel = nazwa ekranu wbudowanego ("" = brak)

    static int fromSensor(const QString &orientation);            // "left-up" → 270…; -1 = nieznane (leży płasko)
    static int normalized(int degrees);                           // 0, 90, 180, 270

    bool available() const { return m_sensor && !m_panel.isEmpty(); }
    bool automatic() const { return available() && (m_mode == QLatin1String("always") || (m_mode == QLatin1String("tablet") && m_tablet)); }
    bool locked() const { return m_locked; }
    void setLocked(bool on);
    void setSaved(const QVariantMap &rotations, const QString &mode);     // mode: tablet | always | off
    void setTablet(bool on);
    int rotationOf(const QString &screen) const;

signals:
    void changed();

private slots:
    void sensorChanged(const QString &interface, const QVariantMap &values, const QStringList &invalid);

private:
    void lookForSensor();
    void read();
    void update();                 // zgłoszenie czujnika według potrzeby (działa tylko, gdy ktoś go używa) i obrót
    void apply();

    Apply m_apply;
    QString m_panel, m_mode = QStringLiteral("tablet");
    QMap<QString, int> m_saved, m_applied;
    bool m_sensor = false, m_claimed = false, m_tablet = false, m_locked = false;
    int m_reading = -1;            // ostatnie znane położenie; -1 = jeszcze żadne
    int m_held = 0;                // obrót w chwili blokady
    QTimer m_settle;
};
