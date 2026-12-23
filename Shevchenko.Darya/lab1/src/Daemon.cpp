#include "Daemon.h"
#include <iostream>
#include <fstream>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/file.h>      // flock
#include <syslog.h>
#include <cstring>
#include <cerrno>
#include <thread>
#include <filesystem>
#include <stdexcept>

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

// ============================================================================
// Вспомогательные функции для acquireInstanceLock
// ============================================================================

// Читает PID из файла. Возвращает 0, если файл отсутствует или нечитаем.
static pid_t readPidFile(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return 0;
    pid_t pid = 0;
    if (!(f >> pid)) return 0;
    return pid;
}

// Проверяет, что процесс с данным PID — наш демон file_sorter.
// Использует /proc/<pid>/comm, чтобы избежать ошибок при переиспользовании PID.
static bool isFileSorterProcess(pid_t pid) {
    if (pid <= 0) return false;
    std::string commPath = "/proc/" + std::to_string(pid) + "/comm";
    std::ifstream cf(commPath);
    std::string comm;
    return (cf >> comm) && comm == "file_sorter";
}

// Завершает процесс по PID: SIGTERM, ожидание до 5 секунд, затем SIGKILL.
static void terminateProcess(pid_t pid) {
    if (pid <= 0) return;
    if (pid == getpid()) return; // не убиваем сами себя

    // Уже мёртв?
    if (kill(pid, 0) == -1 && errno == ESRCH) return;

    syslog(LOG_INFO, "Отправка SIGTERM процессу PID=%d", pid);
    kill(pid, SIGTERM);

    // Ждём до 5 секунд
    for (int i = 0; i < 50; ++i) {
        if (kill(pid, 0) == -1 && errno == ESRCH) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    if (kill(pid, 0) == 0) {
        syslog(LOG_WARNING, "Процесс PID=%d не завершился, отправка SIGKILL", pid);
        kill(pid, SIGKILL);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}

// ============================================================================
// Захват эксклюзивной блокировки экземпляра
// ============================================================================
//
// Использует flock(LOCK_EX|LOCK_NB) на файле sorter.lock. Блокировка
// удерживается через m_lockFd на всё время жизни демона и наследуется
// через fork(), поэтому демон-внук сохраняет её после выхода родителя.
//
// Это устраняет гонку, которая была в старой версии: два одновременных
// перезапуска могли оба удалить PID-файл друг друга и запуститься
// параллельно, оставляя «осиротевший» экземпляр, не отражённый в PID-файле.
//
// Логика:
//  1. Пытаемся взять flock. Успех => мы единственный экземпляр. Проверяем
//     PID-файл на случай миграции со старой версии (без flock) и удаляем
//     устаревший PID-файл.
//  2. flock занят => читаем PID из PID-файла, шлём SIGTERM (если это
//     действительно file_sorter), ждём и повторяем попытку.
//  3. Таймаут 5 секунд => ошибка запуска.
//
void Daemon::acquireInstanceLock(const std::string& configDir) {
    const std::string lockPath = configDir + "/sorter.lock";
    m_pidFilePath = configDir + "/sorter.pid";

    constexpr int MAX_WAIT_MS = 5000;
    int waited = 0;

    while (true) {
        int fd = open(lockPath.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW, 0644);
        if (fd < 0) {
            throw std::runtime_error("Не удалось открыть lock-файл: " +
                                     std::string(strerror(errno)));
        }

        if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
            // Мы получили эксклюзивную блокировку — мы единственный экземпляр.

            // На случай миграции со старой версии (без flock): если в PID-файле
            // живой file_sorter — он не держит flock, но продолжает работать.
            // Завершаем его, чтобы не допустить параллельной работы.
            pid_t oldPid = readPidFile(m_pidFilePath);
            if (oldPid > 0 && oldPid != getpid() && isFileSorterProcess(oldPid)) {
                syslog(LOG_INFO,
                       "Найден работающий экземпляр старой версии (PID: %d). Отправка SIGTERM.",
                       oldPid);
                terminateProcess(oldPid);
            }

            // Убеждаемся, что lock-fd не пересекается с stdio (0/1/2).
            // Иначе daemonize() через dup2(/dev/null, 0) мог бы закрыть наш fd
            // и освободить блокировку.
            if (fd <= STDERR_FILENO) {
                int newFd = fcntl(fd, F_DUPFD, STDERR_FILENO + 1);
                if (newFd >= 0) {
                    close(fd);
                    fd = newFd;
                }
            }
            m_lockFd = fd;

            // Чистим PID-файл (от убитого/упавшего предыдущего экземпляра).
            // createPidFile() запишет сюда наш PID уже после daemonize().
            std::error_code ec;
            fs::remove(m_pidFilePath, ec);
            return;
        }

        // Блокировку держит кто-то живой.
        close(fd);

        // Пытаемся завершить держателя блокировки через PID-файл.
        pid_t oldPid = readPidFile(m_pidFilePath);
        if (oldPid > 0 && isFileSorterProcess(oldPid)) {
            terminateProcess(oldPid);
        }
        else if (oldPid > 0) {
            // PID-файл указывает на не-file_sorter (PID переиспользован) — чистим
            std::error_code ec;
            fs::remove(m_pidFilePath, ec);
        }
        // Если PID-файла нет — другой инстанс ещё в процессе инициализации
        // (между flock и createPidFile). Просто ждём и повторяем.

        if (waited >= MAX_WAIT_MS) {
            throw std::runtime_error(
                "Не удалось получить блокировку: другой экземпляр не завершился за " +
                std::to_string(MAX_WAIT_MS) + " мс");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        waited += 100;
    }
}

// ============================================================================
// Создание PID-файла
// ============================================================================
// Эксклюзивность обеспечена flock в acquireInstanceLock, поэтому здесь
// O_EXCL не нужен — используем O_TRUNC для перезаписи на всякий случай.
void Daemon::createPidFile(const std::string& /*configDir*/) {
    int fd = open(m_pidFilePath.c_str(),
                  O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644);
    if (fd == -1) {
        syslog(LOG_ERR, "Не удалось создать PID-файл: %s", strerror(errno));
        throw std::runtime_error("Не удалось создать PID-файл: " + std::string(strerror(errno)));
    }

    std::string pidStr = std::to_string(getpid()) + "\n";
    ssize_t written = write(fd, pidStr.c_str(), pidStr.size());
    (void)written;
    close(fd);
}

void Daemon::daemonize() {
    pid_t pid = fork();
    if (pid < 0) throw std::runtime_error("fork() failed");
    if (pid > 0) _exit(0); // Родитель завершается

    if (setsid() < 0) throw std::runtime_error("setsid() failed");

    // Второй fork для предотвращения захвата терминала
    pid = fork();
    if (pid < 0) throw std::runtime_error("fork() failed");
    if (pid > 0) _exit(0);

    umask(0);
    if (chdir("/") < 0) throw std::runtime_error("chdir() failed");

    // Перенаправление стандартных дескрипторов через dup2
    int fd = open("/dev/null", O_RDWR);
    if (fd >= 0) {
        dup2(fd, STDIN_FILENO);
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if (fd > STDERR_FILENO) close(fd);
    }
}

void Daemon::reloadConfig() {
    try {
        m_config = parseConfig(m_configPath);
        syslog(LOG_INFO, "Конфигурация успешно перезагружена.");
    }
    catch (const std::exception& e) {
        syslog(LOG_ERR, "Ошибка перезагрузки конфигурации: %s. Используются старые настройки.", e.what());
    }
}

void Daemon::cleanup() {
    // ВАЖЕН ПОРЯДОК: сначала удаляем PID-файл, потом освобождаем flock.
    // Если сделать наоборот, между close(lock) и unlink(pid) новый экземпляр
    // успеет взять flock, создать свой PID-файл, а затем мы его удалим.
    unlink(m_pidFilePath.c_str());
    if (m_lockFd >= 0) {
        close(m_lockFd);
        m_lockFd = -1;
    }
    closelog();
}

void Daemon::run(const std::string& configPath) {
    openlog("file_sorter", LOG_PID | LOG_NDELAY, LOG_DAEMON);
    syslog(LOG_INFO, "Демон запускается...");

    m_configPath = configPath;

    try {
        m_config = parseConfig(configPath);
    }
    catch (const std::exception& e) {
        syslog(LOG_ERR, "Ошибка парсинга конфигурации: %s", e.what());
        closelog();
        throw; // пробрасываем в main()
    }

    std::string configDir = fs::path(configPath).parent_path().string();
    if (configDir.empty()) configDir = ".";

    // 1. Захватить эксклюзивную блокировку (при необходимости — завершить старый экземпляр)
    acquireInstanceLock(configDir);

    // 2. Демонизироваться. flock наследуется через fork и остаётся на демоне-внуке.
    daemonize();

    // 3. Создать PID-файл с корректным PID демона
    createPidFile(configDir);

    // Регистрация обработчиков сигналов
    struct sigaction sa {};
    sa.sa_handler = signalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; // Без SA_RESTART, чтобы sleep прерывался
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);

    syslog(LOG_INFO, "Демон успешно запущен (PID: %d). Интервал: %lu сек.",
           getpid(), (unsigned long)m_config.interval_sec);

    while (!m_terminateFlag) {
        if (m_reloadFlag) {
            m_reloadFlag = 0;
            reloadConfig();
        }

        FileProcessor::process(m_config);

        // Сон с возможностью прерывания сигналом
        unsigned int remaining = (unsigned int)m_config.interval_sec;
        while (remaining > 0 && !m_terminateFlag && !m_reloadFlag) {
            remaining = sleep(remaining);
        }
    }

    syslog(LOG_INFO, "Получен сигнал завершения. Демон останавливается.");
    cleanup();
}
