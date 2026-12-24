// kafel-guard: strażnik sesji (uruchamia go kafel-session). Trzyma gniazdo Wayland i pilnuje Kafla: po awarii uruchamia go
// ponownie na tym samym gnieździe. Programy, które umieją połączyć się jeszcze raz (Qt z QT_WAYLAND_RECONNECT), czekają na
// tym gnieździe i zachowują swoją pracę; resztę uruchamia od nowa Kafel (qml/WindowRestore.qml).
//
//   kafel-guard /ścieżka/kafel [argumenty]
//
// Bez Qt i bez niczego, co mogłoby paść razem z Kaflem. Kod wyjścia jest kodem Kafla (awaria: 128 + sygnał).
// Kafel dostaje w środowisku (src/recovery.*):
//   KAFEL_SOCKET, KAFEL_SOCKET_FD  nazwa gniazda i gotowy deskryptor
//   KAFEL_GUARD_FD                 potok: bajt „E” = koniec sesji się zaczął, awaria w jego trakcie niczego nie wznawia
//   KAFEL_RECOVERED                1 – start po awarii, 2 – po awarii powtórzonej zaraz po poprzedniej (bez uruchamiania programów)
//   KAFEL_RECOVERED_PID            PID Kafla, który padł
// KAFEL_NO_RECOVERY=1: awaria kończy sesję.

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

constexpr double kStartSeconds = 5;        // pierwszy start krótszy niż tyle: tryb nie działa – o następnym decyduje skrypt sesji
constexpr double kRepeatSeconds = 60;      // awaria tak szybko po poprzedniej: winny może być uruchamiany program
constexpr double kWindowSeconds = 300;
constexpr size_t kMaxCrashes = 3;          // tyle awarii w kWindowSeconds jeszcze naprawiamy

volatile sig_atomic_t g_child = 0;
volatile sig_atomic_t g_end = 0;

void onEnd(int sig)
{
    g_end = 1;
    if (g_child > 0) ::kill(pid_t(g_child), sig);
}

double now()
{
    timespec t {};
    ::clock_gettime(CLOCK_BOOTTIME, &t);
    return double(t.tv_sec) + double(t.tv_nsec) / 1e9;
}

struct Socket {
    std::string name, path;
    int fd = -1, lock = -1;

    // Jak wl_display_add_socket: blokada na pliku .lock mówi, czy gniazdo jest czyjeś; pozostałość po zabitym procesie przejmujemy
    bool open(const std::string &dir)
    {
        for (int i = 0; i < 32; ++i) {
            name = "kafel-" + std::to_string(i);
            path = dir + "/" + name;
            sockaddr_un addr {};
            addr.sun_family = AF_UNIX;
            if (path.size() >= sizeof addr.sun_path) return false;
            std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
            lock = ::open((path + ".lock").c_str(), O_CREAT | O_CLOEXEC | O_RDWR, 0660);
            if (lock < 0) continue;
            if (::flock(lock, LOCK_EX | LOCK_NB) != 0) { ::close(lock); lock = -1; continue; }
            ::unlink(path.c_str());
            fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
            if (fd >= 0 && ::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0 && ::listen(fd, 128) == 0) return true;
            close();
        }
        return false;
    }
    void close()
    {
        if (fd >= 0) { ::close(fd); ::unlink(path.c_str()); }
        if (lock >= 0) { ::unlink((path + ".lock").c_str()); ::close(lock); }
        fd = lock = -1;
    }
};

void passFd(const char *name, int fd)
{
    ::fcntl(fd, F_SETFD, 0);
    ::setenv(name, std::to_string(fd).c_str(), 1);
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 2) { std::fprintf(stderr, "użycie: kafel-guard /ścieżka/kafel [argumenty]\n"); return 2; }
    const char *dir = std::getenv("XDG_RUNTIME_DIR");
    const char *off = std::getenv("KAFEL_NO_RECOVERY");
    Socket socket;
    if ((off && !std::strcmp(off, "1")) || !dir || !*dir || !socket.open(dir)) {
        ::execv(argv[1], argv + 1);
        std::perror("kafel-guard");
        return 127;
    }
    const std::string state = socket.path + ".recovery";
    ::unlink(state.c_str());

    struct sigaction sa {};
    sa.sa_handler = onEnd;
    ::sigaction(SIGTERM, &sa, nullptr);
    ::sigaction(SIGHUP, &sa, nullptr);
    // sesja uruchomiona z konsoli: Ctrl+C w chwili, gdy Kafla nie ma, nie może otworzyć powłoki za zablokowanym ekranem
    ::signal(SIGINT, SIG_IGN);
    ::signal(SIGQUIT, SIG_IGN);
    ::signal(SIGTSTP, SIG_IGN);

    sigset_t ending, before;
    ::sigemptyset(&ending);
    ::sigaddset(&ending, SIGTERM);
    ::sigaddset(&ending, SIGHUP);

    std::vector<double> crashes;
    int code = 1;
    pid_t previous = 0;
    for (int mode = 0; !g_end;) {
        int link[2] = { -1, -1 };
        if (::pipe2(link, O_CLOEXEC | O_NONBLOCK) != 0) break;
        const double started = now();
        const pid_t self = ::getpid();
        ::sigprocmask(SIG_BLOCK, &ending, &before);          // sygnał między fork a zapisaniem PID przepadłby
        const pid_t pid = ::fork();
        if (pid < 0) { ::sigprocmask(SIG_SETMASK, &before, nullptr); break; }
        if (pid == 0) {
            for (int s : { SIGTERM, SIGHUP, SIGINT, SIGQUIT, SIGTSTP }) ::signal(s, SIG_DFL);
            ::prctl(PR_SET_PDEATHSIG, SIGTERM);              // bez strażnika Kafel kończy sesję zwykłą drogą
            if (::getppid() != self) ::_exit(0);
            ::sigprocmask(SIG_SETMASK, &before, nullptr);
            passFd("KAFEL_SOCKET_FD", socket.fd);
            passFd("KAFEL_GUARD_FD", link[1]);
            ::setenv("KAFEL_SOCKET", socket.name.c_str(), 1);
            ::unsetenv("KAFEL_RECOVERED");
            if (mode) {
                ::setenv("KAFEL_RECOVERED", std::to_string(mode).c_str(), 1);
                ::setenv("KAFEL_RECOVERED_PID", std::to_string(previous).c_str(), 1);
            }
            ::execv(argv[1], argv + 1);
            std::perror("kafel-guard");
            ::_exit(127);
        }
        g_child = pid;
        ::sigprocmask(SIG_SETMASK, &before, nullptr);
        ::close(link[1]);

        int status = 0;
        while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        g_child = 0;
        char byte = 0;
        const bool ended = ::read(link[0], &byte, 1) == 1 && byte == 'E';
        ::close(link[0]);

        const bool killed = WIFSIGNALED(status);
        code = killed ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
        previous = pid;
        if (ended || g_end) { code = 0; break; }
        // SIGTERM i podobne to prośba o koniec, nawet jeśli Kafel nie zdążył jej jeszcze obsłużyć po swojemu
        if (code == 0 || (killed && (WTERMSIG(status) == SIGTERM || WTERMSIG(status) == SIGHUP || WTERMSIG(status) == SIGINT))) break;
        const double t = now();
        if (mode == 0 && t - started < kStartSeconds) break;

        const std::string what = killed ? "sygnał " + std::to_string(WTERMSIG(status)) : "kod " + std::to_string(code);    // bez tłumaczenia
        const bool repeated = !crashes.empty() && t - crashes.back() < kRepeatSeconds;
        while (!crashes.empty() && t - crashes.front() > kWindowSeconds) crashes.erase(crashes.begin());
        crashes.push_back(t);
        if (crashes.size() > kMaxCrashes) {
            std::fprintf(stderr, "kafel-guard: Kafel pada w kółko (%s) – koniec sesji\n", what.c_str());
            break;
        }
        std::fprintf(stderr, "kafel-guard: awaria Kafla (%s) po %.0f s – uruchamiam go ponownie%s\n", what.c_str(), t - started,
                     repeated ? ", bez zamkniętych programów" : "");    // bez tłumaczenia
        mode = repeated ? 2 : 1;
        ::poll(nullptr, 0, 300);                             // logind i karta graficzna odbierają sprzęt po poprzednim
    }
    // najpierw gniazdo: programy czekające na nowego Kafla dostają odmowę i się kończą
    socket.close();
    ::unlink(state.c_str());
    return code;
}
