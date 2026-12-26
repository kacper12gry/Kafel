// kafel-mtp: udawany telefon (jak Android) za prawdziwym protokołem PTP i prawdziwym montowaniem FUSE w katalogu tymczasowym
#include "fs.h"
#include "mount.h"

#include <QtTest>
#include <atomic>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/xattr.h>
#include <thread>
#include <unistd.h>

using namespace ptp;

class Phone : public Transport
{
public:
    struct Item { uint32_t parent; std::string name; bool dir; QByteArray data; int64_t modified; };
    std::map<uint32_t, Item> items;
    std::map<uint32_t, QByteArray> thumbs;
    std::atomic<int> fetched { 0 };                                          // GetObject i GetPartialObject
    std::set<uint16_t> ops { 0x1001, 0x1002, 0x1003, 0x1004, 0x1005, 0x1007, 0x1008, 0x1009, 0x100a, 0x100b, 0x100c, 0x100d, 0x1019, 0x101b, 0x9803, 0x9804, 0x9805, 0x95c1 };
    std::atomic<bool> unplugged { false }, full { false };
    std::atomic<int> listings { 0 }, deletes { 0 }, slow { 0 };
    bool splitHeader = false, garbage = false, staleSession = false;
    uint32_t last = 0;
    uint32_t put(uint32_t parent, const std::string &name, const QByteArray &d, bool dir = false) { items[++last] = { parent, name, dir, d, 1700000000 }; return last; }

    size_t packet() const override { return 512; }
    int send(const uint8_t *d, size_t n, int) override
    {
        if (unplugged) return -ENODEV;
        if (slow && n > 4096) ::usleep(useconds_t(slow));
        if (m_expect) {                                                     // faza danych od komputera
            m_in.append(reinterpret_cast<const char *>(d), qsizetype(n));
            if (uint64_t(m_in.size()) < m_expect && !(m_expect == ~0ull && m_in.size() >= 4)) return int(n);
            if (m_expect == ~0ull) { m_expect = get(m_in, 0, 4); if (uint64_t(m_in.size()) < m_expect) return int(n); }
            m_zero = m_expect % 512 == 0;                                   // teraz musi przyjść pusty pakiet
            if (!m_zero || n == 0) { m_expect = 0; m_zero = false; run(m_in.mid(12)); }
            return int(n);
        }
        QByteArray c(reinterpret_cast<const char *>(d), qsizetype(n));
        m_op = uint16_t(get(c, 6, 2)); m_id = uint32_t(get(c, 8, 4));
        for (int i = 0; i < 5; ++i) m_p[i] = 12 + 4 * i + 4 <= c.size() ? uint32_t(get(c, 12 + 4 * i, 4)) : 0;
        if (m_op == SendObjectInfo || m_op == SendObject || m_op == SetObjectPropValue) { m_in.clear(); m_expect = ~0ull; return int(n); }
        run({});
        return int(n);
    }
    int receive(uint8_t *d, size_t n, int) override
    {
        if (unplugged) return -ENODEV;
        if (m_out.empty()) return -ETIMEDOUT;
        QByteArray &b = m_out.front();
        const size_t k = std::min(n, size_t(b.size()));
        std::memcpy(d, b.constData(), k);
        b.remove(0, qsizetype(k));
        if (b.isEmpty()) m_out.pop_front();
        return int(k);
    }
    bool recover(int a) override { m_out.clear(); m_expect = 0; return a == 0; }

private:
    static uint64_t get(const QByteArray &b, qsizetype at, int n) { uint64_t v = 0; for (int i = 0; i < n; ++i) v |= uint64_t(uint8_t(b[at + i])) << (8 * i); return v; }
    static void add(QByteArray &b, uint64_t v, int n) { for (int i = 0; i < n; ++i) b += char(v >> (8 * i)); }
    static void add(QByteArray &b, const std::string &s) { Bytes t; putString(t, s); b.append(reinterpret_cast<const char *>(t.data()), qsizetype(t.size())); }
    void data(const QByteArray &payload)
    {
        QByteArray h;
        add(h, uint64_t(payload.size()) + 12, 4); add(h, 2, 2); add(h, m_op, 2); add(h, m_id, 4);
        if (splitHeader) { m_out.push_back(h); m_out.push_back(payload); if (payload.isEmpty()) m_out.pop_back(); return; }
        m_out.push_back(h + payload);
        if ((payload.size() + 12) % 512 == 0) m_out.push_back({});
    }
    void answer(uint16_t code, std::vector<uint32_t> p = {})
    {
        QByteArray h;
        add(h, 12 + 4 * p.size(), 4); add(h, 3, 2); add(h, code, 2); add(h, m_id, 4);
        for (uint32_t v : p) add(h, v, 4);
        m_out.push_back(h);
    }
    void erase(uint32_t h) { for (auto it = items.begin(); it != items.end();) { if (it->second.parent == h) { const uint32_t c = it->first; erase(c); it = items.begin(); } else ++it; } items.erase(h); }
    void run(const QByteArray &in)
    {
        QByteArray o;
        const auto strings = [&](const std::vector<int> &v) { add(o, v.size(), 4); for (int x : v) add(o, uint64_t(x), 2); };
        const auto known = [&](uint32_t h) { return items.count(h) > 0; };
        const Bytes b(in.begin(), in.end());
        switch (m_op) {
        case GetDeviceInfo:
            add(o, 100, 2); add(o, 6, 4); add(o, 100, 2); add(o, "android.com: 1.0;"); add(o, 0, 2);
            strings({ ops.begin(), ops.end() }); strings({}); strings({}); strings({}); strings({});
            add(o, "Kafelek"); add(o, "Zażółć 5G"); add(o, "1"); add(o, "sn");
            data(o); answer(Ok); return;
        case OpenSession: if (staleSession) { answer(SessionOpen); return; } answer(Ok); return;
        case CloseSession: staleSession = false; answer(Ok); return;
        case GetStorageIDs: add(o, 1, 4); add(o, 0x10001, 4); data(o); answer(Ok); return;
        case GetStorageInfo: add(o, 3, 2); add(o, 2, 2); add(o, 0, 2); add(o, 64000000000ull, 8); add(o, 8192000000ull, 8); add(o, 0, 4); add(o, "Pamięć wewnętrzna"); add(o, ""); data(o); answer(Ok); return;
        case GetObjectHandles: {
            ++listings;
            const uint32_t parent = m_p[2] == Root ? 0 : m_p[2];
            uint32_t n = 0; QByteArray l;
            for (const auto &[h, i] : items) if (i.parent == parent) { add(l, h, 4); ++n; }
            add(o, n, 4); data(o + l); answer(Ok); return;
        }
        case GetObjectInfo: {
            if (!known(m_p[0])) { answer(InvalidHandle); return; }
            const Item &i = items[m_p[0]];
            add(o, 0x10001, 4); add(o, i.dir ? Folder : 0x3000, 2); add(o, 0, 2); add(o, uint64_t(i.data.size()), 4); o += QByteArray(26, 0);
            add(o, i.parent, 4); add(o, i.dir, 2); add(o, 0, 8); add(o, i.name); add(o, ""); add(o, formatDate(i.modified)); add(o, "");
            data(o); answer(Ok); return;
        }
        case GetObjectPropList: {
            if (garbage) { add(o, 1, 4); add(o, 99999, 4); add(o, m_p[2], 2); add(o, 0xffff, 2); add(o, "bzdura"); data(o); answer(Ok); return; }
            uint32_t n = 0; QByteArray l;
            for (const auto &[h, i] : items) if (i.parent == m_p[0]) {
                ++n; add(l, h, 4); add(l, m_p[2], 2);
                if (m_p[2] == PropName) { add(l, 0xffff, 2); add(l, i.name); } else if (m_p[2] == PropModified) { add(l, 0xffff, 2); add(l, formatDate(i.modified)); }
                else if (m_p[2] == PropSize) { add(l, 8, 2); add(l, uint64_t(i.data.size()), 8); } else { add(l, 4, 2); add(l, i.dir ? Folder : 0x3000, 2); }
            }
            add(o, n, 4); data(o + l); answer(Ok); return;
        }
        case GetThumb: if (!thumbs.count(m_p[0])) { answer(0x2010); return; } data(thumbs[m_p[0]]); answer(Ok); return;
        case GetObject: ++fetched; if (!known(m_p[0])) { answer(InvalidHandle); return; } data(items[m_p[0]].data); answer(Ok); return;
        case GetPartialObject64: ++fetched; if (!known(m_p[0])) { answer(InvalidHandle); return; } data(items[m_p[0]].data.mid(qsizetype(m_p[1] | uint64_t(m_p[2]) << 32), m_p[3])); answer(Ok); return;
        case DeleteObject: ++deletes; if (!known(m_p[0])) { answer(InvalidHandle); return; } erase(m_p[0]); answer(Ok); return;
        case SendObjectInfo: {
            Reader r(b); r.u32(); const uint16_t f = r.u16(); r.u16(); m_size = r.u32(); r.skip(26 + 4 + 2 + 8);
            const std::string name = r.string(), when = r.string();
            if (full) { answer(StoreFull); return; }
            m_new = put(m_p[1] == Root ? 0 : m_p[1], name, {}, f == Folder);
            items[m_new].modified = parseDate(when);
            answer(Ok, { 0x10001, m_p[1], m_new }); return;
        }
        case SendObject: if (uint32_t(in.size()) != m_size) { answer(GeneralError); return; } items[m_new].data = in; answer(Ok); return;
        case SetObjectPropValue: {
            const std::string name = Reader(b).string();
            for (const auto &[h, i] : items) if (h != m_p[0] && i.parent == items[m_p[0]].parent && i.name == name) { answer(GeneralError); return; }
            items[m_p[0]].name = name; answer(Ok); return;
        }
        case MoveObject: items[m_p[0]].parent = m_p[2]; answer(Ok); return;
        default: answer(NotSupported);
        }
    }
    std::deque<QByteArray> m_out;
    QByteArray m_in;
    uint64_t m_expect = 0;
    bool m_zero = false;
    uint16_t m_op = 0;
    uint32_t m_id = 0, m_p[5] = {}, m_new = 0, m_size = 0;
};

class TestMtp : public QObject
{
    Q_OBJECT
    std::unique_ptr<Phone> phone;
    std::unique_ptr<Session> session;
    std::unique_ptr<MtpFs> fs;
    std::unique_ptr<QTemporaryDir> dir;
    std::thread loop;
    int fuse = -1;
    std::atomic<int> progress { 0 };
    QString at(const QString &p = {}) { return dir->path() + "/m/" + p; }
    static QByteArray pattern(int n) { QByteArray b(n, 0); for (int i = 0; i < n; ++i) b[i] = char(i * 7 + i / 251); return b; }
    static QByteArray content(const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<brak>"); }
    static int write(const QString &p, const QByteArray &d, int flags = O_CREAT | O_TRUNC)
    {
        const int fd = ::open(QFile::encodeName(p).constData(), O_WRONLY | flags, 0644);
        if (fd < 0) return errno;
        for (qsizetype w = 0; w < d.size();) { const ssize_t k = ::write(fd, d.constData() + w, size_t(d.size() - w)); if (k < 0) { const int e = errno; ::close(fd); return e; } w += k; }
        return ::close(fd) == 0 ? 0 : errno;
    }
    const Phone::Item *item(const std::string &name) { for (auto &[h, i] : phone->items) if (i.name == name) return &i; return nullptr; }
    bool begin()
    {
        session = std::make_unique<Session>(*phone);
        if (!session->open()) return false;
        std::vector<Storage> st;
        if (!session->storages(&st).ok()) return false;
        dir = std::make_unique<QTemporaryDir>(QDir::tempPath() + "/kafel-mtp-XXXXXX");
        QDir().mkpath(at());
        fuse = mountFuse(at().chopped(1).toStdString());
        if (fuse < 0) return false;
        fs = std::make_unique<MtpFs>(*session, fuse, st, dir->path().toStdString());
        fs->onProgress = [this](const MtpFs::Progress &p) { if (!p.name.empty()) ++progress; };
        loop = std::thread([this] { for (;;) { pollfd p { fuse, POLLIN, 0 }; if (::poll(&p, 1, 1000) < 0 && errno != EINTR) break; if (p.revents && !fs->serve()) break; } });
        return true;
    }

private slots:
    void init() { phone = std::make_unique<Phone>(); progress = 0; }
    void cleanup()
    {
        if (loop.joinable()) { QCOMPARE(fusermount({ "-u", "--", at().chopped(1).toStdString() }, -1), 0); loop.join(); }
        if (fuse >= 0) ::close(fuse);
        fuse = -1;
        fs.reset(); session.reset(); dir.reset();
    }

    void strings()
    {
        for (const std::string &s : { std::string("Zażółć gęślą"), std::string("📷 zdjęcie"), std::string() }) { Bytes b; putString(b, s); QCOMPARE(Reader(b).string(), s); }
        QCOMPARE(parseDate("20240102T030405Z"), 1704164645);
        QCOMPARE(parseDate("20240102T030405+0100"), 1704164645 - 3600);
        QCOMPARE(parseDate(formatDate(1700000000)), 1700000000);
        QCOMPARE(parseDate("bzdura"), 0);
        const Bytes cut { 200, 'a', 0 };                                    // urwane dane nie wychodzą poza bufor
        Reader r(cut); r.string(); QVERIFY(!r.good());
    }
    void reading_data() { QTest::addColumn<bool>("split"); QTest::addColumn<bool>("garbage"); QTest::newRow("zwykły") << false << false; QTest::newRow("nagłówek osobno") << true << false; QTest::newRow("zła lista") << false << true; }
    void reading()
    {
        QFETCH(bool, split); QFETCH(bool, garbage);
        phone->splitHeader = split; phone->garbage = garbage; phone->staleSession = true;
        const uint32_t dcim = phone->put(0, "DCIM", {}, true);
        const QByteArray big = pattern(5 << 20);
        for (int i = 0; i < 40; ++i) phone->put(dcim, "IMG_" + std::to_string(i) + ".jpg", pattern(500 + i));      // też 500+12 = pełny pakiet
        phone->put(0, "film.mp4", big); phone->put(0, "a/b.txt", "ukośnik"); phone->put(0, "film.mp4", "drugi");
        QVERIFY(begin());
        QCOMPARE(QString::fromStdString(session->model), QStringLiteral("Zażółć 5G"));
        QCOMPARE(QDir(at()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name), QStringList({ "DCIM", "a_b.txt", "film (2).mp4", "film.mp4" }));
        QCOMPARE(QDir(at("DCIM")).entryList(QDir::Files).size(), 40);
        for (int i = 0; i < 40; ++i) QCOMPARE(content(at(QStringLiteral("DCIM/IMG_%1.jpg").arg(i))), pattern(500 + i));
        QVERIFY(content(at("film.mp4")) == big);
        QFile f(at("film.mp4")); QVERIFY(f.open(QIODevice::ReadOnly));      // przewijanie filmu
        for (int off : { 4000000, 100, 5242870, 2097152 }) { f.seek(off); QVERIFY(f.read(4096) == big.mid(off, 4096)); }
        QCOMPARE(QFileInfo(at("film.mp4")).lastModified().toSecsSinceEpoch(), 1700000000);
        struct statvfs v; QVERIFY(::statvfs(at().toUtf8().constData(), &v) == 0); QCOMPARE(quint64(v.f_bavail) * v.f_frsize, 8192000000ull);
        QVERIFY(!QFile::exists(at("nie ma")));
    }
    void writing()
    {
        QVERIFY(begin());
        const QByteArray big = pattern(20 << 20);
        QCOMPARE(write(at("nowy.bin"), big), 0);
        QVERIFY(item("nowy.bin") && item("nowy.bin")->data == big);
        QVERIFY(progress > 0);
        QCOMPARE(write(at("nowy.bin"), "krótki"), 0);                       // zastąpienie: jeden obiekt o tej nazwie
        QCOMPARE(phone->items.size(), size_t(1));
        QCOMPARE(item("nowy.bin")->data, QByteArray("krótki"));
        QCOMPARE(write(at("nowy.bin"), " dopisek", O_APPEND), 0);
        QCOMPARE(item("nowy.bin")->data, QByteArray("krótki dopisek"));
        QCOMPARE(content(at("nowy.bin")), QByteArray("krótki dopisek"));
        QCOMPARE(write(at("nowy.bin"), "x", O_CREAT | O_EXCL), EEXIST);
        QCOMPARE(write(at("pakiet"), pattern(500)), 0);                     // 500 + 12: na końcu pusty pakiet
        QCOMPARE(item("pakiet")->data, pattern(500));
        QCOMPARE(write(at("pusty"), {}), 0);
        QTRY_VERIFY(item("pusty"));
        QVERIFY(QProcess::execute("sh", { "-c", "echo raz > \"$1\"; echo dwa >> \"$1\"; touch -d @1600000000 \"$1\"; truncate -s 5 \"$1\"", "sh", at("powłoka.txt") }) == 0);
        QTRY_VERIFY(item("powłoka.txt")); QCOMPARE(content(at("powłoka.txt")), QByteArray("raz\nd"));
    }
    void fullStorage()
    {
        phone->put(0, "stary.txt", "ważne");
        QVERIFY(begin());
        phone->full = true;
        QCOMPARE(write(at("nowy.txt"), "treść"), ENOSPC);
        QTRY_VERIFY(!QFile::exists(at("nowy.txt")));
        QCOMPARE(write(at("stary.txt"), "nowsze"), ENOSPC);
        QCOMPARE(item("stary.txt")->data, QByteArray("ważne"));             // poprzednia treść nietknięta
        QCOMPARE(int(phone->deletes), 0);
        QTRY_COMPARE(content(at("stary.txt")), QByteArray("ważne"));
    }
    void folders()
    {
        const uint32_t d = phone->put(0, "Zdjęcia", {}, true);
        QVERIFY(begin());
        QVERIFY(QDir(at()).mkdir("Nowy"));
        QCOMPARE(write(at("Nowy/a.txt"), "a"), 0);
        QVERIFY(QDir(at("Zdjęcia")).entryList(QDir::Files).isEmpty());
        phone->put(d, "w międzyczasie.jpg", "x");                           // zdjęcie zrobione po odczytaniu listy
        QCOMPARE(::rmdir(at("Zdjęcia").toUtf8().constData()), -1);
        QCOMPARE(errno, ENOTEMPTY);
        QVERIFY(item("w międzyczasie.jpg"));
        QVERIFY(QFile::rename(at("Nowy/a.txt"), at("Zdjęcia/b.txt")));      // przeniesienie ze zmianą nazwy
        QVERIFY(item("b.txt") && item("b.txt")->parent == d);
        QCOMPARE(content(at("Zdjęcia/b.txt")), QByteArray("a"));
        QCOMPARE(write(at("Zdjęcia/tmp"), "nowe"), 0);
        QCOMPARE(::rename(at("Zdjęcia/tmp").toUtf8().constData(), at("Zdjęcia/b.txt").toUtf8().constData()), 0);     // zapis przez plik tymczasowy
        QCOMPARE(content(at("Zdjęcia/b.txt")), QByteArray("nowe"));
        QVERIFY(!QDir(at()).mkdir(".Trash-1000"));
        for (int i = 0; i < 700; ++i) phone->put(d, "p" + std::to_string(i), "x");
        QTest::qWait(2200);
        QCOMPARE(QProcess::execute("rm", { "-r", at("Zdjęcia"), at("Nowy") }), 0);      // usuwanie w trakcie czytania listy
        QVERIFY(phone->items.empty());
    }
    void camera()
    {
        phone->ops = { 0x1001, 0x1002, 0x1003, 0x1004, 0x1005, 0x1007, 0x1008, 0x1009, 0x100b };       // bez odczytu fragmentów i bez zapisu
        phone->put(0, "DSC1.JPG", pattern(3000000));
        QVERIFY(begin());
        QVERIFY(content(at("DSC1.JPG")) == pattern(3000000));
        QCOMPARE(write(at("x"), "x"), EROFS);
        QVERIFY(QFile::remove(at("DSC1.JPG")));
        QVERIFY(phone->items.empty());
    }
    void busyWithUpload()
    {
        const uint32_t d = phone->put(0, "Muzyka", {}, true);
        phone->put(d, "a.mp3", "x");
        QVERIFY(begin());
        QCOMPARE(QDir(at("Muzyka")).entryList(QDir::Files).size(), 1);
        phone->slow = 20000;                                                // 40 MB po 256 kB: około 3 s
        int result = -1;
        std::thread copy([&] { result = write(at("film.mkv"), pattern(40 << 20)); });
        QTRY_VERIFY(progress > 0);
        QElapsedTimer t; t.start();
        const auto seen = QDir(at("Muzyka")).entryList(QDir::Files).size();
        const auto took = t.elapsed();
        copy.join();
        QCOMPARE(seen, 1);
        QVERIFY2(took < 500, qPrintable(QString::number(took)));
        QCOMPARE(result, 0);
        QCOMPARE(item("film.mkv")->data.size(), 40 << 20);
    }
    void thumbnails()
    {
        const uint32_t a = phone->put(0, "a.jpg", pattern(3000000)), big = phone->put(0, "duża.jpg", "x");
        phone->put(0, "bez.jpg", "x"); phone->put(0, "Folder", {}, true);
        phone->thumbs[a] = pattern(20000);
        phone->thumbs[big] = pattern(70000);                                // nie mieści się w atrybucie
        QVERIFY(begin());
        QByteArray b(65536, 0);
        const auto get = [&](const char *file, const char *name) { const ssize_t n = ::getxattr(at(file).toUtf8().constData(), name, b.data(), size_t(b.size())); return n < 0 ? -errno : int(n); };
        QCOMPARE(get("a.jpg", "user.kafel.thumbnail"), 20000);
        QCOMPARE(b.left(20000), pattern(20000));
        QCOMPARE(int(phone->fetched), 0);                                   // zdjęcie nie było pobierane
        QCOMPARE(get("bez.jpg", "user.kafel.thumbnail"), -ENODATA);
        QCOMPARE(get("Folder", "user.kafel.thumbnail"), -ENODATA);
        QCOMPARE(get("duża.jpg", "user.kafel.thumbnail"), -E2BIG);
        QCOMPARE(get("a.jpg", "user.kafel.sent"), -ENODATA);
        QCOMPARE(get("a.jpg", "user.inny"), -ENODATA);
        QVERIFY(::getxattr(at("a.jpg").toUtf8().constData(), "user.kafel.thumbnail", nullptr, 0) >= 20000);
        QVERIFY(content(at("a.jpg")) == pattern(3000000));                   // dalej działa
        QCOMPARE(QProcess::execute("cp", { "-a", at("a.jpg"), dir->path() + "/kopia.jpg" }), 0);
    }
    void sentBytes()
    {
        QVERIFY(begin());
        phone->slow = 20000;
        const QByteArray path = at("film.mkv").toUtf8();
        const auto sent = [&] { char b[32] = {}; return ::getxattr(path.constData(), "user.kafel.sent", b, sizeof b - 1) < 0 ? -1LL : std::atoll(b); };
        const int fd = ::open(path.constData(), O_WRONLY | O_CREAT, 0644);
        const QByteArray all = pattern(20 << 20);
        QCOMPARE(::write(fd, all.constData(), size_t(all.size())), ssize_t(all.size()));
        QCOMPARE(sent(), 0);                                                // zapisane na dysku, jeszcze nie w telefonie
        std::atomic<int> result { -1 };
        std::thread done([&] { result = ::close(fd); });
        QList<long long> seen;
        while (result < 0) { if (const long long s = sent(); s >= 0) seen << s; QTest::qSleep(50); }
        done.join();
        QVERIFY2(seen.size() > 5, qPrintable(QString::number(seen.size())));
        QVERIFY(std::is_sorted(seen.begin(), seen.end()));
        QVERIFY(seen.first() < all.size() / 2 && seen.last() > all.size() / 2);
    }
    void unplugged()
    {
        phone->put(0, "a.txt", "a");
        QVERIFY(begin());
        phone->unplugged = true;
        QCOMPARE(content(at("a.txt")), QByteArray("<brak>"));
        QVERIFY(session->lost());
    }
};

// Udawany telefon dla testów Kafel-Pliki (tst_phone): --serve KATALOG ZDJĘCIE MINIATURA; kończy się z końcem wejścia
static int servePhone(char **argv)
{
    const auto file = [](const char *p) { QFile f(QFile::decodeName(p)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    Phone phone;
    const uint32_t dcim = phone.put(0, "DCIM", {}, true);
    phone.thumbs[phone.put(dcim, "obrocone.jpg", file(argv[3]))] = file(argv[4]);
    phone.thumbs[phone.put(dcim, "film.mp4", "to nie jest film")] = file(argv[4]);
    phone.put(dcim, "bez.mp4", "to nie jest film");
    phone.slow = 20000;
    Session session(phone);
    std::vector<Storage> st;
    if (!session.open() || !session.storages(&st).ok()) return 1;
    const int fuse = mountFuse(argv[2]);
    if (fuse < 0) return 1;
    MtpFs fs(session, fuse, st, QDir::tempPath().toStdString());
    puts("gotowe"); fflush(stdout);
    for (;;) {
        pollfd p[2] = { { fuse, POLLIN, 0 }, { 0, POLLIN, 0 } };
        if (::poll(p, 2, -1) < 0 && errno != EINTR) break;
        if (p[1].revents) break;
        if (p[0].revents && !fs.serve()) break;
    }
    fusermount({ "-u", "-q", "-z", "--", argv[2] }, -1);
    return 0;
}

int main(int argc, char **argv)
{
    QCoreApplication a(argc, argv);
    if (argc == 5 && !qstrcmp(argv[1], "--serve")) return servePhone(argv);
    if (::access("/dev/fuse", R_OK | W_OK) != 0 || QStandardPaths::findExecutable("fusermount3").isEmpty()) { puts("POMINIĘTO: brak FUSE"); return 0; }
    TestMtp t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_mtp.moc"
