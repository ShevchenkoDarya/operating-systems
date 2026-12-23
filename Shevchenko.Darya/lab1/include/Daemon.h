#pragma once
#include "Config.h"
#include <string>
#include <csignal>
#include <sys/types.h>

class Daemon {
public:
    static Daemon& instance();

    // Запуск демона. configPath должен быть абсолютным путём.
    void run(const std::string& configPath);

private:
    Daemon() = default;
    Daemon(const Daemon&) = delete;
    Daemon& operator=(const Daemon&) = delete;

    void daemonize();
    // Захватывает эксклюзивную блокировку flock на sorter.lock.
    // Пока демон жив — блокировка удерживается, что исключает
    // одновременную работу двух экземпляров. При необходимости
    // завершает старый экземпляр (миграция с версии без flock).
    void acquireInstanceLock(const std::string& configDir);
    void createPidFile(const std::string& configDir);
    void cleanup();
    void reloadConfig();

    static void signalHandler(int signum);

    volatile sig_atomic_t m_terminateFlag = 0;
    volatile sig_atomic_t m_reloadFlag = 0;

    // fd lock-файла, удерживаемый на всё время жизни демона.
    // flock наследуется через fork() и остаётся на демоне-внуке.
    int m_lockFd = -1;

    std::string m_configPath;   // абсолютный путь к конфигу (для SIGHUP)
    Config m_config;
    std::string m_pidFilePath;
};
