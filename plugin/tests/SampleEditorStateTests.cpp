#include "core/SampleEditorState.hpp"

#include <iostream>

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << __FILE__ << ':' << __LINE__ << ": check failed: " \
              #condition << '\n'; ++failures; } } while (false)

void testRoundTrip()
{
    auto original = piggy::host::makeDefaultSampleEditorState();
    original.frameCount = 48000;
    original.endFrame = 40000;
    original.sliceCount = 3;
    original.markerCount = 2;
    original.markers[0] = 12000;
    original.markers[1] = 26000;
    original.preview[42] = 219;
    const std::string encoded = piggy::host::encodeSampleEditorState(original);
    piggy::host::SampleEditorState decoded;
    CHECK(piggy::host::decodeSampleEditorState(encoded, decoded));
    CHECK(decoded.frameCount == 48000);
    CHECK(decoded.markers[1] == 26000);
    CHECK(decoded.preview[42] == 219);
}

void testValidation()
{
    auto invalid = piggy::host::makeDefaultSampleEditorState();
    invalid.frameCount = 100;
    invalid.markerCount = 2;
    invalid.markers[0] = 60;
    invalid.markers[1] = 40;
    CHECK(!piggy::host::validateSampleEditorState(invalid));
    std::string encoded = piggy::host::encodeSampleEditorState(
        piggy::host::makeDefaultSampleEditorState());
    encoded.pop_back();
    CHECK(!piggy::host::decodeSampleEditorState(encoded, invalid));
}
} // namespace

int runSampleEditorStateTests()
{
    testRoundTrip();
    testValidation();
    return failures;
}
