#include "ipc_link.h"
#include <chrono>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace {

    class FifoLink : public IpcLink {
    public:
        ~FifoLink() override { close(); }

        bool open(char role, int timeoutMs) override {
            m_role = role;
            if (role == 'H') {
                m_dir = "/tmp/lab2_" + std::to_string(getpid());
                if (mkdir(m_dir.c_str(), 0700) < 0 && errno != EEXIST) {
                    m_err = std::string("mkdir: ") + strerror(errno); return false;
                }
                m_pathToClient = m_dir + "/to_client";
                m_pathToHost = m_dir + "/to_host";
                if (mkfifo(m_pathToClient.c_str(), 0600) < 0 && errno != EEXIST) {
                    m_err = std::string("mkfifo tc: ") + strerror(errno); return false;
                }
                if (mkfifo(m_pathToHost.c_str(), 0600) < 0 && errno != EEXIST) {
                    m_err = std::string("mkfifo th: ") + strerror(errno); return false;
                }
                m_rx = ::open(m_pathToHost.c_str(), O_RDONLY | O_NONBLOCK);
                if (m_rx < 0) { m_err = std::string("h open rx: ") + strerror(errno); return false; }
                return openTxWithRetry(timeoutMs);
            }
            // Клиент
            m_dir = "/tmp/lab2_" + std::to_string(getppid());
            m_pathToClient = m_dir + "/to_client";
            m_pathToHost = m_dir + "/to_host";
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            for (;;) {
                if (access(m_pathToClient.c_str(), F_OK) == 0 &&
                    access(m_pathToHost.c_str(), F_OK) == 0) break;
                if (std::chrono::steady_clock::now() >= deadline) {
                    m_err = "fifo wait timeout"; return false;
                }
                usleep(50000);
            }
            m_rx = ::open(m_pathToClient.c_str(), O_RDONLY | O_NONBLOCK);
            if (m_rx < 0) { m_err = std::string("c open rx: ") + strerror(errno); return false; }
            return openTxWithRetry(timeoutMs);
        }

        void close() override {
            if (m_rx != -1) { ::close(m_rx); m_rx = -1; }
            if (m_tx != -1) { ::close(m_tx); m_tx = -1; }
            if (m_role == 'H' && !m_dir.empty()) {
                unlink(m_pathToClient.c_str());
                unlink(m_pathToHost.c_str());
                rmdir(m_dir.c_str());
                m_dir.clear();
            }
        }

        WriteStatus writeLine(const std::string& line) override {
            if (m_tx == -1) return WriteStatus::Closed;
            std::string data = line + '\n';
            size_t sent = 0;
            while (sent < data.size()) {
                ssize_t n = ::write(m_tx, data.data() + sent, data.size() - sent);
                if (n > 0) { sent += static_cast<size_t>(n); continue; }
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                    pollfd p{ m_tx, POLLOUT, 0 };
                    if (poll(&p, 1, 5000) <= 0) return WriteStatus::Busy;
                    continue;
                }
                if (n < 0 && errno == EPIPE) return WriteStatus::Closed;
                return WriteStatus::Error;
            }
            return WriteStatus::Ok;
        }

        ReadStatus readLine(std::string& out) override {
            if (m_rx == -1) return ReadStatus::Closed;
            char buf[512];
            for (;;) {
                ssize_t n = ::read(m_rx, buf, sizeof buf);
                if (n > 0) m_buf.append(buf, static_cast<size_t>(n));
                else if (n == 0) return ReadStatus::Closed;
                else if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                else return ReadStatus::Error;
            }
            auto pos = m_buf.find('\n');
            if (pos == std::string::npos) return ReadStatus::Nothing;
            out = m_buf.substr(0, pos);
            if (!out.empty() && out.back() == '\r') out.pop_back();
            m_buf.erase(0, pos + 1);
            return ReadStatus::Line;
        }

        int pollFd() const override { return m_rx; }
        std::string lastError() const override { return m_err; }

    private:
        bool openTxWithRetry(int timeoutMs) {
            const char* path = (m_role == 'H') ? m_pathToClient.c_str() : m_pathToHost.c_str();
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            for (;;) {
                m_tx = ::open(path, O_WRONLY | O_NONBLOCK);
                if (m_tx != -1) return true;
                if (errno != ENXIO && errno != ENOENT) {
                    m_err = std::string("open tx: ") + strerror(errno); return false;
                }
                if (std::chrono::steady_clock::now() >= deadline) {
                    m_err = "open tx timeout"; return false;
                }
                usleep(50000);
            }
        }

        int m_rx = -1, m_tx = -1;
        char m_role = 0;
        std::string m_dir, m_pathToClient, m_pathToHost, m_buf, m_err;
    };

}

std::unique_ptr<IpcLink> makeLink() { return std::make_unique<FifoLink>(); }