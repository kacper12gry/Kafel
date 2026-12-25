#pragma once

// Zapis danych do rury innego programu (schowek, zrzut ekranu) w osobnym wątku: odbiorca czyta we własnym tempie,
// a pulpit nie czeka. Kto przez 5 minut nic nie odczyta, nie dostanie reszty – wątek nie wisi z danymi bez końca.
// Rura zamknięta przez odbiorcę to zwykły błąd zapisu: SIGPIPE ma w Kaflu pustą obsługę (main.cpp).

#include <QByteArray>

#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <system_error>
#include <thread>
#include <unistd.h>

inline void writeToPipe(QByteArray bytes, int fd)          // zamyka fd
{
    auto job = [bytes = std::move(bytes), fd] {
        // deskryptor bywa wspólny z programem (np. jego standardowe wyjście) – na koniec wraca do poprzedniego trybu
        const int flags = ::fcntl(fd, F_GETFL);
        if (flags >= 0) ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        for (qsizetype off = 0; off < bytes.size();) {
            const ssize_t n = ::write(fd, bytes.constData() + off, size_t(bytes.size() - off));
            if (n > 0) { off += n; continue; }
            if (n < 0 && errno == EINTR) continue;
            pollfd p { fd, POLLOUT, 0 };
            if (n == 0 || errno != EAGAIN || ::poll(&p, 1, 300000) <= 0) break;
        }
        if (flags >= 0) ::fcntl(fd, F_SETFL, flags);
        ::close(fd);
    };
    try {
        std::thread(std::move(job)).detach();
    } catch (const std::system_error &) {                 // brak zasobów na wątek: odbiorca dostanie pusty strumień
        ::close(fd);
    }
}
