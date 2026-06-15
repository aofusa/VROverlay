#include "include/LockFreeRingBuffer.h"

#include <cstdio>
#include <string>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

}  // namespace

int test_ring_buffer() {
    int failed = 0;
    vro::LockFreeRingBuffer<int, 4> ring;

    failed += expect(ring.push(1), "push 1");
    failed += expect(ring.push(2), "push 2");
    failed += expect(ring.size() == 2, "size 2");

    int v = 0;
    failed += expect(ring.pop(v) && v == 1, "pop 1");
    failed += expect(ring.pop(v) && v == 2, "pop 2");
    failed += expect(!ring.pop(v), "empty pop");

    for (int i = 0; i < 4; ++i) {
        failed += expect(ring.push(i), "fill ring");
    }
    failed += expect(!ring.push(99), "overflow");

    vro::LockFreeRingBuffer<std::string, 8> sring;
    failed += expect(sring.push("hello"), "string push");
    std::string out;
    failed += expect(sring.pop(out) && out == "hello", "string pop");

    if (failed == 0) {
        std::printf("PASS: ring_buffer\n");
    }
    return failed > 0 ? 1 : 0;
}