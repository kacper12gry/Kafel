#include "quiethours.h"
#include "sysconfig.h"

QuietHours::QuietHours(SystemConfig *config, QObject *parent) : QObject(parent), m_config(config)
{
    m_timer.setInterval(10 * 1000);             // odpytywanie, nie jeden długi licznik: zegar może skoczyć, a komputer spać
    connect(&m_timer, &QTimer::timeout, this, &QuietHours::check);
    connect(m_config, &SystemConfig::notificationsChanged, this, &QuietHours::check);
    check();
}

bool QuietHours::inside(QTime now, QTime from, QTime to)
{
    if (!now.isValid() || !from.isValid() || !to.isValid() || from == to) return false;
    return from < to ? now >= from && now < to : now >= from || now < to;
}

void QuietHours::check()
{
    const QVariantMap c = m_config->notifications();
    const QString from = c.value(QStringLiteral("quietFrom")).toString(), to = c.value(QStringLiteral("quietTo")).toString();
    const QString hours = c.value(QStringLiteral("quietHours")).toBool() ? from + QLatin1Char('-') + to : QString();
    const QString format = QStringLiteral("HH:mm");
    const bool in = !hours.isEmpty() && inside(QTime::currentTime(), QTime::fromString(from, format), QTime::fromString(to, format));
    if (hours == m_hours && in == m_inside) return;
    const bool started = m_hours.isEmpty() && !hours.isEmpty(), was = m_inside;
    m_hours = hours;
    m_inside = in;
    hours.isEmpty() ? m_timer.stop() : m_timer.start();
    if (in == was && !started) return;          // inne godziny, a pora dalej ta sama
    qInfo("kafel: „Nie przeszkadzaj” według godzin: %s", in ? "włączone" : "wyłączone");
    m_config->setNotification(QStringLiteral("dnd"), in);
}
