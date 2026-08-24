#pragma once

#include "core/CommandState.hpp"

#include <array>
#include <cstdint>

namespace piggy::audio {

// Realtime, instance-owned subset of SampleInstrument's per-voice processing:
// CRSH quantization/predrive and its resonant low-pass state. Parameters retain
// Piggy's byte-domain command meanings.
class InstrumentEffects {
public:
    void reset() noexcept;
    void configure(std::uint8_t cutoff, std::uint8_t resonance,
                   std::uint8_t crushBits,
                   std::uint8_t crushDrive) noexcept;
    void configureFeedback(std::uint8_t mix, std::uint8_t tune) noexcept;
    void rampCutoff(std::uint8_t target, std::uint32_t frames) noexcept;
    void rampResonance(std::uint8_t target, std::uint32_t frames) noexcept;
    void rampFeedbackMix(std::uint8_t target, std::uint32_t frames) noexcept;
    void rampFeedbackTune(std::uint8_t target, std::uint32_t frames) noexcept;
    bool processCommand(const piggy::host::CommandCell& command) noexcept;
    void process(float* left, float* right, std::uint32_t frames) noexcept;

    std::uint8_t cutoff() const noexcept { return cutoff_; }
    std::uint8_t resonance() const noexcept { return resonance_; }
    std::uint8_t crushBits() const noexcept { return crushBits_; }
    std::uint8_t feedbackMix() const noexcept { return feedbackMix_; }
    std::uint8_t feedbackTune() const noexcept { return feedbackTune_; }

private:
    struct ByteRamp {
        double current = 0.0;
        double target = 0.0;
        double increment = 0.0;
        std::uint32_t remaining = 0;
    };
    static void startRamp(ByteRamp& ramp, std::uint8_t current,
                          std::uint8_t target, std::uint32_t frames) noexcept;
    static std::uint8_t advanceRamp(ByteRamp& ramp,
                                    std::uint8_t current) noexcept;
    std::uint8_t cutoff_ = 0xFF;
    std::uint8_t resonance_ = 0;
    std::uint8_t crushBits_ = 16;
    std::uint8_t crushDrive_ = 0xFF;
    std::uint8_t feedbackMix_ = 0;
    std::uint8_t feedbackTune_ = 0xb0;
    std::array<float, 3500 * 2> feedback_{};
    std::size_t feedbackPosition_ = 0;
    ByteRamp cutoffRamp_{};
    ByteRamp resonanceRamp_{};
    ByteRamp feedbackMixRamp_{};
    ByteRamp feedbackTuneRamp_{};
    float filterHeight_[2]{};
    float filterSpeed_[2]{};
};

} // namespace piggy::audio
