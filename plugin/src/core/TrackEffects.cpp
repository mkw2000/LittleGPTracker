#include "core/TrackEffects.hpp"

#include <algorithm>
#include <cmath>

namespace piggy::audio {
namespace {

constexpr double kPi = 3.14159265358979323846;

std::size_t scaledLength(int base, double sampleRate, int spread = 0)
{
    return static_cast<std::size_t>(std::max(
        1.0, std::round(base * sampleRate / 44100.0) + spread));
}

} // namespace

bool TrackEffects::prepare(double sampleRate)
{
    if (!std::isfinite(sampleRate) || sampleRate < 1000.0) return false;
    sampleRate_ = sampleRate;
    echo_.assign(static_cast<std::size_t>(sampleRate_ * 2.0) * 2, 0.0f);
    modulation_.assign(
        (static_cast<std::size_t>(sampleRate_ * 0.064) + 2) * 2, 0.0f);

    constexpr int baseLengths[2] = {1116, 1356};
    for (std::size_t channel = 0; channel < 2; ++channel) {
        const int spread = channel == 0
            ? 0 : static_cast<int>(scaledLength(23, sampleRate_));
        for (std::size_t index = 0; index < 2; ++index)
            comb_[channel][index].samples.assign(
                scaledLength(baseLengths[index], sampleRate_, spread), 0.0f);
        allpass_[channel].samples.assign(
            scaledLength(556, sampleRate_, spread), 0.0f);
    }
    reset();
    return true;
}

void TrackEffects::reset() noexcept
{
    std::fill(echo_.begin(), echo_.end(), 0.0f);
    std::fill(modulation_.begin(), modulation_.end(), 0.0f);
    for (auto& channel : comb_)
        for (MonoDelay& delay : channel) {
            std::fill(delay.samples.begin(), delay.samples.end(), 0.0f);
            delay.position = 0;
        }
    for (MonoDelay& delay : allpass_) {
        std::fill(delay.samples.begin(), delay.samples.end(), 0.0f);
        delay.position = 0;
    }
    echoPosition_ = 0;
    echoSend_ = 0;
    echoFeedback_ = 0x80;
    echoDelaySixteenths_ = 0x20;
    echoTailFrames_ = 0;
    modulationPosition_ = 0;
    modulationMode_ = 0;
    modulationAmount_ = 0;
    modulationPhase_ = 0.0;
    modulationTailFrames_ = 0;
    reverbSend_ = 0;
    reverbTailFrames_ = 0;
}

float TrackEffects::byteGain(std::uint8_t value) noexcept
{
    return value == 0xFF ? 1.0f : value / 255.0f;
}

bool TrackEffects::processCommand(
    const piggy::host::CommandCell& command) noexcept
{
    const std::uint8_t value = static_cast<std::uint8_t>(command.parameter);
    if (command.is("ECHO")) {
        echoSend_ = value;
    } else if (command.is("ETIM")) {
        echoDelaySixteenths_ = value == 0 ? 16 : value * 16;
    } else if (command.is("EFBK")) {
        echoFeedback_ = value;
    } else if (command.is("CHOR")) {
        modulationMode_ = value == 0 && modulationMode_ == 1 ? 0 : 1;
        modulationAmount_ = value;
    } else if (command.is("FLNG")) {
        modulationMode_ = value == 0 && modulationMode_ == 2 ? 0 : 2;
        modulationAmount_ = value;
    } else if (command.is("RVRB")) {
        reverbSend_ = value;
    } else {
        return false;
    }
    return true;
}

void TrackEffects::setInstrumentEcho(std::uint8_t send,
                                     std::uint8_t delaySixteenths,
                                     std::uint8_t feedback,
                                     bool pingPong) noexcept
{
    echoSend_ = send;
    echoDelaySixteenths_ = delaySixteenths == 0 ? 1 : delaySixteenths;
    echoFeedback_ = feedback;
    echoPingPong_ = pingPong;
}

float TrackEffects::readModulated(std::size_t channel,
                                  double delayFrames) const noexcept
{
    const std::size_t capacity = modulation_.size() / 2;
    delayFrames = std::max(1.0, std::min(
        delayFrames, static_cast<double>(capacity - 1)));
    const std::size_t whole = static_cast<std::size_t>(delayFrames);
    const float fraction = static_cast<float>(delayFrames - whole);
    const std::size_t newer = (modulationPosition_ + capacity - whole) % capacity;
    const std::size_t older = (newer + capacity - 1) % capacity;
    const float a = modulation_[newer * 2 + channel];
    const float b = modulation_[older * 2 + channel];
    return a + (b - a) * fraction;
}

float TrackEffects::processComb(MonoDelay& delay, float input) noexcept
{
    const float output = delay.samples[delay.position];
    delay.samples[delay.position] = std::clamp(input + output * 0.72f,
                                               -1.0f, 1.0f);
    if (++delay.position == delay.samples.size()) delay.position = 0;
    return output;
}

float TrackEffects::processAllpass(MonoDelay& delay, float input) noexcept
{
    const float delayed = delay.samples[delay.position];
    const float output = delayed - input;
    delay.samples[delay.position] = std::clamp(
        input + delayed * 0.5f, -1.0f, 1.0f);
    if (++delay.position == delay.samples.size()) delay.position = 0;
    return output;
}

void TrackEffects::process(float* left, float* right, std::uint32_t frames,
                           bool hasInput, std::uint32_t stepFrames) noexcept
{
    if (left == nullptr || right == nullptr || frames == 0 || echo_.empty())
        return;
    if (hasInput && echoSend_ != 0)
        echoTailFrames_ = static_cast<std::uint32_t>(sampleRate_ * 4.0);
    if (hasInput && modulationMode_ != 0)
        modulationTailFrames_ = static_cast<std::uint32_t>(sampleRate_ * 0.2);
    if (hasInput && reverbSend_ != 0)
        reverbTailFrames_ = static_cast<std::uint32_t>(sampleRate_ * 3.0);

    const bool echoActive = echoSend_ != 0 || echoTailFrames_ != 0;
    const bool modulationActive = modulationMode_ != 0 &&
        (hasInput || modulationTailFrames_ != 0);
    const bool reverbActive = reverbSend_ != 0 || reverbTailFrames_ != 0;
    if (!echoActive && !modulationActive && !reverbActive) return;

    const std::size_t echoCapacity = echo_.size() / 2;
    const std::size_t echoDelay = std::max<std::size_t>(1,
        std::min<std::size_t>(echoCapacity - 1,
            (static_cast<std::uint64_t>(std::max(1U, stepFrames)) *
             echoDelaySixteenths_ + 8) / 16));
    const float echoSend = byteGain(echoSend_);
    const float echoFeedback = byteGain(echoFeedback_) * 0.95f;
    const float modulationWet = byteGain(modulationAmount_);
    const double modulationRate = modulationMode_ == 1 ? 0.35 : 0.20;
    const double modulationBase = sampleRate_ *
        (modulationMode_ == 1 ? 0.020 : 0.0025);
    const double modulationDepth = sampleRate_ *
        (modulationMode_ == 1 ? 0.008 : 0.002);

    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        const float dryLeft = left[frame];
        const float dryRight = right[frame];
        float outputLeft = dryLeft;
        float outputRight = dryRight;

        if (echoActive) {
            const std::size_t read =
                (echoPosition_ + echoCapacity - echoDelay) % echoCapacity;
            const float delayedLeft = echo_[read * 2];
            const float delayedRight = echo_[read * 2 + 1];
            outputLeft += delayedLeft;
            outputRight += delayedRight;
            echo_[echoPosition_ * 2] = std::clamp(
                dryLeft * echoSend +
                (echoPingPong_ ? delayedRight : delayedLeft) * echoFeedback,
                -1.0f, 1.0f);
            echo_[echoPosition_ * 2 + 1] = std::clamp(
                dryRight * echoSend +
                (echoPingPong_ ? delayedLeft : delayedRight) * echoFeedback,
                -1.0f, 1.0f);
            if (++echoPosition_ == echoCapacity) echoPosition_ = 0;
        }

        if (modulationActive) {
            const double triangle = 1.0 - std::abs(
                2.0 * modulationPhase_ - 1.0);
            const float delayedLeft = readModulated(
                0, modulationBase + modulationDepth * triangle);
            const float delayedRight = readModulated(
                1, modulationBase + modulationDepth * (1.0 - triangle));
            outputLeft += delayedLeft * modulationWet;
            outputRight += delayedRight * modulationWet;
            const float feedback = modulationMode_ == 2 ? 0.35f : 0.0f;
            modulation_[modulationPosition_ * 2] = std::clamp(
                dryLeft + delayedLeft * feedback, -1.0f, 1.0f);
            modulation_[modulationPosition_ * 2 + 1] = std::clamp(
                dryRight + delayedRight * feedback, -1.0f, 1.0f);
            if (++modulationPosition_ == modulation_.size() / 2)
                modulationPosition_ = 0;
            modulationPhase_ += modulationRate / sampleRate_;
            if (modulationPhase_ >= 1.0) modulationPhase_ -= 1.0;
        }

        if (reverbActive) {
            const float sentLeft = dryLeft * byteGain(reverbSend_);
            const float sentRight = dryRight * byteGain(reverbSend_);
            float combLeft = (processComb(comb_[0][0], sentLeft) +
                              processComb(comb_[0][1], sentLeft)) * 0.5f;
            float combRight = (processComb(comb_[1][0], sentRight) +
                               processComb(comb_[1][1], sentRight)) * 0.5f;
            outputLeft += processAllpass(allpass_[0], combLeft) * 0.60f;
            outputRight += processAllpass(allpass_[1], combRight) * 0.60f;
        }

        left[frame] = outputLeft;
        right[frame] = outputRight;
        if (!hasInput) {
            if (echoTailFrames_ != 0) --echoTailFrames_;
            if (modulationTailFrames_ != 0) --modulationTailFrames_;
            if (reverbTailFrames_ != 0) --reverbTailFrames_;
        }
    }
}

} // namespace piggy::audio
