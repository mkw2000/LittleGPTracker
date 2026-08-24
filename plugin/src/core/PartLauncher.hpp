#pragma once

#include "core/PartProgram.hpp"

#include <cstdint>

namespace piggy::host {

enum class PartLaunchMode : std::uint8_t {
    Follow = 0,
    Phrase,
    Chain,
};

enum class PartGateMode : std::uint8_t {
    Gate = 0,
    Latch,
    OneShot,
};

enum class PartLaunchQuantize : std::uint8_t {
    Slice = 0,
    Step,
    Beat,
    Bar,
};

struct PartLaunchConfig {
    PartLaunchMode mode = PartLaunchMode::Follow;
    PartGateMode gate = PartGateMode::Latch;
    PartLaunchQuantize quantize = PartLaunchQuantize::Step;
    std::uint8_t selectedPhrase = 0;
    std::uint8_t selectedChain = 0;
};

struct PartStep {
    bool valid = false;
    bool launched = false;
    std::uint8_t phrase = 0;
    std::uint8_t row = 0;
    std::uint8_t chain = 0;
    std::uint8_t chainRow = 0;
    std::int8_t transpose = 0;
    std::uint8_t velocity = 127;
};

// Host notes only enqueue intent. Playback changes are applied on Piggy slice
// boundaries, so all state transitions are deterministic across block sizes.
class PartLauncher {
public:
    void reset() noexcept;
    void requestLaunch(std::uint8_t slot, std::uint8_t velocity,
                       PartGateMode gate) noexcept;
    void release(std::uint8_t slot, PartGateMode gate) noexcept;
    void stop() noexcept;

    PartStep processSlice(std::int64_t absoluteSlice,
                          const PartLaunchConfig& config,
                          const AtomicPartProgram& program) noexcept;

    bool running() const noexcept { return running_; }
    std::uint8_t activePhrase() const noexcept { return activePhrase_; }
    std::uint8_t activeChain() const noexcept { return activeChain_; }
    std::uint8_t activeChainRow() const noexcept { return chainRow_; }

private:
    static std::int64_t positiveModulo(std::int64_t value,
                                       std::int64_t divisor) noexcept;
    static std::int64_t quantum(PartLaunchQuantize quantize) noexcept;
    bool beginPending(std::int64_t absoluteSlice,
                      const PartLaunchConfig& config,
                      const AtomicPartProgram& program) noexcept;
    bool selectChainPhrase(const AtomicPartProgram& program,
                           bool fromStart) noexcept;
    bool advanceSequence(std::int64_t absoluteSlice,
                         const PartLaunchConfig& config,
                         const AtomicPartProgram& program) noexcept;

    bool running_ = false;
    bool held_ = false;
    bool pending_ = false;
    std::uint8_t pendingSlot_ = 0;
    std::uint8_t pendingVelocity_ = 127;
    std::uint8_t activeSlot_ = 0;
    std::uint8_t activePhrase_ = 0;
    std::uint8_t activeChain_ = 0;
    std::uint8_t chainRow_ = 0;
    std::int8_t chainTranspose_ = 0;
    std::uint8_t velocity_ = 127;
    std::int64_t epochSlice_ = 0;
};

} // namespace piggy::host
