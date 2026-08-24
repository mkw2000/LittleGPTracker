#pragma once

#include "project/ProjectSnapshot.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace piggy::project {

enum class ProjectLoadError : std::uint8_t {
    None = 0,
    FileOpenFailed,
    FileTooLarge,
    InvalidXml,
    MissingRoot,
    InvalidHexBuffer,
    InvalidIdentifier,
    InvalidValue,
    ValidationFailed,
    LegacyCompressedUnsupported,
};

struct ProjectLoadResult {
    std::unique_ptr<ProjectSnapshot> snapshot;
    ProjectLoadError error = ProjectLoadError::None;
    std::string detail;

    explicit operator bool() const noexcept
    {
        return snapshot != nullptr && error == ProjectLoadError::None;
    }
};

ProjectLoadResult loadProjectXml(const std::string& xml);
ProjectLoadResult loadProjectBytes(const std::vector<std::uint8_t>& bytes);
ProjectLoadResult loadProjectFile(const std::string& path);
const char* projectLoadErrorMessage(ProjectLoadError error) noexcept;

} // namespace piggy::project
