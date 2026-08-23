#include "core/PhraseState.hpp"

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

void testRoundTrip()
{
    const piggy::host::Phrase original = piggy::host::makeDefaultPhrase();
    const std::string encoded = piggy::host::encodePhrase(original);
    CHECK(encoded.size() == 96);

    piggy::host::Phrase decoded;
    CHECK(piggy::host::decodePhrase(encoded, decoded));
    for (std::size_t index = 0; index < decoded.size(); ++index) {
        CHECK(decoded[index].note == original[index].note);
        CHECK(decoded[index].velocity == original[index].velocity);
        CHECK(decoded[index].probability == original[index].probability);
    }
}

void testRejectsMalformedState()
{
    piggy::host::Phrase decoded = piggy::host::makeDefaultPhrase();
    CHECK(!piggy::host::decodePhrase("00", decoded));

    std::string malformed(96, '0');
    malformed[7] = 'Z';
    CHECK(!piggy::host::decodePhrase(malformed, decoded));

    std::string outOfRange = piggy::host::encodePhrase(
        piggy::host::makeDefaultPhrase());
    outOfRange[0] = '8';
    outOfRange[1] = '0';
    CHECK(!piggy::host::decodePhrase(outOfRange, decoded));
}

void testAtomicPhraseStore()
{
    piggy::host::AtomicPhrase phrase;
    piggy::host::Phrase edited = piggy::host::makeDefaultPhrase();
    edited[3].note = 64;
    edited[3].velocity = 72;
    edited[3].probability = 100;
    phrase.store(edited);

    const piggy::host::PhraseRow row = phrase.row(3);
    CHECK(row.note == 64);
    CHECK(row.velocity == 72);
    CHECK(row.probability == 100);
    CHECK(phrase.storeEncoded(phrase.encode()));
}

} // namespace

int runPhraseStateTests()
{
    testRoundTrip();
    testRejectsMalformedState();
    testAtomicPhraseStore();
    return failures;
}
