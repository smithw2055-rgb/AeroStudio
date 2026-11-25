#pragma once

#include "aero_engine/runtime/EngineWorld.hpp"
#include "realscript/game/GameplayStateCodec.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace aero_studio {

struct FrameProfileSample {
    std::uint64_t frameNumber = 0;
    double cpuSimMs = 0.0;
    double cpuWorldRenderMs = 0.0;
    double cpuUiRenderMs = 0.0;
    std::size_t uiHeapLiveBytes = 0;
    std::size_t simHeapLiveBytes = 0;
    std::size_t pagedRenderTreePages = 0;
    std::uint32_t rhiDrawCalls = 0;
    std::uint32_t rhiTriangles = 0;
};

struct TimeTravelSnapshot {
    std::uint64_t tickNumber = 0;
    double timestampSeconds = 0.0;
    std::vector<std::uint8_t> rsbsBytes; // Deterministic RealScript-GamePack RSBS binary scene snapshot
    bool isTextFallback = false;
    std::string sceneTextFallback;
};

// Phase 4.2: Built-in Frame Profiler + RSBS Deterministic Time-Travel Rewind Scrubber
class FrameProfilerAndRewind {
public:
    explicit FrameProfilerAndRewind(std::size_t maxFrames = 600u);

    void RecordFrameProfile(const FrameProfileSample& sample);
    [[nodiscard]] const std::vector<FrameProfileSample>& ProfileHistory() const noexcept { return history_; }
    [[nodiscard]] FrameProfileSample LatestProfile() const noexcept;
    [[nodiscard]] std::string FormatSummaryReport() const;

    // Captures deterministic RSBS snapshot of live EngineWorld
    bool CaptureWorldSnapshot(
        const aero_engine::EngineWorld& world,
        std::uint64_t tickNumber,
        double timestampSeconds,
        std::string* outError = nullptr);

    // Rewinds live EngineWorld to any recorded historical snapshot index!
    bool RewindWorldToSnapshotIndex(
        std::size_t snapshotIndex,
        aero_engine::EngineWorld& world,
        std::string* outError = nullptr) const;

    void ClearSnapshots() noexcept { snapshots_.clear(); }
    [[nodiscard]] std::size_t SnapshotCount() const noexcept { return snapshots_.size(); }
    [[nodiscard]] const std::vector<TimeTravelSnapshot>& Snapshots() const noexcept { return snapshots_; }

private:
    std::size_t maxCapacity_ = 600u;
    std::vector<FrameProfileSample> history_;
    std::vector<TimeTravelSnapshot> snapshots_;
};

} // namespace aero_studio
