#pragma once

#include <pthread.h>

namespace lab3 {

class LockedStack {
 public:
    LockedStack();
    ~LockedStack();

    LockedStack(const LockedStack&) = delete;
    LockedStack& operator=(const LockedStack&) = delete;

    void push(int value);
    bool pop(int& value);
    bool empty() const;

 private:
    struct Node;

    Node* head_ = nullptr;
    mutable pthread_mutex_t mutex_{};
};

}  // namespace lab3