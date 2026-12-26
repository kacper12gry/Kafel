#pragma once

#include "usb.h"

#include <functional>
#include <initializer_list>
#include <map>
#include <set>

// Protokół PTP (ISO 15740) z rozszerzeniami MTP i Androida: polecenie, ewentualne dane, odpowiedź.
namespace ptp {

enum Op : uint16_t {
    GetDeviceInfo = 0x1001, OpenSession = 0x1002, CloseSession = 0x1003, GetStorageIDs = 0x1004, GetStorageInfo = 0x1005,
    GetObjectHandles = 0x1007, GetObjectInfo = 0x1008, GetObject = 0x1009, GetThumb = 0x100a, DeleteObject = 0x100b, SendObjectInfo = 0x100c,
    SendObject = 0x100d, GetDevicePropValue = 0x1015, MoveObject = 0x1019, GetPartialObject = 0x101b,
    GetObjectPropValue = 0x9803, SetObjectPropValue = 0x9804, GetObjectPropList = 0x9805, GetPartialObject64 = 0x95c1,
};
enum Code : uint16_t {
    Lost = 0,                   // brak łączności: urządzenie odłączone albo milczy
    Ok = 0x2001, GeneralError = 0x2002, NotSupported = 0x2005, InvalidHandle = 0x2009, StoreFull = 0x200c, WriteProtected = 0x200d,
    ReadOnly = 0x200e, AccessDenied = 0x200f, PartialDeletion = 0x2012, StoreNotAvailable = 0x2013, DeviceBusy = 0x2019, SessionOpen = 0x201e,
    InvalidPropValue = 0xa803, TooLarge = 0xa809,
};
enum Event : uint16_t { ObjectAdded = 0x4002, ObjectRemoved = 0x4003, StoreAdded = 0x4004, StoreRemoved = 0x4005, ObjectInfoChanged = 0x4007 };
enum Prop : uint16_t { PropFormat = 0xdc02, PropSize = 0xdc04, PropName = 0xdc07, PropModified = 0xdc09, DeviceName = 0xd402 };
constexpr uint16_t Folder = 0x3001;
constexpr uint32_t Root = 0xffffffff;

struct Reply { uint16_t code = Lost; uint32_t p[5] = {}; bool ok() const { return code == Ok; } };
struct Object {
    uint32_t handle = 0, storage = 0, parent = 0;
    uint16_t format = 0x3000;
    uint64_t size = 0;
    int64_t modified = 0;
    std::string name;
    bool folder() const { return format == Folder; }
};
struct Storage { uint32_t id = 0; std::string name; uint64_t total = 0, free = 0; bool readOnly = false; };

class Session
{
public:
    using Sink = std::function<bool(const uint8_t *, size_t)>;             // false: reszta danych jest pomijana
    using Source = std::function<bool(uint8_t *, size_t)>;                 // ma wypełnić cały bufor

    explicit Session(Transport &t) : m_link(t) {}
    bool open();                                                            // GetDeviceInfo + OpenSession, z ratowaniem łącza
    void close();
    bool lost() const { return m_lost; }
    bool can(uint16_t op) const { return m_ops.count(op) > 0; }
    bool writable() const { return can(SendObjectInfo) && can(SendObject) && can(SetObjectPropValue); }

    std::string manufacturer, model, name;                                  // name: nazwa nadana przez właściciela

    Reply command(uint16_t op, std::initializer_list<uint32_t> params, Bytes *data = nullptr);
    Reply receive(uint16_t op, std::initializer_list<uint32_t> params, const Sink &sink);
    Reply send(uint16_t op, std::initializer_list<uint32_t> params, uint64_t size, const Source &source);

    Reply storages(std::vector<Storage> *out);
    Reply storage(uint32_t id, Storage *out);
    Reply list(uint32_t storage, uint32_t parent, std::vector<Object> *out);        // parent = Root: katalog główny
    Reply info(uint32_t handle, Object *out);
    Reply read(uint32_t handle, uint64_t offset, uint32_t size, Bytes *out);        // wymaga readable(offset)
    bool readable(uint64_t end) const { return can(GetPartialObject64) || (can(GetPartialObject) && end <= 0xffffffffull); }
    // nowy plik albo katalog; po nieudanym SendObject niedokończony obiekt jest usuwany
    Reply create(const Object &what, const Source &source, uint32_t *handle);
    Reply rename(uint32_t handle, const std::string &name);

private:
    Reply transact(uint16_t op, std::initializer_list<uint32_t> params, const Sink *sink, uint64_t size, const Source *source);
    bool fill(size_t need, int timeoutMs);
    std::map<uint32_t, std::string> props(uint32_t parent, uint16_t prop, std::map<uint32_t, uint64_t> *numbers);
    Transport &m_link;
    std::set<uint16_t> m_ops;
    Bytes m_buffer, m_pending;                                              // odebrane, jeszcze nieużyte
    uint32_t m_id = 0;
    bool m_lost = false, m_listed = true;                                   // m_listed: GetObjectPropList działa jak trzeba
};

int64_t parseDate(const std::string &text);
std::string formatDate(int64_t t);
void putString(Bytes &b, const std::string &utf8);

// Odczyt pól; po wyjściu poza dane good() jest fałszem, a wartości zerowe
class Reader
{
public:
    explicit Reader(const Bytes &b, size_t at = 0) : m_b(b), m_at(at) {}
    uint64_t number(int bytes);
    uint16_t u16() { return uint16_t(number(2)); }
    uint32_t u32() { return uint32_t(number(4)); }
    std::string string();
    std::vector<uint32_t> array(int bytes);
    void skip(size_t n) { if (n > m_b.size() - m_at) m_good = false; else m_at += n; }
    bool good() const { return m_good; }
    size_t left() const { return m_b.size() - m_at; }
private:
    const Bytes &m_b;
    size_t m_at;
    bool m_good = true;
};

}
