#include "SessionInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace aero_studio {

using namespace detail;

namespace {

void ParseFloatsCsv(std::string_view sv, float* outVals, std::size_t maxCount) {
    std::size_t idx = 0u;
    std::size_t pos = 0u;
    while (pos <= sv.size() && idx < maxCount) {
        const std::size_t sep = sv.find_first_of(",; ", pos);
        const std::string_view tok = (sep == std::string_view::npos) ? sv.substr(pos) : sv.substr(pos, sep - pos);
        if (!tok.empty()) {
            const std::string tmp(tok);
            outVals[idx++] = std::strtof(tmp.c_str(), nullptr);
        }
        if (sep == std::string_view::npos) break;
        pos = sep + 1u;
    }
}

std::string ToLowerTag(std::string_view sv) {
    std::string out(sv);
    for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

} // namespace

void StudioWorkbenchSession::SelectEntity(std::uint64_t entityId) {
    if ((entityId & kMotionOutlinerIdMask) != 0u && motionEditor_.IsLoaded()) {
        const std::uint32_t nodeIdx = static_cast<std::uint32_t>(entityId & ~kMotionOutlinerIdMask);
        if (motionEditor_.SelectNode(nodeIdx)) {
            activeEditorMode_ = EditorContextMode::Motion;
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            inspectorShowingMotionState_ = false;
            SyncOutlinerToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncStatusBarToUi();
        }
        return;
    }
    marqueeActive_ = false;
    selectedEntityId_ = entityId;
    selectedEntityIds_.clear();
    if (entityId != 0u) {
        selectedEntityIds_.push_back(entityId);
    }
    if (!inspectorLocked_) {
        if (inspectorShowingAsset_) {
            inspectedAssetKind_ = InspectedAssetKind::None;
            inspectedAssetPath_.clear();
        }
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Scene;
    }
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncTilemapPaletteToUi();
    SyncSceneViewportOverlaysToUi();
    SyncStatusBarToUi();
    RenderSceneViewportAndPublishTexture();
    (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnSelectionChanged);
}

void StudioWorkbenchSession::PruneSelectedEntities() {
    selectedEntityIds_.erase(
        std::remove_if(selectedEntityIds_.begin(), selectedEntityIds_.end(),
            [this](std::uint64_t id) { return id == 0u || !schemaDoc_.NodeExists(id); }),
        selectedEntityIds_.end());
    if (selectedEntityId_ != 0u && !schemaDoc_.NodeExists(selectedEntityId_)) {
        selectedEntityId_ = selectedEntityIds_.empty() ? 0u : selectedEntityIds_.front();
    }
}

void StudioWorkbenchSession::PruneLockedInspectorEntities() {
    if (lockedInspectorEntityIds_.empty()) return;
    lockedInspectorEntityIds_.erase(
        std::remove_if(lockedInspectorEntityIds_.begin(), lockedInspectorEntityIds_.end(),
            [this](std::uint64_t id) { return !schemaDoc_.NodeExists(id); }),
        lockedInspectorEntityIds_.end());
}

std::vector<std::uint64_t> StudioWorkbenchSession::EffectiveInspectorEntityIds() const {
    const std::vector<std::uint64_t>& src = inspectorLocked_ ? lockedInspectorEntityIds_ : selectedEntityIds_;
    const bool allowLivePieIds =
        ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() && outlinerRemotePieMode_;
    std::vector<std::uint64_t> out;
    out.reserve(src.size());
    for (const auto id : src) {
        if (id == 0u) continue;
        if ((schemaDoc_.NodeExists(id) || allowLivePieIds) &&
            std::find(out.begin(), out.end(), id) == out.end()) {
            out.push_back(id);
        }
    }
    return out;
}

void StudioWorkbenchSession::SetInspectorLocked(bool locked) {
    inspectorLocked_ = locked;
    if (locked) {
        lockedInspectorEntityIds_ = selectedEntityIds_;
        PruneLockedInspectorEntities();
    } else {
        lockedInspectorEntityIds_.clear();
    }
    SyncInspectorToUi();
}

bool StudioWorkbenchSession::HandleInspectorCardAction(std::string_view cardKey, std::string_view action) {
    if (cardKey.empty() || action.empty()) return false;
    const auto targetIds = EffectiveInspectorEntityIds();
    if (targetIds.empty()) return false;

    if ((cardKey == "UiDocumentMount" && action == "EditXaml") ||
        (cardKey == "MotionScene" && action == "EditMotion")) {
        EditorCommandPayload pl{};
        pl.entityId = targetIds.front();
        return ExecuteCommand("drill_down", pl);
    }

    if (action == "Copy") {
        if (cardKey == "Entity") return false;
        std::vector<bridge::PropertyCardSchema> cards;
        if (!schemaDoc_.GetNodePropertySchema(targetIds.front(), cards)) return false;
        for (const auto& c : cards) {
            if (c.cardId == cardKey) {
                componentClipboard_.valid = true;
                componentClipboard_.cardId = c.cardId;
                componentClipboard_.props.clear();
                for (const auto& f : c.fields) {
                    componentClipboard_.props[f.path] = f.currentValue;
                }
                return true;
            }
        }
        return false;
    }

    std::vector<std::uint64_t> editableIds;
    for (const auto id : targetIds) {
        if (const auto* tn = schemaDoc_.FindTreeNode(id); tn && !tn->locked) {
            editableIds.push_back(id);
        }
    }
    if (editableIds.empty()) return false;

    if (action == "Paste") {
        if (!componentClipboard_.valid || componentClipboard_.cardId != cardKey) return false;
        const std::string before = schemaDoc_.SerializeToText();
        bool any = false;
        for (const auto id : editableIds) {
            for (const auto& [propPath, val] : componentClipboard_.props) {
                if (schemaDoc_.SetPropertyDirectWithoutUndo(id, cardKey, propPath, val)) {
                    any = true;
                }
            }
        }
        if (!any) return false;
        const std::string after = schemaDoc_.SerializeToText();
        (void)schemaDoc_.ParseFromText(before, nullptr);
        const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
            "Paste " + std::string(cardKey), before, after,
            [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            RenderSceneViewportAndPublishTexture();
            SyncStatusBarToUi();
        }
        return ok;
    }

    if (action == "Reset" || action == "Remove") {
        if (cardKey == "Entity") return false;
        if (action == "Remove" && cardKey == "Transform") return false;
        const std::string before = schemaDoc_.SerializeToText();
        bool any = false;
        for (const auto id : editableIds) {
            if (schemaDoc_.ExecuteCardAction(id, cardKey, action)) {
                any = true;
            }
        }
        if (!any) return false;
        // Multiple nodes -> coalesce into 1 clean snapshot command if > 1
        if (editableIds.size() > 1u) {
            const std::string after = schemaDoc_.SerializeToText();
            for (std::size_t i = 0; i < editableIds.size(); ++i) {
                (void)transactionBus_.Undo();
            }
            (void)schemaDoc_.ParseFromText(before, nullptr);
            (void)transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                std::string(action) + " " + std::string(cardKey), before, after,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
        }
        transactionBus_.BreakCoalesceChain();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        return true;
    }

    bool anyAction = false;
    for (const auto id : editableIds) {
        if (schemaDoc_.ExecuteCardAction(id, cardKey, action)) anyAction = true;
    }
    if (anyAction) {
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
    }
    return anyAction;
}

void StudioWorkbenchSession::ToggleEntitySelection(std::uint64_t entityId) {
    if (entityId == 0u) return;
    const auto it = std::find(selectedEntityIds_.begin(), selectedEntityIds_.end(), entityId);
    if (it != selectedEntityIds_.end()) {
        selectedEntityIds_.erase(it);
        if (selectedEntityId_ == entityId) {
            selectedEntityId_ = selectedEntityIds_.empty() ? 0u : selectedEntityIds_.back();
        }
    } else {
        selectedEntityIds_.push_back(entityId);
        selectedEntityId_ = entityId;
    }
    if (!inspectorLocked_) {
        inspectorShowingAsset_ = false;
        activeEditorMode_ = EditorContextMode::Scene;
    }
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnSelectionChanged);
}

void StudioWorkbenchSession::SetSelectedEntities(std::vector<std::uint64_t> entityIds) {
    marqueeActive_ = false;
    selectedEntityIds_.clear();
    for (const auto id : entityIds) {
        if (id != 0u && std::find(selectedEntityIds_.begin(), selectedEntityIds_.end(), id) == selectedEntityIds_.end()) {
            selectedEntityIds_.push_back(id);
        }
    }
    selectedEntityId_ = selectedEntityIds_.empty() ? 0u : selectedEntityIds_.back();
    if (!inspectorLocked_) {
        inspectorShowingAsset_ = false;
        activeEditorMode_ = EditorContextMode::Scene;
    }
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncSceneViewportOverlaysToUi();
    SyncStatusBarToUi();
    RenderSceneViewportAndPublishTexture();
    (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnSelectionChanged);
}

bool StudioWorkbenchSession::IsEntitySelected(std::uint64_t entityId) const noexcept {
    if (entityId == 0u) return false;
    return std::find(selectedEntityIds_.begin(), selectedEntityIds_.end(), entityId) != selectedEntityIds_.end();
}

bool StudioWorkbenchSession::ReparentEntity(std::uint64_t entityId, std::uint64_t newParentId) {
    if (!schemaDoc_.ReparentNode(entityId, newParentId)) {
        return false;
    }
    transactionBus_.BreakCoalesceChain();
    AppendConsoleLog(ConsoleSeverity::Info, "Outliner",
        "Reparented node #" + std::to_string(entityId) + " -> parent #" + std::to_string(newParentId));
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncStatusBarToUi();
    return true;
}

bool StudioWorkbenchSession::ExtractSelectedToPrefab(std::string_view prefabRelativePath) {
    if (selectedEntityId_ == 0u) return false;
    const auto* rootNode = schemaDoc_.FindTreeNode(selectedEntityId_);
    if (!rootNode) return false;

    std::string relPath(prefabRelativePath);
    if (relPath.empty()) {
        std::string safeName = rootNode->name;
        for (char& c : safeName) {
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') c = '_';
        }
        if (safeName.empty()) safeName = "Node";
        relPath = "prefabs/" + safeName + "Prefab.ascene";
    }

    // Collect subtree records into standalone prefab SchemaDocumentModel
    EditorTransactionBus tempTx;
    bridge::SchemaDocumentModel prefabDoc(tempTx, schemaRegistry_);
    prefabDoc.SetDocumentName(rootNode->name + "Prefab");
    prefabDoc.SetDocumentGuid(realscript::text::AssetGuid::fromCanonicalName("prefab", relPath));

    std::set<std::uint64_t> subtreeIds{selectedEntityId_};
    bool added = true;
    while (added) {
        added = false;
        for (const auto& nr : schemaDoc_.Nodes()) {
            if (nr.meta.parentId != 0u &&
                subtreeIds.count(nr.meta.parentId) > 0u &&
                subtreeIds.count(nr.meta.nodeId) == 0u) {
                subtreeIds.insert(nr.meta.nodeId);
                added = true;
            }
        }
    }

    std::vector<bridge::SchemaDocumentModel::NodeRecord> pfNodes;
    for (const auto& nr : schemaDoc_.Nodes()) {
        if (subtreeIds.count(nr.meta.nodeId) == 0u) continue;
        auto copy = nr;
        if (copy.meta.nodeId == selectedEntityId_) {
            copy.meta.parentId = 0u;
        }
        pfNodes.push_back(std::move(copy));
    }
    prefabDoc.ReplaceAllNodes(std::move(pfNodes));

    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    bool savedPrefab = true;
    if (!assetDb_.ProjectRoot().empty()) {
        const std::filesystem::path absPrefab = assetDb_.ProjectRoot() / relPath;
        savedPrefab = prefabDoc.SaveToFile(absPrefab, nullptr);
        if (savedPrefab) {
            (void)assetDb_.ScanWorkspace();
        }
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();

    // Mark selected root node as PrefabInstance and remove extracted children in 1 undoable patch
    const std::string sceneBefore = schemaDoc_.SerializeToText();
    std::vector<bridge::SchemaDocumentModel::NodeRecord> nextMainNodes;
    for (const auto& nr : schemaDoc_.Nodes()) {
        if (nr.meta.nodeId == selectedEntityId_) {
            auto inst = nr;
            inst.meta.isPrefabInstance = true;
            inst.meta.prefabPath = relPath;
            inst.prefabOverriddenKeys.clear();
            nextMainNodes.push_back(std::move(inst));
        } else if (subtreeIds.count(nr.meta.nodeId) == 0u) {
            nextMainNodes.push_back(nr);
        }
    }
    schemaDoc_.ReplaceAllNodes(std::move(nextMainNodes));
    const std::string sceneAfter = schemaDoc_.SerializeToText();
    (void)schemaDoc_.ParseFromText(sceneBefore, nullptr);

    (void)transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Extract Subtree to Prefab " + relPath,
        sceneBefore,
        sceneAfter,
        [this](const std::string& text) {
            (void)schemaDoc_.ParseFromText(text, nullptr);
        }));
    transactionBus_.BreakCoalesceChain();

    AppendConsoleLog(
        savedPrefab ? ConsoleSeverity::Info : ConsoleSeverity::Warn,
        "Prefab",
        "Extracted subtree #" + std::to_string(selectedEntityId_) + " to " + relPath);
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncAssetBrowserToUi();
    SyncStatusBarToUi();
    return savedPrefab;
}

bool StudioWorkbenchSession::TranslateSelectedEntities(float dx, float dy, float dz) {
    if (selectedEntityIds_.empty()) return false;
    const std::string before = schemaDoc_.SerializeToText();
    std::vector<std::uint64_t> movedIds;
    for (const auto id : selectedEntityIds_) {
        const auto* tn = schemaDoc_.FindTreeNode(id);
        if (!tn || tn->locked) continue;
        StudioVec3 p{};
        if (!FindNodeLocalPosition(id, p)) continue;
        p.x += dx; p.y += dy; p.z += dz;
        char bx[48]{}, by[48]{}, bz[48]{};
        std::snprintf(bx, sizeof(bx), "%.4f", p.x);
        std::snprintf(by, sizeof(by), "%.4f", p.y);
        std::snprintf(bz, sizeof(bz), "%.4f", p.z);
        (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.X", bx);
        (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", by);
        (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Z", bz);
        movedIds.push_back(id);
    }
    if (movedIds.empty()) return false;
    const std::string after = schemaDoc_.SerializeToText();
    (void)schemaDoc_.ParseFromText(before, nullptr);

    const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Translate " + std::to_string(movedIds.size()) + " Nodes",
        before,
        after,
        [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        if (sequencerEditor_.IsAutoKeyEnabled()) {
            for (const auto id : movedIds) {
                StudioVec3 p{};
                if (FindNodeLocalPosition(id, p)) {
                    if (std::fabs(dx) > 1e-6f) (void)TryAutoKeyPropertyCommit(id, "Transform/Position.X", p.x);
                    if (std::fabs(dy) > 1e-6f) (void)TryAutoKeyPropertyCommit(id, "Transform/Position.Y", p.y);
                    if (std::fabs(dz) > 1e-6f) (void)TryAutoKeyPropertyCommit(id, "Transform/Position.Z", p.z);
                }
            }
        }
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::AddBuiltInComponent(std::uint64_t entityId, std::string_view componentName) {
    std::string canonical(componentName);
    if (canonical == "Camera") canonical = "CameraComponent";
    const bool ok = schemaDoc_.AddComponentCard(entityId, canonical);
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Added " + canonical + " to #" + std::to_string(entityId));
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::RemoveBuiltInComponent(std::uint64_t entityId, std::string_view componentName) {
    std::string canonical(componentName);
    if (canonical == "Camera") canonical = "CameraComponent";
    const bool ok = schemaDoc_.RemoveComponentCard(entityId, canonical);
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Removed " + canonical + " from #" + std::to_string(entityId));
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::AttachScriptComponent(std::uint64_t entityId, std::string_view canonicalTypeName) {
    if (canonicalTypeName.empty()) return false;
    RegisterScriptTypesIntoSchemaRegistry();
    const bool ok = schemaDoc_.AddComponentCard(entityId, canonicalTypeName);
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Attached script " + std::string(canonicalTypeName) + " to #" + std::to_string(entityId));
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::DetachScriptComponent(std::uint64_t entityId, std::string_view canonicalTypeName) {
    const bool ok = schemaDoc_.RemoveComponentCard(entityId, canonicalTypeName);
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Detached script " + std::string(canonicalTypeName) + " from #" + std::to_string(entityId));
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

void StudioWorkbenchSession::SyncOutlinerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const bool inExternalPie =
        ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() && externalRuntimeBridge_ != nullptr;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetOutlinerPieMode",
        {aero::UnifiedValue{inExternalPie},
         aero::UnifiedValue{outlinerRemotePieMode_}});

    std::vector<bridge::SchemaTreeNode> tree;
    bool usedRemoteTree = false;
    if (inExternalPie && outlinerRemotePieMode_) {
        std::vector<bridge::LiveRuntimeEntityNode> liveNodes;
        if (externalRuntimeBridge_->EnumerateLiveSceneTree(liveNodes) && !liveNodes.empty()) {
            usedRemoteTree = true;
            tree.reserve(liveNodes.size());
            for (const auto& ln : liveNodes) {
                bridge::SchemaTreeNode sn{};
                sn.nodeId = ln.id;
                sn.parentId = ln.parentId;
                sn.name = ln.isRuntimeSpawned ? (ln.name + " [Runtime]") : ln.name;
                sn.uniqueName = ln.uniqueName;
                sn.active = ln.active;
                sn.locked = ln.locked;
                sn.isPrefabInstance = ln.isPrefab;
                sn.attachedCardIds = ln.attachedCardIds;
                if (ln.isRuntimeSpawned) {
                    sn.attachedCardIds.push_back("runtime");
                }
                sn.primaryType = ln.isRuntimeSpawned ? "RuntimeEntity" : "Entity";
                tree.push_back(std::move(sn));
            }
        }
    }
    if (!usedRemoteTree) {
        schemaDoc_.EnumerateTreeNodes(tree);
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearOutliner");
    for (const auto& n : tree) {
        std::string compTags;
        std::string scriptNames;
        auto appendTag = [&](std::string_view tag) {
            if (!compTags.empty()) compTags.push_back(',');
            compTags.append(tag);
        };
        bool hasNonTransformCard = false;
        for (const auto& cid : n.attachedCardIds) {
            const std::string low = ToLowerTag(cid);
            appendTag(low);
            if (low != "transform" && low != "entity") {
                hasNonTransformCard = true;
            }
            if (low == "cameracomponent") appendTag("camera");
            else if (low == "meshrenderer3d") appendTag("mesh");
            else if (low == "spriterenderer2d") appendTag("sprite");
            else if (low == "tilemap2d") appendTag("tilemap");
            else if (low == "uidocumentmount" || low == "uihost") { appendTag("xaml"); appendTag("ui_mount"); }
            else if (low == "motionscene" || low == "motioncomponent") appendTag("amob");
            else if (low == "directionallight3d" || low == "directionallight") { appendTag("light_dir"); appendTag("light"); }
            else if (low == "pointlight3d" || low == "pointlight2d" || low == "pointlight") { appendTag("light_point"); appendTag("light"); }
            else if (low == "spotlight3d" || low == "spotlight") { appendTag("light_spot"); appendTag("light"); }
            else if (low.find("light") != std::string::npos) appendTag("light");
            else if (low == "worldenvironment") appendTag("world_env");
            else if (low.find("particle") != std::string::npos) appendTag("particle");
            else if (low.find("character") != std::string::npos || low == "animator3d") appendTag("character_3d");
            else if (low.find("navagent") != std::string::npos || low.find("navmesh") != std::string::npos) appendTag("nav_agent");
            else if (low.find("collider") != std::string::npos) appendTag("collider");
            else if (low.find("rigidbody") != std::string::npos) appendTag("rigidbody");
            else if (low.find("audio") != std::string::npos) appendTag("audio");
            else if (cid.find("::") != std::string::npos || cid.find('.') != std::string::npos) {
                appendTag("script");
                if (!scriptNames.empty()) scriptNames.push_back(',');
                scriptNames += cid;
            }
        }
        if (!hasNonTransformCard && !n.isPrefabInstance) {
            appendTag("empty");
        }
        if (n.isPrefabInstance) appendTag("prefab");
        if (!usedRemoteTree) {
            if (!schemaDoc_.GetShardLockOwner(n.nodeId).empty()) {
                appendTag("shard_lock");
            }
            if (projectSettings_.useTextOfpaShards && schemaDoc_.IsNodeModifiedSinceBaseline(n.nodeId)) {
                appendTag("ofpa_dirty");
            }
        }

        std::string kindTag = n.isPrefabInstance ? "Prefab" : n.primaryType;
        if (kindTag == "Node") kindTag = "Entity";

        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddOutlinerNodeEx",
            {aero::UnifiedValue{static_cast<std::int64_t>(n.nodeId)},
             aero::UnifiedValue{static_cast<std::int64_t>(n.parentId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{n.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{n.uniqueName}}},
             aero::UnifiedValue{n.active},
             aero::UnifiedValue{n.locked},
             aero::UnifiedValue{IsEntitySelected(n.nodeId)},
             aero::UnifiedValue{n.isPrefabInstance},
             aero::UnifiedValue{aero::StringValue{std::string_view{compTags}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{n.prefabPath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{scriptNames}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{kindTag}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitOutliner");
    if (openDocumentTabs_.empty() && activeScenePath_.empty()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetHierarchyContext",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"empty"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"No Document"}}}});
    } else if (activeEditorMode_ == EditorContextMode::Scene) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetHierarchyContext",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"scene"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{schemaDoc_.GetDocumentName()}}}});
    }
}

void StudioWorkbenchSession::SyncMotionHierarchyToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || !motionEditor_.IsLoaded()) return;

    const auto nodes = motionEditor_.GetNodes();
    const auto colliders = motionEditor_.GetColliders();
    const std::uint32_t selNode = motionEditor_.SelectedNodeIndex();
    float abW = 512.0f, abH = 512.0f;
    (void)motionEditor_.GetArtboardSize(abW, abH);
    const std::string docTitle = activeMotionPath_.empty()
        ? std::string("Untitled.amob")
        : ToUtf8GenericStr(activeMotionPath_.filename());

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostClearMotionHierarchy",
        {aero::UnifiedValue{aero::StringValue{std::string_view{docTitle}}},
         aero::UnifiedValue{aero::FloatValue{abW}},
         aero::UnifiedValue{aero::FloatValue{abH}}});

    for (const auto& nd : nodes) {
        const std::int64_t parentIdx =
            (nd.parentIndex != MOTION_EDITOR_INVALID_INDEX && nd.parentIndex < nodes.size() && nd.parentIndex != nd.index)
                ? static_cast<std::int64_t>(nd.parentIndex)
                : -1;
        std::string kindTag = MotionAuthoringController::NodeKindDisplayName(nd.kind);
        if (nd.index == 0u && nd.kind == 0u) {
            kindTag = "Artboard";
        } else if (kindTag == "Shape" || kindTag == "ImageMesh" || kindTag == "Text") {
            kindTag = "Vector";
        }
        const bool hasIk = motionEditor_.IsIkConstrainedOrTarget(nd.index);
        bool hasCol = false;
        for (const auto& col : colliders) {
            if (col.boneNodeIndex == nd.index) {
                hasCol = true;
                break;
            }
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddMotionHierarchyNode",
            {aero::UnifiedValue{static_cast<std::int64_t>(nd.index)},
             aero::UnifiedValue{parentIdx},
             aero::UnifiedValue{aero::StringValue{std::string_view{nd.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{kindTag}}},
             aero::UnifiedValue{hasIk},
             aero::UnifiedValue{hasCol},
             aero::UnifiedValue{nd.hidden},
             aero::UnifiedValue{nd.index == selNode}});
    }
    for (const auto& col : colliders) {
        const std::int64_t colNodeId = -1000 - static_cast<std::int64_t>(col.index);
        const std::int64_t parentIdx = (col.boneNodeIndex < nodes.size())
            ? static_cast<std::int64_t>(col.boneNodeIndex)
            : (nodes.empty() ? -1 : 0);
        const std::string roleStr = MotionAuthoringController::ColliderRoleDisplayName(col.role);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddMotionHierarchyNode",
            {aero::UnifiedValue{colNodeId},
             aero::UnifiedValue{parentIdx},
             aero::UnifiedValue{aero::StringValue{std::string_view{col.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{roleStr}}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{true},
             aero::UnifiedValue{false},
             aero::UnifiedValue{false}});
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitMotionHierarchy");
    for (const auto& nd : nodes) {
        if (motionLockedNodes_.count(nd.index) > 0u) {
            (void)InvokeShellMethod(
                appHost_, "HostSetMotionNodeLocked",
                {aero::UnifiedValue{static_cast<std::int64_t>(nd.index)},
                 aero::UnifiedValue{true}});
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetHierarchyContext",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"motion"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{docTitle}}}});
}

void StudioWorkbenchSession::SyncGizmoToolbarToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    const std::int64_t toolbarMode = rect2DGizmoMode_
        ? 3LL
        : static_cast<std::int64_t>(gizmoMode_);
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetGizmoToolbarState",
        {aero::UnifiedValue{toolbarMode},
         aero::UnifiedValue{gizmoSnapEnabled_}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetViewportToolOptions",
        {aero::UnifiedValue{static_cast<std::int64_t>(gizmoPivotMode_)},
         aero::UnifiedValue{surfaceSnapEnabled_},
         aero::UnifiedValue{aero::FloatValue{snapTranslateStep_}},
         aero::UnifiedValue{aero::FloatValue{snapRotateStepDeg_}},
         aero::UnifiedValue{aero::FloatValue{snapScaleStep_}},
         aero::UnifiedValue{aero::FloatValue{flySpeed_}},
         aero::UnifiedValue{gizmoSelectToolOnly_}});
}

void StudioWorkbenchSession::SyncInspectorIdentityHeaderToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || inspectorShowingAsset_) return;

    std::string kindBadge = "Entity";
    std::string objectName;
    bool showActiveToggle = false;
    bool isActive = true;
    std::string drillDownKind;
    std::string drillDownPath;

    if (!inspectorLocked_ && inspectorShowingGraphNode_ && !selectedGraphNodeId_.empty() &&
        graphEditor_.HasNode(selectedGraphNodeId_)) {
        kindBadge = "GraphNode";
        objectName = selectedGraphNodeId_;
        showActiveToggle = false;
        isActive = true;
    } else if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
        if (inspectorShowingMotionState_ && motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX) {
            const auto states = motionEditor_.GetLayerStates(motionEditor_.ActiveLayerIndex());
            const std::uint32_t selSt = motionEditor_.SelectedStateIndex();
            kindBadge = "MotionState";
            objectName = selSt < states.size() ? states[selSt].name : std::string("State");
            showActiveToggle = false;
            isActive = true;
        } else {
            const auto nodes = motionEditor_.GetNodes();
            const std::uint32_t selIdx = motionEditor_.SelectedNodeIndex();
            if (selIdx < nodes.size()) {
                const auto& nd = nodes[selIdx];
                bool hasBoundCol = false;
                for (const auto& col : motionEditor_.GetColliders()) {
                    if (col.boneNodeIndex == selIdx) {
                        hasBoundCol = true;
                        break;
                    }
                }
                if (nd.index == 0u && nd.kind == 0u) kindBadge = "Artboard";
                else if (hasBoundCol && nd.kind == 3u) kindBadge = "Hitbox";
                else kindBadge = "Bone";
                objectName = nd.name;
                showActiveToggle = true;
                isActive = !nd.hidden;
            } else {
                kindBadge = "Motion";
                objectName = activeMotionPath_.empty()
                    ? std::string("MotionStage")
                    : ToUtf8GenericStr(activeMotionPath_.stem());
                showActiveToggle = false;
                isActive = true;
            }
        }
    } else if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Xaml) {
        const auto& xDom = xamlController_.Dom();
        std::int32_t elId = xamlController_.KeyObjectElementId() >= 0
            ? xamlController_.KeyObjectElementId()
            : xamlController_.SelectedElementId();
        if (elId < 0) {
            elId = xDom.RootElementId();
        }
        if (const auto* el = xDom.GetElement(elId)) {
            const std::string tag = el->localName.empty() ? el->rawName : el->localName;
            kindBadge = tag.empty() ? std::string("XAML") : tag;
            std::string xName;
            std::string vis;
            std::string srcAttr;
            for (const auto& attr : el->attributes) {
                if ((attr.rawName == "x:Name" || attr.localName == "Name") && !attr.value.empty()) {
                    xName = attr.value;
                } else if (attr.localName == "Visibility") {
                    vis = attr.value;
                } else if (attr.localName == "Source" || attr.localName == "XamlPath") {
                    srcAttr = attr.value;
                }
            }
            objectName = !xName.empty() ? xName : ("<" + kindBadge + ">");
            showActiveToggle = true;
            isActive = (vis != "Collapsed" && vis != "Hidden");
            const std::string lowSrc = ToLowerTag(srcAttr);
            if (!srcAttr.empty()) {
                if (tag == "MotionView" || tag == "MotionScene" || tag == "MotionControl" ||
                    (lowSrc.size() > 5u && lowSrc.substr(lowSrc.size() - 5u) == ".amob")) {
                    drillDownKind = "motion";
                    drillDownPath = srcAttr;
                } else if (lowSrc.size() > 5u && lowSrc.substr(lowSrc.size() - 5u) == ".xaml") {
                    drillDownKind = "xaml";
                    drillDownPath = srcAttr;
                }
            }
        } else {
            kindBadge = "XAML";
            objectName = activeXamlPath_.empty()
                ? std::string("")
                : ToUtf8GenericStr(activeXamlPath_.stem());
        }
    } else if (!inspectorLocked_ && activeEditorMode_ != EditorContextMode::Scene) {
        if (activeEditorMode_ == EditorContextMode::Script) {
            kindBadge = "Script";
            objectName = activeScriptPath_.empty() ? std::string("") : ToUtf8GenericStr(activeScriptPath_.filename());
        } else if (activeEditorMode_ == EditorContextMode::Graph) {
            kindBadge = "Graph";
            objectName = activeGraphPath_.empty() ? std::string("") : ToUtf8GenericStr(activeGraphPath_.filename());
        } else if (activeEditorMode_ == EditorContextMode::Sequencer) {
            kindBadge = "Sequencer";
            objectName = sequencerEditor_.Clip().Name();
        }
    } else {
        const std::vector<std::uint64_t> targetIds = EffectiveInspectorEntityIds();
        if (!targetIds.empty()) {
            const std::uint64_t primaryId = targetIds.front();
            const auto* primaryNode = schemaDoc_.FindTreeNode(primaryId);
            bridge::LiveRuntimeInspectData liveInspect{};
            const bool hasLive = !primaryNode &&
                ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() &&
                externalRuntimeBridge_ != nullptr && outlinerRemotePieMode_ &&
                externalRuntimeBridge_->InspectLiveEntity(primaryId, liveInspect);

            if (targetIds.size() > 1u) {
                kindBadge = "Multi";
                objectName = std::to_string(targetIds.size()) + " Selected";
                showActiveToggle = true;
                isActive = primaryNode ? primaryNode->active : (hasLive ? liveInspect.active : true);
            } else if (primaryNode || hasLive) {
                objectName = primaryNode ? primaryNode->name : liveInspect.name;
                showActiveToggle = true;
                isActive = primaryNode ? primaryNode->active : liveInspect.active;

                if (primaryNode) {
                    auto hasCard = [&](std::string_view cid) {
                        return std::find(
                                   primaryNode->attachedCardIds.begin(),
                                   primaryNode->attachedCardIds.end(),
                                   cid) != primaryNode->attachedCardIds.end();
                    };
                    const bool hasUiMount = hasCard("UiDocumentMount") || hasCard("UIHost") || hasCard("WorldUI");
                    const bool hasMotion = hasCard("MotionScene") || hasCard("MotionComponent") ||
                                           hasCard("MotionView") || hasCard("MotionActor");
                    if (hasUiMount) {
                        kindBadge = "WorldUI";
                        std::string xp = schemaDoc_.GetPropertyValue(primaryId, "UiDocumentMount", "XamlPath");
                        if (xp.empty()) xp = schemaDoc_.GetPropertyValue(primaryId, "UIHost", "XamlPath");
                        if (xp.empty()) xp = schemaDoc_.GetPropertyValue(primaryId, "UiDocumentMount", "Source");
                        if (!xp.empty()) {
                            drillDownKind = "xaml";
                            drillDownPath = xp;
                        }
                    }
                    if (hasMotion) {
                        if (!hasUiMount) {
                            kindBadge = "MotionActor";
                        }
                        std::string mp = schemaDoc_.GetPropertyValue(primaryId, "MotionScene", "Source");
                        if (mp.empty()) mp = schemaDoc_.GetPropertyValue(primaryId, "MotionScene", "AssetPath");
                        if (mp.empty()) mp = schemaDoc_.GetPropertyValue(primaryId, "MotionComponent", "Source");
                        if (drillDownPath.empty() && !mp.empty()) {
                            drillDownKind = "motion";
                            drillDownPath = mp;
                        }
                    }
                    if (!hasUiMount && !hasMotion) {
                        if (primaryNode->isPrefabInstance) {
                            kindBadge = "Prefab";
                        } else if (hasCard("CameraComponent")) {
                            kindBadge = "Camera";
                        } else if (hasCard("Tilemap2D")) {
                            kindBadge = "Tilemap";
                        } else if (hasCard("SpriteRenderer2D")) {
                            kindBadge = "Sprite2D";
                        } else if (hasCard("MeshRenderer3D")) {
                            kindBadge = "Mesh3D";
                        } else {
                            kindBadge = "Entity";
                        }
                    }
                }
            }
        }
    }

    const std::string key = kindBadge + "|" + objectName + "|" +
                            (showActiveToggle ? "1" : "0") + "|" +
                            (isActive ? "1" : "0") + "|" +
                            drillDownKind + "|" + drillDownPath;
    if (key == lastSyncedIdentityHeaderKey_) {
        return;
    }
    lastSyncedIdentityHeaderKey_ = key;
    (void)appHost_.InvokeScriptMethod(
        rootObj,
        "HostSetInspectorIdentityHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{kindBadge}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{objectName}}},
         aero::UnifiedValue{showActiveToggle},
         aero::UnifiedValue{isActive},
         aero::UnifiedValue{aero::StringValue{std::string_view{drillDownKind}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{drillDownPath}}}});
}

void StudioWorkbenchSession::SyncInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    if (inspectorShowingAsset_ && inspectedAssetKind_ != InspectedAssetKind::None) {
        SyncAssetInspectorToUi();
        return;
    }

    if (inspectorShowingGraphNode_ && !selectedGraphNodeId_.empty() && graphEditor_.HasNode(selectedGraphNodeId_)) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetInspectorTargetHeader",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"GraphNode"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{selectedGraphNodeId_}}},
             aero::UnifiedValue{false}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginInspector");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorExtras");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetPrefabActionBar",
            {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}, aero::UnifiedValue{static_cast<std::int64_t>(0)}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetInspectorLockState",
            {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{"Graph Node"}}}});

        auto pushGraphMeta = [&](bool readOnly) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetLastInspectorItemMeta",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"GraphNode"}}},
                 aero::UnifiedValue{false},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{false},
                 aero::UnifiedValue{readOnly}});
        };
        auto gAddStr = [&](std::string_view path, std::string_view label, std::string_view val, bool ro = false) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorString",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"GraphNode"}}},
                 aero::UnifiedValue{aero::StringValue{path}},
                 aero::UnifiedValue{aero::StringValue{label}},
                 aero::UnifiedValue{aero::StringValue{val}},
                 aero::UnifiedValue{false}});
            pushGraphMeta(ro);
        };
        auto gAddFlt = [&](std::string_view path, std::string_view label, float val, float step) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorFloat",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"GraphNode"}}},
                 aero::UnifiedValue{aero::StringValue{path}},
                 aero::UnifiedValue{aero::StringValue{label}},
                 aero::UnifiedValue{aero::FloatValue{val}},
                 aero::UnifiedValue{aero::FloatValue{step}},
                 aero::UnifiedValue{false}});
            pushGraphMeta(false);
        };
        auto gAddBool = [&](std::string_view path, std::string_view label, bool val) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorBool",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"GraphNode"}}},
                 aero::UnifiedValue{aero::StringValue{path}},
                 aero::UnifiedValue{aero::StringValue{label}},
                 aero::UnifiedValue{val},
                 aero::UnifiedValue{false}});
            pushGraphMeta(false);
        };
        auto gAddEnum = [&](std::string_view path, std::string_view label, std::string_view opts, int cur, std::string_view curStr) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorEnum",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"GraphNode"}}},
                 aero::UnifiedValue{aero::StringValue{path}},
                 aero::UnifiedValue{aero::StringValue{label}},
                 aero::UnifiedValue{aero::StringValue{opts}},
                 aero::UnifiedValue{static_cast<std::int64_t>(cur)},
                 aero::UnifiedValue{aero::StringValue{curStr}},
                 aero::UnifiedValue{false}});
            pushGraphMeta(false);
        };

        const auto vn = graphEditor_.FindViewNodeById(selectedGraphNodeId_);
        gAddStr("GraphNode/Id", "Node ID", selectedGraphNodeId_, true);
        if (vn.has_value()) {
            gAddFlt("GraphNode/X", "Pos X", vn->x, 10.0f);
            gAddFlt("GraphNode/Y", "Pos Y", vn->y, 10.0f);
        }
        const VisualGraphDomain dom = graphEditor_.Domain();
        if (dom == VisualGraphDomain::StateMachine) {
            for (const auto& s : graphEditor_.StateGraph().states) {
                if (s.id != selectedGraphNodeId_) continue;
                gAddStr("GraphNode/Title", "Title", s.title);
                gAddBool("GraphNode/IsInitial", "Is Initial", s.isInitial);
                gAddStr("GraphNode/OnEnterHook", "OnEnter Hook", s.onEnterHook);
                gAddStr("GraphNode/OnTickHook", "OnTick Hook", s.onTickHook);
                break;
            }
            for (const auto& tr : graphEditor_.StateGraph().transitions) {
                if (tr.fromStateId == selectedGraphNodeId_) {
                    gAddStr("GraphNode/TriggerName", "Out Trigger", tr.triggerName);
                    break;
                }
            }
        } else if (dom == VisualGraphDomain::BehaviorTree) {
            for (const auto& n : graphEditor_.BehaviorTree().nodes) {
                if (n.id != selectedGraphNodeId_) continue;
                const int kInt = static_cast<int>(n.kind);
                const char* kStr = kInt == 0 ? "Selector" : (kInt == 1 ? "Sequence" : (kInt == 2 ? "Condition" : "Action"));
                gAddEnum("GraphNode/Kind", "BT Kind", "Selector=0;Sequence=1;Condition=2;Action=3", kInt, kStr);
                gAddStr("GraphNode/HookName", "Hook / Label", n.hookName);
                gAddStr("GraphNode/BlackboardKey", "Blackboard Key", n.blackboardKey);
                gAddFlt("GraphNode/Threshold", "Threshold", n.threshold, 0.05f);
                gAddBool("GraphNode/IsRoot", "Is Root", n.id == graphEditor_.BehaviorTree().rootNodeId);
                break;
            }
        } else {
            for (const auto& n : graphEditor_.ShaderGraph().nodes) {
                if (n.id != selectedGraphNodeId_) continue;
                const int opInt = static_cast<int>(n.op);
                static constexpr const char* kOpNames[] = {
                    "UvCoord", "TimeScalar", "ColorConst", "FloatConst",
                    "Multiply", "Add", "Lerp", "Fresnel", "PbrMaster"};
                const char* opStr = (opInt >= 0 && opInt <= 8) ? kOpNames[opInt] : "ColorConst";
                gAddEnum("GraphNode/Op", "Shader Op",
                    "UvCoord=0;TimeScalar=1;ColorConst=2;FloatConst=3;Multiply=4;Add=5;Lerp=6;Fresnel=7;PbrMaster=8",
                    opInt, opStr);
                if (n.op == ShaderNodeOp::ColorConst) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorColor",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"GraphNode"}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{"GraphNode/Color"}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{"Color"}}},
                         aero::UnifiedValue{aero::FloatValue{n.values[0]}},
                         aero::UnifiedValue{aero::FloatValue{n.values[1]}},
                         aero::UnifiedValue{aero::FloatValue{n.values[2]}},
                         aero::UnifiedValue{aero::FloatValue{n.values[3]}},
                         aero::UnifiedValue{false},
                         aero::UnifiedValue{false}});
                    pushGraphMeta(false);
                } else if (n.op == ShaderNodeOp::FloatConst || n.op == ShaderNodeOp::Fresnel) {
                    gAddFlt("GraphNode/Constant", "Constant", n.values[0], 0.05f);
                }
                break;
            }
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
        lastSyncedIdentityHeaderKey_.clear();
        SyncInspectorIdentityHeaderToUi();
        return;
    }

    if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
        if (inspectorShowingMotionState_ && motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX) {
            SyncMotionStateInspectorToUi();
            return;
        }
        if (motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX) {
            SyncMotionNodeInspectorToUi();
            return;
        }
    }

    if (!inspectorLocked_ && activeEditorMode_ != EditorContextMode::Scene) {
        SyncContextInspectorToUi();
        lastSyncedIdentityHeaderKey_.clear();
        SyncInspectorIdentityHeaderToUi();
        return;
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorTargetHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Entity"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
         aero::UnifiedValue{true}});

    PruneLockedInspectorEntities();
    const std::vector<std::uint64_t> targetIds = EffectiveInspectorEntityIds();

    auto updateLockUi = [&](std::string_view summary) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetInspectorLockState",
            {aero::UnifiedValue{inspectorLocked_},
             aero::UnifiedValue{aero::StringValue{summary}}});
    };

    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginInspector");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorExtras");

    if (targetIds.empty()) {
        updateLockUi(inspectorLocked_ ? "Locked (Empty)" : "");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetPrefabActionBar",
            {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}, aero::UnifiedValue{static_cast<std::int64_t>(0)}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
        lastSyncedIdentityHeaderKey_.clear();
        SyncInspectorIdentityHeaderToUi();
        return;
    }

    RegisterScriptTypesIntoSchemaRegistry();

    const bool inRemotePieInspect =
        ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() &&
        externalRuntimeBridge_ != nullptr && outlinerRemotePieMode_;
    bridge::LiveRuntimeInspectData liveInspect{};
    const bool hasLiveInspect =
        inRemotePieInspect && targetIds.size() == 1u &&
        externalRuntimeBridge_->InspectLiveEntity(targetIds.front(), liveInspect);

    std::vector<bridge::PropertyCardSchema> cards;
    if (!schemaDoc_.GetMultiNodePropertySchema(targetIds, cards)) {
        if (!hasLiveInspect) {
            updateLockUi(inspectorLocked_ ? "Locked (Missing)" : "");
            (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
            return;
        }
        auto fmtFlt = [](float v) {
            char b[48]{};
            std::snprintf(b, sizeof(b), "%.4f", v);
            return std::string(b);
        };
        auto makeField = [](std::string path, std::string label, bridge::FieldKind kind, std::string val) {
            bridge::PropertyFieldSchema f{};
            f.path = std::move(path);
            f.label = std::move(label);
            f.kind = kind;
            f.currentValue = std::move(val);
            return f;
        };

        bridge::PropertyCardSchema entCard{};
        entCard.cardId = "Entity";
        entCard.title = "Entity (Live PIE)";
        entCard.removable = false;
        entCard.fields.push_back(makeField("Name", "Name", bridge::FieldKind::String, liveInspect.name));
        entCard.fields.push_back(makeField("Active", "Active", bridge::FieldKind::Bool, liveInspect.active ? "true" : "false"));
        cards.push_back(std::move(entCard));

        bridge::PropertyCardSchema trCard{};
        trCard.cardId = "Transform";
        trCard.title = "Transform (Live PIE)";
        trCard.removable = false;
        trCard.fields.push_back(makeField("Position.X", "Position X", bridge::FieldKind::Float, fmtFlt(liveInspect.position[0])));
        trCard.fields.push_back(makeField("Position.Y", "Position Y", bridge::FieldKind::Float, fmtFlt(liveInspect.position[1])));
        trCard.fields.push_back(makeField("Position.Z", "Position Z", bridge::FieldKind::Float, fmtFlt(liveInspect.position[2])));
        trCard.fields.push_back(makeField("Rotation.X", "Rotation X", bridge::FieldKind::Float, fmtFlt(liveInspect.rotationDeg[0])));
        trCard.fields.push_back(makeField("Rotation.Y", "Rotation Y", bridge::FieldKind::Float, fmtFlt(liveInspect.rotationDeg[1])));
        trCard.fields.push_back(makeField("Rotation.Z", "Rotation Z", bridge::FieldKind::Float, fmtFlt(liveInspect.rotationDeg[2])));
        trCard.fields.push_back(makeField("Scale.X", "Scale X", bridge::FieldKind::Float, fmtFlt(liveInspect.scale[0])));
        trCard.fields.push_back(makeField("Scale.Y", "Scale Y", bridge::FieldKind::Float, fmtFlt(liveInspect.scale[1])));
        trCard.fields.push_back(makeField("Scale.Z", "Scale Z", bridge::FieldKind::Float, fmtFlt(liveInspect.scale[2])));
        cards.push_back(std::move(trCard));

        std::map<std::string, bridge::PropertyCardSchema> scriptCards;
        for (const auto& [scCard, fName, fVal] : liveInspect.scriptFields) {
            auto& sc = scriptCards[scCard];
            sc.cardId = scCard;
            sc.title = scCard + " (Live)";
            sc.removable = false;
            sc.fields.push_back(makeField(fName, fName, bridge::FieldKind::String, fVal));
        }
        for (auto& [ _, sc ] : scriptCards) {
            cards.push_back(std::move(sc));
        }
    } else if (hasLiveInspect) {
        auto fmtFlt = [](float v) {
            char b[48]{};
            std::snprintf(b, sizeof(b), "%.4f", v);
            return std::string(b);
        };
        auto fmtVec3 = [](const float v[3]) {
            char b[96]{};
            std::snprintf(b, sizeof(b), "%.4f,%.4f,%.4f", v[0], v[1], v[2]);
            return std::string(b);
        };
        for (auto& card : cards) {
            if (card.cardId == "Transform") {
                for (auto& f : card.fields) {
                    if (f.path == "Position") f.currentValue = fmtVec3(liveInspect.position);
                    else if (f.path == "Rotation") f.currentValue = fmtVec3(liveInspect.rotationDeg);
                    else if (f.path == "Scale") f.currentValue = fmtVec3(liveInspect.scale);
                    else if (f.path == "Position.X") f.currentValue = fmtFlt(liveInspect.position[0]);
                    else if (f.path == "Position.Y") f.currentValue = fmtFlt(liveInspect.position[1]);
                    else if (f.path == "Position.Z") f.currentValue = fmtFlt(liveInspect.position[2]);
                    else if (f.path == "Rotation.X") f.currentValue = fmtFlt(liveInspect.rotationDeg[0]);
                    else if (f.path == "Rotation.Y") f.currentValue = fmtFlt(liveInspect.rotationDeg[1]);
                    else if (f.path == "Rotation.Z") f.currentValue = fmtFlt(liveInspect.rotationDeg[2]);
                    else if (f.path == "Scale.X") f.currentValue = fmtFlt(liveInspect.scale[0]);
                    else if (f.path == "Scale.Y") f.currentValue = fmtFlt(liveInspect.scale[1]);
                    else if (f.path == "Scale.Z") f.currentValue = fmtFlt(liveInspect.scale[2]);
                }
            }
            for (const auto& [scCard, fName, fVal] : liveInspect.scriptFields) {
                if (card.cardId == scCard) {
                    for (auto& f : card.fields) {
                        if (f.path == fName) f.currentValue = fVal;
                    }
                }
            }
        }
    }

    const bool isMulti = targetIds.size() > 1u;
    std::string lockSummary;
    if (isMulti) {
        lockSummary = std::to_string(targetIds.size()) + " selected";
    }
    if (inspectorLocked_) {
        lockSummary = lockSummary.empty() ? "Pinned" : (lockSummary + " (Locked)");
    }
    updateLockUi(lockSummary);

    const std::uint64_t primaryId = targetIds.front();
    const auto* primaryNode = schemaDoc_.FindTreeNode(primaryId);

    // Prefab Action Bar
    std::size_t overrideCount = 0u;
    for (const auto& nr : schemaDoc_.Nodes()) {
        if (nr.meta.nodeId == primaryId) {
            overrideCount = nr.prefabOverriddenKeys.size();
            break;
        }
    }
    if (!isMulti && primaryNode && primaryNode->isPrefabInstance) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetPrefabActionBar",
            {aero::UnifiedValue{true},
             aero::UnifiedValue{aero::StringValue{std::string_view{primaryNode->prefabPath}}},
             aero::UnifiedValue{static_cast<std::int64_t>(overrideCount)}});
    } else {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetPrefabActionBar",
            {aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)}});
    }

    // Populate "+ Add Component" & "+ Attach Script" menus from ComponentSchemaRegistry
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
    const auto& scriptTypes = uiPreviewRunner_->AvailableScriptTypes();
    for (const auto& sch : schemaRegistry_.AllSchemas()) {
        if (sch.typeId == "Entity" || sch.typeId == "Transform") continue;
        const bool isScriptCard = std::find(scriptTypes.begin(), scriptTypes.end(), sch.typeId) != scriptTypes.end();
        bool attached = false;
        if (primaryNode) {
            attached = std::find(primaryNode->attachedCardIds.begin(), primaryNode->attachedCardIds.end(), sch.typeId) != primaryNode->attachedCardIds.end();
        }
        if (isScriptCard) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddAvailableScript",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sch.typeId}}},
                 aero::UnifiedValue{attached}});
        } else {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddBuiltInComponent",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sch.typeId}}},
                 aero::UnifiedValue{attached}});
        }
    }

    bool allTargetsLocked = true;
    for (const auto id : targetIds) {
        const auto* tn = schemaDoc_.FindTreeNode(id);
        if (!tn || !tn->locked) { allTargetsLocked = false; break; }
    }

    auto pushMeta = [&](std::string_view groupKey, bool mixed, std::string_view headerText, bool canRemove, bool readOnly) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetLastInspectorItemMeta",
            {aero::UnifiedValue{aero::StringValue{groupKey}},
             aero::UnifiedValue{mixed},
             aero::UnifiedValue{aero::StringValue{headerText}},
             aero::UnifiedValue{canRemove},
             aero::UnifiedValue{readOnly}});
    };

    for (const auto& c : cards) {
        if (c.cardId == "UiDocumentMount" || c.cardId == "MotionScene") {
            SyncInspectorVmBindingsToUi();
            break;
        }
    }

    for (const auto& card : cards) {
        std::map<std::string, std::string> cardValMap;
        for (const auto& f : card.fields) {
            cardValMap[f.path] = f.currentValue;
        }

        if (!isMulti && (card.cardId == "UiDocumentMount" || card.cardId == "MotionScene")) {
            const std::string pillHostId = (card.cardId == "UiDocumentMount" ? "uihost_pills:" : "motionhost_pills:") + std::to_string(primaryId);
            const std::string primaryVal = card.cardId == "UiDocumentMount"
                ? (cardValMap.count("XamlPath") ? cardValMap["XamlPath"] : std::string{})
                : (cardValMap.count("Source") ? cardValMap["Source"] : std::string{});
            const std::string secVal = card.cardId == "UiDocumentMount"
                ? (cardValMap.count("DataContext") ? cardValMap["DataContext"] : std::string{})
                : (cardValMap.count("StateMachine") ? cardValMap["StateMachine"] : std::string{});
            const std::string evVal = (card.cardId == "UiDocumentMount" && cardValMap.count("EventCallback"))
                ? cardValMap["EventCallback"]
                : std::string{};
            const std::string_view catTitle = card.title.empty() ? std::string_view(card.cardId) : std::string_view(card.title);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorCustomHost",
                {aero::UnifiedValue{aero::StringValue{catTitle}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{pillHostId}}},
                 aero::UnifiedValue{aero::StringValue{catTitle}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{pillHostId}}}});
            pushMeta(card.cardId, false, "", card.removable, false);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetEntityUiHostCard",
                {aero::UnifiedValue{aero::StringValue{std::string_view{pillHostId}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(primaryId)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{card.cardId}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{primaryVal}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{secVal}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{evVal}}}});
        }

        // Check Tier-2 [CustomEditor(target = "...")] plugin override
        if (const auto* ce = pluginRegistry_.FindCustomEditorForTarget(card.cardId)) {
            const std::string customId = "custom_ed:" + card.cardId;
            const auto hookRes = pluginRegistry_.InvokeCustomEditorHook(
                card.cardId,
                ce->inspectorMethodName,
                {realscript::runtime::Value{static_cast<std::int64_t>(primaryId)}});
            for (const auto& l : hookRes.logs) AppendConsoleLog(ConsoleSeverity::Info, "Plugin", l);
            std::string customXaml;
            std::string subtitle = hookRes.returnValueText.empty() ? "Custom Plugin Inspector" : hookRes.returnValueText;
            if (!ce->xamlPath.empty()) {
                const auto pRoot = pluginRegistry_.PluginRootForId(ce->pluginId);
                std::filesystem::path absXaml;
                std::string pErr;
                if (!pRoot.empty() && EditorPluginRegistry::ResolveSandboxedPath(pRoot, ce->xamlPath, absXaml, pErr, false)) {
                    customXaml = ReadFileUtf8(absXaml);
                }
            } else if (!hookRes.returnValueText.empty() && hookRes.returnValueText.front() == '<') {
                customXaml = hookRes.returnValueText;
            }
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorCustomHost",
                {aero::UnifiedValue{aero::StringValue{std::string_view{card.title}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{card.cardId}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{card.title}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{customId}}}});
            pushMeta(card.cardId, false, "", card.removable, false);
            if (!customXaml.empty()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetInspectorCustomHostXaml",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{customId}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{customXaml}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{card.title}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{subtitle}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{"CustomEditor"}}}});
            } else {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetInspectorCustomHostSummary",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{customId}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{card.title}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{subtitle}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{"CustomEditor"}}}});
            }
        }

        for (const auto& f : card.fields) {
            if (!f.visibleWhen.empty() && !bridge::ComponentSchemaRegistry::EvaluateVisibleWhen(f.visibleWhen, cardValMap)) {
                continue;
            }
            const std::string fullPath = card.cardId + "/" + f.path;
            const bool ro = (f.kind == bridge::FieldKind::ReadOnlyText) ||
                            (allTargetsLocked && fullPath != "Entity/Locked");
            const std::string_view cat = card.title.empty() ? std::string_view(card.cardId) : std::string_view(card.title);

            switch (f.kind) {
                case bridge::FieldKind::Bool: {
                    const bool bv = (f.currentValue == "true" || f.currentValue == "1" || f.currentValue == "True");
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorBool",
                        {aero::UnifiedValue{aero::StringValue{cat}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                         aero::UnifiedValue{bv},
                         aero::UnifiedValue{f.isPrefabOverride}});
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::Int: {
                    const int iv = static_cast<int>(std::strtol(f.currentValue.c_str(), nullptr, 10));
                    if (f.minVal > -1e8 && f.maxVal < 1e8) {
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostAddInspectorIntRange",
                            {aero::UnifiedValue{aero::StringValue{cat}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                             aero::UnifiedValue{static_cast<std::int64_t>(iv)},
                             aero::UnifiedValue{static_cast<std::int64_t>(std::lround(f.minVal))},
                             aero::UnifiedValue{static_cast<std::int64_t>(std::lround(f.maxVal))},
                             aero::UnifiedValue{f.isPrefabOverride}});
                    } else {
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostAddInspectorInt",
                            {aero::UnifiedValue{aero::StringValue{cat}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                             aero::UnifiedValue{static_cast<std::int64_t>(iv)},
                             aero::UnifiedValue{f.isPrefabOverride}});
                    }
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::Float: {
                    const float fv = std::strtof(f.currentValue.c_str(), nullptr);
                    const float stp = static_cast<float>(f.step > 0.0 ? f.step : 0.1);
                    if (f.minVal > -1e8 && f.maxVal < 1e8) {
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostAddInspectorFloatRange",
                            {aero::UnifiedValue{aero::StringValue{cat}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                             aero::UnifiedValue{aero::FloatValue{fv}},
                             aero::UnifiedValue{aero::FloatValue{stp}},
                             aero::UnifiedValue{aero::FloatValue{static_cast<float>(f.minVal)}},
                             aero::UnifiedValue{aero::FloatValue{static_cast<float>(f.maxVal)}},
                             aero::UnifiedValue{f.isPrefabOverride}});
                    } else {
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostAddInspectorFloat",
                            {aero::UnifiedValue{aero::StringValue{cat}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                             aero::UnifiedValue{aero::FloatValue{fv}},
                             aero::UnifiedValue{aero::FloatValue{stp}},
                             aero::UnifiedValue{f.isPrefabOverride}});
                    }
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::Enum: {
                    std::string optsCsv;
                    int curIdx = 0;
                    std::string curName = f.currentValue;
                    for (std::size_t oi = 0u; oi < f.enumOptions.size(); ++oi) {
                        if (!optsCsv.empty()) optsCsv.push_back(';');
                        optsCsv += f.enumOptions[oi] + "=" + std::to_string(oi);
                        if (f.enumOptions[oi] == f.currentValue || std::to_string(oi) == f.currentValue) {
                            curIdx = static_cast<int>(oi);
                            curName = f.enumOptions[oi];
                        }
                    }
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorEnum",
                        {aero::UnifiedValue{aero::StringValue{cat}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{optsCsv}}},
                         aero::UnifiedValue{static_cast<std::int64_t>(curIdx)},
                         aero::UnifiedValue{aero::StringValue{std::string_view{curName}}},
                         aero::UnifiedValue{f.isPrefabOverride}});
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::Vector2: {
                    float v[2] = {0.0f, 0.0f};
                    ParseFloatsCsv(f.currentValue, v, 2u);
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorVec2",
                        {aero::UnifiedValue{aero::StringValue{cat}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                         aero::UnifiedValue{aero::FloatValue{v[0]}},
                         aero::UnifiedValue{aero::FloatValue{v[1]}},
                         aero::UnifiedValue{aero::FloatValue{static_cast<float>(f.step > 0.0 ? f.step : 0.1)}},
                         aero::UnifiedValue{f.isPrefabOverride}});
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::Vector3: {
                    float v[3] = {0.0f, 0.0f, 0.0f};
                    ParseFloatsCsv(f.currentValue, v, 3u);
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorVec3",
                        {aero::UnifiedValue{aero::StringValue{cat}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                         aero::UnifiedValue{aero::FloatValue{v[0]}},
                         aero::UnifiedValue{aero::FloatValue{v[1]}},
                         aero::UnifiedValue{aero::FloatValue{v[2]}},
                         aero::UnifiedValue{aero::FloatValue{static_cast<float>(f.step > 0.0 ? f.step : 0.1)}},
                         aero::UnifiedValue{f.isPrefabOverride}});
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::Color:
                case bridge::FieldKind::ColorHDR: {
                    float c[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                    ParseFloatsCsv(f.currentValue, c, 4u);
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorColor",
                        {aero::UnifiedValue{aero::StringValue{cat}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                         aero::UnifiedValue{aero::FloatValue{c[0]}},
                         aero::UnifiedValue{aero::FloatValue{c[1]}},
                         aero::UnifiedValue{aero::FloatValue{c[2]}},
                         aero::UnifiedValue{aero::FloatValue{c[3]}},
                         aero::UnifiedValue{f.kind == bridge::FieldKind::ColorHDR},
                         aero::UnifiedValue{f.isPrefabOverride}});
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::AssetRef: {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorAsset",
                        {aero::UnifiedValue{aero::StringValue{cat}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.currentValue}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.assetFilterExt}}},
                         aero::UnifiedValue{f.isPrefabOverride}});
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::EntityRef: {
                    const std::uint64_t refId = static_cast<std::uint64_t>(std::strtoull(f.currentValue.c_str(), nullptr, 10));
                    std::string refName;
                    if (const auto* rn = schemaDoc_.FindTreeNode(refId)) refName = rn->name;
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorEntityRef",
                        {aero::UnifiedValue{aero::StringValue{cat}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                         aero::UnifiedValue{static_cast<std::int64_t>(refId)},
                         aero::UnifiedValue{aero::StringValue{std::string_view{refName}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                         aero::UnifiedValue{f.isPrefabOverride}});
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
                case bridge::FieldKind::String:
                case bridge::FieldKind::ReadOnlyText:
                default: {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorString",
                        {aero::UnifiedValue{aero::StringValue{cat}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fullPath}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.label}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{f.currentValue}}},
                         aero::UnifiedValue{f.isPrefabOverride}});
                    pushMeta(card.cardId, f.isMixed, "", card.removable, ro);
                    break;
                }
            }
        }
    }

    // Populate RealScript [Signal] declarations + persisted Signals card connections
    if (!isMulti && primaryNode) {
        std::map<std::string, std::string> connectedSignals;
        for (const auto& nr : schemaDoc_.Nodes()) {
            if (nr.meta.nodeId != primaryId) continue;
            if (const auto sit = nr.cardProps.find("Signals"); sit != nr.cardProps.end()) {
                connectedSignals = sit->second;
            }
            break;
        }
        std::set<std::string> emittedSignals;
        for (const auto& cid : primaryNode->attachedCardIds) {
            if (cid == "Signals") continue;
            if (const auto sch = uiPreviewRunner_->GetScriptInspectorSchema(cid); sch.has_value()) {
                for (const auto& sig : sch->signals) {
                    const std::string fullSig = cid + "::" + sig.name;
                    std::string summary;
                    if (const auto cit = connectedSignals.find(fullSig); cit != connectedSignals.end() && !cit->second.empty()) {
                        summary = "-> " + cit->second;
                    } else if (const auto cit2 = connectedSignals.find(sig.name); cit2 != connectedSignals.end() && !cit2->second.empty()) {
                        summary = "-> " + cit2->second;
                    } else {
                        summary = "(";
                        for (std::size_t pi = 0u; pi < sig.parameters.size(); ++pi) {
                            if (pi > 0u) summary += ", ";
                            summary += sig.parameters[pi].typeName + " " + sig.parameters[pi].name;
                        }
                        summary += ")";
                    }
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorSignal",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{cid}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{sig.name}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{summary}}}});
                    emittedSignals.insert(fullSig);
                    emittedSignals.insert(sig.name);
                }
            }
        }
        for (const auto& [sigKey, targetDesc] : connectedSignals) {
            if (targetDesc.empty() || emittedSignals.count(sigKey) > 0u) continue;
            std::string owner = "Entity";
            std::string sigName = sigKey;
            const auto dcol = sigKey.find("::");
            if (dcol != std::string::npos) {
                owner = sigKey.substr(0u, dcol);
                sigName = sigKey.substr(dcol + 2u);
            }
            const std::string summary = "-> " + targetDesc;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorSignal",
                {aero::UnifiedValue{aero::StringValue{std::string_view{owner}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{sigName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{summary}}}});
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
    lastSyncedIdentityHeaderKey_.clear();
    SyncInspectorIdentityHeaderToUi();
}

void StudioWorkbenchSession::SyncMotionNodeInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || !motionEditor_.IsLoaded()) return;

    const auto nodes = motionEditor_.GetNodes();
    const std::uint32_t selIdx = motionEditor_.SelectedNodeIndex();
    if (selIdx >= nodes.size()) {
        SyncMotionContextInspectorToUi();
        return;
    }
    const auto& nd = nodes[selIdx];

    SyncInspectorVmBindingsToUi();

    const auto colliders = motionEditor_.GetColliders();
    bool hasBoundCollider = false;
    for (const auto& col : colliders) {
        if (col.boneNodeIndex == selIdx) {
            hasBoundCollider = true;
            break;
        }
    }
    const std::string hdrKind = (hasBoundCollider && nd.kind == 3u) ? "<Hitbox>" : "<Bone>";

    (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorTargetHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{hdrKind}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{nd.name}}},
         aero::UnifiedValue{false}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginInspector");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorExtras");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetPrefabActionBar",
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}, aero::UnifiedValue{static_cast<std::int64_t>(0)}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorLockState",
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{hdrKind}}}});

    auto pushMeta = [&](std::string_view card, bool readOnly) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetLastInspectorItemMeta",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{readOnly}});
    };
    auto addStr = [&](std::string_view card, std::string_view path, std::string_view label, std::string_view val, bool ro = false) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorString",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::StringValue{val}},
             aero::UnifiedValue{false}});
        pushMeta(card, ro);
    };
    auto addFlt = [&](std::string_view card, std::string_view path, std::string_view label, float val, float step) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorFloat",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::FloatValue{val}},
             aero::UnifiedValue{aero::FloatValue{step}},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };
    auto addBool = [&](std::string_view card, std::string_view path, std::string_view label, bool val) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorBool",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{val},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };
    auto addEnum = [&](std::string_view card, std::string_view path, std::string_view label, std::string_view opts, int cur, std::string_view curStr) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorEnum",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::StringValue{opts}},
             aero::UnifiedValue{static_cast<std::int64_t>(cur)},
             aero::UnifiedValue{aero::StringValue{curStr}},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };

    auto addVec2 = [&](std::string_view card, std::string_view path, std::string_view label, float vx, float vy, float step) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorVec2",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::FloatValue{vx}},
             aero::UnifiedValue{aero::FloatValue{vy}},
             aero::UnifiedValue{aero::FloatValue{step}},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };

    constexpr float kRadToDeg = 180.0f / 3.14159265f;
    addVec2("Transform", "MotionNode/Position", "Position", nd.x, nd.y, 1.0f);
    addFlt("Transform", "MotionNode/RotationDeg", "Rotation", nd.rotationRad * kRadToDeg, 1.0f);
    addVec2("Transform", "MotionNode/Scale", "Scale", nd.scaleX, nd.scaleY, 0.05f);
    addFlt("Transform", "MotionNode/Opacity", "Opacity", nd.opacity, 0.05f);
    addBool("Transform", "MotionNode/Hidden", "Hidden", nd.hidden);

    // Active Clip Track Spring Physics for selected node (or active track) + damped-wave curve preview
    bool hasSpringPreview = false;
    std::string springHostId;
    float springK = 0.0f;
    float springC = 0.0f;
    float springM = 1.0f;
    std::string springCsv;
    const auto clipTracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
    if (!clipTracks.empty()) {
        std::size_t trIdx = std::min<std::size_t>(motionEditor_.ActiveLocalTrackIndex(), clipTracks.size() - 1u);
        for (std::size_t ti = 0u; ti < clipTracks.size(); ++ti) {
            if (clipTracks[ti].targetNodeIndex == selIdx) {
                trIdx = ti;
                break;
            }
        }
        const auto& spTr = clipTracks[trIdx];
        const std::string spPrefix = "MotionSpring/Active/";
        addStr("Spring Physics", spPrefix + "Track", "Track", spTr.targetNodeName + "." + spTr.propTargetName, true);
        addFlt("Spring Physics", spPrefix + "Stiffness", "Stiffness", spTr.springStiffness, 5.0f);
        addFlt("Spring Physics", spPrefix + "Damping", "Damping", spTr.springDamping, 0.5f);
        addFlt("Spring Physics", spPrefix + "Mass", "Mass", spTr.springMass, 0.1f);

        // Compute 28 damped-harmonic step-response samples for live curve preview
        const float mass = std::max(0.05f, spTr.springMass);
        const float k = std::max(1.0f, spTr.springStiffness);
        const float c = std::max(0.0f, spTr.springDamping);
        float y = 0.0f;
        float v = 0.0f;
        constexpr int kSamples = 28;
        constexpr float dt = 1.0f / 30.0f;
        std::string samplesCsv;
        for (int si = 0; si < kSamples; ++si) {
            if (si > 0) {
                for (int sub = 0; sub < 2; ++sub) {
                    const float acc = (k * (1.0f - y) - c * v) / mass;
                    v += acc * (dt * 0.5f);
                    y += v * (dt * 0.5f);
                }
            }
            if (!samplesCsv.empty()) samplesCsv.push_back(',');
            char fbuf[24]{};
            std::snprintf(fbuf, sizeof(fbuf), "%.3f", static_cast<double>(y));
            samplesCsv += fbuf;
        }
        const std::string spHostId = "spring_curve_preview";
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorCustomHost",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Spring Physics"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{spHostId}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Damped Wave"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{spHostId}}}});
        pushMeta("Spring Physics", true);
        hasSpringPreview = true;
        springHostId = spHostId;
        springK = spTr.springStiffness;
        springC = spTr.springDamping;
        springM = spTr.springMass;
        springCsv = std::move(samplesCsv);
    }

    struct DeferredMotionPill {
        std::string hostId;
        std::int64_t index = 0;
        std::string name;
        std::string bind;
        std::string ev;
    };
    std::vector<DeferredMotionPill> deferredPills;

    // State Machine Inputs + unified blue {Bind ...} / purple Events pills
    const auto inputs = motionEditor_.GetInputs();
    const std::string motionKeyBase = activeMotionPath_.empty()
        ? std::string("motion")
        : RelativeProjectPath(activeMotionPath_);
    for (const auto& in : inputs) {
        const std::string path = "MotionInput/" + std::to_string(in.index);
        if (in.kind == 1u) {
            addBool("State Machine Inputs", path, in.name, in.currentValue > 0.5f);
        } else if (in.kind == 0u) {
            addFlt("State Machine Inputs", path, in.name, in.currentValue, 0.1f);
        }
        const std::string bindKey = motionKeyBase + "#" + std::to_string(in.index);
        const std::string evKey = motionKeyBase + "#MotionEvent";
        const std::string curBind = motionInputBindings_.count(bindKey) ? motionInputBindings_[bindKey] : std::string{};
        const std::string curEv = motionEventBindings_.count(evKey) ? motionEventBindings_[evKey] : std::string{};
        const std::string pillHostId = "motion_input_pills:" + std::to_string(in.index);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorCustomHost",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"State Machine Inputs"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{pillHostId}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Binding"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{pillHostId}}}});
        pushMeta("State Machine Inputs", false);
        deferredPills.push_back({pillHostId, static_cast<std::int64_t>(in.index), in.name, curBind, curEv});
    }

    // Colliders bound to this node
    for (const auto& col : colliders) {
        if (col.boneNodeIndex != selIdx) continue;
        const std::string prefix = "MotionCollider/" + std::to_string(col.index) + "/";
        const std::string roleStr = MotionAuthoringController::ColliderRoleDisplayName(col.role);
        const std::string shapeStr = MotionAuthoringController::ColliderShapeDisplayName(col.shape);
        addStr("Collider (2D)", prefix + "Name", "Collider", col.name, true);
        addEnum("Collider (2D)", prefix + "Shape", "Shape", "AABB=0;OBB=1;Circle=2;Capsule=3", static_cast<int>(col.shape), shapeStr);
        addEnum("Collider (2D)", prefix + "Role", "Role", "Hitbox=0;Hurtbox=1;Trigger=2", static_cast<int>(col.role), roleStr);
        addFlt("Collider (2D)", prefix + "OffsetX", "Offset X", col.offsetX, 1.0f);
        addFlt("Collider (2D)", prefix + "OffsetY", "Offset Y", col.offsetY, 1.0f);
        addFlt("Collider (2D)", prefix + "HalfW", "Half W", col.halfW, 1.0f);
        addFlt("Collider (2D)", prefix + "HalfH", "Half H", col.halfH, 1.0f);
        addFlt("Collider (2D)", prefix + "RotationDeg", "Rotation", col.rotationRad * kRadToDeg, 1.0f);
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");

    if (hasSpringPreview) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetInspectorSpringPreview",
            {aero::UnifiedValue{aero::StringValue{std::string_view{springHostId}}},
             aero::UnifiedValue{aero::FloatValue{springK}},
             aero::UnifiedValue{aero::FloatValue{springC}},
             aero::UnifiedValue{aero::FloatValue{springM}},
             aero::UnifiedValue{aero::StringValue{std::string_view{springCsv}}}});
    }
    for (const auto& pill : deferredPills) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetMotionInputBindingCard",
            {aero::UnifiedValue{aero::StringValue{std::string_view{pill.hostId}}},
             aero::UnifiedValue{pill.index},
             aero::UnifiedValue{aero::StringValue{std::string_view{pill.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{pill.bind}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{pill.ev}}}});
    }
    lastSyncedIdentityHeaderKey_.clear();
    SyncInspectorIdentityHeaderToUi();
}

void StudioWorkbenchSession::SyncMotionStateInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || !motionEditor_.IsLoaded()) return;

    const std::uint32_t layerIdx = motionEditor_.ActiveLayerIndex();
    const auto states = motionEditor_.GetLayerStates(layerIdx);
    const std::uint32_t selSt = motionEditor_.SelectedStateIndex();
    if (selSt >= states.size()) {
        inspectorShowingMotionState_ = false;
        SyncMotionNodeInspectorToUi();
        return;
    }
    const auto& st = states[selSt];

    (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorTargetHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"MotionState"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{st.name}}},
         aero::UnifiedValue{false}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginInspector");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorExtras");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetPrefabActionBar",
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}, aero::UnifiedValue{static_cast<std::int64_t>(0)}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorLockState",
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{"Motion State"}}}});

    auto pushMeta = [&](std::string_view card, bool readOnly) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetLastInspectorItemMeta",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{readOnly}});
    };
    auto addStr = [&](std::string_view card, std::string_view path, std::string_view label, std::string_view val, bool ro = true) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorString",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::StringValue{val}},
             aero::UnifiedValue{false}});
        pushMeta(card, ro);
    };
    auto addFlt = [&](std::string_view card, std::string_view path, std::string_view label, float val, float step) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorFloat",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::FloatValue{val}},
             aero::UnifiedValue{aero::FloatValue{step}},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };
    auto addBool = [&](std::string_view card, std::string_view path, std::string_view label, bool val) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorBool",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{val},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };

    addStr("MotionState", "MotionState/Name", "State", st.name, true);
    addStr("MotionState", "MotionState/Kind", "Kind", st.kindLabel, true);
    addBool("MotionState", "MotionState/IsEntry", "Is Entry", st.isEntry);

    const auto transitions = motionEditor_.GetLayerTransitions(layerIdx);
    const auto allInputs = motionEditor_.GetInputs();
    std::string inputEnumOpts;
    for (std::size_t ii = 0u; ii < allInputs.size(); ++ii) {
        if (!inputEnumOpts.empty()) inputEnumOpts.push_back(';');
        inputEnumOpts += allInputs[ii].name + "=" + std::to_string(allInputs[ii].index);
    }
    auto addEnum = [&](std::string_view card, std::string_view path, std::string_view label, std::string_view opts, int cur, std::string_view curStr) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorEnum",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::StringValue{opts}},
             aero::UnifiedValue{static_cast<std::int64_t>(cur)},
             aero::UnifiedValue{aero::StringValue{curStr}},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };

    for (const auto& tr : transitions) {
        if (tr.fromStateIndex != selSt) continue;
        const std::string card = "Transition -> " + tr.toStateName;
        const std::string pfx = "MotionTransition/" + std::to_string(tr.globalIndex) + "/";
        addStr(card, pfx + "Target", "To State", tr.toStateName, true);
        addFlt(card, pfx + "Duration", "Blend Sec", tr.durationSec, 0.02f);
        addBool(card, pfx + "HasExitTime", "Has Exit Time", tr.hasExitTime);
        addFlt(card, pfx + "ExitTime", "Exit Time", tr.exitTimeNormalized, 0.05f);
        addBool(card, pfx + "CanInterrupt", "Can Interrupt", tr.canInterrupt);

        const auto conds = motionEditor_.GetTransitionConditions(tr.globalIndex);
        for (const auto& c : conds) {
            const std::string cpfx = "MotionCondition/" + std::to_string(c.globalIndex) + "/";
            const std::string cLabel = "Cond#" + std::to_string(c.localIndex);
            if (!inputEnumOpts.empty()) {
                addEnum(card, cpfx + "Input", cLabel + " Input", inputEnumOpts, static_cast<int>(c.inputIndex), c.inputName);
            }
            addEnum(
                card,
                cpfx + "Op",
                cLabel + " Op",
                "===0;!==1;<==2;>==3;<=4;>=5;trigger=6",
                static_cast<int>(c.op),
                c.opLabel);
            addFlt(card, cpfx + "Threshold", cLabel + " Threshold", c.threshold, 0.1f);
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
    lastSyncedIdentityHeaderKey_.clear();
    SyncInspectorIdentityHeaderToUi();
}

} // namespace aero_studio
