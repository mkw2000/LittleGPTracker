#pragma once

#include "core/SampleVoice.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace piggy::audio {

enum class WavLoadError : std::uint8_t {
    None = 0,
    FileOpenFailed,
    FileTooLarge,
    Truncated,
    NotWave,
    MissingFormat,
    MissingAudio,
    UnsupportedFormat,
    UnsupportedChannels,
    InvalidSampleRate,
    InvalidBlockAlignment,
};

// Immutable ownership object published to the realtime engine after loading.
// The original RIFF bytes are retained so host state can embed the selected
// sample and recall it without depending on the original filesystem path.
struct WavSampleAsset {
    std::vector<std::int16_t> interleaved;
    std::vector<std::uint8_t> sourceBytes;
    std::uint32_t frameCount = 0;
    std::uint8_t channelCount = 0;
    double sampleRate = 0.0;
    int rootNote = 60;
    std::string displayName;

    PcmSampleView view() const noexcept;
};

struct WavLoadResult {
    WavSampleAsset asset;
    WavLoadError error = WavLoadError::None;

    explicit operator bool() const noexcept
    {
        return error == WavLoadError::None;
    }
};

// These functions are intentionally worker/UI-thread operations. They perform
// allocation and, for loadWavFile(), filesystem I/O; neither belongs in run().
WavLoadResult loadWavBytes(std::vector<std::uint8_t> bytes,
                           std::string displayName = {});
WavLoadResult loadWavFile(const std::string& path);
const char* wavLoadErrorMessage(WavLoadError error) noexcept;

std::string encodeBase64(const std::vector<std::uint8_t>& bytes);
bool decodeBase64(const char* encoded, std::vector<std::uint8_t>& bytes);

} // namespace piggy::audio
