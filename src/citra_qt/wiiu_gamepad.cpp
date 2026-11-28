// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>
#include <QFont>
#include <QImage>
#include <QObject>
#include <QPainter>
#include "audio_core/external_input.h"
#include "citra_qt/wiiu_gamepad.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/extra_output.h"
#include "input_common/wiiu_gamepad/wiiu_gamepad.h"

namespace WiiUGamePad {

namespace {

using InputCommon::WiiUGamePad::Client;
using InputCommon::WiiUGamePad::ScreenHeight;
using InputCommon::WiiUGamePad::ScreenWidth;

constexpr u32 TopScreenWidth = 400;
constexpr u32 BottomScreenWidth = 320;
constexpr u32 ScreenHeight3DS = 240;

/// The GamePad's microphone as the 3DS's, while it is connected (Use the GamePad's microphone)
class GamePadMicrophone final : public AudioCore::ExternalMicrophone {
public:
    bool IsAvailable() override {
        const Client* client = InputCommon::WiiUGamePad::Get();
        return client && client->IsConnected() &&
               Settings::values.wiiu_gamepad_microphone.GetValue();
    }
    void SetListening(bool listening) override {
        if (Client* client = InputCommon::WiiUGamePad::Get()) {
            client->SetMicListening(listening);
        }
    }
    std::size_t Read(s16* samples, std::size_t max) override {
        Client* client = InputCommon::WiiUGamePad::Get();
        return client ? client->ReadMic(samples, max) : 0;
    }
};

/**
 * Where the 3DS's screens are on the GamePad: the bottom screen alone (Bottom Screen) or both, the top one on the
 * left (Side by Side), as large as fits, or (Use Integer Scaling) the largest whole multiple of their size; centred
 */
Layout::FramebufferLayout GamePadLayout() {
    const bool both = Settings::values.wiiu_gamepad_screen_layout.GetValue() ==
                      Settings::GamePadScreenLayout::SideBySide;
    const u32 width = both ? TopScreenWidth + BottomScreenWidth : BottomScreenWidth;
    double scale = std::min(static_cast<double>(ScreenWidth) / width,
                            static_cast<double>(ScreenHeight) / ScreenHeight3DS);
    if (Settings::values.wiiu_gamepad_integer_scaling.GetValue()) {
        scale = std::max(1.0, std::floor(scale));
    }
    const u32 top_w = static_cast<u32>(TopScreenWidth * scale + 0.5);
    const u32 bottom_w = static_cast<u32>(BottomScreenWidth * scale + 0.5);
    const u32 h = static_cast<u32>(ScreenHeight3DS * scale + 0.5);
    const u32 x = (ScreenWidth - (both ? top_w + bottom_w : bottom_w)) / 2;
    const u32 y = (ScreenHeight - h) / 2;

    Layout::FramebufferLayout layout{};
    layout.width = ScreenWidth;
    layout.height = ScreenHeight;
    layout.top_screen_enabled = both;
    layout.bottom_screen_enabled = true;
    layout.top_screen = {x, y, x + top_w, y + h};
    layout.bottom_screen = both ? Common::Rectangle<u32>{x + top_w, y, x + top_w + bottom_w, y + h}
                                : Common::Rectangle<u32>{x, y, x + bottom_w, y + h};
    layout.is_rotated = true;
    layout.render_3d_mode = Settings::StereoRenderOption::Off;
    return layout;
}

/**
 * Azahar's picture on the GamePad while no game runs: black, Azahar's logo, and under it what to do (as the GamePad
 * app's waiting screen is laid out: gamepad/waiting.h)
 */
std::vector<u32> IdlePicture() {
    QImage image(ScreenWidth, ScreenHeight, QImage::Format_RGB32);
    image.fill(Qt::black);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const int logo_size = 192, gap = 28, line = 28;
    const int top = (ScreenHeight - (logo_size + gap + 2 * line + 4)) / 2;
    const QImage logo = QImage(QStringLiteral(":/icons/default/256x256/azahar.png"))
                            .scaled(logo_size, logo_size, Qt::KeepAspectRatio,
                                    Qt::SmoothTransformation);
    painter.drawImage((ScreenWidth - logo.width()) / 2, top, logo);
    QFont font = painter.font();
    font.setPixelSize(24);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(Qt::white);
    const int text_top = top + logo_size + gap;
    painter.drawText(QRect(0, text_top, ScreenWidth, line), Qt::AlignCenter,
                     QObject::tr("File > Load File..."));
    painter.drawText(QRect(0, text_top + line + 4, ScreenWidth, line), Qt::AlignCenter,
                     QObject::tr("to get started"));
    painter.end();

    std::vector<u32> pixels(ScreenWidth * ScreenHeight);
    for (u32 row = 0; row < ScreenHeight; row++) {
        std::memcpy(&pixels[row * ScreenWidth], image.constScanLine(row), ScreenWidth * 4);
    }
    return pixels;
}

} // Anonymous namespace

void Init(Core::System& system) {
    AudioCore::SetExternalMicrophone(std::make_shared<GamePadMicrophone>());
    if (Client* client = InputCommon::WiiUGamePad::Get()) {
        client->SetIdlePicture(IdlePicture());
    }
    Update(system, false);
}

void Update(Core::System& system, bool game_running) {
    Client* client = InputCommon::WiiUGamePad::Get();
    if (!client) {
        return;
    }
    auto output = std::make_shared<Core::ExtraOutput>();
    output->layout = GamePadLayout();
    output->linear_filtering = Settings::values.wiiu_gamepad_linear_filtering.GetValue() &&
                               !Settings::values.wiiu_gamepad_integer_scaling.GetValue();
    output->frame = [](const u8* bgra, u32, u32, std::size_t stride) {
        if (Client* c = InputCommon::WiiUGamePad::Get(); c && c->IsConnected()) {
            c->PushFrame(bgra, stride);
        }
    };
    // the sound on the GamePad's speakers, and on the computer's too or not (Sound Output)
    output->sound = [](const s16* frames, std::size_t num_frames, u32 sample_rate) {
        Client* c = InputCommon::WiiUGamePad::Get();
        if (!c || !c->IsConnected()) {
            return false;
        }
        const auto where = Settings::values.wiiu_gamepad_sound_output.GetValue();
        if (where != Settings::GamePadSoundOutput::Computer) {
            c->PushAudio(frames, num_frames, sample_rate);
        }
        return where == Settings::GamePadSoundOutput::GamePad;
    };
    client->SetTouchArea(output->layout.bottom_screen);
    system.SetExtraOutput(std::move(output));
    client->SetGameRunning(game_running);
}

bool IsConnected() {
    const Client* client = InputCommon::WiiUGamePad::Get();
    return client && client->IsConnected();
}

} // namespace WiiUGamePad
