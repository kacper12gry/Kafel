#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>

// Przetrwanie awarii Kafla. Sesję pilnuje kafel-guard (src/guard/main.cpp): trzyma gniazdo Wayland i po awarii uruchamia Kafla
// ponownie. Tu jest strona Kafla: gniazdo od strażnika i stan potrzebny następcy – czy ekran był zablokowany, okna i procesy.
// Stan leży w $XDG_RUNTIME_DIR (pamięć, tylko dla właściciela) i znika razem z sesją.
class Recovery : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool guarded READ guarded CONSTANT)          // awarię naprawi strażnik
    Q_PROPERTY(bool active READ active CONSTANT)            // ten Kafel wstał po awarii poprzedniego
    Q_PROPERTY(bool relaunch READ relaunch CONSTANT)        // wolno uruchomić zamknięte programy (nie po powtórzonej awarii)
    Q_PROPERTY(bool wasLocked READ wasLocked CONSTANT)
public:
    explicit Recovery(QObject *parent = nullptr);

    // Na samym początku main: przejmuje zmienne i deskryptory od strażnika (programy ich nie dziedziczą)
    static void init();
    static bool guarded();
    static bool active();
    static qint64 previousPid();                            // Kafel, który padł (0 – zwykły start)
    static QString socketName();                            // „” bez strażnika
    // Koniec sesji się zaczął: od teraz strażnik nie wznawia Kafla
    static void ending();

    bool relaunch() const;
    // Stan nieczytelny liczy się jak zablokowany: lepiej zapytać o hasło, niż pokazać cudzy pulpit
    bool wasLocked() const { return m_wasLocked; }
    Q_INVOKABLE QVariantMap saved() const { return m_saved; }

    // układ okien (qml/WindowRestore.qml); zapis chwilę później, seria zmian raz
    Q_INVOKABLE void update(const QVariantMap &layout);
    void setLocked(bool locked);                            // zapis od razu

    // Proces rozpoznajemy po PID i chwili startu – sam PID mógł już dostać ktoś inny
    Q_INVOKABLE static double startTime(qint64 pid);        // 0 = nie działa
    Q_INVOKABLE static bool alive(qint64 pid, double start) { return start > 0 && startTime(pid) == start; }

    // procesy uruchomione przez Kafla: [{pid, start, autostart}] (Launcher), zapisywane razem z oknami
    std::function<QVariantList()> processes;

public slots:
    void processesChanged();

private:
    void write();
    QVariantMap m_saved;            // stan po poprzedniku
    QVariantMap m_layout;
    QVariantList m_processes;
    QTimer m_timer, m_refresh;
    bool m_locked = false;
    bool m_wasLocked = false;
};
