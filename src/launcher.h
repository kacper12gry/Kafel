#pragma once

#include <QHash>
#include <QMutex>
#include <atomic>
#include <QObject>
#include <functional>
#include <QProcessEnvironment>
#include <QVariantList>

class AppModel;
class XWayland;
class Recovery;

// Uruchamianie aplikacji jako klientów kompozytora oraz akcje sesji.
class Launcher : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString socketName READ socketName CONSTANT)
    Q_PROPERTY(QString keyboardLayout READ keyboardLayout CONSTANT)
    Q_PROPERTY(bool nested READ nested CONSTANT)
    Q_PROPERTY(bool session READ session CONSTANT)
    Q_PROPERTY(QString x11Display READ x11Display NOTIFY x11DisplayChanged)

public:
    explicit Launcher(AppModel *apps, QObject *parent = nullptr);

    QString socketName() const { return m_socketName; }
    QString keyboardLayout() const;
    bool nested() const;
    bool session() const;
    // ekran X dla programów X11 (":N", gdy działa XWayland Kafla)
    QString x11Display() const;
    void setInputMethod(std::function<QString()> id) { m_inputMethod = std::move(id); }      // „fcitx5”, „ibus” albo puste
    QProcessEnvironment clientEnvironment() const;      // środowisko programu uruchamianego w Kaflu
    QString qtPlatform() const;                 // QT_QPA_PLATFORM dla programów
    // Włącza XWayland (xwayland-satellite na żądanie): w sesji domyślnie, poza nią z KAFEL_XWAYLAND=1
    Q_INVOKABLE void startXWayland();

    // Przetrwanie awarii: procesy uruchomione przez poprzednika dalej są nasze (koniec sesji ma je zamknąć)
    void setRecovery(Recovery *recovery);

    // Tryb sesji: eksport zmiennych do D-Bus/systemd, agent polkit, autostart XDG.
    Q_INVOKABLE void startSession();

    // activate: nowe okno ma wyjść na wierzch (nie przy przywracaniu okien po zalogowaniu)
    Q_INVOKABLE bool launch(const QString &desktopId, bool activate = true);
    // program z menu uruchomiony już przez autostart tej sesji
    Q_INVOKABLE bool autostarted(const QString &desktopId) const { return m_autostarted.contains(desktopId); }
    Q_INVOKABLE bool run(const QString &commandLine);
    // plik albo katalog w domyślnym programie (xdg-open – ten sam wybór co w Ustawieniach → Domyślne aplikacje)
    Q_INVOKABLE bool openFile(const QString &path);
    Q_INVOKABLE bool openLink(const QString &address);                  // strona albo poczta z powiadomienia; inne adresy odrzuca
    // Zakończenie programu klienta (SIGKILL) – tylko własne procesy użytkownika, nigdy Kafel ani PID 1
    Q_INVOKABLE bool killPid(qint64 pid);
    // okno programu X11: jego PID to wspólny pośrednik (xwayland-satellite) wszystkich programów X11
    Q_INVOKABLE bool isXWayland(qint64 pid) const { return pid > 0 && pid == m_xwaylandPid.load(); }
    // Pamięć rezydentna procesu w bajtach (0, gdy nieznana)
    Q_INVOKABLE qint64 processMemory(qint64 pid) const;
    Q_INVOKABLE QString environment(const QString &name) const { return qEnvironmentVariable(qPrintable(name)); }
    // Testy zarządzania oknami: stan okien (JSON) do pliku z KAFEL_WM_STATE (bez zmiennej – nic)
    Q_INVOKABLE bool wmStateWanted() const { return !qEnvironmentVariableIsEmpty("KAFEL_WM_STATE"); }
    Q_INVOKABLE void writeWmState(const QString &json) const;
    // "logout" | "suspend" | "hibernate" | "suspend-then-hibernate" | "reboot" | "poweroff"; interactive: wolno zapytać
    // o hasło administratora (nie przy uśpieniu, którego nikt nie zlecił – po bezczynności)
    Q_INVOKABLE void power(const QString &action, bool interactive = true);
    // SIGTERM do procesów uruchomionych przez Kafel (wylogowanie / koniec sesji)
    void terminateChildren();
    // Koniec sesji tą samą drogą co SIGTERM (zamknięcie procesów, przywrócenie środowiska, strażnik 3 s):
    // Wyloguj, Ctrl+Alt+Backspace
    static void requestQuit();
    // Inna sesja graficzna tego użytkownika (np. Plasma na innej konsoli) – wtedy nie ruszamy wspólnego
    // środowiska systemd/D-Bus, bo programy z tamtej sesji trafiałyby do Kafla
    static bool otherGraphicalSession();
    // Koniec sesji (także po awarii – kafel-session): środowisko systemd/D-Bus wraca do stanu sprzed Kafla
    static void restoreActivationEnvironment();
    // kafel --quit: SIGTERM do działającego Kafla tego użytkownika; zwraca liczbę zakończonych
    static int quitRunning();
    // Konfiguracja prywatnej magistrali D-Bus (Kafel obok innej sesji graficznej, kafel-session): standardowe
    // usługi sesji bez tych, które montują coś/trzymają stan we wspólnym $XDG_RUNTIME_DIR. Zwraca ścieżkę albo "".
    static QString writePrivateBusConfig();
    // Usługi zablokowane na prywatnej magistrali (nazwy D-Bus)
    static QStringList privateBusBlocked();
    // graphical-session.target na czas sesji (tylko jako jedyna sesja graficzna); stop także po awarii (kafel-session)
    static bool startSessionTarget();
    static void stopSessionTarget();
    // Menedżer dźwięku (WirePlumber) od nowa – Audio::repairWanted; nieuruchomionego nie włącza
    static void restartAudioManager();
    QList<qint64> childPids() const;   // bezpieczne wątkowo

signals:
    void polkitAgentWanted();           // sesja gotowa: zarejestruj agenta polkit
    void x11DisplayChanged();
    void powerFailed(const QString &message);   // logind odmówił (np. trwa aktualizacja, brak uprawnień)
    void launchFailed(const QString &name, const QString &reason);      // program z menu nie ruszył

private:
    void runAutostart(bool systemdSession);
    void resumeAutostart();            // po awarii: programy z autostartu, które padły razem z Kaflem
    QVariantList processes() const;
    static void startKded();
    // activate: program uruchomiony przez użytkownika – dostaje token xdg-activation (jego okno wyjdzie na wierzch,
    // także okno już działającego programu z jedną instancją)
    // appId: nazwa pliku .desktop – program dostaje własną jednostkę systemd
    bool start(const QString &program, const QStringList &args, bool activate = false, const QString &appId = {}, const QString &autostart = {});
    bool runCommand(QStringList command, const QString &appId = {}, const QString &autostart = {});
    QList<qint64> aliveChildren() const;        // z zajętym m_childrenMutex; numer zakończonego programu mógł dostać ktoś inny
    static void moveToScope(const QString &appId, qint64 pid);
    static QString pickSocketName();
    static QString findPolkitAgent();
public:
    // Zapas, gdy własny agent (src/polkitagent.*) nie może działać: agent innego środowiska
    void startForeignPolkitAgent(const QString &reason);
private:
    static QString activationSnapshotPath();
    static void restartForeignPortal();

    AppModel *m_apps;
    QString m_socketName;
    QStringList m_autostarted;
    bool m_scopes = false;             // Kafel to jedyna sesja graficzna: programy we własnych jednostkach
    mutable QMutex m_childrenMutex;
    XWayland *m_xwayland = nullptr;
    std::atomic<qint64> m_xwaylandPid { 0 };   // dla strażnika w osobnym wątku
    Recovery *m_recovery = nullptr;
    std::function<QString()> m_inputMethod;
    struct Child { double start; QString autostart; };
    QHash<qint64, Child> m_childInfo;  // chwila startu i wpis autostartu – stan na wypadek awarii
    QList<qint64> m_children;   // procesy uruchomione przez Kafel – kończone przy wylogowaniu
};
