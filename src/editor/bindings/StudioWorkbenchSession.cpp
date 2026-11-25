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
    sceneViewportNodeId_ = aero::VisualNodeId{};
    appHost_.UnregisterExternalViewportTexture("viewport://scene_main");
    viewportRhi_.Shutdown();
    cursorManager_.Detach();
    appHost_.Shutdown();
}

bool StudioWorkbenchSession::InitializeUI(std::string* outError) {
    sceneViewportNodeId_ = aero::VisualNodeId{};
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

    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        aero::UnifiedValue vpObjVal{};
        if (appHost_.ReadScriptMember(rootObj, "SceneViewport", vpObjVal)) {
            if (const auto* vpRef = std::get_if<aero::ObjectRef>(&vpObjVal); vpRef && vpRef->valid()) {
                aero::UnifiedValue vpHandleVal{};
                aero::NativeHandle vpNh{};
                if (appHost_.ReadScriptMember(*vpRef, "__nativeHandle", vpHandleVal) &&
                    vpHandleVal.tryGetNativeHandle(vpNh)) {
                    sceneViewportNodeId_ = appHost_.World().ResolveHandle(vpNh);
                }
            }
        }
    }

    activeSequencerClip_ = aero_engine::SequencerClip{};
    activeSequencerClip_.SetName("MainTimeline");
    activeSequencerClip_.SetDuration(2.0);
    activeSequencerClip_.SetLooping(true);
    sequencer_.SetClip(&activeSequencerClip_);

    if (!config_.initialLanguage.empty() && config_.initialLanguage != "en") {
        (void)SetLanguage(config_.initialLanguage);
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

    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncAssetBrowserToUi();
    SyncProfilerToUi();
    SyncSequencerToUi();
    SyncGizmoToolbarToUi();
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

bool StudioWorkbenchSession::SaveActiveScene(std::string* outError) {
    if (activeScenePath_.empty()) {
        if (outError) *outError = "No active scene path";
        return false;
    }
    const bool ok = activeScene_.SaveToFile(activeScenePath_, outError);
    if (ok) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            const std::string msg = "[Saved] " + activeScenePath_.filename().string();
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetConsoleText",
                {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
        SyncStatusBarToUi();
    }
    return ok;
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
    constexpr int kModAlt = 4;
    const bool shiftHeld = (modifiers & kModShift) != 0;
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
                const auto entities = pie_->CurrentViewportEntities();
                for (const auto& fe : entities) {
                    const std::uint64_t docId = fe.documentEntityId != 0 ? fe.documentEntityId : fe.resolved.id;
                    if (docId == selectedEntityId_) {
                        gizmoStartTransform_ = fe.resolved.localTransform;
                        break;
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
            SelectEntity(picked);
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

bool StudioWorkbenchSession::ExecuteCommand(std::string_view cmd) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (cmd == "play") {
        std::string err;
        const bool ok = pie_->StartPlay(&err);
        if (ok && pie_->ActivePlayWorld()) {
            profiler_.ClearSnapshots();
            currentRewindSnapshotIndex_ = 0u;
            std::string snapErr;
            if (!profiler_.CaptureWorldSnapshot(*pie_->ActivePlayWorld(), frameCounter_, 0.0, &snapErr)) {
                std::fprintf(stderr, "[StudioProfiler] %s\n", snapErr.c_str());
            } else if (profiler_.SnapshotCount() > 0u) {
                currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
            }
            SyncProfilerToUi();
        }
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
    if (cmd == "toggle_play") {
        if (pie_->IsInPlaySession()) {
            return ExecuteCommand("stop");
        }
        return ExecuteCommand("play");
    }
    if (cmd == "gizmo_translate") {
        SetGizmoMode(aero_engine::TransformGizmoMode::Translate);
        return true;
    }
    if (cmd == "gizmo_rotate") {
        SetGizmoMode(aero_engine::TransformGizmoMode::Rotate);
        return true;
    }
    if (cmd == "gizmo_scale") {
        SetGizmoMode(aero_engine::TransformGizmoMode::Scale);
        return true;
    }
    if (cmd == "gizmo_toggle_snap") {
        SetGizmoSnapEnabled(!gizmoSnapEnabled_);
        return true;
    }
    if (cmd == "focus_selected") {
        FocusCameraOnSelected();
        return true;
    }
    if (cmd == "cam_fly_fwd") { camera_.FlyMove(0.8f, 0.0f, 0.0f); return true; }
    if (cmd == "cam_fly_back") { camera_.FlyMove(-0.8f, 0.0f, 0.0f); return true; }
    if (cmd == "cam_fly_left") { camera_.FlyMove(0.0f, -0.8f, 0.0f); return true; }
    if (cmd == "cam_fly_right") { camera_.FlyMove(0.0f, 0.8f, 0.0f); return true; }
    if (cmd == "cam_fly_up") { camera_.FlyMove(0.0f, 0.0f, 0.8f); return true; }
    if (cmd == "cam_fly_down") { camera_.FlyMove(0.0f, 0.0f, -0.8f); return true; }

    if (cmd == "create_cube" || cmd == "create_sprite") {
        const bool isSprite = (cmd == "create_sprite");
        aero_engine::EntityRecord tpl{};
        tpl.active = true;
        tpl.localTransform.position = {camera_.target.x, isSprite ? camera_.target.y : 0.5f, camera_.target.z};
        if (isSprite) {
            aero_engine::SpriteRenderer2D sp{};
            sp.color = {0.35f, 0.82f, 0.98f, 1.0f};
            sp.size = {1.0f, 1.0f};
            tpl.sprite2D = sp;
        } else {
            aero_engine::MeshRenderer3D mr{};
            mr.primitive = aero_engine::MeshPrimitiveKind::Cube;
            mr.albedo = {0.36f, 0.68f, 0.96f, 1.0f};
            tpl.mesh3D = mr;
        }
        const std::string baseName = (isSprite ? "Sprite_" : "Cube_") + std::to_string(activeScene_.Entities().size() + 1u);
        auto createCmd = std::make_unique<CreateEntityCommand>(activeScene_, baseName, 0u, tpl);
        auto* rawCmd = createCmd.get();
        if (transactionBus_.Commit(std::move(createCmd))) {
            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = rawCmd->CreatedEntityId();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "duplicate_entity" && selectedEntityId_ != 0) {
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
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "delete_entity" && selectedEntityId_ != 0) {
        auto delCmd = std::make_unique<DeleteEntityCommand>(activeScene_, selectedEntityId_);
        if (transactionBus_.Commit(std::move(delCmd))) {
            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = activeScene_.Entities().empty() ? 0u : activeScene_.Entities().front().id;
            activeGizmoAxis_ = aero_engine::GizmoAxis::None;
            hoveredGizmoAxis_ = aero_engine::GizmoAxis::None;
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "save_scene") {
        return SaveActiveScene(nullptr);
    }
    if (cmd == "save_all") {
        const bool sceneOk = SaveActiveScene(nullptr);
        bool scriptOk = true;
        if (rootObj.valid()) {
            std::string code;
            if (ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", code) && !code.empty()) {
                scriptOk = SaveAndHotReloadActiveScript(code, nullptr);
            }
        }
        return sceneOk && scriptOk;
    }

    if (cmd == "save_hotreload" && rootObj.valid()) {
        std::string code;
        (void)ReadHostStringMember(appHost_, rootObj, "PendingTextPayload", code);
        return SaveAndHotReloadActiveScript(code, nullptr);
    }

    auto readHostFloat = [&](std::string_view member, float fallback) -> float {
        aero::UnifiedValue v{};
        float out = fallback;
        if (appHost_.ReadScriptMember(rootObj, member, v)) {
            double d = fallback;
            if (!v.tryGetFloat(out) && v.tryGetDouble(d)) out = static_cast<float>(d);
        }
        return out;
    };
    auto readHostInt = [&](std::string_view member, int fallback) -> int {
        aero::UnifiedValue v{};
        std::int64_t iv = fallback;
        if (appHost_.ReadScriptMember(rootObj, member, v) && v.tryGetInt64(iv)) {
            return static_cast<int>(iv);
        }
        return fallback;
    };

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
                                } else if (f.type == realscript::semantic::PrimitiveType::Int) {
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
                if (propPath == "Entity/Name" || propPath == "Entity/UniqueName") {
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
        return true;
    }
    if (cmd == "refresh_assets") {
        (void)assetDb_.ScanWorkspace();
        SyncAssetBrowserToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (cmd == "open_asset" && rootObj.valid()) {
        std::string relPath;
        if (!ReadHostStringMember(appHost_, rootObj, "PendingAssetPath", relPath) || relPath.empty()) {
            return false;
        }
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        if (!rec) return false;
        if (rec->kind == AssetKind::RealScript) {
            activeScriptPath_ = rec->absolutePath;
            const std::string code = ReadFileUtf8(activeScriptPath_);
            const auto diags = langBridge_.OpenOrUpdateDocument(activeScriptPath_.generic_string(), code);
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
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}}});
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
                transactionBus_.Clear();
                SyncOutlinerToUi();
                SyncInspectorToUi();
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
            SyncOutlinerToUi();
            SyncInspectorToUi();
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
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "exit_prefab_isolation") {
        if (!assetDb_.IsInPrefabIsolation()) return false;
        if (assetDb_.ExitPrefabIsolation(activeScene_, true, nullptr)) {
            selectedEntityId_ = activeScene_.Entities().empty() ? 0u : activeScene_.Entities().front().id;
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncAssetBrowserToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    }
    if (cmd == "profiler_capture") {
        if (pie_->IsInPlaySession() && pie_->ActivePlayWorld()) {
            std::string snapErr;
            const bool ok = profiler_.CaptureWorldSnapshot(
                *pie_->ActivePlayWorld(),
                frameCounter_,
                static_cast<double>(frameCounter_) / 60.0,
                &snapErr);
            if (!ok) {
                std::fprintf(stderr, "[StudioProfiler] %s\n", snapErr.c_str());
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
    if (cmd == "seq_play") {
        sequencer_.Play();
        SyncSequencerToUi();
        return true;
    }
    if (cmd == "seq_pause") {
        sequencer_.Pause();
        SyncSequencerToUi();
        return true;
    }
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
    if (cmd == "toggle_tearoff_code" && rootObj.valid()) {
        if (!codePaneTornOff_) {
            aero::UnifiedValue bufVal{};
            std::string code;
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                if (const auto* sp = std::get_if<std::string>(&bufVal)) {
                    code = *sp;
                } else if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&bufVal)) {
                    if (auto sv = appHost_.Domains().stringViewAcrossDomains(*sref)) {
                        code.assign(sv->data(), sv->size());
                    }
                }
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
        const std::filesystem::path outDir = assetDb_.ProjectRoot().empty()
            ? (config_.studioRootDir / "build_aot")
            : (assetDb_.ProjectRoot() / "build_aot");
        lastAotReport_ = packager_.CookAndExportNativeAot(activeScene_.Guid(), outDir, "AeroShippableGame");
        UpdateMouseCursor(false);
        if (rootObj.valid()) {
            const std::string msg = lastAotReport_.succeeded
                ? ("[AOT Cook OK] reachable=" + std::to_string(lastAotReport_.reachableAssetCount) +
                   ", prunedAssets=" + std::to_string(lastAotReport_.prunedDeadAssetCount) +
                   ", prunedMIR=" + std::to_string(lastAotReport_.prunedMirFunctions) +
                   " -> " + outDir.generic_string())
                : "[AOT Cook Failed]";
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetConsoleText",
                {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
        }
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

void StudioWorkbenchSession::RenderSceneViewportAndPublishTexture() {
    (void)SyncSceneViewportSizeToLayout();

    aero_engine::WorldRenderOptions opts{};
    opts.selectedEntityId = selectedEntityId_;
    opts.gizmoMode = gizmoMode_;
    opts.activeGizmoAxis = activeGizmoAxis_;
    opts.hoveredGizmoAxis = hoveredGizmoAxis_;
    opts.assetRootDir = assetDb_.ProjectRoot();
    opts.drawWorldGrid = true;
    opts.drawSelectionOutline = true;

    const auto entities = pie_->CurrentViewportEntities();
    worldRenderer_.RenderFlattenedScene(viewportRhi_, entities, camera_, opts);

    // Zero-copy OpenGL FBO handle when active; CPU RGBA fallback when headless/software!
    const bool zeroCopy = viewportRhi_.HasZeroCopyGlTexture();
    appHost_.RegisterExternalViewportTexture(
        "viewport://scene_main",
        viewportRhi_.GlColorTextureId(),
        viewportRhi_.Width(),
        viewportRhi_.Height(),
        zeroCopy,
        zeroCopy ? std::vector<std::uint8_t>{} : viewportRhi_.ColorPixels());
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
    if (selectedEntityId_ == 0) {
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

    // 1. Entity identity
    addString("Entity", "Entity/Name", "Name", sel->resolved.name);
    addBool("Entity", "Entity/Active", "Active", sel->resolved.active);

    // 2. Transform (Position / Rotation / Scale)
    const auto& tr = sel->resolved.localTransform;
    addFloat("Transform", "Transform/Position.X", "Position X", tr.position.x, 0.25f);
    addFloat("Transform", "Transform/Position.Y", "Position Y", tr.position.y, 0.25f);
    addFloat("Transform", "Transform/Position.Z", "Position Z", tr.position.z, 0.25f);
    addFloat("Transform", "Transform/Rotation.X", "Rotation X", tr.rotationEulerDeg.x, 1.0f);
    addFloat("Transform", "Transform/Rotation.Y", "Rotation Y", tr.rotationEulerDeg.y, 1.0f);
    addFloat("Transform", "Transform/Rotation.Z", "Rotation Z", tr.rotationEulerDeg.z, 1.0f);
    addFloat("Transform", "Transform/Scale.X", "Scale X", tr.scale.x, 0.1f);
    addFloat("Transform", "Transform/Scale.Y", "Scale Y", tr.scale.y, 0.1f);
    addFloat("Transform", "Transform/Scale.Z", "Scale Z", tr.scale.z, 0.1f);

    // 3. MeshRenderer3D / SpriteRenderer2D
    if (sel->resolved.mesh3D.has_value()) {
        addFloat("MeshRenderer3D", "MeshRenderer3D/Metallic", "Metallic", sel->resolved.mesh3D->metallic, 0.05f);
        addFloat("MeshRenderer3D", "MeshRenderer3D/Roughness", "Roughness", sel->resolved.mesh3D->roughness, 0.05f);
        addFloat("MeshRenderer3D", "MeshRenderer3D/ColorR", "Color R", sel->resolved.mesh3D->albedo.r, 0.05f);
        addFloat("MeshRenderer3D", "MeshRenderer3D/ColorG", "Color G", sel->resolved.mesh3D->albedo.g, 0.05f);
        addFloat("MeshRenderer3D", "MeshRenderer3D/ColorB", "Color B", sel->resolved.mesh3D->albedo.b, 0.05f);
    }
    if (sel->resolved.sprite2D.has_value()) {
        addInt("SpriteRenderer2D", "SpriteRenderer2D/SortingOrder", "Sort Order", sel->resolved.sprite2D->sortingOrder);
    }

    // 4. All attached scripts & fields via InspectorTypeSchema
    for (const auto& sc : sel->resolved.scripts) {
        if (auto schema = pie_->GetInspectorSchema(sc.canonicalTypeName)) {
            for (const auto& f : schema->fields) {
                if (f.hiddenInInspector) continue;
                const std::string fullPath = sc.canonicalTypeName + "/" + f.name;
                aero_engine::ScenePropertyValue val{};
                bool hasVal = false;
                if (pie_->IsInPlaySession() && pie_->ActivePlayWorld() &&
                    pie_->ActivePlayWorld()->ReadLiveScriptProperty(selectedEntityId_, sc.canonicalTypeName, f.name, val)) {
                    hasVal = true;
                } else if (const auto it = sc.properties.find(f.name); it != sc.properties.end()) {
                    val = it->second;
                    hasVal = true;
                }

                if (f.type == realscript::semantic::PrimitiveType::Float ||
                    f.type == realscript::semantic::PrimitiveType::Double) {
                    float fv = 0.0f;
                    if (hasVal) {
                        if (const auto* d = std::get_if<double>(&val.data)) fv = static_cast<float>(*d);
                        else if (const auto* iv = std::get_if<std::int64_t>(&val.data)) fv = static_cast<float>(*iv);
                    }
                    addFloat(sc.canonicalTypeName, fullPath, f.name, fv, 0.25f);
                } else if (f.type == realscript::semantic::PrimitiveType::Int) {
                    int ivOut = 0;
                    if (hasVal) {
                        if (const auto* iv = std::get_if<std::int64_t>(&val.data)) ivOut = static_cast<int>(*iv);
                        else if (const auto* d = std::get_if<double>(&val.data)) ivOut = static_cast<int>(*d);
                    }
                    addInt(sc.canonicalTypeName, fullPath, f.name, ivOut);
                } else if (f.type == realscript::semantic::PrimitiveType::Bool) {
                    bool bvOut = false;
                    if (hasVal) {
                        if (const auto* bp = std::get_if<bool>(&val.data)) bvOut = *bp;
                    }
                    addBool(sc.canonicalTypeName, fullPath, f.name, bvOut);
                } else if (f.type == realscript::semantic::PrimitiveType::String) {
                    std::string svOut;
                    if (hasVal) {
                        if (const auto* sp = std::get_if<std::string>(&val.data)) svOut = *sp;
                    }
                    addString(sc.canonicalTypeName, fullPath, f.name, svOut);
                }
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

    const std::string projStr = (camera_.projection == aero_engine::CameraProjectionKind::Orthographic2D)
        ? "2D Orthographic"
        : "3D Perspective";
    const std::string rhiStr = viewportRhi_.HasZeroCopyGlTexture() ? "GL 3.3 FBO Zero-Copy" : "Software RHI";
    const std::string vpBadge = projStr + " | " + modeStr + " | " + gizmoStr + snapStr + " | " + rhiStr;

    const long dpiPercent = std::max(25L, std::lround(appHost_.WindowHost().DpiScale() * 100.0f));
    const std::string status =
        "Scene: " + activeScene_.SceneName() +
        " | Entities: " + std::to_string(activeScene_.Entities().size()) +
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
    (void)ProcessPendingUiMailbox();
    pie_->TickFrame(static_cast<double>(dtSeconds));
    sequencer_.Advance(static_cast<double>(dtSeconds), pie_->IsInPlaySession() ? nullptr : &activeScene_, pie_->ActivePlayWorld());
    const auto t1 = std::chrono::steady_clock::now();

    const float currentDpi = appHost_.WindowHost().DpiScale();
    if (std::fabs(currentDpi - lastObservedDpiScale_) > 1e-3f) {
        lastObservedDpiScale_ = currentDpi;
        SyncStatusBarToUi();
    }
    RenderSceneViewportAndPublishTexture();
    const auto t2 = std::chrono::steady_clock::now();

    appHost_.StepFrame(dtSeconds, true);
    const bool uiActed = ProcessPendingUiMailbox();
    const bool resized = SyncSceneViewportSizeToLayout();
    if (uiActed || resized) {
        RenderSceneViewportAndPublishTexture();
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
            std::fprintf(stderr, "[StudioProfiler] %s\n", snapErr.c_str());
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
        ProcessPendingUiMailbox();
        pie_->TickFrame(static_cast<double>(dt));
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
        tearOff_.StepAllTearOffWindows(dt);
        PollAndAutoRedockClosedTearOffWindows();
        UpdateMouseCursor();
    });
    return appHost_.RunWindowedLoop(maxFrames);
}

} // namespace aero_studio
