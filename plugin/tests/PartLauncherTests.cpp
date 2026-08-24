#include "core/PartLauncher.hpp"

#include <iostream>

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

void testFollowMode()
{
    piggy::host::AtomicPartProgram program;
    piggy::host::PartLauncher launcher;
    piggy::host::PartLaunchConfig config;
    config.selectedPhrase = 5;
    CHECK(!launcher.processSlice(5, config, program).valid);
    const auto step = launcher.processSlice(6, config, program);
    CHECK(step.valid);
    CHECK(step.phrase == 5);
    CHECK(step.row == 1);
}

void testQuantizedPhraseLaunchAndOneShot()
{
    piggy::host::AtomicPartProgram program;
    piggy::host::PartLauncher launcher;
    piggy::host::PartLaunchConfig config;
    config.mode = piggy::host::PartLaunchMode::Phrase;
    config.gate = piggy::host::PartGateMode::OneShot;
    config.quantize = piggy::host::PartLaunchQuantize::Beat;
    launcher.requestLaunch(7, 96, config.gate);
    CHECK(!launcher.processSlice(23, config, program).valid);
    const auto first = launcher.processSlice(24, config, program);
    CHECK(first.valid && first.launched);
    CHECK(first.phrase == 7 && first.row == 0 && first.velocity == 96);
    CHECK(launcher.processSlice(30, config, program).row == 1);
    CHECK(!launcher.processSlice(120, config, program).valid);
    CHECK(!launcher.running());
}

void testChainAdvanceAndTranspose()
{
    piggy::host::PartProgram data = piggy::host::makeDefaultPartProgram();
    data.chains[3][0] = {2, -5};
    data.chains[3][1] = {9, 12};
    data.chains[3][2] = {};
    piggy::host::AtomicPartProgram program;
    program.store(data);
    piggy::host::PartLauncher launcher;
    piggy::host::PartLaunchConfig config;
    config.mode = piggy::host::PartLaunchMode::Chain;
    config.gate = piggy::host::PartGateMode::OneShot;
    config.quantize = piggy::host::PartLaunchQuantize::Slice;
    launcher.requestLaunch(3, 127, config.gate);
    auto step = launcher.processSlice(1, config, program);
    CHECK(step.valid && step.phrase == 2 && step.transpose == -5);
    step = launcher.processSlice(97, config, program);
    CHECK(step.valid && step.phrase == 9 && step.transpose == 12);
    CHECK(step.chainRow == 1 && step.row == 0);
    CHECK(!launcher.processSlice(193, config, program).valid);
}

void testGateReleaseAndLatchToggle()
{
    piggy::host::AtomicPartProgram program;
    piggy::host::PartLauncher launcher;
    piggy::host::PartLaunchConfig config;
    config.mode = piggy::host::PartLaunchMode::Phrase;
    config.gate = piggy::host::PartGateMode::Gate;
    config.quantize = piggy::host::PartLaunchQuantize::Slice;
    launcher.requestLaunch(1, 127, config.gate);
    CHECK(launcher.processSlice(0, config, program).valid);
    launcher.release(1, config.gate);
    CHECK(!launcher.running());

    config.gate = piggy::host::PartGateMode::Latch;
    launcher.requestLaunch(2, 127, config.gate);
    CHECK(launcher.processSlice(1, config, program).valid);
    launcher.requestLaunch(2, 127, config.gate);
    CHECK(!launcher.running());
}

} // namespace

int runPartLauncherTests()
{
    testFollowMode();
    testQuantizedPhraseLaunchAndOneShot();
    testChainAdvanceAndTranspose();
    testGateReleaseAndLatchToggle();
    return failures;
}
