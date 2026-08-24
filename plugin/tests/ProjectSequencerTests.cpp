#include "project/ProjectSequencer.hpp"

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

piggy::project::ProjectSnapshot makeProject()
{
    piggy::project::ProjectSnapshot project;
    project.song[2].chains[0] = 3;
    project.song[3].chains[0] = 4;
    project.song[2].chains[1] = 5;
    project.chains[3][0].phrase = 7;
    project.chains[3][0].transpose = 2;
    project.chains[3][1].phrase = 8;
    project.chains[4][0].phrase = 9;
    project.chains[5][0].phrase = 10;
    project.phrases[7][0].note = 60;
    project.phrases[7][0].instrument = 6;
    project.phrases[7][1].note = 61;
    project.phrases[7][1].commands[0] = {
        piggy::project::CommandCode('P', 'R', 'O', 'B'), 0};
    project.phrases[7][2].note = 62;
    project.phrases[7][2].commands[0] = {
        piggy::project::CommandCode('D', 'L', 'A', 'Y'), 2};
    project.phrases[7][15].commands[0] = {
        piggy::project::CommandCode('H', 'O', 'P', ' '), 4};
    project.phrases[8][4].note = 64;
    project.phrases[9][0].note = 70;
    project.phrases[10][0].note = 48;
    return project;
}

const piggy::project::ProjectEvent* firstNote(
    const piggy::project::ProjectSlice& slice, std::uint8_t track)
{
    for (std::size_t index = 0; index < slice.eventCount; ++index) {
        const auto& event = slice.events[index];
        if (event.track == track &&
            event.type == piggy::project::ProjectEventType::NoteOn)
            return &event;
    }
    return nullptr;
}

void testInitialRowsAndIndependentTracks()
{
    auto project = makeProject();
    piggy::project::ProjectSequencer sequencer;
    sequencer.setProject(&project);
    const auto first = sequencer.processSlice(100);
    const auto* track0 = firstNote(first, 0);
    const auto* track1 = firstNote(first, 1);
    CHECK(track0 != nullptr);
    CHECK(track0 && track0->note == 62);
    CHECK(track0 && track0->instrument == 6);
    CHECK(track0 && track0->newInstrument);
    CHECK(track1 != nullptr);
    CHECK(track1 && track1->note == 48);
    CHECK(sequencer.position(0).songRow == 2);
    CHECK(sequencer.position(1).songRow == 2);
}

void testGrooveProbabilityAndDelay()
{
    auto project = makeProject();
    piggy::project::ProjectSequencer sequencer;
    sequencer.setProject(&project);
    sequencer.processSlice(0);
    for (std::int64_t slice = 1; slice <= 6; ++slice) {
        const auto output = sequencer.processSlice(slice);
        if (slice == 6) CHECK(firstNote(output, 0) == nullptr);
    }
    CHECK(sequencer.position(0).phraseRow == 1);
    for (std::int64_t slice = 7; slice <= 12; ++slice)
        sequencer.processSlice(slice);
    CHECK(sequencer.position(0).phraseRow == 2);
    CHECK(firstNote(sequencer.processSlice(13), 0) == nullptr);
    const auto delayed = sequencer.processSlice(14);
    const auto* note = firstNote(delayed, 0);
    CHECK(note != nullptr);
    CHECK(note && note->note == 64);
}

void testHopAndSongLoop()
{
    auto project = makeProject();
    piggy::project::ProjectSequencer sequencer;
    sequencer.setProject(&project);
    sequencer.processSlice(0);
    for (std::int64_t slice = 1; slice <= 15 * 6; ++slice)
        sequencer.processSlice(slice);
    CHECK(sequencer.position(0).phrase == 8);
    CHECK(sequencer.position(0).phraseRow == 4);
    for (std::int64_t slice = 15 * 6 + 1;
         slice <= 15 * 6 + 12 * 6; ++slice)
        sequencer.processSlice(slice);
    CHECK(sequencer.position(0).songRow == 3);

    for (std::int64_t slice = 15 * 6 + 12 * 6 + 1;
         slice <= 15 * 6 + 28 * 6; ++slice)
        sequencer.processSlice(slice);
    CHECK(sequencer.position(0).songRow == 2);
}

void testStopAndDiscontinuity()
{
    auto project = makeProject();
    project.phrases[7][0].commands[1] = {
        piggy::project::CommandCode('S', 'T', 'O', 'P'), 0};
    piggy::project::ProjectSequencer sequencer;
    sequencer.setProject(&project);
    const auto output = sequencer.processSlice(40);
    CHECK(output.songStopped);
    CHECK(sequencer.stopped());

    project.phrases[7][0].commands[1] = {};
    sequencer.setProject(&project);
    sequencer.processSlice(40);
    sequencer.processSlice(41);
    sequencer.processSlice(99);
    CHECK(sequencer.position(0).phraseRow == 0);
}

void testUndelayedNotePrecedesItsCommands()
{
    auto project = makeProject();
    project.phrases[7][0].commands[0] = {
        piggy::project::CommandCode('M', 'V', 'E', 'L'), 200};
    piggy::project::ProjectSequencer sequencer;
    sequencer.setProject(&project);
    const auto output = sequencer.processSlice(0);
    CHECK(output.eventCount >= 2);
    CHECK(output.events[0].type == piggy::project::ProjectEventType::NoteOn);
    CHECK(output.events[1].type == piggy::project::ProjectEventType::Command);
}

} // namespace

int runProjectSequencerTests()
{
    testInitialRowsAndIndependentTracks();
    testGrooveProbabilityAndDelay();
    testHopAndSongLoop();
    testStopAndDiscontinuity();
    testUndelayedNotePrecedesItsCommands();
    return failures;
}
