#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QList>
#include <QObject>

class SystemConfig;

// Położenie: GeoClue pyta agenta pulpitu, czy program może poznać położenie. Bez agenta nie dostaje go nikt, a gdy agent
// jest, pyta tylko o programy w piaskownicy – zwykłym daje od razu. Dlatego całość jest domyślnie wyłączona (MaxAccuracyLevel 0).
// Wyłącznik i zapamiętane odpowiedzi są w system.json ("location"). Programy z Flatpaka pyta portal, więc jego przepuszczamy.
class LocationAgent : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)                  // pytanie na ekranie
    Q_PROPERTY(QString app READ app NOTIFY changed)                     // identyfikator podany przez program
    Q_PROPERTY(bool inUse READ inUse NOTIFY inUseChanged)               // ktoś właśnie śledzi położenie
    Q_PROPERTY(QString lastApp READ lastApp NOTIFY inUseChanged)
public:
    explicit LocationAgent(SystemConfig *config, QObject *parent = nullptr);

    void start();
    bool active() const { return !m_queue.isEmpty(); }
    QString app() const { return m_queue.isEmpty() ? QString() : m_queue.first().app; }
    bool inUse() const { return m_inUse; }
    QString lastApp() const { return m_lastApp; }
    Q_INVOKABLE void answer(bool allow);

    enum Decision { Deny, Allow, Ask };
    static Decision decide(bool enabled, const QVariantMap &apps, const QString &app);

signals:
    void changed();
    void inUseChanged();

private slots:
    void onOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void onProperties(const QString &interface, const QVariantMap &values, const QStringList &invalidated);

private:
    friend class LocationAgentObject;
    struct Request { QString app; uint level; QDBusMessage message; };
    void registerNow();
    void setInUse(bool on);
    void enabledChanged();
    static void reply(const Request &r, bool allow);

    SystemConfig *m_config;
    QString m_owner, m_lastApp;
    QList<Request> m_queue;
    bool m_inUse = false, m_started = false, m_enabled = false;
};

class LocationAgentObject : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.GeoClue2.Agent")
    Q_PROPERTY(uint MaxAccuracyLevel READ level)
public:
    explicit LocationAgentObject(LocationAgent *a) : QObject(a), m_agent(a) {}
    uint level() const;
public slots:
    bool AuthorizeApp(const QString &desktop_id, uint req_accuracy_level, uint &allowed_accuracy_level);
private:
    LocationAgent *m_agent;
};
