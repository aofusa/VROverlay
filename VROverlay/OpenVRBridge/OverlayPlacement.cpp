#include "OpenVRBridge/OverlayPlacement.h"

namespace vro {

void AccumulateOffset(float& x, float& y, float& z, const PlacementDelta& delta) noexcept {
    x += delta.x;
    y += delta.y;
    z += delta.z;
}

void SetWorldPosition(float& x, float& y, float& z, float wx, float wy, float wz) noexcept {
    x = wx;
    y = wy;
    z = wz;
}

}  // namespace vro