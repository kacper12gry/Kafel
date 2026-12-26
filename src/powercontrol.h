#pragma once

#include <QDBusUnixFileDescriptor>
#include <QObject>
#include <QStringList>

#include <functional>

class QScreen;

// Zasilanie przez logind: co komputer potrafi (uśpienie, hibernacja), przyciski zasilania i uśpienia, pokrywa laptopa.
// W sesji Kafel trzyma w logind blokadę „block” na przyciski i pokrywę – wtedy to on decyduje, co robią (Ustawienia →
// Blokada i zasilanie). Blokada znika z Kaflem, a na innej konsoli nie działa: logind wraca do swoich zasad.
class PowerControl : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool canHibernate READ canHibernate NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool canSuspendThenHibernate READ canSuspendThenHibernate NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString hibernateProblem READ hibernateProblem NOTIFY capabilitiesChanged)   // dlaczego nie ma hibernacji
    Q_PROPERTY(bool hasLid READ hasLid CONSTANT)
    Q_PROPERTY(bool lidClosed READ lidClosed NOTIFY lidChanged)
    Q_PROPERTY(bool docked READ docked NOTIFY dockedChanged)       // działa monitor inny niż wbudowany
public:
    explicit PowerControl(QObject *parent = nullptr);
    ~PowerControl() override;
    static PowerControl *instance();            // nullptr, gdy nie utworzony (testy jednostkowe)

    bool canHibernate() const { return m_hibernate; }
    bool canSuspendThenHibernate() const { return m_suspendThenHibernate; }
    QString hibernateProblem() const { return m_problem; }
    bool hasLid() const { return m_hasLid; }
    bool lidClosed() const { return m_lidClosed; }
    bool docked() const { return m_docked; }

    void takeButtons(bool lid);                 // lid: stan pokrywy podaje wejście KMS, więc jej też pilnuje Kafel
    void setLidClosed(bool closed);             // KmsInput (libinput)
    void updateDocked();
    static void setScreenFilter(std::function<bool(const QScreen *)> used);     // ekran wyłączony w Ustawieniach się nie liczy
    Q_INVOKABLE void refresh();
    // Uśpienie po bezczynności: najpierw pytanie, czy nic go nie wstrzymuje (systemd-inhibit, aktualizacje…)
    Q_INVOKABLE void askIdleSleep();

    // „yes”, „challenge”… = da się; „na” = sprzęt albo system nie umie, „no” = zabronione
    static bool possible(const QString &answer);
    // Lista blokad logind („shutdown:sleep:handle-lid-switch”) wstrzymuje automatyczne uśpienie
    static bool holdsIdleSleep(const QString &blockInhibited);
    static bool internalOutput(const QString &name);
    // Powód braku hibernacji z /sys/kernel/security/lockdown, /sys/power/state, /proc/swaps i pamięci RAM (kB)
    static QString explain(const QByteArray &lockdown, const QByteArray &powerState, const QByteArray &swaps, qint64 ramKb);

signals:
    void capabilitiesChanged();
    void lidChanged();
    void dockedChanged();
    void idleSleepAllowed();

private:
    void ask(const QString &method, bool PowerControl::*field);

    bool m_hibernate = false, m_suspendThenHibernate = false, m_hasLid = false, m_lidClosed = false, m_docked = false;
    QString m_problem;
    QDBusUnixFileDescriptor m_buttons;
};
