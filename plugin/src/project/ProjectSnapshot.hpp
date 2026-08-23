#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace piggy::project {

// This snapshot schema is intentionally derived from this checkout, not from
// upstream LittleGPTracker. Authoritative source locations are recorded in
// SCHEMA_SOURCES.md beside this file. In particular, keep these dimensions in
// sync with Application/Model/{Song,Chain,Phrase,Table,Groove}.h and instrument
// fields in Application/Instruments/{SampleInstrument,MidiInstrument}.cpp.
constexpr std::size_t kSongTrackCount = 8;
constexpr std::size_t kSongRowCount = 256;
constexpr std::size_t kChainCount = 0xFF;
constexpr std::size_t kChainRowCount = 16;
constexpr std::size_t kPhraseCount = 0xFF;
constexpr std::size_t kPhraseRowCount = 16;
constexpr std::size_t kTableCount = 0x80;
constexpr std::size_t kTableRowCount = 16;
constexpr std::size_t kTableLaneCount = 3;
constexpr std::size_t kGrooveCount = 0x20;
constexpr std::size_t kGrooveRowCount = 16;
constexpr std::size_t kSampleInstrumentCount = 0x80;
constexpr std::size_t kMidiInstrumentCount = 0x10;
constexpr std::size_t kInstrumentCount =
    kSampleInstrumentCount + kMidiInstrumentCount;
constexpr std::size_t kMaximumManualSliceMarkers = 15;

constexpr std::uint8_t kEmptyReference = 0xFF;

// A command is kept as four explicit characters instead of an integer FourCC.
// This is independent of host endianness and still preserves unknown commands.
struct CommandCode {
    std::array<char, 4> characters{{'-', '-', '-', '-'}};

    constexpr CommandCode() noexcept = default;
    constexpr CommandCode(char a, char b, char c, char d) noexcept
        : characters{{a, b, c, d}}
    {
    }

    constexpr bool operator==(const CommandCode& other) const noexcept
    {
        return characters == other.characters;
    }

    constexpr bool operator!=(const CommandCode& other) const noexcept
    {
        return !(*this == other);
    }
};

constexpr CommandCode kNoCommand{};

struct CommandCell {
    CommandCode command;
    std::uint16_t parameter = 0;
};

// Ordered maps make diagnostics and future serialization deterministic while
// retaining named fields introduced by later forks or SDK revisions.
using NamedValues = std::map<std::string, std::string, std::less<>>;

struct ProjectSettings {
    std::string formatVersion = "1";
    std::int32_t tableRatio = 1;
    std::int32_t tempo = 138;
    std::int32_t masterVolume = 100;
    std::int32_t pregain = 100;
    std::int32_t softClip = 0;
    std::int32_t softClipGain = 0;
    bool wrap = false;
    std::int32_t transpose = 0;
    std::int32_t scale = 0;
    std::int32_t renderMode = 0;
    std::string midiDevice;
    NamedValues unknownValues;
};

struct SongRow {
    // Storage order mirrors Song::data_: channel + 8 * row.
    std::array<std::uint8_t, kSongTrackCount> chains;

    SongRow() noexcept { chains.fill(kEmptyReference); }
};

struct ChainRow {
    std::uint8_t phrase = kEmptyReference;

    // Preserve the byte exactly. The current player adds this raw byte to the
    // note and relies on byte arithmetic for negative transpositions.
    std::uint8_t transpose = 0;
};

struct PhraseRow {
    std::uint8_t note = kEmptyReference;
    std::uint8_t instrument = kEmptyReference;
    std::array<CommandCell, 2> commands{};
};

struct TableRow {
    std::array<CommandCell, kTableLaneCount> lanes{};
};

struct GrooveSnapshot {
    std::array<std::uint8_t, kGrooveRowCount> ticks;

    GrooveSnapshot() noexcept
    {
        ticks.fill(kEmptyReference);
        ticks[0] = 6;
        ticks[1] = 6;
    }
};

struct MixerSnapshot {
    std::array<std::int8_t, kSongTrackCount> bus{};
    std::array<std::uint8_t, kSongTrackCount> volume{};
    std::array<std::uint8_t, kSongTrackCount> highPass{};
    std::array<std::uint16_t, kSongTrackCount> lowPass{};
    NamedValues unknownValues;

    MixerSnapshot() noexcept;
};

enum class InstrumentKind : std::uint8_t {
    Sample,
    Midi,
    Unknown,
};

enum class SampleLoopMode : std::int32_t {
    OneShot = 0,
    Loop = 1,
    PingPong = 2,
    Oscillator = 3,
    LoopSync = 4,
};

struct SampleInstrumentSnapshot {
    std::string sampleFileName;
    std::int32_t volume = 0x80;
    std::int32_t interpolation = 0;
    std::int32_t crush = 16;
    std::int32_t crushDrive = 0xFF;
    std::int32_t downsample = 0;
    std::int32_t rootNote = 60;
    std::int32_t fineTune = 0x7F;
    std::int32_t pan = 0x7F;
    std::int32_t filterCutoff = 0xFF;
    std::int32_t filterResonance = 0;
    std::int32_t filterType = 0;
    std::int32_t filterMode = 0;
    std::int32_t attenuation = 0xFF;
    std::int32_t startFrame = 0;
    SampleLoopMode loopMode = SampleLoopMode::OneShot;
    std::int32_t sliceCount = 1;

    // Frame offsets corresponding to the checkout's persistent
    // "slice markers" value (ascending hexadecimal values separated by ',').
    std::vector<std::uint32_t> manualSliceMarkers;

    std::int32_t loopStartFrame = 0;
    std::int32_t endFrame = 0;
    std::int32_t table = -1;
    bool tableAutomation = false;
    std::int32_t feedbackTune = 0xB0;
    std::int32_t feedbackMix = 0;

    // Custom fork parameters from SampleInstrument.cpp.
    std::int32_t renderedReverbPreset = 3;
    std::int32_t renderedReverbTailMs = 1000;
    std::int32_t renderedReverbWetPercent = 45;
    std::int32_t echoSend = 0;
    std::int32_t echoDelaySixteenths = 0x20;
    std::int32_t echoFeedback = 0x80;
    bool echoPingPong = false;
};

struct MidiInstrumentSnapshot {
    std::int32_t channel = 0;
    std::int32_t noteLengthTicks = 0;
    std::int32_t volume = 0xFF;
    std::int32_t table = -1;
    bool tableAutomation = false;
};

struct InstrumentSnapshot {
    InstrumentKind kind = InstrumentKind::Sample;

    // Preserve the TYPE attribute when a future/fork-specific instrument is
    // not understood. Known entries use "Sample" or "Midi".
    std::string persistedTypeName = "Sample";
    SampleInstrumentSnapshot sample;
    MidiInstrumentSnapshot midi;
    NamedValues unknownParameters;
};

struct ProjectSnapshot {
    ProjectSettings settings;
    std::array<SongRow, kSongRowCount> song;
    std::array<std::array<ChainRow, kChainRowCount>, kChainCount> chains;
    std::array<std::array<PhraseRow, kPhraseRowCount>, kPhraseCount> phrases;
    std::array<std::array<TableRow, kTableRowCount>, kTableCount> tables;
    std::array<GrooveSnapshot, kGrooveCount> grooves;
    MixerSnapshot mixer;
    std::array<InstrumentSnapshot, kInstrumentCount> instruments;

    // Named root-level compatibility data that does not belong to one of the
    // currently understood persistent services.
    NamedValues unknownValues;

    ProjectSnapshot();
};

enum class ValidationSeverity : std::uint8_t {
    Warning,
    Error,
};

enum class ValidationArea : std::uint8_t {
    Project,
    Song,
    Chain,
    Phrase,
    Table,
    Groove,
    Mixer,
    Instrument,
};

enum class ValidationCode : std::uint8_t {
    InvalidTableRatio,
    InvalidTempo,
    EmptyUnknownName,
    InvalidNote,
    InvalidInstrumentReference,
    InvalidCommandCharacter,
    InvalidGrooveTick,
    InvalidMixerBus,
    InvalidHighPass,
    InvalidLowPass,
    InvalidInstrumentTypeName,
    InvalidSampleValue,
    InvalidSampleBounds,
    TooManyManualSliceMarkers,
    InvalidManualSliceMarker,
    SliceCountMismatch,
    InvalidTableReference,
    InvalidMidiChannel,
    InvalidMidiValue,
};

struct ValidationIssue {
    ValidationSeverity severity = ValidationSeverity::Error;
    ValidationArea area = ValidationArea::Project;
    ValidationCode code = ValidationCode::InvalidTempo;

    // Meaning is determined by area: e.g. phrase/row/lane or
    // instrument/marker. Unused coordinates are zero.
    std::size_t first = 0;
    std::size_t second = 0;
    std::size_t third = 0;
};

struct ValidationResult {
    std::vector<ValidationIssue> issues;

    bool valid() const noexcept;
    std::size_t errorCount() const noexcept;
};

// Structural validation is intended for loading/UI/worker threads. It owns a
// diagnostic vector and must not be called from the audio process callback.
ValidationResult validate(const ProjectSnapshot& snapshot);

} // namespace piggy::project
