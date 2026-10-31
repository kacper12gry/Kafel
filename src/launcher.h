#pragma once

#include <QObject>

class AppModel;

// Uruchamianie aplikacji jako klientów kompozytora oraz akcje sesji.
class Launcher : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString socketName READ socketName CONSTANT)
    Q_PROPERTY(QString keyboardLayout READ keyboardLayout CONSTANT)
    Q_PROPERTY(bool nested READ nested CONSTANT)

public:
    explicit Launcher(AppModel *apps, QObject *parent = nullptr);

    QString socketName() const { return m_socketName; }
    QString keyboardLayout() const;
    bool nested() const;

    Q_INVOKABLE bool launch(const QString &desktopId);
    Q_INVOKABLE bool run(const QString &commandLine);
    // "logout" | "suspend" | "reboot" | "poweroff"
    Q_INVOKABLE void power(const QString &action);

private:
    bool start(const QString &program, const QStringList &args);
    static QString pickSocketName();

    AppModel *m_apps;
    QString m_socketName;
};
