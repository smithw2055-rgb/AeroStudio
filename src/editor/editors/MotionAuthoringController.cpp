#include "aero/motion/MotionHostBinding.hpp"
#include "aero/motion/MotionVectorHitTest.hpp"
#include "aero_studio/editors/MotionAuthoringController.hpp"

#include "aero_studio/motion/MotionLiveEditSession.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <utility>

namespace aero_studio {

namespace {

class MotionAmobSnapshotCommand final : public IEditorCommand {
public:
    MotionAmobSnapshotCommand(
        std::string description,
        std::vector<std::uint8_t> beforeBytes,
        std::vector<std::uint8_t> afterBytes,
        std::function<bool(const std::vector<std::uint8_t>&)> applyFn,
        std::string mergeKey = {},
        bool alreadyAppliedOnce = false)
        : description_(std::move(description)),
          beforeBytes_(std::move(beforeBytes)),
          afterBytes_(std::move(afterBytes)),
          applyFn_(std::move(applyFn)),
          mergeKey_(std::move(mergeKey)),
          alreadyAppliedOnce_(alreadyAppliedOnce) {}

    bool Execute() override {
        if (alreadyAppliedOnce_) {
            alreadyAppliedOnce_ = false;
            return true;
        }
        return applyFn_ ? applyFn_(afterBytes_) : false;
    }

    void Undo() override {
        if (applyFn_) {
            (void)applyFn_(beforeBytes_);
        }
    }

    [[nodiscard]] std::string Description() const override { return description_; }
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }

    bool TryMergeWith(const IEditorCommand& newerCmd) override {
        if (mergeKey_.empty()) return false;
        const auto* other = dynamic_cast<const MotionAmobSnapshotCommand*>(&newerCmd);
        if (!other || other->mergeKey_ != mergeKey_) return false;
        afterBytes_ = other->afterBytes_;
        description_ = other->description_;
        return true;
    }

private:
    std::string description_;
    std::vector<std::uint8_t> beforeBytes_;
    std::vector<std::uint8_t> afterBytes_;
    std::function<bool(const std::vector<std::uint8_t>&)> applyFn_;
    std::string mergeKey_;
    bool alreadyAppliedOnce_ = false;
};

[[nodiscard]] std::string FixedCStr(const char* buf, std::size_t cap) {
    if (!buf || cap == 0u) return {};
    std::size_t len = 0u;
    while (len < cap && buf[len] != '\0') ++len;
    return std::string(buf, len);
}

[[nodiscard]] const char* SmStateKindLabel(aero::motion::MotionSmStateKind kind) noexcept {
    using K = aero::motion::MotionSmStateKind;
    switch (kind) {
    case K::Entry:       return "Entry";
    case K::AnyState:    return "AnyState";
    case K::Exit:        return "Exit";
    case K::Clip:        return "Clip";
    case K::Blend1D:     return "Blend1D";
    case K::BlendDirect: return "BlendDirect";
    case K::Joystick2D:  return "Joystick2D";
    default:             return "State";
    }
}

[[nodiscard]] const char* SmCondOpLabel(aero::motion::MotionSmCondOp op) noexcept {
    using Op = aero::motion::MotionSmCondOp;
    switch (op) {
    case Op::Equal:          return "==";
    case Op::NotEqual:       return "!=";
    case Op::LessOrEqual:    return "<=";
    case Op::GreaterOrEqual: return ">=";
    case Op::Less:           return "<";
    case Op::Greater:        return ">";
    case Op::TriggerFired:   return "trigger";
    default:                 return "?";
    }
}

void CloneMotionViewToBuilder(
    const aero::motion::MotionDocumentView& v,
    aero::motion::MotionDocumentBuilder& out) {
    out = aero::motion::MotionDocumentBuilder{};
    auto reIntern = [&](const aero::motion::StrRef32& r) -> aero::motion::StrRef32 {
        return out.InternString(v.ResolveString(r));
    };

    out.u32Indices.assign(v.u32Indices.begin(), v.u32Indices.end());

    out.artboards.assign(v.artboards.begin(), v.artboards.end());
    for (auto& a : out.artboards) a.name = reIntern(a.name);

    out.nodes.assign(v.nodes.begin(), v.nodes.end());
    for (auto& n : out.nodes) n.name = reIntern(n.name);

    out.paths.assign(v.paths.begin(), v.paths.end());
    out.pathVertices.assign(v.pathVertices.begin(), v.pathVertices.end());
    out.skinBones.assign(v.skinBones.begin(), v.skinBones.end());
    out.clipRefs.assign(v.clipRefs.begin(), v.clipRefs.end());
    out.paints.assign(v.paints.begin(), v.paints.end());
    for (auto& p : out.paints) p.customShaderUri = reIntern(p.customShaderUri);
    out.paintStops.assign(v.paintStops.begin(), v.paintStops.end());
    out.paintTrims.assign(v.paintTrims.begin(), v.paintTrims.end());

    out.clips.assign(v.clips.begin(), v.clips.end());
    for (auto& c : out.clips) c.name = reIntern(c.name);

    out.tracks.assign(v.tracks.begin(), v.tracks.end());
    for (auto& t : out.tracks) t.targetPathOverride = reIntern(t.targetPathOverride);

    out.keyFrames.assign(v.keyFrames.begin(), v.keyFrames.end());

    out.eventKeys.assign(v.eventKeys.begin(), v.eventKeys.end());
    for (auto& e : out.eventKeys) {
        e.name = reIntern(e.name);
        e.stringArg = reIntern(e.stringArg);
    }

    out.stateMachines.assign(v.stateMachines.begin(), v.stateMachines.end());
    for (auto& sm : out.stateMachines) sm.name = reIntern(sm.name);

    out.smInputs.assign(v.smInputs.begin(), v.smInputs.end());
    for (auto& in : out.smInputs) in.name = reIntern(in.name);

    out.smLayers.assign(v.smLayers.begin(), v.smLayers.end());
    for (auto& ly : out.smLayers) ly.name = reIntern(ly.name);

    out.smStates.assign(v.smStates.begin(), v.smStates.end());
    for (auto& st : out.smStates) st.name = reIntern(st.name);

    out.smTransitions.assign(v.smTransitions.begin(), v.smTransitions.end());
    out.smConditions.assign(v.smConditions.begin(), v.smConditions.end());
    out.smBlendEntries.assign(v.smBlendEntries.begin(), v.smBlendEntries.end());

    out.meshes.assign(v.meshes.begin(), v.meshes.end());
    for (auto& m : out.meshes) m.imageAssetUri = reIntern(m.imageAssetUri);
    out.meshVertices.assign(v.meshVertices.begin(), v.meshVertices.end());
    out.meshIndices.assign(v.meshIndices.begin(), v.meshIndices.end());

    out.slots.assign(v.slots.begin(), v.slots.end());
    for (auto& s : out.slots) s.name = reIntern(s.name);

    out.colliders.assign(v.colliders.begin(), v.colliders.end());
    for (auto& c : out.colliders) c.name = reIntern(c.name);

    out.constraints.assign(v.constraints.begin(), v.constraints.end());
    out.physics.assign(v.physics.begin(), v.physics.end());
    out.listeners.assign(v.listeners.begin(), v.listeners.end());
    for (auto& l : out.listeners) l.name = reIntern(l.name);

    out.viewModels.assign(v.viewModels.begin(), v.viewModels.end());
    for (auto& vm : out.viewModels) vm.name = reIntern(vm.name);

    out.vmFields.assign(v.vmFields.begin(), v.vmFields.end());
    for (auto& f : out.vmFields) f.name = reIntern(f.name);

    out.bindings.assign(v.bindings.begin(), v.bindings.end());
    out.texts.assign(v.texts.begin(), v.texts.end());
    out.textPaths.assign(v.textPaths.begin(), v.textPaths.end());
    for (auto& text : out.texts) {
        text.text = reIntern(text.text);
        text.fontFamily = reIntern(text.fontFamily);
    }

    out.spriteFrames.assign(v.spriteFrames.begin(), v.spriteFrames.end());
    for (auto& sf : out.spriteFrames) {
        sf.textureUri = reIntern(sf.textureUri);
        sf.sliceName = reIntern(sf.sliceName);
    }

    out.clipGroups.assign(v.clipGroups.begin(), v.clipGroups.end());
    for (auto& cg : out.clipGroups) {
        cg.groupName = reIntern(cg.groupName);
    }
}

void EraseTransitionFromBuilder(aero::motion::MotionDocumentBuilder& b, std::uint32_t ownerStateGlobalIdx, std::uint32_t trGlobalIdx) {
    if (ownerStateGlobalIdx >= b.smStates.size() || trGlobalIdx >= b.smTransitions.size()) return;
    const auto tr = b.smTransitions[trGlobalIdx];
    if (tr.conditionsRange.count > 0u &&
        static_cast<std::size_t>(tr.conditionsRange.offset) + tr.conditionsRange.count <= b.smConditions.size()) {
        b.smConditions.erase(
            b.smConditions.begin() + static_cast<std::ptrdiff_t>(tr.conditionsRange.offset),
            b.smConditions.begin() + static_cast<std::ptrdiff_t>(tr.conditionsRange.offset + tr.conditionsRange.count));
        for (std::size_t ti = 0u; ti < b.smTransitions.size(); ++ti) {
            if (ti == trGlobalIdx) continue;
            if (b.smTransitions[ti].conditionsRange.count > 0u &&
                b.smTransitions[ti].conditionsRange.offset > tr.conditionsRange.offset) {
                b.smTransitions[ti].conditionsRange.offset -= tr.conditionsRange.count;
            }
        }
    }
    b.smTransitions.erase(b.smTransitions.begin() + static_cast<std::ptrdiff_t>(trGlobalIdx));
    if (b.smStates[ownerStateGlobalIdx].transitionsRange.count > 0u) {
        b.smStates[ownerStateGlobalIdx].transitionsRange.count -= 1u;
    }
    for (std::size_t si = 0u; si < b.smStates.size(); ++si) {
        if (si == ownerStateGlobalIdx) continue;
        if (b.smStates[si].transitionsRange.count > 0u &&
            b.smStates[si].transitionsRange.offset > trGlobalIdx) {
            b.smStates[si].transitionsRange.offset -= 1u;
        }
    }
}

} // namespace

MotionAuthoringController::MotionAuthoringController(EditorTransactionBus& transactionBus)
    : transactionBus_(transactionBus),
      session_(MotionEditor_CreateSession()) {}

MotionAuthoringController::~MotionAuthoringController() {
    if (session_) {
        MotionEditor_DestroySession(session_);
        session_ = nullptr;
    }
}

std::string MotionAuthoringController::NodeKindDisplayName(std::uint8_t kind) {
    switch (kind) {
    case 0u: return "Group";
    case 1u: return "Bone";
    case 2u: return "Shape";
    case 3u: return "ImageMesh";
    case 4u: return "Slot";
    case 5u: return "Hitbox";
    case 6u: return "Socket";
    case 7u: return "NestedArtboard";
    case 8u: return "UiTargetRef";
    default: return "Node";
    }
}

std::string MotionAuthoringController::PropTargetDisplayName(std::uint16_t propTarget) {
    using P = aero::motion::MotionPropTarget;
    switch (static_cast<P>(propTarget)) {
    case P::X:                  return "X";
    case P::Y:                  return "Y";
    case P::RotationRad:        return "Rotation";
    case P::ScaleX:             return "ScaleX";
    case P::ScaleY:             return "ScaleY";
    case P::SkewX:              return "SkewX";
    case P::SkewY:              return "SkewY";
    case P::Opacity:            return "Opacity";
    case P::Width:              return "Width";
    case P::Height:             return "Height";
    case P::Hidden:             return "Hidden";
    case P::BoneLength:         return "BoneLength";
    case P::FillColor:          return "FillColor";
    case P::StrokeColor:        return "StrokeColor";
    case P::StrokeWidth:        return "StrokeWidth";
    case P::PaintOpacity:       return "PaintOpacity";
    case P::TrimStart:          return "TrimStart";
    case P::TrimEnd:            return "TrimEnd";
    case P::TrimOffset:         return "TrimOffset";
    case P::CornerRadius:       return "CornerRadius";
    case P::EffectRadius:       return "EffectRadius";
    case P::EffectOpacity:      return "EffectOpacity";
    case P::CustomScalar0:      return "CustomScalar0";
    case P::CustomScalar1:      return "CustomScalar1";
    case P::CustomScalar2:      return "CustomScalar2";
    case P::CustomScalar3:      return "CustomScalar3";
    case P::BgColor:            return "BgColor";
    case P::FgColor:            return "FgColor";
    case P::BorderColor:        return "BorderColor";
    case P::Rot3DX:             return "Rot3DX";
    case P::Rot3DY:             return "Rot3DY";
    case P::Rot3DZ:             return "Rot3DZ";
    case P::Trans3DX:           return "Trans3DX";
    case P::Trans3DY:           return "Trans3DY";
    case P::Trans3DZ:           return "Trans3DZ";
    case P::StopColor:          return "StopColor";
    case P::StopOffset:         return "StopOffset";
    case P::SlotAttachment:     return "SlotAttachment";
    case P::ConstraintStrength: return "ConstraintStrength";
    case P::DynamicExprRef:     return "DynamicExprRef";
    case P::VertexX:            return "VertexX";
    case P::VertexY:            return "VertexY";
    default:                    return "Prop#" + std::to_string(propTarget);
    }
}

std::string MotionAuthoringController::ColliderRoleDisplayName(std::uint8_t role) {
    switch (role) {
    case 0u: return "Hitbox";
    case 1u: return "Hurtbox";
    case 2u: return "Trigger";
    default: return "Collider";
    }
}

std::string MotionAuthoringController::ColliderShapeDisplayName(std::uint8_t shape) {
    switch (shape) {
    case 0u: return "AABB";
    case 1u: return "OBB";
    case 2u: return "Circle";
    case 3u: return "Capsule";
    default: return "Shape";
    }
}

std::string MotionAuthoringController::CondOpDisplayName(std::uint8_t op) {
    return SmCondOpLabel(static_cast<aero::motion::MotionSmCondOp>(op));
}

void MotionAuthoringController::InvalidateCachedDocView() const noexcept {
    cachedViewRevision_ = ~0ull;
    cachedViewSchemaHash_ = 0ull;
}

void MotionAuthoringController::AutoSelectInitialNode() {
    selectedNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
    const auto nodes = GetNodes();
    if (nodes.empty()) return;
    // Prefer first visible Bone or Shape (skipping root artboard 0 if children exist)
    for (const auto& n : nodes) {
        if (n.index > 0u && !n.hidden && (n.kind == 2u || n.kind == 1u)) {
            selectedNodeIdx_ = n.index;
            return;
        }
    }
    selectedNodeIdx_ = (nodes.size() > 1u) ? 1u : 0u;
}

void MotionAuthoringController::ClampSelectionAndIndices() {
    if (!loaded_ || (!session_ && !IsAnim2d())) {
        selectedNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
        selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
        activeClipIdx_ = 0u;
        activeLocalTrackIdx_ = 0u;
        activeLayerIdx_ = 0u;
        activeIkOverrideNodes_.clear();
        return;
    }

    // Active-artboard scoped (safe for nodeCount == 0 and artboards.size() > 1)
    const auto nodes = GetNodes();
    bool clearedOverride = false;
    if (nodes.empty()) {
        selectedNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
        if (!activeIkOverrideNodes_.empty()) clearedOverride = true;
        ClearAllIkTargetOverrides();
    } else {
        if (selectedNodeIdx_ != MOTION_EDITOR_INVALID_INDEX && selectedNodeIdx_ >= nodes.size()) {
            if (IsAnim2d()) {
                selectedNodeIdx_ = 0u;
            } else {
                AutoSelectInitialNode();
            }
        }
        if (!IsAnim2d()) {
            std::vector<std::uint32_t> keptOverrides;
            keptOverrides.reserve(activeIkOverrideNodes_.size());
            for (std::uint32_t idx : activeIkOverrideNodes_) {
                if (idx < nodes.size() && IsIkTargetNode(idx)) {
                    keptOverrides.push_back(idx);
                } else {
                    (void)MotionEditor_ClearNodePositionOverride(session_, idx);
                    clearedOverride = true;
                }
            }
            activeIkOverrideNodes_ = std::move(keptOverrides);
        } else {
            activeIkOverrideNodes_.clear();
        }
    }
    if (clearedOverride && session_) {
        (void)MotionEditor_Step(session_, 0.0f);
    }

    const auto sum = GetSummary();
    if (sum.clipCount == 0u) {
        activeClipIdx_ = 0u;
        activeLocalTrackIdx_ = 0u;
    } else {
        if (activeClipIdx_ >= sum.clipCount) {
            activeClipIdx_ = sum.clipCount - 1u;
        }
        const auto tracks = GetClipTracks(activeClipIdx_);
        if (tracks.empty()) {
            activeLocalTrackIdx_ = 0u;
        } else if (activeLocalTrackIdx_ >= tracks.size()) {
            activeLocalTrackIdx_ = static_cast<std::uint32_t>(tracks.size() - 1u);
        }
    }

    if (sum.layerCount == 0u) {
        activeLayerIdx_ = 0u;
        selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    } else {
        if (activeLayerIdx_ >= sum.layerCount) {
            activeLayerIdx_ = sum.layerCount - 1u;
        }
        const auto states = GetLayerStates(activeLayerIdx_);
        if (selectedStateIdx_ != MOTION_EDITOR_INVALID_INDEX && selectedStateIdx_ >= states.size()) {
            selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
        }
    }
}

bool MotionAuthoringController::EnsureCachedDocView() const {
    if (!loaded_ || !session_) return false;
    motion_editor_summary_t sum{};
    if (MotionEditor_GetSummary(session_, &sum) != MOTION_EDITOR_OK) return false;
    if (cachedDocOwner_.Valid() &&
        cachedViewRevision_ == sum.patch_revision &&
        cachedViewSchemaHash_ == sum.schema_hash64) {
        return true;
    }

    std::vector<std::uint8_t> bytes;
    if (!ExportAmobBytes(bytes, nullptr) || bytes.empty()) return false;
    aero::motion::MotionDocumentOwner decoded{};
    if (!aero::motion::DecodeAmobOwned(bytes.data(), bytes.size(), decoded, nullptr)) {
        return false;
    }
    cachedDocOwner_ = std::move(decoded);
    cachedViewRevision_ = sum.patch_revision;
    cachedViewSchemaHash_ = sum.schema_hash64;
    return true;
}

bool MotionAuthoringController::CaptureAmobSnapshot(std::vector<std::uint8_t>& outBytes) const {
    return ExportAmobBytes(outBytes, nullptr);
}

bool MotionAuthoringController::RestoreAmobSnapshot(const std::vector<std::uint8_t>& bytes) {
    if (!session_ || bytes.empty()) return false;
    const auto beforeSum = GetSummary();
    motion_editor_result_t rc = MotionEditor_SwapAmobBytes(session_, bytes.data(), bytes.size());
    if (rc != MOTION_EDITOR_OK) {
        if (!beforeSum.isAttachedLive) {
            rc = MotionEditor_LoadAmobBytes(session_, bytes.data(), bytes.size(), ActiveArtboardIndex(), ActiveStateMachineIndex());
        }
        if (rc != MOTION_EDITOR_OK) return false;
    }
    loaded_ = true;
    InvalidateCachedDocView();
    const auto afterSum = GetSummary();
    if (!afterSum.isAttachedLive &&
        beforeSum.stateMachineCount == 0u &&
        afterSum.stateMachineCount > 0u) {
        (void)MotionEditor_SelectScope(session_, ActiveArtboardIndex(), MOTION_EDITOR_INVALID_INDEX);
        InvalidateCachedDocView();
    }
    ClampSelectionAndIndices();
    return true;
}

bool MotionAuthoringController::CommitAmobSnapshotChange(
    std::string description,
    std::vector<std::uint8_t> beforeBytes,
    std::vector<std::uint8_t> afterBytes,
    std::string mergeKey) {
    if (beforeBytes == afterBytes) return true;
    auto cmd = std::make_unique<MotionAmobSnapshotCommand>(
        std::move(description),
        std::move(beforeBytes),
        std::move(afterBytes),
        [this](const std::vector<std::uint8_t>& snap) { return RestoreAmobSnapshot(snap); },
        std::move(mergeKey),
        true /* alreadyAppliedOnce */);
    return transactionBus_.Commit(std::move(cmd));
}

bool MotionAuthoringController::CreateBlankDocument(
    std::string_view artboardName,
    float width,
    float height,
    std::string* outError) {
    if (!session_) {
        if (outError) *outError = "Motion editor session is not initialized";
        return false;
    }
    const std::string nameStr(artboardName);
    const motion_editor_result_t rc = MotionEditor_CreateBlankDocument(
        session_, nameStr.empty() ? "MainArtboard" : nameStr.c_str(), width, height);
    if (rc != MOTION_EDITOR_OK) {
        if (outError) *outError = MotionEditor_GetLastError();
        return false;
    }
    activeFormat_ = MotionDocumentFormat::Amob;
    anim2dAsset_.reset();
    loaded_ = true;
    playing_ = false;
    autoKeyEnabled_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    activeIkOverrideNodes_.clear();
    stateGraphNodePositions_.clear();
    activeFilePath_.clear();
    lastDiagnostics_.clear();
    liveDragActive_ = false;
    liveDragBeforeBytes_.clear();
    InvalidateCachedDocView();
    AutoSelectInitialNode();
    return true;
}

bool MotionAuthoringController::LoadAmobFile(
    const std::filesystem::path& path,
    std::uint32_t artboardIdx,
    std::uint32_t stateMachineIdx,
    std::string* outError) {
    if (!session_) {
        if (outError) *outError = "Motion editor session is not initialized";
        return false;
    }
    const auto pathU8 = path.generic_u8string();
    const std::string pathStr(reinterpret_cast<const char*>(pathU8.data()), pathU8.size());
    const motion_editor_result_t rc = MotionEditor_LoadAmobFile(session_, pathStr.c_str(), artboardIdx, stateMachineIdx);
    if (rc != MOTION_EDITOR_OK) {
        if (outError) *outError = MotionEditor_GetLastError();
        return false;
    }
    activeFormat_ = MotionDocumentFormat::Amob;
    anim2dAsset_.reset();
    loaded_ = true;
    playing_ = false;
    autoKeyEnabled_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    scrubPoseActive_ = false;
    scrubClipIdx_ = 0u;
    scrubTimeSec_ = 0.0f;
    activeIkOverrideNodes_.clear();
    stateGraphNodePositions_.clear();
    activeFilePath_ = path;
    lastDiagnostics_.clear();
    liveDragActive_ = false;
    liveDragBeforeBytes_.clear();
    InvalidateCachedDocView();
    AutoSelectInitialNode();
    return true;
}

bool MotionAuthoringController::LoadAmobBytes(
    const void* data,
    std::size_t byteSize,
    std::uint32_t artboardIdx,
    std::uint32_t stateMachineIdx,
    std::string* outError) {
    if (!session_) {
        if (outError) *outError = "Motion editor session is not initialized";
        return false;
    }
    const motion_editor_result_t rc = MotionEditor_LoadAmobBytes(session_, data, byteSize, artboardIdx, stateMachineIdx);
    if (rc != MOTION_EDITOR_OK) {
        if (outError) *outError = MotionEditor_GetLastError();
        return false;
    }
    activeFormat_ = MotionDocumentFormat::Amob;
    anim2dAsset_.reset();
    loaded_ = true;
    playing_ = false;
    autoKeyEnabled_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    scrubPoseActive_ = false;
    scrubClipIdx_ = 0u;
    scrubTimeSec_ = 0.0f;
    activeIkOverrideNodes_.clear();
    stateGraphNodePositions_.clear();
    lastDiagnostics_.clear();
    liveDragActive_ = false;
    liveDragBeforeBytes_.clear();
    InvalidateCachedDocView();
    AutoSelectInitialNode();
    return true;
}

bool MotionAuthoringController::ImportRiveFile(
    const std::filesystem::path& path,
    std::uint32_t artboardIdx,
    std::uint32_t stateMachineIdx,
    std::vector<MotionDiagnosticView>* outDiags,
    std::string* outError) {
    if (!session_) {
        if (outError) *outError = "Motion editor session is not initialized";
        return false;
    }
    std::vector<motion_editor_diag_t> rawDiags(128u);
    std::uint32_t diagCount = 0u;
    const auto pathU8 = path.generic_u8string();
    const std::string pathStr(reinterpret_cast<const char*>(pathU8.data()), pathU8.size());
    const motion_editor_result_t rc = MotionEditor_ImportRiveFile(
        session_,
        pathStr.c_str(),
        artboardIdx,
        stateMachineIdx,
        rawDiags.data(),
        static_cast<std::uint32_t>(rawDiags.size()),
        &diagCount);

    lastDiagnostics_.clear();
    const std::uint32_t copyN = std::min<std::uint32_t>(diagCount, static_cast<std::uint32_t>(rawDiags.size()));
    lastDiagnostics_.reserve(copyN);
    for (std::uint32_t i = 0u; i < copyN; ++i) {
        MotionDiagnosticView dv{};
        dv.severity = rawDiags[i].severity;
        dv.objectId = rawDiags[i].object_id;
        dv.typeKey = rawDiags[i].type_key;
        dv.message = FixedCStr(rawDiags[i].message, sizeof(rawDiags[i].message));
        lastDiagnostics_.push_back(std::move(dv));
    }
    if (outDiags) {
        *outDiags = lastDiagnostics_;
    }

    if (rc != MOTION_EDITOR_OK) {
        if (outError) *outError = MotionEditor_GetLastError();
        return false;
    }
    activeFormat_ = MotionDocumentFormat::Amob;
    anim2dAsset_.reset();
    loaded_ = true;
    playing_ = false;
    autoKeyEnabled_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    scrubPoseActive_ = false;
    scrubClipIdx_ = 0u;
    scrubTimeSec_ = 0.0f;
    activeIkOverrideNodes_.clear();
    stateGraphNodePositions_.clear();
    activeFilePath_ = path;
    liveDragActive_ = false;
    liveDragBeforeBytes_.clear();
    InvalidateCachedDocView();
    AutoSelectInitialNode();
    return true;
}

bool MotionAuthoringController::ImportRiveBytes(
    const void* data,
    std::size_t byteSize,
    std::uint32_t artboardIdx,
    std::uint32_t stateMachineIdx,
    std::vector<MotionDiagnosticView>* outDiags,
    std::string* outError) {
    if (!session_) {
        if (outError) *outError = "Motion editor session is not initialized";
        return false;
    }
    std::vector<motion_editor_diag_t> rawDiags(128u);
    std::uint32_t diagCount = 0u;
    const motion_editor_result_t rc = MotionEditor_ImportRiveBytes(
        session_,
        data,
        byteSize,
        artboardIdx,
        stateMachineIdx,
        rawDiags.data(),
        static_cast<std::uint32_t>(rawDiags.size()),
        &diagCount);

    lastDiagnostics_.clear();
    const std::uint32_t copyN = std::min<std::uint32_t>(diagCount, static_cast<std::uint32_t>(rawDiags.size()));
    lastDiagnostics_.reserve(copyN);
    for (std::uint32_t i = 0u; i < copyN; ++i) {
        MotionDiagnosticView dv{};
        dv.severity = rawDiags[i].severity;
        dv.objectId = rawDiags[i].object_id;
        dv.typeKey = rawDiags[i].type_key;
        dv.message = FixedCStr(rawDiags[i].message, sizeof(rawDiags[i].message));
        lastDiagnostics_.push_back(std::move(dv));
    }
    if (outDiags) {
        *outDiags = lastDiagnostics_;
    }

    if (rc != MOTION_EDITOR_OK) {
        if (outError) *outError = MotionEditor_GetLastError();
        return false;
    }
    activeFormat_ = MotionDocumentFormat::Amob;
    anim2dAsset_.reset();
    loaded_ = true;
    playing_ = false;
    autoKeyEnabled_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    scrubPoseActive_ = false;
    scrubClipIdx_ = 0u;
    scrubTimeSec_ = 0.0f;
    liveDragActive_ = false;
    liveDragBeforeBytes_.clear();
    InvalidateCachedDocView();
    AutoSelectInitialNode();
    return true;
}

bool MotionAuthoringController::ExportAmobBytes(std::vector<std::uint8_t>& outBytes, std::string* outError) const {
    outBytes.clear();
    if (IsAnim2d()) {
        if (!anim2dAsset_) {
            if (outError) *outError = "No .anim2d asset loaded";
            return false;
        }
        const std::string text = anim2dAsset_->SerializeToText();
        outBytes.assign(text.begin(), text.end());
        return true;
    }
    if (!session_ || !loaded_) {
        if (outError) *outError = "No motion document loaded";
        return false;
    }
    std::size_t reqSize = 0u;
    motion_editor_result_t rc = MotionEditor_ExportAmobBytes(session_, nullptr, 0u, &reqSize);
    if (rc != MOTION_EDITOR_OK || reqSize == 0u) {
        if (outError) *outError = MotionEditor_GetLastError();
        return false;
    }
    outBytes.resize(reqSize);
    std::size_t written = 0u;
    rc = MotionEditor_ExportAmobBytes(session_, outBytes.data(), outBytes.size(), &written);
    if (rc != MOTION_EDITOR_OK) {
        outBytes.clear();
        if (outError) *outError = MotionEditor_GetLastError();
        return false;
    }
    outBytes.resize(written);
    return true;
}

bool MotionAuthoringController::SaveAmobFile(const std::filesystem::path& path, std::string* outError) {
    if (IsAnim2d()) {
        std::filesystem::path target = path.empty() ? activeFilePath_ : path;
        if (target.empty()) {
            if (outError) *outError = "No target .anim2d path specified";
            return false;
        }
        if (target.extension() != ".anim2d") {
            target.replace_extension(".anim2d");
        }
        if (!anim2dAsset_ || !anim2dAsset_->SaveToFile(target, outError)) {
            return false;
        }
        activeFilePath_ = target;
        return true;
    }
    std::filesystem::path target = path.empty() ? activeFilePath_ : path;
    if (target.empty()) {
        if (outError) *outError = "No target .amob path specified";
        return false;
    }
    std::string ext = [&target]() {
        const auto u8 = target.extension().generic_u8string();
        return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    }();
    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (ext == ".riv") {
        target.replace_extension(".amob");
    }
    std::vector<std::uint8_t> bytes;
    if (!ExportAmobBytes(bytes, outError)) {
        return false;
    }
    std::error_code ec;
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }
    const auto targetU8 = target.generic_u8string();
    const std::string targetStr(reinterpret_cast<const char*>(targetU8.data()), targetU8.size());
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        if (outError) *outError = "Failed to open output file for write: " + targetStr;
        return false;
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out.good()) {
        if (outError) *outError = "Failed while writing .amob bytes to: " + targetStr;
        return false;
    }
    activeFilePath_ = target;
    return true;
}

bool MotionAuthoringController::AttachToVisualNode(aero::VisualWorld* world, aero::VisualNodeId motionNodeId) noexcept {
    if (!session_ || !world || !motionNodeId.IsValid()) return false;
    if (!aero::motion::AttachMotionEditorToVisualNode(session_, world, motionNodeId)) {
        return false;
    }
    loaded_ = true;
    InvalidateCachedDocView();
    return true;
}

void MotionAuthoringController::DetachLive() noexcept {
    if (!session_) return;
    aero::motion::DetachMotionEditor(session_);
    InvalidateCachedDocView();
}

void MotionAuthoringController::Unload() noexcept {
    DetachLive();
    activeFormat_ = MotionDocumentFormat::Amob;
    anim2dAsset_.reset();
    if (anim2dRuntime_ && anim2dInstance_.IsValid()) {
        anim2dRuntime_->DestroyInstanceDeferred(anim2dInstance_);
        anim2dRuntime_->FlushDeferredDestroys();
    }
    anim2dInstance_ = {};
    loaded_ = false;
    playing_ = false;
    autoKeyEnabled_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    selectedNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    scrubPoseActive_ = false;
    scrubClipIdx_ = 0u;
    scrubTimeSec_ = 0.0f;
    activeIkOverrideNodes_.clear();
    stateGraphNodePositions_.clear();
    activeFilePath_.clear();
    lastDiagnostics_.clear();
    liveDragActive_ = false;
    liveDragBeforeBytes_.clear();
    InvalidateCachedDocView();
}


namespace {
template <typename T>
std::uint32_t ScopedMotionLayer(const T& document,std::uint32_t machine,std::uint32_t local) {
    if (machine>=document.stateMachines.size()) return MOTION_EDITOR_INVALID_INDEX;
    const auto range=document.stateMachines[machine].layersRange;
    return local<range.count && range.offset+local<document.smLayers.size()
        ? range.offset+local : MOTION_EDITOR_INVALID_INDEX;
}
std::uint32_t LocalMotionClip(const aero::motion::MotionDocumentView& doc,std::uint32_t artboard,std::uint32_t global) {
    if (artboard>=doc.artboards.size()) return MOTION_EDITOR_INVALID_INDEX;
    const auto r=doc.artboards[artboard].clipsRange;
    return global>=r.offset && global-r.offset<r.count ? global-r.offset : MOTION_EDITOR_INVALID_INDEX;
}
std::string ScopedMotionInputName(const aero::motion::MotionDocumentView& doc,std::uint32_t machine,std::uint32_t local) {
    if (machine>=doc.stateMachines.size()) return {};
    const auto range=doc.stateMachines[machine].inputsRange;
    return local<range.count && range.offset+local<doc.smInputs.size()
        ? std::string(doc.ResolveString(doc.smInputs[range.offset+local].name)) : std::string{};
}
}
std::uint32_t MotionAuthoringController::ActiveArtboardIndex() const {
    std::uint32_t index=0u;
    if (!IsAnim2d() && session_) (void)MotionEditor_GetActiveScope(session_,&index,nullptr);
    return index;
}
std::uint32_t MotionAuthoringController::ActiveStateMachineIndex() const {
    std::uint32_t index=MOTION_EDITOR_INVALID_INDEX;
    if (!IsAnim2d() && session_) (void)MotionEditor_GetActiveScope(session_,nullptr,&index);
    return index;
}
std::vector<MotionArtboardView> MotionAuthoringController::GetArtboards() const {
    std::vector<MotionArtboardView> out;
    if (IsAnim2d() || !EnsureCachedDocView()) return out;
    const auto& doc=cachedDocOwner_.View();
    for (std::uint32_t i=0u;i<doc.artboards.size();++i) out.push_back({i,std::string(doc.ResolveString(doc.artboards[i].name))});
    return out;
}
std::vector<MotionStateMachineView> MotionAuthoringController::GetStateMachines() const {
    std::vector<MotionStateMachineView> out;
    if (IsAnim2d() || !EnsureCachedDocView()) return out;
    const auto& doc=cachedDocOwner_.View();
    const auto artboard=ActiveArtboardIndex();
    if (artboard>=doc.artboards.size()) return out;
    const auto range=doc.artboards[artboard].stateMachinesRange;
    for (std::uint32_t i=range.offset;i<doc.stateMachines.size() && i-range.offset<range.count;++i)
        out.push_back({i,std::string(doc.ResolveString(doc.stateMachines[i].name))});
    return out;
}
bool MotionAuthoringController::SelectArtboard(std::uint32_t artboardIndex) {
    if (!loaded_ || IsAnim2d() || liveDragActive_ || !session_) return false;
    if (artboardIndex==ActiveArtboardIndex()) return true;
    if (MotionEditor_SelectScope(session_,artboardIndex,MOTION_EDITOR_INVALID_INDEX)!=MOTION_EDITOR_OK) return false;
    playing_=false;
    ClearScrubPose();
    activeIkOverrideNodes_.clear();
    stateGraphNodePositions_.clear();
    currentTimeSec_=0.0f;
    activeClipIdx_=activeLocalTrackIdx_=activeLayerIdx_=0u;
    selectedNodeIdx_=selectedStateIdx_=MOTION_EDITOR_INVALID_INDEX;
    InvalidateCachedDocView();
    AutoSelectInitialNode();
    ClampSelectionAndIndices();
    return true;
}
bool MotionAuthoringController::SelectStateMachine(std::uint32_t machineGlobalIndex) {
    if (!loaded_ || IsAnim2d() || liveDragActive_ || !session_) return false;
    if (machineGlobalIndex==ActiveStateMachineIndex()) return true;
    if (MotionEditor_SelectScope(session_,ActiveArtboardIndex(),machineGlobalIndex)!=MOTION_EDITOR_OK) return false;
    playing_=false;
    ClearScrubPose();
    currentTimeSec_=0.0f;
    activeLayerIdx_=0u;
    selectedStateIdx_=MOTION_EDITOR_INVALID_INDEX;
    activeIkOverrideNodes_.clear();
    stateGraphNodePositions_.clear();
    InvalidateCachedDocView();
    ClampSelectionAndIndices();
    return true;
}

bool MotionAuthoringController::SelectClip(std::uint32_t clipIdx) {
    if (IsAnim2d()) return Anim2dSelectClip(clipIdx);
    if (!loaded_ || !session_) return false;
    const auto sum = GetSummary();
    if (clipIdx >= sum.clipCount) return false;
    activeClipIdx_ = clipIdx;
    activeLocalTrackIdx_ = 0u;
    currentTimeSec_ = 0.0f;
    if (sum.stateMachineCount == 0u || sum.layerCount == 0u) {
        (void)MotionEditor_PlayClip(session_, clipIdx, 0.0f);
    } else {
        (void)MotionEditor_ScrubClip(session_, clipIdx, 0.0f, nullptr, 0u, nullptr);
    }
    scrubPoseActive_ = true;
    scrubClipIdx_ = clipIdx;
    scrubTimeSec_ = 0.0f;
    return true;
}

bool MotionAuthoringController::SelectLocalTrack(std::uint32_t localTrackIdx) {
    if (!loaded_) return false;
    if (IsAnim2d()) {
        const auto tracks = Anim2dGetClipTracks(activeClipIdx_);
        if (tracks.empty()) {
            activeLocalTrackIdx_ = 0u;
            return false;
        }
        activeLocalTrackIdx_ = std::min<std::uint32_t>(localTrackIdx, static_cast<std::uint32_t>(tracks.size() - 1u));
        return true;
    }
    if (!session_) return false;
    motion_editor_clip_info_t ci{};
    if (MotionEditor_GetClipInfo(session_, activeClipIdx_, &ci) != MOTION_EDITOR_OK) return false;
    if (ci.track_count == 0u) {
        activeLocalTrackIdx_ = 0u;
        return false;
    }
    activeLocalTrackIdx_ = std::min(localTrackIdx, ci.track_count - 1u);
    return true;
}

bool MotionAuthoringController::SelectLayer(std::uint32_t layerIdx) {
    if (!loaded_ || (!session_ && !IsAnim2d())) return false;
    const auto sum = GetSummary();
    if (layerIdx >= sum.layerCount) return false;
    activeLayerIdx_ = layerIdx;
    return true;
}

bool MotionAuthoringController::SelectNode(std::uint32_t nodeLocalIdx) {
    if (!loaded_ || (!session_ && !IsAnim2d())) return false;
    if (nodeLocalIdx == MOTION_EDITOR_INVALID_INDEX) {
        selectedNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
        return true;
    }
    const auto nodes = GetNodes();
    if (nodeLocalIdx >= nodes.size()) return false;
    selectedNodeIdx_ = nodeLocalIdx;
    return true;
}

bool MotionAuthoringController::SelectState(std::uint32_t stateLocalIdx) {
    if (!loaded_ || (!session_ && !IsAnim2d())) return false;
    const auto states = GetLayerStates(activeLayerIdx_);
    if (stateLocalIdx >= states.size()) return false;
    selectedStateIdx_ = stateLocalIdx;
    const std::uint32_t resolvedClip = ResolveStatePreviewClipIndex(activeLayerIdx_, stateLocalIdx);
    if (resolvedClip != MOTION_EDITOR_INVALID_INDEX) {
        (void)SelectClip(resolvedClip);
    }
    return true;
}

std::uint32_t MotionAuthoringController::ResolveStatePreviewClipIndex(
    std::uint32_t layerIdx,
    std::uint32_t stateLocalIdx) const {
    if (IsAnim2d()) {
        if (!anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return MOTION_EDITOR_INVALID_INDEX;
        const auto& sts = anim2dAsset_->layers[layerIdx].states;
        if (stateLocalIdx >= sts.size()) return MOTION_EDITOR_INVALID_INDEX;
        return sts[stateLocalIdx].compiledClipIdx;
    }
    if (!EnsureCachedDocView()) return MOTION_EDITOR_INVALID_INDEX;
    const auto& doc = cachedDocOwner_.View();
    if (ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)==MOTION_EDITOR_INVALID_INDEX) return MOTION_EDITOR_INVALID_INDEX;
    const auto& layer = doc.smLayers[ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)];
    const auto states = doc.smStates.subspan(layer.statesRange.offset, layer.statesRange.count);
    if (stateLocalIdx >= states.size()) return MOTION_EDITOR_INVALID_INDEX;
    const auto& st = states[stateLocalIdx];
        if (st.kind == aero::motion::MotionSmStateKind::Clip) {
        return LocalMotionClip(doc,ActiveArtboardIndex(),st.clipIdx);
    }
    if (st.kind == aero::motion::MotionSmStateKind::Blend1D ||
        st.kind == aero::motion::MotionSmStateKind::BlendDirect ||
        st.kind == aero::motion::MotionSmStateKind::Joystick2D) {
        const auto entries = doc.smBlendEntries.subspan(st.blendEntriesRange.offset, st.blendEntriesRange.count);
        const std::string_view stName = doc.ResolveString(st.name);
        std::uint32_t fallbackIdx = MOTION_EDITOR_INVALID_INDEX;
        for (const auto& be : entries) {
            const auto local=LocalMotionClip(doc,ActiveArtboardIndex(),be.clipIdx);
            if (local==MOTION_EDITOR_INVALID_INDEX) continue;
            if (fallbackIdx==MOTION_EDITOR_INVALID_INDEX) fallbackIdx=local;
            const auto gClip=be.clipIdx;
            if (gClip < doc.clips.size() && !stName.empty() && doc.ResolveString(doc.clips[gClip].name) == stName) {
                return local;
            }
        }
        for (std::size_t idx = entries.size(); idx > 0u; --idx) {
            const auto& be = entries[idx - 1u];
            const auto local=LocalMotionClip(doc,ActiveArtboardIndex(),be.clipIdx);
            if (local!=MOTION_EDITOR_INVALID_INDEX) return local;
        }
        return fallbackIdx;
    }
    return MOTION_EDITOR_INVALID_INDEX;
}

void MotionAuthoringController::Play() {
    if (!loaded_) return;
    playing_ = true;
    if (IsAnim2d()) {
        if (anim2dRuntime_ && anim2dInstance_.IsValid()) (void)anim2dRuntime_->SetPaused(anim2dInstance_, false);
        return;
    }
    if (!session_) return;
    (void)MotionEditor_SetPaused(session_, false);
}

void MotionAuthoringController::Pause() {
    if (!loaded_) return;
    playing_ = false;
    if (IsAnim2d()) {
        if (anim2dRuntime_ && anim2dInstance_.IsValid()) (void)anim2dRuntime_->SetPaused(anim2dInstance_, true);
        return;
    }
    if (!session_) return;
    (void)MotionEditor_SetPaused(session_, true);
}

void MotionAuthoringController::Stop() {
    if (!loaded_) return;
    playing_ = false;
    currentTimeSec_ = 0.0f;
    if (IsAnim2d()) {
        if (anim2dRuntime_ && anim2dInstance_.IsValid()) {
            (void)anim2dRuntime_->SetPaused(anim2dInstance_, true);
            if (anim2dAsset_ && activeClipIdx_ < anim2dAsset_->clips.size()) {
                (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, activeClipIdx_, 0.0f);
                scrubPoseActive_ = true;
                scrubClipIdx_ = activeClipIdx_;
                scrubTimeSec_ = 0.0f;
            }
        }
        return;
    }
    if (!session_) return;
    (void)MotionEditor_SetPaused(session_, true);
    const auto sum = GetSummary();
    if (sum.clipCount > 0u && activeClipIdx_ < sum.clipCount) {
        (void)MotionEditor_ScrubClip(session_, activeClipIdx_, 0.0f, nullptr, 0u, nullptr);
        scrubPoseActive_ = true;
        scrubClipIdx_ = activeClipIdx_;
        scrubTimeSec_ = 0.0f;
    } else {
        scrubPoseActive_ = false;
        scrubClipIdx_ = 0u;
        scrubTimeSec_ = 0.0f;
    }
}

void MotionAuthoringController::SetSpeed(float speed) {
    speed_ = std::max(0.0f, speed);
    if (IsAnim2d()) {
        if (loaded_ && anim2dRuntime_ && anim2dInstance_.IsValid()) (void)anim2dRuntime_->SetSpeed(anim2dInstance_, speed_);
        return;
    }
    if (loaded_ && session_) {
        (void)MotionEditor_SetSpeed(session_, speed_);
    }
}

bool MotionAuthoringController::Step(float dtSec, std::vector<MotionEventKeyView>* outFiredEvents) {
    if (IsAnim2d()) return Anim2dStep(dtSec, outFiredEvents);
    if (!loaded_ || !session_) return false;
    const float clampedDt = std::max(0.0f, dtSec);
    if (MotionEditor_Step(session_, clampedDt) != MOTION_EDITOR_OK) {
        return false;
    }
    currentTimeSec_ += clampedDt * speed_;
    const auto clips = GetClips();
    const std::uint32_t evalClipIdx = scrubPoseActive_ ? scrubClipIdx_ : activeClipIdx_;
    if (evalClipIdx < clips.size() && clips[evalClipIdx].durationSec > 1e-4f) {
        const float dur = clips[evalClipIdx].durationSec;
        const std::uint8_t loopMode = clips[evalClipIdx].loopMode;
        if (loopMode == 1u) { // Loop
            currentTimeSec_ = std::fmod(currentTimeSec_, dur);
        } else if (loopMode == 2u) { // PingPong
            const float span2 = dur * 2.0f;
            float wrapped = std::fmod(currentTimeSec_, span2);
            if (wrapped < 0.0f) wrapped += span2;
            currentTimeSec_ = (wrapped <= dur) ? wrapped : (span2 - wrapped);
        } else { // OneShot
            if (currentTimeSec_ >= dur) {
                currentTimeSec_ = dur;
                if (scrubPoseActive_) {
                    playing_ = false;
                    (void)MotionEditor_SetPaused(session_, true);
                }
            }
        }
    }
    if (scrubPoseActive_) {
        scrubTimeSec_ = currentTimeSec_;
    }

    if (outFiredEvents) {
        outFiredEvents->clear();
        std::vector<motion_editor_event_key_t> evs(32u);
        std::uint32_t evCount = 0u;
        if (MotionEditor_ConsumeEvents(session_, evs.data(), static_cast<std::uint32_t>(evs.size()), &evCount) == MOTION_EDITOR_OK) {
            const std::uint32_t n = std::min<std::uint32_t>(evCount, static_cast<std::uint32_t>(evs.size()));
            outFiredEvents->reserve(n);
            for (std::uint32_t i = 0u; i < n; ++i) {
                MotionEventKeyView v{};
                v.localIndex = i;
                v.timeSec = evs[i].time_sec;
                v.eventId = evs[i].event_id;
                v.intArg = evs[i].int_arg;
                v.floatArg = evs[i].float_arg;
                v.name = FixedCStr(evs[i].name, sizeof(evs[i].name));
                v.stringArg = FixedCStr(evs[i].string_arg, sizeof(evs[i].string_arg));
                outFiredEvents->push_back(std::move(v));
            }
        }
    }
    return true;
}

bool MotionAuthoringController::ScrubActiveClip(float timeSec, std::vector<motion_editor_node_pose_t>* outPoses) {
    return ScrubClip(activeClipIdx_, timeSec, outPoses);
}

bool MotionAuthoringController::ScrubClip(
    std::uint32_t clipIdx,
    float timeSec,
    std::vector<motion_editor_node_pose_t>* outPoses) {
    if (!std::isfinite(timeSec)) return false;
    if (IsAnim2d()) {
        const bool ok = Anim2dScrubClip(clipIdx, timeSec);
        if (ok && outPoses) *outPoses = Anim2dGetEvaluatedNodes();
        return ok;
    }
    if (!loaded_ || !session_) return false;
    float clampedT = std::max(0.0f, timeSec);
    motion_editor_clip_info_t clip{};
    if (MotionEditor_GetClipInfo(session_, clipIdx, &clip) == MOTION_EDITOR_OK &&
        std::isfinite(clip.duration_sec) && clip.duration_sec >= 0.0f) {
        clampedT = std::min(clampedT, clip.duration_sec);
    }
    std::uint32_t count = 0u;
    if (outPoses) {
        const auto sum = GetSummary();
        outPoses->resize(std::max<std::uint32_t>(sum.nodeCount, 1u));
        const motion_editor_result_t rc = MotionEditor_ScrubClip(
            session_, clipIdx, clampedT, outPoses->data(), static_cast<std::uint32_t>(outPoses->size()), &count);
        if (rc != MOTION_EDITOR_OK) {
            outPoses->clear();
            return false;
        }
        outPoses->resize(std::min<std::size_t>(count, outPoses->size()));
    } else {
        if (MotionEditor_ScrubClip(session_, clipIdx, clampedT, nullptr, 0u, &count) != MOTION_EDITOR_OK) {
            return false;
        }
    }
    activeClipIdx_ = clipIdx;
    currentTimeSec_ = clampedT;
    scrubPoseActive_ = true;
    scrubClipIdx_ = clipIdx;
    scrubTimeSec_ = clampedT;
    return true;
}

bool MotionAuthoringController::SetInputFloat(std::uint32_t inputIdx, float value) {
    if (IsAnim2d()) return Anim2dSetInputFloat(inputIdx, value);
    if (!loaded_ || !session_) return false;
    scrubPoseActive_ = false;
    return MotionEditor_SetInputFloat(session_, inputIdx, value) == MOTION_EDITOR_OK;
}

bool MotionAuthoringController::SetInputFloatByName(std::string_view name, float value) {
    if (IsAnim2d()) return Anim2dSetInputFloatByName(name, value);
    if (!loaded_ || !session_ || name.empty()) return false;
    scrubPoseActive_ = false;
    const std::string nameStr(name);
    return MotionEditor_SetInputFloatByName(session_, nameStr.c_str(), value) == MOTION_EDITOR_OK;
}

bool MotionAuthoringController::FireTrigger(std::uint32_t inputIdx) {
    if (IsAnim2d()) return Anim2dFireTrigger(inputIdx);
    if (!loaded_ || !session_) return false;
    scrubPoseActive_ = false;
    return MotionEditor_FireTrigger(session_, inputIdx) == MOTION_EDITOR_OK;
}

bool MotionAuthoringController::FireTriggerByName(std::string_view name) {
    if (IsAnim2d()) return Anim2dFireTriggerByName(name);
    if (!loaded_ || !session_ || name.empty()) return false;
    scrubPoseActive_ = false;
    const std::string nameStr(name);
    return MotionEditor_FireTriggerByName(session_, nameStr.c_str()) == MOTION_EDITOR_OK;
}

bool MotionAuthoringController::ForceStateTransition(
    std::uint32_t layerIdx,
    std::uint32_t targetStateIdx,
    float overrideBlendSec) {
    if (IsAnim2d()) return Anim2dForceStateTransition(layerIdx, targetStateIdx);
    if (!loaded_ || !session_) return false;
    if (MotionEditor_ForceStateTransition(session_, layerIdx, targetStateIdx, overrideBlendSec) != MOTION_EDITOR_OK) {
        return false;
    }
    scrubPoseActive_ = false;
    const std::uint32_t resolvedClip = ResolveStatePreviewClipIndex(layerIdx, targetStateIdx);
    if (resolvedClip != MOTION_EDITOR_INVALID_INDEX) {
        activeClipIdx_ = resolvedClip;
        activeLocalTrackIdx_ = 0u;
    }
    currentTimeSec_ = 0.0f;
    return true;
}

bool MotionAuthoringController::BeginLiveDrag() {
    if (IsAnim2d()) {
        if (!loaded_ || !anim2dAsset_) return false;
        if (liveDragActive_) return true;
        anim2dLiveDragBefore_ = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>(*anim2dAsset_);
        liveDragActive_ = true;
        return true;
    }
    if (!loaded_ || !session_) return false;
    if (liveDragActive_) return true;
    liveDragBeforeBytes_.clear();
    if (!CaptureAmobSnapshot(liveDragBeforeBytes_)) return false;
    if (MotionEditor_BeginLiveDrag(session_) != MOTION_EDITOR_OK) {
        liveDragBeforeBytes_.clear();
        return false;
    }
    liveDragActive_ = true;
    return true;
}

bool MotionAuthoringController::PatchKeyframeLive(std::uint32_t keyframeGlobalIdx, const motion_editor_keyframe_t& kf) {
    if (!loaded_ || !session_) return false;
    if (MotionEditor_PatchKeyframe(session_, keyframeGlobalIdx, &kf) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    return true;
}

bool MotionAuthoringController::PatchNodeRestTransformLive(
    std::uint32_t nodeLocalIdx,
    float x,
    float y,
    float rotationRad,
    float scaleX,
    float scaleY,
    float opacity,
    bool hidden) {
    if (IsAnim2d()) {
        return Anim2dPatchNodeRestTransformLive(nodeLocalIdx, x, y, rotationRad, scaleX, scaleY, hidden);
    }
    if (!loaded_ || !session_) return false;
    if (MotionEditor_PatchNodeRestTransform(
            session_, nodeLocalIdx, x, y, rotationRad, scaleX, scaleY, opacity, hidden) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    return true;
}

bool MotionAuthoringController::EndLiveDrag(std::string description) {
    if (IsAnim2d()) {
        if (!loaded_ || !anim2dAsset_ || !liveDragActive_) return false;
        liveDragActive_ = false;
        auto before = std::move(anim2dLiveDragBefore_);
        anim2dLiveDragBefore_.reset();
        auto copy = *anim2dAsset_;
        return Anim2dCommitAsset(std::move(description), std::move(copy), std::move(before));
    }
    if (!loaded_ || !session_ || !liveDragActive_) return false;
    (void)MotionEditor_EndLiveDrag(session_);
    liveDragActive_ = false;
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) {
        liveDragBeforeBytes_.clear();
        return false;
    }
    std::vector<std::uint8_t> beforeBytes = std::move(liveDragBeforeBytes_);
    liveDragBeforeBytes_.clear();
    InvalidateCachedDocView();
    return CommitAmobSnapshotChange(std::move(description), std::move(beforeBytes), std::move(afterBytes));
}

void MotionAuthoringController::CancelLiveDrag() {
    if (!liveDragActive_) return;
    if (IsAnim2d()) {
        liveDragActive_ = false;
        if (anim2dLiveDragBefore_) {
            (void)Anim2dRestoreAsset(anim2dLiveDragBefore_);
            anim2dLiveDragBefore_.reset();
        }
        return;
    }
    if (session_) {
        (void)MotionEditor_EndLiveDrag(session_);
    }
    liveDragActive_ = false;
    if (!liveDragBeforeBytes_.empty()) {
        (void)RestoreAmobSnapshot(liveDragBeforeBytes_);
        liveDragBeforeBytes_.clear();
    }
}

bool MotionAuthoringController::PatchKeyframe(
    std::uint32_t keyframeGlobalIdx,
    const motion_editor_keyframe_t& kf,
    std::string mergeKey) {
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_PatchKeyframe(session_, keyframeGlobalIdx, &kf) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Patch Motion Keyframe #" + std::to_string(keyframeGlobalIdx),
        std::move(beforeBytes),
        std::move(afterBytes),
        std::move(mergeKey));
}

bool MotionAuthoringController::PatchTrackSpring(
    std::uint32_t trackGlobalIdx,
    float stiffness,
    float damping,
    float mass,
    std::string mergeKey) {
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_PatchTrackSpring(session_, trackGlobalIdx, stiffness, damping, mass) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Patch Track Spring #" + std::to_string(trackGlobalIdx),
        std::move(beforeBytes),
        std::move(afterBytes),
        std::move(mergeKey));
}

bool MotionAuthoringController::PatchNodeRestTransform(
    std::uint32_t nodeLocalIdx,
    float x,
    float y,
    float rotationRad,
    float scaleX,
    float scaleY,
    float opacity,
    bool hidden,
    std::string mergeKey) {
    if (IsAnim2d()) {
        return Anim2dPatchNodeRestTransform(nodeLocalIdx, x, y, rotationRad, scaleX, scaleY, hidden, std::move(mergeKey));
    }
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_PatchNodeRestTransform(
            session_, nodeLocalIdx, x, y, rotationRad, scaleX, scaleY, opacity, hidden) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Patch Motion Node #" + std::to_string(nodeLocalIdx),
        std::move(beforeBytes),
        std::move(afterBytes),
        std::move(mergeKey));
}

bool MotionAuthoringController::PatchTransition(
    std::uint32_t transitionGlobalIdx,
    const motion_editor_transition_patch_t& patch,
    std::string mergeKey) {
    if (IsAnim2d()) return Anim2dPatchTransition(transitionGlobalIdx, patch, std::move(mergeKey));
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_PatchTransition(session_, transitionGlobalIdx, &patch) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Patch Motion Transition #" + std::to_string(transitionGlobalIdx),
        std::move(beforeBytes),
        std::move(afterBytes),
        std::move(mergeKey));
}

bool MotionAuthoringController::PatchCollider(
    std::uint32_t colliderIdx,
    const motion_editor_collider_t& col,
    std::string mergeKey) {
    if (IsAnim2d()) return Anim2dPatchCollider(colliderIdx, col, std::move(mergeKey));
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_PatchCollider(session_, colliderIdx, &col) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Patch Motion Collider #" + std::to_string(colliderIdx),
        std::move(beforeBytes),
        std::move(afterBytes),
        std::move(mergeKey));
}

bool MotionAuthoringController::AddKeyframe(
    std::uint32_t trackGlobalIdx,
    const motion_editor_keyframe_t& kf,
    std::uint32_t* outGlobalIdx) {
    if (IsAnim2d()) return Anim2dAddKeyframe(trackGlobalIdx, kf, outGlobalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddKeyframe(session_, trackGlobalIdx, &kf, &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outGlobalIdx) *outGlobalIdx = addedIdx;
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion Keyframe",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RemoveKeyframe(std::uint32_t trackGlobalIdx, std::uint32_t keyframeLocalIdx) {
    if (IsAnim2d()) return Anim2dRemoveKeyframe(trackGlobalIdx, keyframeLocalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_RemoveKeyframe(session_, trackGlobalIdx, keyframeLocalIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Remove Motion Keyframe",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::AddEventKey(
    std::uint32_t clipIdx,
    const motion_editor_event_key_t& ev,
    std::uint32_t* outGlobalIdx) {
    if (IsAnim2d()) {
        if (outGlobalIdx) *outGlobalIdx = 0u;
        return Anim2dAddEventKey(clipIdx, ev);
    }
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddEventKey(session_, clipIdx, &ev, &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outGlobalIdx) *outGlobalIdx = addedIdx;
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion Event Key",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RemoveEventKey(std::uint32_t clipIdx, std::uint32_t eventLocalIdx) {
    if (IsAnim2d()) return Anim2dRemoveEventKey(clipIdx, eventLocalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_RemoveEventKey(session_, clipIdx, eventLocalIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Remove Motion Event Key",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::AddCollider(const motion_editor_collider_t& col, std::uint32_t* outColliderIdx) {
    if (IsAnim2d()) return Anim2dAddCollider(col, outColliderIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddCollider(session_, &col, &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outColliderIdx) *outColliderIdx = addedIdx;
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion Collider",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RemoveCollider(std::uint32_t colliderIdx) {
    if (IsAnim2d()) return Anim2dRemoveCollider(colliderIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_RemoveCollider(session_, colliderIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Remove Motion Collider",
        std::move(beforeBytes),
        std::move(afterBytes));
}

#include "MotionVectorKeyframes.inl"
#include "MotionValueCurveBatch.inl"
#include "MotionVectorAppearance.inl"
#include "MotionVectorPaintStack.inl"
#include "MotionVectorPenAuthoring.inl"
#include "MotionVectorTopologyAuthoring.inl"

bool MotionAuthoringController::AddNode(
    std::uint32_t parentLocalIdx,
    std::uint8_t kind,
    std::string_view name,
    float x,
    float y,
    float boneLength,
    std::uint32_t* outNodeLocalIdx) {
    if (IsAnim2d()) return Anim2dAddNode(name, x, y, outNodeLocalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    const std::string nameStr(name);
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddNode(
            session_,
            parentLocalIdx,
            kind,
            nameStr.c_str(),
            x,
            y,
            boneLength,
            &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outNodeLocalIdx) *outNodeLocalIdx = addedIdx;
    InvalidateCachedDocView();
    (void)SelectNode(addedIdx);
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion " + NodeKindDisplayName(kind),
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RemoveNode(std::uint32_t nodeLocalIdx) {
    if (IsAnim2d()) return Anim2dRemoveNode(nodeLocalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_RemoveNode(session_, nodeLocalIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    ClearAllIkTargetOverrides();
    InvalidateCachedDocView();
    AutoSelectInitialNode();
    ClampSelectionAndIndices();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Remove Motion Node",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RenameNode(std::uint32_t nodeLocalIdx, std::string_view newName) {
    if (IsAnim2d()) return Anim2dRenameNode(nodeLocalIdx, newName);
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;
    std::string trimmed(newName);
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) trimmed.erase(trimmed.begin());
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
    if (trimmed.empty()) return false;

    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty()) return false;
    const auto& ab = b.artboards[ActiveArtboardIndex()];
    if (nodeLocalIdx >= ab.nodesRange.count) return false;
    const std::uint32_t gIdx = ab.nodesRange.offset + nodeLocalIdx;
    if (gIdx >= b.nodes.size()) return false;
    if (cachedDocOwner_.View().ResolveString(cachedDocOwner_.View().nodes[gIdx].name) == trimmed) {
        return true;
    }

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    b.nodes[gIdx].name = b.InternString(trimmed);

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    return CommitAmobSnapshotChange("Rename Motion Node " + trimmed, std::move(beforeBytes), std::move(afterBytes));
}

bool MotionAuthoringController::ReparentNode(std::uint32_t nodeLocalIdx, std::uint32_t newParentLocalIdx) {
    if (IsAnim2d()) return Anim2dReparentNode(nodeLocalIdx, newParentLocalIdx);
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;
    if (nodeLocalIdx == 0u || nodeLocalIdx == newParentLocalIdx) return false;

    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty()) return false;
    const auto& ab = b.artboards[ActiveArtboardIndex()];
    if (nodeLocalIdx >= ab.nodesRange.count || newParentLocalIdx >= ab.nodesRange.count) return false;
    const std::uint32_t abOff = ab.nodesRange.offset;
    const std::uint32_t nodeCnt = ab.nodesRange.count;
    if (abOff + nodeCnt > b.nodes.size()) return false;

    // Reject cycles
    std::uint32_t walk = newParentLocalIdx;
    for (std::uint32_t guard = 0u; walk < nodeCnt && guard <= nodeCnt; ++guard) {
        if (walk == nodeLocalIdx) return false;
        const std::uint32_t p = b.nodes[abOff + walk].parentNodeIdx;
        if (p == walk || p >= nodeCnt) break;
        walk = p;
    }

    if (b.nodes[abOff + nodeLocalIdx].parentNodeIdx == newParentLocalIdx) {
        return true;
    }

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    b.nodes[abOff + nodeLocalIdx].parentNodeIdx = newParentLocalIdx;

    bool anyChildrenRange = false;
    for (const auto& nd : b.nodes) {
        if (nd.childrenRange.count > 0u) {
            anyChildrenRange = true;
            break;
        }
    }
    if (anyChildrenRange) {
        b.u32Indices.clear();
        for (auto& abItem : b.artboards) {
            const std::uint32_t off = abItem.nodesRange.offset;
            const std::uint32_t cnt = abItem.nodesRange.count;
            for (std::uint32_t ni = 0u; ni < cnt && (off + ni) < b.nodes.size(); ++ni) {
                const std::uint32_t start = static_cast<std::uint32_t>(b.u32Indices.size());
                std::uint32_t chCnt = 0u;
                for (std::uint32_t cj = 0u; cj < cnt && (off + cj) < b.nodes.size(); ++cj) {
                    if (cj != ni && b.nodes[off + cj].parentNodeIdx == ni) {
                        b.u32Indices.push_back(cj);
                        ++chCnt;
                    }
                }
                b.nodes[off + ni].childrenRange = {start, chCnt};
            }
        }
    }

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    return CommitAmobSnapshotChange("Reparent Motion Node", std::move(beforeBytes), std::move(afterBytes));
}

#include "MotionVectorSkinning.inl"
#include "MotionImageMeshAuthoring.inl"

#include "MotionMaskAuthoring.inl"
#include "MotionListenerAuthoring.inl"
#include "MotionTextAuthoring.inl"
#include "MotionNestedArtboardAuthoring.inl"
#include "MotionHostBindingAuthoring.inl"

bool MotionAuthoringController::AddIkConstraint(
    std::uint32_t upperNodeLocalIdx,
    std::uint32_t lowerNodeLocalIdx,
    std::uint32_t targetNodeLocalIdx,
    float strength,
    std::uint32_t* outConstraintIdx) {
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddIkConstraint(
            session_,
            upperNodeLocalIdx,
            lowerNodeLocalIdx,
            targetNodeLocalIdx,
            strength,
            &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outConstraintIdx) *outConstraintIdx = addedIdx;
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion IK Constraint",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::CreateAndBindIkRig(
    std::uint32_t selectedNodeLocalIdx,
    std::uint32_t* outTargetNodeLocalIdx) {
    if (!loaded_ || !session_) return false;
    const auto nodesBefore = GetNodes();
    if (nodesBefore.empty()) return false;

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    std::uint32_t upperIdx = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t lowerIdx = MOTION_EDITOR_INVALID_INDEX;

    auto isBone = [&](std::uint32_t idx) {
        return idx < nodesBefore.size() && nodesBefore[idx].kind == 1u;
    };

    if (isBone(selectedNodeLocalIdx)) {
        const std::uint32_t parentIdx = nodesBefore[selectedNodeLocalIdx].parentIndex;
        if (parentIdx > 0u && isBone(parentIdx)) {
            upperIdx = parentIdx;
            lowerIdx = selectedNodeLocalIdx;
        } else {
            upperIdx = selectedNodeLocalIdx;
            if (MotionEditor_AddNode(session_, upperIdx, 1u, "LowerBone", 28.0f, 0.0f, 36.0f, &lowerIdx) != MOTION_EDITOR_OK) {
                (void)RestoreAmobSnapshot(beforeBytes);
                return false;
            }
        }
    } else {
        for (const auto& nd : nodesBefore) {
            if (nd.index > 0u && nd.kind == 1u && nd.parentIndex > 0u && isBone(nd.parentIndex)) {
                upperIdx = nd.parentIndex;
                lowerIdx = nd.index;
                break;
            }
        }
        if (upperIdx == MOTION_EDITOR_INVALID_INDEX) {
            for (const auto& nd : nodesBefore) {
                if (nd.index > 0u && nd.kind == 1u) {
                    upperIdx = nd.index;
                    if (MotionEditor_AddNode(session_, upperIdx, 1u, "LowerBone", 28.0f, 0.0f, 36.0f, &lowerIdx) != MOTION_EDITOR_OK) {
                        (void)RestoreAmobSnapshot(beforeBytes);
                        return false;
                    }
                    break;
                }
            }
        }
        if (upperIdx == MOTION_EDITOR_INVALID_INDEX) {
            const std::uint32_t attachParent = (selectedNodeLocalIdx < nodesBefore.size()) ? selectedNodeLocalIdx : 0u;
            if (MotionEditor_AddNode(session_, attachParent, 1u, "UpperBone", 0.0f, 0.0f, 36.0f, &upperIdx) != MOTION_EDITOR_OK ||
                MotionEditor_AddNode(session_, upperIdx, 1u, "LowerBone", 36.0f, 0.0f, 36.0f, &lowerIdx) != MOTION_EDITOR_OK) {
                (void)RestoreAmobSnapshot(beforeBytes);
                return false;
            }
        }
    }

    InvalidateCachedDocView();
    float tipX = 120.0f;
    float tipY = 120.0f;
    std::vector<aero::motion::MotionMat2D> worldMats;
    if (ComputeNodeWorldMatrices(worldMats) && lowerIdx < worldMats.size()) {
        tipX = worldMats[lowerIdx].tx + worldMats[lowerIdx].m00 * 36.0f;
        tipY = worldMats[lowerIdx].ty + worldMats[lowerIdx].m10 * 36.0f;
    }

    std::uint32_t targetIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddNode(session_, 0u, 0u, "IkTarget", tipX, tipY, 0.0f, &targetIdx) != MOTION_EDITOR_OK ||
        MotionEditor_AddIkConstraint(session_, upperIdx, lowerIdx, targetIdx, 1.0f, nullptr) != MOTION_EDITOR_OK) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }

    if (outTargetNodeLocalIdx) *outTargetNodeLocalIdx = targetIdx;
    InvalidateCachedDocView();
    (void)SelectNode(targetIdx);

    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion IK",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::AddTrack(
    std::uint32_t clipIdx,
    std::uint32_t targetNodeLocalIdx,
    std::uint16_t propTarget,
    std::uint32_t* outTrackGlobalIdx) {
    if (IsAnim2d()) return Anim2dAddTrack(clipIdx, targetNodeLocalIdx, outTrackGlobalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddTrack(session_, clipIdx, targetNodeLocalIdx, propTarget, &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outTrackGlobalIdx) *outTrackGlobalIdx = addedIdx;
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion Track",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::AutoKeyNodeTransform(std::uint32_t nodeLocalIdx, float timeSec) {
    if (IsAnim2d()) return Anim2dAutoKeyNodeTransform(nodeLocalIdx, timeSec);
    if (!autoKeyEnabled_ || !loaded_ || !session_) return false;
    const auto nodes = GetNodes();
    if (nodeLocalIdx >= nodes.size()) return false;
    const auto sum = GetSummary();
    if (activeClipIdx_ >= sum.clipCount) return false;

    const auto& nd = nodes[nodeLocalIdx];
    const float t = std::max(0.0f, timeSec);
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    const std::pair<std::uint16_t, float> props[3] = {
        {static_cast<std::uint16_t>(aero::motion::MotionPropTarget::X), nd.x},
        {static_cast<std::uint16_t>(aero::motion::MotionPropTarget::Y), nd.y},
        {static_cast<std::uint16_t>(aero::motion::MotionPropTarget::RotationRad), nd.rotationRad},
    };

    for (const auto& [propTarget, val] : props) {
        InvalidateCachedDocView();
        auto tracks = GetClipTracks(activeClipIdx_);
        std::uint32_t trackGlobalIdx = MOTION_EDITOR_INVALID_INDEX;
        for (const auto& tr : tracks) {
            if (tr.targetNodeIndex == nodeLocalIdx && tr.propTarget == propTarget) {
                trackGlobalIdx = tr.globalIndex;
                break;
            }
        }
        if (trackGlobalIdx == MOTION_EDITOR_INVALID_INDEX) {
            if (MotionEditor_AddTrack(session_, activeClipIdx_, nodeLocalIdx, propTarget, &trackGlobalIdx) != MOTION_EDITOR_OK) {
                (void)RestoreAmobSnapshot(beforeBytes);
                return false;
            }
        }

        const auto keys = GetTrackKeyframes(trackGlobalIdx);
        bool patchedExisting = false;
        for (const auto& k : keys) {
            if (std::fabs(k.timeSec - t) <= 1e-3f) {
                motion_editor_keyframe_t kf{};
                if (MotionEditor_GetKeyframeInfo(session_, k.globalIndex, &kf) == MOTION_EDITOR_OK) {
                    kf.time_sec = t;
                    kf.scalar_value = val;
                    if (MotionEditor_PatchKeyframe(session_, k.globalIndex, &kf) == MOTION_EDITOR_OK) {
                        patchedExisting = true;
                    }
                }
                break;
            }
        }
        if (!patchedExisting) {
            motion_editor_keyframe_t kf{};
            kf.time_sec = t;
            kf.scalar_value = val;
            kf.interp_kind = 0u;
            kf.p0 = 0.33f;
            kf.p1 = 0.33f;
            kf.p2 = 0.67f;
            kf.p3 = 0.67f;
            if (MotionEditor_AddKeyframe(session_, trackGlobalIdx, &kf, nullptr) != MOTION_EDITOR_OK) {
                (void)RestoreAmobSnapshot(beforeBytes);
                return false;
            }
        }
    }

    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Motion Auto-Key",
        std::move(beforeBytes),
        std::move(afterBytes),
        "Motion.AutoKey." + std::to_string(nodeLocalIdx));
}

bool MotionAuthoringController::AddClip(
    std::string_view name,
    float durationSec,
    std::uint8_t loopMode,
    std::uint32_t* outClipIdx,
    bool startEmptyVisualTrack) {
    if (IsAnim2d()) return Anim2dAddClip(name, durationSec, loopMode, outClipIdx, startEmptyVisualTrack);
    if (!loaded_ || !session_ || !std::isfinite(durationSec) || durationSec <= 0.0f) return false;
    if (!EnsureCachedDocView()) return false;

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty()) return false;

    auto& ab = b.artboards[ActiveArtboardIndex()];
    const std::uint32_t localIdx = ab.clipsRange.count;
    const std::uint32_t insertGlobal = (ab.clipsRange.count > 0u)
        ? (ab.clipsRange.offset + ab.clipsRange.count)
        : static_cast<std::uint32_t>(b.clips.size());
    if (ab.clipsRange.count == 0u) {
        ab.clipsRange.offset = insertGlobal;
    }

    const std::string effName = name.empty()
        ? ("Clip_" + std::to_string(localIdx + 1u))
        : std::string(name);

    aero::motion::MotionClipDef clip{};
    clip.name = b.InternString(effName);
    clip.fps = 60.0f;
    clip.speed = 1.0f;
    clip.workStartSec = 0.0f;
    clip.durationSec = std::max(0.05f, durationSec);
    clip.workEndSec = clip.durationSec;
    clip.loopMode = static_cast<aero::motion::MotionLoopMode>(std::min<std::uint8_t>(loopMode, 2u));
    clip.tracksRange = {static_cast<std::uint32_t>(b.tracks.size()), 0u};
    clip.eventsRange = {static_cast<std::uint32_t>(b.eventKeys.size()), 0u};

    b.clips.insert(b.clips.begin() + static_cast<std::ptrdiff_t>(insertGlobal), clip);
    ab.clipsRange.count += 1u;
    if (ab.defaultClipIdx == aero::motion::kMotionInvalidIndex) {
        ab.defaultClipIdx = insertGlobal;
    }
    for (auto& st:b.smStates) if (st.clipIdx!=MOTION_EDITOR_INVALID_INDEX && st.clipIdx>=insertGlobal) ++st.clipIdx;
    for (auto& be:b.smBlendEntries) if (be.clipIdx!=MOTION_EDITOR_INVALID_INDEX && be.clipIdx>=insertGlobal) ++be.clipIdx;
    for (std::size_t ai = 0u; ai < b.artboards.size(); ++ai) {
        if (ai==ActiveArtboardIndex()) continue;
        if (b.artboards[ai].clipsRange.count > 0u &&
            b.artboards[ai].clipsRange.offset >= insertGlobal) {
            b.artboards[ai].clipsRange.offset += 1u;
            if (b.artboards[ai].defaultClipIdx!=MOTION_EDITOR_INVALID_INDEX) ++b.artboards[ai].defaultClipIdx;
        }
    }

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    activeClipIdx_ = localIdx;
    activeLocalTrackIdx_ = 0u;
    currentTimeSec_ = 0.0f;
    if (outClipIdx) *outClipIdx = localIdx;
    return CommitAmobSnapshotChange("Add Motion Clip " + effName, std::move(beforeBytes), std::move(afterBytes));
}

bool MotionAuthoringController::SetClipGroupAndFps(
    std::uint32_t clipIdx,
    std::string_view groupName,
    float fps) {
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;
    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty() || clipIdx >= b.artboards[ActiveArtboardIndex()].clipsRange.count) return false;
    const std::uint32_t globalClipIdx = b.artboards[ActiveArtboardIndex()].clipsRange.offset + clipIdx;
    if (globalClipIdx >= b.clips.size()) return false;

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    if (std::isfinite(fps) && fps > 0.5f) {
        b.clips[globalClipIdx].fps = std::clamp(fps, 1.0f, 240.0f);
    }
    bool foundGroup = false;
    for (auto& cg : b.clipGroups) {
        if (cg.clipIdx == globalClipIdx) {
            cg.groupName = b.InternString(groupName);
            foundGroup = true;
            break;
        }
    }
    if (!foundGroup && !groupName.empty()) {
        aero::motion::MotionClipGroupDef cg{};
        cg.clipIdx = globalClipIdx;
        cg.groupName = b.InternString(groupName);
        b.clipGroups.push_back(cg);
    }

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    return CommitAmobSnapshotChange(
        "Set Clip Group/FPS",
        std::move(beforeBytes),
        std::move(afterBytes),
        "Motion.ClipGroup." + std::to_string(clipIdx));
}

bool MotionAuthoringController::PatchClip(
    std::uint32_t clipIdx,
    std::string_view name,
    float durationSec,
    float fps,
    std::uint8_t loopMode,
    std::string_view groupName,
    std::string mergeKey) {
    if (IsAnim2d()) return Anim2dPatchClip(clipIdx, name, durationSec, fps, loopMode, groupName, std::move(mergeKey));
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;
    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty() || clipIdx >= b.artboards[ActiveArtboardIndex()].clipsRange.count) return false;
    const std::uint32_t globalClipIdx = b.artboards[ActiveArtboardIndex()].clipsRange.offset + clipIdx;
    if (globalClipIdx >= b.clips.size()) return false;

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    auto& cl = b.clips[globalClipIdx];
    if (!name.empty()) {
        cl.name = b.InternString(name);
    }
    if (std::isfinite(durationSec) && durationSec > 0.0f) {
        cl.durationSec = std::clamp(durationSec, 0.05f, 3600.0f);
        cl.workEndSec = cl.durationSec;
    }
    if (std::isfinite(fps) && fps > 0.5f) {
        cl.fps = std::clamp(fps, 1.0f, 240.0f);
    }
    cl.loopMode = static_cast<aero::motion::MotionLoopMode>(std::min<std::uint8_t>(loopMode, 2u));

    bool updatedCg = false;
    for (std::size_t gi = 0u; gi < b.clipGroups.size(); ++gi) {
        if (b.clipGroups[gi].clipIdx == globalClipIdx) {
            if (groupName.empty()) {
                b.clipGroups.erase(b.clipGroups.begin() + static_cast<std::ptrdiff_t>(gi));
            } else {
                b.clipGroups[gi].groupName = b.InternString(groupName);
            }
            updatedCg = true;
            break;
        }
    }
    if (!updatedCg && !groupName.empty()) {
        aero::motion::MotionClipGroupDef cg{};
        cg.clipIdx = globalClipIdx;
        cg.groupName = b.InternString(groupName);
        b.clipGroups.push_back(cg);
    }

    const std::string descName = !name.empty()
        ? std::string(name)
        : std::string(cachedDocOwner_.View().ResolveString(cachedDocOwner_.View().clips[globalClipIdx].name));
    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    return CommitAmobSnapshotChange(
        "Edit Clip " + descName,
        std::move(beforeBytes),
        std::move(afterBytes),
        std::move(mergeKey));
}

bool MotionAuthoringController::AppendSpriteFramesToClip(
    std::string_view slotNodeName,
    std::string_view clipName,
    std::string_view groupName,
    std::string_view textureUri,
    const std::vector<std::string>& sliceNames,
    float fps,
    std::uint32_t holdFrames,
    bool looping,
    std::uint32_t* outClipIdx) {
    if (!loaded_ || !session_ || !EnsureCachedDocView() || sliceNames.empty()) return false;
    const float safeFps = (std::isfinite(fps) && fps >= 1.0f) ? std::clamp(fps, 1.0f, 240.0f) : 12.0f;
    const std::uint32_t safeHold = std::max<std::uint32_t>(1u, holdFrames);

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty()) return false;
    auto& ab = b.artboards[ActiveArtboardIndex()];

    // 1. Find or create Slot node in artboard 0
    const std::string effSlotName = slotNodeName.empty() ? std::string("BodySprite") : std::string(slotNodeName);
    std::uint32_t slotNodeGlobal = aero::motion::kMotionInvalidIndex;
    for (std::uint32_t ni = 0u; ni < ab.nodesRange.count; ++ni) {
        const std::uint32_t gi = ab.nodesRange.offset + ni;
        if (gi < b.nodes.size() && cachedDocOwner_.View().ResolveString(cachedDocOwner_.View().nodes[gi].name) == effSlotName) {
            slotNodeGlobal = gi;
            break;
        }
    }
    if (slotNodeGlobal == aero::motion::kMotionInvalidIndex) {
        slotNodeGlobal = ab.nodesRange.offset + ab.nodesRange.count;
        aero::motion::MotionNodeDef snd{};
        snd.name = b.InternString(effSlotName);
        snd.kind = aero::motion::MotionNodeKind::Slot;
        snd.parentNodeIdx = (ab.nodesRange.count > 0u) ? ab.nodesRange.offset : aero::motion::kMotionInvalidIndex;
        snd.x = ab.width * 0.5f;
        snd.y = ab.height * 0.5f;
        snd.scaleX = 1.0f;
        snd.scaleY = 1.0f;
        snd.opacity = 1.0f;
        b.nodes.insert(b.nodes.begin() + static_cast<std::ptrdiff_t>(slotNodeGlobal), snd);
        ab.nodesRange.count += 1u;
    }

    // 2. Register SpriteFrames & ensure MotionSlotDef exists
    std::vector<std::uint32_t> frameIndices;
    frameIndices.reserve(sliceNames.size());
    for (const auto& slName : sliceNames) {
        std::uint32_t foundIdx = aero::motion::kMotionInvalidIndex;
        for (std::uint32_t si = 0u; si < b.spriteFrames.size(); ++si) {
            const auto& existing = b.spriteFrames[si];
            if (existing.ownerNodeIdx == slotNodeGlobal &&
                existing.textureUri.nameHash64 == aero::motion::HashMotionName64(textureUri) &&
                existing.sliceName.nameHash64 == aero::motion::HashMotionName64(slName)) {
                foundIdx = si;
                break;
            }
        }
        if (foundIdx == aero::motion::kMotionInvalidIndex) {
            foundIdx = static_cast<std::uint32_t>(b.spriteFrames.size());
            aero::motion::MotionSpriteFrameDef sf{};
            sf.textureUri = b.InternString(textureUri);
            sf.sliceName = b.InternString(slName);
            sf.ownerNodeIdx = slotNodeGlobal;
            sf.pivotX = 0.5f;
            sf.pivotY = 0.5f;
            sf.scaleX = 1.0f;
            sf.scaleY = 1.0f;
            b.spriteFrames.push_back(sf);
        }
        frameIndices.push_back(foundIdx);
    }

    bool hasSlotDef = false;
    for (auto& sl : b.slots) {
        if (sl.anchorNodeIdx == slotNodeGlobal) {
            if (sl.defaultAttachmentIdx == aero::motion::kMotionInvalidIndex && !frameIndices.empty()) {
                sl.defaultAttachmentIdx = frameIndices.front();
            }
            hasSlotDef = true;
            break;
        }
    }
    if (!hasSlotDef) {
        aero::motion::MotionSlotDef sd{};
        sd.name = b.InternString(effSlotName + "_Slot");
        sd.anchorNodeIdx = slotNodeGlobal;
        sd.defaultAttachmentIdx = frameIndices.front();
        b.slots.push_back(sd);
    }

    // 3. Find or append Clip
    const std::string effClipName = clipName.empty() ? ("SpriteAnim_" + std::to_string(ab.clipsRange.count + 1u)) : std::string(clipName);
    std::uint32_t targetClipLocal = aero::motion::kMotionInvalidIndex;
    for (std::uint32_t ci = 0u; ci < ab.clipsRange.count; ++ci) {
        const std::uint32_t gi = ab.clipsRange.offset + ci;
        if (gi < cachedDocOwner_.View().clips.size() &&
            cachedDocOwner_.View().ResolveString(cachedDocOwner_.View().clips[gi].name) == effClipName) {
            targetClipLocal = ci;
            break;
        }
    }
    const float totalDur = std::max(0.05f, static_cast<float>(frameIndices.size() * safeHold) / safeFps);
    if (targetClipLocal == aero::motion::kMotionInvalidIndex) {
        targetClipLocal = ab.clipsRange.count;
        const std::uint32_t insertGlobal = (ab.clipsRange.count > 0u)
            ? (ab.clipsRange.offset + ab.clipsRange.count)
            : static_cast<std::uint32_t>(b.clips.size());
        if (ab.clipsRange.count == 0u) {
            ab.clipsRange.offset = insertGlobal;
        }
        aero::motion::MotionClipDef nc{};
        nc.name = b.InternString(effClipName);
        nc.fps = safeFps;
        nc.speed = 1.0f;
        nc.workStartSec = 0.0f;
        nc.durationSec = totalDur;
        nc.workEndSec = totalDur;
        nc.loopMode = looping ? aero::motion::MotionLoopMode::Loop : aero::motion::MotionLoopMode::OneShot;
        nc.tracksRange = {static_cast<std::uint32_t>(b.tracks.size()), 0u};
        nc.eventsRange = {static_cast<std::uint32_t>(b.eventKeys.size()), 0u};
        b.clips.insert(b.clips.begin() + static_cast<std::ptrdiff_t>(insertGlobal), nc);
        ab.clipsRange.count += 1u;
        if (ab.defaultClipIdx == aero::motion::kMotionInvalidIndex) {
            ab.defaultClipIdx = 0u;
        }
    }

    const std::uint32_t targetClipGlobal = ab.clipsRange.offset + targetClipLocal;
    b.clips[targetClipGlobal].fps = safeFps;
    b.clips[targetClipGlobal].durationSec = totalDur;
    b.clips[targetClipGlobal].workEndSec = totalDur;
    b.clips[targetClipGlobal].loopMode = looping ? aero::motion::MotionLoopMode::Loop : aero::motion::MotionLoopMode::OneShot;

    if (!groupName.empty()) {
        bool updatedCg = false;
        for (auto& cg : b.clipGroups) {
            if (cg.clipIdx == targetClipGlobal) {
                cg.groupName = b.InternString(groupName);
                updatedCg = true;
                break;
            }
        }
        if (!updatedCg) {
            aero::motion::MotionClipGroupDef cg{};
            cg.clipIdx = targetClipGlobal;
            cg.groupName = b.InternString(groupName);
            b.clipGroups.push_back(cg);
        }
    }

    // 4. Replace existing SlotAttachment track on targetClipGlobal if present, otherwise append
    std::uint32_t existingTrkGlobal = aero::motion::kMotionInvalidIndex;
    const auto& clipTrRange = b.clips[targetClipGlobal].tracksRange;
    for (std::uint32_t ti = 0u; ti < clipTrRange.count; ++ti) {
        const std::uint32_t gi = clipTrRange.offset + ti;
        if (gi < b.tracks.size() &&
            b.tracks[gi].targetNodeIdx == slotNodeGlobal &&
            b.tracks[gi].propTarget == aero::motion::MotionPropTarget::SlotAttachment) {
            existingTrkGlobal = gi;
            break;
        }
    }

    if (existingTrkGlobal != aero::motion::kMotionInvalidIndex) {
        const auto oldRange = b.tracks[existingTrkGlobal].keyFramesRange;
        if (oldRange.count > 0u &&
            static_cast<std::size_t>(oldRange.offset) + oldRange.count <= b.keyFrames.size()) {
            b.keyFrames.erase(
                b.keyFrames.begin() + static_cast<std::ptrdiff_t>(oldRange.offset),
                b.keyFrames.begin() + static_cast<std::ptrdiff_t>(oldRange.offset + oldRange.count));
            for (std::size_t oi = 0u; oi < b.tracks.size(); ++oi) {
                if (oi != existingTrkGlobal && b.tracks[oi].keyFramesRange.count > 0u &&
                    b.tracks[oi].keyFramesRange.offset > oldRange.offset) {
                    b.tracks[oi].keyFramesRange.offset -= oldRange.count;
                }
            }
        }
    }

    const std::uint32_t kfStart = static_cast<std::uint32_t>(b.keyFrames.size());
    for (std::size_t fi = 0u; fi < frameIndices.size(); ++fi) {
        aero::motion::MotionKeyFrameDef kf{};
        kf.timeSec = static_cast<float>(fi * safeHold) / safeFps;
        kf.scalarValue = static_cast<float>(frameIndices[fi]);
        kf.rgbaOrU32 = frameIndices[fi];
        kf.interpKind = aero::motion::MotionInterpKind::Hold;
        b.keyFrames.push_back(kf);
    }

    if (existingTrkGlobal != aero::motion::kMotionInvalidIndex) {
        b.tracks[existingTrkGlobal].keyFramesRange = {kfStart, static_cast<std::uint32_t>(frameIndices.size())};
        activeLocalTrackIdx_ = existingTrkGlobal - b.clips[targetClipGlobal].tracksRange.offset;
    } else {
        aero::motion::MotionTrackDef trk{};
        trk.targetNodeIdx = slotNodeGlobal;
        trk.propTarget = aero::motion::MotionPropTarget::SlotAttachment;
        trk.valueKind = aero::motion::MotionTrackValueKind::Float;
        trk.keyFramesRange = {kfStart, static_cast<std::uint32_t>(frameIndices.size())};

        const std::uint32_t trkInsert = b.clips[targetClipGlobal].tracksRange.offset + b.clips[targetClipGlobal].tracksRange.count;
        if (b.clips[targetClipGlobal].tracksRange.count == 0u) {
            b.clips[targetClipGlobal].tracksRange.offset = static_cast<std::uint32_t>(b.tracks.size());
            b.tracks.push_back(trk);
        } else {
            b.tracks.insert(b.tracks.begin() + static_cast<std::ptrdiff_t>(trkInsert), trk);
            for (std::size_t ci = 0u; ci < b.clips.size(); ++ci) {
                if (ci != targetClipGlobal && b.clips[ci].tracksRange.count > 0u &&
                    b.clips[ci].tracksRange.offset >= trkInsert) {
                    b.clips[ci].tracksRange.offset += 1u;
                }
            }
        }
        b.clips[targetClipGlobal].tracksRange.count += 1u;
        activeLocalTrackIdx_ = b.clips[targetClipGlobal].tracksRange.count - 1u;
    }

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    activeClipIdx_ = targetClipLocal;
    currentTimeSec_ = 0.0f;
    scrubPoseActive_ = true;
    scrubClipIdx_ = targetClipLocal;
    scrubTimeSec_ = 0.0f;
    if (outClipIdx) *outClipIdx = targetClipLocal;
    return CommitAmobSnapshotChange(
        "Import Sprite Frames into " + effClipName,
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RemoveClip(std::uint32_t clipIdx) {
    if (IsAnim2d()) return Anim2dRemoveClip(clipIdx);
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;

    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty()) return false;
    auto& ab = b.artboards[ActiveArtboardIndex()];
    if (clipIdx >= ab.clipsRange.count) return false;

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    const std::uint32_t removeGlobal = ab.clipsRange.offset + clipIdx;
    const auto removedClip = b.clips[removeGlobal];

    // Remove tracks & keyframes owned by the removed clip
    if (removedClip.tracksRange.count > 0u &&
        static_cast<std::size_t>(removedClip.tracksRange.offset) + removedClip.tracksRange.count <= b.tracks.size()) {
        for (std::uint32_t ti = 0u; ti < removedClip.tracksRange.count; ++ti) {
            const std::uint32_t trIdx = removedClip.tracksRange.offset + (removedClip.tracksRange.count - 1u - ti);
            const auto tr = b.tracks[trIdx];
            if (tr.keyFramesRange.count > 0u &&
                static_cast<std::size_t>(tr.keyFramesRange.offset) + tr.keyFramesRange.count <= b.keyFrames.size()) {
                b.keyFrames.erase(
                    b.keyFrames.begin() + static_cast<std::ptrdiff_t>(tr.keyFramesRange.offset),
                    b.keyFrames.begin() + static_cast<std::ptrdiff_t>(tr.keyFramesRange.offset + tr.keyFramesRange.count));
                for (std::size_t oi = 0u; oi < b.tracks.size(); ++oi) {
                    if (oi == trIdx) continue;
                    if (b.tracks[oi].keyFramesRange.count > 0u &&
                        b.tracks[oi].keyFramesRange.offset > tr.keyFramesRange.offset) {
                        b.tracks[oi].keyFramesRange.offset -= tr.keyFramesRange.count;
                    }
                }
            }
            b.tracks.erase(b.tracks.begin() + static_cast<std::ptrdiff_t>(trIdx));
        }
        for (std::size_t ci = 0u; ci < b.clips.size(); ++ci) {
            if (ci == removeGlobal) continue;
            if (b.clips[ci].tracksRange.count > 0u &&
                b.clips[ci].tracksRange.offset > removedClip.tracksRange.offset) {
                b.clips[ci].tracksRange.offset -= removedClip.tracksRange.count;
            }
        }
    }

    // Remove event keys owned by the removed clip
    if (removedClip.eventsRange.count > 0u &&
        static_cast<std::size_t>(removedClip.eventsRange.offset) + removedClip.eventsRange.count <= b.eventKeys.size()) {
        b.eventKeys.erase(
            b.eventKeys.begin() + static_cast<std::ptrdiff_t>(removedClip.eventsRange.offset),
            b.eventKeys.begin() + static_cast<std::ptrdiff_t>(removedClip.eventsRange.offset + removedClip.eventsRange.count));
        for (std::size_t ci = 0u; ci < b.clips.size(); ++ci) {
            if (ci == removeGlobal) continue;
            if (b.clips[ci].eventsRange.count > 0u &&
                b.clips[ci].eventsRange.offset > removedClip.eventsRange.offset) {
                b.clips[ci].eventsRange.offset -= removedClip.eventsRange.count;
            }
        }
    }

    b.clips.erase(b.clips.begin() + static_cast<std::ptrdiff_t>(removeGlobal));
    ab.clipsRange.count -= 1u;
    for (std::size_t ai = 0u; ai < b.artboards.size(); ++ai) {
        if (ai==ActiveArtboardIndex()) continue;
        if (b.artboards[ai].clipsRange.count > 0u &&
            b.artboards[ai].clipsRange.offset > removeGlobal) {
            b.artboards[ai].clipsRange.offset -= 1u;
            if (b.artboards[ai].defaultClipIdx!=MOTION_EDITOR_INVALID_INDEX) --b.artboards[ai].defaultClipIdx;
        }
    }

    if (ab.clipsRange.count == 0u) {
        ab.defaultClipIdx = aero::motion::kMotionInvalidIndex;
    } else if (ab.defaultClipIdx == removeGlobal) {
        ab.defaultClipIdx = ab.clipsRange.offset;
    } else if (ab.defaultClipIdx != aero::motion::kMotionInvalidIndex && ab.defaultClipIdx > removeGlobal) {
        ab.defaultClipIdx -= 1u;
    }

    for (auto& st : b.smStates) {
        if (st.clipIdx == removeGlobal) {
            st.clipIdx = (ab.clipsRange.count > 0u) ? ab.clipsRange.offset : aero::motion::kMotionInvalidIndex;
        } else if (st.clipIdx != aero::motion::kMotionInvalidIndex && st.clipIdx > removeGlobal) {
            st.clipIdx -= 1u;
        }
    }
    for (auto& be : b.smBlendEntries) {
        if (be.clipIdx == removeGlobal) {
            be.clipIdx = (ab.clipsRange.count > 0u) ? ab.clipsRange.offset : aero::motion::kMotionInvalidIndex;
        } else if (be.clipIdx != aero::motion::kMotionInvalidIndex && be.clipIdx > removeGlobal) {
            be.clipIdx -= 1u;
        }
    }

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    return CommitAmobSnapshotChange("Remove Motion Clip", std::move(beforeBytes), std::move(afterBytes));
}

bool MotionAuthoringController::AddStateMachine(
    std::string_view name,
    std::uint32_t* outSmIdx) {
    if (IsAnim2d()) return Anim2dAddStateMachine(name, outSmIdx);
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty()) return false;

    auto& ab = b.artboards[ActiveArtboardIndex()];
    const std::uint32_t localSmIdx = ab.stateMachinesRange.count;
    const std::uint32_t insertSmGlobal = (ab.stateMachinesRange.count > 0u)
        ? (ab.stateMachinesRange.offset + ab.stateMachinesRange.count)
        : static_cast<std::uint32_t>(b.stateMachines.size());
    if (ab.stateMachinesRange.count == 0u) {
        ab.stateMachinesRange.offset = insertSmGlobal;
    }

    const std::string effName = name.empty()
        ? ("StateMachine_" + std::to_string(localSmIdx + 1u))
        : std::string(name);

    const std::uint32_t trOffset = static_cast<std::uint32_t>(b.smTransitions.size());
    aero::motion::MotionSmTransitionDef trEntryToIdle{};
    trEntryToIdle.toStateIdx = 1u;
    trEntryToIdle.durationSec = 0.0f;
    trEntryToIdle.flags = 4u;
    b.smTransitions.push_back(trEntryToIdle);

    const std::uint32_t stOffset = static_cast<std::uint32_t>(b.smStates.size());
    aero::motion::MotionSmStateDef stEntry{};
    stEntry.name = b.InternString("Entry");
    stEntry.kind = aero::motion::MotionSmStateKind::Entry;
    stEntry.transitionsRange = {trOffset, 1u};
    b.smStates.push_back(stEntry);

    aero::motion::MotionSmStateDef stIdle{};
    stIdle.name = b.InternString("Idle");
    stIdle.kind = aero::motion::MotionSmStateKind::Clip;
    stIdle.clipIdx = ab.clipsRange.count!=0u ? ab.clipsRange.offset : aero::motion::kMotionInvalidIndex;
    stIdle.transitionsRange = {static_cast<std::uint32_t>(b.smTransitions.size()), 0u};
    b.smStates.push_back(stIdle);

    const std::uint32_t layerOffset = static_cast<std::uint32_t>(b.smLayers.size());
    aero::motion::MotionSmLayerDef layer{};
    layer.name = b.InternString("Base");
    layer.entryStateIdx = 0u;
    layer.defaultWeight = 1.0f;
    layer.statesRange = {stOffset, 2u};
    b.smLayers.push_back(layer);

    aero::motion::MotionStateMachineDef sm{};
    sm.name = b.InternString(effName);
    sm.inputsRange = {static_cast<std::uint32_t>(b.smInputs.size()), 0u};
    sm.layersRange = {layerOffset, 1u};

    b.stateMachines.insert(b.stateMachines.begin() + static_cast<std::ptrdiff_t>(insertSmGlobal), sm);
    ab.stateMachinesRange.count += 1u;
    if (ab.defaultStateMachineIdx == aero::motion::kMotionInvalidIndex) {
        ab.defaultStateMachineIdx = insertSmGlobal;
    }
    for (auto& listener:b.listeners) if (listener.stateMachineIdx!=MOTION_EDITOR_INVALID_INDEX && listener.stateMachineIdx>=insertSmGlobal) ++listener.stateMachineIdx;
    for (auto& binding : b.bindings) {
        if (binding.targetDomain == aero::motion::kMotionHostStateMachineDomain &&
            binding.targetNodeOrSmIdx != MOTION_EDITOR_INVALID_INDEX && binding.targetNodeOrSmIdx >= insertSmGlobal)
            ++binding.targetNodeOrSmIdx;
    }
    for (std::size_t ai = 0u; ai < b.artboards.size(); ++ai) {
        if (ai==ActiveArtboardIndex()) continue;
        if (b.artboards[ai].stateMachinesRange.count > 0u &&
            b.artboards[ai].stateMachinesRange.offset >= insertSmGlobal) {
            b.artboards[ai].stateMachinesRange.offset += 1u;
            if (b.artboards[ai].defaultStateMachineIdx!=MOTION_EDITOR_INVALID_INDEX) ++b.artboards[ai].defaultStateMachineIdx;
        }
    }

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    (void)SelectStateMachine(insertSmGlobal);
    if (outSmIdx) *outSmIdx = insertSmGlobal;
    return CommitAmobSnapshotChange("Add Motion State Machine " + effName, std::move(beforeBytes), std::move(afterBytes));
}

bool MotionAuthoringController::AddState(
    std::uint32_t layerIdx,
    std::string_view name,
    std::uint32_t clipIdx,
    std::uint8_t kind,
    std::uint32_t* outStateLocalIdx) {
    if (IsAnim2d()) return Anim2dAddState(layerIdx, name, clipIdx, kind, outStateLocalIdx);
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty()) return false;

    auto machineForEdit=ActiveStateMachineIndex();
    // Auto-bootstrap a default StateMachine + Base Layer if none exists yet when adding to layer 0
    if (b.smLayers.empty() && layerIdx == 0u) {
        auto& ab = b.artboards[ActiveArtboardIndex()];
        const std::uint32_t stOffset = static_cast<std::uint32_t>(b.smStates.size());
        aero::motion::MotionSmStateDef stEntry{};
        stEntry.name = b.InternString("Entry");
        stEntry.kind = aero::motion::MotionSmStateKind::Entry;
        stEntry.transitionsRange = {static_cast<std::uint32_t>(b.smTransitions.size()), 0u};
        b.smStates.push_back(stEntry);

        aero::motion::MotionSmLayerDef layer{};
        layer.name = b.InternString("Base");
        layer.entryStateIdx = 0u;
        layer.defaultWeight = 1.0f;
        layer.statesRange = {stOffset, 1u};
        b.smLayers.push_back(layer);

        if (b.stateMachines.empty()) {
            aero::motion::MotionStateMachineDef sm{};
            sm.name = b.InternString("MainSM");
            sm.inputsRange = {static_cast<std::uint32_t>(b.smInputs.size()), 0u};
            sm.layersRange = {0u, 1u};
            b.stateMachines.push_back(sm);
            ab.stateMachinesRange = {0u, 1u};
            ab.defaultStateMachineIdx = 0u;
            machineForEdit=0u;
        } else if (machineForEdit<b.stateMachines.size()) {
            b.stateMachines[machineForEdit].layersRange = {0u, 1u};
        }
    }


    const auto globalLayer=ScopedMotionLayer(b,machineForEdit,layerIdx);
    if (globalLayer==MOTION_EDITOR_INVALID_INDEX) return false;
    auto& layer = b.smLayers[globalLayer];
    const std::uint32_t stateLocalIdx = layer.statesRange.count;
    const std::uint32_t insertGlobal = (layer.statesRange.count > 0u)
        ? (layer.statesRange.offset + layer.statesRange.count)
        : static_cast<std::uint32_t>(b.smStates.size());
    if (layer.statesRange.count == 0u) {
        layer.statesRange.offset = insertGlobal;
    }

    const std::string effName = name.empty()
        ? ("State_" + std::to_string(stateLocalIdx))
        : std::string(name);

    aero::motion::MotionSmStateDef st{};
    st.name = b.InternString(effName);
    st.kind = static_cast<aero::motion::MotionSmStateKind>(std::min<std::uint8_t>(kind, 6u));
    if (st.kind == aero::motion::MotionSmStateKind::Clip) {
        st.clipIdx = (clipIdx != MOTION_EDITOR_INVALID_INDEX && clipIdx < b.artboards[ActiveArtboardIndex()].clipsRange.count)
            ? b.artboards[ActiveArtboardIndex()].clipsRange.offset+clipIdx
            : (!b.clips.empty() ? 0u : aero::motion::kMotionInvalidIndex);
    } else {
        st.clipIdx = b.artboards[ActiveArtboardIndex()].clipsRange.offset+clipIdx;
    }
    st.transitionsRange = {static_cast<std::uint32_t>(b.smTransitions.size()), 0u};

    b.smStates.insert(b.smStates.begin() + static_cast<std::ptrdiff_t>(insertGlobal), st);
    layer.statesRange.count += 1u;
    for (std::size_t li = 0u; li < b.smLayers.size(); ++li) {
        if (li == globalLayer) continue;
        if (b.smLayers[li].statesRange.count > 0u &&
            b.smLayers[li].statesRange.offset >= insertGlobal) {
            b.smLayers[li].statesRange.offset += 1u;
        }
    }

    // If Entry state has no outgoing transition yet and this is the first playable state on the layer, wire Entry -> stateLocalIdx
    if (layer.entryStateIdx < layer.statesRange.count) {
        const std::uint32_t entryGlobal = layer.statesRange.offset + layer.entryStateIdx;
        if (entryGlobal < b.smStates.size() &&
            b.smStates[entryGlobal].transitionsRange.count == 0u &&
            stateLocalIdx != layer.entryStateIdx) {
            const std::uint32_t trPos = static_cast<std::uint32_t>(b.smTransitions.size());
            aero::motion::MotionSmTransitionDef tr{};
            tr.toStateIdx = stateLocalIdx;
            tr.durationSec = 0.0f;
            tr.flags = 4u;
            b.smTransitions.push_back(tr);
            b.smStates[entryGlobal].transitionsRange = {trPos, 1u};
        }
    }

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    selectedStateIdx_ = stateLocalIdx;
    if (outStateLocalIdx) *outStateLocalIdx = stateLocalIdx;
    return CommitAmobSnapshotChange("Add Motion State " + effName, std::move(beforeBytes), std::move(afterBytes));
}

bool MotionAuthoringController::PatchState(
    std::uint32_t layerIdx,
    std::uint32_t stateLocalIdx,
    std::string_view name,
    std::uint32_t clipIdx,
    std::uint8_t kind,
    bool makeEntry,
    std::string mergeKey) {
    if (IsAnim2d()) return Anim2dPatchState(layerIdx, stateLocalIdx, name, clipIdx, kind, makeEntry, std::move(mergeKey));
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;
    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);
    if (b.artboards.empty()) return false;
    const auto globalLayer=ScopedMotionLayer(b,ActiveStateMachineIndex(),layerIdx);
    if (globalLayer==MOTION_EDITOR_INVALID_INDEX) return false;
    auto& layer = b.smLayers[globalLayer];
    if (stateLocalIdx >= layer.statesRange.count) return false;
    const std::uint32_t stGlobal = layer.statesRange.offset + stateLocalIdx;
    if (stGlobal >= b.smStates.size()) return false;

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    auto& st = b.smStates[stGlobal];
    const auto oldKind = st.kind;
    const bool isSpecial = (oldKind == aero::motion::MotionSmStateKind::Entry ||
                            oldKind == aero::motion::MotionSmStateKind::AnyState ||
                            oldKind == aero::motion::MotionSmStateKind::Exit);
    if (!name.empty()) {
        st.name = b.InternString(name);
    }
    if (!isSpecial) {
        const auto targetKind = static_cast<aero::motion::MotionSmStateKind>(std::min<std::uint8_t>(kind, 6u));
        if (targetKind == aero::motion::MotionSmStateKind::Clip ||
            targetKind == aero::motion::MotionSmStateKind::Blend1D ||
            targetKind == aero::motion::MotionSmStateKind::BlendDirect ||
            targetKind == aero::motion::MotionSmStateKind::Joystick2D) {
            st.kind = targetKind;
        }
        const std::uint32_t clipCount = b.artboards[ActiveArtboardIndex()].clipsRange.count;
        if (st.kind == aero::motion::MotionSmStateKind::Clip) {
            if (clipIdx != MOTION_EDITOR_INVALID_INDEX && clipIdx < clipCount) {
                st.clipIdx = b.artboards[ActiveArtboardIndex()].clipsRange.offset+clipIdx;
            } else if (clipIdx == MOTION_EDITOR_INVALID_INDEX) {
                st.clipIdx = aero::motion::kMotionInvalidIndex;
            }
        } else if (st.kind == aero::motion::MotionSmStateKind::Blend1D &&
                   st.blendEntriesRange.count == 0u &&
                   clipCount > 0u) {
            const auto clipRange=b.artboards[ActiveArtboardIndex()].clipsRange;
                const std::uint32_t seedClip = (clipIdx < clipCount) ? clipRange.offset+clipIdx :
                    ((st.clipIdx>=clipRange.offset && st.clipIdx-clipRange.offset<clipRange.count) ? st.clipIdx : clipRange.offset);
            st.blendEntriesRange = {static_cast<std::uint32_t>(b.smBlendEntries.size()), 1u};
            b.smBlendEntries.push_back({seedClip, aero::motion::kMotionInvalidIndex, 0.0f, 0.0f});
            if (st.blendInputIdx == aero::motion::kMotionInvalidIndex && !b.smInputs.empty()) {
                st.blendInputIdx = 0u;
            }
        }
    }
    if (makeEntry && !isSpecial) {
        const std::uint32_t curEntryGlobal = layer.statesRange.offset + layer.entryStateIdx;
        if (layer.entryStateIdx < layer.statesRange.count &&
            curEntryGlobal < b.smStates.size() &&
            b.smStates[curEntryGlobal].kind == aero::motion::MotionSmStateKind::Entry) {
            auto& entrySt = b.smStates[curEntryGlobal];
            if (entrySt.transitionsRange.count > 0u && entrySt.transitionsRange.offset < b.smTransitions.size()) {
                b.smTransitions[entrySt.transitionsRange.offset].toStateIdx = stateLocalIdx;
            } else {
                const std::uint32_t trPos = static_cast<std::uint32_t>(b.smTransitions.size());
                aero::motion::MotionSmTransitionDef tr{};
                tr.toStateIdx = stateLocalIdx;
                tr.durationSec = 0.0f;
                tr.flags = 4u;
                b.smTransitions.push_back(tr);
                entrySt.transitionsRange = {trPos, 1u};
            }
        } else {
            layer.entryStateIdx = stateLocalIdx;
        }
    }

    const std::string descName = !name.empty()
        ? std::string(name)
        : std::string(cachedDocOwner_.View().ResolveString(cachedDocOwner_.View().smStates[stGlobal].name));
    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    selectedStateIdx_ = stateLocalIdx;
    return CommitAmobSnapshotChange(
        "Edit Motion State " + descName,
        std::move(beforeBytes),
        std::move(afterBytes),
        std::move(mergeKey));
}

bool MotionAuthoringController::RemoveState(std::uint32_t layerIdx, std::uint32_t stateLocalIdx) {
    if (IsAnim2d()) return Anim2dRemoveState(layerIdx, stateLocalIdx);
    if (!loaded_ || !session_ || !EnsureCachedDocView()) return false;

    aero::motion::MotionDocumentBuilder b;
    CloneMotionViewToBuilder(cachedDocOwner_.View(), b);

    const auto globalLayer=ScopedMotionLayer(b,ActiveStateMachineIndex(),layerIdx);
    if (globalLayer==MOTION_EDITOR_INVALID_INDEX) return false;
    auto& layer = b.smLayers[globalLayer];
    if (stateLocalIdx >= layer.statesRange.count || layer.statesRange.count <= 1u) return false;

    const std::uint32_t removeGlobal = layer.statesRange.offset + stateLocalIdx;
    if (removeGlobal >= b.smStates.size()) return false;
    if (b.smStates[removeGlobal].kind == aero::motion::MotionSmStateKind::Entry) {
        return false;
    }

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    // 1. Remove all outgoing transitions on the removed state, and any transitions on this layer targeting stateLocalIdx
    for (std::uint32_t siLocal = 0u; siLocal < layer.statesRange.count; ++siLocal) {
        const std::uint32_t stGlobal = layer.statesRange.offset + siLocal;
        const std::uint32_t trCnt = b.smStates[stGlobal].transitionsRange.count;
        for (std::uint32_t k = 0u; k < trCnt; ++k) {
            const std::uint32_t trLocal = trCnt - 1u - k;
            const std::uint32_t trGlobal = b.smStates[stGlobal].transitionsRange.offset + trLocal;
            if (trGlobal >= b.smTransitions.size()) continue;
            if (siLocal == stateLocalIdx || b.smTransitions[trGlobal].toStateIdx == stateLocalIdx) {
                EraseTransitionFromBuilder(b, stGlobal, trGlobal);
            } else if (b.smTransitions[trGlobal].toStateIdx > stateLocalIdx) {
                b.smTransitions[trGlobal].toStateIdx -= 1u;
            }
        }
    }

    // 2. Erase the state itself and reindex layer state ranges & entry/any pointers
    b.smStates.erase(b.smStates.begin() + static_cast<std::ptrdiff_t>(removeGlobal));
    layer.statesRange.count -= 1u;
    if (layer.entryStateIdx == stateLocalIdx) {
        layer.entryStateIdx = 0u;
    } else if (layer.entryStateIdx > stateLocalIdx) {
        layer.entryStateIdx -= 1u;
    }
    if (layer.anyStateIdx == stateLocalIdx) {
        layer.anyStateIdx = aero::motion::kMotionInvalidIndex;
    } else if (layer.anyStateIdx != aero::motion::kMotionInvalidIndex && layer.anyStateIdx > stateLocalIdx) {
        layer.anyStateIdx -= 1u;
    }
    for (std::size_t li = 0u; li < b.smLayers.size(); ++li) {
        if (li == globalLayer) continue;
        if (b.smLayers[li].statesRange.count > 0u &&
            b.smLayers[li].statesRange.offset > removeGlobal) {
            b.smLayers[li].statesRange.offset -= 1u;
        }
    }

    std::vector<std::uint8_t> afterBytes;
    if (!b.BuildAmobBytes(afterBytes, nullptr) || !RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    return CommitAmobSnapshotChange("Remove Motion State", std::move(beforeBytes), std::move(afterBytes));
}

bool MotionAuthoringController::AddStateTransition(
    std::uint32_t layerIdx,
    std::uint32_t fromStateIdx,
    std::uint32_t toStateIdx,
    float durationSec,
    std::uint32_t* outGlobalIdx) {
    if (IsAnim2d()) return Anim2dAddStateTransition(layerIdx, fromStateIdx, toStateIdx, durationSec, outGlobalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddTransition(session_, layerIdx, fromStateIdx, toStateIdx, durationSec, &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outGlobalIdx) *outGlobalIdx = addedIdx;
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion Transition",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RemoveStateTransition(std::uint32_t transitionGlobalIdx) {
    if (IsAnim2d()) return Anim2dRemoveStateTransition(transitionGlobalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_RemoveTransition(session_, transitionGlobalIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Remove Motion Transition",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::AddInput(
    std::string_view name,
    std::uint8_t kind,
    float defaultValue,
    std::uint32_t* outInputIdx) {
    if (IsAnim2d()) return Anim2dAddInput(name, kind, defaultValue, outInputIdx);
    for (const auto& binding : GetHostBindings())
        if (binding.name == name) return false;
    if (!loaded_ || !session_ || name.empty()) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    const std::string nameStr(name);
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddInput(session_, nameStr.c_str(), kind, defaultValue, &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outInputIdx) *outInputIdx = addedIdx;
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion Input " + nameStr,
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RemoveInput(std::uint32_t inputIdx) {
    if (IsAnim2d()) return Anim2dRemoveInput(inputIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_RemoveInput(session_, inputIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Remove Motion Input #" + std::to_string(inputIdx),
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::AddTransitionCondition(
    std::uint32_t transitionGlobalIdx,
    std::uint32_t inputIdx,
    std::uint8_t op,
    float threshold,
    std::uint32_t* outCondGlobalIdx) {
    if (IsAnim2d()) {
        if (outCondGlobalIdx) *outCondGlobalIdx = 0u;
        return Anim2dAddTransitionCondition(transitionGlobalIdx, inputIdx, op, threshold);
    }
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    std::uint32_t addedIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddTransitionCondition(session_, transitionGlobalIdx, inputIdx, op, threshold, &addedIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    if (outCondGlobalIdx) *outCondGlobalIdx = addedIdx;
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Add Motion Transition Condition",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::RemoveTransitionCondition(
    std::uint32_t transitionGlobalIdx,
    std::uint32_t condLocalIdx) {
    if (IsAnim2d()) return Anim2dRemoveTransitionCondition(transitionGlobalIdx, condLocalIdx);
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_RemoveTransitionCondition(session_, transitionGlobalIdx, condLocalIdx) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Remove Motion Transition Condition",
        std::move(beforeBytes),
        std::move(afterBytes));
}

bool MotionAuthoringController::PatchTransitionCondition(
    std::uint32_t condGlobalIdx,
    std::uint32_t inputIdx,
    std::uint8_t op,
    float threshold,
    std::string mergeKey) {
    if (IsAnim2d()) {
        return Anim2dPatchTransitionCondition(condGlobalIdx, inputIdx, op, threshold, std::move(mergeKey));
    }
    if (!loaded_ || !session_) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    if (MotionEditor_PatchTransitionCondition(session_, condGlobalIdx, inputIdx, op, threshold) != MOTION_EDITOR_OK) {
        return false;
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return false;
    return CommitAmobSnapshotChange(
        "Patch Motion Condition #" + std::to_string(condGlobalIdx),
        std::move(beforeBytes),
        std::move(afterBytes),
        std::move(mergeKey));
}

bool MotionAuthoringController::SetIkTargetOverride(std::uint32_t nodeLocalIdx, float x, float y) {
    if (!loaded_ || !session_) return false;
    if (MotionEditor_SetNodePositionOverride(session_, nodeLocalIdx, x, y) != MOTION_EDITOR_OK) {
        return false;
    }
    if (std::find(activeIkOverrideNodes_.begin(), activeIkOverrideNodes_.end(), nodeLocalIdx) == activeIkOverrideNodes_.end()) {
        activeIkOverrideNodes_.push_back(nodeLocalIdx);
    }
    return true;
}

bool MotionAuthoringController::ClearIkTargetOverride(std::uint32_t nodeLocalIdx) {
    if (!loaded_ || !session_) return false;
    const bool ok = MotionEditor_ClearNodePositionOverride(session_, nodeLocalIdx) == MOTION_EDITOR_OK;
    activeIkOverrideNodes_.erase(
        std::remove(activeIkOverrideNodes_.begin(), activeIkOverrideNodes_.end(), nodeLocalIdx),
        activeIkOverrideNodes_.end());
    if (ok) {
        (void)MotionEditor_Step(session_, 0.0f);
    }
    return ok;
}

void MotionAuthoringController::ClearAllIkTargetOverrides() {
    if (!loaded_ || !session_) {
        activeIkOverrideNodes_.clear();
        return;
    }
    for (std::uint32_t idx : activeIkOverrideNodes_) {
        (void)MotionEditor_ClearNodePositionOverride(session_, idx);
    }
    activeIkOverrideNodes_.clear();
    (void)MotionEditor_Step(session_, 0.0f);
}

std::vector<std::uint32_t> MotionAuthoringController::GetIkTargetNodeIndices() const {
    std::vector<std::uint32_t> out;
    if (!EnsureCachedDocView()) return out;
    const auto& doc = cachedDocOwner_.View();
    if (doc.artboards.empty() || doc.constraints.empty()) return out;
    const auto& ab = doc.artboards[ActiveArtboardIndex()];
    const std::uint32_t abOff = ab.nodesRange.offset;
    const std::uint32_t nodeCnt = ab.nodesRange.count;
    for (const auto& c : doc.constraints) {
        if (c.kind != aero::motion::MotionConstraintKind::IkTwoBone &&
            c.kind != aero::motion::MotionConstraintKind::LookAt) {
            continue;
        }
        std::uint32_t localIdx = MOTION_EDITOR_INVALID_INDEX;
        if (c.targetNodeIdx >= abOff && (c.targetNodeIdx - abOff) < nodeCnt) {
            localIdx = c.targetNodeIdx - abOff;
        } else if (c.targetNodeIdx < nodeCnt) {
            localIdx = c.targetNodeIdx;
        }
        if (localIdx != MOTION_EDITOR_INVALID_INDEX &&
            std::find(out.begin(), out.end(), localIdx) == out.end()) {
            out.push_back(localIdx);
        }
    }
    return out;
}

bool MotionAuthoringController::IsIkTargetNode(std::uint32_t nodeLocalIdx) const {
    const auto targets = GetIkTargetNodeIndices();
    return std::find(targets.begin(), targets.end(), nodeLocalIdx) != targets.end();
}

bool MotionAuthoringController::IsIkConstrainedOrTarget(std::uint32_t nodeLocalIdx) const {
    if (!EnsureCachedDocView() || nodeLocalIdx == MOTION_EDITOR_INVALID_INDEX) return false;
    const auto& doc = cachedDocOwner_.View();
    if (doc.artboards.empty() || doc.constraints.empty()) return false;
    const auto& ab = doc.artboards[ActiveArtboardIndex()];
    const std::uint32_t abOff = ab.nodesRange.offset;
    const std::uint32_t nodeCnt = ab.nodesRange.count;
    auto toLocal = [&](std::uint32_t raw) -> std::uint32_t {
        if (raw >= abOff && (raw - abOff) < nodeCnt) return raw - abOff;
        if (raw < nodeCnt) return raw;
        return MOTION_EDITOR_INVALID_INDEX;
    };
    for (const auto& c : doc.constraints) {
        if (c.kind != aero::motion::MotionConstraintKind::IkTwoBone &&
            c.kind != aero::motion::MotionConstraintKind::LookAt) {
            continue;
        }
        if (toLocal(c.targetNodeIdx) == nodeLocalIdx || toLocal(c.ownerNodeIdx) == nodeLocalIdx) {
            return true;
        }
    }
    return false;
}

std::uint32_t MotionAuthoringController::PickIkTargetAtArtboardPoint(
    float artboardX,
    float artboardY,
    float pickRadiusPx) const {
    const auto targets = GetIkTargetNodeIndices();
    if (targets.empty()) return MOTION_EDITOR_INVALID_INDEX;
    std::vector<aero::motion::MotionMat2D> worldMats;
    if (!ComputeNodeWorldMatrices(worldMats)) return MOTION_EDITOR_INVALID_INDEX;
    const float maxR2 = std::max(6.0f, pickRadiusPx) * std::max(6.0f, pickRadiusPx);
    std::uint32_t best = MOTION_EDITOR_INVALID_INDEX;
    float bestD2 = maxR2 + 1.0f;
    for (std::uint32_t tIdx : targets) {
        if (tIdx >= worldMats.size()) continue;
        const float dx = artboardX - worldMats[tIdx].tx;
        const float dy = artboardY - worldMats[tIdx].ty;
        const float d2 = dx * dx + dy * dy;
        if (d2 <= maxR2 && d2 < bestD2) {
            bestD2 = d2;
            best = tIdx;
        }
    }
    return best;
}

void MotionAuthoringController::SetStateGraphNodePosition(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    float x,
    float y) {
    const std::uint64_t key = (static_cast<std::uint64_t>(layerIdx) << 32u) | static_cast<std::uint64_t>(stateIdx);
    stateGraphNodePositions_[key] = {x, y};
    if (IsAnim2d()) Anim2dSetStateGraphNodePosition(layerIdx, stateIdx, x, y);
}

MotionSummaryView MotionAuthoringController::GetSummary() const {
    if (IsAnim2d()) return Anim2dGetSummary();
    MotionSummaryView out{};
    if (!loaded_ || !session_) return out;
    motion_editor_summary_t s{};
    if (MotionEditor_GetSummary(session_, &s) != MOTION_EDITOR_OK) return out;
    out.artboardCount = s.artboard_count;
    out.nodeCount = s.node_count;
    out.clipCount = s.clip_count;
    out.trackCount = s.track_count;
    out.keyframeCount = s.keyframe_count;
    out.eventCount = s.event_count;
    out.colliderCount = s.collider_count;
    out.stateMachineCount = s.state_machine_count;
    out.inputCount = s.input_count;
    out.layerCount = s.layer_count;
    out.schemaHash64 = s.schema_hash64;
    out.patchRevision = s.patch_revision;
    out.idleState = s.idle_state;
    out.isAttachedLive = (s.is_attached_live != 0u);
    return out;
}

std::vector<MotionNodeView> MotionAuthoringController::GetNodes() const {
    if (IsAnim2d()) return Anim2dGetNodes();
    std::vector<MotionNodeView> out;
    if (!loaded_ || !session_) return out;
    const auto sum = GetSummary();
    out.reserve(sum.nodeCount);
    for (std::uint32_t i = 0u; i < sum.nodeCount; ++i) {
        motion_editor_node_info_t ni{};
        if (MotionEditor_GetNodeInfo(session_, i, &ni) != MOTION_EDITOR_OK) continue;
        MotionNodeView v{};
        v.index = ni.index;
        v.parentIndex = ni.parent_index;
        v.kind = ni.kind;
        v.hidden = (ni.hidden != 0u);
        v.x = ni.x;
        v.y = ni.y;
        v.rotationRad = ni.rotation_rad;
        v.scaleX = ni.scale_x;
        v.scaleY = ni.scale_y;
        v.opacity = ni.opacity;
        v.name = FixedCStr(ni.name, sizeof(ni.name));
        if (v.name.empty()) v.name = "Node#" + std::to_string(i);
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<motion_editor_node_pose_t> MotionAuthoringController::GetEvaluatedNodes() const {
    if (IsAnim2d()) return Anim2dGetEvaluatedNodes();
    std::vector<motion_editor_node_pose_t> out;
    if (!loaded_ || !session_) return out;
    const auto sum = GetSummary();
    if (sum.nodeCount == 0u) return out;
    out.resize(sum.nodeCount);
    std::uint32_t count = 0u;
    if (MotionEditor_GetEvaluatedNodes(session_, out.data(), static_cast<std::uint32_t>(out.size()), &count) != MOTION_EDITOR_OK) {
        out.clear();
        return out;
    }
    out.resize(std::min<std::size_t>(count, out.size()));
    return out;
}

std::vector<MotionClipView> MotionAuthoringController::GetClips() const {
    if (IsAnim2d()) return Anim2dGetClips();
    std::vector<MotionClipView> out;
    if (!loaded_ || !session_) return out;
    const auto sum = GetSummary();
    (void)EnsureCachedDocView();
    const bool hasDoc = cachedDocOwner_.Valid() && ActiveArtboardIndex()<cachedDocOwner_.View().artboards.size();
    const auto& doc = cachedDocOwner_.View();
    out.reserve(sum.clipCount);
    for (std::uint32_t i = 0u; i < sum.clipCount; ++i) {
        motion_editor_clip_info_t ci{};
        if (MotionEditor_GetClipInfo(session_, i, &ci) != MOTION_EDITOR_OK) continue;
        MotionClipView v{};
        v.index = ci.index;
        v.durationSec = ci.duration_sec;
        v.loopMode = ci.loop_mode;
        v.trackOffset = ci.track_offset;
        v.trackCount = ci.track_count;
        v.eventOffset = ci.event_offset;
        v.eventCount = ci.event_count;
        v.name = FixedCStr(ci.name, sizeof(ci.name));
        if (v.name.empty()) v.name = "Clip#" + std::to_string(i);
        if (hasDoc && i<doc.artboards[ActiveArtboardIndex()].clipsRange.count) {
            const auto clipGlobal=doc.artboards[ActiveArtboardIndex()].clipsRange.offset+i;
            v.fps = doc.clips[clipGlobal].fps > 0.5f ? doc.clips[clipGlobal].fps : 60.0f;
            v.groupName = std::string(doc.ResolveClipGroup(clipGlobal));
        }
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionSpriteFrameView> MotionAuthoringController::GetSpriteFrames() const {
    if (IsAnim2d()) return Anim2dGetSpriteFrames();
    std::vector<MotionSpriteFrameView> out;
    if (!EnsureCachedDocView()) return out;
    const auto& doc = cachedDocOwner_.View();
    out.reserve(doc.spriteFrames.size());
    for (std::uint32_t i = 0u; i < doc.spriteFrames.size(); ++i) {
        const auto& sf = doc.spriteFrames[i];
        MotionSpriteFrameView v{};
        v.index = i;
        v.ownerNodeIndex = sf.ownerNodeIdx;
        v.pivotX = sf.pivotX;
        v.pivotY = sf.pivotY;
        v.scaleX = sf.scaleX;
        v.scaleY = sf.scaleY;
        v.flipFlags = sf.flipFlags;
        v.textureUri = std::string(doc.ResolveString(sf.textureUri));
        v.sliceName = std::string(doc.ResolveString(sf.sliceName));
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionTrackView> MotionAuthoringController::GetClipTracks(std::uint32_t clipIdx) const {
    if (IsAnim2d()) return Anim2dGetClipTracks(clipIdx);
    std::vector<MotionTrackView> out;
    if (!loaded_ || !session_) return out;
    motion_editor_clip_info_t ci{};
    if (MotionEditor_GetClipInfo(session_, clipIdx, &ci) != MOTION_EDITOR_OK) return out;

    const auto nodes = GetNodes();
    out.reserve(ci.track_count);
    for (std::uint32_t li = 0u; li < ci.track_count; ++li) {
        const std::uint32_t gi = ci.track_offset + li;
        motion_editor_track_info_t ti{};
        if (MotionEditor_GetTrackInfo(session_, gi, &ti) != MOTION_EDITOR_OK) continue;
        MotionTrackView v{};
        v.globalIndex = gi;
        v.localIndex = li;
        v.targetNodeIndex = ti.target_node_index;
        if (ti.target_node_index < nodes.size()) {
            v.targetNodeName = nodes[ti.target_node_index].name;
        } else {
            v.targetNodeName = "Node#" + std::to_string(ti.target_node_index);
        }
        v.propTarget = ti.prop_target;
        v.propTargetName = PropTargetDisplayName(ti.prop_target);
        using P = aero::motion::MotionPropTarget;
        const auto prop = static_cast<P>(ti.prop_target);
        if ((prop == P::VertexX || prop == P::VertexY) && EnsureCachedDocView()) {
            const auto& document = cachedDocOwner_.View();
            if (v.globalIndex < document.tracks.size()) {
                const auto address = document.tracks[v.globalIndex].flags;
                v.vertexAnimation = aero::motion::IsVertexAnimationChannel(prop, address);
                if (v.vertexAnimation) {
                    const auto part = aero::motion::VertexAnimationPart(address);
                    v.propTargetName = "Path " + std::to_string(aero::motion::VertexAnimationPath(address) + 1u)
                        + " / Point " + std::to_string(aero::motion::VertexAnimationPoint(address) + 1u)
                        + (part == 1u ? " In" : part == 2u ? " Out" : "") + (prop == P::VertexX ? " X" : " Y");
                }
            }
        }
        v.valueKind = ti.value_kind;
        v.keyframeOffset = ti.keyframe_offset;
        v.keyframeCount = ti.keyframe_count;
        v.springStiffness = ti.spring_stiffness;
        v.springDamping = ti.spring_damping;
        v.springMass = ti.spring_mass;
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionKeyframeView> MotionAuthoringController::GetTrackKeyframes(std::uint32_t trackGlobalIdx) const {
    if (IsAnim2d()) return Anim2dGetTrackKeyframes(trackGlobalIdx);
    std::vector<MotionKeyframeView> out;
    if (!loaded_ || !session_) return out;
    motion_editor_track_info_t ti{};
    if (MotionEditor_GetTrackInfo(session_, trackGlobalIdx, &ti) != MOTION_EDITOR_OK) return out;
    out.reserve(ti.keyframe_count);
    for (std::uint32_t li = 0u; li < ti.keyframe_count; ++li) {
        const std::uint32_t gi = ti.keyframe_offset + li;
        motion_editor_keyframe_t kf{};
        if (MotionEditor_GetKeyframeInfo(session_, gi, &kf) != MOTION_EDITOR_OK) continue;
        MotionKeyframeView v{};
        v.globalIndex = gi;
        v.localIndex = li;
        v.timeSec = kf.time_sec;
        v.scalarValue = kf.scalar_value;
        v.rgbaOrU32 = kf.rgba_or_u32;
        v.interpKind = kf.interp_kind;
        v.wpfEaseKind = kf.wpf_ease_kind;
        v.wpfEaseMode = kf.wpf_ease_mode;
        v.easeParamMask = kf.ease_param_mask;
        v.p0 = kf.p0;
        v.p1 = kf.p1;
        v.p2 = kf.p2;
        v.p3 = kf.p3;
        out.push_back(v);
    }
    return out;
}

std::vector<MotionEventKeyView> MotionAuthoringController::GetClipEventKeys(std::uint32_t clipIdx) const {
    if (IsAnim2d()) return Anim2dGetClipEventKeys(clipIdx);
    std::vector<MotionEventKeyView> out;
    if (!EnsureCachedDocView()) return out;
    const auto& doc = cachedDocOwner_.View();
    if (ActiveArtboardIndex()>=doc.artboards.size()) return out;
    const auto clipRange=doc.artboards[ActiveArtboardIndex()].clipsRange;
    if (clipIdx>=clipRange.count) return out;
    const auto& clip = doc.clips[clipRange.offset+clipIdx];
    const auto evs = doc.eventKeys.subspan(clip.eventsRange.offset, clip.eventsRange.count);
    out.reserve(evs.size());
    for (std::size_t i = 0u; i < evs.size(); ++i) {
        const auto& e = evs[i];
        MotionEventKeyView v{};
        v.localIndex = static_cast<std::uint32_t>(i);
        v.timeSec = e.timeSec;
        v.eventId = e.eventId;
        v.intArg = e.intArg;
        v.floatArg = e.floatArg;
        v.name = std::string(doc.ResolveString(e.name));
        v.stringArg = std::string(doc.ResolveString(e.stringArg));
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionInputView> MotionAuthoringController::GetInputs() const {
    if (IsAnim2d()) return Anim2dGetInputs();
    std::vector<MotionInputView> out;
    if (!loaded_ || !session_) return out;
    const auto sum = GetSummary();
    out.reserve(sum.inputCount);
    for (std::uint32_t i = 0u; i < sum.inputCount; ++i) {
        motion_editor_input_info_t ii{};
        if (MotionEditor_GetInputInfo(session_, i, &ii) != MOTION_EDITOR_OK) continue;
        MotionInputView v{};
        v.index = ii.index;
        v.kind = ii.kind;
        v.defaultValue = ii.default_value;
        v.currentValue = ii.current_value;
        v.name = FixedCStr(ii.name, sizeof(ii.name));
        if (v.name.empty()) v.name = "Input#" + std::to_string(i);
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionColliderView> MotionAuthoringController::GetColliders() const {
    if (IsAnim2d()) return Anim2dGetColliders();
    std::vector<MotionColliderView> out;
    if (!loaded_ || !session_) return out;
    const auto sum = GetSummary();
    const auto nodes = GetNodes();
    out.reserve(sum.colliderCount);
    for (std::uint32_t i = 0u; i < sum.colliderCount; ++i) {
        motion_editor_collider_t ci{};
        if (MotionEditor_GetColliderInfo(session_, i, &ci) != MOTION_EDITOR_OK) continue;
        MotionColliderView v{};
        v.index = ci.index;
        v.boneNodeIndex = ci.bone_node_index;
        if (ci.bone_node_index < nodes.size()) {
            v.boneNodeName = nodes[ci.bone_node_index].name;
        } else {
            v.boneNodeName = "Root";
        }
        v.shape = ci.shape;
        v.role = ci.role;
        v.layerMask = ci.layer_mask;
        v.offsetX = ci.offset_x;
        v.offsetY = ci.offset_y;
        v.halfW = ci.half_w;
        v.halfH = ci.half_h;
        v.rotationRad = ci.rotation_rad;
        v.name = FixedCStr(ci.name, sizeof(ci.name));
        if (v.name.empty()) v.name = ColliderRoleDisplayName(ci.role) + "#" + std::to_string(i);
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionWorldColliderView> MotionAuthoringController::QueryWorldColliders() const {
    if (IsAnim2d()) return Anim2dQueryWorldColliders();
    std::vector<MotionWorldColliderView> out;
    if (!loaded_ || !session_) return out;
    const auto sum = GetSummary();
    if (sum.colliderCount == 0u) return out;
    std::vector<motion_editor_world_collider_t> raw(sum.colliderCount);
    std::uint32_t count = 0u;
    if (MotionEditor_QueryWorldColliders(session_, raw.data(), static_cast<std::uint32_t>(raw.size()), &count) != MOTION_EDITOR_OK) {
        return out;
    }
    const std::uint32_t n = std::min<std::uint32_t>(count, static_cast<std::uint32_t>(raw.size()));
    out.reserve(n);
    for (std::uint32_t i = 0u; i < n; ++i) {
        const auto& s = raw[i];
        MotionWorldColliderView v{};
        v.colliderIndex = s.collider_index;
        v.boneNodeIndex = s.bone_node_index;
        v.shape = s.shape;
        v.role = s.role;
        v.layerMask = s.layer_mask;
        v.centerX = s.center_x;
        v.centerY = s.center_y;
        v.axisXX = s.axis_xx;
        v.axisXY = s.axis_xy;
        v.axisYX = s.axis_yx;
        v.axisYY = s.axis_yy;
        v.halfW = s.half_w;
        v.halfH = s.half_h;
        v.aabbMinX = s.aabb_min_x;
        v.aabbMinY = s.aabb_min_y;
        v.aabbMaxX = s.aabb_max_x;
        v.aabbMaxY = s.aabb_max_y;
        v.name = FixedCStr(s.name, sizeof(s.name));
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionLayerRuntimeView> MotionAuthoringController::QueryLayerStates() const {
    if (IsAnim2d()) return Anim2dQueryLayerStates();
    std::vector<MotionLayerRuntimeView> out;
    if (!loaded_ || !session_) return out;
    const auto sum = GetSummary();
    const std::uint32_t cap = std::max<std::uint32_t>(sum.layerCount, 1u);
    std::vector<motion_editor_layer_state_t> raw(cap);
    std::uint32_t count = 0u;
    if (MotionEditor_QueryLayerStates(session_, raw.data(), cap, &count) != MOTION_EDITOR_OK) {
        return out;
    }
    const std::uint32_t n = std::min<std::uint32_t>(count, cap);
    out.reserve(n);
    for (std::uint32_t i = 0u; i < n; ++i) {
        const auto& s = raw[i];
        MotionLayerRuntimeView v{};
        v.layerIndex = s.layer_index;
        v.currentStateIndex = s.current_state_index;
        v.previousStateIndex = s.previous_state_index;
        v.activeTransitionIndex = s.active_transition_index;
        v.stateTimeSec = s.state_time_sec;
        v.previousStateTimeSec = s.previous_state_time_sec;
        v.transitionElapsedSec = s.transition_elapsed_sec;
        v.transitionDurationSec = s.transition_duration_sec;
        v.blendAlpha = s.blend_alpha;
        v.layerWeight = s.layer_weight;
        v.stateFinished = (s.state_finished != 0u);
        v.layerName = FixedCStr(s.layer_name, sizeof(s.layer_name));
        v.currentStateName = FixedCStr(s.current_state_name, sizeof(s.current_state_name));
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionStateView> MotionAuthoringController::GetLayerStates(std::uint32_t layerIdx) const {
    if (IsAnim2d()) return Anim2dGetLayerStates(layerIdx);
    std::vector<MotionStateView> out;
    if (!EnsureCachedDocView()) return out;
    const auto& doc = cachedDocOwner_.View();
    if (ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)==MOTION_EDITOR_INVALID_INDEX) return out;
    const auto& layer = doc.smLayers[ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)];
    const auto states = doc.smStates.subspan(layer.statesRange.offset, layer.statesRange.count);
    out.reserve(states.size());
    for (std::size_t si = 0u; si < states.size(); ++si) {
        const auto& st = states[si];
        MotionStateView v{};
        v.localIndex = static_cast<std::uint32_t>(si);
        v.kind = static_cast<std::uint8_t>(st.kind);
        v.clipIndex = LocalMotionClip(doc,ActiveArtboardIndex(),st.clipIdx);
        v.kindLabel = SmStateKindLabel(st.kind);
        v.name = std::string(doc.ResolveString(st.name));
        if (v.name.empty()) v.name = v.kindLabel + "_" + std::to_string(si);
        v.isEntry = (static_cast<std::uint32_t>(si) == layer.entryStateIdx);
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<std::pair<std::uint32_t, float>> MotionAuthoringController::GetStateBlendEntries(
    std::uint32_t layerIdx,
    std::uint32_t stateLocalIdx) const {
    std::vector<std::pair<std::uint32_t, float>> out;
    if (!EnsureCachedDocView()) return out;
    const auto& doc = cachedDocOwner_.View();
    if (ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)==MOTION_EDITOR_INVALID_INDEX) return out;
    const auto& layer = doc.smLayers[ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)];
    const auto states = doc.smStates.subspan(layer.statesRange.offset, layer.statesRange.count);
    if (stateLocalIdx >= states.size()) return out;
    const auto& st = states[stateLocalIdx];
    const auto entries = doc.smBlendEntries.subspan(st.blendEntriesRange.offset, st.blendEntriesRange.count);
    out.reserve(entries.size());
    for (const auto& be : entries) {
        out.emplace_back(LocalMotionClip(doc,ActiveArtboardIndex(),be.clipIdx), be.thresholdX);
    }
    return out;
}

std::vector<MotionTransitionView> MotionAuthoringController::GetLayerTransitions(std::uint32_t layerIdx) const {
    if (IsAnim2d()) return Anim2dGetLayerTransitions(layerIdx);
    std::vector<MotionTransitionView> out;
    if (!EnsureCachedDocView()) return out;
    const auto& doc = cachedDocOwner_.View();
    if (ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)==MOTION_EDITOR_INVALID_INDEX) return out;
    const auto& layer = doc.smLayers[ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)];
    const auto states = doc.smStates.subspan(layer.statesRange.offset, layer.statesRange.count);
    const auto stateViews = GetLayerStates(layerIdx);

    for (std::size_t si = 0u; si < states.size(); ++si) {
        const auto& st = states[si];
        const auto trans = doc.smTransitions.subspan(st.transitionsRange.offset, st.transitionsRange.count);
        for (std::size_t ti = 0u; ti < trans.size(); ++ti) {
            const auto& tr = trans[ti];
            if (tr.toStateIdx >= states.size()) continue;
            MotionTransitionView tv{};
            tv.globalIndex = st.transitionsRange.offset + static_cast<std::uint32_t>(ti);
            tv.layerIndex = layerIdx;
            tv.fromStateIndex = static_cast<std::uint32_t>(si);
            tv.toStateIndex = tr.toStateIdx;
            tv.durationSec = tr.durationSec;
            tv.exitTimeNormalized = tr.exitTime;
            tv.hasExitTime = ((tr.flags & 1u) != 0u);
            tv.canInterrupt = ((tr.flags & 4u) != 0u);
            tv.conditionCount = tr.conditionsRange.count;
            tv.fromStateName = (si < stateViews.size()) ? stateViews[si].name : ("State#" + std::to_string(si));
            tv.toStateName = (tr.toStateIdx < stateViews.size()) ? stateViews[tr.toStateIdx].name : ("State#" + std::to_string(tr.toStateIdx));
            const auto conds = doc.smConditions.subspan(tr.conditionsRange.offset, tr.conditionsRange.count);
            if (!conds.empty()) {
                const auto& c = conds[0];
                std::string inName = "in#" + std::to_string(c.inputIdx);
                if (c.inputIdx < doc.smInputs.size()) {
                    const std::string sv = ScopedMotionInputName(doc,ActiveStateMachineIndex(),c.inputIdx);
                    if (!sv.empty()) inName = std::string(sv);
                }
                if (c.op == aero::motion::MotionSmCondOp::TriggerFired) {
                    tv.label = inName;
                } else {
                    char buf[64]{};
                    std::snprintf(buf, sizeof(buf), "%s %s %.2f", inName.c_str(), SmCondOpLabel(c.op), c.threshold);
                    tv.label = buf;
                }
            } else {
                char buf[32]{};
                std::snprintf(buf, sizeof(buf), "%.2fs", tr.durationSec);
                tv.label = buf;
            }
            out.push_back(std::move(tv));
        }
    }
    return out;
}

std::vector<MotionConditionView> MotionAuthoringController::GetTransitionConditions(
    std::uint32_t transitionGlobalIdx) const {
    if (IsAnim2d()) return Anim2dGetTransitionConditions(transitionGlobalIdx);
    std::vector<MotionConditionView> out;
    if (!EnsureCachedDocView()) return out;
    const auto& doc = cachedDocOwner_.View();
    if (transitionGlobalIdx >= doc.smTransitions.size()) return out;
    const auto& tr = doc.smTransitions[transitionGlobalIdx];
    const auto conds = doc.smConditions.subspan(tr.conditionsRange.offset, tr.conditionsRange.count);
    out.reserve(conds.size());
    for (std::size_t ci = 0u; ci < conds.size(); ++ci) {
        const auto& c = conds[ci];
        MotionConditionView v{};
        v.globalIndex = tr.conditionsRange.offset + static_cast<std::uint32_t>(ci);
        v.localIndex = static_cast<std::uint32_t>(ci);
        v.transitionGlobalIndex = transitionGlobalIdx;
        v.inputIndex = c.inputIdx;
        v.op = static_cast<std::uint8_t>(c.op);
        v.threshold = c.threshold;
        v.opLabel = SmCondOpLabel(c.op);
        if (c.inputIdx < doc.smInputs.size()) {
            v.inputName = std::string(ScopedMotionInputName(doc,ActiveStateMachineIndex(),c.inputIdx));
        }
        if (v.inputName.empty()) {
            v.inputName = "Input#" + std::to_string(c.inputIdx);
        }
        out.push_back(std::move(v));
    }
    return out;
}

bool MotionAuthoringController::SampleTrackCurvePoints(
    std::uint32_t trackGlobalIdx,
    std::size_t sampleCount,
    std::vector<double>& outTimes,
    std::vector<float>& outValues) const {
    outTimes.clear();
    outValues.clear();
    const auto keys = GetTrackKeyframes(trackGlobalIdx);
    if (keys.empty() || sampleCount < 2u) return false;

    if (keys.size() == 1u) {
        outTimes.push_back(static_cast<double>(keys[0].timeSec));
        outValues.push_back(keys[0].scalarValue);
        return true;
    }

    const float tMin = keys.front().timeSec;
    const float tMax = std::max(keys.back().timeSec, tMin + 1e-4f);
    outTimes.reserve(sampleCount);
    outValues.reserve(sampleCount);

    constexpr std::uint32_t kBezierLut = 32u;
    float bezierY[kBezierLut]{};

    for (std::size_t si = 0u; si < sampleCount; ++si) {
        const double uGlobal = static_cast<double>(si) / static_cast<double>(sampleCount - 1u);
        const float t = tMin + static_cast<float>(uGlobal * static_cast<double>(tMax - tMin));
        outTimes.push_back(static_cast<double>(t));

        // Find active segment [k0, k1]
        std::size_t seg = 0u;
        while (seg + 1u < keys.size() && keys[seg + 1u].timeSec < t) {
            ++seg;
        }
        if (seg + 1u >= keys.size()) {
            outValues.push_back(keys.back().scalarValue);
            continue;
        }

        const auto& k0 = keys[seg];
        const auto& k1 = keys[seg + 1u];
        const float span = std::max(1e-5f, k1.timeSec - k0.timeSec);
        const float localU = std::clamp((t - k0.timeSec) / span, 0.0f, 1.0f);

        float eased = localU;
        if (k0.interpKind == 1u) { // Hold
            eased = (localU >= 1.0f) ? 1.0f : 0.0f;
        } else if (k0.interpKind == 2u) { // CubicBezier via MotionEditor_SampleCubicBezier
            if (MotionEditor_SampleCubicBezier(k0.p0, k0.p1, k0.p2, k0.p3, kBezierLut, bezierY) == MOTION_EDITOR_OK) {
                const float fIdx = localU * static_cast<float>(kBezierLut - 1u);
                const std::uint32_t idx0 = std::min<std::uint32_t>(static_cast<std::uint32_t>(fIdx), kBezierLut - 1u);
                const std::uint32_t idx1 = std::min<std::uint32_t>(idx0 + 1u, kBezierLut - 1u);
                const float frac = fIdx - static_cast<float>(idx0);
                eased = bezierY[idx0] + (bezierY[idx1] - bezierY[idx0]) * frac;
            }
        }
        outValues.push_back(k0.scalarValue + (k1.scalarValue - k0.scalarValue) * eased);
    }
    return true;
}

MotionGraphProjection MotionAuthoringController::BuildStateMachineGraphView(std::uint32_t layerIdx) const {
    if (IsAnim2d()) return Anim2dBuildStateMachineGraphView(layerIdx);
    MotionGraphProjection proj{};
    proj.layerIndex = layerIdx;
    if (!EnsureCachedDocView()) return proj;

    const auto& doc = cachedDocOwner_.View();
    if (doc.smLayers.empty()) return proj;
    if (ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)==MOTION_EDITOR_INVALID_INDEX) {
        layerIdx = 0u;
        proj.layerIndex = 0u;
    }

    if (ActiveStateMachineIndex()<doc.stateMachines.size()) {
        proj.stateMachineName = std::string(doc.ResolveString(doc.stateMachines[ActiveStateMachineIndex()].name));
    }
    const auto& layer = doc.smLayers[ScopedMotionLayer(doc,ActiveStateMachineIndex(),layerIdx)];
    proj.layerName = std::string(doc.ResolveString(layer.name));
    if (proj.layerName.empty()) proj.layerName = "Layer " + std::to_string(layerIdx);

    // Live runtime probe for active state & active transition highlight
    std::uint32_t activeStateLocalIdx = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t activeTransGlobalIdx = MOTION_EDITOR_INVALID_INDEX;
    const auto liveLayers = QueryLayerStates();
    for (const auto& ls : liveLayers) {
        if (ls.layerIndex == layerIdx) {
            activeStateLocalIdx = ls.currentStateIndex;
            activeTransGlobalIdx = ls.activeTransitionIndex;
            break;
        }
    }

    const auto states = doc.smStates.subspan(layer.statesRange.offset, layer.statesRange.count);
    proj.nodes.reserve(states.size());

    constexpr std::size_t kCols = 3u;
    for (std::size_t si = 0u; si < states.size(); ++si) {
        const auto& st = states[si];
        VisualGraphViewNode vn{};
        vn.id = "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(si);
        vn.title = std::string(doc.ResolveString(st.name));
        if (vn.title.empty()) {
            vn.title = std::string(SmStateKindLabel(st.kind)) + "_" + std::to_string(si);
        }
        vn.category = SmStateKindLabel(st.kind);
        const std::uint64_t posKey = (static_cast<std::uint64_t>(layerIdx) << 32u) | static_cast<std::uint64_t>(si);
        if (const auto it = stateGraphNodePositions_.find(posKey); it != stateGraphNodePositions_.end()) {
            vn.x = it->second.first;
            vn.y = it->second.second;
        } else {
            vn.x = 64.0f + static_cast<float>(si % kCols) * 240.0f;
            vn.y = 64.0f + static_cast<float>(si / kCols) * 140.0f;
        }
        vn.inputs = {"In"};
        vn.outputs = {"Out"};
        vn.isInitial = (static_cast<std::uint32_t>(si) == layer.entryStateIdx);
        vn.isActiveRuntime = (static_cast<std::uint32_t>(si) == activeStateLocalIdx);
        proj.nodes.push_back(std::move(vn));

        const auto trans = doc.smTransitions.subspan(st.transitionsRange.offset, st.transitionsRange.count);
        for (std::size_t ti = 0u; ti < trans.size(); ++ti) {
            const auto& tr = trans[ti];
            if (tr.toStateIdx >= states.size()) continue;
            const std::uint32_t globalTrIdx = st.transitionsRange.offset + static_cast<std::uint32_t>(ti);
            VisualGraphViewLink vl{};
            vl.fromNodeId = "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(si);
            vl.fromPin = "Out";
            vl.toNodeId = "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(tr.toStateIdx);
            vl.toPin = "In";
            vl.isHotRuntime = (globalTrIdx == activeTransGlobalIdx);

            // Build concise transition label from conditions or blend duration
            const auto conds = doc.smConditions.subspan(tr.conditionsRange.offset, tr.conditionsRange.count);
            if (!conds.empty()) {
                const auto& c = conds[0];
                std::string inName = "in#" + std::to_string(c.inputIdx);
                if (c.inputIdx < doc.smInputs.size()) {
                    const std::string sv = ScopedMotionInputName(doc,ActiveStateMachineIndex(),c.inputIdx);
                    if (!sv.empty()) inName = std::string(sv);
                }
                if (c.op == aero::motion::MotionSmCondOp::TriggerFired) {
                    vl.label = inName;
                } else {
                    char buf[64]{};
                    std::snprintf(buf, sizeof(buf), "%s %s %.2f", inName.c_str(), SmCondOpLabel(c.op), c.threshold);
                    vl.label = buf;
                }
            } else if (tr.durationSec > 0.0f) {
                char buf[32]{};
                std::snprintf(buf, sizeof(buf), "%.2fs", tr.durationSec);
                vl.label = buf;
            }
            proj.links.push_back(std::move(vl));
        }
    }

    return proj;
}

bool MotionAuthoringController::GetArtboardSize(float& outWidth, float& outHeight) const {
    if (IsAnim2d()) return Anim2dGetArtboardSize(outWidth, outHeight);
    outWidth = 500.0f;
    outHeight = 500.0f;
    if (!EnsureCachedDocView()) return false;
    const auto& doc = cachedDocOwner_.View();
    if (doc.artboards.empty()) return false;
    outWidth = std::max(1.0f, doc.artboards[ActiveArtboardIndex()].width);
    outHeight = std::max(1.0f, doc.artboards[ActiveArtboardIndex()].height);
    return true;
}

bool MotionAuthoringController::ComputeNodeWorldMatrices(
    std::vector<aero::motion::MotionMat2D>& outWorldMats) const {
    if (IsAnim2d()) return Anim2dComputeNodeWorldMatrices(outWorldMats);
    outWorldMats.clear();
    if (!loaded_ || !session_) return false;
    const auto nodes = GetNodes();
    if (nodes.empty()) return false;
    const auto poses = GetEvaluatedNodes();
    const std::size_t n = nodes.size();
    outWorldMats.resize(n);
    std::vector<std::uint8_t> state(n, 0u);

    auto mulMat = [](const aero::motion::MotionMat2D& a, const aero::motion::MotionMat2D& b) noexcept {
        aero::motion::MotionMat2D r{};
        r.m00 = a.m00 * b.m00 + a.m01 * b.m10;
        r.m01 = a.m00 * b.m01 + a.m01 * b.m11;
        r.m10 = a.m10 * b.m00 + a.m11 * b.m10;
        r.m11 = a.m10 * b.m01 + a.m11 * b.m11;
        r.tx = a.m00 * b.tx + a.m01 * b.ty + a.tx;
        r.ty = a.m10 * b.tx + a.m11 * b.ty + a.ty;
        return r;
    };

    auto compute = [&](std::size_t idx, auto& self) -> void {
        if (idx >= n || state[idx] == 2u) return;
        if (state[idx] == 1u) {
            outWorldMats[idx] = aero::motion::MotionMat2D{};
            return;
        }
        state[idx] = 1u;
        const auto& nd = nodes[idx];
        const bool hasPose = idx < poses.size();
        const float px = hasPose ? poses[idx].x : nd.x;
        const float py = hasPose ? poses[idx].y : nd.y;
        const float rot = hasPose ? poses[idx].rotation_rad : nd.rotationRad;
        const float sx = hasPose ? poses[idx].scale_x : nd.scaleX;
        const float sy = hasPose ? poses[idx].scale_y : nd.scaleY;
        const float c = std::cos(rot);
        const float s = std::sin(rot);
        const aero::motion::MotionMat2D local{c * sx, -s * sy, s * sx, c * sy, px, py};
        if (nd.parentIndex < n && nd.parentIndex != idx) {
            self(nd.parentIndex, self);
            outWorldMats[idx] = mulMat(outWorldMats[nd.parentIndex], local);
        } else {
            outWorldMats[idx] = local;
        }
        state[idx] = 2u;
    };
    for (std::size_t i = 0u; i < n; ++i) {
        compute(i, compute);
    }
    return true;
}

#include "MotionVectorSelection.inl"

std::uint32_t MotionAuthoringController::PickNodeAtArtboardPoint(
    float artboardX,
    float artboardY,
    float pickRadiusPx) const {
    if (!loaded_ || (!session_ && !IsAnim2d())) return MOTION_EDITOR_INVALID_INDEX;
    const auto nodes = GetNodes();
    std::vector<aero::motion::MotionMat2D> worldMats;
    if (nodes.empty() || !ComputeNodeWorldMatrices(worldMats) || worldMats.size() != nodes.size()) {
        return MOTION_EDITOR_INVALID_INDEX;
    }
    const float maxDist = std::max(4.0f, pickRadiusPx);
    std::uint32_t bestIdx = MOTION_EDITOR_INVALID_INDEX;
    float bestScore = maxDist * maxDist + 1.0f;

    for (std::size_t i = 0u; i < nodes.size(); ++i) {
        const auto& nd = nodes[i];
        if (nd.hidden) continue;
        // Drawn vector ink is picked separately, not its unrelated node origin.
        if (!IsAnim2d() && nd.kind == 2u) continue;
        // Skip artboard root (0) unless no other node exists
        if (i == 0u && nodes.size() > 1u) continue;
        const float dx = artboardX - worldMats[i].tx;
        const float dy = artboardY - worldMats[i].ty;
        const float distSq = dx * dx + dy * dy;
        if (distSq > maxDist * maxDist) continue;
        // Favor Bones & Shapes slightly over generic Group pivots when overlapping
        const float kindBias = (nd.kind == 2u) ? 0.75f : ((nd.kind == 1u) ? 0.85f : 1.0f);
        const float score = distSq * kindBias;
        if (score < bestScore) {
            bestScore = score;
            bestIdx = nd.index;
        }
    }
    return bestIdx;
}

StudioGizmoAxis MotionAuthoringController::HitTestGizmoAtArtboardPoint(
    float artboardX,
    float artboardY,
    StudioGizmoMode mode,
    float handleLengthPx) const {
    if (!loaded_ || (!session_ && !IsAnim2d()) || selectedNodeIdx_ == MOTION_EDITOR_INVALID_INDEX) {
        return StudioGizmoAxis::None;
    }
    std::vector<aero::motion::MotionMat2D> worldMats;
    if (!ComputeNodeWorldMatrices(worldMats) || selectedNodeIdx_ >= worldMats.size()) {
        return StudioGizmoAxis::None;
    }
    const float px = worldMats[selectedNodeIdx_].tx;
    const float py = worldMats[selectedNodeIdx_].ty;
    const float L = std::max(16.0f, handleLengthPx);
    const float dx = artboardX - px;
    const float dy = artboardY - py;
    const float tol = std::max(7.0f, L * 0.18f);

    if (mode == StudioGizmoMode::Rotate) {
        const float ringR = L * 0.85f;
        const float dist = std::hypot(dx, dy);
        if (std::fabs(dist - ringR) <= tol) {
            return StudioGizmoAxis::Z;
        }
        return StudioGizmoAxis::None;
    }

    // Center square handle (XY for Translate, Center for Scale)
    const float centerBox = std::max(8.0f, L * 0.24f);
    if (std::fabs(dx) <= centerBox && std::fabs(dy) <= centerBox) {
        return (mode == StudioGizmoMode::Translate) ? StudioGizmoAxis::XY : StudioGizmoAxis::Center;
    }

    // X-axis handle segment (0 -> L along +X)
    if (dx >= -tol * 0.5f && dx <= L + tol && std::fabs(dy) <= tol) {
        return StudioGizmoAxis::X;
    }
    // Y-axis handle segment (0 -> L along +Y)
    if (dy >= -tol * 0.5f && dy <= L + tol && std::fabs(dx) <= tol) {
        return StudioGizmoAxis::Y;
    }
    return StudioGizmoAxis::None;
}

void MotionAuthoringController::BuildViewportGizmos(
    StudioGizmoMode mode,
    StudioGizmoAxis hoveredAxis,
    StudioGizmoAxis activeAxis,
    bool showColliders,
    StudioGizmoDrawList& outGizmos,
    float handleLengthPx,
    const std::vector<aero::motion::MotionMat2D>* worldMatsOverride) const {
    if (!loaded_ || (!session_ && !IsAnim2d())) return;
    const auto nodes = GetNodes();
    std::vector<aero::motion::MotionMat2D> computedWorldMats;
    const std::vector<aero::motion::MotionMat2D>* worldMatsPtr = worldMatsOverride;
    if (!worldMatsPtr || worldMatsPtr->size() != nodes.size()) {
        if (nodes.empty() || !ComputeNodeWorldMatrices(computedWorldMats) || computedWorldMats.size() != nodes.size()) {
            return;
        }
        worldMatsPtr = &computedWorldMats;
    }
    const auto& worldMats = *worldMatsPtr;

    auto emitLine2D = [&](float x0, float y0, float x1, float y1, const StudioColor& col, std::uint64_t pickId = 0u) {
        StudioGizmoCommand cmd{};
        cmd.kind = StudioGizmoCommandKind::Line2D;
        cmd.p0 = StudioVec3{x0, y0, 0.0f};
        cmd.p1 = StudioVec3{x1, y1, 0.0f};
        cmd.color = col;
        cmd.depthTest = false;
        cmd.pickId = pickId;
        outGizmos.commands.push_back(cmd);
    };

    // 1. Skeleton bone hierarchy & node pivots
    for (std::size_t i = 1u; i < nodes.size(); ++i) {
        const auto& nd = nodes[i];
        if (nd.hidden) continue;
        const float nx = worldMats[i].tx;
        const float ny = worldMats[i].ty;
        if (nd.kind == 1u && nd.parentIndex < nodes.size() && nd.parentIndex > 0u) {
            const float px = worldMats[nd.parentIndex].tx;
            const float py = worldMats[nd.parentIndex].ty;
            const StudioColor boneCol = (nd.index == selectedNodeIdx_)
                ? StudioColor{1.0f, 0.85f, 0.2f, 1.0f}
                : StudioColor{0.30f, 0.85f, 1.0f, 0.85f};
            emitLine2D(px, py, nx, ny, boneCol, static_cast<std::uint64_t>(nd.index) + 1u);
        }
        const float pr = (nd.index == selectedNodeIdx_) ? 5.0f : 3.0f;
        const StudioColor pivCol = (nd.index == selectedNodeIdx_)
            ? StudioColor{1.0f, 0.92f, 0.25f, 1.0f}
            : StudioColor{0.75f, 0.82f, 0.92f, 0.65f};
        emitLine2D(nx - pr, ny, nx + pr, ny, pivCol, static_cast<std::uint64_t>(nd.index) + 1u);
        emitLine2D(nx, ny - pr, nx, ny + pr, pivCol, static_cast<std::uint64_t>(nd.index) + 1u);
    }

    // 2. Selected node 2D Transform Gizmo (Translate / Rotate / Scale)
    if (selectedNodeIdx_ < worldMats.size()) {
        const float px = worldMats[selectedNodeIdx_].tx;
        const float py = worldMats[selectedNodeIdx_].ty;
        const float L = std::max(16.0f, handleLengthPx);
        auto axisCol = [&](StudioGizmoAxis axis, const StudioColor& base) -> StudioColor {
            if (activeAxis == axis) return StudioColor{1.0f, 0.95f, 0.25f, 1.0f};
            if (hoveredAxis == axis) return StudioColor{1.0f, 1.0f, 0.65f, 1.0f};
            return base;
        };

        if (mode == StudioGizmoMode::Rotate) {
            const float r = L * 0.85f;
            const StudioColor col = axisCol(StudioGizmoAxis::Z, StudioColor{0.25f, 0.65f, 1.0f, 1.0f});
            constexpr int kSegs = 28;
            constexpr float kTwoPi = 6.2831853f;
            for (int s = 0; s < kSegs; ++s) {
                const float a0 = kTwoPi * static_cast<float>(s) / static_cast<float>(kSegs);
                const float a1 = kTwoPi * static_cast<float>(s + 1) / static_cast<float>(kSegs);
                emitLine2D(
                    px + std::cos(a0) * r, py + std::sin(a0) * r,
                    px + std::cos(a1) * r, py + std::sin(a1) * r,
                    col, 0x1003u);
            }
        } else {
            const StudioColor xCol = axisCol(StudioGizmoAxis::X, StudioColor{0.95f, 0.28f, 0.25f, 1.0f});
            const StudioColor yCol = axisCol(StudioGizmoAxis::Y, StudioColor{0.28f, 0.88f, 0.35f, 1.0f});
            const StudioGizmoAxis centerAxis = (mode == StudioGizmoMode::Translate)
                ? StudioGizmoAxis::XY
                : StudioGizmoAxis::Center;
            const StudioColor cCol = axisCol(centerAxis, StudioColor{0.95f, 0.82f, 0.22f, 1.0f});

            // X-axis shaft + tip (arrow for Translate, box for Scale)
            emitLine2D(px, py, px + L, py, xCol, 0x1001u);
            if (mode == StudioGizmoMode::Translate) {
                emitLine2D(px + L, py, px + L - 8.0f, py - 4.0f, xCol, 0x1001u);
                emitLine2D(px + L, py, px + L - 8.0f, py + 4.0f, xCol, 0x1001u);
            } else {
                const float b = 4.0f;
                emitLine2D(px + L - b, py - b, px + L + b, py - b, xCol, 0x1001u);
                emitLine2D(px + L + b, py - b, px + L + b, py + b, xCol, 0x1001u);
                emitLine2D(px + L + b, py + b, px + L - b, py + b, xCol, 0x1001u);
                emitLine2D(px + L - b, py + b, px + L - b, py - b, xCol, 0x1001u);
            }

            // Y-axis shaft + tip
            emitLine2D(px, py, px, py + L, yCol, 0x1002u);
            if (mode == StudioGizmoMode::Translate) {
                emitLine2D(px, py + L, px - 4.0f, py + L - 8.0f, yCol, 0x1002u);
                emitLine2D(px, py + L, px + 4.0f, py + L - 8.0f, yCol, 0x1002u);
            } else {
                const float b = 4.0f;
                emitLine2D(px - b, py + L - b, px + b, py + L - b, yCol, 0x1002u);
                emitLine2D(px + b, py + L - b, px + b, py + L + b, yCol, 0x1002u);
                emitLine2D(px + b, py + L + b, px - b, py + L + b, yCol, 0x1002u);
                emitLine2D(px - b, py + L + b, px - b, py + L - b, yCol, 0x1002u);
            }

            // Center XY / Uniform box
            const float cb = L * 0.22f;
            emitLine2D(px - cb, py - cb, px + cb, py - cb, cCol, 0x1004u);
            emitLine2D(px + cb, py - cb, px + cb, py + cb, cCol, 0x1004u);
            emitLine2D(px + cb, py + cb, px - cb, py + cb, cCol, 0x1004u);
            emitLine2D(px - cb, py + cb, px - cb, py - cb, cCol, 0x1004u);
        }
    }

    // 3. Hitbox / Hurtbox / Trigger 2D Collider wireframes
    if (showColliders) {
        const auto wcols = QueryWorldColliders();
        for (const auto& c : wcols) {
            const StudioColor col = (c.role == 0u)
                ? StudioColor{1.0f, 0.25f, 0.25f, 0.95f}      // Hitbox = Red
                : (c.role == 1u
                    ? StudioColor{0.25f, 0.95f, 0.35f, 0.95f}  // Hurtbox = Green
                    : StudioColor{0.25f, 0.85f, 1.0f, 0.95f}); // Trigger = Cyan
            if (c.shape == 2u) { // Circle
                const float r = std::max(1.0f, std::max(c.halfW, c.halfH));
                constexpr int kSegs = 20;
                constexpr float kTwoPi = 6.2831853f;
                for (int s = 0; s < kSegs; ++s) {
                    const float a0 = kTwoPi * static_cast<float>(s) / static_cast<float>(kSegs);
                    const float a1 = kTwoPi * static_cast<float>(s + 1) / static_cast<float>(kSegs);
                    emitLine2D(
                        c.centerX + std::cos(a0) * r, c.centerY + std::sin(a0) * r,
                        c.centerX + std::cos(a1) * r, c.centerY + std::sin(a1) * r,
                        col, 0x2000u + c.colliderIndex);
                }
            } else { // OBB / AABB / Capsule box
                const float ux = c.axisXX * c.halfW;
                const float uy = c.axisXY * c.halfW;
                const float vx = c.axisYX * c.halfH;
                const float vy = c.axisYY * c.halfH;
                const float p0x = c.centerX - ux - vx, p0y = c.centerY - uy - vy;
                const float p1x = c.centerX + ux - vx, p1y = c.centerY + uy - vy;
                const float p2x = c.centerX + ux + vx, p2y = c.centerY + uy + vy;
                const float p3x = c.centerX - ux + vx, p3y = c.centerY - uy + vy;
                emitLine2D(p0x, p0y, p1x, p1y, col, 0x2000u + c.colliderIndex);
                emitLine2D(p1x, p1y, p2x, p2y, col, 0x2000u + c.colliderIndex);
                emitLine2D(p2x, p2y, p3x, p3y, col, 0x2000u + c.colliderIndex);
                emitLine2D(p3x, p3y, p0x, p0y, col, 0x2000u + c.colliderIndex);
            }
        }
    }
    // 4. IK / LookAt Target diamond handles (magenta/orange)
    if (EnsureCachedDocView()) {
        const auto& doc = cachedDocOwner_.View();
        const auto ikTargets = GetIkTargetNodeIndices();
        const std::uint32_t abOff = doc.artboards.empty() ? 0u : doc.artboards[ActiveArtboardIndex()].nodesRange.offset;
        const std::uint32_t nodeCnt = static_cast<std::uint32_t>(worldMats.size());
        for (std::uint32_t tIdx : ikTargets) {
            if (tIdx >= worldMats.size()) continue;
            const float tx = worldMats[tIdx].tx;
            const float ty = worldMats[tIdx].ty;
            const float d = std::max(7.0f, handleLengthPx * 0.16f);
            const bool isSelectedTarget = (tIdx == selectedNodeIdx_);
            const StudioColor ikCol = isSelectedTarget
                ? StudioColor{1.0f, 0.55f, 0.15f, 1.0f}
                : StudioColor{0.95f, 0.30f, 0.85f, 0.95f};
            emitLine2D(tx, ty - d, tx + d, ty, ikCol, 0x3000u + tIdx);
            emitLine2D(tx + d, ty, tx, ty + d, ikCol, 0x3000u + tIdx);
            emitLine2D(tx, ty + d, tx - d, ty, ikCol, 0x3000u + tIdx);
            emitLine2D(tx - d, ty, tx, ty - d, ikCol, 0x3000u + tIdx);
            // Draw tether from constrained bone to IK target
            for (const auto& c : doc.constraints) {
                if (c.kind != aero::motion::MotionConstraintKind::IkTwoBone &&
                    c.kind != aero::motion::MotionConstraintKind::LookAt) {
                    continue;
                }
                const std::uint32_t cTarget = (c.targetNodeIdx >= abOff && (c.targetNodeIdx - abOff) < nodeCnt)
                    ? (c.targetNodeIdx - abOff)
                    : (c.targetNodeIdx < nodeCnt ? c.targetNodeIdx : MOTION_EDITOR_INVALID_INDEX);
                const std::uint32_t cOwner = (c.ownerNodeIdx >= abOff && (c.ownerNodeIdx - abOff) < nodeCnt)
                    ? (c.ownerNodeIdx - abOff)
                    : (c.ownerNodeIdx < nodeCnt ? c.ownerNodeIdx : MOTION_EDITOR_INVALID_INDEX);
                if (cTarget == tIdx && cOwner < worldMats.size()) {
                    emitLine2D(
                        worldMats[cOwner].tx, worldMats[cOwner].ty,
                        tx, ty,
                        StudioColor{0.95f, 0.45f, 0.85f, 0.55f},
                        0x3000u + tIdx);
                }
            }
        }
    }
}

} // namespace aero_studio
