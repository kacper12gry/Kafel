#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <functional>

// Klawiatura dla osób, którym trudno trzymać kilka klawiszy naraz albo używać myszy. Stoi między libinput a KmsInput::sendKey
// (kody evdev), więc programy, skróty Kafla i xkb widzą zwykłe klawisze i ruch myszy.
//  - klawisze trwałe: Shift, Ctrl, Alt, AltGr i Super naciśnięte osobno czekają na następny klawisz albo kliknięcie;
//    drugie naciśnięcie zatrzaskuje, trzecie puszcza. Super naciśnięty drugi raz działa jak zwykle (ekran Start).
//    Klawisz przytrzymany razem z innym działa jak bez tej funkcji.
//  - mysz z klawiatury numerycznej (przy wyłączonym Num Lock), a bez niej – tryb wskaźnika na strzałkach (skrót „pointerMode”)
class KeyAssist : public QObject
{
    Q_OBJECT
    // { name, locked } – modyfikatory, które teraz czekają (pasek zadań)
    Q_PROPERTY(QVariantList held READ held NOTIFY heldChanged)
    Q_PROPERTY(bool pointerMode READ pointerMode WRITE setPointerMode NOTIFY pointerModeChanged)
    Q_PROPERTY(bool available READ available CONSTANT)          // wejście ma Kafel (tryb KMS)
public:
    struct Output {
        std::function<void(uint code, bool pressed)> key;
        std::function<void(const QPointF &delta)> move;
        std::function<void(Qt::MouseButton button, bool pressed)> button;
        std::function<void(int steps)> scroll;                  // ząbki kółka, dodatnie = w górę
        std::function<bool()> numLock;
    };
    explicit KeyAssist(QObject *parent = nullptr);
    static KeyAssist *instance();
    void setOutput(const Output &out) { m_out = out; }
    std::function<void(const QPointF &)> mover() const { return m_out.move; }      // ten sam ruch dla zdalnego sterowania
    void configure(const QVariantMap &accessibility);           // pola: SystemConfig::normalizeAccessibility

    void key(uint code, bool pressed);
    void mouseButton(bool pressed);                             // prawdziwa mysz: kliknięcie też zużywa czekające klawisze
    void reset();                                               // nowy stan klawiatury (inna konsola): nic nie puszczamy

    QVariantList held() const;
    bool available() const { return bool(m_out.key); }
    bool pointerMode() const { return m_pointerMode; }
    void setPointerMode(bool on);
    static double speedAt(double seconds, double full);         // piksele/s po tylu sekundach trzymania

signals:
    void heldChanged();
    void pointerModeChanged();

private:
    enum State { Free, Waiting, Locked };
    struct Mod { State state = Free; bool down = false, used = false; };
    static QString modName(uint code);
    bool mouseKey(uint code, bool pressed);
    void press(Qt::MouseButton b, bool on);
    void setDirection(uint code, const QPointF &d, bool on);
    void tick();
    void use();                    // zwykły klawisz albo kliknięcie: trzymane modyfikatory były do czegoś
    void spend();                  // …i po nim: czekające się puszcza
    void letGo(uint code);
    void stopMouse();

    Output m_out;
    bool m_sticky = false, m_mouse = false, m_pointerMode = false, m_spent = false;
    double m_speed = 800;
    QHash<uint, Mod> m_mods;
    QSet<uint> m_plain;            // wciśnięte zwykłe klawisze
    QSet<uint> m_eaten;            // wciśnięte klawisze użyte jako mysz – puszczenia też nie widzi nikt inny
    QHash<uint, QPointF> m_directions;
    Qt::MouseButton m_button = Qt::LeftButton;      // którym przyciskiem klika „5”
    Qt::MouseButtons m_pressed;
    QTimer m_timer;
    QElapsedTimer m_since, m_last;
};
