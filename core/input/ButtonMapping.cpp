#include "input/ButtonMapping.h"

#include "emu/Emulator.h" // VBButtonBit

namespace ButtonMapper
{
namespace
{
    bool g_gpaAdapterActive = false;
}

void SetGpaAdapterActive(bool active) { g_gpaAdapterActive = active; }
bool IsGpaAdapterActive() { return g_gpaAdapterActive; }


uint32_t TranslateToVBBitmask(const uint32_t buttonStates[3], const MappedButtons (&vbButtons)[16])
{
    uint32_t vbBits = 0;
    for (uint32_t vbBit = 0; vbBit < 16; ++vbBit)
    {
        if (vbBit == MenuSlot)
            continue; // (the app's menu, not the game's)
        for (const MappedButton &binding : vbButtons[vbBit].Buttons)
        {
            if (!binding.IsSet)
                continue;
            if (binding.InputDevice < 0 || binding.InputDevice > 2 ||
                binding.ButtonIndex < 0 || binding.ButtonIndex >= EmuButtonCount)
                continue;
            if (buttonStates[binding.InputDevice] & ButtonMapping[binding.ButtonIndex])
            {
                vbBits |= (1u << vbBit);
                break; // either binding is enough - no need to check the other
            }
        }
    }
    return vbBits;
}

const MappedButtons &MenuBindings(const MappedButtons (&mapping)[16], const MappedButtons (&general)[16])
{
    const MappedButtons &own = mapping[MenuSlot];
    for (const auto &binding : own.Buttons)
        if (binding.IsSet || binding.Cleared()) return own;
    return general[MenuSlot];
}

bool MenuButtonDown(const uint32_t buttonStates[3], const MappedButtons &menu)
{
    for (const MappedButton &binding : menu.Buttons)
        if (binding.IsSet && binding.InputDevice >= 0 && binding.InputDevice <= 2 && binding.ButtonIndex >= 0 &&
            binding.ButtonIndex < EmuButtonCount && (buttonStates[binding.InputDevice] & ButtonMapping[binding.ButtonIndex]))
            return true;
    return false;
}

void ApplyDefaultGamepadBindings(MappedButtons (&vbButtons)[16], bool byPosition)
{
    auto setDefault = [&](uint32_t vbBit, uint32_t emuButton)
    {
        MappedButton &b = vbButtons[vbBit].Buttons[1];
        if (!b.IsSet && !b.Cleared())
        {
            b.IsSet = true;
            b.InputDevice = DeviceGamepad;
            b.ButtonIndex = static_cast<int>(emuButton);
        }
    };
    setDefault(VBButtonBit::LeftUp, EmuButton_Up);
    setDefault(VBButtonBit::LeftDown, EmuButton_Down);
    setDefault(VBButtonBit::LeftLeft, EmuButton_Left);
    setDefault(VBButtonBit::LeftRight, EmuButton_Right);
    setDefault(VBButtonBit::RightUp, EmuButton_RightStickUp);
    setDefault(VBButtonBit::RightDown, EmuButton_RightStickDown);
    setDefault(VBButtonBit::RightLeft, EmuButton_RightStickLeft);
    setDefault(VBButtonBit::RightRight, EmuButton_RightStickRight);
    setDefault(VBButtonBit::A, byPosition ? EmuButton_B : EmuButton_A);
    setDefault(VBButtonBit::B, byPosition ? EmuButton_A : EmuButton_B);
    setDefault(VBButtonBit::L, EmuButton_LShoulder);
    setDefault(VBButtonBit::R, EmuButton_RShoulder);
    setDefault(VBButtonBit::Start, EmuButton_Enter);
    setDefault(VBButtonBit::Select, EmuButton_Back);
}

bool IsMenuShortcutButton(int button)
{
    switch (button)
    {
    case EmuButton_Enter: case EmuButton_Back:
    case EmuButton_RightStickLeft: case EmuButton_RightStickRight:
    case EmuButton_RightStickUp: case EmuButton_RightStickDown:
    case EmuButton_X: case EmuButton_Y: case EmuButton_LThumb:
    case EmuButton_LShoulder: case EmuButton_RShoulder:
    case EmuButton_L2: case EmuButton_R2: case EmuButton_RThumb:
    case EmuButton_U1: case EmuButton_U2: case EmuButton_U3: case EmuButton_U4: case EmuButton_U5:
        return true;
    default: return false;
    }
}

bool ValidShortcut(int device, int button)
{
    if (device == DeviceKeyboard)
    {
        // Keep Escape, Enter, Backspace and the arrows for navigation.
        return button >= 32 && button <= 348 && button != 256 && button != 257 &&
               button != 259 && (button < 262 || button > 265);
    }
    if (device == DeviceGamepad) return IsMenuShortcutButton(button);
    if (device != DeviceLeftTouch && device != DeviceRightTouch) return false;
    return button == EmuButton_X || button == EmuButton_Y || button == EmuButton_GripTrigger ||
           button == EmuButton_LThumb || button == EmuButton_RThumb;
}

uint32_t MapMenuXY(uint32_t raw, const MappedButtons (&bindings)[3], int device)
{
    uint32_t result = raw & ~(ButtonMapping[EmuButton_X] | ButtonMapping[EmuButton_Y] | ButtonMapping[EmuButton_LThumb]);
    if (device != DeviceGamepad) result = raw;
    uint32_t actions = 0;
    for (int i = 0; i < 3; ++i)
        for (const MappedButton &b : bindings[i].Buttons)
            if (b.IsSet && b.InputDevice == device && device != DeviceKeyboard && ValidShortcut(device, b.ButtonIndex))
            {
                const uint32_t mask = ButtonMapping[b.ButtonIndex];
                result &= ~mask;
                if (raw & mask) actions |= ButtonMapping[i == 0 ? EmuButton_X : i == 1 ? EmuButton_Y : EmuButton_LThumb];
            }
    return result | actions;
}

uint32_t GamepadCompanionBits(uint32_t bits)
{
    auto also = [&bits](uint32_t from, uint32_t to)
    {
        if (bits & ButtonMapping[from])
            bits |= ButtonMapping[to];
    };
    also(EmuButton_LeftStickUp, EmuButton_Up);
    also(EmuButton_LeftStickDown, EmuButton_Down);
    also(EmuButton_LeftStickLeft, EmuButton_Left);
    also(EmuButton_LeftStickRight, EmuButton_Right);
    also(EmuButton_L2, EmuButton_LShoulder);
    also(EmuButton_R2, EmuButton_RShoulder);
    return bits;
}

uint32_t GamepadCompanionBits(uint32_t bits, const MappedButtons (&mapping)[16])
{
    if (GamepadCompanionBits(bits) == bits) return bits;
    uint32_t assigned = 0;
    for (const auto &pair : mapping)
        for (const auto &b : pair.Buttons)
            if (b.IsSet && b.InputDevice == DeviceGamepad && b.ButtonIndex >= 0 && b.ButtonIndex < EmuButtonCount)
                assigned |= ButtonMapping[b.ButtonIndex];
    return bits | GamepadCompanionBits(bits & ~assigned);
}

void MigrateGamepadAToPosition(MappedButtons (&vbButtons)[16])
{
    MappedButton &a = vbButtons[VBButtonBit::A].Buttons[1], &b = vbButtons[VBButtonBit::B].Buttons[1];
    const bool oldDefault = a.IsSet && b.IsSet && a.InputDevice == DeviceGamepad && b.InputDevice == DeviceGamepad &&
                            a.ButtonIndex == static_cast<int>(EmuButton_A) && b.ButtonIndex == static_cast<int>(EmuButton_B);
    if (oldDefault)
    {
        a.ButtonIndex = static_cast<int>(EmuButton_B);
        b.ButtonIndex = static_cast<int>(EmuButton_A);
    }
}

} // namespace ButtonMapper
