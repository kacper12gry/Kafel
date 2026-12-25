#include "jobviews.h"
#include "launcherentries.h"

#include <QDBusConnection>
#include <QUrl>

#include <algorithm>

namespace {
constexpr int kMaxJobs = 100, kMaxPerProgram = 40, kMaxText = 600;
constexpr uint kCancelled = 1;                               // KJob::KilledJobError
enum Capability { Killable = 1, Suspendable = 2 };

QString pathOf(int id) { return QStringLiteral("/org/kafel/Jobs/%1").arg(id); }

// Ostatni człon ścieżki albo adresu („/home/a/film.mp4” → „film.mp4”); nic z tego – całość
QString nameOf(const QString &where)
{
    QStringView v(where);
    while (v.size() > 1 && v.endsWith(QLatin1Char('/'))) v.chop(1);
    const qsizetype at = v.lastIndexOf(QLatin1Char('/'));
    return at >= 0 && at + 1 < v.size() ? v.mid(at + 1).toString() : v.toString();
}
}

JobViews::JobViews(QObject *parent) : QObject(parent)
{
    m_notify.setSingleShot(true);
    m_notify.setInterval(100);
    connect(&m_notify, &QTimer::timeout, this, &JobViews::changed);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    m_watcher.setConnection(bus);
    m_watcher.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &JobViews::ownerGone);
    auto *host = new QObject(this);
    new JobServerAdaptor(host, this);
    new KUiServerAdaptor(host);
    bus.registerObject(QStringLiteral("/JobViewServer"), host, QDBusConnection::ExportAdaptors);
    // Pierwsza nazwa: KIO sprawdza, czy ktoś pokazuje zadania; druga: dokąd je wysyła. Bez obu programy pokazują własne okienka.
    if (!bus.registerService(QStringLiteral("org.kde.JobViewServer"))) {
        qWarning("kafel: nazwa org.kde.JobViewServer zajęta – postęp kopiowania pokaże inny pulpit");
        return;
    }
    if (!bus.registerService(QStringLiteral("org.kde.kuiserver"))) {
        bus.unregisterService(QStringLiteral("org.kde.JobViewServer"));
        qWarning("kafel: nazwa org.kde.kuiserver zajęta – postęp kopiowania pokaże inny pulpit");
    }
}

QDBusObjectPath JobViews::request(const QString &app, int capabilities, const QVariantMap &hints, const QDBusMessage &message)
{
    const QString owner = message.service();
    const auto own = std::count_if(m_jobs.cbegin(), m_jobs.cend(), [&owner](const Job &j) { return j.owner == owner; });
    if (owner.isEmpty() || m_jobs.size() >= kMaxJobs || own >= kMaxPerProgram) {
        message.setDelayedReply(true);
        QDBusConnection::sessionBus().send(message.createErrorReply(QDBusError::LimitsExceeded, QStringLiteral("Too many jobs")));
        return QDBusObjectPath(QStringLiteral("/"));
    }
    const int id = ++m_last;
    Job job;
    job.owner = owner;
    job.app = LauncherEntries::appFromUri(app);
    job.capabilities = capabilities;
    job.silent = hints.value(QStringLiteral("transient")).toBool();
    job.age.start();
    job.host = new QObject(this);
    job.view = new JobViewAdaptor(job.host, this, id);
    take(job, hints);
    QDBusConnection::sessionBus().registerObject(pathOf(id), job.host, QDBusConnection::ExportAdaptors);
    if (!m_watcher.watchedServices().contains(owner)) m_watcher.addWatchedService(owner);
    m_jobs.insert(id, job);
    emit changed();
    emit idsChanged();
    emit added(id);
    return QDBusObjectPath(pathOf(id));
}

// Przychodzą tylko zmienione wartości; nieznane i za długie nie zajmują pamięci
void JobViews::take(Job &job, const QVariantMap &p)
{
    for (const char *key : { "title", "infoMessage", "descriptionValue1", "destUrl" })
        if (const auto it = p.constFind(QLatin1String(key)); it != p.cend()) job.values.insert(it.key(), it->toString().left(kMaxText));
    for (const char *key : { "percent", "speed", "processedBytes", "totalBytes", "processedFiles", "totalFiles", "processedItems", "totalItems" })
        if (const auto it = p.constFind(QLatin1String(key)); it != p.cend()) job.values.insert(it.key(), double(it->toULongLong()));
    if (const auto it = p.constFind(QLatin1String("suspended")); it != p.cend()) job.values.insert(it.key(), it->toBool());
}

QVariantMap JobViews::describe(const Job &j)
{
    const auto num = [&j](const char *key) { return j.values.value(QLatin1String(key)).toDouble(); };
    const auto text = [&j](const char *key) { return j.values.value(QLatin1String(key)).toString(); };
    double progress = -1;                                    // bajty są dokładniejsze od całych procentów
    if (num("totalBytes") > 0 && num("processedBytes") > 0) progress = num("processedBytes") / num("totalBytes");
    else if (j.values.contains(QLatin1String("percent"))) progress = num("percent") / 100;
    else if (num("totalFiles") > 0) progress = num("processedFiles") / num("totalFiles");
    else if (num("totalItems") > 0) progress = num("processedItems") / num("totalItems");
    const QUrl dest(text("destUrl"));
    return { { QStringLiteral("app"), j.app }, { QStringLiteral("title"), text("title") }, { QStringLiteral("subject"), nameOf(text("descriptionValue1")) },
             { QStringLiteral("target"), dest.isLocalFile() ? dest.toLocalFile() : text("destUrl").startsWith(QLatin1Char('/')) ? text("destUrl") : QString() },
             { QStringLiteral("info"), text("infoMessage") }, { QStringLiteral("progress"), progress < 0 ? -1.0 : std::min(progress, 1.0) },
             { QStringLiteral("done"), num("processedBytes") }, { QStringLiteral("total"), num("totalBytes") }, { QStringLiteral("speed"), num("speed") },
             { QStringLiteral("files"), num("processedFiles") }, { QStringLiteral("totalFiles"), num("totalFiles") },
             { QStringLiteral("paused"), j.values.value(QStringLiteral("suspended")).toBool() }, { QStringLiteral("cancelling"), j.cancelling },
             { QStringLiteral("canCancel"), bool(j.capabilities & Killable) }, { QStringLiteral("canPause"), bool(j.capabilities & Suspendable) } };
}

QVariantMap JobViews::items() const
{
    QVariantMap out;
    for (auto it = m_jobs.cbegin(); it != m_jobs.cend(); ++it) out.insert(QString::number(it.key()), describe(*it));
    return out;
}

void JobViews::update(int id, const QString &owner, const QVariantMap &properties)
{
    const auto it = m_jobs.find(id);
    if (it == m_jobs.end() || it->owner != owner) return;
    take(*it, properties);
    if (!m_notify.isActive()) m_notify.start();
}

void JobViews::terminate(int id, const QString &owner, uint error, const QString &text)
{
    const auto it = m_jobs.constFind(id);
    if (it == m_jobs.cend() || it->owner != owner) return;
    const Job job = *it;
    remove(id);
    if (error == 0) emit finished(describe(job), int(job.age.elapsed() / 1000), job.silent);
    else if (error != kCancelled && !job.cancelling && !text.isEmpty()) emit failed(describe(job), text.left(kMaxText));
}

void JobViews::cancel(int id)
{
    const auto it = m_jobs.find(id);
    if (it == m_jobs.end() || !(it->capabilities & Killable)) return;
    it->cancelling = true;
    emit it->view->cancelRequested();                        // program kończy zadanie i sam woła terminate()
    emit changed();
}

void JobViews::setPaused(int id, bool on)
{
    const auto it = m_jobs.constFind(id);
    if (it == m_jobs.cend() || !(it->capabilities & Suspendable)) return;
    if (on) emit it->view->suspendRequested();
    else emit it->view->resumeRequested();
}

void JobViews::remove(int id)
{
    if (!m_jobs.contains(id)) return;
    forget(id);
    emit idsChanged();
    emit changed();
    emit removed(id);
}

void JobViews::forget(int id)
{
    const Job job = m_jobs.take(id);
    QDBusConnection::sessionBus().unregisterObject(pathOf(id));
    job.host->deleteLater();                                 // bywa wołane z jego własnego slotu
    if (std::none_of(m_jobs.cbegin(), m_jobs.cend(), [&job](const Job &j) { return j.owner == job.owner; })) m_watcher.removeWatchedService(job.owner);
}

// Wszystkie zadania programu naraz: jedna zmiana dla powłoki i jedno powiadomienie
void JobViews::ownerGone(const QString &service)
{
    QList<int> gone;
    QVariantList lost;
    for (auto it = m_jobs.cbegin(); it != m_jobs.cend(); ++it) {
        if (it->owner != service) continue;
        gone << it.key();
        if (!it->cancelling) lost << describe(*it);
    }
    if (gone.isEmpty()) return;
    for (int id : std::as_const(gone)) forget(id);
    emit idsChanged();
    emit changed();
    for (int id : std::as_const(gone)) emit removed(id);
    if (!lost.isEmpty()) emit interrupted(lost);
}
