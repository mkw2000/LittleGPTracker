#include "core/WavSample.hpp"

#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::cerr << __FILE__ << ':' << __LINE__                           \
                      << ": check failed: " #condition << '\n';               \
            ++failures;                                                        \
        }                                                                      \
    } while (false)

void append16(std::vector<std::uint8_t>& bytes, std::uint16_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
}

void append32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16));
    bytes.push_back(static_cast<std::uint8_t>(value >> 24));
}

void appendTag(std::vector<std::uint8_t>& bytes, const char* tag)
{
    bytes.insert(bytes.end(), tag, tag + 4);
}

std::vector<std::uint8_t> makeWave(std::uint16_t format,
                                   std::uint16_t channels,
                                   std::uint16_t bits,
                                   const std::vector<std::uint8_t>& audio)
{
    std::vector<std::uint8_t> bytes;
    appendTag(bytes, "RIFF");
    append32(bytes, static_cast<std::uint32_t>(36 + audio.size()));
    appendTag(bytes, "WAVE");
    appendTag(bytes, "fmt ");
    append32(bytes, 16);
    append16(bytes, format);
    append16(bytes, channels);
    append32(bytes, 48000);
    const std::uint16_t block = channels * (bits / 8);
    append32(bytes, 48000 * block);
    append16(bytes, block);
    append16(bytes, bits);
    appendTag(bytes, "data");
    append32(bytes, static_cast<std::uint32_t>(audio.size()));
    bytes.insert(bytes.end(), audio.begin(), audio.end());
    return bytes;
}

void testPcm16Stereo()
{
    const std::vector<std::uint8_t> audio = {
        0x00, 0x80, 0xFF, 0x7F,
        0xE8, 0x03, 0x18, 0xFC,
    };
    auto result = piggy::audio::loadWavBytes(
        makeWave(1, 2, 16, audio), "stereo.wav");
    CHECK(result);
    CHECK(result.asset.frameCount == 2);
    CHECK(result.asset.channelCount == 2);
    CHECK(result.asset.sampleRate == 48000.0);
    CHECK(result.asset.interleaved[0] == -32768);
    CHECK(result.asset.interleaved[1] == 32767);
    CHECK(result.asset.interleaved[2] == 1000);
    CHECK(result.asset.interleaved[3] == -1000);
    CHECK(result.asset.view().valid());
    CHECK(!result.asset.sourceBytes.empty());
}

void testFloatAndEightBitConversion()
{
    std::vector<std::uint8_t> floatAudio;
    for (float sample : {-1.0f, 0.5f, 1.0f}) {
        std::uint32_t raw = 0;
        std::memcpy(&raw, &sample, sizeof(raw));
        append32(floatAudio, raw);
    }
    auto floats = piggy::audio::loadWavBytes(
        makeWave(3, 1, 32, floatAudio));
    CHECK(floats);
    CHECK(floats.asset.interleaved[0] == -32768);
    CHECK(std::abs(floats.asset.interleaved[1] - 16384) <= 1);
    CHECK(floats.asset.interleaved[2] == 32767);

    auto eightBit = piggy::audio::loadWavBytes(
        makeWave(1, 1, 8, {0, 128, 255}));
    CHECK(eightBit);
    CHECK(eightBit.asset.interleaved[0] == -32768);
    CHECK(eightBit.asset.interleaved[1] == 0);
    CHECK(eightBit.asset.interleaved[2] == 32512);
}

void testRejectsMalformedAndUnsupportedFiles()
{
    auto truncated = piggy::audio::loadWavBytes({'R', 'I', 'F', 'F'});
    CHECK(!truncated);
    CHECK(truncated.error == piggy::audio::WavLoadError::Truncated);

    auto channels = piggy::audio::loadWavBytes(
        makeWave(1, 3, 16, {0, 0, 0, 0, 0, 0}));
    CHECK(!channels);
    CHECK(channels.error ==
          piggy::audio::WavLoadError::UnsupportedChannels);

    auto encoding = piggy::audio::loadWavBytes(
        makeWave(6, 1, 8, {0}));
    CHECK(!encoding);
    CHECK(encoding.error ==
          piggy::audio::WavLoadError::UnsupportedFormat);
}

void testEmbeddedStateRoundTrip()
{
    const std::vector<std::uint8_t> original =
        {0, 1, 2, 3, 127, 128, 254, 255};
    const std::string encoded = piggy::audio::encodeBase64(original);
    std::vector<std::uint8_t> decoded;
    CHECK(piggy::audio::decodeBase64(encoded.c_str(), decoded));
    CHECK(decoded == original);
    CHECK(!piggy::audio::decodeBase64("abc", decoded));
    CHECK(!piggy::audio::decodeBase64("ab=c", decoded));
}

void testExternalWavFixtureWhenProvided()
{
    const char* const path = std::getenv("PIGGY_TEST_WAV_PATH");
    if (path == nullptr || path[0] == '\0') return;

    const auto result = piggy::audio::loadWavFile(path);
    CHECK(result);
    if (!result) return;
    CHECK(result.asset.frameCount > 0);
    CHECK(result.asset.channelCount == 1 || result.asset.channelCount == 2);
    CHECK(result.asset.sampleRate >= 1000.0);
    CHECK(result.asset.interleaved.size() ==
          static_cast<std::size_t>(result.asset.frameCount) *
              result.asset.channelCount);
    CHECK(!result.asset.sourceBytes.empty());
}

} // namespace

int runWavSampleTests()
{
    testPcm16Stereo();
    testFloatAndEightBitConversion();
    testRejectsMalformedAndUnsupportedFiles();
    testEmbeddedStateRoundTrip();
    testExternalWavFixtureWhenProvided();
    return failures;
}
