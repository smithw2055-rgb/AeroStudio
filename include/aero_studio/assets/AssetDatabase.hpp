#pragma once

#include "aero_engine/world/SceneDocument.hpp"
#include "realscript/text/AssetGuid.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aero_studio {

enum class AssetKind : std::uint8_t {
    Unknown = 0,
    Scene = 1,       // .ascene (Scene & Prefab)
    RealScript = 2,  // .rs
    Xaml = 3,        // .xaml
    StateGraph = 4,  // .agraph
    Texture = 5,     // .png / .jpg
    MeshGltf = 6,    // .glb / .gltf
    Audio = 7,       // .wav
    Data = 8,        // .adata
};

struct AssetRecord {
    realscript::text::AssetGuid guid{};
    AssetKind kind = AssetKind::Unknown;
    std::string relativePath; // Normalized forward-slash path relative to project root
    std::filesystem::path absolutePath;
    std::int64_t lastWriteTicks = 0;
    std::set<realscript::text::AssetGuid> outgoingDeps;
};

struct DeleteImpactReport {
    realscript::text::AssetGuid targetGuid{};
    std::string targetPath;
    std::vector<std::string> referencingAssetPaths;

    [[nodiscard]] bool SafeToDelete() const noexcept { return referencingAssetPaths.empty(); }
};

class AssetDatabase {
public:
    AssetDatabase() = default;

    bool OpenProjectRoot(const std::filesystem::path& projectRoot, std::string* outError = nullptr);
    std::size_t ScanWorkspace(std::vector<realscript::text::AssetGuid>* outModifiedAssets = nullptr);

    // Moves/renames an asset (and its .import sidecar if binary) while preserving its 128-bit AssetGuid!
    bool MoveAsset(
        std::string_view oldRelPath,
        std::string_view newRelPath,
        std::string* outError = nullptr);

    [[nodiscard]] const AssetRecord* FindByGuid(realscript::text::AssetGuid guid) const noexcept;
    [[nodiscard]] const AssetRecord* FindByRelativePath(std::string_view relPath) const noexcept;
    [[nodiscard]] std::vector<AssetRecord> AllAssets() const;
    [[nodiscard]] std::vector<AssetRecord> AssetsOfKind(AssetKind kind) const;

    // Bidirectional Reference Graph & Delete Impact Analysis
    [[nodiscard]] std::vector<realscript::text::AssetGuid> GetReferencers(realscript::text::AssetGuid targetGuid) const;
    [[nodiscard]] DeleteImpactReport AnalyzeDeleteImpact(realscript::text::AssetGuid targetGuid) const;

    // Cached Prefab / SceneDocument lookup for SceneDocument::Flatten & EngineWorld
    [[nodiscard]] const aero_engine::SceneDocument* GetOrLoadSceneAsset(realscript::text::AssetGuid guid);
    void InvalidateSceneCache(realscript::text::AssetGuid guid);
    [[nodiscard]] aero_engine::PrefabResolverFn MakePrefabResolver();

    [[nodiscard]] const std::filesystem::path& ProjectRoot() const noexcept { return projectRoot_; }

private:
    static AssetKind ClassifyExtension(std::string_view ext) noexcept;
    static bool IsTextHeaderEmbeddedKind(AssetKind kind) noexcept;

    realscript::text::AssetGuid EnsureTextAssetGuid(const std::filesystem::path& absPath, std::string_view normRelPath, AssetKind kind);
    realscript::text::AssetGuid EnsureSidecarImportGuid(const std::filesystem::path& absPath, std::string_view normRelPath, AssetKind kind);
    void ExtractDependencies(AssetRecord& record);

    std::filesystem::path projectRoot_;
    std::unordered_map<realscript::text::AssetGuid, AssetRecord> byGuid_;
    std::unordered_map<std::string, realscript::text::AssetGuid> pathToGuid_;
    std::unordered_map<realscript::text::AssetGuid, std::set<realscript::text::AssetGuid>> reverseRefs_;
    std::unordered_map<realscript::text::AssetGuid, std::unique_ptr<aero_engine::SceneDocument>> sceneCache_;
};

} // namespace aero_studio
