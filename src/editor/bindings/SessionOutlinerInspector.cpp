#include "SessionInternal.hpp"

#include <aero_engine/anim2d/Anim2DAsset.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <unordered_map>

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

void LoadAnim2dStatesAndSockets(
    const AssetDatabase& assetDb,
    const std::string& rawCtrlPath,
    std::vector<std::string>& outStates,
    std::vector<std::string>& outSockets) {
    outStates.clear();
    outSockets.clear();
    if (rawCtrlPath.empty()) return;
    std::filesystem::path absPath;
    if (const AssetRecord* rec = assetDb.FindByRelativePath(rawCtrlPath)) {
        absPath = rec->absolutePath;
    } else if (!assetDb.ProjectRoot().empty()) {
        absPath = assetDb.ProjectRoot() / U8Path(rawCtrlPath);
    } else {
        absPath = U8Path(rawCtrlPath);
    }
    aero_engine::anim2d::Anim2DControllerAsset a2{};
    if (!aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(absPath, a2, nullptr)) return;
    auto pushUnique = [](std::vector<std::string>& vec, const std::string& val) {
        if (val.empty()) return;
        if (std::find(vec.begin(), vec.end(), val) == vec.end()) {
            vec.push_back(val);
        }
    };
    if (!a2.layers.empty()) {
        for (const auto& st : a2.layers[0].states) {
            if (st.kind != aero_engine::anim2d::Anim2DSmStateKind::Entry &&
                st.kind != aero_engine::anim2d::Anim2DSmStateKind::AnyState &&
                st.kind != aero_engine::anim2d::Anim2DSmStateKind::Exit) {
                pushUnique(outStates, st.name);
            }
        }
    }
    pushUnique(outStates, a2.defaultState);
    for (const auto& eq : a2.equips) {
        pushUnique(outSockets, eq.mountName);
    }
    for (const auto& cl : a2.clips) {
        for (const auto& m : cl.mounts) {
            if (m.kind == aero_engine::anim2d::Anim2DMountKind::AnchorPoint) {
                pushUnique(outSockets, m.name);
            }
        }
    }
}

std::filesystem::path FindProjectScriptFile(const AssetDatabase& assets, std::string_view source) {
    if (source.empty() || assets.ProjectRoot().empty()) return {};
    if (const auto* rec = assets.FindByRelativePath(source); rec && rec->kind == AssetKind::RealScript) {
        return rec->absolutePath;
    }
    auto path = U8Path(source);
    const std::string ext = ToLowerTag(ToUtf8GenericStr(path.extension()));
    if (ext != ".rs" && ext != ".rscript") return {};
    std::error_code ec;
    const auto project = std::filesystem::weakly_canonical(assets.ProjectRoot(), ec);
    if (ec) return {};
    if (!path.is_absolute()) path = project / path;
    path = std::filesystem::weakly_canonical(path, ec);
    if (ec) return {};
    const auto rel = path.lexically_relative(project);
    return !rel.empty() && *rel.begin() != ".." && std::filesystem::is_regular_file(path, ec)
        ? path : std::filesystem::path{};
}

bool IsHierarchyScriptCard(const bridge::ComponentSchemaRegistry& schemas, std::string_view cardKey) {
    if (const auto* schema = schemas.FindSchema(cardKey)) return schema->category == "Scripts";
    // The runtime hierarchy may already contain a type the editor has not registered.
    return cardKey.find("::") != std::string_view::npos || cardKey.find('.') != std::string_view::npos;
}

std::filesystem::path FindBoundScriptSource(
    const AssetDatabase& assets,
    const realscript::game::GameProgram& compiled,
    std::string_view cardKey) {
    if (!compiled.valid() || !compiled.program()) return {};
    for (const auto& module : compiled.program()->modules()) {
        for (const auto& type : module.types) {
            if (realscript::semantic::canonicalTypeName(type) == cardKey ||
                (!module.name.empty() && module.name + "." + type.name == cardKey)) {
                return FindProjectScriptFile(assets, type.sourceName);
            }
        }
    }
    return {};
}

std::filesystem::path FindAnimatorScriptSource(const AssetDatabase& assets, std::string_view controllerPath) {
    if (controllerPath.empty() || assets.ProjectRoot().empty()) return {};
    auto assetPath = U8Path(controllerPath);
    if (const auto* rec = assets.FindByRelativePath(controllerPath)) assetPath = rec->absolutePath;
    else if (!assetPath.is_absolute()) assetPath = assets.ProjectRoot() / assetPath;
    aero_engine::anim2d::Anim2DControllerAsset animation{};
    if (!aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(assetPath, animation, nullptr)) return {};
    auto source = FindProjectScriptFile(assets, animation.controllerScript);
    if (source.empty() && !animation.controllerScript.empty()) {
        const auto declaredPath = U8Path(animation.controllerScript);
        if (!declaredPath.is_absolute()) {
            source = FindProjectScriptFile(assets, ToUtf8GenericStr(assetPath.parent_path() / declaredPath));
        }
    }
    return source;
}

void AddEditScriptInspectorAction(aero::AeroAppHost& host, const aero::ObjectRef& root,
    std::string_view category, std::string_view groupKey, std::string_view command,
    std::string_view commandArg, bool removable) {
    const auto val = [](std::string_view s) { return aero::UnifiedValue{aero::StringValue{s}}; };
    const std::string id = "inspector_script_source:" + std::string(command) + ":" + std::string(groupKey);
    (void)host.InvokeScriptMethod(root, "HostAddInspectorCustomHost",
        {val(category), val(id), val("Edit Script"), val(id)});
    (void)host.InvokeScriptMethod(root, "HostSetLastInspectorItemMeta",
        {val(groupKey), aero::UnifiedValue{false}, val(""), aero::UnifiedValue{removable}, aero::UnifiedValue{false}});
    (void)host.InvokeScriptMethod(root, "HostSetInspectorEditScriptAction",
        {val(id), val(command), val(commandArg)});
}

bool TrySyncOutlinerSelection(StudioWorkbenchSession& session) {
    if (session.ActiveEditorContextMode() != EditorContextMode::Scene) return false;
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    if (!root.valid()) return false;

    std::string selectedIds;
    for (const auto id : session.SelectedEntityIds()) {
        if (id == 0u || id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) return false;
        if (!selectedIds.empty()) selectedIds.push_back(',');
        selectedIds += std::to_string(id);
    }
    aero::UnifiedValue result{};
    bool applied = false;
    return host.InvokeScriptMethod(root, "HostApplyOutlinerSelection",
        {aero::UnifiedValue{aero::StringValue{std::string_view{selectedIds}}}}, &result) &&
        result.tryGetBool(applied) && applied;
}

} // namespace

void StudioWorkbenchSession::SelectEntity(std::uint64_t entityId) {
    sceneSelectionUiFrame_ = 0u;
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
    SelectSceneEntity(entityId, false);
}

void StudioWorkbenchSession::SelectSceneEntity(std::uint64_t entityId, bool deferUi, bool outlinerContext) {
    inspectorSceneSettingsPath_.clear();
    if (entityId == schemaDoc_.SceneRootId()) entityId = 0u;
    if (tilemapPolyDragVertex_ >= 0) (void)FinishTilemapStroke(false);
    deferSceneSelectionForOutlinerMenu_ = outlinerContext;
    marqueeActive_ = false;
    selectedEntityId_ = entityId;
    selectedEntityIds_.clear();
    if (entityId != 0u) {
        selectedEntityIds_.push_back(entityId);
    }
    tilemapPolyDragVertex_ = -1;
    if (entityId != 0u) {
        if (const auto* tn = schemaDoc_.FindTreeNode(entityId)) {
            const bool isTm = NodeHasCardId(tn, "Tilemap2D") ||
                              NodeHasCardId(tn, "TilemapGrid") ||
                              NodeHasCardId(tn, "TilemapLayer");
            if (!isTm) {
                tilemapBrushEnabled_ = false;
                tilemapHasEditCell_ = false;
            }
        }
    }
    if (!inspectorLocked_) {
        if (inspectorShowingAsset_) {
            inspectedAssetKind_ = InspectedAssetKind::None;
            inspectedAssetPath_.clear();
        }
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        inspectorShowingTile_ = false;
        activeEditorMode_ = EditorContextMode::Scene;
    }
    if (deferUi) {
        deferredSceneSelectionId_ = entityId;
        sceneSelectionUiFrame_ = frameCounter_ + 1u;
        return;
    }
    SyncSceneSelectionToUi();
}

void StudioWorkbenchSession::SyncSceneSelectionToUi() {
    sceneSelectionUiFrame_ = 0u;
    if (!deferSceneSelectionForOutlinerMenu_ && !TrySyncOutlinerSelection(*this)) SyncOutlinerToUi();
    deferSceneSelectionForOutlinerMenu_ = false;
    SyncInspectorToUi(false);
    SyncSceneViewportOverlaysToUi();
    SyncStatusBarToUi();
    RenderSceneViewportAndPublishTexture();
    (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnSelectionChanged);
}

void StudioWorkbenchSession::ApplyDeferredSceneSelectionUi() {
    if (sceneSelectionUiFrame_ == 0u || frameCounter_ < sceneSelectionUiFrame_) return;
    if (deferSceneSelectionForOutlinerMenu_) {
        const auto root = appHost_.RootScriptObject();
        aero::UnifiedValue result{};
        bool open = false;
        if (root.valid() && appHost_.InvokeScriptMethod(root, "IsOutlinerContextMenuOpen", {}, &result) &&
            result.tryGetBool(open) && open) return;
    }
    sceneSelectionUiFrame_ = 0u;
    if (activeEditorMode_ == EditorContextMode::Scene && selectedEntityId_ == deferredSceneSelectionId_ &&
        schemaDoc_.NodeExists(selectedEntityId_)) {
        SyncSceneSelectionToUi();
    } else {
        deferSceneSelectionForOutlinerMenu_ = false;
    }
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
    if (ShowingSceneSettings()) {
        if (const auto owner = schemaDoc_.SceneRootId(); owner != 0u) return {owner};
        return {};
    }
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

bool StudioWorkbenchSession::OpenOutlinerEntityScript(std::uint64_t entityId) {
    if (entityId == 0u || activeEditorMode_ != EditorContextMode::Scene) return false;
    const auto* authored = schemaDoc_.FindTreeNode(entityId);
    const std::vector<std::string>* cardIds = authored ? &authored->attachedCardIds : nullptr;
    if (ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() && outlinerRemotePieMode_) {
        const auto live = std::find_if(lastRuntimeOutlinerTree_.begin(), lastRuntimeOutlinerTree_.end(),
            [entityId](const auto& row) { return row.id == entityId; });
        if (live == lastRuntimeOutlinerTree_.end()) return false;
        cardIds = &live->attachedCardIds;
        if (live->isRuntimeSpawned) authored = nullptr;
    }
    if (!cardIds) return false;

    std::filesystem::path sourcePath;
    if (uiPreviewRunner_) {
        for (const auto& card : *cardIds) {
            if (!IsHierarchyScriptCard(schemaRegistry_, card)) continue;
            sourcePath = FindBoundScriptSource(assetDb_, uiPreviewRunner_->CompiledProgram(), card);
            if (!sourcePath.empty()) break;
        }
    }
    if (sourcePath.empty() && NodeHasCardId(authored, "Animator2D")) {
        sourcePath = FindAnimatorScriptSource(assetDb_,
            schemaDoc_.GetPropertyValue(entityId, "Animator2D", "ControllerPath"));
    }
    if (sourcePath.empty()) {
        AppendConsoleLog(ConsoleSeverity::Warn, "Hierarchy", "No editable RealScript source found for this entity.");
        return false;
    }
    EditorCommandPayload open{};
    open.assetPath = RelativeProjectPath(sourcePath);
    if (open.assetPath.empty()) open.assetPath = ToUtf8GenericStr(sourcePath);
    return ExecuteCommand("open_script_tab", open);
}

bool StudioWorkbenchSession::HandleInspectorCardAction(std::string_view cardKey, std::string_view action) {
    if (cardKey.empty() || action.empty()) return false;
    const auto targetIds = EffectiveInspectorEntityIds();
    if (targetIds.empty()) return false;

    if (action == "EditScript") {
        if (targetIds.size() != 1u) return false;
        const auto* node = schemaDoc_.FindTreeNode(targetIds.front());
        if (!NodeHasCardId(node, cardKey)) return false;
        std::filesystem::path sourcePath;
        if (cardKey == "Animator2D") {
            sourcePath = FindAnimatorScriptSource(assetDb_,
                schemaDoc_.GetPropertyValue(targetIds.front(), cardKey, "ControllerPath"));
        } else if (uiPreviewRunner_) {
            sourcePath = FindBoundScriptSource(assetDb_, uiPreviewRunner_->CompiledProgram(), cardKey);
        }
        if (sourcePath.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Inspector",
                "No editable RealScript source found for " + std::string(cardKey));
            return false;
        }
        EditorCommandPayload open{};
        open.assetPath = RelativeProjectPath(sourcePath);
        if (open.assetPath.empty()) open.assetPath = ToUtf8GenericStr(sourcePath);
        return ExecuteCommand("open_script_tab", open);
    }

    if ((cardKey == "UiDocumentMount" && action == "EditXaml") ||
        (cardKey == "MotionScene" && action == "EditMotion") ||
        (cardKey == "Animator2D" && action == "EditAnim2D")) {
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

    if (IsTilemapEditingLocked() && IsTilemapCardId(cardKey)) return false;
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
    sceneSelectionUiFrame_ = 0u;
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
    if (!TrySyncOutlinerSelection(*this)) SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnSelectionChanged);
}

void StudioWorkbenchSession::SetSelectedEntities(std::vector<std::uint64_t> entityIds) {
    sceneSelectionUiFrame_ = 0u;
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
    if (!TrySyncOutlinerSelection(*this)) SyncOutlinerToUi();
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
    if (selectedEntityId_ == schemaDoc_.SceneRootId()) return false;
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
    if (entityId == schemaDoc_.SceneRootId()) return false;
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
    const auto* scriptSchema = schemaRegistry_.FindSchema(canonicalTypeName);
    if (!scriptSchema || scriptSchema->category != "Scripts") return false;
    const bool ok = schemaDoc_.AddScriptCard(entityId, canonicalTypeName);
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Attached script " + std::string(canonicalTypeName) + " to #" + std::to_string(entityId));
        UpdateUiPreviewRunnerContext();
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
        UpdateUiPreviewRunnerContext();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

void StudioWorkbenchSession::SyncOutlinerToUi(bool runtimeRefreshOnly, FrameProfileSample* frameProfile) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const bool inExternalPie =
        ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() && externalRuntimeBridge_ != nullptr;
    std::vector<bridge::SchemaTreeNode> tree;
    bool usedRemoteTree = false;
    if (inExternalPie && outlinerRemotePieMode_) {
        std::vector<bridge::LiveRuntimeEntityNode> liveNodes;
        bridge::LiveSceneTreeTimings timings{};
        const auto result = externalRuntimeBridge_->EnumerateLiveSceneTree(liveNodes, runtimeRefreshOnly, frameProfile ? &timings : nullptr);
        if (frameProfile) {
            frameProfile->remoteHierarchyRpcMs = timings.rpcMs;
            frameProfile->remoteHierarchyParseMs = timings.parseMs;
            frameProfile->remoteHierarchyResponseBytes = timings.responseBytes;
            frameProfile->remoteHierarchyFull = result == bridge::LiveSceneTreeResult::Full;
            frameProfile->remoteHierarchyUnchanged = result == bridge::LiveSceneTreeResult::Unchanged;
        }
        if (result == bridge::LiveSceneTreeResult::Unchanged) return;
        if (result == bridge::LiveSceneTreeResult::Full) {
            if (runtimeRefreshOnly && liveNodes == lastRuntimeOutlinerTree_) return;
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
            lastRuntimeOutlinerTree_ = std::move(liveNodes);
        }
    }
    if (!usedRemoteTree) {
        if (runtimeRefreshOnly) return;
        lastRuntimeOutlinerTree_.clear();
        schemaDoc_.EnumerateTreeNodes(tree);
    }

    // A persisted script owner is scene metadata, not an authored hierarchy row.
    // Old wrapped scenes retain their stored transforms, but their rows display flat.
    const auto owner = std::find_if(tree.begin(), tree.end(), [](const auto& node) {
        return node.parentId == 0u && node.uniqueName == bridge::SchemaDocumentModel::SceneRootUniqueName;
    });
    if (owner != tree.end()) {
        const auto ownerId = owner->nodeId;
        tree.erase(owner);
        for (auto& node : tree) {
            if (node.parentId == ownerId) node.parentId = 0u;
        }
    }
    const auto applyStarted = frameProfile ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    if (!runtimeRefreshOnly) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetOutlinerPieMode",
            {aero::UnifiedValue{inExternalPie}, aero::UnifiedValue{outlinerRemotePieMode_}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearOutliner");
    std::unordered_map<std::string, bool> animatorScriptLinks;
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
            if (IsHierarchyScriptCard(schemaRegistry_, cid)) {
                appendTag("script");
                if (!scriptNames.empty()) scriptNames.push_back(',');
                scriptNames += cid;
            }
            else if (low == "cameracomponent") appendTag("camera");
            else if (low == "meshrenderer3d") appendTag("mesh");
            else if (low == "spriterenderer2d") appendTag("sprite");
            else if (low == "tilemap2d") appendTag("tilemap");
            else if (low == "tilemapgrid") { appendTag("tilemap_grid"); appendTag("tilemap"); }
            else if (low == "tilemaplayer") {
                appendTag("tilemap_layer");
                appendTag("tilemap");
                const std::string lk = schemaDoc_.GetPropertyValue(n.nodeId, "TilemapLayer", "LayerKind");
                const int kindIdx = ParseTilemapLayerKindIndex(lk);
                static constexpr const char* kLayerTagNames[6] = {
                    "layer_visual", "layer_collision", "layer_oneway", "layer_nav", "layer_fog", "layer_build"};
                appendTag(kLayerTagNames[std::clamp(kindIdx, 0, 5)]);
            }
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
        }
        // Some authored Animator2D components explicitly link a source through the
        // animation asset without a separate behavior card. Parse each asset at most
        // once per authored-tree refresh and never do file I/O on remote PIE refreshes.
        if (!usedRemoteTree && scriptNames.empty() &&
            std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), "Animator2D") != n.attachedCardIds.end()) {
            const std::string controller = schemaDoc_.GetPropertyValue(n.nodeId, "Animator2D", "ControllerPath");
            if (!controller.empty()) {
                auto [entry, inserted] = animatorScriptLinks.try_emplace(controller, false);
                if (inserted) entry->second = !FindAnimatorScriptSource(assetDb_, controller).empty();
                if (entry->second) {
                    scriptNames = "Animator2D";
                    appendTag("script");
                }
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
        if (!n.isPrefabInstance) {
            if (std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), "TilemapGrid") != n.attachedCardIds.end()) {
                kindTag = "TilemapGrid";
            } else if (std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), "TilemapLayer") != n.attachedCardIds.end()) {
                kindTag = "TilemapLayer";
            } else if (std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), "Tilemap2D") != n.attachedCardIds.end()) {
                kindTag = "Tilemap";
            }
        }
        if (kindTag == "Node") kindTag = "Entity";
        if (n.parentId == 0u && n.uniqueName == bridge::SchemaDocumentModel::SceneRootUniqueName) kindTag = "SceneRoot";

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
    if (frameProfile) {
        frameProfile->remoteHierarchyApplyMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - applyStarted).count();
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

    if (motionEditor_.IsAnim2d()) {
        if (const auto* a2 = motionEditor_.GetAnim2DAsset()) {
            const std::string actorNm = a2->name.empty() ? std::string("Actor2D") : a2->name;
            (void)InvokeShellMethod(
                appHost_, "HostClearAnim2dNavigator",
                {aero::UnifiedValue{aero::StringValue{std::string_view{docTitle}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{actorNm}}}});
            (void)InvokeShellMethod(
                appHost_, "HostSetAnim2dNavigatorScript",
                {aero::UnifiedValue{aero::StringValue{std::string_view{a2->controllerScript}}}});

            // Clean 2-level Animation Outliner: Selectable Root Node [Actor2D] (global properties live strictly in Right Inspector!)
            const bool isRootSelected = (anim2dSelectedFocusKind_ == "actor" || anim2dCanvasKind_ == "actor");
            (void)InvokeShellMethod(
                appHost_, "HostAddAnim2dNavPart",
                {aero::UnifiedValue{static_cast<std::int64_t>(0)},
                 aero::UnifiedValue{static_cast<std::int64_t>(-1)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{actorNm}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"Actor2D"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{a2->defaultSlot}}},
                 aero::UnifiedValue{true},
                 aero::UnifiedValue{false},
                 aero::UnifiedValue{isRootSelected}});

            const auto layerRt = motionEditor_.QueryLayerStates();
            const std::uint32_t activeLayerIdx = motionEditor_.ActiveLayerIndex();
            for (std::uint32_t li = 0u; li < static_cast<std::uint32_t>(a2->layers.size()); ++li) {
                const auto& lay = a2->layers[li];
                std::string actState;
                std::string resClip;
                for (const auto& lr : layerRt) {
                    if (lr.layerIndex == li) {
                        actState = lr.currentStateName;
                        resClip = lr.resolvedClipName;
                        break;
                    }
                }
                const bool treeSelected = (anim2dCanvasKind_ == "tree" ||
                    (motionStageMode_ == MotionStageMode::StateMachine && anim2dCanvasKind_ != "blendspace2d")) &&
                    (li == activeLayerIdx);
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dNavLayer",
                    {aero::UnifiedValue{static_cast<std::int64_t>(li)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{lay.name}}},
                     aero::UnifiedValue{lay.enabled},
                     aero::UnifiedValue{aero::FloatValue{lay.defaultWeight}},
                     aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(lay.blendMode))},
                     aero::UnifiedValue{treeSelected},
                     aero::UnifiedValue{aero::StringValue{std::string_view{actState}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{resClip}}}});

                std::string maskCsv;
                for (std::size_t mi = 0u; mi < lay.trackMask.size(); ++mi) {
                    if (mi > 0u) maskCsv += ", ";
                    maskCsv += lay.trackMask[mi];
                }
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dNavLayerMask",
                    {aero::UnifiedValue{static_cast<std::int64_t>(li)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{maskCsv}}}});

                for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(lay.states.size()); ++si) {
                    const auto& st = lay.states[si];
                    if (st.kind != aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D &&
                        st.kind != aero_engine::anim2d::Anim2DSmStateKind::BlendSpace1D) continue;
                    const bool bsSel = (anim2dCanvasKind_ == "blendspace2d") &&
                        (li == activeLayerIdx) &&
                        (anim2dSelectedBlendSpaceStateIdx_ == static_cast<std::int32_t>(si));
                    (void)InvokeShellMethod(
                        appHost_, "HostAddAnim2dNavBlendSpace",
                        {aero::UnifiedValue{static_cast<std::int64_t>(li)},
                         aero::UnifiedValue{static_cast<std::int64_t>(si)},
                         aero::UnifiedValue{aero::StringValue{std::string_view{st.name}}},
                         aero::UnifiedValue{static_cast<std::int64_t>(st.blendPoints.size())},
                         aero::UnifiedValue{aero::StringValue{std::string_view{st.blendParamX}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{st.blendParamY}}},
                         aero::UnifiedValue{bsSel}});
                }
            }

            auto findSlotTexPath = [&](const std::string& slotName) -> std::string {
                const std::string want = !slotName.empty() ? slotName : a2->defaultSlot;
                for (const auto& sl : a2->slots) {
                    if (sl.name == want && !sl.baseColorPath.empty()) return sl.baseColorPath;
                }
                for (const auto& sl : a2->slots) {
                    if (!sl.baseColorPath.empty()) return sl.baseColorPath;
                }
                return {};
            };

            const std::uint32_t actClip = motionEditor_.ActiveClipIndex();
            for (std::uint32_t ci = 0u; ci < static_cast<std::uint32_t>(a2->clips.size()); ++ci) {
                const auto& clip = a2->clips[ci];
                std::string sliceName;
                std::string slotName = clip.defaultSlot;
                std::int64_t frameCount = 0;
                if (!clip.visualTracks.empty()) {
                    const auto& vt0 = clip.visualTracks[0];
                    frameCount = static_cast<std::int64_t>(vt0.frames.size());
                    if (!vt0.slotName.empty()) slotName = vt0.slotName;
                    if (!vt0.frames.empty()) sliceName = vt0.frames[0].sliceName;
                    else if (!vt0.slicePattern.empty()) {
                        sliceName = aero_engine::anim2d::Anim2DControllerAsset::ExpandSlicePattern(vt0.slicePattern, 0u, 0u);
                    }
                }
                const std::string texPath = findSlotTexPath(slotName);
                const SoftwareViewportTexCacheEntry* tex = texPath.empty() ? nullptr : LoadCachedViewportTexture(texPath);
                const std::string uri = texPath.empty() ? std::string{} : ("anim2d_atlas://" + texPath);
                float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                if (tex && !sliceName.empty()) {
                    for (const auto& sl : tex->imp.slices) {
                        if (sl.name == sliceName) { u0 = sl.u0; v0 = sl.v0; u1 = sl.u1; v1 = sl.v1; break; }
                    }
                }
                const bool isClipSel = !isRootSelected && (anim2dCanvasKind_ == "clip") && (ci == actClip);
                const std::string loopStr = aero_engine::anim2d::LoopModeToString(clip.loopMode);
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dNavClip",
                    {aero::UnifiedValue{static_cast<std::int64_t>(ci)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{clip.name}}},
                     aero::UnifiedValue{frameCount},
                     aero::UnifiedValue{aero::FloatValue{clip.fps}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{loopStr}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{uri}}},
                     aero::UnifiedValue{aero::FloatValue{u0}},
                     aero::UnifiedValue{aero::FloatValue{v0}},
                     aero::UnifiedValue{aero::FloatValue{u1}},
                     aero::UnifiedValue{aero::FloatValue{v1}},
                     aero::UnifiedValue{isClipSel}});
            }

            (void)InvokeShellMethod(
                appHost_, "HostCommitAnim2dNavigator",
                {aero::UnifiedValue{aero::StringValue{std::string_view{anim2dCanvasKind_}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(activeLayerIdx)},
                 aero::UnifiedValue{static_cast<std::int64_t>(actClip)},
                 aero::UnifiedValue{static_cast<std::int64_t>(anim2dSelectedBlendSpaceStateIdx_)}});

            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetHierarchyContext",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"motion"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{docTitle}}}});
            return;
        }
    }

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
    std::string uniqueName;

    if (!inspectorLocked_ && inspectorShowingGraphNode_ && !selectedGraphNodeId_.empty() &&
        graphEditor_.HasNode(selectedGraphNodeId_)) {
        kindBadge = "GraphNode";
        objectName = selectedGraphNodeId_;
        showActiveToggle = false;
        isActive = true;
    } else if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Scene && inspectorShowingTile_ &&
               selectedEntityId_ != 0u) {
        kindBadge = "Tile";
        objectName = inspectedTileIds_.size() > 1u
            ? ("Tiles (" + std::to_string(inspectedTileIds_.size()) + ")")
            : ("Tile #" + std::to_string(inspectedTileId_));
        showActiveToggle = false;
        isActive = true;
    } else if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
        if (motionStageMode_ == MotionStageMode::StateMachine ||
            (inspectorShowingMotionState_ && motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX)) {
            const auto states = motionEditor_.GetLayerStates(motionEditor_.ActiveLayerIndex());
            const std::uint32_t selSt = motionEditor_.SelectedStateIndex();
            if (selSt < states.size()) {
                kindBadge = "MotionState";
                objectName = states[selSt].name;
            } else {
                kindBadge = "StateMachine";
                objectName = activeMotionPath_.empty()
                    ? std::string("StateMachine")
                    : ToUtf8GenericStr(activeMotionPath_.stem());
            }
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
                if (motionEditor_.IsAnim2d()) {
                    if (selIdx == 0u) kindBadge = "Sprite2D";
                    else if (hasBoundCol) kindBadge = "Hitbox";
                    else kindBadge = "Socket";
                } else {
                    if (nd.index == 0u && nd.kind == 0u) kindBadge = "Artboard";
                    else if (hasBoundCol && nd.kind == 3u) kindBadge = "Hitbox";
                    else kindBadge = "Bone";
                }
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
    } else if (ShowingSceneSettings()) {
        kindBadge = "Scene";
        objectName = schemaDoc_.GetDocumentName();
        if (objectName.empty()) objectName = ToUtf8GenericStr(activeScenePath_.stem());
        showActiveToggle = false;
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
                if (primaryNode && primaryId != schemaDoc_.SceneRootId()) {
                    uniqueName = primaryNode->uniqueName;
                } else if (!primaryNode && hasLive) {
                    const auto live = std::find_if(lastRuntimeOutlinerTree_.begin(), lastRuntimeOutlinerTree_.end(),
                        [primaryId](const auto& node) { return node.id == primaryId; });
                    if (live != lastRuntimeOutlinerTree_.end()) uniqueName = live->uniqueName;
                }
                showActiveToggle = true;
                isActive = primaryNode ? primaryNode->active : liveInspect.active;

                if (primaryNode && primaryId == schemaDoc_.SceneRootId()) {
                    kindBadge = "SceneRoot";
                    objectName = schemaDoc_.GetDocumentName();
                    if (objectName.empty()) objectName = "Scene Root";
                    showActiveToggle = false;
                } else if (primaryNode) {
                    auto hasCard = [&](std::string_view cid) {
                        return std::find(
                                   primaryNode->attachedCardIds.begin(),
                                   primaryNode->attachedCardIds.end(),
                                   cid) != primaryNode->attachedCardIds.end();
                    };
                    const bool hasUiMount = hasCard("UiDocumentMount") || hasCard("UIHost") || hasCard("WorldUI");
                    const bool hasAnim2d = hasCard("Animator2D");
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
                    if (hasAnim2d) {
                        if (!hasUiMount) {
                            kindBadge = "Animator2D";
                        }
                        std::string ap = schemaDoc_.GetPropertyValue(primaryId, "Animator2D", "ControllerPath");
                        if (drillDownPath.empty() && !ap.empty()) {
                            drillDownKind = "anim2d";
                            drillDownPath = ap;
                        }
                    }
                    if (hasMotion) {
                        if (!hasUiMount && !hasAnim2d) {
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
                    if (!hasUiMount && !hasMotion && !hasAnim2d) {
                        if (primaryNode->isPrefabInstance) {
                            kindBadge = "Prefab";
                        } else if (hasCard("CameraComponent")) {
                            kindBadge = "Camera";
                        } else if (hasCard("TilemapGrid")) {
                            kindBadge = "TilemapGrid";
                        } else if (hasCard("TilemapLayer")) {
                            kindBadge = "TilemapLayer";
                        } else if (hasCard("Tilemap2D")) {
                            kindBadge = "Tilemap";
                        } else if (hasCard("Sprite2D") || hasCard("SpriteRenderer2D")) {
                            kindBadge = "Sprite2D";
                        } else if (hasCard("Collision2D") || hasCard("Collider2D")) {
                            kindBadge = "Collision2D";
                        } else if (hasCard("Socket2D") || hasCard("SocketMount")) {
                            kindBadge = "Socket2D";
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
                            drillDownKind + "|" + drillDownPath + "|" + uniqueName;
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
    const std::string uniqueReference = uniqueName.empty() ? std::string{} : "%" + uniqueName;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetInspectorUniqueName",
        {aero::UnifiedValue{aero::StringValue{std::string_view{uniqueReference}}}});
}

void StudioWorkbenchSession::SyncInspectorToUi(bool syncTilemapPalette, bool runtimeRefreshOnly) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    if (runtimeRefreshOnly && (activeEditorMode_ != EditorContextMode::Scene || inspectorShowingAsset_ ||
        inspectorShowingTile_ || inspectorShowingGraphNode_)) return;
    if (!runtimeRefreshOnly) lastRuntimeInspectorValues_.reset();

    if (inspectorShowingAsset_ && inspectedAssetKind_ != InspectedAssetKind::None) {
        SyncAssetInspectorToUi();
        return;
    }

    if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Scene && inspectorShowingTile_ &&
        selectedEntityId_ != 0u) {
        SyncTileInspectorToUi();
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
        if (motionStageMode_ == MotionStageMode::StateMachine ||
            (inspectorShowingMotionState_ && motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX)) {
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

    PruneLockedInspectorEntities();
    const std::vector<std::uint64_t> targetIds = EffectiveInspectorEntityIds();
    const bool inRemotePieInspect =
        ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() &&
        externalRuntimeBridge_ != nullptr && outlinerRemotePieMode_;
    bridge::LiveRuntimeInspectData liveInspect{};
    const bool hasLiveInspect = inRemotePieInspect && targetIds.size() == 1u &&
        externalRuntimeBridge_->InspectLiveEntity(targetIds.front(), liveInspect);
    if (runtimeRefreshOnly) {
        if (!hasLiveInspect) return;
        if (lastRuntimeInspectorValues_) {
            const auto& last = *lastRuntimeInspectorValues_;
            if (last.entityId == liveInspect.entityId && last.name == liveInspect.name &&
                last.active == liveInspect.active && last.isRuntimeSpawned == liveInspect.isRuntimeSpawned &&
                std::equal(std::begin(last.position), std::end(last.position), std::begin(liveInspect.position)) &&
                std::equal(std::begin(last.rotationDeg), std::end(last.rotationDeg), std::begin(liveInspect.rotationDeg)) &&
                std::equal(std::begin(last.scale), std::end(last.scale), std::begin(liveInspect.scale)) &&
                last.scriptFields == liveInspect.scriptFields) return;
        }
    }
    if (hasLiveInspect) lastRuntimeInspectorValues_ = liveInspect;

    const bool isSceneRoot = ShowingSceneSettings();
    (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorTargetHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{isSceneRoot ? "Scene" : "Entity"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
         aero::UnifiedValue{true}});

    auto updateLockUi = [&](std::string_view summary) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetInspectorLockState",
            {aero::UnifiedValue{inspectorLocked_},
             aero::UnifiedValue{aero::StringValue{summary}}});
    };

    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginInspector");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorExtras");

    if (targetIds.empty() && !isSceneRoot) {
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

    std::vector<bridge::PropertyCardSchema> cards;
    if (!targetIds.empty() && !schemaDoc_.GetMultiNodePropertySchema(targetIds, cards)) {
        if (!hasLiveInspect) {
            updateLockUi(inspectorLocked_ ? "Locked (Missing)" : "");
            (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
            lastSyncedIdentityHeaderKey_.clear();
            SyncInspectorIdentityHeaderToUi();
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

    if (isSceneRoot) {
        cards.erase(std::remove_if(cards.begin(), cards.end(), [](const auto& card) {
            return card.cardId == "Transform" || card.cardId == "Entity";
        }), cards.end());

        bridge::PropertyCardSchema general{};
        general.cardId = "SceneSettings";
        general.title = "Scene Settings";
        general.category = "Scene";
        general.iconKey = "scene";
        general.removable = false;
        bridge::PropertyFieldSchema name{};
        name.path = "Name";
        name.label = "Name";
        name.kind = bridge::FieldKind::String;
        name.currentValue = schemaDoc_.GetDocumentName();
        general.fields.push_back(std::move(name));
        bridge::PropertyFieldSchema source{};
        source.path = "File";
        source.label = "Scene File";
        source.kind = bridge::FieldKind::ReadOnlyText;
        source.currentValue = RelativeProjectPath(activeScenePath_);
        general.fields.push_back(std::move(source));
        cards.insert(cards.begin(), std::move(general));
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

    const std::uint64_t primaryId = targetIds.empty() ? 0u : targetIds.front();
    const auto* primaryNode = schemaDoc_.FindTreeNode(primaryId);
    if (isSceneRoot && primaryNode) {
        for (const auto& record : schemaDoc_.Nodes()) {
            if (record.meta.nodeId != primaryId) continue;
            for (auto& card : cards) {
                const auto binding = record.scriptCardEnabled.find(card.cardId);
                if (binding == record.scriptCardEnabled.end()) continue;
                bridge::PropertyFieldSchema enabled{};
                enabled.path = "__SceneBindingEnabled";
                enabled.label = "Binding Enabled";
                enabled.kind = bridge::FieldKind::Bool;
                enabled.currentValue = binding->second ? "true" : "false";
                card.fields.insert(card.fields.begin(), std::move(enabled));
            }
            break;
        }
    }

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
        } else if (!isSceneRoot && sch.category != "Scripts") {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddBuiltInComponent",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sch.typeId}}},
                 aero::UnifiedValue{attached}});
        }
    }

    bool allTargetsLocked = !targetIds.empty();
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

    bool hasTilemapBrushesHost = false;
    bool injectedTilemapBrushesHost = false;
    std::vector<std::string> anim2dStateOpts;
    std::vector<std::string> anim2dSocketOpts;
    std::filesystem::path animatorScriptSource;
    if (!isMulti && primaryNode) {
        hasTilemapBrushesHost = NodeHasCardId(primaryNode, "TilemapLayer") ||
                                NodeHasCardId(primaryNode, "TilemapGrid") ||
                                NodeHasCardId(primaryNode, "Tilemap2D");
        if (NodeHasCardId(primaryNode, "Animator2D")) {
            const std::string ctrlPath = schemaDoc_.GetPropertyValue(primaryId, "Animator2D", "ControllerPath");
            std::vector<std::string> unusedSockets;
            LoadAnim2dStatesAndSockets(assetDb_, ctrlPath, anim2dStateOpts, unusedSockets);
            animatorScriptSource = FindAnimatorScriptSource(assetDb_, ctrlPath);
        }
        if (NodeHasCardId(primaryNode, "Socket2D") || NodeHasCardId(primaryNode, "SocketMount")) {
            std::uint64_t walkId = primaryNode->parentId;
            for (int depth = 0; walkId != 0u && depth < 16; ++depth) {
                const auto* walkNode = schemaDoc_.FindTreeNode(walkId);
                if (!walkNode) break;
                if (NodeHasCardId(walkNode, "Animator2D")) {
                    const std::string ctrlPath = schemaDoc_.GetPropertyValue(walkId, "Animator2D", "ControllerPath");
                    std::vector<std::string> unusedStates;
                    LoadAnim2dStatesAndSockets(assetDb_, ctrlPath, unusedStates, anim2dSocketOpts);
                    if (!anim2dSocketOpts.empty()) break;
                }
                walkId = walkNode->parentId;
            }
        }
    }

    for (const auto& card : cards) {
        if (hasTilemapBrushesHost && !injectedTilemapBrushesHost &&
            (card.cardId == "TilemapLayer" || card.cardId == "TilemapGrid" || card.cardId == "Tilemap2D")) {
            injectedTilemapBrushesHost = true;
            const std::string tmBrushesCard = "Tilemap Brushes";
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorCustomHost",
                {aero::UnifiedValue{aero::StringValue{std::string_view{tmBrushesCard}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"Tilemap/Brushes"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"tilemap_brushes_card"}}}});
            pushMeta(tmBrushesCard, false, "", false, false);
        }
        std::map<std::string, std::string> cardValMap;
        for (const auto& f : card.fields) {
            cardValMap[f.path] = f.currentValue;
        }

        if (!isMulti && (card.cardId == "UiDocumentMount" || card.cardId == "MotionScene" || card.cardId == "Animator2D")) {
            const std::string pillHostId =
                (card.cardId == "UiDocumentMount"
                    ? "uihost_pills:"
                    : (card.cardId == "Animator2D" ? "anim2dhost_pills:" : "motionhost_pills:")) +
                std::to_string(primaryId);
            const std::string primaryVal = card.cardId == "UiDocumentMount"
                ? (cardValMap.count("XamlPath") ? cardValMap["XamlPath"] : std::string{})
                : (card.cardId == "Animator2D"
                    ? (cardValMap.count("ControllerPath") ? cardValMap["ControllerPath"] : std::string{})
                    : (cardValMap.count("Source") ? cardValMap["Source"] : std::string{}));
            const std::string secVal = card.cardId == "UiDocumentMount"
                ? (cardValMap.count("DataContext") ? cardValMap["DataContext"] : std::string{})
                : (card.cardId == "Animator2D"
                    ? (cardValMap.count("InitialState") ? cardValMap["InitialState"] : std::string{})
                    : (cardValMap.count("StateMachine") ? cardValMap["StateMachine"] : std::string{}));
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

        if (!isMulti && (card.category == "Scripts" ||
            (card.cardId == "Animator2D" && !animatorScriptSource.empty()))) {
            const std::string_view category = card.title.empty() ? std::string_view(card.cardId)
                                                                 : std::string_view(card.title);
            AddEditScriptInspectorAction(appHost_, rootObj, category, card.cardId, "inspector_card_action",
                card.cardId, card.removable);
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
                            (IsTilemapEditingLocked() && IsTilemapCardId(card.cardId)) ||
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
                    if (!isMulti && f.kind == bridge::FieldKind::String &&
                        card.cardId == "Animator2D" &&
                        (f.path == "InitialState" || f.path == "PreviewClip") &&
                        !anim2dStateOpts.empty()) {
                        std::string optsCsv = "(Default)=0";
                        int curIdx = 0;
                        std::string curName = f.currentValue.empty() ? "(Default)" : f.currentValue;
                        for (std::size_t oi = 0u; oi < anim2dStateOpts.size(); ++oi) {
                            optsCsv += ";" + anim2dStateOpts[oi] + "=" + std::to_string(oi + 1u);
                            if (anim2dStateOpts[oi] == f.currentValue) {
                                curIdx = static_cast<int>(oi + 1u);
                                curName = anim2dStateOpts[oi];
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
                    if (!isMulti && f.kind == bridge::FieldKind::String &&
                        (card.cardId == "Socket2D" || card.cardId == "SocketMount") && f.path == "SocketName" && !anim2dSocketOpts.empty()) {
                        std::string optsCsv = "(None)=0";
                        int curIdx = 0;
                        std::string curName = f.currentValue.empty() ? "(None)" : f.currentValue;
                        for (std::size_t oi = 0u; oi < anim2dSocketOpts.size(); ++oi) {
                            optsCsv += ";" + anim2dSocketOpts[oi] + "=" + std::to_string(oi + 1u);
                            if (anim2dSocketOpts[oi] == f.currentValue) {
                                curIdx = static_cast<int>(oi + 1u);
                                curName = anim2dSocketOpts[oi];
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
    if (injectedTilemapBrushesHost) {
        (void)InvokeShellMethod(
            appHost_, "HostSetTilemapBrushesCard",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"tilemap_brushes_card"}}}});
        if (syncTilemapPalette) SyncTilemapPaletteToUi();
    }
    if (!isMulti && primaryNode &&
        (NodeHasCardId(primaryNode, "Sprite2D") ||
         NodeHasCardId(primaryNode, "SpriteRenderer2D")) &&
        !NodeHasCardId(primaryNode, "Tilemap2D") &&
        !NodeHasCardId(primaryNode, "MeshRenderer3D")) {
        const std::string spCard = NodeHasCardId(primaryNode, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
        std::string texPath = schemaDoc_.GetPropertyValue(primaryId, spCard, "TexturePath");
        std::string activeSlice = schemaDoc_.GetPropertyValue(primaryId, spCard, "SliceName");
        if (texPath.size() >= 2u && texPath.front() == '"' && texPath.back() == '"') {
            texPath = texPath.substr(1u, texPath.size() - 2u);
        }
        if (activeSlice.size() >= 2u && activeSlice.front() == '"' && activeSlice.back() == '"') {
            activeSlice = activeSlice.substr(1u, activeSlice.size() - 2u);
        }
        (void)InvokeShellMethod(appHost_, "HostSetAnim2dAtlasMultiSelect", {aero::UnifiedValue{false}});
        SyncSceneAtlasSlicerToUi(texPath, activeSlice);
    } else {
        (void)InvokeShellMethod(appHost_, "HostSetAnim2dInspectorSlicesVisible", {aero::UnifiedValue{false}});
    }
    lastSyncedIdentityHeaderKey_.clear();
    SyncInspectorIdentityHeaderToUi();
}

void StudioWorkbenchSession::SyncSceneAtlasSlicerToUi(std::string_view texPath, std::string_view activeSlice) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    activeAtlasSlicerTexPath_ = std::string(texPath);
    (void)InvokeShellMethod(appHost_, "HostClearAnim2dAtlasSlices");
    if (texPath.empty()) {
        (void)InvokeShellMethod(
            appHost_, "HostCommitAnim2dAtlasSlices",
            {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)}});
        (void)InvokeShellMethod(appHost_, "HostSetAnim2dInspectorSlicesVisible", {aero::UnifiedValue{true}});
        return;
    }
    const SoftwareViewportTexCacheEntry* tex = LoadCachedViewportTexture(std::string(texPath));
    if (!tex || !tex->img.Valid()) {
        (void)InvokeShellMethod(
            appHost_, "HostCommitAnim2dAtlasSlices",
            {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)}});
        (void)InvokeShellMethod(appHost_, "HostSetAnim2dInspectorSlicesVisible", {aero::UnifiedValue{true}});
        return;
    }
    const std::string uri = "scene_atlas://" + std::string(texPath);
    const auto texSizeKey = static_cast<std::uintmax_t>(tex->mtimeTicks);
    const int texW = static_cast<int>(tex->img.width);
    const int texH = static_cast<int>(tex->img.height);
    if (!anim2dAtlasCache_ || anim2dAtlasCache_->uri != uri ||
        anim2dAtlasCache_->fileSize != texSizeKey ||
        anim2dAtlasCache_->width != texW || anim2dAtlasCache_->height != texH) {
        std::vector<std::uint8_t> rgbaCopy = tex->img.rgba;
        if (PublishCpuRgbaTexture(appHost_, uri, tex->img.width, tex->img.height, std::move(rgbaCopy), false)) {
            anim2dAtlasCache_ = PaletteAtlas{U8Path(texPath), uri, {}, texSizeKey, texW, texH};
        }
    }
    for (const auto& sl : tex->imp.slices) {
        (void)InvokeShellMethod(
            appHost_, "HostAddAnim2dAtlasSlice",
            {aero::UnifiedValue{aero::StringValue{std::string_view{sl.name}}},
             aero::UnifiedValue{aero::FloatValue{sl.u0}},
             aero::UnifiedValue{aero::FloatValue{sl.v0}},
             aero::UnifiedValue{aero::FloatValue{sl.u1}},
             aero::UnifiedValue{aero::FloatValue{sl.v1}},
             aero::UnifiedValue{static_cast<std::int64_t>(sl.pxW)},
             aero::UnifiedValue{static_cast<std::int64_t>(sl.pxH)}});
    }
    (void)InvokeShellMethod(
        appHost_, "HostCommitAnim2dAtlasSlices",
        {aero::UnifiedValue{aero::StringValue{std::string_view{uri}}},
         aero::UnifiedValue{static_cast<std::int64_t>(texW)},
         aero::UnifiedValue{static_cast<std::int64_t>(texH)}});
    if (!activeSlice.empty()) {
        (void)InvokeShellMethod(
            appHost_, "HostSetActiveSpriteSliceName",
            {aero::UnifiedValue{aero::StringValue{activeSlice}}});
    }
    (void)InvokeShellMethod(appHost_, "HostSetAnim2dInspectorSlicesVisible", {aero::UnifiedValue{true}});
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
    std::string hdrKind = (hasBoundCollider && nd.kind == 3u) ? "<Hitbox>" : "<Bone>";
    if (nd.kind == static_cast<std::uint8_t>(aero::motion::MotionNodeKind::Shape)) hdrKind = "<Shape>";
    MotionAuthoringController::TextView editableText;
    const bool isTextNode=!motionEditor_.IsAnim2d()&&motionEditor_.GetText(selIdx,editableText);
    if(isTextNode)hdrKind="<Text>";
    std::string hdrName = nd.name;
    bool hdrLocked = !motionEditor_.IsAnim2d() && IsMotionNodeLocked(selIdx);
    if (motionEditor_.IsAnim2d()) {
        if (const auto* a2 = motionEditor_.GetAnim2DAsset()) {
            const std::uint32_t cIdx = motionEditor_.ActiveClipIndex();
            if (anim2dSelectedFocusKind_ == "actor" || anim2dCanvasKind_ == "actor") {
                hdrKind = "<Actor2D>";
                hdrName = a2->name.empty() ? std::string("Actor2D") : a2->name;
            } else if (anim2dSelectedFocusKind_ == "script") {
                hdrKind = "<Script>";
                hdrName = a2->controllerScript.empty() ? std::string("Controller Script") : U8Path(a2->controllerScript).filename().string();
            } else if (anim2dSelectedFocusKind_ == "visual_track" && cIdx < a2->clips.size() &&
                       anim2dSelectedVisualTrackIdx_ >= 0 &&
                       static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < a2->clips[cIdx].visualTracks.size()) {
                const auto& vt = a2->clips[cIdx].visualTracks[static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_)];
                hdrKind = "<Visual>";
                hdrName = "Visual · " + vt.name;
                hdrLocked = vt.locked;
            } else if (anim2dSelectedFocusKind_ == "mount" && cIdx < a2->clips.size() &&
                       anim2dSelectedMountIdx_ >= 0 &&
                       static_cast<std::size_t>(anim2dSelectedMountIdx_) < a2->clips[cIdx].mounts.size()) {
                const auto& mt = a2->clips[cIdx].mounts[static_cast<std::size_t>(anim2dSelectedMountIdx_)];
                hdrKind = std::string("<") + aero_engine::anim2d::MountKindToString(mt.kind) + ">";
                hdrName = "Mount · " + mt.name;
                hdrLocked = mt.locked;
            } else if (anim2dSelectedFocusKind_ == "audio" && cIdx < a2->clips.size() &&
                       anim2dSelectedAudioIdx_ >= 0 &&
                       static_cast<std::size_t>(anim2dSelectedAudioIdx_) < a2->clips[cIdx].audios.size()) {
                const auto& au = a2->clips[cIdx].audios[static_cast<std::size_t>(anim2dSelectedAudioIdx_)];
                hdrKind = "<Audio>";
                hdrName = "Audio · " + (au.name.empty() ? U8Path(au.audioPath).filename().string() : au.name);
                hdrLocked = au.locked;
            } else if (anim2dSelectedFocusKind_ == "window" && cIdx < a2->clips.size() &&
                       anim2dSelectedWindowIdx_ >= 0 &&
                       static_cast<std::size_t>(anim2dSelectedWindowIdx_) < a2->clips[cIdx].windows.size()) {
                const auto& w = a2->clips[cIdx].windows[static_cast<std::size_t>(anim2dSelectedWindowIdx_)];
                hdrKind = "<Window>";
                hdrName = "Window · " + w.name;
                hdrLocked = w.locked;
            } else if (anim2dSelectedFocusKind_ == "event" && cIdx < a2->clips.size() &&
                       anim2dSelectedEventIdx_ >= 0 &&
                       static_cast<std::size_t>(anim2dSelectedEventIdx_) < a2->clips[cIdx].events.size()) {
                const auto& ev = a2->clips[cIdx].events[static_cast<std::size_t>(anim2dSelectedEventIdx_)];
                hdrKind = "<Event>";
                hdrName = "Event · " + ev.name;
                hdrLocked = ev.locked;
            } else {
                hdrKind = "<Animation>";
                hdrName = (cIdx < a2->clips.size()) ? ("Animation · " + a2->clips[cIdx].name) : std::string("Animation");
            }
        }
    }

    (void)InvokeShellMethod(
        appHost_, "HostShowMotionInspector",
        {aero::UnifiedValue{false}, aero::UnifiedValue{motionEditor_.IsAnim2d()}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorTargetHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{hdrKind}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{hdrName}}},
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
        {aero::UnifiedValue{hdrLocked}, aero::UnifiedValue{aero::StringValue{std::string_view{hdrKind}}}});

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
    const bool isAnim2d = motionEditor_.IsAnim2d();
    const bool isDesignMode = (motionStageMode_ == MotionStageMode::Design);
    const bool isAnimateMode = (motionStageMode_ == MotionStageMode::Animate);
    const bool isSmMode = (motionStageMode_ == MotionStageMode::StateMachine);

    if (isAnim2d) {
        if (const auto* a2 = motionEditor_.GetAnim2DAsset()) {
            const std::uint32_t cIdx = motionEditor_.ActiveClipIndex();
            if (anim2dSelectedFocusKind_ == "script") {
                addStr("Controller Script (.rs)", "Anim2D/Actor/ControllerScript", "Script Path", a2->controllerScript);
                if (!a2->controllerScript.empty()) {
                    AddEditScriptInspectorAction(appHost_, rootObj, "Controller Script (.rs)", "Controller Script (.rs)",
                        "anim2d_open_controller_script", "", false);
                }
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddInspectorCustomHost",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"Event & Scripts"}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{"Anim2D/EventScripts"}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{"Events & Callbacks"}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{"anim2d_event_scripts"}}}});
                pushMeta("Event & Scripts", false);
            } else if (anim2dSelectedFocusKind_ == "actor" || anim2dCanvasKind_ == "actor" || isDesignMode) {
                // Root Node [Actor2D]: ALL global Actor settings live strictly here in Right Inspector!
                addStr("Actor2D Root", "Anim2D/Actor/Name", "Actor Name", a2->name);
                addStr("Actor2D Root", "Anim2D/Actor/ControllerScript", "Behavior Script (.rs)", a2->controllerScript);
                if (!a2->controllerScript.empty()) {
                    AddEditScriptInspectorAction(appHost_, rootObj, "Actor2D Root", "Actor2D Root",
                        "anim2d_open_controller_script", "", false);
                }
                addStr("Actor2D Root", "Anim2D/Actor/DefaultState", "Default State", a2->defaultState);
                addStr("Actor2D Root", "Anim2D/Actor/DefaultSlot", "Default Slot", a2->defaultSlot);
                addStr("Actor2D Root", "Anim2D/Actor/DefaultSkin", "Default Skin", a2->defaultSkin);
                addFlt("Actor2D Root", "Anim2D/Actor/PPU", "Pixels Per Unit", a2->pixelsPerUnit, 4.0f);
                addFlt("Actor2D Root", "Anim2D/Actor/DefaultFps", "Default FPS", a2->defaultFps, 1.0f);
                addBool("Actor2D Root", "Anim2D/Actor/YSort", "Y-Sort Default", a2->ySortDefault);

                addBool("BodyBox", "Anim2D/Actor/HasBodyBox", "Enable BodyBox", a2->hasBodyBox);
                if (a2->hasBodyBox) {
                    addVec2("BodyBox", "Anim2D/Actor/BodyHalfSize", "Half Size (m)", a2->bodyHalfW, a2->bodyHalfH, 0.02f);
                    addVec2("BodyBox", "Anim2D/Actor/BodyOffset", "Offset (m)", a2->bodyOffsetX, a2->bodyOffsetY, 0.02f);
                }

                for (std::size_t si = 0u; si < a2->slots.size(); ++si) {
                    const auto& sl = a2->slots[si];
                    const std::string slotCard = "Slot: " + sl.name;
                    const std::string sPref = "Anim2D/Slot/" + std::to_string(si) + "/";
                    addStr(slotCard, sPref + "Base", "Base Texture", sl.baseColorPath);
                    addStr(slotCard, sPref + "Normal", "Normal Map", sl.normalMapPath);
                    addStr(slotCard, sPref + "Emissive", "Emissive Map", sl.emissiveMapPath);
                    addBool(slotCard, sPref + "Packed", "Packed Maps", sl.packedSpriteMaps);
                    addBool(slotCard, sPref + "Lit2D", "Lit 2D", sl.lit2D);
                    addBool(slotCard, sPref + "UseMaskTint", "Team Tint", sl.useMaskTint);
                    addEnum(slotCard, sPref + "Blend", "Blend Mode", "Alpha=0;Additive=1;Multiply=2",
                            static_cast<int>(sl.blendMode), aero_engine::anim2d::BlendModeToString(sl.blendMode));
                }

                if (!a2->skins.empty()) {
                    std::string skinOpts = "Default=0";
                    int curSk = 0;
                    std::string curSkLbl = "Default";
                    for (std::size_t ki = 0u; ki < a2->skins.size(); ++ki) {
                        skinOpts += ";" + a2->skins[ki].name + "=" + std::to_string(ki + 1u);
                        if (motionEditor_.Anim2DPreviewSkin() == a2->skins[ki].name) {
                            curSk = static_cast<int>(ki + 1u);
                            curSkLbl = a2->skins[ki].name;
                        }
                    }
                    addEnum("Skins & Equips", "Anim2D/Actor/PreviewSkin", "Preview Skin", skinOpts, curSk, curSkLbl);
                }
                for (std::size_t eqi = 0u; eqi < a2->equips.size(); ++eqi) {
                    const auto& eq = a2->equips[eqi];
                    const std::string ePref = "Anim2D/Equip/" + std::to_string(eqi) + "/";
                    addStr("Skins & Equips", ePref + "Mount", "Mount #" + std::to_string(eqi), eq.mountName);
                    addStr("Skins & Equips", ePref + "Asset", "Asset #" + std::to_string(eqi), eq.assetPath);
                    addBool("Skins & Equips", ePref + "Visible", "Visible #" + std::to_string(eqi), eq.visible);
                }
            } else if (!isSmMode && cIdx < a2->clips.size()) {
                const auto& clip = a2->clips[cIdx];
                auto addTrackKeyframesCard = [&](std::string_view kind, std::uint32_t rowIdx, const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>& kfs, bool isAudio) {
                    if (kfs.empty()) {
                        addStr("Keyframes", std::string("Anim2D/TrackKfHint/") + std::string(kind), "Keyframes", "0 keyframes (click ◆ Keyframe in Timeline)", true);
                        return;
                    }
                    std::int32_t useIdx = -1;
                    if (anim2dSelectedKeyframeIdx_ >= 0 && static_cast<std::size_t>(anim2dSelectedKeyframeIdx_) < kfs.size()) {
                        useIdx = anim2dSelectedKeyframeIdx_;
                    } else {
                        const float curT = motionEditor_.CurrentTime();
                        float bestD = 99999.0f;
                        for (std::size_t ki = 0u; ki < kfs.size(); ++ki) {
                            const float d = std::fabs(kfs[ki].timeSec - curT);
                            if (d < bestD) { bestD = d; useIdx = static_cast<std::int32_t>(ki); }
                        }
                    }
                    if (useIdx < 0 || static_cast<std::size_t>(useIdx) >= kfs.size()) return;
                    const auto& kf = kfs[static_cast<std::size_t>(useIdx)];
                    const std::string kfCard = "Keyframe (" + std::to_string(useIdx + 1) + "/" + std::to_string(kfs.size()) + ")";
                    const std::string kPref = "Anim2D/TrackKf/" + std::to_string(cIdx) + "/" + std::string(kind) + "/"
                        + std::to_string(rowIdx) + "/" + std::to_string(useIdx) + "/";
                    addFlt(kfCard, kPref + "Time", "Time (s)", kf.timeSec, 0.01f);
                    addEnum(kfCard, kPref + "Interp", "Interpolation", "Linear=0;Step=1;EaseIn=2;EaseOut=3;EaseInOut=4;Bezier=5",
                            static_cast<int>(kf.interp), aero_engine::anim2d::KeyframeInterpToString(kf.interp));
                    if (isAudio) {
                        addFlt(kfCard, kPref + "Volume", "Volume", kf.volume, 0.05f);
                    } else {
                        addVec2(kfCard, kPref + "Position", "Position (m)", kf.x, kf.y, 0.02f);
                        addFlt(kfCard, kPref + "Rotation", "Rotation (deg)", kf.rotationDeg, 1.0f);
                        addVec2(kfCard, kPref + "Scale", "Scale", kf.scaleX, kf.scaleY, 0.05f);
                        if (kind == "visual") {
                            addStr(kfCard, kPref + "Slice", "Slice Override", kf.sliceName);
                        }
                    }
                };

                if (anim2dSelectedFocusKind_ == "visual_track" &&
                    anim2dSelectedVisualTrackIdx_ >= 0 &&
                    static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < clip.visualTracks.size()) {
                    const auto vi = static_cast<std::uint32_t>(anim2dSelectedVisualTrackIdx_);
                    const auto& vt = clip.visualTracks[vi];
                    const std::string vPref = "Anim2D/VisualTrack/" + std::to_string(cIdx) + "/" + std::to_string(vi) + "/";
                    addStr("Visual Track", vPref + "Name", "Track Name", vt.name);
                    addStr("Visual Track", vPref + "Slot", "Slot", vt.slotName);
                    addStr("Visual Track", vPref + "Attach", "Attach Mount", vt.attachMountName);
                    addStr("Visual Track", vPref + "Pattern", "Slice Pattern", vt.slicePattern);
                    addFlt("Visual Track", vPref + "Order", "Sort Order", static_cast<float>(vt.sortingOrderOffset), 1.0f);
                    addEnum("Visual Track", vPref + "Blend", "Blend Mode", "Alpha=0;Additive=1;Multiply=2",
                            static_cast<int>(vt.blendMode), aero_engine::anim2d::BlendModeToString(vt.blendMode));
                    addBool("Visual Track", vPref + "InheritFlipX", "Inherit FlipX", vt.inheritFlipX);
                    addBool("Visual Track", vPref + "Visible", "Visible", vt.visible);
                    addBool("Visual Track", vPref + "Locked", "Locked", vt.locked);
                    {
                        std::size_t totalCurveKeys = 0u;
                        for (const auto& ct : vt.curves) totalCurveKeys += ct.keys.size();
                        addStr("F-Curves (v4)", vPref + "CurvesSummary", "Channels",
                               std::to_string(vt.curves.size()) + " curves (" + std::to_string(totalCurveKeys) + " keys)", true);
                    }
                    if (!vt.frames.empty()) {
                        const std::uint32_t fi = motionEditor_.Anim2dFrameIndexAtTime(cIdx, motionEditor_.CurrentTime(), vi);
                        if (fi < vt.frames.size()) {
                            const auto& vf = vt.frames[fi];
                            const std::string fPref = "Anim2D/VisualFrame/" + std::to_string(cIdx) + "/" + std::to_string(vi) + "/" + std::to_string(fi) + "/";
                            addStr("Active Frame", fPref + "Index", "Frame",
                                   std::to_string(fi + 1u) + " / " + std::to_string(vt.frames.size()), true);
                            addStr("Active Frame", fPref + "Slice", "Slice", vf.sliceName);
                            addFlt("Active Frame", fPref + "Duration", "Duration (s)", vf.durationSec, 0.01f);
                            addVec2("Active Frame", fPref + "Offset", "Offset (m)", vf.x, vf.y, 0.02f);
                            addVec2("Active Frame", fPref + "Pivot", "Pivot (0..1)", vf.pivotX, vf.pivotY, 0.05f);
                            addFlt("Active Frame", fPref + "Rotation", "Rot (deg)", vf.rotationDeg, 1.0f);
                            addBool("Active Frame", fPref + "FlipX", "Flip X", vf.flipX);
                        }
                    }
                    addTrackKeyframesCard("visual", vi, vt.keyframes, false);
                } else if (anim2dSelectedFocusKind_ == "mount" &&
                           anim2dSelectedMountIdx_ >= 0 &&
                           static_cast<std::size_t>(anim2dSelectedMountIdx_) < clip.mounts.size()) {
                    const auto mi = static_cast<std::uint32_t>(anim2dSelectedMountIdx_);
                    const auto& m = clip.mounts[mi];
                    const std::string mPref = "Anim2D/Mount/" + std::to_string(cIdx) + "/" + std::to_string(mi) + "/";
                    addStr("Mount Track", mPref + "Name", "Mount Name", m.name);
                    addEnum("Mount Track", mPref + "Kind", "Mount Kind", "Hitbox=0;Hurtbox=1;Trigger=2;AnchorPoint=3",
                            static_cast<int>(m.kind), aero_engine::anim2d::MountKindToString(m.kind));
                    if (m.kind != aero_engine::anim2d::Anim2DMountKind::AnchorPoint) {
                        const char* shapeLbl = (m.shape == aero_engine::anim2d::Anim2DColliderShape::Obb)
                            ? "OBB"
                            : ((m.shape == aero_engine::anim2d::Anim2DColliderShape::Circle) ? "Circle" : "AABB");
                        addEnum("Mount Track", mPref + "Shape", "Shape", "AABB=0;OBB=1;Circle=2",
                                static_cast<int>(m.shape), shapeLbl);
                    }
                    addStr("Mount Track", mPref + "Attach", "Attach Mount", m.attachMountName);
                    addVec2("Mount Track", mPref + "Offset", "Position (m)", m.x, m.y, 0.02f);
                    addFlt("Mount Track", mPref + "Rotation", "Rotation (deg)", m.rotationDeg, 1.0f);
                    if (m.kind != aero_engine::anim2d::Anim2DMountKind::AnchorPoint) {
                        addVec2("Mount Track", mPref + "HalfSize", "Half Size (m)", m.halfW, m.halfH, 0.02f);
                    }
                    addFlt("Mount Track", mPref + "Start", "Start (s)", m.startTimeSec, 0.01f);
                    addFlt("Mount Track", mPref + "End", "End (s)", m.endTimeSec < 0.0f ? clip.cachedDurationSec : m.endTimeSec, 0.01f);
                    addBool("Mount Track", mPref + "ByDir", "By-Dir Auto Interp", m.byDir);
                    addBool("Mount Track", mPref + "InheritFlipX", "Inherit FlipX", m.inheritFlipX);
                    addBool("Mount Track", mPref + "Visible", "Visible", m.visible);
                    addBool("Mount Track", mPref + "Locked", "Locked", m.locked);
                    if (m.kind == aero_engine::anim2d::Anim2DMountKind::Hitbox) {
                        addStr("Combat Hitbox", mPref + "DamageTag", "Damage Tag", m.damageTag);
                        addFlt("Combat Hitbox", mPref + "HitGroup", "Hit Group", static_cast<float>(m.hitGroup), 1.0f);
                        addFlt("Combat Hitbox", mPref + "HitstopTicks", "Hitstop Ticks", static_cast<float>(m.hitstopTicks), 1.0f);
                        addVec2("Combat Hitbox", mPref + "Knockback", "Knockback (m/s)", m.knockbackX, m.knockbackY, 0.25f);
                    }
                    addTrackKeyframesCard("mount", mi, m.keyframes, false);
                } else if (anim2dSelectedFocusKind_ == "audio" &&
                           anim2dSelectedAudioIdx_ >= 0 &&
                           static_cast<std::size_t>(anim2dSelectedAudioIdx_) < clip.audios.size()) {
                    const auto ai = static_cast<std::uint32_t>(anim2dSelectedAudioIdx_);
                    const auto& au = clip.audios[ai];
                    const std::string aPref = "Anim2D/Audio/" + std::to_string(cIdx) + "/" + std::to_string(ai) + "/";
                    addStr("Audio Track", aPref + "Name", "Track Name", au.name);
                    addStr("Audio Track", aPref + "Path", "Audio Path", au.audioPath);
                    addFlt("Audio Track", aPref + "Time", "Start (s)", au.timeSec, 0.01f);
                    addFlt("Audio Track", aPref + "Duration", "Duration (s)", au.durationSec, 0.01f);
                    addFlt("Audio Track", aPref + "Volume", "Volume", au.volume, 0.05f);
                    addFlt("Audio Track", aPref + "Pitch", "Pitch", au.pitch, 0.05f);
                    addBool("Audio Track", aPref + "Visible", "Visible", au.visible);
                    addBool("Audio Track", aPref + "Locked", "Locked", au.locked);
                    addTrackKeyframesCard("audio", ai, au.keyframes, true);
                } else if (anim2dSelectedFocusKind_ == "window" &&
                           anim2dSelectedWindowIdx_ >= 0 &&
                           static_cast<std::size_t>(anim2dSelectedWindowIdx_) < clip.windows.size()) {
                    const auto wi = static_cast<std::uint32_t>(anim2dSelectedWindowIdx_);
                    const auto& w = clip.windows[wi];
                    const std::string wPref = "Anim2D/Window/" + std::to_string(cIdx) + "/" + std::to_string(wi) + "/";
                    addStr("Combat Window", wPref + "Name", "Window Name", w.name);
                    addEnum("Combat Window", wPref + "Kind", "Kind", "Cancel=0;Invuln=1;Armor=2;Counter=3;Custom=4",
                            static_cast<int>(w.kind), aero_engine::anim2d::WindowKindToString(w.kind));
                    addStr("Combat Window", wPref + "Tag", "Tag", w.tag);
                    addFlt("Combat Window", wPref + "Start", "Start (s)", w.startTimeSec, 0.01f);
                    addFlt("Combat Window", wPref + "End", "End (s)", w.endTimeSec < 0.0f ? clip.cachedDurationSec : w.endTimeSec, 0.01f);
                    addBool("Combat Window", wPref + "Visible", "Visible", w.visible);
                    addBool("Combat Window", wPref + "Locked", "Locked", w.locked);
                } else if (anim2dSelectedFocusKind_ == "event" &&
                           anim2dSelectedEventIdx_ >= 0 &&
                           static_cast<std::size_t>(anim2dSelectedEventIdx_) < clip.events.size()) {
                    const auto ei = static_cast<std::uint32_t>(anim2dSelectedEventIdx_);
                    const auto& ev = clip.events[ei];
                    const std::string evPref = "Anim2D/Event/" + std::to_string(cIdx) + "/" + std::to_string(ei) + "/";
                    addStr("Event Track", evPref + "Name", "Event Name", ev.name);
                    addFlt("Event Track", evPref + "Time", "Time (s)", ev.timeSec, 0.01f);
                    addStr("Event Track", evPref + "CallMethod", "Call Method", ev.callMethod);
                    addStr("Event Track", evPref + "SpawnAsset", "Spawn Asset", ev.spawnAsset);
                    addStr("Event Track", evPref + "SpawnMount", "Spawn Mount", ev.spawnMount);
                    addStr("Event Track", evPref + "StringArg", "String Arg", ev.stringArg);
                    addFlt("Event Track", evPref + "FloatArg", "Float Arg", ev.floatArg, 0.05f);
                    addBool("Event Track", evPref + "Visible", "Visible", ev.visible);
                    addBool("Event Track", evPref + "Locked", "Locked", ev.locked);
                } else {
                    // Animation (Clip) Settings + Primary Visual Track + Active Frame
                    const std::string clipCardTitle = "Animation: " + clip.name;
                    const std::string cPref = "Anim2D/Clip/" + std::to_string(cIdx) + "/";
                    addStr(clipCardTitle, cPref + "Name", "Name", clip.name);
                    addStr(clipCardTitle, cPref + "Group", "Group", clip.groupName);
                    addStr(clipCardTitle, cPref + "DefaultSlot", "Default Slot", clip.defaultSlot);
                    addEnum(clipCardTitle, cPref + "DirMode", "Direction Mode",
                            "Single=0;FlipX2Way=1;Way4=2;Way8=3;Way17FlipX=4;Way32=5",
                            static_cast<int>(clip.dirMode),
                            aero_engine::anim2d::DirectionModeToString(clip.dirMode));
                    addEnum(clipCardTitle, cPref + "LoopMode", "Loop Mode",
                            "OneShot=0;Loop=1;PingPong=2",
                            static_cast<int>(clip.loopMode),
                            aero_engine::anim2d::LoopModeToString(clip.loopMode));
                    addFlt(clipCardTitle, cPref + "Fps", "FPS", clip.fps, 1.0f);
                    addFlt(clipCardTitle, cPref + "ExplicitDuration", "Explicit Dur (s)", clip.explicitDurationSec, 0.05f);
                    addBool(clipCardTitle, cPref + "HasRootMotion", "Root Motion", clip.hasRootMotion);
                    if (clip.hasRootMotion) {
                        std::size_t rmKeys = 0u;
                        for (const auto& ct : clip.rootMotionCurves) rmKeys += ct.keys.size();
                        addStr(clipCardTitle, cPref + "RootMotionInfo", "Root Curves",
                               std::to_string(clip.rootMotionCurves.size()) + " tracks (" + std::to_string(rmKeys) + " keys)", true);
                    }

                    if (!clip.visualTracks.empty()) {
                        const auto& vt0 = clip.visualTracks[0];
                        const std::uint32_t fi = motionEditor_.Anim2dFrameIndexAtTime(cIdx, motionEditor_.CurrentTime(), 0u);
                        if (fi < vt0.frames.size()) {
                            const auto& vf = vt0.frames[fi];
                            const std::string fPref = "Anim2D/VisualFrame/" + std::to_string(cIdx) + "/0/" + std::to_string(fi) + "/";
                            addStr("Active Frame", fPref + "Index", "Frame",
                                   std::to_string(fi + 1u) + " / " + std::to_string(vt0.frames.size()), true);
                            addFlt("Active Frame", fPref + "Duration", "Duration (s)", vf.durationSec, 0.01f);
                            addStr("Active Frame", fPref + "Slice", "Slice", vf.sliceName);
                            addBool("Active Frame", fPref + "FlipX", "Flip X", vf.flipX);
                        }
                        addTrackKeyframesCard("visual", 0u, vt0.keyframes, false);
                    }

                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddInspectorCustomHost",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"Event & Scripts"}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{"Anim2D/EventScripts"}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{"Events & Callbacks"}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{"anim2d_event_scripts"}}}});
                    pushMeta("Event & Scripts", false);
                }
            }
        }
    } else {
        if (isAnimateMode) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorCustomHost",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"Clips"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"Motion/ClipsPicker"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"Clips"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"anim_clips_picker"}}}});
            pushMeta("Clips", false);
        }
        addVec2("Transform", "MotionNode/Position", "Position", nd.x, nd.y, 1.0f);
        addFlt("Transform", "MotionNode/RotationDeg", "Rotation", nd.rotationRad * kRadToDeg, 1.0f);
        addVec2("Transform", "MotionNode/Scale", "Scale", nd.scaleX, nd.scaleY, 0.05f);
        addFlt("Transform", "MotionNode/Opacity", "Opacity", nd.opacity, 0.05f);
        addBool("Transform", "MotionNode/Hidden", "Hidden", nd.hidden);
    }

    if (isTextNode && (isDesignMode || isAnimateMode)) {
        constexpr std::string_view card="Text";
        const bool ro=hdrLocked||!isDesignMode||motionInteractivePreview_;
        addStr(card,"MotionText/Content","Content",editableText.text,ro);
        addStr(card,"MotionText/FontFamily","Font family",editableText.fontFamily,ro);
        addFlt(card,"MotionText/Size","Size (px)",editableText.fontSize,1.0f);pushMeta(card,ro);
        addFlt(card,"MotionText/Weight","Weight",static_cast<float>(editableText.fontWeight),100.0f);pushMeta(card,ro);
        addFlt(card,"MotionText/Anchor","Anchor (0 start, 1 middle, 2 end)",static_cast<float>(editableText.anchor),1.0f);pushMeta(card,ro);
        addBool(card,"MotionText/Italic","Italic",editableText.italic);pushMeta(card,ro);
        if(editableText.pathAttached) {
            const bool percent=editableText.pathOffsetIsPercent;
            addFlt(card,"MotionText/PathOffset",percent?"Path offset (%)":"Path offset",
                editableText.pathStartOffset*(percent?100.0f:1.0f),1.0f);pushMeta(card,ro);
            addBool(card,"MotionText/PathReverse","Reverse path direction",editableText.pathReversed);pushMeta(card,ro);
        }
        const auto channel=[&](unsigned shift){return static_cast<float>((editableText.argb>>shift)&0xffu)/255.0f;};
        (void)appHost_.InvokeScriptMethod(rootObj,"HostAddInspectorColor",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"MotionText/Color"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Color"}}},
             aero::UnifiedValue{aero::FloatValue{channel(16u)}},aero::UnifiedValue{aero::FloatValue{channel(8u)}},
             aero::UnifiedValue{aero::FloatValue{channel(0u)}},aero::UnifiedValue{aero::FloatValue{channel(24u)}},
             aero::UnifiedValue{false},aero::UnifiedValue{false}});
        pushMeta(card,ro);
    }

    if (!isAnim2d && !isTextNode && (isDesignMode || isAnimateMode)) {
        const auto paint = motionEditor_.GetVectorAppearance(selIdx, isAnimateMode);
        const auto group = isAnimateMode ? std::string_view{"Vector Appearance (Keyframe)"}
                                         : std::string_view{"Vector Appearance"};
        const bool readOnly = hdrLocked || (isAnimateMode &&
            motionEditor_.ActiveClipIndex() >= motionEditor_.GetSummary().clipCount);
        const auto addColor = [&](std::string_view path, std::string_view label, std::uint32_t argb) {
            const auto channel = [&](unsigned shift) { return static_cast<float>((argb >> shift) & 0xffu) / 255.0f; };
            (void)appHost_.InvokeScriptMethod(rootObj, "HostAddInspectorColor",
                {aero::UnifiedValue{aero::StringValue{group}}, aero::UnifiedValue{aero::StringValue{path}},
                 aero::UnifiedValue{aero::StringValue{label}},
                 aero::UnifiedValue{aero::FloatValue{channel(16u)}}, aero::UnifiedValue{aero::FloatValue{channel(8u)}},
                 aero::UnifiedValue{aero::FloatValue{channel(0u)}}, aero::UnifiedValue{aero::FloatValue{channel(24u)}},
                 aero::UnifiedValue{false}, aero::UnifiedValue{false}});
            pushMeta(group, readOnly);
        };
        if (paint.hasFill) addColor("MotionPaint/FillColor", "Fill Color", paint.fillArgb);
        if (paint.hasStroke) {
            addColor("MotionPaint/StrokeColor", "Stroke Color", paint.strokeArgb);
            addFlt(group, "MotionPaint/StrokeWidth", "Stroke Width", paint.strokeWidth, 0.1f);
            pushMeta(group, readOnly);
        }
    }

    // Active Clip Track Spring Physics for selected node (or active track) + damped-wave curve preview
    bool hasSpringPreview = false;
    std::string springHostId;
    float springK = 0.0f;
    float springC = 0.0f;
    float springM = 1.0f;
    std::string springCsv;
    const auto clipTracks = motionEditor_.IsAnim2d()
        ? std::vector<MotionTrackView>{}
        : motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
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
    const auto inputs = (!isAnim2d || isSmMode)
        ? motionEditor_.GetInputs()
        : std::vector<MotionInputView>{};
    const std::string motionKeyBase = activeMotionPath_.empty()
        ? std::string("motion")
        : RelativeProjectPath(activeMotionPath_);
    for (const auto& in : inputs) {
        const std::string path = "MotionInput/" + std::to_string(in.index);
        if (in.kind == 3u && motionEditor_.IsAnim2d()) {
            addBool("State Machine Inputs", path, "Fire " + in.name, false);
        } else if (in.kind == 2u || (in.kind == 1u && !motionEditor_.IsAnim2d())) {
            addBool("State Machine Inputs", path, in.name, in.currentValue > 0.5f);
        } else if (in.kind == 1u) {
            addFlt("State Machine Inputs", path, in.name, in.currentValue, 1.0f);
        } else {
            addFlt("State Machine Inputs", path, in.name, in.currentValue, 0.1f);
        }
        if (!motionEditor_.IsAnim2d()) {
            const std::string bindKey = motionKeyBase + "#" + std::to_string(in.index);
            const std::string evKey = motionKeyBase + "#MotionEvent";
            const std::string curBind = motionInputBindings_.count(bindKey) ? motionInputBindings_[bindKey] : std::string{};
            const std::string curEv = motionEventBindings_.count(evKey) ? motionEventBindings_[evKey] : std::string{};
            const std::string pillHostId = "motion_input_pills:" + std::to_string(in.index);
            const std::string pillLabel = in.name + " Binding";
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddInspectorCustomHost",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"State Machine Inputs"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{pillHostId}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{pillLabel}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{pillHostId}}}});
            pushMeta("State Machine Inputs", false);
            deferredPills.push_back({pillHostId, static_cast<std::int64_t>(in.index), in.name, curBind, curEv});
        }
    }

    // Sprite Slot active frame selector (when this node owns embedded MotionSpriteFrameDef frames)
    {
        const auto spriteFrames = motionEditor_.GetSpriteFrames();
        std::string slotOpts;
        int curFrameIdx = -1;
        std::string curFrameLabel = "<None>";
        std::uint32_t evalAttach = MOTION_EDITOR_INVALID_INDEX;
        const float curT = motionEditor_.CurrentTime();
        for (const auto& tr : motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex())) {
            if (tr.targetNodeIndex == selIdx &&
                tr.propTarget == static_cast<std::uint16_t>(aero::motion::MotionPropTarget::SlotAttachment)) {
                const auto kfs = motionEditor_.GetTrackKeyframes(tr.globalIndex);
                for (const auto& kf : kfs) {
                    if (kf.timeSec <= curT + 1e-4f) {
                        evalAttach = static_cast<std::uint32_t>(std::max<long>(0L, std::lround(kf.scalarValue)));
                    }
                }
                break;
            }
        }
        for (const auto& sf : spriteFrames) {
            if (sf.ownerNodeIndex != selIdx) continue;
            if (!slotOpts.empty()) slotOpts.push_back(';');
            const std::string lbl = sf.sliceName.empty() ? ("Frame_" + std::to_string(sf.index)) : sf.sliceName;
            slotOpts += lbl + "=" + std::to_string(sf.index);
            if (curFrameIdx < 0 || sf.index == evalAttach) {
                curFrameIdx = static_cast<int>(sf.index);
                curFrameLabel = lbl;
            }
        }
        if (!slotOpts.empty()) {
            addEnum("Sprite Slot", "MotionSlot/ActiveFrame", "Active Frame", slotOpts, curFrameIdx, curFrameLabel);
        }
    }

    // Colliders bound to this node (non-Anim2D; Anim2D renders contextual collider card above)
    if (!isAnim2d) {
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
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
    if (isAnimateMode) {
        (void)InvokeShellMethod(appHost_, "HostSyncInspectorClipsPicker");
        if (isAnim2d) {
            SyncAnim2dEventScriptsToUi();
        }
    }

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
    const bool hasSelState = (selSt < states.size());
    if (!hasSelState && motionStageMode_ != MotionStageMode::StateMachine) {
        inspectorShowingMotionState_ = false;
        SyncMotionNodeInspectorToUi();
        return;
    }

    const std::string hdrKind = hasSelState ? "MotionState" : "StateMachine";
    const std::string hdrName = hasSelState
        ? states[selSt].name
        : (activeMotionPath_.empty() ? std::string("StateMachine") : ToUtf8GenericStr(activeMotionPath_.stem()));

    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginInspector");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorExtras");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
    if (motionEditor_.IsAnim2d()) {
        if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && layerIdx < a2->layers.size()) {
            const auto& lay = a2->layers[layerIdx];
            auto addRoStr = [&](std::string_view card, std::string_view path, std::string_view lbl, std::string_view val) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddInspectorString",
                    {aero::UnifiedValue{aero::StringValue{card}},
                     aero::UnifiedValue{aero::StringValue{path}},
                     aero::UnifiedValue{aero::StringValue{lbl}},
                     aero::UnifiedValue{aero::StringValue{val}},
                     aero::UnifiedValue{false}});
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetLastInspectorItemMeta",
                    {aero::UnifiedValue{aero::StringValue{card}},
                     aero::UnifiedValue{false},
                     aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                     aero::UnifiedValue{false},
                     aero::UnifiedValue{true}});
            };
            std::string maskCsv;
            for (std::size_t mi = 0u; mi < lay.trackMask.size(); ++mi) {
                if (mi > 0u) maskCsv += ", ";
                maskCsv += lay.trackMask[mi];
            }
            addRoStr("Layer (v4)", "Anim2D/SmLayer/Name", "Layer", lay.name);
            addRoStr("Layer (v4)", "Anim2D/SmLayer/Blend", "Blend / Weight",
                     std::string(lay.blendMode == aero_engine::anim2d::Anim2DLayerBlendMode::Additive ? "Additive" : "Override")
                         + " · " + std::to_string(lay.defaultWeight).substr(0, 4));
            if (!maskCsv.empty()) {
                addRoStr("Layer (v4)", "Anim2D/SmLayer/Mask", "Track Mask", maskCsv);
            }
            if (hasSelState && selSt < lay.states.size()) {
                const auto& st = lay.states[selSt];
                const char* kindLbl = (st.kind == aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D)
                    ? "BlendSpace2D"
                    : (st.kind == aero_engine::anim2d::Anim2DSmStateKind::BlendSpace1D
                        ? "BlendSpace1D"
                        : (st.kind == aero_engine::anim2d::Anim2DSmStateKind::SubStateMachine ? "SubStateMachine" : "Clip"));
                addRoStr("State (v4)", "Anim2D/SmState/Kind", "Kind", kindLbl);
                addRoStr("State (v4)", "Anim2D/SmState/Speed", "Speed",
                         std::to_string(st.speedMultiplier).substr(0, 4)
                             + (st.speedParamName.empty() ? "" : (" * " + st.speedParamName)));
                if (!st.parentSubSmName.empty()) {
                    addRoStr("State (v4)", "Anim2D/SmState/Parent", "Parent SubSM", st.parentSubSmName);
                }
                std::size_t outCount = 0u;
                for (const auto& tr : lay.transitions) {
                    if (tr.fromState == st.name || tr.fromState == "*") {
                        ++outCount;
                    }
                }
                addRoStr("State (v4)", "Anim2D/SmState/Transitions", "Outgoing",
                         std::to_string(outCount) + " transitions");
            }
        }
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorTargetHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{hdrKind}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{hdrName}}},
         aero::UnifiedValue{false}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetPrefabActionBar",
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}, aero::UnifiedValue{static_cast<std::int64_t>(0)}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorLockState",
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{hasSelState ? "Motion State" : "State Machine"}}}});
    (void)InvokeShellMethod(
        appHost_, "HostShowMotionInspector",
        {aero::UnifiedValue{true}, aero::UnifiedValue{false}});
    lastSyncedIdentityHeaderKey_.clear();
    SyncInspectorIdentityHeaderToUi();
}

bool StudioWorkbenchSession::ResolveActiveTilesetImport(
    std::string& outRelPath,
    std::filesystem::path& outImportPath,
    TextureImportSettings& outSettings,
    int& outCols,
    int& outRows,
    int& outTexW,
    int& outTexH,
    std::string& outTilesetUri) const {
    outRelPath.clear();
    outImportPath.clear();
    outSettings = TextureImportSettings{};
    outCols = 4;
    outRows = 4;
    outTexW = 0;
    outTexH = 0;
    outTilesetUri.clear();
    std::uint64_t seedId = selectedEntityId_;
    std::uint64_t resolvedId = seedId != 0u ? ResolveTilemapPaintTargetId(schemaDoc_, seedId) : 0u;
    std::uint64_t effId = resolvedId != 0u ? resolvedId : seedId;
    TilemapDocInfo info = effId != 0u ? ReadTilemapDocInfo(schemaDoc_, effId) : TilemapDocInfo{};
    if (!info.present && seedId != 0u) {
        info = ReadTilemapDocInfo(schemaDoc_, seedId);
    }
    if (!info.present) {
        seedId = FindPrimaryTilemapEntityId(schemaDoc_);
        if (seedId == 0u) return false;
        resolvedId = ResolveTilemapPaintTargetId(schemaDoc_, seedId);
        effId = resolvedId != 0u ? resolvedId : seedId;
        info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present) info = ReadTilemapDocInfo(schemaDoc_, seedId);
    }
    if (!info.present) return false;

    outRelPath = info.tilesetPath;
    outCols = std::clamp(info.tilesetCols, 1, 128);
    outRows = std::clamp(info.tilesetRows, 1, 128);
    if (outRelPath.empty()) return true;

    std::filesystem::path absTexPath;
    std::string normRel = outRelPath;
    if (const auto* rec = assetDb_.FindByRelativePath(outRelPath)) {
        absTexPath = rec->absolutePath;
        normRel = rec->relativePath;
        outRelPath = normRel;
    } else if (!assetDb_.ProjectRoot().empty()) {
        absTexPath = assetDb_.ProjectRoot() / U8Path(outRelPath);
    }
    if (absTexPath.empty()) return false;

    outImportPath = absTexPath;
    outImportPath += ".import";
    if (!SpriteSheetSlicer::LoadTextureImportSidecar(outImportPath, outSettings, nullptr)) {
        outSettings = TextureImportSettings{};
        outSettings.importer = "texture2d";
        outSettings.pixelsPerUnit = 64.0f;
    }
    if (outSettings.gridCols > 0 && outSettings.gridRows > 0 && info.tilesetCols <= 4 && info.tilesetRows <= 4) {
        outCols = std::clamp(outSettings.gridCols, 1, 128);
        outRows = std::clamp(outSettings.gridRows, 1, 128);
    }
    outTexW = outSettings.texW;
    outTexH = outSettings.texH;
    std::error_code ec;
    if ((outTexW <= 0 || outTexH <= 0) && std::filesystem::exists(absTexPath, ec)) {
        bridge::StudioImageData img{};
        if (bridge::StudioImageLoader::LoadRgbaFromFile(absTexPath, img, nullptr) && img.Valid()) {
            outTexW = static_cast<int>(img.width);
            outTexH = static_cast<int>(img.height);
        }
    }
    outTilesetUri = "tileset://" + normRel;
    return true;
}

bool StudioWorkbenchSession::ResolveActiveTileSetDocument(
    TileSetDocument& outDoc,
    std::filesystem::path& outAbsTileSetPath,
    std::string& outRelTileSetPath) const {
    outDoc = TileSetDocument{};
    outAbsTileSetPath.clear();
    outRelTileSetPath.clear();

    if (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::TileSet && !activeTileSetFilePath_.empty()) {
        outAbsTileSetPath = activeTileSetFilePath_;
        outRelTileSetPath = activeTileSetRelPath_.empty() ? inspectedAssetPath_ : activeTileSetRelPath_;
        if (outDoc.LoadFromFile(outAbsTileSetPath, nullptr)) {
            return true;
        }
        outDoc = activeTileSetDoc_;
        return true;
    }

    std::uint64_t seedId = selectedEntityId_;
    std::uint64_t resolvedId = seedId != 0u ? ResolveTilemapPaintTargetId(schemaDoc_, seedId) : 0u;
    std::uint64_t effId = resolvedId != 0u ? resolvedId : seedId;
    TilemapDocInfo info = effId != 0u ? ReadTilemapDocInfo(schemaDoc_, effId) : TilemapDocInfo{};
    if (!info.present && seedId != 0u) info = ReadTilemapDocInfo(schemaDoc_, seedId);
    if (!info.present) {
        seedId = FindPrimaryTilemapEntityId(schemaDoc_);
        if (seedId == 0u) return false;
        resolvedId = ResolveTilemapPaintTargetId(schemaDoc_, seedId);
        effId = resolvedId != 0u ? resolvedId : seedId;
        info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present) info = ReadTilemapDocInfo(schemaDoc_, seedId);
    }
    if (!info.present) return false;

    const std::string& candidateRel = !info.tileSetPath.empty() ? info.tileSetPath : info.tilesetPath;
    if (candidateRel.size() <= 9u || candidateRel.rfind(".atileset") != candidateRel.size() - 9u) {
        return false;
    }
    outRelTileSetPath = candidateRel;
    if (const auto* rec = assetDb_.FindByRelativePath(candidateRel)) {
        outAbsTileSetPath = rec->absolutePath;
        outRelTileSetPath = rec->relativePath;
    } else if (!assetDb_.ProjectRoot().empty()) {
        outAbsTileSetPath = assetDb_.ProjectRoot() / U8Path(candidateRel);
    }
    if (outAbsTileSetPath.empty()) return false;
    return outDoc.LoadFromFile(outAbsTileSetPath, nullptr);
}

bool StudioWorkbenchSession::MutateInspectedTilesMetadata(
    std::string_view propName,
    const EditorCommandPayload& payload) {
    if (IsTilemapEditingLocked()) return false;
    const bool inspectingStandaloneAsset = (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::TileSet);
    if (!inspectingStandaloneAsset && selectedEntityId_ == 0u) return false;

    std::vector<int> targetTiles = inspectedTileIds_;
    if (targetTiles.empty() && inspectedTileId_ > 0) {
        targetTiles.push_back(inspectedTileId_);
    }
    if (targetTiles.empty()) targetTiles.push_back(1);

    const float fv = payload.floatVal;
    const bool bv = payload.GetExtraBool("hasBoolVal", false)
        ? payload.boolVal
        : (payload.boolVal || fv > 0.5f);

    // First-class .atileset TileSet asset path (preferred!)
    {
        TileSetDocument tsDoc{};
        std::filesystem::path tsAbsPath;
        std::string tsRelPath;
        if (ResolveActiveTileSetDocument(tsDoc, tsAbsPath, tsRelPath)) {
            const std::string beforeText = ReadFileUtf8(tsAbsPath);
            const int primaryTileId = targetTiles.front();
            const int prefSrc = tilemapActiveSourceId_;

            auto parseFloatsCsv = [](std::string_view csv) {
                std::vector<float> pts;
                std::size_t pos = 0u;
                while (pos <= csv.size()) {
                    const std::size_t sep = csv.find_first_of(",; ", pos);
                    const std::string_view tok = (sep == std::string_view::npos) ? csv.substr(pos) : csv.substr(pos, sep - pos);
                    if (!tok.empty()) {
                        char* ep = nullptr;
                        const float v = std::strtof(std::string(tok).c_str(), &ep);
                        if (ep != nullptr && std::isfinite(v)) pts.push_back(v);
                    }
                    if (sep == std::string_view::npos) break;
                    pos = sep + 1u;
                }
                return pts;
            };
            auto parseIntsCsv = [](std::string_view csv) {
                std::vector<int> vals;
                std::size_t pos = 0u;
                while (pos <= csv.size()) {
                    const std::size_t sep = csv.find_first_of(",; ", pos);
                    const std::string_view tok = (sep == std::string_view::npos) ? csv.substr(pos) : csv.substr(pos, sep - pos);
                    if (!tok.empty()) vals.push_back(std::atoi(std::string(tok).c_str()));
                    if (sep == std::string_view::npos) break;
                    pos = sep + 1u;
                }
                return vals;
            };

            if (propName.rfind("Source/", 0) == 0) {
                const std::string_view sub = propName.substr(7u);
                if (tsDoc.sources.empty()) {
                    TileSetSource s{};
                    s.id = 0;
                    tsDoc.sources.push_back(s);
                }
                TileSetSource* src = tsDoc.FindSourceMutable(tilemapActiveSourceId_);
                if (!src) src = &tsDoc.sources.front();
                if (sub == "Path") src->path = payload.textPayload;
                else if (sub == "GridColsRows") {
                    src->cols = std::clamp(static_cast<int>(std::lround(fv)), 1, 128);
                    src->rows = std::clamp(static_cast<int>(std::lround(payload.GetExtraDouble("valY", src->rows))), 1, 128);
                } else if (sub == "TilePxWH") {
                    src->tileW = std::clamp(static_cast<int>(std::lround(fv)), 1, 1024);
                    src->tileH = std::clamp(static_cast<int>(std::lround(payload.GetExtraDouble("valY", src->tileH))), 1, 1024);
                    tsDoc.tilePxW = src->tileW;
                    tsDoc.tilePxH = src->tileH;
                } else if (sub == "MarginSpacing") {
                    src->margin = std::clamp(static_cast<int>(std::lround(fv)), 0, 256);
                    src->spacing = std::clamp(static_cast<int>(std::lround(payload.GetExtraDouble("valY", src->spacing))), 0, 256);
                } else if (sub == "NearestFilter") {
                    src->nearestFilter = bv;
                } else if (sub == "ActiveId") {
                    tilemapActiveSourceId_ = std::max(0, static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))));
                    SyncInspectorToUi();
                    SyncTilemapPaletteToUi();
                    return true;
                }
            } else if (propName == "TerrainSetMode" || propName == "TerrainName" || propName == "CliffTileId" || propName == "RampTileId") {
                const TileSetTileDef* refTd = tsDoc.FindTile(primaryTileId);
                const int targetTsetId = (refTd && refTd->terrainSetId > 0) ? refTd->terrainSetId : std::max(1, tilemapActiveTerrainSetId_);
                TileSetTerrainSet* tset = tsDoc.FindTerrainSetMutable(targetTsetId);
                if (!tset) {
                    TileSetTerrainSet nts{};
                    nts.id = targetTsetId;
                    nts.name = "TerrainSet" + std::to_string(targetTsetId);
                    tsDoc.terrainSets.push_back(std::move(nts));
                    tset = &tsDoc.terrainSets.back();
                }
                if (propName == "TerrainSetMode") {
                    const int m = std::clamp(static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))), 0, 4);
                    tset->mode = static_cast<TileSetTerrainMode>(m);
                } else {
                    const int targetTid = (refTd && refTd->terrainId >= 0) ? refTd->terrainId : std::max(0, tilemapActiveTerrainId_);
                    TileSetTerrainEntry* te = tset->FindTerrainMutable(targetTid);
                    if (!te) {
                        TileSetTerrainEntry nte{};
                        nte.id = targetTid;
                        nte.baseTileId = primaryTileId;
                        tset->terrains.push_back(std::move(nte));
                        te = &tset->terrains.back();
                    }
                    if (propName == "TerrainName") te->name = payload.textPayload;
                    else if (propName == "CliffTileId") te->cliffTileId = std::max(0, static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))));
                    else if (propName == "RampTileId") te->rampTileId = std::max(0, static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))));
                }
            } else if (propName == "AnimFps" || propName == "AnimFrames" || propName == "AnimSourceId") {
                TileSetAnimDef* anim = tsDoc.FindAnimationMutable(primaryTileId);
                if (!anim) {
                    TileSetAnimDef na{};
                    na.tileId = primaryTileId;
                    na.sourceId = std::max(0, prefSrc);
                    na.fps = 6.0f;
                    na.frames = {primaryTileId};
                    tsDoc.animations.push_back(std::move(na));
                    anim = &tsDoc.animations.back();
                }
                if (propName == "AnimFps") anim->fps = std::clamp(fv, 0.1f, 60.0f);
                else if (propName == "AnimSourceId") anim->sourceId = std::max(0, static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))));
                else if (propName == "AnimFrames") {
                    const auto fids = parseIntsCsv(payload.textPayload);
                    if (!fids.empty()) anim->frames = fids;
                }
            } else if (propName == "DoodadId" || propName == "DoodadName" || propName == "DoodadPrefab" ||
                       propName == "DoodadFootprint" || propName == "DoodadWeight" ||
                       propName == "DoodadRequiresWalkable" || propName == "DoodadBlocksBuild") {
                const int targetDoodadId = tilemapActiveDoodadId_ > 0 ? tilemapActiveDoodadId_ : 1000;
                if (propName == "DoodadId") {
                    tilemapActiveDoodadId_ = std::max(1, static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))));
                    if (!tsDoc.FindDoodad(tilemapActiveDoodadId_)) {
                        TileSetDoodadDef nd{};
                        nd.id = tilemapActiveDoodadId_;
                        nd.iconTileId = primaryTileId;
                        nd.iconSourceId = std::max(0, prefSrc);
                        tsDoc.doodads.push_back(std::move(nd));
                    }
                } else {
                    TileSetDoodadDef* dd = tsDoc.FindDoodadMutable(targetDoodadId);
                    if (!dd) {
                        TileSetDoodadDef nd{};
                        nd.id = targetDoodadId;
                        nd.iconTileId = primaryTileId;
                        nd.iconSourceId = std::max(0, prefSrc);
                        tsDoc.doodads.push_back(std::move(nd));
                        dd = &tsDoc.doodads.back();
                        tilemapActiveDoodadId_ = targetDoodadId;
                    }
                    if (propName == "DoodadName") dd->name = payload.textPayload;
                    else if (propName == "DoodadPrefab") dd->prefabPath = payload.textPayload;
                    else if (propName == "DoodadFootprint") {
                        dd->footprintW = std::clamp(static_cast<int>(std::lround(fv)), 1, 32);
                        dd->footprintH = std::clamp(static_cast<int>(std::lround(payload.GetExtraDouble("valY", dd->footprintH))), 1, 32);
                    } else if (propName == "DoodadWeight") dd->weight = std::clamp(fv, 0.01f, 100.0f);
                    else if (propName == "DoodadRequiresWalkable") dd->requiresWalkable = bv;
                    else if (propName == "DoodadBlocksBuild") dd->blocksBuild = bv;
                }
            } else {
                for (const int tid : targetTiles) {
                    if (tid <= 0) continue;
                    TileSetTileDef& td = tsDoc.EnsureTile(tid, prefSrc);
                    if (propName == "CollisionShape") {
                        int ck = static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv))));
                        if (!payload.textPayload.empty()) {
                            const std::string low = ToLowerTag(payload.textPayload);
                            if (low == "none") ck = 1;
                            else if (low == "fullrect" || low == "full") ck = 2;
                            else if (low == "customrect" || low == "custom" || low == "box") ck = 3;
                            else if (low == "slopeleft" || low == "slope_l") ck = 4;
                            else if (low == "sloperight" || low == "slope_r") ck = 5;
                            else if (low == "polygon" || low == "poly") ck = 6;
                            else if (low == "inherit") ck = 0;
                        }
                        td.collisionKind = static_cast<TileSetCollisionKind>(std::clamp(ck, 0, 6));
                        if (td.collisionKind == TileSetCollisionKind::None) td.oneWay = false;
                        else if (td.collisionKind == TileSetCollisionKind::Polygon && td.colPolygon.size() < 6u) {
                            td.colPolygon = {0.125f, 0.125f, 0.875f, 0.125f, 0.875f, 0.875f, 0.125f, 0.875f};
                        }
                    } else if (propName == "Polygon") {
                        auto pts = parseFloatsCsv(payload.textPayload);
                        for (float& p : pts) p = std::clamp(p, 0.0f, 1.0f);
                        if ((pts.size() % 2u) != 0u) pts.pop_back();
                        if (pts.size() >= 6u) {
                            td.collisionKind = TileSetCollisionKind::Polygon;
                            td.colPolygon = std::move(pts);
                        }
                    } else if (propName == "Box") {
                        const float bx = std::clamp(static_cast<float>(payload.GetExtraDouble("colBoxX", td.colBox[0])), 0.0f, 0.95f);
                        const float by = std::clamp(static_cast<float>(payload.GetExtraDouble("colBoxY", td.colBox[1])), 0.0f, 0.95f);
                        td.collisionKind = TileSetCollisionKind::CustomRect;
                        td.colBox[0] = bx;
                        td.colBox[1] = by;
                        td.colBox[2] = std::clamp(static_cast<float>(payload.GetExtraDouble("colBoxW", td.colBox[2])), 0.05f, 1.0f - bx);
                        td.colBox[3] = std::clamp(static_cast<float>(payload.GetExtraDouble("colBoxH", td.colBox[3])), 0.05f, 1.0f - by);
                    } else if (propName == "BoxOffset") {
                        td.collisionKind = TileSetCollisionKind::CustomRect;
                        td.colBox[0] = std::clamp(fv, 0.0f, 0.95f);
                        td.colBox[1] = std::clamp(static_cast<float>(payload.GetExtraDouble("valY", td.colBox[1])), 0.0f, 0.95f);
                        td.colBox[2] = std::clamp(td.colBox[2], 0.05f, 1.0f - td.colBox[0]);
                        td.colBox[3] = std::clamp(td.colBox[3], 0.05f, 1.0f - td.colBox[1]);
                    } else if (propName == "BoxSize") {
                        td.collisionKind = TileSetCollisionKind::CustomRect;
                        td.colBox[2] = std::clamp(fv, 0.05f, 1.0f - td.colBox[0]);
                        td.colBox[3] = std::clamp(static_cast<float>(payload.GetExtraDouble("valY", td.colBox[3])), 0.05f, 1.0f - td.colBox[1]);
                    } else if (propName == "OneWay") td.oneWay = bv;
                    else if (propName == "CollisionLayer") td.collisionLayer = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))));
                    else if (propName == "Walkable") td.walkable = bv;
                    else if (propName == "Buildable") td.buildable = bv;
                    else if (propName == "BlocksVision") td.blocksVision = bv;
                    else if (propName == "Hazard") td.hazard = bv;
                    else if (propName == "Liquid") td.liquid = bv;
                    else if (propName == "Ramp") td.ramp = bv;
                    else if (propName == "MoveCost") td.moveCost = std::clamp(fv, 0.0f, 999.0f);
                    else if (propName == "Elevation") td.elevation = std::clamp(static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))), -64, 64);
                    else if (propName == "YOffset") td.yOffset = std::clamp(fv, -8.0f, 8.0f);
                    else if (propName == "Weight") td.weight = std::clamp(fv, 0.01f, 100.0f);
                    else if (propName == "TerrainTag") td.terrainTag = payload.textPayload;
                    else if (propName == "Name") td.name = payload.textPayload;
                    else if (propName == "TerrainSet") td.terrainSetId = std::clamp(static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))), 0, 255);
                    else if (propName == "TerrainId") td.terrainId = std::clamp(static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))), -1, 255);
                    else if (propName == "AutoTileBits") td.bitmask = static_cast<std::uint16_t>(std::clamp(static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))), 0, 65535));
                    else if (propName == "PeeringCsv") {
                        const auto pv = parseIntsCsv(payload.textPayload);
                        for (std::size_t pi = 0u; pi < 9u && pi < pv.size(); ++pi) td.peering[pi] = pv[pi];
                    } else if (propName == "AddRule") {
                        TileSetRuleEntry r{};
                        r.id = static_cast<int>(tsDoc.rules.size()) + 1;
                        r.terrainSetId = td.terrainSetId > 0 ? td.terrainSetId : std::max(1, tilemapActiveTerrainSetId_);
                        r.terrainId = td.terrainId >= 0 ? td.terrainId : std::max(0, tilemapActiveTerrainId_);
                        r.outputTileId = tid;
                        r.priority = 10;
                        r.allowFlipH = tilemapPlaceFlipH_;
                        r.allowFlipV = tilemapPlaceFlipV_;
                        r.allowRotate90 = true;
                        const auto mv = parseIntsCsv(payload.textPayload);
                        for (std::size_t mi = 0u; mi < 9u && mi < mv.size(); ++mi) {
                            r.match3x3[mi] = static_cast<std::int8_t>(std::clamp(mv[mi], -1, 1));
                        }
                        tsDoc.rules.push_back(std::move(r));
                    } else if (propName == "CustomData") {
                        const auto eq = payload.textPayload.find('=');
                        if (eq != std::string::npos && eq > 0u) {
                            const std::string ck = payload.textPayload.substr(0u, eq);
                            const std::string cv = payload.textPayload.substr(eq + 1u);
                            bool replaced = false;
                            for (auto& kv : td.customData) {
                                if (kv.first == ck) { kv.second = cv; replaced = true; break; }
                            }
                            if (!replaced) td.customData.emplace_back(ck, cv);
                        }
                    } else if (propName == "Preset") {
                        const std::string p = ToLowerTag(payload.textPayload);
                        if (p == "ground" || p == "walkableground") {
                            td.collisionKind = TileSetCollisionKind::None;
                            td.oneWay = false; td.walkable = true; td.buildable = true; td.blocksVision = false;
                            td.hazard = false; td.liquid = false; td.ramp = false; td.moveCost = 1.0f; td.terrainTag = "Ground";
                        } else if (p == "cliff" || p == "blockedcliff") {
                            td.collisionKind = TileSetCollisionKind::FullRect;
                            td.oneWay = false; td.walkable = false; td.buildable = false; td.blocksVision = true;
                            td.hazard = false; td.liquid = false; td.ramp = false; td.moveCost = 0.0f; td.terrainTag = "Cliff";
                        } else if (p == "ramp" || p == "clifframp") {
                            td.collisionKind = TileSetCollisionKind::None;
                            td.oneWay = false; td.walkable = true; td.buildable = false; td.blocksVision = false;
                            td.hazard = false; td.liquid = false; td.ramp = true; td.moveCost = 1.25f; td.terrainTag = "Ramp";
                        } else if (p == "platform" || p == "onewayplatform") {
                            td.collisionKind = TileSetCollisionKind::FullRect;
                            td.oneWay = true; td.walkable = true; td.buildable = false; td.blocksVision = false;
                            td.hazard = false; td.liquid = false; td.ramp = false; td.moveCost = 1.0f; td.terrainTag = "Platform";
                        } else if (p == "hazard" || p == "lava") {
                            td.collisionKind = TileSetCollisionKind::None;
                            td.oneWay = false; td.walkable = false; td.buildable = false; td.blocksVision = false;
                            td.hazard = true; td.liquid = true; td.ramp = false; td.moveCost = 4.0f; td.terrainTag = "Hazard";
                        } else if (p == "reset" || p == "resetdefault") {
                            const int oldSrc = td.sourceId, oldCol = td.atlasCol, oldRow = td.atlasRow;
                            td = TileSetTileDef{};
                            td.id = tid; td.sourceId = oldSrc; td.atlasCol = oldCol; td.atlasRow = oldRow;
                        }
                    }
                }
            }

            const std::string afterText = tsDoc.SerializeToText();
            if (afterText == beforeText) {
                SyncInspectorToUi();
                return true;
            }
            const std::string cmdLabel = targetTiles.size() > 1u
                ? ("Edit " + std::to_string(targetTiles.size()) + " TileSet Tiles")
                : ("Edit TileSet Tile #" + std::to_string(primaryTileId));
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    cmdLabel,
                    beforeText,
                    afterText,
                    [tsAbsPath](const std::string& txt) {
                        std::error_code ec;
                        if (tsAbsPath.has_parent_path()) std::filesystem::create_directories(tsAbsPath.parent_path(), ec);
                        std::ofstream ofs(tsAbsPath, std::ios::binary | std::ios::trunc);
                        if (ofs) ofs.write(txt.data(), static_cast<std::streamsize>(txt.size()));
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
            if (inspectingStandaloneAsset) activeTileSetDoc_ = tsDoc;
            if (!inspectingStandaloneAsset && selectedEntityId_ != 0u) {
                ReevaluateDerivedTilemapLayers(selectedEntityId_);
            }
            SyncInspectorToUi();
            SyncTilemapPaletteToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
    }

    if (selectedEntityId_ == 0u) return false;
    std::string relPath;
    std::filesystem::path importPath;
    TextureImportSettings settings{};
    int cols = 4, rows = 4, texW = 0, texH = 0;
    std::string tilesetUri;
    if (!ResolveActiveTilesetImport(relPath, importPath, settings, cols, rows, texW, texH, tilesetUri) ||
        importPath.empty()) {
        AppendConsoleLog(ConsoleSeverity::Warn, "Tilemap", "Assign a tileset texture before editing tile metadata");
        return false;
    }

    if (settings.texW <= 0 && texW > 0) settings.texW = texW;
    if (settings.texH <= 0 && texH > 0) settings.texH = texH;
    if (settings.gridCols <= 0) settings.gridCols = cols;
    if (settings.gridRows <= 0) settings.gridRows = rows;
    if (settings.guid.empty()) {
        if (const auto* rec = assetDb_.FindByRelativePath(relPath)) {
            settings.guid = rec->guid.toString();
        }
    }

    if (targetTiles.empty()) return false;

    std::string beforeText;
    bool existedBefore = false;
    {
        std::error_code ec;
        if (std::filesystem::exists(importPath, ec)) {
            existedBefore = true;
            beforeText = ReadFileUtf8(importPath);
        }
    }

    for (const int tid : targetTiles) {
        if (tid <= 0) continue;
        TileMetadataEntry& tm = settings.GetOrCreateTile(tid);
        tm.tileId = tid;
        if (propName == "CollisionShape") {
            int ck = static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv))));
            if (!payload.textPayload.empty()) {
                const std::string low = ToLowerTag(payload.textPayload);
                if (low == "none") ck = 1;
                else if (low == "fullrect" || low == "full") ck = 2;
                else if (low == "customrect" || low == "custom" || low == "box") ck = 3;
                else if (low == "slopeleft" || low == "slope_l") ck = 4;
                else if (low == "sloperight" || low == "slope_r") ck = 5;
                else if (low == "polygon" || low == "poly") ck = 6;
                else if (low == "inherit") ck = 0;
            }
            tm.collisionShape = static_cast<TileCollisionShapeKind>(std::clamp(ck, 0, 6));
            if (tm.collisionShape == TileCollisionShapeKind::None) {
                tm.oneWay = false;
            } else if (tm.collisionShape == TileCollisionShapeKind::Polygon && tm.colPolygon.size() < 6u) {
                tm.colPolygon = {0.125f, 0.125f, 0.875f, 0.125f, 0.875f, 0.875f, 0.125f, 0.875f};
            }
        } else if (propName == "Polygon") {
            std::vector<float> pts;
            std::size_t pos = 0u;
            while (pos <= payload.textPayload.size()) {
                const std::size_t sep = payload.textPayload.find_first_of(",; ", pos);
                const std::string tok = (sep == std::string::npos)
                    ? payload.textPayload.substr(pos)
                    : payload.textPayload.substr(pos, sep - pos);
                if (!tok.empty()) {
                    char* ep = nullptr;
                    const float v = std::strtof(tok.c_str(), &ep);
                    if (ep != tok.c_str() && std::isfinite(v)) {
                        pts.push_back(std::clamp(v, 0.0f, 1.0f));
                    }
                }
                if (sep == std::string::npos) break;
                pos = sep + 1u;
            }
            if ((pts.size() % 2u) != 0u) pts.pop_back();
            if (pts.size() >= 6u) {
                tm.collisionShape = TileCollisionShapeKind::Polygon;
                tm.colPolygon = std::move(pts);
            }
        } else if (propName == "Box") {
            const float bx = std::clamp(static_cast<float>(payload.GetExtraDouble("colBoxX", tm.colBoxX)), 0.0f, 0.95f);
            const float by = std::clamp(static_cast<float>(payload.GetExtraDouble("colBoxY", tm.colBoxY)), 0.0f, 0.95f);
            const float bw = std::clamp(static_cast<float>(payload.GetExtraDouble("colBoxW", tm.colBoxW)), 0.05f, 1.0f - bx);
            const float bh = std::clamp(static_cast<float>(payload.GetExtraDouble("colBoxH", tm.colBoxH)), 0.05f, 1.0f - by);
            tm.collisionShape = TileCollisionShapeKind::CustomRect;
            tm.colBoxX = bx;
            tm.colBoxY = by;
            tm.colBoxW = bw;
            tm.colBoxH = bh;
        } else if (propName == "BoxOffset") {
            const float vx = std::clamp(fv, 0.0f, 0.95f);
            const float vy = std::clamp(static_cast<float>(payload.GetExtraDouble("valY", tm.colBoxY)), 0.0f, 0.95f);
            tm.collisionShape = TileCollisionShapeKind::CustomRect;
            tm.colBoxX = vx;
            tm.colBoxY = vy;
            tm.colBoxW = std::clamp(tm.colBoxW, 0.05f, 1.0f - tm.colBoxX);
            tm.colBoxH = std::clamp(tm.colBoxH, 0.05f, 1.0f - tm.colBoxY);
        } else if (propName == "BoxSize") {
            const float vw = std::clamp(fv, 0.05f, 1.0f - tm.colBoxX);
            const float vh = std::clamp(static_cast<float>(payload.GetExtraDouble("valY", tm.colBoxH)), 0.05f, 1.0f - tm.colBoxY);
            tm.collisionShape = TileCollisionShapeKind::CustomRect;
            tm.colBoxW = vw;
            tm.colBoxH = vh;
        } else if (propName == "OneWay") {
            tm.oneWay = bv;
        } else if (propName == "CollisionLayer") {
            tm.collisionLayer = static_cast<std::uint32_t>(
                std::max<std::int64_t>(0, payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))));
        } else if (propName == "Walkable") {
            tm.walkable = bv;
        } else if (propName == "Buildable") {
            tm.buildable = bv;
        } else if (propName == "BlocksVision") {
            tm.blocksVision = bv;
        } else if (propName == "Hazard") {
            tm.hazard = bv;
        } else if (propName == "Liquid") {
            tm.liquid = bv;
        } else if (propName == "Ramp") {
            tm.ramp = bv;
        } else if (propName == "MoveCost") {
            tm.moveCost = std::clamp(fv, 0.0f, 99.0f);
        } else if (propName == "TerrainTag") {
            tm.terrainTag = payload.textPayload;
        } else if (propName == "Name") {
            tm.name = payload.textPayload;
        } else if (propName == "TerrainSet") {
            tm.terrainSet = std::clamp(
                static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))), 0, 255);
        } else if (propName == "AutoTileBits") {
            tm.bitmask = std::clamp(
                static_cast<int>(payload.GetExtraInt("intVal", static_cast<std::int64_t>(std::lround(fv)))), 0, 255);
        } else if (propName == "Preset") {
            const std::string p = ToLowerTag(payload.textPayload);
            if (p == "ground" || p == "walkableground") {
                tm.collisionShape = TileCollisionShapeKind::None;
                tm.oneWay = false;
                tm.walkable = true;
                tm.buildable = true;
                tm.blocksVision = false;
                tm.hazard = false;
                tm.liquid = false;
                tm.ramp = false;
                tm.moveCost = 1.0f;
                tm.terrainTag = "Ground";
            } else if (p == "cliff" || p == "blockedcliff") {
                tm.collisionShape = TileCollisionShapeKind::FullRect;
                tm.oneWay = false;
                tm.walkable = false;
                tm.buildable = false;
                tm.blocksVision = true;
                tm.hazard = false;
                tm.liquid = false;
                tm.ramp = false;
                tm.moveCost = 0.0f;
                tm.terrainTag = "Cliff";
            } else if (p == "ramp" || p == "clifframp") {
                tm.collisionShape = TileCollisionShapeKind::None;
                tm.oneWay = false;
                tm.walkable = true;
                tm.buildable = false;
                tm.blocksVision = false;
                tm.hazard = false;
                tm.liquid = false;
                tm.ramp = true;
                tm.moveCost = 1.25f;
                tm.terrainTag = "Ramp";
            } else if (p == "platform" || p == "onewayplatform") {
                tm.collisionShape = TileCollisionShapeKind::FullRect;
                tm.oneWay = true;
                tm.walkable = true;
                tm.buildable = false;
                tm.blocksVision = false;
                tm.hazard = false;
                tm.liquid = false;
                tm.ramp = false;
                tm.moveCost = 1.0f;
                tm.terrainTag = "Platform";
            } else if (p == "hazard" || p == "lava") {
                tm.collisionShape = TileCollisionShapeKind::None;
                tm.oneWay = false;
                tm.walkable = false;
                tm.buildable = false;
                tm.blocksVision = false;
                tm.hazard = true;
                tm.liquid = true;
                tm.ramp = false;
                tm.moveCost = 4.0f;
                tm.terrainTag = "Hazard";
            } else if (p == "reset" || p == "resetdefault") {
                TileMetadataEntry clean{};
                clean.tileId = tid;
                tm = clean;
            }
        }
    }
    settings.PruneDefaultTiles();

    const std::string afterText = SpriteSheetSlicer::SerializeTextureImportToText(settings);
    if (existedBefore && afterText == beforeText) {
        SyncInspectorToUi();
        return true;
    }

    auto writeImportDisk = [this, importPath, existedBefore](const std::string& content) {
        std::error_code ec;
        if (importPath.has_parent_path()) std::filesystem::create_directories(importPath.parent_path(), ec);
        if (!existedBefore && content.empty()) {
            std::filesystem::remove(importPath, ec);
            return;
        }
        std::ofstream ofs(importPath, std::ios::binary | std::ios::trunc);
        if (ofs) {
            ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        }
    };

    const std::string cmdLabel = targetTiles.size() > 1u
        ? ("Edit " + std::to_string(targetTiles.size()) + " Tiles Metadata")
        : ("Edit Tile #" + std::to_string(targetTiles.front()) + " Metadata");
    if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
            cmdLabel,
            beforeText,
            afterText,
            [writeImportDisk](const std::string& txt) {
                writeImportDisk(txt);
            }))) {
        return false;
    }
    transactionBus_.BreakCoalesceChain();
    if (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::Texture &&
        !inspectedAssetPath_.empty() && inspectedAssetPath_ == relPath) {
        activeTextureImport_ = settings;
    }
    SyncInspectorToUi();
    SyncTilemapPaletteToUi();
    RenderSceneViewportAndPublishTexture();
    SyncUndoHistoryToUi();
    SyncStatusBarToUi();
    return true;
}

void StudioWorkbenchSession::SyncTileInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const int primaryTileId = inspectedTileId_ > 0 ? inspectedTileId_ : 1;
    const int selCount = inspectedTileIds_.empty() ? 1 : static_cast<int>(inspectedTileIds_.size());

    TileSetDocument tsDoc{};
    std::filesystem::path tsAbsPath;
    std::string tsRelPath;
    const bool hasTileSetAsset = ResolveActiveTileSetDocument(tsDoc, tsAbsPath, tsRelPath);

    std::string relPath;
    std::filesystem::path importPath;
    TextureImportSettings settings{};
    int cols = 4, rows = 4, texW = 0, texH = 0;
    std::string tilesetUri;
    bool hasTs = false;

    TileMetadataEntry curMeta{};
    curMeta.tileId = primaryTileId;
    int cellElevation = 0;
    float cellYOffset = 0.0f;
    float cellWeight = 1.0f;
    int tileTerrainId = -1;
    std::array<int, 9> tilePeering{-1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::string customDataSummary;
    TileSetSource activeSrc{};
    bool hasActiveSrc = false;

    if (hasTileSetAsset) {
        hasTs = true;
        relPath = tsRelPath;
        const TileSetTileDef* tdef = tsDoc.FindTile(primaryTileId);
        const int srcId = tdef ? tdef->sourceId : (tsDoc.sources.empty() ? 0 : tsDoc.sources.front().id);
        if (const TileSetSource* s = tsDoc.FindSource(srcId)) {
            activeSrc = *s;
            hasActiveSrc = true;
            cols = std::clamp(s->cols, 1, 128);
            rows = std::clamp(s->rows, 1, 128);
            if (!s->path.empty()) {
                std::filesystem::path absTex;
                std::string normTex = s->path;
                if (const AssetRecord* rec = assetDb_.FindByRelativePath(s->path)) {
                    absTex = rec->absolutePath;
                    normTex = rec->relativePath;
                } else if (!assetDb_.ProjectRoot().empty()) {
                    absTex = assetDb_.ProjectRoot() / U8Path(s->path);
                }
                std::error_code ec;
                if (!absTex.empty() && std::filesystem::exists(absTex, ec)) {
                    bridge::StudioImageData img{};
                    if (bridge::StudioImageLoader::LoadRgbaFromFile(absTex, img, nullptr) && img.Valid()) {
                        texW = static_cast<int>(img.width);
                        texH = static_cast<int>(img.height);
                        tilesetUri = "tileset://" + normTex;
                        if (PublishCpuRgbaTexture(appHost_, tilesetUri, img.width, img.height, std::move(img.rgba), false)) {
                            if (std::find(registeredTilesetUris_.begin(), registeredTilesetUris_.end(), tilesetUri) ==
                                registeredTilesetUris_.end()) {
                                registeredTilesetUris_.push_back(tilesetUri);
                            }
                        }
                    }
                }
            }
        }
        if (tdef) {
            curMeta.name = tdef->name;
            curMeta.collisionShape = static_cast<TileCollisionShapeKind>(std::clamp(static_cast<int>(tdef->collisionKind), 0, 6));
            curMeta.colBoxX = tdef->colBox[0];
            curMeta.colBoxY = tdef->colBox[1];
            curMeta.colBoxW = tdef->colBox[2];
            curMeta.colBoxH = tdef->colBox[3];
            curMeta.colPolygon = tdef->colPolygon;
            curMeta.oneWay = tdef->oneWay;
            curMeta.collisionLayer = tdef->collisionLayer;
            curMeta.walkable = tdef->walkable;
            curMeta.buildable = tdef->buildable;
            curMeta.blocksVision = tdef->blocksVision;
            curMeta.hazard = tdef->hazard;
            curMeta.liquid = tdef->liquid;
            curMeta.ramp = tdef->ramp;
            curMeta.moveCost = tdef->moveCost;
            curMeta.terrainTag = tdef->terrainTag;
            curMeta.terrainSet = tdef->terrainSetId;
            curMeta.bitmask = tdef->bitmask;
            cellElevation = tdef->elevation;
            cellYOffset = tdef->yOffset;
            cellWeight = tdef->weight;
            tileTerrainId = tdef->terrainId;
            tilePeering = tdef->peering;
            for (std::size_t ki = 0u; ki < tdef->customData.size(); ++ki) {
                if (ki > 0u) customDataSummary += "; ";
                customDataSummary += tdef->customData[ki].first + "=" + tdef->customData[ki].second;
            }
        }
    } else {
        hasTs = ResolveActiveTilesetImport(relPath, importPath, settings, cols, rows, texW, texH, tilesetUri);
        if (const auto* found = settings.FindTile(primaryTileId)) {
            curMeta = *found;
        }
    }

    const int zIdx = std::max(0, primaryTileId - 1);
    const int tCol = zIdx % std::max(1, cols);
    const int tRow = (zIdx / std::max(1, cols)) % std::max(1, rows);
    const int cellPxW = hasActiveSrc && activeSrc.tileW > 0 ? activeSrc.tileW : (texW > 0 ? std::max(1, texW / std::max(1, cols)) : 32);
    const int cellPxH = hasActiveSrc && activeSrc.tileH > 0 ? activeSrc.tileH : (texH > 0 ? std::max(1, texH / std::max(1, rows)) : 32);
    const int pxX = tCol * cellPxW;
    const int pxY = tRow * cellPxH;

    std::string entityBackName = (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::TileSet)
        ? (prevInspectorBackLabel_.empty() ? std::string("Assets") : prevInspectorBackLabel_)
        : std::string("Tilemap");
    if (!(inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::TileSet)) {
        if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
            if (!tn->name.empty()) entityBackName = tn->name;
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
    const std::string hdrKind = (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::TileSet) ? "TileSet" : "Tile";
    const std::string hdrName = selCount > 1
        ? ("Tiles (" + std::to_string(selCount) + ") · #" + std::to_string(primaryTileId) + "..")
        : (hasTileSetAsset
            ? (tsDoc.name + " · Tile #" + std::to_string(primaryTileId))
            : ("Tile #" + std::to_string(primaryTileId) + " (" + std::to_string(tCol) + "," + std::to_string(tRow) + ")"));
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorTargetHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{hdrKind}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{hdrName}}},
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
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});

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
    auto addInt = [&](std::string_view card, std::string_view path, std::string_view label, int val) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorInt",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{static_cast<std::int64_t>(val)},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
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

    const std::string tileCard = "Tile Definition";
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostAddInspectorCustomHost",
        {aero::UnifiedValue{aero::StringValue{std::string_view{tileCard}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{"Tile/Preview"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{"tile_preview_card"}}}});
    pushMeta(tileCard, false);

    static const char* kColNames[] = {"Inherit", "None", "FullRect", "CustomRect", "SlopeLeft", "SlopeRight", "Polygon"};
    const int ckIdx = std::clamp(static_cast<int>(curMeta.collisionShape), 0, 6);
    addEnum(
        tileCard, "Tile/CollisionShape", "Collision Shape",
        "Inherit=0;None=1;FullRect=2;CustomRect=3;SlopeLeft=4;SlopeRight=5;Polygon=6",
        ckIdx, kColNames[ckIdx]);
    if (curMeta.collisionShape == TileCollisionShapeKind::CustomRect) {
        addVec2(tileCard, "Tile/BoxOffset", "Box Offset (0..1)", curMeta.colBoxX, curMeta.colBoxY, 0.05f);
        addVec2(tileCard, "Tile/BoxSize", "Box Size (0..1)", curMeta.colBoxW, curMeta.colBoxH, 0.05f);
    }
    addBool(tileCard, "Tile/OneWay", "One-Way Collision", curMeta.oneWay);
    addInt(tileCard, "Tile/CollisionLayer", "Collision Layer (0=Inherit)", static_cast<int>(curMeta.collisionLayer));
    if (hasTileSetAsset) {
        addInt(tileCard, "Tile/Elevation", "Elevation Tier (-64..64)", cellElevation);
        addFlt(tileCard, "Tile/YOffset", "Y Sort Offset", cellYOffset, 0.05f);
        addFlt(tileCard, "Tile/Weight", "Random Weight", cellWeight, 0.1f);
    }

    const std::string flagsCard = "Gameplay & RTS Properties";
    if (selCount == 1) {
        addStr(flagsCard, "Tile/Name", "Tile Name", curMeta.name, false);
    }
    addStr(flagsCard, "Tile/TerrainTag", "Terrain Tag", curMeta.terrainTag, false);
    addFlt(flagsCard, "Tile/MoveCost", "Move Cost", curMeta.moveCost, 0.25f);
    addBool(flagsCard, "Tile/Walkable", "Walkable", curMeta.walkable);
    addBool(flagsCard, "Tile/Buildable", "Buildable", curMeta.buildable);
    addBool(flagsCard, "Tile/BlocksVision", "Blocks Vision", curMeta.blocksVision);
    addBool(flagsCard, "Tile/Hazard", "Hazard / Damage", curMeta.hazard);
    addBool(flagsCard, "Tile/Liquid", "Liquid / Water", curMeta.liquid);
    addBool(flagsCard, "Tile/Ramp", "Ramp / Elevation", curMeta.ramp);
    addInt(flagsCard, "Tile/TerrainSet", "Terrain Set ID", curMeta.terrainSet);
    addInt(flagsCard, "Tile/AutoTileBits", "AutoTile Bitmask", curMeta.bitmask);
    if (hasTileSetAsset) {
        addStr(flagsCard, "Tile/CustomData", "Custom Data (key=val)", customDataSummary, false);

        const std::string terrCard = "Terrain Set & RuleTile";
        const int effTsetId = curMeta.terrainSet > 0 ? curMeta.terrainSet : std::max(1, tilemapActiveTerrainSetId_);
        const TileSetTerrainSet* tset = tsDoc.FindTerrainSet(effTsetId);
        const int tModeIdx = tset ? static_cast<int>(tset->mode) : 0;
        static const char* kModeNames[] = {"Blob47", "WangCorner", "WangEdge", "ElevationCliff", "RuleList"};
        addEnum(terrCard, "Tile/TerrainSetMode", "Terrain Solve Mode",
            "Blob47=0;WangCorner=1;WangEdge=2;ElevationCliff=3;RuleList=4", tModeIdx, kModeNames[std::clamp(tModeIdx, 0, 4)]);
        addInt(terrCard, "Tile/TerrainId", "Terrain ID (-1=Unset)", tileTerrainId);
        const TileSetTerrainEntry* te = tset ? tset->FindTerrain(tileTerrainId >= 0 ? tileTerrainId : tilemapActiveTerrainId_) : nullptr;
        addStr(terrCard, "Tile/TerrainName", "Terrain Label", te ? te->name : std::string{}, false);
        addInt(terrCard, "Tile/CliffTileId", "Cliff Edge Tile ID", te ? te->cliffTileId : 0);
        addInt(terrCard, "Tile/RampTileId", "Cliff Ramp Tile ID", te ? te->rampTileId : 0);
        std::string peeringCsv;
        for (int pi = 0; pi < 9; ++pi) {
            if (pi > 0) peeringCsv.push_back(',');
            peeringCsv += std::to_string(tilePeering[static_cast<std::size_t>(pi)]);
        }
        addStr(terrCard, "Tile/PeeringCsv", "3x3 Peering (NW..SE)", peeringCsv, false);

        const std::string animCard = "Animation & Doodad";
        const TileSetAnimDef* anim = tsDoc.FindAnimation(primaryTileId);
        addFlt(animCard, "Tile/AnimFps", "Animation FPS", anim ? anim->fps : 6.0f, 0.5f);
        std::string framesCsv;
        if (anim) {
            for (std::size_t fi = 0u; fi < anim->frames.size(); ++fi) {
                if (fi > 0u) framesCsv.push_back(',');
                framesCsv += std::to_string(anim->frames[fi]);
            }
        }
        addStr(animCard, "Tile/AnimFrames", "Animation Frames CSV", framesCsv, false);
        const int ddId = tilemapActiveDoodadId_ > 0 ? tilemapActiveDoodadId_ : (tsDoc.doodads.empty() ? 1000 : tsDoc.doodads.front().id);
        const TileSetDoodadDef* dd = tsDoc.FindDoodad(ddId);
        addInt(animCard, "Tile/DoodadId", "Doodad ID", ddId);
        addStr(animCard, "Tile/DoodadName", "Doodad Name", dd ? dd->name : std::string("Doodad"), false);
        addStr(animCard, "Tile/DoodadPrefab", "Doodad Prefab", dd ? dd->prefabPath : std::string{}, false);
        addVec2(animCard, "Tile/DoodadFootprint", "Footprint (W, H)",
            static_cast<float>(dd ? dd->footprintW : 1), static_cast<float>(dd ? dd->footprintH : 1), 1.0f);
        addFlt(animCard, "Tile/DoodadWeight", "Doodad Weight", dd ? dd->weight : 1.0f, 0.1f);
        addBool(animCard, "Tile/DoodadRequiresWalkable", "Requires Walkable", dd ? dd->requiresWalkable : true);
        addBool(animCard, "Tile/DoodadBlocksBuild", "Blocks Build", dd ? dd->blocksBuild : true);

        const std::string srcCard = "TileSet Sources";
        addInt(srcCard, "Source/ActiveId", "Active Source ID", hasActiveSrc ? activeSrc.id : 0);
        addStr(srcCard, "Source/Path", "Atlas Texture Path", hasActiveSrc ? activeSrc.path : std::string{}, false);
        addVec2(srcCard, "Source/GridColsRows", "Atlas Grid (Cols, Rows)",
            static_cast<float>(hasActiveSrc ? activeSrc.cols : cols),
            static_cast<float>(hasActiveSrc ? activeSrc.rows : rows), 1.0f);
        addVec2(srcCard, "Source/TilePxWH", "Cell Pixels (W, H)",
            static_cast<float>(hasActiveSrc ? activeSrc.tileW : cellPxW),
            static_cast<float>(hasActiveSrc ? activeSrc.tileH : cellPxH), 1.0f);
        addVec2(srcCard, "Source/MarginSpacing", "Margin & Spacing",
            static_cast<float>(hasActiveSrc ? activeSrc.margin : 0),
            static_cast<float>(hasActiveSrc ? activeSrc.spacing : 0), 1.0f);
        addBool(srcCard, "Source/NearestFilter", "Point/Nearest Filter", hasActiveSrc ? activeSrc.nearestFilter : false);
    }

    const std::string metaCard = "Atlas Info";
    addStr(metaCard, "Tile/GridPos", "Grid Coord",
        std::to_string(tCol) + ", " + std::to_string(tRow) + "  (" + std::to_string(cols) + "x" + std::to_string(rows) + ")", true);
    addStr(metaCard, "Tile/PixelRect", "Pixel Rect",
        std::to_string(pxX) + ", " + std::to_string(pxY) + ", " + std::to_string(cellPxW) + "x" + std::to_string(cellPxH) + " px", true);
    addStr(metaCard, "Tile/TilesetAsset", "Tileset Source", hasTs && !relPath.empty() ? relPath : std::string("(None)"), true);

    std::string polyCsv;
    const std::vector<float>& polySrc = curMeta.colPolygon;
    if (polySrc.size() >= 6u && (polySrc.size() % 2u) == 0u) {
        for (std::size_t pi = 0u; pi < polySrc.size(); ++pi) {
            if (pi > 0u) polyCsv.push_back(',');
            char pbuf[24]{};
            std::snprintf(pbuf, sizeof(pbuf), "%.3f", std::clamp(polySrc[pi], 0.0f, 1.0f));
            polyCsv += pbuf;
        }
    } else if (curMeta.collisionShape == TileCollisionShapeKind::Polygon) {
        polyCsv = "0.125,0.125,0.875,0.125,0.875,0.875,0.125,0.875";
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
    (void)InvokeShellMethod(
        appHost_, "HostSetTileInspectorCard",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"tile_preview_card"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{entityBackName}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{tilesetUri}}},
         aero::UnifiedValue{static_cast<std::int64_t>(primaryTileId)},
         aero::UnifiedValue{static_cast<std::int64_t>(selCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(cols)},
         aero::UnifiedValue{static_cast<std::int64_t>(rows)},
         aero::UnifiedValue{static_cast<std::int64_t>(cellPxW)},
         aero::UnifiedValue{static_cast<std::int64_t>(cellPxH)},
         aero::UnifiedValue{static_cast<std::int64_t>(ckIdx)},
         aero::UnifiedValue{aero::FloatValue{curMeta.colBoxX}},
         aero::UnifiedValue{aero::FloatValue{curMeta.colBoxY}},
         aero::UnifiedValue{aero::FloatValue{curMeta.colBoxW}},
         aero::UnifiedValue{aero::FloatValue{curMeta.colBoxH}},
         aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(curMeta.PackFlagsMask()))},
         aero::UnifiedValue{aero::FloatValue{curMeta.moveCost}},
         aero::UnifiedValue{aero::StringValue{std::string_view{curMeta.terrainTag}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{curMeta.name}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{polyCsv}}}});
    lastSyncedIdentityHeaderKey_.clear();
    SyncInspectorIdentityHeaderToUi();
}

} // namespace aero_studio
