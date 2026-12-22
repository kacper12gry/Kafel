#pragma once

#include <QDBusUnixFileDescriptor>
#include <QHash>
#include <QObject>
#include <QTimer>

class QQuickWindow;

// Zdarzenia sesji z logind: loginctl lock-session (Lock) oraz uśpienie (PrepareForSleep).
// Kafel trzyma w logind blokadę „delay” na uśpienie: komputer zasypia dopiero, gdy ekran blokady jest już na
// monitorze – po wybudzeniu nie mignie pulpit. logind i tak czeka najwyżej InhibitDelayMaxSec (domyślnie 5 s).
class SessionEvents : public QObject
{
    Q_OBJECT
public:
    explicit SessionEvents(QObject *parent = nullptr);
    // Odpowiedź powłoki na aboutToSleep: waitForFrame – ekran właśnie zablokowany, poczekaj na jego klatki
    Q_INVOKABLE void sleepReady(bool waitForFrame);

signals:
    void lockRequested();
    void unlockRequested();
    void aboutToSleep();
    void resumed();

private slots:
    void onPrepareForSleep(bool start);

private:
    void takeSleepDelay();
    void releaseSleepDelay(const char *why);
    void stopWatchingFrames();

    QDBusUnixFileDescriptor m_delay;                    // otwarty deskryptor = uśpienie czeka
    bool m_sleeping = false;
    QTimer m_giveUp;                                    // ekran nie rysuje (inna konsola) – nie wstrzymujemy dłużej
    QHash<QQuickWindow *, int> m_frames;                // okno -> ile klatek jeszcze
    QList<QMetaObject::Connection> m_frameConns;
};
