#pragma once

#include "core/CommandState.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace piggy::host {

struct TableTick {
    std::array<CommandCell, kTableLanes> commands{};
    std::array<std::uint8_t, kTableLanes> rows{};
};

// Instance-owned extraction of Piggy's three independently advancing table
// lanes. One process call corresponds to one table slice. HOP loop counters
// retain the custom checkout's high-byte repeat/low-nibble destination format.
class TablePlayback {
public:
    void reset() noexcept;
    TableTick process(const AtomicTable& table) noexcept;
    TableTick process(const Table& table) noexcept;

    std::uint8_t position(std::size_t lane) const noexcept;

private:
    TableTick processCells(const Table& table) noexcept;
    std::array<std::uint8_t, kTableLanes> positions_{};
    std::array<std::array<std::uint8_t, kTableLanes>, kTableRows>
        hopCounts_{};
};

} // namespace piggy::host
