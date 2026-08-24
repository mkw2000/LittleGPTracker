#pragma once

#include "project/ProjectSnapshot.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace piggy::project {

enum class ProjectEventType : std::uint8_t {
    NoteOn,
    Command,
};

struct ProjectEvent {
    ProjectEventType type = ProjectEventType::Command;
    std::uint8_t track = 0;
    std::uint8_t note = 0;
    std::uint8_t instrument = 0;
    bool newInstrument = false;
    CommandCell command{};
};

constexpr std::size_t kMaximumProjectEventsPerSlice =
    kSongTrackCount * 3;

struct ProjectSlice {
    std::array<ProjectEvent, kMaximumProjectEventsPerSlice> events{};
    std::size_t eventCount = 0;
    bool songStopped = false;

    bool push(const ProjectEvent& event) noexcept;
};

struct ProjectTrackPosition {
    bool active = false;
    std::uint8_t songRow = 0;
    std::uint8_t chain = kEmptyReference;
    std::uint8_t chainRow = 0;
    std::uint8_t phrase = kEmptyReference;
    std::uint8_t phraseRow = 0;
    std::uint8_t groove = 0;
    std::uint8_t grooveRow = 0;
    std::uint8_t grooveTicks = 0;
    std::uint8_t lastInstrument = 0;
};

// Instance-owned extraction of the custom Player's song-mode cursor. One call
// represents one Piggy internal slice. The snapshot is immutable and owned by
// the caller; processing uses fixed storage and performs no allocation.
class ProjectSequencer {
public:
    void setProject(const ProjectSnapshot* project) noexcept;
    void reset(std::uint32_t probabilitySeed = 0x6D2B79F5U) noexcept;
    ProjectSlice processSlice(std::int64_t absoluteSlice) noexcept;

    const ProjectTrackPosition& position(std::size_t track) const noexcept;
    bool stopped() const noexcept { return stopped_; }

private:
    struct PendingNote {
        bool active = false;
        std::uint8_t remainingSlices = 0;
        ProjectEvent event{};
    };

    bool playableSongRow(std::size_t track, std::size_t songRow,
                         std::uint8_t chainRow = 0) const noexcept;
    void startTrack(std::size_t track) noexcept;
    void setSongRow(std::size_t track, std::uint8_t songRow,
                    std::uint8_t chainRow = 0,
                    std::uint8_t phraseRow = 0) noexcept;
    void advanceTrack(std::size_t track) noexcept;
    void advancePhrase(std::size_t track,
                       std::uint8_t phraseRow = 0) noexcept;
    void advanceSong(std::size_t track,
                     std::uint8_t phraseRow = 0) noexcept;
    void emitCurrentRow(std::size_t track, ProjectSlice& output) noexcept;
    void emitPendingNotes(ProjectSlice& output) noexcept;
    bool passesProbability(const PhraseRow& row) noexcept;
    static int hopDestination(const PhraseRow& row) noexcept;
    static int delaySlices(const PhraseRow& row) noexcept;
    void applySequencerCommand(std::size_t track,
                               const CommandCell& command,
                               ProjectSlice& output) noexcept;

    const ProjectSnapshot* project_ = nullptr;
    std::array<ProjectTrackPosition, kSongTrackCount> positions_{};
    std::array<PendingNote, kSongTrackCount> pendingNotes_{};
    std::int64_t lastSlice_ = 0;
    std::uint32_t probabilitySeed_ = 0x6D2B79F5U;
    std::uint32_t probabilityState_ = 0x6D2B79F5U;
    bool started_ = false;
    bool stopped_ = false;
};

} // namespace piggy::project
