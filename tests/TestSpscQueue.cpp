#include "SpscQueue.hpp"

#include <cassert>
#include <iostream>

void testEmptyQueueReturnsFalse() {
    SpscQueue<int, 4> queue;

    int value = 0;

    assert(!queue.pop(value));
    assert(queue.empty());
}

void testPushThenPop() {
    SpscQueue<int, 4> queue;

    assert(queue.push(10));

    int value = 0;

    assert(queue.pop(value));
    assert(value == 10);
    assert(queue.empty());
}

void testFifoOrder() {
    SpscQueue<int, 4> queue;

    assert(queue.push(1));
    assert(queue.push(2));
    assert(queue.push(3));

    int value = 0;

    assert(queue.pop(value));
    assert(value == 1);

    assert(queue.pop(value));
    assert(value == 2);

    assert(queue.pop(value));
    assert(value == 3);
}

void testFullQueueReturnsFalse() {
    // Capacity 3 means usable capacity is 2.
    SpscQueue<int, 3> queue;

    assert(queue.push(1));
    assert(queue.push(2));
    assert(!queue.push(3));
}

int main() {
    testEmptyQueueReturnsFalse();
    testPushThenPop();
    testFifoOrder();
    testFullQueueReturnsFalse();

    std::cout << "All SPSC queue tests passed.\n";
}