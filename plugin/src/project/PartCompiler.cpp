#include "project/PartCompiler.hpp"

#include <algorithm>

namespace piggy::project {
namespace {

piggy::host::CommandCell convert(const CommandCell& source) noexcept
{
    piggy::host::CommandCell destination;
    destination.command = source.command.characters;
    destination.parameter = source.parameter;
    return destination;
}

bool phraseUsed(const ProjectSnapshot& snapshot, std::size_t phrase) noexcept
{
    for (const PhraseRow& row : snapshot.phrases[phrase]) {
        if (row.note != kEmptyReference || row.instrument != kEmptyReference ||
            row.commands[0].command != kNoCommand ||
            row.commands[1].command != kNoCommand) return true;
    }
    return false;
}

} // namespace

CompiledPart compileFirstPart(const ProjectSnapshot& snapshot) noexcept
{
    CompiledPart part;
    bool arranged = false;
    for (std::size_t songRow = 0; songRow < kSongRowCount && !arranged;
         ++songRow) {
        for (std::size_t track = 0; track < kSongTrackCount && !arranged;
             ++track) {
            const std::uint8_t chain = snapshot.song[songRow].chains[track];
            if (chain == kEmptyReference || chain >= kChainCount) continue;
            for (std::size_t chainRow = 0; chainRow < kChainRowCount;
                 ++chainRow) {
                const std::uint8_t phrase =
                    snapshot.chains[chain][chainRow].phrase;
                if (phrase == kEmptyReference || phrase >= kPhraseCount)
                    continue;
                part.songTrack = track;
                part.songRow = songRow;
                part.chain = chain;
                part.chainRow = chainRow;
                part.phraseIndex = phrase;
                arranged = true;
                break;
            }
        }
    }
    if (!arranged) {
        for (std::size_t phrase = 0; phrase < kPhraseCount; ++phrase) {
            if (phraseUsed(snapshot, phrase)) {
                part.phraseIndex = phrase;
                break;
            }
        }
    }

    const std::uint8_t transpose = arranged
        ? snapshot.chains[part.chain][part.chainRow].transpose : 0;
    bool foundInstrument = false;
    for (std::size_t row = 0; row < kPhraseRowCount; ++row) {
        const PhraseRow& source = snapshot.phrases[part.phraseIndex][row];
        piggy::host::PhraseRow& destination = part.phrase[row];
        destination.note = source.note;
        if (source.note != kEmptyReference) {
            const std::uint8_t transposed = static_cast<std::uint8_t>(
                source.note + transpose);
            destination.note = transposed < 128
                ? transposed : piggy::host::kNoNote;
        }
        destination.velocity = 100;
        destination.probability = 0xFF;
        destination.commands[0] = convert(source.commands[0]);
        destination.commands[1] = convert(source.commands[1]);
        for (const piggy::host::CommandCell& command : destination.commands)
            if (command.is("PROB"))
                destination.probability =
                    static_cast<std::uint8_t>(command.parameter);
        if (!foundInstrument && source.instrument != kEmptyReference &&
            source.instrument < kInstrumentCount) {
            part.instrumentIndex = source.instrument;
            foundInstrument = true;
        }
    }

    const InstrumentSnapshot& instrument =
        snapshot.instruments[part.instrumentIndex];
    part.instrumentKind = instrument.kind;
    part.sampleInstrument = instrument.sample;
    part.midiInstrument = instrument.midi;

    int table = instrument.kind == InstrumentKind::Midi
        ? instrument.midi.table : instrument.sample.table;
    for (const piggy::host::PhraseRow& row : part.phrase)
        for (const piggy::host::CommandCell& command : row.commands)
            if (command.is("TABL")) table = command.parameter & 0x7F;
    part.tableIndex = table >= 0 && table < static_cast<int>(kTableCount)
        ? static_cast<std::size_t>(table) : 0;

    for (std::size_t row = 0; row < kTableRowCount; ++row)
        for (std::size_t lane = 0; lane < kTableLaneCount; ++lane)
            part.table[row].lanes[lane] = convert(
                snapshot.tables[part.tableIndex][row].lanes[lane]);
    return part;
}

} // namespace piggy::project
