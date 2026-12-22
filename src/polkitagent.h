#pragma once

#include <QByteArray>
#include <QDBusContext>
#include <QList>
#include <QMap>
#include <QObject>
#include <QVariantMap>

#include <functional>

class QSocketNotifier;

// Tożsamość z polkit (sa{sv}): „unix-user” {uid} albo „unix-group” {gid}
struct PolkitIdentity { QString kind; QVariantMap details; };
using PolkitIdentityList = QList<PolkitIdentity>;
using PolkitDetails = QMap<QString, QString>;
Q_DECLARE_METATYPE(PolkitIdentity)
Q_DECLARE_METATYPE(PolkitIdentityList)
Q_DECLARE_METATYPE(PolkitDetails)

// Rozmowa z pomocnikiem polkit (polkit-agent-helper-1), który jako root sprawdza hasło przez PAM i sam zgłasza
// wynik do polkitd – Kafel tylko przekazuje pytania i odpowiedzi. Pomocnik: gniazdo systemd (nowszy polkit)
// albo program setuid. Protokół: my – ciasteczko (na gnieździe najpierw nazwa użytkownika), potem odpowiedzi;
// on – wiersze PAM_PROMPT_ECHO_OFF/ON, PAM_ERROR_MSG, PAM_TEXT_INFO, na końcu SUCCESS albo FAILURE.
class PolkitHelper : public QObject
{
    Q_OBJECT
public:
    explicit PolkitHelper(QObject *parent = nullptr) : QObject(parent) {}
    ~PolkitHelper() override;
    bool start(const QString &user, const QString &cookie);
    void answer(const QString &text);
    static QString path();                      // program setuid ("" = brak)
    static bool available();
    static QString socketPath;                  // testy podstawiają własne
    static QString programPath;
    static QString unescape(const QByteArray &text);     // tekst PAM po g_strescape

signals:
    void prompt(const QString &text, bool echo);
    void info(const QString &text, bool error);
    void finished(bool ok);

private:
    void readLines();
    void done(bool ok);
    bool write(QByteArray data);
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QByteArray m_buffer;
};

// Agent uwierzytelniania polkit: programy proszą o prawa administratora, a Kafel pokazuje okno z hasłem
// (qml/AuthDialog.qml). Własna implementacja org.freedesktop.PolicyKit1.AuthenticationAgent.
class PolkitAgent : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)          // np. „Wymagane jest uwierzytelnienie, aby…”
    Q_PROPERTY(QString actionId READ actionId NOTIFY changed)
    Q_PROPERTY(QString program READ program NOTIFY changed)          // kto prosi (z /proc)
    Q_PROPERTY(QString command READ command NOTIFY changed)          // pkexec: całe polecenie
    Q_PROPERTY(QVariantList users READ users NOTIFY changed)         // [{ id: uid, label }] – czyim hasłem można potwierdzić
    Q_PROPERTY(int user READ user NOTIFY changed)
    Q_PROPERTY(QString prompt READ prompt NOTIFY changed)            // "" = nie czekamy na wpisanie
    Q_PROPERTY(bool echo READ echo NOTIFY changed)
    Q_PROPERTY(QString info READ info NOTIFY changed)                // np. „Przyłóż palec do czytnika”
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)                   // odpowiedź wysłana, PAM sprawdza
    Q_PROPERTY(bool canRetry READ canRetry NOTIFY changed)           // nieudane bez pytania o hasło – ponów ręcznie
public:
    using Done = std::function<void(bool cancelled)>;
    explicit PolkitAgent(QObject *parent = nullptr);

    void registerAgent();                       // w tle; brak pomocnika albo odmowa -> unavailable()
    // Prośba o potwierdzenie; done wołane raz: po sukcesie, anulowaniu albo wyczerpaniu prób
    void begin(const QString &actionId, const QString &message, const PolkitDetails &details, const QString &cookie,
               const PolkitIdentityList &identities, const Done &done);
    bool cancelCookie(const QString &cookie);   // polkitd: prośba nieaktualna
    void cancelAll();
    QString authority() const { return m_authority; }

    bool active() const { return !m_queue.isEmpty(); }
    QString message() const { return active() ? m_queue.first().message : QString(); }
    QString actionId() const { return active() ? m_queue.first().actionId : QString(); }
    QString program() const { return active() ? m_queue.first().program : QString(); }
    QString command() const { return active() ? m_queue.first().command : QString(); }
    QVariantList users() const { return active() ? m_queue.first().users : QVariantList(); }
    int user() const { return m_user; }
    QString prompt() const { return m_prompt; }
    bool echo() const { return m_echo; }
    QString info() const { return m_info; }
    QString error() const { return m_error; }
    bool busy() const { return m_busy; }
    bool canRetry() const { return m_canRetry; }

    Q_INVOKABLE void submit(const QString &text);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void selectUser(int uid);
    Q_INVOKABLE void retry();

    // Konta z listy polkit (grupy rozwinięte); pierwszy = domyślny: własne konto, inny administrator, na końcu root
    static QVariantList usersFor(const PolkitIdentityList &identities, uint self);

signals:
    void changed();
    void rejected();                            // złe hasło (potrząśnięcie polem)
    void unavailable(const QString &reason);

private:
    struct Request { QString actionId, message, program, command, cookie; QVariantList users; Done done; };
    void startFirst();
    void startHelper();
    void stopHelper();
    void helperFinished(bool ok);
    void finish(bool cancelled);

    QList<Request> m_queue;
    PolkitHelper *m_helper = nullptr;
    QString m_authority;                        // unikatowa nazwa polkitd na magistrali
    int m_user = -1, m_attempts = 0;
    QString m_prompt, m_info, m_error;
    bool m_echo = false, m_busy = false, m_canRetry = false, m_answered = false, m_watching = false, m_registering = false;
};

// Obiekt na magistrali systemowej – przyjmuje wywołania tylko od polkitd
class PolkitAgentObject : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PolicyKit1.AuthenticationAgent")
public:
    explicit PolkitAgentObject(PolkitAgent *agent) : QObject(agent), m_agent(agent) {}
public slots:
    void BeginAuthentication(const QString &action_id, const QString &message, const QString &icon_name, const PolkitDetails &details,
                             const QString &cookie, const PolkitIdentityList &identities);
    void CancelAuthentication(const QString &cookie);
private:
    bool fromAuthority();
    PolkitAgent *m_agent;
};
