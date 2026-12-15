#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aero_studio {

struct InputActionBinding {
    std::string actionName;
    std::vector<std::string> keys;
    std::vector<std::string> mouseButtons;
    std::string axisName;
    float axisScale = 1.0f;
};

struct PhysicsLayerConfig {
    static constexpr std::size_t kMaxLayers = 16u;

    std::array<std::string, kMaxLayers> layerNames{};
    std::array<std::uint16_t, kMaxLayers> collisionMatrix{};

    PhysicsLayerConfig();

    void SetLayersCollide(std::size_t layerA, std::size_t layerB, bool collide) noexcept;
    [[nodiscard]] bool LayersCollide(std::size_t layerA, std::size_t layerB) const noexcept;
    [[nodiscard]] static constexpr std::uint32_t LayerBit(std::size_t layerIndex) noexcept {
        return layerIndex < kMaxLayers ? (1u << static_cast<std::uint32_t>(layerIndex)) : 0u;
    }
};

struct ProjectSettings {
    std::string projectName = "UntitledProject";
    std::string engineVersion = "0.2.0";
    std::string startupXamlPath;
    std::string startupScenePath;
    // Additional publish roots. Empty defaults to all .ascene files under scenes/.
    std::vector<std::string> buildRoots;
    std::string runtimeExecutable; // Optional external engine runtime host executable
    std::string runtimeArgs;       // Optional CLI args passed when launching external host
    bool useTextOfpaShards = false;
    std::string defaultRenderMode = "UI"; // "UI", "2D", or "3D"
    std::string physicsBackend2D = "Deterministic"; // "Deterministic" or "Box2D"
    std::string physicsBackend3D = "Deterministic"; // "Deterministic" or "Jolt"
    std::string audioBackend = "WASAPI";            // "WASAPI" or "Headless"
    std::uint32_t targetWidth = 1280u;
    std::uint32_t targetHeight = 720u;
    std::vector<std::string> capabilities;
    std::vector<InputActionBinding> inputActions;
    PhysicsLayerConfig physicsLayers{};

    [[nodiscard]] bool HasExternalRuntimeHost() const noexcept { return !runtimeExecutable.empty(); }
    [[nodiscard]] std::vector<std::string> InferredCapabilities() const;
    [[nodiscard]] std::vector<std::string> EffectiveCapabilities() const;
    [[nodiscard]] bool HasCapability(std::string_view token) const;
    [[nodiscard]] std::string CapabilitiesSummary() const;
    [[nodiscard]] std::string SerializeToJson() const;
    [[nodiscard]] bool ParseFromJson(std::string_view jsonText, std::string* outError = nullptr);
    [[nodiscard]] bool SaveToFile(const std::filesystem::path& path, std::string* outError = nullptr) const;
    [[nodiscard]] bool LoadFromFile(const std::filesystem::path& path, std::string* outError = nullptr);
};

enum class TemplateKind : std::uint8_t {
    Blank = 0,
    Platformer2D = 1,
    Action3D = 2,
    UiApp = 3,
    Blank3D = 4,
};

struct RecentProjectEntry {
    std::string name;
    std::filesystem::path projectDir;
    std::filesystem::path aeroProjPath;
    std::int64_t lastOpenedEpochSec = 0;
};

class ProjectHubService {
public:
    explicit ProjectHubService(std::filesystem::path hubDataDir = {});

    void SetHubDataDir(std::filesystem::path hubDataDir) { hubDataDir_ = std::move(hubDataDir); }
    [[nodiscard]] const std::filesystem::path& HubDataDir() const noexcept { return hubDataDir_; }
    [[nodiscard]] std::filesystem::path RecentProjectsFilePath() const;

    [[nodiscard]] static std::filesystem::path FindProjectManifest(const std::filesystem::path& projectDir);
    bool LoadRecentProjects();
    bool SaveRecentProjects() const;
    void RecordRecentProject(
        std::string name,
        const std::filesystem::path& projectDir,
        const std::filesystem::path& aeroProjPath = {});
    bool RemoveRecentProject(const std::filesystem::path& projectDir);
    [[nodiscard]] const std::vector<RecentProjectEntry>& RecentProjects() const noexcept { return recents_; }

    bool CreateProjectFromTemplate(
        const std::filesystem::path& destDir,
        std::string_view name,
        TemplateKind kind,
        std::filesystem::path* outAeroProjPath = nullptr,
        std::string* outError = nullptr);

private:
    std::filesystem::path hubDataDir_;
    std::vector<RecentProjectEntry> recents_;
};

enum class VcsFileStatus : std::uint8_t {
    Clean = 0,
    Modified = 1,
    Added = 2,
    Untracked = 3,
    Conflict = 4,
};

struct GitStatusReport {
    bool isGitRepo = false;
    std::map<std::string, VcsFileStatus> statusByRelativePath;
    std::string error;

    [[nodiscard]] VcsFileStatus StatusFor(std::string_view relativePath) const;
};

class GitStatusScanner {
public:
    // Pure deterministic parser for `git status --porcelain` lines (usable in offline tests)
    [[nodiscard]] static std::map<std::string, VcsFileStatus> ParsePorcelainOutput(
        std::string_view porcelainOutput,
        std::string_view relativePrefix = {});

    // Scans a project directory using `git status --porcelain` if inside a Git repo,
    // or falls back to pure-filesystem timestamp diffing against baselineTimestamps.
    [[nodiscard]] GitStatusReport ScanDirectory(
        const std::filesystem::path& projectRoot,
        const std::unordered_map<std::string, std::int64_t>* baselineTimestamps = nullptr) const;

    // Non-blocking async scan for Outliner/OFPA & Asset Browser status badges
    [[nodiscard]] std::future<GitStatusReport> ScanDirectoryAsync(
        const std::filesystem::path& projectRoot,
        std::unordered_map<std::string, std::int64_t> baselineTimestamps = {}) const;

    // Captures current file modification timestamps for pure-filesystem fallback comparisons
    [[nodiscard]] static std::unordered_map<std::string, std::int64_t> CaptureFilesystemTimestamps(
        const std::filesystem::path& projectRoot);
};

} // namespace aero_studio
