#include "core/InstrumentEffects.hpp"

#include <cmath>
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

void testCommandMappingAndCrush()
{
    piggy::audio::InstrumentEffects effects;
    CHECK(effects.processCommand({'F', 'L', 'T', 'R', 0x8040}));
    CHECK(effects.cutoff() == 0x80);
    CHECK(effects.resonance() == 0x40);
    CHECK(effects.processCommand({'C', 'R', 'S', 'H', 0x8008}));
    CHECK(effects.crushBits() == 8);

    float left[] = {0.12345f, -0.23456f};
    float right[] = {0.33333f, -0.44444f};
    effects.process(left, right, 2);
    for (int frame = 0; frame < 2; ++frame) {
        CHECK(std::isfinite(left[frame]));
        CHECK(std::isfinite(right[frame]));
    }
}

void testResetRestoresPassThrough()
{
    piggy::audio::InstrumentEffects effects;
    effects.processCommand({'C', 'R', 'S', 'H', 0x4004});
    effects.reset();
    float left = 0.25f;
    float right = -0.5f;
    effects.process(&left, &right, 1);
    CHECK(std::abs(left - 0.25f) < 1.0e-7f);
    CHECK(std::abs(right + 0.5f) < 1.0e-7f);
}

} // namespace

int runInstrumentEffectsTests()
{
    testCommandMappingAndCrush();
    testResetRestoresPassThrough();
    return failures;
}
