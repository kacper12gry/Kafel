#pragma once

#include <QObject>
#include <QTimer>

// Stan systemu dla zasobnika na pasku zadań: bateria (sysfs), sieć (nmcli).
class SysStatus : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool hasBattery READ hasBattery NOTIFY batteryChanged)
    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY batteryChanged)
    Q_PROPERTY(bool charging READ charging NOTIFY batteryChanged)
    Q_PROPERTY(bool discharging READ discharging NOTIFY batteryChanged)   // na baterii (≠ !charging: próg ładowania, nieznany stan)
    // szacowany czas pracy na baterii albo do pełna; -1 / pusty = nie wiadomo (tuż po zmianie zasilania, brak danych sterownika)
    Q_PROPERTY(int batteryMinutes READ batteryMinutes NOTIFY batteryChanged)
    Q_PROPERTY(QString batteryTime READ batteryTime NOTIFY batteryChanged)      // „3 godz. 20 min”
    Q_PROPERTY(bool hasBrightness READ hasBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(double brightness READ brightness NOTIFY brightnessChanged)   // 0..1
    Q_PROPERTY(QString networkKind READ networkKind NOTIFY networkChanged)   // wifi | ethernet | none
    Q_PROPERTY(QString networkName READ networkName NOTIFY networkChanged)

public:
    explicit SysStatus(QObject *parent = nullptr);

    bool hasBattery() const { return m_hasBattery; }
    int batteryPercent() const { return m_battery; }
    bool charging() const { return m_charging; }
    bool discharging() const { return m_discharging; }
    int batteryMinutes() const { return m_minutes; }
    QString batteryTime() const;
    bool hasBrightness() const { return !m_blDir.isEmpty(); }
    double brightness() const { return m_brightness; }
    QString networkKind() const { return m_netKind; }
    QString networkName() const { return m_netName; }

    Q_INVOKABLE void setBrightness(double v);   // przez logind (bez uprawnień roota)
    Q_INVOKABLE void refresh();

signals:
    void batteryChanged();
    void networkChanged();
    void brightnessChanged();

private:
    void readBattery();
    int estimateMinutes(double amount, double rate, bool stateChanged);
    void readNetwork();
    void readBrightness();
    void runTool(const QString &program, const QStringList &args, std::function<void(const QString &)> done);

    QTimer m_slow;
    bool m_hasBattery = false, m_charging = false, m_discharging = false;
    int m_battery = 0, m_minutes = -1;
    int m_rateSamples = 0;
    double m_rate = 0;              // uśredniony pobór (µW albo µA)
    QString m_blDir, m_blName;
    int m_blMax = 0;
    double m_brightness = 0;
    QString m_netKind = QStringLiteral("none"), m_netName;
};
