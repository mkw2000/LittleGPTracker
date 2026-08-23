#include "project/ProjectSnapshot.hpp"

#include <algorithm>

namespace piggy::project {
namespace {

constexpr CommandCode kTableCommand{'T', 'A', 'B', 'L'};

bool isPrintableCommandCharacter(char value) noexcept
{
    const auto byte = static_cast<unsigned char>(value);
    return byte >= 0x20 && byte <= 0x7E;
}

bool commandIsPrintable(const CommandCode& command) noexcept
{
    return std::all_of(command.characters.begin(), command.characters.end(),
                       isPrintableCommandCharacter);
}

void addIssue(ValidationResult& result, ValidationSeverity severity,
              ValidationArea area, ValidationCode code,
              std::size_t first = 0, std::size_t second = 0,
              std::size_t third = 0)
{
    result.issues.push_back(
        ValidationIssue{severity, area, code, first, second, third});
}

void validateNamedValues(const NamedValues& values, ValidationResult& result,
                         ValidationArea area, std::size_t owner)
{
    std::size_t index = 0;
    for (const auto& entry : values) {
        if (entry.first.empty())
            addIssue(result, ValidationSeverity::Error, area,
                     ValidationCode::EmptyUnknownName, owner, index);
        ++index;
    }
}

void validateCommand(const CommandCell& cell, ValidationResult& result,
                     ValidationArea area, std::size_t first,
                     std::size_t second, std::size_t lane)
{
    if (!commandIsPrintable(cell.command))
        addIssue(result, ValidationSeverity::Error, area,
                 ValidationCode::InvalidCommandCharacter, first, second,
                 lane);

    // TABL's current player masks the parameter to seven bits, so every raw
    // uint16 value remains representable. Keeping this branch explicit makes
    // it clear that table references are commands, not array ownership.
    if (cell.command == kTableCommand)
        (void)cell.parameter;
}

bool isByteValue(std::int32_t value) noexcept
{
    return value >= 0 && value <= 0xFF;
}

void validateSampleInstrument(const InstrumentSnapshot& instrument,
                              std::size_t index, ValidationResult& result)
{
    const SampleInstrumentSnapshot& sample = instrument.sample;

    const std::int32_t byteValues[] = {
        sample.volume,          sample.crushDrive, sample.downsample,
        sample.fineTune,        sample.pan,        sample.filterCutoff,
        sample.filterResonance, sample.filterType, sample.attenuation,
        sample.feedbackTune,    sample.feedbackMix, sample.echoSend,
        sample.echoFeedback,
    };
    for (std::int32_t value : byteValues) {
        if (!isByteValue(value)) {
            addIssue(result, ValidationSeverity::Error,
                     ValidationArea::Instrument,
                     ValidationCode::InvalidSampleValue, index);
            break;
        }
    }

    const auto loopMode = static_cast<std::int32_t>(sample.loopMode);
    if (sample.rootNote < 0 || sample.rootNote > 127 || sample.crush < 0 ||
        sample.interpolation < 0 || sample.filterMode < 0 ||
        loopMode < static_cast<std::int32_t>(SampleLoopMode::OneShot) ||
        loopMode > static_cast<std::int32_t>(SampleLoopMode::LoopSync) ||
        sample.renderedReverbPreset < 0 ||
        sample.renderedReverbPreset > 3 ||
        sample.renderedReverbTailMs < 0 ||
        sample.renderedReverbTailMs > 5000 ||
        sample.renderedReverbWetPercent < 0 ||
        sample.renderedReverbWetPercent > 100 ||
        sample.echoDelaySixteenths < 0 || sample.sliceCount < 1 ||
        sample.sliceCount > 0xFF) {
        addIssue(result, ValidationSeverity::Error,
                 ValidationArea::Instrument,
                 ValidationCode::InvalidSampleValue, index);
    }

    // Reverse instruments deliberately persist start/loop points above the
    // end frame. Sample length is not available at snapshot-validation time,
    // so only reject negative offsets here.
    if (sample.startFrame < 0 || sample.loopStartFrame < 0 ||
        sample.endFrame < 0) {
        addIssue(result, ValidationSeverity::Error,
                 ValidationArea::Instrument,
                 ValidationCode::InvalidSampleBounds, index);
    }

    if (sample.manualSliceMarkers.size() > kMaximumManualSliceMarkers)
        addIssue(result, ValidationSeverity::Error,
                 ValidationArea::Instrument,
                 ValidationCode::TooManyManualSliceMarkers, index,
                 sample.manualSliceMarkers.size());

    std::uint32_t previous = 0;
    for (std::size_t markerIndex = 0;
         markerIndex < sample.manualSliceMarkers.size(); ++markerIndex) {
        const std::uint32_t marker =
            sample.manualSliceMarkers[markerIndex];
        if (marker == 0 || marker <= previous || sample.endFrame <= 0 ||
            marker >= static_cast<std::uint32_t>(sample.endFrame)) {
            addIssue(result, ValidationSeverity::Error,
                     ValidationArea::Instrument,
                     ValidationCode::InvalidManualSliceMarker, index,
                     markerIndex);
        }
        previous = marker;
    }

    if (!sample.manualSliceMarkers.empty() &&
        sample.sliceCount !=
            static_cast<std::int32_t>(sample.manualSliceMarkers.size() + 1)) {
        addIssue(result, ValidationSeverity::Error,
                 ValidationArea::Instrument,
                 ValidationCode::SliceCountMismatch, index);
    }

    if (sample.table < -1 || sample.table >= static_cast<std::int32_t>(kTableCount))
        addIssue(result, ValidationSeverity::Error,
                 ValidationArea::Instrument,
                 ValidationCode::InvalidTableReference, index);
}

void validateMidiInstrument(const InstrumentSnapshot& instrument,
                            std::size_t index, ValidationResult& result)
{
    const MidiInstrumentSnapshot& midi = instrument.midi;
    if (midi.channel < 0 ||
        midi.channel >= static_cast<std::int32_t>(kMidiInstrumentCount)) {
        addIssue(result, ValidationSeverity::Error,
                 ValidationArea::Instrument,
                 ValidationCode::InvalidMidiChannel, index);
    }
    if (midi.noteLengthTicks < 0 || !isByteValue(midi.volume))
        addIssue(result, ValidationSeverity::Error,
                 ValidationArea::Instrument,
                 ValidationCode::InvalidMidiValue, index);
    if (midi.table < -1 || midi.table >= static_cast<std::int32_t>(kTableCount))
        addIssue(result, ValidationSeverity::Error,
                 ValidationArea::Instrument,
                 ValidationCode::InvalidTableReference, index);
}

} // namespace

MixerSnapshot::MixerSnapshot() noexcept
{
    volume.fill(0xFF);
    highPass.fill(0);
    lowPass.fill(0);
    for (std::size_t index = 0; index < bus.size(); ++index)
        bus[index] = static_cast<std::int8_t>(index);
}

ProjectSnapshot::ProjectSnapshot()
{
    for (std::size_t index = 0; index < instruments.size(); ++index) {
        InstrumentSnapshot& instrument = instruments[index];
        if (index < kSampleInstrumentCount) {
            instrument.kind = InstrumentKind::Sample;
            instrument.persistedTypeName = "Sample";
        } else {
            instrument.kind = InstrumentKind::Midi;
            instrument.persistedTypeName = "Midi";
            instrument.midi.channel =
                static_cast<std::int32_t>(index - kSampleInstrumentCount);
        }
    }
}

bool ValidationResult::valid() const noexcept
{
    return errorCount() == 0;
}

std::size_t ValidationResult::errorCount() const noexcept
{
    return static_cast<std::size_t>(std::count_if(
        issues.begin(), issues.end(), [](const ValidationIssue& issue) {
            return issue.severity == ValidationSeverity::Error;
        }));
}

ValidationResult validate(const ProjectSnapshot& snapshot)
{
    ValidationResult result;

    if (snapshot.settings.tableRatio <= 0)
        addIssue(result, ValidationSeverity::Error, ValidationArea::Project,
                 ValidationCode::InvalidTableRatio);
    if (snapshot.settings.tempo <= 0 || snapshot.settings.tempo > 999)
        addIssue(result, ValidationSeverity::Error, ValidationArea::Project,
                 ValidationCode::InvalidTempo);
    validateNamedValues(snapshot.settings.unknownValues, result,
                        ValidationArea::Project, 0);
    validateNamedValues(snapshot.unknownValues, result,
                        ValidationArea::Project, 1);

    for (std::size_t phrase = 0; phrase < snapshot.phrases.size(); ++phrase) {
        for (std::size_t row = 0; row < snapshot.phrases[phrase].size();
             ++row) {
            const PhraseRow& phraseRow = snapshot.phrases[phrase][row];
            if (phraseRow.note != kEmptyReference && phraseRow.note > 127)
                addIssue(result, ValidationSeverity::Error,
                         ValidationArea::Phrase, ValidationCode::InvalidNote,
                         phrase, row);
            if (phraseRow.instrument != kEmptyReference &&
                phraseRow.instrument >= kInstrumentCount) {
                addIssue(result, ValidationSeverity::Error,
                         ValidationArea::Phrase,
                         ValidationCode::InvalidInstrumentReference, phrase,
                         row);
            }
            for (std::size_t lane = 0; lane < phraseRow.commands.size();
                 ++lane) {
                validateCommand(phraseRow.commands[lane], result,
                                ValidationArea::Phrase, phrase, row, lane);
            }
        }
    }

    for (std::size_t table = 0; table < snapshot.tables.size(); ++table) {
        for (std::size_t row = 0; row < snapshot.tables[table].size(); ++row) {
            const TableRow& tableRow = snapshot.tables[table][row];
            for (std::size_t lane = 0; lane < tableRow.lanes.size(); ++lane) {
                validateCommand(tableRow.lanes[lane], result,
                                ValidationArea::Table, table, row, lane);
            }
        }
    }

    for (std::size_t groove = 0; groove < snapshot.grooves.size(); ++groove) {
        bool reachedEnd = false;
        for (std::size_t row = 0; row < snapshot.grooves[groove].ticks.size();
             ++row) {
            const std::uint8_t tick = snapshot.grooves[groove].ticks[row];
            if (tick == kEmptyReference) {
                reachedEnd = true;
            } else if (!reachedEnd && tick == 0) {
                addIssue(result, ValidationSeverity::Error,
                         ValidationArea::Groove,
                         ValidationCode::InvalidGrooveTick, groove, row);
            } else if (reachedEnd) {
                addIssue(result, ValidationSeverity::Warning,
                         ValidationArea::Groove,
                         ValidationCode::InvalidGrooveTick, groove, row);
            }
        }
    }

    for (std::size_t track = 0; track < kSongTrackCount; ++track) {
        if (snapshot.mixer.bus[track] < 0 ||
            snapshot.mixer.bus[track] >=
                static_cast<std::int8_t>(kSongTrackCount)) {
            addIssue(result, ValidationSeverity::Error,
                     ValidationArea::Mixer, ValidationCode::InvalidMixerBus,
                     track);
        }
        if (snapshot.mixer.highPass[track] > 2)
            addIssue(result, ValidationSeverity::Error,
                     ValidationArea::Mixer, ValidationCode::InvalidHighPass,
                     track);
        const std::uint16_t lowPass = snapshot.mixer.lowPass[track];
        if (lowPass != 0 && (lowPass < 20 || lowPass > 20000))
            addIssue(result, ValidationSeverity::Error,
                     ValidationArea::Mixer, ValidationCode::InvalidLowPass,
                     track);
    }
    validateNamedValues(snapshot.mixer.unknownValues, result,
                        ValidationArea::Mixer, 0);

    for (std::size_t index = 0; index < snapshot.instruments.size(); ++index) {
        const InstrumentSnapshot& instrument = snapshot.instruments[index];
        if (instrument.persistedTypeName.empty())
            addIssue(result, ValidationSeverity::Error,
                     ValidationArea::Instrument,
                     ValidationCode::InvalidInstrumentTypeName, index);

        switch (instrument.kind) {
        case InstrumentKind::Sample:
            validateSampleInstrument(instrument, index, result);
            break;
        case InstrumentKind::Midi:
            validateMidiInstrument(instrument, index, result);
            break;
        case InstrumentKind::Unknown:
            break;
        }

        validateNamedValues(instrument.unknownParameters, result,
                            ValidationArea::Instrument, index);
    }

    return result;
}

} // namespace piggy::project
