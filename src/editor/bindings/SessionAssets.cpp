#include "SessionInternal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <unordered_set>

namespace aero_studio {

using namespace detail;

std::vector<realscript::compiler::SourceFile> StudioWorkbenchSession::GatherProjectScriptsAndGraphs() {
    std::vector<realscript::compiler::SourceFile> sources;

    // 1. Deterministically compile any FSM / BT .agraph assets into in-memory .g.rs units
    for (const auto& graphRec : assetDb_.AssetsOfKind(AssetKind::StateGraph)) {
        const std::string text = ReadFileUtf8(graphRec.absolutePath);
        if (text.find("domain=\"shader\"") != std::string::npos) {
            continue;
        }
        BehaviorTreeDocument btDoc;
        if (text.find("domain=\"bt\"") != std::string::npos && btDoc.ParseFromText(text, nullptr)) {
            sources.push_back(realscript::compiler::SourceFile{
                graphRec.relativePath + ".g.rs",
                btDoc.EmitRealScriptCode()});
            continue;
        }
        StateGraphDocument graphDoc;
        if (graphDoc.ParseFromText(text, nullptr)) {
            sources.push_back(realscript::compiler::SourceFile{
                graphRec.relativePath + ".g.rs",
                graphDoc.EmitRealScriptCode()});
        }
    }

    // 2. Gather project .rs scripts (exclude plugin packages, .cs files, and Aero.Editor plugins)
    for (const auto& rsRec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
        std::string extLow = rsRec.absolutePath.extension().string();
        for (char& ch : extLow) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (extLow == ".cs") {
            continue;
        }
        std::string rel = rsRec.relativePath;
        for (char& ch : rel) if (ch == '\\') ch = '/';
        if (rel.rfind("plugins/", 0) == 0 || rel.find("/plugins/") != std::string::npos) {
            continue;
        }
        std::string code = ReadFileUtf8(rsRec.absolutePath);
        if (SourceMentionsEditorModule(code)) {
            continue;
        }
        sources.push_back(realscript::compiler::SourceFile{
            rsRec.absolutePath.generic_string(),
            std::move(code)});
    }
    return sources;
}

void StudioWorkbenchSession::RegisterScriptTypesIntoSchemaRegistry() {
    for (const auto& typeName : ActiveRuntimeBridge().AvailableScriptTypes()) {
        const auto scriptSchema = ActiveRuntimeBridge().GetScriptInspectorSchema(typeName);
        if (!scriptSchema.has_value()) continue;

        bridge::ComponentTypeSchema card{};
        card.typeId = typeName;
        card.displayName = typeName;
        card.category = "Scripts";
        card.iconKey = "script";
        card.removable = true;

        for (const auto& f : scriptSchema->fields) {
            if (f.hiddenInInspector) continue;
            bridge::PropertyFieldSchema pf{};
            pf.path = f.name;
            pf.label = f.name;
            pf.assetFilterExt = f.assetFilter;
            if (f.step.has_value()) pf.step = *f.step;
            if (f.rangeMinF.has_value()) pf.minVal = *f.rangeMinF;
            else if (f.rangeMin.has_value()) pf.minVal = static_cast<double>(*f.rangeMin);
            if (f.rangeMaxF.has_value()) pf.maxVal = *f.rangeMaxF;
            else if (f.rangeMax.has_value()) pf.maxVal = static_cast<double>(*f.rangeMax);

            if (f.referenceKind == realscript::game::InspectorReferenceKind::Entity) {
                pf.kind = bridge::FieldKind::EntityRef;
                pf.defaultValue = "0";
            } else if (f.referenceKind == realscript::game::InspectorReferenceKind::Asset || !f.assetFilter.empty()) {
                pf.kind = bridge::FieldKind::AssetRef;
            } else if (f.isColor) {
                pf.kind = f.isHdr ? bridge::FieldKind::ColorHDR : bridge::FieldKind::Color;
                pf.defaultValue = "1,1,1,1";
            } else if (!f.enumOptions.empty()) {
                pf.kind = bridge::FieldKind::Enum;
                for (const auto& opt : f.enumOptions) {
                    pf.enumOptions.push_back(opt.name);
                }
                if (!pf.enumOptions.empty()) pf.defaultValue = pf.enumOptions.front();
            } else if (f.type == realscript::semantic::PrimitiveType::Bool) {
                pf.kind = bridge::FieldKind::Bool;
                pf.defaultValue = "false";
            } else if (f.type == realscript::semantic::PrimitiveType::Int) {
                pf.kind = bridge::FieldKind::Int;
                pf.defaultValue = "0";
            } else if (f.type == realscript::semantic::PrimitiveType::Float ||
                       f.type == realscript::semantic::PrimitiveType::Double) {
                pf.kind = bridge::FieldKind::Float;
                pf.defaultValue = "0.0";
            } else {
                pf.kind = bridge::FieldKind::String;
            }
            pf.currentValue = pf.defaultValue;
            card.fields.push_back(std::move(pf));
        }
        schemaRegistry_.RegisterSchema(std::move(card));
    }
}

void StudioWorkbenchSession::UpdateUiPreviewRunnerContext() {
    if (!uiPreviewRunner_) return;
    std::string relXaml = "ui/MainHud.xaml";
    if (!activeXamlPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto r = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relXaml = r.generic_string();
    } else if (!projectSettings_.startupXamlPath.empty()) {
        relXaml = projectSettings_.startupXamlPath;
    }
    uiPreviewRunner_->SetProjectContext(assetDb_.ProjectRoot(), relXaml, xamlController_.SourceText());
}

void StudioWorkbenchSession::PollBackgroundAssetChanges() {
    const auto changedGuids = assetDb_.ConsumeBackgroundChangedAssets();
    if (changedGuids.empty()) return;

    bool anyScriptOrGraph = false;
    bool activeScriptChanged = false;
    bool activeXamlChanged = false;
    bool anySceneChanged = false;

    std::error_code ec;
    for (const auto& g : changedGuids) {
        const AssetRecord* rec = assetDb_.FindByGuid(g);
        if (!rec) continue;
        const AssetRecord recCopy = *rec;
        rec = nullptr;
        if (recCopy.kind == AssetKind::RealScript || recCopy.kind == AssetKind::StateGraph) {
            anyScriptOrGraph = true;
            if (!activeScriptPath_.empty() && std::filesystem::equivalent(recCopy.absolutePath, activeScriptPath_, ec)) {
                activeScriptChanged = true;
            }
        } else if (recCopy.kind == AssetKind::Xaml) {
            if (!activeXamlPath_.empty() && std::filesystem::equivalent(recCopy.absolutePath, activeXamlPath_, ec)) {
                activeXamlChanged = true;
            }
        } else if (recCopy.kind == AssetKind::Scene) {
            anySceneChanged = true;
        }
    }

    RunCustomAssetImportersForModified(changedGuids);
    for (const auto& g : changedGuids) {
        if (const AssetRecord* rec = assetDb_.FindByGuid(g)) {
            if (rec->kind == AssetKind::Texture || rec->kind == AssetKind::MeshGltf || rec->kind == AssetKind::Audio) {
                (void)pluginRegistry_.DispatchLifecycleEvent(
                    PluginLifecycleEvent::OnAssetImported,
                    {realscript::runtime::Value{rec->relativePath}});
            }
        }
    }

    SyncAssetBrowserToUi();

    if (activeScriptChanged) {
        const std::string diskCode = ReadFileUtf8(activeScriptPath_);
        scriptBuffersByPath_[activeScriptPath_.generic_string()] = diskCode;
        const auto diags = langBridge_.OpenOrUpdateDocument(activeScriptPath_.generic_string(), diskCode);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetScriptBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{diskCode}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDiagnostics");
            for (const auto& d : diags) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddDiagnostic",
                    {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(2)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
            }
        }
    }

    if (anyScriptOrGraph) {
        const auto allSources = GatherProjectScriptsAndGraphs();
        lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
        if (HasExternalRuntimeConnected()) {
            lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
        }
        RegisterScriptTypesIntoSchemaRegistry();
        for (const auto& d : lastReloadStats_.diagnostics) {
            AppendConsoleLog(ConsoleSeverity::Error, "WatcherHotReload", d);
        }
        AppendConsoleLog(
            lastReloadStats_.succeeded ? ConsoleSeverity::Info : ConsoleSeverity::Error,
            "Watcher",
            lastReloadStats_.succeeded
                ? ("Auto hot-reloaded scripts (" + std::to_string(lastReloadStats_.updatedInstances) + " instances)")
                : "Auto hot-reload failed on disk change");
        RefreshDebugProgramBinding();
        ScanAndLoadEditorPlugins();
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterHotReload);
        SyncInspectorToUi();
    }

    if (activeXamlChanged) {
        const std::string diskXaml = ReadFileUtf8(activeXamlPath_);
        const std::string xKey = activeXamlPath_.generic_string();
        xamlBuffersByPath_[xKey] = diskXaml;
        xamlSavedBuffersByPath_[xKey] = diskXaml;
        (void)xamlController_.LoadSource(diskXaml, nullptr);
        UpdateUiPreviewRunnerContext();
        if (ActiveRuntimeBridge().IsRunning()) {
            std::string relXaml = activeXamlPath_.filename().string();
            if (!assetDb_.ProjectRoot().empty()) {
                const auto r = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
                if (!ec) relXaml = r.generic_string();
            }
            (void)ActiveRuntimeBridge().HotReloadXaml(relXaml, diskXaml, nullptr);
        }
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Watcher", "Reloaded XAML from disk: " + activeXamlPath_.filename().string());
    }

    if (anySceneChanged) {
        SyncOutlinerToUi();
        SyncInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Watcher", "Detected scene/prefab update on disk");
    }
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::OpenScriptInTab(const std::filesystem::path& absPath, bool activatePane) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();

    if (!activeScriptPath_.empty() && rootObj.valid()) {
        aero::UnifiedValue curBuf{};
        std::string curCode;
        if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &curBuf) &&
            ReadUnifiedValueString(appHost_, curBuf, curCode)) {
            scriptBuffersByPath_[activeScriptPath_.generic_string()] = std::move(curCode);
        }
    }

    activeScriptPath_ = absPath;
    bool alreadyOpen = false;
    for (const auto& p : openScriptTabs_) {
        if (p == absPath) {
            alreadyOpen = true;
            break;
        }
    }
    if (!alreadyOpen) {
        openScriptTabs_.push_back(absPath);
    }

    const std::string key = absPath.generic_string();
    std::string code;
    if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
        code = it->second;
    } else {
        code = ReadFileUtf8(absPath);
        scriptBuffersByPath_[key] = code;
    }

    std::string extLow = absPath.extension().string();
    for (char& ch : extLow) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const bool isCSharp = (extLow == ".cs");
    const std::string langTag = isCSharp ? "cs" : "rs";

    const auto diags = isCSharp
        ? std::vector<realscript::tooling::LanguageDiagnostic>{}
        : langBridge_.OpenOrUpdateDocument(key, code);
    if (rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetScriptLanguage",
            {aero::UnifiedValue{aero::StringValue{std::string_view{langTag}}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetScriptBuffer",
            {aero::UnifiedValue{aero::StringValue{std::string_view{code}}}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDiagnostics");
        for (const auto& d : diags) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddDiagnostic",
                {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                 aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                 aero::UnifiedValue{static_cast<std::int64_t>(2)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
        }
        if (activatePane) {
            activeEditorMode_ = EditorContextMode::Script;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}}});
        }
    }
    SyncScriptTabsToUi();
    SyncCodeBreakpointsToUi();
    if (activatePane) {
        SyncContextInspectorToUi();
    }
}

void StudioWorkbenchSession::SyncScriptTabsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptTabs");
    for (const auto& tabPath : openScriptTabs_) {
        std::string rel = tabPath.generic_string();
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto relPath = std::filesystem::relative(tabPath, assetDb_.ProjectRoot(), ec);
            if (!ec) rel = relPath.generic_string();
        }
        const std::string title = tabPath.filename().string();
        const bool isActive = (tabPath == activeScriptPath_);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddScriptTab",
            {aero::UnifiedValue{aero::StringValue{std::string_view{rel}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{title}}},
             aero::UnifiedValue{isActive}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptTabs");
}

void StudioWorkbenchSession::OpenXamlInTab(const std::filesystem::path& absPath, bool activatePane) {
    if (absPath.empty()) return;
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();

    if (!activeXamlPath_.empty()) {
        xamlBuffersByPath_[activeXamlPath_.generic_string()] = xamlController_.SourceText();
    }

    xamlController_.ExitIsolationScope();
    activePreviewVsmGroup_.clear();
    activePreviewVsmState_.clear();

    activeXamlPath_ = absPath;
    bool alreadyOpen = false;
    for (const auto& p : openXamlTabs_) {
        if (p == absPath) {
            alreadyOpen = true;
            break;
        }
    }
    if (!alreadyOpen) {
        openXamlTabs_.push_back(absPath);
    }

    const std::string key = absPath.generic_string();
    std::string xamlText;
    if (const auto it = xamlBuffersByPath_.find(key); it != xamlBuffersByPath_.end()) {
        xamlText = it->second;
    } else {
        xamlText = ReadFileUtf8(absPath);
        xamlBuffersByPath_[key] = xamlText;
        xamlSavedBuffersByPath_[key] = xamlText;
    }
    if (xamlSavedBuffersByPath_.find(key) == xamlSavedBuffersByPath_.end()) {
        xamlSavedBuffersByPath_[key] = ReadFileUtf8(absPath);
    }

    (void)xamlController_.LoadSource(xamlText, nullptr);
    UpdateUiPreviewRunnerContext();

    if (activatePane) {
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Xaml;
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSyncWorkflowDockContext",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}}});
        }
    }
    SyncXamlDesignerToUi(true);
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SyncXamlTabsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    if (!activeXamlPath_.empty()) {
        xamlBuffersByPath_[activeXamlPath_.generic_string()] = xamlController_.SourceText();
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlTabs");
    for (const auto& tabPath : openXamlTabs_) {
        std::string rel = tabPath.generic_string();
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto relPath = std::filesystem::relative(tabPath, assetDb_.ProjectRoot(), ec);
            if (!ec) rel = relPath.generic_string();
        }
        const std::string title = tabPath.filename().string();
        const bool isActive = (tabPath == activeXamlPath_);
        const std::string key = tabPath.generic_string();
        bool isDirty = false;
        const auto curIt = xamlBuffersByPath_.find(key);
        const auto savIt = xamlSavedBuffersByPath_.find(key);
        if (curIt != xamlBuffersByPath_.end() && savIt != xamlSavedBuffersByPath_.end()) {
            isDirty = (curIt->second != savIt->second);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlTab",
            {aero::UnifiedValue{aero::StringValue{std::string_view{rel}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{title}}},
             aero::UnifiedValue{isActive},
             aero::UnifiedValue{isDirty}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlTabs");
}

std::filesystem::path StudioWorkbenchSession::ResolvePairedXamlCodeBehindPath() const {
    const auto& dom = xamlController_.Dom();
    std::string xClass;
    if (dom.RootElementId() >= 0) {
        if (const auto clsAttr = dom.GetAttributeValue(dom.RootElementId(), "x:Class")) {
            xClass = std::string(*clsAttr);
        }
    }
    std::string shortClass = xClass;
    if (const std::size_t dot = shortClass.rfind('.'); dot != std::string::npos && dot + 1u < shortClass.size()) {
        shortClass = shortClass.substr(dot + 1u);
    }

    const auto scripts = assetDb_.AssetsOfKind(AssetKind::RealScript);
    if (!shortClass.empty()) {
        for (const auto& rec : scripts) {
            if (rec.absolutePath.stem().string() == shortClass) {
                return rec.absolutePath;
            }
            std::string content;
            const std::string key = rec.absolutePath.generic_string();
            if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
                content = it->second;
            } else {
                content = ReadFileUtf8(rec.absolutePath);
            }
            if (content.find("class " + shortClass) != std::string::npos) {
                return rec.absolutePath;
            }
        }
    }
    if (!activeXamlPath_.empty()) {
        const std::string xStem = activeXamlPath_.stem().string();
        for (const auto& rec : scripts) {
            const std::string sStem = rec.absolutePath.stem().string();
            if (sStem == xStem || sStem == xStem + "ViewModel" || sStem == xStem + "Controller") {
                return rec.absolutePath;
            }
        }
    }
    if (!activeScriptPath_.empty()) {
        return activeScriptPath_;
    }
    if (!scripts.empty()) {
        return scripts.front().absolutePath;
    }
    return {};
}

bool StudioWorkbenchSession::SaveAndHotReloadActiveScript(
    const std::string& newCode,
    ScriptReloadStats* outStats) {
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();

    if (!activeScriptPath_.empty()) {
        (void)WriteFileUtf8(activeScriptPath_, newCode);
        scriptBuffersByPath_[activeScriptPath_.generic_string()] = newCode;
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeScriptPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(rel.generic_string());
        }
        (void)assetDb_.ScanWorkspace();
    }

    std::string activeExt = activeScriptPath_.extension().string();
    for (char& ch : activeExt) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const bool isActiveCSharp = (activeExt == ".cs");

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!activeScriptPath_.empty() && !isActiveCSharp) {
        const auto diags = langBridge_.OpenOrUpdateDocument(activeScriptPath_.generic_string(), newCode);
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDiagnostics");
            for (const auto& d : diags) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddDiagnostic",
                    {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(2)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
            }
        }
    }

    if (isActiveCSharp) {
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (outStats) *outStats = ScriptReloadStats{};
        AppendConsoleLog(ConsoleSeverity::Info, "Code", "Saved C# script: " + activeScriptPath_.filename().string());
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        if (activeEditorMode_ == EditorContextMode::Script) {
            SyncScriptContextInspectorToUi();
        }
        SyncStatusBarToUi();
        return true;
    }

    auto sources = GatherProjectScriptsAndGraphs();
    if (activeScriptPath_.empty()) {
        sources.push_back(realscript::compiler::SourceFile{"inline_live.rs", newCode});
    }
    lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(sources);
    if (HasExternalRuntimeConnected()) {
        lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(sources);
    }
    RegisterScriptTypesIntoSchemaRegistry();
    if (outStats) *outStats = lastReloadStats_;

    if (wasWatching) assetDb_.StartBackgroundWatcher();

    for (const auto& d : lastReloadStats_.diagnostics) {
        AppendConsoleLog(ConsoleSeverity::Error, "HotReload", d);
    }

    const std::string msg = lastReloadStats_.succeeded
        ? ("[HotReload OK] " + std::to_string(lastReloadStats_.updatedInstances) +
           " instances migrated in " + std::to_string(static_cast<int>(lastReloadStats_.compileAndReloadMs)) + " ms")
        : ("[HotReload Failed] " + (lastReloadStats_.diagnostics.empty() ? std::string("compile error") : lastReloadStats_.diagnostics.front()));
    AppendConsoleLog(lastReloadStats_.succeeded ? ConsoleSeverity::Info : ConsoleSeverity::Error, "HotReload", msg);

    RefreshDebugProgramBinding();
    xamlLanguageService_.RebuildSchema(AEROGUI_STDLIB_DIR, config_.studioRootDir, assetDb_.ProjectRoot());
    xamlLanguageService_.IngestProjectScriptsMap(scriptBuffersByPath_);
    ScanAndLoadEditorPlugins();
    (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterHotReload);
    RefreshGitStatus();
    SyncAssetBrowserToUi();
    SyncInspectorToUi();
    RenderGameViewportAndPublishTexture();
    SyncStatusBarToUi();
    return lastReloadStats_.succeeded;
}

bool StudioWorkbenchSession::SaveActiveXaml(const std::string& newXaml, std::string* outError) {
    if (activeXamlPath_.empty()) {
        if (outError) *outError = "No active XAML path";
        return false;
    }

    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    const bool written = WriteFileUtf8(activeXamlPath_, newXaml);
    std::string relXaml = activeXamlPath_.filename().string();
    if (written) {
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) {
                relXaml = rel.generic_string();
                sessionModifiedRelPaths_.insert(relXaml);
            }
        }
        (void)assetDb_.ScanWorkspace();
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();

    if (!written) {
        if (outError) *outError = "Failed to write XAML file: " + activeXamlPath_.generic_string();
        AppendConsoleLog(ConsoleSeverity::Error, "XAML", "Failed to save " + activeXamlPath_.filename().string());
        return false;
    }

    std::string parseErr;
    const bool parsedOk = xamlController_.LoadSource(newXaml, &parseErr);
    if (!parsedOk && outError) *outError = parseErr;
    {
        const std::string xKey = activeXamlPath_.generic_string();
        xamlBuffersByPath_[xKey] = newXaml;
        xamlSavedBuffersByPath_[xKey] = newXaml;
    }

    UpdateUiPreviewRunnerContext();
    if (ActiveRuntimeBridge().IsRunning()) {
        (void)ActiveRuntimeBridge().HotReloadXaml(relXaml, newXaml, nullptr);
        RenderGameViewportAndPublishTexture();
    }

    SyncXamlDesignerToUi(true);
    RefreshGitStatus();
    SyncAssetBrowserToUi();
    SyncGameViewportHudToUi();
    AppendConsoleLog(
        parsedOk ? ConsoleSeverity::Info : ConsoleSeverity::Warn,
        "XAML",
        parsedOk
            ? ("Saved & reloaded XAML: " + activeXamlPath_.filename().string())
            : ("Saved XAML with parse warning: " + parseErr));
    SyncStatusBarToUi();
    return true;
}

std::filesystem::path StudioWorkbenchSession::ProjectSettingsFilePath() const {
    if (!projectSettingsPath_.empty()) return projectSettingsPath_;
    if (!assetDb_.ProjectRoot().empty()) return assetDb_.ProjectRoot() / "project.aeroproj";
    return {};
}

std::filesystem::path StudioWorkbenchSession::OfpaSceneDirPath() const {
    if (activeScenePath_.empty()) return {};
    return activeScenePath_.parent_path() / (activeScenePath_.stem().string() + "_ofpa");
}

bool StudioWorkbenchSession::SaveProjectSettings(std::string* outError) {
    const std::filesystem::path target = ProjectSettingsFilePath();
    if (target.empty()) {
        if (outError) *outError = "No open project directory for project.aeroproj";
        return false;
    }
    projectSettingsPath_ = target;
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    const bool ok = projectSettings_.SaveToFile(target, outError);
    if (wasWatching) assetDb_.StartBackgroundWatcher();
    if (ok) {
        AppendConsoleLog(ConsoleSeverity::Info, "ProjectSettings",
            "Saved " + target.filename().string() +
            (projectSettings_.useTextOfpaShards ? " (Text-OFPA Shards ON)" : " (Monolithic .ascene)"));
        SyncProjectSettingsToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::CreateProjectFromTemplateAndOpen(
    const std::filesystem::path& destDir,
    std::string_view name,
    TemplateKind kind,
    std::string* outError) {
    std::filesystem::path createdProjPath;
    if (!projectHub_.CreateProjectFromTemplate(destDir, name, kind, &createdProjPath, outError)) {
        return false;
    }
    return OpenProject(destDir, outError);
}

void StudioWorkbenchSession::RefreshGitStatus() {
    if (assetDb_.ProjectRoot().empty()) {
        lastGitStatus_ = {};
        return;
    }
    lastGitStatus_ = gitScanner_.ScanDirectory(assetDb_.ProjectRoot(), &fsTimestampBaseline_);
    for (const auto& rel : sessionModifiedRelPaths_) {
        if (lastGitStatus_.StatusFor(rel) == VcsFileStatus::Clean) {
            lastGitStatus_.statusByRelativePath[rel] = VcsFileStatus::Modified;
        }
    }
}

bool StudioWorkbenchSession::SaveActiveScene(std::string* outError) {
    if (activeScenePath_.empty()) {
        if (!activeXamlPath_.empty()) {
            return SaveActiveXaml(xamlController_.SourceText(), outError);
        }
        if (outError) *outError = "No active scene/document path";
        return false;
    }
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    bool ok = schemaDoc_.SaveToFile(activeScenePath_, outError);
    if (ok && projectSettings_.useTextOfpaShards) {
        const std::filesystem::path ofpaDir = OfpaSceneDirPath();
        ok = schemaDoc_.SaveShardedDirectory(ofpaDir, outError);
    }
    if (ok) {
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeScenePath_, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(rel.generic_string());
        }
        (void)assetDb_.ScanWorkspace();
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();

    if (ok) {
        transactionBus_.BreakCoalesceChain();
        autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
        autoSave_.DiscardRecovery();
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Scene",
            std::string(projectSettings_.useTextOfpaShards ? "[Saved OFPA] " : "[Saved] ") +
            activeScenePath_.filename().string());
        SyncAutoSaveToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnSceneSaved);
    }
    return ok;
}

std::string StudioWorkbenchSession::ResolveScriptTypeForAssetPath(std::string_view relPath) const {
    const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
    if (!rec || rec->kind != AssetKind::RealScript) return {};
    const std::string code = ReadFileUtf8(rec->absolutePath);
    std::string modName;
    std::string clsName;
    std::size_t pos = 0;
    while (pos < code.size()) {
        const std::size_t nl = code.find('\n', pos);
        std::string line = code.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = (nl == std::string::npos) ? code.size() : nl + 1u;
        const std::size_t modPos = line.find("module ");
        if (modName.empty() && modPos != std::string::npos) {
            std::string rest = line.substr(modPos + 7u);
            const std::size_t semi = rest.find(';');
            if (semi != std::string::npos) rest = rest.substr(0, semi);
            for (char c : rest) {
                if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_') modName.push_back(c);
            }
        }
        const std::size_t clsPos = line.find("class ");
        if (clsName.empty() && clsPos != std::string::npos) {
            std::string rest = line.substr(clsPos + 6u);
            std::size_t i = 0;
            while (i < rest.size() && std::isspace(static_cast<unsigned char>(rest[i]))) ++i;
            while (i < rest.size() && (std::isalnum(static_cast<unsigned char>(rest[i])) || rest[i] == '_')) {
                clsName.push_back(rest[i]);
                ++i;
            }
        }
        if (!clsName.empty()) break;
    }
    if (clsName.empty()) {
        clsName = rec->absolutePath.stem().string();
    }
    const std::string candidateColon = modName.empty() ? clsName : (modName + "::" + clsName);
    const std::string candidateDot = modName.empty() ? clsName : (modName + "." + clsName);
    const auto& avail = uiPreviewRunner_->AvailableScriptTypes();
    for (const auto& t : avail) {
        if (t == candidateColon || t == candidateDot || t == clsName) return t;
    }
    for (const auto& t : avail) {
        if ((t.size() > clsName.size() + 2u &&
             t.compare(t.size() - clsName.size() - 2u, clsName.size() + 2u, "::" + clsName) == 0) ||
            (t.size() > clsName.size() + 1u &&
             t.compare(t.size() - clsName.size() - 1u, clsName.size() + 1u, "." + clsName) == 0)) {
            return t;
        }
    }
    return {};
}

void StudioWorkbenchSession::UnregisterCachedAssetThumbnails() {
    for (const auto& uri : registeredThumbUris_) {
        appHost_.UnregisterExternalViewportTexture(uri);
    }
    registeredThumbUris_.clear();
}

void StudioWorkbenchSession::SyncAssetBrowserToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAssetFolders");
    for (const auto& folder : assetDb_.AllFolders()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAssetFolder",
            {aero::UnifiedValue{aero::StringValue{std::string_view{folder}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitAssetFolders");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAssets");
    const auto all = assetDb_.AllAssets();
    for (const auto& rec : all) {
        std::string kindTag = "Asset";
        switch (rec.kind) {
            case AssetKind::Scene: kindTag = (rec.relativePath.find("prefab") != std::string::npos) ? "Prefab" : "Scene"; break;
            case AssetKind::RealScript: kindTag = "Script"; break;
            case AssetKind::Xaml: kindTag = "XAML"; break;
            case AssetKind::StateGraph: kindTag = "Graph"; break;
            case AssetKind::Texture: kindTag = "Tex"; break;
            case AssetKind::MeshGltf: kindTag = "glTF"; break;
            case AssetKind::Audio: kindTag = "Audio"; break;
            case AssetKind::Data: kindTag = "Data"; break;
            case AssetKind::Material: kindTag = "Material"; break;
            case AssetKind::Sequencer: kindTag = "Seq"; break;
            case AssetKind::Custom: kindTag = "Custom"; break;
            default: break;
        }
        const bool isPrefab = (rec.kind == AssetKind::Scene);
        const std::string vcsBadge = VcsBadgeForStatus(lastGitStatus_.StatusFor(rec.relativePath));
        const std::string guidStr = rec.guid.toString();
        std::string thumbUri;
        std::uint32_t tw = 0u, th = 0u;
        std::vector<std::uint8_t> rgba;
        if (assetDb_.LoadThumbnailRgba(rec.guid, tw, th, rgba) && tw > 0u && th > 0u && !rgba.empty()) {
            thumbUri = "thumb://" + guidStr;
            if (PublishCpuRgbaTexture(appHost_, thumbUri, tw, th, std::move(rgba))) {
                if (std::find(registeredThumbUris_.begin(), registeredThumbUris_.end(), thumbUri) == registeredThumbUris_.end()) {
                    registeredThumbUris_.push_back(thumbUri);
                }
            } else {
                thumbUri.clear();
            }
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAssetEx",
            {aero::UnifiedValue{aero::StringValue{std::string_view{rec.relativePath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{kindTag}}},
             aero::UnifiedValue{isPrefab},
             aero::UnifiedValue{aero::StringValue{std::string_view{vcsBadge}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{guidStr}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{thumbUri}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitAssets");

    std::string isoPath;
    if (assetDb_.IsInPrefabIsolation()) {
        if (const auto* isoRec = assetDb_.FindByGuid(assetDb_.IsolatedPrefabGuid())) {
            isoPath = isoRec->relativePath;
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetPrefabIsolationBanner",
        {aero::UnifiedValue{assetDb_.IsInPrefabIsolation()},
         aero::UnifiedValue{aero::StringValue{std::string_view{isoPath}}}});
}

void StudioWorkbenchSession::SyncProjectHubToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearRecentProjects");
    for (const auto& r : projectHub_.RecentProjects()) {
        const std::string dirStr = r.projectDir.generic_string();
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddRecentProject",
            {aero::UnifiedValue{aero::StringValue{std::string_view{r.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{dirStr}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitRecentProjects");
}

void StudioWorkbenchSession::SyncProjectSettingsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetProjectSettings",
        {aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.projectName}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.startupScenePath}}},
         aero::UnifiedValue{projectSettings_.useTextOfpaShards},
         aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.defaultRenderMode}}}});

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearProjectInputBindings");
    for (const auto& act : projectSettings_.inputActions) {
        std::string keysCsv;
        for (std::size_t i = 0; i < act.keys.size(); ++i) {
            if (i > 0) keysCsv += ", ";
            keysCsv += act.keys[i];
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddProjectInputBinding",
            {aero::UnifiedValue{aero::StringValue{std::string_view{act.actionName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{keysCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{act.axisName}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitProjectInputBindings");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearPhysicsLayers");
    for (std::size_t i = 0; i < 8u && i < PhysicsLayerConfig::kMaxLayers; ++i) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddPhysicsLayer",
            {aero::UnifiedValue{static_cast<std::int64_t>(i)},
             aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.physicsLayers.layerNames[i]}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitPhysicsLayers");
}

void StudioWorkbenchSession::ClearInspectedAsset() {
    audioPreviewPlaying_ = false;
    inspectedAssetKind_ = InspectedAssetKind::None;
    inspectedAssetPath_.clear();
    inspectorShowingAsset_ = false;
    inspectorShowingGraphNode_ = false;
    activeTextureImport_ = TextureImportSettings{};
    activeTextureW_ = 0u;
    activeTextureH_ = 0u;
    activeTextureFormat_ = "RGBA8";
    activeTextureLoaded_ = false;
    activeTextureRgba_.clear();
    activeAudioPeaks_.clear();
    activeAudioSampleRate_ = 0u;
    activeAudioChannels_ = 0u;
    activeAudioFrameCount_ = 0u;
    activeAudioDurationSec_ = 0.0;
    activeAudioLoaded_ = false;
    activeGltfStats_ = GltfInspectStats{};
    activeGltfLoaded_ = false;
    activeAssetPreviewRgba_.clear();
    activeAssetPreviewW_ = 0u;
    activeAssetPreviewH_ = 0u;
}

void StudioWorkbenchSession::ShowEntityInspectorMode() {
    inspectorShowingAsset_ = false;
    inspectorShowingGraphNode_ = false;
    inspectedAssetKind_ = InspectedAssetKind::None;
    inspectedAssetPath_.clear();
    activeEditorMode_ = EditorContextMode::Scene;
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
    }
    SyncInspectorToUi();
}

bool StudioWorkbenchSession::InspectAsset(std::string_view relPath) {
    if (relPath.empty()) return false;
    const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
    if (!rec) {
        AppendConsoleLog(ConsoleSeverity::Error, "Assets", "Asset not found: " + std::string(relPath));
        return false;
    }
    const AssetRecord recCopy = *rec;
    rec = nullptr;

    bridge::AssetPreviewOutput preview{};
    std::string err;
    if (!previewRegistry_.InspectAsset(recCopy.absolutePath, recCopy.relativePath, preview, &err)) {
        AppendConsoleLog(ConsoleSeverity::Error, "AssetPreview",
            err.empty() ? ("Failed to inspect asset: " + recCopy.relativePath) : err);
        return false;
    }

    audioPreviewPlaying_ = false;
    activeAssetPreviewRgba_ = preview.previewRgba;
    activeAssetPreviewW_ = preview.pixelWidth;
    activeAssetPreviewH_ = preview.pixelHeight;

    if (recCopy.kind == AssetKind::Texture) {
        bridge::StudioImageData img{};
        if (!bridge::StudioImageLoader::LoadRgbaFromFile(recCopy.absolutePath, img, &err) || !img.Valid()) {
            return false;
        }
        activeTextureW_ = img.width;
        activeTextureH_ = img.height;
        activeTextureFormat_ = "RGBA8";
        activeTextureRgba_ = std::move(img.rgba);
        activeTextureLoaded_ = true;

        activeTextureImport_ = TextureImportSettings{};
        std::filesystem::path importPath = recCopy.absolutePath;
        importPath += ".import";
        (void)SpriteSheetSlicer::LoadTextureImportSidecar(importPath, activeTextureImport_, nullptr);
        if (activeTextureImport_.guid.empty()) activeTextureImport_.guid = recCopy.guid.toString();
        if (activeTextureImport_.importer.empty()) activeTextureImport_.importer = "texture2d";
        if (activeTextureImport_.texW <= 0) activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        if (activeTextureImport_.texH <= 0) activeTextureImport_.texH = static_cast<int>(activeTextureH_);

        inspectedAssetKind_ = InspectedAssetKind::Texture;
    } else if (recCopy.kind == AssetKind::Audio) {
        activeAudioSampleRate_ = 44100u;
        activeAudioChannels_ = 2u;
        activeAudioFrameCount_ = 0u;
        activeAudioDurationSec_ = 0.0;
        for (const auto& [k, v] : preview.metadataRows) {
            if (k == "SampleRate") activeAudioSampleRate_ = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
            else if (k == "Channels") activeAudioChannels_ = static_cast<std::uint16_t>(std::strtoul(v.c_str(), nullptr, 10));
            else if (k == "Frames") activeAudioFrameCount_ = static_cast<std::uint64_t>(std::strtoull(v.c_str(), nullptr, 10));
            else if (k == "Duration") activeAudioDurationSec_ = std::strtod(v.c_str(), nullptr);
        }
        activeAudioPeaks_.assign(64u, 0.35f);
        activeAudioLoaded_ = true;
        inspectedAssetKind_ = InspectedAssetKind::Audio;
    } else if (recCopy.kind == AssetKind::MeshGltf) {
        activeGltfStats_ = GltfInspectStats{};
        for (const auto& [k, v] : preview.metadataRows) {
            if (k == "Meshes") activeGltfStats_.meshCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
            else if (k == "Nodes") activeGltfStats_.nodeCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
            else if (k == "Materials") activeGltfStats_.materialCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
            else if (k == "Textures") activeGltfStats_.textureCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
        }
        if (activeGltfStats_.meshCount == 0u) activeGltfStats_.meshCount = 1u;
        activeGltfLoaded_ = true;
        inspectedAssetKind_ = InspectedAssetKind::MeshGltf;
    } else if (recCopy.kind == AssetKind::Material) {
        inspectedAssetKind_ = InspectedAssetKind::Material;
    } else {
        return false;
    }

    inspectedAssetPath_ = recCopy.relativePath;
    inspectorShowingAsset_ = true;
    inspectorShowingGraphNode_ = false;
    activeEditorMode_ = EditorContextMode::AssetPreview;
    RenderAssetPreviewAndPublishTexture();
    SyncAssetInspectorToUi();
    AppendConsoleLog(ConsoleSeverity::Info, "AssetPreview", "Inspected asset: " + recCopy.relativePath);
    return true;
}

void StudioWorkbenchSession::RenderAssetPreviewAndPublishTexture() {
    if (!inspectorShowingAsset_) return;
    if (inspectedAssetKind_ == InspectedAssetKind::Texture && activeTextureLoaded_ && !activeTextureRgba_.empty()) {
        (void)PublishCpuRgbaTexture(appHost_, "viewport://asset_preview", activeTextureW_, activeTextureH_, activeTextureRgba_);
    } else if (!activeAssetPreviewRgba_.empty() && activeAssetPreviewW_ > 0u && activeAssetPreviewH_ > 0u) {
        (void)PublishCpuRgbaTexture(appHost_, "viewport://asset_preview", activeAssetPreviewW_, activeAssetPreviewH_, activeAssetPreviewRgba_);
    }
}

void StudioWorkbenchSession::SyncAssetInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    if (!inspectorShowingAsset_ || inspectedAssetKind_ == InspectedAssetKind::None) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
        return;
    }

    if (inspectedAssetKind_ == InspectedAssetKind::Material) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetMaterialInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{std::filesystem::path(inspectedAssetPath_).stem().string()}}},
             aero::UnifiedValue{aero::FloatValue{0.8f}},
             aero::UnifiedValue{aero::FloatValue{0.8f}},
             aero::UnifiedValue{aero::FloatValue{0.85f}},
             aero::UnifiedValue{aero::FloatValue{1.0f}},
             aero::UnifiedValue{aero::FloatValue{0.2f}},
             aero::UnifiedValue{aero::FloatValue{0.4f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{false},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{false}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearMaterialShaderParams");
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostShowAssetInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Material"}}}});
    } else if (inspectedAssetKind_ == InspectedAssetKind::Texture) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetTextureInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTextureW_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTextureH_)},
             aero::UnifiedValue{aero::StringValue{std::string_view{activeTextureFormat_}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{activeTextureImport_.filter}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{activeTextureImport_.wrap}}},
             aero::UnifiedValue{activeTextureImport_.srgb},
             aero::UnifiedValue{aero::FloatValue{activeTextureImport_.pixelsPerUnit}}});

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearTextureSlices");
        for (const auto& sl : activeTextureImport_.slices) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddTextureSlice",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sl.name}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(sl.pxX)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sl.pxY)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sl.pxW)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sl.pxH)},
                 aero::UnifiedValue{aero::FloatValue{sl.u0}},
                 aero::UnifiedValue{aero::FloatValue{sl.v0}},
                 aero::UnifiedValue{aero::FloatValue{sl.u1}},
                 aero::UnifiedValue{aero::FloatValue{sl.v1}}});
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostShowAssetInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Texture"}}}});
    } else if (inspectedAssetKind_ == InspectedAssetKind::Audio) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetAudioInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{static_cast<std::int64_t>(activeAudioSampleRate_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeAudioChannels_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeAudioFrameCount_)},
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(activeAudioDurationSec_)}},
             aero::UnifiedValue{audioPreviewPlaying_}});

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAudioPeaks");
        for (float pk : activeAudioPeaks_) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddAudioPeak",
                {aero::UnifiedValue{aero::FloatValue{pk}}});
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitAudioWaveform");
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostShowAssetInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Audio"}}}});
    } else if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf) {
        char boundsBuf[160];
        std::snprintf(boundsBuf, sizeof(boundsBuf),
            "[%.2f, %.2f, %.2f] .. [%.2f, %.2f, %.2f]",
            activeGltfStats_.boundsMin[0], activeGltfStats_.boundsMin[1], activeGltfStats_.boundsMin[2],
            activeGltfStats_.boundsMax[0], activeGltfStats_.boundsMax[1], activeGltfStats_.boundsMax[2]);
        std::string namesSummary;
        for (std::size_t i = 0; i < activeGltfStats_.meshNames.size() && i < 6u; ++i) {
            if (i > 0u) namesSummary += ", ";
            namesSummary += activeGltfStats_.meshNames[i];
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGltfInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.meshCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.nodeCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.materialCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.textureCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.vertexCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.triangleCount)},
             aero::UnifiedValue{aero::StringValue{std::string_view{boundsBuf}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{namesSummary}}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostShowAssetInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"MeshGltf"}}}});
    }
}

} // namespace aero_studio
