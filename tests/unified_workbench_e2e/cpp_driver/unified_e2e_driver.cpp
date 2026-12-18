#include "aero/motion/MotionVisualExtension.hpp"
#include "aero/motion/MotionBinaryCodec.hpp"
#include "aero/runtime/AssemblyRuntimeRegistry.hpp"
#include "aero/visual/VisualInputRouter.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/core/EditorCommandBus.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/core/ProjectValidator.hpp"
#include "aero_studio/editors/MotionAuthoringController.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "realscript/text/AssetGuid.h"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

namespace {

using realscript::tooling::Json;

struct CliOptions {
    std::filesystem::path projectDir;
    std::filesystem::path scriptPath;
    std::filesystem::path outPath;
    std::filesystem::path studioRoot = AEROSTUDIO_ROOT_DIR;
    std::filesystem::path runtimeHostExe;
    std::string lang = "en";
    std::string theme = "DarkSlate";
    std::uint32_t width = 1440u;
    std::uint32_t height = 860u;
    float dpiScale = 1.0f;
    aero_studio::RhiBackendPreference rhiBackend = aero_studio::RhiBackendPreference::Software;
    bool enableRuntimeHost = false;
    bool noUi = false;
};

template <typename T, typename = void>
struct HasAllowRuntimeHostInHeadless : std::false_type {};

template <typename T>
struct HasAllowRuntimeHostInHeadless<
    T,
    std::void_t<decltype(std::declval<T&>().allowRuntimeHostInHeadless)>> : std::true_type {};

template <typename Cfg>
void EnableHeadlessRuntimeHostOnConfig(Cfg& cfg, bool enabled) {
    cfg.forceAutoSpawnInHeadless = enabled;
    if constexpr (HasAllowRuntimeHostInHeadless<Cfg>::value) {
        cfg.allowRuntimeHostInHeadless = enabled;
    }
}

template <typename T, typename = void>
struct HasGltfAnimNames : std::false_type {};
template <typename T>
struct HasGltfAnimNames<T, std::void_t<decltype(std::declval<const T&>().animNames)>> : std::true_type {};

template <typename T, typename = void>
struct HasGltfJointNames : std::false_type {};
template <typename T>
struct HasGltfJointNames<T, std::void_t<decltype(std::declval<const T&>().jointNames)>> : std::true_type {};

template <typename T, typename = void>
struct HasGltfImportScale : std::false_type {};
template <typename T>
struct HasGltfImportScale<T, std::void_t<decltype(std::declval<const T&>().importScale)>> : std::true_type {};

template <typename T, typename = void>
struct HasPhysicsBackend3D : std::false_type {};
template <typename T>
struct HasPhysicsBackend3D<T, std::void_t<decltype(std::declval<const T&>().physicsBackend3D)>> : std::true_type {};

template <typename GltfStats>
void PopulateOptionalGltfStatsJson(const GltfStats& gs, Json::Object& gltfObj) {
    if constexpr (HasGltfAnimNames<GltfStats>::value) {
        Json::Array arr;
        for (const auto& s : gs.animNames) arr.emplace_back(s);
        gltfObj["anim_names"] = Json(std::move(arr));
    }
    if constexpr (HasGltfJointNames<GltfStats>::value) {
        Json::Array arr;
        for (const auto& s : gs.jointNames) arr.emplace_back(s);
        gltfObj["joint_names"] = Json(std::move(arr));
    }
    if constexpr (HasGltfImportScale<GltfStats>::value) {
        gltfObj["import_scale"] = Json(static_cast<double>(gs.importScale));
    }
}

template <typename ProjSettings>
void PopulateOptionalProjectSettings3DJson(const ProjSettings& ps, Json::Object& psObj) {
    if constexpr (HasPhysicsBackend3D<ProjSettings>::value) {
        psObj["physics_backend_3d"] = Json(ps.physicsBackend3D);
    }
}

[[nodiscard]] std::string ToLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

[[nodiscard]] std::string ReadFileUtf8(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) {
        return {};
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    std::string content = ss.str();
    if (content.size() >= 3u &&
        static_cast<unsigned char>(content[0]) == 0xEFu &&
        static_cast<unsigned char>(content[1]) == 0xBBu &&
        static_cast<unsigned char>(content[2]) == 0xBFu) {
        content.erase(0u, 3u);
    }
    return content;
}

[[nodiscard]] bool WriteFileUtf8(const std::filesystem::path& p, const std::string& content) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
    return ofs.good();
}

[[nodiscard]] bool WriteRgbaToBmpFile(
    const std::filesystem::path& outPath,
    std::uint32_t width,
    std::uint32_t height,
    const std::vector<std::uint8_t>& rgba) {
    if (width == 0u || height == 0u || rgba.size() < static_cast<std::size_t>(width) * height * 4u) {
        return false;
    }
    std::error_code ec;
    if (outPath.has_parent_path()) {
        std::filesystem::create_directories(outPath.parent_path(), ec);
    }
    std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }

    const std::uint32_t rowBytes = width * 4u;
    const std::uint32_t imgBytes = rowBytes * height;
    const std::uint32_t fileSize = 54u + imgBytes;
    std::uint8_t hdr[54] = {};
    hdr[0] = 'B';
    hdr[1] = 'M';
    std::memcpy(&hdr[2], &fileSize, 4);
    const std::uint32_t dataOff = 54u;
    std::memcpy(&hdr[10], &dataOff, 4);
    const std::uint32_t infoSize = 40u;
    std::memcpy(&hdr[14], &infoSize, 4);
    const std::int32_t wSigned = static_cast<std::int32_t>(width);
    const std::int32_t hTopDown = -static_cast<std::int32_t>(height);
    std::memcpy(&hdr[18], &wSigned, 4);
    std::memcpy(&hdr[22], &hTopDown, 4);
    const std::uint16_t planes = 1u;
    const std::uint16_t bpp = 32u;
    std::memcpy(&hdr[26], &planes, 2);
    std::memcpy(&hdr[28], &bpp, 2);
    std::memcpy(&hdr[34], &imgBytes, 4);
    ofs.write(reinterpret_cast<const char*>(hdr), 54);

    std::vector<std::uint8_t> bgraRow(rowBytes);
    for (std::uint32_t y = 0u; y < height; ++y) {
        const std::uint8_t* src = rgba.data() + static_cast<std::size_t>(y) * rowBytes;
        for (std::uint32_t x = 0u; x < width; ++x) {
            bgraRow[x * 4u + 0u] = src[x * 4u + 2u];
            bgraRow[x * 4u + 1u] = src[x * 4u + 1u];
            bgraRow[x * 4u + 2u] = src[x * 4u + 0u];
            bgraRow[x * 4u + 3u] = 255u;
        }
        ofs.write(reinterpret_cast<const char*>(bgraRow.data()), rowBytes);
    }
    return ofs.good();
}

void PreloadWindowsFonts(aero_studio::StudioWorkbenchSession& session) {
#ifdef _WIN32
    auto resStore = session.AppHost().ResourceStore();
    if (!resStore) {
        return;
    }
    auto& fonts = resStore->Fonts();
    auto tryLoad = [&](const char* path, const char* family, bool def) {
        std::error_code fec;
        if (std::filesystem::exists(path, fec)) {
            (void)fonts.LoadTrueTypeFontFromFile(path, family, def, nullptr);
        }
    };
    tryLoad("C:/Windows/Fonts/segoeui.ttf", "Segoe UI", true);
    tryLoad("C:/Windows/Fonts/segoeuib.ttf", "Segoe UI", false);
    tryLoad("C:/Windows/Fonts/seguisym.ttf", "Segoe UI Symbol", false);
    tryLoad("C:/Windows/Fonts/CascadiaCode.ttf", "Cascadia Code", false);
    tryLoad("C:/Windows/Fonts/CascadiaMono.ttf", "Cascadia Mono", false);
    tryLoad("C:/Windows/Fonts/consola.ttf", "Consolas", false);
    tryLoad("C:/Windows/Fonts/consolab.ttf", "Consolas", false);
    std::error_code fec;
    if (std::filesystem::exists("C:/Windows/Fonts/CascadiaMono.ttf", fec)) {
        tryLoad("C:/Windows/Fonts/CascadiaMono.ttf", "JetBrains Mono", false);
    } else {
        tryLoad("C:/Windows/Fonts/consola.ttf", "JetBrains Mono", false);
    }
    tryLoad("C:/Windows/Fonts/simhei.ttf", "SimHei", false);
#else
    (void)session;
#endif
}

[[nodiscard]] bool ReadStringValue(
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

[[nodiscard]] Json UnifiedValueToJson(
    const aero::AeroAppHost& host,
    const aero::UnifiedValue& v) {
    if (v.index() == 0u ||
        v.rawTag() == aero::ValueTag::NullObject ||
        v.rawTag() == aero::ValueTag::NullString ||
        v.rawTag() == aero::ValueTag::NullArray) {
        return Json(nullptr);
    }
    bool b = false;
    if (v.tryGetBool(b)) {
        return Json(b);
    }
    std::int64_t i64 = 0;
    if (v.tryGetInt64(i64)) {
        return Json(i64);
    }
    double d = 0.0;
    if (v.tryGetDouble(d)) {
        return Json(d);
    }
    float f = 0.0f;
    if (v.tryGetFloat(f)) {
        return Json(static_cast<double>(f));
    }
    std::string s;
    if (ReadStringValue(host, v, s)) {
        return Json(std::move(s));
    }
    if (const auto* ref = std::get_if<aero::ObjectRef>(&v)) {
        if (!ref->valid()) {
            return Json(nullptr);
        }
        aero::UnifiedValue nhVal{};
        aero::NativeHandle nh{};
        if (host.ReadScriptMember(*ref, "__nativeHandle", nhVal) && nhVal.tryGetNativeHandle(nh)) {
            Json::Object obj;
            obj["object_ref"] = Json(true);
            obj["native_handle"] = Json(static_cast<std::int64_t>(nh.slot));
            return Json(std::move(obj));
        }
        return Json("[ObjectRef]");
    }
    return Json("[UnifiedValue]");
}

[[nodiscard]] aero::VisualNodeId ResolveVisualElement(
    const aero::AeroAppHost& host,
    aero::ObjectRef rootObj,
    std::string_view memberOrOwnerName) {
    if (rootObj.valid()) {
        aero::UnifiedValue objVal{};
        if (host.ReadScriptMember(rootObj, memberOrOwnerName, objVal)) {
            if (const auto* ref = std::get_if<aero::ObjectRef>(&objVal); ref && ref->valid()) {
                aero::UnifiedValue nhVal{};
                aero::NativeHandle nh{};
                if (host.ReadScriptMember(*ref, "__nativeHandle", nhVal) && nhVal.tryGetNativeHandle(nh)) {
                    const aero::VisualNodeId id = host.World().ResolveHandle(nh);
                    if (id.IsValid()) {
                        return id;
                    }
                }
            }
        }
    }
    return host.FindVisualByOwnerName(memberOrOwnerName);
}

[[nodiscard]] bool IsVisualNodeTreeVisible(
    const aero::AeroAppHost& host,
    aero::VisualNodeId nodeId) {
    if (!nodeId.IsValid() || !host.World().IsAlive(nodeId)) {
        return false;
    }
    const aero::VisualNodeId rootId = host.World().Root();
    aero::VisualNodeId cur = nodeId;
    for (int depth = 0; depth < 64 && cur.IsValid(); ++depth) {
        const auto* vn = host.World().GetNode(cur);
        if (!vn) {
            return false;
        }
        if (vn->layout.visibility != aero::Visibility::Visible) {
            return false;
        }
        if (cur == rootId) {
            return true;
        }
        cur = vn->parent;
    }
    return false;
}

[[nodiscard]] bool IsVisualNodeTreeEnabled(
    const aero::AeroAppHost& host,
    aero::VisualNodeId nodeId) {
    const aero::VisualNodeId rootId = host.World().Root();
    for (int depth = 0; depth < 64 && nodeId.IsValid(); ++depth) {
        const auto* node = host.World().GetNode(nodeId);
        if (!node || !node->layout.isEnabled) {
            return false;
        }
        if (nodeId == rootId) {
            return true;
        }
        nodeId = node->parent;
    }
    return false;
}

[[nodiscard]] bool DockSpecContainsPane(std::string_view dockSpec, std::string_view paneId) {
    if (dockSpec.empty() || paneId.empty()) {
        return false;
    }
    const std::string needleComma = "," + std::string(paneId) + ",";
    const std::string needleEnd = "," + std::string(paneId) + ")";
    const std::string needleEqPipe = "=" + std::string(paneId) + "|";
    const std::string needleEqEnd = "=" + std::string(paneId);
    if (dockSpec.find(needleComma) != std::string_view::npos ||
        dockSpec.find(needleEnd) != std::string_view::npos ||
        dockSpec.find(needleEqPipe) != std::string_view::npos) {
        return true;
    }
    if (dockSpec.size() >= needleEqEnd.size() &&
        dockSpec.substr(dockSpec.size() - needleEqEnd.size()) == needleEqEnd) {
        return true;
    }
    return false;
}

[[nodiscard]] Json ProbeVisualElement(
    const aero::AeroAppHost& host,
    aero::ObjectRef rootObj,
    const std::vector<std::string>& candidateNames,
    std::string_view dockSpec = {},
    std::string_view paneIdForDock = {}) {
    Json::Object out;
    bool found = false;
    bool visible = false;
    bool enabled = false;
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    std::string matchedName;

    for (const auto& name : candidateNames) {
        const aero::VisualNodeId nid = ResolveVisualElement(host, rootObj, name);
        if (nid.IsValid() && host.World().IsAlive(nid)) {
            found = true;
            matchedName = name;
            visible = IsVisualNodeTreeVisible(host, nid);
            enabled = IsVisualNodeTreeEnabled(host, nid);
            x = host.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportX);
            y = host.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportY);
            w = host.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportWidth);
            h = host.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportHeight);
            break;
        }
    }

    const bool inDockSpec = !paneIdForDock.empty() && DockSpecContainsPane(dockSpec, paneIdForDock);
    out["found"] = Json(found);
    out["visible"] = Json(visible);
    out["enabled"] = Json(enabled);
    out["in_dock_spec"] = Json(inDockSpec);
    out["matched_name"] = Json(matchedName);
    out["x"] = Json(static_cast<double>(x));
    out["y"] = Json(static_cast<double>(y));
    out["width"] = Json(static_cast<double>(w));
    out["height"] = Json(static_cast<double>(h));
    return Json(std::move(out));
}

[[nodiscard]] aero::PointerButton ParsePointerButton(std::string_view s) {
    const std::string low = ToLowerAscii(s);
    if (low == "right" || low == "1") {
        return aero::PointerButton::Right;
    }
    if (low == "middle" || low == "2") {
        return aero::PointerButton::Middle;
    }
    return aero::PointerButton::Left;
}

[[nodiscard]] std::uint8_t ParseModifiers(const Json& obj) {
    std::uint8_t mods = aero::KeyMod_None;
    if (const auto* f = obj.find("shift"); f && f->boolValue(false)) {
        mods |= aero::KeyMod_Shift;
    }
    if (const auto* f = obj.find("ctrl"); f && f->boolValue(false)) {
        mods |= aero::KeyMod_Ctrl;
    }
    if (const auto* f = obj.find("alt"); f && f->boolValue(false)) {
        mods |= aero::KeyMod_Alt;
    }
    return mods;
}

[[nodiscard]] aero::KeyCode ParseKeyCode(std::string_view keyName) {
    const std::string low = ToLowerAscii(keyName);
    if (low == "tab") return aero::KeyCode::Tab;
    if (low == "enter" || low == "return") return aero::KeyCode::Enter;
    if (low == "space") return aero::KeyCode::Space;
    if (low == "escape" || low == "esc") return aero::KeyCode::Escape;
    if (low == "backspace") return aero::KeyCode::Backspace;
    if (low == "delete" || low == "del") return aero::KeyCode::Delete;
    if (low == "left") return aero::KeyCode::Left;
    if (low == "right") return aero::KeyCode::Right;
    if (low == "up") return aero::KeyCode::Up;
    if (low == "down") return aero::KeyCode::Down;
    if (low == "home") return aero::KeyCode::Home;
    if (low == "end") return aero::KeyCode::End;
    if (low == "pageup") return aero::KeyCode::PageUp;
    if (low == "pagedown") return aero::KeyCode::PageDown;
    if (low.size() == 1 && low[0] >= 'a' && low[0] <= 'z') {
        return static_cast<aero::KeyCode>(
            static_cast<std::uint16_t>(aero::KeyCode::A) + static_cast<std::uint16_t>(low[0] - 'a'));
    }
    if (low.size() == 1 && low[0] >= '0' && low[0] <= '9') {
        return static_cast<aero::KeyCode>(
            static_cast<std::uint16_t>(aero::KeyCode::D0) + static_cast<std::uint16_t>(low[0] - '0'));
    }
    if (low.size() >= 2 && low[0] == 'f') {
        try {
            const int fn = std::stoi(low.substr(1));
            if (fn >= 1 && fn <= 12) {
                return static_cast<aero::KeyCode>(
                    static_cast<std::uint16_t>(aero::KeyCode::F1) + static_cast<std::uint16_t>(fn - 1));
            }
        } catch (...) {
        }
    }
    return aero::KeyCode::None;
}

[[nodiscard]] std::string EditorContextModeToString(aero_studio::EditorContextMode m) {
    switch (m) {
        case aero_studio::EditorContextMode::Scene: return "Scene";
        case aero_studio::EditorContextMode::Xaml: return "Xaml";
        case aero_studio::EditorContextMode::Script: return "Script";
        case aero_studio::EditorContextMode::Graph: return "Graph";
        case aero_studio::EditorContextMode::Sequencer: return "Sequencer";
        case aero_studio::EditorContextMode::AssetPreview: return "AssetPreview";
        case aero_studio::EditorContextMode::Motion: return "Motion";
    }
    return "Unknown";
}

[[nodiscard]] std::string GameViewportPresetToString(aero_studio::GameViewportPreset p) {
    switch (p) {
        case aero_studio::GameViewportPreset::FreeAspect: return "FreeAspect";
        case aero_studio::GameViewportPreset::Res1920x1080: return "Res1920x1080";
        case aero_studio::GameViewportPreset::Res1280x720: return "Res1280x720";
        case aero_studio::GameViewportPreset::Aspect16x10: return "Aspect16x10";
        case aero_studio::GameViewportPreset::Aspect4x3: return "Aspect4x3";
        case aero_studio::GameViewportPreset::Aspect9x16: return "Aspect9x16";
    }
    return "FreeAspect";
}

[[nodiscard]] std::string RuntimeRunModeToString(aero_studio::bridge::RuntimeRunMode m) {
    switch (m) {
        case aero_studio::bridge::RuntimeRunMode::StandaloneUiRunner: return "StandaloneUiRunner";
        case aero_studio::bridge::RuntimeRunMode::LaunchExternalHost: return "LaunchExternalHost";
        case aero_studio::bridge::RuntimeRunMode::AttachToProcess: return "AttachToProcess";
    }
    return "Unknown";
}

[[nodiscard]] std::uint32_t ParseArgbHex(std::string_view hex, std::uint32_t fallback) {
    if (hex.empty()) {
        return fallback;
    }
    std::string clean(hex);
    if (!clean.empty() && clean[0] == '#') {
        clean.erase(clean.begin());
    }
    if (clean.size() == 6u) {
        clean = "FF" + clean;
    }
    if (clean.size() != 8u) {
        return fallback;
    }
    try {
        return static_cast<std::uint32_t>(std::stoul(clean, nullptr, 16));
    } catch (...) {
        return fallback;
    }
}

[[nodiscard]] Json BuildQueryUiLayout(aero_studio::StudioWorkbenchSession& session) {
    const auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();

    std::string dockSpec;
    std::string fullLayoutSpec;
    std::string activeCenterPaneId;
    bool isPaneMaximized = false;
    std::string maximizedPaneId;
    std::string flowDir;

    if (rootObj.valid()) {
        aero::UnifiedValue fullRes{};
        if (session.AppHost().InvokeScriptMethod(rootObj, "HostSerializeFullLayout", {}, &fullRes)) {
            (void)ReadStringValue(host, fullRes, fullLayoutSpec);
        }
        aero::UnifiedValue centerRes{};
        if (session.AppHost().InvokeScriptMethod(rootObj, "HostGetActiveCenterPaneId", {}, &centerRes)) {
            (void)ReadStringValue(host, centerRes, activeCenterPaneId);
        }
        aero::UnifiedValue dockVal{};
        if (host.ReadScriptMember(rootObj, "MainDock", dockVal)) {
            if (const auto* dockRef = std::get_if<aero::ObjectRef>(&dockVal); dockRef && dockRef->valid()) {
                aero::UnifiedValue serRes{};
                if (session.AppHost().InvokeScriptMethod(*dockRef, "SerializeLayout", {}, &serRes)) {
                    (void)ReadStringValue(host, serRes, dockSpec);
                }
                aero::UnifiedValue maxBool{};
                if (host.ReadScriptMember(*dockRef, "IsPaneMaximized", maxBool)) {
                    (void)maxBool.tryGetBool(isPaneMaximized);
                }
                aero::UnifiedValue maxId{};
                if (host.ReadScriptMember(*dockRef, "MaximizedPaneId", maxId)) {
                    (void)ReadStringValue(host, maxId, maximizedPaneId);
                }
            }
        }
        aero::UnifiedValue flowVal{};
        if (host.ReadScriptMember(rootObj, "LayoutRoot.FlowDirection", flowVal)) {
            (void)ReadStringValue(host, flowVal, flowDir);
        }
    }

    const std::string effectiveSpec = !dockSpec.empty() ? dockSpec : fullLayoutSpec;

    Json::Object slots;
    slots["hierarchy"] = ProbeVisualElement(host, rootObj, {"PaneRootHierarchy", "HierarchyPaneHost", "hierarchy"}, effectiveSpec, "hierarchy");
    slots["project"] = ProbeVisualElement(host, rootObj, {"PaneRootProject", "ProjectPaneHost", "project"}, effectiveSpec, "project");
    slots["document_stage"] = ProbeVisualElement(host, rootObj, {"PaneRootDocumentStage", "DocumentStageHost", "document_stage"}, effectiveSpec, "document_stage");
    slots["inspector"] = ProbeVisualElement(host, rootObj, {"PaneRootInspector", "InspectorPaneHost", "inspector"}, effectiveSpec, "inspector");
    slots["animation"] = ProbeVisualElement(host, rootObj, {"PaneRootAnimation", "AnimationPaneHost", "animation"}, effectiveSpec, "animation");
    slots["diagnostics"] = ProbeVisualElement(host, rootObj, {"PaneRootDiagnostics", "DiagnosticsPaneHost", "diagnostics"}, effectiveSpec, "diagnostics");
    slots["debugger"] = ProbeVisualElement(host, rootObj, {"PaneRootDebugger", "DebuggerPaneHost", "debugger"}, effectiveSpec, "debugger");
    slots["profiler"] = ProbeVisualElement(host, rootObj, {"PaneRootProfiler", "ProfilerPaneHost", "profiler"}, effectiveSpec, "profiler");
    slots["tilemap_palette"] = ProbeVisualElement(host, rootObj, {"PaneRootTilemapPalette", "tilemap_palette"}, effectiveSpec, "tilemap_palette");

    struct LegacyProbeDef {
        const char* id;
        const char* field;
    };
    const std::vector<LegacyProbeDef> legacyDefs = {
        {"assets", "PaneRootAssets"},
        {"outliner", "PaneRootOutliner"},
        {"xaml_objects", "PaneRootXamlObjects"},
        {"xaml_states", "PaneRootXamlStates"},
        {"viewport", "PaneRootViewport"},
        {"game_viewport", "PaneRootGameViewport"},
        {"script", "PaneRootScript"},
        {"xaml", "PaneRootXaml"},
        {"agraph", "PaneRootGraph"},
        {"inspector", "PaneRootInspector"},
        {"history", "PaneRootHistory"},
        {"tilemap_palette", "PaneRootTilemapPalette"},
        {"console", "PaneRootConsole"},
        {"sequencer", "PaneRootSequencer"},
        {"xaml_storyboard", "PaneRootXamlStoryboard"},
        {"profiler", "PaneRootProfiler"},
        {"debugger", "PaneRootDebugger"},
        {"validator", "PaneRootValidator"},
    };
    Json::Object legacyPanes;
    for (const auto& def : legacyDefs) {
        legacyPanes[def.id] = ProbeVisualElement(host, rootObj, {def.field, def.id}, effectiveSpec, def.id);
    }

    const std::vector<const char*> deprecatedIds = {
        "assets",
        "outliner",
        "xaml_objects",
        "xaml_states",
        "viewport",
        "game_viewport",
        "script",
        "xaml",
        "agraph",
        "history",
        "console",
        "sequencer",
        "xaml_storyboard",
        "validator",
    };
    bool legacyPanesAbsentInDock = !effectiveSpec.empty();
    for (const char* depId : deprecatedIds) {
        if (DockSpecContainsPane(effectiveSpec, depId)) {
            legacyPanesAbsentInDock = false;
            break;
        }
    }

    Json::Object chrome;
    const std::vector<std::string> chromeNames = {
        "LayoutRoot",
        "TopMenuBar",
        "MainToolBar",
        "MainDock",
        "StatusText",
        "StatusPerfText",
        "BtnSave",
        "BtnUndo",
        "BtnRedo",
        "BtnPlay",
        "BtnPause",
        "BtnStep",
        "BtnStop",
        "BtnGizmoMove",
        "BtnToggle2D3D",
        "BtnTearOff",
        "ModeBadgeBorder",
        "AssetBreadcrumbs",
        "_xamlBreadcrumbPanel",
        "BreadcrumbBar",
        "DocumentTabBar",
        "TilemapToolStrip",
        "TilemapBrushesDrawer",
        "TilemapPaletteCanvas",
        "_btnTmPalBrush",
        "_xamlLeftToolStrip",
        "_xamlTopContextBar",
        "SceneContextBar",
        "MotionToolStrip",
        "MotionLeftToolRail",
        "BottomDeck",
        "GlobalHeaderBar",
        "PieTransportPod",
        "BtnQuickSearchPill",
        "RuntimeHostStatusPill",
        "BtnExportAot",
    };
    for (const auto& cname : chromeNames) {
        chrome[cname] = ProbeVisualElement(host, rootObj, {cname});
    }

    bool xamlWorkflowDockActive = false;
    if (rootObj.valid()) {
        aero::UnifiedValue xwdVal{};
        if (host.ReadScriptMember(rootObj, "_xamlWorkflowDockActive", xwdVal)) {
            (void)xwdVal.tryGetBool(xamlWorkflowDockActive);
        }
    }

    Json::Object windowObj;
    windowObj["width"] = Json(static_cast<std::int64_t>(host.Config().viewportWidth));
    windowObj["height"] = Json(static_cast<std::int64_t>(host.Config().viewportHeight));
    windowObj["dpi_scale"] = Json(static_cast<double>(session.WindowDpiScale()));
    windowObj["ui_backend"] = Json(std::string(session.ActiveUiBackendName()));

    Json::Object result;
    result["dock_layout_spec"] = Json(dockSpec);
    result["full_layout_spec"] = Json(fullLayoutSpec);
    result["active_center_pane_id"] = Json(activeCenterPaneId);
    result["is_pane_maximized"] = Json(isPaneMaximized);
    result["maximized_pane_id"] = Json(maximizedPaneId);
    result["flow_direction"] = Json(flowDir);
    result["xaml_workflow_dock_active"] = Json(xamlWorkflowDockActive);
    result["legacy_panes_absent_in_dock"] = Json(legacyPanesAbsentInDock);
    result["window"] = Json(std::move(windowObj));
    result["slots"] = Json(std::move(slots));
    result["legacy_panes"] = Json(std::move(legacyPanes));
    result["chrome"] = Json(std::move(chrome));
    return Json(std::move(result));
}

[[nodiscard]] Json BuildQueryDocumentTabs(aero_studio::StudioWorkbenchSession& session) {
    const auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();

    // State JSON is UTF-8 even when Windows has a different ANSI code page.
    Json::Array scriptTabs;
    for (const auto& p : session.OpenScriptTabs()) {
        scriptTabs.emplace_back(p.generic_u8string());
    }
    Json::Array xamlTabs;
    for (const auto& p : session.OpenXamlTabs()) {
        xamlTabs.emplace_back(p.generic_u8string());
    }

    std::string activeDocTabPath;
    std::int64_t openDocTabCount = -1;
    std::string serializedDocTabs;
    if (rootObj.valid()) {
        aero::UnifiedValue res{};
        if (session.AppHost().InvokeScriptMethod(rootObj, "HostGetActiveDocumentTabPath", {}, &res)) {
            (void)ReadStringValue(host, res, activeDocTabPath);
        }
        aero::UnifiedValue cntRes{};
        if (session.AppHost().InvokeScriptMethod(rootObj, "HostGetOpenDocumentTabCount", {}, &cntRes)) {
            if (const auto* i64 = std::get_if<std::int64_t>(&cntRes)) {
                openDocTabCount = *i64;
            } else {
                double d = 0.0;
                if (cntRes.tryGetDouble(d)) {
                    openDocTabCount = static_cast<std::int64_t>(d);
                }
            }
        }
        aero::UnifiedValue serRes{};
        if (session.AppHost().InvokeScriptMethod(rootObj, "HostSerializeDocumentTabs", {}, &serRes)) {
            (void)ReadStringValue(host, serRes, serializedDocTabs);
        }
    }

    Json::Object obj;
    obj["active_editor_mode"] = Json(EditorContextModeToString(session.ActiveEditorContextMode()));
    obj["active_script_path"] = Json(session.ActiveScriptPath().generic_u8string());
    obj["active_xaml_path"] = Json(session.ActiveXamlPath().generic_u8string());
    obj["active_scene_path"] = Json(session.ActiveScenePath().generic_u8string());
    obj["active_motion_path"] = Json(session.ActiveMotionPath().generic_u8string());
    obj["is_active_scene_dirty"] = Json(session.IsActiveSceneDirty());
    obj["open_script_tabs"] = Json(std::move(scriptTabs));
    obj["open_xaml_tabs"] = Json(std::move(xamlTabs));
    obj["host_active_document_tab_path"] = Json(activeDocTabPath);
    obj["host_open_document_tab_count"] = Json(openDocTabCount);
    obj["host_serialized_document_tabs"] = Json(serializedDocTabs);
    return Json(std::move(obj));
}

[[nodiscard]] Json BuildQueryBreadcrumbs(aero_studio::StudioWorkbenchSession& session) {
    const auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();

    std::string rawStack;
    bool liveBackdrop = false;
    bool hasHostBreadcrumbs = false;
    if (rootObj.valid()) {
        aero::UnifiedValue res{};
        if (session.AppHost().InvokeScriptMethod(rootObj, "HostGetBreadcrumbStack", {}, &res)) {
            hasHostBreadcrumbs = ReadStringValue(host, res, rawStack);
        }
        aero::UnifiedValue lbVal{};
        if (host.ReadScriptMember(rootObj, "_liveBackdropEnabled", lbVal) ||
            host.ReadScriptMember(rootObj, "LiveBackdropEnabled", lbVal)) {
            (void)lbVal.tryGetBool(liveBackdrop);
        }
    }

    Json::Array segments;
    if (hasHostBreadcrumbs && !rawStack.empty()) {
        std::stringstream ss(rawStack);
        std::string item;
        while (std::getline(ss, item, '>')) {
            while (!item.empty() && item.front() == ' ') item.erase(item.begin());
            while (!item.empty() && item.back() == ' ') item.pop_back();
            if (!item.empty()) {
                segments.emplace_back(item);
            }
        }
    } else {
        if (!session.ActiveScenePath().empty()) {
            segments.emplace_back(session.ActiveScenePath().filename().string());
        }
        const auto mode = session.ActiveEditorContextMode();
        if (mode == aero_studio::EditorContextMode::Xaml && !session.ActiveXamlPath().empty()) {
            segments.emplace_back(session.ActiveXamlPath().filename().string());
        } else if (mode == aero_studio::EditorContextMode::Motion) {
            if (!session.ActiveXamlPath().empty()) {
                segments.emplace_back(session.ActiveXamlPath().filename().string());
            }
            if (!session.ActiveMotionPath().empty()) {
                segments.emplace_back(session.ActiveMotionPath().filename().string());
            }
        }
    }

    Json::Object obj;
    obj["has_host_breadcrumbs"] = Json(hasHostBreadcrumbs);
    obj["raw_stack"] = Json(rawStack);
    obj["depth"] = Json(static_cast<std::int64_t>(segments.size()));
    obj["segments"] = Json(std::move(segments));
    obj["live_backdrop_enabled"] = Json(liveBackdrop);
    return Json(std::move(obj));
}

[[nodiscard]] Json BuildQueryCapabilities(
    aero_studio::StudioWorkbenchSession& session,
    const std::filesystem::path& currentProjectDir) {
    const auto& s = session.Settings();
    std::vector<std::string> explicitCaps;
    bool hasExplicitCaps = false;

    const std::filesystem::path aeroprojPath = session.ProjectSettingsFilePath().empty()
        ? (currentProjectDir / "project.aeroproj")
        : session.ProjectSettingsFilePath();
    const std::string rawJson = ReadFileUtf8(aeroprojPath);
    if (!rawJson.empty()) {
        std::string parseErr;
        if (const auto parsed = Json::parse(rawJson, parseErr); parsed && parsed->isObject()) {
            if (const auto* capsNode = parsed->find("capabilities"); capsNode && capsNode->isArray()) {
                hasExplicitCaps = true;
                for (const auto& item : capsNode->arrayValue()) {
                    if (item.isString() && !item.stringValue().empty()) {
                        explicitCaps.push_back(item.stringValue());
                    }
                }
            }
        }
    }

    std::vector<std::string> inferredCaps;
    const std::string modeLower = ToLowerAscii(s.defaultRenderMode);
    if (modeLower == "ui" && s.startupScenePath.empty()) {
        inferredCaps = {"ui", "motion", "script"};
    } else if (modeLower == "2d") {
        inferredCaps = {"scene2d", "ui", "motion", "script"};
    } else {
        inferredCaps = {"scene3d", "scene2d", "ui", "motion", "script"};
    }

    const auto& effective = hasExplicitCaps ? explicitCaps : inferredCaps;

    auto toJsonArr = [](const std::vector<std::string>& vec) {
        Json::Array arr;
        for (const auto& x : vec) {
            arr.emplace_back(x);
        }
        return Json(std::move(arr));
    };

    Json::Object obj;
    obj["project_name"] = Json(s.projectName);
    obj["default_render_mode"] = Json(s.defaultRenderMode);
    obj["startup_scene_path"] = Json(s.startupScenePath);
    obj["startup_xaml_path"] = Json(s.startupXamlPath);
    obj["has_explicit_capabilities"] = Json(hasExplicitCaps);
    obj["explicit_capabilities"] = toJsonArr(explicitCaps);
    obj["inferred_capabilities"] = toJsonArr(inferredCaps);
    obj["effective_capabilities"] = toJsonArr(effective);

    const auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();
    std::string hostCaps;
    if (rootObj.valid()) {
        aero::UnifiedValue res{};
        if (session.AppHost().InvokeScriptMethod(rootObj, "HostGetCapabilitiesSummary", {}, &res)) {
            (void)ReadStringValue(host, res, hostCaps);
        }
    }
    obj["host_capabilities_summary"] = Json(hostCaps);
    return Json(std::move(obj));
}

[[nodiscard]] Json BuildQueryDiagnostics(aero_studio::StudioWorkbenchSession& session) {
    const auto& entries = session.ConsoleEntries();
    std::int64_t infoCount = 0;
    std::int64_t warnCount = 0;
    std::int64_t errorCount = 0;
    Json::Array entryArr;
    const std::size_t startIdx = entries.size() > 100u ? (entries.size() - 100u) : 0u;
    for (std::size_t i = 0u; i < entries.size(); ++i) {
        const auto& e = entries[i];
        std::string sev = "Info";
        if (e.severity == aero_studio::ConsoleSeverity::Info) {
            ++infoCount;
        } else if (e.severity == aero_studio::ConsoleSeverity::Warn) {
            ++warnCount;
            sev = "Warn";
        } else {
            ++errorCount;
            sev = "Error";
        }
        if (i >= startIdx) {
            Json::Object item;
            item["severity"] = Json(sev);
            item["source"] = Json(e.source);
            item["message"] = Json(e.message);
            item["frame"] = Json(static_cast<std::int64_t>(e.frame));
            entryArr.emplace_back(std::move(item));
        }
    }

    const auto& val = session.LastValidationReport();
    std::int64_t fixableCount = 0;
    Json::Array issueArr;
    for (const auto& iss : val.issues) {
        const bool fixable = iss.quickFixKind != aero_studio::ValidationQuickFixKind::None;
        if (fixable) {
            ++fixableCount;
        }
        Json::Object iobj;
        iobj["id"] = Json(iss.id);
        iobj["severity"] = Json(static_cast<std::int64_t>(iss.severity));
        iobj["source_path"] = Json(iss.sourcePath);
        iobj["message"] = Json(iss.message);
        iobj["fixable"] = Json(fixable);
        issueArr.emplace_back(std::move(iobj));
    }

    Json::Object consoleObj;
    consoleObj["total_count"] = Json(static_cast<std::int64_t>(entries.size()));
    consoleObj["info_count"] = Json(infoCount);
    consoleObj["warn_count"] = Json(warnCount);
    consoleObj["error_count"] = Json(errorCount);
    consoleObj["entries"] = Json(std::move(entryArr));

    Json::Object valObj;
    valObj["error_count"] = Json(static_cast<std::int64_t>(val.errorCount));
    valObj["warning_count"] = Json(static_cast<std::int64_t>(val.warningCount));
    valObj["info_count"] = Json(static_cast<std::int64_t>(val.infoCount));
    valObj["is_clean"] = Json(val.IsClean());
    valObj["fixable_count"] = Json(fixableCount);
    valObj["issues"] = Json(std::move(issueArr));

    Json::Object out;
    out["console"] = Json(std::move(consoleObj));
    out["validation"] = Json(std::move(valObj));
    return Json(std::move(out));
}

[[nodiscard]] Json BuildQueryMotionState(aero_studio::StudioWorkbenchSession& session) {
    const auto& me = session.MotionEditor();
    Json::Object out;
    out["loaded"] = Json(me.IsLoaded());
    out["active_file_path"] = Json(me.ActiveFilePath().generic_u8string());
    out["playing"] = Json(me.IsPlaying());
    // Preserve the shortest decimal that round-trips the controller's float.
    // Widening first would expose float representation noise as meaningful JSON digits.
    const float motionTime = me.CurrentTime();
    double decimalTime = static_cast<double>(motionTime);
    char timeBuffer[64];
    const auto formatted = std::to_chars(timeBuffer, timeBuffer + sizeof(timeBuffer), motionTime);
    if (formatted.ec == std::errc{}) {
        double parsedTime = decimalTime;
        const auto parsed = std::from_chars(timeBuffer, formatted.ptr, parsedTime);
        if (parsed.ec == std::errc{} && parsed.ptr == formatted.ptr) decimalTime = parsedTime;
    }
    out["current_time_sec"] = Json(decimalTime);

    float artW = 0.0f;
    float artH = 0.0f;
    if (me.IsLoaded()) {
        (void)me.GetArtboardSize(artW, artH);
    }
    out["artboard_width"] = Json(static_cast<double>(artW));
    out["artboard_height"] = Json(static_cast<double>(artH));

    const auto sum = me.GetSummary();
    Json::Object sumObj;
    sumObj["artboard_count"] = Json(static_cast<std::int64_t>(sum.artboardCount));
    sumObj["node_count"] = Json(static_cast<std::int64_t>(sum.nodeCount));
    sumObj["clip_count"] = Json(static_cast<std::int64_t>(sum.clipCount));
    sumObj["track_count"] = Json(static_cast<std::int64_t>(sum.trackCount));
    sumObj["keyframe_count"] = Json(static_cast<std::int64_t>(sum.keyframeCount));
    sumObj["event_count"] = Json(static_cast<std::int64_t>(sum.eventCount));
    sumObj["collider_count"] = Json(static_cast<std::int64_t>(sum.colliderCount));
    sumObj["state_machine_count"] = Json(static_cast<std::int64_t>(sum.stateMachineCount));
    sumObj["input_count"] = Json(static_cast<std::int64_t>(sum.inputCount));
    sumObj["layer_count"] = Json(static_cast<std::int64_t>(sum.layerCount));
    out["summary"] = Json(std::move(sumObj));

    Json::Array ikTargets;
    if (me.IsLoaded()) {
        for (const auto idx : me.GetIkTargetNodeIndices()) {
            ikTargets.emplace_back(static_cast<std::int64_t>(idx));
        }
    }
    out["ik_target_indices"] = Json(std::move(ikTargets));

    Json::Array nodeArr;
    if (me.IsLoaded()) {
        for (const auto& n : me.GetNodes()) {
            Json::Object nobj;
            nobj["index"] = Json(static_cast<std::int64_t>(n.index));
            nobj["name"] = Json(n.name);
            nobj["kind"] = Json(aero_studio::MotionAuthoringController::NodeKindDisplayName(n.kind));
            nobj["x"] = Json(static_cast<double>(n.x));
            nobj["y"] = Json(static_cast<double>(n.y));
            nodeArr.emplace_back(std::move(nobj));
        }
    }
    out["nodes"] = Json(std::move(nodeArr));

    Json::Array clipArr;
    if (me.IsLoaded()) {
        for (const auto& c : me.GetClips()) {
            Json::Object cobj;
            cobj["index"] = Json(static_cast<std::int64_t>(c.index));
            cobj["name"] = Json(c.name);
            cobj["duration_sec"] = Json(static_cast<double>(c.durationSec));
            cobj["track_count"] = Json(static_cast<std::int64_t>(c.trackCount));
            clipArr.emplace_back(std::move(cobj));
        }
    }
    out["clips"] = Json(std::move(clipArr));

    Json::Array inputArr;
    if (me.IsLoaded()) {
        for (const auto& in : me.GetInputs()) {
            Json::Object iobj;
            iobj["index"] = Json(static_cast<std::int64_t>(in.index));
            iobj["name"] = Json(in.name);
            iobj["kind"] = Json(static_cast<std::int64_t>(in.kind));
            iobj["current_value"] = Json(static_cast<double>(in.currentValue));
            inputArr.emplace_back(std::move(iobj));
        }
    }
    out["inputs"] = Json(std::move(inputArr));

    Json::Array colArr;
    if (me.IsLoaded()) {
        for (const auto& col : me.GetColliders()) {
            Json::Object cobj;
            cobj["index"] = Json(static_cast<std::int64_t>(col.index));
            cobj["name"] = Json(col.name);
            cobj["role"] = Json(aero_studio::MotionAuthoringController::ColliderRoleDisplayName(col.role));
            cobj["shape"] = Json(aero_studio::MotionAuthoringController::ColliderShapeDisplayName(col.shape));
            colArr.emplace_back(std::move(cobj));
        }
    }
    out["colliders"] = Json(std::move(colArr));

    Json::Array layerArr;
    if (me.IsLoaded()) {
        for (const auto& ls : me.QueryLayerStates()) {
            Json::Object lobj;
            lobj["layer_name"] = Json(ls.layerName);
            lobj["current_state_name"] = Json(ls.currentStateName);
            layerArr.emplace_back(std::move(lobj));
        }
    }
    out["layer_states"] = Json(std::move(layerArr));
    return Json(std::move(out));
}

[[nodiscard]] Json BuildQueryPlayState(aero_studio::StudioWorkbenchSession& session) {
    const auto& rt = session.ActiveRuntimeBridge();
    Json::Object out;
    out["is_running"] = Json(rt.IsRunning());
    out["is_paused"] = Json(rt.IsPaused());
    out["run_mode"] = Json(RuntimeRunModeToString(rt.RunMode()));
    out["has_external_runtime_connected"] = Json(session.HasExternalRuntimeConnected());
    out["game_viewport_preset"] = Json(GameViewportPresetToString(session.GetGameViewportPreset()));
    out["is_audio_muted"] = Json(session.IsGameAudioMuted());
    out["is_stats_hud_enabled"] = Json(session.IsGameStatsHudEnabled());
    out["is_maximize_on_play"] = Json(session.IsGameMaximizeOnPlay());
    out["tear_off_window_count"] = Json(static_cast<std::int64_t>(session.TearOffManager().ActiveWindowCount()));
    return Json(std::move(out));
}

[[nodiscard]] std::uint64_t ResolveEntityIdByName(
    const aero_studio::StudioWorkbenchSession& session,
    std::string_view nameOrUnique) {
    if (nameOrUnique.empty()) {
        return 0u;
    }
    const std::uint64_t direct = session.SchemaDoc().FindNodeByName(nameOrUnique);
    if (direct != 0u) {
        return direct;
    }
    const std::string targetLow = ToLowerAscii(nameOrUnique);
    for (const auto& rec : session.SchemaDoc().Nodes()) {
        if (rec.meta.uniqueName == nameOrUnique ||
            ToLowerAscii(rec.meta.name) == targetLow ||
            ToLowerAscii(rec.meta.uniqueName) == targetLow) {
            return rec.meta.nodeId;
        }
    }
    return 0u;
}

[[nodiscard]] bool EnsureExternalRuntimeConnected(
    aero_studio::StudioWorkbenchSession& session,
    const CliOptions& opts,
    std::string* outErr = nullptr) {
    if (session.HasExternalRuntimeConnected()) {
        return true;
    }
    std::vector<std::filesystem::path> candidates;
    if (!opts.runtimeHostExe.empty()) {
        candidates.push_back(opts.runtimeHostExe);
    }
    const auto discovered = aero_studio::StudioWorkbenchSession::DiscoverOfficialRuntimeHostExe(opts.studioRoot);
    if (!discovered.empty()) {
        candidates.push_back(discovered);
    }
    candidates.emplace_back("C:/Projects/AeroEngine/build/Release/aero_runtime_host.exe");
    candidates.emplace_back("C:/Projects/AeroEngine/build/aero_runtime_host.exe");

    std::filesystem::path resolvedHost;
    std::error_code ec;
    for (const auto& c : candidates) {
        if (!c.empty() && std::filesystem::is_regular_file(c, ec)) {
            resolvedHost = c;
            break;
        }
    }
    if (resolvedHost.empty()) {
        if (outErr) {
            *outErr = "aero_runtime_host.exe not found in AeroEngine/build/Release";
        }
        return false;
    }
    if (!session.ConnectExternalRuntimeHost(resolvedHost, {}, outErr)) {
        return false;
    }
    if (auto* ext = session.ExternalRuntimeBridge(); ext && ext->IsConnected()) {
        const std::string sceneTxt = session.SchemaDoc().SerializeToText();
        if (!sceneTxt.empty()) {
            (void)ext->SyncLoadScene(sceneTxt, true);
        }
    }
    session.StepFrame(0.016f);
    return session.HasExternalRuntimeConnected();
}

[[nodiscard]] std::string InspectedAssetKindToString(aero_studio::InspectedAssetKind k) {
    switch (k) {
        case aero_studio::InspectedAssetKind::None: return "None";
        case aero_studio::InspectedAssetKind::Material: return "Material";
        case aero_studio::InspectedAssetKind::Texture: return "Texture";
        case aero_studio::InspectedAssetKind::Audio: return "Audio";
        case aero_studio::InspectedAssetKind::MeshGltf: return "MeshGltf";
    }
    return "None";
}

[[nodiscard]] Json BuildQuerySceneEntities(aero_studio::StudioWorkbenchSession& session) {
    const auto& doc = session.SchemaDoc();
    Json::Array entArr;
    Json::Object byName;

    for (const auto& rec : doc.Nodes()) {
        Json::Array cards;
        for (const auto& cid : rec.cardOrder) {
            cards.emplace_back(cid);
        }
        Json::Object propsObj;
        for (const auto& [cid, kvMap] : rec.cardProps) {
            for (const auto& [propKey, propVal] : kvMap) {
                propsObj[cid + "/" + propKey] = Json(propVal);
            }
        }
        Json::Array overridesArr;
        for (const auto& ov : rec.prefabOverriddenKeys) {
            overridesArr.emplace_back(ov);
        }

        Json::Object eObj;
        eObj["id"] = Json(static_cast<std::int64_t>(rec.meta.nodeId));
        eObj["parent_id"] = Json(static_cast<std::int64_t>(rec.meta.parentId));
        eObj["name"] = Json(rec.meta.name);
        eObj["unique_name"] = Json(rec.meta.uniqueName);
        eObj["active"] = Json(rec.meta.active);
        eObj["locked"] = Json(rec.meta.locked);
        eObj["is_prefab_instance"] = Json(rec.meta.isPrefabInstance);
        eObj["prefab_path"] = Json(rec.meta.prefabPath);
        eObj["cards"] = Json(std::move(cards));
        eObj["prefab_overrides"] = Json(std::move(overridesArr));
        eObj["props"] = Json(propsObj);

        if (!rec.meta.name.empty() && byName.find(rec.meta.name) == byName.end()) {
            byName[rec.meta.name] = Json(eObj);
        }
        if (!rec.meta.uniqueName.empty() && byName.find(rec.meta.uniqueName) == byName.end()) {
            byName[rec.meta.uniqueName] = Json(eObj);
        }
        entArr.emplace_back(std::move(eObj));
    }

    Json::Object out;
    out["entity_count"] = Json(static_cast<std::int64_t>(doc.NodeCount()));
    out["selected_entity_id"] = Json(static_cast<std::int64_t>(session.SelectedEntityId()));
    out["entities"] = Json(std::move(entArr));
    out["by_name"] = Json(std::move(byName));
    return Json(std::move(out));
}

[[nodiscard]] Json BuildQueryAssetInspector(aero_studio::StudioWorkbenchSession& session) {
    Json::Object out;
    out["showing_asset"] = Json(session.IsInspectorShowingAsset());
    out["inspected_asset_kind"] = Json(InspectedAssetKindToString(session.ActiveInspectedAssetKind()));
    out["inspected_asset_path"] = Json(session.ActiveInspectedAssetPath());

    const auto& tex = session.ActiveTextureImport();
    Json::Array sliceArr;
    for (const auto& sl : tex.slices) {
        Json::Object sObj;
        sObj["name"] = Json(sl.name);
        sObj["px_x"] = Json(static_cast<std::int64_t>(sl.pxX));
        sObj["px_y"] = Json(static_cast<std::int64_t>(sl.pxY));
        sObj["px_w"] = Json(static_cast<std::int64_t>(sl.pxW));
        sObj["px_h"] = Json(static_cast<std::int64_t>(sl.pxH));
        sObj["u0"] = Json(static_cast<double>(sl.u0));
        sObj["v0"] = Json(static_cast<double>(sl.v0));
        sObj["u1"] = Json(static_cast<double>(sl.u1));
        sObj["v1"] = Json(static_cast<double>(sl.v1));
        sliceArr.emplace_back(std::move(sObj));
    }
    Json::Object texObj;
    texObj["width"] = Json(static_cast<std::int64_t>(session.ActiveTextureWidth()));
    texObj["height"] = Json(static_cast<std::int64_t>(session.ActiveTextureHeight()));
    texObj["filter"] = Json(tex.filter);
    texObj["wrap"] = Json(tex.wrap);
    texObj["srgb"] = Json(tex.srgb);
    texObj["ppu"] = Json(static_cast<double>(tex.pixelsPerUnit));
    texObj["slice_count"] = Json(static_cast<std::int64_t>(tex.slices.size()));
    texObj["slices"] = Json(std::move(sliceArr));
    out["texture"] = Json(std::move(texObj));

    const auto& peaks = session.ActiveAudioPeaks();
    double minPeak = peaks.empty() ? 0.0 : 1e9;
    double maxPeak = peaks.empty() ? 0.0 : -1e9;
    for (float pk : peaks) {
        minPeak = std::min(minPeak, static_cast<double>(pk));
        maxPeak = std::max(maxPeak, static_cast<double>(pk));
    }
    Json::Object audObj;
    audObj["sample_rate"] = Json(static_cast<std::int64_t>(session.ActiveAudioSampleRate()));
    audObj["channels"] = Json(static_cast<std::int64_t>(session.ActiveAudioChannels()));
    audObj["frame_count"] = Json(static_cast<std::int64_t>(session.ActiveAudioFrameCount()));
    audObj["duration_sec"] = Json(session.ActiveAudioDurationSec());
    audObj["peak_count"] = Json(static_cast<std::int64_t>(peaks.size()));
    audObj["min_peak"] = Json(minPeak);
    audObj["max_peak"] = Json(maxPeak);
    audObj["is_playing"] = Json(session.IsAudioPreviewPlaying());
    out["audio"] = Json(std::move(audObj));

    const auto& gs = session.ActiveGltfStats();
    Json::Array meshNamesArr;
    for (const auto& mn : gs.meshNames) {
        meshNamesArr.emplace_back(mn);
    }
    Json::Array bMinArr{
        Json(static_cast<double>(gs.boundsMin[0])),
        Json(static_cast<double>(gs.boundsMin[1])),
        Json(static_cast<double>(gs.boundsMin[2]))};
    Json::Array bMaxArr{
        Json(static_cast<double>(gs.boundsMax[0])),
        Json(static_cast<double>(gs.boundsMax[1])),
        Json(static_cast<double>(gs.boundsMax[2]))};
    Json::Object gltfObj;
    gltfObj["mesh_count"] = Json(static_cast<std::int64_t>(gs.meshCount));
    gltfObj["node_count"] = Json(static_cast<std::int64_t>(gs.nodeCount));
    gltfObj["material_count"] = Json(static_cast<std::int64_t>(gs.materialCount));
    gltfObj["texture_count"] = Json(static_cast<std::int64_t>(gs.textureCount));
    gltfObj["vertex_count"] = Json(static_cast<std::int64_t>(gs.vertexCount));
    gltfObj["triangle_count"] = Json(static_cast<std::int64_t>(gs.triangleCount));
    gltfObj["bounds_min"] = Json(std::move(bMinArr));
    gltfObj["bounds_max"] = Json(std::move(bMaxArr));
    gltfObj["mesh_names"] = Json(std::move(meshNamesArr));
    PopulateOptionalGltfStatsJson(gs, gltfObj);
    out["gltf"] = Json(std::move(gltfObj));

    Json::Object uiObj;
    auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();
    if (rootObj.valid()) {
        auto readMemberJson = [&](const char* dotPath) -> Json {
            aero::UnifiedValue val{};
            if (host.ReadScriptMember(rootObj, dotPath, val)) {
                return UnifiedValueToJson(host, val);
            }
            return Json(nullptr);
        };
        aero::UnifiedValue kindRet{};
        if (host.InvokeScriptMethod(rootObj, "HostGetInspectedAssetKind", {}, &kindRet)) {
            uiObj["HostGetInspectedAssetKind"] = UnifiedValueToJson(host, kindRet);
        }
        uiObj["inspected_asset_kind_ui"] = readMemberJson("_inspectedAssetKindUi");
        uiObj["mat_name"] = readMemberJson("_matNameBox.Text");
        uiObj["mat_metallic"] = readMemberJson("_matMetallicSlider.Value");
        uiObj["mat_roughness"] = readMemberJson("_matRoughnessSlider.Value");
        uiObj["mat_alb_r"] = readMemberJson("_matAlbR");
        uiObj["mat_alb_g"] = readMemberJson("_matAlbG");
        uiObj["mat_alb_b"] = readMemberJson("_matAlbB");
        uiObj["mat_em_r"] = readMemberJson("_matEmR");
        uiObj["mat_em_g"] = readMemberJson("_matEmG");
        uiObj["mat_em_b"] = readMemberJson("_matEmB");
        uiObj["mat_double_sided"] = readMemberJson("_matDoubleSidedVal");
        uiObj["mat_alpha_blend"] = readMemberJson("_matAlphaBlendVal");
        uiObj["mat_unlit"] = readMemberJson("_matUnlitVal");
        uiObj["tex_ppu_text"] = readMemberJson("_texPpuBox.Text");
        uiObj["tex_cols_text"] = readMemberJson("_texColsBox.Text");
        uiObj["tex_rows_text"] = readMemberJson("_texRowsBox.Text");
        uiObj["tex_pad_text"] = readMemberJson("_texPadBox.Text");
        uiObj["tex_margin_text"] = readMemberJson("_texMarginBox.Text");
        uiObj["tex_nine_l_text"] = readMemberJson("_texNineLBox.Text");
        uiObj["tex_nine_r_text"] = readMemberJson("_texNineRBox.Text");
        uiObj["tex_nine_t_text"] = readMemberJson("_texNineTBox.Text");
        uiObj["tex_nine_b_text"] = readMemberJson("_texNineBBox.Text");
        uiObj["tex_slice_summary"] = readMemberJson("_texSliceSummaryText.Text");
        uiObj["gltf_stats_text"] = readMemberJson("_gltfStatsText.Text");
        uiObj["gltf_bounds_text"] = readMemberJson("_gltfBoundsText.Text");
        uiObj["gltf_mesh_names_text"] = readMemberJson("_gltfMeshNamesText.Text");
        uiObj["gltf_joints_text"] = readMemberJson("_gltfJointsText.Text");
        uiObj["gltf_scale_text"] = readMemberJson("_gltfScaleBox.Text");
    }
    out["ui"] = Json(std::move(uiObj));
    return Json(std::move(out));
}

[[nodiscard]] Json BuildQueryAuthoringState(aero_studio::StudioWorkbenchSession& session) {
    Json::Object out;
    out["last_compiled_graph_code"] = Json(session.LastCompiledGraphCode());
    out["last_compiled_graph_is_glsl"] = Json(session.LastCompiledGraphIsGlsl());
    {
        Json::Object camObj;
        const auto cp = session.EditorCameraPos();
        const auto ct = session.EditorCameraTarget();
        camObj["pos"] = Json(Json::Array{Json(static_cast<double>(cp.x)), Json(static_cast<double>(cp.y)), Json(static_cast<double>(cp.z))});
        camObj["target"] = Json(Json::Array{Json(static_cast<double>(ct.x)), Json(static_cast<double>(ct.y)), Json(static_cast<double>(ct.z))});
        camObj["fov_deg"] = Json(static_cast<double>(session.EditorCameraFovDeg()));
        camObj["ortho_half_height"] = Json(static_cast<double>(session.EditorCameraOrthoHalfHeight()));
        camObj["ortho_2d"] = Json(session.IsEditorCameraOrtho2D());
        camObj["fly_speed"] = Json(static_cast<double>(session.FlySpeed()));
        out["editor_camera"] = Json(std::move(camObj));
    }

    const auto& rel = session.LastReloadStats();
    Json::Array relDiags;
    for (const auto& d : rel.diagnostics) {
        relDiags.emplace_back(d);
    }
    Json::Object relObj;
    relObj["succeeded"] = Json(rel.succeeded);
    relObj["updated_instances"] = Json(static_cast<std::int64_t>(rel.updatedInstances));
    relObj["diagnostic_count"] = Json(static_cast<std::int64_t>(rel.diagnostics.size()));
    relObj["diagnostics"] = Json(std::move(relDiags));
    out["script_reload"] = Json(std::move(relObj));

    const auto& ps = session.Settings();
    Json::Array inputArr;
    Json::Array inputNames;
    for (const auto& ia : ps.inputActions) {
        Json::Array keys;
        for (const auto& k : ia.keys) {
            keys.emplace_back(k);
        }
        Json::Object iaObj;
        iaObj["action"] = Json(ia.actionName);
        iaObj["keys"] = Json(std::move(keys));
        iaObj["axis_name"] = Json(ia.axisName);
        iaObj["axis_scale"] = Json(static_cast<double>(ia.axisScale));
        inputNames.emplace_back(ia.actionName);
        inputArr.emplace_back(std::move(iaObj));
    }
    Json::Array layerNames;
    for (const auto& ln : ps.physicsLayers.layerNames) {
        layerNames.emplace_back(ln);
    }
    Json::Object psObj;
    psObj["project_name"] = Json(ps.projectName);
    psObj["default_render_mode"] = Json(ps.defaultRenderMode);
    psObj["physics_backend_2d"] = Json(ps.physicsBackend2D);
    PopulateOptionalProjectSettings3DJson(ps, psObj);
    psObj["startup_scene_path"] = Json(ps.startupScenePath);
    psObj["startup_xaml_path"] = Json(ps.startupXamlPath);
    psObj["input_action_count"] = Json(static_cast<std::int64_t>(ps.inputActions.size()));
    psObj["input_action_names"] = Json(std::move(inputNames));
    psObj["input_actions"] = Json(std::move(inputArr));
    psObj["physics_layer_names"] = Json(std::move(layerNames));
    psObj["layer_0_1_collide"] = Json(ps.physicsLayers.LayersCollide(0u, 1u));
    psObj["layer_1_2_collide"] = Json(ps.physicsLayers.LayersCollide(1u, 2u));
    out["project_settings"] = Json(std::move(psObj));

    const auto& aot = session.LastAotCookReport();
    Json::Object aotObj;
    aotObj["succeeded"] = Json(aot.succeeded);
    aotObj["reachable_asset_count"] = Json(static_cast<std::int64_t>(aot.reachableAssetCount));
    aotObj["pruned_dead_asset_count"] = Json(static_cast<std::int64_t>(aot.prunedDeadAssetCount));
    aotObj["pruned_mir_functions"] = Json(static_cast<std::int64_t>(aot.prunedMirFunctions));
    aotObj["pak_entry_count"] = Json(static_cast<std::int64_t>(aot.pakEntryCount));
    aotObj["generated_pak_path"] = Json(aot.generatedPakPath.generic_u8string());
    out["aot_report"] = Json(std::move(aotObj));
    return Json(std::move(out));
}

[[nodiscard]] Json BuildQueryRuntimeHost(aero_studio::StudioWorkbenchSession& session) {
    const auto& rt = session.ActiveRuntimeBridge();
    auto* ext = session.ExternalRuntimeBridge();

    Json::Object out;
    out["connected"] = Json(session.HasExternalRuntimeConnected());
    out["is_running"] = Json(rt.IsRunning());
    out["is_paused"] = Json(rt.IsPaused());
    out["run_mode"] = Json(RuntimeRunModeToString(rt.RunMode()));

    if (ext && ext->IsConnected()) {
        out["remote_engine_name"] = Json(ext->RemoteEngineName());
        out["remote_rhi_backend"] = Json(ext->RemoteRhiBackend());
        out["child_pid"] = Json(static_cast<std::int64_t>(ext->ChildProcessId()));
        out["has_shm_ring"] = Json(ext->HasSharedMemoryRing());
        out["is_camera_ejected"] = Json(ext->IsCameraEjected());

        std::vector<aero_studio::bridge::LiveRuntimeEntityNode> liveNodes;
        const bool enumOk = ext->EnumerateLiveSceneTree(liveNodes);
        out["live_tree_ok"] = Json(enumOk);
        out["live_entity_count"] = Json(static_cast<std::int64_t>(liveNodes.size()));

        Json::Array liveArr;
        Json::Object liveByName;
        for (const auto& ln : liveNodes) {
            Json::Object nObj;
            nObj["id"] = Json(static_cast<std::int64_t>(ln.id));
            nObj["parent_id"] = Json(static_cast<std::int64_t>(ln.parentId));
            nObj["name"] = Json(ln.name);
            nObj["unique_name"] = Json(ln.uniqueName);
            nObj["active"] = Json(ln.active);
            nObj["is_runtime_spawned"] = Json(ln.isRuntimeSpawned);

            aero_studio::bridge::LiveRuntimeInspectData insp{};
            if (ext->InspectLiveEntity(ln.id, insp)) {
                nObj["pos_x"] = Json(static_cast<double>(insp.position[0]));
                nObj["pos_y"] = Json(static_cast<double>(insp.position[1]));
                nObj["pos_z"] = Json(static_cast<double>(insp.position[2]));
                nObj["rot_x"] = Json(static_cast<double>(insp.rotationDeg[0]));
                nObj["rot_y"] = Json(static_cast<double>(insp.rotationDeg[1]));
                nObj["rot_z"] = Json(static_cast<double>(insp.rotationDeg[2]));
                nObj["scale_x"] = Json(static_cast<double>(insp.scale[0]));
                nObj["scale_y"] = Json(static_cast<double>(insp.scale[1]));
                nObj["scale_z"] = Json(static_cast<double>(insp.scale[2]));
                Json::Object sfObj;
                for (const auto& [card, fname, fval] : insp.scriptFields) {
                    sfObj[card + "." + fname] = Json(fval);
                }
                nObj["script_fields"] = Json(std::move(sfObj));
            }
            if (!ln.name.empty() && liveByName.find(ln.name) == liveByName.end()) {
                liveByName[ln.name] = Json(nObj);
            }
            if (!ln.uniqueName.empty() && liveByName.find(ln.uniqueName) == liveByName.end()) {
                liveByName[ln.uniqueName] = Json(nObj);
            }
            liveArr.emplace_back(std::move(nObj));
        }
        out["live_entities"] = Json(std::move(liveArr));
        out["live_by_name"] = Json(std::move(liveByName));
    } else {
        out["live_tree_ok"] = Json(false);
        out["live_entity_count"] = Json(static_cast<std::int64_t>(0));
        out["live_entities"] = Json(Json::Array{});
        out["live_by_name"] = Json(Json::Object{});
    }
    return Json(std::move(out));
}

[[nodiscard]] bool CreateAmobFixture(
    const Json& actionObj,
    const std::filesystem::path& projectDir,
    Json& outData,
    std::string& outErr) {
    using namespace aero::motion;

    std::string preset = "BoostOrb";
    if (const auto* p = actionObj.find("preset"); p && p->isString() && !p->stringValue().empty()) {
        preset = p->stringValue();
    }
    const auto* outPathNode = actionObj.find("out_path");
    if (!outPathNode || !outPathNode->isString() || outPathNode->stringValue().empty()) {
        outErr = "create_amob_fixture requires non-empty 'out_path'";
        return false;
    }
    std::filesystem::path outPath(outPathNode->stringValue());
    if (outPath.is_relative() && !projectDir.empty()) {
        outPath = projectDir / outPath;
    }

    MotionDocumentBuilder b;
    auto addEllipse = [&](float w, float h) -> std::uint32_t {
        const auto idx = static_cast<std::uint32_t>(b.paths.size());
        MotionPathDef p{};
        p.kind = MotionPathKind::Ellipse;
        p.width = w;
        p.height = h;
        p.originX = 0.5f;
        p.originY = 0.5f;
        b.paths.push_back(p);
        return idx;
    };
    auto addRect = [&](float w, float h, float r) -> std::uint32_t {
        const auto idx = static_cast<std::uint32_t>(b.paths.size());
        MotionPathDef p{};
        p.kind = MotionPathKind::Rectangle;
        p.width = w;
        p.height = h;
        p.originX = 0.5f;
        p.originY = 0.5f;
        p.radiusTL = p.radiusTR = p.radiusBR = p.radiusBL = r;
        b.paths.push_back(p);
        return idx;
    };
    auto addHexPoly = [&](float radius) -> std::uint32_t {
        const auto vStart = static_cast<std::uint32_t>(b.pathVertices.size());
        constexpr float kPi = 3.14159265f;
        for (int i = 0; i < 6; ++i) {
            const float ang = static_cast<float>(i) * (kPi / 3.0f);
            MotionPathVertexDef v{};
            v.x = std::cos(ang) * radius;
            v.y = std::sin(ang) * radius;
            b.pathVertices.push_back(v);
        }
        const auto idx = static_cast<std::uint32_t>(b.paths.size());
        MotionPathDef p{};
        p.kind = MotionPathKind::Points;
        p.closed = 1u;
        p.verticesRange = {vStart, 6u};
        b.paths.push_back(p);
        return idx;
    };
    auto addSolid = [&](std::uint32_t argb, bool isStroke = false, float strokeW = 0.0f) -> std::uint32_t {
        const auto idx = static_cast<std::uint32_t>(b.paints.size());
        MotionPaintDef pt{};
        pt.style = MotionPaintStyle::Solid;
        pt.solidArgb = argb;
        pt.isStroke = isStroke ? 1u : 0u;
        pt.strokeThickness = strokeW;
        b.paints.push_back(pt);
        return idx;
    };
    auto addTrack = [&](std::uint32_t nodeIdx,
                        MotionPropTarget prop,
                        const std::vector<std::pair<float, float>>& keys,
                        bool spring = false,
                        float stiffness = 140.0f,
                        float damping = 0.65f) {
        const auto kfStart = static_cast<std::uint32_t>(b.keyFrames.size());
        for (const auto& kv : keys) {
            MotionKeyFrameDef kf{};
            kf.timeSec = kv.first;
            kf.scalarValue = kv.second;
            kf.interpKind = spring ? MotionInterpKind::Spring : MotionInterpKind::CubicBezier;
            b.keyFrames.push_back(kf);
        }
        MotionTrackDef t{};
        t.targetNodeIdx = nodeIdx;
        t.propTarget = prop;
        t.valueKind = spring ? MotionTrackValueKind::SpringFloat : MotionTrackValueKind::Float;
        t.springStiffness = stiffness;
        t.springDamping = damping;
        t.springMass = 1.0f;
        t.keyFramesRange = {kfStart, static_cast<std::uint32_t>(keys.size())};
        b.tracks.push_back(t);
    };

    const std::string presetLow = ToLowerAscii(preset);
    std::string artboardName = "BoostOrb";
    float artW = 180.0f;
    float artH = 180.0f;
    bool addTriggerCollider = false;
    bool addHeroColliders = false;

    if (presetLow == "orb") {
        artboardName = "Orb";
        artW = 128.0f;
        artH = 128.0f;
        const auto pRing = addEllipse(88.0f, 88.0f);
        const auto ptRingFill = addSolid(0x3338BDF8u);
        (void)addSolid(0xFF38BDF8u, true, 3.0f);
        const auto pCore = addEllipse(42.0f, 42.0f);
        const auto ptCore = addSolid(0xFF22D3EEu);

        MotionNodeDef root{};
        root.name = b.InternString("OrbRoot");
        root.kind = MotionNodeKind::Bone;
        root.x = 64.0f;
        root.y = 64.0f;
        root.boneLength = 24.0f;
        b.nodes.push_back(root);

        MotionNodeDef ring{};
        ring.name = b.InternString("OuterHalo");
        ring.kind = MotionNodeKind::Shape;
        ring.parentNodeIdx = 0u;
        ring.pathsRange = {pRing, 1u};
        ring.paintsRange = {ptRingFill, 2u};
        b.nodes.push_back(ring);

        MotionNodeDef core{};
        core.name = b.InternString("CorePulse");
        core.kind = MotionNodeKind::Shape;
        core.parentNodeIdx = 0u;
        core.pathsRange = {pCore, 1u};
        core.paintsRange = {ptCore, 1u};
        b.nodes.push_back(core);

        const auto tr0 = static_cast<std::uint32_t>(b.tracks.size());
        addTrack(2u, MotionPropTarget::ScaleX, {{0.0f, 0.92f}, {0.5f, 1.12f}, {1.0f, 0.92f}}, true);
        addTrack(2u, MotionPropTarget::ScaleY, {{0.0f, 0.92f}, {0.5f, 1.12f}, {1.0f, 0.92f}}, true);
        MotionClipDef cIdle{};
        cIdle.name = b.InternString("Idle");
        cIdle.durationSec = 1.0f;
        cIdle.loopMode = MotionLoopMode::Loop;
        cIdle.tracksRange = {tr0, static_cast<std::uint32_t>(b.tracks.size()) - tr0};
        b.clips.push_back(cIdle);

        const auto tr1 = static_cast<std::uint32_t>(b.tracks.size());
        addTrack(1u, MotionPropTarget::RotationRad, {{0.0f, 0.0f}, {0.6f, 3.14159f}});
        MotionClipDef cPulse{};
        cPulse.name = b.InternString("Pulse");
        cPulse.durationSec = 0.6f;
        cPulse.loopMode = MotionLoopMode::OneShot;
        cPulse.tracksRange = {tr1, static_cast<std::uint32_t>(b.tracks.size()) - tr1};
        b.clips.push_back(cPulse);

        MotionSmInputDef inActive{};
        inActive.name = b.InternString("IsActive");
        inActive.kind = MotionSmInputKind::Bool;
        inActive.defaultValue = 0.0f;
        b.smInputs.push_back(inActive);

        MotionSmConditionDef condToPulse{};
        condToPulse.inputIdx = 0u;
        condToPulse.op = MotionSmCondOp::Equal;
        condToPulse.threshold = 1.0f;
        b.smConditions.push_back(condToPulse);

        MotionSmTransitionDef t0{};
        t0.toStateIdx = 1u;
        t0.durationSec = 0.15f;
        t0.conditionsRange = {0u, 1u};
        b.smTransitions.push_back(t0);

        MotionSmTransitionDef t1{};
        t1.toStateIdx = 0u;
        t1.durationSec = 0.15f;
        t1.exitTime = 1.0f;
        t1.flags = 1u;
        b.smTransitions.push_back(t1);

        MotionSmStateDef s0{};
        s0.name = b.InternString("Idle");
        s0.kind = MotionSmStateKind::Clip;
        s0.clipIdx = 0u;
        s0.transitionsRange = {0u, 1u};
        b.smStates.push_back(s0);

        MotionSmStateDef s1{};
        s1.name = b.InternString("Pulse");
        s1.kind = MotionSmStateKind::Clip;
        s1.clipIdx = 1u;
        s1.transitionsRange = {1u, 1u};
        b.smStates.push_back(s1);

        MotionSmLayerDef layer{};
        layer.name = b.InternString("BaseLayer");
        layer.entryStateIdx = 0u;
        layer.statesRange = {0u, 2u};
        b.smLayers.push_back(layer);

        MotionStateMachineDef sm{};
        sm.name = b.InternString("OrbSM");
        sm.inputsRange = {0u, 1u};
        sm.layersRange = {0u, 1u};
        b.stateMachines.push_back(sm);
    } else if (presetLow == "hero2d") {
        artboardName = "Hero2D";
        artW = 240.0f;
        artH = 240.0f;
        addHeroColliders = true;
        const auto pTorso = addRect(44.0f, 56.0f, 10.0f);
        const auto ptTorsoFill = addSolid(0xFF1E293Bu);
        (void)addSolid(0xFF38BDF8u, true, 2.5f);
        const auto pSword = addRect(64.0f, 12.0f, 4.0f);
        const auto ptSwordFill = addSolid(0xFF22D3EEu);
        (void)addSolid(0xFFE0F2FEu, true, 2.0f);

        MotionNodeDef root{};
        root.name = b.InternString("HeroRoot");
        root.kind = MotionNodeKind::Bone;
        root.x = 120.0f;
        root.y = 140.0f;
        root.boneLength = 36.0f;
        b.nodes.push_back(root);

        MotionNodeDef arm{};
        arm.name = b.InternString("WeaponArm");
        arm.kind = MotionNodeKind::Bone;
        arm.parentNodeIdx = 0u;
        arm.x = 18.0f;
        arm.y = -12.0f;
        arm.boneLength = 42.0f;
        b.nodes.push_back(arm);

        MotionNodeDef torso{};
        torso.name = b.InternString("Torso");
        torso.kind = MotionNodeKind::Shape;
        torso.parentNodeIdx = 0u;
        torso.pathsRange = {pTorso, 1u};
        torso.paintsRange = {ptTorsoFill, 2u};
        b.nodes.push_back(torso);

        MotionNodeDef blade{};
        blade.name = b.InternString("Blade");
        blade.kind = MotionNodeKind::Shape;
        blade.parentNodeIdx = 1u;
        blade.x = 28.0f;
        blade.pathsRange = {pSword, 1u};
        blade.paintsRange = {ptSwordFill, 2u};
        b.nodes.push_back(blade);

        MotionNodeDef ikTarget{};
        ikTarget.name = b.InternString("IkTarget_Weapon");
        ikTarget.kind = MotionNodeKind::Group;
        ikTarget.parentNodeIdx = 0u;
        ikTarget.x = 58.0f;
        ikTarget.y = -20.0f;
        b.nodes.push_back(ikTarget);

        MotionConstraintDef ik{};
        ik.kind = MotionConstraintKind::IkTwoBone;
        ik.ownerNodeIdx = 1u;
        ik.auxNodeIdx = kMotionInvalidIndex;
        ik.targetNodeIdx = 4u;
        ik.strength = 1.0f;
        b.constraints.push_back(ik);

        const auto tr0 = static_cast<std::uint32_t>(b.tracks.size());
        addTrack(0u, MotionPropTarget::Y, {{0.0f, 140.0f}, {0.5f, 134.0f}, {1.0f, 140.0f}});
        MotionClipDef cIdle{};
        cIdle.name = b.InternString("Idle");
        cIdle.durationSec = 1.0f;
        cIdle.loopMode = MotionLoopMode::Loop;
        cIdle.tracksRange = {tr0, static_cast<std::uint32_t>(b.tracks.size()) - tr0};
        b.clips.push_back(cIdle);

        const auto tr1 = static_cast<std::uint32_t>(b.tracks.size());
        addTrack(1u, MotionPropTarget::RotationRad, {{0.0f, -0.6f}, {0.18f, 1.2f}, {0.4f, -0.4f}});
        MotionClipDef cAttack{};
        cAttack.name = b.InternString("Slash");
        cAttack.durationSec = 0.4f;
        cAttack.loopMode = MotionLoopMode::OneShot;
        cAttack.tracksRange = {tr1, static_cast<std::uint32_t>(b.tracks.size()) - tr1};
        b.clips.push_back(cAttack);

        MotionSmInputDef trig{};
        trig.name = b.InternString("AttackTrigger");
        trig.kind = MotionSmInputKind::Trigger;
        b.smInputs.push_back(trig);

        MotionSmConditionDef cond{};
        cond.inputIdx = 0u;
        cond.op = MotionSmCondOp::TriggerFired;
        b.smConditions.push_back(cond);

        MotionSmTransitionDef t0{};
        t0.toStateIdx = 1u;
        t0.durationSec = 0.08f;
        t0.conditionsRange = {0u, 1u};
        b.smTransitions.push_back(t0);

        MotionSmTransitionDef t1{};
        t1.toStateIdx = 0u;
        t1.durationSec = 0.12f;
        t1.exitTime = 0.95f;
        t1.flags = 1u;
        b.smTransitions.push_back(t1);

        MotionSmStateDef s0{};
        s0.name = b.InternString("Idle");
        s0.kind = MotionSmStateKind::Clip;
        s0.clipIdx = 0u;
        s0.transitionsRange = {0u, 1u};
        b.smStates.push_back(s0);

        MotionSmStateDef s1{};
        s1.name = b.InternString("Slash");
        s1.kind = MotionSmStateKind::Clip;
        s1.clipIdx = 1u;
        s1.transitionsRange = {1u, 1u};
        b.smStates.push_back(s1);

        MotionSmLayerDef layer{};
        layer.name = b.InternString("BaseLayer");
        layer.entryStateIdx = 0u;
        layer.statesRange = {0u, 2u};
        b.smLayers.push_back(layer);

        MotionStateMachineDef sm{};
        sm.name = b.InternString("Hero2DSM");
        sm.inputsRange = {0u, 1u};
        sm.layersRange = {0u, 1u};
        b.stateMachines.push_back(sm);
    } else {
        // Default / BoostOrb (or Custom with optional overrides)
        if (const auto* n = actionObj.find("artboard_name"); n && n->isString() && !n->stringValue().empty()) {
            artboardName = n->stringValue();
        }
        if (const auto* w = actionObj.find("width"); w && w->isNumber() && w->numberValue(0.0) > 0.0) {
            artW = static_cast<float>(w->numberValue(180.0));
        }
        if (const auto* h = actionObj.find("height"); h && h->isNumber() && h->numberValue(0.0) > 0.0) {
            artH = static_cast<float>(h->numberValue(180.0));
        }
        std::uint32_t primaryColor = 0xFF38BDF8u;
        if (const auto* col = actionObj.find("primary_color"); col && col->isString()) {
            primaryColor = ParseArgbHex(col->stringValue(), primaryColor);
        }
        addTriggerCollider = true;

        const auto pHex = addHexPoly(62.0f);
        const auto ptHexFill = addSolid(0x2838BDF8u);
        (void)addSolid(primaryColor, true, 3.0f);
        const auto pCore = addEllipse(52.0f, 52.0f);
        const auto ptCoreFill = addSolid(0xFF22D3EEu);
        (void)addSolid(0xFFFF38D0u, true, 2.0f);

        MotionNodeDef boneRoot{};
        boneRoot.name = b.InternString("Bone_Root");
        boneRoot.kind = MotionNodeKind::Bone;
        boneRoot.x = artW * 0.5f;
        boneRoot.y = artH * 0.5f;
        boneRoot.boneLength = 32.0f;
        b.nodes.push_back(boneRoot);

        MotionNodeDef boneOuter{};
        boneOuter.name = b.InternString("Bone_OuterRing");
        boneOuter.kind = MotionNodeKind::Bone;
        boneOuter.parentNodeIdx = 0u;
        boneOuter.boneLength = 48.0f;
        b.nodes.push_back(boneOuter);

        MotionNodeDef boneCore{};
        boneCore.name = b.InternString("Bone_CorePulse");
        boneCore.kind = MotionNodeKind::Bone;
        boneCore.parentNodeIdx = 0u;
        boneCore.boneLength = 20.0f;
        b.nodes.push_back(boneCore);

        MotionNodeDef hexRing{};
        hexRing.name = b.InternString("HexEnergyRing");
        hexRing.kind = MotionNodeKind::Shape;
        hexRing.parentNodeIdx = 1u;
        hexRing.pathsRange = {pHex, 1u};
        hexRing.paintsRange = {ptHexFill, 2u};
        b.nodes.push_back(hexRing);

        MotionNodeDef coreOrb{};
        coreOrb.name = b.InternString("CoreGlowOrb");
        coreOrb.kind = MotionNodeKind::Shape;
        coreOrb.parentNodeIdx = 2u;
        coreOrb.pathsRange = {pCore, 1u};
        coreOrb.paintsRange = {ptCoreFill, 2u};
        b.nodes.push_back(coreOrb);

        MotionNodeDef ikTarget{};
        ikTarget.name = b.InternString("IkTarget_Outer");
        ikTarget.kind = MotionNodeKind::Group;
        ikTarget.parentNodeIdx = 0u;
        ikTarget.x = 48.0f;
        ikTarget.y = -16.0f;
        b.nodes.push_back(ikTarget);

        MotionConstraintDef ik{};
        ik.kind = MotionConstraintKind::IkTwoBone;
        ik.ownerNodeIdx = 1u;
        ik.auxNodeIdx = kMotionInvalidIndex;
        ik.targetNodeIdx = 5u;
        ik.strength = 1.0f;
        b.constraints.push_back(ik);

        MotionPhysicsDef phys{};
        phys.targetNodeIdx = 1u;
        phys.inertia = 0.5f;
        phys.strength = 140.0f;
        phys.damping = 0.65f;
        b.physics.push_back(phys);

        const auto tr0 = static_cast<std::uint32_t>(b.tracks.size());
        addTrack(1u, MotionPropTarget::RotationRad, {{0.0f, 0.0f}, {0.6f, 1.5708f}, {1.2f, 3.14159f}}, true);
        addTrack(2u, MotionPropTarget::ScaleX, {{0.0f, 0.94f}, {0.6f, 1.08f}, {1.2f, 0.94f}}, true);
        addTrack(2u, MotionPropTarget::ScaleY, {{0.0f, 0.94f}, {0.6f, 1.08f}, {1.2f, 0.94f}}, true);
        MotionClipDef cIdle{};
        cIdle.name = b.InternString("Idle");
        cIdle.durationSec = 1.2f;
        cIdle.loopMode = MotionLoopMode::Loop;
        cIdle.tracksRange = {tr0, static_cast<std::uint32_t>(b.tracks.size()) - tr0};
        b.clips.push_back(cIdle);

        const auto tr1 = static_cast<std::uint32_t>(b.tracks.size());
        addTrack(1u, MotionPropTarget::RotationRad, {{0.0f, 0.0f}, {0.8f, 6.28318f}}, true, 220.0f, 0.55f);
        addTrack(3u, MotionPropTarget::Opacity, {{0.0f, 0.7f}, {0.4f, 1.0f}, {0.8f, 0.7f}});
        MotionClipDef cCharging{};
        cCharging.name = b.InternString("Charging");
        cCharging.durationSec = 0.8f;
        cCharging.loopMode = MotionLoopMode::Loop;
        cCharging.tracksRange = {tr1, static_cast<std::uint32_t>(b.tracks.size()) - tr1};
        b.clips.push_back(cCharging);

        const auto tr2 = static_cast<std::uint32_t>(b.tracks.size());
        addTrack(2u, MotionPropTarget::ScaleX, {{0.0f, 1.0f}, {0.15f, 1.45f}, {0.5f, 1.0f}}, true, 320.0f, 0.5f);
        addTrack(2u, MotionPropTarget::ScaleY, {{0.0f, 1.0f}, {0.15f, 1.45f}, {0.5f, 1.0f}}, true, 320.0f, 0.5f);
        MotionClipDef cBurst{};
        cBurst.name = b.InternString("Burst");
        cBurst.durationSec = 0.5f;
        cBurst.loopMode = MotionLoopMode::OneShot;
        cBurst.tracksRange = {tr2, static_cast<std::uint32_t>(b.tracks.size()) - tr2};
        b.clips.push_back(cBurst);

        MotionSmInputDef inEnergy{};
        inEnergy.name = b.InternString("Energy");
        inEnergy.kind = MotionSmInputKind::Number;
        inEnergy.defaultValue = 40.0f;
        b.smInputs.push_back(inEnergy);

        MotionSmInputDef inReady{};
        inReady.name = b.InternString("IsReady");
        inReady.kind = MotionSmInputKind::Bool;
        inReady.defaultValue = 0.0f;
        b.smInputs.push_back(inReady);

        MotionSmConditionDef cToCharge{};
        cToCharge.inputIdx = 0u;
        cToCharge.op = MotionSmCondOp::GreaterOrEqual;
        cToCharge.threshold = 50.0f;
        b.smConditions.push_back(cToCharge);

        MotionSmConditionDef cToBurst{};
        cToBurst.inputIdx = 1u;
        cToBurst.op = MotionSmCondOp::Equal;
        cToBurst.threshold = 1.0f;
        b.smConditions.push_back(cToBurst);

        MotionSmConditionDef cToIdle{};
        cToIdle.inputIdx = 0u;
        cToIdle.op = MotionSmCondOp::Less;
        cToIdle.threshold = 50.0f;
        b.smConditions.push_back(cToIdle);

        // Transition 0: Idle -> Charging
        MotionSmTransitionDef t0{};
        t0.toStateIdx = 1u;
        t0.durationSec = 0.15f;
        t0.conditionsRange = {0u, 1u};
        b.smTransitions.push_back(t0);

        // Transition 1: Charging -> Burst
        MotionSmTransitionDef t1{};
        t1.toStateIdx = 2u;
        t1.durationSec = 0.10f;
        t1.conditionsRange = {1u, 1u};
        b.smTransitions.push_back(t1);

        // Transition 2: Charging -> Idle
        MotionSmTransitionDef t2{};
        t2.toStateIdx = 0u;
        t2.durationSec = 0.18f;
        t2.conditionsRange = {2u, 1u};
        b.smTransitions.push_back(t2);

        // Transition 3: Burst -> Idle (exitTime)
        MotionSmTransitionDef t3{};
        t3.toStateIdx = 0u;
        t3.durationSec = 0.12f;
        t3.exitTime = 0.95f;
        t3.flags = 1u;
        b.smTransitions.push_back(t3);

        MotionSmStateDef sIdle{};
        sIdle.name = b.InternString("Idle");
        sIdle.kind = MotionSmStateKind::Clip;
        sIdle.clipIdx = 0u;
        sIdle.transitionsRange = {0u, 1u};
        b.smStates.push_back(sIdle);

        MotionSmStateDef sCharging{};
        sCharging.name = b.InternString("Charging");
        sCharging.kind = MotionSmStateKind::Clip;
        sCharging.clipIdx = 1u;
        sCharging.transitionsRange = {1u, 2u};
        b.smStates.push_back(sCharging);

        MotionSmStateDef sBurst{};
        sBurst.name = b.InternString("Burst");
        sBurst.kind = MotionSmStateKind::Clip;
        sBurst.clipIdx = 2u;
        sBurst.transitionsRange = {3u, 1u};
        b.smStates.push_back(sBurst);

        MotionSmLayerDef layer{};
        layer.name = b.InternString("BaseLayer");
        layer.entryStateIdx = 0u;
        layer.statesRange = {0u, 3u};
        b.smLayers.push_back(layer);

        MotionStateMachineDef sm{};
        sm.name = b.InternString("SkillOrbSM");
        sm.inputsRange = {0u, 2u};
        sm.layersRange = {0u, 1u};
        b.stateMachines.push_back(sm);
    }

    MotionArtboardDef ab{};
    ab.name = b.InternString(artboardName);
    ab.width = artW;
    ab.height = artH;
    ab.nodesRange = {0u, static_cast<std::uint32_t>(b.nodes.size())};
    ab.clipsRange = {0u, static_cast<std::uint32_t>(b.clips.size())};
    ab.stateMachinesRange = {0u, static_cast<std::uint32_t>(b.stateMachines.size())};
    ab.defaultClipIdx = b.clips.empty() ? kMotionInvalidIndex : 0u;
    ab.defaultStateMachineIdx = b.stateMachines.empty() ? kMotionInvalidIndex : 0u;
    b.artboards.push_back(ab);

    std::vector<std::uint8_t> bytes;
    if (!b.BuildAmobBytes(bytes, &outErr)) {
        return false;
    }

    aero_studio::EditorTransactionBus txBus;
    aero_studio::MotionAuthoringController ctrl(txBus);
    if (!ctrl.LoadAmobBytes(bytes.data(), bytes.size(), 0u, 0u, &outErr)) {
        return false;
    }

    if (addTriggerCollider) {
        motion_editor_collider_t col{};
        col.bone_node_index = 1u;
        col.shape = 2u; // Circle
        col.role = 2u;  // Trigger
        col.layer_mask = 1u;
        col.half_w = 54.0f;
        col.half_h = 54.0f;
        std::snprintf(col.name, sizeof(col.name), "%s", "TriggerZone");
        if (!ctrl.AddCollider(col, nullptr)) {
            outErr = "Failed to add TriggerZone collider";
            return false;
        }
    } else if (addHeroColliders) {
        motion_editor_collider_t hit{};
        hit.bone_node_index = 1u;
        hit.shape = 1u; // OBB
        hit.role = 0u;  // Hitbox
        hit.layer_mask = 1u;
        hit.offset_x = 32.0f;
        hit.half_w = 34.0f;
        hit.half_h = 12.0f;
        std::snprintf(hit.name, sizeof(hit.name), "%s", "WeaponHitbox");
        if (!ctrl.AddCollider(hit, nullptr)) {
            outErr = "Failed to add WeaponHitbox collider";
            return false;
        }
    }

    if (!ctrl.SaveAmobFile(outPath, &outErr)) {
        return false;
    }

    bool writeImport = true;
    if (const auto* wi = actionObj.find("write_import_sidecar"); wi && wi->isBool()) {
        writeImport = wi->boolValue(true);
    }
    if (writeImport) {
        std::string relKey = outPath.filename().string();
        if (!projectDir.empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(outPath, projectDir, ec);
            if (!ec && !rel.empty()) {
                relKey = rel.generic_string();
            }
        }
        const auto guid = realscript::text::AssetGuid::fromAssetPath(relKey);
        const std::string sidecar =
            "@aero-import version=1\n"
            "guid=" + guid.toString() + "\n"
            "importer=aero_motion\n";
        const std::filesystem::path importPath(outPath.string() + ".import");
        if (!WriteFileUtf8(importPath, sidecar)) {
            outErr = "Failed to write .amob.import sidecar: " + importPath.string();
            return false;
        }
    }

    const auto sum = ctrl.GetSummary();
    std::vector<std::uint8_t> finalBytes;
    (void)ctrl.ExportAmobBytes(finalBytes, nullptr);
    Json::Object obj;
    obj["path"] = Json(outPath.generic_u8string());
    obj["preset"] = Json(preset);
    obj["byte_size"] = Json(static_cast<std::int64_t>(finalBytes.size()));
    obj["artboard_count"] = Json(static_cast<std::int64_t>(sum.artboardCount));
    obj["node_count"] = Json(static_cast<std::int64_t>(sum.nodeCount));
    obj["clip_count"] = Json(static_cast<std::int64_t>(sum.clipCount));
    obj["collider_count"] = Json(static_cast<std::int64_t>(sum.colliderCount));
    obj["state_machine_count"] = Json(static_cast<std::int64_t>(sum.stateMachineCount));
    obj["ik_target_count"] = Json(static_cast<std::int64_t>(ctrl.GetIkTargetNodeIndices().size()));
    outData = Json(std::move(obj));
    return true;
}

[[nodiscard]] bool ValidateProjectHeadless(
    const Json& actionObj,
    const std::filesystem::path& currentProjectDir,
    Json& outData,
    std::string& outErr) {
    std::filesystem::path projDir = currentProjectDir;
    if (const auto* p = actionObj.find("project_dir"); p && p->isString() && !p->stringValue().empty()) {
        projDir = std::filesystem::path(p->stringValue());
    } else if (const auto* p2 = actionObj.find("path"); p2 && p2->isString() && !p2->stringValue().empty()) {
        projDir = std::filesystem::path(p2->stringValue());
    }
    if (projDir.empty()) {
        outErr = "validate_project requires project_dir or --project";
        return false;
    }

    aero_studio::ProjectSettings settings;
    const std::filesystem::path aeroprojPath = projDir / "project.aeroproj";
    if (!settings.LoadFromFile(aeroprojPath, &outErr)) {
        return false;
    }

    aero_studio::AssetDatabase assetDb;
    if (!assetDb.OpenProjectRoot(projDir, &outErr)) {
        return false;
    }
    (void)assetDb.ScanWorkspace();

    aero_studio::EditorTransactionBus txBus;
    aero_studio::bridge::ComponentSchemaRegistry schemaReg;
    aero_studio::bridge::SchemaDocumentModel schemaDoc(txBus, schemaReg);
    const aero_studio::bridge::ISchemaDocumentHost* activeDocPtr = nullptr;
    std::filesystem::path activeDocPath;
    if (!settings.startupScenePath.empty()) {
        activeDocPath = projDir / settings.startupScenePath;
        if (std::filesystem::is_regular_file(activeDocPath)) {
            if (!schemaDoc.LoadFromFile(activeDocPath, &outErr)) {
                return false;
            }
            activeDocPtr = &schemaDoc;
        }
    }

    aero_studio::ProjectValidator validator;
    const auto report = validator.Validate(assetDb, settings, activeDocPtr, activeDocPath, nullptr);

    std::int64_t motionVerified = 0;
    std::int64_t motionFailed = 0;
    Json::Array motionErrors;
    std::error_code ec;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(projDir, ec)) {
        if (!entry.is_regular_file()) continue;
        if (ToLowerAscii(entry.path().extension().string()) == ".amob") {
            aero_studio::MotionAuthoringController mctrl(txBus);
            std::string merr;
            if (mctrl.LoadAmobFile(entry.path(), 0u, 0u, &merr)) {
                ++motionVerified;
            } else {
                ++motionFailed;
                motionErrors.emplace_back(entry.path().generic_u8string() + ": " + merr);
            }
        }
    }

    Json::Array issueArr;
    for (const auto& iss : report.issues) {
        Json::Object iobj;
        iobj["id"] = Json(iss.id);
        iobj["severity"] = Json(static_cast<std::int64_t>(iss.severity));
        iobj["source_path"] = Json(iss.sourcePath);
        iobj["message"] = Json(iss.message);
        issueArr.emplace_back(std::move(iobj));
    }

    Json::Object obj;
    obj["project_name"] = Json(settings.projectName);
    obj["default_render_mode"] = Json(settings.defaultRenderMode);
    obj["entity_count"] = Json(static_cast<std::int64_t>(activeDocPtr ? schemaDoc.NodeCount() : 0u));
    obj["error_count"] = Json(static_cast<std::int64_t>(report.errorCount));
    obj["warning_count"] = Json(static_cast<std::int64_t>(report.warningCount));
    obj["info_count"] = Json(static_cast<std::int64_t>(report.infoCount));
    obj["scanned_asset_count"] = Json(static_cast<std::int64_t>(report.scannedAssetCount));
    obj["scanned_scene_count"] = Json(static_cast<std::int64_t>(report.scannedSceneCount));
    obj["motion_assets_verified"] = Json(motionVerified);
    obj["motion_assets_failed"] = Json(motionFailed);
    obj["motion_errors"] = Json(std::move(motionErrors));
    obj["issues"] = Json(std::move(issueArr));
    outData = Json(std::move(obj));
    return report.errorCount == 0u && motionFailed == 0;
}

[[nodiscard]] bool ParseCliArgs(int argc, char** argv, CliOptions& opts, std::string& outErr) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto needVal = [&](std::string& val) -> bool {
            if (i + 1 >= argc) {
                outErr = "Missing value for argument: " + arg;
                return false;
            }
            val = argv[++i];
            return true;
        };
        if (arg == "--project") {
            std::string v;
            if (!needVal(v)) return false;
            opts.projectDir = std::filesystem::path(v);
        } else if (arg == "--script" || arg == "--actions") {
            std::string v;
            if (!needVal(v)) return false;
            opts.scriptPath = std::filesystem::path(v);
        } else if (arg == "--out" || arg == "--out-state") {
            std::string v;
            if (!needVal(v)) return false;
            opts.outPath = std::filesystem::path(v);
        } else if (arg == "--studio-root") {
            std::string v;
            if (!needVal(v)) return false;
            opts.studioRoot = std::filesystem::path(v);
        } else if (arg == "--lang") {
            if (!needVal(opts.lang)) return false;
        } else if (arg == "--theme") {
            if (!needVal(opts.theme)) return false;
        } else if (arg == "--width") {
            std::string v;
            if (!needVal(v)) return false;
            opts.width = static_cast<std::uint32_t>(std::stoul(v));
        } else if (arg == "--height") {
            std::string v;
            if (!needVal(v)) return false;
            opts.height = static_cast<std::uint32_t>(std::stoul(v));
        } else if (arg == "--dpi-scale") {
            std::string v;
            if (!needVal(v)) return false;
            opts.dpiScale = std::stof(v);
        } else if (arg == "--rhi-backend") {
            std::string v;
            if (!needVal(v)) return false;
            const std::string low = ToLowerAscii(v);
            if (low == "auto") opts.rhiBackend = aero_studio::RhiBackendPreference::Auto;
            else if (low == "gl" || low == "opengl") opts.rhiBackend = aero_studio::RhiBackendPreference::OpenGL33;
            else if (low == "d3d11") opts.rhiBackend = aero_studio::RhiBackendPreference::D3D11;
            else if (low == "sw" || low == "software") opts.rhiBackend = aero_studio::RhiBackendPreference::Software;
            else {
                outErr = "Unknown --rhi-backend: " + v;
                return false;
            }
        } else if (arg == "--enable-runtime-host") {
            opts.enableRuntimeHost = true;
        } else if (arg == "--runtime-host-exe") {
            std::string v;
            if (!needVal(v)) return false;
            opts.runtimeHostExe = std::filesystem::path(v);
            opts.enableRuntimeHost = true;
        } else if (arg == "--no-ui") {
            opts.noUi = true;
        } else {
            outErr = "Unknown argument: " + arg;
            return false;
        }
    }
    if (opts.scriptPath.empty()) {
        outErr = "--script <actions.json> is required";
        return false;
    }
    if (opts.outPath.empty()) {
        outErr = "--out <result.json> is required";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    aero::motion::RegisterMotionExtension();
    CliOptions opts;
    std::string cliErr;
    if (!ParseCliArgs(argc, argv, opts, cliErr)) {
        std::fprintf(stderr, "[unified_e2e_driver] CLI error: %s\n", cliErr.c_str());
        return 2;
    }

    const std::string scriptRaw = ReadFileUtf8(opts.scriptPath);
    if (scriptRaw.empty()) {
        std::fprintf(stderr, "[unified_e2e_driver] Failed to read script: %s\n", opts.scriptPath.string().c_str());
        return 2;
    }
    std::string jsonErr;
    const auto parsedScript = Json::parse(scriptRaw, jsonErr);
    if (!parsedScript) {
        std::fprintf(stderr, "[unified_e2e_driver] Invalid script JSON: %s\n", jsonErr.c_str());
        return 2;
    }

    Json::Array actions;
    if (parsedScript->isArray()) {
        actions = parsedScript->arrayValue();
    } else if (parsedScript->isObject()) {
        if (const auto* erh = parsedScript->find("enable_runtime_host"); erh && erh->isBool() && erh->boolValue(false)) {
            opts.enableRuntimeHost = true;
        }
        if (const auto* rhe = parsedScript->find("runtime_host_exe"); rhe && rhe->isString() && !rhe->stringValue().empty()) {
            opts.runtimeHostExe = std::filesystem::path(rhe->stringValue());
            opts.enableRuntimeHost = true;
        }
        if (const auto* arr = parsedScript->find("actions"); arr && arr->isArray()) {
            actions = arr->arrayValue();
        } else {
            std::fprintf(stderr, "[unified_e2e_driver] Script object must contain 'actions' array\n");
            return 2;
        }
    } else {
        std::fprintf(stderr, "[unified_e2e_driver] Script JSON must be array or object\n");
        return 2;
    }

    bool onlyHeadlessActions = !actions.empty();
    for (const auto& a : actions) {
        if (!a.isObject()) {
            onlyHeadlessActions = false;
            break;
        }
        const auto* act = a.find("action");
        if (!act || !act->isString() ||
            (act->stringValue() != "create_amob_fixture" && act->stringValue() != "validate_project")) {
            onlyHeadlessActions = false;
            break;
        }
    }
    if (onlyHeadlessActions && opts.projectDir.empty()) {
        opts.noUi = true;
    }

    std::unique_ptr<aero_studio::StudioWorkbenchSession> session;
    std::filesystem::path currentProjectDir = opts.projectDir;

    auto writeFatalJson = [&](const std::string& stage, const std::string& errText) {
        Json::Object rootErr;
        rootErr["ok"] = Json(false);
        rootErr["project_dir"] = Json(currentProjectDir.generic_u8string());
        rootErr["error_stage"] = Json(stage);
        rootErr["error"] = Json(errText);
        (void)WriteFileUtf8(opts.outPath, Json(std::move(rootErr)).dump() + "\n");
    };

    if (!opts.noUi) {
        // Prefer the package staged beside this test driver over the shared
        // CMake build tree, so a frozen E2E run cannot silently load another version.
        std::error_code packageEc;
        const auto stagedPackages =
            std::filesystem::absolute(std::filesystem::path(argv[0]), packageEc).parent_path() / "packages";
        if (!packageEc && std::filesystem::is_regular_file(stagedPackages / "Aero.UI.Workbench.aeropkg", packageEc)) {
            aero::AssemblyRuntimeRegistry::Global().AddAssemblySearchDirectory(stagedPackages.generic_string());
        }
        aero_studio::WorkbenchConfig cfg{};
        const auto stagedStdlib = stagedPackages.parent_path() / "aerogui_stdlib.dll";
        std::error_code stdlibEc;
        if (stagedStdlib.is_absolute() && std::filesystem::is_regular_file(stagedStdlib, stdlibEc)) {
            cfg.stdlibDllPath = stagedStdlib;
        }
        std::fprintf(stdout, "[unified_e2e_driver] stdlib=%s\n", cfg.stdlibDllPath.generic_u8string().c_str());
        cfg.windowWidth = opts.width;
        cfg.windowHeight = opts.height;
        cfg.headless = true;
        cfg.preferSoftwareRasterizer = (opts.rhiBackend == aero_studio::RhiBackendPreference::Software);
        cfg.rhiBackend = opts.rhiBackend;
        // The workbench's normal headless mode intentionally defaults UI to
        // software. An explicit test backend must select its UI device too.
        if (opts.rhiBackend == aero_studio::RhiBackendPreference::D3D11)
            cfg.uiBackend = aero::RequestedBackend::D3D11;
        else if (opts.rhiBackend == aero_studio::RhiBackendPreference::OpenGL33)
            cfg.uiBackend = aero::RequestedBackend::OpenGL;
        cfg.dpiScale = opts.dpiScale;
        cfg.initialLanguage = opts.lang;
        cfg.initialTheme = opts.theme;
        cfg.studioRootDir = opts.studioRoot;
        cfg.loadSystemFonts = true;
        if (opts.enableRuntimeHost) {
            EnableHeadlessRuntimeHostOnConfig(cfg, true);
        }

        session = std::make_unique<aero_studio::StudioWorkbenchSession>(cfg);
        std::string initErr;
        if (!session->InitializeUI(&initErr)) {
            std::fprintf(stderr, "[unified_e2e_driver] InitializeUI failed: %s\n", initErr.c_str());
            writeFatalJson("InitializeUI", initErr);
            return 1;
        }
        PreloadWindowsFonts(*session);

        if (!opts.projectDir.empty()) {
            std::string openErr;
            if (!session->OpenProject(opts.projectDir, &openErr)) {
                std::fprintf(stderr, "[unified_e2e_driver] OpenProject failed: %s\n", openErr.c_str());
                writeFatalJson("OpenProject", openErr);
                return 1;
            }
            if (opts.enableRuntimeHost && !session->HasExternalRuntimeConnected()) {
                std::string rtErr;
                if (!EnsureExternalRuntimeConnected(*session, opts, &rtErr)) {
                    std::fprintf(stderr, "[unified_e2e_driver] ConnectExternalRuntimeHost failed: %s\n", rtErr.c_str());
                    writeFatalJson("ConnectExternalRuntimeHost", rtErr);
                    return 1;
                }
            }
            session->StepFrame(0.016f);
        }
    }

    bool allOk = true;
    Json::Array actionResults;
    Json::Object variables;
    Json::Object queries;

    for (std::size_t idx = 0u; idx < actions.size(); ++idx) {
        const auto& act = actions[idx];
        Json::Object rec;
        rec["index"] = Json(static_cast<std::int64_t>(idx));
        if (!act.isObject()) {
            rec["action"] = Json("");
            rec["ok"] = Json(false);
            rec["error"] = Json("Action item must be a JSON object");
            allOk = false;
            actionResults.emplace_back(std::move(rec));
            break;
        }

        const auto* nameNode = act.find("action");
        if (!nameNode || !nameNode->isString() || nameNode->stringValue().empty()) {
            rec["action"] = Json("");
            rec["ok"] = Json(false);
            rec["error"] = Json("Missing 'action' string");
            allOk = false;
            actionResults.emplace_back(std::move(rec));
            break;
        }

        const std::string actionName = nameNode->stringValue();
        rec["action"] = Json(actionName);
        bool ok = true;
        std::string errMsg;
        Json resultData(nullptr);

        auto requireUi = [&]() -> bool {
            if (!session) {
                ok = false;
                errMsg = "Action '" + actionName + "' requires initialized UI session";
                return false;
            }
            return true;
        };

        if (actionName == "create_amob_fixture") {
            ok = CreateAmobFixture(act, currentProjectDir, resultData, errMsg);
        } else if (actionName == "validate_project") {
            ok = ValidateProjectHeadless(act, currentProjectDir, resultData, errMsg);
        } else if (actionName == "step_frames") {
            if (requireUi()) {
                int count = 1;
                if (const auto* c = act.find("count"); c && c->isNumber()) {
                    count = std::max(1, static_cast<int>(c->integerValue(1)));
                }
                float dt = 0.016f;
                if (const auto* d = act.find("dt"); d && d->isNumber()) {
                    dt = static_cast<float>(d->numberValue(0.016));
                }
                for (int f = 0; f < count; ++f) {
                    session->StepFrame(dt);
                }
                Json::Object dObj;
                dObj["count"] = Json(static_cast<std::int64_t>(count));
                dObj["dt"] = Json(static_cast<double>(dt));
                resultData = Json(std::move(dObj));
            }
        } else if (actionName == "open_project") {
            if (requireUi()) {
                const auto* p = act.find("path");
                if (!p || !p->isString() || p->stringValue().empty()) {
                    ok = false;
                    errMsg = "open_project requires 'path'";
                } else {
                    std::filesystem::path target(p->stringValue());
                    if (target.is_relative() && !currentProjectDir.empty()) {
                        target = currentProjectDir / target;
                    }
                    ok = session->OpenProject(target, &errMsg);
                    if (ok) {
                        currentProjectDir = target;
                        if (opts.enableRuntimeHost && !session->HasExternalRuntimeConnected()) {
                            std::string rtErr;
                            if (!EnsureExternalRuntimeConnected(*session, opts, &rtErr)) {
                                ok = false;
                                errMsg = "ConnectExternalRuntimeHost failed: " + rtErr;
                            }
                        }
                        session->StepFrame(0.016f);
                    }
                }
            }
        } else if (actionName == "open_asset") {
            if (requireUi()) {
                const auto* p = act.find("path");
                if (!p || !p->isString() || p->stringValue().empty()) {
                    ok = false;
                    errMsg = "open_asset requires 'path'";
                } else {
                    aero_studio::EditorCommandPayload payload{};
                    payload.assetPath = p->stringValue();
                    ok = session->ExecuteCommand("open_asset", payload);
                    session->StepFrame(0.016f);
                    if (!ok) {
                        errMsg = "open_asset failed for: " + payload.assetPath;
                    }
                }
            }
        } else if (actionName == "execute_command") {
            if (requireUi()) {
                const auto* c = act.find("command");
                if (!c || !c->isString() || c->stringValue().empty()) {
                    ok = false;
                    errMsg = "execute_command requires 'command'";
                } else {
                    aero_studio::EditorCommandPayload payload{};
                    if (const auto* pl = act.find("payload"); pl && pl->isObject()) {
                        (void)aero_studio::EditorCommandPayload::FromJson(*pl, payload);
                    }
                    if (const auto* ap = act.find("asset_path"); ap && ap->isString()) {
                        payload.assetPath = ap->stringValue();
                    }
                    if (const auto* eid = act.find("entity_id"); eid && eid->isNumber()) {
                        payload.entityId = static_cast<std::uint64_t>(eid->integerValue(0));
                    } else if (const auto* ename = act.find("entity_name"); ename && ename->isString() && !ename->stringValue().empty()) {
                        payload.entityId = ResolveEntityIdByName(*session, ename->stringValue());
                    }
                    if (const auto* txt = act.find("text"); txt && txt->isString()) {
                        payload.textPayload = txt->stringValue();
                    }
                    if (const auto* bv = act.find("bool_val"); bv && bv->isBool()) {
                        payload.boolVal = bv->boolValue(false);
                    }
                    if (const auto* fv = act.find("float_val"); fv && fv->isNumber()) {
                        payload.floatVal = static_cast<float>(fv->numberValue(0.0));
                    }
                    ok = session->ExecuteCommand(c->stringValue(), payload);
                    session->StepFrame(0.016f);
                    if (!ok) {
                        errMsg = "execute_command returned false: " + c->stringValue();
                    }
                }
            }
        } else if (actionName == "set_language") {
            if (requireUi()) {
                const auto* l = act.find("lang");
                if (!l || !l->isString() || l->stringValue().empty()) {
                    ok = false;
                    errMsg = "set_language requires 'lang'";
                } else {
                    ok = session->SetLanguage(l->stringValue());
                    session->StepFrame(0.016f);
                    if (!ok) {
                        errMsg = "SetLanguage returned false: " + l->stringValue();
                    }
                }
            }
        } else if (actionName == "set_theme") {
            if (requireUi()) {
                const auto* t = act.find("theme");
                if (!t || !t->isString() || t->stringValue().empty()) {
                    ok = false;
                    errMsg = "set_theme requires 'theme'";
                } else {
                    bool save = false;
                    if (const auto* sv = act.find("save"); sv && sv->isBool()) {
                        save = sv->boolValue(false);
                    }
                    ok = session->SetTheme(t->stringValue(), save);
                    session->StepFrame(0.016f);
                    if (!ok) {
                        errMsg = "SetTheme returned false: " + t->stringValue();
                    }
                }
            }
        } else if (actionName == "apply_layout_preset") {
            if (requireUi()) {
                const auto* pr = act.find("preset");
                if (!pr || !pr->isString() || pr->stringValue().empty()) {
                    ok = false;
                    errMsg = "apply_layout_preset requires 'preset'";
                } else {
                    ok = session->ApplyLayoutPreset(pr->stringValue());
                    session->StepFrame(0.016f);
                    if (!ok) {
                        errMsg = "ApplyLayoutPreset returned false: " + pr->stringValue();
                    }
                }
            }
        } else if (actionName == "save_layout") {
            if (requireUi()) {
                std::filesystem::path lp;
                if (const auto* p = act.find("path"); p && p->isString() && !p->stringValue().empty()) {
                    lp = p->stringValue();
                    if (lp.is_relative() && !currentProjectDir.empty()) lp = currentProjectDir / lp;
                }
                ok = session->SaveDockLayout(lp);
                if (!ok) errMsg = "SaveDockLayout failed";
            }
        } else if (actionName == "restore_layout") {
            if (requireUi()) {
                std::filesystem::path lp;
                if (const auto* p = act.find("path"); p && p->isString() && !p->stringValue().empty()) {
                    lp = p->stringValue();
                    if (lp.is_relative() && !currentProjectDir.empty()) lp = currentProjectDir / lp;
                }
                ok = session->RestoreDockLayout(lp);
                session->StepFrame(0.016f);
                if (!ok) errMsg = "RestoreDockLayout failed";
            }
        } else if (actionName == "save_all") {
            if (requireUi()) {
                ok = session->ExecuteCommand("save_all");
                if (!ok) errMsg = "save_all command returned false";
            }
        } else if (actionName == "save_hotreload") {
            if (requireUi()) {
                if (const auto* code = act.find("code"); code && code->isString()) {
                    aero_studio::ScriptReloadStats stats{};
                    ok = session->SaveAndHotReloadActiveScript(code->stringValue(), &stats);
                    Json::Object sObj;
                    sObj["succeeded"] = Json(stats.succeeded);
                    sObj["updated_instances"] = Json(static_cast<std::int64_t>(stats.updatedInstances));
                    resultData = Json(std::move(sObj));
                } else {
                    ok = session->ExecuteCommand("save_hotreload");
                }
                session->StepFrame(0.016f);
                if (!ok) errMsg = "save_hotreload failed";
            }
        } else if (actionName == "select_entity" || actionName == "select_entity_by_name") {
            if (requireUi()) {
                std::uint64_t targetId = 0u;
                if (const auto* eid = act.find("entity_id"); eid && eid->isNumber()) {
                    targetId = static_cast<std::uint64_t>(eid->integerValue(0));
                } else if (const auto* nm = act.find("name"); nm && nm->isString() && !nm->stringValue().empty()) {
                    targetId = ResolveEntityIdByName(*session, nm->stringValue());
                    if (targetId == 0u) {
                        ok = false;
                        errMsg = "Entity not found by name: " + nm->stringValue();
                    }
                } else {
                    ok = false;
                    errMsg = actionName + " requires 'entity_id' or 'name'";
                }
                if (ok) {
                    session->SelectEntity(targetId);
                    session->StepFrame(0.016f);
                    Json::Object selObj;
                    selObj["entity_id"] = Json(static_cast<std::int64_t>(targetId));
                    resultData = Json(std::move(selObj));
                }
            }
        } else if (actionName == "set_selected_entities") {
            if (requireUi()) {
                const auto* idsNode = act.find("entity_ids");
                if (!idsNode || !idsNode->isArray()) {
                    ok = false;
                    errMsg = "set_selected_entities requires 'entity_ids' array";
                } else {
                    std::vector<std::uint64_t> ids;
                    for (const auto& item : idsNode->arrayValue()) {
                        ids.push_back(static_cast<std::uint64_t>(item.integerValue(0)));
                    }
                    session->SetSelectedEntities(std::move(ids));
                    session->StepFrame(0.016f);
                }
            }
        } else if (actionName == "inject_click") {
            if (requireUi()) {
                const float x = static_cast<float>(act.find("x") ? act.find("x")->numberValue(0.0) : 0.0);
                const float y = static_cast<float>(act.find("y") ? act.find("y")->numberValue(0.0) : 0.0);
                const auto btn = act.find("button") ? ParsePointerButton(act.find("button")->stringValue()) : aero::PointerButton::Left;
                session->AppHost().InjectClick(x, y, btn, ParseModifiers(act));
                session->StepFrame(0.016f);
            }
        } else if (actionName == "inject_pointer_button") {
            if (requireUi()) {
                const float x = static_cast<float>(act.find("x") ? act.find("x")->numberValue(0.0) : 0.0);
                const float y = static_cast<float>(act.find("y") ? act.find("y")->numberValue(0.0) : 0.0);
                const auto btn = act.find("button") ? ParsePointerButton(act.find("button")->stringValue()) : aero::PointerButton::Left;
                const bool down = act.find("down") ? act.find("down")->boolValue(true) : true;
                session->AppHost().InjectPointerButton(x, y, btn, down, ParseModifiers(act));
                session->StepFrame(0.016f);
            }
        } else if (actionName == "inject_pointer_move") {
            if (requireUi()) {
                const float x = static_cast<float>(act.find("x") ? act.find("x")->numberValue(0.0) : 0.0);
                const float y = static_cast<float>(act.find("y") ? act.find("y")->numberValue(0.0) : 0.0);
                session->AppHost().InjectPointerMove(x, y, ParseModifiers(act));
                session->StepFrame(0.016f);
            }
        } else if (actionName == "inject_wheel") {
            if (requireUi()) {
                const float x = static_cast<float>(act.find("x") ? act.find("x")->numberValue(0.0) : 0.0);
                const float y = static_cast<float>(act.find("y") ? act.find("y")->numberValue(0.0) : 0.0);
                const float dx = static_cast<float>(act.find("delta_x") ? act.find("delta_x")->numberValue(0.0) : 0.0);
                const float dy = static_cast<float>(act.find("delta_y") ? act.find("delta_y")->numberValue(0.0) : 0.0);
                session->AppHost().InjectMouseWheel(x, y, dx, dy, ParseModifiers(act));
                session->StepFrame(0.016f);
            }
        } else if (actionName == "inject_key") {
            if (requireUi()) {
                if (const auto* txt = act.find("text"); txt && txt->isString() && !txt->stringValue().empty()) {
                    session->AppHost().InjectTextInput(txt->stringValue());
                }
                if (const auto* k = act.find("key"); k && k->isString() && !k->stringValue().empty()) {
                    const auto kc = ParseKeyCode(k->stringValue());
                    if (kc == aero::KeyCode::None) {
                        ok = false;
                        errMsg = "Unknown key name: " + k->stringValue();
                    } else {
                        const auto mods = ParseModifiers(act);
                        if (const auto* downNode = act.find("down"); downNode && downNode->isBool()) {
                            session->AppHost().InjectKey(kc, downNode->boolValue(true), mods);
                        } else {
                            session->AppHost().InjectKey(kc, true, mods);
                            session->AppHost().InjectKey(kc, false, mods);
                        }
                    }
                }
                session->StepFrame(0.016f);
            }
        } else if (actionName == "inject_resize") {
            if (requireUi()) {
                const auto w = static_cast<std::uint32_t>(act.find("width") ? act.find("width")->integerValue(1440) : 1440);
                const auto h = static_cast<std::uint32_t>(act.find("height") ? act.find("height")->integerValue(860) : 860);
                session->AppHost().InjectResize(w, h);
                session->StepFrame(0.016f);
            }
        } else if (actionName == "wait_ms") {
            const int ms = static_cast<int>(act.find("ms") ? act.find("ms")->integerValue(10) : 10);
            if (ms > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(ms));
            }
        } else if (actionName == "read_member") {
            if (requireUi()) {
                const auto* mem = act.find("member");
                if (!mem || !mem->isString() || mem->stringValue().empty()) {
                    ok = false;
                    errMsg = "read_member requires 'member'";
                } else {
                    const auto rootObj = session->AppHost().RootScriptObject();
                    std::string dotPath = mem->stringValue();
                    if (const auto* tgt = act.find("target"); tgt && tgt->isString() && !tgt->stringValue().empty()) {
                        dotPath = tgt->stringValue() + "." + dotPath;
                    }
                    aero::UnifiedValue val{};
                    if (rootObj.valid() && session->AppHost().ReadScriptMember(rootObj, dotPath, val)) {
                        resultData = UnifiedValueToJson(session->AppHost(), val);
                    } else {
                        resultData = Json(nullptr);
                    }
                }
            }
        } else if (actionName == "query_ui_layout") {
            if (requireUi()) {
                resultData = BuildQueryUiLayout(*session);
                queries["ui_layout"] = resultData;
            }
        } else if (actionName == "query_document_tabs") {
            if (requireUi()) {
                resultData = BuildQueryDocumentTabs(*session);
                queries["document_tabs"] = resultData;
            }
        } else if (actionName == "query_breadcrumbs") {
            if (requireUi()) {
                resultData = BuildQueryBreadcrumbs(*session);
                queries["breadcrumbs"] = resultData;
            }
        } else if (actionName == "query_capabilities") {
            if (requireUi()) {
                resultData = BuildQueryCapabilities(*session, currentProjectDir);
                queries["capabilities"] = resultData;
            }
        } else if (actionName == "query_diagnostics") {
            if (requireUi()) {
                resultData = BuildQueryDiagnostics(*session);
                queries["diagnostics"] = resultData;
            }
        } else if (actionName == "query_motion_state") {
            if (requireUi()) {
                resultData = BuildQueryMotionState(*session);
                queries["motion_state"] = resultData;
            }
        } else if (actionName == "query_play_state") {
            if (requireUi()) {
                resultData = BuildQueryPlayState(*session);
                queries["play_state"] = resultData;
            }
        } else if (actionName == "query_scene_entities") {
            if (requireUi()) {
                resultData = BuildQuerySceneEntities(*session);
                queries["scene_entities"] = resultData;
            }
        } else if (actionName == "query_asset_inspector") {
            if (requireUi()) {
                resultData = BuildQueryAssetInspector(*session);
                queries["asset_inspector"] = resultData;
            }
        } else if (actionName == "query_authoring_state") {
            if (requireUi()) {
                resultData = BuildQueryAuthoringState(*session);
                queries["authoring_state"] = resultData;
            }
        } else if (actionName == "query_runtime_host") {
            if (requireUi()) {
                resultData = BuildQueryRuntimeHost(*session);
                queries["runtime_host"] = resultData;
            }
        } else if (actionName == "capture_bmp") {
            if (requireUi()) {
                const std::uint32_t w = static_cast<std::uint32_t>(
                    act.find("width") ? act.find("width")->integerValue(opts.width) : opts.width);
                const std::uint32_t h = static_cast<std::uint32_t>(
                    act.find("height") ? act.find("height")->integerValue(opts.height) : opts.height);
                std::filesystem::path bmpPath("capture.bmp");
                if (const auto* op = act.find("out_path"); op && op->isString() && !op->stringValue().empty()) {
                    bmpPath = op->stringValue();
                } else if (const auto* p = act.find("path"); p && p->isString() && !p->stringValue().empty()) {
                    bmpPath = p->stringValue();
                }
                if (bmpPath.is_relative()) {
                    bmpPath = currentProjectDir.empty() ? (std::filesystem::current_path() / bmpPath) : (currentProjectDir / bmpPath);
                }

                std::vector<std::uint8_t> rgba;
                if (!session->AppHost().RenderHeadlessRgba(w, h, rgba)) {
                    ok = false;
                    errMsg = "RenderHeadlessRgba failed";
                } else if (!WriteRgbaToBmpFile(bmpPath, w, h, rgba)) {
                    ok = false;
                    errMsg = "WriteRgbaToBmpFile failed: " + bmpPath.string();
                } else {
                    const std::size_t pxCount = static_cast<std::size_t>(w) * h;
                    std::size_t nonBlack = 0u;
                    double lumaSum = 0.0;
                    std::set<std::uint32_t> sampledColors;
                    for (std::size_t pIdx = 0u; pIdx < pxCount; ++pIdx) {
                        const std::uint8_t r = rgba[pIdx * 4u + 0u];
                        const std::uint8_t g = rgba[pIdx * 4u + 1u];
                        const std::uint8_t b = rgba[pIdx * 4u + 2u];
                        if (r > 2u || g > 2u || b > 2u) {
                            ++nonBlack;
                        }
                        lumaSum += (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0;
                        if ((pIdx % 31u) == 0u && sampledColors.size() < 256u) {
                            sampledColors.insert(
                                (static_cast<std::uint32_t>(r) << 16u) |
                                (static_cast<std::uint32_t>(g) << 8u) |
                                static_cast<std::uint32_t>(b));
                        }
                    }
                    Json::Object bmpObj;
                    bmpObj["path"] = Json(bmpPath.generic_u8string());
                    bmpObj["width"] = Json(static_cast<std::int64_t>(w));
                    bmpObj["height"] = Json(static_cast<std::int64_t>(h));
                    bmpObj["byte_size"] = Json(static_cast<std::int64_t>(54u + pxCount * 4u));
                    bmpObj["non_black_pixels"] = Json(static_cast<std::int64_t>(nonBlack));
                    bmpObj["non_zero_luma_ratio"] = Json(pxCount > 0u ? (static_cast<double>(nonBlack) / static_cast<double>(pxCount)) : 0.0);
                    bmpObj["mean_luma"] = Json(pxCount > 0u ? (lumaSum / static_cast<double>(pxCount)) : 0.0);
                    bmpObj["unique_color_sample_count"] = Json(static_cast<std::int64_t>(sampledColors.size()));
                    resultData = Json(std::move(bmpObj));
                }
            }
        } else {
            ok = false;
            errMsg = "Unknown action: " + actionName;
        }

        rec["ok"] = Json(ok);
        if (!errMsg.empty()) {
            rec["error"] = Json(errMsg);
        }
        if (!resultData.isNull()) {
            rec["result"] = resultData;
            if (const auto* saveAs = act.find("save_as"); saveAs && saveAs->isString() && !saveAs->stringValue().empty()) {
                variables[saveAs->stringValue()] = resultData;
            }
        }

        if (!ok) {
            allOk = false;
        }
        actionResults.emplace_back(std::move(rec));
        if (!ok) {
            break;
        }
    }

    Json::Object rootOut;
    rootOut["ok"] = Json(allOk);
    rootOut["project_dir"] = Json(currentProjectDir.generic_u8string());
    rootOut["actions"] = Json(std::move(actionResults));
    rootOut["variables"] = Json(std::move(variables));
    rootOut["queries"] = Json(std::move(queries));

    if (session) {
        Json::Object stateObj;
        stateObj["language"] = Json(session->ActiveLanguageCode());
        stateObj["theme"] = Json(session->ActiveThemeId());
        stateObj["selected_entity_id"] = Json(static_cast<std::int64_t>(session->SelectedEntityId()));
        stateObj["entity_count"] = Json(static_cast<std::int64_t>(session->SchemaDoc().NodeCount()));
        stateObj["ui_layout"] = BuildQueryUiLayout(*session);
        stateObj["document_tabs"] = BuildQueryDocumentTabs(*session);
        stateObj["breadcrumbs"] = BuildQueryBreadcrumbs(*session);
        stateObj["capabilities"] = BuildQueryCapabilities(*session, currentProjectDir);
        stateObj["diagnostics"] = BuildQueryDiagnostics(*session);
        stateObj["motion_state"] = BuildQueryMotionState(*session);
        stateObj["play_state"] = BuildQueryPlayState(*session);
        rootOut["state"] = Json(std::move(stateObj));
    }

    if (!WriteFileUtf8(opts.outPath, Json(std::move(rootOut)).dump() + "\n")) {
        std::fprintf(stderr, "[unified_e2e_driver] Failed to write output JSON: %s\n", opts.outPath.string().c_str());
        return 1;
    }

    if (session) {
        std::printf(
            "[unified_e2e_driver] %s lang=%s theme=%s entities=%zu\n",
            allOk ? "OK" : "FAIL",
            session->ActiveLanguageCode().c_str(),
            session->ActiveThemeId().c_str(),
            session->SchemaDoc().NodeCount());
        if (session->HasExternalRuntimeConnected()) {
            session->DisconnectExternalRuntimeHost();
        }
    } else {
        std::printf("[unified_e2e_driver] %s (no-ui)\n", allOk ? "OK" : "FAIL");
    }

    return allOk ? 0 : 1;
}
