#pragma once

#include "core/CommandState.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

namespace piggy::host {

constexpr std::size_t kPhraseRows = 16;
constexpr std::uint8_t kNoNote = 0xFF;

struct PhraseRow {
    std::uint8_t note = kNoNote;
    std::uint8_t velocity = 100;
    std::uint8_t probability = 0xFF;
    std::array<CommandCell, 2> commands{};
};

using Phrase = std::array<PhraseRow, kPhraseRows>;

Phrase makeDefaultPhrase() noexcept;
std::string encodePhrase(const Phrase& phrase);
bool decodePhrase(std::string_view encoded, Phrase& phrase) noexcept;

// Each row is one atomic word, so realtime readers never observe a torn row
// and never need to lock when the UI or host restores phrase state.
class AtomicPhrase {
public:
    AtomicPhrase() noexcept;

    PhraseRow row(std::size_t index) const noexcept;
    Phrase snapshot() const noexcept;
    void store(const Phrase& phrase) noexcept;
    bool storeEncoded(std::string_view encoded) noexcept;
    std::string encode() const;

private:
    static std::uint32_t pack(PhraseRow row) noexcept;
    static PhraseRow unpack(std::uint32_t value) noexcept;

    std::array<std::atomic<std::uint32_t>, kPhraseRows> rows_;
    std::array<std::array<std::atomic<std::uint64_t>, 2>,
               kPhraseRows> commands_;
};

} // namespace piggy::host
