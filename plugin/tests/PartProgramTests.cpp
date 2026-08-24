#include "core/PartProgram.hpp"

#include <iostream>
#include <string>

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

void testProgramRoundTrip()
{
    piggy::host::PartProgram original = piggy::host::makeDefaultPartProgram();
    original.phrases[7][3].note = 72;
    original.phrases[7][3].commands[0] = {'T', 'A', 'B', 'L', 0x000c};
    original.chains[4][2] = {7, -12};
    original.tables[12][9].lanes[2] = {'R', 'T', 'R', 'G', 0x0103};

    const std::string encoded = piggy::host::encodePartProgram(original);
    piggy::host::PartProgram decoded;
    CHECK(piggy::host::decodePartProgram(encoded, decoded));
    CHECK(decoded.phrases[7][3].note == 72);
    CHECK(decoded.phrases[7][3].commands[0].parameter == 0x000c);
    CHECK(decoded.chains[4][2].phrase == 7);
    CHECK(decoded.chains[4][2].transpose == -12);
    CHECK(decoded.tables[12][9].lanes[2].is("RTRG"));
    CHECK(decoded.tables[12][9].lanes[2].parameter == 0x0103);
}

void testRejectsInvalidProgram()
{
    const std::string valid = piggy::host::encodePartProgram(
        piggy::host::makeDefaultPartProgram());
    piggy::host::PartProgram output;
    CHECK(!piggy::host::decodePartProgram(valid.substr(1), output));
    std::string malformed = valid;
    malformed[4] = 'Z';
    CHECK(!piggy::host::decodePartProgram(malformed, output));
    malformed = valid;
    // First chain phrase byte begins after prefix, phrases, and tables.
    const std::size_t chainOffset = 2 + 16 * 482 + 16 * 578;
    malformed[chainOffset] = '1';
    malformed[chainOffset + 1] = '0';
    CHECK(!piggy::host::decodePartProgram(malformed, output));
}

void testAtomicProgram()
{
    piggy::host::AtomicPartProgram atomic;
    piggy::host::PartProgram edited = piggy::host::makeDefaultPartProgram();
    edited.phrases[2][5].note = 64;
    edited.chains[3][1] = {2, 7};
    atomic.store(edited);
    CHECK(atomic.phraseRow(2, 5).note == 64);
    CHECK(atomic.chainCell(3, 1).phrase == 2);
    CHECK(atomic.chainCell(3, 1).transpose == 7);
    CHECK(atomic.storeEncoded(atomic.encode()));
}

} // namespace

int runPartProgramTests()
{
    testProgramRoundTrip();
    testRejectsInvalidProgram();
    testAtomicProgram();
    return failures;
}
