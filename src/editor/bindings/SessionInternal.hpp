#pragma once

#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero/render/rhi/D3D11RenderDevice.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace aero_studio::bridge {

struct ExternalBridgeLiveTelemetry {
    bool shmOpen = false;
    std::uint32_t liveEntityCount = 0u;
    std::uint32_t rhiDrawCalls = 0u;
    float cpuSimMs = 0.0f;
    std::uint64_t publishedFrameRev = 0u;
};

[[nodiscard]] bool QueryExternalBridgeLiveTelemetry(
    const ExternalProcessRuntimeBridge* bridge,
    ExternalBridgeLiveTelemetry& outTelemetry) noexcept;

} // namespace aero_studio::bridge

namespace aero_studio::detail {

[[nodiscard]] inline std::string ToUtf8GenericStr(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

[[nodiscard]] inline std::filesystem::path U8Path(std::string_view utf8) {
    return std::filesystem::u8path(utf8.begin(), utf8.end());
}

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
    hc.windowTitle = "AeroStudio — Unified 2D / 3D / UI Authoring Workbench";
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

inline bool ExtractGltfSubAssetNames(
    const std::filesystem::path& absPath,
    std::vector<std::string>& outMeshNames,
    std::vector<std::string>& outAnimNames,
    std::size_t* outNodeCount = nullptr,
    std::size_t* outMatCount = nullptr,
    std::size_t* outTexCount = nullptr) {
    outMeshNames.clear();
    outAnimNames.clear();
    std::ifstream in(absPath, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    const auto rawSize = in.tellg();
    if (rawSize <= 0) return false;
    const std::size_t fileSize = static_cast<std::size_t>(rawSize);
    in.seekg(0, std::ios::beg);

    std::string ext = ToUtf8GenericStr(absPath.extension());
    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

    std::string jsonText;
    if (ext == ".glb") {
        if (fileSize < 20u) return false;
        std::uint8_t hdr[20]{};
        if (!in.read(reinterpret_cast<char*>(hdr), 20)) return false;
        auto readU32 = [](const std::uint8_t* p) noexcept -> std::uint32_t {
            return static_cast<std::uint32_t>(p[0]) |
                   (static_cast<std::uint32_t>(p[1]) << 8u) |
                   (static_cast<std::uint32_t>(p[2]) << 16u) |
                   (static_cast<std::uint32_t>(p[3]) << 24u);
        };
        const std::uint32_t magic = readU32(hdr);
        const std::uint32_t chunkLen = readU32(hdr + 12u);
        const std::uint32_t chunkType = readU32(hdr + 16u);
        if (magic != 0x46546C67u || chunkType != 0x4E4F534Au || chunkLen == 0u ||
            chunkLen > 4u * 1024u * 1024u || 20u + chunkLen > fileSize) {
            return false;
        }
        jsonText.resize(chunkLen);
        if (!in.read(jsonText.data(), static_cast<std::streamsize>(chunkLen))) {
            return false;
        }
        while (!jsonText.empty() && (jsonText.back() == '\0' || jsonText.back() == ' ')) {
            jsonText.pop_back();
        }
    } else if (ext == ".gltf") {
        if (fileSize > 4u * 1024u * 1024u) return false;
        jsonText.resize(fileSize);
        if (!in.read(jsonText.data(), static_cast<std::streamsize>(fileSize))) {
            return false;
        }
    } else {
        return false;
    }

    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(jsonText, parseErr);
    if (!parsed.has_value() || !parsed->isObject()) return false;

    if (const auto* meshes = parsed->find("meshes"); meshes && meshes->isArray()) {
        const auto& arr = meshes->arrayValue();
        outMeshNames.reserve(arr.size());
        for (std::size_t i = 0u; i < arr.size(); ++i) {
            std::string mName;
            if (arr[i].isObject()) {
                if (const auto* nm = arr[i].find("name"); nm && nm->isString() && !nm->stringValue().empty()) {
                    mName = nm->stringValue();
                }
            }
            if (mName.empty()) {
                mName = "Mesh_" + std::to_string(i);
            }
            outMeshNames.push_back(std::move(mName));
        }
    }
    if (const auto* anims = parsed->find("animations"); anims && anims->isArray()) {
        const auto& arr = anims->arrayValue();
        outAnimNames.reserve(arr.size());
        for (std::size_t i = 0u; i < arr.size(); ++i) {
            std::string aName;
            if (arr[i].isObject()) {
                if (const auto* nm = arr[i].find("name"); nm && nm->isString() && !nm->stringValue().empty()) {
                    aName = nm->stringValue();
                }
            }
            if (aName.empty()) {
                aName = "Anim_" + std::to_string(i);
            }
            outAnimNames.push_back(std::move(aName));
        }
    }
    if (outNodeCount) {
        if (const auto* nds = parsed->find("nodes"); nds && nds->isArray()) {
            *outNodeCount = nds->arrayValue().size();
        }
    }
    if (outMatCount) {
        if (const auto* mats = parsed->find("materials"); mats && mats->isArray()) {
            *outMatCount = mats->arrayValue().size();
        }
    }
    if (outTexCount) {
        if (const auto* texs = parsed->find("textures"); texs && texs->isArray()) {
            *outTexCount = texs->arrayValue().size();
        }
    }
    return true;
}

inline bool InvokeShellMethod(
    aero::AeroAppHost& host,
    std::string_view methodName,
    const std::vector<aero::UnifiedValue>& args = {},
    aero::UnifiedValue* outReturn = nullptr) {
    const aero::ObjectRef rootObj = host.RootScriptObject();
    if (!rootObj.valid()) return false;
    return host.InvokeScriptMethod(rootObj, methodName, args, outReturn);
}

struct TilemapDocInfo {
    bool present = false;
    int width = 8;
    int height = 4;
    float tileSize = 1.0f;
    int tilesetCols = 4;
    int tilesetRows = 4;
    int layerCount = 1;
    bool autoTile = false;
    std::string tilesetPath;
    StudioColor color{1.0f, 1.0f, 1.0f, 1.0f};
};

[[nodiscard]] inline std::string EncodeTilemapRle64(const std::vector<int>& cells) {
    static constexpr char kB64[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    auto appendLe32 = [](std::vector<std::uint8_t>& out, std::uint32_t v) {
        out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
        out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
        out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
    };
    std::vector<std::uint8_t> raw;
    raw.reserve(4u + cells.size() * 2u);
    appendLe32(raw, static_cast<std::uint32_t>(cells.size()));
    std::size_t i = 0u;
    while (i < cells.size()) {
        const int val = cells[i];
        std::uint32_t run = 1u;
        while (i + run < cells.size() && cells[i + run] == val && run < 0xFFFFu) {
            ++run;
        }
        appendLe32(raw, run);
        appendLe32(raw, static_cast<std::uint32_t>(val));
        i += run;
    }
    std::string b64;
    b64.reserve(((raw.size() + 2u) / 3u) * 4u);
    for (std::size_t k = 0u; k < raw.size(); k += 3u) {
        const std::uint32_t b0 = raw[k];
        const std::uint32_t b1 = (k + 1u < raw.size()) ? raw[k + 1u] : 0u;
        const std::uint32_t b2 = (k + 2u < raw.size()) ? raw[k + 2u] : 0u;
        const std::uint32_t triple = (b0 << 16u) | (b1 << 8u) | b2;
        b64.push_back(kB64[(triple >> 18u) & 0x3Fu]);
        b64.push_back(kB64[(triple >> 12u) & 0x3Fu]);
        b64.push_back((k + 1u < raw.size()) ? kB64[(triple >> 6u) & 0x3Fu] : '=');
        b64.push_back((k + 2u < raw.size()) ? kB64[triple & 0x3Fu] : '=');
    }
    return "rle64:" + b64;
}

[[nodiscard]] inline bool DecodeTilemapCells(
    std::string_view rawStr,
    int expectedCount,
    std::vector<int>& outCells) {
    outCells.clear();
    while (!rawStr.empty() && (rawStr.front() == ' ' || rawStr.front() == '\t' || rawStr.front() == '"')) {
        rawStr.remove_prefix(1u);
    }
    while (!rawStr.empty() && (rawStr.back() == ' ' || rawStr.back() == '\t' || rawStr.back() == '\r' || rawStr.back() == '\n' || rawStr.back() == '"')) {
        rawStr.remove_suffix(1u);
    }
    if (rawStr.rfind("rle64:", 0) == 0) {
        std::string_view b64 = rawStr.substr(6u);
        std::vector<std::uint8_t> bytes;
        std::uint32_t val = 0u;
        int bits = -8;
        for (char ch : b64) {
            if (ch == '=') break;
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') continue;
            int d = -1;
            if (ch >= 'A' && ch <= 'Z') d = ch - 'A';
            else if (ch >= 'a' && ch <= 'z') d = ch - 'a' + 26;
            else if (ch >= '0' && ch <= '9') d = ch - '0' + 52;
            else if (ch == '+') d = 62;
            else if (ch == '/') d = 63;
            if (d < 0) return false;
            val = (val << 6u) | static_cast<std::uint32_t>(d);
            bits += 6;
            if (bits >= 0) {
                bytes.push_back(static_cast<std::uint8_t>((val >> static_cast<unsigned>(bits)) & 0xFFu));
                bits -= 8;
            }
        }
        auto readLe32 = [&](std::size_t& off, std::uint32_t& out) noexcept -> bool {
            if (off + 4u > bytes.size()) return false;
            out = static_cast<std::uint32_t>(bytes[off]) |
                  (static_cast<std::uint32_t>(bytes[off + 1u]) << 8u) |
                  (static_cast<std::uint32_t>(bytes[off + 2u]) << 16u) |
                  (static_cast<std::uint32_t>(bytes[off + 3u]) << 24u);
            off += 4u;
            return true;
        };
        std::size_t off = 0u;
        std::uint32_t total = 0u;
        if (!readLe32(off, total) || total > 1024u * 1024u) return false;
        outCells.reserve(total);
        while (off < bytes.size() && outCells.size() < total) {
            std::uint32_t run = 0u, v32 = 0u;
            if (!readLe32(off, run) || !readLe32(off, v32) || run == 0u) break;
            const std::size_t cap = std::min<std::size_t>(run, total - outCells.size());
            outCells.insert(outCells.end(), cap, static_cast<int>(v32));
        }
    } else if (!rawStr.empty()) {
        std::size_t pos = 0u;
        while (pos <= rawStr.size()) {
            const std::size_t cm = rawStr.find(',', pos);
            std::string_view tok = (cm == std::string_view::npos) ? rawStr.substr(pos) : rawStr.substr(pos, cm - pos);
            while (!tok.empty() && tok.front() == ' ') tok.remove_prefix(1u);
            while (!tok.empty() && tok.back() == ' ') tok.remove_suffix(1u);
            if (!tok.empty()) {
                outCells.push_back(std::atoi(std::string(tok).c_str()));
            }
            if (cm == std::string_view::npos) break;
            pos = cm + 1u;
        }
    }
    if (expectedCount > 0 && outCells.size() < static_cast<std::size_t>(expectedCount)) {
        outCells.resize(static_cast<std::size_t>(expectedCount), 0);
    } else if (expectedCount > 0 && outCells.size() > static_cast<std::size_t>(expectedCount)) {
        outCells.resize(static_cast<std::size_t>(expectedCount));
    }
    return true;
}

[[nodiscard]] inline TilemapDocInfo ReadTilemapDocInfo(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId) {
    TilemapDocInfo info{};
    const auto* tn = doc.FindTreeNode(entityId);
    if (!tn) return info;
    if (std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), "Tilemap2D") == tn->attachedCardIds.end()) {
        return info;
    }
    info.present = true;

    const std::string dims = doc.GetPropertyValue(entityId, "Tilemap2D", "dims");
    if (!dims.empty()) {
        const auto c1 = dims.find(',');
        if (c1 != std::string::npos) {
            const int w = std::atoi(dims.substr(0u, c1).c_str());
            if (w > 0) info.width = std::clamp(w, 1, 256);
            const auto c2 = dims.find(',', c1 + 1u);
            const std::string hTok = (c2 != std::string::npos) ? dims.substr(c1 + 1u, c2 - (c1 + 1u)) : dims.substr(c1 + 1u);
            const int h = std::atoi(hTok.c_str());
            if (h > 0) info.height = std::clamp(h, 1, 256);
            if (c2 != std::string::npos) {
                const float ts = std::strtof(dims.substr(c2 + 1u).c_str(), nullptr);
                if (ts > 0.01f) info.tileSize = std::clamp(ts, 0.05f, 32.0f);
            }
        }
    }
    auto tryIntProp = [&](std::string_view k, int& dst, int lo, int hi) {
        const std::string s = doc.GetPropertyValue(entityId, "Tilemap2D", k);
        if (!s.empty()) {
            const int v = std::atoi(s.c_str());
            if (v >= lo) dst = std::clamp(v, lo, hi);
        }
    };
    tryIntProp("Columns", info.width, 1, 256);
    tryIntProp("Width", info.width, 1, 256);
    tryIntProp("Rows", info.height, 1, 256);
    tryIntProp("Height", info.height, 1, 256);
    tryIntProp("TilesetCols", info.tilesetCols, 1, 64);
    tryIntProp("TilesetRows", info.tilesetRows, 1, 64);
    tryIntProp("LayerCount", info.layerCount, 1, 8);

    const std::string tsGrid = doc.GetPropertyValue(entityId, "Tilemap2D", "tileset_grid");
    if (!tsGrid.empty()) {
        const auto cm = tsGrid.find(',');
        if (cm != std::string::npos) {
            const int tc = std::atoi(tsGrid.substr(0u, cm).c_str());
            const int tr = std::atoi(tsGrid.substr(cm + 1u).c_str());
            if (tc > 0) info.tilesetCols = std::clamp(tc, 1, 64);
            if (tr > 0) info.tilesetRows = std::clamp(tr, 1, 64);
        }
    }
    for (std::string_view k : {"CellSize", "TileSize"}) {
        const std::string s = doc.GetPropertyValue(entityId, "Tilemap2D", k);
        if (!s.empty()) {
            const float v = std::strtof(s.c_str(), nullptr);
            if (v > 0.01f) info.tileSize = std::clamp(v, 0.05f, 32.0f);
        }
    }
    for (std::string_view k : {"TilesetPath", "tileset_path", "tileset"}) {
        std::string s = doc.GetPropertyValue(entityId, "Tilemap2D", k);
        if (s.size() >= 2u && s.front() == '"' && s.back() == '"') {
            s = s.substr(1u, s.size() - 2u);
        }
        if (!s.empty()) {
            info.tilesetPath = std::move(s);
            break;
        }
    }
    for (std::string_view k : {"AutoTile", "auto_tile"}) {
        const std::string s = doc.GetPropertyValue(entityId, "Tilemap2D", k);
        if (!s.empty()) {
            info.autoTile = (s == "true" || s == "1" || s == "True");
            break;
        }
    }
    for (std::string_view k : {"Color", "color"}) {
        const std::string s = doc.GetPropertyValue(entityId, "Tilemap2D", k);
        if (!s.empty() && s.front() != '#') {
            float c[4] = {1.0f, 1.0f, 1.0f, 1.0f};
            std::size_t idx = 0u, pos = 0u;
            while (pos <= s.size() && idx < 4u) {
                const std::size_t cm = s.find(',', pos);
                const std::string tok = (cm == std::string::npos) ? s.substr(pos) : s.substr(pos, cm - pos);
                if (!tok.empty()) c[idx++] = std::strtof(tok.c_str(), nullptr);
                if (cm == std::string::npos) break;
                pos = cm + 1u;
            }
            if (idx >= 3u) {
                info.color = {c[0], c[1], c[2], idx >= 4u ? c[3] : 1.0f};
                break;
            }
        }
    }
    return info;
}

[[nodiscard]] inline std::vector<int> ReadTilemapLayerCells(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId,
    int layerIdx,
    int totalCells) {
    std::vector<int> out;
    std::string raw;
    if (layerIdx <= 0) {
        raw = doc.GetPropertyValue(entityId, "Tilemap2D", "Cells");
        if (raw.empty()) raw = doc.GetPropertyValue(entityId, "Tilemap2D", "cells");
    } else {
        raw = doc.GetPropertyValue(entityId, "Tilemap2D", "Layer" + std::to_string(layerIdx) + "Cells");
    }
    (void)DecodeTilemapCells(raw, totalCells, out);
    if (totalCells > 0 && out.size() != static_cast<std::size_t>(totalCells)) {
        out.resize(static_cast<std::size_t>(totalCells), 0);
    }
    return out;
}

inline void RecomputeTilemapAutoTilesRect(
    std::vector<int>& grid,
    int width,
    int height,
    int x0,
    int y0,
    int x1,
    int y1,
    int terrainBaseTileId = 1) noexcept {
    if (width <= 0 || height <= 0) return;
    const int baseId = std::max(1, terrainBaseTileId);
    const int cx0 = std::clamp(std::min(x0, x1), 0, width - 1);
    const int cx1 = std::clamp(std::max(x0, x1), 0, width - 1);
    const int cy0 = std::clamp(std::min(y0, y1), 0, height - 1);
    const int cy1 = std::clamp(std::max(y0, y1), 0, height - 1);
    auto solidAt = [&](int x, int y) noexcept -> bool {
        if (x < 0 || x >= width || y < 0 || y >= height) return false;
        const std::size_t idx = static_cast<std::size_t>(y * width + x);
        return idx < grid.size() && grid[idx] > 0;
    };
    for (int y = cy0; y <= cy1; ++y) {
        for (int x = cx0; x <= cx1; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y * width + x);
            if (idx >= grid.size() || grid[idx] <= 0) continue;
            int mask4 = 0;
            if (solidAt(x, y + 1)) mask4 |= 1; // North (+Y)
            if (solidAt(x + 1, y)) mask4 |= 2; // East  (+X)
            if (solidAt(x, y - 1)) mask4 |= 4; // South (-Y)
            if (solidAt(x - 1, y)) mask4 |= 8; // West  (-X)
            grid[idx] = baseId + mask4;
        }
    }
}

} // namespace aero_studio::detail
