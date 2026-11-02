#include "sessionevents.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

SessionEvents::SessionEvents(QObject *parent) : QObject(parent)
{
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return;
    bus.connect(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("PrepareForSleep"),
                this, SLOT(onPrepareForSleep(bool)));

    // sygnał Lock/Unlock dotyczy konkretnej sesji – znajdujemy ścieżkę po XDG_SESSION_ID
    const QString id = qEnvironmentVariable("XDG_SESSION_ID");
    if (id.isEmpty()) return;
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                                              QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("GetSession"));
    msg << id;
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QDBusObjectPath> r = *w;
        if (r.isError()) return;
        auto bus = QDBusConnection::systemBus();
        const QString path = r.value().path();
        bus.connect(QStringLiteral("org.freedesktop.login1"), path, QStringLiteral("org.freedesktop.login1.Session"),
                    QStringLiteral("Lock"), this, SIGNAL(lockRequested()));
        bus.connect(QStringLiteral("org.freedesktop.login1"), path, QStringLiteral("org.freedesktop.login1.Session"),
                    QStringLiteral("Unlock"), this, SIGNAL(unlockRequested()));
    });
}

void SessionEvents::onPrepareForSleep(bool start)
{
    if (start) emit aboutToSleep();
}
