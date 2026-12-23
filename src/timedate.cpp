#include "timedate.h"
#include "translator.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QLocale>
#include <QSocketNotifier>
#include <QTimeZone>

#include <algorithm>
#include <cerrno>
#include <ctime>
#include <functional>
#include <sys/timerfd.h>
#include <unistd.h>

namespace {
const QString kService = QStringLiteral("org.freedesktop.timedate1");
const QString kPath = QStringLiteral("/org/freedesktop/timedate1");
const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");

QDateTime parseLocal(const QString &date, const QString &time)
{
    const QDate d = QDate::fromString(date.trimmed(), QStringLiteral("d.M.yyyy"));
    const QTime t = QTime::fromString(time.trimmed(), QStringLiteral("H:mm"));
    // przed 2000 rokiem komputer nie sprawdzi certyfikatów, a za 2099 to na pewno pomyłka
    if (!d.isValid() || !t.isValid() || d.year() < 2000 || d.year() > 2099) return {};
    return QDateTime(d, t);
}

// Polskie nazwy: regiony i miasta, które po polsku nazywają się inaczej niż w bazie stref (inne języki: nazwy z bazy)
// bez tłumaczenia: początek
bool polish() { return QLocale().language() == QLocale::Polish; }
QString regionName(const QString &r)
{
    static const QHash<QString, QString> n {
        { "Europe", "Europa" }, { "America", "Ameryka" }, { "Asia", "Azja" }, { "Africa", "Afryka" }, { "Australia", "Australia" },
        { "Pacific", "Pacyfik" }, { "Atlantic", "Atlantyk" }, { "Indian", "Ocean Indyjski" }, { "Antarctica", "Antarktyda" },
        { "Arctic", "Arktyka" } };
    return polish() ? n.value(r, r) : r;
}
QString cityName(const QString &id)
{
    static const QHash<QString, QString> n {
        { "Europe/Warsaw", "Warszawa" }, { "Europe/London", "Londyn" }, { "Europe/Paris", "Paryż" }, { "Europe/Rome", "Rzym" },
        { "Europe/Vienna", "Wiedeń" }, { "Europe/Prague", "Praga" }, { "Europe/Kyiv", "Kijów" }, { "Europe/Kiev", "Kijów" },
        { "Europe/Moscow", "Moskwa" }, { "Europe/Vilnius", "Wilno" }, { "Europe/Riga", "Ryga" }, { "Europe/Brussels", "Bruksela" },
        { "Europe/Copenhagen", "Kopenhaga" }, { "Europe/Stockholm", "Sztokholm" }, { "Europe/Bucharest", "Bukareszt" },
        { "Europe/Athens", "Ateny" }, { "Europe/Lisbon", "Lizbona" }, { "Europe/Madrid", "Madryt" }, { "Europe/Budapest", "Budapeszt" },
        { "Europe/Belgrade", "Belgrad" }, { "Europe/Zurich", "Zurych" }, { "Europe/Bratislava", "Bratysława" },
        { "Europe/Ljubljana", "Lublana" }, { "Europe/Zagreb", "Zagrzeb" }, { "Europe/Istanbul", "Stambuł" }, { "Europe/Minsk", "Mińsk" },
        { "Europe/Chisinau", "Kiszyniów" }, { "Europe/Luxembourg", "Luksemburg" }, { "Europe/Vatican", "Watykan" },
        { "America/New_York", "Nowy Jork" }, { "America/Mexico_City", "Meksyk" }, { "America/Havana", "Hawana" },
        { "America/Sao_Paulo", "São Paulo" }, { "Asia/Tokyo", "Tokio" }, { "Asia/Shanghai", "Szanghaj" }, { "Asia/Singapore", "Singapur" },
        { "Asia/Seoul", "Seul" }, { "Asia/Hong_Kong", "Hongkong" }, { "Asia/Dubai", "Dubaj" }, { "Asia/Kolkata", "Kalkuta" },
        { "Asia/Jerusalem", "Jerozolima" }, { "Asia/Tehran", "Teheran" }, { "Asia/Baghdad", "Bagdad" }, { "Asia/Damascus", "Damaszek" },
        { "Asia/Riyadh", "Rijad" }, { "Asia/Tashkent", "Taszkent" }, { "Asia/Yerevan", "Erywań" }, { "Asia/Beirut", "Bejrut" },
        { "Asia/Nicosia", "Nikozja" }, { "Asia/Jakarta", "Dżakarta" }, { "Asia/Vladivostok", "Władywostok" },
        { "Africa/Cairo", "Kair" }, { "Africa/Algiers", "Algier" }, { "Africa/Tripoli", "Trypolis" }, { "Atlantic/Canary", "Wyspy Kanaryjskie" },
        { "Atlantic/Reykjavik", "Reykjavík" }, { "Atlantic/Madeira", "Madera" }, { "Atlantic/Azores", "Azory" } };
    const QString pl = polish() ? n.value(id) : QString();
    return pl.isEmpty() ? id.section('/', 1).replace('_', ' ').replace(QStringLiteral("/"), QStringLiteral(" / ")) : pl;
}
// bez tłumaczenia: koniec
}

// Wynik zawsze później, z pętli zdarzeń – także gdy magistrali nie ma i błąd jest od razu (watcher wtedy milczy)
static void whenDone(QDBusPendingCallWatcher *w, QObject *ctx, const std::function<void(QDBusPendingCallWatcher *)> &done)
{
    if (w->isFinished()) QMetaObject::invokeMethod(ctx, [w, done] { done(w); }, Qt::QueuedConnection);
    else QObject::connect(w, &QDBusPendingCallWatcher::finished, ctx, done);
}

TimeDate::TimeDate(QObject *parent) : QObject(parent)
{
    // Zmiana strefy (też z Plasmy, GNOME albo timedatectl): timedated najpierw podmienia /etc/localtime, potem wysyła sygnał
    QDBusConnection::systemBus().connect(kService, kPath, kProps, QStringLiteral("PropertiesChanged"), this,
                                         SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    // Skok zegara: jądro przerywa czekanie (ECANCELED), gdy ktoś ustawi czas – bez odpytywania
    m_timerFd = ::timerfd_create(CLOCK_REALTIME, TFD_CLOEXEC | TFD_NONBLOCK);
    if (m_timerFd < 0) return;
    armClock();
    m_clockNotifier = new QSocketNotifier(m_timerFd, QSocketNotifier::Read, this);
    connect(m_clockNotifier, &QSocketNotifier::activated, this, [this] {
        quint64 n = 0;
        const bool jumped = ::read(m_timerFd, &n, sizeof n) < 0 && errno == ECANCELED;
        armClock();
        if (jumped) emit clockChanged();
    });
}

TimeDate::~TimeDate()
{
    delete m_clockNotifier;
    if (m_timerFd >= 0) ::close(m_timerFd);
}

void TimeDate::armClock()
{
    itimerspec t {};
    t.it_value.tv_sec = ::time(nullptr) + 10LL * 365 * 24 * 3600;        // sam upływ czasu nas nie interesuje
    ::timerfd_settime(m_timerFd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &t, nullptr);
}

void TimeDate::onPropertiesChanged(const QString &iface, const QVariantMap &props, const QStringList &)
{
    if (iface != kService) return;
    apply(props);
    if (props.contains(QStringLiteral("Timezone"))) emit clockChanged();
}

void TimeDate::apply(const QVariantMap &p)
{
    m_timezone = p.value(QStringLiteral("Timezone"), m_timezone).toString();
    m_canNtp = p.value(QStringLiteral("CanNTP"), m_canNtp).toBool();
    m_ntp = p.value(QStringLiteral("NTP"), m_ntp).toBool();
    m_synchronized = p.value(QStringLiteral("NTPSynchronized"), m_synchronized).toBool();
    emit changed();
}

void TimeDate::refresh()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kProps, QStringLiteral("GetAll"));
    m << kService;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 10000), this);
    whenDone(w, this, [this](QDBusPendingCallWatcher *cw) {
        const QDBusPendingReply<QVariantMap> r = *cw;
        cw->deleteLater();
        m_known = true;
        m_available = !r.isError();
        apply(r.isError() ? QVariantMap() : r.value());
    });
}

void TimeDate::call(const QString &method, const QVariantList &args)
{
    if (m_busy) return;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kService, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    m_busy = true;
    emit changed();
    // długi czas: użytkownik wpisuje hasło w oknie agenta polkit
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 5 * 60 * 1000), this);
    whenDone(w, this, [this](QDBusPendingCallWatcher *cw) {
        const QDBusPendingReply<> r = *cw;
        cw->deleteLater();
        m_busy = false;
        if (r.isError()) {
            const QString name = r.error().name();
            const bool denied = name.contains(QLatin1String("AccessDenied")) || name.contains(QLatin1String("InteractiveAuthorizationRequired"))
                             || name.contains(QLatin1String("NotAuthorized"));
            emit failed(denied ? tl("Zmiana wymaga potwierdzenia hasłem administratora.") : r.error().message());
        }
        refresh();      // także po błędzie: przełącznik wraca do prawdziwego stanu
    });
}

void TimeDate::setTimezone(const QString &id) { call(QStringLiteral("SetTimezone"), { id, true }); }
void TimeDate::setNtp(bool on) { call(QStringLiteral("SetNTP"), { on, true }); }

bool TimeDate::validTime(const QString &date, const QString &time) { return parseLocal(date, time).isValid(); }

void TimeDate::setTime(const QString &date, const QString &time)
{
    const QDateTime t = parseLocal(date, time);
    if (!t.isValid()) { emit failed(tl("Nieprawidłowa data albo godzina.")); return; }
    call(QStringLiteral("SetTime"), { qlonglong(t.toMSecsSinceEpoch()) * 1000, false, true });
}

QString TimeDate::fold(const QString &text)
{
    QString out;
    for (const QChar c : text.toLower().normalized(QString::NormalizationForm_D))
        if (c == QChar(0x0142)) out += QLatin1Char('l');         // ł nie rozkłada się na l + znak
        else if (c == QLatin1Char('_')) out += QLatin1Char(' ');
        else if (c.category() != QChar::Mark_NonSpacing) out += c;
    return out;
}

// zone.tab: kod kraju, współrzędne, strefa[, uwagi] – po jednej strefie na miejsce, bez dawnych nazw
QStringList TimeDate::parseZoneTab(const QByteArray &data)
{
    QStringList out;
    for (const QByteArray &line : data.split('\n')) {
        if (line.startsWith('#')) continue;
        const auto f = line.split('\t');
        if (f.size() >= 3 && f[2].contains('/')) out << QString::fromUtf8(f[2].trimmed());
    }
    return out;
}

QVariantList TimeDate::timezones()
{
    static QVariantList cache;
    if (!cache.isEmpty()) return cache;
    QStringList ids;
    QFile f(QStringLiteral("/usr/share/zoneinfo/zone.tab"));
    if (f.open(QIODevice::ReadOnly)) ids = parseZoneTab(f.readAll());
    if (ids.isEmpty())
        for (const QByteArray &id : QTimeZone::availableTimeZoneIds())
            if (id.contains('/') && !id.startsWith("Etc/")) ids << QString::fromUtf8(id);
    const QLocale language;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    struct Zone { QString id, label, detail; int offset; };
    QList<Zone> zones;
    for (const QString &id : std::as_const(ids)) {
        const QTimeZone z(id.toUtf8());
        if (!z.isValid()) continue;
        const int off = z.offsetFromUtc(now);
        const QString utc = QStringLiteral("UTC%1%2:%3").arg(off < 0 ? QChar(0x2212) : QChar('+'))
                                .arg(qAbs(off) / 3600, 2, 10, QLatin1Char('0')).arg(qAbs(off) / 60 % 60, 2, 10, QLatin1Char('0'));
        // „standardowy” myliłoby latem – przesunięcie pokazujemy bieżące
        const QString name = z.displayName(QTimeZone::GenericTime, QTimeZone::LongName, language).remove(QStringLiteral(" standardowy"));
        const bool named = !name.isEmpty() && name != id && !name.startsWith(QLatin1String("UTC")) && !name.startsWith(QLatin1String("GMT"));
        zones << Zone { id, cityName(id) + QStringLiteral(" (") + regionName(id.section('/', 0, 0)) + QLatin1Char(')'),
                        named ? utc + QStringLiteral("  ·  ") + name : utc, off };
    }
    std::sort(zones.begin(), zones.end(), [](const Zone &a, const Zone &b) { return a.label.localeAwareCompare(b.label) < 0; });
    zones.prepend({ QStringLiteral("UTC"), tl("UTC (czas uniwersalny)"), QStringLiteral("UTC+00:00"), 0 });
    for (const Zone &z : std::as_const(zones))
        cache << QVariantMap { { "id", z.id }, { "label", z.label }, { "detail", z.detail },
                               { "key", fold(z.label + QLatin1Char(' ') + z.id + QLatin1Char(' ') + z.detail) } };
    return cache;
}
