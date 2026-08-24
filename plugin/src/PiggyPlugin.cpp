#include "DistrhoPlugin.hpp"
#include "DistrhoPluginInfo.h"

#include "core/HostTransport.hpp"
#include "core/InstrumentEffects.hpp"
#include "core/PhraseState.hpp"
#include "core/SampleVoice.hpp"
#include "core/TablePlayback.hpp"
#include "core/TrackEffects.hpp"
#include "core/WavSample.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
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
        sampleRateChanged(getSampleRate());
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

    uint32_t getVersion() const override { return d_version(0, 1, 0); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.groupId = kPortGroupStereo;
        Plugin::initAudioPort(input, index, port);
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
            index >= kPiggyParameterPlayhead) {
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
        }
    }

    String getState(const char* key) const override
    {
        if (std::strcmp(key, PIGGY_STATE_PHRASE) == 0)
            return String(phrase_.encode().c_str());
        const std::lock_guard<std::mutex> lock(sampleStateMutex_);
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_PATH) == 0)
            return String(samplePath_.c_str());
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_BLOB) == 0)
            return String(sampleBlob_.c_str());
        if (std::strcmp(key, PIGGY_STATE_TABLE) == 0)
            return String(table_.encode().c_str());
        return String();
    }

    void setState(const char* key, const char* value) override
    {
        if (value == nullptr) return;
        if (std::strcmp(key, PIGGY_STATE_PHRASE) == 0) {
            phrase_.storeEncoded(value);
            return;
        }
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_PATH) == 0) {
            loadSamplePath(value);
            return;
        }
        if (std::strcmp(key, PIGGY_STATE_SAMPLE_BLOB) == 0)
            loadSampleBlob(value);
        else if (std::strcmp(key, PIGGY_STATE_TABLE) == 0)
            table_.storeEncoded(value);
    }

    void sampleRateChanged(double newSampleRate) override
    {
        transport_.setSampleRate(newSampleRate);
        sampleRate_ = newSampleRate > 1000.0 ? newSampleRate : 44100.0;
        sampleVoice_.prepare(sampleRate_);
        trackEffects_.prepare(sampleRate_);
    }

    void activate() override
    {
        transport_.reset();
        sampleVoice_.reset();
        sampleVoice_.prepare(sampleRate_);
        trackEffects_.reset();
        instrumentEffects_.reset();
        activeMidiNote_ = -1;
        triggerTranspose_ = 0;
        randomState_ = 0x6D2B79F5U;
        tablePlayback_.reset();
        resetCommandState();
    }

    void deactivate() override
    {
        sampleVoice_.stop();
        activeMidiNote_ = -1;
        transport_.reset();
    }

    void run(const float**, float** outputs, uint32_t frames,
             const MidiEvent* midiEvents, uint32_t midiEventCount) override
    {
        if (outputs == nullptr || outputs[0] == nullptr || outputs[1] == nullptr)
            return;

        std::fill_n(outputs[0], frames, 0.0f);
        std::fill_n(outputs[1], frames, 0.0f);
        bindPublishedSample();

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

        if ((!position.playing || !midiEnabled) && activeMidiNote_ >= 0) {
            sendNote(false, activeMidiNote_, 0, 0);
            activeMidiNote_ = -1;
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
            renderSample(outputs, renderedUntil, nextFrame, audioEnabled);
            renderedUntil = nextFrame;

            if (hasBoundary && boundaryFrame == nextFrame) {
                if (boundary.startsStep())
                    startPhraseStep(boundary, midiEnabled, audioEnabled);
                processTableTick(audioEnabled);
                hasBoundary = transport_.nextBoundary(boundary);
            }
            while (midiIndex < midiEventCount && midiFrame == nextFrame) {
                handleMidiInput(midiEvents[midiIndex], audioEnabled);
                ++midiIndex;
                if (midiIndex < midiEventCount)
                    break;
            }
        }

        renderSample(outputs, renderedUntil, frames, audioEnabled);
    }

private:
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

    void handleMidiInput(const MidiEvent& event, bool audioEnabled) noexcept
    {
        if (event.size < 3 || event.size > 3) return;
        const std::uint8_t status = event.data[0] & 0xF0;
        const int note = event.data[1] & 0x7F;
        const int velocity = event.data[2] & 0x7F;
        if (status == 0x90 && velocity > 0) {
            triggerTranspose_ = note - 60;
            auditionMidiNote_ = note;
            if (audioEnabled) startSample(note, velocity);
        } else if ((status == 0x80 ||
                    (status == 0x90 && velocity == 0)) &&
                   note == auditionMidiNote_) {
            auditionMidiNote_ = -1;
            if (!transportPlaying_) sampleVoice_.stop();
        }
    }

    void startPhraseStep(const piggy::host::SliceBoundary& boundary,
                         bool midiEnabled, bool audioEnabled) noexcept
    {
        parameters_[kPiggyParameterPlayhead].store(
            static_cast<float>(boundary.phraseStep),
            std::memory_order_relaxed);

        if (activeMidiNote_ >= 0) {
            sendNote(false, activeMidiNote_, 0, boundary.frameOffset);
            activeMidiNote_ = -1;
        }

        const piggy::host::PhraseRow row = phrase_.row(boundary.phraseStep);
        std::uint8_t probability = row.probability;
        for (const piggy::host::CommandCell& command : row.commands)
            if (command.is("PROB"))
                probability = static_cast<std::uint8_t>(command.parameter);

        if (row.note != piggy::host::kNoNote &&
            passesProbability(probability)) {
            const int parameterTranspose = static_cast<int>(std::lround(
                parameters_[kPiggyParameterTranspose].load(
                    std::memory_order_relaxed)));
            const int note = std::clamp<int>(
                static_cast<int>(row.note) + parameterTranspose +
                    triggerTranspose_,
                0, 127);

            if (midiEnabled) {
                sendNote(true, note, row.velocity, boundary.frameOffset);
                activeMidiNote_ = note;
            }

            if (audioEnabled)
                startSample(note, row.velocity);
        }

        for (const piggy::host::CommandCell& command : row.commands)
            processTrackerCommand(command, audioEnabled);
    }

    void sendNote(bool noteOn, int note, int velocity,
                  std::uint32_t frameOffset) noexcept
    {
        MidiEvent event{};
        event.frame = frameOffset;
        event.size = 3;
        event.data[0] = static_cast<std::uint8_t>(noteOn ? 0x90 : 0x80);
        event.data[1] = static_cast<std::uint8_t>(note & 0x7F);
        event.data[2] = static_cast<std::uint8_t>(velocity & 0x7F);
        writeMidiEvent(event);
    }

    void startSample(int note, int velocity) noexcept
    {
        if (boundSample_ == nullptr) return;
        piggy::audio::SampleVoiceTrigger trigger;
        trigger.midiNote = static_cast<std::uint8_t>(
            std::clamp(note, 0, 127));
        const float level = std::clamp(
            parameters_[kPiggyParameterLevel].load(
                std::memory_order_relaxed), 0.0f, 1.0f);
        trigger.volume = static_cast<std::uint8_t>(std::lround(
            level * (static_cast<float>(velocity) / 127.0f) * 255.0f));
        trigger.stereoMapping = piggy::audio::StereoMapping::Natural;
        if (sampleVoice_.start(trigger)) {
            currentSampleNote_ = note;
            currentVelocity_ = velocity;
            commandVolume_ = trigger.volume;
            commandPan_ = trigger.pan;
            retriggerPitchOffset_ = 0;
        }
    }

    void retriggerSample(int noteOffset = 0) noexcept
    {
        if (currentSampleNote_ < 0 || boundSample_ == nullptr) return;
        piggy::audio::SampleVoiceTrigger trigger;
        trigger.midiNote = static_cast<std::uint8_t>(std::clamp(
            currentSampleNote_ + noteOffset, 0, 127));
        trigger.volume = commandVolume_;
        trigger.pan = commandPan_;
        trigger.stereoMapping = piggy::audio::StereoMapping::Natural;
        sampleVoice_.start(trigger);
    }

    static int signedByte(std::uint8_t value) noexcept
    {
        return value > 127 ? static_cast<int>(value) - 256 : value;
    }

    void processTrackerCommand(const piggy::host::CommandCell& command,
                               bool audioEnabled) noexcept
    {
        if (command.empty() || command.is("PROB")) return;
        if (trackEffects_.processCommand(command)) return;
        if (instrumentEffects_.processCommand(command)) return;
        const std::uint8_t low = static_cast<std::uint8_t>(command.parameter);
        const std::uint8_t high = static_cast<std::uint8_t>(
            command.parameter >> 8);

        if (command.is("VOLM")) {
            commandVolume_ = low;
            sampleVoice_.setVolume(low);
        } else if (command.is("PAN ")) {
            commandPan_ = low;
            sampleVoice_.setPan(low);
        } else if (command.is("PTCH")) {
            if (currentSampleNote_ >= 0)
                sampleVoice_.setPitch(static_cast<std::uint8_t>(std::clamp(
                    currentSampleNote_ + signedByte(low), 0, 127)));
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
            tablePlayback_.reset();
        } else if (command.is("STOP")) {
            sampleVoice_.stop();
        }
    }

    void processTableTick(bool audioEnabled) noexcept
    {
        const piggy::host::TableTick tick = tablePlayback_.process(table_);
        parameters_[kPiggyParameterTableLane1].store(tick.rows[0],
            std::memory_order_relaxed);
        parameters_[kPiggyParameterTableLane2].store(tick.rows[1],
            std::memory_order_relaxed);
        parameters_[kPiggyParameterTableLane3].store(tick.rows[2],
            std::memory_order_relaxed);
        for (const piggy::host::CommandCell& command : tick.commands)
            processTrackerCommand(command, audioEnabled);

        if (arpeggio_ != 0 && currentSampleNote_ >= 0) {
            const unsigned shift = (3 - (arpeggioPosition_ & 3U)) * 4;
            const int semitones = (arpeggio_ >> shift) & 0x0F;
            sampleVoice_.setPitch(static_cast<std::uint8_t>(std::clamp(
                currentSampleNote_ + semitones, 0, 127)));
            arpeggioPosition_ = (arpeggioPosition_ + 1) & 3U;
        }

        if (retriggerInterval_ != 0) {
            if (retriggerCounter_ > 0) --retriggerCounter_;
            if (retriggerCounter_ == 0) {
                if (audioEnabled) retriggerSample(retriggerPitchOffset_);
                retriggerCounter_ = retriggerInterval_;
            }
        }
        if (killTableTicks_ != 0 && --killTableTicks_ == 0)
            sampleVoice_.stop();
    }

    void resetCommandState() noexcept
    {
        currentSampleNote_ = -1;
        currentVelocity_ = 100;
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

    void publishLoadedSample(piggy::audio::WavLoadResult loaded,
                             std::string path, bool updateBlob)
    {
        if (!loaded) {
            std::lock_guard<std::mutex> lock(sampleStateMutex_);
            sampleError_ = piggy::audio::wavLoadErrorMessage(loaded.error);
            return;
        }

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
    }

    void loadSamplePath(const char* path)
    {
        if (path[0] == '\0') return;
        publishLoadedSample(piggy::audio::loadWavFile(path), path, true);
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

    std::atomic<float> parameters_[kPiggyParameterCount];
    piggy::host::AtomicPhrase phrase_;
    piggy::host::TransportClock transport_;
    piggy::host::AtomicTable table_;
    piggy::host::TablePlayback tablePlayback_;
    piggy::audio::SampleVoice sampleVoice_;
    piggy::audio::InstrumentEffects instrumentEffects_;
    piggy::audio::TrackEffects trackEffects_;

    double sampleRate_ = 44100.0;
    std::uint32_t stepFrames_ = 5513;
    int activeMidiNote_ = -1;
    int auditionMidiNote_ = -1;
    int triggerTranspose_ = 0;
    std::uint32_t randomState_ = 0x6D2B79F5U;
    bool transportPlaying_ = false;
    int currentSampleNote_ = -1;
    int currentVelocity_ = 100;
    std::uint8_t commandVolume_ = 0x80;
    std::uint8_t commandPan_ = 0x7f;
    unsigned killTableTicks_ = 0;
    std::uint8_t retriggerInterval_ = 0;
    std::uint8_t retriggerCounter_ = 0;
    int retriggerPitchOffset_ = 0;
    std::uint16_t arpeggio_ = 0;
    unsigned arpeggioPosition_ = 0;

    std::atomic<const piggy::audio::WavSampleAsset*> publishedSample_{nullptr};
    const piggy::audio::WavSampleAsset* boundSample_ = nullptr;
    mutable std::mutex sampleStateMutex_;
    std::vector<std::unique_ptr<piggy::audio::WavSampleAsset>> sampleAssets_;
    std::string samplePath_;
    std::string sampleBlob_;
    std::string sampleError_;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PiggyPlugin)
};

Plugin* createPlugin()
{
    return new PiggyPlugin();
}

END_NAMESPACE_DISTRHO
