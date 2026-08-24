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
    feedbackMix_ = 0;
    feedbackTune_ = 0xb0;
    feedback_.fill(0.0f);
    feedbackPosition_ = 0;
    cutoffRamp_.remaining = resonanceRamp_.remaining = 0;
    feedbackMixRamp_.remaining = feedbackTuneRamp_.remaining = 0;
    filterHeight_[0] = filterHeight_[1] = 0.0f;
    filterSpeed_[0] = filterSpeed_[1] = 0.0f;
}

void InstrumentEffects::configureFeedback(std::uint8_t mix,
                                          std::uint8_t tune) noexcept
{
    feedbackMix_ = mix;
    feedbackTune_ = tune;
}

void InstrumentEffects::startRamp(ByteRamp& ramp, std::uint8_t current,
                                  std::uint8_t target,
                                  std::uint32_t frames) noexcept
{
    if (frames == 0) {
        ramp.current = ramp.target = target;
        ramp.increment = 0.0;
        ramp.remaining = 0;
        return;
    }
    ramp.current = current;
    ramp.target = target;
    ramp.increment = (ramp.target - ramp.current) / frames;
    ramp.remaining = frames;
}

std::uint8_t InstrumentEffects::advanceRamp(ByteRamp& ramp,
                                            std::uint8_t current) noexcept
{
    if (ramp.remaining == 0) return current;
    ramp.current += ramp.increment;
    if (--ramp.remaining == 0) ramp.current = ramp.target;
    return static_cast<std::uint8_t>(std::clamp<int>(
        static_cast<int>(std::lround(ramp.current)), 0, 255));
}

void InstrumentEffects::rampCutoff(std::uint8_t target,
                                   std::uint32_t frames) noexcept
{
    startRamp(cutoffRamp_, cutoff_, target, frames);
    if (frames == 0) cutoff_ = target;
}

void InstrumentEffects::rampResonance(std::uint8_t target,
                                      std::uint32_t frames) noexcept
{
    startRamp(resonanceRamp_, resonance_, target, frames);
    if (frames == 0) resonance_ = target;
}

void InstrumentEffects::rampFeedbackMix(std::uint8_t target,
                                        std::uint32_t frames) noexcept
{
    startRamp(feedbackMixRamp_, feedbackMix_, target, frames);
    if (frames == 0) feedbackMix_ = target;
}

void InstrumentEffects::rampFeedbackTune(std::uint8_t target,
                                         std::uint32_t frames) noexcept
{
    startRamp(feedbackTuneRamp_, feedbackTune_, target, frames);
    if (frames == 0) feedbackTune_ = target;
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
    } else if (command.is("FBMX")) {
        feedbackMix_ = low;
        feedbackMixRamp_.remaining = 0;
    } else if (command.is("FBTN")) {
        feedbackTune_ = low;
        feedbackTuneRamp_.remaining = 0;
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
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        cutoff_ = advanceRamp(cutoffRamp_, cutoff_);
        resonance_ = advanceRamp(resonanceRamp_, resonance_);
        feedbackMix_ = advanceRamp(feedbackMixRamp_, feedbackMix_);
        feedbackTune_ = advanceRamp(feedbackTuneRamp_, feedbackTune_);
        const float cutoff = cutoff_ / 255.0f;
        const float frequency = cutoff * cutoff;
        const float inverseResonance = 1.0f - resonance_ / 255.0f;
        const float inertia = 1.0f - inverseResonance * inverseResonance *
            inverseResonance;
        const bool filtering = cutoff_ != 0xFF || resonance_ != 0;
        const std::size_t delay = std::min<std::size_t>(3499,
            feedbackTune_ < 0x80 ? feedbackTune_ + 1 :
                                   feedbackTune_ * 10 + 1);
        const std::size_t readPosition =
            (feedbackPosition_ + 3500 - delay) % 3500;
        const float feedbackGain = feedbackMix_ / 255.0f * 4.0f;
        float* channels[2] = {left + frame, right + frame};
        for (int channel = 0; channel < 2; ++channel) {
            float sample = *channels[channel];
            if (feedbackMix_ != 0)
                sample += std::clamp(feedback_[readPosition * 2 + channel],
                                     -0.25f, 0.25f) * feedbackGain;
            feedback_[feedbackPosition_ * 2 + channel] = sample;
            sample *= drive;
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
        if (++feedbackPosition_ == 3500) feedbackPosition_ = 0;
    }
}

} // namespace piggy::audio
