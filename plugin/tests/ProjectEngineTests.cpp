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

void appendU16(std::vector<std::uint8_t>& bytes, std::uint16_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
}

void appendU32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}

std::vector<std::uint8_t> makeTestWav()
{
    constexpr std::uint32_t frames = 256;
    constexpr std::uint32_t dataBytes = frames * 2;
    std::vector<std::uint8_t> bytes;
    bytes.reserve(44 + dataBytes);
    bytes.insert(bytes.end(), {'R', 'I', 'F', 'F'});
    appendU32(bytes, 36 + dataBytes);
    bytes.insert(bytes.end(), {'W', 'A', 'V', 'E'});
    bytes.insert(bytes.end(), {'f', 'm', 't', ' '});
    appendU32(bytes, 16);
    appendU16(bytes, 1);
    appendU16(bytes, 1);
    appendU32(bytes, 48000);
    appendU32(bytes, 96000);
    appendU16(bytes, 2);
    appendU16(bytes, 16);
    bytes.insert(bytes.end(), {'d', 'a', 't', 'a'});
    appendU32(bytes, dataBytes);
    for (std::uint32_t frame = 0; frame < frames; ++frame)
        appendU16(bytes, 12000);
    return bytes;
}

std::unique_ptr<piggy::project::ProjectRuntime> makeRuntime()
{
    auto runtime = std::make_unique<piggy::project::ProjectRuntime>();
    runtime->snapshot = std::make_unique<piggy::project::ProjectSnapshot>();
    auto& project = *runtime->snapshot;
    project.song[0].chains[0] = 1;
    project.chains[1][0].phrase = 1;
    project.phrases[1][0].note = 60;
    project.phrases[1][0].instrument = 0;

    auto loaded = piggy::audio::loadWavBytes(makeTestWav(), "test.wav");
    auto sample = std::make_unique<piggy::audio::WavSampleAsset>(
        std::move(loaded.asset));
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

void testSameRowMidiVelocityAppliesBeforeNoteOn()
{
    const auto runtime = makeRuntime();
    auto& row = runtime->snapshot->phrases[2][0];
    row.commands[0] = {
        piggy::project::CommandCode('M', 'V', 'E', 'L'), 200};
    piggy::audio::ProjectEngine engine;
    CHECK(engine.prepare(48000.0, 64));
    engine.setRuntime(runtime.get());
    const auto tick = engine.processSlice(0);
    CHECK(tick.midiCount == 2);
    CHECK(tick.midi[0].status == 0xB3);
    CHECK(tick.midi[1].status == 0x93);
    CHECK(tick.midi[1].data2 == 100);
}

void testMidiRetriggerRepeatsAtPiggyTickInterval()
{
    const auto runtime = makeRuntime();
    runtime->snapshot->instruments[128].midi.noteLengthTicks = 0;
    runtime->snapshot->phrases[2][0].commands[0] = {
        piggy::project::CommandCode('R', 'T', 'R', 'G'), 2};
    piggy::audio::ProjectEngine engine;
    CHECK(engine.prepare(48000.0, 64));
    engine.setRuntime(runtime.get());
    const auto first = engine.processSlice(0);
    CHECK(first.midiCount == 2);
    const auto repeat = engine.processSlice(1);
    CHECK(repeat.midiCount == 2);
    CHECK(repeat.midi[0].status == 0x83);
    CHECK(repeat.midi[1].status == 0x93);
    CHECK(repeat.midi[1].data2 == 127);
}

void testPortableProjectAssetPackage()
{
    const auto runtime = makeRuntime();
    runtime->sampleAssets[1] = runtime->sampleAssets[0];
    const std::vector<std::uint8_t> package =
        piggy::project::encodeProjectAssetPackage(*runtime);
    CHECK(!package.empty());

    piggy::project::ProjectRuntime restored;
    restored.snapshot = std::make_unique<piggy::project::ProjectSnapshot>();
    std::string error;
    CHECK(piggy::project::applyProjectAssetPackage(
        restored, package, error));
    CHECK(restored.ownedSamples.size() == 1);
    CHECK(restored.sampleAssets[0] != nullptr);
    CHECK(restored.sampleAssets[0] == restored.sampleAssets[1]);
    CHECK(restored.sampleAssets[0] &&
          restored.sampleAssets[0]->frameCount == 256);

    std::vector<std::uint8_t> truncated(package.begin(), package.end() - 1);
    CHECK(!piggy::project::applyProjectAssetPackage(
        restored, truncated, error));
}

void testProjectMixerGainAndFilters()
{
    auto runtime = makeRuntime();
    runtime->snapshot->mixer.volume[0] = 128;
    runtime->snapshot->settings.pregain = 50;
    runtime->snapshot->settings.masterVolume = 50;
    runtime->snapshot->mixer.highPass[0] = 1;
    piggy::audio::ProjectEngine engine;
    CHECK(engine.prepare(48000.0, 64));
    engine.setRuntime(runtime.get());
    engine.processSlice(0);

    std::array<std::vector<float>, 18> storage;
    std::array<float*, 18> outputs{};
    for (std::size_t channel = 0; channel < outputs.size(); ++channel) {
        storage[channel].assign(64, 0.0f);
        outputs[channel] = storage[channel].data();
    }
    engine.render(outputs.data(), outputs.size(), 0, 64, 6000, 1.0f);
    CHECK(std::abs(storage[2][0]) > 0.01f);
    CHECK(std::abs(storage[2][63]) < std::abs(storage[2][0]));
    CHECK(std::abs(storage[0][0] / storage[2][0] - 0.0625f) < 1.0e-5f);
}

} // namespace

int runProjectEngineTests()
{
    testEightLaneAudioAndMidi();
    testRuntimeSwapResetsLanes();
    testSameRowMidiVelocityAppliesBeforeNoteOn();
    testMidiRetriggerRepeatsAtPiggyTickInterval();
    testPortableProjectAssetPackage();
    testProjectMixerGainAndFilters();
    return failures;
}
