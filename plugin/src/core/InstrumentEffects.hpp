#pragma once

#include "core/CommandState.hpp"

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
    bool processCommand(const piggy::host::CommandCell& command) noexcept;
    void process(float* left, float* right, std::uint32_t frames) noexcept;

    std::uint8_t cutoff() const noexcept { return cutoff_; }
    std::uint8_t resonance() const noexcept { return resonance_; }
    std::uint8_t crushBits() const noexcept { return crushBits_; }

private:
    std::uint8_t cutoff_ = 0xFF;
    std::uint8_t resonance_ = 0;
    std::uint8_t crushBits_ = 16;
    std::uint8_t crushDrive_ = 0xFF;
    float filterHeight_[2]{};
    float filterSpeed_[2]{};
};

} // namespace piggy::audio
