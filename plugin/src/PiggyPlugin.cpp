#include "DistrhoPlugin.hpp"
#include "DistrhoPluginInfo.h"

#include "core/HostTransport.hpp"
#include "core/PhraseState.hpp"
#include "core/SampleVoice.hpp"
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
            index == kPiggyParameterPlayhead) {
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
    }

    void sampleRateChanged(double newSampleRate) override
    {
        transport_.setSampleRate(newSampleRate);
        sampleRate_ = newSampleRate > 1000.0 ? newSampleRate : 44100.0;
        sampleVoice_.prepare(sampleRate_);
    }

    void activate() override
    {
        transport_.reset();
        sampleVoice_.reset();
        sampleVoice_.prepare(sampleRate_);
        activeMidiNote_ = -1;
        triggerTranspose_ = 0;
        randomState_ = 0x6D2B79F5U;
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
        if (row.note == piggy::host::kNoNote ||
            !passesProbability(row.probability)) {
            return;
        }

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

        if (audioEnabled) {
            startSample(note, row.velocity);
        }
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
        sampleVoice_.start(trigger);
    }

    void renderSample(float** outputs, std::uint32_t begin,
                      std::uint32_t end, bool enabled) noexcept
    {
        if (begin >= end) return;
        if (!enabled) {
            sampleVoice_.stop();
            return;
        }
        sampleVoice_.process(outputs[0] + begin, outputs[1] + begin,
                             end - begin, true);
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
    piggy::audio::SampleVoice sampleVoice_;

    double sampleRate_ = 44100.0;
    int activeMidiNote_ = -1;
    int auditionMidiNote_ = -1;
    int triggerTranspose_ = 0;
    std::uint32_t randomState_ = 0x6D2B79F5U;
    bool transportPlaying_ = false;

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
