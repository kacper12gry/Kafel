#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QThread>
#include <QVariantList>

#include <atomic>
#include <functional>

// Zaplecze aplikacji „Ustawienia”: układy klawiatury (xkb), motyw, język.
class SettingsBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString initialPage READ initialPage CONSTANT)
    Q_PROPERTY(bool hasTouchpad READ hasTouchpad CONSTANT)
    Q_PROPERTY(bool hasBattery READ hasBattery CONSTANT)
    Q_PROPERTY(QString cpuModel READ cpuModel CONSTANT)
    Q_PROPERTY(QString gpuName READ gpuName CONSTANT)
    Q_PROPERTY(QString computerModel READ computerModel CONSTANT)
    Q_PROPERTY(QVariantMap distro READ distro CONSTANT)          // Distro::about oraz logo (adres obrazka albo "") i support (data słownie)

public:
    explicit SettingsBackend(const QString &initialPage, QObject *parent = nullptr);
    ~SettingsBackend() override;
    // Polecenia systemowe (localectl…) nie blokują okna: listy odświeżane są w wątkach tła,
    // a akcje w jednej kolejce tła (po kolei). Przed końcem programu czekamy na zaczęte prace.
    static void waitForBackground(int ms = 4000);
    static QString exec(const QString &program, const QStringList &args, int timeoutMs = 4000);

    QString initialPage() const { return m_page; }
    QString cpuModel() const;
    QString gpuName() const;
    QString computerModel() const;
    QVariantMap distro() const;

    // --- klawiatura ---
    bool hasTouchpad() const;     // wg udev (podłączony przy otwarciu Ustawień)
    bool hasBattery() const;      // laptop (bateria komputera, nie myszy)
    Q_INVOKABLE QVariantList allLayouts() const;                 // [{code, name}]
    Q_INVOKABLE QVariantList variantsFor(const QString &layout) const;   // [{code, name}]
    Q_INVOKABLE QString layoutName(const QString &code, const QString &variant) const;

    // --- motyw (tryb bez okna: zapis i zastosowanie od razu; okno używa SystemConfig.applyAppearance) ---
    Q_INVOKABLE void setScheme(const QString &scheme);

    // --- język ---
    Q_INVOKABLE QVariantList locales() const;                    // [{code, name}]
    Q_INVOKABLE QString currentLocale() const;
    Q_INVOKABLE void setLocale(const QString &code);


    // --- wybór pliku (FilePicker.qml) ---
    Q_INVOKABLE QString downloadDir() const;
    Q_INVOKABLE QVariantList listFiles(const QString &dir, const QStringList &suffixes) const;   // [{name, path, folder}]

    // --- rozdzielczość (D-Bus org.kafel.Output, usługa w Kaflu) ---
    Q_INVOKABLE QVariantList outputs() const;                  // [{name, description, enabled, current:{w,h,hz}, modes:[{w,h,hz,preferred}]}]
    Q_INVOKABLE void outputSetMode(const QString &head, int w, int h, double hz);   // wynik: outputModeApplied
    Q_INVOKABLE void outputSetLayout(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror);
    Q_INVOKABLE void outputConfirm();
    Q_INVOKABLE void outputRevert();

    // --- motywy aplikacji (Qt, GTK) ---
    Q_INVOKABLE QVariantList qtStyles() const;                 // [{id, label, desc}]
    Q_INVOKABLE QString effectiveQtStyle() const;              // z uwzględnieniem „automatycznie”
    Q_INVOKABLE QVariantList gtkThemes() const;                // [{id, label, desc}]
    Q_INVOKABLE QString effectiveGtkTheme() const;
    Q_INVOKABLE QVariantList iconThemes() const;               // tylko zainstalowane
    Q_INVOKABLE QString effectiveIconTheme() const;
    Q_INVOKABLE void applyIconTheme(const QString &id);
    Q_INVOKABLE void applyGtkTheme(const QString &id);         // zapis + zastosowanie (gsettings, settings.ini, gtk-4.0/gtk.css)
    Q_INVOKABLE QVariantList fontFamilies(bool fixed) const;    // [{id, label}] – z literami łacińskimi
    Q_INVOKABLE QVariantList cursorThemes() const;              // [{id, label, image}] – image: podgląd (data:)
    Q_INVOKABLE QString effectiveCursorTheme() const;
    Q_INVOKABLE QStringList accents() const;                   // kolory akcentu do wyboru (jak w Personalizuj)

    // --- autostart (wyłączenie dotyczy tylko Kafla) ---
    Q_INVOKABLE void launch(const QString &program) { emit programWanted(program); }
    Q_INVOKABLE QVariantList inputMethods() const;           // [{ id, label, setup }] – fcitx5, IBus
    Q_INVOKABLE bool screenReaderInstalled() const;          // Orca
    Q_INVOKABLE QVariantList autostartEntries() const;      // [{file, name, comment, icon, exec, enabled, hiddenEverywhere, userEntry, systemd}]
    Q_INVOKABLE bool setAutostartEnabled(const QString &file, bool on);

    // --- udostępnianie ekranu ---
    Q_INVOKABLE bool portalFrontendInstalled() const;       // xdg-desktop-portal (pośrednik dla programów)
    Q_INVOKABLE bool kafelPortalInstalled() const;          // kafel.portal – udostępnianie ekranu przez Kafla
    Q_INVOKABLE QString installCommand(const QStringList &packages) const;   // polecenie instalacji dla tej dystrybucji
    Q_INVOKABLE bool pipewireRunning() const;

    // --- gesty ---
    Q_INVOKABLE bool inputReadable() const;        // czy proces może czytać /dev/input (grupa „input”)
    Q_INVOKABLE bool inInputGroup() const;
    Q_INVOKABLE QString gestureStatus() const;      // ok-host | ok | no-access | no-touchpad | no-libinput | "" (nieznany)

    // --- domyślne aplikacje ---
    Q_INVOKABLE QVariantList defaultApps() const;       // [{id, label, current, currentName, candidates:[{id,name}]}]
    Q_INVOKABLE void setDefaultApp(const QString &categoryId, const QString &desktopId);


    Q_INVOKABLE QString run(const QString &program, const QStringList &args, int timeoutMs = 4000) const;

signals:
    void programWanted(const QString &program);
    void outputModeApplied(bool ok);
    void outputLayoutApplied(bool ok);     // false = tylko po zalogowaniu (tryb programowy, Kafel w oknie)
    void defaultAppsChanged();
    void operationFinished(const QString &what, bool ok, const QString &message);

private:
    void async(const QString &what, const QString &program, const QStringList &args);
    // praca w osobnym wątku, wynik (done) w wątku okna; nic nie robi, gdy obiekt już nie istnieje
    void background(std::function<QVariant()> work, std::function<void(const QVariant &)> done);
    // akcja w kolejce tła (wykonywane po kolei, w kolejności wywołań), potem opcjonalnie done w wątku okna
    void queueAction(std::function<void()> work, std::function<void()> done = {});
    QThread m_worker;
    QObject *m_workerCtx = nullptr;

    QString m_page;
};
