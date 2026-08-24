#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace piggy::host {

struct CommandCell {
    std::array<char, 4> command{{'-', '-', '-', '-'}};
    std::uint16_t parameter = 0;

    constexpr CommandCell() noexcept = default;
    constexpr CommandCell(char a, char b, char c, char d,
                          std::uint16_t value = 0) noexcept
        : command{{a, b, c, d}}, parameter(value)
    {
    }

    bool empty() const noexcept;
    bool is(const char* fourCharacters) const noexcept;
};

std::string commandName(const CommandCell& cell);
void appendEncodedCommand(std::string& output, const CommandCell& cell);
bool decodeCommand(std::string_view input, std::size_t offset,
                   CommandCell& cell) noexcept;

constexpr std::size_t kTableRows = 16;
constexpr std::size_t kTableLanes = 3;

struct TableRow {
    std::array<CommandCell, kTableLanes> lanes{};
};

using Table = std::array<TableRow, kTableRows>;

Table makeDefaultTable() noexcept;
std::string encodeTable(const Table& table);
bool decodeTable(std::string_view encoded, Table& table) noexcept;

class AtomicTable {
public:
    AtomicTable() noexcept;

    CommandCell cell(std::size_t row, std::size_t lane) const noexcept;
    Table snapshot() const noexcept;
    void store(const Table& table) noexcept;
    bool storeEncoded(std::string_view encoded) noexcept;
    std::string encode() const;

    // Shared lock-free cell representation used by AtomicPhrase.
    static std::uint64_t packForPhrase(const CommandCell& cell) noexcept;
    static CommandCell unpackForPhrase(std::uint64_t value) noexcept;

private:
    static std::uint64_t pack(const CommandCell& cell) noexcept;
    static CommandCell unpack(std::uint64_t value) noexcept;

    std::array<std::array<std::atomic<std::uint64_t>, kTableLanes>,
               kTableRows> cells_;
};

// Keep the UI's command order identical to the custom checkout's CommandList.
// Unknown commands remain serializable even when they are not in this list.
constexpr std::array<std::array<char, 4>, 34> kPerformanceCommands{{
    {{'-', '-', '-', '-'}}, {{'A', 'R', 'P', 'G'}},
    {{'C', 'H', 'O', 'R'}}, {{'C', 'R', 'S', 'H'}},
    {{'D', 'L', 'A', 'Y'}}, {{'E', 'C', 'H', 'O'}},
    {{'E', 'F', 'B', 'K'}}, {{'E', 'T', 'I', 'M'}},
    {{'F', 'B', 'M', 'X'}}, {{'F', 'B', 'T', 'N'}},
    {{'F', 'C', 'U', 'T'}}, {{'F', 'L', 'T', 'R'}},
    {{'F', 'L', 'N', 'G'}}, {{'F', 'R', 'E', 'S'}},
    {{'G', 'R', 'O', 'V'}}, {{'H', 'O', 'P', ' '}},
    {{'I', 'R', 'T', 'G'}}, {{'K', 'I', 'L', 'L'}},
    {{'L', 'E', 'G', 'A'}}, {{'L', 'P', 'O', 'F'}},
    {{'M', 'D', 'C', 'C'}}, {{'M', 'D', 'P', 'G'}},
    {{'M', 'V', 'E', 'L'}}, {{'P', 'A', 'N', ' '}},
    {{'P', 'F', 'I', 'N'}}, {{'P', 'L', 'O', 'F'}},
    {{'P', 'R', 'O', 'B'}}, {{'P', 'T', 'C', 'H'}},
    {{'R', 'T', 'R', 'G'}}, {{'R', 'V', 'R', 'B'}},
    {{'S', 'T', 'O', 'P'}}, {{'T', 'A', 'B', 'L'}},
    {{'T', 'M', 'P', 'O'}}, {{'V', 'O', 'L', 'M'}},
}};

CommandCell cyclePerformanceCommand(const CommandCell& current,
                                    int direction) noexcept;

} // namespace piggy::host
