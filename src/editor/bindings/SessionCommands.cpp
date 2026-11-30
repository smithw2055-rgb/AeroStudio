#include "SessionInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
#include <utility>
#include <vector>

namespace aero_studio {

using namespace detail;

void StudioWorkbenchSession::RegisterCoreCommands() {
    auto reg = [this](std::string id, EditorCommandHandler fn) {
        commandBus_.RegisterHandler(std::move(id), std::move(fn));
    };

    // Play Mode (StandaloneUiPreviewRunner or External Engine Host)
    reg("play", [this](const EditorCommandPayload&) {
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnBeforePlay);
        UpdateUiPreviewRunnerContext();
        std::string err;
        const bool ok = ActiveRuntimeBridge().Start(&err);
        if (ok) {
            AttachDebuggerToActiveRuntime();
            profiler_.ClearSnapshots();
            currentRewindSnapshotIndex_ = 0u;
            diffBaselineSnapshotIndex_ = 0u;
            lastSnapshotDiff_ = {};
            (void)profiler_.CaptureDocumentSnapshot(schemaDoc_, frameCounter_, 0.0, nullptr);
            if (profiler_.SnapshotCount() > 0u) {
                currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
            }
            if (gameMaximizeOnPlay_) {
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostOnPlayStartedMaximize");
                }
            }
            if (!HasExternalRuntimeConnected()) {
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostActivateDockPane",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"game_viewport"}}}});
                }
            }
            AppendConsoleLog(ConsoleSeverity::Info, "PlayMode",
                HasExternalRuntimeConnected() ? "Entered External Engine Play Mode" : "Entered Standalone UI Preview Play Mode");
            DrainRuntimeDiagnosticsToConsole();
            RenderGameViewportAndPublishTexture();
            SyncProfilerToUi();
            SyncDebuggerToUi();
        } else if (!err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "PlayMode", err);
        }
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return ok;
    });

    reg("pause", [this](const EditorCommandPayload&) {
        auto& rt = ActiveRuntimeBridge();
        rt.Pause(!rt.IsPaused());
        SyncGameViewportHudToUi();
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("step", [this](const EditorCommandPayload&) {
        ActiveRuntimeBridge().StepSingleFrame(1.0f / 60.0f);
        DrainRuntimeDiagnosticsToConsole();
        RenderGameViewportAndPublishTexture();
        SyncInspectorToUi();
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    });

    auto stopPlayHandler = [this](bool keepTweaks) {
        debugger_.DetachFromScriptRuntime();
        activeDebugExecutionLine_ = 0u;
        activeDebugSourcePath_.clear();
        lastDebugCallStack_.clear();
        lastDebugLocals_.clear();
        ActiveRuntimeBridge().Stop(keepTweaks);
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterPlay);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostOnPlayStoppedRestore");
        }
        if (!lastGraphRuntimeNodes_.empty() || !graphEditor_.ActiveRuntimeNodeIds().empty()) {
            graphEditor_.ClearLivePieHighlight();
            lastGraphRuntimeNodes_.clear();
            SyncVisualGraphToUi();
        }
        AppendConsoleLog(ConsoleSeverity::Info, "PlayMode",
            keepTweaks ? "Stopped Play Mode (kept session edits)" : "Stopped Play Mode");
        SyncDebuggerToUi();
        SyncGameViewportHudToUi();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("stop", [stopPlayHandler](const EditorCommandPayload&) { return stopPlayHandler(false); });
    reg("stop_keep", [stopPlayHandler](const EditorCommandPayload&) { return stopPlayHandler(true); });
    reg("toggle_play", [this](const EditorCommandPayload&) {
        return ExecuteCommand(ActiveRuntimeBridge().IsRunning() ? "stop" : "play", {});
    });

    // Undo / Redo
    auto syncAfterUndoRedo = [this]() {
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
        SyncInspectorToUi();
        SyncAssetBrowserToUi();
        SyncSequencerToUi();
        SyncVisualGraphToUi();
        if (xamlController_.SourceText() != lastSyncedXamlSource_) {
            SyncXamlDesignerToUi(true);
            UpdateUiPreviewRunnerContext();
        }
        SyncSceneViewportOverlaysToUi();
        SyncTilemapPaletteToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
    };

    reg("undo", [this, syncAfterUndoRedo](const EditorCommandPayload&) {
        const bool ok = transactionBus_.Undo();
        syncAfterUndoRedo();
        return ok;
    });

    reg("redo", [this, syncAfterUndoRedo](const EditorCommandPayload&) {
        const bool ok = transactionBus_.Redo();
        syncAfterUndoRedo();
        return ok;
    });

    // Viewport Overlays, Shading, Gizmos, Camera
    reg("toggle_2d_3d", [this](const EditorCommandPayload&) {
        cameraOrtho2D_ = !cameraOrtho2D_;
        SyncSceneViewportOverlaysToUi();
        SyncOrientationCubeToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("toggle_grid", [this](const EditorCommandPayload&) {
        drawWorldGrid_ = !drawWorldGrid_;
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
    reg("gizmo_translate", [this](const EditorCommandPayload&) { SetGizmoMode(StudioGizmoMode::Translate); return true; });
    reg("gizmo_rotate", [this](const EditorCommandPayload&) { SetGizmoMode(StudioGizmoMode::Rotate); return true; });
    reg("gizmo_scale", [this](const EditorCommandPayload&) { SetGizmoMode(StudioGizmoMode::Scale); return true; });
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
        return true;
    });
    reg("focus_selected", [this](const EditorCommandPayload&) { FocusCameraOnSelected(); return true; });
    reg("frame_all", [this](const EditorCommandPayload&) {
        cameraTarget_ = {0.0f, 0.5f, 0.0f};
        cameraPos_ = {0.0f, 4.0f, 9.5f};
        SyncOrientationCubeToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("cam_fly_fwd", [this](const EditorCommandPayload&) { cameraPos_.z -= 0.8f; cameraTarget_.z -= 0.8f; return true; });
    reg("cam_fly_back", [this](const EditorCommandPayload&) { cameraPos_.z += 0.8f; cameraTarget_.z += 0.8f; return true; });
    reg("cam_fly_left", [this](const EditorCommandPayload&) { cameraPos_.x -= 0.8f; cameraTarget_.x -= 0.8f; return true; });
    reg("cam_fly_right", [this](const EditorCommandPayload&) { cameraPos_.x += 0.8f; cameraTarget_.x += 0.8f; return true; });
    reg("cam_fly_up", [this](const EditorCommandPayload&) { cameraPos_.y += 0.8f; cameraTarget_.y += 0.8f; return true; });
    reg("cam_fly_down", [this](const EditorCommandPayload&) { cameraPos_.y -= 0.8f; cameraTarget_.y -= 0.8f; return true; });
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
        return true;
    });
    reg("save_layout", [this](const EditorCommandPayload&) { return SaveDockLayout(); });
    reg("reset_layout", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        (void)appHost_.InvokeScriptMethod(rootObj, "HostResetDockLayout");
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
    regPaneFocus("focus_pane_outliner", "outliner");
    regPaneFocus("focus_pane_inspector", "inspector");
    regPaneFocus("focus_pane_assets", "assets");
    regPaneFocus("focus_pane_viewport", "viewport");
    regPaneFocus("focus_pane_game_viewport", "game_viewport");
    regPaneFocus("focus_pane_script", "script");
    regPaneFocus("focus_pane_xaml", "xaml");
    regPaneFocus("focus_pane_console", "console");
    regPaneFocus("focus_pane_debugger", "debugger");
    regPaneFocus("focus_pane_profiler", "profiler");
    regPaneFocus("focus_pane_agraph", "agraph");
    regPaneFocus("focus_pane_sequencer", "sequencer");
    regPaneFocus("focus_pane_history", "history");
    regPaneFocus("focus_pane_validator", "validator");
    regPaneFocus("focus_pane_tilemap_palette", "tilemap_palette");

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
        consoleEntries_.clear();
        return true;
    });
    reg("show_about", [this](const EditorCommandPayload&) {
        AppendConsoleLog(ConsoleSeverity::Info, "AeroStudio", "AeroStudio Dual-Domain Workbench (Zero-RTTI AeroEngine + RealScript + AeroGUI2)");
        return true;
    });

    // Schema Node / Entity Creation
    auto regCreateEntity = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, cmd = cmdId](const EditorCommandPayload&) {
            std::string prefix = "Entity_";
            std::string extraCard;
            std::string meshPrim = "Cube";

            if (cmd == "create_empty") prefix = "Empty_";
            else if (cmd == "create_sprite") { prefix = "Sprite_"; extraCard = "SpriteRenderer2D"; }
            else if (cmd == "create_tilemap") { prefix = "Tilemap_"; extraCard = "Tilemap2D"; }
            else if (cmd == "create_camera") { prefix = "Camera_"; extraCard = "CameraComponent"; }
            else if (cmd == "create_light") { prefix = "Light_"; extraCard = "DirectionalLight3D"; }
            else if (cmd == "create_point_light") { prefix = "PointLight_"; extraCard = "PointLight3D"; }
            else if (cmd == "create_spot_light") { prefix = "SpotLight_"; extraCard = "SpotLight3D"; }
            else if (cmd == "create_world_env") { prefix = "WorldEnv_"; extraCard = "WorldEnvironment"; }
            else if (cmd == "create_audio_source") { prefix = "AudioSource_"; extraCard = "AudioSource"; }
            else {
                extraCard = "MeshRenderer3D";
                if (cmd == "create_sphere") { prefix = "Sphere_"; meshPrim = "Sphere"; }
                else if (cmd == "create_plane") { prefix = "Plane_"; meshPrim = "Plane"; }
                else { prefix = "Cube_"; meshPrim = "Cube"; }
            }

            const std::string before = schemaDoc_.SerializeToText();
            const std::string baseName = prefix + std::to_string(schemaDoc_.NodeCount() + 1u);
            const std::uint64_t newId = schemaDoc_.CreateNode(baseName, 0u);
            if (newId == 0u) return false;
            (void)transactionBus_.Undo();
            (void)schemaDoc_.ParseFromText(before, nullptr);

            // Re-apply cleanly into single undoable snapshot command
            const std::uint64_t createdId = schemaDoc_.CreateNode(baseName, 0u);
            (void)transactionBus_.Undo();
            (void)createdId;

            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
            (void)working.ParseFromText(before, nullptr);
            const std::uint64_t nid = working.CreateNode(baseName, 0u);
            if (nid == 0u) return false;
            if (!extraCard.empty()) {
                (void)working.AddComponentCard(nid, extraCard);
                if (extraCard == "MeshRenderer3D") {
                    (void)working.SetPropertyDirectWithoutUndo(nid, "MeshRenderer3D", "Primitive", meshPrim);
                }
            }
            const std::string after = working.SerializeToText();
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Create " + baseName, before, after,
                    [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = nid;
            selectedEntityIds_ = {nid};
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            SyncStatusBarToUi();
            return true;
        });
    };
    for (const char* createId : {
             "create_empty", "create_cube", "create_sphere", "create_plane",
             "create_camera", "create_light", "create_point_light", "create_spot_light",
             "create_world_env", "create_audio_source", "create_sprite", "create_tilemap"}) {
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
        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (const auto* tn = schemaDoc_.FindTreeNode(eid)) {
            const bool ok = schemaDoc_.SetNodeActive(eid, !tn->active);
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
        const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (eid == 0u || !schemaDoc_.NodeExists(eid)) return false;
        std::string trimmed = payload.textPayload;
        while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) trimmed.erase(trimmed.begin());
        while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
        if (trimmed.empty()) return false;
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
        auto nextNodes = schemaDoc_.Nodes();
        bool cleared = false;
        for (auto& nr : nextNodes) {
            if (nr.meta.nodeId == selectedEntityId_ && !nr.prefabOverriddenKeys.empty()) {
                nr.prefabOverriddenKeys.clear();
                cleared = true;
            }
        }
        if (!cleared) return false;
        schemaDoc_.ReplaceAllNodes(std::move(nextNodes));
        const std::string after = schemaDoc_.SerializeToText();
        (void)schemaDoc_.ParseFromText(before, nullptr);
        const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
            "Revert All Prefab Overrides", before, after,
            [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });

    reg("prefab_open_isolated", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_);
        if (!tn || !tn->isPrefabInstance || tn->prefabPath.empty()) return false;
        const auto* r = assetDb_.FindByRelativePath(tn->prefabPath);
        if (!r) return false;
        std::string isoText;
        if (assetDb_.EnterDocumentIsolation(schemaDoc_.SerializeToText(), r->guid, isoText, nullptr) &&
            schemaDoc_.ParseFromText(isoText, nullptr)) {
            inspectorLocked_ = false;
            lockedInspectorEntityIds_.clear();
            std::vector<bridge::SchemaTreeNode> tree;
            schemaDoc_.EnumerateTreeNodes(tree);
            selectedEntityId_ = tree.empty() ? 0u : tree.front().nodeId;
            selectedEntityIds_.clear();
            if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("connect_signal", [this](const EditorCommandPayload& payload) {
        if (payload.signalName.empty()) return false;
        AppendConsoleLog(ConsoleSeverity::Info, "Signals",
            "Registered signal listener hook for " + payload.signalName + " on entity #" + std::to_string(selectedEntityId_));
        return true;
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
        const std::string docPath = activeScriptPath_.generic_string();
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
        const std::string docPath = activeScriptPath_.generic_string();
        (void)langBridge_.OpenOrUpdateDocument(docPath, code);
        const std::string formatted = langBridge_.FormatDocumentText(docPath);
        if (!formatted.empty()) {
            scriptBuffersByPath_[docPath] = formatted;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetScriptBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{formatted}}}});
            AppendConsoleLog(ConsoleSeverity::Info, "LSP", "Formatted script: " + activeScriptPath_.filename().string());
            return true;
        }
        return false;
    });

    reg("code_hover", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid() || activeScriptPath_.empty()) return false;
        const int line0 = std::max(0, payload.codeLine);
        const int col0 = std::max(0, payload.codeCol);
        const auto hov = langBridge_.HoverAt(
            activeScriptPath_.generic_string(),
            static_cast<std::size_t>(line0),
            static_cast<std::size_t>(col0));
        if (hov.has_value() && !hov->contents.empty()) {
            lastCodeHoverText_ = FlattenSingleLine(hov->contents);
            const std::string bar = "Ln " + std::to_string(line0 + 1) + ", Col " + std::to_string(col0 + 1) +
                " | " + lastCodeHoverText_;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetCodeHoverText",
                {aero::UnifiedValue{aero::StringValue{std::string_view{bar}}}});
            return true;
        }
        lastCodeHoverText_.clear();
        const std::string bar = "Ln " + std::to_string(line0 + 1) + ", Col " + std::to_string(col0 + 1);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetCodeHoverText",
            {aero::UnifiedValue{aero::StringValue{std::string_view{bar}}}});
        return false;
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
                std::filesystem::path p(rawTarget);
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
        HandleViewportPointerDown(nx, ny, payload.button, payload.modifiers);
        return true;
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
        HandleViewportWheel(payload.wheelDelta);
        return true;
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
        if (payload.entityId == 0u) return false;
        SelectEntity(payload.entityId);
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

            const std::vector<std::uint64_t> targetIds = EffectiveInspectorEntityIds();
            if (targetIds.empty() || payload.propPath.empty()) return false;
            const std::string& propPath = payload.propPath;
            const std::size_t slash = propPath.find('/');
            if (slash == std::string::npos) return false;
            const std::string cardId = propPath.substr(0, slash);
            const std::string propKey = propPath.substr(slash + 1u);

            std::vector<std::uint64_t> editableIds;
            editableIds.reserve(targetIds.size());
            for (const auto id : targetIds) {
                if (const auto* tn = schemaDoc_.FindTreeNode(id)) {
                    if (tn->locked && propPath != "Entity/Locked") continue;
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
            } else if (kind == "layermask" || kind == "int" || kind == "int_range") {
                const std::int64_t iv = payload.extras.count("intVal")
                    ? payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))
                    : static_cast<std::int64_t>(std::lround(fv));
                formattedVal = std::to_string(iv);
            } else if (kind == "enum") {
                if (!textVal.empty()) {
                    formattedVal = textVal;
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

            const std::string mergeKey = "ui_inspector_" + propPath;
            const bool ok = schemaDoc_.ApplyMultiPropertyMutation(editableIds, cardId, propKey, formattedVal, mergeKey);

            if (ok && commitNow) {
                transactionBus_.BreakCoalesceChain();
                if (sequencerEditor_.IsAutoKeyEnabled() && cardId != "Entity") {
                    for (const auto eid : editableIds) {
                        (void)TryAutoKeyPropertyCommit(eid, propPath, fv);
                    }
                }
                if (cardId == "Entity") {
                    SyncOutlinerToUi();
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

        auto nextNodes = schemaDoc_.Nodes();
        bool reverted = false;
        for (auto& nr : nextNodes) {
            if (nr.meta.nodeId != tid) continue;
            if (nr.prefabOverriddenKeys.erase(payload.propPath) > 0u) {
                reverted = true;
            }
        }
        if (!reverted) return false;
        schemaDoc_.ReplaceAllNodes(std::move(nextNodes));
        transactionBus_.BreakCoalesceChain();
        autoSave_.MarkDirty();
        SyncInspectorToUi();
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
        }
        SyncStatusBarToUi();
        SyncProfilerToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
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
            if (std::filesystem::is_directory(assetDb_.ProjectRoot() / folder, ec)) {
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
            const std::filesystem::path absPath = rec ? rec->absolutePath : (assetDb_.ProjectRoot() / relPath);
            const auto allSources = GatherProjectScriptsAndGraphs();
            lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
            if (HasExternalRuntimeConnected()) {
                lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
            }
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
            const std::filesystem::path absDict = assetDb_.ProjectRoot() / relPath;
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
            const std::filesystem::path absPath = rec ? rec->absolutePath : (assetDb_.ProjectRoot() / relPath);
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
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string sceneName = "NewScene" + idxStr;
        const std::string relPath = resolveTargetFolderPrefix(payload, "scenes") + sceneName + ".ascene";
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool saved = assetDb_.CreateNewAsset(AssetKind::Scene, relPath, "3d", &guid, &err);
        if (saved) {
            if (assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (saved) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new scene: " + relPath);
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
            const std::filesystem::path oldFs(oldRel);
            const std::string oldExt = oldFs.extension().string();
            if (std::filesystem::path(newName).extension().empty() && !oldExt.empty()) {
                newName += oldExt;
            }
            const std::filesystem::path parent = oldFs.parent_path();
            newRel = parent.empty() ? newName : (parent.generic_string() + "/" + newName);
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
            newRel = std::filesystem::path(oldRel).filename().string();
        } else if (std::filesystem::path(dest).extension().empty()) {
            newRel = dest + "/" + std::filesystem::path(oldRel).filename().string();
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

    reg("open_asset", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        if (rec->kind == AssetKind::RealScript) {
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
            activeGraphPath_ = rec->absolutePath;
            std::string graphErr;
            if (graphEditor_.LoadFromFile(activeGraphPath_, &graphErr)) {
                graphEditor_.ClearLivePieHighlight();
                lastGraphRuntimeNodes_.clear();
                selectedGraphNodeId_.clear();
                selectedGraphNodeIds_.clear();
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                activeEditorMode_ = EditorContextMode::Graph;
                SyncVisualGraphToUi();
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"agraph"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
                SyncInspectorToUi();
                AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Opened visual graph: " + rec->relativePath);
                return true;
            }
            if (!graphErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Error, "Graph", graphErr);
            }
            return false;
        }
        if (rec->kind == AssetKind::Scene) {
            if (schemaDoc_.LoadFromFile(rec->absolutePath, nullptr)) {
                activeScenePath_ = rec->absolutePath;
                schemaDoc_.SetDocumentGuid(rec->guid);
                schemaDoc_.SetDocumentName(rec->absolutePath.stem().string());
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
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"viewport"}}}});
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
            std::string seqErr;
            if (sequencerEditor_.LoadFromFile(rec->absolutePath, &seqErr)) {
                activeSequencerPath_ = rec->absolutePath;
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                activeEditorMode_ = EditorContextMode::Sequencer;
                SyncSequencerToUi();
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"viewport"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"sequencer"}}}});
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
        if (rec->kind == AssetKind::Material ||
            rec->kind == AssetKind::Texture ||
            rec->kind == AssetKind::Audio ||
            rec->kind == AssetKind::MeshGltf) {
            if (!InspectAsset(rec->relativePath)) {
                return false;
            }
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"viewport"}}}});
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
        const std::string instName = rec->absolutePath.stem().string() + "_" + std::to_string(working.NodeCount() + 1u);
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
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec || rec->kind != AssetKind::Scene) return false;
        std::string isoText;
        if (assetDb_.EnterDocumentIsolation(schemaDoc_.SerializeToText(), rec->guid, isoText, nullptr) &&
            schemaDoc_.ParseFromText(isoText, nullptr)) {
            std::vector<bridge::SchemaTreeNode> tree;
            schemaDoc_.EnumerateTreeNodes(tree);
            selectedEntityId_ = tree.empty() ? 0u : tree.front().nodeId;
            selectedEntityIds_.clear();
            if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncAssetBrowserToUi();
            SyncSceneViewportOverlaysToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("exit_prefab_isolation", [this](const EditorCommandPayload&) {
        if (!assetDb_.IsInPrefabIsolation()) return false;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::string restoredText;
        const bool exited = assetDb_.ExitDocumentIsolation(schemaDoc_.SerializeToText(), true, restoredText, nullptr);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (exited && schemaDoc_.ParseFromText(restoredText, nullptr)) {
            std::vector<bridge::SchemaTreeNode> tree;
            schemaDoc_.EnumerateTreeNodes(tree);
            selectedEntityId_ = tree.empty() ? 0u : tree.front().nodeId;
            selectedEntityIds_.clear();
            if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncAssetBrowserToUi();
            SyncSceneViewportOverlaysToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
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
        const std::string pathKey = activeScriptPath_.generic_string();
        const bool added = debugger_.ToggleBreakpoint(pathKey, static_cast<std::size_t>(line1));
        SyncCodeBreakpointsToUi();
        SyncDebuggerToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Debugger",
            std::string(added ? "Set breakpoint " : "Removed breakpoint ") +
            activeScriptPath_.filename().string() + ":" + std::to_string(line1));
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
        const std::string pathKey = activeScriptPath_.generic_string();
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
        if (payload.projectDir.empty()) return false;
        std::string err;
        const bool ok = OpenProject(std::filesystem::path(payload.projectDir), &err);
        if (!ok && !err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "ProjectHub", err);
        return ok;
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
                    "Created & opened project '" + projName + "' at " + dest.generic_string());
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
        if (!payload.projectName.empty()) projectSettings_.projectName = payload.projectName;
        if (!payload.startupScene.empty()) projectSettings_.startupScenePath = payload.startupScene;
        if (payload.GetExtraBool("hasUseOfpa", false) || payload.useOfpa) {
            projectSettings_.useTextOfpaShards = payload.useOfpa;
        }
        std::string err;
        const bool ok = SaveProjectSettings(&err);
        if (ok) {
            SyncProjectSettingsToUi();
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseProjectSettings");
            }
        } else if (!err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "ProjectSettings", err);
        }
        return ok;
    });

    reg("proj_add_input_binding", [this](const EditorCommandPayload& payload) {
        if (payload.newInputAction.empty()) return false;
        InputActionBinding b{};
        b.actionName = payload.newInputAction;
        const std::string& keysCsv = payload.newInputKeys;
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
        projectSettings_.inputActions.push_back(std::move(b));
        SyncProjectSettingsToUi();
        return true;
    });

    reg("proj_set_physics_layer", [this](const EditorCommandPayload& payload) {
        const int idx = payload.physicsLayerIndex;
        if (idx >= 0 && static_cast<std::size_t>(idx) < PhysicsLayerConfig::kMaxLayers && !payload.physicsLayerName.empty()) {
            projectSettings_.physicsLayers.layerNames[static_cast<std::size_t>(idx)] = payload.physicsLayerName;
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

    // Sequencer Commands
    reg("seq_play", [this](const EditorCommandPayload&) {
        sequencerEditor_.Play();
        SyncSequencerToUi();
        return true;
    });
    reg("seq_pause", [this](const EditorCommandPayload&) {
        sequencerEditor_.Pause();
        SyncSequencerToUi();
        return true;
    });
    reg("seq_stop", [this](const EditorCommandPayload&) {
        sequencerEditor_.Stop();
        sequencerEditor_.Seek(0.0, [this](std::uint64_t eid, std::string_view path, float val) {
            ApplyTimelineSampleToSchema(eid, path, val);
        });
        SyncInspectorToUi();
        SyncSequencerToUi();
        return true;
    });
    reg("seq_seek", [this](const EditorCommandPayload& payload) {
        const float targetTime = std::clamp(
            payload.sequencerTime, 0.0f, static_cast<float>(sequencerEditor_.Clip().Duration()));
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
    });
    auto addPosXKeyHandler = [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        StudioVec3 pos{};
        if (!FindNodeLocalPosition(selectedEntityId_, pos)) return false;
        const bool ok = sequencerEditor_.AddOrUpdateFloatKey(
            selectedEntityId_,
            "Transform/Position.X",
            sequencerEditor_.CurrentTime(),
            pos.x,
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
    reg("seq_toggle_autokey", [this](const EditorCommandPayload&) {
        sequencerEditor_.SetAutoKeyEnabled(!sequencerEditor_.IsAutoKeyEnabled());
        SyncSequencerToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Sequencer",
            sequencerEditor_.IsAutoKeyEnabled() ? "Auto-Key Recording ENABLED" : "Auto-Key Recording DISABLED");
        return true;
    });
    reg("seq_add_event", [this](const EditorCommandPayload& payload) {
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
        std::filesystem::path targetPath = activeSequencerPath_.empty()
            ? sequencerEditor_.ActiveFilePath()
            : activeSequencerPath_;
        if (targetPath.empty() && !assetDb_.ProjectRoot().empty()) {
            std::string clipName = sequencerEditor_.Clip().Name();
            if (clipName.empty()) clipName = "MainTimeline";
            for (char& ch : clipName) {
                if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_') ch = '_';
            }
            targetPath = assetDb_.ProjectRoot() / "animations" / (clipName + ".aseq");
        }
        if (targetPath.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Sequencer", "No target .aseq path available to save");
            return false;
        }
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::string saveErr;
        const bool saved = sequencerEditor_.SaveToFile(targetPath, &saveErr);
        if (saved) {
            activeSequencerPath_ = targetPath;
            if (!assetDb_.ProjectRoot().empty()) {
                std::error_code ec;
                const auto rel = std::filesystem::relative(targetPath, assetDb_.ProjectRoot(), ec);
                if (!ec) sessionModifiedRelPaths_.insert(rel.generic_string());
            }
            (void)assetDb_.ScanWorkspace();
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (saved) {
            RefreshGitStatus();
            SyncAssetBrowserToUi();
            SyncSequencerToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Sequencer", "Saved .aseq clip: " + targetPath.filename().string());
        } else {
            AppendConsoleLog(ConsoleSeverity::Error, "Sequencer", saveErr.empty() ? "Failed to save .aseq clip" : saveErr);
        }
        return saved;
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
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        if (tracks.empty()) return false;
        const int idx = static_cast<int>(payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(std::lround(payload.floatVal))));
        activeSequencerTrackIdx_ = static_cast<std::size_t>(std::clamp(idx, 0, static_cast<int>(tracks.size()) - 1));
        selectedSequencerKeys_.clear();
        SyncSequencerToUi();
        return true;
    });

    reg("seq_select_keys", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        if (payload.GetExtraBool("clear", false) && payload.GetExtraString("keys").empty()) {
            selectedSequencerKeys_.clear();
        } else {
            selectedSequencerKeys_ = parseKeyframeRefs(payload);
        }
        SyncSequencerToUi();
        return true;
    });

    reg("seq_delete_keys", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const auto refs = parseKeyframeRefs(payload);
        if (refs.empty()) return false;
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
    });

    reg("seq_move_keys", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const double dt = payload.GetExtraDouble("dt", static_cast<double>(payload.pointerX));
        const float dv = static_cast<float>(payload.GetExtraDouble("dv", static_cast<double>(payload.pointerY)));
        const int phase = payload.extras.count("editPhase")
            ? static_cast<int>(payload.GetExtraInt("editPhase", -1))
            : payload.editPhase;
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

    reg("seq_copy_keys", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const auto refs = parseKeyframeRefs(payload);
        if (refs.empty()) return false;
        std::vector<std::pair<std::size_t, std::size_t>> pairs;
        pairs.reserve(refs.size());
        for (const auto& r : refs) pairs.emplace_back(r.trackIdx, r.keyIdx);
        return sequencerEditor_.CopyKeys(pairs) > 0u;
    });

    reg("seq_paste_keys", [this](const EditorCommandPayload& payload) {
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
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        if (refs.empty() && activeSequencerTrackIdx_ < tracks.size() && !tracks[activeSequencerTrackIdx_].keys.empty()) {
            refs.push_back(KeyframeRef{activeSequencerTrackIdx_, 0u});
        }
        const int modeInt = std::clamp(
            static_cast<int>(payload.GetExtraInt("mode", static_cast<std::int64_t>(KeyframeInterpMode::CubicBezier))),
            0, 2);
        const auto mode = static_cast<KeyframeInterpMode>(modeInt);
        bool anyOk = false;
        for (const auto& ref : refs) {
            if (ref.trackIdx >= tracks.size() || ref.keyIdx >= tracks[ref.trackIdx].keys.size()) continue;
            const auto& k = tracks[ref.trackIdx].keys[ref.keyIdx];
            if (sequencerEditor_.SetKeyTangents(ref.trackIdx, ref.keyIdx, k.inTangent, k.outTangent, mode, "Sequencer.TangentMode")) {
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
        if ((fromNode.empty() || toNode.empty()) && viewNodes.size() >= 2u) {
            fromNode = viewNodes[viewNodes.size() - 2u].id;
            toNode = viewNodes[viewNodes.size() - 1u].id;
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

    reg("graph_save_compile", [this](const EditorCommandPayload&) {
        std::filesystem::path targetPath = activeGraphPath_.empty()
            ? graphEditor_.ActiveFilePath()
            : activeGraphPath_;
        if (targetPath.empty() && !assetDb_.ProjectRoot().empty()) {
            targetPath = assetDb_.ProjectRoot() / "graphs" / "VisualGraph.agraph";
        }
        std::string saveErr;
        bool saved = true;
        if (!targetPath.empty()) {
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            saved = graphEditor_.SaveToFile(targetPath, &saveErr);
            if (saved) {
                activeGraphPath_ = targetPath;
                if (!assetDb_.ProjectRoot().empty()) {
                    std::error_code ec;
                    const auto rel = std::filesystem::relative(targetPath, assetDb_.ProjectRoot(), ec);
                    if (!ec) sessionModifiedRelPaths_.insert(rel.generic_string());
                }
                (void)assetDb_.ScanWorkspace();
            }
            if (wasWatching) assetDb_.StartBackgroundWatcher();
        }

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

    // Legacy Tilemap Tool Strip Commands (no-op compatibility stubs in engine-free workbench)
    for (const char* tmCmd : {
             "tilemap_mode_off", "tilemap_mode_brush", "tilemap_mode_eraser",
             "tilemap_mode_rect", "tilemap_mode_flood", "tilemap_mode_eyedropper",
             "tilemap_tile_1", "tilemap_tile_2", "tilemap_set_tile", "tilemap_set_stamp",
             "tilemap_set_layer", "tilemap_add_layer", "tilemap_toggle_layer_visible",
             "tilemap_set_tileset"}) {
        reg(tmCmd, [](const EditorCommandPayload&) { return false; });
    }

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
                xamlController_.SelectElement(hitId);
            }
            SyncXamlDesignerToUi(false);
            return true;
        }
        if (!ctrlToggle) {
            xamlController_.SelectElement(-1);
            SyncXamlDesignerToUi(false);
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

    reg("xaml_resize_selected", [this](const EditorCommandPayload& payload) {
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
        return false;
    });
    reg("xaml_code_cursor_sync", [this](const EditorCommandPayload& payload) {
        const int line1 = std::max(1, payload.codeLine + 1);
        const int col1 = std::max(1, payload.codeCol + 1);
        const std::int32_t selId = xamlController_.SyncSelectionFromCodeCursor(line1, col1);
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return selId >= 0;
    });
    reg("xaml_select_element", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, -1);
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        const bool ctrlToggle = payload.GetExtraBool("ctrlToggle", false);
        const bool shiftRange = payload.GetExtraBool("shiftRange", false);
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
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_set_attr", [this, resolvePayloadXamlElemId, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = xamlController_.Dom().RootElementId();
        if (elemId < 0) return false;

        // VSM Red-Frame Delta Recorder Intercept (`extra.vsmRecording == 1`)
        const bool vsmRec = payload.GetExtraBool("vsmRecording", false);
        const std::string vsmState = payload.GetExtraString("vsmState", activePreviewVsmState_);
        const std::string vsmGroup = payload.GetExtraString(
            "vsmGroup", activePreviewVsmGroup_.empty() ? "CommonStates" : activePreviewVsmGroup_);
        const float vsmTransSec = static_cast<float>(payload.GetExtraDouble("vsmTransitionSec", 0.18));
        if (vsmRec && !vsmState.empty() && vsmState != "Normal") {
            aero::XamlDomDocument working = xamlController_.Dom();
            const std::int32_t vsmHostId = resolveActiveTemplateOrRootId(elemId);
            std::string vsmErr;
            if (XamlVsmAndStoryboardCodec::RecordVisualStateProperty(
                    working, vsmHostId, vsmGroup, vsmState, vsmTransSec,
                    elemId, payload.propPath, payload.textPayload, &vsmErr)) {
                activePreviewVsmGroup_ = vsmGroup;
                activePreviewVsmState_ = vsmState;
                if (xamlController_.Session().ApplySourcePatchFromDesigner(
                        working.SourceText(),
                        "Record VSM [" + vsmState + "] " + payload.propPath)) {
                    transactionBus_.BreakCoalesceChain();
                    SyncXamlDesignerToUi(true);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (!vsmErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Warn, "VSM", vsmErr);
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
        const auto curVis = xamlController_.Dom().GetAttributeValue(elemId, "Visibility");
        const bool isHidden = curVis.has_value() && (*curVis == "Collapsed" || *curVis == "Hidden");
        const bool ok = isHidden
            ? xamlController_.Session().RemoveAttributeFromDesigner(elemId, "Visibility")
            : xamlController_.Session().SetAttributeFromDesigner(elemId, "Visibility", "Collapsed");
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
        (void)xamlController_.ToggleElementLocked(elemId);
        SyncXamlDesignerToUi(false);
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
                const auto diags = xamlLanguageService_.ValidateXaml(
                    nextText, xamlTemplateService_.ResourceIndex().AllKeys());
                (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlDiagnostics");
                for (const auto& d : diags) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddXamlDiagnostic",
                        {aero::UnifiedValue{static_cast<std::int64_t>(d.line1Based)},
                         aero::UnifiedValue{static_cast<std::int64_t>(d.col1Based)},
                         aero::UnifiedValue{static_cast<std::int64_t>(d.length)},
                         aero::UnifiedValue{static_cast<std::int64_t>(d.severity)},
                         aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
                }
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
    reg("xaml_commit_storyboard", [this](const EditorCommandPayload& payload) {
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
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string sbErr;
        if (!XamlVsmAndStoryboardCodec::UpsertStoryboardInDom(working, sbName, tracks, &sbErr)) {
            if (!sbErr.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", sbErr);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Save UI Storyboard '" + sbName + "'")) {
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

    reg("xaml_set_rotate_transform", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) return false;
        const float angleDeg = payload.extras.count("angleDeg") > 0u
            ? static_cast<float>(payload.GetExtraDouble("angleDeg", 0.0))
            : payload.floatVal;
        const float pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", 0.5));
        const float pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", 0.5));
        if (xamlController_.SetElementRotationAndPivot(elemId, angleDeg, pivotX, pivotY)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_eyedropper_pick", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const auto sampled = xamlController_.PickElementBrushAtPoint(payload.xamlClickX, payload.xamlClickY);
        if (!sampled.has_value() || sampled->empty()) {
            return false;
        }
        std::int32_t targetId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (targetId < 0) targetId = xamlController_.SelectedElementId();
        if (targetId < 0 || xamlController_.Dom().GetElement(targetId) == nullptr) {
            return false;
        }
        const std::string targetProp = payload.propPath.empty() ? std::string("Background") : payload.propPath;
        if (xamlController_.Session().SetAttributeFromDesigner(targetId, targetProp, *sampled)) {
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
                if (!entry->absPath.empty()) targetAbs = std::filesystem::path(entry->absPath);
                line1 = std::max(1, entry->line1Based);
                elemId = entry->elementId;
            }
        }
        if (targetAbs.empty() && !payload.assetPath.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath)) {
                targetAbs = rec->absolutePath;
            } else {
                std::filesystem::path p(payload.assetPath);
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
                {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostGotoXamlLine",
                {aero::UnifiedValue{static_cast<std::int64_t>(line1)},
                 aero::UnifiedValue{static_cast<std::int64_t>(1)}});
        }
        return true;
    });

    reg("xaml_vsm_add_state", [this, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const float transSec = static_cast<float>(payload.GetExtraDouble("transitionSec", 0.18));
        const std::int32_t hostId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (hostId < 0) return false;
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
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_vsm_remove_state", [this, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const std::int32_t hostId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (hostId < 0) return false;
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
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_vsm_preview_state", [this](const EditorCommandPayload& payload) {
        activePreviewVsmGroup_ = payload.GetExtraString("groupName", "CommonStates");
        activePreviewVsmState_ = (payload.textPayload == "Normal") ? std::string{} : payload.textPayload;
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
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
        const std::string markup = XamlDesignDataSynthesizer::FormatBindingMarkup(
            bindPath,
            payload.GetExtraString("mode"),
            payload.GetExtraString("fallbackValue"),
            payload.GetExtraString("stringFormat"),
            payload.GetExtraString("elementName"));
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
            : activeXamlPath_.stem().string();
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
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "SampleData", "Generated sample dataset: " + savedPath.filename().string());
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

        std::filesystem::path rsPath = ResolvePairedXamlCodeBehindPath();
        if (rsPath.empty() && !assetDb_.ProjectRoot().empty()) {
            const std::string stem = activeXamlPath_.empty() ? std::string("HudController") : (activeXamlPath_.stem().string() + "Controller");
            const std::string relRs = "scripts/" + stem + ".rs";
            realscript::text::AssetGuid guid{};
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, relRs, "component", &guid, nullptr);
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            if (created) {
                rsPath = assetDb_.ProjectRoot() / relRs;
                SyncAssetBrowserToUi();
            }
        }
        if (rsPath.empty()) {
            SyncXamlDesignerToUi(true);
            return false;
        }

        const std::string rsKey = rsPath.generic_string();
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
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            const auto allSources = GatherProjectScriptsAndGraphs();
            lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
            if (HasExternalRuntimeConnected()) {
                lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
            }
            xamlLanguageService_.IngestProjectScriptsMap(scriptBuffersByPath_);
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
        const std::string xamlText = !payload.xamlPayload.empty()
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
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlCodeHoverText",
            {aero::UnifiedValue{aero::StringValue{std::string_view{hoverLine}}}});
        return hov.has_value();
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
            const std::string key = rec.absolutePath.generic_string();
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
            activeXamlPath_.generic_string());
        if (!loc.has_value()) {
            return false;
        }

        const std::filesystem::path targetPath(loc->filePath);
        std::string ext = targetPath.extension().string();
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
            {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostGotoScriptLine",
            {aero::UnifiedValue{static_cast<std::int64_t>(line1)},
             aero::UnifiedValue{static_cast<std::int64_t>(col1)}});
        return true;
    });
    reg("center_pane_activated", [this](const EditorCommandPayload& payload) {
        const std::string& pid = payload.textPayload;
        if (pid.empty()) return false;
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (pid == "xaml") {
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Xaml;
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSyncWorkflowDockContext",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}}});
            }
            SyncXamlDesignerToUi(false);
            SyncXamlContextInspectorToUi();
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
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSyncWorkflowDockContext",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{pid}}}});
            }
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

    reg("export_aot", [this](const EditorCommandPayload&) {
        UpdateMouseCursor(true);
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const std::filesystem::path outDir = assetDb_.ProjectRoot().empty()
            ? (config_.studioRootDir / "build_aot")
            : (assetDb_.ProjectRoot() / "build_aot");
        realscript::text::AssetGuid entryGuid = schemaDoc_.Guid();
        if (!entryGuid.valid() && !activeXamlPath_.empty() && !assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) {
                if (const auto* r = assetDb_.FindByRelativePath(rel.generic_string())) entryGuid = r->guid;
            }
        }
        lastAotReport_ = packager_.CookAndExportNativeAot(entryGuid, outDir, "AeroShippableApp");
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        UpdateMouseCursor(false);

        const std::string msg = lastAotReport_.succeeded
            ? ("[AOT Cook OK] reachable=" + std::to_string(lastAotReport_.reachableAssetCount) +
               ", prunedAssets=" + std::to_string(lastAotReport_.prunedDeadAssetCount) +
               ", prunedMIR=" + std::to_string(lastAotReport_.prunedMirFunctions) +
               " -> " + outDir.generic_string())
            : "[AOT Cook Failed]";
        AppendConsoleLog(lastAotReport_.succeeded ? ConsoleSeverity::Info : ConsoleSeverity::Error, "AOT", msg);
        SyncStatusBarToUi();
        return lastAotReport_.succeeded;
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
        if (!payload.assetPath.empty()) {
            dp.assetPaths.push_back(realscript::text::AssetGuid::normalizeAssetPath(payload.assetPath));
            if (const auto* rec = assetDb_.FindByRelativePath(payload.assetPath)) {
                dp.assetGuids.push_back(rec->guid.toString());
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
        if (dp.assetKind.empty() && !dp.assetPaths.empty()) {
            if (const auto* rec = assetDb_.FindByRelativePath(dp.assetPaths.front())) {
                switch (rec->kind) {
                    case AssetKind::Scene:
                        dp.assetKind = (rec->relativePath.find("prefab") != std::string::npos) ? "Prefab" : "Scene";
                        break;
                    case AssetKind::MeshGltf: dp.assetKind = "Gltf"; break;
                    case AssetKind::Material: dp.assetKind = "Material"; break;
                    case AssetKind::RealScript: dp.assetKind = "Script"; break;
                    case AssetKind::Texture: dp.assetKind = "Texture"; break;
                    case AssetKind::Audio: dp.assetKind = "Audio"; break;
                    case AssetKind::Sequencer: dp.assetKind = "Sequencer"; break;
                    default: break;
                }
            }
        }
        dp.identifier = payload.componentName;
        if (dp.identifier.empty()) dp.identifier = payload.GetExtraString("identifier");
        if (dp.identifier.empty()) dp.identifier = payload.textPayload;
        if (dp.identifier.empty()) dp.identifier = payload.graphNodeKind;
        dp.label = payload.textPayload;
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

        auto spawnAssetEntity = [&](const std::string& assetPath,
                                    const std::string& assetKindRaw,
                                    std::uint64_t parentId,
                                    const StudioVec3& worldPos) -> bool {
            const std::string normKind = EditorDragDropService::NormalizeAssetKind(assetKindRaw);
            const AssetRecord* rec = assetDb_.FindByRelativePath(assetPath);
            std::string scriptType;
            if (normKind == "Prefab" || normKind == "Scene") {
                if (!rec || rec->kind != AssetKind::Scene) return false;
            } else if (normKind == "Script") {
                scriptType = ResolveScriptTypeForAssetPath(assetPath);
                if (scriptType.empty()) return false;
            } else if (normKind != "Gltf" && normKind != "Texture" && normKind != "Sprite") {
                return false;
            }

            std::string stem = std::filesystem::path(assetPath).stem().string();
            if (stem.empty()) stem = "Node";
            const std::string name = stem + "_" + std::to_string(schemaDoc_.NodeCount() + 1u);

            const std::uint64_t newId = schemaDoc_.CreateNode(name, parentId);
            if (newId == 0u) return false;
            (void)schemaDoc_.ApplyPropertyMutation(newId, "Transform", "Position", formatVec3Csv(worldPos));

            if (normKind == "Prefab" || normKind == "Scene") {
                (void)schemaDoc_.AddComponentCard(newId, "PrefabInstance");
                (void)schemaDoc_.ApplyPropertyMutation(newId, "PrefabInstance", "PrefabPath", rec->relativePath);
            } else if (normKind == "Gltf") {
                (void)schemaDoc_.AddComponentCard(newId, "MeshRenderer3D");
                (void)schemaDoc_.ApplyPropertyMutation(
                    newId, "MeshRenderer3D", "MeshPath", rec ? rec->relativePath : assetPath);
            } else if (normKind == "Texture" || normKind == "Sprite") {
                (void)schemaDoc_.AddComponentCard(newId, "SpriteRenderer2D");
                (void)schemaDoc_.ApplyPropertyMutation(
                    newId, "SpriteRenderer2D", "TexturePath", rec ? rec->relativePath : assetPath);
            } else if (normKind == "Script") {
                (void)AttachScriptComponent(newId, scriptType);
            }

            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = newId;
            selectedEntityIds_ = {newId};
            return true;
        };

        if (committed.kind == DragPayloadKind::Entity) {
            if (finalState.targetKind == DragDropTargetKind::OutlinerRoot ||
                finalState.targetKind == DragDropTargetKind::OutlinerEntity) {
                const std::uint64_t newParent =
                    (finalState.targetKind == DragDropTargetKind::OutlinerEntity) ? finalState.targetEntityId : 0u;
                for (const auto eid : committed.entityIds) {
                    if (schemaDoc_.ReparentNode(eid, newParent)) {
                        ok = true;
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
            }
        } else if (committed.kind == DragPayloadKind::Asset && !committed.assetPaths.empty()) {
            const std::string firstPath = committed.assetPaths.front();
            const std::string normKind = EditorDragDropService::NormalizeAssetKind(committed.assetKind);
            const StudioVec3 dropWorldPos{
                cameraTarget_.x + (dropNormX - 0.5f) * 4.0f,
                0.5f,
                cameraTarget_.z + (dropNormY - 0.5f) * 4.0f};

            if (finalState.targetKind == DragDropTargetKind::Viewport) {
                const std::uint64_t bridgeDropped = ActiveViewportBridge().CommitAssetDrop();
                if (bridgeDropped != 0u) {
                    selectedEntityId_ = bridgeDropped;
                    selectedEntityIds_ = {bridgeDropped};
                    ok = true;
                } else if (normKind == "Material") {
                    const std::uint64_t hitId = PickViewportEntityAtNorm(dropNormX, dropNormY);
                    if (hitId != 0u) {
                        ok = applyTargetPropMutation(hitId, "MeshRenderer3D/MaterialPath", firstPath, "dnd_mat");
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
                    if (hitId != 0u) {
                        ok = applyTargetPropMutation(hitId, "SpriteRenderer2D/TexturePath", firstPath, "dnd_tex");
                    } else {
                        ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                    }
                } else {
                    ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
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
                        : StudioVec3{cameraTarget_.x, 0.5f, cameraTarget_.z};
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
                if (selectedEntityId_ != 0u && !finalState.targetPath.empty()) {
                    ok = applyTargetPropMutation(selectedEntityId_, finalState.targetPath, firstPath, "dnd_asset_slot");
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
                std::vector<std::unique_ptr<IEditorCommand>> batch;
                for (const auto& ap : committed.assetPaths) {
                    const std::string normOld = realscript::text::AssetGuid::normalizeAssetPath(ap);
                    const std::string fileName = std::filesystem::path(normOld).filename().string();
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
            AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Manual snapshot saved: " + written.filename().string());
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
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"validator"}}}});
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
        if (rec->kind == AssetKind::Scene) {
            std::error_code ec;
            if (!activeScenePath_.empty() && std::filesystem::equivalent(rec->absolutePath, activeScenePath_, ec)) {
                ShowEntityInspectorMode();
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"viewport"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
            } else {
                SyncSceneAssetInspectorToUi(rec->relativePath);
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
            }
            return true;
        }
        return ExecuteCommand("open_asset", payload);
    };
    reg("select_asset", selectOrInspectHandler);
    reg("inspect_asset", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        if (rec->kind == AssetKind::Material ||
            rec->kind == AssetKind::Texture ||
            rec->kind == AssetKind::Audio ||
            rec->kind == AssetKind::MeshGltf) {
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
        return ExecuteCommand("select_asset", payload);
    });
    reg("show_entity_inspector", [this](const EditorCommandPayload&) {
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

    auto setPreviewSubjectHandler = [this](std::string_view) -> bool {
        if (inspectedAssetKind_ != InspectedAssetKind::Material) return false;
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        return true;
    };
    reg("material_preview_subject", [setPreviewSubjectHandler](const EditorCommandPayload& payload) {
        return setPreviewSubjectHandler(payload.textPayload);
    });
    commandBus_.RegisterPrefixHandler("material_preview_subject:", [setPreviewSubjectHandler](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 25u) return false;
        return setPreviewSubjectHandler(cmdId.substr(25u));
    });
    reg("mat_preview_shape", [setPreviewSubjectHandler](const EditorCommandPayload& payload) {
        return setPreviewSubjectHandler(payload.textPayload);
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
        if (payload.textPayload.empty()) return false;
        return patchInspectedMaterialKeyValues({{"albedo", payload.textPayload}}, "Set Material Albedo");
    });
    reg("mat_set_emissive", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        return patchInspectedMaterialKeyValues({{"emissive", payload.textPayload}}, "Set Material Emissive");
    });
    reg("mat_set_metallic", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        return patchInspectedMaterialKeyValues({{"metallic", std::to_string(payload.floatVal)}}, "Set Material Metallic");
    });
    reg("mat_set_roughness", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        return patchInspectedMaterialKeyValues({{"roughness", std::to_string(payload.floatVal)}}, "Set Material Roughness");
    });
    reg("mat_set_flags", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        return patchInspectedMaterialKeyValues({{payload.propPath, payload.boolVal ? "1" : "0"}}, "Set Material Flag");
    });
    reg("mat_set_slot", [trimStr, patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string slot = payload.propPath;
        if (slot.rfind("material:", 0) == 0) slot = slot.substr(9u);
        if (slot.empty()) return false;
        const std::string val(trimStr(!payload.assetPath.empty() ? std::string_view(payload.assetPath)
                                                                 : std::string_view(payload.textPayload)));
        return patchInspectedMaterialKeyValues({{slot, val}}, "Set Material Slot");
    });
    reg("mat_set_shader_param", [](const EditorCommandPayload&) { return false; });
    reg("mat_open_shader_graph", [](const EditorCommandPayload&) { return false; });

    auto applyAssetOrbit = [this](std::string_view, const EditorCommandPayload&) -> bool {
        if (!inspectorShowingAsset_) return false;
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
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.slices = std::move(slices);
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
        const std::string afterText = SpriteSheetSlicer::SerializeTextureImportToText(activeTextureImport_);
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
        audioPreviewPlaying_ = true;
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Audio", "Auditioning audio: " + inspectedAssetPath_);
        return true;
    });
    reg("audio_preview_stop", [this](const EditorCommandPayload&) {
        audioPreviewPlaying_ = false;
        SyncAssetInspectorToUi();
        if (!inspectedAssetPath_.empty()) {
            AppendConsoleLog(ConsoleSeverity::Info, "Audio", "Stopped audio audition: " + inspectedAssetPath_);
        }
        return true;
    });

    // Live Game/Preview Viewport Pointer Forwarding (for StandaloneUiPreviewRunner & External Runtime Host)
    auto forwardGamePointer = [this](bridge::ViewportInputEvent::Kind kind, const EditorCommandPayload& payload) {
        bridge::ViewportInputEvent ev{};
        ev.kind = kind;
        ev.normX = payload.GetExtraBool("hasPointer", false) ? payload.pointerX : 0.5f;
        ev.normY = payload.GetExtraBool("hasPointer", false) ? payload.pointerY : 0.5f;
        ev.button = payload.button;
        ev.modifiers = static_cast<std::uint32_t>(payload.modifiers);
        ev.wheelDelta = payload.wheelDelta;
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

    // Legacy Tilemap Prefix Stubs (no-op when external 2D engine is not mounted)
    commandBus_.RegisterPrefixHandler("tilemap_palette_select_stamp:", [](std::string_view, const EditorCommandPayload&) {
        return false;
    });
    commandBus_.RegisterPrefixHandler("tilemap_paint_cell:", [](std::string_view, const EditorCommandPayload&) {
        return false;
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
        if (items[idx].cmd == "viewport_pointer_move" &&
            idx + 1u < items.size() &&
            items[idx + 1u].cmd == "viewport_pointer_move") {
            continue;
        }
        EditorCommandPayload payload{};
        if (!items[idx].encodedPayload.empty()) {
            (void)EditorCommandPayload::DecodeKeyValue(items[idx].encodedPayload, payload);
        }
        commandBus_.Enqueue(items[idx].cmd, std::move(payload));
    }

    return commandBus_.FlushQueue() > 0u || !items.empty();
}

} // namespace aero_studio
