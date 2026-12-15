#include "aero_studio/plugins/EditorPluginRegistry.hpp"

#include "realscript/diagnostics/Diagnostic.h"
#include "realscript/syntax/Syntax.h"
#include "realscript/text/Text.h"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace aero_studio {

struct PluginHostContext {
    std::string pluginId;
    PluginManifest manifest;
    std::filesystem::path projectRoot;
    const PluginHostCallbacks* callbacks = nullptr;
    StudioGizmoDrawList* gizmoDrawList = nullptr;
    StudioColor gizmoColor{1.0f, 0.9f, 0.2f, 1.0f};
    bool readOnlyRenderPass = false;
    bool sandboxViolation = false;
    bool permissionDenied = false;
    std::string sandboxError;
    std::unordered_map<std::string, realscript::tooling::Json> inMemoryPrefs;

    [[nodiscard]] bool HasPermission(std::string_view perm) const noexcept {
        return manifest.permissions.find(std::string(perm)) != manifest.permissions.end();
    }

    void FlagPermissionDenied(std::string_view perm, std::string_view apiName) {
        permissionDenied = true;
        sandboxError = "Plugin '" + pluginId + "' lacks required permission '" +
                       std::string(perm) + "' for " + std::string(apiName);
        if (callbacks && callbacks->logMessage) {
            callbacks->logMessage(pluginId, sandboxError, true);
        }
    }

    void FlagSandboxViolation(std::string_view reason) {
        sandboxViolation = true;
        sandboxError = std::string(reason);
        if (callbacks && callbacks->logMessage) {
            callbacks->logMessage(pluginId, sandboxError, true);
        }
    }
};

namespace {

thread_local std::vector<std::string>* gActivePluginLogSink = nullptr;
thread_local PluginHostContext* gActivePluginHostCtx = nullptr;

struct ScopedPluginLogSink {
    std::vector<std::string>* prev = nullptr;
    explicit ScopedPluginLogSink(std::vector<std::string>* sink) noexcept : prev(gActivePluginLogSink) {
        gActivePluginLogSink = sink;
    }
    ~ScopedPluginLogSink() noexcept {
        gActivePluginLogSink = prev;
    }
};

struct ScopedPluginHostCtx {
    PluginHostContext* prev = nullptr;
    explicit ScopedPluginHostCtx(PluginHostContext* ctx) noexcept : prev(gActivePluginHostCtx) {
        gActivePluginHostCtx = ctx;
    }
    ~ScopedPluginHostCtx() noexcept {
        gActivePluginHostCtx = prev;
    }
};

[[nodiscard]] std::string ToLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

[[nodiscard]] std::string TrimAscii(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1u);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1u);
    return std::string(sv);
}

[[nodiscard]] std::string ReadUtf8File(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool WriteUtf8File(const std::filesystem::path& p, std::string_view text) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return out.good();
}

[[nodiscard]] std::string SanitizePluginIdForFilename(std::string_view id) {
    std::string out;
    out.reserve(id.size());
    for (const char ch : id) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u) || ch == '.' || ch == '_' || ch == '-') {
            out.push_back(ch);
        } else {
            out.push_back('_');
        }
    }
    return out.empty() ? std::string("plugin") : out;
}

[[nodiscard]] std::filesystem::path PrefsFileForContext(const PluginHostContext& ctx) {
    if (ctx.projectRoot.empty()) return {};
    return ctx.projectRoot / ".aerocache" / "plugin_prefs" /
           (SanitizePluginIdForFilename(ctx.pluginId) + ".json");
}

void LoadPrefsMap(const PluginHostContext& ctx, realscript::tooling::Json::Object& outObj) {
    outObj.clear();
    const std::filesystem::path file = PrefsFileForContext(ctx);
    if (!file.empty()) {
        const std::string text = ReadUtf8File(file);
        if (!text.empty()) {
            std::string err;
            if (const auto parsed = realscript::tooling::Json::parse(text, err);
                parsed && parsed->isObject()) {
                outObj = parsed->objectValue();
                return;
            }
        }
    }
    for (const auto& [k, v] : ctx.inMemoryPrefs) {
        outObj[k] = v;
    }
}

bool SavePrefsMap(PluginHostContext& ctx, const realscript::tooling::Json::Object& obj) {
    ctx.inMemoryPrefs.clear();
    for (const auto& [k, v] : obj) {
        ctx.inMemoryPrefs[k] = v;
    }
    const std::filesystem::path file = PrefsFileForContext(ctx);
    if (file.empty()) {
        return true;
    }
    return WriteUtf8File(file, realscript::tooling::Json(obj).dump());
}

[[nodiscard]] std::string StripAttributeTail(std::string_view rawName) {
    std::string_view s = rawName;
    if (const std::size_t sep = s.rfind("::"); sep != std::string_view::npos) {
        s = s.substr(sep + 2u);
    }
    if (const std::size_t dot = s.rfind('.'); dot != std::string_view::npos) {
        s = s.substr(dot + 1u);
    }
    constexpr std::string_view kSuffix = "Attribute";
    if (s.size() > kSuffix.size() &&
        s.compare(s.size() - kSuffix.size(), kSuffix.size(), kSuffix) == 0) {
        s = s.substr(0, s.size() - kSuffix.size());
    }
    return std::string(s);
}

[[nodiscard]] std::string ExtractAttrString(
    const realscript::game::ScriptAttribute& attr,
    std::initializer_list<const char*> preferredKeys,
    bool fallbackFirstString = true) {
    for (const char* key : preferredKeys) {
        const auto it = attr.arguments.find(key);
        if (it != attr.arguments.end()) {
            if (const auto* sp = std::get_if<std::string>(&it->second)) {
                return *sp;
            }
        }
    }
    if (fallbackFirstString) {
        for (const auto& [_, val] : attr.arguments) {
            if (const auto* sp = std::get_if<std::string>(&val)) {
                return *sp;
            }
        }
    }
    return {};
}

[[nodiscard]] std::int64_t ExtractAttrInt(
    const realscript::game::ScriptAttribute& attr,
    const char* key,
    std::int64_t defVal = 0) {
    const auto it = attr.arguments.find(key);
    if (it == attr.arguments.end()) return defVal;
    if (const auto* iv = std::get_if<std::int64_t>(&it->second)) return *iv;
    if (const auto* i32 = std::get_if<std::int32_t>(&it->second)) return static_cast<std::int64_t>(*i32);
    return defVal;
}

[[nodiscard]] std::string FormatPluginValue(
    const realscript::runtime::Value& val,
    const realscript::runtime::ManagedHeap* heap) {
    if (std::holds_alternative<std::monostate>(val)) return {};
    bool b = false;
    if (val.tryGetBool(b)) return b ? "true" : "false";
    std::int64_t i64 = 0;
    if (val.tryGetInt64(i64)) return std::to_string(i64);
    double d = 0.0;
    if (val.tryGetDouble(d)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.6g", d);
        return std::string(buf);
    }
    if (const auto* sp = std::get_if<std::string>(&val)) return *sp;
    if (const auto* sv = std::get_if<realscript::runtime::StringValue>(&val)) return sv->str();
    if (const auto* ref = std::get_if<realscript::runtime::ObjectRef>(&val)) {
        if (ref->valid() && ref->kind == realscript::runtime::ObjectKind::String && heap) {
            if (const auto view = heap->stringView(*ref)) {
                return std::string(*view);
            }
        }
    }
    return {};
}

[[nodiscard]] std::string NormalizePathCompareKey(const std::filesystem::path& p) {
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
}

[[nodiscard]] std::string NormalizeContextTarget(std::string_view raw) {
    const std::string low = ToLowerAscii(TrimAscii(raw));
    if (low == "outliner" || low == "hierarchy") return "Outliner";
    if (low == "contentdrawer" || low == "content" || low == "assets" || low == "asset") return "ContentDrawer";
    if (low == "viewport" || low == "scene") return "Viewport";
    if (low == "inspector") return "Inspector";
    if (low == "all" || low == "*") return "All";
    return TrimAscii(raw).empty() ? std::string("Viewport") : TrimAscii(raw);
}

[[nodiscard]] std::optional<PluginLifecycleEvent> MatchLifecycleMethod(
    std::string_view methodName,
    std::size_t& outArity) {
    if (methodName == "OnPluginLoad") { outArity = 0u; return PluginLifecycleEvent::OnPluginLoad; }
    if (methodName == "OnPluginUnload") { outArity = 0u; return PluginLifecycleEvent::OnPluginUnload; }
    if (methodName == "OnSelectionChanged") { outArity = 0u; return PluginLifecycleEvent::OnSelectionChanged; }
    if (methodName == "OnSceneSaved") { outArity = 0u; return PluginLifecycleEvent::OnSceneSaved; }
    if (methodName == "OnBeforePlay" || methodName == "BeforePlay") { outArity = 0u; return PluginLifecycleEvent::OnBeforePlay; }
    if (methodName == "OnAfterPlay" || methodName == "AfterPlay") { outArity = 0u; return PluginLifecycleEvent::OnAfterPlay; }
    if (methodName == "OnAfterHotReload" || methodName == "AfterHotReload") { outArity = 0u; return PluginLifecycleEvent::OnAfterHotReload; }
    if (methodName == "OnAssetImported") { outArity = 1u; return PluginLifecycleEvent::OnAssetImported; }
    return std::nullopt;
}

[[nodiscard]] bool IsForbiddenImportModule(std::string_view modName) {
    static constexpr std::string_view kForbiddenPrefixes[] = {
        "System.Diagnostics",
        "System.IO",
        "System.Net",
        "System.Reflection",
        "System.Runtime",
        "RealScript.Process",
        "RealScript.IO",
        "RealScript.OS",
        "Aero.Native",
        "Aero.UI",
        "OS",
        "Process",
        "NativeProcess",
        "Subprocess",
        "Win32",
        "Kernel32",
    };
    for (const auto prefix : kForbiddenPrefixes) {
        if (modName == prefix ||
            (modName.size() > prefix.size() &&
             modName.compare(0, prefix.size(), prefix) == 0 &&
             modName[prefix.size()] == '.')) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool IsForbiddenIdentifierToken(std::string_view tok) {
    static constexpr std::string_view kForbiddenIds[] = {
        "Process",
        "ShellExecute",
        "ShellExecuteA",
        "ShellExecuteW",
        "CreateProcess",
        "CreateProcessA",
        "CreateProcessW",
        "WinExec",
        "popen",
        "_popen",
        "system",
        "LoadLibrary",
        "LoadLibraryA",
        "LoadLibraryW",
        "dlopen",
        "GetProcAddress",
        "extern",
    };
    for (const auto id : kForbiddenIds) {
        if (tok == id) return true;
    }
    return false;
}

[[nodiscard]] bool IsSafeWhitelistedEditorCommand(std::string_view cmd) {
    if (cmd.empty()) return false;
    if (cmd.rfind("plugin_", 0) == 0 || cmd == "export_aot" || cmd == "export_mod") {
        return false;
    }
    if (cmd.rfind("focus_pane_", 0) == 0 || cmd.rfind("focus_pane:", 0) == 0 ||
        cmd.rfind("shading_", 0) == 0 || cmd.rfind("layout_preset_", 0) == 0 ||
        cmd.rfind("theme_", 0) == 0) {
        return true;
    }
    static constexpr std::string_view kAllowed[] = {
        "save_scene",
        "focus_selected",
        "frame_all",
        "undo",
        "redo",
        "toggle_grid",
        "toggle_2d_3d",
        "gizmo_move",
        "gizmo_rotate",
        "gizmo_scale",
        "gizmo_toggle_snap",
        "refresh_assets",
        "validate_project",
        "autosave_now",
    };
    for (const auto a : kAllowed) {
        if (cmd == a) return true;
    }
    return false;
}

// ============================================================================
// Aero.Editor.* Static Class Bindings (thread_local PluginHostContext*)
// ============================================================================
struct SdkSelectionTag {};
struct SdkSceneTag {};
struct SdkEntityTag {};
struct SdkComponentTag {};
struct SdkAssetsTag {};
struct SdkViewportTag {};
struct SdkGizmosTag {};
struct SdkEditorAppTag {};
struct SdkPrefsTag {};

void PluginLogImpl(std::string msg) {
    if (gActivePluginLogSink) {
        gActivePluginLogSink->push_back(msg);
    }
    if (gActivePluginHostCtx && gActivePluginHostCtx->callbacks &&
        gActivePluginHostCtx->callbacks->logMessage) {
        gActivePluginHostCtx->callbacks->logMessage(gActivePluginHostCtx->pluginId, msg, false);
    }
}

bool EnsureHostAndPermission(std::string_view perm, std::string_view apiName, bool isMutation = false) {
    auto* ctx = gActivePluginHostCtx;
    if (!ctx) return false;
    if (!perm.empty() && !ctx->HasPermission(perm)) {
        ctx->FlagPermissionDenied(perm, apiName);
        return false;
    }
    if (isMutation && ctx->readOnlyRenderPass) {
        ctx->FlagSandboxViolation("Scene mutation forbidden inside read-only OnSceneGui render pass");
        return false;
    }
    return true;
}

// --- Selection ---
std::vector<std::int32_t> SdkSelection_GetSelectedIds() {
    std::vector<std::int32_t> out;
    if (!EnsureHostAndPermission("scene.read", "Selection.GetSelectedIds")) return out;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getSelectedEntityIds) return out;
    for (const auto id : gActivePluginHostCtx->callbacks->getSelectedEntityIds()) {
        out.push_back(static_cast<std::int32_t>(id));
    }
    return out;
}

std::int32_t SdkSelection_GetPrimarySelected() {
    if (!EnsureHostAndPermission("scene.read", "Selection.GetPrimarySelected")) return 0;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getPrimarySelectedEntityId) return 0;
    return static_cast<std::int32_t>(gActivePluginHostCtx->callbacks->getPrimarySelectedEntityId());
}

std::int32_t SdkSelection_Count() {
    if (!EnsureHostAndPermission("scene.read", "Selection.Count")) return 0;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getSelectedEntityIds) return 0;
    return static_cast<std::int32_t>(gActivePluginHostCtx->callbacks->getSelectedEntityIds().size());
}

void SdkSelection_Select(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.write", "Selection.Select", true)) return;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setSelectedEntities) return;
    if (entityId <= 0) {
        gActivePluginHostCtx->callbacks->setSelectedEntities({});
    } else {
        gActivePluginHostCtx->callbacks->setSelectedEntities({static_cast<std::uint64_t>(entityId)});
    }
}

void SdkSelection_SetSelectedOne(std::int32_t entityId) {
    SdkSelection_Select(entityId);
}

void SdkSelection_SetSelectedMany(const std::vector<std::int32_t>& ids) {
    if (!EnsureHostAndPermission("scene.write", "Selection.SetSelected", true)) return;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setSelectedEntities) return;
    std::vector<std::uint64_t> uIds;
    uIds.reserve(ids.size());
    for (const auto id : ids) {
        if (id > 0) uIds.push_back(static_cast<std::uint64_t>(id));
    }
    gActivePluginHostCtx->callbacks->setSelectedEntities(uIds);
}

void SdkSelection_Clear() {
    if (!EnsureHostAndPermission("scene.write", "Selection.Clear", true)) return;
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->setSelectedEntities) {
        gActivePluginHostCtx->callbacks->setSelectedEntities({});
    }
}

// --- Scene ---
std::string SdkScene_GetName() {
    if (!EnsureHostAndPermission("scene.read", "Scene.GetName")) return {};
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getSceneName) return {};
    return gActivePluginHostCtx->callbacks->getSceneName();
}

std::string SdkScene_GetPath() {
    if (!EnsureHostAndPermission("scene.read", "Scene.GetPath")) return {};
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getScenePath) return {};
    return gActivePluginHostCtx->callbacks->getScenePath();
}

std::vector<std::int32_t> SdkScene_GetAllEntityIds() {
    std::vector<std::int32_t> out;
    if (!EnsureHostAndPermission("scene.read", "Scene.GetAllEntityIds")) return out;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getAllEntityIds) return out;
    for (const auto id : gActivePluginHostCtx->callbacks->getAllEntityIds()) {
        out.push_back(static_cast<std::int32_t>(id));
    }
    return out;
}

std::int32_t SdkScene_FindEntityByName(std::string name) {
    if (!EnsureHostAndPermission("scene.read", "Scene.FindEntityByName")) return 0;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->findEntityByName) return 0;
    return static_cast<std::int32_t>(gActivePluginHostCtx->callbacks->findEntityByName(name));
}

std::int32_t SdkScene_CreateEntity1(std::string name) {
    if (!EnsureHostAndPermission("scene.write", "Scene.CreateEntity", true)) return 0;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->createEntity) return 0;
    return static_cast<std::int32_t>(gActivePluginHostCtx->callbacks->createEntity(name, 0u));
}

std::int32_t SdkScene_CreateEntity2(std::string name, std::int32_t parentId) {
    if (!EnsureHostAndPermission("scene.write", "Scene.CreateEntity", true)) return 0;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->createEntity) return 0;
    const std::uint64_t pid = parentId > 0 ? static_cast<std::uint64_t>(parentId) : 0u;
    return static_cast<std::int32_t>(gActivePluginHostCtx->callbacks->createEntity(name, pid));
}

bool SdkScene_DeleteEntity(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.write", "Scene.DeleteEntity", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->deleteEntity) return false;
    return gActivePluginHostCtx->callbacks->deleteEntity(static_cast<std::uint64_t>(entityId));
}

bool SdkScene_Save() {
    if (!EnsureHostAndPermission("scene.write", "Scene.Save", true)) return false;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->saveScene) return false;
    return gActivePluginHostCtx->callbacks->saveScene();
}

bool SdkScene_IsDirty() {
    if (!EnsureHostAndPermission("scene.read", "Scene.IsDirty")) return false;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->isSceneDirty) return false;
    return gActivePluginHostCtx->callbacks->isSceneDirty();
}

// --- Entity ---
bool SdkEntity_Exists(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.read", "Entity.Exists")) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->entityExists) return false;
    return gActivePluginHostCtx->callbacks->entityExists(static_cast<std::uint64_t>(entityId));
}

std::string SdkEntity_GetName(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.read", "Entity.GetName")) return {};
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getEntityName) return {};
    return gActivePluginHostCtx->callbacks->getEntityName(static_cast<std::uint64_t>(entityId));
}

bool SdkEntity_SetName(std::int32_t entityId, std::string name) {
    if (!EnsureHostAndPermission("scene.write", "Entity.SetName", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setEntityName) return false;
    return gActivePluginHostCtx->callbacks->setEntityName(static_cast<std::uint64_t>(entityId), name);
}

std::int32_t SdkEntity_GetParent(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.read", "Entity.GetParent")) return 0;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getEntityParent) return 0;
    return static_cast<std::int32_t>(gActivePluginHostCtx->callbacks->getEntityParent(static_cast<std::uint64_t>(entityId)));
}

bool SdkEntity_SetParent(std::int32_t entityId, std::int32_t parentId) {
    if (!EnsureHostAndPermission("scene.write", "Entity.SetParent", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setEntityParent) return false;
    const std::uint64_t pid = parentId > 0 ? static_cast<std::uint64_t>(parentId) : 0u;
    return gActivePluginHostCtx->callbacks->setEntityParent(static_cast<std::uint64_t>(entityId), pid);
}

double SdkEntity_GetPositionX(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.read", "Entity.GetPositionX")) return 0.0;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getEntityPosition) return 0.0;
    double x = 0.0, y = 0.0, z = 0.0;
    (void)gActivePluginHostCtx->callbacks->getEntityPosition(static_cast<std::uint64_t>(entityId), x, y, z);
    return x;
}

double SdkEntity_GetPositionY(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.read", "Entity.GetPositionY")) return 0.0;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getEntityPosition) return 0.0;
    double x = 0.0, y = 0.0, z = 0.0;
    (void)gActivePluginHostCtx->callbacks->getEntityPosition(static_cast<std::uint64_t>(entityId), x, y, z);
    return y;
}

double SdkEntity_GetPositionZ(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.read", "Entity.GetPositionZ")) return 0.0;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getEntityPosition) return 0.0;
    double x = 0.0, y = 0.0, z = 0.0;
    (void)gActivePluginHostCtx->callbacks->getEntityPosition(static_cast<std::uint64_t>(entityId), x, y, z);
    return z;
}

bool SdkEntity_SetPosition(std::int32_t entityId, double x, double y, double z) {
    if (!EnsureHostAndPermission("scene.write", "Entity.SetPosition", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setEntityPosition) return false;
    return gActivePluginHostCtx->callbacks->setEntityPosition(static_cast<std::uint64_t>(entityId), x, y, z);
}

bool SdkEntity_SetRotation(std::int32_t entityId, double rx, double ry, double rz) {
    if (!EnsureHostAndPermission("scene.write", "Entity.SetRotation", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setEntityRotation) return false;
    return gActivePluginHostCtx->callbacks->setEntityRotation(static_cast<std::uint64_t>(entityId), rx, ry, rz);
}

bool SdkEntity_SetScale(std::int32_t entityId, double sx, double sy, double sz) {
    if (!EnsureHostAndPermission("scene.write", "Entity.SetScale", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setEntityScale) return false;
    return gActivePluginHostCtx->callbacks->setEntityScale(static_cast<std::uint64_t>(entityId), sx, sy, sz);
}

bool SdkEntity_GetActive(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.read", "Entity.GetActive")) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getEntityActive) return false;
    return gActivePluginHostCtx->callbacks->getEntityActive(static_cast<std::uint64_t>(entityId));
}

bool SdkEntity_SetActive(std::int32_t entityId, bool active) {
    if (!EnsureHostAndPermission("scene.write", "Entity.SetActive", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setEntityActive) return false;
    return gActivePluginHostCtx->callbacks->setEntityActive(static_cast<std::uint64_t>(entityId), active);
}

bool SdkEntity_GetLocked(std::int32_t entityId) {
    if (!EnsureHostAndPermission("scene.read", "Entity.GetLocked")) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getEntityLocked) return false;
    return gActivePluginHostCtx->callbacks->getEntityLocked(static_cast<std::uint64_t>(entityId));
}

bool SdkEntity_SetLocked(std::int32_t entityId, bool locked) {
    if (!EnsureHostAndPermission("scene.write", "Entity.SetLocked", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setEntityLocked) return false;
    return gActivePluginHostCtx->callbacks->setEntityLocked(static_cast<std::uint64_t>(entityId), locked);
}

// --- Component ---
bool SdkComponent_Has(std::int32_t entityId, std::string compName) {
    if (!EnsureHostAndPermission("scene.read", "Component.Has")) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->hasComponent) return false;
    return gActivePluginHostCtx->callbacks->hasComponent(static_cast<std::uint64_t>(entityId), compName);
}

bool SdkComponent_Add(std::int32_t entityId, std::string compName) {
    if (!EnsureHostAndPermission("scene.write", "Component.Add", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->addComponent) return false;
    return gActivePluginHostCtx->callbacks->addComponent(static_cast<std::uint64_t>(entityId), compName);
}

bool SdkComponent_Remove(std::int32_t entityId, std::string compName) {
    if (!EnsureHostAndPermission("scene.write", "Component.Remove", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->removeComponent) return false;
    return gActivePluginHostCtx->callbacks->removeComponent(static_cast<std::uint64_t>(entityId), compName);
}

std::string SdkComponent_GetProperty2(std::int32_t entityId, std::string compAndProp) {
    if (!EnsureHostAndPermission("scene.read", "Component.GetProperty")) return {};
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getComponentProperty) return {};
    const std::size_t slash = compAndProp.find('/');
    if (slash == std::string::npos) {
        return gActivePluginHostCtx->callbacks->getComponentProperty(
            static_cast<std::uint64_t>(entityId), compAndProp, "");
    }
    return gActivePluginHostCtx->callbacks->getComponentProperty(
        static_cast<std::uint64_t>(entityId),
        std::string_view(compAndProp).substr(0, slash),
        std::string_view(compAndProp).substr(slash + 1u));
}

std::string SdkComponent_GetProperty3(std::int32_t entityId, std::string compName, std::string propName) {
    if (!EnsureHostAndPermission("scene.read", "Component.GetProperty")) return {};
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getComponentProperty) return {};
    return gActivePluginHostCtx->callbacks->getComponentProperty(static_cast<std::uint64_t>(entityId), compName, propName);
}

bool SdkComponent_SetPropertyStr3(std::int32_t entityId, std::string compAndProp, std::string value) {
    if (!EnsureHostAndPermission("scene.write", "Component.SetProperty", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setComponentProperty) return false;
    const std::size_t slash = compAndProp.find('/');
    if (slash == std::string::npos) return false;
    return gActivePluginHostCtx->callbacks->setComponentProperty(
        static_cast<std::uint64_t>(entityId),
        std::string_view(compAndProp).substr(0, slash),
        std::string_view(compAndProp).substr(slash + 1u),
        value);
}

bool SdkComponent_SetPropertyStr4(std::int32_t entityId, std::string compName, std::string propName, std::string value) {
    if (!EnsureHostAndPermission("scene.write", "Component.SetProperty", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setComponentProperty) return false;
    return gActivePluginHostCtx->callbacks->setComponentProperty(
        static_cast<std::uint64_t>(entityId), compName, propName, value);
}

bool SdkComponent_SetPropertyNum4(std::int32_t entityId, std::string compName, std::string propName, double value) {
    if (!EnsureHostAndPermission("scene.write", "Component.SetProperty", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setComponentProperty) return false;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.9g", value);
    return gActivePluginHostCtx->callbacks->setComponentProperty(
        static_cast<std::uint64_t>(entityId), compName, propName, std::string_view(buf));
}

bool SdkComponent_SetPropertyBool4(std::int32_t entityId, std::string compName, std::string propName, bool value) {
    if (!EnsureHostAndPermission("scene.write", "Component.SetProperty", true)) return false;
    if (entityId <= 0 || !gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setComponentProperty) return false;
    return gActivePluginHostCtx->callbacks->setComponentProperty(
        static_cast<std::uint64_t>(entityId), compName, propName, value ? "true" : "false");
}

// --- Assets (strict path canonicalization sandbox) ---
std::filesystem::path ActiveProjectRootForCtx(const PluginHostContext& ctx) {
    if (!ctx.projectRoot.empty()) return ctx.projectRoot;
    if (ctx.callbacks && ctx.callbacks->getProjectRoot) return ctx.callbacks->getProjectRoot();
    return {};
}

std::vector<std::string> SdkAssets_Find(std::string extOrFilter) {
    std::vector<std::string> out;
    if (!EnsureHostAndPermission("assets.read", "Assets.Find")) return out;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->findAssets) return out;
    return gActivePluginHostCtx->callbacks->findAssets(extOrFilter);
}

bool SdkAssets_Exists(std::string relPath) {
    if (!EnsureHostAndPermission("assets.read", "Assets.Exists")) return false;
    auto* ctx = gActivePluginHostCtx;
    const std::filesystem::path projRoot = ActiveProjectRootForCtx(*ctx);
    if (projRoot.empty()) return false;
    std::filesystem::path absPath;
    std::string err;
    if (!EditorPluginRegistry::ResolveSandboxedPath(projRoot, relPath, absPath, err, false)) {
        ctx->FlagSandboxViolation("Assets.Exists blocked: " + err);
        return false;
    }
    std::error_code ec;
    return std::filesystem::exists(absPath, ec);
}

std::string SdkAssets_ReadText(std::string relPath) {
    if (!EnsureHostAndPermission("assets.read", "Assets.ReadText")) return {};
    auto* ctx = gActivePluginHostCtx;
    const std::filesystem::path projRoot = ActiveProjectRootForCtx(*ctx);
    if (projRoot.empty()) {
        ctx->FlagSandboxViolation("Assets.ReadText requires an open project root");
        return {};
    }
    std::filesystem::path absPath;
    std::string err;
    if (!EditorPluginRegistry::ResolveSandboxedPath(projRoot, relPath, absPath, err, false)) {
        ctx->FlagSandboxViolation("Assets.ReadText blocked: " + err);
        return {};
    }
    return ReadUtf8File(absPath);
}

bool SdkAssets_WriteText(std::string relPath, std::string content) {
    if (!EnsureHostAndPermission("assets.write", "Assets.WriteText", true)) return false;
    auto* ctx = gActivePluginHostCtx;
    const std::filesystem::path projRoot = ActiveProjectRootForCtx(*ctx);
    if (projRoot.empty()) {
        ctx->FlagSandboxViolation("Assets.WriteText requires an open project root");
        return false;
    }
    std::filesystem::path absPath;
    std::string err;
    if (!EditorPluginRegistry::ResolveSandboxedPath(projRoot, relPath, absPath, err, true)) {
        ctx->FlagSandboxViolation("Assets.WriteText blocked: " + err);
        return false;
    }
    if (!WriteUtf8File(absPath, content)) return false;
    if (ctx->callbacks && ctx->callbacks->notifyAssetWritten) {
        ctx->callbacks->notifyAssetWritten(relPath);
    }
    return true;
}

std::string SdkAssets_GetGuid(std::string relPath) {
    if (!EnsureHostAndPermission("assets.read", "Assets.GetGuid")) return {};
    auto* ctx = gActivePluginHostCtx;
    const std::filesystem::path projRoot = ActiveProjectRootForCtx(*ctx);
    if (!projRoot.empty()) {
        std::filesystem::path absPath;
        std::string err;
        if (!EditorPluginRegistry::ResolveSandboxedPath(projRoot, relPath, absPath, err, false)) {
            ctx->FlagSandboxViolation("Assets.GetGuid blocked: " + err);
            return {};
        }
    }
    if (!ctx->callbacks || !ctx->callbacks->getAssetGuid) return {};
    return ctx->callbacks->getAssetGuid(relPath);
}

bool SdkAssets_Refresh() {
    if (!EnsureHostAndPermission("assets.read", "Assets.Refresh")) return false;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->refreshAssets) return false;
    return gActivePluginHostCtx->callbacks->refreshAssets();
}

bool SdkAssets_Reimport(std::string relPath) {
    if (!EnsureHostAndPermission("assets.write", "Assets.Reimport", true)) return false;
    auto* ctx = gActivePluginHostCtx;
    const std::filesystem::path projRoot = ActiveProjectRootForCtx(*ctx);
    if (!projRoot.empty()) {
        std::filesystem::path absPath;
        std::string err;
        if (!EditorPluginRegistry::ResolveSandboxedPath(projRoot, relPath, absPath, err, false)) {
            ctx->FlagSandboxViolation("Assets.Reimport blocked: " + err);
            return false;
        }
    }
    if (!ctx->callbacks || !ctx->callbacks->reimportAsset) return false;
    return ctx->callbacks->reimportAsset(relPath);
}

// --- Viewport ---
void SdkViewport_FocusSelected() {
    if (!EnsureHostAndPermission("viewport.gizmo", "Viewport.FocusSelected")) return;
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->focusSelected) {
        gActivePluginHostCtx->callbacks->focusSelected();
    }
}

void SdkViewport_FrameAll() {
    if (!EnsureHostAndPermission("viewport.gizmo", "Viewport.FrameAll")) return;
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->frameAll) {
        gActivePluginHostCtx->callbacks->frameAll();
    }
}

void SdkViewport_SetCameraPosition(double x, double y, double z) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Viewport.SetCameraPosition")) return;
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->setCameraPosition) {
        gActivePluginHostCtx->callbacks->setCameraPosition(x, y, z);
    }
}

void SdkViewport_SetCameraTarget(double x, double y, double z) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Viewport.SetCameraTarget")) return;
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->setCameraTarget) {
        gActivePluginHostCtx->callbacks->setCameraTarget(x, y, z);
    }
}

double SdkViewport_GetCameraX() {
    if (!EnsureHostAndPermission("scene.read", "Viewport.GetCameraX")) return 0.0;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getCameraPosition) return 0.0;
    double x = 0.0, y = 0.0, z = 0.0;
    (void)gActivePluginHostCtx->callbacks->getCameraPosition(x, y, z);
    return x;
}

double SdkViewport_GetCameraY() {
    if (!EnsureHostAndPermission("scene.read", "Viewport.GetCameraY")) return 0.0;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getCameraPosition) return 0.0;
    double x = 0.0, y = 0.0, z = 0.0;
    (void)gActivePluginHostCtx->callbacks->getCameraPosition(x, y, z);
    return y;
}

double SdkViewport_GetCameraZ() {
    if (!EnsureHostAndPermission("scene.read", "Viewport.GetCameraZ")) return 0.0;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->getCameraPosition) return 0.0;
    double x = 0.0, y = 0.0, z = 0.0;
    (void)gActivePluginHostCtx->callbacks->getCameraPosition(x, y, z);
    return z;
}

bool SdkViewport_SetShadingMode(std::string mode) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Viewport.SetShadingMode")) return false;
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->setShadingMode) return false;
    return gActivePluginHostCtx->callbacks->setShadingMode(mode);
}

void SdkViewport_Repaint() {
    if (!EnsureHostAndPermission("viewport.gizmo", "Viewport.Repaint")) return;
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->repaintViewport) {
        gActivePluginHostCtx->callbacks->repaintViewport();
    }
}

// --- Gizmos ---
void SdkGizmos_SetColor(double r, double g, double b, double a) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.SetColor")) return;
    gActivePluginHostCtx->gizmoColor = StudioColor{
        static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), static_cast<float>(a)};
}

void SdkGizmos_DrawLine6(double x0, double y0, double z0, double x1, double y1, double z1) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawLine")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        dl->AddLine3D(
            {static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(z0)},
            {static_cast<float>(x1), static_cast<float>(y1), static_cast<float>(z1)},
            gActivePluginHostCtx->gizmoColor);
    }
}

void SdkGizmos_DrawLine10(
    double x0, double y0, double z0,
    double x1, double y1, double z1,
    double r, double g, double b, double a) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawLine")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        dl->AddLine3D(
            {static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(z0)},
            {static_cast<float>(x1), static_cast<float>(y1), static_cast<float>(z1)},
            {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), static_cast<float>(a)});
    }
}

void SdkGizmos_DrawLine2D(double nx0, double ny0, double nx1, double ny1) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawLine2D")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        dl->AddLine2D(
            static_cast<float>(nx0), static_cast<float>(ny0),
            static_cast<float>(nx1), static_cast<float>(ny1),
            gActivePluginHostCtx->gizmoColor);
    }
}

void SdkGizmos_DrawWireBox6(double cx, double cy, double cz, double hx, double hy, double hz) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawWireBox")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        dl->AddWireBox(
            StudioMat4::Identity(),
            {static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz)},
            {static_cast<float>(hx), static_cast<float>(hy), static_cast<float>(hz)},
            gActivePluginHostCtx->gizmoColor);
    }
}

void SdkGizmos_DrawWireBox10(
    double cx, double cy, double cz,
    double hx, double hy, double hz,
    double r, double g, double b, double a) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawWireBox")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        dl->AddWireBox(
            StudioMat4::Identity(),
            {static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz)},
            {static_cast<float>(hx), static_cast<float>(hy), static_cast<float>(hz)},
            {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), static_cast<float>(a)});
    }
}

void SdkGizmos_DrawWireSphere4(double cx, double cy, double cz, double radius) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawWireSphere")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        dl->AddWireSphere(
            {static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz)},
            static_cast<float>(radius),
            gActivePluginHostCtx->gizmoColor);
    }
}

void SdkGizmos_DrawWireSphere8(
    double cx, double cy, double cz, double radius,
    double r, double g, double b, double a) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawWireSphere")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        dl->AddWireSphere(
            {static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz)},
            static_cast<float>(radius),
            {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), static_cast<float>(a)});
    }
}

void SdkGizmos_DrawWireCircle(
    double cx, double cy, double cz,
    double nx, double ny, double nz,
    double radius) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawWireCircle")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        // Compute orthonormal axes in plane perpendicular to (nx, ny, nz)
        float ax = static_cast<float>(nx);
        float ay = static_cast<float>(ny);
        float az = static_cast<float>(nz);
        const float len = std::sqrt(ax * ax + ay * ay + az * az);
        if (len > 1e-5f) {
            ax /= len; ay /= len; az /= len;
        } else {
            ax = 0.0f; ay = 1.0f; az = 0.0f;
        }
        StudioVec3 up = (std::fabs(ay) < 0.9f)
            ? StudioVec3{0.0f, 1.0f, 0.0f}
            : StudioVec3{1.0f, 0.0f, 0.0f};
        StudioVec3 u{
            up.y * az - up.z * ay,
            up.z * ax - up.x * az,
            up.x * ay - up.y * ax};
        const float uLen = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z);
        if (uLen > 1e-5f) { u.x /= uLen; u.y /= uLen; u.z /= uLen; }
        StudioVec3 v{
            ay * u.z - az * u.y,
            az * u.x - ax * u.z,
            ax * u.y - ay * u.x};
        dl->AddWireCircle(
            {static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz)},
            u, v, static_cast<float>(radius), gActivePluginHostCtx->gizmoColor);
    }
}

void SdkGizmos_DrawHandlePoint(double cx, double cy, double cz, double halfSize, std::int32_t pickId) {
    if (!EnsureHostAndPermission("viewport.gizmo", "Gizmos.DrawHandlePoint")) return;
    if (auto* dl = gActivePluginHostCtx->gizmoDrawList) {
        const std::uint64_t taggedPick = EditorPluginRegistry::kPluginGizmoPickMask |
            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(pickId)) & 0x00000000FFFFFFFFULL);
        dl->AddHandlePoint(
            {static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz)},
            static_cast<float>(halfSize),
            gActivePluginHostCtx->gizmoColor,
            false,
            taggedPick);
    }
}

// --- EditorApp ---
std::string SdkEditorApp_GetProjectName() {
    if (!gActivePluginHostCtx) return {};
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->getProjectName) {
        return gActivePluginHostCtx->callbacks->getProjectName();
    }
    if (!gActivePluginHostCtx->projectRoot.empty()) {
        return gActivePluginHostCtx->projectRoot.filename().string();
    }
    return "AeroStudioProject";
}

std::string SdkEditorApp_GetStudioVersion() {
    return "0.1.0";
}

std::string SdkEditorApp_GetPluginId() {
    return gActivePluginHostCtx ? gActivePluginHostCtx->pluginId : std::string{};
}

std::string SdkEditorApp_GetLanguage() {
    if (gActivePluginHostCtx && gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->getLanguage) {
        return gActivePluginHostCtx->callbacks->getLanguage();
    }
    return "en";
}

std::string SdkEditorApp_GetTheme() {
    if (gActivePluginHostCtx && gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->getTheme) {
        return gActivePluginHostCtx->callbacks->getTheme();
    }
    return "DarkSlate";
}

bool SdkEditorApp_IsPlaying() {
    if (gActivePluginHostCtx && gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->isPlaying) {
        return gActivePluginHostCtx->callbacks->isPlaying();
    }
    return false;
}

bool SdkEditorApp_ExecuteCommand(std::string cmdId) {
    if (!EnsureHostAndPermission("ui.menu", "EditorApp.ExecuteCommand")) return false;
    if (!IsSafeWhitelistedEditorCommand(cmdId)) {
        gActivePluginHostCtx->FlagSandboxViolation(
            "EditorApp.ExecuteCommand rejected non-whitelisted command: " + cmdId);
        return false;
    }
    if (!gActivePluginHostCtx->callbacks || !gActivePluginHostCtx->callbacks->executeWhitelistedCommand) return false;
    return gActivePluginHostCtx->callbacks->executeWhitelistedCommand(cmdId);
}

void SdkEditorApp_FocusPane(std::string paneId) {
    if (!EnsureHostAndPermission("ui.dock", "EditorApp.FocusPane")) return;
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->focusPane) {
        gActivePluginHostCtx->callbacks->focusPane(paneId);
    }
}

void SdkEditorApp_ShowNotification(std::string message) {
    if (!EnsureHostAndPermission("ui.menu", "EditorApp.ShowNotification")) return;
    if (gActivePluginHostCtx->callbacks && gActivePluginHostCtx->callbacks->showNotification) {
        gActivePluginHostCtx->callbacks->showNotification(message);
    } else {
        PluginLogImpl(std::move(message));
    }
}

// --- Prefs ---
std::string SdkPrefs_GetString(std::string key, std::string defVal) {
    if (!EnsureHostAndPermission("prefs.rw", "Prefs.GetString")) return defVal;
    realscript::tooling::Json::Object obj;
    LoadPrefsMap(*gActivePluginHostCtx, obj);
    const auto it = obj.find(key);
    if (it != obj.end() && it->second.isString()) return it->second.stringValue();
    return defVal;
}

void SdkPrefs_SetString(std::string key, std::string val) {
    if (!EnsureHostAndPermission("prefs.rw", "Prefs.SetString", true)) return;
    realscript::tooling::Json::Object obj;
    LoadPrefsMap(*gActivePluginHostCtx, obj);
    obj[std::move(key)] = realscript::tooling::Json(std::move(val));
    (void)SavePrefsMap(*gActivePluginHostCtx, obj);
}

std::int32_t SdkPrefs_GetInt(std::string key, std::int32_t defVal) {
    if (!EnsureHostAndPermission("prefs.rw", "Prefs.GetInt")) return defVal;
    realscript::tooling::Json::Object obj;
    LoadPrefsMap(*gActivePluginHostCtx, obj);
    const auto it = obj.find(key);
    if (it != obj.end() && it->second.isNumber()) return static_cast<std::int32_t>(it->second.integerValue(defVal));
    return defVal;
}

void SdkPrefs_SetInt(std::string key, std::int32_t val) {
    if (!EnsureHostAndPermission("prefs.rw", "Prefs.SetInt", true)) return;
    realscript::tooling::Json::Object obj;
    LoadPrefsMap(*gActivePluginHostCtx, obj);
    obj[std::move(key)] = realscript::tooling::Json(static_cast<std::int64_t>(val));
    (void)SavePrefsMap(*gActivePluginHostCtx, obj);
}

bool SdkPrefs_GetBool(std::string key, bool defVal) {
    if (!EnsureHostAndPermission("prefs.rw", "Prefs.GetBool")) return defVal;
    realscript::tooling::Json::Object obj;
    LoadPrefsMap(*gActivePluginHostCtx, obj);
    const auto it = obj.find(key);
    if (it != obj.end() && it->second.isBool()) return it->second.boolValue(defVal);
    return defVal;
}

void SdkPrefs_SetBool(std::string key, bool val) {
    if (!EnsureHostAndPermission("prefs.rw", "Prefs.SetBool", true)) return;
    realscript::tooling::Json::Object obj;
    LoadPrefsMap(*gActivePluginHostCtx, obj);
    obj[std::move(key)] = realscript::tooling::Json(val);
    (void)SavePrefsMap(*gActivePluginHostCtx, obj);
}

bool SdkPrefs_HasKey(std::string key) {
    if (!EnsureHostAndPermission("prefs.rw", "Prefs.HasKey")) return false;
    realscript::tooling::Json::Object obj;
    LoadPrefsMap(*gActivePluginHostCtx, obj);
    return obj.find(key) != obj.end();
}

void SdkPrefs_DeleteKey(std::string key) {
    if (!EnsureHostAndPermission("prefs.rw", "Prefs.DeleteKey", true)) return;
    realscript::tooling::Json::Object obj;
    LoadPrefsMap(*gActivePluginHostCtx, obj);
    obj.erase(key);
    (void)SavePrefsMap(*gActivePluginHostCtx, obj);
}

} // namespace

// ============================================================================
// EditorPluginRegistry Implementation
// ============================================================================
EditorPluginRegistry::EditorPluginRegistry(std::uint64_t defaultInstructionBudget)
    : instructionBudget_(defaultInstructionBudget > 0u ? defaultInstructionBudget : 100000u) {}

EditorPluginRegistry::~EditorPluginRegistry() {
    Clear();
}

void EditorPluginRegistry::SetRoots(std::filesystem::path studioRoot, std::filesystem::path projectRoot) {
    studioRootDir_ = std::move(studioRoot);
    projectRootDir_ = std::move(projectRoot);
    for (auto& p : loadedPlugins_) {
        if (p && p->hostCtx) {
            p->hostCtx->projectRoot = projectRootDir_;
        }
    }
}

bool EditorPluginRegistry::IsValidPermissionName(std::string_view perm) noexcept {
    return perm == "scene.read" || perm == "scene.write" ||
           perm == "assets.read" || perm == "assets.write" ||
           perm == "ui.dock" || perm == "ui.menu" ||
           perm == "viewport.gizmo" || perm == "prefs.rw" ||
           perm == "importer";
}

bool EditorPluginRegistry::ResolveSandboxedPath(
    const std::filesystem::path& allowedRoot,
    std::string_view rawPath,
    std::filesystem::path& outAbsPath,
    std::string& outError,
    bool forbidProtectedSubdirs) {
    outAbsPath.clear();
    outError.clear();

    if (allowedRoot.empty()) {
        outError = "Sandbox allowed root is empty";
        return false;
    }
    if (rawPath.empty()) {
        outError = "Path is empty";
        return false;
    }
    if (rawPath.find('\0') != std::string_view::npos) {
        outError = "Path contains NUL byte";
        return false;
    }
    if ((rawPath.size() >= 2u && rawPath[0] == '\\' && rawPath[1] == '\\') ||
        (rawPath.size() >= 2u && rawPath[0] == '/' && rawPath[1] == '/')) {
        outError = "UNC/network paths are forbidden in plugin sandbox: " + std::string(rawPath);
        return false;
    }

    std::string normalizedRaw(rawPath);
    std::replace(normalizedRaw.begin(), normalizedRaw.end(), '\\', '/');

    const std::filesystem::path p(normalizedRaw);
    for (const auto& part : p) {
        const std::string partStr = part.u8string();
        if (part == "..") {
            outError = "Parent traversal '..' is forbidden in plugin sandbox: " + normalizedRaw;
            return false;
        }
        // Reject Windows Alternate Data Streams (e.g. file:stream) in non-root segments
        // and trailing dots/spaces (e.g. ".git." bypassing protected-subdir checks on Win32).
        const bool isDriveRoot = (partStr.size() == 2u && std::isalpha(static_cast<unsigned char>(partStr[0])) && partStr[1] == ':');
        if (!isDriveRoot && partStr.find(':') != std::string::npos) {
            outError = "Alternate data stream / colon is forbidden in plugin sandbox: " + normalizedRaw;
            return false;
        }
        if (partStr != "." && !partStr.empty() && (partStr.back() == '.' || partStr.back() == ' ')) {
            outError = "Trailing dot or space path segment is forbidden in plugin sandbox: " + normalizedRaw;
            return false;
        }
    }

    std::error_code ec;
    const std::filesystem::path canonRoot = std::filesystem::weakly_canonical(allowedRoot, ec);
    if (ec) {
        outError = "Failed to canonicalize sandbox root: " + ec.message();
        return false;
    }
    const std::filesystem::path candidate = p.is_absolute() ? p : (canonRoot / p);
    const std::filesystem::path canonCandidate = std::filesystem::weakly_canonical(candidate, ec);
    if (ec) {
        outError = "Failed to canonicalize candidate path in plugin sandbox: " + ec.message();
        return false;
    }

    const std::string rootKey = NormalizePathCompareKey(canonRoot);
    const std::string candKey = NormalizePathCompareKey(canonCandidate);
    if (rootKey.empty() || candKey.empty()) {
        outError = "Failed to canonicalize path in plugin sandbox";
        return false;
    }

    const bool insideRoot = (candKey == rootKey) || (candKey.rfind(rootKey + "/", 0) == 0);
    if (!insideRoot) {
        outError = "Path escapes sandbox root: " + normalizedRaw;
        return false;
    }

    if (forbidProtectedSubdirs && candKey.size() > rootKey.size() + 1u) {
        const std::string relLower = ToLowerAscii(candKey.substr(rootKey.size() + 1u));
        if (relLower == ".git" || relLower.rfind(".git/", 0) == 0 ||
            relLower == "project.aeroproj" ||
            relLower == "plugins" || relLower.rfind("plugins/", 0) == 0 ||
            relLower == ".aerocache/plugin_prefs" || relLower.rfind(".aerocache/plugin_prefs/", 0) == 0 ||
            relLower == ".aerocache/autosave" || relLower.rfind(".aerocache/autosave/", 0) == 0 ||
            relLower == ".aerocache/layout.cfg" || relLower == ".aerocache/keybindings.json") {
            outError = "Write access to protected editor file/directory is forbidden: " + relLower;
            return false;
        }
    }

    outAbsPath = canonCandidate;
    return true;
}

bool EditorPluginRegistry::ParsePluginManifestJson(
    const std::string& jsonText,
    const std::filesystem::path& pluginDir,
    bool isGlobal,
    std::uint64_t defaultBudget,
    PluginManifest& outManifest,
    std::string& outError,
    std::vector<std::string>* outWarnings) {
    outError.clear();
    if (outWarnings) outWarnings->clear();

    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(jsonText, parseErr);
    if (!parsed || !parsed->isObject()) {
        outError = "Malformed plugin.json (" + pluginDir.filename().string() + "): " +
                   (parseErr.empty() ? "root must be JSON object" : parseErr);
        return false;
    }

    const auto& obj = parsed->objectValue();
    PluginManifest m{};
    m.rootDir = pluginDir;
    m.manifestPath = pluginDir / "plugin.json";
    m.isGlobal = isGlobal;
    m.instructionBudget = defaultBudget > 0u ? defaultBudget : 100000u;

    if (const auto* idNode = parsed->find("id"); idNode && idNode->isString()) {
        m.id = TrimAscii(idNode->stringValue());
    }
    if (m.id.empty() ||
        m.id.find('/') != std::string::npos ||
        m.id.find('\\') != std::string::npos ||
        m.id.find("..") != std::string::npos) {
        outError = "Invalid or missing plugin 'id' in " + m.manifestPath.generic_string();
        return false;
    }

    if (const auto* nameNode = parsed->find("name"); nameNode && nameNode->isString()) {
        m.name = TrimAscii(nameNode->stringValue());
    }
    if (m.name.empty()) m.name = m.id;

    if (const auto* verNode = parsed->find("version"); verNode && verNode->isString()) {
        m.version = TrimAscii(verNode->stringValue());
    }
    if (m.version.empty()) m.version = "1.0.0";

    if (const auto* enNode = parsed->find("enabled"); enNode && enNode->isBool()) {
        m.enabled = enNode->boolValue(true);
    }

    if (const auto* entryNode = parsed->find("entry"); entryNode && entryNode->isString()) {
        m.entry = TrimAscii(entryNode->stringValue());
    }

    if (const auto* scriptsNode = parsed->find("scripts"); scriptsNode && scriptsNode->isArray()) {
        for (const auto& s : scriptsNode->arrayValue()) {
            if (s.isString()) {
                std::string sp = TrimAscii(s.stringValue());
                if (!sp.empty()) m.scripts.push_back(std::move(sp));
            }
        }
    }

    if (!m.entry.empty()) {
        if (std::find(m.scripts.begin(), m.scripts.end(), m.entry) == m.scripts.end()) {
            m.scripts.insert(m.scripts.begin(), m.entry);
        }
    }

    // Validate all declared script paths inside pluginDir
    for (const auto& s : m.scripts) {
        std::filesystem::path absScript;
        std::string pathErr;
        if (!ResolveSandboxedPath(pluginDir, s, absScript, pathErr, false)) {
            outError = "Plugin '" + m.id + "' script path rejected: " + pathErr;
            return false;
        }
    }

    if (const auto* permNode = parsed->find("permissions"); permNode && permNode->isArray()) {
        for (const auto& p : permNode->arrayValue()) {
            if (!p.isString()) continue;
            const std::string tok = TrimAscii(p.stringValue());
            if (IsValidPermissionName(tok)) {
                m.permissions.insert(tok);
            } else if (outWarnings) {
                outWarnings->push_back("Plugin '" + m.id + "' unknown permission ignored: " + tok);
            }
        }
    }

    const auto* budgetNode = parsed->find("budget");
    if (!budgetNode) budgetNode = parsed->find("instructionBudget");
    if (budgetNode && budgetNode->isNumber()) {
        const std::int64_t b = budgetNode->integerValue(static_cast<std::int64_t>(m.instructionBudget));
        if (b <= 0) {
            if (outWarnings) {
                outWarnings->push_back("Plugin '" + m.id + "' non-positive budget ignored; using default");
            }
        } else {
            m.instructionBudget = static_cast<std::uint64_t>(std::min<std::int64_t>(b, 10000000));
        }
    }

    (void)obj;
    outManifest = std::move(m);
    return true;
}

bool EditorPluginRegistry::ValidatePluginSourcesStatic(
    const std::vector<realscript::compiler::SourceFile>& sources,
    std::vector<std::string>* outViolations) {
    if (outViolations) outViolations->clear();
    bool ok = true;

    for (const auto& src : sources) {
        const realscript::text::SourceText sourceText(src.content, src.path);

        // 1. AST import check via realscript::syntax::Parser
        {
            realscript::diagnostics::DiagnosticBag diags;
            realscript::syntax::Parser parser(sourceText, diags);
            const auto unit = parser.parseCompilationUnit();
            for (const auto& imp : unit.imports) {
                const std::string mod = imp.fullName();
                if (IsForbiddenImportModule(mod)) {
                    ok = false;
                    if (outViolations) {
                        outViolations->push_back(
                            "[Sandbox] Forbidden module import '" + mod + "' in " + src.path);
                    }
                }
            }
        }

        // 2. Lexer token scan for forbidden host process / native loader identifiers
        {
            realscript::diagnostics::DiagnosticBag lexDiags;
            realscript::syntax::Lexer lexer(sourceText, lexDiags);
            const auto tokens = lexer.lexAll();
            for (const auto& tok : tokens) {
                if (tok.kind == realscript::syntax::SyntaxKind::IdentifierToken) {
                    if (IsForbiddenIdentifierToken(tok.text)) {
                        ok = false;
                        if (outViolations) {
                            outViolations->push_back(
                                "[Sandbox] Forbidden host/process symbol '" + tok.text + "' in " + src.path);
                        }
                    }
                }
            }
        }
    }
    return ok;
}

void EditorPluginRegistry::Clear() {
    if (lifecycleDepth_ == 0) {
        std::vector<std::string> pluginIds;
        pluginIds.reserve(loadedPlugins_.size());
        for (const auto& p : loadedPlugins_) {
            if (p) pluginIds.push_back(p->manifest.id);
        }
        for (const auto& pid : pluginIds) {
            (void)DispatchLifecycleEvent(PluginLifecycleEvent::OnPluginUnload, {}, pid);
        }
    }
    loadedPlugins_.clear();
    summaries_.clear();
    customEditors_.clear();
    menuItems_.clear();
    toolbarButtons_.clear();
    contextMenuItems_.clear();
    editorPanes_.clear();
    propertyDrawers_.clear();
    sceneGizmos_.clear();
    assetImporters_.clear();
    lifecycleListeners_.clear();
    logs_.clear();
}

void EditorPluginRegistry::BindPluginSdk(LoadedPlugin& plugin) {
    plugin.ownedApi = std::make_unique<realscript::game::GameApi>(
        realscript::game::createIsolatedHeap(),
        std::make_shared<realscript::runtime::NativeHandleRegistry>());

    auto& api = *plugin.ownedApi;
    api.function("Aero.Runtime", "Log", [](std::string msg) {
        PluginLogImpl(std::move(msg));
    }, realscript::runtime::BindingDeterminism::NonDeterministic);
    api.function("Aero.Engine", "Log", [](std::string msg) {
        PluginLogImpl(std::move(msg));
    }, realscript::runtime::BindingDeterminism::NonDeterministic);
    api.function("Aero.Engine", "GetDeltaTime", []() -> double { return 1.0 / 60.0; });
    api.function("Aero.Engine", "IsActionPressed", [](std::string) -> bool { return false; });
    api.function("Aero.Engine", "TranslateEntity", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetEntityPosition", [](std::int64_t, double, double, double) -> bool { return true; });

    // Module-level Log (always permitted)
    api.function("Aero.Editor", "Log", [](std::string msg) {
        PluginLogImpl(std::move(msg));
    }, realscript::runtime::BindingDeterminism::NonDeterministic);

    // Aero.Editor.Selection
    api.type<SdkSelectionTag>("Aero.Editor", "Selection")
        .staticMethod<&SdkSelection_GetSelectedIds>("GetSelectedIds", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkSelection_GetPrimarySelected>("GetPrimarySelected", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkSelection_GetPrimarySelected>("GetPrimaryId", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkSelection_Count>("Count", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkSelection_Select>("Select", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkSelection_SetSelectedOne>("SetSelected", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkSelection_SetSelectedMany>("SetSelected", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkSelection_Clear>("Clear", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write");

    // Aero.Editor.Scene
    api.type<SdkSceneTag>("Aero.Editor", "Scene")
        .staticMethod<&SdkScene_GetName>("GetName", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkScene_GetPath>("GetPath", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkScene_GetAllEntityIds>("GetAllEntityIds", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkScene_FindEntityByName>("FindEntityByName", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkScene_CreateEntity1>("CreateEntity", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkScene_CreateEntity2>("CreateEntity", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkScene_DeleteEntity>("DeleteEntity", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkScene_Save>("Save", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkScene_IsDirty>("IsDirty", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read");

    // Aero.Editor.Entity
    api.type<SdkEntityTag>("Aero.Editor", "Entity")
        .staticMethod<&SdkEntity_Exists>("Exists", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkEntity_GetName>("GetName", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkEntity_SetName>("SetName", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkEntity_GetParent>("GetParent", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkEntity_SetParent>("SetParent", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkEntity_GetPositionX>("GetPositionX", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkEntity_GetPositionY>("GetPositionY", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkEntity_GetPositionZ>("GetPositionZ", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkEntity_SetPosition>("SetPosition", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkEntity_SetRotation>("SetRotation", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkEntity_SetScale>("SetScale", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkEntity_GetActive>("GetActive", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkEntity_SetActive>("SetActive", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkEntity_GetLocked>("GetLocked", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkEntity_SetLocked>("SetLocked", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write");

    // Aero.Editor.Component
    api.type<SdkComponentTag>("Aero.Editor", "Component")
        .staticMethod<&SdkComponent_Has>("Has", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkComponent_Add>("Add", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkComponent_Remove>("Remove", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkComponent_GetProperty2>("GetProperty", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkComponent_GetProperty3>("GetProperty", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkComponent_SetPropertyStr3>("SetProperty", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkComponent_SetPropertyStr4>("SetProperty", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkComponent_SetPropertyNum4>("SetProperty", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write")
        .staticMethod<&SdkComponent_SetPropertyBool4>("SetProperty", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.write");

    // Aero.Editor.Assets
    api.type<SdkAssetsTag>("Aero.Editor", "Assets")
        .staticMethod<&SdkAssets_Find>("Find", realscript::runtime::BindingDeterminism::NonDeterministic, "assets.read")
        .staticMethod<&SdkAssets_Exists>("Exists", realscript::runtime::BindingDeterminism::NonDeterministic, "assets.read")
        .staticMethod<&SdkAssets_ReadText>("ReadText", realscript::runtime::BindingDeterminism::NonDeterministic, "assets.read")
        .staticMethod<&SdkAssets_WriteText>("WriteText", realscript::runtime::BindingDeterminism::NonDeterministic, "assets.write")
        .staticMethod<&SdkAssets_GetGuid>("GetGuid", realscript::runtime::BindingDeterminism::NonDeterministic, "assets.read")
        .staticMethod<&SdkAssets_Refresh>("Refresh", realscript::runtime::BindingDeterminism::NonDeterministic, "assets.read")
        .staticMethod<&SdkAssets_Reimport>("Reimport", realscript::runtime::BindingDeterminism::NonDeterministic, "assets.write");

    // Aero.Editor.Viewport
    api.type<SdkViewportTag>("Aero.Editor", "Viewport")
        .staticMethod<&SdkViewport_FocusSelected>("FocusSelected", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkViewport_FrameAll>("FrameAll", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkViewport_SetCameraPosition>("SetCameraPosition", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkViewport_SetCameraTarget>("SetCameraTarget", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkViewport_GetCameraX>("GetCameraX", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkViewport_GetCameraY>("GetCameraY", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkViewport_GetCameraZ>("GetCameraZ", realscript::runtime::BindingDeterminism::NonDeterministic, "scene.read")
        .staticMethod<&SdkViewport_SetShadingMode>("SetShadingMode", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkViewport_Repaint>("Repaint", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo");

    // Aero.Editor.Gizmos
    api.type<SdkGizmosTag>("Aero.Editor", "Gizmos")
        .staticMethod<&SdkGizmos_SetColor>("SetColor", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawLine6>("DrawLine", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawLine10>("DrawLine", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawLine2D>("DrawLine2D", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawWireBox6>("DrawWireBox", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawWireBox10>("DrawWireBox", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawWireSphere4>("DrawWireSphere", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawWireSphere8>("DrawWireSphere", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawWireCircle>("DrawWireCircle", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo")
        .staticMethod<&SdkGizmos_DrawHandlePoint>("DrawHandlePoint", realscript::runtime::BindingDeterminism::NonDeterministic, "viewport.gizmo");

    // Aero.Editor.EditorApp
    api.type<SdkEditorAppTag>("Aero.Editor", "EditorApp")
        .staticMethod<&SdkEditorApp_GetProjectName>("GetProjectName", realscript::runtime::BindingDeterminism::NonDeterministic)
        .staticMethod<&SdkEditorApp_GetStudioVersion>("GetStudioVersion", realscript::runtime::BindingDeterminism::NonDeterministic)
        .staticMethod<&SdkEditorApp_GetPluginId>("GetPluginId", realscript::runtime::BindingDeterminism::NonDeterministic)
        .staticMethod<&SdkEditorApp_GetLanguage>("GetLanguage", realscript::runtime::BindingDeterminism::NonDeterministic)
        .staticMethod<&SdkEditorApp_GetTheme>("GetTheme", realscript::runtime::BindingDeterminism::NonDeterministic)
        .staticMethod<&SdkEditorApp_IsPlaying>("IsPlaying", realscript::runtime::BindingDeterminism::NonDeterministic)
        .staticMethod<&SdkEditorApp_ExecuteCommand>("ExecuteCommand", realscript::runtime::BindingDeterminism::NonDeterministic, "ui.menu")
        .staticMethod<&SdkEditorApp_FocusPane>("FocusPane", realscript::runtime::BindingDeterminism::NonDeterministic, "ui.dock")
        .staticMethod<&SdkEditorApp_ShowNotification>("ShowNotification", realscript::runtime::BindingDeterminism::NonDeterministic, "ui.menu");

    // Aero.Editor.Prefs
    api.type<SdkPrefsTag>("Aero.Editor", "Prefs")
        .staticMethod<&SdkPrefs_GetString>("GetString", realscript::runtime::BindingDeterminism::NonDeterministic, "prefs.rw")
        .staticMethod<&SdkPrefs_SetString>("SetString", realscript::runtime::BindingDeterminism::NonDeterministic, "prefs.rw")
        .staticMethod<&SdkPrefs_GetInt>("GetInt", realscript::runtime::BindingDeterminism::NonDeterministic, "prefs.rw")
        .staticMethod<&SdkPrefs_SetInt>("SetInt", realscript::runtime::BindingDeterminism::NonDeterministic, "prefs.rw")
        .staticMethod<&SdkPrefs_GetBool>("GetBool", realscript::runtime::BindingDeterminism::NonDeterministic, "prefs.rw")
        .staticMethod<&SdkPrefs_SetBool>("SetBool", realscript::runtime::BindingDeterminism::NonDeterministic, "prefs.rw")
        .staticMethod<&SdkPrefs_HasKey>("HasKey", realscript::runtime::BindingDeterminism::NonDeterministic, "prefs.rw")
        .staticMethod<&SdkPrefs_DeleteKey>("DeleteKey", realscript::runtime::BindingDeterminism::NonDeterministic, "prefs.rw");
}

bool EditorPluginRegistry::ExtractAndRegisterPluginMetadata(
    LoadedPlugin& plugin,
    const realscript::game::ScriptMetadataRegistry& metadata,
    std::vector<std::string>* outWarnings) {
    const std::string& pid = plugin.manifest.id;
    const auto hasPerm = [&](std::string_view perm) -> bool {
        return plugin.manifest.permissions.find(std::string(perm)) != plugin.manifest.permissions.end();
    };
    auto warnPerm = [&](std::string_view attrName, std::string_view perm) {
        const std::string msg = "Plugin '" + pid + "' skipped [" + std::string(attrName) +
                                "] because permission '" + std::string(perm) + "' is not granted";
        logs_.push_back(msg);
        if (outWarnings) outWarnings->push_back(msg);
    };

    const auto snap = metadata.snapshot();
    const bool isLegacy = plugin.manifest.isLegacyScript;

    auto isOwnedByPackaged = [&](const auto& vec, auto&& pred) -> bool {
        if (!isLegacy) return false;
        for (const auto& existing : vec) {
            if (!pred(existing)) continue;
            const auto* existingSummary = FindPluginSummary(existing.pluginId);
            if (!existingSummary || !existingSummary->manifest.isLegacyScript) {
                return true;
            }
        }
        return false;
    };

    for (const auto& [typeName, attrs] : snap.typeAttributes) {
        for (const auto& attr : attrs) {
            const std::string normName = StripAttributeTail(attr.name);
            if (normName == "CustomEditor") {
                if (!hasPerm("ui.dock")) { warnPerm(normName, "ui.dock"); continue; }
                CustomEditorRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = typeName;
                reg.targetTypeName = ExtractAttrString(attr, {"target", "targetType", "0", "arg0"}, true);
                const std::string methodOverride = ExtractAttrString(attr, {"method", "hook"}, false);
                if (!methodOverride.empty()) reg.inspectorMethodName = methodOverride;
                reg.xamlPath = ExtractAttrString(attr, {"xaml", "xamlPath"}, false);
                if (!reg.targetTypeName.empty() &&
                    !isOwnedByPackaged(customEditors_, [&](const CustomEditorRegistration& e) {
                        return e.targetTypeName == reg.targetTypeName;
                    })) {
                    customEditors_.push_back(std::move(reg));
                }
            } else if (normName == "PropertyDrawer") {
                if (!hasPerm("ui.dock")) { warnPerm(normName, "ui.dock"); continue; }
                PropertyDrawerRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = typeName;
                reg.drawerName = ExtractAttrString(attr, {"target", "targetType", "drawer", "name", "type", "id", "0", "arg0"}, true);
                const std::string methodOverride = ExtractAttrString(attr, {"method", "hook"}, false);
                if (!methodOverride.empty()) reg.drawerMethodName = methodOverride;
                reg.xamlPath = ExtractAttrString(attr, {"xaml", "xamlPath"}, false);
                if (!reg.drawerName.empty() &&
                    !isOwnedByPackaged(propertyDrawers_, [&](const PropertyDrawerRegistration& e) {
                        return e.drawerName == reg.drawerName;
                    })) {
                    propertyDrawers_.push_back(std::move(reg));
                }
            } else if (normName == "EditorPane") {
                if (!hasPerm("ui.dock")) { warnPerm(normName, "ui.dock"); continue; }
                EditorPaneRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = typeName;
                reg.paneId = ExtractAttrString(attr, {"id", "paneId", "0", "arg0"}, true);
                reg.title = ExtractAttrString(attr, {"title", "1", "arg1"}, false);
                if (reg.title.empty()) reg.title = reg.paneId;
                const std::string zone = ExtractAttrString(attr, {"zone", "defaultZone"}, false);
                if (!zone.empty()) {
                    const std::string zLow = ToLowerAscii(zone);
                    if (zLow != "left" && zLow != "l" && zLow != "right" && zLow != "r" &&
                        zLow != "center" && zLow != "c" && zLow != "bottom" && zLow != "b") {
                        const std::string wmsg = "Plugin '" + pid + "' EditorPane '" + reg.paneId +
                            "' specifies unknown dock zone '" + zone + "'; falling back to 'Right'";
                        logs_.push_back(wmsg);
                        if (outWarnings) outWarnings->push_back(wmsg);
                        reg.defaultZone = "Right";
                    } else {
                        reg.defaultZone = zone;
                    }
                }
                reg.xamlPath = ExtractAttrString(attr, {"xaml", "xamlPath"}, false);
                const std::string methodOverride = ExtractAttrString(attr, {"method", "hook"}, false);
                if (!methodOverride.empty()) reg.hookMethodName = methodOverride;
                if (!reg.paneId.empty() &&
                    !isOwnedByPackaged(editorPanes_, [&](const EditorPaneRegistration& e) {
                        return e.paneId == reg.paneId;
                    })) {
                    editorPanes_.push_back(std::move(reg));
                }
            } else if (normName == "SceneGizmo") {
                if (!hasPerm("viewport.gizmo")) { warnPerm(normName, "viewport.gizmo"); continue; }
                SceneGizmoRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = typeName;
                reg.targetTypeName = ExtractAttrString(attr, {"target", "targetType", "0", "arg0"}, true);
                const std::string methodOverride = ExtractAttrString(attr, {"method", "hook"}, false);
                if (!methodOverride.empty()) reg.gizmoMethodName = methodOverride;
                if (!isOwnedByPackaged(sceneGizmos_, [&](const SceneGizmoRegistration& e) {
                        return e.targetTypeName == reg.targetTypeName;
                    })) {
                    sceneGizmos_.push_back(std::move(reg));
                }
            } else if (normName == "AssetImporter") {
                if (!hasPerm("importer")) { warnPerm(normName, "importer"); continue; }
                const std::string extCsv = ExtractAttrString(attr, {"ext", "extension", "extensions", "0", "arg0"}, true);
                const std::string methodOverride = ExtractAttrString(attr, {"method", "hook"}, false);
                const std::int64_t prio = ExtractAttrInt(attr, "priority", 0);
                std::size_t pos = 0;
                while (pos <= extCsv.size()) {
                    std::size_t comma = extCsv.find_first_of(",;|", pos);
                    if (comma == std::string::npos) comma = extCsv.size();
                    std::string ext = ToLowerAscii(TrimAscii(std::string_view(extCsv).substr(pos, comma - pos)));
                    if (!ext.empty()) {
                        if (ext.front() != '.') ext.insert(ext.begin(), '.');
                        AssetImporterRegistration reg{};
                        reg.pluginId = pid;
                        reg.canonicalTypeName = typeName;
                        reg.extension = std::move(ext);
                        if (!methodOverride.empty()) reg.importerMethodName = methodOverride;
                        reg.priority = prio;
                        if (!isOwnedByPackaged(assetImporters_, [&](const AssetImporterRegistration& e) {
                                return e.extension == reg.extension;
                            })) {
                            assetImporters_.push_back(std::move(reg));
                        }
                    }
                    if (comma == extCsv.size()) break;
                    pos = comma + 1u;
                }
            } else if (normName == "MenuItem") {
                if (!hasPerm("ui.menu")) { warnPerm(normName, "ui.menu"); continue; }
                MenuItemRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = typeName;
                reg.menuPath = ExtractAttrString(attr, {"path", "menuPath", "0", "arg0"}, true);
                reg.methodName = ExtractAttrString(attr, {"method"}, false);
                if (reg.methodName.empty()) reg.methodName = "Execute";
                reg.shortcut = ExtractAttrString(attr, {"shortcut"}, false);
                reg.priority = ExtractAttrInt(attr, "priority", 0);
                if (!reg.menuPath.empty() &&
                    !isOwnedByPackaged(menuItems_, [&](const MenuItemRegistration& e) {
                        return e.menuPath == reg.menuPath;
                    })) {
                    menuItems_.push_back(std::move(reg));
                }
            } else if (normName == "ToolbarButton") {
                if (!hasPerm("ui.menu")) { warnPerm(normName, "ui.menu"); continue; }
                ToolbarButtonRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = typeName;
                reg.id = ExtractAttrString(attr, {"id", "0", "arg0"}, true);
                reg.label = ExtractAttrString(attr, {"label", "text", "title", "1", "arg1"}, false);
                if (reg.label.empty()) reg.label = reg.id;
                reg.tooltip = ExtractAttrString(attr, {"tooltip", "tip"}, false);
                reg.icon = ExtractAttrString(attr, {"icon"}, false);
                reg.methodName = ExtractAttrString(attr, {"method"}, false);
                if (reg.methodName.empty()) reg.methodName = "Execute";
                reg.priority = ExtractAttrInt(attr, "priority", 0);
                if (!reg.id.empty() &&
                    !isOwnedByPackaged(toolbarButtons_, [&](const ToolbarButtonRegistration& e) {
                        return e.id == reg.id;
                    })) {
                    toolbarButtons_.push_back(std::move(reg));
                }
            } else if (normName == "ContextMenu") {
                if (!hasPerm("ui.menu")) { warnPerm(normName, "ui.menu"); continue; }
                ContextMenuRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = typeName;
                reg.id = ExtractAttrString(attr, {"id", "0", "arg0"}, false);
                reg.target = NormalizeContextTarget(ExtractAttrString(attr, {"target"}, false));
                reg.label = ExtractAttrString(attr, {"label", "text", "title"}, false);
                reg.menuPath = ExtractAttrString(attr, {"path", "menuPath"}, false);
                if (reg.menuPath.empty()) reg.menuPath = !reg.label.empty() ? reg.label : reg.id;
                if (reg.label.empty()) reg.label = reg.menuPath;
                if (reg.id.empty()) reg.id = reg.menuPath;
                reg.shortcut = ExtractAttrString(attr, {"shortcut"}, false);
                reg.methodName = ExtractAttrString(attr, {"method"}, false);
                if (reg.methodName.empty()) reg.methodName = "Execute";
                reg.priority = ExtractAttrInt(attr, "priority", 0);
                if (!reg.menuPath.empty() &&
                    !isOwnedByPackaged(contextMenuItems_, [&](const ContextMenuRegistration& e) {
                        return e.target == reg.target &&
                               (e.id == reg.id || e.menuPath == reg.menuPath);
                    })) {
                    contextMenuItems_.push_back(std::move(reg));
                }
            }
        }
    }

    // RealScript-GamePack stores both unsuffixed memberName and memberName#arity in memberAttributes_;
    // collect unsuffixed keys so we do not register duplicate MenuItem/ToolbarButton/ContextMenu entries.
    std::set<std::pair<std::string, std::string>> unsuffixedMembers;
    for (const auto& memberMeta : snap.members) {
        if (memberMeta.memberName.find('#') == std::string::npos) {
            unsuffixedMembers.emplace(memberMeta.canonicalTypeName, memberMeta.memberName);
        }
    }

    for (const auto& memberMeta : snap.members) {
        std::string resolvedMemberName = memberMeta.memberName;
        if (const std::size_t hashPos = resolvedMemberName.find('#'); hashPos != std::string::npos) {
            resolvedMemberName = resolvedMemberName.substr(0u, hashPos);
            if (unsuffixedMembers.count({memberMeta.canonicalTypeName, resolvedMemberName}) > 0u) {
                continue;
            }
        }
        for (const auto& attr : memberMeta.attributes) {
            const std::string normName = StripAttributeTail(attr.name);
            if (normName == "MenuItem") {
                if (!hasPerm("ui.menu")) { warnPerm(normName, "ui.menu"); continue; }
                MenuItemRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = memberMeta.canonicalTypeName;
                reg.methodName = resolvedMemberName;
                reg.menuPath = ExtractAttrString(attr, {"path", "menuPath", "0", "arg0"}, true);
                reg.shortcut = ExtractAttrString(attr, {"shortcut"}, false);
                reg.priority = ExtractAttrInt(attr, "priority", 0);
                if (!reg.menuPath.empty() &&
                    !isOwnedByPackaged(menuItems_, [&](const MenuItemRegistration& e) {
                        return e.menuPath == reg.menuPath;
                    })) {
                    menuItems_.push_back(std::move(reg));
                }
            } else if (normName == "ToolbarButton") {
                if (!hasPerm("ui.menu")) { warnPerm(normName, "ui.menu"); continue; }
                ToolbarButtonRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = memberMeta.canonicalTypeName;
                reg.methodName = resolvedMemberName;
                reg.id = ExtractAttrString(attr, {"id", "0", "arg0"}, true);
                reg.label = ExtractAttrString(attr, {"label", "text", "title", "1", "arg1"}, false);
                if (reg.label.empty()) reg.label = reg.id;
                reg.tooltip = ExtractAttrString(attr, {"tooltip", "tip"}, false);
                reg.icon = ExtractAttrString(attr, {"icon"}, false);
                reg.priority = ExtractAttrInt(attr, "priority", 0);
                if (!reg.id.empty() &&
                    !isOwnedByPackaged(toolbarButtons_, [&](const ToolbarButtonRegistration& e) {
                        return e.id == reg.id;
                    })) {
                    toolbarButtons_.push_back(std::move(reg));
                }
            } else if (normName == "ContextMenu") {
                if (!hasPerm("ui.menu")) { warnPerm(normName, "ui.menu"); continue; }
                ContextMenuRegistration reg{};
                reg.pluginId = pid;
                reg.canonicalTypeName = memberMeta.canonicalTypeName;
                reg.methodName = resolvedMemberName;
                reg.id = ExtractAttrString(attr, {"id", "0", "arg0"}, false);
                reg.target = NormalizeContextTarget(ExtractAttrString(attr, {"target"}, false));
                reg.label = ExtractAttrString(attr, {"label", "text", "title"}, false);
                reg.menuPath = ExtractAttrString(attr, {"path", "menuPath"}, false);
                if (reg.menuPath.empty()) reg.menuPath = !reg.label.empty() ? reg.label : reg.id;
                if (reg.label.empty()) reg.label = reg.menuPath;
                if (reg.id.empty()) reg.id = reg.menuPath;
                reg.shortcut = ExtractAttrString(attr, {"shortcut"}, false);
                reg.priority = ExtractAttrInt(attr, "priority", 0);
                if (!reg.menuPath.empty() &&
                    !isOwnedByPackaged(contextMenuItems_, [&](const ContextMenuRegistration& e) {
                        return e.target == reg.target &&
                               (e.id == reg.id || e.menuPath == reg.menuPath);
                    })) {
                    contextMenuItems_.push_back(std::move(reg));
                }
            }
        }
    }

    // Discover conventional lifecycle hook methods on all user classes in this plugin's program
    if (plugin.program.valid() && plugin.program.program() && plugin.runtime) {
        static constexpr std::string_view kLifecycleNames[] = {
            "OnPluginLoad",
            "OnPluginUnload",
            "OnSelectionChanged",
            "OnSceneSaved",
            "OnBeforePlay",
            "BeforePlay",
            "OnAfterPlay",
            "AfterPlay",
            "OnAfterHotReload",
            "AfterHotReload",
            "OnAssetImported",
        };
        for (const auto& mod : plugin.program.program()->modules()) {
            if (mod.name.rfind("Aero.", 0) == 0 || mod.name.rfind("RealScript.", 0) == 0) {
                continue;
            }
            for (const auto& ts : mod.types) {
                const std::string cName = realscript::semantic::canonicalTypeName(ts);
                const auto typeOpt = plugin.runtime->findType(cName);
                if (!typeOpt.has_value()) continue;
                for (const auto mName : kLifecycleNames) {
                    std::size_t arity = 0u;
                    const auto evOpt = MatchLifecycleMethod(mName, arity);
                    if (!evOpt.has_value()) continue;
                    std::size_t foundArity = arity;
                    auto methOpt = plugin.runtime->findMethod(*typeOpt, std::string(mName), arity);
                    if (!methOpt.has_value() && arity == 1u) {
                        methOpt = plugin.runtime->findMethod(*typeOpt, std::string(mName), 0u);
                        foundArity = 0u;
                    }
                    if (methOpt.has_value()) {
                        LifecycleListenerRegistration lr{};
                        lr.pluginId = pid;
                        lr.canonicalTypeName = cName;
                        lr.event = *evOpt;
                        lr.methodName = std::string(mName);
                        lr.arity = foundArity;
                        lifecycleListeners_.push_back(std::move(lr));
                    }
                }
            }
        }
    }

    SortAllRegistrations();
    return true;
}

void EditorPluginRegistry::RemovePluginRegistrations(std::string_view pluginId) {
    auto eraseById = [pluginId](auto& vec) {
        vec.erase(
            std::remove_if(vec.begin(), vec.end(),
                [pluginId](const auto& item) { return item.pluginId == pluginId; }),
            vec.end());
    };
    eraseById(customEditors_);
    eraseById(menuItems_);
    eraseById(toolbarButtons_);
    eraseById(contextMenuItems_);
    eraseById(editorPanes_);
    eraseById(propertyDrawers_);
    eraseById(sceneGizmos_);
    eraseById(assetImporters_);
    eraseById(lifecycleListeners_);
}

void EditorPluginRegistry::SortAllRegistrations() {
    std::sort(customEditors_.begin(), customEditors_.end(), [](const CustomEditorRegistration& a, const CustomEditorRegistration& b) {
        if (a.targetTypeName != b.targetTypeName) return a.targetTypeName < b.targetTypeName;
        return a.pluginId < b.pluginId;
    });
    std::sort(menuItems_.begin(), menuItems_.end(), [](const MenuItemRegistration& a, const MenuItemRegistration& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        if (a.menuPath != b.menuPath) return a.menuPath < b.menuPath;
        return a.pluginId < b.pluginId;
    });
    std::sort(toolbarButtons_.begin(), toolbarButtons_.end(), [](const ToolbarButtonRegistration& a, const ToolbarButtonRegistration& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        return a.id < b.id;
    });
    std::sort(contextMenuItems_.begin(), contextMenuItems_.end(), [](const ContextMenuRegistration& a, const ContextMenuRegistration& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        if (a.target != b.target) return a.target < b.target;
        return a.menuPath < b.menuPath;
    });
    std::sort(editorPanes_.begin(), editorPanes_.end(), [](const EditorPaneRegistration& a, const EditorPaneRegistration& b) {
        return a.paneId < b.paneId;
    });
    std::sort(propertyDrawers_.begin(), propertyDrawers_.end(), [](const PropertyDrawerRegistration& a, const PropertyDrawerRegistration& b) {
        return a.drawerName < b.drawerName;
    });
    std::sort(assetImporters_.begin(), assetImporters_.end(), [](const AssetImporterRegistration& a, const AssetImporterRegistration& b) {
        if (a.extension != b.extension) return a.extension < b.extension;
        if (a.priority != b.priority) return a.priority < b.priority;
        return a.pluginId < b.pluginId;
    });
}

void EditorPluginRegistry::UpsertSummary(PluginSummary summary) {
    for (auto& existing : summaries_) {
        if (existing.manifest.id == summary.manifest.id) {
            existing = std::move(summary);
            return;
        }
    }
    summaries_.push_back(std::move(summary));
}

bool EditorPluginRegistry::LoadFromProgram(
    const realscript::game::GameProgram& program,
    const realscript::game::ScriptMetadataRegistry& metadata,
    std::string* outError) {
    Clear();
    if (!program.valid()) {
        if (outError) *outError = "Cannot load editor plugins: invalid GameProgram";
        return false;
    }

    auto pkg = std::make_unique<LoadedPlugin>();
    pkg->manifest.id = "__legacy_inline__";
    pkg->manifest.name = "Legacy Inline Plugins";
    pkg->manifest.isLegacyScript = true;
    pkg->manifest.instructionBudget = instructionBudget_;
    pkg->manifest.rootDir = projectRootDir_;
    pkg->manifest.permissions = {
        "scene.read", "scene.write", "assets.read",
        "ui.dock", "ui.menu", "viewport.gizmo", "prefs.rw", "importer"
    };
    pkg->hostCtx = std::make_shared<PluginHostContext>();
    pkg->hostCtx->pluginId = pkg->manifest.id;
    pkg->hostCtx->manifest = pkg->manifest;
    pkg->hostCtx->projectRoot = projectRootDir_;
    pkg->hostCtx->callbacks = &hostCallbacks_;
    pkg->program = program;
    pkg->runtime = std::make_unique<realscript::game::ScriptRuntime>(pkg->program);

    std::vector<std::string> warnings;
    (void)ExtractAndRegisterPluginMetadata(*pkg, metadata, &warnings);
    const std::string pid = pkg->manifest.id;
    PluginSummary sum{pkg->manifest, PluginStatus::Loaded, "Loaded", warnings};
    loadedPlugins_.push_back(std::move(pkg));
    UpsertSummary(std::move(sum));

    (void)DispatchLifecycleEvent(PluginLifecycleEvent::OnPluginLoad, {}, pid);
    return true;
}

bool EditorPluginRegistry::CompileAndLoadPlugins(
    const std::vector<realscript::compiler::SourceFile>& pluginSources,
    std::vector<std::string>* outDiagnostics) {
    if (outDiagnostics) outDiagnostics->clear();
    Clear();

    PluginManifest legacyManifest{};
    legacyManifest.id = "__legacy_inline__";
    legacyManifest.name = "Legacy Inline Plugins";
    legacyManifest.isLegacyScript = true;
    legacyManifest.instructionBudget = instructionBudget_;
    legacyManifest.rootDir = projectRootDir_;
    legacyManifest.permissions = {
        "scene.read", "scene.write", "assets.read",
        "ui.dock", "ui.menu", "viewport.gizmo", "prefs.rw", "importer"
    };

    return LoadPluginPackage(legacyManifest, pluginSources, outDiagnostics);
}

bool EditorPluginRegistry::LoadPluginPackage(
    const PluginManifest& manifest,
    const std::vector<realscript::compiler::SourceFile>& sources,
    std::vector<std::string>* outDiagnostics) {
    if (manifest.id.empty()) {
        if (outDiagnostics) outDiagnostics->push_back("Cannot load plugin with empty id");
        return false;
    }

    // Thoroughly unregister prior version if already present
    (void)UnloadPlugin(manifest.id, true);

    if (!manifest.enabled) {
        UpsertSummary(PluginSummary{manifest, PluginStatus::Disabled, "Disabled in manifest", {}});
        return true;
    }

    // Layer 1: Static AST + token security guard (reject forbidden system/process/native imports & symbols)
    std::vector<std::string> violations;
    if (!ValidatePluginSourcesStatic(sources, &violations)) {
        for (const auto& v : violations) {
            logs_.push_back(v);
            if (outDiagnostics) outDiagnostics->push_back(v);
        }
        UpsertSummary(PluginSummary{manifest, PluginStatus::SandboxRejected, "Rejected by static security guard", violations});
        return false;
    }

    auto pkg = std::make_unique<LoadedPlugin>();
    pkg->manifest = manifest;
    if (pkg->manifest.instructionBudget == 0u) {
        pkg->manifest.instructionBudget = instructionBudget_;
    }
    pkg->hostCtx = std::make_shared<PluginHostContext>();
    pkg->hostCtx->pluginId = pkg->manifest.id;
    pkg->hostCtx->manifest = pkg->manifest;
    pkg->hostCtx->projectRoot = projectRootDir_;
    pkg->hostCtx->callbacks = &hostCallbacks_;

    BindPluginSdk(*pkg);

    realscript::game::GameScriptCompiler compiler(*pkg->ownedApi);
    const auto compiled = compiler.compile(sources);
    std::vector<std::string> diags;
    for (const auto& d : compiled.diagnostics.items()) {
        const std::string line = "[" + d.code + "] " + d.message;
        diags.push_back(line);
        if (outDiagnostics) outDiagnostics->push_back(line);
    }
    if (!compiled.succeeded()) {
        UpsertSummary(PluginSummary{manifest, PluginStatus::CompileError, "Compilation failed", diags});
        return false;
    }

    pkg->program = compiled.program;
    pkg->runtime = std::make_unique<realscript::game::ScriptRuntime>(pkg->program);

    realscript::game::ScriptMetadataRegistry metadata;
    metadata.populateFromProgram(pkg->program);

    std::vector<std::string> warnings;
    (void)ExtractAndRegisterPluginMetadata(*pkg, metadata, &warnings);
    for (const auto& w : warnings) {
        diags.push_back(w);
        if (outDiagnostics) outDiagnostics->push_back(w);
    }

    const std::string pid = pkg->manifest.id;
    loadedPlugins_.push_back(std::move(pkg));

    // Layer 4: Execute OnPluginLoad under instruction budget & rollback entire plugin if OnPluginLoad traps/fails!
    decltype(lifecycleListeners_) loadListeners;
    for (const auto& lr : lifecycleListeners_) {
        if (lr.pluginId == pid && lr.event == PluginLifecycleEvent::OnPluginLoad) {
            loadListeners.push_back(lr);
        }
    }
    for (const auto& lr : loadListeners) {
        LoadedPlugin* lp = FindLoadedPluginMutable(pid);
        if (!lp) break;
        const auto res = InvokePluginMethodSandboxed(
            *lp,
            lr.canonicalTypeName,
            lr.methodName,
            {},
            lp->manifest.instructionBudget,
            true,
            false,
            nullptr,
            "Plugin Load: " + pid);
        if (!res.succeeded) {
            if (outDiagnostics) {
                outDiagnostics->push_back("OnPluginLoad trapped for '" + pid + "': " + res.error);
            }
            (void)UnloadPlugin(pid, false);
            diags.push_back("OnPluginLoad failed: " + res.error);
            UpsertSummary(PluginSummary{manifest, PluginStatus::LoadTrapped, "OnPluginLoad trapped / failed", diags});
            return false;
        }
    }

    UpsertSummary(PluginSummary{manifest, PluginStatus::Loaded, "Loaded", diags});
    return true;
}

bool EditorPluginRegistry::UnloadPlugin(std::string_view pluginId, bool invokeUnloadLifecycle) {
    LoadedPlugin* existing = FindLoadedPluginMutable(pluginId);
    const std::string pidStr(pluginId);
    if (!existing) {
        RemovePluginRegistrations(pluginId);
        return false;
    }

    if (invokeUnloadLifecycle && lifecycleDepth_ == 0) {
        (void)DispatchLifecycleEvent(PluginLifecycleEvent::OnPluginUnload, {}, pluginId);
    }

    RemovePluginRegistrations(pluginId);

    loadedPlugins_.erase(
        std::remove_if(loadedPlugins_.begin(), loadedPlugins_.end(),
            [&](const std::unique_ptr<LoadedPlugin>& p) { return p && p->manifest.id == pidStr; }),
        loadedPlugins_.end());

    return true;
}

bool EditorPluginRegistry::ScanAndLoadPlugins(
    const std::filesystem::path& studioRoot,
    const std::filesystem::path& projectRoot,
    const std::vector<realscript::compiler::SourceFile>& legacySources,
    std::vector<std::string>* outDiagnostics) {
    if (outDiagnostics) outDiagnostics->clear();
    studioRootDir_ = studioRoot;
    projectRootDir_ = projectRoot;
    Clear();

    struct DiscoveredPkg {
        PluginManifest manifest;
    };
    std::vector<DiscoveredPkg> orderedPackages;
    std::unordered_map<std::string, std::size_t> idToIndex;

    auto scanRootPlugins = [&](const std::filesystem::path& rootDir, bool isGlobal) {
        if (rootDir.empty()) return;
        const std::filesystem::path pluginsDir = rootDir / "plugins";
        std::error_code ec;
        if (!std::filesystem::exists(pluginsDir, ec) || !std::filesystem::is_directory(pluginsDir, ec)) {
            return;
        }
        std::vector<std::filesystem::path> subdirs;
        for (const auto& entry : std::filesystem::directory_iterator(pluginsDir, ec)) {
            if (entry.is_directory(ec)) {
                subdirs.push_back(entry.path());
            }
        }
        std::sort(subdirs.begin(), subdirs.end());

        for (const auto& dir : subdirs) {
            const std::filesystem::path manifestPath = dir / "plugin.json";
            if (!std::filesystem::exists(manifestPath, ec) || !std::filesystem::is_regular_file(manifestPath, ec)) {
                continue;
            }
            const std::string jsonText = ReadUtf8File(manifestPath);
            PluginManifest manifest{};
            std::string parseErr;
            std::vector<std::string> warnings;
            if (!ParsePluginManifestJson(jsonText, dir, isGlobal, instructionBudget_, manifest, parseErr, &warnings)) {
                if (outDiagnostics) outDiagnostics->push_back(parseErr);
                PluginManifest failed{};
                failed.id = dir.filename().string();
                failed.name = failed.id;
                failed.rootDir = dir;
                failed.manifestPath = manifestPath;
                failed.isGlobal = isGlobal;
                UpsertSummary(PluginSummary{failed, PluginStatus::CompileError, parseErr, {parseErr}});
                continue;
            }
            for (const auto& w : warnings) {
                logs_.push_back(w);
                if (outDiagnostics) outDiagnostics->push_back(w);
            }
            const auto it = idToIndex.find(manifest.id);
            if (it != idToIndex.end()) {
                // Project manifest overrides global manifest by id
                if (outDiagnostics) {
                    outDiagnostics->push_back("Plugin '" + manifest.id + "' overridden by project manifest");
                }
                orderedPackages[it->second].manifest = std::move(manifest);
            } else {
                idToIndex[manifest.id] = orderedPackages.size();
                orderedPackages.push_back(DiscoveredPkg{std::move(manifest)});
            }
        }
    };

    scanRootPlugins(studioRootDir_, true);
    scanRootPlugins(projectRootDir_, false);

    bool allOk = true;
    for (auto& dp : orderedPackages) {
        PluginManifest& m = dp.manifest;
        if (!m.enabled) {
            UpsertSummary(PluginSummary{m, PluginStatus::Disabled, "Disabled in plugin.json", {}});
            continue;
        }

        std::vector<realscript::compiler::SourceFile> pkgSources;
        std::error_code ec;
        if (m.scripts.empty()) {
            // Auto-discover .rs files inside plugin root (rejecting symlinks & escapes)
            std::vector<std::filesystem::path> foundRs;
            for (std::filesystem::recursive_directory_iterator it(m.rootDir, ec), end; it != end; it.increment(ec)) {
                if (ec) break;
                if (it->is_symlink(ec)) continue;
                if (it->is_regular_file(ec) && ToLowerAscii(it->path().extension().string()) == ".rs") {
                    std::filesystem::path safeAbs;
                    std::string safeErr;
                    if (ResolveSandboxedPath(m.rootDir, it->path().generic_u8string(), safeAbs, safeErr, false)) {
                        foundRs.push_back(safeAbs);
                    }
                }
            }
            std::sort(foundRs.begin(), foundRs.end());
            for (const auto& rsPath : foundRs) {
                pkgSources.push_back(realscript::compiler::SourceFile{
                    rsPath.generic_string(),
                    ReadUtf8File(rsPath)});
            }
        } else {
            bool pathOk = true;
            for (const auto& rel : m.scripts) {
                std::filesystem::path absPath;
                std::string pathErr;
                if (!ResolveSandboxedPath(m.rootDir, rel, absPath, pathErr, false) ||
                    !std::filesystem::exists(absPath, ec)) {
                    const std::string msg = "Plugin '" + m.id + "' missing/unsafe script '" + rel + "'";
                    if (outDiagnostics) outDiagnostics->push_back(msg);
                    UpsertSummary(PluginSummary{m, PluginStatus::SandboxRejected, msg, {msg}});
                    pathOk = false;
                    allOk = false;
                    break;
                }
                pkgSources.push_back(realscript::compiler::SourceFile{
                    absPath.generic_string(),
                    ReadUtf8File(absPath)});
            }
            if (!pathOk) continue;
        }

        if (pkgSources.empty()) {
            const std::string msg = "Plugin '" + m.id + "' has no .rs sources";
            if (outDiagnostics) outDiagnostics->push_back(msg);
            UpsertSummary(PluginSummary{m, PluginStatus::CompileError, msg, {msg}});
            allOk = false;
            continue;
        }

        std::vector<std::string> pkgDiags;
        if (!LoadPluginPackage(m, pkgSources, &pkgDiags)) {
            allOk = false;
        }
        if (outDiagnostics) {
            outDiagnostics->insert(outDiagnostics->end(), pkgDiags.begin(), pkgDiags.end());
        }
    }

    if (!legacySources.empty()) {
        PluginManifest legacy{};
        legacy.id = "__project_legacy_scripts__";
        legacy.name = "Project Legacy Scripts";
        legacy.rootDir = projectRootDir_;
        legacy.isLegacyScript = true;
        legacy.instructionBudget = instructionBudget_;
        legacy.permissions = {
            "scene.read", "scene.write", "assets.read",
            "ui.dock", "ui.menu", "viewport.gizmo", "prefs.rw", "importer"
        };
        std::vector<std::string> legDiags;
        if (!LoadPluginPackage(legacy, legacySources, &legDiags)) {
            allOk = false;
        }
        if (outDiagnostics) {
            outDiagnostics->insert(outDiagnostics->end(), legDiags.begin(), legDiags.end());
        }
    }

    return allOk;
}

bool EditorPluginRegistry::ReloadPlugin(std::string_view pluginId, std::vector<std::string>* outDiagnostics) {
    if (outDiagnostics) outDiagnostics->clear();
    const PluginSummary* sum = FindPluginSummary(pluginId);
    if (!sum) {
        if (outDiagnostics) outDiagnostics->push_back("Plugin not found for reload: " + std::string(pluginId));
        return false;
    }

    PluginManifest manifest = sum->manifest;
    const bool isGlobal = manifest.isGlobal;
    const std::filesystem::path dir = manifest.rootDir;
    std::error_code ec;
    if (!manifest.isLegacyScript && std::filesystem::exists(dir / "plugin.json", ec)) {
        std::string err;
        std::vector<std::string> warnings;
        if (!ParsePluginManifestJson(ReadUtf8File(dir / "plugin.json"), dir, isGlobal, instructionBudget_, manifest, err, &warnings)) {
            (void)UnloadPlugin(pluginId, true);
            if (outDiagnostics) outDiagnostics->push_back(err);
            UpsertSummary(PluginSummary{manifest, PluginStatus::CompileError, err, {err}});
            return false;
        }
    }

    if (!manifest.enabled) {
        (void)UnloadPlugin(pluginId, true);
        UpsertSummary(PluginSummary{manifest, PluginStatus::Disabled, "Disabled in plugin.json", {}});
        return true;
    }

    std::vector<realscript::compiler::SourceFile> sources;
    if (manifest.scripts.empty() && !dir.empty()) {
        std::vector<std::filesystem::path> foundRs;
        for (std::filesystem::recursive_directory_iterator it(dir, ec), end; it != end; it.increment(ec)) {
            if (ec) break;
            if (it->is_symlink(ec)) continue;
            if (it->is_regular_file(ec) && ToLowerAscii(it->path().extension().string()) == ".rs") {
                std::filesystem::path safeAbs;
                std::string safeErr;
                if (ResolveSandboxedPath(dir, it->path().generic_u8string(), safeAbs, safeErr, false)) {
                    foundRs.push_back(safeAbs);
                }
            }
        }
        std::sort(foundRs.begin(), foundRs.end());
        for (const auto& rsPath : foundRs) {
            sources.push_back(realscript::compiler::SourceFile{rsPath.generic_string(), ReadUtf8File(rsPath)});
        }
    } else {
        for (const auto& rel : manifest.scripts) {
            std::filesystem::path absPath;
            std::string pathErr;
            if (!ResolveSandboxedPath(dir, rel, absPath, pathErr, false) || !std::filesystem::exists(absPath, ec)) {
                (void)UnloadPlugin(pluginId, true);
                const std::string msg = "Plugin '" + manifest.id + "' missing/unsafe script '" + rel + "'";
                if (outDiagnostics) outDiagnostics->push_back(msg);
                UpsertSummary(PluginSummary{manifest, PluginStatus::SandboxRejected, msg, {msg}});
                return false;
            }
            sources.push_back(realscript::compiler::SourceFile{absPath.generic_string(), ReadUtf8File(absPath)});
        }
    }

    if (!LoadPluginPackage(manifest, sources, outDiagnostics)) {
        return false;
    }
    (void)DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterHotReload, {}, manifest.id);
    return true;
}

bool EditorPluginRegistry::ReloadAllPlugins(
    const std::vector<realscript::compiler::SourceFile>& legacySources,
    std::vector<std::string>* outDiagnostics) {
    const bool ok = ScanAndLoadPlugins(studioRootDir_, projectRootDir_, legacySources, outDiagnostics);
    (void)DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterHotReload, {});
    return ok;
}

bool EditorPluginRegistry::SetPluginEnabled(
    std::string_view pluginId,
    bool enabled,
    std::vector<std::string>* outDiagnostics) {
    PluginSummary* target = nullptr;
    for (auto& s : summaries_) {
        if (s.manifest.id == pluginId) {
            target = &s;
            break;
        }
    }
    if (!target) return false;
    target->manifest.enabled = enabled;
    if (!enabled) {
        (void)UnloadPlugin(pluginId, true);
        target->status = PluginStatus::Disabled;
        target->statusMessage = "Disabled";
        return true;
    }
    return ReloadPlugin(pluginId, outDiagnostics);
}

const PluginSummary* EditorPluginRegistry::FindPluginSummary(std::string_view pluginId) const noexcept {
    for (const auto& s : summaries_) {
        if (s.manifest.id == pluginId) return &s;
    }
    return nullptr;
}

bool EditorPluginRegistry::IsPluginLoaded(std::string_view pluginId) const noexcept {
    return FindLoadedPlugin(pluginId) != nullptr;
}

std::filesystem::path EditorPluginRegistry::PluginRootForId(std::string_view pluginId) const {
    if (const auto* lp = FindLoadedPlugin(pluginId)) return lp->manifest.rootDir;
    if (const auto* sum = FindPluginSummary(pluginId)) return sum->manifest.rootDir;
    return {};
}

EditorPluginRegistry::LoadedPlugin* EditorPluginRegistry::FindLoadedPluginMutable(std::string_view pluginId) noexcept {
    for (auto& p : loadedPlugins_) {
        if (p && p->manifest.id == pluginId) return p.get();
    }
    return nullptr;
}

const EditorPluginRegistry::LoadedPlugin* EditorPluginRegistry::FindLoadedPlugin(std::string_view pluginId) const noexcept {
    for (const auto& p : loadedPlugins_) {
        if (p && p->manifest.id == pluginId) return p.get();
    }
    return nullptr;
}

const CustomEditorRegistration* EditorPluginRegistry::FindCustomEditorForTarget(
    std::string_view targetTypeName) const noexcept {
    for (const auto& reg : customEditors_) {
        if (reg.targetTypeName == targetTypeName) return &reg;
    }
    return nullptr;
}

const MenuItemRegistration* EditorPluginRegistry::FindMenuItem(
    std::string_view menuPath) const noexcept {
    for (const auto& reg : menuItems_) {
        if (reg.menuPath == menuPath) return &reg;
    }
    return nullptr;
}

const ToolbarButtonRegistration* EditorPluginRegistry::FindToolbarButton(
    std::string_view id) const noexcept {
    for (const auto& reg : toolbarButtons_) {
        if (reg.id == id) return &reg;
    }
    for (const auto& reg : toolbarButtons_) {
        if (reg.label == id) return &reg;
    }
    return nullptr;
}

const ContextMenuRegistration* EditorPluginRegistry::FindContextMenuItem(
    std::string_view targetAndOrId) const noexcept {
    const std::size_t bar = targetAndOrId.find('|');
    if (bar != std::string_view::npos) {
        const std::string normTarget = NormalizeContextTarget(targetAndOrId.substr(0, bar));
        const std::string_view key = targetAndOrId.substr(bar + 1u);
        for (const auto& reg : contextMenuItems_) {
            if ((reg.target == normTarget || reg.target == "All") &&
                (reg.id == key || reg.menuPath == key || reg.label == key)) {
                return &reg;
            }
        }
    }
    for (const auto& reg : contextMenuItems_) {
        if (reg.id == targetAndOrId || reg.menuPath == targetAndOrId || reg.label == targetAndOrId) {
            return &reg;
        }
    }
    return nullptr;
}

const EditorPaneRegistration* EditorPluginRegistry::FindEditorPane(
    std::string_view paneId) const noexcept {
    for (const auto& reg : editorPanes_) {
        if (reg.paneId == paneId) return &reg;
    }
    return nullptr;
}

const PropertyDrawerRegistration* EditorPluginRegistry::FindPropertyDrawer(
    std::string_view drawerName) const noexcept {
    for (const auto& reg : propertyDrawers_) {
        if (reg.drawerName == drawerName) return &reg;
    }
    return nullptr;
}

const AssetImporterRegistration* EditorPluginRegistry::FindAssetImporterForExtension(
    std::string_view ext) const noexcept {
    std::string norm = ToLowerAscii(TrimAscii(ext));
    if (!norm.empty() && norm.front() != '.') norm.insert(norm.begin(), '.');
    for (const auto& reg : assetImporters_) {
        if (reg.extension == norm) return &reg;
    }
    return nullptr;
}

PluginExecutionResult EditorPluginRegistry::InvokePluginMethodSandboxed(
    LoadedPlugin& plugin,
    const std::string& canonicalTypeName,
    const std::string& methodName,
    const std::vector<realscript::runtime::Value>& args,
    std::uint64_t budget,
    bool wrapTransaction,
    bool readOnlyRenderPass,
    StudioGizmoDrawList* gizmoDrawList,
    std::string_view transactionDesc) {
    PluginExecutionResult res{};
    res.pluginId = plugin.manifest.id;

    if (!plugin.runtime || !plugin.hostCtx) {
        res.error = "Plugin '" + plugin.manifest.id + "' has no loaded runtime";
        return res;
    }

    const auto typeOpt = plugin.runtime->findType(canonicalTypeName);
    if (!typeOpt.has_value()) {
        res.error = "Plugin type not found: " + canonicalTypeName;
        return res;
    }

    const auto methodOpt = plugin.runtime->findMethod(*typeOpt, methodName, args.size());
    if (!methodOpt.has_value()) {
        res.error = "Plugin method not found: " + canonicalTypeName + "::" + methodName +
                    " (arity " + std::to_string(args.size()) + ")";
        return res;
    }

    realscript::runtime::ExecutionOptions opts{};
    opts.limits.instructionBudget = budget > 0u
        ? budget
        : (plugin.manifest.instructionBudget > 0u ? plugin.manifest.instructionBudget : instructionBudget_);
    opts.limits.recursionLimit = 128u;
    opts.enforceCapabilities = true;
    opts.grantedCapabilities = plugin.manifest.permissions;
    opts.determinism.enforceCapabilities = true;
    opts.determinism.grantedCapabilities = plugin.manifest.permissions;

    plugin.hostCtx->projectRoot = projectRootDir_;
    plugin.hostCtx->callbacks = &hostCallbacks_;
    plugin.hostCtx->gizmoDrawList = gizmoDrawList;
    plugin.hostCtx->gizmoColor = {1.0f, 0.9f, 0.2f, 1.0f};
    plugin.hostCtx->readOnlyRenderPass = readOnlyRenderPass;
    plugin.hostCtx->sandboxViolation = false;
    plugin.hostCtx->permissionDenied = false;
    plugin.hostCtx->sandboxError.clear();

    std::vector<std::string> callLogs;
    ScopedPluginLogSink logScope(&callLogs);
    ScopedPluginHostCtx ctxScope(plugin.hostCtx.get());

    const bool useScope = wrapTransaction && hostCallbacks_.beginTransactionScope && hostCallbacks_.endTransactionScope;
    if (useScope) {
        hostCallbacks_.beginTransactionScope();
    }

    realscript::runtime::ExecutionResult execRes{};
    if (!methodOpt->instance()) {
        execRes = plugin.runtime->invokeStatic(*methodOpt, args, opts);
    } else {
        realscript::runtime::RuntimeError ctorErr{};
        auto instance = plugin.runtime->createObject(*typeOpt, {}, ctorErr, opts);
        if (!instance.has_value()) {
            execRes.succeeded = false;
            execRes.error = ctorErr;
        } else {
            execRes = plugin.runtime->invoke(*instance, *methodOpt, args, opts);
        }
    }

    plugin.hostCtx->gizmoDrawList = nullptr;
    plugin.hostCtx->readOnlyRenderPass = false;

    res.logs = callLogs;
    logs_.insert(logs_.end(), callLogs.begin(), callLogs.end());

    const bool hostViolated = plugin.hostCtx->sandboxViolation || plugin.hostCtx->permissionDenied;
    const bool ok = execRes.succeeded && !hostViolated;

    if (useScope) {
        const std::string desc = transactionDesc.empty()
            ? ("Plugin: " + plugin.manifest.id + " (" + methodName + ")")
            : std::string(transactionDesc);
        const bool hadRolledBackOrCommitted = hostCallbacks_.endTransactionScope(desc, ok);
        if (!ok && hadRolledBackOrCommitted) {
            res.rolledBack = true;
        }
    }

    if (!ok) {
        res.budgetExceeded = (execRes.error.code == realscript::runtime::ErrorCode::InstructionBudgetExceeded);
        res.permissionDenied = plugin.hostCtx->permissionDenied ||
                               (execRes.error.code == realscript::runtime::ErrorCode::CapabilityDenied);
        res.sandboxViolation = plugin.hostCtx->sandboxViolation;
        if (hostViolated && !plugin.hostCtx->sandboxError.empty()) {
            res.error = plugin.hostCtx->sandboxError;
        } else {
            res.error = execRes.error.message;
        }
        return res;
    }

    res.returnValueText = FormatPluginValue(execRes.value, plugin.runtime->heap().get());
    res.succeeded = true;
    return res;
}

PluginExecutionResult EditorPluginRegistry::ExecuteMenuItem(
    std::string_view menuPath,
    std::optional<std::uint64_t> overrideBudget) {
    const MenuItemRegistration* item = FindMenuItem(menuPath);
    if (!item) {
        PluginExecutionResult res{};
        res.error = "MenuItem not registered: " + std::string(menuPath);
        return res;
    }
    LoadedPlugin* pkg = FindLoadedPluginMutable(item->pluginId);
    if (!pkg) {
        PluginExecutionResult res{};
        res.error = "Plugin not loaded: " + item->pluginId;
        return res;
    }
    return InvokePluginMethodSandboxed(
        *pkg,
        item->canonicalTypeName,
        item->methodName,
        {},
        overrideBudget.value_or(0u),
        true,
        false,
        nullptr,
        "Plugin Menu: " + item->menuPath);
}

PluginExecutionResult EditorPluginRegistry::ExecuteToolbarButton(
    std::string_view buttonId,
    std::optional<std::uint64_t> overrideBudget) {
    const ToolbarButtonRegistration* btn = FindToolbarButton(buttonId);
    if (!btn) {
        PluginExecutionResult res{};
        res.error = "ToolbarButton not registered: " + std::string(buttonId);
        return res;
    }
    LoadedPlugin* pkg = FindLoadedPluginMutable(btn->pluginId);
    if (!pkg) {
        PluginExecutionResult res{};
        res.error = "Plugin not loaded: " + btn->pluginId;
        return res;
    }
    return InvokePluginMethodSandboxed(
        *pkg,
        btn->canonicalTypeName,
        btn->methodName,
        {},
        overrideBudget.value_or(0u),
        true,
        false,
        nullptr,
        "Plugin Toolbar: " + btn->id);
}

PluginExecutionResult EditorPluginRegistry::ExecuteContextMenuItem(
    std::string_view target,
    std::string_view idOrPath,
    const std::vector<realscript::runtime::Value>& args,
    std::optional<std::uint64_t> overrideBudget) {
    const ContextMenuRegistration* ctxItem = nullptr;
    if (!target.empty()) {
        ctxItem = FindContextMenuItem(std::string(target) + "|" + std::string(idOrPath));
    }
    if (!ctxItem) {
        ctxItem = FindContextMenuItem(idOrPath);
    }
    if (!ctxItem) {
        PluginExecutionResult res{};
        res.error = "ContextMenu item not registered: " + std::string(idOrPath);
        return res;
    }
    LoadedPlugin* pkg = FindLoadedPluginMutable(ctxItem->pluginId);
    if (!pkg) {
        PluginExecutionResult res{};
        res.error = "Plugin not loaded: " + ctxItem->pluginId;
        return res;
    }
    // Support 0-arg or 1-arg context menu callbacks seamlessly
    std::vector<realscript::runtime::Value> invokeArgs = args;
    if (const auto typeOpt = pkg->runtime->findType(ctxItem->canonicalTypeName)) {
        if (!pkg->runtime->findMethod(*typeOpt, ctxItem->methodName, invokeArgs.size()).has_value() &&
            !invokeArgs.empty() &&
            pkg->runtime->findMethod(*typeOpt, ctxItem->methodName, 0u).has_value()) {
            invokeArgs.clear();
        }
    }
    return InvokePluginMethodSandboxed(
        *pkg,
        ctxItem->canonicalTypeName,
        ctxItem->methodName,
        invokeArgs,
        overrideBudget.value_or(0u),
        true,
        false,
        nullptr,
        "Plugin ContextMenu: " + ctxItem->label);
}

PluginExecutionResult EditorPluginRegistry::InvokeCustomEditorHook(
    std::string_view targetTypeName,
    const std::string& hookMethodName,
    const std::vector<realscript::runtime::Value>& args,
    std::optional<std::uint64_t> overrideBudget) {
    const CustomEditorRegistration* editor = FindCustomEditorForTarget(targetTypeName);
    if (!editor) {
        PluginExecutionResult res{};
        res.error = "No CustomEditor registered for target: " + std::string(targetTypeName);
        return res;
    }
    LoadedPlugin* pkg = FindLoadedPluginMutable(editor->pluginId);
    if (!pkg) {
        PluginExecutionResult res{};
        res.error = "Plugin not loaded: " + editor->pluginId;
        return res;
    }
    const std::string method = hookMethodName.empty() ? editor->inspectorMethodName : hookMethodName;
    std::vector<realscript::runtime::Value> invokeArgs = args;
    if (const auto typeOpt = pkg->runtime->findType(editor->canonicalTypeName)) {
        if (!pkg->runtime->findMethod(*typeOpt, method, invokeArgs.size()).has_value() &&
            !invokeArgs.empty() &&
            pkg->runtime->findMethod(*typeOpt, method, 0u).has_value()) {
            invokeArgs.clear();
        }
    }
    return InvokePluginMethodSandboxed(
        *pkg,
        editor->canonicalTypeName,
        method,
        invokeArgs,
        overrideBudget.value_or(0u),
        true,
        false,
        nullptr,
        "Plugin CustomEditor: " + editor->targetTypeName);
}

PluginExecutionResult EditorPluginRegistry::InvokePropertyDrawerHook(
    std::string_view drawerName,
    const std::string& hookMethodName,
    const std::vector<realscript::runtime::Value>& args,
    std::optional<std::uint64_t> overrideBudget) {
    const PropertyDrawerRegistration* drawer = FindPropertyDrawer(drawerName);
    if (!drawer) {
        PluginExecutionResult res{};
        res.error = "No PropertyDrawer registered: " + std::string(drawerName);
        return res;
    }
    LoadedPlugin* pkg = FindLoadedPluginMutable(drawer->pluginId);
    if (!pkg) {
        PluginExecutionResult res{};
        res.error = "Plugin not loaded: " + drawer->pluginId;
        return res;
    }
    const std::string method = hookMethodName.empty() ? drawer->drawerMethodName : hookMethodName;
    std::vector<realscript::runtime::Value> invokeArgs = args;
    if (const auto typeOpt = pkg->runtime->findType(drawer->canonicalTypeName)) {
        while (!invokeArgs.empty() &&
               !pkg->runtime->findMethod(*typeOpt, method, invokeArgs.size()).has_value()) {
            invokeArgs.pop_back();
        }
    }
    return InvokePluginMethodSandboxed(
        *pkg,
        drawer->canonicalTypeName,
        method,
        invokeArgs,
        overrideBudget.value_or(0u),
        true,
        false,
        nullptr,
        "Plugin PropertyDrawer: " + drawer->drawerName);
}

PluginExecutionResult EditorPluginRegistry::InvokeEditorPaneHook(
    std::string_view paneId,
    const std::string& hookMethodName,
    const std::vector<realscript::runtime::Value>& args,
    std::optional<std::uint64_t> overrideBudget) {
    const EditorPaneRegistration* pane = FindEditorPane(paneId);
    if (!pane) {
        PluginExecutionResult res{};
        res.error = "No EditorPane registered with id: " + std::string(paneId);
        return res;
    }
    LoadedPlugin* pkg = FindLoadedPluginMutable(pane->pluginId);
    if (!pkg) {
        PluginExecutionResult res{};
        res.error = "Plugin not loaded: " + pane->pluginId;
        return res;
    }
    const std::string method = hookMethodName.empty() ? pane->hookMethodName : hookMethodName;
    return InvokePluginMethodSandboxed(
        *pkg,
        pane->canonicalTypeName,
        method,
        args,
        overrideBudget.value_or(0u),
        true,
        false,
        nullptr,
        "Plugin EditorPane: " + pane->paneId);
}

std::size_t EditorPluginRegistry::InvokeSceneGizmos(
    StudioGizmoDrawList& outGizmos,
    std::uint64_t primaryEntityId,
    const std::vector<std::string>& attachedScriptTypes) {
    std::size_t invoked = 0u;
    for (const auto& reg : sceneGizmos_) {
        const bool isGlobal = reg.targetTypeName.empty() || reg.targetTypeName == "*";
        bool matches = isGlobal;
        if (!matches) {
            for (const auto& st : attachedScriptTypes) {
                if (st == reg.targetTypeName) {
                    matches = true;
                    break;
                }
            }
        }
        if (!matches) continue;

        LoadedPlugin* pkg = FindLoadedPluginMutable(reg.pluginId);
        if (!pkg || !pkg->runtime) continue;
        const auto typeOpt = pkg->runtime->findType(reg.canonicalTypeName);
        if (!typeOpt.has_value()) continue;

        std::vector<realscript::runtime::Value> args;
        if (pkg->runtime->findMethod(*typeOpt, reg.gizmoMethodName, 1u).has_value()) {
            args.push_back(realscript::runtime::Value{static_cast<std::int64_t>(primaryEntityId)});
        }
        const auto res = InvokePluginMethodSandboxed(
            *pkg,
            reg.canonicalTypeName,
            reg.gizmoMethodName,
            args,
            0u,
            false,
            true,
            &outGizmos);
        if (res.succeeded) {
            ++invoked;
        }
    }
    return invoked;
}

PluginExecutionResult EditorPluginRegistry::InvokeSceneGizmoHandleHook(
    std::uint64_t pickId,
    double worldX,
    double worldY,
    double worldZ,
    int phase) {
    PluginExecutionResult lastRes{};
    const std::uint64_t localHandleId = pickId & 0x00000000FFFFFFFFULL;
    for (const auto& reg : sceneGizmos_) {
        LoadedPlugin* pkg = FindLoadedPluginMutable(reg.pluginId);
        if (!pkg || !pkg->runtime) continue;
        const auto typeOpt = pkg->runtime->findType(reg.canonicalTypeName);
        if (!typeOpt.has_value()) continue;
        if (!pkg->runtime->findMethod(*typeOpt, "OnSceneGuiHandle", 5u).has_value()) continue;

        std::vector<realscript::runtime::Value> args = {
            realscript::runtime::Value{static_cast<std::int64_t>(localHandleId)},
            realscript::runtime::Value{worldX},
            realscript::runtime::Value{worldY},
            realscript::runtime::Value{worldZ},
            realscript::runtime::Value{static_cast<std::int64_t>(phase)},
        };
        lastRes = InvokePluginMethodSandboxed(
            *pkg,
            reg.canonicalTypeName,
            "OnSceneGuiHandle",
            args,
            0u,
            true,
            false,
            nullptr,
            "Plugin SceneGizmo Handle");
        if (lastRes.succeeded) return lastRes;
    }
    return lastRes;
}

PluginExecutionResult EditorPluginRegistry::InvokeAssetImporter(
    std::string_view assetRelPath,
    std::optional<std::uint64_t> overrideBudget) {
    const std::string ext = std::filesystem::path(assetRelPath).extension().string();
    const AssetImporterRegistration* imp = FindAssetImporterForExtension(ext);
    if (!imp) {
        PluginExecutionResult res{};
        res.error = "No AssetImporter registered for extension: " + ext;
        return res;
    }
    LoadedPlugin* pkg = FindLoadedPluginMutable(imp->pluginId);
    if (!pkg) {
        PluginExecutionResult res{};
        res.error = "Plugin not loaded: " + imp->pluginId;
        return res;
    }

    std::vector<realscript::runtime::Value> args;
    if (const auto typeOpt = pkg->runtime->findType(imp->canonicalTypeName)) {
        if (pkg->runtime->findMethod(*typeOpt, imp->importerMethodName, 1u).has_value()) {
            args.push_back(realscript::runtime::Value{std::string(assetRelPath)});
        }
    }
    PluginExecutionResult res = InvokePluginMethodSandboxed(
        *pkg,
        imp->canonicalTypeName,
        imp->importerMethodName,
        args,
        overrideBudget.value_or(0u),
        true,
        false,
        nullptr,
        "Plugin AssetImporter: " + std::string(assetRelPath));
    if (res.succeeded && res.returnValueText == "false") {
        res.succeeded = false;
        res.error = "AssetImporter rejected asset: " + std::string(assetRelPath);
    }
    return res;
}

std::size_t EditorPluginRegistry::DispatchLifecycleEvent(
    PluginLifecycleEvent event,
    const std::vector<realscript::runtime::Value>& args,
    std::string_view onlyPluginId) {
    if (lifecycleDepth_ >= 4) {
        logs_.push_back("[Lifecycle] Re-entrancy limit reached; skipping nested lifecycle event");
        return 0u;
    }

    struct ScopedDepth {
        int& depth;
        explicit ScopedDepth(int& d) noexcept : depth(d) { ++depth; }
        ~ScopedDepth() noexcept { --depth; }
    } depthGuard(lifecycleDepth_);

    // Snapshot matching listeners so mutations during callbacks cannot invalidate iterators
    std::vector<LifecycleListenerRegistration> snapshot;
    for (const auto& lr : lifecycleListeners_) {
        if (lr.event != event) continue;
        if (!onlyPluginId.empty() && lr.pluginId != onlyPluginId) continue;
        snapshot.push_back(lr);
    }

    const bool wrapUndo = (event != PluginLifecycleEvent::OnPluginUnload &&
                           event != PluginLifecycleEvent::OnPluginLoad);

    std::size_t fired = 0u;
    for (const auto& lr : snapshot) {
        LoadedPlugin* pkg = FindLoadedPluginMutable(lr.pluginId);
        if (!pkg) continue;
        std::vector<realscript::runtime::Value> callArgs = args;
        if (callArgs.size() > lr.arity) {
            callArgs.resize(lr.arity);
        }
        const auto res = InvokePluginMethodSandboxed(
            *pkg,
            lr.canonicalTypeName,
            lr.methodName,
            callArgs,
            0u,
            wrapUndo,
            false,
            nullptr,
            "Plugin Lifecycle: " + lr.methodName);
        if (res.succeeded) {
            ++fired;
        }
    }
    return fired;
}

} // namespace aero_studio
