#include "readerkeys.h"

#include <algorithm>

bool ReaderKeys::isModifier(uint sym) const
{
    return std::any_of(m_clients.cbegin(), m_clients.cend(), [sym](const Client &c) { return c.modifiers.contains(sym); });
}

bool ReaderKeys::grabs(const Client &c, const Event &e) const
{
    if (!m_down.isEmpty() && !c.modifiers.isEmpty()) return true;
    if (c.modifiers.contains(e.sym)) return true;
    if (m_secret) return false;
    return c.grabAll || std::any_of(c.strokes.cbegin(), c.strokes.cend(), [&e](const Stroke &s) { return s.sym == e.sym && s.mods == e.state; });
}

void ReaderKeys::tell(const Event &e, bool ours) const
{
    if (!send || (m_secret && !ours && !plainModifier(e.sym))) return;
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it)
        if (it->watchAll || ours) send(it.key(), e);
}

bool ReaderKeys::key(const Event &e, qint64 nowMs)
{
    if (m_clients.isEmpty()) return false;
    if (!e.pressed) {
        const bool ours = m_eaten.remove(e.code);
        m_down.remove(e.code);
        tell(e, ours);
        return ours;
    }
    if (m_eaten.contains(e.code)) { tell(e, true); return true; }       // powtórzenie trzymanego
    if (isModifier(e.sym) && m_down.isEmpty()) {
        const bool again = e.repeat || (m_last == e.sym && nowMs - m_lastAt < DoubleMs);
        m_last = again ? 0 : e.sym;
        m_lastAt = nowMs;
        if (again) { tell(e, false); return false; }
        m_eaten.insert(e.code);
        m_down.insert(e.code);
        tell(e, true);
        return true;
    }
    m_last = 0;
    const bool ours = !e.repeat && std::any_of(m_clients.cbegin(), m_clients.cend(), [&](const Client &c) { return grabs(c, e); });
    if (ours) m_eaten.insert(e.code);
    tell(e, ours);
    return ours;
}
