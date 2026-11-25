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

[[nodiscard]] const char* ShadingModeLabel(aero_engine::RhiShadingMode mode) noexcept {
    switch (mode) {
        case aero_engine::RhiShadingMode::Lit: return "Lit";
        case aero_engine::RhiShadingMode::Unlit: return "Unlit";
        case aero_engine::RhiShadingMode::Wireframe: return "Wireframe";
        case aero_engine::RhiShadingMode::Normals: return "Normals";
        case aero_engine::RhiShadingMode::EntityIdDebug: return "EntityID";
    }
    return "Lit";
}

[[nodiscard]] const char* VcsBadgeForStatus(VcsFileStatus st) noexcept {
    switch (st) {
        case VcsFileStatus::Modified: return "[M]";
        case VcsFileStatus::Added: return "[A]";
        case VcsFileStatus::Untracked: return "[?]";
        case VcsFileStatus::Conflict: return "[!]";
        case VcsFileStatus::Clean: default: return "";
    }
}

[[nodiscard]] std::uint32_t KeyNameToInputKey(std::string_view keyName) noexcept {
    if (keyName.empty()) return 0u;
    if (keyName.size() == 1u) {
        const char ch = keyName[0];
        if (ch >= 'a' && ch <= 'z') return static_cast<std::uint32_t>(ch - 'a' + 'A');
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) return static_cast<std::uint32_t>(ch);
    }
    if (keyName == "Space" || keyName == "space") return aero_engine::InputKey::Space;
    if (keyName == "Enter" || keyName == "Return") return aero_engine::InputKey::Enter;
    if (keyName == "Tab") return aero_engine::InputKey::Tab;
    if (keyName == "Escape" || keyName == "Esc") return aero_engine::InputKey::Escape;
    if (keyName == "Left" || keyName == "ArrowLeft") return aero_engine::InputKey::Left;
    if (keyName == "Right" || keyName == "ArrowRight") return aero_engine::InputKey::Right;
    if (keyName == "Up" || keyName == "ArrowUp") return aero_engine::InputKey::Up;
    if (keyName == "Down" || keyName == "ArrowDown") return aero_engine::InputKey::Down;
    if (keyName == "Shift") return aero_engine::InputKey::Shift;
    if (keyName == "Ctrl" || keyName == "Control") return aero_engine::InputKey::Ctrl;
    if (keyName == "Alt") return aero_engine::InputKey::Alt;
    return 0u;
}

[[nodiscard]] aero_engine::FloatVec3 NormalizeBasisVec(float x, float y, float z, aero_engine::FloatVec3 fallback) noexcept {
    const float len = std::sqrt(x * x + y * y + z * z);
    if (len > 1e-5f) {
        return {x / len, y / len, z / len};
    }
    return fallback;
}

void ExtractOrthonormalBasisFromMat(
    const aero_engine::FloatMat4& mat,
    aero_engine::FloatVec3& outX,
    aero_engine::FloatVec3& outY,
    aero_engine::FloatVec3& outZ) noexcept {
    outX = NormalizeBasisVec(mat.m[0], mat.m[4], mat.m[8], {1.0f, 0.0f, 0.0f});
    outY = NormalizeBasisVec(mat.m[1], mat.m[5], mat.m[9], {0.0f, 1.0f, 0.0f});
    outZ = NormalizeBasisVec(mat.m[2], mat.m[6], mat.m[10], {0.0f, 0.0f, 1.0f});
}

[[nodiscard]] bool SourceMentionsEditorModule(std::string_view code) noexcept {
    return code.find("import Aero.Editor") != std::string_view::npos;
}

[[nodiscard]] bool SourceMentionsPluginAttribute(std::string_view code) noexcept {
    return code.find("[MenuItem") != std::string_view::npos ||
           code.find("[CustomEditor") != std::string_view::npos ||
           code.find("[EditorPane") != std::string_view::npos;
}

} // namespace

StudioWorkbenchSession::StudioWorkbenchSession(const WorkbenchConfig& config)
    : config_(config),
      appHost_(BuildHostConfig(config)),
      pie_(std::make_unique<PieSessionController>(activeScene_, transactionBus_, assetDb_)),
      xamlController_(transactionBus_),
      graphEditor_(transactionBus_),
      sequencerEditor_(transactionBus_),
      tilemapTool_(activeScene_, transactionBus_),
      profiler_(600u),
      tearOff_(config.stdlibDllPath, config.studioRootDir / ".aerocache", config.headless, config.enableHighDpi, config.dpiScale),
      packager_(assetDb_),
      projectHub_(config.studioRootDir / ".aerocache" / "hub") {
    realscript::game::GameApi stubApi;
    aero_engine::RegisterEngineScriptBindings(stubApi);
    langBridge_.InjectEngineAmbientStubs(stubApi);
    sequencerEditor_.NewClip("MainTimeline", 2.0, true);
    SyncSequencerPlayerMirror();
}

StudioWorkbenchSession::~StudioWorkbenchSession() {
    debugger_.StopDapServer();
    debugger_.DetachFromScriptRuntime();
    if (!config_.headless || layoutDirty_) {
        if (!assetDb_.ProjectRoot().empty() && appHost_.RootScriptObject().valid()) {
            (void)SaveDockLayout();
        }
    }
    assetDb_.StopBackgroundWatcher();
    sceneViewportNodeId_ = aero::VisualNodeId{};
    gameViewportNodeId_ = aero::VisualNodeId{};
    xamlCanvasHostNodeId_ = aero::VisualNodeId{};
    appHost_.UnregisterExternalViewportTexture("viewport://scene_main");
    appHost_.UnregisterExternalViewportTexture("viewport://game_main");
    appHost_.UnregisterExternalViewportTexture("viewport://shader_preview");
    shaderPreviewRhi_.Shutdown();
    gameViewportRhi_.Shutdown();
    viewportRhi_.Shutdown();
    cursorManager_.Detach();
    appHost_.Shutdown();
}

bool StudioWorkbenchSession::InitializeUI(std::string* outError) {
    sceneViewportNodeId_ = aero::VisualNodeId{};
    gameViewportNodeId_ = aero::VisualNodeId{};
    xamlCanvasHostNodeId_ = aero::VisualNodeId{};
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
    shaderPreviewRhi_.Initialize(128u, 128u, wantGlFbo);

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
    xamlCanvasHostNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlLiveCanvasHost");

    sequencerEditor_.NewClip("MainTimeline", 2.0, true);
    SyncSequencerPlayerMirror();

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
    SyncProjectHubToUi();
    SyncProjectSettingsToUi();
    SyncPluginsToUi();
    SyncDebuggerToUi();
    SyncVisualGraphToUi();
    SyncSequencerToUi();
    SyncSceneViewportOverlaysToUi();
    SyncOrientationCubeToUi();
    RenderSceneViewportAndPublishTexture();
    RenderGameViewportAndPublishTexture();
    appHost_.StepFrame(0.016f, true);
    return true;
}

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

    // 2. Gather gameplay/tool .rs scripts in project (exclude editor-only plugins importing Aero.Editor)
    for (const auto& rsRec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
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

std::vector<realscript::compiler::SourceFile> StudioWorkbenchSession::GatherPluginSources() {
    std::vector<realscript::compiler::SourceFile> pluginSources;
    for (const auto& rsRec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
        std::string code = ReadFileUtf8(rsRec.absolutePath);
        if (SourceMentionsPluginAttribute(code) || SourceMentionsEditorModule(code) ||
            rsRec.relativePath.find("plugin") != std::string::npos) {
            pluginSources.push_back(realscript::compiler::SourceFile{
                rsRec.absolutePath.generic_string(),
                std::move(code)});
        }
    }
    return pluginSources;
}

bool StudioWorkbenchSession::OpenProject(const std::filesystem::path& projectDir, std::string* outError) {
    debugger_.StopDapServer();
    debugger_.DetachFromScriptRuntime();
    assetDb_.StopBackgroundWatcher();
    if (!assetDb_.OpenProjectRoot(projectDir, outError)) {
        return false;
    }

    openScriptTabs_.clear();
    scriptBuffersByPath_.clear();
    activeScriptPath_.clear();
    activeXamlPath_.clear();
    activeGraphPath_.clear();
    activeSequencerPath_.clear();
    selectedGraphNodeId_.clear();
    lastCompiledGraphCode_.clear();
    lastCompiledGraphIsGlsl_ = false;
    lastGraphRuntimeNodes_.clear();
    graphEditor_.ClearLivePieHighlight();
    tilemapToolEnabled_ = false;
    tilemapRectDragActive_ = false;
    tilemapTool_.CancelStroke();
    lastSyncedXamlSource_.clear();
    xamlBoundsDirty_ = false;
    selectedEntityIds_.clear();
    selectedEntityId_ = 0u;
    drainedPlayLogCount_ = 0u;
    drainedEditToolLogCount_ = 0u;
    lastDrainedToolTrap_.clear();
    layoutDirty_ = false;
    activeDebugExecutionLine_ = 0u;
    activeDebugSourcePath_.clear();
    lastDebugCallStack_.clear();
    lastDebugLocals_.clear();
    lastWatchResult_.clear();
    debuggerWatchError_ = false;
    diffBaselineSnapshotIndex_ = 0u;
    lastSnapshotDiff_ = {};
    sessionModifiedRelPaths_.clear();

    // Load project.aeroproj (or first *.aeroproj) if present
    projectSettings_ = ProjectSettings{};
    projectSettingsPath_.clear();
    {
        std::error_code ec;
        const std::filesystem::path defaultProj = assetDb_.ProjectRoot() / "project.aeroproj";
        if (std::filesystem::exists(defaultProj, ec)) {
            projectSettingsPath_ = defaultProj;
        } else {
            for (const auto& entry : std::filesystem::directory_iterator(assetDb_.ProjectRoot(), ec)) {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".aeroproj") {
                    projectSettingsPath_ = entry.path();
                    break;
                }
            }
        }
        if (!projectSettingsPath_.empty()) {
            (void)projectSettings_.LoadFromFile(projectSettingsPath_, nullptr);
        } else {
            projectSettingsPath_ = defaultProj;
            projectSettings_.projectName = assetDb_.ProjectRoot().filename().string();
            if (projectSettings_.projectName.empty()) projectSettings_.projectName = "UntitledProject";
            projectSettings_.inputActions = {
                {"MoveUp", {"W", "Up"}, {}, "Move", 1.0f},
                {"MoveDown", {"S", "Down"}, {}, "Move", -1.0f},
                {"MoveLeft", {"A", "Left"}, {}, "Move", -1.0f},
                {"MoveRight", {"D", "Right"}, {}, "Move", 1.0f},
                {"Jump", {"Space"}, {}, "", 1.0f},
                {"Fire", {"Enter", "F"}, {"Left"}, "", 1.0f},
            };
        }
    }

    // Open primary scene (.ascene) — prefer projectSettings_.startupScenePath, then scenes/ folder over prefabs/
    const auto scenes = assetDb_.AssetsOfKind(AssetKind::Scene);
    const AssetRecord* chosenScene = nullptr;
    if (!projectSettings_.startupScenePath.empty()) {
        chosenScene = assetDb_.FindByRelativePath(projectSettings_.startupScenePath);
    }
    if (!chosenScene) {
        for (const auto& s : scenes) {
            if (s.relativePath.find("prefab") == std::string::npos) {
                chosenScene = &s;
                break;
            }
        }
    }
    if (!chosenScene && !scenes.empty()) {
        chosenScene = &scenes.front();
    }
    if (chosenScene) {
        activeScenePath_ = chosenScene->absolutePath;
        projectSettings_.startupScenePath = chosenScene->relativePath;
        std::error_code ec;
        const std::filesystem::path ofpaDir = OfpaSceneDirPath();
        if (projectSettings_.useTextOfpaShards && std::filesystem::exists(ofpaDir / "scene.ascene", ec)) {
            if (!activeScene_.LoadShardedDirectory(ofpaDir, outError)) {
                return false;
            }
        } else if (!activeScene_.LoadFromFile(activeScenePath_, outError)) {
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
    projectSettings_.defaultRenderMode =
        (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D) ? "2D" : "3D";

    if (!activeScene_.Entities().empty()) {
        selectedEntityId_ = activeScene_.Entities().front().id;
        selectedEntityIds_ = {selectedEntityId_};
    }

    // Record recent project in ProjectHubService
    projectHub_.RecordRecentProject(projectSettings_.projectName, assetDb_.ProjectRoot(), projectSettingsPath_);

    // Capture filesystem baseline & scan Git/OFPA status badges
    fsTimestampBaseline_ = GitStatusScanner::CaptureFilesystemTimestamps(assetDb_.ProjectRoot());
    RefreshGitStatus();

    // Bake 64x64 RGBA asset thumbnails into .aerocache/thumbs/<guid>.rgba
    bakedThumbnailCount_ = 0u;
    for (const auto& rec : assetDb_.AllAssets()) {
        if (assetDb_.BakeAssetThumbnailToCache(rec.guid, nullptr)) {
            ++bakedThumbnailCount_;
        }
    }

    // Compile all .agraph + .rs scripts
    const auto allSources = GatherProjectScriptsAndGraphs();
    if (!allSources.empty()) {
        lastReloadStats_ = pie_->CompileOrHotReloadScripts(allSources);
        for (const auto& d : lastReloadStats_.diagnostics) {
            AppendConsoleLog(ConsoleSeverity::Error, "Compile", d);
        }
    }
    RefreshDebugProgramBinding();
    ScanAndLoadEditorPlugins();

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
        (void)xamlController_.LoadSource(xamlText, nullptr);
        SyncXamlDesignerToUi(true);
    }

    // Populate Visual Graph Editor with first .agraph asset (FSM / BT / Shader) if present
    const auto graphs = assetDb_.AssetsOfKind(AssetKind::StateGraph);
    if (!graphs.empty()) {
        activeGraphPath_ = graphs.front().absolutePath;
        (void)graphEditor_.LoadFromFile(activeGraphPath_, nullptr);
        graphEditor_.ClearLivePieHighlight();
        SyncVisualGraphToUi();
    } else {
        graphEditor_.NewGraph(VisualGraphDomain::StateMachine, "MainGraph");
        SyncVisualGraphToUi();
    }

    // Populate Sequencer Editor with first .aseq clip if present, else fresh MainTimeline
    const auto seqs = assetDb_.AssetsOfKind(AssetKind::Sequencer);
    if (!seqs.empty() && sequencerEditor_.LoadFromFile(seqs.front().absolutePath, nullptr)) {
        activeSequencerPath_ = seqs.front().absolutePath;
    } else {
        sequencerEditor_.NewClip("MainTimeline", 2.0, true);
    }
    SyncSequencerPlayerMirror();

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
    SyncDebuggerToUi();
    SyncProjectHubToUi();
    SyncProjectSettingsToUi();
    SyncPluginsToUi();
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
    SyncOrientationCubeToUi();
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
        RefreshDebugProgramBinding();
        ScanAndLoadEditorPlugins();
        SyncInspectorToUi();
    }

    if (activeXamlChanged) {
        const std::string diskXaml = ReadFileUtf8(activeXamlPath_);
        (void)xamlController_.LoadSource(diskXaml, nullptr);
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
    SyncCodeBreakpointsToUi();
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
        if (sequencerEditor_.IsAutoKeyEnabled()) {
            for (const auto id : selectedEntityIds_) {
                if (const auto* ent = activeScene_.FindEntity(id)) {
                    if (std::fabs(dx) > 1e-6f) (void)TryAutoKeyPropertyCommit(id, "Transform/Position.X", ent->localTransform.position.x);
                    if (std::fabs(dy) > 1e-6f) (void)TryAutoKeyPropertyCommit(id, "Transform/Position.Y", ent->localTransform.position.y);
                    if (std::fabs(dz) > 1e-6f) (void)TryAutoKeyPropertyCommit(id, "Transform/Position.Z", ent->localTransform.position.z);
                }
            }
        }
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::AddBuiltInComponent(std::uint64_t entityId, std::string_view componentName) {
    const auto* ent = activeScene_.FindEntity(entityId);
    if (!ent) return false;
    aero_engine::EntityRecord next = *ent;
    if (!aero_engine::SceneDocument::AddComponentByName(next, componentName)) {
        return false;
    }
    if (componentName == "Tilemap2D" && next.tilemap2D.has_value()) {
        next.tilemap2D->cells.assign(
            static_cast<std::size_t>(next.tilemap2D->width * next.tilemap2D->height), 1);
    } else if ((componentName == "Camera" || componentName == "CameraComponent") && next.camera.has_value()) {
        next.camera->isPrimary = false;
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
    if (!aero_engine::SceneDocument::RemoveComponentByName(next, componentName)) {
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
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeScriptPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(rel.generic_string());
        }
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

    RefreshDebugProgramBinding();
    ScanAndLoadEditorPlugins();
    RefreshGitStatus();
    SyncAssetBrowserToUi();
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
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(rel.generic_string());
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
        if (outError) *outError = "No active scene path";
        return false;
    }
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    bool ok = activeScene_.SaveToFile(activeScenePath_, outError);
    if (ok && projectSettings_.useTextOfpaShards) {
        const std::filesystem::path ofpaDir = OfpaSceneDirPath();
        ok = activeScene_.SaveShardedDirectory(ofpaDir, outError);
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
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Scene",
            std::string(projectSettings_.useTextOfpaShards ? "[Saved OFPA] " : "[Saved] ") +
            activeScenePath_.filename().string());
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

void StudioWorkbenchSession::SetGameInputKey(std::uint16_t aeroKeyCode, bool pressed) {
    if (!pie_->IsInPlaySession() || !pie_->ActivePlayWorld() || aeroKeyCode == 0u) return;
    const std::uint32_t mapped = aero_engine::InputMap::FromAeroKeyCode(aeroKeyCode);
    pie_->ActivePlayWorld()->FeedKeyState(mapped, pressed);
}

void StudioWorkbenchSession::SetShadingMode(aero_engine::RhiShadingMode mode) {
    shadingMode_ = mode;
    SyncSceneViewportOverlaysToUi();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SnapCameraToOrientationFace(aero_engine::OrientationCubeFace face) {
    if (face == aero_engine::OrientationCubeFace::None) return;
    const float dx = camera_.position.x - camera_.target.x;
    const float dy = camera_.position.y - camera_.target.y;
    const float dz = camera_.position.z - camera_.target.z;
    const float dist = std::max(2.0f, std::sqrt(dx * dx + dy * dy + dz * dz));

    camera_.projection = aero_engine::CameraProjectionKind::Perspective3D;
    switch (face) {
        case aero_engine::OrientationCubeFace::PosX:
            camera_.position = {camera_.target.x + dist, camera_.target.y, camera_.target.z};
            break;
        case aero_engine::OrientationCubeFace::NegX:
            camera_.position = {camera_.target.x - dist, camera_.target.y, camera_.target.z};
            break;
        case aero_engine::OrientationCubeFace::PosY:
            camera_.position = {camera_.target.x, camera_.target.y + dist, camera_.target.z + 0.002f * dist};
            break;
        case aero_engine::OrientationCubeFace::NegY:
            camera_.position = {camera_.target.x, camera_.target.y - dist, camera_.target.z + 0.002f * dist};
            break;
        case aero_engine::OrientationCubeFace::PosZ:
            camera_.position = {camera_.target.x, camera_.target.y, camera_.target.z + dist};
            break;
        case aero_engine::OrientationCubeFace::NegZ:
            camera_.position = {camera_.target.x, camera_.target.y, camera_.target.z - dist};
            break;
        case aero_engine::OrientationCubeFace::None:
            return;
    }
    lastSnappedOrientationFace_ = face;
    SyncOrientationCubeToUi();
    SyncStatusBarToUi();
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
    aero_engine::FloatMat4 wm{};
    return FindSelectedEntityWorldMatrix(wm, outPos);
}

bool StudioWorkbenchSession::FindSelectedEntityWorldMatrix(
    aero_engine::FloatMat4& outWorldMat,
    aero_engine::FloatVec3& outPos) const {
    if (selectedEntityId_ == 0) return false;
    const auto entities = pie_->CurrentViewportEntities();
    for (const auto& fe : entities) {
        const std::uint64_t docId = fe.documentEntityId != 0 ? fe.documentEntityId : fe.resolved.id;
        if (docId == selectedEntityId_) {
            if (fe.prefabSubEntityId == 0 && !pie_->IsInPlaySession()) {
                outWorldMat = activeScene_.ComputeWorldMatrix(selectedEntityId_);
            } else {
                outWorldMat = fe.resolved.localTransform.ToMatrix();
            }
            const aero_engine::Float4 o = outWorldMat.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
            outPos = {o.x, o.y, o.z};
            return true;
        }
    }
    return false;
}

void StudioWorkbenchSession::FocusCameraOnSelected() {
    aero_engine::FloatVec3 center{0.0f, 0.0f, 0.0f};
    if (FindSelectedEntityWorldPosition(center)) {
        camera_.FocusOn(center, 2.0f);
        SyncOrientationCubeToUi();
        SyncStatusBarToUi();
    }
}

bool StudioWorkbenchSession::ScreenNormToWorld2D(
    float normX,
    float normY,
    float& outWorldX,
    float& outWorldY) const noexcept {
    if (camera_.projection != aero_engine::CameraProjectionKind::Orthographic2D) {
        return false;
    }
    const float vpW = static_cast<float>(std::max<std::uint32_t>(1u, viewportRhi_.Width()));
    const float vpH = static_cast<float>(std::max<std::uint32_t>(1u, viewportRhi_.Height()));
    const float aspect = vpW / vpH;
    const float ndcX = normX * 2.0f - 1.0f;
    const float ndcY = 1.0f - normY * 2.0f;
    outWorldX = camera_.position.x + ndcX * (camera_.orthoHalfHeight * aspect);
    outWorldY = camera_.position.y + ndcY * camera_.orthoHalfHeight;
    return true;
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
        // 0. Phase 7.3 Interactive 2D Tilemap Brush / Eraser / RectFill / FloodFill / Eyedropper
        if (tilemapToolEnabled_ &&
            !pie_->IsInPlaySession() &&
            camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D &&
            selectedEntityId_ != 0u) {
            if (const auto* tmEnt = activeScene_.FindEntity(selectedEntityId_); tmEnt && tmEnt->tilemap2D.has_value()) {
                float wx = 0.0f, wy = 0.0f;
                int tx = -1, ty = -1;
                if (ScreenNormToWorld2D(normX, normY, wx, wy) &&
                    tilemapTool_.WorldToTileCell(selectedEntityId_, wx, wy, tx, ty)) {
                    tilemapTool_.SetTargetEntity(selectedEntityId_);
                    const TilemapToolMode mode = tilemapTool_.Mode();
                    if (mode == TilemapToolMode::Brush || mode == TilemapToolMode::Eraser) {
                        tilemapRectDragActive_ = false;
                        if (tilemapTool_.BeginStroke(selectedEntityId_)) {
                            (void)tilemapTool_.PaintAt(tx, ty);
                            RenderSceneViewportAndPublishTexture();
                        }
                        return;
                    }
                    if (mode == TilemapToolMode::FloodFill) {
                        tilemapRectDragActive_ = false;
                        if (tilemapTool_.FloodFill(selectedEntityId_, tx, ty, tilemapTool_.ActiveTileId())) {
                            transactionBus_.BreakCoalesceChain();
                            SyncInspectorToUi();
                            SyncStatusBarToUi();
                            RenderSceneViewportAndPublishTexture();
                        }
                        return;
                    }
                    if (mode == TilemapToolMode::RectFill) {
                        tilemapRectDragActive_ = true;
                        tilemapRectStartX_ = tx;
                        tilemapRectStartY_ = ty;
                        tilemapRectEndX_ = tx;
                        tilemapRectEndY_ = ty;
                        return;
                    }
                    if (mode == TilemapToolMode::Eyedropper) {
                        (void)tilemapTool_.PickTileAndSelect(selectedEntityId_, tx, ty);
                        SyncSceneViewportOverlaysToUi();
                        return;
                    }
                }
            }
        }

        // 1. Top-right 3D Orientation Cube hit-test & camera snap
        if (drawOrientationCube_ && camera_.projection == aero_engine::CameraProjectionKind::Perspective3D) {
            const aero_engine::OrientationCubeFace cubeFace = worldRenderer_.HitTestOrientationCube(
                camera_,
                viewportRhi_.Width(),
                viewportRhi_.Height(),
                normX,
                normY);
            if (cubeFace != aero_engine::OrientationCubeFace::None) {
                SnapCameraToOrientationFace(cubeFace);
                return;
            }
        }

        aero_engine::FloatMat4 worldMat{};
        aero_engine::FloatVec3 worldPos{};
        if (FindSelectedEntityWorldMatrix(worldMat, worldPos)) {
            const float hitRadiusPx = 14.0f * std::clamp(appHost_.WindowHost().DpiScale(), 1.0f, 2.0f);
            aero_engine::GizmoAxis hitAx = aero_engine::GizmoAxis::None;

            // 2. 2D Sprite corner resize handles when editing a SpriteRenderer2D in Ortho 2D mode
            if (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D) {
                if (const auto* ent = activeScene_.FindEntity(selectedEntityId_); ent && ent->sprite2D.has_value()) {
                    hitAx = worldRenderer_.HitTestSpriteCornerHandles(
                        worldMat,
                        ent->sprite2D->size,
                        camera_,
                        viewportRhi_.Width(),
                        viewportRhi_.Height(),
                        normX,
                        normY,
                        hitRadiusPx);
                    if (hitAx != aero_engine::GizmoAxis::None) {
                        gizmoStartSpriteSize_ = ent->sprite2D->size;
                    }
                }
            }

            // 3. Transform Gizmo (World/Local axes, XY/XZ/YZ plane handles, Center uniform scale)
            if (hitAx == aero_engine::GizmoAxis::None) {
                hitAx = worldRenderer_.HitTestTransformGizmo(
                    worldPos,
                    camera_,
                    viewportRhi_.Width(),
                    viewportRhi_.Height(),
                    normX,
                    normY,
                    gizmoMode_,
                    hitRadiusPx,
                    localGizmoSpace_ ? &worldMat : nullptr,
                    true);
            }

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

                if (localGizmoSpace_) {
                    ExtractOrthonormalBasisFromMat(worldMat, gizmoBasisX_, gizmoBasisY_, gizmoBasisZ_);
                } else {
                    gizmoBasisX_ = {1.0f, 0.0f, 0.0f};
                    gizmoBasisY_ = {0.0f, 1.0f, 0.0f};
                    gizmoBasisZ_ = {0.0f, 0.0f, 1.0f};
                }

                float sx0 = 0.0f, sy0 = 0.0f;
                const bool okOrigin = worldRenderer_.ProjectWorldToScreen(
                    worldPos, camera_, viewportRhi_.Width(), viewportRhi_.Height(), sx0, sy0);

                auto projectBasisAxis = [&](const aero_engine::FloatVec3& dir, aero_engine::FloatVec2 fallback) {
                    float sx1 = 0.0f, sy1 = 0.0f;
                    if (okOrigin && worldRenderer_.ProjectWorldToScreen(
                            {worldPos.x + dir.x, worldPos.y + dir.y, worldPos.z + dir.z},
                            camera_, viewportRhi_.Width(), viewportRhi_.Height(), sx1, sy1)) {
                        const float dx = sx1 - sx0;
                        const float dy = sy1 - sy0;
                        if (std::sqrt(dx * dx + dy * dy) >= 4.0f) {
                            return aero_engine::FloatVec2{dx, dy};
                        }
                    }
                    return fallback;
                };
                gizmoScreenAxisX_ = projectBasisAxis(gizmoBasisX_, {60.0f, 0.0f});
                gizmoScreenAxisY_ = projectBasisAxis(gizmoBasisY_, {0.0f, -60.0f});
                gizmoScreenAxisZ_ = projectBasisAxis(gizmoBasisZ_, {42.0f, 42.0f});

                aero_engine::FloatVec2 primaryScr = gizmoScreenAxisX_;
                if (hitAx == aero_engine::GizmoAxis::Y) primaryScr = gizmoScreenAxisY_;
                else if (hitAx == aero_engine::GizmoAxis::Z) primaryScr = gizmoScreenAxisZ_;

                const float len = std::sqrt(primaryScr.x * primaryScr.x + primaryScr.y * primaryScr.y);
                if (len >= 4.0f) {
                    gizmoAxisScreenDirX_ = primaryScr.x / len;
                    gizmoAxisScreenDirY_ = primaryScr.y / len;
                    gizmoPixelsPerUnit_ = std::max(12.0f, len);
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

    if (tilemapTool_.IsStrokeActive()) {
        float wx = 0.0f, wy = 0.0f;
        int tx = -1, ty = -1;
        if (ScreenNormToWorld2D(normX, normY, wx, wy) &&
            tilemapTool_.WorldToTileCell(selectedEntityId_, wx, wy, tx, ty)) {
            if (tilemapTool_.PaintAt(tx, ty)) {
                RenderSceneViewportAndPublishTexture();
            }
        }
        lastPointerNormX_ = normX;
        lastPointerNormY_ = normY;
        return;
    }
    if (tilemapRectDragActive_) {
        float wx = 0.0f, wy = 0.0f;
        int tx = -1, ty = -1;
        if (ScreenNormToWorld2D(normX, normY, wx, wy) &&
            tilemapTool_.WorldToTileCell(selectedEntityId_, wx, wy, tx, ty)) {
            tilemapRectEndX_ = tx;
            tilemapRectEndY_ = ty;
        }
        lastPointerNormX_ = normX;
        lastPointerNormY_ = normY;
        return;
    }

    if (activeGizmoAxis_ != aero_engine::GizmoAxis::None && selectedEntityId_ != 0) {
        const float totalDxPx = (normX - gizmoDragStartNormX_) * vpW;
        const float totalDyPx = (normY - gizmoDragStartNormY_) * vpH;
        const float projPx = totalDxPx * gizmoAxisScreenDirX_ + totalDyPx * gizmoAxisScreenDirY_;

        // A. 2D Sprite Corner Resize Handles
        if (activeGizmoAxis_ == aero_engine::GizmoAxis::CornerTL ||
            activeGizmoAxis_ == aero_engine::GizmoAxis::CornerTR ||
            activeGizmoAxis_ == aero_engine::GizmoAxis::CornerBL ||
            activeGizmoAxis_ == aero_engine::GizmoAxis::CornerBR) {
            const float signX = (activeGizmoAxis_ == aero_engine::GizmoAxis::CornerTR ||
                                 activeGizmoAxis_ == aero_engine::GizmoAxis::CornerBR) ? 1.0f : -1.0f;
            const float signY = (activeGizmoAxis_ == aero_engine::GizmoAxis::CornerTL ||
                                 activeGizmoAxis_ == aero_engine::GizmoAxis::CornerTR) ? -1.0f : 1.0f;
            const float worldPerPx = (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D)
                ? ((2.0f * camera_.orthoHalfHeight) / vpH)
                : (1.0f / gizmoPixelsPerUnit_);
            float nextW = std::max(0.1f, gizmoStartSpriteSize_.x + signX * totalDxPx * worldPerPx * 2.0f);
            float nextH = std::max(0.1f, gizmoStartSpriteSize_.y + signY * totalDyPx * worldPerPx * 2.0f);
            if (gizmoSnapEnabled_) {
                nextW = std::max(0.25f, std::round(nextW / 0.25f) * 0.25f);
                nextH = std::max(0.25f, std::round(nextH / 0.25f) * 0.25f);
            }
            (void)pie_->ModifyPropertyInActiveDomain(
                selectedEntityId_, 0u, "SpriteRenderer2D/Size",
                aero_engine::ScenePropertyValue(aero_engine::FloatVec2{nextW, nextH}),
                "gizmo_sprite_corner");
            SyncInspectorToUi();
            lastPointerNormX_ = normX;
            lastPointerNormY_ = normY;
            return;
        }

        // B. Center Uniform Scale / Free Camera-Plane Move
        if (activeGizmoAxis_ == aero_engine::GizmoAxis::Center) {
            if (gizmoMode_ == aero_engine::TransformGizmoMode::Scale) {
                float factor = std::max(0.05f, 1.0f + (totalDxPx - totalDyPx) * 0.01f);
                if (gizmoSnapEnabled_) {
                    factor = std::max(0.25f, std::round(factor / 0.25f) * 0.25f);
                }
                const aero_engine::FloatVec3 nextScale{
                    std::max(0.05f, gizmoStartTransform_.scale.x * factor),
                    std::max(0.05f, gizmoStartTransform_.scale.y * factor),
                    std::max(0.05f, gizmoStartTransform_.scale.z * factor)};
                (void)pie_->ModifyPropertyInActiveDomain(
                    selectedEntityId_, 0u, "Transform/Scale",
                    aero_engine::ScenePropertyValue(nextScale),
                    "gizmo_center_scale");
            } else {
                const float du = totalDxPx / std::max(12.0f, gizmoPixelsPerUnit_);
                const float dv = -totalDyPx / std::max(12.0f, gizmoPixelsPerUnit_);
                aero_engine::FloatVec3 delta{
                    gizmoBasisX_.x * du + gizmoBasisY_.x * dv,
                    gizmoBasisX_.y * du + gizmoBasisY_.y * dv,
                    gizmoBasisX_.z * du + gizmoBasisY_.z * dv};
                if (gizmoSnapEnabled_) {
                    delta.x = std::round(delta.x / 0.5f) * 0.5f;
                    delta.y = std::round(delta.y / 0.5f) * 0.5f;
                    delta.z = std::round(delta.z / 0.5f) * 0.5f;
                }
                const aero_engine::FloatVec3 nextPos{
                    gizmoStartTransform_.position.x + delta.x,
                    gizmoStartTransform_.position.y + delta.y,
                    gizmoStartTransform_.position.z + delta.z};
                (void)pie_->ModifyPropertyInActiveDomain(
                    selectedEntityId_, 0u, "Transform/Position",
                    aero_engine::ScenePropertyValue(nextPos),
                    "gizmo_center_pos");
            }
            SyncInspectorToUi();
            lastPointerNormX_ = normX;
            lastPointerNormY_ = normY;
            return;
        }

        // C. Plane Drag Handles (XY / XZ / YZ)
        if (activeGizmoAxis_ == aero_engine::GizmoAxis::XY ||
            activeGizmoAxis_ == aero_engine::GizmoAxis::XZ ||
            activeGizmoAxis_ == aero_engine::GizmoAxis::YZ) {
            const aero_engine::FloatVec3& uAxis =
                (activeGizmoAxis_ == aero_engine::GizmoAxis::YZ) ? gizmoBasisY_ : gizmoBasisX_;
            const aero_engine::FloatVec3& vAxis =
                (activeGizmoAxis_ == aero_engine::GizmoAxis::XY) ? gizmoBasisY_ : gizmoBasisZ_;
            const aero_engine::FloatVec2& su =
                (activeGizmoAxis_ == aero_engine::GizmoAxis::YZ) ? gizmoScreenAxisY_ : gizmoScreenAxisX_;
            const aero_engine::FloatVec2& sv =
                (activeGizmoAxis_ == aero_engine::GizmoAxis::XY) ? gizmoScreenAxisY_ : gizmoScreenAxisZ_;

            float du = 0.0f;
            float dv = 0.0f;
            const float det = su.x * sv.y - su.y * sv.x;
            if (std::fabs(det) > 16.0f) {
                du = (totalDxPx * sv.y - totalDyPx * sv.x) / det;
                dv = (su.x * totalDyPx - su.y * totalDxPx) / det;
            } else {
                const float uLenSq = std::max(144.0f, su.x * su.x + su.y * su.y);
                const float vLenSq = std::max(144.0f, sv.x * sv.x + sv.y * sv.y);
                du = (totalDxPx * su.x + totalDyPx * su.y) / uLenSq;
                dv = (totalDxPx * sv.x + totalDyPx * sv.y) / vLenSq;
            }

            if (gizmoMode_ == aero_engine::TransformGizmoMode::Scale) {
                if (gizmoSnapEnabled_) {
                    du = std::round(du / 0.25f) * 0.25f;
                    dv = std::round(dv / 0.25f) * 0.25f;
                }
                aero_engine::FloatVec3 nextScale = gizmoStartTransform_.scale;
                if (activeGizmoAxis_ == aero_engine::GizmoAxis::XY) {
                    nextScale.x = std::max(0.05f, nextScale.x + du);
                    nextScale.y = std::max(0.05f, nextScale.y + dv);
                } else if (activeGizmoAxis_ == aero_engine::GizmoAxis::XZ) {
                    nextScale.x = std::max(0.05f, nextScale.x + du);
                    nextScale.z = std::max(0.05f, nextScale.z + dv);
                } else {
                    nextScale.y = std::max(0.05f, nextScale.y + du);
                    nextScale.z = std::max(0.05f, nextScale.z + dv);
                }
                (void)pie_->ModifyPropertyInActiveDomain(
                    selectedEntityId_, 0u, "Transform/Scale",
                    aero_engine::ScenePropertyValue(nextScale),
                    "gizmo_plane_scale");
            } else {
                if (gizmoSnapEnabled_) {
                    du = std::round(du / 0.5f) * 0.5f;
                    dv = std::round(dv / 0.5f) * 0.5f;
                }
                const aero_engine::FloatVec3 delta{
                    uAxis.x * du + vAxis.x * dv,
                    uAxis.y * du + vAxis.y * dv,
                    uAxis.z * du + vAxis.z * dv};
                if (selectedEntityIds_.size() > 1u && !pie_->IsInPlaySession()) {
                    for (const auto& [eid, startTr] : gizmoMultiStartTransforms_) {
                        if (auto* ent = activeScene_.FindEntity(eid)) {
                            ent->localTransform = startTr;
                            ent->localTransform.position.x += delta.x;
                            ent->localTransform.position.y += delta.y;
                            ent->localTransform.position.z += delta.z;
                        }
                    }
                } else {
                    const aero_engine::FloatVec3 nextPos{
                        gizmoStartTransform_.position.x + delta.x,
                        gizmoStartTransform_.position.y + delta.y,
                        gizmoStartTransform_.position.z + delta.z};
                    (void)pie_->ModifyPropertyInActiveDomain(
                        selectedEntityId_, 0u, "Transform/Position",
                        aero_engine::ScenePropertyValue(nextPos),
                        "gizmo_plane_pos");
                }
            }
            SyncInspectorToUi();
            lastPointerNormX_ = normX;
            lastPointerNormY_ = normY;
            return;
        }

        // D. Multi-select single-axis translation
        if (gizmoMode_ == aero_engine::TransformGizmoMode::Translate &&
            selectedEntityIds_.size() > 1u && !pie_->IsInPlaySession()) {
            float delta = projPx / gizmoPixelsPerUnit_;
            if (gizmoSnapEnabled_) {
                delta = std::round(delta / 0.5f) * 0.5f;
            }
            const aero_engine::FloatVec3& dir =
                (activeGizmoAxis_ == aero_engine::GizmoAxis::X) ? gizmoBasisX_
                : ((activeGizmoAxis_ == aero_engine::GizmoAxis::Y) ? gizmoBasisY_ : gizmoBasisZ_);
            for (const auto& [eid, startTr] : gizmoMultiStartTransforms_) {
                if (auto* ent = activeScene_.FindEntity(eid)) {
                    ent->localTransform = startTr;
                    ent->localTransform.position.x += dir.x * delta;
                    ent->localTransform.position.y += dir.y * delta;
                    ent->localTransform.position.z += dir.z * delta;
                }
            }
            SyncInspectorToUi();
            lastPointerNormX_ = normX;
            lastPointerNormY_ = normY;
            return;
        }

        // E. Local-space single-axis translation (moves along entity's rotated basis vector)
        if (gizmoMode_ == aero_engine::TransformGizmoMode::Translate && localGizmoSpace_) {
            float delta = projPx / gizmoPixelsPerUnit_;
            if (gizmoSnapEnabled_) {
                delta = std::round(delta / 0.5f) * 0.5f;
            }
            const aero_engine::FloatVec3& dir =
                (activeGizmoAxis_ == aero_engine::GizmoAxis::X) ? gizmoBasisX_
                : ((activeGizmoAxis_ == aero_engine::GizmoAxis::Y) ? gizmoBasisY_ : gizmoBasisZ_);
            const aero_engine::FloatVec3 nextPos{
                gizmoStartTransform_.position.x + dir.x * delta,
                gizmoStartTransform_.position.y + dir.y * delta,
                gizmoStartTransform_.position.z + dir.z * delta};
            (void)pie_->ModifyPropertyInActiveDomain(
                selectedEntityId_, 0u, "Transform/Position",
                aero_engine::ScenePropertyValue(nextPos),
                "gizmo_local_pos");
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
            SyncOrientationCubeToUi();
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
    aero_engine::FloatMat4 worldMat{};
    aero_engine::FloatVec3 worldPos{};
    if (FindSelectedEntityWorldMatrix(worldMat, worldPos)) {
        const float hitRadiusPx = 14.0f * std::clamp(appHost_.WindowHost().DpiScale(), 1.0f, 2.0f);
        hoveredGizmoAxis_ = aero_engine::GizmoAxis::None;
        if (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D) {
            if (const auto* ent = activeScene_.FindEntity(selectedEntityId_); ent && ent->sprite2D.has_value()) {
                hoveredGizmoAxis_ = worldRenderer_.HitTestSpriteCornerHandles(
                    worldMat, ent->sprite2D->size, camera_,
                    viewportRhi_.Width(), viewportRhi_.Height(), normX, normY, hitRadiusPx);
            }
        }
        if (hoveredGizmoAxis_ == aero_engine::GizmoAxis::None) {
            hoveredGizmoAxis_ = worldRenderer_.HitTestTransformGizmo(
                worldPos,
                camera_,
                viewportRhi_.Width(),
                viewportRhi_.Height(),
                normX,
                normY,
                gizmoMode_,
                hitRadiusPx,
                localGizmoSpace_ ? &worldMat : nullptr,
                true);
        }
    } else {
        hoveredGizmoAxis_ = aero_engine::GizmoAxis::None;
    }
}

void StudioWorkbenchSession::HandleViewportPointerUp(float normX, float normY, int button) {
    (void)button;
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;

    if (tilemapTool_.IsStrokeActive()) {
        if (tilemapTool_.EndStroke()) {
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            SyncStatusBarToUi();
            RenderSceneViewportAndPublishTexture();
        }
        return;
    }
    if (tilemapRectDragActive_) {
        tilemapRectDragActive_ = false;
        if (tilemapTool_.RectFill(
                selectedEntityId_,
                tilemapRectStartX_,
                tilemapRectStartY_,
                tilemapRectEndX_,
                tilemapRectEndY_,
                tilemapTool_.ActiveTileId())) {
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            SyncStatusBarToUi();
            RenderSceneViewportAndPublishTexture();
        }
        return;
    }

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
        if (sequencerEditor_.IsAutoKeyEnabled() && selectedEntityId_ != 0u) {
            if (const auto* ent = activeScene_.FindEntity(selectedEntityId_)) {
                const auto& t = ent->localTransform;
                if (std::fabs(t.position.x - gizmoStartTransform_.position.x) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Position.X", t.position.x);
                if (std::fabs(t.position.y - gizmoStartTransform_.position.y) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Position.Y", t.position.y);
                if (std::fabs(t.position.z - gizmoStartTransform_.position.z) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Position.Z", t.position.z);
                if (std::fabs(t.rotationEulerDeg.x - gizmoStartTransform_.rotationEulerDeg.x) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Rotation.X", t.rotationEulerDeg.x);
                if (std::fabs(t.rotationEulerDeg.y - gizmoStartTransform_.rotationEulerDeg.y) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Rotation.Y", t.rotationEulerDeg.y);
                if (std::fabs(t.rotationEulerDeg.z - gizmoStartTransform_.rotationEulerDeg.z) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Rotation.Z", t.rotationEulerDeg.z);
                if (std::fabs(t.scale.x - gizmoStartTransform_.scale.x) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Scale.X", t.scale.x);
                if (std::fabs(t.scale.y - gizmoStartTransform_.scale.y) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Scale.Y", t.scale.y);
                if (std::fabs(t.scale.z - gizmoStartTransform_.scale.z) > 1e-4f)
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, "Transform/Scale.Z", t.scale.z);
            }
        }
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

    if (comp == "Entity") {
        if (prop == "Locked") {
            next.locked = boolVal;
            handled = true;
        }
    } else if ((comp == "CameraComponent" || comp == "Camera") && next.camera.has_value()) {
        auto& c = *next.camera;
        if (prop == "Projection") {
            const int v = std::clamp(static_cast<int>(std::lround(floatVal)), 0, 1);
            c.projection = static_cast<aero_engine::CameraProjectionKind>(v);
            handled = true;
        } else if (prop == "FOV" || prop == "FovDegrees" || prop == "Fov") {
            c.fovDegrees = std::clamp(floatVal, 10.0f, 160.0f);
            handled = true;
        } else if (prop == "OrthoHalfHeight") {
            c.orthoHalfHeight = std::clamp(floatVal, 0.25f, 200.0f);
            handled = true;
        } else if (prop == "Near" || prop == "NearPlane") {
            c.nearPlane = std::clamp(floatVal, 0.005f, 100.0f);
            handled = true;
        } else if (prop == "Far" || prop == "FarPlane") {
            c.farPlane = std::clamp(floatVal, 1.0f, 10000.0f);
            handled = true;
        } else if (prop == "Primary" || prop == "IsPrimary") {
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
    } else if (comp == "PointLight3D" && next.pointLight3D.has_value()) {
        auto& l = *next.pointLight3D;
        if (prop == "ColorR") { l.color.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorG") { l.color.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorB") { l.color.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "Intensity") { l.intensity = std::clamp(floatVal, 0.0f, 50.0f); handled = true; }
        else if (prop == "Range") { l.range = std::clamp(floatVal, 0.1f, 500.0f); handled = true; }
        else if (prop == "CastShadows") { l.castShadows = boolVal; handled = true; }
    } else if (comp == "SpotLight3D" && next.spotLight3D.has_value()) {
        auto& l = *next.spotLight3D;
        if (prop == "ColorR") { l.color.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorG") { l.color.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "ColorB") { l.color.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "Intensity") { l.intensity = std::clamp(floatVal, 0.0f, 50.0f); handled = true; }
        else if (prop == "Range") { l.range = std::clamp(floatVal, 0.1f, 500.0f); handled = true; }
        else if (prop == "InnerConeDeg") { l.innerConeDeg = std::clamp(floatVal, 1.0f, 89.0f); handled = true; }
        else if (prop == "OuterConeDeg") { l.outerConeDeg = std::clamp(floatVal, 1.0f, 89.5f); handled = true; }
    } else if (comp == "WorldEnvironment" && next.worldEnvironment.has_value()) {
        auto& env = *next.worldEnvironment;
        if (prop == "SkyTopR") { env.skyTop.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "SkyTopG") { env.skyTop.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "SkyTopB") { env.skyTop.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "SkyHorizonR") { env.skyHorizon.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "SkyHorizonG") { env.skyHorizon.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "SkyHorizonB") { env.skyHorizon.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "GroundColorR") { env.groundColor.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "GroundColorG") { env.groundColor.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "GroundColorB") { env.groundColor.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "FogDensity") { env.fogDensity = std::clamp(floatVal, 0.0f, 5.0f); handled = true; }
        else if (prop == "FogColorR") { env.fogColor.r = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "FogColorG") { env.fogColor.g = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "FogColorB") { env.fogColor.b = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "Exposure") { env.exposure = std::clamp(floatVal, 0.05f, 16.0f); handled = true; }
    } else if (comp == "MeshRenderer3D" && next.mesh3D.has_value()) {
        auto& m = *next.mesh3D;
        if (prop == "Primitive") {
            const int v = std::clamp(static_cast<int>(std::lround(floatVal)), 0, 3);
            m.primitive = static_cast<aero_engine::MeshPrimitiveKind>(v);
            handled = true;
        } else if (prop == "MeshPath") {
            m.meshPath = textVal;
            handled = true;
        } else if (prop == "MaterialPath") {
            m.materialPath = textVal;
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
        else if (prop == "Trigger" || prop == "IsTrigger") { c.isTrigger = boolVal; handled = true; }
        else if (prop == "Layer" || prop == "LayerMask") { c.layerMask = static_cast<std::uint32_t>(std::max(0L, std::lround(floatVal))); handled = true; }
    } else if (comp == "Collider3D" && next.collider3D.has_value()) {
        auto& c = *next.collider3D;
        if (prop == "ExtentsX") { c.halfExtents.x = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "ExtentsY") { c.halfExtents.y = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "ExtentsZ") { c.halfExtents.z = std::max(0.05f, floatVal); handled = true; }
        else if (prop == "OffsetX") { c.offset.x = floatVal; handled = true; }
        else if (prop == "OffsetY") { c.offset.y = floatVal; handled = true; }
        else if (prop == "OffsetZ") { c.offset.z = floatVal; handled = true; }
        else if (prop == "Trigger" || prop == "IsTrigger") { c.isTrigger = boolVal; handled = true; }
        else if (prop == "Layer" || prop == "LayerMask") { c.layerMask = static_cast<std::uint32_t>(std::max(0L, std::lround(floatVal))); handled = true; }
    } else if (comp == "RigidBody2D" && next.rigidBody2D.has_value()) {
        auto& rb = *next.rigidBody2D;
        if (prop == "BodyType") { rb.bodyType = std::clamp(static_cast<int>(std::lround(floatVal)), 0, 2); handled = true; }
        else if (prop == "Mass") { rb.mass = std::max(0.001f, floatVal); handled = true; }
        else if (prop == "GravityScale") { rb.gravityScale = floatVal; handled = true; }
        else if (prop == "LinearDamping") { rb.linearDamping = std::max(0.0f, floatVal); handled = true; }
        else if (prop == "Restitution") { rb.restitution = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "Friction") { rb.friction = std::max(0.0f, floatVal); handled = true; }
        else if (prop == "FixedRotation") { rb.fixedRotation = boolVal; handled = true; }
    } else if (comp == "RigidBody3D" && next.rigidBody3D.has_value()) {
        auto& rb = *next.rigidBody3D;
        if (prop == "BodyType") { rb.bodyType = std::clamp(static_cast<int>(std::lround(floatVal)), 0, 2); handled = true; }
        else if (prop == "Mass") { rb.mass = std::max(0.001f, floatVal); handled = true; }
        else if (prop == "GravityScale") { rb.gravityScale = floatVal; handled = true; }
        else if (prop == "LinearDamping") { rb.linearDamping = std::max(0.0f, floatVal); handled = true; }
        else if (prop == "Restitution") { rb.restitution = std::clamp(floatVal, 0.0f, 1.0f); handled = true; }
        else if (prop == "Friction") { rb.friction = std::max(0.0f, floatVal); handled = true; }
        else if (prop == "FreezeRotation") { rb.freezeRotation = boolVal; handled = true; }
    } else if (comp == "AudioSource" && next.audioSource.has_value()) {
        auto& as = *next.audioSource;
        if (prop == "ClipPath") { as.clipPath = textVal; handled = true; }
        else if (prop == "Volume") { as.volume = std::clamp(floatVal, 0.0f, 4.0f); handled = true; }
        else if (prop == "Pitch") { as.pitch = std::clamp(floatVal, 0.1f, 4.0f); handled = true; }
        else if (prop == "Loop") { as.loop = boolVal; handled = true; }
        else if (prop == "PlayOnStart") { as.playOnStart = boolVal; handled = true; }
        else if (prop == "Spatial3D") { as.spatial3D = boolVal; handled = true; }
        else if (prop == "MaxDistance") { as.maxDistance = std::max(0.5f, floatVal); handled = true; }
    } else if (comp == "AudioListener" && next.audioListener.has_value()) {
        auto& al = *next.audioListener;
        if (prop == "Primary") { al.primary = boolVal; handled = true; }
        else if (prop == "MasterVolume") { al.masterVolume = std::clamp(floatVal, 0.0f, 4.0f); handled = true; }
    } else if (comp == "SequencerPlayer" && next.sequencerPlayer.has_value()) {
        auto& sp = *next.sequencerPlayer;
        if (prop == "ClipPath") { sp.clipPath = textVal; handled = true; }
        else if (prop == "PlayOnStart") { sp.playOnStart = boolVal; handled = true; }
        else if (prop == "Loop") { sp.loop = boolVal; handled = true; }
        else if (prop == "Speed") { sp.speed = std::clamp(floatVal, 0.0f, 16.0f); handled = true; }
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
        if (sequencerEditor_.IsAutoKeyEnabled()) {
            (void)TryAutoKeyPropertyCommit(entityId, propPath, floatVal);
        }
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
            ApplyProjectInputBindingsToWorld(*pie_->ActivePlayWorld());
            AttachDebuggerToActivePlayWorld();
            profiler_.ClearSnapshots();
            currentRewindSnapshotIndex_ = 0u;
            diffBaselineSnapshotIndex_ = 0u;
            lastSnapshotDiff_ = {};
            std::string snapErr;
            if (!profiler_.CaptureWorldSnapshot(*pie_->ActivePlayWorld(), frameCounter_, 0.0, &snapErr)) {
                AppendConsoleLog(ConsoleSeverity::Warn, "Profiler", snapErr);
            } else if (profiler_.SnapshotCount() > 0u) {
                currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
            }
            AppendConsoleLog(ConsoleSeverity::Info, "PIE", "Entered Play Mode (isolated heap)");
            DrainRuntimeDiagnosticsToConsole();
            SyncProfilerToUi();
            SyncDebuggerToUi();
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
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "step") {
        pie_->StepSinglePlayFrame(1.0 / 60.0);
        DrainRuntimeDiagnosticsToConsole();
        UpdateVisualGraphLivePieHighlight();
        SyncInspectorToUi();
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "stop") {
        debugger_.DetachFromScriptRuntime();
        activeDebugExecutionLine_ = 0u;
        activeDebugSourcePath_.clear();
        lastDebugCallStack_.clear();
        lastDebugLocals_.clear();
        pie_->StopPlay(false);
        drainedPlayLogCount_ = 0u;
        if (!lastGraphRuntimeNodes_.empty() || !graphEditor_.ActiveRuntimeNodeIds().empty()) {
            graphEditor_.ClearLivePieHighlight();
            lastGraphRuntimeNodes_.clear();
            SyncVisualGraphToUi();
        }
        AppendConsoleLog(ConsoleSeverity::Info, "PIE", "Stopped Play Mode (discarded runtime edits)");
        SyncDebuggerToUi();
        SyncGameViewportHudToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "stop_keep") {
        debugger_.DetachFromScriptRuntime();
        activeDebugExecutionLine_ = 0u;
        activeDebugSourcePath_.clear();
        lastDebugCallStack_.clear();
        lastDebugLocals_.clear();
        pie_->StopPlay(true);
        drainedPlayLogCount_ = 0u;
        if (!lastGraphRuntimeNodes_.empty() || !graphEditor_.ActiveRuntimeNodeIds().empty()) {
            graphEditor_.ClearLivePieHighlight();
            lastGraphRuntimeNodes_.clear();
            SyncVisualGraphToUi();
        }
        AppendConsoleLog(ConsoleSeverity::Info, "PIE", "Stopped Play Mode & kept tweaks as 1 Undo transaction");
        SyncDebuggerToUi();
        SyncGameViewportHudToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "undo") {
        const bool ok = transactionBus_.Undo();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSequencerPlayerMirror();
        SyncSequencerToUi();
        SyncVisualGraphToUi();
        if (xamlController_.SourceText() != lastSyncedXamlSource_) {
            SyncXamlDesignerToUi(true);
        }
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return ok;
    }
    if (cmd == "redo") {
        const bool ok = transactionBus_.Redo();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSequencerPlayerMirror();
        SyncSequencerToUi();
        SyncVisualGraphToUi();
        if (xamlController_.SourceText() != lastSyncedXamlSource_) {
            SyncXamlDesignerToUi(true);
        }
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return ok;
    }
    if (cmd == "toggle_2d_3d") {
        camera_.projection = (camera_.projection == aero_engine::CameraProjectionKind::Perspective3D)
            ? aero_engine::CameraProjectionKind::Orthographic2D
            : aero_engine::CameraProjectionKind::Perspective3D;
        SyncSceneViewportOverlaysToUi();
        SyncOrientationCubeToUi();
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
    if (cmd == "toggle_collider_gizmos") {
        drawColliderGizmos_ = !drawColliderGizmos_;
        SyncSceneViewportOverlaysToUi();
        return true;
    }
    if (cmd == "toggle_camera_gizmos") {
        drawCameraGizmos_ = !drawCameraGizmos_;
        SyncSceneViewportOverlaysToUi();
        return true;
    }
    if (cmd == "toggle_light_gizmos") {
        drawLightGizmos_ = !drawLightGizmos_;
        SyncSceneViewportOverlaysToUi();
        return true;
    }
    if (cmd == "toggle_orientation_cube") {
        drawOrientationCube_ = !drawOrientationCube_;
        SyncSceneViewportOverlaysToUi();
        SyncOrientationCubeToUi();
        return true;
    }
    if (cmd == "shading_lit") { SetShadingMode(aero_engine::RhiShadingMode::Lit); return true; }
    if (cmd == "shading_unlit") { SetShadingMode(aero_engine::RhiShadingMode::Unlit); return true; }
    if (cmd == "shading_wireframe") { SetShadingMode(aero_engine::RhiShadingMode::Wireframe); return true; }
    if (cmd == "shading_normals") { SetShadingMode(aero_engine::RhiShadingMode::Normals); return true; }
    if (cmd == "shading_entity_id") { SetShadingMode(aero_engine::RhiShadingMode::EntityIdDebug); return true; }
    if (cmd == "shading_cycle") {
        const auto nextMode = static_cast<aero_engine::RhiShadingMode>(
            (static_cast<std::uint8_t>(shadingMode_) + 1u) % 5u);
        SetShadingMode(nextMode);
        return true;
    }
    if (cmd == "snap_camera_front") { SnapCameraToOrientationFace(aero_engine::OrientationCubeFace::PosZ); return true; }
    if (cmd == "snap_camera_back") { SnapCameraToOrientationFace(aero_engine::OrientationCubeFace::NegZ); return true; }
    if (cmd == "snap_camera_right") { SnapCameraToOrientationFace(aero_engine::OrientationCubeFace::PosX); return true; }
    if (cmd == "snap_camera_left") { SnapCameraToOrientationFace(aero_engine::OrientationCubeFace::NegX); return true; }
    if (cmd == "snap_camera_top") { SnapCameraToOrientationFace(aero_engine::OrientationCubeFace::PosY); return true; }
    if (cmd == "snap_camera_bottom") { SnapCameraToOrientationFace(aero_engine::OrientationCubeFace::NegY); return true; }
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
    if (cmd == "focus_pane_debugger" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"debugger"}}}});
    }
    if (cmd == "focus_pane_profiler" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"profiler"}}}});
    }
    if (cmd == "focus_pane_agraph" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"agraph"}}}});
    }
    if (cmd == "focus_pane_sequencer" && rootObj.valid()) {
        layoutDirty_ = true;
        return appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"sequencer"}}}});
    }
    if (cmd == "console_clear") {
        consoleEntries_.clear();
        return true;
    }
    if (cmd == "show_about") {
        AppendConsoleLog(ConsoleSeverity::Info, "AeroStudio", "AeroStudio Dual-Domain Workbench (Zero-RTTI AeroEngine + RealScript + AeroGUI2)");
        return true;
    }

    // Entity Creation (Empty, Cube, Sphere, Plane, Camera, Dir/Point/Spot Light, WorldEnv, AudioSource, Sprite2D, Tilemap2D)
    if (cmd == "create_empty" || cmd == "create_cube" || cmd == "create_sphere" ||
        cmd == "create_plane" || cmd == "create_camera" || cmd == "create_light" ||
        cmd == "create_point_light" || cmd == "create_spot_light" ||
        cmd == "create_world_env" || cmd == "create_audio_source" ||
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
        } else if (cmd == "create_point_light") {
            prefix = "PointLight_";
            tpl.localTransform.position = {camera_.target.x, 3.0f, camera_.target.z};
            tpl.pointLight3D = aero_engine::PointLight3D{};
        } else if (cmd == "create_spot_light") {
            prefix = "SpotLight_";
            tpl.localTransform.position = {camera_.target.x, 4.5f, camera_.target.z};
            tpl.spotLight3D = aero_engine::SpotLight3D{};
        } else if (cmd == "create_world_env") {
            prefix = "WorldEnv_";
            tpl.worldEnvironment = aero_engine::WorldEnvironment{};
        } else if (cmd == "create_audio_source") {
            prefix = "AudioSource_";
            tpl.audioSource = aero_engine::AudioSourceData{};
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

    // Game Viewport PIE Input Action & InputMap Key Routing (Phase 6.3 + 7.3)
    if ((cmd == "game_input_down" || cmd == "game_input_up") && rootObj.valid()) {
        const bool isDown = (cmd == "game_input_down");
        bool handled = false;
        const int keyCode = readHostInt("PendingInputKeyCode", 0);
        if (keyCode > 0) {
            SetGameInputKey(static_cast<std::uint16_t>(keyCode), isDown);
            handled = true;
        }
        std::string action;
        if (ReadHostStringMember(appHost_, rootObj, "PendingInputAction", action) && !action.empty()) {
            SetGameInputAction(action, isDown);
            if (action == "MoveUp") SetGameInputAction("MoveForward", isDown);
            if (action == "MoveDown") SetGameInputAction("MoveBack", isDown);
            handled = true;
        }
        return handled;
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
                if (ok && sequencerEditor_.IsAutoKeyEnabled() &&
                    propPath != "Entity/Active" && propPath != "Entity/Name" && propPath != "Entity/UniqueName") {
                    (void)TryAutoKeyPropertyCommit(selectedEntityId_, propPath, fv);
                }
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

    // Content Drawer 2.0 Commands (Phase 6.4 + 7.2 + 9.2)
    if (cmd == "refresh_assets") {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace();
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
    }
    if (cmd == "bake_asset_thumbnails" && !assetDb_.ProjectRoot().empty()) {
        bakedThumbnailCount_ = 0u;
        for (const auto& rec : assetDb_.AllAssets()) {
            if (assetDb_.BakeAssetThumbnailToCache(rec.guid, nullptr)) {
                ++bakedThumbnailCount_;
            }
        }
        AppendConsoleLog(ConsoleSeverity::Info, "Assets",
            "Baked " + std::to_string(bakedThumbnailCount_) + " 64x64 RGBA thumbnails into .aerocache/thumbs/");
        return true;
    }
    if (cmd == "new_material" && !assetDb_.ProjectRoot().empty()) {
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string relPath = "materials/NewMaterial" + idxStr + ".amat";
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
            return true;
        }
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "Assets", err);
        return false;
    }
    if (cmd == "new_sequencer" && !assetDb_.ProjectRoot().empty()) {
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string relPath = "anims/NewSequence" + idxStr + ".aseq";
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
    }
    if (cmd == "new_script" && !assetDb_.ProjectRoot().empty()) {
        const std::string idxStr = std::to_string(newAssetCounter_++);
        const std::string clsName = "NewBehaviour" + idxStr;
        const std::string relPath = "scripts/" + clsName + ".rs";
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
            lastReloadStats_ = pie_->CompileOrHotReloadScripts(GatherProjectScriptsAndGraphs());
            RefreshDebugProgramBinding();
            ScanAndLoadEditorPlugins();
            RefreshGitStatus();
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
    }
    if (cmd == "inspect_asset_refs" && rootObj.valid()) {
        std::string relPath;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingAssetPath", relPath) || relPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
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
        std::string banner = "RefViewer [" + relPath + "] In(" +
            std::to_string(lastAssetReferenceReport_.incomingReferencers.size()) + "): " +
            (inSummary.empty() ? "none (safe to delete)" : inSummary) +
            " | Out(" + std::to_string(lastAssetReferenceReport_.outgoingDeps.size()) + "): " +
            (outSummary.empty() ? "none" : outSummary) +
            (hasThumb ? " | Thumb: 64x64 OK" : "");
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
            (void)xamlController_.LoadSource(xamlText, nullptr);
            SyncXamlDesignerToUi(true);
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}}});
            return true;
        }
        if (rec->kind == AssetKind::StateGraph) {
            activeGraphPath_ = rec->absolutePath;
            std::string graphErr;
            if (graphEditor_.LoadFromFile(activeGraphPath_, &graphErr)) {
                graphEditor_.ClearLivePieHighlight();
                lastGraphRuntimeNodes_.clear();
                selectedGraphNodeId_.clear();
                SyncVisualGraphToUi();
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"agraph"}}}});
                AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Opened visual graph: " + rec->relativePath);
                return true;
            }
            if (!graphErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Error, "Graph", graphErr);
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
        if (rec->kind == AssetKind::Sequencer) {
            std::string seqErr;
            if (sequencerEditor_.LoadFromFile(rec->absolutePath, &seqErr)) {
                activeSequencerPath_ = rec->absolutePath;
                SyncSequencerPlayerMirror();
                SyncSequencerToUi();
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"sequencer"}}}});
                AppendConsoleLog(ConsoleSeverity::Info, "Sequencer", "Loaded clip: " + rec->relativePath);
                return true;
            }
            if (!seqErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Error, "Sequencer", seqErr);
            }
            return false;
        }
        if (rec->kind == AssetKind::Material) {
            aero_engine::MaterialAsset mat;
            if (mat.ParseFromText(ReadFileUtf8(rec->absolutePath), nullptr)) {
                const std::string info = "Material [" + rec->relativePath + "] name=" + mat.name +
                    " metallic=" + std::to_string(mat.metallic) + " roughness=" + std::to_string(mat.roughness);
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetAssetImpactText",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{info}}},
                     aero::UnifiedValue{false}});
                AppendConsoleLog(ConsoleSeverity::Info, "Material", info);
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
        diffBaselineSnapshotIndex_ = 0u;
        lastSnapshotDiff_ = {};
        SyncProfilerToUi();
        return true;
    }
    if (cmd == "profiler_set_baseline_a") {
        if (profiler_.SnapshotCount() == 0u) return false;
        diffBaselineSnapshotIndex_ = std::min(currentRewindSnapshotIndex_, profiler_.SnapshotCount() - 1u);
        AppendConsoleLog(ConsoleSeverity::Info, "Profiler",
            "Set RSBS Diff Baseline A = snapshot #" + std::to_string(diffBaselineSnapshotIndex_));
        if (rootObj.valid()) {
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
    }
    if (cmd == "profiler_diff_a_to_current") {
        if (!pie_->ActivePlayWorld() || profiler_.SnapshotCount() == 0u) return false;
        const std::size_t maxIdx = profiler_.SnapshotCount() - 1u;
        const std::size_t idxA = std::min(diffBaselineSnapshotIndex_, maxIdx);
        const std::size_t idxB = std::min(currentRewindSnapshotIndex_, maxIdx);
        std::string diffErr;
        lastSnapshotDiff_ = profiler_.DiffSnapshots(idxA, idxB, *pie_->ActivePlayWorld(), &diffErr);
        std::string reportStr;
        if (!lastSnapshotDiff_.succeeded) {
            reportStr = "RSBS Diff failed: " + (diffErr.empty() ? lastSnapshotDiff_.error : diffErr);
            AppendConsoleLog(ConsoleSeverity::Warn, "ProfilerDiff", reportStr);
        } else if (lastSnapshotDiff_.entityDiffs.empty()) {
            reportStr = "RSBS Diff #" + std::to_string(idxA) + " (tick " + std::to_string(lastSnapshotDiff_.tickA) +
                ") -> #" + std::to_string(idxB) + " (tick " + std::to_string(lastSnapshotDiff_.tickB) + "): 0 changed entities";
            AppendConsoleLog(ConsoleSeverity::Info, "ProfilerDiff", reportStr);
        } else {
            reportStr = "RSBS Diff #" + std::to_string(idxA) + " (t" + std::to_string(lastSnapshotDiff_.tickA) +
                ") -> #" + std::to_string(idxB) + " (t" + std::to_string(lastSnapshotDiff_.tickB) + "): " +
                std::to_string(lastSnapshotDiff_.entityDiffs.size()) + " entity(s) changed | ";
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
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetProfilerDiffReport",
                {aero::UnifiedValue{static_cast<std::int64_t>(idxA)},
                 aero::UnifiedValue{static_cast<std::int64_t>(idxB)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{reportStr}}}});
        }
        return lastSnapshotDiff_.succeeded;
    }

    // Phase 8.3 Integrated Script Debugger Commands
    if (cmd == "dbg_toggle_breakpoint" && rootObj.valid()) {
        const int line1 = readHostInt("PendingBreakpointLine", 0);
        if (line1 <= 0 || activeScriptPath_.empty()) return false;
        const std::string pathKey = activeScriptPath_.generic_string();
        const bool added = debugger_.ToggleBreakpoint(pathKey, static_cast<std::size_t>(line1));
        SyncCodeBreakpointsToUi();
        SyncDebuggerToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Debugger",
            std::string(added ? "Set breakpoint " : "Removed breakpoint ") +
            activeScriptPath_.filename().string() + ":" + std::to_string(line1));
        return true;
    }
    if (cmd == "dbg_sync_breakpoints" && rootObj.valid()) {
        if (activeScriptPath_.empty()) return false;
        std::string csv;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingBreakpointLines", csv);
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
        for (const auto& bp : existing) {
            current.insert(bp.line1Based);
        }
        for (const auto ln : current) {
            if (desired.count(ln) == 0u) {
                (void)debugger_.ToggleBreakpoint(pathKey, ln);
            }
        }
        for (const auto ln : desired) {
            if (current.count(ln) == 0u) {
                (void)debugger_.ToggleBreakpoint(pathKey, ln);
            }
        }
        SyncDebuggerToUi();
        return true;
    }
    if (cmd == "dbg_continue") {
        activeDebugExecutionLine_ = 0u;
        debugger_.Continue();
        if (pie_->Mode() == EditorSessionMode::Paused) {
            pie_->ResumePlay();
        }
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "dbg_pause") {
        debugger_.Pause();
        if (pie_->Mode() == EditorSessionMode::Playing) {
            pie_->PausePlay();
        }
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "dbg_step_over" || cmd == "dbg_step_into" || cmd == "dbg_step_out") {
        if (cmd == "dbg_step_over") debugger_.StepOver();
        else if (cmd == "dbg_step_into") debugger_.StepInto();
        else debugger_.StepOut();
        if (pie_->IsInPlaySession() && !debugger_.IsPaused()) {
            pie_->StepSinglePlayFrame(1.0 / 60.0);
            DrainRuntimeDiagnosticsToConsole();
        }
        SyncInspectorToUi();
        SyncDebuggerToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "dbg_eval_watch" && rootObj.valid()) {
        std::string expr;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingWatchExpr", expr);
        if (expr.empty()) return false;
        lastWatchExpression_ = expr;
        std::uint32_t frameId = lastDebugCallStack_.empty() ? 1u : lastDebugCallStack_.front().frameId;
        std::string evalErr;
        if (const auto val = debugger_.EvaluateWatch(expr, frameId, &evalErr)) {
            lastWatchResult_ = *val;
            debuggerWatchError_ = false;
        } else {
            bool foundLocal = false;
            for (const auto& loc : lastDebugLocals_) {
                if (loc.name == expr) {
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
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetDebugWatchResult",
            {aero::UnifiedValue{aero::StringValue{std::string_view{lastWatchExpression_}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{lastWatchResult_}}},
             aero::UnifiedValue{debuggerWatchError_}});
        AppendConsoleLog(debuggerWatchError_ ? ConsoleSeverity::Warn : ConsoleSeverity::Info,
            "Debugger", "Watch '" + lastWatchExpression_ + "' => " + lastWatchResult_);
        return true;
    }
    if (cmd == "dbg_start_dap" || cmd == "dbg_stop_dap" || cmd == "dbg_toggle_dap") {
        const bool shouldStart = (cmd == "dbg_start_dap") || (cmd == "dbg_toggle_dap" && !debugger_.IsDapServerRunning());
        if (shouldStart) {
            RefreshDebugProgramBinding();
            const int reqPort = readHostInt("PendingDapPort", 4711);
            const std::uint16_t port = static_cast<std::uint16_t>(std::clamp(reqPort, 0, 65535));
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
        } else {
            debugger_.StopDapServer();
            AppendConsoleLog(ConsoleSeverity::Info, "DAP", "Stopped embedded DAP TCP server");
            SyncDebuggerToUi();
            return true;
        }
    }

    // Phase 9.2 Project Hub & Project Settings Commands
    if (cmd == "open_project_hub" && rootObj.valid()) {
        SyncProjectHubToUi();
        return appHost_.InvokeScriptMethod(rootObj, "HostOpenProjectHub");
    }
    if (cmd == "hub_open_recent" && rootObj.valid()) {
        std::string dirStr;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingProjectDir", dirStr) || dirStr.empty()) return false;
        std::string err;
        const bool ok = OpenProject(std::filesystem::path(dirStr), &err);
        if (!ok && !err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "ProjectHub", err);
        return ok;
    }
    if ((cmd == "hub_create_blank" || cmd == "hub_create_platformer2d" ||
         cmd == "hub_create_action3d" || cmd == "hub_create_uiapp") && rootObj.valid()) {
        std::string projName;
        std::string projDir;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingProjectName", projName);
        (void)ReadHostStringMember(appHost_, rootObj, "PendingProjectDir", projDir);
        if (projName.empty()) projName = "NewAeroProject";
        std::filesystem::path dest = projDir.empty()
            ? (config_.studioRootDir / ".aerocache" / "projects" / projName)
            : std::filesystem::path(projDir);
        TemplateKind kind = TemplateKind::Blank;
        if (cmd == "hub_create_platformer2d") kind = TemplateKind::Platformer2D;
        else if (cmd == "hub_create_action3d") kind = TemplateKind::Action3D;
        else if (cmd == "hub_create_uiapp") kind = TemplateKind::UiApp;
        std::string err;
        const bool ok = CreateProjectFromTemplateAndOpen(dest, projName, kind, &err);
        if (!ok && !err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "ProjectHub", err);
        } else if (ok) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseProjectHub");
            AppendConsoleLog(ConsoleSeverity::Info, "ProjectHub",
                "Created & opened project '" + projName + "' at " + dest.generic_string());
        }
        return ok;
    }
    if (cmd == "open_project_settings" && rootObj.valid()) {
        SyncProjectSettingsToUi();
        return appHost_.InvokeScriptMethod(rootObj, "HostOpenProjectSettings");
    }
    if (cmd == "save_project_settings" && rootObj.valid()) {
        std::string pName;
        std::string startupScene;
        if (ReadHostStringMember(appHost_, rootObj, "PendingProjectName", pName) && !pName.empty()) {
            projectSettings_.projectName = pName;
        }
        if (ReadHostStringMember(appHost_, rootObj, "PendingStartupScene", startupScene) && !startupScene.empty()) {
            projectSettings_.startupScenePath = startupScene;
        }
        aero::UnifiedValue ofpaVal{};
        if (appHost_.ReadScriptMember(rootObj, "PendingUseOfpa", ofpaVal)) {
            if (const auto* bp = std::get_if<bool>(&ofpaVal)) {
                projectSettings_.useTextOfpaShards = *bp;
            }
        }
        std::string err;
        const bool ok = SaveProjectSettings(&err);
        if (ok) {
            SyncProjectSettingsToUi();
            (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseProjectSettings");
        } else if (!err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "ProjectSettings", err);
        }
        return ok;
    }
    if (cmd == "proj_add_input_binding" && rootObj.valid()) {
        std::string actName;
        std::string keysCsv;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingNewInputAction", actName);
        (void)ReadHostStringMember(appHost_, rootObj, "PendingNewInputKeys", keysCsv);
        if (actName.empty()) return false;
        InputActionBinding b{};
        b.actionName = actName;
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
    }
    if (cmd == "proj_set_physics_layer" && rootObj.valid()) {
        const int idx = readHostInt("PendingPhysicsLayerIndex", -1);
        std::string layerName;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingPhysicsLayerName", layerName);
        if (idx >= 0 && static_cast<std::size_t>(idx) < PhysicsLayerConfig::kMaxLayers && !layerName.empty()) {
            projectSettings_.physicsLayers.layerNames[static_cast<std::size_t>(idx)] = layerName;
            SyncProjectSettingsToUi();
            return true;
        }
        return false;
    }

    // Phase 9.3 Self-Hosted Editor Plugins Commands
    if (cmd == "plugin_rescan") {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        ScanAndLoadEditorPlugins();
        SyncPluginsToUi();
        return true;
    }
    if (cmd.size() > 11u && cmd.substr(0, 11u) == "plugin_run:") {
        const std::string_view menuPath = cmd.substr(11u);
        lastPluginResult_ = pluginRegistry_.ExecuteMenuItem(menuPath);
        for (const auto& line : lastPluginResult_.logs) {
            AppendConsoleLog(ConsoleSeverity::Info, "Plugin", line);
        }
        if (lastPluginResult_.budgetExceeded) {
            AppendConsoleLog(ConsoleSeverity::Error, "PluginTrap",
                "Plugin '" + std::string(menuPath) + "' trapped on instruction budget: " + lastPluginResult_.error);
        } else if (!lastPluginResult_.succeeded) {
            AppendConsoleLog(ConsoleSeverity::Error, "Plugin",
                "Plugin '" + std::string(menuPath) + "' failed: " + lastPluginResult_.error);
        } else {
            std::string summary = "Executed plugin '" + std::string(menuPath) + "'";
            if (!lastPluginResult_.returnValueText.empty()) {
                summary += " => " + lastPluginResult_.returnValueText;
            }
            AppendConsoleLog(ConsoleSeverity::Info, "Plugin", summary);
        }
        return lastPluginResult_.succeeded;
    }

    // Phase 8.2 Interactive Sequencer (Dope Sheet + Bezier Curve + Auto-Key + Events + .aseq Persistence)
    if (cmd == "seq_play") {
        sequencerEditor_.Play();
        SyncSequencerPlayerMirror();
        SyncSequencerToUi();
        return true;
    }
    if (cmd == "seq_pause") {
        sequencerEditor_.Pause();
        SyncSequencerPlayerMirror();
        SyncSequencerToUi();
        return true;
    }
    if (cmd == "seq_stop") {
        sequencerEditor_.Stop();
        sequencerEditor_.Seek(0.0, pie_->IsInPlaySession() ? nullptr : &activeScene_, pie_->ActivePlayWorld());
        SyncSequencerPlayerMirror();
        SyncInspectorToUi();
        SyncSequencerToUi();
        return true;
    }
    if (cmd == "seq_seek" && rootObj.valid()) {
        const float targetTime = std::clamp(
            readHostFloat("PendingSequencerTime", 0.0f),
            0.0f,
            static_cast<float>(sequencerEditor_.Clip().Duration()));
        sequencerEditor_.Seek(
            static_cast<double>(targetTime),
            pie_->IsInPlaySession() ? nullptr : &activeScene_,
            pie_->ActivePlayWorld());
        SyncSequencerPlayerMirror();
        SyncInspectorToUi();
        SyncSequencerToUi();
        return true;
    }
    if (cmd == "seq_add_key_pos_x" && selectedEntityId_ != 0) {
        aero_engine::FloatVec3 pos{};
        if (!FindSelectedEntityWorldPosition(pos)) return false;
        const bool ok = sequencerEditor_.AddOrUpdateFloatKey(
            selectedEntityId_,
            "Transform/Position.X",
            sequencerEditor_.CurrentTime(),
            pos.x,
            aero_engine::KeyframeInterpMode::Linear);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncSequencerPlayerMirror();
            SyncSequencerToUi();
            SyncStatusBarToUi();
        }
        return ok;
    }
    if (cmd == "seq_toggle_autokey") {
        sequencerEditor_.SetAutoKeyEnabled(!sequencerEditor_.IsAutoKeyEnabled());
        SyncSequencerToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Sequencer",
            sequencerEditor_.IsAutoKeyEnabled() ? "Auto-Key Recording ENABLED" : "Auto-Key Recording DISABLED");
        return true;
    }
    if (cmd == "seq_add_event") {
        std::string payload;
        if (rootObj.valid()) {
            (void)ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", payload);
        }
        std::string scriptType = "Script";
        std::string methodName = "OnSequenceEvent";
        if (selectedEntityId_ != 0u) {
            if (const auto* ent = activeScene_.FindEntity(selectedEntityId_); ent && !ent->scripts.empty()) {
                scriptType = ent->scripts.front().canonicalTypeName;
            }
        }
        if (!payload.empty()) {
            const std::size_t sep = payload.find("::");
            if (sep != std::string::npos) {
                scriptType = payload.substr(0u, sep);
                methodName = payload.substr(sep + 2u);
            } else {
                methodName = payload;
            }
        }
        const bool ok = sequencerEditor_.AddScriptEventKey(
            sequencerEditor_.CurrentTime(),
            selectedEntityId_,
            scriptType,
            methodName,
            {});
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncSequencerPlayerMirror();
            SyncSequencerToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Sequencer", "Added event key: " + scriptType + "::" + methodName);
        }
        return ok;
    }
    if (cmd == "seq_save") {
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
    }

    // Phase 8.1 Interactive Visual Graph Editor (.agraph FSM / BT / ShaderGraph)
    if (cmd == "graph_add_node") {
        std::string kindOrTitle;
        if (rootObj.valid()) {
            (void)ReadHostStringMember(appHost_, rootObj, "PendingGraphNodeKind", kindOrTitle);
            if (kindOrTitle.empty()) {
                (void)ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", kindOrTitle);
            }
        }
        if (kindOrTitle.empty()) {
            if (graphEditor_.Domain() == VisualGraphDomain::BehaviorTree) {
                kindOrTitle = "Action";
            } else if (graphEditor_.Domain() == VisualGraphDomain::ShaderGraph) {
                kindOrTitle = "ColorConst";
            } else {
                kindOrTitle = "State";
            }
        }
        const auto existingNodes = graphEditor_.BuildViewNodes();
        const std::size_t idx = existingNodes.size();
        const float nx = 60.0f + static_cast<float>(idx % 4u) * 210.0f;
        const float ny = 60.0f + static_cast<float>(idx / 4u) * 125.0f;
        const std::string addedId = graphEditor_.AddNode(kindOrTitle, nx, ny);
        if (!addedId.empty()) {
            transactionBus_.BreakCoalesceChain();
            selectedGraphNodeId_ = addedId;
            SyncVisualGraphToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Added node '" + addedId + "' (" + kindOrTitle + ")");
            return true;
        }
        return false;
    }
    if (cmd == "graph_connect") {
        std::string fromNode;
        std::string toNode;
        std::string fromPin;
        std::string toPin;
        std::string linkLabel;
        if (rootObj.valid()) {
            (void)ReadHostStringMember(appHost_, rootObj, "PendingGraphFromNode", fromNode);
            (void)ReadHostStringMember(appHost_, rootObj, "PendingGraphToNode", toNode);
            (void)ReadHostStringMember(appHost_, rootObj, "PendingGraphFromPin", fromPin);
            (void)ReadHostStringMember(appHost_, rootObj, "PendingGraphToPin", toPin);
            (void)ReadHostStringMember(appHost_, rootObj, "PendingGraphLinkLabel", linkLabel);
        }
        const auto viewNodes = graphEditor_.BuildViewNodes();
        if ((fromNode.empty() || toNode.empty()) && viewNodes.size() >= 2u) {
            fromNode = viewNodes[viewNodes.size() - 2u].id;
            toNode = viewNodes[viewNodes.size() - 1u].id;
        }
        if (fromNode.empty() || toNode.empty()) return false;
        if (fromPin.empty() || toPin.empty()) {
            for (const auto& vn : viewNodes) {
                if (vn.id == fromNode && fromPin.empty() && !vn.outputs.empty()) {
                    fromPin = vn.outputs.front();
                }
                if (vn.id == toNode && toPin.empty() && !vn.inputs.empty()) {
                    toPin = vn.inputs.front();
                }
            }
        }
        if (graphEditor_.ConnectPins(fromNode, fromPin, toNode, toPin, linkLabel)) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Connected " + fromNode + " -> " + toNode);
            return true;
        }
        return false;
    }
    if (cmd == "graph_remove_node") {
        std::string targetId;
        if (rootObj.valid()) {
            (void)ReadHostStringMember(appHost_, rootObj, "PendingGraphNodeId", targetId);
        }
        if (targetId.empty() && rootObj.valid()) {
            const int selIdx = readHostInt("StateMachineGraph.SelectedNodeIndex", -1);
            const auto viewNodes = graphEditor_.BuildViewNodes();
            if (selIdx >= 0 && static_cast<std::size_t>(selIdx) < viewNodes.size()) {
                targetId = viewNodes[static_cast<std::size_t>(selIdx)].id;
            }
        }
        if (targetId.empty()) {
            targetId = selectedGraphNodeId_;
        }
        if (targetId.empty()) {
            const auto viewNodes = graphEditor_.BuildViewNodes();
            if (!viewNodes.empty()) {
                targetId = viewNodes.back().id;
            }
        }
        if (targetId.empty()) return false;
        if (graphEditor_.RemoveNode(targetId)) {
            transactionBus_.BreakCoalesceChain();
            if (selectedGraphNodeId_ == targetId) selectedGraphNodeId_.clear();
            SyncVisualGraphToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Removed node '" + targetId + "'");
            return true;
        }
        return false;
    }
    if (cmd == "graph_save_compile") {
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
                    lastReloadStats_ = pie_->CompileOrHotReloadScripts(allSources);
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
    }

    // Phase 7.3 2D Tilemap Brush & Paint Mode Tool Strip
    if (cmd == "tilemap_mode_off") {
        tilemapToolEnabled_ = false;
        tilemapRectDragActive_ = false;
        tilemapTool_.CancelStroke();
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "tilemap_mode_brush") {
        tilemapToolEnabled_ = true;
        tilemapRectDragActive_ = false;
        tilemapTool_.SetMode(TilemapToolMode::Brush);
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "tilemap_mode_eraser") {
        tilemapToolEnabled_ = true;
        tilemapRectDragActive_ = false;
        tilemapTool_.SetMode(TilemapToolMode::Eraser);
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "tilemap_mode_rect") {
        tilemapToolEnabled_ = true;
        tilemapRectDragActive_ = false;
        tilemapTool_.SetMode(TilemapToolMode::RectFill);
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "tilemap_mode_flood") {
        tilemapToolEnabled_ = true;
        tilemapRectDragActive_ = false;
        tilemapTool_.SetMode(TilemapToolMode::FloodFill);
        SyncSceneViewportOverlaysToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "tilemap_tile_1") {
        tilemapTool_.SetActiveTileId(1);
        SyncSceneViewportOverlaysToUi();
        return true;
    }
    if (cmd == "tilemap_tile_2") {
        tilemapTool_.SetActiveTileId(2);
        SyncSceneViewportOverlaysToUi();
        return true;
    }

    // Phase 8.4 Interactive XAML Visual Designer 2.0 (Control Palette + Canvas Hit-Test + Adorner + Resize)
    if (cmd == "xaml_insert_button") { return InsertXamlPaletteControl("Button"); }
    if (cmd == "xaml_insert_textblock") { return InsertXamlPaletteControl("TextBlock"); }
    if (cmd == "xaml_insert_stackpanel") { return InsertXamlPaletteControl("StackPanel"); }
    if (cmd == "xaml_insert_slider") { return InsertXamlPaletteControl("Slider"); }
    if (cmd == "xaml_insert_checkbox") { return InsertXamlPaletteControl("CheckBox"); }
    if (cmd == "xaml_insert_control" && rootObj.valid()) {
        std::string kind;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", kind);
        return !kind.empty() && InsertXamlPaletteControl(kind);
    }
    if (cmd == "xaml_canvas_click" && rootObj.valid()) {
        const float cx = readHostFloat("PendingXamlClickX", 0.0f);
        const float cy = readHostFloat("PendingXamlClickY", 0.0f);
        RefreshXamlVisualBounds();
        std::int32_t hitId = -1;
        SelectionAdornerRect adorner{};
        if (xamlController_.HitTestCanvasPoint(cx, cy, hitId, &adorner)) {
            xamlController_.SelectElement(hitId);
            SyncXamlDesignerToUi(false);
            return true;
        }
        xamlController_.SelectElement(-1);
        SyncXamlDesignerToUi(false);
        return false;
    }
    if (cmd == "xaml_resize_selected" && rootObj.valid()) {
        const float dx = readHostFloat("PendingXamlResizeDx", 0.0f);
        const float dy = readHostFloat("PendingXamlResizeDy", 0.0f);
        const int handleIdx = readHostInt("PendingXamlHandleIndex", 7);
        RefreshXamlVisualBounds();
        if (xamlController_.ResizeOrMoveSelectedElement(dx, dy, handleIdx)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "xaml_code_cursor_sync" && rootObj.valid()) {
        const int line1 = std::max(1, readHostInt("PendingCodeLine", 0) + 1);
        const int col1 = std::max(1, readHostInt("PendingCodeCol", 0) + 1);
        const std::int32_t selId = xamlController_.SyncSelectionFromCodeCursor(line1, col1);
        SyncXamlDesignerToUi(false);
        return selId >= 0;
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
    opts.selectedEntityIds = selectedEntityIds_;
    opts.gizmoMode = gizmoMode_;
    opts.activeGizmoAxis = activeGizmoAxis_;
    opts.hoveredGizmoAxis = hoveredGizmoAxis_;
    opts.assetRootDir = assetDb_.ProjectRoot();
    opts.shadingMode = shadingMode_;
    opts.drawWorldGrid = drawWorldGrid_;
    opts.draw2DColliderGizmos = draw2DColliderGizmos_;
    opts.drawColliderGizmos = drawColliderGizmos_;
    opts.drawCameraGizmos = drawCameraGizmos_;
    opts.drawLightGizmos = drawLightGizmos_;
    opts.gizmoLocalSpace = localGizmoSpace_;
    opts.drawOrientationCube = drawOrientationCube_;
    opts.drawSelectionOutline = true;
    opts.elapsedTimeSec = static_cast<float>(frameCounter_) * (1.0f / 60.0f);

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
            !xamlController_.SourceText().empty()) {
            hudXaml = xamlController_.SourceText();
        } else {
            hudXaml = ReadFileUtf8(hudRec->absolutePath);
        }
    } else if (!xamlController_.SourceText().empty()) {
        hudXaml = xamlController_.SourceText();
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
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSceneViewportExtendedOverlays",
        {aero::UnifiedValue{static_cast<std::int64_t>(shadingMode_)},
         aero::UnifiedValue{drawColliderGizmos_},
         aero::UnifiedValue{drawCameraGizmos_},
         aero::UnifiedValue{drawLightGizmos_},
         aero::UnifiedValue{drawOrientationCube_}});
    bool hasTilemapSelected = false;
    if (selectedEntityId_ != 0u) {
        if (const auto* ent = activeScene_.FindEntity(selectedEntityId_); ent && ent->tilemap2D.has_value()) {
            hasTilemapSelected = true;
        }
    }
    const bool showTilemapStrip =
        tilemapToolEnabled_ ||
        hasTilemapSelected ||
        camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetTilemapToolbarState",
        {aero::UnifiedValue{tilemapToolEnabled_},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapTool_.Mode())},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapTool_.ActiveTileId())},
         aero::UnifiedValue{showTilemapStrip}});
    SyncOrientationCubeToUi();
}

void StudioWorkbenchSession::SyncOrientationCubeToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    const aero_engine::FloatMat4 view = camera_.ViewMatrix();
    const bool visible = drawOrientationCube_ && (camera_.projection == aero_engine::CameraProjectionKind::Perspective3D);
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetOrientationCubeBasis",
        {aero::UnifiedValue{aero::FloatValue{view.m[0]}},
         aero::UnifiedValue{aero::FloatValue{view.m[1]}},
         aero::UnifiedValue{aero::FloatValue{view.m[2]}},
         aero::UnifiedValue{aero::FloatValue{view.m[4]}},
         aero::UnifiedValue{aero::FloatValue{view.m[5]}},
         aero::UnifiedValue{aero::FloatValue{view.m[6]}},
         aero::UnifiedValue{aero::FloatValue{view.m[8]}},
         aero::UnifiedValue{aero::FloatValue{view.m[9]}},
         aero::UnifiedValue{aero::FloatValue{view.m[10]}},
         aero::UnifiedValue{visible}});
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
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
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

    // Built-in Component Presence for "+ Component" Popup (ALL 15 SceneDocument built-in components!)
    const aero_engine::EntityRecord& r = sel->resolved;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
    for (const auto cname : aero_engine::SceneDocument::BuiltInComponentNames()) {
        const bool present = aero_engine::SceneDocument::HasComponentByName(r, cname);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddBuiltInComponent",
            {aero::UnifiedValue{aero::StringValue{cname}},
             aero::UnifiedValue{present}});
    }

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
    addBool("Entity", "Entity/Locked", "Locked", r.locked);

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
        addString("MeshRenderer3D", "MeshRenderer3D/MaterialPath", "Material (.amat)", m.materialPath);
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
    if (r.pointLight3D.has_value()) {
        const auto& pl = *r.pointLight3D;
        addFloatRange("PointLight3D", "PointLight3D/ColorR", "Color R", pl.color.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("PointLight3D", "PointLight3D/ColorG", "Color G", pl.color.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("PointLight3D", "PointLight3D/ColorB", "Color B", pl.color.b, 0.05f, 0.0f, 1.0f);
        addFloatRange("PointLight3D", "PointLight3D/Intensity", "Intensity", pl.intensity, 0.1f, 0.0f, 50.0f);
        addFloatRange("PointLight3D", "PointLight3D/Range", "Range", pl.range, 0.5f, 0.1f, 500.0f);
        addBool("PointLight3D", "PointLight3D/CastShadows", "Cast Shadows", pl.castShadows);
    }
    if (r.spotLight3D.has_value()) {
        const auto& sl = *r.spotLight3D;
        addFloatRange("SpotLight3D", "SpotLight3D/ColorR", "Color R", sl.color.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("SpotLight3D", "SpotLight3D/ColorG", "Color G", sl.color.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("SpotLight3D", "SpotLight3D/ColorB", "Color B", sl.color.b, 0.05f, 0.0f, 1.0f);
        addFloatRange("SpotLight3D", "SpotLight3D/Intensity", "Intensity", sl.intensity, 0.1f, 0.0f, 50.0f);
        addFloatRange("SpotLight3D", "SpotLight3D/Range", "Range", sl.range, 0.5f, 0.1f, 500.0f);
        addFloatRange("SpotLight3D", "SpotLight3D/InnerConeDeg", "Inner Cone", sl.innerConeDeg, 1.0f, 1.0f, 89.0f);
        addFloatRange("SpotLight3D", "SpotLight3D/OuterConeDeg", "Outer Cone", sl.outerConeDeg, 1.0f, 1.0f, 89.5f);
    }
    if (r.worldEnvironment.has_value()) {
        const auto& env = *r.worldEnvironment;
        addFloatRange("WorldEnvironment", "WorldEnvironment/SkyTopR", "Sky Top R", env.skyTop.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/SkyTopG", "Sky Top G", env.skyTop.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/SkyTopB", "Sky Top B", env.skyTop.b, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/SkyHorizonR", "Horizon R", env.skyHorizon.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/SkyHorizonG", "Horizon G", env.skyHorizon.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/SkyHorizonB", "Horizon B", env.skyHorizon.b, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/GroundColorR", "Ground R", env.groundColor.r, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/GroundColorG", "Ground G", env.groundColor.g, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/GroundColorB", "Ground B", env.groundColor.b, 0.05f, 0.0f, 1.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/FogDensity", "Fog Density", env.fogDensity, 0.01f, 0.0f, 5.0f);
        addFloatRange("WorldEnvironment", "WorldEnvironment/Exposure", "Exposure", env.exposure, 0.05f, 0.05f, 16.0f);
    }
    if (r.rigidBody2D.has_value()) {
        const auto& rb = *r.rigidBody2D;
        addIntRange("RigidBody2D", "RigidBody2D/BodyType", "Body Type (0-2)", rb.bodyType, 0, 2);
        addEnumPicker("RigidBody2D/BodyType", "RB2D Type", "Static=0;Dynamic=1;Kinematic=2", rb.bodyType);
        addFloatRange("RigidBody2D", "RigidBody2D/Mass", "Mass", rb.mass, 0.1f, 0.001f, 10000.0f);
        addFloat("RigidBody2D", "RigidBody2D/GravityScale", "Gravity Scale", rb.gravityScale, 0.1f);
        addFloatRange("RigidBody2D", "RigidBody2D/LinearDamping", "Linear Damping", rb.linearDamping, 0.02f, 0.0f, 10.0f);
        addFloatRange("RigidBody2D", "RigidBody2D/Restitution", "Restitution", rb.restitution, 0.05f, 0.0f, 1.0f);
        addFloatRange("RigidBody2D", "RigidBody2D/Friction", "Friction", rb.friction, 0.05f, 0.0f, 5.0f);
        addBool("RigidBody2D", "RigidBody2D/FixedRotation", "Fixed Rotation", rb.fixedRotation);
    }
    if (r.rigidBody3D.has_value()) {
        const auto& rb = *r.rigidBody3D;
        addIntRange("RigidBody3D", "RigidBody3D/BodyType", "Body Type (0-2)", rb.bodyType, 0, 2);
        addEnumPicker("RigidBody3D/BodyType", "RB3D Type", "Static=0;Dynamic=1;Kinematic=2", rb.bodyType);
        addFloatRange("RigidBody3D", "RigidBody3D/Mass", "Mass", rb.mass, 0.1f, 0.001f, 10000.0f);
        addFloat("RigidBody3D", "RigidBody3D/GravityScale", "Gravity Scale", rb.gravityScale, 0.1f);
        addFloatRange("RigidBody3D", "RigidBody3D/LinearDamping", "Linear Damping", rb.linearDamping, 0.02f, 0.0f, 10.0f);
        addFloatRange("RigidBody3D", "RigidBody3D/Restitution", "Restitution", rb.restitution, 0.05f, 0.0f, 1.0f);
        addFloatRange("RigidBody3D", "RigidBody3D/Friction", "Friction", rb.friction, 0.05f, 0.0f, 5.0f);
        addBool("RigidBody3D", "RigidBody3D/FreezeRotation", "Freeze Rotation", rb.freezeRotation);
    }
    if (r.audioSource.has_value()) {
        const auto& as = *r.audioSource;
        addString("AudioSource", "AudioSource/ClipPath", "Clip Path", as.clipPath);
        addFloatRange("AudioSource", "AudioSource/Volume", "Volume", as.volume, 0.05f, 0.0f, 4.0f);
        addFloatRange("AudioSource", "AudioSource/Pitch", "Pitch", as.pitch, 0.05f, 0.1f, 4.0f);
        addBool("AudioSource", "AudioSource/Loop", "Loop", as.loop);
        addBool("AudioSource", "AudioSource/PlayOnStart", "Play On Start", as.playOnStart);
        addBool("AudioSource", "AudioSource/Spatial3D", "Spatial 3D", as.spatial3D);
        addFloatRange("AudioSource", "AudioSource/MaxDistance", "Max Distance", as.maxDistance, 1.0f, 0.5f, 500.0f);
    }
    if (r.audioListener.has_value()) {
        const auto& al = *r.audioListener;
        addBool("AudioListener", "AudioListener/Primary", "Primary", al.primary);
        addFloatRange("AudioListener", "AudioListener/MasterVolume", "Master Volume", al.masterVolume, 0.05f, 0.0f, 4.0f);
    }
    if (r.sequencerPlayer.has_value()) {
        const auto& sp = *r.sequencerPlayer;
        addString("SequencerPlayer", "SequencerPlayer/ClipPath", "Clip (.aseq)", sp.clipPath);
        addBool("SequencerPlayer", "SequencerPlayer/PlayOnStart", "Play On Start", sp.playOnStart);
        addBool("SequencerPlayer", "SequencerPlayer/Loop", "Loop", sp.loop);
        addFloatRange("SequencerPlayer", "SequencerPlayer/Speed", "Speed", sp.speed, 0.1f, 0.0f, 16.0f);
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
            case AssetKind::Material: kindTag = "Material"; break;
            case AssetKind::Sequencer: kindTag = "Seq"; break;
            default: break;
        }
        const bool isPrefab = (rec.kind == AssetKind::Scene);
        const std::string vcsBadge = VcsBadgeForStatus(lastGitStatus_.StatusFor(rec.relativePath));
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAssetWithVcs",
            {aero::UnifiedValue{aero::StringValue{std::string_view{rec.relativePath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{kindTag}}},
             aero::UnifiedValue{isPrefab},
             aero::UnifiedValue{aero::StringValue{std::string_view{vcsBadge}}}});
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

    const ProfilerStatsSummary stats = profiler_.ComputeStatsSummary(60u);
    char aggBuf[220]{};
    std::snprintf(
        aggBuf,
        sizeof(aggBuf),
        " | Avg %.2fms | P95 %.2fms | Max %.2fms | Spikes(>16.6ms): %zu",
        stats.avgTotalCpuMs,
        stats.p95TotalCpuMs,
        stats.maxTotalCpuMs,
        stats.spikeCountOver16_6Ms);

    const std::string summary =
        profiler_.FormatSummaryReport() +
        std::string(aggBuf) +
        " | RSBS Snapshots: " + std::to_string(profiler_.SnapshotCount()) +
        " | Index: " + std::to_string(currentRewindSnapshotIndex_) +
        " | Baseline A: #" + std::to_string(diffBaselineSnapshotIndex_) +
        " | RHI: " + std::string(viewportRhi_.BackendName());
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetProfilerState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{summary}}},
         aero::UnifiedValue{static_cast<std::int64_t>(profiler_.SnapshotCount())},
         aero::UnifiedValue{static_cast<std::int64_t>(currentRewindSnapshotIndex_)}});

    // Push last 60 frame time samples to CustomDrawElement stacked bar chart
    const auto hist = profiler_.GetFrameTimeHistory(60u);
    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginProfilerChart");
    for (const auto& s : hist) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddProfilerSample",
            {aero::UnifiedValue{aero::FloatValue{static_cast<float>(s.cpuSimMs)}},
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(s.cpuWorldRenderMs)}},
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(s.cpuUiRenderMs)}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitProfilerChart");
}

void StudioWorkbenchSession::RefreshDebugProgramBinding() {
    if (pie_->ActivePlayWorld() && pie_->ActivePlayWorld()->ScriptVm()) {
        debugger_.BindProgram(
            pie_->ActivePlayWorld()->ScriptVm()->program(),
            pie_->ActivePlayWorld()->ScriptVm()->heap());
        return;
    }
    if (pie_->EditToolWorld() && pie_->EditToolWorld()->ScriptVm()) {
        debugger_.BindProgram(
            pie_->EditToolWorld()->ScriptVm()->program(),
            pie_->EditToolWorld()->ScriptVm()->heap());
        return;
    }
    const auto sources = GatherProjectScriptsAndGraphs();
    if (sources.empty()) return;
    cachedDebugApi_ = std::make_unique<realscript::game::GameApi>(
        realscript::game::createIsolatedHeap(),
        std::make_shared<realscript::runtime::NativeHandleRegistry>());
    aero_engine::RegisterEngineScriptBindings(*cachedDebugApi_);
    realscript::game::GameScriptCompiler compiler(*cachedDebugApi_);
    const auto res = compiler.compile(sources);
    if (res.succeeded() && res.program.program()) {
        cachedDebugProgram_ = res.program.program();
        debugger_.BindProgram(cachedDebugProgram_, cachedDebugApi_->heap());
    }
}

void StudioWorkbenchSession::AttachDebuggerToActivePlayWorld() {
    auto* pw = pie_->ActivePlayWorld();
    if (!pw || !pw->ScriptVm()) return;
    debugger_.SetBlockOnStop(false);
    debugger_.SetStopDecisionCallback(
        [this](const DebugStopSnapshot& snap, ScriptDebuggerSession& sess) -> realscript::debug::ResumeMode {
            ++debuggerStopCount_;
            lastDebugCallStack_ = snap.callStack;
            lastDebugLocals_.clear();
            if (!snap.callStack.empty()) {
                const auto& top = snap.callStack.front();
                activeDebugSourcePath_ = top.sourcePath;
                activeDebugExecutionLine_ = top.line1Based;
                lastDebugLocals_ = top.arguments;
                lastDebugLocals_.insert(lastDebugLocals_.end(), top.locals.begin(), top.locals.end());
                if (!lastWatchExpression_.empty()) {
                    std::string evalErr;
                    if (const auto val = sess.EvaluateWatch(lastWatchExpression_, top.frameId, &evalErr)) {
                        lastWatchResult_ = *val;
                        debuggerWatchError_ = false;
                    } else if (!evalErr.empty()) {
                        lastWatchResult_ = evalErr;
                        debuggerWatchError_ = true;
                    }
                }
            }
            if (pie_->Mode() == EditorSessionMode::Playing) {
                pie_->PausePlay();
            }
            return realscript::debug::ResumeMode::Continue;
        });
    debugger_.AttachToScriptRuntime(*pw->ScriptVm());
}

void StudioWorkbenchSession::ApplyProjectInputBindingsToWorld(aero_engine::EngineWorld& world) {
    for (const auto& binding : projectSettings_.inputActions) {
        if (binding.actionName.empty()) continue;
        for (const auto& keyName : binding.keys) {
            const std::uint32_t kc = KeyNameToInputKey(keyName);
            if (kc != 0u) {
                world.BindInputKey(binding.actionName, kc);
            }
        }
    }
}

void StudioWorkbenchSession::SyncCodeBreakpointsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || activeScriptPath_.empty()) return;
    const auto bps = debugger_.BreakpointsForFile(activeScriptPath_.generic_string());
    std::string csv;
    for (std::size_t i = 0; i < bps.size(); ++i) {
        if (i > 0) csv += ",";
        csv += std::to_string(bps[i].line1Based);
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetCodeBreakpoints",
        {aero::UnifiedValue{aero::StringValue{std::string_view{csv}}}});
}

void StudioWorkbenchSession::SyncDebuggerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const bool isPaused = debugger_.IsPaused() || (pie_->Mode() == EditorSessionMode::Paused && activeDebugExecutionLine_ > 0u);
    const bool dapOn = debugger_.IsDapServerRunning();
    const int dapPort = static_cast<int>(debugger_.DapBoundPort());
    const auto allBps = debugger_.AllBreakpoints();

    std::string status = isPaused ? "PAUSED" : (pie_->IsInPlaySession() ? "RUNNING" : "IDLE");
    status += " | BPs: " + std::to_string(allBps.size());
    status += " | Stops: " + std::to_string(debuggerStopCount_);
    if (dapOn) {
        status += " | DAP :" + std::to_string(dapPort);
    }

    int execLineForActiveFile = 0;
    if (activeDebugExecutionLine_ > 0u) {
        if (activeScriptPath_.empty() || activeDebugSourcePath_.empty() ||
            activeScriptPath_.generic_string() == activeDebugSourcePath_ ||
            activeDebugSourcePath_.find(activeScriptPath_.filename().string()) != std::string::npos) {
            execLineForActiveFile = static_cast<int>(activeDebugExecutionLine_);
        }
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetDebuggerState",
        {aero::UnifiedValue{isPaused},
         aero::UnifiedValue{dapOn},
         aero::UnifiedValue{static_cast<std::int64_t>(dapPort)},
         aero::UnifiedValue{aero::StringValue{std::string_view{status}}},
         aero::UnifiedValue{static_cast<std::int64_t>(execLineForActiveFile)}});

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDebugCallStack");
    for (const auto& f : lastDebugCallStack_) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddDebugFrame",
            {aero::UnifiedValue{static_cast<std::int64_t>(f.frameId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{f.functionName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{f.sourcePath}}},
             aero::UnifiedValue{static_cast<std::int64_t>(f.line1Based)}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitDebugCallStack");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDebugLocals");
    for (const auto& loc : lastDebugLocals_) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddDebugLocal",
            {aero::UnifiedValue{aero::StringValue{std::string_view{loc.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{loc.typeName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{loc.valueText}}},
             aero::UnifiedValue{loc.isArgument}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitDebugLocals");

    if (!lastWatchExpression_.empty()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetDebugWatchResult",
            {aero::UnifiedValue{aero::StringValue{std::string_view{lastWatchExpression_}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{lastWatchResult_}}},
             aero::UnifiedValue{debuggerWatchError_}});
    }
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

void StudioWorkbenchSession::ScanAndLoadEditorPlugins() {
    const auto pluginSources = GatherPluginSources();
    if (pluginSources.empty()) {
        pluginRegistry_.Clear();
        SyncPluginsToUi();
        return;
    }
    std::vector<std::string> diags;
    if (!pluginRegistry_.CompileAndLoadPlugins(pluginSources, &diags)) {
        for (const auto& d : diags) {
            AppendConsoleLog(ConsoleSeverity::Warn, "PluginScan", d);
        }
    } else if (!pluginRegistry_.MenuItems().empty() ||
               !pluginRegistry_.CustomEditors().empty() ||
               !pluginRegistry_.EditorPanes().empty()) {
        AppendConsoleLog(ConsoleSeverity::Info, "Plugins",
            "Loaded editor plugins: " +
            std::to_string(pluginRegistry_.MenuItems().size()) + " MenuItem(s), " +
            std::to_string(pluginRegistry_.CustomEditors().size()) + " CustomEditor(s), " +
            std::to_string(pluginRegistry_.EditorPanes().size()) + " EditorPane(s)");
    }
    SyncPluginsToUi();
}

void StudioWorkbenchSession::SyncPluginsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearPluginMenus");
    for (const auto& mi : pluginRegistry_.MenuItems()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddPluginMenu",
            {aero::UnifiedValue{aero::StringValue{std::string_view{mi.menuPath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{mi.shortcut}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitPluginMenus");
}

void StudioWorkbenchSession::SyncSequencerPlayerMirror() {
    sequencer_.SetClip(&sequencerEditor_.Clip());
    if (sequencerEditor_.IsPlaying()) {
        sequencer_.Play();
    } else {
        sequencer_.Pause();
    }
    sequencer_.Seek(sequencerEditor_.CurrentTime(), nullptr, nullptr);
}

bool StudioWorkbenchSession::TryAutoKeyPropertyCommit(
    std::uint64_t entityId,
    std::string_view propPath,
    float floatVal) {
    if (!sequencerEditor_.IsAutoKeyEnabled() || entityId == 0u || propPath.empty()) {
        return false;
    }
    const bool added = sequencerEditor_.OnPropertyMutated(entityId, propPath, floatVal);
    if (added) {
        transactionBus_.BreakCoalesceChain();
        SyncSequencerPlayerMirror();
        SyncSequencerToUi();
    }
    return added;
}

void StudioWorkbenchSession::SyncVisualGraphToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const VisualGraphDomain dom = graphEditor_.Domain();
    const int domIdx = static_cast<int>(dom);
    const char* domLabel = (dom == VisualGraphDomain::BehaviorTree)
        ? "BT"
        : (dom == VisualGraphDomain::ShaderGraph ? "Shader" : "FSM");
    const bool showShaderPreview = (dom == VisualGraphDomain::ShaderGraph);

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetGraphDomain",
        {aero::UnifiedValue{static_cast<std::int64_t>(domIdx)},
         aero::UnifiedValue{aero::StringValue{std::string_view{domLabel}}},
         aero::UnifiedValue{showShaderPreview}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearStateGraph");

    const auto viewNodes = graphEditor_.BuildViewNodes();
    const auto viewLinks = graphEditor_.BuildViewLinks();

    std::unordered_map<std::string, const VisualGraphViewNode*> nodeMap;
    nodeMap.reserve(viewNodes.size());
    for (const auto& vn : viewNodes) {
        nodeMap[vn.id] = &vn;
    }

    auto joinPins = [](const std::vector<std::string>& pins) -> std::string {
        std::string out;
        for (std::size_t i = 0u; i < pins.size(); ++i) {
            if (i > 0u) out.push_back(',');
            out += pins[i];
        }
        return out;
    };

    for (const auto& vn : viewNodes) {
        const char* accentHex = "#FF1D4ED8";
        if (vn.isActiveRuntime) {
            accentHex = "#FF22C55E"; // Bright live PIE active state/node highlight
        } else if (vn.isInitial) {
            accentHex = "#FF0284C7";
        } else if (dom == VisualGraphDomain::BehaviorTree) {
            if (vn.category == "Selector") accentHex = "#FF6366F1";
            else if (vn.category == "Sequence") accentHex = "#FF0EA5E9";
            else if (vn.category == "Condition") accentHex = "#FFD97706";
            else accentHex = "#FF0F766E";
        } else if (dom == VisualGraphDomain::ShaderGraph) {
            if (vn.category == "Output") accentHex = "#FFEA580C";
            else if (vn.category == "Math") accentHex = "#FF7C3AED";
            else if (vn.category == "Constant") accentHex = "#FF0D9488";
            else accentHex = "#FF2563EB";
        }

        const std::string insCsv = joinPins(vn.inputs);
        const std::string outsCsv = joinPins(vn.outputs);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddVisualGraphNode",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vn.id}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vn.title}}},
             aero::UnifiedValue{aero::FloatValue{vn.x}},
             aero::UnifiedValue{aero::FloatValue{vn.y}},
             aero::UnifiedValue{aero::StringValue{std::string_view{insCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{outsCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{accentHex}}},
             aero::UnifiedValue{vn.isActiveRuntime}});
    }

    for (const auto& vl : viewLinks) {
        int fromPinIdx = 0;
        int toPinIdx = 0;
        if (const auto it = nodeMap.find(vl.fromNodeId); it != nodeMap.end()) {
            const auto& outs = it->second->outputs;
            for (std::size_t i = 0u; i < outs.size(); ++i) {
                if (outs[i] == vl.fromPin) {
                    fromPinIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        if (const auto it = nodeMap.find(vl.toNodeId); it != nodeMap.end()) {
            const auto& ins = it->second->inputs;
            for (std::size_t i = 0u; i < ins.size(); ++i) {
                if (ins[i] == vl.toPin) {
                    toPinIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        const char* wireHex = vl.isHotRuntime ? "#FFFACC15" : "#FF38BDF8";
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddVisualGraphLink",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vl.fromNodeId}}},
             aero::UnifiedValue{static_cast<std::int64_t>(fromPinIdx)},
             aero::UnifiedValue{aero::StringValue{std::string_view{vl.toNodeId}}},
             aero::UnifiedValue{static_cast<std::int64_t>(toPinIdx)},
             aero::UnifiedValue{aero::StringValue{std::string_view{wireHex}}},
             aero::UnifiedValue{vl.isHotRuntime}});
    }

    if (showShaderPreview) {
        RenderShaderPreviewAndPublishTexture();
    }
}

void StudioWorkbenchSession::RenderShaderPreviewAndPublishTexture() {
    if (graphEditor_.Domain() != VisualGraphDomain::ShaderGraph) return;
    if (shaderPreviewRhi_.Width() == 0u || shaderPreviewRhi_.Height() == 0u) return;

    std::string err;
    const float elapsedSec = static_cast<float>(frameCounter_) * (1.0f / 60.0f);
    if (graphEditor_.RenderShaderPreview(shaderPreviewRhi_, elapsedSec, 25.0f, &err)) {
        const bool zeroCopy = shaderPreviewRhi_.HasZeroCopyGlTexture();
        appHost_.RegisterExternalViewportTexture(
            "viewport://shader_preview",
            shaderPreviewRhi_.GlColorTextureId(),
            shaderPreviewRhi_.Width(),
            shaderPreviewRhi_.Height(),
            zeroCopy,
            zeroCopy ? std::vector<std::uint8_t>{} : shaderPreviewRhi_.ColorPixels());
    }
}

void StudioWorkbenchSession::UpdateVisualGraphLivePieHighlight() {
    if (!pie_->IsInPlaySession() || !pie_->ActivePlayWorld()) return;
    if (graphEditor_.Domain() == VisualGraphDomain::ShaderGraph) return;

    (void)graphEditor_.UpdateLivePieHighlight(*pie_->ActivePlayWorld(), selectedEntityId_);
    if (graphEditor_.ActiveRuntimeNodeIds() != lastGraphRuntimeNodes_) {
        lastGraphRuntimeNodes_ = graphEditor_.ActiveRuntimeNodeIds();
        SyncVisualGraphToUi();
    }
}

void StudioWorkbenchSession::RefreshXamlVisualBounds() {
    if (xamlController_.Dom().ElementCount() == 0u) return;

    aero::VisualNodeId previewRoot{};
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        xamlCanvasHostNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlLiveCanvasHost");
    }
    if (xamlCanvasHostNodeId_.IsValid() && appHost_.World().IsAlive(xamlCanvasHostNodeId_)) {
        if (const auto* hostNode = appHost_.World().GetNode(xamlCanvasHostNodeId_)) {
            for (const auto cid : hostNode->children) {
                if (cid.IsValid() && appHost_.World().IsAlive(cid)) {
                    previewRoot = cid;
                    break;
                }
            }
        }
    }

    bool usedLiveBounds = false;
    if (previewRoot.IsValid()) {
        const std::size_t synced = xamlController_.SyncVisualBoundsFromAppHost(appHost_, previewRoot);
        if (synced > 0u) {
            for (const auto& b : xamlController_.ElementBounds()) {
                if (b.width > 1.0f && b.height > 1.0f) {
                    usedLiveBounds = true;
                    break;
                }
            }
        }
    }
    if (!usedLiveBounds) {
        float fallbackW = 420.0f;
        float fallbackH = 360.0f;
        if (xamlCanvasHostNodeId_.IsValid() && appHost_.World().IsAlive(xamlCanvasHostNodeId_)) {
            const float hw = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
            const float hh = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
            if (hw > 40.0f) fallbackW = hw;
            if (hh > 40.0f) fallbackH = hh;
        }
        (void)xamlController_.ComputeFallbackVisualBounds(fallbackW, fallbackH);
    }
}

void StudioWorkbenchSession::SyncXamlDesignerToUi(bool pushSourceBuffer) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    const std::string& src = xamlController_.SourceText();
    if (pushSourceBuffer) {
        lastSyncedXamlSource_ = src;
        xamlBoundsDirty_ = true;
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{src}}}});
        }
    }

    RefreshXamlVisualBounds();

    if (!rootObj.valid()) return;
    const auto adorner = xamlController_.GetSelectionAdorner();
    if (adorner.has_value()) {
        int line1 = 1;
        if (const auto* el = xamlController_.Dom().GetElement(adorner->elementId)) {
            line1 = std::max(1, el->openTagSpan.startLine);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionAdorner",
            {aero::UnifiedValue{static_cast<std::int64_t>(adorner->elementId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{adorner->tagName}}},
             aero::UnifiedValue{static_cast<std::int64_t>(line1)},
             aero::UnifiedValue{aero::FloatValue{adorner->x}},
             aero::UnifiedValue{aero::FloatValue{adorner->y}},
             aero::UnifiedValue{aero::FloatValue{adorner->w}},
             aero::UnifiedValue{aero::FloatValue{adorner->h}},
             aero::UnifiedValue{true}});
    } else {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionAdorner",
            {aero::UnifiedValue{static_cast<std::int64_t>(-1)},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{false}});
    }
}

bool StudioWorkbenchSession::InsertXamlPaletteControl(std::string_view controlKind) {
    const auto& dom = xamlController_.Dom();
    if (dom.ElementCount() == 0u) return false;

    auto isMultiChildPanel = [](std::string_view tag) noexcept {
        return tag == "StackPanel" || tag == "Grid" || tag == "Canvas" ||
               tag == "DockPanel" || tag == "WrapPanel";
    };
    auto isContainerTag = [&](std::string_view tag) noexcept {
        return isMultiChildPanel(tag) || tag == "Border" || tag == "Window" ||
               tag == "UserControl" || tag == "ScrollViewer";
    };

    std::int32_t parentId = -1;
    const std::int32_t selId = xamlController_.SelectedElementId();
    if (const auto* selEl = dom.GetElement(selId)) {
        const std::string_view tag = selEl->localName.empty() ? std::string_view(selEl->rawName) : std::string_view(selEl->localName);
        if (isMultiChildPanel(tag) && !selEl->isSelfClosing) {
            parentId = selId;
        }
    }
    if (parentId < 0) {
        for (const auto& el : dom.Elements()) {
            const std::string_view tag = el.localName.empty() ? std::string_view(el.rawName) : std::string_view(el.localName);
            if (isMultiChildPanel(tag) && !el.isSelfClosing) {
                parentId = el.id;
                break;
            }
        }
    }
    if (parentId < 0) {
        if (const auto* selEl = dom.GetElement(selId)) {
            const std::string_view tag = selEl->localName.empty() ? std::string_view(selEl->rawName) : std::string_view(selEl->localName);
            if (isContainerTag(tag) && !selEl->isSelfClosing) {
                parentId = selId;
            }
        }
    }
    if (parentId < 0) {
        parentId = dom.RootElementId();
    }
    if (parentId < 0) return false;

    if (!xamlController_.InsertPaletteControl(parentId, controlKind)) {
        return false;
    }
    transactionBus_.BreakCoalesceChain();
    // Auto-select the newly inserted child element
    if (const auto* pEl = xamlController_.Dom().GetElement(parentId); pEl && !pEl->children.empty()) {
        xamlController_.SelectElement(pEl->children.back());
    }
    SyncXamlDesignerToUi(true);
    SyncGameViewportHudToUi();
    SyncStatusBarToUi();
    AppendConsoleLog(ConsoleSeverity::Info, "XAML", "Inserted palette control <" + std::string(controlKind) + ">");
    return true;
}

void StudioWorkbenchSession::SyncSequencerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& clip = sequencerEditor_.Clip();
    std::size_t keyCount = 0;
    for (const auto& tr : clip.floatTracks) {
        keyCount += tr.keys.size();
    }
    char buf[220]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "Clip: %s | t=%.2fs / %.2fs | %s | AutoKey=%s | Tracks=%zu | Keys=%zu | Events=%zu",
        clip.Name().c_str(),
        sequencerEditor_.CurrentTime(),
        clip.Duration(),
        sequencerEditor_.IsPlaying() ? "PLAYING" : "PAUSED",
        sequencerEditor_.IsAutoKeyEnabled() ? "ON" : "OFF",
        clip.floatTracks.size(),
        keyCount,
        clip.eventKeys.size());
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSequencerState",
        {aero::UnifiedValue{aero::FloatValue{static_cast<float>(sequencerEditor_.CurrentTime())}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(clip.Duration())}},
         aero::UnifiedValue{sequencerEditor_.IsPlaying()},
         aero::UnifiedValue{aero::StringValue{std::string_view{buf}}}});

    // Push Dope Sheet & Bezier Curve Canvas data (track 0 sampled curve + diamond keys + event ticks + Auto-Key state)
    std::string trackLabel = "No Track";
    if (!clip.floatTracks.empty()) {
        trackLabel = "#" + std::to_string(clip.floatTracks[0].targetEntityId) + " " + clip.floatTracks[0].componentPropPath;
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostBeginSequencerCurve",
        {aero::UnifiedValue{aero::StringValue{std::string_view{trackLabel}}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(clip.Duration())}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(sequencerEditor_.CurrentTime())}},
         aero::UnifiedValue{sequencerEditor_.IsAutoKeyEnabled()}});

    if (!clip.floatTracks.empty()) {
        std::vector<double> sampleTimes;
        std::vector<float> sampleValues;
        if (sequencerEditor_.SampleTrackCurvePoints(0u, 48u, sampleTimes, sampleValues)) {
            const std::size_t n = std::min(sampleTimes.size(), sampleValues.size());
            for (std::size_t i = 0u; i < n; ++i) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddSequencerCurveSample",
                    {aero::UnifiedValue{aero::FloatValue{static_cast<float>(sampleTimes[i])}},
                     aero::UnifiedValue{aero::FloatValue{sampleValues[i]}}});
            }
        }
        for (const auto& k : clip.floatTracks[0].keys) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddSequencerKeyMarker",
                {aero::UnifiedValue{aero::FloatValue{static_cast<float>(k.time)}},
                 aero::UnifiedValue{aero::FloatValue{k.value}},
                 aero::UnifiedValue{static_cast<std::int64_t>(k.mode)}});
        }
    }
    for (const auto& ev : clip.eventKeys) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddSequencerEventMarker",
            {aero::UnifiedValue{aero::FloatValue{static_cast<float>(ev.time)}},
             aero::UnifiedValue{aero::StringValue{std::string_view{ev.methodName}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitSequencerCurve");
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
    const std::string shadeStr = ShadingModeLabel(shadingMode_);
    const std::string vpBadge = projStr + " | " + shadeStr + " | " + modeStr + " | " + gizmoStr + snapStr + spaceStr + " | " + rhiStr;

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
    const std::uint64_t stopsBeforeTick = debuggerStopCount_;
    pie_->TickFrame(static_cast<double>(dtSeconds));
    if (debuggerStopCount_ != stopsBeforeTick) {
        SyncDebuggerToUi();
        SyncStatusBarToUi();
    }
    DrainRuntimeDiagnosticsToConsole();
    UpdateVisualGraphLivePieHighlight();
    sequencerEditor_.Advance(static_cast<double>(dtSeconds), pie_->IsInPlaySession() ? nullptr : &activeScene_, pie_->ActivePlayWorld());
    SyncSequencerPlayerMirror();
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
    bool xamlResynced = false;
    if (xamlBoundsDirty_) {
        xamlBoundsDirty_ = false;
        SyncXamlDesignerToUi(false);
        xamlResynced = true;
    }
    if (uiActed || resized || xamlResynced) {
        if (uiActed || resized) {
            RenderSceneViewportAndPublishTexture();
            RenderGameViewportAndPublishTexture();
        }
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
    if (sequencerEditor_.IsPlaying()) {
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
        UpdateVisualGraphLivePieHighlight();
        sequencerEditor_.Advance(
            static_cast<double>(dt),
            pie_->IsInPlaySession() ? nullptr : &activeScene_,
            pie_->ActivePlayWorld());
        SyncSequencerPlayerMirror();
        if (sequencerEditor_.IsPlaying()) {
            SyncSequencerToUi();
        }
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
