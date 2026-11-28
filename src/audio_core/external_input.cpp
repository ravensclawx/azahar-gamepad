// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#include <mutex>
#include <vector>
#include "audio_core/external_input.h"

namespace AudioCore {

namespace {

std::mutex external_mutex;
std::shared_ptr<ExternalMicrophone> external;

std::shared_ptr<ExternalMicrophone> GetExternal() {
    std::scoped_lock lock{external_mutex};
    return external;
}

class ExternalInput final : public Input {
public:
    explicit ExternalInput(std::unique_ptr<Input> input_) : input{std::move(input_)} {}

    ~ExternalInput() override {
        if (is_sampling) {
            StopSampling();
        }
    }

    void StartSampling(const InputParameters& params) override {
        parameters = params;
        is_sampling = true;
        position = 0;
        last = 0;
        input->StartSampling(params);
        if (auto mic = GetExternal()) {
            mic->SetListening(true);
        }
    }

    void StopSampling() override {
        is_sampling = false;
        input->StopSampling();
        if (auto mic = GetExternal()) {
            mic->SetListening(false);
        }
    }

    bool IsSampling() override {
        return is_sampling;
    }

    void AdjustSampleRate(u32 sample_rate) override {
        parameters.sample_rate = sample_rate;
        input->AdjustSampleRate(sample_rate);
    }

    Samples Read() override {
        const auto mic = GetExternal();
        if (!mic || !mic->IsAvailable()) {
            return input->Read();
        }
        // (the configured input's samples meanwhile: dropped)
        input->Read();
        mic->SetListening(true);

        std::vector<s16> in(4096);
        in.resize(mic->Read(in.data(), in.size()));
        Samples out;
        if (in.empty() || parameters.sample_rate == 0) {
            return out;
        }
        // to the rate the application asked for, linearly; then its sample size and sign
        const double step =
            static_cast<double>(ExternalMicrophone::SampleRate) / parameters.sample_rate;
        const bool is_unsigned = parameters.sign == Signedness::Unsigned;
        const double n = static_cast<double>(in.size());
        for (; position < n; position += step) {
            const std::size_t i = static_cast<std::size_t>(position);
            const double f = position - static_cast<double>(i);
            const s16 a = i == 0 ? last : in[i - 1];
            const s16 v = static_cast<s16>(a + (in[i] - a) * f);
            if (parameters.sample_size == 8) {
                const u8 b = static_cast<u8>(static_cast<u16>(v) >> 8);
                out.push_back(is_unsigned ? static_cast<u8>(b ^ 0x80) : b);
            } else {
                const u16 w = is_unsigned ? static_cast<u16>(v ^ 0x8000) : static_cast<u16>(v);
                out.push_back(static_cast<u8>(w & 0xFF));
                out.push_back(static_cast<u8>(w >> 8));
            }
        }
        position -= n;
        last = in.back();
        return out;
    }

private:
    std::unique_ptr<Input> input;
    bool is_sampling = false;
    double position = 0; ///< (resampling: where the next output sample falls)
    s16 last = 0;
};

} // Anonymous namespace

void SetExternalMicrophone(std::shared_ptr<ExternalMicrophone> microphone) {
    std::scoped_lock lock{external_mutex};
    external = std::move(microphone);
}

std::unique_ptr<Input> WithExternalMicrophone(std::unique_ptr<Input> input) {
    return std::make_unique<ExternalInput>(std::move(input));
}

} // namespace AudioCore
