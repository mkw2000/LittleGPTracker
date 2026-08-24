#include "core/PartLauncher.hpp"

#include "core/HostTransport.hpp"

#include <algorithm>

namespace piggy::host {

void PartLauncher::reset() noexcept
{
    running_ = false;
    held_ = false;
    pending_ = false;
    pendingSlot_ = 0;
    pendingVelocity_ = 127;
    activeSlot_ = 0;
    activePhrase_ = 0;
    activeChain_ = 0;
    chainRow_ = 0;
    chainTranspose_ = 0;
    velocity_ = 127;
    epochSlice_ = 0;
}

void PartLauncher::requestLaunch(std::uint8_t slot, std::uint8_t velocity,
                                 PartGateMode gate) noexcept
{
    slot &= 0x0f;
    if (gate == PartGateMode::Latch && running_ && !pending_ &&
        activeSlot_ == slot) {
        stop();
        return;
    }
    pending_ = true;
    pendingSlot_ = slot;
    pendingVelocity_ = velocity == 0 ? 1 : velocity;
    held_ = true;
}

void PartLauncher::release(std::uint8_t slot, PartGateMode gate) noexcept
{
    if ((pending_ && pendingSlot_ == (slot & 0x0f)) ||
        (running_ && activeSlot_ == (slot & 0x0f))) {
        held_ = false;
        if (gate == PartGateMode::Gate) stop();
    }
}

void PartLauncher::stop() noexcept
{
    running_ = false;
    pending_ = false;
    held_ = false;
}

std::int64_t PartLauncher::positiveModulo(std::int64_t value,
                                          std::int64_t divisor) noexcept
{
    const std::int64_t result = value % divisor;
    return result < 0 ? result + divisor : result;
}

std::int64_t PartLauncher::quantum(PartLaunchQuantize quantize) noexcept
{
    switch (quantize) {
    case PartLaunchQuantize::Slice: return 1;
    case PartLaunchQuantize::Step: return kSlicesPerStep;
    case PartLaunchQuantize::Beat: return kSlicesPerQuarter;
    case PartLaunchQuantize::Bar: return kSlicesPerQuarter * 4;
    }
    return kSlicesPerStep;
}

bool PartLauncher::selectChainPhrase(const AtomicPartProgram& program,
                                     bool fromStart) noexcept
{
    if (fromStart) chainRow_ = 0;
    for (std::size_t scanned = 0; scanned < kPartChainRows; ++scanned) {
        const PartChainCell cell = program.chainCell(activeChain_, chainRow_);
        if (cell.phrase != kEmptyPartPhrase &&
            cell.phrase < kPartPhraseCount) {
            activePhrase_ = cell.phrase;
            chainTranspose_ = cell.transpose;
            return true;
        }
        ++chainRow_;
        if (chainRow_ >= kPartChainRows) return false;
    }
    return false;
}

bool PartLauncher::beginPending(std::int64_t absoluteSlice,
                                const PartLaunchConfig& config,
                                const AtomicPartProgram& program) noexcept
{
    if (!pending_) return false;
    if (positiveModulo(absoluteSlice, quantum(config.quantize)) != 0)
        return false;

    pending_ = false;
    running_ = true;
    activeSlot_ = pendingSlot_;
    velocity_ = pendingVelocity_;
    epochSlice_ = absoluteSlice;
    chainTranspose_ = 0;
    chainRow_ = 0;
    if (config.mode == PartLaunchMode::Chain) {
        activeChain_ = activeSlot_;
        if (!selectChainPhrase(program, true)) {
            running_ = false;
            return false;
        }
    } else {
        activePhrase_ = activeSlot_;
    }
    return true;
}

bool PartLauncher::advanceSequence(std::int64_t absoluteSlice,
                                   const PartLaunchConfig& config,
                                   const AtomicPartProgram& program) noexcept
{
    if (config.mode == PartLaunchMode::Chain) {
        ++chainRow_;
        if (chainRow_ < kPartChainRows && selectChainPhrase(program, false)) {
            epochSlice_ = absoluteSlice;
            return true;
        }
        if (config.gate == PartGateMode::OneShot ||
            (config.gate == PartGateMode::Gate && !held_)) {
            running_ = false;
            return false;
        }
        chainRow_ = 0;
        if (!selectChainPhrase(program, true)) {
            running_ = false;
            return false;
        }
        epochSlice_ = absoluteSlice;
        return true;
    }

    if (config.gate == PartGateMode::OneShot ||
        (config.gate == PartGateMode::Gate && !held_)) {
        running_ = false;
        return false;
    }
    epochSlice_ = absoluteSlice;
    return true;
}

PartStep PartLauncher::processSlice(std::int64_t absoluteSlice,
                                    const PartLaunchConfig& config,
                                    const AtomicPartProgram& program) noexcept
{
    PartStep step;
    if (config.mode == PartLaunchMode::Follow) {
        if (positiveModulo(absoluteSlice, kSlicesPerStep) != 0) return step;
        step.valid = true;
        step.phrase = config.selectedPhrase & 0x0f;
        step.row = static_cast<std::uint8_t>(positiveModulo(
            absoluteSlice / static_cast<std::int64_t>(kSlicesPerStep),
            kPhraseRows));
        step.chain = config.selectedChain & 0x0f;
        return step;
    }

    const bool launched = beginPending(absoluteSlice, config, program);
    if (!running_) return step;

    const std::int64_t elapsed = absoluteSlice - epochSlice_;
    if (elapsed < 0 || positiveModulo(elapsed, kSlicesPerStep) != 0)
        return step;

    std::int64_t phraseRow = elapsed / kSlicesPerStep;
    if (phraseRow >= static_cast<std::int64_t>(kPhraseRows)) {
        if (!advanceSequence(absoluteSlice, config, program)) return step;
        phraseRow = 0;
    }

    step.valid = true;
    step.launched = launched;
    step.phrase = activePhrase_;
    step.row = static_cast<std::uint8_t>(phraseRow);
    step.chain = activeChain_;
    step.chainRow = chainRow_;
    step.transpose = chainTranspose_;
    step.velocity = velocity_;
    return step;
}

} // namespace piggy::host
