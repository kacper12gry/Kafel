#include "backend.h"
#include "../sysconfig.h"
#include "../sysinfo.h"
#include "../powerprofiles.h"
#include "../timedate.h"
#include "../powercontrol.h"
#include "../accounts.h"
#include "../fingerprint.h"
#include "../wallet.h"
#include "../bluetooth.h"
#include "../printers.h"
#include "../flatpakaccess.h"
#include "../camerawatch.h"
#include "../storageusage.h"
#include "../updates.h"
#include "../network.h"
#include "../shortcuts.h"
#include "../appmodel.h"
#include "shortcutgrab.h"
#include "../audio.h"
#include "../sounds.h"
#include "../iconprovider.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QDir>
#include <QIcon>
#include <QStandardPaths>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTimer>
#include <qqml.h>
#include <QtQml/qqmlextensionplugin.h>

// Kafel.Ui – statyczna biblioteka komponentów (qml/ui)
Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin)

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("kafel-settings"));
    QGuiApplication::setDesktopFileName(QStringLiteral("kafel-settings"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Ustawienia"));
    if (const QString pd = SystemConfig::kafelQtPluginDir(); !pd.isEmpty()) QCoreApplication::addLibraryPath(pd);   // własny wygląd, niezależny od stylu KDE
    // Platformy bez motywu (offscreen, minimalne) nie podają katalogów ikon – jak w Kaflu (tryb KMS)
    if (QIcon::themeSearchPaths().size() <= 1) {
        QStringList paths { QDir::homePath() + QStringLiteral("/.icons") };
        for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
            paths << d + QStringLiteral("/icons");
        QIcon::setThemeSearchPaths(paths + QIcon::themeSearchPaths());
        QIcon::setFallbackSearchPaths(QIcon::fallbackSearchPaths() << QStringLiteral("/usr/share/pixmaps"));
    }
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    {
        const QString cfgIcons = SystemConfig().iconTheme();
        const QString ic = SystemConfig::resolveIconTheme(cfgIcons.isEmpty() && !QIcon::themeName().isEmpty() && QIcon::themeName() != QLatin1String("hicolor") ? QIcon::themeName() : cfgIcons);
        if (!ic.isEmpty()) QIcon::setThemeName(ic);
    }

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption page(QStringLiteral("page"), QStringLiteral("Strona do otwarcia (keyboard, appearance, language, sound, network, about)"), QStringLiteral("nazwa"));
    parser.addOption(page);
    QCommandLineOption setGtk(QStringLiteral("set-gtk-theme"), QStringLiteral("Ustaw motyw GTK i zakończ"), QStringLiteral("nazwa"));
    parser.addOption(setGtk);
    QCommandLineOption writeSchemes(QStringLiteral("write-color-schemes"), QStringLiteral("Zapisz schematy kolorów KDE „Kafel” do katalogu i zakończ"), QStringLiteral("katalog"));
    parser.addOption(writeSchemes);
    QCommandLineOption setScheme(QStringLiteral("set-scheme"), QStringLiteral("Ustaw motyw (light lub dark) i zakończ"), QStringLiteral("motyw"));
    parser.addOption(setScheme);
    parser.process(app);

    if (parser.isSet(writeSchemes))
        return SystemConfig::writeKdeColorSchemes(parser.value(writeSchemes)) ? 0 : 1;
    if (parser.isSet(setGtk)) {
        SettingsBackend(QString()).applyGtkTheme(parser.value(setGtk));
        return 0;
    }
    if (parser.isSet(setScheme)) {      // tryb bez okna – do skryptów i testów
        const QString scheme = parser.value(setScheme);
        if (scheme != QLatin1String("light") && scheme != QLatin1String("dark")) {
            qCritical("motyw: light albo dark");
            return 2;
        }
        SettingsBackend(QString()).setScheme(scheme);
        return 0;
    }

    SettingsBackend backend(parser.value(page));
    SystemConfig config;
    Shortcuts shortcuts(&config);
    AppModel apps;
    ShortcutGrab shortcutGrab;
    SysInfo sysinfo;
    PowerProfiles powerProfiles;
    TimeDate timeDate;
    PowerControl powerControl;
    Accounts accounts;
    Fingerprint fingerprint;
    Wallet wallet;
    Bluetooth bluetooth;
    Printers printers;
    FlatpakAccess flatpakAccess(&apps);
    CameraWatch cameraWatch;
    StorageUsage storageUsage;
    Updates updates;
    Network network;
    Audio audio;
    Sounds sounds;
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Backend", &backend);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "PowerProfiles", &powerProfiles);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "PowerControl", &powerControl);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Accounts", &accounts);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Fingerprint", &fingerprint);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Wallet", &wallet);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "TimeDate", &timeDate);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Bluetooth", &bluetooth);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Printers", &printers);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "FlatpakAccess", &flatpakAccess);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "StorageUsage", &storageUsage);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Updates", &updates);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "CameraWatch", &cameraWatch);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Network", &network);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Audio", &audio);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Sounds", &sounds);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "SystemConfig", &config);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Shortcuts", &shortcuts);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Apps", &apps);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "ShortcutGrab", &shortcutGrab);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "SysInfo", &sysinfo);

    // zmiana motywu ikon widoczna od razu także w samych Ustawieniach
    QObject::connect(&config, &SystemConfig::appearanceChanged, &app, [&config] {
        const QString ic = SystemConfig::resolveIconTheme(config.iconTheme());
        if (!ic.isEmpty() && ic != QIcon::themeName()) QIcon::setThemeName(ic);
    });

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);     // ikony programów (strona Autostart)
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("KafelSettings", "SettingsMain");
    // Do testów: KAFEL_SETTINGS_GRAB=/ścieżka.png[:ms] – zapisuje zrzut okna po podanym czasie i kończy
    // KAFEL_SETTINGS_SIZE=SZERxWYS – rozmiar okna do testów (np. najmniejszy dopuszczalny)
    if (const QString sz = qEnvironmentVariable("KAFEL_SETTINGS_SIZE"); sz.contains(QLatin1Char('x')))
        if (auto *w = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)))
            w->resize(sz.section(QLatin1Char('x'), 0, 0).toInt(), sz.section(QLatin1Char('x'), 1, 1).toInt());
    const QString grab = qEnvironmentVariable("KAFEL_SETTINGS_GRAB");
    if (!grab.isEmpty()) {
        const QString path = grab.section(':', 0, 0);
        const int ms = grab.contains(':') ? grab.section(':', 1, 1).toInt() : 2500;
        QTimer::singleShot(ms, &app, [&engine, &app, path] {
            if (auto *w = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)))
                w->grabWindow().save(path);
            app.quit();
        });
    }
    const int rc = app.exec();
    SystemConfig::waitForApply();      // zamknięcie okna nie przerywa zapisywania motywu
    SettingsBackend::waitForBackground();    // ani zaczętej akcji (głośność…)
    return rc;
}
