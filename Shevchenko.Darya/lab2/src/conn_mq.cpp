#include "ipc_link.h"
#include <chrono>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <mqueue.h>
#include <string>
#include <unistd.h>

namespace {

    constexpr size_t kMsgSize = 4096;
    constexpr unsigned kMaxMsgs = 10;

    class MqLink : public IpcLink {
    public:
        ~MqLink() override { close(); }

        bool open(char role, int timeoutMs) override {
            m_role = role;
            if (role == 'H') {
                m_nameUp = "/lab2_chat_up_" + std::to_string(getpid());
                m_nameDown = "/lab2_chat_down_" + std::to_string(getpid());
                mq_attr attr{};
                attr.mq_maxmsg = static_cast<long>(kMaxMsgs);
                attr.mq_msgsize = static_cast<long>(kMsgSize);
                mq_unlink(m_nameUp.c_str());
                mq_unlink(m_nameDown.c_str());
                m_rx = mq_open(m_nameUp.c_str(), O_RDONLY | O_CREAT | O_NONBLOCK, 0600, &attr);
                if (m_rx == (mqd_t)-1) { m_err = std::string("mq_open up: ") + strerror(errno); return false; }
                m_tx = mq_open(m_nameDown.c_str(), O_WRONLY | O_CREAT | O_NONBLOCK, 0600, &attr);
                if (m_tx == (mqd_t)-1) { m_err = std::string("mq_open down: ") + strerror(errno); return false; }
                return true;
            }
            // Клиент: ждёт, пока хост создаст очереди
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            m_nameUp = "/lab2_chat_up_" + std::to_string(getppid());
            m_nameDown = "/lab2_chat_down_" + std::to_string(getppid());
            for (;;) {
                m_rx = mq_open(m_nameDown.c_str(), O_RDONLY | O_NONBLOCK);
                if (m_rx != (mqd_t)-1) {
                    m_tx = mq_open(m_nameUp.c_str(), O_WRONLY | O_NONBLOCK);
                    if (m_tx != (mqd_t)-1) return true;
                    mq_close(m_rx); m_rx = (mqd_t)-1;
                }
                if (std::chrono::steady_clock::now() >= deadline) {
                    m_err = "mq_open timeout";
                    return false;
                }
                usleep(50000);
            }
        }

        void close() override {
            if (m_rx != (mqd_t)-1) { mq_close(m_rx); m_rx = (mqd_t)-1; }
            if (m_tx != (mqd_t)-1) { mq_close(m_tx); m_tx = (mqd_t)-1; }
            if (m_role == 'H') {
                if (!m_nameUp.empty())   mq_unlink(m_nameUp.c_str());
                if (!m_nameDown.empty()) mq_unlink(m_nameDown.c_str());
            }
        }

        WriteStatus writeLine(const std::string& line) override {
            if (m_tx == (mqd_t)-1) return WriteStatus::Closed;
            if (line.size() >= kMsgSize) return WriteStatus::Error;
            if (mq_send(m_tx, line.c_str(), line.size(), 0) == 0) return WriteStatus::Ok;
            return errno == EAGAIN ? WriteStatus::Busy : WriteStatus::Error;
        }

        ReadStatus readLine(std::string& out) override {
            if (m_rx == (mqd_t)-1) return ReadStatus::Closed;
            char buf[kMsgSize];
            ssize_t n = mq_receive(m_rx, buf, sizeof buf, nullptr);
            if (n < 0) return errno == EAGAIN ? ReadStatus::Nothing : ReadStatus::Error;
            out.assign(buf, static_cast<size_t>(n));
            while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
            return ReadStatus::Line;
        }

        int pollFd() const override { return m_rx != (mqd_t)-1 ? static_cast<int>(m_rx) : -1; }
        std::string lastError() const override { return m_err; }

    private:
        mqd_t m_rx = (mqd_t)-1, m_tx = (mqd_t)-1;
        char m_role = 0;
        std::string m_nameUp, m_nameDown, m_err;
    };

}

std::unique_ptr<IpcLink> makeLink() { return std::make_unique<MqLink>(); }
