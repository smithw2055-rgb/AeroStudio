#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

namespace aero_studio {

namespace {

[[nodiscard]] double ComputePercentile(std::vector<double> values, double percentile) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const double clamped = std::clamp(percentile, 0.0, 1.0);
    const std::size_t idx = static_cast<std::size_t>(
        std::ceil(clamped * static_cast<double>(values.size())));
    const std::size_t safeIdx = idx == 0u ? 0u : std::min(idx - 1u, values.size() - 1u);
    return values[safeIdx];
}

struct DecodedNodeFlatState {
    std::uint64_t nodeId = 0;
    std::string name;
    std::map<std::string, std::string> fields;
};

bool DecodeSchemaTextToMap(
    std::string_view text,
    std::map<std::uint64_t, DecodedNodeFlatState>& outNodes,
    std::string& outError) {
    outNodes.clear();
    EditorTransactionBus dummyBus;
    bridge::ComponentSchemaRegistry dummyReg;
    bridge::SchemaDocumentModel model(dummyBus, dummyReg);
    if (!model.ParseFromText(text, &outError)) {
        return false;
    }
    for (const auto& nr : model.Nodes()) {
        DecodedNodeFlatState st{};
        st.nodeId = nr.meta.nodeId;
        st.name = nr.meta.name;
        st.fields["Node/Name"] = nr.meta.name;
        st.fields["Node/Active"] = nr.meta.active ? "true" : "false";
        st.fields["Node/Parent"] = std::to_string(nr.meta.parentId);
        for (const auto& [cid, fmap] : nr.cardProps) {
            for (const auto& [pk, pv] : fmap) {
                st.fields[cid + "/" + pk] = pv;
            }
        }
        outNodes[st.nodeId] = std::move(st);
    }
    return true;
}

} // namespace

FrameProfilerAndRewind::FrameProfilerAndRewind(std::size_t maxFrames)
    : maxCapacity_(maxFrames > 8u ? maxFrames : 8u) {}

void FrameProfilerAndRewind::RecordFrameProfile(const FrameProfileSample& sample) {
    if (history_.size() >= maxCapacity_) {
        history_.erase(history_.begin());
    }
    history_.push_back(sample);
}

std::vector<FrameProfileSample> FrameProfilerAndRewind::GetFrameTimeHistory(std::size_t maxCount) const {
    if (maxCount == 0u || maxCount >= history_.size()) {
        return history_;
    }
    const std::size_t startIdx = history_.size() - maxCount;
    return std::vector<FrameProfileSample>(history_.begin() + static_cast<std::ptrdiff_t>(startIdx), history_.end());
}

ProfilerStatsSummary FrameProfilerAndRewind::ComputeStatsSummary(std::size_t lastNFrames) const {
    ProfilerStatsSummary stats{};
    const auto samples = GetFrameTimeHistory(lastNFrames);
    if (samples.empty()) return stats;

    stats.sampleCount = samples.size();
    std::vector<double> simVals, worldVals, uiVals, totalVals;
    simVals.reserve(samples.size());
    worldVals.reserve(samples.size());
    uiVals.reserve(samples.size());
    totalVals.reserve(samples.size());

    double sumSim = 0.0, sumWorld = 0.0, sumUi = 0.0, sumTotal = 0.0, sumDraws = 0.0, sumTris = 0.0;
    for (const auto& s : samples) {
        const double total = s.TotalCpuMs();
        simVals.push_back(s.cpuSimMs);
        worldVals.push_back(s.cpuWorldRenderMs);
        uiVals.push_back(s.cpuUiRenderMs);
        totalVals.push_back(total);

        sumSim += s.cpuSimMs;
        sumWorld += s.cpuWorldRenderMs;
        sumUi += s.cpuUiRenderMs;
        sumTotal += total;
        sumDraws += static_cast<double>(s.rhiDrawCalls);
        sumTris += static_cast<double>(s.rhiTriangles);

        stats.maxSimMs = std::max(stats.maxSimMs, s.cpuSimMs);
        stats.maxWorldRenderMs = std::max(stats.maxWorldRenderMs, s.cpuWorldRenderMs);
        stats.maxUiRenderMs = std::max(stats.maxUiRenderMs, s.cpuUiRenderMs);
        stats.maxTotalCpuMs = std::max(stats.maxTotalCpuMs, total);
        stats.maxFrameRemainderMs = std::max(stats.maxFrameRemainderMs, s.frameRemainderMs);
        if (s.remoteHierarchyPolled) {
            ++stats.remoteHierarchyPollCount;
            if (s.remoteHierarchyFull) ++stats.remoteHierarchyFullCount;
            if (s.remoteHierarchyUnchanged) ++stats.remoteHierarchyUnchangedCount;
            stats.remoteHierarchyResponseBytes += s.remoteHierarchyResponseBytes;
            stats.maxRemoteHierarchyMs = std::max(stats.maxRemoteHierarchyMs, s.remoteHierarchyMs);
            stats.maxRemoteHierarchyRpcMs = std::max(stats.maxRemoteHierarchyRpcMs, s.remoteHierarchyRpcMs);
            stats.maxRemoteHierarchyParseMs = std::max(stats.maxRemoteHierarchyParseMs, s.remoteHierarchyParseMs);
            stats.maxRemoteHierarchyApplyMs = std::max(stats.maxRemoteHierarchyApplyMs, s.remoteHierarchyApplyMs);
        }
        if (s.remoteInspectorPolled) {
            ++stats.remoteInspectorPollCount;
            stats.maxRemoteInspectorMs = std::max(stats.maxRemoteInspectorMs, s.remoteInspectorMs);
        }
        stats.maxDrawCalls = std::max(stats.maxDrawCalls, s.rhiDrawCalls);
        stats.maxTriangles = std::max(stats.maxTriangles, s.rhiTriangles);
        if (total > 16.6) ++stats.spikeCountOver16_6Ms;
    }

    const double invN = 1.0 / static_cast<double>(samples.size());
    stats.avgSimMs = sumSim * invN;
    stats.avgWorldRenderMs = sumWorld * invN;
    stats.avgUiRenderMs = sumUi * invN;
    stats.avgTotalCpuMs = sumTotal * invN;
    stats.avgDrawCalls = sumDraws * invN;
    stats.avgTriangles = sumTris * invN;

    stats.p95SimMs = ComputePercentile(std::move(simVals), 0.95);
    stats.p95WorldRenderMs = ComputePercentile(std::move(worldVals), 0.95);
    stats.p95UiRenderMs = ComputePercentile(std::move(uiVals), 0.95);
    stats.p95TotalCpuMs = ComputePercentile(std::move(totalVals), 0.95);
    return stats;
}

FrameProfileSample FrameProfilerAndRewind::LatestProfile() const noexcept {
    return history_.empty() ? FrameProfileSample{} : history_.back();
}

std::string FrameProfilerAndRewind::FormatSummaryReport() const {
    const FrameProfileSample s = LatestProfile();
    char buf[384];
    std::snprintf(
        buf, sizeof(buf),
        "Frame #%llu | Step %.2f ms | Update %.2f | Viewports %.2f | UI %.2f | Tail %.2f",
        static_cast<unsigned long long>(s.frameNumber),
        s.TotalCpuMs(), s.cpuSimMs, s.cpuWorldRenderMs, s.cpuUiRenderMs, s.frameRemainderMs);
    return std::string(buf);
}

bool FrameProfilerAndRewind::CaptureDocumentSnapshot(
    const bridge::ISchemaDocumentHost& doc,
    std::uint64_t tickNumber,
    double timestampSeconds,
    std::string* outError) {
    std::string text = doc.SerializeToText();
    if (text.empty()) {
        if (outError) *outError = "Document serialized empty snapshot";
        return false;
    }
    if (snapshots_.size() >= maxCapacity_) {
        snapshots_.erase(snapshots_.begin());
    }
    snapshots_.push_back(TimeTravelSnapshot{tickNumber, timestampSeconds, {}, true, std::move(text)});
    return true;
}

bool FrameProfilerAndRewind::RewindDocumentToSnapshotIndex(
    std::size_t snapshotIndex,
    bridge::ISchemaDocumentHost& doc,
    std::string* outError) const {
    if (snapshotIndex >= snapshots_.size()) {
        if (outError) *outError = "Snapshot index out of range";
        return false;
    }
    const auto& snap = snapshots_[snapshotIndex];
    if (!snap.isTextFallback) {
        if (outError) *outError = "Snapshot is binary RSBS; use RewindSceneRuntimeToSnapshotIndex";
        return false;
    }
    return doc.ParseFromText(snap.sceneTextFallback, outError);
}

SnapshotDiffReport FrameProfilerAndRewind::DiffSnapshots(
    std::size_t indexA,
    std::size_t indexB,
    std::string* outError) const {
    SnapshotDiffReport report{};
    report.indexA = indexA;
    report.indexB = indexB;
    if (indexA >= snapshots_.size() || indexB >= snapshots_.size()) {
        report.error = "Snapshot index out of range";
        if (outError) *outError = report.error;
        return report;
    }
    report.tickA = snapshots_[indexA].tickNumber;
    report.tickB = snapshots_[indexB].tickNumber;

    std::map<std::uint64_t, DecodedNodeFlatState> mapA, mapB;
    std::string err;
    if (!DecodeSchemaTextToMap(snapshots_[indexA].sceneTextFallback, mapA, err) ||
        !DecodeSchemaTextToMap(snapshots_[indexB].sceneTextFallback, mapB, err)) {
        report.error = err;
        if (outError) *outError = err;
        return report;
    }

    std::set<std::uint64_t> allIds;
    for (const auto& [id, _] : mapA) allIds.insert(id);
    for (const auto& [id, _] : mapB) allIds.insert(id);

    for (const std::uint64_t id : allIds) {
        const auto itA = mapA.find(id);
        const auto itB = mapB.find(id);
        EntityStateDiff diff{};
        diff.entityId = id;
        if (itA == mapA.end() && itB != mapB.end()) {
            diff.addedInB = true;
            diff.entityName = itB->second.name;
            for (const auto& [k, v] : itB->second.fields) diff.changedFields.push_back({k, "<absent>", v});
            report.entityDiffs.push_back(std::move(diff));
            continue;
        }
        if (itA != mapA.end() && itB == mapB.end()) {
            diff.removedInB = true;
            diff.entityName = itA->second.name;
            for (const auto& [k, v] : itA->second.fields) diff.changedFields.push_back({k, v, "<removed>"});
            report.entityDiffs.push_back(std::move(diff));
            continue;
        }
        diff.entityName = !itB->second.name.empty() ? itB->second.name : itA->second.name;
        std::set<std::string> keys;
        for (const auto& [k, _] : itA->second.fields) keys.insert(k);
        for (const auto& [k, _] : itB->second.fields) keys.insert(k);
        for (const auto& k : keys) {
            const auto fa = itA->second.fields.find(k);
            const auto fb = itB->second.fields.find(k);
            const std::string va = fa != itA->second.fields.end() ? fa->second : "<absent>";
            const std::string vb = fb != itB->second.fields.end() ? fb->second : "<absent>";
            if (va != vb) diff.changedFields.push_back({k, va, vb});
        }
        if (!diff.changedFields.empty()) report.entityDiffs.push_back(std::move(diff));
    }
    report.succeeded = true;
    return report;
}

bool FrameProfilerAndRewind::CaptureSceneRuntimeSnapshot(
    const realscript::game::SceneScriptRuntime& sceneRt,
    std::uint64_t tickNumber,
    double timestampSeconds,
    std::string* outError) {
    realscript::runtime::RuntimeError err{};
    realscript::game::ScriptStatePolicy policy{};
    policy.allowStrings = true;
    policy.allowDoubles = true;
    std::vector<std::uint8_t> encoded = realscript::game::encodeSceneBinary(sceneRt, err, policy);
    if (encoded.empty() || !err.message.empty()) {
        if (outError) *outError = "RSBS snapshot encode failed: " + err.message;
        return false;
    }
    if (snapshots_.size() >= maxCapacity_) snapshots_.erase(snapshots_.begin());
    snapshots_.push_back(TimeTravelSnapshot{tickNumber, timestampSeconds, std::move(encoded), false, {}});
    return true;
}

bool FrameProfilerAndRewind::RewindSceneRuntimeToSnapshotIndex(
    std::size_t snapshotIndex,
    realscript::game::SceneScriptRuntime& sceneRt,
    std::string* outError) const {
    if (snapshotIndex >= snapshots_.size()) {
        if (outError) *outError = "Snapshot index out of range";
        return false;
    }
    realscript::runtime::RuntimeError err{};
    realscript::game::ScriptStatePolicy policy{};
    policy.allowStrings = true;
    policy.allowDoubles = true;
    const auto& snap = snapshots_[snapshotIndex];
    if (!realscript::game::decodeSceneBinary(sceneRt, snap.rsbsBytes, err, policy)) {
        if (outError) *outError = "RSBS snapshot decode failed: " + err.message;
        return false;
    }
    return true;
}

} // namespace aero_studio
