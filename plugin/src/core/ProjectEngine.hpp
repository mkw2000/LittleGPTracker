#pragma once

#include "core/InstrumentEffects.hpp"
#include "core/SampleVoice.hpp"
#include "core/TablePlayback.hpp"
#include "core/TrackEffects.hpp"
#include "project/ProjectRuntime.hpp"
#include "project/ProjectSequencer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace piggy::audio {

struct ProjectMidiMessage {
    std::uint8_t status = 0;
    std::uint8_t data1 = 0;
    std::uint8_t data2 = 0;
};

struct ProjectEngineTick {
    std::array<ProjectMidiMessage, 48> midi{};
    std::size_t midiCount = 0;
    bool songStopped = false;

    bool pushMidi(ProjectMidiMessage message) noexcept;
};

// Eight instance-owned Piggy lanes. File decoding and snapshot compilation live
// in ProjectRuntime; this class performs no allocation after prepare().
class ProjectEngine {
public:
    bool prepare(double sampleRate, std::uint32_t maximumBlockFrames);
    void setRuntime(const piggy::project::ProjectRuntime* runtime) noexcept;
    void reset() noexcept;

    ProjectEngineTick processSlice(std::int64_t absoluteSlice,
                                   std::uint32_t stepFrames = 0) noexcept;
    void render(float** outputs, std::uint32_t outputCount,
                std::uint32_t begin, std::uint32_t end,
                std::uint32_t stepFrames, float masterLevel) noexcept;

    const piggy::project::ProjectTrackPosition& position(
        std::size_t track) const noexcept;
    bool active() const noexcept { return runtime_ != nullptr; }

private:
    struct Lane {
        SampleVoice voice;
        InstrumentEffects instrumentEffects;
        TrackEffects trackEffects;
        piggy::host::TablePlayback tablePlayback;
        int instrument = -1;
        int note = -1;
        int previousNote = -1;
        int velocity = 100;
        std::uint8_t volume = 0x80;
        std::uint8_t pan = 0x7F;
        int table = -1;
        int midiNote = -1;
        int midiRemaining = -1;
        std::uint8_t midiVelocity = 127;
        bool midiNotePending = false;
        unsigned killTicks = 0;
        std::uint8_t retriggerInterval = 0;
        std::uint8_t retriggerCounter = 0;
        int retriggerOffset = 0;
        std::uint16_t arpeggio = 0;
        unsigned arpeggioPosition = 0;
        std::uint8_t highPassMode = 0;
        std::uint16_t lowPassFrequency = 0;
        float highPassAlpha = 0.0f;
        float lowPassAlpha = 0.0f;
        std::array<float, 2> highPassInput{};
        std::array<float, 2> highPassOutput{};
        std::array<float, 2> lowPassOutput{};
    };

    static piggy::host::CommandCell convert(
        const piggy::project::CommandCell& command) noexcept;
    void startNote(std::size_t track, const piggy::project::ProjectEvent& event,
                   ProjectEngineTick& output) noexcept;
    void startSample(std::size_t track, int note, bool cleanStart) noexcept;
    void processCommand(std::size_t track,
                        const piggy::host::CommandCell& command,
                        ProjectEngineTick& output) noexcept;
    void processTable(std::size_t track,
                      ProjectEngineTick& output) noexcept;
    void flushMidi(std::size_t track, ProjectEngineTick& output) noexcept;
    void advanceMidiLifetime(std::size_t track,
                             ProjectEngineTick& output) noexcept;
    void configureMixer(std::size_t track) noexcept;
    void processMixer(std::size_t track, std::uint32_t frames) noexcept;
    float processMaster(float sample) const noexcept;
    void stopMidi(std::size_t track, ProjectEngineTick& output) noexcept;
    static int signedByte(std::uint8_t value) noexcept;

    const piggy::project::ProjectRuntime* runtime_ = nullptr;
    piggy::project::ProjectSequencer sequencer_;
    std::array<Lane, piggy::project::kSongTrackCount> lanes_{};
    std::vector<float> scratchLeft_;
    std::vector<float> scratchRight_;
    double sampleRate_ = 44100.0;
    std::uint32_t stepFrames_ = 5513;
};

} // namespace piggy::audio
