#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"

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
        if (outError) *outError = "RSBS snapshot encode failed: " + err.message;
        return false;
    }

    if (snapshots_.size() >= maxCapacity_) {
        snapshots_.erase(snapshots_.begin());
    }
    snapshots_.push_back(TimeTravelSnapshot{tickNumber, timestampSeconds, std::move(encoded)});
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

    if (!realscript::game::decodeSceneBinary(*sceneRt, snapshots_[snapshotIndex].rsbsBytes, err, policy)) {
        if (outError) *outError = "RSBS snapshot decode failed: " + err.message;
        return false;
    }
    world.SyncFromRestoredSnapshot();
    return true;
}

} // namespace aero_studio
