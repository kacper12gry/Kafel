#pragma once

// Długie operacje programów KDE (kopiowanie w Dolphinie, pobieranie, wypakowywanie w Arku): serwer zadań org.kde.JobViewServerV2.
// Gdy działa, program nie otwiera własnego okienka z postępem – dlatego Kafel pokazuje wszystko: postęp, wstrzymanie,
// anulowanie, błąd i koniec (qml/Jobs.qml, qml/JobCard.qml) oraz postęp na ikonie paska zadań (qml/TaskItems.qml).

#include <QDBusAbstractAdaptor>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

class JobViewAdaptor;

class JobViews : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QList<int> ids READ ids NOTIFY idsChanged)
    // numer → { app, title, subject, target, info, progress (0–1, -1 = nieznany), done, total, speed (bajty), files, totalFiles,
    //           paused, canCancel, canPause, cancelling }
    Q_PROPERTY(QVariantMap items READ items NOTIFY changed)
public:
    explicit JobViews(QObject *parent = nullptr);
    QList<int> ids() const { return m_jobs.keys(); }
    QVariantMap items() const;

    Q_INVOKABLE void cancel(int id);
    Q_INVOKABLE void setPaused(int id, bool on);

    // z D-Bus (adaptory); owner – połączenie programu, tylko ono zmienia swoje zadania
    QDBusObjectPath request(const QString &app, int capabilities, const QVariantMap &hints, const QDBusMessage &message);
    void update(int id, const QString &owner, const QVariantMap &properties);
    void terminate(int id, const QString &owner, uint error, const QString &text);

signals:
    void idsChanged();
    void changed();
    void added(int id);
    void removed(int id);
    // job – jak w items; seconds – jak długo trwało; silent – program prosił, żeby nie ogłaszać końca
    void finished(const QVariantMap &job, int seconds, bool silent);
    void failed(const QVariantMap &job, const QString &error);
    void interrupted(const QVariantList &jobs);                         // program zakończył się w trakcie tych zadań

private:
    struct Job {
        QString owner, app;
        int capabilities = 0;
        QVariantMap values;
        bool silent = false, cancelling = false;
        QElapsedTimer age;
        QObject *host = nullptr;
        JobViewAdaptor *view = nullptr;
    };
    static void take(Job &job, const QVariantMap &properties);
    static QVariantMap describe(const Job &job);
    void remove(int id);
    void forget(int id);                                     // bez ogłaszania zmiany
    void ownerGone(const QString &service);

    QMap<int, Job> m_jobs;
    int m_last = 0;
    QDBusServiceWatcher m_watcher;
    QTimer m_notify;                                         // program wysyła zmiany w każdym obiegu swojej pętli
};

// org.kde.JobViewServerV2 na /JobViewServer
class JobServerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.JobViewServerV2")
public:
    JobServerAdaptor(QObject *host, JobViews *jobs) : QDBusAbstractAdaptor(host), m_jobs(jobs) {}
public slots:
    QDBusObjectPath requestView(const QString &desktopEntry, int capabilities, const QVariantMap &hints, const QDBusMessage &message)
    { return m_jobs->request(desktopEntry, capabilities, hints, message); }
private:
    JobViews *m_jobs;
};

// org.kde.kuiserver na tym samym obiekcie: KIO pyta, czy ma mimo to pokazać własne okienko
class KUiServerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kuiserver")
public:
    explicit KUiServerAdaptor(QObject *host) : QDBusAbstractAdaptor(host) {}
public slots:
    bool requiresJobTracker() { return false; }
    void registerService(const QString &, const QString &) {}
    void emitJobUrlsChanged() {}
signals:
    void requiresJobTrackerChanged(bool requires_);
};

// org.kde.JobViewV3 – jedno zadanie
class JobViewAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.JobViewV3")
public:
    JobViewAdaptor(QObject *host, JobViews *jobs, int id) : QDBusAbstractAdaptor(host), m_jobs(jobs), m_id(id) {}
public slots:
    Q_NOREPLY void update(const QVariantMap &properties, const QDBusMessage &message) { m_jobs->update(m_id, message.service(), properties); }
    Q_NOREPLY void terminate(uint errorCode, const QString &errorMessage, const QVariantMap &, const QDBusMessage &message)
    { m_jobs->terminate(m_id, message.service(), errorCode, errorMessage); }
signals:
    void suspendRequested();
    void resumeRequested();
    void cancelRequested();
private:
    JobViews *m_jobs;
    int m_id;
};
