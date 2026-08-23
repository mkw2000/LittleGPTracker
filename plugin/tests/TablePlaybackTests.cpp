#include "core/TablePlayback.hpp"

#include <iostream>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::cerr << __FILE__ << ':' << __LINE__                           \
                      << ": check failed: " #condition << '\n';               \
            ++failures;                                                        \
        }                                                                      \
    } while (false)

void testIndependentLanesAdvance()
{
    piggy::host::Table table{};
    table[0].lanes[0] = {'V', 'O', 'L', 'M', 0x0080};
    table[0].lanes[1] = {'P', 'A', 'N', ' ', 0x0040};
    piggy::host::AtomicTable atomic;
    atomic.store(table);
    piggy::host::TablePlayback playback;

    const auto first = playback.process(atomic);
    CHECK(first.commands[0].is("VOLM"));
    CHECK(first.commands[1].is("PAN "));
    CHECK(playback.position(0) == 1);
    CHECK(playback.position(1) == 1);
}

void testHopRepeatMatchesPiggyFormat()
{
    piggy::host::Table table{};
    table[0].lanes[0] = {'H', 'O', 'P', ' ', 0x0202};
    table[2].lanes[0] = {'I', 'R', 'T', 'G', 0x0007};
    table[3].lanes[0] = {'V', 'O', 'L', 'M', 0x00FF};
    piggy::host::AtomicTable atomic;
    atomic.store(table);
    piggy::host::TablePlayback playback;

    auto tick = playback.process(atomic);
    CHECK(tick.rows[0] == 2);
    CHECK(tick.commands[0].is("IRTG"));
    CHECK(playback.position(0) == 3);

    // Let the lane wrap to row zero and exercise the second HOP visit.
    for (int count = 0; count < 13; ++count) playback.process(atomic);
    CHECK(playback.position(0) == 0);
    tick = playback.process(atomic);
    CHECK(tick.rows[0] == 2);
    CHECK(tick.commands[0].is("IRTG"));
}

} // namespace

int runTablePlaybackTests()
{
    testIndependentLanesAdvance();
    testHopRepeatMatchesPiggyFormat();
    return failures;
}
