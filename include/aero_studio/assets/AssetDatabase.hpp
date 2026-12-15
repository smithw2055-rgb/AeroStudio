#pragma once

#include "realscript/text/AssetGuid.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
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
    Material = 9,    // .amat
    Sequencer = 10,  // .aseq
    Folder = 11,     // Directory (for CreateNewAsset)
    Custom = 12,     // Plugin [AssetImporter] custom asset
    Motion = 13,     // .amob / .riv (AeroMotion binary / Rive source)
    TileSet = 14,    // .atileset (2D TileSet & Terrain rules)
};

struct AssetRecord {
    realscript::text::AssetGuid guid{};
    AssetKind kind = AssetKind::Unknown;
    std::string relativePath; // Normalized forward-slash path relative to project root
    std::filesystem::path absolutePath;
    std::int64_t lastWriteTicks = 0;
    std::set<realscript::text::AssetGuid> outgoingDeps;
};

struct AssetReferenceNode {
    realscript::text::AssetGuid guid{};
    std::string relativePath;
    AssetKind kind = AssetKind::Unknown;
};

struct AssetReferenceReport {
    realscript::text::AssetGuid targetGuid{};
    std::string targetPath;
    AssetKind targetKind = AssetKind::Unknown;
    std::vector<AssetReferenceNode> outgoingDeps;
    std::vector<AssetReferenceNode> incomingReferencers;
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
    ~AssetDatabase();

    bool OpenProjectRoot(const std::filesystem::path& projectRoot, std::string* outError = nullptr);
    // Install a scan made in a separate, unwatched database without invalidating this instance.
    void AdoptPreparedWorkspace(AssetDatabase& prepared);
    std::size_t ScanWorkspace(std::vector<realscript::text::AssetGuid>* outModifiedAssets = nullptr);

    // Asset CRUD (AssetDatabase 2.0): creates GUID-stamped starter .ascene/.rs/.agraph/.aseq/.amat/.xaml/.adata or folder
    bool CreateNewAsset(
        AssetKind kind,
        std::string_view relPath,
        std::string_view templateName = {},
        realscript::text::AssetGuid* outGuid = nullptr,
        std::string* outErr = nullptr);

    // Background async OS directory watcher + .aerocache/thumbs/<guid>.rgba 64x64 thumbnail cache
    void StartBackgroundWatcher();
    void StopBackgroundWatcher() noexcept;
    [[nodiscard]] bool IsWatcherRunning() const noexcept { return watcherRunning_.load(); }
    std::vector<realscript::text::AssetGuid> ConsumeBackgroundChangedAssets();
    // Generate a deterministic kind/GUID glyph without touching the project cache.
    bool GenerateAssetThumbnailRgba(realscript::text::AssetGuid guid,
        std::uint32_t& outW, std::uint32_t& outH, std::vector<std::uint8_t>& outRgba) const;
    bool BakeAssetThumbnailToCache(realscript::text::AssetGuid guid, std::filesystem::path* outCacheFile = nullptr);
    bool LoadThumbnailRgba(
        realscript::text::AssetGuid guid,
        std::uint32_t& outW,
        std::uint32_t& outH,
        std::vector<std::uint8_t>& outRgba) const;

    // Document / Prefab Isolation Mode stack (edit nested document in isolation, then save & return to main)
    bool EnterDocumentIsolation(
        std::string currentMainDocText,
        realscript::text::AssetGuid targetGuid,
        std::string& outIsolatedDocText,
        std::string* outError = nullptr);
    bool ExitDocumentIsolation(
        std::string_view editedIsolatedDocText,
        bool saveChanges,
        std::string& outRestoredMainDocText,
        std::string* outError = nullptr);
    [[nodiscard]] bool IsInPrefabIsolation() const noexcept { return isolationActive_; }
    [[nodiscard]] realscript::text::AssetGuid IsolatedPrefabGuid() const noexcept { return isolatedPrefabGuid_; }

    // Moves/renames an asset (and its .import sidecar if binary) while preserving its 128-bit AssetGuid!
    bool MoveAsset(
        std::string_view oldRelPath,
        std::string_view newRelPath,
        std::string* outError = nullptr);
    bool UpdateAssetPathReferences(
        std::string_view oldRelPath,
        std::string_view newRelPath,
        std::vector<std::string>* outUpdatedFiles = nullptr);
    bool DuplicateAsset(
        std::string_view relPath,
        std::string* outNewRelPath = nullptr,
        std::string* outError = nullptr);
    bool DeleteAssetFile(
        std::string_view relPath,
        std::string* outError = nullptr);

    [[nodiscard]] const AssetRecord* FindByGuid(realscript::text::AssetGuid guid) const noexcept;
    [[nodiscard]] const AssetRecord* FindByRelativePath(std::string_view relPath) const noexcept;
    [[nodiscard]] std::vector<AssetRecord> AllAssets() const;
    [[nodiscard]] std::vector<AssetRecord> AssetsOfKind(AssetKind kind) const;
    [[nodiscard]] std::vector<std::string> AllFolders() const;

    // Bidirectional Reference Graph, Reference Viewer & Delete Impact Analysis
    [[nodiscard]] std::vector<realscript::text::AssetGuid> GetReferencers(realscript::text::AssetGuid targetGuid) const;
    [[nodiscard]] AssetReferenceReport GetAssetReferenceReport(realscript::text::AssetGuid guid) const;
    [[nodiscard]] DeleteImpactReport AnalyzeDeleteImpact(realscript::text::AssetGuid targetGuid) const;

    [[nodiscard]] const std::filesystem::path& ProjectRoot() const noexcept { return projectRoot_; }

    // Plugin [AssetImporter] custom extension registry
    void RegisterCustomExtension(std::string ext, std::string importerId);
    void ClearCustomExtensions();
    [[nodiscard]] bool HasCustomExtension(std::string_view ext) const;
    [[nodiscard]] std::string ImporterIdForExtension(std::string_view ext) const;
    [[nodiscard]] const std::unordered_map<std::string, std::string>& CustomExtensions() const noexcept {
        return customExtensions_;
    }

private:
    static AssetKind ClassifyExtension(std::string_view ext) noexcept;
    static bool IsTextHeaderEmbeddedKind(AssetKind kind) noexcept;

    realscript::text::AssetGuid EnsureTextAssetGuid(const std::filesystem::path& absPath, std::string_view normRelPath, AssetKind kind);
    realscript::text::AssetGuid EnsureSidecarImportGuid(const std::filesystem::path& absPath, std::string_view normRelPath, AssetKind kind);
    void ExtractDependencies(AssetRecord& record);
    void ResolvePathDependencies(
        std::unordered_map<realscript::text::AssetGuid, AssetRecord>& records,
        const std::unordered_map<std::string, realscript::text::AssetGuid>& pathToGuid);

    std::filesystem::path projectRoot_;
    std::unordered_map<realscript::text::AssetGuid, AssetRecord> byGuid_;
    std::unordered_map<std::string, realscript::text::AssetGuid> pathToGuid_;
    std::unordered_map<realscript::text::AssetGuid, std::set<realscript::text::AssetGuid>> reverseRefs_;

    // Background OS watcher & .aerocache state
    std::atomic<bool> watcherRunning_{false};
    std::thread watcherThread_;
    std::mutex watcherLifecycleMutex_;
    std::mutex watcherMutex_;
    void* watcherStopEvent_ = nullptr;
    bool watcherPendingRescan_ = false;
    std::vector<realscript::text::AssetGuid> pendingWatcherChanges_;

    // Prefab Isolation Mode snapshot
    bool isolationActive_ = false;
    realscript::text::AssetGuid isolatedPrefabGuid_{};
    std::string savedMainSceneText_;

    // Plugin [AssetImporter] custom extensions (lowercase ".ext" -> importer/plugin ID)
    std::unordered_map<std::string, std::string> customExtensions_;
};

} // namespace aero_studio
