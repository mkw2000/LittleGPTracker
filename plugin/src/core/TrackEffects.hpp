#pragma once

#include "core/CommandState.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace piggy::audio {

// Float host-port of the custom fork's per-track echo, chorus/flanger, and
// compact Schroeder reverb. All delay storage is allocated by prepare().
class TrackEffects {
public:
    bool prepare(double sampleRate);
    void reset() noexcept;
    bool processCommand(const piggy::host::CommandCell& command) noexcept;
    void setInstrumentEcho(std::uint8_t send,
                           std::uint8_t delaySixteenths,
                           std::uint8_t feedback,
                           bool pingPong) noexcept;

    void process(float* left, float* right, std::uint32_t frames,
                 bool hasInput, std::uint32_t stepFrames) noexcept;

private:
    struct MonoDelay {
        std::vector<float> samples;
        std::size_t position = 0;
    };

    float readModulated(std::size_t channel, double delayFrames) const noexcept;
    float processComb(MonoDelay& delay, float input) noexcept;
    float processAllpass(MonoDelay& delay, float input) noexcept;
    static float byteGain(std::uint8_t value) noexcept;

    double sampleRate_ = 44100.0;
    std::vector<float> echo_;
    std::size_t echoPosition_ = 0;
    std::uint8_t echoSend_ = 0;
    std::uint8_t echoFeedback_ = 0x80;
    std::uint16_t echoDelaySixteenths_ = 0x20;
    bool echoPingPong_ = false;
    std::uint32_t echoTailFrames_ = 0;

    std::vector<float> modulation_;
    std::size_t modulationPosition_ = 0;
    int modulationMode_ = 0;
    std::uint8_t modulationAmount_ = 0;
    double modulationPhase_ = 0.0;
    std::uint32_t modulationTailFrames_ = 0;

    std::array<std::array<MonoDelay, 2>, 2> comb_{};
    std::array<MonoDelay, 2> allpass_{};
    std::uint8_t reverbSend_ = 0;
    std::uint32_t reverbTailFrames_ = 0;
};

} // namespace piggy::audio
