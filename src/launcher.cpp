#include "launcher.h"
#include "appmodel.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

Launcher::Launcher(AppModel *apps, QObject *parent)
    : QObject(parent)
    , m_apps(apps)
    , m_socketName(pickSocketName())
{
}

// Nazwa gniazda Wayland: nie może kolidować z sesją, w której ewentualnie działamy (tryb zagnieżdżony).
QString Launcher::pickSocketName()
{
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR", QDir::tempPath());
    for (int i = 0; i < 32; ++i) {
        const QString name = QStringLiteral("kafel-%1").arg(i);
        if (!QFile::exists(runtime + '/' + name) && !QFile::exists(runtime + '/' + name + ".lock"))
            return name;
    }
    return QStringLiteral("kafel-%1").arg(QCoreApplication::applicationPid());
}

QString Launcher::keyboardLayout() const
{
    QString layout = qEnvironmentVariable("XKB_DEFAULT_LAYOUT");
    if (!layout.isEmpty())
        return layout;
    QFile f("/etc/default/keyboard");
    if (f.open(QIODevice::ReadOnly)) {
        static const QRegularExpression re(R"re(^XKBLAYOUT="?([^"\n]*)"?)re", QRegularExpression::MultilineOption);
        const auto m = re.match(QString::fromUtf8(f.readAll()));
        if (m.hasMatch() && !m.captured(1).isEmpty())
            return m.captured(1).section(',', 0, 0);
    }
    return QStringLiteral("us");
}

bool Launcher::nested() const
{
    const QString p = QGuiApplication::platformName();
    return p == QLatin1String("xcb") || p == QLatin1String("wayland");
}

bool Launcher::start(const QString &program, const QStringList &args)
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("WAYLAND_DISPLAY", m_socketName);
    env.insert("XDG_SESSION_TYPE", "wayland");
    env.insert("XDG_CURRENT_DESKTOP", "Kafel");
    env.insert("QT_QPA_PLATFORM", "wayland");
    env.insert("GDK_BACKEND", "wayland");
    env.insert("MOZ_ENABLE_WAYLAND", "1");
    env.insert("SDL_VIDEODRIVER", "wayland");
    env.insert("ELECTRON_OZONE_PLATFORM_HINT", "wayland");
    for (const char *k : { "QT_QPA_EGLFS_INTEGRATION", "QT_QPA_EGLFS_KMS_CONFIG", "QT_QPA_EGLFS_ALWAYS_SET_MODE" })
        env.remove(k);

    QProcess p;
    p.setProgram(program);
    p.setArguments(args);
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(QDir::homePath());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    const bool ok = p.startDetached();
    if (!ok)
        qWarning("kafel: nie udało się uruchomić %s", qPrintable(program));
    return ok;
}

bool Launcher::launch(const QString &desktopId)
{
    const AppEntry *e = m_apps->find(desktopId);
    if (!e)
        return false;

    // Usuń kody pól (%f, %U, %i ...) – nie przekazujemy plików przy starcie z menu.
    QString cmd = e->exec;
    static const QRegularExpression fieldCodes(QStringLiteral("%[fFuUdDnNickvm]"));
    cmd.replace(fieldCodes, QString());
    cmd.replace(QStringLiteral("%%"), QStringLiteral("%"));
    QStringList parts = QProcess::splitCommand(cmd.simplified());
    if (parts.isEmpty())
        return false;

    if (e->terminal) {
        for (const char *term : { "foot", "konsole", "x-terminal-emulator" }) {
            if (!QStandardPaths::findExecutable(term).isEmpty()) {
                parts.prepend(QStringLiteral("-e"));
                parts.prepend(QString::fromLatin1(term));
                break;
            }
        }
    }
    const QString program = parts.takeFirst();
    return start(program, parts);
}

bool Launcher::run(const QString &commandLine)
{
    QStringList parts = QProcess::splitCommand(commandLine);
    if (parts.isEmpty())
        return false;
    const QString program = parts.takeFirst();
    return start(program, parts);
}

void Launcher::power(const QString &action)
{
    if (action == QLatin1String("logout")) {
        QCoreApplication::quit();
        return;
    }
    if (nested()) {
        // W trybie zagnieżdżonym nie wyłączamy komputera gospodarza.
        qInfo("kafel: (tryb zagnieżdżony) pominięto akcję zasilania: %s", qPrintable(action));
        QCoreApplication::quit();
        return;
    }
    QProcess::startDetached(QStringLiteral("systemctl"), { action });
}
