#include "core/PartProgram.hpp"

#include <algorithm>

namespace piggy::host {
namespace {

constexpr std::string_view kProgramPrefix = "B1";
constexpr char kHex[] = "0123456789ABCDEF";
constexpr std::size_t kPhraseCharacters = 482;
constexpr std::size_t kTableCharacters = 578;
constexpr std::size_t kChainCellCharacters = 4;
constexpr std::size_t kEncodedCharacters = kProgramPrefix.size() +
    kPartPhraseCount * kPhraseCharacters +
    kPartTableCount * kTableCharacters +
    kPartChainCount * kPartChainRows * kChainCellCharacters;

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
    output.push_back(kHex[value & 0x0f]);
}

bool readByte(std::string_view input, std::size_t offset,
              std::uint8_t& output) noexcept
{
    if (offset + 1 >= input.size()) return false;
    const int high = fromHex(input[offset]);
    const int low = fromHex(input[offset + 1]);
    if (high < 0 || low < 0) return false;
    output = static_cast<std::uint8_t>((high << 4) | low);
    return true;
}

} // namespace

PartProgram makeDefaultPartProgram() noexcept
{
    PartProgram program{};
    for (Phrase& phrase : program.phrases) phrase = Phrase{};
    program.phrases[0] = makeDefaultPhrase();
    for (PartChain& chain : program.chains)
        for (PartChainCell& cell : chain) cell = PartChainCell{};
    program.chains[0][0].phrase = 0;
    for (Table& table : program.tables) table = makeDefaultTable();
    return program;
}

std::string encodePartProgram(const PartProgram& program)
{
    std::string output(kProgramPrefix);
    output.reserve(kEncodedCharacters);
    for (const Phrase& phrase : program.phrases)
        output += encodePhrase(phrase);
    for (const Table& table : program.tables)
        output += encodeTable(table);
    for (const PartChain& chain : program.chains)
        for (const PartChainCell& cell : chain) {
            appendByte(output, cell.phrase);
            appendByte(output, static_cast<std::uint8_t>(cell.transpose));
        }
    return output;
}

bool decodePartProgram(std::string_view encoded, PartProgram& program) noexcept
{
    if (encoded.size() != kEncodedCharacters ||
        encoded.substr(0, kProgramPrefix.size()) != kProgramPrefix) {
        return false;
    }

    PartProgram decoded = makeDefaultPartProgram();
    std::size_t offset = kProgramPrefix.size();
    for (Phrase& phrase : decoded.phrases) {
        if (!decodePhrase(encoded.substr(offset, kPhraseCharacters), phrase))
            return false;
        offset += kPhraseCharacters;
    }
    for (Table& table : decoded.tables) {
        if (!decodeTable(encoded.substr(offset, kTableCharacters), table))
            return false;
        offset += kTableCharacters;
    }
    for (PartChain& chain : decoded.chains) {
        for (PartChainCell& cell : chain) {
            std::uint8_t phrase = 0;
            std::uint8_t transpose = 0;
            if (!readByte(encoded, offset, phrase) ||
                !readByte(encoded, offset + 2, transpose) ||
                (phrase != kEmptyPartPhrase && phrase >= kPartPhraseCount)) {
                return false;
            }
            cell.phrase = phrase;
            cell.transpose = static_cast<std::int8_t>(transpose);
            offset += kChainCellCharacters;
        }
    }
    program = decoded;
    return true;
}

AtomicPartProgram::AtomicPartProgram() noexcept
{
    store(makeDefaultPartProgram());
}

std::uint16_t AtomicPartProgram::packChainCell(PartChainCell cell) noexcept
{
    return static_cast<std::uint16_t>(cell.phrase) |
        static_cast<std::uint16_t>(
            static_cast<std::uint8_t>(cell.transpose)) << 8;
}

PartChainCell AtomicPartProgram::unpackChainCell(std::uint16_t value) noexcept
{
    PartChainCell cell;
    cell.phrase = static_cast<std::uint8_t>(value);
    cell.transpose = static_cast<std::int8_t>(value >> 8);
    return cell;
}

PhraseRow AtomicPartProgram::phraseRow(std::size_t phrase,
                                       std::size_t row) const noexcept
{
    return phrase < phrases_.size() ? phrases_[phrase].row(row) : PhraseRow{};
}

PartChainCell AtomicPartProgram::chainCell(std::size_t chain,
                                           std::size_t row) const noexcept
{
    if (chain >= chains_.size() || row >= kPartChainRows)
        return PartChainCell{};
    return unpackChainCell(chains_[chain][row].load(std::memory_order_acquire));
}

Table AtomicPartProgram::table(std::size_t index) const noexcept
{
    return index < tables_.size() ? tables_[index].snapshot() : Table{};
}

PartProgram AtomicPartProgram::snapshot() const noexcept
{
    PartProgram program{};
    for (std::size_t index = 0; index < phrases_.size(); ++index)
        program.phrases[index] = phrases_[index].snapshot();
    for (std::size_t chain = 0; chain < chains_.size(); ++chain)
        for (std::size_t row = 0; row < kPartChainRows; ++row)
            program.chains[chain][row] = chainCell(chain, row);
    for (std::size_t index = 0; index < tables_.size(); ++index)
        program.tables[index] = tables_[index].snapshot();
    return program;
}

void AtomicPartProgram::store(const PartProgram& program) noexcept
{
    for (std::size_t index = 0; index < phrases_.size(); ++index)
        phrases_[index].store(program.phrases[index]);
    for (std::size_t chain = 0; chain < chains_.size(); ++chain)
        for (std::size_t row = 0; row < kPartChainRows; ++row)
            chains_[chain][row].store(packChainCell(program.chains[chain][row]),
                                      std::memory_order_release);
    for (std::size_t index = 0; index < tables_.size(); ++index)
        tables_[index].store(program.tables[index]);
}

bool AtomicPartProgram::storeEncoded(std::string_view encoded) noexcept
{
    PartProgram decoded;
    if (!decodePartProgram(encoded, decoded)) return false;
    store(decoded);
    return true;
}

std::string AtomicPartProgram::encode() const
{
    return encodePartProgram(snapshot());
}

} // namespace piggy::host
