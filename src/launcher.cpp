#include "launcher.h"
#include "translator.h"
#include "cursortheme.h"
#include "wallet.h"
#include "xdgactivation.h"
#include "commandline.h"
#include <unistd.h>
#include <algorithm>
#include <csignal>
#include "appmodel.h"
#include "sysconfig.h"
#include "xwayland.h"
#include "distro.h"
#include "autostart.h"
#include "recovery.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>

#include <signal.h>
#include <QFileInfo>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QTimer>

Launcher::Launcher(AppModel *apps, QObject *parent)
    : QObject(parent)
    , m_apps(apps)
    , m_socketName(pickSocketName())
{
    connect(qApp, &QCoreApplication::aboutToQuit, this, &Launcher::terminateChildren);
}

void Launcher::setRecovery(Recovery *recovery)
{
    m_recovery = recovery;
    recovery->processes = [this] { return processes(); };
    if (!Recovery::active()) return;
    QMutexLocker lock(&m_childrenMutex);
    for (const QVariant &v : recovery->saved().value(QStringLiteral("processes")).toList()) {
        const QVariantMap p = v.toMap();
        const qint64 pid = p.value(QStringLiteral("pid")).toLongLong();
        const double start = p.value(QStringLiteral("start")).toDouble();
        if (!Recovery::alive(pid, start)) continue;
        m_children.append(pid);
        m_childInfo.insert(pid, { start, p.value(QStringLiteral("autostart")).toString() });
    }
}

QVariantList Launcher::processes() const
{
    QVariantList out;
    QMutexLocker lock(&m_childrenMutex);
    for (qint64 pid : m_children) {
        const Child c = m_childInfo.value(pid);
        if (Recovery::alive(pid, c.start))
            out << QVariantMap { { QStringLiteral("pid"), double(pid) }, { QStringLiteral("start"), c.start }, { QStringLiteral("autostart"), c.autostart } };
    }
    return out;
}

QList<qint64> Launcher::aliveChildren() const
{
    QList<qint64> out;
    for (qint64 pid : m_children) if (Recovery::alive(pid, m_childInfo.value(pid).start)) out << pid;
    return out;
}

void Launcher::terminateChildren()
{
    QMutexLocker lock(&m_childrenMutex);
    for (qint64 pid : aliveChildren())
        ::kill(pid_t(pid), SIGTERM);
    m_children.clear();
    lock.unlock();
    if (m_xwayland)
        m_xwayland->stop();   // po programach X11; usuwa też gniazdo i blokadę ekranu X
}

QList<qint64> Launcher::childPids() const
{
    QMutexLocker lock(&m_childrenMutex);
    QList<qint64> pids = aliveChildren();
    if (const qint64 x = m_xwaylandPid.load())
        pids.append(x);
    return pids;
}

// Program z własną kopią Qt bywa bez wtyczki Wayland (AppImage)
QString Launcher::qtPlatform() const { return x11Display().isEmpty() ? QStringLiteral("wayland") : QStringLiteral("wayland;xcb"); }

QString Launcher::x11Display() const
{
    return m_xwayland ? m_xwayland->display() : QString();
}

void Launcher::startXWayland()
{
    if (m_xwayland)
        return;
    // w sesji domyślnie włączony; KAFEL_XWAYLAND=0 wyłącza, =1 włącza także poza sesją (testy, okno)
    const QByteArray flag = qgetenv("KAFEL_XWAYLAND");
    if (flag == "0" || (!session() && flag != "1"))
        return;
    m_xwayland = new XWayland(this);
    connect(m_xwayland, &XWayland::runningChanged, this, [this] { m_xwaylandPid.store(m_xwayland->pid()); });
    if (m_xwayland->start(m_socketName))
        emit x11DisplayChanged();
}

// Nazwa gniazda Wayland: nie może kolidować z sesją, w której ewentualnie działamy (tryb zagnieżdżony).
QString Launcher::pickSocketName()
{
    if (Recovery::guarded()) return Recovery::socketName();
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

bool Launcher::session() const
{
    // ustawiane przez kafel-session: Kafel jest głównym środowiskiem (np. w cage na sprzęcie)
    return qEnvironmentVariableIntValue("KAFEL_SESSION") == 1;
}

bool Launcher::nested() const
{
    if (session())
        return false;
    const QString p = QGuiApplication::platformName();
    return p == QLatin1String("xcb") || p == QLatin1String("wayland");
}

void Launcher::startSession()
{
    startXWayland();
    if (!session())
        return;
    // Próba generalna w oknie / testy na działającym pulpicie (KAFEL_SAFE_POWER): nie ruszamy środowiska
    // D-Bus/systemd prawdziwej sesji, nie rejestrujemy agenta polkit i nie uruchamiamy autostartu.
    if (qEnvironmentVariableIntValue("KAFEL_SAFE_POWER") == 1) {
        qInfo("kafel: tryb bezpieczny – pomijam środowisko D-Bus, agenta polkit i autostart");
        return;
    }

    // Usługi uruchamiane przez D-Bus/systemd (portale, aplikacje aktywowane) mają trafić do Kafla.
    // Ale nie wtedy, gdy na tym samym koncie działa inna sesja graficzna (Kafel z konsoli obok Plasmy):
    // środowisko systemd jest wspólne i jej programy otwierałyby się w Kaflu albo wcale.

    // własna magistrala Kafla (kafel-session obok innej sesji): środowisko aktywacji tylko na niej, bez systemd
    const bool privateBus = qEnvironmentVariableIntValue("KAFEL_PRIVATE_BUS") == 1;
    const bool shareEnv = privateBus || !otherGraphicalSession();
    bool targetStarted = false;
    m_scopes = shareEnv && !privateBus;
    if (privateBus)
        qInfo("kafel: prywatna magistrala D-Bus (obok innej sesji graficznej) – własne portale Kafla");
    else if (!shareEnv)
        qInfo("kafel: działa inna sesja graficzna tego użytkownika – nie zmieniam wspólnego środowiska systemd/D-Bus "
              "(okna plików i programy aktywowane przez D-Bus mogą otwierać się tam)");    // bez tłumaczenia
    const QStringList vars = {
        QStringLiteral("WAYLAND_DISPLAY=") + m_socketName,
        QStringLiteral("XDG_CURRENT_DESKTOP=Kafel"),
        QStringLiteral("XDG_SESSION_DESKTOP=kafel"),
        QStringLiteral("XDG_SESSION_TYPE=wayland"),
        QStringLiteral("QT_QPA_PLATFORM=") + qtPlatform(),
    };
    QStringList allVars = vars;
    // programy X11 (także aktywowane przez D-Bus) trafiają do XWaylanda Kafla, nie do ekranu hosta
    allVars << QStringLiteral("DISPLAY=") + x11Display();
    // motyw Qt także dla usług aktywowanych przez D-Bus/systemd (np. portal okien plików, Dolphin z D-Bus)
    const QString qtTheme = qEnvironmentVariable("KAFEL_APP_QT_PLATFORMTHEME");
    if (!qtTheme.isEmpty())
        allVars << QStringLiteral("QT_QPA_PLATFORMTHEME=") + qtTheme;
    if (Recovery::guarded()) allVars << QStringLiteral("QT_WAYLAND_RECONNECT=1");       // także portal okien plików przeżywa awarię
    if (privateBus && !QStandardPaths::findExecutable("dbus-update-activation-environment").isEmpty()) {
        // bez --systemd: systemd jest wspólny. Synchronicznie – agent polkit i autostart (programy Qt/GTK pytają
        // portal o ustawienia) zaraz uruchomią xdg-desktop-portal, który musi już widzieć XDG_CURRENT_DESKTOP=Kafel
        QProcess upd;
        upd.start(QStringLiteral("dbus-update-activation-environment"), allVars);
        upd.waitForFinished(3000);
        restartForeignPortal();
    } else if (shareEnv && !QStandardPaths::findExecutable("dbus-update-activation-environment").isEmpty()) {
        // zapamiętaj poprzednie wartości (przywrócenie przy końcu sesji, także po awarii przez kafel-session)
        // (po awarii Kafla w tej sesji: migawka już jest, a środowisko wskazuje na nas)
        QProcess show;
        const bool saved = Recovery::active() && QFile::exists(activationSnapshotPath());
        if (!saved) show.start(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("show-environment") });
        if (!saved && show.waitForFinished(3000) && show.exitCode() == 0) {
            QJsonObject before;
            const QString out = QString::fromUtf8(show.readAllStandardOutput());
            for (const QString &v : allVars) {
                const QString name = v.section(QLatin1Char('='), 0, 0);
                QJsonValue old = QJsonValue::Null;
                for (const QString &line : out.split(QLatin1Char('\n')))
                    if (line.startsWith(name + QLatin1Char('='))) old = line.mid(name.size() + 1);
                before.insert(name, old);
            }
            QJsonObject snap { { "socket", m_socketName }, { "before", before } };
            QDir().mkpath(QFileInfo(activationSnapshotPath()).absolutePath());
            QFile f(activationSnapshotPath());
            if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(snap).toJson());
        }
        // synchronicznie: usługi uruchamiane zaraz potem (portale) muszą już widzieć WAYLAND_DISPLAY Kafla
        QProcess upd;
        upd.start(QStringLiteral("dbus-update-activation-environment"), QStringList{ QStringLiteral("--systemd") } + allVars);
        upd.waitForFinished(3000);
        targetStarted = startSessionTarget();
    }

    // portfel uruchomiony przez PAM – przed wszystkim, co może zapytać o hasło. Obok innej sesji nie: tamta ma już swój
    // portfel, a dwa zapisywałyby ten sam plik
    if (shareEnv && !privateBus && !Recovery::active()) Wallet::sendEnvironment(allVars);

    // Agent polkit (okna z prośbą o hasło administratora); KAFEL_SKIP_AGENT=1 – testy sesji na działającym pulpicie
    if (qEnvironmentVariableIntValue("KAFEL_SKIP_AGENT") != 1) emit polkitAgentWanted();

    if (Recovery::active()) resumeAutostart();
    else runAutostart(targetStarted);
    if (shareEnv) startKded();      // na prywatnej magistrali i tak włączyłby go pierwszy otwarty plik
}

// Demon KDE (kded6): programy KDE włączają go przez D-Bus i czekają, aż wstanie – w Plazmie działa od zalogowania, a tu
// pierwszy plik otwarty z Dolphina czekał na jego start. Uruchamiamy go w tle chwilę po starcie sesji; bez KDE – nic.
void Launcher::startKded()
{
    QTimer::singleShot(3000, qApp, [] {
        QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
                                                          QStringLiteral("org.freedesktop.DBus"), QStringLiteral("StartServiceByName"));
        msg << QStringLiteral("org.kde.kded6") << 0u;
        QDBusConnection::sessionBus().asyncCall(msg);
    });
}

void Launcher::restartAudioManager()
{
    qInfo("kafel: dźwięk: pętle ról WirePlumbera połączone ze sobą – uruchamiam go od nowa");
    QProcess::startDetached(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("--no-block"),
                                                           QStringLiteral("try-restart"), QStringLiteral("wireplumber.service") });
}

void Launcher::startForeignPolkitAgent(const QString &reason)
{
    const QString agent = findPolkitAgent();
    if (agent.isEmpty()) {
        qWarning("kafel: agent polkit niedostępny (%s) – okna z hasłem administratora się nie pojawią", qPrintable(reason));
        return;
    }
    qInfo("kafel: własny agent polkit niedostępny (%s) – uruchamiam %s", qPrintable(reason), qPrintable(agent));
    start(agent, {});
}

// Agent polkit (KDE, GNOME, LXQt, MATE, Xfce) – ścieżki różnią się między dystrybucjami (libexec Fedory/openSUSE,
// /usr/lib Archa, multiarch Debiana), więc szukamy po nazwach w katalogach pomocniczych.
QString Launcher::findPolkitAgent()
{
    struct Candidate { const char *name; QStringList subdirs; };
    const Candidate candidates[] = {
        { "polkit-kde-authentication-agent-1", { QStringLiteral("kf6"), QStringLiteral("kf5") } },
        { "polkit-gnome-authentication-agent-1", { QStringLiteral("polkit-gnome"), QStringLiteral("policykit-1-gnome") } },
        { "lxqt-policykit-agent", {} },
        { "polkit-mate-authentication-agent-1", { QStringLiteral("mate-polkit") } },
        { "xfce-polkit", { QStringLiteral("xfce-polkit") } },
    };
    for (const Candidate &c : candidates) {
        const QString p = Distro::findHelper(QLatin1String(c.name), c.subdirs);
        if (!p.isEmpty()) return p;
    }
    return {};
}

// XDG Autostart: ~/.config/autostart nadpisuje /etc/xdg/autostart. Pomijamy wpisy tylko dla innych środowisk.
void Launcher::runAutostart(bool systemdSession)
{
    // Programy, które bez XWaylanda tylko padają (xwaylandvideobridge: okna Wayland dla programów X11 –
    // udostępnianie ekranu robi i tak portal Kafla)
    static const QStringList needsX11 { QStringLiteral("xwaylandvideobridge") };
    const bool haveX11 = !x11Display().isEmpty();
    for (const Autostart::Entry &e : Autostart::entries()) {
        if (!e.enabled) {
            qInfo("kafel: autostart %s – wyłączony%s", qPrintable(e.file), e.hiddenEverywhere ? "" : " w Kaflu");
            continue;
        }
        if (systemdSession && e.systemd) {
            qInfo("kafel: autostart %s – uruchamia go systemd", qPrintable(e.file));
            continue;
        }
        const QString program = QFileInfo(e.command.value(0)).fileName();
        if (!haveX11 && needsX11.contains(program)) {
            qInfo("kafel: autostart %s – pominięty (wymaga XWaylanda)", qPrintable(e.file));
            continue;
        }
        if (Wallet::replacesAutostart(program)) continue;               // zrobione w startSession
        if (e.file == QLatin1String("geoclue-demo-agent.desktop")) continue;      // o położenie pyta Kafel (LocationAgent); dwóch agentów by się wypierało
        qInfo("kafel: autostart %s", qPrintable(e.file));
        const QString id = m_apps->idForAutostart(e.file, program);
        if (runCommand(e.command, id, e.file) && !id.isEmpty()) m_autostarted << id;
    }
}

void Launcher::resumeAutostart()
{
    if (!m_recovery->relaunch()) return;
    // te programy uruchamiamy tutaj, a nie przy przywracaniu okien (WindowRestore pyta o autostarted)
    const auto idOf = [this](const Autostart::Entry &e) { return m_apps->idForAutostart(e.file, QFileInfo(e.command.value(0)).fileName()); };
    const QList<Autostart::Entry> entries = Autostart::entries();
    for (const QVariant &v : m_recovery->saved().value(QStringLiteral("processes")).toList())
        for (const Autostart::Entry &e : entries)
            if (e.enabled && e.file == v.toMap().value(QStringLiteral("autostart")).toString())
                if (const QString id = idOf(e); !id.isEmpty()) m_autostarted << id;
    // Programy GTK i Electron kończą się dopiero, gdy zauważą zerwane połączenie – chwila zwłoki, żeby ich nie przeoczyć
    QTimer::singleShot(2000, this, [this, entries, idOf] {
        for (const QVariant &v : m_recovery->saved().value(QStringLiteral("processes")).toList()) {
            const QVariantMap p = v.toMap();
            const QString file = p.value(QStringLiteral("autostart")).toString();
            if (file.isEmpty() || Recovery::alive(p.value(QStringLiteral("pid")).toLongLong(), p.value(QStringLiteral("start")).toDouble())) continue;
            const auto e = std::find_if(entries.begin(), entries.end(), [&](const Autostart::Entry &x) { return x.file == file && x.enabled; });
            if (e == entries.end()) continue;
            qInfo("kafel: autostart %s – ponownie po awarii", qPrintable(file));
            runCommand(e->command, idOf(*e), file);
        }
    });
}

// Jednostka „app-Kafel-<program>-<PID>.scope” (jak w GNOME i Plazmie). Po jej nazwie xdg-desktop-portal rozpoznaje programy
// spoza Flatpaka – bez niej odmawia im skrótów globalnych i nie pamięta zgód. Tylko gdy Kafel jest jedyną sesją graficzną:
// proces spoza jednostki sesji polkit przypisuje głównej sesji użytkownika, więc obok Plazmy hasło wyskakiwałoby tam.
struct UnitProperty { QString name; QDBusVariant value; };
struct UnitAux { QString name; QList<UnitProperty> properties; };
Q_DECLARE_METATYPE(UnitProperty)
Q_DECLARE_METATYPE(UnitAux)
QDBusArgument &operator<<(QDBusArgument &a, const UnitProperty &p) { a.beginStructure(); a << p.name << p.value; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, UnitProperty &p) { a.beginStructure(); a >> p.name >> p.value; a.endStructure(); return a; }
QDBusArgument &operator<<(QDBusArgument &a, const UnitAux &p) { a.beginStructure(); a << p.name << p.properties; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, UnitAux &p) { a.beginStructure(); a >> p.name >> p.properties; a.endStructure(); return a; }

void Launcher::moveToScope(const QString &appId, qint64 pid)
{
    qDBusRegisterMetaType<UnitProperty>();
    qDBusRegisterMetaType<QList<UnitProperty>>();
    qDBusRegisterMetaType<UnitAux>();
    qDBusRegisterMetaType<QList<UnitAux>>();
    QString name;
    for (const char c : appId.toUtf8()) {                     // jak systemd-escape: „-” rozdziela części nazwy
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == ':' || (c == '.' && !name.isEmpty())) name += QLatin1Char(c);
        else name += QStringLiteral("\\x%1").arg(uint(uchar(c)), 2, 16, QLatin1Char('0'));
    }
    name.truncate(200);                                      // systemd: nazwa jednostki do 255 znaków
    const QString unit = QStringLiteral("app-Kafel-%1-%2.scope").arg(name).arg(pid);
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                                              QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("StartTransientUnit"));
    const QList<UnitProperty> props {
        { QStringLiteral("PIDs"), QDBusVariant(QVariant::fromValue(QList<uint>{ uint(pid) })) },
        { QStringLiteral("Slice"), QDBusVariant(QStringLiteral("app.slice")) },
        { QStringLiteral("CollectMode"), QDBusVariant(QStringLiteral("inactive-or-failed")) },
    };
    msg << unit << QStringLiteral("fail") << QVariant::fromValue(props) << QVariant::fromValue(QList<UnitAux>());
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 2000), qApp);
    connect(w, &QDBusPendingCallWatcher::finished, w, [w, unit, pid] {
        const bool refused = w->isError();
        if (refused) qWarning("kafel: %s: %s", qPrintable(unit), qPrintable(w->error().message()));
        w->deleteLater();
        // Odpowiedź znaczy tylko „zadanie przyjęte” – proces trafia do jednostki chwilę później. Budzimy go, gdy już w niej
        // jest (najdłużej po sekundzie) i gdy naprawdę się zatrzymał: wcześniejszy SIGCONT przepadłby i stałby na zawsze.
        auto *t = new QTimer(qApp);
        t->setInterval(5);
        connect(t, &QTimer::timeout, t, [t, unit, pid, left = refused ? 0 : 200]() mutable {
            QFile stat(QStringLiteral("/proc/%1/stat").arg(pid)), group(QStringLiteral("/proc/%1/cgroup").arg(pid));
            const QByteArray line = stat.open(QIODevice::ReadOnly) ? stat.readAll() : QByteArray();
            const char state = line.isEmpty() ? 'X' : line.mid(line.lastIndexOf(')') + 2, 1).at(0);
            if (state != 'X' && state != 'Z') {
                if (left > 0) --left;
                const bool inside = group.open(QIODevice::ReadOnly) && group.readAll().contains(unit.toUtf8());
                if (state != 'T' || (!inside && left > 0)) return;
                ::kill(pid_t(pid), SIGCONT);
            }
            t->deleteLater();
        });
        t->start();
    });
}

QProcessEnvironment Launcher::clientEnvironment() const
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove("XDG_ACTIVATION_TOKEN");
    env.remove("DESKTOP_STARTUP_ID");
    env.insert("WAYLAND_DISPLAY", m_socketName);
    env.insert("XDG_SESSION_TYPE", "wayland");
    env.insert("XDG_CURRENT_DESKTOP", "Kafel");
    env.insert("QT_QPA_PLATFORM", qtPlatform());
    // po awarii Kafla programy Qt łączą się z następnym (kafel-guard trzyma gniazdo) zamiast się kończyć
    if (Recovery::guarded()) env.insert("QT_WAYLAND_RECONNECT", "1");
    // Wayland najpierw, ale program, który go nie obsługuje, ma jeszcze XWaylanda. SDL wybiera sam (starsze nie zna listy)
    const QString x11 = x11Display();
    env.insert("GDK_BACKEND", x11.isEmpty() ? "wayland" : "wayland,x11");
    env.insert("MOZ_ENABLE_WAYLAND", "1");
    if (x11.isEmpty()) env.insert("SDL_VIDEODRIVER", "wayland");
    env.insert("ELECTRON_OZONE_PLATFORM_HINT", "wayland");
    // programy, które rysują kursor same
    if (const QString cursor = CursorTheme::name(); !cursor.isEmpty()) env.insert("XCURSOR_THEME", cursor);
    env.insert("XCURSOR_SIZE", QString::number(CursorTheme::baseSize()));
    // Programy X11: ekran XWaylanda Kafla. Bez niego w sesji usuwamy DISPLAY (np. Xwayland cage),
    // żeby okna nie trafiały na niewidoczny ekran hosta.
    if (!x11.isEmpty()) {
        env.insert("DISPLAY", x11);
        env.insert("_JAVA_AWT_WM_NONREPARENTING", "1");   // Java (AWT/Swing) bez tego rysuje puste okna
    } else if (session()) {
        env.remove("DISPLAY");
    }
    // motyw Qt aplikacji (np. „kde” – kolory z kdeglobals); sam Kafel go nie ładuje
    SystemConfig::applyQtEnvironment(env);
    // zmienne dotyczące samego Kafla nie mogą trafić do aplikacji
    for (const QString &k : env.keys())
        if (k.startsWith("KAFEL_") || k.startsWith("QT_QPA_EGLFS") || k == "QT_WAYLAND_CLIENT_BUFFER_INTEGRATION"
            || k == "QT_WAYLAND_HARDWARE_INTEGRATION" || k == "QT_WAYLAND_DISABLE_WINDOWDECORATION"
            || k == "QT_SCALE_FACTOR")      // skala Kafla nie może podwójnie skalować aplikacji
            env.remove(k);
    return env;
}

bool Launcher::start(const QString &program, const QStringList &args, bool activate, const QString &appId, const QString &autostart)
{
    QProcessEnvironment env = clientEnvironment();
    if (activate) {
        if (XdgActivation *xa = XdgActivation::instance()) {
            const QString token = xa->issueToken(QFileInfo(program).fileName());
            env.insert("XDG_ACTIVATION_TOKEN", token);
            env.insert("DESKTOP_STARTUP_ID", token);       // starsze GTK / programy X11
        }
    }

    // Własna jednostka systemd: proces zatrzymuje się sam jeszcze przed uruchomieniem programu, a moveToScope go budzi.
    // Inaczej to, co program zrobi na początku (np. procesy potomne), zostawałoby poza jednostką. Brak programu – zwykłą
    // drogą, żeby błąd był od razu.
    const bool scope = m_scopes && !appId.isEmpty() && !QStandardPaths::findExecutable(program).isEmpty();

    QProcess p;
    p.setProgram(scope ? QStringLiteral("/bin/sh") : program);
    p.setArguments(scope ? QStringList{ QStringLiteral("-c"), QStringLiteral("kill -STOP $$; exec \"$@\""), QStringLiteral("sh"), program } + args : args);
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(QDir::homePath());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    qint64 pid = 0;
    const bool ok = p.startDetached(&pid);
    if (ok) {
        QMutexLocker lock(&m_childrenMutex);
        m_children = aliveChildren();
        m_childInfo.removeIf([this](auto it) { return !m_children.contains(it.key()); });
        m_children.append(pid);
        m_childInfo.insert(pid, { Recovery::startTime(pid), autostart });
        if (scope) moveToScope(appId, pid);
        lock.unlock();
        if (m_recovery) m_recovery->processesChanged();
    }
    else
        qWarning("kafel: nie udało się uruchomić %s", qPrintable(program));
    return ok;
}

// Pierwszy zainstalowany terminal i to, co poprzedza w nim polecenie
static QStringList terminalCommand()
{
    static const QList<QStringList> known {
        { "xdg-terminal-exec" }, { "foot", "-e" }, { "konsole", "-e" }, { "ptyxis", "--" }, { "kitty" }, { "alacritty", "-e" }, { "ghostty", "-e" },
        { "wezterm", "start", "--" }, { "gnome-terminal", "--" }, { "kgx", "--" }, { "xfce4-terminal", "-x" }, { "x-terminal-emulator", "-e" }, { "xterm", "-e" },
    };
    for (const QStringList &t : known) if (!QStandardPaths::findExecutable(t.first()).isEmpty()) return t;
    return {};
}

bool Launcher::launch(const QString &desktopId, bool activate)
{
    const AppEntry *e = m_apps->find(desktopId);
    if (!e)
        return false;
    QStringList parts = CommandLine::fromExec(e->exec, e->name, e->icon, e->file);
    if (parts.isEmpty())
        return false;
    if (e->terminal) {
        const QStringList terminal = terminalCommand();
        if (terminal.isEmpty()) {
            emit launchFailed(e->name, tl("Ten program działa w terminalu, a żaden terminal nie jest zainstalowany."));
            return false;
        }
        parts = terminal + parts;
    }
    const QString program = parts.takeFirst();
    if (const QString store = Wallet::passwordStoreArgument(program, parts); !store.isEmpty()) parts.prepend(store);
    if (start(program, parts, activate, e->id)) return true;
    emit launchFailed(e->name, tl("Nie znaleziono programu: ") + program);
    return false;
}

bool Launcher::openFile(const QString &path)
{
    if (path.isEmpty() || !QFileInfo::exists(path)) return false;
    return start(QStringLiteral("xdg-open"), { path }, true);
}

bool Launcher::run(const QString &commandLine) { return runCommand(CommandLine::words(commandLine)); }

bool Launcher::runCommand(QStringList command, const QString &appId, const QString &autostart)
{
    if (command.isEmpty())
        return false;
    QString program = command.takeFirst();
    // programy Kafla (kafel-settings) leżą obok kafel także przed instalacją (build-host/)
    if (!program.contains('/')) {
        const QString local = QCoreApplication::applicationDirPath() + QLatin1Char('/') + program;
        if (program.startsWith(QLatin1String("kafel")) && QFileInfo(local).isExecutable())
            program = local;       // programy Kafla: ta sama wersja co uruchomiony Kafel (także z build-host/)
    }
    return start(program, command, true, appId, autostart);
}

void Launcher::writeWmState(const QString &json) const
{
    const QString path = qEnvironmentVariable("KAFEL_WM_STATE");
    if (path.isEmpty()) return;
    QFile f(path + QStringLiteral(".tmp"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(json.toUtf8());
    f.close();
    QFile::remove(path);
    f.rename(path);          // czytelnik nigdy nie widzi połowy pliku
}

static bool ownProcess(qint64 pid)
{
    if (pid <= 1 || pid == QCoreApplication::applicationPid()) return false;
    QFile f(QStringLiteral("/proc/%1/status").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return false;
    for (const QByteArray &l : f.readAll().split('\n'))
        if (l.startsWith("Uid:")) return l.split('\t').value(1).toUInt() == ::getuid();
    return false;
}

bool Launcher::killPid(qint64 pid)
{
    if (!ownProcess(pid)) return false;
    qInfo("kafel: kończę program PID %lld", pid);
    return ::kill(pid_t(pid), SIGKILL) == 0;
}

qint64 Launcher::processMemory(qint64 pid) const
{
    QFile f(QStringLiteral("/proc/%1/statm").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return 0;
    const QList<QByteArray> parts = f.readAll().split(' ');
    return parts.size() > 1 ? parts[1].trimmed().toLongLong() * ::sysconf(_SC_PAGESIZE) : 0;
}

void Launcher::power(const QString &action, bool interactive)
{
    if (action == QLatin1String("logout")) {
        requestQuit();
        return;
    }
    if (nested() || qEnvironmentVariableIntValue("KAFEL_SAFE_POWER") == 1) {
        // W trybie zagnieżdżonym / próbnym nie wyłączamy komputera gospodarza.
        qInfo("kafel: (tryb zagnieżdżony) pominięto akcję zasilania: %s", qPrintable(action));
        requestQuit();
        return;
    }
    // Prosto do logind: „interactive” pozwala agentowi polkit zapytać o hasło (inni zalogowani, blokada
    // wyłączenia przez aktualizację), a odmowa wraca z opisem – systemctl w tle zawiódłby po cichu.
    static const QHash<QString, QString> methods {
        { QStringLiteral("suspend"), QStringLiteral("Suspend") },
        { QStringLiteral("hibernate"), QStringLiteral("Hibernate") },
        { QStringLiteral("suspend-then-hibernate"), QStringLiteral("SuspendThenHibernate") },
        { QStringLiteral("reboot"), QStringLiteral("Reboot") },
        { QStringLiteral("poweroff"), QStringLiteral("PowerOff") },
    };
    const QString method = methods.value(action);
    if (method.isEmpty()) return;
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                                              QStringLiteral("org.freedesktop.login1.Manager"), method);
    msg << interactive;
    msg.setInteractiveAuthorizationAllowed(interactive);
    // długi czas: odpowiedź przychodzi dopiero po wpisaniu hasła w oknie polkit
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 5 * 60 * 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, action, interactive](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (!w->isError()) return;
        qWarning("kafel: %s: %s", qPrintable(action), qPrintable(w->error().message()));
        if (interactive) emit powerFailed(w->error().message());
    });
}

// ---------- koniec sesji i wspólne środowisko ----------
void Launcher::requestQuit()
{
    ::kill(::getpid(), SIGTERM);       // obsługa w main (endSession) – jedna droga dla każdego zakończenia
}

bool Launcher::otherGraphicalSession()
{
    if (qEnvironmentVariableIntValue("KAFEL_SHARE_ENV") == 1) return false;     // wymuszenie (testy)
    const QString self = qEnvironmentVariable("XDG_SESSION_ID");
    QProcess list;
    list.start(QStringLiteral("loginctl"), { QStringLiteral("list-sessions"), QStringLiteral("--no-legend") });
    if (!list.waitForFinished(3000) || list.exitCode() != 0) return false;
    const QString uid = QString::number(::getuid());
    for (const QString &line : QString::fromUtf8(list.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList f = line.simplified().split(QLatin1Char(' '));
        if (f.size() < 2 || f[1] != uid || f[0] == self) continue;
        QProcess show;
        show.start(QStringLiteral("loginctl"), { QStringLiteral("show-session"), f[0], QStringLiteral("-p"), QStringLiteral("Type"),
                                                 QStringLiteral("-p"), QStringLiteral("State"), QStringLiteral("-p"), QStringLiteral("Class") });
        if (!show.waitForFinished(3000)) continue;
        const QString p = QString::fromUtf8(show.readAllStandardOutput());
        const bool graphical = p.contains(QLatin1String("Type=wayland")) || p.contains(QLatin1String("Type=x11"));
        const bool alive = p.contains(QLatin1String("State=active")) || p.contains(QLatin1String("State=online"));
        if (graphical && alive && p.contains(QLatin1String("Class=user"))) return true;
    }
    return false;
}

QString Launcher::activationSnapshotPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/kafel/activation-env.json");
}

void Launcher::restoreActivationEnvironment()
{
    QFile f(activationSnapshotPath());
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject snap = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    // tylko gdy wspólne środowisko dalej wskazuje na nas (inna sesja mogła je już nadpisać swoim)
    QProcess show;
    show.start(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("show-environment") });
    if (!show.waitForFinished(3000)) return;
    const QString cur = QString::fromUtf8(show.readAllStandardOutput());
    if (!cur.split(QLatin1Char('\n')).contains(QStringLiteral("WAYLAND_DISPLAY=") + snap.value(QStringLiteral("socket")).toString())) {
        qInfo("kafel: wspólne środowisko już zmienione przez inną sesję – zostawiam");
        f.remove();
        return;
    }
    QStringList set, unset;
    const QJsonObject before = snap.value(QStringLiteral("before")).toObject();
    for (auto it = before.begin(); it != before.end(); ++it) {
        if (it.value().isString()) set << it.key() + QLatin1Char('=') + it.value().toString();
        else unset << it.key();
    }
    if (!set.isEmpty() && !QStandardPaths::findExecutable(QStringLiteral("dbus-update-activation-environment")).isEmpty()) {
        QProcess p;
        p.start(QStringLiteral("dbus-update-activation-environment"), QStringList{ QStringLiteral("--systemd") } + set);
        p.waitForFinished(3000);
    }
    if (!unset.isEmpty()) {
        QProcess p;
        p.start(QStringLiteral("systemctl"), QStringList{ QStringLiteral("--user"), QStringLiteral("unset-environment") } + unset);
        p.waitForFinished(3000);
    }
    f.remove();             // dopiero teraz: przerwane przywracanie powtórzy następny start albo kafel-session
    qInfo("kafel: przywrócono wspólne środowisko systemd/D-Bus sprzed sesji");
}

int Launcher::quitRunning()
{
    int n = 0;
    const uid_t me = ::getuid();
    for (const QString &pid : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs)) {
        bool ok = false;
        const qint64 p = pid.toLongLong(&ok);
        if (!ok || p == ::getpid()) continue;
        if (QFileInfo(QStringLiteral("/proc/") + pid).ownerId() != me) continue;
        if (CommandLine::programName(p) != QLatin1String("kafel")) continue;
        if (::kill(pid_t(p), SIGTERM) == 0) ++n;
    }
    return n;
}

// Prywatna magistrala: xdg-desktop-portal uruchomiony, zanim magistrala znała XDG_CURRENT_DESKTOP=Kafel (np. przez
// program startujący razem z Kaflem), nie wybierze backendu Kafla – udostępnianie ekranu nie pokaże okna wyboru.
// To nasz proces (dziecko prywatnej magistrali), więc zamykamy go; następne wywołanie portalu uruchomi go od nowa.
void Launcher::restartForeignPortal()
{
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    if (!bus) return;
    const QString name = QStringLiteral("org.freedesktop.portal.Desktop");
    if (!bus->isServiceRegistered(name).value()) return;
    const uint pid = bus->servicePid(name).value();
    if (!pid) return;
    QFile env(QStringLiteral("/proc/%1/environ").arg(pid));
    if (!env.open(QIODevice::ReadOnly)) return;
    if (env.readAll().split('\0').contains("XDG_CURRENT_DESKTOP=Kafel")) return;
    qInfo("kafel: xdg-desktop-portal (pid %u) wystartował bez XDG_CURRENT_DESKTOP=Kafel – uruchomi się ponownie", pid);
    ::kill(pid_t(pid), SIGTERM);
}

QStringList Launcher::privateBusBlocked()
{
    return {
        QStringLiteral("org.gtk.vfs.Daemon"),                    // montuje $XDG_RUNTIME_DIR/gvfs
        QStringLiteral("org.gnome.keyring"),                     // gniazdo w $XDG_RUNTIME_DIR/keyring
        QStringLiteral("org.freedesktop.secrets"),               // magazyn haseł – jeden na konto
        QStringLiteral("org.kde.kwalletd5"),
        QStringLiteral("org.kde.kwalletd6"),
        QStringLiteral("org.kde.secretservicecompat"),
        QStringLiteral("org.kde.secretprompter"),
    };
}

QString Launcher::writePrivateBusConfig()
{
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty()) return {};
    const QString dir = runtime + QStringLiteral("/kafel-bus");
    const QString services = dir + QStringLiteral("/services");
    QDir().mkpath(services);
    // Portal dokumentów jest konieczny (bez niego xdg-desktop-portal nie startuje), ale montuje FUSE w
    // $XDG_RUNTIME_DIR/doc – tym samym, którego używają flatpaki Plasmy (przy wyjściu by go odmontował).
    // Nasz dostaje własny katalog runtime: montuje się obok, nie we wspólnym miejscu.
    {
        QString exec;
        for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
            QFile sys(d + QStringLiteral("/dbus-1/services/org.freedesktop.portal.Documents.service"));
            if (!sys.open(QIODevice::ReadOnly)) continue;
            for (const QString &l : QString::fromUtf8(sys.readAll()).split(QLatin1Char('\n')))
                if (l.startsWith(QLatin1String("Exec="))) exec = l.mid(5).trimmed();
            if (!exec.isEmpty()) break;
        }
        const QString docRuntime = dir + QStringLiteral("/doc-runtime");
        QDir().mkpath(docRuntime);
        QFile::setPermissions(docRuntime, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QFile f(services + QStringLiteral("/org.freedesktop.portal.Documents.service"));
        if (!f.open(QIODevice::WriteOnly)) return {};
        f.write(QStringLiteral("[D-BUS Service]\nName=org.freedesktop.portal.Documents\nExec=%1\n")
                    .arg(exec.isEmpty() ? QStringLiteral("/bin/false")
                                        : QStringLiteral("/usr/bin/env XDG_RUNTIME_DIR=%1 %2").arg(docRuntime, exec)).toUtf8());
    }
    // zaślepki: katalog usług z pierwszeństwem przed systemowymi, aktywacja kończy się błędem
    for (const QString &name : privateBusBlocked()) {
        QFile f(services + QLatin1Char('/') + name + QStringLiteral(".service"));
        if (!f.open(QIODevice::WriteOnly)) return {};
        f.write(QStringLiteral("[D-BUS Service]\nName=%1\nExec=/bin/false\n").arg(name).toUtf8());
    }
    QFile cfg(dir + QStringLiteral("/session.conf"));
    if (!cfg.open(QIODevice::WriteOnly)) return {};
    cfg.write(QStringLiteral(
        "<!DOCTYPE busconfig PUBLIC \"-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN\"\n"
        " \"http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd\">\n"
        "<!-- prywatna magistrala sesji Kafla (obok innej sesji graficznej), plik tworzy sam Kafel -->\n"
        "<busconfig>\n"
        "  <type>session</type>\n"
        "  <keep_umask/>\n"
        "  <listen>unix:dir=%1</listen>\n"
        "  <auth>EXTERNAL</auth>\n"
        "  <servicedir>%2</servicedir>\n"
        "  <standard_session_servicedirs/>\n"
        "  <policy context=\"default\">\n"
        "    <allow send_destination=\"*\" eavesdrop=\"true\"/>\n"
        "    <allow eavesdrop=\"true\"/>\n"
        "    <allow own=\"*\"/>\n"
        "  </policy>\n"
        "</busconfig>\n").arg(dir, services).toUtf8());
    return cfg.fileName();
}

// ---------- graphical-session.target ----------
// Portale (xdg-desktop-portal: udostępnianie ekranu, okna plików) i inne usługi sesji mają
// Requisite=graphical-session.target – startują tylko w aktywnej sesji graficznej. Ten cel włącza się
// przez cel konkretnego środowiska z BindsTo= (systemd.special(7)); jego nie da się uruchomić ręcznie.
// Jednostka w katalogu runtime systemd ($XDG_RUNTIME_DIR/systemd/user) – nic nie zostaje na dysku.
static QString sessionTargetPath()
{
    const QString rt = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return rt.isEmpty() ? QString() : rt + QStringLiteral("/systemd/user/kafel-session.target");
}

bool Launcher::startSessionTarget()
{
    const QString unit = sessionTargetPath();
    if (unit.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("systemctl")).isEmpty()) return false;
    QDir().mkpath(QFileInfo(unit).absolutePath());
    QFile f(unit);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write("[Unit]\n"
            "Description=Sesja graficzna Kafel\n"
            "BindsTo=graphical-session.target\n"
            "Wants=graphical-session-pre.target\n"
            "After=graphical-session-pre.target\n");
    f.close();
    QProcess p;
    p.start(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("daemon-reload") });
    p.waitForFinished(5000);
    const bool ok = QProcess::startDetached(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("--no-block"),
                                                                           QStringLiteral("start"), QStringLiteral("kafel-session.target") });
    qInfo("kafel: graphical-session.target przez kafel-session.target (portale i usługi sesji)");
    return ok;
}

void Launcher::stopSessionTarget()
{
    const QString unit = sessionTargetPath();
    if (unit.isEmpty() || !QFile::exists(unit)) return;      // włączamy go tylko jako jedyna sesja graficzna
    QProcess p;
    // także sam graphical-session.target: usługi z Requisite=/PartOf= (portale) trzymałyby go przy życiu,
    // a same zatrzymują się dopiero z nim (ten cel włączyliśmy my – jesteśmy jedyną sesją graficzną)
    p.start(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("stop"), QStringLiteral("kafel-session.target"),
                                           QStringLiteral("graphical-session.target") });
    p.waitForFinished(3000);
    QFile::remove(unit);
    QProcess r;
    r.start(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("daemon-reload") });
    r.waitForFinished(3000);
}
