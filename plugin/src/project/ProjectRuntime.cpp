#include "project/ProjectRuntime.hpp"

#include <filesystem>
#include <map>
#include <utility>

namespace piggy::project {
namespace {

constexpr std::uint8_t kPackageMagic[4] = {'P', 'G', 'A', '1'};
constexpr std::size_t kMaximumPackageBytes =
    static_cast<std::size_t>(1024) * 1024 * 1024;

void appendU16(std::vector<std::uint8_t>& output, std::uint16_t value)
{
    output.push_back(static_cast<std::uint8_t>(value));
    output.push_back(static_cast<std::uint8_t>(value >> 8));
}

void appendU32(std::vector<std::uint8_t>& output, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        output.push_back(static_cast<std::uint8_t>(value >> shift));
}

bool readU16(const std::vector<std::uint8_t>& input, std::size_t& offset,
             std::uint16_t& value) noexcept
{
    if (offset > input.size() || input.size() - offset < 2) return false;
    value = static_cast<std::uint16_t>(input[offset]) |
        static_cast<std::uint16_t>(input[offset + 1]) << 8;
    offset += 2;
    return true;
}

bool readU32(const std::vector<std::uint8_t>& input, std::size_t& offset,
             std::uint32_t& value) noexcept
{
    if (offset > input.size() || input.size() - offset < 4) return false;
    value = static_cast<std::uint32_t>(input[offset]) |
        static_cast<std::uint32_t>(input[offset + 1]) << 8 |
        static_cast<std::uint32_t>(input[offset + 2]) << 16 |
        static_cast<std::uint32_t>(input[offset + 3]) << 24;
    offset += 4;
    return true;
}

} // namespace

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

std::vector<std::uint8_t> encodeProjectAssetPackage(
    const ProjectRuntime& runtime)
{
    std::vector<const piggy::audio::WavSampleAsset*> assets;
    std::array<std::uint16_t, kSampleInstrumentCount> mapping{};
    std::map<const piggy::audio::WavSampleAsset*, std::uint16_t> ids;
    for (std::size_t instrument = 0;
         instrument < kSampleInstrumentCount; ++instrument) {
        const auto* asset = runtime.sampleAssets[instrument];
        if (asset == nullptr || asset->sourceBytes.empty()) continue;
        auto found = ids.find(asset);
        if (found == ids.end()) {
            const std::uint16_t id = static_cast<std::uint16_t>(
                assets.size() + 1);
            ids.emplace(asset, id);
            assets.push_back(asset);
            mapping[instrument] = id;
        } else {
            mapping[instrument] = found->second;
        }
    }

    std::size_t expected = 4 + 2 + mapping.size() * 2;
    for (const auto* asset : assets)
        expected += 4 + asset->sourceBytes.size();
    if (expected > kMaximumPackageBytes) return {};
    std::vector<std::uint8_t> output;
    output.reserve(expected);
    output.insert(output.end(), std::begin(kPackageMagic),
                  std::end(kPackageMagic));
    appendU16(output, static_cast<std::uint16_t>(assets.size()));
    for (std::uint16_t id : mapping) appendU16(output, id);
    for (const auto* asset : assets) {
        appendU32(output, static_cast<std::uint32_t>(
            asset->sourceBytes.size()));
        output.insert(output.end(), asset->sourceBytes.begin(),
                      asset->sourceBytes.end());
    }
    return output;
}

bool applyProjectAssetPackage(ProjectRuntime& runtime,
                              const std::vector<std::uint8_t>& package,
                              std::string& error)
{
    if (package.size() < 4 + 2 + kSampleInstrumentCount * 2 ||
        package.size() > kMaximumPackageBytes ||
        !std::equal(std::begin(kPackageMagic), std::end(kPackageMagic),
                    package.begin())) {
        error = "invalid project sample package";
        return false;
    }
    std::size_t offset = 4;
    std::uint16_t assetCount = 0;
    if (!readU16(package, offset, assetCount) ||
        assetCount > kSampleInstrumentCount) {
        error = "invalid project sample count";
        return false;
    }
    std::array<std::uint16_t, kSampleInstrumentCount> mapping{};
    for (std::uint16_t& id : mapping) {
        if (!readU16(package, offset, id) || id > assetCount) {
            error = "invalid project sample mapping";
            return false;
        }
    }

    std::vector<std::unique_ptr<piggy::audio::WavSampleAsset>> decoded;
    decoded.reserve(assetCount);
    for (std::uint16_t id = 0; id < assetCount; ++id) {
        std::uint32_t size = 0;
        if (!readU32(package, offset, size) || size == 0 ||
            size > 256U * 1024U * 1024U || offset > package.size() ||
            package.size() - offset < size) {
            error = "invalid embedded project sample size";
            return false;
        }
        std::vector<std::uint8_t> bytes(
            package.begin() + static_cast<std::ptrdiff_t>(offset),
            package.begin() + static_cast<std::ptrdiff_t>(offset + size));
        offset += size;
        piggy::audio::WavLoadResult loaded =
            piggy::audio::loadWavBytes(std::move(bytes), "embedded.wav");
        if (!loaded) {
            error = piggy::audio::wavLoadErrorMessage(loaded.error);
            return false;
        }
        decoded.push_back(std::make_unique<piggy::audio::WavSampleAsset>(
            std::move(loaded.asset)));
    }
    if (offset != package.size()) {
        error = "trailing project sample data";
        return false;
    }

    runtime.ownedSamples.clear();
    runtime.sampleAssets.fill(nullptr);
    runtime.samplePaths.fill({});
    runtime.sampleErrors.fill({});
    for (std::size_t instrument = 0;
         instrument < mapping.size(); ++instrument) {
        if (mapping[instrument] != 0)
            runtime.sampleAssets[instrument] =
                decoded[mapping[instrument] - 1].get();
    }
    runtime.ownedSamples = std::move(decoded);
    error.clear();
    return true;
}

} // namespace piggy::project
