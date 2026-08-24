#pragma once

#include "core/CommandState.hpp"
#include "core/WavSample.hpp"
#include "project/ProjectSnapshot.hpp"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace piggy::project {

struct ProjectRuntime {
    std::unique_ptr<ProjectSnapshot> snapshot;
    std::array<const piggy::audio::WavSampleAsset*,
               kSampleInstrumentCount> sampleAssets{};
    std::vector<std::unique_ptr<piggy::audio::WavSampleAsset>> ownedSamples;
    std::array<std::string, kSampleInstrumentCount> samplePaths{};
    std::array<std::string, kSampleInstrumentCount> sampleErrors{};
    std::array<piggy::host::Table, kTableCount> tables{};
    std::string projectPath;
};

// Compiles all filesystem/sample data off the audio thread. Missing samples
// are recorded per instrument without rejecting the playable MIDI/project data.
std::unique_ptr<ProjectRuntime> compileProjectRuntime(
    std::unique_ptr<ProjectSnapshot> snapshot,
    const std::string& projectPath);

std::string resolveProjectSamplePath(const std::string& projectPath,
                                     const std::string& sampleName);

std::vector<std::uint8_t> encodeProjectAssetPackage(
    const ProjectRuntime& runtime);
bool applyProjectAssetPackage(ProjectRuntime& runtime,
                              const std::vector<std::uint8_t>& package,
                              std::string& error);

} // namespace piggy::project
