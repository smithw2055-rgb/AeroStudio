#pragma once

#include "aero_studio/bridge/StudioGizmoTypes.hpp"
#include "realscript/game/GameBindings.h"
#include "realscript/game/GameScriptCompiler.h"
#include "realscript/game/GameScripting.h"
#include "realscript/game/GameplayMetadata.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace aero_studio {

enum class PluginStatus : std::uint8_t {
    Loaded = 0,
    Disabled = 1,
    CompileError = 2,
    LoadTrapped = 3,
    SandboxRejected = 4,
};

enum class PluginLifecycleEvent : std::uint8_t {
    OnPluginLoad = 0,
    OnPluginUnload = 1,
    OnSelectionChanged = 2,
    OnSceneSaved = 3,
    OnBeforePlay = 4,
    OnAfterPlay = 5,
    OnAfterHotReload = 6,
    OnAssetImported = 7,
};

struct PluginManifest {
    std::string id;
    std::string name;
    std::string version = "1.0.0";
    bool enabled = true;
    std::string entry;
    std::vector<std::string> scripts;
    std::unordered_set<std::string> permissions;
    std::uint64_t instructionBudget = 100000u;
    std::filesystem::path rootDir;
    std::filesystem::path manifestPath;
    bool isGlobal = false;
    bool isLegacyScript = false;
};

struct PluginSummary {
    PluginManifest manifest;
    PluginStatus status = PluginStatus::Loaded;
    std::string statusMessage;
    std::vector<std::string> diagnostics;
};

struct CustomEditorRegistration {
    std::string pluginId;
    std::string canonicalTypeName;
    std::string targetTypeName;
    std::string inspectorMethodName = "OnInspectorGui";
    std::string xamlPath;
};

struct MenuItemRegistration {
    std::string pluginId;
    std::string menuPath;
    std::string canonicalTypeName;
    std::string methodName;
    std::string shortcut;
    std::int64_t priority = 0;
};

struct ToolbarButtonRegistration {
    std::string pluginId;
    std::string id;
    std::string label;
    std::string tooltip;
    std::string icon;
    std::string canonicalTypeName;
    std::string methodName;
    std::int64_t priority = 0;
};

struct ContextMenuRegistration {
    std::string pluginId;
    std::string id;
    std::string target = "Viewport"; // Outliner | ContentDrawer | Viewport | Inspector | All
    std::string menuPath;
    std::string label;
    std::string shortcut;
    std::string canonicalTypeName;
    std::string methodName;
    std::int64_t priority = 0;
};

struct EditorPaneRegistration {
    std::string pluginId;
    std::string paneId;
    std::string title;
    std::string canonicalTypeName;
    std::string defaultZone = "Right";
    std::string xamlPath;
    std::string hookMethodName = "OnPaneOpen";
};

struct PropertyDrawerRegistration {
    std::string pluginId;
    std::string drawerName;
    std::string canonicalTypeName;
    std::string drawerMethodName = "OnPropertyGui";
    std::string xamlPath;
};

struct SceneGizmoRegistration {
    std::string pluginId;
    std::string canonicalTypeName;
    std::string targetTypeName; // empty or "*" = global scene gizmo
    std::string gizmoMethodName = "OnSceneGui";
};

struct AssetImporterRegistration {
    std::string pluginId;
    std::string extension; // lowercase with leading dot, e.g. ".casset"
    std::string canonicalTypeName;
    std::string importerMethodName = "OnImportAsset";
    std::int64_t priority = 0;
};

struct LifecycleListenerRegistration {
    std::string pluginId;
    std::string canonicalTypeName;
    PluginLifecycleEvent event = PluginLifecycleEvent::OnPluginLoad;
    std::string methodName;
    std::size_t arity = 0;
};

struct PluginExecutionResult {
    bool succeeded = false;
    bool budgetExceeded = false;
    bool permissionDenied = false;
    bool sandboxViolation = false;
    bool rolledBack = false;
    std::string pluginId;
    std::string returnValueText;
    std::string error;
    std::vector<std::string> logs;
};

struct PluginHostCallbacks {
    // Selection
    std::function<std::vector<std::uint64_t>()> getSelectedEntityIds;
    std::function<std::uint64_t()> getPrimarySelectedEntityId;
    std::function<void(const std::vector<std::uint64_t>&)> setSelectedEntities;

    // Scene
    std::function<std::string()> getSceneName;
    std::function<std::string()> getScenePath;
    std::function<std::vector<std::uint64_t>()> getAllEntityIds;
    std::function<std::uint64_t(std::string_view)> findEntityByName;
    std::function<bool()> saveScene;
    std::function<bool()> isSceneDirty;

    // Entity
    std::function<bool(std::uint64_t)> entityExists;
    std::function<std::string(std::uint64_t)> getEntityName;
    std::function<bool(std::uint64_t, std::string_view)> setEntityName;
    std::function<std::uint64_t(std::string_view, std::uint64_t)> createEntity;
    std::function<bool(std::uint64_t)> deleteEntity;
    std::function<bool(std::uint64_t, std::uint64_t)> setEntityParent;
    std::function<std::uint64_t(std::uint64_t)> getEntityParent;
    std::function<bool(std::uint64_t, double&, double&, double&)> getEntityPosition;
    std::function<bool(std::uint64_t, double, double, double)> setEntityPosition;
    std::function<bool(std::uint64_t, double&, double&, double&)> getEntityRotation;
    std::function<bool(std::uint64_t, double, double, double)> setEntityRotation;
    std::function<bool(std::uint64_t, double&, double&, double&)> getEntityScale;
    std::function<bool(std::uint64_t, double, double, double)> setEntityScale;
    std::function<bool(std::uint64_t)> getEntityActive;
    std::function<bool(std::uint64_t, bool)> setEntityActive;
    std::function<bool(std::uint64_t)> getEntityLocked;
    std::function<bool(std::uint64_t, bool)> setEntityLocked;

    // Component
    std::function<bool(std::uint64_t, std::string_view)> hasComponent;
    std::function<bool(std::uint64_t, std::string_view)> addComponent;
    std::function<bool(std::uint64_t, std::string_view)> removeComponent;
    std::function<std::string(std::uint64_t, std::string_view, std::string_view)> getComponentProperty;
    std::function<bool(std::uint64_t, std::string_view, std::string_view, std::string_view)> setComponentProperty;

    // Assets
    std::function<std::vector<std::string>(std::string_view)> findAssets;
    std::function<bool(std::string_view)> assetExists;
    std::function<std::string(std::string_view)> getAssetGuid;
    std::function<bool()> refreshAssets;
    std::function<bool(std::string_view)> reimportAsset;
    std::function<void(std::string_view)> notifyAssetWritten;

    // Viewport
    std::function<void()> focusSelected;
    std::function<void()> frameAll;
    std::function<void(double, double, double)> setCameraPosition;
    std::function<void(double, double, double)> setCameraTarget;
    std::function<bool(double&, double&, double&)> getCameraPosition;
    std::function<bool(std::string_view)> setShadingMode;
    std::function<void()> repaintViewport;

    // EditorApp
    std::function<std::string()> getProjectName;
    std::function<std::filesystem::path()> getProjectRoot;
    std::function<std::string()> getLanguage;
    std::function<std::string()> getTheme;
    std::function<bool()> isPlaying;
    std::function<bool(std::string_view)> executeWhitelistedCommand;
    std::function<void(std::string_view)> focusPane;
    std::function<void(std::string_view)> showNotification;

    // Undo Transaction Scope & Logging
    std::function<void()> beginTransactionScope;
    std::function<bool(std::string_view description, bool commit)> endTransactionScope;
    std::function<void(std::string_view pluginId, std::string_view message, bool isError)> logMessage;
};

struct PluginHostContext;

// W4-A: Self-Hosted Multi-Package Plugin Registry, 8 Extension Points, 8 Lifecycle Events, 4-Layer Sandbox & Aero.Editor.* SDK
class EditorPluginRegistry {
public:
    static constexpr std::uint64_t kPluginGizmoPickMask = 0x8000000000000000ULL;

    explicit EditorPluginRegistry(std::uint64_t defaultInstructionBudget = 100000u);
    ~EditorPluginRegistry();

    EditorPluginRegistry(const EditorPluginRegistry&) = delete;
    EditorPluginRegistry& operator=(const EditorPluginRegistry&) = delete;

    void SetInstructionBudget(std::uint64_t budget) noexcept { instructionBudget_ = budget; }
    [[nodiscard]] std::uint64_t InstructionBudget() const noexcept { return instructionBudget_; }

    void SetHostCallbacks(PluginHostCallbacks callbacks) { hostCallbacks_ = std::move(callbacks); }
    void SetRoots(std::filesystem::path studioRoot, std::filesystem::path projectRoot);

    // Manifest parsing & path sandbox utilities
    [[nodiscard]] static bool IsValidPermissionName(std::string_view perm) noexcept;
    [[nodiscard]] static bool ParsePluginManifestJson(
        const std::string& jsonText,
        const std::filesystem::path& pluginDir,
        bool isGlobal,
        std::uint64_t defaultBudget,
        PluginManifest& outManifest,
        std::string& outError,
        std::vector<std::string>* outWarnings = nullptr);
    [[nodiscard]] static bool ResolveSandboxedPath(
        const std::filesystem::path& allowedRoot,
        std::string_view rawPath,
        std::filesystem::path& outAbsPath,
        std::string& outError,
        bool forbidProtectedSubdirs = false);
    [[nodiscard]] static bool ValidatePluginSourcesStatic(
        const std::vector<realscript::compiler::SourceFile>& sources,
        std::vector<std::string>* outViolations = nullptr);

    // Backward-compatible single-program loading (wraps into implicit legacy plugin)
    bool LoadFromProgram(
        const realscript::game::GameProgram& program,
        const realscript::game::ScriptMetadataRegistry& metadata,
        std::string* outError = nullptr);

    bool CompileAndLoadPlugins(
        const std::vector<realscript::compiler::SourceFile>& pluginSources,
        std::vector<std::string>* outDiagnostics = nullptr);

    // Global (<StudioRoot>/plugins/<id>/plugin.json), Project (<ProjectRoot>/plugins/<id>/plugin.json),
    // plus backward-compatible legacy scripts/*.rs scanning.
    bool ScanAndLoadPlugins(
        const std::filesystem::path& studioRoot,
        const std::filesystem::path& projectRoot,
        const std::vector<realscript::compiler::SourceFile>& legacySources,
        std::vector<std::string>* outDiagnostics = nullptr);

    bool LoadPluginPackage(
        const PluginManifest& manifest,
        const std::vector<realscript::compiler::SourceFile>& sources,
        std::vector<std::string>* outDiagnostics = nullptr);

    bool UnloadPlugin(std::string_view pluginId, bool invokeUnloadLifecycle = true);
    bool ReloadPlugin(std::string_view pluginId, std::vector<std::string>* outDiagnostics = nullptr);
    bool ReloadAllPlugins(
        const std::vector<realscript::compiler::SourceFile>& legacySources,
        std::vector<std::string>* outDiagnostics = nullptr);
    bool SetPluginEnabled(std::string_view pluginId, bool enabled, std::vector<std::string>* outDiagnostics = nullptr);

    void Clear();

    [[nodiscard]] const std::vector<PluginSummary>& PluginSummaries() const noexcept { return summaries_; }
    [[nodiscard]] const PluginSummary* FindPluginSummary(std::string_view pluginId) const noexcept;
    [[nodiscard]] bool IsPluginLoaded(std::string_view pluginId) const noexcept;
    [[nodiscard]] std::filesystem::path PluginRootForId(std::string_view pluginId) const;

    [[nodiscard]] const std::vector<CustomEditorRegistration>& CustomEditors() const noexcept { return customEditors_; }
    [[nodiscard]] const std::vector<MenuItemRegistration>& MenuItems() const noexcept { return menuItems_; }
    [[nodiscard]] const std::vector<ToolbarButtonRegistration>& ToolbarButtons() const noexcept { return toolbarButtons_; }
    [[nodiscard]] const std::vector<ContextMenuRegistration>& ContextMenuItems() const noexcept { return contextMenuItems_; }
    [[nodiscard]] const std::vector<EditorPaneRegistration>& EditorPanes() const noexcept { return editorPanes_; }
    [[nodiscard]] const std::vector<PropertyDrawerRegistration>& PropertyDrawers() const noexcept { return propertyDrawers_; }
    [[nodiscard]] const std::vector<SceneGizmoRegistration>& SceneGizmos() const noexcept { return sceneGizmos_; }
    [[nodiscard]] const std::vector<AssetImporterRegistration>& AssetImporters() const noexcept { return assetImporters_; }

    [[nodiscard]] const CustomEditorRegistration* FindCustomEditorForTarget(std::string_view targetTypeName) const noexcept;
    [[nodiscard]] const MenuItemRegistration* FindMenuItem(std::string_view menuPath) const noexcept;
    [[nodiscard]] const ToolbarButtonRegistration* FindToolbarButton(std::string_view id) const noexcept;
    [[nodiscard]] const ContextMenuRegistration* FindContextMenuItem(std::string_view targetAndOrId) const noexcept;
    [[nodiscard]] const EditorPaneRegistration* FindEditorPane(std::string_view paneId) const noexcept;
    [[nodiscard]] const PropertyDrawerRegistration* FindPropertyDrawer(std::string_view drawerName) const noexcept;
    [[nodiscard]] const AssetImporterRegistration* FindAssetImporterForExtension(std::string_view ext) const noexcept;

    // Sandboxed execution of all 8 extension points
    PluginExecutionResult ExecuteMenuItem(
        std::string_view menuPath,
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    PluginExecutionResult ExecuteToolbarButton(
        std::string_view buttonId,
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    PluginExecutionResult ExecuteContextMenuItem(
        std::string_view target,
        std::string_view idOrPath,
        const std::vector<realscript::runtime::Value>& args = {},
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    PluginExecutionResult InvokeCustomEditorHook(
        std::string_view targetTypeName,
        const std::string& hookMethodName = "OnInspectorGui",
        const std::vector<realscript::runtime::Value>& args = {},
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    PluginExecutionResult InvokePropertyDrawerHook(
        std::string_view drawerName,
        const std::string& hookMethodName = "OnPropertyGui",
        const std::vector<realscript::runtime::Value>& args = {},
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    PluginExecutionResult InvokeEditorPaneHook(
        std::string_view paneId,
        const std::string& hookMethodName = "OnPaneOpen",
        const std::vector<realscript::runtime::Value>& args = {},
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    std::size_t InvokeSceneGizmos(
        StudioGizmoDrawList& outGizmos,
        std::uint64_t primaryEntityId,
        const std::vector<std::string>& attachedScriptTypes);

    PluginExecutionResult InvokeSceneGizmoHandleHook(
        std::uint64_t pickId,
        double worldX,
        double worldY,
        double worldZ,
        int phase);

    PluginExecutionResult InvokeAssetImporter(
        std::string_view assetRelPath,
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    // 8 Lifecycle events dispatch (with re-entrancy protection)
    std::size_t DispatchLifecycleEvent(
        PluginLifecycleEvent event,
        const std::vector<realscript::runtime::Value>& args = {},
        std::string_view onlyPluginId = {});

    [[nodiscard]] const std::vector<std::string>& CapturedLogs() const noexcept { return logs_; }
    void ClearLogs() noexcept { logs_.clear(); }

private:
    struct LoadedPlugin {
        PluginManifest manifest;
        std::shared_ptr<PluginHostContext> hostCtx;
        std::unique_ptr<realscript::game::GameApi> ownedApi;
        realscript::game::GameProgram program;
        std::unique_ptr<realscript::game::ScriptRuntime> runtime;
    };

    void BindPluginSdk(LoadedPlugin& plugin);
    bool ExtractAndRegisterPluginMetadata(
        LoadedPlugin& plugin,
        const realscript::game::ScriptMetadataRegistry& metadata,
        std::vector<std::string>* outWarnings);
    void RemovePluginRegistrations(std::string_view pluginId);
    void SortAllRegistrations();
    void UpsertSummary(PluginSummary summary);

    PluginExecutionResult InvokePluginMethodSandboxed(
        LoadedPlugin& plugin,
        const std::string& canonicalTypeName,
        const std::string& methodName,
        const std::vector<realscript::runtime::Value>& args,
        std::uint64_t budget,
        bool wrapTransaction,
        bool readOnlyRenderPass = false,
        StudioGizmoDrawList* gizmoDrawList = nullptr,
        std::string_view transactionDesc = {});

    LoadedPlugin* FindLoadedPluginMutable(std::string_view pluginId) noexcept;
    const LoadedPlugin* FindLoadedPlugin(std::string_view pluginId) const noexcept;

    std::uint64_t instructionBudget_ = 100000u;
    std::filesystem::path studioRootDir_;
    std::filesystem::path projectRootDir_;
    PluginHostCallbacks hostCallbacks_;

    std::vector<std::unique_ptr<LoadedPlugin>> loadedPlugins_;
    std::vector<PluginSummary> summaries_;

    std::vector<CustomEditorRegistration> customEditors_;
    std::vector<MenuItemRegistration> menuItems_;
    std::vector<ToolbarButtonRegistration> toolbarButtons_;
    std::vector<ContextMenuRegistration> contextMenuItems_;
    std::vector<EditorPaneRegistration> editorPanes_;
    std::vector<PropertyDrawerRegistration> propertyDrawers_;
    std::vector<SceneGizmoRegistration> sceneGizmos_;
    std::vector<AssetImporterRegistration> assetImporters_;
    std::vector<LifecycleListenerRegistration> lifecycleListeners_;
    std::vector<std::string> logs_;
    int lifecycleDepth_ = 0;
};

} // namespace aero_studio
