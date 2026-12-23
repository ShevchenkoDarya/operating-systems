#include "locked_stack.hpp"
#include "mcsp_queue.hpp"
#include "runner.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

struct QueueAdapter {
    using Structure = lab3::McspQueue;

    static Structure make(std::size_t items) { return Structure(items + 1); }
    static void write(Structure& queue, int value) {
        if (!queue.enqueue(value)) {
            throw std::runtime_error("очередь заполнена");
        }
    }
    static bool read(Structure& queue, int& value) { return queue.dequeue(value); }
};

struct StackAdapter {
    using Structure = lab3::LockedStack;

    static Structure make(std::size_t) { return Structure{}; }
    static void write(Structure& stack, int value) { stack.push(value); }
    static bool read(Structure& stack, int& value) { return stack.pop(value); }
};

struct Config {
    std::size_t items = 100000;
    std::size_t runs = 3;
    std::size_t threads = 0;
    std::size_t writers = 0;
    std::size_t readers = 0;
    int timeoutSeconds = 15;
};

std::size_t positiveNumber(const std::string& text) {
    std::size_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size() || value == 0) {
        throw std::runtime_error("ожидалось положительное целое число: " + text);
    }
    return value;
}

void printUsage() {
    std::cout << "Использование: ./lab3 [--items N] [--runs K] [--threads T]\n"
                 "                     [--writers W] [--readers R] [--timeout S]\n"
                 "  --items    число элементов (по умолчанию 100000)\n"
                 "  --runs     число повторов для усреднения (по умолчанию 3)\n"
                 "  --threads  бюджет потоков, не больше числа процессоров\n"
                 "  --writers  максимум писателей\n"
                 "  --readers  максимум читателей\n"
                 "  --timeout  тайм-аут сценария в секундах (по умолчанию 15)\n";
}

Config parseArguments(int argc, char** argv) {
    const long processors = sysconf(_SC_NPROCESSORS_ONLN);
    if (processors < 2) {
        throw std::runtime_error("нужно хотя бы два доступных логических процессора");
    }
    Config config;
    config.threads = std::min<std::size_t>(4, static_cast<std::size_t>(processors));

    for (int index = 1; index < argc; ++index) {
        const std::string name = argv[index];
        if (name == "--help" || name == "-h") {
            printUsage();
            std::exit(0);
        }
        if (index + 1 >= argc) {
            throw std::runtime_error("не задано значение параметра " + name);
        }
        const std::string value = argv[++index];
        if (name == "--items") {
            config.items = positiveNumber(value);
        } else if (name == "--runs") {
            config.runs = positiveNumber(value);
        } else if (name == "--threads") {
            config.threads = positiveNumber(value);
        } else if (name == "--writers") {
            config.writers = positiveNumber(value);
        } else if (name == "--readers") {
            config.readers = positiveNumber(value);
        } else if (name == "--timeout") {
            const std::size_t parsed = positiveNumber(value);
            if (parsed > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
                throw std::runtime_error("слишком большой тайм-аут");
            }
            config.timeoutSeconds = static_cast<int>(parsed);
        } else {
            throw std::runtime_error("неизвестный параметр: " + name);
        }
    }

    if (config.items > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("--items должен быть не больше INT_MAX");
    }
    if (config.runs < 2) {
        throw std::runtime_error("для усреднения нужно не меньше двух запусков (--runs)");
    }
    if (config.threads < 2 || config.threads > static_cast<std::size_t>(processors)) {
        throw std::runtime_error("--threads должен быть от 2 до числа процессоров");
    }
    if (config.writers == 0) {
        config.writers = config.threads;
    }
    if (config.readers == 0) {
        config.readers = config.threads;
    }
    if (config.writers > config.threads || config.readers > config.threads) {
        throw std::runtime_error("писателей и читателей не больше --threads");
    }
    return config;
}

std::string threadLabel(std::size_t index, std::size_t writers) {
    if (index < writers) {
        return "W" + std::to_string(index + 1);
    }
    return "R" + std::to_string(index - writers + 1);
}

void compare(const Config& config, std::size_t writers, std::size_t readers) {
    const std::vector<double> queue =
        lab3::measureScenario<QueueAdapter>(config.items, writers, readers, config.runs,
                                            config.timeoutSeconds);
    const std::vector<double> stack =
        lab3::measureScenario<StackAdapter>(config.items, writers, readers, config.runs,
                                            config.timeoutSeconds);
    const char* scenario = writers == 0 ? "чтение" : readers == 0 ? "запись" : "общий";
    for (std::size_t index = 0; index < queue.size(); ++index) {
        std::cout << scenario << '\t' << writers << '\t' << readers << '\t'
                  << threadLabel(index, writers) << '\t' << std::fixed
                  << std::setprecision(3) << queue[index] << '\t' << stack[index] << '\t'
                  << "OK\n";
    }
}

void checkQueue(const Config& config) {
    lab3::runScenario<QueueAdapter>(config.items, 1, 0, config.timeoutSeconds);
    std::cout << "очередь: проверка писателя — PASS\n";

    for (std::size_t readers = 1; readers <= config.readers; ++readers) {
        lab3::runScenario<QueueAdapter>(config.items, 0, readers, config.timeoutSeconds);
    }
    std::cout << "очередь: проверка читателей 1.." << config.readers << " — PASS\n";

    const std::size_t maxReaders =
        std::min(config.readers, config.threads > 1 ? config.threads - 1 : 0);
    for (std::size_t readers = 1; readers <= maxReaders; ++readers) {
        lab3::runScenario<QueueAdapter>(config.items, 1, readers, config.timeoutSeconds);
    }
    std::cout << "очередь: общий тест 1+" << maxReaders << " — PASS\n";
}

void checkStack(const Config& config) {
    const std::size_t maxWriters = std::min(config.writers, config.threads);
    for (std::size_t writers = 1; writers <= maxWriters; ++writers) {
        lab3::runScenario<StackAdapter>(config.items, writers, 0, config.timeoutSeconds);
    }
    std::cout << "стек: проверка писателей 1.." << maxWriters << " — PASS\n";

    for (std::size_t readers = 1; readers <= config.readers; ++readers) {
        lab3::runScenario<StackAdapter>(config.items, 0, readers, config.timeoutSeconds);
    }
    std::cout << "стек: проверка читателей 1.." << config.readers << " — PASS\n";

    std::size_t combinations = 0;
    for (std::size_t writers = 1; writers <= config.writers && writers < config.threads; ++writers) {
        for (std::size_t readers = 1; readers <= config.readers && writers + readers <= config.threads; ++readers) {
            lab3::runScenario<StackAdapter>(config.items, writers, readers,
                                            config.timeoutSeconds);
            ++combinations;
        }
    }
    std::cout << "стек: общие тесты — " << combinations << " комбинаций, PASS\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Config config = parseArguments(argc, argv);
        std::cout << "Элементов: " << config.items << ", повторов: " << config.runs
                  << ", бюджет потоков: " << config.threads << '\n';

        std::cout << "\n== Проверка очереди MCSP ==\n";
        checkQueue(config);
        std::cout << "\n== Проверка стека с блокировкой ==\n";
        checkStack(config);

        std::cout << "\n== Сравнение скорости ==\n";
        std::cout << "Сценарий\tW\tR\tПоток\tОчередь, мкс\tСтек, мкс\tПроверка\n";

        compare(config, 1, 0);
        for (std::size_t readers = 1; readers <= config.readers; ++readers) {
            compare(config, 0, readers);
        }
        const std::size_t maxReaders =
            std::min(config.readers, config.threads > 1 ? config.threads - 1 : 0);
        for (std::size_t readers = 1; readers <= maxReaders; ++readers) {
            compare(config, 1, readers);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}