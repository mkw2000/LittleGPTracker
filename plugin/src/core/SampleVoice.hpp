#pragma once

#include <cstddef>
#include <cstdint>

namespace piggy::audio {

// These are the three file-playback modes in SampleInstrument that do not
// depend on Piggy's clock or table services.
enum class SampleLoopMode : std::uint8_t {
    OneShot = 0,
    Loop,
    PingPong,
};

enum class SampleInterpolation : std::uint8_t {
    Linear = 0,
    Nearest,
};

// SampleInstrument's stereo accumulator currently writes source right to the
// left output and source left to the right output. Keeping that behavior as an
// explicit mode lets parity work proceed without baking the quirk into the new
// engine's only stereo convention.
enum class StereoMapping : std::uint8_t {
    Natural = 0,
    LegacyPiggySwapped,
};

// Non-owning view of immutable, interleaved signed 16-bit PCM. Sample loading,
// ownership, and lifetime management intentionally live outside the realtime
// voice. The view must remain valid until the voice is stopped or replaced.
struct PcmSampleView {
    const std::int16_t* interleaved = nullptr;
    std::uint32_t frameCount = 0;
    std::uint8_t channelCount = 0;
    double sampleRate = 0.0;
    int rootNote = 60;

    bool valid() const noexcept;
};

struct SampleVoiceTrigger {
    std::uint8_t midiNote = 60;

    // Piggy computes the effective root as:
    //   (instrumentRootNote - 60) + sample.rootNote
    int instrumentRootNote = 60;

    // Piggy's neutral value is 0x7f. The full byte covers approximately
    // -0.992 to +1 semitone.
    std::uint8_t fineTune = 0x7f;

    // These retain Piggy's byte-domain controls. Pan is clamped to 0x00-0xfe
    // because that is the range of the legacy pan-law table.
    std::uint8_t volume = 0x80;
    std::uint8_t pan = 0x7f;

    // endFrame is the forward-exclusive end. For reverse playback it is the
    // inclusive lower boundary, matching the useful Piggy reverse workflow of
    // placing end below start. A negative end selects the sample's full end.
    std::int64_t startFrame = 0;
    std::int64_t loopStartFrame = 0;
    std::int64_t endFrame = -1;

    SampleLoopMode loopMode = SampleLoopMode::OneShot;
    SampleInterpolation interpolation = SampleInterpolation::Linear;
    StereoMapping stereoMapping = StereoMapping::LegacyPiggySwapped;
};

// Instance-owned PCM voice with no service, singleton, filesystem, UI, or SDL
// dependencies. prepare(), setSample(), start(), and process() allocate no heap
// memory; process() is noexcept and suitable for a host audio callback once the
// caller has established the sample view's lifetime.
class SampleVoice {
public:
    SampleVoice() noexcept = default;

    bool prepare(double outputSampleRate) noexcept;
    void reset() noexcept;

    bool setSample(PcmSampleView sample) noexcept;
    void clearSample() noexcept;

    bool start(const SampleVoiceTrigger& trigger) noexcept;
    void stop() noexcept;

    void setVolume(std::uint8_t volume) noexcept;
    void setPan(std::uint8_t pan) noexcept;
    void rampVolume(std::uint8_t volume, std::uint32_t frames) noexcept;
    void rampPan(std::uint8_t pan, std::uint32_t frames) noexcept;
    bool setPitch(std::uint8_t midiNote, int instrumentRootNote = 60,
                  std::uint8_t fineTune = 0x7f) noexcept;
    bool rampPitch(std::uint8_t midiNote, std::uint32_t frames,
                   int instrumentRootNote = 60,
                   std::uint8_t fineTune = 0x7f) noexcept;
    void seekFrame(double frame) noexcept;
    void shiftPosition(double frames) noexcept;

    // Renders to non-interleaved stereo host buffers. In replace mode the full
    // destination is cleared first, including any tail after a one-shot ends.
    // In add mode inactive/tail frames are left untouched for mixer summing.
    // Returns the number of frames for which the voice produced a sample.
    std::uint32_t process(float* left, float* right,
                          std::uint32_t frameCount,
                          bool add = false) noexcept;

    bool prepared() const noexcept { return prepared_; }
    bool active() const noexcept { return active_; }
    bool reverse() const noexcept { return reverse_; }
    double positionFrames() const noexcept { return position_; }
    double playbackRate() const noexcept { return playbackRate_; }
    double outputSampleRate() const noexcept { return outputSampleRate_; }
    std::uint32_t sampleFrameCount() const noexcept
    {
        return sample_.frameCount;
    }

private:
    bool normalizePositionForRead() noexcept;
    bool updatePlaybackRate(std::uint8_t midiNote, int instrumentRootNote,
                            std::uint8_t fineTune) noexcept;
    bool calculatePlaybackRate(std::uint8_t midiNote, int instrumentRootNote,
                               std::uint8_t fineTune,
                               double& rate) const noexcept;
    void advanceRamps() noexcept;
    float read(std::uint32_t channel) const noexcept;
    void updateGains() noexcept;

    PcmSampleView sample_{};
    double outputSampleRate_ = 0.0;
    double position_ = 0.0;
    double playbackRate_ = 0.0;

    std::int64_t loopStartFrame_ = 0;
    std::int64_t endFrame_ = 0;

    float volumeGain_ = 0.5f;
    float leftPanGain_ = 0.0f;
    float rightPanGain_ = 0.0f;

    std::uint8_t volume_ = 0x80;
    std::uint8_t pan_ = 0x7f;
    SampleLoopMode loopMode_ = SampleLoopMode::OneShot;
    SampleInterpolation interpolation_ = SampleInterpolation::Linear;
    StereoMapping stereoMapping_ = StereoMapping::LegacyPiggySwapped;

    bool prepared_ = false;
    bool active_ = false;
    bool reverse_ = false;

    struct Ramp {
        double current = 0.0;
        double target = 0.0;
        double increment = 0.0;
        std::uint32_t remaining = 0;
    };
    Ramp volumeRamp_{};
    Ramp panRamp_{};
    Ramp pitchRamp_{};
};

} // namespace piggy::audio
