#include "core/ProjectEngine.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <memory>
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

std::unique_ptr<piggy::project::ProjectRuntime> makeRuntime()
{
    auto runtime = std::make_unique<piggy::project::ProjectRuntime>();
    runtime->snapshot = std::make_unique<piggy::project::ProjectSnapshot>();
    auto& project = *runtime->snapshot;
    project.song[0].chains[0] = 1;
    project.chains[1][0].phrase = 1;
    project.phrases[1][0].note = 60;
    project.phrases[1][0].instrument = 0;

    auto sample = std::make_unique<piggy::audio::WavSampleAsset>();
    sample->channelCount = 1;
    sample->sampleRate = 48000.0;
    sample->frameCount = 256;
    sample->rootNote = 60;
    sample->interleaved.assign(256, 12000);
    runtime->sampleAssets[0] = sample.get();
    runtime->ownedSamples.push_back(std::move(sample));

    project.song[0].chains[1] = 2;
    project.chains[2][0].phrase = 2;
    project.phrases[2][0].note = 64;
    project.phrases[2][0].instrument = 128;
    project.instruments[128].kind = piggy::project::InstrumentKind::Midi;
    project.instruments[128].midi.channel = 3;
    project.instruments[128].midi.volume = 200;
    project.instruments[128].midi.noteLengthTicks = 2;
    return runtime;
}

void testEightLaneAudioAndMidi()
{
    const auto runtime = makeRuntime();
    piggy::audio::ProjectEngine engine;
    CHECK(engine.prepare(48000.0, 64));
    engine.setRuntime(runtime.get());
    const auto tick = engine.processSlice(0);
    CHECK(tick.midiCount == 2);
    CHECK(tick.midi[0].status == 0xB3);
    CHECK(tick.midi[1].status == 0x93);
    CHECK(tick.midi[1].data1 == 64);

    std::array<std::vector<float>, 18> storage;
    std::array<float*, 18> outputs{};
    for (std::size_t channel = 0; channel < outputs.size(); ++channel) {
        storage[channel].assign(96, 0.0f);
        outputs[channel] = storage[channel].data();
    }
    engine.render(outputs.data(), outputs.size(), 0, 96, 6000, 1.0f);
    CHECK(std::abs(storage[0][0]) > 0.01f);
    CHECK(std::abs(storage[2][0]) > 0.01f);
    CHECK(std::abs(storage[4][0]) < 1.0e-7f);
    CHECK(std::abs(storage[0][0] - storage[2][0]) < 1.0e-6f);

    const auto noteOff = engine.processSlice(1);
    bool foundOff = false;
    for (std::size_t index = 0; index < noteOff.midiCount; ++index)
        foundOff = foundOff || noteOff.midi[index].status == 0x83;
    CHECK(foundOff);
}

void testRuntimeSwapResetsLanes()
{
    const auto runtime = makeRuntime();
    piggy::audio::ProjectEngine engine;
    CHECK(engine.prepare(44100.0, 32));
    engine.setRuntime(runtime.get());
    engine.processSlice(0);
    CHECK(engine.position(0).active);
    engine.setRuntime(nullptr);
    CHECK(!engine.active());
}

} // namespace

int runProjectEngineTests()
{
    testEightLaneAudioAndMidi();
    testRuntimeSwapResetsLanes();
    return failures;
}
