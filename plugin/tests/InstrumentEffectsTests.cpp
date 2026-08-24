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

void testRampsAndFeedbackStayFinite()
{
    piggy::audio::InstrumentEffects effects;
    effects.configureFeedback(0x40, 0x08);
    effects.rampCutoff(0x20, 4);
    effects.rampResonance(0x80, 4);
    effects.rampFeedbackMix(0x80, 4);
    effects.rampFeedbackTune(0x10, 4);
    float left[16]{};
    float right[16]{};
    left[0] = right[0] = 0.5f;
    effects.process(left, right, 16);
    CHECK(effects.cutoff() == 0x20);
    CHECK(effects.resonance() == 0x80);
    CHECK(effects.feedbackMix() == 0x80);
    CHECK(effects.feedbackTune() == 0x10);
    for (int frame = 0; frame < 16; ++frame) {
        CHECK(std::isfinite(left[frame]));
        CHECK(std::isfinite(right[frame]));
    }
}

} // namespace

int runInstrumentEffectsTests()
{
    testCommandMappingAndCrush();
    testResetRestoresPassThrough();
    testRampsAndFeedbackStayFinite();
    return failures;
}
