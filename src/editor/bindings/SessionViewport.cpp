#include "SessionInternal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace aero_studio {

using namespace detail;

namespace {

const char* GamePresetLabel(GameViewportPreset preset) noexcept {
    switch (preset) {
        case GameViewportPreset::FreeAspect: return "Free Aspect";
        case GameViewportPreset::Res1920x1080: return "16:9 (1920x1080)";
        case GameViewportPreset::Res1280x720: return "1280x720";
        case GameViewportPreset::Aspect16x10: return "16:10";
        case GameViewportPreset::Aspect4x3: return "4:3";
        case GameViewportPreset::Aspect9x16: return "9:16";
    }
    return "Free Aspect";
}

float GamePresetTargetAspect(GameViewportPreset preset) noexcept {
    switch (preset) {
        case GameViewportPreset::Res1920x1080: return 16.0f / 9.0f;
        case GameViewportPreset::Res1280x720: return 16.0f / 9.0f;
        case GameViewportPreset::Aspect16x10: return 16.0f / 10.0f;
        case GameViewportPreset::Aspect4x3: return 4.0f / 3.0f;
        case GameViewportPreset::Aspect9x16: return 9.0f / 16.0f;
        case GameViewportPreset::FreeAspect: default: return 0.0f;
    }
}

void FitAspectInside(float stageW, float stageH, float aspect, float& outW, float& outH) noexcept {
    if (aspect <= 0.0f || stageW <= 1.0f || stageH <= 1.0f) {
        outW = stageW;
        outH = stageH;
        return;
    }
    if (stageW / stageH > aspect) {
        outH = stageH;
        outW = stageH * aspect;
    } else {
        outW = stageW;
        outH = stageW / aspect;
    }
}

} // namespace

// ============================================================================
// Viewport & Runtime Bridge Forwarding (100% engine-free SPI)
// ============================================================================
void StudioWorkbenchSession::SetGameInputAction(std::string_view action, bool pressed) {
    ActiveRuntimeBridge().SendInputAction(action, pressed);
}

void StudioWorkbenchSession::SetGameInputKey(std::uint16_t aeroKeyCode, bool pressed) {
    ActiveRuntimeBridge().SendInputKey(aeroKeyCode, pressed);
}

void StudioWorkbenchSession::SetShadingMode(StudioShadingMode mode) {
    shadingMode_ = mode;
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SnapCameraToOrientationFace(StudioOrientationFace face) {
    lastSnappedOrientationFace_ = face;
    const float dist = 8.0f;
    switch (face) {
        case StudioOrientationFace::PosX: cameraPos_ = {cameraTarget_.x + dist, cameraTarget_.y, cameraTarget_.z}; break;
        case StudioOrientationFace::NegX: cameraPos_ = {cameraTarget_.x - dist, cameraTarget_.y, cameraTarget_.z}; break;
        case StudioOrientationFace::PosY: cameraPos_ = {cameraTarget_.x, cameraTarget_.y + dist, cameraTarget_.z + 0.01f}; break;
        case StudioOrientationFace::NegY: cameraPos_ = {cameraTarget_.x, cameraTarget_.y - dist, cameraTarget_.z + 0.01f}; break;
        case StudioOrientationFace::PosZ: cameraPos_ = {cameraTarget_.x, cameraTarget_.y, cameraTarget_.z + dist}; break;
        case StudioOrientationFace::NegZ: cameraPos_ = {cameraTarget_.x, cameraTarget_.y, cameraTarget_.z - dist}; break;
        case StudioOrientationFace::None: default: break;
    }
    SyncOrientationCubeToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetGizmoMode(StudioGizmoMode mode) {
    gizmoSelectToolOnly_ = false;
    gizmoMode_ = mode;
    SyncGizmoToolbarToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetGizmoSnapEnabled(bool enabled) {
    gizmoSnapEnabled_ = enabled;
    SyncGizmoToolbarToUi();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetSelectToolOnly(bool selectOnly) {
    gizmoSelectToolOnly_ = selectOnly;
    SyncGizmoToolbarToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetFlySpeed(float speed) noexcept {
    flySpeed_ = std::clamp(speed, 0.5f, 100.0f);
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
}

void StudioWorkbenchSession::SetSnapSteps(float translateStep, float rotateStepDeg, float scaleStep) {
    if (translateStep > 0.0f) snapTranslateStep_ = translateStep;
    if (rotateStepDeg > 0.0f) snapRotateStepDeg_ = rotateStepDeg;
    if (scaleStep > 0.0f) snapScaleStep_ = scaleStep;
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
}

void StudioWorkbenchSession::SetSurfaceSnapEnabled(bool enabled) {
    surfaceSnapEnabled_ = enabled;
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
}

void StudioWorkbenchSession::SetGizmoPivotMode(GizmoPivotMode mode) {
    gizmoPivotMode_ = mode;
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
}

bool StudioWorkbenchSession::SaveCameraBookmark(int slot1To9) {
    if (slot1To9 < 1 || slot1To9 > 9) return false;
    auto& bm = cameraBookmarks_[static_cast<std::size_t>(slot1To9 - 1)];
    bm.occupied = true;
    bm.position = cameraPos_;
    bm.target = cameraTarget_;
    bm.fovDegrees = cameraFovDeg_;
    bm.orthographic2D = cameraOrtho2D_;
    return true;
}

bool StudioWorkbenchSession::RecallCameraBookmark(int slot1To9) {
    if (slot1To9 < 1 || slot1To9 > 9) return false;
    const auto& bm = cameraBookmarks_[static_cast<std::size_t>(slot1To9 - 1)];
    if (!bm.occupied) return false;
    cameraPos_ = bm.position;
    cameraTarget_ = bm.target;
    cameraFovDeg_ = bm.fovDegrees;
    cameraOrtho2D_ = bm.orthographic2D;
    SyncOrientationCubeToUi();
    RenderSceneViewportAndPublishTexture();
    return true;
}

bool StudioWorkbenchSession::HasCameraBookmark(int slot1To9) const noexcept {
    if (slot1To9 < 1 || slot1To9 > 9) return false;
    return cameraBookmarks_[static_cast<std::size_t>(slot1To9 - 1)].occupied;
}

const CameraBookmark& StudioWorkbenchSession::GetCameraBookmark(int slot1To9) const noexcept {
    static const CameraBookmark kEmpty{};
    if (slot1To9 < 1 || slot1To9 > 9) return kEmpty;
    return cameraBookmarks_[static_cast<std::size_t>(slot1To9 - 1)];
}

bool StudioWorkbenchSession::SnapSelectedEntitiesToSurface() {
    if (selectedEntityIds_.empty()) return false;
    const std::string before = schemaDoc_.SerializeToText();
    bool any = false;
    for (const auto id : selectedEntityIds_) {
        const auto* tn = schemaDoc_.FindTreeNode(id);
        if (!tn || tn->locked) continue;
        if (schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", "0.0000")) {
            any = true;
        }
    }
    if (!any) return false;
    const std::string after = schemaDoc_.SerializeToText();
    if (after == before) return false;
    (void)schemaDoc_.ParseFromText(before, nullptr);
    const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Snap Selected to Ground", before, after,
        [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
    }
    return ok;
}

void StudioWorkbenchSession::SetGameViewportPreset(GameViewportPreset preset) {
    gameViewportPreset_ = preset;
    (void)SyncGameViewportSizeToLayout();
    RenderGameViewportAndPublishTexture();
    SyncGameViewportHudToUi();
}

void StudioWorkbenchSession::SetGameAudioMuted(bool muted) {
    gameMuteAudio_ = muted;
    SyncGameViewportHudToUi();
}

void StudioWorkbenchSession::SetGameStatsHudEnabled(bool enabled) {
    gameStatsHudEnabled_ = enabled;
    SyncGameViewportHudToUi();
}

void StudioWorkbenchSession::SetGameMaximizeOnPlay(bool enabled) {
    gameMaximizeOnPlay_ = enabled;
    SyncGameViewportHudToUi();
}

void StudioWorkbenchSession::ClearViewportNavState() {
    isCameraDragging_ = false;
    rightMouseHeld_ = false;
    lmbHeldInViewport_ = false;
    flyInputMask_ = 0u;
    flyShiftHeld_ = false;
    heldViewportKeys_.clear();
    CancelViewportMarquee();
}

void StudioWorkbenchSession::CancelViewportMarquee() {
    if (marqueeActive_) {
        marqueeActive_ = false;
        SyncMarqueeOverlayToUi(false, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

void StudioWorkbenchSession::SyncMarqueeOverlayToUi(bool visible, float x0, float y0, float x1, float y1) {
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetViewportMarqueeRect",
            {aero::UnifiedValue{visible},
             aero::UnifiedValue{aero::FloatValue{x0}},
             aero::UnifiedValue{aero::FloatValue{y0}},
             aero::UnifiedValue{aero::FloatValue{x1}},
             aero::UnifiedValue{aero::FloatValue{y1}}});
    }
}

void StudioWorkbenchSession::SetViewportFlyInputState(std::uint32_t mask, bool shiftHeld) {
    flyInputMask_ = mask;
    flyShiftHeld_ = shiftHeld;
}

void StudioWorkbenchSession::StepViewportCamera(float dtSeconds) {
    if (!rightMouseHeld_ || (flyInputMask_ & 0x3Fu) == 0u) return;
    const float spd = flySpeed_ * (flyShiftHeld_ ? 2.5f : 1.0f) * dtSeconds;
    if (flyInputMask_ & 1u) { cameraPos_.z -= spd; cameraTarget_.z -= spd; }
    if (flyInputMask_ & 2u) { cameraPos_.z += spd; cameraTarget_.z += spd; }
    if (flyInputMask_ & 4u) { cameraPos_.x -= spd; cameraTarget_.x -= spd; }
    if (flyInputMask_ & 8u) { cameraPos_.x += spd; cameraTarget_.x += spd; }
    if (flyInputMask_ & 16u) { cameraPos_.y += spd; cameraTarget_.y += spd; }
    if (flyInputMask_ & 32u) { cameraPos_.y -= spd; cameraTarget_.y -= spd; }
}

bool StudioWorkbenchSession::FindNodeLocalPosition(std::uint64_t nodeId, StudioVec3& outPos) const {
    if (!schemaDoc_.NodeExists(nodeId)) return false;
    outPos.x = static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(nodeId, "Transform", "Position.X").c_str(), nullptr));
    outPos.y = static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(nodeId, "Transform", "Position.Y").c_str(), nullptr));
    outPos.z = static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(nodeId, "Transform", "Position.Z").c_str(), nullptr));
    return true;
}

void StudioWorkbenchSession::FocusCameraOnSelected() {
    StudioVec3 p{};
    if (selectedEntityId_ != 0u && FindNodeLocalPosition(selectedEntityId_, p)) {
        cameraTarget_ = p;
        cameraPos_ = {p.x, p.y + 3.0f, p.z + 7.5f};
    } else {
        cameraTarget_ = {0.0f, 0.5f, 0.0f};
        cameraPos_ = {0.0f, 3.5f, 8.5f};
    }
}

std::uint64_t StudioWorkbenchSession::PickViewportEntityAtNorm(float normX, float normY) {
    const int px = static_cast<int>(std::clamp(normX, 0.0f, 0.999f) * static_cast<float>(sceneViewportW_));
    const int py = static_cast<int>(std::clamp(normY, 0.0f, 0.999f) * static_cast<float>(sceneViewportH_));
    const auto picked = ActiveViewportBridge().PickEntitiesInRect(px, py, px, py);
    for (const auto id : picked) {
        const auto* tn = schemaDoc_.FindTreeNode(id);
        if (!tn || !tn->locked) return id;
    }
    return 0u;
}

void StudioWorkbenchSession::HandleViewportPointerDown(float normX, float normY, int button, int modifiers) {
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;

    bridge::ViewportInputEvent ev{};
    ev.kind = bridge::ViewportInputEvent::Kind::PointerDown;
    ev.normX = normX;
    ev.normY = normY;
    ev.button = button;
    ev.modifiers = static_cast<std::uint32_t>(modifiers);
    ActiveViewportBridge().OnViewportInput(ev);

    if (button == 1) {
        rightMouseHeld_ = true;
        isCameraDragging_ = true;
    } else if (button == 2 || (button == 0 && (modifiers & 4) != 0)) {
        isCameraDragging_ = true;
    } else if (button == 0) {
        lmbHeldInViewport_ = true;
        lmbDownNormX_ = normX;
        lmbDownNormY_ = normY;
        lmbDownModifiers_ = modifiers;
    }
    UpdateMouseCursor();
}

void StudioWorkbenchSession::HandleViewportPointerMove(float normX, float normY, int modifiers) {
    const float dx = normX - lastPointerNormX_;
    const float dy = normY - lastPointerNormY_;
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;

    bridge::ViewportInputEvent ev{};
    ev.kind = bridge::ViewportInputEvent::Kind::PointerMove;
    ev.normX = normX;
    ev.normY = normY;
    ev.modifiers = static_cast<std::uint32_t>(modifiers);
    ActiveViewportBridge().OnViewportInput(ev);

    if (isCameraDragging_) {
        cameraPos_.x -= dx * 6.0f;
        cameraPos_.y += dy * 6.0f;
        SyncOrientationCubeToUi();
    } else if (lmbHeldInViewport_) {
        const float distSq =
            (normX - lmbDownNormX_) * (normX - lmbDownNormX_) +
            (normY - lmbDownNormY_) * (normY - lmbDownNormY_);
        if (distSq > 0.0004f) {
            marqueeActive_ = true;
            SyncMarqueeOverlayToUi(
                true,
                std::min(lmbDownNormX_, normX),
                std::min(lmbDownNormY_, normY),
                std::max(lmbDownNormX_, normX),
                std::max(lmbDownNormY_, normY));
        }
    }
}

void StudioWorkbenchSession::HandleViewportPointerUp(float normX, float normY, int button) {
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;

    bridge::ViewportInputEvent ev{};
    ev.kind = bridge::ViewportInputEvent::Kind::PointerUp;
    ev.normX = normX;
    ev.normY = normY;
    ev.button = button;
    ActiveViewportBridge().OnViewportInput(ev);

    if (button == 1) {
        rightMouseHeld_ = false;
        isCameraDragging_ = false;
    } else if (button == 2) {
        isCameraDragging_ = false;
    } else if (button == 0) {
        if (marqueeActive_) {
            const float x0f = std::min(lmbDownNormX_, normX) * static_cast<float>(sceneViewportW_);
            const float y0f = std::min(lmbDownNormY_, normY) * static_cast<float>(sceneViewportH_);
            const float x1f = std::max(lmbDownNormX_, normX) * static_cast<float>(sceneViewportW_);
            const float y1f = std::max(lmbDownNormY_, normY) * static_cast<float>(sceneViewportH_);
            const auto picked = ActiveViewportBridge().PickEntitiesInRect(
                static_cast<int>(x0f), static_cast<int>(y0f),
                static_cast<int>(x1f), static_cast<int>(y1f));
            std::vector<std::uint64_t> filtered;
            for (const auto id : picked) {
                const auto* tn = schemaDoc_.FindTreeNode(id);
                if (!tn || !tn->locked) filtered.push_back(id);
            }
            CancelViewportMarquee();
            if (!filtered.empty()) {
                SetSelectedEntities(std::move(filtered));
            }
        } else if (lmbHeldInViewport_) {
            const std::uint64_t hit = PickViewportEntityAtNorm(normX, normY);
            if (hit != 0u) {
                if ((lmbDownModifiers_ & 2) != 0) ToggleEntitySelection(hit);
                else SelectEntity(hit);
            }
        }
        lmbHeldInViewport_ = false;
        isCameraDragging_ = false;
    }
    UpdateMouseCursor();
}

void StudioWorkbenchSession::HandleViewportWheel(float wheelDelta) {
    if (rightMouseHeld_) {
        SetFlySpeed(flySpeed_ * (wheelDelta >= 0.0f ? 1.15f : 0.87f));
        return;
    }
    bridge::ViewportInputEvent ev{};
    ev.kind = bridge::ViewportInputEvent::Kind::Wheel;
    ev.wheelDelta = wheelDelta;
    ActiveViewportBridge().OnViewportInput(ev);
    cameraPos_.z = std::clamp(cameraPos_.z - wheelDelta * 0.6f, 0.5f, 200.0f);
    RenderSceneViewportAndPublishTexture();
}

void StudioWorkbenchSession::HandleViewportKeyInput(std::uint16_t aeroKeyCode, std::uint8_t modifiers, bool isDown) {
    if (isDown) heldViewportKeys_.insert(aeroKeyCode);
    else heldViewportKeys_.erase(aeroKeyCode);

    bridge::ViewportInputEvent ev{};
    ev.kind = isDown ? bridge::ViewportInputEvent::Kind::KeyDown : bridge::ViewportInputEvent::Kind::KeyUp;
    ev.keyCode = aeroKeyCode;
    ev.modifiers = modifiers;
    ActiveViewportBridge().OnViewportInput(ev);
}

bool StudioWorkbenchSession::SyncSceneViewportSizeToLayout() {
    std::uint32_t targetW = config_.sceneViewportWidth;
    std::uint32_t targetH = config_.sceneViewportHeight;
    if (sceneViewportNodeId_.IsValid() && appHost_.World().IsAlive(sceneViewportNodeId_)) {
        const float lw = appHost_.World().GetLayoutRectScalar(sceneViewportNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
        const float lh = appHost_.World().GetLayoutRectScalar(sceneViewportNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
        if (lw >= 32.0f && lh >= 32.0f) {
            targetW = static_cast<std::uint32_t>(std::lround(lw));
            targetH = static_cast<std::uint32_t>(std::lround(lh));
        }
    }
    const float dpi = std::max(1.0f, appHost_.WindowHost().DpiScale());
    const std::uint32_t physW = std::max(64u, static_cast<std::uint32_t>(std::lround(static_cast<float>(targetW) * dpi)));
    const std::uint32_t physH = std::max(64u, static_cast<std::uint32_t>(std::lround(static_cast<float>(targetH) * dpi)));
    if (physW == sceneViewportW_ && physH == sceneViewportH_) {
        return false;
    }
    sceneViewportW_ = physW;
    sceneViewportH_ = physH;

    void* nativeDev = nullptr;
    (void)HostSupportsD3D11ZeroCopy(appHost_, &nativeDev, nullptr);

    bridge::ViewportResizeDesc desc{};
    desc.logicalWidth = targetW;
    desc.logicalHeight = targetH;
    desc.physicalWidth = physW;
    desc.physicalHeight = physH;
    desc.dpiScale = dpi;
    if (const aero::IRenderContext* ctx = appHost_.WindowHost().RenderContext()) {
        desc.hostUiBackend = ctx->Kind();
    }
    desc.hostNativeDevice = nativeDev;
    ActiveViewportBridge().OnViewportResized(desc);
    return true;
}

bool StudioWorkbenchSession::SyncGameViewportSizeToLayout() {
    float stageW = static_cast<float>(config_.sceneViewportWidth);
    float stageH = static_cast<float>(config_.sceneViewportHeight);
    if (gameViewportStageNodeId_.IsValid() && appHost_.World().IsAlive(gameViewportStageNodeId_)) {
        const float lw = appHost_.World().GetLayoutRectScalar(gameViewportStageNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
        const float lh = appHost_.World().GetLayoutRectScalar(gameViewportStageNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
        if (lw >= 32.0f && lh >= 32.0f) {
            stageW = lw;
            stageH = lh;
        }
    }
    const bool isFree = (gameViewportPreset_ == GameViewportPreset::FreeAspect);
    float fittedW = stageW;
    float fittedH = stageH;
    FitAspectInside(stageW, stageH, GamePresetTargetAspect(gameViewportPreset_), fittedW, fittedH);

    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        if (isFree != lastGameUiFree_ ||
            std::fabs(fittedW - lastGameUiW_) > 0.5f ||
            std::fabs(fittedH - lastGameUiH_) > 0.5f) {
            lastGameUiFree_ = isFree;
            lastGameUiW_ = fittedW;
            lastGameUiH_ = fittedH;
            std::string resLabel;
            if (!isFree) {
                resLabel = std::to_string(static_cast<int>(std::lround(fittedW))) + "x" +
                           std::to_string(static_cast<int>(std::lround(fittedH)));
            }
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetGameViewportFittedSize",
                {aero::UnifiedValue{isFree},
                 aero::UnifiedValue{aero::FloatValue{fittedW}},
                 aero::UnifiedValue{aero::FloatValue{fittedH}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{resLabel}}}});
        }
    }

    std::uint32_t targetW = std::max(64u, static_cast<std::uint32_t>(std::lround(fittedW)));
    std::uint32_t targetH = std::max(64u, static_cast<std::uint32_t>(std::lround(fittedH)));
    if (gameViewportPreset_ == GameViewportPreset::Res1920x1080) {
        targetW = 1920u; targetH = 1080u;
    } else if (gameViewportPreset_ == GameViewportPreset::Res1280x720) {
        targetW = 1280u; targetH = 720u;
    }
    if (targetW == gameViewportW_ && targetH == gameViewportH_) {
        return false;
    }
    gameViewportW_ = targetW;
    gameViewportH_ = targetH;

    if (auto* previewVp = ActiveRuntimeBridge().PreviewViewportBridge()) {
        void* nativeDev = nullptr;
        (void)HostSupportsD3D11ZeroCopy(appHost_, &nativeDev, nullptr);
        bridge::ViewportResizeDesc desc{};
        desc.logicalWidth = targetW;
        desc.logicalHeight = targetH;
        desc.physicalWidth = targetW;
        desc.physicalHeight = targetH;
        desc.dpiScale = 1.0f;
        desc.hostNativeDevice = nativeDev;
        previewVp->OnViewportResized(desc);
    }
    return true;
}

void StudioWorkbenchSession::RenderSceneViewportAndPublishTexture() {
    RenderSceneViewportIfNeeded(true);
}

void StudioWorkbenchSession::RenderSceneViewportIfNeeded(bool forceRender) {
    const bool visible = config_.headless ||
        IsVisualNodeTreeVisible(sceneViewportNodeId_) ||
        IsVisualNodeTreeVisible(xamlBackdropImageNodeId_) ||
        tearOff_.IsPaneTornOff("viewport");
    ActiveViewportBridge().OnViewportVisibilityChanged(visible);
    if (!forceRender && !visible && lastPublishedSceneRevision_ != 0u) {
        return;
    }

    (void)SyncSceneViewportSizeToLayout();

    // Evaluate [SceneGizmo] editor plugins into local StudioGizmoDrawList
    lastPluginGizmos_.Clear();
    if (!pluginRegistry_.SceneGizmos().empty()) {
        std::vector<std::string> attachedTypes;
        if (const auto* selNode = schemaDoc_.FindTreeNode(selectedEntityId_)) {
            attachedTypes = selNode->attachedCardIds;
        }
        (void)pluginRegistry_.InvokeSceneGizmos(lastPluginGizmos_, selectedEntityId_, attachedTypes);
    }

    bridge::ViewportFrameOutput frame{};
    if (ActiveViewportBridge().PollFrameOutput(frame)) {
        if (forceRender || frame.frameRevision != lastPublishedSceneRevision_) {
            lastPublishedSceneRevision_ = frame.frameRevision;
            latestViewportMeta_ = frame.metadata;
            (void)PublishViewportFrameOutput(appHost_, "viewport://scene_main", frame, &lastSceneTearOffRgba_);
        }
    }
}

void StudioWorkbenchSession::RenderGameViewportAndPublishTexture() {
    RenderGameViewportIfNeeded(true);
}

void StudioWorkbenchSession::RenderGameViewportIfNeeded(bool forceRender) {
    const bool visible = config_.headless ||
        IsVisualNodeTreeVisible(gameViewportNodeId_) ||
        IsVisualNodeTreeVisible(cameraPipImageNodeId_) ||
        tearOff_.IsPaneTornOff("game_viewport");
    auto* previewVp = ActiveRuntimeBridge().PreviewViewportBridge();
    if (!previewVp) return;
    previewVp->OnViewportVisibilityChanged(visible);
    if (!forceRender && !visible && lastPublishedGameRevision_ != 0u) {
        return;
    }

    (void)SyncGameViewportSizeToLayout();
    UpdateUiPreviewRunnerContext();

    bridge::ViewportFrameOutput frame{};
    if (previewVp->PollFrameOutput(frame)) {
        if (forceRender || frame.frameRevision != lastPublishedGameRevision_) {
            lastPublishedGameRevision_ = frame.frameRevision;
            (void)PublishViewportFrameOutput(appHost_, "viewport://game_main", frame, &lastGameTearOffRgba_);
        }
    }
}

void StudioWorkbenchSession::SyncGameViewportHudToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& rt = ActiveRuntimeBridge();
    const bool inPie = rt.IsRunning();
    const std::string runnerKind = HasExternalRuntimeConnected() ? "External Engine" : "UI Sandbox";
    const std::string presetStr = GamePresetLabel(gameViewportPreset_);
    std::string badge = runnerKind + " | " + presetStr + " | " + (inPie ? "LIVE PLAY" : "Edit Preview");
    if (gameMuteAudio_) badge += " | Mute";
    if (gameStatsHudEnabled_) badge += " | Stats";
    if (inPie && gameMaximizeOnPlay_) badge += " | Maximized";
    if (!hasSyncedGameHudOnce_ || badge != lastSyncedGameBadge_ || inPie != lastSyncedGameInPie_) {
        lastSyncedGameBadge_ = badge;
        lastSyncedGameInPie_ = inPie;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameViewportState",
            {aero::UnifiedValue{aero::StringValue{std::string_view{badge}}},
             aero::UnifiedValue{inPie}});
    }

    if (!hasSyncedGameHudOnce_ ||
        presetStr != lastSyncedGameToolbarPreset_ ||
        gameMuteAudio_ != lastSyncedGameMute_ ||
        gameStatsHudEnabled_ != lastSyncedGameStatsOn_ ||
        gameMaximizeOnPlay_ != lastSyncedGameMaxOnPlay_) {
        lastSyncedGameToolbarPreset_ = presetStr;
        lastSyncedGameMute_ = gameMuteAudio_;
        lastSyncedGameStatsOn_ = gameStatsHudEnabled_;
        lastSyncedGameMaxOnPlay_ = gameMaximizeOnPlay_;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameViewportToolbarState",
            {aero::UnifiedValue{aero::StringValue{std::string_view{presetStr}}},
             aero::UnifiedValue{gameMuteAudio_},
             aero::UnifiedValue{gameStatsHudEnabled_},
             aero::UnifiedValue{gameMaximizeOnPlay_}});
    }

    std::string statsText;
    if (gameStatsHudEnabled_) {
        const auto& latest = profiler_.LatestProfile();
        double frameMs = latest.cpuSimMs + latest.cpuWorldRenderMs + latest.cpuUiRenderMs;
        if (frameMs <= 0.001) frameMs = 16.67;
        const double fps = std::min(9999.0, 1000.0 / frameMs);
        char buf[256]{};
        std::snprintf(
            buf, sizeof(buf),
            "FPS: %.1f | Frame: %.2f ms | Nodes: %zu | Scripts: %zu | UI: %.*s",
            fps,
            frameMs,
            schemaDoc_.NodeCount(),
            rt.AvailableScriptTypes().size(),
            static_cast<int>(appHost_.ActiveBackendName().size()),
            appHost_.ActiveBackendName().data());
        statsText = buf;
    }
    if (!hasSyncedGameHudOnce_ || gameStatsHudEnabled_ != lastSyncedGameStatsOn_ || statsText != lastSyncedGameStatsText_) {
        lastSyncedGameStatsText_ = statsText;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameStatsHud",
            {aero::UnifiedValue{gameStatsHudEnabled_},
             aero::UnifiedValue{aero::StringValue{std::string_view{statsText}}}});
    }

    // When StandaloneUiPreviewRunner is active, GameViewport already renders the sandbox UI texture directly;
    // only overlayGameHudXaml when an external 3D engine host is mounted!
    const bool showHudOverlay = inPie && HasExternalRuntimeConnected() && !xamlController_.SourceText().empty();
    const std::string hudXaml = showHudOverlay ? xamlController_.SourceText() : std::string{};
    if (!hasSyncedGameHudOnce_ || showHudOverlay != lastSyncedGameHudVisible_ || hudXaml != lastSyncedGameHudXaml_) {
        lastSyncedGameHudXaml_ = hudXaml;
        lastSyncedGameHudVisible_ = showHudOverlay;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameHudXaml",
            {aero::UnifiedValue{aero::StringValue{std::string_view{hudXaml}}},
             aero::UnifiedValue{showHudOverlay}});
    }
    hasSyncedGameHudOnce_ = true;
}

void StudioWorkbenchSession::SyncSceneViewportOverlaysToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    bool showCamPip = false;
    std::string camName;
    if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
        if (std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), "CameraComponent") != tn->attachedCardIds.end()) {
            showCamPip = true;
            camName = tn->name;
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSceneViewportOverlayState",
        {aero::UnifiedValue{drawWorldGrid_},
         aero::UnifiedValue{draw2DColliderGizmos_},
         aero::UnifiedValue{localGizmoSpace_},
         aero::UnifiedValue{showCamPip},
         aero::UnifiedValue{aero::StringValue{std::string_view{camName}}}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSceneViewportExtendedOverlays",
        {aero::UnifiedValue{static_cast<std::int64_t>(shadingMode_)},
         aero::UnifiedValue{drawColliderGizmos_},
         aero::UnifiedValue{drawCameraGizmos_},
         aero::UnifiedValue{drawLightGizmos_},
         aero::UnifiedValue{drawOrientationCube_}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetTilemapToolbarState",
        {aero::UnifiedValue{false},
         aero::UnifiedValue{static_cast<std::int64_t>(0)},
         aero::UnifiedValue{static_cast<std::int64_t>(1)},
         aero::UnifiedValue{false}});
    SyncTilemapPaletteToUi();
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetViewportToolOptions",
        {aero::UnifiedValue{static_cast<std::int64_t>(gizmoPivotMode_)},
         aero::UnifiedValue{surfaceSnapEnabled_},
         aero::UnifiedValue{aero::FloatValue{snapTranslateStep_}},
         aero::UnifiedValue{aero::FloatValue{snapRotateStepDeg_}},
         aero::UnifiedValue{aero::FloatValue{snapScaleStep_}},
         aero::UnifiedValue{aero::FloatValue{flySpeed_}},
         aero::UnifiedValue{gizmoSelectToolOnly_}});
    SyncOrientationCubeToUi();
}

void StudioWorkbenchSession::SyncOrientationCubeToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    const float* m = latestViewportMeta_.viewMatrix;
    const bool visible = drawOrientationCube_ && !cameraOrtho2D_ && HasExternalRuntimeConnected();
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetOrientationCubeBasis",
        {aero::UnifiedValue{aero::FloatValue{m[0]}},
         aero::UnifiedValue{aero::FloatValue{m[1]}},
         aero::UnifiedValue{aero::FloatValue{m[2]}},
         aero::UnifiedValue{aero::FloatValue{m[4]}},
         aero::UnifiedValue{aero::FloatValue{m[5]}},
         aero::UnifiedValue{aero::FloatValue{m[6]}},
         aero::UnifiedValue{aero::FloatValue{m[8]}},
         aero::UnifiedValue{aero::FloatValue{m[9]}},
         aero::UnifiedValue{aero::FloatValue{m[10]}},
         aero::UnifiedValue{visible}});
}

} // namespace aero_studio
