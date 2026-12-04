#include "SessionInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace aero_studio {

using namespace detail;

namespace {

[[nodiscard]] bool ResidesInPluginPackageDir(
    const std::filesystem::path& fileAbs,
    const std::filesystem::path& projectRoot) {
    if (projectRoot.empty()) return false;
    std::error_code ec;
    const std::filesystem::path projCanon = std::filesystem::weakly_canonical(projectRoot, ec);
    const std::filesystem::path pluginsDir = std::filesystem::weakly_canonical(projectRoot / "plugins", ec);
    if (ec || !std::filesystem::exists(pluginsDir, ec)) return false;
    std::filesystem::path cur = std::filesystem::weakly_canonical(fileAbs, ec).parent_path();
    while (!cur.empty() && cur != projCanon) {
        if (std::filesystem::exists(cur / "plugin.json", ec) && cur.parent_path() == pluginsDir) {
            return true;
        }
        if (cur == cur.parent_path()) break;
        cur = cur.parent_path();
    }
    return false;
}

[[nodiscard]] std::pair<std::string, std::string> NormalizePluginCardProp(
    std::string_view compName,
    std::string_view propName) {
    std::string comp(compName);
    std::string prop(propName);
    if (comp == "Transform") {
        if (prop == "PositionX") prop = "Position.X";
        else if (prop == "PositionY") prop = "Position.Y";
        else if (prop == "PositionZ") prop = "Position.Z";
        else if (prop == "RotationX") prop = "Rotation.X";
        else if (prop == "RotationY") prop = "Rotation.Y";
        else if (prop == "RotationZ") prop = "Rotation.Z";
        else if (prop == "ScaleX") prop = "Scale.X";
        else if (prop == "ScaleY") prop = "Scale.Y";
        else if (prop == "ScaleZ") prop = "Scale.Z";
    }
    return {std::move(comp), std::move(prop)};
}

[[nodiscard]] std::string FormatPluginDouble(double v) {
    char buf[48]{};
    std::snprintf(buf, sizeof(buf), "%.4f", v);
    return buf;
}

[[nodiscard]] std::string ToLowerExt(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

} // namespace

void StudioWorkbenchSession::ConfigurePluginHostCallbacks() {
    PluginHostCallbacks cb{};

    // Helper that supports plugin BeginTransactionScope / EndTransactionScope via SchemaSnapshot
    auto runSchemaMutation = [this](std::string desc, const std::function<bool()>& mutateFn) -> bool {
        const std::string beforeText = schemaDoc_.SerializeToText();
        if (!mutateFn()) {
            return false;
        }
        if (insidePluginTxScope_) {
            const std::string afterText = schemaDoc_.SerializeToText();
            if (afterText != beforeText) {
                // Undo the automatic commit that SchemaDocumentModel pushed onto transactionBus_
                // and record an explicit reversible LambdaTextPatchCommand in activePluginTxCommands_!
                (void)transactionBus_.Undo();
                auto patchCmd = std::make_unique<LambdaTextPatchCommand>(
                    std::move(desc),
                    beforeText,
                    afterText,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                    });
                (void)patchCmd->Execute();
                activePluginTxCommands_.push_back(std::move(patchCmd));
            }
            return true;
        }
        RefreshAfterPluginMutation();
        return true;
    };

    // Selection
    cb.getSelectedEntityIds = [this]() -> std::vector<std::uint64_t> {
        return selectedEntityIds_;
    };
    cb.getPrimarySelectedEntityId = [this]() -> std::uint64_t {
        return selectedEntityId_;
    };
    cb.setSelectedEntities = [this](const std::vector<std::uint64_t>& ids) {
        std::vector<std::uint64_t> valid;
        for (const auto id : ids) {
            if (id != 0u && schemaDoc_.NodeExists(id)) {
                valid.push_back(id);
            }
        }
        SetSelectedEntities(std::move(valid));
    };

    // Scene / Schema Document
    cb.getSceneName = [this]() -> std::string {
        return activeScenePath_.empty() ? schemaDoc_.GetDocumentName() : ToUtf8GenericStr(activeScenePath_.stem());
    };
    cb.getScenePath = [this]() -> std::string {
        if (activeScenePath_.empty() || assetDb_.ProjectRoot().empty()) return {};
        std::error_code ec;
        return ToUtf8GenericStr(std::filesystem::relative(activeScenePath_, assetDb_.ProjectRoot(), ec));
    };
    cb.getAllEntityIds = [this]() -> std::vector<std::uint64_t> {
        std::vector<bridge::SchemaTreeNode> tree;
        schemaDoc_.EnumerateTreeNodes(tree);
        std::vector<std::uint64_t> ids;
        ids.reserve(tree.size());
        for (const auto& n : tree) ids.push_back(n.nodeId);
        return ids;
    };
    cb.findEntityByName = [this](std::string_view name) -> std::uint64_t {
        return schemaDoc_.FindNodeByName(name);
    };
    cb.saveScene = [this]() -> bool {
        return SaveActiveScene(nullptr);
    };
    cb.isSceneDirty = [this]() -> bool {
        return IsActiveSceneDirty();
    };

    // Entity / Schema Node
    cb.entityExists = [this](std::uint64_t id) -> bool {
        return schemaDoc_.NodeExists(id);
    };
    cb.getEntityName = [this](std::uint64_t id) -> std::string {
        const auto* n = schemaDoc_.FindTreeNode(id);
        return n ? n->name : std::string{};
    };
    cb.setEntityName = [this, runSchemaMutation](std::uint64_t id, std::string_view name) -> bool {
        return runSchemaMutation("Plugin SetEntityName", [&]() {
            return schemaDoc_.SetNodeName(id, name);
        });
    };
    cb.createEntity = [this, runSchemaMutation](std::string_view name, std::uint64_t parentId) -> std::uint64_t {
        std::uint64_t createdId = 0u;
        const bool ok = runSchemaMutation("Plugin CreateEntity", [&]() {
            createdId = schemaDoc_.CreateNode(name.empty() ? "Entity" : name, parentId);
            return createdId != 0u;
        });
        return ok ? createdId : 0u;
    };
    cb.deleteEntity = [this, runSchemaMutation](std::uint64_t id) -> bool {
        return runSchemaMutation("Plugin DeleteEntity", [&]() {
            return schemaDoc_.DeleteNode(id);
        });
    };
    cb.setEntityParent = [this, runSchemaMutation](std::uint64_t id, std::uint64_t parentId) -> bool {
        return runSchemaMutation("Plugin ReparentEntity", [&]() {
            return schemaDoc_.ReparentNode(id, parentId);
        });
    };
    cb.getEntityParent = [this](std::uint64_t id) -> std::uint64_t {
        const auto* n = schemaDoc_.FindTreeNode(id);
        return n ? n->parentId : 0u;
    };
    cb.getEntityPosition = [this](std::uint64_t id, double& x, double& y, double& z) -> bool {
        if (!schemaDoc_.NodeExists(id)) return false;
        x = std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Position.X").c_str(), nullptr);
        y = std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Position.Y").c_str(), nullptr);
        z = std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Position.Z").c_str(), nullptr);
        return true;
    };
    cb.setEntityPosition = [this, runSchemaMutation](std::uint64_t id, double x, double y, double z) -> bool {
        return runSchemaMutation("Plugin SetPosition", [&]() {
            if (!schemaDoc_.NodeExists(id)) return false;
            const std::string before = schemaDoc_.SerializeToText();
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.X", FormatPluginDouble(x));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", FormatPluginDouble(y));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Z", FormatPluginDouble(z));
            const std::string after = schemaDoc_.SerializeToText();
            (void)schemaDoc_.ParseFromText(before, nullptr);
            return transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Plugin SetPosition", before, after,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
        });
    };
    cb.getEntityRotation = [this](std::uint64_t id, double& rx, double& ry, double& rz) -> bool {
        if (!schemaDoc_.NodeExists(id)) return false;
        rx = std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Rotation.X").c_str(), nullptr);
        ry = std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Rotation.Y").c_str(), nullptr);
        rz = std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Rotation.Z").c_str(), nullptr);
        return true;
    };
    cb.setEntityRotation = [this, runSchemaMutation](std::uint64_t id, double rx, double ry, double rz) -> bool {
        return runSchemaMutation("Plugin SetRotation", [&]() {
            if (!schemaDoc_.NodeExists(id)) return false;
            const std::string before = schemaDoc_.SerializeToText();
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.X", FormatPluginDouble(rx));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.Y", FormatPluginDouble(ry));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.Z", FormatPluginDouble(rz));
            const std::string after = schemaDoc_.SerializeToText();
            (void)schemaDoc_.ParseFromText(before, nullptr);
            return transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Plugin SetRotation", before, after,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
        });
    };
    cb.getEntityScale = [this](std::uint64_t id, double& sx, double& sy, double& sz) -> bool {
        if (!schemaDoc_.NodeExists(id)) return false;
        const std::string xStr = schemaDoc_.GetPropertyValue(id, "Transform", "Scale.X");
        const std::string yStr = schemaDoc_.GetPropertyValue(id, "Transform", "Scale.Y");
        const std::string zStr = schemaDoc_.GetPropertyValue(id, "Transform", "Scale.Z");
        sx = xStr.empty() ? 1.0 : std::strtod(xStr.c_str(), nullptr);
        sy = yStr.empty() ? 1.0 : std::strtod(yStr.c_str(), nullptr);
        sz = zStr.empty() ? 1.0 : std::strtod(zStr.c_str(), nullptr);
        return true;
    };
    cb.setEntityScale = [this, runSchemaMutation](std::uint64_t id, double sx, double sy, double sz) -> bool {
        return runSchemaMutation("Plugin SetScale", [&]() {
            if (!schemaDoc_.NodeExists(id)) return false;
            const std::string before = schemaDoc_.SerializeToText();
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.X", FormatPluginDouble(sx));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Y", FormatPluginDouble(sy));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Z", FormatPluginDouble(sz));
            const std::string after = schemaDoc_.SerializeToText();
            (void)schemaDoc_.ParseFromText(before, nullptr);
            return transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Plugin SetScale", before, after,
                [this](const std::string& txt) { (void)schemaDoc_.ParseFromText(txt, nullptr); }));
        });
    };
    cb.getEntityActive = [this](std::uint64_t id) -> bool {
        const auto* n = schemaDoc_.FindTreeNode(id);
        return n ? n->active : false;
    };
    cb.setEntityActive = [this, runSchemaMutation](std::uint64_t id, bool active) -> bool {
        return runSchemaMutation("Plugin SetActive", [&]() {
            return schemaDoc_.SetNodeActive(id, active);
        });
    };
    cb.getEntityLocked = [this](std::uint64_t id) -> bool {
        const auto* n = schemaDoc_.FindTreeNode(id);
        return n ? n->locked : false;
    };
    cb.setEntityLocked = [this, runSchemaMutation](std::uint64_t id, bool locked) -> bool {
        return runSchemaMutation("Plugin SetLocked", [&]() {
            return schemaDoc_.SetNodeLocked(id, locked);
        });
    };

    // Component / Card
    cb.hasComponent = [this](std::uint64_t id, std::string_view compName) -> bool {
        const auto* n = schemaDoc_.FindTreeNode(id);
        if (!n) return false;
        if (compName == "Entity" || compName == "Transform") return true;
        return std::find(n->attachedCardIds.begin(), n->attachedCardIds.end(), compName) != n->attachedCardIds.end();
    };
    cb.addComponent = [this, runSchemaMutation](std::uint64_t id, std::string_view compName) -> bool {
        return runSchemaMutation("Plugin Add " + std::string(compName), [&]() {
            return schemaDoc_.AddComponentCard(id, compName);
        });
    };
    cb.removeComponent = [this, runSchemaMutation](std::uint64_t id, std::string_view compName) -> bool {
        return runSchemaMutation("Plugin Remove " + std::string(compName), [&]() {
            return schemaDoc_.RemoveComponentCard(id, compName);
        });
    };
    cb.getComponentProperty = [this](std::uint64_t id, std::string_view compName, std::string_view propName) -> std::string {
        const auto [card, prop] = NormalizePluginCardProp(compName, propName);
        return schemaDoc_.GetPropertyValue(id, card, prop);
    };
    cb.setComponentProperty = [this, runSchemaMutation](
                                  std::uint64_t id,
                                  std::string_view compName,
                                  std::string_view propName,
                                  std::string_view valStr) -> bool {
        const auto [card, prop] = NormalizePluginCardProp(compName, propName);
        return runSchemaMutation("Plugin SetProperty " + card + "/" + prop, [&]() {
            return schemaDoc_.ApplyPropertyMutation(id, card, prop, valStr);
        });
    };

    // Assets
    cb.findAssets = [this](std::string_view extOrFilter) -> std::vector<std::string> {
        std::vector<std::string> out;
        const std::string needle = ToLowerExt(std::string(extOrFilter));
        for (const auto& rec : assetDb_.AllAssets()) {
            if (needle.empty() || ToLowerExt(rec.relativePath).find(needle) != std::string::npos) {
                out.push_back(rec.relativePath);
            }
        }
        return out;
    };
    cb.assetExists = [this](std::string_view relPath) -> bool {
        return assetDb_.FindByRelativePath(relPath) != nullptr;
    };
    cb.getAssetGuid = [this](std::string_view relPath) -> std::string {
        const auto* rec = assetDb_.FindByRelativePath(relPath);
        return rec ? rec->guid.toString() : std::string{};
    };
    cb.refreshAssets = [this]() -> bool {
        return ExecuteCommand("refresh_assets", {});
    };
    cb.reimportAsset = [this](std::string_view relPath) -> bool {
        const auto res = pluginRegistry_.InvokeAssetImporter(relPath);
        if (res.succeeded) {
            (void)pluginRegistry_.DispatchLifecycleEvent(
                PluginLifecycleEvent::OnAssetImported,
                {realscript::runtime::Value{std::string(relPath)}});
        }
        return res.succeeded;
    };
    cb.notifyAssetWritten = [this](std::string_view) {
        if (!assetDb_.ProjectRoot().empty()) {
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            (void)assetDb_.ScanWorkspace();
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            SyncAssetBrowserToUi();
        }
    };

    // Viewport
    cb.focusSelected = [this]() {
        FocusCameraOnSelected();
        RenderSceneViewportAndPublishTexture();
    };
    cb.frameAll = [this]() {
        (void)ExecuteCommand("frame_all", {});
    };
    cb.setCameraPosition = [this](double x, double y, double z) {
        cameraPos_ = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
        RenderSceneViewportAndPublishTexture();
    };
    cb.setCameraTarget = [this](double x, double y, double z) {
        cameraTarget_ = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
        RenderSceneViewportAndPublishTexture();
    };
    cb.getCameraPosition = [this](double& x, double& y, double& z) -> bool {
        x = cameraPos_.x;
        y = cameraPos_.y;
        z = cameraPos_.z;
        return true;
    };
    cb.setShadingMode = [this](std::string_view mode) -> bool {
        const std::string low = ToLowerExt(std::string(mode));
        if (low == "lit") { SetShadingMode(StudioShadingMode::Lit); return true; }
        if (low == "unlit") { SetShadingMode(StudioShadingMode::Unlit); return true; }
        if (low == "wireframe") { SetShadingMode(StudioShadingMode::Wireframe); return true; }
        if (low == "normals") { SetShadingMode(StudioShadingMode::Normals); return true; }
        if (low == "entityid" || low == "entity_id") {
            SetShadingMode(StudioShadingMode::EntityIdDebug);
            return true;
        }
        return false;
    };
    cb.repaintViewport = [this]() {
        RenderSceneViewportAndPublishTexture();
    };

    // EditorApp
    cb.getProjectName = [this]() -> std::string {
        if (!projectSettings_.projectName.empty()) return projectSettings_.projectName;
        if (!assetDb_.ProjectRoot().empty()) return ToUtf8GenericStr(assetDb_.ProjectRoot().filename());
        return "AeroStudioProject";
    };
    cb.getProjectRoot = [this]() -> std::filesystem::path {
        return assetDb_.ProjectRoot();
    };
    cb.getLanguage = [this]() -> std::string {
        return activeLanguageCode_;
    };
    cb.getTheme = [this]() -> std::string {
        return activeThemeId_;
    };
    cb.isPlaying = [this]() -> bool {
        return ActiveRuntimeBridge().IsRunning();
    };
    cb.executeWhitelistedCommand = [this](std::string_view cmdId) -> bool {
        return ExecuteCommand(cmdId, {});
    };
    cb.focusPane = [this](std::string_view paneId) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostFocusPane",
                {aero::UnifiedValue{aero::StringValue{paneId}}});
        }
    };
    cb.showNotification = [this](std::string_view msg) {
        AppendConsoleLog(ConsoleSeverity::Info, "Plugin", std::string(msg));
        SyncStatusBarToUi();
    };

    // Transaction Scope & Logging
    cb.beginTransactionScope = [this]() {
        insidePluginTxScope_ = true;
        activePluginTxCommands_.clear();
    };
    cb.endTransactionScope = [this](std::string_view desc, bool commit) -> bool {
        insidePluginTxScope_ = false;
        auto batch = std::move(activePluginTxCommands_);
        activePluginTxCommands_.clear();
        if (batch.empty()) return false;

        if (!commit) {
            for (auto it = batch.rbegin(); it != batch.rend(); ++it) {
                if (*it) (*it)->Undo();
            }
            RefreshAfterPluginMutation();
            return true;
        }

        auto wrapped = std::make_unique<BatchCompositeCommand>(
            std::string(desc), std::move(batch), /*alreadyExecutedOnce=*/true);
        const bool ok = transactionBus_.Commit(std::move(wrapped));
        RefreshAfterPluginMutation();
        return ok;
    };
    cb.logMessage = [this](std::string_view pluginId, std::string_view message, bool isError) {
        AppendConsoleLog(
            isError ? ConsoleSeverity::Error : ConsoleSeverity::Info,
            isError ? "PluginSandbox" : "Plugin",
            pluginId.empty() ? std::string(message) : ("[" + std::string(pluginId) + "] " + std::string(message)));
    };

    pluginRegistry_.SetHostCallbacks(std::move(cb));
}

void StudioWorkbenchSession::RefreshAfterPluginMutation() {
    transactionBus_.BreakCoalesceChain();
    PruneSelectedEntities();
    PruneLockedInspectorEntities();
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncAssetBrowserToUi();
    SyncUndoHistoryToUi();
    SyncAutoSaveToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::RunCustomAssetImportersForModified(
    const std::vector<realscript::text::AssetGuid>& guids) {
    if (pluginRegistry_.AssetImporters().empty()) return;
    std::error_code ec;
    for (const auto& g : guids) {
        const AssetRecord* rec = assetDb_.FindByGuid(g);
        if (!rec || rec->kind != AssetKind::Custom) continue;
        const std::string rel = rec->relativePath;
        std::filesystem::path sidecar = rec->absolutePath;
        sidecar += ".import";
        const bool hadSidecarBefore = std::filesystem::exists(sidecar, ec);
        const auto mtimeBefore = hadSidecarBefore ? std::filesystem::last_write_time(sidecar, ec)
                                                  : std::filesystem::file_time_type{};

        const auto impRes = pluginRegistry_.InvokeAssetImporter(rel);
        for (const auto& l : impRes.logs) {
            AppendConsoleLog(ConsoleSeverity::Info, "Plugin", l);
        }
        if (!impRes.succeeded && !impRes.error.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "PluginImporter", impRes.error);
        }
        const bool hasSidecarAfter = std::filesystem::exists(sidecar, ec);
        const auto mtimeAfter = hasSidecarAfter ? std::filesystem::last_write_time(sidecar, ec)
                                                : std::filesystem::file_time_type{};
        if (impRes.succeeded && hasSidecarAfter && (!hadSidecarBefore || mtimeAfter != mtimeBefore)) {
            (void)pluginRegistry_.DispatchLifecycleEvent(
                PluginLifecycleEvent::OnAssetImported,
                {realscript::runtime::Value{rel}});
        }
    }
}

std::vector<realscript::compiler::SourceFile> StudioWorkbenchSession::GatherPluginSources() {
    std::vector<realscript::compiler::SourceFile> pluginSources;
    for (const auto& rsRec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
        if (ResidesInPluginPackageDir(rsRec.absolutePath, assetDb_.ProjectRoot())) {
            continue;
        }
        std::string code = ReadFileUtf8(rsRec.absolutePath);
        if (SourceMentionsPluginAttribute(code) || SourceMentionsEditorModule(code) ||
            rsRec.relativePath.find("plugin") != std::string::npos) {
            pluginSources.push_back(realscript::compiler::SourceFile{
            ToUtf8GenericStr(rsRec.absolutePath),
                std::move(code)});
        }
    }
    return pluginSources;
}

void StudioWorkbenchSession::ScanAndLoadEditorPlugins() {
    ConfigurePluginHostCallbacks();

    for (const auto& oldPaneId : syncedPluginPaneIds_) {
        (void)RedockShellPane(oldPaneId);
    }
    assetDb_.ClearCustomExtensions();

    const auto legacySources = GatherPluginSources();
    std::vector<std::string> diags;
    (void)pluginRegistry_.ScanAndLoadPlugins(
        config_.studioRootDir,
        assetDb_.ProjectRoot(),
        legacySources,
        &diags);

    for (const auto& d : diags) {
        AppendConsoleLog(ConsoleSeverity::Warn, "PluginScan", d);
    }

    for (const auto& imp : pluginRegistry_.AssetImporters()) {
        assetDb_.RegisterCustomExtension(imp.extension, imp.pluginId);
    }

    if (!pluginRegistry_.AssetImporters().empty() && !assetDb_.ProjectRoot().empty()) {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::vector<realscript::text::AssetGuid> rescanned;
        (void)assetDb_.ScanWorkspace(&rescanned);
        if (wasWatching) assetDb_.StartBackgroundWatcher();

        std::vector<realscript::text::AssetGuid> customGuids;
        for (const auto& rec : assetDb_.AssetsOfKind(AssetKind::Custom)) {
            customGuids.push_back(rec.guid);
        }
        RunCustomAssetImportersForModified(customGuids);
        SyncAssetBrowserToUi();
    }

    if (!pluginRegistry_.MenuItems().empty() ||
        !pluginRegistry_.ToolbarButtons().empty() ||
        !pluginRegistry_.ContextMenuItems().empty() ||
        !pluginRegistry_.CustomEditors().empty() ||
        !pluginRegistry_.PropertyDrawers().empty() ||
        !pluginRegistry_.EditorPanes().empty() ||
        !pluginRegistry_.SceneGizmos().empty() ||
        !pluginRegistry_.AssetImporters().empty()) {
        AppendConsoleLog(ConsoleSeverity::Info, "Plugins",
            "Loaded editor plugins (" + std::to_string(pluginRegistry_.PluginSummaries().size()) + " pkg): " +
            std::to_string(pluginRegistry_.MenuItems().size()) + " MenuItem(s), " +
            std::to_string(pluginRegistry_.ToolbarButtons().size()) + " ToolbarButton(s), " +
            std::to_string(pluginRegistry_.ContextMenuItems().size()) + " ContextMenu(s), " +
            std::to_string(pluginRegistry_.EditorPanes().size()) + " EditorPane(s), " +
            std::to_string(pluginRegistry_.CustomEditors().size()) + " CustomEditor(s), " +
            std::to_string(pluginRegistry_.PropertyDrawers().size()) + " PropertyDrawer(s), " +
            std::to_string(pluginRegistry_.SceneGizmos().size()) + " SceneGizmo(s), " +
            std::to_string(pluginRegistry_.AssetImporters().size()) + " AssetImporter(s)");
    }

    SyncPluginsToUi();
}

void StudioWorkbenchSession::SyncPluginsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorCustomHosts");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearPluginMenus");
    for (const auto& mi : pluginRegistry_.MenuItems()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddPluginMenu",
            {aero::UnifiedValue{aero::StringValue{std::string_view{mi.menuPath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{mi.shortcut}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitPluginMenus");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearPluginToolbarButtons");
    for (const auto& tb : pluginRegistry_.ToolbarButtons()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddPluginToolbarButton",
            {aero::UnifiedValue{aero::StringValue{std::string_view{tb.id}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{tb.label}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{tb.tooltip}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{tb.icon}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitPluginToolbarButtons");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearPluginContextMenus");
    for (const auto& cm : pluginRegistry_.ContextMenuItems()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddPluginContextMenu",
            {aero::UnifiedValue{aero::StringValue{std::string_view{cm.target}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{cm.id}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{cm.label}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{cm.menuPath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{cm.shortcut}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitPluginContextMenus");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearPluginPanes");
    syncedPluginPaneIds_.clear();
    std::error_code xamlEc;
    for (const auto& ep : pluginRegistry_.EditorPanes()) {
        std::string xamlText;
        if (!ep.xamlPath.empty()) {
            const std::filesystem::path pluginRoot = pluginRegistry_.PluginRootForId(ep.pluginId);
            if (!pluginRoot.empty()) {
                std::filesystem::path absXaml;
                std::string pathErr;
                if (EditorPluginRegistry::ResolveSandboxedPath(pluginRoot, ep.xamlPath, absXaml, pathErr, false)) {
                    if (std::filesystem::exists(absXaml, xamlEc) && std::filesystem::is_regular_file(absXaml, xamlEc)) {
                        xamlText = ReadFileUtf8(absXaml);
                    } else {
                        AppendConsoleLog(
                            ConsoleSeverity::Warn,
                            "PluginPane",
                            "Plugin pane '" + ep.paneId + "' missing XAML asset: " + ep.xamlPath);
                    }
                } else {
                    AppendConsoleLog(ConsoleSeverity::Warn, "PluginPane", pathErr);
                }
            }
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddPluginPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{ep.paneId}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{ep.title}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{ep.defaultZone}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{xamlText}}}});
        syncedPluginPaneIds_.push_back(ep.paneId);
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitPluginPanes");

    std::string pluginSummary;
    for (const auto& s : pluginRegistry_.PluginSummaries()) {
        if (!pluginSummary.empty()) pluginSummary += "\n";
        pluginSummary += s.manifest.id + " (" + s.manifest.name + ") v" + s.manifest.version;
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetPluginSummaryList",
        {aero::UnifiedValue{aero::StringValue{std::string_view{pluginSummary}}}});

    for (const auto& ep : pluginRegistry_.EditorPanes()) {
        const auto hookRes = pluginRegistry_.InvokeEditorPaneHook(ep.paneId, ep.hookMethodName);
        for (const auto& line : hookRes.logs) {
            AppendConsoleLog(ConsoleSeverity::Info, "Plugin", line);
        }
    }
}

} // namespace aero_studio
