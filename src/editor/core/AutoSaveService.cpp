#include "aero_studio/core/AutoSaveService.hpp"

#include "realscript/tooling/Json.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string_view>

#ifdef _WIN32
#include <process.h>
#endif

namespace aero_studio {

namespace {

int CurrentPid() noexcept {
#ifdef _WIN32
    return _getpid();
#else
    return 0;
#endif
}

std::string ToUtf8GenericStr(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

bool IsAutoSaveSnapshotFile(const std::filesystem::path& p) {
    const std::string name = ToUtf8GenericStr(p.filename());
    return name.rfind("autosave_", 0) == 0 &&
           (p.extension() == ".autosave" || p.extension() == ".ascene" || p.extension() == ".xaml");
}

std::optional<std::uint64_t> ParseAutoSaveSequence(const std::filesystem::path& p) noexcept {
    if (!IsAutoSaveSnapshotFile(p)) return std::nullopt;
    const std::string stem = ToUtf8GenericStr(p.stem());
    constexpr std::string_view kPrefix = "autosave_";
    if (stem.rfind(kPrefix.data(), 0) != 0) return std::nullopt;
    const std::size_t sep = stem.find('_', kPrefix.size());
    const std::string_view seqPart = (sep == std::string::npos)
        ? std::string_view(stem).substr(kPrefix.size())
        : std::string_view(stem).substr(kPrefix.size(), sep - kPrefix.size());
    if (seqPart.empty()) return std::nullopt;
    std::uint64_t seq = 0u;
    for (const char ch : seqPart) {
        if (ch < '0' || ch > '9') return std::nullopt;
        const std::uint64_t digit = static_cast<std::uint64_t>(ch - '0');
        if (seq > (std::numeric_limits<std::uint64_t>::max() - digit) / 10u) {
            return std::nullopt;
        }
        seq = seq * 10u + digit;
    }
    return seq;
}

} // namespace

void AutoSaveService::Configure(const AutoSaveConfig& cfg) noexcept {
    config_.enabled = cfg.enabled;
    config_.intervalSeconds = std::max(0.1, cfg.intervalSeconds);
    config_.maxSnapshots = std::max<std::size_t>(1u, cfg.maxSnapshots);
}

void AutoSaveService::SetIntervalSeconds(double seconds) noexcept {
    config_.intervalSeconds = std::max(0.1, seconds);
}

std::filesystem::path AutoSaveService::AutoSaveDir() const {
    if (projectRoot_.empty()) return {};
    return projectRoot_ / ".aerocache" / "autosave";
}

std::filesystem::path AutoSaveService::LockFilePath() const {
    const auto dir = AutoSaveDir();
    if (dir.empty()) return {};
    return dir / "session.lock";
}

std::string AutoSaveService::FormatTimestampNow() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &tt);
#else
    localtime_r(&tt, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

std::string AutoSaveService::ReadFileText(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

bool AutoSaveService::WriteFileAtomic(const std::filesystem::path& target, std::string_view content, std::string* outError) {
    std::error_code ec;
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec) {
            if (outError) *outError = "Failed to create autosave directory: " + ec.message();
            return false;
        }
    }
    std::filesystem::path tmp = target;
    tmp += ".tmp";
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            if (outError) *outError = "Failed to open temporary autosave file: " + ToUtf8GenericStr(tmp);
            return false;
        }
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        ofs.flush();
        if (!ofs.good()) {
            ofs.close();
            std::filesystem::remove(tmp, ec);
            if (outError) *outError = "Failed writing temporary autosave file: " + ToUtf8GenericStr(tmp);
            return false;
        }
    }
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::error_code rmEc;
        std::filesystem::remove(target, rmEc);
        ec.clear();
        std::filesystem::rename(tmp, target, ec);
        if (ec) {
            std::filesystem::remove(tmp, rmEc);
            if (outError) *outError = "Failed atomic rename for autosave: " + ec.message();
            return false;
        }
    }
    return true;
}

std::vector<std::filesystem::path> AutoSaveService::ListSnapshots() const {
    std::vector<std::filesystem::path> files;
    const auto dir = AutoSaveDir();
    if (dir.empty()) return files;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return files;
    }
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file(ec) && IsAutoSaveSnapshotFile(entry.path())) {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        return ToUtf8GenericStr(a.filename()) < ToUtf8GenericStr(b.filename());
    });
    return files;
}

void AutoSaveService::WriteLockFile(const std::string& latestSnapshotName) const noexcept {
    const auto lockPath = LockFilePath();
    if (lockPath.empty()) return;
    realscript::tooling::Json::Object obj;
    obj["pid"] = realscript::tooling::Json(static_cast<std::int64_t>(CurrentPid()));
    obj["documentRelPath"] = realscript::tooling::Json(activeDocRelPath_);
    obj["sceneRelPath"] = realscript::tooling::Json(activeDocRelPath_);
    obj["timestamp"] = realscript::tooling::Json(FormatTimestampNow());
    obj["latestSnapshot"] = realscript::tooling::Json(latestSnapshotName);
    (void)WriteFileAtomic(lockPath, realscript::tooling::Json(std::move(obj)).dump(), nullptr);
}

void AutoSaveService::RotateSnapshots() const noexcept {
    const auto snaps = ListSnapshots();
    if (snaps.size() <= config_.maxSnapshots) return;
    const std::size_t toRemove = snaps.size() - config_.maxSnapshots;
    std::error_code ec;
    for (std::size_t i = 0; i < toRemove; ++i) {
        std::filesystem::remove(snaps[i], ec);
    }
}

RecoveryCandidateInfo AutoSaveService::BeginSession(
    const std::filesystem::path& projectRoot,
    std::string activeDocRelPath,
    std::uint64_t initialRevision,
    std::uint64_t initialCommandId,
    SnapshotValidatorFn validator) {
    ShutdownCleanly();

    projectRoot_ = projectRoot;
    activeDocRelPath_ = std::move(activeDocRelPath);
    cleanRevision_ = initialRevision;
    savedCommandId_ = initialCommandId;
    lastAutoSavedRevision_ = initialRevision;
    manualDirty_ = false;
    savedBranchInvalidated_ = false;
    elapsedSinceSaveSec_ = 0.0;
    lastWrittenSnapshotPath_.clear();
    lastSnapshotTimestampText_.clear();
    pendingRecovery_ = RecoveryCandidateInfo{};

    if (projectRoot_.empty()) {
        sessionActive_ = false;
        return pendingRecovery_;
    }

    const auto existingSnaps = ListSnapshots();
    std::uint64_t maxParsedSeq = 0u;
    for (const auto& snap : existingSnaps) {
        if (const auto seq = ParseAutoSaveSequence(snap); seq.has_value() && *seq > maxParsedSeq) {
            maxParsedSeq = *seq;
        }
    }
    nextSequence_ = maxParsedSeq + 1u;

    std::error_code ec;
    const auto lockPath = LockFilePath();
    const bool lockExisted = std::filesystem::exists(lockPath, ec);
    std::string lockLatestName;
    std::string lockDocRel = activeDocRelPath_;
    std::string lockTimestamp;

    if (lockExisted) {
        pendingRecovery_.staleLockDetected = true;
        const std::string rawLock = ReadFileText(lockPath);
        if (!rawLock.empty()) {
            std::string parseErr;
            if (const auto parsed = realscript::tooling::Json::parse(rawLock, parseErr);
                parsed.has_value() && parsed->isObject()) {
                if (const auto* ls = parsed->find("latestSnapshot"); ls && ls->isString()) {
                    lockLatestName = ls->stringValue();
                }
                if (const auto* dr = parsed->find("documentRelPath"); dr && dr->isString() && !dr->stringValue().empty()) {
                    lockDocRel = dr->stringValue();
                } else if (const auto* sr = parsed->find("sceneRelPath"); sr && sr->isString() && !sr->stringValue().empty()) {
                    lockDocRel = sr->stringValue();
                }
                if (const auto* ts = parsed->find("timestamp"); ts && ts->isString()) {
                    lockTimestamp = ts->stringValue();
                }
            }
        }

        std::filesystem::path candidate;
        if (!lockLatestName.empty()) {
            const auto p = AutoSaveDir() / lockLatestName;
            if (std::filesystem::exists(p, ec) && std::filesystem::is_regular_file(p, ec)) {
                candidate = p;
            }
        }
        if (candidate.empty() && !existingSnaps.empty()) {
            candidate = existingSnaps.back();
        }
        if (!candidate.empty()) {
            const std::string snapText = ReadFileText(candidate);
            const bool valid = !snapText.empty() && (!validator || validator(snapText));
            if (valid) {
                pendingRecovery_.hasPendingRecovery = true;
                pendingRecovery_.snapshotPath = candidate;
                pendingRecovery_.targetDocumentRelPath = lockDocRel;
                pendingRecovery_.snapshotTimestampText = lockTimestamp.empty() ? FormatTimestampNow() : lockTimestamp;
                const auto sz = std::filesystem::file_size(candidate, ec);
                pendingRecovery_.snapshotBytes = ec ? static_cast<std::uint64_t>(snapText.size()) : static_cast<std::uint64_t>(sz);
            }
        }
    }

    sessionActive_ = true;
    WriteLockFile(pendingRecovery_.hasPendingRecovery ? ToUtf8GenericStr(pendingRecovery_.snapshotPath.filename()) : std::string{});
    return pendingRecovery_;
}

void AutoSaveService::ShutdownCleanly() noexcept {
    if (simulateCrashOnShutdown_) {
        simulateCrashOnShutdown_ = false;
        sessionActive_ = false;
        pendingRecovery_ = RecoveryCandidateInfo{};
        return;
    }
    if (!projectRoot_.empty()) {
        std::error_code ec;
        const auto lockPath = LockFilePath();
        if (!lockPath.empty()) {
            std::filesystem::remove(lockPath, ec);
        }
        const auto dir = AutoSaveDir();
        if (!dir.empty() && std::filesystem::exists(dir, ec) && std::filesystem::is_directory(dir, ec)) {
            if (std::filesystem::is_empty(dir, ec)) {
                std::filesystem::remove(dir, ec);
            }
        }
    }
    sessionActive_ = false;
    pendingRecovery_ = RecoveryCandidateInfo{};
}

void AutoSaveService::SetActiveDocumentPath(std::string activeDocRelPath) noexcept {
    activeDocRelPath_ = std::move(activeDocRelPath);
    if (sessionActive_) {
        const std::string latestName = pendingRecovery_.hasPendingRecovery
            ? ToUtf8GenericStr(pendingRecovery_.snapshotPath.filename())
            : (lastWrittenSnapshotPath_.empty() ? std::string{} : ToUtf8GenericStr(lastWrittenSnapshotPath_.filename()));
        WriteLockFile(latestName);
    }
}

void AutoSaveService::MarkSaved(std::uint64_t currentRevision, std::uint64_t topCommandId) noexcept {
    cleanRevision_ = currentRevision;
    savedCommandId_ = topCommandId;
    lastAutoSavedRevision_ = currentRevision;
    manualDirty_ = false;
    savedBranchInvalidated_ = false;
    elapsedSinceSaveSec_ = 0.0;
}

void AutoSaveService::MarkDirty() noexcept {
    manualDirty_ = true;
}

void AutoSaveService::NotifyBranchChanged(std::uint64_t currentRevision, std::uint64_t topCommandId) noexcept {
    if (currentRevision != cleanRevision_ && topCommandId == savedCommandId_) {
        savedBranchInvalidated_ = true;
    }
}

bool AutoSaveService::IsDocumentDirty(std::uint64_t currentRevision, std::uint64_t topCommandId) const noexcept {
    if (manualDirty_) return true;
    if (currentRevision == cleanRevision_) return false;
    if (!savedBranchInvalidated_ && topCommandId == savedCommandId_) return false;
    return true;
}

bool AutoSaveService::HasPendingAutoSave(std::uint64_t currentRevision, std::uint64_t topCommandId) const noexcept {
    if (!IsDocumentDirty(currentRevision, topCommandId)) return false;
    return manualDirty_ || (currentRevision != lastAutoSavedRevision_);
}

bool AutoSaveService::Tick(
    double dtSeconds,
    const SnapshotSerializerFn& serializeDocFn,
    std::uint64_t currentRevision,
    std::uint64_t topCommandId,
    bool allowWrite,
    std::filesystem::path* outWrittenPath,
    std::string* outError,
    AutoSaveFramePolicy framePolicy) {
    if (!config_.enabled || !allowWrite || projectRoot_.empty() || !sessionActive_ || !serializeDocFn) {
        return false;
    }
    if (!HasPendingAutoSave(currentRevision, topCommandId)) {
        elapsedSinceSaveSec_ = 0.0;
        return false;
    }
    if (dtSeconds > 0.0) {
        elapsedSinceSaveSec_ += dtSeconds;
    }
    const double interval = framePolicy.maxIntervalSeconds > 0.0
        ? std::min(config_.intervalSeconds, framePolicy.maxIntervalSeconds)
        : config_.intervalSeconds;
    if (elapsedSinceSaveSec_ < interval || framePolicy.transactionInProgress) {
        return false;
    }
    return SaveSnapshotNow(serializeDocFn(), currentRevision, outWrittenPath, outError);
}

bool AutoSaveService::SaveSnapshotNow(
    std::string_view serializedDocText,
    std::uint64_t currentRevision,
    std::filesystem::path* outWrittenPath,
    std::string* outError) {
    if (projectRoot_.empty()) {
        if (outError) *outError = "No project root configured for AutoSaveService";
        return false;
    }
    const auto dir = AutoSaveDir();
    const auto epochMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    std::ostringstream fname;
    fname << "autosave_" << std::setw(6) << std::setfill('0') << nextSequence_++ << "_" << epochMs << ".autosave";
    const std::filesystem::path target = dir / fname.str();

    if (!WriteFileAtomic(target, serializedDocText, outError)) {
        return false;
    }

    lastWrittenSnapshotPath_ = target;
    lastSnapshotTimestampText_ = FormatTimestampNow();
    lastAutoSavedRevision_ = currentRevision;
    elapsedSinceSaveSec_ = 0.0;
    WriteLockFile(ToUtf8GenericStr(target.filename()));
    RotateSnapshots();

    if (outWrittenPath) {
        *outWrittenPath = target;
    }
    return true;
}

bool AutoSaveService::RecoverSnapshotText(
    std::string& outSnapshotText,
    std::string* outError) {
    outSnapshotText.clear();
    if (!pendingRecovery_.hasPendingRecovery || pendingRecovery_.snapshotPath.empty()) {
        if (outError) *outError = "No pending crash recovery snapshot available";
        return false;
    }
    std::error_code ec;
    if (!std::filesystem::exists(pendingRecovery_.snapshotPath, ec)) {
        if (outError) *outError = "Recovery snapshot file no longer exists";
        pendingRecovery_.hasPendingRecovery = false;
        return false;
    }
    outSnapshotText = ReadFileText(pendingRecovery_.snapshotPath);
    if (outSnapshotText.empty()) {
        if (outError) *outError = "Recovery snapshot file is empty";
        return false;
    }
    pendingRecovery_.hasPendingRecovery = false;
    manualDirty_ = true;
    WriteLockFile(ToUtf8GenericStr(pendingRecovery_.snapshotPath.filename()));
    return true;
}

void AutoSaveService::DiscardRecovery() {
    std::error_code ec;
    const auto snaps = ListSnapshots();
    for (const auto& s : snaps) {
        std::filesystem::remove(s, ec);
    }
    const auto dir = AutoSaveDir();
    if (!dir.empty() && std::filesystem::exists(dir, ec) && std::filesystem::is_directory(dir, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const auto ext = ToUtf8GenericStr(entry.path().extension());
            if (ext == ".ascene" || ext == ".autosave" || ext == ".tmp") {
                std::filesystem::remove(entry.path(), ec);
            }
        }
    }
    pendingRecovery_.hasPendingRecovery = false;
    pendingRecovery_.snapshotPath.clear();
    pendingRecovery_.snapshotBytes = 0u;
    lastWrittenSnapshotPath_.clear();
    if (sessionActive_) {
        WriteLockFile(std::string{});
    }
}

} // namespace aero_studio
