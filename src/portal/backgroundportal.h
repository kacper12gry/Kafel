#pragma once

// Programy z Flatpaka działające bez okna: org.freedesktop.impl.portal.Background na obiekcie portalu Kafla.
// Kafel mówi portalowi, które programy mają okna, a portal pyta przez Kafla, czy program bez okna może działać dalej
// (powiadomienie, qml/BackgroundApps.qml). Odpowiedź zapamiętuje portal; zmienia się ją w Ustawieniach → Programy z Flatpaka.
//
// Programowi z zapisaną odmową portal po zamknięciu okna wysyła SIGKILL, więc pomyłka w tę stronę kosztuje utratę danych.
// Gdy nie da się ustalić, czy okno należy do programu (X11, chwila po starcie Kafla), zgłaszamy, że okno ma.

#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

class BackgroundPortal : public QObject
{
    Q_OBJECT
public:
    enum State { Background = 0, Running = 1, Active = 2 };           // wartości z opisu portalu
    enum Answer { Forbid = 0, Allow = 1, Once = 2 };
    Q_ENUM(Answer)
    explicit BackgroundPortal(QObject *dbusHost, QObject *parent = nullptr);

    // Połączenia (WaylandClient) wszystkich otwartych okien; active – numer aktywnego na liście albo -1
    Q_INVOKABLE void setWindows(const QVariantList &clients, int active);
    Q_INVOKABLE void answer(const QString &handle, Answer result);

    QVariantMap states() const;
    void ask(const QString &handle, const QString &app, const QString &name, const QDBusMessage &message);

    static QString flatpakFromCgroup(const QString &cgroup);          // „…/app-flatpak-org.x.Y-123.scope” → org.x.Y
    static bool mayUseX11(const QString &instanceInfo);               // plik info działającego programu z Flatpaka

signals:
    void asked(const QString &handle, const QString &app, const QString &name);
    void withdrawn(const QString &handle);                            // pytanie nieaktualne – schować powiadomienie
    void statesChanged();

private:
    void changed();

    struct Question { QString app; QDBusMessage message; };
    QHash<QString, Question> m_questions;                             // ścieżka żądania → pytanie bez odpowiedzi
    QHash<QString, State> m_open;                                     // programy z oknem
    QHash<QString, qint64> m_closed;                                  // zamknęły ostatnie okno: chwila (m_clock)
    bool m_x11 = false;                                               // jest okno X11 – nie wiadomo czyje
    qint64 m_grace, m_startup;
    QElapsedTimer m_clock;
    QTimer m_later;
};

class BackgroundAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Background")
public:
    BackgroundAdaptor(QObject *host, BackgroundPortal *portal);

public slots:
    QVariantMap GetAppState();
    uint NotifyBackground(const QDBusObjectPath &handle, const QString &app_id, const QString &name, const QDBusMessage &message,
                          QVariantMap &results);
    bool EnableAutostart(const QString &app_id, bool enable, const QStringList &commandline, uint flags);

signals:
    void RunningApplicationsChanged();

private:
    BackgroundPortal *m_portal;
};

// org.freedesktop.impl.portal.Request na ścieżce pytania – Close je wycofuje
class BackgroundRequestAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    BackgroundRequestAdaptor(QObject *host, BackgroundPortal *portal, const QString &handle)
        : QDBusAbstractAdaptor(host), m_portal(portal), m_handle(handle) {}

public slots:
    void Close() { m_portal->answer(m_handle, BackgroundPortal::Once); }

private:
    BackgroundPortal *m_portal;
    QString m_handle;
};
