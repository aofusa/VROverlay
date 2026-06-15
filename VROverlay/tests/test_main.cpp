#include <cstdio>

extern int test_ring_buffer();
extern int test_config();
extern int test_clock_battery();
extern int test_simd_formatter();
extern int test_thread_affinity();

int main() {
    int failed = 0;
    failed += test_ring_buffer();
    failed += test_config();
    failed += test_clock_battery();
    failed += test_simd_formatter();
    failed += test_thread_affinity();

    if (failed == 0) {
        std::printf("All tests passed.\n");
        return 0;
    }
    std::printf("%d test(s) failed.\n", failed);
    return 1;
}