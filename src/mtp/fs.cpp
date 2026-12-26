#include "fs.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <linux/fuse.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/xattr.h>
#include <unistd.h>

static constexpr uint32_t kMaxWrite = 1 << 20, kReadAhead = 2 << 20;

static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return double(t.tv_sec) + double(t.tv_nsec) / 1e9; }

// Nazwa z urządzenia jako nazwa pliku. Aparaty miewają dwa pliki o tej samej nazwie – drugi dostaje numer.
static std::string safeName(std::string s)
{
    for (char &c : s) if (c == '/' || uint8_t(c) < 0x20) c = '_';
    if (s.empty() || s == "." || s == "..") s = "_" + s;
    if (s.size() > 255) { s.resize(255); while (!s.empty() && (uint8_t(s.back()) & 0xc0) == 0x80) s.pop_back(); if (!s.empty() && uint8_t(s.back()) >= 0xc0) s.pop_back(); }
    return s;
}

MtpFs::Spool::~Spool() { if (fd >= 0) ::close(fd); }

MtpFs::MtpFs(ptp::Session &s, int fuse, std::vector<ptp::Storage> storages, std::string spoolDir)
    : m_dev(s), m_fuse(fuse), m_storages(std::move(storages)), m_spoolDir(std::move(spoolDir)), m_request(kMaxWrite + 65536)
{
    auto root = std::make_unique<Node>();
    root->id = FUSE_ROOT_ID;
    root->lookups = 1;
    root->dir = true;
    root->object.parent = ptp::Root;
    Node *r = root.get();
    m_nodes[FUSE_ROOT_ID] = std::move(root);
    if (m_storages.size() == 1) { r->object.storage = m_storages[0].id; return; }   // jeden magazyn: od razu jego zawartość
    for (const ptp::Storage &st : m_storages) {
        ptp::Object o;
        o.storage = st.id; o.parent = ptp::Root; o.format = ptp::Folder;
        o.name = st.name.empty() ? "Pamięć" : st.name;                              // bez tłumaczenia
        add(r, o);
    }
    r->listed = 1e18;
}
MtpFs::~MtpFs() = default;

int MtpFs::error(const ptp::Reply &r)
{
    switch (r.code) {
    case ptp::Ok: return 0;
    case ptp::StoreFull: return ENOSPC;
    case ptp::TooLarge: return EFBIG;
    case ptp::InvalidHandle: return ENOENT;
    case ptp::WriteProtected: case ptp::ReadOnly: return EROFS;
    case ptp::AccessDenied: return EACCES;
    case ptp::InvalidPropValue: return EINVAL;
    case ptp::DeviceBusy: return EBUSY;
    case ptp::NotSupported: return EOPNOTSUPP;
    case ptp::Lost: case ptp::StoreNotAvailable: return ENODEV;
    default: return EIO;
    }
}

void MtpFs::reply(uint64_t unique, int error, const void *data, size_t size)
{
    fuse_out_header h { uint32_t(sizeof h + (error ? 0 : size)), -error, unique };
    iovec v[2] = { { &h, sizeof h }, { const_cast<void *>(data), size } };
    while (::writev(m_fuse, v, error || !size ? 1 : 2) < 0 && errno == EINTR) {}
}

MtpFs::Node *MtpFs::node(uint64_t id) const { const auto i = m_nodes.find(id); return i == m_nodes.end() ? nullptr : i->second.get(); }

MtpFs::Node *MtpFs::add(Node *parent, const ptp::Object &o)
{
    auto fresh = std::make_unique<Node>();
    Node *n = fresh.get();
    n->id = ++m_lastNode;
    n->parent = parent;
    n->object = o;
    n->dir = o.folder();
    std::string name = safeName(o.name);
    if (parent->children.count(name)) {
        const size_t dot = n->dir ? std::string::npos : name.rfind('.');
        const std::string stem = name.substr(0, dot), ending = dot == std::string::npos || dot == 0 ? "" : name.substr(dot);
        for (int i = 2; parent->children.count(name); ++i) name = (ending.empty() ? name.substr(0, name.rfind(" (")) : stem) + " (" + std::to_string(i) + ")" + ending;
    }
    n->object.name = name;
    parent->children[name] = n;
    parent->order.push_back(n);
    if (o.handle) m_byHandle[o.handle] = n;
    m_nodes[n->id] = std::move(fresh);
    return n;
}

void MtpFs::remove(Node *n)
{
    for (Node *c : std::vector<Node *>(n->order)) remove(c);
    if (n->parent) {
        const auto i = n->parent->children.find(n->object.name);
        if (i != n->parent->children.end() && i->second == n) n->parent->children.erase(i);
        auto &o = n->parent->order;
        o.erase(std::remove(o.begin(), o.end(), n), o.end());
    }
    const auto h = m_byHandle.find(n->object.handle);
    if (h != m_byHandle.end() && h->second == n) m_byHandle.erase(h);
    n->gone = true;
    n->parent = nullptr;
    forget(n->id, 0);
}

// Węzeł znika, gdy nie ma go już na liście, jądro o nim zapomniało i nikt nie trzyma otwartego pliku
void MtpFs::forget(uint64_t id, uint64_t count)
{
    Node *n = node(id);
    if (!n || id == FUSE_ROOT_ID) return;
    n->lookups -= std::min(count, n->lookups);
    if (!n->gone || n->lookups) return;
    for (const auto &[fh, h] : m_handles) if (h->node == n) return;
    for (auto &[fh, h] : m_handles) std::replace(h->entries.begin(), h->entries.end(), n, static_cast<Node *>(nullptr));     // puste miejsce: numery pozycji zostają
    m_nodes.erase(id);
}

int MtpFs::refresh(Node *d, bool force)
{
    if (d->gone) return ENOENT;
    if (!d->object.storage) return 0;                                       // spis magazynów się nie zmienia
    const double t = now();
    if (!force && d->listed >= 0 && t - d->listed < std::max(2.0, 10 * d->cost)) return 0;
    if (m_sending && d->listed >= 0 && !force) return 0;                    // lepsza trochę stara niż żadna
    need();
    std::vector<ptp::Object> now_;
    const ptp::Reply r = m_dev.list(d->object.storage, d->object.handle ? d->object.handle : ptp::Root, &now_);
    if (!r.ok()) return error(r);
    std::unordered_map<uint32_t, const ptp::Object *> have;
    for (const ptp::Object &o : now_) have[o.handle] = &o;
    for (Node *c : std::vector<Node *>(d->order)) {
        if (!c->object.handle) continue;                                    // jeszcze nieprzesłany
        const auto i = have.find(c->object.handle);
        if (i == have.end() || i->second->folder() != c->dir) { remove(c); continue; }
        const ptp::Object &o = *i->second;
        if (const std::string name = safeName(o.name); name != c->object.name && !d->children.count(name)) {     // zmieniona na telefonie
            d->children.erase(c->object.name);
            c->object.name = name;
            d->children[name] = c;
        }
        if (!c->spool) c->object.size = o.size;
        if (o.modified) c->object.modified = o.modified;
        have.erase(i);
    }
    for (const ptp::Object &o : now_) if (have.count(o.handle)) add(d, o);
    d->listed = now();
    d->cost = d->listed - t;
    return 0;
}

MtpFs::Node *MtpFs::child(Node *d, const std::string &name, int *error)
{
    *error = 0;
    if (!d->dir) { *error = ENOTDIR; return nullptr; }
    if ((*error = refresh(d))) return nullptr;
    const auto i = d->children.find(name);
    if (i == d->children.end()) { *error = ENOENT; return nullptr; }
    return i->second;
}

void MtpFs::attributes(const Node *n, fuse_attr *a) const
{
    std::memset(a, 0, sizeof *a);
    a->ino = n->id;
    a->size = n->dir ? 0 : n->spool ? n->spool->size : n->object.size;
    a->blocks = (a->size + 511) / 512;
    a->atime = a->mtime = a->ctime = uint64_t(n->object.modified);
    a->mode = n->dir ? S_IFDIR | 0755 : S_IFREG | 0644;
    a->nlink = 1;
    a->uid = ::getuid();
    a->gid = ::getgid();
    a->blksize = 128 * 1024;
}

void MtpFs::entry(Node *n, fuse_entry_out *e)
{
    std::memset(e, 0, sizeof *e);
    e->nodeid = n->id;
    e->entry_valid = e->attr_valid = 1;
    attributes(n, &e->attr);
    ++n->lookups;
}

int MtpFs::writableHere(const Node *d) const
{
    if (!m_dev.writable()) return EROFS;                                    // aparat, iPhone: tylko odczyt i usuwanie
    if (!d->object.storage) return EPERM;                                   // obok magazynów nic nie powstanie
    for (const ptp::Storage &s : m_storages) if (s.id == d->object.storage && s.readOnly) return EROFS;
    return 0;
}

int MtpFs::spool(Node *n, bool keep)
{
    if (n->spool) {
        if (!keep) { if (::ftruncate(n->spool->fd, 0) != 0) return errno; n->spool->size = 0; n->spool->dirty = true; }
        return 0;
    }
    auto s = std::make_unique<Spool>();
    s->fd = ::open(m_spoolDir.c_str(), O_TMPFILE | O_RDWR | O_CLOEXEC, 0600);
    if (s->fd < 0) {                                                        // system plików bez O_TMPFILE
        std::string t = m_spoolDir + "/mtp-XXXXXX";
        s->fd = ::mkostemp(t.data(), O_CLOEXEC);
        if (s->fd < 0) return errno;
        ::unlink(t.c_str());
    }
    if (keep && n->object.handle) {
        need();
        int bad = 0;
        const ptp::Reply r = m_dev.receive(ptp::GetObject, { n->object.handle }, [&](const uint8_t *p, size_t size) {
            for (size_t w = 0; w < size;) {
                const ssize_t k = ::write(s->fd, p + w, size - w);
                if (k < 0 && errno == EINTR) continue;
                if (k <= 0) { bad = k < 0 ? errno : EIO; return false; }
                w += size_t(k);
            }
            s->size += size;
            return true;
        });
        if (bad || !r.ok()) return bad ? bad : error(r);
    } else {
        s->dirty = true;
    }
    n->spool = std::move(s);
    return 0;
}

int MtpFs::upload(Node *n)
{
    if (!n->spool || !n->spool->dirty || n->gone) return 0;
    need();
    Spool &s = *n->spool;
    const uint32_t old = n->object.handle;
    ptp::Object o = n->object;
    o.format = 0x3000;
    o.size = s.size;
    o.parent = n->parent->object.handle ? n->parent->object.handle : ptp::Root;
    if (!o.modified) o.modified = ::time(nullptr);
    if (old) o.name = ".kafel-" + std::to_string(::getpid()) + "-" + std::to_string(++m_lastHandle) + ".part";
    uint64_t at = 0;
    int bad = 0;
    double told = now();
    uint32_t fresh = 0;
    m_sending = true;
    m_sentNode = n;
    m_sent = 0;
    if (onProgress && s.size > 8 << 20) onProgress({ n->object.name, 0, s.size });
    const ptp::Reply r = m_dev.create(o, [&](uint8_t *p, size_t size) {
        for (size_t got = 0; got < size;) {
            const ssize_t k = bad ? 0 : ::pread(s.fd, p + got, size - got, off_t(at + got));
            if (k < 0 && errno == EINTR) continue;
            if (k <= 0) { if (!bad) bad = k < 0 ? errno : EIO; std::memset(p + got, 0, size - got); break; }     // obiekt zaraz usuniemy
            got += size_t(k);
        }
        at += size;
        m_sent = at;
        if (const double t = now(); onProgress && s.size > 8 << 20 && t - told > 0.4) { told = t; onProgress({ n->object.name, at, s.size }); }
        for (pollfd f { m_fuse, POLLIN, 0 }; !m_done && ::poll(&f, 1, 0) > 0 && (f.revents & POLLIN);) if (!serve()) break;
        return true;
    }, &fresh);
    m_sending = false;
    m_sentNode = nullptr;
    if (onProgress && s.size > 8 << 20) onProgress({});
    s.dirty = false;                                                        // po błędzie nie wysyłamy drugi raz przy RELEASE
    if (!r.ok()) return error(r);
    if (bad) { m_dev.command(ptp::DeleteObject, { fresh, 0 }); return bad; }
    if (old) {
        if (const ptp::Reply d = m_dev.command(ptp::DeleteObject, { old, 0 }); !d.ok()) { m_dev.command(ptp::DeleteObject, { fresh, 0 }); return error(d); }
        m_byHandle.erase(old);
        n->object.handle = fresh;
        m_byHandle[fresh] = n;
        if (const ptp::Reply m = m_dev.rename(fresh, n->object.name); !m.ok()) { n->parent->listed = -1; return error(m); }
    }
    n->object.handle = fresh;
    m_byHandle[fresh] = n;
    n->object.size = s.size;
    m_spaceAt = -1;
    return 0;
}

int MtpFs::settle(Node *n)
{
    if (const int e = upload(n)) return e;
    return n->object.handle ? 0 : EPERM;                                    // magazyn albo katalog główny
}

int MtpFs::drop(Node *n)
{
    if (!n->object.handle) { if (n->object.folder() || !n->spool) return EPERM; remove(n); return 0; }
    need();
    const ptp::Reply r = m_dev.command(ptp::DeleteObject, { n->object.handle, 0 });
    if (!r.ok() && r.code != ptp::InvalidHandle) return error(r);
    m_spaceAt = -1;
    remove(n);
    return 0;
}

int MtpFs::move(Node *n, Node *to, const std::string &name, bool replace)
{
    need();
    if (const int e = writableHere(to)) return e;
    if (const int e = settle(n)) return e;
    Node *from = n->parent;
    if (!from) return ENOENT;
    int e = 0;
    Node *there = child(to, name, &e);
    if (e && e != ENOENT) return e;
    if (there == n) return 0;
    if (from != to && !m_dev.can(ptp::MoveObject)) return EXDEV;
    if (there) {
        if (!replace) return EEXIST;
        if (there->dir != n->dir) return there->dir ? EISDIR : ENOTDIR;
        if (there->dir) { if ((e = refresh(there, true))) return e; if (!there->order.empty()) return ENOTEMPTY; }
        if ((e = drop(there))) return e;
    }
    if (from != to) {
        const ptp::Reply r = m_dev.command(ptp::MoveObject, { n->object.handle, to->object.storage, to->object.handle ? to->object.handle : 0 });
        if (r.code == ptp::NotSupported || r.code == ptp::GeneralError) return EXDEV;       // program skopiuje i usunie
        if (!r.ok()) return error(r);
    }
    const bool renamed = name != n->object.name;
    int bad = 0;
    if (renamed)
        if (const ptp::Reply r = m_dev.rename(n->object.handle, name); !r.ok()) bad = r.code == ptp::GeneralError ? EINVAL : error(r);
    from->children.erase(n->object.name);
    from->order.erase(std::remove(from->order.begin(), from->order.end(), n), from->order.end());
    if (!bad) n->object.name = name;
    if (to->children.count(n->object.name)) to->listed = -1; else to->children[n->object.name] = n;
    to->order.push_back(n);
    n->parent = to;
    n->object.storage = to->object.storage;
    if (n->dir) n->listed = -1;
    return bad;
}

int MtpFs::read(Handle &h, uint64_t offset, uint32_t size, const uint8_t **data, size_t *got)
{
    Node *n = h.node;
    *got = 0;
    if (n->spool) {
        h.data.resize(size);
        h.at = ~0ull;                                                       // bufor nie jest już wycinkiem z urządzenia
        const ssize_t k = ::pread(n->spool->fd, h.data.data(), size, off_t(offset));
        if (k < 0) return errno;
        *data = h.data.data(); *got = size_t(k);
        return 0;
    }
    if (offset >= n->object.size) return 0;
    const bool cached = h.at != ~0ull && offset >= h.at && offset < h.at + h.data.size()
                        && (offset + size <= h.at + h.data.size() || h.at + h.data.size() >= n->object.size);
    if (!cached) {
        need();
        if (n->gone) return EIO;
        h.chunk = offset == h.next && offset ? std::min(kReadAhead, std::max(h.chunk, size) * 2) : std::max(size, 128u * 1024);
        const uint64_t want = std::min<uint64_t>(std::max(h.chunk, size), n->object.size - offset);
        if (!m_dev.readable(offset + want)) { if (const int e = spool(n, true)) return e; return read(h, offset, size, data, got); }
        const ptp::Reply r = m_dev.read(n->object.handle, offset, uint32_t(want), &h.data);
        if (!r.ok()) { h.data.clear(); h.at = ~0ull; return error(r); }
        if (h.data.size() > want) h.data.resize(want);
        h.at = offset;
    }
    const size_t skip = size_t(offset - h.at);
    *data = h.data.data() + skip;
    *got = std::min<size_t>(size, h.data.size() - skip);
    h.next = offset + *got;
    return 0;
}

void MtpFs::event(const Bytes &e)
{
    if (e.size() < 12) return;
    ptp::Reader r(e, 6);
    const uint16_t code = r.u16();
    r.u32();
    const uint32_t handle = r.left() >= 4 ? r.u32() : 0;
    const auto known = m_byHandle.find(handle);
    if (code == ptp::ObjectAdded && known == m_byHandle.end()) {
        ptp::Object o;
        if (!m_dev.info(handle, &o).ok()) return;
        const auto p = m_byHandle.find(o.parent);
        if (p != m_byHandle.end()) p->second->listed = -1;
        else for (auto &[id, n] : m_nodes) if (n->dir && !n->object.handle && n->object.storage == o.storage) n->listed = -1;
    } else if (code == ptp::ObjectRemoved && known != m_byHandle.end()) {
        remove(known->second);
    } else if (code == ptp::ObjectInfoChanged && known != m_byHandle.end() && !known->second->spool) {
        ptp::Object o;
        if (m_dev.info(handle, &o).ok() && !known->second->dir) { known->second->object.size = o.size; if (o.modified) known->second->object.modified = o.modified; }
    }
}

bool MtpFs::serve()
{
    if (!m_sending && !m_waiting.empty()) {
        const Bytes r = std::move(m_waiting.front());
        m_waiting.pop_front();
        handle(r);
        return !m_done;
    }
    const ssize_t n = ::read(m_fuse, m_request.data(), m_request.size());
    if (n < 0) {
        if (errno == ENODEV) m_done = true;                                 // odmontowany
        return !m_done;
    }
    if (size_t(n) < sizeof(fuse_in_header)) return !m_done;
    const Bytes r(m_request.begin(), m_request.begin() + n);
    if (m_sending) {
        switch (reinterpret_cast<const fuse_in_header *>(r.data())->opcode) {
        case FUSE_LOOKUP: case FUSE_GETATTR: case FUSE_OPENDIR: case FUSE_READDIR: case FUSE_READDIRPLUS: case FUSE_RELEASEDIR: case FUSE_STATFS: case FUSE_GETXATTR: case FUSE_INTERRUPT:
            try { handle(r); } catch (const Later &) { m_waiting.push_back(r); }
            break;
        default: m_waiting.push_back(r);
        }
        return !m_done;
    }
    handle(r);
    while (!m_waiting.empty() && !m_done) { const Bytes w = std::move(m_waiting.front()); m_waiting.pop_front(); handle(w); }
    return !m_done;
}

void MtpFs::handle(const Bytes &request)
{
    const auto &in = *reinterpret_cast<const fuse_in_header *>(request.data());
    const uint8_t *body = request.data() + sizeof in;
    const size_t size = request.size() - sizeof in;
    const uint64_t u = in.unique;
    const auto text = [&](size_t at) { return at < size ? std::string(reinterpret_cast<const char *>(body) + at, ::strnlen(reinterpret_cast<const char *>(body) + at, size - at)) : std::string(); };
    // argumenty stałej długości: za krótkie żądanie jest odrzucane
#define ARG(type, name) if (size < sizeof(type)) { reply(u, EINVAL); return; } const auto &name = *reinterpret_cast<const type *>(body)

    if (in.opcode == FUSE_INTERRUPT) return;
    if (in.opcode == FUSE_FORGET) { if (size >= 8) forget(in.nodeid, reinterpret_cast<const fuse_forget_in *>(body)->nlookup); return; }
    if (in.opcode == FUSE_BATCH_FORGET) {
        if (size < sizeof(fuse_batch_forget_in)) return;
        const uint32_t n = reinterpret_cast<const fuse_batch_forget_in *>(body)->count;
        const auto *f = reinterpret_cast<const fuse_forget_one *>(body + sizeof(fuse_batch_forget_in));
        for (uint32_t i = 0; i < n && sizeof(fuse_batch_forget_in) + (i + 1) * sizeof *f <= size; ++i) forget(f[i].nodeid, f[i].nlookup);
        return;
    }
    if (in.opcode == FUSE_DESTROY) { reply(u, 0); m_done = true; return; }
    if (in.opcode == FUSE_INIT) {
        ARG(fuse_init_in, a);
        fuse_init_out o {};
        o.major = FUSE_KERNEL_VERSION;
        o.minor = 31;
        if (a.major != FUSE_KERNEL_VERSION || a.minor < 28) { reply(u, EPROTO); m_done = true; return; }
        o.max_readahead = a.max_readahead;
        o.flags = a.flags & (FUSE_BIG_WRITES | FUSE_MAX_PAGES | FUSE_ATOMIC_O_TRUNC | FUSE_DO_READDIRPLUS | FUSE_READDIRPLUS_AUTO);
        o.max_write = o.flags & FUSE_MAX_PAGES ? kMaxWrite : 128 * 1024;
        o.max_pages = uint16_t(kMaxWrite / uint32_t(::getpagesize()));
        o.max_background = 16;
        o.congestion_threshold = 12;
        o.time_gran = 1000000000;
        reply(u, 0, &o, sizeof o);
        return;
    }

    Node *n = node(in.nodeid);
    if (!n) { reply(u, ESTALE); return; }
    const auto handleOf = [&](uint64_t fh) { const auto i = m_handles.find(fh); return i == m_handles.end() ? nullptr : i->second.get(); };
    const auto attr = [&](const Node *of) { fuse_attr_out o {}; o.attr_valid = 1; attributes(of, &o.attr); reply(u, 0, &o, sizeof o); };
    int e = 0;

    switch (in.opcode) {
    case FUSE_LOOKUP: {
        Node *c = child(n, text(0), &e);
        if (!c) { reply(u, e); return; }
        fuse_entry_out o;
        entry(c, &o);
        reply(u, 0, &o, sizeof o);
        return;
    }
    case FUSE_GETATTR: attr(n); return;
    case FUSE_SETATTR: {
        ARG(fuse_setattr_in, a);
        if (a.valid & FATTR_SIZE) {
            if (n->dir) { reply(u, EISDIR); return; }
            if ((e = writableHere(n))) { reply(u, e); return; }
            const bool open = n->spool && n->spool->users > 0;
            if ((e = spool(n, a.size > 0))) { reply(u, e); return; }
            if (::ftruncate(n->spool->fd, off_t(a.size)) != 0) { reply(u, errno); return; }
            n->spool->size = a.size;
            n->spool->dirty = true;
            if (!open) { e = upload(n); n->spool.reset(); if (e) { reply(u, e); return; } }    // truncate() bez otwierania
        }
        // data trafia do urządzenia razem z treścią; praw dostępu MTP nie zna
        if ((a.valid & FATTR_MTIME) && n->spool) n->object.modified = a.valid & FATTR_MTIME_NOW ? int64_t(::time(nullptr)) : int64_t(a.mtime);
        attr(n);
        return;
    }
    case FUSE_MKDIR: {
        const std::string name = text(sizeof(fuse_mkdir_in));
        if ((e = writableHere(n))) { reply(u, e); return; }
        if (name.compare(0, 6, ".Trash") == 0) { reply(u, EPERM); return; }                    // kosz na telefonie nie zwalnia miejsca, a nikt go tam nie zobaczy
        if (child(n, name, &e)) { reply(u, EEXIST); return; }
        if (e != ENOENT) { reply(u, e); return; }
        need();
        ptp::Object o;
        o.storage = n->object.storage; o.parent = n->object.handle ? n->object.handle : ptp::Root;
        o.format = ptp::Folder; o.name = name; o.modified = ::time(nullptr);
        const ptp::Reply r = m_dev.create(o, [](uint8_t *, size_t) { return true; }, &o.handle);
        if (!r.ok()) { reply(u, r.code == ptp::GeneralError ? EINVAL : error(r)); return; }
        Node *c = add(n, o);
        fuse_entry_out out;
        entry(c, &out);
        reply(u, 0, &out, sizeof out);
        return;
    }
    case FUSE_UNLINK: case FUSE_RMDIR: {
        Node *c = child(n, text(0), &e);
        if (!c) { reply(u, e); return; }
        if (in.opcode == FUSE_UNLINK && c->dir) { reply(u, EISDIR); return; }
        if (in.opcode == FUSE_RMDIR) {                                      // DeleteObject usuwa katalog z zawartością – najpierw świeża lista
            if (!c->dir) { reply(u, ENOTDIR); return; }
            if (!c->object.handle) { reply(u, EPERM); return; }
            if ((e = refresh(c, true))) { reply(u, e); return; }
            if (!c->order.empty()) { reply(u, ENOTEMPTY); return; }
        }
        reply(u, drop(c));
        return;
    }
    case FUSE_RENAME: case FUSE_RENAME2: {
        const bool two = in.opcode == FUSE_RENAME2;
        const size_t head = two ? sizeof(fuse_rename2_in) : sizeof(fuse_rename_in);
        if (size < head) { reply(u, EINVAL); return; }
        Node *to = node(reinterpret_cast<const fuse_rename_in *>(body)->newdir);
        const uint32_t flags = two ? reinterpret_cast<const fuse_rename2_in *>(body)->flags : 0;
        const std::string was = text(head), name = text(head + was.size() + 1);
        if (flags & ~1u) { reply(u, EINVAL); return; }                      // tylko RENAME_NOREPLACE
        Node *c = child(n, was, &e);
        if (!c || !to) { reply(u, e ? e : ESTALE); return; }
        reply(u, move(c, to, name, !(flags & 1)));
        return;
    }
    case FUSE_CREATE: {
        ARG(fuse_create_in, a);
        const std::string name = text(sizeof a);
        if ((e = writableHere(n))) { reply(u, e); return; }
        Node *c = child(n, name, &e);
        if (!c && e != ENOENT) { reply(u, e); return; }
        if (c && (a.flags & O_EXCL)) { reply(u, EEXIST); return; }
        if (c && c->dir) { reply(u, EISDIR); return; }
        if (!c) {
            ptp::Object o;
            o.storage = n->object.storage; o.name = name; o.modified = ::time(nullptr);
            c = add(n, o);
            if ((e = spool(c, false))) { remove(c); reply(u, e); return; }
        } else if ((e = spool(c, !(a.flags & O_TRUNC)))) { reply(u, e); return; }
        ++c->spool->users;
        auto h = std::make_unique<Handle>();
        h->node = c; h->write = true;
        m_handles[++m_lastHandle] = std::move(h);
        struct { fuse_entry_out e; fuse_open_out o; } out {};
        entry(c, &out.e);
        out.o.fh = m_lastHandle;
        reply(u, 0, &out, sizeof out);
        return;
    }
    case FUSE_OPEN: {
        ARG(fuse_open_in, a);
        if (n->dir) { reply(u, EISDIR); return; }
        const bool write = (a.flags & O_ACCMODE) != O_RDONLY;
        if (write) {
            if ((e = writableHere(n)) || (e = spool(n, !(a.flags & O_TRUNC)))) { reply(u, e); return; }
            ++n->spool->users;
        }
        auto h = std::make_unique<Handle>();
        h->node = n; h->write = write; h->at = ~0ull;
        m_handles[++m_lastHandle] = std::move(h);
        fuse_open_out o {};
        o.fh = m_lastHandle;
        reply(u, 0, &o, sizeof o);
        return;
    }
    case FUSE_READ: {
        ARG(fuse_read_in, a);
        Handle *h = handleOf(a.fh);
        const uint8_t *data = nullptr;
        size_t got = 0;
        if (!h) { reply(u, EBADF); return; }
        e = read(*h, a.offset, a.size, &data, &got);
        reply(u, e, data, got);
        return;
    }
    case FUSE_WRITE: {
        ARG(fuse_write_in, a);
        Handle *h = handleOf(a.fh);
        if (!h || !h->write || !h->node->spool || size < sizeof a + a.size) { reply(u, EBADF); return; }
        Spool &s = *h->node->spool;
        const ssize_t k = ::pwrite(s.fd, body + sizeof a, a.size, off_t(a.offset));
        if (k < 0) { reply(u, errno); return; }
        s.dirty = true;
        s.size = std::max(s.size, a.offset + uint64_t(k));
        h->node->object.modified = ::time(nullptr);
        fuse_write_out o {};
        o.size = uint32_t(k);
        reply(u, 0, &o, sizeof o);
        return;
    }
    case FUSE_FLUSH: case FUSE_FSYNC: {
        // pusty plik zaraz po utworzeniu („>plik” w powłoce zamyka go, zanim zacznie pisać) poczeka do RELEASE
        if (n->spool && n->spool->dirty && (n->spool->size || in.opcode == FUSE_FSYNC)) e = upload(n);
        reply(u, e);
        return;
    }
    case FUSE_RELEASE: {
        ARG(fuse_release_in, a);
        Handle *h = handleOf(a.fh);
        if (!h) { reply(u, 0); return; }
        const bool write = h->write;
        m_handles.erase(a.fh);
        if (write && n->spool && --n->spool->users == 0) {
            if ((e = upload(n))) std::fprintf(stderr, "kafel-mtp: %s: %s\n", n->object.name.c_str(), std::strerror(e));
            n->spool.reset();
            if (!n->object.handle && !n->gone) remove(n);                   // nie przesłany: nie udawaj, że jest (błąd dostał już close())
        } else if (n->spool && !n->spool->dirty && n->spool->users == 0) {
            n->spool.reset();                                               // pobrany w całości tylko do odczytu
        }
        reply(u, 0);
        forget(in.nodeid, 0);
        return;
    }
    case FUSE_OPENDIR: {
        if (!n->dir) { reply(u, ENOTDIR); return; }
        if ((e = refresh(n))) { reply(u, e); return; }
        auto h = std::make_unique<Handle>();
        h->node = n;
        h->entries = n->order;
        m_handles[++m_lastHandle] = std::move(h);
        fuse_open_out o {};
        o.fh = m_lastHandle;
        reply(u, 0, &o, sizeof o);
        return;
    }
    case FUSE_READDIR: case FUSE_READDIRPLUS: {
        ARG(fuse_read_in, a);
        Handle *h = handleOf(a.fh);
        if (!h) { reply(u, EBADF); return; }
        const bool plus = in.opcode == FUSE_READDIRPLUS;
        Bytes out;
        for (size_t i = size_t(a.offset); i < h->entries.size() + 2; ++i) {
            Node *c = i < 2 ? n : h->entries[i - 2];
            if (!c) continue;
            const std::string name = i == 0 ? "." : i == 1 ? ".." : c->object.name;
            const size_t head = plus ? FUSE_NAME_OFFSET_DIRENTPLUS : FUSE_NAME_OFFSET, whole = FUSE_DIRENT_ALIGN(head + name.size());
            if (out.size() + whole > a.size) break;
            const size_t at = out.size();
            out.resize(at + whole);
            fuse_dirent d {};
            d.ino = c->id; d.off = i + 1; d.namelen = uint32_t(name.size()); d.type = c->dir ? DT_DIR : DT_REG;
            if (plus) {
                fuse_entry_out x {};
                if (i >= 2 && !c->gone) entry(c, &x);                       // „.” i „..” nie liczą się jako LOOKUP
                std::memcpy(out.data() + at, &x, sizeof x);
                std::memcpy(out.data() + at + sizeof x, &d, FUSE_NAME_OFFSET);
            } else {
                std::memcpy(out.data() + at, &d, FUSE_NAME_OFFSET);
            }
            std::memcpy(out.data() + at + head, name.data(), name.size());
        }
        reply(u, 0, out.data(), out.size());
        return;
    }
    case FUSE_RELEASEDIR: {
        ARG(fuse_release_in, a);
        m_handles.erase(a.fh);
        reply(u, 0);
        if (!m_sending) forget(in.nodeid, 0);
        return;
    }
    case FUSE_GETXATTR: {
        ARG(fuse_getxattr_in, a);
        const std::string name = text(sizeof a);
        const bool thumb = name == "user.kafel.thumbnail";
        if (!thumb && name != "user.kafel.sent") { reply(u, name.compare(0, 7, "system.") == 0 ? EOPNOTSUPP : ENODATA); return; }
        Bytes d;
        if (thumb) {
            if (n->dir || n->spool || !n->object.handle || !m_dev.can(ptp::GetThumb)) { reply(u, ENODATA); return; }
            if (!a.size) { fuse_getxattr_out o {}; o.size = XATTR_SIZE_MAX; reply(u, 0, &o, sizeof o); return; }     // bez pobierania; prawdziwa będzie mniejsza
            need();
            const ptp::Reply r = m_dev.command(ptp::GetThumb, { n->object.handle }, &d);
            if (!r.ok() || d.empty()) { reply(u, m_dev.lost() ? ENODEV : r.code == ptp::DeviceBusy ? EBUSY : ENODATA); return; }
        } else {
            if (!n->spool) { reply(u, ENODATA); return; }
            const std::string sent = std::to_string(n == m_sentNode ? m_sent : n->spool->dirty ? 0 : n->spool->size);
            d.assign(sent.begin(), sent.end());
            if (!a.size) { fuse_getxattr_out o {}; o.size = uint32_t(d.size()); reply(u, 0, &o, sizeof o); return; }
        }
        if (d.size() > a.size) { reply(u, ERANGE); return; }
        reply(u, 0, d.data(), d.size());
        return;
    }
    case FUSE_STATFS: {
        if (!m_sending && (m_spaceAt < 0 || now() - m_spaceAt > 5)) {
            for (ptp::Storage &s : m_storages) { ptp::Storage f; if (m_dev.storage(s.id, &f).ok()) { s.total = f.total; s.free = f.free; } }
            m_spaceAt = now();
        }
        fuse_statfs_out o {};
        for (const ptp::Storage &s : m_storages)
            if (!n->object.storage || s.id == n->object.storage) { o.st.blocks += s.total / 4096; o.st.bfree += s.free / 4096; }
        o.st.bavail = o.st.bfree;
        o.st.bsize = o.st.frsize = 4096;
        o.st.namelen = 255;
        reply(u, 0, &o, sizeof o);
        return;
    }
    default: reply(u, ENOSYS);
    }
#undef ARG
}
