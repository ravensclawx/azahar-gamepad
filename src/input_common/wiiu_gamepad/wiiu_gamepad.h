// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#pragma once

#include <functional>
#include <memory>
#include <vector>
#include "common/common_types.h"
#include "common/math_util.h"
#include "common/vector_math.h"

// The Wii U GamePad as the 3DS's touch screen, over Wi-Fi: Stream on a GamePad running
// wup-homebrew (github.com/ravensclawx/wup-homebrew) shows the screens and plays the sound, and
// sends back its buttons, sticks, touches, motion, microphone and camera. (wupstream/: wup-homebrew's
// libwupstream, copied by its tools/vendor.py.)
//
// A thread of its own looks for the GamePad and, once found, streams to it. The emulator hands over
// what it makes (PushFrame, PushAudio) and reads the GamePad (the "wiiu_gamepad" input engine,
// ReadMic, the camera sink) without waiting.
//
// Input engine "wiiu_gamepad" (Init registers it):
//   button: "engine:wiiu_gamepad,button:<mask>" (Button below),
//           "engine:wiiu_gamepad,connected:1" (held while a GamePad is connected)
//   analog: "engine:wiiu_gamepad,stick:left" or "stick:right"
//   motion: "engine:wiiu_gamepad"
//   touch:  "engine:wiiu_gamepad" (inside the touch area: SetTouchArea)

namespace InputCommon::WiiUGamePad {

/// The GamePad's screen, in pixels
constexpr u32 ScreenWidth = 854;
constexpr u32 ScreenHeight = 480;

/// The GamePad's buttons, as wupstream reports them
enum Button : u32 {
    ButtonA = 0x8000,
    ButtonB = 0x4000,
    ButtonX = 0x2000,
    ButtonY = 0x1000,
    ButtonLeft = 0x0800,
    ButtonRight = 0x0400,
    ButtonUp = 0x0200,
    ButtonDown = 0x0100,
    ButtonZL = 0x0080,
    ButtonZR = 0x0040,
    ButtonL = 0x0020,
    ButtonR = 0x0010,
    ButtonPlus = 0x0008,
    ButtonMinus = 0x0004,
    ButtonHome = 0x0002,
    ButtonL3 = 0x10000,
    ButtonR3 = 0x20000,
    ButtonTV = 0x40000,
};

/// What the GamePad holds now
struct State {
    u32 buttons = 0;                                 ///< Button bits held
    Common::Vec2<float> left_stick{}, right_stick{}; ///< -1..1, right and up positive
    bool touched = false;
    u32 touch_x = 0, touch_y = 0; ///< on the GamePad's screen, in pixels
    Common::Vec3<float> accel{};  ///< in g, in the 3DS's axes (as Input::MotionDevice)
    Common::Vec3<float> gyro{};   ///< in deg/s, in the 3DS's axes
};

class Client {
public:
    Client();
    ~Client();

    bool IsConnected() const;
    State GetState() const;

    /// Where the 3DS's touch screen is on the GamePad: touches inside it are the stylus
    void SetTouchArea(const Common::Rectangle<u32>& area);
    Common::Rectangle<u32> GetTouchArea() const;

    /// The picture while a game runs: 854 x 480, 4 bytes a pixel (B, G, R, x), from any thread
    void PushFrame(const u8* bgra, std::size_t stride);
    /// No game: this picture instead (854 x 480, 0xAARRGGBB), shown until a game runs
    void SetIdlePicture(std::vector<u32> bgra);
    void SetGameRunning(bool running);

    /// The sound, as the computer plays it (stereo); resampled to the GamePad's 48 kHz
    void PushAudio(const s16* lr, std::size_t frames, u32 sample_rate);

    /// The microphone: switched on while listening; 16-bit mono at 48 kHz
    void SetMicListening(bool listening);
    std::size_t ReadMic(s16* samples, std::size_t max);

    /// The camera: each frame as H.264 (Annex B, 640 x 480) to the sink, from the client's thread;
    /// null: off
    void SetCameraSink(std::function<void(const u8* h264, std::size_t size)> sink);

    /// The GamePad's own NFC reader (on while a sink is set): told each time a tag is put down
    /// (present, with its UID and, for Type 2 tags such as amiibo, its whole memory: an amiibo's
    /// 540 bytes) and taken away (not present). Called from the GamePad's thread.
    void SetNfcSink(std::function<void(bool present, const u8* data, std::size_t size)> sink);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

/// The client, while the input engine is registered (Init); else null
Client* Get();

void Init();
void Shutdown();

} // namespace InputCommon::WiiUGamePad
