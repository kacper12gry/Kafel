#pragma once

#include "readerkeys.h"

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>

class QDBusServiceWatcher;

// Czytnik ekranu (Orca) w sesji Kafla: uruchamia go i pilnuje (Ustawienia → Dostępność, Super+Alt+S), daje mu klawisze poleceń
// (org.freedesktop.a11y.KeyboardMonitor, tak jak GNOME) i mówi przez niego to, co pokazuje sama powłoka (qml/Narrator.qml).
// Programy czytnik czyta sam przez AT-SPI. Powłoka na AT-SPI nie wchodzi: nie zabiera klawiatury programom, więc nie miałaby
// czego zgłosić, a most Qt rozsyłałby jej klawisze (także hasło z ekranu blokady) po magistrali dostępności.
class ScreenReader : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(bool speaking READ speaking NOTIFY changed)              // działa i przyjmuje zdania
    Q_PROPERTY(bool secret WRITE setSecret READ secret NOTIFY secretChanged)   // ekran blokady albo okno hasła
    Q_PROPERTY(QString spoken READ spoken NOTIFY said)                  // ostatnie zdanie – dla testów
public:
    explicit ScreenReader(QObject *parent = nullptr);
    ~ScreenReader() override;
    static ScreenReader *instance();

    std::function<QProcessEnvironment()> environment;
    Q_INVOKABLE void setWanted(bool on);
    void shutdown();                                    // koniec sesji
    static bool installed();
    bool speaking() const { return m_speaking; }
    bool secret() const { return m_secret; }
    void setSecret(bool on);
    QString spoken() const { return m_spoken; }
    Q_INVOKABLE void say(const QString &text);

    // klawisz z karty wejścia (KmsInput) albo z okna (KeyFilter); true = należy do czytnika
    bool key(uint code, uint sym, uint state, const QString &text, bool pressed, bool repeat);
    bool isModifier(uint sym) const { return m_keys.isModifier(sym); }
    void resetKeys() { m_keys.reset(); }
    // tryb KMS: klawisze przechodzą przez KmsInput, KeyFilter już ich nie pyta
    void setDirect() { m_direct = true; }
    bool direct() const { return m_direct; }

signals:
    void changed();
    void said();
    void secretChanged();
    void activity();                // klawisz czytnika to też obecność użytkownika
    void missing();                 // włączony, a Orki nie ma w systemie
    void failed();                  // kończy się zaraz po uruchomieniu

private:
    friend class KeyboardMonitorAdaptor;
    bool allowed(const QDBusMessage &call);
    void launch();
    void stopReader();
    void finished();
    void setSpeaking(bool on);

    ReaderKeys m_keys;
    QElapsedTimer m_clock;
    QDBusServiceWatcher *m_clients = nullptr, *m_reader = nullptr;
    QProcess *m_process = nullptr;
    QTimer m_retry;
    QList<qint64> m_starts;
    QString m_spoken;
    bool m_wanted = false, m_speaking = false, m_secret = false, m_direct = false, m_foreign = false;
};

struct ReaderStroke { uint sym = 0, mods = 0; };
Q_DECLARE_METATYPE(ReaderStroke)
QDBusArgument &operator<<(QDBusArgument &a, const ReaderStroke &s);
const QDBusArgument &operator>>(const QDBusArgument &a, ReaderStroke &s);

class KeyboardMonitorAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.a11y.KeyboardMonitor")
    Q_CLASSINFO("D-Bus Introspection",
                "<interface name=\"org.freedesktop.a11y.KeyboardMonitor\">"
                "<method name=\"GrabKeyboard\"/><method name=\"UngrabKeyboard\"/>"
                "<method name=\"WatchKeyboard\"/><method name=\"UnwatchKeyboard\"/>"
                "<method name=\"SetKeyGrabs\"><arg type=\"au\" name=\"modifiers\" direction=\"in\"/><arg type=\"a(uu)\" name=\"keystrokes\" direction=\"in\"/></method>"
                "<signal name=\"KeyEvent\"><arg type=\"b\" name=\"released\"/><arg type=\"u\" name=\"state\"/><arg type=\"u\" name=\"keysym\"/>"
                "<arg type=\"u\" name=\"unichar\"/><arg type=\"q\" name=\"keycode\"/></signal>"
                "</interface>")
public:
    explicit KeyboardMonitorAdaptor(ScreenReader *r) : QDBusAbstractAdaptor(r), m_r(r) {}
public slots:
    void GrabKeyboard(const QDBusMessage &m) { if (m_r->allowed(m)) m_r->m_keys.client(m.service()).grabAll = true; }
    void UngrabKeyboard(const QDBusMessage &m) { if (m_r->allowed(m)) m_r->m_keys.client(m.service()).grabAll = false; }
    void WatchKeyboard(const QDBusMessage &m) { if (m_r->allowed(m)) m_r->m_keys.client(m.service()).watchAll = true; }
    void UnwatchKeyboard(const QDBusMessage &m) { if (m_r->allowed(m)) m_r->m_keys.client(m.service()).watchAll = false; }
    void SetKeyGrabs(const QList<uint> &modifiers, const QList<ReaderStroke> &keystrokes, const QDBusMessage &m);
private:
    ScreenReader *m_r;
};
