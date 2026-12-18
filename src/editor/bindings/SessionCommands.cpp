#include "SessionInternal.hpp"
#include "TilemapReplayUiScope.hpp"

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

// Use the same checked filesystem command for rename, drag/drop and undo.
std::unique_ptr<IEditorCommand> StudioWorkbenchSession::MakeAssetMove(const std::string& from, const std::string& to) {
    return std::make_unique<MoveAssetCommand>(assetDb_, from, to,
        [this](std::string_view oldPath, std::string_view newPath) {
            (void)schemaDoc_.RewriteAssetPaths(oldPath, newPath);
            auto update = [&](std::string& value) {
                if (!value.empty() && realscript::text::AssetGuid::normalizeAssetPath(value) == oldPath)
                    value = newPath;
            };
            update(projectSettings_.startupScenePath);
            update(projectSettings_.startupXamlPath);
            for (auto& path : projectSettings_.buildRoots) update(path);
            update(inspectedAssetPath_);
            for (auto* path : {&activeScenePath_, &activeScriptPath_, &activeXamlPath_}) {
                if (!path->empty() && RelativeProjectPath(*path) == oldPath)
                    *path = assetDb_.ProjectRoot() / U8Path(newPath);
            }
        });
}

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
        (void)appHost_.InvokeScriptMethod(rootObj, "HostRestorePreviewEditFocus");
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


void StudioWorkbenchSession::RegisterCommandHandler(std::string id, EditorCommandHandler fn) {
    const bool editsTilemap = id.rfind("tilemap_", 0) == 0 || id.rfind("create_tilemap", 0) == 0 ||
        id == "unlock_selected_tilemap" || id == "convert_tilemap2d_to_grid" ||
        id == "focus_pane_tilemap_palette" || id == "close_tilemap_brushes";
    commandBus_.RegisterHandler(std::move(id), [this, editsTilemap, fn = std::move(fn)](const EditorCommandPayload& payload) {
        // Mailbox batches run through the bus directly, including commands
        // queued behind the one that displayed the project-switch modal.
        if (projectSwitchRunning_ || pendingProjectSwitch_) return false;
        if (editsTilemap) {
            if (IsTilemapEditingLocked()) return false;
            if (tilemapPolyDragVertex_ >= 0) (void)FinishTilemapStroke(false);
        }
        return fn(payload);
    });
}

void StudioWorkbenchSession::PruneSelectedSequencerKeys() {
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
}

void StudioWorkbenchSession::SyncAfterUndoRedo() {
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
    PruneSelectedSequencerKeys();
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
}

bool StudioWorkbenchSession::CreateTilemapLayerEntity(
    std::uint64_t preferredGridOrLayerId,
    std::string_view layerKindStr,
    std::string_view explicitName) {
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
}

bool StudioWorkbenchSession::BindTilemapAtlas(
    const std::vector<std::uint64_t>& nodes,
    std::string_view requestedCard,
    std::string path) {
    if (IsTilemapEditingLocked()) return false;
    while (!path.empty() && (path.front() == ' ' || path.front() == '"')) path.erase(path.begin());
    while (!path.empty() && (path.back() == ' ' || path.back() == '"')) path.pop_back();
    if (!path.empty()) path = realscript::text::AssetGuid::normalizeAssetPath(path);

    TextureImportSettings imported{};
    bool hasGrid = false;
    if (!path.empty()) {
        const auto* texture = assetDb_.FindByRelativePath(path);
        if (texture && texture->kind == AssetKind::Texture) {
            auto sidecar = texture->absolutePath;
            sidecar += ".import";
            hasGrid = SpriteSheetSlicer::LoadTextureImportSidecar(sidecar, imported, nullptr) &&
                imported.gridCols > 0 && imported.gridCols <= 128 &&
                imported.gridRows > 0 && imported.gridRows <= 128;
        }
    }

    const std::string before = schemaDoc_.SerializeToText();
    EditorTransactionBus tempTx;
    bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
    if (!working.ParseFromText(before, nullptr)) return false;

    const auto hasPaint = [this](std::uint64_t id, const TilemapDocInfo& info) {
        if (info.width <= 0 || info.height <= 0 ||
            static_cast<std::int64_t>(info.width) * info.height > 262144) return true;
        const int layers = info.isLegacyTilemap2D ? info.layerCount : 1;
        for (int layer = 0; layer < layers; ++layer) {
            const auto cells = ReadTilemapLayerCellsOrChunks(schemaDoc_, id, layer, info.width, info.height);
            if (std::any_of(cells.begin(), cells.end(), [](int tile) { return tile > 0; })) return true;
        }
        return false;
    };

    bool matched = false;
    for (const auto id : nodes) {
        const auto info = ReadTilemapDocInfo(schemaDoc_, id);
        if (!info.present || IsNodeOrAncestorLocked(schemaDoc_, id)) continue;
        const std::string_view card = info.isGridEntity ? "TilemapGrid"
            : (info.isLayerEntity ? "TilemapLayer" : "Tilemap2D");
        if (!requestedCard.empty() && card != requestedCard) continue;
        matched = true;
        (void)working.SetPropertyDirectWithoutUndo(id, card, "TilesetPath", path);
        if (info.isLegacyTilemap2D && !working.GetPropertyValue(id, card, "tileset").empty()) {
            (void)working.SetPropertyDirectWithoutUndo(id, card, "tileset", path);
        }

        if (!hasGrid || !info.tileSetPath.empty() || (info.isLayerEntity && info.layerKind != 0)) continue;
        bool painted = !info.isGridEntity && hasPaint(id, info);
        if (info.isGridEntity) {
            for (const auto layer : CollectGridTilemapLayerIds(schemaDoc_, id)) {
                const auto layerInfo = ReadTilemapDocInfo(schemaDoc_, layer);
                if (layerInfo.layerKind == 0 &&
                    schemaDoc_.GetPropertyValue(layer, "TilemapLayer", "TilesetPath").empty() &&
                    schemaDoc_.GetPropertyValue(layer, "TilemapLayer", "TileSetPath").empty() &&
                    hasPaint(layer, layerInfo)) {
                    painted = true;
                    break;
                }
            }
        }
        if (painted) {
            // If a painted layer inherited its dimensions and now gets an
            // override, pin the old dimensions instead of falling back to 4x4.
            if (info.isLayerEntity && !path.empty() && info.tilesetPath != path) {
                (void)working.SetPropertyDirectWithoutUndo(id, card, "TilesetCols", std::to_string(info.tilesetCols));
                (void)working.SetPropertyDirectWithoutUndo(id, card, "TilesetRows", std::to_string(info.tilesetRows));
            }
            continue;
        }
        (void)working.SetPropertyDirectWithoutUndo(id, card, "TilesetCols", std::to_string(imported.gridCols));
        (void)working.SetPropertyDirectWithoutUndo(id, card, "TilesetRows", std::to_string(imported.gridRows));
        if (info.isLegacyTilemap2D && !working.GetPropertyValue(id, card, "tileset_grid").empty()) {
            (void)working.SetPropertyDirectWithoutUndo(id, card, "tileset_grid",
                std::to_string(imported.gridCols) + "," + std::to_string(imported.gridRows));
        }
    }
    if (!matched) return false;

    const std::string after = working.SerializeToText();
    if (after != before) {
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Set Tilemap Tileset", before, after, [this](const std::string& text) {
                    (void)schemaDoc_.ParseFromText(text, nullptr);
                    if (HasExternalRuntimeConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(text, true);
                    }
                }))) return false;
        transactionBus_.BreakCoalesceChain();
    }
    SyncInspectorToUi();
    SyncTilemapPaletteToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    SyncUndoHistoryToUi();
    SyncAutoSaveToUi();
    SyncStatusBarToUi();
    return true;
}

void StudioWorkbenchSession::RegisterCoreCommands() {
    auto reg = [this](std::string id, EditorCommandHandler fn) {
        RegisterCommandHandler(std::move(id), std::move(fn));
    };

    // Play Mode (StandaloneUiPreviewRunner or External Engine Host)
    reg("play", [this](const EditorCommandPayload&) {
        // Starting/active Play already fulfills a duplicate request. In particular, do not
        // replace the pre-Play snapshot or fire lifecycle hooks twice.
        if (pendingExternalPlayStop_.has_value()) return false;
        if (xamlInlinePreviewActive_ && !ExecuteCommand("xaml_set_preview_mode", {})) return false;
        if (ActiveRuntimeBridge().IsRunning() ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())) return true;
        // Settings may change the project from UI to a scene without reopening the workspace.
        const bool requiresHost = ProjectUsesExternalRuntime() &&
            (!config_.headless || config_.forceAutoSpawnInHeadless ||
             config_.allowRuntimeHostInHeadless || projectSettings_.HasExternalRuntimeHost());
        if (requiresHost && !HasExternalRuntimeConnected()) {
            std::string runtimeError;
            if (!EnsureProjectRuntimeHost(&runtimeError)) {
                AppendConsoleLog(ConsoleSeverity::Error, "PlayMode",
                    runtimeError.empty() ? "Could not start the external engine host." : runtimeError);
                SyncStatusBarToUi();
                return false;
            }
        }
        (void)FinishTilemapStroke(false);
        sequencerEditor_.Pause();
        ClearTimelinePreview();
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
    reg("stop", [this, stopPlayHandler](const EditorCommandPayload&) {
        if (xamlInlinePreviewActive_) return ExecuteCommand("xaml_set_preview_mode", {});
        return stopPlayHandler(false);
    });
    reg("stop_keep", [stopPlayHandler](const EditorCommandPayload&) { return stopPlayHandler(true); });
    reg("toggle_play", [this](const EditorCommandPayload&) {
        if (xamlInlinePreviewActive_) return ExecuteCommand("stop", {});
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
            // Never transfer input ownership to Inline while a Play session owns
            // the editor viewport, or while an external start/stop is in flight.
            if (!xamlInlinePreviewActive_ && (ActiveRuntimeBridge().IsRunning() ||
                pendingExternalPlayStop_.has_value() ||
                (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()))) {
                return false;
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
            bool reloaded = false;
            std::string err;
            if (ok && forceReload) {
                reloaded = uiPreviewRunner_->HotReloadXaml(
                    RelativeProjectPath(activeXamlPath_), xamlController_.SourceText(), &err);
            } else if (!ok) {
                ok = uiPreviewRunner_->Start(&err);
                reloaded = ok && forceReload;
            }
            if (ok) {
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    if (!xamlPreviewSurfaceNodeId_.IsValid() || !appHost_.World().IsAlive(xamlPreviewSurfaceNodeId_)) {
                        xamlPreviewSurfaceNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlInlinePreviewSurface");
                    }
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlInlinePreviewMode", {aero::UnifiedValue{true}});
                }
                if (forceReload && !reloaded) {
                    AppendConsoleLog(ConsoleSeverity::Warn, "XamlPreview",
                        "Reload failed; keeping the previous preview. " + err);
                } else {
                    AppendConsoleLog(ConsoleSeverity::Info, "XamlPreview",
                        reloaded ? "Rebuilt inline XAML Preview." : "Switched XAML canvas to Live Interactive Preview.");
                }
                for (const auto& item : uiPreviewRunner_->DrainLogs()) {
                    ConsoleSeverity sev = ConsoleSeverity::Info;
                    if (item.severity >= 2) sev = ConsoleSeverity::Error;
                    else if (item.severity == 1) sev = ConsoleSeverity::Warn;
                    AppendConsoleLog(sev, "UISandbox", item.message);
                }
                if (reloaded) {
                    (void)InvokeShellMethod(appHost_, "HostLiveXamlPreviewChanged", {aero::StringValue{std::string_view{"inline"}}});
                    if (xamlFocusGraphOn_) SyncXamlFocusGraphToUi(true, true);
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
    auto pruneSelectedSequencerKeys = [this]() { PruneSelectedSequencerKeys(); };

    auto syncAfterUndoRedo = [this]() { SyncAfterUndoRedo(); };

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

    auto syncAfterCellReplay = [this]() {
        SyncSceneViewportOverlaysToUi();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
    };

    reg("undo", [this, syncAfterUndoRedo, syncAfterCellReplay, snapshotNodeActiveStates, syncChangedNodeActiveStates](const EditorCommandPayload&) {
        if (IsMotionPointEditMode()) {
            EndMotionPointPointer(true);
            motionPointPointer_ = {};
        }
        if (IsMotionPenMode() && motionPenDraft_.Pop()) {
            (void)RenderMotionViewportAndPublishTexture();
            return true;
        }
        terrainProbeX_ = terrainProbeY_ = terrainProbeEndX_ = terrainProbeEndY_ = -1;
        terrainProbePath_.clear();
        if (IsTilemapEditingLocked()) return false;
        const auto prevActive = snapshotNodeActiveStates();
        const detail::TilemapReplayUiScope replay(this);
        const bool ok = transactionBus_.Undo();
        if (ok && replay.CellsOnly()) syncAfterCellReplay();
        else {
            if (ok) syncChangedNodeActiveStates(prevActive);
            syncAfterUndoRedo();
        }
        return ok;
    });

    reg("redo", [this, syncAfterUndoRedo, syncAfterCellReplay, snapshotNodeActiveStates, syncChangedNodeActiveStates](const EditorCommandPayload&) {
        if (IsMotionPointEditMode()) {
            EndMotionPointPointer(true);
            motionPointPointer_ = {};
        }
        terrainProbeX_ = terrainProbeY_ = terrainProbeEndX_ = terrainProbeEndY_ = -1;
        terrainProbePath_.clear();
        if (IsTilemapEditingLocked()) return false;
        const auto prevActive = snapshotNodeActiveStates();
        const detail::TilemapReplayUiScope replay(this);
        const bool ok = transactionBus_.Redo();
        if (ok && replay.CellsOnly()) syncAfterCellReplay();
        else {
            if (ok) syncChangedNodeActiveStates(prevActive);
            syncAfterUndoRedo();
        }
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
        if (!appHost_.InvokeScriptMethod(rootObj, "HostOpenUndoHistoryDialog")) return false;
        SyncUndoHistoryToUi();
        return true;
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
    auto createTilemapLayerEntity = [this](std::uint64_t preferredGridOrLayerId, std::string_view layerKindStr, std::string_view explicitName) -> bool {
        return CreateTilemapLayerEntity(preferredGridOrLayerId, layerKindStr, explicitName);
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
            (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "LayerKind", "Visual");
            (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "SortingOrder", "0");
            (void)working.SetPropertyDirectWithoutUndo(layerId, "TilemapLayer", "CollisionEnabled", "false");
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
                if (extraCard == "CameraComponent" && cameraOrtho2D_) {
                    (void)working.SetPropertyDirectWithoutUndo(nid, "CameraComponent", "Projection", "Orthographic2D");
                    const std::string position = std::to_string(cameraTarget_.x) + "," +
                        std::to_string(cameraTarget_.y) + ",10";
                    (void)working.SetPropertyDirectWithoutUndo(nid, "Transform", "Position", position);
                } else if (extraCard == "MeshRenderer3D") {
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
            if (!srcNode || id == working.SceneRootId()) continue;
            const auto source = *srcNode;
            std::map<std::string, bool> scriptCards;
            for (const auto& nr : working.Nodes()) {
                if (nr.meta.nodeId == id) { scriptCards = nr.scriptCardEnabled; break; }
            }
            const std::uint64_t dupId = working.CreateNode(source.name + "_Copy", source.parentId);
            if (dupId == 0u) continue;
            for (const auto& cid : source.attachedCardIds) {
                (void)working.AddComponentCard(dupId, cid);
            }
            for (auto& nr : working.NodesMutable()) {
                if (nr.meta.nodeId == dupId) { nr.scriptCardEnabled = std::move(scriptCards); break; }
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
    const auto openSceneSettings = [this](const EditorCommandPayload&) {
        if (activeEditorMode_ != EditorContextMode::Scene || activeScenePath_.empty() ||
            assetDb_.IsInPrefabIsolation() || ActiveRuntimeBridge().IsRunning()) return false;
        inspectorLocked_ = false;
        lockedInspectorEntityIds_.clear();
        SelectSceneEntity(0u, false, false);
        inspectorSceneSettingsPath_ = activeScenePath_;
        SyncInspectorToUi();
        return true;
    };
    reg("open_scene_settings", openSceneSettings);
    reg("select_scene_script_owner", openSceneSettings); // old shortcut/menu compatibility
    auto regCompOp = [this, &reg](std::string cmdId) {
        reg(cmdId, [this, op = cmdId](const EditorCommandPayload& payload) {
            if (payload.componentName.empty()) return false;
            if (op == "attach_script" || op == "detach_script") {
                if (ActiveRuntimeBridge().IsRunning()) return false;
                if (op == "attach_script" && ShowingSceneSettings()) {
                    RegisterScriptTypesIntoSchemaRegistry();
                    const auto* schema = schemaRegistry_.FindSchema(payload.componentName);
                    if (!schema || schema->category != "Scripts") return false;
                    const auto owner = schemaDoc_.EnsureSceneRoot();
                    return owner != 0u && AttachScriptComponent(owner, payload.componentName);
                }
                const auto targets = EffectiveInspectorEntityIds();
                if (targets.size() != 1u) return false;
                return op == "attach_script"
                    ? AttachScriptComponent(targets.front(), payload.componentName)
                    : DetachScriptComponent(targets.front(), payload.componentName);
            }
            if (selectedEntityId_ == 0u) return false;
            return op == "add_component"
                ? AddBuiltInComponent(selectedEntityId_, payload.componentName)
                : RemoveBuiltInComponent(selectedEntityId_, payload.componentName);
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
        if (xamlText.empty()) xamlText = xamlController_.SourceText();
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
        bool sequencerOk = true;
        // Save dirty clips without changing the active document or playhead.
        for (const auto& tab : openDocumentTabs_) {
            if (tab.assetKind != DocumentAssetKind::Sequencer || !IsDocumentTabDirty(tab)) continue;
            const std::string key = ToUtf8GenericStr(tab.absPath);
            std::error_code ec;
            const bool activeClip = !activeSequencerPath_.empty() &&
                (tab.absPath == activeSequencerPath_ || std::filesystem::equivalent(tab.absPath, activeSequencerPath_, ec));
            const auto buffer = seqBuffersByPath_.find(key);
            const std::string text = activeClip ? sequencerEditor_.SerializeToText()
                : (buffer == seqBuffersByPath_.end() ? std::string{} : buffer->second);
            if (text.empty() || !WriteFileUtf8(tab.absPath, text)) {
                sequencerOk = false;
                AppendConsoleLog(ConsoleSeverity::Error, "Sequencer", "Save failed: " + tab.relPath);
                continue;
            }
            seqBuffersByPath_[key] = text;
            seqSavedBuffersByPath_[key] = text;
            sessionModifiedRelPaths_.insert(tab.relPath);
            AppendConsoleLog(ConsoleSeverity::Info, "Sequencer", "Saved .aseq clip: " + tab.relPath);
        }
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();
        return sceneOk && scriptOk && xamlOk && sequencerOk;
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
    reg("return_to_active_scene", [this](const EditorCommandPayload&) {
        if (activeScenePath_.empty()) return ExecuteCommand("show_entity_inspector");
        EditorCommandPayload scene{};
        scene.assetPath = RelativeProjectPath(activeScenePath_);
        return ExecuteCommand("select_document_tab", scene);
    });
    reg("save_active_document", [this](const EditorCommandPayload& payload) {
        const auto tab = std::find_if(openDocumentTabs_.begin(), openDocumentTabs_.end(),
            [this](const auto& candidate) { return candidate.relPath == activeDocumentRelPath_; });
        if (tab == openDocumentTabs_.end()) return false;
        const std::string path = tab->relPath;
        const DocumentAssetKind kind = tab->assetKind;
        bool ok = false;
        switch (kind) {
        case DocumentAssetKind::Scene: ok = SaveActiveScene(nullptr); break;
        case DocumentAssetKind::Xaml: ok = ExecuteCommand("save_xaml", payload); break;
        case DocumentAssetKind::Script: {
            EditorCommandPayload script = payload;
            if (script.textPayload.empty()) {
                aero::UnifiedValue result{};
                const auto root = appHost_.RootScriptObject();
                if (root.valid() && appHost_.InvokeScriptMethod(root, "HostGetScriptBuffer", {}, &result)) {
                    (void)ReadUnifiedValueString(appHost_, result, script.textPayload);
                }
            }
            ok = ExecuteCommand("save_hotreload", script);
            break;
        }
        case DocumentAssetKind::Motion: ok = SaveActiveMotion(nullptr); break;
        case DocumentAssetKind::Sequencer: ok = SaveActiveSequencer(nullptr); break;
        case DocumentAssetKind::Graph: ok = SaveActiveGraph(nullptr); break;
        default:
            if (inspectorShowingAsset_ && path == inspectedAssetPath_) {
                if (inspectedAssetKind_ == InspectedAssetKind::Material) ok = ExecuteCommand("mat_save", payload);
                else if (inspectedAssetKind_ == InspectedAssetKind::Texture) ok = ExecuteCommand("tex_save_import", payload);
                else if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf) ok = ExecuteCommand("gltf_save_import", payload);
            }
            break;
        }
        const std::string message = (ok ? "Saved: " : "Could not save: ") + path;
        if (!ok) AppendConsoleLog(ConsoleSeverity::Error, "Documents", message);
        const auto root = appHost_.RootScriptObject();
        if (root.valid()) (void)appHost_.InvokeScriptMethod(root, "HostShowViewportToast",
            {aero::UnifiedValue{aero::StringValue{std::string_view{message}}}});
        return ok;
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
                SetGameInputKey(payload.keyCode, isDown, static_cast<std::uint8_t>(payload.modifiers & 7));
                // The new host resolves unhandled keys via its project InputMap.
                // Sending a second action here would let HUD Space also trigger Jump.
                if (!xamlInlinePreviewActive_ && externalRuntimeBridge_ &&
                    externalRuntimeBridge_->SupportsHudKeyboard()) return true;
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
    reg("game_input_blur", [this](const EditorCommandPayload&) {
        if (externalRuntimeBridge_) externalRuntimeBridge_->ReleaseInputKeys();
        return true;
    });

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
        HandleViewportPointerMove(nx, ny, payload.modifiers, payload.GetExtraBool("leftHeld", true));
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
    const auto listenerNode = [this](const EditorCommandPayload& p) {
        return static_cast<std::uint32_t>(p.GetExtraInt("nodeIndex", motionEditor_.SelectedNodeIndex()));
    };
    const auto listenerMachine = [this](const EditorCommandPayload& p) {
        const auto specified = p.GetExtraInt("stateMachineIndex", -1);
        if (specified >= 0 && specified <= UINT32_MAX) return static_cast<std::uint32_t>(specified);
        return motionEditor_.ActiveStateMachineIndex();
    };
    reg("motion_listener_upsert", [this, listenerNode, listenerMachine](const EditorCommandPayload& p) {
        const auto node = listenerNode(p);
        if (motionInteractivePreview_ || IsMotionNodeLocked(node)) return false;
        const auto input = static_cast<std::uint32_t>(p.GetExtraInt("inputIndex", -1));
        const auto inputs = motionEditor_.GetInputs();
        const auto it = std::find_if(inputs.begin(), inputs.end(), [input](const auto& i) { return i.index == input; });
        const auto ev = p.GetExtraInt("eventType", -1);
        if (it == inputs.end() || it->kind > 2u || (ev < 0 || ev > 5 || ev == 4)) return false;
        if (!motionEditor_.UpsertShapeListener(node, listenerMachine(p), static_cast<std::uint8_t>(ev),
                it->kind, input, static_cast<float>(p.GetExtraDouble("value", p.floatVal)),
                static_cast<std::uint32_t>(p.GetExtraInt("listenerIndex", -1)))) return false;
        SyncMotionNodeInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_listener_remove", [this, listenerNode](const EditorCommandPayload& p) {
        const auto node = listenerNode(p);
        if (motionInteractivePreview_ || IsMotionNodeLocked(node) ||
            !motionEditor_.RemoveShapeListener(node, static_cast<std::uint32_t>(p.GetExtraInt("listenerIndex", -1))))
            return false;
        SyncMotionNodeInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_listener_menu", [this, listenerNode](const EditorCommandPayload& p) {
        if (motionInteractivePreview_ || !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto node = listenerNode(p);
        if (IsMotionNodeLocked(node)) return false;
        const auto rt = appHost_.RootScriptObject();
        if (!rt.valid()) return false;
        const auto event = p.GetExtraInt("eventType", -1);
        if (event < 0 || event > 5 || event == 4) return false;
        const auto inputs = motionEditor_.GetInputs();
        (void)appHost_.InvokeScriptMethod(rt, "HostBeginMotionListenerMenu", {});
        const auto add = [&](std::string_view label, std::int64_t input, std::int64_t kind, std::int64_t ref) {
            (void)appHost_.InvokeScriptMethod(rt, "HostAddMotionListenerChoice",
                {aero::UnifiedValue{aero::StringValue{label}}, aero::UnifiedValue{static_cast<std::int64_t>(node)},
                 aero::UnifiedValue{event}, aero::UnifiedValue{input}, aero::UnifiedValue{kind}, aero::UnifiedValue{ref}});
        };
        for (const auto& it : inputs) if (it.kind <= 2u) add(it.name, it.index, it.kind, -1);
        for (const auto& l : motionEditor_.GetShapeListeners(node)) {
            if (l.eventType != event || l.stateMachineIndex != motionEditor_.ActiveStateMachineIndex()) continue;
            const auto it = std::find_if(inputs.begin(), inputs.end(), [&](const auto& i) { return i.index == l.inputIndex; });
            const std::string label = "Remove: " + (it != inputs.end() ? it->name : std::to_string(l.inputIndex));
            add(label, -1, -1, l.index);
        }
        (void)appHost_.InvokeScriptMethod(rt, "HostOpenMotionListenerMenu",
            {aero::UnifiedValue{aero::FloatValue{static_cast<float>(p.GetExtraDouble("x", 0.0))}},
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(p.GetExtraDouble("y", 0.0))}}});
        return true;
    });
    const auto selectMotionScope = [this](const EditorCommandPayload& p, bool board) {
        if (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto i = p.GetExtraInt(board ? "artboardIndex" : "stateMachineIndex", -1);
        if (i < 0 || i > UINT32_MAX) return false;
        const auto idx = static_cast<std::uint32_t>(i);
        if (board ? idx == motionEditor_.ActiveArtboardIndex() : idx == motionEditor_.ActiveStateMachineIndex())
            return true;
        const bool resume = motionInteractivePreview_;
        if (resume) (void)SetMotionInteractivePreview(false);
        if (motionPointPointer_.pressed) EndMotionPointPointer(true);
        if (motionEditor_.IsLiveDragActive()) motionEditor_.CancelLiveDrag();
        const bool ok = board ? motionEditor_.SelectArtboard(idx) : motionEditor_.SelectStateMachine(idx);
        if (!ok) {
            if (resume) (void)SetMotionInteractivePreview(true);
            return false;
        }
        if (board) {
            motionLockedNodes_.clear();
            motionMaskSourceIndex_ = MOTION_EDITOR_INVALID_INDEX;
            motionStageZoom_ = 1.0f;
            motionStagePanX_ = motionStagePanY_ = 0.0f;
        }
        motionToolId_ = "select";
        selectedSequencerKeys_.clear();
        inspectorShowingMotionState_ = false;
        lastSyncedMotionSmLayer_.clear();
        lastSyncedMotionSmActive_.clear();
        lastSyncedMotionSmPrev_.clear();
        lastSyncedMotionSmCurrent_.clear();
        AttachMotionPreviewWorld();
        SyncMotionToUi();
        if (resume) (void)SetMotionInteractivePreview(true);
        else (void)RenderMotionViewportAndPublishTexture();
        return true;
    };
    reg("motion_select_artboard", [selectMotionScope](const EditorCommandPayload& p) { return selectMotionScope(p,true); });
    reg("motion_select_state_machine", [selectMotionScope](const EditorCommandPayload& p) { return selectMotionScope(p,false); });
    const auto openMotionScopeMenu = [this](int type) {
        const auto root = appHost_.RootScriptObject();
        if (!root.valid() || !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        (void)appHost_.InvokeScriptMethod(root, "HostBeginMotionScopeMenu", {aero::UnifiedValue{static_cast<std::int64_t>(type)}});
        const auto add = [&](std::string_view label, std::int64_t id, bool selected) {
            (void)appHost_.InvokeScriptMethod(root, "HostAddMotionScopeMenuLine",
                {aero::UnifiedValue{aero::StringValue{label}},aero::UnifiedValue{id},aero::UnifiedValue{selected}});
        };
        if (type == 0) {
            for (const auto& a : motionEditor_.GetArtboards())
                add(a.name.empty() ? "[Unnamed Artboard]" : a.name, a.index, a.index == motionEditor_.ActiveArtboardIndex());
        } else if (type == 1) {
            for (const auto& m : motionEditor_.GetStateMachines())
                add(m.name.empty() ? "[Unnamed State Machine]" : m.name, m.index, m.index == motionEditor_.ActiveStateMachineIndex());
        } else {
            for (const auto& line : motionInteractiveTrace_) add(line, -1, false);
            if (motionInteractiveTrace_.empty()) add("No transitions recorded", -1, false);
        }
        (void)appHost_.InvokeScriptMethod(root, "HostOpenMotionScopeMenu", {});
        return true;
    };
    reg("motion_open_artboard_selector", [openMotionScopeMenu](const EditorCommandPayload&) { return openMotionScopeMenu(0); });
    reg("motion_open_state_machine_selector", [openMotionScopeMenu](const EditorCommandPayload&) { return openMotionScopeMenu(1); });
    reg("motion_open_nested_component_editor", [this](const EditorCommandPayload& p) {
        if (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d() || motionInteractivePreview_) return false;
        SyncMotionStructureEditorsToUi(0, static_cast<std::uint32_t>(p.GetExtraInt("nodeIndex", motionEditor_.SelectedNodeIndex())));
        return true;
    });
    reg("motion_add_nested_component", [this](const EditorCommandPayload& p) {
        if (motionInteractivePreview_ || motionStageMode_ != MotionStageMode::Design) return false;
        const auto board = static_cast<std::uint32_t>(p.GetExtraInt("artboardIndex", -1));
        const auto parent = static_cast<std::uint32_t>(p.GetExtraInt("parentNodeIndex", -1));
        if (parent != MOTION_EDITOR_INVALID_INDEX && IsMotionNodeLocked(parent)) return false;
        std::uint32_t result = MOTION_EDITOR_INVALID_INDEX;
        if (!motionEditor_.AddNestedArtboard(board, p.GetExtraString("name"), parent, &result)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Motion", "Cannot add this nested artboard (check source and dependency cycles).");
            return false;
        }
        (void)motionEditor_.SelectNode(result);
        SyncMotionToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_set_nested_component", [this](const EditorCommandPayload& p) {
        if (motionInteractivePreview_ || motionStageMode_ != MotionStageMode::Design) return false;
        const auto node = static_cast<std::uint32_t>(p.GetExtraInt("nodeIndex", motionEditor_.SelectedNodeIndex()));
        MotionAuthoringController::MotionNestedArtboardView value{};
        if (IsMotionNodeLocked(node) || !motionEditor_.GetNestedArtboard(node, value)) return false;
        const auto board = static_cast<std::uint32_t>(p.GetExtraInt("artboardIndex", value.artboardIndex));
        const auto kind = p.GetExtraInt("driverKind", board == value.artboardIndex ? value.driverKind : 0);
        if (kind < 0 || kind > 2) return false;
        if (board != value.artboardIndex || kind != value.driverKind) value.driverIndex = MOTION_EDITOR_INVALID_INDEX;
        value.artboardIndex = board;
        value.driverKind = static_cast<std::uint8_t>(kind);
        value.driverIndex = static_cast<std::uint32_t>(p.GetExtraInt("driverIndex", value.driverIndex));
        value.speed = static_cast<float>(p.GetExtraDouble("speed", value.speed));
        value.playing = p.GetExtraBool("playing", value.playing);
        if (!motionEditor_.SetNestedArtboard(node, value)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Motion", "Cannot configure this component (check source, driver and dependency cycles).");
            return false;
        }
        SyncMotionToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_open_transition_trace", [openMotionScopeMenu](const EditorCommandPayload&) { return openMotionScopeMenu(2); });
    reg("motion_preview_start", [this](const EditorCommandPayload&) { return SetMotionInteractivePreview(true); });
    reg("motion_preview_stop", [this](const EditorCommandPayload&) {
        const bool ok = SetMotionInteractivePreview(false);
        (void)RenderMotionViewportAndPublishTexture();
        return ok;
    });
    reg("motion_preview_reset", [this](const EditorCommandPayload&) {
        return motionInteractivePreview_ && SetMotionInteractivePreview(true);
    });
    reg("motion_preview_pointer_leave", [this](const EditorCommandPayload&) {
        if (!motionInteractivePreview_) return false;
        RouteMotionInteractivePointer(-1.0f, -1.0f, 3);
        return true;
    });
    reg("motion_viewport_pointer_down", regMotionVpDown);
    reg("motion_vp_down", regMotionVpDown);
    reg("motion_viewport_pointer_move", regMotionVpMove);
    reg("motion_vp_move", regMotionVpMove);
    reg("motion_viewport_pointer_up", regMotionVpUp);
    reg("motion_vp_up", regMotionVpUp);
    reg("motion_viewport_wheel", regMotionVpWheel);
    reg("motion_vp_wheel", regMotionVpWheel);

    auto regMotionEditMode = [this](const EditorCommandPayload& payload) {
        if (motionInteractivePreview_) (void)SetMotionInteractivePreview(false);
        if (motionVectorDrag_.kind != MotionVectorDragKind::None)
            HandleMotionViewportPointerUp(lastPointerNormX_,lastPointerNormY_,0);
        motionPenDraft_.Clear();
        EndMotionPointPointer(true);
        if (motionToolId_ == "pen" || motionToolId_ == "points") motionToolId_ = "select";
        motionPenEditing_ = false;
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
        if ((t == "pen" || t == "points" || t == "weight") && (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d() ||
            activeEditorMode_ != EditorContextMode::Motion ||
            (motionStageMode_ != MotionStageMode::Design &&
             !(t == "points" && motionStageMode_ == MotionStageMode::Animate)))) return false;
        if (t == "points" && motionStageMode_ == MotionStageMode::Animate) {
            motionEditor_.Pause();
            motionScrubForceSeek_ = true;
            (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime());
        }
        if (t != motionToolId_) {
            if (motionVectorDrag_.kind != MotionVectorDragKind::None)
                HandleMotionViewportPointerUp(lastPointerNormX_,lastPointerNormY_,0);
            motionPenDraft_.Clear();
            EndMotionPointPointer(true);
            motionPointPointer_ = {};
            motionPointCursor_ = StudioCursorShape::Arrow;
        }
        if (t != "pen") {
            motionPenEditing_ = false;
        } else if (motionPenDraft_.Anchors().empty() && !motionPointPointer_.pressed) {
            const auto nodes = motionEditor_.GetNodes();
            const auto selected = motionEditor_.SelectedNodeIndex();
            motionPenEditing_ = selected < nodes.size() &&
                nodes[selected].kind == static_cast<decltype(nodes[0].kind)>(aero::motion::MotionNodeKind::Shape);
        }
        motionToolId_ = t;
        if (t == "ik") {
            motionIkModeEnabled_ = !motionIkModeEnabled_;
            if (!motionIkModeEnabled_ && motionEditor_.IsLoaded()) {
                motionEditor_.ClearAllIkTargetOverrides();
            }
            SetSelectToolOnly(false);
            SetGizmoMode(StudioGizmoMode::Translate);
        } else if (t == "select" || t == "pan" || t == "points" || (t == "pen" && motionPenEditing_)) {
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
    reg("motion_weight_vertex", [this](const EditorCommandPayload& p) {
        if (motionInteractivePreview_ || motionStageMode_ != MotionStageMode::Design || motionToolId_ != "weight") return false;
        auto& point = motionPointPointer_;
        if (point.node != motionEditor_.SelectedNodeIndex() || IsMotionNodeLocked(point.node)) return false;
        const bool mesh = !motionEditor_.GetImageMeshPoints(point.node,point.path).empty();
        const auto weights = mesh ? motionEditor_.GetImageMeshVertexWeights(point.node,point.path,point.vertex) :
            motionEditor_.GetVectorVertexWeights(point.node,point.path,point.vertex);
        std::string message = mesh ? "This image mesh has no editable bone palette."
            : "Auto-bind this path to bones before editing weights.";
        if (!weights.empty()) {
            int count = static_cast<int>(weights.size());
            int index = std::clamp(point.part,0,count-1);
            const int nudge = p.GetExtraInt("paletteStep",0) > 0 ? 1 : (p.GetExtraInt("paletteStep",0) < 0 ? -1 : 0);
            index = (index+nudge+count)%count;
            point.part = index;
            const auto& row = weights[static_cast<std::size_t>(index)];
            float value = row.weight;
            const float delta = static_cast<float>(p.GetExtraDouble("weightDelta",0.0));
            if (delta != 0.0f) {
                value = std::clamp(value+delta,0.0f,1.0f);
                const bool edited = mesh ? motionEditor_.SetImageMeshVertexWeight(point.node,point.path,point.vertex,row.paletteIndex,value)
                    : motionEditor_.SetVectorVertexWeight(point.node,point.path,point.vertex,row.paletteIndex,value);
                if (!edited) return false;
                SyncAfterMotionPointEdit();
            }
            const auto nodes = motionEditor_.GetNodes();
            const std::string name = row.boneNodeIndex < nodes.size() ? nodes[row.boneNodeIndex].name : "Local";
            message = name + ": " + std::to_string(static_cast<int>(std::lround(value*100.0f))) +
                "%  |  Left/Right: bone  |  Up/Down: weight";
            if (mesh) message += "  |  Shift-click: brush  |  Ctrl+Shift-click: subtract";
        }
        if (const auto root = appHost_.RootScriptObject(); root.valid())
            (void)appHost_.InvokeScriptMethod(root,"HostShowViewportToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{message}}}});
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_point_cancel", [this](const EditorCommandPayload&) {
        if (!IsMotionPointEditMode()) return false;
        EndMotionPointPointer(true);
        motionPointPointer_ = {};
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_point_delete", [this](const EditorCommandPayload&) { return DeleteActiveMotionPoint(); });
    reg("motion_point_smooth", [this](const EditorCommandPayload&) { return ChangeActiveMotionPointKind(2); });
    reg("motion_point_corner", [this](const EditorCommandPayload&) { return ChangeActiveMotionPointKind(0); });
    reg("motion_vector_cancel_transform", [this](const EditorCommandPayload&) {
        if (motionVectorDrag_.kind == MotionVectorDragKind::None) return false;
        motionEditor_.CancelLiveDrag();
        motionVectorDrag_ = {};
        motionGizmoDragging_ = false;
        motionDragNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
        activeGizmoAxis_ = hoveredGizmoAxis_ = StudioGizmoAxis::None;
        SyncInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        UpdateMouseCursor();
        return true;
    });
    reg("motion_pen_finish", [this](const EditorCommandPayload&) {
        return CommitMotionPenDraft(false);
    });
    reg("motion_pen_cancel", [this](const EditorCommandPayload&) {
        if (!IsMotionPenMode() || motionPenDraft_.Anchors().empty()) return false;
        motionPenDraft_.Clear();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_pen_delete_anchor", [this](const EditorCommandPayload&) {
        if (!IsMotionPenMode() || !motionPenDraft_.Pop()) return false;
        (void)RenderMotionViewportAndPublishTexture();
        return true;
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
        bool handledSceneBinding = false;
        if (ShowingSceneSettings()) {
            for (auto& node : schemaDoc_.NodesMutable()) {
                if (node.meta.nodeId != targetIds.front()) continue;
                if (auto binding = node.scriptCardEnabled.find(cardKey); binding != node.scriptCardEnabled.end()) {
                    binding->second = nextEnabled;
                    handledSceneBinding = true;
                }
                break;
            }
            if (!handledSceneBinding) return false;
        } else {
            for (const auto id : targetIds) {
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, cardKey, "Enabled", nextEnabled ? "true" : "false");
            }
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

    reg("open_outliner_entity_script", [this](const EditorCommandPayload& payload) {
        return OpenOutlinerEntityScript(payload.entityId);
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

    // The inspector picker, inspector drop, and palette drop must bind a legacy
    // PNG atlas and its imported dimensions as one undoable change.
    const auto bindTilemapAtlas = [this](const std::vector<std::uint64_t>& nodes, std::string_view requestedCard, std::string path) {
        return BindTilemapAtlas(nodes, requestedCard, std::move(path));
    };

    auto regPropEdit = [this, &reg, bindTilemapAtlas](std::string cmdId, bool commitNow) {
        reg(std::move(cmdId), [this, commitNow, bindTilemapAtlas](const EditorCommandPayload& payload) {
            if (payload.propPath == "SceneSettings/Name") {
                if (!commitNow || !ShowingSceneSettings() || ActiveRuntimeBridge().IsRunning()) return false;
                const std::string prev = schemaDoc_.GetDocumentName();
                const std::string& next = payload.textPayload;
                if (next.empty() || next.size() > 240u || next.find('"') != std::string::npos ||
                    std::any_of(next.begin(), next.end(), [](unsigned char ch) { return ch < 32; })) {
                    AppendConsoleLog(ConsoleSeverity::Warn, "Scene", "Use a nonempty scene name without quotes or newlines.");
                    SyncInspectorToUi();
                    return false;
                }
                if (prev == next) return true;
                const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Rename Scene", prev, next, [this](const std::string& name) { schemaDoc_.SetDocumentName(name); }));
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    lastSyncedIdentityHeaderKey_.clear();
                    SyncInspectorToUi();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                }
                return ok;
            }
            constexpr std::string_view bindingSuffix = "/__SceneBindingEnabled";
            if (payload.propPath.size() > bindingSuffix.size() &&
                payload.propPath.compare(payload.propPath.size() - bindingSuffix.size(), bindingSuffix.size(), bindingSuffix) == 0) {
                if (!commitNow || !ShowingSceneSettings() || ActiveRuntimeBridge().IsRunning()) return false;
                EditorCommandPayload toggle = payload;
                toggle.componentName = payload.propPath.substr(0, payload.propPath.size() - bindingSuffix.size());
                toggle.SetExtraBool("hasBoolVal", true);
                return ExecuteCommand("toggle_component_enabled", toggle);
            }
            if (payload.propPath.rfind("MotionText/", 0) == 0) {
                if (!commitNow || payload.editPhase == 3) return true;
                if (activeEditorMode_ != EditorContextMode::Motion || motionEditor_.IsPlaying() ||
                    motionInteractivePreview_ || motionStageMode_ != MotionStageMode::Design) return false;
                const auto node=motionEditor_.SelectedNodeIndex();
                MotionAuthoringController::TextView text;
                if(node==MOTION_EDITOR_INVALID_INDEX||IsMotionNodeLocked(node)||!motionEditor_.GetText(node,text))return false;
                const auto key=std::string_view(payload.propPath).substr(11u);
                if(key=="Content")text.text=payload.textPayload;
                else if(key=="FontFamily")text.fontFamily=payload.textPayload;
                else if(key=="Size")text.fontSize=payload.floatVal;
                else if(key=="PathOffset"){
                    if(!text.pathAttached||!std::isfinite(payload.floatVal))return false;
                    text.pathStartOffset=payload.floatVal*(text.pathOffsetIsPercent?0.01f:1.0f);
                }else if(key=="PathReverse"){
                    if(!text.pathAttached)return false;
                    text.pathReversed=payload.GetExtraBool("hasBoolVal",false)?payload.boolVal:(payload.boolVal||payload.floatVal>0.5f);
                }
                else if(key=="Weight"){
                    if(!std::isfinite(payload.floatVal)||payload.floatVal<1.0f||payload.floatVal>1000.0f)return false;
                    text.fontWeight=static_cast<std::uint16_t>(std::lround(payload.floatVal));
                }else if(key=="Anchor"){
                    if(!std::isfinite(payload.floatVal)||payload.floatVal<0.0f||payload.floatVal>2.0f)return false;
                    text.anchor=static_cast<std::uint8_t>(payload.floatVal);
                }else if(key=="Italic")text.italic=payload.GetExtraBool("hasBoolVal",false)?payload.boolVal:(payload.boolVal||payload.floatVal>0.5f);
                else if(key=="Color"){
                    text.argb=0u;
                    for(const char* channel:{"colorA","colorR","colorG","colorB"}){
                        const auto f=payload.GetExtraDouble(channel,-1.0);
                        if(!std::isfinite(f)||f<0.0||f>1.0)return false;
                        text.argb=(text.argb<<8u)|static_cast<std::uint32_t>(std::lround(f*255.0));
                    }
                }else return false;
                if(!motionEditor_.SetText(node,text)){SyncInspectorToUi();return false;}
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncDocumentTabsToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
            if (payload.propPath.rfind("MotionPaint/", 0) == 0) {
                if (!commitNow || payload.editPhase == 3) return true;
                if (activeEditorMode_ != EditorContextMode::Motion || motionEditor_.IsPlaying() ||
                    motionStageMode_ == MotionStageMode::StateMachine) return false;
                const auto node = motionEditor_.SelectedNodeIndex();
                if (node == MOTION_EDITOR_INVALID_INDEX || IsMotionNodeLocked(node)) return false;
                using P = aero::motion::MotionPropTarget;
                P property{};
                std::uint32_t argb = 0u;
                if (payload.propPath == "MotionPaint/StrokeWidth") {
                    property = P::StrokeWidth;
                } else if (payload.propPath == "MotionPaint/FillColor" || payload.propPath == "MotionPaint/StrokeColor") {
                    property = payload.propPath == "MotionPaint/FillColor" ? P::FillColor : P::StrokeColor;
                    for (const char* channel : {"colorA", "colorR", "colorG", "colorB"}) {
                        const double value = payload.GetExtraDouble(channel, -1.0);
                        if (!std::isfinite(value) || value < 0.0 || value > 1.0) return false;
                        argb = (argb << 8u) | static_cast<std::uint32_t>(std::lround(value * 255.0));
                    }
                } else return false;
                const bool key = motionStageMode_ == MotionStageMode::Animate;
                if (!motionEditor_.EditVectorAppearance(node, property, payload.floatVal, argb, key)) return false;
                if (key) {
                    motionScrubForceSeek_ = true;
                    (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime());
                }
                SyncMotionToUi();
                SyncDocumentTabsToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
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
                            const auto* atlas = (f == "Base" && s.baseColorPath.empty() && !b.empty())
                                ? LoadCachedViewportTexture(b) : nullptr;
                            const bool sliced = atlas && atlas->img.Valid() && !atlas->imp.slices.empty();
                            ok = motionEditor_.AddOrPatchSlotAnim2D(s.name, b, n, e, mk, pk, lt, um, bm, sliced);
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

            if (!isLiveExternalPie && IsTilemapCardId(cardId) && propKey == "TilesetPath") {
                if (!commitNow) return true;
                return bindTilemapAtlas(editableIds, cardId, formattedVal);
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
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("import_texture", [this](const EditorCommandPayload& payload) {
        const auto result = [this](const std::string& message, bool error) {
            AppendConsoleLog(error ? ConsoleSeverity::Warn : ConsoleSeverity::Info, "Assets", message);
            if (const auto shell = appHost_.RootScriptObject(); shell.valid()) {
                (void)appHost_.InvokeScriptMethod(shell, "HostSetAssetImpactText",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{message}}}, aero::UnifiedValue{error}});
            }
            return !error;
        };
        namespace fs = std::filesystem;
        if (assetDb_.ProjectRoot().empty()) return result("Open a project before importing an image.", true);
        const fs::path folder = U8Path(payload.assetPath);
        if (folder.has_root_path() ||
            std::any_of(folder.begin(), folder.end(), [](const fs::path& part) { return part == ".."; })) {
            return result("Choose a folder inside the current project.", true);
        }
        std::error_code ec;
        const auto project = fs::canonical(assetDb_.ProjectRoot(), ec);
        if (ec) return result("Cannot resolve the current project folder.", true);
        const auto target = fs::canonical(project / folder, ec);
        if (ec || !fs::is_directory(target, ec)) return result("The target folder does not exist.", true);
        const auto relativeFolder = target.lexically_relative(project);
        if (relativeFolder.empty() || *relativeFolder.begin() == "..") {
            return result("Choose a folder inside the current project.", true);
        }
        for (const auto& part : relativeFolder) {
            auto name = ToUtf8GenericStr(part);
            for (char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (name == ".git" || name == ".aerocache" || name == "build" || name == "build_aot" ||
                name == "entities" || name == "cooked_assets") {
                return result("This folder is not an asset import target.", true);
            }
        }

        fs::path source = U8Path(payload.GetExtraString("sourcePath"));
        if (source.empty()) {
            if (config_.headless) return result("Provide an absolute sourcePath for headless import.", true);
#ifdef _WIN32
            const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            IFileOpenDialog* dialog = nullptr;
            HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
            if (SUCCEEDED(hr) && dialog != nullptr) {
                DWORD options = 0;
                if (SUCCEEDED(dialog->GetOptions(&options))) {
                    (void)dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
                }
                const COMDLG_FILTERSPEC filters[] = {{L"Images and sprite atlases", L"*.png;*.jpg;*.jpeg"}};
                (void)dialog->SetFileTypes(1, filters);
                (void)dialog->SetTitle(L"Import Image / Sprite Atlas");
                hr = dialog->Show(static_cast<HWND>(cursorManager_.AttachedWindowHandle()));
                if (SUCCEEDED(hr)) {
                    IShellItem* item = nullptr;
                    hr = dialog->GetResult(&item);
                    if (SUCCEEDED(hr) && item != nullptr) {
                        PWSTR path = nullptr;
                        hr = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
                        if (SUCCEEDED(hr) && path != nullptr) source = fs::path(path);
                        CoTaskMemFree(path);
                        item->Release();
                    }
                }
                dialog->Release();
            }
            if (SUCCEEDED(init)) CoUninitialize();
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return true;
            if (source.empty()) return result("Could not select an image file.", true);
#else
            return result("The native image picker is not available on this platform.", true);
#endif
        }
        if (!source.is_absolute() || !fs::is_regular_file(source, ec) || ec) {
            return result("Select an existing PNG or JPEG file.", true);
        }
        auto extension = ToUtf8GenericStr(source.extension());
        for (char& ch : extension) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (extension != ".png" && extension != ".jpg" && extension != ".jpeg") {
            return result("Only PNG and JPEG images can be imported here.", true);
        }

        const auto filename = ToUtf8GenericStr(source.filename());
        if (filename.find_first_of("<>:\"/\\|?*") != std::string::npos ||
            std::any_of(filename.begin(), filename.end(), [](unsigned char ch) { return ch < 32u; })) {
            return result("The image has an invalid file name.", true);
        }
        const auto dest = target / source.filename();
        if (fs::is_symlink(dest, ec)) return result("The destination is a symbolic link.", true);
        ec.clear();
        auto sidecar = dest;
        sidecar += ".import";
        const auto logical = ToUtf8GenericStr((relativeFolder / source.filename()).lexically_normal());
        const bool alreadyInTarget = fs::equivalent(source, dest, ec);
        ec.clear();
        if (!alreadyInTarget) {
            if (fs::exists(dest, ec) || ec || fs::exists(sidecar, ec) || ec) {
                return result("An image or import settings with this name already exists: " + logical, true);
            }
        }

        {
            bridge::StudioImageData data;
            std::string error;
            if (!bridge::StudioImageLoader::LoadRgbaFromFile(source, data, &error) || !data.Valid()) {
                return result(error.empty() ? "Could not decode the selected image." : error, true);
            }
        }
        if (!alreadyInTarget && (!fs::copy_file(source, dest, fs::copy_options::none, ec) || ec)) {
            return result("Could not copy the image: " + ec.message(), true);
        }
        (void)ExecuteCommand("refresh_assets", EditorCommandPayload{});
        EditorCommandPayload open{};
        open.assetPath = logical;
        if (!ExecuteCommand("open_asset", open)) {
            return result("The file is in the project, but its texture editor could not open: " + logical, true);
        }
        return result(std::string(alreadyInTarget ? "Opened " : "Imported ") + logical, false);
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
        const bool bindToScene = payload.GetExtraBool("attachToScene", false);
        if (bindToScene && (!ShowingSceneSettings() || ActiveRuntimeBridge().IsRunning())) return false;
        const auto folder = resolveTargetFolderPrefix(payload, "scripts");
        std::string relPath;
        std::error_code pathError;
        do {
            const auto prefix = bindToScene ? "NewSceneBehaviour" : "NewBehaviour";
            relPath = folder + prefix + std::to_string(newAssetCounter_++) + ".rs";
        } while (std::filesystem::exists(assetDb_.ProjectRoot() / U8Path(relPath), pathError) && !pathError);
        if (pathError) return false;
        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, relPath,
            activeEditorMode_ == EditorContextMode::Scene ? "behavior" : "component", &guid, &err);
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
            if (bindToScene) {
                EditorCommandPayload attach{};
                attach.componentName = ResolveScriptTypeForAssetPath(relPath);
                if (attach.componentName.empty() || !ExecuteCommand("attach_script", attach)) {
                    AppendConsoleLog(ConsoleSeverity::Warn, "Scene", "Created " + relPath + ", but could not bind it. Check script diagnostics.");
                }
            }
            RefreshGitStatus();
            OpenScriptInTab(absPath, !bindToScene);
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
        const auto notify = [this](std::string_view message) {
            const auto root = appHost_.RootScriptObject();
            if (root.valid()) (void)appHost_.InvokeScriptMethod(root, "HostNewSceneResult",
                {aero::UnifiedValue{aero::StringValue{message}}});
        };
        const auto fail = [this, &notify](const std::string& message) {
            AppendConsoleLog(ConsoleSeverity::Error, "Assets", message);
            notify(message);
            return false;
        };
        if (assetDb_.ProjectRoot().empty()) return fail("Open a project before creating a scene.");
        if (!projectSettings_.HasCapability("scene3d") && !projectSettings_.HasCapability("scene2d")) {
            return fail("Scene creation is disabled by this project's capabilities.");
        }
        const std::string folder = resolveTargetFolderPrefix(payload, "scenes");
        std::string name = payload.GetExtraString("sceneName");
        const auto lower = [](std::string value) {
            for (auto& ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return value;
        };
        if (lower(name).size() >= 7 && lower(name).compare(name.size() - 7, 7, ".ascene") == 0) {
            name.resize(name.size() - 7);
        }
        if (!payload.GetExtraString("sceneName").empty()) {
            const std::string device = lower(name.substr(0, name.find('.')));
            const bool reserved = device == "con" || device == "prn" || device == "aux" ||
                device == "nul" || (device.size() == 4u &&
                (device.compare(0, 3, "com") == 0 || device.compare(0, 3, "lpt") == 0) &&
                device[3] >= '0' && device[3] <= '9');
            if (name.empty() || name.size() > 160u || name.front() == ' ' || name.back() == ' ' ||
                name.back() == '.' || name.find_first_of("<>:\"/\\|?*") != std::string::npos || reserved ||
                std::any_of(name.begin(), name.end(), [](unsigned char ch) { return ch < 32u; })) {
                return fail("Use a valid scene file name, without folders or reserved characters.");
            }
        }

        // Asset DB may be between scans. Check the filesystem too, including before reopening a project.
        const auto occupied = [this](const std::string& relative, std::error_code& ec) {
            const bool exists = std::filesystem::exists(assetDb_.ProjectRoot() / U8Path(relative), ec);
            return exists || assetDb_.FindByRelativePath(relative) != nullptr;
        };
        std::error_code ec;
        std::string relPath;
        if (name.empty()) {
            do {
                relPath = folder + "NewScene" + std::to_string(newAssetCounter_++) + ".ascene";
            } while (occupied(relPath, ec) && !ec);
        } else {
            relPath = folder + name + ".ascene";
            if (occupied(relPath, ec)) return fail("A scene already exists: " + relPath);
        }
        if (ec) return fail("Cannot check scene path: " + relPath + " (" + ec.message() + ")");

        realscript::text::AssetGuid guid{};
        std::string err;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const std::string sceneKind = projectSettings_.HasCapability("scene3d") ? "3d" : "2d";
        const bool saved = assetDb_.CreateNewAsset(AssetKind::Scene, relPath, sceneKind, &guid, &err);
        if (saved && assetDb_.BakeAssetThumbnailToCache(guid, nullptr)) ++bakedThumbnailCount_;
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (!saved) return fail("Could not create " + relPath + (err.empty() ? "" : ": " + err));

        notify("");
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
        if (!transactionBus_.Commit(MakeAssetMove(oldRel, newRel))) {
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
        if (!transactionBus_.Commit(MakeAssetMove(oldRel, newRel))) {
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
        const std::string thumbKey = rec->guid.toString();
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::string err;
        const bool removed = assetDb_.DeleteAssetFile(payload.assetPath, &err);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (removed) {
            if (residentAssetThumbnails_.erase(thumbKey) != 0u) {
                appHost_.UnregisterExternalViewportTexture("thumb://" + thumbKey);
            }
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

        const std::string thumbKey = rec->guid.toString();
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::string err;
        const bool removed = assetDb_.DeleteAssetFile(payload.assetPath, &err);
        if (wasWatching) assetDb_.StartBackgroundWatcher();

        if (removed) {
            if (residentAssetThumbnails_.erase(thumbKey) != 0u) {
                appHost_.UnregisterExternalViewportTexture("thumb://" + thumbKey);
            }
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
                const bool frameOpenedScene = activeScenePath_ != rec->absolutePath && cameraOrtho2D_ &&
                    !ActiveRuntimeBridge().IsRunning() &&
                    (!externalRuntimeBridge_ || !externalRuntimeBridge_->IsStartingPlay());
                activeScenePath_ = rec->absolutePath;
                schemaDoc_.SetDocumentGuid(rec->guid);
                schemaDoc_.SetDocumentName(ToUtf8GenericStr(rec->absolutePath.stem()));
                if (frameOpenedScene) FrameOpened2DScene();
                if (HasExternalRuntimeConnected() &&
                    externalRuntimeBridge_->SyncLoadScene(rec->relativePath, false)) {
                    if (frameOpenedScene) SyncEditorCameraToExternalHost();
                    // The scene may have been opened after this UI frame already polled the old texture.
                    lastExternalFramePollFrame_.reset();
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
                CaptureSavedSceneContent();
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
    const auto hubStatus = [this](bool ok, const std::string& msg) {
        (void)InvokeShellMethod(appHost_, "HostSetProjectHubStatus",
            {aero::UnifiedValue{ok}, aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
    };
    const auto canSwitchProject = [this] {
        return assetDb_.ProjectRoot().empty() || (!IsActiveSceneDirty() &&
            std::none_of(openDocumentTabs_.begin(), openDocumentTabs_.end(),
                         [this](const auto& tab) { return IsDocumentTabDirty(tab); }));
    };
    reg("open_project_hub", [this](const EditorCommandPayload&) {
        SyncProjectHubToUi();
        return InvokeShellMethod(appHost_, "HostOpenProjectHub",
            {aero::UnifiedValue{assetDb_.ProjectRoot().empty()}});
    });

    reg("hub_open_recent", [this, canSwitchProject, hubStatus](const EditorCommandPayload& payload) {
        const std::string rawTarget = !payload.projectDir.empty() ? payload.projectDir : payload.textPayload;
        if (rawTarget.empty()) return false;
        if (!canSwitchProject()) {
            hubStatus(false, "Save the current project before switching.");
            return false;
        }
        return QueueProjectSwitch(U8Path(rawTarget));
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

    const auto hubBrowse = [this](bool forCreation) {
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
            (void)dlg->SetTitle(forCreation ? L"Choose an Empty Project Folder" : L"Open AeroStudio Project Folder");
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
        const std::string dir = ToUtf8GenericStr(pickedDir);
        if (forCreation) {
            return InvokeShellMethod(appHost_, "HostSetNewProjectFolder",
                {aero::UnifiedValue{aero::StringValue{std::string_view{dir}}}});
        }
        EditorCommandPayload openPl{};
        openPl.projectDir = dir;
        return ExecuteCommand("hub_open_recent", openPl);
#else
        (void)forCreation;
        return false;
#endif
    };
    reg("hub_browse_folder", [hubBrowse](const EditorCommandPayload&) { return hubBrowse(false); });
    reg("hub_browse_create_folder", [hubBrowse](const EditorCommandPayload&) { return hubBrowse(true); });

    auto regHubCreate = [this, &reg, hubStatus, canSwitchProject](std::string cmdId, TemplateKind kind) {
        reg(std::move(cmdId), [this, kind, hubStatus, canSwitchProject](const EditorCommandPayload& payload) {
            const auto dest = U8Path(payload.projectDir);
            if (payload.projectName.empty() || !dest.is_absolute()) {
                hubStatus(false, "Enter a project name and an absolute location.");
                return false;
            }
            if (!canSwitchProject()) {
                hubStatus(false, "Save the current project before switching.");
                return false;
            }
            const auto& projName = payload.projectName;
            std::string err;
            const bool ok = CreateProjectFromTemplateAndOpen(dest, projName, kind, &err);
            if (!ok) {
                const std::string msg = err.empty() ? "Cannot create the project at that location." : err;
                AppendConsoleLog(ConsoleSeverity::Error, "ProjectHub", msg);
                hubStatus(false, msg);
            } else {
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
    regHubCreate("hub_create_blank3d", TemplateKind::Blank3D);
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


    RegisterMotionAndSequencerCommands();
    RegisterGraphAndTilemapCommands();
    RegisterXamlDesignerCommands();
    RegisterInspectorAndSafetyCommands();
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
    // During handoff only the modal's rendering and the native window pump run.
    // Do not let shortcuts or queued clicks modify a partly mounted project.
    if (projectSwitchRunning_ || pendingProjectSwitch_) return false;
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

    const auto sceneMoveEndsStroke = [](const EditorCommandPayload& payload) {
        const bool outside = payload.GetExtraBool("hasPointer", false) &&
            !(payload.pointerX >= 0.0f && payload.pointerX < 1.0f &&
              payload.pointerY >= 0.0f && payload.pointerY < 1.0f);
        return outside || !payload.GetExtraBool("leftHeld", true);
    };
    for (std::size_t idx = 0; idx < items.size(); ++idx) {
        const auto& item = items[idx];
        const bool sceneMove = item.cmd == "viewport_pointer_move";
        const bool redundant = (sceneMove ||
             item.cmd == "motion_viewport_pointer_move" ||
             item.cmd == "sequencer_viewport_pointer_move" ||
             item.cmd == "xaml_preview_pointer_move" ||
             item.cmd == "motion_scrub_time" ||
             item.cmd == "motion_scrub" ||
             item.cmd == "sequencer_scrub_time" ||
             item.cmd == "xaml_code_hover" ||
             item.cmd == "code_hover") &&
            idx + 1u < items.size() && items[idx + 1u].cmd == item.cmd;
        if (redundant && !sceneMove) continue;
        EditorCommandPayload payload{};
        if (!item.encodedPayload.empty()) {
            (void)EditorCommandPayload::DecodeKeyValue(item.encodedPayload, payload);
        }
        if (redundant) {
            EditorCommandPayload next{};
            (void)EditorCommandPayload::DecodeKeyValue(items[idx + 1u].encodedPayload, next);
            // Coalesce within a run, but keep both sides of a brush leave/release.
            if (sceneMoveEndsStroke(payload) == sceneMoveEndsStroke(next)) continue;
        }
        if (!commandBus_.HasHandler(item.cmd)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "CommandBus", "Unregistered UI command: " + item.cmd);
        }
        commandBus_.Enqueue(item.cmd, std::move(payload));
    }

    return commandBus_.FlushQueue() > 0u;
}

realscript::text::AssetGuid StudioWorkbenchSession::ResolveBuildEntryGuid() const {
    // Publish the configured game, independent of the open editor tab.
    // Missing configured entries are errors, not an invitation to cook another scene.
    if (!projectSettings_.startupScenePath.empty()) {
        const auto* rec = assetDb_.FindByRelativePath(projectSettings_.startupScenePath);
        return rec && rec->kind == AssetKind::Scene ? rec->guid : realscript::text::AssetGuid{};
    }
    if (!projectSettings_.startupXamlPath.empty()) {
        const auto* rec = assetDb_.FindByRelativePath(projectSettings_.startupXamlPath);
        return rec && rec->kind == AssetKind::Xaml ? rec->guid : realscript::text::AssetGuid{};
    }
    auto entryGuid = schemaDoc_.Guid();
    if (!entryGuid.valid() && !activeXamlPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) {
            if (const auto* r = assetDb_.FindByRelativePath(ToUtf8GenericStr(rel))) entryGuid = r->guid;
        }
    }
    return entryGuid;
}

void StudioWorkbenchSession::SyncBuildPublishStateToUi(bool runFreshValidation) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    if (runFreshValidation && !assetDb_.ProjectRoot().empty()) {
        (void)RunProjectValidation();
    }

    const realscript::text::AssetGuid entryGuid = ResolveBuildEntryGuid();

    int reachableCount = 0;
    if (!assetDb_.ProjectRoot().empty() && entryGuid.valid()) {
        const auto reachable = packager_.ComputeReachableAssets(entryGuid);
        reachableCount = static_cast<int>(reachable.size());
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
