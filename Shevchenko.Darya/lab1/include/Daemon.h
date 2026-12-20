#pragma once
#include "Config.h"
#include <string>
#include <csignal>

class Daemon {
public:
    static Daemon& instance();

    // «апуск демона. configPath должен быть абсолютным путем.
    void run(const std::string& configPath);

private:
    Daemon() = default;
    Daemon(const Daemon&) = delete;
    Daemon& operator=(const Daemon&) = delete;

    void daemonize();
    void setupPidFile(const std::string& configDir);
    void cleanup();
    void reloadConfig();

    static void signalHandler(int signum);

    volatile sig_atomic_t m_terminateFlag = 0;
    volatile sig_atomic_t m_reloadFlag = 0;

    Config m_config;
    std::string m_pidFilePath;
};