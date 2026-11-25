#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"
#include "realscript/game/GameProductization.h"

#include <cstdio>

namespace aero_studio {

FrameProfilerAndRewind::FrameProfilerAndRewind(std::size_t maxFrames)
    : maxCapacity_(maxFrames > 8u ? maxFrames : 8u) {}

void FrameProfilerAndRewind::RecordFrameProfile(const FrameProfileSample& sample) {
    if (history_.size() >= maxCapacity_) {
        history_.erase(history_.begin());
    }
    history_.push_back(sample);
}

FrameProfileSample FrameProfilerAndRewind::LatestProfile() const noexcept {
    return history_.empty() ? FrameProfileSample{} : history_.back();
}

std::string FrameProfilerAndRewind::FormatSummaryReport() const {
    const FrameProfileSample s = LatestProfile();
    char buf[384];
    std::snprintf(
        buf, sizeof(buf),
        "Frame #%llu | Sim: %.2fms | WorldRHI: %.2fms (%u draws, %u tris) | UI: %.2fms (%zu 4KB pages) | Heaps(UI=%zu B, Sim=%zu B) | RewindRing=%zu frames",
        static_cast<unsigned long long>(s.frameNumber),
        s.cpuSimMs,
        s.cpuWorldRenderMs,
        s.rhiDrawCalls,
        s.rhiTriangles,
        s.cpuUiRenderMs,
        s.pagedRenderTreePages,
        s.uiHeapLiveBytes,
        s.simHeapLiveBytes,
        snapshots_.size());
    return std::string(buf);
}

bool FrameProfilerAndRewind::CaptureWorldSnapshot(
    const aero_engine::EngineWorld& world,
    std::uint64_t tickNumber,
    double timestampSeconds,
    std::string* outError) {
    const auto* sceneRt = world.SceneRuntime();
    if (!sceneRt) {
        if (outError) *outError = "No active SceneScriptRuntime to snapshot";
        return false;
    }

    realscript::runtime::RuntimeError err{};
    realscript::game::ScriptStatePolicy policy{};
    policy.allowStrings = true;
    policy.allowDoubles = true;

    std::vector<std::uint8_t> encoded = realscript::game::encodeSceneBinary(*sceneRt, err, policy);
    if (encoded.empty() || !err.message.empty()) {
        realscript::runtime::RuntimeError textErr{};
        std::string textSnap = realscript::game::serializeSceneText(*sceneRt, textErr, nullptr, policy);
        if (!textSnap.empty() && textErr.message.empty()) {
            if (snapshots_.size() >= maxCapacity_) {
                snapshots_.erase(snapshots_.begin());
            }
            snapshots_.push_back(TimeTravelSnapshot{tickNumber, timestampSeconds, {}, true, std::move(textSnap)});
            return true;
        }
        if (outError) {
            *outError = "RSBS snapshot encode failed: " + err.message +
                        " | SceneText fallback failed: " + textErr.message;
        }
        return false;
    }

    if (snapshots_.size() >= maxCapacity_) {
        snapshots_.erase(snapshots_.begin());
    }
    snapshots_.push_back(TimeTravelSnapshot{tickNumber, timestampSeconds, std::move(encoded), false, {}});
    return true;
}

bool FrameProfilerAndRewind::RewindWorldToSnapshotIndex(
    std::size_t snapshotIndex,
    aero_engine::EngineWorld& world,
    std::string* outError) const {
    if (snapshotIndex >= snapshots_.size()) {
        if (outError) *outError = "Snapshot index out of range";
        return false;
    }
    auto* sceneRt = world.SceneRuntime();
    if (!sceneRt) {
        if (outError) *outError = "No active SceneScriptRuntime for rewind";
        return false;
    }

    realscript::runtime::RuntimeError err{};
    realscript::game::ScriptStatePolicy policy{};
    policy.allowStrings = true;
    policy.allowDoubles = true;

    const auto& snap = snapshots_[snapshotIndex];
    const bool ok = snap.isTextFallback
        ? realscript::game::deserializeSceneText(*sceneRt, snap.sceneTextFallback, err, nullptr, policy)
        : realscript::game::decodeSceneBinary(*sceneRt, snap.rsbsBytes, err, policy);
    if (!ok) {
        if (outError) *outError = "RSBS snapshot decode failed: " + err.message;
        return false;
    }
    world.SyncFromRestoredSnapshot();
    return true;
}

} // namespace aero_studio
