#include "disks.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QPointer>
#include <QStorageInfo>
#include <QThreadPool>

#include <climits>
#include <memory>
#include <unistd.h>

static const QString kService = QStringLiteral("org.freedesktop.UDisks2");
static const QString kRoot = QStringLiteral("/org/freedesktop/UDisks2");
static const QString kBlock = kService + QStringLiteral(".Block");
static const QString kFilesystem = kService + QStringLiteral(".Filesystem");
static const QString kEncrypted = kService + QStringLiteral(".Encrypted");
static const QString kDrive = kService + QStringLiteral(".Drive");
static const QString kError = kService + QStringLiteral(".Error.");

static QString str(const QVariantMap &m, const char *k) { return m.value(QLatin1String(k)).toString().trimmed(); }
static bool flag(const QVariantMap &m, const char *k) { return m.value(QLatin1String(k)).toBool(); }
static QString path(const QVariantMap &m, const char *k)
{
    const QString p = m.value(QLatin1String(k)).value<QDBusObjectPath>().path();
    return p == QLatin1String("/") ? QString() : p;
}
static QStringList mountPoints(const QVariantMap &fs)
{
    QStringList out;
    const auto list = qdbus_cast<QByteArrayList>(fs.value(QStringLiteral("MountPoints")));
    for (const QByteArray &b : list) out << QFile::decodeName(b.constData());       // tekst zakończony zerem
    return out;
}

Disks::Disks(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<DiskInterfaces>();
    qDBusRegisterMetaType<DiskObjects>();
    m_timer.setSingleShot(true);
    m_timer.setInterval(250);           // partycje jednego nośnika zgłaszają się po kolei
    connect(&m_timer, &QTimer::timeout, this, &Disks::refresh);
}

void Disks::start(bool session)
{
    m_session = session;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return;
    const QString manager = QStringLiteral("org.freedesktop.DBus.ObjectManager");
    bus.connect(kService, kRoot, manager, QStringLiteral("InterfacesAdded"), this, SLOT(onSignal(QDBusMessage)));
    bus.connect(kService, kRoot, manager, QStringLiteral("InterfacesRemoved"), this, SLOT(onSignal(QDBusMessage)));
    bus.connect(kService, QString(), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"),
                this, SLOT(onSignal(QDBusMessage)));
    bus.connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("NameOwnerChanged"), { kService }, QString(), this, SLOT(onOwnerChanged(QString, QString, QString)));
    refresh();                          // uruchamia usługę, jeśli jeszcze nie działa
}

void Disks::onOwnerChanged(const QString &, const QString &, const QString &newOwner)
{
    if (newOwner.isEmpty()) return;     // restart usługi: nośniki zostają na liście, odświeży je nowa
    m_timer.start();
}

void Disks::onSignal(const QDBusMessage &m)
{
    if (m.member() == QLatin1String("PropertiesChanged")) {
        const QString iface = m.arguments().value(0).toString();
        if (iface != kBlock && iface != kFilesystem && iface != kEncrypted && iface != kDrive) return;
        if (iface == kFilesystem) {
            const QVariantMap p = qdbus_cast<QVariantMap>(m.arguments().value(1));
            if (p.contains(QStringLiteral("MountPoints"))) {
                if (mountPoints(p).isEmpty()) m_safe.insert(m.path());
                else m_safe.remove(m.path());
            }
        }
    }
    m_timer.start();
}

void Disks::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, path, iface, method);
    m.setArguments(args);
    // bez limitu czasu: odmontowanie czeka na zapis danych, hasło administratora na użytkownika
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, INT_MAX), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] { w->deleteLater(); done(w->reply()); });
}

void Disks::refresh()
{
    if (m_reading) { m_again = true; return; }
    m_reading = true;
    call(kRoot, QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("GetManagedObjects"), {}, [this](const QDBusMessage &r) {
        m_reading = false;
        if (r.type() == QDBusMessage::ErrorMessage) {
            if (!m_loaded) qInfo("kafel: nośniki – brak UDisks2 (%s)", qPrintable(r.errorMessage()));
        } else {
            apply(parse(qdbus_cast<DiskObjects>(r.arguments().value(0))));
        }
        if (m_again) { m_again = false; m_timer.start(); }
    });
}

QList<DiskDrive> Disks::parse(const DiskObjects &objects)
{
    QMap<QString, DiskDrive> drives;
    QHash<QString, QStringList> siblings;       // wspólne urządzenie (czytnik z kilkoma gniazdami)
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        if (!it->contains(kDrive)) continue;
        const QString s = str(it->value(kDrive), "SiblingId");
        if (!s.isEmpty()) siblings[s] << it.key().path();
    }
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        if (!it->contains(kBlock)) continue;
        const QVariantMap block = it->value(kBlock);
        // odblokowana zawartość nie wskazuje dysku i ma HintSystem – decyduje urządzenie, na którym leży
        QVariantMap base = block;
        const QString backing = path(block, "CryptoBackingDevice");
        if (!backing.isEmpty()) base = objects.value(QDBusObjectPath(backing)).value(kBlock);
        const QString driveId = path(base, "Drive");
        if (driveId.isEmpty() || flag(base, "HintSystem")) continue;
        const QVariantMap dp = objects.value(QDBusObjectPath(driveId)).value(kDrive);
        if (dp.isEmpty()) continue;

        DiskDrive &d = drives[driveId];
        if (d.id.isEmpty()) {
            d.id = driveId;
            const QString bus = str(dp, "ConnectionBus"), media = str(dp, "Media");
            const bool ejectable = flag(dp, "Ejectable"), optical = flag(dp, "Optical") || media.startsWith(QLatin1String("optical"));
            const bool card = bus == QLatin1String("sdio") || (media.startsWith(QLatin1String("flash")));
            d.kind = optical ? QStringLiteral("optical") : card ? QStringLiteral("card")
                   : flag(dp, "MediaRemovable") ? QStringLiteral("usb") : QStringLiteral("disk");
            const QString vendor = str(dp, "Vendor"), model = str(dp, "Model");
            d.name = model.startsWith(vendor, Qt::CaseInsensitive) ? model : QString(vendor + QLatin1Char(' ') + model).trimmed();
            // zasilanie wyłączamy tylko urządzeniu, które jest całe do odłączenia – nie czytnikowi ani napędowi
            const bool shared = siblings.value(str(dp, "SiblingId")).size() > 1;
            if (!optical && !card && !shared && flag(dp, "CanPowerOff")) d.finish = QStringLiteral("PowerOff");
            else if (ejectable) d.finish = QStringLiteral("Eject");
        }
        const QString id = it.key().path();
        const bool hasFs = it->contains(kFilesystem);
        const QStringList mounts = hasFs ? mountPoints(it->value(kFilesystem)) : QStringList();
        for (int i = 0; i < mounts.size(); ++i) d.mounted << id;
        const bool encrypted = it->contains(kEncrypted);
        const bool open = encrypted && !path(it->value(kEncrypted), "CleartextDevice").isEmpty();
        if (open) d.unlocked << id;
        if (flag(block, "HintIgnore") || flag(base, "HintIgnore")) continue;
        if (!(hasFs || (encrypted && !open))) continue;
        DiskVolume v;
        v.id = id;
        v.locked = encrypted;
        v.mounts = mounts;
        v.fs = str(block, "IdType");
        v.size = block.value(QStringLiteral("Size")).toULongLong();
        v.readOnly = flag(block, "ReadOnly");
        v.label = str(block, "IdLabel");
        if (v.label.isEmpty()) v.label = str(block, "HintName");
        d.volumes << v;
    }
    QList<DiskDrive> out;
    for (DiskDrive &d : drives) {
        if (d.volumes.isEmpty()) continue;          // pusty czytnik, napęd bez płyty, nośnik niesformatowany
        const QString kindName = d.kind == QLatin1String("optical") ? tr("Płyta") : d.kind == QLatin1String("card") ? tr("Karta pamięci")
                               : d.kind == QLatin1String("usb") ? tr("Pendrive") : tr("Dysk zewnętrzny");
        if (d.name.isEmpty()) d.name = kindName;
        for (DiskVolume &v : d.volumes)
            if (v.label.isEmpty()) v.label = v.locked ? tr("Zaszyfrowany nośnik %1").arg(sizeText(v.size)) : kindName + QLatin1Char(' ') + sizeText(v.size);
        out << d;
    }
    return out;
}

void Disks::apply(const QList<DiskDrive> &now)
{
    const QList<DiskDrive> before = m_drives;
    QSet<QString> oldVolumes, newVolumes, newDrives;
    for (const DiskDrive &d : before) for (const DiskVolume &v : d.volumes) oldVolumes << v.id;
    for (const DiskDrive &d : now) { newDrives << d.id; for (const DiskVolume &v : d.volumes) newVolumes << v.id; }
    m_drives = now;

    for (const DiskDrive &d : before) {
        bool pulled = false;
        for (const DiskVolume &v : d.volumes)
            if (!newVolumes.contains(v.id) && !v.mounts.isEmpty() && !v.readOnly && !m_safe.contains(v.id)) pulled = true;
        if (pulled && d.kind != QLatin1String("optical") && !m_busy.contains(d.id)) emit pulledOut(d.volumes.constFirst().label);
        if (!newDrives.contains(d.id)) { m_waiting.remove(d.id); emit removed(d.id); }
    }
    m_safe.intersect(newVolumes);

    const bool first = !m_loaded;
    m_loaded = true;
    for (const DiskDrive &d : now) {
        QStringList fresh;
        for (const DiskVolume &v : d.volumes) {
            // odblokowana zawartość pojawia się po naszym unlock() – montuje ją on
            if (!oldVolumes.contains(v.id) && !v.id.contains(QLatin1String("/dm_2d"))) fresh << v.id;
        }
        if (fresh.isEmpty() || !m_session) continue;
        if (first) {                                // włożone przed zalogowaniem: po cichu, bez dymków
            if (m_autoMount) for (const DiskVolume &v : d.volumes) if (!v.locked && v.mounts.isEmpty()) mount(v.id, true, {});
        } else if (m_paused) {
            m_waiting[d.id] << fresh;
        } else {
            arrived(d.id, fresh);
        }
    }
    emit changed();
    refreshSpace();
}

void Disks::setPaused(bool on)
{
    if (m_paused == on) return;
    m_paused = on;
    emit pausedChanged();
    if (on) return;
    const auto waiting = m_waiting;
    m_waiting.clear();
    for (auto it = waiting.begin(); it != waiting.end(); ++it) arrived(it.key(), it.value());
}

void Disks::arrived(const QString &drive, const QStringList &volumes)
{
    QStringList todo;
    for (const QString &id : volumes) {
        const DiskVolume *v = findVolume(id);
        if (v && !v->locked && v->mounts.isEmpty()) todo << id;
    }
    if (!m_autoMount || todo.isEmpty()) { if (findDrive(drive)) emit added(drive); return; }
    auto left = std::make_shared<int>(int(todo.size()));
    for (const QString &id : todo)
        mount(id, true, [this, left, drive](const QString &) { if (--*left == 0 && findDrive(drive)) emit added(drive); });
}

const DiskDrive *Disks::findDrive(const QString &id) const
{
    for (const DiskDrive &d : m_drives) if (d.id == id) return &d;
    return nullptr;
}

const DiskVolume *Disks::findVolume(const QString &id) const
{
    for (const DiskDrive &d : m_drives) for (const DiskVolume &v : d.volumes) if (v.id == id) return &v;
    return nullptr;
}

// done dostaje punkt montowania albo pusty tekst (błąd)
void Disks::mount(const QString &volume, bool automatic, std::function<void(const QString &)> done)
{
    QVariantMap options;
    if (automatic) options.insert(QStringLiteral("auth.no_user_interaction"), true);        // samo z siebie nie pyta o hasło
    m_busy.insert(volume);
    emit changed();
    call(volume, kFilesystem, QStringLiteral("Mount"), { options }, [this, volume, automatic, done](const QDBusMessage &r) {
        m_busy.remove(volume);
        QString where;
        if (r.type() != QDBusMessage::ErrorMessage) {
            where = r.arguments().value(0).toString();
        } else if (r.errorName() == kError + QLatin1String("AlreadyMounted")) {             // ktoś był szybszy
            const DiskVolume *v = findVolume(volume);
            if (v && !v->mounts.isEmpty()) where = v->mounts.constFirst();
        } else {
            qWarning("kafel: montowanie %s: %s", qPrintable(volume), qPrintable(r.errorMessage()));
            if (!automatic && r.errorName() != kError + QLatin1String("NotAuthorizedDismissed")) {
                const DiskVolume *v = findVolume(volume);
                emit failed(tr("Nie można otworzyć nośnika „%1”").arg(v ? v->label : QString()),
                            r.errorName().contains(QLatin1String("NotAuthorized")) ? tr("Brak uprawnień.")
                            : tr("Nośnik może być uszkodzony albo ma nieobsługiwany system plików. %1").arg(r.errorMessage()));
            }
        }
        // od razu u siebie – pełny odczyt przyjdzie za chwilę, a dymek powstaje już teraz
        if (!where.isEmpty())
            for (DiskDrive &d : m_drives) for (DiskVolume &v : d.volumes)
                if (v.id == volume && v.mounts.isEmpty()) { v.mounts << where; d.mounted << volume; }
        m_timer.start();
        emit changed();
        if (done) done(where);
    });
}

void Disks::open(const QString &volume)
{
    const DiskVolume *v = findVolume(volume);
    if (!v || m_busy.contains(volume)) return;
    for (const DiskDrive &d : m_drives)
        if (m_busy.contains(d.id)) for (const DiskVolume &x : d.volumes) if (x.id == volume) return;       // właśnie wysuwany
    if (v->locked) emit passwordNeeded(volume, v->label);
    else if (!v->mounts.isEmpty()) emit opened(v->mounts.constFirst());
    else mount(volume, false, [this](const QString &p) { if (!p.isEmpty()) emit opened(p); });
}

void Disks::unlock(const QString &volume, const QString &passphrase)
{
    const DiskVolume *v = findVolume(volume);
    if (!v || !v->locked || m_busy.contains(volume)) return;
    m_busy.insert(volume);
    emit changed();
    call(volume, kEncrypted, QStringLiteral("Unlock"), { passphrase, QVariantMap() }, [this, volume](const QDBusMessage &r) {
        m_busy.remove(volume);
        emit changed();
        if (r.type() == QDBusMessage::ErrorMessage) {
            const QString e = r.errorMessage();
            const bool wrong = e.contains(QLatin1String("passphrase"), Qt::CaseInsensitive) || e.contains(QLatin1String("Operation not permitted"));
            if (!wrong) qWarning("kafel: odblokowanie %s: %s", qPrintable(volume), qPrintable(e));
            emit unlockFailed(volume, wrong ? tr("Nieprawidłowe hasło") : tr("Nie udało się odblokować: %1").arg(e));
            return;
        }
        emit unlocked(volume);
        mount(r.arguments().value(0).value<QDBusObjectPath>().path(), false, [this](const QString &p) { if (!p.isEmpty()) emit opened(p); });
    });
}

void Disks::eject(const QString &drive)
{
    const DiskDrive *found = findDrive(drive);
    if (!found || m_busy.contains(drive)) return;
    const DiskDrive d = *found;
    QList<Step> steps;
    for (const QString &id : d.mounted) steps << Step{ id, kFilesystem, QStringLiteral("Unmount") };
    for (const QString &id : d.unlocked) steps << Step{ id, kEncrypted, QStringLiteral("Lock") };
    if (!d.finish.isEmpty()) steps << Step{ d.id, kDrive, d.finish };
    m_busy.insert(drive);
    m_ejecting.insert(drive);
    emit changed();
    QTimer::singleShot(900, this, [this, drive, d] { if (m_ejecting.contains(drive)) emit writing(drive, d.volumes.constFirst().label); });
    ejectStep(d, steps);
}

void Disks::ejectStep(const DiskDrive &d, QList<Step> steps)
{
    if (steps.isEmpty()) {
        m_ejecting.remove(d.id);
        // dysk znika z listy chwilę później – do tego czasu zostaje „zajęty”, żeby nie wyglądało to na wyrwanie
        QTimer::singleShot(1500, this, [this, id = d.id] { m_busy.remove(id); emit changed(); });
        m_timer.start();
        emit ejected(d.volumes.constFirst().label, d.kind);
        return;
    }
    const Step s = steps.takeFirst();
    call(s.path, s.iface, s.method, { QVariantMap() }, [this, d, s, steps](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage && r.errorName() != kError + QLatin1String("NotMounted")) {
            const bool last = s.iface == kDrive;
            // odmontowany nośnik jest już bezpieczny, nawet gdy nie da się go wyłączyć – chyba że coś go jeszcze używa
            if (!last || r.errorName() == kError + QLatin1String("DeviceBusy")) { ejectFailed(d, r, s.path); return; }
            qWarning("kafel: %s: %s", qPrintable(s.method), qPrintable(r.errorMessage()));
        }
        ejectStep(d, steps);
    });
}

void Disks::ejectFailed(const DiskDrive &d, const QDBusMessage &r, const QString &path)
{
    m_busy.remove(d.id);
    m_ejecting.remove(d.id);
    m_timer.start();
    emit changed();
    const QString title = tr("Nie można wysunąć „%1”").arg(d.volumes.constFirst().label);
    if (r.errorName() == kError + QLatin1String("NotAuthorizedDismissed")) return;
    if (r.errorName() != kError + QLatin1String("DeviceBusy")) {
        qWarning("kafel: wysuwanie %s: %s", qPrintable(path), qPrintable(r.errorMessage()));
        emit failed(title, r.errorMessage());
        return;
    }
    QStringList mounts;
    for (const DiskVolume &v : d.volumes) mounts << v.mounts;
    QPointer<Disks> self(this);
    QThreadPool::globalInstance()->start([self, mounts, title] {
        QStringList who;
        for (const QString &m : mounts) who << usersOf(m);
        who.removeDuplicates();
        QMetaObject::invokeMethod(qApp, [self, who, title] {
            if (!self) return;
            emit self->failed(title, who.isEmpty() ? tr("Jakiś program jeszcze z niego korzysta. Zamknij go i spróbuj ponownie. Nie odłączaj nośnika.")
                                                   : tr("Korzysta z niego: %1. Zamknij i spróbuj ponownie. Nie odłączaj nośnika.").arg(who.join(QStringLiteral(", "))));
        });
    });
}

QStringList Disks::usersOf(const QString &mountPath, const QString &proc)
{
    QStringList out;
    const QByteArray base = QFile::encodeName(mountPath);
    const auto under = [&base](const QString &link) {
        char buf[4096];
        const ssize_t n = ::readlink(QFile::encodeName(link).constData(), buf, sizeof buf);
        const QByteArray t(buf, qMax<ssize_t>(0, n));
        return t == base || t.startsWith(base + '/');
    };
    const QStringList pids = QDir(proc).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &pid : pids) {
        if (!pid.at(0).isDigit()) continue;
        const QString dir = proc + QLatin1Char('/') + pid;
        bool uses = under(dir + QLatin1String("/cwd")) || under(dir + QLatin1String("/exe"));
        if (!uses) {
            const QStringList fds = QDir(dir + QLatin1String("/fd")).entryList(QDir::AllEntries | QDir::System | QDir::Hidden | QDir::NoDotAndDotDot);
            for (const QString &fd : fds) if (under(dir + QLatin1String("/fd/") + fd)) { uses = true; break; }
        }
        if (!uses) continue;
        QFile f(dir + QLatin1String("/comm"));
        if (f.open(QIODevice::ReadOnly)) out << QString::fromLocal8Bit(f.readAll()).trimmed();
    }
    out.removeDuplicates();
    return out;
}

void Disks::refreshSpace()
{
    QStringList mounts;
    for (const DiskDrive &d : m_drives) for (const DiskVolume &v : d.volumes) mounts << v.mounts;
    if (mounts.isEmpty()) return;
    QPointer<Disks> self(this);
    QThreadPool::globalInstance()->start([self, mounts] {
        QHash<QString, Space> got;
        for (const QString &m : mounts) {
            const QStorageInfo i(m);
            if (i.isValid() && i.bytesTotal() > 0) got.insert(m, { quint64(i.bytesTotal()), quint64(i.bytesAvailable()) });
        }
        QMetaObject::invokeMethod(qApp, [self, got] { if (self) { self->m_space = got; emit self->changed(); } });
    });
}

QString Disks::sizeText(quint64 bytes)
{
    const QLocale pl(QLocale::Polish, QLocale::Poland);
    static const char *units[] = { "B", "kB", "MB", "GB", "TB" };
    double v = double(bytes);
    int u = 0;
    while (v >= 999.5 && u < 4) { v /= 1000; ++u; }
    return pl.toString(v, 'f', u > 2 && v < 10 ? 1 : 0) + QLatin1Char(' ') + QLatin1String(units[u]);
}

QVariantMap Disks::drive(const QString &id) const
{
    const QVariantList all = drives();
    for (const QVariant &v : all) if (v.toMap().value(QStringLiteral("id")) == id) return v.toMap();
    return {};
}

QVariantList Disks::drives() const
{
    QVariantList out;
    for (const DiskDrive &d : m_drives) {
        QVariantList vols;
        for (const DiskVolume &v : d.volumes) {
            const bool mounted = !v.mounts.isEmpty();
            const Space s = mounted ? m_space.value(v.mounts.constFirst()) : Space();
            const QString detail = m_busy.contains(v.id) ? tr("Otwieranie…") : v.locked ? tr("Zaszyfrowany, %1").arg(sizeText(v.size))
                : !mounted ? tr("Niezamontowany, %1").arg(sizeText(v.size))
                : v.readOnly || !s.total ? sizeText(v.size) : tr("Wolne %1 z %2").arg(sizeText(s.free), sizeText(s.total));
            vols << QVariantMap{ { "id", v.id }, { "label", v.label }, { "detail", detail }, { "mounted", mounted }, { "locked", v.locked },
                                 { "path", mounted ? v.mounts.constFirst() : QString() } };
        }
        out << QVariantMap{ { "id", d.id }, { "name", d.name }, { "kind", d.kind }, { "busy", m_busy.contains(d.id) }, { "volumes", vols } };
    }
    return out;
}
