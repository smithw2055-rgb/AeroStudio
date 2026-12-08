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

namespace TileCellFlagBits {
constexpr std::uint32_t kFlipH = 1u << 0;
constexpr std::uint32_t kFlipV = 1u << 1;
constexpr std::uint32_t kRot90Mask = 3u << 2;
constexpr std::uint32_t kRot90Shift = 2u;
constexpr std::uint32_t kElevationMask = 0xFFu << 4;
constexpr std::uint32_t kElevationShift = 4u;
constexpr std::uint32_t kSourceMask = 0xFFu << 12;
constexpr std::uint32_t kSourceShift = 12u;
constexpr std::uint32_t kNavShapeMask = 0xFu << 24;
constexpr std::uint32_t kNavShapeShift = 24u;
constexpr std::uint32_t kNavInvert = 1u << 28;

[[nodiscard]] inline constexpr std::uint32_t Pack(
    bool flipH, bool flipV, std::uint8_t rot90, int elevation = 0, int sourceId = 0) noexcept {
    const std::uint32_t clampedElev = static_cast<std::uint32_t>(std::clamp(elevation + 128, 0, 255));
    const std::uint32_t clampedSrc = static_cast<std::uint32_t>(std::clamp(sourceId, 0, 255));
    return (flipH ? kFlipH : 0u) |
           (flipV ? kFlipV : 0u) |
           ((static_cast<std::uint32_t>(rot90) & 3u) << kRot90Shift) |
           ((clampedElev & 0xFFu) << kElevationShift) |
           ((clampedSrc & 0xFFu) << kSourceShift);
}
[[nodiscard]] inline constexpr std::uint32_t PackWithNav(
    bool flipH, bool flipV, std::uint8_t rot90, int elevation, int sourceId, int navShape, bool navInvert = false) noexcept {
    const std::uint32_t ns = static_cast<std::uint32_t>(std::clamp(navShape, 0, 15)) & 0xFu;
    return Pack(flipH, flipV, rot90, elevation, sourceId) |
           (ns << kNavShapeShift) |
           (navInvert ? kNavInvert : 0u);
}
[[nodiscard]] inline constexpr bool FlipH(std::uint32_t f) noexcept { return (f & kFlipH) != 0u; }
[[nodiscard]] inline constexpr bool FlipV(std::uint32_t f) noexcept { return (f & kFlipV) != 0u; }
[[nodiscard]] inline constexpr std::uint8_t Rot90(std::uint32_t f) noexcept {
    return static_cast<std::uint8_t>((f & kRot90Mask) >> kRot90Shift);
}
[[nodiscard]] inline constexpr int Elevation(std::uint32_t f) noexcept {
    return (f == 0u) ? 0 : (static_cast<int>((f & kElevationMask) >> kElevationShift) - 128);
}
[[nodiscard]] inline constexpr int SourceId(std::uint32_t f) noexcept {
    return static_cast<int>((f & kSourceMask) >> kSourceShift);
}
[[nodiscard]] inline constexpr int NavShape(std::uint32_t f) noexcept {
    return static_cast<int>((f & kNavShapeMask) >> kNavShapeShift);
}
[[nodiscard]] inline constexpr bool NavInvert(std::uint32_t f) noexcept {
    return (f & kNavInvert) != 0u;
}
} // namespace TileCellFlagBits

struct TilemapDocInfo {
    bool present = false;
    bool isGridEntity = false;
    bool isLayerEntity = false;
    bool isLegacyTilemap2D = false;
    std::uint64_t gridEntityId = 0u;
    int width = 8;
    int height = 4;
    float tileSize = 1.0f;
    float cellSizeX = 0.0f;
    float cellSizeY = 0.0f;
    int gridShape = 0; // 0=Rectangle, 1=IsometricDiamond, 2=IsometricStaggered, 3=HexPointy, 4=HexFlat
    bool ySortEnabled = false;
    int tilesetCols = 4;
    int tilesetRows = 4;
    int layerCount = 1;
    int layerKind = 0; // 0=Visual, 1=Collision, 2=OneWayPlatform, 3=Navigation, 4=FogOfWar, 5=BuildGrid
    int layerMode = 0; // 0=Manual, 1=Derived, 2=Override
    float elevationStepY = 0.35f;
    int terrainSetId = 1;
    int sortingOrder = 0;
    bool autoTile = false;
    bool collisionEnabled = true;
    bool oneWayPlatform = false;
    std::uint32_t collisionLayer = 1u;
    std::string tilesetPath;
    std::string tileSetPath; // .atileset first-class TileSet asset path
    StudioColor color{1.0f, 1.0f, 1.0f, 1.0f};

    [[nodiscard]] float EffectiveCellW() const noexcept { return cellSizeX > 1e-4f ? cellSizeX : std::max(0.05f, tileSize); }
    [[nodiscard]] float EffectiveCellH() const noexcept { return cellSizeY > 1e-4f ? cellSizeY : std::max(0.05f, tileSize); }
};

[[nodiscard]] inline int ParseTileGridShapeIndex(std::string_view sv) noexcept {
    if (sv == "IsometricDiamond" || sv == "1") return 1;
    if (sv == "IsometricStaggered" || sv == "2") return 2;
    if (sv == "HexPointy" || sv == "3") return 3;
    if (sv == "HexFlat" || sv == "4") return 4;
    return 0;
}

[[nodiscard]] inline int ParseTileLayerModeIndex(std::string_view sv) noexcept {
    if (sv == "Derived" || sv == "1") return 1;
    if (sv == "Override" || sv == "2") return 2;
    return 0;
}

inline void TileGridCellToLocalXY(int gridShape, float cw, float ch, int tx, int ty, float& outX, float& outY) noexcept {
    const float w = std::max(0.05f, cw);
    const float h = std::max(0.05f, ch);
    switch (gridShape) {
    case 1:
        outX = static_cast<float>(tx - ty) * (w * 0.5f);
        outY = static_cast<float>(tx + ty) * (h * 0.5f);
        break;
    case 2:
        outX = (static_cast<float>(tx) + ((ty & 1) ? 0.5f : 0.0f) + 0.5f) * w;
        outY = (static_cast<float>(ty) + 0.5f) * (h * 0.5f);
        break;
    case 3:
        outX = (static_cast<float>(tx) + ((ty & 1) ? 0.5f : 0.0f) + 0.5f) * w;
        outY = (static_cast<float>(ty) + 0.5f) * (h * 0.75f);
        break;
    case 4:
        outX = (static_cast<float>(tx) + 0.5f) * (w * 0.75f);
        outY = (static_cast<float>(ty) + ((tx & 1) ? 0.5f : 0.0f) + 0.5f) * h;
        break;
    case 0:
    default:
        outX = (static_cast<float>(tx) + 0.5f) * w;
        outY = (static_cast<float>(ty) + 0.5f) * h;
        break;
    }
}

inline void TileGridLocalXYToCell(int gridShape, float cw, float ch, float lx, float ly, int& outTx, int& outTy) noexcept {
    const float w = std::max(0.05f, cw);
    const float h = std::max(0.05f, ch);
    switch (gridShape) {
    case 1: {
        const float halfW = std::max(1e-4f, w * 0.5f);
        const float halfH = std::max(1e-4f, h * 0.5f);
        const float fx = 0.5f * (lx / halfW + ly / halfH);
        const float fy = 0.5f * (ly / halfH - lx / halfW);
        outTx = static_cast<int>(std::lround(fx));
        outTy = static_cast<int>(std::lround(fy));
        break;
    }
    case 2: {
        const int row = static_cast<int>(std::floor(ly / std::max(1e-4f, h * 0.5f)));
        const float offX = (row & 1) ? (0.5f * w) : 0.0f;
        outTx = static_cast<int>(std::floor((lx - offX) / w));
        outTy = row;
        break;
    }
    case 3: {
        const int row = static_cast<int>(std::floor(ly / std::max(1e-4f, h * 0.75f)));
        const float offX = (row & 1) ? (0.5f * w) : 0.0f;
        outTx = static_cast<int>(std::floor((lx - offX) / w));
        outTy = row;
        break;
    }
    case 4: {
        const int col = static_cast<int>(std::floor(lx / std::max(1e-4f, w * 0.75f)));
        const float offY = (col & 1) ? (0.5f * h) : 0.0f;
        outTx = col;
        outTy = static_cast<int>(std::floor((ly - offY) / h));
        break;
    }
    case 0:
    default:
        outTx = static_cast<int>(std::floor(lx / w));
        outTy = static_cast<int>(std::floor(ly / h));
        break;
    }
}

[[nodiscard]] inline bool IsTilemapCardId(std::string_view cardId) noexcept {
    return cardId == "TilemapGrid" || cardId == "TilemapLayer" || cardId == "Tilemap2D";
}

[[nodiscard]] inline bool NodeHasCardId(const bridge::SchemaTreeNode* tn, std::string_view cid) noexcept {
    if (!tn) return false;
    return std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), cid) != tn->attachedCardIds.end();
}

[[nodiscard]] inline int ParseTilemapLayerKindIndex(std::string_view sv) noexcept {
    if (sv == "Collision" || sv == "1") return 1;
    if (sv == "OneWayPlatform" || sv == "2") return 2;
    if (sv == "Navigation" || sv == "3") return 3;
    if (sv == "FogOfWar" || sv == "4") return 4;
    if (sv == "BuildGrid" || sv == "5") return 5;
    return 0;
}

[[nodiscard]] inline const char* TilemapLayerKindShortTag(int kind) noexcept {
    switch (kind) {
        case 1: return "COL";
        case 2: return "1WAY";
        case 3: return "NAV";
        case 4: return "FOG";
        case 5: return "GRID";
        default: return "VIS";
    }
}

[[nodiscard]] inline std::uint64_t FindAncestorTilemapGridId(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId) noexcept {
    const auto* tn = doc.FindTreeNode(entityId);
    if (!tn) return 0u;
    std::uint64_t cur = tn->parentId;
    int guard = 0;
    while (cur != 0u && guard++ < 64) {
        const auto* ptn = doc.FindTreeNode(cur);
        if (!ptn) break;
        if (NodeHasCardId(ptn, "TilemapGrid")) return cur;
        cur = ptn->parentId;
    }
    return 0u;
}

[[nodiscard]] inline std::vector<std::uint64_t> CollectGridTilemapLayerIds(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t gridEntityId) {
    std::vector<std::uint64_t> out;
    if (gridEntityId == 0u) return out;
    for (const auto& nr : doc.Nodes()) {
        if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "TilemapLayer") == nr.cardOrder.end()) continue;
        if (nr.meta.parentId == gridEntityId || FindAncestorTilemapGridId(doc, nr.meta.nodeId) == gridEntityId) {
            out.push_back(nr.meta.nodeId);
        }
    }
    return out;
}

[[nodiscard]] inline bool IsNodeOrAncestorLocked(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId) noexcept {
    std::uint64_t cur = entityId;
    int guard = 0;
    while (cur != 0u && guard++ < 64) {
        const auto* tn = doc.FindTreeNode(cur);
        if (!tn) break;
        if (tn->locked) return true;
        cur = tn->parentId;
    }
    return false;
}

[[nodiscard]] inline bool IsNodeHierarchyActive(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId) noexcept {
    std::uint64_t cur = entityId;
    int guard = 0;
    while (cur != 0u && guard++ < 64) {
        const auto* tn = doc.FindTreeNode(cur);
        if (!tn) break;
        if (!tn->active) return false;
        cur = tn->parentId;
    }
    return true;
}

[[nodiscard]] inline bool ComputeNodeWorldPos(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId,
    float& outX,
    float& outY,
    float& outZ) {
    if (entityId == 0u || !doc.NodeExists(entityId)) return false;
    std::vector<std::uint64_t> chain;
    std::uint64_t cur = entityId;
    int guard = 0;
    while (cur != 0u && guard++ < 64) {
        const auto* tn = doc.FindTreeNode(cur);
        if (!tn) break;
        chain.push_back(cur);
        cur = tn->parentId;
    }
    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
    float accumSx = 1.0f, accumSy = 1.0f, accumSz = 1.0f;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        const std::uint64_t nid = *it;
        const float px = std::strtof(doc.GetPropertyValue(nid, "Transform", "Position.X").c_str(), nullptr);
        const float py = std::strtof(doc.GetPropertyValue(nid, "Transform", "Position.Y").c_str(), nullptr);
        const float pz = std::strtof(doc.GetPropertyValue(nid, "Transform", "Position.Z").c_str(), nullptr);
        wx += px * accumSx;
        wy += py * accumSy;
        wz += pz * accumSz;
        const std::string sxS = doc.GetPropertyValue(nid, "Transform", "Scale.X");
        const std::string syS = doc.GetPropertyValue(nid, "Transform", "Scale.Y");
        const std::string szS = doc.GetPropertyValue(nid, "Transform", "Scale.Z");
        if (!sxS.empty()) accumSx *= std::strtof(sxS.c_str(), nullptr);
        if (!syS.empty()) accumSy *= std::strtof(syS.c_str(), nullptr);
        if (!szS.empty()) accumSz *= std::strtof(szS.c_str(), nullptr);
    }
    outX = wx;
    outY = wy;
    outZ = wz;
    return true;
}

inline void ReadNodeWorldScaleXY(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId,
    float& outSx,
    float& outSy) {
    float sx = 1.0f, sy = 1.0f;
    std::uint64_t cur = entityId;
    int guard = 0;
    while (cur != 0u && guard++ < 64) {
        const auto* tn = doc.FindTreeNode(cur);
        if (!tn) break;
        const std::string sxS = doc.GetPropertyValue(cur, "Transform", "Scale.X");
        const std::string syS = doc.GetPropertyValue(cur, "Transform", "Scale.Y");
        if (!sxS.empty()) sx *= std::fabs(std::strtof(sxS.c_str(), nullptr));
        if (!syS.empty()) sy *= std::fabs(std::strtof(syS.c_str(), nullptr));
        cur = tn->parentId;
    }
    outSx = std::max(0.05f, sx);
    outSy = std::max(0.05f, sy);
}

[[nodiscard]] inline std::uint64_t FindPrimaryTilemapEntityId(const bridge::SchemaDocumentModel& doc) {
    for (const auto& nr : doc.Nodes()) {
        if (!IsNodeHierarchyActive(doc, nr.meta.nodeId)) continue;
        if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "TilemapLayer") != nr.cardOrder.end() &&
            !IsNodeOrAncestorLocked(doc, nr.meta.nodeId)) {
            return nr.meta.nodeId;
        }
    }
    for (const auto& nr : doc.Nodes()) {
        if (!IsNodeHierarchyActive(doc, nr.meta.nodeId)) continue;
        if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "TilemapLayer") != nr.cardOrder.end()) {
            return nr.meta.nodeId;
        }
    }
    for (const auto& nr : doc.Nodes()) {
        if (!IsNodeHierarchyActive(doc, nr.meta.nodeId)) continue;
        if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "Tilemap2D") != nr.cardOrder.end() &&
            !IsNodeOrAncestorLocked(doc, nr.meta.nodeId)) {
            return nr.meta.nodeId;
        }
    }
    for (const auto& nr : doc.Nodes()) {
        if (!IsNodeHierarchyActive(doc, nr.meta.nodeId)) continue;
        if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "Tilemap2D") != nr.cardOrder.end()) {
            return nr.meta.nodeId;
        }
    }
    for (const auto& nr : doc.Nodes()) {
        if (!IsNodeHierarchyActive(doc, nr.meta.nodeId)) continue;
        if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "TilemapGrid") != nr.cardOrder.end()) {
            return nr.meta.nodeId;
        }
    }
    return 0u;
}

[[nodiscard]] inline bool SceneHasAnyTilemap(const bridge::SchemaDocumentModel& doc) {
    for (const auto& nr : doc.Nodes()) {
        if (!IsNodeHierarchyActive(doc, nr.meta.nodeId)) continue;
        if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "TilemapGrid") != nr.cardOrder.end() ||
            std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "TilemapLayer") != nr.cardOrder.end() ||
            std::find(nr.cardOrder.begin(), nr.cardOrder.end(), "Tilemap2D") != nr.cardOrder.end()) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] inline std::uint64_t ResolveTilemapPaintTargetId(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId) {
    if (entityId == 0u) return 0u;
    const auto* tn = doc.FindTreeNode(entityId);
    if (!tn) return 0u;
    if (NodeHasCardId(tn, "TilemapLayer") || NodeHasCardId(tn, "Tilemap2D")) return entityId;
    if (NodeHasCardId(tn, "TilemapGrid")) {
        const auto children = CollectGridTilemapLayerIds(doc, entityId);
        for (const auto cid : children) {
            const auto* ctn = doc.FindTreeNode(cid);
            if (ctn && ctn->active && !ctn->locked) return cid;
        }
        if (!children.empty()) return children.front();
    }
    return 0u;
}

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

    const bool hasLayer = NodeHasCardId(tn, "TilemapLayer");
    const bool hasGrid = NodeHasCardId(tn, "TilemapGrid");
    const bool hasLegacy = NodeHasCardId(tn, "Tilemap2D");
    if (!hasLayer && !hasGrid && !hasLegacy) {
        return info;
    }

    auto readColorStr = [&](std::string_view cardId) {
        for (std::string_view k : {"Color", "color"}) {
            const std::string s = doc.GetPropertyValue(entityId, cardId, k);
            if (s.empty()) continue;
            if (s.front() == '#' && (s.size() == 7u || s.size() == 9u)) {
                auto hexByte = [](std::string_view h) -> float {
                    unsigned int v = 255u;
                    std::sscanf(std::string(h).c_str(), "%x", &v);
                    return static_cast<float>(v & 0xFFu) / 255.0f;
                };
                if (s.size() == 9u) {
                    info.color = {hexByte(s.substr(3u, 2u)), hexByte(s.substr(5u, 2u)), hexByte(s.substr(7u, 2u)), hexByte(s.substr(1u, 2u))};
                } else {
                    info.color = {hexByte(s.substr(1u, 2u)), hexByte(s.substr(3u, 2u)), hexByte(s.substr(5u, 2u)), 1.0f};
                }
                break;
            }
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
    };

    if (hasLayer) {
        info.present = true;
        info.isLayerEntity = true;
        info.gridEntityId = FindAncestorTilemapGridId(doc, entityId);
        if (info.gridEntityId != 0u) {
            auto readGridInt = [&](std::string_view k, int& dst, int lo, int hi) {
                const std::string s = doc.GetPropertyValue(info.gridEntityId, "TilemapGrid", k);
                if (!s.empty()) {
                    const int v = std::atoi(s.c_str());
                    if (v >= lo) dst = std::clamp(v, lo, hi);
                }
            };
            readGridInt("Width", info.width, 1, 4096);
            readGridInt("Height", info.height, 1, 4096);
            readGridInt("TilesetCols", info.tilesetCols, 1, 128);
            readGridInt("TilesetRows", info.tilesetRows, 1, 128);
            const std::string tsS = doc.GetPropertyValue(info.gridEntityId, "TilemapGrid", "TileSize");
            if (!tsS.empty()) {
                const float v = std::strtof(tsS.c_str(), nullptr);
                if (v > 0.01f) info.tileSize = std::clamp(v, 0.05f, 64.0f);
            }
            const std::string cxS = doc.GetPropertyValue(info.gridEntityId, "TilemapGrid", "CellSizeX");
            if (!cxS.empty()) info.cellSizeX = std::max(0.0f, std::strtof(cxS.c_str(), nullptr));
            const std::string cyS = doc.GetPropertyValue(info.gridEntityId, "TilemapGrid", "CellSizeY");
            if (!cyS.empty()) info.cellSizeY = std::max(0.0f, std::strtof(cyS.c_str(), nullptr));
            info.gridShape = ParseTileGridShapeIndex(doc.GetPropertyValue(info.gridEntityId, "TilemapGrid", "GridShape"));
            const std::string gys = doc.GetPropertyValue(info.gridEntityId, "TilemapGrid", "YSort");
            if (!gys.empty()) info.ySortEnabled = (gys == "true" || gys == "1" || gys == "True");
            std::string gPath = doc.GetPropertyValue(info.gridEntityId, "TilemapGrid", "TilesetPath");
            if (gPath.size() >= 2u && gPath.front() == '"' && gPath.back() == '"') gPath = gPath.substr(1u, gPath.size() - 2u);
            if (!gPath.empty()) info.tilesetPath = std::move(gPath);
            std::string gTsAsset = doc.GetPropertyValue(info.gridEntityId, "TilemapGrid", "TileSetPath");
            if (gTsAsset.size() >= 2u && gTsAsset.front() == '"' && gTsAsset.back() == '"') gTsAsset = gTsAsset.substr(1u, gTsAsset.size() - 2u);
            if (!gTsAsset.empty()) info.tileSetPath = std::move(gTsAsset);
        }
        auto tryLayerInt = [&](std::string_view k, int& dst, int lo, int hi) {
            const std::string s = doc.GetPropertyValue(entityId, "TilemapLayer", k);
            if (!s.empty()) {
                const int v = std::atoi(s.c_str());
                if (v > 0 && v >= lo) dst = std::clamp(v, lo, hi);
            }
        };
        tryLayerInt("Width", info.width, 1, 4096);
        tryLayerInt("Height", info.height, 1, 4096);
        tryLayerInt("TilesetCols", info.tilesetCols, 1, 128);
        tryLayerInt("TilesetRows", info.tilesetRows, 1, 128);
        const std::string lTs = doc.GetPropertyValue(entityId, "TilemapLayer", "TileSize");
        if (!lTs.empty()) {
            const float v = std::strtof(lTs.c_str(), nullptr);
            if (v > 0.01f) info.tileSize = std::clamp(v, 0.05f, 64.0f);
        }
        std::string lPath = doc.GetPropertyValue(entityId, "TilemapLayer", "TilesetPath");
        if (lPath.size() >= 2u && lPath.front() == '"' && lPath.back() == '"') lPath = lPath.substr(1u, lPath.size() - 2u);
        if (!lPath.empty()) {
            const bool layerChangedTileset = (lPath != info.tilesetPath);
            info.tilesetPath = std::move(lPath);
            if (layerChangedTileset) {
                const std::string lcStr = doc.GetPropertyValue(entityId, "TilemapLayer", "TilesetCols");
                const std::string lrStr = doc.GetPropertyValue(entityId, "TilemapLayer", "TilesetRows");
                const int lcVal = lcStr.empty() ? 0 : std::atoi(lcStr.c_str());
                const int lrVal = lrStr.empty() ? 0 : std::atoi(lrStr.c_str());
                if (lcVal <= 0) info.tilesetCols = 4;
                if (lrVal <= 0) info.tilesetRows = 4;
            }
        }
        std::string lTsAsset = doc.GetPropertyValue(entityId, "TilemapLayer", "TileSetPath");
        if (lTsAsset.size() >= 2u && lTsAsset.front() == '"' && lTsAsset.back() == '"') lTsAsset = lTsAsset.substr(1u, lTsAsset.size() - 2u);
        if (!lTsAsset.empty()) info.tileSetPath = std::move(lTsAsset);
        if (info.tileSetPath.empty() && info.tilesetPath.size() > 9u &&
            info.tilesetPath.rfind(".atileset") == info.tilesetPath.size() - 9u) {
            info.tileSetPath = info.tilesetPath;
        }
        const std::string lkStr = doc.GetPropertyValue(entityId, "TilemapLayer", "LayerKind");
        info.layerKind = ParseTilemapLayerKindIndex(lkStr);
        info.layerMode = ParseTileLayerModeIndex(doc.GetPropertyValue(entityId, "TilemapLayer", "LayerMode"));
        const std::string elS = doc.GetPropertyValue(entityId, "TilemapLayer", "ElevationStepY");
        if (!elS.empty()) info.elevationStepY = std::clamp(std::strtof(elS.c_str(), nullptr), 0.0f, 8.0f);
        const std::string lys = doc.GetPropertyValue(entityId, "TilemapLayer", "YSort");
        if (!lys.empty()) info.ySortEnabled = (lys == "true" || lys == "1" || lys == "True");
        const std::string tsetS = doc.GetPropertyValue(entityId, "TilemapLayer", "TerrainSetId");
        if (!tsetS.empty()) info.terrainSetId = std::max(0, std::atoi(tsetS.c_str()));
        const std::string sortStr = doc.GetPropertyValue(entityId, "TilemapLayer", "SortingOrder");
        if (!sortStr.empty()) info.sortingOrder = std::atoi(sortStr.c_str());
        const std::string atStr = doc.GetPropertyValue(entityId, "TilemapLayer", "AutoTile");
        info.autoTile = (atStr == "true" || atStr == "1" || atStr == "True");
        const std::string colStr = doc.GetPropertyValue(entityId, "TilemapLayer", "CollisionEnabled");
        if (!colStr.empty()) info.collisionEnabled = (colStr == "true" || colStr == "1" || colStr == "True");
        const std::string owStr = doc.GetPropertyValue(entityId, "TilemapLayer", "OneWayPlatform");
        info.oneWayPlatform = (owStr == "true" || owStr == "1" || owStr == "True");
        const std::string clStr = doc.GetPropertyValue(entityId, "TilemapLayer", "CollisionLayer");
        if (!clStr.empty()) info.collisionLayer = static_cast<std::uint32_t>(std::max(0, std::atoi(clStr.c_str())));
        readColorStr("TilemapLayer");
        if (info.gridEntityId != 0u) {
            info.layerCount = std::max(1, static_cast<int>(CollectGridTilemapLayerIds(doc, info.gridEntityId).size()));
        }
        return info;
    }

    if (hasGrid) {
        info.present = true;
        info.isGridEntity = true;
        info.gridEntityId = entityId;
        auto tryGridInt = [&](std::string_view k, int& dst, int lo, int hi) {
            const std::string s = doc.GetPropertyValue(entityId, "TilemapGrid", k);
            if (!s.empty()) {
                const int v = std::atoi(s.c_str());
                if (v >= lo) dst = std::clamp(v, lo, hi);
            }
        };
        tryGridInt("Width", info.width, 1, 4096);
        tryGridInt("Height", info.height, 1, 4096);
        tryGridInt("TilesetCols", info.tilesetCols, 1, 128);
        tryGridInt("TilesetRows", info.tilesetRows, 1, 128);
        const std::string tsS = doc.GetPropertyValue(entityId, "TilemapGrid", "TileSize");
        if (!tsS.empty()) {
            const float v = std::strtof(tsS.c_str(), nullptr);
            if (v > 0.01f) info.tileSize = std::clamp(v, 0.05f, 64.0f);
        }
        const std::string cxS = doc.GetPropertyValue(entityId, "TilemapGrid", "CellSizeX");
        if (!cxS.empty()) info.cellSizeX = std::max(0.0f, std::strtof(cxS.c_str(), nullptr));
        const std::string cyS = doc.GetPropertyValue(entityId, "TilemapGrid", "CellSizeY");
        if (!cyS.empty()) info.cellSizeY = std::max(0.0f, std::strtof(cyS.c_str(), nullptr));
        info.gridShape = ParseTileGridShapeIndex(doc.GetPropertyValue(entityId, "TilemapGrid", "GridShape"));
        const std::string gys = doc.GetPropertyValue(entityId, "TilemapGrid", "YSort");
        if (!gys.empty()) info.ySortEnabled = (gys == "true" || gys == "1" || gys == "True");
        std::string gPath = doc.GetPropertyValue(entityId, "TilemapGrid", "TilesetPath");
        if (gPath.size() >= 2u && gPath.front() == '"' && gPath.back() == '"') gPath = gPath.substr(1u, gPath.size() - 2u);
        info.tilesetPath = std::move(gPath);
        std::string gTsAsset = doc.GetPropertyValue(entityId, "TilemapGrid", "TileSetPath");
        if (gTsAsset.size() >= 2u && gTsAsset.front() == '"' && gTsAsset.back() == '"') gTsAsset = gTsAsset.substr(1u, gTsAsset.size() - 2u);
        info.tileSetPath = std::move(gTsAsset);
        if (info.tileSetPath.empty() && info.tilesetPath.size() > 9u &&
            info.tilesetPath.rfind(".atileset") == info.tilesetPath.size() - 9u) {
            info.tileSetPath = info.tilesetPath;
        }
        info.layerCount = static_cast<int>(CollectGridTilemapLayerIds(doc, entityId).size());
        return info;
    }

    info.present = true;
    info.isLegacyTilemap2D = true;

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
    tryIntProp("TilesetCols", info.tilesetCols, 1, 128);
    tryIntProp("TilesetRows", info.tilesetRows, 1, 128);
    tryIntProp("LayerCount", info.layerCount, 1, 8);

    const std::string tsGrid = doc.GetPropertyValue(entityId, "Tilemap2D", "tileset_grid");
    if (!tsGrid.empty()) {
        const auto cm = tsGrid.find(',');
        if (cm != std::string::npos) {
            const int tc = std::atoi(tsGrid.substr(0u, cm).c_str());
            const int tr = std::atoi(tsGrid.substr(cm + 1u).c_str());
            if (tc > 0) info.tilesetCols = std::clamp(tc, 1, 128);
            if (tr > 0) info.tilesetRows = std::clamp(tr, 1, 128);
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
    readColorStr("Tilemap2D");
    return info;
}

[[nodiscard]] inline std::vector<int> ReadTilemapLayerCells(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId,
    int layerIdx,
    int totalCells) {
    std::vector<int> out;
    std::string raw;
    const auto* tn = doc.FindTreeNode(entityId);
    if (NodeHasCardId(tn, "TilemapLayer")) {
        raw = doc.GetPropertyValue(entityId, "TilemapLayer", "Cells");
        if (raw.empty()) raw = doc.GetPropertyValue(entityId, "TilemapLayer", "cells");
    } else {
        if (layerIdx <= 0) {
            raw = doc.GetPropertyValue(entityId, "Tilemap2D", "Cells");
            if (raw.empty()) raw = doc.GetPropertyValue(entityId, "Tilemap2D", "cells");
        } else {
            raw = doc.GetPropertyValue(entityId, "Tilemap2D", "Layer" + std::to_string(layerIdx) + "Cells");
        }
    }
    (void)DecodeTilemapCells(raw, totalCells, out);
    if (totalCells > 0 && out.size() != static_cast<std::size_t>(totalCells)) {
        out.resize(static_cast<std::size_t>(totalCells), 0);
    }
    return out;
}

struct TileChunk16Data {
    int cx = 0;
    int cy = 0;
    std::array<int, 256> tileIds{};
    std::array<std::uint32_t, 256> flags{};

    [[nodiscard]] bool IsEmpty() const noexcept {
        for (int i = 0; i < 256; ++i) {
            if (tileIds[static_cast<std::size_t>(i)] != 0 || flags[static_cast<std::size_t>(i)] != 0u) return false;
        }
        return true;
    }
};

[[nodiscard]] inline int FloorDiv16(int v) noexcept {
    return (v >= 0) ? (v / 16) : ((v - 15) / 16);
}

[[nodiscard]] inline int FloorMod16(int v) noexcept {
    const int r = v % 16;
    return (r < 0) ? (r + 16) : r;
}

[[nodiscard]] inline bool ParseTilemapChunkValue(std::string_view raw, TileChunk16Data& outChunk) {
    outChunk = TileChunk16Data{};
    const std::size_t p1 = raw.find('|');
    if (p1 == std::string_view::npos) return false;
    const std::string_view coordSv = raw.substr(0u, p1);
    const std::size_t cm = coordSv.find(',');
    if (cm == std::string_view::npos) return false;
    outChunk.cx = std::atoi(std::string(coordSv.substr(0u, cm)).c_str());
    outChunk.cy = std::atoi(std::string(coordSv.substr(cm + 1u)).c_str());
    const std::size_t p2 = raw.find('|', p1 + 1u);
    const std::string_view idsBlob = (p2 == std::string_view::npos) ? raw.substr(p1 + 1u) : raw.substr(p1 + 1u, p2 - (p1 + 1u));
    const std::string_view flgBlob = (p2 == std::string_view::npos) ? std::string_view{} : raw.substr(p2 + 1u);
    std::vector<int> ids;
    if (!DecodeTilemapCells(idsBlob, 256, ids)) return false;
    for (std::size_t i = 0u; i < ids.size() && i < 256u; ++i) outChunk.tileIds[i] = ids[i];
    if (!flgBlob.empty()) {
        std::vector<int> flgs;
        if (DecodeTilemapCells(flgBlob, 256, flgs)) {
            for (std::size_t i = 0u; i < flgs.size() && i < 256u; ++i) {
                outChunk.flags[i] = static_cast<std::uint32_t>(flgs[i]);
            }
        }
    }
    return true;
}

[[nodiscard]] inline std::string FormatTilemapChunkValue(const TileChunk16Data& ch) {
    if (ch.IsEmpty()) return {};
    std::vector<int> ids(ch.tileIds.begin(), ch.tileIds.end());
    std::string out = std::to_string(ch.cx) + "," + std::to_string(ch.cy) + "|" + EncodeTilemapRle64(ids);
    bool anyFlags = false;
    for (std::uint32_t f : ch.flags) {
        if (f != 0u) { anyFlags = true; break; }
    }
    if (anyFlags) {
        std::vector<int> flgs(256u, 0);
        for (std::size_t i = 0u; i < 256u; ++i) flgs[i] = static_cast<int>(ch.flags[i]);
        out += "|" + EncodeTilemapRle64(flgs);
    }
    return out;
}

struct NavCellPolyData {
    int tx = 0;
    int ty = 0;
    bool invert = false;
    std::vector<float> normVerts;
};

[[nodiscard]] inline std::string NavPolyPropKey(int tx, int ty) {
    return "NavPoly." + std::to_string(tx) + "." + std::to_string(ty);
}

[[nodiscard]] inline bool ParseNavPolyValue(std::string_view raw, NavCellPolyData& out) {
    out = NavCellPolyData{};
    const std::size_t p1 = raw.find('|');
    const std::size_t p2 = (p1 != std::string_view::npos) ? raw.find('|', p1 + 1u) : std::string_view::npos;
    if (p1 == std::string_view::npos || p2 == std::string_view::npos) return false;
    const std::string_view coordSv = raw.substr(0u, p1);
    const std::size_t cm = coordSv.find(',');
    if (cm == std::string_view::npos) return false;
    out.tx = std::atoi(std::string(coordSv.substr(0u, cm)).c_str());
    out.ty = std::atoi(std::string(coordSv.substr(cm + 1u)).c_str());
    const std::string_view modeSv = raw.substr(p1 + 1u, p2 - (p1 + 1u));
    out.invert = (modeSv == "block" || modeSv == "1");
    const std::string_view ptsSv = raw.substr(p2 + 1u);
    std::size_t start = 0u;
    while (start <= ptsSv.size()) {
        const std::size_t comma = ptsSv.find(',', start);
        const std::string_view tok = (comma == std::string_view::npos)
            ? ptsSv.substr(start) : ptsSv.substr(start, comma - start);
        if (!tok.empty()) {
            out.normVerts.push_back(std::clamp(std::strtof(std::string(tok).c_str(), nullptr), 0.0f, 1.0f));
        }
        if (comma == std::string_view::npos) break;
        start = comma + 1u;
    }
    return out.normVerts.size() >= 6u && (out.normVerts.size() % 2u) == 0u;
}

[[nodiscard]] inline std::string FormatNavPolyValue(const NavCellPolyData& p) {
    if (p.normVerts.size() < 6u) return {};
    std::string out = std::to_string(p.tx) + "," + std::to_string(p.ty) + "|" + (p.invert ? "block|" : "walk|");
    char buf[24]{};
    for (std::size_t i = 0u; i < p.normVerts.size(); ++i) {
        if (i > 0u) out.push_back(',');
        std::snprintf(buf, sizeof(buf), "%.4f", std::clamp(p.normVerts[i], 0.0f, 1.0f));
        out += buf;
    }
    return out;
}

[[nodiscard]] inline std::vector<StudioVec2> BuildNavShapeNormPolygon(
    int navShape, bool flipH, bool flipV, int rot90) {
    std::vector<StudioVec2> pts;
    switch (navShape) {
    case 1: pts = {{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}}; break;
    case 2: pts = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 0.5f}, {0.0f, 0.5f}}; break;
    case 3: pts = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 0.5f}, {0.5f, 1.0f}, {0.0f, 1.0f}}; break;
    case 4: pts = {{0.5f, 0.0f}, {1.0f, 0.5f}, {0.5f, 1.0f}, {0.0f, 0.5f}}; break;
    default: pts = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}}; break;
    }
    const int r90 = rot90 & 3;
    for (StudioVec2& p : pts) {
        if (flipH) p.x = 1.0f - p.x;
        if (flipV) p.y = 1.0f - p.y;
        for (int r = 0; r < r90; ++r) {
            const float ox = p.x;
            const float oy = p.y;
            p.x = oy;
            p.y = 1.0f - ox;
        }
    }
    return pts;
}

[[nodiscard]] inline std::vector<StudioVec2> ReadCellEffectiveNavPolygon(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t layerEntityId,
    int tx,
    int ty,
    std::uint32_t cellFlags,
    bool& outInvert) {
    outInvert = TileCellFlagBits::NavInvert(cellFlags);
    const std::string polyRaw = doc.GetPropertyValue(layerEntityId, "TilemapLayer", NavPolyPropKey(tx, ty));
    if (!polyRaw.empty()) {
        NavCellPolyData p{};
        if (ParseNavPolyValue(polyRaw, p)) {
            outInvert = p.invert || outInvert;
            std::vector<StudioVec2> pts;
            pts.reserve(p.normVerts.size() / 2u);
            for (std::size_t i = 0u; i + 1u < p.normVerts.size(); i += 2u) {
                pts.push_back(StudioVec2{p.normVerts[i], p.normVerts[i + 1u]});
            }
            return pts;
        }
    }
    return BuildNavShapeNormPolygon(
        TileCellFlagBits::NavShape(cellFlags),
        TileCellFlagBits::FlipH(cellFlags),
        TileCellFlagBits::FlipV(cellFlags),
        TileCellFlagBits::Rot90(cellFlags));
}

inline const bridge::SchemaDocumentModel::NodeRecord* FindDocNodeRecord(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId) noexcept {
    for (const auto& nr : doc.Nodes()) {
        if (nr.meta.nodeId == entityId) return &nr;
    }
    return nullptr;
}

[[nodiscard]] inline bool RecordTilemapStrokeProp(
    bridge::SchemaDocumentModel& doc,
    bridge::ExternalProcessRuntimeBridge* extBridge,
    bool runtimeRunning,
    std::vector<StudioWorkbenchSession::TilemapPropDeltaEntry>* strokeDeltas,
    std::uint64_t entityId,
    std::string_view cardId,
    std::string_view propKey,
    std::string_view newVal) {
    if (strokeDeltas) {
        bool found = false;
        for (auto& d : *strokeDeltas) {
            if (d.entityId == entityId && d.cardId == cardId && d.propKey == propKey) {
                d.afterVal = std::string(newVal);
                found = true;
                break;
            }
        }
        if (!found) {
            StudioWorkbenchSession::TilemapPropDeltaEntry entry{};
            entry.entityId = entityId;
            entry.cardId = std::string(cardId);
            entry.propKey = std::string(propKey);
            entry.beforeVal = doc.GetPropertyValue(entityId, cardId, propKey);
            entry.afterVal = std::string(newVal);
            strokeDeltas->push_back(std::move(entry));
        }
    }
    const bool ok = doc.SetPropertyDirectWithoutUndo(entityId, cardId, propKey, newVal);
    if (ok && extBridge && extBridge->IsConnected() && !runtimeRunning) {
        (void)extBridge->SyncPatchProperty(entityId, std::string(cardId) + "/" + std::string(propKey), newVal);
    }
    return ok;
}

inline void EnumerateTilemapLayerChunks(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId,
    std::vector<TileChunk16Data>& outChunks) {
    outChunks.clear();
    const auto* nr = FindDocNodeRecord(doc, entityId);
    if (!nr) return;
    const auto cit = nr->cardProps.find("TilemapLayer");
    if (cit == nr->cardProps.end()) return;
    for (const auto& [pk, pv] : cit->second) {
        if (pk.rfind("Chunk.", 0) == 0 && !pv.empty()) {
            TileChunk16Data ch{};
            if (ParseTilemapChunkValue(pv, ch) && !ch.IsEmpty()) {
                outChunks.push_back(std::move(ch));
            }
        }
    }
}

[[nodiscard]] inline bool TilemapLayerUsesSparseChunks(const bridge::SchemaDocumentModel& doc, std::uint64_t entityId) noexcept {
    const auto* nr = FindDocNodeRecord(doc, entityId);
    if (!nr) return false;
    const auto cit = nr->cardProps.find("TilemapLayer");
    if (cit == nr->cardProps.end()) return false;
    for (const auto& [pk, pv] : cit->second) {
        if (pk.rfind("Chunk.", 0) == 0 && !pv.empty()) return true;
    }
    return false;
}

inline void ReadTilemapLayerCellAndFlags(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId,
    int layerIdx,
    int effW,
    int effH,
    int tx,
    int ty,
    int& outTileId,
    std::uint32_t& outFlags) {
    outTileId = 0;
    outFlags = 0u;
    const auto* tn = doc.FindTreeNode(entityId);
    if (NodeHasCardId(tn, "TilemapLayer")) {
        const int cx = FloorDiv16(tx);
        const int cy = FloorDiv16(ty);
        const std::string cKey = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
        const std::string rawChunk = doc.GetPropertyValue(entityId, "TilemapLayer", cKey);
        if (!rawChunk.empty()) {
            TileChunk16Data ch{};
            if (ParseTilemapChunkValue(rawChunk, ch)) {
                const int lx = FloorMod16(tx);
                const int ly = FloorMod16(ty);
                const std::size_t idx = static_cast<std::size_t>(ly * 16 + lx);
                outTileId = ch.tileIds[idx];
                outFlags = ch.flags[idx];
                return;
            }
        }
    }
    if (tx >= 0 && ty >= 0 && effW > 0 && effH > 0 && tx < effW && ty < effH) {
        const std::vector<int> dense = ReadTilemapLayerCells(doc, entityId, layerIdx, effW * effH);
        const std::size_t idx = static_cast<std::size_t>(ty * effW + tx);
        if (idx < dense.size()) outTileId = dense[idx];
    }
}

[[nodiscard]] inline std::vector<int> ReadTilemapLayerCellsOrChunks(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId,
    int layerIdx,
    int effW,
    int effH) {
    std::vector<int> grid = ReadTilemapLayerCells(doc, entityId, layerIdx, std::max(0, effW * effH));
    std::vector<TileChunk16Data> chunks;
    EnumerateTilemapLayerChunks(doc, entityId, chunks);
    if (!chunks.empty() && effW > 0 && effH > 0) {
        if (grid.size() < static_cast<std::size_t>(effW * effH)) {
            grid.resize(static_cast<std::size_t>(effW * effH), 0);
        }
        for (const auto& ch : chunks) {
            const int bx = ch.cx * 16;
            const int by = ch.cy * 16;
            for (int ly = 0; ly < 16; ++ly) {
                const int ty = by + ly;
                if (ty < 0 || ty >= effH) continue;
                for (int lx = 0; lx < 16; ++lx) {
                    const int tx = bx + lx;
                    if (tx < 0 || tx >= effW) continue;
                    grid[static_cast<std::size_t>(ty * effW + tx)] = ch.tileIds[static_cast<std::size_t>(ly * 16 + lx)];
                }
            }
        }
    }
    return grid;
}

inline void RecomputeTerrainInRectDoc(
    bridge::SchemaDocumentModel& doc,
    std::uint64_t entityId,
    int layerIdx,
    int effW,
    int effH,
    int x0,
    int y0,
    int x1,
    int y1,
    int tsetId,
    int fallbackTerrainId,
    const TileSetDocument* tileSet,
    const std::function<void(std::string_view cardId, std::string_view propKey, std::string_view val)>& setPropFn) {
    if (!tileSet) return;
    const auto* tn = doc.FindTreeNode(entityId);
    const bool isLayer = NodeHasCardId(tn, "TilemapLayer");
    if (!isLayer) return;

    const int minX = std::min(x0, x1);
    const int maxX = std::max(x0, x1);
    const int minY = std::min(y0, y1);
    const int maxY = std::max(y0, y1);

    auto getCellId = [&](int gx, int gy, std::uint32_t& outFlags) -> int {
        int id = 0;
        ReadTilemapLayerCellAndFlags(doc, entityId, layerIdx, effW, effH, gx, gy, id, outFlags);
        return id;
    };
    auto terrainOf = [&](int gx, int gy) -> int {
        std::uint32_t f = 0u;
        const int cid = getCellId(gx, gy, f);
        if (cid <= 0) return -1;
        if (const auto* td = tileSet->FindTile(cid)) {
            if (td->terrainSetId == tsetId && td->terrainId >= 0) return td->terrainId;
        }
        return fallbackTerrainId;
    };
    auto elevOf = [&](int gx, int gy) -> int {
        std::uint32_t f = 0u;
        const int cid = getCellId(gx, gy, f);
        const int flElev = TileCellFlagBits::Elevation(f);
        if (flElev != 0) return flElev;
        if (cid > 0) {
            if (const auto* td = tileSet->FindTile(cid)) return td->elevation;
        }
        return 0;
    };

    std::unordered_map<std::string, TileChunk16Data> dirtyChunks;
    auto loadOrSeedChunk = [&](int cx, int cy) -> TileChunk16Data& {
        const std::string key = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
        auto it = dirtyChunks.find(key);
        if (it != dirtyChunks.end()) return it->second;
        TileChunk16Data ch{};
        ch.cx = cx;
        ch.cy = cy;
        const std::string rawChunk = doc.GetPropertyValue(entityId, "TilemapLayer", key);
        if (!rawChunk.empty()) {
            (void)ParseTilemapChunkValue(rawChunk, ch);
        } else if (effW > 0 && effH > 0) {
            const std::vector<int> dense = ReadTilemapLayerCells(doc, entityId, 0, effW * effH);
            const int bx = cx * 16;
            const int by = cy * 16;
            for (int ly = 0; ly < 16; ++ly) {
                const int gy = by + ly;
                if (gy < 0 || gy >= effH) continue;
                for (int lx = 0; lx < 16; ++lx) {
                    const int gx = bx + lx;
                    if (gx < 0 || gx >= effW) continue;
                    const std::size_t didx = static_cast<std::size_t>(gy * effW + gx);
                    if (didx < dense.size()) ch.tileIds[static_cast<std::size_t>(ly * 16 + lx)] = dense[didx];
                }
            }
        }
        return dirtyChunks.emplace(key, std::move(ch)).first->second;
    };

    static constexpr int kDx[9] = {-1, 0, 1, -1, 0, 1, -1, 0, 1};
    static constexpr int kDy[9] = {1, 1, 1, 0, 0, 0, -1, -1, -1};
    struct PendingWrite { int gx, gy, tid; std::uint32_t flg; };
    std::vector<PendingWrite> writes;

    for (int gy = minY; gy <= maxY; ++gy) {
        for (int gx = minX; gx <= maxX; ++gx) {
            std::uint32_t oldFlags = 0u;
            const int curId = getCellId(gx, gy, oldFlags);
            if (curId <= 0) continue;
            const int cTerr = terrainOf(gx, gy);
            if (cTerr < 0) continue;
            std::array<int, 9> nt{};
            std::array<int, 9> ne{};
            for (int k = 0; k < 9; ++k) {
                nt[static_cast<std::size_t>(k)] = terrainOf(gx + kDx[k], gy + kDy[k]);
                ne[static_cast<std::size_t>(k)] = elevOf(gx + kDx[k], gy + kDy[k]);
            }
            const std::uint32_t seedHash =
                static_cast<std::uint32_t>(gx * 73856093) ^ static_cast<std::uint32_t>(gy * 19349663);
            const auto solved = tileSet->SolveTerrainCell(tsetId, cTerr, nt, ne, seedHash);
            if (solved.tileId > 0) {
                const int curElev = TileCellFlagBits::Elevation(oldFlags);
                const std::uint32_t nextFlags = TileCellFlagBits::Pack(
                    solved.flipH, solved.flipV, solved.rot90, curElev, TileCellFlagBits::SourceId(oldFlags));
                writes.push_back({gx, gy, solved.tileId, nextFlags});
            }
        }
    }

    for (const auto& w : writes) {
        TileChunk16Data& ch = loadOrSeedChunk(FloorDiv16(w.gx), FloorDiv16(w.gy));
        const std::size_t idx = static_cast<std::size_t>(FloorMod16(w.gy) * 16 + FloorMod16(w.gx));
        ch.tileIds[idx] = w.tid;
        ch.flags[idx] = w.flg;
    }
    for (const auto& [ck, ch] : dirtyChunks) {
        setPropFn("TilemapLayer", ck, FormatTilemapChunkValue(ch));
    }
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
