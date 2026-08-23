#include "core/HostTransport.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace piggy::host {
namespace {

constexpr double kBoundaryEpsilon = 1.0e-9;
constexpr double kDiscontinuityToleranceQuarters = 1.0e-4;

double sanitizedTempo(double tempo) noexcept
{
    return std::isfinite(tempo) && tempo > 1.0 ? tempo : 120.0;
}

} // namespace

TransportClock::TransportClock(double sampleRate) noexcept
{
    setSampleRate(sampleRate);
    reset();
}

void TransportClock::setSampleRate(double sampleRate) noexcept
{
    if (std::isfinite(sampleRate) && sampleRate >= 1000.0)
        sampleRate_ = sampleRate;
}

void TransportClock::reset() noexcept
{
    lastPlaying_ = false;
    blockPlaying_ = false;
    blockPositionValid_ = false;
    expectedNextFrame_ = 0;
    expectedNextQuarter_ = 0.0;
    lastEmittedSlice_ = -1;
    blockFrameCount_ = 0;
    blockQuarterPosition_ = 0.0;
    quartersPerFrame_ = 0.0;
    nextAbsoluteSlice_ = 0;
}

void TransportClock::beginBlock(const Position& position,
                                std::uint32_t frameCount) noexcept
{
    blockPlaying_ = position.playing;
    blockFrameCount_ = frameCount;
    quartersPerFrame_ = sanitizedTempo(position.beatsPerMinute) /
                        (60.0 * sampleRate_);

    const bool frameContinuous = lastPlaying_ &&
                                 position.frame == expectedNextFrame_;

    if (position.quarterPositionValid &&
        std::isfinite(position.quarterPosition)) {
        blockQuarterPosition_ = position.quarterPosition;
        blockPositionValid_ = true;
    } else if (frameContinuous && blockPositionValid_) {
        blockQuarterPosition_ = expectedNextQuarter_;
    } else {
        // This fallback is exact while tempo is constant. Ableton's VST3 host
        // path supplies musical position, so it is primarily for test hosts.
        blockQuarterPosition_ =
            static_cast<double>(position.frame) * quartersPerFrame_;
        blockPositionValid_ = false;
    }

    bool discontinuity = !lastPlaying_ || !frameContinuous;
    if (!discontinuity && position.quarterPositionValid) {
        discontinuity = std::abs(blockQuarterPosition_ - expectedNextQuarter_) >
                        kDiscontinuityToleranceQuarters;
    }

    const double scaledPosition =
        blockQuarterPosition_ * static_cast<double>(kSlicesPerQuarter);
    nextAbsoluteSlice_ = static_cast<std::int64_t>(
        std::ceil(scaledPosition - kBoundaryEpsilon));

    if (discontinuity)
        lastEmittedSlice_ = nextAbsoluteSlice_ - 1;
    else
        nextAbsoluteSlice_ = std::max(nextAbsoluteSlice_,
                                      lastEmittedSlice_ + 1);

    expectedNextFrame_ = position.frame + frameCount;
    expectedNextQuarter_ = blockQuarterPosition_ +
                           static_cast<double>(frameCount) * quartersPerFrame_;
    lastPlaying_ = position.playing;
}

bool TransportClock::nextBoundary(SliceBoundary& boundary) noexcept
{
    if (!blockPlaying_ || blockFrameCount_ == 0 || quartersPerFrame_ <= 0.0)
        return false;

    const double boundaryQuarter =
        static_cast<double>(nextAbsoluteSlice_) /
        static_cast<double>(kSlicesPerQuarter);
    const double exactOffset =
        (boundaryQuarter - blockQuarterPosition_) / quartersPerFrame_;

    // Never emit before the musical boundary. Floating-point noise at exact
    // block boundaries is removed by the small epsilon.
    const double roundedUp = std::ceil(exactOffset - kBoundaryEpsilon);
    const std::int64_t signedOffset = static_cast<std::int64_t>(roundedUp);
    if (signedOffset >= static_cast<std::int64_t>(blockFrameCount_))
        return false;

    boundary.frameOffset = static_cast<std::uint32_t>(
        std::max<std::int64_t>(0, signedOffset));
    boundary.absoluteSlice = nextAbsoluteSlice_;

    const auto phraseSliceCount = static_cast<std::int64_t>(
        kSlicesPerStep * kPhraseStepCount);
    const std::int64_t positiveSlice = nextAbsoluteSlice_ >= 0
        ? nextAbsoluteSlice_
        : ((nextAbsoluteSlice_ % phraseSliceCount) + phraseSliceCount) %
            phraseSliceCount;

    boundary.sliceInStep = static_cast<std::uint8_t>(
        positiveSlice % static_cast<std::int64_t>(kSlicesPerStep));
    boundary.phraseStep = static_cast<std::uint8_t>(
        (positiveSlice / static_cast<std::int64_t>(kSlicesPerStep)) %
        static_cast<std::int64_t>(kPhraseStepCount));

    lastEmittedSlice_ = nextAbsoluteSlice_;
    ++nextAbsoluteSlice_;
    return true;
}

} // namespace piggy::host
