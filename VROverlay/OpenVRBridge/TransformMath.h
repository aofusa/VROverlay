#pragma once

#include <cmath>
#include <openvr.h>

namespace vro {

[[nodiscard]] inline vr::HmdMatrix34_t IdentityTransform() noexcept {
    vr::HmdMatrix34_t matrix{};
    matrix.m[0][0] = 1.0f;
    matrix.m[1][1] = 1.0f;
    matrix.m[2][2] = 1.0f;
    return matrix;
}

inline void SetTranslation(vr::HmdMatrix34_t& matrix, float x, float y, float z) noexcept {
    matrix.m[0][3] = x;
    matrix.m[1][3] = y;
    matrix.m[2][3] = z;
}

inline void ExtractTranslation(
    const vr::HmdMatrix34_t& matrix,
    float& x,
    float& y,
    float& z) noexcept {
    x = matrix.m[0][3];
    y = matrix.m[1][3];
    z = matrix.m[2][3];
}

[[nodiscard]] inline vr::HmdMatrix34_t TranslationTransform(float x, float y, float z) noexcept {
    auto matrix = IdentityTransform();
    SetTranslation(matrix, x, y, z);
    return matrix;
}

[[nodiscard]] inline vr::HmdMatrix34_t Multiply34(
    const vr::HmdMatrix34_t& a,
    const vr::HmdMatrix34_t& b) noexcept {
    vr::HmdMatrix34_t out{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            out.m[i][j] =
                a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
        }
        out.m[i][3] =
            a.m[i][0] * b.m[0][3] + a.m[i][1] * b.m[1][3] + a.m[i][2] * b.m[2][3] + a.m[i][3];
    }
    return out;
}

[[nodiscard]] inline vr::HmdMatrix34_t InvertRigidTransform(const vr::HmdMatrix34_t& matrix) noexcept {
    vr::HmdMatrix34_t inverse{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            inverse.m[i][j] = matrix.m[j][i];
        }
    }
    inverse.m[0][3] = -(
        inverse.m[0][0] * matrix.m[0][3] + inverse.m[0][1] * matrix.m[1][3] +
        inverse.m[0][2] * matrix.m[2][3]);
    inverse.m[1][3] = -(
        inverse.m[1][0] * matrix.m[0][3] + inverse.m[1][1] * matrix.m[1][3] +
        inverse.m[1][2] * matrix.m[2][3]);
    inverse.m[2][3] = -(
        inverse.m[2][0] * matrix.m[0][3] + inverse.m[2][1] * matrix.m[1][3] +
        inverse.m[2][2] * matrix.m[2][3]);
    return inverse;
}

[[nodiscard]] inline vr::HmdMatrix34_t ComposeGrabTransform(
    const vr::HmdMatrix34_t& controller_world,
    const vr::HmdMatrix34_t& grab_relative) noexcept {
    return Multiply34(controller_world, grab_relative);
}

inline void TranslateAlongLocalAxis(
    vr::HmdMatrix34_t& matrix,
    int axis_column,
    float delta) noexcept {
    matrix.m[0][3] += matrix.m[0][axis_column] * delta;
    matrix.m[1][3] += matrix.m[1][axis_column] * delta;
    matrix.m[2][3] += matrix.m[2][axis_column] * delta;
}

[[nodiscard]] inline float ProjectOntoAxis(
    const vr::HmdMatrix34_t& matrix,
    int axis_column) noexcept {
    return matrix.m[0][3] * matrix.m[0][axis_column] +
           matrix.m[1][3] * matrix.m[1][axis_column] +
           matrix.m[2][3] * matrix.m[2][axis_column];
}

[[nodiscard]] inline vr::HmdMatrix34_t RotationAroundLocalX(float degrees) noexcept {
    const float radians = degrees * (3.14159265358979323846f / 180.0f);
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    vr::HmdMatrix34_t rotation = IdentityTransform();
    rotation.m[1][1] = c;
    rotation.m[1][2] = -s;
    rotation.m[2][1] = s;
    rotation.m[2][2] = c;
    return rotation;
}

[[nodiscard]] inline vr::HmdMatrix34_t RotateAroundOverlayLocalX(
    const vr::HmdMatrix34_t& matrix,
    float degrees) noexcept {
    return Multiply34(matrix, RotationAroundLocalX(degrees));
}

[[nodiscard]] inline vr::HmdMatrix34_t RotationAroundLocalY(float degrees) noexcept {
    const float radians = degrees * (3.14159265358979323846f / 180.0f);
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    vr::HmdMatrix34_t rotation = IdentityTransform();
    rotation.m[0][0] = c;
    rotation.m[0][2] = s;
    rotation.m[2][0] = -s;
    rotation.m[2][2] = c;
    return rotation;
}

[[nodiscard]] inline vr::HmdMatrix34_t RotateAroundOverlayLocalY(
    const vr::HmdMatrix34_t& matrix,
    float degrees) noexcept {
    return Multiply34(matrix, RotationAroundLocalY(degrees));
}

[[nodiscard]] inline vr::HmdMatrix34_t RotationAroundLocalZ(float degrees) noexcept {
    const float radians = degrees * (3.14159265358979323846f / 180.0f);
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    vr::HmdMatrix34_t rotation = IdentityTransform();
    rotation.m[0][0] = c;
    rotation.m[0][1] = -s;
    rotation.m[1][0] = s;
    rotation.m[1][1] = c;
    return rotation;
}

[[nodiscard]] inline vr::HmdMatrix34_t RotateAroundOverlayLocalZ(
    const vr::HmdMatrix34_t& matrix,
    float degrees) noexcept {
    return Multiply34(matrix, RotationAroundLocalZ(degrees));
}

}  // namespace vro