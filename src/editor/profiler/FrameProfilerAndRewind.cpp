#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"

#include "realscript/game/GameProductization.h"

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
        std::ceil(clamped * static_cast<double>(values.size()))) ;
    const std::size_t safeIdx = idx == 0u ? 0u : std::min(idx - 1u, values.size() - 1u);
    return values[safeIdx];
}

[[nodiscard]] std::string FormatFixed4(realscript::game::Fixed fx) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(fx.raw) / 256.0);
    return std::string(buf);
}

[[nodiscard]] std::string FormatRuntimeValueForDiff(
    const realscript::runtime::Value& val,
    const realscript::runtime::ManagedHeap* heap) {
    if (std::holds_alternative<std::monostate>(val) ||
        std::holds_alternative<realscript::runtime::NullObject>(val) ||
        std::holds_alternative<realscript::runtime::NullString>(val) ||
        std::holds_alternative<realscript::runtime::NullArray>(val)) {
        return "null";
    }
    bool b = false;
    if (val.tryGetBool(b)) return b ? "true" : "false";
    std::int64_t i64 = 0;
    if (val.tryGetInt64(i64)) return std::to_string(i64);
    if (const auto* lv = std::get_if<realscript::runtime::LongValue>(&val)) {
        return std::to_string(lv->value);
    }
    double d = 0.0;
    if (val.tryGetDouble(d)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.4f", d);
        return std::string(buf);
    }
    float f = 0.0f;
    if (val.tryGetFloat(f)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(f));
        return std::string(buf);
    }
    if (const auto* fx = std::get_if<realscript::runtime::FixedValue>(&val)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(fx->raw) / 256.0);
        return std::string(buf);
    }
    if (const auto* sp = std::get_if<std::string>(&val)) {
        return *sp;
    }
    if (const auto* sv = std::get_if<realscript::runtime::StringValue>(&val)) {
        return sv->str();
    }
    if (const auto* ref = std::get_if<realscript::runtime::ObjectRef>(&val)) {
        if (!ref->valid()) return "null";
        if (ref->kind == realscript::runtime::ObjectKind::String && heap) {
            if (const auto view = heap->stringView(*ref)) {
                return std::string(*view);
            }
        }
        return "<obj#" + std::to_string(ref->slot) + ">";
    }
    return "<value>";
}

struct DecodedEntityFlatState {
    std::uint64_t entityId = 0;
    std::string name;
    std::map<std::string, std::string> fields;
};

bool DecodeSnapshotToMap(
    const TimeTravelSnapshot& snap,
    const std::shared_ptr<const realscript::runtime::ProgramImage>& program,
    std::map<std::uint64_t, DecodedEntityFlatState>& outEntities,
    std::string& outError) {
    outEntities.clear();
    if (!program) {
        outError = "Reference EngineWorld has no compiled ProgramImage";
        return false;
    }

    realscript::game::GameApi tempApi(
        realscript::game::createIsolatedHeap(),
        std::make_shared<realscript::runtime::NativeHandleRegistry>());
    aero_engine::RegisterEngineScriptBindings(tempApi);

    realscript::game::ScriptRuntime tempRt(
        program,
        tempApi.bindings(),
        tempApi.heap(),
        tempApi.nativeHandles());
    realscript::game::SceneScriptRuntime tempScene(tempRt);

    realscript::runtime::RuntimeError err{};
    realscript::game::ScriptStatePolicy policy{};
    policy.allowStrings = true;
    policy.allowDoubles = true;

    const bool ok = snap.isTextFallback
        ? realscript::game::deserializeSceneText(tempScene, snap.sceneTextFallback, err, nullptr, policy)
        : realscript::game::decodeSceneBinary(tempScene, snap.rsbsBytes, err, policy);
    if (!ok) {
        outError = "Failed to decode snapshot (tick " + std::to_string(snap.tickNumber) + "): " + err.message;
        return false;
    }

    const auto* heapPtr = tempApi.heap().get();
    for (const auto eid : tempScene.entities()) {
        DecodedEntityFlatState state{};
        state.entityId = static_cast<std::uint64_t>(eid);
        state.name = tempScene.getEntityName(eid);
        state.fields["Entity/Name"] = state.name;
        state.fields["Entity/Active"] = tempScene.isEntityActiveSelf(eid) ? "true" : "false";
        state.fields["Entity/Parent"] = std::to_string(static_cast<std::uint64_t>(tempScene.getParent(eid)));

        const auto tf = tempScene.getLocalTransform(eid);
        state.fields["Transform/Position.X"] = FormatFixed4(tf.position.x);
        state.fields["Transform/Position.Y"] = FormatFixed4(tf.position.y);
        state.fields["Transform/Position.Z"] = FormatFixed4(tf.position.z);
        state.fields["Transform/Rotation.X"] = FormatFixed4(tf.rotation.x);
        state.fields["Transform/Rotation.Y"] = FormatFixed4(tf.rotation.y);
        state.fields["Transform/Rotation.Z"] = FormatFixed4(tf.rotation.z);
        state.fields["Transform/Rotation.W"] = FormatFixed4(tf.rotation.w);
        state.fields["Transform/Scale.X"] = FormatFixed4(tf.scale.x);
        state.fields["Transform/Scale.Y"] = FormatFixed4(tf.scale.y);
        state.fields["Transform/Scale.Z"] = FormatFixed4(tf.scale.z);

        if (const auto col2 = tempScene.getEntityCollider2D(eid)) {
            state.fields["Collider2D/Present"] = "true";
            state.fields["Collider2D/HalfExtents.X"] = FormatFixed4(col2->halfExtents.x);
            state.fields["Collider2D/HalfExtents.Y"] = FormatFixed4(col2->halfExtents.y);
            state.fields["Collider2D/IsTrigger"] = col2->isTrigger ? "true" : "false";
            state.fields["Collider2D/LayerMask"] = std::to_string(col2->layerMask);
        }
        if (const auto col3 = tempScene.getEntityCollider3D(eid)) {
            state.fields["Collider3D/Present"] = "true";
            state.fields["Collider3D/HalfExtents.X"] = FormatFixed4(col3->halfExtents.x);
            state.fields["Collider3D/HalfExtents.Y"] = FormatFixed4(col3->halfExtents.y);
            state.fields["Collider3D/HalfExtents.Z"] = FormatFixed4(col3->halfExtents.z);
            state.fields["Collider3D/IsTrigger"] = col3->isTrigger ? "true" : "false";
            state.fields["Collider3D/LayerMask"] = std::to_string(col3->layerMask);
        }

        for (const auto* compObj : tempScene.getComponents(eid)) {
            if (!compObj || !compObj->valid()) continue;
            const std::string compType = compObj->type().canonicalName();
            state.fields[compType + "/Enabled"] = tempScene.isComponentEnabled(eid, compType) ? "true" : "false";

            for (const auto& field : compObj->type().descriptor.fields) {
                if (field.synthetic || field.staticField || field.constField ||
                    (!field.name.empty() && field.name.front() == '$')) {
                    continue;
                }
                realscript::runtime::RuntimeError memberErr{};
                if (const auto valOpt = tempRt.getMember(*compObj, field.name, memberErr)) {
                    state.fields[compType + "/" + field.name] = FormatRuntimeValueForDiff(*valOpt, heapPtr);
                }
            }
        }

        outEntities[state.entityId] = std::move(state);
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
    std::vector<double> simVals;
    std::vector<double> worldVals;
    std::vector<double> uiVals;
    std::vector<double> totalVals;
    simVals.reserve(samples.size());
    worldVals.reserve(samples.size());
    uiVals.reserve(samples.size());
    totalVals.reserve(samples.size());

    double sumSim = 0.0;
    double sumWorld = 0.0;
    double sumUi = 0.0;
    double sumTotal = 0.0;
    double sumDraws = 0.0;
    double sumTris = 0.0;

    for (const auto& s : samples) {
        const double total = s.cpuSimMs + s.cpuWorldRenderMs + s.cpuUiRenderMs;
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
        stats.maxDrawCalls = std::max(stats.maxDrawCalls, s.rhiDrawCalls);
        stats.maxTriangles = std::max(stats.maxTriangles, s.rhiTriangles);

        if (total > 16.6) {
            ++stats.spikeCountOver16_6Ms;
        }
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

SnapshotDiffReport FrameProfilerAndRewind::DiffSnapshots(
    std::size_t indexA,
    std::size_t indexB,
    const aero_engine::EngineWorld& referenceWorldTemplate,
    std::string* outError) const {
    SnapshotDiffReport report{};
    report.indexA = indexA;
    report.indexB = indexB;

    if (indexA >= snapshots_.size() || indexB >= snapshots_.size()) {
        report.error = "Snapshot index out of range";
        if (outError) *outError = report.error;
        return report;
    }

    const auto* refScene = referenceWorldTemplate.SceneRuntime();
    if (!refScene) {
        report.error = "Reference EngineWorld has no active SceneScriptRuntime";
        if (outError) *outError = report.error;
        return report;
    }

    const auto program = refScene->runtime().program();
    report.tickA = snapshots_[indexA].tickNumber;
    report.tickB = snapshots_[indexB].tickNumber;

    std::map<std::uint64_t, DecodedEntityFlatState> mapA;
    std::map<std::uint64_t, DecodedEntityFlatState> mapB;
    std::string decodeErr;
    if (!DecodeSnapshotToMap(snapshots_[indexA], program, mapA, decodeErr)) {
        report.error = decodeErr;
        if (outError) *outError = decodeErr;
        return report;
    }
    if (!DecodeSnapshotToMap(snapshots_[indexB], program, mapB, decodeErr)) {
        report.error = decodeErr;
        if (outError) *outError = decodeErr;
        return report;
    }

    std::set<std::uint64_t> allIds;
    for (const auto& [id, _] : mapA) allIds.insert(id);
    for (const auto& [id, _] : mapB) allIds.insert(id);

    for (const std::uint64_t id : allIds) {
        const auto itA = mapA.find(id);
        const auto itB = mapB.find(id);

        EntityStateDiff entDiff{};
        entDiff.entityId = id;
        if (itA == mapA.end() && itB != mapB.end()) {
            entDiff.addedInB = true;
            entDiff.entityName = itB->second.name;
            for (const auto& [k, v] : itB->second.fields) {
                entDiff.changedFields.push_back(FieldDiff{k, "<absent>", v});
            }
            report.entityDiffs.push_back(std::move(entDiff));
            continue;
        }
        if (itA != mapA.end() && itB == mapB.end()) {
            entDiff.removedInB = true;
            entDiff.entityName = itA->second.name;
            for (const auto& [k, v] : itA->second.fields) {
                entDiff.changedFields.push_back(FieldDiff{k, v, "<removed>"});
            }
            report.entityDiffs.push_back(std::move(entDiff));
            continue;
        }

        const auto& stateA = itA->second;
        const auto& stateB = itB->second;
        entDiff.entityName = !stateB.name.empty() ? stateB.name : stateA.name;

        std::set<std::string> allKeys;
        for (const auto& [k, _] : stateA.fields) allKeys.insert(k);
        for (const auto& [k, _] : stateB.fields) allKeys.insert(k);

        for (const auto& key : allKeys) {
            const auto fA = stateA.fields.find(key);
            const auto fB = stateB.fields.find(key);
            const std::string valA = fA != stateA.fields.end() ? fA->second : std::string("<absent>");
            const std::string valB = fB != stateB.fields.end() ? fB->second : std::string("<absent>");
            if (valA != valB) {
                entDiff.changedFields.push_back(FieldDiff{key, valA, valB});
            }
        }

        if (!entDiff.changedFields.empty()) {
            report.entityDiffs.push_back(std::move(entDiff));
        }
    }

    report.succeeded = true;
    return report;
}

} // namespace aero_studio
