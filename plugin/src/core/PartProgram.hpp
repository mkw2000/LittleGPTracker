#pragma once

#include "core/CommandState.hpp"
#include "core/PhraseState.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace piggy::host {

// A Redux-style Piggy part deliberately keeps a compact bank. Sixteen MIDI
// notes can address every phrase or chain directly, while each bank entry
// retains Piggy's native 16-row shape.
constexpr std::size_t kPartPhraseCount = 16;
constexpr std::size_t kPartChainCount = 16;
constexpr std::size_t kPartChainRows = 16;
constexpr std::size_t kPartTableCount = 16;
constexpr std::uint8_t kEmptyPartPhrase = 0xff;

struct PartChainCell {
    std::uint8_t phrase = kEmptyPartPhrase;
    std::int8_t transpose = 0;
};

using PartChain = std::array<PartChainCell, kPartChainRows>;

struct PartProgram {
    std::array<Phrase, kPartPhraseCount> phrases{};
    std::array<PartChain, kPartChainCount> chains{};
    std::array<Table, kPartTableCount> tables{};
};

PartProgram makeDefaultPartProgram() noexcept;
std::string encodePartProgram(const PartProgram& program);
bool decodePartProgram(std::string_view encoded, PartProgram& program) noexcept;

// Audio reads never lock and UI/state writes never mutate a live object.
class AtomicPartProgram {
public:
    AtomicPartProgram() noexcept;

    PhraseRow phraseRow(std::size_t phrase, std::size_t row) const noexcept;
    PartChainCell chainCell(std::size_t chain, std::size_t row) const noexcept;
    Table table(std::size_t index) const noexcept;
    PartProgram snapshot() const noexcept;
    void store(const PartProgram& program) noexcept;
    bool storeEncoded(std::string_view encoded) noexcept;
    std::string encode() const;

private:
    static std::uint16_t packChainCell(PartChainCell cell) noexcept;
    static PartChainCell unpackChainCell(std::uint16_t value) noexcept;

    std::array<AtomicPhrase, kPartPhraseCount> phrases_;
    std::array<std::array<std::atomic<std::uint16_t>, kPartChainRows>,
               kPartChainCount> chains_;
    std::array<AtomicTable, kPartTableCount> tables_;
};

} // namespace piggy::host
