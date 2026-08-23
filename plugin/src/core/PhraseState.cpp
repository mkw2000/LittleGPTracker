#include "core/PhraseState.hpp"

#include <algorithm>

namespace piggy::host {
namespace {

constexpr char kHex[] = "0123456789ABCDEF";
constexpr std::string_view kPhrasePrefix = "P2";
constexpr std::size_t kLegacyRowCharacters = 6;
constexpr std::size_t kCommandCharacters = 12;
constexpr std::size_t kCurrentRowCharacters =
    kLegacyRowCharacters + 2 * kCommandCharacters;

int fromHex(char value) noexcept
{
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    return -1;
}

void appendByte(std::string& output, std::uint8_t value)
{
    output.push_back(kHex[value >> 4]);
    output.push_back(kHex[value & 0x0F]);
}

bool readByte(std::string_view input, std::size_t offset,
              std::uint8_t& value) noexcept
{
    if (offset + 1 >= input.size()) return false;
    const int high = fromHex(input[offset]);
    const int low = fromHex(input[offset + 1]);
    if (high < 0 || low < 0) return false;
    value = static_cast<std::uint8_t>((high << 4) | low);
    return true;
}

} // namespace

Phrase makeDefaultPhrase() noexcept
{
    Phrase phrase{};
    for (PhraseRow& row : phrase)
        row = PhraseRow{};

    // A deliberately small musical phrase used to prove the host contract.
    // It is serialized in the same note/velocity/probability shape that the
    // custom Piggy phrase bridge consumes next.
    phrase[0].note = 48;
    phrase[2].note = 55;
    phrase[4].note = 51;
    phrase[6].note = 58;
    phrase[8].note = 48;
    phrase[10].note = 55;
    phrase[12].note = 60;
    phrase[14].note = 58;
    return phrase;
}

std::string encodePhrase(const Phrase& phrase)
{
    std::string output(kPhrasePrefix);
    output.reserve(kPhrasePrefix.size() +
                   kPhraseRows * kCurrentRowCharacters);
    for (const PhraseRow& row : phrase) {
        appendByte(output, row.note);
        appendByte(output, row.velocity);
        appendByte(output, row.probability);
        appendEncodedCommand(output, row.commands[0]);
        appendEncodedCommand(output, row.commands[1]);
    }
    return output;
}

bool decodePhrase(std::string_view encoded, Phrase& phrase) noexcept
{
    const bool legacy = encoded.size() == kPhraseRows * kLegacyRowCharacters;
    if (!legacy &&
        (encoded.size() != kPhrasePrefix.size() +
                           kPhraseRows * kCurrentRowCharacters ||
         encoded.substr(0, kPhrasePrefix.size()) != kPhrasePrefix)) {
        return false;
    }

    Phrase decoded{};
    for (std::size_t index = 0; index < kPhraseRows; ++index) {
        const std::size_t offset = (legacy ? 0 : kPhrasePrefix.size()) +
            index * (legacy ? kLegacyRowCharacters : kCurrentRowCharacters);
        if (!readByte(encoded, offset, decoded[index].note) ||
            !readByte(encoded, offset + 2, decoded[index].velocity) ||
            !readByte(encoded, offset + 4, decoded[index].probability)) {
            return false;
        }
        if ((decoded[index].note != kNoNote && decoded[index].note > 127) ||
            decoded[index].velocity > 127)
            return false;
        if (!legacy &&
            (!decodeCommand(encoded, offset + kLegacyRowCharacters,
                            decoded[index].commands[0]) ||
             !decodeCommand(encoded, offset + kLegacyRowCharacters +
                            kCommandCharacters,
                            decoded[index].commands[1]))) {
            return false;
        }
    }
    phrase = decoded;
    return true;
}

AtomicPhrase::AtomicPhrase() noexcept
{
    store(makeDefaultPhrase());
}

std::uint32_t AtomicPhrase::pack(PhraseRow row) noexcept
{
    return static_cast<std::uint32_t>(row.note) |
           (static_cast<std::uint32_t>(row.velocity) << 8) |
           (static_cast<std::uint32_t>(row.probability) << 16);
}

PhraseRow AtomicPhrase::unpack(std::uint32_t value) noexcept
{
    PhraseRow row;
    row.note = static_cast<std::uint8_t>(value & 0xFF);
    row.velocity = static_cast<std::uint8_t>((value >> 8) & 0xFF);
    row.probability = static_cast<std::uint8_t>((value >> 16) & 0xFF);
    return row;
}

PhraseRow AtomicPhrase::row(std::size_t index) const noexcept
{
    if (index >= kPhraseRows) return PhraseRow{};
    PhraseRow row = unpack(rows_[index].load(std::memory_order_acquire));
    row.commands[0] = AtomicTable::unpackForPhrase(
        commands_[index][0].load(std::memory_order_acquire));
    row.commands[1] = AtomicTable::unpackForPhrase(
        commands_[index][1].load(std::memory_order_acquire));
    return row;
}

Phrase AtomicPhrase::snapshot() const noexcept
{
    Phrase phrase;
    for (std::size_t index = 0; index < kPhraseRows; ++index)
        phrase[index] = row(index);
    return phrase;
}

void AtomicPhrase::store(const Phrase& phrase) noexcept
{
    for (std::size_t index = 0; index < kPhraseRows; ++index) {
        rows_[index].store(pack(phrase[index]), std::memory_order_release);
        commands_[index][0].store(
            AtomicTable::packForPhrase(phrase[index].commands[0]),
            std::memory_order_release);
        commands_[index][1].store(
            AtomicTable::packForPhrase(phrase[index].commands[1]),
            std::memory_order_release);
    }
}

bool AtomicPhrase::storeEncoded(std::string_view encoded) noexcept
{
    Phrase phrase;
    if (!decodePhrase(encoded, phrase)) return false;
    store(phrase);
    return true;
}

std::string AtomicPhrase::encode() const
{
    return encodePhrase(snapshot());
}

} // namespace piggy::host
