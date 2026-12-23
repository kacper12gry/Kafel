#include "screenshotdbus.h"
#include "translator.h"

#include <QDateTime>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>

namespace {

void writeAll(int fd, QByteArray bytes)
{
    qsizetype off = 0;
    while (off < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.constData() + off, size_t(bytes.size() - off));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        off += n;
    }
}

QByteArray pixels(const QImage &img)
{
    return QByteArray(reinterpret_cast<const char *>(img.constBits()), qsizetype(img.sizeInBytes()));
}

QVariantMap rawResults(const QImage &img, const QVariantMap &meta)
{
    QVariantMap r = meta;
    r.insert(QStringLiteral("type"), QStringLiteral("raw"));
    r.insert(QStringLiteral("format"), quint32(img.format()));
    r.insert(QStringLiteral("width"), quint32(img.width()));
    r.insert(QStringLiteral("height"), quint32(img.height()));
    r.insert(QStringLiteral("stride"), quint32(img.bytesPerLine()));
    r.insert(QStringLiteral("scale"), double(img.devicePixelRatio()));
    return r;
}

// pierwsze słowo polecenia Exec= (bez env VAR=…), jako pełna ścieżka
QString execBinary(const QString &exec)
{
    const QStringList parts = QProcess::splitCommand(exec);
    int i = 0;
    if (parts.value(0) == QLatin1String("env")) {
        i = 1;
        while (i < parts.size() && parts.at(i).contains(QLatin1Char('='))) ++i;
    }
    const QString bin = parts.value(i);
    if (bin.isEmpty()) return {};
    const QString found = bin.contains(QLatin1Char('/')) ? bin : QStandardPaths::findExecutable(bin);
    return found.isEmpty() ? QString() : QFileInfo(found).canonicalFilePath();
}

// klucze grupy [Desktop Entry] (bez tłumaczeń) – własny odczyt: QSettings psuje wartości z przecinkami i „\”
QHash<QString, QString> desktopEntry(const QString &path)
{
    QHash<QString, QString> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return out;
    bool inGroup = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('['))) { inGroup = line == QLatin1String("[Desktop Entry]"); continue; }
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (!inGroup || eq <= 0 || line.startsWith(QLatin1Char('#'))) continue;
        out.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return out;
}

} // namespace

// ================= wspólne =================

KWinScreenShot::KWinScreenShot(QObject *parent) : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    auto *v2 = new QObject(this);
    new ScreenShot2Adaptor(v2, this);
    auto *v3 = new QObject(this);
    new ScreenShot3Adaptor(v3, this);
    const bool ok2 = bus.registerObject(QStringLiteral("/org/kde/KWin/ScreenShot2"), v2, QDBusConnection::ExportAdaptors)
                     && bus.registerService(QStringLiteral("org.kde.KWin.ScreenShot2"));
    const bool ok3 = bus.registerObject(QStringLiteral("/org/kde/KWin/ScreenShot3"), v3, QDBusConnection::ExportAdaptors)
                     && bus.registerService(QStringLiteral("org.kde.KWin.ScreenShot3"));
    m_active = ok2 || ok3;
    if (m_active) qInfo("kafel: zrzuty ekranu dla Spectacle (org.kde.KWin.ScreenShot2/3)");
    else qWarning("kafel: org.kde.KWin.ScreenShot2/3 zajęte – Spectacle użyje innego kompozytora");
}

// Jak w KWin: proces wywołujący musi mieć plik .desktop z X-KDE-DBUS-Restricted-Interfaces=…interfejs…,
// którego Exec wskazuje ten sam program
bool KWinScreenShot::authorized(const QDBusMessage &msg, const QString &interface)
{
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    const uint pid = bus ? bus->servicePid(msg.service()).value() : 0;
    if (!pid) return false;
    if (pid == uint(::getpid())) return true;
    const QString exe = QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).canonicalFilePath();
    if (exe.isEmpty()) return false;

    static QHash<QString, bool> cache;          // program + interfejs → decyzja (pliki .desktop zmieniają się rzadko)
    const QString key = exe + QLatin1Char('|') + interface;
    if (auto it = cache.constFind(key); it != cache.constEnd()) return *it;
    bool ok = false;
    const QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString &dir : dirs) {
        QDirIterator it(dir, { QStringLiteral("*.desktop") }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext() && !ok) {
            const auto entry = desktopEntry(it.next());
            const QStringList allowed = entry.value(QStringLiteral("X-KDE-DBUS-Restricted-Interfaces"))
                                            .split(QRegularExpression(QStringLiteral("[,;]")), Qt::SkipEmptyParts);
            bool listed = false;
            for (const QString &a : allowed) listed = listed || a.trimmed() == interface;
            if (!listed) continue;
            ok = execBinary(entry.value(QStringLiteral("Exec"))) == exe;
        }
        if (ok) break;
    }
    cache.insert(key, ok);
    if (!ok) qWarning("kafel: %s bez zgody na %s (brak X-KDE-DBUS-Restricted-Interfaces w pliku .desktop)",
                      qUtf8Printable(exe), qUtf8Printable(interface));
    return ok;
}

Screenshots::Options KWinScreenShot::options(const QVariantMap &opts, const QDBusMessage &msg)
{
    Screenshots::Options o;
    o.cursor = opts.value(QStringLiteral("include-cursor"), false).toBool();
    o.decoration = opts.value(QStringLiteral("include-decoration"), false).toBool();
    o.nativeResolution = opts.value(QStringLiteral("native-resolution"), false).toBool();
    if (opts.value(QStringLiteral("hide-caller-windows"), true).toBool()) {
        if (QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface())
            o.hidePid = bus->servicePid(msg.service()).value();
    }
    return o;
}

void KWinScreenShot::run(int version, const QDBusMessage &msg, int pipeFd,
                         const std::function<void(const Screenshots::Options &, Screenshots::Done, Screenshots::Fail)> &capture)
{
    const QString iface = version == 2 ? QStringLiteral("org.kde.KWin.ScreenShot2") : QStringLiteral("org.kde.KWin.ScreenShot3");
    msg.setDelayedReply(true);
    if (!authorized(msg, iface)) {
        if (pipeFd >= 0) ::close(pipeFd);
        QDBusConnection::sessionBus().send(msg.createErrorReply(iface + QStringLiteral(".Error.NoAuthorized"),
                                                                QStringLiteral("The process is not authorized to take a screenshot")));
        return;
    }
    auto fail = [msg, iface, pipeFd](const QString &error, const QString &message) {
        if (pipeFd >= 0) ::close(pipeFd);
        QDBusConnection::sessionBus().send(msg.createErrorReply(iface + QStringLiteral(".Error.") + error, message));
    };
    auto done = [msg, version, pipeFd](const QImage &img, const QVariantMap &meta) {
        const QVariantMap results = rawResults(img, meta);
        if (version == 2) {
            // jak KWin: najpierw odpowiedź z opisem, dane do rury w tle (odbiorca czyta po odpowiedzi)
            QDBusConnection::sessionBus().send(msg.createReply(QVariant(results)));
            std::thread([fd = pipeFd, bytes = pixels(img)] { writeAll(fd, bytes); ::close(fd); }).detach();
        } else {
            const int fd = memfd_create("kafel-screenshot", MFD_CLOEXEC);
            if (fd < 0) {
                QDBusConnection::sessionBus().send(msg.createErrorReply(QStringLiteral("org.kde.KWin.ScreenShot3.Error.FileDescriptor"),
                                                                        QStringLiteral("No valid file descriptor")));
                return;
            }
            writeAll(fd, pixels(img));
            QDBusConnection::sessionBus().send(msg.createReply({ QVariant::fromValue(QDBusUnixFileDescriptor(fd)), QVariant(results) }));
            ::close(fd);
        }
    };
    // opcje są przedostatnim argumentem wejściowym (v2: przed rurą) albo ostatnim (v3)
    QVariantMap optionMap;
    for (const QVariant &a : msg.arguments())
        if (a.canConvert<QDBusArgument>() || a.typeId() == QMetaType::QVariantMap)
            optionMap = qdbus_cast<QVariantMap>(a);
    capture(options(optionMap, msg), done, fail);
}

// ================= ScreenShot2 (rura) =================

#define KAFEL_PIPE(pipe) fcntl((pipe).fileDescriptor(), F_DUPFD_CLOEXEC, 0)

QVariantMap ScreenShot2Adaptor::CaptureWindow(const QString &handle, const QVariantMap &, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg)
{
    m_owner->run(2, msg, KAFEL_PIPE(pipe), [handle](auto o, auto d, auto f) { Screenshots::instance()->captureWindow(handle, o, d, f); });
    return {};
}
QVariantMap ScreenShot2Adaptor::CaptureActiveWindow(const QVariantMap &, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg)
{
    m_owner->run(2, msg, KAFEL_PIPE(pipe), [](auto o, auto d, auto f) { Screenshots::instance()->captureActiveWindow(o, d, f); });
    return {};
}
QVariantMap ScreenShot2Adaptor::CaptureArea(int x, int y, uint width, uint height, const QVariantMap &, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg)
{
    const QRect r(x, y, int(width), int(height));
    m_owner->run(2, msg, KAFEL_PIPE(pipe), [r](auto o, auto d, auto f) { Screenshots::instance()->captureArea(r, o, d, f); });
    return {};
}
QVariantMap ScreenShot2Adaptor::CaptureScreen(const QString &name, const QVariantMap &, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg)
{
    m_owner->run(2, msg, KAFEL_PIPE(pipe), [name](auto o, auto d, auto f) {
        if (name.isEmpty()) { f(QString::fromLatin1(Screenshots::InvalidScreen), QStringLiteral("Invalid screen requested")); return; }
        Screenshots::instance()->captureScreen(name, o, d, f);
    });
    return {};
}
QVariantMap ScreenShot2Adaptor::CaptureActiveScreen(const QVariantMap &, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg)
{
    m_owner->run(2, msg, KAFEL_PIPE(pipe), [](auto o, auto d, auto f) { Screenshots::instance()->captureScreen(QString(), o, d, f); });
    return {};
}
QVariantMap ScreenShot2Adaptor::CaptureInteractive(uint kind, const QVariantMap &, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg)
{
    m_owner->run(2, msg, KAFEL_PIPE(pipe), [kind](auto o, auto d, auto f) { Screenshots::instance()->captureInteractive(kind ? 1 : 0, o, d, f); });
    return {};
}
QVariantMap ScreenShot2Adaptor::CaptureWorkspace(const QVariantMap &, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg)
{
    m_owner->run(2, msg, KAFEL_PIPE(pipe), [](auto o, auto d, auto f) { Screenshots::instance()->captureWorkspace(o, d, f); });
    return {};
}

// ================= ScreenShot3 (deskryptor pamięci) =================

QDBusUnixFileDescriptor ScreenShot3Adaptor::CaptureWindow(const QString &handle, const QVariantMap &, const QDBusMessage &msg, QVariantMap &)
{
    m_owner->run(3, msg, -1, [handle](auto o, auto d, auto f) { Screenshots::instance()->captureWindow(handle, o, d, f); });
    return {};
}
QDBusUnixFileDescriptor ScreenShot3Adaptor::CaptureActiveWindow(const QVariantMap &, const QDBusMessage &msg, QVariantMap &)
{
    m_owner->run(3, msg, -1, [](auto o, auto d, auto f) { Screenshots::instance()->captureActiveWindow(o, d, f); });
    return {};
}
QDBusUnixFileDescriptor ScreenShot3Adaptor::CaptureArea(int x, int y, uint width, uint height, const QVariantMap &, const QDBusMessage &msg, QVariantMap &)
{
    const QRect r(x, y, int(width), int(height));
    m_owner->run(3, msg, -1, [r](auto o, auto d, auto f) { Screenshots::instance()->captureArea(r, o, d, f); });
    return {};
}
QDBusUnixFileDescriptor ScreenShot3Adaptor::CaptureScreen(const QString &name, const QVariantMap &, const QDBusMessage &msg, QVariantMap &)
{
    m_owner->run(3, msg, -1, [name](auto o, auto d, auto f) {
        if (name.isEmpty()) { f(QString::fromLatin1(Screenshots::InvalidScreen), QStringLiteral("Invalid screen requested")); return; }
        Screenshots::instance()->captureScreen(name, o, d, f);
    });
    return {};
}
QDBusUnixFileDescriptor ScreenShot3Adaptor::CaptureActiveScreen(const QVariantMap &, const QDBusMessage &msg, QVariantMap &)
{
    m_owner->run(3, msg, -1, [](auto o, auto d, auto f) { Screenshots::instance()->captureScreen(QString(), o, d, f); });
    return {};
}
QDBusUnixFileDescriptor ScreenShot3Adaptor::CaptureInteractive(uint kind, const QVariantMap &, const QDBusMessage &msg, QVariantMap &)
{
    m_owner->run(3, msg, -1, [kind](auto o, auto d, auto f) { Screenshots::instance()->captureInteractive(kind ? 1 : 0, o, d, f); });
    return {};
}
QDBusUnixFileDescriptor ScreenShot3Adaptor::CaptureWorkspace(const QVariantMap &, const QDBusMessage &msg, QVariantMap &)
{
    m_owner->run(3, msg, -1, [](auto o, auto d, auto f) { Screenshots::instance()->captureWorkspace(o, d, f); });
    return {};
}

// ================= portal Screenshot / PickColor =================

uint ScreenshotPortalAdaptor::Screenshot(const QDBusObjectPath &, const QString &appId, const QString &,
                                         const QVariantMap &options, const QDBusMessage &msg, QVariantMap &)
{
    msg.setDelayedReply(true);
    const bool interactive = options.value(QStringLiteral("interactive")).toBool();
    const bool permitted = options.value(QStringLiteral("permission_store_checked")).toBool();
    auto reply = [msg](uint response, const QVariantMap &results) {
        QDBusConnection::sessionBus().send(msg.createReply({ QVariant(response), QVariant(results) }));
    };
    auto save = [reply](const QImage &image, const QVariantMap &) {
        QString base = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (base.isEmpty()) base = QDir::homePath();
        const QString dir = base + QLatin1Char('/') + tl("Zrzuty ekranu");
        QDir().mkpath(dir);
        const QString path = dir + QLatin1Char('/') + tl("Zrzut ekranu ")
                             + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss-zzz")) + QStringLiteral(".png");
        QImage plain = image;
        plain.setDevicePixelRatio(1.0);
        if (!plain.save(path, "PNG")) { reply(2, {}); return; }
        reply(0, { { QStringLiteral("uri"), QUrl::fromLocalFile(path).toString() } });
    };
    auto cancel = [reply](const QString &, const QString &) { reply(1, {}); };
    qInfo("kafel: portal Screenshot dla %s (%s)", qUtf8Printable(appId.isEmpty() ? QStringLiteral("programu") : appId),
          interactive ? "z wyborem" : permitted ? "bez wyboru – zgoda zapisana" : "wybór na ekranie – brak zgody");    // bez tłumaczenia
    // bez zgody z magazynu uprawnień program nie dostanie ekranu po cichu: wybór obszaru (Enter = cały ekran)
    if (!interactive && permitted) Screenshots::instance()->captureWorkspace(Screenshots::Options(), save, cancel);
    else Screenshots::instance()->captureInteractive(2, Screenshots::Options(), save, cancel);
    return 0;
}

uint ScreenshotPortalAdaptor::PickColor(const QDBusObjectPath &, const QString &, const QString &, const QVariantMap &,
                                        const QDBusMessage &msg, QVariantMap &)
{
    msg.setDelayedReply(true);
    Screenshots::instance()->pickColor(
        [msg](const QColor &c) {
            QDBusArgument color;
            color.beginStructure();
            color << c.redF() << c.greenF() << c.blueF();
            color.endStructure();
            QVariantMap results { { QStringLiteral("color"), QVariant::fromValue(color) } };
            QDBusConnection::sessionBus().send(msg.createReply({ QVariant(0u), QVariant(results) }));
        },
        [msg](const QString &, const QString &) {
            QDBusConnection::sessionBus().send(msg.createReply({ QVariant(1u), QVariant(QVariantMap()) }));
        });
    return 0;
}
