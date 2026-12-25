// Motyw platformy Qt „kafelqt” dla programów uruchamianych przez Kafla: QT_QPA_PLATFORMTHEME=kafelqt[:styl] (SystemConfig::applyQtEnvironment).
// Nazwa nie może być „kafel”: Qt sam szuka motywu o nazwie pulpitu (XDG_CURRENT_DESKTOP), także z wnętrza xdgdesktopportal, więc motywy
// wczytywałyby się nawzajem bez końca, a wtyczka działałaby też przy wybranym stylu KDE.
//
// Podaje programom Qt Widgets wybrany styl. Dawniej robiła to zmienna QT_STYLE_OVERRIDE, ale Qt Quick Controls bierze ją za nazwę
// własnego modułu stylu, i to przed każdym innym ustawieniem: programy QML (Okular dla telefonów, Spectacle) nie otwierały okna
// („module "kafel" is not installed”). Programom Qt Quick wybieramy tu styl KDE, który rysuje kontrolki stylem Qt Widgets, więc
// wyglądają tak samo. Reszta (okna plików z portalu, jasny/ciemny, czcionki) pochodzi z motywu xdgdesktopportal z Qt.
#include <QCoreApplication>
#include <QFileInfo>
#include <QIcon>
#include <QLibrary>
#include <QLibraryInfo>
#include <QPixmap>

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
    Qt::ColorScheme colorScheme() const override { return m_base->colorScheme(); }
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    Qt::ContrastPreference contrastPreference() const override { return m_base->contrastPreference(); }
#endif
    const QPalette *palette(Palette type) const override { return m_base->palette(type); }
    const QFont *font(Font type) const override { return m_base->font(type); }
    QPixmap standardPixmap(StandardPixmap sp, const QSizeF &size) const override { return m_base->standardPixmap(sp, size); }
    QIcon fileIcon(const QFileInfo &info, IconOptions options) const override { return m_base->fileIcon(info, options); }
    QIconEngine *createIconEngine(const QString &name) const override { return m_base->createIconEngine(name); }
    QList<QKeySequence> keyBindings(QKeySequence::StandardKey key) const override { return m_base->keyBindings(key); }
    QString standardButtonText(int button) const override { return m_base->standardButtonText(button); }
    QKeySequence standardButtonShortcut(int button) const override { return m_base->standardButtonShortcut(button); }

private:
    QString m_style;
    std::unique_ptr<QPlatformTheme> m_base;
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
