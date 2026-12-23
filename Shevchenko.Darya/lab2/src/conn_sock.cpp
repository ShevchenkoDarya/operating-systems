#include "ipc_link.h"
#include <fcntl.h>
#include <chrono>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

    class UnixSockLink : public IpcLink {
    public:
        ~UnixSockLink() override { close(); }

        bool open(char role, int timeoutMs) override {
            m_role = role;
            if (role == 'H') {
                m_listenFd = ::socket(AF_UNIX, SOCK_STREAM, 0);
                if (m_listenFd < 0) { m_err = std::string("socket: ") + strerror(errno); return false; }

                sockaddr_un addr{};
                addr.sun_family = AF_UNIX;
                std::string name = std::string(1, '\0') + "lab2_sock_" + std::to_string(getpid());
                if (name.size() > sizeof(addr.sun_path)) { m_err = "name too long"; return false; }
                memcpy(addr.sun_path, name.data(), name.size());
                socklen_t len = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + name.size());

                if (::bind(m_listenFd, reinterpret_cast<sockaddr*>(&addr), len) < 0) {
                    m_err = std::string("bind: ") + strerror(errno); return false;
                }
                if (::listen(m_listenFd, 1) < 0) {
                    m_err = std::string("listen: ") + strerror(errno); return false;
                }
                pollfd p{ m_listenFd, POLLIN, 0 };
                if (poll(&p, 1, timeoutMs) <= 0) { m_err = "accept timeout"; return false; }

                m_fd = ::accept(m_listenFd, nullptr, nullptr);
                if (m_fd < 0) { m_err = std::string("accept: ") + strerror(errno); return false; }
                ::close(m_listenFd);
                m_listenFd = -1;
                return setNonBlocking(m_fd);
            }
            // Клиент
            std::string name = std::string(1, '\0') + "lab2_sock_" + std::to_string(getppid());
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            for (;;) {
                int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
                if (fd < 0) { m_err = std::string("socket: ") + strerror(errno); return false; }
                sockaddr_un addr{};
                addr.sun_family = AF_UNIX;
                memcpy(addr.sun_path, name.data(), name.size());
                socklen_t len = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + name.size());
                if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), len) == 0) {
                    m_fd = fd;
                    return setNonBlocking(m_fd);
                }
                ::close(fd);
                if (std::chrono::steady_clock::now() >= deadline) {
                    m_err = std::string("connect timeout: ") + strerror(errno);
                    return false;
                }
                usleep(50000);
            }
        }

        void close() override {
            if (m_fd >= 0) { ::close(m_fd); m_fd = -1; }
            if (m_listenFd >= 0) { ::close(m_listenFd); m_listenFd = -1; }
        }

        WriteStatus writeLine(const std::string& line) override {
            if (m_fd < 0) return WriteStatus::Closed;
            std::string data = line + '\n';
            size_t sent = 0;
            while (sent < data.size()) {
                ssize_t n = ::send(m_fd, data.data() + sent, data.size() - sent,
                    MSG_NOSIGNAL | MSG_DONTWAIT);
                if (n > 0) { sent += static_cast<size_t>(n); continue; }
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                    pollfd p{ m_fd, POLLOUT, 0 };
                    if (poll(&p, 1, 5000) <= 0) return WriteStatus::Busy;
                    continue;
                }
                if (n < 0 && (errno == EPIPE || errno == ECONNRESET)) return WriteStatus::Closed;
                return WriteStatus::Error;
            }
            return WriteStatus::Ok;
        }

        ReadStatus readLine(std::string& out) override {
            if (m_fd < 0) return ReadStatus::Closed;
            char buf[512];
            for (;;) {
                ssize_t n = ::recv(m_fd, buf, sizeof buf, MSG_DONTWAIT);
                if (n > 0) m_buf.append(buf, static_cast<size_t>(n));
                else if (n == 0) return ReadStatus::Closed;
                else if (errno != EAGAIN && errno != EWOULDBLOCK) return ReadStatus::Error;
                else break;
            }
            auto pos = m_buf.find('\n');
            if (pos == std::string::npos) return ReadStatus::Nothing;
            out = m_buf.substr(0, pos);
            if (!out.empty() && out.back() == '\r') out.pop_back();
            m_buf.erase(0, pos + 1);
            return ReadStatus::Line;
        }

        int pollFd() const override { return m_fd; }
        std::string lastError() const override { return m_err; }

    private:
        static bool setNonBlocking(int fd) {
            int flags = fcntl(fd, F_GETFL, 0);
            if (flags < 0) return false;
            return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
        }

        int m_fd = -1, m_listenFd = -1;
        char m_role = 0;
        std::string m_buf, m_err;
    };

}

std::unique_ptr<IpcLink> makeLink() { return std::make_unique<UnixSockLink>(); }