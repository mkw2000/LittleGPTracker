#include "core/InstrumentEffects.hpp"

#include <algorithm>
#include <cmath>

namespace piggy::audio {

void InstrumentEffects::reset() noexcept
{
    cutoff_ = 0xFF;
    resonance_ = 0;
    crushBits_ = 16;
    crushDrive_ = 0xFF;
    filterHeight_[0] = filterHeight_[1] = 0.0f;
    filterSpeed_[0] = filterSpeed_[1] = 0.0f;
}

void InstrumentEffects::configure(std::uint8_t cutoff,
                                  std::uint8_t resonance,
                                  std::uint8_t crushBits,
                                  std::uint8_t crushDrive) noexcept
{
    cutoff_ = cutoff;
    resonance_ = resonance;
    crushBits_ = std::clamp<std::uint8_t>(crushBits, 1, 16);
    crushDrive_ = crushDrive;
}

bool InstrumentEffects::processCommand(
    const piggy::host::CommandCell& command) noexcept
{
    const std::uint8_t low = static_cast<std::uint8_t>(command.parameter);
    const std::uint8_t high = static_cast<std::uint8_t>(
        command.parameter >> 8);
    if (command.is("FLTR")) {
        cutoff_ = high;
        resonance_ = low;
    } else if (command.is("FCUT")) {
        cutoff_ = low;
    } else if (command.is("FRES")) {
        resonance_ = low;
    } else if (command.is("CRSH")) {
        if (high != 0) crushDrive_ = high;
        const std::uint8_t bits = low & 0x0F;
        if (bits != 0) crushBits_ = bits;
    } else {
        return false;
    }
    return true;
}

void InstrumentEffects::process(float* left, float* right,
                                std::uint32_t frames) noexcept
{
    if (left == nullptr || right == nullptr) return;
    const float drive = crushDrive_ / 255.0f;
    const int shift = 16 - std::clamp<int>(crushBits_, 1, 16);
    const float quantum = std::ldexp(1.0f, shift) / 32768.0f;
    const float cutoff = cutoff_ / 255.0f;
    const float frequency = cutoff * cutoff;
    const float inverseResonance = 1.0f - resonance_ / 255.0f;
    const float inertia = 1.0f - inverseResonance * inverseResonance *
        inverseResonance;
    const bool filtering = cutoff_ != 0xFF || resonance_ != 0;

    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        float* channels[2] = {left + frame, right + frame};
        for (int channel = 0; channel < 2; ++channel) {
            float sample = *channels[channel] * drive;
            if (shift != 0)
                sample = std::trunc(sample / quantum) * quantum;
            if (filtering) {
                const float difference = sample - filterHeight_[channel];
                filterSpeed_[channel] = filterSpeed_[channel] * inertia +
                                        difference * frequency;
                filterHeight_[channel] += filterSpeed_[channel];
                sample = filterHeight_[channel];
            }
            *channels[channel] = sample;
        }
    }
}

} // namespace piggy::audio
