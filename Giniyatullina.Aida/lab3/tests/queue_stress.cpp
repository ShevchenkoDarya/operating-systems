#include "mcsp_queue.hpp"
#include "runner.hpp"

#include <chrono>
#include <cstddef>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void stress(std::size_t items, std::size_t readers, std::size_t capacity) {
    lab3::McspQueue queue(capacity);
    std::vector<unsigned> seen(items, 0);
    std::size_t finishedWriters = 0;
    lab3::Progress progress;
    std::vector<std::function<void()>> tasks;

    tasks.emplace_back([&] {
        for (std::size_t value = 0; value < items; ++value) {
            while (!queue.enqueue(static_cast<int>(value))) {
                progress.check();
                lab3::detail::yieldThread();
            }
        }
        __atomic_add_fetch(&finishedWriters, std::size_t{1}, __ATOMIC_RELEASE);
    });

    for (std::size_t id = 0; id < readers; ++id) {
        tasks.emplace_back([&, id] {
            const std::size_t quota = items / readers + (id < items % readers ? 1 : 0);
            auto nextYield = lab3::Clock::now();
            for (std::size_t read = 0; read < quota;) {
                progress.check();
                int value = 0;
                if (queue.dequeue(value)) {
                    lab3::detail::recordValue(seen, value);
                    ++read;
                    nextYield = lab3::Clock::now();
                    continue;
                }
                if (__atomic_load_n(&finishedWriters, __ATOMIC_ACQUIRE) == 1 &&
                    queue.empty()) {
                    throw std::runtime_error("очередь опустела до завершения чтения");
                }
                if (lab3::Clock::now() - nextYield >= std::chrono::seconds(1)) {
                    lab3::detail::yieldThread();
                    nextYield = lab3::Clock::now();
                }
            }
        });
    }

    lab3::runParallel(tasks, progress, 30);
    if (!queue.empty()) {
        throw std::runtime_error("после чтения очередь не пуста");
    }
    lab3::detail::verifySeen(seen);
}

}  // namespace

int main() {
    try {
        stress(5000, 4, 4);
        stress(2000, 2, 1);
        stress(3000, 3, 2);
        stress(1000, 4, 8);
        std::cout << "очередь: стресс с переиспользованием слотов — PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}