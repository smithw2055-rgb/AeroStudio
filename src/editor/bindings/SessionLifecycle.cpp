#include "SessionInternal.hpp"
#include "aero/host/IDisplaySurface.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "aero/runtime/AssemblyRuntimeRegistry.hpp"
#include "aero/motion/MotionVisualExtension.hpp"
#include "aero_studio/motion/MotionLiveEditSession.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>
#include <set>
#include <thread>
#include <vector>

namespace aero_studio {

using namespace detail;

namespace {

void DecodeUtf8CodePointsAboveAscii(std::string_view utf8, std::set<std::uint32_t>& outCps) {
    std::size_t i = 0u;
    while (i < utf8.size()) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        if (b0 < 0x80u) {
            ++i;
            continue;
        }
        std::uint32_t cp = 0u;
        std::size_t len = 1u;
        if ((b0 & 0xE0u) == 0xC0u && i + 1u < utf8.size()) {
            cp = (static_cast<std::uint32_t>(b0 & 0x1Fu) << 6u) |
                 static_cast<std::uint32_t>(static_cast<unsigned char>(utf8[i + 1u]) & 0x3Fu);
            len = 2u;
        } else if ((b0 & 0xF0u) == 0xE0u && i + 2u < utf8.size()) {
            cp = (static_cast<std::uint32_t>(b0 & 0x0Fu) << 12u) |
                 (static_cast<std::uint32_t>(static_cast<unsigned char>(utf8[i + 1u]) & 0x3Fu) << 6u) |
                 static_cast<std::uint32_t>(static_cast<unsigned char>(utf8[i + 2u]) & 0x3Fu);
            len = 3u;
        } else if ((b0 & 0xF8u) == 0xF0u && i + 3u < utf8.size()) {
            cp = (static_cast<std::uint32_t>(b0 & 0x07u) << 18u) |
                 (static_cast<std::uint32_t>(static_cast<unsigned char>(utf8[i + 1u]) & 0x3Fu) << 12u) |
                 (static_cast<std::uint32_t>(static_cast<unsigned char>(utf8[i + 2u]) & 0x3Fu) << 6u) |
                 static_cast<std::uint32_t>(static_cast<unsigned char>(utf8[i + 3u]) & 0x3Fu);
            len = 4u;
        }
        if (cp >= 0x80u && cp <= 0x10FFFFu) {
            outCps.insert(cp);
        }
        i += len;
    }
}

[[nodiscard]] std::string CanonicalCjkLangTag(std::string_view lang) {
    if (lang == "zh" || lang == "zh-CN" || lang == "zh_CN" || lang == "zh-Hans") return "zh";
    if (lang == "jp" || lang == "ja" || lang == "ja-JP" || lang == "ja_JP") return "jp";
    if (lang == "ar" || lang == "ar-SA" || lang == "ar_SA") return "ar";
    return {};
}

[[nodiscard]] bool IsEphemeralTestPathStr(std::string_view p) noexcept {
    std::string low(p);
    for (char& ch : low) {
        if (ch == '\\') ch = '/';
        else if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
    }
    return low.find("aerostudio_unified_e2e") != std::string::npos ||
           low.find("aerostudio_e2e_test") != std::string::npos;
}

void LoadStudioSystemFonts(
    aero::AeroAppHost& appHost,
    const WorkbenchConfig& config,
    std::string_view activeLang = {}) {
    if (!appHost.ResourceStore()) return;
    auto& fonts = appHost.ResourceStore()->Fonts();
    auto tryLoadPath = [&](const std::filesystem::path& p, const char* family, bool setDefault) -> bool {
        std::error_code ec;
        if (!p.empty() && std::filesystem::exists(p, ec)) {
            return fonts.LoadTrueTypeFontFromFile(p.generic_string(), family, setDefault, nullptr);
        }
        return false;
    };

    // Always load bundled SIL OFL UI & code fonts (Inter 400/500/600 + JetBrains Mono 400/600)
    bool hasBundledInter = false;
    if (!config.studioRootDir.empty()) {
        const std::filesystem::path fdir = config.studioRootDir / "resources" / "fonts";
        hasBundledInter = tryLoadPath(fdir / "Inter-Regular.ttf", "Inter", true);
        (void)tryLoadPath(fdir / "Inter-Medium.ttf", "Inter", false);
        (void)tryLoadPath(fdir / "Inter-SemiBold.ttf", "Inter", false);
        (void)tryLoadPath(fdir / "JetBrainsMono-Regular.ttf", "JetBrains Mono", false);
        (void)tryLoadPath(fdir / "JetBrainsMono-SemiBold.ttf", "JetBrains Mono", false);
    }

#ifdef _WIN32
    if (!config.loadSystemFonts) return;
    auto tryLoadFont = [&](const char* path, const char* family, bool setDefault) -> bool {
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            return fonts.LoadTrueTypeFontFromFile(path, family, setDefault, nullptr);
        }
        return false;
    };
    (void)tryLoadFont("C:/Windows/Fonts/segoeui.ttf", "Segoe UI", !hasBundledInter);
    (void)tryLoadFont("C:/Windows/Fonts/seguisb.ttf", "Segoe UI", false);
    (void)tryLoadFont("C:/Windows/Fonts/segoeuib.ttf", "Segoe UI", false);
    (void)tryLoadFont("C:/Windows/Fonts/seguisym.ttf", "Segoe UI Symbol", false);
    (void)tryLoadFont("C:/Windows/Fonts/CascadiaCode.ttf", "Cascadia Code", false);
    (void)tryLoadFont("C:/Windows/Fonts/CascadiaMono.ttf", "Cascadia Mono", false);
    (void)tryLoadFont("C:/Windows/Fonts/consola.ttf", "Consolas", false);
    (void)tryLoadFont("C:/Windows/Fonts/consolab.ttf", "Consolas", false);
    if (!fonts.HasFontFamily("JetBrains Mono")) {
        std::error_code fec;
        if (std::filesystem::exists("C:/Windows/Fonts/JetBrainsMono-Regular.ttf", fec)) {
            (void)tryLoadFont("C:/Windows/Fonts/JetBrainsMono-Regular.ttf", "JetBrains Mono", false);
        } else if (std::filesystem::exists("C:/Windows/Fonts/CascadiaMono.ttf", fec)) {
            (void)tryLoadFont("C:/Windows/Fonts/CascadiaMono.ttf", "JetBrains Mono", false);
        } else {
            (void)tryLoadFont("C:/Windows/Fonts/consola.ttf", "JetBrains Mono", false);
        }
    }
    const std::string cjkTag = CanonicalCjkLangTag(activeLang.empty() ? config.initialLanguage : activeLang);
    // Load one CJK fallback family once by default (~18.8 MB) instead of duplicating huge .ttc collections
    const bool loadedYaHei = tryLoadFont("C:/Windows/Fonts/msyh.ttc", "Microsoft YaHei UI", false);
    if (cjkTag == "zh") {
        (void)tryLoadFont("C:/Windows/Fonts/msyhbd.ttc", "Microsoft YaHei UI", false);
    }
    if (!loadedYaHei) {
        (void)tryLoadFont("C:/Windows/Fonts/simhei.ttf", "SimHei", false);
    }
    (void)tryLoadFont("C:/Windows/Fonts/tahoma.ttf", "Tahoma", false);
    (void)tryLoadFont("C:/Windows/Fonts/arial.ttf", "Arial", false);
#endif
}

void PrepackLanguageCjkGlyphs(
    aero::AeroAppHost& appHost,
    const WorkbenchConfig& config,
    std::string_view lang,
    bool resetCustomFontsFirst) {
    if (!appHost.ResourceStore()) return;
    const std::string tag = CanonicalCjkLangTag(lang);
    if (tag.empty()) return;
    if (resetCustomFontsFirst) {
        auto& fonts = appHost.ResourceStore()->Fonts();
        fonts.ClearCustomFonts();
        LoadStudioSystemFonts(appHost, config, tag);
    }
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
      motionEditor_(transactionBus_),
      profiler_(600u),
      tearOff_(config.stdlibDllPath, config.studioRootDir / ".aerocache", config.headless, config.enableHighDpi, config.dpiScale, ResolveRequestedUiBackend(config)),
      packager_(assetDb_),
      projectHub_(config.headless ? std::filesystem::path{} : config.studioRootDir / ".aerocache" / "hub") {
    schemaDoc_.SetCardActionHook([this](std::uint64_t nodeId, std::string_view cardId, std::string_view actionId) -> bool {
        (void)cardId;
        if (actionId == "BakeNavMesh") {
            return ExecuteCommand("bake_navmesh_3d");
        }
        if (actionId == "AlignWithView") {
            EditorCommandPayload pl{};
            pl.entityId = nodeId;
            return ExecuteCommand("align_camera_with_view", pl);
        }
        return false;
    });

    // Live patch hook forwards Master Schema DOM edits to Slave External Engine Host when connected.
    // Fast-paths POD fields over the Lock-Free Shared-Memory SPSC RingBuffer (O(1) binary memcpy)
    // and falls back to Named Pipe JSON-RPC for variable-length strings / asset refs.
    schemaDoc_.SetLivePatchHook([this](std::uint64_t nodeId, std::string_view fullPath, std::string_view value) {
        if (!HasExternalRuntimeConnected()) return;
        if (externalRuntimeBridge_->HasSharedMemoryRing()) {
            const std::size_t slash = fullPath.find('/');
            if (slash != std::string_view::npos) {
                const std::string_view cardId = fullPath.substr(0, slash);
                const std::string_view fieldPath = fullPath.substr(slash + 1u);
                if (const auto* schema = schemaRegistry_.FindSchema(cardId); schema && schema->typeHash != 0u) {
                    auto parseCsvFloats = [](std::string_view sv, float* outFloats, std::size_t maxCount) -> std::size_t {
                        std::size_t count = 0u;
                        std::size_t pos = 0u;
                        while (pos < sv.size() && count < maxCount) {
                            while (pos < sv.size() && (sv[pos] == ' ' || sv[pos] == ',')) ++pos;
                            if (pos >= sv.size()) break;
                            std::size_t end = pos;
                            while (end < sv.size() && sv[end] != ',' && sv[end] != ' ') ++end;
                            const std::string tok(sv.substr(pos, end - pos));
                            outFloats[count++] = static_cast<float>(std::strtod(tok.c_str(), nullptr));
                            pos = end;
                        }
                        return count;
                    };
                    for (const auto& f : schema->fields) {
                        if (f.path == fieldPath && f.byteSize > 0u) {
                            bool sentBin = false;
                            if (f.kind == bridge::FieldKind::Bool && f.byteSize == 1u) {
                                const std::uint8_t b = (value == "true" || value == "1") ? 1u : 0u;
                                sentBin = externalRuntimeBridge_->SyncPatchBinaryField(nodeId, schema->typeHash, f.byteOffset, &b, 1u);
                            } else if (f.kind == bridge::FieldKind::Int && f.byteSize == 4u) {
                                const std::int32_t iv = static_cast<std::int32_t>(std::strtoll(std::string(value).c_str(), nullptr, 10));
                                sentBin = externalRuntimeBridge_->SyncPatchBinaryField(nodeId, schema->typeHash, f.byteOffset, &iv, 4u);
                            } else if (f.kind == bridge::FieldKind::Float && f.byteSize == 4u) {
                                const float fv = static_cast<float>(std::strtod(std::string(value).c_str(), nullptr));
                                sentBin = externalRuntimeBridge_->SyncPatchBinaryField(nodeId, schema->typeHash, f.byteOffset, &fv, 4u);
                            } else if (f.kind == bridge::FieldKind::Vector2 && f.byteSize == 8u) {
                                float v[2]{0.0f, 0.0f};
                                if (parseCsvFloats(value, v, 2u) >= 2u) {
                                    sentBin = externalRuntimeBridge_->SyncPatchBinaryField(nodeId, schema->typeHash, f.byteOffset, v, 8u);
                                }
                            } else if (f.kind == bridge::FieldKind::Vector3 && f.byteSize == 12u) {
                                float v[3]{0.0f, 0.0f, 0.0f};
                                if (parseCsvFloats(value, v, 3u) >= 3u) {
                                    sentBin = externalRuntimeBridge_->SyncPatchBinaryField(nodeId, schema->typeHash, f.byteOffset, v, 12u);
                                }
                            }
                            if (sentBin) return;
                            break;
                        }
                        // Also support scalar sub-component edits like Transform/Position.X -> +0/+4/+8 offset
                        if (f.kind == bridge::FieldKind::Vector3 && f.byteSize == 12u &&
                            fieldPath.size() == f.path.size() + 2u &&
                            fieldPath.rfind(f.path, 0) == 0 && fieldPath[f.path.size()] == '.') {
                            const char comp = fieldPath.back();
                            std::uint16_t subOff = 0xFFFFu;
                            if (comp == 'X' || comp == 'x') subOff = f.byteOffset;
                            else if (comp == 'Y' || comp == 'y') subOff = static_cast<std::uint16_t>(f.byteOffset + 4u);
                            else if (comp == 'Z' || comp == 'z') subOff = static_cast<std::uint16_t>(f.byteOffset + 8u);
                            if (subOff != 0xFFFFu) {
                                const float fv = static_cast<float>(std::strtod(std::string(value).c_str(), nullptr));
                                if (externalRuntimeBridge_->SyncPatchBinaryField(nodeId, schema->typeHash, subOff, &fv, 4u)) {
                                    return;
                                }
                            }
                        }
                    }
                }
            }
        }
        (void)externalRuntimeBridge_->SyncPatchProperty(nodeId, fullPath, value);
    });

    langBridge_.InjectAmbientStubText(uiPreviewRunner_->AmbientScriptStubs());
    if (!config.stdlibDllPath.empty()) {
        langBridge_.SetUiStdlibDllPath(config.stdlibDllPath.generic_string());
    }
    if (config.studioRootDir != std::filesystem::path(AEROSTUDIO_ROOT_DIR)) {
        xamlLanguageService_.RebuildSchema(AEROGUI_STDLIB_DIR, config.studioRootDir, {});
    }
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
            std::string ext = ToUtf8GenericStr(U8Path(pathStr).extension());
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
            if (targetKind == DragDropTargetKind::SequencerTimeline) {
                if (activeSequencerPath_.empty() || activeDocumentRelPath_ != RelativeProjectPath(activeSequencerPath_)) {
                    outRejectReason = "Open a scene Sequencer clip to add tracks";
                    return false;
                }
                if (payload.entityIds.size() != 1u || !schemaDoc_.NodeExists(payload.entityIds.front())) {
                    outRejectReason = "Select one existing scene entity";
                    return false;
                }
                return true;
            }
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
                const std::string fileName = ToUtf8GenericStr(U8Path(firstAsset).filename());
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
    if (xamlValidationJob_.valid()) {
        (void)xamlValidationJob_.get();
    }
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
        appHost_.RootScriptObject().valid()) {
        (void)SaveDockLayout();
    }
    assetDb_.StopBackgroundWatcher();
    sceneViewportNodeId_ = aero::VisualNodeId{};
    motionViewportNodeId_ = aero::VisualNodeId{};
    gameViewportNodeId_ = aero::VisualNodeId{};
    gameViewportStageNodeId_ = aero::VisualNodeId{};
    sequencerViewportNodeId_ = aero::VisualNodeId{};
    xamlPreviewSurfaceNodeId_ = aero::VisualNodeId{};
    xamlInlinePreviewActive_ = false;
    xamlCanvasHostNodeId_ = aero::VisualNodeId{};
    xamlBackdropImageNodeId_ = aero::VisualNodeId{};
    cameraPipImageNodeId_ = aero::VisualNodeId{};
    paneRootNodes_.clear();
    UnregisterCachedAssetThumbnails();
    appHost_.UnregisterExternalViewportTexture("viewport://scene_main");
    appHost_.UnregisterExternalViewportTexture("viewport://motion_main");
    appHost_.UnregisterExternalViewportTexture("viewport://game_main");
    appHost_.UnregisterExternalViewportTexture("viewport://xaml_preview");
    appHost_.UnregisterExternalViewportTexture("viewport://sequencer_main");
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

std::filesystem::path StudioWorkbenchSession::DiscoverOfficialRuntimeHostExe(
    const std::filesystem::path& studioRootDir) {
    std::vector<std::filesystem::path> candidates;
#ifdef _WIN32
    wchar_t modPathW[1024]{};
    if (GetModuleFileNameW(nullptr, modPathW, 1023) > 0) {
        const std::filesystem::path exeDir = std::filesystem::path(modPathW).parent_path();
        candidates.push_back(exeDir / "aero_runtime_host.exe");
        candidates.push_back(exeDir / "bin" / "aero_runtime_host.exe");
    }
#endif
#ifdef AEROSTUDIO_ENGINE_PACKAGE_DIR
    // Installed sibling hosts keep priority. Do not silently mix a custom
    // Engine SDK with a stale host from a different checkout/build.
    const auto engineDir = std::filesystem::path(AEROSTUDIO_ENGINE_PACKAGE_DIR);
    candidates.push_back(engineDir / AEROSTUDIO_ENGINE_CONFIG / "aero_runtime_host.exe");
    candidates.push_back(engineDir / "Release" / "aero_runtime_host.exe");
    candidates.push_back(engineDir / "aero_runtime_host.exe");
#endif
    if (!studioRootDir.empty()) {
        candidates.push_back(studioRootDir / "bin" / "aero_runtime_host.exe");
        candidates.push_back(studioRootDir / "build" / "Release" / "aero_runtime_host.exe");
        const auto parent = studioRootDir.parent_path();
        if (!parent.empty()) {
            candidates.push_back(parent / "AeroEngine" / "build" / "Release" / "aero_runtime_host.exe");
            candidates.push_back(parent / "AeroEngine" / "build" / "Debug" / "aero_runtime_host.exe");
            candidates.push_back(parent / "AeroEngine" / "build_unified_e2e" / "Release" / "aero_runtime_host.exe");
        }
    }
    candidates.emplace_back("C:/Projects/AeroEngine/build/Release/aero_runtime_host.exe");
    candidates.emplace_back("C:/Projects/AeroEngine/build/Debug/aero_runtime_host.exe");
    std::error_code ec;
    for (const auto& c : candidates) {
        if (!c.empty() && std::filesystem::exists(c, ec) && std::filesystem::is_regular_file(c, ec)) {
            return c;
        }
    }
    return {};
}

bool StudioWorkbenchSession::ProjectUsesExternalRuntime() const {
    return projectSettings_.HasExternalRuntimeHost() ||
        projectSettings_.defaultRenderMode == "2D" || projectSettings_.defaultRenderMode == "3D" ||
        projectSettings_.HasCapability("scene2d") || projectSettings_.HasCapability("scene3d");
}

bool StudioWorkbenchSession::EnsureProjectRuntimeHost(std::string* outError) {
    if (HasExternalRuntimeConnected()) return true;
    if (!ProjectUsesExternalRuntime()) return false;

    std::filesystem::path hostExe;
    std::string hostArgs;
    if (projectSettings_.HasExternalRuntimeHost()) {
        hostExe = U8Path(projectSettings_.runtimeExecutable);
        if (!hostExe.is_absolute()) hostExe = assetDb_.ProjectRoot() / hostExe;
        hostArgs = projectSettings_.runtimeArgs;
        // Security gate: opening an untrusted project.aeroproj must not silently execute
        // arbitrary OS binaries (e.g. cmd.exe / powershell.exe) or control-char arguments.
        const char* allowUntrusted = std::getenv("AEROSTUDIO_ALLOW_UNTRUSTED_RUNTIME");
        const bool trustedOverride = (allowUntrusted != nullptr && std::string_view(allowUntrusted) == "1");
        std::string stemLower = ToUtf8GenericStr(hostExe.stem());
        for (char& ch : stemLower) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        const bool knownHostName =
            stemLower == "aero_runtime_host" ||
            stemLower == "aero_engine_host" ||
            stemLower == "aero_player";
        const bool badArgs = hostArgs.find('\n') != std::string::npos ||
                             hostArgs.find('\r') != std::string::npos ||
                             hostArgs.find('\0') != std::string::npos;
        if ((!trustedOverride && !knownHostName) || badArgs) {
            if (outError) {
                *outError = "Blocked untrusted project runtimeExecutable/runtimeArgs (" +
                    ToUtf8GenericStr(hostExe) + "). Set AEROSTUDIO_ALLOW_UNTRUSTED_RUNTIME=1 to override.";
            }
            return false;
        }
    } else if (config_.autoSpawnEngineDaemon &&
               (!config_.headless || config_.forceAutoSpawnInHeadless || config_.allowRuntimeHostInHeadless)) {
        hostExe = DiscoverOfficialRuntimeHostExe(config_.studioRootDir);
    }

    std::error_code ec;
    if (hostExe.empty() || !std::filesystem::is_regular_file(hostExe, ec)) {
        if (outError) *outError = hostExe.empty()
            ? "No AeroEngine runtime host found. Configure runtimeExecutable or install aero_runtime_host."
            : "Runtime host executable not found: " + ToUtf8GenericStr(hostExe);
        return false;
    }
    return ConnectExternalRuntimeHost(hostExe, hostArgs, outError);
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
    lastExternalFrameCache_ = {};
    lastExternalFramePollFrame_.reset();
    externalViewportUsesGameSize_ = false;
    lastPublishedSceneRevision_ = 0u;
    lastPublishedGameRevision_ = 0u;
    lastPublishedSequencerRevision_ = 0u;
    lastSyncedTelemetryPillKey_.clear();
    lastObservedCrashRecoveryCount_ = 0u;
    sceneViewportW_ = 0u;
    sceneViewportH_ = 0u;
    if (!activeScenePath_.empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeScenePath_, assetDb_.ProjectRoot(), ec);
        (void)externalRuntimeBridge_->SyncLoadScene(!ec ? ToUtf8GenericStr(rel) : schemaDoc_.SerializeToText(), static_cast<bool>(ec));
    }
    SyncEditorCameraToExternalHost();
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
    lastExternalFrameCache_ = {};
    lastExternalFramePollFrame_.reset();
    externalViewportUsesGameSize_ = false;
    lastPublishedSceneRevision_ = 0u;
    lastPublishedGameRevision_ = 0u;
    lastPublishedSequencerRevision_ = 0u;
    lastSyncedTelemetryPillKey_.clear();
    lastObservedCrashRecoveryCount_ = 0u;
    sceneViewportW_ = 0u;
    sceneViewportH_ = 0u;
    SyncEditorCameraToExternalHost();
    RenderSceneViewportAndPublishTexture();
    SyncInspectorToUi();
    SyncStatusBarToUi();
    AppendConsoleLog(ConsoleSeverity::Info, "RuntimeBridge",
        "Attached to external engine pipe: " + std::string(pipeName));
    return true;
}

void StudioWorkbenchSession::DisconnectExternalRuntimeHost() noexcept {
    if (externalRuntimeBridge_) {
        pendingExternalPlayStop_.reset();
        if (externalRuntimeBridge_->IsStartingPlay()) {
            prePlaySceneText_.clear();
            resyncSceneAfterPlay_ = false;
        }
        externalRuntimeBridge_->DisconnectAndTerminate();
        externalRuntimeBridge_.reset();
        lastExternalFrameCache_ = {};
        lastExternalFramePollFrame_.reset();
        externalViewportUsesGameSize_ = false;
        lastPublishedSceneRevision_ = 0u;
        lastPublishedGameRevision_ = 0u;
        lastPublishedSequencerRevision_ = 0u;
        lastSyncedTelemetryPillKey_.clear();
        sceneViewportW_ = 0u;
        sceneViewportH_ = 0u;
    }
}

bool StudioWorkbenchSession::InitializeUI(std::string* outError) {
    sceneViewportNodeId_ = aero::VisualNodeId{};
    motionViewportNodeId_ = aero::VisualNodeId{};
    gameViewportNodeId_ = aero::VisualNodeId{};
    gameViewportStageNodeId_ = aero::VisualNodeId{};
    sequencerViewportNodeId_ = aero::VisualNodeId{};
    xamlPreviewSurfaceNodeId_ = aero::VisualNodeId{};
    xamlInlinePreviewActive_ = false;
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

    LoadStudioSystemFonts(appHost_, config_);
    if (!CanonicalCjkLangTag(config_.initialLanguage).empty()) {
        PrepackLanguageCjkGlyphs(appHost_, config_, config_.initialLanguage, false);
    }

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
    lastAppliedShellThemeId_ = "DarkSlate";
    lastAppliedLayoutPreset_.clear();
    cursorManager_.RebuildTypeMap(appHost_);

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    sceneViewportNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "SceneViewport");
    motionViewportNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "MotionViewport");
    gameViewportNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "GameViewport");
    gameViewportStageNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "GameViewportStage");
    sequencerViewportNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "SequencerViewport");
    xamlPreviewSurfaceNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlInlinePreviewSurface");
    xamlCanvasHostNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlLiveCanvasHost");
    xamlBackdropImageNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "_xaml3DBackdropImage");
    cameraPipImageNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "CameraPipImage");
    paneRootNodes_.clear();
    static constexpr const char* kPaneRoots[][2] = {
        {"PaneRootHierarchy", "hierarchy"},
        {"PaneRootProject", "project"},
        {"PaneRootDocumentStage", "document_stage"},
        {"PaneRootInspector", "inspector"},
        {"PaneRootAnimation", "animation"},
        {"PaneRootDiagnostics", "diagnostics"},
        {"PaneRootProfiler", "profiler"},
        {"PaneRootDebugger", "debugger"},
        // Stage / Compatibility sub-roots
        {"PaneRootViewport", "viewport"},
        {"PaneRootAssetStage", "asset_stage"},
        {"PaneRootMotionStage", "motion"},
        {"PaneRootSequencerStage", "sequencer_stage"},
        {"PaneRootGameViewport", "game_viewport"},
        {"PaneRootOutliner", "outliner"},
        {"PaneRootAssets", "assets"},
        {"PaneRootConsole", "console"},
        {"PaneRootScript", "script"},
        {"PaneRootXaml", "xaml"},
        {"PaneRootGraph", "agraph"},
        {"PaneRootSequencer", "sequencer"},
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
    if (config_.themeExplicitlySet && !config_.initialTheme.empty()) {
        activeThemeId_ = config_.initialTheme;
    }
    (void)SetTheme(activeThemeId_, /*saveToDisk=*/false);

    // Default 5-slot unified workbench layout
    (void)ApplyLayoutPreset("default");
    activeEditorMode_ = EditorContextMode::Scene;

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
    RenderSceneViewportAndPublishTexture();
    RenderGameViewportAndPublishTexture();
    RenderSequencerViewportIfNeeded(true);
    SyncStatusBarToUi();
    appHost_.StepFrame(0.016f, true);
    return true;
}

namespace {
template<class Work, class Pulse>
auto RunProjectIo(Work work, Pulse pulse) {
    auto job = std::async(std::launch::async, std::move(work));
    while (job.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready) {
        pulse();
    }
    return job.get();
}

struct PreparedProjectSwitch {
    std::filesystem::path folder;
    std::unique_ptr<AssetDatabase> assets;
    std::string error;
};
} // namespace

bool StudioWorkbenchSession::QueueProjectSwitch(std::filesystem::path target) {
    if (target.empty() || projectSwitchRunning_ || pendingProjectSwitch_) return false;
    pendingProjectSwitch_ = std::move(target);
    UpdateProjectSwitchOverlay(1, ToUtf8GenericStr(pendingProjectSwitch_->filename()));
    return true;
}

void StudioWorkbenchSession::UpdateProjectSwitchOverlay(int phase, std::string_view detail) {
    (void)InvokeShellMethod(appHost_, "HostSetProjectSwitchOverlay",
        {aero::UnifiedValue{static_cast<std::int64_t>(phase)},
         aero::UnifiedValue{aero::StringValue{detail}}});
}

void StudioWorkbenchSession::PulseProjectSwitchUi() {
    // Pump and draw only the already-mounted workbench and its scrim. Do not
    // re-enter StepFrame, the project watcher, simulation, or command dispatch.
    if (!config_.headless) (void)appHost_.WindowHost().PumpPlatformEvents(0, nullptr);
    appHost_.StepFrame(0.016f, true);
    (void)InvokeShellMethod(appHost_, "HostClearQueuedCommands");
}

void StudioWorkbenchSession::ProcessPendingProjectSwitch() {
    if (!pendingProjectSwitch_ || projectSwitchRunning_) return;
    auto target = std::move(*pendingProjectSwitch_);
    pendingProjectSwitch_.reset();
    projectSwitchRunning_ = true;
    struct ResetBusy { bool& busy; ~ResetBusy() { busy = false; } } reset{projectSwitchRunning_};
    const auto previous = assetDb_.ProjectRoot();
    const auto detail = ToUtf8GenericStr(target.filename());
    auto pulse = [this] { PulseProjectSwitchUi(); };
    pulse(); // Present the in-window overlay before the scan can start.
    bool ok = false;
    bool attemptedInstall = false;
    std::string error;
    try {
        auto prepared = RunProjectIo([target = std::move(target), extensions = assetDb_.CustomExtensions()] {
            PreparedProjectSwitch out;
            std::error_code ec;
            const bool isFile = std::filesystem::is_regular_file(target, ec);
            out.folder = isFile ? target.parent_path() : target;
            const auto manifest = ProjectHubService::FindProjectManifest(out.folder);
            if (manifest.empty() || (isFile && !std::filesystem::equivalent(target, manifest, ec))) {
                out.error = "Choose a folder containing a single .aeroproj project.";
                return out;
            }
            ProjectSettings settings;
            if (!settings.LoadFromFile(manifest, &out.error)) return out;
            out.assets = std::make_unique<AssetDatabase>();
            for (const auto& [ext, importer] : extensions) out.assets->RegisterCustomExtension(ext, importer);
            if (!out.assets->OpenProjectRoot(out.folder, &out.error)) out.assets.reset();
            return out;
        }, pulse);
        error = std::move(prepared.error);
        if (prepared.assets && !appHost_.IsCloseRequested()) {
            UpdateProjectSwitchOverlay(2, detail);
            pulse();
            attemptedInstall = true;
            ok = OpenProjectImpl(prepared.folder, &error, prepared.assets.get());
            if (ok) {
                // The Editor and Viewport are attached. Present once with the
                // scrim still up, then leave the ready project visible.
                RenderSceneViewportAndPublishTexture();
                pulse();
            }
        }
    } catch (const std::exception& e) {
        error = e.what();
    }
    if (!ok && attemptedInstall && !previous.empty() && !appHost_.IsCloseRequested()) {
        std::string ignored;
        (void)OpenProjectImpl(previous, &ignored, nullptr); // Previous project was clean.
    }
    UpdateProjectSwitchOverlay(0, "");
    if (!ok && !appHost_.IsCloseRequested()) {
        if (error.empty()) error = "Could not open the selected project.";
        AppendConsoleLog(ConsoleSeverity::Error, "ProjectHub", error);
        SyncProjectHubToUi();
        (void)InvokeShellMethod(appHost_, "HostOpenProjectHub",
            {aero::UnifiedValue{assetDb_.ProjectRoot().empty()}});
        (void)InvokeShellMethod(appHost_, "HostSetProjectHubStatus",
            {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{error}}}});
    }
}

bool StudioWorkbenchSession::OpenProject(const std::filesystem::path& projectDir, std::string* outError) {
    return OpenProjectImpl(projectDir, outError, nullptr);
}

bool StudioWorkbenchSession::OpenProjectImpl(const std::filesystem::path& projectDir, std::string* outError,
                                             AssetDatabase* preparedAssets) {
    pluginRegistry_.Clear();
    autoSave_.ShutdownCleanly();
    RedockAllShellPanes();
    debugger_.StopDapServer();
    debugger_.DetachFromScriptRuntime();
    DisconnectExternalRuntimeHost();
    if (uiPreviewRunner_) {
        uiPreviewRunner_->Stop(false);
    }
    xamlInlinePreviewActive_ = false;
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlInlinePreviewMode", {aero::UnifiedValue{false}});
    }
    assetDb_.StopBackgroundWatcher();
    sceneSelectionUiFrame_ = 0u;
    UnregisterCachedAssetThumbnails();
    if (preparedAssets) {
        assetDb_.AdoptPreparedWorkspace(*preparedAssets);
    } else if (!assetDb_.OpenProjectRoot(projectDir, outError)) {
        return false;
    }
    pluginRegistry_.SetRoots(config_.studioRootDir, assetDb_.ProjectRoot());

    schemaRegistry_.RegisterDefaults();
    schemaDoc_.ReplaceAllNodes({});
    activeScenePath_.clear();
    preIsolationScenePath_.clear();
    preIsolationSavedSceneContent_.clear();
    preIsolationSceneWasDirty_ = false;
    CaptureSavedSceneContent();

    transactionBus_.Clear();
    lastSyncedHistoryRevision_ = ~0ull;
    lastSyncedTabRevision_ = ~0ull;
    lastValidationReport_ = ValidationReport{};
    ClearViewportNavState();
    cameraOrtho2D_ = false;
    cameraOrthoHalfHeight_ = 6.0f;
    drawWorldGrid_ = true;
    navMeshGizmosEnabled_ = false;
    bakedNavMeshCellCount_ = 0u;
    bakedNavMeshCellCenters_.clear();
    bakedNavMeshCellSize_ = 1.0f;
    cameraBookmarks_.fill(CameraBookmark{});
    (void)LoadKeybindingsFromConfig();
    if (LoadPreferencesFromConfig()) {
        if (config_.themeExplicitlySet && !config_.initialTheme.empty()) {
            activeThemeId_ = config_.initialTheme;
        }
        (void)SetTheme(activeThemeId_, /*saveToDisk=*/false);
    }

    langBridge_.ResetProjectSources();
    openScriptTabs_.clear();
    scriptBuffersByPath_.clear();
    scriptSavedBuffersByPath_.clear();
    activeScriptPath_.clear();
    openXamlTabs_.clear();
    xamlBuffersByPath_.clear();
    xamlSavedBuffersByPath_.clear();
    activeXamlPath_.clear();
    xamlLiveSampleOverrides_.clear();
    xamlDatasetDrafts_.clear();
    xamlLocalePreviews_.clear();
    openDocumentTabs_.clear();
    activeDocumentRelPath_.clear();
    breadcrumbStack_.clear();
    suppressingBreadcrumbReset_ = false;
    xamlLiveBackdropEnabled_ = false;
    activeDesignDataPreset_ = "Default";
    motionSavedPreviewInputs_.clear();
    companionSplitActive_ = false;
    companionScriptPath_.clear();
    motionInputBindings_.clear();
    motionEventBindings_.clear();
    capturedHudBackdropRgba_.clear();
    capturedHudBackdropW_ = 0u;
    capturedHudBackdropH_ = 0u;
    lastSceneTearOffW_ = 0u;
    lastSceneTearOffH_ = 0u;
    splitGameViewEnabled_ = false;
    tilemapDrawerOpen_ = false;
    tilemapBrushEnabled_ = false;
    activePreviewVsmGroup_.clear();
    activePreviewVsmState_.clear();
    activePreviewVsmGroupStates_.clear();
    xamlTemplateReturns_.clear();
    xamlAuthoringResourceStoryboard_.clear();
    xamlController_.ExitIsolationScope();
    lastSyncedXamlStatusSummary_.clear();
    activeGraphPath_.clear();
    activeSequencerPath_.clear();
    activeMotionPath_.clear();
    motionBuffersByPath_.clear();
    motionSavedBytesByPath_.clear();
    graphBuffersByPath_.clear();
    graphSavedBuffersByPath_.clear();
    seqBuffersByPath_.clear();
    seqSavedBuffersByPath_.clear();
    motionEditor_.Unload();
    motionPreviewWorld_.reset();
    motionPreviewRootId_ = {};
    motionPreviewNodeId_ = {};
    sequencerEditor_.NewClip("UntitledClip", 2.0, false);
    sequencerEditor_.SetAutoKeyEnabled(false);
    graphEditor_.NewGraph(VisualGraphDomain::StateMachine, "VisualGraph");
    motionIkModeEnabled_ = false;
    motionShowHitboxes_ = true;
    inspectorShowingMotionState_ = false;
    motionLiveBackdrop_ = false;
    motionStageZoom_ = 1.0f;
    motionStagePanX_ = 0.0f;
    motionStagePanY_ = 0.0f;
    motionStagePanning_ = false;
    motionPanButton_ = -1;
    motionStageMode_ = MotionStageMode::Design;
    motionToolId_ = "select";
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
    CancelPendingXamlValidation();
    lastXamlCodeHoverText_.clear();
    lastCodeHoverText_.clear();
    xamlVmBindingsCacheValid_ = false;
    cachedXamlVmBindings_.clear();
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
    lastObservedDebuggerStopCount_ = debuggerStopCount_;
    diffBaselineSnapshotIndex_ = 0u;
    lastSnapshotDiff_ = {};
    sessionModifiedRelPaths_.clear();
    lastPublishedSceneRevision_ = 0u;
    lastSoftwareSceneHash_ = 0u;
    lastPublishedMotionRevision_ = 0u;
    lastPublishedMotionPatchRevision_ = 0u;
    lastPublishedGameRevision_ = 0u;
    lastPublishedXamlPreviewRevision_ = 0u;
    lastPublishedSequencerRevision_ = 0u;
    lastSoftwareSequencerHash_ = 0u;
    lastExternalFrameCache_ = {};
    lastExternalFramePollFrame_.reset();
    swViewportTexCache_.clear();
    sceneViewportW_ = 0u;
    sceneViewportH_ = 0u;
    motionViewportW_ = 0u;
    motionViewportH_ = 0u;
    gameViewportW_ = 0u;
    gameViewportH_ = 0u;
    xamlPreviewViewportW_ = 0u;
    xamlPreviewViewportH_ = 0u;
    sequencerViewportW_ = 0u;
    sequencerViewportH_ = 0u;
    selectedProjectAssetPath_.clear();
    lastSyncedIdentityHeaderKey_.clear();
    lastSyncedTelemetryPillKey_.clear();
    lastBuildOutputDir_.clear();
    lastBuiltExePath_.clear();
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
            std::string projErr;
            if (!projectSettings_.LoadFromFile(projectSettingsPath_, &projErr)) {
                if (outError) {
                    *outError = projErr.empty()
                        ? ("Failed to load .aeroproj file: " + ToUtf8GenericStr(projectSettingsPath_))
                        : projErr;
                }
                return false;
            }
            loadedProjectSettingsFile = true;
        } else {
            projectSettingsPath_ = defaultProj;
            projectSettings_.projectName = ToUtf8GenericStr(assetDb_.ProjectRoot().filename());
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

    // Open primary Schema Document (.ascene) if present and supported by project capabilities
    const bool supportsScene = ProjectUsesExternalRuntime();
    const auto scenes = assetDb_.AssetsOfKind(AssetKind::Scene);
    const AssetRecord* chosenScene = nullptr;
    if (!projectSettings_.startupScenePath.empty()) {
        chosenScene = assetDb_.FindByRelativePath(projectSettings_.startupScenePath);
    }
    if (supportsScene || !loadedProjectSettingsFile) {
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
    }
    if (chosenScene) {
        activeScenePath_ = chosenScene->absolutePath;
        schemaDoc_.SetDocumentGuid(chosenScene->guid);
        schemaDoc_.SetDocumentName(ToUtf8GenericStr(chosenScene->absolutePath.stem()));
        if (!loadedProjectSettingsFile) {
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
        CaptureSavedSceneContent();
    }

    cameraOrtho2D_ = projectSettings_.defaultRenderMode == "2D" ||
        (!projectSettings_.HasCapability("scene3d") && projectSettings_.HasCapability("scene2d"));
    if (cameraOrtho2D_) {
        FrameOpened2DScene();
        drawWorldGrid_ = true;
    } else {
        cameraOrthoHalfHeight_ = 6.0f;
    }

    const bool mayAutoLaunch = config_.autoSpawnEngineDaemon &&
        (!config_.headless || config_.forceAutoSpawnInHeadless || config_.allowRuntimeHostInHeadless);
    if (supportsScene && (projectSettings_.HasExternalRuntimeHost() || mayAutoLaunch)) {
        std::string extErr;
        if (!EnsureProjectRuntimeHost(&extErr) && !extErr.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "RuntimeBridge", extErr);
        }
    }

    std::vector<bridge::SchemaTreeNode> treeNodes;
    schemaDoc_.EnumerateTreeNodes(treeNodes);
    if (!treeNodes.empty()) {
        selectedEntityId_ = treeNodes.front().nodeId;
        selectedEntityIds_ = {selectedEntityId_};
    }

    if (!config_.headless && !IsEphemeralTestPathStr(ToUtf8GenericStr(assetDb_.ProjectRoot()))) {
        projectHub_.RecordRecentProject(projectSettings_.projectName, assetDb_.ProjectRoot(), projectSettingsPath_);
    }
    if (projectSwitchRunning_) {
        const auto root = assetDb_.ProjectRoot();
        auto scan = RunProjectIo([root] {
            auto timestamps = GitStatusScanner::CaptureFilesystemTimestamps(root);
            GitStatusScanner scanner;
            auto statuses = scanner.ScanDirectory(root, &timestamps);
            return std::make_pair(std::move(timestamps), std::move(statuses));
        }, [this] { PulseProjectSwitchUi(); });
        fsTimestampBaseline_ = std::move(scan.first);
        lastGitStatus_ = std::move(scan.second);
    } else {
        fsTimestampBaseline_ = GitStatusScanner::CaptureFilesystemTimestamps(assetDb_.ProjectRoot());
        RefreshGitStatus();
    }

    bakedThumbnailCount_ = 0u;

    // Compile all .agraph + .rs scripts into StandaloneUiPreviewRunner for editor inspection;
    // ExternalRuntimeHost compiles scripts lazily on Play or explicit Save+HotReload.
    const auto allSources = GatherProjectScriptsAndGraphs();
    if (!allSources.empty()) {
        if (projectSwitchRunning_) {
            UpdateProjectSwitchOverlay(3, projectSettings_.projectName);
            // The preview runner was stopped above. Compiling in that state
            // does not touch a UI, live VM or graphics context.
            lastReloadStats_ = RunProjectIo([runner = uiPreviewRunner_.get(), &allSources] {
                return runner->HotReloadScripts(allSources);
            }, [this] { PulseProjectSwitchUi(); });
            UpdateProjectSwitchOverlay(4, projectSettings_.projectName);
            PulseProjectSwitchUi();
        } else {
            lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
        }
        ++scriptSchemaGenCounter_;
        RegisterScriptTypesIntoSchemaRegistry();
        for (const auto& d : lastReloadStats_.diagnostics) {
            AppendConsoleLog(ConsoleSeverity::Error, "Compile", d);
        }
    }
    RefreshDebugProgramBinding();
    ScanAndLoadEditorPlugins();

    SyncProjectLanguageContext();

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

    // Designer resume is per project and does not alter the build/runtime entry point.
    xamlLanguageService_.RebuildSchema(AEROGUI_STDLIB_DIR, config_.studioRootDir, assetDb_.ProjectRoot());
    const auto xamls = assetDb_.AssetsOfKind(AssetKind::Xaml);
    const auto findIndexedXaml = [this](std::string_view path) -> const AssetRecord* {
        if (path.empty() || path.size() > 4096u || path.find_first_of("\r\n\0", 0u, 3u) != std::string_view::npos) return nullptr;
        const auto* r = assetDb_.FindByRelativePath(path);
        return r && r->kind == AssetKind::Xaml ? r : nullptr;
    };
    const auto resumePath = assetDb_.ProjectRoot() / ".aerocache" / "last-xaml-designer-document";
    std::error_code resumeEc;
    const auto resumeBytes = std::filesystem::file_size(resumePath, resumeEc);
    const auto* resumedXaml = !resumeEc && resumeBytes <= 4096u
        ? findIndexedXaml(ReadFileUtf8(resumePath)) : nullptr;
    const auto* chosenXaml = resumedXaml ? resumedXaml : findIndexedXaml(projectSettings_.startupXamlPath);
    if (!chosenXaml && !xamls.empty()) {
        const auto ui = std::find_if(xamls.begin(), xamls.end(), [](const auto& record) {
            return record.relativePath.rfind("ui/", 0u) == 0u || record.relativePath.rfind("ui\\", 0u) == 0u;
        });
        chosenXaml = ui != xamls.end() ? &*ui : &xamls.front();
    }
    if (chosenXaml) {
        OpenXamlInTab(chosenXaml->absolutePath, false);
    } else {
        xamlTemplateService_.ResourceIndex().RebuildFromProject(assetDb_.ProjectRoot());
        SyncXamlTabsToUi();
    }
    SyncXamlResourcesToUi();
    UpdateUiPreviewRunnerContext();
    if (uiPreviewRunner_ && !config_.headless && !HasExternalRuntimeConnected()) {
        if (projectSwitchRunning_) {
            // Prewarm only compiles an image into the stopped runner's cache;
            // it never creates or mounts the preview window.
            RunProjectIo([runner = uiPreviewRunner_.get()] { runner->PrewarmActiveXaml(); },
                         [this] { PulseProjectSwitchUi(); });
        } else {
            uiPreviewRunner_->PrewarmActiveXaml();
        }
    }

    const auto graphs = assetDb_.AssetsOfKind(AssetKind::StateGraph);
    if (!graphs.empty()) {
        activeGraphPath_ = graphs.front().absolutePath;
        (void)graphEditor_.LoadFromFile(activeGraphPath_, nullptr);
        graphEditor_.ClearLivePieHighlight();
        const std::string gKey = ToUtf8GenericStr(activeGraphPath_);
        const std::string gTxt = graphEditor_.SerializeToText();
        graphBuffersByPath_[gKey] = gTxt;
        graphSavedBuffersByPath_[gKey] = gTxt;
        SyncVisualGraphToUi();
        OpenOrFocusDocumentTab(activeGraphPath_, DocumentAssetKind::Graph, false);
    } else {
        graphEditor_.NewGraph(VisualGraphDomain::StateMachine, "MainGraph");
        SyncVisualGraphToUi();
    }

    const auto seqs = assetDb_.AssetsOfKind(AssetKind::Sequencer);
    if (!seqs.empty() && sequencerEditor_.LoadFromFile(seqs.front().absolutePath, nullptr)) {
        activeSequencerPath_ = seqs.front().absolutePath;
        const std::string sKey = ToUtf8GenericStr(activeSequencerPath_);
        const std::string sTxt = sequencerEditor_.SerializeToText();
        seqBuffersByPath_[sKey] = sTxt;
        seqSavedBuffersByPath_[sKey] = sTxt;
        OpenOrFocusDocumentTab(activeSequencerPath_, DocumentAssetKind::Sequencer, false);
    } else {
        sequencerEditor_.NewClip("MainTimeline", 2.0, true);
    }

    if (chosenScene) {
        OpenOrFocusDocumentTab(chosenScene->absolutePath, DocumentAssetKind::Scene, false);
    }

    // 5-Slot Unified Workbench Layout Restoration + Document Stage Startup Selection
    {
        std::error_code ec;
        const auto projLayout = DefaultLayoutConfigPath();
        const bool uiWorkspace = projectSettings_.defaultRenderMode == "UI" &&
            !projectSettings_.HasCapability("scene2d") && !projectSettings_.HasCapability("scene3d");
        if (!std::filesystem::exists(projLayout, ec) || !RestoreDockLayout(projLayout)) {
            bool usedUiPreset = false;
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                if (uiWorkspace && chosenXaml) {
                    aero::UnifiedValue result{};
                    usedUiPreset = appHost_.InvokeScriptMethod(rootObj, "HostApplyLayoutPreset",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"ui"}}}}, &result) &&
                        std::get_if<bool>(&result) && std::get<bool>(result);
                }
                if (!usedUiPreset) (void)appHost_.InvokeScriptMethod(rootObj, "HostResetDockLayout");
            }
            lastAppliedLayoutPreset_ = usedUiPreset ? "ui" : "default";
            layoutDirty_ = false;
        }
        const bool preferXaml = chosenXaml != nullptr &&
            (resumedXaml != nullptr || chosenScene == nullptr || uiWorkspace);
        if (preferXaml) {
            activeEditorMode_ = EditorContextMode::Xaml;
            OpenOrFocusDocumentTab(chosenXaml->absolutePath, DocumentAssetKind::Xaml, true);
            SyncXamlDesignerToUi(true);
        } else if (chosenScene != nullptr) {
            activeEditorMode_ = EditorContextMode::Scene;
            OpenOrFocusDocumentTab(chosenScene->absolutePath, DocumentAssetKind::Scene, true);
        } else if (!openScriptTabs_.empty()) {
            activeEditorMode_ = EditorContextMode::Script;
            OpenOrFocusDocumentTab(openScriptTabs_.front(), DocumentAssetKind::Script, true);
        } else {
            activeEditorMode_ = EditorContextMode::Scene;
            SyncDocumentTabsToUi();
        }
    }

    assetDb_.StartBackgroundWatcher();

    const std::string openedDocRelPath = !activeDocumentRelPath_.empty()
        ? activeDocumentRelPath_ : projectSettings_.startupScenePath;
    (void)autoSave_.BeginSession(
        assetDb_.ProjectRoot(),
        openedDocRelPath,
        transactionBus_.Revision(),
        transactionBus_.CurrentTopCommandId());

    AppendConsoleLog(ConsoleSeverity::Info, "Project", "Opened project: " + ToUtf8GenericStr(projectDir.filename()) +
        " (" + std::to_string(schemaDoc_.NodeCount()) + " nodes, " +
        std::to_string(assetDb_.AllAssets().size()) + " assets)");

    SyncOutlinerToUi();
    if (!(activeEditorMode_ == EditorContextMode::Xaml && chosenXaml != nullptr)) {
        SyncInspectorToUi();
    }
    SyncAssetBrowserToUi();
    SyncProfilerToUi();
    SyncSequencerToUi();
    SyncDebuggerToUi();
    SyncProjectHubToUi();
    SyncProjectSettingsToUi();
    SyncGizmoToolbarToUi();
    SyncKeybindingsToUi();
    SyncSceneViewportOverlaysToUi();
    SyncUndoHistoryToUi();
    SyncValidationToUi();
    SyncAutoSaveToUi();
    RenderSceneViewportAndPublishTexture();
    RenderGameViewportAndPublishTexture();
    RenderSequencerViewportIfNeeded(true);
    SyncGameViewportHudToUi();
    SyncBuildPublishStateToUi(false);
    SyncInspectorIdentityHeaderToUi();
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
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddKeybinding",
            {aero::UnifiedValue{aero::StringValue{std::string_view{entry.actionId}}},
             aero::UnifiedValue{static_cast<std::int64_t>(entry.chord.keyCode)},
             aero::UnifiedValue{static_cast<std::int64_t>(entry.chord.modifiers)},
             aero::UnifiedValue{aero::StringValue{std::string_view{entry.context}}}});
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
            "HostAddConsoleEntry",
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
        lastAppliedLayoutPreset_.clear();
        const bool isLegacySpec =
            spec.find(",outliner") != std::string::npos ||
            spec.find(",assets") != std::string::npos ||
            spec.find(",viewport") != std::string::npos ||
            spec.find(",xaml_objects") != std::string::npos ||
            spec.find(",tilemap_palette") != std::string::npos;
        if (isLegacySpec) {
            layoutDirty_ = true;
        }
        AppendConsoleLog(ConsoleSeverity::Info, "Layout", "Restored dock layout: " + spec);
    }
    return ok;
}

bool StudioWorkbenchSession::SetLanguage(std::string_view langCode) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return false;
    const std::string preCjk = CanonicalCjkLangTag(langCode);
    if (!preCjk.empty()) {
        PrepackLanguageCjkGlyphs(appHost_, config_, preCjk, true);
    }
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
        const std::string postCjk = CanonicalCjkLangTag(activeLanguageCode_);
        if (!postCjk.empty() && postCjk != preCjk) {
            PrepackLanguageCjkGlyphs(appHost_, config_, postCjk, true);
        }
        lastSyncedStatusText_.clear();
        lastSyncedGameBadge_.clear();
        hasSyncedGameHudOnce_ = false;
        SyncStatusBarToUi();
        SyncProfilerToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
        SyncDesignDataPresetToUi();
        SyncBreadcrumbsToUi();
        SyncMotionStageToUi();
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
        std::string normPreset(presetName);
        for (char& ch : normPreset) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        if (normPreset == "xaml") normPreset = "ui";
        lastAppliedLayoutPreset_ = std::move(normPreset);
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
    if (const auto* fsVal = parsed->find("flySpeed"); fsVal && fsVal->isNumber()) {
        flySpeed_ = std::clamp(static_cast<float>(fsVal->numberValue(8.0)), 0.5f, 100.0f);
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
    obj["flySpeed"] = realscript::tooling::Json(static_cast<double>(flySpeed_));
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

    if (canonical == lastAppliedShellThemeId_) {
        activeThemeId_ = canonical;
        if (saveToDisk) {
            (void)SavePreferencesToConfig();
        }
        return true;
    }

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
        lastAppliedShellThemeId_ = canonical;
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
    } else if (paneId == "motion" || (paneId == "document_stage" && activeEditorMode_ == EditorContextMode::Motion)) {
        spec.kind = TearOffPaneKind::ViewportSurface;
        spec.textureUri = "viewport://tearoff_motion";
        spec.texWidth = std::max(64u, motionViewportW_);
        spec.texHeight = std::max(64u, motionViewportH_);
        spec.initialRgba = lastMotionTearOffRgba_;
    } else if (paneId == "viewport" || paneId == "document_stage") {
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
    } else if (paneId == "outliner" || paneId == "hierarchy") {
        spec.kind = TearOffPaneKind::Outliner;
        spec.summaryText = "Hierarchy: " + schemaDoc_.GetDocumentName() +
            " (" + std::to_string(schemaDoc_.NodeCount()) + " nodes)";
    } else if (paneId == "assets" || paneId == "project") {
        spec.kind = TearOffPaneKind::Assets;
        spec.summaryText = "Project (" + std::to_string(assetDb_.AllAssets().size()) + " assets)";
    } else if (paneId == "console" || paneId == "diagnostics") {
        spec.kind = TearOffPaneKind::Console;
        spec.summaryText = "Diagnostics (" + std::to_string(consoleEntries_.size()) + " log entries)";
    } else if (paneId == "agraph") {
        spec.kind = TearOffPaneKind::VisualGraph;
        spec.summaryText = "Visual Graph Editor";
    } else if (paneId == "sequencer" || paneId == "animation") {
        spec.kind = TearOffPaneKind::Sequencer;
        spec.summaryText = "Animation (" + sequencerEditor_.Clip().Name() + ")";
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
        spec.summaryText = "Tilemap Brushes";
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
    if (tearOff_.IsPaneTornOff("document_stage")) {
        if (activeEditorMode_ == EditorContextMode::Motion && !lastMotionTearOffRgba_.empty()) {
            (void)tearOff_.UpdateTearOffViewportTexture(
                "document_stage", motionViewportW_, motionViewportH_, lastMotionTearOffRgba_, "viewport://tearoff_motion");
        } else if (!lastSceneTearOffRgba_.empty()) {
            (void)tearOff_.UpdateTearOffViewportTexture(
                "document_stage", sceneViewportW_, sceneViewportH_, lastSceneTearOffRgba_, "viewport://tearoff_scene");
        }
    }
    if (tearOff_.IsPaneTornOff("motion") && !lastMotionTearOffRgba_.empty()) {
        (void)tearOff_.UpdateTearOffViewportTexture(
            "motion", motionViewportW_, motionViewportH_, lastMotionTearOffRgba_, "viewport://tearoff_motion");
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
                "Hierarchy: " + schemaDoc_.GetDocumentName() +
                " (" + std::to_string(schemaDoc_.NodeCount()) + " nodes)");
        }
        if (tearOff_.IsPaneTornOff("hierarchy")) {
            (void)tearOff_.UpdateTearOffSummary("hierarchy",
                "Hierarchy: " + schemaDoc_.GetDocumentName() +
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
    if (pendingProjectSwitch_ || pendingVisibleAssetThumbnails_ || sceneSelectionUiFrame_ != 0u) return true;
    if (pendingXamlValidation_ || xamlValidationJob_.valid()) return true;
    if (ActiveRuntimeBridge().State() == bridge::RuntimeSessionState::Running ||
        (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()) ||
        xamlInlinePreviewActive_ ||
        sequencerEditor_.IsPlaying() ||
        motionEditor_.IsPlaying() ||
        (motionEditor_.IsLoaded() && motionEditor_.IsAnim2d() && anim2dTurntableActive_) ||
        xamlStoryboardPlaying_ ||
        audioPreviewPlaying_ ||
        (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::MeshGltf && activeGltfClipPlaying_)) {
        return true;
    }
    if (isCameraDragging_ ||
        motionGizmoDragging_ ||
        motionIkDragging_ ||
        activeGizmoAxis_ != StudioGizmoAxis::None ||
        marqueeActive_ ||
        (rightMouseHeld_ && (flyInputMask_ & 0x3Fu) != 0u)) {
        return true;
    }
    if (tearOff_.ActiveWindowCount() > 0u || xamlBoundsDirty_ || hasPendingCodeHover_) {
        return true;
    }
    if (graphEditor_.Domain() == VisualGraphDomain::ShaderGraph &&
        activeEditorMode_ == EditorContextMode::Graph &&
        (IsShellPaneVisible("agraph") || IsShellPaneVisible("document_stage"))) {
        return true;
    }
    return false;
}

void StudioWorkbenchSession::SyncStatusBarToUi() {
    if (lastSyncedHistoryRevision_ != transactionBus_.Revision()) {
        SyncUndoHistoryToUi();
    }
    if (lastSyncedTabRevision_ != transactionBus_.Revision()) {
        SyncDocumentTabsToUi();
    }
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const bool isZhUi = (CanonicalCjkLangTag(activeLanguageCode_) == "zh");
    const auto& rt = ActiveRuntimeBridge();
    const bool starting = externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay();
    std::string modeStr = isZhUi ? "编辑模式" : "EDIT MODE";
    if (pendingExternalPlayStop_) {
        modeStr = isZhUi ? "正在结束预览" : "STOPPING PREVIEW";
    } else if (starting) {
        modeStr = externalRuntimeBridge_->IsCancellingPlay()
            ? (isZhUi ? "正在取消预览" : "CANCELLING PREVIEW")
            : (isZhUi ? "正在启动预览" : "STARTING PREVIEW");
    } else if (rt.State() == bridge::RuntimeSessionState::Running) {
        modeStr = isZhUi
            ? (HasExternalRuntimeConnected() ? "运行中 (IPC)" : "运行中 (沙盒)")
            : (HasExternalRuntimeConnected() ? "PLAYING (EXTERNAL IPC)" : "PLAYING (UI SANDBOX)");
    } else if (rt.State() == bridge::RuntimeSessionState::Paused) {
        modeStr = isZhUi ? "已暂停" : "PAUSED";
    }

    const std::string gizmoStr = isZhUi
        ? ((gizmoMode_ == StudioGizmoMode::Translate) ? "移动" : ((gizmoMode_ == StudioGizmoMode::Rotate) ? "旋转" : "缩放"))
        : ((gizmoMode_ == StudioGizmoMode::Translate) ? "Move" : ((gizmoMode_ == StudioGizmoMode::Rotate) ? "Rot" : "Scale"));
    const std::string snapStr = gizmoSnapEnabled_ ? (isZhUi ? " [吸附]" : " [Snap]") : "";
    const std::string spaceStr = localGizmoSpace_ ? (isZhUi ? " [局部]" : " [Local]") : (isZhUi ? " [世界]" : " [World]");
    const std::string uiBackendStr(appHost_.ActiveBackendName());

    std::string vpBadge;
    const std::string projStr = cameraOrtho2D_
        ? (isZhUi ? "2D 正交" : "2D Orthographic")
        : (isZhUi ? "3D 透视" : "3D Perspective");
    std::string shadeStr = ShadingModeLabel(shadingMode_);
    if (isZhUi) {
        if (shadingMode_ == StudioShadingMode::Lit) shadeStr = "光照";
        else if (shadingMode_ == StudioShadingMode::Unlit) shadeStr = "无光照";
        else if (shadingMode_ == StudioShadingMode::Wireframe) shadeStr = "线框";
    }
    if (HasExternalRuntimeConnected()) {
        const std::string shareStr = externalRuntimeBridge_->HasZeroCopyDxgiShare()
            ? "DXGI Zero-Copy"
            : externalRuntimeBridge_->RemoteRhiBackend();
        vpBadge = projStr + " | " + shadeStr + " | " + modeStr + " | " + gizmoStr + snapStr + spaceStr + " | " + shareStr;
    } else {
        vpBadge = projStr + " | " + shadeStr + " | " + modeStr + " | UI: " + uiBackendStr;
    }

    const long dpiPercent = std::max(25L, std::lround(appHost_.WindowHost().DpiScale() * 100.0f));
    const std::string dirtyTag = IsActiveSceneDirty() ? "*" : "";
    const std::string docTitle = !activeXamlPath_.empty() && activeScenePath_.empty()
        ? ToUtf8GenericStr(activeXamlPath_.filename())
        : schemaDoc_.GetDocumentName();

    {
        bool xamlDirty = false;
        if (!activeXamlPath_.empty()) {
            const std::string xKey = ToUtf8GenericStr(activeXamlPath_);
            const auto savedIt = xamlSavedBuffersByPath_.find(xKey);
            xamlDirty = (savedIt != xamlSavedBuffersByPath_.end())
                ? (xamlController_.SourceText() != savedIt->second)
                : IsActiveSceneDirty();
        }
        const std::string xamlDocName = activeXamlPath_.empty()
            ? std::string("(Unsaved XAML)")
            : (ToUtf8GenericStr(activeXamlPath_.filename()) + (xamlDirty ? "*" : ""));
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

    std::string status;
    if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded() && motionEditor_.IsAnim2d()) {
        const std::string animFile = activeMotionPath_.empty()
            ? std::string("Untitled.anim2d")
            : ToUtf8GenericStr(activeMotionPath_.filename());
        std::string dirSummary = "Single Cycle";
        if (const auto* a2 = motionEditor_.GetAnim2DAsset()) {
            const std::uint32_t ci = motionEditor_.ActiveClipIndex();
            if (ci < a2->clips.size()) {
                const auto dm = a2->clips[ci].dirMode;
                if (dm != aero_engine::anim2d::Anim2DDirectionMode::Single &&
                    dm != aero_engine::anim2d::Anim2DDirectionMode::FlipX2Way) {
                    const std::uint32_t curSlot = motionEditor_.Anim2dCurrentDirSlot(ci);
                    const std::uint32_t maxSlot = (dm == aero_engine::anim2d::Anim2DDirectionMode::Way17FlipX)
                        ? 16u
                        : aero_engine::anim2d::Anim2DControllerAsset::ExpectedDirSlotCount(dm);
                    char dbuf[64]{};
                    std::snprintf(dbuf, sizeof(dbuf), "Dir %02u / %u · Single Cycle", curSlot, maxSlot);
                    dirSummary = dbuf;
                    if (motionEditor_.Anim2dIsCurrentDirMirrored(ci)) {
                        dirSummary += " · Mirror";
                    }
                    if (anim2dTurntableActive_) {
                        dirSummary += " · Turntable";
                    }
                }
            }
        }
        status = (isZhUi ? "就绪 · " : "Ready · ") + animFile + dirtyTag + " (Actor2D v3)  ·  " + dirSummary;
    } else {
        status = isZhUi
            ? ("文档: " + docTitle + dirtyTag +
               " | 节点: " + std::to_string(schemaDoc_.NodeCount()) +
               " (已选: " + std::to_string(selectedEntityIds_.size()) + ")" +
               " | 撤销: " + std::to_string(transactionBus_.UndoCount()) +
               " | 资源: " + std::to_string(assetDb_.AllAssets().size()) +
               " | 缩放: " + std::to_string(dpiPercent) + "%")
            : ("Doc: " + docTitle + dirtyTag +
               " | Nodes: " + std::to_string(schemaDoc_.NodeCount()) +
               " (Sel: " + std::to_string(selectedEntityIds_.size()) + ")" +
               " | Undo: " + std::to_string(transactionBus_.UndoCount()) +
               " | Assets: " + std::to_string(assetDb_.AllAssets().size()) +
               " | Lang: " + activeLanguageCode_ +
               " | Theme: " + activeThemeId_ +
               " | UI: " + uiBackendStr +
               " | DPI: " + std::to_string(dpiPercent) + "%");
    }

    if (status != lastSyncedStatusText_ || modeStr != lastSyncedStatusMode_ || vpBadge != lastSyncedVpBadge_) {
        lastSyncedStatusText_ = status;
        lastSyncedStatusMode_ = modeStr;
        lastSyncedVpBadge_ = vpBadge;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetPlayStarting", {aero::UnifiedValue{starting}});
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

    bridge::ExternalBridgeLiveTelemetry liveTel{};
    const bool hostOnline = HasExternalRuntimeConnected();
    const bool hasShmTel = hostOnline && bridge::QueryExternalBridgeLiveTelemetry(externalRuntimeBridge_.get(), liveTel);
    const bool aotReady = true;

    std::string rhiLabel;
    if (hostOnline) {
        if (externalRuntimeBridge_->HasZeroCopyDxgiShare()) {
            rhiLabel = "D3D11 Zero-Copy";
        } else if (externalRuntimeBridge_->HasSharedMemoryRing()) {
            const std::string& rem = externalRuntimeBridge_->RemoteRhiBackend();
            rhiLabel = rem.empty() ? std::string("SHM") : (rem + " SHM");
        } else {
            const std::string& rem = externalRuntimeBridge_->RemoteRhiBackend();
            rhiLabel = rem.empty() ? std::string("IPC") : rem;
        }
    } else {
        rhiLabel = (uiBackendStr.empty() || uiBackendStr == "Headless") ? std::string("Software") : uiBackendStr;
    }

    const double effMs = (hasShmTel && liveTel.cpuSimMs > 0.05f)
        ? static_cast<double>(liveTel.cpuSimMs)
        : avgFrameMs;
    const int approxFps = sleepingIdle
        ? 60
        : static_cast<int>(std::clamp(std::lround(1000.0 / std::max(effMs, 1.0)), 1L, 999L));
    const std::uint32_t drawCalls = hasShmTel ? liveTel.rhiDrawCalls : 0u;
    const std::uint32_t liveEntities = (hasShmTel && (liveTel.liveEntityCount > 0u || ActiveRuntimeBridge().IsRunning()))
        ? liveTel.liveEntityCount
        : static_cast<std::uint32_t>(schemaDoc_.NodeCount());

    char pillBuf[128]{};
    std::snprintf(
        pillBuf,
        sizeof(pillBuf),
        "%d FPS (%0.1fms) \xC2\xB7 %u DC \xC2\xB7 %u Ent",
        approxFps,
        effMs,
        drawCalls,
        liveEntities);
    const std::string pillStatus(pillBuf);

    char perfBuf[160]{};
    std::snprintf(
        perfBuf,
        sizeof(perfBuf),
        "%s (%0.1fms) | %u DC | %u Ent | RHI: %s | AOT: Ready",
        sleepingIdle ? "Idle 60 FPS" : (std::to_string(approxFps) + " FPS").c_str(),
        effMs,
        drawCalls,
        liveEntities,
        rhiLabel.c_str());
    const std::string perfTelemetry(perfBuf);
    if (perfTelemetry != lastSyncedPerfTelemetry_) {
        lastSyncedPerfTelemetry_ = perfTelemetry;
        lastPerfTelemetryFrame_ = frameCounter_;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetStatusTelemetry",
            {aero::UnifiedValue{aero::StringValue{std::string_view{perfTelemetry}}}});
    }

    const std::string pillKey =
        pillStatus + "|" + rhiLabel + "|" + (hostOnline ? "1" : "0") + "|" + (aotReady ? "1" : "0");
    if (pillKey != lastSyncedTelemetryPillKey_) {
        lastSyncedTelemetryPillKey_ = pillKey;
        (void)appHost_.InvokeScriptMethod(
            rootObj,
            "HostSetRuntimeTelemetryPill",
            {aero::UnifiedValue{aero::StringValue{std::string_view{pillStatus}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{rhiLabel}}},
             aero::UnifiedValue{hostOnline},
             aero::UnifiedValue{aotReady}});
    }

    if (!inspectorLocked_ && !inspectorShowingAsset_ && activeEditorMode_ == EditorContextMode::Xaml) {
        SyncInspectorIdentityHeaderToUi();
    }
    SyncWindowTitle();
}

void StudioWorkbenchSession::SyncWindowTitle() {
    if (config_.headless) return;
#ifdef _WIN32
    HWND hwnd = static_cast<HWND>(cursorManager_.AttachedWindowHandle());
    if (!hwnd || !IsWindow(hwnd)) return;
    std::string proj = projectSettings_.projectName;
    if (proj.empty() && !assetDb_.ProjectRoot().empty()) {
        proj = ToUtf8GenericStr(assetDb_.ProjectRoot().filename());
    }
    std::string modeBadge = "UI";
    if (projectSettings_.HasCapability("scene3d") || projectSettings_.defaultRenderMode == "3D") {
        modeBadge = projectSettings_.HasCapability("scene2d") && projectSettings_.defaultRenderMode == "2D" ? "2D" : "3D";
    } else if (projectSettings_.HasCapability("scene2d") || projectSettings_.defaultRenderMode == "2D") {
        modeBadge = "2D";
    }
    std::string activeDoc = activeDocumentRelPath_;
    if (activeDoc.empty()) {
        if (!activeScenePath_.empty()) activeDoc = ToUtf8GenericStr(activeScenePath_.filename());
        else if (!activeXamlPath_.empty()) activeDoc = ToUtf8GenericStr(activeXamlPath_.filename());
        else if (!activeScriptPath_.empty()) activeDoc = ToUtf8GenericStr(activeScriptPath_.filename());
    }
    const auto activeTab = std::find_if(openDocumentTabs_.begin(), openDocumentTabs_.end(),
        [this](const auto& tab) { return tab.relPath == activeDocumentRelPath_; });
    const bool dirty = activeTab != openDocumentTabs_.end() ? activeTab->isDirty : IsActiveSceneDirty();
    std::string fullTitle = "AeroStudio";
    if (!proj.empty()) {
        fullTitle += " \xE2\x80\x94 " + proj + " [" + modeBadge + "]";
    }
    if (!activeDoc.empty()) {
        fullTitle += " \xE2\x80\x94 " + activeDoc + (dirty ? "*" : "");
    }
    if (fullTitle != lastSyncedWindowTitle_) {
        lastSyncedWindowTitle_ = fullTitle;
        int wlen = MultiByteToWideChar(CP_UTF8, 0, fullTitle.c_str(), static_cast<int>(fullTitle.size()), nullptr, 0);
        if (wlen > 0) {
            std::wstring wTitle(static_cast<std::size_t>(wlen), L'\0');
            (void)MultiByteToWideChar(CP_UTF8, 0, fullTitle.c_str(), static_cast<int>(fullTitle.size()), wTitle.data(), wlen);
            (void)SetWindowTextW(hwnd, wTitle.c_str());
        }
    }
#endif
}

bool StudioWorkbenchSession::EvaluateCodeHoverAt(int line0, int col0) {
    lastCodeHoverEvalAt_ = std::chrono::steady_clock::now();
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || activeScriptPath_.empty()) return false;
    const auto hov = langBridge_.HoverAt(
        ToUtf8GenericStr(activeScriptPath_),
        static_cast<std::size_t>(line0),
        static_cast<std::size_t>(col0));
    std::string bar = "Ln " + std::to_string(line0 + 1) + ", Col " + std::to_string(col0 + 1);
    if (hov.has_value() && !hov->contents.empty()) {
        bar += " | ";
        for (char ch : hov->contents) {
            bar.push_back((ch == '\r' || ch == '\n' || ch == '\t') ? ' ' : ch);
        }
    }
    if (bar == lastCodeHoverText_) return false;
    lastCodeHoverText_ = bar;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetCodeHoverText",
        {aero::UnifiedValue{aero::StringValue{std::string_view{bar}}}});
    return hov.has_value() && !hov->contents.empty();
}

bool StudioWorkbenchSession::IsTilemapEditingLocked() const noexcept {
    return pendingExternalPlayStop_.has_value() || ActiveRuntimeBridge().IsRunning() ||
           (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay());
}

void StudioWorkbenchSession::SyncTilemapPreviewLockToUi() {
    const bool locked = IsTilemapEditingLocked();
    (void)InvokeShellMethod(appHost_, "HostSetTilemapPreviewLocked",
        {aero::UnifiedValue{locked}, aero::UnifiedValue{tilemapBrushEnabled_}});
    if (!locked) SyncTilemapPaletteToUi();
}

void StudioWorkbenchSession::FinishPlayStart() {
    // Keep the editable hierarchy in normal Play. Rebuilding the live entity
    // tree synchronously on spawn/destruction blocks the presentation thread.
    // Remote runtime inspection is still available via the explicit toggle.
    outlinerRemotePieMode_ = false;
    AttachDebuggerToActiveRuntime();
    profiler_.ClearSnapshots();
    currentRewindSnapshotIndex_ = 0u;
    diffBaselineSnapshotIndex_ = 0u;
    lastSnapshotDiff_ = {};
    (void)profiler_.CaptureDocumentSnapshot(schemaDoc_, frameCounter_, 0.0, nullptr);
    if (const auto rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostRememberPreviewEditFocus");
        if (gameMaximizeOnPlay_) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostOnPlayStartedMaximize");
        }
        if (activeEditorMode_ != EditorContextMode::Xaml) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostEnsureBottomDeckTabVisible",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"profiler"}}},
                 aero::UnifiedValue{false}});
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostEnterInPlacePlay",
            {aero::UnifiedValue{HasExternalRuntimeConnected()}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostFocusInPlacePlay");
    }
    AppendConsoleLog(ConsoleSeverity::Info, "PlayMode",
        HasExternalRuntimeConnected() ? "Entered External Engine Play Mode" : "Entered Standalone UI Preview Play Mode");
    DrainRuntimeDiagnosticsToConsole();
    RenderGameViewportAndPublishTexture();
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncProfilerToUi();
    SyncDebuggerToUi();
}

void StudioWorkbenchSession::PollExternalPlayStart() {
    if (!externalRuntimeBridge_ || !externalRuntimeBridge_->IsStartingPlay()) return;
    using Result = bridge::ExternalProcessRuntimeBridge::PlayStartResult;
    std::string error;
    const auto result = externalRuntimeBridge_->PollPlayStart(error);
    if (result == Result::Pending) return;

    if (pendingExternalPlayStop_) {
        const bool keepTweaks = *pendingExternalPlayStop_ && result == Result::Stopped;
        pendingExternalPlayStop_.reset();
        if (result == Result::Failed) AppendConsoleLog(ConsoleSeverity::Error, "PlayMode", error);
        FinishPlayStop(keepTweaks, true);
        return;
    }

    auto currentScene = schemaDoc_.SerializeToText();
    if (result == Result::Started) {
        // Play uses the scene sent at launch. Preserve edits made while the host was starting.
        resyncSceneAfterPlay_ = currentScene != prePlaySceneText_;
        prePlaySceneText_ = std::move(currentScene);
        FinishPlayStart();
    } else {
        if (HasExternalRuntimeConnected() && currentScene != prePlaySceneText_) {
            (void)externalRuntimeBridge_->SyncLoadScene(currentScene, true);
        }
        prePlaySceneText_.clear();
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterPlay);
        SyncTilemapPreviewLockToUi();
        AppendConsoleLog(result == Result::Failed ? ConsoleSeverity::Error : ConsoleSeverity::Info,
            "PlayMode", result == Result::Failed ? error : "Preview startup cancelled");
    }
    SyncGameViewportHudToUi();
    SyncStatusBarToUi();
}

bool StudioWorkbenchSession::TickDocumentRecovery(double dtSeconds) {
    const bool allowAutoSave = !ActiveRuntimeBridge().IsRunning() &&
                               !assetDb_.IsInPrefabIsolation() &&
                               (!activeScenePath_.empty() || !activeXamlPath_.empty()) &&
                               IsActiveSceneDirty();
    // Terrain edits can run continuously. Checkpoint committed strokes at a
    // shorter cadence, without serializing any partial drag or replacing the scene.
    constexpr double kTerrainRecoveryMaxIntervalSeconds = 20.0;
    const AutoSaveFramePolicy recoveryFrame{
        tilemapViewportPainting_,
        tilemapBrushEnabled_ && activeEditorMode_ == EditorContextMode::Scene && !activeScenePath_.empty()
            ? kTerrainRecoveryMaxIntervalSeconds : 0.0};
    std::filesystem::path autoSavedPath;
    const bool didAutoSave = autoSave_.Tick(
            dtSeconds,
            [this]() {
                return !activeScenePath_.empty() ? schemaDoc_.SerializeToText() : xamlController_.SourceText();
            },
            transactionBus_.Revision(),
            transactionBus_.CurrentTopCommandId(),
            allowAutoSave,
            &autoSavedPath,
            nullptr,
            recoveryFrame);
    if (didAutoSave) {
        AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Saved recovery snapshot: " + ToUtf8GenericStr(autoSavedPath.filename()));
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
    }
    return didAutoSave;
}

void StudioWorkbenchSession::StepFrame(float dtSeconds) {
    ++frameCounter_;
    const auto t0 = std::chrono::steady_clock::now();
    PollBackgroundAssetChanges();
    (void)ProcessPendingUiMailbox();
    ProcessPendingProjectSwitch();
    ClearTimelinePreviewOnContextChange();
    PollExternalPlayStart();
    if (hasPendingCodeHover_ &&
        (t0 - lastCodeHoverEvalAt_) >= std::chrono::milliseconds(60)) {
        hasPendingCodeHover_ = false;
        (void)EvaluateCodeHoverAt(pendingCodeHoverLine_, pendingCodeHoverCol_);
    }
    StepViewportCamera(dtSeconds);

    if (externalRuntimeBridge_ &&
        externalRuntimeBridge_->NeedsDaemonRecovery()) {
        if (externalRuntimeBridge_->CheckAndRecoverDaemon(schemaDoc_.SerializeToText())) {
            DrainRuntimeDiagnosticsToConsole();
            SyncEditorCameraToExternalHost();
            if (!activeXamlPath_.empty() && ActiveRuntimeBridge().IsRunning() &&
                RelativeProjectPath(activeXamlPath_) == projectSettings_.startupXamlPath) {
                (void)externalRuntimeBridge_->HotReloadXaml(
                    RelativeProjectPath(activeXamlPath_), xamlController_.SourceText());
            }
            lastExternalFrameCache_ = {};
            lastExternalFramePollFrame_.reset();
            lastPublishedSceneRevision_ = 0u;
            lastPublishedGameRevision_ = 0u;
            lastPublishedSequencerRevision_ = 0u;
            lastSyncedTelemetryPillKey_.clear();
            RenderSceneViewportAndPublishTexture();
            RenderGameViewportIfNeeded(true);
            RenderSequencerViewportIfNeeded(true);
            SyncStatusBarToUi();
        }
    }

#ifdef _WIN32
    // XInput is process-global; only the focused visible main-window viewport
    // owns it. In particular a background editor must never activate Play HUDs.
    if (!config_.headless) {
        const auto* surface = appHost_.WindowHost().DisplaySurface();
        const auto window = surface ? static_cast<HWND>(surface->NativeHandle().windowHandle) : nullptr;
        const bool foreground = window && GetForegroundWindow() == window && GetFocus() == window &&
                                !IsIconic(window) && !pendingExternalPlayStop_;
        const auto focus = appHost_.InputRouter().FocusedNode();
        const bool game = foreground && !pieCameraEjected_ && !xamlInlinePreviewActive_ &&
                          focus.IsValid() && focus == gameViewportNodeId_ && IsVisualNodeTreeVisible(focus);
        const bool live = foreground && xamlInlinePreviewActive_ &&
                          focus.IsValid() && focus == xamlPreviewSurfaceNodeId_ && IsVisualNodeTreeVisible(focus);
        if (externalRuntimeBridge_) externalRuntimeBridge_->PollHudGamepads(game && HasExternalRuntimeConnected());
        if (uiPreviewRunner_) uiPreviewRunner_->PollHudGamepads(live || (game && !HasExternalRuntimeConnected()));
    }
#endif
    ActiveRuntimeBridge().Tick(dtSeconds);
    if (config_.headless && HasExternalRuntimeConnected() && externalRuntimeBridge_ &&
        externalRuntimeBridge_->State() == bridge::RuntimeSessionState::Running) {
        (void)externalRuntimeBridge_->StepSingleFrame(dtSeconds);
    }
    if (xamlInlinePreviewActive_ && uiPreviewRunner_ && HasExternalRuntimeConnected()) {
        uiPreviewRunner_->Tick(dtSeconds);
        for (const auto& item : uiPreviewRunner_->DrainLogs()) {
            ConsoleSeverity sev = ConsoleSeverity::Info;
            if (item.severity >= 2) sev = ConsoleSeverity::Error;
            else if (item.severity == 1) sev = ConsoleSeverity::Warn;
            AppendConsoleLog(sev, "UISandbox", item.message);
        }
    }
    if (debuggerStopCount_ != lastObservedDebuggerStopCount_) {
        lastObservedDebuggerStopCount_ = debuggerStopCount_;
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostEnsureBottomDeckTabVisible",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"debugger"}}},
                 aero::UnifiedValue{true}});
        }
        SyncDebuggerToUi();
        SyncStatusBarToUi();
    }
    DrainRuntimeDiagnosticsToConsole();

    const bool wasSequencerPlaying = sequencerEditor_.IsPlaying();
    if (wasSequencerPlaying) {
        (void)sequencerEditor_.Advance(
            static_cast<double>(dtSeconds),
            [this](std::uint64_t eid, std::string_view path, float val) {
                ApplyTimelinePreviewSample(eid, path, val);
            });
    }
    if (motionInteractivePreview_ && activeEditorMode_ != EditorContextMode::Motion)
        (void)SetMotionInteractivePreview(false);
    if (motionInteractivePreview_) TickMotionInteractivePreview(dtSeconds);
    const bool wasMotionPlaying = !motionInteractivePreview_ && motionEditor_.IsPlaying();
    if (wasMotionPlaying) {
        SyncMotionScrubNodePlayback(false);
        std::vector<MotionEventKeyView> firedMotionEvents;
        const bool stepped = motionEditor_.Step(dtSeconds, &firedMotionEvents);
        if (motionPreviewWorld_) {
            if (auto* runtime = aero::motion::MotionRuntimeIfCreated(*motionPreviewWorld_)) {
                if (motionEditor_.IsScrubPoseActive() && motionScrubNodeId_.IsValid()) {
                    const auto sh = aero::motion::ResolveMotionEditorInstance(*motionPreviewWorld_, motionScrubNodeId_);
                    if (sh.IsValid()) {
                        const std::size_t evCnt = runtime->EventCount();
                        const auto* evData = runtime->EventsData();
                        for (std::size_t ei = 0u; ei < evCnt; ++ei) {
                            if (evData[ei].source != sh) continue;
                            MotionEventKeyView mv{};
                            mv.localIndex = static_cast<std::uint32_t>(firedMotionEvents.size());
                            mv.eventId = evData[ei].eventId;
                            mv.intArg = evData[ei].intArg;
                            mv.floatArg = evData[ei].floatArg;
                            mv.name = std::string(runtime->ResolveEventString(sh, evData[ei].name));
                            mv.stringArg = std::string(runtime->ResolveEventString(sh, evData[ei].stringArg));
                            firedMotionEvents.push_back(std::move(mv));
                        }
                    }
                }
                // The live editor only reads events from attached runtimes.
                // This world belongs to the preview, so discard its events after reading them.
                runtime->ClearEvents();
            }
        }
        if (!motionEditor_.IsPlaying()) {
            SyncMotionScrubNodePlayback(false);
        }
        if (stepped) {
            for (const auto& ev : firedMotionEvents) {
                AppendConsoleLog(
                    ConsoleSeverity::Info,
                    "Motion",
                    "Event '" + ev.name + "' (id=" + std::to_string(ev.eventId) +
                        ", arg=" + ev.stringArg + ")");
            }
        }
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
    if (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::MeshGltf && activeGltfClipPlaying_) {
        activeGltfClipTimeSec_ += std::max(0.0f, dtSeconds);
        RenderAssetPreviewAndPublishTexture();
    }
    if (audioPreviewPlaying_ && activeAudioLoaded_) {
        const float dur = static_cast<float>(std::max(0.20, activeAudioDurationSec_));
        activeAudioScrubNorm_ += std::max(0.0f, dtSeconds) / dur;
        if (activeAudioScrubNorm_ >= 1.0f) {
            activeAudioScrubNorm_ = 0.0f;
            audioPreviewPlaying_ = false;
            SyncAssetInspectorToUi();
        } else {
            (void)InvokeShellMethod(
                appHost_, "HostSetAudioScrubPosition",
                {aero::UnifiedValue{aero::FloatValue{activeAudioScrubNorm_}}});
        }
    }
    if (graphEditor_.Domain() == VisualGraphDomain::ShaderGraph &&
        activeEditorMode_ == EditorContextMode::Graph &&
        (config_.headless || IsShellPaneVisible("agraph") || IsShellPaneVisible("document_stage"))) {
        RenderShaderPreviewAndPublishTexture();
    }
    const auto t1 = std::chrono::steady_clock::now();

    const float currentDpi = appHost_.WindowHost().DpiScale();
    if (std::fabs(currentDpi - lastObservedDpiScale_) > 1e-3f) {
        lastObservedDpiScale_ = currentDpi;
        SyncStatusBarToUi();
    }
    if (motionEditor_.IsPlaying() || wasMotionPlaying) {
        SyncMotionPlaybackTickToUi();
    }
    if (motionEditor_.IsLoaded() && motionEditor_.IsAnim2d() && anim2dTurntableActive_) {
        if (const auto* a2 = motionEditor_.GetAnim2DAsset()) {
            const std::uint32_t ci = motionEditor_.ActiveClipIndex();
            if (ci < a2->clips.size()) {
                const auto dm = a2->clips[ci].dirMode;
                if (dm == aero_engine::anim2d::Anim2DDirectionMode::Single ||
                    dm == aero_engine::anim2d::Anim2DDirectionMode::FlipX2Way) {
                    anim2dTurntableActive_ = false;
                    SyncMotionStageToUi();
                } else {
                    const int step = (dm == aero_engine::anim2d::Anim2DDirectionMode::Way4)
                        ? 8
                        : ((dm == aero_engine::anim2d::Anim2DDirectionMode::Way8) ? 4 : 1);
                    const float interval = (step == 8) ? 0.65f : ((step == 4) ? 0.42f : 0.18f);
                    anim2dTurntableAccumSec_ += dtSeconds;
                    if (anim2dTurntableAccumSec_ >= interval) {
                        anim2dTurntableAccumSec_ = std::fmod(anim2dTurntableAccumSec_, interval);
                        const std::int32_t nextDir = (motionEditor_.Anim2DDirectionIndex() + step) % 32;
                        if (motionEditor_.SetAnim2DDirectionIndex(nextDir)) {
                            SyncMotionStageToUi();
                            SyncMotionTimelineToUi();
                            SyncStatusBarToUi();
                            (void)RenderMotionViewportAndPublishTexture();
                        }
                    }
                }
            }
        }
    }
    RenderSceneViewportIfNeeded(false);
    RenderMotionViewportIfNeeded(false);
    RenderGameViewportIfNeeded(false);
    RenderXamlPreviewViewportIfNeeded(false);
    RenderSequencerViewportIfNeeded(false);
    const auto t2 = std::chrono::steady_clock::now();

    const bool forceSync = config_.headless || appHost_.WindowHost().NeedsInitialPresent();
    appHost_.StepFrame(dtSeconds, forceSync);
    const bool uiActed = ProcessPendingUiMailbox();
    const bool resized =
        SyncSceneViewportSizeToLayout() ||
        SyncMotionViewportSizeToLayout() ||
        SyncGameViewportSizeToLayout() ||
        SyncXamlPreviewViewportSizeToLayout() ||
        SyncSequencerViewportSizeToLayout();
    bool xamlResynced = false;
    if (xamlBoundsDirty_) {
        xamlBoundsDirty_ = false;
        SyncXamlDesignerBoundsAndAdornerToUi();
        xamlResynced = true;
    }
    if (uiActed || resized || xamlResynced) {
        if (uiActed || resized) {
            RenderSceneViewportIfNeeded(resized);
            RenderMotionViewportIfNeeded(resized);
            RenderGameViewportIfNeeded(resized);
            RenderXamlPreviewViewportIfNeeded(resized);
            RenderSequencerViewportIfNeeded(resized);
        }
        appHost_.StepFrame(0.0f, forceSync);
    }
    SyncVisibleAssetThumbnails(); // Use card layout/clip from the completed UI frame.
    PollXamlValidation();
    ApplyDeferredSceneSelectionUi();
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

    if (gameStatsHudEnabled_ || (ActiveRuntimeBridge().IsRunning() && (frameCounter_ % 10u == 0u))) {
        SyncGameViewportHudToUi();
    }
    if (ActiveRuntimeBridge().IsRunning() && HasExternalRuntimeConnected() &&
        outlinerRemotePieMode_ && (frameCounter_ % 15u == 0u) &&
        !(deferSceneSelectionForOutlinerMenu_ && sceneSelectionUiFrame_ != 0u)) {
        if (IsShellPaneVisible("hierarchy") || tearOff_.IsPaneTornOff("hierarchy")) {
            const auto started = std::chrono::steady_clock::now();
            SyncOutlinerToUi(true, &prof);
            prof.remoteHierarchyPolled = true;
            prof.remoteHierarchyMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - started).count();
        }
        if (selectedEntityId_ != 0u &&
            (IsShellPaneVisible("inspector") || tearOff_.IsPaneTornOff("inspector"))) {
            const auto started = std::chrono::steady_clock::now();
            SyncInspectorToUi(false, true);
            prof.remoteInspectorPolled = true;
            prof.remoteInspectorMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - started).count();
        }
    }

    (void)TickDocumentRecovery(static_cast<double>(dtSeconds));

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
        SyncSequencerPlaybackTickToUi();
    } else if (wasSequencerPlaying) {
        SyncSequencerToUi();
    }

    // Include all StepFrame work, including periodic remote UI, snapshots, and profiler UI itself.
    // SyncProfilerToUi reads prior completed frames intentionally.
    prof.frameRemainderMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t3).count();
    profiler_.RecordFrameProfile(prof);
}

void StudioWorkbenchSession::UpdateMouseCursor(bool isBusy) {
    CursorResolveContext ctx{};
    ctx.isCameraDragging = isCameraDragging_;
    ctx.isGizmoDragging = (activeGizmoAxis_ != StudioGizmoAxis::None);
    ctx.hasHoveredGizmoAxis = (hoveredGizmoAxis_ != StudioGizmoAxis::None);
    ctx.isBusy = isBusy;
    currentCursorShape_ = cursorManager_.ResolveCursor(appHost_, ctx);
    if (!isBusy && motionViewportNodeId_.IsValid() &&
        (IsMotionPointEditMode() || motionStagePanning_)) {
        const auto& input = appHost_.InputRouter();
        auto active = input.CapturedNode();
        if (!active.IsValid()) active = input.HoveredNode();
        // Override only the Motion canvas (or its capture), never the
        // toolbar, timeline, Scene viewport or other adjacent controls.
        for (int depth = 0; depth < 32 && active.IsValid(); ++depth) {
            if (active == motionViewportNodeId_) {
                currentCursorShape_ = motionStagePanning_ ? StudioCursorShape::Move : motionPointCursor_;
                break;
            }
            const auto* node = appHost_.World().GetNode(active);
            if (!node || !node->alive) break;
            active = node->parent;
        }
    }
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

    auto clearStalePresentedDesktopDirty = [&]() noexcept {
        // In boundView_ (D3D11/Vulkan) desktop mode, NativeWindowHost::TickAndPresentFrame
        // renders through boundView_ (which syncs and clears VisualWorld dirty flags) without
        // invoking desktopHost_->TickUi(), leaving desktopHost_'s hasDirtyLayout_ latched true.
        // Clear that stale flag once the frame is presented and world/anim/input are clean so
        // RunDesktopLoop enters true 0% CPU idle sleep.
        if (!config_.headless &&
            appHost_.WindowHost().IsInitialized() &&
            !appHost_.WindowHost().IsHeadless() &&
            !appHost_.WindowHost().NeedsInitialPresent() &&
            !appHost_.World().HasAnyDirty() &&
            !appHost_.AnimEngine().HasActiveAnimations() &&
            !appHost_.InputRouter().HasPendingEvents()) {
            appHost_.DesktopHost().SetStateFlags(false, false, false, false);
        }
    };

    StepFrame(1.0f / 60.0f);
    SyncStatusBarToUi();
    appHost_.StepFrame(0.0f, true);
    clearStalePresentedDesktopDirty();

    std::uint64_t renderedFrames = 1u;
    auto lastStepClock = std::chrono::steady_clock::now();
    bool wasIdleSleeping = false;
    auto lastUiActivity = lastStepClock;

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

        const bool watchingDaemon =
            externalRuntimeBridge_ != nullptr && externalRuntimeBridge_->ChildProcessId() != 0u;
        const std::int32_t waitMs = (!continuous && maxFrames == 0u) ? (watchingDaemon ? 60 : 250) : 0;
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
            if (watchingDaemon && externalRuntimeBridge_->NeedsDaemonRecovery() &&
                externalRuntimeBridge_->CheckAndRecoverDaemon(schemaDoc_.SerializeToText())) {
                // Fall through immediately to StepFrame so viewports and telemetry refresh within <150ms
            } else {
                const float quietDt = std::clamp(
                    std::chrono::duration<float>(afterPump - iterStart).count(), 0.0f, 1.0f);
                const std::uint64_t revBefore = transactionBus_.Revision();
                const std::size_t logsBefore = consoleEntries_.size();
                PollBackgroundAssetChanges();
                PollAndAutoRedockClosedTearOffWindows();
                const bool mailboxActed = ProcessPendingUiMailbox();
                const bool didAutoSave = TickDocumentRecovery(static_cast<double>(quietDt));
                if (!mailboxActed &&
                    !didAutoSave &&
                    transactionBus_.Revision() == revBefore &&
                    consoleEntries_.size() == logsBefore &&
                    !appHost_.World().HasAnyDirty() &&
                    !appHost_.AnimEngine().HasActiveAnimations() &&
                    !HasContinuousDesktopActivity()) {
                    // Only service the deferred whole-pool pass after a real quiet wait:
                    // not at mouse-up, nor during the next input/paint frame.
                    if (!tilemapViewportPainting_ && sleptIdle &&
                        afterPump - lastUiActivity >= std::chrono::milliseconds(750)) {
                        appHost_.ServiceIdleUiGc();
                    }
                    wasIdleSleeping = true;
                    continue;
                }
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
        lastUiActivity = afterPump;
        wasIdleSleeping = false;

        const std::uint64_t framesBefore = appHost_.WindowHost().Telemetry().framesRendered;
        StepFrame(dt);
        if (winGeometryChanged) {
            if (xamlController_.Dom().ElementCount() > 0u) {
                xamlBoundsDirty_ = true;
            }
            appHost_.StepFrame(0.0f, true);
        }
        if (appHost_.WindowHost().Telemetry().framesRendered > framesBefore) {
            clearStalePresentedDesktopDirty();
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
