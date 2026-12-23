#include "locked_stack.hpp"

#include <cerrno>
#include <cstring>
#include <stdexcept>

namespace lab3 {
namespace {

void checkMutex(int error, const char* operation) {
    if (error != 0) {
        throw std::runtime_error(std::string(operation) + ": " + std::strerror(error));
    }
}

class MutexGuard {
 public:
    explicit MutexGuard(pthread_mutex_t& mutex) : mutex_(mutex) {
        checkMutex(pthread_mutex_lock(&mutex_), "pthread_mutex_lock");
    }
    ~MutexGuard() { pthread_mutex_unlock(&mutex_); }

    MutexGuard(const MutexGuard&) = delete;
    MutexGuard& operator=(const MutexGuard&) = delete;

 private:
    pthread_mutex_t& mutex_;
};

}  // namespace

struct LockedStack::Node {
    int value;
    Node* next;
};

LockedStack::LockedStack() {
    checkMutex(pthread_mutex_init(&mutex_, nullptr), "pthread_mutex_init");
}

LockedStack::~LockedStack() {
    Node* node = head_;
    while (node != nullptr) {
        Node* next = node->next;
        delete node;
        node = next;
    }
    pthread_mutex_destroy(&mutex_);
}

void LockedStack::push(int value) {
    Node* node = new Node{value, nullptr};
    {
        MutexGuard guard(mutex_);
        node->next = head_;
        head_ = node;
    }
}

bool LockedStack::pop(int& value) {
    Node* node = nullptr;
    {
        MutexGuard guard(mutex_);
        if (head_ == nullptr) {
            return false;
        }
        node = head_;
        value = node->value;
        head_ = node->next;
    }
    delete node;
    return true;
}

bool LockedStack::empty() const {
    MutexGuard guard(mutex_);
    return head_ == nullptr;
}

}  // namespace lab3