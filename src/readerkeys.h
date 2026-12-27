#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <functional>

// Które klawisze należą do czytnika ekranu (org.freedesktop.a11y.KeyboardMonitor, usługa: src/screenreader.*). Pytane przed
// xkb i przed skrótami Kafla: klawisz czytnika nie zmienia stanu klawiatury (Caps Lock) i nie widzi go żaden program.
//  - modyfikator czytnika (Insert, Caps Lock) i wszystko, co naciśnięto w czasie trzymania go, idzie tylko do czytnika;
//    ten sam modyfikator naciśnięty zaraz drugi raz działa zwyczajnie (przełącza Caps Lock)
//  - setSecret (ekran blokady, okno hasła): czytnik widzi tylko swoje polecenia i same Shift, Ctrl, Alt – nigdy wpisywanych znaków
class ReaderKeys
{
public:
    struct Stroke { uint sym = 0, mods = 0; };
    struct Client { bool grabAll = false, watchAll = false; QList<uint> modifiers; QList<Stroke> strokes; };
    struct Event { uint code = 0, sym = 0, state = 0, unichar = 0; bool pressed = false, repeat = false; };
    static constexpr qint64 DoubleMs = 400;

    std::function<void(const QString &client, const Event &e)> send;

    Client &client(const QString &name) { return m_clients[name]; }
    void remove(const QString &name) { m_clients.remove(name); if (m_clients.isEmpty()) reset(); }
    bool idle() const { return m_clients.isEmpty(); }
    void reset() { m_eaten.clear(); m_down.clear(); m_last = 0; }       // puszczeń nie zobaczymy (inna konsola, utrata fokusu)
    void setSecret(bool on) { m_secret = on; }
    bool isModifier(uint sym) const;
    bool key(const Event &e, qint64 nowMs);         // true: klawisz jest czytnika, dalej nie idzie

private:
    static bool plainModifier(uint sym) { return sym >= 0xffe1 && sym <= 0xffee && sym != 0xffe5 && sym != 0xffe6; }   // Shift, Ctrl, Alt, Super
    bool grabs(const Client &c, const Event &e) const;
    void tell(const Event &e, bool ours) const;

    QHash<QString, Client> m_clients;
    QSet<uint> m_eaten;            // kody wciśniętych klawiszy, które wziął czytnik – ich puszczenia też są jego
    QSet<uint> m_down;             // …z tego trzymane modyfikatory czytnika
    uint m_last = 0;
    qint64 m_lastAt = 0;
    bool m_secret = false;
};
