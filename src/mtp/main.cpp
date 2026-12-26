// kafel-mtp – pliki telefonu (MTP) albo aparatu (PTP) w zwykłym katalogu. Jeden proces na urządzenie, uruchamiany przez
// Kafla i Pliki (Kafel-Ui: src/phones.*). Stan ogłasza w $XDG_RUNTIME_DIR/kafel-mtp/BBB-DDD.state (wiersze klucz=wartość):
//   state   connecting | locked (czeka na odblokowanie telefonu) | mounted | error
//   path    punkt montowania;  error: busy | denied | fuse | device;  sending, done, total: trwające przesyłanie
#include "fs.h"
#include "mount.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <unistd.h>

static std::string s_base, s_id, s_path;

static void state(const char *what, const std::string &more = {})
{
    const std::string file = s_base + "/" + s_id + ".state", tmp = file + ".new";
    FILE *f = std::fopen(tmp.c_str(), "we");
    if (!f) return;
    std::fprintf(f, "pid=%d\nstate=%s\n", int(::getpid()), what);
    if (!s_path.empty()) std::fprintf(f, "path=%s\n", s_path.c_str());
    std::fputs(more.c_str(), f);
    if (std::fclose(f) == 0) ::rename(tmp.c_str(), file.c_str());
}
// Błąd zostaje w pliku, żeby program, który nas uruchomił, zdążył go pokazać; znika przy następnej próbie.
static int fail(const char *why, const std::string &text)
{
    std::fprintf(stderr, "kafel-mtp %s: %s\n", s_id.c_str(), text.c_str());
    s_path.clear();
    state("error", std::string("error=") + why + "\n");
    return 1;
}

// Katalog o nazwie urządzenia; po zabitym poprzedniku zostaje martwy punkt montowania – najpierw go sprzątamy
static bool mountPoint(std::string name)
{
    for (char &c : name) if (c == '/' || uint8_t(c) < 0x20) c = ' ';
    while (!name.empty() && (name.front() == ' ' || name.front() == '.')) name.erase(0, 1);
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name.size() > 100) name.resize(100);
    if (name.empty()) name = "Telefon";                                     // bez tłumaczenia
    for (int i = 1; i < 20; ++i) {
        const std::string p = s_base + "/" + name + (i > 1 ? " " + std::to_string(i) : "");
        struct stat st, up;
        if (::stat(p.c_str(), &st) != 0 && errno == ENOTCONN) fusermount({ "-u", "-q", "-z", "--", p }, -1);
        if (::mkdir(p.c_str(), 0700) == 0 || (errno == EEXIST && ::rmdir(p.c_str()) == 0 && ::mkdir(p.c_str(), 0700) == 0)) {
            if (::stat(p.c_str(), &st) == 0 && ::stat(s_base.c_str(), &up) == 0 && st.st_dev == up.st_dev) { s_path = p; return true; }
        }
    }
    return false;
}

int main(int argc, char **argv)
{
    const char *run = std::getenv("XDG_RUNTIME_DIR");
    int bus = 0, dev = 0;
    if (argc != 3 || !run || !*run || (bus = std::atoi(argv[1])) <= 0 || (dev = std::atoi(argv[2])) <= 0 || bus > 999 || dev > 999) {
        std::fprintf(stderr, "użycie: kafel-mtp SZYNA URZĄDZENIE   (numery jak w lsusb)\n");
        return 2;
    }
    ::umask(077);
    char id[16], node[32];
    std::snprintf(id, sizeof id, "%03d-%03d", bus, dev);
    std::snprintf(node, sizeof node, "/dev/bus/usb/%03d/%03d", bus, dev);
    s_id = id;
    s_base = std::string(run) + "/kafel-mtp";
    ::mkdir(s_base.c_str(), 0700);

    // drugi proces dla tego samego urządzenia po prostu się kończy
    const int lock = ::open((s_base + "/" + s_id + ".lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lock < 0 || ::flock(lock, LOCK_EX | LOCK_NB) != 0) return 0;

    sigset_t signals;
    sigemptyset(&signals);
    for (int s : { SIGTERM, SIGINT, SIGHUP }) sigaddset(&signals, s);
    sigprocmask(SIG_BLOCK, &signals, nullptr);
    std::signal(SIGPIPE, SIG_IGN);
    const int quit = ::signalfd(-1, &signals, SFD_CLOEXEC | SFD_NONBLOCK);
    const auto forgetState = [&] { ::unlink((s_base + "/" + s_id + ".state").c_str()); };

    state("connecting");
    UsbTransport usb;
    int rc = 0;
    // zaraz po podłączeniu udev może jeszcze nadawać prawa, a gphoto2 albo KDE sprawdzać urządzenie
    for (int i = 0; i < 6; ++i) {
        if ((rc = usb.open(node)) == 0 || (rc != -EACCES && rc != -EPERM && rc != -EBUSY)) break;
        if (i < 5) { usb.~UsbTransport(); new (&usb) UsbTransport; ::usleep(500000); }
    }
    if (rc) return fail(rc == -EBUSY ? "busy" : rc == -EACCES || rc == -EPERM ? "denied" : "device", std::strerror(-rc));

    ptp::Session session(usb);
    if (!session.open()) return fail("device", "brak odpowiedzi");
    std::vector<ptp::Storage> storages;
    // Zablokowany telefon (albo czekający na zgodę „zezwól na dostęp”) nie pokazuje magazynów
    for (bool told = false;;) {
        session.storages(&storages);
        if (session.lost()) return fail("device", "połączenie zerwane");       // bez tłumaczenia
        if (!storages.empty()) break;
        if (!told) { state("locked"); told = true; }
        pollfd p[2] = { { quit, POLLIN, 0 }, { usb.eventFd(), POLLOUT, 0 } };
        ::poll(p, 2, 1000);
        if (p[0].revents) { session.close(); forgetState(); return 0; }
        if (Bytes e; p[1].revents && !usb.event(&e)) { if (p[1].revents & (POLLHUP | POLLERR)) { forgetState(); return 0; } ::usleep(200000); }
    }

    if (!mountPoint(!session.name.empty() ? session.name : !session.model.empty() ? session.model : session.manufacturer)) return fail("fuse", "brak punktu montowania");
    const int fuse = mountFuse(s_path);
    if (fuse < 0) { ::rmdir(s_path.c_str()); return fail("fuse", "fusermount3 nie zamontował katalogu"); }       // bez tłumaczenia

    const char *cache = std::getenv("XDG_CACHE_HOME"), *home = std::getenv("HOME");
    std::string spool = cache && *cache ? cache : home && *home ? std::string(home) + "/.cache" : "/var/tmp";      // nie /tmp: to pamięć RAM
    if (::access(spool.c_str(), W_OK) != 0) spool = "/var/tmp";

    MtpFs fs(session, fuse, storages, spool);
    const std::string access = session.writable() ? "" : "readonly=1\n";
    fs.onProgress = [&](const MtpFs::Progress &p) {
        state("mounted", access + (p.name.empty() ? "" : "sending=" + p.name + "\ndone=" + std::to_string(p.done) + "\ntotal=" + std::to_string(p.total) + "\n"));
    };
    bool told = false, on = true, usbOn = true;
    while (on && !session.lost()) {
        pollfd p[3] = { { fuse, POLLIN, 0 }, { quit, POLLIN, 0 }, { usbOn ? usb.eventFd() : -1, POLLOUT, 0 } };
        if (::poll(p, 3, -1) < 0 && errno != EINTR) break;
        if (p[1].revents) break;
        if (p[0].revents) on = fs.serve();
        if (p[2].revents) {
            if (Bytes e; usb.event(&e)) fs.event(e);
            else if (p[2].revents & (POLLHUP | POLLERR)) break;             // odłączony
            else usbOn = false;                                             // urządzenie bez zdarzeń: odłączenie wyjdzie przy pierwszym żądaniu
        }
        if (!told) { told = true; state("mounted", access); }               // pierwsze żądanie (INIT) obsłużone
    }
    if (on) fusermount({ "-u", "-q", "-z", "--", s_path }, -1);
    ::close(fuse);
    session.close();
    ::rmdir(s_path.c_str());
    forgetState();
    return 0;
}
