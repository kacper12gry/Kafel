#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QProcessEnvironment>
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
    Q_PROPERTY(bool numLock READ numLock NOTIFY keyboardChanged)                      // włączany po zalogowaniu
    Q_PROPERTY(QString inputMethod READ inputMethod NOTIFY inputMethodChanged)       // "" | fcitx5 | ibus
    Q_PROPERTY(QString compose READ compose NOTIFY keyboardChanged)                   // off | menu | rctrl | rwin | ralt
    Q_PROPERTY(QString capsLock READ capsLock NOTIFY keyboardChanged)                 // default | ctrl | escape | backspace | off
    Q_PROPERTY(int repeatDelay READ repeatDelay NOTIFY keyRepeatChanged)              // ms do pierwszego powtórzenia
    Q_PROPERTY(int repeatRate READ repeatRate NOTIFY keyRepeatChanged)                // znaków na sekundę; 0 = bez powtarzania
    // Mysz: speed -1..1, acceleration, natural, leftHanded, scrollSpeed 0.25..3
    // Gładzik: speed, natural, leftHanded, scrollSpeed, tap, dwt (wyłączony przy pisaniu), clickFinger, offWithMouse
    Q_PROPERTY(QVariantMap mouse READ mouse NOTIFY pointerChanged)
    Q_PROPERTY(QVariantMap touchpad READ touchpad NOTIFY pointerChanged)
    // Zegar Kafla: hours24, seconds (pasek zadań), date numeric | text | iso, weekStart 1 | 7 (kalendarz) – i gotowe formaty
    Q_PROPERTY(QVariantMap clock READ clock NOTIFY clockChanged)
    Q_PROPERTY(QString timeFormat READ timeFormat NOTIFY clockChanged)
    Q_PROPERTY(QString barTimeFormat READ barTimeFormat NOTIFY clockChanged)
    Q_PROPERTY(QString dateFormat READ dateFormat NOTIFY clockChanged)
    Q_PROPERTY(QString language READ language NOTIFY languageChanged)                 // auto | pl | en… (Kafel-Ui: Translator); od następnego uruchomienia
    Q_PROPERTY(int lockMinutes READ lockMinutes NOTIFY powerChanged)                  // 0 = nigdy
    Q_PROPERTY(bool lockOnSleep READ lockOnSleep NOTIFY powerChanged)
    Q_PROPERTY(bool locationEnabled READ locationEnabled NOTIFY locationChanged)       // domyślnie wyłączone: zwykłym programom GeoClue daje położenie bez pytania
    Q_PROPERTY(QVariantMap remoteApps READ remoteApps NOTIFY remoteAppsChanged)        // zdalne sterowanie bez pytania: identyfikator zgody → { app, devices }
    Q_PROPERTY(QVariantMap locationApps READ locationApps NOTIFY locationChanged)      // zapamiętane odpowiedzi: program → bool
    // Czcionki i kursor: font, mono, cursor (puste = jak w systemie), fontSize, monoSize (pt), cursorSize (px przy skali 1)
    Q_PROPERTY(QVariantMap look READ look NOTIFY appearanceChanged)
    Q_PROPERTY(bool desktopIcons READ desktopIcons NOTIFY desktopChanged)              // pliki z katalogu Pulpit na pulpicie (domyślnie nie)
    Q_PROPERTY(bool autoMount READ autoMount NOTIFY mediaChanged)                      // nowe nośniki montują się same
    Q_PROPERTY(bool updateNotify READ updateNotify NOTIFY updateNotifyChanged)         // raz dziennie sprawdza aktualizacje i mówi o nich
    Q_PROPERTY(bool soundBoost READ soundBoost NOTIFY soundBoostChanged)               // głośność do 150%
    // { dnd, quietHours, quietFrom, quietTo (godziny „Nie przeszkadzaj”), lock: count | apps | all (co widać na ekranie blokady), sounds, volume, apps: { program: { name, icon, show: all | list | off, sound, priority } } }
    Q_PROPERTY(QVariantMap notifications READ notifications NOTIFY notificationsChanged)
    Q_PROPERTY(QVariantMap shortcuts READ shortcuts NOTIFY shortcutsChanged)          // opis i sprawdzanie: src/shortcuts.*
    // przyciski, pokrywa, uśpienie po bezczynności, prawie pusta bateria (pola: normalizePower)
    Q_PROPERTY(QVariantMap power READ power NOTIFY powerChanged)
    Q_PROPERTY(int blankMinutes READ blankMinutes NOTIFY powerChanged)                // wygaszenie ekranu; 0 = nigdy
    Q_PROPERTY(bool screencastAllowAny READ screencastAllowAny NOTIFY screencastChanged)   // pozwól każdemu programowi przechwytywać ekran
    Q_PROPERTY(int workspaces READ workspaces NOTIFY workspacesChanged)           // liczba pulpitów wirtualnych 1..8
    // Tryb tabletu (jedno okno na raz, lista okien z boku): auto = gdy laptop 2 w 1 jest złożony | on | off
    Q_PROPERTY(QString tabletMode READ tabletMode NOTIFY tabletModeChanged)
    // Obrót ekranów (stopnie zgodnie z ruchem wskazówek, nazwa → 90/180/270) i z czujnika: tablet | always | off
    Q_PROPERTY(QVariantMap displayRotations READ displayRotations NOTIFY displayChanged)
    Q_PROPERTY(bool tearing READ tearing NOTIFY displayChanged)          // gry mogą zmieniać obraz bez czekania na odświeżenie
    Q_PROPERTY(QString autoRotate READ autoRotate NOTIFY displayChanged)
    Q_PROPERTY(QVariantMap displayMode READ displayMode NOTIFY displayChanged)     // zapisany tryb wyjścia {head,w,h,hz}
    // Kilka ekranów: tryby wszystkich wyjść {nazwa: {w,h,hz}}, kolejność od lewej, ekran główny, wyjścia wyłączone
    Q_PROPERTY(QVariantMap displayHeads READ displayHeads NOTIFY displayChanged)
    Q_PROPERTY(QStringList displayOrder READ displayOrder NOTIFY displayChanged)
    Q_PROPERTY(QString displayPrimary READ displayPrimary NOTIFY displayChanged)
    Q_PROPERTY(QStringList displayOff READ displayOff NOTIFY displayChanged)
    Q_PROPERTY(QStringList displayMirror READ displayMirror NOTIFY displayChanged)     // kopie ekranu głównego
    Q_PROPERTY(bool gesturesTouch READ gesturesTouch NOTIFY gesturesChanged)
    Q_PROPERTY(bool gesturesTouchpad READ gesturesTouchpad NOTIFY gesturesChanged)
    Q_PROPERTY(double gesturesSensitivity READ gesturesSensitivity NOTIFY gesturesChanged)
    Q_PROPERTY(bool gesturesInvert READ gesturesInvert NOTIFY gesturesChanged)
    Q_PROPERTY(QVariantMap displayScales READ displayScales NOTIFY displayChanged)  // ekrany z własną skalą: nazwa → skala
    Q_PROPERTY(double displayScale READ displayScale NOTIFY displayChanged)        // 1.0 .. 2.0, od razu
    // Światło nocne: tryb off | schedule | always, temperatura barwowa (K), godziny „HH:mm” (harmonogram)
    Q_PROPERTY(QString nightMode READ nightMode NOTIFY nightLightChanged)
    Q_PROPERTY(int nightTemperature READ nightTemperature NOTIFY nightLightChanged)
    Q_PROPERTY(QString nightFrom READ nightFrom NOTIFY nightLightChanged)
    Q_PROPERTY(QString nightTo READ nightTo NOTIFY nightLightChanged)
    Q_PROPERTY(double startScale READ startScale NOTIFY startScaleChanged)         // ekran Start: 0 = jak reszta, 0.75 .. 2.0 (od razu)
    Q_PROPERTY(QString scheme READ scheme NOTIFY appearanceChanged)
    Q_PROPERTY(QString qtStyle READ qtStyle NOTIFY appearanceChanged)                  // "" = automatycznie | kafel | kde | nazwa stylu Qt
    Q_PROPERTY(QString iconTheme READ iconTheme NOTIFY appearanceChanged)              // "" = automatycznie | nazwa motywu ikon
    Q_PROPERTY(QString gtkTheme READ gtkTheme NOTIFY appearanceChanged)                // "" = automatycznie (Kafel) | nazwa motywu GTK
    Q_PROPERTY(QString accent READ accent NOTIFY appearanceChanged)                    // kolor akcentu #rrggbb (Kafel, GTK, Qt, KDE)
    // Dostępność: zoom 1..8 (lupa, 1 = wyłączona), contrast, reduceMotion, stickyKeys, mouseKeys, mouseKeysSpeed (piksele/s)
    Q_PROPERTY(bool restoreWindows READ restoreWindows NOTIFY restoreWindowsChanged)      // otwarte programy wracają po zalogowaniu
    Q_PROPERTY(QVariantMap accessibility READ accessibility NOTIFY accessibilityChanged)
    Q_PROPERTY(bool applying READ applying NOTIFY applyingChanged)                     // wygląd jest właśnie stosowany w tle

public:
    explicit SystemConfig(QObject *parent = nullptr);

    static QString path();
    static QString envPath();

    QString keyboardLayout() const;
    QString keyboardVariant() const;
    QString keyboardOptions() const;
    QStringList layoutCodes() const;
    QString layoutToggle() const { return m_toggle; }
    QString capsLock() const { return m_capsLock; }
    Q_INVOKABLE void setCapsLock(const QString &mode);
    bool numLock() const { return m_numLock; }
    Q_INVOKABLE void setNumLock(bool on);
    QVariantMap look() const { return m_look; }
    Q_INVOKABLE void setLook(const QString &key, const QVariant &value);           // potem applyAppearance()
    static QVariantMap normalizeLook(const QVariantMap &appearance);
    static void applyFonts(const QVariantMap &look);
    static void applyCursor(const QVariantMap &look);
    bool locationEnabled() const { return m_location; }
    QVariantMap locationApps() const { return m_locationApps; }
    Q_INVOKABLE void setLocationEnabled(bool on);
    Q_INVOKABLE void setLocationApp(const QString &app, bool allow);
    QVariantMap remoteApps() const { return m_remoteApps; }
    void setRemoteApp(const QString &id, const QString &app, uint devices, bool capture = false);
    Q_INVOKABLE void forgetRemoteApp(const QString &id);
    Q_INVOKABLE void forgetLocationApp(const QString &app);
    QString inputMethod() const { return m_inputMethod; }
    Q_INVOKABLE void setInputMethod(const QString &id);
    QString compose() const { return m_compose; }
    Q_INVOKABLE void setCompose(const QString &key);
    int repeatDelay() const { return m_repeatDelay; }
    int repeatRate() const { return m_repeatRate; }
    Q_INVOKABLE void setKeyRepeat(int delay, int rate);
    QVariantMap mouse() const { return m_mouse; }
    QVariantMap touchpad() const { return m_touchpad; }
    Q_INVOKABLE void setMouse(const QString &key, const QVariant &value);
    Q_INVOKABLE void setTouchpad(const QString &key, const QVariant &value);
    // Komplet pól z wartościami w dozwolonym zakresie (nieznane pola znikają, brakujące – domyślne)
    static QVariantMap normalizePointer(const QVariantMap &in, bool touchpad);
    QVariantMap clock() const { return m_clock; }
    bool restoreWindows() const { return m_restoreWindows; }
    Q_INVOKABLE void setRestoreWindows(bool on);
    QVariantMap accessibility() const { return m_accessibility; }
    Q_INVOKABLE void setAccessibility(const QString &key, const QVariant &value);      // contrast, reduceMotion, screenReader: potem applyAppearance()
    static QVariantMap normalizeAccessibility(const QVariantMap &in);
    static QVariantMap savedAccessibility();                                          // z pliku – dla funkcji bez obiektu
    static void applyAccessibility();
    Q_INVOKABLE void setClock(const QString &key, const QVariant &value);
    QString timeFormat() const { return timeFormatFor(m_clock.value(QStringLiteral("hours24")).toBool(), false); }
    QString barTimeFormat() const { return timeFormatFor(m_clock.value(QStringLiteral("hours24")).toBool(), m_clock.value(QStringLiteral("seconds")).toBool()); }
    QString dateFormat() const { return dateFormatFor(m_clock.value(QStringLiteral("date")).toString()); }
    static QVariantMap normalizeClock(const QVariantMap &in);
    static QString timeFormatFor(bool hours24, bool seconds);
    Q_INVOKABLE static QString dateFormatFor(const QString &style);
    QString scheme() const { return m_scheme; }
    QString qtStyle() const { return m_qtStyle; }
    QString gtkTheme() const { return m_gtkTheme; }
    QString iconTheme() const { return m_iconTheme; }
    Q_INVOKABLE void setIconTheme(const QString &theme);
    Q_INVOKABLE void setQtStyle(const QString &style);
    QString accent() const { return m_accent; }
    Q_INVOKABLE void setAccent(const QString &color);
    // Akcent zapisany w ustawieniach (system.json; dawniej start.json powłoki) – dla funkcji bez obiektu
    static QString accentColor();
    // Stosuje cały wygląd z system.json (jasny/ciemny, akcent, GTK, ikony, schemat KDE) we wspólnych ustawieniach
    // programów – w tle (gsettings i plasma-apply-colorscheme trwają sekundy). Kolejne wywołania w trakcie łączą się
    // w jedno ponowne zastosowanie, więc szybkie klikanie nie tworzy kolejki.
    Q_INVOKABLE void applyAppearance();
    bool applying() const { return m_applying; }
    static void waitForApply();              // przed końcem programu: dokończ stosowanie wyglądu
    Q_INVOKABLE void setGtkTheme(const QString &theme);
    bool gesturesTouch() const { return m_gTouch; }
    bool gesturesTouchpad() const { return m_gTouchpad; }
    double gesturesSensitivity() const { return m_gSens; }
    bool gesturesInvert() const { return m_gInvert; }
    Q_INVOKABLE void setGestures(bool touch, bool touchpad);
    Q_INVOKABLE void setGestureTuning(double sensitivity, bool invertWorkspace);
    bool screencastAllowAny() const { return m_scAny; }
    Q_INVOKABLE void setScreencastAllowAny(bool on);
    QString language() const { return m_language; }
    Q_INVOKABLE void setLanguage(const QString &code);
    int workspaces() const { return m_workspaces; }
    Q_INVOKABLE void setWorkspaces(int n);
    QString tabletMode() const { return m_tablet; }
    Q_INVOKABLE void setTabletMode(const QString &mode);
    QVariantMap displayMode() const { return m_mode; }
    Q_INVOKABLE void setDisplayMode(const QString &head, int w, int h, double hz);
    QVariantMap displayHeads() const { return m_heads; }
    QStringList displayOrder() const { return m_order; }
    QString displayPrimary() const { return m_primary; }
    QStringList displayOff() const { return m_off; }
    QStringList displayMirror() const { return m_mirror; }
    Q_INVOKABLE void setDisplayLayout(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror);
    double displayScale() const { return m_scale; }
    QVariantMap displayRotations() const { return m_rotations; }
    QString autoRotate() const { return m_autoRotate; }
    bool tearing() const { return m_tearing; }
    Q_INVOKABLE void setTearing(bool on);
    Q_INVOKABLE void setScreenRotation(const QString &screen, int degrees);
    Q_INVOKABLE void setAutoRotate(const QString &mode);
    QVariantMap displayScales() const { return m_scales; }
    double scaleOf(const QString &screen) const { return m_scales.value(screen, m_scale).toDouble(); }
    // Skala jednego ekranu. only – ekran jest jedyny: to też skala domyślna dla ekranów bez własnej
    Q_INVOKABLE void setScreenScale(const QString &screen, double scale, bool only);
    Q_INVOKABLE void setDisplayScale(double scale);
    double startScale() const { return m_startScale; }
    QString nightMode() const { return m_nightMode; }
    int nightTemperature() const { return m_nightTemp; }
    QString nightFrom() const { return m_nightFrom; }
    QString nightTo() const { return m_nightTo; }
    Q_INVOKABLE void setNightLight(const QString &mode, int temperature, const QString &from, const QString &to);
    Q_INVOKABLE void setStartScale(double scale);
    int lockMinutes() const { return m_lockMinutes; }
    bool lockOnSleep() const { return m_lockOnSleep; }
    Q_INVOKABLE void setPower(int lockMinutes, bool lockOnSleep);
    QVariantMap power() const { return m_power; }
    static QVariantMap normalizePower(const QVariantMap &m);
    Q_INVOKABLE void setPowerOption(const QString &name, const QVariant &value);
    bool autoMount() const { return m_autoMount; }
    bool updateNotify() const { return m_updateNotify; }
    bool soundBoost() const { return m_soundBoost; }
    bool desktopIcons() const { return m_desktopIcons; }
    QVariantMap shortcuts() const { return m_shortcuts; }
    void setShortcuts(const QVariantMap &map);
    QVariantMap notifications() const { return m_notifications; }
    Q_INVOKABLE void setNotification(const QString &key, const QVariant &value);
    Q_INVOKABLE void setNotificationRule(const QString &app, const QString &key, const QVariant &value);
    void addNotificationApp(const QString &app, const QString &name, const QString &icon);     // pierwszy raz widziany program
    Q_INVOKABLE void setAutoMount(bool on);
    Q_INVOKABLE void setUpdateNotify(bool on);
    Q_INVOKABLE void setSoundBoost(bool on);
    Q_INVOKABLE void setDesktopIcons(bool on);
    int blankMinutes() const { return m_blankMinutes; }
    Q_INVOKABLE void setBlankMinutes(int minutes);

    // Układy jako lista {layout, variant}
    static bool layoutExists(const QString &layout);
    static QVariantList systemLayouts(const QStringList &files, const QString &locale);
    Q_INVOKABLE QVariantList layouts() const { return m_layouts; }
    Q_INVOKABLE void setKeyboard(const QVariantList &layouts, const QString &toggle);
    Q_INVOKABLE void setScheme(const QString &scheme);      // zapis (bez stosowania motywu)

    // Pierwsze uruchomienie: wykryj układ klawiatury i motyw z istniejącej konfiguracji (Plasma, locale).
    // Zwraca true, gdy utworzono plik.
    bool ensureDefaults();

    // Stosuje motyw jasny/ciemny w GTK (gsettings, settings.ini) i – gdy plasma = true – w KDE (plasma-apply-colorscheme).
    static void applyScheme(const QString &scheme, bool plasma);
    static bool detectDark();

    // Środowisko Qt dla uruchamianych programów wg wybranego stylu (Launcher): platformtheme (src/qtstyle/kafeltheme.cpp), QT_PLUGIN_PATH
    static void applyQtEnvironment(QProcessEnvironment &env);
    static QString kafelQtPluginDir();         // lokalny katalog z styles/libkafel.so (obok programów Kafla) albo ""
    static bool kafelStyleInstalled();         // styl w katalogu wtyczek Qt systemu (widoczny też w KDE)
    static bool kafelStyleAvailable();         // lokalnie lub w systemie
    // Motyw GTK „Kafel” (generowany z akcentem Kafla do ~/.local/share/themes/Kafel); true gdy zapisano
    static bool writeGtkTheme();
    static bool gtkAvailable();
    static QString systemLibrary(const QString &soname);   // pełna ścieżka biblioteki systemowej albo ""                        // czy w systemie jest GTK 3/4 (motyw „Kafel” ma sens)
    static bool gtkThemeInstalled(const QString &name); // motyw z prawdziwym gtk.css (albo „Kafel”, gdy gtkAvailable)
    static QStringList installedIconThemes();          // motywy ikon z index.theme (bez kursorów i hicolor)
    static QString resolveIconTheme(const QString &configured);   // zapisany, a gdy go nie ma – dostępny zapas
    static void applyIconTheme(const QString &theme);
    // Schematy kolorów KDE/Qt „Kafel” i „Kafel Dark” (.colors) z paletą i akcentem Kafla; dir pusty = ~/.local/share/color-schemes
    static bool writeKdeColorSchemes(const QString &dir = QString());
    // Nazwa schematu do zastosowania w KDE dla trybu jasny/ciemny („Kafel”/„KafelDark” albo Breeze, gdy wybrano styl KDE)
    static QString kdeColorSchemeName(const QString &scheme);
    // Stosuje wybrany motyw GTK (gsettings, settings.ini, gtk-4.0/gtk.css); pusty = automatycznie
    static void applyGtkTheme(const QString &theme, const QString &scheme);
    // Początek sesji Kafla: wygląd z system.json (jasny/ciemny, GTK, ikony, schemat KDE) we wspólnych ustawieniach
    // (po SharedConfig::begin() – przy wylogowaniu wracają ustawienia sprzed sesji)
    static void applySessionAppearance();

    static QString toggleOption(const QString &toggle);

signals:
    void keyboardChanged();
    void keyRepeatChanged();
    void pointerChanged();
    void clockChanged();
    void accessibilityChanged();
    void inputMethodChanged();
    void remoteAppsChanged();
    void restoreWindowsChanged();
    void mediaChanged();
    void updateNotifyChanged();
    void soundBoostChanged();
    void desktopChanged();
    void notificationsChanged();
    void shortcutsChanged();
    void appearanceChanged();
    void powerChanged();
    void displayChanged();
    void startScaleChanged();
    void nightLightChanged();
    void gesturesChanged();
    void workspacesChanged();
    void languageChanged();
    void tabletModeChanged();
    void screencastChanged();
    void applyingChanged();
    void locationChanged();

private:
    void load();
    void save() const;
    void writeSessionEnv() const;
    static QVariantList detectLayouts();

    QVariantList m_layouts;
    QString m_toggle = QStringLiteral("alt_shift");
    QString m_capsLock = QStringLiteral("default"), m_compose = QStringLiteral("off"), m_inputMethod;
    bool m_numLock = false, m_location = false;
    QVariantMap m_locationApps, m_look, m_remoteApps;
    int m_repeatDelay = 400, m_repeatRate = 40;      // jak dotąd w programach (domyślne Qt)
    QVariantMap m_mouse, m_touchpad, m_clock, m_accessibility;
    QString m_scheme = QStringLiteral("light");
    QString m_qtStyle;
    QString m_gtkTheme;
    QString m_iconTheme;
    QString m_accent;
    bool m_applying = false;
    bool m_haveAppearance = false;
    int m_workspaces = 4;
    QString m_language = QStringLiteral("auto");
    QString m_tablet = QStringLiteral("auto");
    bool m_scAny = false;
    double m_scale = 1.0, m_savedScale = 1.0;     // obowiązująca (przy starcie KAFEL_SCALE) | zapisana w Ustawieniach
    bool m_scaleLoaded = false;
    QVariantMap m_scales;
    QVariantMap m_mode;
    QVariantMap m_heads;
    QVariantMap m_rotations;
    QString m_autoRotate = QStringLiteral("tablet");
    bool m_tearing = true, m_restoreWindows = false;
    QStringList m_order;
    QString m_primary;
    QStringList m_off, m_mirror;
    bool m_gTouch = true, m_gTouchpad = true;
    double m_gSens = 1.0;
    bool m_gInvert = false;
    int m_lockMinutes = 10;
    bool m_lockOnSleep = true;
    int m_blankMinutes = 15;
    QVariantMap m_power = normalizePower({});
    bool m_autoMount = true, m_desktopIcons = false, m_updateNotify = true, m_soundBoost = false;
    QVariantMap m_notifications, m_shortcuts;
    static QVariantMap normalizeNotifications(const QVariantMap &map);
    double m_startScale = 0;
    void normalizeNight(const QString &mode, int temperature, const QString &from, const QString &to);
    QString m_nightMode = QStringLiteral("off");
    int m_nightTemp = 3500;
    QString m_nightFrom = QStringLiteral("21:00"), m_nightTo = QStringLiteral("07:00");
    QFileSystemWatcher m_watcher;
};
