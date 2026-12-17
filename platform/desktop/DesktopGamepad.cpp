// One gamepad source at a time for desktop and PC VR.
#include "desktop/DesktopGamepad.h"
#include "input/ButtonMapping.h"

#define GLFW_INCLUDE_NONE // (no OpenGL headers - only the joystick API)
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <xinput.h>

#include <chrono>
#include <initializer_list>
#endif

namespace
{
    using namespace ButtonMapper;
    constexpr float kDeadzone = 0.5f;
    bool g_virtualBoyControllerMode = true;
    int g_source = SourceAuto;

    // A connected but idle source must not hide input from the other API.
    // Only new presses can take ownership, so a delayed release from a
    // mirrored pad cannot replay an earlier button or menu chord.
    struct AutomaticInput
    {
        DesktopGamepad previousX{}, previousMapped{};
        GamepadSource owner = SourceNone;

        DesktopGamepad Select(bool hasX, DesktopGamepad x, bool hasMapped, DesktopGamepad mapped)
        {
            const auto fresh = [](DesktopGamepad now, DesktopGamepad last) {
                return (now.bits & ~last.bits) != 0 || (now.menu && !last.menu);
            };
            if (fresh(x, previousX)) owner = SourceXInput;
            else if ((mapped.bits & ~previousMapped.bits & ~x.bits) ||
                     (mapped.menu && !previousMapped.menu && !x.menu))
                owner = SourceMapped;
            else if ((owner == SourceXInput && !hasX) || (owner == SourceMapped && !hasMapped))
                owner = SourceNone;
            previousX = x;
            previousMapped = mapped;
            if (owner == SourceNone)
                owner = hasX ? SourceXInput : hasMapped ? SourceMapped : SourceNone;
            activeSource = owner;
            return owner == SourceXInput ? x : mapped;
        }
    };
    AutomaticInput automatic;

    bool IsGpaControllerName(const char *rawName)
    {
        if (!rawName)
            return false;
        std::string name(rawName);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return name.find("gamer-pro advanced") != std::string::npos ||
               name.find("gpa.") != std::string::npos ||
               name.find("gamer-pro") != std::string::npos ||
               name.find("bliss-box") != std::string::npos ||
               name.find("4-play/gp port") != std::string::npos;
    }


    bool FromGlfw(DesktopGamepad &out)
    {
        bool connected = false;
        for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid)
        {
            // GPA adapters must use their physical Virtual Boy raw layout,
            // even when GLFW thinks they match a standard gamepad.
            GLFWgamepadstate pad{};
            if ((g_virtualBoyControllerMode && IsGpaControllerName(glfwGetJoystickName(jid))) ||
                !glfwJoystickIsGamepad(jid) || !glfwGetGamepadState(jid, &pad))
                continue;
            connected = true;
            auto button = [&](int glfwButton, int emuButton)
            {
                if (pad.buttons[glfwButton] == GLFW_PRESS)
                    out.bits |= ButtonMapping[emuButton];
            };
            button(GLFW_GAMEPAD_BUTTON_LEFT_THUMB, EmuButton_LThumb);
            button(GLFW_GAMEPAD_BUTTON_RIGHT_THUMB, EmuButton_RThumb);
            button(GLFW_GAMEPAD_BUTTON_A, EmuButton_A);
            button(GLFW_GAMEPAD_BUTTON_B, EmuButton_B);
            button(GLFW_GAMEPAD_BUTTON_X, EmuButton_X);
            button(GLFW_GAMEPAD_BUTTON_Y, EmuButton_Y);
            button(GLFW_GAMEPAD_BUTTON_LEFT_BUMPER, EmuButton_LShoulder);
            button(GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER, EmuButton_RShoulder);
            button(GLFW_GAMEPAD_BUTTON_BACK, EmuButton_Back);
            button(GLFW_GAMEPAD_BUTTON_START, EmuButton_Enter);
            button(GLFW_GAMEPAD_BUTTON_DPAD_UP, EmuButton_Up);
            button(GLFW_GAMEPAD_BUTTON_DPAD_DOWN, EmuButton_Down);
            button(GLFW_GAMEPAD_BUTTON_DPAD_LEFT, EmuButton_Left);
            button(GLFW_GAMEPAD_BUTTON_DPAD_RIGHT, EmuButton_Right);
            auto axis = [&](int glfwAxis, int negative, int positive)
            {
                if (pad.axes[glfwAxis] < -kDeadzone)
                    out.bits |= ButtonMapping[negative];
                if (pad.axes[glfwAxis] > kDeadzone)
                    out.bits |= ButtonMapping[positive];
            };
            axis(GLFW_GAMEPAD_AXIS_LEFT_X, EmuButton_LeftStickLeft, EmuButton_LeftStickRight);
            axis(GLFW_GAMEPAD_AXIS_LEFT_Y, EmuButton_LeftStickUp, EmuButton_LeftStickDown);
            axis(GLFW_GAMEPAD_AXIS_RIGHT_X, EmuButton_RightStickLeft, EmuButton_RightStickRight);
            axis(GLFW_GAMEPAD_AXIS_RIGHT_Y, EmuButton_RightStickUp, EmuButton_RightStickDown);
            // (triggers rest at -1: pressed from half way)
            if (pad.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] > 0.0f)
                out.bits |= ButtonMapping[EmuButton_L2];
            if (pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] > 0.0f)
                out.bits |= ButtonMapping[EmuButton_R2];
            if (pad.buttons[GLFW_GAMEPAD_BUTTON_GUIDE] == GLFW_PRESS ||
                (pad.buttons[GLFW_GAMEPAD_BUTTON_BACK] == GLFW_PRESS && pad.buttons[GLFW_GAMEPAD_BUTTON_START] == GLFW_PRESS))
                out.menu = true;
        }
        return connected;
    }

    bool FromRaw(DesktopGamepad &out, bool gpaOnly)
    {
        bool connected = false;
        constexpr int rawButtonToEmu[] = {
            EmuButton_A, EmuButton_B, EmuButton_X, EmuButton_Y,
            EmuButton_LShoulder, EmuButton_RShoulder,
            EmuButton_Back, EmuButton_Enter,
            EmuButton_LThumb, EmuButton_RThumb,
            EmuButton_L2, EmuButton_R2,
            EmuButton_U1, EmuButton_U2, EmuButton_U3, EmuButton_U4, EmuButton_U5
        };
        // Bliss-Box Gamer-Pro Advanced's HID layout for a real Virtual Boy pad.
        // Unlike an Xbox pad, Start/Select are HID buttons 6/5, L/R are 7/8,
        // and the second D-pad is delivered as buttons 9/4/3/10.
        // See Bliss-Box GPA manual and PCGamingWiki's Virtual Boy mapping.
        // Indexes here are zero-based GLFW button indexes.
        constexpr int gpaVirtualBoyToEmu[] = {
            // Gamer-Pro Advanced.2 reports physical B before physical A.
            EmuButton_B, EmuButton_A, EmuButton_RightStickLeft, EmuButton_RightStickDown,
            EmuButton_Back, EmuButton_Enter, EmuButton_LShoulder, EmuButton_RShoulder,
            EmuButton_RightStickUp, EmuButton_RightStickRight
        };
        constexpr int mappedButtonCount =
            static_cast<int>(sizeof(rawButtonToEmu) / sizeof(rawButtonToEmu[0]));
        constexpr int gpaButtonCount =
            static_cast<int>(sizeof(gpaVirtualBoyToEmu) / sizeof(gpaVirtualBoyToEmu[0]));
        // Keep trigger axes resting at an endpoint out of stick navigation.
        struct Layout { int count = -1, right = -1, triggers[2] = {-1,-1}; };
        static Layout layouts[GLFW_JOYSTICK_LAST + 1];
        static bool gpaAxisChecked[GLFW_JOYSTICK_LAST + 1] = {};


        for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid)
        {
            const bool present = glfwJoystickPresent(jid);
            const bool isBlissBox = present && IsGpaControllerName(glfwGetJoystickName(jid));
            if (!present || isBlissBox != gpaOnly)
            {
                if (!present)
                {
                    layouts[jid] = {};
                    gpaAxisChecked[jid] = false;
                }
                continue;
            }
            connected = true;
            int buttonCount = 0;
            const unsigned char *buttons = glfwGetJoystickButtons(jid, &buttonCount);
            if (buttons)
            {
                const int *mapping = isBlissBox ? gpaVirtualBoyToEmu : rawButtonToEmu;
                const int count = isBlissBox ? gpaButtonCount : mappedButtonCount;
                for (int i = 0; i < buttonCount && i < count; ++i)
                    if (buttons[i] == GLFW_PRESS)
                        out.bits |= ButtonMapping[mapping[i]];
                // A real Virtual Boy has no Guide button: Select + Start.
                if (isBlissBox)
                {
                    if (buttonCount > 5 && buttons[4] == GLFW_PRESS && buttons[5] == GLFW_PRESS)
                        out.menu = true;
                }
                else if (buttonCount > 7 && buttons[6] == GLFW_PRESS && buttons[7] == GLFW_PRESS)
                    out.menu = true;
            }

            int hatCount = 0;
            const unsigned char *hats = glfwGetJoystickHats(jid, &hatCount);
            for (int i = 0; hats && i < hatCount; ++i)
            {
                if (hats[i] & GLFW_HAT_UP)
                    out.bits |= ButtonMapping[EmuButton_Up];
                if (hats[i] & GLFW_HAT_DOWN)
                    out.bits |= ButtonMapping[EmuButton_Down];
                if (hats[i] & GLFW_HAT_LEFT)
                    out.bits |= ButtonMapping[EmuButton_Left];
                if (hats[i] & GLFW_HAT_RIGHT)
                    out.bits |= ButtonMapping[EmuButton_Right];
            }

            int axisCount = 0;
            const float *axes = glfwGetJoystickAxes(jid, &axisCount);
            auto axis = [&](int idx, int negative, int positive)
            {
                if (!axes || idx >= axisCount)
                    return;
                if (axes[idx] < -kDeadzone)
                    out.bits |= ButtonMapping[negative];
                if (axes[idx] > kDeadzone)
                    out.bits |= ButtonMapping[positive];
            };
            // GPA's left D-pad can be exposed as either POV hat input or
            // axes 0/1. Both must produce the physical left D-pad directions,
            // never the emulated right D-pad or unrelated stick buttons.
            if (isBlissBox)
            {
                // Only accept axes which were neutral at initial detection:
                // trigger-like axes resting at -1 must not hold a direction
                // forever or block the button binding capture screen.
                static bool gpaAxisCentered[GLFW_JOYSTICK_LAST + 1] = {};
                if (!gpaAxisChecked[jid])
                {
                    gpaAxisChecked[jid] = true;
                    gpaAxisCentered[jid] = axes && axisCount >= 2 &&
                        axes[0] > -0.3f && axes[0] < 0.3f &&
                        axes[1] > -0.3f && axes[1] < 0.3f;
                }
                if (gpaAxisCentered[jid])
                {
                    axis(0, EmuButton_Left, EmuButton_Right);
                    axis(1, EmuButton_Up, EmuButton_Down);
                }
            }
            else
            {
                axis(0, EmuButton_LeftStickLeft, EmuButton_LeftStickRight);
                axis(1, EmuButton_LeftStickUp, EmuButton_LeftStickDown);
            }
            if (!isBlissBox && axes)
            {
                auto &layout = layouts[jid];
                if (layout.count != axisCount)
                {
                    layout = {};
                    layout.count = axisCount;
                    int trigger = 0;
                    for (int i = 2; i < axisCount && i < 8; ++i)
                    {
                        if (axes[i] < -0.8f && trigger < 2)
                            layout.triggers[trigger++] = i;
                        else if (layout.right < 0 && i + 1 < axisCount &&
                                 axes[i] > -0.3f && axes[i] < 0.3f &&
                                 axes[i+1] > -0.3f && axes[i+1] < 0.3f)
                        {
                            layout.right = i;
                            ++i;
                        }
                    }
                }
                if (layout.right >= 0)
                {
                    axis(layout.right, EmuButton_RightStickLeft, EmuButton_RightStickRight);
                    axis(layout.right + 1, EmuButton_RightStickUp, EmuButton_RightStickDown);
                }
                for (int t = 0; t < 2; ++t)
                    if (layout.triggers[t] >= 0 && axes[layout.triggers[t]] > 0.0f)
                        out.bits |= ButtonMapping[t ? EmuButton_R2 : EmuButton_L2];
            }
        }
        return connected;
    }

#ifdef _WIN32
    // XInput, loaded when first needed (no import library to link; the DLL
    // Windows 8+ has first). Ordinal 100 is XInputGetStateEx - the same, plus
    // the Guide button (0x0400).
    using GetStateFn = DWORD(WINAPI *)(DWORD, XINPUT_STATE *);
    GetStateFn LoadXInput()
    {
        static bool tried = false;
        static GetStateFn getState = nullptr;
        if (tried)
            return getState;
        tried = true;
        for (const char *dll : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"})
        {
            HMODULE module = LoadLibraryA(dll);
            if (!module)
                continue;
            getState = reinterpret_cast<GetStateFn>(reinterpret_cast<void *>(GetProcAddress(module, MAKEINTRESOURCEA(100))));
            if (!getState)
                getState = reinterpret_cast<GetStateFn>(reinterpret_cast<void *>(GetProcAddress(module, "XInputGetState")));
            if (getState)
                break;
        }
        return getState;
    }

    bool FromXInput(DesktopGamepad &out)
    {
        GetStateFn getState = LoadXInput();
        if (!getState)
            return false;
        bool found = false;
        // Asking an empty slot is slow (it looks for the pad each time): those
        // are asked again only once a second.
        using Clock = std::chrono::steady_clock;
        static bool connected[XUSER_MAX_COUNT] = {};
        static Clock::time_point nextLook[XUSER_MAX_COUNT] = {};
        const Clock::time_point now = Clock::now();
        for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot)
        {
            if (!connected[slot] && now < nextLook[slot])
                continue;
            XINPUT_STATE state{};
            connected[slot] = getState(slot, &state) == ERROR_SUCCESS;
            if (!connected[slot])
            {
                nextLook[slot] = now + std::chrono::seconds(1);
                continue;
            }
            found = true;
            const XINPUT_GAMEPAD &pad = state.Gamepad;
            auto button = [&](WORD mask, int emuButton)
            {
                if (pad.wButtons & mask)
                    out.bits |= ButtonMapping[emuButton];
            };
            button(XINPUT_GAMEPAD_LEFT_THUMB, EmuButton_LThumb);
            button(XINPUT_GAMEPAD_RIGHT_THUMB, EmuButton_RThumb);
            button(XINPUT_GAMEPAD_A, EmuButton_A);
            button(XINPUT_GAMEPAD_B, EmuButton_B);
            button(XINPUT_GAMEPAD_X, EmuButton_X);
            button(XINPUT_GAMEPAD_Y, EmuButton_Y);
            button(XINPUT_GAMEPAD_LEFT_SHOULDER, EmuButton_LShoulder);
            button(XINPUT_GAMEPAD_RIGHT_SHOULDER, EmuButton_RShoulder);
            button(XINPUT_GAMEPAD_BACK, EmuButton_Back);
            button(XINPUT_GAMEPAD_START, EmuButton_Enter);
            button(XINPUT_GAMEPAD_DPAD_UP, EmuButton_Up);
            button(XINPUT_GAMEPAD_DPAD_DOWN, EmuButton_Down);
            button(XINPUT_GAMEPAD_DPAD_LEFT, EmuButton_Left);
            button(XINPUT_GAMEPAD_DPAD_RIGHT, EmuButton_Right);
            // (XInput's sticks: up is positive - GLFW's is negative)
            constexpr int dead = static_cast<int>(32767 * kDeadzone);
            auto axis = [&](int value, int negative, int positive)
            {
                if (value < -dead)
                    out.bits |= ButtonMapping[negative];
                if (value > dead)
                    out.bits |= ButtonMapping[positive];
            };
            axis(pad.sThumbLX, EmuButton_LeftStickLeft, EmuButton_LeftStickRight);
            axis(pad.sThumbLY, EmuButton_LeftStickDown, EmuButton_LeftStickUp);
            axis(pad.sThumbRX, EmuButton_RightStickLeft, EmuButton_RightStickRight);
            axis(pad.sThumbRY, EmuButton_RightStickDown, EmuButton_RightStickUp);
            if (pad.bLeftTrigger > 127)
                out.bits |= ButtonMapping[EmuButton_L2];
            if (pad.bRightTrigger > 127)
                out.bits |= ButtonMapping[EmuButton_R2];
            if ((pad.wButtons & 0x0400) ||
                ((pad.wButtons & XINPUT_GAMEPAD_BACK) && (pad.wButtons & XINPUT_GAMEPAD_START)))
                out.menu = true;
        }
        return found;
    }
#endif
} // namespace

void SetVirtualBoyControllerMode(bool enabled)
{
    g_virtualBoyControllerMode = enabled;
    if (!enabled)
        ButtonMapper::SetGpaAdapterActive(false);
}

void SetGamepadSource(int source)
{
    if (source < ButtonMapper::SourceAuto || source > ButtonMapper::SourceRaw)
        source = ButtonMapper::SourceAuto;
    if (source != g_source) automatic = {};
    g_source = source;
}

DesktopGamepad PollDesktopGamepads()
{
    DesktopGamepad out;
    // Optional local layout overrides. Read once after GLFW initialization.
    static const bool mappingsLoaded = [] {
        std::ifstream file("gamecontrollerdb.txt", std::ios::binary | std::ios::ate);
        const std::streamoff size = file.tellg();
        if (size <= 0 || size > 4194304) return false;
        std::string data(static_cast<size_t>(size), '\0');
        return file.seekg(0) && file.read(data.data(), static_cast<std::streamsize>(data.size())) &&
               glfwUpdateGamepadMappings(data.c_str()) == GLFW_TRUE;
    }();
    (void)mappingsLoaded;
    using namespace ButtonMapper;
    const bool gpa = g_virtualBoyControllerMode && FromRaw(out, true);
    SetGpaAdapterActive(gpa);
    if (gpa)
    {
        automatic = {};
        activeSource = SourceGpa;
        return out;
    }
    if (g_source == SourceAuto)
    {
        DesktopGamepad x{}, mapped{};
        bool hasX = false;
#ifdef _WIN32
        hasX = FromXInput(x);
#endif
        const bool hasMapped = FromGlfw(mapped);
        out = automatic.Select(hasX, x, hasMapped, mapped);
        // Never reinterpret a recognized pad as raw just because it is idle.
        if (!hasX && !hasMapped && FromRaw(out, false)) activeSource = SourceRaw;
        return out;
    }
    activeSource = SourceNone;
#ifdef _WIN32
    if (g_source == SourceXInput && FromXInput(out)) activeSource = SourceXInput;
#endif
    if (g_source == SourceMapped && FromGlfw(out)) activeSource = SourceMapped;
    if (g_source == SourceRaw && FromRaw(out, false)) activeSource = SourceRaw;
    return out;
}
