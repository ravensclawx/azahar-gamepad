// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#pragma once

#include <memory>
#include "audio_core/input.h"
#include "common/common_types.h"

namespace AudioCore {

/**
 * A microphone outside the audio inputs (e.g. a Wii U GamePad's) that stands in for the configured
 * one while it is available and wanted: the frontend sets it, the configured input is read whenever
 * it is not.
 */
class ExternalMicrophone {
public:
    virtual ~ExternalMicrophone() = default;

    /// Whether it is there and should be used now
    virtual bool IsAvailable() = 0;

    /// The emulated application listens (true) or stops listening (false)
    virtual void SetListening(bool listening) = 0;

    /// The samples waiting: 16-bit mono at SampleRate; returns how many were read
    virtual std::size_t Read(s16* samples, std::size_t max) = 0;

    static constexpr u32 SampleRate = 48000;
};

/// Sets (or, with null, removes) the external microphone
void SetExternalMicrophone(std::shared_ptr<ExternalMicrophone> microphone);

/// The input, read only while no external microphone is available
std::unique_ptr<Input> WithExternalMicrophone(std::unique_ptr<Input> input);

} // namespace AudioCore
