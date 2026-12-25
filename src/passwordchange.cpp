#include "passwordchange.h"
#include "translator.h"

#include <QElapsedTimer>
#include <QRegularExpression>

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace PasswordChange {

Prompt prompt(const QString &output)
{
    const QString last = output.section(QLatin1Char('\n'), -1).trimmed().toLower();
    if (!last.endsWith(QLatin1Char(':')) || !last.contains(QLatin1String("password"))) return Prompt::None;
    if (last.contains(QLatin1String("current")) || last.contains(QLatin1String("old "))) return Prompt::Current;
    return last.contains(QLatin1String("new")) || last.contains(QLatin1String("again")) ? Prompt::New : Prompt::Current;
}

QString explain(const QString &output)
{
    static const QRegularExpression shorter(QStringLiteral("shorter than (\\d+) characters"));
    if (const auto m = shorter.match(output); m.hasMatch()) return tl("Hasło jest za krótkie – potrzeba co najmniej %1 znaków.").arg(m.captured(1));
    static const std::pair<const char *, const char *> known[] = {
        { "too short", tlMark("Hasło jest za krótkie.") }, { "choose a longer", tlMark("Hasło jest za krótkie.") },
        { "too similar", tlMark("Hasło jest zbyt podobne do poprzedniego.") }, { "just rotated", tlMark("Hasło jest zbyt podobne do poprzedniego.") },
        { "changes only", tlMark("Hasło jest zbyt podobne do poprzedniego.") },
        { "same as the old", tlMark("To jest obecne hasło. Wpisz inne.") }, { "password unchanged", tlMark("To jest obecne hasło. Wpisz inne.") },
        { "already used", tlMark("To hasło było już używane. Wpisz inne.") }, { "user name", tlMark("Hasło nie może zawierać nazwy konta.") },
        { "dictionary", tlMark("Hasło jest zbyt łatwe do odgadnięcia (popularne słowo albo ciąg).") }, { "too simpl", tlMark("Hasło jest zbyt proste.") },
        { "too simple", tlMark("Hasło jest zbyt proste.") }, { "palindrome", tlMark("Hasło jest zbyt proste (czytane wspak jest takie samo).") },
        { "different characters", tlMark("Hasło ma za mało różnych znaków.") }, { "digits", tlMark("Hasło ma za mało cyfr.") },
        { "uppercase", tlMark("Hasło ma za mało wielkich liter.") }, { "lowercase", tlMark("Hasło ma za mało małych liter.") },
        { "character classes", tlMark("Hasło ma za mało rodzajów znaków (litery, cyfry, znaki specjalne).") },
        { "must wait longer", tlMark("Hasło zmieniono niedawno. System pozwoli zmienić je znowu później.") },
        { "do not match", tlMark("Hasła się różnią.") } };
    for (const auto &[en, pl] : known)
        if (output.contains(QLatin1String(en), Qt::CaseInsensitive)) return tl(pl);
    static const QRegularExpression bad(QStringLiteral("BAD PASSWORD: *(.+)"));
    if (const auto m = bad.match(output); m.hasMatch()) return tl("System odrzucił hasło: %1").arg(m.captured(1).trimmed());
    return {};
}

Result run(const QString &program, const QStringList &arguments, const QString &current, const QString &next, int timeoutMs)
{
    // wszystko dla exec przygotowane przed fork – w dziecku wolno tylko wywołania bezpieczne w sygnałach
    std::vector<QByteArray> args { program.toLocal8Bit() };
    for (const QString &a : arguments) args.push_back(a.toLocal8Bit());
    std::vector<char *> argv;
    for (QByteArray &a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    char lang[] = "LC_ALL=C", path[] = "PATH=/usr/sbin:/usr/bin:/sbin:/bin", term[] = "TERM=dumb";
    char *envp[] = { lang, path, term, nullptr };

    int fd = -1;
    const pid_t pid = ::forkpty(&fd, nullptr, nullptr, nullptr);
    if (pid < 0) return { false, tl("Nie udało się uruchomić polecenia passwd.") };
    if (pid == 0) {
        ::execve(argv[0], argv.data(), envp);
        ::_exit(127);
    }
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);           // terminal z hasłami nie dla programów uruchomionych w tym czasie

    QElapsedTimer clock;
    clock.start();
    QString all, tail;                      // tail: od ostatniej odpowiedzi
    int current_ = 0, new_ = 0;             // ile razy zapytał
    QString refused;
    const auto answer = [&](const QString &text) {
        // hasło dopiero, gdy program wyłączy echo: wcześniejsze znaki przepadają (TCSAFLUSH)
        termios t {};
        for (int i = 0; i < 100 && ::tcgetattr(fd, &t) == 0 && (t.c_lflag & ECHO); ++i) ::usleep(10000);
        QByteArray line = text.toUtf8() + '\n';
        for (qsizetype at = 0; at < line.size();) {
            const ssize_t n = ::write(fd, line.constData() + at, size_t(line.size() - at));
            if (n < 0 && errno != EINTR) break;
            if (n > 0) at += n;
        }
        line.fill('\0');
        tail.clear();
    };
    bool killed = false;
    while (true) {
        const int left = timeoutMs - int(clock.elapsed());
        pollfd p { fd, POLLIN, 0 };
        if (left <= 0 || ::poll(&p, 1, left) == 0) {
            refused = tl("System nie odpowiedział na zmianę hasła.");
            killed = true;
            break;
        }
        char buf[512];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;                  // koniec programu (EIO)
        const QString got = QString::fromUtf8(buf, n).remove(QLatin1Char('\r'));
        all += got; tail += got;
        const Prompt q = prompt(tail);
        if (q == Prompt::None) continue;
        // drugie pytanie o to samo albo „BAD PASSWORD” przed następnym = odmowa; program pytałby w kółko
        if (q == Prompt::Current && ++current_ > 1) { refused = tl("Obecne hasło jest nieprawidłowe."); killed = true; break; }
        if (q == Prompt::New) {
            ++new_;
            const QString why = new_ > 1 ? explain(tail) : QString();
            if (!why.isEmpty() || new_ > 2) { refused = why.isEmpty() ? tl("System odrzucił hasło.") : why; killed = true; break; }
        }
        answer(q == Prompt::Current ? current : next);
    }
    if (killed) ::kill(pid, SIGKILL);
    ::close(fd);
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) { }
    if (!killed && WIFEXITED(status) && WEXITSTATUS(status) == 0) return { true, {} };
    if (!refused.isEmpty()) return { false, refused };
    if (WIFEXITED(status) && WEXITSTATUS(status) == 127) return { false, tl("W systemie nie ma polecenia passwd.") };
    if (current_ == 1 && new_ == 0) return { false, tl("Obecne hasło jest nieprawidłowe.") };
    const QString why = explain(all);
    return { false, why.isEmpty() ? tl("System nie zmienił hasła.") : why };
}

}
