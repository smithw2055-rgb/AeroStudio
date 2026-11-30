#pragma once

#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bridge/IRuntimeSessionBridge.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/project/ProjectManager.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

enum class ValidationSeverity : std::uint8_t {
    Info = 0,
    Warning = 1,
    Error = 2,
};

enum class ValidationCategory : std::uint8_t {
    BrokenAssetRef = 0,
    MissingScript = 1,
    BrokenEntityRef = 2,
    BrokenHierarchy = 3,
    StartupScene = 4,
    AssetParseError = 5,
    SceneSetup = 6,
};

enum class ValidationQuickFixKind : std::uint8_t {
    None = 0,
    RelinkAsset = 1,
    ClearReference = 2,
    ResetToDefault = 3,
    RemoveScript = 4,
};

struct ValidationIssue {
    std::string id;
    ValidationSeverity severity = ValidationSeverity::Error;
    ValidationCategory category = ValidationCategory::BrokenAssetRef;
    std::string sourcePath;
    bool inActiveScene = false;
    std::uint64_t entityId = 0;
    std::string entityName;
    std::string propertyPath;
    std::string brokenTarget;
    ValidationQuickFixKind quickFixKind = ValidationQuickFixKind::None;
    std::string quickFixCandidate;
    std::string message;
};

struct ValidationReport {
    std::vector<ValidationIssue> issues;
    std::size_t errorCount = 0;
    std::size_t warningCount = 0;
    std::size_t infoCount = 0;
    std::size_t scannedSceneCount = 0;
    std::size_t scannedAssetCount = 0;
    double elapsedMs = 0.0;

    [[nodiscard]] bool IsClean() const noexcept { return errorCount == 0u && warningCount == 0u; }
    [[nodiscard]] const ValidationIssue* FindById(std::string_view id) const noexcept;
};

// Engine-agnostic project validator: validates .aeroproj, XAML DOM, VisualGraphs, TimelineClips, and Schema DOM.
class ProjectValidator {
public:
    [[nodiscard]] ValidationReport Validate(
        const AssetDatabase& assetDb,
        const ProjectSettings& settings,
        const bridge::ISchemaDocumentHost* activeSchemaDoc = nullptr,
        const std::filesystem::path& activeDocPath = {},
        const bridge::IRuntimeSessionBridge* runtimeBridge = nullptr) const;
};

} // namespace aero_studio
