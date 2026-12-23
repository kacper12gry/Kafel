#pragma once

// Skróty działające, gdy program jest w tle („naciśnij i mów” w Discordzie, sceny w OBS):
// org.freedesktop.impl.portal.GlobalShortcuts (wersja 2) na obiekcie portalu Kafla.
// Program podaje listę działań z propozycjami klawiszy, a o klawiszach decyduje użytkownik w oknie Kafla
// (ShortcutAsk.qml). Zgoda jest zapamiętana (Shortcuts::programs) – przy następnym uruchomieniu bez pytania; zmienia
// się ją w Ustawieniach. Klawisze są zajęte tylko wtedy, gdy program z otwartą sesją portalu działa.
// Za ekranem blokady i przy oknie hasła skróty milczą, a trzymany kończy się od razu (mikrofon nie zostaje włączony).

#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QVariantMap>

class GlobalShortcutsAdaptor;
class KeyFilter;
class PortalSessionAdaptor;
class QDBusServiceWatcher;
class Shortcuts;

struct PortalShortcut {
    QString id;
    QVariantMap props;                                    // description, preferred_trigger; w odpowiedzi trigger_description
};
using PortalShortcutList = QList<PortalShortcut>;
Q_DECLARE_METATYPE(PortalShortcut)

class GlobalShortcutsPortal : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool asking READ asking NOTIFY askingChanged)
    Q_PROPERTY(QString app READ app NOTIFY askingChanged)             // app_id pytającego (bywa pusty)
    Q_PROPERTY(QVariantList items READ items NOTIFY askingChanged)    // [{ id, description, combo, key }]; key = działanie w Shortcuts
    Q_PROPERTY(bool blocked READ blocked WRITE setBlocked NOTIFY blockedChanged)
public:
    static constexpr int MaxPerProgram = 40;
    GlobalShortcutsPortal(Shortcuts *shortcuts, KeyFilter *keys, QObject *dbusHost, QObject *parent = nullptr);
    ~GlobalShortcutsPortal() override;

    bool asking() const { return !m_queue.isEmpty(); }
    QString app() const { return m_queue.isEmpty() ? QString() : m_queue.first().app; }
    QVariantList items() const { return m_items; }
    bool blocked() const { return m_blocked; }
    void setBlocked(bool b);
    // Odpowiedź z okna: klawisze w kolejności items ("" = bez skrótu)
    Q_INVOKABLE void answer(bool ok, const QStringList &combos = {});

    // z D-Bus
    uint createSession(const QString &path, const QString &app, const QString &client);
    void bind(const QString &path, const PortalShortcutList &wanted, const QDBusMessage &message);
    PortalShortcutList list(const QString &path) const;
    void configure(const QString &path);
    void closeSession(const QString &path);

signals:
    void askingChanged();
    void blockedChanged();

private:
    struct Session {
        QString app, client;
        QObject *host = nullptr;
        QStringList bound;                                // id skrótów
        PortalShortcutList sent;                          // ostatnio podane programowi
        QSet<QString> down;
        bool used = false;                                // BindShortcuts już było
    };
    struct Ask {
        QString path, app;
        QVariantList wanted;                              // [{ id, description, preferred }]
        QDBusMessage message;                             // pusta: ConfigureShortcuts
    };
    bool wants(const QString &action) const;
    void key(const QString &action, bool down);
    void release(const QString &path, Session &s);
    void prepare();                                       // items dla pierwszego pytania
    void changed();
    PortalShortcutList describe(const QString &app, const QStringList &ids) const;
    void reply(const QDBusMessage &message, uint response, const PortalShortcutList &list = {});

    Shortcuts *m_shortcuts;
    KeyFilter *m_keys;
    GlobalShortcutsAdaptor *m_adaptor;
    QDBusServiceWatcher *m_watcher;
    QHash<QString, Session> m_sessions;                   // ścieżka sesji → sesja
    QList<Ask> m_queue;
    QVariantList m_items;
    bool m_blocked = false;
};

class GlobalShortcutsAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.GlobalShortcuts")
    Q_PROPERTY(uint version READ version)
public:
    GlobalShortcutsAdaptor(QObject *host, GlobalShortcutsPortal *portal) : QDBusAbstractAdaptor(host), m_portal(portal) {}
    uint version() const { return 2; }

public slots:
    uint CreateSession(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id,
                       const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);
    uint BindShortcuts(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const PortalShortcutList &shortcuts,
                       const QString &parent_window, const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);
    uint ListShortcuts(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, QVariantMap &results);
    void ConfigureShortcuts(const QDBusObjectPath &session_handle, const QString &parent_window, const QVariantMap &options);

signals:
    void Activated(const QDBusObjectPath &session_handle, const QString &shortcut_id, qulonglong timestamp, const QVariantMap &options);
    void Deactivated(const QDBusObjectPath &session_handle, const QString &shortcut_id, qulonglong timestamp, const QVariantMap &options);
    void ShortcutsChanged(const QDBusObjectPath &session_handle, const PortalShortcutList &shortcuts);

private:
    GlobalShortcutsPortal *m_portal;
};
