#pragma once

#include <QMutex>
#include <QObject>

class AppModel;

// Uruchamianie aplikacji jako klientów kompozytora oraz akcje sesji.
class Launcher : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString socketName READ socketName CONSTANT)
    Q_PROPERTY(QString keyboardLayout READ keyboardLayout CONSTANT)
    Q_PROPERTY(bool nested READ nested CONSTANT)
    Q_PROPERTY(bool session READ session CONSTANT)

public:
    explicit Launcher(AppModel *apps, QObject *parent = nullptr);

    QString socketName() const { return m_socketName; }
    QString keyboardLayout() const;
    bool nested() const;
    bool session() const;

    // Tryb sesji: eksport zmiennych do D-Bus/systemd, agent polkit, autostart XDG.
    Q_INVOKABLE void startSession();

    Q_INVOKABLE bool launch(const QString &desktopId);
    Q_INVOKABLE bool run(const QString &commandLine);
    // Ścieżka nowego zrzutu ekranu: ~/Obrazy/Zrzuty ekranu/Zrzut ekranu RRRR-MM-DD GG-MM-SS.png (tworzy katalog)
    Q_INVOKABLE QString screenshotPath() const;
    // Zakończenie programu klienta (SIGKILL) – tylko własne procesy użytkownika, nigdy Kafel ani PID 1
    Q_INVOKABLE bool killPid(qint64 pid);
    // Pamięć rezydentna procesu w bajtach (0, gdy nieznana)
    Q_INVOKABLE qint64 processMemory(qint64 pid) const;
    Q_INVOKABLE QString environment(const QString &name) const { return qEnvironmentVariable(qPrintable(name)); }
    // "logout" | "suspend" | "reboot" | "poweroff"
    Q_INVOKABLE void power(const QString &action);
    // SIGTERM do procesów uruchomionych przez Kafel (wylogowanie / koniec sesji)
    void terminateChildren();
    QList<qint64> childPids() const;   // bezpieczne wątkowo

private:
    void runAutostart();
    bool start(const QString &program, const QStringList &args);
    static QString pickSocketName();

    AppModel *m_apps;
    QString m_socketName;
    mutable QMutex m_childrenMutex;
    QList<qint64> m_children;   // procesy uruchomione przez Kafel – kończone przy wylogowaniu
};
