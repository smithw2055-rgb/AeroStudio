#pragma once

#include "aero/motion/MotionBinaryCodec.hpp"
#include "aero_engine/anim2d/Anim2DAsset.hpp"
#include "aero_engine/anim2d/Anim2DRuntime.hpp"
#include "aero_studio/motion/motion_editor_c_api.h"
#include "aero/visual/VisualTree.hpp"
#include "aero_studio/bridge/StudioGizmoTypes.hpp"
#include "aero_studio/editors/Anim2DAuthoringController.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/editors/VisualGraphEditorController.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace aero::motion { struct MotionEvaluatedNodePose; }

namespace aero_studio {

enum class MotionDocumentFormat : std::uint8_t {
    Amob = 0u,
    Anim2D = 1u,
};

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
    float fps = 60.0f;
    std::uint8_t loopMode = 0u;
    std::uint32_t trackOffset = 0u;
    std::uint32_t trackCount = 0u;
    std::uint32_t eventOffset = 0u;
    std::uint32_t eventCount = 0u;
    std::string name;
    std::string groupName;
};

struct MotionSpriteFrameView {
    std::uint32_t index = 0u;
    std::uint32_t ownerNodeIndex = MOTION_EDITOR_INVALID_INDEX;
    float pivotX = 0.5f;
    float pivotY = 0.5f;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    std::uint8_t flipFlags = 0u;
    std::string textureUri;
    std::string sliceName;
};

struct MotionTrackView {
    std::uint32_t globalIndex = 0u;
    std::uint32_t localIndex = 0u;
    std::uint32_t targetNodeIndex = MOTION_EDITOR_INVALID_INDEX;
    std::string targetNodeName;
    std::uint16_t propTarget = 0u;
    bool vertexAnimation = false;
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

struct MotionArtboardView { std::uint32_t index=0u; std::string name; };
struct MotionStateMachineView { std::uint32_t index=MOTION_EDITOR_INVALID_INDEX; std::string name; };

struct MotionShapeListenerView {
    std::uint32_t index = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t stateMachineIndex = 0u;
    std::uint32_t inputIndex = MOTION_EDITOR_INVALID_INDEX;
    std::uint8_t eventType = 0u;
    std::uint8_t actionType = 0u;
    float value = 0.0f;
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
    bool enabled = true;
    std::uint8_t blendMode = 0u; // 0=Override, 1=Additive
    bool stateFinished = false;
    std::string layerName;
    std::string currentStateName;
    std::string resolvedClipName;
    std::vector<std::string> trackMask;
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

    // Document lifecycle, blank creation, Rive import, and AMOB / Anim2D export
    bool CreateBlankDocument(
        std::string_view artboardName = "MainArtboard",
        float width = 512.0f,
        float height = 512.0f,
        std::string* outError = nullptr);
    bool CreateBlankAnim2dDocument(
        std::string_view actorName = "NewActor2D",
        float pixelsPerUnit = 100.0f,
        float defaultFps = 12.0f,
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
    bool LoadAnim2dFile(
        const std::filesystem::path& path,
        std::string* outError = nullptr);
    bool LoadAnim2dText(
        std::string_view text,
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
    bool SaveAnim2dFile(const std::filesystem::path& path = {}, std::string* outError = nullptr);

    // Optional live attach to an in-process AeroGUI2 VisualWorld MotionScene node
    bool AttachToVisualNode(aero::VisualWorld* world, aero::VisualNodeId motionNodeId) noexcept;
    void DetachLive() noexcept;
    void Unload() noexcept;

    [[nodiscard]] bool IsLoaded() const noexcept { return loaded_; }
    [[nodiscard]] MotionDocumentFormat ActiveFormat() const noexcept { return activeFormat_; }
    [[nodiscard]] bool IsAnim2d() const noexcept { return activeFormat_ == MotionDocumentFormat::Anim2D; }
    [[nodiscard]] const aero_engine::anim2d::Anim2DControllerAsset* GetAnim2DAsset() const noexcept {
        return (activeFormat_ == MotionDocumentFormat::Anim2D) ? anim2dAsset_.get() : nullptr;
    }
    [[nodiscard]] const aero_engine::anim2d::Anim2DEvaluatedPose* GetAnim2DEvaluatedPose() const noexcept;
    [[nodiscard]] std::int32_t Anim2DDirectionIndex() const noexcept { return anim2dDir32_; }
    bool SetAnim2DDirectionIndex(std::int32_t dir32);
    [[nodiscard]] std::uint64_t PatchRevision() const noexcept {
        return IsAnim2d() ? anim2dPatchRevision_ : GetSummary().patchRevision;
    }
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
    [[nodiscard]] std::uint32_t ResolveStatePreviewClipIndex(std::uint32_t layerIdx, std::uint32_t stateLocalIdx) const;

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
    [[nodiscard]] bool IsScrubPoseActive() const noexcept { return scrubPoseActive_; }
    [[nodiscard]] std::uint32_t ScrubClipIndex() const noexcept { return scrubClipIdx_; }
    [[nodiscard]] float ScrubTimeSec() const noexcept { return scrubTimeSec_; }
    void ClearScrubPose() noexcept { scrubPoseActive_ = false; }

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
    [[nodiscard]] std::vector<motion_editor_vector_point_t> GetVectorPoints(std::uint32_t nodeLocalIdx) const;
    bool PatchVectorPointLive(std::uint32_t nodeLocalIdx, const motion_editor_vector_point_t& point);
    [[nodiscard]] bool IsVectorPointPathClosed(std::uint32_t nodeLocalIdx, std::uint32_t pathIndex) const;
    // startVertexIndex + 1 is the new point, including the last-to-first seam.
    bool SplitVectorSegment(std::uint32_t nodeLocalIdx, std::uint32_t pathIndex,
                            std::uint32_t startVertexIndex, float t, std::string* outError = nullptr);
    bool RemoveVectorPoint(std::uint32_t nodeLocalIdx, std::uint32_t pathIndex,
                           std::uint32_t vertexIndex, std::string* outError = nullptr);
    bool AddVectorPath(
        const std::vector<motion_editor_path_anchor_t>& anchors,
        bool closed,
        std::uint32_t* outNodeLocalIdx = nullptr,
        std::string* outError = nullptr);

    struct TextView {
        std::string text;
        std::string fontFamily;
        float fontSize=24.0f;
        std::uint32_t argb=0xff202020u;
        std::uint16_t fontWeight=400u;
        std::uint8_t anchor=0u;
        bool italic=false;
        bool pathAttached=false;
        bool pathOffsetIsPercent=false;
        bool pathReversed=false;
        float pathStartOffset=0.0f;
    };
    bool GetText(std::uint32_t nodeLocalIdx,TextView& out) const;
    bool AddText(std::uint32_t parentNodeIndex,std::string_view name,const TextView& text,
        float x,float y,std::uint32_t* outNodeIndex=nullptr);
    bool SetText(std::uint32_t nodeLocalIdx,const TextView& text);

    bool AddNode(
        std::uint32_t parentLocalIdx,
        std::uint8_t kind,
        std::string_view name = "Bone",
        float x = 0.0f,
        float y = 0.0f,
        float boneLength = 36.0f,
        std::uint32_t* outNodeLocalIdx = nullptr);
    bool RemoveNode(std::uint32_t nodeLocalIdx);
    // Point-based .amob vector skinning. Auto-bind creates up to two influences per point.
    bool SetVectorBoneBinding(std::uint32_t nodeLocalIdx, bool bind, std::string* outError = nullptr);
    bool RenameNode(std::uint32_t nodeLocalIdx, std::string_view newName);
    bool ReparentNode(std::uint32_t nodeLocalIdx, std::uint32_t newParentLocalIdx);
    bool CanUseAsVectorMask(std::uint32_t sourceLocalIdx) const;
    bool HasVectorMasks() const;
    // Invalid source clears the target's clip; geometry and visibility stay editable.
    bool SetVectorMask(std::uint32_t targetLocalIdx, std::uint32_t sourceLocalIdx);

    struct MotionVertexWeight { std::uint32_t paletteIndex=0u; std::uint32_t boneNodeIndex=MOTION_EDITOR_INVALID_INDEX; float weight=0.0f; };
    std::vector<MotionVertexWeight> GetVectorVertexWeights(std::uint32_t node,std::uint32_t path,std::uint32_t vertex) const;
    bool SetVectorVertexWeight(std::uint32_t node,std::uint32_t path,std::uint32_t vertex,std::uint32_t paletteIndex,float normalizedWeight);
    struct MotionMeshPoint { float x=0.0f, y=0.0f, u=0.0f, v=0.0f; };
    bool AddImageMesh(std::uint32_t parentNodeIndex, std::string_view name, std::string_view texturePath,
        float x, float y, float width, float height, std::uint32_t* outNodeLocalIdx=nullptr);
    std::vector<MotionMeshPoint> GetImageMeshPoints(std::uint32_t nodeIndex, std::uint32_t meshIndex=0) const;
    std::vector<std::uint16_t> GetImageMeshTriangles(std::uint32_t nodeIndex, std::uint32_t meshIndex=0) const;
    bool SubdivideImageMeshTriangle(std::uint32_t nodeIndex, std::uint32_t meshIndex, std::uint32_t triangleIndex);
    bool SetImageMeshPoint(std::uint32_t nodeIndex, std::uint32_t meshIndex, std::uint32_t vertexIndex, float x, float y);
    std::vector<MotionVertexWeight> GetImageMeshVertexWeights(std::uint32_t nodeIndex,
        std::uint32_t meshIndex, std::uint32_t vertexIndex) const;
    bool SetImageMeshVertexWeight(std::uint32_t nodeIndex, std::uint32_t meshIndex, std::uint32_t vertexIndex,
        std::uint32_t paletteIndex, float weight);
    bool BrushImageMeshWeights(std::uint32_t nodeIndex, std::uint32_t meshIndex, std::uint32_t paletteIndex,
        float x, float y, float radius, float delta);
    bool BrushImageMeshWeightStroke(std::uint32_t nodeIndex,std::uint32_t meshIndex,std::uint32_t paletteIndex,
        const std::vector<MotionMeshPoint>& samples,float radius,float delta);
    bool RemoveImageMeshInteriorPoint(std::uint32_t nodeIndex,std::uint32_t meshIndex,std::uint32_t vertexIndex);
    bool SplitImageMeshEdge(std::uint32_t node,std::uint32_t meshIndex,std::uint32_t a,std::uint32_t b,float t,
        std::uint32_t* outVertex=nullptr);
    bool RemoveImageMeshBoundaryPoint(std::uint32_t node,std::uint32_t meshIndex,std::uint32_t vertex);
    bool RemoveAndRetriangulateImageMeshVertex(std::uint32_t node,std::uint32_t meshIndex,std::uint32_t vertex);
    bool UnwrapImageMeshPlanar(std::uint32_t node,std::uint32_t meshIndex);
    bool UnwrapImageMeshWithSeams(std::uint32_t node,std::uint32_t meshIndex,
        const std::vector<std::pair<std::uint32_t,std::uint32_t>>& seams);
    bool SetImageMeshPointUv(std::uint32_t node,std::uint32_t meshIndex,std::uint32_t vertex,float u,float v);
    bool OptimizeImageMeshTriangulation(std::uint32_t node,std::uint32_t meshIndex,std::uint32_t* outFlipCount=nullptr);
    bool InsertImageMeshFacePoint(std::uint32_t nodeIndex,std::uint32_t meshIndex,std::uint32_t triangleIndex,
        float barycentricB,float barycentricC);
    struct MotionVectorPaintInfo {
        std::uint32_t index=MOTION_EDITOR_INVALID_INDEX;
        bool stroke=false, enabled=true;
        std::uint8_t style=0u;
        std::uint32_t argb=0xFFFFFFFFu;
        float opacity=1.0f, width=1.0f, x0=0.0f, y0=0.0f, x1=1.0f, y1=0.0f;
        std::vector<std::pair<float,std::uint32_t>> stops;
    };
    std::vector<MotionVectorPaintInfo> GetMotionVectorPaints(std::uint32_t node) const;
    bool UpsertMotionVectorPaint(std::uint32_t node,const MotionVectorPaintInfo& paint);
    bool RemoveMotionVectorPaint(std::uint32_t node,std::uint32_t paintIndex);
    bool MoveMotionVectorPaint(std::uint32_t node,std::uint32_t paintIndex,int direction);
    [[nodiscard]] std::vector<MotionArtboardView> GetArtboards() const;
    [[nodiscard]] std::vector<MotionStateMachineView> GetStateMachines() const;
    [[nodiscard]] std::uint32_t ActiveArtboardIndex() const;
    [[nodiscard]] std::uint32_t ActiveStateMachineIndex() const;
    bool SelectArtboard(std::uint32_t artboardIndex);
    bool SelectStateMachine(std::uint32_t machineGlobalIndex);
    struct MotionNestedArtboardView {
        std::uint32_t artboardIndex=MOTION_EDITOR_INVALID_INDEX;
        std::uint32_t driverIndex=MOTION_EDITOR_INVALID_INDEX; // source-board-local
        std::uint8_t driverKind=0u; // 0 default, 1 machine, 2 clip, 3 imported time remap (read-only)
        float speed=1.0f;
        bool playing=true;
    };
    bool GetNestedArtboard(std::uint32_t node,MotionNestedArtboardView& out) const;
    bool AddNestedArtboard(std::uint32_t artboardIndex,std::string_view name,
        std::uint32_t parentNodeIndex,std::uint32_t* outNodeIndex=nullptr);
    bool SetNestedArtboard(std::uint32_t node,const MotionNestedArtboardView& value);
    struct HostBindingView { std::string name; std::string input; std::uint32_t inputIndex; std::uint8_t kind; };
    std::vector<HostBindingView> GetHostBindings() const;
    bool SetHostBinding(std::string_view name,std::uint32_t inputIndex);
    bool RemoveHostBinding(std::string_view name);

    // Scene shape indices are artboard-local; machine indices are document-global.
    [[nodiscard]] std::vector<MotionShapeListenerView> GetShapeListeners(std::uint32_t shapeNodeIndex) const;
    bool UpsertShapeListener(std::uint32_t shapeNodeIndex, std::uint32_t stateMachineIndex,
        std::uint8_t eventType, std::uint8_t actionType, std::uint32_t inputIndex, float value,
        std::uint32_t replaceIndex = MOTION_EDITOR_INVALID_INDEX);
    bool RemoveShapeListener(std::uint32_t shapeNodeIndex, std::uint32_t listenerIndex);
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
        std::uint32_t* outClipIdx = nullptr,
        bool startEmptyVisualTrack = false);
    bool RemoveClip(std::uint32_t clipIdx);
    bool SetClipGroupAndFps(
        std::uint32_t clipIdx,
        std::string_view groupName,
        float fps);
    bool PatchClip(
        std::uint32_t clipIdx,
        std::string_view name,
        float durationSec,
        float fps,
        std::uint8_t loopMode,
        std::string_view groupName,
        std::string mergeKey = {});
    bool AppendSpriteFramesToClip(
        std::string_view slotNodeName,
        std::string_view clipName,
        std::string_view groupName,
        std::string_view textureUri,
        const std::vector<std::string>& sliceNames,
        float fps = 12.0f,
        std::uint32_t holdFrames = 1u,
        bool looping = true,
        std::uint32_t* outClipIdx = nullptr);
    bool AddStateMachine(
        std::string_view name = "StateMachine",
        std::uint32_t* outSmIdx = nullptr);
    bool AddState(
        std::uint32_t layerIdx = 0u,
        std::string_view name = "NewState",
        std::uint32_t clipIdx = MOTION_EDITOR_INVALID_INDEX,
        std::uint8_t kind = 3u,
        std::uint32_t* outStateLocalIdx = nullptr);
    bool PatchState(
        std::uint32_t layerIdx,
        std::uint32_t stateLocalIdx,
        std::string_view name,
        std::uint32_t clipIdx,
        std::uint8_t kind,
        bool makeEntry,
        std::string mergeKey = {});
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
    [[nodiscard]] std::vector<MotionSpriteFrameView> GetSpriteFrames() const;
    [[nodiscard]] std::vector<MotionTrackView> GetClipTracks(std::uint32_t clipIdx) const;
    [[nodiscard]] std::vector<MotionKeyframeView> GetTrackKeyframes(std::uint32_t trackGlobalIdx) const;
    [[nodiscard]] std::vector<MotionEventKeyView> GetClipEventKeys(std::uint32_t clipIdx) const;
    [[nodiscard]] std::vector<MotionInputView> GetInputs() const;
    [[nodiscard]] std::vector<MotionColliderView> GetColliders() const;
    [[nodiscard]] std::vector<MotionWorldColliderView> QueryWorldColliders() const;
    [[nodiscard]] std::vector<MotionLayerRuntimeView> QueryLayerStates() const;
    [[nodiscard]] std::vector<MotionStateView> GetLayerStates(std::uint32_t layerIdx) const;
    [[nodiscard]] std::vector<std::pair<std::uint32_t, float>> GetStateBlendEntries(
        std::uint32_t layerIdx,
        std::uint32_t stateLocalIdx) const;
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

    // Engine-native .anim2d v3 authoring APIs (Actor2D root, slots/skins/equips, 4-group single-cycle tracks, multi-layer SM)
    [[nodiscard]] const std::string& Anim2DPreviewSkin() const noexcept { return anim2dPreviewSkin_; }
    bool SetPreviewSkinAnim2D(std::string_view skinName);
    bool PatchActorPropsAnim2D(
        std::string_view name,
        std::string_view defaultState,
        std::string_view defaultSlot,
        std::string_view defaultSkin,
        std::string_view controllerScript,
        float pixelsPerUnit,
        float defaultFps,
        bool ySortDefault,
        bool hasBodyBox,
        float bodyHalfW,
        float bodyHalfH,
        float bodyOffsetX,
        float bodyOffsetY,
        std::string mergeKey = {});
    bool SetControllerScriptAnim2D(std::string_view scriptPath);
    bool AddOrPatchSlotAnim2D(
        std::string_view name,
        std::string_view baseColorPath,
        std::string_view normalMapPath,
        std::string_view emissiveMapPath,
        std::string_view maskMapPath,
        bool packedSpriteMaps,
        bool lit2D,
        bool useMaskTint,
        std::uint8_t blendMode,
        bool baseIsSlicedAtlas = false);
    bool RemoveSlotAnim2D(std::uint32_t slotIdx);
    bool AddOrPatchSkinAnim2D(
        std::string_view skinName,
        std::string_view slotName,
        std::string_view baseColorPath,
        std::string_view normalMapPath = {},
        std::string_view emissiveMapPath = {});
    bool RemoveSkinAnim2D(std::uint32_t skinIdx);
    bool AddOrPatchEquipAnim2D(
        std::uint32_t equipIdxOrInvalid,
        const aero_engine::anim2d::Anim2DEquipDef& eq,
        std::uint32_t* outIdx = nullptr);
    bool RemoveEquipAnim2D(std::uint32_t equipIdx);

    // Animation (Clip) CRUD & single-cycle direction queries
    bool PatchClipAnim2D(
        std::uint32_t clipIdx,
        std::string_view name,
        std::string_view groupName,
        std::string_view defaultSlot,
        std::uint8_t dirMode,
        std::uint8_t loopMode,
        float fps);
    bool DuplicateClipAnim2D(std::uint32_t clipIdx, std::uint32_t* outClipIdx = nullptr);
    [[nodiscard]] std::uint32_t Anim2dFrameIndexAtTime(std::uint32_t clipIdx, float timeSec, std::uint32_t vtIdx = 0u) const;
    [[nodiscard]] float Anim2dFrameStartTime(std::uint32_t clipIdx, std::uint32_t frameIdx, std::uint32_t vtIdx = 0u) const;
    [[nodiscard]] std::uint32_t Anim2dCurrentDirSlot(std::uint32_t clipIdx) const;
    [[nodiscard]] bool Anim2dIsCurrentDirMirrored(std::uint32_t clipIdx) const;

    // Group 1: Visual Tracks (all tracks equal, single-cycle frame strips + sparse dirOverrides)
    bool AddVisualTrackAnim2D(std::uint32_t clipIdx, const aero_engine::anim2d::Anim2DVisualTrackDef& vt, std::uint32_t* outIdx = nullptr);
    bool PatchVisualTrackAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, const aero_engine::anim2d::Anim2DVisualTrackDef& vt, std::string mergeKey = {});
    bool DuplicateVisualTrackAnim2D(std::uint32_t srcClipIdx, std::uint32_t vtIdx, std::uint32_t dstClipIdx, std::uint32_t* outIdx = nullptr);
    bool RemoveVisualTrackAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx);
    bool MoveVisualTrackAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, int delta);
    bool InsertVisualFrameAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, std::uint32_t afterFrameIdx, std::uint32_t* outFrameIdx = nullptr);
    bool RemoveVisualFrameAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, std::uint32_t frameIdx);
    bool MoveVisualFrameAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, std::uint32_t fromIdx, std::uint32_t toIdx);
    bool SetVisualFrameDurationAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, std::uint32_t frameIdx, float durationSec, std::string mergeKey = {});
    bool PatchVisualFrameAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, std::uint32_t frameIdx, const aero_engine::anim2d::Anim2DVisualFrameDef& vf, std::string mergeKey = {});
    bool AppendSliceToVisualTrackAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, std::string_view sliceName, float durationSec = 0.0f);
    bool ApplyAtlasSlicesAnim2D(
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        const std::vector<std::string>& sliceNames,
        std::uint32_t replaceFromFrame,
        std::string_view slotName,
        float durationSec,
        bool autoPattern = false,
        std::uint32_t* outLastFrameIdx = nullptr);
    bool UpsertVisualDirOverrideAnim2D(
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        const aero_engine::anim2d::Anim2DVisualDirOverride& ov,
        std::string mergeKey = {});
    bool RemoveVisualDirOverrideAnim2D(
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        std::int32_t dirIndex,
        std::int32_t frameIndex);
    bool AutoGroupSlicesToClipsAnim2D(
        std::string_view slotName,
        std::string_view baseColorPath,
        std::string_view normalMapPath,
        std::string_view emissiveMapPath,
        const std::vector<std::string>& sliceNames,
        std::int32_t dirModeOverride = -1,
        float fps = 12.0f,
        std::uint32_t* outFirstClipIdx = nullptr);

    // Group 2: Mount Tracks (Hitbox / Hurtbox / Trigger / AnchorPoint + byDir dirKeys)
    bool AddMountAnim2D(std::uint32_t clipIdx, const aero_engine::anim2d::Anim2DMountDef& m, std::uint32_t* outIdx = nullptr);
    bool PatchMountAnim2D(std::uint32_t clipIdx, std::uint32_t mIdx, const aero_engine::anim2d::Anim2DMountDef& m, std::string mergeKey = {});
    bool DuplicateMountAnim2D(std::uint32_t srcClipIdx, std::uint32_t mIdx, std::uint32_t dstClipIdx, std::uint32_t* outIdx = nullptr);
    bool RemoveMountAnim2D(std::uint32_t clipIdx, std::uint32_t mIdx);
    bool MoveMountAnim2D(std::uint32_t clipIdx, std::uint32_t mIdx, int delta);
    bool UpsertMountDirKeyAnim2D(std::uint32_t clipIdx, std::uint32_t mIdx, const aero_engine::anim2d::Anim2DMountDirKey& dk, std::string mergeKey = {});
    bool RemoveMountDirKeyAnim2D(std::uint32_t clipIdx, std::uint32_t mIdx, std::int32_t dirIndex);

    // Group 3: Audio Tracks
    bool AddAudioAnim2D(std::uint32_t clipIdx, const aero_engine::anim2d::Anim2DAudioDef& au, std::uint32_t* outIdx = nullptr);
    bool PatchAudioAnim2D(std::uint32_t clipIdx, std::uint32_t aIdx, const aero_engine::anim2d::Anim2DAudioDef& au, std::string mergeKey = {});
    bool DuplicateAudioAnim2D(std::uint32_t srcClipIdx, std::uint32_t aIdx, std::uint32_t dstClipIdx, std::uint32_t* outIdx = nullptr);
    bool RemoveAudioAnim2D(std::uint32_t clipIdx, std::uint32_t aIdx);
    bool MoveAudioAnim2D(std::uint32_t clipIdx, std::uint32_t aIdx, int delta);

    // Group 4: Event & Combat Window Tracks
    bool AddEventKeyFullAnim2D(std::uint32_t clipIdx, const aero_engine::anim2d::Anim2DEventKey& ev, std::uint32_t* outIdx = nullptr);
    bool PatchEventKeyFullAnim2D(std::uint32_t clipIdx, std::uint32_t evIdx, const aero_engine::anim2d::Anim2DEventKey& ev, std::string mergeKey = {});
    bool Anim2dPatchEventKey(std::uint32_t clipIdx, std::uint32_t eventLocalIdx, const motion_editor_event_key_t& ev);
    bool MoveEventKeyAnim2D(std::uint32_t clipIdx, std::uint32_t evIdx, int delta);
    bool AddWindowAnim2D(std::uint32_t clipIdx, const aero_engine::anim2d::Anim2DWindowDef& w, std::uint32_t* outIdx = nullptr);
    bool PatchWindowAnim2D(std::uint32_t clipIdx, std::uint32_t wIdx, const aero_engine::anim2d::Anim2DWindowDef& w, std::string mergeKey = {});
    bool RemoveWindowAnim2D(std::uint32_t clipIdx, std::uint32_t wIdx);
    bool MoveWindowAnim2D(std::uint32_t clipIdx, std::uint32_t wIdx, int delta);

    // Unified per-track flags & keyframes (kind: "visual" | "mount" | "audio" | "event" | "window")
    bool SetTrackVisibilityAnim2D(std::uint32_t clipIdx, std::string_view kind, std::uint32_t idx, bool visible);
    bool SetTrackLockedAnim2D(std::uint32_t clipIdx, std::string_view kind, std::uint32_t idx, bool locked);
    bool UpsertTrackKeyframeAnim2D(
        std::uint32_t clipIdx,
        std::string_view kind,
        std::uint32_t idx,
        float timeSec,
        const aero_engine::anim2d::Anim2DTrackKeyframe& kf,
        std::int32_t* outKeyIdx = nullptr,
        std::string mergeKey = {});
    bool PatchTrackKeyframeAnim2D(
        std::uint32_t clipIdx,
        std::string_view kind,
        std::uint32_t idx,
        std::uint32_t kfIdx,
        const aero_engine::anim2d::Anim2DTrackKeyframe& kf,
        std::string mergeKey = {});
    bool RemoveTrackKeyframeAnim2D(
        std::uint32_t clipIdx,
        std::string_view kind,
        std::uint32_t idx,
        std::uint32_t kfIdx);

    // Multi-Layer State Machine (track_mask) & BlendSpace2D authoring APIs
    bool EnsureTwoLayersAnim2D();
    bool AddLayerAnim2D(
        std::string_view name,
        std::uint8_t blendMode = 1u,
        float weight = 1.0f,
        bool enabled = true,
        const std::vector<std::string>& trackMask = {},
        std::uint32_t* outLayerIdx = nullptr);
    bool RemoveLayerAnim2D(std::uint32_t layerIdx);
    bool SetLayerConfigAnim2D(std::uint32_t layerIdx, bool enabled, float weight, std::uint8_t blendMode);
    bool SetLayerTrackMaskAnim2D(
        std::uint32_t layerIdx,
        const std::vector<std::string>& trackMask);
    bool AddBlendSpace2DStateAnim2D(
        std::uint32_t layerIdx,
        std::string_view name,
        std::string_view paramX,
        std::string_view paramY,
        float editorX = 240.0f,
        float editorY = 140.0f,
        std::uint32_t* outStateLocalIdx = nullptr);
    bool SetBlendSpace2DParamsAnim2D(
        std::uint32_t layerIdx,
        std::uint32_t stateIdx,
        std::string_view paramX,
        std::string_view paramY);
    bool AddOrPatchBlendPoint2DAnim2D(
        std::uint32_t layerIdx,
        std::uint32_t stateIdx,
        std::int32_t pointIdx,
        std::string_view clipName,
        float x,
        float y,
        bool flipX);
    bool RemoveBlendPoint2DAnim2D(
        std::uint32_t layerIdx,
        std::uint32_t stateIdx,
        std::uint32_t pointIdx);

    // ---- Anim2D v4 Pro Authoring (Delegated to Anim2DV4AuthoringService) ----
    bool UpsertVisualCurveKeyAnim2D(
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        aero_engine::anim2d::Anim2DCurveChannel channel,
        const aero_engine::anim2d::Anim2DCurveKey& key,
        std::string mergeKey = {},
        std::int32_t replaceKeyIndex = -1);
    bool RemoveVisualCurveKeyAnim2D(
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        aero_engine::anim2d::Anim2DCurveChannel channel,
        std::uint32_t keyIdx);
    bool UpsertRootMotionKeyAnim2D(
        std::uint32_t clipIdx,
        aero_engine::anim2d::Anim2DCurveChannel channel,
        const aero_engine::anim2d::Anim2DCurveKey& key,
        std::string mergeKey = {},
        std::int32_t replaceKeyIndex = -1);
    bool RemoveRootMotionKeyAnim2D(
        std::uint32_t clipIdx,
        aero_engine::anim2d::Anim2DCurveChannel channel,
        std::uint32_t keyIdx);
    bool BulkAlignTrackPivotsAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, float pivotX, float pivotY);
    bool BulkOffsetTrackFramesAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, float deltaX, float deltaY);
    bool BulkRetimeClipAnim2D(std::uint32_t clipIdx, float timeScale);
    bool BulkRetimeRangeAnim2D(std::uint32_t clipIdx, float rangeStartSec, float rangeEndSec, float timeScale);
    std::vector<aero_engine::anim2d::Anim2DFiredAudio> ConsumePendingPreviewAudiosAnim2D();
    bool UpsertSkinSlotOverrideAnim2D(std::string_view skinName, const aero_engine::anim2d::Anim2DSkinOverride& ov);
    bool RemoveSkinSlotOverrideAnim2D(std::string_view skinName, std::string_view slotName);
    bool AddSubStateMachineAnim2D(
        std::uint32_t layerIdx,
        std::string_view name,
        std::string_view entryChildName,
        std::string_view initialClipName,
        float editorX = 280.0f,
        float editorY = 240.0f,
        std::uint32_t* outSubSmIdx = nullptr);
    bool AddBlendSpace1DAnim2D(
        std::uint32_t layerIdx,
        std::string_view name,
        std::string_view paramX,
        float editorX = 280.0f,
        float editorY = 140.0f,
        std::uint32_t* outStateIdx = nullptr);
    bool PatchTransitionV4Anim2D(
        std::uint32_t layerIdx,
        std::uint32_t transitionLocalIdx,
        float fadeSec,
        std::int32_t priority,
        aero_engine::anim2d::Anim2DInterruptSource interruptSource,
        bool hasExitTime,
        float exitTimeNormalized);
    bool AddWindowConditionAnim2D(
        std::uint32_t layerIdx,
        std::uint32_t transitionLocalIdx,
        aero_engine::anim2d::Anim2DWindowKind kind,
        std::string_view tag);
    bool SetRuntimeLayerWeightAnim2D(std::uint32_t layerIdx, float weight);
    bool SetClipV4PropsAnim2D(std::uint32_t clipIdx, float explicitDurationSec, bool hasRootMotion);
    void SetAnim2dWorkArea(bool enabled, float startSec, float endSec);
    [[nodiscard]] Anim2DV4AuthoringService::WorkAreaRange GetAnim2dWorkArea() const noexcept { return anim2dWorkArea_; }
    void SetAnim2dOnionSkinConfig(const Anim2DV4AuthoringService::OnionSkinConfig& cfg) noexcept { anim2dOnionSkinConfig_ = cfg; }
    [[nodiscard]] const Anim2DV4AuthoringService::OnionSkinConfig& GetAnim2dOnionSkinConfig() const noexcept { return anim2dOnionSkinConfig_; }
    void SetAnim2dStageGuides(const Anim2DV4AuthoringService::StageGuideConfig& cfg) noexcept { anim2dStageGuides_ = cfg; }
    [[nodiscard]] const Anim2DV4AuthoringService::StageGuideConfig& GetAnim2dStageGuides() const noexcept { return anim2dStageGuides_; }
    void SetAnim2dActiveSubSm(std::string_view subSmName) { anim2dActiveSubSmName_ = std::string(subSmName); }
    [[nodiscard]] const std::string& GetAnim2dActiveSubSm() const noexcept { return anim2dActiveSubSmName_; }
    void BeginAnim2dLiveDrag();
    void EndAnim2dLiveDrag(std::string description);
    bool ApplyBlendSpace2DPresetAnim2D(
        std::uint32_t layerIdx,
        std::uint32_t stateIdx,
        std::uint8_t presetKind); // 0=4-Dir, 1=8-Dir, 2=2-Dir FlipX

    struct VectorAppearance {
        bool hasFill = false;
        bool hasStroke = false;
        std::uint32_t fillArgb = 0u;
        std::uint32_t strokeArgb = 0u;
        float strokeWidth = 0.0f;
    };
    [[nodiscard]] VectorAppearance GetVectorAppearance(std::uint32_t node, bool atPlayhead) const;
    bool EditVectorAppearance(std::uint32_t node, aero::motion::MotionPropTarget property,
                              float scalar, std::uint32_t argb, bool keyframe);

    bool CanAnimateVectorPoint(std::uint32_t node, std::uint32_t path, std::uint32_t point) const;
    bool MoveValueCurveKeys(std::uint32_t clipLocal,
        const std::vector<std::pair<std::uint32_t,std::uint32_t>>& selected,float delta,
        std::vector<std::pair<std::uint32_t,std::uint32_t>>& remapped);
    [[nodiscard]] std::vector<motion_editor_vector_point_t> SampleVectorPoints(
        std::uint32_t node, std::vector<aero::motion::MotionMat2D>* mats = nullptr) const;
    bool KeyVectorPoint(std::uint32_t node, const motion_editor_vector_point_t& point);

    // 2D Viewport geometry, node picking, and Gizmo hit-test/overlay builder (artboard space)
    bool GetArtboardSize(float& outWidth, float& outHeight) const;
    bool ComputeNodeWorldMatrices(std::vector<aero::motion::MotionMat2D>& outWorldMats) const;
    struct MotionVectorCanvasBounds {
        float left=0.0f, top=0.0f, right=0.0f, bottom=0.0f;
        aero::motion::MotionMat2D transform{};
        bool skinned=false;
    };
    [[nodiscard]] std::uint32_t PickVectorNodeAtArtboardPoint(float x,float y,float toleranceArt=2.0f) const;
    [[nodiscard]] static std::uint32_t PickEvaluatedVectorNodeAtArtboardPoint(float x,float y,float tolerance,
        const aero::motion::MotionDocumentView& doc,std::uint32_t artboardIndex,
        aero::motion::ConstSpan<aero::motion::MotionEvaluatedNodePose> poses,
        const std::vector<aero::motion::MotionMat2D>& world, std::uint32_t activeMachineIdx = MOTION_EDITOR_INVALID_INDEX);
    [[nodiscard]] bool GetVectorCanvasBounds(std::uint32_t idx,MotionVectorCanvasBounds& out) const;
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
        float handleLengthPx = 56.0f,
        const std::vector<aero::motion::MotionMat2D>* worldMatsOverride = nullptr) const;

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
    bool EditVectorPointTopology(std::uint32_t nodeLocalIdx, std::uint32_t pathIndex,
                                 std::uint32_t vertexIndex, const float* splitT, std::string* outError);
    bool RestoreAmobSnapshot(const std::vector<std::uint8_t>& bytes);
    bool CommitAmobSnapshotChange(
        std::string description,
        std::vector<std::uint8_t> beforeBytes,
        std::vector<std::uint8_t> afterBytes,
        std::string mergeKey = {});

    // .anim2d authoring bridge helpers (implemented in Anim2DAuthoringBridge.cpp)
    bool Anim2dCommitAsset(
        std::string description,
        aero_engine::anim2d::Anim2DControllerAsset nextAsset,
        std::shared_ptr<const aero_engine::anim2d::Anim2DControllerAsset> beforeAsset = nullptr,
        std::string mergeKey = {});
    bool Anim2dRestoreAsset(std::shared_ptr<const aero_engine::anim2d::Anim2DControllerAsset> assetSnapshot);
    bool Anim2dPatchNodeRestTransformLive(
        std::uint32_t nodeLocalIdx,
        float x,
        float y,
        float rotationRad,
        float scaleX,
        float scaleY,
        bool hidden);
    void Anim2dRebuildRuntime();
    bool Anim2dStep(float dtSec, std::vector<MotionEventKeyView>* outFiredEvents);
    bool Anim2dScrubClip(std::uint32_t clipIdx, float timeSec);
    bool Anim2dSelectClip(std::uint32_t clipIdx);
    bool Anim2dSetInputFloat(std::uint32_t inputIdx, float value);
    bool Anim2dSetInputFloatByName(std::string_view name, float value);
    bool Anim2dFireTrigger(std::uint32_t inputIdx);
    bool Anim2dFireTriggerByName(std::string_view name);
    bool Anim2dForceStateTransition(std::uint32_t layerIdx, std::uint32_t targetStateIdx);
    [[nodiscard]] MotionSummaryView Anim2dGetSummary() const;
    [[nodiscard]] std::vector<MotionNodeView> Anim2dGetNodes() const;
    [[nodiscard]] std::vector<motion_editor_node_pose_t> Anim2dGetEvaluatedNodes() const;
    [[nodiscard]] std::vector<MotionClipView> Anim2dGetClips() const;
    [[nodiscard]] std::vector<MotionSpriteFrameView> Anim2dGetSpriteFrames() const;
    [[nodiscard]] std::vector<MotionTrackView> Anim2dGetClipTracks(std::uint32_t clipIdx) const;
    [[nodiscard]] std::vector<MotionKeyframeView> Anim2dGetTrackKeyframes(std::uint32_t trackGlobalIdx) const;
    [[nodiscard]] std::vector<MotionEventKeyView> Anim2dGetClipEventKeys(std::uint32_t clipIdx) const;
    bool Anim2dAddTrack(std::uint32_t clipIdx, std::uint32_t targetNodeLocalIdx, std::uint32_t* outTrackGlobalIdx);
    bool Anim2dAddKeyframe(std::uint32_t trackGlobalIdx, const motion_editor_keyframe_t& kf, std::uint32_t* outGlobalIdx);
    bool Anim2dRemoveKeyframe(std::uint32_t trackGlobalIdx, std::uint32_t keyframeLocalIdx);
    bool Anim2dAutoKeyNodeTransform(std::uint32_t nodeLocalIdx, float timeSec);
    [[nodiscard]] std::vector<MotionInputView> Anim2dGetInputs() const;
    [[nodiscard]] std::vector<MotionColliderView> Anim2dGetColliders() const;
    [[nodiscard]] std::vector<MotionWorldColliderView> Anim2dQueryWorldColliders() const;
    [[nodiscard]] std::vector<MotionLayerRuntimeView> Anim2dQueryLayerStates() const;
    [[nodiscard]] std::vector<MotionStateView> Anim2dGetLayerStates(std::uint32_t layerIdx) const;
    [[nodiscard]] std::vector<MotionTransitionView> Anim2dGetLayerTransitions(std::uint32_t layerIdx) const;
    [[nodiscard]] std::vector<MotionConditionView> Anim2dGetTransitionConditions(std::uint32_t transitionGlobalIdx) const;
    [[nodiscard]] MotionGraphProjection Anim2dBuildStateMachineGraphView(std::uint32_t layerIdx) const;
    bool CommitShapeListenerEdit(const aero::motion::MotionDocumentBuilder& builder, std::string description);
    bool CommitVectorPaintStackEdit(const aero::motion::MotionDocumentBuilder& builder, std::string description);
    bool Anim2dGetArtboardSize(float& outWidth, float& outHeight) const;
    bool Anim2dComputeNodeWorldMatrices(std::vector<aero::motion::MotionMat2D>& outWorldMats) const;
    bool Anim2dAddNode(std::string_view name, float x, float y, std::uint32_t* outNodeLocalIdx);
    bool Anim2dRemoveNode(std::uint32_t nodeLocalIdx);
    bool Anim2dRenameNode(std::uint32_t nodeLocalIdx, std::string_view newName);
    bool Anim2dReparentNode(std::uint32_t nodeLocalIdx, std::uint32_t newParentLocalIdx);
    bool Anim2dPatchNodeRestTransform(std::uint32_t nodeLocalIdx, float x, float y, float rotationRad, float scaleX, float scaleY, bool hidden, std::string mergeKey);
    bool Anim2dAddClip(std::string_view name, float durationSec, std::uint8_t loopMode, std::uint32_t* outClipIdx,
                      bool startEmptyVisualTrack);
    bool Anim2dRemoveClip(std::uint32_t clipIdx);
    bool Anim2dPatchClip(std::uint32_t clipIdx, std::string_view name, float durationSec, float fps, std::uint8_t loopMode, std::string_view groupName, std::string mergeKey);
    bool Anim2dAddEventKey(std::uint32_t clipIdx, const motion_editor_event_key_t& ev);
    bool Anim2dRemoveEventKey(std::uint32_t clipIdx, std::uint32_t eventLocalIdx);
    bool Anim2dAddCollider(const motion_editor_collider_t& col, std::uint32_t* outColliderIdx);
    bool Anim2dRemoveCollider(std::uint32_t colliderIdx);
    bool Anim2dPatchCollider(std::uint32_t colliderIdx, const motion_editor_collider_t& col, std::string mergeKey);
    bool Anim2dAddStateMachine(std::string_view name, std::uint32_t* outSmIdx);
    bool Anim2dAddState(std::uint32_t layerIdx, std::string_view name, std::uint32_t clipIdx, std::uint8_t kind, std::uint32_t* outStateLocalIdx);
    bool Anim2dPatchState(std::uint32_t layerIdx, std::uint32_t stateLocalIdx, std::string_view name, std::uint32_t clipIdx, std::uint8_t kind, bool makeEntry, std::string mergeKey);
    bool Anim2dRemoveState(std::uint32_t layerIdx, std::uint32_t stateLocalIdx);
    bool Anim2dAddStateTransition(std::uint32_t layerIdx, std::uint32_t fromStateIdx, std::uint32_t toStateIdx, float durationSec, std::uint32_t* outGlobalIdx);
    bool Anim2dRemoveStateTransition(std::uint32_t transitionGlobalIdx);
    bool Anim2dPatchTransition(std::uint32_t transitionGlobalIdx, const motion_editor_transition_patch_t& patch, std::string mergeKey);
    bool Anim2dAddInput(std::string_view name, std::uint8_t kind, float defaultValue, std::uint32_t* outInputIdx);
    bool Anim2dRemoveInput(std::uint32_t inputIdx);
    bool Anim2dAddTransitionCondition(std::uint32_t transitionGlobalIdx, std::uint32_t inputIdx, std::uint8_t op, float threshold);
    bool Anim2dRemoveTransitionCondition(std::uint32_t transitionGlobalIdx, std::uint32_t condLocalIdx);
    bool Anim2dPatchTransitionCondition(std::uint32_t condGlobalIdx, std::uint32_t inputIdx, std::uint8_t op, float threshold, std::string mergeKey);
    void Anim2dSetStateGraphNodePosition(std::uint32_t layerIdx, std::uint32_t stateIdx, float x, float y);

    EditorTransactionBus& transactionBus_;
    motion_editor_session_t session_ = nullptr;
    MotionDocumentFormat activeFormat_ = MotionDocumentFormat::Amob;
    std::shared_ptr<aero_engine::anim2d::Anim2DControllerAsset> anim2dAsset_;
    std::unique_ptr<aero_engine::anim2d::Anim2DRuntime> anim2dRuntime_;
    aero_engine::anim2d::Anim2DInstanceHandle anim2dInstance_{};
    std::int32_t anim2dDir32_ = 16;
    std::string anim2dPreviewSkin_;
    std::uint64_t anim2dPatchRevision_ = 0u;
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
    bool scrubPoseActive_ = false;
    std::uint32_t scrubClipIdx_ = 0u;
    float scrubTimeSec_ = 0.0f;
    float anim2dScrubRawTimeSec_ = 0.0f;
    std::vector<std::uint32_t> activeIkOverrideNodes_;
    std::unordered_map<std::uint64_t, std::pair<float, float>> stateGraphNodePositions_;
    std::filesystem::path activeFilePath_;
    std::vector<MotionDiagnosticView> lastDiagnostics_;

    bool liveDragActive_ = false;
    std::vector<std::uint8_t> liveDragBeforeBytes_;
    std::shared_ptr<const aero_engine::anim2d::Anim2DControllerAsset> anim2dLiveDragBefore_;
    Anim2DV4AuthoringService::WorkAreaRange anim2dWorkArea_{};
    Anim2DV4AuthoringService::OnionSkinConfig anim2dOnionSkinConfig_{};
    Anim2DV4AuthoringService::StageGuideConfig anim2dStageGuides_{};
    std::string anim2dActiveSubSmName_;
    std::vector<aero_engine::anim2d::Anim2DFiredAudio> anim2dPendingPreviewAudios_;

    // Revision-keyed zero-copy view cache (only refreshed when patch_revision changes)
    mutable std::uint64_t cachedViewRevision_ = ~0ull;
    mutable std::uint64_t cachedViewSchemaHash_ = 0ull;
    mutable aero::motion::MotionDocumentOwner cachedDocOwner_{};
};

} // namespace aero_studio
