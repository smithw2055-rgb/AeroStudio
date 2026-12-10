#pragma once

#include "aero_engine/anim2d/Anim2DAsset.hpp"
#include "aero_engine/anim2d/Anim2DRuntime.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

// Granular UI sync bitmask (prevents 7-panel full rebuild storms on every drag/scrub)
enum class Anim2DSyncMask : std::uint32_t {
    None         = 0u,
    Navigator    = 1u << 0u,
    Stage        = 1u << 1u,
    Timeline     = 1u << 2u,
    StateMachine = 1u << 3u,
    Inspector    = 1u << 4u,
    Slices       = 1u << 5u,
    All          = 0x3Fu,
};

[[nodiscard]] inline constexpr Anim2DSyncMask operator|(Anim2DSyncMask a, Anim2DSyncMask b) noexcept {
    return static_cast<Anim2DSyncMask>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
}
[[nodiscard]] inline constexpr bool HasSyncFlag(Anim2DSyncMask mask, Anim2DSyncMask flag) noexcept {
    return (static_cast<std::uint32_t>(mask) & static_cast<std::uint32_t>(flag)) != 0u;
}

// ============================================================================
// Anim2DV4AuthoringService
// Standalone v4 authoring operations (curves, RootMotion, SubSM, BlendSpace1D,
// Spine-style Slot/Skin/Equip matrix, bulk pivot/retiming, A/B work-area loop,
// and live-drag coalescing) decoupled from legacy .amob MotionAuthoringController.
// ============================================================================
class Anim2DV4AuthoringService final {
public:
    // A/B Timeline Work-Area Loop Range
    struct WorkAreaRange {
        bool enabled = false;
        float startSec = 0.0f;
        float endSec = 0.0f;
    };

    // Multi-frame configurable Onion Skin settings (Aseprite/Spine grade)
    struct OnionSkinConfig {
        bool enabled = false;
        int prevFrames = 2;
        int nextFrames = 1;
        float baseOpacity = 0.36f;
        bool wrapLoop = true;
        bool drawInFront = false;
    };

    // Canvas guide overlays (pixel grid, ground baseline, safe reticle, checkerboard, GPU-parity lighting)
    struct StageGuideConfig {
        bool showCheckerboard = true;
        bool showPixelGrid = true;
        bool showGroundLine = true;
        bool showPivotCrosshair = true;
        bool showRootMotionTrail = true;
        bool useGpuPreviewHost = true;
        bool previewLighting = true;
    };

    // ---- Per-Channel Bezier Curve Editing ----
    static bool UpsertVisualCurveKey(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        aero_engine::anim2d::Anim2DCurveChannel channel,
        const aero_engine::anim2d::Anim2DCurveKey& key,
        std::int32_t replaceKeyIndex = -1);

    static bool RemoveVisualCurveKey(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        aero_engine::anim2d::Anim2DCurveChannel channel,
        std::uint32_t keyIdx);

    static bool UpsertRootMotionKey(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t clipIdx,
        aero_engine::anim2d::Anim2DCurveChannel channel,
        const aero_engine::anim2d::Anim2DCurveKey& key,
        std::int32_t replaceKeyIndex = -1);

    static bool RemoveRootMotionKey(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t clipIdx,
        aero_engine::anim2d::Anim2DCurveChannel channel,
        std::uint32_t keyIdx);

    // ---- Bulk Authoring Operations (Multi-Dir / Retiming / Pivot Alignment) ----
    static bool BulkAlignTrackPivots(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        float pivotX,
        float pivotY);

    static bool BulkOffsetTrackFrames(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t clipIdx,
        std::uint32_t vtIdx,
        float deltaX,
        float deltaY);

    static bool BulkRetimeClip(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t clipIdx,
        float timeScale);

    static bool BulkRetimeRange(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t clipIdx,
        float rangeStartSec,
        float rangeEndSec,
        float timeScale);

    // ---- Spine-Style Slot / Skin Tint / Equip Matrix Operations ----
    static bool UpsertSkinSlotOverride(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::string_view skinName,
        const aero_engine::anim2d::Anim2DSkinOverride& ov);

    static bool RemoveSkinSlotOverride(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::string_view skinName,
        std::string_view slotName);

    // ---- State Machine v4 Operations (SubSM, BlendSpace1D, Priority/Interrupt/Fade, WindowCond) ----
    static bool AddSubStateMachine(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t layerIdx,
        std::string_view name,
        std::string_view entryChildName,
        std::string_view initialClipName,
        float editorX,
        float editorY,
        std::uint32_t* outSubSmIdx = nullptr);

    static bool AddBlendSpace1D(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t layerIdx,
        std::string_view name,
        std::string_view paramX,
        float editorX,
        float editorY,
        std::uint32_t* outStateIdx = nullptr);

    static bool PatchTransitionV4(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t layerIdx,
        std::uint32_t transitionLocalIdx,
        float fadeSec,
        std::int32_t priority,
        aero_engine::anim2d::Anim2DInterruptSource interruptSource,
        bool hasExitTime,
        float exitTimeNormalized);

    static bool AddWindowConditionToTransition(
        aero_engine::anim2d::Anim2DControllerAsset& asset,
        std::uint32_t layerIdx,
        std::uint32_t transitionLocalIdx,
        aero_engine::anim2d::Anim2DWindowKind kind,
        std::string_view tag);
};

} // namespace aero_studio
