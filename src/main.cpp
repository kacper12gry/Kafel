#include <QFile>
#include <QFont>
#include <QStandardPaths>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>
#include <sys/socket.h>
#include <poll.h>
#include <sys/stat.h>
#include <wayland-client-core.h>
#include <unistd.h>

#ifdef KAFEL_HAVE_DMABUF
#include <QtPlugin>
Q_IMPORT_PLUGIN(KafelDmabufPlugin)
#endif
#ifdef KAFEL_HAVE_PIXEL
#include <QtPlugin>
Q_IMPORT_PLUGIN(KafelPixelPlugin)
#endif

#include "appmodel.h"
#include "iconprovider.h"      // Kafel-Ui
#include "icontheme.h"
#include "translator.h"      // Kafel-Ui
#include "keyfilter.h"
#include "keyassist.h"
#include "screenreader.h"
#include "inputmethod.h"
#include "shortcuts.h"
#include "launcher.h"
#include "startlayout.h"
#include "sessionstore.h"
#include "recovery.h"
#include "sysinfo.h"
#include "sysstatus.h"
#include "powerprofiles.h"
#include "timedate.h"
#include "polkitagent.h"
#include "disks.h"
#include "bluetooth.h"
#include "network.h"
#include "audio.h"
#include "trayhost.h"
#include "notifications.h"
#include "processes.h"
#include "quiethours.h"
#include "sounds.h"
#include "sysconfig.h"
#include "updatewatch.h"
#include "sharedconfig.h"
#include "authenticator.h"
#include "sessionevents.h"
#include "powercontrol.h"
#include "accounts.h"
#include "fingerprint.h"
#include "displays.h"
#include "screenmirror.h"
#include "screenrotation.h"
#include "search.h"
#include "launcherentries.h"
#include "desktopfiles.h"
#include "jobviews.h"
#include "media.h"
#include <QtQml/qqmlextensionplugin.h>

// Kafel.Ui – własne komponenty (repozytorium Kafel-Ui), wspólne z Ustawieniami i innymi programami
Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin)
#include "gestures.h"
#include "outputcontrol.h"
#include "screencast.h"
#include "idleinhibit.h"
#include "pointerconstraints.h"
#include "pointergestures.h"
#include "xdgactivation.h"
#include "xdgforeign.h"
#include "surfacehints.h"
#include "primaryselection.h"
#include "shortcutsinhibit.h"
#include "fractionalscale.h"
#include "cursorshape.h"
#include "tablet.h"
#include "restingwindows.h"
#include "framequeue.h"
#include "presentation.h"
#include "idlenotify.h"
#include "systembell.h"
#include "topleveltag.h"
#include "toplevelicon.h"
#include "datacontrol.h"
#include "xdgoutputs.h"
#include "securitycontext.h"
#include "screenshots.h"
#include "screenshotdbus.h"
#include "recorder.h"
#include "cursortheme.h"
#include "locationagent.h"
#include "camerawatch.h"
#include "screenpower.h"
#include "nightlight.h"
#include "clipboard.h"
#include "osk.h"
#include "portal/inputcaptureportal.h"
#include "portal/screencastportal.h"
#include "portal/backgroundportal.h"
#include "portal/settingsportal.h"
#include "portal/globalshortcutsportal.h"
#include "wm/windowgeometry.h"
#include "wm/popupgrab.h"
#include "wm/seatfocus.h"
#ifdef KAFEL_HAVE_KMS
#include "kms/kms.h"
#include "kms/seat.h"
#include "kms/kmsoutputs.h"
#endif

#include <QtWaylandCompositor/QWaylandViewporter>

// SIGTERM/SIGHUP -> zapis do gniazda, obsługa w pętli zdarzeń (endSession w main).
static int signalPipe[2];
static std::atomic_bool gTermRequested { false };
static void onUnixSignal(int)
{
    gTermRequested.store(true);
    const char c = 1;
    [[maybe_unused]] auto r = ::write(signalPipe[1], &c, 1);
}

// Czy połączenie (fd + i-węzeł zapamiętane przy starcie) nadal jest otwarte i nie zostało rozłączone?
static bool connectionAlive(int fd, ino_t inode)
{
    struct stat st {};
    if (::fstat(fd, &st) != 0 || st.st_ino != inode)
        return false;                       // Qt zamknął połączenie (np. próba ponownego połączenia)
    pollfd p { fd, POLLRDHUP, 0 };
    if (::poll(&p, 1, 0) > 0 && (p.revents & (POLLHUP | POLLRDHUP | POLLERR | POLLNVAL)))
        return false;
    return true;
}

int main(int argc, char *argv[])
{
    // Program, który zamknie rurę w trakcie czytania schowka albo zrzutu ekranu, nie może zakończyć całego pulpitu.
    // Pusta obsługa, a nie SIG_IGN: to dziedziczyłyby uruchamiane programy („polecenie | head” nie kończyłoby polecenia).
    std::signal(SIGPIPE, [](int) {});
    // kafel --init-config: pierwsze uruchomienie sesji – zapisz wykryty układ klawiatury i motyw, zanim wstanie Kafel
    // (bez ekranu, więc QCoreApplication).
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--init-config") == 0) {
            QCoreApplication core(argc, argv);
            SystemConfig cfg;
            if (cfg.ensureDefaults())
                fprintf(stderr, "kafel: zapisano domyślne ustawienia systemowe (%s)\n", qPrintable(SystemConfig::path()));
            return 0;
        }
        // kafel --qt-plugin-dir: katalog wtyczek Qt, z którym działa Kafel (skrypt sesji – bez zgadywania ścieżek dystrybucji)
        if (qstrcmp(argv[i], "--qt-plugin-dir") == 0) {
            printf("%s\n", qPrintable(QLibraryInfo::path(QLibraryInfo::PluginsPath)));
            return 0;
        }
        // kafel --has-kms: czy ta wersja potrafi rysować bez hosta sesji (skrypt kafel-session)
        if (qstrcmp(argv[i], "--has-kms") == 0) {
#ifdef KAFEL_HAVE_KMS
            return 0;
#else
            return 1;
#endif
        }
        // kafel --restore-shared-appearance: koniec sesji (skrypt kafel-session, także po awarii Kafla) –
        // wspólne ustawienia wyglądu (gsettings, GTK, kdeglobals) wracają do stanu sprzed sesji
        if (qstrcmp(argv[i], "--restore-shared-appearance") == 0) {
            QCoreApplication core(argc, argv);
            SharedConfig::restore();
            Launcher::stopSessionTarget();                 // po awarii Kafla nikt inny tego nie zrobi
            Launcher::restoreActivationEnvironment();
            return 0;
        }
        // kafel --other-graphical-session: kod 0, gdy na tym koncie działa inna sesja graficzna (kafel-session)
        if (qstrcmp(argv[i], "--other-graphical-session") == 0) {
            QCoreApplication core(argc, argv);
            return Launcher::otherGraphicalSession() ? 0 : 1;
        }
        // kafel --private-bus-config: zapisz konfigurację prywatnej magistrali D-Bus i wypisz jej ścieżkę
        if (qstrcmp(argv[i], "--private-bus-config") == 0) {
            QCoreApplication core(argc, argv);
            const QString p = Launcher::writePrivateBusConfig();
            if (p.isEmpty()) return 1;
            printf("%s\n", qPrintable(p));
            return 0;
        }
        // kafel --quit: zakończ działający Kafel tego użytkownika (np. z terminala w innej sesji, gdy Kafel
        // działa na innej konsoli) – tą samą drogą co Wyloguj
        if (qstrcmp(argv[i], "--quit") == 0) {
            const int n = Launcher::quitRunning();
            fprintf(stderr, n ? "kafel: zamykanie (%d)\n" : "kafel: nie działa\n", n);
            return n ? 0 : 1;
        }
    }
    Recovery::init();                       // gniazdo i zmienne od strażnika sesji (kafel-guard), zanim powstanie cokolwiek innego
    // Skalowanie interfejsu Kafla (Ustawienia → Wyświetlacz): tylko powłoka; aplikacje dostają skalę z wl_output
    if (!qEnvironmentVariableIsSet("QT_SCALE_FACTOR") && !qEnvironmentVariableIsEmpty("KAFEL_SCALE")
        && qEnvironmentVariable("KAFEL_SCALE").toDouble() > 1.0)
        qputenv("QT_SCALE_FACTOR", qgetenv("KAFEL_SCALE"));
#ifdef KAFEL_HAVE_KMS
    // Tryb KMS (KAFEL_KMS=1 z kafel-session): Kafel jedynym kompozytorem, bez hosta sesji. Gdy miejsca (seat)
    // nie da się otworzyć, kod 3 – skrypt sesji spróbuje wtedy trybu programowego.
    if (Kms::requested() && !Kms::prepare())
        return 3;
#else
    if (qEnvironmentVariableIntValue("KAFEL_KMS") == 1) {
        fprintf(stderr, "kafel: ta wersja nie ma trybu KMS (zbudowana bez libseat/eglfs)\n");
        return 3;
    }
#endif
    // Kompozytor sam rysuje dekoracje; nie chcemy, by Qt dekorował nasze okno w trybie zagnieżdżonym.
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");

    // Kilka ekranów = kilka okien powłoki, każde z własnym kontekstem GL. Tekstury okien programów muszą być
    // wspólne – okno przeniesione na inny ekran rysuje się tą samą teksturą (atrybut tylko przed aplikacją).
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    // Qt wypisuje „Not implemented” przy każdym otwartym menu, choć xdg_popup.grab obsługuje PopupGrab
    static QtMessageHandler defaultHandler = nullptr;
    defaultHandler = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &context, const QString &text) {
        if (type == QtWarningMsg && text.contains(QLatin1String("xdg_popup_grab")) && text.endsWith(QLatin1String("Not implemented"))) return;
        if (defaultHandler) defaultHandler(type, context, text);
    });
    // Qt przy starcie pyta o coś portal i przez to go uruchamia, zanim Kafel zgłosi na magistrali swoją część. Portal zapamiętałby
    // wtedy do końca sesji, że Kafel nie zna trybów kursora, i odmawiał udostępniania. Programy dostają środowisko bez tej zmiennej.
    const bool portalChoice = qEnvironmentVariableIsSet("QT_NO_XDG_DESKTOP_PORTAL");
    if (!portalChoice) qputenv("QT_NO_XDG_DESKTOP_PORTAL", "1");
    QGuiApplication app(argc, argv);
    if (!portalChoice) qunsetenv("QT_NO_XDG_DESKTOP_PORTAL");

    // Bufory klientów spoza wl_shm: kafel-dmabuf (linux-dmabuf v4), kafel-pixel (bufory jednopikselowe), zapasowo
    // wayland-egl (wl_drm) – na końcu, bo przyjmuje każdy nieznany bufor. Zmienną czyta kompozytor przy tworzeniu
    // (po QGuiApplication) – nie wpływa na Kafla jako klienta.
    if (!qEnvironmentVariableIsSet("QT_WAYLAND_HARDWARE_INTEGRATION")) {
        QByteArrayList integrations;
#ifdef KAFEL_HAVE_DMABUF
        if (!qEnvironmentVariableIsSet("KAFEL_NO_DMABUF")) integrations << "kafel-dmabuf";
#endif
#ifdef KAFEL_HAVE_PIXEL
        integrations << "kafel-pixel";
#endif
        if (!integrations.isEmpty()) qputenv("QT_WAYLAND_HARDWARE_INTEGRATION", integrations.join(';') + ";wayland-egl");
    }
    Translator::install(&app);              // przed pierwszym napisem
    QGuiApplication::setApplicationName(QStringLiteral("kafel"));
    QGuiApplication::setApplicationVersion(QStringLiteral(KAFEL_VERSION));
    QGuiApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));

    // Platforma eglfs (tryb KMS) nie podaje katalogów motywów ikon – bez tego QIcon::fromTheme nic nie znajduje
    IconTheme::setupPaths();
    if (const QString ic = IconTheme::initial(SystemConfig().iconTheme()); !ic.isEmpty()) QIcon::setThemeName(ic);

    AppModel apps;
    Launcher launcher(&apps);
    StartLayout layout;
    SessionStore sessionStore;
    Recovery recovery;                      // stan dla następcy, gdyby Kafel padł
    launcher.setRecovery(&recovery);
    SysInfo sysinfo;
    SysStatus sysstatus;
    PowerProfiles powerProfiles;
    TimeDate timeDate;                      // skok zegara i zmiana strefy – zegary powłoki od razu
    auto *trayPix = new TrayPixProvider;
    TrayHost tray(trayPix);
    NotificationServer notifications;
    SystemConfig sysconfig;
    Sounds sounds;                          // dźwięki powiadomień
    const auto applyNotes = [&] { notifications.setConfig(sysconfig.notifications()); sounds.setVolume(sysconfig.notifications().value(QStringLiteral("volume")).toDouble()); };
    applyNotes();
    QObject::connect(&sysconfig, &SystemConfig::notificationsChanged, &notifications, applyNotes);
    QObject::connect(&notifications, &NotificationServer::appSeen, &sysconfig, &SystemConfig::addNotificationApp);
    QObject::connect(&notifications, &NotificationServer::soundWanted, &sounds, &Sounds::play);
    QuietHours quietHours(&sysconfig);      // „Nie przeszkadzaj” według godzin
    Authenticator authenticator;
    SessionEvents sessionEvents;
    PowerControl powerControl;              // hibernacja, przyciski zasilania, pokrywa (przed wejściem KMS)
    Accounts accounts;                      // nazwa i obraz konta, ekran logowania dla innej osoby
    Fingerprint fingerprint;                // odblokowanie palcem
    PolkitAgent polkitAgent;                // okno z hasłem administratora (rejestracja po starcie sesji)
    QObject::connect(&launcher, &Launcher::polkitAgentWanted, &polkitAgent, &PolkitAgent::registerAgent);
    QObject::connect(&polkitAgent, &PolkitAgent::unavailable, &launcher, &Launcher::startForeignPolkitAgent);
    BluetoothAgent bluetoothAgent;          // kody i zgody przy parowaniu Bluetooth
    LocationAgent locationAgent(&sysconfig);    // zgody na położenie (GeoClue)
    Processes processes;                    // menedżer zadań; czyta /proc tylko przy otwartym oknie
    CameraWatch cameraWatch;                // kamera otwarta z pominięciem PipeWire
    cameraWatch.start();
    Network network;                        // VPN w panelu sieci
    Audio audio;                            // głośność w zasobniku i klawisze
    audio.setBoost(sysconfig.soundBoost());
    QObject::connect(&sysconfig, &SystemConfig::soundBoostChanged, &audio, [&] { audio.setBoost(sysconfig.soundBoost()); });
    UpdateWatch updateWatch(&sysconfig);    // powiadomienie o aktualizacjach
    audio.start();
    Disks disks;                            // pendrive'y, karty, płyty (UDisks2)
    disks.setAutoMount(sysconfig.autoMount());
    QObject::connect(&sysconfig, &SystemConfig::mediaChanged, &disks, [&] { disks.setAutoMount(sysconfig.autoMount()); });
    OutputControl outputControl;
    Gestures gestures;
    app.installEventFilter(&gestures);
    gestures.setSensitivity(sysconfig.gesturesSensitivity());
    QObject::connect(&sysconfig, &SystemConfig::gesturesChanged, &gestures, [&] {
        gestures.setSensitivity(sysconfig.gesturesSensitivity());
        if (sysconfig.gesturesTouchpad()) gestures.startTouchpad();
    });
#ifdef KAFEL_HAVE_KMS
    if (Kms::requested()) Kms::start(&gestures, &sysconfig);     // wejście KMS (też gesty gładzika)
#endif
    if (sysconfig.gesturesTouchpad()) gestures.startTouchpad();
    // Sesja: migawka wspólnych ustawień wyglądu, potem wygląd Kafla (w tle – gsettings/plasma-apply-colorscheme trwają);
    // przy wyjściu przywracamy stan sprzed sesji, żeby wygląd Kafla nie został w Plasmie/GNOME.
    const bool realSession = qEnvironmentVariableIntValue("KAFEL_SESSION") == 1 && qEnvironmentVariableIntValue("KAFEL_SAFE_POWER") != 1;
    if (const int test = qEnvironmentVariableIntValue("KAFEL_UPDATES_DELAY"); test > 0 || realSession) updateWatch.start(test > 0 ? test : 5 * 60 * 1000);
    if (realSession) {                      // próby (KAFEL_SAFE_POWER) nie zabierają przycisków komputerowi, na którym działają
#ifdef KAFEL_HAVE_KMS
        powerControl.takeButtons(Kms::requested());
#else
        powerControl.takeButtons(false);
#endif
        QObject::connect(&audio, &Audio::repairWanted, &launcher, [] { Launcher::restartAudioManager(); });
        SharedConfig::begin();
        sysconfig.ensureDefaults();
        std::thread([] { SystemConfig::applySessionAppearance(); }).detach();
        QObject::connect(&app, &QCoreApplication::aboutToQuit, [] { SharedConfig::restore(); });
    }
    KeyFilter keys;
    const auto applyLook = [&] {
        const QVariantMap look = sysconfig.look();
        const QString family = look.value(QStringLiteral("font")).toString();
        QGuiApplication::setFont(QFont(family.isEmpty() ? QStringLiteral("Noto Sans") : family, 10));
        if (!CursorTheme::set(look.value(QStringLiteral("cursor")).toString(), look.value(QStringLiteral("cursorSize")).toInt())) return;
#ifdef KAFEL_HAVE_KMS
        if (Kms::requested() && !Kms::software()) Kms::reloadCursor();
#endif
        keys.setCursor(keys.appliedCursor());
    };
    applyLook();
    QObject::connect(&sysconfig, &SystemConfig::appearanceChanged, &app, applyLook);
    Shortcuts shortcuts(&sysconfig);
    keys.setBindings(shortcuts.bindings());
    QObject::connect(&shortcuts, &Shortcuts::changed, &keys, [&] { keys.setBindings(shortcuts.bindings()); });
    app.installEventFilter(&keys);

    // Koniec sesji (SIGTERM/SIGHUP albo zniknięcie kompozytora nadrzędnego): najpierw kończymy procesy
    // uruchomione przez Kafel, potem zamykamy Qt. Gdyby zamykanie się zawiesiło (wątek renderujący czeka
    // na nieistniejący kompozytor), SIGALRM po 3 s zakończy proces.
    auto endSession = [&launcher](const char *reason) {
        qInfo("kafel: %s – koniec sesji", reason);
        Recovery::ending();                 // od tej chwili nawet awaria nie wznawia sesji
        ::alarm(3);
        launcher.terminateChildren();
        Launcher::stopSessionTarget();
        Launcher::restoreActivationEnvironment();
        // nie quit(): zamyka okna po kolei, a eglfs przy kilku ekranach pada na odświeżeniu zamkniętego okna –
        // przed aboutToQuit, więc bez przywrócenia ustawień innym pulpitom
        QCoreApplication::exit(0);
    };

    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, signalPipe) == 0) {
        auto *notifier = new QSocketNotifier(signalPipe[0], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [endSession] {
            char c;
            [[maybe_unused]] auto r = ::read(signalPipe[0], &c, 1);
            endSession("sygnał zakończenia");    // bez tłumaczenia
        });
        std::signal(SIGTERM, onUnixSignal);
        std::signal(SIGHUP, onUnixSignal);
    }

    // Strażnik w osobnym wątku (pętla Qt może być zablokowana, gdy kompozytor nadrzędny zniknie):
    //  - po SIGTERM/SIGHUP: jeśli łagodne zamknięcie nie nastąpi w 3 s,
    //  - w sesji w cage: gdy połączenie z kompozytorem nadrzędnym zostanie zerwane,
    // kończy procesy uruchomione przez Kafel i zamyka proces.
    int parentFd = -1;
    ino_t parentInode = 0;
    if (launcher.session()) {
        if (auto *wl = app.nativeInterface<QNativeInterface::QWaylandApplication>()) {
            struct stat st {};
            parentFd = wl_display_get_fd(wl->display());
            if (parentFd >= 0 && ::fstat(parentFd, &st) == 0)
                parentInode = st.st_ino;
            else
                parentFd = -1;
        }
    }
    std::thread([&launcher, parentFd, parentInode] {
        int termSeconds = 0;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            bool die = false;
            if (gTermRequested.load() && ++termSeconds > 3)
                die = true;
            if (parentFd >= 0 && !connectionAlive(parentFd, parentInode)) {
                fprintf(stderr, "kafel: kompozytor nadrzędny zniknął – koniec sesji\n");
                die = true;
            }
            if (die) {
                for (qint64 pid : launcher.childPids())
                    ::kill(pid_t(pid), SIGTERM);
                ::_exit(0);
            }
        }
    }).detach();

    qmlRegisterType<ScreenCast>("Kafel.Core", 1, 0, "ScreenCast");
    qmlRegisterType<IdleInhibit>("Kafel.Core", 1, 0, "IdleInhibit");
    qmlRegisterType<PointerConstraints>("Kafel.Core", 1, 0, "PointerConstraints");
    qmlRegisterType<PointerGestures>("Kafel.Core", 1, 0, "PointerGestures");
    qmlRegisterType<XdgActivation>("Kafel.Core", 1, 0, "XdgActivation");
    qmlRegisterType<PrimarySelection>("Kafel.Core", 1, 0, "PrimarySelection");
    qmlRegisterType<ShortcutsInhibit>("Kafel.Core", 1, 0, "ShortcutsInhibit");
    qmlRegisterType<FractionalScale>("Kafel.Core", 1, 0, "FractionalScale");
    qmlRegisterType<CursorShape>("Kafel.Core", 1, 0, "CursorShape");
    qmlRegisterType<ScreenMirror>("Kafel.Core", 1, 0, "ScreenMirror");
    qmlRegisterType<TabletManager>("Kafel.Core", 1, 0, "TabletManager");
    qmlRegisterType<Presentation>("Kafel.Core", 1, 0, "Presentation");
    qmlRegisterType<FrameQueue>("Kafel.Core", 1, 0, "FrameQueue");
    qmlRegisterType<IdleNotify>("Kafel.Core", 1, 0, "IdleNotify");
    qmlRegisterType<SystemBell>("Kafel.Core", 1, 0, "SystemBell");
    qmlRegisterType<SurfaceHints>("Kafel.Core", 1, 0, "SurfaceHints");
    SurfaceHints::setTearingAllowed(sysconfig.tearing());
    QObject::connect(&sysconfig, &SystemConfig::displayChanged, &sysconfig, [&] { SurfaceHints::setTearingAllowed(sysconfig.tearing()); });
    qmlRegisterType<XdgForeign>("Kafel.Core", 1, 0, "XdgForeign");
    qmlRegisterType<ToplevelTagManager>("Kafel.Core", 1, 0, "ToplevelTagManager");
    qmlRegisterType<ToplevelIconManager>("Kafel.Core", 1, 0, "ToplevelIconManager");
    qmlRegisterType<DataControl>("Kafel.Core", 1, 0, "DataControl");
    qmlRegisterType<KafelXdgOutput>("Kafel.Core", 1, 0, "KafelXdgOutput");
    qmlRegisterType<SecurityContextManager>("Kafel.Core", 1, 0, "SecurityContextManager");
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Screenshots", Screenshots::instance());
    static Media media;                       // odtwarzacze MPRIS (żywy kafelek „Multimedia”)
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Media", &media);
    static RestingWindows resting;                   // okna, których nie widać, nie rysują
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "RestingWindows", &resting);
    static LauncherEntries launcherEntries;   // liczniki i postęp na ikonach programów
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "LauncherEntries", &launcherEntries);
    static JobViews jobViews;                 // kopiowanie i inne długie operacje programów KDE
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "JobViews", &jobViews);
    static Search search;                     // wyszukiwanie na ekranie Start: kalkulator, ustawienia, pliki, polecenia
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Search", &search);
    ActiveScreens::setOff(sysconfig.displayOff());
    ActiveScreens::setMirrors(sysconfig.displayMirror());
    static Displays displays(sysconfig.displayScales());                 // ekrany: główny (powłoka) i dodatkowe (Main.qml: ExtraScreen)
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Displays", &displays);
    QObject::connect(&sysconfig, &SystemConfig::displayChanged, &displays, [&] {
#ifdef KAFEL_HAVE_KMS
        Kms::holdPointer();
        if (displays.setScales(sysconfig.displayScale(), sysconfig.displayScales())) Kms::scaleChanged();
#else
        displays.setScales(sysconfig.displayScale(), sysconfig.displayScales());
#endif
    });
    static ScreenRotation rotation;           // obrót ekranów: z Ustawień i z czujnika położenia
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "ScreenRotation", &rotation);
#ifdef KAFEL_HAVE_KMS
    if (Kms::requested() && !Kms::software()) {
        const auto tablet = [&] { rotation.setTablet(sysconfig.tabletMode() == QLatin1String("on") || Osk::instance()->tabletMode()); };
        const auto saved = [&] { rotation.setSaved(sysconfig.displayRotations(), sysconfig.autoRotate()); };
        saved();
        tablet();
        QObject::connect(&sysconfig, &SystemConfig::displayChanged, &rotation, saved);
        QObject::connect(&sysconfig, &SystemConfig::tabletModeChanged, &rotation, tablet);
        QObject::connect(Osk::instance(), &Osk::tabletModeChanged, &rotation, tablet);
        QObject::connect(&rotation, &ScreenRotation::changed, &app, [&] { Kms::setSensorAvailable(rotation.available()); });
        rotation.start(Kms::panelName(), [](const QMap<QString, int> &degrees) { Kms::setRotations(degrees); });
    }
#endif
    static WindowGeometry windowGeometry;     // obliczenia geometrii okien (testy: tests/tst_windowgeometry.cpp)
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "WindowGeometry", &windowGeometry);
    qmlRegisterType<PopupGrab>("Kafel.Core", 1, 0, "PopupGrab");
    qmlRegisterType<SeatFocus>("Kafel.Core", 1, 0, "SeatFocus");
    // wp_viewporter (QtWayland nie eksportuje go do QML) – potrzebny xwayland-satellite
    qmlRegisterType<QWaylandViewporter>("Kafel.Core", 1, 0, "Viewporter");
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Apps", &apps);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Launcher", &launcher);
    DesktopFiles desktopFiles(&launcher);     // pliki z katalogu Pulpit
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "DesktopFiles", &desktopFiles);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "StartLayout", &layout);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "SessionStore", &sessionStore);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Recovery", &recovery);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "SysInfo", &sysinfo);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "SysStatus", &sysstatus);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "PowerProfiles", &powerProfiles);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "TimeDate", &timeDate);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "TrayHost", &tray);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Notifications", &notifications);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "SystemConfig", &sysconfig);
    // motyw ikon zmieniony w Ustawieniach: od razu w powłoce (przed odświeżeniem obrazów w QML)
    QObject::connect(&sysconfig, &SystemConfig::appearanceChanged, &app, [&sysconfig] {
        if (sysconfig.iconTheme().isEmpty()) return;
        const QString ic = SystemConfig::resolveIconTheme(sysconfig.iconTheme());
        if (!ic.isEmpty() && ic != QIcon::themeName()) QIcon::setThemeName(ic);
    });
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Authenticator", &authenticator);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "SessionEvents", &sessionEvents);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "PowerControl", &powerControl);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Accounts", &accounts);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Fingerprint", &fingerprint);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "PolkitAgent", &polkitAgent);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Disks", &disks);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "BluetoothAgent", &bluetoothAgent);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "LocationAgent", &locationAgent);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "CameraWatch", &cameraWatch);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Processes", &processes);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Network", &network);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Audio", &audio);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "UpdateWatch", &updateWatch);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Sounds", &sounds);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Gestures", &gestures);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "OutputControl", &outputControl);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "ShellKeys", &keys);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Shortcuts", &shortcuts);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "KeyAssist", KeyAssist::instance());       // klawisze trwałe, mysz z klawiatury
    ScreenReader *reader = ScreenReader::instance();        // Orca: uruchamianie, klawisze poleceń, zdania powłoki
    reader->environment = [&launcher] { return launcher.clientEnvironment(); };
    QObject::connect(reader, &ScreenReader::activity, &keys, [&keys] { keys.resetIdle(); emit keys.activity(); });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, reader, &ScreenReader::shutdown);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "ScreenReader", reader);
    InputMethod *method = InputMethod::instance();          // fcitx5 / IBus: pisanie po chińsku, japońsku, koreańsku
    method->environment = [&launcher] { return launcher.clientEnvironment(); };
    launcher.setInputMethod([&sysconfig] { return sysconfig.inputMethod(); });
    method->setMethod(sysconfig.inputMethod());
    QObject::connect(&sysconfig, &SystemConfig::inputMethodChanged, method, [method, &sysconfig] { method->setMethod(sysconfig.inputMethod()); });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, method, &InputMethod::shutdown);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "InputMethods", method);
    ScreenCastPortal screenCastPortal;      // portal udostępniania ekranu (D-Bus + PipeWire)
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "ScreenCastPortal", &screenCastPortal);
    screenCastPortal.setConfig(&sysconfig);
    InputCapturePortal inputCapture(&screenCastPortal);      // wspólna mysz i klawiatura (Deskflow, Input Leap)
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "InputCapture", &inputCapture);
    QObject::connect(&inputCapture, &InputCapturePortal::activity, &keys, [&keys] { keys.resetIdle(); emit keys.activity(); });
    // skróty programów działające w tle (bez magistrali obiekt istnieje, ale nikt go nie zawoła)
    QObject noBus;
    GlobalShortcutsPortal globalShortcuts(&shortcuts, &keys, screenCastPortal.available() ? screenCastPortal.dbusHost() : &noBus);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "GlobalShortcuts", &globalShortcuts);
    if (screenCastPortal.available()) new SettingsPortalAdaptor(screenCastPortal.dbusHost(), &sysconfig);      // jasny/ciemny, akcent, kontrast
    // programy z Flatpaka bez okna
    BackgroundPortal backgroundPortal(screenCastPortal.available() ? screenCastPortal.dbusHost() : &noBus);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "BackgroundPortal", &backgroundPortal);
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &keys, [&keys](Qt::ApplicationState s) { if (s != Qt::ApplicationActive) keys.releaseHeld(); });
#ifdef KAFEL_HAVE_KMS
    if (Kms::requested()) QObject::connect(Seat::instance(), &Seat::paused, &keys, &KeyFilter::releaseHeld);     // inna konsola: puszczenia klawisza nie zobaczymy
#endif
    // wstrzymywanie blokady ekranu przez D-Bus (org.freedesktop.ScreenSaver, portal Inhibit)
    ScreenSaverService screenSaver(screenCastPortal.available() ? screenCastPortal.dbusHost() : nullptr);
    // zrzuty: Spectacle (interfejs KWin) i portal Screenshot / PickColor (flameshot, ksnip, GIMP, Flatpak)
    KWinScreenShot kwinScreenShot;
    if (screenCastPortal.available()) new ScreenshotPortalAdaptor(screenCastPortal.dbusHost());
    Recorder recorder;                      // nagrywanie ekranu do pliku (ffmpeg)
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Recorder", &recorder);
    QObject::connect(&screenSaver, &ScreenSaverService::lockedChanged, &recovery, [&] { recovery.setLocked(screenSaver.locked()); });
    screenSaver.idleMs = [&keys] { return keys.idleMs(); };
    QObject::connect(&screenSaver, &ScreenSaverService::activity, &keys, &KeyFilter::resetIdle);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "ScreenSaver", &screenSaver);
    ScreenPower screenPower;                // wygaszanie ekranu (DPMS w trybie KMS)
    QObject::connect(&screenPower, &ScreenPower::woke, &keys, &KeyFilter::resetIdle);
    QObject::connect(&screenSaver, &ScreenSaverService::activity, &screenPower, &ScreenPower::unblank);
    QObject::connect(reader, &ScreenReader::activity, &screenPower, &ScreenPower::unblank);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "ScreenPower", &screenPower);
    NightLight nightLight(&sysconfig);      // światło nocne (krzywe gamma karty w trybie KMS)
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "NightLight", &nightLight);
    QObject::connect(&timeDate, &TimeDate::clockChanged, &nightLight, &NightLight::update);
    qmlRegisterType<KafelCompositor>("Kafel.Core", 1, 0, "KafelCompositor");     // kompozytor z zachowanym schowkiem
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Clipboard", ClipboardHistory::instance());
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Osk", Osk::instance());
    if (const QString log = qEnvironmentVariable("KAFEL_TEST_GAMMA"); !log.isEmpty()) {
        // testy bez karty: zamiast krzywych zapis mnożników do pliku
        nightLight.setApplier([log](double r, double g, double b) {
            QFile f(log);
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
            f.write(QStringLiteral("%1 %2 %3\n").arg(r, 0, 'f', 4).arg(g, 0, 'f', 4).arg(b, 0, 'f', 4).toUtf8());
            return true;
        });
    }
#ifdef KAFEL_HAVE_KMS
    else if (Kms::requested()) {
        nightLight.setApplier(&Kms::setGamma);
        Kms::setConsoleHandlers([&nightLight] { nightLight.neutral(); }, [&nightLight] { nightLight.reapply(); });
        // tryb programowy zna kartę dopiero po pierwszej klatce
        QTimer::singleShot(1500, &nightLight, &NightLight::reapply);
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &nightLight, &NightLight::neutral);
    }
#endif

    // Zmiana rozdzielczości przez host sesji; zapisany tryb stosujemy zaraz po starcie
    outputControl.setSavedMode(sysconfig.displayMode());
    QObject::connect(&outputControl, &OutputControl::modeConfirmed, &sysconfig,
                     [&](const QString &head, int w, int h, double hz) { sysconfig.setDisplayMode(head, w, h, hz); });
    if (outputControl.start())
        qInfo("kafel: zarządzanie wyjściami hosta dostępne (zmiana rozdzielczości)");
#ifdef KAFEL_HAVE_KMS
    else if (Kms::requested()) {
        auto *kmsOutputs = new KmsOutputs(&app);     // zmiana rozdzielczości: zapis, stosowana przy logowaniu
        QObject::connect(kmsOutputs, &KmsOutputs::modeConfirmed, &sysconfig,
                         [&](const QString &head, int w, int h, double hz) { sysconfig.setDisplayMode(head, w, h, hz); });
        QObject::connect(kmsOutputs, &KmsOutputs::layoutConfirmed, &sysconfig, &SystemConfig::setDisplayLayout);
        QObject::connect(kmsOutputs, &KmsOutputs::screensChanged, &displays, &Displays::refresh);
        QObject::connect(kmsOutputs, &KmsOutputs::panelLeaving, &displays, &Displays::panelLeaving);
        QObject::connect(kmsOutputs, &KmsOutputs::panelBack, &displays, &Displays::panelBack);
        PowerControl::setScreenFilter([](const QScreen *s) { return !ActiveScreens::isOff(s); });
        QObject::connect(kmsOutputs, &KmsOutputs::screensChanged, &powerControl, &PowerControl::updateDocked);
        const auto lid = [&, kmsOutputs] {
            kmsOutputs->setPanelOff(powerControl.lidClosed() && powerControl.docked() && sysconfig.power().value(QStringLiteral("lidScreenOff")).toBool());
        };
        QObject::connect(&powerControl, &PowerControl::lidChanged, kmsOutputs, lid);
        QObject::connect(&powerControl, &PowerControl::dockedChanged, kmsOutputs, lid);
        QObject::connect(&sysconfig, &SystemConfig::powerChanged, kmsOutputs, lid);
        powerControl.updateDocked();
        kmsOutputs->setLayout(sysconfig.displayOrder(), sysconfig.displayPrimary(), sysconfig.displayOff(), sysconfig.displayMirror());
        kmsOutputs->start();
    }
#endif

    QQmlApplicationEngine engine;
    iconProviderHook() = &ToplevelIconManager::pixmap;
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
    engine.addImageProvider(QStringLiteral("traypix"), trayPix);
    engine.addImageProvider(QStringLiteral("clip"), new ClipImageProvider);
    engine.addImageProvider(QStringLiteral("shot"), new ShotImageProvider);
    struct NoteImageProvider : QQuickImageProvider {        // obrazki przysłane w powiadomieniach
        NoteImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
        QImage requestImage(const QString &id, QSize *size, const QSize &) override
        {
            const QImage image = NotificationServer::picture(id);
            if (size) *size = image.size();
            return image;
        }
    };
    engine.addImageProvider(QStringLiteral("note"), new NoteImageProvider);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Kafel", "Main");

    // Do testów: KAFEL_GRAB=/ścieżka.png[:sekundy] – zrzut okna powłoki po podanym czasie.
    if (qEnvironmentVariableIsSet("KAFEL_GRAB")) {
        const QString spec = qEnvironmentVariable("KAFEL_GRAB");
        const QString path = spec.section(':', 0, 0);
        const int delay = spec.section(':', 1, 1).isEmpty() ? 5 : spec.section(':', 1, 1).toInt();
        QTimer::singleShot(delay * 1000, &app, [path] {
            for (QWindow *w : QGuiApplication::topLevelWindows())
                if (auto *qw = qobject_cast<QQuickWindow *>(w))
                    qInfo("kafel: zrzut %s: %s", qPrintable(path), qw->grabWindow().save(path) ? "ok" : "błąd");
        });
    }

    qInfo("kafel %s: gniazdo Wayland %s, platforma %s", KAFEL_VERSION,
          qPrintable(launcher.socketName()), qPrintable(QGuiApplication::platformName()));
    if (realSession) bluetoothAgent.registerAgent();
    if (realSession) locationAgent.start();
    QObject::connect(&disks, &Disks::partitionsWanted, &launcher, [&](const QString &command) { launcher.run(command); });
    disks.start(realSession);               // samo montowanie tylko w prawdziwej sesji (obok innego pulpitu robi to tamten)
    return app.exec();
}
