#pragma once

#include <cstdint>

namespace piggy::platform {

enum GamepadButton : std::uint32_t {
    GamepadUp = 1u << 0,
    GamepadDown = 1u << 1,
    GamepadLeft = 1u << 2,
    GamepadRight = 1u << 3,
    GamepadA = 1u << 4,
    GamepadB = 1u << 5,
    GamepadX = 1u << 6,
    GamepadY = 1u << 7,
    GamepadLeftShoulder = 1u << 8,
    GamepadRightShoulder = 1u << 9,
};

std::uint32_t pollGamepad() noexcept;

} // namespace piggy::platform
