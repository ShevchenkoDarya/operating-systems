#include "Daemon.h"
#include <iostream>
#include <fstream>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <syslog.h>
#include <cstring>
#include <thread>
#include <filesystem>

namespace fs = std::filesystem;

Daemon& Daemon::instance() {
    static Daemon instance;
    return instance;
}

void Daemon::signalHandler(int signum) {
    if (signum == SIGTERM) {
        instance.m_terminateFlag = 1;
    }
    else if (signum == SIGHUP) {
        instance.m_reloadFlag = 1;
    }
}

void Daemon::setupPidFile(const std::string& configDir) {
    m_pidFilePath = configDir + "/sorter.pid";

    // Проверяем существующий PID
    std::ifstream pidFile(m_pidFilePath);
    if (pidFile.is_open()) {
        pid_t oldPid;
        if (pidFile >> oldPid) {
            std::string commPath = "/proc/" + std::to_string(oldPid) + "/comm";
            std::ifstream commFile(commPath);
            std::string comm;
            if (commFile >> comm && comm == "file_sorter") {
                syslog(LOG_INFO, "Найден работающий экземпляр (PID: %d). Отправка SIGTERM.", oldPid);
                kill(oldPid, SIGTERM);
                // Ждем завершения до 5 секунд
                for (int i = 0; i < 50; ++i) {
                    if (kill(oldPid, 0) != 0 && errno == ESRCH) break;
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                if (kill(oldPid, 0) == 0) {
                    syslog(LOG_WARNING, "Процесс не завершился, отправляем SIGKILL.");
                    kill(oldPid, SIGKILL);
                }
            }
        }
    }

    // Создаем новый PID-файл безопасно (O_NOFOLLOW защищает от симлинков)
    int fd = open(m_pidFilePath.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
    if (fd == -1) {
        syslog(LOG_ERR, "Не удалось создать PID-файл: %s", strerror(errno));
        exit(1);
    }

    std::string pidStr = std::to_string(getpid()) + "\n";
    write(fd, pidStr.c_str(), pidStr.size());
    close(fd);
}

void Daemon::daemonize() {
    pid_t pid = fork();
    if (pid < 0) exit(1);
    if (pid > 0) exit(0); // Родитель завершается

    if (setsid() < 0) exit(1);

    // Второй fork для предотвращения захвата терминала (защита от SIGHUP от ядра)
    pid = fork();
    if (pid < 0) exit(1);
    if (pid > 0) exit(0);

    umask(0);
    if (chdir("/") < 0) exit(1);

    // Перенаправление стандартных дескрипторов
    close(STDIN_FILENO);
    close(STDOUT_FILENO);
    close(STDERR_FILENO);
    open("/dev/null", O_RDONLY);
    open("/dev/null", O_WRONLY);
    open("/dev/null", O_WRONLY);
}

void Daemon::reloadConfig() {
    try {
        m_config = parseConfig(m_pidFilePath.substr(0, m_pidFilePath.find_last_of('/')) + "/daemon.conf");
        syslog(LOG_INFO, "Конфигурация успешно перезагружена.");
    }
    catch (const std::exception& e) {
        syslog(LOG_ERR, "Ошибка перезагрузки конфигурации: %s. Используются старые настройки.", e.what());
    }
}

void Daemon::cleanup() {
    unlink(m_pidFilePath.c_str());
    closelog();
}

void Daemon::run(const std::string& configPath) {
    openlog("file_sorter", LOG_PID | LOG_NDELAY, LOG_DAEMON);
    syslog(LOG_INFO, "Демон запускается...");

    try {
        m_config = parseConfig(configPath);
    }
    catch (const std::exception& e) {
        syslog(LOG_ERR, "Ошибка парсинга конфигурации: %s", e.what());
        closelog();
        exit(1);
    }

    std::string configDir = fs::path(configPath).parent_path().string();
    setupPidFile(configDir);
    daemonize();

    // Регистрация обработчиков сигналов
    struct sigaction sa {};
    sa.sa_handler = signalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; // Без SA_RESTART, чтобы sleep прерывался
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);

    syslog(LOG_INFO, "Демон успешно запущен (PID: %d). Интервал: %lu сек.", getpid(), m_config.interval_sec);

    while (!m_terminateFlag) {
        if (m_reloadFlag) {
            m_reloadFlag = 0;
            reloadConfig();
        }

        FileProcessor::process(m_config);

        // Сон с возможностью прерывания сигналом
        unsigned int remaining = m_config.interval_sec;
        while (remaining > 0 && !m_terminateFlag && !m_reloadFlag) {
            remaining = sleep(remaining);
        }
    }

    syslog(LOG_INFO, "Получен сигнал завершения. Демон останавливается.");
    cleanup();
}