#pragma once

#include <cstdint>

namespace piggy::host {

// Piggy advances six audio/table slices for every 1/16-note phrase row.
constexpr std::uint32_t kSlicesPerStep = 6;
constexpr std::uint32_t kStepsPerQuarter = 4;
constexpr std::uint32_t kSlicesPerQuarter =
    kSlicesPerStep * kStepsPerQuarter;
constexpr std::uint32_t kPhraseStepCount = 16;

struct Position {
    bool playing = false;
    std::uint64_t frame = 0;
    bool quarterPositionValid = false;
    double quarterPosition = 0.0;
    double beatsPerMinute = 120.0;
};

struct SliceBoundary {
    std::uint32_t frameOffset = 0;
    std::int64_t absoluteSlice = 0;
    std::uint8_t sliceInStep = 0;
    std::uint8_t phraseStep = 0;

    bool startsStep() const noexcept { return sliceInStep == 0; }
};

// Converts arbitrary host blocks into the exact six-slices-per-step cadence
// expected by Piggy's custom Player/TablePlayback engine. The object owns no
// heap memory and is safe to use directly from a plugin process callback.
class TransportClock {
public:
    explicit TransportClock(double sampleRate = 44100.0) noexcept;

    void setSampleRate(double sampleRate) noexcept;
    void reset() noexcept;

    void beginBlock(const Position& position, std::uint32_t frameCount) noexcept;
    bool nextBoundary(SliceBoundary& boundary) noexcept;

    bool isPlaying() const noexcept { return blockPlaying_; }
    double blockQuarterPosition() const noexcept { return blockQuarterPosition_; }

private:
    double sampleRate_ = 44100.0;
    bool lastPlaying_ = false;
    bool blockPlaying_ = false;
    bool blockPositionValid_ = false;
    std::uint64_t expectedNextFrame_ = 0;
    double expectedNextQuarter_ = 0.0;
    std::int64_t lastEmittedSlice_ = -1;

    std::uint32_t blockFrameCount_ = 0;
    double blockQuarterPosition_ = 0.0;
    double quartersPerFrame_ = 0.0;
    std::int64_t nextAbsoluteSlice_ = 0;
};

} // namespace piggy::host
