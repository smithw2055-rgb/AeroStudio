#pragma once

#include "aero_studio/assets/AssetDatabase.hpp"
#include "realscript/plugin/ModHost.h"
#include "realscript/text/AssetGuid.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace aero_studio {

struct AotCookReport {
    bool succeeded = false;
    std::size_t reachableAssetCount = 0;
    std::size_t prunedDeadAssetCount = 0;
    std::size_t prunedMirFunctions = 0;
    std::size_t cookedShadersCount = 0;
    std::uint64_t aotContentHash = 0;
    std::filesystem::path generatedHeaderPath;
    std::filesystem::path generatedSourcePath;
    std::filesystem::path generatedManifestPath;
    std::vector<std::string> diagnostics;
};

struct WorkshopModExportSpec {
    std::string modId = "community.sample_mod";
    realscript::plugin::SemVer version{1, 0, 0};
    std::string entryModule = "Mod.Main";
    std::size_t maxHeapBytes = 4u * 1024u * 1024u;
    std::uint64_t tickInstructionBudget = 100000u;
    std::vector<std::string> grantedCapabilities;
};

struct WorkshopModExportReport {
    bool succeeded = false;
    std::filesystem::path manifestJsonPath;
    std::size_t exportedScriptCount = 0;
    realscript::plugin::ModManifest validatedManifest{};
    std::string error;
};

// Phase 4.3: One-Click Reachability Cook, Dead-Code MIR Pruning, Native C++17 AOT & Workshop Mod Exporter
class ProjectAotPackager {
public:
    explicit ProjectAotPackager(AssetDatabase& assetDb);

    // Traverses asset dependency graph from entrySceneGuid, pruning unreferenced scenes/meshes/textures
    [[nodiscard]] std::vector<AssetRecord> ComputeReachableAssets(
        realscript::text::AssetGuid entrySceneGuid,
        std::size_t* outPrunedCount = nullptr) const;

    // Cooks reachable assets, prunes unreachable MIR functions, and emits zero-RTTI C++17 AOT package
    AotCookReport CookAndExportNativeAot(
        realscript::text::AssetGuid entrySceneGuid,
        const std::filesystem::path& outputDir,
        std::string_view programName = "AeroShippableGame");

    // Exports a capability-sandboxed Workshop Mod package validated via RealScript::Extensibility ModHost
    WorkshopModExportReport ExportWorkshopModBundle(
        const WorkshopModExportSpec& spec,
        const std::vector<realscript::compiler::SourceFile>& modScripts,
        const std::filesystem::path& modOutputDir) const;

private:
    AssetDatabase& assetDb_;
};

} // namespace aero_studio
