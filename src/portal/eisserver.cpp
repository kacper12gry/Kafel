#include "eisserver.h"
#include "../displays.h"
#include "../remoteinput.h"
#include "screencastportal.h"

#include <QGuiApplication>
#include <QScreen>
#include <QSocketNotifier>
#include <QTimer>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {
// największe wersje interfejsów; kolejność jak w EisServer::Type
constexpr struct { const char *name; uint version; } kInterfaces[] = {
    { "ei_handshake", 1 }, { "ei_connection", 1 }, { "ei_seat", 2 }, { "ei_device", 3 }, { "ei_pointer", 1 }, { "ei_pointer_absolute", 1 },
    { "ei_scroll", 1 }, { "ei_button", 1 }, { "ei_keyboard", 1 }, { "ei_text", 1 },
};
constexpr quint64 kServerIds = 0xff00000000000000ull;
constexpr uint kHeader = 16, kMaxMessage = 65536;
constexpr int kMaxPending = 512;               // zdarzeń w jednej ramce
enum Reason : uint { ReasonDisconnected = 0, ReasonError = 1, ReasonMode = 2, ReasonProtocol = 3, ReasonValue = 4 };
}

// Wiadomość: identyfikator obiektu (u64), długość z nagłówkiem (u32), numer (u32), argumenty co 4 bajty; kolejność bajtów komputera
class EisServer::Message
{
public:
    Message(quint64 object, uint opcode) { add(object); add(0u); add(opcode); }
    Message &u32(uint v) { add(v); return *this; }
    Message &u64(quint64 v) { add(v); return *this; }
    Message &f32(float v) { add(v); return *this; }
    Message &str(const QByteArray &s)
    {
        add(uint(s.size() + 1));
        m_data += s;
        m_data.append((s.size() / 4 + 1) * 4 - s.size(), '\0');
        return *this;
    }
    Message &null() { add(0u); return *this; }
    QByteArray bytes() const
    {
        QByteArray out = m_data;
        const uint size = uint(out.size());
        memcpy(out.data() + 8, &size, 4);
        return out;
    }

private:
    template<typename T> void add(T v) { m_data.append(reinterpret_cast<const char *>(&v), sizeof v); }
    QByteArray m_data;
};

class EisServer::Reader
{
public:
    explicit Reader(const QByteArray &data) : m_data(data) {}
    uint u32() { return take<uint>(); }
    int i32() { return take<int>(); }
    quint64 u64() { return take<quint64>(); }
    float f32() { const float v = take<float>(); if (!std::isfinite(v)) m_ok = false; return v; }
    QByteArray str()
    {
        const uint size = u32(), padded = (size + 3) / 4 * 4;
        if (!m_ok || !size || size > kMaxMessage || m_at + qsizetype(padded) > m_data.size() || m_data.at(m_at + size - 1) != '\0') { m_ok = false; return {}; }
        const QByteArray out = m_data.mid(m_at, size - 1);
        m_at += padded;
        return out;
    }
    bool done() const { return m_ok && m_at == m_data.size(); }

private:
    template<typename T> T take()
    {
        T v {};
        if (!m_ok || m_at + qsizetype(sizeof v) > m_data.size()) { m_ok = false; return v; }
        memcpy(&v, m_data.constData() + m_at, sizeof v);
        m_at += sizeof v;
        return v;
    }
    QByteArray m_data;
    qsizetype m_at = 0;
    bool m_ok = true;
};

EisServer::EisServer(ScreenCastPortal *portal, const QString &session, uint devices, Mode mode, QObject *parent)
    : QObject(parent), m_portal(portal), m_session(session), m_mode(mode), m_allowed(devices)
{
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) != 0) return;
    m_fd = pair[0];
    m_clientFd = pair[1];
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &EisServer::read);
    m_objects.insert(0, { Handshake });
    send(Message(0, 0).u32(1));                                      // handshake_version
}

EisServer::~EisServer()
{
    if (m_connection && m_fd >= 0) send(Message(m_connection, 0).u32(m_serial).u32(ReasonDisconnected).null());
    if (m_fd >= 0) ::close(m_fd);
    if (m_clientFd >= 0) ::close(m_clientFd);
}

int EisServer::takeClientFd() { return std::exchange(m_clientFd, -1); }

void EisServer::shut()
{
    if (m_fd < 0) return;
    m_notifier->setEnabled(false);
    ::close(m_fd);
    m_fd = -1;
    m_devices.clear();
    QTimer::singleShot(0, this, &EisServer::closed);                 // odbiorca usuwa ten obiekt
}

// Powód dostaje też program, dlatego po angielsku
bool EisServer::fail(uint reason, const char *why)
{
    qInfo("kafel: zdalne sterowanie: połączenie EI zakończone: %s", why);
    if (m_connection) send(Message(m_connection, 0).u32(m_serial).u32(reason).str(why));
    shut();
    return false;
}

void EisServer::send(const Message &m, int fd)
{
    if (m_fd < 0) return;
    const QByteArray data = m.bytes();
    iovec part { const_cast<char *>(data.constData()), size_t(data.size()) };
    msghdr msg {};
    msg.msg_iov = &part;
    msg.msg_iovlen = 1;
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))] = {};
    if (fd >= 0) {
        msg.msg_control = control;
        msg.msg_controllen = sizeof control;
        cmsghdr *c = CMSG_FIRSTHDR(&msg);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(c), &fd, sizeof(int));
    }
    // program, który nie odbiera (pełny bufor), traci połączenie – powłoka na niego nie czeka
    if (::sendmsg(m_fd, &msg, MSG_NOSIGNAL) != data.size()) shut();
}

void EisServer::read()
{
    char buffer[16384];
    const ssize_t n = ::recv(m_fd, buffer, sizeof buffer, 0);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (n <= 0) { shut(); return; }
    m_in.append(buffer, n);
    qsizetype at = 0;
    while (m_fd >= 0 && m_in.size() - at >= qsizetype(kHeader)) {
        quint64 id;
        uint size, opcode;
        memcpy(&id, m_in.constData() + at, 8);
        memcpy(&size, m_in.constData() + at + 8, 4);
        memcpy(&opcode, m_in.constData() + at + 12, 4);
        if (size < kHeader || size > kMaxMessage || size % 4) { fail(ReasonProtocol, "bad message length"); return; }
        if (m_in.size() - at < qsizetype(size)) break;
        Reader in(m_in.mid(at + kHeader, size - kHeader));
        at += size;
        if (!request(id, opcode, in)) return;
    }
    m_in.remove(0, at);
}

bool EisServer::request(quint64 id, uint opcode, Reader &in)
{
    const auto it = m_objects.constFind(id);
    if (it == m_objects.cend()) {                                    // np. urządzenie usunięte, zanim program o tym przeczytał
        if (!m_connection) return fail(ReasonProtocol, "unknown object");
        send(Message(m_connection, 2).u32(m_serial).u64(id));
        return m_fd >= 0;
    }
    const Object object = *it;
    switch (object.type) {
    case Handshake:
        return handshake(opcode, in);
    case Connection:
        if (opcode == 0) {                                           // sync
            const quint64 callback = in.u64();
            in.u32();
            if (!in.done() || callback >= kServerIds || !m_callback) return fail(ReasonProtocol, "bad sync");
            send(Message(callback, 0).u64(0));
            return m_fd >= 0;
        }
        if (opcode == 1) { m_connection = 0; shut(); return false; }
        break;
    case Seat:
        if (opcode == 0) {
            removeDevices();
            send(Message(id, 0).u32(++m_serial));
            m_objects.remove(id);
            m_seat = 0;
            return m_fd >= 0;
        }
        if (opcode == 1 || (opcode == 2 && version(Seat) >= 2)) {
            const quint64 caps = in.u64();
            if (!in.done()) return fail(ReasonProtocol, "bad bind");
            if (opcode == 1) bind(caps);                             // request_device: wszystkie urządzenia już są
            return m_fd >= 0;
        }
        break;
    case Device: {
        DeviceState &d = m_devices[id];
        if (opcode == 0) { removeDevice(id); return m_fd >= 0; }
        if (m_mode == Receiver && opcode < 4) return fail(ReasonMode, "receivers cannot send events");
        if (opcode == 1) {
            in.u32(); in.u32();
            if (!in.done()) return fail(ReasonProtocol, "bad start_emulating");
            d.emulating = d.resumed;
            return true;
        }
        if (opcode == 2) { d.emulating = false; d.pending.clear(); m_portal->remoteRelease(QDBusObjectPath(m_session)); return true; }
        if (opcode == 3) {
            in.u32(); in.u64();
            if (!in.done()) return fail(ReasonProtocol, "bad frame");
            const auto events = std::exchange(d.pending, {});
            const QPointer<EisServer> self(this);                    // zdarzenie może zablokować ekran albo zakończyć sesję
            for (const auto &event : events) { event(); if (!self) return false; }
            return m_fd >= 0;
        }
        if (opcode == 4 && version(Device) >= 3) { resume(id); return m_fd >= 0; }
        break;
    }
    default:
        if (opcode == 0) { send(Message(id, 0).u32(++m_serial)); m_objects.remove(id); return m_fd >= 0; }
        if (m_mode == Receiver) return fail(ReasonMode, "receivers cannot send events");
        return input(id, object, opcode, in);
    }
    return fail(ReasonProtocol, "unknown request");
}

bool EisServer::handshake(uint opcode, Reader &in)
{
    if (!m_greeted && opcode != 0) return fail(ReasonProtocol, "missing handshake_version");
    switch (opcode) {
    case 0:
        if (m_greeted || in.u32() != 1) return fail(ReasonProtocol, "bad handshake version");
        m_greeted = true;
        return true;
    case 1:
        if (m_sender != (m_mode == Sender)) return fail(ReasonMode, m_mode == Sender ? "only sender contexts are supported" : "only receiver contexts are supported");
        if (!version(Connection)) return fail(ReasonProtocol, "missing ei_connection");
        introduce();
        return m_fd >= 0;
    case 2:
        m_sender = in.u32() == 2;
        return in.done() || fail(ReasonProtocol, "bad context type");
    case 3:
        in.str();
        return in.done() || fail(ReasonProtocol, "bad client name");
    case 4: {
        const QByteArray name = in.str();
        const uint v = in.u32();
        if (!in.done() || !v) return fail(ReasonProtocol, "bad interface version");
        for (int t = Connection; t < TypeCount; ++t)
            if (name == kInterfaces[t].name) m_versions[t] = std::min(v, kInterfaces[t].version);
        if (name == "ei_callback") m_callback = 1;
        return true;
    }
    }
    return fail(ReasonProtocol, "unknown handshake request");
}

void EisServer::introduce()
{
    for (int t = Connection; t < TypeCount; ++t)
        if (m_versions[t]) send(Message(0, 1).str(kInterfaces[t].name).u32(m_versions[t]));
    if (m_callback) send(Message(0, 1).str("ei_callback").u32(1));
    m_connection = m_nextId++;
    m_objects.remove(0);
    m_objects.insert(m_connection, { Connection });
    send(Message(0, 2).u32(++m_serial).u64(m_connection).u32(version(Connection)));
    if (!version(Seat) || !version(Device)) return;
    m_seat = m_nextId++;
    m_objects.insert(m_seat, { Seat });
    send(Message(m_connection, 1).u64(m_seat).u32(version(Seat)));
    send(Message(m_seat, 1).str("kafel"));
    for (int t = Pointer; t < TypeCount; ++t) {
        const bool allowed = m_allowed & (t == Keyboard || t == Text ? ScreenCastPortal::Keyboard : ScreenCastPortal::Pointer);
        if (m_mode == Receiver && (t == Absolute || t == Text)) continue;
        if (m_versions[t] && allowed) send(Message(m_seat, 2).u64(1ull << t).str(kInterfaces[t].name));
    }
    send(Message(m_seat, 3));
}

void EisServer::bind(quint64 caps)
{
    quint64 offered = 0;
    if (m_allowed & ScreenCastPortal::Keyboard) offered |= 1ull << Keyboard | 1ull << Text;
    if (m_allowed & ScreenCastPortal::Pointer) offered |= 1ull << Pointer | 1ull << Absolute | 1ull << Scroll | 1ull << Button;
    if (m_mode == Receiver) offered &= ~(1ull << Absolute | 1ull << Text);
    for (int t = 0; t < TypeCount; ++t)
        if (!m_versions[t]) offered &= ~(1ull << t);
    caps &= offered;
    if (caps == m_bound) return;
    removeDevices();
    m_bound = caps;
    const quint64 keys = 1ull << Keyboard | 1ull << Text;
    if (caps & ~keys) addDevice(caps & ~keys, "Kafel pointer");
    if (caps & keys) addDevice(caps & keys, "Kafel keyboard");
}

void EisServer::refresh()
{
    if (m_fd < 0 || !m_seat || !m_bound) return;
    bind(std::exchange(m_bound, ~0ull));
}

void EisServer::addDevice(quint64 caps, const char *name)
{
    const quint64 id = m_nextId++;
    m_objects.insert(id, { Device, id });
    m_devices.insert(id, { caps });
    send(Message(m_seat, 4).u64(id).u32(version(Device)));
    send(Message(id, 1).str(name));
    send(Message(id, 2).u32(1));                                     // urządzenie wirtualne
    if (caps & 1ull << Absolute || (m_mode == Receiver && caps & 1ull << Pointer)) {        // Input Leap bierze stąd rozmiar pulpitu
        // współrzędne pulpitu; obszar rozpoznaje się po mapping_id z obrazu (ScreenCast)
        const auto screens = QGuiApplication::screens();
        bool any = false;
        for (const QScreen *s : screens) {
            const QRect r = s->geometry();
            if (!ActiveScreens::isUsed(s) || r.x() < 0 || r.y() < 0) continue;
            if (version(Device) >= 2) send(Message(id, 12).str(s->name().toUtf8()));
            send(Message(id, 4).u32(uint(r.x())).u32(uint(r.y())).u32(uint(r.width())).u32(uint(r.height())).f32(1));
            any = true;
        }
        if (!any) caps &= ~(1ull << Absolute);
    }
    const RemoteInput &in = RemoteInput::instance();
    for (int t = Pointer; t < TypeCount; ++t) {
        if (!(caps & 1ull << t)) continue;
        const quint64 part = m_nextId++;
        m_objects.insert(part, { Type(t), id });
        send(Message(id, 5).u64(part).str(kInterfaces[t].name).u32(m_versions[t]));
        const QByteArray keymap = t == Keyboard && in.keymap ? in.keymap() : QByteArray();
        if (keymap.isEmpty()) continue;
        const size_t size = size_t(keymap.size()) + 1;               // z zerem na końcu
        const int fd = memfd_create("kafel-ei-keymap", MFD_CLOEXEC | MFD_ALLOW_SEALING);
        if (fd >= 0 && ::write(fd, keymap.constData(), size) == ssize_t(size)) {
            ::fcntl(fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL);
            send(Message(part, 1).u32(1).u32(uint(size)), fd);
        }
        if (fd >= 0) ::close(fd);
    }
    send(Message(id, 6));
    if (version(Device) < 3 || m_mode == Receiver) resume(id);                             // nowsze programy najpierw potwierdzają (ready)
}

void EisServer::resume(quint64 id)
{
    const auto d = m_devices.find(id);
    if (d == m_devices.end() || d->resumed) return;
    d->resumed = true;
    send(Message(id, 7).u32(++m_serial));
}

void EisServer::removeDevice(quint64 id)
{
    m_portal->remoteRelease(QDBusObjectPath(m_session));
    for (auto it = m_objects.begin(); it != m_objects.end();) {
        if (it->device != id || it.key() == id) { ++it; continue; }
        send(Message(it.key(), 0).u32(++m_serial));
        it = m_objects.erase(it);
    }
    send(Message(id, 0).u32(++m_serial));
    m_objects.remove(id);
    m_devices.remove(id);
}

void EisServer::removeDevices()
{
    const auto ids = m_devices.keys();
    for (quint64 id : ids) removeDevice(id);
    m_bound = 0;
}

bool EisServer::input(quint64, const Object &object, uint opcode, Reader &in)
{
    std::function<void()> event;
    ScreenCastPortal *p = m_portal;
    const QDBusObjectPath s(m_session);
    switch (object.type) {
    case Pointer:
        if (opcode == 1) { const float x = in.f32(), y = in.f32(); event = [=] { p->remoteMotion(s, { x, y }); }; }
        break;
    case Absolute:
        if (opcode == 1) { const float x = in.f32(), y = in.f32(); event = [=] { p->remoteMoveTo(s, { x, y }); }; }
        break;
    case Scroll:
        if (opcode == 1) { const float x = in.f32(), y = in.f32(); event = [=] { p->remoteScroll(s, { x, y }, false); }; }
        else if (opcode == 2) { const int x = in.i32(), y = in.i32(); event = [=] { p->remoteWheel(s, x, y); }; }
        else if (opcode == 3) { in.u32(); in.u32(); in.u32(); event = [=] { p->remoteScroll(s, {}, true); }; }
        break;
    case Button:
        if (opcode == 1) { const uint b = in.u32(), on = in.u32(); event = [=] { p->remoteButton(s, int(b), on); }; }
        break;
    case Keyboard:
        if (opcode == 1) { const uint k = in.u32(), on = in.u32(); event = [=] { p->remoteKey(s, k, on); }; }
        break;
    case Text:
        if (opcode == 1) { const uint k = in.u32(), on = in.u32(); event = [=] { p->remoteSymbol(s, k, on); }; }
        else if (opcode == 2) { const QString t = QString::fromUtf8(in.str()); event = [=] { p->remoteText(s, t); }; }
        break;
    default:
        break;
    }
    if (!event) return fail(ReasonProtocol, "unknown request");
    if (!in.done()) return fail(ReasonValue, "bad event value");
    DeviceState &d = m_devices[object.device];
    if (!d.emulating) return true;                                   // przed start_emulating nic nie działa
    if (d.pending.size() >= kMaxPending) return fail(ReasonProtocol, "too many events in one frame");
    d.pending << event;
    return true;
}

// ================= odbiorca =================

quint64 EisServer::part(Type type) const
{
    for (auto it = m_objects.cbegin(); it != m_objects.cend(); ++it)
        if (it->type == type) return it.key();
    return 0;
}

void EisServer::frame(quint64 part)
{
    timespec now {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    send(Message(m_objects.value(part).device, 11).u32(++m_serial).u64(quint64(now.tv_sec) * 1000000 + quint64(now.tv_nsec) / 1000));
}

void EisServer::startCapture(uint sequence)
{
    for (auto it = m_devices.begin(); it != m_devices.end(); ++it) {
        it->emulating = true;
        send(Message(it.key(), 9).u32(++m_serial).u32(sequence));
    }
}

void EisServer::stopCapture()
{
    // trzymane klawisze i przyciski puszczamy sami: ich puszczenia program już nie zobaczy
    const auto keys = m_downKeys;
    const auto buttons = m_downButtons;
    for (uint k : keys) sendKey(k, false);
    for (uint b : buttons) sendButton(b, false);
    for (auto it = m_devices.begin(); it != m_devices.end(); ++it)
        if (std::exchange(it->emulating, false)) send(Message(it.key(), 10).u32(++m_serial));
}

void EisServer::sendMotion(const QPointF &d)
{
    if (const quint64 id = part(Pointer)) { send(Message(id, 1).f32(float(d.x())).f32(float(d.y()))); frame(id); }
}

void EisServer::sendButton(uint code, bool pressed)
{
    if (pressed) m_downButtons.insert(code);
    else if (!m_downButtons.remove(code)) return;
    if (const quint64 id = part(Button)) { send(Message(id, 1).u32(code).u32(pressed)); frame(id); }
}

void EisServer::sendKey(uint code, bool pressed)
{
    if (pressed) m_downKeys.insert(code);
    else if (!m_downKeys.remove(code)) return;
    if (const quint64 id = part(Keyboard)) { send(Message(id, 2).u32(code).u32(pressed)); frame(id); }
}

void EisServer::sendModifiers(uint depressed, uint latched, uint locked, uint group)
{
    if (const quint64 id = part(Keyboard)) send(Message(id, 3).u32(++m_serial).u32(depressed).u32(locked).u32(latched).u32(group));
}

void EisServer::sendScroll(const QPointF &d, bool stop)
{
    const quint64 id = part(Scroll);
    if (!id) return;
    if (stop) send(Message(id, 3).u32(1).u32(1).u32(0));
    else send(Message(id, 1).f32(float(d.x())).f32(float(d.y())));
    frame(id);
}

void EisServer::sendWheel(int x, int y)
{
    if (const quint64 id = part(Scroll)) { send(Message(id, 2).u32(uint(x)).u32(uint(y))); frame(id); }
}
