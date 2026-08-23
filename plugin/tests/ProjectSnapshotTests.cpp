#include "project/ProjectSnapshot.hpp"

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

using namespace piggy::project;

void testExactCheckoutDimensions()
{
    static_assert(kSongTrackCount == 8);
    static_assert(kSongRowCount == 256);
    static_assert(kChainCount == 255);
    static_assert(kChainRowCount == 16);
    static_assert(kPhraseCount == 255);
    static_assert(kPhraseRowCount == 16);
    static_assert(kTableCount == 128);
    static_assert(kTableRowCount == 16);
    static_assert(kTableLaneCount == 3);
    static_assert(kGrooveCount == 32);
    static_assert(kSampleInstrumentCount == 128);
    static_assert(kMidiInstrumentCount == 16);
    static_assert(kInstrumentCount == 144);
    static_assert(kMaximumManualSliceMarkers == 15);

    ProjectSnapshot snapshot;
    CHECK(snapshot.song.size() == 256);
    CHECK(snapshot.song[0].chains.size() == 8);
    CHECK(snapshot.chains.size() == 255);
    CHECK(snapshot.phrases[0][0].commands.size() == 2);
    CHECK(snapshot.tables[0][0].lanes.size() == 3);
}

void testDefaultsAreStructurallyValid()
{
    const ProjectSnapshot snapshot;
    const ValidationResult result = validate(snapshot);
    CHECK(result.valid());
    CHECK(result.errorCount() == 0);
    CHECK(result.issues.empty());

    CHECK(snapshot.song[0].chains[0] == kEmptyReference);
    CHECK(snapshot.chains[0][0].phrase == kEmptyReference);
    CHECK(snapshot.phrases[0][0].note == kEmptyReference);
    CHECK(snapshot.phrases[0][0].instrument == kEmptyReference);
    CHECK(snapshot.phrases[0][0].commands[0].command == kNoCommand);
    CHECK(snapshot.grooves[0].ticks[0] == 6);
    CHECK(snapshot.grooves[0].ticks[1] == 6);
    CHECK(snapshot.grooves[0].ticks[2] == kEmptyReference);

    CHECK(snapshot.instruments[0].kind == InstrumentKind::Sample);
    CHECK(snapshot.instruments[127].kind == InstrumentKind::Sample);
    CHECK(snapshot.instruments[128].kind == InstrumentKind::Midi);
    CHECK(snapshot.instruments[143].midi.channel == 15);
}

void testSnapshotOwnershipIsDeep()
{
    ProjectSnapshot original;
    original.settings.unknownValues["future project value"] = "original";
    original.instruments[3].sample.sampleFileName = "break.wav";
    original.instruments[3].sample.endFrame = 1000;
    original.instruments[3].sample.sliceCount = 3;
    original.instruments[3].sample.manualSliceMarkers = {250, 700};
    original.instruments[3].unknownParameters["future instrument value"] =
        "kept";

    ProjectSnapshot copy = original;
    copy.settings.unknownValues["future project value"] = "changed";
    copy.instruments[3].sample.sampleFileName = "other.wav";
    copy.instruments[3].sample.manualSliceMarkers[0] = 300;
    copy.instruments[3].unknownParameters["future instrument value"] =
        "changed";

    CHECK(original.settings.unknownValues.at("future project value") ==
          "original");
    CHECK(original.instruments[3].sample.sampleFileName == "break.wav");
    CHECK(original.instruments[3].sample.manualSliceMarkers[0] == 250);
    CHECK(original.instruments[3].unknownParameters.at(
              "future instrument value") == "kept");
    CHECK(validate(original).valid());
    CHECK(validate(copy).valid());
}

void testCustomFieldsAndUnknownValuesRemainRepresentable()
{
    ProjectSnapshot snapshot;
    PhraseRow& phrase = snapshot.phrases[0x2A][5];
    phrase.note = 60;
    phrase.instrument = 3;
    phrase.commands[0] = {CommandCode{'P', 'R', 'O', 'B'}, 0x0080};
    phrase.commands[1] = {CommandCode{'R', 'V', 'R', 'B'}, 0x00C0};

    TableRow& table = snapshot.tables[4][7];
    table.lanes[0] = {CommandCode{'E', 'C', 'H', 'O'}, 0x00FF};
    table.lanes[1] = {CommandCode{'E', 'T', 'I', 'M'}, 0x0020};
    table.lanes[2] = {CommandCode{'E', 'F', 'B', 'K'}, 0x0080};

    SampleInstrumentSnapshot& sample = snapshot.instruments[3].sample;
    sample.sampleFileName = "amen.wav";
    sample.endFrame = 16000;
    sample.sliceCount = 4;
    sample.manualSliceMarkers = {4000, 8000, 12000};
    sample.echoSend = 0x90;
    sample.echoDelaySixteenths = 0x18;
    sample.echoFeedback = 0x70;
    sample.echoPingPong = true;
    sample.renderedReverbPreset = 1;
    sample.renderedReverbTailMs = 2200;
    sample.renderedReverbWetPercent = 35;
    snapshot.instruments[3].unknownParameters["future"] = "value";

    SampleInstrumentSnapshot& reverse = snapshot.instruments[4].sample;
    reverse.sampleFileName = "reverse.wav";
    reverse.startFrame = 15999;
    reverse.loopStartFrame = 15999;
    reverse.endFrame = 0;

    CHECK(validate(snapshot).valid());
    CHECK(snapshot.phrases[0x2A][5].commands[0].parameter == 0x0080);
    CHECK(snapshot.tables[4][7].lanes[2].command ==
          CommandCode('E', 'F', 'B', 'K'));
    CHECK(snapshot.instruments[3].unknownParameters.at("future") == "value");
}

void testValidationOrderIsDeterministic()
{
    ProjectSnapshot snapshot;
    snapshot.settings.tableRatio = 0;
    snapshot.settings.tempo = 0;
    snapshot.phrases[1][2].note = 0x80;
    snapshot.phrases[1][2].instrument = 0xFE;
    snapshot.phrases[1][2].commands[0].command =
        CommandCode{'P', 'R', static_cast<char>(1), 'B'};
    snapshot.grooves[1].ticks[0] = 0;
    snapshot.mixer.bus[0] = 8;
    snapshot.instruments[0].sample.endFrame = 100;
    snapshot.instruments[0].sample.sliceCount = 2;
    snapshot.instruments[0].sample.manualSliceMarkers = {0};
    snapshot.instruments[128].midi.channel = 16;

    const ValidationResult first = validate(snapshot);
    const ValidationResult second = validate(snapshot);
    CHECK(!first.valid());
    CHECK(first.errorCount() == first.issues.size());
    CHECK(first.issues.size() == second.issues.size());

    for (std::size_t index = 0; index < first.issues.size(); ++index) {
        CHECK(first.issues[index].severity == second.issues[index].severity);
        CHECK(first.issues[index].area == second.issues[index].area);
        CHECK(first.issues[index].code == second.issues[index].code);
        CHECK(first.issues[index].first == second.issues[index].first);
        CHECK(first.issues[index].second == second.issues[index].second);
        CHECK(first.issues[index].third == second.issues[index].third);
    }

    CHECK(first.issues.size() == 9);
    CHECK(first.issues[0].code == ValidationCode::InvalidTableRatio);
    CHECK(first.issues[1].code == ValidationCode::InvalidTempo);
    CHECK(first.issues[2].area == ValidationArea::Phrase);
    CHECK(first.issues[2].code == ValidationCode::InvalidNote);
    CHECK(first.issues[3].code ==
          ValidationCode::InvalidInstrumentReference);
    CHECK(first.issues[4].code == ValidationCode::InvalidCommandCharacter);
}

void testManualSliceValidation()
{
    ProjectSnapshot snapshot;
    SampleInstrumentSnapshot& sample = snapshot.instruments[7].sample;
    sample.endFrame = 1000;
    sample.sliceCount = 4;
    sample.manualSliceMarkers = {100, 100, 1100};

    const ValidationResult result = validate(snapshot);
    CHECK(!result.valid());

    std::size_t markerErrors = 0;
    for (const ValidationIssue& issue : result.issues) {
        if (issue.code == ValidationCode::InvalidManualSliceMarker)
            ++markerErrors;
    }
    CHECK(markerErrors == 2);
}

} // namespace

int runProjectSnapshotTests()
{
    testExactCheckoutDimensions();
    testDefaultsAreStructurallyValid();
    testSnapshotOwnershipIsDeep();
    testCustomFieldsAndUnknownValuesRemainRepresentable();
    testValidationOrderIsDeterministic();
    testManualSliceValidation();
    return failures;
}

#if defined(PIGGY_PROJECT_SNAPSHOT_TEST_MAIN)
int main()
{
    const int result = runProjectSnapshotTests();
    if (result != 0) {
        std::cerr << result << " ProjectSnapshot test(s) failed\n";
        return 1;
    }
    std::cout << "ProjectSnapshot tests passed\n";
    return 0;
}
#endif
