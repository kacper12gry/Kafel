#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// Ustawienia systemowe Kafla: ~/.config/kafel/system.json (+ ~/.config/kafel/session.env dla skryptu sesji).
// Zapisuje je aplikacja „Ustawienia”, a Kafel obserwuje plik i stosuje zmiany na żywo.
//   { "keyboard": { "layouts": [ {"layout":"pl","variant":""}, ... ], "toggle": "alt_shift" },
//     "appearance": { "scheme": "dark" | "light" } }
class SystemConfig : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString keyboardLayout READ keyboardLayout NOTIFY keyboardChanged)     // "pl,us"
    Q_PROPERTY(QString keyboardVariant READ keyboardVariant NOTIFY keyboardChanged)   // ",intl"
    Q_PROPERTY(QString keyboardOptions READ keyboardOptions NOTIFY keyboardChanged)   // "grp:alt_shift_toggle"
    Q_PROPERTY(QStringList layoutCodes READ layoutCodes NOTIFY keyboardChanged)       // ["pl","us"]
    Q_PROPERTY(QString layoutToggle READ layoutToggle NOTIFY keyboardChanged)         // alt_shift | ctrl_shift | win_space | caps | none
    Q_PROPERTY(QString scheme READ scheme NOTIFY appearanceChanged)                   // dark | light

public:
    explicit SystemConfig(QObject *parent = nullptr);

    static QString path();
    static QString envPath();

    QString keyboardLayout() const;
    QString keyboardVariant() const;
    QString keyboardOptions() const;
    QStringList layoutCodes() const;
    QString layoutToggle() const { return m_toggle; }
    QString scheme() const { return m_scheme; }

    // Układy jako lista {layout, variant}
    Q_INVOKABLE QVariantList layouts() const { return m_layouts; }
    Q_INVOKABLE void setKeyboard(const QVariantList &layouts, const QString &toggle);
    Q_INVOKABLE void setScheme(const QString &scheme);      // zapis (bez stosowania motywu)

    // Pierwsze uruchomienie: wykryj układ klawiatury i motyw z istniejącej konfiguracji (Plasma, locale).
    // Zwraca true, gdy utworzono plik.
    bool ensureDefaults();

    // Stosuje motyw jasny/ciemny w GTK (gsettings, settings.ini) i – gdy plasma = true – w KDE (plasma-apply-colorscheme).
    static void applyScheme(const QString &scheme, bool plasma);
    static bool detectDark();

    static QString toggleOption(const QString &toggle);

signals:
    void keyboardChanged();
    void appearanceChanged();

private:
    void load();
    void save() const;
    void writeSessionEnv() const;
    static QVariantList detectLayouts();

    QVariantList m_layouts;
    QString m_toggle = QStringLiteral("alt_shift");
    QString m_scheme = QStringLiteral("light");
    bool m_haveAppearance = false;
    QFileSystemWatcher m_watcher;
};
