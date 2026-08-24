#include "core/TrackEffects.hpp"

#include <cmath>
#include <iostream>
#include <vector>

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

void testEchoUsesPiggyStepUnits()
{
    piggy::audio::TrackEffects effects;
    CHECK(effects.prepare(8000.0));
    CHECK(effects.processCommand({'E', 'C', 'H', 'O', 0x00FF}));
    CHECK(effects.processCommand({'E', 'T', 'I', 'M', 0x0001}));

    // ETIM 01 means one full step (16/16). With an 800-frame step, the
    // impulse returns exactly 800 frames later.
    std::vector<float> left(801, 0.0f);
    std::vector<float> right(801, 0.0f);
    left[0] = right[0] = 0.5f;
    effects.process(left.data(), right.data(), 801, true, 800);
    CHECK(std::abs(left[799]) < 1.0e-7f);
    CHECK(std::abs(left[800] - 0.5f) < 1.0e-6f);
    CHECK(std::abs(right[800] - 0.5f) < 1.0e-6f);
}

void testAllCustomTrackCommandsRemainFinite()
{
    piggy::audio::TrackEffects effects;
    CHECK(effects.prepare(48000.0));
    CHECK(effects.processCommand({'C', 'H', 'O', 'R', 0x0080}));
    CHECK(effects.processCommand({'F', 'L', 'N', 'G', 0x0040}));
    CHECK(effects.processCommand({'R', 'V', 'R', 'B', 0x0060}));
    CHECK(effects.processCommand({'E', 'F', 'B', 'K', 0x00C0}));

    float left[512]{};
    float right[512]{};
    left[0] = 0.75f;
    right[0] = -0.75f;
    effects.process(left, right, 512, true, 6000);
    for (int frame = 0; frame < 512; ++frame) {
        CHECK(std::isfinite(left[frame]));
        CHECK(std::isfinite(right[frame]));
    }
}

} // namespace

int runTrackEffectsTests()
{
    testEchoUsesPiggyStepUnits();
    testAllCustomTrackCommandsRemainFinite();
    return failures;
}
