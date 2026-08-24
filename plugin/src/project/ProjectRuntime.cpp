#include "project/ProjectRuntime.hpp"

#include <filesystem>
#include <map>

namespace piggy::project {

std::string resolveProjectSamplePath(const std::string& projectPath,
                                     const std::string& sampleName)
{
    namespace fs = std::filesystem;
    if (sampleName.empty()) return {};
    const fs::path supplied(sampleName);
    if (supplied.is_absolute() && fs::exists(supplied))
        return supplied.string();
    const fs::path parent = fs::path(projectPath).parent_path();
    const fs::path candidates[] = {
        parent / supplied,
        parent / "samples" / supplied,
        parent / "Samples" / supplied,
        parent.parent_path() / "samples" / supplied,
        parent.parent_path() / "Samples" / supplied,
    };
    for (const fs::path& candidate : candidates)
        if (fs::exists(candidate)) return candidate.string();
    return {};
}

std::unique_ptr<ProjectRuntime> compileProjectRuntime(
    std::unique_ptr<ProjectSnapshot> snapshot,
    const std::string& projectPath)
{
    if (!snapshot) return {};
    auto runtime = std::make_unique<ProjectRuntime>();
    runtime->projectPath = projectPath;
    runtime->snapshot = std::move(snapshot);
    std::map<std::string, const piggy::audio::WavSampleAsset*, std::less<>>
        loadedPaths;

    for (std::size_t table = 0; table < kTableCount; ++table)
        for (std::size_t row = 0; row < kTableRowCount; ++row)
            for (std::size_t lane = 0; lane < kTableLaneCount; ++lane) {
                const CommandCell& source =
                    runtime->snapshot->tables[table][row].lanes[lane];
                piggy::host::CommandCell& destination =
                    runtime->tables[table][row].lanes[lane];
                destination.command = source.command.characters;
                destination.parameter = source.parameter;
            }

    for (std::size_t instrument = 0;
         instrument < kSampleInstrumentCount; ++instrument) {
        const InstrumentSnapshot& definition =
            runtime->snapshot->instruments[instrument];
        if (definition.kind != InstrumentKind::Sample ||
            definition.sample.sampleFileName.empty()) continue;
        const std::string resolved = resolveProjectSamplePath(
            projectPath, definition.sample.sampleFileName);
        if (resolved.empty()) {
            runtime->sampleErrors[instrument] = "sample not found";
            continue;
        }
        const auto existing = loadedPaths.find(resolved);
        if (existing != loadedPaths.end()) {
            runtime->samplePaths[instrument] = resolved;
            runtime->sampleAssets[instrument] = existing->second;
            continue;
        }
        piggy::audio::WavLoadResult loaded =
            piggy::audio::loadWavFile(resolved);
        if (!loaded) {
            runtime->sampleErrors[instrument] =
                piggy::audio::wavLoadErrorMessage(loaded.error);
            continue;
        }
        runtime->samplePaths[instrument] = resolved;
        auto asset = std::make_unique<piggy::audio::WavSampleAsset>(
            std::move(loaded.asset));
        runtime->sampleAssets[instrument] = asset.get();
        loadedPaths.emplace(resolved, asset.get());
        runtime->ownedSamples.push_back(std::move(asset));
    }
    return runtime;
}

} // namespace piggy::project
