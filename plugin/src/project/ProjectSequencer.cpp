#include "project/ProjectSequencer.hpp"

#include <algorithm>
#include <cstring>

namespace piggy::project {
namespace {

bool isCommand(const CommandCell& command, const char* name) noexcept
{
    return name != nullptr &&
        std::memcmp(command.command.characters.data(), name, 4) == 0;
}

std::uint8_t validGrooveTick(const ProjectSnapshot& project,
                             std::uint8_t groove,
                             std::uint8_t row) noexcept
{
    const std::uint8_t tick = project.grooves[groove].ticks[row];
    return tick == 0 || tick == kEmptyReference ? 6 : tick;
}

} // namespace

bool ProjectSlice::push(const ProjectEvent& event) noexcept
{
    if (eventCount >= events.size()) return false;
    events[eventCount++] = event;
    return true;
}

void ProjectSequencer::setProject(const ProjectSnapshot* project) noexcept
{
    project_ = project;
    reset();
}

void ProjectSequencer::reset(std::uint32_t probabilitySeed) noexcept
{
    positions_ = {};
    pendingNotes_ = {};
    lastSlice_ = 0;
    probabilitySeed_ = probabilitySeed == 0
        ? 0x6D2B79F5U : probabilitySeed;
    probabilityState_ = probabilitySeed_;
    started_ = false;
    stopped_ = false;
    if (project_ == nullptr) return;
    for (std::size_t track = 0; track < kSongTrackCount; ++track)
        startTrack(track);
}

const ProjectTrackPosition& ProjectSequencer::position(
    std::size_t track) const noexcept
{
    static const ProjectTrackPosition inactive{};
    return track < positions_.size() ? positions_[track] : inactive;
}

bool ProjectSequencer::playableSongRow(std::size_t track,
                                       std::size_t songRow,
                                       std::uint8_t chainRow) const noexcept
{
    if (project_ == nullptr || track >= kSongTrackCount ||
        songRow >= kSongRowCount || chainRow >= kChainRowCount) return false;
    const std::uint8_t chain = project_->song[songRow].chains[track];
    return chain != kEmptyReference && chain < kChainCount &&
        project_->chains[chain][chainRow].phrase != kEmptyReference;
}

void ProjectSequencer::startTrack(std::size_t track) noexcept
{
    for (std::size_t row = 0; row < kSongRowCount; ++row) {
        if (playableSongRow(track, row)) {
            setSongRow(track, static_cast<std::uint8_t>(row));
            return;
        }
    }
    positions_[track] = {};
}

void ProjectSequencer::setSongRow(std::size_t track,
                                  std::uint8_t songRow,
                                  std::uint8_t chainRow,
                                  std::uint8_t phraseRow) noexcept
{
    ProjectTrackPosition& position = positions_[track];
    if (!playableSongRow(track, songRow, chainRow)) {
        position.active = false;
        return;
    }
    position.active = true;
    position.songRow = songRow;
    position.chain = project_->song[songRow].chains[track];
    position.chainRow = chainRow;
    position.phrase = project_->chains[position.chain][chainRow].phrase;
    position.phraseRow = phraseRow & 0x0F;
    position.groove = std::min<std::uint8_t>(
        position.groove, static_cast<std::uint8_t>(kGrooveCount - 1));
    position.grooveRow = 0;
    position.grooveTicks = validGrooveTick(
        *project_, position.groove, position.grooveRow);
}

int ProjectSequencer::hopDestination(const PhraseRow& row) noexcept
{
    for (const CommandCell& command : row.commands)
        if (isCommand(command, "HOP ")) return command.parameter & 0x0F;
    return -1;
}

int ProjectSequencer::delaySlices(const PhraseRow& row) noexcept
{
    for (const CommandCell& command : row.commands)
        if (isCommand(command, "DLAY")) return command.parameter & 0x0F;
    return 0;
}

void ProjectSequencer::advanceTrack(std::size_t track) noexcept
{
    ProjectTrackPosition& position = positions_[track];
    if (!position.active) return;
    const std::uint8_t nextRow = position.phraseRow + 1;
    if (nextRow < kPhraseRowCount) {
        const PhraseRow& candidate = project_->phrases[position.phrase][nextRow];
        const int hop = hopDestination(candidate);
        if (hop >= 0) advancePhrase(track, static_cast<std::uint8_t>(hop));
        else position.phraseRow = nextRow;
        return;
    }
    advancePhrase(track);
}

void ProjectSequencer::advancePhrase(std::size_t track,
                                     std::uint8_t phraseRow) noexcept
{
    ProjectTrackPosition& position = positions_[track];
    const std::size_t nextChainRow = position.chainRow + 1;
    if (nextChainRow < kChainRowCount) {
        const std::uint8_t phrase =
            project_->chains[position.chain][nextChainRow].phrase;
        if (phrase != kEmptyReference) {
            position.chainRow = static_cast<std::uint8_t>(nextChainRow);
            position.phrase = phrase;
            position.phraseRow = phraseRow & 0x0F;
            return;
        }
    }
    advanceSong(track, phraseRow);
}

void ProjectSequencer::advanceSong(std::size_t track,
                                   std::uint8_t phraseRow) noexcept
{
    ProjectTrackPosition& position = positions_[track];
    const std::size_t next = static_cast<std::size_t>(position.songRow) + 1;
    if (next < kSongRowCount && playableSongRow(track, next)) {
        setSongRow(track, static_cast<std::uint8_t>(next), 0, phraseRow);
        return;
    }

    std::size_t loopStart = position.songRow;
    while (loopStart > 0 && playableSongRow(track, loopStart - 1))
        --loopStart;
    if (playableSongRow(track, loopStart))
        setSongRow(track, static_cast<std::uint8_t>(loopStart), 0, phraseRow);
    else
        position.active = false;
}

bool ProjectSequencer::passesProbability(const PhraseRow& row) noexcept
{
    int probability = -1;
    for (const CommandCell& command : row.commands) {
        if (isCommand(command, "PROB")) {
            probability = command.parameter & 0xFF;
            break;
        }
    }
    if (probability < 0 || probability >= 0xFF) return true;
    if (probability == 0) return false;
    std::uint32_t value = probabilityState_;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    probabilityState_ = value;
    return (value & 0xFF) < static_cast<std::uint32_t>(probability);
}

void ProjectSequencer::applySequencerCommand(
    std::size_t track, const CommandCell& command,
    ProjectSlice& output) noexcept
{
    ProjectTrackPosition& position = positions_[track];
    if (isCommand(command, "GROV")) {
        const std::uint8_t groove = command.parameter & 0xFF;
        if (groove < kGrooveCount) {
            const bool allTracks = (command.parameter & 0xFF00) != 0;
            const std::size_t first = allTracks ? 0 : track;
            const std::size_t last = allTracks ? kSongTrackCount : track + 1;
            for (std::size_t index = first; index < last; ++index) {
                positions_[index].groove = groove;
                positions_[index].grooveRow = 0;
                positions_[index].grooveTicks = validGrooveTick(
                    *project_, groove, 0);
            }
        }
    } else if (isCommand(command, "STOP")) {
        stopped_ = true;
        output.songStopped = true;
    }
    (void)position;
}

void ProjectSequencer::emitCurrentRow(std::size_t track,
                                      ProjectSlice& output) noexcept
{
    ProjectTrackPosition& position = positions_[track];
    if (!position.active || position.phrase == kEmptyReference) return;
    const PhraseRow& row =
        project_->phrases[position.phrase][position.phraseRow];

    const int delay = delaySlices(row);
    ProjectEvent note;
    bool emitNote = row.note != kEmptyReference && passesProbability(row);
    if (emitNote) {
        const bool newInstrument = row.instrument != kEmptyReference &&
            row.instrument < kInstrumentCount;
        if (newInstrument) position.lastInstrument = row.instrument;
        const int transposed = static_cast<std::uint8_t>(
            row.note +
            project_->chains[position.chain][position.chainRow].transpose +
            project_->settings.transpose);
        emitNote = transposed < 128;
        if (emitNote) {
            note.type = ProjectEventType::NoteOn;
            note.track = static_cast<std::uint8_t>(track);
            note.note = static_cast<std::uint8_t>(transposed);
            note.instrument = position.lastInstrument;
            note.newInstrument = newInstrument;
            // The legacy player starts an undelayed instrument before it
            // applies the row's commands. This matters for VOLM/MVEL and FX.
            if (delay == 0) output.push(note);
        }
    }

    for (const CommandCell& command : row.commands) {
        if (command.command == kNoCommand) continue;
        ProjectEvent event;
        event.type = ProjectEventType::Command;
        event.track = static_cast<std::uint8_t>(track);
        event.command = command;
        output.push(event);
        applySequencerCommand(track, command, output);
    }

    if (emitNote && delay != 0) {
        pendingNotes_[track].active = true;
        pendingNotes_[track].remainingSlices = static_cast<std::uint8_t>(delay);
        pendingNotes_[track].event = note;
    }
}

void ProjectSequencer::emitPendingNotes(ProjectSlice& output) noexcept
{
    for (PendingNote& pending : pendingNotes_) {
        if (!pending.active) continue;
        if (pending.remainingSlices > 0) --pending.remainingSlices;
        if (pending.remainingSlices == 0) {
            output.push(pending.event);
            pending.active = false;
        }
    }
}

ProjectSlice ProjectSequencer::processSlice(std::int64_t absoluteSlice) noexcept
{
    ProjectSlice output;
    if (project_ == nullptr || stopped_) {
        output.songStopped = stopped_;
        return output;
    }

    if (!started_ || absoluteSlice != lastSlice_ + 1) {
        reset(probabilitySeed_);
        started_ = true;
        lastSlice_ = absoluteSlice;
        for (std::size_t track = 0; track < kSongTrackCount; ++track)
            emitCurrentRow(track, output);
        return output;
    }

    lastSlice_ = absoluteSlice;
    emitPendingNotes(output);
    for (std::size_t track = 0; track < kSongTrackCount; ++track) {
        ProjectTrackPosition& position = positions_[track];
        if (!position.active) continue;
        if (position.grooveTicks == 0) {
            std::uint8_t next = (position.grooveRow + 1) & 0x0F;
            if (project_->grooves[position.groove].ticks[next] ==
                kEmptyReference) next = 0;
            position.grooveRow = next;
            position.grooveTicks = validGrooveTick(
                *project_, position.groove, next);
        }
        if (position.grooveTicks > 0) --position.grooveTicks;
        if (position.grooveTicks == 0) {
            advanceTrack(track);
            emitCurrentRow(track, output);
        }
    }
    if (stopped_)
        for (ProjectTrackPosition& position : positions_)
            position.active = false;
    return output;
}

} // namespace piggy::project
