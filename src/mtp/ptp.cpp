#include "ptp.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace ptp {

static void put(Bytes &b, uint64_t v, int bytes) { for (int i = 0; i < bytes; ++i) b.push_back(uint8_t(v >> (8 * i))); }

void putString(Bytes &b, const std::string &s)
{
    std::vector<uint16_t> w;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]);
        int n = c < 0x80 ? 1 : c >> 5 == 6 ? 2 : c >> 4 == 14 ? 3 : c >> 3 == 30 ? 4 : 0;
        uint32_t u = n == 1 ? c : n == 2 ? c & 31 : n == 3 ? c & 15 : c & 7;
        if (!n || i + size_t(n) > s.size()) { u = 0xfffd; n = 1; }
        else for (int k = 1; k < n; ++k) u = u << 6 | (uint8_t(s[i + size_t(k)]) & 63);
        i += size_t(n);
        if (u >= 0x10000) { u -= 0x10000; w.push_back(uint16_t(0xd800 | u >> 10)); w.push_back(uint16_t(0xdc00 | (u & 0x3ff))); }
        else w.push_back(uint16_t(u));
    }
    if (w.empty()) { b.push_back(0); return; }                              // pusty tekst to samo zero, bez zakończenia
    if (w.size() > 254) w.resize(254);
    b.push_back(uint8_t(w.size() + 1));
    for (uint16_t c : w) put(b, c, 2);
    put(b, 0, 2);
}

uint64_t Reader::number(int bytes)
{
    if (left() < size_t(bytes)) { m_good = false; m_at = m_b.size(); return 0; }
    uint64_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= uint64_t(m_b[m_at++]) << (8 * i);
    return v;
}

std::string Reader::string()
{
    std::string out;
    const int n = int(number(1));
    bool ended = false;
    for (int i = 0; i < n && m_good; ++i) {
        uint32_t u = u16();
        if (!u) ended = true;
        if (ended) continue;
        if (u >= 0xd800 && u < 0xdc00 && i + 1 < n) { const uint32_t low = u16(); ++i; u = low >= 0xdc00 && low < 0xe000 ? 0x10000 + ((u & 0x3ff) << 10 | (low & 0x3ff)) : 0xfffd; }
        else if (u >= 0xd800 && u < 0xe000) u = 0xfffd;
        if (u < 0x80) out += char(u);
        else if (u < 0x800) { out += char(0xc0 | u >> 6); out += char(0x80 | (u & 63)); }
        else if (u < 0x10000) { out += char(0xe0 | u >> 12); out += char(0x80 | (u >> 6 & 63)); out += char(0x80 | (u & 63)); }
        else { out += char(0xf0 | u >> 18); out += char(0x80 | (u >> 12 & 63)); out += char(0x80 | (u >> 6 & 63)); out += char(0x80 | (u & 63)); }
    }
    return out;
}

std::vector<uint32_t> Reader::array(int bytes)
{
    std::vector<uint32_t> out;
    const uint32_t n = u32();
    if (uint64_t(n) * uint64_t(bytes) > left()) { m_good = false; return out; }
    out.reserve(n);
    for (uint32_t i = 0; i < n; ++i) out.push_back(uint32_t(number(bytes)));
    return out;
}

// „20240131T235959”, dalej czasem „.0”, „Z” albo „+0100”
int64_t parseDate(const std::string &s)
{
    tm t {};
    if (std::sscanf(s.c_str(), "%4d%2d%2dT%2d%2d%2d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return 0;
    t.tm_year -= 1900; t.tm_mon -= 1; t.tm_isdst = -1;
    const size_t zone = s.find_first_of("Z+-", 15);
    if (zone == std::string::npos) return std::max<int64_t>(0, mktime(&t));
    int h = 0, m = 0;
    if (s[zone] != 'Z') std::sscanf(s.c_str() + zone + 1, "%2d%2d", &h, &m);
    return std::max<int64_t>(0, timegm(&t) - (s[zone] == '-' ? -1 : 1) * (h * 3600 + m * 60));
}

std::string formatDate(int64_t when)
{
    const time_t t = time_t(when);
    tm l {};
    localtime_r(&t, &l);
    char b[32];
    std::strftime(b, sizeof b, "%Y%m%dT%H%M%S", &l);
    return b;
}

// Dokłada odebrane dane do m_pending, aż będzie ich need. Pusty pakiet kończy poprzednią porcję i nic nie znaczy.
bool Session::fill(size_t need, int timeoutMs)
{
    const size_t packet = m_link.packet();
    if (m_buffer.empty()) m_buffer.resize(std::max<size_t>(128 * 1024 / packet * packet, packet));
    for (int empty = 0; m_pending.size() < need;) {
        const int n = m_link.receive(m_buffer.data(), m_buffer.size(), timeoutMs);
        if (n < 0 || (n == 0 && ++empty > 3)) return false;
        m_pending.insert(m_pending.end(), m_buffer.begin(), m_buffer.begin() + n);
    }
    return true;
}

Reply Session::transact(uint16_t op, std::initializer_list<uint32_t> params, const Sink *sink, uint64_t size, const Source *source)
{
    constexpr int kTimeout = 30000;
    Reply r;
    if (m_lost) return r;
    const auto lost = [&] { m_lost = true; return Reply(); };
    const uint32_t id = op == OpenSession || op == GetDeviceInfo ? 0 : ++m_id;
    m_pending.clear();
    Bytes c;
    put(c, 12 + 4 * params.size(), 4); put(c, 1, 2); put(c, op, 2); put(c, id, 4);
    for (uint32_t p : params) put(c, p, 4);
    if (m_link.send(c.data(), c.size(), kTimeout) < 0) return lost();

    const size_t packet = m_link.packet();
    if (source) {
        const uint64_t total = size + 12;
        Bytes b;
        put(b, std::min<uint64_t>(total, 0xffffffffu), 4); put(b, 2, 2); put(b, op, 2); put(b, id, 4);
        for (uint64_t done = 0; done < total;) {
            const size_t head = done ? 0 : 12, part = size_t(std::min<uint64_t>(total - done, std::max<size_t>(256 * 1024 / packet * packet, packet)));
            b.resize(part);
            // źródło nie może zawieść w połowie: urządzenie czeka na zapowiedzianą liczbę bajtów
            if (part > head && !(*source)(b.data() + head, part - head)) return lost();
            if (m_link.send(b.data(), part, kTimeout) < 0) return lost();
            done += part;
        }
        if (total % packet == 0 && m_link.send(nullptr, 0, kTimeout) < 0) return lost();
    }

    // przyjęcie dużego pliku: urządzenie odpowiada dopiero po zapisaniu
    const int patience = source ? 120000 : kTimeout;
    for (int guard = 0; guard < 8; ++guard) {
        if (!fill(12, patience)) return lost();
        Bytes head(m_pending.begin(), m_pending.begin() + 12);
        Reader h(head);
        const uint32_t length = h.u32();
        const uint16_t type = h.u16(), code = h.u16();
        const uint32_t reply = h.u32();
        if (length < 12) return lost();
        if (type == 2) {                                                    // dane
            const bool endless = length == 0xffffffffu;                     // powyżej 4 GB: do pierwszego niepełnego pakietu
            uint64_t left = endless ? ~0ull : length - 12;
            m_pending.erase(m_pending.begin(), m_pending.begin() + 12);
            bool wanted = sink != nullptr && reply == id;
            const size_t full = m_buffer.size();
            bool more = !endless || m_pending.empty() || (m_pending.size() + 12) % packet == 0;
            if (!m_pending.empty()) {
                const size_t n = size_t(std::min<uint64_t>(left, m_pending.size()));
                if (wanted) wanted = (*sink)(m_pending.data(), n);
                m_pending.erase(m_pending.begin(), m_pending.begin() + long(n));
                if (!endless) left -= n;
            }
            while (left && more) {
                const size_t ask = endless ? full : size_t(std::min<uint64_t>(full, (left + packet - 1) / packet * packet));
                const int n = m_link.receive(m_buffer.data(), ask, kTimeout);
                if (n < 0 || (n == 0 && !endless)) return lost();
                const size_t used = size_t(std::min<uint64_t>(left, uint64_t(n)));
                if (wanted && used) wanted = (*sink)(m_buffer.data(), used);
                m_pending.insert(m_pending.end(), m_buffer.begin() + long(used), m_buffer.begin() + n);
                if (endless) more = n > 0 && size_t(n) % packet == 0;
                else left -= used;
            }
        } else if (type == 3) {
            if (length > 12 + 64 || !fill(length, kTimeout)) return lost();
            Bytes body(m_pending.begin() + 12, m_pending.begin() + long(length));
            m_pending.erase(m_pending.begin(), m_pending.begin() + long(length));
            if (reply != id && op != OpenSession && op != GetDeviceInfo) continue;      // spóźniona odpowiedź na przerwane polecenie
            Reader b(body);
            r.code = code;
            for (uint32_t &p : r.p) { if (b.left() < 4) break; p = b.u32(); }
            return r;
        } else {
            return lost();
        }
    }
    return lost();
}

Reply Session::command(uint16_t op, std::initializer_list<uint32_t> params, Bytes *data)
{
    if (!data) return transact(op, params, nullptr, 0, nullptr);
    data->clear();
    const Sink sink = [data](const uint8_t *p, size_t n) {
        if (data->size() + n > 256u << 20) return false;
        data->insert(data->end(), p, p + n);
        return true;
    };
    return transact(op, params, &sink, 0, nullptr);
}
Reply Session::receive(uint16_t op, std::initializer_list<uint32_t> params, const Sink &sink) { return transact(op, params, &sink, 0, nullptr); }
Reply Session::send(uint16_t op, std::initializer_list<uint32_t> params, uint64_t size, const Source &source) { return transact(op, params, nullptr, size, &source); }

bool Session::open()
{
    Bytes d;
    for (int attempt = 0;; ++attempt) {
        m_lost = false;
        if (command(GetDeviceInfo, {}, &d).ok()) {
            Reply r = command(OpenSession, { 1 });
            if (r.code == SessionOpen) { command(CloseSession, {}); r = command(OpenSession, { 1 }); }     // po programie, który nie skończył
            if (r.ok()) break;
        }
        if (!m_link.recover(attempt)) return false;
    }
    Reader r(d);
    r.u16(); r.u32(); r.u16(); r.string(); r.u16();
    for (uint32_t op : r.array(2)) m_ops.insert(uint16_t(op));
    r.array(2);
    const std::vector<uint32_t> properties = r.array(2);
    r.array(2); r.array(2);
    manufacturer = r.string();
    model = r.string();
    if (can(GetDevicePropValue) && std::find(properties.begin(), properties.end(), uint32_t(DeviceName)) != properties.end()) {
        Bytes v;
        if (command(GetDevicePropValue, { DeviceName }, &v).ok()) name = Reader(v).string();
    }
    return !m_lost;
}

void Session::close() { if (!m_lost) command(CloseSession, {}); }

Reply Session::storage(uint32_t id, Storage *out)
{
    Bytes d;
    const Reply r = command(GetStorageInfo, { id }, &d);
    if (!r.ok()) return r;
    Reader b(d);
    b.u16(); b.u16();
    const uint16_t access = b.u16();
    out->id = id;
    out->total = b.number(8);
    out->free = b.number(8);
    b.u32();
    out->name = b.string();
    const std::string label = b.string();
    if (out->name.empty()) out->name = label;
    out->readOnly = access != 0;
    if (out->total == ~0ull) out->total = 0;
    if (out->free == ~0ull) out->free = 0;
    return r;
}

Reply Session::storages(std::vector<Storage> *out)
{
    out->clear();
    Bytes d;
    Reply r = command(GetStorageIDs, {}, &d);
    if (!r.ok()) return r;
    for (uint32_t id : Reader(d).array(4)) {
        if (!(id & 0xffff)) continue;                                       // gniazdo bez karty
        Storage s;
        const Reply i = storage(id, &s);
        if (i.ok()) out->push_back(s);
        else if (m_lost) return i;
    }
    return r;
}

Reply Session::info(uint32_t handle, Object *o)
{
    Bytes d;
    Reply r = command(GetObjectInfo, { handle }, &d);
    if (!r.ok()) return r;
    Reader b(d);
    o->handle = handle;
    o->storage = b.u32();
    o->format = b.u16();
    b.u16();
    o->size = b.u32();
    b.skip(2 + 4 * 6);                                                      // miniatura i wymiary obrazu
    o->parent = b.u32();
    const uint16_t association = b.u16();
    b.skip(8);
    o->name = b.string();
    const std::string captured = b.string(), modified = b.string();
    if (!b.good() && o->name.empty()) { r.code = GeneralError; return r; }
    if (association == 1 && o->size == 0) o->format = Folder;
    o->modified = parseDate(modified.empty() ? captured : modified);
    if (o->size == 0xffffffffu && can(GetObjectPropValue)) {                // powyżej 4 GB
        Bytes v;
        if (command(GetObjectPropValue, { handle, PropSize }, &v).ok() && v.size() >= 8) o->size = Reader(v).number(8);
    }
    return r;
}

// Jedna właściwość wszystkich obiektów katalogu naraz. Niektóre telefony odpowiadają bzdurami – list() to sprawdza.
std::map<uint32_t, std::string> Session::props(uint32_t parent, uint16_t prop, std::map<uint32_t, uint64_t> *numbers)
{
    std::map<uint32_t, std::string> out;
    Bytes d;
    if (!command(GetObjectPropList, { parent == Root ? 0 : parent, 0, prop, 0, 1 }, &d).ok()) return out;
    Reader b(d);
    const uint32_t n = b.u32();
    for (uint32_t i = 0; i < n && b.good(); ++i) {
        const uint32_t handle = b.u32();
        const uint16_t which = b.u16(), type = b.u16();
        std::string text;
        uint64_t value = 0;
        if (type == 0xffff) text = b.string();
        else if (type >= 1 && type <= 8) value = b.number(1 << ((type - 1) / 2));
        else break;
        if (!b.good() || which != prop) continue;
        if (numbers) (*numbers)[handle] = value; else out[handle] = text;
    }
    return out;
}

Reply Session::list(uint32_t storage, uint32_t parent, std::vector<Object> *out)
{
    out->clear();
    Bytes d;
    const Reply r = command(GetObjectHandles, { storage, 0, parent }, &d);
    if (!r.ok()) return r;
    const std::vector<uint32_t> handles = Reader(d).array(4);
    std::map<uint32_t, std::string> names, dates;
    std::map<uint32_t, uint64_t> sizes, formats;
    if (m_listed && handles.size() > 8 && can(GetObjectPropList)) {
        names = props(parent, PropName, nullptr);
        if (!names.empty()) props(parent, PropFormat, &formats);
        if (!formats.empty()) props(parent, PropSize, &sizes);
        if (!sizes.empty()) dates = props(parent, PropModified, nullptr);
        if (m_lost) return Reply();
        size_t known = 0;
        for (uint32_t h : handles) known += names.count(h) && formats.count(h) && sizes.count(h);
        if (known < handles.size() / 2) m_listed = false;                   // dalej po jednym
    }
    for (uint32_t h : handles) {
        Object o;
        if (const auto n = names.find(h); n != names.end() && !n->second.empty() && formats.count(h) && sizes.count(h)) {
            o.handle = h; o.name = n->second; o.format = uint16_t(formats[h]); o.size = sizes[h];
            if (dates.count(h)) o.modified = parseDate(dates[h]);
        } else if (!info(h, &o).ok()) {
            if (m_lost) return Reply();
            continue;                                                       // zniknął w międzyczasie
        }
        o.storage = storage; o.parent = parent;
        out->push_back(o);
    }
    return r;
}

Reply Session::read(uint32_t handle, uint64_t offset, uint32_t size, Bytes *out)
{
    if (can(GetPartialObject64)) return command(GetPartialObject64, { handle, uint32_t(offset), uint32_t(offset >> 32), size }, out);
    return command(GetPartialObject, { handle, uint32_t(offset), size }, out);
}

Reply Session::create(const Object &o, const Source &source, uint32_t *handle)
{
    Bytes b;
    put(b, o.storage, 4); put(b, o.format, 2); put(b, 0, 2); put(b, std::min<uint64_t>(o.size, 0xffffffffu), 4);
    put(b, 0, 2); for (int i = 0; i < 6; ++i) put(b, 0, 4);
    put(b, o.parent == Root ? 0 : o.parent, 4); put(b, o.folder() ? 1 : 0, 2); put(b, 0, 4); put(b, 0, 4);
    putString(b, o.name);
    const std::string date = formatDate(o.modified);
    putString(b, date); putString(b, date); putString(b, "");
    size_t at = 0;
    Reply r = send(SendObjectInfo, { o.storage, o.parent }, b.size(), [&](uint8_t *p, size_t n) { std::memcpy(p, b.data() + at, n); at += n; return true; });
    if (!r.ok()) return r;
    *handle = r.p[2];
    if (o.folder()) return r;
    r = send(SendObject, {}, o.size, source);
    if (!r.ok() && !m_lost) command(DeleteObject, { *handle, 0 });
    return r;
}

Reply Session::rename(uint32_t handle, const std::string &to)
{
    Bytes b;
    putString(b, to);
    size_t at = 0;
    return send(SetObjectPropValue, { handle, PropName }, b.size(), [&](uint8_t *p, size_t n) { std::memcpy(p, b.data() + at, n); at += n; return true; });
}

}
