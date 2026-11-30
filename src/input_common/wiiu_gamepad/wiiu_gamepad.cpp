// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include "common/logging/log.h"
#include "common/param_package.h"
#include "core/frontend/input.h"
#include "input_common/wiiu_gamepad/wiiu_gamepad.h"
#include "input_common/wiiu_gamepad/wupstream/wupstream.h"

namespace InputCommon::WiiUGamePad {

namespace {

constexpr char AppTag[] = "AZHR";     ///< The Azahar app on the GamePad (gamepad/app.h)
constexpr float StickRange = 1100.0f; ///< the sticks at full tilt (measured on a GamePad)
constexpr float StickDeadzone = 0.06f;

/**
 * The GamePad's motion sensors, raw (wupstream_input_t: accel[3], gyro[3]), into the 3DS's axes and
 * units, as Input::MotionDevice reports them (accel in g, gyro in deg/s; the same axes as Azahar's
 * SDL motion: the GamePad lying flat, face up, reads gravity as (0, -1, 0) like a 3DS lying flat).
 *
 * MEASURED: the accelerometer reads about 8200 per g, lying flat face up z is about -8200 (Linux's
 * hid-wiiu-drc patches say about 7900). INFERRED, to be checked on a real GamePad (tilt it and
 * watch Configure > Controls > Motion / the game):
 *  - the accelerometer's axes: x to the right, y to the bottom edge, z into the screen
 * (right-handed; z is the one known from the measurement above, x and y are assumed),
 *  - the gyroscope's order is roll, yaw, pitch (libdrc's documentation of the input report):
 * rotation about z, y, x, right-handed about the axes above,
 *  - the gyroscope's scale: unknown. GyroDefaultRawPerDegree is a guess (wupstream's padtest
 * example shows gyro/64 as a full bar for a brisk turn); MotionCalibration measures the real scale
 * against gravity while the GamePad is turned, and logs it. Changing an axis or a sign here is all
 * a correction takes.
 */
constexpr float AccelRawPerG = 8200.0f;
constexpr float GyroDefaultRawPerDegree = 64.0f;

/// The GamePad's own axes: x right, y to the bottom edge, z into the screen
Common::Vec3<float> PadAccel(const wupstream_input_t& in) {
    return Common::MakeVec<float>(in.accel[0], in.accel[1], in.accel[2]);
}
Common::Vec3<float> PadGyro(const wupstream_input_t& in) { // roll (z), yaw (y), pitch (x)
    return Common::MakeVec<float>(in.gyro[2], in.gyro[1], in.gyro[0]);
}
/// ... into the 3DS's: see above (and Azahar's SDL motion, sdl_impl.cpp)
// (x and z swapped from what was inferred: on a real GamePad, tilting it forward came out as a tilt to the left)
Common::Vec3<float> To3DSAccel(const Common::Vec3<float>& pad) {
    return Common::MakeVec(pad.y, pad.z, pad.x) / AccelRawPerG;
}
Common::Vec3<float> To3DSGyro(const Common::Vec3<float>& pad, float raw_per_degree) {
    return Common::MakeVec(-pad.y, -pad.z, -pad.x) / raw_per_degree;
}

/**
 * The gyroscope's scale, measured against gravity: while the GamePad turns slowly (the
 * accelerometer reading about 1 g, so it shows gravity alone), gravity turns in the GamePad's axes
 * as fast as the GamePad turns about the axes across it. Over windows of a quarter of a second: the
 * angle gravity turned through (from the accelerometer) and the raw gyroscope's turn across
 * gravity, integrated; their ratio is raw units per degree. The median of the last windows is used
 * once there are enough of them. Also the gyroscope's offset at rest.
 */
class MotionCalibration {
public:
    void Add(const Common::Vec3<float>& accel, const Common::Vec3<float>& raw_gyro, float dt) {
        const float g = accel.Length() / AccelRawPerG;
        const Common::Vec3<float> gyro = raw_gyro - bias;
        // at rest: the offset
        if (std::abs(g - 1.0f) < 0.03f && (accel - rest_accel).Length() < 0.01f * AccelRawPerG) {
            rest_time += dt;
            rest_sum += raw_gyro;
            rest_n++;
            if (rest_time > 0.5f) {
                bias = rest_sum / static_cast<float>(rest_n);
                rest_time = 0;
                rest_sum = {};
                rest_n = 0;
            }
        } else {
            rest_accel = accel;
            rest_time = 0;
            rest_sum = {};
            rest_n = 0;
        }
        // turning: a window
        if (std::abs(g - 1.0f) > 0.12f) {
            window_time = 0;
            return;
        }
        const Common::Vec3<float> down = accel.Normalized();
        if (window_time == 0) {
            window_start = down;
            window_turn = 0;
        }
        // (the turn across gravity: the gyroscope less its part along gravity)
        const Common::Vec3<float> across = gyro - down * Common::Dot(gyro, down);
        window_turn += across.Length() * dt;
        window_time += dt;
        if (window_time < 0.25f) {
            return;
        }
        const float degrees = std::acos(std::clamp(Common::Dot(window_start, down), -1.0f, 1.0f)) *
                              180.0f / 3.14159265f;
        window_time = 0;
        if (degrees < 10.0f || degrees > 90.0f) {
            return;
        }
        estimates.push_back(window_turn / degrees);
        if (estimates.size() > 31) {
            estimates.pop_front();
        }
        if (estimates.size() >= 5) {
            std::vector<float> sorted(estimates.begin(), estimates.end());
            std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
            const float median = sorted[sorted.size() / 2];
            if (std::abs(median - logged) > 0.1f * logged) {
                LOG_INFO(
                    Input,
                    "Wii U GamePad: gyroscope {:.1f} raw per deg/s (measured against gravity, {} "
                    "turns; the default is {:.1f})",
                    median, estimates.size(), GyroDefaultRawPerDegree);
                logged = median;
            }
            raw_per_degree = median;
        }
    }
    float RawPerDegree() const {
        return raw_per_degree;
    }
    Common::Vec3<float> Bias() const {
        return bias;
    }

private:
    float raw_per_degree = GyroDefaultRawPerDegree, logged = GyroDefaultRawPerDegree;
    Common::Vec3<float> bias{}, rest_accel{}, rest_sum{}, window_start{};
    float rest_time = 0, window_time = 0, window_turn = 0;
    int rest_n = 0;
    std::deque<float> estimates;
};

/// A debugging aid: WIIU_GAMEPAD_PICTURE=file.ppm keeps the picture last sent to the GamePad there
/// (once a second)
void SavePicture(const std::vector<u32>& picture) {
    static const char* path = std::getenv("WIIU_GAMEPAD_PICTURE");
    static auto last = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    if (!path || now - last < std::chrono::seconds(1)) {
        return;
    }
    last = now;
    if (std::FILE* f = std::fopen(path, "wb")) {
        std::fprintf(f, "P6 %u %u 255\n", ScreenWidth, ScreenHeight);
        std::vector<u8> rgb(picture.size() * 3);
        for (std::size_t i = 0; i < picture.size(); i++) {
            rgb[i * 3 + 0] = static_cast<u8>(picture[i] >> 16);
            rgb[i * 3 + 1] = static_cast<u8>(picture[i] >> 8);
            rgb[i * 3 + 2] = static_cast<u8>(picture[i]);
        }
        std::fwrite(rgb.data(), 1, rgb.size(), f);
        std::fclose(f);
    }
}

float Stick(int raw) {
    const float v = std::clamp(raw / StickRange, -1.0f, 1.0f);
    return std::abs(v) < StickDeadzone ? 0.0f : v;
}

} // Anonymous namespace

struct Client::Impl {
    std::thread worker;
    std::atomic<bool> quit{false}, connected{false}, game_running{false}, mic_listening{false};

    mutable std::mutex state_mutex;
    State state;
    Common::Rectangle<u32> touch_area{107, 0, 747, 480};
    MotionCalibration calibration;

    std::mutex frame_mutex;
    std::condition_variable frame_ready;
    std::vector<u32> frame = std::vector<u32>(ScreenWidth * ScreenHeight, 0xFF000000u);
    std::vector<u32> idle = std::vector<u32>(ScreenWidth * ScreenHeight, 0xFF000000u);
    bool fresh = false, idle_changed = true;

    std::mutex audio_mutex;
    std::vector<s16> audio; ///< stereo, 48 kHz, waiting for the stream
    double audio_pos = 0;   ///< (resampling to 48 kHz: where the next output sample falls)
    s16 audio_last[2] = {0, 0};

    std::mutex mic_mutex;
    std::deque<s16> mic;

    std::mutex camera_mutex;
    std::function<void(const u8*, std::size_t)> camera_sink;

    std::mutex nfc_mutex;
    std::function<void(bool, const u8*, std::size_t)> nfc_sink;

    void Run();
    void Session(wupstream* pad);
};

void Client::Impl::Run() {
    while (!quit) {
        // the Azahar app on a GamePad on this network, announcing itself ("AZHR") once a second:
        // looked for two seconds at a time (pairing takes up to about 1.4 s: its announcement, then
        // its screen's refresh measured)
        wupstream* pad = wupstream_open_app(nullptr, 2000, AppTag);
        if (!pad) {
            continue;
        }
        LOG_INFO(Input, "Wii U GamePad: connected");
        Session(pad);
        wupstream_close(pad);
        LOG_INFO(Input, "Wii U GamePad: disconnected");
    }
}

void Client::Impl::Session(wupstream* pad) {
    {
        std::scoped_lock lock{audio_mutex};
        audio.clear();
        audio_pos = 0;
        audio_last[0] = audio_last[1] = 0;
    }
    {
        std::scoped_lock lock{mic_mutex};
        mic.clear();
    }
    connected = true;

    std::vector<u32> picture(ScreenWidth * ScreenHeight, 0xFF000000u);
    std::vector<s16> out, mic_buffer(4096);
    std::vector<u8> camera(100 * 1024);
    bool listening = false, showing_idle = false;
    auto last_input = std::chrono::steady_clock::now();

    // a first picture at once: the GamePad leaves its waiting screen as soon as it is paired
    auto show_idle = [&] {
        {
            std::scoped_lock lock{frame_mutex};
            picture = idle;
            idle_changed = false;
        }
        showing_idle = true;
        SavePicture(picture);
        return wupstream_frame(pad, picture.data(), ScreenWidth * 4, WUPSTREAM_BGRA) == 0;
    };
    if (!game_running && !show_idle()) {
        connected = false;
        return;
    }

    static wupstream_nfc_t nfc_tag; // (924 bytes of tag: off the stack)
    u32 nfc_change = 0;
    while (!quit) {
        wupstream_input_t in;
        if (wupstream_input(pad, &in) != 0) {
            break; // the GamePad has gone (or left the app)
        }

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(std::chrono::duration<float>(now - last_input).count(), 0.1f);
        last_input = now;
        {
            std::scoped_lock lock{state_mutex};
            calibration.Add(PadAccel(in), PadGyro(in), dt);
            state.buttons = in.buttons;
            state.left_stick = Common::MakeVec(Stick(in.lx), Stick(in.ly));
            state.right_stick = Common::MakeVec(Stick(in.rx), Stick(in.ry));
            state.touched = in.touched != 0;
            state.touch_x = static_cast<u32>(in.tx);
            state.touch_y = static_cast<u32>(in.ty);
            state.accel = To3DSAccel(PadAccel(in));
            state.gyro = To3DSGyro(PadGyro(in) - calibration.Bias(), calibration.RawPerDegree());
        }

        // the microphone, while the 3DS listens (the GamePad starts sending it at the first call)
        if (mic_listening) {
            listening = true;
            const int n =
                wupstream_mic(pad, mic_buffer.data(), static_cast<int>(mic_buffer.size()));
            if (n > 0) {
                std::scoped_lock lock{mic_mutex};
                mic.insert(mic.end(), mic_buffer.begin(), mic_buffer.begin() + n);
                while (mic.size() > 48000 / 4) { // (more than a quarter of a second behind)
                    mic.pop_front();
                }
            }
        } else if (listening) {
            listening = false;
            while (wupstream_mic(pad, mic_buffer.data(), static_cast<int>(mic_buffer.size())) > 0) {
            }
        }

        // the camera, while a 3DS camera shows it
        {
            std::scoped_lock lock{camera_mutex};
            if (camera_sink) {
                int n;
                while ((n = wupstream_camera(pad, camera.data(), static_cast<int>(camera.size()))) >
                       0) {
                    camera_sink(camera.data(), static_cast<std::size_t>(n));
                }
            }
        }

        // the NFC reader, while a game runs and someone listens (switched on by the first call): each
        // change once
        if (game_running) {
            std::scoped_lock lock{nfc_mutex};
            if (nfc_sink) {
                const int r = wupstream_nfc(pad, &nfc_tag);
                if (r >= 0 && nfc_tag.change != nfc_change) {
                    nfc_change = nfc_tag.change;
                    nfc_sink(r == 1, nfc_tag.data, r == 1 ? static_cast<std::size_t>(nfc_tag.len) : 0);
                }
            }
        }

        // the sound waiting, to the GamePad's speakers
        {
            std::scoped_lock lock{audio_mutex};
            out.swap(audio);
            audio.clear();
        }
        if (!out.empty()) {
            wupstream_audio(pad, out.data(), static_cast<int>(out.size() / 2));
        }

        // no game: the idle picture (the GamePad keeps it)
        if (!game_running) {
            bool changed;
            {
                std::scoped_lock lock{frame_mutex};
                changed = idle_changed;
            }
            if ((!showing_idle || changed) && !show_idle()) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
            continue;
        }
        showing_idle = false;

        // the next picture; while there is none (paused, a menu open) the GamePad keeps the last
        // one
        {
            std::unique_lock lock{frame_mutex};
            frame_ready.wait_for(lock, std::chrono::milliseconds(8),
                                 [this] { return fresh || quit.load(); });
            if (!fresh) {
                continue;
            }
            picture.swap(frame);
            fresh = false;
        }
        SavePicture(picture);
        if (wupstream_frame(pad, picture.data(), ScreenWidth * 4, WUPSTREAM_BGRA) != 0) {
            break;
        }
    }

    connected = false;
    std::scoped_lock lock{state_mutex};
    state = {};
}

Client::Client() : impl{std::make_unique<Impl>()} {
    impl->worker = std::thread([this] { impl->Run(); });
}

Client::~Client() {
    impl->quit = true;
    impl->frame_ready.notify_all();
    if (impl->worker.joinable()) {
        impl->worker.join();
    }
}

bool Client::IsConnected() const {
    return impl->connected;
}

State Client::GetState() const {
    std::scoped_lock lock{impl->state_mutex};
    return impl->state;
}

void Client::SetTouchArea(const Common::Rectangle<u32>& area) {
    std::scoped_lock lock{impl->state_mutex};
    impl->touch_area = area;
}

Common::Rectangle<u32> Client::GetTouchArea() const {
    std::scoped_lock lock{impl->state_mutex};
    return impl->touch_area;
}

void Client::PushFrame(const u8* bgra, std::size_t stride) {
    if (!impl->connected) {
        return;
    }
    {
        std::scoped_lock lock{impl->frame_mutex};
        for (u32 y = 0; y < ScreenHeight; y++) {
            std::memcpy(&impl->frame[y * ScreenWidth], bgra + y * stride, ScreenWidth * 4);
        }
        impl->fresh = true;
    }
    impl->frame_ready.notify_one();
}

void Client::SetIdlePicture(std::vector<u32> bgra) {
    if (bgra.size() != ScreenWidth * ScreenHeight) {
        return;
    }
    std::scoped_lock lock{impl->frame_mutex};
    impl->idle = std::move(bgra);
    impl->idle_changed = true;
}

void Client::SetGameRunning(bool running) {
    impl->game_running = running;
    impl->frame_ready.notify_one();
}

void Client::PushAudio(const s16* lr, std::size_t frames, u32 sample_rate) {
    if (!impl->connected || frames == 0 || sample_rate == 0) {
        return;
    }
    std::scoped_lock lock{impl->audio_mutex};
    auto& audio = impl->audio;
    if (audio.size() > 48000 / 4 * 2) { // (more than a quarter of a second behind: dropped)
        audio.clear();
    }
    if (sample_rate == 48000) {
        audio.insert(audio.end(), lr, lr + frames * 2);
        return;
    }
    // to 48 kHz, linearly: the GamePad's rate
    const double step = static_cast<double>(sample_rate) / 48000.0;
    const double n = static_cast<double>(frames);
    for (; impl->audio_pos < n; impl->audio_pos += step) {
        const std::size_t i = static_cast<std::size_t>(impl->audio_pos);
        const double f = impl->audio_pos - static_cast<double>(i);
        for (std::size_t c = 0; c < 2; c++) {
            const s16 a = i == 0 ? impl->audio_last[c] : lr[(i - 1) * 2 + c];
            const s16 b = lr[i * 2 + c];
            audio.push_back(static_cast<s16>(a + (b - a) * f));
        }
    }
    impl->audio_pos -= n;
    impl->audio_last[0] = lr[(frames - 1) * 2];
    impl->audio_last[1] = lr[(frames - 1) * 2 + 1];
}

void Client::SetMicListening(bool listening) {
    impl->mic_listening = listening;
    if (!listening) {
        std::scoped_lock lock{impl->mic_mutex};
        impl->mic.clear();
    }
}

std::size_t Client::ReadMic(s16* samples, std::size_t max) {
    std::scoped_lock lock{impl->mic_mutex};
    const std::size_t n = std::min(max, impl->mic.size());
    std::copy_n(impl->mic.begin(), n, samples);
    impl->mic.erase(impl->mic.begin(), impl->mic.begin() + n);
    return n;
}

void Client::SetCameraSink(std::function<void(const u8*, std::size_t)> sink) {
    std::scoped_lock lock{impl->camera_mutex};
    impl->camera_sink = std::move(sink);
}

void Client::SetNfcSink(std::function<void(bool, const u8*, std::size_t)> sink) {
    std::scoped_lock lock{impl->nfc_mutex};
    impl->nfc_sink = std::move(sink);
}

namespace {

std::unique_ptr<Client> client;

class GamePadButton final : public Input::ButtonDevice {
public:
    explicit GamePadButton(u32 mask_, bool connection_) : mask{mask_}, connection{connection_} {}
    bool GetStatus() const override {
        if (!client) {
            return false;
        }
        if (connection) {
            return client->IsConnected();
        }
        return (client->GetState().buttons & mask) != 0;
    }

private:
    u32 mask;
    bool connection;
};

class GamePadAnalog final : public Input::AnalogDevice {
public:
    explicit GamePadAnalog(bool right_) : right{right_} {}
    std::tuple<float, float> GetStatus() const override {
        if (!client) {
            return {0.0f, 0.0f};
        }
        const State s = client->GetState();
        const auto& stick = right ? s.right_stick : s.left_stick;
        return {stick.x, stick.y};
    }

private:
    bool right;
};

class GamePadMotion final : public Input::MotionDevice {
public:
    std::tuple<Common::Vec3<float>, Common::Vec3<float>> GetStatus() const override {
        if (!client || !client->IsConnected()) {
            return {Common::MakeVec(0.0f, -1.0f, 0.0f), {}};
        }
        const State s = client->GetState();
        return {s.accel, s.gyro};
    }
};

class GamePadTouch final : public Input::TouchDevice {
public:
    std::tuple<float, float, bool> GetStatus() const override {
        if (!client) {
            return {0.0f, 0.0f, false};
        }
        const State s = client->GetState();
        const auto area = client->GetTouchArea();
        if (!s.touched || s.touch_x < area.left || s.touch_x >= area.right ||
            s.touch_y < area.top || s.touch_y >= area.bottom) {
            return {0.0f, 0.0f, false}; // (a touch beside the touch screen is not the stylus)
        }
        return {static_cast<float>(s.touch_x - area.left) / (area.right - area.left),
                static_cast<float>(s.touch_y - area.top) / (area.bottom - area.top), true};
    }
};

class ButtonFactory final : public Input::Factory<Input::ButtonDevice> {
public:
    std::unique_ptr<Input::ButtonDevice> Create(const Common::ParamPackage& params) override {
        return std::make_unique<GamePadButton>(static_cast<u32>(params.Get("button", 0)),
                                               params.Get("connected", 0) != 0);
    }
};

class AnalogFactory final : public Input::Factory<Input::AnalogDevice> {
public:
    std::unique_ptr<Input::AnalogDevice> Create(const Common::ParamPackage& params) override {
        return std::make_unique<GamePadAnalog>(params.Get("stick", "left") == "right");
    }
};

class MotionFactory final : public Input::Factory<Input::MotionDevice> {
public:
    std::unique_ptr<Input::MotionDevice> Create(const Common::ParamPackage&) override {
        return std::make_unique<GamePadMotion>();
    }
};

class TouchFactory final : public Input::Factory<Input::TouchDevice> {
public:
    std::unique_ptr<Input::TouchDevice> Create(const Common::ParamPackage&) override {
        return std::make_unique<GamePadTouch>();
    }
};

constexpr char Engine[] = "wiiu_gamepad";

} // Anonymous namespace

Client* Get() {
    return client.get();
}

void Init() {
    client = std::make_unique<Client>();
    Input::RegisterFactory<Input::ButtonDevice>(Engine, std::make_shared<ButtonFactory>());
    Input::RegisterFactory<Input::AnalogDevice>(Engine, std::make_shared<AnalogFactory>());
    Input::RegisterFactory<Input::MotionDevice>(Engine, std::make_shared<MotionFactory>());
    Input::RegisterFactory<Input::TouchDevice>(Engine, std::make_shared<TouchFactory>());
}

void Shutdown() {
    Input::UnregisterFactory<Input::ButtonDevice>(Engine);
    Input::UnregisterFactory<Input::AnalogDevice>(Engine);
    Input::UnregisterFactory<Input::MotionDevice>(Engine);
    Input::UnregisterFactory<Input::TouchDevice>(Engine);
    client.reset();
}

} // namespace InputCommon::WiiUGamePad
