#pragma once

#include <pthread.h>

#include <chrono>
#include <cstddef>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace lab3 {

using Clock = std::chrono::steady_clock;

class StartGate {
 public:
    explicit StartGate(std::size_t target) : target_(target) {
        check(pthread_mutex_init(&mutex_, nullptr), "pthread_mutex_init");
        const int error = pthread_cond_init(&condition_, nullptr);
        if (error != 0) {
            pthread_mutex_destroy(&mutex_);
            check(error, "pthread_cond_init");
        }
    }

    ~StartGate() {
        pthread_cond_destroy(&condition_);
        pthread_mutex_destroy(&mutex_);
    }

    StartGate(const StartGate&) = delete;
    StartGate& operator=(const StartGate&) = delete;

    bool wait() {
        check(pthread_mutex_lock(&mutex_), "pthread_mutex_lock");
        ++waiting_;
        if (waiting_ == target_) {
            open_ = true;
            check(pthread_cond_broadcast(&condition_), "pthread_cond_broadcast");
        }
        while (!open_ && !cancelled_) {
            const int error = pthread_cond_wait(&condition_, &mutex_);
            if (error != 0) {
                pthread_mutex_unlock(&mutex_);
                check(error, "pthread_cond_wait");
            }
        }
        const bool started = open_;
        check(pthread_mutex_unlock(&mutex_), "pthread_mutex_unlock");
        return started;
    }

    void release() {
        check(pthread_mutex_lock(&mutex_), "pthread_mutex_lock");
        open_ = true;
        check(pthread_cond_broadcast(&condition_), "pthread_cond_broadcast");
        check(pthread_mutex_unlock(&mutex_), "pthread_mutex_unlock");
    }

    void cancel() {
        check(pthread_mutex_lock(&mutex_), "pthread_mutex_lock");
        cancelled_ = true;
        check(pthread_cond_broadcast(&condition_), "pthread_cond_broadcast");
        check(pthread_mutex_unlock(&mutex_), "pthread_mutex_unlock");
    }

 private:
    static void check(int error, const char* operation) {
        if (error != 0) {
            throw std::runtime_error(std::string(operation) + ": " + std::strerror(error));
        }
    }

    pthread_mutex_t mutex_{};
    pthread_cond_t condition_{};
    std::size_t target_ = 0;
    std::size_t waiting_ = 0;
    bool open_ = false;
    bool cancelled_ = false;
};

struct Progress {
    bool cancelled = false;
    Clock::time_point deadline;

    void check() const {
        if (__atomic_load_n(&cancelled, __ATOMIC_ACQUIRE)) {
            throw std::runtime_error("рабочий поток отменён");
        }
        if (Clock::now() >= deadline) {
            throw std::runtime_error("сценарий превысил тайм-аут");
        }
    }
};

namespace detail {

struct Worker {
    StartGate* gate = nullptr;
    Progress* progress = nullptr;
    std::function<void()> body;
    std::string error;
};

inline void* workerEntry(void* pointer) {
    auto& worker = *static_cast<Worker*>(pointer);
    try {
        if (worker.gate->wait()) {
            worker.progress->check();
            worker.body();
        }
    } catch (const std::exception& error) {
        worker.error = error.what();
        __atomic_store_n(&worker.progress->cancelled, true, __ATOMIC_RELEASE);
    } catch (...) {
        worker.error = "неизвестная ошибка";
        __atomic_store_n(&worker.progress->cancelled, true, __ATOMIC_RELEASE);
    }
    return nullptr;
}

inline void yieldThread() {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    pthread_yield();
#pragma GCC diagnostic pop
}

inline void recordValue(std::vector<unsigned>& seen, int value) {
    if (value < 0 || static_cast<std::size_t>(value) >= seen.size()) {
        throw std::runtime_error("прочитано значение вне исходного набора");
    }
    if (__atomic_fetch_add(&seen[static_cast<std::size_t>(value)], 1U, __ATOMIC_ACQ_REL) != 0) {
        throw std::runtime_error("значение прочитано повторно");
    }
}

inline void verifySeen(const std::vector<unsigned>& seen) {
    for (unsigned count : seen) {
        if (count != 1) {
            throw std::runtime_error("обнаружено потерянное значение");
        }
    }
}

}  // namespace detail

inline void runParallel(std::vector<std::function<void()>>& functions, Progress& progress,
                        int timeoutSeconds) {
    if (functions.empty()) {
        return;
    }

    StartGate gate(functions.size());
    progress.cancelled = false;
    progress.deadline = Clock::now() + std::chrono::seconds(timeoutSeconds);

    std::vector<detail::Worker> workers;
    workers.reserve(functions.size());
    for (auto& function : functions) {
        workers.push_back(detail::Worker{&gate, &progress, std::move(function), {}});
    }

    std::vector<pthread_t> threads(workers.size());
    std::size_t created = 0;
    int createError = 0;
    for (; created < threads.size(); ++created) {
        createError = pthread_create(&threads[created], nullptr, detail::workerEntry,
                                     &workers[created]);
        if (createError != 0) {
            __atomic_store_n(&progress.cancelled, true, __ATOMIC_RELEASE);
            gate.cancel();
            break;
        }
    }
    if (createError == 0) {
        gate.release();
    }

    for (std::size_t index = 0; index < created; ++index) {
        pthread_join(threads[index], nullptr);
    }
    if (createError != 0) {
        throw std::runtime_error(std::string("pthread_create: ") + std::strerror(createError));
    }
    for (const auto& worker : workers) {
        if (!worker.error.empty()) {
            throw std::runtime_error(worker.error);
        }
    }
}

template <typename Adapter>
std::vector<double> runScenario(std::size_t items, std::size_t writers, std::size_t readers,
                                int timeoutSeconds) {
    auto structure = Adapter::make(items);

    if (writers == 0) {
        for (std::size_t value = 0; value < items; ++value) {
            Adapter::write(structure, static_cast<int>(value));
        }
    }

    std::vector<unsigned> seen(items, 0);
    std::vector<double> elapsed(writers + readers, 0.0);
    std::size_t finishedWriters = 0;
    Progress progress;
    std::vector<std::function<void()>> tasks;

    for (std::size_t id = 0; id < writers; ++id) {
        tasks.emplace_back([&, id] {
            const auto start = Clock::now();
            for (std::size_t value = id; value < items; value += writers) {
                progress.check();
                Adapter::write(structure, static_cast<int>(value));
            }
            elapsed[id] = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
            __atomic_add_fetch(&finishedWriters, std::size_t{1}, __ATOMIC_ACQ_REL);
        });
    }

    for (std::size_t id = 0; id < readers; ++id) {
        tasks.emplace_back([&, id] {
            const auto start = Clock::now();
            const std::size_t quota = items / readers + (id < items % readers ? 1 : 0);
            auto nextYield = Clock::now();
            for (std::size_t read = 0; read < quota;) {
                progress.check();
                int value = 0;
                if (Adapter::read(structure, value)) {
                    detail::recordValue(seen, value);
                    ++read;
                    nextYield = Clock::now();
                    continue;
                }
                if (writers == 0) {
                    throw std::runtime_error("структура опустела до завершения чтения");
                }
                if (__atomic_load_n(&finishedWriters, __ATOMIC_ACQUIRE) == writers &&
                    structure.empty()) {
                    throw std::runtime_error("структура опустела до завершения чтения");
                }
                if (Clock::now() - nextYield >= std::chrono::seconds(1)) {
                    detail::yieldThread();
                    nextYield = Clock::now();
                }
            }
            elapsed[writers + id] =
                std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        });
    }

    runParallel(tasks, progress, timeoutSeconds);

    if (readers == 0) {
        int value = 0;
        while (Adapter::read(structure, value)) {
            detail::recordValue(seen, value);
        }
    }
    if (!structure.empty()) {
        throw std::runtime_error("после чтения структура не пуста");
    }
    detail::verifySeen(seen);
    return elapsed;
}

template <typename Adapter>
std::vector<double> measureScenario(std::size_t items, std::size_t writers,
                                    std::size_t readers, std::size_t runs,
                                    int timeoutSeconds) {
    std::vector<double> total(writers + readers, 0.0);
    for (std::size_t run = 0; run < runs; ++run) {
        const std::vector<double> elapsed =
            runScenario<Adapter>(items, writers, readers, timeoutSeconds);
        for (std::size_t index = 0; index < total.size(); ++index) {
            total[index] += elapsed[index] / static_cast<double>(runs);
        }
    }
    return total;
}

}  // namespace lab3