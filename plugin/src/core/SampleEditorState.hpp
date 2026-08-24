#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace piggy::host {

constexpr std::size_t kSampleMarkerCount = 15;
constexpr std::size_t kSamplePreviewBins = 128;

struct SampleEditorState {
    std::uint8_t rootNote = 60;
    std::uint8_t fineTune = 0x7f;
    std::uint8_t volume = 0x80;
    std::uint8_t pan = 0x7f;
    std::int64_t startFrame = 0;
    std::int64_t loopStartFrame = 0;
    std::int64_t endFrame = -1;
    std::uint8_t loopMode = 0;
    std::uint8_t sliceCount = 1;
    std::uint8_t markerCount = 0;
    std::array<std::int64_t, kSampleMarkerCount> markers{};
    std::uint8_t filterCutoff = 0xff;
    std::uint8_t filterResonance = 0;
    std::uint8_t crushBits = 16;
    std::uint8_t crushDrive = 0xff;
    std::uint8_t echoSend = 0;
    std::uint8_t echoDelay = 0x20;
    std::uint8_t echoFeedback = 0x80;
    bool echoPingPong = false;
    std::uint8_t feedbackMix = 0;
    std::uint8_t feedbackTune = 0xb0;
    std::int64_t frameCount = 0;
    std::array<std::uint8_t, kSamplePreviewBins> preview{};
};

SampleEditorState makeDefaultSampleEditorState() noexcept;
std::string encodeSampleEditorState(const SampleEditorState& state);
bool decodeSampleEditorState(std::string_view encoded,
                             SampleEditorState& state) noexcept;
bool validateSampleEditorState(const SampleEditorState& state) noexcept;

} // namespace piggy::host
