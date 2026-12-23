#include "mcsp_queue.hpp"

#include <limits>
#include <stdexcept>

namespace lab3 {

McspQueue::McspQueue(std::size_t capacity)
    : values_(capacity), completed_(capacity, std::numeric_limits<std::size_t>::max()) {
    if (capacity == 0) {
        throw std::invalid_argument("емкость очереди должна быть положительной");
    }
}

bool McspQueue::enqueue(int value) {
    const std::size_t tail = __atomic_load_n(&tail_, __ATOMIC_RELAXED);
    if (tail >= values_.size()) {
        const std::size_t previousIndex = tail - values_.size();
        if (__atomic_load_n(&completed_[tail % values_.size()], __ATOMIC_ACQUIRE) !=
            previousIndex) {
            return false;
        }
    }

    values_[tail % values_.size()] = value;
    __atomic_store_n(&tail_, tail + 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&available_, 1, __ATOMIC_RELEASE);
    return true;
}

bool McspQueue::dequeue(int& value) {
    const std::int64_t tokens = __atomic_fetch_sub(&available_, 1, __ATOMIC_ACQ_REL);
    if (tokens <= 0) {
        __atomic_fetch_add(&available_, 1, __ATOMIC_RELEASE);
        return false;
    }

    const std::size_t index = __atomic_fetch_add(&head_, 1, __ATOMIC_ACQ_REL);
    value = values_[index % values_.size()];
    __atomic_store_n(&completed_[index % values_.size()], index, __ATOMIC_RELEASE);
    __atomic_add_fetch(&consumed_, 1, __ATOMIC_RELEASE);
    return true;
}

bool McspQueue::empty() const {
    const std::size_t consumed = __atomic_load_n(&consumed_, __ATOMIC_ACQUIRE);
    const std::size_t tail = __atomic_load_n(&tail_, __ATOMIC_ACQUIRE);
    return consumed == tail;
}

}  // namespace lab3