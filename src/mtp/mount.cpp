#include "mount.h"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

int fusermount(const std::vector<std::string> &args, int comm)
{
    const pid_t pid = ::fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        sigset_t none; sigemptyset(&none); sigprocmask(SIG_SETMASK, &none, nullptr);
        if (comm >= 0) { ::fcntl(comm, F_SETFD, 0); ::setenv("_FUSE_COMMFD", std::to_string(comm).c_str(), 1); }
        std::vector<char *> v { const_cast<char *>("fusermount3") };
        for (const std::string &a : args) v.push_back(const_cast<char *>(a.c_str()));
        v.push_back(nullptr);
        ::execvp(v[0], v.data());
        ::_exit(127);
    }
    int st = 0;
    while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

// fusermount3 (setuid) montuje i oddaje nam otwarte /dev/fuse przez gniazdo
int mountFuse(const std::string &path)
{
    int s[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s) != 0) return -1;
    const int rc = fusermount({ "-o", "rw,nosuid,nodev,default_permissions,fsname=kafel-mtp,subtype=mtp", "--", path }, s[1]);
    ::close(s[1]);
    int fd = -1;
    if (rc == 0) {
        char byte;
        iovec v { &byte, 1 };
        alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))];
        msghdr m {};
        m.msg_iov = &v; m.msg_iovlen = 1; m.msg_control = control; m.msg_controllen = sizeof control;
        if (::recvmsg(s[0], &m, MSG_CMSG_CLOEXEC) > 0)
            if (const cmsghdr *c = CMSG_FIRSTHDR(&m); c && c->cmsg_type == SCM_RIGHTS) std::memcpy(&fd, CMSG_DATA(c), sizeof fd);
    }
    ::close(s[0]);
    if (fd >= 0) ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    return fd;
}
