#include "core/SampleEditorState.hpp"

namespace piggy::host {
namespace {

constexpr std::string_view kPrefix = "S2";
constexpr std::string_view kLegacyPrefix = "S1";
constexpr char kHex[] = "0123456789ABCDEF";
constexpr std::size_t kByteFields = 17;
constexpr std::size_t kLegacyByteFields = 15;
constexpr std::size_t kInt64Fields = 4 + kSampleMarkerCount;
constexpr std::size_t kEncodedCharacters = kPrefix.size() +
    kByteFields * 2 + kInt64Fields * 16 + kSamplePreviewBins * 2;
constexpr std::size_t kLegacyEncodedCharacters = kLegacyPrefix.size() +
    kLegacyByteFields * 2 + kInt64Fields * 16 + kSamplePreviewBins * 2;

int fromHex(char value) noexcept
{
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    return -1;
}

void appendByte(std::string& output, std::uint8_t value)
{
    output.push_back(kHex[value >> 4]);
    output.push_back(kHex[value & 0x0f]);
}

bool readByte(std::string_view input, std::size_t offset,
              std::uint8_t& output) noexcept
{
    if (offset + 1 >= input.size()) return false;
    const int high = fromHex(input[offset]);
    const int low = fromHex(input[offset + 1]);
    if (high < 0 || low < 0) return false;
    output = static_cast<std::uint8_t>((high << 4) | low);
    return true;
}

void appendInt64(std::string& output, std::int64_t value)
{
    const std::uint64_t bits = static_cast<std::uint64_t>(value);
    for (int shift = 56; shift >= 0; shift -= 8)
        appendByte(output, static_cast<std::uint8_t>(bits >> shift));
}

bool readInt64(std::string_view input, std::size_t offset,
               std::int64_t& output) noexcept
{
    std::uint64_t bits = 0;
    for (std::size_t index = 0; index < 8; ++index) {
        std::uint8_t byte = 0;
        if (!readByte(input, offset + index * 2, byte)) return false;
        bits = (bits << 8) | byte;
    }
    output = static_cast<std::int64_t>(bits);
    return true;
}

} // namespace

SampleEditorState makeDefaultSampleEditorState() noexcept
{
    return SampleEditorState{};
}

bool validateSampleEditorState(const SampleEditorState& state) noexcept
{
    if (state.rootNote > 127 || state.loopMode > 2 ||
        state.sliceCount == 0 || state.markerCount > kSampleMarkerCount ||
        state.crushBits == 0 || state.crushBits > 16 ||
        state.frameCount < 0) return false;
    const std::int64_t effectiveEnd = state.endFrame < 0
        ? state.frameCount : state.endFrame;
    if (state.startFrame < 0 || state.loopStartFrame < 0 ||
        (state.frameCount > 0 &&
         (state.startFrame > state.frameCount ||
          state.loopStartFrame > state.frameCount ||
          effectiveEnd < 0 || effectiveEnd > state.frameCount)) ||
        (effectiveEnd >= 0 && state.startFrame > effectiveEnd)) return false;
    std::int64_t previous = state.startFrame;
    for (std::size_t index = 0; index < state.markerCount; ++index) {
        const std::int64_t marker = state.markers[index];
        if (marker <= previous || (effectiveEnd >= 0 && marker >= effectiveEnd))
            return false;
        previous = marker;
    }
    return true;
}

std::string encodeSampleEditorState(const SampleEditorState& state)
{
    std::string output(kPrefix);
    output.reserve(kEncodedCharacters);
    const std::uint8_t bytes[] = {
        state.rootNote, state.fineTune, state.volume, state.pan,
        state.loopMode, state.sliceCount, state.markerCount,
        state.filterCutoff, state.filterResonance, state.crushBits,
        state.crushDrive, state.echoSend, state.echoDelay, state.echoFeedback,
        static_cast<std::uint8_t>(state.echoPingPong), state.feedbackMix,
        state.feedbackTune
    };
    for (std::uint8_t byte : bytes) appendByte(output, byte);
    appendInt64(output, state.startFrame);
    appendInt64(output, state.loopStartFrame);
    appendInt64(output, state.endFrame);
    appendInt64(output, state.frameCount);
    for (std::int64_t marker : state.markers) appendInt64(output, marker);
    for (std::uint8_t peak : state.preview) appendByte(output, peak);
    return output;
}

bool decodeSampleEditorState(std::string_view encoded,
                             SampleEditorState& state) noexcept
{
    const bool legacy = encoded.substr(0, kLegacyPrefix.size()) ==
        kLegacyPrefix;
    if ((!legacy && (encoded.size() != kEncodedCharacters ||
                     encoded.substr(0, kPrefix.size()) != kPrefix)) ||
        (legacy && encoded.size() != kLegacyEncodedCharacters)) return false;
    SampleEditorState decoded;
    std::size_t offset = kPrefix.size();
    std::uint8_t* bytes[] = {
        &decoded.rootNote, &decoded.fineTune, &decoded.volume, &decoded.pan,
        &decoded.loopMode, &decoded.sliceCount, &decoded.markerCount,
        &decoded.filterCutoff, &decoded.filterResonance, &decoded.crushBits,
        &decoded.crushDrive, &decoded.echoSend, &decoded.echoDelay,
        &decoded.echoFeedback
    };
    for (std::uint8_t* byte : bytes) {
        if (!readByte(encoded, offset, *byte)) return false;
        offset += 2;
    }
    std::uint8_t pingPong = 0;
    if (!readByte(encoded, offset, pingPong) || pingPong > 1) return false;
    decoded.echoPingPong = pingPong != 0;
    offset += 2;
    if (!legacy) {
        if (!readByte(encoded, offset, decoded.feedbackMix) ||
            !readByte(encoded, offset + 2, decoded.feedbackTune)) return false;
        offset += 4;
    }
    std::int64_t* integers[] = {
        &decoded.startFrame, &decoded.loopStartFrame, &decoded.endFrame,
        &decoded.frameCount
    };
    for (std::int64_t* integer : integers) {
        if (!readInt64(encoded, offset, *integer)) return false;
        offset += 16;
    }
    for (std::int64_t& marker : decoded.markers) {
        if (!readInt64(encoded, offset, marker)) return false;
        offset += 16;
    }
    for (std::uint8_t& peak : decoded.preview) {
        if (!readByte(encoded, offset, peak)) return false;
        offset += 2;
    }
    if (!validateSampleEditorState(decoded)) return false;
    state = decoded;
    return true;
}

} // namespace piggy::host
