#include "Config/OverlayAttach.h"

#include <algorithm>

namespace vro {
namespace {

std::wstring Lower(std::wstring_view text) {
    std::wstring out(text);
    for (auto& ch : out) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return out;
}

}  // namespace

bool ParseHandAttach(std::wstring_view value, HandAttachMode& out) noexcept {
    const auto key = Lower(value);
    if (key == L"none" || key == L"head" || key == L"head_anchored") {
        out = HandAttachMode::None;
        return true;
    }
    if (key == L"world" || key == L"world_fixed") {
        out = HandAttachMode::WorldFixed;
        return true;
    }
    if (key == L"left_palm" || key == L"left-palm" || key == L"leftpalm") {
        out = HandAttachMode::LeftPalm;
        return true;
    }
    if (key == L"left_dorsal" || key == L"left-dorsal" || key == L"leftdorsal") {
        out = HandAttachMode::LeftDorsal;
        return true;
    }
    if (key == L"right_palm" || key == L"right-palm" || key == L"rightpalm") {
        out = HandAttachMode::RightPalm;
        return true;
    }
    if (key == L"right_dorsal" || key == L"right-dorsal" || key == L"rightdorsal") {
        out = HandAttachMode::RightDorsal;
        return true;
    }
    return false;
}

const wchar_t* HandAttachToString(HandAttachMode mode) noexcept {
    switch (mode) {
        case HandAttachMode::None:
            return L"head";
        case HandAttachMode::WorldFixed:
            return L"world";
        case HandAttachMode::LeftPalm:
            return L"left-palm";
        case HandAttachMode::LeftDorsal:
            return L"left-dorsal";
        case HandAttachMode::RightDorsal:
            return L"right-dorsal";
        case HandAttachMode::RightPalm:
            return L"right-palm";
    }
    return L"head";
}

HandAttachMode CycleHandAttachMode(HandAttachMode mode) noexcept {
    switch (mode) {
        case HandAttachMode::RightPalm:
            return HandAttachMode::RightDorsal;
        case HandAttachMode::RightDorsal:
            return HandAttachMode::LeftPalm;
        case HandAttachMode::LeftPalm:
            return HandAttachMode::LeftDorsal;
        case HandAttachMode::LeftDorsal:
            return HandAttachMode::WorldFixed;
        case HandAttachMode::WorldFixed:
            return HandAttachMode::None;
        case HandAttachMode::None:
            return HandAttachMode::RightPalm;
    }
    return HandAttachMode::RightPalm;
}

bool HandAttachUsesLeftController(HandAttachMode mode) noexcept {
    return mode == HandAttachMode::LeftPalm || mode == HandAttachMode::LeftDorsal;
}

bool HandAttachUsesRightController(HandAttachMode mode) noexcept {
    return mode == HandAttachMode::RightPalm || mode == HandAttachMode::RightDorsal;
}

bool HandAttachIsWorldFixed(HandAttachMode mode) noexcept {
    return mode == HandAttachMode::WorldFixed;
}

bool HandAttachIsHeadAnchored(HandAttachMode mode) noexcept {
    return mode == HandAttachMode::None;
}

float WidthForAttachMode(HandAttachMode mode) noexcept {
    if (HandAttachIsHeadAnchored(mode) || HandAttachIsWorldFixed(mode)) {
        return 1.5f;
    }
    return 0.20f;
}

}  // namespace vro