#include "project/PartCompiler.hpp"

#include <algorithm>
#include <array>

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

template <std::size_t Capacity>
std::size_t appendUnique(std::array<std::size_t, Capacity>& values,
                         std::size_t& count, std::size_t value) noexcept
{
    for (std::size_t index = 0; index < count; ++index)
        if (values[index] == value) return index;
    if (count >= Capacity) return Capacity;
    values[count] = value;
    return count++;
}

piggy::host::Phrase compilePhrase(const ProjectSnapshot& snapshot,
                                  std::size_t phrase,
                                  std::uint8_t transpose,
                                  std::size_t& instrumentIndex,
                                  bool& foundInstrument) noexcept
{
    piggy::host::Phrase result{};
    for (std::size_t row = 0; row < kPhraseRowCount; ++row) {
        const PhraseRow& source = snapshot.phrases[phrase][row];
        piggy::host::PhraseRow& destination = result[row];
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
            instrumentIndex = source.instrument;
            foundInstrument = true;
        }
    }
    return result;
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
    part.phrase = compilePhrase(snapshot, part.phraseIndex, transpose,
                                part.instrumentIndex, foundInstrument);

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

CompiledPartBank compileFirstTrackBank(
    const ProjectSnapshot& snapshot) noexcept
{
    CompiledPartBank bank;
    bank.program = piggy::host::makeDefaultPartProgram();

    bool foundTrack = false;
    for (std::size_t track = 0; track < kSongTrackCount && !foundTrack;
         ++track) {
        for (std::size_t row = 0; row < kSongRowCount; ++row) {
            if (snapshot.song[row].chains[track] != kEmptyReference) {
                bank.songTrack = track;
                foundTrack = true;
                break;
            }
        }
    }

    std::array<std::size_t, piggy::host::kPartChainCount> chains{};
    std::array<std::size_t, piggy::host::kPartPhraseCount> phrases{};
    std::array<std::size_t, piggy::host::kPartTableCount> tables{};
    std::size_t chainCount = 0;
    std::size_t phraseCount = 0;
    std::size_t tableCount = 0;

    if (foundTrack) {
        for (std::size_t row = 0; row < kSongRowCount; ++row) {
            const std::uint8_t chain = snapshot.song[row].chains[bank.songTrack];
            if (chain != kEmptyReference && chain < kChainCount)
                appendUnique(chains, chainCount, chain);
        }
        for (std::size_t compactChain = 0; compactChain < chainCount;
             ++compactChain) {
            const std::size_t sourceChain = chains[compactChain];
            for (std::size_t row = 0; row < kChainRowCount; ++row) {
                const std::uint8_t phrase =
                    snapshot.chains[sourceChain][row].phrase;
                if (phrase != kEmptyReference && phrase < kPhraseCount)
                    appendUnique(phrases, phraseCount, phrase);
            }
        }
    }
    if (phraseCount == 0) {
        for (std::size_t phrase = 0;
             phrase < kPhraseCount && phraseCount < phrases.size(); ++phrase)
            if (phraseUsed(snapshot, phrase))
                appendUnique(phrases, phraseCount, phrase);
    }

    bool foundInstrument = false;
    for (std::size_t compactPhrase = 0; compactPhrase < phraseCount;
         ++compactPhrase) {
        bank.program.phrases[compactPhrase] = compilePhrase(
            snapshot, phrases[compactPhrase], 0, bank.instrumentIndex,
            foundInstrument);
    }
    for (std::size_t compactChain = 0; compactChain < chainCount;
         ++compactChain) {
        const std::size_t sourceChain = chains[compactChain];
        for (std::size_t row = 0; row < kChainRowCount; ++row) {
            const ChainRow& source = snapshot.chains[sourceChain][row];
            auto& destination = bank.program.chains[compactChain][row];
            destination.transpose = static_cast<std::int8_t>(source.transpose);
            destination.phrase = piggy::host::kEmptyPartPhrase;
            if (source.phrase == kEmptyReference) continue;
            for (std::size_t compactPhrase = 0;
                 compactPhrase < phraseCount; ++compactPhrase)
                if (phrases[compactPhrase] == source.phrase) {
                    destination.phrase = static_cast<std::uint8_t>(compactPhrase);
                    break;
                }
        }
    }

    const InstrumentSnapshot& instrument =
        snapshot.instruments[bank.instrumentIndex];
    bank.instrumentKind = instrument.kind;
    bank.sampleInstrument = instrument.sample;
    bank.midiInstrument = instrument.midi;
    const int instrumentTable = instrument.kind == InstrumentKind::Midi
        ? instrument.midi.table : instrument.sample.table;
    if (instrumentTable >= 0 && instrumentTable < static_cast<int>(kTableCount))
        appendUnique(tables, tableCount,
                     static_cast<std::size_t>(instrumentTable));
    for (std::size_t phrase = 0; phrase < phraseCount; ++phrase)
        for (piggy::host::PhraseRow& row : bank.program.phrases[phrase])
            for (piggy::host::CommandCell& command : row.commands)
                if (command.is("TABL")) {
                    const std::size_t sourceTable = command.parameter & 0x7f;
                    const std::size_t compactTable = appendUnique(
                        tables, tableCount, sourceTable);
                    command.parameter = compactTable < tables.size()
                        ? static_cast<std::uint16_t>(compactTable)
                        : 0;
                }
    if (tableCount == 0) {
        tables[0] = 0;
        tableCount = 1;
    }
    for (std::size_t compactTable = 0; compactTable < tableCount;
         ++compactTable)
        for (std::size_t row = 0; row < kTableRowCount; ++row)
            for (std::size_t lane = 0; lane < kTableLaneCount; ++lane)
                bank.program.tables[compactTable][row].lanes[lane] = convert(
                    snapshot.tables[tables[compactTable]][row].lanes[lane]);

    bank.importedChainCount = chainCount;
    bank.importedPhraseCount = phraseCount;
    bank.importedTableCount = tableCount;
    return bank;
}

} // namespace piggy::project
