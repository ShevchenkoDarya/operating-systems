#include "locked_stack.hpp"
#include "mcsp_queue.hpp"

#include <iostream>
#include <stdexcept>

namespace {

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void testQueue() {
    lab3::McspQueue queue(1024);
    check(queue.empty(), "новая очередь должна быть пустой");

    int value = -1;
    check(!queue.dequeue(value), "извлечение из пустой очереди");
    check(value == -1, "неуспешное извлечение изменило значение");

    queue.enqueue(10);
    queue.enqueue(20);
    queue.enqueue(30);
    check(!queue.empty(), "очередь не должна быть пустой");

    check(queue.dequeue(value) && value == 10, "нарушен порядок FIFO");
    check(queue.dequeue(value) && value == 20, "нарушен порядок FIFO");
    check(queue.dequeue(value) && value == 30, "нарушен порядок FIFO");
    check(queue.empty(), "очередь должна быть пустой");

    for (int item = 0; item < 1000; ++item) {
        queue.enqueue(item);
    }
    for (int item = 0; item < 1000; ++item) {
        check(queue.dequeue(value) && value == item, "потерян элемент очереди");
    }
    check(queue.empty(), "очередь должна быть пустой после чтения");

    for (int item = 0; item < 100; ++item) {
        queue.enqueue(item);
    }

    lab3::McspQueue small(2);
    check(small.enqueue(1), "не удалось заполнить очередь");
    check(small.enqueue(2), "не удалось заполнить очередь");
    check(!small.enqueue(3), "переполненная очередь приняла элемент");
    check(small.dequeue(value) && value == 1, "нарушен порядок при переполнении");
    check(small.enqueue(3), "очередь не приняла элемент после освобождения слота");
    check(small.dequeue(value) && value == 2, "потерян элемент очереди");
    check(small.dequeue(value) && value == 3, "потерян элемент очереди");

    std::cout << "очередь: модульные проверки — PASS\n";
}

void testStack() {
    lab3::LockedStack stack;
    check(stack.empty(), "новый стек должен быть пустым");

    int value = -1;
    check(!stack.pop(value), "извлечение из пустого стека");
    check(value == -1, "неуспешное извлечение изменило значение");

    stack.push(10);
    stack.push(20);
    stack.push(30);
    check(!stack.empty(), "стек не должен быть пустым");

    check(stack.pop(value) && value == 30, "нарушен порядок LIFO");
    check(stack.pop(value) && value == 20, "нарушен порядок LIFO");
    check(stack.pop(value) && value == 10, "нарушен порядок LIFO");
    check(stack.empty(), "стек должен быть пустым");

    for (int item = 0; item < 1000; ++item) {
        stack.push(item);
    }
    for (int item = 999; item >= 0; --item) {
        check(stack.pop(value) && value == item, "потерян элемент стека");
    }
    check(stack.empty(), "стек должен быть пустым после чтения");

    for (int item = 0; item < 100; ++item) {
        stack.push(item);
    }
    std::cout << "стек: модульные проверки — PASS\n";
}

}  // namespace

int main() {
    try {
        testQueue();
        testStack();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}