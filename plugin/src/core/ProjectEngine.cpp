#include "core/ProjectEngine.hpp"

#include <algorithm>
#include <cmath>

namespace piggy::audio {

namespace {

constexpr float kPi = 3.14159265358979323846f;

float onePoleHighPassAlpha(float cutoff, double sampleRate) noexcept
{
    const float timeStep = 1.0f / static_cast<float>(sampleRate);
    const float rc = 1.0f / (2.0f * kPi * cutoff);
    return rc / (rc + timeStep);
}

float onePoleLowPassAlpha(float cutoff, double sampleRate) noexcept
{
    const float timeStep = 1.0f / static_cast<float>(sampleRate);
    const float rc = 1.0f / (2.0f * kPi * cutoff);
    return timeStep / (rc + timeStep);
}

} // namespace

bool ProjectEngineTick::pushMidi(ProjectMidiMessage message) noexcept
{
    if (midiCount >= midi.size()) return false;
    midi[midiCount++] = message;
    return true;
}

bool ProjectEngine::prepare(double sampleRate,
                            std::uint32_t maximumBlockFrames)
{
    if (!std::isfinite(sampleRate) || sampleRate < 1000.0) return false;
    sampleRate_ = sampleRate;
    const std::size_t capacity = std::max<std::uint32_t>(
        maximumBlockFrames, 64);
    scratchLeft_.assign(capacity, 0.0f);
    scratchRight_.assign(capacity, 0.0f);
    for (Lane& lane : lanes_) {
        lane.voice.prepare(sampleRate_);
        if (!lane.trackEffects.prepare(sampleRate_)) return false;
    }
    reset();
    return true;
}

void ProjectEngine::setRuntime(
    const piggy::project::ProjectRuntime* runtime) noexcept
{
    runtime_ = runtime;
    sequencer_.setProject(runtime == nullptr ? nullptr : runtime->snapshot.get());
    reset();
}

void ProjectEngine::reset() noexcept
{
    sequencer_.reset();
    for (Lane& lane : lanes_) {
        lane.voice.reset();
        lane.voice.prepare(sampleRate_);
        lane.instrumentEffects.reset();
        lane.trackEffects.reset();
        lane.tablePlayback.reset();
        lane.instrument = -1;
        lane.note = -1;
        lane.previousNote = -1;
        lane.velocity = 100;
        lane.volume = 0x80;
        lane.pan = 0x7F;
        lane.table = -1;
        lane.midiNote = -1;
        lane.midiRemaining = -1;
        lane.midiVelocity = 127;
        lane.midiNotePending = false;
        lane.killTicks = 0;
        lane.retriggerInterval = 0;
        lane.retriggerCounter = 0;
        lane.retriggerOffset = 0;
        lane.arpeggio = 0;
        lane.arpeggioPosition = 0;
        lane.highPassInput = {};
        lane.highPassOutput = {};
        lane.lowPassOutput = {};
    }
    for (std::size_t track = 0; track < lanes_.size(); ++track)
        configureMixer(track);
}

void ProjectEngine::configureMixer(std::size_t track) noexcept
{
    Lane& lane = lanes_[track];
    lane.highPassMode = 0;
    lane.lowPassFrequency = 0;
    lane.highPassAlpha = 0.0f;
    lane.lowPassAlpha = 0.0f;
    if (runtime_ == nullptr) return;
    const auto& mixer = runtime_->snapshot->mixer;
    lane.highPassMode = std::min<std::uint8_t>(mixer.highPass[track], 2);
    if (lane.highPassMode != 0)
        lane.highPassAlpha = onePoleHighPassAlpha(
            lane.highPassMode == 1 ? 20.0f : 90.0f, sampleRate_);
    lane.lowPassFrequency = mixer.lowPass[track];
    if (lane.lowPassFrequency != 0)
        lane.lowPassAlpha = onePoleLowPassAlpha(
            static_cast<float>(lane.lowPassFrequency), sampleRate_);
}

void ProjectEngine::processMixer(std::size_t track,
                                 std::uint32_t frames) noexcept
{
    Lane& lane = lanes_[track];
    const auto& project = *runtime_->snapshot;
    const float gain = (project.mixer.volume[track] / 255.0f) *
        std::clamp(project.settings.pregain / 100.0f, 0.0f, 2.0f);
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        float samples[2] = {scratchLeft_[frame], scratchRight_[frame]};
        for (std::size_t channel = 0; channel < 2; ++channel) {
            float value = samples[channel];
            if (lane.highPassMode != 0) {
                const float filtered = lane.highPassAlpha *
                    (lane.highPassOutput[channel] + value -
                     lane.highPassInput[channel]);
                lane.highPassInput[channel] = value;
                lane.highPassOutput[channel] = filtered;
                value = filtered;
            }
            if (lane.lowPassFrequency != 0) {
                value = lane.lowPassAlpha * value +
                    (1.0f - lane.lowPassAlpha) * lane.lowPassOutput[channel];
                lane.lowPassOutput[channel] = value;
            }
            samples[channel] = value * gain;
        }
        scratchLeft_[frame] = samples[0];
        scratchRight_[frame] = samples[1];
    }
}

float ProjectEngine::processMaster(float sample) const noexcept
{
    const auto& settings = runtime_->snapshot->settings;
    const int mode = std::clamp(settings.softClip, 0, 4);
    if (mode == 0) return std::clamp(sample, -1.0f, 1.0f);
    constexpr float alpha[4] = {1.45f, 1.07f, 0.75f, 0.53f};
    const float shape = alpha[mode - 1];
    const float maximum = sample >= 0.0f ? 1.0f : -1.0f;
    const float normalized = sample / maximum / shape;
    float result = std::abs(normalized) < 1.0f
        ? maximum * shape *
            (normalized - normalized * normalized * normalized / 3.0f)
        : maximum * shape * (2.0f / 3.0f);
    if (settings.softClipGain != 0) {
        const float compensation = shape > 1.0f
            ? 1.0f / (1.0f - 1.0f / (shape * shape * 3.0f))
            : 1.0f / (shape * (2.0f / 3.0f));
        result *= compensation;
    }
    return std::clamp(result, -1.0f, 1.0f);
}

const piggy::project::ProjectTrackPosition& ProjectEngine::position(
    std::size_t track) const noexcept
{
    return sequencer_.position(track);
}

piggy::host::CommandCell ProjectEngine::convert(
    const piggy::project::CommandCell& command) noexcept
{
    piggy::host::CommandCell result;
    result.command = command.command.characters;
    result.parameter = command.parameter;
    return result;
}

int ProjectEngine::signedByte(std::uint8_t value) noexcept
{
    return value > 127 ? static_cast<int>(value) - 256 : value;
}

void ProjectEngine::stopMidi(std::size_t track,
                             ProjectEngineTick& output) noexcept
{
    Lane& lane = lanes_[track];
    if (lane.midiNote < 0 || lane.instrument < 0 || runtime_ == nullptr) return;
    if (!lane.midiNotePending) {
        const auto& midi = runtime_->snapshot->instruments[lane.instrument].midi;
        output.pushMidi({static_cast<std::uint8_t>(0x80 | (midi.channel & 0x0F)),
                         static_cast<std::uint8_t>(lane.midiNote), 0});
    }
    lane.midiNote = -1;
    lane.midiRemaining = -1;
    lane.midiNotePending = false;
}

void ProjectEngine::startNote(std::size_t track,
                              const piggy::project::ProjectEvent& event,
                              ProjectEngineTick& output) noexcept
{
    if (runtime_ == nullptr || event.instrument >= piggy::project::kInstrumentCount)
        return;
    Lane& lane = lanes_[track];
    stopMidi(track, output);
    lane.previousNote = lane.note;
    lane.instrument = event.instrument;
    lane.note = event.note;
    lane.velocity = 100;
    const auto& instrument = runtime_->snapshot->instruments[event.instrument];
    if (instrument.kind == piggy::project::InstrumentKind::Midi) {
        const auto& midi = instrument.midi;
        lane.midiVelocity = static_cast<std::uint8_t>(
            std::clamp(midi.volume / 2, 0, 127));
        output.pushMidi({static_cast<std::uint8_t>(0xB0 | (midi.channel & 0x0F)),
                         7, lane.midiVelocity});
        lane.midiNote = event.note;
        lane.midiRemaining = midi.noteLengthTicks == 0
            ? -1 : midi.noteLengthTicks;
        lane.midiNotePending = true;
        lane.retriggerInterval = 0;
        lane.retriggerCounter = 0;
        lane.voice.stop();
        lane.table = midi.table;
    } else if (instrument.kind == piggy::project::InstrumentKind::Sample) {
        startSample(track, event.note, true);
        lane.table = instrument.sample.table;
    }
    if (event.newInstrument) {
        lane.tablePlayback.reset();
        if (lane.table < 0 || lane.table >=
            static_cast<int>(piggy::project::kTableCount)) lane.table = -1;
    }
}

void ProjectEngine::startSample(std::size_t track, int note,
                                bool cleanStart) noexcept
{
    Lane& lane = lanes_[track];
    if (runtime_ == nullptr || lane.instrument < 0 ||
        lane.instrument >= static_cast<int>(piggy::project::kSampleInstrumentCount))
        return;
    const auto* asset = runtime_->sampleAssets[lane.instrument];
    if (asset == nullptr) return;
    const auto& sample = runtime_->snapshot->instruments[lane.instrument].sample;
    lane.voice.setSample(asset->view());
    SampleVoiceTrigger trigger;
    trigger.midiNote = static_cast<std::uint8_t>(std::clamp(note, 0, 127));
    trigger.instrumentRootNote = std::clamp(sample.rootNote, 0, 127);
    trigger.fineTune = static_cast<std::uint8_t>(
        std::clamp(sample.fineTune, 0, 255));
    trigger.volume = cleanStart
        ? static_cast<std::uint8_t>(std::clamp(sample.volume, 0, 255))
        : lane.volume;
    trigger.pan = cleanStart
        ? static_cast<std::uint8_t>(std::clamp(sample.pan, 0, 254))
        : lane.pan;
    trigger.startFrame = sample.startFrame;
    trigger.loopStartFrame = sample.loopStartFrame;
    trigger.endFrame = sample.endFrame == 0 && sample.startFrame == 0
        ? -1 : sample.endFrame;
    trigger.loopMode = sample.loopMode == piggy::project::SampleLoopMode::PingPong
        ? SampleLoopMode::PingPong
        : sample.loopMode == piggy::project::SampleLoopMode::OneShot
        ? SampleLoopMode::OneShot : SampleLoopMode::Loop;
    trigger.interpolation = sample.interpolation == 0
        ? SampleInterpolation::Linear : SampleInterpolation::Nearest;
    trigger.stereoMapping = StereoMapping::Natural;
    const int slices = std::clamp(sample.sliceCount, 1, 255);
    if (slices > 1) {
        if (note < 0 || note >= slices) return;
        const std::int64_t end = trigger.endFrame < 0
            ? asset->frameCount : trigger.endFrame;
        if (!sample.manualSliceMarkers.empty()) {
            trigger.startFrame = note == 0 ? 0 :
                sample.manualSliceMarkers[static_cast<std::size_t>(note - 1)];
            trigger.loopStartFrame = trigger.startFrame;
            trigger.endFrame = note == static_cast<int>(
                sample.manualSliceMarkers.size()) ? end :
                sample.manualSliceMarkers[static_cast<std::size_t>(note)];
        } else {
            const std::int64_t length = end / slices;
            trigger.startFrame = length * note;
            trigger.loopStartFrame = trigger.startFrame;
            trigger.endFrame = length * (note + 1);
        }
        trigger.midiNote = 60;
        trigger.instrumentRootNote = 60;
    }
    if (lane.voice.start(trigger)) {
        lane.volume = trigger.volume;
        lane.pan = trigger.pan;
        if (cleanStart) {
            lane.instrumentEffects.configure(
                static_cast<std::uint8_t>(std::clamp(sample.filterCutoff, 0, 255)),
                static_cast<std::uint8_t>(std::clamp(sample.filterResonance, 0, 255)),
                static_cast<std::uint8_t>(std::clamp(sample.crush, 1, 16)),
                static_cast<std::uint8_t>(std::clamp(sample.crushDrive, 0, 255)));
            lane.instrumentEffects.configureFeedback(
                static_cast<std::uint8_t>(std::clamp(sample.feedbackMix, 0, 255)),
                static_cast<std::uint8_t>(std::clamp(sample.feedbackTune, 0, 255)));
            lane.trackEffects.setInstrumentEcho(
                static_cast<std::uint8_t>(std::clamp(sample.echoSend, 0, 255)),
                static_cast<std::uint8_t>(std::clamp(sample.echoDelaySixteenths, 1, 255)),
                static_cast<std::uint8_t>(std::clamp(sample.echoFeedback, 0, 255)),
                sample.echoPingPong);
        }
    }
}

void ProjectEngine::processCommand(std::size_t track,
                                   const piggy::host::CommandCell& command,
                                   ProjectEngineTick& output) noexcept
{
    Lane& lane = lanes_[track];
    if (command.empty() || command.is("PROB") || command.is("DLAY") ||
        command.is("HOP ") || command.is("GROV")) return;
    const std::uint8_t low = static_cast<std::uint8_t>(command.parameter);
    const std::uint8_t high = static_cast<std::uint8_t>(command.parameter >> 8);
    const std::uint32_t rampFrames = high == 0 ? 0 :
        static_cast<std::uint32_t>(std::min<std::uint64_t>(
            static_cast<std::uint64_t>(high) * 4ULL * stepFrames_,
            0xffffffffULL));
    if (command.is("FCUT")) {
        lane.instrumentEffects.rampCutoff(low, rampFrames);
        return;
    }
    if (command.is("FRES")) {
        lane.instrumentEffects.rampResonance(low, rampFrames);
        return;
    }
    if (command.is("FBMX")) {
        lane.instrumentEffects.rampFeedbackMix(low, rampFrames);
        return;
    }
    if (command.is("FBTN")) {
        lane.instrumentEffects.rampFeedbackTune(low, rampFrames);
        return;
    }
    if (lane.trackEffects.processCommand(command) ||
        lane.instrumentEffects.processCommand(command)) return;
    if (lane.instrument >= static_cast<int>(piggy::project::kSampleInstrumentCount)) {
        const auto& midi = runtime_->snapshot->instruments[lane.instrument].midi;
        const std::uint8_t channel = midi.channel & 0x0F;
        if (command.is("MVEL")) lane.midiVelocity = low / 2;
        else if (command.is("VOLM"))
            output.pushMidi({static_cast<std::uint8_t>(0xB0 | channel), 7,
                             static_cast<std::uint8_t>(low / 2)});
        else if (command.is("MDCC"))
            output.pushMidi({static_cast<std::uint8_t>(0xB0 | channel),
                             static_cast<std::uint8_t>(high & 0x7F),
                             static_cast<std::uint8_t>(low & 0x7F)});
        else if (command.is("MDPG"))
            output.pushMidi({static_cast<std::uint8_t>(0xC0 | channel),
                             static_cast<std::uint8_t>(low & 0x7F), 0});
        else if (command.is("RTRG"))
            lane.midiRemaining = low == 0 ? -1 : low;
    }
    if (command.is("VOLM")) {
        lane.volume = low;
        lane.voice.rampVolume(low, rampFrames);
    } else if (command.is("PAN ")) {
        lane.pan = low;
        lane.voice.rampPan(low, rampFrames);
    } else if (command.is("PTCH") && lane.note >= 0) {
        lane.voice.rampPitch(static_cast<std::uint8_t>(std::clamp(
            lane.note + signedByte(low), 0, 127)), rampFrames);
    } else if (command.is("LEGA") && lane.note >= 0) {
        const int start = low == 0 && lane.previousNote >= 0
            ? lane.previousNote : lane.note;
        const int target = low == 0 ? lane.note :
            std::clamp(lane.note + signedByte(low), 0, 127);
        lane.voice.setPitch(static_cast<std::uint8_t>(
            std::clamp(start, 0, 127)));
        lane.voice.rampPitch(static_cast<std::uint8_t>(target),
            rampFrames == 0 ? stepFrames_ : rampFrames);
    } else if (command.is("PFIN") && lane.note >= 0) {
        lane.voice.rampPitch(static_cast<std::uint8_t>(lane.note),
                             rampFrames, 60, low);
    } else if (command.is("PLOF")) {
        const double chunk = lane.voice.sampleFrameCount() / 256.0;
        if (high != 0) lane.voice.seekFrame(chunk * high);
        lane.voice.shiftPosition(chunk * signedByte(low));
    } else if (command.is("LPOF")) {
        lane.voice.shiftPosition(static_cast<std::int16_t>(command.parameter));
    } else if (command.is("KILL")) {
        lane.killTicks = static_cast<unsigned>(low) + 1;
    } else if (command.is("IRTG")) {
        startSample(track, std::clamp(lane.note + signedByte(low), 0, 127), false);
    } else if (command.is("RTRG")) {
        lane.retriggerInterval = low;
        lane.retriggerCounter = low;
        lane.retriggerOffset = signedByte(high);
    } else if (command.is("ARPG")) {
        lane.arpeggio = command.parameter;
        lane.arpeggioPosition = 0;
    } else if (command.is("TABL")) {
        lane.table = command.parameter & 0x7F;
        lane.tablePlayback.reset();
    } else if (command.is("STOP")) {
        lane.voice.stop();
        stopMidi(track, output);
    }
}

void ProjectEngine::processTable(std::size_t track,
                                 ProjectEngineTick& output) noexcept
{
    Lane& lane = lanes_[track];
    if (runtime_ != nullptr && lane.table >= 0 &&
        lane.table < static_cast<int>(piggy::project::kTableCount)) {
        const piggy::host::TableTick tick =
            lane.tablePlayback.process(runtime_->tables[lane.table]);
        for (const auto& command : tick.commands)
            processCommand(track, command, output);
    }
    if (lane.arpeggio != 0 && lane.note >= 0) {
        const unsigned shift = (3 - (lane.arpeggioPosition & 3U)) * 4;
        const int semitones = (lane.arpeggio >> shift) & 0x0F;
        lane.voice.setPitch(static_cast<std::uint8_t>(
            std::clamp(lane.note + semitones, 0, 127)));
        lane.arpeggioPosition = (lane.arpeggioPosition + 1) & 3U;
    }
    if (lane.retriggerInterval != 0) {
        const bool sampleInstrument = lane.instrument >= 0 &&
            lane.instrument < static_cast<int>(
                piggy::project::kSampleInstrumentCount);
        if (sampleInstrument) {
            if (lane.retriggerCounter > 0) --lane.retriggerCounter;
            if (lane.retriggerCounter == 0) {
                startSample(track, std::clamp(
                    lane.note + lane.retriggerOffset, 0, 127), false);
                lane.retriggerCounter = lane.retriggerInterval;
            }
        }
    }
    if (lane.killTicks != 0 && --lane.killTicks == 0) {
        lane.voice.stop();
        stopMidi(track, output);
    }
}

void ProjectEngine::flushMidi(std::size_t track,
                              ProjectEngineTick& output) noexcept
{
    Lane& lane = lanes_[track];
    if (!lane.midiNotePending || lane.midiNote < 0 || lane.instrument < 0 ||
        runtime_ == nullptr) return;
    const auto& midi = runtime_->snapshot->instruments[lane.instrument].midi;
    output.pushMidi({static_cast<std::uint8_t>(0x90 | (midi.channel & 0x0F)),
                     static_cast<std::uint8_t>(lane.midiNote),
                     lane.midiVelocity});
    lane.midiNotePending = false;
}

void ProjectEngine::advanceMidiLifetime(
    std::size_t track, ProjectEngineTick& output) noexcept
{
    Lane& lane = lanes_[track];
    if (lane.midiRemaining <= 0 || --lane.midiRemaining != 0) return;
    if (lane.retriggerInterval == 0 || lane.midiNote < 0 ||
        lane.instrument < 0 || runtime_ == nullptr) {
        stopMidi(track, output);
        return;
    }
    const auto& midi = runtime_->snapshot->instruments[lane.instrument].midi;
    const std::uint8_t channel = midi.channel & 0x0F;
    output.pushMidi({static_cast<std::uint8_t>(0x80 | channel),
                     static_cast<std::uint8_t>(lane.midiNote), 0});
    output.pushMidi({static_cast<std::uint8_t>(0x90 | channel),
                     static_cast<std::uint8_t>(lane.midiNote), 127});
    lane.midiRemaining = lane.retriggerInterval;
}

ProjectEngineTick ProjectEngine::processSlice(
    std::int64_t absoluteSlice, std::uint32_t stepFrames) noexcept
{
    ProjectEngineTick output;
    if (runtime_ == nullptr) return output;
    if (stepFrames != 0) stepFrames_ = stepFrames;
    const piggy::project::ProjectSlice slice =
        sequencer_.processSlice(absoluteSlice);
    output.songStopped = slice.songStopped;
    for (std::size_t index = 0; index < slice.eventCount; ++index) {
        const auto& event = slice.events[index];
        if (event.type == piggy::project::ProjectEventType::NoteOn)
            startNote(event.track, event, output);
        else
            processCommand(event.track, convert(event.command), output);
    }
    for (std::size_t track = 0;
         track < piggy::project::kSongTrackCount; ++track)
        processTable(track, output);
    for (std::size_t track = 0;
         track < piggy::project::kSongTrackCount; ++track)
        flushMidi(track, output);
    for (std::size_t track = 0;
         track < piggy::project::kSongTrackCount; ++track)
        advanceMidiLifetime(track, output);
    if (output.songStopped) {
        for (std::size_t track = 0;
             track < piggy::project::kSongTrackCount; ++track) {
            lanes_[track].voice.stop();
            stopMidi(track, output);
        }
    }
    return output;
}

void ProjectEngine::render(float** outputs, std::uint32_t outputCount,
                           std::uint32_t begin, std::uint32_t end,
                           std::uint32_t stepFrames,
                           float masterLevel) noexcept
{
    if (runtime_ == nullptr || outputs == nullptr || outputCount < 2 ||
        outputs[0] == nullptr || outputs[1] == nullptr || begin >= end ||
        scratchLeft_.empty()) return;
    std::uint32_t cursor = begin;
    while (cursor < end) {
        const std::uint32_t count = std::min<std::uint32_t>(
            end - cursor, static_cast<std::uint32_t>(scratchLeft_.size()));
        for (std::size_t track = 0;
             track < piggy::project::kSongTrackCount; ++track) {
            Lane& lane = lanes_[track];
            const std::uint32_t produced = lane.voice.process(
                scratchLeft_.data(), scratchRight_.data(), count, false);
            lane.instrumentEffects.process(
                scratchLeft_.data(), scratchRight_.data(), count);
            processMixer(track, count);
            lane.trackEffects.process(
                scratchLeft_.data(), scratchRight_.data(), count,
                produced != 0, stepFrames);
            const std::uint32_t stem = 2 + static_cast<std::uint32_t>(track) * 2;
            for (std::uint32_t frame = 0; frame < count; ++frame) {
                const float left = scratchLeft_[frame] * masterLevel;
                const float right = scratchRight_[frame] * masterLevel;
                outputs[0][cursor + frame] += left;
                outputs[1][cursor + frame] += right;
                if (stem + 1 < outputCount && outputs[stem] != nullptr &&
                    outputs[stem + 1] != nullptr) {
                    outputs[stem][cursor + frame] += left;
                    outputs[stem + 1][cursor + frame] += right;
                }
            }
        }
        const float projectMaster = std::pow(std::clamp(
            runtime_->snapshot->settings.masterVolume / 100.0f,
            0.0f, 1.0f), 4.0f);
        for (std::uint32_t frame = 0; frame < count; ++frame) {
            outputs[0][cursor + frame] = processMaster(
                outputs[0][cursor + frame]) * projectMaster;
            outputs[1][cursor + frame] = processMaster(
                outputs[1][cursor + frame]) * projectMaster;
        }
        cursor += count;
    }
}

} // namespace piggy::audio
