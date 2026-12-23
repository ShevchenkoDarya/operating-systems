#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace lab3 {

class McspQueue {
 public:
    explicit McspQueue(std::size_t capacity = 65536);
    ~McspQueue() = default;

    McspQueue(const McspQueue&) = delete;
    McspQueue& operator=(const McspQueue&) = delete;

    bool enqueue(int value);
    bool dequeue(int& value);
    bool empty() const;

 private:
    std::vector<int> values_;
    std::vector<std::size_t> completed_;

    alignas(64) std::size_t head_ = 0;
    alignas(64) std::size_t tail_ = 0;
    std::size_t consumed_ = 0;
    alignas(64) std::int64_t available_ = 0;
};

}  // namespace lab3