#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include "appmodel.h"
#include "iconprovider.h"
#include "keyfilter.h"
#include "launcher.h"
#include "startlayout.h"
#include "sysinfo.h"

int main(int argc, char *argv[])
{
    // Kompozytor sam rysuje dekoracje; nie chcemy, by Qt dekorował nasze okno w trybie zagnieżdżonym.
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("kafel"));
    QGuiApplication::setApplicationVersion(QStringLiteral(KAFEL_VERSION));
    QGuiApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));

    if (QIcon::themeName().isEmpty() || QIcon::themeName() == QLatin1String("hicolor"))
        QIcon::setThemeName(QStringLiteral("breeze"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));

    AppModel apps;
    Launcher launcher(&apps);
    StartLayout layout;
    SysInfo sysinfo;
    KeyFilter keys;
    app.installEventFilter(&keys);

    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Apps", &apps);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "Launcher", &launcher);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "StartLayout", &layout);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "SysInfo", &sysinfo);
    qmlRegisterSingletonInstance("Kafel.Core", 1, 0, "ShellKeys", &keys);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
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
    return app.exec();
}
