#include "sessionevents.h"
#include "translator.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QQuickWindow>

SessionEvents::SessionEvents(QObject *parent) : QObject(parent)
{
    m_giveUp.setSingleShot(true);
    m_giveUp.setInterval(2000);
    connect(&m_giveUp, &QTimer::timeout, this, [this] { releaseSleepDelay("ekran nie narysował blokady w 2 s"); });    // bez tłumaczenia

    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return;
    takeSleepDelay();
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
    m_sleeping = start;
    if (!start) {                       // wybudzenie: nowa blokada na następne uśpienie
        stopWatchingFrames();
        m_giveUp.stop();
        if (!m_delay.isValid()) takeSleepDelay();
        emit resumed();
        return;
    }
    m_giveUp.start();
    emit aboutToSleep();                // powłoka blokuje ekran i odpowiada sleepReady()
}

void SessionEvents::takeSleepDelay()
{
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                                              QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("Inhibit"));
    msg << QStringLiteral("sleep") << QStringLiteral("Kafel") << tl("Blokada ekranu przed uśpieniem")
        << QStringLiteral("delay");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QDBusUnixFileDescriptor> r = *w;
        if (r.isError()) {
            qWarning("kafel: brak blokady uśpienia w logind: %s", qPrintable(r.error().message()));
            return;
        }
        if (!m_sleeping) m_delay = r.value();       // za późno (już zasypia) – deskryptor zamyka się sam
    });
}

void SessionEvents::releaseSleepDelay(const char *why)
{
    stopWatchingFrames();
    m_giveUp.stop();
    if (!m_delay.isValid()) return;
    qInfo("kafel: uśpienie dozwolone – %s", why);
    m_delay = QDBusUnixFileDescriptor();
}

void SessionEvents::stopWatchingFrames()
{
    for (const auto &c : std::as_const(m_frameConns)) disconnect(c);
    m_frameConns.clear();
    m_frames.clear();
}

void SessionEvents::sleepReady(bool waitForFrame)
{
    if (!m_sleeping) return;
    if (!waitForFrame) { releaseSleepDelay("bez blokady ekranu"); return; }
    stopWatchingFrames();
    // Trzy zamiany buforów na każdym ekranie: pierwsza może być klatką sprzed blokady, druga ma już blokadę,
    // trzecia rusza dopiero, gdy druga weszła na monitor (page flip). Ekran wygaszony nie ma widocznych okien.
    const auto windows = QGuiApplication::allWindows();
    for (QWindow *win : windows) {
        auto *q = qobject_cast<QQuickWindow *>(win);
        if (!q || !q->isVisible() || !q->isExposed()) continue;
        m_frames.insert(q, 3);
        // sygnał z wątku renderującego – obsługa kolejką w głównym
        m_frameConns << connect(q, &QQuickWindow::frameSwapped, this, [this, q] {
            auto it = m_frames.find(q);
            if (it == m_frames.end()) return;
            if (--it.value() > 0) { q->update(); return; }
            m_frames.erase(it);
            if (m_frames.isEmpty()) releaseSleepDelay("ekran blokady widoczny");
        }, Qt::QueuedConnection);
        m_frameConns << connect(q, &QObject::destroyed, this, [this, q] {
            if (m_frames.remove(q) && m_frames.isEmpty()) releaseSleepDelay("ekran odłączony");    // bez tłumaczenia
        });
        q->update();
    }
    if (m_frames.isEmpty()) releaseSleepDelay("ekran wygaszony");
}
