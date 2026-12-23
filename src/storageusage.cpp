#include "storageusage.h"
#include "translator.h"
#include "disks.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThreadPool>
#include <QUrl>

#include <algorithm>
#include <filesystem>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {

using FileId = QPair<quint64, quint64>;
FileId idOf(const struct stat &st) { return { quint64(st.st_dev), quint64(st.st_ino) }; }

// Przegląda drzewo po deskryptorach (bez chodzenia po dowiązaniach); katalog z listy special liczy się do własnej pozycji
struct Walker {
    const StorageUsage::Stop &stop;
    QHash<FileId, int> special;         // katalog → numer pozycji
    QList<quint64> totals;
    QSet<FileId> linked;                // pliki z kilkoma nazwami, już policzone

    void walk(int parent, const char *name, int place, dev_t device, int depth = 0)
    {
        struct stat st;
        if (*stop || depth > 200 || ::fstatat(parent, name, &st, AT_SYMLINK_NOFOLLOW) != 0) return;
        const bool dir = S_ISDIR(st.st_mode);
        if (dir && st.st_dev != device) return;                         // inny dysk, FUSE, migawka
        if (dir && !special.isEmpty()) place = special.value(idOf(st), place);
        if (!dir && st.st_nlink > 1) {
            if (linked.contains(idOf(st))) return;
            linked.insert(idOf(st));
        }
        totals[place] += quint64(st.st_blocks) * 512;
        if (!dir) return;
        const int fd = ::openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        DIR *d = fd >= 0 ? ::fdopendir(fd) : nullptr;
        if (!d) { if (fd >= 0) ::close(fd); return; }
        while (const dirent *e = ::readdir(d))
            if (qstrcmp(e->d_name, ".") && qstrcmp(e->d_name, "..")) walk(fd, e->d_name, place, device, depth + 1);
        ::closedir(d);
    }
};

}

StorageUsage::StorageUsage(QObject *parent) : QObject(parent) {}
StorageUsage::~StorageUsage() { stop(); if (m_browseStop) *m_browseStop = true; }

QString StorageUsage::sizeText(double bytes) { return Disks::sizeText(quint64(std::max(0.0, bytes))); }
QString StorageUsage::trashPath() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash"); }

QList<StorageUsage::Place> StorageUsage::knownPlaces()
{
    QList<Place> out;
    const std::pair<QStandardPaths::StandardLocation, const char *> dirs[] = {
        { QStandardPaths::DocumentsLocation, tlMark("Dokumenty") }, { QStandardPaths::PicturesLocation, tlMark("Obrazy") }, { QStandardPaths::MoviesLocation, tlMark("Filmy") },
        { QStandardPaths::MusicLocation, tlMark("Muzyka") }, { QStandardPaths::DownloadLocation, tlMark("Pobrane") }, { QStandardPaths::DesktopLocation, tlMark("Pulpit") } };
    for (const auto &[where, name] : dirs) {
        const QString p = QDir::cleanPath(QStandardPaths::writableLocation(where));
        if (!p.isEmpty() && p != QDir::cleanPath(QDir::homePath())) out << Place { QStringLiteral("folder"), tl(name), p };
    }
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    out << Place { QStringLiteral("trash"), tl("Kosz"), trashPath() }
        << Place { QStringLiteral("cache"), tl("Pamięć podręczna programów"), QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) }
        << Place { QStringLiteral("apps"), tl("Dane programów z Flatpaka"), QDir::homePath() + QStringLiteral("/.var/app") }
        << Place { QStringLiteral("apps"), tl("Programy z Flatpaka (tylko Twoje)"), data + QStringLiteral("/flatpak") }
        << Place { QStringLiteral("apps"), tl("Kontenery i maszyny wirtualne"), data + QStringLiteral("/containers") }
        << Place { QStringLiteral("apps"), tl("Gry ze Steama"), data + QStringLiteral("/Steam") };
    return out;
}

QList<StorageUsage::Place> StorageUsage::measureHome(const QString &home, QList<Place> places, const Stop &stop, const std::function<void(const QList<Place> &)> &step)
{
    const int hidden = int(places.size());
    places << Place { QStringLiteral("settings"), tl("Ustawienia i dane pozostałych programów"), home } << Place { QStringLiteral("files"), tl("Pliki bezpośrednio w katalogu domowym"), home };
    struct stat root;
    const int fd = ::open(QFile::encodeName(home).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0 || ::fstat(fd, &root) != 0) { if (fd >= 0) ::close(fd); return places; }
    Walker w { stop, {}, {}, {} };
    for (int i = 0; i < hidden; ++i) {
        struct stat st;
        if (::stat(QFile::encodeName(places.at(i).path).constData(), &st) == 0) w.special.insert(idOf(st), i);
    }
    w.totals = QList<quint64>(places.size(), 0);
    const auto update = [&] { for (int i = 0; i < places.size(); ++i) places[i].size = w.totals.at(i); };
    const QStringList names = QDir(home).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QString &n : names) {
        if (*stop) break;
        const QByteArray raw = QFile::encodeName(n);
        struct stat st;
        if (::fstatat(fd, raw.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
        const bool dir = S_ISDIR(st.st_mode);
        int place = n.startsWith(QLatin1Char('.')) ? hidden : hidden + 1;
        if (dir && place != hidden && !w.special.contains(idOf(st))) {       // własny katalog użytkownika – osobna pozycja
            place = int(places.size());
            places << Place { QStringLiteral("folder"), n, home + QLatin1Char('/') + n };
            w.totals << 0;
        }
        w.walk(fd, raw.constData(), place, root.st_dev);
        if (step) { update(); step(places); }
    }
    ::close(fd);
    update();
    return places;
}

QVariantList StorageUsage::measureFolder(const QString &path, const Stop &stop)
{
    struct Item { QString name; quint64 size; bool dir; };
    QList<Item> items;
    struct stat root;
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0 || ::fstat(fd, &root) != 0) { if (fd >= 0) ::close(fd); return {}; }
    Walker w { stop, {}, { 0 }, {} };
    const QStringList names = QDir(path).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QString &n : names) {
        if (*stop) break;
        const QByteArray raw = QFile::encodeName(n);
        struct stat st;
        if (::fstatat(fd, raw.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
        w.totals[0] = 0;
        w.walk(fd, raw.constData(), 0, root.st_dev);
        items << Item { n, w.totals.at(0), S_ISDIR(st.st_mode) };
    }
    ::close(fd);
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.size != b.size ? a.size > b.size : a.name < b.name; });
    QVariantList out;
    quint64 rest = 0;
    int more = 0;
    for (const Item &i : std::as_const(items)) {
        if (out.size() < 30) out << QVariantMap{ { "name", i.name }, { "path", QString(path + QLatin1Char('/') + i.name) }, { "size", double(i.size) }, { "folder", i.dir } };
        else { rest += i.size; ++more; }
    }
    if (more) out << QVariantMap{ { "name", tl("Pozostałe (%1)").arg(more) }, { "path", QString() }, { "size", double(rest) }, { "folder", false } };
    return out;
}

void StorageUsage::publish(const QList<Place> &places, bool done)
{
    QVariantList list;
    m_trash = 0;
    for (const Place &p : places) {
        if (p.id == QLatin1String("trash")) m_trash = double(p.size);
        if (p.size >= 1000 * 1000) list << QVariantMap{ { "id", p.id }, { "name", p.name }, { "path", p.path }, { "size", double(p.size) } };
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) { return a.toMap().value(QStringLiteral("size")).toDouble() > b.toMap().value(QStringLiteral("size")).toDouble(); });
    m_categories = list;
    m_scanning = !done;
    emit categoriesChanged();
}

void StorageUsage::refresh()
{
    stop();
    m_scanning = true;
    emit categoriesChanged();
    m_scanStop = std::make_shared<std::atomic_bool>(false);
    QThreadPool::globalInstance()->start([self = QPointer<StorageUsage>(this), stop = m_scanStop, known = knownPlaces()] {
        // miejsce na dyskach (statvfs potrafi się zawiesić na zerwanym dysku sieciowym – dlatego nie w wątku okna)
        QVariantList volumes;
        QStringList seen;
        const QStorageInfo home(QDir::homePath());
        const QList<QStorageInfo> mounted = QStorageInfo::mountedVolumes();
        for (const QStorageInfo &v : mounted) {
            const QString device = QString::fromLocal8Bit(v.device()), root = v.rootPath();
            if (!v.isValid() || !v.isReady() || v.isReadOnly() || v.bytesTotal() <= 0 || !device.startsWith(QLatin1String("/dev/")) || device.startsWith(QLatin1String("/dev/loop"))
                || root.startsWith(QLatin1String("/boot")) || root.startsWith(QLatin1String("/efi")) || root.startsWith(QLatin1String("/var/lib/")) || seen.contains(device)) continue;
            seen << device;
            const bool system = root == QLatin1String("/"), hasHome = device == QString::fromLocal8Bit(home.device());
            const QString name = system ? tl("Dysk systemowy") : root == QLatin1String("/home") ? tl("Katalogi domowe") : !v.name().isEmpty() ? v.name() : QFileInfo(root).fileName();
            volumes << QVariantMap{ { "name", name }, { "path", root }, { "detail", QString(device + QStringLiteral(" · ") + QString::fromLatin1(v.fileSystemType())) },
                                    { "total", double(v.bytesTotal()) }, { "free", double(v.bytesAvailable()) }, { "home", hasHome } };
        }
        const auto send = [self, stop](auto what) { QMetaObject::invokeMethod(qApp, [self, stop, what] { if (self && !*stop) what(self.data()); }); };
        send([volumes](StorageUsage *s) { if (volumes != s->m_volumes) { s->m_volumes = volumes; emit s->volumesChanged(); } });
        QElapsedTimer since;
        since.start();
        const QList<Place> all = measureHome(QDir::cleanPath(QDir::homePath()), known, stop, [&](const QList<Place> &now) {
            if (since.elapsed() < 700) return;
            since.restart();
            send([now](StorageUsage *s) { s->publish(now, false); });
        });
        send([all](StorageUsage *s) { s->publish(all, true); });
    });
}

void StorageUsage::stop() { if (m_scanStop) *m_scanStop = true; }

void StorageUsage::browse(const QString &path)
{
    if (m_browseStop) *m_browseStop = true;
    m_folder = path;
    m_items.clear();
    m_browsing = !path.isEmpty();
    emit folderChanged();
    if (path.isEmpty()) return;
    m_browseStop = std::make_shared<std::atomic_bool>(false);
    QThreadPool::globalInstance()->start([self = QPointer<StorageUsage>(this), stop = m_browseStop, path] {
        const QVariantList items = measureFolder(path, stop);
        QMetaObject::invokeMethod(qApp, [self, stop, items] {
            if (!self || *stop) return;
            self->m_items = items;
            self->m_browsing = false;
            emit self->folderChanged();
        });
    });
}

void StorageUsage::open(const QString &path) { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); }

bool StorageUsage::clearTrash(const QString &trash)
{
    std::error_code e;
    const fs::path root = QFile::encodeName(trash).toStdString();
    if (!fs::is_directory(fs::symlink_status(root, e))) return true;    // nie ma kosza albo to dowiązanie – nie ruszamy
    bool ok = true;
    for (const char *sub : { "files", "expunged", "info" }) {
        const fs::path dir = root / sub;
        if (!fs::is_directory(fs::symlink_status(dir, e))) continue;
        for (const fs::directory_entry &entry : fs::directory_iterator(dir, e)) {
            std::error_code err;
            fs::remove_all(entry.path(), err);
            if (err) {
                // katalog wyrzucony razem z prawami „tylko do odczytu”
                std::error_code ignore;
                if (fs::is_directory(entry.symlink_status(ignore))) {
                    fs::permissions(entry.path(), fs::perms::owner_all, fs::perm_options::add, ignore);
                    for (auto it = fs::recursive_directory_iterator(entry.path(), fs::directory_options::skip_permission_denied, ignore); it != fs::recursive_directory_iterator(); it.increment(ignore)) {
                        if (ignore) break;
                        if (fs::is_directory(it->symlink_status(ignore))) fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ignore);
                    }
                }
                err.clear();
                fs::remove_all(entry.path(), err);
            }
            ok = ok && !err;
        }
    }
    fs::remove(root / "directorysizes", e);
    return ok;
}

void StorageUsage::emptyTrash()
{
    if (m_emptying) return;
    m_emptying = true;
    emit categoriesChanged();
    QThreadPool::globalInstance()->start([self = QPointer<StorageUsage>(this), path = trashPath()] {
        const bool ok = clearTrash(path);
        QMetaObject::invokeMethod(qApp, [self, ok] {
            if (!self) return;
            self->m_emptying = false;
            emit self->trashEmptied(ok);
            self->refresh();
        });
    });
}
