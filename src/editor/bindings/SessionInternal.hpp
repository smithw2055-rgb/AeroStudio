#pragma once

#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero/render/rhi/D3D11RenderDevice.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace aero_studio::detail {

[[nodiscard]] inline std::string ReadFileUtf8(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

inline bool WriteFileUtf8(const std::filesystem::path& path, std::string_view text) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return out.good();
}

[[nodiscard]] inline aero::RequestedBackend ResolveRequestedUiBackend(const WorkbenchConfig& cfg) noexcept {
    if (cfg.uiBackend != aero::RequestedBackend::Auto) {
        return cfg.uiBackend;
    }
    if (cfg.preferSoftwareRasterizer || cfg.rhiBackend == RhiBackendPreference::Software) {
        return aero::RequestedBackend::Software;
    }
    if (!cfg.headless) {
        if (cfg.rhiBackend == RhiBackendPreference::OpenGL33) {
            return aero::RequestedBackend::OpenGL;
        }
        if (cfg.rhiBackend == RhiBackendPreference::D3D11) {
            return aero::RequestedBackend::D3D11;
        }
    }
    return aero::RequestedBackend::Auto;
}

[[nodiscard]] inline aero::AeroAppHostConfig BuildHostConfig(const WorkbenchConfig& cfg) {
    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = cfg.windowWidth;
    hc.viewportHeight = cfg.windowHeight;
    hc.headless = cfg.headless;
    hc.requestedBackend = ResolveRequestedUiBackend(cfg);
    hc.preferSoftwareRasterizer =
        (hc.requestedBackend == aero::RequestedBackend::Software) ||
        (cfg.preferSoftwareRasterizer && hc.requestedBackend == aero::RequestedBackend::Auto);
    hc.enableHighDpi = cfg.enableHighDpi;
    hc.dpiScale = cfg.dpiScale;
    hc.enableStencilJit = cfg.enableStencilJit;
    hc.assetSearchDirs.push_back((cfg.studioRootDir / "ui").generic_string());
    hc.windowTitle = "AeroStudio — Self-Hosted UI & RealScript Authoring Workbench";
    return hc;
}

[[nodiscard]] inline bool HostSupportsOpenGlZeroCopy(const aero::AeroAppHost& host) noexcept {
    if (const aero::IRenderContext* ctx = host.WindowHost().RenderContext()) {
        return ctx->Kind() == aero::BackendKind::OpenGL;
    }
    const auto mode = host.WindowHost().Mode();
    return mode == aero::NativeWindowMode::Win32WglOpenGL ||
           mode == aero::NativeWindowMode::LinuxX11OpenGL ||
           mode == aero::NativeWindowMode::HeadlessOpenGL;
}

[[nodiscard]] inline bool HostSupportsD3D11ZeroCopy(
    const aero::AeroAppHost& host,
    void** outDevice = nullptr,
    void** outContext = nullptr) noexcept {
    if (outDevice) *outDevice = nullptr;
    if (outContext) *outContext = nullptr;
#ifdef _WIN32
    if (const aero::IRenderContext* ctx = host.WindowHost().RenderContext()) {
        if (ctx->Kind() == aero::BackendKind::D3D11 && ctx->Device() != nullptr) {
            auto* d3dDev = static_cast<aero::D3D11RenderDevice*>(ctx->Device());
            if (d3dDev->D3DDevice() != nullptr && d3dDev->ImmediateContext() != nullptr) {
                if (outDevice) *outDevice = d3dDev->D3DDevice();
                if (outContext) *outContext = d3dDev->ImmediateContext();
                return true;
            }
        }
    }
#endif
    return false;
}

inline bool PublishCpuRgbaTexture(
    aero::AeroAppHost& host,
    std::string_view uriKey,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t> rgbaPixels,
    bool flipY = false) {
    if (width == 0u || height == 0u || rgbaPixels.empty()) return false;
    aero::NativeTextureHandle handle{};
    handle.backend = aero::BackendKind::Software;
    handle.primary = 0u;
    handle.descriptor = 0u;
    handle.format = aero::TextureFormat::RGBA8_UNORM;
    handle.width = width;
    handle.height = height;
    handle.mipLevels = 1u;
    handle.isSrgb = false;
    handle.isPremultiplied = true;
    handle.flipY = flipY;
    return host.RegisterExternalViewportTexture(uriKey, handle, std::move(rgbaPixels));
}

inline bool PublishViewportFrameOutput(
    aero::AeroAppHost& host,
    std::string_view uriKey,
    bridge::ViewportFrameOutput& frame,
    std::vector<std::uint8_t>* outTearOffCopy = nullptr) {
    if (frame.gpuTexture.backend == aero::BackendKind::D3D11 &&
        frame.gpuTexture.primary != 0u &&
        HostSupportsD3D11ZeroCopy(host)) {
        if (outTearOffCopy && !frame.cpuFallback.empty()) {
            *outTearOffCopy = frame.cpuFallback;
        }
        return host.RegisterExternalViewportTexture(uriKey, frame.gpuTexture, {});
    }
    if (frame.gpuTexture.backend == aero::BackendKind::OpenGL &&
        frame.gpuTexture.primary != 0u &&
        HostSupportsOpenGlZeroCopy(host)) {
        if (outTearOffCopy && !frame.cpuFallback.empty()) {
            *outTearOffCopy = frame.cpuFallback;
        }
        return host.RegisterExternalViewportTexture(uriKey, frame.gpuTexture, {});
    }
    if (!frame.cpuFallback.empty() && frame.gpuTexture.width > 0u && frame.gpuTexture.height > 0u) {
        if (outTearOffCopy) {
            *outTearOffCopy = frame.cpuFallback;
        }
        return PublishCpuRgbaTexture(
            host,
            uriKey,
            frame.gpuTexture.width,
            frame.gpuTexture.height,
            std::move(frame.cpuFallback),
            frame.gpuTexture.flipY);
    }
    return false;
}

[[nodiscard]] inline bool ReadHostStringMember(
    const aero::AeroAppHost& host,
    aero::ObjectRef obj,
    std::string_view memberName,
    std::string& outStr) {
    aero::UnifiedValue v{};
    if (!host.ReadScriptMember(obj, memberName, v)) return false;
    if (const auto* sv = std::get_if<aero::StringValue>(&v)) {
        outStr = sv->str();
        return true;
    }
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

[[nodiscard]] inline bool ReadUnifiedValueString(
    const aero::AeroAppHost& host,
    const aero::UnifiedValue& v,
    std::string& outStr) {
    if (const auto* sv = std::get_if<aero::StringValue>(&v)) {
        outStr = sv->str();
        return true;
    }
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

[[nodiscard]] inline aero::VisualNodeId ResolveScriptElementVisualNode(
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

class MoveAssetAndRewriteSchemaCommand final : public IEditorCommand {
public:
    MoveAssetAndRewriteSchemaCommand(
        AssetDatabase& assetDb,
        bridge::SchemaDocumentModel& schemaDoc,
        std::string oldRelPath,
        std::string newRelPath)
        : assetDb_(assetDb),
          schemaDoc_(schemaDoc),
          oldRelPath_(std::move(oldRelPath)),
          newRelPath_(std::move(newRelPath)) {}

    bool Execute() override {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool ok = assetDb_.MoveAsset(oldRelPath_, newRelPath_, nullptr);
        if (ok) {
            (void)assetDb_.UpdateAssetPathReferences(oldRelPath_, newRelPath_, nullptr);
            (void)schemaDoc_.RewriteAssetPaths(oldRelPath_, newRelPath_);
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        return ok;
    }

    void Undo() override {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        if (assetDb_.MoveAsset(newRelPath_, oldRelPath_, nullptr)) {
            (void)assetDb_.UpdateAssetPathReferences(newRelPath_, oldRelPath_, nullptr);
            (void)schemaDoc_.RewriteAssetPaths(newRelPath_, oldRelPath_);
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();
    }

    [[nodiscard]] std::string Description() const override {
        return "Move Asset " + oldRelPath_ + " -> " + newRelPath_;
    }

private:
    AssetDatabase& assetDb_;
    bridge::SchemaDocumentModel& schemaDoc_;
    std::string oldRelPath_;
    std::string newRelPath_;
};

[[nodiscard]] inline std::string FlattenSingleLine(std::string s) {
    for (char& c : s) {
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
    }
    return s;
}

[[nodiscard]] inline const char* ShadingModeLabel(StudioShadingMode mode) noexcept {
    switch (mode) {
        case StudioShadingMode::Lit: return "Lit";
        case StudioShadingMode::Unlit: return "Unlit";
        case StudioShadingMode::Wireframe: return "Wireframe";
        case StudioShadingMode::Normals: return "Normals";
        case StudioShadingMode::EntityIdDebug: return "EntityID";
    }
    return "Lit";
}

[[nodiscard]] inline const char* VcsBadgeForStatus(VcsFileStatus st) noexcept {
    switch (st) {
        case VcsFileStatus::Modified: return "[M]";
        case VcsFileStatus::Added: return "[A]";
        case VcsFileStatus::Untracked: return "[?]";
        case VcsFileStatus::Conflict: return "[!]";
        case VcsFileStatus::Clean: default: return "";
    }
}

[[nodiscard]] inline bool SourceMentionsEditorModule(std::string_view code) noexcept {
    return code.find("import Aero.Editor") != std::string_view::npos;
}

[[nodiscard]] inline bool SourceMentionsPluginAttribute(std::string_view code) noexcept {
    return code.find("[MenuItem") != std::string_view::npos ||
           code.find("[ToolbarButton") != std::string_view::npos ||
           code.find("[ContextMenu") != std::string_view::npos ||
           code.find("[EditorPane") != std::string_view::npos ||
           code.find("[CustomEditor") != std::string_view::npos ||
           code.find("[PropertyDrawer") != std::string_view::npos ||
           code.find("[SceneGizmo") != std::string_view::npos ||
           code.find("[AssetImporter") != std::string_view::npos;
}

} // namespace aero_studio::detail
