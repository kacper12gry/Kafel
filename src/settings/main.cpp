#include "backend.h"
#include "../sysconfig.h"
#include "../sysinfo.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <qqml.h>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("kafel-settings"));
    QGuiApplication::setDesktopFileName(QStringLiteral("kafel-settings"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Ustawienia"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));   // własny wygląd, niezależny od stylu KDE
    if (QIcon::themeName().isEmpty() || QIcon::themeName() == QLatin1String("hicolor"))
        QIcon::setThemeName(QStringLiteral("breeze"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption page(QStringLiteral("page"), QStringLiteral("Strona do otwarcia (keyboard, appearance, language, sound, network, about)"), QStringLiteral("nazwa"));
    parser.addOption(page);
    parser.process(app);

    SettingsBackend backend(parser.value(page));
    SystemConfig config;
    SysInfo sysinfo;
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "Backend", &backend);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "SystemConfig", &config);
    qmlRegisterSingletonInstance("KafelSettings.Core", 1, 0, "SysInfo", &sysinfo);

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("KafelSettings", "SettingsMain");
    return app.exec();
}
