#include "core/CommandState.hpp"

#include <algorithm>
#include <cstring>

namespace piggy::host {
namespace {

constexpr char kHex[] = "0123456789ABCDEF";
constexpr std::size_t kEncodedCommandCharacters = 12;
constexpr std::string_view kTablePrefix = "T1";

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

bool CommandCell::empty() const noexcept
{
    return command == std::array<char, 4>{{'-', '-', '-', '-'}};
}

bool CommandCell::is(const char* fourCharacters) const noexcept
{
    return fourCharacters != nullptr &&
           std::memcmp(command.data(), fourCharacters, 4) == 0;
}

std::string commandName(const CommandCell& cell)
{
    return std::string(cell.command.data(), cell.command.size());
}

void appendEncodedCommand(std::string& output, const CommandCell& cell)
{
    for (char character : cell.command)
        appendByte(output, static_cast<std::uint8_t>(character));
    appendByte(output, static_cast<std::uint8_t>(cell.parameter >> 8));
    appendByte(output, static_cast<std::uint8_t>(cell.parameter));
}

bool decodeCommand(std::string_view input, std::size_t offset,
                   CommandCell& cell) noexcept
{
    if (offset > input.size() ||
        kEncodedCommandCharacters > input.size() - offset) {
        return false;
    }
    CommandCell decoded;
    for (std::size_t index = 0; index < 4; ++index) {
        std::uint8_t character = 0;
        if (!readByte(input, offset + index * 2, character) ||
            character < 0x20 || character > 0x7E) {
            return false;
        }
        decoded.command[index] = static_cast<char>(character);
    }
    std::uint8_t high = 0;
    std::uint8_t low = 0;
    if (!readByte(input, offset + 8, high) ||
        !readByte(input, offset + 10, low)) {
        return false;
    }
    decoded.parameter = static_cast<std::uint16_t>(high << 8 | low);
    cell = decoded;
    return true;
}

Table makeDefaultTable() noexcept
{
    return Table{};
}

std::string encodeTable(const Table& table)
{
    std::string output(kTablePrefix);
    output.reserve(kTablePrefix.size() + kTableRows * kTableLanes *
                   kEncodedCommandCharacters);
    for (const TableRow& row : table)
        for (const CommandCell& cell : row.lanes)
            appendEncodedCommand(output, cell);
    return output;
}

bool decodeTable(std::string_view encoded, Table& table) noexcept
{
    const std::size_t expected = kTablePrefix.size() +
        kTableRows * kTableLanes * kEncodedCommandCharacters;
    if (encoded.size() != expected ||
        encoded.substr(0, kTablePrefix.size()) != kTablePrefix) {
        return false;
    }
    Table decoded{};
    std::size_t offset = kTablePrefix.size();
    for (TableRow& row : decoded) {
        for (CommandCell& cell : row.lanes) {
            if (!decodeCommand(encoded, offset, cell)) return false;
            offset += kEncodedCommandCharacters;
        }
    }
    table = decoded;
    return true;
}

AtomicTable::AtomicTable() noexcept
{
    store(makeDefaultTable());
}

std::uint64_t AtomicTable::pack(const CommandCell& cell) noexcept
{
    std::uint64_t value = cell.parameter;
    for (std::size_t index = 0; index < 4; ++index)
        value |= static_cast<std::uint64_t>(
            static_cast<std::uint8_t>(cell.command[index])) << (16 + index * 8);
    return value;
}

std::uint64_t AtomicTable::packForPhrase(const CommandCell& cell) noexcept
{
    return pack(cell);
}

CommandCell AtomicTable::unpack(std::uint64_t value) noexcept
{
    CommandCell cell;
    cell.parameter = static_cast<std::uint16_t>(value);
    for (std::size_t index = 0; index < 4; ++index)
        cell.command[index] = static_cast<char>((value >>
            (16 + index * 8)) & 0xFF);
    return cell;
}

CommandCell AtomicTable::unpackForPhrase(std::uint64_t value) noexcept
{
    return unpack(value);
}

CommandCell AtomicTable::cell(std::size_t row, std::size_t lane) const noexcept
{
    if (row >= kTableRows || lane >= kTableLanes) return CommandCell{};
    return unpack(cells_[row][lane].load(std::memory_order_acquire));
}

Table AtomicTable::snapshot() const noexcept
{
    Table table{};
    for (std::size_t row = 0; row < kTableRows; ++row)
        for (std::size_t lane = 0; lane < kTableLanes; ++lane)
            table[row].lanes[lane] = cell(row, lane);
    return table;
}

void AtomicTable::store(const Table& table) noexcept
{
    for (std::size_t row = 0; row < kTableRows; ++row)
        for (std::size_t lane = 0; lane < kTableLanes; ++lane)
            cells_[row][lane].store(pack(table[row].lanes[lane]),
                                    std::memory_order_release);
}

bool AtomicTable::storeEncoded(std::string_view encoded) noexcept
{
    Table table;
    if (!decodeTable(encoded, table)) return false;
    store(table);
    return true;
}

std::string AtomicTable::encode() const
{
    return encodeTable(snapshot());
}

CommandCell cyclePerformanceCommand(const CommandCell& current,
                                    int direction) noexcept
{
    int index = 0;
    for (std::size_t candidate = 0;
         candidate < kPerformanceCommands.size(); ++candidate) {
        if (current.command == kPerformanceCommands[candidate]) {
            index = static_cast<int>(candidate);
            break;
        }
    }
    const int count = static_cast<int>(kPerformanceCommands.size());
    index = (index + (direction < 0 ? -1 : 1) + count) % count;
    CommandCell result = current;
    result.command = kPerformanceCommands[static_cast<std::size_t>(index)];
    return result;
}

} // namespace piggy::host
