#include "SessionInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <shobjidl.h>
#ifdef GetObject
#undef GetObject
#endif
#ifdef DrawText
#undef DrawText
#endif
#ifdef PlaySound
#undef PlaySound
#endif
#endif

namespace aero_studio {

using namespace detail;

namespace {

std::vector<std::string> DecodeAtlasSliceSelection(const EditorCommandPayload& payload) {
    if (payload.extras.count("slices") == 0u) {
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("slice");
        return name.empty() ? std::vector<std::string>{} : std::vector<std::string>{name};
    }
    const std::string list = payload.GetExtraString("slices");
    std::vector<std::string> names;
    std::size_t start = 0u;
    while (start <= list.size()) {
        const auto end = list.find('\n', start);
        if (end == start || start == list.size()) return {};
        names.push_back(list.substr(start, end == std::string::npos ? end : end - start));
        if (end == std::string::npos) break;
        start = end + 1u;
    }
    return names;
}

} // namespace

void StudioWorkbenchSession::FinishPlayStop(bool keepTweaks, bool sceneRestoredByHost) {
    pieCameraEjected_ = false;
    if (keepTweaks) {
        std::string keptText = externalRuntimeBridge_ ? externalRuntimeBridge_->TakeKeptPlaySceneText() : std::string{};
        if (!keptText.empty() && keptText != prePlaySceneText_) {
            if (!prePlaySceneText_.empty()) {
                (void)schemaDoc_.ParseFromText(prePlaySceneText_, nullptr);
            }
            (void)transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Keep Play Mode Changes",
                prePlaySceneText_.empty() ? schemaDoc_.SerializeToText() : prePlaySceneText_,
                keptText,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
            transactionBus_.BreakCoalesceChain();
        }
    } else if (!prePlaySceneText_.empty()) {
        const bool modifiedDuringPlay = schemaDoc_.SerializeToText() != prePlaySceneText_;
        if (modifiedDuringPlay) (void)schemaDoc_.ParseFromText(prePlaySceneText_, nullptr);
        if (!sceneRestoredByHost && (modifiedDuringPlay || resyncSceneAfterPlay_) && HasExternalRuntimeConnected()) {
            (void)externalRuntimeBridge_->SyncLoadScene(prePlaySceneText_, true);
        }
    }
    prePlaySceneText_.clear();
    resyncSceneAfterPlay_ = false;
    xamlInlinePreviewActive_ = false;
    splitGameViewEnabled_ = false;
    if (tearOff_.IsPaneTornOff("game_viewport")) {
        (void)RedockShellPane("game_viewport");
    }
    (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterPlay);
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostExitInPlacePlay");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostOnPlayStoppedRestore");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlInlinePreviewMode", {aero::UnifiedValue{false}});
    }
    if (!lastGraphRuntimeNodes_.empty() || !graphEditor_.ActiveRuntimeNodeIds().empty()) {
        graphEditor_.ClearLivePieHighlight();
        lastGraphRuntimeNodes_.clear();
        SyncVisualGraphToUi();
    }
    AppendConsoleLog(ConsoleSeverity::Info, "PlayMode",
        keepTweaks ? "Stopped Play Mode (kept session edits)" : "Stopped Play Mode");
    SyncTilemapPreviewLockToUi();
    SyncDebuggerToUi();
    SyncGameViewportHudToUi();
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncUndoHistoryToUi();
    SyncAutoSaveToUi();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::RegisterCoreCommands() {
    auto reg = [this](std::string id, EditorCommandHandler fn) {
        const bool editsTilemap = id.rfind("tilemap_", 0) == 0 || id.rfind("create_tilemap", 0) == 0 ||
            id == "unlock_selected_tilemap" || id == "convert_tilemap2d_to_grid" ||
            id == "focus_pane_tilemap_palette" || id == "close_tilemap_brushes";
        if (editsTilemap) {
            commandBus_.RegisterHandler(std::move(id), [this, fn = std::move(fn)](const EditorCommandPayload& payload) {
                if (IsTilemapEditingLocked()) return false;
                if (tilemapPolyDragVertex_ >= 0) (void)FinishTilemapStroke(false);
                return fn(payload);
            });
            return;
        }
        commandBus_.RegisterHandler(std::move(id), std::move(fn));
    };

    // Play Mode (StandaloneUiPreviewRunner or External Engine Host)
    reg("play", [this](const EditorCommandPayload&) {
        if (IsTilemapEditingLocked()) return false;
        (void)FinishTilemapStroke(false);
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnBeforePlay);
        prePlaySceneText_ = schemaDoc_.SerializeToText();
        resyncSceneAfterPlay_ = false;
        pieCameraEjected_ = false;
        if (!config_.headless && HasExternalRuntimeConnected()) {
            if (!externalRuntimeBridge_->BeginPlay(prePlaySceneText_)) {
                prePlaySceneText_.clear();
                (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterPlay);
                return false;
            }
            SyncTilemapPreviewLockToUi();
            SyncHardwareGizmosToUi();
            SyncGameViewportHudToUi();
            SyncStatusBarToUi();
            return true;
        }
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !prePlaySceneText_.empty()) {
            (void)externalRuntimeBridge_->SyncLoadScene(prePlaySceneText_, true);
        }
        UpdateUiPreviewRunnerContext();
        std::string err;
        const bool ok = ActiveRuntimeBridge().Start(&err);
        if (ok) {
            SyncTilemapPreviewLockToUi();
            SyncHardwareGizmosToUi();
            FinishPlayStart();
        } else {
            prePlaySceneText_.clear();
            (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterPlay);
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "PlayMode", err);
        }
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return ok;
    });

    reg("pause", [this](const EditorCommandPayload&) {
        auto& rt = ActiveRuntimeBridge();
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()) return false;
        rt.Pause(!rt.IsPaused());
        SyncGameViewportHudToUi();
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("step", [this](const EditorCommandPayload&) {
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()) return false;
        ActiveRuntimeBridge().StepSingleFrame(1.0f / 60.0f);
        DrainRuntimeDiagnosticsToConsole();
        RenderGameViewportAndPublishTexture();
        SyncInspectorToUi();
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    });

    auto stopPlayHandler = [this](bool keepTweaks) {
        if (pendingExternalPlayStop_) return true;
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()) {
            externalRuntimeBridge_->CancelPlayStart();
            SyncGameViewportHudToUi();
            SyncStatusBarToUi();
            return true;
        }
        debugger_.DetachFromScriptRuntime();
        activeDebugExecutionLine_ = 0u;
        activeDebugSourcePath_.clear();
        lastDebugCallStack_.clear();
        lastDebugLocals_.clear();
        if (!config_.headless && HasExternalRuntimeConnected() && ActiveRuntimeBridge().IsRunning()) {
            const bool restore = !keepTweaks && !prePlaySceneText_.empty() &&
                (resyncSceneAfterPlay_ || schemaDoc_.SerializeToText() != prePlaySceneText_);
            if (!externalRuntimeBridge_->BeginStop(keepTweaks, restore ? std::string_view{prePlaySceneText_} : std::string_view{})) {
                return false;
            }
            pendingExternalPlayStop_ = keepTweaks;
            SyncGameViewportHudToUi();
            SyncStatusBarToUi();
            return true;
        }
        ActiveRuntimeBridge().Stop(keepTweaks);
        FinishPlayStop(keepTweaks, false);
        return true;
    };
    reg("stop", [stopPlayHandler](const EditorCommandPayload&) { return stopPlayHandler(false); });
    reg("stop_keep", [stopPlayHandler](const EditorCommandPayload&) { return stopPlayHandler(true); });
    reg("toggle_play", [this](const EditorCommandPayload&) {
        const bool active = ActiveRuntimeBridge().IsRunning() ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay());
        return ExecuteCommand(active ? "stop" : "play", {});
    });
    reg("eject_camera", [this](const EditorCommandPayload&) {
        if (!ActiveRuntimeBridge().IsRunning()) return false;
        pieCameraEjected_ = !pieCameraEjected_;
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected()) {
            (void)externalRuntimeBridge_->SetCameraEjected(pieCameraEjected_);
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetPieEjectState",
                {aero::UnifiedValue{pieCameraEjected_}});
        }
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "PlayMode",
            pieCameraEjected_ ? "Ejected to Free Editor Camera (F8)" : "Possessed Active Game Camera (F8)");
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("set_outliner_pie_mode", [this](const EditorCommandPayload& payload) {
        if (payload.textPayload == "local" || payload.textPayload == "Local") {
            outlinerRemotePieMode_ = false;
        } else if (payload.textPayload == "remote" || payload.textPayload == "Remote") {
            outlinerRemotePieMode_ = true;
        } else {
            outlinerRemotePieMode_ = !outlinerRemotePieMode_;
        }
        SyncOutlinerToUi();
        SyncInspectorToUi();
        return true;
    });

    // Inline XAML Canvas Designer <-> Interactive Preview Switch (stays inside XAML Split Designer!)
    reg("xaml_set_preview_mode", [this](const EditorCommandPayload& payload) {
        const bool wantPreview = payload.GetExtraBool("enabled", payload.boolVal);
        const bool forceReload = payload.GetExtraBool("reload", false);
        if (!uiPreviewRunner_) return false;
        if (wantPreview) {
            if (forceReload && uiPreviewRunner_->IsRunning()) {
                uiPreviewRunner_->Stop(false);
            }
            xamlInlinePreviewActive_ = true;
            lastPublishedXamlPreviewRevision_ = 0u;
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                if (!xamlPreviewSurfaceNodeId_.IsValid() || !appHost_.World().IsAlive(xamlPreviewSurfaceNodeId_)) {
                    xamlPreviewSurfaceNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlInlinePreviewSurface");
                }
            }
            (void)SyncXamlPreviewViewportSizeToLayout();
            UpdateUiPreviewRunnerContext();
            bool ok = uiPreviewRunner_->IsRunning();
            std::string err;
            if (!ok) {
                ok = uiPreviewRunner_->Start(&err);
            }
            if (ok) {
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    if (!xamlPreviewSurfaceNodeId_.IsValid() || !appHost_.World().IsAlive(xamlPreviewSurfaceNodeId_)) {
                        xamlPreviewSurfaceNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlInlinePreviewSurface");
                    }
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlInlinePreviewMode", {aero::UnifiedValue{true}});
                }
                AppendConsoleLog(ConsoleSeverity::Info, "XamlPreview",
                    forceReload ? "Reloaded inline XAML Live Preview." : "Switched XAML canvas to Live Interactive Preview.");
                for (const auto& item : uiPreviewRunner_->DrainLogs()) {
                    ConsoleSeverity sev = ConsoleSeverity::Info;
                    if (item.severity >= 2) sev = ConsoleSeverity::Error;
                    else if (item.severity == 1) sev = ConsoleSeverity::Warn;
                    AppendConsoleLog(sev, "UISandbox", item.message);
                }
                RenderXamlPreviewViewportIfNeeded(true);
            } else {
                xamlInlinePreviewActive_ = false;
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlInlinePreviewMode", {aero::UnifiedValue{false}});
                }
                if (!err.empty()) {
                    AppendConsoleLog(ConsoleSeverity::Error, "XamlPreview", err);
                }
            }
            SyncGameViewportHudToUi();
            SyncStatusBarToUi();
            return ok;
        }

        xamlInlinePreviewActive_ = false;
        if (uiPreviewRunner_->IsRunning()) {
            uiPreviewRunner_->Stop(false);
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlInlinePreviewMode", {aero::UnifiedValue{false}});
        }
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return true;
    });

    // Undo / Redo
    auto pruneSelectedSequencerKeys = [this]() {
        if (selectedSequencerKeys_.empty()) return;
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            selectedSequencerKeys_.erase(
                std::remove_if(selectedSequencerKeys_.begin(), selectedSequencerKeys_.end(),
                    [&](const KeyframeRef& r) {
                        return r.trackIdx >= tracks.size() || r.keyIdx >= tracks[r.trackIdx].keyframeCount;
                    }),
                selectedSequencerKeys_.end());
        } else {
            const auto& tracks = sequencerEditor_.Clip().floatTracks;
            selectedSequencerKeys_.erase(
                std::remove_if(selectedSequencerKeys_.begin(), selectedSequencerKeys_.end(),
                    [&](const KeyframeRef& r) {
                        return r.trackIdx >= tracks.size() || r.keyIdx >= tracks[r.trackIdx].keys.size();
                    }),
                selectedSequencerKeys_.end());
        }
    };

    auto syncAfterUndoRedo = [this, pruneSelectedSequencerKeys]() {
        PruneSelectedEntities();
        PruneLockedInspectorEntities();
        SyncOutlinerToUi();
        if (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::Texture && !inspectedAssetPath_.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_)) {
                std::filesystem::path importPath = rec->absolutePath;
                importPath += ".import";
                TextureImportSettings reloaded{};
                if (SpriteSheetSlicer::LoadTextureImportSidecar(importPath, reloaded, nullptr)) {
                    activeTextureImport_ = std::move(reloaded);
                }
            }
        }
        if (inspectorShowingGraphNode_ && (selectedGraphNodeId_.empty() || !graphEditor_.HasNode(selectedGraphNodeId_))) {
            inspectorShowingGraphNode_ = false;
            selectedGraphNodeId_.clear();
            selectedGraphNodeIds_.clear();
        }
        pruneSelectedSequencerKeys();
        if (activeEditorMode_ == EditorContextMode::Motion &&
            (!motionEditor_.IsLoaded() || motionEditor_.SelectedStateIndex() == MOTION_EDITOR_INVALID_INDEX)) {
            inspectorShowingMotionState_ = false;
        }
        SyncInspectorToUi();
        SyncAssetBrowserToUi();
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            SyncMotionToUi();
        } else {
            SyncSequencerToUi();
            SyncVisualGraphToUi();
        }
        if (xamlController_.SourceText() != lastSyncedXamlSource_) {
            SyncXamlDesignerToUi(true);
            UpdateUiPreviewRunnerContext();
        }
        SyncSceneViewportOverlaysToUi();
        SyncTilemapPaletteToUi();
        if (activeEditorMode_ != EditorContextMode::Motion || !motionEditor_.IsAnim2d() || motionLiveBackdrop_) {
            RenderSceneViewportAndPublishTexture();
            RenderGameViewportAndPublishTexture();
        }
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
    };

    auto snapshotNodeActiveStates = [this]() {
        std::unordered_map<std::uint64_t, bool> states;
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
            const auto& ns = schemaDoc_.Nodes();
            states.reserve(ns.size());
            for (const auto& n : ns) {
                states[n.meta.nodeId] = n.meta.active;
            }
        }
        return states;
    };
    auto syncChangedNodeActiveStates = [this](const std::unordered_map<std::uint64_t, bool>& beforeStates) {
        if (!externalRuntimeBridge_ || !externalRuntimeBridge_->IsConnected() || ActiveRuntimeBridge().IsRunning()) return;
        for (const auto& n : schemaDoc_.Nodes()) {
            const auto it = beforeStates.find(n.meta.nodeId);
            if (it == beforeStates.end() || it->second != n.meta.active) {
                (void)externalRuntimeBridge_->SyncPatchProperty(
                    n.meta.nodeId, "Entity/Active", n.meta.active ? "true" : "false");
            }
        }
    };

    reg("undo", [this, syncAfterUndoRedo, snapshotNodeActiveStates, syncChangedNodeActiveStates](const EditorCommandPayload&) {
        if (IsTilemapEditingLocked()) return false;
        const auto prevActive = snapshotNodeActiveStates();
        const bool ok = transactionBus_.Undo();
        if (ok) syncChangedNodeActiveStates(prevActive);
        syncAfterUndoRedo();
        return ok;
    });

    reg("redo", [this, syncAfterUndoRedo, snapshotNodeActiveStates, syncChangedNodeActiveStates](const EditorCommandPayload&) {
        if (IsTilemapEditingLocked()) return false;
        const auto prevActive = snapshotNodeActiveStates();
        const bool ok = transactionBus_.Redo();
        if (ok) syncChangedNodeActiveStates(prevActive);
        syncAfterUndoRedo();
        return ok;
    });

    // Viewport Overlays, Shading, Gizmos, Camera
    reg("toggle_2d_3d", [this](const EditorCommandPayload&) {
        cameraOrtho2D_ = !cameraOrtho2D_;
        SyncEditorCameraToExternalHost();
        SyncSceneViewportOverlaysToUi();
        SyncOrientationCubeToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        return true;
    });
    reg("toggle_grid", [this](const EditorCommandPayload&) {
        drawWorldGrid_ = !drawWorldGrid_;
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
            (void)externalRuntimeBridge_->SyncPatchProperty(
                0u, "__editor_world_grid", drawWorldGrid_ ? "true" : "false");
        }
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("toggle_2d_colliders", [this](const EditorCommandPayload&) {
        draw2DColliderGizmos_ = !draw2DColliderGizmos_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("toggle_collider_gizmos", [this](const EditorCommandPayload&) {
        drawColliderGizmos_ = !drawColliderGizmos_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("toggle_camera_gizmos", [this](const EditorCommandPayload&) {
        drawCameraGizmos_ = !drawCameraGizmos_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("toggle_light_gizmos", [this](const EditorCommandPayload&) {
        drawLightGizmos_ = !drawLightGizmos_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("toggle_orientation_cube", [this](const EditorCommandPayload&) {
        drawOrientationCube_ = !drawOrientationCube_;
        SyncSceneViewportOverlaysToUi();
        SyncOrientationCubeToUi();
        return true;
    });
    reg("shading_lit", [this](const EditorCommandPayload&) { SetShadingMode(StudioShadingMode::Lit); return true; });
    reg("shading_unlit", [this](const EditorCommandPayload&) { SetShadingMode(StudioShadingMode::Unlit); return true; });
    reg("shading_wireframe", [this](const EditorCommandPayload&) { SetShadingMode(StudioShadingMode::Wireframe); return true; });
    reg("shading_normals", [this](const EditorCommandPayload&) { SetShadingMode(StudioShadingMode::Normals); return true; });
    reg("shading_entity_id", [this](const EditorCommandPayload&) { SetShadingMode(StudioShadingMode::EntityIdDebug); return true; });
    reg("shading_cycle", [this](const EditorCommandPayload&) {
        const auto nextMode = static_cast<StudioShadingMode>((static_cast<std::uint8_t>(shadingMode_) + 1u) % 5u);
        SetShadingMode(nextMode);
        return true;
    });
    reg("snap_camera_front", [this](const EditorCommandPayload&) { SnapCameraToOrientationFace(StudioOrientationFace::PosZ); return true; });
    reg("snap_camera_back", [this](const EditorCommandPayload&) { SnapCameraToOrientationFace(StudioOrientationFace::NegZ); return true; });
    reg("snap_camera_right", [this](const EditorCommandPayload&) { SnapCameraToOrientationFace(StudioOrientationFace::PosX); return true; });
    reg("snap_camera_left", [this](const EditorCommandPayload&) { SnapCameraToOrientationFace(StudioOrientationFace::NegX); return true; });
    reg("snap_camera_top", [this](const EditorCommandPayload&) { SnapCameraToOrientationFace(StudioOrientationFace::PosY); return true; });
    reg("snap_camera_bottom", [this](const EditorCommandPayload&) { SnapCameraToOrientationFace(StudioOrientationFace::NegY); return true; });
    reg("toggle_gizmo_space", [this](const EditorCommandPayload&) {
        localGizmoSpace_ = !localGizmoSpace_;
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("gizmo_select", [this](const EditorCommandPayload&) { SetSelectToolOnly(true); return true; });
    reg("viewport.gizmo_select", [this](const EditorCommandPayload&) { SetSelectToolOnly(true); return true; });
    reg("gizmo_translate", [this](const EditorCommandPayload&) { SetGizmoMode(StudioGizmoMode::Translate); return true; });
    reg("gizmo_rotate", [this](const EditorCommandPayload&) { SetGizmoMode(StudioGizmoMode::Rotate); return true; });
    reg("gizmo_scale", [this](const EditorCommandPayload&) { SetGizmoMode(StudioGizmoMode::Scale); return true; });
    reg("gizmo_rect2d", [this](const EditorCommandPayload&) { SetRect2DGizmoMode(!rect2DGizmoMode_); return true; });
    reg("viewport.gizmo_rect2d", [this](const EditorCommandPayload&) { SetRect2DGizmoMode(!rect2DGizmoMode_); return true; });
    reg("gizmo_toggle_snap", [this](const EditorCommandPayload&) { SetGizmoSnapEnabled(!gizmoSnapEnabled_); return true; });
    reg("toggle_gizmo_pivot_mode", [this](const EditorCommandPayload&) {
        SetGizmoPivotMode(gizmoPivotMode_ == GizmoPivotMode::Pivot ? GizmoPivotMode::Center : GizmoPivotMode::Pivot);
        return true;
    });
    reg("set_gizmo_pivot_mode", [this](const EditorCommandPayload& payload) {
        const bool wantCenter = (payload.textPayload == "Center" || payload.textPayload == "center" || payload.boolVal);
        SetGizmoPivotMode(wantCenter ? GizmoPivotMode::Center : GizmoPivotMode::Pivot);
        return true;
    });
    reg("gizmo_toggle_surface_snap", [this](const EditorCommandPayload&) {
        SetSurfaceSnapEnabled(!surfaceSnapEnabled_);
        return true;
    });
    reg("snap_selected_to_surface", [this](const EditorCommandPayload&) {
        return SnapSelectedEntitiesToSurface();
    });

    auto rebuildOfflineNavMeshCells = [this]() {
        bakedNavMeshCellCenters_.clear();
        bakedNavMeshCellSize_ = 1.0f;

        auto parseVec3Local = [](std::string_view sv, float dx, float dy, float dz) -> StudioVec3 {
            float vals[3]{dx, dy, dz};
            std::size_t idx = 0u, pos = 0u;
            while (pos <= sv.size() && idx < 3u) {
                const std::size_t cm = sv.find(',', pos);
                const std::string tok(cm == std::string_view::npos ? sv.substr(pos) : sv.substr(pos, cm - pos));
                char* endp = nullptr;
                const float f = std::strtof(tok.c_str(), &endp);
                if (endp != tok.c_str() && std::isfinite(f)) vals[idx] = f;
                ++idx;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            return StudioVec3{vals[0], vals[1], vals[2]};
        };

        struct WalkSpan {
            float minX = 0.0f, maxX = 0.0f;
            float minZ = 0.0f, maxZ = 0.0f;
            float topY = 0.0f;
        };
        struct ObstacleBox {
            float minX = 0.0f, maxX = 0.0f;
            float minY = 0.0f, maxY = 0.0f;
            float minZ = 0.0f, maxZ = 0.0f;
        };
        std::vector<WalkSpan> floors;
        std::vector<ObstacleBox> obstacles;

        std::vector<bridge::SchemaTreeNode> nodes;
        schemaDoc_.EnumerateTreeNodes(nodes);
        for (const auto& n : nodes) {
            if (!n.active) continue;
            auto hasCard = [&](std::string_view cid) {
                return std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), cid) != n.attachedCardIds.end();
            };
            if (hasCard("CharacterBody3D") || hasCard("NavAgent3D")) continue;
            if (hasCard("RigidBody3D") && schemaDoc_.GetPropertyValue(n.nodeId, "RigidBody3D", "BodyType") == "Dynamic") {
                continue;
            }
            const StudioVec3 pos = parseVec3Local(schemaDoc_.GetPropertyValue(n.nodeId, "Transform", "Position"), 0.0f, 0.0f, 0.0f);
            const StudioVec3 scl = parseVec3Local(schemaDoc_.GetPropertyValue(n.nodeId, "Transform", "Scale"), 1.0f, 1.0f, 1.0f);
            const float sx = std::max(0.01f, std::fabs(scl.x));
            const float sy = std::max(0.01f, std::fabs(scl.y));
            const float sz = std::max(0.01f, std::fabs(scl.z));

            if (hasCard("Collider3D")) {
                const std::string trig = schemaDoc_.GetPropertyValue(n.nodeId, "Collider3D", "IsTrigger");
                if (trig == "true" || trig == "1") continue;
                const StudioVec3 he = parseVec3Local(schemaDoc_.GetPropertyValue(n.nodeId, "Collider3D", "HalfExtents"), 0.5f, 0.5f, 0.5f);
                const StudioVec3 ofs = parseVec3Local(schemaDoc_.GetPropertyValue(n.nodeId, "Collider3D", "Offset"), 0.0f, 0.0f, 0.0f);
                const bool hasCube = hasCard("MeshRenderer3D") &&
                    (schemaDoc_.GetPropertyValue(n.nodeId, "MeshRenderer3D", "Primitive") == "Cube" ||
                     schemaDoc_.GetPropertyValue(n.nodeId, "MeshRenderer3D", "Primitive").empty());
                const float extX = hasCube ? std::max(std::fabs(he.x), 0.5f * sx) : std::fabs(he.x);
                const float extY = hasCube ? (0.5f * sy) : std::fabs(he.y);
                const float extZ = hasCube ? std::max(std::fabs(he.z), 0.5f * sz) : std::fabs(he.z);
                const float cx = pos.x + ofs.x;
                const float cy = pos.y + ofs.y;
                const float cz = pos.z + ofs.z;
                if (extY <= 0.8f && (extX >= 1.0f || extZ >= 1.0f)) {
                    floors.push_back(WalkSpan{cx - extX, cx + extX, cz - extZ, cz + extZ, cy + extY});
                } else if (extY > 0.5f) {
                    obstacles.push_back(ObstacleBox{cx - extX, cx + extX, cy - extY, cy + extY, cz - extZ, cz + extZ});
                }
            } else if (hasCard("MeshRenderer3D")) {
                const std::string prim = schemaDoc_.GetPropertyValue(n.nodeId, "MeshRenderer3D", "Primitive");
                if (prim == "Plane") {
                    floors.push_back(WalkSpan{pos.x - 0.5f * sx, pos.x + 0.5f * sx, pos.z - 0.5f * sz, pos.z + 0.5f * sz, pos.y});
                } else if ((prim == "Cube" || prim.empty()) && sy <= 1.2f && (sx >= 2.0f || sz >= 2.0f)) {
                    floors.push_back(WalkSpan{pos.x - 0.5f * sx, pos.x + 0.5f * sx, pos.z - 0.5f * sz, pos.z + 0.5f * sz, pos.y + 0.5f * sy});
                }
            }
        }

        if (floors.empty()) {
            floors.push_back(WalkSpan{-4.0f, 4.0f, -4.0f, 4.0f, 0.0f});
        }

        const float cs = bakedNavMeshCellSize_;
        const float agentRadius = 0.35f;
        std::set<std::tuple<int, int, int>> seenCells;
        for (const auto& fl : floors) {
            const int gx0 = static_cast<int>(std::floor((fl.minX + 0.25f) / cs));
            const int gx1 = static_cast<int>(std::ceil((fl.maxX - 0.25f) / cs));
            const int gz0 = static_cast<int>(std::floor((fl.minZ + 0.25f) / cs));
            const int gz1 = static_cast<int>(std::ceil((fl.maxZ - 0.25f) / cs));
            const int gyKey = static_cast<int>(std::lround(fl.topY * 10.0f));
            for (int gz = gz0; gz < gz1 && bakedNavMeshCellCenters_.size() < 2048u; ++gz) {
                for (int gx = gx0; gx < gx1 && bakedNavMeshCellCenters_.size() < 2048u; ++gx) {
                    const float cx = (static_cast<float>(gx) + 0.5f) * cs;
                    const float cz = (static_cast<float>(gz) + 0.5f) * cs;
                    if (cx < fl.minX + 0.1f || cx > fl.maxX - 0.1f || cz < fl.minZ + 0.1f || cz > fl.maxZ - 0.1f) {
                        continue;
                    }
                    bool blocked = false;
                    for (const auto& ob : obstacles) {
                        if (ob.maxY > fl.topY + 0.35f && ob.minY < fl.topY + 1.8f &&
                            cx >= ob.minX - agentRadius && cx <= ob.maxX + agentRadius &&
                            cz >= ob.minZ - agentRadius && cz <= ob.maxZ + agentRadius) {
                            blocked = true;
                            break;
                        }
                    }
                    if (blocked) continue;
                    if (seenCells.emplace(gx, gyKey, gz).second) {
                        bakedNavMeshCellCenters_.push_back(StudioVec3{cx, fl.topY, cz});
                    }
                }
            }
        }
        if (bakedNavMeshCellCenters_.empty()) {
            bakedNavMeshCellCenters_.push_back(StudioVec3{0.0f, 0.0f, 0.0f});
        }
        bakedNavMeshCellCount_ = static_cast<std::uint32_t>(bakedNavMeshCellCenters_.size());
    };

    reg("bake_navmesh_3d", [this, rebuildOfflineNavMeshCells](const EditorCommandPayload&) {
        rebuildOfflineNavMeshCells();
        if (HasExternalRuntimeConnected()) {
            std::size_t remoteCells = 0u;
            if (externalRuntimeBridge_->BakeNavMesh3D(remoteCells) && remoteCells > 0u) {
                bakedNavMeshCellCount_ = static_cast<std::uint32_t>(remoteCells);
            }
            (void)externalRuntimeBridge_->SetNavMeshGizmos(true);
        }
        navMeshGizmosEnabled_ = true;
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "NavMesh3D",
            "Baked 3D NavMesh (" + std::to_string(bakedNavMeshCellCount_) + " walkable cells)");
        return true;
    });

    reg("toggle_navmesh_gizmos", [this, rebuildOfflineNavMeshCells](const EditorCommandPayload&) {
        navMeshGizmosEnabled_ = !navMeshGizmosEnabled_;
        if (navMeshGizmosEnabled_ && bakedNavMeshCellCenters_.empty()) {
            rebuildOfflineNavMeshCells();
        }
        if (HasExternalRuntimeConnected()) {
            (void)externalRuntimeBridge_->SetNavMeshGizmos(navMeshGizmosEnabled_);
        }
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        return true;
    });

    reg("align_camera_with_view", [this](const EditorCommandPayload& payload) {
        std::uint64_t targetId = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (targetId == 0u || !schemaDoc_.NodeExists(targetId)) {
            for (const auto& nr : schemaDoc_.Nodes()) {
                if (!nr.meta.active) continue;
                if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "CameraComponent") != nr.cardOrder.end()) {
                    targetId = nr.meta.nodeId;
                    if (schemaDoc_.GetPropertyValue(targetId, "CameraComponent", "IsPrimary") == "true") {
                        break;
                    }
                }
            }
        }
        if (targetId == 0u || !schemaDoc_.NodeExists(targetId)) return false;

        const float dx = cameraTarget_.x - cameraPos_.x;
        const float dy = cameraTarget_.y - cameraPos_.y;
        const float dz = cameraTarget_.z - cameraPos_.z;
        const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        float pitchDeg = 0.0f;
        float yawDeg = 0.0f;
        if (!cameraOrtho2D_ && len > 1e-4f) {
            constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;
            pitchDeg = std::asin(std::clamp(dy / len, -1.0f, 1.0f)) * kRadToDeg;
            yawDeg = std::atan2(-dx / len, -dz / len) * kRadToDeg;
        }

        char posBuf[96]{};
        std::snprintf(posBuf, sizeof(posBuf), "%.4f,%.4f,%.4f", cameraPos_.x, cameraPos_.y, cameraPos_.z);
        char rotBuf[96]{};
        std::snprintf(rotBuf, sizeof(rotBuf), "%.4f,%.4f,0.0000", pitchDeg, yawDeg);

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        (void)working.SetPropertyDirectWithoutUndo(targetId, "Transform", "Position", posBuf);
        (void)working.SetPropertyDirectWithoutUndo(targetId, "Transform", "Rotation", rotBuf);
        if (const auto* tn = working.FindTreeNode(targetId)) {
            if (std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), "CameraComponent") != tn->attachedCardIds.end()) {
                (void)working.SetPropertyDirectWithoutUndo(
                    targetId, "CameraComponent", "Projection", cameraOrtho2D_ ? "Orthographic2D" : "Perspective3D");
                char fovBuf[48]{};
                if (cameraOrtho2D_) {
                    const float orthoHalf = std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f);
                    std::snprintf(fovBuf, sizeof(fovBuf), "%.4f", orthoHalf);
                    (void)working.SetPropertyDirectWithoutUndo(targetId, "CameraComponent", "OrthoHalfHeight", fovBuf);
                } else {
                    std::snprintf(fovBuf, sizeof(fovBuf), "%.4f", cameraFovDeg_);
                    (void)working.SetPropertyDirectWithoutUndo(targetId, "CameraComponent", "FovDegrees", fovBuf);
                }
            }
        }

        const std::string after = working.SerializeToText();
        if (after == before) return true;
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Align Camera With View", before, after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("set_snap_steps", [this](const EditorCommandPayload& payload) {
        const float tr = static_cast<float>(payload.GetExtraDouble("snapTranslateStep", snapTranslateStep_));
        const float rot = static_cast<float>(payload.GetExtraDouble("snapRotateStep", snapRotateStepDeg_));
        const float sc = static_cast<float>(payload.GetExtraDouble("snapScaleStep", snapScaleStep_));
        SetSnapSteps(tr, rot, sc);
        return true;
    });
    reg("cycle_snap_step", [this](const EditorCommandPayload&) {
        float nextTr = 0.5f;
        float nextRot = 15.0f;
        float nextSc = 0.25f;
        if (snapTranslateStep_ < 0.35f) { nextTr = 0.5f; nextRot = 15.0f; nextSc = 0.25f; }
        else if (snapTranslateStep_ < 0.75f) { nextTr = 1.0f; nextRot = 30.0f; nextSc = 0.5f; }
        else if (snapTranslateStep_ < 1.5f) { nextTr = 2.0f; nextRot = 45.0f; nextSc = 1.0f; }
        else { nextTr = 0.25f; nextRot = 5.0f; nextSc = 0.1f; }
        SetSnapSteps(nextTr, nextRot, nextSc);
        return true;
    });
    reg("set_fly_speed", [this](const EditorCommandPayload& payload) {
        SetFlySpeed(payload.floatVal > 0.0f ? payload.floatVal : 8.0f);
        (void)SavePreferencesToConfig();
        return true;
    });
    reg("open_editor_preferences", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        return appHost_.InvokeScriptMethod(rootObj, "HostOpenEditorPreferences");
    });
    reg("focus_selected", [this](const EditorCommandPayload&) { FocusCameraOnSelected(); return true; });
    reg("frame_all", [this](const EditorCommandPayload&) {
        cameraTarget_ = {0.0f, 0.5f, 0.0f};
        cameraPos_ = {0.0f, 4.0f, 9.5f};
        SyncOrientationCubeToUi();
        SyncStatusBarToUi();
        return true;
    });
    auto pan2dOrFly = [this](float dx2d, float dy2d, float dx3d, float dz3d) {
        if (cameraOrtho2D_) {
            const float step = std::max(0.25f, std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f) * 0.16f);
            cameraPos_.x += dx2d * step;
            cameraTarget_.x += dx2d * step;
            cameraPos_.y += dy2d * step;
            cameraTarget_.y += dy2d * step;
        } else {
            cameraPos_.x += dx3d; cameraTarget_.x += dx3d;
            cameraPos_.z += dz3d; cameraTarget_.z += dz3d;
        }
        SyncEditorCameraToExternalHost();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
    };
    reg("cam_fly_fwd", [this, pan2dOrFly](const EditorCommandPayload&) { pan2dOrFly(0.0f, 1.0f, 0.0f, -0.8f); return true; });
    reg("cam_fly_back", [this, pan2dOrFly](const EditorCommandPayload&) { pan2dOrFly(0.0f, -1.0f, 0.0f, 0.8f); return true; });
    reg("cam_fly_left", [this, pan2dOrFly](const EditorCommandPayload&) { pan2dOrFly(-1.0f, 0.0f, -0.8f, 0.0f); return true; });
    reg("cam_fly_right", [this, pan2dOrFly](const EditorCommandPayload&) { pan2dOrFly(1.0f, 0.0f, 0.8f, 0.0f); return true; });
    reg("cam_fly_up", [this](const EditorCommandPayload&) { cameraPos_.y += 0.8f; cameraTarget_.y += 0.8f; SyncEditorCameraToExternalHost(); SyncHardwareGizmosToUi(); RenderSceneViewportAndPublishTexture(); return true; });
    reg("cam_fly_down", [this](const EditorCommandPayload&) { cameraPos_.y -= 0.8f; cameraTarget_.y -= 0.8f; SyncEditorCameraToExternalHost(); SyncHardwareGizmosToUi(); RenderSceneViewportAndPublishTexture(); return true; });
    reg("viewport_fly_state", [this](const EditorCommandPayload& payload) {
        SetViewportFlyInputState(static_cast<std::uint32_t>(payload.modifiers), payload.GetExtraBool("shift", false));
        return true;
    });
    reg("clear_viewport_fly", [this](const EditorCommandPayload&) {
        rightMouseHeld_ = false;
        flyShiftHeld_ = false;
        flyInputMask_ = 0u;
        heldViewportKeys_.clear();
        isCameraDragging_ = false;
        return true;
    });
    reg("cancel_viewport_marquee", [this](const EditorCommandPayload&) {
        CancelViewportMarquee();
        return true;
    });
    reg("cancel_gizmo_drag", [this](const EditorCommandPayload&) {
        return CancelActiveGizmoDrag();
    });
    reg("viewport_key_down", [this](const EditorCommandPayload& payload) {
        HandleViewportKeyInput(payload.keyCode, static_cast<std::uint8_t>(payload.modifiers), true);
        return true;
    });
    reg("viewport_key_up", [this](const EditorCommandPayload& payload) {
        HandleViewportKeyInput(payload.keyCode, static_cast<std::uint8_t>(payload.modifiers), false);
        return true;
    });
    reg("viewport_bookmark_set", [this](const EditorCommandPayload& payload) {
        const int slot = payload.rewindIndex > 0 ? payload.rewindIndex : static_cast<int>(payload.GetExtraInt("slot", 0));
        return SaveCameraBookmark(slot);
    });
    reg("viewport_bookmark_goto", [this](const EditorCommandPayload& payload) {
        const int slot = payload.rewindIndex > 0 ? payload.rewindIndex : static_cast<int>(payload.GetExtraInt("slot", 0));
        return RecallCameraBookmark(slot);
    });
    reg("set_keybinding_preset", [this](const EditorCommandPayload& payload) {
        std::string low = payload.textPayload;
        for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        KeybindingPreset preset = KeybindingPreset::UnityUe;
        if (low == "godot") preset = KeybindingPreset::Godot;
        else if (low == "blender") preset = KeybindingPreset::Blender;
        return SetKeybindingPreset(preset, true);
    });
    reg("keybinding_preset_unity", [this](const EditorCommandPayload&) {
        return SetKeybindingPreset(KeybindingPreset::UnityUe, true);
    });
    reg("keybinding_preset_godot", [this](const EditorCommandPayload&) {
        return SetKeybindingPreset(KeybindingPreset::Godot, true);
    });
    reg("keybinding_preset_blender", [this](const EditorCommandPayload&) {
        return SetKeybindingPreset(KeybindingPreset::Blender, true);
    });
    reg("set_keybinding", [this](const EditorCommandPayload& payload) {
        const std::string& actionId = !payload.inputAction.empty() ? payload.inputAction : payload.propPath;
        if (actionId.empty()) return false;
        KeyChord chord{};
        if (!payload.textPayload.empty()) {
            if (!KeyChord::Parse(payload.textPayload, chord)) return false;
        } else if (payload.keyCode > 0u) {
            chord.keyCode = payload.keyCode;
            chord.modifiers = static_cast<std::uint8_t>(payload.modifiers & 7);
        } else {
            return false;
        }
        const std::string ctx = payload.GetExtraString("context", "global");
        if (!keybindings_.SetBinding(actionId, chord, ctx)) return false;
        (void)SaveKeybindingsToConfig();
        SyncKeybindingsToUi();
        return true;
    });
    reg("save_keybindings", [this](const EditorCommandPayload&) {
        return SaveKeybindingsToConfig();
    });

    // Dock Layout & Pane Activation
    reg("pane_maximize", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostToggleMaximizeActivePane");
    });
    reg("layout_dirty", [this](const EditorCommandPayload&) {
        layoutDirty_ = true;
        lastAppliedLayoutPreset_.clear();
        return true;
    });
    reg("save_layout", [this](const EditorCommandPayload&) {
        const bool ok = SaveDockLayout();
        if (ok) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
                const std::string msg = isZh ? "已保存工作台布局" : "Saved workspace layout";
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostShowToast",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"success"}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
            }
        }
        return ok;
    });
    auto sanitizeLayoutFileStem = [](std::string_view raw) -> std::string {
        std::string out;
        for (const char ch : raw) {
            const auto uc = static_cast<unsigned char>(ch);
            if (std::isalnum(uc) || ch == '_' || ch == '-' || ch == ' ') {
                out.push_back(ch == ' ' ? '_' : ch);
            }
        }
        while (!out.empty() && (out.front() == '_' || out.front() == '-')) out.erase(out.begin());
        while (!out.empty() && (out.back() == '_' || out.back() == '-')) out.pop_back();
        if (out.size() > 40u) out.resize(40u);
        return out;
    };
    auto syncCustomLayoutsToUi = [this]() {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return;
        const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
        const std::filesystem::path dir = base / ".aerocache" / "layouts";
        std::error_code ec;
        std::vector<std::string> names;
        if (std::filesystem::is_directory(dir, ec)) {
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".layout") {
                    names.push_back(ToUtf8GenericStr(entry.path().stem()));
                }
            }
        }
        std::sort(names.begin(), names.end());
        std::string joined;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (i > 0u) joined.push_back('\n');
            joined += names[i];
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetCustomLayouts",
            {aero::UnifiedValue{aero::StringValue{std::string_view{joined}}}});
    };
    auto syncFavoritesToUi = [this]() {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return;
        const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
        const std::filesystem::path favFile = base / ".aerocache" / "favorites.cfg";
        std::error_code ec;
        std::string raw;
        if (std::filesystem::exists(favFile, ec)) {
            raw = ReadFileUtf8(favFile);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetFavoriteFolders",
            {aero::UnifiedValue{aero::StringValue{std::string_view{raw}}}});
    };
    reg("sync_user_workbench_state", [syncCustomLayoutsToUi, syncFavoritesToUi](const EditorCommandPayload&) {
        syncCustomLayoutsToUi();
        syncFavoritesToUi();
        return true;
    });
    reg("save_custom_layout", [this, sanitizeLayoutFileStem, syncCustomLayoutsToUi](const EditorCommandPayload& payload) {
        const std::string stem = sanitizeLayoutFileStem(payload.textPayload);
        if (stem.empty()) return false;
        const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
        const std::filesystem::path target = base / ".aerocache" / "layouts" / (stem + ".layout");
        if (!SaveDockLayout(target)) return false;
        syncCustomLayoutsToUi();
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
            const std::string msg = (isZh ? "已保存自定义布局: " : "Saved layout preset: ") + stem;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostShowToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"success"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
        return true;
    });
    reg("load_custom_layout", [this, sanitizeLayoutFileStem](const EditorCommandPayload& payload) {
        const std::string stem = sanitizeLayoutFileStem(payload.textPayload);
        if (stem.empty()) return false;
        const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
        const std::filesystem::path target = base / ".aerocache" / "layouts" / (stem + ".layout");
        if (!RestoreDockLayout(target)) return false;
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
            const std::string msg = (isZh ? "已加载布局: " : "Applied layout: ") + stem;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostShowToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"info"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
        return true;
    });
    reg("delete_custom_layout", [this, sanitizeLayoutFileStem, syncCustomLayoutsToUi](const EditorCommandPayload& payload) {
        const std::string stem = sanitizeLayoutFileStem(payload.textPayload);
        if (stem.empty()) return false;
        const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
        const std::filesystem::path target = base / ".aerocache" / "layouts" / (stem + ".layout");
        std::error_code ec;
        const bool removed = std::filesystem::remove(target, ec);
        syncCustomLayoutsToUi();
        return removed;
    });
    reg("set_favorite_folders", [this](const EditorCommandPayload& payload) {
        const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
        const std::filesystem::path favFile = base / ".aerocache" / "favorites.cfg";
        return WriteFileUtf8(favFile, payload.textPayload);
    });
    reg("show_in_explorer", [this](const EditorCommandPayload& payload) {
        const std::filesystem::path root = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
        std::string rel = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        while (!rel.empty() && (rel.front() == '/' || rel.front() == '\\')) rel.erase(rel.begin());
        const std::filesystem::path fullPath = (rel.empty() || rel == ".") ? root : (root / U8Path(rel));
        std::error_code ec;
        const bool isFile = std::filesystem::is_regular_file(fullPath, ec);
#ifdef _WIN32
        if (!config_.headless) {
            std::wstring cmdLine = isFile
                ? (L"explorer.exe /select,\"" + fullPath.wstring() + L"\"")
                : (L"explorer.exe \"" + fullPath.wstring() + L"\"");
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            if (CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
        }
#endif
        AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Reveal in Explorer: " + ToUtf8GenericStr(fullPath));
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
            const std::string msg = (isZh ? "已在资源管理器定位: " : "Revealed in Explorer: ") + (rel.empty() ? "." : rel);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostShowToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"info"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
        return true;
    });
    reg("reset_layout", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        (void)appHost_.InvokeScriptMethod(rootObj, "HostResetDockLayout");
        lastAppliedLayoutPreset_ = "default";
        layoutDirty_ = true;
        AppendConsoleLog(ConsoleSeverity::Info, "Layout", "Reset dock layout to defaults");
        return true;
    });
    auto regPaneFocus = [this, &reg](std::string cmdId, std::string paneId) {
        reg(std::move(cmdId), [this, paneId = std::move(paneId)](const EditorCommandPayload&) {
            const aero::ObjectRef rootObj = appHost_.RootScriptObject();
            if (!rootObj.valid()) return false;
            layoutDirty_ = true;
            return appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{paneId}}}});
        });
    };
    regPaneFocus("focus_pane_hierarchy", "hierarchy");
    regPaneFocus("focus_pane_project", "project");
    regPaneFocus("focus_pane_document_stage", "document_stage");
    regPaneFocus("focus_pane_animation", "animation");
    regPaneFocus("focus_pane_diagnostics", "diagnostics");
    regPaneFocus("focus_pane_outliner", "hierarchy");
    regPaneFocus("focus_pane_xaml_objects", "hierarchy");
    regPaneFocus("focus_pane_inspector", "inspector");
    regPaneFocus("focus_pane_assets", "project");
    regPaneFocus("focus_pane_sequencer", "animation");
    regPaneFocus("focus_pane_xaml_storyboard", "animation");

    reg("focus_pane_viewport", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        if (!activeScenePath_.empty()) {
            activeEditorMode_ = EditorContextMode::Scene;
            OpenOrFocusDocumentTab(activeScenePath_, DocumentAssetKind::Scene, true);
        } else {
            const AssetRecord* fallbackScene = nullptr;
            if (!projectSettings_.startupScenePath.empty()) {
                fallbackScene = assetDb_.FindByRelativePath(projectSettings_.startupScenePath);
            }
            if (!fallbackScene) {
                const auto scenes = assetDb_.AssetsOfKind(AssetKind::Scene);
                for (const auto& s : scenes) {
                    if (s.relativePath.find("prefab") == std::string::npos) {
                        fallbackScene = &s;
                        break;
                    }
                }
                if (!fallbackScene && !scenes.empty()) {
                    fallbackScene = &scenes.front();
                }
            }
            if (fallbackScene) {
                EditorCommandPayload openPl{};
                openPl.assetPath = fallbackScene->relativePath;
                if (ExecuteCommand("open_asset", openPl)) {
                    return true;
                }
            }
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDocumentStageMode",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"scene"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
        }
        return appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
    });
    reg("focus_pane_xaml", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        if (!activeXamlPath_.empty()) {
            activeEditorMode_ = EditorContextMode::Xaml;
            OpenOrFocusDocumentTab(activeXamlPath_, DocumentAssetKind::Xaml, true);
        } else {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDocumentStageMode",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
        }
        return appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
    });
    reg("focus_pane_script", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        if (!activeScriptPath_.empty()) {
            activeEditorMode_ = EditorContextMode::Script;
            OpenOrFocusDocumentTab(activeScriptPath_, DocumentAssetKind::Script, true);
        } else {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDocumentStageMode",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
        }
        return appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
    });
    reg("focus_pane_agraph", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        if (!activeGraphPath_.empty()) {
            activeEditorMode_ = EditorContextMode::Graph;
            OpenOrFocusDocumentTab(activeGraphPath_, DocumentAssetKind::Graph, true);
        } else {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDocumentStageMode",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"graph"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
        }
        return appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
    });
    reg("focus_pane_game_viewport", [this](const EditorCommandPayload& payload) {
        if (payload.GetExtraBool("split", false)) {
            return ExecuteCommand("toggle_split_game_view", {});
        }
        if (ActiveRuntimeBridge().IsRunning()) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostEnterInPlacePlay",
                    {aero::UnifiedValue{HasExternalRuntimeConnected()}});
                return appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            }
            return true;
        }
        return ExecuteCommand("play", {});
    });
    reg("focus_pane_tilemap_palette", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        bool hasTilemap = false;
        if (activeEditorMode_ == EditorContextMode::Scene && selectedEntityId_ != 0u) {
            if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
                hasTilemap = NodeHasCardId(tn, "Tilemap2D") ||
                             NodeHasCardId(tn, "TilemapGrid") ||
                             NodeHasCardId(tn, "TilemapLayer");
            }
        }
        tilemapDrawerOpen_ = false;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetTilemapDrawerOpen",
            {aero::UnifiedValue{hasTilemap}});
        if (!hasTilemap) {
            AppendConsoleLog(ConsoleSeverity::Info, "Tilemap", "Select a TilemapGrid, TilemapLayer, or Tilemap2D entity to use Tilemap Brushes in Inspector");
            return true;
        }
        return true;
    });
    reg("close_tilemap_brushes", [this](const EditorCommandPayload&) {
        tilemapDrawerOpen_ = false;
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetTilemapDrawerOpen",
                {aero::UnifiedValue{false}});
        }
        return true;
    });
    reg("focus_pane_console", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetDiagnosticsFilter",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"console"}}}});
        return appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"diagnostics"}}}});
    });
    reg("focus_pane_validator", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetDiagnosticsFilter",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"validator"}}}});
        return appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"diagnostics"}}}});
    });
    reg("focus_pane_debugger", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(
            rootObj, "HostEnsureBottomDeckTabVisible",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"debugger"}}},
             aero::UnifiedValue{true}});
    });
    reg("focus_pane_profiler", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(
            rootObj, "HostEnsureBottomDeckTabVisible",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"profiler"}}},
             aero::UnifiedValue{true}});
    });
    reg("toggle_debugger_tab", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        return appHost_.InvokeScriptMethod(
            rootObj, "HostToggleBottomDeckTab",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"debugger"}}}});
    });
    reg("toggle_profiler_tab", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        return appHost_.InvokeScriptMethod(
            rootObj, "HostToggleBottomDeckTab",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"profiler"}}}});
    });
    auto openUndoHistory = [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        SyncUndoHistoryToUi();
        return appHost_.InvokeScriptMethod(rootObj, "HostOpenUndoHistoryDialog");
    };
    reg("focus_pane_history", openUndoHistory);
    reg("open_undo_history", openUndoHistory);
    reg("toggle_split_game_view", [this](const EditorCommandPayload&) {
        splitGameViewEnabled_ = !splitGameViewEnabled_;
        if (splitGameViewEnabled_ && !ActiveRuntimeBridge().IsRunning()) {
            (void)ExecuteCommand("play", {});
            splitGameViewEnabled_ = true;
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetSplitGameView",
                {aero::UnifiedValue{splitGameViewEnabled_}});
        }
        return true;
    });
    reg("popout_game_view", [this](const EditorCommandPayload&) {
        if (!ActiveRuntimeBridge().IsRunning()) {
            (void)ExecuteCommand("play", {});
        }
        return TearOffShellPane("game_viewport");
    });

    reg("apply_layout_preset", [this](const EditorCommandPayload& payload) {
        const std::string preset = payload.textPayload.empty()
            ? payload.GetExtraString("preset", "Default")
            : payload.textPayload;
        return ApplyLayoutPreset(preset);
    });
    reg("layout_preset_default", [this](const EditorCommandPayload&) { return ApplyLayoutPreset("Default"); });
    reg("layout_preset_2d", [this](const EditorCommandPayload&) { return ApplyLayoutPreset("2D"); });
    reg("layout_preset_animation", [this](const EditorCommandPayload&) { return ApplyLayoutPreset("Animation"); });
    reg("layout_preset_scripting", [this](const EditorCommandPayload&) { return ApplyLayoutPreset("Scripting"); });
    reg("layout_preset_tall", [this](const EditorCommandPayload&) { return ApplyLayoutPreset("Tall"); });
    reg("layout_preset_ui", [this](const EditorCommandPayload&) { return ApplyLayoutPreset("ui"); });

    reg("console_clear", [this](const EditorCommandPayload&) {
        ClearConsoleLogs();
        return true;
    });
    reg("file.save", [this](const EditorCommandPayload& payload) {
        if (inspectorShowingAsset_) {
            if (inspectedAssetKind_ == InspectedAssetKind::Material) (void)ExecuteCommand("mat_save", payload);
            else if (inspectedAssetKind_ == InspectedAssetKind::Texture) (void)ExecuteCommand("tex_save_import", payload);
            else if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf) (void)ExecuteCommand("gltf_save_import", payload);
        }
        const EditorContextMode effMode =
            (activeEditorMode_ == EditorContextMode::AssetPreview) ? prevNonAssetEditorMode_ : activeEditorMode_;
        if (effMode == EditorContextMode::Xaml && !activeXamlPath_.empty()) {
            return ExecuteCommand("save_xaml", payload);
        }
        if (effMode == EditorContextMode::Script && !activeScriptPath_.empty()) {
            return ExecuteCommand("save_hotreload", payload);
        }
        if (effMode == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            return ExecuteCommand("motion_save", payload);
        }
        if (effMode == EditorContextMode::Graph) {
            return ExecuteCommand("graph_save_compile", payload);
        }
        if (effMode == EditorContextMode::Sequencer) {
            return ExecuteCommand("seq_save", payload);
        }
        return SaveActiveScene(nullptr);
    });
    reg("show_about", [this](const EditorCommandPayload&) {
        AppendConsoleLog(ConsoleSeverity::Info, "AeroStudio", "AeroStudio Dual-Domain Workbench (Zero-RTTI AeroEngine + RealScript + AeroGUI2)");
        if (!config_.headless) {
            (void)InvokeShellMethod(appHost_, "HostOpenAboutModal", {});
        }
        return true;
    });

    // Schema Node / Entity Creation
    auto createTilemapLayerEntity = [this](
                                        std::uint64_t preferredGridOrLayerId,
                                        std::string_view layerKindStr,
                                        std::string_view explicitName) -> bool {
        if (!projectSettings_.HasCapability("scene3d") && !projectSettings_.HasCapability("scene2d")) {
            return false;
        }
        std::uint64_t gridId = 0u;
        if (preferredGridOrLayerId != 0u) {
            if (const auto* ptn = schemaDoc_.FindTreeNode(preferredGridOrLayerId)) {
                if (NodeHasCardId(ptn, "TilemapGrid")) {
                    gridId = preferredGridOrLayerId;
                } else if (NodeHasCardId(ptn, "TilemapLayer")) {
                    gridId = FindAncestorTilemapGridId(schemaDoc_, preferredGridOrLayerId);
                }
            }
        }
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        if (gridId == 0u) {
            const std::string gridName = "TilemapGrid_" + std::to_string(working.NodeCount() + 1u);
            gridId = working.CreateNode(gridName, 0u);
            if (gridId == 0u) return false;
            (void)working.AddComponentCard(gridId, "TilemapGrid");
        }

        const auto existingLayers = CollectGridTilemapLayerIds(working, gridId);
        int maxSort = -1;
        for (const auto lid : existingLayers) {
            const std::string sp = working.GetPropertyValue(lid, "TilemapLayer", "SortingOrder");
            const int sVal = sp.empty() ? 0 : std::atoi(sp.c_str());
            maxSort = std::max(maxSort, sVal);
        }

        const int lk = ParseTilemapLayerKindIndex(layerKindStr);
        std::string defaultName = "Layer_" + std::to_string(existingLayers.size());
        bool colEnabled = false;
        bool oneWay = false;
        int sortOrd = existingLayers.empty() ? 0 : (maxSort + 1);
        std::string tint = "#FFFFFFFF";
        if (lk == 1) {
            defaultName = existingLayers.empty() ? "Terrain" : ("Collision_" + std::to_string(existingLayers.size()));
            colEnabled = true;
            sortOrd = existingLayers.empty() ? 0 : (maxSort + 1);
        } else if (lk == 2) {
            defaultName = "OneWayPlatforms_" + std::to_string(existingLayers.size());
            colEnabled = true;
            oneWay = true;
            sortOrd = std::max(1, maxSort + 1);
        } else if (lk == 3) {
            defaultName = "Nav_Walkable";
            colEnabled = false;
            sortOrd = 100;
            tint = "#7336DA73";
        } else if (lk == 4) {
            defaultName = "FogOfWar";
            colEnabled = false;
            sortOrd = 110;
            tint = "#A61F243D";
        } else if (lk == 5) {
            defaultName = "BuildGrid";
            colEnabled = false;
            sortOrd = 105;
            tint = "#7338BDF8";
        } else {
            defaultName = existingLayers.empty() ? "Background" : ("Decor_" + std::to_string(existingLayers.size()));
            colEnabled = false;
        }
        const std::string layerName = !explicitName.empty() ? std::string(explicitName) : defaultName;

        const std::uint64_t layerId = working.CreateNode(layerName, gridId);
        if (layerId == 0u) return false;
        (void)working.AddComponentCard(layerId, "TilemapLayer");
        static constexpr const char* kKindNames[6] = {"Visual", "Collision", "OneWayPlatform", "Navigation", "FogOfWar", "BuildGrid"};
        (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "LayerKind", kKindNames[std::clamp(lk, 0, 5)]);
        (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "SortingOrder", std::to_string(sortOrd));
        (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "CollisionEnabled", colEnabled ? "true" : "false");
        (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "OneWayPlatform", oneWay ? "true" : "false");
        (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "CollisionLayer", "1");
        (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "Color", tint);

        const TilemapDocInfo gInfo = ReadTilemapDocInfo(working, gridId);
        const std::vector<int> emptyCells(static_cast<std::size_t>(std::max(1, gInfo.width) * std::max(1, gInfo.height)), 0);
        (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "Cells", EncodeTilemapRle64(emptyCells));

        const std::string after = working.SerializeToText();
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Create TilemapLayer " + layerName,
                before,
                after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (!ActiveRuntimeBridge().IsRunning() && externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        selectedEntityId_ = layerId;
        selectedEntityIds_ = {layerId};
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    };

    reg("create_tilemap_grid", [this](const EditorCommandPayload&) {
        if (!projectSettings_.HasCapability("scene3d") && !projectSettings_.HasCapability("scene2d")) {
            return false;
        }
        const std::string before = schemaDoc_.SerializeToText();
        const std::string gridName = "TilemapGrid_" + std::to_string(schemaDoc_.NodeCount() + 1u);
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        (void)working.ParseFromText(before, nullptr);
        const std::uint64_t gridId = working.CreateNode(gridName, 0u);
        if (gridId == 0u) return false;
        (void)working.AddComponentCard(gridId, "TilemapGrid");
        const std::uint64_t layerId = working.CreateNode("Terrain", gridId);
        if (layerId != 0u) {
            (void)working.AddComponentCard(layerId, "TilemapLayer");
            (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "LayerKind", "Collision");
            (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "SortingOrder", "0");
            (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "CollisionEnabled", "true");
            const std::vector<int> emptyCells(32u, 0);
            (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "Cells", EncodeTilemapRle64(emptyCells));
        }
        const std::string after = working.SerializeToText();
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Create " + gridName, before, after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (!ActiveRuntimeBridge().IsRunning() && externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        const std::uint64_t selId = (layerId != 0u) ? layerId : gridId;
        selectedEntityId_ = selId;
        selectedEntityIds_ = {selId};
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("create_tilemap_layer", [this, createTilemapLayerEntity](const EditorCommandPayload& payload) {
        const std::string kindStr = payload.GetExtraString("layerKind", "Visual");
        return createTilemapLayerEntity(selectedEntityId_, kindStr, payload.textPayload);
    });

    auto regCreateEntity = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, cmd = cmdId](const EditorCommandPayload& payload) {
            if (cmd == "create_tilemap") {
                return ExecuteCommand("create_tilemap_grid", payload);
            }
            if (cmd != "create_empty" &&
                !projectSettings_.HasCapability("scene3d") &&
                !projectSettings_.HasCapability("scene2d")) {
                AppendConsoleLog(ConsoleSeverity::Warn, "Capabilities",
                    "Command '" + cmd + "' disabled by project capabilities (" + projectSettings_.CapabilitiesSummary() + ")");
                return false;
            }
            std::string prefix = "Entity_";
            std::string extraCard;
            std::string meshPrim = "Cube";

            if (cmd == "create_empty") prefix = "Empty_";
            else if (cmd == "create_sprite" || cmd == "create_sprite_2d") { prefix = "Sprite2D_"; extraCard = "Sprite2D"; }
            else if (cmd == "create_socket_2d") { prefix = "Socket2D_"; extraCard = "Socket2D"; }
            else if (cmd == "create_camera") { prefix = "Camera_"; extraCard = "CameraComponent"; }
            else if (cmd == "create_light") { prefix = "Light_"; extraCard = "DirectionalLight3D"; }
            else if (cmd == "create_point_light") { prefix = "PointLight_"; extraCard = "PointLight3D"; }
            else if (cmd == "create_spot_light") { prefix = "SpotLight_"; extraCard = "SpotLight3D"; }
            else if (cmd == "create_world_env") { prefix = "WorldEnv_"; extraCard = "WorldEnvironment"; }
            else if (cmd == "create_audio_source") { prefix = "AudioSource_"; extraCard = "AudioSource"; }
            else if (cmd == "create_character_3d") { prefix = "Character3D_"; extraCard = "CharacterBody3D"; }
            else if (cmd == "create_particle_3d") { prefix = "Particle3D_"; extraCard = "ParticleEmitter3D"; }
            else if (cmd == "create_nav_agent_3d") { prefix = "NavAgent3D_"; extraCard = "NavAgent3D"; }
            else if (cmd == "create_world_space_ui") { prefix = "WorldSpaceUI_"; extraCard = "UiDocumentMount"; }
            else if (cmd == "create_point_light_2d") { prefix = "PointLight2D_"; extraCard = "PointLight2D"; }
            else if (cmd == "create_particle_2d") { prefix = "Particle2D_"; extraCard = "ParticleEmitter2D"; }
            else if (cmd == "create_collider_2d" || cmd == "create_collision_2d") { prefix = "Collision2D_"; extraCard = "Collision2D"; }
            else if (cmd == "create_character_2d") { prefix = "Character2D_"; extraCard = "CharacterBody2D"; }
            else {
                extraCard = "MeshRenderer3D";
                if (cmd == "create_sphere") { prefix = "Sphere_"; meshPrim = "Sphere"; }
                else if (cmd == "create_plane") { prefix = "Plane_"; meshPrim = "Plane"; }
                else { prefix = "Cube_"; meshPrim = "Cube"; }
            }

            const std::string before = schemaDoc_.SerializeToText();
            const std::string baseName = prefix + std::to_string(schemaDoc_.NodeCount() + 1u);
            std::uint64_t parentId = 0u;
            if (payload.extras.count("parentId")) {
                parentId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("parentId", 0)));
            } else if (payload.parentEntityId != 0u) {
                parentId = payload.parentEntityId;
            } else if (payload.GetExtraBool("asChild", false) && selectedEntityId_ != 0u) {
                parentId = selectedEntityId_;
            }

            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
            (void)working.ParseFromText(before, nullptr);
            if (parentId != 0u && !working.FindTreeNode(parentId)) {
                parentId = 0u;
            }
            const std::uint64_t nid = working.CreateNode(baseName, parentId);
            if (nid == 0u) return false;
            if (!extraCard.empty()) {
                (void)working.AddComponentCard(nid, extraCard);
                if (extraCard == "MeshRenderer3D") {
                    (void)working.SetPropertyDirectWithoutUndo(nid, "MeshRenderer3D", "Primitive", meshPrim);
                } else if (cmd == "create_character_3d") {
                    (void)working.SetPropertyDirectWithoutUndo(nid, "Transform", "Position", "0.0000,0.9000,0.0000");
                    (void)working.AddComponentCard(nid, "Collider3D");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "Collider3D", "Shape", "Capsule");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "Collider3D", "HalfExtents", "0.4,0.9,0.4");
                    (void)working.AddComponentCard(nid, "MeshRenderer3D");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "MeshRenderer3D", "Primitive", "Cube");
                } else if (cmd == "create_nav_agent_3d") {
                    (void)working.SetPropertyDirectWithoutUndo(nid, "Transform", "Position", "0.0000,0.9000,0.0000");
                    (void)working.AddComponentCard(nid, "Collider3D");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "Collider3D", "Shape", "Capsule");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "Collider3D", "HalfExtents", "0.4,0.9,0.4");
                    (void)working.AddComponentCard(nid, "MeshRenderer3D");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "MeshRenderer3D", "Primitive", "Cube");
                } else if (cmd == "create_world_space_ui") {
                    (void)working.SetPropertyDirectWithoutUndo(nid, "Transform", "Position", "0.0000,1.2000,0.0000");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "UiDocumentMount", "WorldSpace", "true");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "UiDocumentMount", "DepthOcclude", "true");
                    (void)working.SetPropertyDirectWithoutUndo(nid, "UiDocumentMount", "Interactable", "true");
                    if (!projectSettings_.startupXamlPath.empty()) {
                        (void)working.SetPropertyDirectWithoutUndo(nid, "UiDocumentMount", "XamlPath", projectSettings_.startupXamlPath);
                    }
                }
            }
            const std::string after = working.SerializeToText();
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Create " + baseName, before, after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (!ActiveRuntimeBridge().IsRunning() && externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = nid;
            selectedEntityIds_ = {nid};
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        });
    };
    for (const char* createId : {
             "create_empty", "create_cube", "create_sphere", "create_plane",
             "create_camera", "create_light", "create_point_light", "create_spot_light",
             "create_world_env", "create_audio_source", "create_character_3d", "create_particle_3d",
             "create_nav_agent_3d", "create_world_space_ui", "create_sprite", "create_sprite_2d",
             "create_collision_2d", "create_socket_2d", "create_tilemap",
             "create_point_light_2d", "create_particle_2d", "create_collider_2d", "create_character_2d"}) {
        regCreateEntity(createId);
    }

    reg("duplicate_entity", [this](const EditorCommandPayload&) {
        if (selectedEntityIds_.empty()) return false;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        (void)working.ParseFromText(before, nullptr);

        std::vector<std::uint64_t> createdIds;
        for (const auto id : selectedEntityIds_) {
            const auto* srcNode = working.FindTreeNode(id);
            if (!srcNode) continue;
            const std::uint64_t dupId = working.CreateNode(srcNode->name + "_Copy", srcNode->parentId);
            if (dupId == 0u) continue;
            for (const auto& cid : srcNode->attachedCardIds) {
                (void)working.AddComponentCard(dupId, cid);
            }
            std::vector<bridge::PropertyCardSchema> srcCards;
            if (working.GetNodePropertySchema(id, srcCards)) {
                for (const auto& c : srcCards) {
                    for (const auto& f : c.fields) {
                        if (c.cardId == "Entity" && (f.path == "Name" || f.path == "UniqueName")) continue;
                        (void)working.SetPropertyDirectWithoutUndo(dupId, c.cardId, f.path, f.currentValue);
                    }
                }
            }
            const float px = std::strtof(working.GetPropertyValue(dupId, "Transform", "Position.X").c_str(), nullptr);
            char bx[48]{};
            std::snprintf(bx, sizeof(bx), "%.4f", px + 1.0f);
            (void)working.SetPropertyDirectWithoutUndo(dupId, "Transform", "Position.X", bx);
            createdIds.push_back(dupId);
        }
        if (createdIds.empty()) return false;
        const std::string after = working.SerializeToText();
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Duplicate " + std::to_string(createdIds.size()) + " Nodes", before, after,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        selectedEntityIds_ = std::move(createdIds);
        selectedEntityId_ = selectedEntityIds_.back();
        if (!ActiveRuntimeBridge().IsRunning() && externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected()) {
            (void)externalRuntimeBridge_->SyncLoadScene(after, true);
        }
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("delete_entity", [this](const EditorCommandPayload&) {
        if (selectedEntityIds_.empty()) return false;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        (void)working.ParseFromText(before, nullptr);

        bool anyDeleted = false;
        for (const auto id : selectedEntityIds_) {
            if (working.NodeExists(id) && working.DeleteNode(id)) {
                anyDeleted = true;
            }
        }
        if (!anyDeleted) return false;
        const std::string after = working.SerializeToText();
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Delete Selected Nodes", before, after,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        PruneLockedInspectorEntities();
        std::vector<bridge::SchemaTreeNode> rem;
        schemaDoc_.EnumerateTreeNodes(rem);
        selectedEntityId_ = rem.empty() ? 0u : rem.front().nodeId;
        selectedEntityIds_.clear();
        if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
        activeGizmoAxis_ = StudioGizmoAxis::None;
        hoveredGizmoAxis_ = StudioGizmoAxis::None;
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnSelectionChanged);
        return true;
    });

    // Outliner Hierarchy Commands
    reg("toggle_entity_active", [this](const EditorCommandPayload& payload) {
        if (payload.entityId == 0u && !inspectorLocked_) {
            if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
                const std::uint32_t selIdx = motionEditor_.SelectedNodeIndex();
                const auto nodes = motionEditor_.GetNodes();
                if (selIdx < nodes.size()) {
                    const auto& nd = nodes[selIdx];
                    const bool ok = motionEditor_.PatchNodeRestTransform(
                        selIdx, nd.x, nd.y, nd.rotationRad, nd.scaleX, nd.scaleY, nd.opacity, !nd.hidden);
                    if (ok) {
                        transactionBus_.BreakCoalesceChain();
                        SyncMotionHierarchyToUi();
                        SyncInspectorToUi();
                        (void)RenderMotionViewportAndPublishTexture();
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                    }
                    return ok;
                }
            } else if (activeEditorMode_ == EditorContextMode::Xaml) {
                std::int32_t elId = xamlController_.KeyObjectElementId() >= 0
                    ? xamlController_.KeyObjectElementId()
                    : xamlController_.SelectedElementId();
                if (elId < 0) elId = xamlController_.Dom().RootElementId();
                if (elId >= 0) {
                    const auto curVis = xamlController_.Dom().GetAttributeValue(elId, "Visibility");
                    const bool wasHidden = curVis.has_value() && (*curVis == "Collapsed" || *curVis == "Hidden");
                    const bool ok = wasHidden
                        ? xamlController_.Session().RemoveAttributeFromDesigner(elId, "Visibility")
                        : xamlController_.Session().SetAttributeFromDesigner(elId, "Visibility", "Collapsed");
                    if (ok) {
                        transactionBus_.BreakCoalesceChain();
                        SyncXamlDesignerToUi(true);
                        SyncInspectorIdentityHeaderToUi();
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                    }
                    return ok;
                }
            }
        }
        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if ((eid & kMotionOutlinerIdMask) != 0u && motionEditor_.IsLoaded()) {
            const std::uint32_t nodeIdx = static_cast<std::uint32_t>(eid & ~kMotionOutlinerIdMask);
            const auto nodes = motionEditor_.GetNodes();
            if (nodeIdx >= nodes.size()) return false;
            const auto& nd = nodes[nodeIdx];
            const bool ok = motionEditor_.PatchNodeRestTransform(
                nodeIdx, nd.x, nd.y, nd.rotationRad, nd.scaleX, nd.scaleY, nd.opacity, !nd.hidden);
            if (ok) {
                transactionBus_.BreakCoalesceChain();
                SyncMotionHierarchyToUi();
                SyncInspectorToUi();
                (void)RenderMotionViewportAndPublishTexture();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return ok;
        }
        if (const auto* tn = schemaDoc_.FindTreeNode(eid)) {
            const bool nextActive = !tn->active;
            const bool ok = schemaDoc_.SetNodeActive(eid, nextActive);
            if (ok && externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                (void)externalRuntimeBridge_->SyncPatchProperty(eid, "Entity/Active", nextActive ? "true" : "false");
            }
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncStatusBarToUi();
            return ok;
        }
        return false;
    });
    reg("toggle_entity_locked", [this](const EditorCommandPayload& payload) {
        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (const auto* tn = schemaDoc_.FindTreeNode(eid)) {
            const bool ok = schemaDoc_.SetNodeLocked(eid, !tn->locked);
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncStatusBarToUi();
            return ok;
        }
        return false;
    });
    reg("rename_entity", [this](const EditorCommandPayload& payload) {
        std::string trimmed = payload.textPayload;
        while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) trimmed.erase(trimmed.begin());
        while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
        if (trimmed.empty()) return false;

        if (payload.entityId == 0u && !inspectorLocked_ && activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (inspectorShowingMotionState_ || motionStageMode_ == MotionStageMode::StateMachine) {
                const std::uint32_t layerIdx = motionEditor_.ActiveLayerIndex();
                const std::uint32_t selSt = motionEditor_.SelectedStateIndex();
                const auto states = motionEditor_.GetLayerStates(layerIdx);
                if (selSt < states.size() && states[selSt].kind >= 3u) {
                    const auto& curSt = states[selSt];
                    const bool ok = motionEditor_.PatchState(layerIdx, selSt, trimmed, curSt.clipIndex, curSt.kind, false, {});
                    if (ok) {
                        transactionBus_.BreakCoalesceChain();
                        SyncMotionToUi();
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                    }
                    return ok;
                }
            }
            const std::uint32_t selNode = motionEditor_.SelectedNodeIndex();
            if (selNode != MOTION_EDITOR_INVALID_INDEX && !inspectorShowingMotionState_) {
                const bool ok = motionEditor_.RenameNode(selNode, trimmed);
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    SyncMotionHierarchyToUi();
                    SyncInspectorToUi();
                    SyncUndoHistoryToUi();
                    SyncDocumentTabsToUi();
                    SyncStatusBarToUi();
                }
                return ok;
            }
        }

        if (payload.entityId == 0u && !inspectorLocked_ && activeEditorMode_ == EditorContextMode::Xaml) {
            std::int32_t elId = xamlController_.KeyObjectElementId() >= 0
                ? xamlController_.KeyObjectElementId()
                : xamlController_.SelectedElementId();
            if (elId < 0) elId = xamlController_.Dom().RootElementId();
            if (elId >= 0 && trimmed.front() != '<') {
                const bool ok = xamlController_.RenameElementXName(elId, trimmed);
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    SyncXamlDesignerToUi(true);
                    SyncInspectorIdentityHeaderToUi();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                }
                return ok;
            }
        }

        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (eid == 0u || !schemaDoc_.NodeExists(eid)) return false;
        const bool ok = schemaDoc_.SetNodeName(eid, trimmed);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("reparent_entity", [this](const EditorCommandPayload& payload) {
        if (payload.entityId == 0u) return false;
        return ReparentEntity(payload.entityId, payload.parentEntityId);
    });
    reg("reparent_to_primary", [this](const EditorCommandPayload&) {
        if (selectedEntityIds_.size() >= 2u) {
            const std::uint64_t parentId = selectedEntityIds_.front();
            const std::string before = schemaDoc_.SerializeToText();
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
            (void)working.ParseFromText(before, nullptr);
            bool any = false;
            for (std::size_t i = 1u; i < selectedEntityIds_.size(); ++i) {
                if (working.ReparentNode(selectedEntityIds_[i], parentId)) any = true;
            }
            if (!any) return false;
            const std::string after = working.SerializeToText();
            if (transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Reparent Nodes", before, after,
                    [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }))) {
                transactionBus_.BreakCoalesceChain();
                SyncOutlinerToUi();
                SyncStatusBarToUi();
                return true;
            }
        } else if (selectedEntityId_ != 0u) {
            return ReparentEntity(selectedEntityId_, 0u);
        }
        return false;
    });
    reg("unparent_selected", [this](const EditorCommandPayload&) {
        if (selectedEntityIds_.empty()) return false;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        (void)working.ParseFromText(before, nullptr);
        bool any = false;
        for (const auto id : selectedEntityIds_) {
            if (working.ReparentNode(id, 0u)) any = true;
        }
        if (!any) return false;
        const std::string after = working.SerializeToText();
        if (transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Unparent Nodes", before, after,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }))) {
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("extract_prefab", [this](const EditorCommandPayload&) {
        return ExtractSelectedToPrefab();
    });
    reg("toggle_shard_lock", [this](const EditorCommandPayload& payload) {
        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (eid == 0u || !schemaDoc_.NodeExists(eid)) return false;
        const std::string curOwner = schemaDoc_.GetShardLockOwner(eid);
        const std::string nextOwner = curOwner.empty()
            ? (!payload.textPayload.empty() ? payload.textPayload : std::string("LocalDeveloper"))
            : std::string{};
        const std::filesystem::path ofpaDir = projectSettings_.useTextOfpaShards ? OfpaSceneDirPath() : std::filesystem::path{};

        class ToggleShardLockCommand final : public IEditorCommand {
        public:
            ToggleShardLockCommand(
                bridge::SchemaDocumentModel& doc,
                std::uint64_t entityId,
                std::string beforeOwner,
                std::string afterOwner,
                std::filesystem::path ofpa)
                : doc_(doc),
                  eid_(entityId),
                  before_(std::move(beforeOwner)),
                  after_(std::move(afterOwner)),
                  ofpa_(std::move(ofpa)) {}
            bool Execute() override {
                doc_.SetShardLockOwner(eid_, after_, ofpa_);
                return true;
            }
            void Undo() override {
                doc_.SetShardLockOwner(eid_, before_, ofpa_);
            }
            [[nodiscard]] std::string Description() const override {
                return after_.empty()
                    ? ("Unlock Entity Shard #" + std::to_string(eid_))
                    : ("Lock Entity Shard #" + std::to_string(eid_));
            }
        private:
            bridge::SchemaDocumentModel& doc_;
            std::uint64_t eid_;
            std::string before_;
            std::string after_;
            std::filesystem::path ofpa_;
        };

        if (!transactionBus_.Commit(std::make_unique<ToggleShardLockCommand>(
                schemaDoc_, eid, curOwner, nextOwner, ofpaDir))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "OFPA",
            nextOwner.empty()
                ? ("Unlocked entity shard #" + std::to_string(eid))
                : ("Locked entity shard #" + std::to_string(eid) + " (" + nextOwner + ")"));
        SyncOutlinerToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("show_scene_diff", [this](const EditorCommandPayload&) {
        const auto diffs = schemaDoc_.ComputeDiffAgainstBaseline();
        const std::string summary = bridge::SchemaDocumentModel::FormatDiffSummaryText(diffs);
        AppendConsoleLog(ConsoleSeverity::Info, "OFPA", "[Scene Diff] " + summary);
        SyncStatusBarToUi();
        return true;
    });

    // Component / Script / Prefab Inspector Commands
    auto regCompOp = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, op = cmdId](const EditorCommandPayload& payload) {
            if (selectedEntityId_ == 0u || payload.componentName.empty()) return false;
            if (op == "add_component") return AddBuiltInComponent(selectedEntityId_, payload.componentName);
            if (op == "remove_component") return RemoveBuiltInComponent(selectedEntityId_, payload.componentName);
            if (op == "attach_script") return AttachScriptComponent(selectedEntityId_, payload.componentName);
            return DetachScriptComponent(selectedEntityId_, payload.componentName);
        });
    };
    regCompOp("add_component");
    regCompOp("remove_component");
    regCompOp("attach_script");
    regCompOp("detach_script");

    reg("prefab_apply_all", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_);
        if (!tn || !tn->isPrefabInstance || tn->prefabPath.empty()) return false;
        const AssetRecord* pfRec = assetDb_.FindByRelativePath(tn->prefabPath);
        if (!pfRec) return false;
        const std::filesystem::path pfAbsPath = pfRec->absolutePath;
        const std::string pfRelPath = pfRec->relativePath;
        pfRec = nullptr;

        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel pfDoc(tempTx, schemaRegistry_);
        if (!pfDoc.LoadFromFile(pfAbsPath, nullptr)) return false;

        std::vector<bridge::SchemaTreeNode> pfTree;
        pfDoc.EnumerateTreeNodes(pfTree);
        if (pfTree.empty()) return false;
        const std::uint64_t pfRootId = pfTree.front().nodeId;

        for (const auto& nr : schemaDoc_.Nodes()) {
            if (nr.meta.nodeId != selectedEntityId_) continue;
            for (const auto& ovKey : nr.prefabOverriddenKeys) {
                const std::size_t sl = ovKey.find('/');
                if (sl == std::string::npos) continue;
                const std::string cid = ovKey.substr(0, sl);
                const std::string pk = ovKey.substr(sl + 1u);
                (void)pfDoc.SetPropertyDirectWithoutUndo(pfRootId, cid, pk, schemaDoc_.GetPropertyValue(selectedEntityId_, cid, pk));
            }
        }
        (void)schemaDoc_.ExecuteCardAction(selectedEntityId_, "Prefab", "ClearOverrides");

        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool saved = pfDoc.SaveToFile(pfAbsPath, nullptr);
        if (saved) (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();

        AppendConsoleLog(saved ? ConsoleSeverity::Info : ConsoleSeverity::Warn,
            "Prefab", "Applied overrides to prefab: " + pfRelPath);
        SyncInspectorToUi();
        SyncOutlinerToUi();
        SyncStatusBarToUi();
        return saved;
    });

    reg("prefab_revert_all", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_);
        if (!tn || !tn->isPrefabInstance) return false;
        const std::string before = schemaDoc_.SerializeToText();
        bridge::SchemaDocumentModel pfDoc(transactionBus_, schemaRegistry_);
        bool loadedPf = false;
        std::uint64_t pfRootId = 0u;
        if (!tn->prefabPath.empty()) {
            std::filesystem::path pfAbs;
            if (const AssetRecord* pfRec = assetDb_.FindByRelativePath(tn->prefabPath)) {
                pfAbs = pfRec->absolutePath;
            } else if (!assetDb_.ProjectRoot().empty()) {
                pfAbs = assetDb_.ProjectRoot() / U8Path(tn->prefabPath);
            }
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel tmpPf(tempTx, schemaRegistry_);
            if (!pfAbs.empty() && tmpPf.LoadFromFile(pfAbs, nullptr)) {
                std::vector<bridge::SchemaTreeNode> pfTree;
                tmpPf.EnumerateTreeNodes(pfTree);
                if (!pfTree.empty()) {
                    pfRootId = pfTree.front().nodeId;
                    pfDoc.ReplaceAllNodes(tmpPf.Nodes());
                    loadedPf = true;
                }
            }
        }
        auto nextNodes = schemaDoc_.Nodes();
        bool cleared = false;
        for (auto& nr : nextNodes) {
            if (nr.meta.nodeId == selectedEntityId_ &&
                (!nr.prefabOverriddenKeys.empty() || !nr.prefabInlineOverrides.empty())) {
                if (loadedPf && pfRootId != 0u) {
                    for (const auto& ovKey : nr.prefabOverriddenKeys) {
                        const auto sl = ovKey.find('/');
                        if (sl == std::string::npos) continue;
                        const std::string cid = ovKey.substr(0u, sl);
                        const std::string pk = ovKey.substr(sl + 1u);
                        nr.cardProps[cid][pk] = pfDoc.GetPropertyValue(pfRootId, cid, pk);
                    }
                }
                nr.prefabOverriddenKeys.clear();
                nr.prefabInlineOverrides.clear();
                cleared = true;
            }
        }
        if (!cleared) return false;
        schemaDoc_.ReplaceAllNodes(std::move(nextNodes));
        const std::string after = schemaDoc_.SerializeToText();
        (void)schemaDoc_.ParseFromText(before, nullptr);
        const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
            "Revert All Prefab Overrides", before, after,
            [this](const std::string& txt) {
                (void)schemaDoc_.ParseFromText(txt, nullptr);
                if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                    (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                }
            }));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });

    reg("prefab_open_isolated", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_);
        if (!tn || !tn->isPrefabInstance || tn->prefabPath.empty()) return false;
        return EnterPrefabIsolationByPath(tn->prefabPath);
    });

    reg("connect_signal", [this](const EditorCommandPayload& payload) {
        const std::string sigName = !payload.signalName.empty() ? payload.signalName : payload.GetExtraString("signalName");
        if (sigName.empty()) return false;
        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (eid == 0u || !schemaDoc_.NodeExists(eid)) return false;

        std::string shortSig = sigName;
        const auto dcol = sigName.find("::");
        if (dcol != std::string::npos) {
            shortSig = sigName.substr(dcol + 2u);
        }
        std::string targetMethod = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("targetMethod", "On" + shortSig);
        const std::uint64_t targetEnt = payload.parentEntityId != 0u ? payload.parentEntityId : eid;
        const std::string bindingVal = "#" + std::to_string(targetEnt) + "." + targetMethod;

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.AddComponentCard(eid, "Signals");
        (void)working.SetPropertyDirectWithoutUndo(eid, "Signals", sigName, bindingVal);
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Connect Signal " + sigName,
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        AppendConsoleLog(ConsoleSeverity::Info, "Signals",
            "Connected signal " + sigName + " -> " + bindingVal + " on entity #" + std::to_string(eid));
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("file.save_all", [this](const EditorCommandPayload& payload) {
        return ExecuteCommand("save_all", payload);
    });

    // Save Commands
    reg("save_scene", [this](const EditorCommandPayload&) {
        return SaveActiveScene(nullptr);
    });

    reg("save_xaml", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        std::string xamlText = payload.xamlPayload;
        if (xamlText.empty() && rootObj.valid()) {
            aero::UnifiedValue bufVal{};
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetXamlBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, xamlText);
            }
        }
        if (xamlText.empty()) xamlText = payload.textPayload;
        return SaveActiveXaml(xamlText, nullptr);
    });

    reg("save_all", [this](const EditorCommandPayload& payload) {
        const bool sceneOk = SaveActiveScene(nullptr);
        bool scriptOk = true;
        bool xamlOk = true;
        if (!payload.textPayload.empty()) {
            scriptOk = SaveAndHotReloadActiveScript(payload.textPayload, nullptr);
        }
        if (!activeXamlPath_.empty() && !payload.xamlPayload.empty()) {
            xamlOk = SaveActiveXaml(payload.xamlPayload, nullptr);
        }
        return sceneOk && scriptOk && xamlOk;
    });

    reg("save_hotreload", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        std::string code = payload.textPayload;
        if (code.empty() && rootObj.valid()) {
            aero::UnifiedValue bufVal{};
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, code);
            }
        }
        return SaveAndHotReloadActiveScript(code, nullptr);
    });

    // Code Editor IntelliSense, Format, Hover & Tabs
    reg("code_complete", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid() || activeScriptPath_.empty()) return false;
        std::string code = payload.textPayload;
        if (code.empty()) {
            aero::UnifiedValue bufVal{};
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, code);
            }
        }
        const std::string docPath = ToUtf8GenericStr(activeScriptPath_);
        (void)langBridge_.OpenOrUpdateDocument(docPath, code);
        const int line0 = std::max(0, payload.codeLine);
        const int col0 = std::max(0, payload.codeCol);

        const auto items = langBridge_.CompleteAt(docPath, static_cast<std::size_t>(line0), static_cast<std::size_t>(col0));
        lastCodeCompletions_.clear();
        std::set<std::string> seen;
        for (const auto& it : items) {
            if (!it.label.empty() && seen.insert(it.label).second) {
                lastCodeCompletions_.push_back(it.label);
                if (lastCodeCompletions_.size() >= 24u) break;
            }
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginCodeCompletions");
        for (const auto& lbl : lastCodeCompletions_) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddCodeCompletion",
                {aero::UnifiedValue{aero::StringValue{std::string_view{lbl}}}});
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitCodeCompletions");
        const std::string statusMsg = "Ln " + std::to_string(line0 + 1) + ", Col " + std::to_string(col0 + 1) +
            " | Completions: " + std::to_string(lastCodeCompletions_.size());
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetCodeHoverText",
            {aero::UnifiedValue{aero::StringValue{std::string_view{statusMsg}}}});
        return true;
    });

    reg("code_format", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid() || activeScriptPath_.empty()) return false;
        std::string code;
        aero::UnifiedValue bufVal{};
        if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
            (void)ReadUnifiedValueString(appHost_, bufVal, code);
        }
        if (code.empty()) code = payload.textPayload;
        const std::string docPath = ToUtf8GenericStr(activeScriptPath_);
        (void)langBridge_.OpenOrUpdateDocument(docPath, code);
        const std::string formatted = langBridge_.FormatDocumentText(docPath);
        if (!formatted.empty()) {
            scriptBuffersByPath_[docPath] = formatted;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetScriptBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{formatted}}}});
            SyncDocumentTabsToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "LSP", "Formatted script: " + ToUtf8GenericStr(activeScriptPath_.filename()));
            return true;
        }
        return false;
    });

    reg("code_hover", [this](const EditorCommandPayload& payload) {
        const int line0 = std::max(0, payload.codeLine);
        const int col0 = std::max(0, payload.codeCol);
        const auto now = std::chrono::steady_clock::now();
        if (lastCodeHoverEvalAt_.time_since_epoch().count() != 0 &&
            (now - lastCodeHoverEvalAt_) < std::chrono::milliseconds(60)) {
            pendingCodeHoverLine_ = line0;
            pendingCodeHoverCol_ = col0;
            hasPendingCodeHover_ = true;
            return false;
        }
        hasPendingCodeHover_ = false;
        return EvaluateCodeHoverAt(line0, col0);
    });

    auto regScriptTab = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, op = cmdId](const EditorCommandPayload& payload) {
            if (payload.assetPath.empty()) return false;
            const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
            const std::filesystem::path absTarget = rec ? rec->absolutePath : std::filesystem::path(payload.assetPath);
            if (op == "open_script_tab") {
                activeEditorMode_ = EditorContextMode::Script;
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                OpenScriptInTab(absTarget, true);
                return true;
            }
            if (openScriptTabs_.size() > 1u) {
                openScriptTabs_.erase(
                    std::remove(openScriptTabs_.begin(), openScriptTabs_.end(), absTarget),
                    openScriptTabs_.end());
                if (activeScriptPath_ == absTarget && !openScriptTabs_.empty()) {
                    OpenScriptInTab(openScriptTabs_.back(), true);
                } else {
                    SyncScriptTabsToUi();
                }
                return true;
            }
            return false;
        });
    };
    regScriptTab("open_script_tab");
    regScriptTab("close_script_tab");

    auto regXamlTab = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, op = cmdId](const EditorCommandPayload& payload) {
            const std::string rawTarget = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
            if (rawTarget.empty()) return false;
            const AssetRecord* rec = assetDb_.FindByRelativePath(rawTarget);
            std::filesystem::path absTarget;
            if (rec) {
                absTarget = rec->absolutePath;
            } else {
                std::filesystem::path p = U8Path(rawTarget);
                if (!p.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                    p = assetDb_.ProjectRoot() / p;
                }
                absTarget = p;
            }
            if (op == "open_xaml_tab") {
                activeEditorMode_ = EditorContextMode::Xaml;
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                OpenXamlInTab(absTarget, true);
                return true;
            }
            if (openXamlTabs_.size() > 1u) {
                openXamlTabs_.erase(
                    std::remove(openXamlTabs_.begin(), openXamlTabs_.end(), absTarget),
                    openXamlTabs_.end());
                if (activeXamlPath_ == absTarget && !openXamlTabs_.empty()) {
                    OpenXamlInTab(openXamlTabs_.back(), true);
                } else {
                    SyncXamlTabsToUi();
                }
                return true;
            }
            return false;
        });
    };
    regXamlTab("open_xaml_tab");
    regXamlTab("close_xaml_tab");

    // Unified Document-Driven Tab Bar Commands (Phase 1 & 2)
    reg("select_document_tab", [this](const EditorCommandPayload& payload) {
        const std::string target = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (target.empty()) return false;
        for (const auto& tab : openDocumentTabs_) {
            if (tab.relPath == target) {
                return RestoreDocumentFromTab(tab, true);
            }
        }
        EditorCommandPayload fallbackPl{};
        fallbackPl.assetPath = target;
        return ExecuteCommand("open_asset", fallbackPl);
    });
    reg("save_active_document", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (inspectorShowingAsset_) {
            if (inspectedAssetKind_ == InspectedAssetKind::Material) (void)ExecuteCommand("mat_save", payload);
            else if (inspectedAssetKind_ == InspectedAssetKind::Texture) (void)ExecuteCommand("tex_save_import", payload);
            else if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf) (void)ExecuteCommand("gltf_save_import", payload);
        }
        const EditorContextMode effMode =
            (activeEditorMode_ == EditorContextMode::AssetPreview) ? prevNonAssetEditorMode_ : activeEditorMode_;
        if (effMode == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            return SaveActiveMotion(nullptr);
        }
        if (effMode == EditorContextMode::Sequencer) {
            return SaveActiveSequencer(nullptr);
        }
        if (effMode == EditorContextMode::Graph) {
            return SaveActiveGraph(nullptr);
        }
        if (effMode == EditorContextMode::Xaml && !activeXamlPath_.empty()) {
            std::string xamlText = payload.xamlPayload;
            if (xamlText.empty() && rootObj.valid()) {
                aero::UnifiedValue bufVal{};
                if (appHost_.InvokeScriptMethod(rootObj, "HostGetXamlBuffer", {}, &bufVal)) {
                    (void)ReadUnifiedValueString(appHost_, bufVal, xamlText);
                }
            }
            if (xamlText.empty()) xamlText = xamlController_.SourceText();
            return SaveActiveXaml(xamlText, nullptr);
        }
        if (effMode == EditorContextMode::Script && !activeScriptPath_.empty()) {
            std::string code = payload.textPayload;
            if (code.empty() && rootObj.valid()) {
                aero::UnifiedValue bufVal{};
                if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                    (void)ReadUnifiedValueString(appHost_, bufVal, code);
                }
            }
            return SaveAndHotReloadActiveScript(code, nullptr);
        }
        return SaveActiveScene(nullptr);
    });
    reg("close_document_tab", [this](const EditorCommandPayload& payload) {
        const std::string target = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (target.empty()) return false;
        const bool force = payload.GetExtraBool("force", false);
        return CloseDocumentTab(target, force);
    });
    reg("close_other_document_tabs", [this](const EditorCommandPayload& payload) {
        const std::string keep = !payload.assetPath.empty()
            ? payload.assetPath
            : (!payload.textPayload.empty() ? payload.textPayload : activeDocumentRelPath_);
        std::vector<std::string> toClose;
        for (const auto& t : openDocumentTabs_) {
            if (t.relPath != keep) toClose.push_back(t.relPath);
        }
        bool anyClosed = false;
        for (const auto& rel : toClose) {
            if (CloseDocumentTab(rel, payload.GetExtraBool("force", false))) anyClosed = true;
        }
        return anyClosed;
    });
    reg("close_all_document_tabs", [this](const EditorCommandPayload& payload) {
        std::vector<std::string> toClose;
        for (const auto& t : openDocumentTabs_) {
            toClose.push_back(t.relPath);
        }
        bool anyClosed = false;
        for (const auto& rel : toClose) {
            if (CloseDocumentTab(rel, payload.GetExtraBool("force", false))) anyClosed = true;
        }
        return anyClosed;
    });
    reg("close_saved_document_tabs", [this](const EditorCommandPayload&) {
        std::vector<std::string> toClose;
        for (const auto& t : openDocumentTabs_) {
            if (!IsDocumentTabDirty(t) && t.relPath != activeDocumentRelPath_) {
                toClose.push_back(t.relPath);
            }
        }
        bool anyClosed = false;
        for (const auto& rel : toClose) {
            if (CloseDocumentTab(rel, true)) anyClosed = true;
        }
        return anyClosed;
    });
    reg("reorder_document_tab", [this](const EditorCommandPayload& payload) {
        const int fromIdx = static_cast<int>(payload.GetExtraInt("fromIndex", -1));
        const int toIdx = static_cast<int>(payload.GetExtraInt("toIndex", -1));
        const int cnt = static_cast<int>(openDocumentTabs_.size());
        if (fromIdx < 0 || toIdx < 0 || fromIdx >= cnt || toIdx >= cnt || fromIdx == toIdx) {
            return false;
        }
        OpenDocumentTab moved = std::move(openDocumentTabs_[static_cast<std::size_t>(fromIdx)]);
        openDocumentTabs_.erase(openDocumentTabs_.begin() + fromIdx);
        openDocumentTabs_.insert(openDocumentTabs_.begin() + toIdx, std::move(moved));
        SyncDocumentTabsToUi();
        return true;
    });
    reg("confirm_close_dirty_document", [this](const EditorCommandPayload& payload) {
        const std::string target = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (target.empty()) return false;
        const std::string action = payload.GetExtraString("action", "discard");
        if (action == "cancel") {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseDirtyCloseConfirmModal");
            }
            return true;
        }
        if (action == "save") {
            bool saveOk = false;
            std::string saveErr;
            for (const auto& tab : openDocumentTabs_) {
                if (tab.relPath == target) {
                    if (tab.assetKind == DocumentAssetKind::Scene) {
                        saveOk = SaveActiveScene(&saveErr);
                    } else if (tab.assetKind == DocumentAssetKind::Xaml) {
                        std::string src = xamlController_.SourceText();
                        if (tab.absPath != activeXamlPath_) {
                            const auto it = xamlBuffersByPath_.find(ToUtf8GenericStr(tab.absPath));
                            if (it != xamlBuffersByPath_.end()) src = it->second;
                            OpenXamlInTab(tab.absPath, true);
                        }
                        saveOk = SaveActiveXaml(src, &saveErr);
                    } else if (tab.assetKind == DocumentAssetKind::Script) {
                        if (tab.absPath != activeScriptPath_) {
                            OpenScriptInTab(tab.absPath, true);
                        }
                        std::string code;
                        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                            aero::UnifiedValue bufVal{};
                            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                                (void)ReadUnifiedValueString(appHost_, bufVal, code);
                            }
                        }
                        saveOk = SaveAndHotReloadActiveScript(code, nullptr);
                    } else if (tab.assetKind == DocumentAssetKind::Motion) {
                        if (tab.absPath != activeMotionPath_) {
                            (void)RestoreDocumentFromTab(tab, true);
                        }
                        saveOk = SaveActiveMotion(&saveErr);
                    } else if (tab.assetKind == DocumentAssetKind::Sequencer) {
                        if (tab.absPath != activeSequencerPath_) {
                            (void)RestoreDocumentFromTab(tab, true);
                        }
                        saveOk = SaveActiveSequencer(&saveErr);
                    } else if (tab.assetKind == DocumentAssetKind::Graph) {
                        if (tab.absPath != activeGraphPath_) {
                            (void)RestoreDocumentFromTab(tab, true);
                        }
                        saveOk = SaveActiveGraph(&saveErr);
                    } else {
                        saveOk = true;
                    }
                    break;
                }
            }
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseDirtyCloseConfirmModal");
            }
            if (!saveOk) {
                AppendConsoleLog(
                    ConsoleSeverity::Error,
                    "Save",
                    saveErr.empty() ? ("Save failed for '" + target + "'; tab kept open.") : saveErr);
                SyncDocumentTabsToUi();
                return false;
            }
            return CloseDocumentTab(target, true);
        }
        if (action == "discard") {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseDirtyCloseConfirmModal");
            }
            return CloseDocumentTab(target, true);
        }
        return false;
    });

    // Game Viewport PIE Input
    auto regGameInput = [this, &reg](std::string cmdId, bool isDown) {
        reg(std::move(cmdId), [this, isDown](const EditorCommandPayload& payload) {
            bool handled = false;
            if (payload.keyCode > 0u) {
                SetGameInputKey(payload.keyCode, isDown);
                handled = true;
            }
            if (!payload.inputAction.empty()) {
                SetGameInputAction(payload.inputAction, isDown);
                if (payload.inputAction == "MoveUp") SetGameInputAction("MoveForward", isDown);
                if (payload.inputAction == "MoveDown") SetGameInputAction("MoveBack", isDown);
                handled = true;
            }
            return handled;
        });
    };
    regGameInput("game_input_down", true);
    regGameInput("game_input_up", false);

    // Viewport Pointer & Picking
    reg("viewport_pointer_down", [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : 0.5f;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : 0.5f;
        if (payload.button == 0 && payload.GetExtraInt("clickCount", 1) >= 2) {
            if (HandleViewportDoubleClick(nx, ny)) {
                return true;
            }
        }
        HandleViewportPointerDownEx(nx, ny, payload.button, payload.modifiers, payload.GetExtraBool("spacePan", false));
        return true;
    });
    reg("viewport_double_click", [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : 0.5f;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : 0.5f;
        return HandleViewportDoubleClick(nx, ny);
    });
    reg("viewport_pointer_move", [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : lastPointerNormX_;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : lastPointerNormY_;
        HandleViewportPointerMove(nx, ny, payload.modifiers);
        return true;
    });
    reg("viewport_pointer_up", [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : lastPointerNormX_;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : lastPointerNormY_;
        HandleViewportPointerUp(nx, ny, payload.button);
        return true;
    });
    reg("viewport_wheel", [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : lastPointerNormX_;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : lastPointerNormY_;
        const float dx = static_cast<float>(payload.GetExtraDouble("wheelDeltaX", 0.0));
        const bool fromUi = payload.GetExtraBool("fromUi", false);
        if (fromUi || std::fabs(dx) > 1e-4f || payload.modifiers != 0) {
            HandleViewportWheelEx(dx, payload.wheelDelta, payload.modifiers, fromUi, nx, ny);
        } else {
            HandleViewportWheel(payload.wheelDelta, nx, ny);
        }
        return true;
    });
    reg("viewport_eyedropper_pick", [this](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        if (IsTilemapEditingLocked() && IsTilemapCardId(payload.propPath.substr(0u, payload.propPath.find('/')))) return false;
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : 0.5f;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : 0.5f;
        const std::uint64_t picked = PickViewportEntityAtNorm(nx, ny);
        const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
        if (picked == 0u) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                const std::string msg = isZh ? "吸管未命中任何实体" : "Eyedropper: No entity under cursor";
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostShowViewportToast",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
            }
            return false;
        }
        const std::size_t slash = payload.propPath.find('/');
        if (slash == std::string::npos) return false;
        const std::string cardId = payload.propPath.substr(0u, slash);
        const std::string propKey = payload.propPath.substr(slash + 1u);
        std::vector<std::uint64_t> editableIds;
        for (const auto tid : EffectiveInspectorEntityIds()) {
            const auto* tn = schemaDoc_.FindTreeNode(tid);
            if (tn && !tn->locked) editableIds.push_back(tid);
        }
        if (editableIds.empty()) return false;
        const std::string valStr = std::to_string(picked);
        if (!schemaDoc_.ApplyMultiPropertyMutation(editableIds, cardId, propKey, valStr, "eyedropper_" + payload.propPath)) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        autoSave_.MarkDirty();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            const auto* pickedNode = schemaDoc_.FindTreeNode(picked);
            const std::string pickedName = pickedNode ? pickedNode->name : ("#" + valStr);
            const std::string msg = (isZh ? "已绑定实体: #" : "Assigned Entity: #") + valStr + " (" + pickedName + ")";
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostShowViewportToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
        return true;
    });
    reg("reset_fly_speed", [this](const EditorCommandPayload&) {
        SetFlySpeed(8.0f);
        const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
        const std::string msg = isZh ? "漫游速度: 8.0 m/s" : "Fly Speed: 8.0 m/s";
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostShowViewportToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
        return true;
    });

    // Dedicated Motion Stage Viewport Pointer & Stage Controls (decoupled from SceneViewport)
    auto regMotionVpDown = [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : 0.5f;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : 0.5f;
        HandleMotionViewportPointerDown(nx, ny, payload.button, payload.modifiers);
        return true;
    };
    auto regMotionVpMove = [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : lastPointerNormX_;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : lastPointerNormY_;
        HandleMotionViewportPointerMove(nx, ny, payload.modifiers);
        return true;
    };
    auto regMotionVpUp = [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : lastPointerNormX_;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : lastPointerNormY_;
        HandleMotionViewportPointerUp(nx, ny, payload.button);
        return true;
    };
    auto regMotionVpWheel = [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : lastPointerNormX_;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : lastPointerNormY_;
        HandleMotionViewportWheel(payload.wheelDelta, nx, ny);
        return true;
    };
    reg("motion_viewport_pointer_down", regMotionVpDown);
    reg("motion_vp_down", regMotionVpDown);
    reg("motion_viewport_pointer_move", regMotionVpMove);
    reg("motion_vp_move", regMotionVpMove);
    reg("motion_viewport_pointer_up", regMotionVpUp);
    reg("motion_vp_up", regMotionVpUp);
    reg("motion_viewport_wheel", regMotionVpWheel);
    reg("motion_vp_wheel", regMotionVpWheel);

    auto regMotionEditMode = [this](const EditorCommandPayload& payload) {
        std::string m = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("mode", "design");
        for (char& ch : m) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (m == "statemachine" || m == "state_machine" || m == "sm") {
            motionStageMode_ = MotionStageMode::StateMachine;
            if (motionEditor_.IsAnim2d() && anim2dCanvasKind_ != "blendspace2d") {
                anim2dCanvasKind_ = "tree";
            }
            if (motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX) {
                inspectorShowingMotionState_ = true;
            }
        } else if (m == "animate") {
            motionStageMode_ = MotionStageMode::Animate;
            if (motionEditor_.IsAnim2d()) {
                anim2dCanvasKind_ = "clip";
                anim2dSelectedFocusKind_ = "clip";
            }
            if (!motionEditor_.IsAnim2d() && motionToolId_ == "select") {
                motionToolId_ = "bone";
            }
        } else {
            motionStageMode_ = MotionStageMode::Design;
            if (motionEditor_.IsAnim2d()) {
                anim2dCanvasKind_ = "actor";
                anim2dSelectedFocusKind_ = "actor";
            }
        }
        if (motionStageMode_ != MotionStageMode::StateMachine) {
            inspectorShowingMotionState_ = false;
        }
        SyncMotionToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    };
    reg("motion_set_edit_mode", regMotionEditMode);
    reg("motion_set_stage_mode", regMotionEditMode);

    reg("motion_set_zoom", [this](const EditorCommandPayload& payload) {
        std::string zStr = payload.textPayload;
        for (char& ch : zStr) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (zStr == "fit") {
            motionStageZoom_ = 1.0f;
            motionStagePanX_ = 0.0f;
            motionStagePanY_ = 0.0f;
        } else if (std::isfinite(payload.floatVal) && payload.floatVal > 0.0f) {
            motionStageZoom_ = std::clamp(payload.floatVal > 10.0f ? payload.floatVal * 0.01f : payload.floatVal, 0.25f, 4.0f);
        }
        SyncMotionStageToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    auto regMotionToggleHitbox = [this](const EditorCommandPayload&) {
        motionShowHitboxes_ = !motionShowHitboxes_;
        SyncMotionStageToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    };
    reg("motion_toggle_hitbox_overlay", regMotionToggleHitbox);
    reg("motion_toggle_hitboxes", regMotionToggleHitbox);
    auto applyMotionToolSelection = [this](std::string t) -> bool {
        if (t.empty()) t = "select";
        motionToolId_ = t;
        if (t == "ik") {
            motionIkModeEnabled_ = !motionIkModeEnabled_;
            if (!motionIkModeEnabled_ && motionEditor_.IsLoaded()) {
                motionEditor_.ClearAllIkTargetOverrides();
            }
            SetSelectToolOnly(false);
            SetGizmoMode(StudioGizmoMode::Translate);
        } else if (t == "select" || t == "pan") {
            SetSelectToolOnly(true);
        } else if (t == "rotate") {
            SetSelectToolOnly(false);
            SetGizmoMode(StudioGizmoMode::Rotate);
        } else if (t == "bone" || t == "move" || t == "socket" || t == "pen" || t == "mesh" || t == "weight" || t == "spring" || t == "collider") {
            SetSelectToolOnly(false);
            SetGizmoMode(StudioGizmoMode::Translate);
        } else if (t == "scale") {
            SetSelectToolOnly(false);
            SetGizmoMode(StudioGizmoMode::Scale);
        }
        SyncMotionStageToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    };
    reg("motion_set_tool", [applyMotionToolSelection](const EditorCommandPayload& payload) {
        std::string t = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("tool", "select");
        return applyMotionToolSelection(std::move(t));
    });
    for (const char* mTool : {"select", "bone", "move", "socket", "rotate", "scale", "ik", "pen", "mesh", "weight", "spring", "collider", "pan"}) {
        reg(std::string("motion_tool_") + mTool, [applyMotionToolSelection, toolStr = std::string(mTool)](const EditorCommandPayload&) {
            return applyMotionToolSelection(toolStr);
        });
    }
    commandBus_.RegisterPrefixHandler("motion_tool_", [applyMotionToolSelection](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 12u) return false;
        return applyMotionToolSelection(std::string(cmdId.substr(12u)));
    });
    reg("motion_toggle_onion_skin", [this](const EditorCommandPayload&) {
        motionOnionSkinEnabled_ = !motionOnionSkinEnabled_;
        SyncMotionStageToUi();
        (void)RenderMotionViewportAndPublishTexture();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_toggle_node_lock", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::int64_t rawNode = -1;
        if (payload.extras.count("intPayload")) rawNode = payload.GetExtraInt("intPayload", -1);
        else if (payload.extras.count("nodeIndex")) rawNode = payload.GetExtraInt("nodeIndex", -1);
        else if (payload.entityId != 0u) rawNode = static_cast<std::int64_t>(payload.entityId);
        else if (motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX) {
            rawNode = static_cast<std::int64_t>(motionEditor_.SelectedNodeIndex());
        }
        if (rawNode == -1) return false;
        if (rawNode < 0) return false;
        if (motionEditor_.IsAnim2d()) return false;
        const auto nodeIdx = static_cast<std::uint32_t>(rawNode);
        bool nowLocked = false;
        if (motionLockedNodes_.count(nodeIdx) > 0u) {
            motionLockedNodes_.erase(nodeIdx);
            nowLocked = false;
        } else {
            motionLockedNodes_.insert(nodeIdx);
            nowLocked = true;
        }
        (void)InvokeShellMethod(
            appHost_, "HostSetMotionNodeLocked",
            {aero::UnifiedValue{static_cast<std::int64_t>(nodeIdx)},
             aero::UnifiedValue{nowLocked}});
        SyncMotionHierarchyToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_toggle_live_backdrop", [this](const EditorCommandPayload& payload) {
        return ExecuteCommand("toggle_live_backdrop", payload);
    });
    reg("motion_save", [this](const EditorCommandPayload&) {
        return SaveActiveMotion(nullptr);
    });
    reg("viewport_pick", [this](const EditorCommandPayload& payload) {
        const float nx = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : 0.5f;
        const float ny = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : 0.5f;
        const std::uint64_t picked = PickViewportEntityAtNorm(nx, ny);
        if (picked != 0u) {
            SelectEntity(picked);
        }
        return picked != 0u;
    });
    reg("viewport_box_select", [this](const EditorCommandPayload& payload) {
        const float w = static_cast<float>(std::max(64u, sceneViewportW_));
        const float h = static_cast<float>(std::max(64u, sceneViewportH_));
        const int x0 = static_cast<int>(std::clamp(payload.rectX0, 0.0f, 1.0f) * w);
        const int y0 = static_cast<int>(std::clamp(payload.rectY0, 0.0f, 1.0f) * h);
        const int x1 = static_cast<int>(std::clamp(payload.rectX1, 0.0f, 1.0f) * w);
        const int y1 = static_cast<int>(std::clamp(payload.rectY1, 0.0f, 1.0f) * h);
        const auto picked = ActiveViewportBridge().PickEntitiesInRect(x0, y0, x1, y1);
        std::vector<std::uint64_t> filtered;
        for (const auto id : picked) {
            const auto* tn = schemaDoc_.FindTreeNode(id);
            if (!tn || !tn->locked) filtered.push_back(id);
        }
        SetSelectedEntities(std::move(filtered));
        return !selectedEntityIds_.empty();
    });
    reg("select_entity", [this](const EditorCommandPayload& payload) {
        if (payload.entityId == 0u) {
            SelectEntity(0u);
            return true;
        }
        if (payload.GetExtraBool("outlinerContext", false) &&
            activeEditorMode_ == EditorContextMode::Scene && schemaDoc_.NodeExists(payload.entityId)) {
            SelectSceneEntity(payload.entityId, true, true);
            return true;
        }
        const bool shiftRange = payload.GetExtraBool("shiftRange", false);
        if (shiftRange && selectedEntityId_ != 0u && selectedEntityId_ != payload.entityId &&
            (payload.entityId & kMotionOutlinerIdMask) == 0u) {
            std::vector<bridge::SchemaTreeNode> tree;
            schemaDoc_.EnumerateTreeNodes(tree);
            int idxA = -1, idxB = -1;
            for (std::size_t i = 0; i < tree.size(); ++i) {
                if (tree[i].nodeId == selectedEntityId_) idxA = static_cast<int>(i);
                if (tree[i].nodeId == payload.entityId) idxB = static_cast<int>(i);
            }
            if (idxA >= 0 && idxB >= 0) {
                const int lo = std::min(idxA, idxB);
                const int hi = std::max(idxA, idxB);
                std::vector<std::uint64_t> rangeIds;
                for (int k = lo; k <= hi; ++k) {
                    if (!tree[static_cast<std::size_t>(k)].locked) {
                        rangeIds.push_back(tree[static_cast<std::size_t>(k)].nodeId);
                    }
                }
                if (!rangeIds.empty()) {
                    SetSelectedEntities(std::move(rangeIds));
                    selectedEntityId_ = payload.entityId;
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    return true;
                }
            }
        }
        SelectEntity(payload.entityId);
        return true;
    });
    reg("focus_or_open_entity", [this](const EditorCommandPayload& payload) {
        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (eid == 0u) return false;
        SelectEntity(eid);
        std::vector<bridge::PropertyCardSchema> cards;
        if (schemaDoc_.GetNodePropertySchema(eid, cards)) {
            for (const auto& c : cards) {
                if (c.cardId == "UiDocumentMount" || c.cardId == "MotionScene" || c.cardId == "Animator2D") {
                    EditorCommandPayload pl{};
                    pl.entityId = eid;
                    return ExecuteCommand("drill_down", pl);
                }
            }
        }
        if (const auto* tn = schemaDoc_.FindTreeNode(eid); tn && tn->isPrefabInstance && !tn->prefabPath.empty()) {
            EditorCommandPayload pl{};
            pl.entityId = eid;
            pl.assetPath = tn->prefabPath;
            return ExecuteCommand("enter_prefab_isolation", pl);
        }
        FocusCameraOnSelected();
        return true;
    });
    reg("toggle_component_enabled", [this](const EditorCommandPayload& payload) {
        const std::string cardKey = !payload.componentName.empty()
            ? payload.componentName
            : payload.GetExtraString("cardKey", "");
        if (cardKey.empty() || cardKey == "Transform" || cardKey == "Entity") return false;
        if (IsTilemapEditingLocked() && IsTilemapCardId(cardKey)) return false;
        const auto targetIds = EffectiveInspectorEntityIds();
        if (targetIds.empty()) return false;
        const bool nextEnabled = payload.GetExtraBool("hasBoolVal", false) ? payload.boolVal : true;
        const std::string before = schemaDoc_.SerializeToText();
        for (const auto id : targetIds) {
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, cardKey, "Enabled", nextEnabled ? "true" : "false");
        }
        const std::string after = schemaDoc_.SerializeToText();
        if (after != before) {
            (void)schemaDoc_.ParseFromText(before, nullptr);
            (void)transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Toggle " + cardKey + " Enabled",
                before,
                after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }));
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            RenderSceneViewportAndPublishTexture();
        }
        return true;
    });
    reg("toggle_select_entity", [this](const EditorCommandPayload& payload) {
        if (payload.entityId == 0u) return false;
        ToggleEntitySelection(payload.entityId);
        return true;
    });

    // Inspector 2.0 Lock, Card Actions & Property Edit / Commit / Revert
    reg("toggle_inspector_lock", [this](const EditorCommandPayload&) {
        SetInspectorLocked(!inspectorLocked_);
        SyncStatusBarToUi();
        return true;
    });

    reg("inspector_card_action", [this](const EditorCommandPayload& payload) {
        const std::string cardKey = !payload.componentName.empty()
            ? payload.componentName
            : payload.GetExtraString("cardKey", "");
        const std::string action = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("cardAction", "");
        return HandleInspectorCardAction(cardKey, action);
    });

    auto regPropEdit = [this, &reg](std::string cmdId, bool commitNow) {
        reg(std::move(cmdId), [this, commitNow](const EditorCommandPayload& payload) {
            if (payload.propPath.rfind("MotionNode/", 0) == 0) {
                if (!motionEditor_.IsLoaded()) return false;
                const std::uint32_t selIdx = payload.extras.count("nodeIndex")
                    ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
                    : motionEditor_.SelectedNodeIndex();
                const auto nodes = motionEditor_.GetNodes();
                if (selIdx >= nodes.size()) return false;
                const auto& nd = nodes[selIdx];
                float x = nd.x, y = nd.y, rot = nd.rotationRad, sx = nd.scaleX, sy = nd.scaleY, op = nd.opacity;
                bool hidden = nd.hidden;
                const std::string key = payload.propPath.substr(11u);
                constexpr float kDegToRad = 3.14159265f / 180.0f;
                const bool bv = payload.GetExtraBool("hasBoolVal", false)
                    ? payload.boolVal
                    : (payload.boolVal || payload.floatVal > 0.5f);
                if (key != "Hidden" && !std::isfinite(payload.floatVal)) return false;
                if (key == "Position") {
                    x = payload.floatVal;
                    y = static_cast<float>(payload.GetExtraDouble("valY", static_cast<double>(nd.y)));
                }
                else if (key == "Scale") {
                    sx = std::clamp(payload.floatVal, 0.01f, 50.0f);
                    sy = std::clamp(static_cast<float>(payload.GetExtraDouble("valY", static_cast<double>(nd.scaleY))), 0.01f, 50.0f);
                }
                else if (key == "X") x = payload.floatVal;
                else if (key == "Y") y = payload.floatVal;
                else if (key == "RotationDeg") rot = payload.floatVal * kDegToRad;
                else if (key == "RotationRad") rot = payload.floatVal;
                else if (key == "ScaleX") sx = std::clamp(payload.floatVal, 0.01f, 50.0f);
                else if (key == "ScaleY") sy = std::clamp(payload.floatVal, 0.01f, 50.0f);
                else if (key == "Opacity") op = std::clamp(payload.floatVal, 0.0f, 1.0f);
                else if (key == "Hidden") hidden = bv;
                else return false;

                const std::string mKey = commitNow ? std::string{} : ("MotionNode." + std::to_string(selIdx) + "." + key);
                const bool ok = motionEditor_.PatchNodeRestTransform(selIdx, x, y, rot, sx, sy, op, hidden, mKey);
                if (ok) {
                    if (commitNow) {
                        if (motionEditor_.IsAutoKeyEnabled()) {
                            (void)motionEditor_.AutoKeyNodeTransform(selIdx, motionEditor_.CurrentTime());
                            SyncMotionTimelineToUi();
                        }
                        transactionBus_.BreakCoalesceChain();
                        SyncOutlinerToUi();
                        SyncMotionHierarchyToUi();
                        SyncInspectorToUi();
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                    }
                    (void)RenderMotionViewportAndPublishTexture();
                }
                return ok;
            }
            if (payload.propPath.rfind("Anim2D/", 0) == 0) {
                if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
                const auto* a2 = motionEditor_.GetAnim2DAsset();
                if (!a2) return false;
                const std::string sub = payload.propPath.substr(7u);
                const bool bv = payload.GetExtraBool("hasBoolVal", false)
                    ? payload.boolVal
                    : (payload.boolVal || payload.floatVal > 0.5f);
                const std::int64_t iv = payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal)));
                bool ok = false;
                if (sub == "Dir32") {
                    ok = motionEditor_.SetAnim2DDirectionIndex(static_cast<std::int32_t>(iv));
                    if (ok) {
                        SyncMotionStageToUi();
                        SyncMotionTimelineToUi();
                        SyncInspectorToUi();
                        (void)RenderMotionViewportAndPublishTexture();
                        return true;
                    }
                    return false;
                }
                if (sub.rfind("Actor/", 0) == 0) {
                    const std::string f = sub.substr(6u);
                    if (f == "ControllerScript") {
                        ok = motionEditor_.SetControllerScriptAnim2D(payload.textPayload);
                    } else if (f == "PreviewSkin") {
                        if (iv <= 0) {
                            ok = motionEditor_.SetPreviewSkinAnim2D({});
                        } else if (static_cast<std::size_t>(iv - 1) < a2->skins.size()) {
                            ok = motionEditor_.SetPreviewSkinAnim2D(a2->skins[static_cast<std::size_t>(iv - 1)].name);
                        }
                    } else {
                        std::string nm = a2->name, ds = a2->defaultState, dsl = a2->defaultSlot, dsk = a2->defaultSkin, sc = a2->controllerScript;
                        float ppu = a2->pixelsPerUnit, fps = a2->defaultFps;
                        bool ys = a2->ySortDefault, hasBb = a2->hasBodyBox;
                        float bhw = a2->bodyHalfW, bhh = a2->bodyHalfH, box = a2->bodyOffsetX, boy = a2->bodyOffsetY;
                        if (f == "Name") nm = payload.textPayload;
                        else if (f == "DefaultState") ds = payload.textPayload;
                        else if (f == "DefaultSlot") dsl = payload.textPayload;
                        else if (f == "DefaultSkin") dsk = payload.textPayload;
                        else if (f == "PPU") ppu = payload.floatVal;
                        else if (f == "DefaultFps") fps = payload.floatVal;
                        else if (f == "YSort") ys = bv;
                        else if (f == "HasBodyBox") hasBb = bv;
                        else if (f == "BodyHalfW") bhw = payload.floatVal;
                        else if (f == "BodyHalfH") bhh = payload.floatVal;
                        else if (f == "BodyHalfSize") { bhw = payload.floatVal; bhh = static_cast<float>(payload.GetExtraDouble("valY", bhh)); }
                        else if (f == "BodyOffsetX") box = payload.floatVal;
                        else if (f == "BodyOffsetY") boy = payload.floatVal;
                        else if (f == "BodyOffset") { box = payload.floatVal; boy = static_cast<float>(payload.GetExtraDouble("valY", boy)); }
                        ok = motionEditor_.PatchActorPropsAnim2D(nm, ds, dsl, dsk, sc, ppu, fps, ys, hasBb, bhw, bhh, box, boy);
                    }
                } else if (sub.rfind("Slot/", 0) == 0) {
                    const std::string rest = sub.substr(5u);
                    const auto sl = rest.find('/');
                    if (sl != std::string::npos) {
                        const std::uint32_t si = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl + 1u);
                        if (si < a2->slots.size()) {
                            const auto& s = a2->slots[si];
                            std::string b = s.baseColorPath, n = s.normalMapPath, e = s.emissiveMapPath, mk = s.maskMapPath;
                            bool pk = s.packedSpriteMaps, lt = s.lit2D, um = s.useMaskTint;
                            auto bm = static_cast<std::uint8_t>(s.blendMode);
                            if (f == "Base") b = payload.textPayload;
                            else if (f == "Normal") n = payload.textPayload;
                            else if (f == "Emissive") e = payload.textPayload;
                            else if (f == "Mask") mk = payload.textPayload;
                            else if (f == "Packed") pk = bv;
                            else if (f == "Lit2D") lt = bv;
                            else if (f == "UseMaskTint") um = bv;
                            else if (f == "Blend") bm = static_cast<std::uint8_t>(std::clamp<std::int64_t>(iv, 0, 2));
                            ok = motionEditor_.AddOrPatchSlotAnim2D(s.name, b, n, e, mk, pk, lt, um, bm);
                        }
                    }
                } else if (sub.rfind("Equip/", 0) == 0) {
                    const std::string rest = sub.substr(6u);
                    const auto sl = rest.find('/');
                    if (sl != std::string::npos) {
                        const std::uint32_t eqi = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl + 1u);
                        if (eqi < a2->equips.size()) {
                            auto eq = a2->equips[eqi];
                            if (f == "Mount") eq.mountName = payload.textPayload;
                            else if (f == "Asset") eq.assetPath = payload.textPayload;
                            else if (f == "Slice") eq.sliceName = payload.textPayload;
                            else if (f == "Visible") eq.visible = bv;
                            ok = motionEditor_.AddOrPatchEquipAnim2D(eqi, eq);
                        }
                    }
                } else if (sub.rfind("VisualTrack/", 0) == 0 || sub.rfind("Visual/", 0) == 0) {
                    const std::string rest = (sub.rfind("VisualTrack/", 0) == 0) ? sub.substr(12u) : sub.substr(7u);
                    const auto sl1 = rest.find('/');
                    const auto sl2 = (sl1 != std::string::npos) ? rest.find('/', sl1 + 1u) : std::string::npos;
                    if (sl1 != std::string::npos && sl2 != std::string::npos) {
                        const std::uint32_t ci = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl1).c_str(), nullptr, 10));
                        const std::uint32_t vi = static_cast<std::uint32_t>(std::strtoul(rest.substr(sl1 + 1u, sl2 - sl1 - 1u).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl2 + 1u);
                        if (ci < a2->clips.size() && vi < a2->clips[ci].visualTracks.size()) {
                            auto vt = a2->clips[ci].visualTracks[vi];
                            if (f == "Name") vt.name = payload.textPayload;
                            else if (f == "Slot") vt.slotName = payload.textPayload;
                            else if (f == "Attach") vt.attachMountName = payload.textPayload;
                            else if (f == "Pattern") vt.slicePattern = payload.textPayload;
                            else if (f == "Order") vt.sortingOrderOffset = static_cast<std::int32_t>(std::lround(payload.floatVal));
                            else if (f == "Blend") vt.blendMode = static_cast<aero_engine::anim2d::Anim2DBlendMode>(std::clamp<std::int64_t>(iv, 0, 2));
                            else if (f == "InheritFlipX") vt.inheritFlipX = bv;
                            else if (f == "Visible") vt.visible = bv;
                            else if (f == "Locked") vt.locked = bv;
                            ok = motionEditor_.PatchVisualTrackAnim2D(ci, vi, vt);
                        }
                    }
                } else if (sub.rfind("VisualFrame/", 0) == 0 || sub.rfind("Frame/", 0) == 0) {
                    const std::string rest = (sub.rfind("VisualFrame/", 0) == 0) ? sub.substr(12u) : sub.substr(6u);
                    const auto sl1 = rest.find('/');
                    const auto sl2 = (sl1 != std::string::npos) ? rest.find('/', sl1 + 1u) : std::string::npos;
                    const auto sl3 = (sl2 != std::string::npos) ? rest.find('/', sl2 + 1u) : std::string::npos;
                    if (sl1 != std::string::npos && sl2 != std::string::npos && sl3 != std::string::npos) {
                        const std::uint32_t ci = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl1).c_str(), nullptr, 10));
                        const std::uint32_t vi = static_cast<std::uint32_t>(std::strtoul(rest.substr(sl1 + 1u, sl2 - sl1 - 1u).c_str(), nullptr, 10));
                        const std::uint32_t fi = static_cast<std::uint32_t>(std::strtoul(rest.substr(sl2 + 1u, sl3 - sl2 - 1u).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl3 + 1u);
                        if (ci < a2->clips.size() && vi < a2->clips[ci].visualTracks.size() && fi < a2->clips[ci].visualTracks[vi].frames.size()) {
                            auto vf = a2->clips[ci].visualTracks[vi].frames[fi];
                            if (f == "Duration") vf.durationSec = std::max(0.01f, payload.floatVal);
                            else if (f == "Slice") vf.sliceName = payload.textPayload;
                            else if (f == "FlipX") vf.flipX = bv;
                            else if (f == "X") vf.x = payload.floatVal;
                            else if (f == "Y") vf.y = payload.floatVal;
                            else if (f == "Offset") { vf.x = payload.floatVal; vf.y = static_cast<float>(payload.GetExtraDouble("valY", vf.y)); }
                            else if (f == "Pivot") { vf.pivotX = std::clamp(payload.floatVal, 0.0f, 1.0f); vf.pivotY = std::clamp(static_cast<float>(payload.GetExtraDouble("valY", vf.pivotY)), 0.0f, 1.0f); }
                            else if (f == "RotDeg" || f == "Rotation") vf.rotationDeg = payload.floatVal;
                            ok = motionEditor_.PatchVisualFrameAnim2D(ci, vi, fi, vf);
                        }
                    }
                } else if (sub.rfind("Mount/", 0) == 0) {
                    const std::string rest = sub.substr(6u);
                    const auto sl1 = rest.find('/');
                    const auto sl2 = (sl1 != std::string::npos) ? rest.find('/', sl1 + 1u) : std::string::npos;
                    if (sl1 != std::string::npos && sl2 != std::string::npos) {
                        const std::uint32_t ci = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl1).c_str(), nullptr, 10));
                        const std::uint32_t mi = static_cast<std::uint32_t>(std::strtoul(rest.substr(sl1 + 1u, sl2 - sl1 - 1u).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl2 + 1u);
                        if (ci < a2->clips.size() && mi < a2->clips[ci].mounts.size()) {
                            auto m = a2->clips[ci].mounts[mi];
                            if (f == "Name") m.name = payload.textPayload;
                            else if (f == "Kind") m.kind = static_cast<aero_engine::anim2d::Anim2DMountKind>(std::clamp<std::int64_t>(iv, 0, 3));
                            else if (f == "Shape") m.shape = static_cast<aero_engine::anim2d::Anim2DColliderShape>(std::clamp<std::int64_t>(iv, 0, 2));
                            else if (f == "Attach") m.attachMountName = payload.textPayload;
                            else if (f == "X") m.x = payload.floatVal;
                            else if (f == "Y") m.y = payload.floatVal;
                            else if (f == "Offset") { m.x = payload.floatVal; m.y = static_cast<float>(payload.GetExtraDouble("valY", m.y)); }
                            else if (f == "RotDeg" || f == "Rotation") m.rotationDeg = payload.floatVal;
                            else if (f == "HalfW") m.halfW = std::max(0.01f, payload.floatVal);
                            else if (f == "HalfH") m.halfH = std::max(0.01f, payload.floatVal);
                            else if (f == "HalfSize") { m.halfW = std::max(0.01f, payload.floatVal); m.halfH = std::max(0.01f, static_cast<float>(payload.GetExtraDouble("valY", m.halfH))); }
                            else if (f == "Start") m.startTimeSec = std::max(0.0f, payload.floatVal);
                            else if (f == "End") m.endTimeSec = payload.floatVal;
                            else if (f == "ByDir") m.byDir = bv;
                            else if (f == "InheritFlipX") m.inheritFlipX = bv;
                            else if (f == "Visible") m.visible = bv;
                            else if (f == "Locked") m.locked = bv;
                            else if (f == "DamageTag") m.damageTag = payload.textPayload;
                            else if (f == "HitGroup") m.hitGroup = static_cast<std::int32_t>(iv);
                            else if (f == "HitstopTicks") m.hitstopTicks = static_cast<std::int32_t>(std::max<std::int64_t>(0, iv));
                            else if (f == "Knockback") { m.knockbackX = payload.floatVal; m.knockbackY = static_cast<float>(payload.GetExtraDouble("valY", m.knockbackY)); }
                            else if (f == "KnockbackX") m.knockbackX = payload.floatVal;
                            else if (f == "KnockbackY") m.knockbackY = payload.floatVal;
                            ok = motionEditor_.PatchMountAnim2D(ci, mi, m);
                        }
                    }
                } else if (sub.rfind("Audio/", 0) == 0) {
                    const std::string rest = sub.substr(6u);
                    const auto sl1 = rest.find('/');
                    const auto sl2 = (sl1 != std::string::npos) ? rest.find('/', sl1 + 1u) : std::string::npos;
                    if (sl1 != std::string::npos && sl2 != std::string::npos) {
                        const std::uint32_t ci = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl1).c_str(), nullptr, 10));
                        const std::uint32_t ai = static_cast<std::uint32_t>(std::strtoul(rest.substr(sl1 + 1u, sl2 - sl1 - 1u).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl2 + 1u);
                        if (ci < a2->clips.size() && ai < a2->clips[ci].audios.size()) {
                            auto au = a2->clips[ci].audios[ai];
                            if (f == "Name") au.name = payload.textPayload;
                            else if (f == "Path") au.audioPath = payload.textPayload;
                            else if (f == "Time") au.timeSec = std::max(0.0f, payload.floatVal);
                            else if (f == "Duration") au.durationSec = std::max(0.02f, payload.floatVal);
                            else if (f == "Volume") au.volume = std::clamp(payload.floatVal, 0.0f, 2.0f);
                            else if (f == "Pitch") au.pitch = std::clamp(payload.floatVal, 0.25f, 4.0f);
                            else if (f == "Visible") au.visible = bv;
                            else if (f == "Locked") au.locked = bv;
                            ok = motionEditor_.PatchAudioAnim2D(ci, ai, au);
                        }
                    }
                } else if (sub.rfind("Window/", 0) == 0) {
                    const std::string rest = sub.substr(7u);
                    const auto sl1 = rest.find('/');
                    const auto sl2 = (sl1 != std::string::npos) ? rest.find('/', sl1 + 1u) : std::string::npos;
                    if (sl1 != std::string::npos && sl2 != std::string::npos) {
                        const std::uint32_t ci = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl1).c_str(), nullptr, 10));
                        const std::uint32_t wi = static_cast<std::uint32_t>(std::strtoul(rest.substr(sl1 + 1u, sl2 - sl1 - 1u).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl2 + 1u);
                        if (ci < a2->clips.size() && wi < a2->clips[ci].windows.size()) {
                            auto w = a2->clips[ci].windows[wi];
                            if (f == "Name") w.name = payload.textPayload;
                            else if (f == "Kind") w.kind = static_cast<aero_engine::anim2d::Anim2DWindowKind>(std::clamp<std::int64_t>(iv, 0, 4));
                            else if (f == "Tag") w.tag = payload.textPayload;
                            else if (f == "Start") w.startTimeSec = std::max(0.0f, payload.floatVal);
                            else if (f == "End") w.endTimeSec = payload.floatVal;
                            else if (f == "Visible") w.visible = bv;
                            else if (f == "Locked") w.locked = bv;
                            ok = motionEditor_.PatchWindowAnim2D(ci, wi, w);
                        }
                    }
                } else if (sub.rfind("Clip/", 0) == 0) {
                    const std::string rest = sub.substr(5u);
                    const auto sl = rest.find('/');
                    if (sl != std::string::npos) {
                        const std::uint32_t ci = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl + 1u);
                        if (ci < a2->clips.size()) {
                            const auto& c = a2->clips[ci];
                            std::string nm = c.name, grp = c.groupName, slot = c.defaultSlot;
                            auto dm = static_cast<std::uint8_t>(c.dirMode);
                            auto lm = static_cast<std::uint8_t>(c.loopMode);
                            float fps = c.fps;
                            if (f == "ExplicitDuration") {
                                ok = motionEditor_.SetClipV4PropsAnim2D(ci, std::max(0.0f, payload.floatVal), c.hasRootMotion);
                            } else if (f == "HasRootMotion") {
                                ok = motionEditor_.SetClipV4PropsAnim2D(ci, c.explicitDurationSec, bv);
                            } else {
                                if (f == "Name") nm = payload.textPayload;
                                else if (f == "Group") grp = payload.textPayload;
                                else if (f == "DefaultSlot" || f == "Material") slot = payload.textPayload;
                                else if (f == "DirMode") dm = static_cast<std::uint8_t>(std::clamp<std::int64_t>(iv, 0, 5));
                                else if (f == "LoopMode") lm = static_cast<std::uint8_t>(std::clamp<std::int64_t>(iv, 0, 2));
                                else if (f == "Fps") fps = payload.floatVal;
                                ok = motionEditor_.PatchClipAnim2D(ci, nm, grp, slot, dm, lm, fps);
                            }
                        }
                    }
                } else if (sub.rfind("Event/", 0) == 0) {
                    const std::string rest = sub.substr(6u);
                    const auto sl1 = rest.find('/');
                    const auto sl2 = (sl1 != std::string::npos) ? rest.find('/', sl1 + 1u) : std::string::npos;
                    if (sl1 != std::string::npos && sl2 != std::string::npos) {
                        const std::uint32_t ci = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, sl1).c_str(), nullptr, 10));
                        const std::uint32_t ei = static_cast<std::uint32_t>(std::strtoul(rest.substr(sl1 + 1u, sl2 - sl1 - 1u).c_str(), nullptr, 10));
                        const std::string f = rest.substr(sl2 + 1u);
                        if (ci < a2->clips.size() && ei < a2->clips[ci].events.size()) {
                            auto ev = a2->clips[ci].events[ei];
                            if (f == "Name") ev.name = payload.textPayload;
                            else if (f == "Time") ev.timeSec = std::max(0.0f, payload.floatVal);
                            else if (f == "CallMethod") ev.callMethod = payload.textPayload;
                            else if (f == "SpawnAsset") ev.spawnAsset = payload.textPayload;
                            else if (f == "SpawnMount") ev.spawnMount = payload.textPayload;
                            else if (f == "IntArg") ev.intArg = static_cast<std::int32_t>(iv);
                            else if (f == "FloatArg") ev.floatArg = payload.floatVal;
                            else if (f == "StringArg") ev.stringArg = payload.textPayload;
                            else if (f == "Visible") ev.visible = bv;
                            else if (f == "Locked") ev.locked = bv;
                            ok = motionEditor_.PatchEventKeyFullAnim2D(ci, ei, ev);
                        }
                    }
                } else if (sub.rfind("TrackKf/", 0) == 0) {
                    const std::string rest = sub.substr(8u);
                    std::vector<std::string> parts;
                    std::size_t p = 0u;
                    while (p <= rest.size()) {
                        const std::size_t nx = rest.find('/', p);
                        if (nx == std::string::npos) { parts.push_back(rest.substr(p)); break; }
                        parts.push_back(rest.substr(p, nx - p));
                        p = nx + 1u;
                    }
                    if (parts.size() >= 5u) {
                        const std::uint32_t ci = static_cast<std::uint32_t>(std::strtoul(parts[0].c_str(), nullptr, 10));
                        const std::string& kind = parts[1];
                        const std::uint32_t trIdx = static_cast<std::uint32_t>(std::strtoul(parts[2].c_str(), nullptr, 10));
                        const std::uint32_t kfi = static_cast<std::uint32_t>(std::strtoul(parts[3].c_str(), nullptr, 10));
                        const std::string& f = parts[4];
                        const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>* kfs = nullptr;
                        if (ci < a2->clips.size()) {
                            const auto& c = a2->clips[ci];
                            if ((kind == "visual" || kind == "body") && trIdx < c.visualTracks.size()) kfs = &c.visualTracks[trIdx].keyframes;
                            else if (kind == "mount" && trIdx < c.mounts.size()) kfs = &c.mounts[trIdx].keyframes;
                            else if (kind == "audio" && trIdx < c.audios.size()) kfs = &c.audios[trIdx].keyframes;
                        }
                        if (kfs && kfi < kfs->size()) {
                            auto kf = (*kfs)[kfi];
                            if (f == "Time") kf.timeSec = std::max(0.0f, payload.floatVal);
                            else if (f == "Interp") kf.interp = static_cast<aero_engine::anim2d::Anim2DKeyframeInterp>(std::clamp<std::int64_t>(iv, 0, 5));
                            else if (f == "Position") { kf.x = payload.floatVal; kf.y = static_cast<float>(payload.GetExtraDouble("valY", kf.y)); }
                            else if (f == "Rotation") kf.rotationDeg = payload.floatVal;
                            else if (f == "Scale") { kf.scaleX = payload.floatVal; kf.scaleY = static_cast<float>(payload.GetExtraDouble("valY", kf.scaleY)); }
                            else if (f == "Volume") kf.volume = std::clamp(payload.floatVal, 0.0f, 2.0f);
                            else if (f == "Slice") kf.sliceName = payload.textPayload;
                            ok = motionEditor_.PatchTrackKeyframeAnim2D(ci, kind, trIdx, kfi, kf);
                        }
                    }
                }
                if (ok) {
                    SyncMotionToUi();
                    SyncUndoHistoryToUi();
                    SyncDocumentTabsToUi();
                }
                return ok;
            }
            if (payload.propPath.rfind("MotionInput/", 0) == 0) {
                if (!motionEditor_.IsLoaded()) return false;
                const std::uint32_t inIdx = static_cast<std::uint32_t>(std::strtoul(payload.propPath.c_str() + 12u, nullptr, 10));
                const auto inputs = motionEditor_.GetInputs();
                const bool isTrigger = (inIdx < inputs.size() && inputs[inIdx].kind == 3u && motionEditor_.IsAnim2d());
                bool ok = false;
                if (isTrigger) {
                    ok = motionEditor_.FireTrigger(inIdx);
                } else {
                    if (payload.valueKind != "bool" && !std::isfinite(payload.floatVal)) return false;
                    const float val = (payload.valueKind == "bool")
                        ? ((payload.GetExtraBool("hasBoolVal", false) ? payload.boolVal : (payload.boolVal || payload.floatVal > 0.5f)) ? 1.0f : 0.0f)
                        : payload.floatVal;
                    ok = motionEditor_.SetInputFloat(inIdx, val);
                }
                if (ok) {
                    (void)motionEditor_.Step(1.0f / 60.0f, nullptr);
                    SyncMotionStateMachineToUi();
                    if (motionEditor_.IsAnim2d()) {
                        SyncMotionTimelineToUi();
                        SyncMotionStageToUi();
                    }
                    (void)RenderMotionViewportAndPublishTexture();
                }
                return ok;
            }
            if (payload.propPath.rfind("MotionCollider/", 0) == 0) {
                if (!motionEditor_.IsLoaded()) return false;
                const std::string rest = payload.propPath.substr(15u);
                const std::size_t slash2 = rest.find('/');
                if (slash2 == std::string::npos) return false;
                const std::uint32_t colIdx = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, slash2).c_str(), nullptr, 10));
                const std::string field = rest.substr(slash2 + 1u);
                motion_editor_collider_t col{};
                if (motionEditor_.IsAnim2d()) {
                    const auto cols = motionEditor_.GetColliders();
                    if (colIdx >= cols.size()) return false;
                    const auto& c = cols[colIdx];
                    col.index = c.index;
                    col.bone_node_index = c.boneNodeIndex;
                    col.shape = c.shape;
                    col.role = c.role;
                    col.layer_mask = c.layerMask;
                    col.offset_x = c.offsetX;
                    col.offset_y = c.offsetY;
                    col.half_w = c.halfW;
                    col.half_h = c.halfH;
                    col.rotation_rad = c.rotationRad;
                    std::snprintf(col.name, sizeof(col.name), "%s", c.name.c_str());
                } else if (MotionEditor_GetColliderInfo(motionEditor_.SessionHandle(), colIdx, &col) != MOTION_EDITOR_OK) {
                    return false;
                }
                constexpr float kDegToRad = 3.14159265f / 180.0f;
                const bool isNumericColliderField =
                    (field == "OffsetX" || field == "OffsetY" || field == "HalfW" ||
                     field == "HalfH" || field == "RotationDeg");
                if (isNumericColliderField && !std::isfinite(payload.floatVal)) return false;
                if (field == "OffsetX") col.offset_x = payload.floatVal;
                else if (field == "OffsetY") col.offset_y = payload.floatVal;
                else if (field == "HalfW") col.half_w = std::clamp(payload.floatVal, 1.0f, 100000.0f);
                else if (field == "HalfH") col.half_h = std::clamp(payload.floatVal, 1.0f, 100000.0f);
                else if (field == "RotationDeg") col.rotation_rad = payload.floatVal * kDegToRad;
                else if (field == "Role") {
                    col.role = static_cast<std::uint8_t>(std::clamp<std::int64_t>(
                        payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal))), 0, 2));
                } else if (field == "Shape") {
                    col.shape = static_cast<std::uint8_t>(std::clamp<std::int64_t>(
                        payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal))), 0, 3));
                } else {
                    return false;
                }
                const std::string mKey = commitNow ? std::string{} : ("MotionCollider." + std::to_string(colIdx) + "." + field);
                const bool ok = motionEditor_.PatchCollider(colIdx, col, mKey);
                if (ok) {
                    if (commitNow) {
                        transactionBus_.BreakCoalesceChain();
                        SyncInspectorToUi();
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                    }
                    (void)RenderMotionViewportAndPublishTexture();
                }
                return ok;
            }
            if (payload.propPath.rfind("MotionTransition/", 0) == 0) {
                if (!motionEditor_.IsLoaded()) return false;
                const std::string rest = payload.propPath.substr(17u);
                const std::size_t slash2 = rest.find('/');
                if (slash2 == std::string::npos) return false;
                const std::uint32_t trIdx = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, slash2).c_str(), nullptr, 10));
                const std::string field = rest.substr(slash2 + 1u);
                const auto allTr = motionEditor_.GetLayerTransitions(motionEditor_.ActiveLayerIndex());
                const MotionTransitionView* found = nullptr;
                for (const auto& t : allTr) {
                    if (t.globalIndex == trIdx) {
                        found = &t;
                        break;
                    }
                }
                if (!found) return false;
                motion_editor_transition_patch_t patch{};
                patch.duration_sec = found->durationSec;
                patch.exit_time = found->exitTimeNormalized;
                patch.flags = (found->hasExitTime ? 1u : 0u) | (found->canInterrupt ? 4u : 0u);
                const bool bv = payload.GetExtraBool("hasBoolVal", false)
                    ? payload.boolVal
                    : (payload.boolVal || payload.floatVal > 0.5f);
                if ((field == "Duration" || field == "ExitTime") && !std::isfinite(payload.floatVal)) {
                    return false;
                }
                if (field == "Duration") patch.duration_sec = std::clamp(payload.floatVal, 0.0f, 10000.0f);
                else if (field == "ExitTime") patch.exit_time = std::clamp(payload.floatVal, 0.0f, 1.0f);
                else if (field == "HasExitTime") {
                    if (bv) patch.flags |= 1u; else patch.flags &= ~1u;
                } else if (field == "CanInterrupt") {
                    if (bv) patch.flags |= 4u; else patch.flags &= ~4u;
                } else return false;

                const std::string mKey = commitNow ? std::string{} : ("MotionTransition." + std::to_string(trIdx) + "." + field);
                const bool ok = motionEditor_.PatchTransition(trIdx, patch, mKey);
                if (ok) {
                    if (commitNow) {
                        transactionBus_.BreakCoalesceChain();
                        SyncMotionStateMachineToUi();
                        SyncInspectorToUi();
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                    }
                }
                return ok;
            }
            if (payload.propPath.rfind("MotionCondition/", 0) == 0) {
                if (!motionEditor_.IsLoaded()) return false;
                const std::string rest = payload.propPath.substr(16u);
                const std::size_t slash2 = rest.find('/');
                if (slash2 == std::string::npos) return false;
                const std::uint32_t condIdx = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, slash2).c_str(), nullptr, 10));
                const std::string field = rest.substr(slash2 + 1u);

                std::uint32_t curInput = 0u;
                std::uint8_t curOp = 0u;
                float curThresh = 0.0f;
                bool found = false;
                for (const auto& tr : motionEditor_.GetLayerTransitions(motionEditor_.ActiveLayerIndex())) {
                    for (const auto& c : motionEditor_.GetTransitionConditions(tr.globalIndex)) {
                        if (c.globalIndex == condIdx) {
                            curInput = c.inputIndex;
                            curOp = c.op;
                            curThresh = c.threshold;
                            found = true;
                            break;
                        }
                    }
                    if (found) break;
                }
                if (!found) return false;

                if (field == "Input") {
                    curInput = static_cast<std::uint32_t>(std::max<std::int64_t>(
                        0, payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
                } else if (field == "Op") {
                    curOp = static_cast<std::uint8_t>(std::clamp<std::int64_t>(
                        payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal))), 0, 6));
                } else if (field == "Threshold") {
                    if (!std::isfinite(payload.floatVal)) return false;
                    curThresh = payload.floatVal;
                } else {
                    return false;
                }

                const std::string mKey = commitNow ? std::string{} : ("MotionCondition." + std::to_string(condIdx) + "." + field);
                const bool ok = motionEditor_.PatchTransitionCondition(condIdx, curInput, curOp, curThresh, mKey);
                if (ok && commitNow) {
                    transactionBus_.BreakCoalesceChain();
                    SyncMotionStateMachineToUi();
                    SyncInspectorToUi();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                }
                return ok;
            }
            if (payload.propPath.rfind("MotionSpring/", 0) == 0) {
                if (!motionEditor_.IsLoaded()) return false;
                const std::string rest = payload.propPath.substr(13u);
                const std::size_t slash2 = rest.find('/');
                if (slash2 == std::string::npos) return false;
                const std::string idxToken = rest.substr(0, slash2);
                std::uint32_t trGlobal = 0u;
                if (idxToken == "Active") {
                    const auto clipTracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
                    if (clipTracks.empty()) return false;
                    std::size_t trIdx = std::min<std::size_t>(motionEditor_.ActiveLocalTrackIndex(), clipTracks.size() - 1u);
                    const std::uint32_t selIdx = motionEditor_.SelectedNodeIndex();
                    for (std::size_t ti = 0u; ti < clipTracks.size(); ++ti) {
                        if (clipTracks[ti].targetNodeIndex == selIdx) {
                            trIdx = ti;
                            break;
                        }
                    }
                    trGlobal = clipTracks[trIdx].globalIndex;
                } else {
                    trGlobal = static_cast<std::uint32_t>(std::strtoul(idxToken.c_str(), nullptr, 10));
                }
                const std::string field = rest.substr(slash2 + 1u);
                motion_editor_track_info_t tinfo{};
                if (MotionEditor_GetTrackInfo(motionEditor_.SessionHandle(), trGlobal, &tinfo) != MOTION_EDITOR_OK) {
                    return false;
                }
                if (!std::isfinite(payload.floatVal)) return false;
                float stiff = tinfo.spring_stiffness;
                float damp = tinfo.spring_damping;
                float mass = tinfo.spring_mass > 0.01f ? tinfo.spring_mass : 1.0f;
                if (field == "Stiffness") stiff = std::clamp(payload.floatVal, 0.01f, 100000.0f);
                else if (field == "Damping") damp = std::clamp(payload.floatVal, 0.01f, 100000.0f);
                else if (field == "Mass") mass = std::clamp(payload.floatVal, 0.05f, 100000.0f);
                else return false;
                const std::string mKey = commitNow ? std::string{} : ("MotionSpring." + std::to_string(trGlobal) + "." + field);
                const bool ok = motionEditor_.PatchTrackSpring(trGlobal, stiff, damp, mass, mKey);
                if (ok) {
                    if (commitNow) {
                        transactionBus_.BreakCoalesceChain();
                        SyncUndoHistoryToUi();
                    }
                    SyncMotionTimelineToUi();
                    SyncInspectorToUi();
                    (void)RenderMotionViewportAndPublishTexture();
                    SyncStatusBarToUi();
                }
                return ok;
            }
            if (payload.propPath.rfind("MotionState/", 0) == 0) {
                if (!motionEditor_.IsLoaded()) return false;
                const std::uint32_t layerIdx = motionEditor_.ActiveLayerIndex();
                const std::uint32_t selSt = motionEditor_.SelectedStateIndex();
                const auto states = motionEditor_.GetLayerStates(layerIdx);
                if (selSt >= states.size()) return false;
                const auto& curSt = states[selSt];
                const std::string field = payload.propPath.substr(12u);

                std::string newName = curSt.name;
                std::uint32_t newClip = curSt.clipIndex;
                std::uint8_t newKind = curSt.kind;
                bool makeEntry = false;

                if (field == "Name") {
                    if (!commitNow) return true;
                    const std::string raw = !payload.textPayload.empty()
                        ? payload.textPayload
                        : payload.GetExtraString("value");
                    if (raw.empty()) return false;
                    newName = raw;
                } else if (field == "Kind") {
                    const int kv = static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal))));
                    newKind = static_cast<std::uint8_t>(std::clamp(kv, 3, 6));
                } else if (field == "Clip") {
                    const std::int64_t cv = payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal)));
                    newClip = (cv < 0) ? MOTION_EDITOR_INVALID_INDEX : static_cast<std::uint32_t>(cv);
                } else if (field == "IsEntry") {
                    const bool bv = payload.GetExtraBool("hasBoolVal", false)
                        ? payload.boolVal
                        : (payload.boolVal || payload.floatVal > 0.5f);
                    if (!bv) return true;
                    makeEntry = true;
                } else {
                    return false;
                }

                const std::string mKey = commitNow ? std::string{} : ("MotionState." + std::to_string(selSt) + "." + field);
                const bool ok = motionEditor_.PatchState(layerIdx, selSt, newName, newClip, newKind, makeEntry, mKey);
                if (ok) {
                    if (field == "Clip" && newClip != MOTION_EDITOR_INVALID_INDEX) {
                        (void)motionEditor_.SelectClip(newClip);
                        motionScrubForceSeek_ = true;
                    }
                    if (commitNow) {
                        transactionBus_.BreakCoalesceChain();
                        SyncUndoHistoryToUi();
                    }
                    SyncMotionToUi();
                    SyncMotionPlaybackTickToUi();
                    SyncInspectorToUi();
                    SyncStatusBarToUi();
                }
                return ok;
            }
            if (payload.propPath.rfind("MotionClip/", 0) == 0) {
                if (!motionEditor_.IsLoaded()) return false;
                const std::string rest = payload.propPath.substr(11u);
                const std::size_t slash2 = rest.find('/');
                if (slash2 == std::string::npos) return false;
                const std::uint32_t clipIdx = static_cast<std::uint32_t>(std::strtoul(rest.substr(0, slash2).c_str(), nullptr, 10));
                const std::string field = rest.substr(slash2 + 1u);
                const auto clips = motionEditor_.GetClips();
                if (clipIdx >= clips.size()) return false;
                const auto& cur = clips[clipIdx];

                std::string name = cur.name;
                float dur = cur.durationSec;
                float fps = cur.fps;
                std::uint8_t loopMode = cur.loopMode;
                std::string grp = cur.groupName;

                if (field == "Name") {
                    if (!commitNow) return true;
                    const std::string raw = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("value");
                    if (raw.empty()) return false;
                    name = raw;
                } else if (field == "Duration") {
                    if (!std::isfinite(payload.floatVal)) return false;
                    dur = std::clamp(payload.floatVal, 0.05f, 3600.0f);
                } else if (field == "Fps") {
                    if (!std::isfinite(payload.floatVal)) return false;
                    fps = std::clamp(payload.floatVal, 1.0f, 240.0f);
                } else if (field == "LoopMode") {
                    const int lv = static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal))));
                    loopMode = static_cast<std::uint8_t>(std::clamp(lv, 0, 2));
                } else if (field == "Group") {
                    if (!commitNow) return true;
                    grp = payload.textPayload;
                } else {
                    return false;
                }

                const std::string mKey = commitNow ? std::string{} : ("MotionClip." + std::to_string(clipIdx) + "." + field);
                const bool ok = motionEditor_.PatchClip(clipIdx, name, dur, fps, loopMode, grp, mKey);
                if (ok) {
                    motionScrubForceSeek_ = true;
                    if (commitNow) {
                        transactionBus_.BreakCoalesceChain();
                        SyncUndoHistoryToUi();
                    }
                    SyncMotionToUi();
                    SyncMotionPlaybackTickToUi();
                    SyncInspectorToUi();
                    SyncStatusBarToUi();
                }
                return ok;
            }
            if (payload.propPath == "MotionSlot/ActiveFrame") {
                if (!motionEditor_.IsLoaded()) return false;
                const std::uint32_t frameIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
                    0, payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
                const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
                if (motionEditor_.IsAnim2d()) {
                    const float targetT = motionEditor_.Anim2dFrameStartTime(clipIdx, frameIdx);
                    motionScrubForceSeek_ = true;
                    const bool ok = motionEditor_.ScrubClip(clipIdx, targetT, nullptr);
                    if (ok) {
                        SyncMotionPlaybackTickToUi();
                        SyncMotionTimelineToUi();
                        SyncInspectorToUi();
                        (void)RenderMotionViewportAndPublishTexture();
                    }
                    return ok;
                }
                const std::uint32_t selIdx = motionEditor_.SelectedNodeIndex();
                const auto nodes = motionEditor_.GetNodes();
                if (selIdx >= nodes.size()) return false;
                const auto tracks = motionEditor_.GetClipTracks(clipIdx);
                std::uint32_t slotTrGlobal = MOTION_EDITOR_INVALID_INDEX;
                for (const auto& t : tracks) {
                    if (t.targetNodeIndex == selIdx &&
                        t.propTarget == static_cast<std::uint16_t>(aero::motion::MotionPropTarget::SlotAttachment)) {
                        slotTrGlobal = t.globalIndex;
                        break;
                    }
                }
                if (slotTrGlobal == MOTION_EDITOR_INVALID_INDEX) {
                    if (!motionEditor_.AddTrack(
                            clipIdx, selIdx,
                            static_cast<std::uint16_t>(aero::motion::MotionPropTarget::SlotAttachment),
                            &slotTrGlobal)) {
                        return false;
                    }
                }
                motion_editor_keyframe_t kf{};
                kf.time_sec = motionEditor_.CurrentTime();
                kf.scalar_value = static_cast<float>(frameIdx);
                kf.rgba_or_u32 = frameIdx;
                kf.interp_kind = 1u; // Hold
                const bool ok = motionEditor_.AddKeyframe(slotTrGlobal, kf, nullptr);
                if (ok) {
                    motionScrubForceSeek_ = true;
                    transactionBus_.BreakCoalesceChain();
                    SyncMotionToUi();
                    SyncMotionPlaybackTickToUi();
                    SyncInspectorToUi();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                }
                return ok;
            }
            if (payload.propPath.rfind("GraphNode/", 0) == 0) {
                const std::string nodeId = !payload.graphNodeId.empty()
                    ? payload.graphNodeId
                    : (!payload.GetExtraString("graphNodeId").empty()
                        ? payload.GetExtraString("graphNodeId")
                        : selectedGraphNodeId_);
                if (nodeId.empty() || !graphEditor_.HasNode(nodeId)) return false;
                const std::string propKey = payload.propPath.substr(10u);
                const std::string& kind = payload.valueKind;
                std::string valStr = payload.textPayload;
                if (propKey == "Kind" && (kind == "enum" || payload.extras.count("intVal"))) {
                    const int kv = static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal))));
                    static constexpr const char* kBtKinds[] = {"Selector", "Sequence", "Condition", "Action"};
                    if (kv >= 0 && kv <= 3) valStr = kBtKinds[kv];
                } else if (propKey == "Op" && (kind == "enum" || payload.extras.count("intVal"))) {
                    const int ov = static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(payload.floatVal))));
                    static constexpr const char* kShaderOps[] = {
                        "UvCoord", "TimeScalar", "ColorConst", "FloatConst",
                        "Multiply", "Add", "Lerp", "Fresnel", "PbrMaster"};
                    if (ov >= 0 && ov <= 8) valStr = kShaderOps[ov];
                } else if (kind == "color") {
                    const float cr = static_cast<float>(payload.GetExtraDouble("colorR", payload.floatVal));
                    const float cg = static_cast<float>(payload.GetExtraDouble("colorG", payload.GetExtraDouble("valY", 1.0)));
                    const float cb = static_cast<float>(payload.GetExtraDouble("colorB", payload.GetExtraDouble("valZ", 1.0)));
                    const float ca = static_cast<float>(payload.GetExtraDouble("colorA", payload.GetExtraDouble("valW", 1.0)));
                    char cbuf[96]{};
                    std::snprintf(cbuf, sizeof(cbuf), "%.4f,%.4f,%.4f,%.4f", cr, cg, cb, ca);
                    valStr = cbuf;
                } else if (kind == "bool") {
                    const bool bv = payload.GetExtraBool("hasBoolVal", false)
                        ? payload.boolVal
                        : (payload.boolVal || payload.floatVal > 0.5f);
                    valStr = bv ? "true" : "false";
                } else if (kind == "float" || kind == "float_range") {
                    char fbuf[48]{};
                    std::snprintf(fbuf, sizeof(fbuf), "%.4f", payload.floatVal);
                    valStr = fbuf;
                }
                const std::string mKey = commitNow ? std::string{} : ("VisualGraph.Prop." + nodeId + "." + propKey);
                const bool ok = graphEditor_.SetNodeProperty(nodeId, propKey, valStr, mKey);
                if (ok && commitNow) {
                    transactionBus_.BreakCoalesceChain();
                    SyncVisualGraphToUi();
                    SyncInspectorToUi();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                } else if (ok && graphEditor_.Domain() == VisualGraphDomain::ShaderGraph) {
                    RenderShaderPreviewAndPublishTexture();
                }
                return ok;
            }

            if ((inspectorShowingTile_ || (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::TileSet)) &&
                (payload.propPath.rfind("Tile/", 0) == 0 || payload.propPath.rfind("Source/", 0) == 0)) {
                if (!commitNow) return true;
                const std::string trimmedProp = payload.propPath.rfind("Tile/", 0) == 0
                    ? payload.propPath.substr(5u)
                    : payload.propPath;
                return MutateInspectedTilesMetadata(trimmedProp, payload);
            }

            const std::vector<std::uint64_t> targetIds = EffectiveInspectorEntityIds();
            if (targetIds.empty() || payload.propPath.empty()) return false;
            const std::string& propPath = payload.propPath;
            const std::size_t slash = propPath.find('/');
            if (slash == std::string::npos) return false;
            const std::string cardId = propPath.substr(0, slash);
            if (IsTilemapEditingLocked() && IsTilemapCardId(cardId)) return false;
            const std::string propKey = propPath.substr(slash + 1u);

            std::vector<std::uint64_t> editableIds;
            editableIds.reserve(targetIds.size());
            const bool isLiveExternalPie =
                ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() && externalRuntimeBridge_ != nullptr;
            for (const auto id : targetIds) {
                if (const auto* tn = schemaDoc_.FindTreeNode(id)) {
                    if (tn->locked && propPath != "Entity/Locked") continue;
                    editableIds.push_back(id);
                } else if (isLiveExternalPie && outlinerRemotePieMode_) {
                    editableIds.push_back(id);
                }
            }
            if (editableIds.empty()) return false;

            const float fv = payload.floatVal;
            const bool bv = payload.GetExtraBool("hasBoolVal", false)
                ? payload.boolVal
                : (payload.boolVal || fv > 0.5f);
            const std::string& textVal = payload.textPayload;
            const std::string& kind = payload.valueKind;

            std::string formattedVal;
            if (kind == "color") {
                const float cr = static_cast<float>(payload.GetExtraDouble("colorR", fv));
                const float cg = static_cast<float>(payload.GetExtraDouble("colorG", payload.GetExtraDouble("valY", 1.0)));
                const float cb = static_cast<float>(payload.GetExtraDouble("colorB", payload.GetExtraDouble("valZ", 1.0)));
                const float ca = static_cast<float>(payload.GetExtraDouble("colorA", payload.GetExtraDouble("valW", 1.0)));
                char cbuf[96]{};
                std::snprintf(cbuf, sizeof(cbuf), "%.4f,%.4f,%.4f,%.4f", cr, cg, cb, ca);
                formattedVal = cbuf;
            } else if (kind == "vec2") {
                const float vy = static_cast<float>(payload.GetExtraDouble("valY", 0.0));
                char vbuf[64]{};
                std::snprintf(vbuf, sizeof(vbuf), "%.4f,%.4f", fv, vy);
                formattedVal = vbuf;
            } else if (kind == "vec3") {
                const float vy = static_cast<float>(payload.GetExtraDouble("valY", 0.0));
                const float vz = static_cast<float>(payload.GetExtraDouble("valZ", 0.0));
                char vbuf[96]{};
                std::snprintf(vbuf, sizeof(vbuf), "%.4f,%.4f,%.4f", fv, vy, vz);
                formattedVal = vbuf;
            } else if (kind == "layermask" || kind == "int" || kind == "int_range" || kind == "entity_ref") {
                const std::int64_t iv = payload.extras.count("intVal")
                    ? payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))
                    : static_cast<std::int64_t>(std::lround(fv));
                formattedVal = std::to_string(iv);
            } else if (kind == "enum") {
                if (!textVal.empty()) {
                    if ((cardId == "Animator2D" && (propKey == "InitialState" || propKey == "PreviewClip") && textVal == "(Default)") ||
                        ((cardId == "Socket2D" || cardId == "SocketMount") && propKey == "SocketName" && textVal == "(None)")) {
                        formattedVal.clear();
                    } else {
                        formattedVal = textVal;
                    }
                } else {
                    const std::int64_t iv = payload.extras.count("intVal")
                        ? payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))
                        : static_cast<std::int64_t>(std::lround(fv));
                    formattedVal = std::to_string(iv);
                    if (const auto* cs = schemaRegistry_.FindSchema(cardId)) {
                        for (const auto& fs : cs->fields) {
                            if (fs.path == propKey && iv >= 0 && static_cast<std::size_t>(iv) < fs.enumOptions.size()) {
                                formattedVal = fs.enumOptions[static_cast<std::size_t>(iv)];
                                break;
                            }
                        }
                    }
                }
            } else if (kind == "bool") {
                formattedVal = bv ? "true" : "false";
            } else if (kind == "string" || kind == "asset") {
                formattedVal = textVal;
            } else {
                // Infer from schema if valueKind was omitted by programmatic ExecuteCommand
                bool matchedSchema = false;
                if (const auto* cs = schemaRegistry_.FindSchema(cardId)) {
                    for (const auto& fs : cs->fields) {
                        if (fs.path != propKey) continue;
                        matchedSchema = true;
                        if (fs.kind == bridge::FieldKind::Bool) {
                            formattedVal = bv ? "true" : "false";
                        } else if (fs.kind == bridge::FieldKind::Int || fs.kind == bridge::FieldKind::EntityRef) {
                            std::int64_t iv = payload.extras.count("intVal")
                                ? payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))
                                : static_cast<std::int64_t>(std::lround(fv));
                            if (fs.kind == bridge::FieldKind::Int && fs.minVal > -1e8 && fs.maxVal < 1e8) {
                                iv = std::clamp<std::int64_t>(iv, std::llround(fs.minVal), std::llround(fs.maxVal));
                            }
                            formattedVal = std::to_string(iv);
                        } else if (fs.kind == bridge::FieldKind::Enum) {
                            if (!textVal.empty()) {
                                formattedVal = textVal;
                            } else {
                                const std::int64_t iv = payload.extras.count("intVal")
                                    ? payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))
                                    : static_cast<std::int64_t>(std::lround(fv));
                                formattedVal = (iv >= 0 && static_cast<std::size_t>(iv) < fs.enumOptions.size())
                                    ? fs.enumOptions[static_cast<std::size_t>(iv)]
                                    : std::to_string(iv);
                            }
                        } else if (fs.kind == bridge::FieldKind::String || fs.kind == bridge::FieldKind::AssetRef) {
                            formattedVal = textVal;
                        } else {
                            double dv = static_cast<double>(fv);
                            if (fs.minVal > -1e8 && fs.maxVal < 1e8) {
                                dv = std::clamp(dv, fs.minVal, fs.maxVal);
                            }
                            char fbuf[48]{};
                            std::snprintf(fbuf, sizeof(fbuf), "%.4f", dv);
                            formattedVal = fbuf;
                        }
                        break;
                    }
                }
                if (!matchedSchema) {
                    if (!textVal.empty()) formattedVal = textVal;
                    else if (payload.GetExtraBool("hasBoolVal", false)) formattedVal = bv ? "true" : "false";
                    else {
                        char fbuf[48]{};
                        std::snprintf(fbuf, sizeof(fbuf), "%.4f", fv);
                        formattedVal = fbuf;
                    }
                }
            }

            std::vector<std::uint64_t> docEditableIds;
            bool livePatchedAny = false;
            for (const auto id : editableIds) {
                if (schemaDoc_.NodeExists(id)) {
                    docEditableIds.push_back(id);
                }
                if (isLiveExternalPie) {
                    if (externalRuntimeBridge_->SyncPatchProperty(id, propPath, formattedVal)) {
                        livePatchedAny = true;
                    }
                }
            }

            const std::string mergeKey = "ui_inspector_" + propPath;
            bool ok = false;
            if (isLiveExternalPie) {
                for (const auto id : docEditableIds) {
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, cardId, propKey, formattedVal);
                }
                ok = livePatchedAny || !docEditableIds.empty();
            } else {
                ok = !docEditableIds.empty()
                    ? schemaDoc_.ApplyMultiPropertyMutation(docEditableIds, cardId, propKey, formattedVal, mergeKey)
                    : livePatchedAny;
            }

            if (ok && commitNow) {
                transactionBus_.BreakCoalesceChain();
                if (sequencerEditor_.IsAutoKeyEnabled() && cardId != "Entity") {
                    for (const auto eid : editableIds) {
                        (void)TryAutoKeyPropertyCommit(eid, propPath, fv);
                    }
                }
                if (cardId == "Entity" || cardId == "TilemapLayer" || cardId == "TilemapGrid") {
                    SyncOutlinerToUi();
                }
                if (cardId == "Animator2D" && (propKey == "PreviewClip" || propKey == "PreviewTime" || propKey == "InitialState")) {
                    for (const auto eid : docEditableIds) {
                        const std::string ctrlRel = schemaDoc_.GetPropertyValue(eid, "Animator2D", "ControllerPath");
                        if (ctrlRel.empty()) continue;
                        std::filesystem::path absA2 = U8Path(ctrlRel);
                        if (!absA2.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                            absA2 = (assetDb_.ProjectRoot() / absA2).lexically_normal();
                        }
                        aero_engine::anim2d::Anim2DControllerAsset previewAsset{};
                        if (!aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(absA2, previewAsset, nullptr) || previewAsset.clips.empty()) {
                            continue;
                        }
                        std::string wantClip = schemaDoc_.GetPropertyValue(eid, "Animator2D", "PreviewClip");
                        if (wantClip.empty()) wantClip = schemaDoc_.GetPropertyValue(eid, "Animator2D", "InitialState");
                        if (wantClip.empty()) wantClip = previewAsset.defaultState;
                        std::uint32_t ci = previewAsset.FindClipIndex(wantClip);
                        if (ci >= previewAsset.clips.size()) ci = 0u;
                        float pTime = 0.0f;
                        const std::string pTimeStr = schemaDoc_.GetPropertyValue(eid, "Animator2D", "PreviewTime");
                        if (!pTimeStr.empty()) {
                            pTime = std::max(0.0f, std::strtof(pTimeStr.c_str(), nullptr));
                        }
                        aero_engine::anim2d::Anim2DEvaluatedPose evalPose{};
                        if (aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(previewAsset, ci, pTime, 0, previewAsset.clips[ci].name, evalPose) &&
                            !evalPose.visuals.empty()) {
                            const auto& v0 = evalPose.visuals.front();
                            if (!v0.baseColorPath.empty()) {
                                (void)schemaDoc_.SetPropertyDirectWithoutUndo(eid, "Sprite2D", "TexturePath", v0.baseColorPath);
                            }
                            if (!v0.sliceName.empty()) {
                                (void)schemaDoc_.SetPropertyDirectWithoutUndo(eid, "Sprite2D", "SliceName", v0.sliceName);
                            }
                            if (v0.worldWidth > 1e-4f && v0.worldHeight > 1e-4f) {
                                char szBuf[64]{};
                                std::snprintf(szBuf, sizeof(szBuf), "%.4f,%.4f", v0.worldWidth, v0.worldHeight);
                                (void)schemaDoc_.SetPropertyDirectWithoutUndo(eid, "Sprite2D", "Size", szBuf);
                            }
                        }
                    }
                }
                if ((cardId == "TilemapLayer" || cardId == "TilemapGrid" || cardId == "Tilemap2D") &&
                    propKey == "TilesetPath" && !formattedVal.empty()) {
                    if (const AssetRecord* rec = assetDb_.FindByRelativePath(formattedVal)) {
                        std::filesystem::path impPath = rec->absolutePath;
                        impPath += ".import";
                        TextureImportSettings imp{};
                        if (SpriteSheetSlicer::LoadTextureImportSidecar(impPath, imp, nullptr)) {
                            int infCols = 0;
                            int infRows = 0;
                            if (imp.gridCols >= 1 && imp.gridRows >= 1) {
                                infCols = std::clamp(imp.gridCols, 1, 128);
                                infRows = std::clamp(imp.gridRows, 1, 128);
                            } else if (!imp.slices.empty() && imp.slices.front().pxW > 0 && imp.slices.front().pxH > 0 &&
                                       imp.texW > 0 && imp.texH > 0) {
                                infCols = std::clamp(imp.texW / imp.slices.front().pxW, 1, 128);
                                infRows = std::clamp(imp.texH / imp.slices.front().pxH, 1, 128);
                            }
                            if (infCols > 0 && infRows > 0) {
                                for (const auto eid : docEditableIds) {
                                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(eid, cardId, "TilesetCols", std::to_string(infCols));
                                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(eid, cardId, "TilesetRows", std::to_string(infRows));
                                }
                            }
                        }
                    }
                }
                if (cardId == "TilemapLayer" || cardId == "TilemapGrid" || cardId == "Tilemap2D") {
                    SyncTilemapPaletteToUi();
                }
                SyncInspectorToUi();
                SyncSceneViewportOverlaysToUi();
                RenderSceneViewportAndPublishTexture();
                SyncStatusBarToUi();
            } else if (ok && !commitNow) {
                RenderSceneViewportAndPublishTexture();
            }
            return ok;
        });
    };
    regPropEdit("edit_prop", false);
    regPropEdit("commit_prop", true);

    reg("revert_override", [this](const EditorCommandPayload& payload) {
        const auto targetIds = EffectiveInspectorEntityIds();
        if (targetIds.empty() || payload.propPath.empty()) return false;
        const std::uint64_t tid = targetIds.front();
        const auto* tn = schemaDoc_.FindTreeNode(tid);
        if (!tn || tn->locked || !tn->isPrefabInstance) return false;

        const std::size_t slash = payload.propPath.find('/');
        if (slash == std::string::npos) return false;
        const std::string cardId = payload.propPath.substr(0u, slash);
        if (IsTilemapEditingLocked() && IsTilemapCardId(cardId)) return false;
        const std::string propKey = payload.propPath.substr(slash + 1u);

        // Resolve original property value from source .ascene prefab on disk
        std::string origVal;
        bool hasOrigVal = false;
        if (!tn->prefabPath.empty()) {
            std::filesystem::path pfAbs;
            if (const AssetRecord* pfRec = assetDb_.FindByRelativePath(tn->prefabPath)) {
                pfAbs = pfRec->absolutePath;
            } else if (!assetDb_.ProjectRoot().empty()) {
                pfAbs = assetDb_.ProjectRoot() / U8Path(tn->prefabPath);
            }
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel pfDoc(tempTx, schemaRegistry_);
            if (!pfAbs.empty() && pfDoc.LoadFromFile(pfAbs, nullptr)) {
                std::vector<bridge::SchemaTreeNode> pfTree;
                pfDoc.EnumerateTreeNodes(pfTree);
                if (!pfTree.empty()) {
                    origVal = pfDoc.GetPropertyValue(pfTree.front().nodeId, cardId, propKey);
                    hasOrigVal = true;
                }
            }
        }
        if (!hasOrigVal) {
            if (const auto* sch = schemaRegistry_.FindSchema(cardId)) {
                for (const auto& f : sch->fields) {
                    if (f.path == propKey) {
                        origVal = f.defaultValue;
                        hasOrigVal = true;
                        break;
                    }
                }
            }
        }

        const std::string beforeText = schemaDoc_.SerializeToText();
        auto nextNodes = schemaDoc_.Nodes();
        bool reverted = false;
        for (auto& nr : nextNodes) {
            if (nr.meta.nodeId != tid) continue;
            if (nr.prefabOverriddenKeys.erase(payload.propPath) > 0u) {
                reverted = true;
            }
            if (nr.prefabInlineOverrides.erase(payload.propPath) > 0u) {
                reverted = true;
            }
            const std::string suffixSlash = "/" + payload.propPath;
            for (auto oit = nr.prefabInlineOverrides.begin(); oit != nr.prefabInlineOverrides.end(); ) {
                if (oit->first.size() >= suffixSlash.size() &&
                    oit->first.compare(oit->first.size() - suffixSlash.size(), suffixSlash.size(), suffixSlash) == 0) {
                    oit = nr.prefabInlineOverrides.erase(oit);
                    reverted = true;
                } else {
                    ++oit;
                }
            }
            if (hasOrigVal &&
                std::find(nr.cardOrder.begin(), nr.cardOrder.end(), cardId) != nr.cardOrder.end()) {
                if (nr.cardProps[cardId][propKey] != origVal) {
                    nr.cardProps[cardId][propKey] = origVal;
                    reverted = true;
                }
            }
        }
        if (!reverted) return false;
        schemaDoc_.ReplaceAllNodes(std::move(nextNodes));
        const std::string afterText = schemaDoc_.SerializeToText();
        (void)schemaDoc_.ParseFromText(beforeText, nullptr);

        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Revert Override " + payload.propPath,
                beforeText,
                afterText,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        autoSave_.MarkDirty();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("reset_prop_default", [this](const EditorCommandPayload& payload) {
        const auto targetIds = EffectiveInspectorEntityIds();
        if (targetIds.empty() || payload.propPath.empty()) return false;
        const std::size_t slash = payload.propPath.find('/');
        if (slash == std::string::npos) return false;
        const std::string cardId = payload.propPath.substr(0u, slash);
        if (IsTilemapEditingLocked() && IsTilemapCardId(cardId)) return false;
        const std::string propKey = payload.propPath.substr(slash + 1u);

        std::string defVal;
        bool foundDef = false;
        if (const auto* sch = schemaRegistry_.FindSchema(cardId)) {
            for (const auto& f : sch->fields) {
                if (f.path == propKey) {
                    defVal = f.defaultValue;
                    foundDef = true;
                    break;
                }
            }
        }
        if (!foundDef) {
            if (cardId == "Entity" && propKey == "Active") {
                defVal = "true";
                foundDef = true;
            } else {
                return false;
            }
        }
        std::vector<std::uint64_t> editableIds;
        for (const auto tid : targetIds) {
            const auto* tn = schemaDoc_.FindTreeNode(tid);
            if (tn && !tn->locked) editableIds.push_back(tid);
        }
        if (editableIds.empty()) return false;
        if (!schemaDoc_.ApplyMultiPropertyMutation(editableIds, cardId, propKey, defVal, "reset_prop_" + payload.propPath)) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        autoSave_.MarkDirty();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("set_theme", [this](const EditorCommandPayload& payload) {
        const std::string theme = payload.textPayload.empty()
            ? payload.GetExtraString("theme", "DarkSlate")
            : payload.textPayload;
        return SetTheme(theme, true);
    });
    reg("theme_dark_slate", [this](const EditorCommandPayload&) { return SetTheme("DarkSlate", true); });
    reg("theme_midnight", [this](const EditorCommandPayload&) { return SetTheme("Midnight", true); });
    reg("theme_light", [this](const EditorCommandPayload&) { return SetTheme("Light", true); });
    reg("theme_high_contrast", [this](const EditorCommandPayload&) { return SetTheme("HighContrast", true); });

    reg("language_changed", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        std::string codeRead = payload.textPayload;
        if (codeRead.empty() && rootObj.valid()) {
            (void)ReadHostStringMember(appHost_, rootObj, "ActiveLanguageCode", codeRead);
        }
        if (!codeRead.empty()) {
            activeLanguageCode_ = codeRead;
            (void)SetLanguage(codeRead);
        }
        SyncStatusBarToUi();
        SyncProfilerToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
        SyncDesignDataPresetToUi();
        SyncBreadcrumbsToUi();
        SyncMotionStageToUi();
        SyncInspectorToUi();
        return true;
    });

    // Content Drawer 2.0 Commands
    reg("refresh_assets", [this](const EditorCommandPayload&) {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::vector<realscript::text::AssetGuid> modifiedGuids;
        (void)assetDb_.ScanWorkspace(&modifiedGuids);
        RunCustomAssetImportersForModified(modifiedGuids);
        for (const auto& g : modifiedGuids) {
            if (const AssetRecord* rec = assetDb_.FindByGuid(g)) {
                if (rec->kind == AssetKind::Texture || rec->kind == AssetKind::MeshGltf || rec->kind == AssetKind::Audio) {
                    (void)pluginRegistry_.DispatchLifecycleEvent(
                        PluginLifecycleEvent::OnAssetImported,
                        {realscript::runtime::Value{rec->relativePath}});
                }
            }
        }
        bakedThumbnailCount_ = 0u;
        for (const auto& rec : assetDb_.AllAssets()) {
            if (assetDb_.BakeAssetThumbnailToCache(rec.guid, nullptr)) {
                ++bakedThumbnailCount_;
            }
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("bake_asset_thumbnails", [this](const EditorCommandPayload&) {
        if (assetDb_.ProjectRoot().empty()) return false;
        bakedThumbnailCount_ = 0u;
        for (const auto& rec : assetDb_.AllAssets()) {
            if (assetDb_.BakeAssetThumbnailToCache(rec.guid, nullptr)) {
                ++bakedThumbnailCount_;
            }
        }
        AppendConsoleLog(ConsoleSeverity::Info, "Assets",
            "Baked " + std::to_string(bakedThumbnailCount_) + " 64x64 RGBA thumbnails into .aerocache/thumbs/");
        return true;
    });

    auto resolveTargetFolderPrefix = [this](const EditorCommandPayload& payload, std::string_view defaultFolder) -> std::string {
        std::string folder = payload.assetPath;
        for (char& ch : folder) if (ch == '\\') ch = '/';
        while (!folder.empty() && folder.front() == '/') folder.erase(folder.begin());
        while (!folder.empty() && folder.back() == '/') folder.pop_back();
        if (folder == "." || folder == "Assets" || folder == "assets") {
            return {};
        }
        if (!folder.empty()) {
            std::error_code ec;
            if (std::filesystem::is_directory(assetDb_.ProjectRoot() / U8Path(folder), ec)) {
                return folder + "/";
            }
        }
        if (defaultFolder.empty() || defaultFolder == ".") return {};
        return std::string(defaultFolder) + "/";
    };

    reg("new_material", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string relPath = resolveTargetFolderPrefix(payload, "materials") + "NewMaterial" + idxStr + ".amat";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool ok = assetDb_.CreateNewAsset(AssetKind::Material, relPath, "", &guid, &err);
        if (ok) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (ok) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new material: " + relPath);
            (void)pluginRegistry_.DispatchLifecycleEvent(
                PluginLifecycleEvent::OnAssetImported,
                {realscript::runtime::Value{relPath}});
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "Assets", err);
        return false;
    });

    reg("new_tileset", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string relPath = resolveTargetFolderPrefix(payload, "tilesets") + "NewTileSet" + idxStr + ".atileset";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool ok = assetDb_.CreateNewAsset(AssetKind::TileSet, relPath, "", &guid, &err);
        if (ok) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (ok) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new TileSet: " + relPath);
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "Assets", err);
        return false;
    });

    reg("new_sequencer", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string relPath = resolveTargetFolderPrefix(payload, "anims") + "NewSequence" + idxStr + ".aseq";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool ok = assetDb_.CreateNewAsset(AssetKind::Sequencer, relPath, "loop", &guid, &err);
        if (ok) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (ok) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new sequencer clip: " + relPath);
            if (payload.GetExtraBool("openAfterCreate", true)) {
                EditorCommandPayload openPl{};
                openPl.assetPath = relPath;
                (void)ExecuteCommand("open_asset", openPl);
            }
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "Assets", err);
        return false;
    });

    reg("new_motion", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        std::string folder = resolveTargetFolderPrefix(payload, "Motion");
        while (!folder.empty() && folder.back() == '/') folder.pop_back();
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name");
        const float w = static_cast<float>(payload.GetExtraDouble("width", 512.0));
        const float h = static_cast<float>(payload.GetExtraDouble("height", 512.0));
        return CreateNewMotionAsset(folder, name, w, h, true, nullptr);
    });
    reg("new_anim2d", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        std::string folder = resolveTargetFolderPrefix(payload, "anims");
        while (!folder.empty() && folder.back() == '/') folder.pop_back();
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name");
        const float ppu = static_cast<float>(payload.GetExtraDouble("ppu", 100.0));
        const float fps = static_cast<float>(payload.GetExtraDouble("fps", 12.0));
        return CreateNewAnim2dAsset(folder, name, ppu, fps, true, nullptr);
    });

    reg("new_graph", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string relPath = resolveTargetFolderPrefix(payload, "graphs") + "NewGraph" + idxStr + ".agraph";
        const std::string subType = !payload.textPayload.empty() ? payload.textPayload : "fsm";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool ok = assetDb_.CreateNewAsset(AssetKind::StateGraph, relPath, subType, &guid, &err);
        if (ok) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (ok) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new visual graph: " + relPath);
            if (payload.GetExtraBool("openAfterCreate", true)) {
                EditorCommandPayload openPl{};
                openPl.assetPath = relPath;
                (void)ExecuteCommand("open_asset", openPl);
            }
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "Assets", err);
        return false;
    });

    reg("new_script", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string clsName = "NewBehaviour" + idxStr;
        const std::string relPath = resolveTargetFolderPrefix(payload, "scripts") + clsName + ".rs";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, relPath, "component", &guid, &err);
        if (created) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (created) {
            const AssetRecord* rec = assetDb_.FindByGuid(guid);
            const std::filesystem::path absPath = rec ? rec->absolutePath : (assetDb_.ProjectRoot() / U8Path(relPath));
            const auto allSources = GatherProjectScriptsAndGraphs();
            lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
            if (HasExternalRuntimeConnected()) {
                lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
            }
            ++scriptSchemaGenCounter_;
            RegisterScriptTypesIntoSchemaRegistry();
            RefreshDebugProgramBinding();
            ScanAndLoadEditorPlugins();
            RefreshGitStatus();
            OpenScriptInTab(absPath, true);
            SyncAssetBrowserToUi();
            SyncInspectorToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new script: " + relPath);
            (void)pluginRegistry_.DispatchLifecycleEvent(
                PluginLifecycleEvent::OnAssetImported,
                {realscript::runtime::Value{relPath}});
            return true;
        }
        return false;
    });

    reg("new_xaml", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const bool isResDict = (payload.textPayload == "ResourceDictionary") ||
                               (payload.GetExtraString("kind") == "ResourceDictionary");
        const std::string stemName = (isResDict ? "DesignTokens" : "NewView") + idxStr;
        const std::string relPath = resolveTargetFolderPrefix(payload, "ui") + stemName + ".xaml";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool created = assetDb_.CreateNewAsset(AssetKind::Xaml, relPath, "usercontrol", &guid, &err);
        if (created && isResDict) {
            const std::filesystem::path absDict = assetDb_.ProjectRoot() / U8Path(relPath);
            const std::string dictContent =
                "<!-- @aero-asset guid=" + guid.toString() + " -->\n"
                "<ResourceDictionary xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
                "                    xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
                "    <SolidColorBrush x:Key=\"Brand.Primary\" Color=\"#FF2563EB\" />\n"
                "    <SolidColorBrush x:Key=\"Brand.Accent\" Color=\"#FF06B6D4\" />\n"
                "    <SolidColorBrush x:Key=\"Surface.Card\" Color=\"#FF1E293B\" />\n"
                "</ResourceDictionary>\n";
            (void)WriteFileUtf8(absDict, dictContent);
            (void)assetDb_.ScanWorkspace();
        }
        if (created) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (created) {
            const AssetRecord* rec = assetDb_.FindByGuid(guid);
            const std::filesystem::path absPath = rec ? rec->absolutePath : (assetDb_.ProjectRoot() / U8Path(relPath));
            RefreshGitStatus();
            OpenXamlInTab(absPath, true);
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new XAML document: " + relPath);
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "Assets", err);
        return false;
    });

    reg("new_scene", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        if (!projectSettings_.HasCapability("scene3d") && !projectSettings_.HasCapability("scene2d")) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Capabilities",
                "Command 'new_scene' disabled by project capabilities (" + projectSettings_.CapabilitiesSummary() + ")");
            return false;
        }
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string sceneName = "NewScene" + idxStr;
        const std::string relPath = resolveTargetFolderPrefix(payload, "scenes") + sceneName + ".ascene";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const std::string sceneKind = projectSettings_.HasCapability("scene3d") ? "3d" : "2d";
        const bool saved = assetDb_.CreateNewAsset(AssetKind::Scene, relPath, sceneKind, &guid, &err);
        if (saved) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (saved) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new scene: " + relPath);
            if (payload.GetExtraBool("openAfterCreate", true)) {
                EditorCommandPayload openPl{};
                openPl.assetPath = relPath;
                (void)ExecuteCommand("open_asset", openPl);
            }
            return true;
        }
        return false;
    });

    reg("new_prefab", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string relPath = resolveTargetFolderPrefix(payload, "prefabs") + "NewPrefab" + idxStr + ".ascene";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool saved = assetDb_.CreateNewAsset(AssetKind::Scene, relPath, "empty", &guid, &err);
        if (saved) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (saved) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new prefab: " + relPath);
            return true;
        }
        return false;
    });

    reg("create_folder", [this, resolveTargetFolderPrefix](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        std::string folderName = payload.textPayload;
        while (!folderName.empty() && std::isspace(static_cast<unsigned char>(folderName.front()))) folderName.erase(folderName.begin());
        while (!folderName.empty() && std::isspace(static_cast<unsigned char>(folderName.back()))) folderName.pop_back();
        if (folderName.empty()) {
            folderName = "NewFolder" + std::to_string(newAssetCounter_++);
        }
        const std::string prefix = resolveTargetFolderPrefix(payload, "");
        const std::string relPath = prefix + folderName;
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool ok = assetDb_.CreateNewAsset(AssetKind::Folder, relPath, "", nullptr, &err);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (ok) {
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created folder: " + relPath);
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Assets", err);
        return false;
    });

    reg("duplicate_asset", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        std::string newRel;
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool ok = assetDb_.DuplicateAsset(payload.assetPath, &newRel, &err);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (ok) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Duplicated asset -> " + newRel);
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Assets", err);
        return false;
    });

    reg("rename_asset", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty() || payload.textPayload.empty()) return false;
        const std::string oldRel = realscript::text::AssetGuid::normalizeAssetPath(payload.assetPath);
        std::string newName = payload.textPayload;
        while (!newName.empty() && std::isspace(static_cast<unsigned char>(newName.front()))) newName.erase(newName.begin());
        while (!newName.empty() && std::isspace(static_cast<unsigned char>(newName.back()))) newName.pop_back();
        if (newName.empty() || newName == "." || newName == "..") return false;
        for (char& ch : newName) if (ch == '\\') ch = '/';

        std::string newRel;
        if (newName.find('/') != std::string::npos) {
            newRel = realscript::text::AssetGuid::normalizeAssetPath(newName);
        } else {
            const std::filesystem::path oldFs = U8Path(oldRel);
            const std::string oldExt = ToUtf8GenericStr(oldFs.extension());
            if (U8Path(newName).extension().empty() && !oldExt.empty()) {
                newName += oldExt;
            }
            const std::filesystem::path parent = oldFs.parent_path();
            newRel = parent.empty() ? newName : (ToUtf8GenericStr(parent) + "/" + newName);
        }
        if (newRel == oldRel) return false;
        if (!transactionBus_.Commit(std::make_unique<MoveAssetAndRewriteSchemaCommand>(assetDb_, schemaDoc_, oldRel, newRel))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Renamed asset: " + oldRel + " -> " + newRel);
        return true;
    });

    auto executeMoveAsset = [this](std::string_view rawOld, std::string_view rawDest) -> bool {
        if (rawOld.empty() || rawDest.empty()) return false;
        const std::string oldRel = realscript::text::AssetGuid::normalizeAssetPath(rawOld);
        std::string dest(rawDest);
        for (char& ch : dest) if (ch == '\\') ch = '/';
        while (!dest.empty() && dest.front() == '/') dest.erase(dest.begin());
        while (!dest.empty() && dest.back() == '/') dest.pop_back();
        std::string newRel;
        if (dest == "." || dest == "Assets" || dest == "assets") {
            newRel = ToUtf8GenericStr(U8Path(oldRel).filename());
        } else if (U8Path(dest).extension().empty()) {
            newRel = dest + "/" + ToUtf8GenericStr(U8Path(oldRel).filename());
        } else {
            newRel = realscript::text::AssetGuid::normalizeAssetPath(dest);
        }
        if (newRel.empty() || newRel == oldRel) return false;
        if (!transactionBus_.Commit(std::make_unique<MoveAssetAndRewriteSchemaCommand>(assetDb_, schemaDoc_, oldRel, newRel))) {
            return false;
        }
        if (inspectedAssetPath_ == oldRel) {
            inspectedAssetPath_ = newRel;
        }
        transactionBus_.BreakCoalesceChain();
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Moved asset: " + oldRel + " -> " + newRel);
        return true;
    };

    reg("move_asset", [executeMoveAsset](const EditorCommandPayload& payload) {
        return executeMoveAsset(payload.assetPath, payload.textPayload);
    });
    commandBus_.RegisterPrefixHandler("move_asset:", [executeMoveAsset](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 11u) return false;
        const std::string_view rest = cmdId.substr(11u);
        const std::size_t arrow = rest.find("->");
        if (arrow == std::string_view::npos) return false;
        return executeMoveAsset(rest.substr(0u, arrow), rest.substr(arrow + 2u));
    });

    reg("request_delete_asset", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        lastDeleteImpactReport_ = assetDb_.AnalyzeDeleteImpact(rec->guid);
        std::string joinedRefs;
        for (const auto& p : lastDeleteImpactReport_.referencingAssetPaths) {
            if (!joinedRefs.empty()) joinedRefs.push_back('|');
            joinedRefs += p;
        }
        const std::string guidStr = rec->guid.toString();
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostOpenDeleteImpactModal",
                {aero::UnifiedValue{aero::StringValue{std::string_view{rec->relativePath}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{guidStr}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{joinedRefs}}}});
        }
        return true;
    });

    reg("confirm_delete_asset", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        const std::string thumbUri = "thumb://" + rec->guid.toString();
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::string err;
        const bool removed = assetDb_.DeleteAssetFile(payload.assetPath, &err);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (removed) {
            appHost_.UnregisterExternalViewportTexture(thumbUri);
            registeredThumbUris_.erase(
                std::remove(registeredThumbUris_.begin(), registeredThumbUris_.end(), thumbUri),
                registeredThumbUris_.end());
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            const std::string msg = "Deleted asset: " + payload.assetPath;
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetAssetImpactText",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}},
                     aero::UnifiedValue{false}});
            }
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", msg);
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "Assets", err);
        return false;
    });

    reg("inspect_asset_refs", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        lastAssetReferenceReport_ = assetDb_.GetAssetReferenceReport(rec->guid);
        lastAssetReferencerPaths_.clear();
        std::string inSummary;
        for (const auto& node : lastAssetReferenceReport_.incomingReferencers) {
            lastAssetReferencerPaths_.push_back(node.relativePath);
            if (!inSummary.empty()) inSummary += ", ";
            inSummary += node.relativePath;
        }
        std::string outSummary;
        for (const auto& node : lastAssetReferenceReport_.outgoingDeps) {
            if (!outSummary.empty()) outSummary += ", ";
            outSummary += node.relativePath;
        }
        const bool hasThumb = assetDb_.BakeAssetThumbnailToCache(rec->guid, nullptr);
        std::string banner = "RefViewer [" + payload.assetPath + "] In(" +
            std::to_string(lastAssetReferenceReport_.incomingReferencers.size()) + "): " +
            (inSummary.empty() ? "none (safe to delete)" : inSummary) +
            " | Out(" + std::to_string(lastAssetReferenceReport_.outgoingDeps.size()) + "): " +
            (outSummary.empty() ? "none" : outSummary) +
            (hasThumb ? " | Thumb: 64x64 OK" : "");
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetAssetImpactText",
                {aero::UnifiedValue{aero::StringValue{std::string_view{banner}}},
                 aero::UnifiedValue{!lastAssetReferencerPaths_.empty()}});
        }
        AppendConsoleLog(ConsoleSeverity::Info, "Assets", banner);
        return true;
    });

    reg("safe_delete_asset", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        lastDeleteImpactReport_ = assetDb_.AnalyzeDeleteImpact(rec->guid);
        if (!lastDeleteImpactReport_.SafeToDelete()) {
            std::string blockers;
            for (const auto& p : lastDeleteImpactReport_.referencingAssetPaths) {
                if (!blockers.empty()) blockers += ", ";
                blockers += p;
            }
            const std::string warnMsg = "Blocked safe delete of " + payload.assetPath + " — referenced by: " + blockers;
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetAssetImpactText",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{warnMsg}}},
                     aero::UnifiedValue{true}});
            }
            AppendConsoleLog(ConsoleSeverity::Warn, "Assets", warnMsg);
            return false;
        }

        const std::string thumbUri = "thumb://" + rec->guid.toString();
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::string err;
        const bool removed = assetDb_.DeleteAssetFile(payload.assetPath, &err);
        if (wasWatching) assetDb_.StartBackgroundWatcher();

        if (removed) {
            appHost_.UnregisterExternalViewportTexture(thumbUri);
            registeredThumbUris_.erase(
                std::remove(registeredThumbUris_.begin(), registeredThumbUris_.end(), thumbUri),
                registeredThumbUris_.end());
            RefreshGitStatus();
            const std::string msg = "Safe-deleted unreferenced asset: " + payload.assetPath;
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetAssetImpactText",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}},
                     aero::UnifiedValue{false}});
            }
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", msg);
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
        } else if (!err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "Assets", err);
        }
        return removed;
    });

    reg("project_lookup_xaml_resources", [this](const EditorCommandPayload& payload) {
        xamlTemplateService_.ResourceIndex().RebuildFromProject(
            assetDb_.ProjectRoot(), activeXamlPath_, xamlController_.SourceText(), xamlBuffersByPath_);
        SyncXamlResourcesToUi();
        const ValidationReport& report = RunProjectValidation();

        auto toLowerAscii = [](std::string_view sv) {
            std::string out(sv);
            for (char& ch : out) {
                if (ch >= 'A' && ch <= 'Z') {
                    ch = static_cast<char>(ch - 'A' + 'a');
                }
            }
            return out;
        };

        const std::string rawQuery = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("filter", "");
        const std::string query = toLowerAscii(rawQuery);
        const auto& entries = xamlTemplateService_.ResourceIndex().Entries();
        std::vector<std::string> matchedKeys;
        std::unordered_set<std::string> seenKeys;
        for (const auto& entry : entries) {
            if (entry.key.empty()) continue;
            if (!query.empty()) {
                const std::string hay = toLowerAscii(entry.key + " " + entry.kind + " " + entry.relPath);
                if (hay.find(query) == std::string::npos) continue;
            }
            if (seenKeys.insert(entry.key).second) {
                matchedKeys.push_back(entry.key);
            }
        }

        std::string keySummary;
        constexpr std::size_t kMaxBannerKeys = 24u;
        const std::size_t limit = std::min(matchedKeys.size(), kMaxBannerKeys);
        for (std::size_t i = 0u; i < limit; ++i) {
            if (!keySummary.empty()) keySummary += ", ";
            keySummary += matchedKeys[i];
        }
        if (matchedKeys.size() > kMaxBannerKeys) {
            keySummary += " (+" + std::to_string(matchedKeys.size() - kMaxBannerKeys) + " more)";
        }

        std::string banner;
        if (matchedKeys.empty()) {
            banner = query.empty()
                ? "XAML Resources: 0 keys found"
                : ("XAML Resources: 0 keys matching '" + rawQuery + "'");
        } else {
            banner = "XAML Resources (" + std::to_string(matchedKeys.size()) + "): " + keySummary;
        }
        if (report.errorCount > 0u) {
            banner += " | Validation: " + std::to_string(report.errorCount) + " error(s)";
        }
        const bool isWarning = matchedKeys.empty() || (report.errorCount > 0u);

        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetProjectBrowserMode",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"resources"}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetAssetImpactText",
                {aero::UnifiedValue{aero::StringValue{std::string_view{banner}}},
                 aero::UnifiedValue{isWarning}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"project"}}}});
        }
        AppendConsoleLog(
            report.errorCount > 0u ? ConsoleSeverity::Warn : ConsoleSeverity::Info,
            "Assets",
            banner);
        return true;
    });

    reg("open_asset", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) {
            std::string low = payload.assetPath;
            for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (low.size() >= 9u && low.substr(low.size() - 9u) == ".aeroproj") {
                return ExecuteCommand("open_project_settings", payload);
            }
            if (low.size() >= 5u && low.substr(low.size() - 5u) == ".json" && !assetDb_.ProjectRoot().empty()) {
                std::filesystem::path absJson = U8Path(payload.assetPath);
                if (!absJson.is_absolute()) absJson = (assetDb_.ProjectRoot() / absJson).lexically_normal();
                std::error_code jec;
                if (std::filesystem::exists(absJson, jec) && std::filesystem::is_regular_file(absJson, jec)) {
                    inspectorShowingAsset_ = false;
                    inspectorShowingGraphNode_ = false;
                    activeEditorMode_ = EditorContextMode::Script;
                    OpenScriptInTab(absJson, true);
                    return true;
                }
            }
            return false;
        }
        if (rec->kind == AssetKind::RealScript || rec->kind == AssetKind::Data) {
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Script;
            OpenScriptInTab(rec->absolutePath, true);
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return true;
        }
        if (rec->kind == AssetKind::Xaml) {
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Xaml;
            OpenXamlInTab(rec->absolutePath, true);
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return true;
        }
        if (rec->kind == AssetKind::StateGraph) {
            SnapshotCurrentDocumentBuffer();
            const std::string key = ToUtf8GenericStr(rec->absolutePath);
            const auto bufIt = graphBuffersByPath_.find(key);
            bool loadedOk = false;
            if (bufIt != graphBuffersByPath_.end() && !bufIt->second.empty()) {
                loadedOk = graphEditor_.LoadFromText(bufIt->second, nullptr);
            }
            if (loadedOk) {
                activeGraphPath_ = rec->absolutePath;
                if (graphSavedBuffersByPath_.find(key) == graphSavedBuffersByPath_.end()) {
                    graphSavedBuffersByPath_[key] = ReadFileUtf8(rec->absolutePath);
                }
            } else {
                activeGraphPath_ = rec->absolutePath;
                std::string graphErr;
                loadedOk = graphEditor_.LoadFromFile(activeGraphPath_, &graphErr);
                if (loadedOk) {
                    const std::string gTxt = graphEditor_.SerializeToText();
                    graphBuffersByPath_[key] = gTxt;
                    graphSavedBuffersByPath_[key] = gTxt;
                } else if (!graphErr.empty()) {
                    AppendConsoleLog(ConsoleSeverity::Error, "Graph", graphErr);
                }
            }
            if (loadedOk) {
                graphEditor_.ClearLivePieHighlight();
                lastGraphRuntimeNodes_.clear();
                selectedGraphNodeId_.clear();
                selectedGraphNodeIds_.clear();
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                activeEditorMode_ = EditorContextMode::Graph;
                OpenOrFocusDocumentTab(rec->absolutePath, DocumentAssetKind::Graph, true);
                SyncVisualGraphToUi();
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
                SyncInspectorToUi();
                AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Opened visual graph: " + rec->relativePath);
                return true;
            }
            return false;
        }
        if (rec->kind == AssetKind::Scene) {
            if (rec->relativePath.find("prefab") != std::string::npos && !payload.GetExtraBool("openAsScene", false)) {
                return ExecuteCommand("enter_prefab_isolation", payload);
            }
            if (assetDb_.IsInPrefabIsolation()) {
                std::string discardMain;
                (void)assetDb_.ExitDocumentIsolation("", false, discardMain, nullptr);
                preIsolationScenePath_.clear();
            }
            SnapshotCurrentDocumentBuffer();
            if (schemaDoc_.LoadFromFile(rec->absolutePath, nullptr)) {
                activeScenePath_ = rec->absolutePath;
                schemaDoc_.SetDocumentGuid(rec->guid);
                schemaDoc_.SetDocumentName(ToUtf8GenericStr(rec->absolutePath.stem()));
                if (HasExternalRuntimeConnected()) {
                    (void)externalRuntimeBridge_->SyncLoadScene(rec->relativePath, false);
                }
                inspectorLocked_ = false;
                lockedInspectorEntityIds_.clear();
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                activeEditorMode_ = EditorContextMode::Scene;
                std::vector<bridge::SchemaTreeNode> tree;
                schemaDoc_.EnumerateTreeNodes(tree);
                selectedEntityId_ = tree.empty() ? 0u : tree.front().nodeId;
                selectedEntityIds_.clear();
                if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
                transactionBus_.Clear();
                autoSave_.SetActiveDocumentPath(rec->relativePath);
                autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
                OpenOrFocusDocumentTab(rec->absolutePath, DocumentAssetKind::Scene, true);
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
                SyncOutlinerToUi();
                SyncInspectorToUi();
                SyncSceneViewportOverlaysToUi();
                RenderSceneViewportAndPublishTexture();
                SyncUndoHistoryToUi();
                SyncAutoSaveToUi();
                SyncStatusBarToUi();
                return true;
            }
            return false;
        }
        if (rec->kind == AssetKind::Sequencer) {
            SnapshotCurrentDocumentBuffer();
            const std::string key = ToUtf8GenericStr(rec->absolutePath);
            const auto bufIt = seqBuffersByPath_.find(key);
            bool loadedOk = false;
            std::string seqErr;
            if (bufIt != seqBuffersByPath_.end() && !bufIt->second.empty()) {
                loadedOk = sequencerEditor_.LoadFromText(bufIt->second, &seqErr);
            }
            if (!loadedOk) {
                loadedOk = sequencerEditor_.LoadFromFile(rec->absolutePath, &seqErr);
                if (loadedOk) {
                    const std::string sTxt = sequencerEditor_.SerializeToText();
                    seqBuffersByPath_[key] = sTxt;
                    seqSavedBuffersByPath_[key] = sTxt;
                }
            }
            if (loadedOk) {
                activeSequencerPath_ = rec->absolutePath;
                if (seqSavedBuffersByPath_.find(key) == seqSavedBuffersByPath_.end()) {
                    seqSavedBuffersByPath_[key] = ReadFileUtf8(rec->absolutePath);
                }
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                activeEditorMode_ = EditorContextMode::Sequencer;
                OpenOrFocusDocumentTab(rec->absolutePath, DocumentAssetKind::Sequencer, true);
                SyncSequencerToUi();
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"animation"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
                SyncSequencerContextInspectorToUi();
                AppendConsoleLog(ConsoleSeverity::Info, "Sequencer", "Loaded clip: " + rec->relativePath);
                return true;
            }
            if (!seqErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Error, "Sequencer", seqErr);
            }
            return false;
        }
        if (rec->kind == AssetKind::Motion) {
            SnapshotCurrentDocumentBuffer();
            std::error_code eqEc;
            const bool sameActive = !activeMotionPath_.empty() && motionEditor_.IsLoaded() &&
                (rec->absolutePath == activeMotionPath_ ||
                 std::filesystem::equivalent(rec->absolutePath, activeMotionPath_, eqEc));
            if (sameActive) {
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                inspectorShowingMotionState_ = false;
                activeEditorMode_ = EditorContextMode::Motion;
                OpenOrFocusDocumentTab(rec->absolutePath, DocumentAssetKind::Motion, true);
                SyncMotionToUi();
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"animation"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
                return true;
            }
            const std::string mKey = ToUtf8GenericStr(rec->absolutePath);
            if (const auto bufIt = motionBuffersByPath_.find(mKey);
                bufIt != motionBuffersByPath_.end() && !bufIt->second.empty()) {
                motionEditor_.DetachLive();
                std::string ext = ToUtf8GenericStr(rec->absolutePath.extension());
                for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                const bool loadedFromBuf = (ext == ".anim2d")
                    ? motionEditor_.LoadAnim2dText(
                          std::string(bufIt->second.begin(), bufIt->second.end()),
                          nullptr)
                    : motionEditor_.LoadAmobBytes(bufIt->second.data(), bufIt->second.size(), 0u, 0u, nullptr);
                if (loadedFromBuf) {
                    activeMotionPath_ = rec->absolutePath;
                    inspectorShowingAsset_ = false;
                    inspectorShowingGraphNode_ = false;
                    inspectorShowingMotionState_ = false;
                    selectedSequencerKeys_.clear();
                    activeEditorMode_ = EditorContextMode::Motion;
                    motionStageMode_ = motionEditor_.IsAnim2d() ? MotionStageMode::Animate : MotionStageMode::Design;
                    if (motionEditor_.IsAnim2d()) motionToolId_ = "select";
                    AttachMotionPreviewWorld();
                    OpenOrFocusDocumentTab(rec->absolutePath, DocumentAssetKind::Motion, true);
                    SyncMotionToUi();
                    if (rootObj.valid()) {
                        (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                        (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"animation"}}}});
                        (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                    }
                    return true;
                }
            }
            return OpenMotionAssetFile(rec->absolutePath, true);
        }
        if (rec->kind == AssetKind::Material ||
            rec->kind == AssetKind::Texture ||
            rec->kind == AssetKind::Audio ||
            rec->kind == AssetKind::MeshGltf ||
            rec->kind == AssetKind::TileSet) {
            const std::filesystem::path absAsset = rec->absolutePath;
            if (!InspectAsset(rec->relativePath)) {
                return false;
            }
            OpenOrFocusDocumentTab(absAsset, DocumentAssetKind::AssetPreview, true);
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return true;
        }
        return false;
    });

    reg("instantiate_prefab", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec || rec->kind != AssetKind::Scene) return false;

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        (void)working.ParseFromText(before, nullptr);
        const std::string instName = ToUtf8GenericStr(rec->absolutePath.stem()) + "_" + std::to_string(working.NodeCount() + 1u);
        const std::uint64_t nid = working.CreateNode(instName, 0u);
        if (nid == 0u) return false;
        auto nodes = working.Nodes();
        for (auto& nr : nodes) {
            if (nr.meta.nodeId == nid) {
                nr.meta.isPrefabInstance = true;
                nr.meta.prefabPath = rec->relativePath;
                break;
            }
        }
        working.ReplaceAllNodes(std::move(nodes));
        const std::string after = working.SerializeToText();
        if (transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Instantiate Prefab " + rec->relativePath, before, after,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }))) {
            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = nid;
            selectedEntityIds_ = {nid};
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("enter_prefab_isolation", [this](const EditorCommandPayload& payload) {
        return EnterPrefabIsolationByPath(payload.assetPath);
    });

    reg("exit_prefab_isolation", [this](const EditorCommandPayload&) {
        return ExitPrefabIsolation(true);
    });

    // Profiler & Snapshot Rewind
    reg("profiler_capture", [this](const EditorCommandPayload&) {
        std::string snapErr;
        const bool ok = profiler_.CaptureDocumentSnapshot(
            schemaDoc_, frameCounter_, static_cast<double>(frameCounter_) / 60.0, &snapErr);
        if (!ok) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Profiler", snapErr);
        } else if (profiler_.SnapshotCount() > 0u) {
            currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
        }
        SyncProfilerToUi();
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostEnsureBottomDeckTabVisible",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"profiler"}}},
                 aero::UnifiedValue{false}});
        }
        return ok;
    });

    auto regRewind = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, op = cmdId](const EditorCommandPayload& payload) {
            if (profiler_.SnapshotCount() == 0u) return false;
            std::size_t targetIdx = currentRewindSnapshotIndex_;
            if (op == "profiler_rewind_prev") {
                targetIdx = (currentRewindSnapshotIndex_ > 0u) ? (currentRewindSnapshotIndex_ - 1u) : 0u;
            } else if (op == "profiler_rewind_latest") {
                targetIdx = profiler_.SnapshotCount() - 1u;
            } else {
                targetIdx = static_cast<std::size_t>(
                    std::clamp(payload.rewindIndex, 0, static_cast<int>(profiler_.SnapshotCount() - 1u)));
            }
            if (profiler_.RewindDocumentToSnapshotIndex(targetIdx, schemaDoc_, nullptr)) {
                currentRewindSnapshotIndex_ = targetIdx;
                SyncOutlinerToUi();
                SyncInspectorToUi();
                SyncProfilerToUi();
                return true;
            }
            return false;
        });
    };
    regRewind("profiler_rewind_prev");
    regRewind("profiler_rewind_latest");
    regRewind("profiler_rewind_index");

    reg("profiler_clear", [this](const EditorCommandPayload&) {
        profiler_.ClearSnapshots();
        currentRewindSnapshotIndex_ = 0u;
        diffBaselineSnapshotIndex_ = 0u;
        lastSnapshotDiff_ = {};
        SyncProfilerToUi();
        return true;
    });

    reg("profiler_set_baseline_a", [this](const EditorCommandPayload&) {
        if (profiler_.SnapshotCount() == 0u) return false;
        diffBaselineSnapshotIndex_ = std::min(currentRewindSnapshotIndex_, profiler_.SnapshotCount() - 1u);
        AppendConsoleLog(ConsoleSeverity::Info, "Profiler",
            "Set Snapshot Diff Baseline A = snapshot #" + std::to_string(diffBaselineSnapshotIndex_));
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            const std::string msg = "Baseline A set to snapshot #" + std::to_string(diffBaselineSnapshotIndex_) +
                " (Current #" + std::to_string(currentRewindSnapshotIndex_) + ")";
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetProfilerDiffReport",
                {aero::UnifiedValue{static_cast<std::int64_t>(diffBaselineSnapshotIndex_)},
                 aero::UnifiedValue{static_cast<std::int64_t>(currentRewindSnapshotIndex_)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
        SyncProfilerToUi();
        return true;
    });

    reg("profiler_diff_a_to_current", [this](const EditorCommandPayload&) {
        if (profiler_.SnapshotCount() == 0u) return false;
        const std::size_t maxIdx = profiler_.SnapshotCount() - 1u;
        const std::size_t idxA = std::min(diffBaselineSnapshotIndex_, maxIdx);
        const std::size_t idxB = std::min(currentRewindSnapshotIndex_, maxIdx);
        std::string diffErr;
        lastSnapshotDiff_ = profiler_.DiffSnapshots(idxA, idxB, &diffErr);
        std::string reportStr;
        if (!lastSnapshotDiff_.succeeded) {
            reportStr = "Snapshot Diff failed: " + (diffErr.empty() ? lastSnapshotDiff_.error : diffErr);
            AppendConsoleLog(ConsoleSeverity::Warn, "ProfilerDiff", reportStr);
        } else if (lastSnapshotDiff_.entityDiffs.empty()) {
            reportStr = "Snapshot Diff #" + std::to_string(idxA) + " (tick " + std::to_string(lastSnapshotDiff_.tickA) +
                ") -> #" + std::to_string(idxB) + " (tick " + std::to_string(lastSnapshotDiff_.tickB) + "): 0 changed nodes";
            AppendConsoleLog(ConsoleSeverity::Info, "ProfilerDiff", reportStr);
        } else {
            reportStr = "Snapshot Diff #" + std::to_string(idxA) + " (t" + std::to_string(lastSnapshotDiff_.tickA) +
                ") -> #" + std::to_string(idxB) + " (t" + std::to_string(lastSnapshotDiff_.tickB) + "): " +
                std::to_string(lastSnapshotDiff_.entityDiffs.size()) + " node(s) changed | ";
            for (std::size_t ei = 0; ei < lastSnapshotDiff_.entityDiffs.size(); ++ei) {
                const auto& ed = lastSnapshotDiff_.entityDiffs[ei];
                if (ei > 0) reportStr += " ; ";
                reportStr += ed.entityName + " [";
                for (std::size_t fi = 0; fi < ed.changedFields.size(); ++fi) {
                    const auto& fd = ed.changedFields[fi];
                    if (fi > 0) reportStr += ", ";
                    reportStr += fd.path + ": " + fd.beforeVal + " -> " + fd.afterVal;
                }
                reportStr += "]";
            }
            AppendConsoleLog(ConsoleSeverity::Info, "ProfilerDiff", reportStr);
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetProfilerDiffReport",
                {aero::UnifiedValue{static_cast<std::int64_t>(idxA)},
                 aero::UnifiedValue{static_cast<std::int64_t>(idxB)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{reportStr}}}});
        }
        return lastSnapshotDiff_.succeeded;
    });

    // Debugger Commands
    reg("dbg_toggle_breakpoint", [this](const EditorCommandPayload& payload) {
        const int line1 = payload.breakpointLine;
        if (line1 <= 0 || activeScriptPath_.empty()) return false;
        const std::string pathKey = ToUtf8GenericStr(activeScriptPath_);
        const bool added = debugger_.ToggleBreakpoint(pathKey, static_cast<std::size_t>(line1));
        SyncCodeBreakpointsToUi();
        SyncDebuggerToUi();
        if (added) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostEnsureBottomDeckTabVisible",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"debugger"}}},
                     aero::UnifiedValue{false}});
            }
        }
        AppendConsoleLog(ConsoleSeverity::Info, "Debugger",
            std::string(added ? "Set breakpoint " : "Removed breakpoint ") +
            ToUtf8GenericStr(activeScriptPath_.filename()) + ":" + std::to_string(line1));
        return true;
    });

    reg("dbg_sync_breakpoints", [this](const EditorCommandPayload& payload) {
        if (activeScriptPath_.empty()) return false;
        const std::string& csv = payload.breakpointLines;
        std::set<std::size_t> desired;
        std::size_t pos = 0;
        while (pos < csv.size()) {
            const std::size_t comma = csv.find(',', pos);
            const std::string tok = (comma == std::string::npos) ? csv.substr(pos) : csv.substr(pos, comma - pos);
            if (!tok.empty()) {
                const long ln = std::strtol(tok.c_str(), nullptr, 10);
                if (ln > 0) desired.insert(static_cast<std::size_t>(ln));
            }
            if (comma == std::string::npos) break;
            pos = comma + 1u;
        }
        const std::string pathKey = ToUtf8GenericStr(activeScriptPath_);
        const auto existing = debugger_.BreakpointsForFile(pathKey);
        std::set<std::size_t> current;
        for (const auto& bp : existing) current.insert(bp.line1Based);
        for (const auto ln : current) {
            if (desired.count(ln) == 0u) (void)debugger_.ToggleBreakpoint(pathKey, ln);
        }
        for (const auto ln : desired) {
            if (current.count(ln) == 0u) (void)debugger_.ToggleBreakpoint(pathKey, ln);
        }
        SyncDebuggerToUi();
        return true;
    });

    reg("dbg_continue", [this](const EditorCommandPayload&) {
        activeDebugExecutionLine_ = 0u;
        debugger_.Continue();
        if (ActiveRuntimeBridge().IsPaused()) ActiveRuntimeBridge().Pause(false);
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("dbg_pause", [this](const EditorCommandPayload&) {
        debugger_.Pause();
        if (ActiveRuntimeBridge().State() == bridge::RuntimeSessionState::Running) ActiveRuntimeBridge().Pause(true);
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    });

    auto regDbgStep = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, op = cmdId](const EditorCommandPayload&) {
            if (op == "dbg_step_over") debugger_.StepOver();
            else if (op == "dbg_step_into") debugger_.StepInto();
            else debugger_.StepOut();
            lastBpStopFrame_ = ~0ull;
            if (ActiveRuntimeBridge().IsRunning() && !debugger_.IsPaused()) {
                ActiveRuntimeBridge().StepSingleFrame(1.0f / 60.0f);
                DrainRuntimeDiagnosticsToConsole();
            }
            SyncInspectorToUi();
            SyncDebuggerToUi();
            SyncStatusBarToUi();
            return true;
        });
    };
    regDbgStep("dbg_step_over");
    regDbgStep("dbg_step_into");
    regDbgStep("dbg_step_out");

    reg("dbg_eval_watch", [this](const EditorCommandPayload& payload) {
        if (payload.watchExpr.empty()) return false;
        lastWatchExpression_ = payload.watchExpr;
        std::uint32_t frameId = lastDebugCallStack_.empty() ? 1u : lastDebugCallStack_.front().frameId;
        std::string evalErr;
        if (const auto val = debugger_.EvaluateWatch(payload.watchExpr, frameId, &evalErr)) {
            lastWatchResult_ = *val;
            debuggerWatchError_ = false;
        } else {
            bool foundLocal = false;
            for (const auto& loc : lastDebugLocals_) {
                if (loc.name == payload.watchExpr) {
                    lastWatchResult_ = loc.valueText;
                    debuggerWatchError_ = false;
                    foundLocal = true;
                    break;
                }
            }
            if (!foundLocal) {
                lastWatchResult_ = evalErr.empty() ? "<pending next breakpoint stop>" : evalErr;
                debuggerWatchError_ = !evalErr.empty();
            }
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDebugWatchResult",
                {aero::UnifiedValue{aero::StringValue{std::string_view{lastWatchExpression_}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{lastWatchResult_}}},
                 aero::UnifiedValue{debuggerWatchError_}});
        }
        AppendConsoleLog(debuggerWatchError_ ? ConsoleSeverity::Warn : ConsoleSeverity::Info,
            "Debugger", "Watch '" + lastWatchExpression_ + "' => " + lastWatchResult_);
        return true;
    });

    auto regDap = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, op = cmdId](const EditorCommandPayload& payload) {
            const bool shouldStart = (op == "dbg_start_dap") || (op == "dbg_toggle_dap" && !debugger_.IsDapServerRunning());
            if (shouldStart) {
                RefreshDebugProgramBinding();
                const std::uint16_t port = static_cast<std::uint16_t>(std::clamp(payload.dapPort, 0, 65535));
                std::string dapErr;
                const bool ok = debugger_.StartDapServer(port, "127.0.0.1", &dapErr);
                if (ok) {
                    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostEnsureBottomDeckTabVisible",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{"debugger"}}},
                             aero::UnifiedValue{false}});
                    }
                    AppendConsoleLog(ConsoleSeverity::Info, "DAP",
                        "Started embedded DAP TCP server on " + debugger_.DapBoundAddress() + ":" +
                        std::to_string(debugger_.DapBoundPort()));
                } else {
                    AppendConsoleLog(ConsoleSeverity::Error, "DAP", dapErr.empty() ? "Failed to start DAP server" : dapErr);
                }
                SyncDebuggerToUi();
                return ok;
            }
            debugger_.StopDapServer();
            AppendConsoleLog(ConsoleSeverity::Info, "DAP", "Stopped embedded DAP TCP server");
            SyncDebuggerToUi();
            return true;
        });
    };
    regDap("dbg_start_dap");
    regDap("dbg_stop_dap");
    regDap("dbg_toggle_dap");

    // Project Hub & Project Settings Commands
    reg("open_project_hub", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        SyncProjectHubToUi();
        return appHost_.InvokeScriptMethod(rootObj, "HostOpenProjectHub");
    });

    reg("hub_open_recent", [this](const EditorCommandPayload& payload) {
        std::string rawTarget = !payload.projectDir.empty() ? payload.projectDir : payload.textPayload;
        if (rawTarget.empty()) return false;
        std::filesystem::path targetDir = U8Path(rawTarget);
        std::error_code ec;
        if (std::filesystem::is_regular_file(targetDir, ec) && targetDir.extension() == ".aeroproj") {
            targetDir = targetDir.parent_path();
        }
        std::string err;
        const bool ok = OpenProject(targetDir, &err);
        if (ok) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseProjectHub");
            }
        } else {
            const std::string msg = err.empty() ? ("Project folder not found: " + rawTarget) : err;
            AppendConsoleLog(ConsoleSeverity::Error, "ProjectHub", msg);
            (void)InvokeShellMethod(appHost_, "HostSetProjectHubStatus",
                {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
        return ok;
    });

    reg("hub_open_folder", [this](const EditorCommandPayload& payload) {
        return ExecuteCommand("hub_open_recent", payload);
    });

    reg("hub_remove_recent", [this](const EditorCommandPayload& payload) {
        const std::string rawTarget = !payload.projectDir.empty() ? payload.projectDir : payload.textPayload;
        if (rawTarget.empty()) return false;
        const bool removed = projectHub_.RemoveRecentProject(U8Path(rawTarget));
        SyncProjectHubToUi();
        return removed;
    });

    reg("hub_browse_folder", [this](const EditorCommandPayload&) {
        if (config_.headless) return false;
#ifdef _WIN32
        std::filesystem::path pickedDir;
        HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        IFileOpenDialog* dlg = nullptr;
        HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg));
        if (SUCCEEDED(hr) && dlg != nullptr) {
            DWORD opts = 0;
            if (SUCCEEDED(dlg->GetOptions(&opts))) {
                (void)dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            }
            (void)dlg->SetTitle(L"Open AeroStudio Project Folder");
            HWND ownerHwnd = static_cast<HWND>(cursorManager_.AttachedWindowHandle());
            if (SUCCEEDED(dlg->Show(ownerHwnd))) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(dlg->GetResult(&item)) && item != nullptr) {
                    PWSTR pszPath = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath != nullptr) {
                        pickedDir = std::filesystem::path(pszPath);
                        CoTaskMemFree(pszPath);
                    }
                    item->Release();
                }
            }
            dlg->Release();
        }
        if (SUCCEEDED(hrCo)) {
            CoUninitialize();
        }
        if (pickedDir.empty()) return false;
        EditorCommandPayload openPl{};
        openPl.projectDir = ToUtf8GenericStr(pickedDir);
        return ExecuteCommand("hub_open_recent", openPl);
#else
        return false;
#endif
    });

    auto regHubCreate = [this, &reg](std::string cmdId, TemplateKind kind) {
        reg(std::move(cmdId), [this, kind](const EditorCommandPayload& payload) {
            std::string projName = payload.projectName.empty() ? std::string("NewAeroProject") : payload.projectName;
            std::filesystem::path dest = payload.projectDir.empty()
                ? (config_.studioRootDir / ".aerocache" / "projects" / projName)
                : std::filesystem::path(payload.projectDir);
            std::string err;
            const bool ok = CreateProjectFromTemplateAndOpen(dest, projName, kind, &err);
            if (!ok && !err.empty()) {
                AppendConsoleLog(ConsoleSeverity::Error, "ProjectHub", err);
            } else if (ok) {
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseProjectHub");
                }
                AppendConsoleLog(ConsoleSeverity::Info, "ProjectHub",
                    "Created & opened project '" + projName + "' at " + ToUtf8GenericStr(dest));
            }
            return ok;
        });
    };
    regHubCreate("hub_create_blank", TemplateKind::Blank);
    regHubCreate("hub_create_platformer2d", TemplateKind::Platformer2D);
    regHubCreate("hub_create_action3d", TemplateKind::Action3D);
    regHubCreate("hub_create_uiapp", TemplateKind::UiApp);

    reg("open_project_settings", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        SyncProjectSettingsToUi();
        return appHost_.InvokeScriptMethod(rootObj, "HostOpenProjectSettings");
    });

    reg("save_project_settings", [this](const EditorCommandPayload& payload) {
        if (!payload.projectName.empty() || payload.GetExtraBool("hasProjectName", false)) {
            if (!payload.projectName.empty()) projectSettings_.projectName = payload.projectName;
        }
        if (payload.GetExtraBool("hasStartupScene", false)) {
            projectSettings_.startupScenePath = payload.startupScene;
        } else if (!payload.startupScene.empty()) {
            projectSettings_.startupScenePath = payload.startupScene;
        }
        if (payload.extras.count("startupXaml") > 0u) {
            projectSettings_.startupXamlPath = payload.GetExtraString("startupXaml");
        }
        const std::string renderMode = payload.GetExtraString("renderMode");
        if (!renderMode.empty()) {
            projectSettings_.defaultRenderMode = renderMode;
            if (renderMode == "2D") {
                cameraOrtho2D_ = true;
                drawWorldGrid_ = true;
                if (!projectSettings_.capabilities.empty() && !projectSettings_.HasCapability("scene2d")) {
                    projectSettings_.capabilities.push_back("scene2d");
                }
            } else if (renderMode == "3D") {
                cameraOrtho2D_ = false;
                if (!projectSettings_.capabilities.empty() && !projectSettings_.HasCapability("scene3d")) {
                    projectSettings_.capabilities.push_back("scene3d");
                }
            }
            SyncEditorCameraToExternalHost();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
        }
        const std::string phys2D = payload.GetExtraString("physicsBackend2D");
        if (!phys2D.empty()) {
            projectSettings_.physicsBackend2D = phys2D;
        }
        const std::string phys3D = payload.GetExtraString("physicsBackend3D");
        if (!phys3D.empty()) {
            projectSettings_.physicsBackend3D = phys3D;
        }
        if (payload.GetExtraBool("hasUseOfpa", false) || payload.useOfpa) {
            projectSettings_.useTextOfpaShards = payload.useOfpa;
        }
        std::string err;
        const bool ok = SaveProjectSettings(&err);
        if (ok) {
            SyncProjectSettingsToUi();
            UpdateUiPreviewRunnerContext();
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseProjectSettings");
            }
        } else if (!err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "ProjectSettings", err);
        }
        return ok;
    });

    reg("proj_add_input_binding", [this](const EditorCommandPayload& payload) {
        const std::string actName = !payload.newInputAction.empty()
            ? payload.newInputAction
            : payload.GetExtraString("actionName", payload.textPayload);
        if (actName.empty()) return false;
        InputActionBinding b{};
        b.actionName = actName;
        b.axisName = payload.GetExtraString("axisName");
        b.axisScale = static_cast<float>(payload.GetExtraDouble("axisScale", 1.0));
        const std::string keysCsv = !payload.newInputKeys.empty()
            ? payload.newInputKeys
            : payload.GetExtraString("keys");
        std::size_t pos = 0;
        while (pos < keysCsv.size()) {
            const std::size_t comma = keysCsv.find(',', pos);
            std::string k = (comma == std::string::npos) ? keysCsv.substr(pos) : keysCsv.substr(pos, comma - pos);
            while (!k.empty() && k.front() == ' ') k.erase(k.begin());
            while (!k.empty() && k.back() == ' ') k.pop_back();
            if (!k.empty()) b.keys.push_back(std::move(k));
            if (comma == std::string::npos) break;
            pos = comma + 1u;
        }
        bool updatedExisting = false;
        for (auto& existing : projectSettings_.inputActions) {
            if (existing.actionName == b.actionName && existing.axisName == b.axisName &&
                std::fabs(existing.axisScale - b.axisScale) < 1e-4f) {
                for (const auto& nk : b.keys) {
                    if (std::find(existing.keys.begin(), existing.keys.end(), nk) == existing.keys.end()) {
                        existing.keys.push_back(nk);
                    }
                }
                updatedExisting = true;
                break;
            }
        }
        if (!updatedExisting) {
            projectSettings_.inputActions.push_back(std::move(b));
        }
        (void)SaveProjectSettings(nullptr);
        SyncProjectSettingsToUi();
        return true;
    });

    reg("proj_remove_input_binding", [this](const EditorCommandPayload& payload) {
        bool removed = false;
        if (payload.extras.count("index") > 0u) {
            const std::int64_t idx = payload.GetExtraInt("index", -1);
            if (idx >= 0 && static_cast<std::size_t>(idx) < projectSettings_.inputActions.size()) {
                projectSettings_.inputActions.erase(projectSettings_.inputActions.begin() + idx);
                removed = true;
            }
        }
        if (!removed) {
            const std::string actName = !payload.newInputAction.empty()
                ? payload.newInputAction
                : payload.GetExtraString("actionName", payload.textPayload);
            if (!actName.empty()) {
                const auto prevSz = projectSettings_.inputActions.size();
                projectSettings_.inputActions.erase(
                    std::remove_if(projectSettings_.inputActions.begin(), projectSettings_.inputActions.end(),
                        [&](const InputActionBinding& item) { return item.actionName == actName; }),
                    projectSettings_.inputActions.end());
                removed = projectSettings_.inputActions.size() != prevSz;
            }
        }
        if (!removed) return false;
        (void)SaveProjectSettings(nullptr);
        SyncProjectSettingsToUi();
        return true;
    });

    reg("proj_set_physics_layer", [this](const EditorCommandPayload& payload) {
        bool changed = false;
        const int idx = payload.physicsLayerIndex;
        if (idx >= 0 && static_cast<std::size_t>(idx) < PhysicsLayerConfig::kMaxLayers && !payload.physicsLayerName.empty()) {
            projectSettings_.physicsLayers.layerNames[static_cast<std::size_t>(idx)] = payload.physicsLayerName;
            changed = true;
        }
        if (payload.extras.count("layerA") > 0u && payload.extras.count("layerB") > 0u) {
            const std::int64_t la = payload.GetExtraInt("layerA", -1);
            const std::int64_t lb = payload.GetExtraInt("layerB", -1);
            if (la >= 0 && lb >= 0 &&
                static_cast<std::size_t>(la) < PhysicsLayerConfig::kMaxLayers &&
                static_cast<std::size_t>(lb) < PhysicsLayerConfig::kMaxLayers) {
                const bool collide = payload.extras.count("collide") > 0u
                    ? payload.GetExtraBool("collide", true)
                    : payload.boolVal;
                projectSettings_.physicsLayers.SetLayersCollide(
                    static_cast<std::size_t>(la),
                    static_cast<std::size_t>(lb),
                    collide);
                changed = true;
            }
        }
        if (changed) {
            (void)SaveProjectSettings(nullptr);
            SyncProjectSettingsToUi();
            return true;
        }
        return false;
    });

    // Self-Hosted Editor Plugins
    reg("plugin_rescan", [this](const EditorCommandPayload&) {
        const bool hadPluginsBefore = !pluginRegistry_.PluginSummaries().empty();
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        ScanAndLoadEditorPlugins();
        SyncPluginsToUi();
        if (hadPluginsBefore) {
            (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterHotReload);
        }
        return true;
    });

    auto handlePluginResult = [this](std::string_view label) -> bool {
        for (const auto& line : lastPluginResult_.logs) {
            AppendConsoleLog(ConsoleSeverity::Info, "Plugin", line);
        }
        if (lastPluginResult_.budgetExceeded) {
            AppendConsoleLog(ConsoleSeverity::Error, "PluginTrap",
                "Plugin '" + std::string(label) + "' trapped on instruction budget: " + lastPluginResult_.error);
        } else if (lastPluginResult_.permissionDenied || lastPluginResult_.sandboxViolation) {
            AppendConsoleLog(ConsoleSeverity::Error, "PluginSandbox",
                "Plugin '" + std::string(label) + "' blocked by sandbox: " + lastPluginResult_.error);
        } else if (!lastPluginResult_.succeeded) {
            AppendConsoleLog(ConsoleSeverity::Error, "Plugin",
                "Plugin '" + std::string(label) + "' failed: " + lastPluginResult_.error);
        } else {
            std::string summary = "Executed plugin '" + std::string(label) + "'";
            if (!lastPluginResult_.returnValueText.empty()) {
                summary += " => " + lastPluginResult_.returnValueText;
            }
            AppendConsoleLog(ConsoleSeverity::Info, "Plugin", summary);
        }
        return lastPluginResult_.succeeded;
    };

    commandBus_.RegisterPrefixHandler("plugin_run:", [this, handlePluginResult](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 11u) return false;
        const std::string_view menuPath = cmdId.substr(11u);
        lastPluginResult_ = pluginRegistry_.ExecuteMenuItem(menuPath);
        return handlePluginResult(menuPath);
    });

    commandBus_.RegisterPrefixHandler("plugin_toolbar:", [this, handlePluginResult](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 15u) return false;
        const std::string_view btnId = cmdId.substr(15u);
        lastPluginResult_ = pluginRegistry_.ExecuteToolbarButton(btnId);
        return handlePluginResult(btnId);
    });

    auto pluginContextHandler = [this, handlePluginResult](std::size_t prefixLen, std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= prefixLen) return false;
        const std::string_view rest = cmdId.substr(prefixLen);
        std::string_view target;
        std::string_view key = rest;
        if (const std::size_t bar = rest.find('|'); bar != std::string_view::npos) {
            target = rest.substr(0, bar);
            key = rest.substr(bar + 1u);
        }
        std::vector<realscript::runtime::Value> args;
        if (!payload.assetPath.empty()) {
            args.push_back(realscript::runtime::Value{payload.assetPath});
        } else if (payload.entityId != 0u) {
            args.push_back(realscript::runtime::Value{static_cast<std::int64_t>(payload.entityId)});
        } else if (selectedEntityId_ != 0u) {
            args.push_back(realscript::runtime::Value{static_cast<std::int64_t>(selectedEntityId_)});
        }
        lastPluginResult_ = pluginRegistry_.ExecuteContextMenuItem(target, key, args);
        return handlePluginResult(key);
    };
    commandBus_.RegisterPrefixHandler("plugin_ctx:", [pluginContextHandler](std::string_view cmdId, const EditorCommandPayload& payload) {
        return pluginContextHandler(11u, cmdId, payload);
    });
    commandBus_.RegisterPrefixHandler("plugin_context:", [pluginContextHandler](std::string_view cmdId, const EditorCommandPayload& payload) {
        return pluginContextHandler(15u, cmdId, payload);
    });
    commandBus_.RegisterPrefixHandler("plugin_import:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 14u) return false;
        std::string_view sv = cmdId.substr(14u);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1u);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1u);
        if (sv.empty()) return false;
        const std::string relPath(sv);
        lastPluginResult_ = pluginRegistry_.InvokeAssetImporter(relPath);
        for (const auto& l : lastPluginResult_.logs) {
            AppendConsoleLog(ConsoleSeverity::Info, "Plugin", l);
        }
        if (!lastPluginResult_.succeeded) {
            AppendConsoleLog(
                ConsoleSeverity::Error,
                "PluginImporter",
                lastPluginResult_.error.empty() ? ("Failed to import asset: " + relPath) : lastPluginResult_.error);
            return false;
        }
        (void)pluginRegistry_.DispatchLifecycleEvent(
            PluginLifecycleEvent::OnAssetImported,
            {realscript::runtime::Value{relPath}});
        if (!assetDb_.ProjectRoot().empty()) {
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            (void)assetDb_.ScanWorkspace();
            if (wasWatching) assetDb_.StartBackgroundWatcher();
        }
        SyncAssetBrowserToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("open_plugin_manager", [this](const EditorCommandPayload&) {
        SyncPluginsToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Plugins",
            "Opened Plugin Manager (" + std::to_string(pluginRegistry_.PluginSummaries().size()) + " package(s))");
        return true;
    });

    commandBus_.RegisterPrefixHandler("plugin_reload:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 14u) return false;
        const std::string_view pid = cmdId.substr(14u);
        (void)RedockShellPane(pid);
        for (const auto& ep : pluginRegistry_.EditorPanes()) {
            if (ep.pluginId == pid) (void)RedockShellPane(ep.paneId);
        }
        std::vector<std::string> diags;
        const bool ok = pluginRegistry_.ReloadPlugin(pid, &diags);
        for (const auto& d : diags) {
            AppendConsoleLog(ok ? ConsoleSeverity::Info : ConsoleSeverity::Warn, "PluginReload", d);
        }
        assetDb_.ClearCustomExtensions();
        for (const auto& imp : pluginRegistry_.AssetImporters()) {
            assetDb_.RegisterCustomExtension(imp.extension, imp.pluginId);
        }
        SyncPluginsToUi();
        return ok;
    });

    commandBus_.RegisterPrefixHandler("plugin_unload:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 14u) return false;
        const std::string_view pid = cmdId.substr(14u);
        for (const auto& ep : pluginRegistry_.EditorPanes()) {
            if (ep.pluginId == pid) (void)RedockShellPane(ep.paneId);
        }
        const bool ok = pluginRegistry_.UnloadPlugin(pid, true);
        assetDb_.ClearCustomExtensions();
        for (const auto& imp : pluginRegistry_.AssetImporters()) {
            assetDb_.RegisterCustomExtension(imp.extension, imp.pluginId);
        }
        SyncPluginsToUi();
        return ok;
    });

    commandBus_.RegisterPrefixHandler("focus_pane:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 11u) return false;
        const std::string_view paneId = cmdId.substr(11u);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostFocusPane",
                {aero::UnifiedValue{aero::StringValue{paneId}}});
            return true;
        }
        return false;
    });

    // Sequencer Commands (auto-routes to MotionAuthoringController when in Motion mode)
    reg("seq_play", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            motionEditor_.Play();
            SyncMotionPlaybackTickToUi();
            return true;
        }
        sequencerEditor_.Play();
        SyncSequencerToUi();
        return true;
    });
    reg("seq_pause", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            motionEditor_.Pause();
            SyncMotionPlaybackTickToUi();
            return true;
        }
        sequencerEditor_.Pause();
        SyncSequencerToUi();
        return true;
    });
    reg("seq_stop", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            motionEditor_.Stop();
            SyncMotionPlaybackTickToUi();
            (void)RenderMotionViewportAndPublishTexture();
            return true;
        }
        sequencerEditor_.Stop();
        sequencerEditor_.Seek(0.0, [this](std::uint64_t eid, std::string_view path, float val) {
            ApplyTimelineSampleToSchema(eid, path, val);
        });
        SyncInspectorToUi();
        SyncSequencerToUi();
        return true;
    });
    auto seqSeekHandler = [this](const EditorCommandPayload& payload) {
        const float seekT = payload.extras.count("timeSec")
            ? static_cast<float>(payload.GetExtraDouble("timeSec", payload.sequencerTime))
            : payload.sequencerTime;
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const bool ok = motionEditor_.ScrubActiveClip(seekT, nullptr);
            if (ok) {
                SyncMotionPlaybackTickToUi();
                (void)RenderMotionViewportAndPublishTexture();
            }
            return ok;
        }
        const float targetTime = std::clamp(
            seekT, 0.0f, static_cast<float>(sequencerEditor_.Clip().Duration()));
        sequencerEditor_.Seek(
            static_cast<double>(targetTime),
            [this](std::uint64_t eid, std::string_view path, float val) {
                ApplyTimelineSampleToSchema(eid, path, val);
            });
        SyncInspectorToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        return true;
    };
    reg("seq_seek", seqSeekHandler);
    reg("seq_scrub", seqSeekHandler);
    auto addPosXKeyHandler = [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            if (tracks.empty()) return false;
            std::uint32_t trLocal = std::min<std::uint32_t>(
                motionEditor_.ActiveLocalTrackIndex(), static_cast<std::uint32_t>(tracks.size() - 1u));
            if (motionEditor_.IsAnim2d() && payload.extras.count("trackIndex")) {
                trLocal = static_cast<std::uint32_t>(std::clamp<std::int64_t>(
                    payload.GetExtraInt("trackIndex", 0), 0, static_cast<std::int64_t>(tracks.size() - 1u)));
            }
            const auto& tr = tracks[trLocal];
            const float tSec = payload.extras.count("timeSec")
                ? static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime()))
                : motionEditor_.CurrentTime();
            float val = payload.floatVal;
            if (!payload.extras.count("value") && payload.floatVal == 0.0f) {
                const auto existingKeys = motionEditor_.GetTrackKeyframes(tr.globalIndex);
                if (!existingKeys.empty()) {
                    val = existingKeys.back().scalarValue;
                    for (const auto& ek : existingKeys) {
                        if (ek.timeSec <= tSec + 1e-4f) val = ek.scalarValue;
                    }
                }
            }
            motion_editor_keyframe_t kf{};
            kf.time_sec = std::max(0.0f, tSec);
            kf.scalar_value = val;
            kf.interp_kind = static_cast<std::uint8_t>(payload.GetExtraInt("interpKind", 0));
            std::uint32_t addedGlobal = 0u;
            const bool ok = motionEditor_.AddKeyframe(tr.globalIndex, kf, &addedGlobal);
            if (ok) {
                if (motionEditor_.IsAnim2d() && trLocal == 0u) {
                    const std::uint32_t insertedFr = addedGlobal & 0xFFFu;
                    (void)motionEditor_.ScrubActiveClip(
                        motionEditor_.Anim2dFrameStartTime(motionEditor_.ActiveClipIndex(), insertedFr), nullptr);
                }
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return ok;
        }
        std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        std::string propPath = !payload.propPath.empty() ? payload.propPath : std::string("Transform/Position.X");
        float val = payload.floatVal;
        bool hasVal = payload.extras.count("value") || payload.floatVal != 0.0f;
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        if ((eid == 0u || payload.extras.count("trackIdx")) && !tracks.empty()) {
            const std::size_t trIdx = payload.extras.count("trackIdx")
                ? static_cast<std::size_t>(std::clamp<std::int64_t>(
                    payload.GetExtraInt("trackIdx", 0), 0, static_cast<std::int64_t>(tracks.size() - 1u)))
                : std::min<std::size_t>(activeSequencerTrackIdx_, tracks.size() - 1u);
            eid = tracks[trIdx].targetEntityId;
            propPath = tracks[trIdx].componentPropPath;
            if (!hasVal) {
                val = tracks[trIdx].Evaluate(sequencerEditor_.CurrentTime());
                hasVal = true;
            }
        }
        if (eid == 0u && !hasVal) return false;
        if (!hasVal) {
            StudioVec3 pos{};
            if (FindNodeLocalPosition(eid, pos)) {
                val = pos.x;
            }
        }
        const bool ok = sequencerEditor_.AddOrUpdateFloatKey(
            eid,
            propPath,
            sequencerEditor_.CurrentTime(),
            val,
            KeyframeInterpMode::Linear);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncSequencerToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    };
    reg("seq_add_key_pos_x", addPosXKeyHandler);
    reg("seq_add_key", addPosXKeyHandler);
    reg("motion_add_key", [this, addPosXKeyHandler](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        if (activeEditorMode_ != EditorContextMode::Motion) {
            activeEditorMode_ = EditorContextMode::Motion;
        }
        return addPosXKeyHandler(payload);
    });
    reg("seq_add_track", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto nodes = motionEditor_.GetNodes();
            if (nodes.empty()) return false;
            std::uint32_t targetNode = payload.extras.count("nodeIndex")
                ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
                : motionEditor_.SelectedNodeIndex();
            if (targetNode >= nodes.size()) {
                targetNode = (nodes.size() > 1u) ? 1u : 0u;
            }
            const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
            const auto tracks = motionEditor_.GetClipTracks(clipIdx);
            std::uint16_t propTarget = static_cast<std::uint16_t>(
                std::max<std::int64_t>(0, payload.GetExtraInt("propTarget", 0)));
            if (propTarget == 0u) {
                const bool targetIsSlot = (targetNode < nodes.size() && nodes[targetNode].kind == 4u);
                static constexpr std::uint16_t kMotionPropCandidatesDefault[] = {1u, 2u, 3u, 4u, 5u, 8u, 11u, 40u};
                static constexpr std::uint16_t kMotionPropCandidatesSlot[] = {40u, 1u, 2u, 3u, 4u, 5u, 8u, 11u};
                const std::uint16_t* cands = targetIsSlot ? kMotionPropCandidatesSlot : kMotionPropCandidatesDefault;
                constexpr std::size_t kCandCount = 8u;
                for (std::size_t ci = 0u; ci < kCandCount; ++ci) {
                    const std::uint16_t cand = cands[ci];
                    const bool used = std::any_of(tracks.begin(), tracks.end(), [&](const MotionTrackView& t) {
                        return t.targetNodeIndex == targetNode && t.propTarget == cand;
                    });
                    if (!used) {
                        propTarget = cand;
                        break;
                    }
                }
                if (propTarget == 0u) {
                    for (std::uint32_t ni = 0u; ni < static_cast<std::uint32_t>(nodes.size()); ++ni) {
                        for (std::size_t ci = 0u; ci < kCandCount; ++ci) {
                            const std::uint16_t cand = cands[ci];
                            const bool used = std::any_of(tracks.begin(), tracks.end(), [&](const MotionTrackView& t) {
                                return t.targetNodeIndex == ni && t.propTarget == cand;
                            });
                            if (!used) {
                                targetNode = ni;
                                propTarget = cand;
                                break;
                            }
                        }
                        if (propTarget != 0u) break;
                    }
                }
                if (propTarget == 0u) propTarget = targetIsSlot ? 40u : 1u;
            }
            std::uint32_t newGlobalIdx = MOTION_EDITOR_INVALID_INDEX;
            if (!motionEditor_.AddTrack(clipIdx, targetNode, propTarget, &newGlobalIdx)) {
                return false;
            }
            const auto updatedTracks = motionEditor_.GetClipTracks(clipIdx);
            for (const auto& t : updatedTracks) {
                if (t.globalIndex == newGlobalIdx) {
                    (void)motionEditor_.SelectLocalTrack(t.localIndex);
                    break;
                }
            }
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
            return true;
        }
        std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        const auto& existingTracks = sequencerEditor_.Clip().floatTracks;
        if (eid == 0u) {
            if (!existingTracks.empty()) {
                eid = existingTracks.front().targetEntityId;
            } else {
                std::vector<bridge::SchemaTreeNode> tree;
                schemaDoc_.EnumerateTreeNodes(tree);
                eid = tree.empty() ? 1u : tree.front().nodeId;
            }
        }
        std::string propPath = !payload.propPath.empty() ? payload.propPath : payload.GetExtraString("propPath");
        if (propPath.empty()) {
            static constexpr const char* kSeqPropCandidates[] = {
                "Transform/Position.X",
                "Transform/Position.Y",
                "Transform/Position.Z",
                "Transform/Rotation.X",
                "Transform/Rotation.Y",
                "Transform/Rotation.Z",
                "Transform/Scale.X",
                "Transform/Scale.Y",
                "Transform/Scale.Z"
            };
            for (const char* cand : kSeqPropCandidates) {
                if (sequencerEditor_.FindFloatTrackIndex(eid, cand) < 0) {
                    propPath = cand;
                    break;
                }
            }
            if (propPath.empty()) {
                propPath = "Transform/Custom." + std::to_string(existingTracks.size() + 1u);
            }
        }
        std::size_t newIdx = 0u;
        if (!sequencerEditor_.AddFloatTrack(eid, propPath, &newIdx)) {
            return false;
        }
        activeSequencerTrackIdx_ = newIdx;
        transactionBus_.BreakCoalesceChain();
        SyncSequencerToUi();
        SyncSequencerContextInspectorToUi();
        SyncUndoHistoryToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_toggle_autokey", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionEditor_.SetAutoKeyEnabled(!motionEditor_.IsAutoKeyEnabled());
        SyncMotionTimelineToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Motion",
            motionEditor_.IsAutoKeyEnabled() ? "Motion Auto-Key Recording ENABLED" : "Motion Auto-Key Recording DISABLED");
        return true;
    });
    reg("seq_toggle_autokey", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            motionEditor_.SetAutoKeyEnabled(!motionEditor_.IsAutoKeyEnabled());
            SyncMotionTimelineToUi();
            AppendConsoleLog(
                ConsoleSeverity::Info,
                "Motion",
                motionEditor_.IsAutoKeyEnabled() ? "Motion Auto-Key Recording ENABLED" : "Motion Auto-Key Recording DISABLED");
            return true;
        }
        sequencerEditor_.SetAutoKeyEnabled(!sequencerEditor_.IsAutoKeyEnabled());
        SyncSequencerToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Sequencer",
            sequencerEditor_.IsAutoKeyEnabled() ? "Auto-Key Recording ENABLED" : "Auto-Key Recording DISABLED");
        return true;
    });
    reg("animation_toggle_rec", [this](const EditorCommandPayload& payload) {
        auto resolveRecTarget = [&payload](bool current) -> bool {
            if (payload.extras.count("enabled") > 0u) {
                return payload.GetExtraBool("enabled", !current);
            }
            if (payload.extras.count("hasBoolVal") > 0u) {
                return payload.boolVal;
            }
            if (payload.boolVal) {
                return true;
            }
            return !current;
        };
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const bool next = resolveRecTarget(motionEditor_.IsAutoKeyEnabled());
            motionEditor_.SetAutoKeyEnabled(next);
            SyncMotionToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(
                ConsoleSeverity::Info,
                "Motion",
                next ? "Motion Auto-Key Recording ENABLED" : "Motion Auto-Key Recording DISABLED");
            return true;
        }
        if (activeEditorMode_ == EditorContextMode::Xaml) {
            xamlStoryboardRecEnabled_ = resolveRecTarget(xamlStoryboardRecEnabled_);
            SyncStatusBarToUi();
            AppendConsoleLog(
                ConsoleSeverity::Info,
                "XAML",
                xamlStoryboardRecEnabled_ ? "XAML Storyboard Recording ENABLED" : "XAML Storyboard Recording DISABLED");
            return true;
        }
        const bool next = resolveRecTarget(sequencerEditor_.IsAutoKeyEnabled());
        sequencerEditor_.SetAutoKeyEnabled(next);
        SyncSequencerToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Sequencer",
            next ? "Auto-Key Recording ENABLED" : "Auto-Key Recording DISABLED");
        return true;
    });
    reg("seq_add_event", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
            motion_editor_event_key_t ev{};
            ev.time_sec = payload.extras.count("timeSec")
                ? static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime()))
                : motionEditor_.CurrentTime();
            ev.event_id = static_cast<std::int32_t>(payload.GetExtraInt("eventId", 1));
            ev.int_arg = static_cast<std::int32_t>(payload.GetExtraInt("intArg", 0));
            ev.float_arg = static_cast<float>(payload.GetExtraDouble("floatArg", 0.0));
            const std::string evName = !payload.textPayload.empty() ? payload.textPayload : "OnMotionEvent";
            std::snprintf(ev.name, sizeof(ev.name), "%s", evName.c_str());
            const std::string evArg = payload.GetExtraString("stringArg");
            std::snprintf(ev.string_arg, sizeof(ev.string_arg), "%s", evArg.c_str());
            const bool ok = motionEditor_.AddEventKey(clipIdx, ev, nullptr);
            if (ok) {
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Added motion event key: " + evName);
            }
            return ok;
        }
        std::string scriptType = "Script";
        std::string methodName = "OnSequenceEvent";
        if (selectedEntityId_ != 0u) {
            if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
                for (const auto& cid : tn->attachedCardIds) {
                    if (cid.find("::") != std::string::npos || cid.find('.') != std::string::npos) {
                        scriptType = cid;
                        break;
                    }
                }
            }
        }
        if (!payload.textPayload.empty()) {
            const std::size_t sep = payload.textPayload.find("::");
            if (sep != std::string::npos) {
                scriptType = payload.textPayload.substr(0u, sep);
                methodName = payload.textPayload.substr(sep + 2u);
            } else {
                methodName = payload.textPayload;
            }
        }
        const bool ok = sequencerEditor_.AddScriptEventKey(
            sequencerEditor_.CurrentTime(), selectedEntityId_, scriptType, methodName, {});
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncSequencerToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Sequencer", "Added event key: " + scriptType + "::" + methodName);
        }
        return ok;
    });
    reg("seq_save", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            return SaveActiveMotion(nullptr);
        }
        return SaveActiveSequencer(nullptr);
    });
    reg("seq_toggle_cam_lock", [this](const EditorCommandPayload&) {
        seqStageCamLocked_ = !seqStageCamLocked_;
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetSequencerStageState",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sequencerEditor_.Clip().Name()}}},
                 aero::UnifiedValue{seqStageCamLocked_},
                 aero::UnifiedValue{sequencerEditor_.IsPlaying()}});
        }
        return true;
    });

    auto parseKeyframeRefs = [this](const EditorCommandPayload& payload) -> std::vector<KeyframeRef> {
        std::vector<KeyframeRef> out;
        std::string spec = payload.GetExtraString("keys");
        if (spec.empty()) spec = payload.textPayload;
        if (!spec.empty()) {
            std::size_t pos = 0u;
            while (pos < spec.size()) {
                const std::size_t sep = spec.find_first_of(";,", pos);
                const std::string item = spec.substr(pos, sep == std::string::npos ? std::string::npos : sep - pos);
                const std::size_t colon = item.find(':');
                if (colon != std::string::npos) {
                    const std::size_t ti = static_cast<std::size_t>(std::max(0, std::atoi(item.substr(0u, colon).c_str())));
                    const std::size_t ki = static_cast<std::size_t>(std::max(0, std::atoi(item.substr(colon + 1u).c_str())));
                    out.push_back(KeyframeRef{ti, ki});
                } else if (!item.empty() && std::isdigit(static_cast<unsigned char>(item.front()))) {
                    const std::size_t ki = static_cast<std::size_t>(std::max(0, std::atoi(item.c_str())));
                    out.push_back(KeyframeRef{activeSequencerTrackIdx_, ki});
                }
                if (sep == std::string::npos) break;
                pos = sep + 1u;
            }
        }
        if (out.empty() && payload.extras.count("keyIdx")) {
            const std::size_t ti = static_cast<std::size_t>(std::max<std::int64_t>(
                0, payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(activeSequencerTrackIdx_))));
            const std::size_t ki = static_cast<std::size_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyIdx", 0)));
            out.push_back(KeyframeRef{ti, ki});
        }
        if (out.empty()) {
            out = selectedSequencerKeys_;
        }
        return out;
    };

    reg("seq_select_track", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const int idx = static_cast<int>(payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(std::lround(payload.floatVal))));
            const bool ok = motionEditor_.SelectLocalTrack(static_cast<std::uint32_t>(std::max(0, idx)));
            SyncMotionToUi();
            return ok;
        }
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        if (tracks.empty()) return false;
        const int idx = static_cast<int>(payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(std::lround(payload.floatVal))));
        activeSequencerTrackIdx_ = static_cast<std::size_t>(std::clamp(idx, 0, static_cast<int>(tracks.size()) - 1));
        selectedSequencerKeys_.clear();
        SyncSequencerToUi();
        return true;
    });

    // AeroMotion Authoring Commands (backed by MotionAuthoringController / MotionEditor_* C99 LivePatch ABI)
    reg("motion_open", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        std::filesystem::path target = U8Path(payload.assetPath);
        if (const auto* rec = assetDb_.FindByRelativePath(payload.assetPath)) {
            target = rec->absolutePath;
        } else if (!target.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            target = assetDb_.ProjectRoot() / target;
        }
        return OpenMotionAssetFile(target, true);
    });
    reg("motion_play", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        if (motionEditor_.IsScrubPoseActive()) {
            const auto clips = motionEditor_.GetClips();
            const std::uint32_t clipIdx = motionEditor_.ScrubClipIndex();
            if (clipIdx < clips.size() && clips[clipIdx].loopMode == 0u &&
                clips[clipIdx].durationSec > 1e-4f &&
                motionEditor_.CurrentTime() >= clips[clipIdx].durationSec - 1e-4f) {
                (void)motionEditor_.ScrubClip(clipIdx, 0.0f, nullptr);
            }
            motionScrubForceSeek_ = true;
        }
        motionEditor_.Play();
        SyncMotionScrubNodePlayback(false);
        SyncMotionPlaybackTickToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_pause", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionEditor_.Pause();
        SyncMotionScrubNodePlayback(false);
        SyncMotionPlaybackTickToUi();
        return true;
    });
    reg("motion_stop", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionEditor_.Stop();
        motionScrubForceSeek_ = true;
        SyncMotionScrubNodePlayback(true);
        SyncMotionPlaybackTickToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_scrub", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t clipIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        const float targetTime = payload.extras.count("timeSec")
            ? static_cast<float>(payload.GetExtraDouble("timeSec", 0.0))
            : ((payload.sequencerTime != 0.0f || payload.floatVal == 0.0f)
                ? payload.sequencerTime
                : payload.floatVal);
        const std::uint32_t prevFrame = motionEditor_.IsAnim2d()
            ? motionEditor_.Anim2dFrameIndexAtTime(clipIdx, motionEditor_.CurrentTime())
            : 0u;
        motionScrubForceSeek_ = true;
        const bool ok = motionEditor_.ScrubClip(clipIdx, targetTime, nullptr);
        if (ok) {
            SyncMotionPlaybackTickToUi();
            if (motionEditor_.IsAnim2d() &&
                motionEditor_.Anim2dFrameIndexAtTime(clipIdx, motionEditor_.CurrentTime()) != prevFrame) {
                SyncInspectorToUi();
            }
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_select_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t clipIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        motionScrubForceSeek_ = true;
        const bool ok = motionEditor_.SelectClip(clipIdx);
        if (ok) {
            if (motionEditor_.IsAnim2d() && !payload.GetExtraBool("keepStage", false)) {
                motionStageMode_ = MotionStageMode::Animate;
                anim2dCanvasKind_ = "clip";
                anim2dSelectedFocusKind_ = "clip";
                inspectorShowingMotionState_ = false;
            }
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_select_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t trackIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("trackIndex", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        const bool ok = motionEditor_.SelectLocalTrack(trackIdx);
        if (ok) SyncMotionToUi();
        return ok;
    });
    reg("motion_select_layer", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t layerIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        const bool ok = motionEditor_.SelectLayer(layerIdx);
        if (ok) SyncMotionToUi();
        return ok;
    });
    reg("motion_set_input", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string name = !payload.propPath.empty() ? payload.propPath : payload.GetExtraString("name");
        bool ok = false;
        if (!name.empty()) {
            ok = motionEditor_.SetInputFloatByName(name, payload.floatVal);
        } else {
            const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("inputIndex", 0)));
            ok = motionEditor_.SetInputFloat(idx, payload.floatVal);
        }
        if (ok) {
            SyncMotionToUi();
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_fire_trigger", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string name = !payload.signalName.empty() ? payload.signalName : payload.textPayload;
        bool ok = false;
        if (!name.empty()) {
            ok = motionEditor_.FireTriggerByName(name);
        } else {
            const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("inputIndex", 0)));
            ok = motionEditor_.FireTrigger(idx);
        }
        if (ok) {
            (void)motionEditor_.Step(1.0f / 60.0f, nullptr);
            SyncMotionToUi();
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_force_state", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t layerIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t selFallback = (motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX)
            ? motionEditor_.SelectedStateIndex()
            : 0u;
        const std::uint32_t stateIdx = payload.extras.count("stateIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("stateIndex", 0)))
            : selFallback;
        const float blendSec = static_cast<float>(payload.GetExtraDouble("blendSec", 0.15));
        const bool ok = motionEditor_.ForceStateTransition(layerIdx, stateIdx, blendSec);
        if (ok) {
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
        }
        return ok;
    });
    reg("motion_patch_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t kfIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("keyframeGlobalIndex", 0)));
        motion_editor_keyframe_t kf{};
        if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), kfIdx, &kf) != MOTION_EDITOR_OK) {
            return false;
        }
        if (payload.extras.count("timeSec")) {
            kf.time_sec = static_cast<float>(payload.GetExtraDouble("timeSec", kf.time_sec));
        }
        if (payload.extras.count("value") || payload.floatVal != 0.0f) {
            kf.scalar_value = static_cast<float>(payload.GetExtraDouble("value", payload.floatVal));
        }
        if (payload.extras.count("interpKind")) {
            kf.interp_kind = static_cast<std::uint8_t>(payload.GetExtraInt("interpKind", kf.interp_kind));
        }
        if (payload.extras.count("p0")) kf.p0 = static_cast<float>(payload.GetExtraDouble("p0", kf.p0));
        if (payload.extras.count("p1")) kf.p1 = static_cast<float>(payload.GetExtraDouble("p1", kf.p1));
        if (payload.extras.count("p2")) kf.p2 = static_cast<float>(payload.GetExtraDouble("p2", kf.p2));
        if (payload.extras.count("p3")) kf.p3 = static_cast<float>(payload.GetExtraDouble("p3", kf.p3));
        const bool ok = motionEditor_.PatchKeyframe(kfIdx, kf, payload.GetExtraString("mergeKey"));
        if (ok) {
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_set_keyframe_easing", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t kfIdx = MOTION_EDITOR_INVALID_INDEX;
        if (payload.extras.count("keyframeGlobalIndex")) {
            kfIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyframeGlobalIndex", 0)));
        } else {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            if (tracks.empty()) return false;
            const std::uint32_t trLocal = static_cast<std::uint32_t>(
                std::clamp<std::int64_t>(
                    payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(motionEditor_.ActiveLocalTrackIndex())),
                    0,
                    static_cast<std::int64_t>(tracks.size() - 1u)));
            const auto keys = motionEditor_.GetTrackKeyframes(tracks[trLocal].globalIndex);
            if (keys.empty()) return false;
            const std::size_t keyLocal = static_cast<std::size_t>(
                std::clamp<std::int64_t>(payload.GetExtraInt("keyIdx", 0), 0, static_cast<std::int64_t>(keys.size() - 1u)));
            kfIdx = keys[keyLocal].globalIndex;
        }
        motion_editor_keyframe_t kf{};
        if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), kfIdx, &kf) != MOTION_EDITOR_OK) {
            return false;
        }
        const double rawP0 = payload.GetExtraDouble("p0", kf.p0);
        const double rawP1 = payload.GetExtraDouble("p1", kf.p1);
        const double rawP2 = payload.GetExtraDouble("p2", kf.p2);
        const double rawP3 = payload.GetExtraDouble("p3", kf.p3);
        if (!std::isfinite(rawP0) || !std::isfinite(rawP1) || !std::isfinite(rawP2) || !std::isfinite(rawP3)) {
            return false;
        }
        kf.interp_kind = static_cast<std::uint8_t>(std::clamp<std::int64_t>(
            payload.GetExtraInt("interpKind", kf.interp_kind), 0, 4));
        kf.p0 = std::clamp(static_cast<float>(rawP0), 0.0f, 1.0f);
        kf.p1 = std::clamp(static_cast<float>(rawP1), -2.0f, 3.0f);
        kf.p2 = std::clamp(static_cast<float>(rawP2), 0.0f, 1.0f);
        kf.p3 = std::clamp(static_cast<float>(rawP3), -2.0f, 3.0f);
        const bool ok = motionEditor_.PatchKeyframe(kfIdx, kf, payload.GetExtraString("mergeKey", "Motion.Easing"));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_patch_track_spring", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t trGlobal = MOTION_EDITOR_INVALID_INDEX;
        if (payload.extras.count("trackGlobalIndex")) {
            trGlobal = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("trackGlobalIndex", 0)));
        } else {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            if (tracks.empty()) return false;
            const std::uint32_t trLocal = static_cast<std::uint32_t>(
                std::clamp<std::int64_t>(
                    payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(motionEditor_.ActiveLocalTrackIndex())),
                    0,
                    static_cast<std::int64_t>(tracks.size() - 1u)));
            trGlobal = tracks[trLocal].globalIndex;
        }
        motion_editor_track_info_t tinfo{};
        if (MotionEditor_GetTrackInfo(motionEditor_.SessionHandle(), trGlobal, &tinfo) != MOTION_EDITOR_OK) {
            return false;
        }
        const float stiffness = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("stiffness", tinfo.spring_stiffness)));
        const float damping = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("damping", tinfo.spring_damping)));
        const float mass = std::max(0.05f, static_cast<float>(payload.GetExtraDouble("mass", tinfo.spring_mass > 0.01f ? tinfo.spring_mass : 1.0f)));
        const bool ok = motionEditor_.PatchTrackSpring(trGlobal, stiffness, damping, mass, payload.GetExtraString("mergeKey"));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_event", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t clipIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        motion_editor_event_key_t ev{};
        ev.time_sec = payload.extras.count("timeSec")
            ? static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime()))
            : (payload.sequencerTime > 0.0f ? payload.sequencerTime : motionEditor_.CurrentTime());
        ev.event_id = static_cast<std::int32_t>(payload.GetExtraInt("eventId", 1));
        ev.int_arg = static_cast<std::int32_t>(payload.GetExtraInt("intArg", 0));
        ev.float_arg = static_cast<float>(payload.GetExtraDouble("floatArg", 0.0));
        const std::string evName = !payload.textPayload.empty() ? payload.textPayload : "OnMotionEvent";
        std::snprintf(ev.name, sizeof(ev.name), "%s", evName.c_str());
        const std::string evArg = payload.GetExtraString("stringArg");
        std::snprintf(ev.string_arg, sizeof(ev.string_arg), "%s", evArg.c_str());
        const bool ok = motionEditor_.AddEventKey(clipIdx, ev, nullptr);
        if (ok) {
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_event", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t clipIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        const std::uint32_t evIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("eventIndex", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        const bool ok = motionEditor_.RemoveEventKey(clipIdx, evIdx);
        if (ok) {
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_collider", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        if (motionEditor_.IsAnim2d()) {
            aero_engine::anim2d::Anim2DMountDef m{};
            m.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Hurtbox");
            m.kind = static_cast<aero_engine::anim2d::Anim2DMountKind>(std::clamp<std::int64_t>(payload.GetExtraInt("role", 1), 0, 3));
            m.shape = aero_engine::anim2d::Anim2DColliderShape::Aabb;
            m.halfW = static_cast<float>(payload.GetExtraDouble("halfW", 0.45));
            m.halfH = static_cast<float>(payload.GetExtraDouble("halfH", 0.55));
            std::uint32_t idx = 0u;
            const bool ok = motionEditor_.AddMountAnim2D(motionEditor_.ActiveClipIndex(), m, &idx);
            if (ok) {
                anim2dSelectedFocusKind_ = "mount";
                anim2dSelectedMountIdx_ = static_cast<std::int32_t>(idx);
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return ok;
        }
        motion_editor_collider_t col{};
        col.bone_node_index = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("boneNodeIndex", 0)));
        col.shape = static_cast<std::uint8_t>(payload.GetExtraInt("shape", 1)); // OBB default
        col.role = static_cast<std::uint8_t>(payload.GetExtraInt("role", 0));   // Hitbox default
        col.layer_mask = static_cast<std::uint16_t>(payload.GetExtraInt("layerMask", 1));
        col.offset_x = static_cast<float>(payload.GetExtraDouble("offsetX", 0.0));
        col.offset_y = static_cast<float>(payload.GetExtraDouble("offsetY", 0.0));
        col.half_w = static_cast<float>(payload.GetExtraDouble("halfW", 24.0));
        col.half_h = static_cast<float>(payload.GetExtraDouble("halfH", 16.0));
        col.rotation_rad = static_cast<float>(payload.GetExtraDouble("rotationRad", 0.0));
        const std::string colName = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Hitbox");
        std::snprintf(col.name, sizeof(col.name), "%s", colName.c_str());
        std::uint32_t outColIdx = 0u;
        const bool ok = motionEditor_.AddCollider(col, &outColIdx);
        if (ok) {
            if (motionEditor_.IsAnim2d()) {
                anim2dSelectedFocusKind_ = "mount";
                anim2dSelectedMountIdx_ = static_cast<std::int32_t>(outColIdx);
            }
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_export_amob", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::filesystem::path target = payload.assetPath.empty() ? activeMotionPath_ : U8Path(payload.assetPath);
        if (!target.empty() && !target.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            target = assetDb_.ProjectRoot() / target;
        }
        std::string saveErr;
        const bool ok = motionEditor_.SaveAmobFile(target, &saveErr);
        if (ok) {
            activeMotionPath_ = motionEditor_.ActiveFilePath();
            AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Exported .amob: " + ToUtf8GenericStr(activeMotionPath_.filename()));
        } else {
            AppendConsoleLog(ConsoleSeverity::Error, "Motion", saveErr.empty() ? "Failed to export .amob" : saveErr);
        }
        return ok;
    });
    reg("motion_select_node", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::int64_t rawNodeIdx = 0;
        if (payload.extras.count("nodeIndex")) {
            rawNodeIdx = payload.GetExtraInt("nodeIndex", 0);
        } else if ((payload.entityId & kMotionOutlinerIdMask) != 0u) {
            rawNodeIdx = static_cast<std::int64_t>(payload.entityId & ~kMotionOutlinerIdMask);
        } else {
            rawNodeIdx = static_cast<std::int64_t>(std::lround(payload.floatVal));
        }

        if (motionEditor_.IsAnim2d()) {
            inspectorShowingMotionState_ = false;
            if (rawNodeIdx == -2000) {
                anim2dSelectedFocusKind_ = "material";
                (void)motionEditor_.SelectNode(0u);
            } else if (rawNodeIdx == -2001) {
                anim2dSelectedFocusKind_ = "controller";
                (void)motionEditor_.SelectNode(0u);
                if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && !a2->controllerScript.empty()) {
                    EditorCommandPayload openPl;
                    openPl.assetPath = a2->controllerScript;
                    if (!ExecuteCommand("open_asset", openPl) && !assetDb_.ProjectRoot().empty()) {
                        std::filesystem::path p = U8Path(a2->controllerScript);
                        if (!p.is_absolute()) p = (assetDb_.ProjectRoot() / p).lexically_normal();
                        std::error_code ec;
                        if (std::filesystem::is_regular_file(p, ec)) {
                            activeEditorMode_ = EditorContextMode::Script;
                            OpenScriptInTab(p, true);
                        }
                    }
                }
            } else if (rawNodeIdx >= 10000) {
                const auto ci = static_cast<std::uint32_t>(rawNodeIdx - 10000);
                if (ci != motionEditor_.ActiveClipIndex()) (void)motionEditor_.SelectClip(ci);
                anim2dSelectedFocusKind_ = "clip";
                (void)motionEditor_.SelectNode(0u);
            } else {
                anim2dSelectedFocusKind_ = "actor";
                (void)motionEditor_.SelectNode(0u);
            }
            SyncMotionToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncStatusBarToUi();
            return true;
        }

        std::uint32_t nodeIdx = 0u;
        if (rawNodeIdx <= -1000) {
            const std::uint32_t colIdx = static_cast<std::uint32_t>(-1000 - rawNodeIdx);
            const auto cols = motionEditor_.GetColliders();
            if (colIdx < cols.size()) {
                nodeIdx = cols[colIdx].boneNodeIndex;
            }
        } else {
            nodeIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, rawNodeIdx));
        }
        const bool alreadySelected =
            (motionEditor_.SelectedNodeIndex() == nodeIdx) &&
            !inspectorShowingMotionState_ &&
            !inspectorShowingAsset_;
        const bool ok = motionEditor_.SelectNode(nodeIdx);
        if (ok && !alreadySelected) {
            inspectorShowingMotionState_ = false;
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_patch_node", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t nodeIdx = payload.extras.count("nodeIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
            : motionEditor_.SelectedNodeIndex();
        const auto nodes = motionEditor_.GetNodes();
        if (nodeIdx >= nodes.size()) return false;
        const auto& nd = nodes[nodeIdx];
        constexpr float kDegToRad = 3.14159265f / 180.0f;
        const float x = static_cast<float>(payload.GetExtraDouble("x", nd.x));
        const float y = static_cast<float>(payload.GetExtraDouble("y", nd.y));
        const float rot = payload.extras.count("rotationDeg")
            ? static_cast<float>(payload.GetExtraDouble("rotationDeg", 0.0)) * kDegToRad
            : static_cast<float>(payload.GetExtraDouble("rotationRad", nd.rotationRad));
        const float sx = static_cast<float>(payload.GetExtraDouble("scaleX", nd.scaleX));
        const float sy = static_cast<float>(payload.GetExtraDouble("scaleY", nd.scaleY));
        const float op = std::clamp(static_cast<float>(payload.GetExtraDouble("opacity", nd.opacity)), 0.0f, 1.0f);
        const bool hidden = payload.GetExtraBool("hidden", nd.hidden);
        const bool ok = motionEditor_.PatchNodeRestTransform(
            nodeIdx, x, y, rot, sx, sy, op, hidden, payload.GetExtraString("mergeKey"));
        if (ok) {
            if (motionEditor_.IsAutoKeyEnabled()) {
                (void)motionEditor_.AutoKeyNodeTransform(nodeIdx, motionEditor_.CurrentTime());
                SyncMotionTimelineToUi();
            }
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_toggle_node_hidden", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t rawNode = payload.extras.count("nodeIndex")
            ? payload.GetExtraInt("nodeIndex", -1)
            : static_cast<std::int64_t>(motionEditor_.SelectedNodeIndex());
        if (motionEditor_.IsAnim2d()) return false;
        const std::uint32_t nodeIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, rawNode));
        const auto nodes = motionEditor_.GetNodes();
        if (nodeIdx >= nodes.size()) return false;
        const auto& nd = nodes[nodeIdx];
        const bool ok = motionEditor_.PatchNodeRestTransform(
            nodeIdx, nd.x, nd.y, nd.rotationRad, nd.scaleX, nd.scaleY, nd.opacity, !nd.hidden);
        if (ok) {
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_node", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint8_t kind = static_cast<std::uint8_t>(
            std::clamp<std::int64_t>(payload.GetExtraInt("kind", 1), 0, 8));
        const std::string name = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", kind == 1u ? "Bone" : (kind == 2u ? "Shape" : "Group"));
        std::uint32_t parentIdx = 0u;
        if (payload.extras.count("parentNodeIndex")) {
            parentIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("parentNodeIndex", 0)));
        } else if (motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX) {
            parentIdx = motionEditor_.SelectedNodeIndex();
        }
        const float x = static_cast<float>(payload.GetExtraDouble("x", 0.0));
        const float y = static_cast<float>(payload.GetExtraDouble("y", 0.0));
        const float boneLen = static_cast<float>(payload.GetExtraDouble("boneLength", 36.0));
        const bool ok = motionEditor_.AddNode(parentIdx, kind, name, x, y, boneLen, nullptr);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_ik", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        bool ok = false;
        if (payload.extras.count("upperNodeIndex") &&
            payload.extras.count("lowerNodeIndex") &&
            payload.extras.count("targetNodeIndex")) {
            const std::uint32_t upper = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("upperNodeIndex", 0)));
            const std::uint32_t lower = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("lowerNodeIndex", 0)));
            const std::uint32_t target = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("targetNodeIndex", 0)));
            const float strength = static_cast<float>(payload.GetExtraDouble("strength", 1.0));
            ok = motionEditor_.AddIkConstraint(upper, lower, target, strength, nullptr);
        } else {
            const std::uint32_t baseNode = payload.extras.count("nodeIndex")
                ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
                : motionEditor_.SelectedNodeIndex();
            ok = motionEditor_.CreateAndBindIkRig(baseNode, nullptr);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_delete_node", [this, pruneSelectedSequencerKeys](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t rawIdx = payload.extras.count("nodeIndex")
            ? payload.GetExtraInt("nodeIndex", -1)
            : (motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX
                ? static_cast<std::int64_t>(motionEditor_.SelectedNodeIndex())
                : -1);
        bool ok = false;
        if (motionEditor_.IsAnim2d()) {
            ok = false;
        } else if (rawIdx <= -1000) {
            const std::uint32_t colIdx = static_cast<std::uint32_t>(-1000 - rawIdx);
            ok = motionEditor_.RemoveCollider(colIdx);
        } else if (rawIdx >= 0) {
            ok = motionEditor_.RemoveNode(static_cast<std::uint32_t>(rawIdx));
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            inspectorShowingMotionState_ = false;
            anim2dSelectedFocusKind_.clear();
            pruneSelectedSequencerKeys();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_rename_node", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t rawIdx = payload.extras.count("nodeIndex")
            ? payload.GetExtraInt("nodeIndex", -1)
            : (motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX
                ? static_cast<std::int64_t>(motionEditor_.SelectedNodeIndex())
                : -1);
        const std::string nextName = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name");
        if (nextName.empty()) return false;
        bool ok = false;
        if (rawIdx <= -1000) {
            const std::uint32_t colIdx = static_cast<std::uint32_t>(-1000 - rawIdx);
            motion_editor_collider_t col{};
            bool gotCol = false;
            if (motionEditor_.IsAnim2d()) {
                const auto cols = motionEditor_.GetColliders();
                if (colIdx < cols.size()) {
                    const auto& c = cols[colIdx];
                    col.index = c.index;
                    col.bone_node_index = c.boneNodeIndex;
                    col.shape = c.shape;
                    col.role = c.role;
                    col.layer_mask = c.layerMask;
                    col.offset_x = c.offsetX;
                    col.offset_y = c.offsetY;
                    col.half_w = c.halfW;
                    col.half_h = c.halfH;
                    col.rotation_rad = c.rotationRad;
                    gotCol = true;
                }
            } else {
                gotCol = (MotionEditor_GetColliderInfo(motionEditor_.SessionHandle(), colIdx, &col) == MOTION_EDITOR_OK);
            }
            if (gotCol) {
                std::snprintf(col.name, sizeof(col.name), "%s", nextName.c_str());
                ok = motionEditor_.PatchCollider(colIdx, col);
            }
        } else if (rawIdx >= 0) {
            ok = motionEditor_.RenameNode(static_cast<std::uint32_t>(rawIdx), nextName);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            SyncMotionTimelineToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_reparent_bone", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t childIdx = payload.extras.count("nodeIndex")
            ? payload.GetExtraInt("nodeIndex", -1)
            : static_cast<std::int64_t>(payload.entityId);
        const std::int64_t parentIdx = payload.extras.count("parentNodeIndex")
            ? payload.GetExtraInt("parentNodeIndex", -1)
            : static_cast<std::int64_t>(payload.parentEntityId);
        if (childIdx <= 0 || parentIdx < 0 || childIdx == parentIdx) return false;
        const bool ok = motionEditor_.ReparentNode(
            static_cast<std::uint32_t>(childIdx),
            static_cast<std::uint32_t>(parentIdx));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    auto handleToggleSplitRs = [this](const EditorCommandPayload& payload) -> bool {
        if (activeEditorMode_ == EditorContextMode::AssetPreview) {
            return false;
        }
        std::filesystem::path restoredFromScriptPath;
        if (activeEditorMode_ == EditorContextMode::Script) {
            OpenDocumentTab visualTab{};
            bool foundVisual = false;
            auto trySelectRel = [&](std::string_view rel) {
                if (rel.empty() || foundVisual) return;
                for (const auto& t : openDocumentTabs_) {
                    if (t.relPath == rel && t.assetKind != DocumentAssetKind::Script &&
                        t.assetKind != DocumentAssetKind::AssetPreview) {
                        visualTab = t;
                        foundVisual = true;
                        break;
                    }
                }
            };
            auto trySelectAbs = [&](const std::filesystem::path& absP, DocumentAssetKind kind) {
                if (absP.empty() || foundVisual) return;
                std::error_code eqEc;
                for (const auto& t : openDocumentTabs_) {
                    if (t.assetKind == kind &&
                        (t.absPath == absP || (!t.absPath.empty() && std::filesystem::equivalent(t.absPath, absP, eqEc)))) {
                        visualTab = t;
                        foundVisual = true;
                        return;
                    }
                }
                visualTab.relPath = RelativeProjectPath(absP);
                visualTab.absPath = absP;
                visualTab.assetKind = kind;
                visualTab.displayName = ToUtf8GenericStr(absP.filename());
                foundVisual = true;
            };
            trySelectRel(lastVisualDocumentRelPath_);
            trySelectAbs(activeXamlPath_, DocumentAssetKind::Xaml);
            trySelectAbs(activeMotionPath_, DocumentAssetKind::Motion);
            trySelectAbs(activeSequencerPath_, DocumentAssetKind::Sequencer);
            trySelectAbs(activeGraphPath_, DocumentAssetKind::Graph);
            trySelectAbs(activeScenePath_, DocumentAssetKind::Scene);
            if (!foundVisual) {
                for (auto it = openDocumentTabs_.rbegin(); it != openDocumentTabs_.rend(); ++it) {
                    if (it->assetKind != DocumentAssetKind::Script &&
                        it->assetKind != DocumentAssetKind::AssetPreview) {
                        visualTab = *it;
                        foundVisual = true;
                        break;
                    }
                }
            }
            if (!foundVisual) {
                return false;
            }
            restoredFromScriptPath = activeScriptPath_;
            if (!RestoreDocumentFromTab(visualTab, true)) {
                return false;
            }
        }
        const std::string requestedPath = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (companionSplitActive_ && requestedPath.empty() && !payload.GetExtraBool("forceOpen", false)) {
            companionSplitActive_ = false;
            companionScriptPath_.clear();
            SyncCompanionScriptSplitToUi(false, {});
            return true;
        }

        std::string suggestedRel;
        std::filesystem::path targetRs;
        if (!requestedPath.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(requestedPath)) {
                targetRs = rec->absolutePath;
            } else if (!assetDb_.ProjectRoot().empty()) {
                std::error_code ec;
                const auto cand = assetDb_.ProjectRoot() / U8Path(requestedPath);
                if (std::filesystem::exists(cand, ec)) targetRs = cand;
            }
        } else {
            targetRs = ResolveCompanionScriptForActiveDocument(&suggestedRel);
            if (targetRs.empty() && !restoredFromScriptPath.empty()) {
                std::error_code ec;
                if (std::filesystem::exists(restoredFromScriptPath, ec)) {
                    targetRs = restoredFromScriptPath;
                }
            }
        }

        if (targetRs.empty() && payload.GetExtraBool("createIfMissing", false) && !assetDb_.ProjectRoot().empty()) {
            if (suggestedRel.empty()) suggestedRel = "scripts/CompanionScript.rs";
            realscript::text::AssetGuid guid{};
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, suggestedRel, "component", &guid, nullptr);
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            if (created) {
                targetRs = assetDb_.ProjectRoot() / U8Path(suggestedRel);
                SyncAssetBrowserToUi();
            }
        }

        if (targetRs.empty()) {
            companionSplitActive_ = true;
            companionScriptPath_.clear();
            SyncCompanionScriptSplitToUi(true, suggestedRel);
            AppendConsoleLog(ConsoleSeverity::Info, "Script", "No companion .rs found; prompt shown to create or select");
            return true;
        }

        SnapshotCurrentDocumentBuffer();
        companionSplitActive_ = true;
        companionScriptPath_ = targetRs;
        activeScriptPath_ = targetRs;
        SyncCompanionScriptSplitToUi(false, {});
        SyncScriptTabsToUi();
        SyncCodeBreakpointsToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Script", "Opened companion split: " + ToUtf8GenericStr(targetRs.filename()));
        return true;
    };
    reg("toggle_split_rs", handleToggleSplitRs);
    reg("split_companion_script", handleToggleSplitRs);

    reg("save_companion_script", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        std::string code = payload.textPayload;
        if (code.empty() && rootObj.valid()) {
            aero::UnifiedValue bufVal{};
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, code);
            }
        }
        return SaveCompanionScript(code);
    });
    reg("create_companion_script", [this](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        std::string rel = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (rel.empty()) {
            (void)ResolveCompanionScriptForActiveDocument(&rel);
        }
        if (rel.empty()) rel = "scripts/CompanionScript.rs";
        realscript::text::AssetGuid guid{};
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, rel, "component", &guid, nullptr);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (!created) return false;
        SyncAssetBrowserToUi();
        companionSplitActive_ = true;
        companionScriptPath_ = assetDb_.ProjectRoot() / U8Path(rel);
        activeScriptPath_ = companionScriptPath_;
        SyncCompanionScriptSplitToUi(false, {});
        SyncScriptTabsToUi();
        SyncCodeBreakpointsToUi();
        return true;
    });
    reg("select_companion_script", [this](const EditorCommandPayload& payload) {
        const std::string target = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (target.empty()) return false;
        EditorCommandPayload pl{};
        pl.assetPath = target;
        pl.SetExtraBool("forceOpen", true);
        return ExecuteCommand("toggle_split_rs", pl);
    });
    reg("motion_import_rive", [this](const EditorCommandPayload& payload) {
        const std::string srcStr = !payload.assetPath.empty()
            ? payload.assetPath
            : (!payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("sourcePath"));
        if (srcStr.empty()) return false;
        const std::string targetFolder = payload.GetExtraString("targetFolder", "Motion");
        const bool openAfter = payload.GetExtraBool("openAfterImport", true);
        return ImportExternalMotionFile(U8Path(srcStr), targetFolder, openAfter, nullptr);
    });
    reg("motion_cycle_clip", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        const auto clips = motionEditor_.GetClips();
        if (clips.empty()) return false;
        const std::uint32_t nextIdx = (motionEditor_.ActiveClipIndex() + 1u) % static_cast<std::uint32_t>(clips.size());
        motionScrubForceSeek_ = true;
        const bool ok = motionEditor_.SelectClip(nextIdx);
        if (ok) {
            selectedSequencerKeys_.clear();
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_cycle_layer", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        const auto sum = motionEditor_.GetSummary();
        if (sum.layerCount == 0u) return false;
        const std::uint32_t nextLayer = (motionEditor_.ActiveLayerIndex() + 1u) % sum.layerCount;
        const bool ok = motionEditor_.SelectLayer(nextLayer);
        if (ok) {
            motionEditor_.ClearStateSelection();
            inspectorShowingMotionState_ = false;
            SyncMotionToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_transition", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t layerIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t fromIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("fromStateIndex", 0)));
        const std::uint32_t toIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("toStateIndex", 1)));
        const float dur = static_cast<float>(payload.GetExtraDouble("durationSec", 0.15));
        const bool ok = motionEditor_.AddStateTransition(layerIdx, fromIdx, toIdx, dur, nullptr);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionStateMachineToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_transition", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t trIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("transitionGlobalIndex", 0)));
        const bool ok = motionEditor_.RemoveStateTransition(trIdx);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionStateMachineToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    auto parseMotionSmStateId = [](std::string_view id, std::uint32_t& outLayer, std::uint32_t& outState) -> bool {
        if (id.rfind("sm_l", 0u) != 0u) return false;
        const std::size_t sPos = id.find("_s", 4u);
        if (sPos == std::string_view::npos || sPos <= 4u || sPos + 2u >= id.size()) return false;
        const std::string lStr(id.substr(4u, sPos - 4u));
        const std::string sStr(id.substr(sPos + 2u));
        outLayer = static_cast<std::uint32_t>(std::strtoul(lStr.c_str(), nullptr, 10));
        outState = static_cast<std::uint32_t>(std::strtoul(sStr.c_str(), nullptr, 10));
        return true;
    };
    reg("motion_sm_select_state", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::string primary = !payload.graphNodeId.empty() ? payload.graphNodeId : payload.textPayload;
        if (primary.empty()) primary = payload.GetExtraString("stateId");
        std::uint32_t lIdx = motionEditor_.ActiveLayerIndex(), sIdx = MOTION_EDITOR_INVALID_INDEX;
        if (parseMotionSmStateId(primary, lIdx, sIdx)) {
            (void)motionEditor_.SelectLayer(lIdx);
            if (motionEditor_.SelectState(sIdx)) {
                motionScrubForceSeek_ = true;
                inspectorShowingMotionState_ = true;
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                selectedSequencerKeys_.clear();
                SyncMotionStateMachineToUi();
                SyncMotionTimelineToUi();
                SyncMotionPlaybackTickToUi();
                SyncInspectorToUi();
                (void)RenderMotionViewportAndPublishTexture();
                SyncStatusBarToUi();
                return true;
            }
        } else if (payload.extras.count("stateIndex")) {
            sIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("stateIndex", 0)));
            if (motionEditor_.SelectState(sIdx)) {
                motionScrubForceSeek_ = true;
                inspectorShowingMotionState_ = true;
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                selectedSequencerKeys_.clear();
                SyncMotionStateMachineToUi();
                SyncMotionTimelineToUi();
                SyncMotionPlaybackTickToUi();
                SyncInspectorToUi();
                (void)RenderMotionViewportAndPublishTexture();
                SyncStatusBarToUi();
                return true;
            }
        }
        motionEditor_.ClearStateSelection();
        inspectorShowingMotionState_ = false;
        SyncMotionStateMachineToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("motion_sm_move_state", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string sid = !payload.graphNodeId.empty() ? payload.graphNodeId : payload.GetExtraString("stateId");
        std::uint32_t lIdx = 0u, sIdx = 0u;
        if (!parseMotionSmStateId(sid, lIdx, sIdx)) return false;
        const float nx = static_cast<float>(payload.GetExtraDouble("x", payload.pointerX));
        const float ny = static_cast<float>(payload.GetExtraDouble("y", payload.pointerY));
        motionEditor_.SetStateGraphNodePosition(lIdx, sIdx, nx, ny);
        SyncMotionStateMachineToUi();
        return true;
    });
    reg("motion_sm_connect", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t fL = 0u, fS = 0u, tL = 0u, tS = 0u;
        if (parseMotionSmStateId(payload.graphFromNode, fL, fS) &&
            parseMotionSmStateId(payload.graphToNode, tL, tS) &&
            fL == tL && fS != tS) {
            const float dur = static_cast<float>(payload.GetExtraDouble("durationSec", 0.15));
            const bool ok = motionEditor_.AddStateTransition(fL, fS, tS, dur, nullptr);
            if (ok) {
                transactionBus_.BreakCoalesceChain();
                SyncMotionStateMachineToUi();
                SyncInspectorToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return ok;
        }
        return false;
    });
    reg("motion_sm_add_and_connect", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t fL = 0u, fS = 0u;
        if (!parseMotionSmStateId(payload.graphFromNode, fL, fS)) return false;
        const float nx = static_cast<float>(payload.GetExtraDouble("x", payload.pointerX));
        const float ny = static_cast<float>(payload.GetExtraDouble("y", payload.pointerY));
        std::uint32_t newStateIdx = MOTION_EDITOR_INVALID_INDEX;
        const std::string stName = "State_" + std::to_string(fS + 1u) + "_Next";
        if (!motionEditor_.AddState(fL, stName, motionEditor_.ActiveClipIndex(), 3u, &newStateIdx) ||
            newStateIdx == MOTION_EDITOR_INVALID_INDEX) {
            return false;
        }
        motionEditor_.SetStateGraphNodePosition(fL, newStateIdx, nx, ny);
        (void)motionEditor_.AddStateTransition(fL, fS, newStateIdx, 0.15f, nullptr);
        (void)motionEditor_.SelectLayer(fL);
        (void)motionEditor_.SelectState(newStateIdx);
        inspectorShowingMotionState_ = true;
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        transactionBus_.BreakCoalesceChain();
        SyncMotionStateMachineToUi();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_sm_disconnect", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t fL = 0u, fS = 0u, tL = 0u, tS = 0u;
        if (parseMotionSmStateId(payload.graphFromNode, fL, fS) &&
            parseMotionSmStateId(payload.graphToNode, tL, tS) &&
            fL == tL) {
            const auto trans = motionEditor_.GetLayerTransitions(fL);
            for (const auto& tr : trans) {
                if (tr.fromStateIndex == fS && tr.toStateIndex == tS) {
                    const bool ok = motionEditor_.RemoveStateTransition(tr.globalIndex);
                    if (ok) {
                        transactionBus_.BreakCoalesceChain();
                        SyncMotionStateMachineToUi();
                        SyncInspectorToUi();
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                    }
                    return ok;
                }
            }
        }
        return false;
    });
    reg("motion_toggle_ik_mode", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionIkModeEnabled_ = !motionIkModeEnabled_;
        if (!motionIkModeEnabled_) {
            motionEditor_.ClearAllIkTargetOverrides();
        }
        SyncMotionToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_set_ik_target", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t nodeIdx = payload.extras.count("nodeIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
            : motionEditor_.SelectedNodeIndex();
        const float x = static_cast<float>(payload.GetExtraDouble("x", payload.pointerX));
        const float y = static_cast<float>(payload.GetExtraDouble("y", payload.pointerY));
        const bool ok = motionEditor_.SetIkTargetOverride(nodeIdx, x, y);
        if (ok) {
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_clear_ik_overrides", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionEditor_.ClearAllIkTargetOverrides();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_create_new", [this](const EditorCommandPayload& payload) {
        const std::string folder = payload.GetExtraString("targetFolder", "Motion");
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name");
        const float w = static_cast<float>(payload.GetExtraDouble("width", 512.0));
        const float h = static_cast<float>(payload.GetExtraDouble("height", 512.0));
        const bool openAfter = payload.GetExtraBool("openAfterCreate", true);
        return CreateNewMotionAsset(folder, name, w, h, openAfter, nullptr);
    });
    reg("motion_create_anim2d", [this](const EditorCommandPayload& payload) {
        const std::string folder = payload.GetExtraString("targetFolder", "anims");
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name");
        const float ppu = static_cast<float>(payload.GetExtraDouble("ppu", 100.0));
        const float fps = static_cast<float>(payload.GetExtraDouble("fps", 12.0));
        const bool openAfter = payload.GetExtraBool("openAfterCreate", true);
        return CreateNewAnim2dAsset(folder, name, ppu, fps, openAfter, nullptr);
    });
    reg("motion_set_dir32", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::int32_t d = static_cast<std::int32_t>(payload.GetExtraInt("dir", static_cast<std::int64_t>(std::lround(payload.floatVal))));
        if (!motionEditor_.SetAnim2DDirectionIndex(d)) return false;
        SyncMotionStageToUi();
        SyncMotionTimelineToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_toggle_turntable", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        if (payload.extras.count("enabled")) {
            anim2dTurntableActive_ = payload.GetExtraBool("enabled", !anim2dTurntableActive_);
        } else {
            anim2dTurntableActive_ = !anim2dTurntableActive_;
        }
        anim2dTurntableAccumSec_ = 0.0f;
        SyncMotionStageToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("anim2d_select_visual_frame", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::int32_t vtIdx = static_cast<std::int32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)));
        const std::int32_t fi = static_cast<std::int32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("frameIndex", 0)));
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = vtIdx;
        anim2dSelectedVisualFrameIdx_ = fi;
        const float startSec = motionEditor_.Anim2dFrameStartTime(ci, static_cast<std::uint32_t>(fi), static_cast<std::uint32_t>(vtIdx));
        (void)motionEditor_.ScrubActiveClip(startSec + 0.0005f, nullptr);
        SyncMotionTimelineToUi();
        SyncMotionPlaybackTickToUi();
        SyncAnim2dAtlasSlicesToUi();
        SyncInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_toggle_preview_flipx", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        if (payload.extras.count("flipX")) {
            anim2dPreviewFlipX_ = payload.GetExtraBool("flipX", !anim2dPreviewFlipX_);
        } else {
            anim2dPreviewFlipX_ = !anim2dPreviewFlipX_;
        }
        SyncMotionStageToUi();
        SyncMotionTimelineToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_set_frame_dur", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)));
        const std::uint32_t frameIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("frameIndex", 0)));
        const int editPhase = static_cast<int>(payload.GetExtraInt("editPhase", 0));
        const float dur = std::max(0.01f, static_cast<float>(payload.GetExtraDouble("duration", payload.floatVal)));
        const std::string mkey = (editPhase == 1 || editPhase == 2)
            ? ("anim2d_fdur_" + std::to_string(clipIdx) + "_" + std::to_string(vtIdx) + "_" + std::to_string(frameIdx))
            : std::string{};
        if (!motionEditor_.SetVisualFrameDurationAnim2D(clipIdx, vtIdx, frameIdx, dur, mkey)) return false;
        if (editPhase == 1) {
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline);
        } else {
            transactionBus_.BreakCoalesceChain();
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
            SyncUndoHistoryToUi();
        }
        return true;
    });
    reg("anim2d_append_slice_frame", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const auto* asset = motionEditor_.GetAnim2DAsset();
        if (!asset || asset->clips.empty()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        if (clipIdx >= asset->clips.size()) return false;
        const auto slices = DecodeAtlasSliceSelection(payload);
        if (slices.empty()) return false;
        const auto& clip = asset->clips[clipIdx];
        const std::uint32_t vtIdx = payload.extras.count("vtIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)))
            : ((anim2dSelectedFocusKind_ == "visual_track" && anim2dSelectedVisualTrackIdx_ >= 0 &&
                static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < clip.visualTracks.size())
                   ? static_cast<std::uint32_t>(anim2dSelectedVisualTrackIdx_)
                   : 0u);
        const bool replaceCur = payload.GetExtraBool("replace", payload.boolVal);
        const bool autoPattern = payload.GetExtraBool("autoPattern", false);
        const float dur = static_cast<float>(payload.GetExtraDouble("duration", 0.0));
        std::uint32_t replaceIndex = MOTION_EDITOR_INVALID_INDEX;
        if (replaceCur && vtIdx < clip.visualTracks.size() && !clip.visualTracks[vtIdx].frames.empty()) {
            replaceIndex = motionEditor_.Anim2dFrameIndexAtTime(clipIdx, motionEditor_.CurrentTime(), vtIdx);
            if (payload.extras.count("replaceFrame") != 0u) {
                const auto fr = payload.GetExtraInt("replaceFrame", -1);
                if (fr < 0 || static_cast<std::size_t>(fr) >= clip.visualTracks[vtIdx].frames.size()) return false;
                replaceIndex = static_cast<std::uint32_t>(fr);
            }
        }
        std::string slotName = payload.GetExtraString("slot");
        if (slotName.empty() && clipIdx == motionEditor_.ActiveClipIndex() && !activeAtlasSlicerTexPath_.empty()) {
            for (const auto& sl : asset->slots) {
                if (sl.baseColorPath == activeAtlasSlicerTexPath_) { slotName = sl.name; break; }
            }
        }
        std::uint32_t lastFrame = 0u;
        const bool isMultiDir = (clip.dirMode != aero_engine::anim2d::Anim2DDirectionMode::Single &&
                                 clip.dirMode != aero_engine::anim2d::Anim2DDirectionMode::FlipX2Way);
        const std::uint32_t curDirSlot = motionEditor_.Anim2dCurrentDirSlot(clipIdx);
        if (replaceCur && !autoPattern && isMultiDir && curDirSlot > 0u &&
            replaceIndex != MOTION_EDITOR_INVALID_INDEX && vtIdx < clip.visualTracks.size()) {
            bool anyOk = false;
            std::uint32_t cursor = replaceIndex;
            for (const auto& sl : slices) {
                if (cursor >= clip.visualTracks[vtIdx].frames.size()) break;
                aero_engine::anim2d::Anim2DVisualDirOverride ov{};
                ov.dirIndex = static_cast<std::int32_t>(curDirSlot);
                ov.frameIndex = static_cast<std::int32_t>(cursor);
                ov.sliceName = sl;
                if (motionEditor_.UpsertVisualDirOverrideAnim2D(clipIdx, vtIdx, ov)) {
                    anyOk = true;
                    lastFrame = cursor;
                }
                ++cursor;
            }
            if (!anyOk) return false;
        } else {
            if (!motionEditor_.ApplyAtlasSlicesAnim2D(clipIdx, vtIdx, slices, replaceIndex, slotName, dur, autoPattern, &lastFrame)) {
                return false;
            }
        }
        if (!replaceCur && clipIdx == motionEditor_.ActiveClipIndex()) {
            const float startSec = motionEditor_.Anim2dFrameStartTime(clipIdx, lastFrame, vtIdx);
            (void)motionEditor_.ScrubActiveClip(startSec + 0.0005f, nullptr);
        }
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_move_frame", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)));
        const std::uint32_t fromIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("fromIndex", 0)));
        const std::uint32_t toIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("toIndex", 0)));
        if (!motionEditor_.MoveVisualFrameAnim2D(clipIdx, vtIdx, fromIdx, toIdx)) return false;
        const float startSec = motionEditor_.Anim2dFrameStartTime(clipIdx, toIdx, vtIdx);
        (void)motionEditor_.ScrubActiveClip(startSec + 0.0005f, nullptr);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_sub_anim", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || clipIdx >= a2->clips.size()) return false;
        std::string subPath = !payload.assetPath.empty() ? payload.assetPath : payload.GetExtraString("asset");
        if (subPath.empty()) subPath = payload.textPayload;
        if (subPath.empty()) return false;
        for (char& ch : subPath) if (ch == '\\') ch = '/';

        float subDur = 0.24f;
        std::string subClip = payload.GetExtraString("subClip");
        std::filesystem::path absSub = U8Path(subPath);
        if (!absSub.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            absSub = (assetDb_.ProjectRoot() / absSub).lexically_normal();
        }
        aero_engine::anim2d::Anim2DControllerAsset subAsset{};
        if (aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(absSub, subAsset, nullptr) && !subAsset.clips.empty()) {
            std::uint32_t scIdx = 0u;
            if (!subClip.empty()) {
                const auto found = subAsset.FindClipIndex(subClip);
                if (found < subAsset.clips.size()) scIdx = found;
            } else {
                subClip = subAsset.clips[0].name;
            }
            if (subAsset.clips[scIdx].cachedDurationSec > 0.02f) subDur = subAsset.clips[scIdx].cachedDurationSec;
            anim2dSubAnimCache_[subPath] = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>(std::move(subAsset));
        }

        aero_engine::anim2d::Anim2DVisualTrackDef vt{};
        const std::string stem = ToUtf8GenericStr(U8Path(subPath).stem());
        vt.name = payload.GetExtraString("name", stem.empty() ? "SubAnim" : stem);
        vt.attachMountName = payload.GetExtraString("mount");
        vt.sortingOrderOffset = static_cast<std::int32_t>(payload.GetExtraInt("order", 2));
        aero_engine::anim2d::Anim2DVisualFrameDef vf{};
        vf.startTimeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", motionEditor_.CurrentTime())));
        vf.durationSec = std::max(0.02f, subDur);
        vf.texturePath = subPath;
        vf.sliceName = subClip;
        vt.frames.push_back(std::move(vf));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddVisualTrackAnim2D(clipIdx, vt, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_spawn_action", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || clipIdx >= a2->clips.size()) return false;
        std::string spawnPath = !payload.assetPath.empty() ? payload.assetPath : payload.GetExtraString("target");
        if (spawnPath.empty()) spawnPath = payload.textPayload;
        if (spawnPath.empty()) return false;
        for (char& ch : spawnPath) if (ch == '\\') ch = '/';

        aero_engine::anim2d::Anim2DEventKey ev{};
        const std::string stem = ToUtf8GenericStr(U8Path(spawnPath).stem());
        ev.name = "Spawn_" + (stem.empty() ? std::string("FX") : stem);
        ev.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));
        ev.spawnAsset = spawnPath;
        ev.spawnMount = payload.GetExtraString("mount", payload.GetExtraString("socket"));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddEventKeyFullAnim2D(clipIdx, ev, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "event";
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_drop_asset", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        std::string relPath = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (relPath.empty()) return false;
        for (char& ch : relPath) if (ch == '\\') ch = '/';
        std::string low = relPath;
        for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const std::string zone = payload.GetExtraString("zone", "stage");
        const float dropT = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));

        if (low.size() >= 7u && low.compare(low.size() - 7u, 7u, ".anim2d") == 0) {
            EditorCommandPayload subPl{};
            subPl.assetPath = relPath;
            if (zone == "events") {
                subPl.SetExtraDouble("timeSec", dropT);
                return ExecuteCommand("anim2d_add_spawn_action", subPl);
            }
            subPl.SetExtraDouble("start", dropT);
            return ExecuteCommand("anim2d_add_sub_anim", subPl);
        }
        if (low.size() >= 7u && (low.compare(low.size() - 7u, 7u, ".ascene") == 0 || low.compare(low.size() - 8u, 8u, ".aprefab") == 0)) {
            EditorCommandPayload spPl{};
            spPl.assetPath = relPath;
            spPl.SetExtraDouble("timeSec", dropT);
            return ExecuteCommand("anim2d_add_spawn_action", spPl);
        }
        if ((low.size() >= 4u && low.compare(low.size() - 4u, 4u, ".wav") == 0) ||
            (low.size() >= 4u && low.compare(low.size() - 4u, 4u, ".ogg") == 0)) {
            EditorCommandPayload sndPl{};
            sndPl.SetExtraString("audioPath", relPath);
            sndPl.SetExtraDouble("timeSec", dropT);
            return ExecuteCommand("anim2d_add_audio", sndPl);
        }
        if (low.size() >= 3u && low.compare(low.size() - 3u, 3u, ".rs") == 0) {
            if (!motionEditor_.SetControllerScriptAnim2D(relPath)) return false;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            return true;
        }
        return false;
    });
    reg("anim2d_select_overlay", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::int32_t rawIdx = static_cast<std::int32_t>(payload.GetExtraInt("overlayIndex", 0));
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = (rawIdx >= 10000) ? (rawIdx - 10000) : rawIdx;
        SyncMotionHierarchyToUi();
        SyncMotionTimelineToUi();
        SyncAnim2dAtlasSlicesToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("anim2d_select_collider", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::int32_t rawIdx = static_cast<std::int32_t>(payload.GetExtraInt("colliderIndex", 0));
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "mount";
        anim2dSelectedMountIdx_ = (rawIdx >= 10000) ? (rawIdx - 10000) : rawIdx;
        SyncMotionHierarchyToUi();
        SyncMotionTimelineToUi();
        SyncInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_add_visual_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        aero_engine::anim2d::Anim2DVisualTrackDef vt{};
        vt.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Layer_" + std::to_string(a2->clips[ci].visualTracks.size() + 1u));
        vt.slotName = payload.GetExtraString("slot", a2->clips[ci].defaultSlot.empty() ? a2->defaultSlot : a2->clips[ci].defaultSlot);
        vt.attachMountName = payload.GetExtraString("mount");
        vt.sortingOrderOffset = static_cast<std::int32_t>(payload.GetExtraInt("order", static_cast<std::int64_t>(a2->clips[ci].visualTracks.size()) + 1));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddVisualTrackAnim2D(ci, vt, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_mount", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        aero_engine::anim2d::Anim2DMountDef m{};
        const std::int64_t kindVal = std::clamp<std::int64_t>(payload.GetExtraInt("kind", 0), 0, 3);
        m.kind = static_cast<aero_engine::anim2d::Anim2DMountKind>(kindVal);
        const std::string defNm = (m.kind == aero_engine::anim2d::Anim2DMountKind::AnchorPoint)
            ? ("mount_" + std::to_string(a2->clips[ci].mounts.size() + 1u))
            : (m.kind == aero_engine::anim2d::Anim2DMountKind::Hurtbox ? "Hurtbox" : (m.kind == aero_engine::anim2d::Anim2DMountKind::Trigger ? "Trigger" : "Hitbox"));
        m.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", defNm);
        m.startTimeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", 0.0)));
        m.endTimeSec = static_cast<float>(payload.GetExtraDouble("end", -1.0));
        m.byDir = payload.GetExtraBool("byDir", false);
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddMountAnim2D(ci, m, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "mount";
        anim2dSelectedMountIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_audio", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        aero_engine::anim2d::Anim2DAudioDef au{};
        au.audioPath = payload.GetExtraString("audioPath", payload.GetExtraString("target", payload.assetPath));
        au.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", !au.audioPath.empty() ? U8Path(au.audioPath).stem().string() : "SFX");
        au.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));
        au.durationSec = std::max(0.02f, static_cast<float>(payload.GetExtraDouble("duration", payload.GetExtraDouble("argY", 0.25))));
        au.volume = std::clamp(static_cast<float>(payload.GetExtraDouble("volume", 1.0)), 0.0f, 2.0f);
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddAudioAnim2D(ci, au, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "audio";
        anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_window", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        aero_engine::anim2d::Anim2DWindowDef w{};
        w.kind = static_cast<aero_engine::anim2d::Anim2DWindowKind>(std::clamp<std::int64_t>(payload.GetExtraInt("kind", 0), 0, 4));
        w.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", aero_engine::anim2d::WindowKindToString(w.kind));
        w.tag = payload.GetExtraString("tag");
        w.startTimeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", motionEditor_.CurrentTime())));
        w.endTimeSec = static_cast<float>(payload.GetExtraDouble("end", w.startTimeSec + 0.16f));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddWindowAnim2D(ci, w, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "window";
        anim2dSelectedWindowIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_script_action", [this](const EditorCommandPayload& payload) {
        // Legacy UI button bridge: kind=0 -> Audio Track, kind!=0 -> Event/Window
        const std::int64_t k = payload.GetExtraInt("kind", 0);
        if (k == 0) return ExecuteCommand("anim2d_add_audio", payload);
        if (k == 1) return ExecuteCommand("anim2d_add_window", payload);
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        aero_engine::anim2d::Anim2DEventKey ev{};
        ev.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("eventName", "OnEvent");
        ev.callMethod = payload.GetExtraString("target");
        ev.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddEventKeyFullAnim2D(motionEditor_.ActiveClipIndex(), ev, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "event";
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_duplicate_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind", "visual");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        std::uint32_t outIdx = 0u;
        bool ok = false;
        if (kind == "mount") {
            ok = motionEditor_.DuplicateMountAnim2D(ci, idx, ci, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "mount"; anim2dSelectedMountIdx_ = static_cast<std::int32_t>(outIdx); }
        } else if (kind == "audio") {
            ok = motionEditor_.DuplicateAudioAnim2D(ci, idx, ci, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "audio"; anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(outIdx); }
        } else {
            ok = motionEditor_.DuplicateVisualTrackAnim2D(ci, idx, ci, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "visual_track"; anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(outIdx); }
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_copy_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        std::string kind = payload.GetExtraString("kind", "");
        std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        if (kind.empty()) {
            if (anim2dSelectedFocusKind_ == "mount" && anim2dSelectedMountIdx_ >= 0) {
                kind = "mount";
                idx = static_cast<std::uint32_t>(anim2dSelectedMountIdx_);
            } else if (anim2dSelectedFocusKind_ == "audio" && anim2dSelectedAudioIdx_ >= 0) {
                kind = "audio";
                idx = static_cast<std::uint32_t>(anim2dSelectedAudioIdx_);
            } else if (anim2dSelectedFocusKind_ == "window" && anim2dSelectedWindowIdx_ >= 0) {
                kind = "window";
                idx = static_cast<std::uint32_t>(anim2dSelectedWindowIdx_);
            } else {
                kind = "visual";
                idx = static_cast<std::uint32_t>(std::max<std::int32_t>(0, anim2dSelectedVisualTrackIdx_));
            }
        }
        if (kind == "mount" && idx < a2->clips[ci].mounts.size()) {
            anim2dTrackClipboardKind_ = "mount";
            anim2dCopiedMount_ = a2->clips[ci].mounts[idx];
        } else if (kind == "audio" && idx < a2->clips[ci].audios.size()) {
            anim2dTrackClipboardKind_ = "audio";
            anim2dCopiedAudio_ = a2->clips[ci].audios[idx];
        } else if (kind == "window" && idx < a2->clips[ci].windows.size()) {
            anim2dTrackClipboardKind_ = "window";
            anim2dCopiedWindow_ = a2->clips[ci].windows[idx];
        } else if ((kind == "visual" || kind == "body") && idx < a2->clips[ci].visualTracks.size()) {
            anim2dTrackClipboardKind_ = "visual";
            anim2dCopiedVisualTrack_ = a2->clips[ci].visualTracks[idx];
        } else {
            return false;
        }
        SyncMotionTimelineToUi();
        return true;
    });
    reg("anim2d_paste_track", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d() || anim2dTrackClipboardKind_.empty()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        std::uint32_t outIdx = 0u;
        bool ok = false;
        if (anim2dTrackClipboardKind_ == "visual") {
            ok = motionEditor_.AddVisualTrackAnim2D(ci, anim2dCopiedVisualTrack_, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "visual_track"; anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(outIdx); }
        } else if (anim2dTrackClipboardKind_ == "mount") {
            ok = motionEditor_.AddMountAnim2D(ci, anim2dCopiedMount_, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "mount"; anim2dSelectedMountIdx_ = static_cast<std::int32_t>(outIdx); }
        } else if (anim2dTrackClipboardKind_ == "audio") {
            ok = motionEditor_.AddAudioAnim2D(ci, anim2dCopiedAudio_, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "audio"; anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(outIdx); }
        } else if (anim2dTrackClipboardKind_ == "window") {
            ok = motionEditor_.AddWindowAnim2D(ci, anim2dCopiedWindow_, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "window"; anim2dSelectedWindowIdx_ = static_cast<std::int32_t>(outIdx); }
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_set_collider_span", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::int64_t raw = payload.GetExtraInt("colliderIndex", 0);
        const std::uint32_t mi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, raw >= 10000 ? raw - 10000 : raw));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size() || mi >= a2->clips[ci].mounts.size()) return false;
        auto m = a2->clips[ci].mounts[mi];
        const float startS = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", m.startTimeSec)));
        const float rawEnd = static_cast<float>(payload.GetExtraDouble("end", m.endTimeSec < 0.0f ? (startS + 0.12f) : m.endTimeSec));
        m.startTimeSec = startS;
        m.endTimeSec = std::max(startS + 0.02f, rawEnd);
        const std::string mkey = "anim2d_mount_span_" + std::to_string(ci) + "_" + std::to_string(mi);
        const bool ok = motionEditor_.PatchMountAnim2D(ci, mi, m, mkey);
        if (ok) {
            anim2dSelectedFocusKind_ = "mount";
            anim2dSelectedMountIdx_ = static_cast<std::int32_t>(mi);
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_add_clip_hitbox", [this](const EditorCommandPayload& payload) {
        EditorCommandPayload mPl = payload;
        mPl.SetExtraInt("kind", payload.GetExtraInt("role", 0));
        return ExecuteCommand("anim2d_add_mount", mPl);
    });
    reg("anim2d_select_body", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = 0;
        SyncMotionTimelineToUi();
        SyncAnim2dAtlasSlicesToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("anim2d_set_clip_playback", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        if (payload.extras.count("speed")) {
            const float sp = std::clamp(static_cast<float>(payload.GetExtraDouble("speed", 1.0)), 0.1f, 8.0f);
            motionEditor_.SetSpeed(sp);
        }
        if (payload.extras.count("loopMode")) {
            const auto& c = a2->clips[ci];
            const auto lm = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("loopMode", 1), 0, 2));
            if (!motionEditor_.PatchClipAnim2D(ci, c.name, c.groupName, c.defaultSlot, static_cast<std::uint8_t>(c.dirMode), lm, c.fps)) {
                return false;
            }
        }
        SyncMotionToUi();
        SyncMotionPlaybackTickToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_select_script_action", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        anim2dSelectedKeyframeIdx_ = -1;
        const std::int64_t k = payload.GetExtraInt("kind", 0);
        const std::int32_t idx = static_cast<std::int32_t>(payload.GetExtraInt("actionIndex", 0));
        if (k == 1) {
            anim2dSelectedFocusKind_ = "window";
            anim2dSelectedWindowIdx_ = idx;
        } else {
            anim2dSelectedFocusKind_ = "audio";
            anim2dSelectedAudioIdx_ = idx;
        }
        SyncMotionTimelineToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("anim2d_select_event_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "event";
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(payload.GetExtraInt("eventIndex", 0));
        SyncMotionTimelineToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("anim2d_set_track_visible", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const bool vis = payload.GetExtraBool("visible", true);
        if (!motionEditor_.SetTrackVisibilityAnim2D(ci, kind, idx, vis)) return false;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_track_locked", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const bool locked = payload.GetExtraBool("locked", false);
        if (!motionEditor_.SetTrackLockedAnim2D(ci, kind, idx, locked)) return false;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_select_track_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string kind = payload.GetExtraString("kind", "visual");
        const std::int32_t idx = static_cast<std::int32_t>(payload.GetExtraInt("index", 0));
        const std::int32_t kfi = static_cast<std::int32_t>(payload.GetExtraInt("kfIndex", 0));
        if (kind == "visual" || kind == "body") {
            anim2dSelectedFocusKind_ = "visual_track";
            anim2dSelectedVisualTrackIdx_ = idx;
        } else if (kind == "mount") {
            anim2dSelectedFocusKind_ = "mount";
            anim2dSelectedMountIdx_ = idx;
        } else if (kind == "audio") {
            anim2dSelectedFocusKind_ = "audio";
            anim2dSelectedAudioIdx_ = idx;
        }
        anim2dSelectedKeyframeIdx_ = kfi;
        SyncMotionToUi();
        return true;
    });
    reg("anim2d_add_track_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        std::string kind = payload.GetExtraString("kind");
        std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        if (kind.empty()) {
            if (anim2dSelectedFocusKind_ == "mount" && anim2dSelectedMountIdx_ >= 0) {
                kind = "mount"; idx = static_cast<std::uint32_t>(anim2dSelectedMountIdx_);
            } else if (anim2dSelectedFocusKind_ == "audio" && anim2dSelectedAudioIdx_ >= 0) {
                kind = "audio"; idx = static_cast<std::uint32_t>(anim2dSelectedAudioIdx_);
            } else {
                kind = "visual"; idx = static_cast<std::uint32_t>(std::max(0, anim2dSelectedVisualTrackIdx_));
            }
        }
        const float timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));
        const auto& clip = a2->clips[ci];
        aero_engine::anim2d::Anim2DTrackKeyframe fallback{};
        const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>* existingKfs = nullptr;
        if ((kind == "visual" || kind == "body") && idx < clip.visualTracks.size()) {
            const auto& vt = clip.visualTracks[idx];
            if (!vt.frames.empty()) { fallback.x = vt.frames[0].x; fallback.y = vt.frames[0].y; fallback.rotationDeg = vt.frames[0].rotationDeg; }
            existingKfs = &vt.keyframes;
        } else if (kind == "mount" && idx < clip.mounts.size()) {
            const auto& m = clip.mounts[idx];
            fallback.x = m.x; fallback.y = m.y; fallback.rotationDeg = m.rotationDeg;
            existingKfs = &m.keyframes;
        } else if (kind == "audio" && idx < clip.audios.size()) {
            fallback.volume = clip.audios[idx].volume;
            existingKfs = &clip.audios[idx].keyframes;
        }
        aero_engine::anim2d::Anim2DTrackKeyframe kf = existingKfs
            ? aero_engine::anim2d::EvaluateTrackKeyframes(*existingKfs, timeSec, fallback)
            : fallback;
        kf.timeSec = timeSec;
        if (payload.extras.count("interp")) {
            kf.interp = static_cast<aero_engine::anim2d::Anim2DKeyframeInterp>(std::clamp<std::int64_t>(payload.GetExtraInt("interp", 0), 0, 4));
        }
        if (payload.extras.count("x")) kf.x = static_cast<float>(payload.GetExtraDouble("x", kf.x));
        if (payload.extras.count("y")) kf.y = static_cast<float>(payload.GetExtraDouble("y", kf.y));
        if (payload.extras.count("rot")) kf.rotationDeg = static_cast<float>(payload.GetExtraDouble("rot", kf.rotationDeg));
        if (payload.extras.count("sx")) kf.scaleX = static_cast<float>(payload.GetExtraDouble("sx", kf.scaleX));
        if (payload.extras.count("sy")) kf.scaleY = static_cast<float>(payload.GetExtraDouble("sy", kf.scaleY));
        if (payload.extras.count("volume")) kf.volume = std::clamp(static_cast<float>(payload.GetExtraDouble("volume", kf.volume)), 0.0f, 2.0f);
        if (payload.extras.count("sliceName")) kf.sliceName = payload.GetExtraString("sliceName");

        std::int32_t outKi = -1;
        if (!motionEditor_.UpsertTrackKeyframeAnim2D(ci, kind, idx, timeSec, kf, &outKi)) return false;
        if (kind == "mount") { anim2dSelectedFocusKind_ = "mount"; anim2dSelectedMountIdx_ = static_cast<std::int32_t>(idx); }
        else if (kind == "audio") { anim2dSelectedFocusKind_ = "audio"; anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(idx); }
        else { anim2dSelectedFocusKind_ = "visual_track"; anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(idx); }
        anim2dSelectedKeyframeIdx_ = outKi;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_patch_track_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        const std::string kind = payload.GetExtraString("kind", "visual");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const std::uint32_t kfi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("kfIndex", anim2dSelectedKeyframeIdx_ < 0 ? 0 : anim2dSelectedKeyframeIdx_)));
        const auto& clip = a2->clips[ci];
        const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>* kfs = nullptr;
        if ((kind == "visual" || kind == "body") && idx < clip.visualTracks.size()) kfs = &clip.visualTracks[idx].keyframes;
        else if (kind == "mount" && idx < clip.mounts.size()) kfs = &clip.mounts[idx].keyframes;
        else if (kind == "audio" && idx < clip.audios.size()) kfs = &clip.audios[idx].keyframes;
        if (!kfs || kfi >= kfs->size()) return false;
        auto kf = (*kfs)[kfi];
        if (payload.extras.count("timeSec")) kf.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", kf.timeSec)));
        if (payload.extras.count("interp")) {
            kf.interp = static_cast<aero_engine::anim2d::Anim2DKeyframeInterp>(std::clamp<std::int64_t>(payload.GetExtraInt("interp", 0), 0, 5));
        }
        if (payload.extras.count("x")) kf.x = static_cast<float>(payload.GetExtraDouble("x", kf.x));
        if (payload.extras.count("y")) kf.y = static_cast<float>(payload.GetExtraDouble("y", kf.y));
        if (payload.extras.count("rot")) kf.rotationDeg = static_cast<float>(payload.GetExtraDouble("rot", kf.rotationDeg));
        if (payload.extras.count("sx")) kf.scaleX = static_cast<float>(payload.GetExtraDouble("sx", kf.scaleX));
        if (payload.extras.count("sy")) kf.scaleY = static_cast<float>(payload.GetExtraDouble("sy", kf.scaleY));
        if (payload.extras.count("volume")) kf.volume = std::clamp(static_cast<float>(payload.GetExtraDouble("volume", kf.volume)), 0.0f, 2.0f);
        if (payload.extras.count("sliceName")) kf.sliceName = payload.GetExtraString("sliceName");
        const int editPhase = static_cast<int>(payload.GetExtraInt("editPhase", 0));
        // Coalesce both drag ticks (editPhase=1) and final pointer-up (editPhase=2) into ONE undo entry, then break chain!
        const std::string mkey = (editPhase == 1 || editPhase == 2)
            ? ("anim2d_kf_" + std::to_string(ci) + "_" + kind + "_" + std::to_string(idx) + "_" + std::to_string(kfi))
            : std::string{};
        if (!motionEditor_.PatchTrackKeyframeAnim2D(ci, kind, idx, kfi, kf, mkey)) return false;
        if (editPhase == 1) {
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline);
        } else {
            transactionBus_.BreakCoalesceChain();
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
            SyncUndoHistoryToUi();
        }
        return true;
    });
    reg("anim2d_remove_track_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind", "visual");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const std::uint32_t kfi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("kfIndex", 0)));
        if (!motionEditor_.RemoveTrackKeyframeAnim2D(ci, kind, idx, kfi)) return false;
        anim2dSelectedKeyframeIdx_ = -1;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_visual_track_span", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size() || vi >= a2->clips[ci].visualTracks.size()) return false;
        auto vt = a2->clips[ci].visualTracks[vi];
        const float startS = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", 0.0)));
        const float endS = std::max(startS + 0.02f, static_cast<float>(payload.GetExtraDouble("end", startS + 0.16f)));
        if (vt.frames.empty()) {
            aero_engine::anim2d::Anim2DVisualFrameDef vf{};
            vf.startTimeSec = startS;
            vf.durationSec = endS - startS;
            vt.frames.push_back(std::move(vf));
        } else {
            const float oldStart = vt.frames.front().startTimeSec;
            const float oldEnd = vt.frames.back().startTimeSec + std::max(0.01f, vt.frames.back().durationSec);
            const float oldSpan = std::max(0.02f, oldEnd - oldStart);
            const float newSpan = std::max(0.02f, endS - startS);
            const float scale = newSpan / oldSpan;
            vt.frames.front().startTimeSec = startS;
            for (auto& vf : vt.frames) {
                vf.durationSec = std::max(0.02f, vf.durationSec * scale);
            }
        }
        const std::string mkey = "anim2d_vt_span_" + std::to_string(ci) + "_" + std::to_string(vi);
        if (!motionEditor_.PatchVisualTrackAnim2D(ci, vi, vt, mkey)) return false;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(vi);
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_script_span", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::int64_t k = payload.GetExtraInt("kind", 0);
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("actionIndex", 0)));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        if (k == 1) {
            if (idx >= a2->clips[ci].windows.size()) return false;
            auto w = a2->clips[ci].windows[idx];
            w.startTimeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", w.startTimeSec)));
            if (payload.extras.count("end")) w.endTimeSec = std::max(w.startTimeSec + 0.02f, static_cast<float>(payload.GetExtraDouble("end", w.startTimeSec + 0.12f)));
            if (!motionEditor_.PatchWindowAnim2D(ci, idx, w, "anim2d_win_span_" + std::to_string(ci) + "_" + std::to_string(idx))) return false;
            anim2dSelectedFocusKind_ = "window";
            anim2dSelectedWindowIdx_ = static_cast<std::int32_t>(idx);
        } else {
            if (idx >= a2->clips[ci].audios.size()) return false;
            auto au = a2->clips[ci].audios[idx];
            au.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", au.timeSec)));
            if (payload.extras.count("end")) au.durationSec = std::max(0.02f, static_cast<float>(payload.GetExtraDouble("end", au.timeSec + 0.25f)) - au.timeSec);
            if (!motionEditor_.PatchAudioAnim2D(ci, idx, au, "anim2d_au_span_" + std::to_string(ci) + "_" + std::to_string(idx))) return false;
            anim2dSelectedFocusKind_ = "audio";
            anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(idx);
        }
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_event_time", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t ei = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("eventIndex", 0)));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size() || ei >= a2->clips[ci].events.size()) return false;
        auto ev = a2->clips[ci].events[ei];
        ev.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", ev.timeSec)));
        if (!motionEditor_.PatchEventKeyFullAnim2D(ci, ei, ev, "anim2d_ev_t_" + std::to_string(ci) + "_" + std::to_string(ei))) return false;
        anim2dSelectedFocusKind_ = "event";
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(ei);
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_move_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const int delta = (payload.GetExtraInt("delta", 1) < 0) ? -1 : 1;
        bool ok = false;
        if (kind == "visual") ok = motionEditor_.MoveVisualTrackAnim2D(ci, idx, delta);
        else if (kind == "mount") ok = motionEditor_.MoveMountAnim2D(ci, idx, delta);
        else if (kind == "audio") ok = motionEditor_.MoveAudioAnim2D(ci, idx, delta);
        else if (kind == "window") ok = motionEditor_.MoveWindowAnim2D(ci, idx, delta);
        else if (kind == "event") ok = motionEditor_.MoveEventKeyAnim2D(ci, idx, delta);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_rename_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        std::string newName = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name");
        if (newName.empty()) return false;
        bool ok = false;
        if ((kind == "visual" || kind == "body") && idx < a2->clips[ci].visualTracks.size()) {
            auto vt = a2->clips[ci].visualTracks[idx];
            vt.name = std::move(newName);
            ok = motionEditor_.PatchVisualTrackAnim2D(ci, idx, vt);
        } else if (kind == "mount" && idx < a2->clips[ci].mounts.size()) {
            auto m = a2->clips[ci].mounts[idx];
            m.name = std::move(newName);
            ok = motionEditor_.PatchMountAnim2D(ci, idx, m);
        } else if (kind == "audio" && idx < a2->clips[ci].audios.size()) {
            auto au = a2->clips[ci].audios[idx];
            au.name = std::move(newName);
            ok = motionEditor_.PatchAudioAnim2D(ci, idx, au);
        } else if (kind == "window" && idx < a2->clips[ci].windows.size()) {
            auto w = a2->clips[ci].windows[idx];
            w.name = std::move(newName);
            ok = motionEditor_.PatchWindowAnim2D(ci, idx, w);
        } else if (kind == "event" && idx < a2->clips[ci].events.size()) {
            auto ev = a2->clips[ci].events[idx];
            ev.name = std::move(newName);
            ok = motionEditor_.PatchEventKeyFullAnim2D(ci, idx, ev);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_remove_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        bool ok = false;
        if (kind == "visual" || kind == "body") ok = motionEditor_.RemoveVisualTrackAnim2D(ci, idx);
        else if (kind == "mount") ok = motionEditor_.RemoveMountAnim2D(ci, idx);
        else if (kind == "audio") ok = motionEditor_.RemoveAudioAnim2D(ci, idx);
        else if (kind == "window") ok = motionEditor_.RemoveWindowAnim2D(ci, idx);
        else if (kind == "event") ok = motionEditor_.RemoveEventKey(ci, idx);
        if (ok) {
            anim2dSelectedKeyframeIdx_ = -1;
            anim2dSelectedFocusKind_ = "clip";
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_patch_script_action", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
        if (!a2 || clipIdx >= a2->clips.size()) return false;
        const auto& clip = a2->clips[clipIdx];
        const std::int64_t kind = payload.GetExtraInt("kind", 0);
        const auto idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("actionIndex", 0)));
        const std::string target = payload.GetExtraString("target", "");
        const std::string name = payload.GetExtraString("name", "");
        bool ok = false;
        if (kind == 1 && idx < clip.windows.size()) {
            auto w = clip.windows[idx];
            if (!target.empty()) w.tag = target;
            if (!name.empty()) w.name = name;
            ok = motionEditor_.PatchWindowAnim2D(clipIdx, idx, w);
        } else if (kind == 3 || (idx >= clip.audios.size() && anim2dSelectedEventIdx_ >= 0 && static_cast<std::size_t>(anim2dSelectedEventIdx_) < clip.events.size())) {
            const std::uint32_t evIdx = (kind == 3 && idx < clip.events.size())
                ? idx
                : static_cast<std::uint32_t>(std::max(0, anim2dSelectedEventIdx_));
            if (evIdx < clip.events.size()) {
                auto ev = clip.events[evIdx];
                if (!target.empty()) ev.callMethod = target;
                if (!name.empty()) ev.name = name;
                ok = motionEditor_.PatchEventKeyFullAnim2D(clipIdx, evIdx, ev);
            }
        } else if (idx < clip.audios.size()) {
            auto au = clip.audios[idx];
            if (!target.empty()) au.audioPath = target;
            if (!name.empty()) au.name = name;
            ok = motionEditor_.PatchAudioAnim2D(clipIdx, idx, au);
        }
        if (!ok) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_script_action", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
        const std::int64_t k = payload.GetExtraInt("kind", 0);
        const auto idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("actionIndex", 0)));
        const bool ok = (k == 1)
            ? motionEditor_.RemoveWindowAnim2D(clipIdx, idx)
            : motionEditor_.RemoveAudioAnim2D(clipIdx, idx);
        if (!ok) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_select_event", [this](const EditorCommandPayload& payload) {
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(payload.GetExtraInt("eventIndex", 0));
        SyncAnim2dEventScriptsToUi();
        return true;
    });
    reg("anim2d_open_controller_script", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || a2->controllerScript.empty()) return false;
        EditorCommandPayload openPl;
        openPl.assetPath = a2->controllerScript;
        if (ExecuteCommand("open_asset", openPl)) return true;
        if (!assetDb_.ProjectRoot().empty()) {
            std::filesystem::path p = U8Path(a2->controllerScript);
            if (!p.is_absolute()) p = (assetDb_.ProjectRoot() / p).lexically_normal();
            std::error_code ec;
            if (std::filesystem::is_regular_file(p, ec)) {
                activeEditorMode_ = EditorContextMode::Script;
                OpenScriptInTab(p, true);
                return true;
            }
        }
        return false;
    });
    reg("anim2d_select_nav_item", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string kind = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("kind", "clip");
        if (kind == "actor") {
            motionStageMode_ = MotionStageMode::Animate;
            anim2dCanvasKind_ = "actor";
            anim2dSelectedFocusKind_ = "actor";
            inspectorShowingMotionState_ = false;
            (void)motionEditor_.SelectNode(0u);
        } else if (kind == "script") {
            motionStageMode_ = MotionStageMode::Animate;
            anim2dCanvasKind_ = "clip";
            anim2dSelectedFocusKind_ = "script";
            inspectorShowingMotionState_ = false;
        } else if (kind == "tree") {
            const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", 0)));
            (void)motionEditor_.SelectLayer(li);
            motionStageMode_ = MotionStageMode::StateMachine;
            anim2dCanvasKind_ = "tree";
            anim2dSelectedBlendSpaceStateIdx_ = -1;
            anim2dSelectedBlendPointIdx_ = -1;
            inspectorShowingMotionState_ = true;
        } else if (kind == "blendspace2d") {
            const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
            const std::int32_t si = static_cast<std::int32_t>(payload.GetExtraInt("stateIndex", -1));
            (void)motionEditor_.SelectLayer(li);
            if (si >= 0) {
                (void)motionEditor_.SelectState(static_cast<std::uint32_t>(si));
            }
            motionStageMode_ = MotionStageMode::StateMachine;
            anim2dCanvasKind_ = "blendspace2d";
            anim2dSelectedBlendSpaceStateIdx_ = si;
            anim2dSelectedBlendPointIdx_ = -1;
            inspectorShowingMotionState_ = true;
        } else {
            const std::uint32_t ci = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)));
            motionScrubForceSeek_ = true;
            (void)motionEditor_.SelectClip(ci);
            motionStageMode_ = MotionStageMode::Animate;
            anim2dCanvasKind_ = "clip";
            anim2dSelectedFocusKind_ = "clip";
            inspectorShowingMotionState_ = false;
        }
        SyncMotionToUi();
        SyncMotionPlaybackTickToUi();
        return true;
    });
    reg("anim2d_set_layer_config", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", 1)));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || li >= a2->layers.size()) return false;
        const auto& cur = a2->layers[li];
        const bool en = payload.extras.count("enabled") ? payload.GetExtraBool("enabled", cur.enabled) : cur.enabled;
        const float w = payload.extras.count("weight") ? static_cast<float>(payload.GetExtraDouble("weight", cur.defaultWeight)) : cur.defaultWeight;
        const auto bm = static_cast<std::uint8_t>(payload.extras.count("blendMode")
            ? std::clamp<std::int64_t>(payload.GetExtraInt("blendMode", static_cast<int>(cur.blendMode)), 0, 1)
            : static_cast<std::uint8_t>(cur.blendMode));
        if (!motionEditor_.SetLayerConfigAnim2D(li, en, w, bm)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_blendspace2d", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Locomotion2D");
        const std::string px = payload.GetExtraString("paramX", "MoveX");
        const std::string py = payload.GetExtraString("paramY", "MoveY");
        const float ex = static_cast<float>(payload.GetExtraDouble("x", 240.0));
        const float ey = static_cast<float>(payload.GetExtraDouble("y", 140.0));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddBlendSpace2DStateAnim2D(li, name, px, py, ex, ey, &outIdx)) return false;
        (void)motionEditor_.SelectLayer(li);
        (void)motionEditor_.SelectState(outIdx);
        motionStageMode_ = MotionStageMode::StateMachine;
        anim2dCanvasKind_ = "blendspace2d";
        anim2dSelectedBlendSpaceStateIdx_ = static_cast<std::int32_t>(outIdx);
        anim2dSelectedBlendPointIdx_ = -1;
        inspectorShowingMotionState_ = true;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_blendspace_params", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("stateIndex", std::max(0, anim2dSelectedBlendSpaceStateIdx_))));
        const std::string px = payload.GetExtraString("paramX");
        const std::string py = payload.GetExtraString("paramY");
        if (!motionEditor_.SetBlendSpace2DParamsAnim2D(li, si, px, py)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_blend_point", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("stateIndex", std::max(0, anim2dSelectedBlendSpaceStateIdx_))));
        const std::int32_t pi = static_cast<std::int32_t>(payload.GetExtraInt("pointIndex", -1));
        if (payload.GetExtraBool("selectOnly", false)) {
            anim2dSelectedBlendPointIdx_ = pi;
            SyncAnim2dBlendSpaceToUi();
            return true;
        }
        const std::string clipName = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("clip");
        const float x = static_cast<float>(payload.GetExtraDouble("x", 0.0));
        const float y = static_cast<float>(payload.GetExtraDouble("y", 0.0));
        const bool flipX = payload.GetExtraBool("flipX", false);
        if (!motionEditor_.AddOrPatchBlendPoint2DAnim2D(li, si, pi, clipName, x, y, flipX)) return false;
        if (pi >= 0) anim2dSelectedBlendPointIdx_ = pi;
        else if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && li < a2->layers.size() && si < a2->layers[li].states.size()) {
            anim2dSelectedBlendPointIdx_ = static_cast<std::int32_t>(a2->layers[li].states[si].blendPoints.size()) - 1;
        }
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_blend_point", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("stateIndex", std::max(0, anim2dSelectedBlendSpaceStateIdx_))));
        const std::uint32_t pi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("pointIndex", 0)));
        if (!motionEditor_.RemoveBlendPoint2DAnim2D(li, si, pi)) return false;
        anim2dSelectedBlendPointIdx_ = -1;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_apply_blend_preset", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("stateIndex", std::max(0, anim2dSelectedBlendSpaceStateIdx_))));
        const auto preset = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("presetKind", 0), 0, 2));
        if (!motionEditor_.ApplyBlendSpace2DPresetAnim2D(li, si, preset)) return false;
        anim2dSelectedBlendPointIdx_ = -1;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_duplicate_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.DuplicateClipAnim2D(ci, &outIdx)) return false;
        (void)motionEditor_.SelectClip(outIdx);
        motionStageMode_ = MotionStageMode::Animate;
        anim2dCanvasKind_ = "clip";
        anim2dSelectedFocusKind_ = "clip";
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_drop_clip_to_sm", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        const auto clips = motionEditor_.GetClips();
        if (ci >= clips.size()) return false;
        const std::uint32_t li = motionEditor_.ActiveLayerIndex();
        std::uint32_t outStateIdx = MOTION_EDITOR_INVALID_INDEX;
        if (!motionEditor_.AddState(li, clips[ci].name, ci, 3u, &outStateIdx)) return false;
        const float nx = static_cast<float>(payload.GetExtraDouble("x", 220.0));
        const float ny = static_cast<float>(payload.GetExtraDouble("y", 140.0));
        motionEditor_.SetStateGraphNodePosition(li, outStateIdx, nx, ny);
        (void)motionEditor_.SelectState(outStateIdx);
        inspectorShowingMotionState_ = true;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_drop_clip_to_blend", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        const auto clips = motionEditor_.GetClips();
        if (ci >= clips.size()) return false;
        const std::uint32_t li = motionEditor_.ActiveLayerIndex();
        if (anim2dSelectedBlendSpaceStateIdx_ < 0) return false;
        const std::uint32_t si = static_cast<std::uint32_t>(anim2dSelectedBlendSpaceStateIdx_);
        const float bx = static_cast<float>(payload.GetExtraDouble("x", 0.0));
        const float by = static_cast<float>(payload.GetExtraDouble("y", 0.0));
        const bool flipX = payload.GetExtraBool("flipX", false);
        if (!motionEditor_.AddOrPatchBlendPoint2DAnim2D(li, si, -1, clips[ci].name, bx, by, flipX)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });

    // ---- Anim2D v4 Pro Authoring Commands (Curves, RootMotion, Bulk Ops, Matrix CRUD, SubSM/BS1D, WorkArea, Audio Preview) ----
    reg("anim2d_upsert_curve_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const std::string chStr = payload.GetExtraString("channel", "Opacity");
        const auto ch = aero_engine::anim2d::CurveChannelFromString(chStr);
        const std::int32_t replaceKeyIdx = payload.extras.count("keyIndex")
            ? static_cast<std::int32_t>(payload.GetExtraInt("keyIndex", -1))
            : -1;
        aero_engine::anim2d::Anim2DCurveKey key{};
        key.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("time", motionEditor_.CurrentTime())));
        key.value = static_cast<float>(payload.GetExtraDouble("value", payload.floatVal));
        key.interp = aero_engine::anim2d::KeyframeInterpFromString(payload.GetExtraString("interp", "Bezier"));
        key.outTangentX = std::clamp(static_cast<float>(payload.GetExtraDouble("outTx", 0.33)), 0.0f, 1.0f);
        key.outTangentY = std::clamp(static_cast<float>(payload.GetExtraDouble("outTy", 0.33)), -2.0f, 3.0f);
        key.inTangentX = std::clamp(static_cast<float>(payload.GetExtraDouble("inTx", 0.67)), 0.0f, 1.0f);
        key.inTangentY = std::clamp(static_cast<float>(payload.GetExtraDouble("inTy", 0.67)), -2.0f, 3.0f);
        const int editPhase = static_cast<int>(payload.GetExtraInt("editPhase", 0));
        const std::string mkey = (editPhase == 1 || editPhase == 2)
            ? ("anim2d_ck_" + std::to_string(ci) + "_" + std::to_string(vtIdx) + "_" + chStr + "_" + std::to_string(replaceKeyIdx))
            : std::string{};
        bool ok = false;
        if (ch == aero_engine::anim2d::Anim2DCurveChannel::RootX || ch == aero_engine::anim2d::Anim2DCurveChannel::RootY) {
            ok = motionEditor_.UpsertRootMotionKeyAnim2D(ci, ch, key, mkey, replaceKeyIdx);
        } else {
            ok = motionEditor_.UpsertVisualCurveKeyAnim2D(ci, vtIdx, ch, key, mkey, replaceKeyIdx);
        }
        if (!ok) return false;
        if (editPhase == 1) {
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline);
        } else {
            transactionBus_.BreakCoalesceChain();
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
            SyncUndoHistoryToUi();
        }
        return true;
    });
    reg("anim2d_remove_curve_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const auto ch = aero_engine::anim2d::CurveChannelFromString(payload.GetExtraString("channel", "Opacity"));
        const std::uint32_t ki = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyIndex", 0)));
        bool ok = false;
        if (ch == aero_engine::anim2d::Anim2DCurveChannel::RootX || ch == aero_engine::anim2d::Anim2DCurveChannel::RootY) {
            ok = motionEditor_.RemoveRootMotionKeyAnim2D(ci, ch, ki);
        } else {
            ok = motionEditor_.RemoveVisualCurveKeyAnim2D(ci, vtIdx, ch, ki);
        }
        if (!ok) return false;
        SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_retime_range", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const float r0 = static_cast<float>(payload.GetExtraDouble("startSec", 0.0));
        const float r1 = static_cast<float>(payload.GetExtraDouble("endSec", 1.0));
        const float scale = static_cast<float>(payload.GetExtraDouble("timeScale", 1.0));
        if (!motionEditor_.BulkRetimeRangeAnim2D(ci, r0, r1, scale)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_upsert_root_motion_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::string chStr = payload.GetExtraString("channel", "RootX");
        const auto ch = (chStr == "RootY" || chStr == "y")
            ? aero_engine::anim2d::Anim2DCurveChannel::RootY
            : aero_engine::anim2d::Anim2DCurveChannel::RootX;
        aero_engine::anim2d::Anim2DCurveKey key{};
        key.timeSec = static_cast<float>(payload.GetExtraDouble("time", motionEditor_.CurrentTime()));
        key.value = static_cast<float>(payload.GetExtraDouble("value", payload.floatVal));
        key.interp = aero_engine::anim2d::KeyframeInterpFromString(payload.GetExtraString("interp", "EaseOut"));
        if (!motionEditor_.UpsertRootMotionKeyAnim2D(ci, ch, key)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_root_motion_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::string chStr = payload.GetExtraString("channel", "RootX");
        const auto ch = (chStr == "RootY" || chStr == "y")
            ? aero_engine::anim2d::Anim2DCurveChannel::RootY
            : aero_engine::anim2d::Anim2DCurveChannel::RootX;
        const std::uint32_t ki = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyIndex", 0)));
        if (!motionEditor_.RemoveRootMotionKeyAnim2D(ci, ch, ki)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_bulk_align_pivot", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const float px = static_cast<float>(payload.GetExtraDouble("pivotX", 0.5));
        const float py = static_cast<float>(payload.GetExtraDouble("pivotY", 0.0));
        if (!motionEditor_.BulkAlignTrackPivotsAnim2D(ci, vtIdx, px, py)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_bulk_offset_frames", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const float dx = static_cast<float>(payload.GetExtraDouble("deltaX", 0.0));
        const float dy = static_cast<float>(payload.GetExtraDouble("deltaY", 0.0));
        if (!motionEditor_.BulkOffsetTrackFramesAnim2D(ci, vtIdx, dx, dy)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_bulk_retime_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const float ts = static_cast<float>(payload.GetExtraDouble("timeScale", payload.floatVal > 0.01f ? payload.floatVal : 1.0f));
        if (!motionEditor_.BulkRetimeClipAnim2D(ci, ts)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_slot", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "SlotNew");
        const std::string base = payload.GetExtraString("base", "");
        const std::string normal = payload.GetExtraString("normal", "");
        const std::string emissive = payload.GetExtraString("emissive", "");
        const std::string mask = payload.GetExtraString("mask", "");
        const bool packed = payload.GetExtraBool("packed", false);
        const bool lit2d = payload.GetExtraBool("lit2D", true);
        const bool maskTint = payload.GetExtraBool("useMaskTint", false);
        const auto bm = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("blendMode", 0), 0, 2));
        if (!motionEditor_.AddOrPatchSlotAnim2D(name, base, normal, emissive, mask, packed, lit2d, maskTint, bm)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_slot", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("slotIndex", 0)));
        if (!motionEditor_.RemoveSlotAnim2D(si)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_upsert_skin_override", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string skin = payload.GetExtraString("skin", "AltSkin");
        aero_engine::anim2d::Anim2DSkinOverride ov{};
        ov.slotName = payload.GetExtraString("slot", "Body");
        ov.baseColorPath = payload.GetExtraString("base", "");
        ov.normalMapPath = payload.GetExtraString("normal", "");
        ov.emissiveMapPath = payload.GetExtraString("emissive", "");
        ov.hasTint = payload.GetExtraBool("hasTint", false);
        ov.tintR = static_cast<float>(payload.GetExtraDouble("tintR", 1.0));
        ov.tintG = static_cast<float>(payload.GetExtraDouble("tintG", 1.0));
        ov.tintB = static_cast<float>(payload.GetExtraDouble("tintB", 1.0));
        ov.tintA = static_cast<float>(payload.GetExtraDouble("tintA", 1.0));
        if (!motionEditor_.UpsertSkinSlotOverrideAnim2D(skin, ov)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_skin_override", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string skin = payload.GetExtraString("skin", "");
        const std::string slot = payload.GetExtraString("slot", "");
        if (!motionEditor_.RemoveSkinSlotOverrideAnim2D(skin, slot)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_skin", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("skinIndex", 0)));
        if (!motionEditor_.RemoveSkinAnim2D(si)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_equip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        aero_engine::anim2d::Anim2DEquipDef eq{};
        eq.mountName = payload.GetExtraString("mount", "WeaponSocket");
        eq.assetPath = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("asset", "");
        eq.sliceName = payload.GetExtraString("slice", "");
        eq.sortingOrderOffset = static_cast<std::int32_t>(payload.GetExtraInt("sortingOrder", 1));
        eq.visible = payload.GetExtraBool("visible", true);
        if (!motionEditor_.AddOrPatchEquipAnim2D(MOTION_EDITOR_INVALID_INDEX, eq)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_equip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t eqi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("equipIndex", 0)));
        if (!motionEditor_.RemoveEquipAnim2D(eqi)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_dir_override", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const std::int32_t dirIdx = static_cast<std::int32_t>(payload.GetExtraInt("dirIndex", static_cast<std::int64_t>(motionEditor_.Anim2dCurrentDirSlot(ci))));
        const std::int32_t frameIdx = static_cast<std::int32_t>(payload.GetExtraInt("frameIndex", std::max(0, anim2dSelectedVisualFrameIdx_)));
        if (!motionEditor_.RemoveVisualDirOverrideAnim2D(ci, vtIdx, dirIdx, frameIdx)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_mount_dir_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::uint32_t mi = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("mountIndex", std::max(0, anim2dSelectedMountIdx_))));
        const std::int32_t dirIdx = static_cast<std::int32_t>(payload.GetExtraInt("dirIndex", static_cast<std::int64_t>(motionEditor_.Anim2dCurrentDirSlot(ci))));
        if (!motionEditor_.RemoveMountDirKeyAnim2D(ci, mi, dirIdx)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_subsm", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "CombatSubSM");
        const std::string entryChild = payload.GetExtraString("entryChild", name + "_Entry");
        const std::string clipName = payload.GetExtraString("clip", "");
        const float ex = static_cast<float>(payload.GetExtraDouble("x", 300.0));
        const float ey = static_cast<float>(payload.GetExtraDouble("y", 220.0));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddSubStateMachineAnim2D(li, name, entryChild, clipName, ex, ey, &outIdx)) return false;
        (void)motionEditor_.SelectLayer(li);
        (void)motionEditor_.SelectState(outIdx);
        motionStageMode_ = MotionStageMode::StateMachine;
        inspectorShowingMotionState_ = true;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_blendspace1d", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Locomotion1D");
        const std::string px = payload.GetExtraString("paramX", "Speed");
        const float ex = static_cast<float>(payload.GetExtraDouble("x", 280.0));
        const float ey = static_cast<float>(payload.GetExtraDouble("y", 160.0));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddBlendSpace1DAnim2D(li, name, px, ex, ey, &outIdx)) return false;
        (void)motionEditor_.SelectLayer(li);
        (void)motionEditor_.SelectState(outIdx);
        motionStageMode_ = MotionStageMode::StateMachine;
        inspectorShowingMotionState_ = true;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_patch_transition_v4", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::int64_t defTi = (anim2dSelectedTransitionIdx_ >= 0) ? anim2dSelectedTransitionIdx_ : 0;
        const std::uint32_t ti = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("transitionIndex", defTi)));
        const float fade = static_cast<float>(payload.GetExtraDouble("fadeSec", 0.08));
        const std::int32_t prio = static_cast<std::int32_t>(payload.GetExtraInt("priority", 0));
        const auto intr = static_cast<aero_engine::anim2d::Anim2DInterruptSource>(
            std::clamp<std::int64_t>(payload.GetExtraInt("interruptSource", 0), 0, 3));
        const bool hasExit = payload.GetExtraBool("hasExitTime", false);
        const float exitNorm = static_cast<float>(payload.GetExtraDouble("exitTime", 0.9));
        if (!motionEditor_.PatchTransitionV4Anim2D(li, ti, fade, prio, intr, hasExit, exitNorm)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_window_cond", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::int64_t defTi = (anim2dSelectedTransitionIdx_ >= 0) ? anim2dSelectedTransitionIdx_ : 0;
        const std::uint32_t ti = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("transitionIndex", defTi)));
        const auto wKind = aero_engine::anim2d::WindowKindFromString(payload.GetExtraString("windowKind", "Cancel"));
        const std::string tag = payload.GetExtraString("tag", "");
        if (!motionEditor_.AddWindowConditionAnim2D(li, ti, wKind, tag)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_layer", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string name = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", "Overlay");
        const auto blendMode = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("blendMode", 0), 0, 1));
        const float weight = std::clamp(static_cast<float>(payload.GetExtraDouble("weight", 1.0)), 0.0f, 1.0f);
        const bool enabled = payload.GetExtraBool("enabled", true);
        std::vector<std::string> mask;
        const std::string maskCsv = payload.GetExtraString("trackMask", "");
        if (!maskCsv.empty()) {
            std::size_t p = 0u;
            while (p <= maskCsv.size()) {
                const std::size_t c = maskCsv.find(',', p);
                std::string tok = (c == std::string::npos) ? maskCsv.substr(p) : maskCsv.substr(p, c - p);
                while (!tok.empty() && tok.front() == ' ') tok.erase(tok.begin());
                while (!tok.empty() && tok.back() == ' ') tok.pop_back();
                if (!tok.empty()) mask.push_back(std::move(tok));
                if (c == std::string::npos) break;
                p = c + 1u;
            }
        }
        std::uint32_t outLi = 0u;
        if (!motionEditor_.AddLayerAnim2D(name, blendMode, weight, enabled, mask, &outLi)) return false;
        (void)motionEditor_.SelectLayer(outLi);
        SyncAnim2dPanels(Anim2DSyncMask::Navigator | Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector | Anim2DSyncMask::Stage);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_layer", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        if (!motionEditor_.RemoveLayerAnim2D(li)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::Navigator | Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector | Anim2DSyncMask::Stage);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_layer_track_mask", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::string maskCsv = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("trackMask", "");
        std::vector<std::string> mask;
        if (!maskCsv.empty()) {
            std::size_t p = 0u;
            while (p <= maskCsv.size()) {
                const std::size_t c = maskCsv.find(',', p);
                std::string tok = (c == std::string::npos) ? maskCsv.substr(p) : maskCsv.substr(p, c - p);
                while (!tok.empty() && tok.front() == ' ') tok.erase(tok.begin());
                while (!tok.empty() && tok.back() == ' ') tok.pop_back();
                if (!tok.empty()) mask.push_back(std::move(tok));
                if (c == std::string::npos) break;
                p = c + 1u;
            }
        }
        if (!motionEditor_.SetLayerTrackMaskAnim2D(li, mask)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::Navigator | Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector | Anim2DSyncMask::Stage);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_enter_subsm", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string subName = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", "");
        motionEditor_.SetAnim2dActiveSubSm(subName);
        motionStageMode_ = MotionStageMode::StateMachine;
        SyncAnim2dPanels(Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector);
        return true;
    });
    reg("anim2d_exit_subsm", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        motionEditor_.SetAnim2dActiveSubSm({});
        SyncAnim2dPanels(Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector);
        return true;
    });
    reg("anim2d_set_onion_skin_config", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        auto cfg = motionEditor_.GetAnim2dOnionSkinConfig();
        if (payload.extras.count("enabled")) {
            cfg.enabled = payload.GetExtraBool("enabled", cfg.enabled);
            motionOnionSkinEnabled_ = cfg.enabled;
        }
        if (payload.extras.count("prevFrames")) cfg.prevFrames = static_cast<int>(std::clamp<std::int64_t>(payload.GetExtraInt("prevFrames", cfg.prevFrames), 0, 5));
        if (payload.extras.count("nextFrames")) cfg.nextFrames = static_cast<int>(std::clamp<std::int64_t>(payload.GetExtraInt("nextFrames", cfg.nextFrames), 0, 5));
        if (payload.extras.count("opacity")) cfg.baseOpacity = std::clamp(static_cast<float>(payload.GetExtraDouble("opacity", cfg.baseOpacity)), 0.05f, 0.85f);
        if (payload.extras.count("wrapLoop")) cfg.wrapLoop = payload.GetExtraBool("wrapLoop", cfg.wrapLoop);
        if (payload.extras.count("drawInFront")) cfg.drawInFront = payload.GetExtraBool("drawInFront", cfg.drawInFront);
        motionEditor_.SetAnim2dOnionSkinConfig(cfg);
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_set_stage_guides", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        auto cfg = motionEditor_.GetAnim2dStageGuides();
        if (payload.extras.count("checkerboard")) cfg.showCheckerboard = payload.GetExtraBool("checkerboard", cfg.showCheckerboard);
        if (payload.extras.count("pixelGrid")) cfg.showPixelGrid = payload.GetExtraBool("pixelGrid", cfg.showPixelGrid);
        if (payload.extras.count("groundLine")) cfg.showGroundLine = payload.GetExtraBool("groundLine", cfg.showGroundLine);
        if (payload.extras.count("pivotCrosshair")) cfg.showPivotCrosshair = payload.GetExtraBool("pivotCrosshair", cfg.showPivotCrosshair);
        if (payload.extras.count("rootMotionTrail")) cfg.showRootMotionTrail = payload.GetExtraBool("rootMotionTrail", cfg.showRootMotionTrail);
        if (payload.extras.count("gpuPreview")) cfg.useGpuPreviewHost = payload.GetExtraBool("gpuPreview", cfg.useGpuPreviewHost);
        if (payload.extras.count("useGpuPreviewHost")) cfg.useGpuPreviewHost = payload.GetExtraBool("useGpuPreviewHost", cfg.useGpuPreviewHost);
        if (payload.extras.count("previewLighting")) cfg.previewLighting = payload.GetExtraBool("previewLighting", cfg.previewLighting);
        motionEditor_.SetAnim2dStageGuides(cfg);
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_set_layer_weight", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const float w = static_cast<float>(payload.GetExtraDouble("weight", payload.floatVal));
        if (!motionEditor_.SetRuntimeLayerWeightAnim2D(li, w)) return false;
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_set_work_area", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const bool en = payload.GetExtraBool("enabled", !motionEditor_.GetAnim2dWorkArea().enabled);
        const float s = static_cast<float>(payload.GetExtraDouble("startSec", 0.0));
        const float e = static_cast<float>(payload.GetExtraDouble("endSec", 0.0));
        motionEditor_.SetAnim2dWorkArea(en, s, e);
        SyncMotionTimelineToUi();
        return true;
    });
    reg("anim2d_play_audio_preview", [this](const EditorCommandPayload& payload) {
        if (payload.GetExtraBool("stop", false)) {
#if defined(_WIN32)
            (void)PlaySoundW(nullptr, nullptr, 0);
#endif
            return true;
        }
        std::string relPath = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("path", "");
        if (relPath.empty() && motionEditor_.IsLoaded() && motionEditor_.IsAnim2d()) {
            const auto* a2 = motionEditor_.GetAnim2DAsset();
            const std::uint32_t ci = motionEditor_.ActiveClipIndex();
            const std::int32_t ai = static_cast<std::int32_t>(payload.GetExtraInt("audioIndex", anim2dSelectedAudioIdx_));
            if (a2 && ci < a2->clips.size() && ai >= 0 && static_cast<std::size_t>(ai) < a2->clips[ci].audios.size()) {
                relPath = a2->clips[ci].audios[static_cast<std::size_t>(ai)].audioPath;
            }
        }
        if (relPath.empty()) return false;
        std::filesystem::path absWav = U8Path(relPath);
        if (!absWav.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            absWav = (assetDb_.ProjectRoot() / absWav).lexically_normal();
        }
        std::error_code ec;
        if (!std::filesystem::is_regular_file(absWav, ec)) return false;
#if defined(_WIN32)
        (void)PlaySoundW(absWav.wstring().c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
        return true;
#else
        return false;
#endif
    });
    reg("motion_add_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const auto clips = motionEditor_.GetClips();
        std::string name = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", "Clip_" + std::to_string(clips.size() + 1u));
        const float dur = std::max(0.1f, static_cast<float>(payload.GetExtraDouble("duration", payload.floatVal > 0.0f ? payload.floatVal : 1.0f)));
        const auto loopMode = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("loopMode", 1), 0, 2));
        std::uint32_t newClipIdx = 0u;
        const bool ok = motionEditor_.AddClip(name, dur, loopMode, &newClipIdx);
        if (ok) {
            (void)motionEditor_.SelectClip(newClipIdx);
            if (motionEditor_.IsAnim2d()) {
                motionStageMode_ = MotionStageMode::Animate;
                anim2dCanvasKind_ = "clip";
                anim2dSelectedFocusKind_ = "clip";
                inspectorShowingMotionState_ = false;
            }
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t cIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const bool ok = motionEditor_.RemoveClip(cIdx);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_set_clip_group", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t cIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::string grp = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("groupName");
        const float fps = static_cast<float>(payload.GetExtraDouble("fps", payload.floatVal > 0.5f ? payload.floatVal : 0.0));
        const bool ok = motionEditor_.SetClipGroupAndFps(cIdx, grp, fps);
        if (ok) {
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
        }
        return ok;
    });
    reg("motion_import_atlas_slices", [this](const EditorCommandPayload& payload) {
        std::string texRel = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("texturePath");
        std::vector<SpriteSliceRect> slices;
        if (texRel.empty() && activeTextureLoaded_ && !inspectedAssetPath_.empty()) {
            texRel = inspectedAssetPath_;
            slices = activeTextureImport_.slices;
        }
        if (slices.empty() && !texRel.empty()) {
            std::filesystem::path absTex = U8Path(texRel);
            if (!absTex.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                absTex = assetDb_.ProjectRoot() / absTex;
            }
            TextureImportSettings imp{};
            const std::filesystem::path impPath = U8Path(ToUtf8GenericStr(absTex) + ".import");
            if (SpriteSheetSlicer::LoadTextureImportSidecar(impPath, imp, nullptr)) {
                slices = std::move(imp.slices);
            }
            if (!assetDb_.ProjectRoot().empty()) {
                std::error_code ec;
                const auto rel = std::filesystem::relative(absTex, assetDb_.ProjectRoot(), ec);
                if (!ec) texRel = ToUtf8GenericStr(rel);
            }
        }
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Motion", "No sprite slices found in texture .import to build frame clip");
            return false;
        }
        const std::string prefix = payload.GetExtraString("prefix");
        const std::string slicesCsv = payload.GetExtraString("slicesCsv");
        std::vector<std::string> selectedNames;
        if (!slicesCsv.empty()) {
            std::size_t pos = 0u;
            while (pos <= slicesCsv.size()) {
                const std::size_t sep = slicesCsv.find_first_of("|,", pos);
                const std::string part = (sep == std::string::npos) ? slicesCsv.substr(pos) : slicesCsv.substr(pos, sep - pos);
                if (!part.empty()) selectedNames.push_back(part);
                if (sep == std::string::npos) break;
                pos = sep + 1u;
            }
        } else {
            for (const auto& s : slices) {
                if (prefix.empty() || s.name.rfind(prefix, 0) == 0) {
                    selectedNames.push_back(s.name);
                }
            }
            if (selectedNames.empty() && !prefix.empty()) {
                std::string lowPref = prefix;
                for (char& ch : lowPref) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                for (const auto& s : slices) {
                    std::string lowName = s.name;
                    for (char& ch : lowName) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    if (lowName.find(lowPref) != std::string::npos) {
                        selectedNames.push_back(s.name);
                    }
                }
            }
        }
        if (selectedNames.empty()) return false;

        if (!motionEditor_.IsLoaded() || payload.GetExtraBool("createNew", false)) {
            const std::string baseName = std::filesystem::path(texRel).stem().string();
            std::filesystem::path createdPath;
            const std::string fmt = payload.GetExtraString("format", "anim2d");
            if (fmt == "amob") {
                if (!CreateNewMotionAsset("animations", baseName.empty() ? "SpriteMotion" : baseName, 256.0f, 256.0f, true, &createdPath)) {
                    return false;
                }
            } else {
                const float fpsInit = static_cast<float>(payload.GetExtraDouble("fps", 12.0));
                if (!CreateNewAnim2dAsset("anims", baseName.empty() ? "SpriteActor2D" : baseName, 100.0f, fpsInit, true, &createdPath)) {
                    return false;
                }
            }
        }
        const std::string slotName = payload.GetExtraString("slotName", motionEditor_.IsAnim2d() ? "body" : "BodySprite");
        const std::string clipName = payload.GetExtraString("clipName", prefix.empty() ? "SpriteAction" : prefix);
        const std::string groupName = payload.GetExtraString("groupName", "SpriteActions");
        const float fps = static_cast<float>(payload.GetExtraDouble("fps", 12.0));
        const std::uint32_t holdFrames = static_cast<std::uint32_t>(std::max<std::int64_t>(1, payload.GetExtraInt("holdFrames", 1)));
        const bool loop = payload.GetExtraBool("loop", true);

        std::uint32_t outIdx = 0u;
        bool ok = false;
        if (motionEditor_.IsAnim2d()) {
            const std::string nrm = payload.GetExtraString("normalPath");
            const std::string ems = payload.GetExtraString("emissivePath");
            const std::int32_t dmOverride = static_cast<std::int32_t>(payload.GetExtraInt("dirMode", -1));
            ok = motionEditor_.AutoGroupSlicesToClipsAnim2D(slotName, texRel, nrm, ems, selectedNames, dmOverride, fps, &outIdx);
        } else {
            ok = motionEditor_.AppendSpriteFramesToClip(
                slotName, clipName, groupName, texRel, selectedNames, fps, holdFrames, loop, &outIdx);
        }
        if (ok) {
            if (payload.GetExtraBool("addState", false)) {
                if (motionEditor_.GetSummary().stateMachineCount == 0u) {
                    (void)motionEditor_.AddStateMachine("MainSM", nullptr);
                }
                const std::uint32_t lIdx = motionEditor_.ActiveLayerIndex();
                const auto existingStates = motionEditor_.GetLayerStates(lIdx);
                std::uint32_t existingSt = MOTION_EDITOR_INVALID_INDEX;
                for (const auto& st : existingStates) {
                    if (st.name == clipName || st.clipIndex == outIdx) {
                        existingSt = st.localIndex;
                        break;
                    }
                }
                if (existingSt == MOTION_EDITOR_INVALID_INDEX) {
                    (void)motionEditor_.AddState(lIdx, clipName, outIdx, 3u, &existingSt);
                }
                if (existingSt != MOTION_EDITOR_INVALID_INDEX) {
                    (void)motionEditor_.SelectState(existingSt);
                    inspectorShowingMotionState_ = true;
                }
            }
            motionScrubForceSeek_ = true;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Motion",
                "Imported " + std::to_string(selectedNames.size()) + " sprite frames into '" + groupName + "/" + clipName + "'");
        }
        return ok;
    });
    reg("motion_add_sm_state", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        if (motionEditor_.GetSummary().stateMachineCount == 0u) {
            (void)motionEditor_.AddStateMachine("MainSM", nullptr);
        }
        const std::uint32_t layerIdx = motionEditor_.ActiveLayerIndex();
        const auto states = motionEditor_.GetLayerStates(layerIdx);
        std::string stName = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", "State_" + std::to_string(states.size() + 1u));
        std::uint32_t clipIdx = MOTION_EDITOR_INVALID_INDEX;
        if (payload.extras.count("clipIndex")) {
            clipIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)));
        } else if (payload.GetExtraBool("createClip", false)) {
            const float dur = std::max(0.1f, static_cast<float>(payload.GetExtraDouble("duration", 1.0)));
            (void)motionEditor_.AddClip(stName, dur, 1u, &clipIdx);
        } else {
            const auto clips = motionEditor_.GetClips();
            clipIdx = !clips.empty() ? motionEditor_.ActiveClipIndex() : MOTION_EDITOR_INVALID_INDEX;
        }
        std::uint32_t newStIdx = 0u;
        const bool ok = motionEditor_.AddState(layerIdx, stName, clipIdx, 3u, &newStIdx);
        if (ok) {
            motionScrubForceSeek_ = true;
            (void)motionEditor_.SelectState(newStIdx);
            inspectorShowingMotionState_ = true;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_sm_state", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t layerIdx = motionEditor_.ActiveLayerIndex();
        const std::uint32_t stIdx = payload.extras.count("stateIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("stateIndex", 0)))
            : motionEditor_.SelectedStateIndex();
        if (stIdx == MOTION_EDITOR_INVALID_INDEX) return false;
        const bool ok = motionEditor_.RemoveState(layerIdx, stIdx);
        if (ok) {
            inspectorShowingMotionState_ = false;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_input", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Param");
        const std::int64_t maxKind = motionEditor_.IsAnim2d() ? 3 : 2;
        const std::uint8_t kind = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("kind", 0), 0, maxKind));
        const float defVal = static_cast<float>(payload.GetExtraDouble("defaultValue", payload.floatVal));
        const bool ok = motionEditor_.AddInput(name, kind, defVal, nullptr);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_input", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t inIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("inputIndex", 0)));
        const bool ok = motionEditor_.RemoveInput(inIdx);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_condition", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t trIdx = MOTION_EDITOR_INVALID_INDEX;
        if (payload.extras.count("transitionGlobalIndex")) {
            trIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("transitionGlobalIndex", 0)));
        } else {
            const auto allTr = motionEditor_.GetLayerTransitions(motionEditor_.ActiveLayerIndex());
            const std::uint32_t selSt = motionEditor_.SelectedStateIndex();
            for (const auto& t : allTr) {
                if (selSt != MOTION_EDITOR_INVALID_INDEX && t.fromStateIndex == selSt) {
                    trIdx = t.globalIndex;
                    break;
                }
            }
            if (trIdx == MOTION_EDITOR_INVALID_INDEX && !allTr.empty()) {
                trIdx = allTr.front().globalIndex;
            }
        }
        if (trIdx == MOTION_EDITOR_INVALID_INDEX) return false;
        const std::uint32_t inIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("inputIndex", 0)));
        const std::uint8_t op = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("op", 0), 0, 6));
        const float thresh = static_cast<float>(payload.GetExtraDouble("threshold", payload.floatVal));
        const bool ok = motionEditor_.AddTransitionCondition(trIdx, inIdx, op, thresh, nullptr);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionStateMachineToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_condition", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t trIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("transitionGlobalIndex", 0)));
        const std::uint32_t condLocalIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("condLocalIndex", 0)));
        const bool ok = motionEditor_.RemoveTransitionCondition(trIdx, condLocalIdx);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionStateMachineToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });

    auto seqSelectKeysHandler = [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        if (payload.GetExtraBool("clear", false) && payload.GetExtraString("keys").empty()) {
            selectedSequencerKeys_.clear();
        } else {
            selectedSequencerKeys_ = parseKeyframeRefs(payload);
        }
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (!selectedSequencerKeys_.empty()) {
                (void)motionEditor_.SelectLocalTrack(static_cast<std::uint32_t>(selectedSequencerKeys_.front().trackIdx));
                if (motionEditor_.IsAnim2d()) {
                    const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
                    const auto& selRef = selectedSequencerKeys_.front();
                    if (selRef.trackIdx < tracks.size()) {
                        const auto keys = motionEditor_.GetTrackKeyframes(tracks[selRef.trackIdx].globalIndex);
                        if (selRef.keyIdx < keys.size()) {
                            motionScrubForceSeek_ = true;
                            (void)motionEditor_.ScrubActiveClip(keys[selRef.keyIdx].timeSec, nullptr);
                            SyncMotionPlaybackTickToUi();
                            SyncInspectorToUi();
                            (void)RenderMotionViewportAndPublishTexture();
                        }
                    }
                }
            }
            SyncMotionTimelineToUi();
        } else {
            if (!selectedSequencerKeys_.empty() &&
                selectedSequencerKeys_.front().trackIdx < sequencerEditor_.Clip().floatTracks.size()) {
                activeSequencerTrackIdx_ = selectedSequencerKeys_.front().trackIdx;
            }
            SyncSequencerToUi();
        }
        return true;
    };
    reg("seq_select_keys", seqSelectKeysHandler);
    reg("seq_select_key", seqSelectKeysHandler);

    auto seqDeleteKeysHandler = [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const auto refs = parseKeyframeRefs(payload);
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (motionEditor_.IsAnim2d() && anim2dSelectedKeyframeIdx_ >= 0) {
                const std::uint32_t ci = motionEditor_.ActiveClipIndex();
                const std::string selKind = (anim2dSelectedFocusKind_ == "mount")
                    ? "mount"
                    : (anim2dSelectedFocusKind_ == "audio" ? "audio" : "visual");
                const std::uint32_t selIdx = static_cast<std::uint32_t>(std::max(0,
                    selKind == "mount" ? anim2dSelectedMountIdx_
                        : (selKind == "audio" ? anim2dSelectedAudioIdx_ : anim2dSelectedVisualTrackIdx_)));
                if (motionEditor_.RemoveTrackKeyframeAnim2D(ci, selKind, selIdx, static_cast<std::uint32_t>(anim2dSelectedKeyframeIdx_))) {
                    anim2dSelectedKeyframeIdx_ = -1;
                    (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime(), nullptr);
                    transactionBus_.BreakCoalesceChain();
                    SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (refs.empty()) return false;
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            // Delete in descending local key index order so indices don't shift mid-loop
            std::vector<KeyframeRef> sorted = refs;
            std::sort(sorted.begin(), sorted.end(), [](const KeyframeRef& a, const KeyframeRef& b) {
                return (a.trackIdx != b.trackIdx) ? (a.trackIdx > b.trackIdx) : (a.keyIdx > b.keyIdx);
            });
            bool anyOk = false;
            for (const auto& r : sorted) {
                if (r.trackIdx >= tracks.size()) continue;
                if (motionEditor_.RemoveKeyframe(tracks[r.trackIdx].globalIndex, static_cast<std::uint32_t>(r.keyIdx))) {
                    anyOk = true;
                }
            }
            if (anyOk) {
                selectedSequencerKeys_.clear();
                if (motionEditor_.IsAnim2d()) {
                    (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime(), nullptr);
                }
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return anyOk;
        }
        const bool ok = sequencerEditor_.DeleteFloatKeys(refs);
        if (ok) {
            selectedSequencerKeys_.clear();
            transactionBus_.BreakCoalesceChain();
            SyncSequencerToUi();
            SyncInspectorToUi();
            RenderSceneViewportAndPublishTexture();
            RenderGameViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    };
    reg("seq_delete_keys", seqDeleteKeysHandler);
    reg("seq_delete_key", seqDeleteKeysHandler);

    reg("seq_move_keys", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const double dt = payload.GetExtraDouble("dt", static_cast<double>(payload.pointerX));
        const float dv = static_cast<float>(payload.GetExtraDouble("dv", static_cast<double>(payload.pointerY)));
        const int phase = payload.extras.count("editPhase")
            ? static_cast<int>(payload.GetExtraInt("editPhase", -1))
            : payload.editPhase;
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            auto collectRefs = [&]() {
                motionDragStartKeys_.clear();
                motionDragKeyGlobalIndices_.clear();
                const auto refs = parseKeyframeRefs(payload);
                for (const auto& r : refs) {
                    if (r.trackIdx >= tracks.size()) continue;
                    const auto keys = motionEditor_.GetTrackKeyframes(tracks[r.trackIdx].globalIndex);
                    if (r.keyIdx >= keys.size()) continue;
                    motion_editor_keyframe_t raw{};
                    if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), keys[r.keyIdx].globalIndex, &raw) == MOTION_EDITOR_OK) {
                        motionDragStartKeys_.push_back(raw);
                        motionDragKeyGlobalIndices_.push_back(keys[r.keyIdx].globalIndex);
                    }
                }
            };
            bool ok = false;
            bool committed = false;
            if (phase == 0 && !payload.GetExtraBool("oneshot", false)) {
                collectRefs();
                ok = !motionDragKeyGlobalIndices_.empty() && motionEditor_.BeginLiveDrag();
            } else if (phase == 1) {
                if (!motionEditor_.IsLiveDragActive()) {
                    collectRefs();
                    (void)motionEditor_.BeginLiveDrag();
                }
                for (std::size_t i = 0u; i < motionDragKeyGlobalIndices_.size(); ++i) {
                    motion_editor_keyframe_t kf = motionDragStartKeys_[i];
                    kf.time_sec = std::max(0.0f, kf.time_sec + static_cast<float>(dt));
                    kf.scalar_value = kf.scalar_value + dv;
                    if (motionEditor_.PatchKeyframeLive(motionDragKeyGlobalIndices_[i], kf)) ok = true;
                }
            } else if (phase == 2 && motionEditor_.IsLiveDragActive()) {
                if (std::fabs(dt) > 1e-6 || std::fabs(dv) > 1e-6) {
                    for (std::size_t i = 0u; i < motionDragKeyGlobalIndices_.size(); ++i) {
                        motion_editor_keyframe_t kf = motionDragStartKeys_[i];
                        kf.time_sec = std::max(0.0f, kf.time_sec + static_cast<float>(dt));
                        kf.scalar_value = kf.scalar_value + dv;
                        (void)motionEditor_.PatchKeyframeLive(motionDragKeyGlobalIndices_[i], kf);
                    }
                }
                ok = motionEditor_.EndLiveDrag("Drag Motion Keyframes");
                motionDragStartKeys_.clear();
                motionDragKeyGlobalIndices_.clear();
                committed = ok;
            } else {
                collectRefs();
                const std::string mKey = payload.GetExtraString("mergeKey");
                for (std::size_t i = 0u; i < motionDragKeyGlobalIndices_.size(); ++i) {
                    motion_editor_keyframe_t kf = motionDragStartKeys_[i];
                    kf.time_sec = std::max(0.0f, kf.time_sec + static_cast<float>(dt));
                    kf.scalar_value = kf.scalar_value + dv;
                    if (motionEditor_.PatchKeyframe(motionDragKeyGlobalIndices_[i], kf, mKey)) ok = true;
                }
                motionDragStartKeys_.clear();
                motionDragKeyGlobalIndices_.clear();
                committed = ok && mKey.empty();
            }
            if (ok) {
                (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime(), nullptr);
                SyncMotionToUi();
                if (committed) {
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                }
            }
            return ok;
        }
        bool ok = false;
        bool committed = false;
        if (phase == 0 && !payload.GetExtraBool("oneshot", false)) {
            dragStartSequencerKeys_ = selectedSequencerKeys_;
            const auto refs = parseKeyframeRefs(payload);
            ok = sequencerEditor_.BeginKeyDrag(refs);
        } else if (phase == 1) {
            if (!sequencerEditor_.IsKeyDragActive()) {
                dragStartSequencerKeys_ = selectedSequencerKeys_;
                (void)sequencerEditor_.BeginKeyDrag(parseKeyframeRefs(payload));
            }
            ok = sequencerEditor_.UpdateKeyDrag(dt, dv);
            if (ok) {
                selectedSequencerKeys_ = !dragStartSequencerKeys_.empty()
                    ? sequencerEditor_.RemapFromDragStart(dragStartSequencerKeys_)
                    : sequencerEditor_.RemappedDragKeys();
            }
        } else if (phase == 2 && sequencerEditor_.IsKeyDragActive()) {
            if (std::fabs(dt) > 1e-6 || std::fabs(dv) > 1e-6) {
                (void)sequencerEditor_.UpdateKeyDrag(dt, dv);
            }
            ok = sequencerEditor_.EndKeyDrag();
            if (ok) {
                selectedSequencerKeys_ = !dragStartSequencerKeys_.empty()
                    ? sequencerEditor_.RemapFromDragStart(dragStartSequencerKeys_)
                    : sequencerEditor_.RemappedDragKeys();
            }
            dragStartSequencerKeys_.clear();
            committed = ok;
        } else {
            const auto refs = parseKeyframeRefs(payload);
            const std::string mergeKey = payload.GetExtraString("mergeKey");
            ok = sequencerEditor_.MoveFloatKeys(refs, dt, dv, mergeKey);
            if (ok && !selectedSequencerKeys_.empty()) {
                selectedSequencerKeys_ = sequencerEditor_.RemapFromDragStart(selectedSequencerKeys_);
            }
            committed = ok && mergeKey.empty();
        }
        if (ok) {
            sequencerEditor_.Seek(
                sequencerEditor_.CurrentTime(),
                [this](std::uint64_t eid, std::string_view path, float val) {
                    ApplyTimelineSampleToSchema(eid, path, val);
                });
            SyncSequencerToUi();
            RenderSceneViewportAndPublishTexture();
            RenderGameViewportAndPublishTexture();
            if (committed) {
                SyncInspectorToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
        }
        return ok;
    });

    struct MotionCopiedKeyEntry {
        std::size_t localTrackIdx = 0u;
        float relTimeSec = 0.0f;
        motion_editor_keyframe_t kf{};
    };
    auto sharedMotionClipboard = std::make_shared<std::vector<MotionCopiedKeyEntry>>();

    reg("seq_copy_keys", [this, parseKeyframeRefs, sharedMotionClipboard](const EditorCommandPayload& payload) {
        const auto refs = parseKeyframeRefs(payload);
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (motionEditor_.IsAnim2d()) {
                const auto* a2 = motionEditor_.GetAnim2DAsset();
                const std::uint32_t ci = motionEditor_.ActiveClipIndex();
                if (!a2 || ci >= a2->clips.size()) return false;
                const auto& clip = a2->clips[ci];
                anim2dKeyClipboard_.clear();
                float minT = 1e9f;
                const std::string selKind = (anim2dSelectedFocusKind_ == "mount")
                    ? "mount"
                    : (anim2dSelectedFocusKind_ == "audio" ? "audio" : "visual");
                const std::uint32_t selIdx = static_cast<std::uint32_t>(std::max(0,
                    selKind == "mount" ? anim2dSelectedMountIdx_
                        : (selKind == "audio" ? anim2dSelectedAudioIdx_ : anim2dSelectedVisualTrackIdx_)));
                const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>* kfs = nullptr;
                if (selKind == "visual" && selIdx < clip.visualTracks.size()) kfs = &clip.visualTracks[selIdx].keyframes;
                else if (selKind == "mount" && selIdx < clip.mounts.size()) kfs = &clip.mounts[selIdx].keyframes;
                else if (selKind == "audio" && selIdx < clip.audios.size()) kfs = &clip.audios[selIdx].keyframes;
                if (kfs && anim2dSelectedKeyframeIdx_ >= 0 &&
                    static_cast<std::size_t>(anim2dSelectedKeyframeIdx_) < kfs->size()) {
                    const auto& kf = (*kfs)[static_cast<std::size_t>(anim2dSelectedKeyframeIdx_)];
                    minT = std::min(minT, kf.timeSec);
                    anim2dKeyClipboard_.push_back(Anim2dCopiedTrackKey{selKind, selIdx, kf.timeSec, kf});
                }
                for (auto& item : anim2dKeyClipboard_) {
                    item.relTimeSec = std::max(0.0f, item.relTimeSec - minT);
                }
                return !anim2dKeyClipboard_.empty();
            }
            if (refs.empty()) return false;
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            sharedMotionClipboard->clear();
            float minT = 1e9f;
            for (const auto& r : refs) {
                if (r.trackIdx >= tracks.size()) continue;
                const auto keys = motionEditor_.GetTrackKeyframes(tracks[r.trackIdx].globalIndex);
                if (r.keyIdx >= keys.size()) continue;
                motion_editor_keyframe_t kf{};
                if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), keys[r.keyIdx].globalIndex, &kf) == MOTION_EDITOR_OK) {
                    minT = std::min(minT, kf.time_sec);
                    sharedMotionClipboard->push_back(MotionCopiedKeyEntry{r.trackIdx, kf.time_sec, kf});
                }
            }
            for (auto& e : *sharedMotionClipboard) {
                e.relTimeSec = std::max(0.0f, e.relTimeSec - minT);
            }
            return !sharedMotionClipboard->empty();
        }
        std::vector<std::pair<std::size_t, std::size_t>> pairs;
        pairs.reserve(refs.size());
        for (const auto& r : refs) pairs.emplace_back(r.trackIdx, r.keyIdx);
        return sequencerEditor_.CopyKeys(pairs) > 0u;
    });

    reg("seq_paste_keys", [this, sharedMotionClipboard](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (motionEditor_.IsAnim2d()) {
                if (anim2dKeyClipboard_.empty()) return false;
                const std::uint32_t ci = motionEditor_.ActiveClipIndex();
                const float baseT = payload.GetExtraBool("hasTime", false)
                    ? payload.sequencerTime
                    : motionEditor_.CurrentTime();
                bool anyPasted = false;
                for (const auto& item : anim2dKeyClipboard_) {
                    auto kf = item.kf;
                    kf.timeSec = std::max(0.0f, baseT + item.relTimeSec);
                    if (motionEditor_.UpsertTrackKeyframeAnim2D(ci, item.kind, item.trackIdx, kf.timeSec, kf, nullptr)) {
                        anyPasted = true;
                    }
                }
                if (!anyPasted) return false;
                transactionBus_.BreakCoalesceChain();
                SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
            if (sharedMotionClipboard->empty()) return false;
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            const float baseT = payload.GetExtraBool("hasTime", false)
                ? payload.sequencerTime
                : motionEditor_.CurrentTime();
            bool anyPasted = false;
            for (const auto& item : *sharedMotionClipboard) {
                if (item.localTrackIdx >= tracks.size()) continue;
                motion_editor_keyframe_t kf = item.kf;
                kf.time_sec = std::max(0.0f, baseT + item.relTimeSec);
                if (motionEditor_.AddKeyframe(tracks[item.localTrackIdx].globalIndex, kf, nullptr)) {
                    anyPasted = true;
                }
            }
            if (!anyPasted) return false;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        const double targetT = payload.GetExtraBool("hasTime", false)
            ? static_cast<double>(payload.sequencerTime)
            : sequencerEditor_.CurrentTime();
        const std::size_t pasted = sequencerEditor_.PasteKeysAt(targetT);
        if (pasted == 0u) return false;
        transactionBus_.BreakCoalesceChain();
        SyncSequencerToUi();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("seq_set_tangent_handle", [this](const EditorCommandPayload& payload) {
        const std::size_t ti = static_cast<std::size_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(activeSequencerTrackIdx_))));
        const std::size_t ki = static_cast<std::size_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyIdx", 0)));
        const bool isOut = payload.GetExtraBool("isOutHandle", true);
        const double ht = payload.GetExtraDouble("handleTime", sequencerEditor_.CurrentTime());
        const float hv = static_cast<float>(payload.GetExtraDouble("handleValue", 0.0));
        const std::string mergeKey = payload.GetExtraString("mergeKey");
        const int phase = payload.extras.count("editPhase")
            ? static_cast<int>(payload.GetExtraInt("editPhase", -1))
            : payload.editPhase;
        const bool ok = sequencerEditor_.SetKeyTangentFromHandle(ti, ki, isOut, ht, hv, mergeKey);
        if (ok) {
            if (mergeKey.empty() || phase == 2) {
                transactionBus_.BreakCoalesceChain();
                SyncUndoHistoryToUi();
            }
            SyncSequencerToUi();
            RenderSceneViewportAndPublishTexture();
            SyncStatusBarToUi();
        }
        return ok;
    });

    reg("seq_set_tangent_mode", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        auto refs = parseKeyframeRefs(payload);
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            if (tracks.empty()) return false;
            const std::uint32_t activeTr = std::min<std::uint32_t>(
                motionEditor_.ActiveLocalTrackIndex(), static_cast<std::uint32_t>(tracks.size() - 1u));
            if (refs.empty()) {
                refs.push_back(KeyframeRef{activeTr, 0u});
            }
            const int uiMode = static_cast<int>(
                payload.extras.count("mode")
                    ? payload.GetExtraInt("mode", 2)
                    : payload.GetExtraInt("tangentMode", 2));
            // Aligned with MotionInterpKind & KeyframeInterpMode: 0=Linear, 1=Hold, 2=CubicBezier, 4=Spring
            const std::uint8_t motionInterp = (uiMode == 0) ? 0u : (uiMode == 1 ? 1u : (uiMode == 4 ? 4u : 2u));
            bool anyOk = false;
            for (const auto& r : refs) {
                if (r.trackIdx >= tracks.size()) continue;
                const auto keys = motionEditor_.GetTrackKeyframes(tracks[r.trackIdx].globalIndex);
                if (r.keyIdx >= keys.size()) continue;
                motion_editor_keyframe_t kf{};
                if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), keys[r.keyIdx].globalIndex, &kf) != MOTION_EDITOR_OK) {
                    continue;
                }
                kf.interp_kind = motionInterp;
                if (motionInterp == 2u && kf.p0 == 0.0f && kf.p1 == 0.0f && kf.p2 == 0.0f && kf.p3 == 0.0f) {
                    kf.p0 = 0.42f; kf.p1 = 0.0f; kf.p2 = 0.58f; kf.p3 = 1.0f;
                }
                if (motionEditor_.PatchKeyframe(keys[r.keyIdx].globalIndex, kf, "Motion.TangentMode")) {
                    anyOk = true;
                }
            }
            if (anyOk) {
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return anyOk;
        }
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        if (refs.empty() && activeSequencerTrackIdx_ < tracks.size() && !tracks[activeSequencerTrackIdx_].keys.empty()) {
            refs.push_back(KeyframeRef{activeSequencerTrackIdx_, 0u});
        }
        const int modeInt = std::clamp(
            static_cast<int>(payload.extras.count("mode")
                ? payload.GetExtraInt("mode", static_cast<std::int64_t>(KeyframeInterpMode::CubicBezier))
                : payload.GetExtraInt("tangentMode", static_cast<std::int64_t>(KeyframeInterpMode::CubicBezier))),
            0, 2);
        const auto mode = static_cast<KeyframeInterpMode>(modeInt);
        bool anyOk = false;
        for (const auto& ref : refs) {
            if (ref.trackIdx >= tracks.size() || ref.keyIdx >= tracks[ref.trackIdx].keys.size()) continue;
            const auto& keys = tracks[ref.trackIdx].keys;
            const auto& k = keys[ref.keyIdx];
            float inT = k.inTangent;
            float outT = k.outTangent;
            if (payload.extras.count("inTangent") || payload.extras.count("outTangent")) {
                inT = static_cast<float>(payload.GetExtraDouble("inTangent", inT));
                outT = static_cast<float>(payload.GetExtraDouble("outTangent", outT));
            } else if (mode == KeyframeInterpMode::CubicBezier && std::fabs(inT) < 1e-5f && std::fabs(outT) < 1e-5f) {
                if (ref.keyIdx > 0u && ref.keyIdx + 1u < keys.size()) {
                    const double dtTotal = std::max(1e-3, keys[ref.keyIdx + 1u].time - keys[ref.keyIdx - 1u].time);
                    const float slope = static_cast<float>((keys[ref.keyIdx + 1u].value - keys[ref.keyIdx - 1u].value) / dtTotal);
                    inT = slope;
                    outT = slope;
                } else {
                    inT = 0.45f;
                    outT = 0.45f;
                }
            } else if (mode == KeyframeInterpMode::Linear) {
                inT = 0.0f;
                outT = 0.0f;
            }
            if (sequencerEditor_.SetKeyTangents(ref.trackIdx, ref.keyIdx, inT, outT, mode, "Sequencer.TangentMode")) {
                anyOk = true;
            }
        }
        if (anyOk) {
            transactionBus_.BreakCoalesceChain();
            SyncSequencerToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
        }
        return anyOk;
    });

    // Visual Graph Editor
    reg("graph_add_node", [this](const EditorCommandPayload& payload) {
        std::string kindOrTitle = payload.graphNodeKind.empty() ? payload.textPayload : payload.graphNodeKind;
        if (kindOrTitle.empty()) {
            if (graphEditor_.Domain() == VisualGraphDomain::BehaviorTree) kindOrTitle = "Action";
            else if (graphEditor_.Domain() == VisualGraphDomain::ShaderGraph) kindOrTitle = "ColorConst";
            else kindOrTitle = "State";
        }
        const auto existingNodes = graphEditor_.BuildViewNodes();
        const std::size_t idx = existingNodes.size();
        float nx = 60.0f + static_cast<float>(idx % 4u) * 210.0f;
        float ny = 60.0f + static_cast<float>(idx / 4u) * 125.0f;
        if (payload.GetExtraBool("hasCanvasPos", false)) {
            nx = static_cast<float>(payload.GetExtraDouble("canvasX", static_cast<double>(payload.pointerX)));
            ny = static_cast<float>(payload.GetExtraDouble("canvasY", static_cast<double>(payload.pointerY)));
        }
        const std::string addedId = graphEditor_.AddNode(kindOrTitle, nx, ny);
        if (!addedId.empty()) {
            if (payload.GetExtraBool("autoConnect", false) && !payload.graphFromNode.empty()) {
                const bool dragIsOut = payload.GetExtraBool("dragIsOut", true);
                const std::string& dragNode = payload.graphFromNode;
                const std::string& dragPin = payload.graphFromPin;
                const auto updatedNodes = graphEditor_.BuildViewNodes();
                for (const auto& vn : updatedNodes) {
                    if (vn.id != addedId) continue;
                    if (dragIsOut && !vn.inputs.empty()) {
                        (void)graphEditor_.ConnectPins(dragNode, dragPin, addedId, vn.inputs.front(), "");
                    } else if (!dragIsOut && !vn.outputs.empty()) {
                        (void)graphEditor_.ConnectPins(addedId, vn.outputs.front(), dragNode, dragPin, "");
                    }
                    break;
                }
            }
            transactionBus_.BreakCoalesceChain();
            selectedGraphNodeId_ = addedId;
            selectedGraphNodeIds_ = {addedId};
            if (!inspectorLocked_) {
                inspectorShowingGraphNode_ = true;
                inspectorShowingAsset_ = false;
            }
            SyncVisualGraphToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Added node '" + addedId + "' (" + kindOrTitle + ")");
            return true;
        }
        return false;
    });

    reg("graph_connect", [this](const EditorCommandPayload& payload) {
        std::string fromNode = payload.graphFromNode;
        std::string toNode = payload.graphToNode;
        std::string fromPin = payload.graphFromPin;
        std::string toPin = payload.graphToPin;
        const auto viewNodes = graphEditor_.BuildViewNodes();
        if (fromNode.empty() || toNode.empty()) {
            if (selectedGraphNodeIds_.size() >= 2u) {
                fromNode = selectedGraphNodeIds_[0];
                toNode = selectedGraphNodeIds_[1];
            } else if (viewNodes.size() >= 2u) {
                fromNode = viewNodes[viewNodes.size() - 2u].id;
                toNode = viewNodes[viewNodes.size() - 1u].id;
            }
        }
        if (fromNode.empty() || toNode.empty()) return false;
        if (fromPin.empty() || toPin.empty()) {
            for (const auto& vn : viewNodes) {
                if (vn.id == fromNode && fromPin.empty() && !vn.outputs.empty()) fromPin = vn.outputs.front();
                if (vn.id == toNode && toPin.empty() && !vn.inputs.empty()) toPin = vn.inputs.front();
            }
        }
        if (graphEditor_.ConnectPins(fromNode, fromPin, toNode, toPin, payload.graphLinkLabel)) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Connected " + fromNode + " -> " + toNode);
            return true;
        }
        return false;
    });

    reg("graph_disconnect", [this](const EditorCommandPayload& payload) {
        const std::string fromNode = payload.graphFromNode;
        const std::string toNode = payload.graphToNode;
        const std::string pinOrLabel = payload.graphToPin.empty() ? payload.graphLinkLabel : payload.graphToPin;
        if (fromNode.empty() || toNode.empty()) return false;
        if (graphEditor_.DisconnectLink(fromNode, toNode, pinOrLabel)) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Disconnected " + fromNode + " -> " + toNode);
            return true;
        }
        return false;
    });

    reg("graph_disconnect_pin", [this](const EditorCommandPayload& payload) {
        const std::string nodeId = payload.graphNodeId;
        const std::string pinName = payload.textPayload;
        const bool isOut = payload.GetExtraBool("isOutput", true);
        if (nodeId.empty()) return false;
        const auto links = graphEditor_.BuildViewLinks();
        bool anyRemoved = false;
        for (const auto& l : links) {
            if (isOut) {
                if (l.fromNodeId == nodeId && (pinName.empty() || l.fromPin == pinName)) {
                    if (graphEditor_.DisconnectLink(l.fromNodeId, l.toNodeId, l.toPin)) {
                        anyRemoved = true;
                    }
                }
            } else {
                if (l.toNodeId == nodeId && (pinName.empty() || l.toPin == pinName)) {
                    if (graphEditor_.DisconnectLink(l.fromNodeId, l.toNodeId, l.toPin)) {
                        anyRemoved = true;
                    }
                }
            }
        }
        if (anyRemoved) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return anyRemoved;
    });

    reg("graph_select_nodes", [this](const EditorCommandPayload& payload) {
        std::vector<std::string> nextIds;
        const std::string csv = payload.GetExtraString("selectedIds");
        if (!csv.empty()) {
            std::size_t pos = 0u;
            while (pos < csv.size()) {
                const std::size_t cm = csv.find(',', pos);
                const std::string item = csv.substr(pos, cm == std::string::npos ? std::string::npos : cm - pos);
                if (!item.empty() && graphEditor_.HasNode(item) &&
                    std::find(nextIds.begin(), nextIds.end(), item) == nextIds.end()) {
                    nextIds.push_back(item);
                }
                if (cm == std::string::npos) break;
                pos = cm + 1u;
            }
        }
        std::string primary = !payload.graphNodeId.empty() ? payload.graphNodeId : payload.textPayload;
        if (!primary.empty() && graphEditor_.HasNode(primary)) {
            if (std::find(nextIds.begin(), nextIds.end(), primary) == nextIds.end()) {
                nextIds.insert(nextIds.begin(), primary);
            }
        } else {
            primary = nextIds.empty() ? std::string{} : nextIds.front();
        }
        selectedGraphNodeIds_ = std::move(nextIds);
        selectedGraphNodeId_ = std::move(primary);
        if (!inspectorLocked_) {
            if (!selectedGraphNodeId_.empty()) {
                inspectorShowingGraphNode_ = true;
                inspectorShowingAsset_ = false;
            } else {
                inspectorShowingGraphNode_ = false;
            }
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        return true;
    });

    reg("graph_move_nodes", [this](const EditorCommandPayload& payload) {
        std::vector<std::pair<std::string, std::pair<float, float>>> moves;
        const std::string spec = payload.GetExtraString("nodeMoves");
        if (!spec.empty()) {
            std::size_t pos = 0u;
            while (pos < spec.size()) {
                const std::size_t semi = spec.find(';', pos);
                const std::string entry = spec.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos);
                const std::size_t colon = entry.find(':');
                const std::size_t comma = (colon == std::string::npos) ? std::string::npos : entry.find(',', colon + 1u);
                if (colon != std::string::npos && comma != std::string::npos) {
                    const std::string nid = entry.substr(0u, colon);
                    const float nx = static_cast<float>(std::atof(entry.substr(colon + 1u, comma - colon - 1u).c_str()));
                    const float ny = static_cast<float>(std::atof(entry.substr(comma + 1u).c_str()));
                    if (!nid.empty() && std::isfinite(nx) && std::isfinite(ny)) {
                        moves.emplace_back(nid, std::make_pair(nx, ny));
                    }
                }
                if (semi == std::string::npos) break;
                pos = semi + 1u;
            }
        } else if (!payload.graphNodeId.empty()) {
            moves.emplace_back(payload.graphNodeId, std::make_pair(payload.pointerX, payload.pointerY));
        }
        if (moves.empty()) return false;
        const std::string mergeKey = payload.GetExtraString("mergeKey", "VisualGraph.MoveNodes");
        const bool ok = graphEditor_.MoveNodes(moves, mergeKey);
        if (ok) {
            const int phase = payload.extras.count("editPhase")
                ? static_cast<int>(payload.GetExtraInt("editPhase", 2))
                : payload.editPhase;
            if (mergeKey.empty() || phase == 2 || payload.GetExtraBool("commit", false)) {
                transactionBus_.BreakCoalesceChain();
                SyncVisualGraphToUi();
                SyncInspectorToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
        }
        return ok;
    });

    reg("graph_set_node_prop", [this](const EditorCommandPayload& payload) {
        const std::string nodeId = !payload.graphNodeId.empty() ? payload.graphNodeId : selectedGraphNodeId_;
        std::string key = payload.propPath;
        if (key.rfind("GraphNode/", 0) == 0) key = key.substr(10u);
        if (key.empty()) key = payload.GetExtraString("key");
        if (nodeId.empty() || key.empty()) return false;
        const std::string valStr = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("value", std::to_string(payload.floatVal));
        const std::string mergeKey = payload.GetExtraString("mergeKey");
        const bool ok = graphEditor_.SetNodeProperty(nodeId, key, valStr, mergeKey);
        if (ok) {
            if (mergeKey.empty()) transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });

    auto removeGraphNodesHandler = [this](const EditorCommandPayload& payload) {
        std::vector<std::string> targets;
        const std::string csv = payload.GetExtraString("nodeIds");
        if (!csv.empty()) {
            std::size_t pos = 0u;
            while (pos < csv.size()) {
                const std::size_t cm = csv.find(',', pos);
                const std::string item = csv.substr(pos, cm == std::string::npos ? std::string::npos : cm - pos);
                if (!item.empty()) targets.push_back(item);
                if (cm == std::string::npos) break;
                pos = cm + 1u;
            }
        }
        if (targets.empty() && !payload.graphNodeId.empty()) {
            targets.push_back(payload.graphNodeId);
        }
        if (targets.empty() && !selectedGraphNodeIds_.empty()) {
            targets = selectedGraphNodeIds_;
        }
        if (targets.empty() && !selectedGraphNodeId_.empty()) {
            targets.push_back(selectedGraphNodeId_);
        }
        if (targets.empty()) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                aero::UnifiedValue v{};
                std::int64_t selIdx = -1;
                if (appHost_.ReadScriptMember(rootObj, "StateMachineGraph.SelectedNodeIndex", v) && v.tryGetInt64(selIdx)) {
                    const auto viewNodes = graphEditor_.BuildViewNodes();
                    if (selIdx >= 0 && static_cast<std::size_t>(selIdx) < viewNodes.size()) {
                        targets.push_back(viewNodes[static_cast<std::size_t>(selIdx)].id);
                    }
                }
            }
        }
        if (targets.empty()) {
            const auto viewNodes = graphEditor_.BuildViewNodes();
            if (!viewNodes.empty()) targets.push_back(viewNodes.back().id);
        }
        if (targets.empty()) return false;
        const bool ok = (targets.size() == 1u)
            ? graphEditor_.RemoveNode(targets.front())
            : graphEditor_.RemoveNodes(targets);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            for (const auto& rem : targets) {
                selectedGraphNodeIds_.erase(
                    std::remove(selectedGraphNodeIds_.begin(), selectedGraphNodeIds_.end(), rem),
                    selectedGraphNodeIds_.end());
                if (selectedGraphNodeId_ == rem) selectedGraphNodeId_.clear();
            }
            if (selectedGraphNodeId_.empty() && !selectedGraphNodeIds_.empty()) {
                selectedGraphNodeId_ = selectedGraphNodeIds_.front();
            }
            if (selectedGraphNodeId_.empty()) {
                inspectorShowingGraphNode_ = false;
            }
            SyncVisualGraphToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Removed " + std::to_string(targets.size()) + " graph node(s)");
            return true;
        }
        return false;
    };
    reg("graph_remove_node", removeGraphNodesHandler);
    reg("graph_remove_nodes", removeGraphNodesHandler);

    reg("graph_duplicate_nodes", [this](const EditorCommandPayload&) {
        std::vector<std::string> srcIds = selectedGraphNodeIds_;
        if (srcIds.empty() && !selectedGraphNodeId_.empty()) {
            srcIds.push_back(selectedGraphNodeId_);
        }
        if (srcIds.empty()) return false;
        const auto viewNodes = graphEditor_.BuildViewNodes();
        std::vector<std::string> newIds;
        for (const auto& sid : srcIds) {
            for (const auto& vn : viewNodes) {
                if (vn.id == sid) {
                    const std::string dupId = graphEditor_.AddNode(vn.title, vn.x + 36.0f, vn.y + 36.0f);
                    if (!dupId.empty()) newIds.push_back(dupId);
                    break;
                }
            }
        }
        if (newIds.empty()) return false;
        transactionBus_.BreakCoalesceChain();
        selectedGraphNodeIds_ = newIds;
        selectedGraphNodeId_ = newIds.front();
        if (!inspectorLocked_) {
            inspectorShowingGraphNode_ = true;
            inspectorShowingAsset_ = false;
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("graph_save_compile", [this](const EditorCommandPayload&) {
        std::string saveErr;
        const bool saved = SaveActiveGraph(&saveErr);

        std::string compiledCode;
        bool isGlsl = false;
        std::string compileErr;
        const bool compiled = graphEditor_.CompileOutput(compiledCode, isGlsl, &compileErr);
        if (compiled) {
            lastCompiledGraphCode_ = compiledCode;
            lastCompiledGraphIsGlsl_ = isGlsl;
            if (isGlsl) {
                RenderShaderPreviewAndPublishTexture();
            } else {
                const auto allSources = GatherProjectScriptsAndGraphs();
                if (!allSources.empty()) {
                    lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
                    if (HasExternalRuntimeConnected()) {
                        lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
                    }
                    ++scriptSchemaGenCounter_;
                    RegisterScriptTypesIntoSchemaRegistry();
                    RefreshDebugProgramBinding();
                }
            }
            AppendConsoleLog(
                ConsoleSeverity::Info,
                "Graph",
                std::string(isGlsl ? "Saved & compiled GLSL ShaderGraph (" : "Saved & compiled .agraph -> .g.rs (") +
                    std::to_string(compiledCode.size()) + " bytes)");
        } else {
            AppendConsoleLog(ConsoleSeverity::Error, "Graph", compileErr.empty() ? "Graph compile failed" : compileErr);
        }
        if (!saved && !saveErr.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "Graph", saveErr);
        }
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncVisualGraphToUi();
        SyncStatusBarToUi();
        return saved && compiled;
    });

    // Tilemap Tool Strip & Brushes Drawer Commands
    reg("tilemap_mode_off", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = false;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_brush", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 0;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_eraser", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 1;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_rect", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 2;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_flood", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 3;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_eyedropper", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 4;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_line", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 5;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_terrain", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 6;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_scatter", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 7;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_doodad", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 8;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_elevation", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 9;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_pick", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 11;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_select_cell", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        tilemapEditCellTx_ = static_cast<int>(payload.GetExtraInt("tx", tilemapEditCellTx_));
        tilemapEditCellTy_ = static_cast<int>(payload.GetExtraInt("ty", tilemapEditCellTy_));
        tilemapHasEditCell_ = true;
        tilemapPolyDragVertex_ = -1;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_clear_selected_cell", [this](const EditorCommandPayload&) {
        tilemapHasEditCell_ = false;
        tilemapPolyDragVertex_ = -1;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_edit_selected_cell", [this](const EditorCommandPayload& payload) {
        const std::string op = payload.GetExtraString("op", payload.textPayload);
        return ApplySelectedTilemapCellEdit(op, payload);
    });
    reg("tilemap_mode_poly", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 10;
        tilemapNavShape_ = 5;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_nav_shape", [this](const EditorCommandPayload& payload) {
        tilemapNavShape_ = std::clamp(static_cast<int>(payload.GetExtraInt("navShape", 0)), 0, 5);
        if (payload.extras.count("invert")) {
            tilemapNavInvert_ = payload.GetExtraBool("invert", tilemapNavInvert_);
        }
        tilemapBrushEnabled_ = true;
        if (tilemapNavShape_ == 5) {
            tilemapBrushMode_ = 11;
        } else if (tilemapBrushMode_ == 10 || tilemapBrushMode_ == 1 || tilemapBrushMode_ == 4) {
            tilemapBrushMode_ = 0;
        }
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_toggle_nav_invert", [this](const EditorCommandPayload& payload) {
        tilemapNavInvert_ = payload.extras.count("invert")
            ? payload.GetExtraBool("invert", !tilemapNavInvert_)
            : !tilemapNavInvert_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_edit_nav_override", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        std::uint64_t targetLayerId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        if (targetLayerId == 0u) targetLayerId = selectedEntityId_;
        const TilemapDocInfo curInfo = ReadTilemapDocInfo(schemaDoc_, targetLayerId);
        if (!curInfo.present) return false;
        const std::uint64_t gridId = curInfo.isGridEntity ? targetLayerId : curInfo.gridEntityId;
        if (gridId == 0u) return false;

        const int targetKind = (curInfo.isLayerEntity && curInfo.layerKind > 0) ? curInfo.layerKind : 3;
        std::uint64_t existingOvId = 0u;
        const auto siblingIds = CollectGridTilemapLayerIds(schemaDoc_, gridId);
        for (const auto lid : siblingIds) {
            const TilemapDocInfo li = ReadTilemapDocInfo(schemaDoc_, lid);
            if (li.layerKind == targetKind && li.layerMode == 2) {
                existingOvId = lid;
                break;
            }
        }

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        // Ensure the Derived Navigation layer is visible so user sees merged result
        if (curInfo.isLayerEntity && curInfo.layerMode == 1) {
            for (auto& nr : working.NodesMutable()) {
                if (nr.meta.nodeId == targetLayerId) {
                    nr.meta.active = true;
                    break;
                }
            }
        }

        std::uint64_t ovId = existingOvId;
        if (ovId == 0u) {
            const std::string ovName = (targetKind == 3)
                ? "NavWalkabilityOverride"
                : ((targetKind == 1) ? "CollisionOverride" : "BuildGridOverride");
            ovId = working.CreateNode(ovName, gridId);
            if (ovId == 0u) return false;
            (void)working.AddComponentCard(ovId, "TilemapLayer");
            static constexpr const char* kKindNames[6] = {"Visual", "Collision", "OneWayPlatform", "Navigation", "FogOfWar", "BuildGrid"};
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "LayerKind", kKindNames[std::clamp(targetKind, 0, 5)]);
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "LayerMode", "Override");
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "SortingOrder", std::to_string(curInfo.sortingOrder + 1));
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "CollisionEnabled", "false");
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "OneWayPlatform", "false");
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "Color",
                targetKind == 3 ? "0.2000,0.8500,0.4500,0.3500" : "0.9600,0.6800,0.1600,0.4000");
        } else {
            for (auto& nr : working.NodesMutable()) {
                if (nr.meta.nodeId == ovId) {
                    nr.meta.active = true;
                    nr.meta.locked = false;
                    break;
                }
            }
        }

        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Edit Navigation Override Layer",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        selectedEntityId_ = ovId;
        selectedEntityIds_ = {ovId};
        tilemapBrushEnabled_ = true;
        if (tilemapBrushMode_ == 1 || tilemapBrushMode_ == 4) tilemapBrushMode_ = 11;
        if (tilemapActiveTileId_ <= 0 || tilemapActiveTileId_ > 2) tilemapActiveTileId_ = 2;
        tilemapStampCols_ = 1;
        tilemapStampRows_ = 1;
        tilemapStampCsv_ = std::to_string(tilemapActiveTileId_);
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_convert_nav_manual", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t targetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const std::uint64_t effId = (targetId != 0u) ? targetId : selectedEntityId_;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present || !info.isLayerEntity) return false;

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(effId, "TilemapLayer", "LayerMode", "Manual");
        for (auto& nr : working.NodesMutable()) {
            if (nr.meta.nodeId == effId) {
                nr.meta.locked = false;
                break;
            }
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Convert TilemapLayer to Manual",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        tilemapBrushEnabled_ = true;
        if (tilemapActiveTileId_ <= 0 || tilemapActiveTileId_ > 2) tilemapActiveTileId_ = 1;
        tilemapStampCols_ = 1;
        tilemapStampRows_ = 1;
        tilemapStampCsv_ = std::to_string(tilemapActiveTileId_);
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_set_cell_polygon", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        std::uint64_t effId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        if (effId == 0u) effId = selectedEntityId_;
        TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present || !info.isLayerEntity) return false;
        const bool convertedToManual = (info.layerMode == 1);
        const int ptx = payload.extras.count("tx")
            ? static_cast<int>(payload.GetExtraInt("tx", tilemapEditCellTx_))
            : tilemapEditCellTx_;
        const int pty = payload.extras.count("ty")
            ? static_cast<int>(payload.GetExtraInt("ty", tilemapEditCellTy_))
            : tilemapEditCellTy_;
        tilemapEditCellTx_ = ptx;
        tilemapEditCellTy_ = pty;
        tilemapHasEditCell_ = true;

        const bool invert = payload.extras.count("invert")
            ? payload.GetExtraBool("invert", false)
            : (payload.GetExtraString("mode", "walk") == "block");
        const std::string csv = payload.GetExtraString("polyCsv", payload.textPayload);
        std::vector<float> verts;
        std::size_t pos = 0u;
        while (pos <= csv.size()) {
            const std::size_t cm = csv.find(',', pos);
            const std::string tok = (cm == std::string::npos) ? csv.substr(pos) : csv.substr(pos, cm - pos);
            if (!tok.empty()) verts.push_back(std::clamp(std::strtof(tok.c_str(), nullptr), 0.0f, 1.0f));
            if (cm == std::string::npos) break;
            pos = cm + 1u;
        }
        if (verts.size() < 6u || (verts.size() % 2u) != 0u) return false;

        NavCellPolyData p{};
        p.tx = ptx;
        p.ty = pty;
        p.invert = invert;
        p.normVerts = std::move(verts);
        const std::string polyVal = FormatNavPolyValue(p);
        const std::string polyKey = NavPolyPropKey(ptx, pty);

        BeginTilemapChunkStroke();
        auto* deltas = &tilemapStrokeDeltas_;
        if (convertedToManual) {
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, effId, "TilemapLayer", "LayerMode", "Manual");
        }
        const int cx = FloorDiv16(ptx), cy = FloorDiv16(pty);
        const std::string chunkKey = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
        TileChunk16Data ch{};
        ch.cx = cx; ch.cy = cy;
        const std::string rawCh = schemaDoc_.GetPropertyValue(effId, "TilemapLayer", chunkKey);
        if (!rawCh.empty()) (void)ParseTilemapChunkValue(rawCh, ch);
        const std::size_t ci = static_cast<std::size_t>(FloorMod16(pty) * 16 + FloorMod16(ptx));
        const int writeTid = (info.layerMode == 2 && invert) ? 2 : 1;
        ch.tileIds[ci] = writeTid;
        ch.flags[ci] = TileCellFlagBits::PackWithNav(false, false, 0u, 0, 0, 5, invert);

        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", chunkKey, FormatTilemapChunkValue(ch));
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", polyKey, polyVal);
        ReevaluateDerivedTilemapLayers(effId);
        CommitTilemapChunkStroke("Edit Nav Cell Polygon", convertedToManual);
        lastSoftwareSceneHash_ = 0u;
        SyncSceneViewportOverlaysToUi();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_clear_cell_polygon", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        std::uint64_t effId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        if (effId == 0u) effId = selectedEntityId_;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present || !info.isLayerEntity) return false;
        const bool convertedToManual = (info.layerMode == 1);
        const int ptx = payload.extras.count("tx")
            ? static_cast<int>(payload.GetExtraInt("tx", tilemapEditCellTx_))
            : tilemapEditCellTx_;
        const int pty = payload.extras.count("ty")
            ? static_cast<int>(payload.GetExtraInt("ty", tilemapEditCellTy_))
            : tilemapEditCellTy_;

        BeginTilemapChunkStroke();
        auto* deltas = &tilemapStrokeDeltas_;
        if (convertedToManual) {
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, effId, "TilemapLayer", "LayerMode", "Manual");
        }
        const int cx = FloorDiv16(ptx), cy = FloorDiv16(pty);
        const std::string chunkKey = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
        TileChunk16Data ch{};
        ch.cx = cx; ch.cy = cy;
        const std::string rawCh = schemaDoc_.GetPropertyValue(effId, "TilemapLayer", chunkKey);
        if (!rawCh.empty()) (void)ParseTilemapChunkValue(rawCh, ch);
        const std::size_t ci = static_cast<std::size_t>(FloorMod16(pty) * 16 + FloorMod16(ptx));
        if (info.layerMode == 2) {
            ch.tileIds[ci] = 0;
            ch.flags[ci] = 0u;
        } else {
            ch.flags[ci] = TileCellFlagBits::PackWithNav(false, false, 0u, 0, 0, 0, false);
        }
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", chunkKey, FormatTilemapChunkValue(ch));
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", NavPolyPropKey(ptx, pty), "");
        ReevaluateDerivedTilemapLayers(effId);
        CommitTilemapChunkStroke("Clear Nav Cell Polygon", convertedToManual);
        lastSoftwareSceneHash_ = 0u;
        SyncSceneViewportOverlaysToUi();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_rotate_90", [this](const EditorCommandPayload&) {
        tilemapPlaceRot90_ = (tilemapPlaceRot90_ + 1) & 3;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_flip_h", [this](const EditorCommandPayload&) {
        tilemapPlaceFlipH_ = !tilemapPlaceFlipH_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_flip_v", [this](const EditorCommandPayload&) {
        tilemapPlaceFlipV_ = !tilemapPlaceFlipV_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_elev_up", [this](const EditorCommandPayload&) {
        tilemapPlaceElevation_ = std::clamp(tilemapPlaceElevation_ + 1, -32, 32);
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_elev_down", [this](const EditorCommandPayload&) {
        tilemapPlaceElevation_ = std::clamp(tilemapPlaceElevation_ - 1, -32, 32);
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_toggle_dim_layers", [this](const EditorCommandPayload&) {
        tilemapDimInactiveLayers_ = !tilemapDimInactiveLayers_;
        if (HasExternalRuntimeConnected()) {
            (void)externalRuntimeBridge_->SetTilemapRenderOptions(tilemapDimInactiveLayers_, tilemapDebugOverlayMode_);
        }
        SyncTilemapPaletteToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_cycle_debug_overlay", [this](const EditorCommandPayload& payload) {
        if (payload.extras.count("mode")) {
            tilemapDebugOverlayMode_ = std::clamp(static_cast<int>(payload.GetExtraInt("mode", 0)), 0, 4);
        } else {
            tilemapDebugOverlayMode_ = (tilemapDebugOverlayMode_ + 1) % 5;
        }
        if (HasExternalRuntimeConnected()) {
            (void)externalRuntimeBridge_->SetTilemapRenderOptions(tilemapDimInactiveLayers_, tilemapDebugOverlayMode_);
        }
        SyncTilemapPaletteToUi();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_set_source", [this](const EditorCommandPayload& payload) {
        tilemapActiveSourceId_ = std::max(0, static_cast<int>(payload.GetExtraInt("sourceId", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        SyncTilemapPaletteToUi();
        return true;
    });
    reg("tilemap_set_terrain", [this](const EditorCommandPayload& payload) {
        tilemapActiveTerrainId_ = std::max(0, static_cast<int>(payload.GetExtraInt("terrainId", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        if (payload.extras.count("terrainSetId")) {
            tilemapActiveTerrainSetId_ = std::max(1, static_cast<int>(payload.GetExtraInt("terrainSetId", 1)));
        }
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 6;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_doodad", [this](const EditorCommandPayload& payload) {
        tilemapActiveDoodadId_ = std::max(1, static_cast<int>(payload.GetExtraInt("doodadId", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 8;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_search", [this](const EditorCommandPayload& payload) {
        tilemapSearchFilter_ = payload.textPayload;
        SyncTilemapPaletteToUi();
        return true;
    });
    reg("tilemap_set_tag_filter", [this](const EditorCommandPayload& payload) {
        tilemapTagFilter_ = payload.textPayload;
        SyncTilemapPaletteToUi();
        return true;
    });
    reg("tilemap_minimap_pan", [this](const EditorCommandPayload& payload) {
        const float wx = static_cast<float>(payload.GetExtraDouble("worldX", cameraTarget_.x));
        const float wy = static_cast<float>(payload.GetExtraDouble("worldY", cameraTarget_.y));
        const float dx = wx - cameraTarget_.x;
        const float dy = wy - cameraTarget_.y;
        cameraTarget_.x = wx;
        cameraTarget_.y = wy;
        cameraPos_.x += dx;
        cameraPos_.y += dy;
        SyncEditorCameraToExternalHost();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_tile_1", [this](const EditorCommandPayload&) {
        tilemapActiveTileId_ = 1;
        tilemapStampCols_ = 1;
        tilemapStampRows_ = 1;
        tilemapStampCsv_ = "1";
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_tile_2", [this](const EditorCommandPayload&) {
        tilemapActiveTileId_ = 2;
        tilemapStampCols_ = 1;
        tilemapStampRows_ = 1;
        tilemapStampCsv_ = "2";
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_tile", [this](const EditorCommandPayload& payload) {
        tilemapActiveTileId_ = std::max(1, static_cast<int>(payload.GetExtraInt("activeTileId", 1)));
        if (tilemapBrushMode_ == 1 || tilemapBrushMode_ == 4) {
            tilemapBrushMode_ = 0;
        }
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_stamp", [this](const EditorCommandPayload& payload) {
        tilemapStampCols_ = std::max(1, static_cast<int>(payload.GetExtraInt("stampCols", 1)));
        tilemapStampRows_ = std::max(1, static_cast<int>(payload.GetExtraInt("stampRows", 1)));
        tilemapActiveTileId_ = std::max(1, static_cast<int>(payload.GetExtraInt("activeTileId", 1)));
        const std::string csv = payload.GetExtraString("tileIds", "1");
        if (!csv.empty()) tilemapStampCsv_ = csv;
        tilemapBrushEnabled_ = true;
        if (tilemapBrushMode_ == 1 || tilemapBrushMode_ == 4) {
            tilemapBrushMode_ = 0;
        }
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_inspect_tile", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Scene) return false;
        std::uint64_t effTmId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        if (effTmId == 0u && selectedEntityId_ != 0u && ReadTilemapDocInfo(schemaDoc_, selectedEntityId_).present) {
            effTmId = selectedEntityId_;
        }
        if (effTmId == 0u) {
            effTmId = FindPrimaryTilemapEntityId(schemaDoc_);
            if (effTmId == 0u) return false;
            selectedEntityId_ = effTmId;
            selectedEntityIds_ = {effTmId};
        } else if (selectedEntityId_ == 0u) {
            selectedEntityId_ = effTmId;
            selectedEntityIds_ = {effTmId};
        }
        const int tid = static_cast<int>(payload.GetExtraInt("activeTileId", static_cast<std::int64_t>(tilemapActiveTileId_)));
        if (tid <= 0) {
            inspectorShowingTile_ = false;
            SyncInspectorToUi();
            return true;
        }
        inspectedTileId_ = tid;
        inspectedTileStampCols_ = std::max(1, static_cast<int>(payload.GetExtraInt("stampCols", 1)));
        inspectedTileStampRows_ = std::max(1, static_cast<int>(payload.GetExtraInt("stampRows", 1)));
        inspectedTileIds_.clear();
        std::string csv = payload.GetExtraString("tileIds", "");
        if (!csv.empty()) {
            std::size_t pos = 0u;
            while (pos <= csv.size()) {
                const std::size_t cm = csv.find(',', pos);
                const std::string tok = (cm == std::string::npos) ? csv.substr(pos) : csv.substr(pos, cm - pos);
                if (!tok.empty()) {
                    const int v = std::atoi(tok.c_str());
                    if (v > 0 && std::find(inspectedTileIds_.begin(), inspectedTileIds_.end(), v) == inspectedTileIds_.end()) {
                        inspectedTileIds_.push_back(v);
                    }
                }
                if (cm == std::string::npos) break;
                pos = cm + 1u;
            }
        }
        if (inspectedTileIds_.empty()) inspectedTileIds_.push_back(tid);
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        inspectorShowingTile_ = true;
        SyncInspectorToUi();
        return true;
    });
    reg("tilemap_inspect_back", [this](const EditorCommandPayload&) {
        inspectorShowingTile_ = false;
        if (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::TileSet) {
            ShowEntityInspectorMode();
            return true;
        }
        SyncInspectorToUi();
        return true;
    });
    reg("tilemap_tile_set_prop", [this](const EditorCommandPayload& payload) {
        if (!inspectorShowingTile_ && tilemapActiveTileId_ > 0) {
            inspectorShowingTile_ = true;
            inspectedTileId_ = tilemapActiveTileId_;
            inspectedTileIds_.assign(1u, inspectedTileId_);
        }
        std::string prop = payload.propPath;
        if (prop.rfind("Tile/", 0) == 0) prop = prop.substr(5u);
        if (prop.empty()) prop = payload.GetExtraString("prop", "");
        return MutateInspectedTilesMetadata(prop, payload);
    });
    reg("tilemap_set_layer", [this](const EditorCommandPayload& payload) {
        const std::uint64_t explicitEntityId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", 0)));
        if (explicitEntityId != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEntityId), "TilemapLayer")) {
            SelectEntity(explicitEntityId);
            return true;
        }
        const std::uint64_t selGridId = (selectedEntityId_ != 0u)
            ? (NodeHasCardId(schemaDoc_.FindTreeNode(selectedEntityId_), "TilemapGrid")
                ? selectedEntityId_
                : FindAncestorTilemapGridId(schemaDoc_, selectedEntityId_))
            : 0u;
        if (selGridId != 0u) {
            const std::int64_t rawTok = payload.GetExtraInt("layerIdx", 0);
            if (rawTok > 0 && NodeHasCardId(schemaDoc_.FindTreeNode(static_cast<std::uint64_t>(rawTok)), "TilemapLayer")) {
                SelectEntity(static_cast<std::uint64_t>(rawTok));
                return true;
            }
            const auto layers = CollectGridTilemapLayerIds(schemaDoc_, selGridId);
            if (!layers.empty() && rawTok >= 0 && static_cast<std::size_t>(rawTok) < layers.size()) {
                SelectEntity(layers[static_cast<std::size_t>(rawTok)]);
                return true;
            }
        }
        tilemapActiveLayer_ = std::max(0, static_cast<int>(payload.GetExtraInt("layerIdx", 0)));
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_toggle_autotile", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t targetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const std::uint64_t effId = (targetId != 0u) ? targetId : selectedEntityId_;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present || info.isGridEntity) return false;
        const bool nextAuto = payload.extras.count("enabled")
            ? payload.GetExtraBool("enabled", !info.autoTile)
            : !info.autoTile;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        const std::string compName = info.isLayerEntity ? "TilemapLayer" : "Tilemap2D";
        (void)working.SetPropertyDirectWithoutUndo(effId, compName, "AutoTile", nextAuto ? "true" : "false");
        if (nextAuto) {
            const int effLayer = info.isLayerEntity ? 0 : tilemapActiveLayer_;
            std::vector<int> grid = ReadTilemapLayerCells(working, effId, effLayer, info.width * info.height);
            RecomputeTilemapAutoTilesRect(grid, info.width, info.height, 0, 0, info.width - 1, info.height - 1, 1);
            const std::string propName = (info.isLayerEntity || effLayer <= 0) ? "Cells" : ("Layer" + std::to_string(effLayer) + "Cells");
            (void)working.SetPropertyDirectWithoutUndo(effId, compName, propName, EncodeTilemapRle64(grid));
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    nextAuto ? "Enable Tilemap AutoTile" : "Disable Tilemap AutoTile",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        (void)InvokeShellMethod(appHost_, "HostSetTilemapAutoTile", {aero::UnifiedValue{nextAuto}});
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_add_layer", [this, createTilemapLayerEntity](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present) return false;
        if (info.isGridEntity || info.isLayerEntity) {
            const std::string kindStr = payload.GetExtraString("layerKind", "Visual");
            return createTilemapLayerEntity(selectedEntityId_, kindStr, payload.textPayload);
        }
        if (info.layerCount >= 8) return false;
        const int newIdx = info.layerCount;
        const int nextCount = info.layerCount + 1;
        const std::string layerName = !payload.textPayload.empty()
            ? payload.textPayload
            : ("Layer " + std::to_string(newIdx));

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "LayerCount", std::to_string(nextCount));
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(newIdx) + "Name", layerName);
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(newIdx) + "Visible", "true");
        const std::vector<int> emptyCells(static_cast<std::size_t>(info.width * info.height), 0);
        (void)working.SetPropertyDirectWithoutUndo(
            selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(newIdx) + "Cells", EncodeTilemapRle64(emptyCells));
        const std::string after = working.SerializeToText();

        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Add Tilemap Layer",
                before,
                after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        tilemapActiveLayer_ = newIdx;
        tilemapLayerVisibleByIdx_[newIdx] = true;
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_add_nav_layer", [this](const EditorCommandPayload&) {
        EditorCommandPayload p{};
        p.textPayload = "Nav_Walkable";
        p.extras["layerKind"] = "Navigation";
        return ExecuteCommand("tilemap_add_layer", p);
    });
    reg("tilemap_mark_nav_layer", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t explicitEid = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", payload.GetExtraInt("layerIdx", 0))));
        const std::uint64_t layerTargetId = (explicitEid != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEid), "TilemapLayer"))
            ? explicitEid
            : ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const TilemapDocInfo targetInfo = (layerTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, layerTargetId) : TilemapDocInfo{};
        if (targetInfo.present && targetInfo.isLayerEntity) {
            const bool isNav = (targetInfo.layerKind == 3);
            const std::string nextKind = isNav ? "Visual" : "Navigation";
            const std::string before = schemaDoc_.SerializeToText();
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
            if (!working.ParseFromText(before, nullptr)) return false;
            (void)working.SetPropertyDirectWithoutUndo(layerTargetId, "TilemapLayer", "LayerKind", nextKind);
            if (!isNav) {
                (void)working.SetPropertyDirectWithoutUndo(layerTargetId, "TilemapLayer", "CollisionEnabled", "false");
                (void)working.SetPropertyDirectWithoutUndo(layerTargetId, "TilemapLayer", "SortingOrder", "100");
            }
            const std::string after = working.SerializeToText();
            if (after != before && transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Toggle Tilemap Nav Layer", before, after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                transactionBus_.BreakCoalesceChain();
            }
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncAutoSaveToUi();
            SyncStatusBarToUi();
            return true;
        }
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present || !info.isLegacyTilemap2D) return false;
        const int li = std::clamp(static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_)), 0, std::max(0, info.layerCount - 1));
        std::string curName = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name");
        if (curName.empty()) curName = "Layer " + std::to_string(li);
        std::string low = curName;
        for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const bool isNav = (low.find("nav") != std::string::npos || low.find("walk") != std::string::npos ||
                            low.find("path") != std::string::npos || low.find("block") != std::string::npos ||
                            low.find("collision") != std::string::npos);
        const std::string nextName = isNav ? ("Layer " + std::to_string(li)) : "Nav_Walkable";
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name", nextName);
        if (!isNav) {
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder", "100");
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Toggle Tilemap Nav Layer",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_layer_sort_delta", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const int delta = static_cast<int>(payload.GetExtraInt("sortDelta", 1));
        const std::uint64_t explicitEid = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", payload.GetExtraInt("layerIdx", 0))));
        const std::uint64_t layerTargetId = (explicitEid != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEid), "TilemapLayer"))
            ? explicitEid
            : ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const TilemapDocInfo targetInfo = (layerTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, layerTargetId) : TilemapDocInfo{};
        if (targetInfo.present && targetInfo.isLayerEntity) {
            const int nextSort = std::clamp(targetInfo.sortingOrder + delta, -500, 500);
            if (!schemaDoc_.ApplyPropertyMutation(layerTargetId, "TilemapLayer", "SortingOrder", std::to_string(nextSort))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncAutoSaveToUi();
            SyncStatusBarToUi();
            return true;
        }
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present || !info.isLegacyTilemap2D) return false;
        const int li = std::clamp(static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_)), 0, std::max(0, info.layerCount - 1));
        std::string sortProp = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder");
        if (sortProp.empty() && li == 0) {
            sortProp = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "SortingOrder");
        }
        const int curSort = !sortProp.empty() ? std::atoi(sortProp.c_str()) : li;
        const int nextSort = std::clamp(curSort + delta, -500, 500);
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder", std::to_string(nextSort));
        if (li == 0) {
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "SortingOrder", std::to_string(nextSort));
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Change Tilemap Layer Order",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("unlock_selected_tilemap", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t targetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const std::uint64_t effId = (targetId != 0u) ? targetId : selectedEntityId_;
        if (!IsNodeOrAncestorLocked(schemaDoc_, effId)) return false;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        std::uint64_t cur = effId;
        int guard = 0;
        while (cur != 0u && guard++ < 64) {
            std::uint64_t nextParent = 0u;
            for (auto& nr : working.NodesMutable()) {
                if (nr.meta.nodeId == cur) {
                    nr.meta.locked = false;
                    nextParent = nr.meta.parentId;
                    break;
                }
            }
            cur = nextParent;
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Unlock Tilemap Entity",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_remove_layer", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t explicitEid = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", payload.GetExtraInt("layerIdx", 0))));
        const std::uint64_t layerTargetId = (explicitEid != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEid), "TilemapLayer"))
            ? explicitEid
            : ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const TilemapDocInfo targetInfo = (layerTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, layerTargetId) : TilemapDocInfo{};
        if (targetInfo.present && targetInfo.isLayerEntity) {
            const std::uint64_t parentGridId = targetInfo.gridEntityId;
            if (!schemaDoc_.DeleteNode(layerTargetId)) return false;
            transactionBus_.BreakCoalesceChain();
            std::uint64_t nextSel = parentGridId;
            if (parentGridId != 0u) {
                const auto rem = CollectGridTilemapLayerIds(schemaDoc_, parentGridId);
                if (!rem.empty()) nextSel = rem.front();
            }
            selectedEntityId_ = nextSel;
            selectedEntityIds_.clear();
            if (nextSel != 0u) selectedEntityIds_.push_back(nextSel);
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncAutoSaveToUi();
            SyncStatusBarToUi();
            return true;
        }
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present || !info.isLegacyTilemap2D || info.layerCount <= 1) return false;
        const int remIdx = payload.extras.count("layerIdx")
            ? static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_))
            : tilemapActiveLayer_;
        if (remIdx < 0 || remIdx >= info.layerCount) return false;

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        const int totalCells = info.width * info.height;
        for (int li = remIdx; li + 1 < info.layerCount; ++li) {
            const std::vector<int> nextCells = ReadTilemapLayerCells(working, selectedEntityId_, li + 1, totalCells);
            const std::string dstCellProp = (li == 0) ? "Cells" : ("Layer" + std::to_string(li) + "Cells");
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", dstCellProp, EncodeTilemapRle64(nextCells));
            std::string nextNm = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li + 1) + "Name");
            if (nextNm.empty()) nextNm = "Layer " + std::to_string(li);
            std::string nextVis = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li + 1) + "Visible");
            if (nextVis.empty()) nextVis = "true";
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name", nextNm);
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Visible", nextVis);
        }
        const int lastOld = info.layerCount - 1;
        for (auto& nr : working.NodesMutable()) {
            if (nr.meta.nodeId == selectedEntityId_) {
                nr.cardProps["Tilemap2D"].erase("Layer" + std::to_string(lastOld) + "Cells");
                nr.cardProps["Tilemap2D"].erase("Layer" + std::to_string(lastOld) + "Name");
                nr.cardProps["Tilemap2D"].erase("Layer" + std::to_string(lastOld) + "Visible");
                break;
            }
        }
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "LayerCount", std::to_string(info.layerCount - 1));
        const std::string after = working.SerializeToText();

        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Remove Tilemap Layer",
                before,
                after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        tilemapActiveLayer_ = std::clamp(tilemapActiveLayer_, 0, std::max(0, info.layerCount - 2));
        tilemapLayerVisibleByIdx_.clear();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_toggle_layer_visible", [this](const EditorCommandPayload& payload) {
        const std::uint64_t explicitEid = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", payload.GetExtraInt("layerIdx", 0))));
        if (explicitEid != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEid), "TilemapLayer")) {
            const auto* ltn = schemaDoc_.FindTreeNode(explicitEid);
            const bool nextActive = !ltn->active;
            (void)schemaDoc_.SetNodeActive(explicitEid, nextActive);
            if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                (void)externalRuntimeBridge_->SyncPatchProperty(explicitEid, "Entity/Active", nextActive ? "true" : "false");
            }
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        if (selectedEntityId_ != 0u) {
            const TilemapDocInfo selInfo = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
            if (selInfo.isLayerEntity || selInfo.isGridEntity) {
                const std::uint64_t targetLayer = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
                if (const auto* ltn = schemaDoc_.FindTreeNode(targetLayer)) {
                    const bool nextActive = !ltn->active;
                    (void)schemaDoc_.SetNodeActive(targetLayer, nextActive);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncPatchProperty(targetLayer, "Entity/Active", nextActive ? "true" : "false");
                    }
                    transactionBus_.BreakCoalesceChain();
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncSceneViewportOverlaysToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
        }
        const int lIdx = payload.extras.count("layerIdx")
            ? std::max(0, static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_)))
            : tilemapActiveLayer_;
        bool curVis = true;
        if (selectedEntityId_ != 0u) {
            const std::string vp = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(lIdx) + "Visible");
            if (!vp.empty()) curVis = (vp == "true" || vp == "1" || vp == "True");
            else if (const auto it = tilemapLayerVisibleByIdx_.find(lIdx); it != tilemapLayerVisibleByIdx_.end()) curVis = it->second;
            else if (lIdx == 0) curVis = tilemapLayerVisible_;
        } else if (const auto it = tilemapLayerVisibleByIdx_.find(lIdx); it != tilemapLayerVisibleByIdx_.end()) {
            curVis = it->second;
        } else if (lIdx == 0) {
            curVis = tilemapLayerVisible_;
        }
        const bool nextVis = !curVis;
        tilemapLayerVisibleByIdx_[lIdx] = nextVis;
        if (lIdx == 0) tilemapLayerVisible_ = nextVis;

        if (selectedEntityId_ != 0u && ReadTilemapDocInfo(schemaDoc_, selectedEntityId_).isLegacyTilemap2D) {
            (void)schemaDoc_.ApplyPropertyMutation(
                selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(lIdx) + "Visible", nextVis ? "true" : "false");
            transactionBus_.BreakCoalesceChain();
            SyncUndoHistoryToUi();
        }
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_set_tileset", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const TilemapDocInfo selInfo = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!selInfo.present) return false;
        std::string rawPath = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        while (!rawPath.empty() && (rawPath.front() == ' ' || rawPath.front() == '"')) rawPath.erase(rawPath.begin());
        while (!rawPath.empty() && (rawPath.back() == ' ' || rawPath.back() == '"')) rawPath.pop_back();
        const std::string normPath = rawPath.empty()
            ? std::string{}
            : realscript::text::AssetGuid::normalizeAssetPath(rawPath);

        const std::string compName = selInfo.isGridEntity
            ? "TilemapGrid"
            : (selInfo.isLayerEntity ? "TilemapLayer" : "Tilemap2D");
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, compName, "TilesetPath", normPath);
        if (selInfo.isLegacyTilemap2D && !working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "tileset").empty()) {
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "tileset", normPath);
        }
        if (!normPath.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(normPath)) {
                std::filesystem::path impPath = rec->absolutePath;
                impPath += ".import";
                TextureImportSettings imp{};
                if (SpriteSheetSlicer::LoadTextureImportSidecar(impPath, imp, nullptr) &&
                    !imp.slices.empty() && imp.slices.front().pxW > 0 && imp.slices.front().pxH > 0 &&
                    imp.texW > 0 && imp.texH > 0) {
                    const int infCols = std::max(1, imp.texW / imp.slices.front().pxW);
                    const int infRows = std::max(1, imp.texH / imp.slices.front().pxH);
                    (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, compName, "TilesetCols", std::to_string(infCols));
                    (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, compName, "TilesetRows", std::to_string(infRows));
                }
            }
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Set Tilemap Tileset",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("convert_tilemap2d_to_grid", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present || !info.isLegacyTilemap2D) return false;
        const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_);
        if (!tn) return false;

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        const std::string gridName = tn->name + "_Grid";
        const std::uint64_t gridId = working.CreateNode(gridName, tn->parentId);
        if (gridId == 0u) return false;
        (void)working.SetPropertyDirectWithoutUndo(gridId, "Transform", "Position",
            working.GetPropertyValue(selectedEntityId_, "Transform", "Position"));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "Transform", "Rotation",
            working.GetPropertyValue(selectedEntityId_, "Transform", "Rotation"));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "Transform", "Scale",
            working.GetPropertyValue(selectedEntityId_, "Transform", "Scale"));
        (void)working.AddComponentCard(gridId, "TilemapGrid");
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "Width", std::to_string(info.width));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "Height", std::to_string(info.height));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TileSize", std::to_string(info.tileSize));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TilesetPath", info.tilesetPath);
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TilesetCols", std::to_string(info.tilesetCols));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TilesetRows", std::to_string(info.tilesetRows));

        std::uint64_t firstLayerId = 0u;
        const std::string colEnabledStr = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "CollisionEnabled");
        const std::string oneWayStr = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "OneWayPlatform");
        const std::string colLayerStr = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "CollisionLayer");
        const std::string colorStr = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Color");

        for (int li = 0; li < info.layerCount; ++li) {
            std::string lName = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name");
            if (lName.empty()) lName = (info.layerCount == 1) ? tn->name : ("Layer " + std::to_string(li));
            const std::string sortProp = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder");
            const int sortOrd = !sortProp.empty() ? std::atoi(sortProp.c_str()) : li;
            const std::vector<int> lCells = ReadTilemapLayerCells(working, selectedEntityId_, li, info.width * info.height);
            const bool isOneWay = (oneWayStr == "true" || oneWayStr == "1");
            const bool isCol = (colEnabledStr.empty() || colEnabledStr == "true" || colEnabledStr == "1") && li == 0;
            const std::string lkStr = isOneWay ? "OneWayPlatform" : (isCol ? "Collision" : "Visual");

            const std::uint64_t lid = working.CreateNode(lName, gridId);
            if (lid == 0u) continue;
            if (firstLayerId == 0u) firstLayerId = lid;
            (void)working.AddComponentCard(lid, "TilemapLayer");
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "LayerKind", lkStr);
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "SortingOrder", std::to_string(sortOrd));
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "AutoTile", info.autoTile ? "true" : "false");
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "CollisionEnabled", isCol ? "true" : "false");
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "OneWayPlatform", isOneWay ? "true" : "false");
            if (!colLayerStr.empty()) (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "CollisionLayer", colLayerStr);
            if (!colorStr.empty()) (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "Color", colorStr);
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "Cells", EncodeTilemapRle64(lCells));
        }
        (void)working.DeleteNode(selectedEntityId_);
        const std::string after = working.SerializeToText();
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Convert Tilemap2D to TilemapGrid + Layers", before, after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        const std::uint64_t nextSel = (firstLayerId != 0u) ? firstLayerId : gridId;
        selectedEntityId_ = nextSel;
        selectedEntityIds_ = {nextSel};
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    auto handlePaintCellCmd = [this](std::string_view inlineArgs, const EditorCommandPayload& payload) -> bool {
        if (IsTilemapEditingLocked()) return false;
        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (eid == 0u) return false;
        int tx = static_cast<int>(payload.GetExtraInt("tx", payload.GetExtraInt("x", payload.codeCol)));
        int ty = static_cast<int>(payload.GetExtraInt("ty", payload.GetExtraInt("y", payload.codeLine)));
        int layerIdx = payload.extras.count("layerIdx")
            ? static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_))
            : tilemapActiveLayer_;
        int mode = payload.extras.count("mode")
            ? static_cast<int>(payload.GetExtraInt("mode", tilemapBrushMode_))
            : tilemapBrushMode_;
        if (payload.extras.count("tileId")) {
            const int tid = static_cast<int>(payload.GetExtraInt("tileId", tilemapActiveTileId_));
            if (tid <= 0) {
                mode = 1; // Eraser
            } else {
                tilemapActiveTileId_ = tid;
                tilemapStampCols_ = 1;
                tilemapStampRows_ = 1;
                tilemapStampCsv_ = std::to_string(tid);
                if (mode == 1) mode = 0;
            }
        }
        const std::string spec = !inlineArgs.empty() ? std::string(inlineArgs) : payload.textPayload;
        if (!spec.empty()) {
            int vals[4] = {tx, ty, -999, layerIdx};
            int vi = 0;
            std::size_t pos = 0u;
            while (pos <= spec.size() && vi < 4) {
                const std::size_t cm = spec.find(',', pos);
                const std::string tok = (cm == std::string::npos) ? spec.substr(pos) : spec.substr(pos, cm - pos);
                if (!tok.empty()) vals[vi++] = std::atoi(tok.c_str());
                if (cm == std::string::npos) break;
                pos = cm + 1u;
            }
            if (vi >= 2) {
                tx = vals[0];
                ty = vals[1];
                if (vi >= 3 && vals[2] != -999) {
                    if (vals[2] <= 0) {
                        mode = 1;
                    } else {
                        tilemapActiveTileId_ = vals[2];
                        tilemapStampCols_ = 1;
                        tilemapStampRows_ = 1;
                        tilemapStampCsv_ = std::to_string(vals[2]);
                        mode = 0;
                    }
                }
                if (vi >= 4) layerIdx = vals[3];
            }
        }
        return PaintTilemapCellsAtGrid(eid, layerIdx, tx, ty, mode, true);
    };
    reg("tilemap_paint_cell", [handlePaintCellCmd](const EditorCommandPayload& payload) {
        return handlePaintCellCmd("", payload);
    });

    // XAML Visual Designer 3.0 (Blend Layout Adorners, Multi-Select Key Object & Surgical Patching)
    reg("xaml_insert_button", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("Button"); });
    reg("xaml_insert_textblock", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("TextBlock"); });
    reg("xaml_insert_stackpanel", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("StackPanel"); });
    reg("xaml_insert_slider", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("Slider"); });
    reg("xaml_insert_checkbox", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("CheckBox"); });
    reg("xaml_insert_control", [this](const EditorCommandPayload& payload) {
        return !payload.textPayload.empty() && InsertXamlPaletteControl(payload.textPayload);
    });
    reg("xaml_canvas_click", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        xamlController_.ClearAlignmentGuides();
        const bool ctrlToggle = payload.GetExtraBool("ctrlToggle", false);
        const bool directLeaf = payload.GetExtraBool("directLeaf", false);
        const std::int32_t styleSrcId = static_cast<std::int32_t>(payload.GetExtraInt("styleDropperSourceId", -1));
        std::int32_t hitId = -1;
        SelectionAdornerRect adorner{};
        if (xamlController_.HitTestCanvasPoint(payload.xamlClickX, payload.xamlClickY, hitId, &adorner, directLeaf)) {
            if (styleSrcId >= 0 && styleSrcId != hitId &&
                xamlController_.Dom().GetElement(styleSrcId) != nullptr &&
                xamlController_.Dom().GetElement(hitId) != nullptr) {
                aero::XamlDomDocument working = xamlController_.Dom();
                static constexpr const char* kStyleProps[] = {
                    "Background", "Foreground", "BorderBrush", "BorderThickness",
                    "CornerRadius", "FontSize", "Style"};
                bool changed = false;
                for (const char* prop : kStyleProps) {
                    if (const auto v = working.GetAttributeValue(styleSrcId, prop)) {
                        (void)working.SetAttributeInPlace(hitId, prop, *v, nullptr);
                        changed = true;
                    }
                }
                if (changed && xamlController_.Session().ApplySourcePatchFromDesigner(
                                   working.SourceText(), "Copy XAML Style Attributes")) {
                    transactionBus_.BreakCoalesceChain();
                    xamlController_.SelectElement(hitId);
                    SyncXamlDesignerToUi(true);
                    SyncGameViewportHudToUi();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (ctrlToggle) {
                if (xamlController_.IsElementSelected(hitId) && xamlController_.SelectedElementIds().size() >= 2u &&
                    xamlController_.KeyObjectElementId() != hitId) {
                    xamlController_.PromoteKeyObject(hitId);
                } else {
                    xamlController_.ToggleSelectElement(hitId);
                }
            } else {
                if (xamlController_.SelectedElementId() == hitId && xamlController_.SelectedElementIds().size() == 1u) {
                    return false;
                }
                xamlController_.SelectElement(hitId);
            }
            SyncXamlDesignerSelectionToUi();
            SyncStatusBarToUi();
            return true;
        }
        if (!ctrlToggle && xamlController_.SelectedElementId() >= 0) {
            xamlController_.SelectElement(-1);
            SyncXamlDesignerSelectionToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    auto resolvePayloadXamlElemId = [this](const EditorCommandPayload& payload, std::int32_t fallbackId) -> std::int32_t {
        if (payload.extras.count("elementId") > 0u) {
            return static_cast<std::int32_t>(payload.GetExtraInt("elementId", fallbackId));
        }
        if (payload.entityId > 0u) {
            return static_cast<std::int32_t>(payload.entityId);
        }
        return fallbackId;
    };

    auto resolveActiveTemplateOrRootId = [this](std::int32_t hintElemId) -> std::int32_t {
        const auto& dom = xamlController_.Dom();
        auto findAncTemplate = [&](std::int32_t startId) -> std::int32_t {
            for (std::int32_t cur = startId, d = 0; cur >= 0 && d < 32; ++d) {
                const auto* ce = dom.GetElement(cur);
                if (!ce) break;
                const std::string& ct = ce->localName.empty() ? ce->rawName : ce->localName;
                if (ct == "ControlTemplate") return cur;
                cur = ce->parentId;
            }
            return -1;
        };
        if (xamlController_.IsolatedScopeElementId() >= 0) {
            const std::int32_t tIso = findAncTemplate(xamlController_.IsolatedScopeElementId());
            if (tIso >= 0) return tIso;
        }
        if (hintElemId >= 0) {
            const std::int32_t tHint = findAncTemplate(hintElemId);
            if (tHint >= 0) return tHint;
        }
        return dom.RootElementId();
    };

    auto parseRecSeconds = [](const std::string& raw, float fallback) -> float {
        if (raw.empty()) return fallback;
        std::string s = raw;
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == 's' || s.back() == 'S')) {
            s.pop_back();
        }
        if (s.empty()) return fallback;
        char* endPtr = nullptr;
        const float v = std::strtof(s.c_str(), &endPtr);
        if (endPtr == s.c_str() || !std::isfinite(v)) return fallback;
        return std::max(0.0f, v);
    };

    auto getElementNameAttr = [](const aero::XamlDomDocument& dom, std::int32_t elemId) -> std::string {
        if (elemId < 0 || dom.GetElement(elemId) == nullptr) return {};
        if (const auto xn = dom.GetAttributeValue(elemId, "x:Name"); xn && !xn->empty()) {
            return std::string(*xn);
        }
        if (const auto nn = dom.GetAttributeValue(elemId, "Name"); nn && !nn->empty()) {
            return std::string(*nn);
        }
        return {};
    };

    auto ensureElementTargetName = [&getElementNameAttr](aero::XamlDomDocument& dom, std::int32_t elemId) -> std::string {
        std::string existing = getElementNameAttr(dom, elemId);
        if (!existing.empty()) return existing;
        const auto* el = dom.GetElement(elemId);
        if (!el) return {};
        std::string baseTag = el->localName.empty() ? el->rawName : el->localName;
        if (!baseTag.empty()) {
            baseTag[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(baseTag[0])));
        } else {
            baseTag = "elem";
        }
        int suffix = 1;
        while (dom.FindElementByName(baseTag + "_" + std::to_string(suffix)) >= 0) {
            ++suffix;
        }
        const std::string assigned = baseTag + "_" + std::to_string(suffix);
        if (dom.SetAttributeInPlace(elemId, "x:Name", assigned, nullptr)) {
            return assigned;
        }
        return {};
    };

    auto reselectElementByNameAfterPatch = [this](const std::string& targetName) {
        if (targetName.empty()) return;
        const std::int32_t refreshedId = xamlController_.Dom().FindElementByName(targetName);
        if (refreshedId >= 0) {
            xamlController_.SelectElement(refreshedId);
        }
    };

    auto recordAttrDeltaToWorkingDom = [this, resolveActiveTemplateOrRootId, parseRecSeconds, ensureElementTargetName](
        aero::XamlDomDocument& working,
        const EditorCommandPayload& payload,
        std::int32_t elemId,
        std::string_view propPath,
        std::string_view newValue,
        std::string& outTargetName,
        std::string& outUndoLabel,
        std::string& outErr) -> bool {
        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool globalRec = xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff;
        const bool vsmRec = payload.GetExtraBool("vsmRecording", false) || globalRec;
        const bool sbRec = payload.GetExtraBool("sbRecording", false) || globalRec;
        if (!vsmRec && !sbRec) return false;

        // Guarantee target element has x:Name BEFORE any structural DOM insertion shifts element IDs
        outTargetName = ensureElementTargetName(working, elemId);

        const std::string vsmState = payload.GetExtraString("vsmState", activePreviewVsmState_);
        const std::string vsmGroup = payload.GetExtraString(
            "vsmGroup", activePreviewVsmGroup_.empty() ? "CommonStates" : activePreviewVsmGroup_);
        const float vsmTransSec = std::max(
            0.01f, parseRecSeconds(payload.GetExtraString("vsmTransitionSec", "0.18"), 0.18f));

        // Priority 1: Non-Normal VisualState delta recording (never overwrites base Local attr)
        if (vsmRec && !vsmState.empty() && vsmState != "Normal") {
            const std::int32_t vsmHostId = resolveActiveTemplateOrRootId(elemId);
            if (!XamlVsmAndStoryboardCodec::RecordVisualStateProperty(
                    working, vsmHostId, vsmGroup, vsmState, vsmTransSec,
                    elemId, propPath, newValue, &outErr)) {
                return false;
            }
            activePreviewVsmGroup_ = vsmGroup;
            activePreviewVsmState_ = vsmState;
            outUndoLabel = "Record VSM [" + vsmState + "] " + std::string(propPath);
            return true;
        }

        // Priority 2: Storyboard keyframe recording (e.g., Normal + active Storyboard @ extra.sbTime)
        if (!sbRec && explicitSbOff) return false;
        const std::string sbName = payload.GetExtraString("sbName", "Normal_Transition");
        const float sbTime = parseRecSeconds(payload.GetExtraString("sbTime", "0"), 0.0f);
        if (!XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
                working, sbName, elemId, propPath, sbTime, newValue, 0.015f, &outErr)) {
            return false;
        }
        char tBuf[32]{};
        std::snprintf(tBuf, sizeof(tBuf), "%.2fs", static_cast<double>(sbTime));
        outUndoLabel = "Record Keyframe [" + sbName + " @ " + std::string(tBuf) + "] " + std::string(propPath);
        return true;
    };

    reg("xaml_resize_selected", [this, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::string mergeKey = payload.GetExtraString("mergeKey");
        const bool snap = payload.GetExtraBool("snapToGuides", false);
        const bool altMoveCell = payload.GetExtraBool("altMoveCell", false);
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (payload.extras.count("gridStep")) {
            xamlController_.SetSnapGridStep(static_cast<float>(payload.GetExtraDouble("gridStep", 1.0)));
        }
        const int phase = payload.extras.count("editPhase")
            ? static_cast<int>(payload.GetExtraInt("editPhase", -1))
            : payload.editPhase;

        // VSM / Storyboard Recording Intercept: compute geometry delta on a scratch controller
        // and write changed layout attributes into VSM/Storyboard without mutating base Local attrs.
        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        const std::int32_t selId = xamlController_.SelectedElementId();
        if (recActive && selId >= 0 && xamlController_.Dom().GetElement(selId) != nullptr) {
            EditorTransactionBus scratchBus;
            XamlDesignerController scratchCtrl(scratchBus);
            if (scratchCtrl.LoadSource(xamlController_.SourceText(), nullptr)) {
                (void)scratchCtrl.ComputeFallbackVisualBounds(canvasW, canvasH);
                if (payload.extras.count("gridStep")) {
                    scratchCtrl.SetSnapGridStep(static_cast<float>(payload.GetExtraDouble("gridStep", 1.0)));
                }
                scratchCtrl.SelectElement(selId);
                if (scratchCtrl.ResizeOrMoveSelectedElement(
                        payload.xamlResizeDx, payload.xamlResizeDy, payload.xamlHandleIndex,
                        {}, snap, canvasW, canvasH, altMoveCell)) {
                    const auto& beforeDom = xamlController_.Dom();
                    const auto& afterDom = scratchCtrl.Dom();
                    aero::XamlDomDocument working = beforeDom;
                    std::string trackedTargetName;
                    bool recordedAny = false;
                    std::string undoLabel;
                    std::string recErr;
                    for (const char* geomAttr : {"Width", "Height", "Canvas.Left", "Canvas.Top", "Margin", "HorizontalAlignment", "VerticalAlignment"}) {
                        const auto beforeVal = beforeDom.GetAttributeValue(selId, geomAttr);
                        const auto afterVal = afterDom.GetAttributeValue(selId, geomAttr);
                        if (afterVal.has_value() && (!beforeVal.has_value() || *beforeVal != *afterVal)) {
                            std::int32_t curWorkingId = selId;
                            if (!trackedTargetName.empty()) {
                                const std::int32_t foundId = working.FindElementByName(trackedTargetName);
                                if (foundId >= 0) curWorkingId = foundId;
                            }
                            std::string stepTargetName;
                            std::string stepLabel;
                            if (recordAttrDeltaToWorkingDom(
                                    working, payload, curWorkingId, geomAttr, *afterVal,
                                    stepTargetName, stepLabel, recErr)) {
                                recordedAny = true;
                                if (trackedTargetName.empty() && !stepTargetName.empty()) {
                                    trackedTargetName = std::move(stepTargetName);
                                }
                                if (undoLabel.empty()) undoLabel = std::move(stepLabel);
                            }
                        }
                    }
                    if (recordedAny && xamlController_.Session().ApplySourcePatchFromDesigner(
                            working.SourceText(), undoLabel.empty() ? "Record Canvas Geometry" : undoLabel)) {
                        reselectElementByNameAfterPatch(trackedTargetName);
                        transactionBus_.BreakCoalesceChain();
                        xamlController_.ClearAlignmentGuides();
                        SyncXamlDesignerToUi(true);
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                        return true;
                    }
                    if (!recErr.empty()) {
                        AppendConsoleLog(ConsoleSeverity::Warn, "VSM", recErr);
                    }
                }
            }
            SyncXamlDesignerBoundsAndAdornerToUi();
            return false;
        }

        if (xamlController_.ResizeOrMoveSelectedElement(
                payload.xamlResizeDx, payload.xamlResizeDy, payload.xamlHandleIndex,
                mergeKey, snap, canvasW, canvasH, altMoveCell)) {
            if (mergeKey.empty() || phase == 2) {
                transactionBus_.BreakCoalesceChain();
                xamlController_.ClearAlignmentGuides();
            }
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        SyncXamlDesignerBoundsAndAdornerToUi();
        return false;
    });
    reg("xaml_marquee_select", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        xamlController_.ClearAlignmentGuides();
        const float x0 = payload.xamlClickX;
        const float y0 = payload.xamlClickY;
        const float x1 = static_cast<float>(payload.GetExtraDouble("x1", x0));
        const float y1 = static_cast<float>(payload.GetExtraDouble("y1", y0));
        const bool additive = payload.GetExtraBool("additive", false);
        (void)xamlController_.SelectElementsInRect(x0, y0, x1, y1, additive);
        SyncXamlDesignerSelectionToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_reorder_flow_slot", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        xamlController_.ClearAlignmentGuides();
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const auto* el = xamlController_.Dom().GetElement(elemId);
        if (!el || el->parentId < 0) return false;
        const auto slot = xamlController_.ComputeFlowInsertSlot(
            el->parentId, payload.xamlClickX, payload.xamlClickY, elemId);
        if (!slot.has_value()) return false;
        if (xamlController_.ReorderElementToIndex(elemId, slot->domInsertIndex)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        SyncXamlDesignerBoundsAndAdornerToUi();
        return false;
    });
    reg("xaml_refresh_bounds", [this](const EditorCommandPayload&) {
        xamlBoundsDirty_ = true;
        SyncXamlDesignerBoundsAndAdornerToUi();
        return true;
    });
    reg("xaml_code_cursor_sync", [this](const EditorCommandPayload& payload) {
        const int line1 = std::max(1, payload.codeLine + 1);
        const int col1 = std::max(1, payload.codeCol + 1);
        const std::int32_t prevSelId = xamlController_.SelectedElementId();
        const std::size_t prevSelCount = xamlController_.SelectedElementIds().size();
        const std::int32_t selId = xamlController_.SyncSelectionFromCodeCursor(line1, col1);
        if (selId == prevSelId && prevSelCount <= 1u) {
            return false;
        }
        SyncXamlDesignerSelectionToUi();
        SyncStatusBarToUi();
        return selId >= 0;
    });
    reg("xaml_select_element", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, -1);
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        const bool ctrlToggle = payload.GetExtraBool("ctrlToggle", false);
        const bool shiftRange = payload.GetExtraBool("shiftRange", false);
        if (!shiftRange && !ctrlToggle &&
            xamlController_.SelectedElementId() == elemId &&
            xamlController_.SelectedElementIds().size() == 1u) {
            return false;
        }
        if (shiftRange && xamlController_.SelectedElementId() >= 0) {
            const std::int32_t anchorId = xamlController_.KeyObjectElementId() >= 0
                ? xamlController_.KeyObjectElementId()
                : xamlController_.SelectedElementId();
            const std::int32_t lo = std::min(anchorId, elemId);
            const std::int32_t hi = std::max(anchorId, elemId);
            xamlController_.SelectElement(anchorId);
            for (std::int32_t id = lo; id <= hi; ++id) {
                const auto* el = xamlController_.Dom().GetElement(id);
                if (!el || id == anchorId) continue;
                const std::string& t = el->localName.empty() ? el->rawName : el->localName;
                if (t.find('.') != std::string::npos || t == "RowDefinition" || t == "ColumnDefinition" ||
                    t == "Setter" || t == "VisualState" || t == "VisualStateGroup") {
                    continue;
                }
                if (!xamlController_.IsElementSelected(id)) {
                    xamlController_.ToggleSelectElement(id);
                }
            }
            xamlController_.PromoteKeyObject(anchorId);
        } else if (ctrlToggle) {
            if (xamlController_.IsElementSelected(elemId) && xamlController_.SelectedElementIds().size() >= 2u &&
                xamlController_.KeyObjectElementId() != elemId) {
                xamlController_.PromoteKeyObject(elemId);
            } else {
                xamlController_.ToggleSelectElement(elemId);
            }
        } else {
            xamlController_.SelectElement(elemId);
        }
        SyncXamlDesignerSelectionToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_set_attr", [this, resolvePayloadXamlElemId, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = xamlController_.Dom().RootElementId();
        if (elemId < 0) return false;

        // VSM & Storyboard Red-Frame Recorder Intercept (`extra.vsmRecording == 1` or `extra.sbRecording == 1`)
        // Priority 1: Non-Normal VisualState delta; Priority 2: Storyboard keyframe upsert at `extra.sbTime`.
        // NEVER overwrites the element's base Local attribute.
        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        if (recActive) {
            aero::XamlDomDocument working = xamlController_.Dom();
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, elemId, payload.propPath, payload.textPayload,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName);
                    transactionBus_.BreakCoalesceChain();
                    SyncXamlDesignerToUi(true);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (!recErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Warn, "VSM", recErr);
            }
            return false;
        }

        // Multi-Select Batch Property Write (except unique x:Name / Name)
        const auto& selIds = xamlController_.SelectedElementIds();
        if (selIds.size() > 1u &&
            xamlController_.IsElementSelected(elemId) &&
            payload.propPath != "x:Name" && payload.propPath != "Name") {
            aero::XamlDomDocument working = xamlController_.Dom();
            bool anyChanged = false;
            for (const std::int32_t mid : selIds) {
                if (working.GetElement(mid) != nullptr) {
                    if (working.SetAttributeInPlace(mid, payload.propPath, payload.textPayload, nullptr)) {
                        anyChanged = true;
                    }
                }
            }
            if (anyChanged && xamlController_.Session().ApplySourcePatchFromDesigner(
                                  working.SourceText(), "Batch Set XAML " + payload.propPath)) {
                transactionBus_.BreakCoalesceChain();
                SyncXamlDesignerToUi(true);
                SyncGameViewportHudToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
            return false;
        }

        if (xamlController_.Session().SetAttributeFromDesigner(elemId, payload.propPath, payload.textPayload)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_remove_attr", [this](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::int32_t elemId = payload.entityId > 0u
            ? static_cast<std::int32_t>(payload.entityId)
            : static_cast<std::int32_t>(payload.GetExtraInt("elementId", xamlController_.SelectedElementId()));
        if (elemId < 0) elemId = xamlController_.SelectedElementId();
        if (elemId < 0) return false;
        if (xamlController_.Session().RemoveAttributeFromDesigner(elemId, payload.propPath)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_delete_selected", [this](const EditorCommandPayload&) {
        const std::int32_t selId = xamlController_.SelectedElementId();
        if (selId < 0 || selId == xamlController_.Dom().RootElementId()) return false;
        if (xamlController_.IsElementLocked(selId)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", "Selected XAML element is locked and cannot be deleted.");
            SyncXamlDesignerBoundsAndAdornerToUi();
            return false;
        }
        std::int32_t nextSel = -1;
        if (const auto* el = xamlController_.Dom().GetElement(selId)) {
            nextSel = el->parentId;
        }
        if (xamlController_.Session().RemoveElementFromDesigner(selId)) {
            transactionBus_.BreakCoalesceChain();
            xamlController_.SelectElement(nextSel);
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_align_selected", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const int modeInt = static_cast<int>(payload.GetExtraInt("alignMode", 0));
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        const auto mode = static_cast<XamlAlignMode>(std::clamp(modeInt, 0, 5));
        std::string hint;
        const bool ok = xamlController_.AlignSelectedElements(mode, canvasW, canvasH, &hint);
        if (!hint.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", hint);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("xaml_distribute_selected", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const bool horiz = payload.GetExtraBool("horizontal", true);
        std::string hint;
        const bool ok = xamlController_.DistributeSelectedElements(horiz, &hint);
        if (!hint.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", hint);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("xaml_toggle_anchor_chain", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        std::int32_t elemId = payload.entityId > 0u
            ? static_cast<std::int32_t>(payload.entityId)
            : xamlController_.SelectedElementId();
        const int edgeIdx = static_cast<int>(payload.GetExtraInt("edgeIndex", 0));
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (elemId < 0) return false;
        if (xamlController_.ToggleMarginAnchorChain(elemId, edgeIdx, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_split_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const float offsetPx = static_cast<float>(payload.GetExtraDouble("offsetPx", 100.0));
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (gridId < 0) return false;
        if (xamlController_.SplitGridTrackAt(gridId, isCol, offsetPx, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_cycle_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const int trackIdx = static_cast<int>(payload.GetExtraInt("trackIndex", 0));
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (gridId < 0) return false;
        if (xamlController_.CycleGridTrackMode(gridId, isCol, trackIdx, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_draw_insert", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::string kind = payload.textPayload.empty() ? std::string("Border") : payload.textPayload;
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (xamlController_.InsertPaletteControlRect(
                payload.xamlClickX, payload.xamlClickY,
                payload.xamlResizeDx, payload.xamlResizeDy,
                kind, -1, SingleChildConflictMode::AutoWrapInGrid, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_wrap_selected", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::string wrapper = payload.textPayload.empty() ? std::string("Grid") : payload.textPayload;
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (xamlController_.WrapSelectedInContainer(wrapper, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_toggle_alignment_guides", [this](const EditorCommandPayload&) {
        xamlController_.ClearAlignmentGuides();
        SyncXamlDesignerToUi(false);
        return true;
    });
    reg("xaml_set_grid_snap", [this](const EditorCommandPayload& payload) {
        const float step = static_cast<float>(payload.GetExtraDouble("gridStep", payload.boolVal ? 8.0 : 1.0));
        xamlController_.SetSnapGridStep(step);
        return true;
    });
    reg("xaml_duplicate_selected", [this](const EditorCommandPayload&) {
        RefreshXamlVisualBounds();
        if (xamlController_.DuplicateSelectedElement()) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_reorder_selected", [this](const EditorCommandPayload& payload) {
        const int delta = static_cast<int>(payload.GetExtraInt("delta", 0));
        if (xamlController_.ReorderSelectedElement(delta)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_unwrap_selected", [this](const EditorCommandPayload&) {
        if (xamlController_.UnwrapSelectedContainer()) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_toggle_element_visibility", [this](const EditorCommandPayload& payload) {
        std::int32_t elemId = payload.entityId > 0u
            ? static_cast<std::int32_t>(payload.entityId)
            : static_cast<std::int32_t>(payload.GetExtraInt("elementId", xamlController_.SelectedElementId()));
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        bool ok = false;
        if (payload.GetExtraBool("runtimeVisibility", false)) {
            const auto curVis = xamlController_.Dom().GetAttributeValue(elemId, "Visibility");
            const bool isHidden = curVis.has_value() && (*curVis == "Collapsed" || *curVis == "Hidden");
            ok = isHidden
                ? xamlController_.Session().RemoveAttributeFromDesigner(elemId, "Visibility")
                : xamlController_.Session().SetAttributeFromDesigner(elemId, "Visibility", "Collapsed");
        } else {
            ok = xamlController_.ToggleElementDesignHidden(elemId);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("xaml_toggle_element_locked", [this](const EditorCommandPayload& payload) {
        std::int32_t elemId = payload.entityId > 0u
            ? static_cast<std::int32_t>(payload.entityId)
            : static_cast<std::int32_t>(payload.GetExtraInt("elementId", xamlController_.SelectedElementId()));
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        (void)xamlController_.ToggleElementDesignLocked(elemId);
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_set_artboard_design_size", [this](const EditorCommandPayload& payload) {
        const float w = static_cast<float>(payload.GetExtraDouble("designW", 800.0));
        const float h = static_cast<float>(payload.GetExtraDouble("designH", 450.0));
        const int phase = static_cast<int>(payload.GetExtraInt("editPhase", 2));
        std::string mergeKey = (phase < 2) ? std::string("XamlArtboardEdgeResize") : std::string{};
        if (!xamlController_.SetArtboardDesignSize(w, h, std::move(mergeKey))) {
            return false;
        }
        if (phase >= 2) {
            transactionBus_.BreakCoalesceChain();
        }
        SyncXamlDesignerToUi(phase >= 2);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_live_edit_source", [this](const EditorCommandPayload& payload) {
        const std::string& nextText = !payload.xamlPayload.empty() ? payload.xamlPayload : payload.textPayload;
        if (nextText.empty() || nextText == xamlController_.SourceText()) {
            return true;
        }
        aero::XamlDomDocument probeDoc;
        std::string parseErr;
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!aero::XamlDomDocument::Parse(nextText, probeDoc, &parseErr)) {
            if (rootObj.valid()) {
                CancelPendingXamlValidation();
                const auto diags = xamlLanguageService_.ValidateXaml(
                    nextText, xamlTemplateService_.ResourceIndex().AllKeys());
                PublishXamlDiagnostics(diags);
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetXamlLiveParseStatus",
                    {aero::UnifiedValue{false},
                     aero::UnifiedValue{aero::StringValue{std::string_view{parseErr}}}});
            }
            return false;
        }
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(nextText, "Edit XAML Source", "XamlLiveCodeEdit")) {
            return false;
        }
        lastSyncedXamlSource_ = xamlController_.SourceText();
        xamlBoundsDirty_ = true;
        if (rootObj.valid()) {
            const std::string previewXaml = BuildActiveXamlPreviewMarkup();
            (void)appHost_.InvokeScriptMethod(
                rootObj, "MountLiveXamlPreviewTree",
                {aero::UnifiedValue{aero::StringValue{std::string_view{previewXaml}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlLiveParseStatus",
                {aero::UnifiedValue{true},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"Valid XAML"}}}});
        }
        SyncXamlDesignerToUi(false);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_storyboard_set_playing", [this](const EditorCommandPayload& payload) {
        xamlStoryboardPlaying_ = payload.boolVal || (payload.GetExtraInt("playing", 0) != 0);
        return true;
    });
    reg("xaml_commit_storyboard", [this, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        const std::string sbName = payload.textPayload.empty() ? std::string("Normal_Transition") : payload.textPayload;
        const std::string tracksSpec = payload.GetExtraString("tracksSpec");
        const std::string defaultSplineSpec = payload.GetExtraString("splineSpec", "0.22,1.00,0.36,1.00");
        if (tracksSpec.empty() || xamlController_.Dom().RootElementId() < 0) {
            return false;
        }
        const auto tracks = XamlVsmAndStoryboardCodec::DecodeTracksSpec(tracksSpec, defaultSplineSpec);
        if (tracks.empty()) {
            return false;
        }
        const std::string prevSelName = getElementNameAttr(xamlController_.Dom(), xamlController_.SelectedElementId());
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string sbErr;
        if (!XamlVsmAndStoryboardCodec::UpsertStoryboardInDom(working, sbName, tracks, &sbErr)) {
            if (!sbErr.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", sbErr);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Save UI Storyboard '" + sbName + "'")) {
            reselectElementByNameAfterPatch(prevSelName);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_storyboard_remove_keyframe", [this, resolvePayloadXamlElemId, parseRecSeconds, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = xamlController_.Dom().RootElementId();
        if (elemId < 0) return false;
        const std::string targetName = getElementNameAttr(xamlController_.Dom(), elemId);
        const std::string sbName = payload.GetExtraString("sbName", "");
        const float sbTime = parseRecSeconds(payload.GetExtraString("sbTime", "0"), 0.0f);
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string rmErr;
        if (!XamlVsmAndStoryboardCodec::RemoveStoryboardKeyframe(
                working, sbName, elemId, payload.propPath, sbTime, 0.015f, &rmErr)) {
            if (!rmErr.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", rmErr);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Remove Keyframe " + payload.propPath)) {
            reselectElementByNameAfterPatch(targetName);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    // =========================================================================
    // XAML Designer 4.0 — Template Scope, Direct Manipulation, Brushes, VSM,
    //                     MVVM Sample Data & Native XAML Language Service
    // =========================================================================
    reg("xaml_enter_template_scope", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const auto& dom = xamlController_.Dom();
        if (elemId < 0 && !payload.textPayload.empty()) {
            for (const auto& el : dom.Elements()) {
                const auto xk = dom.GetAttributeValue(el.id, "x:Key");
                if (xk && *xk == payload.textPayload) {
                    elemId = el.id;
                    break;
                }
            }
        }
        // If pointing at a <Style>, drill directly into its <ControlTemplate> child if present
        if (const auto* el = dom.GetElement(elemId)) {
            const std::string tag = el->localName.empty() ? el->rawName : el->localName;
            if (tag == "Style") {
                for (const auto& cand : dom.Elements()) {
                    const std::string cTag = cand.localName.empty() ? cand.rawName : cand.localName;
                    if (cTag != "ControlTemplate") continue;
                    for (std::int32_t p = cand.parentId, d = 0; p >= 0 && d < 6; ++d) {
                        if (p == elemId) {
                            elemId = cand.id;
                            break;
                        }
                        const auto* pe = dom.GetElement(p);
                        p = pe ? pe->parentId : -1;
                    }
                }
            }
        }
        if (!xamlController_.EnterIsolationScope(elemId)) {
            return false;
        }
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_exit_template_scope", [this](const EditorCommandPayload&) {
        xamlController_.ExitIsolationScope();
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_edit_template_copy", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) {
            return false;
        }
        aero::XamlDomDocument working = xamlController_.Dom();
        std::int32_t injectedTemplateId = -1;
        std::string err;
        if (!XamlTemplateAndResourceService::InjectControlTemplateCopy(
                working, elemId, payload.textPayload, &injectedTemplateId, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Template", err);
            return false;
        }
        std::string injectedStyleKey;
        if (injectedTemplateId >= 0) {
            for (std::int32_t p = injectedTemplateId, d = 0; p >= 0 && d < 6; ++d) {
                const auto* pe = working.GetElement(p);
                if (!pe) break;
                if ((pe->localName.empty() ? pe->rawName : pe->localName) == "Style") {
                    if (const auto sk = working.GetAttributeValue(p, "x:Key")) {
                        injectedStyleKey = std::string(*sk);
                    }
                    break;
                }
                p = pe->parentId;
            }
        }
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Edit ControlTemplate Copy")) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();

        // Locate the newly created <ControlTemplate> in the refreshed DOM and enter isolation scope
        std::int32_t targetTemplateId = injectedTemplateId;
        const auto& refreshedDom = xamlController_.Dom();
        if (!injectedStyleKey.empty()) {
            for (const auto& el : refreshedDom.Elements()) {
                if ((el.localName.empty() ? el.rawName : el.localName) != "ControlTemplate") continue;
                for (std::int32_t p = el.parentId, d = 0; p >= 0 && d < 6; ++d) {
                    const auto* pe = refreshedDom.GetElement(p);
                    if (!pe) break;
                    if (const auto sk = refreshedDom.GetAttributeValue(p, "x:Key"); sk && *sk == injectedStyleKey) {
                        targetTemplateId = el.id;
                        break;
                    }
                    p = pe->parentId;
                }
            }
        }
        if (targetTemplateId >= 0 && refreshedDom.GetElement(targetTemplateId) != nullptr) {
            (void)xamlController_.EnterIsolationScope(targetTemplateId);
        }
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Template", "Generated ControlTemplate copy and entered isolation scope");
        return true;
    });

    reg("xaml_edit_data_template_copy", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::int32_t injectedDtId = -1;
        std::string err;
        if (!XamlTemplateAndResourceService::InjectDataTemplateCopy(
                working, elemId, payload.textPayload, &injectedDtId, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "DataTemplate", err);
            return false;
        }
        std::string injectedKey;
        if (injectedDtId >= 0) {
            if (const auto k = working.GetAttributeValue(injectedDtId, "x:Key")) {
                injectedKey = std::string(*k);
            }
        }
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Edit ItemTemplate (DataTemplate) Copy")) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        if (!injectedKey.empty()) {
            for (const auto& el : xamlController_.Dom().Elements()) {
                if ((el.localName.empty() ? el.rawName : el.localName) == "DataTemplate") {
                    if (const auto k = xamlController_.Dom().GetAttributeValue(el.id, "x:Key"); k && *k == injectedKey) {
                        (void)xamlController_.EnterIsolationScope(el.id);
                        break;
                    }
                }
            }
        }
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_set_items_panel", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.textPayload.empty()) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::SetItemsPanelKind(working, elemId, payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "ItemsPanel", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Set ItemsPanel (" + payload.textPayload + ")")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_make_user_control", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || elemId == xamlController_.Dom().RootElementId()) return false;
        std::string compName = payload.textPayload;
        if (compName.empty()) {
            if (const auto xn = xamlController_.Dom().GetAttributeValue(elemId, "x:Name"); xn && !xn->empty()) {
                compName = std::string(*xn) + "Control";
            } else {
                compName = "CustomHudCard";
            }
        }
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string ucXaml;
        std::string err;
        if (!XamlTemplateAndResourceService::ExtractElementToUserControl(
                working, elemId, compName, ucXaml, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Component", err);
            return false;
        }
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const std::filesystem::path compDir = assetDb_.ProjectRoot() / "ui" / "components";
            std::filesystem::create_directories(compDir, ec);
            const std::filesystem::path compFile = compDir / (compName + ".xaml");
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            (void)WriteFileUtf8(compFile, ucXaml);
            (void)assetDb_.ScanWorkspace();
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            SyncAssetBrowserToUi();
        }
        xamlLanguageService_.IngestRawScriptSource("public class " + compName + " : UserControl {}");
        xamlLanguageService_.FinalizeSchema();
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Make Into UserControl '" + compName + "'")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Component", "Extracted reusable UserControl ui/components/" + compName + ".xaml");
            return true;
        }
        return false;
    });

    reg("xaml_fix_missing_template_part", [this, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        const std::int32_t templateId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (templateId < 0) return false;
        const auto* tplEl = xamlController_.Dom().GetElement(templateId);
        if (!tplEl || (tplEl->localName.empty() ? tplEl->rawName : tplEl->localName) != "ControlTemplate") {
            return false;
        }
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::FixMissingTemplatePart(working, templateId, payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Template", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Insert Missing Template Part " + payload.textPayload)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_reparent_or_reorder", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        std::int32_t newParentId = -1;
        if (payload.extras.count("newParentId") > 0u) {
            newParentId = static_cast<std::int32_t>(payload.GetExtraInt("newParentId", -1));
        } else if (payload.extras.count("parentEntityId") > 0u) {
            newParentId = static_cast<std::int32_t>(payload.GetExtraInt("parentEntityId", -1));
        } else if (payload.parentEntityId > 0u) {
            newParentId = static_cast<std::int32_t>(payload.parentEntityId);
        }
        const int insertIdx = static_cast<int>(payload.GetExtraInt("insertIndex", -1));
        const auto designSz = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", designSz.width));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", designSz.height));
        if (elemId < 0 || newParentId < 0) return false;
        if (xamlController_.ReparentOrReorderElement(elemId, newParentId, insertIdx, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_rename_element", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) return false;
        if (xamlController_.RenameElementXName(elemId, payload.textPayload)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_resize_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const auto designSz = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", designSz.width));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", designSz.height));
        std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        if (gridId < 0) gridId = xamlController_.FindActiveGridContainerId(canvasW, canvasH);
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const int trackIdx = static_cast<int>(payload.GetExtraInt("trackIndex", 0));
        const float newLen = payload.extras.count("newLengthPx") > 0u
            ? static_cast<float>(payload.GetExtraDouble("newLengthPx", 120.0))
            : payload.floatVal;
        if (gridId < 0) return false;
        const bool ok = (!payload.textPayload.empty() && newLen < 0.0f)
            ? xamlController_.SetGridTrackSpec(gridId, isCol, trackIdx, payload.textPayload, canvasW, canvasH)
            : xamlController_.ResizeGridTrack(gridId, isCol, trackIdx, newLen, canvasW, canvasH);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_add_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const auto designSz = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        if (gridId < 0) gridId = xamlController_.SelectedElementId();
        if (gridId < 0) gridId = xamlController_.FindActiveGridContainerId(designSz.width, designSz.height);
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const std::string spec = payload.textPayload.empty() ? std::string("1*") : payload.textPayload;
        if (gridId < 0) return false;
        if (xamlController_.AppendGridTrack(gridId, isCol, spec)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_delete_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const auto designSz = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        if (gridId < 0) gridId = xamlController_.FindActiveGridContainerId(designSz.width, designSz.height);
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const int trackIdx = static_cast<int>(payload.GetExtraInt("trackIndex", 0));
        if (gridId < 0) return false;
        if (xamlController_.DeleteGridTrack(gridId, isCol, trackIdx)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_set_rotate_transform", [this, resolvePayloadXamlElemId, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) return false;
        const float angleDeg = payload.extras.count("angleDeg") > 0u
            ? static_cast<float>(payload.GetExtraDouble("angleDeg", 0.0))
            : payload.floatVal;
        const float pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", 0.5));
        const float pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", 0.5));

        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        if (recActive) {
            char angBuf[32]{};
            std::snprintf(angBuf, sizeof(angBuf), "%.1f", static_cast<double>(angleDeg));
            aero::XamlDomDocument working = xamlController_.Dom();
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, elemId, "Rotation", angBuf,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName);
                    transactionBus_.BreakCoalesceChain();
                    SyncXamlDesignerToUi(true);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (!recErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Warn, "VSM", recErr);
            }
            SyncXamlDesignerBoundsAndAdornerToUi();
            return false;
        }

        if (xamlController_.SetElementRotationAndPivot(elemId, angleDeg, pivotX, pivotY)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        SyncXamlDesignerBoundsAndAdornerToUi();
        return false;
    });

    reg("xaml_set_transform_2d", [this, resolvePayloadXamlElemId, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) return false;
        XamlElementTransform2D xf{};
        (void)xamlController_.GetElementTransform2D(elemId, xf);
        if (payload.extras.count("tx") > 0u) xf.translateX = static_cast<float>(payload.GetExtraDouble("tx", xf.translateX));
        if (payload.extras.count("ty") > 0u) xf.translateY = static_cast<float>(payload.GetExtraDouble("ty", xf.translateY));
        if (payload.extras.count("sx") > 0u) xf.scaleX = static_cast<float>(payload.GetExtraDouble("sx", xf.scaleX));
        if (payload.extras.count("sy") > 0u) xf.scaleY = static_cast<float>(payload.GetExtraDouble("sy", xf.scaleY));
        if (payload.extras.count("kx") > 0u) xf.skewX = static_cast<float>(payload.GetExtraDouble("kx", xf.skewX));
        if (payload.extras.count("ky") > 0u) xf.skewY = static_cast<float>(payload.GetExtraDouble("ky", xf.skewY));
        if (payload.extras.count("angleDeg") > 0u) xf.angleDeg = static_cast<float>(payload.GetExtraDouble("angleDeg", xf.angleDeg));
        if (payload.extras.count("pivotX") > 0u) xf.pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", xf.pivotX));
        if (payload.extras.count("pivotY") > 0u) xf.pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", xf.pivotY));

        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        if (recActive) {
            aero::XamlDomDocument working = xamlController_.Dom();
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            bool recordedAny = false;
            auto recOne = [&](const char* prop, float val) {
                char buf[32]{};
                std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(val));
                if (recordAttrDeltaToWorkingDom(working, payload, elemId, prop, buf, recordedTargetName, undoLabel, recErr)) {
                    recordedAny = true;
                }
            };
            if (payload.extras.count("tx") > 0u) recOne("TranslateX", xf.translateX);
            if (payload.extras.count("ty") > 0u) recOne("TranslateY", xf.translateY);
            if (payload.extras.count("sx") > 0u) recOne("ScaleX", xf.scaleX);
            if (payload.extras.count("sy") > 0u) recOne("ScaleY", xf.scaleY);
            if (payload.extras.count("kx") > 0u) recOne("SkewX", xf.skewX);
            if (payload.extras.count("ky") > 0u) recOne("SkewY", xf.skewY);
            if (payload.extras.count("angleDeg") > 0u) recOne("Rotation", xf.angleDeg);
            if (recordedAny && xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                reselectElementByNameAfterPatch(recordedTargetName);
                transactionBus_.BreakCoalesceChain();
                SyncXamlDesignerToUi(true);
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
        }

        const int phase = static_cast<int>(payload.GetExtraInt("editPhase", 2));
        std::string mergeKey = (phase < 2) ? ("XamlTransform2D_" + std::to_string(elemId)) : std::string{};
        if (xamlController_.SetElementTransform2D(elemId, xf, std::move(mergeKey))) {
            if (phase >= 2) transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(phase >= 2);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_update_resource_token", [this](const EditorCommandPayload& payload) {
        const std::string resKey = payload.propPath.empty() ? payload.GetExtraString("resourceKey") : payload.propPath;
        const std::string newVal = payload.textPayload;
        if (resKey.empty() || newVal.empty()) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (XamlTemplateAndResourceService::UpdateResourceValueInDom(working, resKey, newVal, &err)) {
            if (xamlController_.Session().ApplySourcePatchFromDesigner(
                    working.SourceText(), "Update Design Token '" + resKey + "'")) {
                transactionBus_.BreakCoalesceChain();
                SyncXamlDesignerToUi(true);
                SyncGameViewportHudToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
        }
        return false;
    });

    reg("xaml_set_preview_theme", [this](const EditorCommandPayload& payload) {
        activePreviewThemeDictPath_ = payload.textPayload.empty() ? std::string("Default") : payload.textPayload;
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_eyedropper_begin", [this](const EditorCommandPayload&) {
        return CaptureEyedropperSnapshot();
    });

    reg("xaml_eyedropper_hover", [this](const EditorCommandPayload& payload) {
        if (eyedropperRgba_.empty() || eyedropperW_ == 0u || eyedropperH_ == 0u) {
            (void)CaptureEyedropperSnapshot();
        }
        const float winX = static_cast<float>(payload.GetExtraDouble("windowX", -1.0));
        const float winY = static_cast<float>(payload.GetExtraDouble("windowY", -1.0));
        if (winX < 0.0f || winY < 0.0f) {
            return false;
        }
        const std::string hex = SampleEyedropperPixelHex(winX, winY);
        if (hex.empty()) {
            return false;
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostSetEyedropperHoverColor",
                {aero::UnifiedValue{aero::StringValue{std::string_view{hex}}}});
        }
        return true;
    });

    reg("xaml_eyedropper_pick", [this, resolvePayloadXamlElemId, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        std::string sampledHex;
        if (payload.extras.count("windowX") > 0u && payload.extras.count("windowY") > 0u) {
            if (eyedropperRgba_.empty() || eyedropperW_ == 0u || eyedropperH_ == 0u) {
                (void)CaptureEyedropperSnapshot();
            }
            const float winX = static_cast<float>(payload.GetExtraDouble("windowX", -1.0));
            const float winY = static_cast<float>(payload.GetExtraDouble("windowY", -1.0));
            if (winX >= 0.0f && winY >= 0.0f) {
                sampledHex = SampleEyedropperPixelHex(winX, winY);
            }
        }
        if (sampledHex.empty()) {
            if (const auto domSampled = xamlController_.PickElementBrushAtPoint(payload.xamlClickX, payload.xamlClickY);
                domSampled.has_value() && !domSampled->empty()) {
                sampledHex = *domSampled;
            }
        }
        eyedropperRgba_.clear();
        eyedropperW_ = 0u;
        eyedropperH_ = 0u;
        if (sampledHex.empty()) {
            return false;
        }
        std::int32_t targetId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (targetId < 0) targetId = xamlController_.SelectedElementId();
        if (targetId < 0 || xamlController_.Dom().GetElement(targetId) == nullptr) {
            return false;
        }
        const std::string targetProp = payload.propPath.empty() ? std::string("Background") : payload.propPath;
        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        if (recActive) {
            aero::XamlDomDocument working = xamlController_.Dom();
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, targetId, targetProp, sampledHex,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName);
                    transactionBus_.BreakCoalesceChain();
                    SyncXamlDesignerToUi(true);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
        }
        if (xamlController_.Session().SetAttributeFromDesigner(targetId, targetProp, sampledHex)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_set_gradient_brush", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        const std::string brushProp = payload.propPath.empty() ? std::string("Background") : payload.propPath;
        const bool isRadial = payload.GetExtraBool("isRadial", false);
        const float angleDeg = static_cast<float>(payload.GetExtraDouble("angleDeg", 90.0));
        const auto stops = XamlTemplateAndResourceService::ParseGradientStopsSpec(
            payload.GetExtraString("stopsSpec", "0.00:#FF2563EB;1.00:#FF06B6D4"));
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::SetGradientBrushOnElement(
                working, elemId, brushProp, isRadial, angleDeg, stops, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Brush", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Set Gradient Brush " + brushProp)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_extract_resource", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.propPath.empty() || payload.textPayload.empty()) return false;
        const bool useDyn = payload.GetExtraBool("useDynamic", true);
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::ExtractAttributeToResource(
                working, elemId, payload.propPath, payload.textPayload, useDyn, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Resources", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Extract Resource '" + payload.textPayload + "'")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_extract_style", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.textPayload.empty()) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::ExtractElementToStyle(
                working, elemId, payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Resources", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Extract Style '" + payload.textPayload + "'")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_goto_resource", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        std::filesystem::path targetAbs;
        int line1 = std::max(1, payload.codeLine);
        std::int32_t elemId = -1;
        if (!payload.textPayload.empty()) {
            if (const XamlResourceEntry* entry = xamlTemplateService_.ResourceIndex().FindByKey(payload.textPayload)) {
                if (!entry->absPath.empty()) targetAbs = U8Path(entry->absPath);
                line1 = std::max(1, entry->line1Based);
                elemId = entry->elementId;
            }
        }
        if (targetAbs.empty() && !payload.assetPath.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath)) {
                targetAbs = rec->absolutePath;
            } else {
                std::filesystem::path p = U8Path(payload.assetPath);
                if (!p.is_absolute() && !assetDb_.ProjectRoot().empty()) p = assetDb_.ProjectRoot() / p;
                targetAbs = p;
            }
        }
        std::error_code ec;
        if (!targetAbs.empty() && std::filesystem::exists(targetAbs, ec) &&
            (activeXamlPath_.empty() || !std::filesystem::equivalent(targetAbs, activeXamlPath_, ec))) {
            OpenXamlInTab(targetAbs, true);
        }
        if (elemId >= 0 && xamlController_.Dom().GetElement(elemId) != nullptr) {
            xamlController_.SelectElement(elemId);
            SyncXamlDesignerToUi(false);
        }
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostGotoXamlLine",
                {aero::UnifiedValue{static_cast<std::int64_t>(line1)},
                 aero::UnifiedValue{static_cast<std::int64_t>(1)}});
        }
        return true;
    });

    reg("xaml_vsm_add_state", [this, resolveActiveTemplateOrRootId, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const float transSec = static_cast<float>(payload.GetExtraDouble("transitionSec", 0.18));
        const std::int32_t hostId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (hostId < 0) return false;
        const std::string prevSelName = getElementNameAttr(xamlController_.Dom(), xamlController_.SelectedElementId());
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlVsmAndStoryboardCodec::AddVisualState(working, hostId, grp, payload.textPayload, transSec, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "VSM", err);
            return false;
        }
        activePreviewVsmGroup_ = grp;
        activePreviewVsmState_ = payload.textPayload;
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Add VisualState '" + payload.textPayload + "'")) {
            reselectElementByNameAfterPatch(prevSelName);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_vsm_remove_state", [this, resolveActiveTemplateOrRootId, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const std::int32_t hostId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (hostId < 0) return false;
        const std::string prevSelName = getElementNameAttr(xamlController_.Dom(), xamlController_.SelectedElementId());
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlVsmAndStoryboardCodec::RemoveVisualState(working, hostId, grp, payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "VSM", err);
            return false;
        }
        if (activePreviewVsmState_ == payload.textPayload) {
            activePreviewVsmState_.clear();
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Remove VisualState '" + payload.textPayload + "'")) {
            reselectElementByNameAfterPatch(prevSelName);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_vsm_preview_state", [this](const EditorCommandPayload& payload) {
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const std::string st = payload.textPayload;
        if (st.empty() || st == "Base") {
            activePreviewVsmGroup_.clear();
            activePreviewVsmState_.clear();
            activePreviewVsmGroupStates_.clear();
        } else {
            activePreviewVsmGroup_ = grp;
            activePreviewVsmState_ = (st == "Normal") ? std::string{} : st;
            const bool composeOrthogonal = payload.GetExtraBool("composeGroups", true);
            if (!composeOrthogonal) {
                activePreviewVsmGroupStates_.clear();
            }
            bool updatedGroup = false;
            for (auto it = activePreviewVsmGroupStates_.begin(); it != activePreviewVsmGroupStates_.end(); ++it) {
                if (it->first == grp) {
                    if (st == "Normal") {
                        activePreviewVsmGroupStates_.erase(it);
                    } else {
                        it->second = st;
                    }
                    updatedGroup = true;
                    break;
                }
            }
            if (!updatedGroup && st != "Normal") {
                activePreviewVsmGroupStates_.emplace_back(grp, st);
            }
        }
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_upsert_trigger_action", [this, resolvePayloadXamlElemId, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = resolveActiveTemplateOrRootId(-1);
        if (elemId < 0) return false;
        const bool isData = payload.GetExtraBool("isDataTrigger", false);
        const std::string propOrBind = payload.propPath.empty() ? std::string("IsMouseOver") : payload.propPath;
        const std::string matchVal = payload.GetExtraString("matchValue", "True");
        const std::string actionKind = payload.GetExtraString("actionKind", "PlayStoryboard");
        const std::string actionTarget = payload.textPayload.empty() ? std::string("Intro_Transition") : payload.textPayload;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlVsmAndStoryboardCodec::UpsertTriggerAction(
                working, elemId, isData, propOrBind, matchVal, actionKind, actionTarget, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Triggers", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Add XAML Trigger Action")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_upsert_trigger", [this, resolvePayloadXamlElemId, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = resolveActiveTemplateOrRootId(-1);
        if (elemId < 0) return false;
        const bool isData = payload.GetExtraBool("isDataTrigger", false);
        const std::string propOrBind = payload.propPath.empty() ? std::string("IsMouseOver") : payload.propPath;
        const std::string matchVal = payload.GetExtraString("matchValue", "True");
        const std::string setterProp = payload.GetExtraString("setterProp", "Opacity");
        const std::string setterVal = payload.textPayload.empty() ? std::string("0.9") : payload.textPayload;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlVsmAndStoryboardCodec::UpsertTrigger(
                working, elemId, isData, propOrBind, matchVal, setterProp, setterVal, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Triggers", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Upsert XAML Trigger")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_remove_trigger", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const int trigIdx = static_cast<int>(payload.GetExtraInt("triggerIndex", -1));
        if (trigIdx < 0) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        bool removed = XamlVsmAndStoryboardCodec::RemoveTrigger(working, elemId, trigIdx, &err);
        if (!removed && elemId != -1) {
            err.clear();
            removed = XamlVsmAndStoryboardCodec::RemoveTrigger(working, -1, trigIdx, &err);
        }
        if (!removed) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Triggers", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Remove XAML Trigger")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_apply_binding", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.propPath.empty()) return false;
        const std::string bindPath = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("path");
        if (bindPath.empty()) return false;
        const std::string markup = XamlDesignDataSynthesizer::FormatBindingMarkupEx(
            bindPath,
            payload.GetExtraString("mode"),
            payload.GetExtraString("fallbackValue"),
            payload.GetExtraString("stringFormat"),
            payload.GetExtraString("elementName"),
            payload.GetExtraString("relativeSource"),
            payload.GetExtraString("converter"),
            payload.GetExtraString("converterParam"),
            payload.GetExtraString("updateSourceTrigger"));
        if (xamlController_.Session().SetAttributeFromDesigner(elemId, payload.propPath, markup)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_toggle_sample_data", [this](const EditorCommandPayload& payload) {
        if (payload.extras.count("enabled") > 0u) {
            xamlSampleDataEnabled_ = payload.GetExtraBool("enabled", !xamlSampleDataEnabled_);
        } else {
            xamlSampleDataEnabled_ = payload.boolVal;
        }
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_generate_sample_data", [this](const EditorCommandPayload&) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string docStem = activeXamlPath_.empty()
            ? std::string("HudWorkbench")
            : ToUtf8GenericStr(activeXamlPath_.stem());
        const auto vmCands = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
            assetDb_.ProjectRoot(), scriptBuffersByPath_);
        const std::string mockJson =
            XamlDesignDataSynthesizer::GenerateDefaultSampleJson(xamlController_.Dom(), vmCands);
        std::filesystem::path savedPath;
        std::string err;
        if (!XamlDesignDataSynthesizer::SaveSampleDataJson(
                assetDb_.ProjectRoot(), docStem, mockJson, &savedPath, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "SampleData", err);
            return false;
        }
        xamlSampleDataEnabled_ = true;
        xamlLiveSampleOverrides_.clear();
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "SampleData", "Generated sample dataset: " + ToUtf8GenericStr(savedPath.filename()));
        return true;
    });

    reg("xaml_open_sample_data_json", [this](const EditorCommandPayload&) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string docStem = activeXamlPath_.empty()
            ? std::string("HudWorkbench")
            : ToUtf8GenericStr(activeXamlPath_.stem());
        std::filesystem::path targetJson =
            XamlDesignDataSynthesizer::ResolveSampleDataJsonPath(assetDb_.ProjectRoot(), docStem);
        std::error_code ec;
        if (!std::filesystem::exists(targetJson, ec) || std::filesystem::file_size(targetJson, ec) == 0u) {
            const auto vmCands = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
                assetDb_.ProjectRoot(), scriptBuffersByPath_);
            std::string seedJson = XamlDesignDataSynthesizer::GenerateDefaultSampleJson(
                xamlController_.Dom(), vmCands);
            if (!xamlLiveSampleOverrides_.empty()) {
                seedJson = XamlDesignDataSynthesizer::MergeOverridesIntoSampleJson(
                    seedJson, xamlLiveSampleOverrides_);
            }
            std::string err;
            if (!XamlDesignDataSynthesizer::SaveSampleDataJson(
                    assetDb_.ProjectRoot(), docStem, seedJson, &targetJson, &err)) {
                if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "SampleData", err);
                return false;
            }
            AppendConsoleLog(ConsoleSeverity::Info, "SampleData",
                "Created sample dataset: " + ToUtf8GenericStr(targetJson.filename()));
        }
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Script;
        OpenScriptInTab(targetJson, true);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_set_sample_data_field", [this](const EditorCommandPayload& payload) {
        const std::string key = payload.propPath;
        if (key.empty()) return false;
        const std::string val = payload.textPayload;
        const int phase = payload.extras.count("editPhase") > 0u
            ? static_cast<int>(payload.GetExtraInt("editPhase", 2))
            : (payload.editPhase > 0 ? payload.editPhase : 2);

        xamlSampleDataEnabled_ = true;
        xamlLiveSampleOverrides_[key] = val;

        if (phase >= 2 && !assetDb_.ProjectRoot().empty()) {
            const std::string docStem = activeXamlPath_.empty()
                ? std::string("HudWorkbench")
                : ToUtf8GenericStr(activeXamlPath_.stem());
            const std::string baseJson = XamlDesignDataSynthesizer::LoadSampleDataJson(
                assetDb_.ProjectRoot(), docStem);
            const std::string seedJson = baseJson.empty()
                ? XamlDesignDataSynthesizer::BuildPresetSampleJson(
                      xamlController_.Dom(), cachedXamlVmBindings_, activeDesignDataPreset_, {}, assetDb_.ProjectRoot())
                : baseJson;
            const std::string mergedJson = XamlDesignDataSynthesizer::MergeOverridesIntoSampleJson(
                seedJson, xamlLiveSampleOverrides_);
            (void)XamlDesignDataSynthesizer::SaveSampleDataJson(
                assetDb_.ProjectRoot(), docStem, mergedJson, nullptr, nullptr);
        }

        // Fast live artboard preview re-mount without destroying active Inspector scrubber during phase 1 drag!
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        const std::string previewXaml = BuildActiveXamlPreviewMarkup();
        xamlBoundsDirty_ = true;
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "MountLiveXamlPreviewTree",
                {aero::UnifiedValue{aero::StringValue{std::string_view{previewXaml}}}});
        }
        SyncXamlDesignerBoundsAndAdornerToUi();
        if (phase >= 2) {
            SyncGameViewportHudToUi();
            SyncDesignDataPresetToUi();
            if (phase >= 3) {
                SyncXamlContextInspectorToUi(false);
            }
            SyncStatusBarToUi();
        }
        return true;
    });

    reg("xaml_reset_sample_data_overrides", [this](const EditorCommandPayload&) {
        xamlLiveSampleOverrides_.clear();
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_bind_event_handler", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const std::string eventName = payload.propPath.empty() ? std::string("Click") : payload.propPath;
        std::string handlerName = payload.textPayload;
        if (handlerName.empty() && elemId >= 0) {
            std::string baseName = "Element";
            if (const auto xn = xamlController_.Dom().GetAttributeValue(elemId, "x:Name"); xn && !xn->empty()) {
                baseName = std::string(*xn);
            } else if (const auto* el = xamlController_.Dom().GetElement(elemId)) {
                baseName = el->localName.empty() ? el->rawName : el->localName;
            }
            handlerName = "On" + baseName + eventName;
        }
        if (handlerName.empty()) return false;

        if (elemId >= 0 && xamlController_.Dom().GetElement(elemId) != nullptr) {
            const auto cur = xamlController_.Dom().GetAttributeValue(elemId, eventName);
            if (!cur.has_value() || *cur != handlerName) {
                if (xamlController_.Session().SetAttributeFromDesigner(elemId, eventName, handlerName)) {
                    transactionBus_.BreakCoalesceChain();
                }
            }
        }

        const bool linkOnly = payload.GetExtraBool("linkOnly", false);
        if (linkOnly) {
            SyncXamlDesignerToUi(true);
            return true;
        }

        std::filesystem::path rsPath = ResolvePairedXamlCodeBehindPath();
        if (rsPath.empty() && !assetDb_.ProjectRoot().empty()) {
            const std::string stem = activeXamlPath_.empty() ? std::string("HudController") : (ToUtf8GenericStr(activeXamlPath_.stem()) + "Controller");
            const std::string relRs = "scripts/" + stem + ".rs";
            realscript::text::AssetGuid guid{};
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, relRs, "component", &guid, nullptr);
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            if (created) {
                rsPath = assetDb_.ProjectRoot() / U8Path(relRs);
                SyncAssetBrowserToUi();
            }
        }
        if (rsPath.empty()) {
            SyncXamlDesignerToUi(true);
            return false;
        }

        const std::string rsKey = ToUtf8GenericStr(rsPath);
        std::string rsCode;
        if (const auto bit = scriptBuffersByPath_.find(rsKey); bit != scriptBuffersByPath_.end()) {
            rsCode = bit->second;
        } else {
            rsCode = ReadFileUtf8(rsPath);
        }

        const auto gen = XamlDesignDataSynthesizer::EnsureEventHandlerInScript(rsCode, eventName, handlerName);
        if (gen.inserted) {
            scriptBuffersByPath_[rsKey] = gen.updatedCode;
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            (void)WriteFileUtf8(rsPath, gen.updatedCode);
            (void)assetDb_.ScanWorkspace();
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            const auto allSources = GatherProjectScriptsAndGraphs();
            lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
            if (HasExternalRuntimeConnected()) {
                lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
            }
            xamlLanguageService_.IngestProjectScriptsMap(scriptBuffersByPath_);
        }

        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();

        if (companionSplitActive_ && !companionScriptPath_.empty() && companionScriptPath_ == rsPath) {
            activeScriptPath_ = rsPath;
            SyncCompanionScriptSplitToUi(false, {});
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostGotoScriptLine",
                    {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, gen.line1Based))},
                     aero::UnifiedValue{static_cast<std::int64_t>(1)}});
            }
            return true;
        }

        OpenScriptInTab(rsPath, true);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostGotoScriptLine",
                {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, gen.line1Based))},
                 aero::UnifiedValue{static_cast<std::int64_t>(1)}});
        }
        return true;
    });

    // Phase 3: Composition Drill-Down, Live Backdrop, Design Data Presets & Unified Binding/Events
    auto resolveAssetAbsAndKind = [this](std::string_view relOrName, std::filesystem::path& outAbs, DocumentAssetKind& outKind) -> bool {
        if (relOrName.empty()) return false;
        std::string cleaned(relOrName);
        for (char& ch : cleaned) {
            if (ch == '\\') ch = '/';
        }
        while (!cleaned.empty() && cleaned.front() == '/') {
            cleaned.erase(cleaned.begin());
        }
        if (cleaned.empty()) return false;
        const std::filesystem::path cleanedPath = U8Path(cleaned);
        if (const AssetRecord* rec = assetDb_.FindByRelativePath(cleaned)) {
            outAbs = rec->absolutePath;
        } else if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto p1 = (assetDb_.ProjectRoot() / cleanedPath).lexically_normal();
            if (std::filesystem::exists(p1, ec)) {
                outAbs = p1;
            } else if (!activeXamlPath_.empty()) {
                const auto p2 = (activeXamlPath_.parent_path() / cleanedPath).lexically_normal();
                if (std::filesystem::exists(p2, ec)) outAbs = p2;
            } else if (!activeScenePath_.empty()) {
                const auto p3 = (activeScenePath_.parent_path() / cleanedPath).lexically_normal();
                if (std::filesystem::exists(p3, ec)) outAbs = p3;
            }
            if (outAbs.empty()) {
                const auto pUi = (assetDb_.ProjectRoot() / "ui" / cleanedPath).lexically_normal();
                const auto pAnim = (assetDb_.ProjectRoot() / "animations" / cleanedPath).lexically_normal();
                if (std::filesystem::exists(pUi, ec)) outAbs = pUi;
                else if (std::filesystem::exists(pAnim, ec)) outAbs = pAnim;
            }
        }
        if (outAbs.empty()) return false;
        std::string ext = ToUtf8GenericStr(outAbs.extension());
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext == ".xaml") outKind = DocumentAssetKind::Xaml;
        else if (ext == ".anim2d" || ext == ".amob" || ext == ".riv") outKind = DocumentAssetKind::Motion;
        else if (ext == ".ascene" || ext == ".aprefab") outKind = DocumentAssetKind::Scene;
        else if (ext == ".aseq") outKind = DocumentAssetKind::Sequencer;
        else if (ext == ".agraph") outKind = DocumentAssetKind::Graph;
        else if (ext == ".rs" || ext == ".cs") outKind = DocumentAssetKind::Script;
        else return false;
        return true;
    };

    auto handleDrillDown = [this, resolvePayloadXamlElemId, resolveAssetAbsAndKind](const EditorCommandPayload& payload) -> bool {
        std::string reqPath = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (reqPath.empty()) reqPath = payload.GetExtraString("assetPath");
        if (reqPath.empty()) reqPath = payload.GetExtraString("path");
        std::filesystem::path targetAbs;
        DocumentAssetKind targetKind = DocumentAssetKind::Xaml;
        std::uint64_t hostEntId = payload.entityId;
        std::int32_t hostElemId = static_cast<std::int32_t>(payload.GetExtraInt("elementId", -1));

        if (!reqPath.empty()) {
            if (resolveAssetAbsAndKind(reqPath, targetAbs, targetKind)) {
                if (hostEntId == 0u && activeEditorMode_ == EditorContextMode::Scene) hostEntId = selectedEntityId_;
                if (hostElemId < 0 && activeEditorMode_ == EditorContextMode::Xaml) hostElemId = xamlController_.SelectedElementId();
                return PushDrillDown(targetAbs, targetKind, hostEntId, hostElemId);
            }
            AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down target not found: " + reqPath);
            return false;
        }

        if (activeEditorMode_ == EditorContextMode::Scene) {
            const std::uint64_t eid = (hostEntId != 0u) ? hostEntId : selectedEntityId_;
            if (eid == 0u) {
                AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: no entity selected in scene");
                return false;
            }
            std::vector<bridge::PropertyCardSchema> cards;
            if (!schemaDoc_.GetNodePropertySchema(eid, cards)) {
                AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: entity has no component schema");
                return false;
            }
            for (const auto& c : cards) {
                if (c.cardId == "UiDocumentMount" || c.cardId == "UIHost" || c.cardId == "WorldUI") {
                    for (const auto& f : c.fields) {
                        if ((f.path == "XamlPath" || f.path == "Source") && resolveAssetAbsAndKind(f.currentValue, targetAbs, targetKind)) {
                            return PushDrillDown(targetAbs, targetKind, eid, -1);
                        }
                    }
                } else if (c.cardId == "Animator2D") {
                    for (const auto& f : c.fields) {
                        if (f.path == "ControllerPath" && resolveAssetAbsAndKind(f.currentValue, targetAbs, targetKind)) {
                            return PushDrillDown(targetAbs, targetKind, eid, -1);
                        }
                    }
                } else if (c.cardId == "MotionScene" || c.cardId == "MotionComponent" || c.cardId == "MotionView" || c.cardId == "MotionActor") {
                    for (const auto& f : c.fields) {
                        if ((f.path == "Source" || f.path == "AssetPath") && resolveAssetAbsAndKind(f.currentValue, targetAbs, targetKind)) {
                            return PushDrillDown(targetAbs, targetKind, eid, -1);
                        }
                    }
                }
            }
            AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: selected entity has no valid UI or Motion target");
            return false;
        }

        if (activeEditorMode_ == EditorContextMode::Xaml) {
            const std::int32_t elId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
            if (elId < 0) {
                AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: no XAML element selected");
                return false;
            }
            if (const auto srcOpt = xamlController_.Dom().GetAttributeValue(elId, "Source"); srcOpt && !srcOpt->empty()) {
                if (resolveAssetAbsAndKind(*srcOpt, targetAbs, targetKind)) {
                    return PushDrillDown(targetAbs, targetKind, 0u, elId);
                }
                AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down target not found: " + std::string(*srcOpt));
                return false;
            }
            AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: selected XAML element has no Source attribute");
            return false;
        }
        AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down is only supported from Scene or XAML editors");
        return false;
    };
    reg("drill_down", handleDrillDown);
    reg("drill_down_asset", handleDrillDown);
    reg("drill_down_entity", handleDrillDown);
    reg("drill_down_xaml_element", handleDrillDown);

    reg("breadcrumb_pop", [this](const EditorCommandPayload&) {
        return PopDrillDown();
    });
    reg("breadcrumb_pop_to", [this](const EditorCommandPayload& payload) {
        std::int64_t idx = payload.GetExtraInt("index", -1);
        if (idx < 0 && !payload.textPayload.empty()) {
            idx = std::strtoll(payload.textPayload.c_str(), nullptr, 10);
        }
        if (idx < 0) return false;
        return PopToBreadcrumb(static_cast<std::size_t>(idx));
    });

    auto handleToggleLiveBackdrop = [this](const EditorCommandPayload& payload) -> bool {
        const bool isMotion = (activeEditorMode_ == EditorContextMode::Motion);
        const bool cur = isMotion ? motionLiveBackdrop_ : xamlLiveBackdropEnabled_;
        bool next = !cur;
        if (payload.extras.count("enabled") > 0u) {
            next = payload.GetExtraBool("enabled", next);
        } else if (payload.extras.count("hasBoolVal") > 0u || payload.boolVal) {
            next = payload.boolVal;
        }
        if (isMotion) {
            motionLiveBackdrop_ = next;
            if (next && lastSceneTearOffRgba_.empty() && !activeScenePath_.empty()) {
                RenderSceneViewportAndPublishTexture();
            }
            SyncMotionStageToUi();
            (void)RenderMotionViewportAndPublishTexture();
        } else {
            xamlLiveBackdropEnabled_ = next;
            RenderSceneViewportAndPublishTexture();
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{next}});
        }
        SyncBreadcrumbsToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("toggle_live_backdrop", handleToggleLiveBackdrop);
    reg("xaml_toggle_live_backdrop", handleToggleLiveBackdrop);
    reg("xaml_toggle_3d_backdrop", handleToggleLiveBackdrop);

    reg("set_design_data_preset", [this](const EditorCommandPayload& payload) {
        const std::string raw = !payload.GetExtraString("preset").empty()
            ? payload.GetExtraString("preset")
            : payload.textPayload;
        if (raw.empty()) return false;
        activeDesignDataPreset_ = XamlDesignDataSynthesizer::NormalizeDesignDataPresetName(raw);
        xamlSampleDataEnabled_ = true;
        xamlLiveSampleOverrides_.clear();
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            ApplyMotionDesignDataPreset(activeDesignDataPreset_);
            SyncMotionStateMachineToUi();
            SyncMotionNodeInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
        } else if (activeEditorMode_ == EditorContextMode::Xaml) {
            if (!assetDb_.ProjectRoot().empty()) {
                bool invalidDiskJson = false;
                const std::string baseSampleJson = !activeXamlPath_.empty()
                    ? XamlDesignDataSynthesizer::LoadSampleDataJson(assetDb_.ProjectRoot(), ToUtf8GenericStr(activeXamlPath_.stem()))
                    : std::string{};
                (void)XamlDesignDataSynthesizer::BuildPresetSampleJson(
                    xamlController_.Dom(),
                    cachedXamlVmBindings_,
                    activeDesignDataPreset_,
                    baseSampleJson,
                    assetDb_.ProjectRoot(),
                    &invalidDiskJson);
                if (invalidDiskJson) {
                    AppendConsoleLog(
                        ConsoleSeverity::Warn,
                        "DesignData",
                        "Invalid JSON in sampledata/" + activeDesignDataPreset_ + ".json; using synthesized preset fallback");
                }
            }
            xamlBoundsDirty_ = true;
            SyncXamlDesignerToUi(false);
            UpdateUiPreviewRunnerContext();
            SyncGameViewportHudToUi();
        }
        SyncDesignDataPresetToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("entity_bind_ui_prop", [this](const EditorCommandPayload& payload) {
        const std::uint64_t eid = (payload.entityId != 0u) ? payload.entityId : selectedEntityId_;
        if (eid == 0u) return false;
        const std::string fieldPath = payload.propPath.empty() ? std::string("DataContext") : payload.propPath;
        std::string bindExpr = payload.textPayload;
        if (bindExpr.empty()) return false;
        if (bindExpr.front() != '{') {
            bindExpr = XamlDesignDataSynthesizer::FormatBindingMarkup(bindExpr);
        }
        if (!schemaDoc_.ApplyPropertyMutation(eid, "UiDocumentMount", fieldPath, bindExpr)) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("entity_bind_ui_event", [this](const EditorCommandPayload& payload) {
        const std::uint64_t eid = (payload.entityId != 0u) ? payload.entityId : selectedEntityId_;
        if (eid == 0u) return false;
        const std::string evName = payload.propPath.empty() ? std::string("OnInteract") : payload.propPath;
        std::string handlerName = payload.textPayload;
        if (handlerName.empty()) {
            const auto* tn = schemaDoc_.FindTreeNode(eid);
            handlerName = "On" + (tn && !tn->name.empty() ? tn->name : std::string("UiHost")) + evName;
        }
        (void)schemaDoc_.ApplyPropertyMutation(eid, "UiDocumentMount", "EventCallback", handlerName);
        transactionBus_.BreakCoalesceChain();

        std::filesystem::path rsPath = ResolveCompanionScriptForActiveDocument();
        if (!rsPath.empty()) {
            const std::string rsKey = ToUtf8GenericStr(rsPath);
            std::string rsCode = scriptBuffersByPath_.count(rsKey) ? scriptBuffersByPath_[rsKey] : ReadFileUtf8(rsPath);
            const auto gen = XamlDesignDataSynthesizer::EnsureEventHandlerInScript(rsCode, evName, handlerName);
            if (gen.inserted) {
                scriptBuffersByPath_[rsKey] = gen.updatedCode;
                (void)WriteFileUtf8(rsPath, gen.updatedCode);
                lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(GatherProjectScriptsAndGraphs());
            }
            companionSplitActive_ = true;
            companionScriptPath_ = rsPath;
            activeScriptPath_ = rsPath;
            SyncCompanionScriptSplitToUi(false, {});
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostGotoScriptLine",
                    {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, gen.line1Based))},
                     aero::UnifiedValue{static_cast<std::int64_t>(1)}});
            }
        }
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    });

    auto handleMotionBindInput = [this](const EditorCommandPayload& payload) -> bool {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t inIdx = payload.GetExtraInt("inputIndex", -1);
        if (inIdx < 0) return false;
        std::string bindExpr = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("path");
        if (bindExpr.empty()) return false;
        if (bindExpr.front() != '{') {
            bindExpr = "{Bind " + bindExpr + "}";
        }
        const std::string motionKeyBase = activeMotionPath_.empty()
            ? std::string("motion")
            : RelativeProjectPath(activeMotionPath_);
        motionInputBindings_[motionKeyBase + "#" + std::to_string(inIdx)] = bindExpr;
        SyncMotionNodeInspectorToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("motion_bind_input", handleMotionBindInput);
    reg("motion_set_input_binding", handleMotionBindInput);

    reg("motion_bind_event", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string evName = payload.propPath.empty() ? std::string("MotionEvent") : payload.propPath;
        std::string handlerName = payload.textPayload;
        if (handlerName.empty()) {
            const std::string stem = activeMotionPath_.empty() ? std::string("Motion") : ToUtf8GenericStr(activeMotionPath_.stem());
            handlerName = "On" + stem + evName;
        }
        const std::string motionKeyBase = activeMotionPath_.empty()
            ? std::string("motion")
            : RelativeProjectPath(activeMotionPath_);
        motionEventBindings_[motionKeyBase + "#" + evName] = handlerName;

        std::filesystem::path rsPath = ResolveCompanionScriptForActiveDocument();
        if (!rsPath.empty()) {
            const std::string rsKey = ToUtf8GenericStr(rsPath);
            std::string rsCode = scriptBuffersByPath_.count(rsKey) ? scriptBuffersByPath_[rsKey] : ReadFileUtf8(rsPath);
            const auto gen = XamlDesignDataSynthesizer::EnsureEventHandlerInScript(rsCode, evName, handlerName);
            if (gen.inserted) {
                scriptBuffersByPath_[rsKey] = gen.updatedCode;
                (void)WriteFileUtf8(rsPath, gen.updatedCode);
                lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(GatherProjectScriptsAndGraphs());
            }
            companionSplitActive_ = true;
            companionScriptPath_ = rsPath;
            activeScriptPath_ = rsPath;
            SyncCompanionScriptSplitToUi(false, {});
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostGotoScriptLine",
                    {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, gen.line1Based))},
                     aero::UnifiedValue{static_cast<std::int64_t>(1)}});
            }
        }
        SyncMotionNodeInspectorToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_code_complete", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        const std::string xamlText = !payload.xamlPayload.empty()
            ? payload.xamlPayload
            : (!payload.textPayload.empty() ? payload.textPayload : xamlController_.SourceText());
        const std::size_t line0 = static_cast<std::size_t>(std::max(0, payload.codeLine));
        const std::size_t col0 = static_cast<std::size_t>(std::max(0, payload.codeCol));

        const auto resKeys = xamlTemplateService_.ResourceIndex().AllKeys();
        std::vector<std::string> bindPaths;
        if (!assetDb_.ProjectRoot().empty()) {
            for (const auto& cand : XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
                     assetDb_.ProjectRoot(), scriptBuffersByPath_)) {
                bindPaths.push_back(cand.memberName);
            }
        }
        const auto items = xamlLanguageService_.CompleteXamlAt(xamlText, line0, col0, resKeys, bindPaths);
        (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginXamlCompletions");
        std::set<std::string> seen;
        std::size_t count = 0u;
        for (const auto& it : items) {
            const std::string& token = !it.insertText.empty() ? it.insertText : it.label;
            if (!token.empty() && seen.insert(token).second) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddXamlCompletion",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{token}}}});
                if (++count >= 32u) break;
            }
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlCompletions");
        return count > 0u;
    });

    reg("xaml_code_hover", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        const std::string& xamlText = !payload.xamlPayload.empty()
            ? payload.xamlPayload
            : (!payload.textPayload.empty() ? payload.textPayload : xamlController_.SourceText());
        const std::size_t line0 = static_cast<std::size_t>(std::max(0, payload.codeLine));
        const std::size_t col0 = static_cast<std::size_t>(std::max(0, payload.codeCol));
        const auto hov = xamlLanguageService_.HoverXamlAt(
            xamlText, line0, col0, xamlTemplateService_.ResourceIndex());
        std::string hoverLine;
        if (hov.has_value() && !hov->title.empty()) {
            hoverLine = hov->title;
            if (!hov->detail.empty()) hoverLine += " — " + FlattenSingleLine(hov->detail);
        }
        if (hoverLine == lastXamlCodeHoverText_) {
            return false;
        }
        lastXamlCodeHoverText_ = hoverLine;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlCodeHoverText",
            {aero::UnifiedValue{aero::StringValue{std::string_view{hoverLine}}}});
        return true;
    });

    reg("xaml_code_format", [this](const EditorCommandPayload& payload) {
        const std::string xamlText = !payload.xamlPayload.empty()
            ? payload.xamlPayload
            : (!payload.textPayload.empty() ? payload.textPayload : xamlController_.SourceText());
        if (xamlText.empty()) return false;
        const std::string formatted = xamlLanguageService_.FormatXamlDocument(xamlText, 4, 4);
        if (formatted.empty() || formatted == xamlController_.SourceText()) {
            return true;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(formatted, "Format XAML Document")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "XAML", "Formatted XAML document");
            return true;
        }
        return false;
    });

    reg("xaml_goto_definition", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        const std::string xamlText = !payload.xamlPayload.empty()
            ? payload.xamlPayload
            : (!payload.textPayload.empty() ? payload.textPayload : xamlController_.SourceText());
        const std::size_t line0 = static_cast<std::size_t>(std::max(0, payload.codeLine));
        const std::size_t col0 = static_cast<std::size_t>(std::max(0, payload.codeCol));

        std::vector<XamlScriptSourceRef> projScripts;
        for (const auto& rec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
            const std::string key = ToUtf8GenericStr(rec.absolutePath);
            std::string code;
            if (const auto bit = scriptBuffersByPath_.find(key); bit != scriptBuffersByPath_.end()) {
                code = bit->second;
            } else {
                code = ReadFileUtf8(rec.absolutePath);
            }
            projScripts.push_back(XamlScriptSourceRef{key, std::move(code)});
        }

        const auto loc = xamlLanguageService_.LocateDefinition(
            xamlText,
            line0,
            col0,
            xamlTemplateService_.ResourceIndex(),
            projScripts,
            ToUtf8GenericStr(activeXamlPath_));
        if (!loc.has_value()) {
            return false;
        }

        const std::filesystem::path targetPath = U8Path(loc->filePath);
        std::string ext = ToUtf8GenericStr(targetPath.extension());
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext == ".rs" || ext == ".cs") {
            OpenScriptInTab(targetPath, true);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostGotoScriptLine",
                {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, loc->line1Based))},
                 aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, loc->col1Based))}});
            return true;
        }

        std::error_code ec;
        if (!targetPath.empty() && std::filesystem::exists(targetPath, ec) &&
            (activeXamlPath_.empty() || !std::filesystem::equivalent(targetPath, activeXamlPath_, ec))) {
            OpenXamlInTab(targetPath, true);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostGotoXamlLine",
            {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, loc->line1Based))},
             aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, loc->col1Based))}});
        return true;
    });
    reg("code_goto_line", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        const int line1 = std::max(1, payload.codeLine);
        const int col1 = std::max(1, payload.codeCol);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostGotoScriptLine",
            {aero::UnifiedValue{static_cast<std::int64_t>(line1)},
             aero::UnifiedValue{static_cast<std::int64_t>(col1)}});
        return true;
    });
    reg("center_pane_activated", [this](const EditorCommandPayload& payload) {
        const std::string& pid = payload.textPayload;
        if (pid.empty()) return false;
        if (pid == "document_stage") {
            return true;
        }
        if (pid == "xaml") {
            if (activeEditorMode_ == EditorContextMode::Xaml &&
                !inspectorShowingAsset_ && !inspectorShowingGraphNode_) {
                return false;
            }
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Xaml;
            SyncXamlDesignerToUi(false);
            return true;
        }
        if (pid == "script") {
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Script;
            SyncScriptContextInspectorToUi();
            return true;
        }
        if (pid == "agraph") {
            inspectorShowingAsset_ = false;
            activeEditorMode_ = EditorContextMode::Graph;
            SyncInspectorToUi();
            return true;
        }
        if (pid == "viewport" || pid == "game_viewport") {
            if (inspectorShowingAsset_ && inspectedAssetKind_ != InspectedAssetKind::None) {
                SyncAssetInspectorToUi();
                return true;
            }
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Scene;
            SyncInspectorToUi();
            return true;
        }
        return false;
    });

    // Multi-Window Tear-Off & AOT Export
    reg("toggle_tearoff_code", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        if (!codePaneTornOff_) {
            aero::UnifiedValue bufVal{};
            std::string code;
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, code);
            }
            std::string tearErr;
            if (tearOff_.TearOffCodePane("studio_code_tearoff", "AeroStudio — Code (.rs)", "rs", code, 820u, 580u, &tearErr)) {
                codePaneTornOff_ = true;
                (void)appHost_.InvokeScriptMethod(rootObj, "HostSetTearOffState", {aero::UnifiedValue{true}});
                return true;
            }
            return false;
        }
        std::string latestCode;
        if (tearOff_.RedockWindow("studio_code_tearoff", &latestCode)) {
            codePaneTornOff_ = false;
            if (!latestCode.empty()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetScriptBuffer",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{latestCode}}}});
            }
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetTearOffState", {aero::UnifiedValue{false}});
            return true;
        }
        return false;
    });

    reg("tearoff_pane", [this](const EditorCommandPayload& payload) {
        const std::string paneId = payload.textPayload.empty()
            ? payload.GetExtraString("paneId", "")
            : payload.textPayload;
        return TearOffShellPane(paneId);
    });
    reg("redock_pane", [this](const EditorCommandPayload& payload) {
        const std::string paneId = payload.textPayload.empty()
            ? payload.GetExtraString("paneId", "")
            : payload.textPayload;
        return RedockShellPane(paneId);
    });
    reg("toggle_tearoff_pane", [this](const EditorCommandPayload& payload) {
        std::string paneId = payload.textPayload.empty()
            ? payload.GetExtraString("paneId", "")
            : payload.textPayload;
        if (paneId.empty()) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)ReadHostStringMember(appHost_, rootObj, "_lastInteractedPaneId", paneId);
            }
        }
        if (paneId.empty()) return false;
        return tearOff_.IsPaneTornOff(paneId) ? RedockShellPane(paneId) : TearOffShellPane(paneId);
    });
    reg("redock_all_panes", [this](const EditorCommandPayload&) {
        RedockAllShellPanes();
        return true;
    });
    commandBus_.RegisterPrefixHandler("tearoff_pane:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        return TearOffShellPane(cmdId.substr(std::string_view("tearoff_pane:").size()));
    });
    commandBus_.RegisterPrefixHandler("redock_pane:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        return RedockShellPane(cmdId.substr(std::string_view("redock_pane:").size()));
    });
    commandBus_.RegisterPrefixHandler("toggle_tearoff_pane:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        const std::string_view paneId = cmdId.substr(std::string_view("toggle_tearoff_pane:").size());
        if (paneId.empty()) return false;
        return tearOff_.IsPaneTornOff(paneId) ? RedockShellPane(paneId) : TearOffShellPane(paneId);
    });

    auto resolveBuildEntryGuid = [this]() -> realscript::text::AssetGuid {
        realscript::text::AssetGuid entryGuid = schemaDoc_.Guid();
        if (!entryGuid.valid() && !projectSettings_.startupScenePath.empty()) {
            if (const auto* r = assetDb_.FindByRelativePath(projectSettings_.startupScenePath)) {
                entryGuid = r->guid;
            }
        }
        if (!entryGuid.valid() && !activeXamlPath_.empty() && !assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) {
                if (const auto* r = assetDb_.FindByRelativePath(ToUtf8GenericStr(rel))) entryGuid = r->guid;
            }
        }
        if (!entryGuid.valid() && !projectSettings_.startupXamlPath.empty()) {
            if (const auto* r = assetDb_.FindByRelativePath(projectSettings_.startupXamlPath)) {
                entryGuid = r->guid;
            }
        }
        return entryGuid;
    };

    reg("export_aot", [this, resolveBuildEntryGuid](const EditorCommandPayload&) {
        UpdateMouseCursor(true);
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const std::filesystem::path outDir = assetDb_.ProjectRoot().empty()
            ? (config_.studioRootDir / "build_aot")
            : (assetDb_.ProjectRoot() / "build_aot");
        const realscript::text::AssetGuid entryGuid = resolveBuildEntryGuid();
        lastAotReport_ = packager_.CookAndExportNativeAot(entryGuid, outDir, "AeroShippableApp");
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        UpdateMouseCursor(false);

        const std::string msg = lastAotReport_.succeeded
            ? ("[AOT Cook OK] reachable=" + std::to_string(lastAotReport_.reachableAssetCount) +
               ", prunedAssets=" + std::to_string(lastAotReport_.prunedDeadAssetCount) +
               ", prunedMIR=" + std::to_string(lastAotReport_.prunedMirFunctions) +
               " -> " + ToUtf8GenericStr(outDir))
            : "[AOT Cook Failed]";
        AppendConsoleLog(lastAotReport_.succeeded ? ConsoleSeverity::Info : ConsoleSeverity::Error, "AOT", msg);
        SyncStatusBarToUi();
        return lastAotReport_.succeeded;
    });

    reg("open_build_publish_modal", [this](const EditorCommandPayload&) {
        SyncBuildPublishStateToUi(true);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostOpenBuildPublishModal");
            return true;
        }
        return false;
    });

    reg("close_build_publish_modal", [this](const EditorCommandPayload&) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseBuildPublishModal");
            return true;
        }
        return false;
    });

    reg("execute_build_publish", [this, resolveBuildEntryGuid](const EditorCommandPayload& payload) {
        std::string mode = payload.GetExtraString("mode", "player");
        for (char& ch : mode) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        std::string presetStr = payload.GetExtraString("preset", "release");
        for (char& ch : presetStr) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

        AotExportPreset preset = AotExportPreset::ReleaseAot;
        if (presetStr == "debug") preset = AotExportPreset::Debug;
        else if (presetStr == "profile") preset = AotExportPreset::Profile;

        std::string outDirRaw = payload.GetExtraString("outDir");
        if (outDirRaw.empty()) outDirRaw = !payload.assetPath.empty() ? payload.assetPath : "build_export";

        std::string defaultExe = projectSettings_.projectName.empty() ? "AeroGame" : projectSettings_.projectName;
        for (char& ch : defaultExe) {
            if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-')) ch = '_';
        }
        if (defaultExe.empty()) defaultExe = "AeroGame";
        std::string exeNameRaw = payload.GetExtraString("exeName", defaultExe + ".exe");
        std::string exeStem = ToUtf8GenericStr(U8Path(exeNameRaw).stem());
        if (exeStem.empty()) exeStem = defaultExe;

        const bool singleFile = payload.GetExtraBool("singleFile", false);
        const bool buildExe = payload.GetExtraBool("buildExe", false);

        const std::filesystem::path baseRoot = assetDb_.ProjectRoot().empty()
            ? config_.studioRootDir
            : assetDb_.ProjectRoot();
        std::filesystem::path outDirAbs = U8Path(outDirRaw);
        if (!outDirAbs.is_absolute()) {
            outDirAbs = (baseRoot / outDirAbs).lexically_normal();
        }

        UpdateMouseCursor(true);
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();

        const realscript::text::AssetGuid entryGuid = resolveBuildEntryGuid();
        bool ok = false;
        std::string summaryText;

        if (mode == "aot") {
            lastAotReport_ = packager_.CookAndExportNativeAot(entryGuid, outDirAbs, exeStem, preset);
            ok = lastAotReport_.succeeded;
            lastBuildOutputDir_ = outDirAbs;
            lastBuiltExePath_.clear();

            if (ok && buildExe) {
                ShipBuildOptions shipOpts{};
                shipOpts.aeroStudioSourceDir = config_.studioRootDir;
                shipOpts.buildConfig = (preset == AotExportPreset::Debug) ? "Debug" : "Release";
                shipOpts.runSmokeAfterBuild = true;
                shipOpts.smokeFrames = 2;
                const auto shipRep = ProjectAotPackager::BuildShippableExecutable(outDirAbs, shipOpts);
                ok = shipRep.buildSucceeded;
                lastBuiltExePath_ = shipRep.executablePath;
                if (ok) {
                    summaryText = "[Native AOT Built] " + std::to_string(lastAotReport_.reachableAssetCount) +
                                  " assets, " + std::to_string(lastAotReport_.prunedMirFunctions) +
                                  " MIR pruned -> " + ToUtf8GenericStr(lastBuiltExePath_.filename());
                } else {
                    summaryText = shipRep.error.empty() ? "[Native AOT CMake Build Failed]" : shipRep.error;
                }
            } else if (ok) {
                summaryText = "[Native AOT Cooked] " + std::to_string(lastAotReport_.reachableAssetCount) +
                              " reachable, " + std::to_string(lastAotReport_.prunedDeadAssetCount) +
                              " pruned, " + std::to_string(lastAotReport_.prunedMirFunctions) +
                              " MIR -> " + ToUtf8GenericStr(outDirAbs);
            } else {
                summaryText = lastAotReport_.diagnostics.empty()
                    ? std::string("[Native AOT Cook Failed]")
                    : lastAotReport_.diagnostics.front();
            }
        } else {
            PrebuiltPlayerExportOptions opts{};
            opts.stdlibDllPath = config_.stdlibDllPath;
            opts.executableName = exeStem;
            opts.singleFileExecutable = singleFile;
            opts.runSmokeAfterExport = false;
            lastPlayerExportReport_ = packager_.ExportPrebuiltPlayerBundle(entryGuid, outDirAbs, opts);
            ok = lastPlayerExportReport_.succeeded;
            lastBuildOutputDir_ = outDirAbs;
            lastBuiltExePath_ = lastPlayerExportReport_.executablePath;
            if (ok) {
                summaryText = std::string(singleFile ? "[Single-File Bundle OK] " : "[Player Bundle OK] ") +
                              std::to_string(lastPlayerExportReport_.pakEntryCount) + " pak entries (" +
                              std::to_string(lastPlayerExportReport_.reachableAssetCount) + " assets) -> " +
                              ToUtf8GenericStr(lastBuiltExePath_.filename());
            } else {
                summaryText = lastPlayerExportReport_.diagnostics.empty()
                    ? std::string("[Player Bundle Export Failed]")
                    : lastPlayerExportReport_.diagnostics.front();
            }
        }

        if (wasWatching) assetDb_.StartBackgroundWatcher();
        UpdateMouseCursor(false);

        AppendConsoleLog(ok ? ConsoleSeverity::Info : ConsoleSeverity::Error, "BuildPublish", summaryText);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            const std::string outDirStr = ToUtf8GenericStr(lastBuildOutputDir_);
            const std::string exePathStr = ToUtf8GenericStr(lastBuiltExePath_);
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostSetBuildPublishResult",
                {aero::UnifiedValue{ok},
                 aero::UnifiedValue{aero::StringValue{std::string_view{summaryText}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{outDirStr}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{exePathStr}}}});
        }
        SyncStatusBarToUi();
        return ok;
    });

    reg("open_build_output_dir", [this](const EditorCommandPayload& payload) {
        std::string reqDir = payload.GetExtraString("outDir", payload.assetPath);
        std::filesystem::path dirAbs = reqDir.empty() ? lastBuildOutputDir_ : U8Path(reqDir);
        if (!dirAbs.empty() && !dirAbs.is_absolute()) {
            const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
            dirAbs = (base / dirAbs).lexically_normal();
        }
        std::error_code ec;
        if (dirAbs.empty() || !std::filesystem::exists(dirAbs, ec)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "BuildPublish", "Build output directory does not exist yet.");
            return false;
        }
        if (config_.headless) {
            AppendConsoleLog(ConsoleSeverity::Info, "BuildPublish", "Verified build output folder (headless): " + ToUtf8GenericStr(dirAbs));
            return true;
        }
#ifdef _WIN32
        std::wstring cmdW = L"explorer.exe \"" + dirAbs.wstring() + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, cmdW.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return true;
        }
        return false;
#else
        return true;
#endif
    });

    reg("launch_built_game", [this](const EditorCommandPayload& payload) {
        std::string reqExe = payload.GetExtraString("exePath", payload.assetPath);
        std::filesystem::path exeAbs = reqExe.empty() ? lastBuiltExePath_ : U8Path(reqExe);
        if (!exeAbs.empty() && !exeAbs.is_absolute()) {
            const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
            exeAbs = (base / exeAbs).lexically_normal();
        }
        std::error_code ec;
        if (exeAbs.empty() || !std::filesystem::exists(exeAbs, ec) || !std::filesystem::is_regular_file(exeAbs, ec)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "BuildPublish", "Built executable not found: " + ToUtf8GenericStr(exeAbs));
            return false;
        }
        if (config_.headless) {
            AppendConsoleLog(ConsoleSeverity::Info, "BuildPublish", "Verified built executable (headless): " + ToUtf8GenericStr(exeAbs));
            return true;
        }
#ifdef _WIN32
        std::wstring cmdW = L"\"" + exeAbs.wstring() + L"\" --windowed";
        const std::wstring cwdW = exeAbs.parent_path().wstring();
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(
                nullptr,
                cmdW.data(),
                nullptr,
                nullptr,
                FALSE,
                0,
                nullptr,
                cwdW.empty() ? nullptr : cwdW.c_str(),
                &si,
                &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            AppendConsoleLog(ConsoleSeverity::Info, "BuildPublish", "Launched built game: " + ToUtf8GenericStr(exeAbs.filename()));
            return true;
        }
        return false;
#else
        return true;
#endif
    });

    // Cross-Panel Drag & Drop (EditorDragDropService)
    auto parsePayloadKind = [](std::string_view s) -> DragPayloadKind {
        if (s == "entity" || s == "Entity") return DragPayloadKind::Entity;
        if (s == "asset" || s == "Asset") return DragPayloadKind::Asset;
        if (s == "component" || s == "Component") return DragPayloadKind::Component;
        if (s == "dock_tab" || s == "DockTab") return DragPayloadKind::DockTab;
        if (s == "graph_node" || s == "GraphNode") return DragPayloadKind::GraphNode;
        if (s == "xaml_control" || s == "XamlControl") return DragPayloadKind::XamlControl;
        return DragPayloadKind::None;
    };
    auto parseTargetKind = [](std::string_view s) -> DragDropTargetKind {
        if (s == "outliner_entity" || s == "OutlinerEntity") return DragDropTargetKind::OutlinerEntity;
        if (s == "outliner_root" || s == "OutlinerRoot") return DragDropTargetKind::OutlinerRoot;
        if (s == "viewport" || s == "Viewport") return DragDropTargetKind::Viewport;
        if (s == "inspector" || s == "Inspector") return DragDropTargetKind::Inspector;
        if (s == "content_folder" || s == "ContentDrawerFolder") return DragDropTargetKind::ContentDrawerFolder;
        if (s == "dock_zone" || s == "DockZone") return DragDropTargetKind::DockZone;
        if (s == "graph_canvas" || s == "GraphCanvas") return DragDropTargetKind::GraphCanvas;
        if (s == "xaml_canvas" || s == "XamlCanvas") return DragDropTargetKind::XamlCanvas;
        return DragDropTargetKind::Unknown;
    };
    auto pushDragFeedback = [this](bool allowed, const std::string& reason) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDragDropFeedback",
                {aero::UnifiedValue{allowed},
                 aero::UnifiedValue{aero::StringValue{std::string_view{reason}}}});
        }
    };

    reg("dnd_begin", [this, parsePayloadKind, pushDragFeedback](const EditorCommandPayload& payload) {
        DragPayload dp{};
        dp.kind = parsePayloadKind(payload.GetExtraString("kind"));
        if (dp.kind == DragPayloadKind::None) {
            if (!payload.entityIds.empty() || payload.entityId != 0u) dp.kind = DragPayloadKind::Entity;
            else if (!payload.assetPath.empty()) dp.kind = DragPayloadKind::Asset;
        }
        dp.sourcePane = payload.GetExtraString("sourcePane");
        if (!payload.entityIds.empty()) {
            dp.entityIds = payload.entityIds;
        } else if (payload.entityId != 0u) {
            dp.entityIds.push_back(payload.entityId);
        }
        std::string hashSliceFromPath;
        if (!payload.assetPath.empty()) {
            std::string rawAssetStr = payload.assetPath;
            const std::size_t hashPos = rawAssetStr.find('#');
            if (hashPos != std::string::npos) {
                hashSliceFromPath = rawAssetStr.substr(hashPos + 1u);
                rawAssetStr = rawAssetStr.substr(0u, hashPos);
            }
            const std::filesystem::path rawP(rawAssetStr);
            if (rawP.is_absolute()) {
                dp.assetPaths.push_back(ToUtf8GenericStr(rawP));
            } else if (!rawAssetStr.empty()) {
                dp.assetPaths.push_back(realscript::text::AssetGuid::normalizeAssetPath(rawAssetStr));
            }
            if (!rawAssetStr.empty()) {
                if (const auto* rec = assetDb_.FindByRelativePath(rawAssetStr)) {
                    dp.assetGuids.push_back(rec->guid.toString());
                }
            }
        }
        const std::string extraPaths = payload.GetExtraString("assetPaths");
        if (!extraPaths.empty()) {
            std::size_t pos = 0;
            while (pos < extraPaths.size()) {
                const std::size_t sep = extraPaths.find('|', pos);
                const std::string item = extraPaths.substr(pos, sep == std::string::npos ? std::string::npos : sep - pos);
                if (!item.empty()) {
                    const std::string norm = realscript::text::AssetGuid::normalizeAssetPath(item);
                    if (std::find(dp.assetPaths.begin(), dp.assetPaths.end(), norm) == dp.assetPaths.end()) {
                        dp.assetPaths.push_back(norm);
                        if (const auto* rec = assetDb_.FindByRelativePath(norm)) {
                            dp.assetGuids.push_back(rec->guid.toString());
                        }
                    }
                }
                if (sep == std::string::npos) break;
                pos = sep + 1u;
            }
        }
        dp.assetKind = EditorDragDropService::NormalizeAssetKind(payload.GetExtraString("assetKind"));
        if (dp.assetKind.empty() && !hashSliceFromPath.empty()) {
            dp.assetKind = "SpriteSlice";
        }
        if (dp.assetKind.empty() && !dp.assetPaths.empty()) {
            if (const auto* rec = assetDb_.FindByRelativePath(dp.assetPaths.front())) {
                switch (rec->kind) {
                    case AssetKind::Scene: {
                        std::string lowRel = rec->relativePath;
                        for (char& ch : lowRel) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                        dp.assetKind = (lowRel.find("prefab") != std::string::npos) ? "Prefab" : "Scene";
                        break;
                    }
                    case AssetKind::MeshGltf: dp.assetKind = "Gltf"; break;
                    case AssetKind::Material: dp.assetKind = "Material"; break;
                    case AssetKind::TileSet: dp.assetKind = "TileSet"; break;
                    case AssetKind::RealScript: dp.assetKind = "Script"; break;
                    case AssetKind::Texture: dp.assetKind = "Texture"; break;
                    case AssetKind::Audio: dp.assetKind = "Audio"; break;
                    case AssetKind::Sequencer: dp.assetKind = "Sequencer"; break;
                    case AssetKind::Motion: dp.assetKind = "Motion"; break;
                    case AssetKind::Xaml: dp.assetKind = "XAML"; break;
                    default: break;
                }
            } else {
                std::string ext = ToUtf8GenericStr(U8Path(dp.assetPaths.front()).extension());
                for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (ext == ".riv" || ext == ".amob") {
                    dp.assetKind = "Motion";
                } else if (ext == ".xaml") {
                    dp.assetKind = "XAML";
                } else if (ext == ".glb" || ext == ".gltf") {
                    dp.assetKind = "Gltf";
                } else if (ext == ".wav" || ext == ".ogg") {
                    dp.assetKind = "Audio";
                } else if (ext == ".aseq") {
                    dp.assetKind = "Sequencer";
                }
            }
        }
        dp.identifier = payload.GetExtraString("sliceName");
        if (dp.identifier.empty()) dp.identifier = payload.componentName;
        if (dp.identifier.empty()) dp.identifier = payload.GetExtraString("identifier");
        if (dp.identifier.empty()) dp.identifier = hashSliceFromPath;
        if (dp.identifier.empty()) dp.identifier = payload.textPayload;
        if (dp.identifier.empty()) dp.identifier = payload.graphNodeKind;
        dp.label = !payload.textPayload.empty() ? payload.textPayload : dp.identifier;
        const bool ok = dragDrop_.BeginDrag(std::move(dp));
        pushDragFeedback(false, ok ? std::string() : std::string("Invalid drag payload"));
        return ok;
    });

    reg("dnd_update", [this, parseTargetKind, pushDragFeedback](const EditorCommandPayload& payload) {
        if (payload.GetExtraBool("hasPointer", false) || payload.pointerX != 0.0f || payload.pointerY != 0.0f) {
            lastDragNormX_ = std::clamp(payload.pointerX, 0.0f, 1.0f);
            lastDragNormY_ = std::clamp(payload.pointerY, 0.0f, 1.0f);
        }
        const DragDropTargetKind targetKind = parseTargetKind(payload.GetExtraString("targetKind"));
        const std::string targetPane = payload.GetExtraString("targetPane");
        const std::uint64_t targetEnt = payload.entityId != 0u ? payload.entityId : payload.parentEntityId;
        std::string targetPath = payload.propPath;
        if (targetPath.empty()) targetPath = payload.assetPath;
        if (targetPath.empty()) targetPath = payload.textPayload;
        const bool allowed = dragDrop_.UpdateTarget(targetKind, targetPane, targetEnt, std::move(targetPath));
        pushDragFeedback(allowed, dragDrop_.State().rejectReason);
        return allowed;
    });

    reg("dnd_cancel", [this, pushDragFeedback](const EditorCommandPayload&) {
        const bool wasEntityDrag = dragDrop_.State().payload.kind == DragPayloadKind::Entity;
        dragDrop_.CancelDrag();
        pushDragFeedback(false, "");
        if (wasEntityDrag) {
            SyncOutlinerToUi();
        }
        return true;
    });

    reg("dnd_commit", [this, parseTargetKind, pushDragFeedback](const EditorCommandPayload& payload) {
        const std::string tkStr = payload.GetExtraString("targetKind");
        if (!tkStr.empty() && dragDrop_.IsActive()) {
            if (payload.GetExtraBool("hasPointer", false) || payload.pointerX != 0.0f || payload.pointerY != 0.0f) {
                lastDragNormX_ = std::clamp(payload.pointerX, 0.0f, 1.0f);
                lastDragNormY_ = std::clamp(payload.pointerY, 0.0f, 1.0f);
            }
            const DragDropTargetKind tk = parseTargetKind(tkStr);
            const std::string tp = payload.GetExtraString("targetPane");
            const std::uint64_t te = payload.entityId != 0u ? payload.entityId : payload.parentEntityId;
            std::string tpath = payload.propPath;
            if (tpath.empty()) tpath = payload.assetPath;
            if (tpath.empty()) tpath = payload.textPayload;
            (void)dragDrop_.UpdateTarget(tk, tp, te, std::move(tpath));
        }

        DragPayload committed{};
        DragSessionState finalState{};
        if (!dragDrop_.CommitDrop(&committed, &finalState)) {
            const std::string reason = dragDrop_.State().rejectReason;
            dragDrop_.CancelDrag();
            pushDragFeedback(false, "");
            if (!reason.empty()) {
                AppendConsoleLog(ConsoleSeverity::Warn, "DragDrop", reason);
            }
            return false;
        }
        pushDragFeedback(false, "");

        bool ok = false;
        const float dropNormX = (payload.GetExtraBool("hasPointer", false) || payload.pointerX != 0.0f || payload.pointerY != 0.0f)
            ? std::clamp(payload.pointerX, 0.0f, 1.0f)
            : lastDragNormX_;
        const float dropNormY = (payload.GetExtraBool("hasPointer", false) || payload.pointerX != 0.0f || payload.pointerY != 0.0f)
            ? std::clamp(payload.pointerY, 0.0f, 1.0f)
            : lastDragNormY_;

        auto formatVec3Csv = [](const StudioVec3& v) {
            char buf[96]{};
            std::snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f", v.x, v.y, v.z);
            return std::string(buf);
        };

        auto applyTargetPropMutation = [this](std::uint64_t nodeId,
                                              std::string_view fullPath,
                                              std::string_view val,
                                              std::string_view mergeKey) -> bool {
            if (nodeId == 0u || fullPath.empty()) return false;
            const std::size_t slash = fullPath.find('/');
            const std::string cardId = (slash == std::string::npos) ? "Transform" : std::string(fullPath.substr(0u, slash));
            const std::string propName = (slash == std::string::npos) ? std::string(fullPath) : std::string(fullPath.substr(slash + 1u));
            if (schemaDoc_.FindTreeNode(nodeId) == nullptr) return false;
            (void)schemaDoc_.AddComponentCard(nodeId, cardId);
            return schemaDoc_.ApplyPropertyMutation(nodeId, cardId, propName, val, mergeKey);
        };

        auto nodeHasCard = [this](std::uint64_t nodeId, std::string_view cardId) -> bool {
            const auto* tn = schemaDoc_.FindTreeNode(nodeId);
            if (!tn) return false;
            return std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), cardId) != tn->attachedCardIds.end();
        };

        const bool is2DMode = cameraOrtho2D_ || projectSettings_.defaultRenderMode == "2D";

        auto spawnAssetEntity = [&](const std::string& rawAssetPath,
                                    const std::string& assetKindRaw,
                                    std::uint64_t parentId,
                                    const StudioVec3& worldPos) -> bool {
            std::string assetPath = rawAssetPath;
            std::string sliceFromHash;
            if (const std::size_t hp = assetPath.find('#'); hp != std::string::npos) {
                sliceFromHash = assetPath.substr(hp + 1u);
                assetPath = assetPath.substr(0u, hp);
            }
            std::string normKind = EditorDragDropService::NormalizeAssetKind(assetKindRaw);
            if (normKind.empty() && !sliceFromHash.empty()) normKind = "SpriteSlice";
            const AssetRecord* rec = assetPath.empty() ? nullptr : assetDb_.FindByRelativePath(assetPath);
            std::string scriptType;
            std::string sliceName;
            if (normKind == "SpriteSlice") {
                sliceName = payload.GetExtraString("sliceName");
                if (sliceName.empty()) sliceName = committed.identifier;
                if (sliceName.empty()) sliceName = sliceFromHash;
                if (sliceName.empty()) sliceName = committed.label;
                if (sliceName.empty()) return false;
            } else if (normKind == "Prefab" || normKind == "Scene") {
                if (!rec || rec->kind != AssetKind::Scene) return false;
            } else if (normKind == "Script") {
                scriptType = ResolveScriptTypeForAssetPath(assetPath);
                if (scriptType.empty()) return false;
            } else if (normKind != "Gltf" && normKind != "Texture" && normKind != "Sprite" &&
                       normKind != "Motion" && normKind != "XAML" && normKind != "Audio" &&
                       normKind != "Sequencer") {
                return false;
            }

            std::string stem = (normKind == "SpriteSlice" && !sliceName.empty())
                ? sliceName
                : ToUtf8GenericStr(U8Path(assetPath).stem());
            if (stem.empty()) stem = "Node";
            const std::string name = stem + "_" + std::to_string(schemaDoc_.NodeCount() + 1u);

            const std::string beforeText = schemaDoc_.SerializeToText();
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
            if (!working.ParseFromText(beforeText, nullptr)) return false;

            const std::uint64_t newId = working.CreateNode(name, parentId);
            if (newId == 0u) return false;
            (void)working.SetPropertyDirectWithoutUndo(newId, "Transform", "Position", formatVec3Csv(worldPos));

            if (normKind == "Prefab" || normKind == "Scene") {
                bool isPrefabAsset = (normKind == "Prefab");
                if (!isPrefabAsset && rec) {
                    std::string lowRel = rec->relativePath;
                    for (char& ch : lowRel) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    isPrefabAsset = (lowRel.find("prefab") != std::string::npos);
                }
                if (rec) {
                    EditorTransactionBus pfTx;
                    bridge::SchemaDocumentModel pfDoc(pfTx, schemaRegistry_);
                    if (pfDoc.LoadFromFile(rec->absolutePath, nullptr) && !pfDoc.Nodes().empty()) {
                        const auto& pfRoot = pfDoc.Nodes().front();
                        for (auto& nr : working.NodesMutable()) {
                            if (nr.meta.nodeId != newId) continue;
                            for (const auto& cid : pfRoot.cardOrder) {
                                if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), cid) == nr.cardOrder.end()) {
                                    nr.cardOrder.push_back(cid);
                                }
                                if (const auto scIt = pfRoot.scriptCardEnabled.find(cid); scIt != pfRoot.scriptCardEnabled.end()) {
                                    nr.scriptCardEnabled[cid] = scIt->second;
                                }
                                if (const auto cit = pfRoot.cardProps.find(cid); cit != pfRoot.cardProps.end()) {
                                    for (const auto& [pk, pv] : cit->second) {
                                        if (cid == "Transform" && pk == "Position") continue;
                                        nr.cardProps[cid][pk] = pv;
                                    }
                                }
                            }
                            nr.meta.attachedCardIds = nr.cardOrder;
                            break;
                        }
                    }
                    for (auto& nr : working.NodesMutable()) {
                        if (nr.meta.nodeId != newId) continue;
                        nr.meta.isPrefabInstance = true;
                        nr.meta.prefabPath = rec->relativePath;
                        nr.meta.prefabGuid = rec->guid;
                        break;
                    }
                }
                (void)working.AddComponentCard(newId, "PrefabInstance");
                if (rec) {
                    (void)working.SetPropertyDirectWithoutUndo(newId, "PrefabInstance", "PrefabPath", rec->relativePath);
                }
                for (auto& nr : working.NodesMutable()) {
                    if (nr.meta.nodeId == newId) {
                        nr.prefabOverriddenKeys.clear();
                        break;
                    }
                }
            } else if (normKind == "SpriteSlice") {
                const std::string texRel = rec ? rec->relativePath : assetPath;
                float sizeW = 1.0f;
                float sizeH = 1.0f;
                bool pixelSnap = true;
                if (!texRel.empty()) {
                    std::filesystem::path impPath;
                    if (rec) {
                        impPath = rec->absolutePath;
                    } else if (!assetDb_.ProjectRoot().empty()) {
                        impPath = assetDb_.ProjectRoot() / U8Path(texRel);
                    }
                    if (!impPath.empty()) {
                        impPath += ".import";
                        TextureImportSettings imp{};
                        if (SpriteSheetSlicer::LoadTextureImportSidecar(impPath, imp, nullptr)) {
                            const float ppu = (imp.pixelsPerUnit > 0.0f && std::isfinite(imp.pixelsPerUnit))
                                ? imp.pixelsPerUnit : 100.0f;
                            pixelSnap = (imp.filter == "nearest" || imp.filter == "Nearest");
                            for (const auto& sl : imp.slices) {
                                if (sl.name == sliceName && sl.pxW > 0 && sl.pxH > 0) {
                                    sizeW = static_cast<float>(sl.pxW) / ppu;
                                    sizeH = static_cast<float>(sl.pxH) / ppu;
                                    break;
                                }
                            }
                        }
                    }
                }
                char szBuf[64]{};
                std::snprintf(szBuf, sizeof(szBuf), "%.4f,%.4f", sizeW, sizeH);
                (void)working.AddComponentCard(newId, "Sprite2D");
                if (!texRel.empty()) {
                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "TexturePath", texRel);
                }
                (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "SliceName", sliceName);
                (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "Size", szBuf);
                (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "PixelSnap", pixelSnap ? "true" : "false");
            } else if (normKind == "Gltf") {
                const std::string meshRel = rec ? rec->relativePath : assetPath;
                (void)working.AddComponentCard(newId, "MeshRenderer3D");
                (void)working.SetPropertyDirectWithoutUndo(newId, "MeshRenderer3D", "Primitive", "ExternalGltf");
                (void)working.SetPropertyDirectWithoutUndo(newId, "MeshRenderer3D", "MeshPath", meshRel);
                std::filesystem::path absGltf = rec ? rec->absolutePath : std::filesystem::path{};
                if (absGltf.empty() && !meshRel.empty() && !assetDb_.ProjectRoot().empty()) {
                    absGltf = assetDb_.ProjectRoot() / U8Path(meshRel);
                }
                if (!absGltf.empty()) {
                    bridge::GltfPreviewDocument gDoc{};
                    if (bridge::GltfPreviewDocument::LoadFromFile(absGltf, gDoc, nullptr) && !gDoc.animNames.empty()) {
                        (void)working.AddComponentCard(newId, "Animator3D");
                        (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "ClipName", gDoc.animNames.front());
                        (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "Playing", "true");
                        (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "Loop", "true");
                    }
                }
            } else if (normKind == "XAML") {
                const std::string xamlRel = rec ? rec->relativePath : assetPath;
                (void)working.AddComponentCard(newId, "UiDocumentMount");
                (void)working.SetPropertyDirectWithoutUndo(newId, "UiDocumentMount", "XamlPath", xamlRel);
                (void)working.SetPropertyDirectWithoutUndo(newId, "UiDocumentMount", "WorldSpace", is2DMode ? "false" : "true");
                (void)working.SetPropertyDirectWithoutUndo(newId, "UiDocumentMount", "DepthOcclude", "true");
                (void)working.SetPropertyDirectWithoutUndo(newId, "UiDocumentMount", "Interactable", "true");
            } else if (normKind == "Audio") {
                const std::string clipRel = rec ? rec->relativePath : assetPath;
                (void)working.AddComponentCard(newId, "AudioSource");
                (void)working.SetPropertyDirectWithoutUndo(newId, "AudioSource", "ClipPath", clipRel);
                (void)working.SetPropertyDirectWithoutUndo(newId, "AudioSource", "Spatial3D", is2DMode ? "false" : "true");
                (void)working.SetPropertyDirectWithoutUndo(newId, "AudioSource", "PlayOnStart", "true");
            } else if (normKind == "Sequencer") {
                const std::string seqRel = rec ? rec->relativePath : assetPath;
                (void)working.AddComponentCard(newId, "SequencerPlayer");
                (void)working.SetPropertyDirectWithoutUndo(newId, "SequencerPlayer", "ClipPath", seqRel);
                (void)working.SetPropertyDirectWithoutUndo(newId, "SequencerPlayer", "PlayOnStart", "true");
                (void)working.SetPropertyDirectWithoutUndo(newId, "SequencerPlayer", "Loop", "true");
            } else if (normKind == "Texture" || normKind == "Sprite") {
                (void)working.AddComponentCard(newId, "Sprite2D");
                (void)working.SetPropertyDirectWithoutUndo(
                    newId, "Sprite2D", "TexturePath", rec ? rec->relativePath : assetPath);
            } else if (normKind == "Motion") {
                const std::string mRel = rec ? rec->relativePath : assetPath;
                std::string mLow = mRel;
                for (char& ch : mLow) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (mLow.size() >= 7u && mLow.substr(mLow.size() - 7u) == ".anim2d") {
                    (void)working.AddComponentCard(newId, "Sprite2D");
                    (void)working.AddComponentCard(newId, "Animator2D");
                    (void)working.SetPropertyDirectWithoutUndo(newId, "Animator2D", "ControllerPath", mRel);
                    (void)working.SetPropertyDirectWithoutUndo(newId, "Animator2D", "AutoPlay", "true");

                    // Inspect .anim2d for progressive L1 (pure loop) vs L3 (scripted Actor Blueprint) instantiation
                    std::filesystem::path absA2 = U8Path(mRel);
                    if (!absA2.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                        absA2 = (assetDb_.ProjectRoot() / absA2).lexically_normal();
                    }
                    aero_engine::anim2d::Anim2DControllerAsset dropA2{};
                    std::string boundScriptRel;
                    bool hasAsset = aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(absA2, dropA2, nullptr);
                    if (hasAsset) {
                        if (!dropA2.defaultState.empty()) {
                            (void)working.SetPropertyDirectWithoutUndo(newId, "Animator2D", "InitialState", dropA2.defaultState);
                        }
                        char ppuBuf[32]{};
                        std::snprintf(ppuBuf, sizeof(ppuBuf), "%.4f", std::max(1.0f, dropA2.pixelsPerUnit));
                        (void)working.SetPropertyDirectWithoutUndo(newId, "Animator2D", "PixelsPerUnit", ppuBuf);
                        boundScriptRel = dropA2.controllerScript;
                        if (!dropA2.clips.empty()) {
                            std::uint32_t ci = dropA2.FindClipIndex(dropA2.defaultState);
                            if (ci >= dropA2.clips.size()) ci = 0u;
                            aero_engine::anim2d::Anim2DEvaluatedPose p0{};
                            if (aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(dropA2, ci, 0.0f, 0, dropA2.clips[ci].name, p0) &&
                                !p0.visuals.empty()) {
                                const auto& v0 = p0.visuals.front();
                                if (!v0.baseColorPath.empty()) {
                                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "TexturePath", v0.baseColorPath);
                                }
                                if (!v0.sliceName.empty()) {
                                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "SliceName", v0.sliceName);
                                }
                                if (v0.worldWidth > 1e-4f && v0.worldHeight > 1e-4f) {
                                    char szBuf[64]{};
                                    std::snprintf(szBuf, sizeof(szBuf), "%.4f,%.4f", v0.worldWidth, v0.worldHeight);
                                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "Size", szBuf);
                                }
                            }
                        }
                    }

                    const std::filesystem::path mFs = U8Path(mRel);
                    const std::filesystem::path pairedRs = mFs.parent_path() / (ToUtf8GenericStr(mFs.stem()) + ".rs");
                    const std::string pairedRel = !boundScriptRel.empty() ? boundScriptRel : ToUtf8GenericStr(pairedRs);
                    RegisterScriptTypesIntoSchemaRegistry();
                    const std::string pairedScriptType = ResolveScriptTypeForAssetPath(pairedRel);
                    if (!pairedScriptType.empty()) {
                        // L3 Full Actor Blueprint: single entity with CharacterBody2D + terrain Collision2D + bound .rs
                        (void)working.AddComponentCard(newId, "CharacterBody2D");
                        (void)working.AddComponentCard(newId, "Collision2D");
                        for (auto& nr : working.NodesMutable()) {
                            if (nr.meta.nodeId == newId) {
                                nr.cardOrder.push_back(pairedScriptType);
                                nr.meta.attachedCardIds = nr.cardOrder;
                                nr.scriptCardEnabled[pairedScriptType] = true;
                                break;
                            }
                        }
                    }
                } else {
                    (void)working.AddComponentCard(newId, "MotionScene");
                    (void)working.SetPropertyDirectWithoutUndo(newId, "MotionScene", "Source", mRel);
                }
            } else if (normKind == "Script") {
                for (auto& nr : working.NodesMutable()) {
                    if (nr.meta.nodeId == newId) {
                        nr.cardOrder.push_back(scriptType);
                        nr.meta.attachedCardIds = nr.cardOrder;
                        nr.scriptCardEnabled[scriptType] = true;
                        break;
                    }
                }
            }

            const std::string afterText = working.SerializeToText();
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Spawn " + name,
                    beforeText,
                    afterText,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }

            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = newId;
            selectedEntityIds_ = {newId};
            SyncUndoHistoryToUi();
            return true;
        };

        if (committed.kind == DragPayloadKind::Entity) {
            if (finalState.targetKind == DragDropTargetKind::OutlinerRoot ||
                finalState.targetKind == DragDropTargetKind::OutlinerEntity) {
                const std::string dropZone = payload.GetExtraString("dropZone", "inside");
                const std::uint64_t newParent = payload.extras.count("newParentId")
                    ? static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("newParentId", 0)))
                    : ((finalState.targetKind == DragDropTargetKind::OutlinerEntity) ? finalState.targetEntityId : 0u);
                const std::uint64_t insertBeforeId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("insertBeforeId", 0)));
                const std::uint64_t insertAfterId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("insertAfterId", 0)));
                const bool hasSiblingOrder = (dropZone == "above" || dropZone == "below") &&
                                             (insertBeforeId != 0u || insertAfterId != 0u);
                for (const auto eid : committed.entityIds) {
                    if (hasSiblingOrder) {
                        if (schemaDoc_.MoveNode(eid, newParent, insertBeforeId, insertAfterId)) {
                            ok = true;
                        }
                    } else if (schemaDoc_.ReparentNode(eid, newParent)) {
                        ok = true;
                    }
                }
                if (ok && hasSiblingOrder && !committed.entityIds.empty() && newParent != 0u &&
                    NodeHasCardId(schemaDoc_.FindTreeNode(newParent), "TilemapGrid")) {
                    // Keep TilemapLayer SortingOrder aligned with dragged sibling order under TilemapGrid
                    const auto siblings = CollectGridTilemapLayerIds(schemaDoc_, newParent);
                    const std::uint64_t movedId = committed.entityIds.front();
                    if (NodeHasCardId(schemaDoc_.FindTreeNode(movedId), "TilemapLayer") && siblings.size() > 1u) {
                        for (std::size_t si = 0u; si < siblings.size(); ++si) {
                            if (siblings[si] != movedId) continue;
                            const int prevSort = (si > 0u)
                                ? std::atoi(schemaDoc_.GetPropertyValue(siblings[si - 1u], "TilemapLayer", "SortingOrder").c_str())
                                : 0;
                            const int nextSort = (si + 1u < siblings.size())
                                ? std::atoi(schemaDoc_.GetPropertyValue(siblings[si + 1u], "TilemapLayer", "SortingOrder").c_str())
                                : 0;
                            int targetSort = std::atoi(schemaDoc_.GetPropertyValue(movedId, "TilemapLayer", "SortingOrder").c_str());
                            if (si == 0u && targetSort >= nextSort) {
                                targetSort = nextSort - 1;
                            } else if (si + 1u == siblings.size() && targetSort <= prevSort) {
                                targetSort = prevSort + 1;
                            } else if (si > 0u && si + 1u < siblings.size()) {
                                if (prevSort < nextSort - 1) {
                                    targetSort = (prevSort + nextSort) / 2;
                                } else {
                                    targetSort = prevSort + 1;
                                }
                            }
                            (void)schemaDoc_.ApplyPropertyMutation(
                                movedId, "TilemapLayer", "SortingOrder", std::to_string(targetSort), "reorder_layer_sort");
                            break;
                        }
                    }
                }
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncSceneViewportOverlaysToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncStatusBarToUi();
                }
            } else if (finalState.targetKind == DragDropTargetKind::Inspector) {
                const std::uint64_t draggedId = committed.entityIds.front();
                ok = applyTargetPropMutation(
                    selectedEntityId_, finalState.targetPath, std::to_string(draggedId), "dnd_entity_ref");
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncStatusBarToUi();
                }
            } else if (finalState.targetKind == DragDropTargetKind::ContentDrawerFolder &&
                       !committed.entityIds.empty()) {
                const std::uint64_t srcEntId = committed.entityIds.front();
                if (const auto* tn = schemaDoc_.FindTreeNode(srcEntId)) {
                    selectedEntityId_ = srcEntId;
                    selectedEntityIds_ = {srcEntId};
                    std::string folder = finalState.targetPath;
                    for (char& ch : folder) if (ch == '\\') ch = '/';
                    while (!folder.empty() && folder.front() == '/') folder.erase(folder.begin());
                    while (!folder.empty() && folder.back() == '/') folder.pop_back();
                    const bool isRoot = (folder.empty() || folder == "." || folder == "Assets" || folder == "assets");
                    std::string safeName = tn->name;
                    for (char& c : safeName) {
                        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') c = '_';
                    }
                    if (safeName.empty()) safeName = "EntityPrefab";
                    const std::string prefabRel = (isRoot ? std::string{} : (folder + "/")) + safeName + ".ascene";
                    ok = ExtractSelectedToPrefab(prefabRel);
                }
            }
        } else if (committed.kind == DragPayloadKind::Asset &&
                   (!committed.assetPaths.empty() ||
                    EditorDragDropService::NormalizeAssetKind(committed.assetKind) == "SpriteSlice")) {
            const std::string firstPath = committed.assetPaths.empty() ? std::string{} : committed.assetPaths.front();
            std::string normKind = EditorDragDropService::NormalizeAssetKind(committed.assetKind);
            if (normKind.empty() && firstPath.find('#') != std::string::npos) {
                normKind = "SpriteSlice";
            }
            StudioVec3 dropWorldPos{};
            if (is2DMode) {
                float wx2d = cameraTarget_.x;
                float wy2d = cameraTarget_.y;
                (void)ViewportNormToWorld2D(dropNormX, dropNormY, wx2d, wy2d);
                dropWorldPos = StudioVec3{wx2d, wy2d, 0.0f};
            } else {
                auto parseVec3Drop = [](std::string_view sv, float dx, float dy, float dz) -> StudioVec3 {
                    float vals[3]{dx, dy, dz};
                    std::size_t idx = 0u, pos = 0u;
                    while (pos <= sv.size() && idx < 3u) {
                        const std::size_t cm = sv.find(',', pos);
                        const std::string tok(cm == std::string_view::npos ? sv.substr(pos) : sv.substr(pos, cm - pos));
                        char* endp = nullptr;
                        const float f = std::strtof(tok.c_str(), &endp);
                        if (endp != tok.c_str() && std::isfinite(f)) vals[idx] = f;
                        ++idx;
                        if (cm == std::string_view::npos) break;
                        pos = cm + 1u;
                    }
                    return StudioVec3{vals[0], vals[1], vals[2]};
                };

                float fx = cameraTarget_.x - cameraPos_.x;
                float fy = cameraTarget_.y - cameraPos_.y;
                float fz = cameraTarget_.z - cameraPos_.z;
                const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
                if (fl > 1e-4f) { fx /= fl; fy /= fl; fz /= fl; }
                else { fx = 0.0f; fy = -0.3f; fz = -0.9539f; }

                const float upRefX = 0.0f;
                const float upRefY = (std::fabs(fy) > 0.97f) ? 0.0f : 1.0f;
                const float upRefZ = (std::fabs(fy) > 0.97f) ? -1.0f : 0.0f;
                float rx = fy * upRefZ - fz * upRefY;
                float ry = fz * upRefX - fx * upRefZ;
                float rz = fx * upRefY - fy * upRefX;
                const float rl = std::sqrt(rx * rx + ry * ry + rz * rz);
                if (rl > 1e-4f) { rx /= rl; ry /= rl; rz /= rl; }
                else { rx = 1.0f; ry = 0.0f; rz = 0.0f; }

                const float ux = ry * fz - rz * fy;
                const float uy = rz * fx - rx * fz;
                const float uz = rx * fy - ry * fx;

                const float aspect = (sceneViewportW_ > 0u && sceneViewportH_ > 0u)
                    ? (static_cast<float>(sceneViewportW_) / static_cast<float>(sceneViewportH_))
                    : (16.0f / 9.0f);
                const float tanHalfFov = std::tan(std::clamp(cameraFovDeg_, 15.0f, 130.0f) * 0.5f * (3.14159265358979323846f / 180.0f));
                const float ndcX = dropNormX * 2.0f - 1.0f;
                const float ndcY = 1.0f - dropNormY * 2.0f;

                float rdx = fx + rx * (ndcX * aspect * tanHalfFov) + ux * (ndcY * tanHalfFov);
                float rdy = fy + ry * (ndcX * aspect * tanHalfFov) + uy * (ndcY * tanHalfFov);
                float rdz = fz + rz * (ndcX * aspect * tanHalfFov) + uz * (ndcY * tanHalfFov);
                const float rdl = std::sqrt(rdx * rdx + rdy * rdy + rdz * rdz);
                if (rdl > 1e-4f) { rdx /= rdl; rdy /= rdl; rdz /= rdl; }

                float bestT = 1e9f;
                StudioVec3 hitPt{
                    cameraTarget_.x + (dropNormX - 0.5f) * 4.0f,
                    0.0f,
                    cameraTarget_.z + (dropNormY - 0.5f) * 4.0f};
                bool hitAny = false;

                std::vector<bridge::SchemaTreeNode> sceneNodes;
                schemaDoc_.EnumerateTreeNodes(sceneNodes);
                for (const auto& sn : sceneNodes) {
                    if (!sn.active) continue;
                    auto hasC = [&](std::string_view cid) {
                        return std::find(sn.attachedCardIds.begin(), sn.attachedCardIds.end(), cid) != sn.attachedCardIds.end();
                    };
                    if (hasC("CharacterBody3D") || hasC("NavAgent3D")) continue;
                    if (hasC("RigidBody3D") && schemaDoc_.GetPropertyValue(sn.nodeId, "RigidBody3D", "BodyType") == "Dynamic") continue;
                    const StudioVec3 sp = parseVec3Drop(schemaDoc_.GetPropertyValue(sn.nodeId, "Transform", "Position"), 0.0f, 0.0f, 0.0f);
                    const StudioVec3 ss = parseVec3Drop(schemaDoc_.GetPropertyValue(sn.nodeId, "Transform", "Scale"), 1.0f, 1.0f, 1.0f);
                    const float sx = std::max(0.01f, std::fabs(ss.x));
                    const float sy = std::max(0.01f, std::fabs(ss.y));
                    const float sz = std::max(0.01f, std::fabs(ss.z));

                    float bMinX = 0.0f, bMaxX = 0.0f, bMinY = 0.0f, bMaxY = 0.0f, bMinZ = 0.0f, bMaxZ = 0.0f;
                    bool hasBox = false;
                    if (hasC("Collider3D")) {
                        const std::string trig = schemaDoc_.GetPropertyValue(sn.nodeId, "Collider3D", "IsTrigger");
                        if (trig == "true" || trig == "1") continue;
                        const StudioVec3 he = parseVec3Drop(schemaDoc_.GetPropertyValue(sn.nodeId, "Collider3D", "HalfExtents"), 0.5f, 0.5f, 0.5f);
                        const StudioVec3 ofs = parseVec3Drop(schemaDoc_.GetPropertyValue(sn.nodeId, "Collider3D", "Offset"), 0.0f, 0.0f, 0.0f);
                        const bool hasCube = hasC("MeshRenderer3D") &&
                            (schemaDoc_.GetPropertyValue(sn.nodeId, "MeshRenderer3D", "Primitive") == "Cube" ||
                             schemaDoc_.GetPropertyValue(sn.nodeId, "MeshRenderer3D", "Primitive").empty());
                        const float extX = hasCube ? std::max(std::fabs(he.x), 0.5f * sx) : std::fabs(he.x);
                        const float extY = hasCube ? (0.5f * sy) : std::fabs(he.y);
                        const float extZ = hasCube ? std::max(std::fabs(he.z), 0.5f * sz) : std::fabs(he.z);
                        bMinX = sp.x + ofs.x - extX; bMaxX = sp.x + ofs.x + extX;
                        bMinY = sp.y + ofs.y - extY; bMaxY = sp.y + ofs.y + extY;
                        bMinZ = sp.z + ofs.z - extZ; bMaxZ = sp.z + ofs.z + extZ;
                        hasBox = true;
                    } else if (hasC("MeshRenderer3D")) {
                        const std::string prim = schemaDoc_.GetPropertyValue(sn.nodeId, "MeshRenderer3D", "Primitive");
                        if (prim == "Plane") {
                            bMinX = sp.x - 0.5f * sx; bMaxX = sp.x + 0.5f * sx;
                            bMinY = sp.y - 0.05f;     bMaxY = sp.y;
                            bMinZ = sp.z - 0.5f * sz; bMaxZ = sp.z + 0.5f * sz;
                            hasBox = true;
                        } else if (prim == "Cube" || prim.empty()) {
                            bMinX = sp.x - 0.5f * sx; bMaxX = sp.x + 0.5f * sx;
                            bMinY = sp.y - 0.5f * sy; bMaxY = sp.y + 0.5f * sy;
                            bMinZ = sp.z - 0.5f * sz; bMaxZ = sp.z + 0.5f * sz;
                            hasBox = true;
                        }
                    }
                    if (!hasBox) continue;

                    auto slabAxis = [](float ro, float rd, float mn, float mx, float& t0, float& t1) -> bool {
                        if (std::fabs(rd) < 1e-6f) return ro >= mn && ro <= mx;
                        float a = (mn - ro) / rd;
                        float b = (mx - ro) / rd;
                        if (a > b) std::swap(a, b);
                        t0 = std::max(t0, a);
                        t1 = std::min(t1, b);
                        return t0 <= t1;
                    };
                    float t0 = 0.02f, t1 = 180.0f;
                    if (slabAxis(cameraPos_.x, rdx, bMinX, bMaxX, t0, t1) &&
                        slabAxis(cameraPos_.y, rdy, bMinY, bMaxY, t0, t1) &&
                        slabAxis(cameraPos_.z, rdz, bMinZ, bMaxZ, t0, t1)) {
                        if (t0 < bestT) {
                            bestT = t0;
                            hitPt = StudioVec3{
                                cameraPos_.x + rdx * t0,
                                bMaxY,
                                cameraPos_.z + rdz * t0};
                            hitAny = true;
                        }
                    }
                }

                if (std::fabs(rdy) > 1e-4f) {
                    const float tFloor = -cameraPos_.y / rdy;
                    if (tFloor > 0.02f && tFloor < 180.0f && tFloor < bestT) {
                        bestT = tFloor;
                        hitPt = StudioVec3{
                            cameraPos_.x + rdx * tFloor,
                            0.0f,
                            cameraPos_.z + rdz * tFloor};
                        hitAny = true;
                    }
                }
                (void)hitAny;

                float placeOffsetY = 0.0f;
                if (normKind == "Gltf" && !firstPath.empty()) {
                    const AssetRecord* gRec = assetDb_.FindByRelativePath(firstPath);
                    std::filesystem::path gAbs = gRec ? gRec->absolutePath : std::filesystem::path{};
                    if (gAbs.empty() && !assetDb_.ProjectRoot().empty()) {
                        gAbs = assetDb_.ProjectRoot() / U8Path(firstPath);
                    }
                    bridge::GltfPreviewDocument gDoc{};
                    if (!gAbs.empty() && bridge::GltfPreviewDocument::LoadFromFile(gAbs, gDoc, nullptr)) {
                        placeOffsetY = std::max(0.0f, -gDoc.rawBoundsMin[1] * gDoc.importScale);
                    }
                } else if (normKind == "XAML") {
                    placeOffsetY = 0.70f;
                } else if ((normKind == "Prefab" || normKind == "Scene") && !firstPath.empty()) {
                    if (const AssetRecord* pfRec = assetDb_.FindByRelativePath(firstPath)) {
                        EditorTransactionBus pfTx;
                        bridge::SchemaDocumentModel pfDoc(pfTx, schemaRegistry_);
                        if (pfDoc.LoadFromFile(pfRec->absolutePath, nullptr) && !pfDoc.Nodes().empty()) {
                            const auto& pfRoot = pfDoc.Nodes().front();
                            if (std::find(pfRoot.cardOrder.begin(), pfRoot.cardOrder.end(), "Collider3D") != pfRoot.cardOrder.end()) {
                                const StudioVec3 he = parseVec3Drop(pfDoc.GetPropertyValue(pfRoot.meta.nodeId, "Collider3D", "HalfExtents"), 0.5f, 0.5f, 0.5f);
                                const StudioVec3 ofs = parseVec3Drop(pfDoc.GetPropertyValue(pfRoot.meta.nodeId, "Collider3D", "Offset"), 0.0f, 0.0f, 0.0f);
                                placeOffsetY = std::max(0.0f, std::fabs(he.y) - ofs.y);
                            }
                        }
                    }
                }

                dropWorldPos = StudioVec3{
                    std::clamp(hitPt.x, -150.0f, 150.0f),
                    hitPt.y + placeOffsetY,
                    std::clamp(hitPt.z, -150.0f, 150.0f)};
            }

            if (finalState.targetKind == DragDropTargetKind::Viewport) {
                if (normKind == "Motion") {
                    const std::filesystem::path firstFs = U8Path(firstPath);
                    std::string ext = ToUtf8GenericStr(firstFs.extension());
                    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    const bool isExternal = firstFs.is_absolute() &&
                                            assetDb_.FindByRelativePath(firstPath) == nullptr;
                    if (ext == ".riv" || isExternal) {
                        ok = ImportExternalMotionFile(firstFs, "Motion", true, nullptr);
                        if (ok) {
                            SyncStatusBarToUi();
                        }
                        return ok;
                    } else if (ext == ".anim2d") {
                        ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                    } else {
                        std::filesystem::path absP = firstFs;
                        if (const auto* rec = assetDb_.FindByRelativePath(firstPath)) {
                            absP = rec->absolutePath;
                        } else if (!absP.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                            absP = assetDb_.ProjectRoot() / absP;
                        }
                        ok = OpenMotionAssetFile(absP, true);
                        if (ok) {
                            SyncStatusBarToUi();
                        }
                        return ok;
                    }
                } else if (normKind == "SpriteSlice") {
                    ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                } else {
                    const std::uint64_t bridgeDropped = ActiveViewportBridge().CommitAssetDrop();
                    if (bridgeDropped != 0u && schemaDoc_.NodeExists(bridgeDropped)) {
                        selectedEntityId_ = bridgeDropped;
                        selectedEntityIds_ = {bridgeDropped};
                        ok = true;
                    } else if (normKind == "Material") {
                        const std::uint64_t hitId = PickViewportEntityAtNorm(dropNormX, dropNormY);
                        if (hitId != 0u && nodeHasCard(hitId, "MeshRenderer3D")) {
                            ok = applyTargetPropMutation(hitId, "MeshRenderer3D/MaterialPath", firstPath, "dnd_mat");
                        } else if (hitId != 0u && (nodeHasCard(hitId, "Sprite2D") || nodeHasCard(hitId, "SpriteRenderer2D"))) {
                            const std::string spC = nodeHasCard(hitId, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                            ok = applyTargetPropMutation(hitId, spC + "/MaterialPath", firstPath, "dnd_mat");
                        }
                    } else if (normKind == "Script") {
                        const std::uint64_t hitId = PickViewportEntityAtNorm(dropNormX, dropNormY);
                        const std::string scriptType = ResolveScriptTypeForAssetPath(firstPath);
                        if (hitId != 0u && !scriptType.empty()) {
                            ok = AttachScriptComponent(hitId, scriptType);
                        } else {
                            ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                        }
                    } else if (normKind == "Texture" || normKind == "Sprite") {
                        const std::uint64_t hitId = PickViewportEntityAtNorm(dropNormX, dropNormY);
                        if (hitId != 0u &&
                            (nodeHasCard(hitId, "Sprite2D") || nodeHasCard(hitId, "SpriteRenderer2D")) &&
                            !nodeHasCard(hitId, "Tilemap2D") &&
                            !nodeHasCard(hitId, "MeshRenderer3D")) {
                            const std::string spC = nodeHasCard(hitId, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                            const std::string propP = spC + "/TexturePath";
                            ok = applyTargetPropMutation(hitId, propP, firstPath, "dnd_tex");
                        } else {
                            ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                        }
                    } else {
                        ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                    }
                }
                if (ok) {
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncSceneViewportOverlaysToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncStatusBarToUi();
                }
            } else if (finalState.targetKind == DragDropTargetKind::OutlinerRoot ||
                       finalState.targetKind == DragDropTargetKind::OutlinerEntity) {
                const std::uint64_t targetId =
                    (finalState.targetKind == DragDropTargetKind::OutlinerEntity) ? finalState.targetEntityId : 0u;
                if (targetId != 0u && normKind == "Material") {
                    ok = applyTargetPropMutation(targetId, "MeshRenderer3D/MaterialPath", firstPath, "dnd_mat");
                } else if (targetId != 0u && normKind == "Script") {
                    const std::string scriptType = ResolveScriptTypeForAssetPath(firstPath);
                    if (!scriptType.empty()) {
                        ok = AttachScriptComponent(targetId, scriptType);
                    }
                } else {
                    const StudioVec3 pos = (targetId != 0u)
                        ? StudioVec3{0.0f, 0.0f, 0.0f}
                        : (is2DMode ? StudioVec3{cameraTarget_.x, cameraTarget_.y, 0.0f}
                                    : StudioVec3{cameraTarget_.x, 0.5f, cameraTarget_.z});
                    ok = spawnAssetEntity(firstPath, normKind, targetId, pos);
                }
                if (ok) {
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncSceneViewportOverlaysToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncStatusBarToUi();
                }
            } else if (finalState.targetKind == DragDropTargetKind::Inspector) {
                if (finalState.targetPath == "tilemap:tileset" && !firstPath.empty()) {
                    EditorCommandPayload tmPl{};
                    tmPl.assetPath = firstPath;
                    tmPl.textPayload = firstPath;
                    return ExecuteCommand("tilemap_set_tileset", tmPl);
                }
                if (selectedEntityId_ != 0u && !finalState.targetPath.empty()) {
                    if (normKind == "SpriteSlice") {
                        std::string slName = payload.GetExtraString("sliceName");
                        if (slName.empty()) slName = committed.identifier;
                        if (slName.empty()) slName = committed.label;
                        std::string texPath = firstPath;
                        if (const auto hp = texPath.find('#'); hp != std::string::npos) {
                            if (slName.empty()) slName = texPath.substr(hp + 1u);
                            texPath = texPath.substr(0u, hp);
                        }
                        if (finalState.targetPath.find("Slice") != std::string::npos ||
                            finalState.targetPath.find("slice") != std::string::npos) {
                            ok = applyTargetPropMutation(selectedEntityId_, finalState.targetPath, slName, "dnd_slice_slot");
                            if (!texPath.empty() && (nodeHasCard(selectedEntityId_, "Sprite2D") || nodeHasCard(selectedEntityId_, "SpriteRenderer2D"))) {
                                const std::string spC = nodeHasCard(selectedEntityId_, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                                (void)applyTargetPropMutation(selectedEntityId_, spC + "/TexturePath", texPath, "dnd_slice_tex");
                            }
                        } else {
                            if (!texPath.empty()) {
                                ok = applyTargetPropMutation(selectedEntityId_, finalState.targetPath, texPath, "dnd_asset_slot");
                            }
                            if (!slName.empty() && (nodeHasCard(selectedEntityId_, "Sprite2D") || nodeHasCard(selectedEntityId_, "SpriteRenderer2D"))) {
                                const std::string spC = nodeHasCard(selectedEntityId_, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                                ok = applyTargetPropMutation(selectedEntityId_, spC + "/SliceName", slName, "dnd_slice_slot") || ok;
                            }
                        }
                    } else {
                        ok = applyTargetPropMutation(selectedEntityId_, finalState.targetPath, firstPath, "dnd_asset_slot");
                    }
                    if (ok) {
                        transactionBus_.BreakCoalesceChain();
                        SyncInspectorToUi();
                        RenderSceneViewportAndPublishTexture();
                        SyncStatusBarToUi();
                    }
                }
            } else if (finalState.targetKind == DragDropTargetKind::ContentDrawerFolder) {
                std::string folder = finalState.targetPath;
                for (char& ch : folder) if (ch == '\\') ch = '/';
                while (!folder.empty() && folder.front() == '/') folder.erase(folder.begin());
                while (!folder.empty() && folder.back() == '/') folder.pop_back();
                const bool isRoot = (folder.empty() || folder == "." || folder == "Assets" || folder == "assets");

                // External or .riv motion files dropped onto a Content Drawer folder bake to .amob inside that folder
                if (normKind == "Motion") {
                    bool handledAsImport = false;
                    for (const auto& ap : committed.assetPaths) {
                        const std::filesystem::path apFs = U8Path(ap);
                        std::string ext = ToUtf8GenericStr(apFs.extension());
                        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                        const bool isExtFile = apFs.is_absolute() &&
                                               assetDb_.FindByRelativePath(ap) == nullptr;
                        if (ext == ".riv" || isExtFile) {
                            handledAsImport = true;
                            if (ImportExternalMotionFile(apFs, isRoot ? std::string() : folder, true, nullptr)) {
                                ok = true;
                            }
                        }
                    }
                    if (handledAsImport) {
                        if (ok) {
                            RefreshGitStatus();
                            SyncStatusBarToUi();
                        }
                        return ok;
                    }
                }

                std::vector<std::unique_ptr<IEditorCommand>> batch;
                for (const auto& ap : committed.assetPaths) {
                    const std::string normOld = realscript::text::AssetGuid::normalizeAssetPath(ap);
                    const std::string fileName = ToUtf8GenericStr(U8Path(normOld).filename());
                    const std::string newRel = isRoot ? fileName : (folder + "/" + fileName);
                    if (newRel != normOld) {
                        batch.push_back(std::make_unique<detail::MoveAssetAndRewriteSchemaCommand>(
                            assetDb_, schemaDoc_, normOld, newRel));
                    }
                }
                if (batch.size() == 1u) {
                    ok = transactionBus_.Commit(std::move(batch.front()));
                } else if (!batch.empty()) {
                    ok = transactionBus_.Commit(std::make_unique<BatchCompositeCommand>("Move Assets", std::move(batch)));
                }
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    RefreshGitStatus();
                    SyncAssetBrowserToUi();
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncStatusBarToUi();
                }
            }
        } else if (committed.kind == DragPayloadKind::XamlControl &&
                   finalState.targetKind == DragDropTargetKind::XamlCanvas) {
            RefreshXamlVisualBounds();
            const std::string ctrlKind = !committed.identifier.empty() ? committed.identifier : committed.label;
            const float localX = static_cast<float>(payload.GetExtraDouble(
                "localX", static_cast<double>(dropNormX) * 420.0));
            const float localY = static_cast<float>(payload.GetExtraDouble(
                "localY", static_cast<double>(dropNormY) * 360.0));
            const std::size_t beforeCount = xamlController_.Dom().ElementCount();
            ok = !ctrlKind.empty() && xamlController_.InsertPaletteControlAt(localX, localY, ctrlKind);
            if (ok) {
                transactionBus_.BreakCoalesceChain();
                if (xamlController_.Dom().ElementCount() > beforeCount) {
                    const auto& els = xamlController_.Dom().Elements();
                    if (!els.empty()) xamlController_.SelectElement(els.back().id);
                }
                SyncXamlDesignerToUi(true);
                SyncGameViewportHudToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
        } else if (committed.kind == DragPayloadKind::GraphNode &&
                   finalState.targetKind == DragDropTargetKind::GraphCanvas) {
            const std::string nodeKind = !committed.identifier.empty() ? committed.identifier : committed.label;
            const float canvasX = static_cast<float>(payload.GetExtraDouble(
                "canvasX", 60.0 + static_cast<double>(dropNormX) * 480.0));
            const float canvasY = static_cast<float>(payload.GetExtraDouble(
                "canvasY", 60.0 + static_cast<double>(dropNormY) * 320.0));
            const std::string addedId = graphEditor_.AddNode(nodeKind, canvasX, canvasY);
            ok = !addedId.empty();
            if (ok) {
                transactionBus_.BreakCoalesceChain();
                selectedGraphNodeId_ = addedId;
                selectedGraphNodeIds_ = {addedId};
                if (!inspectorLocked_) {
                    inspectorShowingGraphNode_ = true;
                    inspectorShowingAsset_ = false;
                }
                SyncVisualGraphToUi();
                SyncInspectorToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
        }
        return ok;
    });

    // =========================================================================
    // W3-C: Undo History Jump Panel
    // =========================================================================
    auto historyJumpHandler = [this, syncAfterUndoRedo](const EditorCommandPayload& payload) {
        int targetCount = static_cast<int>(payload.GetExtraInt("targetUndoCount", -1));
        if (targetCount < 0 && payload.rewindIndex >= 0) {
            targetCount = payload.rewindIndex;
        }
        if (targetCount < 0) {
            const int entryIdx = static_cast<int>(payload.GetExtraInt("entryIndex", -2));
            if (entryIdx >= -1) {
                targetCount = entryIdx + 1;
            }
        }
        if (targetCount < 0) return false;
        const bool ok = transactionBus_.JumpToHistoryCount(static_cast<std::size_t>(targetCount));
        syncAfterUndoRedo();
        return ok;
    };
    reg("history_jump", historyJumpHandler);
    reg("undo_history_jump", historyJumpHandler);
    reg("history_clear", [this](const EditorCommandPayload&) {
        const bool wasDirty = IsActiveSceneDirty();
        transactionBus_.Clear();
        if (wasDirty) {
            autoSave_.MarkDirty();
        } else {
            autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
        }
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("history_refresh", [this](const EditorCommandPayload&) {
        SyncUndoHistoryToUi();
        return true;
    });

    // =========================================================================
    // W3-C: AutoSave & Crash Recovery
    // =========================================================================
    reg("autosave_now", [this](const EditorCommandPayload&) {
        if (ActiveRuntimeBridge().IsRunning() || assetDb_.IsInPrefabIsolation()) {
            return false;
        }
        const std::string docText = !activeScenePath_.empty()
            ? schemaDoc_.SerializeToText()
            : xamlController_.SourceText();
        if (docText.empty()) return false;
        std::filesystem::path written;
        std::string err;
        const bool ok = autoSave_.SaveSnapshotNow(docText, transactionBus_.Revision(), &written, &err);
        if (ok) {
            AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Manual snapshot saved: " + ToUtf8GenericStr(written.filename()));
        } else if (!err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "AutoSave", err);
        }
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return ok;
    });
    reg("autosave_simulate_crash", [this](const EditorCommandPayload&) {
        autoSave_.SetSimulateCrashOnShutdown(true);
        AppendConsoleLog(ConsoleSeverity::Warn, "AutoSave", "Simulated unclean shutdown; recovery lock preserved");
        SyncAutoSaveToUi();
        return true;
    });
    auto autosaveRecoverHandler = [this](const EditorCommandPayload&) {
        std::string snapText;
        std::string err;
        if (!autoSave_.RecoverSnapshotText(snapText, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "AutoSave", err);
            SyncAutoSaveToUi();
            return false;
        }
        bool loaded = false;
        if (!activeScenePath_.empty() || snapText.find('<') == std::string::npos) {
            loaded = schemaDoc_.ParseFromText(snapText, &err);
        } else {
            loaded = xamlController_.LoadSource(snapText, &err);
            if (loaded) SyncXamlDesignerToUi(true);
        }
        if (!loaded) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "AutoSave", err);
            SyncAutoSaveToUi();
            return false;
        }
        transactionBus_.Clear();
        autoSave_.MarkDirty();
        PruneSelectedEntities();
        if (selectedEntityId_ == 0u && !schemaDoc_.Nodes().empty()) {
            selectedEntityId_ = schemaDoc_.Nodes().front().meta.nodeId;
            selectedEntityIds_ = {selectedEntityId_};
        }
        PruneLockedInspectorEntities();
        AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Recovered unsaved document from crash-recovery snapshot");
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("autosave_recover", autosaveRecoverHandler);
    reg("autosave_restore", autosaveRecoverHandler);
    reg("autosave_discard", [this](const EditorCommandPayload&) {
        autoSave_.DiscardRecovery();
        AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Discarded crash-recovery snapshot");
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("autosave_toggle", [this](const EditorCommandPayload&) {
        autoSave_.SetEnabled(!autoSave_.Config().enabled);
        (void)SavePreferencesToConfig();
        SyncAutoSaveToUi();
        return true;
    });
    reg("autosave_set_interval", [this](const EditorCommandPayload& payload) {
        const double sec = payload.GetExtraDouble("intervalSeconds", static_cast<double>(payload.floatVal));
        if (sec <= 0.0) return false;
        autoSave_.SetIntervalSeconds(sec);
        (void)SavePreferencesToConfig();
        SyncAutoSaveToUi();
        return true;
    });
    reg("autosave_set_config", [this](const EditorCommandPayload& payload) {
        AutoSaveConfig cfg = autoSave_.Config();
        cfg.enabled = payload.GetExtraBool("enabled", payload.boolVal);
        const double sec = payload.GetExtraDouble("intervalSeconds", static_cast<double>(payload.floatVal));
        if (sec > 0.0) {
            cfg.intervalSeconds = sec;
        }
        autoSave_.Configure(cfg);
        (void)SavePreferencesToConfig();
        SyncAutoSaveToUi();
        return true;
    });

    // =========================================================================
    // W3-C: Project Validator (Scan, Locate, Undoable Quick Fix)
    // =========================================================================
    auto validateProjectHandler = [this](const EditorCommandPayload&) {
        (void)RunProjectValidation();
        SyncBuildPublishStateToUi(false);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDiagnosticsFilter",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"validator"}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"diagnostics"}}}});
        }
        return true;
    };
    reg("validate_project", validateProjectHandler);
    reg("project_validate", validateProjectHandler);
    auto locateIssueHandler = [this](const EditorCommandPayload& payload) {
        const std::string issueId = !payload.textPayload.empty()
            ? payload.textPayload
            : (!payload.propPath.empty() ? payload.propPath : payload.GetExtraString("issueId", ""));
        if (issueId.empty()) return false;
        return LocateValidationIssue(issueId);
    };
    reg("validate_locate", locateIssueHandler);
    reg("validator_locate", locateIssueHandler);
    reg("validator_locate_first", [this](const EditorCommandPayload&) {
        if (lastValidationReport_.issues.empty()) {
            (void)RunProjectValidation();
        }
        if (lastValidationReport_.issues.empty()) return false;
        return LocateValidationIssue(lastValidationReport_.issues.front().id);
    });

    auto quickFixIssueHandler = [this](const EditorCommandPayload& payload) {
        const std::string issueId = !payload.textPayload.empty()
            ? payload.textPayload
            : (!payload.propPath.empty() ? payload.propPath : payload.GetExtraString("issueId", ""));
        if (issueId.empty()) return false;
        return ApplyValidationQuickFix(issueId);
    };
    reg("validate_quick_fix", quickFixIssueHandler);
    reg("validator_quick_fix", quickFixIssueHandler);

    auto validateFixAllHandler = [this](const EditorCommandPayload&) {
        return ApplyAllValidationQuickFixes() > 0u;
    };
    reg("validate_fix_all", validateFixAllHandler);
    reg("validator_quick_fix_all", [this](const EditorCommandPayload&) {
        std::size_t fixedCount = 0u;
        std::unordered_set<std::string> attempted;
        auto issueSig = [](const ValidationIssue& iss) {
            return std::to_string(static_cast<int>(iss.category)) + "\n" +
                   iss.sourcePath + "\n" +
                   std::to_string(iss.entityId) + "\n" +
                   iss.propertyPath + "\n" +
                   iss.brokenTarget;
        };
        for (int guard = 0; guard < 128; ++guard) {
            std::string nextId;
            std::string nextSig;
            for (const auto& iss : lastValidationReport_.issues) {
                if (iss.quickFixKind != ValidationQuickFixKind::RelinkAsset) continue;
                const std::string sig = issueSig(iss);
                if (attempted.find(sig) == attempted.end()) {
                    nextId = iss.id;
                    nextSig = sig;
                    break;
                }
            }
            if (nextId.empty()) break;
            attempted.insert(nextSig);
            if (ApplyValidationQuickFix(nextId)) {
                ++fixedCount;
            }
        }
        return fixedCount > 0u;
    });

    // =========================================================================
    // W3-C: Game Viewport Presets & Play Enhancements
    // =========================================================================
    auto parsePresetStr = [](std::string_view s) -> GameViewportPreset {
        if (s == "1920x1080" || s == "16:9" || s == "16:9 (1920x1080)" || s == "1080p") return GameViewportPreset::Res1920x1080;
        if (s == "1280x720" || s == "720p") return GameViewportPreset::Res1280x720;
        if (s == "16:10" || s == "16x10") return GameViewportPreset::Aspect16x10;
        if (s == "4:3" || s == "4x3") return GameViewportPreset::Aspect4x3;
        if (s == "9:16" || s == "9x16") return GameViewportPreset::Aspect9x16;
        return GameViewportPreset::FreeAspect;
    };
    reg("game_preset_free", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::FreeAspect); return true; });
    reg("game_preset_1080p", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Res1920x1080); return true; });
    reg("game_preset_16_9", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Res1920x1080); return true; });
    reg("game_preset_720p", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Res1280x720); return true; });
    reg("game_preset_16_10", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Aspect16x10); return true; });
    reg("game_preset_4_3", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Aspect4x3); return true; });
    reg("game_preset_9_16", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Aspect9x16); return true; });
    reg("game_preset_cycle", [this](const EditorCommandPayload&) {
        const int next = (static_cast<int>(gameViewportPreset_) + 1) % 6;
        SetGameViewportPreset(static_cast<GameViewportPreset>(next));
        return true;
    });
    auto setPresetHandler = [this, parsePresetStr](const EditorCommandPayload& payload) {
        const std::string p = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("preset", "Free");
        SetGameViewportPreset(parsePresetStr(p));
        return true;
    };
    reg("set_game_viewport_preset", setPresetHandler);
    reg("game_set_preset", setPresetHandler);

    auto toggleMuteHandler = [this](const EditorCommandPayload&) {
        SetGameAudioMuted(!gameMuteAudio_);
        return true;
    };
    reg("toggle_game_mute", toggleMuteHandler);
    reg("game_toggle_mute", toggleMuteHandler);
    reg("game_toggle_mute_audio", toggleMuteHandler);
    reg("game_set_mute", [this](const EditorCommandPayload& payload) {
        SetGameAudioMuted(payload.GetExtraBool("muted", payload.boolVal));
        return true;
    });

    auto toggleStatsHandler = [this](const EditorCommandPayload&) {
        SetGameStatsHudEnabled(!gameStatsHudEnabled_);
        return true;
    };
    reg("toggle_game_stats_hud", toggleStatsHandler);
    reg("game_toggle_stats", toggleStatsHandler);
    reg("game_toggle_stats_hud", toggleStatsHandler);

    auto toggleMaxHandler = [this](const EditorCommandPayload&) {
        SetGameMaximizeOnPlay(!gameMaximizeOnPlay_);
        return true;
    };
    reg("toggle_game_maximize_on_play", toggleMaxHandler);
    reg("game_toggle_maximize_on_play", toggleMaxHandler);

    // =========================================================================
    // W3-A: Specialized Asset Inspectors (.amat PBR, Texture/SpriteSheet, Audio, glTF)
    // =========================================================================
    auto trimStr = [](std::string_view sv) -> std::string_view {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1u);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1u);
        return sv;
    };
    auto parseFloatStr = [trimStr](std::string_view sv, float fallback, bool& okOut) -> float {
        sv = trimStr(sv);
        if (sv.empty()) { okOut = false; return fallback; }
        std::string tmp(sv);
        char* endPtr = nullptr;
        const float v = std::strtof(tmp.c_str(), &endPtr);
        if (endPtr == tmp.c_str() || !std::isfinite(v)) { okOut = false; return fallback; }
        okOut = true;
        return v;
    };
    auto parseIntStr = [trimStr](std::string_view sv, int fallback, bool& okOut) -> int {
        sv = trimStr(sv);
        if (sv.empty()) { okOut = false; return fallback; }
        std::string tmp(sv);
        char* endPtr = nullptr;
        const long v = std::strtol(tmp.c_str(), &endPtr, 10);
        if (endPtr == tmp.c_str() || *endPtr != '\0') { okOut = false; return fallback; }
        okOut = true;
        return static_cast<int>(v);
    };
    auto upsertKeyValueLine = [trimStr](std::string text, std::string_view key, std::string_view val) -> std::string {
        std::istringstream in(text);
        std::ostringstream out;
        std::string line;
        bool replaced = false;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::string_view sv = trimStr(line);
            const std::size_t eq = sv.find('=');
            if (eq != std::string_view::npos && trimStr(sv.substr(0u, eq)) == key) {
                out << key << "=" << val << "\n";
                replaced = true;
            } else {
                out << line << "\n";
            }
        }
        if (!replaced) {
            out << key << "=" << val << "\n";
        }
        return out.str();
    };

    auto refreshMaterialAndViewports = [this]() {
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
    };

    auto selectOrInspectHandler = [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        selectedProjectAssetPath_ = rec->relativePath;
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostSelectAssetPath",
                {aero::UnifiedValue{aero::StringValue{std::string_view{rec->relativePath}}}});
        }

        if (rec->kind == AssetKind::Scene) {
            std::error_code ec;
            if (!activeScenePath_.empty() && std::filesystem::equivalent(rec->absolutePath, activeScenePath_, ec)) {
                ShowEntityInspectorMode();
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
            } else {
                SyncSceneAssetInspectorToUi(rec->relativePath);
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
            }
            return true;
        }
        if (rec->kind == AssetKind::Material ||
            rec->kind == AssetKind::Texture ||
            rec->kind == AssetKind::Audio ||
            rec->kind == AssetKind::MeshGltf ||
            rec->kind == AssetKind::TileSet) {
            const bool ok = InspectAsset(rec->relativePath);
            if (ok && rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return ok;
        }
        return true;
    };
    reg("select_asset", selectOrInspectHandler);
    reg("inspect_asset", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        selectedProjectAssetPath_ = rec->relativePath;
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostSelectAssetPath",
                {aero::UnifiedValue{aero::StringValue{std::string_view{rec->relativePath}}}});
        }
        if (rec->kind == AssetKind::Material ||
            rec->kind == AssetKind::Texture ||
            rec->kind == AssetKind::Audio ||
            rec->kind == AssetKind::MeshGltf ||
            rec->kind == AssetKind::TileSet) {
            const bool ok = InspectAsset(rec->relativePath);
            if (ok) {
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostActivateDockPane",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
            }
            return ok;
        }
        if (rec->kind == AssetKind::Scene) {
            SyncSceneAssetInspectorToUi(rec->relativePath);
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return true;
        }
        return ExecuteCommand("open_asset", payload);
    });
    reg("show_entity_inspector", [this](const EditorCommandPayload&) {
        ShowEntityInspectorMode();
        return true;
    });
    reg("inspector_back", [this](const EditorCommandPayload&) {
        ShowEntityInspectorMode();
        return true;
    });
    reg("focus_pane_texture_inspector", [this](const EditorCommandPayload& payload) {
        if (!payload.assetPath.empty()) {
            (void)InspectAsset(payload.assetPath);
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
        }
        return true;
    });

    auto patchInspectedMaterialKeyValues = [this, upsertKeyValueLine, refreshMaterialAndViewports](
                                               const std::vector<std::pair<std::string, std::string>>& kvs,
                                               std::string_view desc) -> bool {
        if (inspectedAssetKind_ != InspectedAssetKind::Material || inspectedAssetPath_.empty() || kvs.empty()) {
            return false;
        }
        const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_);
        if (!rec) return false;
        const std::filesystem::path absPath = rec->absolutePath;
        const std::string beforeText = detail::ReadFileUtf8(absPath);
        std::string afterText = beforeText;
        for (const auto& [k, v] : kvs) {
            afterText = upsertKeyValueLine(std::move(afterText), k, v);
        }
        if (afterText == beforeText) return true;
        const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
            std::string(desc),
            beforeText,
            afterText,
            [absPath](const std::string& txt) {
                (void)detail::WriteFileUtf8(absPath, txt);
            }));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            refreshMaterialAndViewports();
        }
        return ok;
    };

    auto applyMaterialPbrString = [trimStr, patchInspectedMaterialKeyValues](std::string_view spec) -> bool {
        if (spec.empty()) return false;
        std::vector<std::pair<std::string, std::string>> kvs;
        std::size_t pos = 0u;
        while (pos <= spec.size()) {
            const std::size_t semi = spec.find(';', pos);
            const std::string_view seg = trimStr((semi == std::string_view::npos) ? spec.substr(pos) : spec.substr(pos, semi - pos));
            pos = (semi == std::string_view::npos) ? spec.size() + 1u : semi + 1u;
            if (seg.empty()) continue;
            const std::size_t eq = seg.find('=');
            if (eq == std::string_view::npos) continue;
            const std::string k(trimStr(seg.substr(0u, eq)));
            const std::string v(trimStr(seg.substr(eq + 1u)));
            if (!k.empty()) kvs.emplace_back(k, v);
        }
        return patchInspectedMaterialKeyValues(kvs, "Edit Material PBR");
    };

    reg("material_set_pbr", [applyMaterialPbrString, patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        if (!payload.textPayload.empty() && payload.textPayload.find('=') != std::string::npos) {
            return applyMaterialPbrString(payload.textPayload);
        }
        if (payload.propPath.empty()) return false;
        const std::string val = !payload.textPayload.empty() ? payload.textPayload : std::to_string(payload.floatVal);
        return patchInspectedMaterialKeyValues({{payload.propPath, val}}, "Edit Material Property");
    });
    commandBus_.RegisterPrefixHandler("material_set_pbr:", [applyMaterialPbrString](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 17u) return false;
        return applyMaterialPbrString(cmdId.substr(17u));
    });

    auto assignShaderGraphHandler = [this, trimStr, patchInspectedMaterialKeyValues](std::string_view rawGraphPath) -> bool {
        const std::string gp(trimStr(rawGraphPath));
        if (!gp.empty()) {
            const AssetRecord* rec = assetDb_.FindByRelativePath(gp);
            if (!rec || rec->kind != AssetKind::StateGraph) {
                AppendConsoleLog(ConsoleSeverity::Error, "Material", "ShaderGraph not found: " + gp);
                return false;
            }
            return patchInspectedMaterialKeyValues({{"custom_shader_graph", rec->relativePath}}, "Assign ShaderGraph");
        }
        return patchInspectedMaterialKeyValues({{"custom_shader_graph", ""}}, "Clear ShaderGraph");
    };
    reg("material_assign_shader_graph", [assignShaderGraphHandler](const EditorCommandPayload& payload) {
        const std::string p = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        return assignShaderGraphHandler(p);
    });
    commandBus_.RegisterPrefixHandler("material_assign_shader_graph:", [assignShaderGraphHandler](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 29u) return assignShaderGraphHandler("");
        return assignShaderGraphHandler(cmdId.substr(29u));
    });

    auto setPreviewSubjectHandler = [this](std::string_view subj, std::int64_t intFallback = -1) -> bool {
        if (inspectedAssetKind_ != InspectedAssetKind::Material) return false;
        if (subj == "Cube" || subj == "cube" || subj == "1" || intFallback == 1) {
            activeMaterialPreviewShape_ = 1;
        } else if (subj == "Plane" || subj == "plane" || subj == "Quad" || subj == "quad" || subj == "2" || intFallback == 2) {
            activeMaterialPreviewShape_ = 2;
        } else {
            activeMaterialPreviewShape_ = 0;
        }
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        return true;
    };
    reg("material_preview_subject", [setPreviewSubjectHandler](const EditorCommandPayload& payload) {
        return setPreviewSubjectHandler(
            payload.textPayload,
            payload.GetExtraInt("intPayload", payload.GetExtraInt("intVal", -1)));
    });
    commandBus_.RegisterPrefixHandler("material_preview_subject:", [setPreviewSubjectHandler](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 25u) return false;
        return setPreviewSubjectHandler(cmdId.substr(25u), -1);
    });
    reg("mat_preview_shape", [setPreviewSubjectHandler](const EditorCommandPayload& payload) {
        return setPreviewSubjectHandler(
            payload.textPayload,
            payload.GetExtraInt("intPayload", payload.GetExtraInt("intVal", -1)));
    });

    auto saveMaterialHandler = [this, refreshMaterialAndViewports](const EditorCommandPayload&) -> bool {
        if (inspectedAssetKind_ != InspectedAssetKind::Material || inspectedAssetPath_.empty()) return false;
        if (const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_)) {
            if (assetDb_.BakeAssetThumbnailToCache(rec->guid, nullptr)) {
                ++bakedThumbnailCount_;
            }
        }
        SyncAssetBrowserToUi();
        refreshMaterialAndViewports();
        return true;
    };
    reg("material_save", saveMaterialHandler);
    reg("mat_save", saveMaterialHandler);
    reg("mat_set_name", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        return patchInspectedMaterialKeyValues({{"name", payload.textPayload}}, "Rename Material");
    });
    reg("mat_set_albedo", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string val = payload.textPayload;
        if (val.empty() && (payload.extras.count("colorR") || payload.extras.count("colorG") || payload.extras.count("colorB"))) {
            const float r = static_cast<float>(payload.GetExtraDouble("colorR", 0.8));
            const float g = static_cast<float>(payload.GetExtraDouble("colorG", 0.8));
            const float b = static_cast<float>(payload.GetExtraDouble("colorB", 0.85));
            const float a = static_cast<float>(payload.GetExtraDouble("colorA", 1.0));
            char buf[96]{};
            std::snprintf(buf, sizeof(buf), "%.4f,%.4f,%.4f,%.4f", r, g, b, a);
            val = buf;
        }
        if (val.empty()) return false;
        return patchInspectedMaterialKeyValues({{"albedo", val}}, "Set Material Albedo");
    });
    reg("mat_set_emissive", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string val = payload.textPayload;
        if (val.empty() && (payload.extras.count("colorR") || payload.extras.count("colorG") || payload.extras.count("colorB"))) {
            const float r = static_cast<float>(payload.GetExtraDouble("colorR", 0.0));
            const float g = static_cast<float>(payload.GetExtraDouble("colorG", 0.0));
            const float b = static_cast<float>(payload.GetExtraDouble("colorB", 0.0));
            char buf[96]{};
            std::snprintf(buf, sizeof(buf), "%.4f,%.4f,%.4f", r, g, b);
            val = buf;
        }
        if (val.empty()) return false;
        return patchInspectedMaterialKeyValues({{"emissive", val}}, "Set Material Emissive");
    });
    reg("mat_set_metallic", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        return patchInspectedMaterialKeyValues({{"metallic", std::to_string(payload.floatVal)}}, "Set Material Metallic");
    });
    reg("mat_set_roughness", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        return patchInspectedMaterialKeyValues({{"roughness", std::to_string(payload.floatVal)}}, "Set Material Roughness");
    });
    reg("mat_set_flags", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::string key = payload.propPath;
        if (key == "doubleSided") key = "double_sided";
        else if (key == "alphaBlend") key = "alpha_blend";
        return patchInspectedMaterialKeyValues({{key, payload.boolVal ? "true" : "false"}}, "Set Material Flag");
    });
    reg("mat_set_slot", [trimStr, patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string slot = payload.propPath;
        if (slot.rfind("material:", 0) == 0) slot = slot.substr(9u);
        if (slot.empty()) return false;
        const std::string val(trimStr(!payload.assetPath.empty() ? std::string_view(payload.assetPath)
                                                                 : std::string_view(payload.textPayload)));
        return patchInspectedMaterialKeyValues({{slot, val}}, "Set Material Slot");
    });
    reg("mat_set_shader_param", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string paramId = !payload.propPath.empty() ? payload.propPath : payload.GetExtraString("paramId");
        if (paramId.empty()) return false;
        std::string val = payload.textPayload;
        if (val.empty()) {
            if (payload.extras.count("v0")) {
                const float v0 = static_cast<float>(payload.GetExtraDouble("v0", payload.floatVal));
                const float v1 = static_cast<float>(payload.GetExtraDouble("v1", 0.0));
                const float v2 = static_cast<float>(payload.GetExtraDouble("v2", 0.0));
                const float v3 = static_cast<float>(payload.GetExtraDouble("v3", 1.0));
                const int64_t compCnt = payload.GetExtraInt("compCount", 1);
                char buf[96]{};
                if (compCnt >= 4 || std::fabs(v1) > 1e-6f || std::fabs(v2) > 1e-6f) {
                    std::snprintf(buf, sizeof(buf), "%.4f,%.4f,%.4f,%.4f", v0, v1, v2, v3);
                } else {
                    std::snprintf(buf, sizeof(buf), "%.4f", v0);
                }
                val = buf;
            } else if (payload.extras.count("colorR") || payload.extras.count("valY")) {
                const float v0 = static_cast<float>(payload.GetExtraDouble("colorR", payload.floatVal));
                const float v1 = static_cast<float>(payload.GetExtraDouble("colorG", payload.GetExtraDouble("valY", 0.0)));
                const float v2 = static_cast<float>(payload.GetExtraDouble("colorB", payload.GetExtraDouble("valZ", 0.0)));
                const float v3 = static_cast<float>(payload.GetExtraDouble("colorA", payload.GetExtraDouble("valW", 1.0)));
                char buf[96]{};
                std::snprintf(buf, sizeof(buf), "%.4f,%.4f,%.4f,%.4f", v0, v1, v2, v3);
                val = buf;
            } else {
                char buf[48]{};
                std::snprintf(buf, sizeof(buf), "%.4f", payload.floatVal);
                val = buf;
            }
        }
        return patchInspectedMaterialKeyValues({{"shader_param." + paramId, val}}, "Set Material Shader Param");
    });
    reg("mat_open_shader_graph", [this, trimStr](const EditorCommandPayload& payload) {
        std::string sgPath(trimStr(!payload.assetPath.empty() ? std::string_view(payload.assetPath)
                                                              : std::string_view(payload.textPayload)));
        if (sgPath.empty() && inspectedAssetKind_ == InspectedAssetKind::Material && !inspectedAssetPath_.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_)) {
                std::istringstream iss(detail::ReadFileUtf8(rec->absolutePath));
                std::string line;
                while (std::getline(iss, line)) {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    const auto eq = line.find('=');
                    if (eq == std::string::npos) continue;
                    const std::string_view k = trimStr(std::string_view(line).substr(0u, eq));
                    if (k == "custom_shader_graph" || k == "shaderGraph") {
                        std::string v(trimStr(std::string_view(line).substr(eq + 1u)));
                        if (v.size() >= 2u && v.front() == '"' && v.back() == '"') v = v.substr(1u, v.size() - 2u);
                        sgPath = v;
                        break;
                    }
                }
            }
        }
        if (sgPath.empty()) return false;
        EditorCommandPayload openPl{};
        openPl.assetPath = sgPath;
        return ExecuteCommand("open_asset", openPl);
    });

    auto applyAssetOrbit = [this, trimStr](std::string_view spec, const EditorCommandPayload& payload) -> bool {
        if (!inspectorShowingAsset_) return false;
        if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf ||
            inspectedAssetKind_ == InspectedAssetKind::Material) {
            float dYaw = 0.0f;
            float dPitch = 0.0f;
            bool hasDelta = false;
            if (!spec.empty()) {
                const auto cm = spec.find(',');
                if (cm != std::string_view::npos) {
                    const std::string s0(trimStr(spec.substr(0u, cm)));
                    const std::string s1(trimStr(spec.substr(cm + 1u)));
                    dYaw = std::strtof(s0.c_str(), nullptr);
                    dPitch = std::strtof(s1.c_str(), nullptr);
                    hasDelta = true;
                }
            }
            if (!hasDelta && (payload.extras.count("dx") || payload.extras.count("dy"))) {
                dYaw = static_cast<float>(payload.GetExtraDouble("dx", 0.0));
                dPitch = static_cast<float>(payload.GetExtraDouble("dy", 0.0));
                hasDelta = true;
            }
            if (!hasDelta && (std::fabs(payload.pointerX) > 1e-4f || std::fabs(payload.pointerY) > 1e-4f)) {
                dYaw = payload.pointerX;
                dPitch = payload.pointerY;
                hasDelta = true;
            }
            if (!hasDelta) {
                dYaw = 18.0f;
            }
            activeGltfOrbitYawDeg_ = std::fmod(activeGltfOrbitYawDeg_ + dYaw, 360.0f);
            activeGltfOrbitPitchDeg_ = std::clamp(activeGltfOrbitPitchDeg_ + dPitch, -85.0f, 85.0f);
            if (inspectedAssetKind_ == InspectedAssetKind::Material) {
                SyncAssetInspectorToUi();
                return true;
            }
        }
        RenderAssetPreviewAndPublishTexture();
        return true;
    };
    reg("mat_preview_orbit", [applyAssetOrbit](const EditorCommandPayload& payload) {
        return applyAssetOrbit(payload.textPayload, payload);
    });
    reg("gltf_preview_orbit", [applyAssetOrbit](const EditorCommandPayload& payload) {
        return applyAssetOrbit(payload.textPayload, payload);
    });
    reg("asset_preview_orbit", [applyAssetOrbit](const EditorCommandPayload& payload) {
        return applyAssetOrbit(payload.textPayload, payload);
    });
    commandBus_.RegisterPrefixHandler("asset_preview_orbit:", [applyAssetOrbit](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 20u) return false;
        return applyAssetOrbit(cmdId.substr(20u), payload);
    });

    auto selectGltfClipHandler = [this, trimStr](std::string_view rawClip) -> bool {
        if (!inspectorShowingAsset_ || inspectedAssetKind_ != InspectedAssetKind::MeshGltf || !activeGltfLoaded_) {
            return false;
        }
        const std::string clip(trimStr(rawClip));
        if (!clip.empty()) {
            const auto it = std::find(activeGltfDoc_.animNames.begin(), activeGltfDoc_.animNames.end(), clip);
            if (it == activeGltfDoc_.animNames.end()) return false;
        }
        activeGltfClipName_ = clip;
        activeGltfClipTimeSec_ = 0.0f;
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("gltf_preview_select_clip", [selectGltfClipHandler](const EditorCommandPayload& payload) {
        const std::string clip = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("clipName");
        return selectGltfClipHandler(clip);
    });
    commandBus_.RegisterPrefixHandler("gltf_preview_select_clip:", [selectGltfClipHandler](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 25u) return selectGltfClipHandler("");
        return selectGltfClipHandler(cmdId.substr(25u));
    });

    reg("gltf_preview_toggle_play", [this](const EditorCommandPayload&) {
        if (!inspectorShowingAsset_ || inspectedAssetKind_ != InspectedAssetKind::MeshGltf || !activeGltfLoaded_) {
            return false;
        }
        if (activeGltfClipName_.empty() && !activeGltfDoc_.animNames.empty()) {
            activeGltfClipName_ = activeGltfDoc_.animNames.front();
        }
        activeGltfClipPlaying_ = !activeGltfClipPlaying_;
        if (activeGltfClipPlaying_ && activeGltfClipTimeSec_ <= 1e-5f) {
            activeGltfClipTimeSec_ = 0.08f;
        }
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("gltf_save_import", [this, trimStr](const EditorCommandPayload& payload) {
        if (!inspectorShowingAsset_ || inspectedAssetKind_ != InspectedAssetKind::MeshGltf || inspectedAssetPath_.empty()) {
            return false;
        }
        float scaleVal = activeGltfImportScale_;
        bool parsedScale = false;
        if (!payload.textPayload.empty()) {
            std::string_view sv = trimStr(payload.textPayload);
            if (const auto eq = sv.find('='); eq != std::string_view::npos) {
                sv = trimStr(sv.substr(eq + 1u));
            }
            const std::string s(sv);
            char* endp = nullptr;
            const float v = std::strtof(s.c_str(), &endp);
            if (endp != s.c_str() && std::isfinite(v) && v > 0.0f) {
                scaleVal = v;
                parsedScale = true;
            }
        }
        if (!parsedScale && payload.extras.count("scale")) {
            const float v = static_cast<float>(payload.GetExtraDouble("scale", scaleVal));
            if (std::isfinite(v) && v > 0.0f) {
                scaleVal = v;
                parsedScale = true;
            }
        }
        if (!parsedScale && payload.floatVal > 0.0f && std::isfinite(payload.floatVal)) {
            scaleVal = payload.floatVal;
            parsedScale = true;
        }
        if (!parsedScale || !std::isfinite(scaleVal) || scaleVal <= 0.0f) {
            return false;
        }
        scaleVal = std::clamp(scaleVal, 0.001f, 1000.0f);

        std::filesystem::path absPath;
        if (const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_)) {
            absPath = rec->absolutePath;
        } else if (!assetDb_.ProjectRoot().empty()) {
            absPath = assetDb_.ProjectRoot() / U8Path(inspectedAssetPath_);
        }
        if (absPath.empty() || !bridge::GltfPreviewDocument::SaveImportScale(absPath, scaleVal)) {
            return false;
        }

        activeGltfImportScale_ = scaleVal;
        activeGltfStats_.importScale = scaleVal;
        if (activeGltfLoaded_) {
            activeGltfDoc_.importScale = scaleVal;
            for (int k = 0; k < 3; ++k) {
                activeGltfStats_.boundsMin[k] = activeGltfDoc_.rawBoundsMin[k] * scaleVal;
                activeGltfStats_.boundsMax[k] = activeGltfDoc_.rawBoundsMax[k] * scaleVal;
            }
        }
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        if (HasExternalRuntimeConnected() && !ActiveRuntimeBridge().IsRunning()) {
            (void)externalRuntimeBridge_->SyncLoadScene(schemaDoc_.SerializeToText(), true);
        }
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "glTF",
            "Saved .import scale=" + std::to_string(scaleVal) + " for " + inspectedAssetPath_);
        return true;
    });

    reg("gltf_instantiate_in_scene", [this](const EditorCommandPayload& payload) {
        std::string relPath = !payload.assetPath.empty() ? payload.assetPath : inspectedAssetPath_;
        if (relPath.empty()) relPath = selectedProjectAssetPath_;
        if (relPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        if (rec) {
            if (rec->kind != AssetKind::MeshGltf) return false;
            relPath = rec->relativePath;
        }
        std::filesystem::path absPath = rec ? rec->absolutePath : std::filesystem::path{};
        if (absPath.empty() && !assetDb_.ProjectRoot().empty()) {
            absPath = assetDb_.ProjectRoot() / U8Path(relPath);
        }
        bridge::GltfPreviewDocument gDoc{};
        const bool loadedDoc = !absPath.empty() && bridge::GltfPreviewDocument::LoadFromFile(absPath, gDoc, nullptr);
        const float bottomOffset = loadedDoc ? std::max(0.0f, -gDoc.rawBoundsMin[1] * gDoc.importScale) : 0.0f;

        std::string stem = ToUtf8GenericStr(U8Path(relPath).stem());
        if (stem.empty()) stem = "GltfActor";
        const std::string entName = stem + "_" + std::to_string(schemaDoc_.NodeCount() + 1u);

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        const std::uint64_t newId = working.CreateNode(entName, 0u);
        if (newId == 0u) return false;
        char posBuf[96]{};
        std::snprintf(posBuf, sizeof(posBuf), "%.4f,%.4f,%.4f", cameraTarget_.x, bottomOffset, cameraTarget_.z);
        (void)working.SetPropertyDirectWithoutUndo(newId, "Transform", "Position", posBuf);
        (void)working.AddComponentCard(newId, "MeshRenderer3D");
        (void)working.SetPropertyDirectWithoutUndo(newId, "MeshRenderer3D", "Primitive", "ExternalGltf");
        (void)working.SetPropertyDirectWithoutUndo(newId, "MeshRenderer3D", "MeshPath", relPath);
        if (loadedDoc && !gDoc.animNames.empty()) {
            (void)working.AddComponentCard(newId, "Animator3D");
            (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "ClipName", gDoc.animNames.front());
            (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "Playing", "true");
            (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "Loop", "true");
        }

        const std::string after = working.SerializeToText();
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Instantiate " + entName, before, after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        selectedEntityId_ = newId;
        selectedEntityIds_ = {newId};
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Scene;
        if (!activeScenePath_.empty()) {
            OpenOrFocusDocumentTab(activeScenePath_, DocumentAssetKind::Scene, true);
        }
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "glTF", "Instantiated " + entName + " (" + relPath + ")");
        return true;
    });

    // Texture Inspector & SpriteSheetSlicer
    auto executeSliceGrid = [this, parseIntStr](std::string_view csvArgs, const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        int cols = 4, rows = 2, pad = 0, margin = 0;
        const std::string argStr = !csvArgs.empty() ? std::string(csvArgs) : payload.textPayload;
        if (!argStr.empty()) {
            int vals[4] = {4, 2, 0, 0};
            int idx = 0;
            std::size_t pos = 0u;
            while (pos <= argStr.size() && idx < 4) {
                const std::size_t cm = argStr.find(',', pos);
                const std::string_view part = (cm == std::string_view::npos) ? std::string_view(argStr).substr(pos) : std::string_view(argStr).substr(pos, cm - pos);
                bool ok = false;
                const int iv = parseIntStr(part, 0, ok);
                if (!ok) return false;
                vals[idx++] = iv;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            if (idx >= 1) cols = vals[0];
            if (idx >= 2) rows = vals[1];
            if (idx >= 3) pad = vals[2];
            if (idx >= 4) margin = vals[3];
        } else {
            cols = static_cast<int>(payload.GetExtraInt("cols", 4));
            rows = static_cast<int>(payload.GetExtraInt("rows", 2));
            pad = static_cast<int>(payload.GetExtraInt("padding", 0));
            margin = static_cast<int>(payload.GetExtraInt("margin", 0));
        }

        auto slices = SpriteSheetSlicer::SliceGrid(
            static_cast<int>(activeTextureW_),
            static_cast<int>(activeTextureH_),
            cols, rows, pad, margin, "sprite_");
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "Texture",
                "Rejected invalid grid slice parameters (" + std::to_string(cols) + "x" + std::to_string(rows) + ")");
            return false;
        }
        activeTexSliceCols_ = cols;
        activeTexSliceRows_ = rows;
        activeTexSlicePad_ = pad;
        activeTexSliceMargin_ = margin;
        activeTextureImport_.gridCols = cols;
        activeTextureImport_.gridRows = rows;
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.slices = std::move(slices);
        activeTexSelectedSliceIdx_ = activeTextureImport_.slices.empty() ? -1 : 0;
        if (!activeTextureImport_.slices.empty()) {
            activeTexSliceCellW_ = activeTextureImport_.slices[0].pxW;
            activeTexSliceCellH_ = activeTextureImport_.slices[0].pxH;
        }
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Generated " + std::to_string(activeTextureImport_.slices.size()) + " grid slices");
        return true;
    };
    reg("texture_slice_grid", [executeSliceGrid](const EditorCommandPayload& payload) {
        return executeSliceGrid("", payload);
    });
    reg("tex_slice_grid", [executeSliceGrid](const EditorCommandPayload& payload) {
        return executeSliceGrid("", payload);
    });
    commandBus_.RegisterPrefixHandler("texture_slice_grid:", [executeSliceGrid](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 19u) return false;
        return executeSliceGrid(cmdId.substr(19u), payload);
    });

    auto executeSliceCellSize = [this, parseIntStr](const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        int cellW = activeTexSliceCellW_ > 0 ? activeTexSliceCellW_ : 64;
        int cellH = activeTexSliceCellH_ > 0 ? activeTexSliceCellH_ : 64;
        int pad = activeTexSlicePad_;
        int margin = activeTexSliceMargin_;
        bool skipEmpty = true;
        if (!payload.textPayload.empty()) {
            int vals[5] = {cellW, cellH, pad, margin, 1};
            int idx = 0;
            std::size_t pos = 0u;
            while (pos <= payload.textPayload.size() && idx < 5) {
                const std::size_t cm = payload.textPayload.find(',', pos);
                const std::string_view part = (cm == std::string_view::npos) ? std::string_view(payload.textPayload).substr(pos) : std::string_view(payload.textPayload).substr(pos, cm - pos);
                bool ok = false;
                const int iv = parseIntStr(part, 0, ok);
                if (!ok) return false;
                vals[idx++] = iv;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            if (idx >= 1) cellW = vals[0];
            if (idx >= 2) cellH = vals[1];
            if (idx >= 3) pad = vals[2];
            if (idx >= 4) margin = vals[3];
            if (idx >= 5) skipEmpty = (vals[4] != 0);
        } else {
            cellW = static_cast<int>(payload.GetExtraInt("cellW", cellW));
            cellH = static_cast<int>(payload.GetExtraInt("cellH", cellH));
            pad = static_cast<int>(payload.GetExtraInt("padding", pad));
            margin = static_cast<int>(payload.GetExtraInt("margin", margin));
            skipEmpty = payload.GetExtraBool("skipEmpty", true);
        }
        const std::string prefix = payload.GetExtraString("prefix", "sprite_");
        auto slices = SpriteSheetSlicer::SliceByCellSize(
            static_cast<int>(activeTextureW_),
            static_cast<int>(activeTextureH_),
            cellW, cellH, pad, margin, 0, 0, skipEmpty,
            activeTextureRgba_.empty() ? nullptr : activeTextureRgba_.data(),
            static_cast<std::uint8_t>(std::clamp(activeTexAlphaThresh_, 0, 254)),
            prefix);
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Texture",
                "Cell-size slicer produced 0 non-empty slices (" + std::to_string(cellW) + "x" + std::to_string(cellH) + ")");
            return false;
        }
        activeTexSliceCellW_ = cellW;
        activeTexSliceCellH_ = cellH;
        activeTexSlicePad_ = pad;
        activeTexSliceMargin_ = margin;
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.gridCols = std::max(1, (static_cast<int>(activeTextureW_) - 2 * margin + pad) / std::max(1, cellW + pad));
        activeTextureImport_.gridRows = std::max(1, (static_cast<int>(activeTextureH_) - 2 * margin + pad) / std::max(1, cellH + pad));
        activeTextureImport_.slices = std::move(slices);
        activeTexSelectedSliceIdx_ = 0;
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Generated " + std::to_string(activeTextureImport_.slices.size()) + " cell-size slices (" + std::to_string(cellW) + "x" + std::to_string(cellH) + ")");
        return true;
    };
    reg("tex_slice_cellsize", executeSliceCellSize);
    reg("texture_slice_cellsize", executeSliceCellSize);

    auto executeSliceAuto = [this, parseIntStr](const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u || activeTextureRgba_.empty()) return false;
        int alphaThresh = activeTexAlphaThresh_;
        int minSize = 4;
        int mergeGap = 1;
        if (!payload.textPayload.empty()) {
            int vals[3] = {alphaThresh, minSize, mergeGap};
            int idx = 0;
            std::size_t pos = 0u;
            while (pos <= payload.textPayload.size() && idx < 3) {
                const std::size_t cm = payload.textPayload.find(',', pos);
                const std::string_view part = (cm == std::string_view::npos) ? std::string_view(payload.textPayload).substr(pos) : std::string_view(payload.textPayload).substr(pos, cm - pos);
                bool ok = false;
                const int iv = parseIntStr(part, 0, ok);
                if (ok) vals[idx++] = iv;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            if (idx >= 1) alphaThresh = std::clamp(vals[0], 0, 254);
            if (idx >= 2) minSize = std::max(1, vals[1]);
            if (idx >= 3) mergeGap = std::clamp(vals[2], 0, 16);
        } else {
            alphaThresh = std::clamp(static_cast<int>(payload.GetExtraInt("alpha", alphaThresh)), 0, 254);
            minSize = std::max(1, static_cast<int>(payload.GetExtraInt("minSize", 4)));
            mergeGap = std::clamp(static_cast<int>(payload.GetExtraInt("mergeGap", 1)), 0, 16);
        }
        const std::string prefix = payload.GetExtraString("prefix", "sprite_");
        auto slices = SpriteSheetSlicer::AutoSliceByAlpha(
            activeTextureRgba_.data(),
            static_cast<int>(activeTextureW_),
            static_cast<int>(activeTextureH_),
            static_cast<std::uint8_t>(alphaThresh),
            minSize,
            mergeGap,
            prefix);
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Texture", "Auto-slice found 0 alpha islands");
            return false;
        }
        activeTexAlphaThresh_ = alphaThresh;
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.gridCols = 0;
        activeTextureImport_.gridRows = 0;
        activeTextureImport_.slices = std::move(slices);
        activeTexSelectedSliceIdx_ = 0;
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Auto-sliced " + std::to_string(activeTextureImport_.slices.size()) + " alpha islands");
        return true;
    };
    reg("tex_slice_auto", executeSliceAuto);
    reg("texture_slice_auto", executeSliceAuto);

    reg("tex_slice_select", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_) return false;
        if (activeTextureImport_.slices.empty()) {
            activeTexSelectedSliceIdx_ = -1;
            SyncAssetInspectorToUi();
            return true;
        }
        if (payload.extras.count("index") || !payload.textPayload.empty()) {
            int idx = static_cast<int>(payload.GetExtraInt("index", -1));
            if (!payload.textPayload.empty() && !payload.extras.count("index")) {
                idx = std::atoi(payload.textPayload.c_str());
            }
            if (idx < 0) {
                activeTexSelectedSliceIdx_ = -1;
            } else {
                activeTexSelectedSliceIdx_ = std::clamp(idx, 0, static_cast<int>(activeTextureImport_.slices.size()) - 1);
            }
            SyncAssetInspectorToUi();
            return true;
        }
        // Select by normalized UV pointer click
        const float u = static_cast<float>(payload.GetExtraDouble("u", payload.pointerX));
        const float v = static_cast<float>(payload.GetExtraDouble("v", payload.pointerY));
        int found = -1;
        float bestArea = 1e9f;
        for (std::size_t i = 0u; i < activeTextureImport_.slices.size(); ++i) {
            const auto& sl = activeTextureImport_.slices[i];
            if (u >= sl.u0 && u <= sl.u1 && v >= sl.v0 && v <= sl.v1) {
                const float area = (sl.u1 - sl.u0) * (sl.v1 - sl.v0);
                if (area < bestArea) {
                    bestArea = area;
                    found = static_cast<int>(i);
                }
            }
        }
        activeTexSelectedSliceIdx_ = found;
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_update", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        const int idx = static_cast<int>(payload.GetExtraInt("index", activeTexSelectedSliceIdx_));
        if (idx < 0 || idx >= static_cast<int>(activeTextureImport_.slices.size())) return false;
        auto& sl = activeTextureImport_.slices[static_cast<std::size_t>(idx)];
        if (payload.extras.count("name")) {
            const std::string nm = payload.GetExtraString("name");
            if (!nm.empty()) sl.name = nm;
        }
        if (payload.extras.count("pxX")) sl.pxX = static_cast<int>(payload.GetExtraInt("pxX", sl.pxX));
        if (payload.extras.count("pxY")) sl.pxY = static_cast<int>(payload.GetExtraInt("pxY", sl.pxY));
        if (payload.extras.count("pxW")) sl.pxW = static_cast<int>(payload.GetExtraInt("pxW", sl.pxW));
        if (payload.extras.count("pxH")) sl.pxH = static_cast<int>(payload.GetExtraInt("pxH", sl.pxH));
        if (payload.extras.count("pivotX")) sl.pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", sl.pivotX));
        if (payload.extras.count("pivotY")) sl.pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", sl.pivotY));
        SpriteSheetSlicer::RecomputeSliceUvs(sl, static_cast<int>(activeTextureW_), static_cast<int>(activeTextureH_));
        activeTexSelectedSliceIdx_ = idx;
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_add", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        const int w = static_cast<int>(activeTextureW_);
        const int h = static_cast<int>(activeTextureH_);
        const int defW = std::clamp(activeTexSliceCellW_ > 0 ? activeTexSliceCellW_ : 64, 4, w);
        const int defH = std::clamp(activeTexSliceCellH_ > 0 ? activeTexSliceCellH_ : 64, 4, h);
        SpriteSliceRect sl{};
        sl.name = payload.GetExtraString("name", "sprite_" + std::to_string(activeTextureImport_.slices.size()));
        sl.pxW = static_cast<int>(payload.GetExtraInt("pxW", defW));
        sl.pxH = static_cast<int>(payload.GetExtraInt("pxH", defH));
        sl.pxX = static_cast<int>(payload.GetExtraInt("pxX", std::max(0, (w - sl.pxW) / 2)));
        sl.pxY = static_cast<int>(payload.GetExtraInt("pxY", std::max(0, (h - sl.pxH) / 2)));
        sl.pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", 0.5));
        sl.pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", 0.5));
        SpriteSheetSlicer::RecomputeSliceUvs(sl, w, h);
        activeTextureImport_.texW = w;
        activeTextureImport_.texH = h;
        activeTextureImport_.slices.push_back(std::move(sl));
        activeTexSelectedSliceIdx_ = static_cast<int>(activeTextureImport_.slices.size()) - 1;
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_delete", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_ || activeTextureImport_.slices.empty()) return false;
        const int idx = static_cast<int>(payload.GetExtraInt("index", activeTexSelectedSliceIdx_));
        if (idx < 0 || idx >= static_cast<int>(activeTextureImport_.slices.size())) return false;
        activeTextureImport_.slices.erase(activeTextureImport_.slices.begin() + idx);
        if (activeTextureImport_.slices.empty()) {
            activeTexSelectedSliceIdx_ = -1;
        } else {
            activeTexSelectedSliceIdx_ = std::min(idx, static_cast<int>(activeTextureImport_.slices.size()) - 1);
        }
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_clear", [this](const EditorCommandPayload&) {
        if (!activeTextureLoaded_) return false;
        activeTextureImport_.slices.clear();
        activeTexSelectedSliceIdx_ = -1;
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_set_all_pivots", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_ || activeTextureImport_.slices.empty()) return false;
        const float px = std::clamp(static_cast<float>(payload.GetExtraDouble("pivotX", 0.5)), 0.0f, 1.0f);
        const float py = std::clamp(static_cast<float>(payload.GetExtraDouble("pivotY", 0.5)), 0.0f, 1.0f);
        for (auto& sl : activeTextureImport_.slices) {
            sl.pivotX = px;
            sl.pivotY = py;
        }
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Applied pivot (" + std::to_string(px) + ", " + std::to_string(py) + ") to all " +
            std::to_string(activeTextureImport_.slices.size()) + " slices");
        return true;
    });

    auto executeSliceNinePatch = [this, parseIntStr](std::string_view csvArgs, const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        int left = 8, right = 8, top = 8, bottom = 8;
        const std::string argStr = !csvArgs.empty() ? std::string(csvArgs) : payload.textPayload;
        if (!argStr.empty()) {
            int vals[4] = {8, 8, 8, 8};
            int idx = 0;
            std::size_t pos = 0u;
            while (pos <= argStr.size() && idx < 4) {
                const std::size_t cm = argStr.find(',', pos);
                const std::string_view part = (cm == std::string_view::npos) ? std::string_view(argStr).substr(pos) : std::string_view(argStr).substr(pos, cm - pos);
                bool ok = false;
                const int iv = parseIntStr(part, 0, ok);
                if (!ok) return false;
                vals[idx++] = iv;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            if (idx < 4) return false;
            left = vals[0]; right = vals[1]; top = vals[2]; bottom = vals[3];
        } else {
            left = static_cast<int>(payload.GetExtraInt("left", 8));
            right = static_cast<int>(payload.GetExtraInt("right", 8));
            top = static_cast<int>(payload.GetExtraInt("top", 8));
            bottom = static_cast<int>(payload.GetExtraInt("bottom", 8));
        }

        auto slices = SpriteSheetSlicer::SliceNinePatch(
            static_cast<int>(activeTextureW_),
            static_cast<int>(activeTextureH_),
            left, right, top, bottom, "slice9_");
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "Texture", "Rejected invalid 9-patch slice borders");
            return false;
        }
        activeTexNineL_ = left;
        activeTexNineR_ = right;
        activeTexNineT_ = top;
        activeTexNineB_ = bottom;
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.slices = std::move(slices);
        SyncAssetInspectorToUi();
        return true;
    };
    reg("texture_slice_nine_patch", [executeSliceNinePatch](const EditorCommandPayload& payload) {
        return executeSliceNinePatch("", payload);
    });
    reg("tex_slice_ninepatch", [executeSliceNinePatch](const EditorCommandPayload& payload) {
        return executeSliceNinePatch("", payload);
    });
    commandBus_.RegisterPrefixHandler("texture_slice_nine_patch:", [executeSliceNinePatch](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 25u) return false;
        return executeSliceNinePatch(cmdId.substr(25u), payload);
    });

    auto applyTextureImportSettings = [this, trimStr, parseFloatStr](std::string_view spec, const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_) return false;
        const std::string raw = !spec.empty() ? std::string(spec) : payload.textPayload;
        if (!raw.empty() && raw.find('=') != std::string::npos) {
            bool any = false;
            std::size_t pos = 0u;
            while (pos <= raw.size()) {
                const std::size_t sep = raw.find_first_of(",;", pos);
                const std::string_view seg = trimStr((sep == std::string_view::npos) ? std::string_view(raw).substr(pos) : std::string_view(raw).substr(pos, sep - pos));
                pos = (sep == std::string_view::npos) ? raw.size() + 1u : sep + 1u;
                const std::size_t eq = seg.find('=');
                if (eq == std::string_view::npos) continue;
                const std::string_view k = trimStr(seg.substr(0u, eq));
                const std::string_view v = trimStr(seg.substr(eq + 1u));
                if (k == "filter") {
                    activeTextureImport_.filter = (v == "nearest" || v == "Nearest") ? "nearest" : "linear";
                    any = true;
                } else if (k == "wrap") {
                    activeTextureImport_.wrap = (v == "clamp" || v == "Clamp") ? "clamp" : "repeat";
                    any = true;
                } else if (k == "srgb") {
                    activeTextureImport_.srgb = (v == "1" || v == "true" || v == "True");
                    any = true;
                } else if (k == "ppu") {
                    bool ok = false;
                    const float ppu = parseFloatStr(v, 100.0f, ok);
                    if (ok && ppu > 0.0f) {
                        activeTextureImport_.pixelsPerUnit = ppu;
                        any = true;
                    }
                }
            }
            if (any) SyncAssetInspectorToUi();
            return any;
        }
        if (payload.propPath == "filter") {
            activeTextureImport_.filter = (payload.textPayload == "nearest" || payload.textPayload == "Nearest") ? "nearest" : "linear";
        } else if (payload.propPath == "wrap") {
            activeTextureImport_.wrap = (payload.textPayload == "clamp" || payload.textPayload == "Clamp") ? "clamp" : "repeat";
        } else if (payload.propPath == "srgb") {
            activeTextureImport_.srgb = payload.boolVal;
        } else if (payload.propPath == "ppu") {
            if (payload.floatVal > 0.0f && std::isfinite(payload.floatVal)) {
                activeTextureImport_.pixelsPerUnit = payload.floatVal;
            }
        } else {
            return false;
        }
        SyncAssetInspectorToUi();
        return true;
    };
    reg("texture_set_import", [applyTextureImportSettings](const EditorCommandPayload& payload) {
        return applyTextureImportSettings("", payload);
    });
    reg("tex_set_import", [applyTextureImportSettings](const EditorCommandPayload& payload) {
        return applyTextureImportSettings("", payload);
    });
    commandBus_.RegisterPrefixHandler("texture_set_import:", [applyTextureImportSettings](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 19u) return false;
        return applyTextureImportSettings(cmdId.substr(19u), payload);
    });

    auto saveTextureImportHandler = [this](const EditorCommandPayload&) -> bool {
        if (!activeTextureLoaded_ || inspectedAssetPath_.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_);
        if (!rec) return false;
        const std::filesystem::path absPath = rec->absolutePath;
        const std::string relPath = rec->relativePath;
        const realscript::text::AssetGuid assetGuid = rec->guid;
        rec = nullptr;

        std::filesystem::path importPath = absPath;
        importPath += ".import";

        activeTextureImport_.guid = assetGuid.toString();
        if (activeTextureImport_.importer.empty()) activeTextureImport_.importer = "texture2d";
        if (activeTextureImport_.texW <= 0) activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        if (activeTextureImport_.texH <= 0) activeTextureImport_.texH = static_cast<int>(activeTextureH_);

        const std::string beforeText = ReadFileUtf8(importPath);
        std::string afterText = SpriteSheetSlicer::SerializeTextureImportToText(activeTextureImport_);
        if (!activeTextureImport_.slices.empty()) {
            afterText += "# @slice count=" + std::to_string(activeTextureImport_.slices.size()) +
                         " nine_slice=" + std::to_string(activeTexNineL_) + "," +
                         std::to_string(activeTexNineR_) + "," +
                         std::to_string(activeTexNineT_) + "," +
                         std::to_string(activeTexNineB_) + "\n";
        }
        const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
            "Save Texture .import (" + relPath + ")",
            beforeText,
            afterText,
            [importPath](const std::string& txt) {
                (void)WriteFileUtf8(importPath, txt);
            }));
        if (!ok) return false;
        transactionBus_.BreakCoalesceChain();

        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace();
        if (const AssetRecord* rescanned = assetDb_.FindByRelativePath(relPath)) {
            if (assetDb_.BakeAssetThumbnailToCache(rescanned->guid, nullptr)) {
                ++bakedThumbnailCount_;
            }
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();

        SyncAssetBrowserToUi();
        SyncAssetInspectorToUi();
        SyncTilemapPaletteToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Saved .import sidecar for " + relPath +
            " (" + std::to_string(activeTextureImport_.slices.size()) + " slices)");
        return true;
    };
    reg("texture_save_import", saveTextureImportHandler);
    reg("tex_save_import", saveTextureImportHandler);

    // Audio Preview & Audition
    reg("audio_preview_play", [this](const EditorCommandPayload&) {
        if (!activeAudioLoaded_ || inspectedAssetPath_.empty()) return false;
        if (activeAudioScrubNorm_ >= 0.99f) {
            activeAudioScrubNorm_ = 0.0f;
        }
        audioPreviewPlaying_ = true;
#ifdef _WIN32
        if (!config_.headless && !assetDb_.ProjectRoot().empty()) {
            const std::filesystem::path absWav = assetDb_.ProjectRoot() / U8Path(inspectedAssetPath_);
            std::error_code wec;
            if (std::filesystem::exists(absWav, wec)) {
                (void)PlaySoundW(absWav.wstring().c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
            }
        }
#endif
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Audio", "Auditioning audio: " + inspectedAssetPath_);
        return true;
    });
    reg("audio_preview_stop", [this](const EditorCommandPayload&) {
        audioPreviewPlaying_ = false;
#ifdef _WIN32
        if (!config_.headless) {
            (void)PlaySoundW(nullptr, nullptr, 0);
        }
#endif
        SyncAssetInspectorToUi();
        if (!inspectedAssetPath_.empty()) {
            AppendConsoleLog(ConsoleSeverity::Info, "Audio", "Stopped audio audition: " + inspectedAssetPath_);
        }
        return true;
    });
    reg("audio_preview_scrub", [this](const EditorCommandPayload& payload) {
        if (!activeAudioLoaded_) return false;
        const float rawPos = payload.extras.count("floatPayload")
            ? static_cast<float>(payload.GetExtraDouble("floatPayload", payload.floatVal))
            : payload.floatVal;
        activeAudioScrubNorm_ = std::isfinite(rawPos) ? std::clamp(rawPos, 0.0f, 1.0f) : 0.0f;
        (void)InvokeShellMethod(
            appHost_, "HostSetAudioScrubPosition",
            {aero::UnifiedValue{aero::FloatValue{activeAudioScrubNorm_}}});
        SyncAssetInspectorToUi();
        return true;
    });

    // Live Game/Preview Viewport Pointer Forwarding (for StandaloneUiPreviewRunner & External Runtime Host)
    auto forwardGamePointer = [this](bridge::ViewportInputEvent::Kind kind, const EditorCommandPayload& payload) {
        bridge::ViewportInputEvent ev{};
        ev.kind = kind;
        const bool hasPtr = payload.GetExtraBool("hasPointer", false) ||
                            std::fabs(payload.pointerX) > 1e-6f ||
                            std::fabs(payload.pointerY) > 1e-6f;
        ev.normX = hasPtr ? payload.pointerX : 0.5f;
        ev.normY = hasPtr ? payload.pointerY : 0.5f;
        ev.button = payload.button;
        ev.modifiers = static_cast<std::uint32_t>(payload.modifiers);
        ev.wheelDelta = payload.wheelDelta;
        if (xamlInlinePreviewActive_ && uiPreviewRunner_) {
            uiPreviewRunner_->SendPointerEvent(ev);
            RenderXamlPreviewViewportIfNeeded(true);
            for (const auto& item : uiPreviewRunner_->DrainLogs()) {
                ConsoleSeverity sev = ConsoleSeverity::Info;
                if (item.severity >= 2) sev = ConsoleSeverity::Error;
                else if (item.severity == 1) sev = ConsoleSeverity::Warn;
                AppendConsoleLog(sev, "UISandbox", item.message);
            }
            return true;
        }
        ActiveRuntimeBridge().SendPointerEvent(ev);
        RenderGameViewportAndPublishTexture();
        DrainRuntimeDiagnosticsToConsole();
        return true;
    };
    reg("game_viewport_pointer_down", [forwardGamePointer](const EditorCommandPayload& payload) {
        return forwardGamePointer(bridge::ViewportInputEvent::Kind::PointerDown, payload);
    });
    reg("game_viewport_pointer_move", [forwardGamePointer](const EditorCommandPayload& payload) {
        return forwardGamePointer(bridge::ViewportInputEvent::Kind::PointerMove, payload);
    });
    reg("game_viewport_pointer_up", [forwardGamePointer](const EditorCommandPayload& payload) {
        return forwardGamePointer(bridge::ViewportInputEvent::Kind::PointerUp, payload);
    });
    reg("game_viewport_wheel", [forwardGamePointer](const EditorCommandPayload& payload) {
        return forwardGamePointer(bridge::ViewportInputEvent::Kind::Wheel, payload);
    });

    // =========================================================================
    // Phase 8 / Workbench 2.0 Direct-Manipulation E2E Command Handlers
    // =========================================================================
    auto splitCsvViews = [trimStr](std::string_view raw) {
        std::vector<std::string_view> parts;
        std::size_t pos = 0u;
        while (pos <= raw.size()) {
            const std::size_t cm = raw.find(',', pos);
            const std::string_view seg = trimStr(
                (cm == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, cm - pos));
            parts.push_back(seg);
            if (cm == std::string_view::npos) break;
            pos = cm + 1u;
        }
        return parts;
    };

    // NodeGraph 2.0
    commandBus_.RegisterPrefixHandler("graph_rmb_search_create:", [this, trimStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 24u) return false;
        const std::string_view kind = trimStr(cmdId.substr(24u));
        if (kind.empty()) return false;
        const auto existingNodes = graphEditor_.BuildViewNodes();
        const std::size_t idx = existingNodes.size();
        const float nx = 140.0f + static_cast<float>((idx % 3u) * 140u);
        const float ny = 90.0f + static_cast<float>(((idx / 3u) % 2u) * 120u);
        const std::string addedId = graphEditor_.AddNode(kind, nx, ny);
        if (addedId.empty()) return false;
        transactionBus_.BreakCoalesceChain();
        selectedGraphNodeId_ = addedId;
        selectedGraphNodeIds_ = {addedId};
        if (!inspectorLocked_) {
            inspectorShowingGraphNode_ = true;
            inspectorShowingAsset_ = false;
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Graph", "RMB created node '" + addedId + "' (" + std::string(kind) + ")");
        return true;
    });

    commandBus_.RegisterPrefixHandler("graph_box_select:", [this, splitCsvViews, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 17u) return false;
        const auto parts = splitCsvViews(cmdId.substr(17u));
        if (parts.size() < 4u) return false;
        bool ok0 = false, ok1 = false, ok2 = false, ok3 = false;
        const float x0 = parseFloatStr(parts[0], 0.0f, ok0);
        const float y0 = parseFloatStr(parts[1], 0.0f, ok1);
        const float x1 = parseFloatStr(parts[2], 0.0f, ok2);
        const float y1 = parseFloatStr(parts[3], 0.0f, ok3);
        if (!ok0 || !ok1 || !ok2 || !ok3) return false;

        const float minX = std::min(x0, x1);
        const float maxX = std::max(x0, x1);
        const float minY = std::min(y0, y1);
        const float maxY = std::max(y0, y1);
        if (maxX - minX <= 1e-3f || maxY - minY <= 1e-3f) {
            selectedGraphNodeIds_.clear();
            selectedGraphNodeId_.clear();
            if (!inspectorLocked_) {
                inspectorShowingGraphNode_ = false;
            }
            SyncVisualGraphToUi();
            SyncInspectorToUi();
            return true;
        }

        std::vector<std::string> hitIds;
        for (const auto& vn : graphEditor_.BuildViewNodes()) {
            const float nw = 180.0f;
            const float nh = 90.0f;
            if (vn.x + nw >= minX && vn.x <= maxX && vn.y + nh >= minY && vn.y <= maxY) {
                hitIds.push_back(vn.id);
            }
        }
        selectedGraphNodeIds_ = std::move(hitIds);
        if (selectedGraphNodeIds_.empty()) {
            selectedGraphNodeId_.clear();
            if (!inspectorLocked_) inspectorShowingGraphNode_ = false;
        } else {
            if (selectedGraphNodeId_.empty() ||
                std::find(selectedGraphNodeIds_.begin(), selectedGraphNodeIds_.end(), selectedGraphNodeId_) == selectedGraphNodeIds_.end()) {
                selectedGraphNodeId_ = selectedGraphNodeIds_.front();
            }
            if (!inspectorLocked_) {
                inspectorShowingGraphNode_ = true;
                inspectorShowingAsset_ = false;
            }
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        return true;
    });

    reg("graph_pin_drag_connect", [this](const EditorCommandPayload& payload) {
        std::string fromNode = payload.graphFromNode;
        std::string toNode = payload.graphToNode;
        std::string fromPin = payload.graphFromPin;
        std::string toPin = payload.graphToPin;
        const auto viewNodes = graphEditor_.BuildViewNodes();
        if (viewNodes.size() < 2u) return false;

        if (fromNode.empty() || toNode.empty()) {
            const auto links = graphEditor_.BuildViewLinks();
            auto isPinConnected = [&](std::string_view dstId, std::string_view pinName) {
                for (const auto& l : links) {
                    if (l.toNodeId == dstId && l.toPin == pinName) return true;
                }
                return false;
            };
            auto isEdgeConnected = [&](std::string_view srcId, std::string_view dstId) {
                for (const auto& l : links) {
                    if (l.fromNodeId == srcId && l.toNodeId == dstId) return true;
                }
                return false;
            };

            std::vector<const VisualGraphViewNode*> srcCandidates;
            for (auto it = viewNodes.rbegin(); it != viewNodes.rend(); ++it) {
                if (it->outputs.empty()) continue;
                if (!selectedGraphNodeId_.empty() && it->id == selectedGraphNodeId_) {
                    srcCandidates.insert(srcCandidates.begin(), &(*it));
                } else {
                    srcCandidates.push_back(&(*it));
                }
            }
            for (const auto* src : srcCandidates) {
                for (auto dit = viewNodes.rbegin(); dit != viewNodes.rend(); ++dit) {
                    if (dit->id == src->id || dit->inputs.empty()) continue;
                    for (const auto& ip : dit->inputs) {
                        if (!isPinConnected(dit->id, ip)) {
                            fromNode = src->id;
                            fromPin = src->outputs.front();
                            toNode = dit->id;
                            toPin = ip;
                            break;
                        }
                    }
                    if (!toNode.empty()) break;
                }
                if (!toNode.empty()) break;
            }
            if (fromNode.empty() || toNode.empty()) {
                for (const auto* src : srcCandidates) {
                    for (const auto& dst : viewNodes) {
                        if (dst.id == src->id || dst.inputs.empty()) continue;
                        if (!isEdgeConnected(src->id, dst.id)) {
                            fromNode = src->id;
                            fromPin = src->outputs.front();
                            toNode = dst.id;
                            toPin = dst.inputs.front();
                            break;
                        }
                    }
                    if (!toNode.empty()) break;
                }
            }
            if (fromNode.empty() || toNode.empty()) {
                fromNode = viewNodes[viewNodes.size() - 2u].id;
                toNode = viewNodes[viewNodes.size() - 1u].id;
            }
        }

        if (fromPin.empty() || toPin.empty()) {
            for (const auto& vn : viewNodes) {
                if (vn.id == fromNode && fromPin.empty() && !vn.outputs.empty()) fromPin = vn.outputs.front();
                if (vn.id == toNode && toPin.empty() && !vn.inputs.empty()) toPin = vn.inputs.front();
            }
        }
        if (graphEditor_.ConnectPins(fromNode, fromPin, toNode, toPin, payload.graphLinkLabel)) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Connected " + fromNode + "." + fromPin + " -> " + toNode + "." + toPin);
            return true;
        }
        return false;
    });

    reg("graph_sync_inspector", [this](const EditorCommandPayload&) {
        const auto viewNodes = graphEditor_.BuildViewNodes();
        if ((selectedGraphNodeId_.empty() || !graphEditor_.HasNode(selectedGraphNodeId_)) && !viewNodes.empty()) {
            selectedGraphNodeId_ = viewNodes.front().id;
            selectedGraphNodeIds_ = {selectedGraphNodeId_};
        }
        if (!selectedGraphNodeId_.empty() && !inspectorLocked_) {
            inspectorShowingGraphNode_ = true;
            inspectorShowingAsset_ = false;
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        return true;
    });

    // Sequencer 2.0
    commandBus_.RegisterPrefixHandler("seq_scrub_playhead:", [this, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 19u) return false;
        bool ok = false;
        const float reqT = parseFloatStr(cmdId.substr(19u), 0.0f, ok);
        if (!ok) return false;
        const double dur = sequencerEditor_.Clip().Duration();
        double clamped = std::max(0.0, static_cast<double>(reqT));
        if (dur > 0.0) {
            clamped = std::min(clamped, dur);
        } else {
            clamped = 0.0;
        }
        sequencerEditor_.Seek(
            clamped,
            [this](std::uint64_t eid, std::string_view path, float val) {
                ApplyTimelineSampleToSchema(eid, path, val);
            });
        SyncInspectorToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        return true;
    });

    commandBus_.RegisterPrefixHandler("seq_zoom_timeline:", [this, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 18u) return false;
        bool ok = false;
        const float rawZoom = parseFloatStr(cmdId.substr(18u), 1.0f, ok);
        if (!ok) return false;
        const float clampedZoom = std::clamp(rawZoom, 0.1f, 20.0f);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetSequencerZoom",
                {aero::UnifiedValue{static_cast<double>(clampedZoom)}});
        }
        SyncSequencerToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("seq_box_select_keys:", [this, splitCsvViews, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 20u) return false;
        const auto parts = splitCsvViews(cmdId.substr(20u));
        if (parts.size() < 2u) return false;
        bool ok0 = false, ok1 = false;
        double t0 = static_cast<double>(parseFloatStr(parts[0], 0.0f, ok0));
        double t1 = static_cast<double>(parseFloatStr(parts[1], 0.0f, ok1));
        if (!ok0 || !ok1) return false;
        if (t0 > t1) std::swap(t0, t1);

        selectedSequencerKeys_.clear();
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        for (std::size_t ti = 0u; ti < tracks.size(); ++ti) {
            for (std::size_t ki = 0u; ki < tracks[ti].keys.size(); ++ki) {
                const double kt = tracks[ti].keys[ki].time;
                if (kt >= t0 - 1e-4 && kt <= t1 + 1e-4) {
                    selectedSequencerKeys_.push_back(KeyframeRef{ti, ki});
                }
            }
        }
        SyncSequencerToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("seq_drag_selected_keys:", [this, splitCsvViews, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 23u || selectedSequencerKeys_.empty()) return false;
        const auto parts = splitCsvViews(cmdId.substr(23u));
        bool dtOk = false;
        const double dt = static_cast<double>(parseFloatStr(parts[0], 0.0f, dtOk));
        if (!dtOk) return false;
        float dv = 0.0f;
        if (parts.size() >= 2u && !parts[1].empty()) {
            bool dvOk = false;
            dv = parseFloatStr(parts[1], 0.0f, dvOk);
            if (!dvOk) return false;
        }
        std::vector<KeyframeRef> remapped;
        const bool ok = sequencerEditor_.MoveFloatKeys(selectedSequencerKeys_, dt, dv, "", &remapped);
        if (!ok) return false;
        if (!remapped.empty()) {
            selectedSequencerKeys_ = std::move(remapped);
        }
        transactionBus_.BreakCoalesceChain();
        sequencerEditor_.Seek(
            sequencerEditor_.CurrentTime(),
            [this](std::uint64_t eid, std::string_view path, float val) {
                ApplyTimelineSampleToSchema(eid, path, val);
            });
        SyncSequencerToUi();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("seq_copy_selected_keys", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const auto refs = parseKeyframeRefs(payload);
        if (refs.empty()) return false;
        std::vector<std::pair<std::size_t, std::size_t>> pairs;
        pairs.reserve(refs.size());
        for (const auto& r : refs) pairs.emplace_back(r.trackIdx, r.keyIdx);
        return sequencerEditor_.CopyKeys(pairs) > 0u;
    });

    commandBus_.RegisterPrefixHandler("seq_drag_bezier_tangent:", [this, splitCsvViews, parseIntStr, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 24u) return false;
        const auto parts = splitCsvViews(cmdId.substr(24u));
        if (parts.size() < 3u) return false;
        bool kOk = false, vOk = false;
        const int keyIdxInt = parseIntStr(parts[0], -1, kOk);
        const float val = parseFloatStr(parts[2], 0.0f, vOk);
        if (!kOk || !vOk || keyIdxInt < 0) return false;
        const std::string_view side = parts[1];
        if (side != "in" && side != "out") return false;

        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        const std::size_t ti = activeSequencerTrackIdx_;
        const std::size_t ki = static_cast<std::size_t>(keyIdxInt);
        if (ti >= tracks.size() || ki >= tracks[ti].keys.size()) return false;
        const auto& k = tracks[ti].keys[ki];
        const float newIn = (side == "in") ? val : k.inTangent;
        const float newOut = (side == "out") ? val : k.outTangent;
        if (!sequencerEditor_.SetKeyTangents(ti, ki, newIn, newOut, KeyframeInterpMode::CubicBezier)) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncSequencerToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    // Tilemap Prefix Handlers (stamp selection & direct cell paint)
    commandBus_.RegisterPrefixHandler("tilemap_palette_select_stamp:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        if (IsTilemapEditingLocked()) return false;
        if (cmdId.size() <= 29u) return false;
        const std::string_view args = cmdId.substr(29u);
        int vals[4] = {0, 0, 1, 1};
        int vi = 0;
        std::size_t pos = 0u;
        while (pos <= args.size() && vi < 4) {
            const std::size_t cm = args.find(',', pos);
            const std::string tok(cm == std::string_view::npos ? args.substr(pos) : args.substr(pos, cm - pos));
            if (!tok.empty()) vals[vi++] = std::atoi(tok.c_str());
            if (cm == std::string_view::npos) break;
            pos = cm + 1u;
        }
        if (vi < 2) return false;
        const TilemapDocInfo info = (selectedEntityId_ != 0u) ? ReadTilemapDocInfo(schemaDoc_, selectedEntityId_) : TilemapDocInfo{};
        const int gCols = std::max(1, info.present ? info.tilesetCols : 4);
        const int c0 = std::max(0, vals[0]);
        const int r0 = std::max(0, vals[1]);
        const int sCols = std::max(1, vals[2]);
        const int sRows = std::max(1, vals[3]);
        std::string csv;
        for (int r = 0; r < sRows; ++r) {
            for (int c = 0; c < sCols; ++c) {
                if (!csv.empty()) csv.push_back(',');
                csv += std::to_string(1 + (r0 + r) * gCols + (c0 + c));
            }
        }
        tilemapActiveTileId_ = 1 + r0 * gCols + c0;
        tilemapStampCols_ = sCols;
        tilemapStampRows_ = sRows;
        tilemapStampCsv_ = std::move(csv);
        tilemapBrushEnabled_ = true;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    commandBus_.RegisterPrefixHandler("tilemap_paint_cell:", [handlePaintCellCmd](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 19u) return false;
        return handlePaintCellCmd(cmdId.substr(19u), payload);
    });

    // XAML Designer 2.0 Direct Manipulation & Live Edit
    reg("xaml_toggle_alignment_guides", [this](const EditorCommandPayload&) {
        xamlAlignmentGuidesEnabled_ = !xamlAlignmentGuidesEnabled_;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("xaml_palette_drag_drop:", [this, splitCsvViews, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 23u) return false;
        const auto parts = splitCsvViews(cmdId.substr(23u));
        if (parts.size() < 3u || parts[0].empty()) return false;
        bool okX = false, okY = false;
        const float lx = parseFloatStr(parts[1], 0.0f, okX);
        const float ly = parseFloatStr(parts[2], 0.0f, okY);
        if (!okX || !okY) return false;

        RefreshXamlVisualBounds();
        const std::size_t beforeCount = xamlController_.Dom().ElementCount();
        if (!xamlController_.InsertPaletteControlAt(lx, ly, parts[0])) return false;
        transactionBus_.BreakCoalesceChain();
        if (xamlController_.Dom().ElementCount() > beforeCount) {
            const auto& els = xamlController_.Dom().Elements();
            if (!els.empty()) xamlController_.SelectElement(els.back().id);
        }
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("xaml_handle_drag_resize:", [this, splitCsvViews, parseIntStr, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 24u) return false;
        const auto parts = splitCsvViews(cmdId.substr(24u));
        if (parts.size() < 3u) return false;
        bool okH = false, okDx = false, okDy = false;
        const int handleIdx = parseIntStr(parts[0], -999, okH);
        const float dx = parseFloatStr(parts[1], 0.0f, okDx);
        const float dy = parseFloatStr(parts[2], 0.0f, okDy);
        if (!okH || !okDx || !okDy || handleIdx < -1 || handleIdx > 7) return false;

        RefreshXamlVisualBounds();
        if (!xamlController_.ResizeOrMoveSelectedElement(dx, dy, handleIdx, "", xamlAlignmentGuidesEnabled_, 800.0f, 600.0f)) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        xamlController_.ClearAlignmentGuides();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("xaml_apply_live_edit:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 21u) return false;
        const std::string liveText(cmdId.substr(21u));
        aero::XamlDomDocument probeDom;
        std::string parseErr;
        if (!aero::XamlDomDocument::Parse(liveText, probeDom, &parseErr)) {
            AppendConsoleLog(
                ConsoleSeverity::Error,
                "XAML",
                parseErr.empty() ? "Malformed XAML syntax in live edit" : parseErr);
            return false;
        }
        std::string loadErr;
        if (!xamlController_.LoadSource(liveText, &loadErr)) {
            AppendConsoleLog(
                ConsoleSeverity::Error,
                "XAML",
                loadErr.empty() ? "Failed to apply XAML live edit" : loadErr);
            return false;
        }
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("anim2d_select_part", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::int64_t idx = payload.GetExtraInt("partIndex", 0);
        const std::string kindStr = payload.GetExtraString("kind");
        if (kindStr == "Actor2D" || kindStr == "ActorRoot" || idx == 0) {
            anim2dCanvasKind_ = "actor";
            anim2dSelectedFocusKind_ = "actor";
            (void)motionEditor_.SelectNode(0u);
        }
        inspectorShowingMotionState_ = false;
        SyncMotionToUi();
        return true;
    });

    reg("atlas_slicer_apply", [this](const EditorCommandPayload& payload) {
        std::string texPath = payload.GetExtraString("texPath", activeAtlasSlicerTexPath_);
        if (texPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(texPath);
        if (!rec) return false;
        const SoftwareViewportTexCacheEntry* cached = LoadCachedViewportTexture(texPath);
        if (!cached || !cached->img.Valid() || cached->img.width == 0u || cached->img.height == 0u) return false;
        TextureImportSettings imp = cached->imp;
        imp.guid = rec->guid.toString();
        if (imp.importer.empty()) imp.importer = "texture2d";
        imp.texW = static_cast<int>(cached->img.width);
        imp.texH = static_cast<int>(cached->img.height);
        const std::string mode = payload.GetExtraString("mode", "grid");
        std::vector<SpriteSliceRect> slices;
        if (mode == "auto") {
            const int alphaT = std::clamp(static_cast<int>(payload.GetExtraInt("alpha", 10)), 0, 254);
            slices = SpriteSheetSlicer::AutoSliceByAlpha(cached->img.rgba.data(), imp.texW, imp.texH, static_cast<std::uint8_t>(alphaT), 4, 1, "slice_");
        } else if (mode == "cell") {
            const int cw = std::max(4, static_cast<int>(payload.GetExtraInt("cellW", 32)));
            const int ch = std::max(4, static_cast<int>(payload.GetExtraInt("cellH", 32)));
            const int pad = std::max(0, static_cast<int>(payload.GetExtraInt("pad", 0)));
            const int margin = std::max(0, static_cast<int>(payload.GetExtraInt("margin", 0)));
            slices = SpriteSheetSlicer::SliceByCellSize(imp.texW, imp.texH, cw, ch, pad, margin, 0, 0, true, cached->img.rgba.data(), 10u, "slice_");
        } else {
            const int cols = std::clamp(static_cast<int>(payload.GetExtraInt("cols", 4)), 1, 128);
            const int rows = std::clamp(static_cast<int>(payload.GetExtraInt("rows", 4)), 1, 128);
            const int pad = std::max(0, static_cast<int>(payload.GetExtraInt("pad", 0)));
            const int margin = std::max(0, static_cast<int>(payload.GetExtraInt("margin", 0)));
            imp.gridCols = cols;
            imp.gridRows = rows;
            slices = SpriteSheetSlicer::SliceGrid(imp.texW, imp.texH, cols, rows, pad, margin, "slice_");
        }
        if (slices.empty()) return false;
        imp.slices = std::move(slices);
        std::filesystem::path importPath = rec->absolutePath;
        importPath += ".import";
        const std::string beforeText = ReadFileUtf8(importPath);
        const std::string afterText = SpriteSheetSlicer::SerializeTextureImportToText(imp);
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Slice Atlas " + rec->relativePath, beforeText, afterText,
                [importPath](const std::string& txt) { (void)WriteFileUtf8(importPath, txt); }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsAnim2d()) {
            SyncAnim2dAtlasSlicesToUi();
            (void)RenderMotionViewportAndPublishTexture();
        } else {
            SyncInspectorToUi();
            RenderSceneViewportAndPublishTexture();
        }
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("scene_pick_sprite_slice", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Scene) return false;
        const auto targets = EffectiveInspectorEntityIds();
        if (targets.size() != 1u) return false;
        const auto target = targets.front();
        if (payload.entityId != 0u && payload.entityId != target) return false;
        const auto slices = DecodeAtlasSliceSelection(payload);
        if (slices.size() != 1u) return false;
        const auto* tn = schemaDoc_.FindTreeNode(target);
        if (!tn || (!NodeHasCardId(tn, "Sprite2D") && !NodeHasCardId(tn, "SpriteRenderer2D"))) return false;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        const std::string spC = NodeHasCardId(tn, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
        if (!activeAtlasSlicerTexPath_.empty() && working.GetPropertyValue(target, spC, "TexturePath").empty()) {
            (void)working.SetPropertyDirectWithoutUndo(target, spC, "TexturePath", activeAtlasSlicerTexPath_);
        }
        (void)working.SetPropertyDirectWithoutUndo(target, spC, "SliceName", slices.front());
        const std::string after = working.SerializeToText();
        if (before == after) return true;
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Pick Slice " + slices.front(), before, after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        return true;
    });
}

bool StudioWorkbenchSession::ApplySelectedTilemapCellEdit(std::string_view op, const EditorCommandPayload& payload) {
    if (IsTilemapEditingLocked() || selectedEntityId_ == 0u) return false;
    std::uint64_t effId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
    if (effId == 0u) effId = selectedEntityId_;
    TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
    if (!info.present || info.isGridEntity) return false;

    if (payload.extras.count("tx") && payload.extras.count("ty")) {
        tilemapEditCellTx_ = static_cast<int>(payload.GetExtraInt("tx", tilemapEditCellTx_));
        tilemapEditCellTy_ = static_cast<int>(payload.GetExtraInt("ty", tilemapEditCellTy_));
        tilemapHasEditCell_ = true;
    }
    if (!tilemapHasEditCell_) return false;
    const int tx = tilemapEditCellTx_;
    const int ty = tilemapEditCellTy_;

    if (op == "inspect_tile") {
        int curTid = 0;
        std::uint32_t curFlg = 0u;
        const int effLayer = info.isLayerEntity ? 0 : std::clamp(tilemapActiveLayer_, 0, std::max(0, info.layerCount - 1));
        ReadTilemapLayerCellAndFlags(schemaDoc_, effId, effLayer, info.width, info.height, tx, ty, curTid, curFlg);
        if (curTid <= 0) return false;
        EditorCommandPayload insp{};
        insp.extras["activeTileId"] = std::to_string(curTid);
        insp.extras["tileIds"] = std::to_string(curTid);
        insp.extras["stampCols"] = "1";
        insp.extras["stampRows"] = "1";
        return ExecuteCommand("tilemap_inspect_tile", insp);
    }

    if (IsNodeOrAncestorLocked(schemaDoc_, effId)) return false;

    const bool convertDerivedToManual = (info.isLayerEntity && info.layerMode == 1);

    if (!info.isLayerEntity) {
        if (op == "clear_cell") {
            return PaintTilemapCellsAtGrid(effId, tilemapActiveLayer_, tx, ty, 1, true);
        }
        if (op == "apply_brush_tile") {
            return PaintTilemapCellsAtGrid(effId, tilemapActiveLayer_, tx, ty, 0, true);
        }
        return false;
    }

    int curTid = 0;
    std::uint32_t curFlg = 0u;
    ReadTilemapLayerCellAndFlags(schemaDoc_, effId, 0, info.width, info.height, tx, ty, curTid, curFlg);

    const std::string npKey = NavPolyPropKey(tx, ty);
    const std::string rawPoly = schemaDoc_.GetPropertyValue(effId, "TilemapLayer", npKey);
    NavCellPolyData polyData{};
    const bool hadPoly = !rawPoly.empty() && ParseNavPolyValue(rawPoly, polyData);
    int curShape = hadPoly ? 5 : TileCellFlagBits::NavShape(curFlg);
    bool curInv = hadPoly ? polyData.invert : TileCellFlagBits::NavInvert(curFlg);
    bool curFlipH = TileCellFlagBits::FlipH(curFlg);
    bool curFlipV = TileCellFlagBits::FlipV(curFlg);
    int curRot = TileCellFlagBits::Rot90(curFlg);
    int curElev = TileCellFlagBits::Elevation(curFlg);
    int curSrc = TileCellFlagBits::SourceId(curFlg);

    int nextTid = curTid;
    int nextShape = curShape;
    bool nextInv = curInv;
    bool nextFlipH = curFlipH;
    bool nextFlipV = curFlipV;
    int nextRot = curRot;
    int nextElev = curElev;
    int nextSrc = curSrc;
    std::string nextPolyVal = rawPoly;
    bool writePoly = false;
    const bool isSemantic = (info.layerKind != 0 || info.layerMode == 2);

    if (op == "clear_cell") {
        nextTid = 0;
        nextShape = 0;
        nextInv = false;
        nextFlipH = false;
        nextFlipV = false;
        nextRot = 0;
        nextElev = 0;
        nextSrc = 0;
        nextPolyVal.clear();
        writePoly = hadPoly;
    } else if (op == "set_value") {
        const int val = static_cast<int>(payload.GetExtraInt("value", 1));
        if (val <= 0) {
            nextTid = 0;
            nextShape = 0;
            nextInv = false;
            nextPolyVal.clear();
            writePoly = hadPoly;
        } else if (val == 1) {
            nextTid = 1;
            nextInv = false;
            tilemapActiveTileId_ = 1;
            tilemapNavInvert_ = false;
            if (curTid <= 0) {
                nextShape = std::clamp(tilemapNavShape_, 0, 5);
                nextFlipH = tilemapPlaceFlipH_;
                nextFlipV = tilemapPlaceFlipV_;
                nextRot = tilemapPlaceRot90_ & 3;
            }
            if (hadPoly && polyData.invert) {
                polyData.invert = false;
                nextPolyVal = FormatNavPolyValue(polyData);
                writePoly = true;
            }
        } else {
            tilemapActiveTileId_ = 2;
            if (info.layerMode == 2 || info.layerKind == 5) {
                nextTid = 2;
                if (curTid <= 0) {
                    nextShape = std::clamp(tilemapNavShape_, 0, 5);
                    nextFlipH = tilemapPlaceFlipH_;
                    nextFlipV = tilemapPlaceFlipV_;
                    nextRot = tilemapPlaceRot90_ & 3;
                }
                nextInv = (nextShape != 0) || hadPoly;
                if (hadPoly && !polyData.invert) {
                    polyData.invert = true;
                    nextPolyVal = FormatNavPolyValue(polyData);
                    writePoly = true;
                }
            } else {
                if (curShape != 0 || hadPoly) {
                    nextTid = 1;
                    nextInv = true;
                    if (hadPoly) {
                        polyData.invert = true;
                        nextPolyVal = FormatNavPolyValue(polyData);
                        writePoly = true;
                    }
                } else {
                    nextTid = 0;
                    nextShape = 0;
                    nextInv = false;
                }
            }
        }
    } else if (op == "set_shape") {
        const int sh = std::clamp(static_cast<int>(payload.GetExtraInt("navShape", 0)), 0, 5);
        tilemapNavShape_ = sh;
        nextShape = sh;
        if (nextTid <= 0) {
            nextTid = (info.layerMode == 2 && tilemapActiveTileId_ == 2) ? 2 : 1;
        }
        if (sh == 5) {
            if (!hadPoly) {
                bool invOut = curInv;
                const auto pts = ReadCellEffectiveNavPolygon(schemaDoc_, effId, tx, ty, curFlg, invOut);
                polyData = NavCellPolyData{};
                polyData.tx = tx;
                polyData.ty = ty;
                polyData.invert = invOut || tilemapNavInvert_ || (info.layerMode == 2 && nextTid == 2);
                for (const auto& pt : pts) {
                    polyData.normVerts.push_back(pt.x);
                    polyData.normVerts.push_back(pt.y);
                }
                nextPolyVal = FormatNavPolyValue(polyData);
                writePoly = true;
                nextInv = polyData.invert;
            }
            nextFlipH = false;
            nextFlipV = false;
            nextRot = 0;
        } else if (hadPoly) {
            nextPolyVal.clear();
            writePoly = true;
        }
    } else if (op == "rotate_90") {
        tilemapPlaceRot90_ = (tilemapPlaceRot90_ + 1) & 3;
        if (nextTid <= 0) nextTid = 1;
        if (hadPoly) {
            for (std::size_t vi = 0u; vi + 1u < polyData.normVerts.size(); vi += 2u) {
                const float ox = polyData.normVerts[vi];
                const float oy = polyData.normVerts[vi + 1u];
                polyData.normVerts[vi] = oy;
                polyData.normVerts[vi + 1u] = 1.0f - ox;
            }
            nextPolyVal = FormatNavPolyValue(polyData);
            writePoly = true;
        } else {
            nextRot = (curRot + 1) & 3;
        }
    } else if (op == "flip_h") {
        tilemapPlaceFlipH_ = !tilemapPlaceFlipH_;
        if (nextTid <= 0) nextTid = 1;
        if (hadPoly) {
            for (std::size_t vi = 0u; vi + 1u < polyData.normVerts.size(); vi += 2u) {
                polyData.normVerts[vi] = 1.0f - polyData.normVerts[vi];
            }
            nextPolyVal = FormatNavPolyValue(polyData);
            writePoly = true;
        } else {
            nextFlipH = !curFlipH;
        }
    } else if (op == "flip_v") {
        tilemapPlaceFlipV_ = !tilemapPlaceFlipV_;
        if (nextTid <= 0) nextTid = 1;
        if (hadPoly) {
            for (std::size_t vi = 0u; vi + 1u < polyData.normVerts.size(); vi += 2u) {
                polyData.normVerts[vi + 1u] = 1.0f - polyData.normVerts[vi + 1u];
            }
            nextPolyVal = FormatNavPolyValue(polyData);
            writePoly = true;
        } else {
            nextFlipV = !curFlipV;
        }
    } else if (op == "toggle_invert") {
        tilemapNavInvert_ = !tilemapNavInvert_;
        if (nextTid <= 0) nextTid = 1;
        nextInv = !curInv;
        if (hadPoly) {
            polyData.invert = nextInv;
            nextPolyVal = FormatNavPolyValue(polyData);
            writePoly = true;
        }
        if (info.layerMode == 2) {
            nextTid = nextInv ? 2 : 1;
        }
    } else if (op == "apply_brush_tile") {
        nextTid = std::max(1, tilemapActiveTileId_);
        nextFlipH = tilemapPlaceFlipH_;
        nextFlipV = tilemapPlaceFlipV_;
        nextRot = tilemapPlaceRot90_ & 3;
        nextElev = tilemapPlaceElevation_;
        nextSrc = tilemapActiveSourceId_;
        nextShape = isSemantic ? std::clamp(tilemapNavShape_, 0, 4) : 0;
        nextInv = isSemantic && tilemapNavInvert_;
        if (hadPoly) {
            nextPolyVal.clear();
            writePoly = true;
        }
    } else {
        return false;
    }

    const std::uint32_t nextFlg = (nextTid > 0)
        ? TileCellFlagBits::PackWithNav(nextFlipH, nextFlipV, static_cast<std::uint8_t>(nextRot & 3), nextElev, nextSrc, nextShape, nextInv)
        : 0u;

    BeginTilemapChunkStroke();
    auto* deltas = &tilemapStrokeDeltas_;
    if (convertDerivedToManual) {
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", "LayerMode", "Manual");
    }
    const int cx = FloorDiv16(tx), cy = FloorDiv16(ty);
    const std::string chunkKey = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
    TileChunk16Data ch{};
    ch.cx = cx;
    ch.cy = cy;
    const std::string rawCh = schemaDoc_.GetPropertyValue(effId, "TilemapLayer", chunkKey);
    if (!rawCh.empty()) {
        (void)ParseTilemapChunkValue(rawCh, ch);
    } else {
        const std::size_t denseTotal = static_cast<std::size_t>(info.width) * static_cast<std::size_t>(info.height);
        if (denseTotal <= 65536u) {
            const std::vector<int> dg = ReadTilemapLayerCells(schemaDoc_, effId, 0, static_cast<int>(denseTotal));
            for (int ly = 0; ly < 16; ++ly) {
                const int gy = cy * 16 + ly;
                if (gy < 0 || gy >= info.height) continue;
                for (int lx = 0; lx < 16; ++lx) {
                    const int gx = cx * 16 + lx;
                    if (gx < 0 || gx >= info.width) continue;
                    ch.tileIds[static_cast<std::size_t>(ly * 16 + lx)] = dg[static_cast<std::size_t>(gy * info.width + gx)];
                }
            }
        }
    }
    const std::size_t ci = static_cast<std::size_t>(FloorMod16(ty) * 16 + FloorMod16(tx));
    ch.tileIds[ci] = nextTid;
    ch.flags[ci] = nextFlg;
    (void)RecordTilemapStrokeProp(
        schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
        deltas, effId, "TilemapLayer", chunkKey, FormatTilemapChunkValue(ch));

    const std::size_t denseTotal = static_cast<std::size_t>(info.width) * static_cast<std::size_t>(info.height);
    if (denseTotal <= 65536u && tx >= 0 && tx < info.width && ty >= 0 && ty < info.height) {
        std::vector<int> dg = ReadTilemapLayerCells(schemaDoc_, effId, 0, static_cast<int>(denseTotal));
        if (dg.size() == denseTotal) {
            dg[static_cast<std::size_t>(ty * info.width + tx)] = nextTid;
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, effId, "TilemapLayer", "Cells", EncodeTilemapRle64(dg));
        }
    }
    if (writePoly) {
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", npKey, nextPolyVal);
    }
    ReevaluateDerivedTilemapLayers(effId);
    CommitTilemapChunkStroke("Edit Selected Tilemap Cell");
    lastSoftwareSceneHash_ = 0u;
    SyncSceneViewportOverlaysToUi();
    SyncHardwareGizmosToUi();
    RenderSceneViewportAndPublishTexture();
    SyncUndoHistoryToUi();
    SyncStatusBarToUi();
    return true;
}

bool StudioWorkbenchSession::ExecuteCommand(std::string_view cmd) {
    EditorCommandPayload payload{};
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        aero::UnifiedValue stagedVal{};
        std::string stagedStr;
        if (appHost_.InvokeScriptMethod(rootObj, "HostConsumeStagedPayload", {}, &stagedVal) &&
            ReadUnifiedValueString(appHost_, stagedVal, stagedStr) &&
            !stagedStr.empty()) {
            (void)EditorCommandPayload::DecodeKeyValue(stagedStr, payload);
        }
    }
    return ExecuteCommand(cmd, payload);
}

bool StudioWorkbenchSession::ExecuteCommand(std::string_view cmd, const EditorCommandPayload& payload) {
    return commandBus_.Dispatch(cmd, payload);
}

bool StudioWorkbenchSession::ProcessPendingUiMailbox() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;

    aero::UnifiedValue cntVal{};
    std::int64_t count = 0;
    if (!appHost_.InvokeScriptMethod(rootObj, "HostQueuedCommandCount", {}, &cntVal) ||
        !cntVal.tryGetInt64(count) ||
        count <= 0) {
        return false;
    }

    struct QueuedRaw {
        std::string cmd;
        std::string encodedPayload;
    };
    std::vector<QueuedRaw> items;
    items.reserve(static_cast<std::size_t>(count));

    for (std::int64_t i = 0; i < count; ++i) {
        aero::UnifiedValue nameVal{};
        aero::UnifiedValue payloadVal{};
        std::string cmdName;
        std::string encodedPayload;
        if (appHost_.InvokeScriptMethod(rootObj, "HostGetQueuedCommandName", {aero::UnifiedValue{i}}, &nameVal)) {
            (void)ReadUnifiedValueString(appHost_, nameVal, cmdName);
        }
        if (appHost_.InvokeScriptMethod(rootObj, "HostGetQueuedCommandPayload", {aero::UnifiedValue{i}}, &payloadVal)) {
            (void)ReadUnifiedValueString(appHost_, payloadVal, encodedPayload);
        }
        if (!cmdName.empty()) {
            items.push_back(QueuedRaw{std::move(cmdName), std::move(encodedPayload)});
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearQueuedCommands");

    for (std::size_t idx = 0; idx < items.size(); ++idx) {
        if ((items[idx].cmd == "viewport_pointer_move" ||
             items[idx].cmd == "motion_viewport_pointer_move" ||
             items[idx].cmd == "sequencer_viewport_pointer_move" ||
             items[idx].cmd == "xaml_preview_pointer_move" ||
             items[idx].cmd == "motion_scrub_time" ||
             items[idx].cmd == "motion_scrub" ||
             items[idx].cmd == "sequencer_scrub_time" ||
             items[idx].cmd == "xaml_code_hover" ||
             items[idx].cmd == "code_hover") &&
            idx + 1u < items.size() &&
            items[idx + 1u].cmd == items[idx].cmd) {
            continue;
        }
        if (!commandBus_.HasHandler(items[idx].cmd)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "CommandBus", "Unregistered UI command: " + items[idx].cmd);
        }
        EditorCommandPayload payload{};
        if (!items[idx].encodedPayload.empty()) {
            (void)EditorCommandPayload::DecodeKeyValue(items[idx].encodedPayload, payload);
        }
        commandBus_.Enqueue(items[idx].cmd, std::move(payload));
    }

    return commandBus_.FlushQueue() > 0u;
}

void StudioWorkbenchSession::SyncBuildPublishStateToUi(bool runFreshValidation) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    if (runFreshValidation && !assetDb_.ProjectRoot().empty()) {
        (void)RunProjectValidation();
    }

    realscript::text::AssetGuid entryGuid = schemaDoc_.Guid();
    if (!entryGuid.valid() && !projectSettings_.startupScenePath.empty()) {
        if (const auto* r = assetDb_.FindByRelativePath(projectSettings_.startupScenePath)) {
            entryGuid = r->guid;
        }
    }
    if (!entryGuid.valid() && !activeXamlPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) {
            if (const auto* r = assetDb_.FindByRelativePath(ToUtf8GenericStr(rel))) {
                entryGuid = r->guid;
            }
        }
    }
    if (!entryGuid.valid() && !projectSettings_.startupXamlPath.empty()) {
        if (const auto* r = assetDb_.FindByRelativePath(projectSettings_.startupXamlPath)) {
            entryGuid = r->guid;
        }
    }

    int reachableCount = 0;
    if (!assetDb_.ProjectRoot().empty()) {
        const auto reachable = packager_.ComputeReachableAssets(entryGuid);
        reachableCount = static_cast<int>(
            !reachable.empty() ? reachable.size() : assetDb_.AllAssets().size());
    }

    const std::string projName = projectSettings_.projectName.empty()
        ? std::string("AeroGame")
        : projectSettings_.projectName;
    const std::string startupScene = !projectSettings_.startupScenePath.empty()
        ? projectSettings_.startupScenePath
        : (activeScenePath_.empty() ? std::string("") : RelativeProjectPath(activeScenePath_));
    const std::string startupXaml = !projectSettings_.startupXamlPath.empty()
        ? projectSettings_.startupXamlPath
        : (activeXamlPath_.empty() ? std::string("") : RelativeProjectPath(activeXamlPath_));

    std::string defaultOutDir = "build_export";
    if (!lastBuildOutputDir_.empty()) {
        defaultOutDir = !assetDb_.ProjectRoot().empty()
            ? RelativeProjectPath(lastBuildOutputDir_)
            : ToUtf8GenericStr(lastBuildOutputDir_);
    }

    std::string safeStem = projName;
    for (char& ch : safeStem) {
        if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-')) ch = '_';
    }
    if (safeStem.empty()) safeStem = "AeroGame";
    const std::string defaultExeName = safeStem + ".exe";

    const int errorCount = static_cast<int>(lastValidationReport_.errorCount);
    const int warnCount = static_cast<int>(lastValidationReport_.warningCount);

    (void)appHost_.InvokeScriptMethod(
        rootObj,
        "HostSetBuildPublishState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{projName}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{startupScene}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{startupXaml}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{defaultOutDir}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{defaultExeName}}},
         aero::UnifiedValue{static_cast<std::int64_t>(reachableCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(errorCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(warnCount)}});
}

} // namespace aero_studio
