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

// The UI cycles through the exact custom checkout's most performance-oriented
// phrase/table commands. Unknown commands remain serializable even when they
// are not in this editing list.
constexpr std::array<std::array<char, 4>, 32> kPerformanceCommands{{
    {{'-', '-', '-', '-'}}, {{'A', 'R', 'P', 'G'}},
    {{'V', 'O', 'L', 'M'}}, {{'P', 'T', 'C', 'H'}},
    {{'P', 'A', 'N', ' '}}, {{'P', 'L', 'O', 'F'}},
    {{'L', 'P', 'O', 'F'}}, {{'D', 'L', 'A', 'Y'}},
    {{'R', 'T', 'R', 'G'}},
    {{'I', 'R', 'T', 'G'}}, {{'K', 'I', 'L', 'L'}},
    {{'H', 'O', 'P', ' '}}, {{'P', 'R', 'O', 'B'}},
    {{'T', 'A', 'B', 'L'}}, {{'F', 'L', 'T', 'R'}},
    {{'F', 'C', 'U', 'T'}}, {{'F', 'R', 'E', 'S'}},
    {{'C', 'R', 'S', 'H'}}, {{'E', 'C', 'H', 'O'}},
    {{'E', 'T', 'I', 'M'}}, {{'E', 'F', 'B', 'K'}},
    {{'C', 'H', 'O', 'R'}}, {{'F', 'L', 'N', 'G'}},
    {{'R', 'V', 'R', 'B'}}, {{'S', 'T', 'O', 'P'}},
    {{'M', 'V', 'E', 'L'}}, {{'M', 'D', 'C', 'C'}},
    {{'M', 'D', 'P', 'G'}}, {{'F', 'B', 'M', 'X'}},
    {{'F', 'B', 'T', 'N'}}, {{'L', 'E', 'G', 'A'}},
    {{'P', 'F', 'I', 'N'}},
}};

CommandCell cyclePerformanceCommand(const CommandCell& current,
                                    int direction) noexcept;

} // namespace piggy::host
