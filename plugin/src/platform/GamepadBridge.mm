#include "platform/GamepadBridge.hpp"

#import <GameController/GameController.h>

namespace piggy::platform {

std::uint32_t pollGamepad() noexcept
{
    @autoreleasepool {
        NSArray<GCController*>* controllers = [GCController controllers];
        if (controllers.count == 0) return 0;
        GCExtendedGamepad* pad = controllers.firstObject.extendedGamepad;
        if (pad == nil) return 0;
        std::uint32_t state = 0;
        if (pad.dpad.up.isPressed) state |= GamepadUp;
        if (pad.dpad.down.isPressed) state |= GamepadDown;
        if (pad.dpad.left.isPressed) state |= GamepadLeft;
        if (pad.dpad.right.isPressed) state |= GamepadRight;
        if (pad.buttonA.isPressed) state |= GamepadA;
        if (pad.buttonB.isPressed) state |= GamepadB;
        if (pad.buttonX.isPressed) state |= GamepadX;
        if (pad.buttonY.isPressed) state |= GamepadY;
        if (pad.leftShoulder.isPressed) state |= GamepadLeftShoulder;
        if (pad.rightShoulder.isPressed) state |= GamepadRightShoulder;
        return state;
    }
}

} // namespace piggy::platform
