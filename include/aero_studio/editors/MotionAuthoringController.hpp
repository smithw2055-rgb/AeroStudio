#pragma once

#include "aero/motion/MotionBinaryCodec.hpp"
#include "aero_studio/motion/motion_editor_c_api.h"
#include "aero/visual/VisualTree.hpp"
#include "aero_studio/bridge/StudioGizmoTypes.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/editors/VisualGraphEditorController.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace aero_studio {

struct MotionDiagnosticView {
    std::uint8_t severity = 0u; // 0=Info, 1=Warning, 2=Error
    std::uint32_t objectId = 0u;
    std::uint32_t typeKey = 0u;
    std::string message;
};

struct MotionSummaryView {
    std::uint32_t artboardCount = 0u;
    std::uint32_t nodeCount = 0u;
    std::uint32_t clipCount = 0u;
    std::uint32_t trackCount = 0u;
    std::uint32_t keyframeCount = 0u;
    std::uint32_t eventCount = 0u;
    std::uint32_t colliderCount = 0u;
    std::uint32_t stateMachineCount = 0u;
    std::uint32_t inputCount = 0u;
    std::uint32_t layerCount = 0u;
    std::uint64_t schemaHash64 = 0u;
    std::uint64_t patchRevision = 0u;
    std::uint8_t idleState = 0u;
    bool isAttachedLive = false;
};

struct MotionNodeView {
    std::uint32_t index = 0u;
    std::uint32_t parentIndex = MOTION_EDITOR_INVALID_INDEX;
    std::uint8_t kind = 0u;
    bool hidden = false;
    float x = 0.0f;
    float y = 0.0f;
    float rotationRad = 0.0f;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float opacity = 1.0f;
    std::string name;
};

struct MotionClipView {
    std::uint32_t index = 0u;
    float durationSec = 0.0f;
    std::uint8_t loopMode = 0u;
    std::uint32_t trackOffset = 0u;
    std::uint32_t trackCount = 0u;
    std::uint32_t eventOffset = 0u;
    std::uint32_t eventCount = 0u;
    std::string name;
};

struct MotionTrackView {
    std::uint32_t globalIndex = 0u;
    std::uint32_t localIndex = 0u;
    std::uint32_t targetNodeIndex = MOTION_EDITOR_INVALID_INDEX;
    std::string targetNodeName;
    std::uint16_t propTarget = 0u;
    std::string propTargetName;
    std::uint8_t valueKind = 0u;
    std::uint32_t keyframeOffset = 0u;
    std::uint32_t keyframeCount = 0u;
    float springStiffness = 0.0f;
    float springDamping = 0.0f;
    float springMass = 1.0f;
};

struct MotionKeyframeView {
    std::uint32_t globalIndex = 0u;
    std::uint32_t localIndex = 0u;
    float timeSec = 0.0f;
    float scalarValue = 0.0f;
    std::uint32_t rgbaOrU32 = 0u;
    std::uint8_t interpKind = 0u; // 0=Linear, 1=Hold, 2=CubicBezier, 3=WpfEasing, 4=Spring
    std::uint8_t wpfEaseKind = 0u;
    std::uint8_t wpfEaseMode = 0u;
    std::uint8_t easeParamMask = 0u;
    float p0 = 0.0f;
    float p1 = 0.0f;
    float p2 = 0.0f;
    float p3 = 0.0f;
};

struct MotionEventKeyView {
    std::uint32_t localIndex = 0u;
    float timeSec = 0.0f;
    std::int32_t eventId = 0;
    std::int32_t intArg = 0;
    float floatArg = 0.0f;
    std::string name;
    std::string stringArg;
};

struct MotionInputView {
    std::uint32_t index = 0u;
    std::uint8_t kind = 0u; // 0=Number, 1=Bool, 2=Trigger
    float defaultValue = 0.0f;
    float currentValue = 0.0f;
    std::string name;
};

struct MotionColliderView {
    std::uint32_t index = 0u;
    std::uint32_t boneNodeIndex = MOTION_EDITOR_INVALID_INDEX;
    std::string boneNodeName;
    std::uint8_t shape = 1u; // 0=Aabb, 1=Obb, 2=Circle, 3=Capsule
    std::uint8_t role = 0u;  // 0=Hitbox, 1=Hurtbox, 2=Trigger
    std::uint16_t layerMask = 1u;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float halfW = 16.0f;
    float halfH = 16.0f;
    float rotationRad = 0.0f;
    std::string name;
};

struct MotionWorldColliderView {
    std::uint32_t colliderIndex = 0u;
    std::uint32_t boneNodeIndex = MOTION_EDITOR_INVALID_INDEX;
    std::uint8_t shape = 1u;
    std::uint8_t role = 0u;
    std::uint16_t layerMask = 1u;
    float centerX = 0.0f;
    float centerY = 0.0f;
    float axisXX = 1.0f;
    float axisXY = 0.0f;
    float axisYX = 0.0f;
    float axisYY = 1.0f;
    float halfW = 0.0f;
    float halfH = 0.0f;
    float aabbMinX = 0.0f;
    float aabbMinY = 0.0f;
    float aabbMaxX = 0.0f;
    float aabbMaxY = 0.0f;
    std::string name;
};

struct MotionLayerRuntimeView {
    std::uint32_t layerIndex = 0u;
    std::uint32_t currentStateIndex = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t previousStateIndex = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t activeTransitionIndex = MOTION_EDITOR_INVALID_INDEX;
    float stateTimeSec = 0.0f;
    float previousStateTimeSec = 0.0f;
    float transitionElapsedSec = 0.0f;
    float transitionDurationSec = 0.0f;
    float blendAlpha = 0.0f;
    float layerWeight = 1.0f;
    bool stateFinished = false;
    std::string layerName;
    std::string currentStateName;
};

struct MotionStateView {
    std::uint32_t localIndex = 0u;
    std::uint8_t kind = 0u;
    std::uint32_t clipIndex = MOTION_EDITOR_INVALID_INDEX;
    std::string name;
    std::string kindLabel;
    bool isEntry = false;
};

struct MotionTransitionView {
    std::uint32_t globalIndex = 0u;
    std::uint32_t layerIndex = 0u;
    std::uint32_t fromStateIndex = 0u;
    std::uint32_t toStateIndex = 0u;
    float durationSec = 0.0f;
    float exitTimeNormalized = 1.0f;
    bool hasExitTime = false;
    bool canInterrupt = true;
    std::uint32_t conditionCount = 0u;
    std::string fromStateName;
    std::string toStateName;
    std::string label;
};

struct MotionConditionView {
    std::uint32_t globalIndex = 0u;
    std::uint32_t localIndex = 0u;
    std::uint32_t transitionGlobalIndex = 0u;
    std::uint32_t inputIndex = 0u;
    std::uint8_t op = 0u;
    float threshold = 0.0f;
    std::string inputName;
    std::string opLabel;
};

struct MotionGraphProjection {
    std::string stateMachineName;
    std::string layerName;
    std::uint32_t layerIndex = 0u;
    std::vector<VisualGraphViewNode> nodes;
    std::vector<VisualGraphViewLink> links;
};

// Domain controller for AeroMotion (.amob / .riv) authoring in AeroStudio ("统画布不统模型").
// Backed by AeroGUI::aerogui_motion_live_edit (`MotionEditor_*` C99 LivePatch ABI), projecting
// clips/tracks/F-curves/events into TimelineCanvas, StateMachine states/transitions + live
// active highlights into NodeGraphCanvas, and Hitbox/Hurtbox/Trigger + Inputs into Inspector.
class MotionAuthoringController {
public:
    explicit MotionAuthoringController(EditorTransactionBus& transactionBus);
    ~MotionAuthoringController();

    MotionAuthoringController(const MotionAuthoringController&) = delete;
    MotionAuthoringController& operator=(const MotionAuthoringController&) = delete;

    // Document lifecycle, blank creation, Rive import, and 64B-aligned AMOB export
    bool CreateBlankDocument(
        std::string_view artboardName = "MainArtboard",
        float width = 512.0f,
        float height = 512.0f,
        std::string* outError = nullptr);
    bool LoadAmobFile(
        const std::filesystem::path& path,
        std::uint32_t artboardIdx = 0u,
        std::uint32_t stateMachineIdx = 0u,
        std::string* outError = nullptr);
    bool LoadAmobBytes(
        const void* data,
        std::size_t byteSize,
        std::uint32_t artboardIdx = 0u,
        std::uint32_t stateMachineIdx = 0u,
        std::string* outError = nullptr);
    bool ImportRiveFile(
        const std::filesystem::path& path,
        std::uint32_t artboardIdx = 0u,
        std::uint32_t stateMachineIdx = 0u,
        std::vector<MotionDiagnosticView>* outDiags = nullptr,
        std::string* outError = nullptr);
    bool ImportRiveBytes(
        const void* data,
        std::size_t byteSize,
        std::uint32_t artboardIdx = 0u,
        std::uint32_t stateMachineIdx = 0u,
        std::vector<MotionDiagnosticView>* outDiags = nullptr,
        std::string* outError = nullptr);
    bool ExportAmobBytes(std::vector<std::uint8_t>& outBytes, std::string* outError = nullptr) const;
    bool SaveAmobFile(const std::filesystem::path& path = {}, std::string* outError = nullptr);

    // Optional live attach to an in-process AeroGUI2 VisualWorld MotionScene node
    bool AttachToVisualNode(aero::VisualWorld* world, aero::VisualNodeId motionNodeId) noexcept;
    void DetachLive() noexcept;
    void Unload() noexcept;

    [[nodiscard]] bool IsLoaded() const noexcept { return loaded_; }
    [[nodiscard]] motion_editor_session_t SessionHandle() const noexcept { return session_; }
    [[nodiscard]] const std::filesystem::path& ActiveFilePath() const noexcept { return activeFilePath_; }
    [[nodiscard]] const std::vector<MotionDiagnosticView>& LastImportDiagnostics() const noexcept { return lastDiagnostics_; }

    // Selection & playback transport
    bool SelectClip(std::uint32_t clipIdx);
    [[nodiscard]] std::uint32_t ActiveClipIndex() const noexcept { return activeClipIdx_; }
    bool SelectLocalTrack(std::uint32_t localTrackIdx);
    [[nodiscard]] std::uint32_t ActiveLocalTrackIndex() const noexcept { return activeLocalTrackIdx_; }
    bool SelectLayer(std::uint32_t layerIdx);
    [[nodiscard]] std::uint32_t ActiveLayerIndex() const noexcept { return activeLayerIdx_; }
    bool SelectNode(std::uint32_t nodeLocalIdx);
    void ClearNodeSelection() noexcept { selectedNodeIdx_ = MOTION_EDITOR_INVALID_INDEX; }
    [[nodiscard]] std::uint32_t SelectedNodeIndex() const noexcept { return selectedNodeIdx_; }
    bool SelectState(std::uint32_t stateLocalIdx);
    void ClearStateSelection() noexcept { selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX; }
    [[nodiscard]] std::uint32_t SelectedStateIndex() const noexcept { return selectedStateIdx_; }

    void Play();
    void Pause();
    void Stop();
    void SetSpeed(float speed);
    [[nodiscard]] bool IsPlaying() const noexcept { return playing_; }
    [[nodiscard]] float PlaybackSpeed() const noexcept { return speed_; }
    [[nodiscard]] float CurrentTime() const noexcept { return currentTimeSec_; }
    void SetAutoKeyEnabled(bool enabled) noexcept { autoKeyEnabled_ = enabled; }
    [[nodiscard]] bool IsAutoKeyEnabled() const noexcept { return autoKeyEnabled_; }

    bool Step(float dtSec, std::vector<MotionEventKeyView>* outFiredEvents = nullptr);
    bool ScrubActiveClip(float timeSec, std::vector<motion_editor_node_pose_t>* outPoses = nullptr);
    bool ScrubClip(std::uint32_t clipIdx, float timeSec, std::vector<motion_editor_node_pose_t>* outPoses = nullptr);

    // StateMachine controls & live probes
    bool SetInputFloat(std::uint32_t inputIdx, float value);
    bool SetInputFloatByName(std::string_view name, float value);
    bool FireTrigger(std::uint32_t inputIdx);
    bool FireTriggerByName(std::string_view name);
    bool ForceStateTransition(std::uint32_t layerIdx, std::uint32_t targetStateIdx, float overrideBlendSec = 0.15f);

    // 60fps CoW LivePatch drag session (zero-alloc during drag, single Undo entry on EndLiveDrag)
    bool BeginLiveDrag();
    bool PatchKeyframeLive(std::uint32_t keyframeGlobalIdx, const motion_editor_keyframe_t& kf);
    bool PatchNodeRestTransformLive(
        std::uint32_t nodeLocalIdx,
        float x,
        float y,
        float rotationRad,
        float scaleX,
        float scaleY,
        float opacity,
        bool hidden);
    bool EndLiveDrag(std::string description = "Drag Motion Keyframe");
    void CancelLiveDrag();
    [[nodiscard]] bool IsLiveDragActive() const noexcept { return liveDragActive_; }

    // Undoable edits via EditorTransactionBus (using atomic SwapAmobBytes preserving SM state)
    bool PatchKeyframe(
        std::uint32_t keyframeGlobalIdx,
        const motion_editor_keyframe_t& kf,
        std::string mergeKey = {});
    bool PatchTrackSpring(
        std::uint32_t trackGlobalIdx,
        float stiffness,
        float damping,
        float mass,
        std::string mergeKey = {});
    bool PatchNodeRestTransform(
        std::uint32_t nodeLocalIdx,
        float x,
        float y,
        float rotationRad,
        float scaleX,
        float scaleY,
        float opacity,
        bool hidden,
        std::string mergeKey = {});
    bool PatchTransition(
        std::uint32_t transitionGlobalIdx,
        const motion_editor_transition_patch_t& patch,
        std::string mergeKey = {});
    bool PatchCollider(
        std::uint32_t colliderIdx,
        const motion_editor_collider_t& col,
        std::string mergeKey = {});

    bool AddKeyframe(
        std::uint32_t trackGlobalIdx,
        const motion_editor_keyframe_t& kf,
        std::uint32_t* outGlobalIdx = nullptr);
    bool RemoveKeyframe(std::uint32_t trackGlobalIdx, std::uint32_t keyframeLocalIdx);
    bool AddEventKey(
        std::uint32_t clipIdx,
        const motion_editor_event_key_t& ev,
        std::uint32_t* outGlobalIdx = nullptr);
    bool RemoveEventKey(std::uint32_t clipIdx, std::uint32_t eventLocalIdx);
    bool AddCollider(const motion_editor_collider_t& col, std::uint32_t* outColliderIdx = nullptr);
    bool RemoveCollider(std::uint32_t colliderIdx);
    bool AddNode(
        std::uint32_t parentLocalIdx,
        std::uint8_t kind,
        std::string_view name = "Bone",
        float x = 0.0f,
        float y = 0.0f,
        float boneLength = 36.0f,
        std::uint32_t* outNodeLocalIdx = nullptr);
    bool RemoveNode(std::uint32_t nodeLocalIdx);
    bool RenameNode(std::uint32_t nodeLocalIdx, std::string_view newName);
    bool ReparentNode(std::uint32_t nodeLocalIdx, std::uint32_t newParentLocalIdx);
    bool AddIkConstraint(
        std::uint32_t upperNodeLocalIdx,
        std::uint32_t lowerNodeLocalIdx,
        std::uint32_t targetNodeLocalIdx,
        float strength = 1.0f,
        std::uint32_t* outConstraintIdx = nullptr);
    bool CreateAndBindIkRig(
        std::uint32_t selectedNodeLocalIdx,
        std::uint32_t* outTargetNodeLocalIdx = nullptr);
    bool AddTrack(
        std::uint32_t clipIdx,
        std::uint32_t targetNodeLocalIdx,
        std::uint16_t propTarget,
        std::uint32_t* outTrackGlobalIdx = nullptr);
    bool AutoKeyNodeTransform(std::uint32_t nodeLocalIdx, float timeSec);
    bool AddClip(
        std::string_view name = "NewClip",
        float durationSec = 1.0f,
        std::uint8_t loopMode = 1u,
        std::uint32_t* outClipIdx = nullptr);
    bool RemoveClip(std::uint32_t clipIdx);
    bool AddStateMachine(
        std::string_view name = "StateMachine",
        std::uint32_t* outSmIdx = nullptr);
    bool AddState(
        std::uint32_t layerIdx = 0u,
        std::string_view name = "NewState",
        std::uint32_t clipIdx = MOTION_EDITOR_INVALID_INDEX,
        std::uint8_t kind = 3u,
        std::uint32_t* outStateLocalIdx = nullptr);
    bool RemoveState(std::uint32_t layerIdx, std::uint32_t stateLocalIdx);
    bool AddStateTransition(
        std::uint32_t layerIdx,
        std::uint32_t fromStateIdx,
        std::uint32_t toStateIdx,
        float durationSec = 0.15f,
        std::uint32_t* outGlobalIdx = nullptr);
    bool RemoveStateTransition(std::uint32_t transitionGlobalIdx);

    bool AddInput(
        std::string_view name,
        std::uint8_t kind,
        float defaultValue = 0.0f,
        std::uint32_t* outInputIdx = nullptr);
    bool RemoveInput(std::uint32_t inputIdx);

    bool AddTransitionCondition(
        std::uint32_t transitionGlobalIdx,
        std::uint32_t inputIdx,
        std::uint8_t op,
        float threshold = 0.0f,
        std::uint32_t* outCondGlobalIdx = nullptr);
    bool RemoveTransitionCondition(std::uint32_t transitionGlobalIdx, std::uint32_t condLocalIdx);
    bool PatchTransitionCondition(
        std::uint32_t condGlobalIdx,
        std::uint32_t inputIdx,
        std::uint8_t op,
        float threshold,
        std::string mergeKey = {});

    // Live Bone IK / Constraint target overrides (non-destructive 60fps posing)
    bool SetIkTargetOverride(std::uint32_t nodeLocalIdx, float x, float y);
    bool ClearIkTargetOverride(std::uint32_t nodeLocalIdx);
    void ClearAllIkTargetOverrides();
    [[nodiscard]] const std::vector<std::uint32_t>& ActiveIkOverrideNodes() const noexcept { return activeIkOverrideNodes_; }
    [[nodiscard]] std::vector<std::uint32_t> GetIkTargetNodeIndices() const;
    [[nodiscard]] bool IsIkTargetNode(std::uint32_t nodeLocalIdx) const;
    [[nodiscard]] bool IsIkConstrainedOrTarget(std::uint32_t nodeLocalIdx) const;
    [[nodiscard]] std::uint32_t PickIkTargetAtArtboardPoint(
        float artboardX,
        float artboardY,
        float pickRadiusPx = 22.0f) const;
    void SetStateGraphNodePosition(std::uint32_t layerIdx, std::uint32_t stateIdx, float x, float y);

    // Readback queries (backed by MotionEditor_* C ABI + revision-cached document view)
    [[nodiscard]] MotionSummaryView GetSummary() const;
    [[nodiscard]] std::vector<MotionNodeView> GetNodes() const;
    [[nodiscard]] std::vector<motion_editor_node_pose_t> GetEvaluatedNodes() const;
    [[nodiscard]] std::vector<MotionClipView> GetClips() const;
    [[nodiscard]] std::vector<MotionTrackView> GetClipTracks(std::uint32_t clipIdx) const;
    [[nodiscard]] std::vector<MotionKeyframeView> GetTrackKeyframes(std::uint32_t trackGlobalIdx) const;
    [[nodiscard]] std::vector<MotionEventKeyView> GetClipEventKeys(std::uint32_t clipIdx) const;
    [[nodiscard]] std::vector<MotionInputView> GetInputs() const;
    [[nodiscard]] std::vector<MotionColliderView> GetColliders() const;
    [[nodiscard]] std::vector<MotionWorldColliderView> QueryWorldColliders() const;
    [[nodiscard]] std::vector<MotionLayerRuntimeView> QueryLayerStates() const;
    [[nodiscard]] std::vector<MotionStateView> GetLayerStates(std::uint32_t layerIdx) const;
    [[nodiscard]] std::vector<MotionTransitionView> GetLayerTransitions(std::uint32_t layerIdx) const;
    [[nodiscard]] std::vector<MotionConditionView> GetTransitionConditions(std::uint32_t transitionGlobalIdx) const;

    // TimelineCanvas F-Curve sampler (uses MotionEditor_SampleCubicBezier for Bezier segments)
    bool SampleTrackCurvePoints(
        std::uint32_t trackGlobalIdx,
        std::size_t sampleCount,
        std::vector<double>& outTimes,
        std::vector<float>& outValues) const;

    // NodeGraphCanvas projection for StateMachine layers/states/transitions + live active highlight
    [[nodiscard]] MotionGraphProjection BuildStateMachineGraphView(std::uint32_t layerIdx = 0u) const;

    // 2D Viewport geometry, node picking, and Gizmo hit-test/overlay builder (artboard space)
    bool GetArtboardSize(float& outWidth, float& outHeight) const;
    bool ComputeNodeWorldMatrices(std::vector<aero::motion::MotionMat2D>& outWorldMats) const;
    [[nodiscard]] std::uint32_t PickNodeAtArtboardPoint(
        float artboardX,
        float artboardY,
        float pickRadiusPx = 18.0f) const;
    [[nodiscard]] StudioGizmoAxis HitTestGizmoAtArtboardPoint(
        float artboardX,
        float artboardY,
        StudioGizmoMode mode,
        float handleLengthPx = 56.0f) const;
    void BuildViewportGizmos(
        StudioGizmoMode mode,
        StudioGizmoAxis hoveredAxis,
        StudioGizmoAxis activeAxis,
        bool showColliders,
        StudioGizmoDrawList& outGizmos,
        float handleLengthPx = 56.0f) const;

    [[nodiscard]] static std::string NodeKindDisplayName(std::uint8_t kind);
    [[nodiscard]] static std::string PropTargetDisplayName(std::uint16_t propTarget);
    [[nodiscard]] static std::string ColliderRoleDisplayName(std::uint8_t role);
    [[nodiscard]] static std::string ColliderShapeDisplayName(std::uint8_t shape);
    [[nodiscard]] static std::string CondOpDisplayName(std::uint8_t op);

private:
    bool EnsureCachedDocView() const;
    void InvalidateCachedDocView() const noexcept;
    void AutoSelectInitialNode();
    void ClampSelectionAndIndices();
    bool CaptureAmobSnapshot(std::vector<std::uint8_t>& outBytes) const;
    bool RestoreAmobSnapshot(const std::vector<std::uint8_t>& bytes);
    bool CommitAmobSnapshotChange(
        std::string description,
        std::vector<std::uint8_t> beforeBytes,
        std::vector<std::uint8_t> afterBytes,
        std::string mergeKey = {});

    EditorTransactionBus& transactionBus_;
    motion_editor_session_t session_ = nullptr;
    bool loaded_ = false;
    bool playing_ = false;
    bool autoKeyEnabled_ = false;
    float speed_ = 1.0f;
    float currentTimeSec_ = 0.0f;
    std::uint32_t activeClipIdx_ = 0u;
    std::uint32_t activeLocalTrackIdx_ = 0u;
    std::uint32_t activeLayerIdx_ = 0u;
    std::uint32_t selectedNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    std::vector<std::uint32_t> activeIkOverrideNodes_;
    std::unordered_map<std::uint64_t, std::pair<float, float>> stateGraphNodePositions_;
    std::filesystem::path activeFilePath_;
    std::vector<MotionDiagnosticView> lastDiagnostics_;

    bool liveDragActive_ = false;
    std::vector<std::uint8_t> liveDragBeforeBytes_;

    // Revision-keyed zero-copy view cache (only refreshed when patch_revision changes)
    mutable std::uint64_t cachedViewRevision_ = ~0ull;
    mutable std::uint64_t cachedViewSchemaHash_ = 0ull;
    mutable aero::motion::MotionDocumentOwner cachedDocOwner_{};
};

} // namespace aero_studio
