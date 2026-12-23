#include "screenrotation.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>

namespace {
const QString Service = QStringLiteral("net.hadess.SensorProxy"), Path = QStringLiteral("/net/hadess/SensorProxy");
const QString Properties = QStringLiteral("org.freedesktop.DBus.Properties");

QDBusPendingCall getProperty(const QString &name)
{
    QDBusMessage m = QDBusMessage::createMethodCall(Service, Path, Properties, QStringLiteral("Get"));
    m << Service << name;
    return QDBusConnection::systemBus().asyncCall(m);
}
}

ScreenRotation::ScreenRotation(QObject *parent) : QObject(parent)
{
    // przechylenie w drodze do innego położenia nie obraca obrazu po kolei przez wszystkie
    m_settle.setSingleShot(true);
    m_settle.setInterval(350);
    connect(&m_settle, &QTimer::timeout, this, &ScreenRotation::apply);
}

int ScreenRotation::fromSensor(const QString &o)
{
    if (o == QLatin1String("normal")) return 0;
    if (o == QLatin1String("right-up")) return 90;
    if (o == QLatin1String("bottom-up")) return 180;
    if (o == QLatin1String("left-up")) return 270;
    return -1;
}

int ScreenRotation::normalized(int degrees)
{
    const int d = ((degrees % 360) + 360) % 360;
    return d % 90 ? 0 : d;
}

void ScreenRotation::start(const QString &panel, Apply apply)
{
    m_panel = panel;
    m_apply = std::move(apply);
    for (auto it = m_saved.cbegin(); it != m_saved.cend(); ++it) m_applied.insert(it.key(), it.value());      // tak ekrany wstały
    if (panel.isEmpty()) return;
    auto bus = QDBusConnection::systemBus();
    auto *watcher = new QDBusServiceWatcher(Service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] { m_sensor = m_claimed = false; m_reading = -1; emit changed(); });
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] { m_claimed = false; lookForSensor(); });
    bus.connect(Service, Path, Properties, QStringLiteral("PropertiesChanged"), this, SLOT(sensorChanged(QString, QVariantMap, QStringList)));
    lookForSensor();
}

void ScreenRotation::lookForSensor()
{
    auto *w = new QDBusPendingCallWatcher(getProperty(QStringLiteral("HasAccelerometer")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        const QDBusPendingReply<QDBusVariant> r = *w;
        w->deleteLater();
        m_sensor = !r.isError() && r.value().variant().toBool();
        if (m_sensor) qInfo("kafel: czujnik położenia – ekran %s może obracać się sam", qPrintable(m_panel));
        update();
    });
}

void ScreenRotation::sensorChanged(const QString &, const QVariantMap &values, const QStringList &)
{
    if (values.contains(QStringLiteral("HasAccelerometer"))) lookForSensor();
    if (const int r = fromSensor(values.value(QStringLiteral("AccelerometerOrientation")).toString()); r >= 0 && m_claimed) {
        m_reading = r;
        if (automatic()) m_settle.start();
    }
}

void ScreenRotation::read()
{
    auto *w = new QDBusPendingCallWatcher(getProperty(QStringLiteral("AccelerometerOrientation")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        const QDBusPendingReply<QDBusVariant> r = *w;
        w->deleteLater();
        if (const int v = r.isError() ? -1 : fromSensor(r.value().variant().toString()); v >= 0) m_reading = v;
        apply();
    });
}

void ScreenRotation::update()
{
    const bool need = automatic();
    if (need != m_claimed) {
        m_claimed = need;
        const QDBusMessage call = QDBusMessage::createMethodCall(Service, Path, Service,
                                      need ? QStringLiteral("ClaimAccelerometer") : QStringLiteral("ReleaseAccelerometer"));
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, need] {
            const QDBusPendingReply<> r = *w;
            w->deleteLater();
            if (r.isError()) qWarning("kafel: czujnik położenia: %s", qPrintable(r.error().message()));
            else if (need) read();
        });
        if (!need) m_reading = -1;                 // następnym razem od nowa, nie od położenia sprzed godziny
    }
    apply();
    emit changed();
}

void ScreenRotation::setSaved(const QVariantMap &rotations, const QString &mode)
{
    m_saved.clear();
    for (auto it = rotations.cbegin(); it != rotations.cend(); ++it) m_saved.insert(it.key(), normalized(it.value().toInt()));
    m_mode = mode;
    update();
}

void ScreenRotation::setTablet(bool on)
{
    if (on == m_tablet) return;
    m_tablet = on;
    if (!on) m_locked = false;                     // blokada dotyczy tego złożenia
    update();
}

void ScreenRotation::setLocked(bool on)
{
    if (on == m_locked) return;
    m_held = rotationOf(m_panel);
    m_locked = on;
    apply();
    emit changed();
}

int ScreenRotation::rotationOf(const QString &screen) const
{
    if (screen == m_panel && automatic()) {
        if (m_locked) return m_held;
        if (m_reading >= 0) return m_reading;
    }
    return m_saved.value(screen, 0);
}

void ScreenRotation::apply()
{
    if (!m_apply) return;
    QMap<QString, int> want = m_saved;
    if (!m_panel.isEmpty()) want.insert(m_panel, rotationOf(m_panel));
    for (auto it = m_applied.cbegin(); it != m_applied.cend(); ++it)
        if (!want.contains(it.key())) want.insert(it.key(), 0);
    if (want == m_applied) return;
    m_applied = want;
    m_apply(want);
}
