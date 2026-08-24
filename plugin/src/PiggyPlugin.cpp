#include "DistrhoPlugin.hpp"
#include "DistrhoPluginInfo.h"

#include "core/HostTransport.hpp"
#include "core/InstrumentEffects.hpp"
#include "core/PartLauncher.hpp"
#include "core/PartProgram.hpp"
#include "core/PhraseState.hpp"
#include "core/ProjectEngine.hpp"
#include "core/SampleEditorState.hpp"
#include "core/SampleVoice.hpp"
#include "core/TablePlayback.hpp"
#include "core/TrackEffects.hpp"
#include "core/WavSample.hpp"
#include "project/PartCompiler.hpp"
#include "project/ProjectCodec.hpp"
#include "project/ProjectRuntime.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

START_NAMESPACE_DISTRHO

class PiggyPlugin final : public Plugin {
public:
    PiggyPlugin()
        : Plugin(kPiggyParameterCount, 0, kPiggyStateCount)
    {
        parameters_[kPiggyParameterOutputMode].store(kPiggyOutputHybrid);
        parameters_[kPiggyParameterTranspose].store(0.0f);
        parameters_[kPiggyParameterLevel].store(0.8f);
        parameters_[kPiggyParameterPlayhead].store(0.0f);
        parameters_[kPiggyParameterTableLane1].store(0.0f);
        parameters_[kPiggyParameterTableLane2].store(0.0f);
        parameters_[kPiggyParameterTableLane3].store(0.0f);
        parameters_[kPiggyParameterSelectedPhrase].store(0.0f);
        parameters_[kPiggyParameterSelectedChain].store(0.0f);
        parameters_[kPiggyParameterSelectedTable].store(0.0f);
        parameters_[kPiggyParameterLauncherMode].store(0.0f);
        parameters_[kPiggyParameterGateMode].store(1.0f);
        parameters_[kPiggyParameterLaunchQuantize].store(1.0f);
        parameters_[kPiggyParameterTriggerBaseNote].store(36.0f);
        for (uint32_t index = kPiggyParameterMacro1;
             index <= kPiggyParameterMacro8; ++index)
            parameters_[index].store(index == kPiggyParameterMacro1
                ? 1.0f : 0.5f);
        parameters_[kPiggyParameterActivePhrase].store(0.0f);
        parameters_[kPiggyParameterActiveChainRow].store(0.0f);
        parameters_[kPiggyParameterMidiChannel].store(1.0f);
        parameters_[kPiggyParameterMidiVelocity].store(1.0f);
        parameters_[kPiggyParameterMidiLength].store(0.0f);
        sampleRateChanged(getSampleRate());
        resetSampleSettings();
    }

protected:
    const char* getLabel() const override { return "Piggy"; }

    const char* getDescription() const override
    {
        return "The custom LittleGPTracker phrase, table, sampler, and MIDI "
               "workflow as a host-synchronized instrument.";
    }

    const char* getMaker() const override
    {
        return "mkw2000 and LittleGPTracker contributors";
    }

    const char* getHomePage() const override
    {
        return "https://github.com/mkw2000/LittleGPTracker";
    }

    const char* getLicense() const override { return "GPL-3.0"; }

    uint32_t getVersion() const override { return d_version(0, 2, 0); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        Plugin::initAudioPort(input, index, port);
        if (input) return;
        const uint32_t group = index / 2;
        port.groupId = group;
        if (group == 0) {
            port.name = index == 0 ? "Master Left" : "Master Right";
            port.symbol = index == 0 ? "master_l" : "master_r";
        } else {
            const String number(group);
            port.name = String("Track ") + number +
                (index % 2 == 0 ? " Left" : " Right");
            port.symbol = String("track_") + number +
                (index % 2 == 0 ? "_l" : "_r");
        }
    }

    void initPortGroup(uint32_t groupId, PortGroup& group) override
    {
        if (groupId == 0) {
            group.name = "Master";
            group.symbol = "master";
        } else if (groupId <= piggy::project::kSongTrackCount) {
            const String number(groupId);
            group.name = String("Track ") + number;
            group.symbol = String("track_") + number;
        }
    }

    void initParameter(uint32_t index, Parameter& parameter) override
    {
        switch (index) {
        case kPiggyParameterOutputMode: {
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = "Output";
            parameter.symbol = "output";
            parameter.ranges.min = kPiggyOutputAudio;
            parameter.ranges.max = kPiggyOutputHybrid;
            parameter.ranges.def = kPiggyOutputHybrid;
            parameter.enumValues.count = 3;
            parameter.enumValues.restrictedMode = true;
            ParameterEnumerationValue* values =
                new ParameterEnumerationValue[3];
            parameter.enumValues.values = values;
            values[0].label = "Audio";
            values[0].value = kPiggyOutputAudio;
            values[1].label = "MIDI";
            values[1].value = kPiggyOutputMidi;
            values[2].label = "Hybrid";
            values[2].value = kPiggyOutputHybrid;
            break;
        }
        case kPiggyParameterTranspose:
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = "Transpose";
            parameter.symbol = "transpose";
            parameter.unit = "st";
            parameter.ranges.min = -48.0f;
            parameter.ranges.max = 48.0f;
            parameter.ranges.def = 0.0f;
            break;
        case kPiggyParameterLevel:
            parameter.hints = kParameterIsAutomatable;
            parameter.name = "Level";
            parameter.symbol = "level";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 1.0f;
            parameter.ranges.def = 0.8f;
            break;
        case kPiggyParameterPlayhead:
            parameter.hints = kParameterIsOutput | kParameterIsInteger;
            parameter.name = "Phrase row";
            parameter.symbol = "phrase_row";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 15.0f;
            parameter.ranges.def = 0.0f;
            break;
        case kPiggyParameterTableLane1:
        case kPiggyParameterTableLane2:
        case kPiggyParameterTableLane3:
            parameter.hints = kParameterIsOutput | kParameterIsInteger;
            parameter.name = index == kPiggyParameterTableLane1
                ? "Table lane 1" : index == kPiggyParameterTableLane2
                ? "Table lane 2" : "Table lane 3";
            parameter.symbol = index == kPiggyParameterTableLane1
                ? "table_lane_1" : index == kPiggyParameterTableLane2
                ? "table_lane_2" : "table_lane_3";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 15.0f;
            parameter.ranges.def = 0.0f;
            break;
        case kPiggyParameterSelectedPhrase:
        case kPiggyParameterSelectedChain:
        case kPiggyParameterSelectedTable:
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = index == kPiggyParameterSelectedPhrase
                ? "Phrase" : index == kPiggyParameterSelectedChain
                ? "Chain" : "Table";
            parameter.symbol = index == kPiggyParameterSelectedPhrase
                ? "phrase" : index == kPiggyParameterSelectedChain
                ? "chain" : "table";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 15.0f;
            parameter.ranges.def = 0.0f;
            break;
        case kPiggyParameterLauncherMode: {
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = "Launcher";
            parameter.symbol = "launcher";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 2.0f;
            parameter.ranges.def = 0.0f;
            parameter.enumValues.count = 3;
            parameter.enumValues.restrictedMode = true;
            auto* values = new ParameterEnumerationValue[3];
            parameter.enumValues.values = values;
            values[0] = {0.0f, "Follow"};
            values[1] = {1.0f, "Phrase"};
            values[2] = {2.0f, "Chain"};
            break;
        }
        case kPiggyParameterGateMode: {
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = "Note-off";
            parameter.symbol = "note_off";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 2.0f;
            parameter.ranges.def = 1.0f;
            parameter.enumValues.count = 3;
            parameter.enumValues.restrictedMode = true;
            auto* values = new ParameterEnumerationValue[3];
            parameter.enumValues.values = values;
            values[0] = {0.0f, "Gate"};
            values[1] = {1.0f, "Latch"};
            values[2] = {2.0f, "One shot"};
            break;
        }
        case kPiggyParameterLaunchQuantize: {
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = "Launch quantize";
            parameter.symbol = "launch_quantize";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 3.0f;
            parameter.ranges.def = 1.0f;
            parameter.enumValues.count = 4;
            parameter.enumValues.restrictedMode = true;
            auto* values = new ParameterEnumerationValue[4];
            parameter.enumValues.values = values;
            values[0] = {0.0f, "Slice"};
            values[1] = {1.0f, "Step"};
            values[2] = {2.0f, "Beat"};
            values[3] = {3.0f, "Bar"};
            break;
        }
        case kPiggyParameterTriggerBaseNote:
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = "Trigger base";
            parameter.symbol = "trigger_base";
            parameter.unit = "note";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 112.0f;
            parameter.ranges.def = 36.0f;
            break;
        case kPiggyParameterMacro1:
        case kPiggyParameterMacro2:
        case kPiggyParameterMacro3:
        case kPiggyParameterMacro4:
        case kPiggyParameterMacro5:
        case kPiggyParameterMacro6:
        case kPiggyParameterMacro7:
        case kPiggyParameterMacro8: {
            static constexpr const char* names[8] = {
                "Level", "Pan", "Pitch", "Cutoff", "Resonance",
                "Crusher", "Echo", "Reverb"
            };
            static constexpr const char* symbols[8] = {
                "macro_level", "macro_pan", "macro_pitch", "macro_cutoff",
                "macro_resonance", "macro_crusher", "macro_echo",
                "macro_reverb"
            };
            const uint32_t macro = index - kPiggyParameterMacro1;
            parameter.hints = kParameterIsAutomatable;
            parameter.name = String("Macro ") + String(macro + 1) +
                String(" ") + String(names[macro]);
            parameter.symbol = symbols[macro];
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 1.0f;
            parameter.ranges.def = macro == 0 ? 1.0f : 0.5f;
            break;
        }
        case kPiggyParameterActivePhrase:
        case kPiggyParameterActiveChainRow:
            parameter.hints = kParameterIsOutput | kParameterIsInteger;
            parameter.name = index == kPiggyParameterActivePhrase
                ? "Active phrase" : "Active chain row";
            parameter.symbol = index == kPiggyParameterActivePhrase
                ? "active_phrase" : "active_chain_row";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 15.0f;
            parameter.ranges.def = 0.0f;
            break;
        case kPiggyParameterMidiChannel:
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = "MIDI channel";
            parameter.symbol = "midi_channel";
            parameter.ranges.min = 1.0f;
            parameter.ranges.max = 16.0f;
            parameter.ranges.def = 1.0f;
            break;
        case kPiggyParameterMidiVelocity:
            parameter.hints = kParameterIsAutomatable;
            parameter.name = "MIDI velocity scale";
            parameter.symbol = "midi_velocity_scale";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 1.0f;
            parameter.ranges.def = 1.0f;
            break;
        case kPiggyParameterMidiLength:
            parameter.hints = kParameterIsAutomatable | kParameterIsInteger;
            parameter.name = "MIDI note length";
            parameter.symbol = "midi_note_length";
            parameter.unit = "slices";
            parameter.ranges.min = 0.0f;
            parameter.ranges.max = 255.0f;
            parameter.ranges.def = 0.0f;
            break;
        }
    }

    float getParameterValue(uint32_t index) const override
    {
        if (index >= kPiggyParameterCount) return 0.0f;
        return parameters_[index].load(std::memory_order_relaxed);
    }

    void setParameterValue(uint32_t index, float value) override
    {
        if (index >= kPiggyParameterCount ||
            index == kPiggyParameterPlayhead ||
            (index >= kPiggyParameterTableLane1 &&
             index <= kPiggyParameterTableLane3) ||
            index == kPiggyParameterActivePhrase ||
            index == kPiggyParameterActiveChainRow) {
            return;
        }
        parameters_[index].store(value, std::memory_order_relaxed);
    }

    void initState(uint32_t index, State& state) override
    {
        switch (index) {
        case kPiggyStatePhrase:
            state.key = PIGGY_STATE_PHRASE;
            state.label = "Piggy phrase";
            state.hints = kStateIsHostWritable;
            state.defaultValue = piggy::host::encodePhrase(
                piggy::host::makeDefaultPhrase()).c_str();
            break;
        case kPiggyStateSamplePath:
            state.key = PIGGY_STATE_SAMPLE_PATH;
            state.label = "Sample WAV";
            state.hints = kStateIsFilenamePath;
            break;
        case kPiggyStateSampleBlob:
            state.key = PIGGY_STATE_SAMPLE_BLOB;
            state.label = "Embedded sample";
            state.hints = kStateIsBase64Blob | kStateIsOnlyForDSP;
            break;
        case kPiggyStateTable:
            state.key = PIGGY_STATE_TABLE;
            state.label = "Piggy table";
            state.hints = kStateIsHostWritable;
            state.defaultValue = piggy::host::encodeTable(
                piggy::host::makeDefaultTable()).c_str();
            break;
        case kPiggyStateProjectPath:
            state.key = PIGGY_STATE_PROJECT_PATH;
            state.label = "Piggy project";
            state.hints = kStateIsFilenamePath;
            break;
        case kPiggyStateProjectBlob:
            state.key = PIGGY_STATE_PROJECT_BLOB;
            state.label = "Embedded Piggy project";
            state.hints = kStateIsBase64Blob | kStateIsOnlyForDSP;
            break;
        case kPiggyStateProjectAssets:
            state.key = PIGGY_STATE_PROJECT_ASSETS;
            state.label = "Embedded Piggy project samples";
            state.hints = kStateIsBase64Blob | kStateIsOnlyForDSP;
            break;
        case kPiggyStateMode:
            state.key = PIGGY_STATE_MODE;
            state.label = "Piggy playback mode";
            state.hints = kStateIsHostWritable;
            state.defaultValue = "part";
            break;
        case kPiggyStateProgram:
            state.key = PIGGY_STATE_PROGRAM;
            state.label = "Piggy phrase chain and table bank";
            state.hints = kStateIsHostWritable;
            state.defaultValue = piggy::host::encodePartProgram(
                piggy::host::makeDefaultPartProgram()).c_str();
            break;
        case kPiggyStateSampleEditor:
            state.key = PIGGY_STATE_SAMPLE_EDITOR;
            state.label = "Piggy sample editor";
            state.hints = kStateIsHostWritable;
            state.defaultValue = piggy::host::encodeSampleEditorState(
                piggy::host::makeDefaultSampleEditorState()).c_str();
            break;
        case kPiggyStatePartProjectPath:
            state.key = PIGGY_STATE_PART_PROJECT_PATH;
            state.label = "Import first arranged Piggy track as editable part";
            state.hints = kStateIsFilenamePath;
            break;
        }
    }

    String getState(const char* key) const override
    {
        if (std::strcmp(key, PIGGY_STATE_PROGRAM) == 0)
            return String(program_.encode().c_str());
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_EDITOR) == 0)
            return String(piggy::host::encodeSampleEditorState(
                currentSampleEditorState()).c_str());
        if (std::strcmp(key, PIGGY_STATE_PHRASE) == 0) {
            const std::size_t index = selectedIndex(
                kPiggyParameterSelectedPhrase);
            return String(piggy::host::encodePhrase(
                program_.snapshot().phrases[index]).c_str());
        }
        const std::lock_guard<std::mutex> lock(sampleStateMutex_);
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_PATH) == 0)
            return String(samplePath_.c_str());
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_BLOB) == 0)
            return String(sampleBlob_.c_str());
        if (std::strcmp(key, PIGGY_STATE_TABLE) == 0) {
            const std::size_t index = selectedIndex(
                kPiggyParameterSelectedTable);
            return String(piggy::host::encodeTable(
                program_.snapshot().tables[index]).c_str());
        }
        if (std::strcmp(key, PIGGY_STATE_PROJECT_PATH) == 0)
            return String(projectPath_.c_str());
        if (std::strcmp(key, PIGGY_STATE_PROJECT_BLOB) == 0)
            return String(projectBlob_.c_str());
        if (std::strcmp(key, PIGGY_STATE_PROJECT_ASSETS) == 0)
            return String(projectAssetsBlob_.c_str());
        if (std::strcmp(key, PIGGY_STATE_PART_PROJECT_PATH) == 0)
            return String(partProjectPath_.c_str());
        if (std::strcmp(key, PIGGY_STATE_MODE) == 0)
            return publishedProject_.load(std::memory_order_acquire) == nullptr
                ? String("part") : String("project");
        return String();
    }

    void setState(const char* key, const char* value) override
    {
        if (value == nullptr) return;
        if (std::strcmp(key, PIGGY_STATE_PROGRAM) == 0) {
            program_.storeEncoded(value);
            return;
        }
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_EDITOR) == 0) {
            piggy::host::SampleEditorState decoded;
            if (piggy::host::decodeSampleEditorState(value, decoded))
                applySampleEditorState(decoded);
            return;
        }
        if (std::strcmp(key, PIGGY_STATE_PHRASE) == 0) {
            piggy::host::Phrase decoded;
            if (piggy::host::decodePhrase(value, decoded)) {
                piggy::host::PartProgram edited = program_.snapshot();
                edited.phrases[selectedIndex(
                    kPiggyParameterSelectedPhrase)] = decoded;
                program_.store(edited);
            }
            return;
        }
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_PATH) == 0) {
            loadSamplePath(value);
            return;
        }
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_BLOB) == 0)
            loadSampleBlob(value);
        else if (std::strcmp(key, PIGGY_STATE_TABLE) == 0) {
            piggy::host::Table decoded;
            if (piggy::host::decodeTable(value, decoded)) {
                piggy::host::PartProgram edited = program_.snapshot();
                edited.tables[selectedIndex(kPiggyParameterSelectedTable)] =
                    decoded;
                program_.store(edited);
            }
        }
        else if (std::strcmp(key, PIGGY_STATE_PROJECT_PATH) == 0)
            loadProjectPath(value);
        else if (std::strcmp(key, PIGGY_STATE_PROJECT_BLOB) == 0)
            loadProjectBlob(value);
        else if (std::strcmp(key, PIGGY_STATE_PROJECT_ASSETS) == 0)
            loadProjectAssets(value);
        else if (std::strcmp(key, PIGGY_STATE_PART_PROJECT_PATH) == 0)
            loadPartProjectPath(value);
        else if (std::strcmp(key, PIGGY_STATE_MODE) == 0) {
            // Informational state for UI/host recall. The embedded project
            // blob remains the authority that activates project playback.
        }
    }

    void sampleRateChanged(double newSampleRate) override
    {
        transport_.setSampleRate(newSampleRate);
        sampleRate_ = newSampleRate > 1000.0 ? newSampleRate : 44100.0;
        sampleVoice_.prepare(sampleRate_);
        trackEffects_.prepare(sampleRate_);
        projectEngine_.prepare(sampleRate_, std::max<uint32_t>(
            getBufferSize(), 64));
    }

    void bufferSizeChanged(uint32_t newBufferSize) override
    {
        projectEngine_.prepare(sampleRate_, std::max<uint32_t>(
            newBufferSize, 64));
    }

    void activate() override
    {
        transport_.reset();
        sampleVoice_.reset();
        sampleVoice_.prepare(sampleRate_);
        trackEffects_.reset();
        instrumentEffects_.reset();
        activeMidiNote_ = -1;
        activeMidiRemaining_ = 0;
        triggerTranspose_ = 0;
        launcher_.reset();
        pendingPartStep_ = {};
        lastMacroLevel_ = 1.0f;
        randomState_ = 0x6D2B79F5U;
        tablePlayback_.reset();
        resetCommandState();
        projectEngine_.reset();
    }

    void deactivate() override
    {
        sampleVoice_.stop();
        activeMidiNote_ = -1;
        activeMidiRemaining_ = 0;
        launcher_.stop();
        pendingPartStep_ = {};
        transport_.reset();
    }

    void run(const float**, float** outputs, uint32_t frames,
             const MidiEvent* midiEvents, uint32_t midiEventCount) override
    {
        if (outputs == nullptr || outputs[0] == nullptr || outputs[1] == nullptr)
            return;

        for (uint32_t channel = 0; channel < DISTRHO_PLUGIN_NUM_OUTPUTS;
             ++channel)
            if (outputs[channel] != nullptr)
                std::fill_n(outputs[channel], frames, 0.0f);
        bindPublishedSample();
        bindPublishedProject();
        const bool fullProject = projectEngine_.active();

        piggy::host::Position position;
        const TimePosition& hostPosition = getTimePosition();
        position.playing = hostPosition.playing;
        position.frame = hostPosition.frame;
        position.beatsPerMinute = hostPosition.bbt.valid
            ? hostPosition.bbt.beatsPerMinute
            : 120.0;
        transportPlaying_ = position.playing;

        if (hostPosition.bbt.valid && hostPosition.bbt.ticksPerBeat > 0.0 &&
            hostPosition.bbt.beatType > 0.0f) {
            const double beatUnitPosition =
                hostPosition.bbt.barStartTick /
                    hostPosition.bbt.ticksPerBeat +
                static_cast<double>(hostPosition.bbt.beat - 1) +
                hostPosition.bbt.tick / hostPosition.bbt.ticksPerBeat;
            position.quarterPosition = beatUnitPosition *
                (4.0 / static_cast<double>(hostPosition.bbt.beatType));
            position.quarterPositionValid = true;
        }

        transport_.beginBlock(position, frames);
        stepFrames_ = static_cast<std::uint32_t>(std::max(
            1.0, std::round(sampleRate_ * 60.0 /
                            std::max(1.0, position.beatsPerMinute) / 4.0)));

        const int outputMode = static_cast<int>(std::lround(
            parameters_[kPiggyParameterOutputMode].load(
                std::memory_order_relaxed)));
        const bool audioEnabled = outputMode != kPiggyOutputMidi;
        const bool midiEnabled = outputMode != kPiggyOutputAudio;
        if (!fullProject) applyHostMacros();

        if ((!position.playing || !midiEnabled) && activeMidiNote_ >= 0) {
            sendNote(false, activeMidiNote_, 0, 0);
            activeMidiNote_ = -1;
            activeMidiRemaining_ = 0;
        }
        if (!position.playing && auditionMidiNote_ < 0)
            sampleVoice_.stop();

        std::uint32_t renderedUntil = 0;
        std::uint32_t midiIndex = 0;
        piggy::host::SliceBoundary boundary;
        bool hasBoundary = transport_.nextBoundary(boundary);

        while (hasBoundary || midiIndex < midiEventCount) {
            const std::uint32_t boundaryFrame = hasBoundary
                ? std::min(boundary.frameOffset, frames) : frames;
            const std::uint32_t midiFrame = midiIndex < midiEventCount
                ? std::min(midiEvents[midiIndex].frame, frames) : frames;
            const std::uint32_t nextFrame = std::min(boundaryFrame, midiFrame);
            renderAudio(outputs, renderedUntil, nextFrame, audioEnabled,
                        fullProject);
            renderedUntil = nextFrame;

            while (midiIndex < midiEventCount && midiFrame == nextFrame) {
                if (!fullProject)
                    handleMidiInput(midiEvents[midiIndex], audioEnabled,
                                    midiEnabled);
                ++midiIndex;
                if (midiIndex >= midiEventCount ||
                    std::min(midiEvents[midiIndex].frame, frames) != nextFrame)
                    break;
            }

            if (hasBoundary && boundaryFrame == nextFrame) {
                if (fullProject) {
                    const piggy::audio::ProjectEngineTick tick =
                        projectEngine_.processSlice(boundary.absoluteSlice,
                                                    stepFrames_);
                    if (midiEnabled)
                        for (std::size_t index = 0;
                             index < tick.midiCount; ++index)
                            sendProjectMidi(tick.midi[index],
                                            boundary.frameOffset);
                    parameters_[kPiggyParameterPlayhead].store(
                        projectEngine_.position(0).phraseRow,
                        std::memory_order_relaxed);
                } else {
                    processPartSlice(boundary, midiEnabled, audioEnabled);
                }
                hasBoundary = transport_.nextBoundary(boundary);
            }
        }

        renderAudio(outputs, renderedUntil, frames, audioEnabled, fullProject);
    }

private:
    float macroValue(uint32_t index) const noexcept
    {
        return std::clamp(parameters_[index].load(
            std::memory_order_relaxed), 0.0f, 1.0f);
    }

    static bool macroMoved(float value) noexcept
    {
        return std::abs(value - 0.5f) > 0.0001f;
    }

    void applyHostMacros() noexcept
    {
        const float level = macroValue(kPiggyParameterMacro1);
        if (std::abs(level - 1.0f) > 0.0001f ||
            std::abs(lastMacroLevel_ - 1.0f) > 0.0001f)
            sampleVoice_.setVolume(static_cast<std::uint8_t>(std::lround(
                commandVolume_ * level)));
        lastMacroLevel_ = level;

        const float pan = macroValue(kPiggyParameterMacro2);
        if (macroMoved(pan))
            sampleVoice_.setPan(static_cast<std::uint8_t>(std::lround(
                pan * 255.0f)));

        const float pitch = macroValue(kPiggyParameterMacro3);
        if (macroMoved(pitch) && currentPitchBase_ >= 0)
            sampleVoice_.setPitch(static_cast<std::uint8_t>(std::clamp(
                currentPitchBase_ + static_cast<int>(std::lround(
                    (pitch - 0.5f) * 48.0f)), 0, 127)));

        piggy::host::CommandCell command;
        const float cutoff = macroValue(kPiggyParameterMacro4);
        if (macroMoved(cutoff)) {
            command = {'F', 'C', 'U', 'T', static_cast<std::uint16_t>(
                std::lround(cutoff * 255.0f))};
            instrumentEffects_.processCommand(command);
        }
        const float resonance = macroValue(kPiggyParameterMacro5);
        if (macroMoved(resonance)) {
            command = {'F', 'R', 'E', 'S', static_cast<std::uint16_t>(
                std::lround(resonance * 255.0f))};
            instrumentEffects_.processCommand(command);
        }
        const float crusher = macroValue(kPiggyParameterMacro6);
        if (macroMoved(crusher)) {
            const int bits = std::clamp<int>(
                1 + static_cast<int>(std::lround(crusher * 15.0f)), 1, 16);
            command = {'C', 'R', 'S', 'H', static_cast<std::uint16_t>(bits)};
            instrumentEffects_.processCommand(command);
        }
        const float echo = macroValue(kPiggyParameterMacro7);
        if (macroMoved(echo)) {
            command = {'E', 'C', 'H', 'O', static_cast<std::uint16_t>(
                std::lround(echo * 255.0f))};
            trackEffects_.processCommand(command);
        }
        const float reverb = macroValue(kPiggyParameterMacro8);
        if (macroMoved(reverb)) {
            command = {'R', 'V', 'R', 'B', static_cast<std::uint16_t>(
                std::lround(reverb * 255.0f))};
            trackEffects_.processCommand(command);
        }
    }

    std::size_t selectedIndex(uint32_t parameter) const noexcept
    {
        return static_cast<std::size_t>(std::clamp<int>(
            static_cast<int>(std::lround(parameters_[parameter].load(
                std::memory_order_relaxed))), 0, 15));
    }

    piggy::host::PartLaunchConfig launchConfig() const noexcept
    {
        piggy::host::PartLaunchConfig config;
        config.mode = static_cast<piggy::host::PartLaunchMode>(
            std::clamp<int>(static_cast<int>(std::lround(
                parameters_[kPiggyParameterLauncherMode].load(
                    std::memory_order_relaxed))), 0, 2));
        config.gate = static_cast<piggy::host::PartGateMode>(
            std::clamp<int>(static_cast<int>(std::lround(
                parameters_[kPiggyParameterGateMode].load(
                    std::memory_order_relaxed))), 0, 2));
        config.quantize = static_cast<piggy::host::PartLaunchQuantize>(
            std::clamp<int>(static_cast<int>(std::lround(
                parameters_[kPiggyParameterLaunchQuantize].load(
                    std::memory_order_relaxed))), 0, 3));
        config.selectedPhrase = static_cast<std::uint8_t>(selectedIndex(
            kPiggyParameterSelectedPhrase));
        config.selectedChain = static_cast<std::uint8_t>(selectedIndex(
            kPiggyParameterSelectedChain));
        return config;
    }

    bool passesProbability(std::uint8_t probability) noexcept
    {
        if (probability >= 0xFF) return true;
        if (probability == 0) return false;
        std::uint32_t value = randomState_;
        value ^= value << 13;
        value ^= value >> 17;
        value ^= value << 5;
        randomState_ = value;
        return (value & 0xFFU) < probability;
    }

    void handleMidiInput(const MidiEvent& event, bool audioEnabled,
                         bool midiEnabled) noexcept
    {
        if (event.size < 3 || event.size > 3) return;
        const std::uint8_t status = event.data[0] & 0xF0;
        const int note = event.data[1] & 0x7F;
        const int velocity = event.data[2] & 0x7F;
        const piggy::host::PartLaunchConfig config = launchConfig();
        const int baseNote = std::clamp<int>(static_cast<int>(std::lround(
            parameters_[kPiggyParameterTriggerBaseNote].load(
                std::memory_order_relaxed))), 0, 112);
        const bool launchNote = config.mode != piggy::host::PartLaunchMode::Follow &&
            note >= baseNote && note < baseNote + 16;
        if (status == 0x90 && velocity > 0) {
            if (launchNote) {
                launcher_.requestLaunch(static_cast<std::uint8_t>(
                    note - baseNote), static_cast<std::uint8_t>(velocity),
                    config.gate);
            } else {
                triggerTranspose_ = note - 60;
                auditionMidiNote_ = note;
                if (audioEnabled) startSample(note, velocity);
            }
        } else if ((status == 0x80 ||
                    (status == 0x90 && velocity == 0))) {
            if (launchNote) {
                launcher_.release(static_cast<std::uint8_t>(note - baseNote),
                                  config.gate);
                if (!launcher_.running()) {
                    sampleVoice_.stop();
                    if (midiEnabled && activeMidiNote_ >= 0)
                        sendNote(false, activeMidiNote_, 0, event.frame);
                    activeMidiNote_ = -1;
                }
            } else if (note == auditionMidiNote_) {
                auditionMidiNote_ = -1;
                if (!transportPlaying_) sampleVoice_.stop();
            }
        }
    }

    void processPartSlice(const piggy::host::SliceBoundary& boundary,
                          bool midiEnabled, bool audioEnabled) noexcept
    {
        if (activeMidiRemaining_ > 0 && --activeMidiRemaining_ == 0 &&
            activeMidiNote_ >= 0) {
            sendNote(false, activeMidiNote_, 0, boundary.frameOffset);
            activeMidiNote_ = -1;
        }
        if (pendingPartStep_.active &&
            boundary.absoluteSlice >= pendingPartStep_.targetSlice) {
            const piggy::host::PartStep delayed = pendingPartStep_.step;
            pendingPartStep_ = {};
            startPhraseStep(delayed, boundary.absoluteSlice,
                            boundary.frameOffset, midiEnabled, audioEnabled,
                            false);
        }
        const piggy::host::PartLaunchConfig config = launchConfig();
        const piggy::host::PartStep step = launcher_.processSlice(
            boundary.absoluteSlice, config, program_);
        if (step.valid) {
            if (step.launched) {
                tablePlayback_.reset();
                activeTableIndex_ = static_cast<std::uint8_t>(selectedIndex(
                    kPiggyParameterSelectedTable));
            }
            parameters_[kPiggyParameterActivePhrase].store(step.phrase,
                std::memory_order_relaxed);
            parameters_[kPiggyParameterActiveChainRow].store(step.chainRow,
                std::memory_order_relaxed);
            startPhraseStep(step, boundary.absoluteSlice,
                            boundary.frameOffset, midiEnabled, audioEnabled,
                            true);
        }

        if (config.mode == piggy::host::PartLaunchMode::Follow) {
            const std::uint8_t selected = static_cast<std::uint8_t>(
                selectedIndex(kPiggyParameterSelectedTable));
            if (selected != activeTableIndex_) {
                activeTableIndex_ = selected;
                tablePlayback_.reset();
            }
        }
        if (config.mode == piggy::host::PartLaunchMode::Follow ||
            launcher_.running()) {
            processTableTick(audioEnabled, midiEnabled, boundary.frameOffset);
        }
    }

    void startPhraseStep(const piggy::host::PartStep& step,
                         std::int64_t absoluteSlice,
                         std::uint32_t frameOffset,
                         bool midiEnabled, bool audioEnabled,
                         bool honorDelay) noexcept
    {
        parameters_[kPiggyParameterPlayhead].store(
            static_cast<float>(step.row),
            std::memory_order_relaxed);

        const piggy::host::PhraseRow row = program_.phraseRow(
            step.phrase, step.row);
        if (honorDelay) {
            for (const piggy::host::CommandCell& command : row.commands)
                if (command.is("DLAY")) {
                    const std::uint8_t delay = static_cast<std::uint8_t>(
                        command.parameter);
                    if (delay != 0) {
                        pendingPartStep_.active = true;
                        pendingPartStep_.targetSlice = absoluteSlice +
                            std::min<std::uint8_t>(delay,
                                piggy::host::kSlicesPerStep - 1);
                        pendingPartStep_.step = step;
                        return;
                    }
                }
        }

        std::uint8_t probability = row.probability;
        for (const piggy::host::CommandCell& command : row.commands)
            if (command.is("PROB"))
                probability = static_cast<std::uint8_t>(command.parameter);

        commandMidiVelocity_ = static_cast<std::uint8_t>(std::clamp<int>(
            static_cast<int>(std::lround(
                static_cast<int>(row.velocity) * step.velocity / 127.0f *
                std::clamp(parameters_[kPiggyParameterMidiVelocity].load(
                    std::memory_order_relaxed), 0.0f, 1.0f))), 1, 127));
        const int previousPitchBase = currentPitchBase_;
        const piggy::host::CommandCell* legato = nullptr;
        for (const piggy::host::CommandCell& command : row.commands)
            if (command.is("LEGA"))
                legato = &command;
            else if (command.is("MVEL") || command.is("MDCC") ||
                command.is("MDPG"))
                processTrackerCommand(command, audioEnabled, midiEnabled,
                                      frameOffset);

        if (row.note != piggy::host::kNoNote &&
            passesProbability(probability)) {
            const int parameterTranspose = static_cast<int>(std::lround(
                parameters_[kPiggyParameterTranspose].load(
                    std::memory_order_relaxed)));
            const int note = std::clamp<int>(
                static_cast<int>(row.note) + parameterTranspose +
                    triggerTranspose_ + step.transpose,
                0, 127);
            const int velocity = commandMidiVelocity_;

            if (midiEnabled) {
                if (activeMidiNote_ >= 0)
                    sendNote(false, activeMidiNote_, 0, frameOffset);
                sendNote(true, note, velocity, frameOffset);
                activeMidiNote_ = note;
                activeMidiRemaining_ = static_cast<int>(std::lround(
                    parameters_[kPiggyParameterMidiLength].load(
                        std::memory_order_relaxed)));
            }

            if (audioEnabled) {
                startSample(note, velocity);
                if (legato != nullptr && boundSample_ != nullptr) {
                    const std::uint8_t low = static_cast<std::uint8_t>(
                        legato->parameter);
                    const std::uint8_t high = static_cast<std::uint8_t>(
                        legato->parameter >> 8);
                    const int start = low == 0 && previousPitchBase >= 0
                        ? previousPitchBase : note;
                    const int target = low == 0 ? note :
                        std::clamp(note + signedByte(low), 0, 127);
                    sampleVoice_.setPitch(static_cast<std::uint8_t>(
                        std::clamp(start, 0, 127)));
                    const std::uint64_t frames = high == 0 ? stepFrames_ :
                        static_cast<std::uint64_t>(high) * 4ULL *
                            std::max<std::uint32_t>(1, stepFrames_);
                    sampleVoice_.rampPitch(static_cast<std::uint8_t>(target),
                        static_cast<std::uint32_t>(std::min<std::uint64_t>(
                            frames, 0xffffffffULL)));
                }
            }
        }
        for (const piggy::host::CommandCell& command : row.commands)
            if (!command.is("MVEL") && !command.is("MDCC") &&
                !command.is("MDPG") && !command.is("LEGA"))
                processTrackerCommand(command, audioEnabled, midiEnabled,
                                      frameOffset);
    }

    void sendNote(bool noteOn, int note, int velocity,
                  std::uint32_t frameOffset) noexcept
    {
        MidiEvent event{};
        event.frame = frameOffset;
        event.size = 3;
        const std::uint8_t channel = static_cast<std::uint8_t>(std::clamp<int>(
            static_cast<int>(std::lround(parameters_[
                kPiggyParameterMidiChannel].load(std::memory_order_relaxed))),
            1, 16) - 1);
        event.data[0] = static_cast<std::uint8_t>(
            (noteOn ? 0x90 : 0x80) | channel);
        event.data[1] = static_cast<std::uint8_t>(note & 0x7F);
        event.data[2] = static_cast<std::uint8_t>(velocity & 0x7F);
        writeMidiEvent(event);
    }

    void sendProjectMidi(const piggy::audio::ProjectMidiMessage& message,
                         std::uint32_t frameOffset) noexcept
    {
        MidiEvent event{};
        event.frame = frameOffset;
        event.size = (message.status & 0xF0) == 0xC0 ? 2 : 3;
        event.data[0] = message.status;
        event.data[1] = message.data1;
        event.data[2] = message.data2;
        writeMidiEvent(event);
    }

    void sendMidiMessage(std::uint8_t status, std::uint8_t data1,
                         std::uint8_t data2,
                         std::uint32_t frameOffset) noexcept
    {
        MidiEvent event{};
        event.frame = frameOffset;
        event.size = (status & 0xf0) == 0xc0 ? 2 : 3;
        const std::uint8_t channel = static_cast<std::uint8_t>(std::clamp<int>(
            static_cast<int>(std::lround(parameters_[
                kPiggyParameterMidiChannel].load(std::memory_order_relaxed))),
            1, 16) - 1);
        event.data[0] = static_cast<std::uint8_t>(status | channel);
        event.data[1] = data1;
        event.data[2] = data2;
        writeMidiEvent(event);
    }

    void startSample(int note, int velocity, bool cleanStart = true) noexcept
    {
        if (boundSample_ == nullptr) return;
        piggy::audio::SampleVoiceTrigger trigger;
        const int macroPitch = static_cast<int>(std::lround(
            (macroValue(kPiggyParameterMacro3) - 0.5f) * 48.0f));
        trigger.midiNote = static_cast<std::uint8_t>(std::clamp(
            note + macroPitch, 0, 127));
        trigger.instrumentRootNote = sampleRootNote_.load(
            std::memory_order_relaxed);
        trigger.fineTune = static_cast<std::uint8_t>(sampleFineTune_.load(
            std::memory_order_relaxed));
        const int basePan = cleanStart
            ? samplePan_.load(std::memory_order_relaxed) : commandPan_;
        trigger.pan = static_cast<std::uint8_t>(std::clamp(
            basePan + static_cast<int>(std::lround(
                (macroValue(kPiggyParameterMacro2) - 0.5f) * 255.0f)),
            0, 255));
        if (cleanStart) {
            const float level = std::clamp(
                parameters_[kPiggyParameterLevel].load(
                    std::memory_order_relaxed), 0.0f, 1.0f);
            const float instrumentVolume = sampleVolume_.load(
                std::memory_order_relaxed) / 255.0f;
            trigger.volume = static_cast<std::uint8_t>(std::lround(
                level * instrumentVolume *
                (static_cast<float>(velocity) / 127.0f) *
                macroValue(kPiggyParameterMacro1) * 255.0f));
        } else {
            trigger.volume = commandVolume_;
        }
        trigger.startFrame = sampleStart_.load(std::memory_order_relaxed);
        trigger.loopStartFrame = sampleLoopStart_.load(
            std::memory_order_relaxed);
        trigger.endFrame = sampleEnd_.load(std::memory_order_relaxed);
        trigger.loopMode = static_cast<piggy::audio::SampleLoopMode>(
            std::clamp(sampleLoopMode_.load(std::memory_order_relaxed), 0, 2));
        trigger.stereoMapping = piggy::audio::StereoMapping::Natural;

        const int slices = sampleSliceCount_.load(std::memory_order_relaxed);
        if (slices > 1) {
            if (note < 0 || note >= slices) return;
            const int markerCount = sampleMarkerCount_.load(
                std::memory_order_relaxed);
            const std::int64_t configuredEnd = trigger.endFrame < 0
                ? boundSample_->frameCount : trigger.endFrame;
            if (markerCount > 0) {
                const std::int64_t configuredStart = trigger.startFrame;
                trigger.startFrame = note == 0 ? configuredStart :
                    sampleMarkers_[static_cast<std::size_t>(note - 1)].load(
                        std::memory_order_relaxed);
                trigger.loopStartFrame = trigger.startFrame;
                trigger.endFrame = note == markerCount ? configuredEnd :
                    sampleMarkers_[static_cast<std::size_t>(note)].load(
                        std::memory_order_relaxed);
            } else {
                const std::int64_t sliceLength = configuredEnd / slices;
                trigger.startFrame = sliceLength * note;
                trigger.loopStartFrame = trigger.startFrame;
                trigger.endFrame = sliceLength * (note + 1);
            }
            // Sliced instruments use the note as a slice selector and retain
            // natural sample pitch, matching the custom SampleInstrument.
            trigger.midiNote = 60;
            trigger.instrumentRootNote = 60;
        }
        if (sampleVoice_.start(trigger)) {
            if (cleanStart) {
                currentSampleNote_ = note;
                currentPitchBase_ = slices > 1 ? 60 : note;
                currentVelocity_ = velocity;
                commandVolume_ = trigger.volume;
                commandPan_ = trigger.pan;
                retriggerPitchOffset_ = 0;
                instrumentEffects_.configure(
                    static_cast<std::uint8_t>(sampleFilterCutoff_.load()),
                    static_cast<std::uint8_t>(sampleFilterResonance_.load()),
                    static_cast<std::uint8_t>(sampleCrushBits_.load()),
                    static_cast<std::uint8_t>(sampleCrushDrive_.load()));
                instrumentEffects_.configureFeedback(
                    static_cast<std::uint8_t>(sampleFeedbackMix_.load()),
                    static_cast<std::uint8_t>(sampleFeedbackTune_.load()));
                trackEffects_.setInstrumentEcho(
                    static_cast<std::uint8_t>(sampleEchoSend_.load()),
                    static_cast<std::uint8_t>(sampleEchoDelay_.load()),
                    static_cast<std::uint8_t>(sampleEchoFeedback_.load()),
                    sampleEchoPingPong_.load());
                applyHostMacros();
            }
        }
    }

    void retriggerSample(int noteOffset = 0) noexcept
    {
        if (currentSampleNote_ < 0 || boundSample_ == nullptr) return;
        startSample(std::clamp(currentSampleNote_ + noteOffset, 0, 127),
                    currentVelocity_, false);
    }

    static int signedByte(std::uint8_t value) noexcept
    {
        return value > 127 ? static_cast<int>(value) - 256 : value;
    }

    void processTrackerCommand(const piggy::host::CommandCell& command,
                               bool audioEnabled, bool midiEnabled,
                               std::uint32_t frameOffset) noexcept
    {
        if (command.empty() || command.is("PROB")) return;
        const std::uint8_t low = static_cast<std::uint8_t>(command.parameter);
        const std::uint8_t high = static_cast<std::uint8_t>(
            command.parameter >> 8);
        const std::uint32_t rampFrames = high == 0 ? 0 :
            static_cast<std::uint32_t>(std::min<std::uint64_t>(
                static_cast<std::uint64_t>(high) * 4ULL *
                    std::max<std::uint32_t>(1, stepFrames_),
                0xffffffffULL));

        if (command.is("FCUT")) {
            instrumentEffects_.rampCutoff(low, rampFrames);
            return;
        }
        if (command.is("FRES")) {
            instrumentEffects_.rampResonance(low, rampFrames);
            return;
        }
        if (command.is("FBMX")) {
            instrumentEffects_.rampFeedbackMix(low, rampFrames);
            return;
        }
        if (command.is("FBTN")) {
            instrumentEffects_.rampFeedbackTune(low, rampFrames);
            return;
        }
        if (trackEffects_.processCommand(command)) return;
        if (instrumentEffects_.processCommand(command)) return;

        if (command.is("VOLM")) {
            commandVolume_ = low;
            sampleVoice_.rampVolume(low, rampFrames);
            if (midiEnabled)
                sendMidiMessage(0xb0, 7, static_cast<std::uint8_t>(
                    low / 2), frameOffset);
        } else if (command.is("PAN ")) {
            commandPan_ = low;
            sampleVoice_.rampPan(low, rampFrames);
        } else if (command.is("PTCH")) {
            if (currentPitchBase_ >= 0)
                sampleVoice_.rampPitch(static_cast<std::uint8_t>(std::clamp(
                    currentPitchBase_ + signedByte(low), 0, 127)),
                    rampFrames);
        } else if (command.is("LEGA")) {
            if (currentPitchBase_ >= 0) {
                const int target = std::clamp(
                    currentPitchBase_ + signedByte(low), 0, 127);
                sampleVoice_.rampPitch(static_cast<std::uint8_t>(target),
                    rampFrames == 0 ? stepFrames_ : rampFrames);
            }
        } else if (command.is("PFIN")) {
            if (currentPitchBase_ >= 0)
                sampleVoice_.rampPitch(
                    static_cast<std::uint8_t>(currentPitchBase_), rampFrames,
                    60, low);
        } else if (command.is("PLOF")) {
            const double chunk = sampleVoice_.sampleFrameCount() / 256.0;
            if (high != 0) sampleVoice_.seekFrame(chunk * high);
            sampleVoice_.shiftPosition(chunk * signedByte(low));
        } else if (command.is("LPOF")) {
            sampleVoice_.shiftPosition(
                static_cast<std::int16_t>(command.parameter));
        } else if (command.is("KILL")) {
            killTableTicks_ = static_cast<unsigned>(low) + 1;
        } else if (command.is("IRTG")) {
            if (audioEnabled) {
                int offset = low;
                if (offset > 80) offset -= 256;
                retriggerSample(offset);
            }
        } else if (command.is("RTRG")) {
            retriggerInterval_ = low;
            retriggerCounter_ = low;
            retriggerPitchOffset_ = signedByte(high);
        } else if (command.is("ARPG")) {
            arpeggio_ = command.parameter;
            arpeggioPosition_ = 0;
        } else if (command.is("TABL")) {
            activeTableIndex_ = low & 0x0f;
            tablePlayback_.reset();
        } else if (command.is("STOP")) {
            sampleVoice_.stop();
            if (midiEnabled && activeMidiNote_ >= 0) {
                sendNote(false, activeMidiNote_, 0, frameOffset);
                activeMidiNote_ = -1;
            }
        } else if (command.is("MVEL")) {
            commandMidiVelocity_ = static_cast<std::uint8_t>(std::clamp<int>(
                low / 2, 1, 127));
        } else if (command.is("MDCC")) {
            if (midiEnabled)
                sendMidiMessage(0xb0, high & 0x7f, low & 0x7f, frameOffset);
        } else if (command.is("MDPG")) {
            if (midiEnabled)
                sendMidiMessage(0xc0, low & 0x7f, 0, frameOffset);
        }
    }

    void processTableTick(bool audioEnabled, bool midiEnabled,
                          std::uint32_t frameOffset) noexcept
    {
        const piggy::host::TableTick tick = tablePlayback_.process(
            program_.table(activeTableIndex_));
        parameters_[kPiggyParameterTableLane1].store(tick.rows[0],
            std::memory_order_relaxed);
        parameters_[kPiggyParameterTableLane2].store(tick.rows[1],
            std::memory_order_relaxed);
        parameters_[kPiggyParameterTableLane3].store(tick.rows[2],
            std::memory_order_relaxed);
        for (const piggy::host::CommandCell& command : tick.commands)
            processTrackerCommand(command, audioEnabled, midiEnabled,
                                  frameOffset);

        if (arpeggio_ != 0 && currentPitchBase_ >= 0) {
            const unsigned shift = (3 - (arpeggioPosition_ & 3U)) * 4;
            const int semitones = (arpeggio_ >> shift) & 0x0F;
            sampleVoice_.setPitch(static_cast<std::uint8_t>(std::clamp(
                currentPitchBase_ + semitones, 0, 127)));
            arpeggioPosition_ = (arpeggioPosition_ + 1) & 3U;
        }

        if (retriggerInterval_ != 0) {
            if (retriggerCounter_ > 0) --retriggerCounter_;
            if (retriggerCounter_ == 0) {
                if (audioEnabled) retriggerSample(retriggerPitchOffset_);
                if (midiEnabled && activeMidiNote_ >= 0) {
                    sendNote(false, activeMidiNote_, 0, frameOffset);
                    sendNote(true, activeMidiNote_, commandMidiVelocity_,
                             frameOffset);
                }
                retriggerCounter_ = retriggerInterval_;
            }
        }
        if (killTableTicks_ != 0 && --killTableTicks_ == 0) {
            sampleVoice_.stop();
            if (midiEnabled && activeMidiNote_ >= 0) {
                sendNote(false, activeMidiNote_, 0, frameOffset);
                activeMidiNote_ = -1;
            }
        }
    }

    void resetCommandState() noexcept
    {
        currentSampleNote_ = -1;
        currentPitchBase_ = -1;
        currentVelocity_ = 100;
        commandMidiVelocity_ = 100;
        commandVolume_ = 0x80;
        commandPan_ = 0x7f;
        killTableTicks_ = 0;
        retriggerInterval_ = 0;
        retriggerCounter_ = 0;
        retriggerPitchOffset_ = 0;
        arpeggio_ = 0;
        arpeggioPosition_ = 0;
    }

    void renderSample(float** outputs, std::uint32_t begin,
                      std::uint32_t end, bool enabled) noexcept
    {
        if (begin >= end) return;
        if (!enabled) {
            sampleVoice_.stop();
            return;
        }
        const std::uint32_t produced = sampleVoice_.process(
            outputs[0] + begin, outputs[1] + begin, end - begin, true);
        instrumentEffects_.process(outputs[0] + begin, outputs[1] + begin,
                                   end - begin);
        trackEffects_.process(outputs[0] + begin, outputs[1] + begin,
                              end - begin, produced != 0, stepFrames_);
    }

    void renderAudio(float** outputs, std::uint32_t begin,
                     std::uint32_t end, bool enabled,
                     bool fullProject) noexcept
    {
        if (begin >= end) return;
        if (fullProject) {
            const float level = enabled ? std::clamp(
                parameters_[kPiggyParameterLevel].load(
                    std::memory_order_relaxed), 0.0f, 1.0f) : 0.0f;
            projectEngine_.render(outputs, DISTRHO_PLUGIN_NUM_OUTPUTS,
                                  begin, end, stepFrames_, level);
        } else {
            renderSample(outputs, begin, end, enabled);
        }
    }

    void bindPublishedSample() noexcept
    {
        const piggy::audio::WavSampleAsset* const published =
            publishedSample_.load(std::memory_order_acquire);
        if (published == boundSample_) return;
        sampleVoice_.stop();
        boundSample_ = published;
        if (published == nullptr)
            sampleVoice_.clearSample();
        else
            sampleVoice_.setSample(published->view());
    }

    void bindPublishedProject() noexcept
    {
        const piggy::project::ProjectRuntime* const published =
            publishedProject_.load(std::memory_order_acquire);
        if (published == boundProject_) return;
        boundProject_ = published;
        projectEngine_.setRuntime(published);
    }

    void publishLoadedSample(piggy::audio::WavLoadResult loaded,
                             std::string path, bool updateBlob)
    {
        if (!loaded) {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            sampleError_ = piggy::audio::wavLoadErrorMessage(loaded.error);
            return;
        }

        updateSampleEditorPreview(loaded.asset);
        std::string blob;
        if (updateBlob)
            blob = piggy::audio::encodeBase64(loaded.asset.sourceBytes);
        std::unique_ptr<piggy::audio::WavSampleAsset> asset(
            new piggy::audio::WavSampleAsset(std::move(loaded.asset)));
        const piggy::audio::WavSampleAsset* const pointer = asset.get();
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            if (!path.empty()) samplePath_ = std::move(path);
            if (updateBlob) sampleBlob_ = std::move(blob);
            sampleError_.clear();
            sampleAssets_.push_back(std::move(asset));
        }
        publishedSample_.store(pointer, std::memory_order_release);
        updateStateValue(PIGGY_STATE_SAMPLE_EDITOR,
            piggy::host::encodeSampleEditorState(
                currentSampleEditorState()).c_str());
    }

    void loadSamplePath(const char* path)
    {
        if (path[0] == '\0') return;
        piggy::audio::WavLoadResult loaded = piggy::audio::loadWavFile(path);
        if (!loaded) {
            publishLoadedSample(std::move(loaded), path, true);
            return;
        }
        resetSampleSettings();
        parameters_[kPiggyParameterMidiChannel].store(1.0f);
        parameters_[kPiggyParameterMidiVelocity].store(1.0f);
        parameters_[kPiggyParameterMidiLength].store(0.0f);
        publishedProject_.store(nullptr, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            projectPath_.clear();
            projectBlob_.clear();
            projectAssetsBlob_.clear();
            projectError_.clear();
        }
        updateStateValue(PIGGY_STATE_PROJECT_PATH, "");
        updateStateValue(PIGGY_STATE_MODE, "part");
        publishLoadedSample(std::move(loaded), path, true);
    }

    void loadSampleBlob(const char* value)
    {
        if (value[0] == '\0') return;
        std::vector<std::uint8_t> bytes;
        if (!piggy::audio::decodeBase64(value, bytes)) {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            sampleError_ = "invalid embedded sample";
            return;
        }
        piggy::audio::WavLoadResult loaded = piggy::audio::loadWavBytes(
            std::move(bytes), "embedded.wav");
        const bool valid = static_cast<bool>(loaded);
        publishLoadedSample(std::move(loaded), {}, false);
        if (valid) {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            sampleBlob_ = value;
        }
    }

    void resetSampleSettings() noexcept
    {
        sampleRootNote_.store(60);
        sampleFineTune_.store(0x7f);
        sampleVolume_.store(0x80);
        samplePan_.store(0x7f);
        sampleStart_.store(0);
        sampleLoopStart_.store(0);
        sampleEnd_.store(-1);
        sampleLoopMode_.store(0);
        sampleSliceCount_.store(1);
        sampleMarkerCount_.store(0);
        for (auto& marker : sampleMarkers_) marker.store(0);
        sampleFilterCutoff_.store(0xff);
        sampleFilterResonance_.store(0);
        sampleCrushBits_.store(16);
        sampleCrushDrive_.store(0xff);
        sampleEchoSend_.store(0);
        sampleEchoDelay_.store(0x20);
        sampleEchoFeedback_.store(0x80);
        sampleEchoPingPong_.store(false);
        sampleFeedbackMix_.store(0);
        sampleFeedbackTune_.store(0xb0);
        std::lock_guard<std::mutex> lock(sampleStateMutex_);
        sampleEditorState_ = piggy::host::makeDefaultSampleEditorState();
    }

    piggy::host::SampleEditorState currentSampleEditorState() const
    {
        piggy::host::SampleEditorState state;
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            state = sampleEditorState_;
        }
        state.rootNote = static_cast<std::uint8_t>(sampleRootNote_.load());
        state.fineTune = static_cast<std::uint8_t>(sampleFineTune_.load());
        state.volume = static_cast<std::uint8_t>(sampleVolume_.load());
        state.pan = static_cast<std::uint8_t>(samplePan_.load());
        state.startFrame = sampleStart_.load();
        state.loopStartFrame = sampleLoopStart_.load();
        state.endFrame = sampleEnd_.load();
        state.loopMode = static_cast<std::uint8_t>(sampleLoopMode_.load());
        state.sliceCount = static_cast<std::uint8_t>(sampleSliceCount_.load());
        state.markerCount = static_cast<std::uint8_t>(sampleMarkerCount_.load());
        for (std::size_t index = 0; index < state.markers.size(); ++index)
            state.markers[index] = sampleMarkers_[index].load();
        state.filterCutoff = static_cast<std::uint8_t>(
            sampleFilterCutoff_.load());
        state.filterResonance = static_cast<std::uint8_t>(
            sampleFilterResonance_.load());
        state.crushBits = static_cast<std::uint8_t>(sampleCrushBits_.load());
        state.crushDrive = static_cast<std::uint8_t>(sampleCrushDrive_.load());
        state.echoSend = static_cast<std::uint8_t>(sampleEchoSend_.load());
        state.echoDelay = static_cast<std::uint8_t>(sampleEchoDelay_.load());
        state.echoFeedback = static_cast<std::uint8_t>(
            sampleEchoFeedback_.load());
        state.echoPingPong = sampleEchoPingPong_.load();
        state.feedbackMix = static_cast<std::uint8_t>(
            sampleFeedbackMix_.load());
        state.feedbackTune = static_cast<std::uint8_t>(
            sampleFeedbackTune_.load());
        return state;
    }

    void applySampleEditorState(const piggy::host::SampleEditorState& state)
    {
        sampleRootNote_.store(state.rootNote);
        sampleFineTune_.store(state.fineTune);
        sampleVolume_.store(state.volume);
        samplePan_.store(state.pan);
        sampleStart_.store(state.startFrame);
        sampleLoopStart_.store(state.loopStartFrame);
        sampleEnd_.store(state.endFrame);
        sampleLoopMode_.store(state.loopMode);
        sampleSliceCount_.store(state.sliceCount);
        sampleMarkerCount_.store(state.markerCount);
        for (std::size_t index = 0; index < state.markers.size(); ++index)
            sampleMarkers_[index].store(state.markers[index]);
        sampleFilterCutoff_.store(state.filterCutoff);
        sampleFilterResonance_.store(state.filterResonance);
        sampleCrushBits_.store(state.crushBits);
        sampleCrushDrive_.store(state.crushDrive);
        sampleEchoSend_.store(state.echoSend);
        sampleEchoDelay_.store(state.echoDelay);
        sampleEchoFeedback_.store(state.echoFeedback);
        sampleEchoPingPong_.store(state.echoPingPong);
        sampleFeedbackMix_.store(state.feedbackMix);
        sampleFeedbackTune_.store(state.feedbackTune);
        std::lock_guard<std::mutex> lock(sampleStateMutex_);
        sampleEditorState_ = state;
    }

    void updateSampleEditorPreview(const piggy::audio::WavSampleAsset& asset)
    {
        piggy::host::SampleEditorState state = currentSampleEditorState();
        state.frameCount = asset.frameCount;
        state.preview.fill(0);
        if (asset.frameCount != 0 && asset.channelCount != 0) {
            for (std::size_t bin = 0; bin < state.preview.size(); ++bin) {
                const std::size_t begin = static_cast<std::size_t>(
                    static_cast<std::uint64_t>(asset.frameCount) * bin /
                    state.preview.size());
                const std::size_t end = std::max(begin + 1,
                    static_cast<std::size_t>(static_cast<std::uint64_t>(
                        asset.frameCount) * (bin + 1) / state.preview.size()));
                int peak = 0;
                for (std::size_t frame = begin;
                     frame < end && frame < asset.frameCount; ++frame)
                    for (std::size_t channel = 0;
                         channel < asset.channelCount; ++channel)
                        peak = std::max(peak, std::abs(static_cast<int>(
                            asset.interleaved[frame * asset.channelCount +
                                              channel])));
                state.preview[bin] = static_cast<std::uint8_t>(std::min(
                    255, (peak * 255 + 16383) / 32767));
            }
        }
        const std::int64_t end = state.endFrame < 0
            ? state.frameCount : std::min(state.endFrame, state.frameCount);
        state.startFrame = std::min(state.startFrame, end);
        state.loopStartFrame = std::clamp(state.loopStartFrame,
                                          state.startFrame, end);
        if (state.endFrame >= 0) state.endFrame = end;
        while (state.markerCount > 0 &&
               state.markers[state.markerCount - 1] >= end)
            --state.markerCount;
        applySampleEditorState(state);
    }

    void applySampleSettings(
        const piggy::project::SampleInstrumentSnapshot& sample) noexcept
    {
        sampleRootNote_.store(std::clamp(sample.rootNote, 0, 127));
        sampleFineTune_.store(std::clamp(sample.fineTune, 0, 255));
        sampleVolume_.store(std::clamp(sample.volume, 0, 255));
        samplePan_.store(std::clamp(sample.pan, 0, 255));
        sampleStart_.store(sample.startFrame);
        sampleLoopStart_.store(sample.loopStartFrame);
        sampleEnd_.store(sample.endFrame == 0 && sample.startFrame == 0
            ? -1 : sample.endFrame);
        const int loopMode = sample.loopMode ==
                piggy::project::SampleLoopMode::PingPong ? 2 :
            sample.loopMode == piggy::project::SampleLoopMode::OneShot ? 0 : 1;
        sampleLoopMode_.store(loopMode);
        sampleSliceCount_.store(std::clamp(sample.sliceCount, 1, 0xff));
        const std::size_t markerCount = std::min(
            sample.manualSliceMarkers.size(), sampleMarkers_.size());
        sampleMarkerCount_.store(static_cast<int>(markerCount));
        for (std::size_t index = 0; index < sampleMarkers_.size(); ++index)
            sampleMarkers_[index].store(index < markerCount
                ? sample.manualSliceMarkers[index] : 0);
        sampleFilterCutoff_.store(std::clamp(sample.filterCutoff, 0, 255));
        sampleFilterResonance_.store(
            std::clamp(sample.filterResonance, 0, 255));
        sampleCrushBits_.store(std::clamp(sample.crush, 1, 16));
        sampleCrushDrive_.store(std::clamp(sample.crushDrive, 0, 255));
        sampleEchoSend_.store(std::clamp(sample.echoSend, 0, 255));
        sampleEchoDelay_.store(
            std::clamp(sample.echoDelaySixteenths, 1, 255));
        sampleEchoFeedback_.store(
            std::clamp(sample.echoFeedback, 0, 255));
        sampleEchoPingPong_.store(sample.echoPingPong);
        sampleFeedbackMix_.store(std::clamp(sample.feedbackMix, 0, 255));
        sampleFeedbackTune_.store(std::clamp(sample.feedbackTune, 0, 255));
    }

    static std::vector<std::uint8_t> readProjectBytes(const std::string& path)
    {
        std::ifstream stream(path, std::ios::binary | std::ios::ate);
        if (!stream) return {};
        const std::streamoff length = stream.tellg();
        if (length <= 0 || length > 16 * 1024 * 1024) return {};
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
        stream.seekg(0, std::ios::beg);
        if (!stream.read(reinterpret_cast<char*>(bytes.data()), length))
            return {};
        return bytes;
    }

    void applyCompiledPart(const piggy::project::CompiledPart& part,
                           const std::string& projectPath)
    {
        piggy::host::PartProgram imported =
            piggy::host::makeDefaultPartProgram();
        imported.phrases[0] = part.phrase;
        imported.tables[0] = part.table;
        program_.store(imported);
        parameters_[kPiggyParameterSelectedPhrase].store(0.0f);
        parameters_[kPiggyParameterSelectedChain].store(0.0f);
        parameters_[kPiggyParameterSelectedTable].store(0.0f);
        activeTableIndex_ = 0;
        updateStateValue(PIGGY_STATE_PROGRAM,
            piggy::host::encodePartProgram(imported).c_str());
        updateStateValue(PIGGY_STATE_PHRASE,
            piggy::host::encodePhrase(part.phrase).c_str());
        updateStateValue(PIGGY_STATE_TABLE,
            piggy::host::encodeTable(part.table).c_str());

        resetSampleSettings();
        if (part.instrumentKind != piggy::project::InstrumentKind::Sample) {
            publishedSample_.store(nullptr, std::memory_order_release);
            return;
        }
        applySampleSettings(part.sampleInstrument);
        const std::string resolved = piggy::project::resolveProjectSamplePath(
            projectPath, part.sampleInstrument.sampleFileName);
        if (!resolved.empty())
            publishLoadedSample(piggy::audio::loadWavFile(resolved),
                                resolved, false);
    }

    void applyCompiledPartBank(const piggy::project::CompiledPartBank& part,
                               const std::string& sourcePath)
    {
        program_.store(part.program);
        parameters_[kPiggyParameterSelectedPhrase].store(0.0f);
        parameters_[kPiggyParameterSelectedChain].store(0.0f);
        parameters_[kPiggyParameterSelectedTable].store(0.0f);
        activeTableIndex_ = 0;
        publishedProject_.store(nullptr, std::memory_order_release);
        updateStateValue(PIGGY_STATE_PROGRAM,
            piggy::host::encodePartProgram(part.program).c_str());
        updateStateValue(PIGGY_STATE_PHRASE,
            piggy::host::encodePhrase(part.program.phrases[0]).c_str());
        updateStateValue(PIGGY_STATE_TABLE,
            piggy::host::encodeTable(part.program.tables[0]).c_str());
        updateStateValue(PIGGY_STATE_MODE, "part");

        resetSampleSettings();
        parameters_[kPiggyParameterMidiChannel].store(static_cast<float>(
            std::clamp(part.midiInstrument.channel + 1, 1, 16)));
        parameters_[kPiggyParameterMidiVelocity].store(std::clamp(
            part.midiInstrument.volume / 255.0f, 0.0f, 1.0f));
        parameters_[kPiggyParameterMidiLength].store(static_cast<float>(
            std::clamp(part.midiInstrument.noteLengthTicks, 0, 255)));
        if (part.instrumentKind == piggy::project::InstrumentKind::Sample) {
            applySampleSettings(part.sampleInstrument);
            const std::string resolved = piggy::project::resolveProjectSamplePath(
                sourcePath, part.sampleInstrument.sampleFileName);
            if (!resolved.empty())
                publishLoadedSample(piggy::audio::loadWavFile(resolved),
                                    resolved, true);
        } else {
            publishedSample_.store(nullptr, std::memory_order_release);
        }
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            partProjectPath_ = sourcePath;
            projectPath_.clear();
            projectBlob_.clear();
            projectAssetsBlob_.clear();
            projectError_.clear();
        }
        updateStateValue(PIGGY_STATE_PROJECT_PATH, "");
    }

    void applyLoadedProject(piggy::project::ProjectLoadResult loaded,
                            const std::string& path,
                            const std::string& encodedProject)
    {
        if (!loaded) {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            projectError_ = std::string(
                piggy::project::projectLoadErrorMessage(loaded.error)) +
                ": " + loaded.detail;
            return;
        }
        const piggy::project::CompiledPart part =
            piggy::project::compileFirstPart(*loaded.snapshot);
        std::unique_ptr<piggy::project::ProjectRuntime> runtime =
            piggy::project::compileProjectRuntime(
                std::move(loaded.snapshot), path);
        std::string storedAssets;
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            storedAssets = projectAssetsBlob_;
        }
        if (runtime && !storedAssets.empty()) {
            std::vector<std::uint8_t> package;
            std::string packageError;
            if (piggy::audio::decodeBase64(storedAssets.c_str(), package) &&
                piggy::project::applyProjectAssetPackage(
                    *runtime, package, packageError)) {
                // The embedded package is authoritative during host recall.
            }
        }
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            if (!path.empty()) projectPath_ = path;
            if (!encodedProject.empty()) projectBlob_ = encodedProject;
            sampleBlob_.clear();
            projectError_.clear();
        }
        applyCompiledPart(part, path);
        if (runtime) {
            if (storedAssets.empty()) {
                const std::vector<std::uint8_t> package =
                    piggy::project::encodeProjectAssetPackage(*runtime);
                storedAssets = piggy::audio::encodeBase64(package);
                std::lock_guard<std::mutex> lock(sampleStateMutex_);
                projectAssetsBlob_ = storedAssets;
            }
            const piggy::project::ProjectRuntime* pointer = runtime.get();
            {
                std::lock_guard<std::mutex> lock(sampleStateMutex_);
                projectRuntimes_.push_back(std::move(runtime));
            }
            publishedProject_.store(pointer, std::memory_order_release);
            updateStateValue(PIGGY_STATE_MODE, "project");
        }
    }

    void loadProjectPath(const char* path)
    {
        if (path[0] == '\0') return;
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            projectAssetsBlob_.clear();
        }
        const std::vector<std::uint8_t> bytes = readProjectBytes(path);
        if (bytes.empty()) {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            projectError_ = "could not read project";
            return;
        }
        applyLoadedProject(piggy::project::loadProjectBytes(bytes), path,
                           piggy::audio::encodeBase64(bytes));
    }

    void loadPartProjectPath(const char* path)
    {
        if (path[0] == '\0') return;
        const std::vector<std::uint8_t> bytes = readProjectBytes(path);
        if (bytes.empty()) {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            projectError_ = "could not read part project";
            return;
        }
        piggy::project::ProjectLoadResult loaded =
            piggy::project::loadProjectBytes(bytes);
        if (!loaded) {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            projectError_ = std::string(
                piggy::project::projectLoadErrorMessage(loaded.error)) +
                ": " + loaded.detail;
            return;
        }
        applyCompiledPartBank(
            piggy::project::compileFirstTrackBank(*loaded.snapshot), path);
    }

    void loadProjectBlob(const char* value)
    {
        if (value[0] == '\0') return;
        std::vector<std::uint8_t> bytes;
        if (!piggy::audio::decodeBase64(value, bytes)) return;
        std::string path;
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            path = projectPath_;
        }
        applyLoadedProject(piggy::project::loadProjectBytes(bytes), path,
                           value);
    }

    void loadProjectAssets(const char* value)
    {
        if (value[0] == '\0') return;
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            projectAssetsBlob_ = value;
        }
        std::string encodedProject;
        std::string path;
        {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            encodedProject = projectBlob_;
            path = projectPath_;
        }
        std::vector<std::uint8_t> projectBytes;
        if (encodedProject.empty() || !piggy::audio::decodeBase64(
                encodedProject.c_str(), projectBytes)) return;
        applyLoadedProject(piggy::project::loadProjectBytes(projectBytes),
                           path, encodedProject);
    }

    std::atomic<float> parameters_[kPiggyParameterCount];
    piggy::host::AtomicPartProgram program_;
    piggy::host::TransportClock transport_;
    piggy::host::PartLauncher launcher_;
    piggy::host::TablePlayback tablePlayback_;
    piggy::audio::SampleVoice sampleVoice_;
    piggy::audio::InstrumentEffects instrumentEffects_;
    piggy::audio::TrackEffects trackEffects_;
    piggy::audio::ProjectEngine projectEngine_;

    double sampleRate_ = 44100.0;
    std::uint32_t stepFrames_ = 5513;
    int activeMidiNote_ = -1;
    int activeMidiRemaining_ = 0;
    int auditionMidiNote_ = -1;
    int triggerTranspose_ = 0;
    std::uint32_t randomState_ = 0x6D2B79F5U;
    std::uint8_t activeTableIndex_ = 0;
    bool transportPlaying_ = false;
    int currentSampleNote_ = -1;
    int currentPitchBase_ = -1;
    int currentVelocity_ = 100;
    std::uint8_t commandMidiVelocity_ = 100;
    std::uint8_t commandVolume_ = 0x80;
    std::uint8_t commandPan_ = 0x7f;
    unsigned killTableTicks_ = 0;
    std::uint8_t retriggerInterval_ = 0;
    std::uint8_t retriggerCounter_ = 0;
    int retriggerPitchOffset_ = 0;
    std::uint16_t arpeggio_ = 0;
    unsigned arpeggioPosition_ = 0;
    float lastMacroLevel_ = 1.0f;

    struct PendingPartStep {
        bool active = false;
        std::int64_t targetSlice = 0;
        piggy::host::PartStep step{};
    } pendingPartStep_{};

    std::atomic<const piggy::audio::WavSampleAsset*> publishedSample_{nullptr};
    const piggy::audio::WavSampleAsset* boundSample_ = nullptr;
    mutable std::mutex sampleStateMutex_;
    std::vector<std::unique_ptr<piggy::audio::WavSampleAsset>> sampleAssets_;
    std::string samplePath_;
    std::string sampleBlob_;
    std::string sampleError_;
    piggy::host::SampleEditorState sampleEditorState_{};
    std::string partProjectPath_;
    std::string projectPath_;
    std::string projectBlob_;
    std::string projectError_;
    std::string projectAssetsBlob_;
    std::atomic<const piggy::project::ProjectRuntime*>
        publishedProject_{nullptr};
    const piggy::project::ProjectRuntime* boundProject_ = nullptr;
    std::vector<std::unique_ptr<piggy::project::ProjectRuntime>>
        projectRuntimes_;

    std::atomic<int> sampleRootNote_{60};
    std::atomic<int> sampleFineTune_{0x7f};
    std::atomic<int> sampleVolume_{0x80};
    std::atomic<int> samplePan_{0x7f};
    std::atomic<std::int64_t> sampleStart_{0};
    std::atomic<std::int64_t> sampleLoopStart_{0};
    std::atomic<std::int64_t> sampleEnd_{-1};
    std::atomic<int> sampleLoopMode_{0};
    std::atomic<int> sampleSliceCount_{1};
    std::atomic<int> sampleMarkerCount_{0};
    std::array<std::atomic<std::int64_t>, 15> sampleMarkers_{};
    std::atomic<int> sampleFilterCutoff_{0xff};
    std::atomic<int> sampleFilterResonance_{0};
    std::atomic<int> sampleCrushBits_{16};
    std::atomic<int> sampleCrushDrive_{0xff};
    std::atomic<int> sampleEchoSend_{0};
    std::atomic<int> sampleEchoDelay_{0x20};
    std::atomic<int> sampleEchoFeedback_{0x80};
    std::atomic<bool> sampleEchoPingPong_{false};
    std::atomic<int> sampleFeedbackMix_{0};
    std::atomic<int> sampleFeedbackTune_{0xb0};

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PiggyPlugin)
};

Plugin* createPlugin()
{
    return new PiggyPlugin();
}

END_NAMESPACE_DISTRHO
