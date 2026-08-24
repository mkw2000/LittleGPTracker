#pragma once

#include "core/CommandState.hpp"
#include "core/PhraseState.hpp"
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

// Selects the first arranged, playable part in the custom project. This is the
// single-part VST import policy; the full-project engine consumes the complete
// snapshot without this projection.
CompiledPart compileFirstPart(const ProjectSnapshot& snapshot) noexcept;

} // namespace piggy::project
