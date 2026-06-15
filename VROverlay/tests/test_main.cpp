#include <cstdio>

extern int test_ring_buffer();
extern int test_config();
extern int test_clock_battery();
extern int test_simd_formatter();
extern int test_thread_affinity();
extern int test_default_config();
extern int test_embedded_shaders();
extern int test_transparency_processor();
extern int test_cpu_features();

int main() {
    int failed = 0;
    failed += test_ring_buffer();
    failed += test_config();
    failed += test_default_config();
    failed += test_clock_battery();
    failed += test_simd_formatter();
    failed += test_thread_affinity();
    failed += test_cpu_features();
    failed += test_embedded_shaders();
    failed += test_transparency_processor();

    if (failed == 0) {
        std::printf("All tests passed.\n");
        return 0;
    }
    std::printf("%d test(s) failed.\n", failed);
    return 1;
}