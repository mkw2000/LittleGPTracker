#include "core/WavSample.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

namespace piggy::audio {
namespace {

constexpr std::uint64_t kMaximumWavBytes = 256ULL * 1024ULL * 1024ULL;

bool hasRange(const std::vector<std::uint8_t>& bytes, std::size_t offset,
              std::size_t count) noexcept
{
    return offset <= bytes.size() && count <= bytes.size() - offset;
}

std::uint16_t read16(const std::vector<std::uint8_t>& bytes,
                     std::size_t offset) noexcept
{
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(bytes[offset + 1]) << 8;
}

std::uint32_t read32(const std::vector<std::uint8_t>& bytes,
                     std::size_t offset) noexcept
{
    return static_cast<std::uint32_t>(bytes[offset]) |
           static_cast<std::uint32_t>(bytes[offset + 1]) << 8 |
           static_cast<std::uint32_t>(bytes[offset + 2]) << 16 |
           static_cast<std::uint32_t>(bytes[offset + 3]) << 24;
}

bool fourcc(const std::vector<std::uint8_t>& bytes, std::size_t offset,
            const char* value) noexcept
{
    return hasRange(bytes, offset, 4) &&
           std::memcmp(bytes.data() + offset, value, 4) == 0;
}

std::int16_t convertInteger(const std::uint8_t* source,
                            std::uint16_t bits) noexcept
{
    switch (bits) {
    case 8:
        return static_cast<std::int16_t>(
            (static_cast<int>(source[0]) - 128) << 8);
    case 16:
        return static_cast<std::int16_t>(
            static_cast<std::uint16_t>(source[0]) |
            static_cast<std::uint16_t>(source[1]) << 8);
    case 24: {
        std::int32_t value = static_cast<std::int32_t>(source[0]) |
                             static_cast<std::int32_t>(source[1]) << 8 |
                             static_cast<std::int32_t>(source[2]) << 16;
        if ((value & 0x00800000) != 0) value |= ~0x00FFFFFF;
        return static_cast<std::int16_t>(value >> 8);
    }
    case 32: {
        const std::uint32_t raw = static_cast<std::uint32_t>(source[0]) |
                                  static_cast<std::uint32_t>(source[1]) << 8 |
                                  static_cast<std::uint32_t>(source[2]) << 16 |
                                  static_cast<std::uint32_t>(source[3]) << 24;
        return static_cast<std::int16_t>(static_cast<std::int32_t>(raw) >> 16);
    }
    default:
        return 0;
    }
}

std::int16_t convertFloat32(const std::uint8_t* source) noexcept
{
    std::uint32_t raw = static_cast<std::uint32_t>(source[0]) |
                        static_cast<std::uint32_t>(source[1]) << 8 |
                        static_cast<std::uint32_t>(source[2]) << 16 |
                        static_cast<std::uint32_t>(source[3]) << 24;
    float value = 0.0f;
    std::memcpy(&value, &raw, sizeof(value));
    if (!std::isfinite(value)) value = 0.0f;
    value = std::max(-1.0f, std::min(value, 1.0f));
    if (value <= -1.0f) return std::numeric_limits<std::int16_t>::min();
    return static_cast<std::int16_t>(std::lround(value * 32767.0f));
}

std::string baseName(const std::string& path)
{
    const std::size_t separator = path.find_last_of("/\\");
    return separator == std::string::npos ? path : path.substr(separator + 1);
}

int base64Index(char value) noexcept
{
    if (value >= 'A' && value <= 'Z') return value - 'A';
    if (value >= 'a' && value <= 'z') return value - 'a' + 26;
    if (value >= '0' && value <= '9') return value - '0' + 52;
    if (value == '+') return 62;
    if (value == '/') return 63;
    return -1;
}

} // namespace

PcmSampleView WavSampleAsset::view() const noexcept
{
    return {interleaved.data(), frameCount, channelCount, sampleRate,
            rootNote};
}

WavLoadResult loadWavBytes(std::vector<std::uint8_t> bytes,
                           std::string displayName)
{
    WavLoadResult result;
    if (bytes.size() > kMaximumWavBytes) {
        result.error = WavLoadError::FileTooLarge;
        return result;
    }
    if (!hasRange(bytes, 0, 12)) {
        result.error = WavLoadError::Truncated;
        return result;
    }
    if (!fourcc(bytes, 0, "RIFF") || !fourcc(bytes, 8, "WAVE")) {
        result.error = WavLoadError::NotWave;
        return result;
    }

    std::uint16_t format = 0;
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t blockAlign = 0;
    std::uint16_t bits = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;
    bool foundFormat = false;

    for (std::size_t offset = 12; hasRange(bytes, offset, 8);) {
        const std::uint32_t chunkSize = read32(bytes, offset + 4);
        const std::size_t payload = offset + 8;
        if (!hasRange(bytes, payload, chunkSize)) {
            result.error = WavLoadError::Truncated;
            return result;
        }

        if (fourcc(bytes, offset, "fmt ")) {
            if (chunkSize < 16) {
                result.error = WavLoadError::Truncated;
                return result;
            }
            format = read16(bytes, payload);
            channels = read16(bytes, payload + 2);
            sampleRate = read32(bytes, payload + 4);
            blockAlign = read16(bytes, payload + 12);
            bits = read16(bytes, payload + 14);

            // WAVE_FORMAT_EXTENSIBLE stores the underlying PCM/float format
            // as the first word of its sub-format GUID.
            if (format == 0xFFFE && chunkSize >= 40)
                format = read16(bytes, payload + 24);
            foundFormat = true;
        } else if (fourcc(bytes, offset, "data") && dataSize == 0) {
            dataOffset = payload;
            dataSize = chunkSize;
        }

        const std::size_t padded = static_cast<std::size_t>(chunkSize) +
                                   (chunkSize & 1U);
        if (payload > bytes.size() - std::min(padded, bytes.size())) break;
        offset = payload + padded;
    }

    if (!foundFormat) {
        result.error = WavLoadError::MissingFormat;
        return result;
    }
    if (dataSize == 0) {
        result.error = WavLoadError::MissingAudio;
        return result;
    }
    if (channels != 1 && channels != 2) {
        result.error = WavLoadError::UnsupportedChannels;
        return result;
    }
    if (sampleRate < 1000) {
        result.error = WavLoadError::InvalidSampleRate;
        return result;
    }
    const bool integerPcm = format == 1 &&
        (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool floatPcm = format == 3 && bits == 32;
    if (!integerPcm && !floatPcm) {
        result.error = WavLoadError::UnsupportedFormat;
        return result;
    }

    const std::uint16_t bytesPerSample = bits / 8;
    const std::uint16_t expectedBlock = channels * bytesPerSample;
    if (blockAlign < expectedBlock || blockAlign == 0 ||
        dataSize < blockAlign) {
        result.error = WavLoadError::InvalidBlockAlignment;
        return result;
    }

    const std::size_t frameCount = dataSize / blockAlign;
    if (frameCount > std::numeric_limits<std::uint32_t>::max() ||
        frameCount > std::numeric_limits<std::size_t>::max() / channels) {
        result.error = WavLoadError::FileTooLarge;
        return result;
    }

    WavSampleAsset asset;
    asset.interleaved.resize(frameCount * channels);
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
        const std::uint8_t* frameData =
            bytes.data() + dataOffset + frame * blockAlign;
        for (std::uint16_t channel = 0; channel < channels; ++channel) {
            const std::uint8_t* source = frameData + channel * bytesPerSample;
            asset.interleaved[frame * channels + channel] = floatPcm
                ? convertFloat32(source)
                : convertInteger(source, bits);
        }
    }

    asset.sourceBytes = std::move(bytes);
    asset.frameCount = static_cast<std::uint32_t>(frameCount);
    asset.channelCount = static_cast<std::uint8_t>(channels);
    asset.sampleRate = static_cast<double>(sampleRate);
    asset.displayName = std::move(displayName);
    result.asset = std::move(asset);
    return result;
}

WavLoadResult loadWavFile(const std::string& path)
{
    WavLoadResult result;
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        result.error = WavLoadError::FileOpenFailed;
        return result;
    }
    const std::streamoff length = stream.tellg();
    if (length <= 0 || static_cast<std::uint64_t>(length) > kMaximumWavBytes) {
        result.error = length > 0 ? WavLoadError::FileTooLarge
                                  : WavLoadError::Truncated;
        return result;
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    stream.seekg(0, std::ios::beg);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), length)) {
        result.error = WavLoadError::Truncated;
        return result;
    }
    return loadWavBytes(std::move(bytes), baseName(path));
}

const char* wavLoadErrorMessage(WavLoadError error) noexcept
{
    switch (error) {
    case WavLoadError::None: return "ready";
    case WavLoadError::FileOpenFailed: return "could not open file";
    case WavLoadError::FileTooLarge: return "file is too large";
    case WavLoadError::Truncated: return "truncated WAV";
    case WavLoadError::NotWave: return "not a RIFF/WAVE file";
    case WavLoadError::MissingFormat: return "missing WAV format";
    case WavLoadError::MissingAudio: return "missing WAV audio data";
    case WavLoadError::UnsupportedFormat: return "unsupported WAV encoding";
    case WavLoadError::UnsupportedChannels: return "only mono/stereo supported";
    case WavLoadError::InvalidSampleRate: return "invalid sample rate";
    case WavLoadError::InvalidBlockAlignment: return "invalid WAV alignment";
    }
    return "unknown WAV error";
}

std::string encodeBase64(const std::vector<std::uint8_t>& bytes)
{
    static constexpr char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    encoded.reserve(((bytes.size() + 2) / 3) * 4);
    for (std::size_t offset = 0; offset < bytes.size(); offset += 3) {
        const std::uint32_t a = bytes[offset];
        const std::uint32_t b = offset + 1 < bytes.size()
            ? bytes[offset + 1] : 0;
        const std::uint32_t c = offset + 2 < bytes.size()
            ? bytes[offset + 2] : 0;
        const std::uint32_t value = (a << 16) | (b << 8) | c;
        encoded.push_back(alphabet[(value >> 18) & 0x3F]);
        encoded.push_back(alphabet[(value >> 12) & 0x3F]);
        encoded.push_back(offset + 1 < bytes.size()
            ? alphabet[(value >> 6) & 0x3F] : '=');
        encoded.push_back(offset + 2 < bytes.size()
            ? alphabet[value & 0x3F] : '=');
    }
    return encoded;
}

bool decodeBase64(const char* encoded, std::vector<std::uint8_t>& bytes)
{
    bytes.clear();
    if (encoded == nullptr) return false;
    const std::size_t length = std::strlen(encoded);
    if (length == 0) return true;
    if ((length & 3U) != 0) return false;
    bytes.reserve((length / 4) * 3);

    for (std::size_t offset = 0; offset < length; offset += 4) {
        int values[4]{};
        int padding = 0;
        for (int index = 0; index < 4; ++index) {
            const char character = encoded[offset + index];
            if (character == '=') {
                ++padding;
                values[index] = 0;
            } else {
                if (padding != 0) return false;
                values[index] = base64Index(character);
                if (values[index] < 0) return false;
            }
        }
        if (padding > 2 || (padding != 0 && offset + 4 != length))
            return false;
        const std::uint32_t value =
            static_cast<std::uint32_t>(values[0]) << 18 |
            static_cast<std::uint32_t>(values[1]) << 12 |
            static_cast<std::uint32_t>(values[2]) << 6 |
            static_cast<std::uint32_t>(values[3]);
        bytes.push_back(static_cast<std::uint8_t>(value >> 16));
        if (padding < 2)
            bytes.push_back(static_cast<std::uint8_t>(value >> 8));
        if (padding == 0)
            bytes.push_back(static_cast<std::uint8_t>(value));
    }
    return true;
}

} // namespace piggy::audio
