#include "core/CommandState.hpp"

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

void testTableRoundTripAndAtomicStore()
{
    piggy::host::Table original = piggy::host::makeDefaultTable();
    original[0].lanes[0] = {'P', 'L', 'O', 'F', 0x1002};
    original[3].lanes[1] = {'H', 'O', 'P', ' ', 0x0201};
    original[15].lanes[2] = {'P', 'A', 'N', ' ', 0x00FE};

    const std::string encoded = piggy::host::encodeTable(original);
    piggy::host::Table decoded;
    CHECK(piggy::host::decodeTable(encoded, decoded));
    CHECK(decoded[0].lanes[0].is("PLOF"));
    CHECK(decoded[0].lanes[0].parameter == 0x1002);
    CHECK(decoded[3].lanes[1].is("HOP "));

    piggy::host::AtomicTable atomic;
    atomic.store(decoded);
    CHECK(atomic.cell(15, 2).is("PAN "));
    CHECK(atomic.cell(15, 2).parameter == 0x00FE);
    CHECK(atomic.storeEncoded(atomic.encode()));
}

void testRejectsMalformedTable()
{
    piggy::host::Table table;
    CHECK(!piggy::host::decodeTable("T1", table));
    std::string encoded = piggy::host::encodeTable(table);
    encoded[10] = 'Z';
    CHECK(!piggy::host::decodeTable(encoded, table));
}

void testCommandCyclePreservesParameter()
{
    piggy::host::CommandCell cell;
    cell.parameter = 0xCAFE;
    cell = piggy::host::cyclePerformanceCommand(cell, 1);
    CHECK(cell.is("ARPG"));
    CHECK(cell.parameter == 0xCAFE);
    cell = piggy::host::cyclePerformanceCommand(cell, -1);
    CHECK(cell.empty());
}

} // namespace

int runCommandStateTests()
{
    testTableRoundTripAndAtomicStore();
    testRejectsMalformedTable();
    testCommandCyclePreservesParameter();
    return failures;
}
