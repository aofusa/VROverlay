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
extern int test_overlay_attach();
extern int test_transform_math();
extern int test_overlay_pointer_draw();
extern int test_overlay_pointer_stamp();
extern int test_overlay_controller();
extern int test_overlay_placement();
extern int test_overlay_input();
extern int test_wrist_hud_layout();
extern int test_wrist_hud_font();
extern int test_hud_pointer_interaction();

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
    failed += test_overlay_attach();
    failed += test_transform_math();
    failed += test_overlay_pointer_draw();
    failed += test_overlay_pointer_stamp();
    failed += test_overlay_controller();
    failed += test_overlay_placement();
    failed += test_overlay_input();
    failed += test_wrist_hud_layout();
    failed += test_wrist_hud_font();
    failed += test_hud_pointer_interaction();

    if (failed == 0) {
        std::printf("All tests passed.\n");
        return 0;
    }
    std::printf("%d test(s) failed.\n", failed);
    return 1;
}