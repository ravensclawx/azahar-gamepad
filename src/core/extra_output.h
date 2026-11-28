// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#pragma once

#include "audio_core/dsp_interface.h"
#include "core/frontend/framebuffer_layout.h"
#include "video_core/renderer_base.h"

namespace Core {

/**
 * Another place the emulated 3DS's screens and sound go to besides the computer's (e.g. a Wii U
 * GamePad), set with System::SetExtraOutput. The system hands it to every renderer and DSP it
 * creates, so it lasts across resets.
 */
struct ExtraOutput {
    /// The screens of every frame, drawn into this layout (RendererBase::SetFrameOutput); none if
    /// empty
    Layout::FramebufferLayout layout{};
    bool linear_filtering = false;
    VideoCore::RendererBase::FrameOutputCallback frame;

    /// The sound as the computer plays it (DspInterface::SetOutputTap); none if empty
    AudioCore::DspInterface::OutputTap sound;
};

} // namespace Core
