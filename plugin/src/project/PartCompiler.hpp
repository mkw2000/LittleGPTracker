#pragma once

#include "core/CommandState.hpp"
#include "core/PartProgram.hpp"
#include "project/ProjectSnapshot.hpp"

#include <cstddef>

namespace piggy::project {

struct CompiledPart {
    piggy::host::Phrase phrase{};
    piggy::host::Table table{};
    SampleInstrumentSnapshot sampleInstrument{};
    MidiInstrumentSnapshot midiInstrument{};
    InstrumentKind instrumentKind = InstrumentKind::Sample;
    std::size_t songTrack = 0;
    std::size_t songRow = 0;
    std::size_t chain = 0;
    std::size_t chainRow = 0;
    std::size_t phraseIndex = 0;
    std::size_t tableIndex = 0;
    std::size_t instrumentIndex = 0;
};

struct CompiledPartBank {
    piggy::host::PartProgram program{};
    SampleInstrumentSnapshot sampleInstrument{};
    MidiInstrumentSnapshot midiInstrument{};
    InstrumentKind instrumentKind = InstrumentKind::Sample;
    std::size_t songTrack = 0;
    std::size_t instrumentIndex = 0;
    std::size_t importedChainCount = 0;
    std::size_t importedPhraseCount = 0;
    std::size_t importedTableCount = 0;
};

// Selects the first arranged, playable part in the custom project. This is the
// single-part VST import policy; the full-project engine consumes the complete
// snapshot without this projection.
CompiledPart compileFirstPart(const ProjectSnapshot& snapshot) noexcept;

// Projects a complete arranged song lane into the VST's 16-slot banks. Global
// Piggy indices are compacted and every chain/TABL reference is rewritten, so
// the imported material remains editable and MIDI-launchable inside one plugin
// instance instead of becoming a read-only full-project player.
CompiledPartBank compileFirstTrackBank(
    const ProjectSnapshot& snapshot) noexcept;

} // namespace piggy::project
