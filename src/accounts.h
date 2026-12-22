#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include <functional>

// Konta komputera: AccountsService (nazwa, obraz, typ, nowe konto), własne hasło (PasswordChange) i przełączanie
// użytkowników (inne sesje w logind, ekran logowania menedżera SDDM/LightDM/GDM). O hasło administratora pyta polkit.
// W Kaflu – obraz i nazwa na ekranie blokady i Start; w Ustawieniach – strona Użytkownicy.
class Accounts : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)          // AccountsService odpowiada
    Q_PROPERTY(bool known READ known NOTIFY changed)                  // pierwsza odpowiedź (albo błąd) już jest
    // [{ uid, name, realName, title, admin, me, locked, icon (adres pliku), loggedIn, session }]; własne konto pierwsze
    Q_PROPERTY(QVariantList users READ users NOTIFY changed)
    Q_PROPERTY(QVariantMap me READ me NOTIFY changed)                 // także bez AccountsService (nazwa z systemu)
    Q_PROPERTY(int admins READ admins NOTIFY changed)
    Q_PROPERTY(bool canGreet READ canGreet NOTIFY changed)            // menedżer logowania pokaże ekran logowania
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool hasWallet READ hasWallet CONSTANT)                // portfel KDE ma własne hasło – samo się nie zmieni
public:
    explicit Accounts(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool known() const { return m_known; }
    QVariantList users() const;
    QVariantMap me() const;
    int admins() const;
    bool canGreet() const { return !m_greeter.isEmpty(); }
    bool busy() const { return m_busy; }
    bool hasWallet() const;

    // Zmiany kończą się sygnałem finished(op, ok, komunikat); jedna naraz
    Q_INVOKABLE void setRealName(qlonglong uid, const QString &name);
    Q_INVOKABLE void setIcon(qlonglong uid, const QString &path);     // dowolny obraz; "" = bez obrazu
    Q_INVOKABLE void setAdmin(qlonglong uid, bool admin);
    Q_INVOKABLE void setPassword(qlonglong uid, const QString &password);       // cudze konto (administrator)
    Q_INVOKABLE void changeMyPassword(const QString &current, const QString &next);
    Q_INVOKABLE void create(const QString &name, const QString &realName, const QString &password, bool admin);
    Q_INVOKABLE void remove(qlonglong uid, bool withFiles);

    // Przełączenie na trwającą sesję innego użytkownika / na ekran logowania. Zablokowanie ekranu – przed wywołaniem.
    Q_INVOKABLE void switchTo(const QString &session);
    Q_INVOKABLE void greet();
    // Ustawienia: najpierw blokada przez org.freedesktop.ScreenSaver, przełączenie tylko, gdy się udała
    Q_INVOKABLE void lockAndSwitch(const QString &session);

    Q_INVOKABLE static QString suggestName(const QString &realName);
    Q_INVOKABLE QString nameProblem(const QString &name) const;       // "" = nazwa konta dobra
    Q_INVOKABLE static QString passwordProblem(const QString &password, const QString &again);
    static QString hashPassword(const QString &password);              // crypt(3) domyślnym algorytmem systemu; "" = błąd
    static QByteArray squarePng(const QString &path);                 // środek obrazu, najwyżej 512×512

signals:
    void changed();
    void busyChanged();
    void iconChanged();                 // obraz własnego konta zmieniony po starcie
    void finished(const QString &op, bool ok, const QString &message);

public slots:
    void refresh();

private slots:
    void onUserChanged(const QDBusMessage &m);

private:
    struct User { QString path, name, realName, icon; qlonglong uid = 0; bool admin = false, locked = false; };
    struct Session { QString id, user; qlonglong uid = 0; };
    QVariantMap describe(const User &u) const;
    void loadUser(const QString &path);
    void loadSessions();
    void notify();
    void findGreeter();
    void call(const QDBusMessage &m, const std::function<void(const QDBusMessage &)> &ok, const std::function<void(const QString &)> &fail);
    void change(const QString &op, const QString &path, const QString &method, const QVariantList &args,
                const std::function<void()> &then = {});
    void done(const QString &op, bool ok, const QString &message = {});
    QString pathOf(qlonglong uid) const;
    void setBusy(bool on);

    bool m_available = false, m_known = false, m_busy = false;
    QHash<QString, User> m_users;       // ścieżka obiektu -> konto
    QList<Session> m_sessions;          // inne sesje graficzne i tekstowe na tym stanowisku + zalogowani zdalnie
    QString m_greeter;                  // "dm" (SDDM, LightDM, Plasma Login), "gdm" albo ""
    QVariantList m_last;
    int m_sessionTurn = 0;
    QTimer m_refresh;
};
