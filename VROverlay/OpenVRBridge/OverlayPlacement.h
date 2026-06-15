#pragma once

#include <cstdint>

namespace vro {

struct PlacementDelta {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

void AccumulateOffset(float& x, float& y, float& z, const PlacementDelta& delta) noexcept;
void SetWorldPosition(float& x, float& y, float& z, float wx, float wy, float wz) noexcept;

}  // namespace vro