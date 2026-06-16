#include "Config/ConfigManager.h"
#include "OpenVRBridge/HandAttachTransform.h"
#include "OpenVRBridge/TransformMath.h"

#include <cmath>
#include <cstdio>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

bool Near(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int test_transform_math() {
    int failed = 0;

    const auto identity = vro::IdentityTransform();
    const auto translated = vro::TranslationTransform(1.0f, 2.0f, 3.0f);
    const auto round_trip = vro::Multiply34(
        vro::InvertRigidTransform(translated),
        translated);
    failed += expect(Near(round_trip.m[0][3], 0.0f), "invert translation x");
    failed += expect(Near(round_trip.m[1][3], 0.0f), "invert translation y");
    failed += expect(Near(round_trip.m[2][3], 0.0f), "invert translation z");

    auto controller = identity;
    auto overlay = vro::TranslationTransform(0.0f, 1.2f, -1.5f);
    const auto relative = vro::Multiply34(vro::InvertRigidTransform(controller), overlay);
    vro::SetTranslation(controller, 0.25f, 0.0f, 0.0f);
    const auto moved = vro::ComposeGrabTransform(controller, relative);
    failed += expect(Near(moved.m[0][3], 0.25f), "grab translation x");
    failed += expect(Near(moved.m[1][3], 1.2f), "grab translation y");
    failed += expect(Near(moved.m[2][3], -1.5f), "grab translation z");

    controller = identity;
    overlay = identity;
    const auto rotate_relative =
        vro::Multiply34(vro::InvertRigidTransform(controller), overlay);
    controller.m[0][0] = 0.0f;
    controller.m[0][2] = 1.0f;
    controller.m[2][0] = -1.0f;
    controller.m[2][2] = 0.0f;
    const auto rotated = vro::ComposeGrabTransform(controller, rotate_relative);
    failed += expect(Near(rotated.m[0][0], 0.0f), "grab rotation 00");
    failed += expect(Near(rotated.m[0][2], 1.0f), "grab rotation 02");
    failed += expect(Near(rotated.m[2][0], -1.0f), "grab rotation 20");

    auto hmd = identity;
    hmd.m[0][3] = 1.0f;
    hmd.m[1][3] = 1.5f;
    hmd.m[2][3] = 2.0f;
    const auto facing = vro::MakeHmdFacingTransform(hmd, 1.5f);
    failed += expect(Near(facing.m[0][3], 1.0f), "hmd facing x");
    failed += expect(Near(facing.m[1][3], 1.5f), "hmd facing y");
    failed += expect(Near(facing.m[2][3], 0.5f), "hmd facing z");

    const auto left_palm = vro::HandAttachBaseTransform(vro::HandAttachMode::LeftPalm);
    const auto left_hud = vro::MakeLeftWristHudTransform();
    failed += expect(Near(left_palm.m[0][3], 0.05f), "left palm thumb offset");
    failed += expect(Near(left_hud.m[0][3], -0.05f), "left hud dorsal x offset");
    failed += expect(Near(left_hud.m[1][3], left_palm.m[1][3]), "left hud keeps palm y offset");
    failed += expect(Near(left_hud.m[2][3], left_palm.m[2][3]), "left hud keeps palm z offset");
    failed += expect(Near(left_hud.m[2][0], -1.0f), "left hud normal along -x");
    failed += expect(Near(left_hud.m[2][2], 0.0f), "left hud normal not along finger z");

    const auto hud_y_rotated = vro::RotateAroundOverlayLocalY(left_palm, -90.0f);
    failed += expect(Near(hud_y_rotated.m[0][3], left_palm.m[0][3]), "hud y rotation keeps x offset");
    failed += expect(Near(hud_y_rotated.m[1][3], left_palm.m[1][3]), "hud y rotation keeps y offset");
    failed += expect(Near(hud_y_rotated.m[2][3], left_palm.m[2][3]), "hud y rotation keeps z offset");
    failed += expect(Near(hud_y_rotated.m[0][2], -1.0f), "hud y rotation overlay x along -device z");
    failed += expect(Near(hud_y_rotated.m[1][0], 1.0f), "hud y rotation overlay y along device x");
    failed += expect(Near(hud_y_rotated.m[2][1], -1.0f), "hud y rotation overlay z along -device y");

    const auto hud_oriented = vro::RotateAroundOverlayLocalZ(hud_y_rotated, 135.0f);
    failed += expect(Near(hud_oriented.m[0][3], left_palm.m[0][3]), "hud z rotation keeps x offset");
    failed += expect(Near(hud_oriented.m[1][3], left_palm.m[1][3]), "hud z rotation keeps y offset");
    failed += expect(Near(hud_oriented.m[2][3], left_palm.m[2][3]), "hud z rotation keeps z offset");
    failed += expect(Near(hud_oriented.m[0][2], -1.0f), "hud z rotation keeps overlay x");
    failed += expect(Near(hud_oriented.m[1][0], -0.7071068f), "hud z rotation y axis x");
    failed += expect(Near(hud_oriented.m[1][1], -0.7071068f), "hud z rotation y axis y");
    failed += expect(Near(hud_oriented.m[2][0], -0.7071068f), "hud z rotation z axis x");
    failed += expect(Near(hud_oriented.m[2][1], 0.7071068f), "hud z rotation z axis y");

    if (failed == 0) {
        std::printf("PASS: transform_math\n");
    }
    return failed > 0 ? 1 : 0;
}