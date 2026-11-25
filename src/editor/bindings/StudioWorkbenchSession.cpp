#include "aero_studio/bindings/StudioWorkbenchSession.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

namespace aero_studio {

namespace {

[[nodiscard]] std::string ReadFileUtf8(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool WriteFileUtf8(const std::filesystem::path& path, std::string_view text) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return out.good();
}

aero::AeroAppHostConfig BuildHostConfig(const WorkbenchConfig& cfg) {
    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = cfg.windowWidth;
    hc.viewportHeight = cfg.windowHeight;
    hc.headless = cfg.headless;
    hc.preferSoftwareRasterizer = cfg.preferSoftwareRasterizer;
    hc.enableHighDpi = cfg.enableHighDpi;
    hc.dpiScale = cfg.dpiScale;
    hc.assetSearchDirs.push_back((cfg.studioRootDir / "ui").generic_string());
    hc.windowTitle = "AeroStudio — Self-Hosted RealScript + AeroGUI2 Engine & Workbench";
    return hc;
}

[[nodiscard]] bool ReadHostStringMember(
    const aero::AeroAppHost& host,
    aero::ObjectRef obj,
    std::string_view memberName,
    std::string& outStr) {
    aero::UnifiedValue v{};
    if (!host.ReadScriptMember(obj, memberName, v)) return false;
    if (const auto* sp = std::get_if<std::string>(&v)) {
        outStr = *sp;
        return true;
    }
    if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
        ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
        if (const auto sv = host.Domains().stringViewAcrossDomains(*ref)) {
            outStr.assign(sv->data(), sv->size());
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool ReadUnifiedValueString(
    const aero::AeroAppHost& host,
    const aero::UnifiedValue& v,
    std::string& outStr) {
    if (const auto* sp = std::get_if<std::string>(&v)) {
        outStr = *sp;
        return true;
    }
    if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
        ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
        if (const auto sv = host.Domains().stringViewAcrossDomains(*ref)) {
            outStr.assign(sv->data(), sv->size());
            return true;
        }
    }
    return false;
}

[[nodiscard]] aero::VisualNodeId ResolveScriptElementVisualNode(
    const aero::AeroAppHost& host,
    aero::ObjectRef rootObj,
    std::string_view memberName) {
    if (!rootObj.valid()) return {};
    aero::UnifiedValue vpObjVal{};
    if (!host.ReadScriptMember(rootObj, memberName, vpObjVal)) return {};
    const auto* vpRef = std::get_if<aero::ObjectRef>(&vpObjVal);
    if (!vpRef || !vpRef->valid()) return {};
    aero::UnifiedValue vpHandleVal{};
    aero::NativeHandle vpNh{};
    if (host.ReadScriptMember(*vpRef, "__nativeHandle", vpHandleVal) &&
        vpHandleVal.tryGetNativeHandle(vpNh)) {
        return host.World().ResolveHandle(vpNh);
    }
    return {};
}

class ReparentEntityCommand final : public IEditorCommand {
public:
    ReparentEntityCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        std::uint64_t newParentId)
        : doc_(doc), entityId_(entityId), newParentId_(newParentId) {}

    bool Execute() override {
        const auto* ent = doc_.FindEntity(entityId_);
        if (!ent) return false;
        if (!capturedOld_) {
            oldParentId_ = ent->parentId;
            capturedOld_ = true;
        }
        return doc_.ReparentEntity(entityId_, newParentId_);
    }

    void Undo() override {
        if (capturedOld_) {
            (void)doc_.ReparentEntity(entityId_, oldParentId_);
        }
    }

    [[nodiscard]] std::string Description() const override {
        return "Reparent Entity " + std::to_string(entityId_);
    }

private:
    aero_engine::SceneDocument& doc_;
    std::uint64_t entityId_ = 0u;
    std::uint64_t oldParentId_ = 0u;
    std::uint64_t newParentId_ = 0u;
    bool capturedOld_ = false;
};

class EntityRecordSnapshotCommand final : public IEditorCommand {
public:
    EntityRecordSnapshotCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        aero_engine::EntityRecord afterRecord,
        std::string description,
        std::string mergeKey = {})
        : doc_(doc),
          entityId_(entityId),
          afterRecord_(std::move(afterRecord)),
          description_(std::move(description)),
          mergeKey_(std::move(mergeKey)) {}

    bool Execute() override {
        auto* ent = doc_.FindEntity(entityId_);
        if (!ent) return false;
        if (!capturedBefore_) {
            beforeRecord_ = *ent;
            capturedBefore_ = true;
        }
        *ent = afterRecord_;
        return true;
    }

    void Undo() override {
        if (!capturedBefore_) return;
        if (auto* ent = doc_.FindEntity(entityId_)) {
            *ent = beforeRecord_;
        }
    }

    [[nodiscard]] std::string Description() const override { return description_; }
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }

    bool TryMergeWith(const IEditorCommand& newerCmd) override {
        if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) return false;
        const auto* other = dynamic_cast<const EntityRecordSnapshotCommand*>(&newerCmd);
        if (!other || other->entityId_ != entityId_) return false;
        afterRecord_ = other->afterRecord_;
        if (auto* ent = doc_.FindEntity(entityId_)) {
            *ent = afterRecord_;
        }
        return true;
    }

private:
    aero_engine::SceneDocument& doc_;
    std::uint64_t entityId_ = 0u;
    aero_engine::EntityRecord beforeRecord_{};
    aero_engine::EntityRecord afterRecord_{};
    bool capturedBefore_ = false;
    std::string description_;
    std::string mergeKey_;
};

[[nodiscard]] std::string FlattenSingleLine(std::string s) {
    for (char& c : s) {
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
    }
    return s;
}

} // namespace

StudioWorkbenchSession::StudioWorkbenchSession(const WorkbenchConfig& config)
    : config_(config),
      appHost_(BuildHostConfig(config)),
      pie_(std::make_unique<PieSessionController>(activeScene_, transactionBus_, assetDb_)),
      xamlDesigner_(transactionBus_),
      profiler_(600u),
      tearOff_(config.stdlibDllPath, config.studioRootDir / ".aerocache", config.headless, config.enableHighDpi, config.dpiScale),
      packager_(assetDb_) {
    realscript::game::GameApi stubApi;
    aero_engine::RegisterEngineScriptBindings(stubApi);
    langBridge_.InjectEngineAmbientStubs(stubApi);
}

StudioWorkbenchSession::~StudioWorkbenchSession() {
    if (!config_.headless || layoutDirty_) {
        if (!assetDb_.ProjectRoot().empty() && appHost_.RootScriptObject().valid()) {
            (void)SaveDockLayout();
        }
    }
    assetDb_.StopBackgroundWatcher();
    sceneViewportNodeId_ = aero::VisualNodeId{};
    gameViewportNodeId_ = aero::VisualNodeId{};
    appHost_.UnregisterExternalViewportTexture("viewport://scene_main");
    appHost_.UnregisterExternalViewportTexture("viewport://game_main");
    gameViewportRhi_.Shutdown();
    viewportRhi_.Shutdown();
    cursorManager_.Detach();
    appHost_.Shutdown();
}

bool StudioWorkbenchSession::InitializeUI(std::string* outError) {
    sceneViewportNodeId_ = aero::VisualNodeId{};
    gameViewportNodeId_ = aero::VisualNodeId{};
    if (!appHost_.InitializeRuntime()) {
        if (outError) *outError = "AeroAppHost runtime init failed: " + appHost_.LastError();
        return false;
    }
    lastObservedDpiScale_ = appHost_.WindowHost().DpiScale();
    if (!config_.headless) {
        (void)cursorManager_.AttachToCurrentWglWindow();
    }

#ifdef _WIN32
    if (!config_.headless && config_.loadSystemFonts && appHost_.ResourceStore()) {
        auto& fonts = appHost_.ResourceStore()->Fonts();
        auto tryLoadFont = [&](const char* path, const char* family, bool setDefault) {
            std::error_code ec;
            if (std::filesystem::exists(path, ec)) {
                (void)fonts.LoadTrueTypeFontFromFile(path, family, setDefault, nullptr);
            }
        };
        tryLoadFont("C:/Windows/Fonts/segoeui.ttf", "Segoe UI", true);
        tryLoadFont("C:/Windows/Fonts/simhei.ttf", "SimHei", false);
        tryLoadFont("C:/Windows/Fonts/arial.ttf", "Arial", false);
    }
#endif

    const bool wantGlFbo =
        (config_.rhiBackend == RhiBackendPreference::OpenGL33) ||
        (config_.rhiBackend == RhiBackendPreference::Auto && !config_.headless && !config_.preferSoftwareRasterizer);
    viewportRhi_.Initialize(config_.sceneViewportWidth, config_.sceneViewportHeight, wantGlFbo);
    gameViewportRhi_.Initialize(config_.sceneViewportWidth, config_.sceneViewportHeight, wantGlFbo);

    const std::filesystem::path xamlPath = config_.studioRootDir / "ui" / "StudioShell.xaml";
    const std::filesystem::path rsPath = config_.studioRootDir / "ui" / "StudioShell.rs";

    aero::AeroV3CompileInput input{};
    input.includeStdlib = true;
    input.useStdlibDll = true;
    input.stdlibDllPath = config_.stdlibDllPath.string();
    input.treeShakeStdlib = false;
    input.optimizeBytecode = false;
    input.allowDiskCache = true;
    input.cacheDir = (config_.studioRootDir / ".aerocache").generic_string();
    input.resourceSearchRoot = (config_.studioRootDir / "ui").generic_string();
    input.xamlPath = xamlPath.generic_string();
    input.xamlContent = ReadFileUtf8(xamlPath);
    input.scriptSources.push_back(aero::SourceFile{rsPath.generic_string(), ReadFileUtf8(rsPath)});

    if (!appHost_.CompileAndLoad(input, outError)) {
        return false;
    }
    cursorManager_.RebuildTypeMap(appHost_);

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    sceneViewportNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "SceneViewport");
    gameViewportNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "GameViewport");

    activeSequencerClip_ = aero_engine::SequencerClip{};
    activeSequencerClip_.SetName("MainTimeline");
    activeSequencerClip_.SetDuration(2.0);
    activeSequencerClip_.SetLooping(true);
    sequencer_.SetClip(&activeSequencerClip_);

    if (!config_.initialLanguage.empty() && config_.initialLanguage != "en") {
        (void)SetLanguage(config_.initialLanguage);
    }

    if (!config_.headless) {
        std::error_code ec;
        const auto startupLayout = config_.studioRootDir / ".aerocache" / "layout.cfg";
        if (std::filesystem::exists(startupLayout, ec)) {
            (void)RestoreDockLayout(startupLayout);
        }
    }

    AppendConsoleLog(ConsoleSeverity::Info, "AeroStudio", "Initialized dual-domain workbench.");
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    RenderGameViewportAndPublishTexture();
    appHost_.StepFrame(0.016f, true);
    return true;
}

std::vector<realscript::compiler::SourceFile> StudioWorkbenchSession::GatherProjectScriptsAndGraphs() {
    std::vector<realscript::compiler::SourceFile> sources;

    // 1. Deterministically compile any .agraph State Machine assets into in-memory .g.rs units
    for (const auto& graphRec : assetDb_.AssetsOfKind(AssetKind::StateGraph)) {
        StateGraphDocument graphDoc;
        if (graphDoc.ParseFromText(ReadFileUtf8(graphRec.absolutePath), nullptr)) {
            sources.push_back(realscript::compiler::SourceFile{
                graphRec.relativePath + ".g.rs",
                graphDoc.EmitRealScriptCode()});
        }
    }

    // 2. Gather all .rs gameplay/tool scripts in project
    for (const auto& rsRec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
        sources.push_back(realscript::compiler::SourceFile{
            rsRec.absolutePath.generic_string(),
            ReadFileUtf8(rsRec.absolutePath)});
    }
    return sources;
}

bool StudioWorkbenchSession::OpenProject(const std::filesystem::path& projectDir, std::string* outError) {
    assetDb_.StopBackgroundWatcher();
    if (!assetDb_.OpenProjectRoot(projectDir, outError)) {
        return false;
    }

    openScriptTabs_.clear();
    scriptBuffersByPath_.clear();
    activeScriptPath_.clear();
    activeXamlPath_.clear();
    activeGraphPath_.clear();
    selectedEntityIds_.clear();
    selectedEntityId_ = 0u;
    drainedPlayLogCount_ = 0u;
    drainedEditToolLogCount_ = 0u;
    lastDrainedToolTrap_.clear();
    layoutDirty_ = false;

    // Open primary scene (.ascene) — prefer scenes/ folder over prefabs/
    const auto scenes = assetDb_.AssetsOfKind(AssetKind::Scene);
    const AssetRecord* chosenScene = nullptr;
    for (const auto& s : scenes) {
        if (s.relativePath.find("prefab") == std::string::npos) {
            chosenScene = &s;
            break;
        }
    }
    if (!chosenScene && !scenes.empty()) {
        chosenScene = &scenes.front();
    }
    if (chosenScene) {
        activeScenePath_ = chosenScene->absolutePath;
        if (!activeScene_.LoadFromFile(activeScenePath_, outError)) {
            return false;
        }
    }

    // Configure initial camera from primary scene CameraComponent if present
    for (const auto& e : activeScene_.Entities()) {
        if (e.camera.has_value() && e.camera->isPrimary) {
            camera_.projection = e.camera->projection;
            camera_.fovDegrees = e.camera->fovDegrees;
            camera_.orthoHalfHeight = e.camera->orthoHalfHeight;
            camera_.position = e.localTransform.position;
            break;
        }
    }

    if (!activeScene_.Entities().empty()) {
        selectedEntityId_ = activeScene_.Entities().front().id;
        selectedEntityIds_ = {selectedEntityId_};
    }

    // Compile all .agraph + .rs scripts
    const auto allSources = GatherProjectScriptsAndGraphs();
    if (!allSources.empty()) {
        lastReloadStats_ = pie_->CompileOrHotReloadScripts(allSources);
        for (const auto& d : lastReloadStats_.diagnostics) {
            AppendConsoleLog(ConsoleSeverity::Error, "Compile", d);
        }
    }

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();

    // Populate CodeWorkbench with first .rs script + open tab + LanguageService diagnostics
    const auto scripts = assetDb_.AssetsOfKind(AssetKind::RealScript);
    if (!scripts.empty()) {
        OpenScriptInTab(scripts.front().absolutePath, false);
    } else {
        SyncScriptTabsToUi();
    }

    // Populate XAML Designer with first .xaml HUD asset if present
    const auto xamls = assetDb_.AssetsOfKind(AssetKind::Xaml);
    if (!xamls.empty()) {
        activeXamlPath_ = xamls.front().absolutePath;
        const std::string xamlText = ReadFileUtf8(activeXamlPath_);
        (void)xamlDesigner_.LoadSource(xamlText, nullptr);
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{xamlText}}}});
        }
    }

    // Populate NodeGraphCanvas with first .agraph state machine if present
    const auto graphs = assetDb_.AssetsOfKind(AssetKind::StateGraph);
    if (!graphs.empty() && rootObj.valid()) {
        activeGraphPath_ = graphs.front().absolutePath;
        StateGraphDocument gd;
        if (gd.ParseFromText(ReadFileUtf8(activeGraphPath_), nullptr)) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostClearStateGraph");
            for (const auto& st : gd.states) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddStateGraphNode",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{st.id}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{st.title}}},
                     aero::UnifiedValue{aero::FloatValue{st.x}},
                     aero::UnifiedValue{aero::FloatValue{st.y}}});
            }
            for (const auto& tr : gd.transitions) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddStateGraphLink",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{tr.fromStateId}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{tr.toStateId}}}});
            }
        }
    }

    // Restore project-specific dock layout if present
    {
        std::error_code ec;
        const auto projLayout = DefaultLayoutConfigPath();
        if (std::filesystem::exists(projLayout, ec)) {
            (void)RestoreDockLayout(projLayout);
        }
    }

    // Start async background file watcher for external edits
    assetDb_.StartBackgroundWatcher();

    AppendConsoleLog(ConsoleSeverity::Info, "Project", "Opened project: " + projectDir.filename().string() +
        " (" + std::to_string(activeScene_.Entities().size()) + " entities, " +
        std::to_string(assetDb_.AllAssets().size()) + " assets)");

    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncAssetBrowserToUi();
    SyncProfilerToUi();
    SyncSequencerToUi();
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
    SyncGameViewportHudToUi();
    SyncStatusBarToUi();
    RenderSceneViewportAndPublishTexture();
    RenderGameViewportAndPublishTexture();
    appHost_.StepFrame(0.016f, true);
    return true;
}

void StudioWorkbenchSession::AppendConsoleLog(ConsoleSeverity severity, std::string source, std::string message) {
    if (consoleEntries_.size() >= 500u) {
        consoleEntries_.erase(consoleEntries_.begin());
    }
    ConsoleLogEntry entry{};
    entry.severity = severity;
    entry.source = std::move(source);
    entry.message = std::move(message);
    entry.frame = frameCounter_;
    consoleEntries_.push_back(entry);

    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddConsoleEntry",
            {aero::UnifiedValue{static_cast<std::int64_t>(entry.severity)},
             aero::UnifiedValue{aero::StringValue{std::string_view{entry.source}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{entry.message}}}});
    }
}

void StudioWorkbenchSession::ClearConsoleLogs() {
    consoleEntries_.clear();
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearConsole");
    }
}

void StudioWorkbenchSession::DrainRuntimeDiagnosticsToConsole() {
    if (auto* pw = pie_->ActivePlayWorld()) {
        const auto& logs = pw->ConsoleLogs();
        while (drainedPlayLogCount_ < logs.size()) {
            const std::string& msg = logs[drainedPlayLogCount_++];
            ConsoleSeverity sev = ConsoleSeverity::Info;
            if (msg.find("ERR") != std::string::npos || msg.find("Error") != std::string::npos) sev = ConsoleSeverity::Error;
            else if (msg.find("WARN") != std::string::npos || msg.find("Warn") != std::string::npos) sev = ConsoleSeverity::Warn;
            AppendConsoleLog(sev, "PIE", msg);
        }
    }
    if (auto* ew = pie_->EditToolWorld()) {
        const auto& logs = ew->ConsoleLogs();
        while (drainedEditToolLogCount_ < logs.size()) {
            AppendConsoleLog(ConsoleSeverity::Info, "EditTool", logs[drainedEditToolLogCount_++]);
        }
    }
    const std::string& trap = pie_->LastToolTrapDiagnostic();
    if (!trap.empty() && trap != lastDrainedToolTrap_) {
        lastDrainedToolTrap_ = trap;
        AppendConsoleLog(ConsoleSeverity::Error, "ToolTrap", trap);
    }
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
        if (rec->kind == AssetKind::RealScript || rec->kind == AssetKind::StateGraph) {
            anyScriptOrGraph = true;
            if (!activeScriptPath_.empty() && std::filesystem::equivalent(rec->absolutePath, activeScriptPath_, ec)) {
                activeScriptChanged = true;
            }
        } else if (rec->kind == AssetKind::Xaml) {
            if (!activeXamlPath_.empty() && std::filesystem::equivalent(rec->absolutePath, activeXamlPath_, ec)) {
                activeXamlChanged = true;
            }
        } else if (rec->kind == AssetKind::Scene) {
            anySceneChanged = true;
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
        lastReloadStats_ = pie_->CompileOrHotReloadScripts(allSources);
        for (const auto& d : lastReloadStats_.diagnostics) {
            AppendConsoleLog(ConsoleSeverity::Error, "WatcherHotReload", d);
        }
        AppendConsoleLog(
            lastReloadStats_.succeeded ? ConsoleSeverity::Info : ConsoleSeverity::Error,
            "Watcher",
            lastReloadStats_.succeeded
                ? ("Auto hot-reloaded scripts (" + std::to_string(lastReloadStats_.updatedInstances) + " instances)")
                : "Auto hot-reload failed on disk change");
        SyncInspectorToUi();
    }

    if (activeXamlChanged) {
        const std::string diskXaml = ReadFileUtf8(activeXamlPath_);
        (void)xamlDesigner_.LoadSource(diskXaml, nullptr);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{diskXaml}}}});
        }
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

    // Persist current active script text in memory before switching tabs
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

    const auto diags = langBridge_.OpenOrUpdateDocument(key, code);
    if (rootObj.valid()) {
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
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}}});
        }
    }
    SyncScriptTabsToUi();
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

void StudioWorkbenchSession::SelectEntity(std::uint64_t entityId) {
    selectedEntityId_ = entityId;
    selectedEntityIds_.clear();
    if (entityId != 0u) {
        selectedEntityIds_.push_back(entityId);
    }
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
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
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
}

void StudioWorkbenchSession::SetSelectedEntities(std::vector<std::uint64_t> entityIds) {
    selectedEntityIds_.clear();
    for (const auto id : entityIds) {
        if (id != 0u && std::find(selectedEntityIds_.begin(), selectedEntityIds_.end(), id) == selectedEntityIds_.end()) {
            selectedEntityIds_.push_back(id);
        }
    }
    selectedEntityId_ = selectedEntityIds_.empty() ? 0u : selectedEntityIds_.back();
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
}

bool StudioWorkbenchSession::IsEntitySelected(std::uint64_t entityId) const noexcept {
    if (entityId == 0u) return false;
    return std::find(selectedEntityIds_.begin(), selectedEntityIds_.end(), entityId) != selectedEntityIds_.end();
}

bool StudioWorkbenchSession::ReparentEntity(std::uint64_t entityId, std::uint64_t newParentId) {
    auto cmd = std::make_unique<ReparentEntityCommand>(activeScene_, entityId, newParentId);
    if (!transactionBus_.Commit(std::move(cmd))) {
        return false;
    }
    transactionBus_.BreakCoalesceChain();
    AppendConsoleLog(ConsoleSeverity::Info, "Outliner",
        "Reparented entity #" + std::to_string(entityId) + " -> parent #" + std::to_string(newParentId));
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncStatusBarToUi();
    return true;
}

bool StudioWorkbenchSession::ExtractSelectedToPrefab(std::string_view prefabRelativePath) {
    if (selectedEntityId_ == 0u) return false;
    const auto* ent = activeScene_.FindEntity(selectedEntityId_);
    if (!ent) return false;

    std::string relPath(prefabRelativePath);
    if (relPath.empty()) {
        std::string safeName = ent->name;
        for (char& c : safeName) {
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') c = '_';
        }
        if (safeName.empty()) safeName = "Entity";
        relPath = "prefabs/" + safeName + "Prefab.ascene";
    }

    const std::string sceneBefore = activeScene_.SerializeToText();
    aero_engine::SceneDocument prefabDoc;
    if (!activeScene_.ExtractSubtreeToPrefab(selectedEntityId_, relPath, prefabDoc)) {
        return false;
    }
    const std::string sceneAfter = activeScene_.SerializeToText();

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

    // Register undoable scene replacement
    (void)activeScene_.ParseFromText(sceneBefore, nullptr);
    (void)transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Extract Subtree to Prefab " + relPath,
        sceneBefore,
        sceneAfter,
        [this](const std::string& text) {
            (void)activeScene_.ParseFromText(text, nullptr);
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
    std::vector<std::unique_ptr<IEditorCommand>> batch;
    batch.reserve(selectedEntityIds_.size());
    for (const auto id : selectedEntityIds_) {
        const auto* ent = activeScene_.FindEntity(id);
        if (!ent) continue;
        aero_engine::FloatVec3 nextPos = ent->localTransform.position;
        nextPos.x += dx;
        nextPos.y += dy;
        nextPos.z += dz;
        batch.push_back(std::make_unique<SetScenePropertyCommand>(
            activeScene_,
            id,
            0u,
            "Transform/Position",
            aero_engine::ScenePropertyValue(nextPos)));
    }
    if (batch.empty()) return false;
    const bool ok = transactionBus_.Commit(std::make_unique<BatchCompositeCommand>(
        "Translate " + std::to_string(batch.size()) + " Entities",
        std::move(batch)));
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::AddBuiltInComponent(std::uint64_t entityId, std::string_view componentName) {
    const auto* ent = activeScene_.FindEntity(entityId);
    if (!ent) return false;
    aero_engine::EntityRecord next = *ent;
    if (componentName == "MeshRenderer3D") {
        if (next.mesh3D.has_value()) return false;
        next.mesh3D = aero_engine::MeshRenderer3D{};
    } else if (componentName == "SpriteRenderer2D") {
        if (next.sprite2D.has_value()) return false;
        next.sprite2D = aero_engine::SpriteRenderer2D{};
    } else if (componentName == "Tilemap2D") {
        if (next.tilemap2D.has_value()) return false;
        aero_engine::Tilemap2D tm{};
        tm.cells.assign(static_cast<std::size_t>(tm.width * tm.height), 1);
        next.tilemap2D = std::move(tm);
    } else if (componentName == "CameraComponent") {
        if (next.camera.has_value()) return false;
        aero_engine::CameraComponent cam{};
        cam.isPrimary = false;
        next.camera = cam;
    } else if (componentName == "DirectionalLight3D") {
        if (next.dirLight3D.has_value()) return false;
        next.dirLight3D = aero_engine::DirectionalLight3D{};
    } else if (componentName == "Collider2D") {
        if (next.collider2D.has_value()) return false;
        next.collider2D = aero_engine::Collider2DData{};
    } else if (componentName == "Collider3D") {
        if (next.collider3D.has_value()) return false;
        next.collider3D = aero_engine::Collider3DData{};
    } else {
        return false;
    }

    const bool ok = transactionBus_.Commit(std::make_unique<EntityRecordSnapshotCommand>(
        activeScene_, entityId, std::move(next), "Add Component " + std::string(componentName)));
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Added " + std::string(componentName) + " to #" + std::to_string(entityId));
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::RemoveBuiltInComponent(std::uint64_t entityId, std::string_view componentName) {
    const auto* ent = activeScene_.FindEntity(entityId);
    if (!ent) return false;
    aero_engine::EntityRecord next = *ent;
    if (componentName == "MeshRenderer3D") {
        if (!next.mesh3D.has_value()) return false;
        next.mesh3D.reset();
    } else if (componentName == "SpriteRenderer2D") {
        if (!next.sprite2D.has_value()) return false;
        next.sprite2D.reset();
    } else if (componentName == "Tilemap2D") {
        if (!next.tilemap2D.has_value()) return false;
        next.tilemap2D.reset();
    } else if (componentName == "CameraComponent") {
        if (!next.camera.has_value()) return false;
        next.camera.reset();
    } else if (componentName == "DirectionalLight3D") {
        if (!next.dirLight3D.has_value()) return false;
        next.dirLight3D.reset();
    } else if (componentName == "Collider2D") {
        if (!next.collider2D.has_value()) return false;
        next.collider2D.reset();
    } else if (componentName == "Collider3D") {
        if (!next.collider3D.has_value()) return false;
        next.collider3D.reset();
    } else {
        return false;
    }

    const bool ok = transactionBus_.Commit(std::make_unique<EntityRecordSnapshotCommand>(
        activeScene_, entityId, std::move(next), "Remove Component " + std::string(componentName)));
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Removed " + std::string(componentName) + " from #" + std::to_string(entityId));
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::AttachScriptComponent(std::uint64_t entityId, std::string_view canonicalTypeName) {
    if (canonicalTypeName.empty()) return false;
    const auto* ent = activeScene_.FindEntity(entityId);
    if (!ent) return false;
    for (const auto& sc : ent->scripts) {
        if (sc.canonicalTypeName == canonicalTypeName) return false;
    }

    aero_engine::EntityRecord next = *ent;
    aero_engine::ScriptComponentData sc{};
    sc.canonicalTypeName = std::string(canonicalTypeName);
    sc.enabled = true;
    if (auto schema = pie_->GetInspectorSchema(sc.canonicalTypeName)) {
        for (const auto& f : schema->fields) {
            if (!f.hiddenInInspector) {
                sc.properties[f.name] = aero_engine::EngineWorld::FromRuntimeValue(f.defaultValue);
            }
        }
    }
    next.scripts.push_back(std::move(sc));

    const bool ok = transactionBus_.Commit(std::make_unique<EntityRecordSnapshotCommand>(
        activeScene_, entityId, std::move(next), "Attach Script " + std::string(canonicalTypeName)));
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Attached script " + std::string(canonicalTypeName) + " to #" + std::to_string(entityId));
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::DetachScriptComponent(std::uint64_t entityId, std::string_view canonicalTypeName) {
    const auto* ent = activeScene_.FindEntity(entityId);
    if (!ent) return false;
    aero_engine::EntityRecord next = *ent;
    const auto oldSize = next.scripts.size();
    next.scripts.erase(
        std::remove_if(next.scripts.begin(), next.scripts.end(), [&](const aero_engine::ScriptComponentData& sc) {
            return sc.canonicalTypeName == canonicalTypeName;
        }),
        next.scripts.end());
    if (next.scripts.size() == oldSize) return false;

    const bool ok = transactionBus_.Commit(std::make_unique<EntityRecordSnapshotCommand>(
        activeScene_, entityId, std::move(next), "Detach Script " + std::string(canonicalTypeName)));
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        AppendConsoleLog(ConsoleSeverity::Info, "Inspector", "Detached script " + std::string(canonicalTypeName) + " from #" + std::to_string(entityId));
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::SaveAndHotReloadActiveScript(
    const std::string& newCode,
    ScriptReloadStats* outStats) {
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();

    if (!activeScriptPath_.empty()) {
        (void)WriteFileUtf8(activeScriptPath_, newCode);
        scriptBuffersByPath_[activeScriptPath_.generic_string()] = newCode;
        (void)assetDb_.ScanWorkspace();
    }

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!activeScriptPath_.empty()) {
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

    auto sources = GatherProjectScriptsAndGraphs();
    if (activeScriptPath_.empty()) {
        sources.push_back(realscript::compiler::SourceFile{"inline_live.rs", newCode});
    }
    lastReloadStats_ = pie_->CompileOrHotReloadScripts(sources);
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

    SyncInspectorToUi();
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
    if (written) {
        (void)assetDb_.ScanWorkspace();
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();

    if (!written) {
        if (outError) *outError = "Failed to write XAML file: " + activeXamlPath_.generic_string();
        AppendConsoleLog(ConsoleSeverity::Error, "XAML", "Failed to save " + activeXamlPath_.filename().string());
        return false;
    }

    std::string parseErr;
    const bool parsedOk = xamlDesigner_.LoadSource(newXaml, &parseErr);
    if (!parsedOk && outError) *outError = parseErr;

    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlBuffer",
            {aero::UnifiedValue{aero::StringValue{std::string_view{newXaml}}}});
    }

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

bool StudioWorkbenchSession::SaveActiveScene(std::string* outError) {
    if (activeScenePath_.empty()) {
        if (outError) *outError = "No active scene path";
        return false;
    }
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    const bool ok = activeScene_.SaveToFile(activeScenePath_, outError);
    if (ok) {
        (void)assetDb_.ScanWorkspace();
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();

    if (ok) {
        AppendConsoleLog(ConsoleSeverity::Info, "Scene", "[Saved] " + activeScenePath_.filename().string());
        SyncStatusBarToUi();
    }
    return ok;
}

std::filesystem::path StudioWorkbenchSession::DefaultLayoutConfigPath() const {
    const std::filesystem::path base = assetDb_.ProjectRoot().empty()
        ? config_.studioRootDir
        : assetDb_.ProjectRoot();
    return base / ".aerocache" / "layout.cfg";
}

bool StudioWorkbenchSession::SaveDockLayout(const std::filesystem::path& explicitPath) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;
    aero::UnifiedValue layoutVal{};
    std::string spec;
    if (!appHost_.InvokeScriptMethod(rootObj, "HostSerializeFullLayout", {}, &layoutVal) ||
        !ReadUnifiedValueString(appHost_, layoutVal, spec) || spec.empty()) {
        return false;
    }
    const std::filesystem::path targetPath = explicitPath.empty() ? DefaultLayoutConfigPath() : explicitPath;
    if (!WriteFileUtf8(targetPath, spec)) {
        return false;
    }
    layoutDirty_ = false;
    AppendConsoleLog(ConsoleSeverity::Info, "Layout", "Saved dock layout: " + spec);
    return true;
}

bool StudioWorkbenchSession::RestoreDockLayout(const std::filesystem::path& explicitPath) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;
    const std::filesystem::path targetPath = explicitPath.empty() ? DefaultLayoutConfigPath() : explicitPath;
    std::error_code ec;
    if (!std::filesystem::exists(targetPath, ec)) return false;
    const std::string spec = ReadFileUtf8(targetPath);
    if (spec.empty()) return false;

    aero::UnifiedValue okVal{};
    if (!appHost_.InvokeScriptMethod(
            rootObj, "HostDeserializeFullLayout",
            {aero::UnifiedValue{aero::StringValue{std::string_view{spec}}}},
            &okVal)) {
        return false;
    }
    bool ok = false;
    if (const auto* bp = std::get_if<bool>(&okVal)) ok = *bp;
    if (ok) {
        AppendConsoleLog(ConsoleSeverity::Info, "Layout", "Restored dock layout: " + spec);
    }
    return ok;
}

void StudioWorkbenchSession::SetGameInputAction(std::string_view action, bool pressed) {
    if (!pie_->IsInPlaySession() || !pie_->ActivePlayWorld() || action.empty()) return;
    pie_->ActivePlayWorld()->SetInputAction(std::string(action), pressed);
}

bool StudioWorkbenchSession::SetLanguage(std::string_view langCode) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;
    aero::UnifiedValue okVal{};
    if (!appHost_.InvokeScriptMethod(
            rootObj, "SelectLanguageByCode",
            {aero::UnifiedValue{aero::StringValue{langCode}}},
            &okVal)) {
        return false;
    }
    bool ok = false;
    if (const auto* bp = std::get_if<bool>(&okVal)) {
        ok = *bp;
    }
    if (ok) {
        std::string codeRead;
        if (ReadHostStringMember(appHost_, rootObj, "ActiveLanguageCode", codeRead) && !codeRead.empty()) {
            activeLanguageCode_ = codeRead;
        } else {
            activeLanguageCode_ = std::string(langCode);
        }
        SyncStatusBarToUi();
        SyncProfilerToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
    }
    return ok;
}

void StudioWorkbenchSession::SetGizmoMode(aero_engine::TransformGizmoMode mode) {
    gizmoMode_ = mode;
    activeGizmoAxis_ = aero_engine::GizmoAxis::None;
    SyncGizmoToolbarToUi();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetGizmoSnapEnabled(bool enabled) {
    gizmoSnapEnabled_ = enabled;
    SyncGizmoToolbarToUi();
    SyncStatusBarToUi();
}

bool StudioWorkbenchSession::FindSelectedEntityWorldPosition(aero_engine::FloatVec3& outPos) const {
    if (selectedEntityId_ == 0) return false;
    const auto entities = pie_->CurrentViewportEntities();
    for (const auto& fe : entities) {
        const std::uint64_t docId = fe.documentEntityId != 0 ? fe.documentEntityId : fe.resolved.id;
        if (docId == selectedEntityId_) {
            if (fe.prefabSubEntityId == 0 && !pie_->IsInPlaySession()) {
                const aero_engine::FloatMat4 wm = activeScene_.ComputeWorldMatrix(selectedEntityId_);
                const aero_engine::Float4 o = wm.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
                outPos = {o.x, o.y, o.z};
            } else {
                outPos = fe.resolved.localTransform.position;
            }
            return true;
        }
    }
    return false;
}

void StudioWorkbenchSession::FocusCameraOnSelected() {
    aero_engine::FloatVec3 center{0.0f, 0.0f, 0.0f};
    if (FindSelectedEntityWorldPosition(center)) {
        camera_.FocusOn(center, 2.0f);
        SyncStatusBarToUi();
    }
}

void StudioWorkbenchSession::HandleViewportPointerDown(float normX, float normY, int button, int modifiers) {
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;

    constexpr int kModShift = 1;
    constexpr int kModCtrl = 2;
    constexpr int kModAlt = 4;
    const bool shiftHeld = (modifiers & kModShift) != 0;
    const bool ctrlHeld = (modifiers & kModCtrl) != 0;
    const bool altHeld = (modifiers & kModAlt) != 0;

    if (button == 1 || (button == 0 && altHeld)) {
        activeGizmoAxis_ = aero_engine::GizmoAxis::None;
        camDragMode_ = (shiftHeld || camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D)
            ? ViewportCamDragMode::Pan
            : ViewportCamDragMode::Orbit;
        return;
    }

    if (button == 0) {
        aero_engine::FloatVec3 worldPos{};
        if (FindSelectedEntityWorldPosition(worldPos)) {
            const float hitRadiusPx = 14.0f * std::clamp(appHost_.WindowHost().DpiScale(), 1.0f, 2.0f);
            const aero_engine::GizmoAxis hitAx = worldRenderer_.HitTestTransformGizmo(
                worldPos,
                camera_,
                viewportRhi_.Width(),
                viewportRhi_.Height(),
                normX,
                normY,
                gizmoMode_,
                hitRadiusPx);
            if (hitAx != aero_engine::GizmoAxis::None) {
                activeGizmoAxis_ = hitAx;
                gizmoDragStartNormX_ = normX;
                gizmoDragStartNormY_ = normY;
                gizmoMultiStartTransforms_.clear();
                const auto entities = pie_->CurrentViewportEntities();
                for (const auto& fe : entities) {
                    const std::uint64_t docId = fe.documentEntityId != 0 ? fe.documentEntityId : fe.resolved.id;
                    if (docId == selectedEntityId_) {
                        gizmoStartTransform_ = fe.resolved.localTransform;
                    }
                    if (IsEntitySelected(docId)) {
                        gizmoMultiStartTransforms_.emplace_back(docId, fe.resolved.localTransform);
                    }
                }
                aero_engine::FloatVec3 axisEnd = worldPos;
                if (hitAx == aero_engine::GizmoAxis::X) axisEnd.x += 1.0f;
                else if (hitAx == aero_engine::GizmoAxis::Y) axisEnd.y += 1.0f;
                else axisEnd.z += 1.0f;

                float sx0 = 0.0f, sy0 = 0.0f, sx1 = 0.0f, sy1 = 0.0f;
                if (worldRenderer_.ProjectWorldToScreen(worldPos, camera_, viewportRhi_.Width(), viewportRhi_.Height(), sx0, sy0) &&
                    worldRenderer_.ProjectWorldToScreen(axisEnd, camera_, viewportRhi_.Width(), viewportRhi_.Height(), sx1, sy1)) {
                    const float dx = sx1 - sx0;
                    const float dy = sy1 - sy0;
                    const float len = std::sqrt(dx * dx + dy * dy);
                    if (len >= 4.0f) {
                        gizmoAxisScreenDirX_ = dx / len;
                        gizmoAxisScreenDirY_ = dy / len;
                        gizmoPixelsPerUnit_ = std::max(12.0f, len);
                    } else {
                        gizmoAxisScreenDirX_ = 1.0f;
                        gizmoAxisScreenDirY_ = 0.0f;
                        gizmoPixelsPerUnit_ = 60.0f;
                    }
                } else {
                    gizmoAxisScreenDirX_ = 1.0f;
                    gizmoAxisScreenDirY_ = 0.0f;
                    gizmoPixelsPerUnit_ = 60.0f;
                }
                return;
            }
        }

        const auto px = static_cast<std::uint32_t>(std::clamp(normX, 0.0f, 0.999f) * static_cast<float>(viewportRhi_.Width()));
        const auto py = static_cast<std::uint32_t>(std::clamp(normY, 0.0f, 0.999f) * static_cast<float>(viewportRhi_.Height()));
        const std::uint64_t picked = viewportRhi_.PickEntityAt(px, py);
        if (picked != 0) {
            if (ctrlHeld) {
                ToggleEntitySelection(picked);
            } else {
                SelectEntity(picked);
            }
        }
    }
}

void StudioWorkbenchSession::HandleViewportPointerMove(float normX, float normY, int modifiers) {
    (void)modifiers;
    const float vpW = static_cast<float>(std::max<std::uint32_t>(1u, viewportRhi_.Width()));
    const float vpH = static_cast<float>(std::max<std::uint32_t>(1u, viewportRhi_.Height()));

    if (activeGizmoAxis_ != aero_engine::GizmoAxis::None && selectedEntityId_ != 0) {
        const float totalDxPx = (normX - gizmoDragStartNormX_) * vpW;
        const float totalDyPx = (normY - gizmoDragStartNormY_) * vpH;
        const float projPx = totalDxPx * gizmoAxisScreenDirX_ + totalDyPx * gizmoAxisScreenDirY_;

        if (gizmoMode_ == aero_engine::TransformGizmoMode::Translate &&
            selectedEntityIds_.size() > 1u && !pie_->IsInPlaySession()) {
            float delta = projPx / gizmoPixelsPerUnit_;
            if (gizmoSnapEnabled_) {
                delta = std::round(delta / 0.5f) * 0.5f;
            }
            for (const auto& [eid, startTr] : gizmoMultiStartTransforms_) {
                if (auto* ent = activeScene_.FindEntity(eid)) {
                    ent->localTransform = startTr;
                    if (activeGizmoAxis_ == aero_engine::GizmoAxis::X) ent->localTransform.position.x += delta;
                    else if (activeGizmoAxis_ == aero_engine::GizmoAxis::Y) ent->localTransform.position.y += delta;
                    else ent->localTransform.position.z += delta;
                }
            }
            SyncInspectorToUi();
            lastPointerNormX_ = normX;
            lastPointerNormY_ = normY;
            return;
        }

        const char* axisSuffix = (activeGizmoAxis_ == aero_engine::GizmoAxis::X) ? "X"
            : ((activeGizmoAxis_ == aero_engine::GizmoAxis::Y) ? "Y" : "Z");
        std::string propPath;
        float baseVal = 0.0f;
        float nextVal = 0.0f;

        if (gizmoMode_ == aero_engine::TransformGizmoMode::Translate) {
            propPath = std::string("Transform/Position.") + axisSuffix;
            baseVal = (activeGizmoAxis_ == aero_engine::GizmoAxis::X) ? gizmoStartTransform_.position.x
                : ((activeGizmoAxis_ == aero_engine::GizmoAxis::Y) ? gizmoStartTransform_.position.y
                    : gizmoStartTransform_.position.z);
            nextVal = baseVal + (projPx / gizmoPixelsPerUnit_);
            if (gizmoSnapEnabled_) {
                nextVal = std::round(nextVal / 0.5f) * 0.5f;
            }
        } else if (gizmoMode_ == aero_engine::TransformGizmoMode::Rotate) {
            propPath = std::string("Transform/Rotation.") + axisSuffix;
            baseVal = (activeGizmoAxis_ == aero_engine::GizmoAxis::X) ? gizmoStartTransform_.rotationEulerDeg.x
                : ((activeGizmoAxis_ == aero_engine::GizmoAxis::Y) ? gizmoStartTransform_.rotationEulerDeg.y
                    : gizmoStartTransform_.rotationEulerDeg.z);
            nextVal = baseVal + (totalDxPx - totalDyPx) * 0.5f;
            if (gizmoSnapEnabled_) {
                nextVal = std::round(nextVal / 15.0f) * 15.0f;
            }
        } else {
            propPath = std::string("Transform/Scale.") + axisSuffix;
            baseVal = (activeGizmoAxis_ == aero_engine::GizmoAxis::X) ? gizmoStartTransform_.scale.x
                : ((activeGizmoAxis_ == aero_engine::GizmoAxis::Y) ? gizmoStartTransform_.scale.y
                    : gizmoStartTransform_.scale.z);
            nextVal = std::max(0.05f, baseVal + (projPx / gizmoPixelsPerUnit_));
            if (gizmoSnapEnabled_) {
                nextVal = std::max(0.05f, std::round(nextVal / 0.25f) * 0.25f);
            }
        }

        (void)pie_->ModifyPropertyInActiveDomain(
            selectedEntityId_,
            0u,
            propPath,
            aero_engine::ScenePropertyValue(static_cast<double>(nextVal)),
            "gizmo_" + propPath);
        SyncInspectorToUi();
        lastPointerNormX_ = normX;
        lastPointerNormY_ = normY;
        return;
    }

    if (camDragMode_ != ViewportCamDragMode::None) {
        const float dxPx = (normX - lastPointerNormX_) * vpW;
        const float dyPx = (normY - lastPointerNormY_) * vpH;
        lastPointerNormX_ = normX;
        lastPointerNormY_ = normY;

        if (camDragMode_ == ViewportCamDragMode::Orbit) {
            camera_.Orbit(-dxPx * 0.35f, dyPx * 0.35f);
        } else {
            float panScale = 0.015f;
            if (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D) {
                panScale = (2.0f * camera_.orthoHalfHeight) / vpH;
            } else {
                const float cx = camera_.position.x - camera_.target.x;
                const float cy = camera_.position.y - camera_.target.y;
                const float cz = camera_.position.z - camera_.target.z;
                const float dist = std::max(1.0f, std::sqrt(cx * cx + cy * cy + cz * cz));
                panScale = dist * 0.0022f;
            }
            camera_.Pan(-dxPx * panScale, dyPx * panScale);
        }
        return;
    }

    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;
    aero_engine::FloatVec3 worldPos{};
    if (FindSelectedEntityWorldPosition(worldPos)) {
        const float hitRadiusPx = 14.0f * std::clamp(appHost_.WindowHost().DpiScale(), 1.0f, 2.0f);
        hoveredGizmoAxis_ = worldRenderer_.HitTestTransformGizmo(
            worldPos,
            camera_,
            viewportRhi_.Width(),
            viewportRhi_.Height(),
            normX,
            normY,
            gizmoMode_,
            hitRadiusPx);
    } else {
        hoveredGizmoAxis_ = aero_engine::GizmoAxis::None;
    }
}

void StudioWorkbenchSession::HandleViewportPointerUp(float normX, float normY, int button) {
    (void)button;
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;
    if (activeGizmoAxis_ != aero_engine::GizmoAxis::None) {
        if (gizmoMode_ == aero_engine::TransformGizmoMode::Translate &&
            selectedEntityIds_.size() > 1u && !pie_->IsInPlaySession() &&
            !gizmoMultiStartTransforms_.empty()) {
            std::vector<std::unique_ptr<IEditorCommand>> batch;
            for (const auto& [eid, startTr] : gizmoMultiStartTransforms_) {
                if (auto* ent = activeScene_.FindEntity(eid)) {
                    const aero_engine::FloatVec3 finalPos = ent->localTransform.position;
                    ent->localTransform = startTr;
                    batch.push_back(std::make_unique<SetScenePropertyCommand>(
                        activeScene_, eid, 0u, "Transform/Position",
                        aero_engine::ScenePropertyValue(finalPos)));
                }
            }
            if (!batch.empty()) {
                (void)transactionBus_.Commit(std::make_unique<BatchCompositeCommand>(
                    "Multi-Translate " + std::to_string(batch.size()) + " Entities",
                    std::move(batch)));
            }
            gizmoMultiStartTransforms_.clear();
        }
        activeGizmoAxis_ = aero_engine::GizmoAxis::None;
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    camDragMode_ = ViewportCamDragMode::None;
}

void StudioWorkbenchSession::HandleViewportWheel(float wheelDelta) {
    const float steps = (std::fabs(wheelDelta) >= 20.0f) ? (wheelDelta / 120.0f) : wheelDelta;
    if (std::fabs(steps) < 1e-4f) return;
    if (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D) {
        camera_.Zoom(steps * std::max(0.4f, camera_.orthoHalfHeight * 0.2f));
    } else {
        const float cx = camera_.position.x - camera_.target.x;
        const float cy = camera_.position.y - camera_.target.y;
        const float cz = camera_.position.z - camera_.target.z;
        const float dist = std::max(1.0f, std::sqrt(cx * cx + cy * cy + cz * cz));
        camera_.Zoom(steps * std::max(0.5f, dist * 0.12f));
    }
}

bool StudioWorkbenchSession::ApplyBuiltInComponentPropertyEdit(
    std::uint64_t entityId,
    std::string_view propPath,
    float floatVal,
    bool boolVal,
    const std::string& textVal,
    bool commitNow) {
    const auto* ent = activeScene_.FindEntity(entityId);
    if (!ent) return false;
    const std::size_t slash = propPath.find('/');
    if (slash == std::string_view::npos) return false;
    const std::string_view comp = propPath.substr(0, slash);
    const std::string_view prop = propPath.substr(slash + 1u);

    aero_engine::EntityRecord next = *ent;
    bool handled = false;

    if (comp == "CameraComponent" && next.camera.has_value()) {
        auto& c = *next.camera;
        if (prop == "Projection") {
            const int v = std::clamp(static_cast<int>(std::lround(floatVal)), 0, 1);
            c.projection = static_cast<aero_engine::CameraProjectionKind>(v);
            handled = true;
        } else if (prop == "FOV") {
            c.fovDegrees = std::clamp(floatVal, 10.0f, 160.0f);
            handled = true;
        } else if (prop == "OrthoHalfHeight") {
            c.orthoHalfHeight = std::clamp(floatVal, 0.25f, 200.0f);
            handled = true;
        } else if (prop == "Near") {
            c.nearPlane = std::clamp(floatVal, 0.005f, 100.0f);
            handled = true;
        } else if (prop == "Far") {
            c.farPlane = std::clamp(floatVal, 1.0f, 10000.0f);
            handled = true;
        } else if (prop == "Primary") {
            c.isPrimary = boolVal;
            handled = true;
        }
    } else if (comp == "DirectionalLight3D" && next.dirLight3D.has_value()) {
        auto& l = *next.dirLight3D;
        if (prop == "ColorR") { l.color.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorG") { l.color.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorB") { l.color.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "Intensity") { l.intensity = std::clamp(floatVal, 0.0f, 20.0f); handled = true; }
        else if (prop == "CastShadows") { l.castShadows = boolVal; handled = true; }
    } else if (comp == "MeshRenderer3D" && next.mesh3D.has_value()) {
        auto& m = *next.mesh3D;
        if (prop == "Primitive") {
            const int v = std::clamp(static_cast<int>(std::lround(floatVal)), 0, 3);
            m.primitive = static_cast<aero_engine::MeshPrimitiveKind>(v);
            handled = true;
        } else if (prop == "MeshPath") {
            m.meshPath = textVal;
            handled = true;
        } else if (prop == "Unlit") {
            m.unlit = boolVal;
            handled = true;
        }
    } else if (comp == "SpriteRenderer2D" && next.sprite2D.has_value()) {
        auto& s = *next.sprite2D;
        if (prop == "ColorR") { s.color.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorG") { s.color.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorB") { s.color.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorA") { s.color.a = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "SizeX") { s.size.x = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "SizeY") { s.size.y = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "TexturePath") { s.texturePath = textVal; handled = true; }
    } else if (comp == "Tilemap2D" && next.tilemap2D.has_value()) {
        auto& tm = *next.tilemap2D;
        if (prop == "Width") {
            tm.width = std::clamp(static_cast<int>(std::lround(floatVal)), 1, 256);
            tm.cells.resize(static_cast<std::size_t>(tm.width * tm.height), 0);
            handled = true;
        } else if (prop == "Height") {
            tm.height = std::clamp(static_cast<int>(std::lround(floatVal)), 1, 256);
            tm.cells.resize(static_cast<std::size_t>(tm.width * tm.height), 0);
            handled = true;
        } else if (prop == "TileSize") {
            tm.tileSize = std::clamp(floatVal, 0.1f, 32.0f);
            handled = true;
        } else if (prop == "ColorR") { tm.tileColor.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorG") { tm.tileColor.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorB") { tm.tileColor.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
    } else if (comp == "Collider2D" && next.collider2D.has_value()) {
        auto& c = *next.collider2D;
        if (prop == "ExtentsX") { c.halfExtents.x = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "ExtentsY") { c.halfExtents.y = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "OffsetX") { c.offset.x = floatVal; handled = true; }
        else if (prop == "OffsetY") { c.offset.y = floatVal; handled = true; }
        else if (prop == "Trigger") { c.isTrigger = boolVal; handled = true; }
        else if (prop == "Layer") { c.layerMask = static_cast<std::uint32_t>(std::max(0L, std::lround(floatVal))); handled = true; }
    } else if (comp == "Collider3D" && next.collider3D.has_value()) {
        auto& c = *next.collider3D;
        if (prop == "ExtentsX") { c.halfExtents.x = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "ExtentsY") { c.halfExtents.y = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "ExtentsZ") { c.halfExtents.z = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "OffsetX") { c.offset.x = floatVal; handled = true; }
        else if (prop == "OffsetY") { c.offset.y = floatVal; handled = true; }
        else if (prop == "OffsetZ") { c.offset.z = floatVal; handled = true; }
        else if (prop == "Trigger") { c.isTrigger = boolVal; handled = true; }
        else if (prop == "Layer") { c.layerMask = static_cast<std::uint32_t>(std::max(0L, std::lround(floatVal))); handled = true; }
    }

    if (!handled) return false;
    const bool ok = transactionBus_.Commit(std::make_unique<EntityRecordSnapshotCommand>(
        activeScene_,
        entityId,
        std::move(next),
        "Edit " + std::string(propPath),
        "comp_prop_" + std::string(propPath)));
    if (ok && commitNow) {
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::ExecuteCommand(std::string_view cmd) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();

    auto readHostFloat = [&](std::string_view member, float fallback) -> float {
        if (!rootObj.valid()) return fallback;
        aero::UnifiedValue v{};
        float out = fallback;
        if (appHost_.ReadScriptMember(rootObj, member, v)) {
            double d = fallback;
            if (!v.tryGetFloat(out) && v.tryGetDouble(d)) out = static_cast<float>(d);
        }
        return out;
    };
    auto readHostInt = [&](std::string_view member, int fallback) -> int {
        if (!rootObj.valid()) return fallback;
        aero::UnifiedValue v{};
        std::int64_t iv = fallback;
        if (appHost_.ReadScriptMember(rootObj, member, v) && v.tryGetInt64(iv)) {
            return static_cast<int>(iv);
        }
        return fallback;
    };

    if (cmd == "play") {
        std::string err;
        drainedPlayLogCount_ = 0u;
        const bool ok = pie_->StartPlay(&err);
        if (ok && pie_->ActivePlayWorld()) {
            profiler_.ClearSnapshots();
            currentRewindSnapshotIndex_ = 0u;
            std::string snapErr;
            if (!profiler_.CaptureWorldSnapshot(*pie_->ActivePlayWorld(), frameCounter_, 0.0, &snapErr)) {
                AppendConsoleLog(ConsoleSeverity::Warn, "Profiler", snapErr);
            } else if (profiler_.SnapshotCount() > 0u) {
                currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
            }
            AppendConsoleLog(ConsoleSeverity::Info, "PIE", "Entered Play Mode (isolated heap)");
            DrainRuntimeDiagnosticsToConsole();
            SyncProfilerToUi();
        } else if (!err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "PIE", err);
        }
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return ok;
    }
    if (cmd == "pause") {
        if (pie_->Mode() == EditorSessionMode::Paused) {
            pie_->ResumePlay();
        } else {
            pie_->PausePlay();
        }
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "step") {
        pie_->StepSinglePlayFrame(1.0 / 60.0);
        DrainRuntimeDiagnosticsToConsole();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "stop") {
        pie_->StopPlay(false);
        drainedPlayLogCount_ = 0u;
        AppendConsoleLog(ConsoleSeverity::Info, "PIE", "Stopped Play Mode (discarded runtime edits)");
        SyncGameViewportHudToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "stop_keep") {
        pie_->StopPlay(true);
        drainedPlayLogCount_ = 0u;
        AppendConsoleLog(ConsoleSeverity::Info, "PIE", "Stopped Play Mode & kept tweaks as 1 Undo transaction");
        SyncGameViewportHudToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "undo") {
        const bool ok = transactionBus_.Undo();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return ok;
    }
    if (cmd == "redo") {
        const bool ok = transactionBus_.Redo();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return ok;
    }
    if (cmd == "toggle_2d_3d") {
        camera_.projection = (camera_.projection == aero_engine::CameraProjectionKind::Perspective3D)
            ? aero_engine::CameraProjectionKind::Orthographic2D
            : aero_engine::CameraProjectionKind::Perspective3D;
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "toggle_grid") {
        drawWorldGrid_ = !drawWorldGrid_;
        SyncSceneViewportOverlaysToUi();
        return true;
    }
    if (cmd == "toggle_2d_colliders") {
        draw2DColliderGizmos_ = !draw2DColliderGizmos_;
        SyncSceneViewportOverlaysToUi();
        return true;
    }
    if (cmd == "toggle_gizmo_space") {
        localGizmoSpace_ = !localGizmoSpace_;
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "toggle_play") {
        if (pie_->IsInPlaySession()) {
            return ExecuteCommand("stop");
        }
        return ExecuteCommand("play");
    }
    if (cmd == "gizmo_translate") { SetGizmoMode(aero_engine::TransformGizmoMode::Translate); return true; }
    if (cmd == "gizmo_rotate") { SetGizmoMode(aero_engine::TransformGizmoMode::Rotate); return true; }
    if (cmd == "gizmo_scale") { SetGizmoMode(aero_engine::TransformGizmoMode::Scale); return true; }
    if (cmd == "gizmo_toggle_snap") { SetGizmoSnapEnabled(!gizmoSnapEnabled_); return true; }
    if (cmd == "focus_selected") { FocusCameraOnSelected(); return true; }
    if (cmd == "cam_fly_fwd") { camera_.FlyMove(0.8f, 0.0f, 0.0f); return true; }
    if (cmd == "cam_fly_back") { camera_.FlyMove(-0.8f, 0.0f, 0.0f); return true; }
    if (cmd == "cam_fly_left") { camera_.FlyMove(0.0f, -0.8f, 0.0f); return true; }
    if (cmd == "cam_fly_right") { camera_.FlyMove(0.0f, 0.8f, 0.0f); return true; }
    if (cmd == "cam_fly_up") { camera_.FlyMove(0.0f, 0.0f, 0.8f); return true; }
    if (cmd == "cam_fly_down") { camera_.FlyMove(0.0f, 0.0f, -0.8f); return true; }

    // Dock Pane Activation & Layout Persistence Commands
    if (cmd == "save_layout") {
        return SaveDockLayout();
    }
    if (cmd == "reset_layout" && rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostResetDockLayout");
        layoutDirty_ = true;
        AppendConsoleLog(ConsoleSeverity::Info, "Layout", "Reset dock layout to defaults");
        return true;
    }
    if (cmd == "focus_pane_viewport" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"viewport"}}}});
    }
    if (cmd == "focus_pane_game_viewport" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"game_viewport"}}}});
    }
    if (cmd == "focus_pane_script" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}}});
    }
    if (cmd == "focus_pane_xaml" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}}});
    }
    if (cmd == "focus_pane_console" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"console"}}}});
    }
    if (cmd == "console_clear") {
        consoleEntries_.clear();
        return true;
    }
    if (cmd == "show_about") {
        AppendConsoleLog(ConsoleSeverity::Info, "AeroStudio", "AeroStudio Dual-Domain Workbench (Zero-RTTI AeroEngine + RealScript + AeroGUI2)");
        return true;
    }

    // Entity Creation (Empty, Cube, Sphere, Plane, Camera, Light, Sprite2D, Tilemap2D)
    if (cmd == "create_empty" || cmd == "create_cube" || cmd == "create_sphere" ||
        cmd == "create_plane" || cmd == "create_camera" || cmd == "create_light" ||
        cmd == "create_sprite" || cmd == "create_tilemap") {
        aero_engine::EntityRecord tpl{};
        tpl.active = true;
        tpl.localTransform.position = {camera_.target.x, 0.5f, camera_.target.z};
        std::string prefix = "Entity_";

        if (cmd == "create_empty") {
            prefix = "Empty_";
        } else if (cmd == "create_sprite") {
            prefix = "Sprite_";
            tpl.localTransform.position.y = camera_.target.y;
            aero_engine::SpriteRenderer2D sp{};
            sp.color = {0.35f, 0.82f, 0.98f, 1.0f};
            sp.size = {1.0f, 1.0f};
            tpl.sprite2D = sp;
        } else if (cmd == "create_tilemap") {
            prefix = "Tilemap_";
            tpl.localTransform.position.y = camera_.target.y;
            aero_engine::Tilemap2D tm{};
            tm.cells.assign(static_cast<std::size_t>(tm.width * tm.height), 1);
            tpl.tilemap2D = std::move(tm);
        } else if (cmd == "create_camera") {
            prefix = "Camera_";
            tpl.localTransform.position = {0.0f, 3.0f, 8.0f};
            aero_engine::CameraComponent cam{};
            cam.isPrimary = false;
            tpl.camera = cam;
        } else if (cmd == "create_light") {
            prefix = "Light_";
            tpl.localTransform.position = {0.0f, 8.0f, 4.0f};
            tpl.localTransform.rotationEulerDeg = {-45.0f, 30.0f, 0.0f};
            tpl.dirLight3D = aero_engine::DirectionalLight3D{};
        } else {
            aero_engine::MeshRenderer3D mr{};
            if (cmd == "create_sphere") {
                prefix = "Sphere_";
                mr.primitive = aero_engine::MeshPrimitiveKind::Sphere;
                mr.albedo = {0.95f, 0.52f, 0.25f, 1.0f};
            } else if (cmd == "create_plane") {
                prefix = "Plane_";
                mr.primitive = aero_engine::MeshPrimitiveKind::Plane;
                mr.albedo = {0.28f, 0.36f, 0.48f, 1.0f};
                tpl.localTransform.position.y = 0.0f;
                tpl.localTransform.scale = {6.0f, 1.0f, 6.0f};
            } else {
                prefix = "Cube_";
                mr.primitive = aero_engine::MeshPrimitiveKind::Cube;
                mr.albedo = {0.36f, 0.68f, 0.96f, 1.0f};
            }
            tpl.mesh3D = mr;
        }

        const std::string baseName = prefix + std::to_string(activeScene_.Entities().size() + 1u);
        auto createCmd = std::make_unique<CreateEntityCommand>(activeScene_, baseName, 0u, tpl);
        auto* rawCmd = createCmd.get();
        if (transactionBus_.Commit(std::move(createCmd))) {
            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = rawCmd->CreatedEntityId();
            selectedEntityIds_ = {selectedEntityId_};
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }

    // Batch / Single Duplicate
    if (cmd == "duplicate_entity" && !selectedEntityIds_.empty()) {
        if (selectedEntityIds_.size() == 1u) {
            const aero_engine::EntityRecord* src = activeScene_.FindEntity(selectedEntityId_);
            if (!src) return false;
            aero_engine::EntityRecord copyRec = *src;
            copyRec.uniqueName.clear();
            copyRec.localTransform.position.x += 1.0f;
            auto createCmd = std::make_unique<CreateEntityCommand>(
                activeScene_,
                src->name + "_Copy",
                src->parentId,
                std::move(copyRec));
            auto* rawCmd = createCmd.get();
            if (transactionBus_.Commit(std::move(createCmd))) {
                transactionBus_.BreakCoalesceChain();
                selectedEntityId_ = rawCmd->CreatedEntityId();
                selectedEntityIds_ = {selectedEntityId_};
                SyncOutlinerToUi();
                SyncInspectorToUi();
                SyncSceneViewportOverlaysToUi();
                SyncStatusBarToUi();
                return true;
            }
            return false;
        }

        std::vector<std::unique_ptr<IEditorCommand>> batch;
        std::vector<CreateEntityCommand*> rawCmds;
        for (const auto id : selectedEntityIds_) {
            const aero_engine::EntityRecord* src = activeScene_.FindEntity(id);
            if (!src) continue;
            aero_engine::EntityRecord copyRec = *src;
            copyRec.uniqueName.clear();
            copyRec.localTransform.position.x += 1.0f;
            auto cc = std::make_unique<CreateEntityCommand>(
                activeScene_, src->name + "_Copy", src->parentId, std::move(copyRec));
            rawCmds.push_back(cc.get());
            batch.push_back(std::move(cc));
        }
        if (batch.empty()) return false;
        if (transactionBus_.Commit(std::make_unique<BatchCompositeCommand>(
                "Duplicate " + std::to_string(batch.size()) + " Entities", std::move(batch)))) {
            transactionBus_.BreakCoalesceChain();
            selectedEntityIds_.clear();
            for (const auto* rc : rawCmds) {
                if (rc->CreatedEntityId() != 0u) selectedEntityIds_.push_back(rc->CreatedEntityId());
            }
            selectedEntityId_ = selectedEntityIds_.empty() ? 0u : selectedEntityIds_.back();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }

    // Batch / Single Delete
    if (cmd == "delete_entity" && !selectedEntityIds_.empty()) {
        if (selectedEntityIds_.size() == 1u) {
            auto delCmd = std::make_unique<DeleteEntityCommand>(activeScene_, selectedEntityId_);
            if (transactionBus_.Commit(std::move(delCmd))) {
                transactionBus_.BreakCoalesceChain();
                selectedEntityId_ = activeScene_.Entities().empty() ? 0u : activeScene_.Entities().front().id;
                selectedEntityIds_.clear();
                if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
                activeGizmoAxis_ = aero_engine::GizmoAxis::None;
                hoveredGizmoAxis_ = aero_engine::GizmoAxis::None;
                SyncOutlinerToUi();
                SyncInspectorToUi();
                SyncSceneViewportOverlaysToUi();
                SyncStatusBarToUi();
                return true;
            }
            return false;
        }

        std::vector<std::unique_ptr<IEditorCommand>> batch;
        std::set<std::uint64_t> selSet(selectedEntityIds_.begin(), selectedEntityIds_.end());
        for (const auto id : selectedEntityIds_) {
            const auto* ent = activeScene_.FindEntity(id);
            if (!ent) continue;
            // Skip if an ancestor is also selected
            bool ancestorSelected = false;
            std::uint64_t cur = ent->parentId;
            int guard = 0;
            while (cur != 0u && guard++ < 128) {
                if (selSet.count(cur) > 0u) { ancestorSelected = true; break; }
                const auto* p = activeScene_.FindEntity(cur);
                cur = p ? p->parentId : 0u;
            }
            if (!ancestorSelected) {
                batch.push_back(std::make_unique<DeleteEntityCommand>(activeScene_, id));
            }
        }
        if (batch.empty()) return false;
        if (transactionBus_.Commit(std::make_unique<BatchCompositeCommand>(
                "Delete " + std::to_string(batch.size()) + " Entities", std::move(batch)))) {
            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = activeScene_.Entities().empty() ? 0u : activeScene_.Entities().front().id;
            selectedEntityIds_.clear();
            if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
            activeGizmoAxis_ = aero_engine::GizmoAxis::None;
            hoveredGizmoAxis_ = aero_engine::GizmoAxis::None;
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }

    // Outliner Hierarchy Commands (Phase 6.1)
    if (cmd == "toggle_entity_active" && rootObj.valid()) {
        const std::uint64_t eid = static_cast<std::uint64_t>(readHostInt("PendingEntityId", static_cast<int>(selectedEntityId_)));
        if (const auto* ent = activeScene_.FindEntity(eid)) {
            const bool ok = pie_->ModifyPropertyInActiveDomain(
                eid, 0u, "Entity/Active", aero_engine::ScenePropertyValue(!ent->active), "toggle_active");
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            return ok;
        }
        return false;
    }
    if (cmd == "reparent_entity" && rootObj.valid()) {
        const std::uint64_t childId = static_cast<std::uint64_t>(readHostInt("PendingEntityId", 0));
        const std::uint64_t parentId = static_cast<std::uint64_t>(readHostInt("PendingParentEntityId", 0));
        if (childId == 0u) return false;
        return ReparentEntity(childId, parentId);
    }
    if (cmd == "reparent_to_primary") {
        if (selectedEntityIds_.size() >= 2u) {
            const std::uint64_t parentId = selectedEntityIds_.front();
            std::vector<std::unique_ptr<IEditorCommand>> batch;
            for (std::size_t i = 1u; i < selectedEntityIds_.size(); ++i) {
                batch.push_back(std::make_unique<ReparentEntityCommand>(activeScene_, selectedEntityIds_[i], parentId));
            }
            if (transactionBus_.Commit(std::make_unique<BatchCompositeCommand>("Reparent Entities", std::move(batch)))) {
                transactionBus_.BreakCoalesceChain();
                SyncOutlinerToUi();
                SyncStatusBarToUi();
                return true;
            }
        } else if (selectedEntityId_ != 0u) {
            return ReparentEntity(selectedEntityId_, 0u);
        }
        return false;
    }
    if (cmd == "unparent_selected" && !selectedEntityIds_.empty()) {
        std::vector<std::unique_ptr<IEditorCommand>> batch;
        for (const auto id : selectedEntityIds_) {
            batch.push_back(std::make_unique<ReparentEntityCommand>(activeScene_, id, 0u));
        }
        if (transactionBus_.Commit(std::make_unique<BatchCompositeCommand>("Unparent Entities", std::move(batch)))) {
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "extract_prefab") {
        return ExtractSelectedToPrefab();
    }

    // Component / Script / Prefab Inspector Commands (Phase 6.2)
    if ((cmd == "add_component" || cmd == "remove_component" || cmd == "attach_script" || cmd == "detach_script") &&
        rootObj.valid() && selectedEntityId_ != 0u) {
        std::string compName;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingComponentName", compName) || compName.empty()) {
            return false;
        }
        if (cmd == "add_component") return AddBuiltInComponent(selectedEntityId_, compName);
        if (cmd == "remove_component") return RemoveBuiltInComponent(selectedEntityId_, compName);
        if (cmd == "attach_script") return AttachScriptComponent(selectedEntityId_, compName);
        return DetachScriptComponent(selectedEntityId_, compName);
    }
    if (cmd == "prefab_apply_all" && selectedEntityId_ != 0u) {
        const auto* ent = activeScene_.FindEntity(selectedEntityId_);
        if (!ent || !ent->prefabInstance.has_value()) return false;
        const AssetRecord* pfRec = assetDb_.FindByGuid(ent->prefabInstance->prefabGuid);
        if (!pfRec && !ent->prefabInstance->prefabPath.empty()) {
            pfRec = assetDb_.FindByRelativePath(ent->prefabInstance->prefabPath);
        }
        if (!pfRec) return false;
        aero_engine::SceneDocument pfDoc;
        if (!pfDoc.LoadFromFile(pfRec->absolutePath, nullptr)) return false;

        const bool applied = activeScene_.ApplyOverridesToPrefab(selectedEntityId_, pfDoc);
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool saved = pfDoc.SaveToFile(pfRec->absolutePath, nullptr);
        assetDb_.InvalidateSceneCache(pfRec->guid);
        if (saved) (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();

        AppendConsoleLog(
            (applied && saved) ? ConsoleSeverity::Info : ConsoleSeverity::Warn,
            "Prefab",
            "Applied overrides to prefab: " + pfRec->relativePath);
        SyncInspectorToUi();
        SyncOutlinerToUi();
        SyncStatusBarToUi();
        return applied && saved;
    }
    if (cmd == "prefab_revert_all" && selectedEntityId_ != 0u) {
        const auto* ent = activeScene_.FindEntity(selectedEntityId_);
        if (!ent || !ent->prefabInstance.has_value() || ent->prefabInstance->overrides.empty()) return false;
        aero_engine::EntityRecord next = *ent;
        next.prefabInstance->overrides.clear();
        const bool ok = transactionBus_.Commit(std::make_unique<EntityRecordSnapshotCommand>(
            activeScene_, selectedEntityId_, std::move(next), "Revert All Prefab Overrides"));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            AppendConsoleLog(ConsoleSeverity::Info, "Prefab", "Reverted all overrides on #" + std::to_string(selectedEntityId_));
            SyncInspectorToUi();
            SyncStatusBarToUi();
        }
        return ok;
    }
    if (cmd == "prefab_open_isolated" && selectedEntityId_ != 0u) {
        const auto* ent = activeScene_.FindEntity(selectedEntityId_);
        if (!ent || !ent->prefabInstance.has_value()) return false;
        realscript::text::AssetGuid guid = ent->prefabInstance->prefabGuid;
        if (!guid.valid() && !ent->prefabInstance->prefabPath.empty()) {
            if (const auto* r = assetDb_.FindByRelativePath(ent->prefabInstance->prefabPath)) guid = r->guid;
        }
        if (assetDb_.EnterPrefabIsolation(activeScene_, guid, nullptr)) {
            selectedEntityId_ = activeScene_.Entities().empty() ? 0u : activeScene_.Entities().front().id;
            selectedEntityIds_.clear();
            if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "connect_signal" && rootObj.valid()) {
        std::string sigSpec;
        if (ReadHostStringMember(appHost_, rootObj, "PendingSignalName", sigSpec) && !sigSpec.empty()) {
            AppendConsoleLog(ConsoleSeverity::Info, "Signals", "Registered signal listener hook for " + sigSpec + " on entity #" + std::to_string(selectedEntityId_));
            return true;
        }
        return false;
    }

    // Save commands (Phase 5.4: save_scene, save_xaml, save_all, save_hotreload)
    if (cmd == "save_scene") {
        return SaveActiveScene(nullptr);
    }
    if (cmd == "save_xaml" && rootObj.valid()) {
        std::string xamlText;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingXamlPayload", xamlText) || xamlText.empty()) {
            aero::UnifiedValue bufVal{};
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetXamlBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, xamlText);
            }
        }
        if (xamlText.empty()) {
            (void)ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", xamlText);
        }
        return SaveActiveXaml(xamlText, nullptr);
    }
    if (cmd == "save_all") {
        const bool sceneOk = SaveActiveScene(nullptr);
        bool scriptOk = true;
        bool xamlOk = true;
        if (rootObj.valid()) {
            std::string code;
            if (ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", code) && !code.empty()) {
                scriptOk = SaveAndHotReloadActiveScript(code, nullptr);
            }
            if (!activeXamlPath_.empty()) {
                std::string xamlText;
                if (ReadHostStringMember(appHost_, rootObj, "PendingXamlPayload", xamlText) && !xamlText.empty()) {
                    xamlOk = SaveActiveXaml(xamlText, nullptr);
                }
            }
        }
        return sceneOk && scriptOk && xamlOk;
    }
    if (cmd == "save_hotreload" && rootObj.valid()) {
        std::string code;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", code) || code.empty()) {
            aero::UnifiedValue bufVal{};
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, code);
            }
        }
        return SaveAndHotReloadActiveScript(code, nullptr);
    }

    // Code Editor IntelliSense, Format, Hover & Tabs (Phase 5.4)
    if (cmd == "code_complete" && rootObj.valid()) {
        if (activeScriptPath_.empty()) return false;
        std::string code;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", code) || code.empty()) {
            aero::UnifiedValue bufVal{};
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, code);
            }
        }
        const std::string docPath = activeScriptPath_.generic_string();
        (void)langBridge_.OpenOrUpdateDocument(docPath, code);
        const int line0 = std::max(0, readHostInt("PendingCodeLine", 0));
        const int col0 = std::max(0, readHostInt("PendingCodeCol", 0));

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
    }
    if (cmd == "code_format" && rootObj.valid()) {
        if (activeScriptPath_.empty()) return false;
        std::string code;
        aero::UnifiedValue bufVal{};
        if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
            (void)ReadUnifiedValueString(appHost_, bufVal, code);
        }
        if (code.empty()) {
            (void)ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", code);
        }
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
    }
    if (cmd == "code_hover" && rootObj.valid()) {
        if (activeScriptPath_.empty()) return false;
        const int line0 = std::max(0, readHostInt("PendingCodeLine", 0));
        const int col0 = std::max(0, readHostInt("PendingCodeCol", 0));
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
    }
    if ((cmd == "open_script_tab" || cmd == "close_script_tab") && rootObj.valid()) {
        std::string relPath;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingAssetPath", relPath) || relPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        const std::filesystem::path absTarget = rec ? rec->absolutePath : std::filesystem::path(relPath);
        if (cmd == "open_script_tab") {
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
    }

    // Game Viewport PIE Input Action Forwarding (Phase 6.3)
    if ((cmd == "game_input_down" || cmd == "game_input_up") && rootObj.valid()) {
        std::string action;
        if (ReadHostStringMember(appHost_, rootObj, "PendingInputAction", action) && !action.empty()) {
            const bool isDown = (cmd == "game_input_down");
            SetGameInputAction(action, isDown);
            if (action == "MoveUp") SetGameInputAction("MoveForward", isDown);
            if (action == "MoveDown") SetGameInputAction("MoveBack", isDown);
            return true;
        }
        return false;
    }

    // Viewport Pointer & Picking
    if (cmd == "viewport_pointer_down" && rootObj.valid()) {
        const float nx = readHostFloat("ViewportPointerX", 0.5f);
        const float ny = readHostFloat("ViewportPointerY", 0.5f);
        const int btn = readHostInt("ViewportButton", 0);
        const int mods = readHostInt("ViewportModifiers", 0);
        HandleViewportPointerDown(nx, ny, btn, mods);
        return true;
    }
    if (cmd == "viewport_pointer_move" && rootObj.valid()) {
        const float nx = readHostFloat("ViewportPointerX", lastPointerNormX_);
        const float ny = readHostFloat("ViewportPointerY", lastPointerNormY_);
        const int mods = readHostInt("ViewportModifiers", 0);
        HandleViewportPointerMove(nx, ny, mods);
        return true;
    }
    if (cmd == "viewport_pointer_up" && rootObj.valid()) {
        const float nx = readHostFloat("ViewportPointerX", lastPointerNormX_);
        const float ny = readHostFloat("ViewportPointerY", lastPointerNormY_);
        const int btn = readHostInt("ViewportButton", 0);
        HandleViewportPointerUp(nx, ny, btn);
        return true;
    }
    if (cmd == "viewport_wheel" && rootObj.valid()) {
        const float delta = readHostFloat("ViewportWheelDelta", 0.0f);
        HandleViewportWheel(delta);
        return true;
    }
    if (cmd == "viewport_pick" && rootObj.valid()) {
        const float nx = readHostFloat("LastViewportClickX", 0.5f);
        const float ny = readHostFloat("LastViewportClickY", 0.5f);
        const auto px = static_cast<std::uint32_t>(std::clamp(nx, 0.0f, 0.999f) * static_cast<float>(viewportRhi_.Width()));
        const auto py = static_cast<std::uint32_t>(std::clamp(ny, 0.0f, 0.999f) * static_cast<float>(viewportRhi_.Height()));
        const std::uint64_t picked = viewportRhi_.PickEntityAt(px, py);
        if (picked != 0) {
            SelectEntity(picked);
        }
        return picked != 0;
    }
    if (cmd == "select_entity" && rootObj.valid()) {
        aero::UnifiedValue idVal{};
        std::int64_t eid = 0;
        if (appHost_.ReadScriptMember(rootObj, "SelectedEntityId", idVal) && idVal.tryGetInt64(eid) && eid > 0) {
            SelectEntity(static_cast<std::uint64_t>(eid));
            return true;
        }
        return false;
    }
    if (cmd == "toggle_select_entity" && rootObj.valid()) {
        const int eid = readHostInt("PendingEntityId", readHostInt("SelectedEntityId", 0));
        if (eid > 0) {
            ToggleEntitySelection(static_cast<std::uint64_t>(eid));
            return true;
        }
        return false;
    }

    // Inspector Property Edit / Commit
    if ((cmd == "edit_prop" || cmd == "commit_prop") && rootObj.valid() && selectedEntityId_ != 0) {
        std::string propPath;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingPropPath", propPath);
        if (!propPath.empty()) {
            const float fv = readHostFloat("PendingFloatVal", 0.0f);
            bool bv = (fv > 0.5f);
            aero::UnifiedValue bVal{};
            if (appHost_.ReadScriptMember(rootObj, "PendingBoolVal", bVal)) {
                if (const auto* bp = std::get_if<bool>(&bVal)) bv = *bp;
            }
            std::string textVal;
            (void)ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", textVal);

            // First try extended built-in component fields (Camera, Light, Collider, Sprite/Mesh extras)
            if (ApplyBuiltInComponentPropertyEdit(selectedEntityId_, propPath, fv, bv, textVal, cmd == "commit_prop")) {
                return true;
            }

            aero_engine::ScenePropertyValue spVal(static_cast<double>(fv));
            if (propPath == "Entity/Active") {
                spVal = aero_engine::ScenePropertyValue(bv);
            } else if (propPath == "Entity/Name" || propPath == "Entity/UniqueName") {
                spVal = aero_engine::ScenePropertyValue(textVal);
            } else if (propPath == "SpriteRenderer2D/SortingOrder") {
                spVal = aero_engine::ScenePropertyValue(static_cast<std::int64_t>(std::lround(fv)));
            } else {
                const std::size_t slash = propPath.find('/');
                if (slash != std::string::npos) {
                    const std::string comp = propPath.substr(0, slash);
                    const std::string fieldName = propPath.substr(slash + 1u);
                    if (auto schema = pie_->GetInspectorSchema(comp)) {
                        for (const auto& f : schema->fields) {
                            if (f.name == fieldName) {
                                if (f.type == realscript::semantic::PrimitiveType::Bool) {
                                    spVal = aero_engine::ScenePropertyValue(bv);
                                } else if (f.type == realscript::semantic::PrimitiveType::Int || !f.enumOptions.empty()) {
                                    spVal = aero_engine::ScenePropertyValue(static_cast<std::int64_t>(std::lround(fv)));
                                } else if (f.type == realscript::semantic::PrimitiveType::String) {
                                    spVal = aero_engine::ScenePropertyValue(textVal);
                                }
                                break;
                            }
                        }
                    }
                }
            }

            const bool ok = pie_->ModifyPropertyInActiveDomain(
                selectedEntityId_,
                0u,
                propPath,
                spVal,
                "ui_inspector_" + propPath);
            if (cmd == "commit_prop") {
                transactionBus_.BreakCoalesceChain();
                if (propPath == "Entity/Name" || propPath == "Entity/UniqueName" || propPath == "Entity/Active") {
                    SyncOutlinerToUi();
                }
                SyncInspectorToUi();
                SyncStatusBarToUi();
            }
            return ok;
        }
    }
    if (cmd == "revert_override" && rootObj.valid() && selectedEntityId_ != 0) {
        std::string propPath;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingPropPath", propPath);
        if (!propPath.empty()) {
            if (auto* ent = activeScene_.FindEntity(selectedEntityId_); ent && ent->prefabInstance.has_value()) {
                const std::string suffix = "/" + propPath;
                std::uint64_t targetSubId = 0;
                for (const auto& [k, _] : ent->prefabInstance->overrides) {
                    if (k.size() > suffix.size() && k.compare(k.size() - suffix.size(), suffix.size(), suffix) == 0) {
                        targetSubId = static_cast<std::uint64_t>(std::strtoull(k.c_str(), nullptr, 10));
                        break;
                    }
                }
                if (targetSubId != 0 && activeScene_.RevertPrefabOverride(selectedEntityId_, targetSubId, propPath)) {
                    transactionBus_.BreakCoalesceChain();
                    SyncInspectorToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
        }
    }

    if (cmd == "language_changed" && rootObj.valid()) {
        std::string codeRead;
        if (ReadHostStringMember(appHost_, rootObj, "ActiveLanguageCode", codeRead) && !codeRead.empty()) {
            activeLanguageCode_ = codeRead;
        }
        SyncStatusBarToUi();
        SyncProfilerToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
        return true;
    }

    // Content Drawer 2.0 Commands (Phase 6.4)
    if (cmd == "refresh_assets") {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        SyncAssetBrowserToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "new_script" && !assetDb_.ProjectRoot().empty()) {
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string clsName = "NewBehaviour" + idxStr;
        const std::string relPath = "scripts/" + clsName + ".rs";
        const std::filesystem::path absPath = assetDb_.ProjectRoot() / relPath;
        const std::string code =
            "module GameScripts;\n\n"
            "import Aero.Engine;\n\n"
            "public class " + clsName + " {\n"
            "    public double Speed = 2.0;\n\n"
            "    public void OnStart() {\n"
            "        Log(\"" + clsName + " initialized\");\n"
            "    }\n\n"
            "    public void OnUpdate(double dt) {\n"
            "    }\n"
            "}\n";
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool written = WriteFileUtf8(absPath, code);
        if (written) (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (written) {
            lastReloadStats_ = pie_->CompileOrHotReloadScripts(GatherProjectScriptsAndGraphs());
            OpenScriptInTab(absPath, true);
            SyncAssetBrowserToUi();
            SyncInspectorToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new script: " + relPath);
            return true;
        }
        return false;
    }
    if (cmd == "new_scene" && !assetDb_.ProjectRoot().empty()) {
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string sceneName = "NewScene" + idxStr;
        const std::string relPath = "scenes/" + sceneName + ".ascene";
        const std::filesystem::path absPath = assetDb_.ProjectRoot() / relPath;

        aero_engine::SceneDocument doc;
        doc.SetSceneName(sceneName);
        doc.SetGuid(realscript::text::AssetGuid::fromAssetPath(relPath));
        auto& camEnt = doc.CreateEntity("MainCamera");
        camEnt.localTransform.position = {0.0f, 3.0f, 8.0f};
        camEnt.camera = aero_engine::CameraComponent{};
        auto& lightEnt = doc.CreateEntity("SunLight");
        lightEnt.localTransform.position = {0.0f, 8.0f, 4.0f};
        lightEnt.dirLight3D = aero_engine::DirectionalLight3D{};

        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool saved = doc.SaveToFile(absPath, nullptr);
        if (saved) (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (saved) {
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", "Created new scene: " + relPath);
            return true;
        }
        return false;
    }
    if (cmd == "inspect_asset_refs" && rootObj.valid()) {
        std::string relPath;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingAssetPath", relPath) || relPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        if (!rec) return false;
        const auto refs = assetDb_.GetReferencers(rec->guid);
        lastAssetReferencerPaths_.clear();
        std::string summary;
        for (const auto& rg : refs) {
            if (const auto* rrec = assetDb_.FindByGuid(rg)) {
                lastAssetReferencerPaths_.push_back(rrec->relativePath);
                if (!summary.empty()) summary += ", ";
                summary += rrec->relativePath;
            }
        }
        const std::string banner = lastAssetReferencerPaths_.empty()
            ? ("Refs for " + relPath + ": none (safe to delete)")
            : ("Refs for " + relPath + " (" + std::to_string(lastAssetReferencerPaths_.size()) + "): " + summary);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetAssetImpactText",
            {aero::UnifiedValue{aero::StringValue{std::string_view{banner}}},
             aero::UnifiedValue{!lastAssetReferencerPaths_.empty()}});
        AppendConsoleLog(ConsoleSeverity::Info, "Assets", banner);
        return true;
    }
    if (cmd == "safe_delete_asset" && rootObj.valid()) {
        std::string relPath;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingAssetPath", relPath) || relPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        if (!rec) return false;
        lastDeleteImpactReport_ = assetDb_.AnalyzeDeleteImpact(rec->guid);
        if (!lastDeleteImpactReport_.SafeToDelete()) {
            std::string blockers;
            for (const auto& p : lastDeleteImpactReport_.referencingAssetPaths) {
                if (!blockers.empty()) blockers += ", ";
                blockers += p;
            }
            const std::string warnMsg = "Blocked safe delete of " + relPath + " — referenced by: " + blockers;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetAssetImpactText",
                {aero::UnifiedValue{aero::StringValue{std::string_view{warnMsg}}},
                 aero::UnifiedValue{true}});
            AppendConsoleLog(ConsoleSeverity::Warn, "Assets", warnMsg);
            return false;
        }

        const std::filesystem::path absTarget = rec->absolutePath;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        std::error_code ec;
        const bool removed = std::filesystem::remove(absTarget, ec);
        std::filesystem::path sidecar = absTarget;
        sidecar += ".import";
        if (std::filesystem::exists(sidecar, ec)) {
            (void)std::filesystem::remove(sidecar, ec);
        }
        (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();

        if (removed) {
            const std::string msg = "Safe-deleted unreferenced asset: " + relPath;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetAssetImpactText",
                {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}},
                 aero::UnifiedValue{false}});
            AppendConsoleLog(ConsoleSeverity::Info, "Assets", msg);
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
        }
        return removed;
    }

    if (cmd == "open_asset" && rootObj.valid()) {
        std::string relPath;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingAssetPath", relPath) || relPath.empty()) {
            return false;
        }
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        if (!rec) return false;
        if (rec->kind == AssetKind::RealScript) {
            OpenScriptInTab(rec->absolutePath, true);
            return true;
        }
        if (rec->kind == AssetKind::Xaml) {
            activeXamlPath_ = rec->absolutePath;
            const std::string xamlText = ReadFileUtf8(activeXamlPath_);
            (void)xamlDesigner_.LoadSource(xamlText, nullptr);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{xamlText}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}}});
            return true;
        }
        if (rec->kind == AssetKind::StateGraph) {
            activeGraphPath_ = rec->absolutePath;
            StateGraphDocument gd;
            if (gd.ParseFromText(ReadFileUtf8(activeGraphPath_), nullptr)) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostClearStateGraph");
                for (const auto& st : gd.states) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddStateGraphNode",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{st.id}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{st.title}}},
                         aero::UnifiedValue{aero::FloatValue{st.x}},
                         aero::UnifiedValue{aero::FloatValue{st.y}}});
                }
                for (const auto& tr : gd.transitions) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddStateGraphLink",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{tr.fromStateId}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{tr.toStateId}}}});
                }
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"agraph"}}}});
                return true;
            }
            return false;
        }
        if (rec->kind == AssetKind::Scene) {
            if (activeScene_.LoadFromFile(rec->absolutePath, nullptr)) {
                activeScenePath_ = rec->absolutePath;
                selectedEntityId_ = activeScene_.Entities().empty() ? 0u : activeScene_.Entities().front().id;
                selectedEntityIds_.clear();
                if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);
                transactionBus_.Clear();
                SyncOutlinerToUi();
                SyncInspectorToUi();
                SyncSceneViewportOverlaysToUi();
                SyncStatusBarToUi();
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"viewport"}}}});
                return true;
            }
            return false;
        }
        return false;
    }
    if (cmd == "instantiate_prefab" && rootObj.valid()) {
        std::string relPath;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingAssetPath", relPath) || relPath.empty()) {
            return false;
        }
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        if (!rec || rec->kind != AssetKind::Scene) return false;
        aero_engine::EntityRecord tpl{};
        tpl.active = true;
        tpl.localTransform.position = {camera_.target.x, 0.5f, camera_.target.z};
        aero_engine::PrefabInstanceData pf{};
        pf.prefabGuid = rec->guid;
        pf.prefabPath = rec->relativePath;
        tpl.prefabInstance = std::move(pf);
        const std::string instName = rec->absolutePath.stem().string() + "_" + std::to_string(activeScene_.Entities().size() + 1u);
        auto createCmd = std::make_unique<CreateEntityCommand>(activeScene_, instName, 0u, tpl);
        auto* rawCmd = createCmd.get();
        if (transactionBus_.Commit(std::move(createCmd))) {
            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = rawCmd->CreatedEntityId();
            selectedEntityIds_ = {selectedEntityId_};
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "enter_prefab_isolation" && rootObj.valid()) {
        std::string relPath;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingAssetPath", relPath) || relPath.empty()) {
            return false;
        }
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        if (!rec || rec->kind != AssetKind::Scene) return false;
        if (assetDb_.EnterPrefabIsolation(activeScene_, rec->guid, nullptr)) {
            selectedEntityId_ = activeScene_.Entities().empty() ? 0u : activeScene_.Entities().front().id;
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
    }
    if (cmd == "exit_prefab_isolation") {
        if (!assetDb_.IsInPrefabIsolation()) return false;
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool exited = assetDb_.ExitPrefabIsolation(activeScene_, true, nullptr);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (exited) {
            selectedEntityId_ = activeScene_.Entities().empty() ? 0u : activeScene_.Entities().front().id;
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
    }

    // Profiler & RSBS Rewind
    if (cmd == "profiler_capture") {
        if (pie_->IsInPlaySession() && pie_->ActivePlayWorld()) {
            std::string snapErr;
            const bool ok = profiler_.CaptureWorldSnapshot(
                *pie_->ActivePlayWorld(),
                frameCounter_,
                static_cast<double>(frameCounter_) / 60.0,
                &snapErr);
            if (!ok) {
                AppendConsoleLog(ConsoleSeverity::Warn, "Profiler", snapErr);
            } else if (profiler_.SnapshotCount() > 0u) {
                currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
            }
            SyncProfilerToUi();
            return ok;
        }
        return false;
    }
    if (cmd == "profiler_rewind_prev" || cmd == "profiler_rewind_latest" || cmd == "profiler_rewind_index") {
        if (!pie_->ActivePlayWorld() || profiler_.SnapshotCount() == 0u) return false;
        std::size_t targetIdx = currentRewindSnapshotIndex_;
        if (cmd == "profiler_rewind_prev") {
            targetIdx = (currentRewindSnapshotIndex_ > 0u) ? (currentRewindSnapshotIndex_ - 1u) : 0u;
        } else if (cmd == "profiler_rewind_latest") {
            targetIdx = profiler_.SnapshotCount() - 1u;
        } else if (rootObj.valid()) {
            const int reqIdx = readHostInt("PendingRewindIndex", 0);
            targetIdx = static_cast<std::size_t>(std::clamp(reqIdx, 0, static_cast<int>(profiler_.SnapshotCount() - 1u)));
        }
        if (profiler_.RewindWorldToSnapshotIndex(targetIdx, *pie_->ActivePlayWorld(), nullptr)) {
            currentRewindSnapshotIndex_ = targetIdx;
            SyncInspectorToUi();
            SyncProfilerToUi();
            return true;
        }
        return false;
    }
    if (cmd == "profiler_clear") {
        profiler_.ClearSnapshots();
        currentRewindSnapshotIndex_ = 0u;
        SyncProfilerToUi();
        return true;
    }

    // Sequencer
    if (cmd == "seq_play") { sequencer_.Play(); SyncSequencerToUi(); return true; }
    if (cmd == "seq_pause") { sequencer_.Pause(); SyncSequencerToUi(); return true; }
    if (cmd == "seq_stop") {
        sequencer_.Stop();
        sequencer_.Seek(0.0, pie_->IsInPlaySession() ? nullptr : &activeScene_, pie_->ActivePlayWorld());
        SyncInspectorToUi();
        SyncSequencerToUi();
        return true;
    }
    if (cmd == "seq_seek" && rootObj.valid()) {
        const float targetTime = std::clamp(readHostFloat("PendingSequencerTime", 0.0f), 0.0f, static_cast<float>(activeSequencerClip_.Duration()));
        sequencer_.Seek(static_cast<double>(targetTime), pie_->IsInPlaySession() ? nullptr : &activeScene_, pie_->ActivePlayWorld());
        SyncInspectorToUi();
        SyncSequencerToUi();
        return true;
    }
    if (cmd == "seq_add_key_pos_x" && selectedEntityId_ != 0) {
        aero_engine::FloatVec3 pos{};
        if (!FindSelectedEntityWorldPosition(pos)) return false;
        aero_engine::FloatCurveTrack* trackPtr = nullptr;
        for (auto& tr : activeSequencerClip_.floatTracks) {
            if (tr.targetEntityId == selectedEntityId_ && tr.componentPropPath == "Transform/Position.X") {
                trackPtr = &tr;
                break;
            }
        }
        if (!trackPtr) {
            activeSequencerClip_.floatTracks.push_back(aero_engine::FloatCurveTrack{
                selectedEntityId_, "Transform/Position.X", {}});
            trackPtr = &activeSequencerClip_.floatTracks.back();
        }
        const double t = sequencer_.CurrentTime();
        bool updated = false;
        for (auto& k : trackPtr->keys) {
            if (std::fabs(k.time - t) < 1e-3) {
                k.value = pos.x;
                updated = true;
                break;
            }
        }
        if (!updated) {
            trackPtr->keys.push_back(aero_engine::FloatKeyframe{
                t, pos.x, 0.0f, 0.0f, aero_engine::KeyframeInterpMode::Linear});
            std::sort(trackPtr->keys.begin(), trackPtr->keys.end(), [](const auto& a, const auto& b) {
                return a.time < b.time;
            });
        }
        sequencer_.SetClip(&activeSequencerClip_);
        SyncSequencerToUi();
        return true;
    }

    // Multi-Window Tear-Off & AOT Export
    if (cmd == "toggle_tearoff_code" && rootObj.valid()) {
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
        } else {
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
        }
    }
    if (cmd == "export_aot") {
        UpdateMouseCursor(true);
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const std::filesystem::path outDir = assetDb_.ProjectRoot().empty()
            ? (config_.studioRootDir / "build_aot")
            : (assetDb_.ProjectRoot() / "build_aot");
        lastAotReport_ = packager_.CookAndExportNativeAot(activeScene_.Guid(), outDir, "AeroShippableGame");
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
    }
    return false;
}

bool StudioWorkbenchSession::ProcessPendingUiMailbox() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;

    aero::UnifiedValue seqVal{};
    std::int64_t seq = 0;
    if (!appHost_.ReadScriptMember(rootObj, "CommandSeq", seqVal) || !seqVal.tryGetInt64(seq)) {
        return false;
    }
    if (seq == lastHandledCommandSeq_) return false;
    lastHandledCommandSeq_ = seq;

    std::string cmd;
    if (ReadHostStringMember(appHost_, rootObj, "PendingCommand", cmd) && !cmd.empty()) {
        (void)ExecuteCommand(cmd);
        return true;
    }
    return false;
}

bool StudioWorkbenchSession::SyncSceneViewportSizeToLayout() {
    if (!sceneViewportNodeId_.IsValid() || !appHost_.World().IsAlive(sceneViewportNodeId_)) {
        return false;
    }
    const float vw = appHost_.World().GetLayoutRectScalar(sceneViewportNodeId_, aero::VisualLayoutRectQuery::Width);
    const float vh = appHost_.World().GetLayoutRectScalar(sceneViewportNodeId_, aero::VisualLayoutRectQuery::Height);
    if (!std::isfinite(vw) || !std::isfinite(vh) || vw < 64.0f || vh < 64.0f) {
        return false;
    }
    float renderScale = 1.0f;
    if (config_.enableHighDpi) {
        const float hostDpi = appHost_.WindowHost().DpiScale();
        if (std::isfinite(hostDpi) && hostDpi > 0.25f &&
            appHost_.WindowHost().Mode() != aero::NativeWindowMode::Win32GdiSoftware) {
            renderScale = std::clamp(hostDpi, 0.5f, 2.0f);
        }
    }
    const std::uint32_t targetW = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::lround(static_cast<double>(vw) * static_cast<double>(renderScale))),
        64u,
        2560u);
    const std::uint32_t targetH = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::lround(static_cast<double>(vh) * static_cast<double>(renderScale))),
        64u,
        2560u);
    const std::int32_t dw = static_cast<std::int32_t>(targetW) - static_cast<std::int32_t>(viewportRhi_.Width());
    const std::int32_t dh = static_cast<std::int32_t>(targetH) - static_cast<std::int32_t>(viewportRhi_.Height());
    if (std::abs(dw) >= 2 || std::abs(dh) >= 2) {
        return viewportRhi_.Resize(targetW, targetH);
    }
    return false;
}

bool StudioWorkbenchSession::SyncGameViewportSizeToLayout() {
    if (!gameViewportNodeId_.IsValid() || !appHost_.World().IsAlive(gameViewportNodeId_)) {
        return false;
    }
    const float vw = appHost_.World().GetLayoutRectScalar(gameViewportNodeId_, aero::VisualLayoutRectQuery::Width);
    const float vh = appHost_.World().GetLayoutRectScalar(gameViewportNodeId_, aero::VisualLayoutRectQuery::Height);
    if (!std::isfinite(vw) || !std::isfinite(vh) || vw < 64.0f || vh < 64.0f) {
        return false;
    }
    float renderScale = 1.0f;
    if (config_.enableHighDpi) {
        const float hostDpi = appHost_.WindowHost().DpiScale();
        if (std::isfinite(hostDpi) && hostDpi > 0.25f &&
            appHost_.WindowHost().Mode() != aero::NativeWindowMode::Win32GdiSoftware) {
            renderScale = std::clamp(hostDpi, 0.5f, 2.0f);
        }
    }
    const std::uint32_t targetW = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::lround(static_cast<double>(vw) * static_cast<double>(renderScale))),
        64u,
        2560u);
    const std::uint32_t targetH = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::lround(static_cast<double>(vh) * static_cast<double>(renderScale))),
        64u,
        2560u);
    const std::int32_t dw = static_cast<std::int32_t>(targetW) - static_cast<std::int32_t>(gameViewportRhi_.Width());
    const std::int32_t dh = static_cast<std::int32_t>(targetH) - static_cast<std::int32_t>(gameViewportRhi_.Height());
    if (std::abs(dw) >= 2 || std::abs(dh) >= 2) {
        return gameViewportRhi_.Resize(targetW, targetH);
    }
    return false;
}

void StudioWorkbenchSession::ComputePrimaryGameCamera() {
    const auto entities = pie_->CurrentViewportEntities();
    const aero_engine::FlattenedEntity* chosenCam = nullptr;
    for (const auto& fe : entities) {
        if (fe.resolved.active && fe.resolved.camera.has_value()) {
            if (fe.resolved.camera->isPrimary) {
                chosenCam = &fe;
                break;
            }
            if (!chosenCam) chosenCam = &fe;
        }
    }
    if (!chosenCam) {
        gameCamera_ = camera_;
        return;
    }
    const auto& cam = *chosenCam->resolved.camera;
    gameCamera_.projection = cam.projection;
    gameCamera_.fovDegrees = cam.fovDegrees;
    gameCamera_.orthoHalfHeight = cam.orthoHalfHeight;
    gameCamera_.nearPlane = cam.nearPlane;
    gameCamera_.farPlane = cam.farPlane;

    aero_engine::FloatVec3 pos = chosenCam->resolved.localTransform.position;
    if (chosenCam->prefabSubEntityId == 0u && !pie_->IsInPlaySession() && chosenCam->documentEntityId != 0u) {
        const auto wm = activeScene_.ComputeWorldMatrix(chosenCam->documentEntityId);
        const auto o = wm.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
        pos = {o.x, o.y, o.z};
    }
    gameCamera_.position = pos;

    constexpr float kDeg2Rad = 0.017453292519943295f;
    const float pitch = chosenCam->resolved.localTransform.rotationEulerDeg.x * kDeg2Rad;
    const float yaw = chosenCam->resolved.localTransform.rotationEulerDeg.y * kDeg2Rad;
    const float fx = -std::sin(yaw) * std::cos(pitch);
    const float fy = std::sin(pitch);
    const float fz = -std::cos(yaw) * std::cos(pitch);
    gameCamera_.target = {pos.x + fx * 10.0f, pos.y + fy * 10.0f, pos.z + fz * 10.0f};
}

void StudioWorkbenchSession::RenderSceneViewportAndPublishTexture() {
    (void)SyncSceneViewportSizeToLayout();

    aero_engine::WorldRenderOptions opts{};
    opts.selectedEntityId = selectedEntityId_;
    opts.gizmoMode = gizmoMode_;
    opts.activeGizmoAxis = activeGizmoAxis_;
    opts.hoveredGizmoAxis = hoveredGizmoAxis_;
    opts.assetRootDir = assetDb_.ProjectRoot();
    opts.drawWorldGrid = drawWorldGrid_;
    opts.draw2DColliderGizmos = draw2DColliderGizmos_;
    opts.drawSelectionOutline = true;

    const auto entities = pie_->CurrentViewportEntities();
    worldRenderer_.RenderFlattenedScene(viewportRhi_, entities, camera_, opts);

    const bool zeroCopy = viewportRhi_.HasZeroCopyGlTexture();
    appHost_.RegisterExternalViewportTexture(
        "viewport://scene_main",
        viewportRhi_.GlColorTextureId(),
        viewportRhi_.Width(),
        viewportRhi_.Height(),
        zeroCopy,
        zeroCopy ? std::vector<std::uint8_t>{} : viewportRhi_.ColorPixels());
}

void StudioWorkbenchSession::RenderGameViewportAndPublishTexture() {
    (void)SyncGameViewportSizeToLayout();
    ComputePrimaryGameCamera();

    aero_engine::WorldRenderOptions opts{};
    opts.selectedEntityId = 0u;
    opts.assetRootDir = assetDb_.ProjectRoot();
    opts.drawWorldGrid = false;
    opts.draw2DColliderGizmos = false;
    opts.drawSelectionOutline = false;

    const auto entities = pie_->CurrentViewportEntities();
    worldRenderer_.RenderFlattenedScene(gameViewportRhi_, entities, gameCamera_, opts);

    const bool zeroCopy = gameViewportRhi_.HasZeroCopyGlTexture();
    appHost_.RegisterExternalViewportTexture(
        "viewport://game_main",
        gameViewportRhi_.GlColorTextureId(),
        gameViewportRhi_.Width(),
        gameViewportRhi_.Height(),
        zeroCopy,
        zeroCopy ? std::vector<std::uint8_t>{} : gameViewportRhi_.ColorPixels());
}

void StudioWorkbenchSession::SyncGameViewportHudToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const bool inPie = pie_->IsInPlaySession();
    const std::string projStr = (gameCamera_.projection == aero_engine::CameraProjectionKind::Orthographic2D) ? "2D Game Cam" : "3D Game Cam";
    const std::string badge = projStr + " | " + (inPie ? "LIVE PIE (WASD/Arrows/Space)" : "Edit Preview");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetGameViewportState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{badge}}},
         aero::UnifiedValue{inPie}});

    if (!inPie) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameHudXaml",
            {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{false}});
        return;
    }

    std::string hudXaml;
    const auto xamls = assetDb_.AssetsOfKind(AssetKind::Xaml);
    const AssetRecord* hudRec = nullptr;
    for (const auto& xr : xamls) {
        if (xr.relativePath.find("HudOverlay") != std::string::npos ||
            xr.relativePath.find("DebugHud") != std::string::npos ||
            xr.relativePath.find("Hud") != std::string::npos) {
            hudRec = &xr;
            break;
        }
    }
    if (!hudRec && !xamls.empty()) hudRec = &xamls.front();
    if (hudRec) {
        std::error_code ec;
        if (!activeXamlPath_.empty() && std::filesystem::equivalent(hudRec->absolutePath, activeXamlPath_, ec) &&
            !xamlDesigner_.SourceText().empty()) {
            hudXaml = xamlDesigner_.SourceText();
        } else {
            hudXaml = ReadFileUtf8(hudRec->absolutePath);
        }
    } else if (!xamlDesigner_.SourceText().empty()) {
        hudXaml = xamlDesigner_.SourceText();
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetGameHudXaml",
        {aero::UnifiedValue{aero::StringValue{std::string_view{hudXaml}}},
         aero::UnifiedValue{!hudXaml.empty()}});
}

void StudioWorkbenchSession::SyncSceneViewportOverlaysToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    bool showCamPip = false;
    std::string camName;
    if (selectedEntityId_ != 0u) {
        if (const auto* ent = activeScene_.FindEntity(selectedEntityId_); ent && ent->camera.has_value()) {
            showCamPip = true;
            camName = ent->name;
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSceneViewportOverlayState",
        {aero::UnifiedValue{drawWorldGrid_},
         aero::UnifiedValue{draw2DColliderGizmos_},
         aero::UnifiedValue{localGizmoSpace_},
         aero::UnifiedValue{showCamPip},
         aero::UnifiedValue{aero::StringValue{std::string_view{camName}}}});
}

void StudioWorkbenchSession::SyncOutlinerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearOutliner");
    for (const auto& e : activeScene_.Entities()) {
        std::string label = e.name;
        if (!e.uniqueName.empty()) label += " (%" + e.uniqueName + ")";
        if (e.prefabInstance.has_value()) label += " [Prefab]";
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddOutlinerNode",
            {aero::UnifiedValue{static_cast<std::int64_t>(e.id)},
             aero::UnifiedValue{static_cast<std::int64_t>(e.parentId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{label}}},
             aero::UnifiedValue{e.active},
             aero::UnifiedValue{IsEntitySelected(e.id)},
             aero::UnifiedValue{e.prefabInstance.has_value()}});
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
}

void StudioWorkbenchSession::SyncInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginInspector");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorExtras");

    if (selectedEntityId_ == 0) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetPrefabActionBar",
            {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}, aero::UnifiedValue{static_cast<std::int64_t>(0)}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetBuiltInComponentPresence",
            {aero::UnifiedValue{false}, aero::UnifiedValue{false}, aero::UnifiedValue{false},
             aero::UnifiedValue{false}, aero::UnifiedValue{false}, aero::UnifiedValue{false}, aero::UnifiedValue{false}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
        return;
    }

    const auto entities = pie_->CurrentViewportEntities();
    const aero_engine::FlattenedEntity* sel = nullptr;
    for (const auto& fe : entities) {
        if (fe.documentEntityId == selectedEntityId_ || fe.resolved.id == selectedEntityId_) {
            sel = &fe;
            break;
        }
    }
    if (!sel) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
        return;
    }

    const aero_engine::EntityRecord* docEnt = activeScene_.FindEntity(selectedEntityId_);

    // Prefab Overrides Action Bar
    if (docEnt && docEnt->prefabInstance.has_value()) {
        const auto& pf = *docEnt->prefabInstance;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetPrefabActionBar",
            {aero::UnifiedValue{true},
             aero::UnifiedValue{aero::StringValue{std::string_view{pf.prefabPath}}},
             aero::UnifiedValue{static_cast<std::int64_t>(pf.overrides.size())}});
    } else {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetPrefabActionBar",
            {aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)}});
    }

    // Built-in Component Presence for "+ Component" Popup
    const aero_engine::EntityRecord& r = sel->resolved;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetBuiltInComponentPresence",
        {aero::UnifiedValue{r.mesh3D.has_value()},
         aero::UnifiedValue{r.sprite2D.has_value()},
         aero::UnifiedValue{r.tilemap2D.has_value()},
         aero::UnifiedValue{r.camera.has_value()},
         aero::UnifiedValue{r.dirLight3D.has_value()},
         aero::UnifiedValue{r.collider2D.has_value()},
         aero::UnifiedValue{r.collider3D.has_value()}});

    // Discovered Scripts for "+ Script" Popup
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
    for (const auto& st : pie_->AvailableScriptTypes()) {
        bool attached = false;
        for (const auto& sc : r.scripts) {
            if (sc.canonicalTypeName == st) { attached = true; break; }
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAvailableScript",
            {aero::UnifiedValue{aero::StringValue{std::string_view{st}}},
             aero::UnifiedValue{attached}});
    }

    auto addFloat = [&](std::string_view cat, std::string_view path, std::string_view label, float val, float step) {
        const bool ov = sel->overriddenPaths.count(std::string(path)) > 0;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorFloat",
            {aero::UnifiedValue{aero::StringValue{cat}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::FloatValue{val}},
             aero::UnifiedValue{aero::FloatValue{step}},
             aero::UnifiedValue{ov}});
    };
    auto addFloatRange = [&](std::string_view cat, std::string_view path, std::string_view label, float val, float step, float mn, float mx) {
        const bool ov = sel->overriddenPaths.count(std::string(path)) > 0;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorFloatRange",
            {aero::UnifiedValue{aero::StringValue{cat}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::FloatValue{val}},
             aero::UnifiedValue{aero::FloatValue{step}},
             aero::UnifiedValue{aero::FloatValue{mn}},
             aero::UnifiedValue{aero::FloatValue{mx}},
             aero::UnifiedValue{ov}});
    };
    auto addInt = [&](std::string_view cat, std::string_view path, std::string_view label, int val) {
        const bool ov = sel->overriddenPaths.count(std::string(path)) > 0;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorInt",
            {aero::UnifiedValue{aero::StringValue{cat}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{static_cast<std::int64_t>(val)},
             aero::UnifiedValue{ov}});
    };
    auto addIntRange = [&](std::string_view cat, std::string_view path, std::string_view label, int val, int mn, int mx) {
        const bool ov = sel->overriddenPaths.count(std::string(path)) > 0;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorIntRange",
            {aero::UnifiedValue{aero::StringValue{cat}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{static_cast<std::int64_t>(val)},
             aero::UnifiedValue{static_cast<std::int64_t>(mn)},
             aero::UnifiedValue{static_cast<std::int64_t>(mx)},
             aero::UnifiedValue{ov}});
    };
    auto addBool = [&](std::string_view cat, std::string_view path, std::string_view label, bool val) {
        const bool ov = sel->overriddenPaths.count(std::string(path)) > 0;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorBool",
            {aero::UnifiedValue{aero::StringValue{cat}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{val},
             aero::UnifiedValue{ov}});
    };
    auto addString = [&](std::string_view cat, std::string_view path, std::string_view label, std::string_view val) {
        const bool ov = sel->overriddenPaths.count(std::string(path)) > 0;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorString",
            {aero::UnifiedValue{aero::StringValue{cat}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::StringValue{val}},
             aero::UnifiedValue{ov}});
    };
    auto addEnumPicker = [&](std::string_view path, std::string_view label, std::string_view csv, int curVal) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorEnumPicker",
            {aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::StringValue{csv}},
             aero::UnifiedValue{static_cast<std::int64_t>(curVal)}});
    };

    // 1. Entity identity
    addString("Entity", "Entity/Name", "Name", r.name);
    addString("Entity", "Entity/UniqueName", "%UniqueName", r.uniqueName);
    addBool("Entity", "Entity/Active", "Active", r.active);

    // 2. Transform (Position / Rotation / Scale)
    const auto& tr = r.localTransform;
    addFloat("Transform", "Transform/Position.X", "Position X", tr.position.x, 0.25f);
    addFloat("Transform", "Transform/Position.Y", "Position Y", tr.position.y, 0.25f);
    addFloat("Transform", "Transform/Position.Z", "Position Z", tr.position.z, 0.25f);
    addFloat("Transform", "Transform/Rotation.X", "Rotation X", tr.rotationEulerDeg.x, 1.0f);
    addFloat("Transform", "Transform/Rotation.Y", "Rotation Y", tr.rotationEulerDeg.y, 1.0f);
    addFloat("Transform", "Transform/Rotation.Z", "Rotation Z", tr.rotationEulerDeg.z, 1.0f);
    addFloat("Transform", "Transform/Scale.X", "Scale X", tr.scale.x, 0.1f);
    addFloat("Transform", "Transform/Scale.Y", "Scale Y", tr.scale.y, 0.1f);
    addFloat("Transform", "Transform/Scale.Z", "Scale Z", tr.scale.z, 0.1f);

    // 3. Complete Built-in Components (Phase 6.2)
    if (r.camera.has_value()) {
        const auto& c = *r.camera;
        const int projInt = static_cast<int>(c.projection);
        addIntRange("CameraComponent", "CameraComponent/Projection", "Projection (0=3D,1=2D)", projInt, 0, 1);
        addEnumPicker("CameraComponent/Projection", "Camera Projection", "Perspective3D=0;Orthographic2D=1", projInt);
        addFloatRange("CameraComponent", "CameraComponent/FOV", "FOV (deg)", c.fovDegrees, 1.0f, 10.0f, 160.0f);
        addFloatRange("CameraComponent", "CameraComponent/OrthoHalfHeight", "Ortho Half H", c.orthoHalfHeight, 0.25f, 0.25f, 200.0f);
        addFloatRange("CameraComponent", "CameraComponent/Near", "Near Plane", c.nearPlane, 0.05f, 0.005f, 100.0f);
        addFloatRange("CameraComponent", "CameraComponent/Far", "Far Plane", c.farPlane, 5.0f, 1.0f, 10000.0f);
        addBool("CameraComponent", "CameraComponent/Primary", "Is Primary", c.isPrimary);
    }
    if (r.dirLight3D.has_value()) {
        const auto& l = *r.dirLight3D;
        addFloatRange("DirectionalLight3D", "DirectionalLight3D/ColorR", "Color R", l.color.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("DirectionalLight3D", "DirectionalLight3D/ColorG", "Color G", l.color.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("DirectionalLight3D", "DirectionalLight3D/ColorB", "Color B", l.color.b, 0.05f, 0.0f, 1.0f);
        addFloatRange("DirectionalLight3D", "DirectionalLight3D/Intensity", "Intensity", l.intensity, 0.1f, 0.0f, 20.0f);
        addBool("DirectionalLight3D", "DirectionalLight3D/CastShadows", "Cast Shadows", l.castShadows);
    }
    if (r.mesh3D.has_value()) {
        const auto& m = *r.mesh3D;
        const int primInt = static_cast<int>(m.primitive);
        addIntRange("MeshRenderer3D", "MeshRenderer3D/Primitive", "Primitive (0..3)", primInt, 0, 3);
        addEnumPicker("MeshRenderer3D/Primitive", "Mesh Primitive", "Cube=0;Sphere=1;Plane=2;glTF=3", primInt);
        addString("MeshRenderer3D", "MeshRenderer3D/MeshPath", "Mesh Path", m.meshPath);
        addFloatRange("MeshRenderer3D", "MeshRenderer3D/Metallic", "Metallic", m.metallic, 0.05f, 0.0f, 1.0f);
        addFloatRange("MeshRenderer3D", "MeshRenderer3D/Roughness", "Roughness", m.roughness, 0.05f, 0.0f, 1.0f);
        addFloatRange("MeshRenderer3D", "MeshRenderer3D/ColorR", "Albedo R", m.albedo.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("MeshRenderer3D", "MeshRenderer3D/ColorG", "Albedo G", m.albedo.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("MeshRenderer3D", "MeshRenderer3D/ColorB", "Albedo B", m.albedo.b, 0.05f, 0.0f, 1.0f);
        addBool("MeshRenderer3D", "MeshRenderer3D/Unlit", "Unlit", m.unlit);
    }
    if (r.sprite2D.has_value()) {
        const auto& s = *r.sprite2D;
        addFloatRange("SpriteRenderer2D", "SpriteRenderer2D/ColorR", "Color R", s.color.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("SpriteRenderer2D", "SpriteRenderer2D/ColorG", "Color G", s.color.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("SpriteRenderer2D", "SpriteRenderer2D/ColorB", "Color B", s.color.b, 0.05f, 0.0f, 1.0f);
        addFloatRange("SpriteRenderer2D", "SpriteRenderer2D/ColorA", "Color A", s.color.a, 0.05f, 0.0f, 1.0f);
        addFloatRange("SpriteRenderer2D", "SpriteRenderer2D/SizeX", "Size X", s.size.x, 0.1f, 0.05f, 200.0f);
        addFloatRange("SpriteRenderer2D", "SpriteRenderer2D/SizeY", "Size Y", s.size.y, 0.1f, 0.05f, 200.0f);
        addInt("SpriteRenderer2D", "SpriteRenderer2D/SortingOrder", "Sort Order", s.sortingOrder);
        addString("SpriteRenderer2D", "SpriteRenderer2D/TexturePath", "Texture Path", s.texturePath);
    }
    if (r.tilemap2D.has_value()) {
        const auto& tm = *r.tilemap2D;
        addIntRange("Tilemap2D", "Tilemap2D/Width", "Grid Width", tm.width, 1, 256);
        addIntRange("Tilemap2D", "Tilemap2D/Height", "Grid Height", tm.height, 1, 256);
        addFloatRange("Tilemap2D", "Tilemap2D/TileSize", "Tile Size", tm.tileSize, 0.1f, 0.1f, 32.0f);
        addFloatRange("Tilemap2D", "Tilemap2D/ColorR", "Tile R", tm.tileColor.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("Tilemap2D", "Tilemap2D/ColorG", "Tile G", tm.tileColor.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("Tilemap2D", "Tilemap2D/ColorB", "Tile B", tm.tileColor.b, 0.05f, 0.0f, 1.0f);
    }
    if (r.collider2D.has_value()) {
        const auto& c = *r.collider2D;
        addFloatRange("Collider2D", "Collider2D/ExtentsX", "Extents X", c.halfExtents.x, 0.1f, 0.05f, 100.0f);
        addFloatRange("Collider2D", "Collider2D/ExtentsY", "Extents Y", c.halfExtents.y, 0.1f, 0.05f, 100.0f);
        addFloat("Collider2D", "Collider2D/OffsetX", "Offset X", c.offset.x, 0.1f);
        addFloat("Collider2D", "Collider2D/OffsetY", "Offset Y", c.offset.y, 0.1f);
        addBool("Collider2D", "Collider2D/Trigger", "Is Trigger", c.isTrigger);
        addIntRange("Collider2D", "Collider2D/Layer", "Layer Mask", static_cast<int>(c.layerMask), 0, 65535);
    }
    if (r.collider3D.has_value()) {
        const auto& c = *r.collider3D;
        addFloatRange("Collider3D", "Collider3D/ExtentsX", "Extents X", c.halfExtents.x, 0.1f, 0.05f, 100.0f);
        addFloatRange("Collider3D", "Collider3D/ExtentsY", "Extents Y", c.halfExtents.y, 0.1f, 0.05f, 100.0f);
        addFloatRange("Collider3D", "Collider3D/ExtentsZ", "Extents Z", c.halfExtents.z, 0.1f, 0.05f, 100.0f);
        addFloat("Collider3D", "Collider3D/OffsetX", "Offset X", c.offset.x, 0.1f);
        addFloat("Collider3D", "Collider3D/OffsetY", "Offset Y", c.offset.y, 0.1f);
        addFloat("Collider3D", "Collider3D/OffsetZ", "Offset Z", c.offset.z, 0.1f);
        addBool("Collider3D", "Collider3D/Trigger", "Is Trigger", c.isTrigger);
        addIntRange("Collider3D", "Collider3D/Layer", "Layer Mask", static_cast<int>(c.layerMask), 0, 65535);
    }

    // 4. All attached scripts & full InspectorTypeSchema metadata + Signals
    for (const auto& sc : r.scripts) {
        if (auto schema = pie_->GetInspectorSchema(sc.canonicalTypeName)) {
            for (const auto& f : schema->fields) {
                if (f.hiddenInInspector) continue;
                const std::string fullPath = sc.canonicalTypeName + "/" + f.name;
                std::string category = sc.canonicalTypeName;
                if (!f.exportCategory.empty()) category += " / " + f.exportCategory;
                if (!f.exportGroup.empty()) category += " [" + f.exportGroup + "]";
                std::string displayLabel = f.name;
                if (!f.tooltip.empty() && f.tooltip.size() <= 24u) {
                    displayLabel += " (" + f.tooltip + ")";
                }

                aero_engine::ScenePropertyValue val{};
                bool hasVal = false;
                if (pie_->IsInPlaySession() && pie_->ActivePlayWorld() &&
                    pie_->ActivePlayWorld()->ReadLiveScriptProperty(selectedEntityId_, sc.canonicalTypeName, f.name, val)) {
                    hasVal = true;
                } else if (const auto it = sc.properties.find(f.name); it != sc.properties.end()) {
                    val = it->second;
                    hasVal = true;
                }

                if (!f.enumOptions.empty()) {
                    int ivOut = 0;
                    if (hasVal) {
                        if (const auto* iv = std::get_if<std::int64_t>(&val.data)) ivOut = static_cast<int>(*iv);
                        else if (const auto* d = std::get_if<double>(&val.data)) ivOut = static_cast<int>(*d);
                    }
                    std::string csv;
                    for (const auto& opt : f.enumOptions) {
                        if (!csv.empty()) csv += ";";
                        csv += opt.name + "=" + std::to_string(opt.value);
                    }
                    addInt(category, fullPath, displayLabel, ivOut);
                    addEnumPicker(fullPath, f.name, csv, ivOut);
                } else if (f.type == realscript::semantic::PrimitiveType::Float ||
                           f.type == realscript::semantic::PrimitiveType::Double) {
                    float fv = 0.0f;
                    if (hasVal) {
                        if (const auto* d = std::get_if<double>(&val.data)) fv = static_cast<float>(*d);
                        else if (const auto* iv = std::get_if<std::int64_t>(&val.data)) fv = static_cast<float>(*iv);
                    }
                    if (f.rangeMin.has_value() || f.rangeMax.has_value()) {
                        const float mn = f.rangeMin.has_value() ? static_cast<float>(*f.rangeMin) : -100000.0f;
                        const float mx = f.rangeMax.has_value() ? static_cast<float>(*f.rangeMax) : 100000.0f;
                        addFloatRange(category, fullPath, displayLabel, fv, 0.25f, mn, mx);
                    } else {
                        addFloat(category, fullPath, displayLabel, fv, 0.25f);
                    }
                } else if (f.type == realscript::semantic::PrimitiveType::Int) {
                    int ivOut = 0;
                    if (hasVal) {
                        if (const auto* iv = std::get_if<std::int64_t>(&val.data)) ivOut = static_cast<int>(*iv);
                        else if (const auto* d = std::get_if<double>(&val.data)) ivOut = static_cast<int>(*d);
                    }
                    if (f.rangeMin.has_value() || f.rangeMax.has_value()) {
                        const int mn = f.rangeMin.has_value() ? static_cast<int>(*f.rangeMin) : -1000000;
                        const int mx = f.rangeMax.has_value() ? static_cast<int>(*f.rangeMax) : 1000000;
                        addIntRange(category, fullPath, displayLabel, ivOut, mn, mx);
                    } else {
                        addInt(category, fullPath, displayLabel, ivOut);
                    }
                } else if (f.type == realscript::semantic::PrimitiveType::Bool) {
                    bool bvOut = false;
                    if (hasVal) {
                        if (const auto* bp = std::get_if<bool>(&val.data)) bvOut = *bp;
                    }
                    addBool(category, fullPath, displayLabel, bvOut);
                } else if (f.type == realscript::semantic::PrimitiveType::String) {
                    std::string svOut;
                    if (hasVal) {
                        if (const auto* sp = std::get_if<std::string>(&val.data)) svOut = *sp;
                    }
                    addString(category, fullPath, displayLabel, svOut);
                }
            }

            // Godot-style Signals summary section
            for (const auto& sig : schema->signals) {
                std::string paramSummary;
                for (std::size_t pi = 0; pi < sig.parameters.size(); ++pi) {
                    if (pi > 0) paramSummary += ", ";
                    paramSummary += sig.parameters[pi].typeName + " " + sig.parameters[pi].name;
                }
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddInspectorSignal",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{sc.canonicalTypeName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{sig.name}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{paramSummary}}}});
            }
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
}

void StudioWorkbenchSession::SyncAssetBrowserToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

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
            default: break;
        }
        const bool isPrefab = (rec.kind == AssetKind::Scene);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAsset",
            {aero::UnifiedValue{aero::StringValue{std::string_view{rec.relativePath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{kindTag}}},
             aero::UnifiedValue{isPrefab}});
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

void StudioWorkbenchSession::SyncProfilerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const std::string summary =
        profiler_.FormatSummaryReport() +
        " | RSBS Snapshots: " + std::to_string(profiler_.SnapshotCount()) +
        " | Index: " + std::to_string(currentRewindSnapshotIndex_) +
        " | RHI: " + std::string(viewportRhi_.BackendName());
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetProfilerState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{summary}}},
         aero::UnifiedValue{static_cast<std::int64_t>(profiler_.SnapshotCount())},
         aero::UnifiedValue{static_cast<std::int64_t>(currentRewindSnapshotIndex_)}});
}

void StudioWorkbenchSession::SyncSequencerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::size_t keyCount = 0;
    for (const auto& tr : activeSequencerClip_.floatTracks) {
        keyCount += tr.keys.size();
    }
    char buf[160]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "Clip: %s | t=%.2fs / %.2fs | %s | Tracks=%zu | Keys=%zu",
        activeSequencerClip_.Name().c_str(),
        sequencer_.CurrentTime(),
        activeSequencerClip_.Duration(),
        sequencer_.IsPlaying() ? "PLAYING" : "PAUSED",
        activeSequencerClip_.floatTracks.size(),
        keyCount);
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSequencerState",
        {aero::UnifiedValue{aero::FloatValue{static_cast<float>(sequencer_.CurrentTime())}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(activeSequencerClip_.Duration())}},
         aero::UnifiedValue{sequencer_.IsPlaying()},
         aero::UnifiedValue{aero::StringValue{std::string_view{buf}}}});
}

void StudioWorkbenchSession::SyncStatusBarToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string modeStr = "EDIT MODE";
    if (pie_->Mode() == EditorSessionMode::Playing) modeStr = "PLAYING (ISOLATED HEAP)";
    else if (pie_->Mode() == EditorSessionMode::Paused) modeStr = "PAUSED";

    const std::string gizmoStr = (gizmoMode_ == aero_engine::TransformGizmoMode::Translate)
        ? "Move"
        : ((gizmoMode_ == aero_engine::TransformGizmoMode::Rotate) ? "Rot" : "Scale");
    const std::string snapStr = gizmoSnapEnabled_ ? " [Snap]" : "";
    const std::string spaceStr = localGizmoSpace_ ? " [Local]" : " [World]";

    const std::string projStr = (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D)
        ? "2D Orthographic"
        : "3D Perspective";
    const std::string rhiStr = viewportRhi_.HasZeroCopyGlTexture() ? "GL 3.3 FBO Zero-Copy" : "Software RHI";
    const std::string vpBadge = projStr + " | " + modeStr + " | " + gizmoStr + snapStr + spaceStr + " | " + rhiStr;

    const long dpiPercent = std::max(25L, std::lround(appHost_.WindowHost().DpiScale() * 100.0f));
    const std::string status =
        "Scene: " + activeScene_.SceneName() +
        " | Entities: " + std::to_string(activeScene_.Entities().size()) +
        " (Sel: " + std::to_string(selectedEntityIds_.size()) + ")" +
        " | Gizmo: " + gizmoStr + snapStr +
        " | Undo: " + std::to_string(transactionBus_.UndoCount()) +
        " | Assets: " + std::to_string(assetDb_.AllAssets().size()) +
        " | Lang: " + activeLanguageCode_ +
        " | DPI: " + std::to_string(dpiPercent) + "%";

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetStatusAndMode",
        {aero::UnifiedValue{aero::StringValue{std::string_view{status}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{modeStr}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{vpBadge}}}});
}

void StudioWorkbenchSession::StepFrame(float dtSeconds) {
    ++frameCounter_;
    const auto t0 = std::chrono::steady_clock::now();
    PollBackgroundAssetChanges();
    (void)ProcessPendingUiMailbox();
    pie_->TickFrame(static_cast<double>(dtSeconds));
    DrainRuntimeDiagnosticsToConsole();
    sequencer_.Advance(static_cast<double>(dtSeconds), pie_->IsInPlaySession() ? nullptr : &activeScene_, pie_->ActivePlayWorld());
    const auto t1 = std::chrono::steady_clock::now();

    const float currentDpi = appHost_.WindowHost().DpiScale();
    if (std::fabs(currentDpi - lastObservedDpiScale_) > 1e-3f) {
        lastObservedDpiScale_ = currentDpi;
        SyncStatusBarToUi();
    }
    RenderSceneViewportAndPublishTexture();
    RenderGameViewportAndPublishTexture();
    const auto t2 = std::chrono::steady_clock::now();

    appHost_.StepFrame(dtSeconds, true);
    const bool uiActed = ProcessPendingUiMailbox();
    const bool resized = SyncSceneViewportSizeToLayout() || SyncGameViewportSizeToLayout();
    if (uiActed || resized) {
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        appHost_.StepFrame(0.0f, true);
    }
    tearOff_.StepAllTearOffWindows(dtSeconds);
    PollAndAutoRedockClosedTearOffWindows();
    UpdateMouseCursor();
    const auto t3 = std::chrono::steady_clock::now();

    FrameProfileSample prof{};
    prof.frameNumber = frameCounter_;
    prof.cpuSimMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    prof.cpuWorldRenderMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    prof.cpuUiRenderMs = std::chrono::duration<double, std::milli>(t3 - t2).count();
    prof.rhiDrawCalls = viewportRhi_.DrawCallCount();
    prof.rhiTriangles = viewportRhi_.TriangleCount();
    profiler_.RecordFrameProfile(prof);

    if (pie_->IsInPlaySession() && pie_->ActivePlayWorld() && (frameCounter_ % 5u == 0u)) {
        std::string snapErr;
        if (!profiler_.CaptureWorldSnapshot(*pie_->ActivePlayWorld(), frameCounter_, static_cast<double>(frameCounter_) / 60.0, &snapErr)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Profiler", snapErr);
        } else if (profiler_.SnapshotCount() > 0u) {
            currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
        }
    }
    if (frameCounter_ % 10u == 0u) {
        SyncProfilerToUi();
    }
    if (sequencer_.IsPlaying()) {
        SyncSequencerToUi();
    }
}

void StudioWorkbenchSession::UpdateMouseCursor(bool isBusy) {
    CursorResolveContext ctx{};
    ctx.isCameraDragging = (camDragMode_ != ViewportCamDragMode::None);
    ctx.isGizmoDragging = (activeGizmoAxis_ != aero_engine::GizmoAxis::None);
    ctx.hasHoveredGizmoAxis = (hoveredGizmoAxis_ != aero_engine::GizmoAxis::None);
    ctx.isBusy = isBusy;
    currentCursorShape_ = cursorManager_.ResolveCursor(appHost_, ctx);
    cursorManager_.ApplyCursor(currentCursorShape_);
}

void StudioWorkbenchSession::PollAndAutoRedockClosedTearOffWindows() {
    const auto closedIds = tearOff_.CollectCloseRequestedPaneIds();
    if (closedIds.empty()) return;

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    for (const auto& id : closedIds) {
        if (id == "studio_code_tearoff") {
            std::string latestCode;
            if (tearOff_.RedockWindow(id, &latestCode)) {
                codePaneTornOff_ = false;
                if (rootObj.valid()) {
                    if (!latestCode.empty()) {
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostSetScriptBuffer",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{latestCode}}}});
                    }
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetTearOffState", {aero::UnifiedValue{false}});
                }
            }
        } else {
            (void)tearOff_.RedockWindow(id, nullptr);
        }
    }
}

std::uint64_t StudioWorkbenchSession::RunDesktopLoop(std::uint64_t maxFrames) {
    appHost_.SetSimTickCallback([this](float dt, aero::AeroAppHost&) {
        ++frameCounter_;
        const float currentDpi = appHost_.WindowHost().DpiScale();
        if (std::fabs(currentDpi - lastObservedDpiScale_) > 1e-3f) {
            lastObservedDpiScale_ = currentDpi;
            SyncStatusBarToUi();
        }
        PollBackgroundAssetChanges();
        ProcessPendingUiMailbox();
        pie_->TickFrame(static_cast<double>(dt));
        DrainRuntimeDiagnosticsToConsole();
        sequencer_.Advance(
            static_cast<double>(dt),
            pie_->IsInPlaySession() ? nullptr : &activeScene_,
            pie_->ActivePlayWorld());
        if (pie_->IsInPlaySession() && pie_->ActivePlayWorld() && (frameCounter_ % 5u == 0u)) {
            if (profiler_.CaptureWorldSnapshot(*pie_->ActivePlayWorld(), frameCounter_, static_cast<double>(frameCounter_) / 60.0, nullptr) &&
                profiler_.SnapshotCount() > 0u) {
                currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
            }
        }
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        tearOff_.StepAllTearOffWindows(dt);
        PollAndAutoRedockClosedTearOffWindows();
        UpdateMouseCursor();
    });
    return appHost_.RunWindowedLoop(maxFrames);
}

} // namespace aero_studio
