#include "aero_studio/bindings/StudioWorkbenchSession.hpp"

#include <chrono>
#include <cmath>
#include <fstream>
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

} // namespace

StudioWorkbenchSession::StudioWorkbenchSession(const WorkbenchConfig& config)
    : config_(config),
      appHost_(BuildHostConfig(config)),
      pie_(std::make_unique<PieSessionController>(activeScene_, transactionBus_, assetDb_)),
      xamlDesigner_(transactionBus_),
      profiler_(600u),
      tearOff_(config.stdlibDllPath, config.studioRootDir / ".aerocache", config.headless),
      packager_(assetDb_) {
    realscript::game::GameApi stubApi;
    aero_engine::RegisterEngineScriptBindings(stubApi);
    langBridge_.InjectEngineAmbientStubs(stubApi);
}

StudioWorkbenchSession::~StudioWorkbenchSession() {
    appHost_.UnregisterExternalViewportTexture("viewport://scene_main");
    viewportRhi_.Shutdown();
    appHost_.Shutdown();
}

bool StudioWorkbenchSession::InitializeUI(std::string* outError) {
    if (!appHost_.InitializeRuntime()) {
        if (outError) *outError = "AeroAppHost runtime init failed: " + appHost_.LastError();
        return false;
    }

    const bool wantGlFbo = !config_.headless && !config_.preferSoftwareRasterizer;
    viewportRhi_.Initialize(config_.sceneViewportWidth, config_.sceneViewportHeight, wantGlFbo);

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
    input.xamlPath = xamlPath.generic_string();
    input.xamlContent = ReadFileUtf8(xamlPath);
    input.scriptSources.push_back(aero::SourceFile{rsPath.generic_string(), ReadFileUtf8(rsPath)});

    if (!appHost_.CompileAndLoad(input, outError)) {
        return false;
    }

    RenderSceneViewportAndPublishTexture();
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
    if (!assetDb_.OpenProjectRoot(projectDir, outError)) {
        return false;
    }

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
    }

    // Compile all .agraph + .rs scripts
    const auto allSources = GatherProjectScriptsAndGraphs();
    if (!allSources.empty()) {
        lastReloadStats_ = pie_->CompileOrHotReloadScripts(allSources);
    }

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();

    // Populate CodeWorkbench with first .rs script + LanguageService diagnostics
    const auto scripts = assetDb_.AssetsOfKind(AssetKind::RealScript);
    if (!scripts.empty()) {
        activeScriptPath_ = scripts.front().absolutePath;
        const std::string code = ReadFileUtf8(activeScriptPath_);
        const auto diags = langBridge_.OpenOrUpdateDocument(activeScriptPath_.generic_string(), code);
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
        }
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
                     aero::UnifiedValue{static_cast<double>(st.x)},
                     aero::UnifiedValue{static_cast<double>(st.y)}});
            }
            for (const auto& tr : gd.transitions) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddStateGraphLink",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{tr.fromStateId}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{tr.toStateId}}}});
            }
        }
    }

    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncStatusBarToUi();
    RenderSceneViewportAndPublishTexture();
    appHost_.StepFrame(0.016f, true);
    return true;
}

void StudioWorkbenchSession::SelectEntity(std::uint64_t entityId) {
    selectedEntityId_ = entityId;
    SyncOutlinerToUi();
    SyncInspectorToUi();
    RenderSceneViewportAndPublishTexture();
}

bool StudioWorkbenchSession::SaveAndHotReloadActiveScript(
    const std::string& newCode,
    ScriptReloadStats* outStats) {
    if (!activeScriptPath_.empty()) {
        (void)WriteFileUtf8(activeScriptPath_, newCode);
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

    if (rootObj.valid()) {
        std::string msg = lastReloadStats_.succeeded
            ? ("[HotReload OK] " + std::to_string(lastReloadStats_.updatedInstances) +
               " instances migrated in " + std::to_string(static_cast<int>(lastReloadStats_.compileAndReloadMs)) + " ms")
            : ("[HotReload Failed] " + (lastReloadStats_.diagnostics.empty() ? std::string("compile error") : lastReloadStats_.diagnostics.front()));
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetConsoleText",
            {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
    }
    SyncInspectorToUi();
    SyncStatusBarToUi();
    return lastReloadStats_.succeeded;
}

bool StudioWorkbenchSession::ExecuteCommand(std::string_view cmd) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (cmd == "play") {
        std::string err;
        const bool ok = pie_->StartPlay(&err);
        SyncStatusBarToUi();
        return ok;
    }
    if (cmd == "pause") {
        pie_->PausePlay();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "step") {
        pie_->StepSinglePlayFrame(1.0 / 60.0);
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "stop") {
        pie_->StopPlay(false);
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "stop_keep") {
        pie_->StopPlay(true);
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "undo") {
        const bool ok = transactionBus_.Undo();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return ok;
    }
    if (cmd == "redo") {
        const bool ok = transactionBus_.Redo();
        SyncOutlinerToUi();
        SyncInspectorToUi();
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
    if (cmd == "save_hotreload" && rootObj.valid()) {
        std::string code;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", code);
        return SaveAndHotReloadActiveScript(code, nullptr);
    }
    if (cmd == "viewport_pick" && rootObj.valid()) {
        aero::UnifiedValue nxVal{}, nyVal{};
        float nx = 0.5f, ny = 0.5f;
        if (appHost_.ReadScriptMember(rootObj, "LastViewportClickX", nxVal)) {
            double d = 0.5;
            if (!nxVal.tryGetFloat(nx) && nxVal.tryGetDouble(d)) nx = static_cast<float>(d);
        }
        if (appHost_.ReadScriptMember(rootObj, "LastViewportClickY", nyVal)) {
            double d = 0.5;
            if (!nyVal.tryGetFloat(ny) && nyVal.tryGetDouble(d)) ny = static_cast<float>(d);
        }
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
    if (cmd == "commit_prop" && rootObj.valid() && selectedEntityId_ != 0) {
        aero::UnifiedValue fVal{};
        std::string propPath;
        float fv = 0.0f;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingPropPath", propPath);
        if (appHost_.ReadScriptMember(rootObj, "PendingFloatVal", fVal)) {
            double d = 0.0;
            if (!fVal.tryGetFloat(fv) && fVal.tryGetDouble(d)) fv = static_cast<float>(d);
        }
        if (!propPath.empty()) {
            const bool ok = pie_->ModifyPropertyInActiveDomain(
                selectedEntityId_,
                0u,
                propPath,
                aero_engine::ScenePropertyValue(static_cast<double>(fv)),
                "ui_inspector_" + propPath);
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            return ok;
        }
    }
    return false;
}

void StudioWorkbenchSession::ProcessPendingUiMailbox() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    aero::UnifiedValue seqVal{};
    std::int64_t seq = 0;
    if (!appHost_.ReadScriptMember(rootObj, "CommandSeq", seqVal) || !seqVal.tryGetInt64(seq)) {
        return;
    }
    if (seq == lastHandledCommandSeq_) return;
    lastHandledCommandSeq_ = seq;

    std::string cmd;
    if (ReadHostStringMember(appHost_, rootObj, "PendingCommand", cmd) && !cmd.empty()) {
        (void)ExecuteCommand(cmd);
    }
}

void StudioWorkbenchSession::RenderSceneViewportAndPublishTexture() {
    aero_engine::WorldRenderOptions opts{};
    opts.selectedEntityId = selectedEntityId_;
    opts.assetRootDir = assetDb_.ProjectRoot();
    opts.drawWorldGrid = true;
    opts.drawSelectionOutline = true;

    const auto entities = pie_->CurrentViewportEntities();
    worldRenderer_.RenderFlattenedScene(viewportRhi_, entities, camera_, opts);

    // Zero-copy OpenGL FBO handle when active; CPU RGBA fallback when headless/software!
    const bool flipY = viewportRhi_.HasZeroCopyGlTexture();
    appHost_.RegisterExternalViewportTexture(
        "viewport://scene_main",
        viewportRhi_.GlColorTextureId(),
        viewportRhi_.Width(),
        viewportRhi_.Height(),
        flipY,
        viewportRhi_.ColorPixels());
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
            rootObj, "HostAddOutlinerEntity",
            {aero::UnifiedValue{static_cast<std::int64_t>(e.id)},
             aero::UnifiedValue{aero::StringValue{std::string_view{label}}},
             aero::UnifiedValue{e.id == selectedEntityId_}});
    }
}

void StudioWorkbenchSession::SyncInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || selectedEntityId_ == 0) return;

    const auto entities = pie_->CurrentViewportEntities();
    const aero_engine::FlattenedEntity* sel = nullptr;
    for (const auto& fe : entities) {
        if (fe.documentEntityId == selectedEntityId_ || fe.resolved.id == selectedEntityId_) {
            sel = &fe;
            break;
        }
    }
    if (!sel) return;

    const auto& tr = sel->resolved.localTransform;
    const bool ovX = sel->overriddenPaths.count("Transform/Position.X") > 0;
    const bool ovY = sel->overriddenPaths.count("Transform/Position.Y") > 0;
    const bool ovZ = sel->overriddenPaths.count("Transform/Position.Z") > 0;

    std::string scriptPath;
    std::string scriptLabel;
    float scriptFloat = 0.0f;
    bool scriptOv = false;

    if (!sel->resolved.scripts.empty()) {
        const auto& sc = sel->resolved.scripts.front();
        // Inspect live schema via RealScript-GamePack InspectorTypeSchema!
        if (auto schema = pie_->GetInspectorSchema(sc.canonicalTypeName)) {
            for (const auto& f : schema->fields) {
                if (f.hiddenInInspector) continue;
                if (f.type == realscript::semantic::PrimitiveType::Float ||
                    f.type == realscript::semantic::PrimitiveType::Double ||
                    f.type == realscript::semantic::PrimitiveType::Int) {
                    scriptPath = sc.canonicalTypeName + "/" + f.name;
                    scriptLabel = f.name;
                    scriptOv = sel->overriddenPaths.count(scriptPath) > 0;

                    aero_engine::ScenePropertyValue liveVal{};
                    if (pie_->IsInPlaySession() && pie_->ActivePlayWorld() &&
                        pie_->ActivePlayWorld()->ReadLiveScriptProperty(selectedEntityId_, sc.canonicalTypeName, f.name, liveVal)) {
                        if (const auto* d = std::get_if<double>(&liveVal.data)) scriptFloat = static_cast<float>(*d);
                        else if (const auto* iv = std::get_if<std::int64_t>(&liveVal.data)) scriptFloat = static_cast<float>(*iv);
                    } else if (const auto it = sc.properties.find(f.name); it != sc.properties.end()) {
                        if (const auto* d = std::get_if<double>(&it->second.data)) scriptFloat = static_cast<float>(*d);
                        else if (const auto* iv = std::get_if<std::int64_t>(&it->second.data)) scriptFloat = static_cast<float>(*iv);
                    }
                    break;
                }
            }
        }
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorFloatItems",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Transform/Position.X"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{"Position X"}}},
         aero::UnifiedValue{static_cast<double>(tr.position.x)},
         aero::UnifiedValue{ovX},
         aero::UnifiedValue{aero::StringValue{std::string_view{"Transform/Position.Y"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{"Position Y"}}},
         aero::UnifiedValue{static_cast<double>(tr.position.y)},
         aero::UnifiedValue{ovY},
         aero::UnifiedValue{aero::StringValue{std::string_view{"Transform/Position.Z"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{"Position Z"}}},
         aero::UnifiedValue{static_cast<double>(tr.position.z)},
         aero::UnifiedValue{ovZ},
         aero::UnifiedValue{aero::StringValue{std::string_view{scriptPath}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{scriptLabel}}},
         aero::UnifiedValue{static_cast<double>(scriptFloat)},
         aero::UnifiedValue{scriptOv}});
}

void StudioWorkbenchSession::SyncStatusBarToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string modeStr = "EDIT MODE";
    if (pie_->Mode() == EditorSessionMode::Playing) modeStr = "PLAYING (ISOLATED HEAP)";
    else if (pie_->Mode() == EditorSessionMode::Paused) modeStr = "PAUSED";

    const std::string projStr = (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D)
        ? "2D Orthographic"
        : "3D Perspective";
    const std::string rhiStr = viewportRhi_.HasZeroCopyGlTexture() ? "GL 3.3 FBO Zero-Copy" : "Software RHI";
    const std::string vpBadge = projStr + " | " + modeStr + " | " + rhiStr;

    const std::string status =
        "Scene: " + activeScene_.SceneName() +
        " | Entities: " + std::to_string(activeScene_.Entities().size()) +
        " | Undo: " + std::to_string(transactionBus_.UndoCount()) +
        " | Assets: " + std::to_string(assetDb_.AllAssets().size());

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetStatusAndMode",
        {aero::UnifiedValue{aero::StringValue{std::string_view{status}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{modeStr}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{vpBadge}}}});
}

void StudioWorkbenchSession::StepFrame(float dtSeconds) {
    ++frameCounter_;
    const auto t0 = std::chrono::steady_clock::now();
    ProcessPendingUiMailbox();
    pie_->TickFrame(static_cast<double>(dtSeconds));
    sequencer_.Advance(static_cast<double>(dtSeconds), pie_->IsInPlaySession() ? nullptr : &activeScene_, pie_->ActivePlayWorld());
    const auto t1 = std::chrono::steady_clock::now();

    RenderSceneViewportAndPublishTexture();
    const auto t2 = std::chrono::steady_clock::now();

    appHost_.StepFrame(dtSeconds, true);
    tearOff_.StepAllTearOffWindows(dtSeconds);
    const auto t3 = std::chrono::steady_clock::now();

    FrameProfileSample prof{};
    prof.frameNumber = frameCounter_;
    prof.cpuSimMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    prof.cpuWorldRenderMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    prof.cpuUiRenderMs = std::chrono::duration<double, std::milli>(t3 - t2).count();
    prof.rhiDrawCalls = viewportRhi_.DrawCallCount();
    prof.rhiTriangles = viewportRhi_.TriangleCount();
    profiler_.RecordFrameProfile(prof);
}

std::uint64_t StudioWorkbenchSession::RunDesktopLoop(std::uint64_t maxFrames) {
    appHost_.SetSimTickCallback([this](float dt, aero::AeroAppHost&) {
        ProcessPendingUiMailbox();
        pie_->TickFrame(static_cast<double>(dt));
        RenderSceneViewportAndPublishTexture();
    });
    return appHost_.RunWindowedLoop(maxFrames);
}

} // namespace aero_studio
