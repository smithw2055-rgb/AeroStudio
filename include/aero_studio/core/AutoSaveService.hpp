#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

struct AutoSaveConfig {
    bool enabled = true;
    double intervalSeconds = 120.0;
    std::size_t maxSnapshots = 5u;
};

struct AutoSaveFramePolicy {
    bool transactionInProgress = false; // Count time, but never serialize a partial edit.
    double maxIntervalSeconds = 0.0; // Zero preserves the configured project interval.
};

struct RecoveryCandidateInfo {
    bool hasPendingRecovery = false;
    bool staleLockDetected = false;
    std::filesystem::path snapshotPath;
    std::string targetDocumentRelPath;
    std::string snapshotTimestampText;
    std::uint64_t snapshotBytes = 0u;
};

// Engine-agnostic document AutoSave & Crash Recovery service (works for XAML, Schema DOM, Graph, or Scene text).
class AutoSaveService {
public:
    using SnapshotValidatorFn = std::function<bool(std::string_view text)>;
    using SnapshotSerializerFn = std::function<std::string()>;

    void Configure(const AutoSaveConfig& cfg) noexcept;
    [[nodiscard]] const AutoSaveConfig& Config() const noexcept { return config_; }
    void SetEnabled(bool enabled) noexcept { config_.enabled = enabled; }
    void SetIntervalSeconds(double seconds) noexcept;

    RecoveryCandidateInfo BeginSession(
        const std::filesystem::path& projectRoot,
        std::string activeDocRelPath,
        std::uint64_t initialRevision,
        std::uint64_t initialCommandId,
        SnapshotValidatorFn validator = {});
    void ShutdownCleanly() noexcept;
    void SetSimulateCrashOnShutdown(bool simulate) noexcept { simulateCrashOnShutdown_ = simulate; }

    void SetActiveDocumentPath(std::string activeDocRelPath) noexcept;
    void SetActiveScenePath(std::string activeDocRelPath) noexcept { SetActiveDocumentPath(std::move(activeDocRelPath)); }
    void MarkSaved(std::uint64_t currentRevision, std::uint64_t topCommandId) noexcept;
    void MarkDirty() noexcept;
    void NotifyBranchChanged(std::uint64_t currentRevision, std::uint64_t topCommandId) noexcept;
    [[nodiscard]] bool IsDocumentDirty(std::uint64_t currentRevision, std::uint64_t topCommandId) const noexcept;
    [[nodiscard]] bool IsSceneDirty(std::uint64_t currentRevision, std::uint64_t topCommandId) const noexcept {
        return IsDocumentDirty(currentRevision, topCommandId);
    }
    [[nodiscard]] bool HasPendingAutoSave(std::uint64_t currentRevision, std::uint64_t topCommandId) const noexcept;

    bool Tick(
        double dtSeconds,
        const SnapshotSerializerFn& serializeDocFn,
        std::uint64_t currentRevision,
        std::uint64_t topCommandId,
        bool allowWrite,
        std::filesystem::path* outWrittenPath = nullptr,
        std::string* outError = nullptr,
        AutoSaveFramePolicy framePolicy = {});
    bool SaveSnapshotNow(
        std::string_view serializedDocText,
        std::uint64_t currentRevision,
        std::filesystem::path* outWrittenPath = nullptr,
        std::string* outError = nullptr);

    [[nodiscard]] const RecoveryCandidateInfo& PendingRecovery() const noexcept { return pendingRecovery_; }
    bool RecoverSnapshotText(std::string& outSnapshotText, std::string* outError = nullptr);
    void DiscardRecovery();

    [[nodiscard]] std::filesystem::path AutoSaveDir() const;
    [[nodiscard]] std::filesystem::path LockFilePath() const;
    [[nodiscard]] std::vector<std::filesystem::path> ListSnapshots() const;
    [[nodiscard]] const std::string& LastSnapshotTimestampText() const noexcept { return lastSnapshotTimestampText_; }
    [[nodiscard]] const std::filesystem::path& LastWrittenSnapshotPath() const noexcept { return lastWrittenSnapshotPath_; }

private:
    void WriteLockFile(const std::string& latestSnapshotName) const noexcept;
    void RotateSnapshots() const noexcept;
    [[nodiscard]] static std::string FormatTimestampNow();
    [[nodiscard]] static std::string ReadFileText(const std::filesystem::path& p);
    static bool WriteFileAtomic(const std::filesystem::path& target, std::string_view content, std::string* outError = nullptr);

    AutoSaveConfig config_{};
    std::filesystem::path projectRoot_;
    std::string activeDocRelPath_;
    bool sessionActive_ = false;

    std::uint64_t cleanRevision_ = 0u;
    std::uint64_t savedCommandId_ = 0u;
    std::uint64_t lastAutoSavedRevision_ = 0u;
    bool manualDirty_ = false;
    bool savedBranchInvalidated_ = false;
    bool simulateCrashOnShutdown_ = false;
    double elapsedSinceSaveSec_ = 0.0;
    std::uint64_t nextSequence_ = 1u;

    RecoveryCandidateInfo pendingRecovery_{};
    std::filesystem::path lastWrittenSnapshotPath_;
    std::string lastSnapshotTimestampText_;
};

} // namespace aero_studio
