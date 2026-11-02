#pragma once

#include <QObject>
#include <QTimer>

// Stan systemu dla zasobnika na pasku zadań: bateria (sysfs), głośność (wpctl), sieć (nmcli).
class SysStatus : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool hasBattery READ hasBattery NOTIFY batteryChanged)
    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY batteryChanged)
    Q_PROPERTY(bool charging READ charging NOTIFY batteryChanged)
    Q_PROPERTY(bool hasVolume READ hasVolume NOTIFY volumeChanged)
    Q_PROPERTY(double volume READ volume NOTIFY volumeChanged)      // 0..1
    Q_PROPERTY(bool muted READ muted NOTIFY volumeChanged)
    Q_PROPERTY(QString networkKind READ networkKind NOTIFY networkChanged)   // wifi | ethernet | none
    Q_PROPERTY(QString networkName READ networkName NOTIFY networkChanged)

public:
    explicit SysStatus(QObject *parent = nullptr);

    bool hasBattery() const { return m_hasBattery; }
    int batteryPercent() const { return m_battery; }
    bool charging() const { return m_charging; }
    bool hasVolume() const { return m_hasVolume; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    QString networkKind() const { return m_netKind; }
    QString networkName() const { return m_netName; }

    Q_INVOKABLE void setVolume(double v);
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void refresh();

signals:
    void batteryChanged();
    void volumeChanged();
    void networkChanged();

private:
    void readBattery();
    void readVolume();
    void readNetwork();
    void runTool(const QString &program, const QStringList &args, std::function<void(const QString &)> done);

    QTimer m_fast, m_slow;
    bool m_hasBattery = false, m_charging = false;
    int m_battery = 0;
    bool m_hasVolume = false, m_muted = false;
    double m_volume = 0;
    QString m_netKind = QStringLiteral("none"), m_netName;
};
