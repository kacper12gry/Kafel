#include "updates.h"
#include "translator.h"
#include "distro.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDateTime>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>

static const QString kPk = QStringLiteral("org.freedesktop.PackageKit"), kRoot = QStringLiteral("/org/freedesktop/PackageKit"), kTransaction = kPk + QStringLiteral(".Transaction"),
                     kOffline = kPk + QStringLiteral(".Offline"), kProps = QStringLiteral("org.freedesktop.DBus.Properties");
// liczby z PackageKit (pk-enum.h): bity filtra i flag to 1 << wartość
static constexpr qulonglong kNoFilter = 1u << 1, kTrustedDownload = (1u << 1) | (1u << 3);
enum Info { InfoSecurity = 8, InfoBlocked = 9 };
enum Exit { ExitSuccess = 1, ExitCancelled = 3, ExitKeyRequired = 4, ExitEulaRequired = 5, ExitUntrusted = 8 };

Updates::Updates(QObject *parent) : QObject(parent) {}

QString Updates::command() const
{
    const QString f = Distro::family();
    return f == QLatin1String("fedora") ? QStringLiteral("sudo dnf upgrade") : f == QLatin1String("debian") ? QStringLiteral("sudo apt update && sudo apt upgrade")
         : f == QLatin1String("arch") ? QStringLiteral("sudo pacman -Syu") : f == QLatin1String("suse") ? QStringLiteral("sudo zypper update") : QString();
}

void Updates::setBusy(const QString &what) { m_busy = what; m_progress = -1; emit changed(); }

QVariantMap Updates::parsePackage(uint info, const QString &id, const QString &summary)
{
    // nazwa;wersja;architektura;repozytorium
    const QStringList p = id.split(QLatin1Char(';'));
    info &= 0xffff;
    if (p.size() < 4 || p.at(0).isEmpty() || info == InfoBlocked) return {};
    return { { "id", id }, { "name", p.at(0) }, { "version", p.at(1).section(QLatin1Char(':'), -1) }, { "summary", summary }, { "security", info == InfoSecurity } };
}

QVariantList Updates::parseApps(const QString &text)
{
    QVariantList out;
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &l : lines) {
        const QStringList c = l.split(QLatin1Char('\t'));
        if (c.size() < 2 || c.at(0).trimmed().isEmpty()) continue;
        out << QVariantMap{ { "name", c.at(0).trimmed() }, { "version", c.value(2).trimmed() }, { "id", c.at(1).trimmed() } };
    }
    return out;
}

// ---------- PackageKit ----------

void Updates::transaction(const QString &method, const QVariantList &args, Done done)
{
    m_done = std::move(done);
    m_transactionError.clear();
    m_cancelled = false;
    QDBusConnection bus = QDBusConnection::systemBus();
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(QDBusMessage::createMethodCall(kPk, kRoot, kPk, QStringLiteral("CreateTransaction"))), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, method, args] {
        w->deleteLater();
        if (w->isError()) {
            m_supported = w->error().type() != QDBusError::ServiceUnknown;
            finishTransaction(false, m_supported ? w->error().message() : QString());
            return;
        }
        QDBusConnection bus = QDBusConnection::systemBus();
        m_path = w->reply().arguments().value(0).value<QDBusObjectPath>().path();
        for (const char *s : { "Package", "Packages", "ErrorCode", "Finished", "Destroy" }) bus.connect(kPk, m_path, kTransaction, QLatin1String(s), this, SLOT(onTransaction(QDBusMessage)));
        bus.connect(kPk, m_path, kProps, QStringLiteral("PropertiesChanged"), this, SLOT(onTransaction(QDBusMessage)));
        QDBusMessage hints = QDBusMessage::createMethodCall(kPk, m_path, kTransaction, QStringLiteral("SetHints"));
        QStringList h{ QStringLiteral("locale=") + QLocale::system().name() + QStringLiteral(".UTF-8") };
        if (m_background) h << QStringLiteral("background=true") << QStringLiteral("interactive=false") << QStringLiteral("cache-age=86400");
        else h << QStringLiteral("background=false") << QStringLiteral("interactive=true");
        hints << h;
        bus.asyncCall(hints);
        QDBusMessage m = QDBusMessage::createMethodCall(kPk, m_path, kTransaction, method);
        m.setArguments(args);
        m.setInteractiveAuthorizationAllowed(!m_background);
        auto *c = new QDBusPendingCallWatcher(bus.asyncCall(m, 10 * 60 * 1000), this);         // czeka też na hasło administratora
        connect(c, &QDBusPendingCallWatcher::finished, this, [this, c, path = m_path] {
            c->deleteLater();
            if (c->isError() && path == m_path) finishTransaction(false, c->error().message());
        });
    });
}

void Updates::finishTransaction(bool ok, const QString &error)
{
    if (!m_path.isEmpty()) {
        QDBusConnection bus = QDBusConnection::systemBus();
        for (const char *s : { "Package", "Packages", "ErrorCode", "Finished", "Destroy" }) bus.disconnect(kPk, m_path, kTransaction, QLatin1String(s), this, SLOT(onTransaction(QDBusMessage)));
        bus.disconnect(kPk, m_path, kProps, QStringLiteral("PropertiesChanged"), this, SLOT(onTransaction(QDBusMessage)));
        m_path.clear();
    }
    if (!ok && !m_cancelled && !error.isEmpty()) m_error = error.section(QLatin1Char('\n'), 0, 1).left(300);
    if (Done done = std::exchange(m_done, nullptr)) done(ok);
}

void Updates::onTransaction(const QDBusMessage &m)
{
    if (m.path() != m_path) return;
    const QVariantList a = m.arguments();
    const QString what = m.member();
    if (what == QLatin1String("Package")) {
        if (const QVariantMap p = parsePackage(a.value(0).toUInt(), a.value(1).toString(), a.value(2).toString()); !p.isEmpty()) m_found << p;
    } else if (what == QLatin1String("Packages")) {
        const QDBusArgument list = a.value(0).value<QDBusArgument>();
        list.beginArray();
        while (!list.atEnd()) {
            uint info = 0; QString id, summary;
            list.beginStructure(); list >> info >> id >> summary; list.endStructure();
            if (const QVariantMap p = parsePackage(info, id, summary); !p.isEmpty()) m_found << p;
        }
        list.endArray();
    } else if (what == QLatin1String("ErrorCode")) {
        m_transactionError = a.value(1).toString();
    } else if (what == QLatin1String("Finished")) {
        const uint exit = a.value(0).toUInt();
        if (exit == ExitCancelled) m_cancelled = true;
        finishTransaction(exit == ExitSuccess, exit == ExitKeyRequired || exit == ExitUntrusted ? tl("Repozytorium używa klucza, którego system jeszcze nie zna. Pierwszą aktualizację zrób w terminalu: %1").arg(command())
                                             : exit == ExitEulaRequired ? tl("Jeden z pakietów wymaga zgody na licencję. Zaktualizuj go w terminalu: %1").arg(command())
                                             : m_transactionError.isEmpty() ? tl("Usługa aktualizacji zgłosiła błąd.") : m_transactionError);
    } else if (what == QLatin1String("Destroy")) {
        finishTransaction(false, tl("Usługa aktualizacji przerwała pracę."));
    } else if (what == QLatin1String("PropertiesChanged")) {
        const QVariantMap v = qdbus_cast<QVariantMap>(a.value(1));
        if (!v.contains(QStringLiteral("Percentage"))) return;
        const uint p = v.value(QStringLiteral("Percentage")).toUInt();
        m_progress = p <= 100 ? int(p) : -1;                            // 101 = nieznany
        emit changed();
    }
}

void Updates::offlineCall(const QString &method, const QVariantList &args, std::function<void(const QDBusMessage &)> done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kPk, kRoot, kOffline, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 5 * 60 * 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] { w->deleteLater(); if (done) done(w->reply()); });
}

void Updates::loadOffline()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kPk, kRoot, kProps, QStringLiteral("GetAll"));
    m << kOffline;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        m_offlineKnown = true;
        if (w->isError()) { emit changed(); return; }
        const QVariantMap v = qdbus_cast<QVariantMap>(w->reply().arguments().value(0));
        m_prepared = v.value(QStringLiteral("UpdatePrepared")).toBool();
        m_scheduled = m_prepared && v.value(QStringLiteral("UpdateTriggered")).toBool();
        emit changed();
    });
}

void Updates::open()
{
    if (!m_busy.isEmpty()) return;
    offlineCall(QStringLiteral("GetResults"), {}, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) return;             // nic jeszcze nie było instalowane
        const QVariantList a = r.arguments();
        const bool ok = a.value(0).toBool();
        const qulonglong when = a.value(3).toULongLong();
        // dbus: success, package_ids, role, time_finished, error_code, error_details
        m_last = { { "ok", ok }, { "count", a.value(1).toStringList().size() }, { "text", a.value(5).toString().section(QLatin1Char('\n'), 0, 0) },
                   { "when", when ? QDateTime::fromSecsSinceEpoch(qint64(when)) : QDateTime() } };
        emit changed();
    });
    check();
}

void Updates::check()
{
    if (!m_busy.isEmpty()) return;
    m_error.clear();
    m_offlineKnown = false;
    setBusy(QStringLiteral("check"));
    const auto list = [this](bool) {
        m_found.clear();                                                // bez sieci zostaje lista z ostatniego odświeżenia
        transaction(QStringLiteral("GetUpdates"), { QVariant::fromValue(kNoFilter) }, [this](bool ok) {
            if (ok) {
                QVariantList out;
                QStringList ids;
                for (const QVariant &p : std::as_const(m_found)) if (const QString id = p.toMap().value(QStringLiteral("id")).toString(); !ids.contains(id)) { ids << id; out << p; }
                std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
                    const QVariantMap x = a.toMap(), y = b.toMap();
                    const bool xs = x.value(QStringLiteral("security")).toBool(), ys = y.value(QStringLiteral("security")).toBool();
                    return xs != ys ? xs : x.value(QStringLiteral("name")).toString() < y.value(QStringLiteral("name")).toString(); });
                m_packages = out;
            }
            loadOffline();
            m_checked = ok || !m_supported;
            if (!m_checkingApps) { m_checkingApps = true; listApps([this] { m_checkingApps = false; emit changed(); }); }
            setBusy(QString());
        });
    };
    transaction(QStringLiteral("RefreshCache"), { false }, list);
}

void Updates::download()
{
    if (!m_busy.isEmpty() || m_packages.isEmpty()) return;
    m_error.clear();
    setBusy(QStringLiteral("download"));
    QStringList ids;
    for (const QVariant &p : std::as_const(m_packages)) ids << p.toMap().value(QStringLiteral("id")).toString();
    transaction(QStringLiteral("UpdatePackages"), { QVariant::fromValue(kTrustedDownload), ids }, [this](bool ok) {
        setBusy(QString());
        if (ok) schedule(true);
        else loadOffline();
    });
}

void Updates::cancel()
{
    if (m_path.isEmpty()) return;
    m_cancelled = true;
    QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall(kPk, m_path, kTransaction, QStringLiteral("Cancel")));
}

void Updates::schedule(bool on)
{
    m_error.clear();
    offlineCall(on ? QStringLiteral("Trigger") : QStringLiteral("Cancel"), on ? QVariantList{ QStringLiteral("reboot") } : QVariantList(), [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) m_error = r.errorMessage();
        loadOffline();
    });
}

void Updates::dismissLast()
{
    m_last.clear();
    emit changed();
    offlineCall(QStringLiteral("ClearResults"), {}, {});
}

// ---------- Flatpak ----------

void Updates::listApps(std::function<void()> done)
{
    const QString flatpak = QStandardPaths::findExecutable(QStringLiteral("flatpak"));
    if (flatpak.isEmpty()) { m_apps.clear(); done(); return; }
    auto *p = new QProcess(this);
    QTimer::singleShot(60000, p, &QProcess::kill);
    connect(p, &QProcess::finished, this, [this, p, done](int code, QProcess::ExitStatus s) {
        p->deleteLater();
        if (s == QProcess::NormalExit && code == 0) m_apps = parseApps(QString::fromUtf8(p->readAllStandardOutput()));
        done();
    });
    p->start(flatpak, { QStringLiteral("remote-ls"), QStringLiteral("--updates"), QStringLiteral("--columns=name,application,version") });
}

void Updates::updateApps()
{
    if (!m_busy.isEmpty()) return;
    m_error.clear();
    setBusy(QStringLiteral("apps"));
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());
    const auto end = [this](const QString &error) { m_error = error.left(300); listApps([this] { setBusy(QString()); }); };
    connect(p, &QProcess::finished, this, [p, end](int code, QProcess::ExitStatus s) {
        p->deleteLater();
        const QString text = QString::fromUtf8(p->readAllStandardError()).trimmed();
        end(s == QProcess::NormalExit && code == 0 ? QString() : text.isEmpty() ? tl("Nie udało się zaktualizować programów z Flatpaka.") : text.section(QLatin1Char('\n'), -1));
    });
    connect(p, &QProcess::errorOccurred, this, [p, end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); end(tl("Nie ma polecenia flatpak.")); } });
    p->start(QStringLiteral("flatpak"), { QStringLiteral("update"), QStringLiteral("-y"), QStringLiteral("--noninteractive") });
}
