#include "nightlight.h"
#include "sysconfig.h"

#include <QDateTime>
#include <cmath>

namespace {
constexpr int kToggleMs = 1500;      // przełącznik w zasobniku
constexpr int kStepMs = 2000;        // zmiana ustawień, kolejny krok harmonogramu
}

NightLight::NightLight(SystemConfig *config, QObject *parent) : QObject(parent), m_config(config)
{
    m_minute.setInterval(30 * 1000);
    connect(&m_minute, &QTimer::timeout, this, &NightLight::update);
    m_minute.start();
    m_anim.setInterval(33);
    connect(&m_anim, &QTimer::timeout, this, &NightLight::step);
    if (m_config)
        connect(m_config, &SystemConfig::nightLightChanged, this, [this] { m_override = 0; update(); });
    // start sesji: od razu właściwa barwa (bez przejścia od neutralnej)
    const double factor = scheduled();
    const int temp = m_config ? m_config->nightTemperature() : 3500;
    m_current = m_target = kNeutral - factor * (kNeutral - temp);
}

double NightLight::scheduleFactor(QTime now, QTime from, QTime to, int rampMinutes)
{
    if (!now.isValid() || !from.isValid() || !to.isValid() || from == to)
        return 0;
    constexpr int day = 24 * 60;
    const int n = now.hour() * 60 + now.minute(), f = from.hour() * 60 + from.minute(), t = to.hour() * 60 + to.minute();
    const int length = (t - f + day) % day;                    // długość okna (przez północ)
    const int since = (n - f + day) % day;                     // minuty od początku okna
    if (since >= length)
        return 0;
    const int ramp = qMax(1, qMin(rampMinutes, length / 2));
    const double sec = now.second() / 60.0;
    const double in = (since + sec) / ramp, out = (length - since - sec) / ramp;
    return qBound(0.0, qMin(in, out), 1.0);
}

void NightLight::whitePoint(int kelvin, double *r, double *g, double *b)
{
    // Przybliżenie promieniowania ciała doskonale czarnego (T. Helland), znormalizowane do 6500 K
    auto rgb = [](double k, double *cr, double *cg, double *cb) {
        const double t = k / 100.0;
        *cr = t <= 66 ? 255 : 329.698727446 * std::pow(t - 60, -0.1332047592);
        *cg = t <= 66 ? 99.4708025861 * std::log(t) - 161.1195681661 : 288.1221695283 * std::pow(t - 60, -0.0755148492);
        *cb = t >= 66 ? 255 : (t <= 19 ? 0 : 138.5177312231 * std::log(t - 10) - 305.0447927307);
    };
    double nr, ng, nb, cr, cg, cb;
    rgb(kNeutral, &nr, &ng, &nb);
    rgb(qBound(1000, kelvin, kNeutral), &cr, &cg, &cb);
    *r = qBound(0.0, cr / nr, 1.0);
    *g = qBound(0.0, cg / ng, 1.0);
    *b = qBound(0.0, cb / nb, 1.0);
}

double NightLight::scheduled() const
{
    if (!m_config)
        return 0;
    const QString mode = m_config->nightMode();
    if (mode == QLatin1String("always"))
        return 1;
    if (mode != QLatin1String("schedule"))
        return 0;
    return scheduleFactor(QTime::currentTime(), QTime::fromString(m_config->nightFrom(), QStringLiteral("HH:mm")),
                          QTime::fromString(m_config->nightTo(), QStringLiteral("HH:mm")));
}

bool NightLight::wanted() const
{
    return m_override ? m_override > 0 : scheduled() > 0.5;
}

void NightLight::toggle()
{
    const bool on = !wanted();
    m_override = on ? 1 : -1;
    m_overrideSchedState = scheduled() > 0.5;
    update();
    m_animMs = kToggleMs;
}

void NightLight::update()
{
    // przełącznik obowiązuje do najbliższej zmiany w harmonogramie
    if (m_override && (scheduled() > 0.5) != m_overrideSchedState)
        m_override = 0;
    const double factor = m_override ? (m_override > 0 ? 1.0 : 0.0) : scheduled();
    const int temp = m_config ? m_config->nightTemperature() : 3500;
    const double target = kNeutral - factor * (kNeutral - temp);
    if (std::abs(target - m_current) < 1) {
        m_target = target;
        emit changed();
        return;
    }
    m_from = m_current;
    m_target = target;
    m_animMs = kStepMs;
    m_animClock.start();
    m_anim.start();
    emit changed();
}

void NightLight::step()
{
    const double p = m_animMs > 0 ? qMin(1.0, m_animClock.elapsed() / double(m_animMs)) : 1.0;
    const double eased = p * p * (3 - 2 * p);
    m_current = m_from + (m_target - m_from) * eased;
    if (p >= 1) {
        m_current = m_target;
        m_anim.stop();
    }
    push();
    emit changed();
}

void NightLight::push()
{
    const int k = qRound(m_current);
    if (k == m_lastApplied || !m_apply)
        return;
    double r, g, b;
    whitePoint(k, &r, &g, &b);
    const bool ok = m_apply(r, g, b);
    m_lastApplied = ok ? k : -1;
    if (ok != m_available) {
        m_available = ok;
        emit availableChanged();
    }
    static int logged = -1;
    if (ok && (k == m_target || logged < 0) && logged != k) {
        logged = k;
        qInfo("kafel: światło nocne: %d K", k);
    }
}

void NightLight::reapply()
{
    m_lastApplied = -1;
    push();
}

void NightLight::neutral()
{
    if (m_apply)
        m_apply(1, 1, 1);
    m_lastApplied = -1;
}
