#include "SessionInternal.hpp"
#include "aero/runtime/AssemblyRuntimeRegistry.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

namespace aero_studio {

using namespace detail;

namespace {

[[nodiscard]] bool IsBundledExampleProject(
    const std::filesystem::path& studioRoot,
    const std::filesystem::path& projectRoot) {
    if (studioRoot.empty() || projectRoot.empty()) return false;
    auto normPathStr = [](const std::filesystem::path& p) {
        std::error_code ec;
        std::filesystem::path norm = std::filesystem::weakly_canonical(p, ec);
        if (ec) norm = p.lexically_normal();
        std::string s = norm.generic_string();
        while (s.size() > 1u && s.back() == '/') s.pop_back();
#ifdef _WIN32
        for (char& ch : s) {
            if (ch >= 'A' && ch <= 'Z') {
                ch = static_cast<char>(ch + ('a' - 'A'));
            }
        }
#endif
        return s;
    };
    const std::string exDir = normPathStr(studioRoot / "examples");
    const std::string projDir = normPathStr(projectRoot);
    if (exDir.empty() || projDir.empty()) return false;
    return projDir == exDir || projDir.rfind(exDir + "/", 0) == 0;
}

} // namespace

StudioWorkbenchSession::StudioWorkbenchSession(const WorkbenchConfig& config)
    : config_(config),
      appHost_(BuildHostConfig(config)),
      schemaDoc_(transactionBus_, schemaRegistry_),
      uiPreviewRunner_(std::make_unique<bridge::StandaloneUiPreviewRunner>(config.studioRootDir, config.stdlibDllPath)),
      xamlController_(transactionBus_),
      graphEditor_(transactionBus_),
      sequencerEditor_(transactionBus_),
      profiler_(600u),
      tearOff_(config.stdlibDllPath, config.studioRootDir / ".aerocache", config.headless, config.enableHighDpi, config.dpiScale, ResolveRequestedUiBackend(config)),
      packager_(assetDb_),
      projectHub_(config.studioRootDir / ".aerocache" / "hub") {
    // Live patch hook forwards Master Schema DOM edits to Slave External Engine Host when connected
    schemaDoc_.SetLivePatchHook([this](std::uint64_t nodeId, std::string_view fullPath, std::string_view value) {
        if (HasExternalRuntimeConnected()) {
            (void)externalRuntimeBridge_->SyncPatchProperty(nodeId, fullPath, value);
        }
    });

    langBridge_.InjectAmbientStubText(uiPreviewRunner_->AmbientScriptStubs());
    xamlLanguageService_.RebuildSchema(AEROGUI_STDLIB_DIR, config.studioRootDir, {});
    sequencerEditor_.NewClip("MainTimeline", 2.0, true);

    dragDrop_.SetCustomValidator([this](
        const DragPayload& payload,
        DragDropTargetKind targetKind,
        std::uint64_t targetEntityId,
        std::string_view targetPath,
        std::string& outRejectReason) -> bool {
        if (ActiveRuntimeBridge().IsRunning()) {
            outRejectReason = "Cannot drop during Play Mode";
            return false;
        }
        auto matchExtensionFilter = [](std::string_view pathStr, std::string_view filterCsv) -> bool {
            if (filterCsv.empty()) return true;
            std::string ext = std::filesystem::path(pathStr).extension().string();
            for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (ext.empty()) return false;
            std::size_t start = 0;
            while (start < filterCsv.size()) {
                std::size_t end = filterCsv.find_first_of(",;|", start);
                if (end == std::string_view::npos) end = filterCsv.size();
                std::string tok(filterCsv.substr(start, end - start));
                while (!tok.empty() && std::isspace(static_cast<unsigned char>(tok.front()))) tok.erase(tok.begin());
                while (!tok.empty() && std::isspace(static_cast<unsigned char>(tok.back()))) tok.pop_back();
                for (char& c : tok) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (!tok.empty()) {
                    if (tok.front() != '.') tok.insert(tok.begin(), '.');
                    if (tok == ext) return true;
                }
                start = end + 1u;
            }
            return false;
        };

        if (payload.kind == DragPayloadKind::Entity) {
            if (targetKind == DragDropTargetKind::OutlinerEntity) {
                if (!schemaDoc_.NodeExists(targetEntityId)) {
                    outRejectReason = "Target entity does not exist";
                    return false;
                }
                std::uint64_t cur = targetEntityId;
                for (int depth = 0; depth < 256 && cur != 0u; ++depth) {
                    if (std::find(payload.entityIds.begin(), payload.entityIds.end(), cur) != payload.entityIds.end()) {
                        outRejectReason = "Cannot reparent entity into its own descendant";
                        return false;
                    }
                    const auto* node = schemaDoc_.FindTreeNode(cur);
                    cur = node ? node->parentId : 0u;
                }
                return true;
            }
            if (targetKind == DragDropTargetKind::Inspector) {
                if (selectedEntityId_ == 0u) {
                    outRejectReason = "No entity selected in Inspector";
                    return false;
                }
                if (payload.entityIds.empty() || !schemaDoc_.NodeExists(payload.entityIds.front())) {
                    outRejectReason = "Dragged entity does not exist";
                    return false;
                }
                const std::size_t slash = targetPath.find('/');
                if (slash == std::string_view::npos) {
                    outRejectReason = "Target property is not an Entity reference slot";
                    return false;
                }
                const std::string cardId(targetPath.substr(0, slash));
                const std::string fieldName(targetPath.substr(slash + 1u));
                if (const auto* cardSchema = schemaRegistry_.FindSchema(cardId)) {
                    for (const auto& f : cardSchema->fields) {
                        if (f.path == fieldName && f.kind == bridge::FieldKind::EntityRef) {
                            return true;
                        }
                    }
                }
                outRejectReason = "Target Inspector slot does not accept Entity";
                return false;
            }
            return true;
        }

        if (payload.kind == DragPayloadKind::Asset) {
            const std::string normKind = EditorDragDropService::NormalizeAssetKind(payload.assetKind);
            const std::string firstAsset = payload.assetPaths.empty() ? std::string() : payload.assetPaths.front();

            if (targetKind == DragDropTargetKind::Viewport) {
                if (normKind == "Material") {
                    const std::uint64_t hitId = PickViewportEntityAtNorm(lastDragNormX_, lastDragNormY_);
                    const auto* hitEnt = hitId != 0u ? schemaDoc_.FindTreeNode(hitId) : nullptr;
                    if (!hitEnt || std::find(hitEnt->attachedCardIds.begin(), hitEnt->attachedCardIds.end(), "MeshRenderer3D") == hitEnt->attachedCardIds.end()) {
                        outRejectReason = "Drop material onto a 3D mesh node in Viewport";
                        return false;
                    }
                } else if (normKind == "Script") {
                    if (ResolveScriptTypeForAssetPath(firstAsset).empty()) {
                        outRejectReason = "Script has no compiled behavior class";
                        return false;
                    }
                }
                return true;
            }
            if (targetKind == DragDropTargetKind::OutlinerEntity) {
                const auto* targetEnt = schemaDoc_.FindTreeNode(targetEntityId);
                if (!targetEnt) {
                    outRejectReason = "Target entity does not exist";
                    return false;
                }
                if (targetEnt->locked) {
                    outRejectReason = "Target entity is locked";
                    return false;
                }
                if (normKind == "Material") {
                    if (std::find(targetEnt->attachedCardIds.begin(), targetEnt->attachedCardIds.end(), "MeshRenderer3D") == targetEnt->attachedCardIds.end()) {
                        outRejectReason = "Target entity has no MeshRenderer3D";
                        return false;
                    }
                } else if (normKind == "Script") {
                    if (ResolveScriptTypeForAssetPath(firstAsset).empty()) {
                        outRejectReason = "Script has no compiled behavior class";
                        return false;
                    }
                }
                return true;
            }
            if (targetKind == DragDropTargetKind::Inspector) {
                if (selectedEntityId_ == 0u || targetPath.empty()) {
                    outRejectReason = "No target Asset slot selected";
                    return false;
                }
                const std::size_t slash = targetPath.find('/');
                if (slash == std::string_view::npos) {
                    outRejectReason = "Inspector field is not an Asset slot";
                    return false;
                }
                const std::string cardId(targetPath.substr(0, slash));
                const std::string fieldName(targetPath.substr(slash + 1u));
                std::string expectedFilter;
                bool isAssetSlot = false;
                if (const auto* cardSchema = schemaRegistry_.FindSchema(cardId)) {
                    for (const auto& f : cardSchema->fields) {
                        if (f.path == fieldName && f.kind == bridge::FieldKind::AssetRef) {
                            isAssetSlot = true;
                            expectedFilter = f.assetFilterExt;
                            break;
                        }
                    }
                }
                if (!isAssetSlot) {
                    outRejectReason = "Inspector field is not an Asset slot";
                    return false;
                }
                if (!matchExtensionFilter(firstAsset, expectedFilter)) {
                    outRejectReason = "Asset type mismatch (expected " + expectedFilter + ")";
                    return false;
                }
                return true;
            }
            if (targetKind == DragDropTargetKind::ContentDrawerFolder) {
                if (assetDb_.ProjectRoot().empty() || firstAsset.empty()) {
                    outRejectReason = "No open project";
                    return false;
                }
                std::string folderRel(targetPath);
                for (char& ch : folderRel) if (ch == '\\') ch = '/';
                if (folderRel == "." || folderRel == "/" || folderRel == "Assets" || folderRel == "assets") {
                    folderRel = ".";
                }
                const std::filesystem::path folderAbs = (folderRel == ".")
                    ? assetDb_.ProjectRoot()
                    : (assetDb_.ProjectRoot() / folderRel);
                std::error_code ec;
                if (!std::filesystem::is_directory(folderAbs, ec)) {
                    outRejectReason = "Target folder does not exist";
                    return false;
                }
                const std::string fileName = std::filesystem::path(firstAsset).filename().string();
                const std::filesystem::path destAbs = folderAbs / fileName;
                if (std::filesystem::exists(destAbs, ec)) {
                    outRejectReason = "Destination already contains " + fileName;
                    return false;
                }
                return true;
            }
        }
        return true;
    });

    ConfigurePluginHostCallbacks();
    pluginRegistry_.SetRoots(config_.studioRootDir, {});
    RegisterCoreCommands();
}

StudioWorkbenchSession::~StudioWorkbenchSession() {
    pluginRegistry_.Clear();
    autoSave_.ShutdownCleanly();
    debugger_.StopDapServer();
    debugger_.DetachFromScriptRuntime();
    DisconnectExternalRuntimeHost();
    if (uiPreviewRunner_) {
        uiPreviewRunner_->Stop(false);
    }
    if (!config_.headless && layoutDirty_ &&
        !assetDb_.ProjectRoot().empty() &&
        !IsBundledExampleProject(config_.studioRootDir, assetDb_.ProjectRoot()) &&
        appHost_.RootScriptObject().valid()) {
        (void)SaveDockLayout();
    }
    assetDb_.StopBackgroundWatcher();
    sceneViewportNodeId_ = aero::VisualNodeId{};
    gameViewportNodeId_ = aero::VisualNodeId{};
    gameViewportStageNodeId_ = aero::VisualNodeId{};
    xamlCanvasHostNodeId_ = aero::VisualNodeId{};
    xamlBackdropImageNodeId_ = aero::VisualNodeId{};
    cameraPipImageNodeId_ = aero::VisualNodeId{};
    paneRootNodes_.clear();
    UnregisterCachedAssetThumbnails();
    appHost_.UnregisterExternalViewportTexture("viewport://scene_main");
    appHost_.UnregisterExternalViewportTexture("viewport://game_main");
    appHost_.UnregisterExternalViewportTexture("viewport://shader_preview");
    appHost_.UnregisterExternalViewportTexture("viewport://asset_preview");
    cursorManager_.Detach();
    appHost_.InputRouter().SetScriptEventDispatcher({});
    appHost_.Shutdown();
}

bool StudioWorkbenchSession::HasExternalRuntimeConnected() const noexcept {
    return externalRuntimeBridge_ != nullptr && externalRuntimeBridge_->IsConnected();
}

bridge::IRuntimeSessionBridge& StudioWorkbenchSession::ActiveRuntimeBridge() noexcept {
    if (HasExternalRuntimeConnected()) {
        return *externalRuntimeBridge_;
    }
    return *uiPreviewRunner_;
}

const bridge::IRuntimeSessionBridge& StudioWorkbenchSession::ActiveRuntimeBridge() const noexcept {
    if (HasExternalRuntimeConnected()) {
        return *externalRuntimeBridge_;
    }
    return *uiPreviewRunner_;
}

bridge::IViewportSurfaceBridge& StudioWorkbenchSession::ActiveViewportBridge() noexcept {
    if (HasExternalRuntimeConnected()) {
        return *externalRuntimeBridge_;
    }
    return backdropSurface_;
}

const bridge::IViewportSurfaceBridge& StudioWorkbenchSession::ActiveViewportBridge() const noexcept {
    if (HasExternalRuntimeConnected()) {
        return *externalRuntimeBridge_;
    }
    return backdropSurface_;
}

bool StudioWorkbenchSession::ConnectExternalRuntimeHost(
    const std::filesystem::path& hostExe,
    std::string_view extraArgs,
    std::string* outError) {
    DisconnectExternalRuntimeHost();
    auto ext = std::make_unique<bridge::ExternalProcessRuntimeBridge>();
    if (!ext->LaunchHostProcess(hostExe, assetDb_.ProjectRoot(), extraArgs, &schemaRegistry_, outError)) {
        return false;
    }
    externalRuntimeBridge_ = std::move(ext);
    if (!externalRuntimeBridge_->AmbientScriptStubs().empty()) {
        langBridge_.InjectAmbientStubText(externalRuntimeBridge_->AmbientScriptStubs());
    }
    lastPublishedSceneRevision_ = 0u;
    sceneViewportW_ = 0u;
    sceneViewportH_ = 0u;
    if (!activeScenePath_.empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeScenePath_, assetDb_.ProjectRoot(), ec);
        (void)externalRuntimeBridge_->SyncLoadScene(!ec ? rel.generic_string() : schemaDoc_.SerializeToText(), static_cast<bool>(ec));
    }
    RenderSceneViewportAndPublishTexture();
    SyncInspectorToUi();
    SyncStatusBarToUi();
    AppendConsoleLog(ConsoleSeverity::Info, "RuntimeBridge",
        "Connected external engine host: " + externalRuntimeBridge_->RemoteEngineName() +
        " (" + externalRuntimeBridge_->RemoteRhiBackend() + ")");
    return true;
}

bool StudioWorkbenchSession::AttachExternalRuntimePipe(
    std::string_view pipeName,
    std::string* outError) {
    DisconnectExternalRuntimeHost();
    auto ext = std::make_unique<bridge::ExternalProcessRuntimeBridge>();
    if (!ext->AttachToPipe(pipeName, &schemaRegistry_, outError)) {
        return false;
    }
    externalRuntimeBridge_ = std::move(ext);
    if (!externalRuntimeBridge_->AmbientScriptStubs().empty()) {
        langBridge_.InjectAmbientStubText(externalRuntimeBridge_->AmbientScriptStubs());
    }
    lastPublishedSceneRevision_ = 0u;
    sceneViewportW_ = 0u;
    sceneViewportH_ = 0u;
    RenderSceneViewportAndPublishTexture();
    SyncInspectorToUi();
    SyncStatusBarToUi();
    AppendConsoleLog(ConsoleSeverity::Info, "RuntimeBridge",
        "Attached to external engine pipe: " + std::string(pipeName));
    return true;
}

void StudioWorkbenchSession::DisconnectExternalRuntimeHost() noexcept {
    if (externalRuntimeBridge_) {
        externalRuntimeBridge_->DisconnectAndTerminate();
        externalRuntimeBridge_.reset();
        lastPublishedSceneRevision_ = 0u;
        sceneViewportW_ = 0u;
        sceneViewportH_ = 0u;
    }
}

bool StudioWorkbenchSession::InitializeUI(std::string* outError) {
    sceneViewportNodeId_ = aero::VisualNodeId{};
    gameViewportNodeId_ = aero::VisualNodeId{};
    gameViewportStageNodeId_ = aero::VisualNodeId{};
    xamlCanvasHostNodeId_ = aero::VisualNodeId{};
    xamlBackdropImageNodeId_ = aero::VisualNodeId{};
    cameraPipImageNodeId_ = aero::VisualNodeId{};
    paneRootNodes_.clear();

    if (!appHost_.InitializeRuntime()) {
        if (outError) *outError = "AeroAppHost runtime init failed: " + appHost_.LastError();
        return false;
    }
    lastObservedDpiScale_ = appHost_.WindowHost().DpiScale();
    if (!config_.headless) {
        (void)cursorManager_.AttachToWindowHost(appHost_.WindowHost());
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

    const std::filesystem::path xamlPath = config_.studioRootDir / "ui" / "StudioShell.xaml";
    const std::filesystem::path rsPath = config_.studioRootDir / "ui" / "StudioShell.rs";

    aero::AeroV3CompileInput input{};
    input.includeStdlib = true;
    input.useStdlibDll = true;
    input.stdlibRootDir = AEROGUI_STDLIB_DIR;
    input.stdlibDllPath = config_.stdlibDllPath.string();
    {
        auto registerPkgDir = [&](const std::filesystem::path& dir) {
            std::error_code pkgEc;
            if (!dir.empty() && std::filesystem::is_directory(dir, pkgEc)) {
                const std::string dirStr = dir.generic_string();
                aero::AssemblyRuntimeRegistry::Global().AddAssemblySearchDirectory(dirStr);
                input.packageSearchDirs.push_back(dirStr);
            }
        };
#ifdef AEROSTUDIO_PACKAGES_DIR
        registerPkgDir(std::filesystem::path(AEROSTUDIO_PACKAGES_DIR));
#endif
#ifdef AEROGUI_PACKAGES_DIR
        registerPkgDir(std::filesystem::path(AEROGUI_PACKAGES_DIR));
#endif
        if (!config_.stdlibDllPath.empty()) {
            registerPkgDir(config_.stdlibDllPath.parent_path() / "packages");
        }
        if (!config_.studioRootDir.empty()) {
            registerPkgDir(config_.studioRootDir / "build" / "packages");
        }
    }
    input.treeShakeStdlib = false;
    input.optimizeBytecode = false;
    input.allowDiskCache = true;
    input.cacheDir = (config_.studioRootDir / ".aerocache").generic_string();
    input.resourceSearchRoot = (config_.studioRootDir / "ui").generic_string();
    input.xamlPath = xamlPath.generic_string();
    input.xamlContent = ReadFileUtf8(xamlPath);
    input.scriptSources.push_back(aero::SourceFile{rsPath.generic_string(), ReadFileUtf8(rsPath)});

    const std::filesystem::path shellDir = config_.studioRootDir / "ui" / "shell";
    std::error_code shellEc;
    if (std::filesystem::exists(shellDir, shellEc) && std::filesystem::is_directory(shellDir, shellEc)) {
        std::vector<std::filesystem::path> shellParts;
        for (const auto& entry : std::filesystem::directory_iterator(shellDir, shellEc)) {
            if (entry.is_regular_file(shellEc) && entry.path().extension() == ".rs") {
                shellParts.push_back(entry.path());
            }
        }
        std::sort(shellParts.begin(), shellParts.end(), [](const auto& a, const auto& b) {
            return a.filename().generic_string() < b.filename().generic_string();
        });
        for (const auto& p : shellParts) {
            input.scriptSources.push_back(aero::SourceFile{p.generic_string(), ReadFileUtf8(p)});
        }
    }

    if (!appHost_.CompileAndLoad(input, outError)) {
        return false;
    }
    cursorManager_.RebuildTypeMap(appHost_);

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    sceneViewportNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "SceneViewport");
    gameViewportNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "GameViewport");
    gameViewportStageNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "GameViewportStage");
    xamlCanvasHostNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlLiveCanvasHost");
    xamlBackdropImageNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "_xaml3DBackdropImage");
    cameraPipImageNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "CameraPipImage");
    paneRootNodes_.clear();
    static constexpr const char* kPaneRoots[][2] = {
        {"PaneRootViewport", "viewport"},
        {"PaneRootGameViewport", "game_viewport"},
        {"PaneRootOutliner", "outliner"},
        {"PaneRootInspector", "inspector"},
        {"PaneRootAssets", "assets"},
        {"PaneRootConsole", "console"},
        {"PaneRootScript", "script"},
        {"PaneRootXaml", "xaml"},
        {"PaneRootGraph", "agraph"},
        {"PaneRootSequencer", "sequencer"},
        {"PaneRootProfiler", "profiler"},
        {"PaneRootDebugger", "debugger"},
        {"PaneRootHistory", "history"},
        {"PaneRootValidator", "validator"},
        {"PaneRootTilemapPalette", "tilemap_palette"},
        {"PaneRootXamlObjects", "xaml_objects"},
        {"PaneRootXamlStates", "xaml_states"},
        {"PaneRootXamlStoryboard", "xaml_storyboard"},
    };
    for (const auto& entry : kPaneRoots) {
        const aero::VisualNodeId nid = ResolveScriptElementVisualNode(appHost_, rootObj, entry[0]);
        if (nid.IsValid()) {
            paneRootNodes_.emplace_back(nid, entry[1]);
        }
    }

    appHost_.InputRouter().SetScriptEventDispatcher(
        [this](aero::VisualNodeId nodeId, aero::VisualCallbackFlags flag, const aero::NativeInputEvent& ev) -> bool {
            auto isNodeInside = [this](aero::VisualNodeId child, aero::VisualNodeId ancestor) -> bool {
                if (!child.IsValid() || !ancestor.IsValid() || !appHost_.World().IsAlive(ancestor)) {
                    return false;
                }
                aero::VisualNodeId cur = child;
                for (int depth = 0; depth < 64 && cur.IsValid(); ++depth) {
                    if (cur == ancestor) return true;
                    const aero::VisualNode* vn = appHost_.World().GetNode(cur);
                    cur = vn ? vn->parent : aero::VisualNodeId{};
                }
                return false;
            };
            auto isInsideSceneViewport = [this, &isNodeInside](aero::VisualNodeId nid) -> bool {
                return isNodeInside(nid, sceneViewportNodeId_);
            };
            auto findPaneIdForNode = [this](aero::VisualNodeId nid) -> std::string {
                if (!nid.IsValid() || paneRootNodes_.empty()) return {};
                aero::VisualNodeId cur = nid;
                for (int depth = 0; depth < 64 && cur.IsValid(); ++depth) {
                    for (const auto& [rootId, paneId] : paneRootNodes_) {
                        if (cur == rootId) return paneId;
                    }
                    const aero::VisualNode* vn = appHost_.World().GetNode(cur);
                    cur = vn ? vn->parent : aero::VisualNodeId{};
                }
                return {};
            };
            auto isNodeTreeVisible = [this](aero::VisualNodeId nid) -> bool {
                const aero::VisualNodeId worldRoot = appHost_.World().Root();
                if (!nid.IsValid() || !worldRoot.IsValid() || !appHost_.World().IsAlive(nid)) {
                    return false;
                }
                aero::VisualNodeId cur = nid;
                aero::VisualNodeId lastValid{};
                for (int depth = 0; depth < 128 && cur.IsValid(); ++depth) {
                    const aero::VisualNode* vn = appHost_.World().GetNode(cur);
                    if (!vn || vn->layout.visibility != aero::Visibility::Visible) {
                        return false;
                    }
                    lastValid = cur;
                    cur = vn->parent;
                }
                return lastValid == worldRoot;
            };
            auto resolveVisibleFallbackFocus = [this, &isNodeTreeVisible](aero::VisualNodeId clickedNode) -> aero::VisualNodeId {
                if (sceneViewportNodeId_.IsValid() && isNodeTreeVisible(sceneViewportNodeId_)) {
                    return sceneViewportNodeId_;
                }
                aero::VisualNodeId cur = clickedNode;
                for (int depth = 0; depth < 128 && cur.IsValid(); ++depth) {
                    const aero::VisualNode* vn = appHost_.World().GetNode(cur);
                    if (vn && vn->nativeHandle.valid() && isNodeTreeVisible(cur)) {
                        return cur;
                    }
                    cur = vn ? vn->parent : aero::VisualNodeId{};
                }
                return sceneViewportNodeId_;
            };
            auto computeViewportNorm = [this](float x, float y, float& outNormX, float& outNormY) {
                const float vpX = appHost_.World().GetLayoutRectScalar(sceneViewportNodeId_, aero::VisualLayoutRectQuery::X);
                const float vpY = appHost_.World().GetLayoutRectScalar(sceneViewportNodeId_, aero::VisualLayoutRectQuery::Y);
                const float vpW = std::max(1.0f, appHost_.World().GetLayoutRectScalar(sceneViewportNodeId_, aero::VisualLayoutRectQuery::Width));
                const float vpH = std::max(1.0f, appHost_.World().GetLayoutRectScalar(sceneViewportNodeId_, aero::VisualLayoutRectQuery::Height));
                outNormX = std::clamp((x - vpX) / vpW, 0.0f, 1.0f);
                outNormY = std::clamp((y - vpY) / vpH, 0.0f, 1.0f);
            };

            if (flag == aero::VisualCallback_PointerDown && nodeId.IsValid()) {
                const std::string clickedPane = findPaneIdForNode(nodeId);
                const aero::VisualNodeId curFocus = appHost_.InputRouter().FocusedNode();
                if (curFocus.IsValid() && !isNodeInside(nodeId, curFocus)) {
                    bool shouldResetFocus = !isNodeTreeVisible(curFocus);
                    if (!shouldResetFocus && !clickedPane.empty() && ev.button == aero::PointerButton::Left) {
                        bool textInputFocused = false;
                        if (const aero::ObjectRef root = appHost_.RootScriptObject(); root.valid()) {
                            aero::UnifiedValue res{};
                            if (appHost_.InvokeScriptMethod(root, "IsTextInputFocused", {}, &res)) {
                                (void)res.tryGetBool(textInputFocused);
                            }
                        }
                        shouldResetFocus = textInputFocused;
                    }
                    if (shouldResetFocus) {
                        const aero::VisualNodeId fallback = resolveVisibleFallbackFocus(nodeId);
                        if (fallback.IsValid()) {
                            (void)appHost_.InputRouter().SetFocus(fallback);
                        }
                    }
                }
                if (!clickedPane.empty()) {
                    if (const aero::ObjectRef root = appHost_.RootScriptObject(); root.valid()) {
                        (void)appHost_.InvokeScriptMethod(
                            root, "HostSetLastInteractedPaneId",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{clickedPane}}}});
                    }
                }
            }
            if (flag == aero::VisualCallback_FocusChanged) {
                const bool lostFocusToEmpty =
                    !ev.isDown && isInsideSceneViewport(nodeId) && !appHost_.InputRouter().FocusedNode().IsValid();
                const bool focusedOutsideViewport =
                    ev.isDown && nodeId.IsValid() && !isInsideSceneViewport(nodeId);
                if (lostFocusToEmpty || focusedOutsideViewport) {
                    if (rightMouseHeld_ || flyInputMask_ != 0u) {
                        rightMouseHeld_ = false;
                        flyShiftHeld_ = false;
                        flyInputMask_ = 0u;
                        heldViewportKeys_.clear();
                        isCameraDragging_ = false;
                    }
                    if (const aero::ObjectRef root = appHost_.RootScriptObject(); root.valid()) {
                        (void)appHost_.InvokeScriptMethod(root, "HostClearViewportFlyInput", {});
                    }
                }
                if (ev.isDown && nodeId.IsValid()) {
                    const std::string focusedPane = findPaneIdForNode(nodeId);
                    if (!focusedPane.empty()) {
                        if (const aero::ObjectRef root = appHost_.RootScriptObject(); root.valid()) {
                            (void)appHost_.InvokeScriptMethod(
                                root, "HostSetLastInteractedPaneId",
                                {aero::UnifiedValue{aero::StringValue{std::string_view{focusedPane}}}});
                        }
                    }
                }
            }

            if (flag == aero::VisualCallback_PointerDown &&
                ev.button == aero::PointerButton::Middle &&
                isInsideSceneViewport(nodeId)) {
                float nx = 0.5f, ny = 0.5f;
                computeViewportNorm(ev.x, ev.y, nx, ny);
                mmbViewportCaptured_ = true;
                appHost_.InputRouter().SetPointerCapture(sceneViewportNodeId_);
                HandleViewportPointerDown(nx, ny, 2, static_cast<int>(ev.modifiers));
                return true;
            }
            if (mmbViewportCaptured_ && flag == aero::VisualCallback_PointerMove) {
                float nx = 0.5f, ny = 0.5f;
                computeViewportNorm(ev.x, ev.y, nx, ny);
                HandleViewportPointerMove(nx, ny, static_cast<int>(ev.modifiers));
                return true;
            }
            if (mmbViewportCaptured_ &&
                flag == aero::VisualCallback_PointerUp &&
                ev.button == aero::PointerButton::Middle) {
                float nx = 0.5f, ny = 0.5f;
                computeViewportNorm(ev.x, ev.y, nx, ny);
                mmbViewportCaptured_ = false;
                appHost_.InputRouter().ReleasePointerCapture(sceneViewportNodeId_);
                HandleViewportPointerUp(nx, ny, 2);
                return true;
            }

            const aero::VisualNode* node = appHost_.World().GetNode(nodeId);
            const bool allowNullNode =
                (flag == aero::VisualCallback_PointerLeave ||
                 flag == aero::VisualCallback_PointerUp ||
                 flag == aero::VisualCallback_PointerMove ||
                 flag == aero::VisualCallback_PointerDown);
            if ((!node || !node->nativeHandle.valid()) && !allowNullNode) {
                return false;
            }

            aero::UnifiedValue res{};
            switch (flag) {
                case aero::VisualCallback_PointerMove:
                case aero::VisualCallback_PointerDown:
                case aero::VisualCallback_PointerUp:
                case aero::VisualCallback_PointerEnter:
                case aero::VisualCallback_PointerLeave:
                case aero::VisualCallback_MouseWheel: {
                    const aero::NativeHandle argHandle =
                        (node && node->nativeHandle.valid()) ? node->nativeHandle : aero::NativeHandle{};
                    const std::vector<aero::UnifiedValue> args{
                        aero::UnifiedValue{argHandle},
                        aero::UnifiedValue{static_cast<std::int64_t>(static_cast<std::uint32_t>(flag))},
                        aero::UnifiedValue{aero::FloatValue{ev.x}},
                        aero::UnifiedValue{aero::FloatValue{ev.y}},
                        aero::UnifiedValue{static_cast<std::int64_t>(static_cast<std::uint8_t>(ev.button))},
                        aero::UnifiedValue{static_cast<std::int64_t>(ev.modifiers)},
                        aero::UnifiedValue{aero::FloatValue{ev.deltaX}},
                        aero::UnifiedValue{aero::FloatValue{ev.deltaY}},
                    };
                    if (!appHost_.InvokeScriptFunction("InputDispatcher::__AeroDispatchPointer", args, &res, aero::DomainKind::UiPresentation)) {
                        if (flag == aero::VisualCallback_PointerUp && ev.button == aero::PointerButton::Left) {
                            if (const aero::ObjectRef root = appHost_.RootScriptObject(); root.valid()) {
                                (void)appHost_.InvokeScriptMethod(root, "HostEnsurePointerUpDragReset", {});
                            }
                        }
                        return false;
                    }
                    bool handled = false;
                    const bool ok = res.tryGetBool(handled) && handled;
                    if (flag == aero::VisualCallback_PointerUp && ev.button == aero::PointerButton::Left) {
                        if (const aero::ObjectRef root = appHost_.RootScriptObject(); root.valid()) {
                            (void)appHost_.InvokeScriptMethod(root, "HostEnsurePointerUpDragReset", {});
                        }
                    }
                    return ok;
                }
                case aero::VisualCallback_KeyDown:
                case aero::VisualCallback_KeyUp: {
                    const std::vector<aero::UnifiedValue> args{
                        aero::UnifiedValue{node->nativeHandle},
                        aero::UnifiedValue{static_cast<std::int64_t>(static_cast<std::uint32_t>(flag))},
                        aero::UnifiedValue{static_cast<std::int64_t>(static_cast<std::uint16_t>(ev.key))},
                        aero::UnifiedValue{static_cast<std::int64_t>(ev.modifiers)},
                    };
                    if (!appHost_.InvokeScriptFunction("InputDispatcher::__AeroDispatchKey", args, &res, aero::DomainKind::UiPresentation)) {
                        return false;
                    }
                    bool handled = false;
                    return res.tryGetBool(handled) && handled;
                }
                case aero::VisualCallback_TextInput: {
                    const std::string text(ev.utf8Bytes.data(), ev.utf8Length);
                    const std::vector<aero::UnifiedValue> args{
                        aero::UnifiedValue{node->nativeHandle},
                        aero::UnifiedValue{aero::StringValue{text}},
                    };
                    if (!appHost_.InvokeScriptFunction("InputDispatcher::__AeroDispatchText", args, &res, aero::DomainKind::UiPresentation)) {
                        return false;
                    }
                    bool handled = false;
                    return res.tryGetBool(handled) && handled;
                }
                case aero::VisualCallback_FocusChanged: {
                    const std::vector<aero::UnifiedValue> args{
                        aero::UnifiedValue{node->nativeHandle},
                        aero::UnifiedValue{ev.isDown},
                    };
                    return appHost_.InvokeScriptFunction("InputDispatcher::__AeroDispatchFocus", args, nullptr, aero::DomainKind::UiPresentation);
                }
                default:
                    return false;
            }
        });

    sequencerEditor_.NewClip("MainTimeline", 2.0, true);
    (void)LoadKeybindingsFromConfig();
    SyncKeybindingsToUi();

    if (!config_.initialLanguage.empty() && config_.initialLanguage != "en") {
        (void)SetLanguage(config_.initialLanguage);
    }

    if (!LoadPreferencesFromConfig()) {
        activeThemeId_ = config_.initialTheme.empty() ? "DarkSlate" : config_.initialTheme;
    }
    (void)SetTheme(activeThemeId_, /*saveToDisk=*/false);

    // Default Pure-UI layout preset (User Decision A3: Objects & Timeline + XAML Split Designer + Inspector + UI Storyboard)
    (void)ApplyLayoutPreset("ui");
    activeEditorMode_ = EditorContextMode::Xaml;

    if (!config_.headless) {
        std::error_code ec;
        const auto startupLayout = config_.studioRootDir / ".aerocache" / "layout.cfg";
        if (std::filesystem::exists(startupLayout, ec)) {
            (void)RestoreDockLayout(startupLayout);
        }
    }

    AppendConsoleLog(ConsoleSeverity::Info, "AeroStudio", "Initialized decoupled UI & RealScript workbench.");
    SyncProjectHubToUi();
    SyncProjectSettingsToUi();
    SyncPluginsToUi();
    SyncDebuggerToUi();
    SyncVisualGraphToUi();
    SyncSequencerToUi();
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
    SyncOrientationCubeToUi();
    RenderSceneViewportAndPublishTexture();
    RenderGameViewportAndPublishTexture();
    appHost_.StepFrame(0.016f, true);
    return true;
}

bool StudioWorkbenchSession::OpenProject(const std::filesystem::path& projectDir, std::string* outError) {
    pluginRegistry_.Clear();
    autoSave_.ShutdownCleanly();
    RedockAllShellPanes();
    debugger_.StopDapServer();
    debugger_.DetachFromScriptRuntime();
    DisconnectExternalRuntimeHost();
    if (uiPreviewRunner_) {
        uiPreviewRunner_->Stop(false);
    }
    assetDb_.StopBackgroundWatcher();
    UnregisterCachedAssetThumbnails();
    if (!assetDb_.OpenProjectRoot(projectDir, outError)) {
        return false;
    }
    pluginRegistry_.SetRoots(config_.studioRootDir, assetDb_.ProjectRoot());

    schemaRegistry_.RegisterDefaults();
    schemaDoc_.ReplaceAllNodes({});
    activeScenePath_.clear();

    transactionBus_.Clear();
    lastSyncedHistoryRevision_ = ~0ull;
    lastValidationReport_ = ValidationReport{};
    ClearViewportNavState();
    cameraBookmarks_.fill(CameraBookmark{});
    (void)LoadKeybindingsFromConfig();
    if (LoadPreferencesFromConfig()) {
        (void)SetTheme(activeThemeId_, /*saveToDisk=*/false);
    }

    openScriptTabs_.clear();
    scriptBuffersByPath_.clear();
    activeScriptPath_.clear();
    openXamlTabs_.clear();
    xamlBuffersByPath_.clear();
    xamlSavedBuffersByPath_.clear();
    activeXamlPath_.clear();
    activePreviewVsmGroup_.clear();
    activePreviewVsmState_.clear();
    xamlController_.ExitIsolationScope();
    lastSyncedXamlStatusSummary_.clear();
    activeGraphPath_.clear();
    activeSequencerPath_.clear();
    selectedGraphNodeId_.clear();
    selectedGraphNodeIds_.clear();
    inspectorShowingGraphNode_ = false;
    selectedSequencerKeys_.clear();
    dragStartSequencerKeys_.clear();
    lastCompiledGraphCode_.clear();
    lastCompiledGraphIsGlsl_ = false;
    lastGraphRuntimeNodes_.clear();
    graphEditor_.ClearLivePieHighlight();
    lastSyncedXamlSource_.clear();
    lastValidatedXamlSource_.clear();
    xamlBoundsDirty_ = false;
    selectedEntityIds_.clear();
    selectedEntityId_ = 0u;
    inspectorLocked_ = false;
    lockedInspectorEntityIds_.clear();
    componentClipboard_ = {};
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
    lastPublishedSceneRevision_ = 0u;
    lastPublishedGameRevision_ = 0u;
    sceneViewportW_ = 0u;
    sceneViewportH_ = 0u;
    gameViewportW_ = 0u;
    gameViewportH_ = 0u;
    ClearInspectedAsset();

    // Load project.aeroproj (or first *.aeroproj) if present
    projectSettings_ = ProjectSettings{};
    projectSettingsPath_.clear();
    bool loadedProjectSettingsFile = false;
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
            loadedProjectSettingsFile = projectSettings_.LoadFromFile(projectSettingsPath_, nullptr);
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

    // Open primary Schema Document (.ascene) if present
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
        schemaDoc_.SetDocumentGuid(chosenScene->guid);
        schemaDoc_.SetDocumentName(chosenScene->absolutePath.stem().string());
        if (!loadedProjectSettingsFile || projectSettings_.startupScenePath.empty()) {
            projectSettings_.startupScenePath = chosenScene->relativePath;
        }
        std::error_code ec;
        const std::filesystem::path ofpaDir = OfpaSceneDirPath();
        if (projectSettings_.useTextOfpaShards && std::filesystem::exists(ofpaDir / "scene.ascene", ec)) {
            if (!schemaDoc_.LoadShardedDirectory(ofpaDir, outError)) {
                return false;
            }
        } else if (!schemaDoc_.LoadFromFile(activeScenePath_, outError)) {
            return false;
        }
    }

    // Auto-launch External Engine Host if configured in project.aeroproj
    if (projectSettings_.HasExternalRuntimeHost()) {
        std::filesystem::path hostExe(projectSettings_.runtimeExecutable);
        if (!hostExe.is_absolute()) {
            hostExe = assetDb_.ProjectRoot() / hostExe;
        }
        std::error_code ec;
        if (std::filesystem::exists(hostExe, ec)) {
            std::string extErr;
            if (!ConnectExternalRuntimeHost(hostExe, projectSettings_.runtimeArgs, &extErr) && !extErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Warn, "RuntimeBridge", extErr);
            }
        }
    }

    std::vector<bridge::SchemaTreeNode> treeNodes;
    schemaDoc_.EnumerateTreeNodes(treeNodes);
    if (!treeNodes.empty()) {
        selectedEntityId_ = treeNodes.front().nodeId;
        selectedEntityIds_ = {selectedEntityId_};
    }

    projectHub_.RecordRecentProject(projectSettings_.projectName, assetDb_.ProjectRoot(), projectSettingsPath_);
    fsTimestampBaseline_ = GitStatusScanner::CaptureFilesystemTimestamps(assetDb_.ProjectRoot());
    RefreshGitStatus();

    bakedThumbnailCount_ = 0u;
    for (const auto& rec : assetDb_.AllAssets()) {
        if (assetDb_.BakeAssetThumbnailToCache(rec.guid, nullptr)) {
            ++bakedThumbnailCount_;
        }
    }

    // Compile all .agraph + .rs scripts into StandaloneUiPreviewRunner (and External Bridge if connected)
    const auto allSources = GatherProjectScriptsAndGraphs();
    if (!allSources.empty()) {
        lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
        if (HasExternalRuntimeConnected()) {
            lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
        }
        RegisterScriptTypesIntoSchemaRegistry();
        for (const auto& d : lastReloadStats_.diagnostics) {
            AppendConsoleLog(ConsoleSeverity::Error, "Compile", d);
        }
    }
    RefreshDebugProgramBinding();
    ScanAndLoadEditorPlugins();

    const auto scripts = assetDb_.AssetsOfKind(AssetKind::RealScript);
    if (!scripts.empty()) {
        std::filesystem::path initialScript = scripts.front().absolutePath;
        for (const auto& rec : scripts) {
            std::string rel = rec.relativePath;
            for (char& ch : rel) if (ch == '\\') ch = '/';
            if (rel.rfind("plugins/", 0) != 0 && rel.find("/plugins/") == std::string::npos) {
                initialScript = rec.absolutePath;
                break;
            }
        }
        OpenScriptInTab(initialScript, false);
    } else {
        SyncScriptTabsToUi();
    }

    // Populate XAML Language Service schema & XAML Designer with startupXamlPath or first .xaml asset
    xamlLanguageService_.RebuildSchema(AEROGUI_STDLIB_DIR, config_.studioRootDir, assetDb_.ProjectRoot());
    const auto xamls = assetDb_.AssetsOfKind(AssetKind::Xaml);
    const AssetRecord* chosenXaml = nullptr;
    if (!projectSettings_.startupXamlPath.empty()) {
        chosenXaml = assetDb_.FindByRelativePath(projectSettings_.startupXamlPath);
    }
    if (!chosenXaml && !xamls.empty()) {
        chosenXaml = &xamls.front();
    }
    if (chosenXaml) {
        OpenXamlInTab(chosenXaml->absolutePath, false);
    } else {
        xamlTemplateService_.ResourceIndex().RebuildFromProject(assetDb_.ProjectRoot());
        SyncXamlTabsToUi();
    }
    UpdateUiPreviewRunnerContext();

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

    const auto seqs = assetDb_.AssetsOfKind(AssetKind::Sequencer);
    if (!seqs.empty() && sequencerEditor_.LoadFromFile(seqs.front().absolutePath, nullptr)) {
        activeSequencerPath_ = seqs.front().absolutePath;
    } else {
        sequencerEditor_.NewClip("MainTimeline", 2.0, true);
    }

    // Workspace Layout Selection (User Decision A3):
    // Pure UI projects (no .ascene and no external engine host) default to the "ui" XAML/Script layout;
    // Scene/Hybrid projects restore layout.cfg or use "default" so Outliner & Schema Inspector are immediately accessible.
    {
        std::error_code ec;
        const auto projLayout = DefaultLayoutConfigPath();
        if (!std::filesystem::exists(projLayout, ec) || !RestoreDockLayout(projLayout)) {
            if (!HasExternalRuntimeConnected() && chosenScene == nullptr && chosenXaml != nullptr) {
                (void)ApplyLayoutPreset("ui");
                activeEditorMode_ = EditorContextMode::Xaml;
            } else {
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostResetDockLayout");
                }
                activeEditorMode_ = EditorContextMode::Scene;
            }
            layoutDirty_ = false;
        }
    }

    assetDb_.StartBackgroundWatcher();

    const std::string openedDocRelPath = chosenScene
        ? chosenScene->relativePath
        : (chosenXaml ? chosenXaml->relativePath : projectSettings_.startupScenePath);
    (void)autoSave_.BeginSession(
        assetDb_.ProjectRoot(),
        openedDocRelPath,
        transactionBus_.Revision(),
        transactionBus_.CurrentTopCommandId());

    AppendConsoleLog(ConsoleSeverity::Info, "Project", "Opened project: " + projectDir.filename().string() +
        " (" + std::to_string(schemaDoc_.NodeCount()) + " nodes, " +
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
    SyncKeybindingsToUi();
    SyncSceneViewportOverlaysToUi();
    SyncTilemapPaletteToUi();
    SyncOrientationCubeToUi();
    SyncUndoHistoryToUi();
    SyncValidationToUi();
    SyncAutoSaveToUi();
    RenderSceneViewportAndPublishTexture();
    RenderGameViewportAndPublishTexture();
    SyncGameViewportHudToUi();
    SyncStatusBarToUi();
    appHost_.StepFrame(0.016f, true);
    return true;
}

std::filesystem::path StudioWorkbenchSession::DefaultKeybindingsConfigPath() const {
    if (!assetDb_.ProjectRoot().empty()) {
        return assetDb_.ProjectRoot() / ".aerocache" / "keybindings.json";
    }
    return config_.studioRootDir / ".aerocache" / "keybindings.json";
}

bool StudioWorkbenchSession::LoadKeybindingsFromConfig() {
    std::error_code ec;
    const std::filesystem::path primary = DefaultKeybindingsConfigPath();
    if (std::filesystem::exists(primary, ec)) {
        const std::string text = ReadFileUtf8(primary);
        if (!text.empty() && keybindings_.ParseFromJson(text, nullptr)) {
            SyncKeybindingsToUi();
            return true;
        }
    }
    if (!assetDb_.ProjectRoot().empty()) {
        const std::filesystem::path fallback = config_.studioRootDir / ".aerocache" / "keybindings.json";
        if (std::filesystem::exists(fallback, ec)) {
            const std::string text = ReadFileUtf8(fallback);
            if (!text.empty() && keybindings_.ParseFromJson(text, nullptr)) {
                SyncKeybindingsToUi();
                return true;
            }
        }
    }
    return false;
}

bool StudioWorkbenchSession::SaveKeybindingsToConfig() const {
    const std::filesystem::path target = DefaultKeybindingsConfigPath();
    return WriteFileUtf8(target, keybindings_.SerializeToJson());
}

bool StudioWorkbenchSession::SetKeybindingPreset(KeybindingPreset preset, bool saveToDisk) {
    keybindings_.LoadPreset(preset);
    SyncKeybindingsToUi();
    if (saveToDisk) {
        (void)SaveKeybindingsToConfig();
    }
    SyncSceneViewportOverlaysToUi();
    SyncStatusBarToUi();
    return true;
}

void StudioWorkbenchSession::SyncKeybindingsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    const char* presetLabel = "UnityUe";
    if (keybindings_.ActivePreset() == KeybindingPreset::Godot) presetLabel = "Godot";
    else if (keybindings_.ActivePreset() == KeybindingPreset::Blender) presetLabel = "Blender";
    const std::string presetStr(presetLabel);
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostBeginKeybindings",
        {aero::UnifiedValue{aero::StringValue{std::string_view{presetStr}}}});
    for (const auto& [actKey, entry] : keybindings_.Entries()) {
        (void)actKey;
        const std::string chord = entry.chord.ToString();
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddKeybinding",
            {aero::UnifiedValue{aero::StringValue{std::string_view{entry.actionId}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{entry.context}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{chord}}},
             aero::UnifiedValue{static_cast<std::int64_t>(entry.chord.keyCode)},
             aero::UnifiedValue{static_cast<std::int64_t>(entry.chord.modifiers)}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitKeybindings");
}

void StudioWorkbenchSession::AppendConsoleLog(ConsoleSeverity severity, std::string source, std::string message) {
    ConsoleLogEntry entry{};
    entry.severity = severity;
    entry.source = std::move(source);
    entry.message = FlattenSingleLine(std::move(message));
    entry.frame = frameCounter_;
    consoleEntries_.push_back(entry);

    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj,
            "HostAppendConsoleEntry",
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
    const auto items = ActiveRuntimeBridge().DrainLogs();
    const char* src = HasExternalRuntimeConnected() ? "ExternalRuntime" : "UISandbox";
    for (const auto& item : items) {
        ConsoleSeverity sev = ConsoleSeverity::Info;
        if (item.severity >= 2) sev = ConsoleSeverity::Error;
        else if (item.severity == 1) sev = ConsoleSeverity::Warn;
        AppendConsoleLog(sev, src, item.message);
    }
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
        lastSyncedStatusText_.clear();
        lastSyncedGameBadge_.clear();
        hasSyncedGameHudOnce_ = false;
        SyncStatusBarToUi();
        SyncProfilerToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::ApplyLayoutPreset(std::string_view presetName) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;
    RedockAllShellPanes();
    aero::UnifiedValue okVal{};
    if (!appHost_.InvokeScriptMethod(
            rootObj, "HostApplyLayoutPreset",
            {aero::UnifiedValue{aero::StringValue{presetName}}},
            &okVal)) {
        return false;
    }
    bool ok = false;
    if (const auto* bp = std::get_if<bool>(&okVal)) {
        ok = *bp;
    }
    if (ok) {
        layoutDirty_ = true;
        AppendConsoleLog(ConsoleSeverity::Info, "Layout", "Applied layout preset: " + std::string(presetName));
        SyncStatusBarToUi();
    }
    return ok;
}

std::filesystem::path StudioWorkbenchSession::DefaultPreferencesConfigPath() const {
    if (!config_.preferencesPathOverride.empty()) {
        return config_.preferencesPathOverride;
    }
    if (!assetDb_.ProjectRoot().empty()) {
        return assetDb_.ProjectRoot() / ".aerocache" / "preferences.json";
    }
    return config_.studioRootDir / ".aerocache" / "preferences.json";
}

bool StudioWorkbenchSession::LoadPreferencesFromConfig() {
    std::error_code ec;
    const std::filesystem::path primary = DefaultPreferencesConfigPath();
    std::filesystem::path toLoad;
    if (std::filesystem::exists(primary, ec)) {
        toLoad = primary;
    } else if (config_.preferencesPathOverride.empty() && !assetDb_.ProjectRoot().empty()) {
        const std::filesystem::path globalFallback = config_.studioRootDir / ".aerocache" / "preferences.json";
        if (std::filesystem::exists(globalFallback, ec)) {
            toLoad = globalFallback;
        }
    }
    if (toLoad.empty()) {
        return false;
    }
    const std::string raw = ReadFileUtf8(toLoad);
    if (raw.empty()) return false;
    std::string parseError;
    const auto parsed = realscript::tooling::Json::parse(raw, parseError);
    if (!parsed.has_value() || !parsed->isObject()) {
        return false;
    }
    bool loadedAny = false;
    if (const auto* th = parsed->find("theme"); th && th->isString()) {
        const std::string val = th->stringValue();
        if (val == "DarkSlate" || val == "Midnight" || val == "Light" || val == "HighContrast") {
            activeThemeId_ = val;
            loadedAny = true;
        }
    }
    if (const auto* asEn = parsed->find("autoSaveEnabled"); asEn && asEn->isBool()) {
        autoSave_.SetEnabled(asEn->boolValue(true));
        loadedAny = true;
    }
    if (const auto* asInt = parsed->find("autoSaveIntervalSec"); asInt && asInt->isNumber()) {
        autoSave_.SetIntervalSeconds(asInt->numberValue(120.0));
        loadedAny = true;
    }
    return loadedAny;
}

bool StudioWorkbenchSession::SavePreferencesToConfig() const {
    realscript::tooling::Json::Object obj;
    obj["theme"] = realscript::tooling::Json(activeThemeId_);
    obj["language"] = realscript::tooling::Json(activeLanguageCode_);
    obj["autoSaveEnabled"] = realscript::tooling::Json(autoSave_.Config().enabled);
    obj["autoSaveIntervalSec"] = realscript::tooling::Json(autoSave_.Config().intervalSeconds);
    const std::filesystem::path target = DefaultPreferencesConfigPath();
    return WriteFileUtf8(target, realscript::tooling::Json(std::move(obj)).dump());
}

bool StudioWorkbenchSession::SetTheme(std::string_view themeId, bool saveToDisk) {
    std::string canonical;
    if (themeId == "DarkSlate" || themeId == "dark_slate" || themeId == "dark") canonical = "DarkSlate";
    else if (themeId == "Midnight" || themeId == "midnight") canonical = "Midnight";
    else if (themeId == "Light" || themeId == "light") canonical = "Light";
    else if (themeId == "HighContrast" || themeId == "high_contrast" || themeId == "hc") canonical = "HighContrast";
    else return false;

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;
    aero::UnifiedValue okVal{};
    if (!appHost_.InvokeScriptMethod(
            rootObj, "HostSetTheme",
            {aero::UnifiedValue{aero::StringValue{std::string_view{canonical}}}},
            &okVal)) {
        return false;
    }
    bool ok = false;
    if (const auto* bp = std::get_if<bool>(&okVal)) {
        ok = *bp;
    }
    if (ok) {
        activeThemeId_ = canonical;
        tearOff_.ApplyThemeToAllTearOffWindows(canonical);
        if (saveToDisk) {
            (void)SavePreferencesToConfig();
        }
        lastSyncedStatusText_.clear();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::TearOffShellPane(std::string_view paneId) {
    if (paneId.empty() || tearOff_.IsPaneTornOff(paneId)) {
        return false;
    }
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;

    aero::UnifiedValue canTearVal{};
    if (!appHost_.InvokeScriptMethod(
            rootObj, "HostCanTearOffPane",
            {aero::UnifiedValue{aero::StringValue{paneId}}},
            &canTearVal)) {
        return false;
    }
    bool knownPane = false;
    if (!canTearVal.tryGetBool(knownPane) || !knownPane) {
        return false;
    }

    aero::UnifiedValue titleVal{};
    std::string title = std::string(paneId);
    if (appHost_.InvokeScriptMethod(
            rootObj, "HostGetPaneTitle",
            {aero::UnifiedValue{aero::StringValue{paneId}}},
            &titleVal)) {
        std::string decoded;
        if (ReadUnifiedValueString(appHost_, titleVal, decoded) && !decoded.empty()) {
            title = decoded;
        }
    }

    TearOffPaneSpec spec{};
    spec.paneId = std::string(paneId);
    spec.title = "AeroStudio — " + title;
    spec.themeId = activeThemeId_;
    spec.languageCode = activeLanguageCode_;
    spec.flowDirection = (activeLanguageCode_ == "ar") ? "RightToLeft" : "LeftToRight";
    spec.width = 760u;
    spec.height = 540u;

    if (paneId == "script") {
        spec.kind = TearOffPaneKind::CodeEditor;
        spec.initialLanguage = "rs";
        aero::UnifiedValue bufVal{};
        if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
            (void)ReadUnifiedValueString(appHost_, bufVal, spec.initialText);
        }
    } else if (paneId == "viewport") {
        spec.kind = TearOffPaneKind::ViewportSurface;
        spec.textureUri = "viewport://tearoff_scene";
        spec.texWidth = std::max(64u, sceneViewportW_);
        spec.texHeight = std::max(64u, sceneViewportH_);
        spec.initialRgba = lastSceneTearOffRgba_;
    } else if (paneId == "game_viewport") {
        spec.kind = TearOffPaneKind::ViewportSurface;
        spec.textureUri = "viewport://tearoff_game";
        spec.texWidth = std::max(64u, gameViewportW_);
        spec.texHeight = std::max(64u, gameViewportH_);
        spec.initialRgba = lastGameTearOffRgba_;
    } else if (paneId == "inspector") {
        spec.kind = TearOffPaneKind::Inspector;
        const auto ids = EffectiveInspectorEntityIds();
        spec.summaryText = "Inspector (" + std::to_string(ids.size()) + " target(s))" +
            (inspectorLocked_ ? " [LOCKED]" : "");
    } else if (paneId == "outliner") {
        spec.kind = TearOffPaneKind::Outliner;
        spec.summaryText = "Outliner: " + schemaDoc_.GetDocumentName() +
            " (" + std::to_string(schemaDoc_.NodeCount()) + " nodes)";
    } else if (paneId == "assets") {
        spec.kind = TearOffPaneKind::Assets;
        spec.summaryText = "Content Drawer (" + std::to_string(assetDb_.AllAssets().size()) + " assets)";
    } else if (paneId == "console") {
        spec.kind = TearOffPaneKind::Console;
        spec.summaryText = "Console (" + std::to_string(consoleEntries_.size()) + " log entries)";
    } else if (paneId == "agraph") {
        spec.kind = TearOffPaneKind::VisualGraph;
        spec.summaryText = "Visual Graph Editor";
    } else if (paneId == "sequencer") {
        spec.kind = TearOffPaneKind::Sequencer;
        spec.summaryText = "Sequencer (" + sequencerEditor_.Clip().Name() + ")";
    } else if (paneId == "profiler") {
        spec.kind = TearOffPaneKind::Profiler;
        spec.summaryText = "Frame Profiler (" + std::to_string(profiler_.SnapshotCount()) + " snapshots)";
    } else if (paneId == "debugger") {
        spec.kind = TearOffPaneKind::Debugger;
        spec.summaryText = "Script Debugger";
    } else if (paneId == "xaml") {
        spec.kind = TearOffPaneKind::XamlDesigner;
        spec.summaryText = "XAML Split Designer";
    } else if (paneId == "history") {
        spec.kind = TearOffPaneKind::History;
        spec.summaryText = "Undo History (" + std::to_string(transactionBus_.UndoCount()) + " undo, " +
            std::to_string(transactionBus_.RedoCount()) + " redo)";
    } else if (paneId == "validator") {
        spec.kind = TearOffPaneKind::Validator;
        spec.summaryText = "Project Validator (" + std::to_string(lastValidationReport_.errorCount) + " errors, " +
            std::to_string(lastValidationReport_.warningCount) + " warnings)";
    } else if (paneId == "tilemap_palette") {
        spec.kind = TearOffPaneKind::TilemapPalette;
        spec.summaryText = "Tilemap Palette";
    } else {
        spec.kind = TearOffPaneKind::GenericShellPane;
    }

    std::string err;
    if (!tearOff_.TearOffPane(spec, &err)) {
        if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "TearOff", err);
        return false;
    }

    aero::UnifiedValue detachedVal{};
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostTearOffPane",
        {aero::UnifiedValue{aero::StringValue{paneId}}},
        &detachedVal);
    if (paneId == "script") {
        codePaneTornOff_ = true;
        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetTearOffState", {aero::UnifiedValue{true}});
    }
    layoutDirty_ = true;
    return true;
}

bool StudioWorkbenchSession::RedockShellPane(std::string_view paneId) {
    if (paneId.empty() || !tearOff_.IsPaneTornOff(paneId)) {
        return false;
    }
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    std::string latestCode;
    if (!tearOff_.RedockWindow(paneId, (paneId == "script" || paneId == "studio_code_tearoff") ? &latestCode : nullptr)) {
        return false;
    }
    if (rootObj.valid()) {
        if (paneId == "studio_code_tearoff") {
            codePaneTornOff_ = false;
            if (!latestCode.empty()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetScriptBuffer",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{latestCode}}}});
            }
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetTearOffState", {aero::UnifiedValue{false}});
            return true;
        }
        if (paneId == "script") {
            codePaneTornOff_ = false;
            if (!latestCode.empty()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetScriptBuffer",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{latestCode}}}});
            }
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetTearOffState", {aero::UnifiedValue{false}});
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostRedockPane",
            {aero::UnifiedValue{aero::StringValue{paneId}}});
    }
    layoutDirty_ = true;
    return true;
}

void StudioWorkbenchSession::RedockAllShellPanes() {
    const auto ids = tearOff_.TornOffPaneIds();
    for (const auto& id : ids) {
        (void)RedockShellPane(id);
    }
}

void StudioWorkbenchSession::SyncActiveTearOffWindows() {
    if (tearOff_.ActiveWindowCount() == 0u) return;
    if (tearOff_.IsPaneTornOff("viewport") && !lastSceneTearOffRgba_.empty()) {
        (void)tearOff_.UpdateTearOffViewportTexture(
            "viewport", sceneViewportW_, sceneViewportH_, lastSceneTearOffRgba_, "viewport://tearoff_scene");
    }
    if (tearOff_.IsPaneTornOff("game_viewport") && !lastGameTearOffRgba_.empty()) {
        (void)tearOff_.UpdateTearOffViewportTexture(
            "game_viewport", gameViewportW_, gameViewportH_, lastGameTearOffRgba_, "viewport://tearoff_game");
    }
    if ((frameCounter_ % 10u) == 0u) {
        if (tearOff_.IsPaneTornOff("inspector")) {
            const auto ids = EffectiveInspectorEntityIds();
            (void)tearOff_.UpdateTearOffSummary("inspector",
                "Inspector (" + std::to_string(ids.size()) + " target(s))" +
                (inspectorLocked_ ? " [LOCKED]" : ""));
        }
        if (tearOff_.IsPaneTornOff("outliner")) {
            (void)tearOff_.UpdateTearOffSummary("outliner",
                "Outliner: " + schemaDoc_.GetDocumentName() +
                " (" + std::to_string(schemaDoc_.NodeCount()) + " nodes)");
        }
    }
}

bool StudioWorkbenchSession::IsVisualNodeTreeVisible(aero::VisualNodeId nid) const noexcept {
    const aero::VisualNodeId worldRoot = appHost_.World().Root();
    if (!nid.IsValid() || !worldRoot.IsValid() || !appHost_.World().IsAlive(nid)) {
        return false;
    }
    aero::VisualNodeId cur = nid;
    aero::VisualNodeId lastValid{};
    for (int depth = 0; depth < 128 && cur.IsValid(); ++depth) {
        const aero::VisualNode* vn = appHost_.World().GetNode(cur);
        if (!vn || vn->layout.visibility != aero::Visibility::Visible) {
            return false;
        }
        lastValid = cur;
        cur = vn->parent;
    }
    return lastValid == worldRoot;
}

bool StudioWorkbenchSession::IsShellPaneVisible(std::string_view paneId) const noexcept {
    for (const auto& [nid, id] : paneRootNodes_) {
        if (id == paneId) {
            return IsVisualNodeTreeVisible(nid);
        }
    }
    return false;
}

bool StudioWorkbenchSession::HasContinuousDesktopActivity() const noexcept {
    if (ActiveRuntimeBridge().State() == bridge::RuntimeSessionState::Running ||
        sequencerEditor_.IsPlaying() ||
        xamlStoryboardPlaying_) {
        return true;
    }
    if (isCameraDragging_ ||
        activeGizmoAxis_ != StudioGizmoAxis::None ||
        marqueeActive_ ||
        (rightMouseHeld_ && (flyInputMask_ & 0x3Fu) != 0u)) {
        return true;
    }
    if (tearOff_.ActiveWindowCount() > 0u || xamlBoundsDirty_) {
        return true;
    }
    if (graphEditor_.Domain() == VisualGraphDomain::ShaderGraph && IsShellPaneVisible("agraph")) {
        return true;
    }
    return false;
}

void StudioWorkbenchSession::SyncStatusBarToUi() {
    if (lastSyncedHistoryRevision_ != transactionBus_.Revision()) {
        SyncUndoHistoryToUi();
    }
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& rt = ActiveRuntimeBridge();
    std::string modeStr = "EDIT MODE";
    if (rt.State() == bridge::RuntimeSessionState::Running) {
        modeStr = HasExternalRuntimeConnected() ? "PLAYING (EXTERNAL IPC)" : "PLAYING (UI SANDBOX)";
    } else if (rt.State() == bridge::RuntimeSessionState::Paused) {
        modeStr = "PAUSED";
    }

    const std::string gizmoStr = (gizmoMode_ == StudioGizmoMode::Translate)
        ? "Move"
        : ((gizmoMode_ == StudioGizmoMode::Rotate) ? "Rot" : "Scale");
    const std::string snapStr = gizmoSnapEnabled_ ? " [Snap]" : "";
    const std::string spaceStr = localGizmoSpace_ ? " [Local]" : " [World]";
    const std::string uiBackendStr(appHost_.ActiveBackendName());

    std::string vpBadge;
    if (HasExternalRuntimeConnected()) {
        const std::string projStr = cameraOrtho2D_ ? "2D Orthographic" : "3D Perspective";
        const std::string shadeStr = ShadingModeLabel(shadingMode_);
        const std::string shareStr = externalRuntimeBridge_->HasZeroCopyDxgiShare()
            ? "DXGI Shared Zero-Copy"
            : externalRuntimeBridge_->RemoteRhiBackend();
        vpBadge = projStr + " | " + shadeStr + " | " + modeStr + " | " + gizmoStr + snapStr + spaceStr + " | " + shareStr;
    } else {
        vpBadge = "Stage Backdrop | " + modeStr + " | UI: " + uiBackendStr;
    }

    const long dpiPercent = std::max(25L, std::lround(appHost_.WindowHost().DpiScale() * 100.0f));
    const std::string dirtyTag = IsActiveSceneDirty() ? "*" : "";
    const std::string docTitle = !activeXamlPath_.empty() && activeScenePath_.empty()
        ? activeXamlPath_.filename().string()
        : schemaDoc_.GetDocumentName();

    {
        bool xamlDirty = false;
        if (!activeXamlPath_.empty()) {
            const std::string xKey = activeXamlPath_.generic_string();
            const auto savedIt = xamlSavedBuffersByPath_.find(xKey);
            xamlDirty = (savedIt != xamlSavedBuffersByPath_.end())
                ? (xamlController_.SourceText() != savedIt->second)
                : IsActiveSceneDirty();
        }
        const std::string xamlDocName = activeXamlPath_.empty()
            ? std::string("(Unsaved XAML)")
            : (activeXamlPath_.filename().string() + (xamlDirty ? "*" : ""));
        const auto& xDom = xamlController_.Dom();
        const int xElemCount = static_cast<int>(xDom.ElementCount());
        const int xSelCount = static_cast<int>(xamlController_.SelectedElementIds().size());
        std::string xPrimarySel;
        if (xSelCount > 0) {
            const std::int32_t pId = xamlController_.KeyObjectElementId() >= 0
                ? xamlController_.KeyObjectElementId()
                : xamlController_.SelectedElementId();
            if (const auto* pEl = xDom.GetElement(pId)) {
                for (const auto& attr : pEl->attributes) {
                    if ((attr.rawName == "x:Name" || attr.localName == "Name") && !attr.value.empty()) {
                        xPrimarySel = "#" + attr.value;
                        break;
                    }
                }
                if (xPrimarySel.empty()) {
                    const std::string& t = pEl->localName.empty() ? pEl->rawName : pEl->localName;
                    xPrimarySel = "<" + t + ">";
                }
            }
        }
        const std::string xamlSummaryKey =
            xamlDocName + "|" + std::to_string(xElemCount) + "|" + std::to_string(xSelCount) + "|" + xPrimarySel;
        if (xamlSummaryKey != lastSyncedXamlStatusSummary_) {
            lastSyncedXamlStatusSummary_ = xamlSummaryKey;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlStatusSummary",
                {aero::UnifiedValue{aero::StringValue{std::string_view{xamlDocName}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(xElemCount)},
                 aero::UnifiedValue{static_cast<std::int64_t>(xSelCount)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{xPrimarySel}}}});
        }
    }

    const std::string status =
        "Doc: " + docTitle + dirtyTag +
        " | Nodes: " + std::to_string(schemaDoc_.NodeCount()) +
        " (Sel: " + std::to_string(selectedEntityIds_.size()) + ")" +
        " | Undo: " + std::to_string(transactionBus_.UndoCount()) +
        " | Assets: " + std::to_string(assetDb_.AllAssets().size()) +
        " | Lang: " + activeLanguageCode_ +
        " | Theme: " + activeThemeId_ +
        " | UI: " + uiBackendStr +
        " | DPI: " + std::to_string(dpiPercent) + "%";

    if (status != lastSyncedStatusText_ || modeStr != lastSyncedStatusMode_ || vpBadge != lastSyncedVpBadge_) {
        lastSyncedStatusText_ = status;
        lastSyncedStatusMode_ = modeStr;
        lastSyncedVpBadge_ = vpBadge;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetStatusAndMode",
            {aero::UnifiedValue{aero::StringValue{std::string_view{status}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{modeStr}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vpBadge}}}});
    }

    const auto agg = profiler_.ComputeStatsSummary(30u);
    const double avgFrameMs = (!config_.headless && agg.sampleCount > 0u)
        ? (agg.avgTotalCpuMs > 0.1 ? agg.avgTotalCpuMs : 0.1)
        : 16.6;
    const bool sleepingIdle = !config_.headless && !HasContinuousDesktopActivity() && appHost_.DesktopHost().CanSleepIdle();
    const int approxFps = sleepingIdle
        ? 60
        : static_cast<int>(std::clamp(std::lround(1000.0 / std::max(avgFrameMs, 1.0)), 1L, 999L));
    const std::string rhiShortTag = HasExternalRuntimeConnected()
        ? externalRuntimeBridge_->RemoteRhiBackend()
        : uiBackendStr;
    char perfBuf[160];
    std::snprintf(
        perfBuf,
        sizeof(perfBuf),
        "%s (%0.1f ms CPU) | GPU: %s | Snapshots: %zu | AOT: Ready",
        sleepingIdle ? "Idle 60 FPS" : (std::to_string(approxFps) + " FPS").c_str(),
        avgFrameMs,
        rhiShortTag.c_str(),
        profiler_.SnapshotCount());
    const std::string perfTelemetry(perfBuf);
    if (perfTelemetry != lastSyncedPerfTelemetry_) {
        lastSyncedPerfTelemetry_ = perfTelemetry;
        lastPerfTelemetryFrame_ = frameCounter_;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetStatusTelemetry",
            {aero::UnifiedValue{aero::StringValue{std::string_view{perfTelemetry}}}});
    }
}

void StudioWorkbenchSession::StepFrame(float dtSeconds) {
    ++frameCounter_;
    const auto t0 = std::chrono::steady_clock::now();
    PollBackgroundAssetChanges();
    (void)ProcessPendingUiMailbox();
    StepViewportCamera(dtSeconds);

    const std::uint64_t stopsBeforeTick = debuggerStopCount_;
    ActiveRuntimeBridge().Tick(dtSeconds);
    if (debuggerStopCount_ != stopsBeforeTick) {
        SyncDebuggerToUi();
        SyncStatusBarToUi();
    }
    DrainRuntimeDiagnosticsToConsole();

    if (sequencerEditor_.IsPlaying()) {
        (void)sequencerEditor_.Advance(
            static_cast<double>(dtSeconds),
            [this](std::uint64_t eid, std::string_view path, float val) {
                ApplyTimelineSampleToSchema(eid, path, val);
            });
    }

    if (xamlStoryboardPlaying_) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            aero::UnifiedValue keepPlayingVal{};
            if (appHost_.InvokeScriptMethod(
                    rootObj,
                    "HostStepXamlStoryboard",
                    {aero::UnifiedValue{aero::FloatValue{dtSeconds}}},
                    &keepPlayingVal)) {
                bool stillPlaying = false;
                if (keepPlayingVal.tryGetBool(stillPlaying) && !stillPlaying) {
                    xamlStoryboardPlaying_ = false;
                }
            }
        }
    }
    if (graphEditor_.Domain() == VisualGraphDomain::ShaderGraph && (config_.headless || IsShellPaneVisible("agraph"))) {
        RenderShaderPreviewAndPublishTexture();
    }
    const auto t1 = std::chrono::steady_clock::now();

    const float currentDpi = appHost_.WindowHost().DpiScale();
    if (std::fabs(currentDpi - lastObservedDpiScale_) > 1e-3f) {
        lastObservedDpiScale_ = currentDpi;
        SyncStatusBarToUi();
    }
    RenderSceneViewportIfNeeded(false);
    RenderGameViewportIfNeeded(false);
    const auto t2 = std::chrono::steady_clock::now();

    const bool forceSync = config_.headless || appHost_.WindowHost().NeedsInitialPresent();
    appHost_.StepFrame(dtSeconds, forceSync);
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
            RenderSceneViewportIfNeeded(resized);
            RenderGameViewportIfNeeded(resized);
        }
        appHost_.StepFrame(0.0f, forceSync);
    }
    SyncActiveTearOffWindows();
    tearOff_.StepAllTearOffWindows(dtSeconds);
    PollAndAutoRedockClosedTearOffWindows();
    UpdateMouseCursor();
    const auto t3 = std::chrono::steady_clock::now();

    FrameProfileSample prof{};
    prof.frameNumber = frameCounter_;
    prof.cpuSimMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    prof.cpuWorldRenderMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    prof.cpuUiRenderMs = std::chrono::duration<double, std::milli>(t3 - t2).count();
    profiler_.RecordFrameProfile(prof);

    if (gameStatsHudEnabled_ || (ActiveRuntimeBridge().IsRunning() && (frameCounter_ % 10u == 0u))) {
        SyncGameViewportHudToUi();
    }

    const bool allowAutoSave = !ActiveRuntimeBridge().IsRunning() &&
                               !assetDb_.IsInPrefabIsolation() &&
                               (!activeScenePath_.empty() || !activeXamlPath_.empty());
    std::filesystem::path autoSavedPath;
    if (autoSave_.Tick(
            static_cast<double>(dtSeconds),
            [this]() {
                return !activeScenePath_.empty() ? schemaDoc_.SerializeToText() : xamlController_.SourceText();
            },
            transactionBus_.Revision(),
            transactionBus_.CurrentTopCommandId(),
            allowAutoSave,
            &autoSavedPath,
            nullptr)) {
        AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Saved recovery snapshot: " + autoSavedPath.filename().string());
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
    }

    if (ActiveRuntimeBridge().IsRunning() && (frameCounter_ % 5u == 0u)) {
        std::string snapErr;
        if (!profiler_.CaptureDocumentSnapshot(schemaDoc_, frameCounter_, static_cast<double>(frameCounter_) / 60.0, &snapErr)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Profiler", snapErr);
        } else if (profiler_.SnapshotCount() > 0u) {
            currentRewindSnapshotIndex_ = profiler_.SnapshotCount() - 1u;
        }
    }
    if ((frameCounter_ % 10u == 0u) && (config_.headless || IsShellPaneVisible("profiler"))) {
        SyncProfilerToUi();
    }
    if (!config_.headless && (frameCounter_ - lastPerfTelemetryFrame_) >= 20u) {
        SyncStatusBarToUi();
    }
    if (sequencerEditor_.IsPlaying()) {
        SyncSequencerToUi();
    }
}

void StudioWorkbenchSession::UpdateMouseCursor(bool isBusy) {
    CursorResolveContext ctx{};
    ctx.isCameraDragging = isCameraDragging_;
    ctx.isGizmoDragging = (activeGizmoAxis_ != StudioGizmoAxis::None);
    ctx.hasHoveredGizmoAxis = (hoveredGizmoAxis_ != StudioGizmoAxis::None);
    ctx.isBusy = isBusy;
    currentCursorShape_ = cursorManager_.ResolveCursor(appHost_, ctx);
    if (!hasAppliedCursorOnce_ || currentCursorShape_ != lastAppliedCursorShape_) {
        hasAppliedCursorOnce_ = true;
        lastAppliedCursorShape_ = currentCursorShape_;
        cursorManager_.ApplyCursor(currentCursorShape_);
    }
}

void StudioWorkbenchSession::PollAndAutoRedockClosedTearOffWindows() {
    const auto closedIds = tearOff_.CollectCloseRequestedPaneIds();
    if (closedIds.empty()) return;
    for (const auto& id : closedIds) {
        (void)RedockShellPane(id);
    }
}

std::uint64_t StudioWorkbenchSession::RunDesktopLoop(std::uint64_t maxFrames) {
    appHost_.SetSimTickCallback(nullptr);

    struct ScopedLivePresentNoRetain {
        aero::IRenderContext* rc = nullptr;
        explicit ScopedLivePresentNoRetain(aero::IRenderContext* ctx) noexcept : rc(ctx) {
            if (rc) rc->SetRetainPresentedBackbuffer(false);
        }
        ~ScopedLivePresentNoRetain() noexcept {
            if (rc) rc->SetRetainPresentedBackbuffer(true);
        }
    } noRetainGuard(
        (!config_.headless && !appHost_.WindowHost().IsHeadless())
            ? appHost_.WindowHost().RenderContext()
            : nullptr);

    StepFrame(1.0f / 60.0f);
    SyncStatusBarToUi();
    appHost_.StepFrame(0.0f, true);

    std::uint64_t renderedFrames = 1u;
    auto lastStepClock = std::chrono::steady_clock::now();
    bool wasIdleSleeping = false;

    while (!appHost_.IsCloseRequested()) {
        if (maxFrames > 0u && renderedFrames >= maxFrames) {
            break;
        }

        const auto iterStart = std::chrono::steady_clock::now();
        const bool continuous = HasContinuousDesktopActivity() ||
                                !appHost_.DesktopHost().CanSleepIdle() ||
                                appHost_.World().HasAnyDirty() ||
                                appHost_.AnimEngine().HasActiveAnimations() ||
                                appHost_.WindowHost().NeedsInitialPresent();

        const std::uint64_t prevOsEvents = appHost_.WindowHost().Telemetry().osEventsTranslated;
        const std::uint32_t prevWinW = appHost_.WindowHost().Width();
        const std::uint32_t prevWinH = appHost_.WindowHost().Height();
        const float prevDpi = appHost_.WindowHost().DpiScale();

        const std::int32_t waitMs = (!continuous && maxFrames == 0u) ? 250 : 0;
        bool sleptIdle = false;
        if (!appHost_.WindowHost().PumpPlatformEvents(waitMs, &sleptIdle)) {
            break;
        }

        const auto afterPump = std::chrono::steady_clock::now();
        const bool osEventsArrived = (appHost_.WindowHost().Telemetry().osEventsTranslated != prevOsEvents);
        const bool winGeometryChanged =
            (appHost_.WindowHost().Width() != prevWinW) ||
            (appHost_.WindowHost().Height() != prevWinH) ||
            (std::fabs(appHost_.WindowHost().DpiScale() - prevDpi) > 1e-3f);

        if (!continuous && !osEventsArrived && !winGeometryChanged && maxFrames == 0u) {
            const float quietDt = std::clamp(
                std::chrono::duration<float>(afterPump - iterStart).count(), 0.0f, 1.0f);
            const std::uint64_t revBefore = transactionBus_.Revision();
            const std::size_t logsBefore = consoleEntries_.size();
            PollBackgroundAssetChanges();
            PollAndAutoRedockClosedTearOffWindows();
            const bool allowAutoSave =
                !ActiveRuntimeBridge().IsRunning() &&
                !assetDb_.IsInPrefabIsolation() &&
                (!activeScenePath_.empty() || !activeXamlPath_.empty());
            std::filesystem::path autoSavedPath;
            const bool didAutoSave = autoSave_.Tick(
                static_cast<double>(quietDt),
                [this]() {
                    return !activeScenePath_.empty() ? schemaDoc_.SerializeToText() : xamlController_.SourceText();
                },
                transactionBus_.Revision(),
                transactionBus_.CurrentTopCommandId(),
                allowAutoSave,
                &autoSavedPath,
                nullptr);
            if (didAutoSave) {
                AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Saved recovery snapshot: " + autoSavedPath.filename().string());
                SyncAutoSaveToUi();
                SyncStatusBarToUi();
            }
            const bool mailboxActed = ProcessPendingUiMailbox();
            if (!mailboxActed &&
                !didAutoSave &&
                transactionBus_.Revision() == revBefore &&
                consoleEntries_.size() == logsBefore &&
                !appHost_.World().HasAnyDirty() &&
                !appHost_.AnimEngine().HasActiveAnimations() &&
                !HasContinuousDesktopActivity()) {
                wasIdleSleeping = true;
                continue;
            }
        }

        float dt = 1.0f / 60.0f;
        if (!wasIdleSleeping) {
            dt = std::clamp(
                std::chrono::duration<float>(afterPump - lastStepClock).count(),
                0.001f,
                0.05f);
        }
        lastStepClock = afterPump;
        wasIdleSleeping = false;

        const std::uint64_t framesBefore = appHost_.WindowHost().Telemetry().framesRendered;
        StepFrame(dt);
        if (winGeometryChanged) {
            appHost_.StepFrame(0.0f, true);
        }
        ++renderedFrames;

        const bool hasLiveWin =
            !config_.headless &&
            appHost_.WindowHost().IsInitialized() &&
            !appHost_.WindowHost().IsHeadless();
        const bool pacedByHardwareVsync =
            hasLiveWin &&
            appHost_.WindowHost().RenderContext() != nullptr &&
            appHost_.WindowHost().Mode() != aero::NativeWindowMode::Win32GdiSoftware &&
            appHost_.WindowHost().Mode() != aero::NativeWindowMode::LinuxX11Software &&
            (appHost_.WindowHost().Telemetry().framesRendered > framesBefore);
        if (HasContinuousDesktopActivity() && !pacedByHardwareVsync && maxFrames == 0u && !appHost_.WindowHost().ShouldClose()) {
            const auto elapsed = std::chrono::steady_clock::now() - afterPump;
            if (elapsed < std::chrono::milliseconds(16)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(16) - elapsed);
            }
        }
    }
    return renderedFrames;
}

} // namespace aero_studio
