// Motyw platformy Qt „kafelqt” dla programów uruchamianych przez Kafla: QT_QPA_PLATFORMTHEME=kafelqt[:styl] (SystemConfig::applyQtEnvironment).
// Nazwa nie może być „kafel”: Qt sam szuka motywu o nazwie pulpitu (XDG_CURRENT_DESKTOP), także z wnętrza xdgdesktopportal, więc motywy
// wczytywałyby się nawzajem bez końca, a wtyczka działałaby też przy wybranym stylu KDE.
//
// Podaje programom Qt Widgets wybrany styl. Dawniej robiła to zmienna QT_STYLE_OVERRIDE, ale Qt Quick Controls bierze ją za nazwę
// własnego modułu stylu, i to przed każdym innym ustawieniem: programy QML (Okular dla telefonów, Spectacle) nie otwierały okna
// („module "kafel" is not installed”). Programom Qt Quick wybieramy tu styl KDE, który rysuje kontrolki stylem Qt Widgets, więc
// wyglądają tak samo. Reszta (okna plików z portalu, jasny/ciemny, czcionki) pochodzi z motywu xdgdesktopportal z Qt.
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QLibraryInfo>
#include <QPixmap>
#include <QStandardPaths>

#include <qpa/qplatformdialoghelper.h>
#include <qpa/qplatformmenu.h>
#include <qpa/qplatformsystemtrayicon.h>
#include <qpa/qplatformtheme.h>
#include <qpa/qplatformthemefactory_p.h>
#include <qpa/qplatformthemeplugin.h>

#include <dlfcn.h>
#include <memory>

namespace {

// Program z kontrolkami Qt Quick: styl trzeba wybrać, zanim wczyta QML. Biblioteki nie dołączamy do każdego programu Qt –
// szukamy jej tylko w tych, które używają QML.
void chooseQuickStyle()
{
    void *qml = ::dlopen("libQt6Qml.so.6", RTLD_NOLOAD | RTLD_LAZY);
    if (!qml) return;
    ::dlclose(qml);
    QLibrary controls(QStringLiteral("Qt6QuickControls2"), 6);
    using Name = QString (*)();
    using SetStyle = void (*)(const QString &);
    const auto name = reinterpret_cast<Name>(controls.resolve("_ZN11QQuickStyle4nameEv"));
    const auto setStyle = reinterpret_cast<SetStyle>(controls.resolve("_ZN11QQuickStyle8setStyleERK7QString"));
    if (!name || !setStyle) return;
    const QString current = name();                         // wybór programu albo użytkownika; „Fusion” jest domyślny
    if (!current.isEmpty() && current != QLatin1String("Fusion")) return;
    // org.kde.desktop rysuje przez QStyle, więc wymaga QApplication; bez niej zostaje odmiana czysto QML-owa
    const bool widgets = QCoreApplication::instance() && QCoreApplication::instance()->inherits("QApplication");
    const QString style = widgets ? QStringLiteral("org.kde.desktop") : QStringLiteral("org.kde.breeze");
    const QString dir = QLibraryInfo::path(QLibraryInfo::QmlImportsPath) + QLatin1Char('/') + QString(style).replace(QLatin1Char('.'), QLatin1Char('/'));
    if (QFileInfo::exists(dir + QStringLiteral("/qmldir"))) setStyle(style);
}

class KafelTheme : public QPlatformTheme
{
public:
    explicit KafelTheme(const QString &style)
        : m_style(style), m_base(QPlatformThemeFactory::create(QStringLiteral("xdgdesktopportal"), QString()))
    {
        if (!m_base) m_base.reset(new QPlatformTheme);
        chooseQuickStyle();
    }

    QVariant themeHint(ThemeHint hint) const override
    {
        // Bez Plasmy i GNOME motyw bazowy nie zna zestawu ikon – programy Qt miały wtedy puste przyciski albo złe ikony
        if (hint == SystemIconThemeName || hint == SystemIconFallbackThemeName || hint == IconThemeSearchPaths) {
            const QVariant v = m_base->themeHint(hint);
            if (hint == IconThemeSearchPaths) return v.toStringList().isEmpty() ? QVariant(iconDirs()) : v;
            if (!v.toString().isEmpty()) return v;
            return hint == SystemIconThemeName ? iconTheme() : QStringLiteral("hicolor");
        }
        if (hint != StyleNames) return m_base->themeHint(hint);
        return QStringList(m_style) + m_base->themeHint(hint).toStringList();       // dalsze: gdyby tego stylu nie było
    }

    QPlatformMenuItem *createPlatformMenuItem() const override { return m_base->createPlatformMenuItem(); }
    QPlatformMenu *createPlatformMenu() const override { return m_base->createPlatformMenu(); }
    QPlatformMenuBar *createPlatformMenuBar() const override { return m_base->createPlatformMenuBar(); }
    void showPlatformMenuBar() override { m_base->showPlatformMenuBar(); }
    bool usePlatformNativeDialog(DialogType type) const override { return m_base->usePlatformNativeDialog(type); }
    QPlatformDialogHelper *createPlatformDialogHelper(DialogType type) const override { return m_base->createPlatformDialogHelper(type); }
#ifndef QT_NO_SYSTEMTRAYICON
    QPlatformSystemTrayIcon *createPlatformSystemTrayIcon() const override { return m_base->createPlatformSystemTrayIcon(); }
#endif
    Qt::ColorScheme colorScheme() const override      // gdy portal nie wie: z Ustawień Kafla (np. LibreOffice dobiera po tym ikony)
    {
        const Qt::ColorScheme known = m_base->colorScheme();
        return known != Qt::ColorScheme::Unknown ? known : dark() ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    Qt::ContrastPreference contrastPreference() const override { return m_base->contrastPreference(); }
#endif
    const QPalette *palette(Palette type) const override { return m_base->palette(type); }
    const QFont *font(Font type) const override { return type == FixedFont ? &fixedFont() : m_base->font(type); }
    QPixmap standardPixmap(StandardPixmap sp, const QSizeF &size) const override { return m_base->standardPixmap(sp, size); }
    QIcon fileIcon(const QFileInfo &info, IconOptions options) const override { return m_base->fileIcon(info, options); }
    QIconEngine *createIconEngine(const QString &name) const override { return m_base->createIconEngine(name); }
    QList<QKeySequence> keyBindings(QKeySequence::StandardKey key) const override { return m_base->keyBindings(key); }
    QString standardButtonText(int button) const override { return m_base->standardButtonText(button); }
    QKeySequence standardButtonShortcut(int button) const override { return m_base->standardButtonShortcut(button); }

private:
    static QJsonObject appearance()      // wygląd z Ustawień Kafla
    {
        QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1String("/kafel/system.json"));
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String("appearance")).toObject() : QJsonObject();
    }
    static bool dark() { return appearance().value(QLatin1String("scheme")).toString() == QLatin1String("dark"); }

    static QStringList iconDirs() { return QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("icons"), QStandardPaths::LocateDirectory); }

    // Zestaw ikon: wybrany w Ustawieniach, inaczej Breeze pasujący do motywu (o ile jest zainstalowany)
    static QString iconTheme()
    {
        const QStringList dirs = iconDirs();
        const QString chosen = appearance().value(QLatin1String("iconTheme")).toString();
        for (const QString &name : { chosen, dark() ? QStringLiteral("breeze-dark") : QStringLiteral("breeze"), QStringLiteral("Adwaita") })
            for (const QString &dir : dirs)
                if (!name.isEmpty() && QFileInfo::exists(dir + QLatin1Char('/') + name + QLatin1String("/index.theme"))) return name;
        return QStringLiteral("hicolor");
    }

    // Czcionka stałej szerokości (terminal, edytory). Motyw xdgdesktopportal jej nie podaje i Qt brałoby zwykłą czcionkę
    // programu – litery w Konsoli były rozstrzelone, gdy w systemie nie ma wtyczki motywu Plasmy. Najpierw wybór
    // z Ustawień Kafla, potem systemowe „monospace”.
    const QFont &fixedFont() const
    {
        if (!m_fixed) {
            const QJsonObject look = appearance();
            const QString family = look.value(QLatin1String("mono")).toString();
            m_fixed = std::make_unique<QFont>(family.isEmpty() ? QStringLiteral("monospace") : family,
                                              family.isEmpty() ? 10 : qBound(7, look.value(QLatin1String("monoSize")).toInt(10), 20));
            m_fixed->setStyleHint(QFont::Monospace);
        }
        return *m_fixed;
    }

    QString m_style;
    std::unique_ptr<QPlatformTheme> m_base;
    mutable std::unique_ptr<QFont> m_fixed;
};

} // namespace

class KafelThemePlugin : public QPlatformThemePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QPlatformThemeFactoryInterface_iid FILE "kafeltheme.json")
public:
    QPlatformTheme *create(const QString &key, const QStringList &params) override
    {
        if (key.compare(QLatin1String("kafelqt"), Qt::CaseInsensitive) != 0) return nullptr;
        return new KafelTheme(params.value(0).isEmpty() ? QStringLiteral("kafel") : params.value(0));
    }
};

#include "kafeltheme.moc"
