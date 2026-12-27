#pragma once

// Metody wprowadzania (chiński, japoński, koreański…): fcitx5 albo IBus przez zwp_input_method_v2 i zwp_virtual_keyboard_v1.
//  - program uruchamia Kafel (Ustawienia → Klawiatura) i tylko on – ten proces i jego potomkowie – widzi oba protokoły:
//    widać w nich każdy klawisz i można nimi pisać do każdego programu;
//  - działa w polach programów (text-input) i powłoki tak samo: element z fokusem dostaje QInputMethodEvent, a QWaylandQuickItem
//    przekazuje go programowi;
//  - w polu hasła jest zawsze odłączona, a skróty Kafla działają przed nią (KeyFilter);
//  - modyfikatory dostaje i metoda, i program, więc stan klawiatury programu jest zawsze prawdziwy.

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QProcessEnvironment>
#include <QRectF>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <functional>

struct wl_client;
struct wl_resource;
struct xkb_context;
struct xkb_keymap;
struct xkb_state;
class QInputMethodEvent;
class QKeyEvent;
class QProcess;
class QWaylandCompositor;
class QWaylandSurface;
class QWindow;
class InputMethodV2;
class InputMethodContext;
class InputMethodManagerV2;
class KeyboardGrabV2;
class InputPopupV2;
class VirtualKeyboardManagerV1;

class InputMethod : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)              // metoda połączona z Kaflem
    Q_PROPERTY(bool active READ active NOTIFY changed)                // jest pole, w którym pisze
    Q_PROPERTY(QList<QObject *> popups READ popups NOTIFY popupsChanged)   // QWaylandSurface z listą znaków
    Q_PROPERTY(QRectF cursor READ cursor NOTIFY cursorChanged)        // kursor tekstu w oknie window
    Q_PROPERTY(QWindow *window READ window NOTIFY cursorChanged)
public:
    static InputMethod *instance();
    static bool allowed(const wl_client *client);                     // filtr globali
    static bool restricted(const char *interface);

    void setCompositor(QWaylandCompositor *compositor);
    void setMethod(const QString &id);                                // "" | fcitx5 | ibus
    void shutdown();
    std::function<QProcessEnvironment()> environment;

    bool running() const { return m_method; }
    bool active() const { return m_active; }
    QList<QObject *> popups() const;
    QRectF cursor() const { return m_cursor; }
    QWindow *window() const;
    Q_INVOKABLE void placed(QObject *surface, const QRectF &item, qreal scale);    // powłoka położyła okienko: metoda ma wiedzieć, gdzie kursor

    // KeyFilter: track() – każdy klawisz, key() – tylko te, których nie zabrała powłoka; true = zdarzenie idzie do metody
    void track(const QKeyEvent *event);
    bool key(QKeyEvent *event);
    bool injecting() const { return m_injecting; }
    void resetKeys();                                                 // inna konsola: puszczeń już nie zobaczymy

    // protokół (inputmethod.cpp)
    struct Pending { QString commit, preedit; int begin = 0, end = 0; uint before = 0, after = 0; };
    void apply(const Pending &p);
    void setMethodObject(InputMethodV2 *m);
    void setGrab(KeyboardGrabV2 *g);
    void addPopup(InputPopupV2 *p);
    void removePopup(InputPopupV2 *p);
    void virtualKey(uint code, bool pressed);
    void queriesChanged(Qt::InputMethodQueries queries);
    void restart();                                                   // pole zmieniło tekst samo: metoda zaczyna od nowa

    // odległość w bajtach UTF-8 od kursora -> liczba znaków UTF-16 (przed kursorem / po nim)
    static int unitsBefore(const QString &text, int cursor, uint bytes);
    static int unitsAfter(const QString &text, int cursor, uint bytes);
    static int unitsAt(const QString &text, int byte);                // pozycja w bajtach -> w znakach; ujemna zostaje

signals:
    void changed();
    void popupsChanged();
    void cursorChanged();
    void failed(const QString &label);                                // kończy się od razu po uruchomieniu

private:
    InputMethod();
    void launch();
    void finished();
    void evaluate();
    void deactivate();
    void sendState(bool force);
    void buildKeymap();
    void sendKeymap();
    void sendModifiers(bool force = false);
    void deliver(QKeyEvent *event);
    static bool isModifier(quint32 sym);

    QWaylandCompositor *m_compositor = nullptr;
    VirtualKeyboardManagerV1 *m_keyboards = nullptr;
    InputMethodManagerV2 *m_manager = nullptr;
    InputMethodContext *m_context = nullptr;
    InputMethodV2 *m_method = nullptr;
    KeyboardGrabV2 *m_grab = nullptr;
    QList<InputPopupV2 *> m_popups;

    QString m_id;
    QProcess *m_process = nullptr;
    QTimer m_retry, m_later;
    QElapsedTimer m_clock;
    QList<qint64> m_starts;

    QPointer<QObject> m_field;
    bool m_active = false, m_sending = false, m_injecting = false, m_hasPreedit = false;
    QString m_text;                                                   // tekst wokół kursora
    int m_position = 0, m_anchor = 0;
    uint m_hint = 0, m_purpose = 0;
    QRectF m_cursor;

    xkb_context *m_xkb = nullptr;
    xkb_keymap *m_keymap = nullptr;
    xkb_state *m_state = nullptr;
    QList<uint> m_sentMods;
    QHash<uint, QKeyEvent *> m_taken;                                 // wciśnięte klawisze oddane metodzie
    QSet<uint> m_passed;                                              // …z nich te, które metoda oddała programowi
};
