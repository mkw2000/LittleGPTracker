#include "core/SampleVoice.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <utility>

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

#define CHECK_NEAR(actual, expected, tolerance)                                \
    do {                                                                       \
        if (std::abs((actual) - (expected)) > (tolerance)) {                   \
            std::cerr << __FILE__ << ':' << __LINE__                           \
                      << ": expected " << (expected) << ", got "             \
                      << (actual) << '\n';                                     \
            ++failures;                                                        \
        }                                                                      \
    } while (false)

constexpr float normalized(std::int16_t sample) noexcept
{
    return static_cast<float>(sample) / 32768.0f;
}

constexpr float fullPiggyVolume() noexcept
{
    return 255.0f / 256.0f;
}

piggy::audio::SampleVoiceTrigger hardLeftTrigger() noexcept
{
    piggy::audio::SampleVoiceTrigger trigger;
    trigger.volume = 0xff;
    trigger.pan = 0xfe;
    trigger.interpolation = piggy::audio::SampleInterpolation::Nearest;
    trigger.stereoMapping = piggy::audio::StereoMapping::Natural;
    return trigger;
}

void testSampleRateAndPitch()
{
    const std::int16_t pcm[] = {0, 4000, 8000, 12000, 16000, 20000};
    piggy::audio::PcmSampleView sample{pcm, 6, 1, 24000.0, 60};
    piggy::audio::SampleVoice voice;
    CHECK(voice.prepare(48000.0));
    CHECK(voice.setSample(sample));

    auto trigger = hardLeftTrigger();
    trigger.interpolation = piggy::audio::SampleInterpolation::Linear;
    CHECK(voice.start(trigger));
    CHECK_NEAR(voice.playbackRate(), 0.5, 1.0e-12);

    float left[4]{};
    float right[4]{};
    CHECK(voice.process(left, right, 4) == 4);
    CHECK_NEAR(left[0], 0.0f, 1.0e-7f);
    CHECK_NEAR(left[1], normalized(2000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(left[2], normalized(4000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(left[3], normalized(6000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(voice.positionFrames(), 2.0, 1.0e-12);

    trigger.midiNote = 72;
    CHECK(voice.start(trigger));
    CHECK_NEAR(voice.playbackRate(), 1.0, 1.0e-12);

    trigger.midiNote = 60;
    trigger.fineTune = 0xff;
    CHECK(voice.start(trigger));
    CHECK_NEAR(voice.playbackRate(),
               0.5 * std::exp2(1.0 / 12.0), 1.0e-12);
}

void testStartEndAndReverseOneShot()
{
    const std::int16_t pcm[] = {1000, 2000, 3000, 4000};
    piggy::audio::SampleVoice voice;
    CHECK(voice.prepare(44100.0));
    CHECK(voice.setSample({pcm, 4, 1, 44100.0, 60}));

    auto trigger = hardLeftTrigger();
    trigger.startFrame = 1;
    trigger.endFrame = 3;
    CHECK(voice.start(trigger));

    float left[5]{};
    float right[5]{};
    CHECK(voice.process(left, right, 5) == 2);
    CHECK_NEAR(left[0], normalized(2000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(left[1], normalized(3000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(left[2], 0.0f, 1.0e-7f);
    CHECK(!voice.active());

    trigger.startFrame = 3;
    trigger.endFrame = 0;
    CHECK(voice.start(trigger));
    CHECK(voice.reverse());
    CHECK(voice.process(left, right, 5) == 4);
    CHECK_NEAR(left[0], normalized(4000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(left[1], normalized(3000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(left[2], normalized(2000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(left[3], normalized(1000) * fullPiggyVolume(), 1.0e-6f);
    CHECK_NEAR(left[4], 0.0f, 1.0e-7f);
    CHECK(!voice.active());
}

void testLoopAndPingPong()
{
    const std::int16_t pcm[] = {1000, 2000, 3000, 4000};
    piggy::audio::SampleVoice voice;
    CHECK(voice.prepare(44100.0));
    CHECK(voice.setSample({pcm, 4, 1, 44100.0, 60}));

    auto trigger = hardLeftTrigger();
    trigger.loopMode = piggy::audio::SampleLoopMode::Loop;
    trigger.loopStartFrame = 1;
    trigger.endFrame = 4;
    CHECK(voice.start(trigger));

    float left[8]{};
    float right[8]{};
    CHECK(voice.process(left, right, 6) == 6);
    const int forwardExpected[] = {1000, 2000, 3000, 4000, 2000, 3000};
    for (int index = 0; index < 6; ++index) {
        CHECK_NEAR(left[index],
                   normalized(static_cast<std::int16_t>(forwardExpected[index])) *
                       fullPiggyVolume(),
                   1.0e-6f);
    }

    trigger.startFrame = 3;
    trigger.loopStartFrame = 3;
    trigger.endFrame = 0;
    CHECK(voice.start(trigger));
    CHECK(voice.process(left, right, 6) == 6);
    const int reverseExpected[] = {4000, 3000, 2000, 1000, 4000, 3000};
    for (int index = 0; index < 6; ++index) {
        CHECK_NEAR(left[index],
                   normalized(static_cast<std::int16_t>(reverseExpected[index])) *
                       fullPiggyVolume(),
                   1.0e-6f);
    }

    trigger.startFrame = 1;
    trigger.loopStartFrame = 1;
    trigger.endFrame = 4;
    trigger.loopMode = piggy::audio::SampleLoopMode::PingPong;
    CHECK(voice.start(trigger));
    CHECK(voice.process(left, right, 8) == 8);
    const int pingPongExpected[] = {
        2000, 3000, 4000, 3000, 2000, 3000, 4000, 3000};
    for (int index = 0; index < 8; ++index) {
        CHECK_NEAR(left[index],
                   normalized(static_cast<std::int16_t>(pingPongExpected[index])) *
                       fullPiggyVolume(),
                   1.0e-6f);
    }
}

void testStereoMappingAndPanLaw()
{
    const std::int16_t pcm[] = {4000, -8000, 2000, -4000};
    piggy::audio::SampleVoice voice;
    CHECK(voice.prepare(44100.0));
    CHECK(voice.setSample({pcm, 2, 2, 44100.0, 60}));

    auto trigger = hardLeftTrigger();
    trigger.pan = 0x7f;
    trigger.endFrame = 2;
    trigger.stereoMapping = piggy::audio::StereoMapping::Natural;
    CHECK(voice.start(trigger));

    float left[1]{};
    float right[1]{};
    CHECK(voice.process(left, right, 1) == 1);
    const float centerPan = 0x5a82 / 32768.0f;
    CHECK_NEAR(left[0], normalized(4000) * fullPiggyVolume() * centerPan,
               1.0e-6f);
    CHECK_NEAR(right[0], normalized(-8000) * fullPiggyVolume() * centerPan,
               1.0e-6f);

    trigger.stereoMapping = piggy::audio::StereoMapping::LegacyPiggySwapped;
    CHECK(voice.start(trigger));
    CHECK(voice.process(left, right, 1) == 1);
    CHECK_NEAR(left[0], normalized(-8000) * fullPiggyVolume() * centerPan,
               1.0e-6f);
    CHECK_NEAR(right[0], normalized(4000) * fullPiggyVolume() * centerPan,
               1.0e-6f);

    trigger.stereoMapping = piggy::audio::StereoMapping::Natural;
    trigger.pan = 0;
    CHECK(voice.start(trigger));
    CHECK(voice.process(left, right, 1) == 1);
    CHECK_NEAR(left[0], 0.0f, 1.0e-7f);
    CHECK_NEAR(right[0], normalized(-8000) * fullPiggyVolume(), 1.0e-6f);
}

void testReplaceAddAndInstanceIsolation()
{
    const std::int16_t pcm[] = {1000, 2000, 3000, 4000};
    piggy::audio::SampleVoice first;
    piggy::audio::SampleVoice second;
    CHECK(first.prepare(44100.0));
    CHECK(second.prepare(44100.0));
    CHECK(first.setSample({pcm, 4, 1, 44100.0, 60}));
    CHECK(second.setSample({pcm, 4, 1, 44100.0, 60}));

    auto firstTrigger = hardLeftTrigger();
    auto secondTrigger = hardLeftTrigger();
    secondTrigger.startFrame = 2;
    CHECK(first.start(firstTrigger));
    CHECK(second.start(secondTrigger));

    float left[2] = {1.0f, 1.0f};
    float right[2] = {1.0f, 1.0f};
    CHECK(first.process(left, right, 1) == 1);
    CHECK_NEAR(first.positionFrames(), 1.0, 1.0e-12);
    CHECK_NEAR(second.positionFrames(), 2.0, 1.0e-12);

    const float firstContribution =
        normalized(1000) * fullPiggyVolume();
    CHECK_NEAR(left[0], firstContribution, 1.0e-6f);
    // A one-frame process call owns only frame zero. Samples beyond the
    // supplied frame count remain untouched.
    CHECK_NEAR(left[1], 1.0f, 1.0e-7f);

    CHECK(second.process(left, right, 1, true) == 1);
    CHECK_NEAR(left[0], firstContribution +
                   normalized(3000) * fullPiggyVolume(), 1.0e-6f);

    first.stop();
    left[0] = 0.25f;
    right[0] = -0.25f;
    CHECK(first.process(left, right, 1, true) == 0);
    CHECK_NEAR(left[0], 0.25f, 1.0e-7f);
    CHECK_NEAR(right[0], -0.25f, 1.0e-7f);
    CHECK(first.process(left, right, 1, false) == 0);
    CHECK_NEAR(left[0], 0.0f, 1.0e-7f);
    CHECK_NEAR(right[0], 0.0f, 1.0e-7f);
}

void testRejectsInvalidConfiguration()
{
    const std::int16_t pcm[] = {1, 2, 3, 4};
    piggy::audio::SampleVoice voice;
    CHECK(!voice.prepare(0.0));
    CHECK(voice.prepare(48000.0));
    CHECK(!voice.setSample({pcm, 4, 3, 48000.0, 60}));
    CHECK(voice.setSample({pcm, 4, 1, 48000.0, 60}));

    auto trigger = hardLeftTrigger();
    trigger.startFrame = 2;
    trigger.endFrame = 2;
    CHECK(!voice.start(trigger));

    trigger.loopMode = piggy::audio::SampleLoopMode::Loop;
    trigger.startFrame = 0;
    trigger.loopStartFrame = 3;
    trigger.endFrame = 3;
    CHECK(!voice.start(trigger));
}

void testRealtimePitchAndPositionCommands()
{
    const std::int16_t pcm[] = {1000, 2000, 3000, 4000};
    piggy::audio::SampleVoice voice;
    CHECK(voice.prepare(44100.0));
    CHECK(voice.setSample({pcm, 4, 1, 44100.0, 60}));
    auto trigger = hardLeftTrigger();
    CHECK(voice.start(trigger));
    CHECK_NEAR(voice.playbackRate(), 1.0, 1.0e-12);
    CHECK(voice.setPitch(72));
    CHECK_NEAR(voice.playbackRate(), 2.0, 1.0e-12);

    voice.seekFrame(2.0);
    CHECK_NEAR(voice.positionFrames(), 2.0, 1.0e-12);
    voice.shiftPosition(3.0);
    CHECK_NEAR(voice.positionFrames(), 1.0, 1.0e-12);
    voice.shiftPosition(-2.0);
    CHECK_NEAR(voice.positionFrames(), 3.0, 1.0e-12);
}

void testRealtimeCommandRamps()
{
    const std::int16_t pcm[] = {1000, 1000, 1000, 1000, 1000, 1000,
                                1000, 1000, 1000, 1000, 1000, 1000};
    piggy::audio::SampleVoice voice;
    CHECK(voice.prepare(44100.0));
    CHECK(voice.setSample({pcm, 12, 1, 44100.0, 60}));
    auto trigger = hardLeftTrigger();
    trigger.loopMode = piggy::audio::SampleLoopMode::Loop;
    trigger.loopStartFrame = 0;
    trigger.endFrame = 12;
    CHECK(voice.start(trigger));
    CHECK(voice.rampPitch(72, 4));
    voice.rampVolume(0, 4);
    voice.rampPan(0xfe, 4);
    float left[4]{};
    float right[4]{};
    CHECK(voice.process(left, right, 2) == 2);
    CHECK_NEAR(voice.playbackRate(), 1.5, 1.0e-12);
    CHECK(voice.process(left + 2, right + 2, 2) == 2);
    CHECK_NEAR(voice.playbackRate(), 2.0, 1.0e-12);
    CHECK(std::abs(left[3]) < std::abs(left[0]));
}

static_assert(noexcept(std::declval<piggy::audio::SampleVoice&>().process(
    nullptr, nullptr, 0)), "audio processing must remain noexcept");

} // namespace

int runSampleVoiceTests()
{
    testSampleRateAndPitch();
    testStartEndAndReverseOneShot();
    testLoopAndPingPong();
    testStereoMappingAndPanLaw();
    testReplaceAddAndInstanceIsolation();
    testRejectsInvalidConfiguration();
    testRealtimePitchAndPositionCommands();
    testRealtimeCommandRamps();
    return failures;
}

#ifdef PIGGY_SAMPLE_VOICE_TEST_MAIN
int main()
{
    const int result = runSampleVoiceTests();
    if (result != 0) {
        std::cerr << result << " SampleVoice test(s) failed\n";
        return 1;
    }
    std::cout << "SampleVoice tests passed\n";
    return 0;
}
#endif
