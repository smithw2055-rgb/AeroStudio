#pragma once

#include "aero_studio/bridge/ISchemaInspector.hpp"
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

    // Studio main-thread elapsed time; includes waits, not GPU time or presents.
    double frameRemainderMs = 0.0;
    double remoteHierarchyMs = 0.0;
    double remoteHierarchyRpcMs = 0.0;
    double remoteHierarchyParseMs = 0.0;
    double remoteHierarchyApplyMs = 0.0;
    double remoteInspectorMs = 0.0;
    std::size_t remoteHierarchyResponseBytes = 0u;
    bool remoteHierarchyPolled = false;
    bool remoteHierarchyFull = false;
    bool remoteHierarchyUnchanged = false;
    bool remoteInspectorPolled = false;

    [[nodiscard]] double TotalCpuMs() const noexcept {
        return cpuSimMs + cpuWorldRenderMs + cpuUiRenderMs + frameRemainderMs;
    }
};

struct ProfilerStatsSummary {
    std::size_t sampleCount = 0;
    double avgSimMs = 0.0;
    double p95SimMs = 0.0;
    double maxSimMs = 0.0;
    double avgWorldRenderMs = 0.0;
    double p95WorldRenderMs = 0.0;
    double maxWorldRenderMs = 0.0;
    double avgUiRenderMs = 0.0;
    double p95UiRenderMs = 0.0;
    double maxUiRenderMs = 0.0;
    double avgTotalCpuMs = 0.0;
    double p95TotalCpuMs = 0.0;
    double maxTotalCpuMs = 0.0;
    std::size_t spikeCountOver16_6Ms = 0;
    double avgDrawCalls = 0.0;
    std::uint32_t maxDrawCalls = 0;
    double avgTriangles = 0.0;
    std::uint32_t maxTriangles = 0;
    double maxFrameRemainderMs = 0.0;
    std::size_t remoteHierarchyPollCount = 0u;
    std::size_t remoteHierarchyFullCount = 0u;
    std::size_t remoteHierarchyUnchangedCount = 0u;
    std::size_t remoteHierarchyResponseBytes = 0u;
    double maxRemoteHierarchyMs = 0.0;
    double maxRemoteHierarchyRpcMs = 0.0;
    double maxRemoteHierarchyParseMs = 0.0;
    double maxRemoteHierarchyApplyMs = 0.0;
    std::size_t remoteInspectorPollCount = 0u;
    double maxRemoteInspectorMs = 0.0;
};

struct FieldDiff {
    std::string path;
    std::string beforeVal;
    std::string afterVal;
};

struct EntityStateDiff {
    std::uint64_t entityId = 0;
    std::string entityName;
    bool addedInB = false;
    bool removedInB = false;
    std::vector<FieldDiff> changedFields;
};

struct SnapshotDiffReport {
    bool succeeded = false;
    std::size_t indexA = 0;
    std::size_t indexB = 0;
    std::uint64_t tickA = 0;
    std::uint64_t tickB = 0;
    std::vector<EntityStateDiff> entityDiffs;
    std::string error;
};

struct TimeTravelSnapshot {
    std::uint64_t tickNumber = 0;
    double timestampSeconds = 0.0;
    std::vector<std::uint8_t> rsbsBytes;
    bool isTextFallback = true;
    std::string sceneTextFallback;
};

// Engine-agnostic Frame Profiler Telemetry Aggregates + Document / RSBS Time-Travel Rewind & Snapshot Diff Engine.
class FrameProfilerAndRewind {
public:
    explicit FrameProfilerAndRewind(std::size_t maxFrames = 600u);

    void RecordFrameProfile(const FrameProfileSample& sample);
    [[nodiscard]] const std::vector<FrameProfileSample>& ProfileHistory() const noexcept { return history_; }
    [[nodiscard]] std::vector<FrameProfileSample> GetFrameTimeHistory(std::size_t maxCount = 0) const;
    [[nodiscard]] ProfilerStatsSummary ComputeStatsSummary(std::size_t lastNFrames = 0) const;
    [[nodiscard]] FrameProfileSample LatestProfile() const noexcept;
    [[nodiscard]] std::string FormatSummaryReport() const;

    // Captures deterministic snapshot of active SchemaDocumentHost (or external runtime state text)
    bool CaptureDocumentSnapshot(
        const bridge::ISchemaDocumentHost& doc,
        std::uint64_t tickNumber,
        double timestampSeconds,
        std::string* outError = nullptr);

    // Rewinds active SchemaDocumentHost to any recorded historical snapshot index
    bool RewindDocumentToSnapshotIndex(
        std::size_t snapshotIndex,
        bridge::ISchemaDocumentHost& doc,
        std::string* outError = nullptr) const;

    // Diffs two historical snapshots across all nodes and schema card properties
    [[nodiscard]] SnapshotDiffReport DiffSnapshots(
        std::size_t indexA,
        std::size_t indexB,
        std::string* outError = nullptr) const;

    // Optional direct RealScript SceneScriptRuntime RSBS binary snapshot & rewind
    bool CaptureSceneRuntimeSnapshot(
        const realscript::game::SceneScriptRuntime& sceneRt,
        std::uint64_t tickNumber,
        double timestampSeconds,
        std::string* outError = nullptr);
    bool RewindSceneRuntimeToSnapshotIndex(
        std::size_t snapshotIndex,
        realscript::game::SceneScriptRuntime& sceneRt,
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
