#include "core/HostTransport.hpp"

#include <cstdint>
#include <iostream>
#include <vector>

int runPhraseStateTests();
int runProjectSnapshotTests();
int runSampleVoiceTests();
int runSampleEditorStateTests();
int runWavSampleTests();
int runCommandStateTests();
int runTablePlaybackTests();
int runTrackEffectsTests();
int runInstrumentEffectsTests();
int runProjectCodecTests();
int runPartCompilerTests();
int runPartProgramTests();
int runPartLauncherTests();
int runProjectSequencerTests();
int runProjectEngineTests();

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

std::vector<piggy::host::SliceBoundary> collect(
    piggy::host::TransportClock& clock,
    const piggy::host::Position& position,
    std::uint32_t frames)
{
    clock.beginBlock(position, frames);
    std::vector<piggy::host::SliceBoundary> boundaries;
    piggy::host::SliceBoundary boundary;
    while (clock.nextBoundary(boundary))
        boundaries.push_back(boundary);
    return boundaries;
}

void testExactSliceCadence()
{
    piggy::host::TransportClock clock(48000.0);
    piggy::host::Position position;
    position.playing = true;
    position.frame = 0;
    position.quarterPositionValid = true;
    position.quarterPosition = 0.0;
    position.beatsPerMinute = 120.0;

    const auto boundaries = collect(clock, position, 4096);
    CHECK(boundaries.size() == 5);
    CHECK(boundaries[0].frameOffset == 0);
    CHECK(boundaries[1].frameOffset == 1000);
    CHECK(boundaries[4].frameOffset == 4000);
    CHECK(boundaries[0].startsStep());
    CHECK(!boundaries[1].startsStep());
    CHECK(boundaries[0].phraseStep == 0);
}

void testBlocksDoNotDuplicateBoundaries()
{
    piggy::host::TransportClock clock(48000.0);
    piggy::host::Position first;
    first.playing = true;
    first.quarterPositionValid = true;
    first.beatsPerMinute = 120.0;
    const auto firstBoundaries = collect(clock, first, 4096);
    CHECK(firstBoundaries.back().absoluteSlice == 4);

    piggy::host::Position second = first;
    second.frame = 4096;
    second.quarterPosition = 4096.0 / 24000.0;
    const auto secondBoundaries = collect(clock, second, 4096);
    CHECK(!secondBoundaries.empty());
    CHECK(secondBoundaries[0].absoluteSlice == 5);
    CHECK(secondBoundaries[0].frameOffset == 904);
    CHECK(secondBoundaries[1].absoluteSlice == 6);
    CHECK(secondBoundaries[1].frameOffset == 1904);
    CHECK(secondBoundaries[1].startsStep());
    CHECK(secondBoundaries[1].phraseStep == 1);
}

void testTempoAndTransportDiscontinuities()
{
    piggy::host::TransportClock clock(48000.0);
    piggy::host::Position stopped;
    stopped.playing = false;
    stopped.quarterPositionValid = true;
    CHECK(collect(clock, stopped, 4096).empty());

    piggy::host::Position playing = stopped;
    playing.playing = true;
    playing.quarterPosition = 1.0;
    playing.beatsPerMinute = 60.0;
    auto boundaries = collect(clock, playing, 4096);
    CHECK(boundaries.size() == 3);
    CHECK(boundaries[0].frameOffset == 0);
    CHECK(boundaries[1].frameOffset == 2000);
    CHECK(boundaries[0].absoluteSlice == 24);
    CHECK(boundaries[0].phraseStep == 4);

    playing.frame = 100000;
    playing.quarterPosition = 8.5;
    boundaries = collect(clock, playing, 1024);
    CHECK(!boundaries.empty());
    CHECK(boundaries[0].frameOffset == 0);
    CHECK(boundaries[0].phraseStep == 2);
}

void testVariableBlockSizesRemainMonotonic()
{
    piggy::host::TransportClock clock(44100.0);
    const std::uint32_t sizes[] = {1, 17, 64, 127, 512, 1024};
    std::uint64_t frame = 0;
    std::int64_t lastSlice = -1;

    for (int cycle = 0; cycle < 100; ++cycle) {
        const std::uint32_t size = sizes[cycle % 6];
        piggy::host::Position position;
        position.playing = true;
        position.frame = frame;
        position.quarterPositionValid = true;
        position.quarterPosition = static_cast<double>(frame) /
                                   (44100.0 * 60.0 / 137.0);
        position.beatsPerMinute = 137.0;
        const auto boundaries = collect(clock, position, size);
        for (const auto& boundary : boundaries) {
            CHECK(boundary.frameOffset < size);
            CHECK(boundary.absoluteSlice > lastSlice);
            lastSlice = boundary.absoluteSlice;
        }
        frame += size;
    }
}

} // namespace

int main()
{
    testExactSliceCadence();
    testBlocksDoNotDuplicateBoundaries();
    testTempoAndTransportDiscontinuities();
    testVariableBlockSizesRemainMonotonic();
    failures += runPhraseStateTests();
    failures += runProjectSnapshotTests();
    failures += runSampleVoiceTests();
    failures += runSampleEditorStateTests();
    failures += runWavSampleTests();
    failures += runCommandStateTests();
    failures += runTablePlaybackTests();
    failures += runTrackEffectsTests();
    failures += runInstrumentEffectsTests();
    failures += runProjectCodecTests();
    failures += runPartCompilerTests();
    failures += runPartProgramTests();
    failures += runPartLauncherTests();
    failures += runProjectSequencerTests();
    failures += runProjectEngineTests();

    if (failures != 0) {
        std::cerr << failures << " Piggy host-core test(s) failed\n";
        return 1;
    }
    std::cout << "Piggy host-core tests passed\n";
    return 0;
}
