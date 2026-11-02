#pragma once

#include <QObject>

// Zdarzenia sesji z logind: loginctl lock-session (Lock) oraz uśpienie (PrepareForSleep).
class SessionEvents : public QObject
{
    Q_OBJECT
public:
    explicit SessionEvents(QObject *parent = nullptr);

signals:
    void lockRequested();
    void unlockRequested();
    void aboutToSleep();

private slots:
    void onPrepareForSleep(bool start);
};
