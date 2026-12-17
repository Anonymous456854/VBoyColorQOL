#pragma once

// Gamepads on PC, for both apps (the window, platform/pc2d, and the VR one,
// platform/pc - which has no window of its own). Needs glfwInit() but no
// window (DesktopGamepad.cpp).
#include <cstdint>

struct DesktopGamepad
{
    uint32_t bits = 0; // ButtonMapper::ButtonMapping[EmuButton_*] bits (DeviceGamepad)
    bool menu = false; // the Guide button, or Back + Start together
};

// When OFF, treat devices using the normal gamepad path and ignore
// unmapped GPA raw input; the headset Touch controllers remain available.
// This does not change any physical button mapping saved in settings.
void SetVirtualBoyControllerMode(bool enabled);

void SetGamepadSource(int source);

// Merge pads only within the selected input source.
DesktopGamepad PollDesktopGamepads();
