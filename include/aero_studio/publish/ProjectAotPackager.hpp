#pragma once

#include "aero_studio/assets/AssetDatabase.hpp"
#include "realscript/plugin/ModHost.h"
#include "realscript/text/AssetGuid.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aero_studio {

enum class AotExportPreset : std::uint8_t {
    Debug = 0,
    Profile = 1,
    ReleaseAot = 2,
};

struct AeroPakEntryMeta {
    std::string virtualPath;
    realscript::text::AssetGuid guid{};
    std::uint64_t dataOffset = 0;
    std::uint64_t dataSize = 0;
    std::uint64_t contentHash = 0;
};

// Deterministic virtual filesystem pack builder (.aeropak)
class AeroPakArchive {
public:
    static constexpr std::uint32_t kMagic = 0x4B415041u; // "APAK"
    static constexpr std::uint32_t kVersion = 1u;

    void AddEntry(
        std::string virtualPath,
        realscript::text::AssetGuid guid,
        std::vector<std::uint8_t> bytes);
    void AddTextEntry(
        std::string virtualPath,
        realscript::text::AssetGuid guid,
        std::string_view text);
    bool AddFile(
        std::string virtualPath,
        realscript::text::AssetGuid guid,
        const std::filesystem::path& diskFile,
        std::string* outError = nullptr);

    [[nodiscard]] std::size_t EntryCount() const noexcept { return entries_.size(); }
    [[nodiscard]] std::vector<std::uint8_t> SerializeToBytes() const;
    bool WriteToFile(const std::filesystem::path& pakPath, std::string* outError = nullptr) const;

private:
    struct StagedEntry {
        realscript::text::AssetGuid guid{};
        std::vector<std::uint8_t> bytes;
    };
    std::map<std::string, StagedEntry> entries_;
};

// Zero-copy deterministic reader for .aeropak archives
class AeroPakReader {
public:
    struct ByteSpan {
        const std::uint8_t* data = nullptr;
        std::size_t size = 0;

        [[nodiscard]] bool empty() const noexcept { return data == nullptr || size == 0u; }
        [[nodiscard]] std::string_view asStringView() const noexcept {
            return data ? std::string_view(reinterpret_cast<const char*>(data), size) : std::string_view{};
        }
    };

    bool OpenFile(const std::filesystem::path& pakPath, std::string* outError = nullptr);
    bool OpenBuffer(std::vector<std::uint8_t> buffer, std::string* outError = nullptr);
    void Close() noexcept;

    [[nodiscard]] bool IsOpen() const noexcept { return open_; }
    [[nodiscard]] std::size_t EntryCount() const noexcept { return entries_.size(); }
    [[nodiscard]] const std::vector<AeroPakEntryMeta>& Entries() const noexcept { return entries_; }
    [[nodiscard]] const AeroPakEntryMeta* FindMeta(std::string_view virtualPath) const noexcept;
    [[nodiscard]] const AeroPakEntryMeta* FindMetaByGuid(realscript::text::AssetGuid guid) const noexcept;

    [[nodiscard]] std::optional<ByteSpan> ReadView(std::string_view virtualPath) const noexcept;
    [[nodiscard]] std::optional<ByteSpan> ReadViewByGuid(realscript::text::AssetGuid guid) const noexcept;
    [[nodiscard]] bool VerifyIntegrity(std::string* outError = nullptr) const;

private:
    bool ParseBuffer(std::string* outError);

    bool open_ = false;
    std::vector<std::uint8_t> buffer_;
    std::vector<AeroPakEntryMeta> entries_;
    std::unordered_map<std::string, std::size_t> pathIndex_;
    std::unordered_map<realscript::text::AssetGuid, std::size_t> guidIndex_;
};

struct AotCookReport {
    bool succeeded = false;
    AotExportPreset preset = AotExportPreset::ReleaseAot;
    std::size_t reachableAssetCount = 0;
    std::size_t prunedDeadAssetCount = 0;
    std::size_t prunedMirFunctions = 0;
    std::size_t cookedShadersCount = 0;
    std::size_t pakEntryCount = 0;
    std::uint64_t aotContentHash = 0;
    std::filesystem::path generatedHeaderPath;
    std::filesystem::path generatedSourcePath;
    std::filesystem::path generatedManifestPath;
    std::filesystem::path generatedPakPath;
    std::filesystem::path generatedMainShipPath;
    std::filesystem::path generatedCmakePath;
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

struct ShipBuildOptions {
    std::filesystem::path aeroStudioSourceDir;
    std::filesystem::path aeroStudioBuildDir;
    std::filesystem::path aeroEngineBuildDir;
    std::filesystem::path realScriptBuildDir;
    std::filesystem::path realScriptGamePackBuildDir;
    std::filesystem::path aeroGui2BuildDir;
    std::filesystem::path cmakeExecutable;
    std::string buildConfig = "Release";
    bool runSmokeAfterBuild = true;
    bool runWindowedSmoke = false;
    int smokeFrames = 2;
};

struct PrebuiltPlayerExportOptions {
    std::filesystem::path prebuiltPlayerExe; // Auto-discovered from AeroEngine/build/Release/aero_player.exe if empty
    std::filesystem::path stdlibDllPath;     // Auto-discovered alongside prebuiltPlayerExe or AeroGUI2/build if empty
    std::string executableName = "AeroGame";
    bool singleFileExecutable = false;       // When true, embeds game.aeropak as trailer inside <executableName>.exe
    bool runSmokeAfterExport = true;
    bool runWindowedSmoke = false;
    int smokeFrames = 2;
    // Optional project-relative PNG key. Require an exact, opaque sibling DDS.
    std::string d3d11Bc1Terrain;
};

struct PrebuiltPlayerExportReport {
    bool succeeded = false;
    bool smokeRunSucceeded = false;
    int smokeExitCode = -1;
    std::size_t reachableAssetCount = 0u;
    std::size_t pakEntryCount = 0u;
    std::filesystem::path executablePath;
    std::filesystem::path pakPath;
    std::string smokeOutput;
    std::vector<std::string> diagnostics;
};

struct ShipBuildReport {
    bool configureSucceeded = false;
    bool buildSucceeded = false;
    bool smokeRunSucceeded = false;
    int exitCode = -1;
    std::filesystem::path executablePath;
    std::string buildLog;
    std::string smokeOutput;
    std::string error;
};

// Phase 4.3 + Phase 9.2/9.3: One-Click Reachability Cook, .aeropak VFS, Dead-Code MIR Pruning,
// Truly Buildable & Verified /GR- Shippable C++17 AOT Package & Workshop Mod Exporter
class ProjectAotPackager {
public:
    explicit ProjectAotPackager(AssetDatabase& assetDb);

    // Traverses asset dependency graph from entrySceneGuid, pruning unreferenced scenes/meshes/textures
    [[nodiscard]] std::vector<AssetRecord> ComputeReachableAssets(
        realscript::text::AssetGuid entrySceneGuid,
        std::size_t* outPrunedCount = nullptr,
        std::vector<std::string>* diagnostics = nullptr) const;

    // Mode A (Instant <2s Export, Zero C++ Compiler Required):
    // Cooks reachable assets + precompiled RealScript bytecode (.rslb) into game.aeropak
    // and bundles prebuilt aero_player.exe (+ optional single-file embedded trailer).
    PrebuiltPlayerExportReport ExportPrebuiltPlayerBundle(
        realscript::text::AssetGuid entrySceneGuid,
        const std::filesystem::path& outputDir,
        const PrebuiltPlayerExportOptions& options = {});

    // Mode B (Native C++17 /GR- AOT Release Export):
    // Cooks reachable assets into loose dir + game.aeropak, prunes unreachable MIR,
    // and emits a buildable zero-RTTI C++17 AOT standalone executable recipe!
    AotCookReport CookAndExportNativeAot(
        realscript::text::AssetGuid entrySceneGuid,
        const std::filesystem::path& outputDir,
        std::string_view programName = "AeroShippableGame",
        AotExportPreset preset = AotExportPreset::ReleaseAot,
        std::string_view d3d11Bc1Terrain = {});

    // Invokes CMake to configure, compile (/GR-), link, and optionally smoke-run an exported standalone AOT package
    static ShipBuildReport BuildShippableExecutable(
        const std::filesystem::path& exportedDir,
        const ShipBuildOptions& options = {});

    // Exports a capability-sandboxed Workshop Mod package validated via RealScript::Extensibility ModHost
    WorkshopModExportReport ExportWorkshopModBundle(
        const WorkshopModExportSpec& spec,
        const std::vector<realscript::compiler::SourceFile>& modScripts,
        const std::filesystem::path& modOutputDir) const;

private:
    AssetDatabase& assetDb_;
};

} // namespace aero_studio
