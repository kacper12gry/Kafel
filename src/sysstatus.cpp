#include "sysstatus.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>

#include <functional>

static QString readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

SysStatus::SysStatus(QObject *parent) : QObject(parent)
{
    m_slow.setInterval(15000);    // bateria, sieć
    if (qEnvironmentVariableIsSet("KAFEL_TEST_POWER_SUPPLY")) m_slow.setInterval(300);
    connect(&m_slow, &QTimer::timeout, this, [this] { readBattery(); readNetwork(); readBrightness(); });
    m_slow.start();
    refresh();
}

void SysStatus::readBrightness()
{
    if (m_blDir.isEmpty()) {
        const auto devs = QDir(QStringLiteral("/sys/class/backlight")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        if (devs.isEmpty()) return;
        m_blName = devs.first();
        m_blDir = QStringLiteral("/sys/class/backlight/") + m_blName;
        m_blMax = readFile(m_blDir + QStringLiteral("/max_brightness")).toInt();
        if (m_blMax <= 0) { m_blDir.clear(); return; }
        emit brightnessChanged();
    }
    const double b = double(readFile(m_blDir + QStringLiteral("/brightness")).toInt()) / m_blMax;
    if (qAbs(b - m_brightness) > 0.002) { m_brightness = b; emit brightnessChanged(); }
}

void SysStatus::setBrightness(double v)
{
    if (m_blDir.isEmpty()) return;
    v = qBound(0.02, v, 1.0);     // nie wygaszamy ekranu całkowicie
    m_brightness = v;
    emit brightnessChanged();
    auto m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"),
                                            QStringLiteral("/org/freedesktop/login1/session/auto"),
                                            QStringLiteral("org.freedesktop.login1.Session"), QStringLiteral("SetBrightness"));
    m << QStringLiteral("backlight") << m_blName << uint(qRound(v * m_blMax));
    QDBusConnection::systemBus().asyncCall(m);
}

void SysStatus::refresh()
{
    readBrightness();
    readBattery();
    readNetwork();
}

void SysStatus::runTool(const QString &program, const QStringList &args, std::function<void(const QString &)> done)
{
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus) {
        done(code == 0 ? QString::fromUtf8(p->readAllStandardOutput()) : QString());
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) { done(QString()); p->deleteLater(); }
    });
    p->start(program, args);
}

// Wszystkie baterie laptopa razem (ThinkPady mają dwie: jedna pusta nie znaczy, że komputer zaraz zgaśnie).
void SysStatus::readBattery()
{
    static const QString root = qEnvironmentVariable("KAFEL_TEST_POWER_SUPPLY", QStringLiteral("/sys/class/power_supply"));
    int count = 0, full = 0, percents = 0;
    double now = 0, max = 0;
    bool charging = false, discharging = false, sameUnit = true;
    QString unit;
    const auto supplies = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &n : supplies) {
        const QString base = root + QLatin1Char('/') + n;
        if (readFile(base + QStringLiteral("/type")) != QLatin1String("Battery")
            || readFile(base + QStringLiteral("/scope")) == QLatin1String("Device")
            || readFile(base + QStringLiteral("/present")) == QLatin1String("0"))
            continue;
        bool ok = false;
        const int pct = readFile(base + QStringLiteral("/capacity")).toInt(&ok);
        // chwilowy błąd odczytu (np. zaraz po wybudzeniu) to nie 0% – zostaje poprzedni stan
        if (!ok) return;
        ++count;
        percents += qBound(0, pct, 100);
        const QString st = readFile(base + QStringLiteral("/status"));
        if (st == QLatin1String("Charging")) charging = true;
        else if (st == QLatin1String("Discharging")) discharging = true;
        else if (st == QLatin1String("Full")) ++full;
        // pojemność w µWh albo µAh – sumować wolno tylko w tej samej jednostce
        const QString u = QFile::exists(base + QStringLiteral("/energy_full")) ? QStringLiteral("energy") : QStringLiteral("charge");
        const double m = readFile(base + QLatin1Char('/') + u + QStringLiteral("_full")).toDouble();
        if (m <= 0 || (!unit.isEmpty() && unit != u)) sameUnit = false;
        unit = u;
        max += m;
        now += readFile(base + QLatin1Char('/') + u + QStringLiteral("_now")).toDouble();
    }
    const bool has = count > 0;
    // jedna bateria: liczba od sterownika (ta sama co w innych programach)
    const int pct = count > 1 && sameUnit ? qBound(0, qRound(100 * now / max), 100) : has ? percents / count : 0;
    if (discharging) charging = false;
    else if (has && full == count) charging = true;
    if (has != m_hasBattery || pct != m_battery || charging != m_charging || discharging != m_discharging) {
        m_hasBattery = has; m_battery = pct; m_charging = charging; m_discharging = discharging;
        emit batteryChanged();
    }
}

void SysStatus::readNetwork()
{
    runTool(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("TYPE,STATE,CONNECTION"),
                                       QStringLiteral("device") },
            [this](const QString &out) {
        QString kind = QStringLiteral("none"), name;
        for (const QString &line : out.split(QLatin1Char('\n'))) {
            const QString type = line.section(QLatin1Char(':'), 0, 0), state = line.section(QLatin1Char(':'), 1, 1);
            if (state != QLatin1String("connected")) continue;
            // nazwa jest ostatnia; nmcli -t poprzedza w niej dwukropek i ukośnik ukośnikiem
            static const QRegularExpression escaped(QStringLiteral("\\\\(.)"));
            const QString connection = line.section(QLatin1Char(':'), 2).replace(escaped, QStringLiteral("\\1"));
            if (type == QLatin1String("wifi")) { kind = type; name = connection; break; }
            if (type == QLatin1String("ethernet") && kind == QLatin1String("none")) { kind = type; name = connection; }
        }
        if (kind != m_netKind || name != m_netName) {
            m_netKind = kind; m_netName = name;
            emit networkChanged();
        }
    });
}
