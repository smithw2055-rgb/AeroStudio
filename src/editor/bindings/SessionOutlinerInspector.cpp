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
    std::vector<std::uint64_t> out;
    out.reserve(src.size());
    for (const auto id : src) {
        if (id == 0u) continue;
        if (schemaDoc_.NodeExists(id) &&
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

    std::vector<bridge::SchemaTreeNode> tree;
    schemaDoc_.EnumerateTreeNodes(tree);

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearOutliner");
    for (const auto& n : tree) {
        std::string compTags;
        std::string scriptNames;
        auto appendTag = [&](std::string_view tag) {
            if (!compTags.empty()) compTags.push_back(',');
            compTags.append(tag);
        };
        for (const auto& cid : n.attachedCardIds) {
            const std::string low = ToLowerTag(cid);
            appendTag(low);
            if (low == "cameracomponent") appendTag("camera");
            else if (low == "meshrenderer3d") appendTag("mesh");
            else if (low == "spriterenderer2d") appendTag("sprite");
            else if (low == "tilemap2d") appendTag("tilemap");
            else if (low.find("light") != std::string::npos) appendTag("light");
            else if (low.find("collider") != std::string::npos) appendTag("collider");
            else if (low.find("rigidbody") != std::string::npos) appendTag("rigidbody");
            else if (low.find("audio") != std::string::npos) appendTag("audio");
            else if (cid.find("::") != std::string::npos || cid.find('.') != std::string::npos) {
                appendTag("script");
                if (!scriptNames.empty()) scriptNames.push_back(',');
                scriptNames += cid;
            }
        }
        if (n.isPrefabInstance) appendTag("prefab");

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
}

void StudioWorkbenchSession::SyncGizmoToolbarToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetGizmoToolbarState",
        {aero::UnifiedValue{static_cast<std::int64_t>(gizmoMode_)},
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
        return;
    }

    if (!inspectorLocked_ && activeEditorMode_ != EditorContextMode::Scene) {
        SyncContextInspectorToUi();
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
        return;
    }

    RegisterScriptTypesIntoSchemaRegistry();

    std::vector<bridge::PropertyCardSchema> cards;
    if (!schemaDoc_.GetMultiNodePropertySchema(targetIds, cards)) {
        updateLockUi(inspectorLocked_ ? "Locked (Missing)" : "");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
        return;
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

    for (const auto& card : cards) {
        std::map<std::string, std::string> cardValMap;
        for (const auto& f : card.fields) {
            cardValMap[f.path] = f.currentValue;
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

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
}

} // namespace aero_studio
