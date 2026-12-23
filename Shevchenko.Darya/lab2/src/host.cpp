#include "host_window.h"
#include "client_window.h"
#include "ipc_link.h"

#include <QApplication>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
    bool waitReadable(int fd, int timeoutMs) {
        pollfd p{ fd, POLLIN, 0 };
        return poll(&p, 1, timeoutMs) > 0;
    }
}

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);

    int ctl_h2c[2], ctl_c2h[2];
    if (pipe(ctl_h2c) < 0 || pipe(ctl_c2h) < 0) {
        std::perror("pipe");
        return 1;
    }

    pid_t child = fork();
    if (child < 0) { std::perror("fork"); return 1; }

    if (child == 0) {
        // Клиент
        ::close(ctl_h2c[1]);
        ::close(ctl_c2h[0]);
        prctl(PR_SET_PDEATHSIG, SIGKILL);

        char b = 0;
        if (!waitReadable(ctl_h2c[0], 5000) || ::read(ctl_h2c[0], &b, 1) != 1) {
            std::fprintf(stderr, "client: no host signal\n");
            _exit(2);
        }

        auto link = makeLink();
        if (!link->open('C', 5000)) {
            std::fprintf(stderr, "client: open failed: %s\n", link->lastError().c_str());
            _exit(3);
        }

        b = 1;
        if (::write(ctl_c2h[1], &b, 1) != 1) _exit(3);
        ::close(ctl_h2c[0]);
        ::close(ctl_c2h[1]);

        QApplication app(argc, argv);
        ClientWindow w(*link, getppid());
        w.show();
        return app.exec();
    }

    // Хост
    ::close(ctl_h2c[0]);
    ::close(ctl_c2h[1]);

    char b = 1;
    if (::write(ctl_h2c[1], &b, 1) != 1) {
        kill(child, SIGKILL); waitpid(child, nullptr, 0); return 1;
    }

    auto link = makeLink();
    if (!link->open('H', 5000)) {
        std::fprintf(stderr, "host: open failed: %s\n", link->lastError().c_str());
        kill(child, SIGKILL); waitpid(child, nullptr, 0); return 1;
    }

    if (!waitReadable(ctl_c2h[0], 5000) || ::read(ctl_c2h[0], &b, 1) != 1) {
        std::fprintf(stderr, "host: no client ack\n");
        kill(child, SIGKILL); waitpid(child, nullptr, 0); return 1;
    }
    ::close(ctl_h2c[1]);
    ::close(ctl_c2h[0]);

    QApplication app(argc, argv);
    HostWindow w(*link, child);
    w.show();
    int rc = app.exec();

    kill(child, SIGKILL);
    waitpid(child, nullptr, 0);
    return rc;
}