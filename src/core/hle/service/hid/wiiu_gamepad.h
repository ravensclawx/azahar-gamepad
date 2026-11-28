// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#pragma once

#include <cmath>
#include <memory>
#include <string>
#include "common/settings.h"
#include "core/frontend/input.h"

/**
 * The Wii U GamePad's controls as the 3DS's, beside the ones mapped in the input profile: the
 * GamePad works as soon as it is connected, with nothing to map ("wiiu_gamepad" input engine,
 * input_common/wiiu_gamepad). Each device of the profile is wrapped: a button is held when either
 * holds it, a stick is the one tilted further, the touch screen and (Settings: Use the GamePad's
 * motion sensors) the motion sensors are the GamePad's while it is connected.
 */
namespace Service::HID::WiiUGamePad {

#ifdef ENABLE_WIIU_GAMEPAD

namespace Detail {

/// The GamePad's button for each of the 3DS's (wupstream's bits; 0: none). Home stays the GamePad's
/// own: it leaves the Azahar app.
inline u32 ButtonMask(int native_button) {
    using namespace Settings::NativeButton;
    switch (native_button) {
    case A:
        return 0x8000;
    case B:
        return 0x4000;
    case X:
        return 0x2000;
    case Y:
        return 0x1000;
    case Left:
        return 0x0800;
    case Right:
        return 0x0400;
    case Up:
        return 0x0200;
    case Down:
        return 0x0100;
    case ZL:
        return 0x0080;
    case ZR:
        return 0x0040;
    case L:
        return 0x0020;
    case R:
        return 0x0010;
    case Start:
        return 0x0008;
    case Select:
        return 0x0004;
    default:
        return 0;
    }
}

class EitherButton final : public Input::ButtonDevice {
public:
    EitherButton(std::unique_ptr<Input::ButtonDevice> a_, std::unique_ptr<Input::ButtonDevice> b_)
        : a{std::move(a_)}, b{std::move(b_)} {}
    bool GetStatus() const override {
        return a->GetStatus() || b->GetStatus();
    }

private:
    std::unique_ptr<Input::ButtonDevice> a, b;
};

class FurtherAnalog final : public Input::AnalogDevice {
public:
    FurtherAnalog(std::unique_ptr<Input::AnalogDevice> a_, std::unique_ptr<Input::AnalogDevice> b_)
        : a{std::move(a_)}, b{std::move(b_)} {}
    std::tuple<float, float> GetStatus() const override {
        const auto [ax, ay] = a->GetStatus();
        const auto [bx, by] = b->GetStatus();
        return bx * bx + by * by > ax * ax + ay * ay ? std::make_tuple(bx, by)
                                                     : std::make_tuple(ax, ay);
    }

private:
    std::unique_ptr<Input::AnalogDevice> a, b;
};

class GamePadMotion final : public Input::MotionDevice {
public:
    explicit GamePadMotion(std::unique_ptr<Input::MotionDevice> profile_)
        : profile{std::move(profile_)},
          pad{Input::CreateDevice<Input::MotionDevice>("engine:wiiu_gamepad")},
          connected{Input::CreateDevice<Input::ButtonDevice>("engine:wiiu_gamepad,connected:1")} {}
    std::tuple<Common::Vec3<float>, Common::Vec3<float>> GetStatus() const override {
        if (Settings::values.wiiu_gamepad_motion.GetValue() && connected->GetStatus()) {
            return pad->GetStatus();
        }
        return profile->GetStatus();
    }

private:
    std::unique_ptr<Input::MotionDevice> profile, pad;
    std::unique_ptr<Input::ButtonDevice> connected;
};

class GamePadTouch final : public Input::TouchDevice {
public:
    explicit GamePadTouch(std::unique_ptr<Input::TouchDevice> profile_)
        : profile{std::move(profile_)},
          pad{Input::CreateDevice<Input::TouchDevice>("engine:wiiu_gamepad")} {}
    std::tuple<float, float, bool> GetStatus() const override {
        const auto status = pad->GetStatus();
        return std::get<2>(status) ? status : profile->GetStatus();
    }

private:
    std::unique_ptr<Input::TouchDevice> profile, pad;
};

} // namespace Detail

/// The 3DS's button: the profile's, or the GamePad's
inline std::unique_ptr<Input::ButtonDevice> WithButton(std::unique_ptr<Input::ButtonDevice> device,
                                                       int native_button) {
    const u32 mask = Detail::ButtonMask(native_button);
    if (!mask) {
        return device;
    }
    return std::make_unique<Detail::EitherButton>(
        std::move(device), Input::CreateDevice<Input::ButtonDevice>("engine:wiiu_gamepad,button:" +
                                                                    std::to_string(mask)));
}

/// The Circle Pad (the GamePad's left stick) or the C-Stick (its right stick)
inline std::unique_ptr<Input::AnalogDevice> WithAnalog(std::unique_ptr<Input::AnalogDevice> device,
                                                       int native_analog) {
    const bool right = native_analog == Settings::NativeAnalog::CStick;
    return std::make_unique<Detail::FurtherAnalog>(
        std::move(device),
        Input::CreateDevice<Input::AnalogDevice>(right ? "engine:wiiu_gamepad,stick:right"
                                                       : "engine:wiiu_gamepad,stick:left"));
}

inline std::unique_ptr<Input::MotionDevice> WithMotion(
    std::unique_ptr<Input::MotionDevice> device) {
    return std::make_unique<Detail::GamePadMotion>(std::move(device));
}

inline std::unique_ptr<Input::TouchDevice> WithTouch(std::unique_ptr<Input::TouchDevice> device) {
    return std::make_unique<Detail::GamePadTouch>(std::move(device));
}

#else

inline std::unique_ptr<Input::ButtonDevice> WithButton(std::unique_ptr<Input::ButtonDevice> device,
                                                       int) {
    return device;
}
inline std::unique_ptr<Input::AnalogDevice> WithAnalog(std::unique_ptr<Input::AnalogDevice> device,
                                                       int) {
    return device;
}
inline std::unique_ptr<Input::MotionDevice> WithMotion(
    std::unique_ptr<Input::MotionDevice> device) {
    return device;
}
inline std::unique_ptr<Input::TouchDevice> WithTouch(std::unique_ptr<Input::TouchDevice> device) {
    return device;
}

#endif

} // namespace Service::HID::WiiUGamePad
