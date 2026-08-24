#include "core/TablePlayback.hpp"

namespace piggy::host {

void TablePlayback::reset() noexcept
{
    positions_.fill(0);
    for (auto& row : hopCounts_) row.fill(0);
}

TableTick TablePlayback::process(const AtomicTable& table) noexcept
{
    return processCells(table.snapshot());
}

TableTick TablePlayback::process(const Table& table) noexcept
{
    return processCells(table);
}

TableTick TablePlayback::processCells(const Table& table) noexcept
{
    TableTick tick;
    std::array<bool, kTableLanes> hopped{};

    for (std::size_t lane = 0; lane < kTableLanes; ++lane) {
        const std::uint8_t initialPosition = positions_[lane];
        CommandCell command = table[initialPosition].lanes[lane];
        if (command.is("HOP ")) {
            const std::uint8_t repeat = static_cast<std::uint8_t>(
                command.parameter >> 8);
            std::uint8_t& remaining = hopCounts_[initialPosition][lane];
            if (remaining == 0) remaining = repeat;
            else --remaining;

            if (remaining != 0 || repeat == 0)
                positions_[lane] = command.parameter & 0x0F;
            else
                positions_[lane] = (initialPosition + 1) & 0x0F;
            hopped[lane] = true;
            command = table[positions_[lane]].lanes[lane];
        }
        tick.rows[lane] = positions_[lane];
        tick.commands[lane] = command;
    }

    for (std::size_t lane = 0; lane < kTableLanes; ++lane) {
        const CommandCell current = table[positions_[lane]].lanes[lane];
        if (!current.is("HOP ") || !hopped[lane])
            positions_[lane] = (positions_[lane] + 1) & 0x0F;
    }
    return tick;
}

std::uint8_t TablePlayback::position(std::size_t lane) const noexcept
{
    return lane < kTableLanes ? positions_[lane] : 0;
}

} // namespace piggy::host
