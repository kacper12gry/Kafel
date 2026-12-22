#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QThread>
#include <QVariantList>

#include <atomic>
#include <functional>

// Zaplecze aplikacji „Ustawienia”: układy klawiatury (xkb), motyw, język, dźwięk (pactl), sieć (nmcli).
class SettingsBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString initialPage READ initialPage CONSTANT)
    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY wifiChanged)
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY wifiChanged)
    Q_PROPERTY(bool wifiKnown READ wifiKnown NOTIFY wifiChanged)          // stan Wi-Fi już sprawdzony (do tego czasu „Sprawdzanie…”)
    Q_PROPERTY(bool btKnown READ btKnown NOTIFY btChanged)
    Q_PROPERTY(QString activeSsid READ activeSsid NOTIFY wifiChanged)
    Q_PROPERTY(bool hasTouchpad READ hasTouchpad CONSTANT)
    Q_PROPERTY(bool hasBattery READ hasBattery CONSTANT)
    Q_PROPERTY(QString cpuModel READ cpuModel CONSTANT)
    Q_PROPERTY(QString gpuName READ gpuName CONSTANT)

public:
    explicit SettingsBackend(const QString &initialPage, QObject *parent = nullptr);
    ~SettingsBackend() override;
    // Polecenia systemowe (pactl, nmcli, bluetoothctl…) nie blokują okna: listy odświeżane są w wątkach tła,
    // a akcje w jednej kolejce tła (po kolei). Przed końcem programu czekamy na zaczęte prace.
    static void waitForBackground(int ms = 4000);
    static QString exec(const QString &program, const QStringList &args, int timeoutMs = 4000);

    QString initialPage() const { return m_page; }
    QString cpuModel() const;
    QString gpuName() const;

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

    // --- dźwięk ---
    Q_INVOKABLE QVariantList audioDevices(const QString &kind) const;   // "sink" | "source" (blokuje – testy)
    Q_INVOKABLE void refreshAudio();                                     // w tle; wynik: audioListed
    Q_INVOKABLE void setDefaultAudio(const QString &kind, const QString &name);
    Q_INVOKABLE void setAudioVolume(const QString &kind, const QString &name, double v);
    Q_INVOKABLE void setAudioMute(const QString &kind, const QString &name, bool mute);

    // --- rozdzielczość (D-Bus org.kafel.Output, usługa w Kaflu) ---
    Q_INVOKABLE QVariantList outputs() const;                  // [{name, description, enabled, current:{w,h,hz}, modes:[{w,h,hz,preferred}]}]
    Q_INVOKABLE void outputSetMode(const QString &head, int w, int h, double hz);   // wynik: outputModeApplied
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
    Q_INVOKABLE QStringList accents() const;                   // kolory akcentu do wyboru (jak w Personalizuj)

    // --- autostart (wyłączenie dotyczy tylko Kafla) ---
    Q_INVOKABLE QVariantList autostartEntries() const;      // [{file, name, comment, icon, exec, enabled, hiddenEverywhere, userEntry}]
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

    // --- Bluetooth (bluetoothctl) ---
    Q_PROPERTY(bool btAvailable READ btAvailable NOTIFY btChanged)
    Q_PROPERTY(bool btPowered READ btPowered NOTIFY btChanged)
    bool btAvailable() const { return m_btAvailable; }
    bool btPowered() const { return m_btPowered; }
    Q_INVOKABLE void refreshBluetooth();                   // stan + lista urządzeń (btDevices)
    Q_INVOKABLE void setBtPowered(bool on);
    Q_INVOKABLE void btScan();                             // ok. 8 s wyszukiwania; potem btDevices
    Q_INVOKABLE void btAction(const QString &action, const QString &mac);   // connect | disconnect | pair | remove

    // --- sieć ---
    bool wifiAvailable() const { return m_wifiAvailable; }
    bool wifiEnabled() const { return m_wifiEnabled; }
    bool wifiKnown() const { return m_wifiKnown; }
    bool btKnown() const { return m_btKnown; }
    QString activeSsid() const { return m_activeSsid; }
    Q_INVOKABLE void refreshNetwork();                           // stan + lista sieci (wifiScanned)
    Q_INVOKABLE void setWifiEnabled(bool on);
    Q_INVOKABLE void connectWifi(const QString &ssid, const QString &password);
    Q_INVOKABLE void disconnectWifi();
    Q_INVOKABLE bool hasNetworkEditor() const;
    Q_INVOKABLE void openNetworkEditor();

    Q_INVOKABLE QString run(const QString &program, const QStringList &args, int timeoutMs = 4000) const;

signals:
    void wifiChanged();
    void outputModeApplied(bool ok);
    void btChanged();
    void btDevices(const QVariantList &devices);   // [{mac, name, paired, connected, trusted}]
    void btScanning(bool on);
    void wifiScanned(const QVariantList &networks);              // [{ssid, signal, security, active}]
    void audioListed(const QVariantList &sinks, const QVariantList &sources);
    void defaultAppsChanged();
    void operationFinished(const QString &what, bool ok, const QString &message);

private:
    void async(const QString &what, const QString &program, const QStringList &args);
    // praca w osobnym wątku, wynik (done) w wątku okna; nic nie robi, gdy obiekt już nie istnieje
    void background(std::function<QVariant()> work, std::function<void(const QVariant &)> done);
    // akcja w kolejce tła (wykonywane po kolei, w kolejności wywołań), potem opcjonalnie done w wątku okna
    void queueAction(std::function<void()> work, std::function<void()> done = {});
    static QVariantList listAudio(const QString &kind);
    void scanWifi();
    QThread m_worker;
    QObject *m_workerCtx = nullptr;
    bool m_audioBusy = false, m_btBusy = false, m_netBusy = false;
    bool m_wifiKnown = false, m_btKnown = false;
    QMutex m_volMutex;
    QHash<QString, double> m_volWanted;     // „kind|name” -> ostatnia wartość z suwaka (wysyłamy tylko ją)

    QString m_page;
    bool m_wifiAvailable = false, m_wifiEnabled = false;
    bool m_btAvailable = false, m_btPowered = false;
    QString m_activeSsid;
};
