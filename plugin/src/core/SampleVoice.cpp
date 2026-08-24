#include "core/SampleVoice.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace piggy::audio {
namespace {

constexpr double kMinimumSampleRate = 1000.0;
constexpr double kPcmScale = 1.0 / 32768.0;
constexpr double kPiggyVolumeScale = 1.0 / 256.0;
constexpr int kMaximumPiggyPan = 0xfe;

std::int64_t clampFrame(std::int64_t frame, std::int64_t low,
                        std::int64_t high) noexcept
{
    return std::max(low, std::min(frame, high));
}

float piggyPanGain(int tableIndex) noexcept
{
    tableIndex = std::max(0, std::min(tableIndex, kMaximumPiggyPan));

    // SampleInstrumentDatas.h stores trunc(sqrt(index / 254) * 32768)
    // as a Q15 table. Recreating it here avoids a mutable process-global table
    // while retaining its exact quantization.
    const double unquantized = std::sqrt(
        static_cast<double>(tableIndex) /
        static_cast<double>(kMaximumPiggyPan));
    const int q15 = static_cast<int>(unquantized * 32768.0);
    return static_cast<float>(q15) / 32768.0f;
}

} // namespace

bool PcmSampleView::valid() const noexcept
{
    return interleaved != nullptr && frameCount != 0 &&
           (channelCount == 1 || channelCount == 2) &&
           std::isfinite(sampleRate) && sampleRate >= kMinimumSampleRate;
}

bool SampleVoice::prepare(double outputSampleRate) noexcept
{
    if (!std::isfinite(outputSampleRate) ||
        outputSampleRate < kMinimumSampleRate) {
        prepared_ = false;
        active_ = false;
        outputSampleRate_ = 0.0;
        return false;
    }

    outputSampleRate_ = outputSampleRate;
    prepared_ = true;
    active_ = false;
    position_ = 0.0;
    playbackRate_ = 0.0;
    volumeRamp_.remaining = panRamp_.remaining = pitchRamp_.remaining = 0;
    updateGains();
    return true;
}

void SampleVoice::reset() noexcept
{
    active_ = false;
    reverse_ = false;
    position_ = 0.0;
    playbackRate_ = 0.0;
    volumeRamp_.remaining = panRamp_.remaining = pitchRamp_.remaining = 0;
    loopStartFrame_ = 0;
    endFrame_ = 0;
}

bool SampleVoice::setSample(PcmSampleView sample) noexcept
{
    active_ = false;
    if (!sample.valid()) {
        sample_ = PcmSampleView{};
        return false;
    }

    sample_ = sample;
    return true;
}

void SampleVoice::clearSample() noexcept
{
    active_ = false;
    sample_ = PcmSampleView{};
}

bool SampleVoice::start(const SampleVoiceTrigger& trigger) noexcept
{
    active_ = false;
    if (!prepared_ || !sample_.valid())
        return false;

    const std::int64_t lastSampleFrame =
        static_cast<std::int64_t>(sample_.frameCount) - 1;
    const std::int64_t sampleEnd =
        static_cast<std::int64_t>(sample_.frameCount);

    const std::int64_t startFrame =
        clampFrame(trigger.startFrame, 0, lastSampleFrame);
    loopStartFrame_ =
        clampFrame(trigger.loopStartFrame, 0, lastSampleFrame);
    endFrame_ = trigger.endFrame < 0
        ? sampleEnd
        : clampFrame(trigger.endFrame, 0, sampleEnd);

    if (endFrame_ == startFrame)
        return false;

    reverse_ = endFrame_ < startFrame;

    // A looping voice needs a loop destination on the same side of the end
    // boundary as its direction. Returning false is safer than recreating the
    // legacy renderer's out-of-range pointer behavior for malformed regions.
    if (trigger.loopMode != SampleLoopMode::OneShot) {
        if ((!reverse_ && loopStartFrame_ >= endFrame_) ||
            (reverse_ && loopStartFrame_ <= endFrame_)) {
            return false;
        }
    }

    if (!updatePlaybackRate(trigger.midiNote, trigger.instrumentRootNote,
                            trigger.fineTune)) {
        return false;
    }

    position_ = static_cast<double>(startFrame);
    loopMode_ = trigger.loopMode;
    interpolation_ = trigger.interpolation;
    stereoMapping_ = trigger.stereoMapping;
    volume_ = trigger.volume;
    pan_ = trigger.pan;
    updateGains();
    volumeRamp_.remaining = panRamp_.remaining = pitchRamp_.remaining = 0;
    active_ = true;
    return true;
}

void SampleVoice::stop() noexcept
{
    active_ = false;
}

void SampleVoice::setVolume(std::uint8_t volume) noexcept
{
    volumeRamp_.remaining = 0;
    volume_ = volume;
    updateGains();
}

void SampleVoice::setPan(std::uint8_t pan) noexcept
{
    panRamp_.remaining = 0;
    pan_ = pan;
    updateGains();
}

void SampleVoice::rampVolume(std::uint8_t volume,
                             std::uint32_t frames) noexcept
{
    if (frames == 0) { setVolume(volume); return; }
    volumeRamp_.current = volume_;
    volumeRamp_.target = volume;
    volumeRamp_.increment = (volumeRamp_.target - volumeRamp_.current) / frames;
    volumeRamp_.remaining = frames;
}

void SampleVoice::rampPan(std::uint8_t pan, std::uint32_t frames) noexcept
{
    pan = std::min<std::uint8_t>(pan, kMaximumPiggyPan);
    if (frames == 0) { setPan(pan); return; }
    panRamp_.current = pan_;
    panRamp_.target = pan;
    panRamp_.increment = (panRamp_.target - panRamp_.current) / frames;
    panRamp_.remaining = frames;
}

bool SampleVoice::setPitch(std::uint8_t midiNote, int instrumentRootNote,
                           std::uint8_t fineTune) noexcept
{
    if (!prepared_ || !sample_.valid()) return false;
    pitchRamp_.remaining = 0;
    return updatePlaybackRate(midiNote, instrumentRootNote, fineTune);
}

bool SampleVoice::rampPitch(std::uint8_t midiNote, std::uint32_t frames,
                            int instrumentRootNote,
                            std::uint8_t fineTune) noexcept
{
    if (!prepared_ || !sample_.valid()) return false;
    double target = 0.0;
    if (!calculatePlaybackRate(midiNote, instrumentRootNote, fineTune, target))
        return false;
    if (frames == 0) {
        playbackRate_ = target;
        pitchRamp_.remaining = 0;
        return true;
    }
    pitchRamp_.current = playbackRate_;
    pitchRamp_.target = target;
    pitchRamp_.increment = (target - playbackRate_) / frames;
    pitchRamp_.remaining = frames;
    return true;
}

void SampleVoice::seekFrame(double frame) noexcept
{
    if (!sample_.valid() || !std::isfinite(frame)) return;
    position_ = std::max(0.0, std::min(
        frame, static_cast<double>(sample_.frameCount - 1)));
}

void SampleVoice::shiftPosition(double frames) noexcept
{
    if (!sample_.valid() || !std::isfinite(frames)) return;
    double shifted = std::fmod(
        position_ + frames, static_cast<double>(sample_.frameCount));
    if (shifted < 0.0) shifted += sample_.frameCount;
    position_ = shifted;
}

bool SampleVoice::updatePlaybackRate(std::uint8_t midiNote,
                                     int instrumentRootNote,
                                     std::uint8_t fineTune) noexcept
{
    double rate = 0.0;
    if (!calculatePlaybackRate(midiNote, instrumentRootNote, fineTune, rate)) {
        playbackRate_ = 0.0;
        return false;
    }
    playbackRate_ = rate;
    return true;
}

bool SampleVoice::calculatePlaybackRate(std::uint8_t midiNote,
                                        int instrumentRootNote,
                                        std::uint8_t fineTune,
                                        double& rate) const noexcept
{
    const int effectiveRoot =
        (instrumentRootNote - 60) + sample_.rootNote;
    int noteOffset = static_cast<int>(midiNote) - effectiveRoot;
    while (noteOffset > 127) noteOffset -= 12;

    const double fine =
        static_cast<double>(static_cast<int>(fineTune) - 0x7f) / 128.0;
    const double noteRatio =
        std::exp2((static_cast<double>(noteOffset) + fine) / 12.0);
    rate = (sample_.sampleRate / outputSampleRate_) * noteRatio;
    if (!std::isfinite(rate) || rate <= 0.0) {
        return false;
    }
    return true;
}

void SampleVoice::advanceRamps() noexcept
{
    bool gainsChanged = false;
    if (volumeRamp_.remaining != 0) {
        volumeRamp_.current += volumeRamp_.increment;
        if (--volumeRamp_.remaining == 0) volumeRamp_.current = volumeRamp_.target;
        volume_ = static_cast<std::uint8_t>(std::clamp<int>(
            static_cast<int>(std::lround(volumeRamp_.current)), 0, 255));
        gainsChanged = true;
    }
    if (panRamp_.remaining != 0) {
        panRamp_.current += panRamp_.increment;
        if (--panRamp_.remaining == 0) panRamp_.current = panRamp_.target;
        pan_ = static_cast<std::uint8_t>(std::clamp<int>(
            static_cast<int>(std::lround(panRamp_.current)), 0,
            kMaximumPiggyPan));
        gainsChanged = true;
    }
    if (pitchRamp_.remaining != 0) {
        pitchRamp_.current += pitchRamp_.increment;
        if (--pitchRamp_.remaining == 0) pitchRamp_.current = pitchRamp_.target;
        playbackRate_ = pitchRamp_.current;
    }
    if (gainsChanged) updateGains();
}

void SampleVoice::updateGains() noexcept
{
    // Piggy first quantizes 1/255 to Q15. That value becomes 128/32768,
    // making the effective byte-domain scale volume / 256, not volume / 255.
    volumeGain_ = static_cast<float>(
        static_cast<double>(volume_) * kPiggyVolumeScale);

    const int pan = std::min(static_cast<int>(pan_), kMaximumPiggyPan);
    leftPanGain_ = piggyPanGain(pan);
    rightPanGain_ = piggyPanGain(kMaximumPiggyPan - pan);
}

bool SampleVoice::normalizePositionForRead() noexcept
{
    if (!active_)
        return false;

    if (loopMode_ == SampleLoopMode::OneShot) {
        if ((!reverse_ && position_ >= static_cast<double>(endFrame_)) ||
            (reverse_ && position_ < static_cast<double>(endFrame_)) ||
            position_ < 0.0 ||
            position_ >= static_cast<double>(sample_.frameCount)) {
            active_ = false;
        }
        return active_;
    }

    if (loopMode_ == SampleLoopMode::Loop) {
        if (!reverse_) {
            if (position_ >= static_cast<double>(endFrame_)) {
                const double span = static_cast<double>(
                    endFrame_ - loopStartFrame_);
                double phase = std::fmod(
                    position_ - static_cast<double>(loopStartFrame_), span);
                if (phase < 0.0)
                    phase += span;
                position_ = static_cast<double>(loopStartFrame_) + phase;
            }
        } else if (position_ < static_cast<double>(endFrame_)) {
            // Reverse regions include both integer endpoints. Treating samples
            // as unit-width cells retains the expected 3,2,1,0,3 sequence.
            const double span = static_cast<double>(
                loopStartFrame_ - endFrame_ + 1);
            double phase = std::fmod(
                position_ - static_cast<double>(endFrame_), span);
            if (phase < 0.0)
                phase += span;
            position_ = static_cast<double>(endFrame_) + phase;
        }
        return true;
    }

    // Ping-pong is represented as a monotonically advancing phase folded over
    // the inclusive loop endpoints. This avoids the legacy pointer overrun on
    // large pitch steps and handles arbitrarily large rates in bounded time.
    // The configured region stays fixed when direction changes. Forward end
    // frames are exclusive, while reverse regions use both integer endpoints.
    const bool configuredForward = loopStartFrame_ < endFrame_;
    const double stableLower = configuredForward
        ? static_cast<double>(loopStartFrame_)
        : static_cast<double>(endFrame_);
    const double stableUpper = configuredForward
        ? static_cast<double>(endFrame_ - 1)
        : static_cast<double>(loopStartFrame_);

    // For a one-frame ping-pong window, holding the frame is the only safe and
    // musically useful result.
    const double width = stableUpper - stableLower;
    if (width <= 0.0) {
        position_ = stableLower;
        return true;
    }

    const bool crossed = (!reverse_ && position_ > stableUpper) ||
                         (reverse_ && position_ < stableLower);
    if (!crossed)
        return true;

    const double period = 2.0 * width;
    double phase = reverse_
        ? period - (position_ - stableLower)
        : position_ - stableLower;
    phase = std::fmod(phase, period);
    if (phase < 0.0)
        phase += period;

    if (phase <= width) {
        position_ = stableLower + phase;
        reverse_ = false;
    } else {
        position_ = stableLower + (period - phase);
        reverse_ = true;
    }
    return true;
}

float SampleVoice::read(std::uint32_t channel) const noexcept
{
    const double floored = std::floor(position_);
    const std::uint32_t firstFrame = static_cast<std::uint32_t>(
        std::max(0.0, std::min(floored,
            static_cast<double>(sample_.frameCount - 1))));
    const std::uint32_t secondFrame =
        std::min(firstFrame + 1, sample_.frameCount - 1);
    const double fraction = std::max(0.0, std::min(
        position_ - floored, 1.0));

    const std::size_t firstIndex =
        static_cast<std::size_t>(firstFrame) * sample_.channelCount + channel;
    const std::size_t secondIndex =
        static_cast<std::size_t>(secondFrame) * sample_.channelCount + channel;
    const float first = static_cast<float>(sample_.interleaved[firstIndex]) *
                        static_cast<float>(kPcmScale);
    const float second = static_cast<float>(sample_.interleaved[secondIndex]) *
                         static_cast<float>(kPcmScale);

    if (interpolation_ == SampleInterpolation::Nearest)
        return fraction > 0.5 ? second : first;

    return first + (second - first) * static_cast<float>(fraction);
}

std::uint32_t SampleVoice::process(float* left, float* right,
                                   std::uint32_t frameCount,
                                   bool add) noexcept
{
    if (left == nullptr || right == nullptr)
        return 0;

    if (!add) {
        for (std::uint32_t frame = 0; frame < frameCount; ++frame) {
            left[frame] = 0.0f;
            right[frame] = 0.0f;
        }
    }

    if (!prepared_ || !sample_.valid() || !active_)
        return 0;

    std::uint32_t rendered = 0;
    for (std::uint32_t frame = 0; frame < frameCount; ++frame) {
        advanceRamps();
        if (!normalizePositionForRead())
            break;

        float sourceLeft = read(0);
        float sourceRight = sample_.channelCount == 1 ? sourceLeft : read(1);
        if (sample_.channelCount == 2 &&
            stereoMapping_ == StereoMapping::LegacyPiggySwapped) {
            std::swap(sourceLeft, sourceRight);
        }

        const float outputLeft =
            sourceLeft * volumeGain_ * leftPanGain_;
        const float outputRight =
            sourceRight * volumeGain_ * rightPanGain_;

        if (add) {
            left[frame] += outputLeft;
            right[frame] += outputRight;
        } else {
            left[frame] = outputLeft;
            right[frame] = outputRight;
        }

        position_ += reverse_ ? -playbackRate_ : playbackRate_;
        ++rendered;
    }

    // Keep lifecycle and loop-direction state current even when a boundary
    // lands exactly after the final destination frame in this host block.
    if (active_)
        normalizePositionForRead();
    return rendered;
}

} // namespace piggy::audio
