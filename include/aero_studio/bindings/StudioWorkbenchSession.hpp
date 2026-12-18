#pragma once

#include "aero/app/AeroAppHost.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bridge/IAssetPreviewProvider.hpp"
#include "aero_studio/bridge/IRuntimeSessionBridge.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"
#include "aero_studio/bridge/StudioGizmoTypes.hpp"
#include "aero_studio/core/AutoSaveService.hpp"
#include "aero_studio/core/EditorCommandBus.hpp"
#include "aero_studio/core/EditorDragDropService.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/core/KeybindingRegistry.hpp"
#include "aero_studio/core/ProjectValidator.hpp"
#include "aero_studio/debug/ScriptDebuggerSession.hpp"
#include "aero_studio/editors/MotionAuthoringController.hpp"
#include "aero_studio/editors/MotionPenDraft.hpp"
#include "aero_studio/editors/SequencerEditorController.hpp"
#include "aero_studio/editors/SpriteSheetSlicer.hpp"
#include "aero_studio/editors/TileSetDocument.hpp"
#include "aero_studio/editors/TimelineClip.hpp"
#include "aero_studio/editors/VisualGraphEditorController.hpp"
#include "aero_studio/editors/XamlDesignDataSynthesizer.hpp"
#include "aero_studio/editors/XamlDesignerController.hpp"
#include "aero_studio/editors/XamlLanguageService.hpp"
#include "aero_studio/editors/XamlTemplateAndResourceService.hpp"
#include "aero_studio/editors/XamlVsmAndStoryboardCodec.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"
#include "aero_studio/plugins/EditorPluginRegistry.hpp"
#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"
#include "aero_studio/window/StudioCursorManager.hpp"
#include "aero_studio/window/TearOffWindowManager.hpp"
#include <chrono>

#include <array>
#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace aero_studio {

using ScriptReloadStats = bridge::RuntimeReloadStats;

enum class RhiBackendPreference : std::uint8_t {
    Auto = 0,
    OpenGL33 = 1,
    Software = 2,
    D3D11 = 3,
};

enum class ConsoleSeverity : std::uint8_t {
    Info = 0,
    Warn = 1,
    Error = 2,
};

struct ConsoleLogEntry {
    ConsoleSeverity severity = ConsoleSeverity::Info;
    std::string source;
    std::string message;
    std::uint64_t frame = 0u;
};

struct WorkbenchConfig {
    std::uint32_t windowWidth = 1440u;
    std::uint32_t windowHeight = 860u;
    std::uint32_t sceneViewportWidth = 800u;
    std::uint32_t sceneViewportHeight = 480u;
    bool headless = false;
    bool preferSoftwareRasterizer = false;
    RhiBackendPreference rhiBackend = RhiBackendPreference::Auto;
    aero::RequestedBackend uiBackend = aero::RequestedBackend::Auto;
    bool enableHighDpi = true;
    float dpiScale = 0.0f; // 0.0f = auto system / per-monitor DPI; > 0.0f = explicit scale override
    bool enableStencilJit = false;
    std::string initialLanguage = "en";
    std::string initialTheme = "DarkSlate";
    bool themeExplicitlySet = false;
    bool loadSystemFonts = true;
    bool autoSpawnEngineDaemon = true;
    bool forceAutoSpawnInHeadless = false;
    bool allowRuntimeHostInHeadless = false;
    std::filesystem::path studioRootDir = AEROSTUDIO_ROOT_DIR;
    std::filesystem::path stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    std::filesystem::path preferencesPathOverride;
};

enum class GizmoPivotMode : std::uint8_t {
    Pivot = 0,
    Center = 1,
};

enum class GameViewportPreset : std::uint8_t {
    FreeAspect = 0,
    Res1920x1080 = 1,
    Res1280x720 = 2,
    Aspect16x10 = 3,
    Aspect4x3 = 4,
    Aspect9x16 = 5,
};

struct CameraBookmark {
    bool occupied = false;
    StudioVec3 position{0.0f, 3.5f, 8.5f};
    StudioVec3 target{0.0f, 0.5f, 0.0f};
    float fovDegrees = 60.0f;
    float orthoHalfHeight = 6.0f;
    bool orthographic2D = false;
};

enum class InspectedAssetKind : std::uint8_t {
    None = 0,
    Material = 1,
    Texture = 2,
    Audio = 3,
    MeshGltf = 4,
    TileSet = 5,
};

enum class EditorContextMode : std::uint8_t {
    Scene = 0,
    Xaml = 1,
    Script = 2,
    Graph = 3,
    Sequencer = 4,
    AssetPreview = 5,
    Motion = 6,
};

enum class DocumentAssetKind : std::uint8_t {
    Scene = 0,
    Xaml = 1,
    Motion = 2,
    Sequencer = 3,
    Graph = 4,
    Script = 5,
    AssetPreview = 6,
};

struct OpenDocumentTab {
    std::string relPath;
    std::filesystem::path absPath;
    DocumentAssetKind assetKind = DocumentAssetKind::Scene;
    std::string displayName;
    bool isDirty = false;
    std::uint64_t hostTargetId = 0u;
    std::string parentBackdropUri;
};

struct BreadcrumbEntry {
    std::string relPath;
    std::filesystem::path absPath;
    DocumentAssetKind assetKind = DocumentAssetKind::Scene;
    std::string displayName;
    std::uint64_t hostEntityId = 0u;
    std::int32_t hostXamlElemId = -1;
    std::string backdropUri;
};

struct GltfInspectStats {
    std::size_t meshCount = 0u;
    std::size_t nodeCount = 0u;
    std::size_t materialCount = 0u;
    std::size_t textureCount = 0u;
    std::size_t vertexCount = 0u;
    std::size_t triangleCount = 0u;
    float boundsMin[3] = {0.0f, 0.0f, 0.0f};
    float boundsMax[3] = {0.0f, 0.0f, 0.0f};
    std::vector<std::string> meshNames;
    std::vector<std::string> animNames;
    std::vector<std::string> jointNames;
    float importScale = 1.0f;
};

class StudioWorkbenchSession {
public:
    struct TilemapPropDeltaEntry {
        std::uint64_t entityId = 0u;
        std::string cardId;
        std::string propKey;
        std::string beforeVal;
        std::string afterVal;
    };

    explicit StudioWorkbenchSession(const WorkbenchConfig& config = {});
    ~StudioWorkbenchSession();

    bool InitializeUI(std::string* outError = nullptr);
    bool OpenProject(const std::filesystem::path& projectDir, std::string* outError = nullptr);

    void StepFrame(float dtSeconds = 0.016f);
    std::uint64_t RunDesktopLoop(std::uint64_t maxFrames = 0u);

    // External Engine Runtime Bridge attachment (Named Pipe JSON-RPC + DXGI Shared Texture)
    bool ConnectExternalRuntimeHost(
        const std::filesystem::path& hostExe,
        std::string_view extraArgs = {},
        std::string* outError = nullptr);
    [[nodiscard]] static std::filesystem::path DiscoverOfficialRuntimeHostExe(
        const std::filesystem::path& studioRootDir);
    bool AttachExternalRuntimePipe(
        std::string_view pipeName,
        std::string* outError = nullptr);
    void DisconnectExternalRuntimeHost() noexcept;
    [[nodiscard]] bool HasExternalRuntimeConnected() const noexcept;
    [[nodiscard]] bridge::IRuntimeSessionBridge& ActiveRuntimeBridge() noexcept;
    [[nodiscard]] const bridge::IRuntimeSessionBridge& ActiveRuntimeBridge() const noexcept;
    [[nodiscard]] bridge::StandaloneUiPreviewRunner& UiPreviewRunner() noexcept { return *uiPreviewRunner_; }
    [[nodiscard]] const bridge::StandaloneUiPreviewRunner& UiPreviewRunner() const noexcept { return *uiPreviewRunner_; }
    [[nodiscard]] bridge::ExternalProcessRuntimeBridge* ExternalRuntimeBridge() noexcept { return externalRuntimeBridge_.get(); }
    [[nodiscard]] const bridge::ExternalProcessRuntimeBridge* ExternalRuntimeBridge() const noexcept { return externalRuntimeBridge_.get(); }
    [[nodiscard]] bridge::IViewportSurfaceBridge& ActiveViewportBridge() noexcept;
    [[nodiscard]] const bridge::IViewportSurfaceBridge& ActiveViewportBridge() const noexcept;
    [[nodiscard]] bridge::StageBackdropSurface& BackdropSurface() noexcept { return backdropSurface_; }
    [[nodiscard]] const bridge::StageBackdropSurface& BackdropSurface() const noexcept { return backdropSurface_; }

    // Programmatic & UI-driven Schema Node / ViewModel actions
    void SelectEntity(std::uint64_t entityId);
    void ToggleEntitySelection(std::uint64_t entityId);
    void SetSelectedEntities(std::vector<std::uint64_t> entityIds);
    [[nodiscard]] bool IsEntitySelected(std::uint64_t entityId) const noexcept;
    [[nodiscard]] const std::vector<std::uint64_t>& SelectedEntityIds() const noexcept { return selectedEntityIds_; }

    bool ReparentEntity(std::uint64_t entityId, std::uint64_t newParentId);
    bool ExtractSelectedToPrefab(std::string_view prefabRelativePath = {});
    bool TranslateSelectedEntities(float dx, float dy, float dz);

    bool AddBuiltInComponent(std::uint64_t entityId, std::string_view componentName);
    bool RemoveBuiltInComponent(std::uint64_t entityId, std::string_view componentName);
    bool AttachScriptComponent(std::uint64_t entityId, std::string_view canonicalTypeName);
    bool DetachScriptComponent(std::uint64_t entityId, std::string_view canonicalTypeName);

    bool SaveAndHotReloadActiveScript(const std::string& newCode, ScriptReloadStats* outStats = nullptr);
    bool SaveActiveXaml(const std::string& newXaml, std::string* outError = nullptr);
    bool SaveActiveScene(std::string* outError = nullptr);
    bool SetLanguage(std::string_view langCode);
    bool ExecuteCommand(std::string_view cmd);
    bool ExecuteCommand(std::string_view cmd, const EditorCommandPayload& payload);

    // Dock layout persistence (.aerocache/layout.cfg)
    bool SaveDockLayout(const std::filesystem::path& explicitPath = {});
    bool RestoreDockLayout(const std::filesystem::path& explicitPath = {});
    [[nodiscard]] std::filesystem::path DefaultLayoutConfigPath() const;
    bool ApplyLayoutPreset(std::string_view presetName);

    // Generalized Pane Tear-Off / Redock
    bool TearOffShellPane(std::string_view paneId);
    bool RedockShellPane(std::string_view paneId);
    void RedockAllShellPanes();

    // Semantic Themes & Preferences (.aerocache/preferences.json)
    bool SetTheme(std::string_view themeId, bool saveToDisk = true);
    [[nodiscard]] const std::string& ActiveThemeId() const noexcept { return activeThemeId_; }
    [[nodiscard]] std::filesystem::path DefaultPreferencesConfigPath() const;
    bool LoadPreferencesFromConfig();
    bool SavePreferencesToConfig() const;

    // Inspector 2.0 Lock & Card Actions
    [[nodiscard]] bool IsInspectorLocked() const noexcept { return inspectorLocked_; }
    void SetInspectorLocked(bool locked);
    [[nodiscard]] const std::vector<std::uint64_t>& LockedInspectorEntityIds() const noexcept { return lockedInspectorEntityIds_; }
    [[nodiscard]] std::vector<std::uint64_t> EffectiveInspectorEntityIds() const;
    bool HandleInspectorCardAction(std::string_view cardKey, std::string_view action);
    bool OpenOutlinerEntityScript(std::uint64_t entityId);

    // Structured Console API
    void AppendConsoleLog(ConsoleSeverity severity, std::string source, std::string message);
    void ClearConsoleLogs();
    [[nodiscard]] const std::vector<ConsoleLogEntry>& ConsoleEntries() const noexcept { return consoleEntries_; }

    // Play Preview / External Runtime Input Forwarding
    void SetGameInputAction(std::string_view action, bool pressed);
    void SetGameInputKey(std::uint16_t aeroKeyCode, bool pressed, std::uint8_t modifiers = 0u);

    // Viewport Shading, Gizmo & Orientation Cube controls
    [[nodiscard]] StudioShadingMode ShadingMode() const noexcept { return shadingMode_; }
    void SetShadingMode(StudioShadingMode mode);
    [[nodiscard]] bool ShowColliderGizmos() const noexcept { return drawColliderGizmos_; }
    [[nodiscard]] bool ShowCameraGizmos() const noexcept { return drawCameraGizmos_; }
    [[nodiscard]] bool ShowLightGizmos() const noexcept { return drawLightGizmos_; }
    [[nodiscard]] bool ShowNavMeshGizmos() const noexcept { return navMeshGizmosEnabled_; }
    [[nodiscard]] std::size_t BakedNavMeshCellCount() const noexcept { return bakedNavMeshCellCount_; }
    [[nodiscard]] bool ShowOrientationCube() const noexcept { return drawOrientationCube_; }
    [[nodiscard]] StudioOrientationFace LastSnappedOrientationFace() const noexcept { return lastSnappedOrientationFace_; }
    void SnapCameraToOrientationFace(StudioOrientationFace face);

    // Integrated Script Debugger (DAP + In-Process VM)
    [[nodiscard]] ScriptDebuggerSession& Debugger() noexcept { return debugger_; }
    [[nodiscard]] const ScriptDebuggerSession& Debugger() const noexcept { return debugger_; }
    [[nodiscard]] std::size_t ActiveDebugExecutionLine() const noexcept { return activeDebugExecutionLine_; }
    [[nodiscard]] const std::string& LastWatchExpression() const noexcept { return lastWatchExpression_; }
    [[nodiscard]] const std::string& LastWatchResult() const noexcept { return lastWatchResult_; }
    [[nodiscard]] std::uint64_t DebuggerStopCount() const noexcept { return debuggerStopCount_; }

    // Profiler & Snapshot Diff
    [[nodiscard]] std::size_t DiffBaselineSnapshotIndex() const noexcept { return diffBaselineSnapshotIndex_; }
    [[nodiscard]] const SnapshotDiffReport& LastSnapshotDiff() const noexcept { return lastSnapshotDiff_; }

    // Project Hub, Project Settings (.aeroproj), Text-OFPA & Git Status
    [[nodiscard]] ProjectSettings& Settings() noexcept { return projectSettings_; }
    [[nodiscard]] const ProjectSettings& Settings() const noexcept { return projectSettings_; }
    [[nodiscard]] ProjectHubService& ProjectHub() noexcept { return projectHub_; }
    [[nodiscard]] const GitStatusReport& LastGitStatus() const noexcept { return lastGitStatus_; }
    [[nodiscard]] std::filesystem::path ProjectSettingsFilePath() const;
    [[nodiscard]] std::filesystem::path OfpaSceneDirPath() const;
    bool SaveProjectSettings(std::string* outError = nullptr);
    bool CreateProjectFromTemplateAndOpen(
        const std::filesystem::path& destDir,
        std::string_view name,
        TemplateKind kind,
        std::string* outError = nullptr);
    void RefreshGitStatus();

    // Self-Hosted Editor Plugins
    [[nodiscard]] EditorPluginRegistry& Plugins() noexcept { return pluginRegistry_; }
    [[nodiscard]] const EditorPluginRegistry& Plugins() const noexcept { return pluginRegistry_; }
    [[nodiscard]] const PluginExecutionResult& LastPluginResult() const noexcept { return lastPluginResult_; }
    void ScanAndLoadEditorPlugins();

    // AssetDatabase 2.0 Reference Report & Thumbnail Cache
    [[nodiscard]] const AssetReferenceReport& LastAssetReferenceReport() const noexcept { return lastAssetReferenceReport_; }
    [[nodiscard]] std::size_t BakedThumbnailCount() const noexcept { return bakedThumbnailCount_; }
    [[nodiscard]] std::size_t ResidentAssetThumbnailCount() const noexcept;

    // Safety Net: AutoSave & Crash Recovery, Project Validator, Preview Viewport Presets
    [[nodiscard]] AutoSaveService& AutoSave() noexcept { return autoSave_; }
    [[nodiscard]] const AutoSaveService& AutoSave() const noexcept { return autoSave_; }
    [[nodiscard]] bool IsActiveSceneDirty() const;
    [[nodiscard]] const ValidationReport& LastValidationReport() const noexcept { return lastValidationReport_; }
    const ValidationReport& RunProjectValidation();
    bool LocateValidationIssue(std::string_view issueId);
    bool ApplyValidationQuickFix(std::string_view issueId);
    std::size_t ApplyAllValidationQuickFixes();

    [[nodiscard]] GameViewportPreset GetGameViewportPreset() const noexcept { return gameViewportPreset_; }
    void SetGameViewportPreset(GameViewportPreset preset);
    [[nodiscard]] bool IsGameAudioMuted() const noexcept { return gameMuteAudio_; }
    void SetGameAudioMuted(bool muted);
    [[nodiscard]] bool IsGameStatsHudEnabled() const noexcept { return gameStatsHudEnabled_; }
    void SetGameStatsHudEnabled(bool enabled);
    [[nodiscard]] bool IsGameMaximizeOnPlay() const noexcept { return gameMaximizeOnPlay_; }
    void SetGameMaximizeOnPlay(bool enabled);

    // Core Subsystem Accessors (100% engine-free)
    [[nodiscard]] aero::AeroAppHost& AppHost() noexcept { return appHost_; }
    [[nodiscard]] const aero::AeroAppHost& AppHost() const noexcept { return appHost_; }
    [[nodiscard]] bridge::ComponentSchemaRegistry& SchemaRegistry() noexcept { return schemaRegistry_; }
    [[nodiscard]] const bridge::ComponentSchemaRegistry& SchemaRegistry() const noexcept { return schemaRegistry_; }
    [[nodiscard]] bridge::SchemaDocumentModel& SchemaDoc() noexcept { return schemaDoc_; }
    [[nodiscard]] const bridge::SchemaDocumentModel& SchemaDoc() const noexcept { return schemaDoc_; }
    [[nodiscard]] EditorTransactionBus& TransactionBus() noexcept { return transactionBus_; }
    [[nodiscard]] EditorCommandBus& CommandBus() noexcept { return commandBus_; }
    [[nodiscard]] const EditorCommandBus& CommandBus() const noexcept { return commandBus_; }
    [[nodiscard]] KeybindingRegistry& Keybindings() noexcept { return keybindings_; }
    [[nodiscard]] const KeybindingRegistry& Keybindings() const noexcept { return keybindings_; }
    [[nodiscard]] EditorDragDropService& DragDrop() noexcept { return dragDrop_; }
    [[nodiscard]] const EditorDragDropService& DragDrop() const noexcept { return dragDrop_; }
    [[nodiscard]] AssetDatabase& Assets() noexcept { return assetDb_; }
    [[nodiscard]] const AssetDatabase& Assets() const noexcept { return assetDb_; }
    [[nodiscard]] bridge::AssetPreviewRegistry& PreviewRegistry() noexcept { return previewRegistry_; }
    [[nodiscard]] const bridge::AssetPreviewRegistry& PreviewRegistry() const noexcept { return previewRegistry_; }
    [[nodiscard]] LanguageWorkbenchBridge& Language() noexcept { return langBridge_; }
    [[nodiscard]] XamlLanguageService& XamlLanguage() noexcept { return xamlLanguageService_; }
    [[nodiscard]] const XamlLanguageService& XamlLanguage() const noexcept { return xamlLanguageService_; }
    [[nodiscard]] XamlTemplateAndResourceService& XamlTemplatesAndResources() noexcept { return xamlTemplateService_; }
    [[nodiscard]] const XamlTemplateAndResourceService& XamlTemplatesAndResources() const noexcept { return xamlTemplateService_; }
    [[nodiscard]] XamlVsmAndStoryboardCodec& XamlVsmCodec() noexcept { return xamlVsmCodec_; }
    [[nodiscard]] const XamlVsmAndStoryboardCodec& XamlVsmCodec() const noexcept { return xamlVsmCodec_; }
    [[nodiscard]] XamlDesignDataSynthesizer& XamlDesignData() noexcept { return xamlDataSynth_; }
    [[nodiscard]] const XamlDesignDataSynthesizer& XamlDesignData() const noexcept { return xamlDataSynth_; }
    [[nodiscard]] XamlSplitDesignerSession& XamlDesigner() noexcept { return xamlController_.Session(); }
    [[nodiscard]] XamlDesignerController& XamlController() noexcept { return xamlController_; }
    [[nodiscard]] const XamlDesignerController& XamlController() const noexcept { return xamlController_; }
    [[nodiscard]] VisualGraphEditorController& GraphEditor() noexcept { return graphEditor_; }
    [[nodiscard]] const VisualGraphEditorController& GraphEditor() const noexcept { return graphEditor_; }
    [[nodiscard]] SequencerEditorController& SequencerEditor() noexcept { return sequencerEditor_; }
    [[nodiscard]] const SequencerEditorController& SequencerEditor() const noexcept { return sequencerEditor_; }
    static constexpr std::uint64_t kMotionOutlinerIdMask = 0x40000000ull;

    [[nodiscard]] MotionAuthoringController& MotionEditor() noexcept { return motionEditor_; }
    [[nodiscard]] const MotionAuthoringController& MotionEditor() const noexcept { return motionEditor_; }
    bool ImportExternalMotionFile(
        const std::filesystem::path& sourcePath,
        std::string_view targetFolderRel = {},
        bool openAfterImport = true,
        std::filesystem::path* outImportedAmobPath = nullptr);
    bool CreateNewMotionAsset(
        std::string_view targetFolderRel = "Motion",
        std::string_view assetName = {},
        float width = 512.0f,
        float height = 512.0f,
        bool openAfterCreate = true,
        std::filesystem::path* outCreatedAmobPath = nullptr);
    bool CreateNewAnim2dAsset(
        std::string_view targetFolderRel = "anims",
        std::string_view assetName = {},
        float pixelsPerUnit = 100.0f,
        float defaultFps = 12.0f,
        bool openAfterCreate = true,
        std::filesystem::path* outCreatedPath = nullptr);
    bool MotionViewportNormToArtboard(float normX, float normY, float& outArtX, float& outArtY) const;
    [[nodiscard]] std::string_view MotionInteractivePreviewStatus() const noexcept { return motionInteractiveStatus_; }
    bool MotionViewportArtboardToNorm(float artX, float artY, float& outNormX, float& outNormY) const;
    [[nodiscard]] FrameProfilerAndRewind& Profiler() noexcept { return profiler_; }
    [[nodiscard]] TearOffWindowManager& TearOffManager() noexcept { return tearOff_; }
    [[nodiscard]] ProjectAotPackager& AotPackager() noexcept { return packager_; }

    [[nodiscard]] InspectedAssetKind ActiveInspectedAssetKind() const noexcept { return inspectedAssetKind_; }
    [[nodiscard]] const std::string& ActiveInspectedAssetPath() const noexcept { return inspectedAssetPath_; }
    [[nodiscard]] bool IsInspectorShowingAsset() const noexcept { return inspectorShowingAsset_; }
    [[nodiscard]] EditorContextMode ActiveEditorContextMode() const noexcept { return activeEditorMode_; }
    [[nodiscard]] const TextureImportSettings& ActiveTextureImport() const noexcept { return activeTextureImport_; }
    [[nodiscard]] std::uint32_t ActiveTextureWidth() const noexcept { return activeTextureW_; }
    [[nodiscard]] std::uint32_t ActiveTextureHeight() const noexcept { return activeTextureH_; }
    [[nodiscard]] const std::vector<float>& ActiveAudioPeaks() const noexcept { return activeAudioPeaks_; }
    [[nodiscard]] std::uint32_t ActiveAudioSampleRate() const noexcept { return activeAudioSampleRate_; }
    [[nodiscard]] std::uint16_t ActiveAudioChannels() const noexcept { return activeAudioChannels_; }
    [[nodiscard]] std::uint64_t ActiveAudioFrameCount() const noexcept { return activeAudioFrameCount_; }
    [[nodiscard]] double ActiveAudioDurationSec() const noexcept { return activeAudioDurationSec_; }
    [[nodiscard]] bool IsAudioPreviewPlaying() const noexcept { return audioPreviewPlaying_; }
    [[nodiscard]] const GltfInspectStats& ActiveGltfStats() const noexcept { return activeGltfStats_; }
    [[nodiscard]] const std::string& ActiveGltfClipName() const noexcept { return activeGltfClipName_; }
    [[nodiscard]] bool IsGltfPreviewPlaying() const noexcept { return activeGltfClipPlaying_; }
    [[nodiscard]] float ActiveGltfImportScale() const noexcept { return activeGltfImportScale_; }
    [[nodiscard]] const std::string& LastCompiledGraphCode() const noexcept { return lastCompiledGraphCode_; }
    [[nodiscard]] bool LastCompiledGraphIsGlsl() const noexcept { return lastCompiledGraphIsGlsl_; }
    [[nodiscard]] std::uint64_t SelectedEntityId() const noexcept { return selectedEntityId_; }
    [[nodiscard]] float WindowDpiScale() noexcept { return appHost_.WindowHost().DpiScale(); }
    [[nodiscard]] std::string_view ActiveUiBackendName() const noexcept { return appHost_.ActiveBackendName(); }

    [[nodiscard]] StudioGizmoMode GizmoMode() const noexcept { return gizmoMode_; }
    void SetGizmoMode(StudioGizmoMode mode);
    [[nodiscard]] bool GizmoSnapEnabled() const noexcept { return gizmoSnapEnabled_; }
    void SetGizmoSnapEnabled(bool enabled);
    [[nodiscard]] bool IsSelectToolOnly() const noexcept { return gizmoSelectToolOnly_; }
    void SetSelectToolOnly(bool selectOnly);
    [[nodiscard]] bool IsRect2DGizmoMode() const noexcept { return rect2DGizmoMode_; }
    void SetRect2DGizmoMode(bool enabled);
    [[nodiscard]] bool IsMotionOnionSkinEnabled() const noexcept { return motionOnionSkinEnabled_; }
    [[nodiscard]] bool IsMotionNodeLocked(std::uint32_t nodeIdx) const noexcept { return motionLockedNodes_.count(nodeIdx) > 0u; }
    [[nodiscard]] float FlySpeed() const noexcept { return flySpeed_; }
    void SetFlySpeed(float speed) noexcept;
    [[nodiscard]] StudioVec3 EditorCameraPos() const noexcept { return cameraPos_; }
    [[nodiscard]] StudioVec3 EditorCameraTarget() const noexcept { return cameraTarget_; }
    [[nodiscard]] float EditorCameraFovDeg() const noexcept { return cameraFovDeg_; }
    [[nodiscard]] float EditorCameraOrthoHalfHeight() const noexcept { return cameraOrthoHalfHeight_; }
    [[nodiscard]] bool IsEditorCameraOrtho2D() const noexcept { return cameraOrtho2D_; }
    [[nodiscard]] bool IsMarqueeActive() const noexcept { return marqueeActive_; }
    [[nodiscard]] float SnapTranslateStep() const noexcept { return snapTranslateStep_; }
    [[nodiscard]] float SnapRotateStepDeg() const noexcept { return snapRotateStepDeg_; }
    [[nodiscard]] float SnapScaleStep() const noexcept { return snapScaleStep_; }
    void SetSnapSteps(float translateStep, float rotateStepDeg, float scaleStep);
    [[nodiscard]] bool SurfaceSnapEnabled() const noexcept { return surfaceSnapEnabled_; }
    void SetSurfaceSnapEnabled(bool enabled);
    [[nodiscard]] GizmoPivotMode PivotMode() const noexcept { return gizmoPivotMode_; }
    void SetGizmoPivotMode(GizmoPivotMode mode);
    bool SnapSelectedEntitiesToSurface();
    bool SaveCameraBookmark(int slot1To9);
    bool RecallCameraBookmark(int slot1To9);
    [[nodiscard]] bool HasCameraBookmark(int slot1To9) const noexcept;
    [[nodiscard]] const CameraBookmark& GetCameraBookmark(int slot1To9) const noexcept;

    bool SetKeybindingPreset(KeybindingPreset preset, bool saveToDisk = true);
    bool LoadKeybindingsFromConfig();
    bool SaveKeybindingsToConfig() const;
    [[nodiscard]] std::filesystem::path DefaultKeybindingsConfigPath() const;

    [[nodiscard]] bool ShowWorldGrid() const noexcept { return drawWorldGrid_; }
    [[nodiscard]] bool Show2DColliderGizmos() const noexcept { return draw2DColliderGizmos_; }
    [[nodiscard]] bool IsLocalGizmoSpace() const noexcept { return localGizmoSpace_; }
    [[nodiscard]] StudioGizmoAxis ActiveGizmoAxis() const noexcept { return activeGizmoAxis_; }
    [[nodiscard]] StudioGizmoAxis HoveredGizmoAxis() const noexcept { return hoveredGizmoAxis_; }
    [[nodiscard]] const std::string& ActiveLanguageCode() const noexcept { return activeLanguageCode_; }
    [[nodiscard]] const TimelineClip& ActiveSequencerClip() const noexcept { return sequencerEditor_.Clip(); }
    [[nodiscard]] const AotCookReport& LastAotCookReport() const noexcept { return lastAotReport_; }
    [[nodiscard]] const ScriptReloadStats& LastReloadStats() const noexcept { return lastReloadStats_; }
    [[nodiscard]] StudioCursorShape CurrentCursorShape() const noexcept { return currentCursorShape_; }
    [[nodiscard]] const DeleteImpactReport& LastDeleteImpactReport() const noexcept { return lastDeleteImpactReport_; }
    [[nodiscard]] const std::vector<std::string>& LastAssetReferencerPaths() const noexcept { return lastAssetReferencerPaths_; }
    [[nodiscard]] const std::vector<std::string>& LastCodeCompletions() const noexcept { return lastCodeCompletions_; }
    [[nodiscard]] const std::string& LastCodeHoverText() const noexcept { return lastCodeHoverText_; }
    [[nodiscard]] const std::filesystem::path& ActiveScriptPath() const noexcept { return activeScriptPath_; }
    [[nodiscard]] const std::filesystem::path& ActiveXamlPath() const noexcept { return activeXamlPath_; }
    [[nodiscard]] const std::filesystem::path& ActiveScenePath() const noexcept { return activeScenePath_; }
    [[nodiscard]] const std::filesystem::path& ActiveMotionPath() const noexcept { return activeMotionPath_; }
    [[nodiscard]] const std::vector<std::filesystem::path>& OpenScriptTabs() const noexcept { return openScriptTabs_; }
    [[nodiscard]] const std::vector<std::filesystem::path>& OpenXamlTabs() const noexcept { return openXamlTabs_; }
    [[nodiscard]] const std::vector<OpenDocumentTab>& OpenDocumentTabs() const noexcept { return openDocumentTabs_; }
    [[nodiscard]] const std::string& ActiveDocumentRelPath() const noexcept { return activeDocumentRelPath_; }
    [[nodiscard]] bool IsSplitGameViewEnabled() const noexcept { return splitGameViewEnabled_; }
    [[nodiscard]] bool IsPieCameraEjected() const noexcept { return pieCameraEjected_; }
    [[nodiscard]] bool IsOutlinerRemotePieMode() const noexcept { return outlinerRemotePieMode_; }
    [[nodiscard]] const std::string& LastGizmoSnapReadout() const noexcept { return gizmoSnapReadoutText_; }
    [[nodiscard]] std::size_t LastHardwareGizmoLineCount() const noexcept { return lastHardwareGizmoLineCount_; }
    [[nodiscard]] bool IsTilemapDrawerOpen() const noexcept { return tilemapDrawerOpen_ && !IsTilemapEditingLocked(); }
    [[nodiscard]] bool IsXamlSampleDataEnabled() const noexcept { return xamlSampleDataEnabled_; }
    [[nodiscard]] const std::string& ActiveDesignDataPreset() const noexcept { return activeDesignDataPreset_; }
    [[nodiscard]] bool IsCompanionSplitActive() const noexcept { return companionSplitActive_; }
    [[nodiscard]] bool IsXamlStoryboardRecEnabled() const noexcept { return xamlStoryboardRecEnabled_; }
    [[nodiscard]] const std::filesystem::path& CompanionScriptPath() const noexcept { return companionScriptPath_; }
    [[nodiscard]] const std::vector<BreadcrumbEntry>& BreadcrumbStack() const noexcept { return breadcrumbStack_; }
    [[nodiscard]] const std::vector<std::uint8_t>& LastMotionTearOffRgba() const noexcept { return lastMotionTearOffRgba_; }
    [[nodiscard]] const std::string& ActivePreviewXamlMarkupForTest() const {
        lastPreviewMarkupCache_ = BuildActiveXamlPreviewMarkup();
        return lastPreviewMarkupCache_;
    }
    [[nodiscard]] const StudioGizmoDrawList& LastPluginGizmos() const noexcept { return lastPluginGizmos_; }
    [[nodiscard]] const StudioGizmoDrawList& LastMotionGizmos() const noexcept { return lastMotionGizmos_; }

private:
    [[nodiscard]] bool ProjectUsesExternalRuntime() const;
    bool EnsureProjectRuntimeHost(std::string* outError);
    bool SyncSceneViewportSizeToLayout();
    bool SyncMotionViewportSizeToLayout();
    bool SyncGameViewportSizeToLayout();
    [[nodiscard]] bool IsGameViewportVisible() const noexcept;
    bool SyncXamlPreviewViewportSizeToLayout();
    bool SyncSequencerViewportSizeToLayout();
    void RenderSceneViewportAndPublishTexture();
    void RenderMotionViewportIfNeeded(bool forceRender = false);
    void SyncMotionStructureEditorsToUi(int mode, std::uint32_t nodeIndex, bool open = true);
    void SyncMotionScopeSelectorsToUi();
    bool SetMotionScopeDocument(aero::VisualNodeId node,
        const std::shared_ptr<aero::motion::MotionDocumentOwner>& doc);
    bool SetMotionInteractivePreview(bool enabled);
    void RouteMotionInteractivePointer(float x, float y, int phase);
    void TickMotionInteractivePreview(float dt);
    void SyncMotionScrubNodePlayback(bool forceSeek);
    void RenderGameViewportAndPublishTexture();
    void RenderSceneViewportIfNeeded(bool forceRender = false);
    void RenderGameViewportIfNeeded(bool forceRender = false);
    void PollExternalViewportFrame();
    void RenderXamlPreviewViewportIfNeeded(bool forceRender = false);
    void SyncXamlRenderDiagnosticsToUi(bool inlinePreview, bool force = false);
    void SyncXamlFocusGraphToUi(bool inlinePreview, bool force = false);
    void RenderSequencerViewportIfNeeded(bool forceRender = false);
    void FrameOpened2DScene();
    void SyncEditorCameraToExternalHost();
    void SyncInspectorIdentityHeaderToUi();
    [[nodiscard]] realscript::text::AssetGuid ResolveBuildEntryGuid() const;
    void SyncBuildPublishStateToUi(bool runFreshValidation = false);
    [[nodiscard]] std::string ResolveCurrentInspectorBackLabel() const;
    [[nodiscard]] bool IsVisualNodeTreeVisible(aero::VisualNodeId nid) const noexcept;
    [[nodiscard]] bool IsShellPaneVisible(std::string_view paneId) const noexcept;
    [[nodiscard]] bool HasContinuousDesktopActivity() const noexcept;
    bool EvaluateCodeHoverAt(int line0, int col0);
    void SyncGameViewportHudToUi();
    void FinishPlayStart();
    void PollExternalPlayStart();
    void FinishPlayStop(bool keepTweaks, bool sceneRestoredByHost);
    [[nodiscard]] bool IsTilemapEditingLocked() const noexcept;
    void SyncTilemapPreviewLockToUi();
    bool FinishTilemapStroke(bool refreshViewport);
    bool ProcessPendingUiMailbox();
    bool QueueProjectSwitch(std::filesystem::path target);
    void ProcessPendingProjectSwitch();
    void UpdateProjectSwitchOverlay(int phase, std::string_view detail);
    void PulseProjectSwitchUi();
    bool OpenProjectImpl(const std::filesystem::path& projectDir, std::string* outError,
        AssetDatabase* preparedAssets);
    std::optional<std::filesystem::path> pendingProjectSwitch_;
    bool projectSwitchRunning_ = false;
    void SelectSceneEntity(std::uint64_t entityId, bool deferUi, bool outlinerContext = false);
    void SyncSceneSelectionToUi();
    void ApplyDeferredSceneSelectionUi();
    void PollBackgroundAssetChanges();
    void DrainRuntimeDiagnosticsToConsole();
    void OpenScriptInTab(const std::filesystem::path& absPath, bool activatePane);
    void SyncScriptTabsToUi();
    void SyncProjectLanguageContext();
    void OpenXamlInTab(const std::filesystem::path& absPath, bool activatePane);
    bool ApplyXamlBufferPatch(const std::filesystem::path& owner,
                              const std::string& expected, const std::string& replacement);
    void SyncXamlTabsToUi();
    static const char* DocumentKindTag(DocumentAssetKind kind) noexcept;
    std::string RelativeProjectPath(const std::filesystem::path& absPath) const;
    bool IsDocumentTabDirty(const OpenDocumentTab& tab) const;
    void OpenOrFocusDocumentTab(
        const std::filesystem::path& absPath,
        DocumentAssetKind kind,
        bool activateStage,
        std::string_view displayNameOverride = {});
    bool CloseDocumentTab(std::string_view relPath, bool force);
    void SyncDocumentTabsToUi();
    bool PushDrillDown(
        const std::filesystem::path& targetAbsPath,
        DocumentAssetKind targetKind,
        std::uint64_t hostEntityId = 0u,
        std::int32_t hostXamlElemId = -1);
    bool PopDrillDown();
    bool PopToBreadcrumb(std::size_t index);
    void SyncBreadcrumbsToUi();
    void CaptureHudBackdropForMotion();
    bool CaptureEyedropperSnapshot();
    [[nodiscard]] std::string SampleEyedropperPixelHex(float dipX, float dipY) const;
    void SyncInspectorVmBindingsToUi();
    void SyncDesignDataPresetToUi();
    struct XamlDatasetContext {
        std::filesystem::path ownerFile;
        std::string collectionPointer;
        std::int32_t itemTemplate = -1;
        std::int32_t consumer = -1;
    };
    [[nodiscard]] XamlDatasetContext ResolveXamlDatasetContext() const;
    [[nodiscard]] std::string XamlDatasetTargetIdentity(const XamlDatasetContext& dataset) const;
    void SyncXamlDesignDataCardToUi();
    void SyncXamlLocalePreviewToUi();
    void ApplyMotionDesignDataPreset(std::string_view presetName);
    [[nodiscard]] std::filesystem::path ResolveCompanionScriptForActiveDocument(
        std::string* outSuggestedRelPath = nullptr) const;
    void SyncCompanionScriptSplitToUi(
        bool needsCreateOrSelect = false,
        std::string_view suggestedRel = {});
    bool SaveCompanionScript(std::string_view code);
    bool HandleViewportDoubleClick(float normX, float normY);
    [[nodiscard]] std::string BuildActiveXamlPreviewMarkup(std::string_view liveGroup = {}) const;
    [[nodiscard]] std::filesystem::path ResolvePairedXamlCodeBehindPath() const;
    void SyncSceneViewportOverlaysToUi();
    void SyncHardwareGizmosToUi();
    void HandleViewportPointerDown(float normX, float normY, int button, int modifiers);
    void HandleViewportPointerDownEx(float normX, float normY, int button, int modifiers, bool spacePan = false);
    void HandleViewportPointerMove(float normX, float normY, int modifiers, bool leftHeld = true);
    void HandleViewportPointerUp(float normX, float normY, int button);
    void HandleViewportWheel(float wheelDelta, float normX = 0.5f, float normY = 0.5f);
    void HandleViewportWheelEx(
        float wheelDeltaX,
        float wheelDeltaY,
        int modifiers,
        bool fromUi,
        float normX = 0.5f,
        float normY = 0.5f);
    [[nodiscard]] bool IsMotionPenMode() const noexcept;
    [[nodiscard]] float MotionPenUnitsPerPixel() const;
    bool CommitMotionPenDraft(bool closed);
    [[nodiscard]] bool IsMotionPointEditMode() const noexcept;
    void BeginMotionPointPointer(float artX, float artY, int modifiers);
    void RefreshMotionPointCursor(float artX, float artY);
    bool DeleteActiveMotionPoint();
    bool ChangeActiveMotionPointKind(int kind);
    void SyncAfterMotionPointEdit();
    void MoveMotionPointPointer(float artX, float artY);
    void EndMotionPointPointer(bool cancel);
    void DrawMotionPointOverlay(std::vector<std::uint8_t>& rgba, std::uint32_t w, std::uint32_t h,
        float ox, float oy, float scale, const std::vector<aero::motion::MotionMat2D>& poseMats);
    [[nodiscard]] bool IsMotionVectorTransformMode() const noexcept;
    bool BeginMotionNodeDrag(std::uint32_t node, StudioGizmoAxis axis, float artX, float artY);
    bool BeginMotionVectorViewportInteraction(float artX, float artY);
    void UpdateMotionVectorViewportDrag(float artX, float artY, int modifiers);
    void DrawMotionVectorTransformOverlay(std::vector<std::uint8_t>& rgba, std::uint32_t w, std::uint32_t h,
                                          float originX, float originY, float scale) const;
    void HandleMotionViewportPointerDown(float normX, float normY, int button, int modifiers);
    void HandleMotionViewportPointerMove(float normX, float normY, int modifiers);
    void HandleMotionViewportPointerUp(float normX, float normY, int button);
    void HandleMotionViewportWheel(float wheelDelta, float normX = 0.5f, float normY = 0.5f);
    void HandleViewportKeyInput(std::uint16_t aeroKeyCode, std::uint8_t modifiers, bool isDown);
    void SetViewportFlyInputState(std::uint32_t mask, bool shiftHeld);
    void StepViewportCamera(float dtSeconds);
    void ClearViewportNavState();
    void CancelViewportMarquee();
    bool CancelActiveGizmoDrag();
    void SyncKeybindingsToUi();
    void SyncMarqueeOverlayToUi(bool visible, float x0, float y0, float x1, float y1);
    void FocusCameraOnSelected();
    [[nodiscard]] bool FindNodeLocalPosition(std::uint64_t nodeId, StudioVec3& outPos) const;
    [[nodiscard]] bool ViewportNormToWorld2D(float normX, float normY, float& outWorldX, float& outWorldY) const;
    struct TilemapBrushSample { int tx = 0; int ty = 0; int tileId = 0; };
    bool PaintTilemapCellsAtGrid(
        std::uint64_t entityId,
        int layerIdx,
        int tx,
        int ty,
        int mode,
        bool recordUndo = true,
        const TilemapBrushSample* samples = nullptr,
        std::size_t sampleCount = 0u);
    bool PaintTilemapRectRegion(
        std::uint64_t entityId,
        int layerIdx,
        int x0,
        int y0,
        int x1,
        int y1,
        int tileId,
        bool recordUndo = true);
    bool PaintTilemapLineRegion(
        std::uint64_t entityId,
        int layerIdx,
        int x0,
        int y0,
        int x1,
        int y1,
        bool erase = false,
        bool recordUndo = true);
    bool PaintTilemapScatterRegion(
        std::uint64_t entityId,
        int layerIdx,
        int tx,
        int ty,
        bool recordUndo = true);
    bool PlaceTilemapDoodadAtGrid(
        std::uint64_t gridOrLayerId,
        int tx,
        int ty,
        int doodadId);
    void ReevaluateDerivedTilemapLayers(std::uint64_t gridOrLayerEntityId, bool synchronizeRuntime = true);
    void BeginTilemapChunkStroke();
    void CommitTilemapChunkStroke(std::string_view actionLabel, bool refreshInspector = true);
    void SyncGizmoToolbarToUi();
    void SyncOutlinerToUi(bool runtimeRefreshOnly = false, FrameProfileSample* frameProfile = nullptr);
    void SyncInspectorToUi(bool syncTilemapPalette = true, bool runtimeRefreshOnly = false);
    void SyncAssetBrowserToUi();
    bool InspectAsset(std::string_view relPath);
    void ClearInspectedAsset();
    void ShowEntityInspectorMode();
    void SyncAssetInspectorToUi();
    void SyncContextInspectorToUi();
    void SyncXamlContextInspectorToUi(bool selectionOnly = false);
    void SyncScriptContextInspectorToUi();
    void SyncGraphOverviewInspectorToUi();
    void SyncSequencerContextInspectorToUi();
    void SyncSceneAssetInspectorToUi(std::string_view relPath);
    void RenderAssetPreviewAndPublishTexture();
    void SyncProfilerToUi();
    void SyncSequencerToUi();
    void SyncSequencerPlaybackTickToUi();
    void SyncMotionToUi();
    void SyncAnim2dPanels(Anim2DSyncMask mask);
    void SyncMotionPlaybackTickToUi();
    void SyncMotionStageToUi();
    void SyncMotionHierarchyToUi();
    void SyncMotionStateMachineToUi();
    void SyncMotionTimelineToUi();
    void SyncAnim2dAtlasSlicesToUi();
    void SyncSceneAtlasSlicerToUi(std::string_view texPath, std::string_view activeSlice);
    void SyncAnim2dEventScriptsToUi();
    void SyncAnim2dBlendSpaceToUi();
    void SyncMotionContextInspectorToUi();
    void SyncMotionNodeInspectorToUi();
    void SyncMotionStateInspectorToUi();
    void SyncXamlResourcesToUi();
    bool SaveActiveMotion(std::string* outError = nullptr);
    bool SaveActiveSequencer(std::string* outError = nullptr);
    bool SaveActiveGraph(std::string* outError = nullptr);
    void SnapshotCurrentDocumentBuffer();
    bool RestoreDocumentFromTab(const OpenDocumentTab& tab, bool activateStage);
    bool EnterPrefabIsolationByPath(std::string_view relPath);
    bool ExitPrefabIsolation(bool saveChanges);
    struct SoftwareViewportTexCacheEntry {
        bridge::StudioImageData img{};
        TextureImportSettings imp{};
        std::int64_t mtimeTicks = 0;
        bool valid = false;
    };
    struct MotionCompanionSocketSprite {
        std::string socketName;
        std::string texturePath;
        std::string sliceName;
        float sizeW = 0.5f;
        float sizeH = 0.5f;
        float localPosX = 0.0f;
        float localPosY = 0.0f;
        int sortingOrder = 25;
        StudioColor color{1.0f, 1.0f, 1.0f, 1.0f};
        bool syncRotation = true;
        bool syncFlip = true;
        bool inheritVisibility = true;
    };
    struct MotionCompanionSpriteInfo {
        bool valid = false;
        std::string sourceAscenePath;
        std::string texturePath;
        std::string sliceName;
        float sizeW = 1.0f;
        float sizeH = 1.0f;
        float pixelsPerUnit = 100.0f;
        int sortingOrder = 0;
        StudioColor color{1.0f, 1.0f, 1.0f, 1.0f};
        std::vector<MotionCompanionSocketSprite> socketSprites;
    };
    struct WavWaveformCacheEntry {
        std::int64_t mtimeTicks = 0;
        float durationSec = 0.0f;
        std::string peaksCsv;
        std::string label;
        bool valid = false;
    };
    const WavWaveformCacheEntry* LoadCachedWavWaveform(const std::string& relPath);
    const SoftwareViewportTexCacheEntry* LoadCachedViewportTexture(const std::string& relPath);
    void ResolveMotionCompanionSpriteIfNeeded();
    void AttachMotionPreviewWorld();
    bool RenderMotionViewportAndPublishTexture();
    bool OpenMotionAssetFile(const std::filesystem::path& absPath, bool activatePanes = true);
    void ApplyTimelinePreviewSample(std::uint64_t entityId, std::string_view propPath, float value);
    void ClearTimelinePreview();
    void ClearTimelinePreviewOnContextChange();
    bridge::SchemaDocumentModel::PreviewProperties timelinePreviewProperties_;
    std::filesystem::path timelinePreviewScenePath_;
    std::filesystem::path timelinePreviewClipPath_;
    std::uint64_t timelinePreviewRevision_ = 0u;
    int timelinePreviewMode_ = -1;
    void SyncVisualGraphToUi();
    void SyncTilemapPaletteToUi();
    void SyncTileInspectorToUi();
    bool ApplySelectedTilemapCellEdit(std::string_view op, const EditorCommandPayload& payload);
    [[nodiscard]] bool ResolveActiveTilesetImport(
        std::string& outRelPath,
        std::filesystem::path& outImportPath,
        TextureImportSettings& outSettings,
        int& outCols,
        int& outRows,
        int& outTexW,
        int& outTexH,
        std::string& outTilesetUri) const;
    [[nodiscard]] bool ResolveActiveTileSetDocument(
        TileSetDocument& outDoc,
        std::filesystem::path& outAbsTileSetPath,
        std::string& outRelTileSetPath) const;
    bool MutateInspectedTilesMetadata(std::string_view propName, const EditorCommandPayload& payload);
    void RenderShaderPreviewAndPublishTexture();
    bool RefreshXamlVisualBounds();
    void SyncXamlDesignerBoundsAndAdornerToUi();
    void SyncXamlDesignerSelectionToUi();
    void SyncXamlDesignerToUi(bool pushSourceBuffer = false, bool deferValidation = false,
                              std::string_view playState = {}, std::string_view fromState = {});
    void PublishXamlDiagnostics(const std::vector<XamlDiagnostic>& diagnostics);
    void CancelPendingXamlValidation();
    void PollXamlValidation();
    [[nodiscard]] std::uint64_t PickViewportEntityAtNorm(float normX, float normY);
    [[nodiscard]] std::string ResolveScriptTypeForAssetPath(std::string_view relPath) const;
    void SyncVisibleAssetThumbnails();
    void UnregisterCachedAssetThumbnails();
    bool TryAutoKeyPropertyCommit(std::uint64_t entityId, std::string_view propPath, float floatVal);
    bool InsertXamlPaletteControl(std::string_view controlKind);
    void SyncStatusBarToUi();
    void SyncWindowTitle();
    void SyncDebuggerToUi();
    void SyncCodeBreakpointsToUi();
    void SyncProjectHubToUi();
    void SyncProjectSettingsToUi();
    void SyncPluginsToUi();
    void SyncOrientationCubeToUi();
    void RefreshDebugProgramBinding();
    void AttachDebuggerToActiveRuntime();
    void PollAndAutoRedockClosedTearOffWindows();
    void SyncActiveTearOffWindows();
    void PruneSelectedEntities();
    void PruneLockedInspectorEntities();
    void SyncUndoHistoryToUi();
    bool TickDocumentRecovery(double dtSeconds);
    void SyncAutoSaveToUi();
    void CaptureSavedSceneContent();
    void SyncValidationToUi();
    void UpdateMouseCursor(bool isBusy = false);
    std::vector<realscript::compiler::SourceFile> GatherProjectScriptsAndGraphs();
    std::vector<realscript::compiler::SourceFile> GatherPluginSources();
    void ConfigurePluginHostCallbacks();
    void RefreshAfterPluginMutation();
    void RunCustomAssetImportersForModified(const std::vector<realscript::text::AssetGuid>& guids);
    void RegisterScriptTypesIntoSchemaRegistry();
    void UpdateUiPreviewRunnerContext();
    void RegisterCoreCommands();
    void RegisterCommandHandler(std::string id, EditorCommandHandler fn);
    void RegisterMotionAndSequencerCommands();
    void RegisterGraphAndTilemapCommands();
    void RegisterXamlDesignerCommands();
    void RegisterInspectorAndSafetyCommands();
    void PruneSelectedSequencerKeys();
    void SyncAfterUndoRedo();
    bool CreateTilemapLayerEntity(
        std::uint64_t preferredGridOrLayerId,
        std::string_view layerKindStr,
        std::string_view explicitName);
    bool BindTilemapAtlas(
        const std::vector<std::uint64_t>& nodes,
        std::string_view requestedCard,
        std::string path);
    [[nodiscard]] std::vector<KeyframeRef> ParseSequencerKeyframeRefs(const EditorCommandPayload& payload) const;
    bool HandleTilemapPaintCellCommand(std::string_view inlineArgs, const EditorCommandPayload& payload);

    WorkbenchConfig config_;
    aero::AeroAppHost appHost_;
    aero::VisualNodeId sceneViewportNodeId_{};
    aero::VisualNodeId motionViewportNodeId_{};
    aero::VisualNodeId gameViewportNodeId_{};
    aero::VisualNodeId gameViewportStageNodeId_{};
    aero::VisualNodeId sequencerViewportNodeId_{};
    aero::VisualNodeId xamlCanvasHostNodeId_{};
    aero::VisualNodeId xamlPreviewSurfaceNodeId_{};
    aero::VisualNodeId xamlBackdropImageNodeId_{};
    aero::VisualNodeId cameraPipImageNodeId_{};
    bool xamlInlinePreviewActive_ = false;
    bool xamlFocusGraphOn_ = false;
    std::array<bridge::LiveXamlFocusGraph, 2> lastXamlFocusGraph_{};
    bool xamlDiagnosticsHudOn_ = false;
    bool xamlDiagnosticsBoundsOn_ = false;
    bool xamlDiagnosticsSafeOn_ = false;
    std::array<bool, 2> lastXamlDiagnosticsLocal_{};
    std::array<std::string, 2> lastXamlDiagnosticsHud_{};
    std::array<std::string, 2> lastXamlDiagnosticsBounds_{};
    std::vector<std::pair<aero::VisualNodeId, std::string>> paneRootNodes_;

    EditorTransactionBus transactionBus_;
    EditorCommandBus commandBus_;
    KeybindingRegistry keybindings_;
    EditorDragDropService dragDrop_;
    AssetDatabase assetDb_;

    // Decoupled Bridge SPI layer (100% engine-free)
    bridge::ComponentSchemaRegistry schemaRegistry_;
    bridge::SchemaDocumentModel schemaDoc_;
    bridge::StageBackdropSurface backdropSurface_{"viewport://scene_main"};
    bridge::AssetPreviewRegistry previewRegistry_;
    std::unique_ptr<bridge::StandaloneUiPreviewRunner> uiPreviewRunner_;
    std::unique_ptr<bridge::ExternalProcessRuntimeBridge> externalRuntimeBridge_;

    std::filesystem::path activeScenePath_;
    std::filesystem::path preIsolationScenePath_;
    std::string savedSceneContent_;
    std::string preIsolationSavedSceneContent_;
    bool preIsolationSceneWasDirty_ = false;
    mutable std::uint64_t cachedSceneDirtyRevision_ = ~std::uint64_t{0};
    mutable bool cachedSceneDirty_ = false;
    std::filesystem::path activeScriptPath_;
    std::filesystem::path activeXamlPath_;
    std::filesystem::path activeGraphPath_;
    std::filesystem::path activeSequencerPath_;
    std::filesystem::path activeMotionPath_;
    std::vector<std::filesystem::path> openScriptTabs_;
    std::unordered_map<std::string, std::string> scriptBuffersByPath_;
    std::unordered_map<std::string, std::string> scriptSavedBuffersByPath_;
    struct XamlTemplateReturn {
        std::filesystem::path callerFile, destinationFile;
        std::vector<std::size_t> callerSelection, callerIsolation, destinationScope;
        std::string callerSourceTag, callerName, callerIdentity;
        bool hasCallerIsolation = false;
    };
    std::vector<XamlTemplateReturn> xamlTemplateReturns_;
    std::vector<std::filesystem::path> openXamlTabs_;
    std::unordered_map<std::string, std::string> xamlBuffersByPath_;
    std::unordered_map<std::string, std::string> xamlSavedBuffersByPath_;
    std::unordered_map<std::string, std::vector<std::uint8_t>> motionBuffersByPath_;
    std::unordered_map<std::string, std::vector<std::uint8_t>> motionSavedBytesByPath_;
    std::unordered_map<std::string, std::string> graphBuffersByPath_;
    std::unordered_map<std::string, std::string> graphSavedBuffersByPath_;
    std::unordered_map<std::string, std::string> seqBuffersByPath_;
    std::unordered_map<std::string, std::string> seqSavedBuffersByPath_;
    std::vector<OpenDocumentTab> openDocumentTabs_;
    std::string activeDocumentRelPath_;
    std::string lastVisualDocumentRelPath_;
    std::vector<BreadcrumbEntry> breadcrumbStack_;
    bool suppressingBreadcrumbReset_ = false;
    bool xamlStoryboardRecEnabled_ = false;
    bool xamlLiveBackdropEnabled_ = false;
    std::string activeDesignDataPreset_ = "Default";
    mutable std::string lastPreviewMarkupCache_;
    std::unordered_map<std::string, float> motionSavedPreviewInputs_;
    bool companionSplitActive_ = false;
    std::filesystem::path companionScriptPath_;
    std::unordered_map<std::string, std::string> motionInputBindings_;
    std::unordered_map<std::string, std::string> motionEventBindings_;
    bool splitGameViewEnabled_ = false;
    bool tilemapDrawerOpen_ = false;
    bool tilemapBrushEnabled_ = false;
    int tilemapBrushMode_ = 11; // 0=Brush,1=Eraser,2=Rect,3=Flood,4=Eyedropper,5=Line,6=Terrain,7=Scatter,8=Doodad,9=Elevation,10=CellPolyEdit,11=PickCell
    int tilemapNavShape_ = 0;  // 0=Full,1=Tri,2=Half,3=Chamfer,4=Diamond,5=CustomPolygon
    bool tilemapNavInvert_ = false;
    int tilemapEditCellTx_ = 0;
    int tilemapEditCellTy_ = 0;
    // Terrain diagnostics are editor-only; endpoints are global quarter-cell indices.
    std::uint64_t terrainProbeLayer_ = 0u;
    int terrainProbeX_ = -1, terrainProbeY_ = -1;
    int terrainProbeEndX_ = -1, terrainProbeEndY_ = -1;
    std::vector<std::pair<int, int>> terrainProbePath_;
    bool terrainProbeCanBuild_ = false;
    bool tilemapHasEditCell_ = false;
    int tilemapPolyDragVertex_ = -1;
    int tilemapPolyHoverVertex_ = -1;
    int tilemapActiveTileId_ = 1;
    int tilemapStampCols_ = 1;
    int tilemapStampRows_ = 1;
    std::string tilemapStampCsv_ = "1";
    int tilemapActiveLayer_ = 0;
    bool tilemapLayerVisible_ = true;
    std::unordered_map<int, bool> tilemapLayerVisibleByIdx_;
    bool tilemapPlaceFlipH_ = false;
    bool tilemapPlaceFlipV_ = false;
    int tilemapPlaceRot90_ = 0;
    int tilemapPlaceElevation_ = 0;
    int tilemapActiveSourceId_ = 0;
    int tilemapActiveTerrainSetId_ = 1;
    int tilemapActiveTerrainId_ = 0;
    int tilemapActiveDoodadId_ = 0;
    bool tilemapDimInactiveLayers_ = false;
    int tilemapDebugOverlayMode_ = 0; // 0=Off,1=Walkable,2=Buildable,3=Elevation,4=Chunks
    std::string tilemapSearchFilter_;
    std::string tilemapTagFilter_;
    int tilemapHoverTx_ = 0;
    int tilemapHoverTy_ = 0;
    bool tilemapHoverValid_ = false;
    bool tilemapHoverAltEyedropper_ = false;
    bool tilemapHoverShiftLine_ = false;
    bool tilemapViewportPainting_ = false;
    int tilemapPaintStartTx_ = 0;
    int tilemapPaintStartTy_ = 0;
    int tilemapPaintLastTx_ = -999999;
    int tilemapPaintLastTy_ = -999999;
    std::string tilemapPaintBeforeSceneText_;
    struct TilemapPropDeltaKey {
        std::uint64_t entityId = 0u;
        std::string cardId;
        std::string propKey;
        bool operator==(const TilemapPropDeltaKey& o) const noexcept {
            return entityId == o.entityId && cardId == o.cardId && propKey == o.propKey;
        }
    };
    std::vector<TilemapPropDeltaEntry> tilemapStrokeDeltas_;
    std::vector<std::uint64_t> tilemapStrokeDerivedTargets_;
    TileSetDocument activeTileSetDoc_{};
    std::filesystem::path activeTileSetFilePath_;
    std::string activeTileSetRelPath_;
    std::vector<std::string> registeredTilesetUris_;
    struct PaletteAtlas {
        std::filesystem::path path;
        std::string uri;
        std::filesystem::file_time_type modified;
        std::uintmax_t fileSize = 0;
        int width = 0;
        int height = 0;
    };
    std::optional<PaletteAtlas> tilemapPaletteAtlas_;
    std::optional<PaletteAtlas> anim2dAtlasCache_;
    std::string activeAtlasSlicerTexPath_;
    bool inspectorShowingTile_ = false;
    int inspectedTileId_ = 1;
    std::vector<int> inspectedTileIds_;
    int inspectedTileStampCols_ = 1;
    int inspectedTileStampRows_ = 1;
    bool xamlSampleDataEnabled_ = true;
    std::unordered_map<std::string, std::string> xamlLiveSampleOverrides_;
    struct XamlDatasetDraft {
        std::filesystem::path target;
        std::optional<std::string> expected;
        std::string seed;
        std::string working; // Last valid authored bytes; the artboard never sees invalid text.
        std::optional<std::string> invalidRaw;
        std::string error; // I/O or configuration failure, not a JSON validation error.
        std::uint64_t revision = 0;
        bool preview = false;
        std::vector<std::string> undoStack;
    };
    std::unordered_map<std::string, XamlDatasetDraft> xamlDatasetDrafts_;
    std::uint64_t nextXamlDatasetRevision_ = 0;
    std::string activePreviewVsmGroup_;
    std::string xamlAuthoringResourceStoryboard_;
    std::string activePreviewVsmState_;
    std::vector<std::pair<std::string, std::string>> activePreviewVsmGroupStates_;
    std::string activePreviewThemeDictPath_;
    struct XamlLocalePreviewState {
        std::string dictionary;
        bool rtl = false;
    };
    std::unordered_map<std::string, XamlLocalePreviewState> xamlLocalePreviews_;
    std::vector<std::pair<std::string, std::string>> xamlLocaleUiEntries_;

    LanguageWorkbenchBridge langBridge_;
    XamlLanguageService xamlLanguageService_;
    XamlTemplateAndResourceService xamlTemplateService_;
    XamlVsmAndStoryboardCodec xamlVsmCodec_;
    XamlDesignDataSynthesizer xamlDataSynth_;
    XamlDesignerController xamlController_;
    VisualGraphEditorController graphEditor_;
    SequencerEditorController sequencerEditor_;
    std::unique_ptr<aero::VisualWorld> motionPreviewWorld_;
    aero::VisualNodeId motionPreviewRootId_{};
    aero::VisualNodeId motionPreviewNodeId_{};
    aero::VisualNodeId motionScrubNodeId_{};
    MotionAuthoringController motionEditor_;
    std::uint64_t lastMotionScrubDocPatchRev_ = ~0ull;
    std::uint32_t lastMotionScrubClipIdx_ = 0xFFFFFFFFu;
    float lastMotionScrubTimeSec_ = -1.0f;
    bool motionScrubForceSeek_ = false;
    bool lastMotionScrubWasPlaying_ = false;
    std::uint64_t lastMotionRenderedFrame_ = ~0ull;
    std::string lastSyncedMotionSmLayer_;
    std::string lastSyncedMotionSmCurrent_;
    std::string lastSyncedMotionSmPrev_;
    std::string lastSyncedMotionSmActive_;
    float lastSyncedMotionSmBlend_ = -1.0f;
    std::string motionCompanionCacheKey_;
    MotionCompanionSpriteInfo motionCompanionSprite_{};
    FrameProfilerAndRewind profiler_;
    std::chrono::steady_clock::time_point lastProfilerMemorySampleAt_{};
    std::uint32_t profilerHostMemoryPid_ = 0u;
    std::optional<bridge::ProcessMemoryUsage> studioMemorySample_;
    std::optional<bridge::ProcessMemoryUsage> hostMemorySample_;
    TearOffWindowManager tearOff_;
    ProjectAotPackager packager_;

    // Viewport state & lightweight camera proxy (used for UI overlays / forwarded to external host)
    std::uint32_t sceneViewportW_ = 800u;
    std::uint32_t sceneViewportH_ = 480u;
    std::uint32_t motionViewportW_ = 800u;
    std::uint32_t motionViewportH_ = 480u;
    std::uint32_t gameViewportW_ = 800u;
    std::uint32_t gameViewportH_ = 450u;
    std::uint32_t xamlPreviewViewportW_ = 800u;
    std::uint32_t xamlPreviewViewportH_ = 480u;
    std::uint32_t sequencerViewportW_ = 800u;
    std::uint32_t sequencerViewportH_ = 450u;
    std::uint64_t lastPublishedSceneRevision_ = 0u;
    std::uint64_t lastSoftwareSceneHash_ = 0u;
    std::uint64_t lastPublishedMotionRevision_ = 0u;
    std::uint64_t lastPublishedMotionPatchRevision_ = 0u;
    std::uint64_t lastPublishedGameRevision_ = 0u;
    std::uint64_t lastPublishedXamlPreviewRevision_ = 0u;
    std::uint64_t lastPublishedSequencerRevision_ = 0u;
    std::uint64_t lastSoftwareSequencerHash_ = 0u;
    std::vector<std::uint8_t> lastSceneTearOffRgba_;
    std::uint32_t lastSceneTearOffW_ = 0u;
    std::uint32_t lastSceneTearOffH_ = 0u;
    std::vector<std::uint8_t> capturedHudBackdropRgba_;
    std::uint32_t capturedHudBackdropW_ = 0u;
    std::uint32_t capturedHudBackdropH_ = 0u;
    std::vector<std::uint8_t> lastMotionTearOffRgba_;
    std::vector<std::uint8_t> lastGameTearOffRgba_;
    bridge::ViewportFrameOutput lastExternalFrameCache_{};
    std::optional<std::uint64_t> lastExternalFramePollFrame_;
    bool externalViewportUsesGameSize_ = false;
    bridge::ViewportFrameMetadata latestViewportMeta_{};

    StudioVec3 cameraPos_{0.0f, 3.5f, 8.5f};
    StudioVec3 cameraTarget_{0.0f, 0.5f, 0.0f};
    float cameraFovDeg_ = 60.0f;
    float cameraOrthoHalfHeight_ = 6.0f;
    bool cameraOrtho2D_ = false;

    StudioGizmoMode gizmoMode_ = StudioGizmoMode::Translate;
    StudioShadingMode shadingMode_ = StudioShadingMode::Lit;
    bool gizmoSnapEnabled_ = false;
    bool gizmoSelectToolOnly_ = false;
    bool rect2DGizmoMode_ = false;
    GizmoPivotMode gizmoPivotMode_ = GizmoPivotMode::Pivot;
    float snapTranslateStep_ = 0.5f;
    float snapRotateStepDeg_ = 15.0f;
    float snapScaleStep_ = 0.25f;
    bool surfaceSnapEnabled_ = false;
    bool drawWorldGrid_ = true;
    bool draw2DColliderGizmos_ = false;
    bool drawColliderGizmos_ = false;
    bool drawCameraGizmos_ = false;
    bool drawLightGizmos_ = false;
    bool navMeshGizmosEnabled_ = false;
    std::size_t bakedNavMeshCellCount_ = 0u;
    std::vector<StudioVec3> bakedNavMeshCellCenters_;
    float bakedNavMeshCellSize_ = 1.0f;
    bool drawOrientationCube_ = true;
    bool localGizmoSpace_ = false;
    StudioOrientationFace lastSnappedOrientationFace_ = StudioOrientationFace::None;
    StudioGizmoAxis activeGizmoAxis_ = StudioGizmoAxis::None;
    StudioGizmoAxis hoveredGizmoAxis_ = StudioGizmoAxis::None;
    bool isCameraDragging_ = false;
    int cameraDragMode_ = 0; // 0=none, 1=look3D, 2=pan, 3=orbit3D, 4=dolly3D
    float lastPointerNormX_ = 0.5f;
    float lastPointerNormY_ = 0.5f;
    float flySpeed_ = 8.0f;
    bool rightMouseHeld_ = false;
    float rmbDownNormX_ = 0.5f;
    float rmbDownNormY_ = 0.5f;
    bool rmbMovedBeyondDeadzone_ = false;
    bool rmbUsedFlyOrWheel_ = false;
    float lastPickNormX_ = -1.0f;
    float lastPickNormY_ = -1.0f;
    std::size_t overlapPickCycleIndex_ = 0u;
    bool flyShiftHeld_ = false;
    std::uint32_t flyInputMask_ = 0u;
    std::unordered_set<std::uint16_t> heldViewportKeys_;
    bool marqueeActive_ = false;
    float lmbDownNormX_ = 0.0f;
    float lmbDownNormY_ = 0.0f;
    int lmbDownModifiers_ = 0;
    bool lmbHeldInViewport_ = false;
    bool mmbViewportCaptured_ = false;
    bool motionGizmoDragging_ = false;
    bool motionIkDragging_ = false;
    bool motionIkModeEnabled_ = false;
    bool inspectorShowingMotionState_ = false;
    enum class MotionStageMode : std::uint8_t { Design = 0, Animate = 1, StateMachine = 2 };
    MotionStageMode motionStageMode_ = MotionStageMode::Design;
    float motionStageZoom_ = 1.0f;
    float motionStagePanX_ = 0.0f;
    float motionStagePanY_ = 0.0f;
    bool motionStagePanning_ = false;
    int motionPanButton_ = -1;
    bool motionShowHitboxes_ = true;
    bool motionOnionSkinEnabled_ = false;
    bool motionLiveBackdrop_ = false;
    std::string motionToolId_ = "select";
    MotionPenDraft motionPenDraft_;
    bool motionPenEditing_ = false;
    struct MotionPointPointerState {
        std::uint32_t node = MOTION_EDITOR_INVALID_INDEX;
        std::uint32_t path = MOTION_EDITOR_INVALID_INDEX;
        std::uint32_t vertex = MOTION_EDITOR_INVALID_INDEX;
        int part = 0; // 0 = anchor, 1 = incoming, 2 = outgoing, 3 = pull new handles
        bool breakHandles = false;
        bool pressed = false;
        bool dragging = false;
        float pressX = 0.0f;
        float pressY = 0.0f;
        aero::motion::MotionMat2D world{};
        bool animated = false;
        std::uint32_t keyClip = MOTION_EDITOR_INVALID_INDEX;
        float keyTime = 0.0f;
        motion_editor_vector_point_t pending{};
        motion_editor_vector_point_t original{};
        std::vector<MotionAuthoringController::MotionMeshPoint> brushSamples;
        float brushRadius=0.0f;
        float brushDelta=0.0f;
    } motionPointPointer_;
    bool motionInteractivePreview_ = false;
    std::uint32_t motionInteractiveHover_ = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t motionInteractiveDown_ = MOTION_EDITOR_INVALID_INDEX;
    std::string motionInteractiveStatus_;
    struct MotionInteractiveTraceLayer {
        std::uint32_t layer, state, transition;
    };
    std::vector<MotionInteractiveTraceLayer> motionInteractiveTraceLayers_;
    std::vector<std::string> motionInteractiveTrace_;
    StudioCursorShape motionPointCursor_ = StudioCursorShape::Arrow;
    std::unordered_set<std::uint32_t> motionLockedNodes_;
    std::uint32_t motionMaskSourceIndex_ = MOTION_EDITOR_INVALID_INDEX;
    std::filesystem::path motionMaskSourceDocument_;
    std::uint64_t motionMaskSourceRevision_ = 0u;
    std::string anim2dSelectedFocusKind_; // "actor" | "clip" | "visual_track" | "mount" | "audio" | "event" | "window"
    std::string anim2dCanvasKind_ = "clip"; // "actor", "tree", "blendspace2d", "clip"
    bool anim2dPreviewFlipX_ = false;
    bool anim2dTurntableActive_ = false;
    float anim2dTurntableAccumSec_ = 0.0f;
    std::unordered_map<std::string, std::shared_ptr<aero_engine::anim2d::Anim2DControllerAsset>> anim2dSubAnimCache_;
    std::unordered_map<std::string, WavWaveformCacheEntry> wavWaveformCache_;
    std::int32_t anim2dSelectedBlendSpaceStateIdx_ = -1;
    std::int32_t anim2dSelectedBlendPointIdx_ = -1;
    std::int32_t anim2dSelectedVisualTrackIdx_ = 0;
    std::int32_t anim2dSelectedVisualFrameIdx_ = -1;
    std::int32_t anim2dSelectedMountIdx_ = -1;
    std::int32_t anim2dSelectedAudioIdx_ = -1;
    std::int32_t anim2dSelectedEventIdx_ = -1;
    std::int32_t anim2dSelectedWindowIdx_ = -1;
    std::int32_t anim2dSelectedKeyframeIdx_ = -1;
    std::int32_t anim2dSelectedTransitionIdx_ = -1;
    struct Anim2dCopiedTrackKey {
        std::string kind;
        std::uint32_t trackIdx = 0u;
        float relTimeSec = 0.0f;
        aero_engine::anim2d::Anim2DTrackKeyframe kf{};
    };
    std::vector<Anim2dCopiedTrackKey> anim2dKeyClipboard_;
    std::string anim2dTrackClipboardKind_;
    aero_engine::anim2d::Anim2DVisualTrackDef anim2dCopiedVisualTrack_{};
    aero_engine::anim2d::Anim2DMountDef anim2dCopiedMount_{};
    aero_engine::anim2d::Anim2DAudioDef anim2dCopiedAudio_{};
    aero_engine::anim2d::Anim2DEventKey anim2dCopiedEvent_{};
    aero_engine::anim2d::Anim2DWindowDef anim2dCopiedWindow_{};
    int anim2dCanvasDragMode_ = 0; // 0=none, 1=mountMove, 2=mountResize, 3=mountRotate, 4=visualFrameMove, 5=visualFrameScale, 6=visualFrameRotate, 7=visualFramePivot
    std::int32_t anim2dCanvasDragIndex_ = -1;
    float anim2dDragStartWorldX_ = 0.0f;
    float anim2dDragStartWorldY_ = 0.0f;
    float anim2dDragStartValX_ = 0.0f;
    float anim2dDragStartValY_ = 0.0f;
    float anim2dDragStartHalfW_ = 0.35f;
    float anim2dDragStartHalfH_ = 0.35f;
    float anim2dDragStartRotDeg_ = 0.0f;
    float anim2dDragStartScaleX_ = 1.0f;
    float anim2dDragStartScaleY_ = 1.0f;
    float anim2dDragStartPivotX_ = 0.5f;
    float anim2dDragStartPivotY_ = 0.5f;
    float anim2dDragSpriteWorldW_ = 1.0f;
    float anim2dDragSpriteWorldH_ = 1.0f;
    float anim2dDragSpriteCenterX_ = 0.0f;
    float anim2dDragSpriteCenterY_ = 0.0f;
    aero_engine::anim2d::Anim2DEvaluatedPose anim2dStageSubPoseScratch_{};
    bool seqStageCamLocked_ = false;
    std::uint32_t motionIkDragTargetNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t motionDragNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
    std::vector<motion_editor_keyframe_t> motionDragStartKeys_;
    std::vector<std::uint32_t> motionDragKeyGlobalIndices_;
    float motionDragStartArtX_ = 0.0f;
    float motionDragStartArtY_ = 0.0f;
    float motionDragPivotArtX_ = 0.0f;
    float motionDragPivotArtY_ = 0.0f;
    float motionDragNodeStartX_ = 0.0f;
    float motionDragNodeStartY_ = 0.0f;
    float motionDragNodeStartRot_ = 0.0f;
    float motionDragNodeStartScaleX_ = 1.0f;
    float motionDragNodeStartScaleY_ = 1.0f;
    float motionDragNodeStartOpacity_ = 1.0f;
    bool motionDragNodeStartHidden_ = false;
    float motionDragParentInv00_ = 1.0f;
    float motionDragParentInv01_ = 0.0f;
    float motionDragParentInv10_ = 0.0f;
    float motionDragParentInv11_ = 1.0f;
    enum class MotionVectorDragKind { None, Move, Resize, Rotate };
    struct MotionVectorDragState {
        MotionVectorDragKind kind = MotionVectorDragKind::None;
        aero::Matrix2D artToNode{};
        aero::Point anchorLocal{};
        aero::Point handleSpanLocal{};
        bool changed = false;
        int modifiers = 0;
    };
    MotionVectorDragState motionVectorDrag_{};
    std::array<CameraBookmark, 9> cameraBookmarks_{};

    std::string activeLanguageCode_ = "en";
    std::string activeThemeId_ = "DarkSlate";
    std::size_t currentRewindSnapshotIndex_ = 0u;

    // Interactive Authoring UI state
    std::string selectedGraphNodeId_;
    std::vector<std::string> selectedGraphNodeIds_;
    bool inspectorShowingGraphNode_ = false;
    std::size_t activeSequencerTrackIdx_ = 0u;
    std::vector<KeyframeRef> selectedSequencerKeys_;
    std::vector<KeyframeRef> dragStartSequencerKeys_;
    std::string lastCompiledGraphCode_;
    bool lastCompiledGraphIsGlsl_ = false;
    std::unordered_set<std::string> lastGraphRuntimeNodes_;
    std::string lastSyncedXamlSource_;
    std::string lastValidatedXamlSource_;
    struct XamlValidationInput {
        std::string source;
        std::vector<std::string> resourceKeys;
    };
    std::optional<XamlValidationInput> pendingXamlValidation_;
    std::future<std::vector<XamlDiagnostic>> xamlValidationJob_;
    std::uint64_t xamlValidationGeneration_ = 0u;
    std::uint64_t runningXamlValidationGeneration_ = 0u;
    bool xamlBoundsDirty_ = false;
    bool xamlAlignmentGuidesEnabled_ = true;
    std::size_t diffBaselineSnapshotIndex_ = 0u;
    SnapshotDiffReport lastSnapshotDiff_{};
    AotCookReport lastAotReport_{};
    bool codePaneTornOff_ = false;
    StudioCursorManager cursorManager_{};
    StudioCursorShape currentCursorShape_ = StudioCursorShape::Arrow;

    std::uint64_t frameCounter_ = 0u;
    std::uint64_t selectedEntityId_ = 0u;
    std::uint64_t sceneSelectionUiFrame_ = 0u;
    std::uint64_t deferredSceneSelectionId_ = 0u;
    bool deferSceneSelectionForOutlinerMenu_ = false;
    std::vector<bridge::LiveRuntimeEntityNode> lastRuntimeOutlinerTree_;
    std::optional<bridge::LiveRuntimeInspectData> lastRuntimeInspectorValues_;
    std::vector<std::uint64_t> selectedEntityIds_;
    bool inspectorLocked_ = false;
    std::vector<std::uint64_t> lockedInspectorEntityIds_;

    struct ComponentClipboardData {
        std::string cardId;
        std::map<std::string, std::string> props;
        bool valid = false;
    };
    ComponentClipboardData componentClipboard_{};

    float lastObservedDpiScale_ = 1.0f;
    ScriptReloadStats lastReloadStats_{};

    // Structured Console
    std::vector<ConsoleLogEntry> consoleEntries_;

    // Asset Reference & Inspection state
    DeleteImpactReport lastDeleteImpactReport_{};
    AssetReferenceReport lastAssetReferenceReport_{};
    std::vector<std::string> lastAssetReferencerPaths_;
    std::size_t bakedThumbnailCount_ = 0u;
    struct ResidentAssetThumbnail {
        std::int64_t assetWriteTicks = 0;
        AssetKind kind = AssetKind::Unknown;
        bool ready = false;
    };
    std::unordered_map<std::string, ResidentAssetThumbnail> residentAssetThumbnails_;
    std::string lastVisibleAssetThumbDemand_;
    bool pendingVisibleAssetThumbnails_ = false;
    std::string lastPublishedAssetCatalogKey_;
    float lastDragNormX_ = 0.5f;
    float lastDragNormY_ = 0.5f;
    std::vector<std::string> lastCodeCompletions_;
    std::string lastCodeHoverText_;
    std::string lastXamlCodeHoverText_;
    bool xamlVmBindingsCacheValid_ = false;
    std::vector<XamlBindingCandidate> cachedXamlVmBindings_;
    std::uint32_t newAssetCounter_ = 1u;
    bool layoutDirty_ = false;

    // Integrated Script Debugger
    ScriptDebuggerSession debugger_;
    std::unique_ptr<realscript::game::GameApi> cachedDebugApi_;
    std::shared_ptr<const realscript::runtime::ProgramImage> cachedDebugProgram_;
    std::size_t activeDebugExecutionLine_ = 0u;
    std::string activeDebugSourcePath_;
    std::vector<CallStackFrame> lastDebugCallStack_;
    std::vector<LocalVariable> lastDebugLocals_;
    std::string lastWatchExpression_;
    std::string lastWatchResult_;
    std::uint64_t debuggerStopCount_ = 0u;
    std::uint64_t lastObservedDebuggerStopCount_ = 0u;
    std::uint64_t lastBpStopFrame_ = ~0ull;
    bool debuggerWatchError_ = false;

    // Project Hub, .aeroproj Settings & Git/OFPA Status
    std::unique_ptr<IEditorCommand> MakeAssetMove(const std::string& from, const std::string& to);
    ProjectSettings projectSettings_{};
    std::filesystem::path projectSettingsPath_;
    ProjectHubService projectHub_;
    GitStatusScanner gitScanner_;
    GitStatusReport lastGitStatus_{};
    std::unordered_map<std::string, std::int64_t> fsTimestampBaseline_;
    std::unordered_map<std::string, SoftwareViewportTexCacheEntry> swViewportTexCache_;
    std::uint64_t lastRegisteredScriptSchemaGen_ = 0u;
    std::uint64_t scriptSchemaGenCounter_ = 1u;
    std::set<std::string> sessionModifiedRelPaths_;

    // Self-Hosted Editor Plugins
    EditorPluginRegistry pluginRegistry_{100000u};
    PluginExecutionResult lastPluginResult_{};
    std::vector<std::string> syncedPluginPaneIds_;
    bool insidePluginTxScope_ = false;
    std::vector<std::unique_ptr<IEditorCommand>> activePluginTxCommands_;
    StudioGizmoDrawList lastPluginGizmos_;
    StudioGizmoDrawList lastMotionGizmos_;

    // Safety Net & Play Preview Viewport
    AutoSaveService autoSave_{};
    ProjectValidator validator_{};
    ValidationReport lastValidationReport_{};
    std::uint64_t lastSyncedHistoryRevision_ = ~0ull;
    std::uint64_t lastSyncedTabRevision_ = ~0ull;
    GameViewportPreset gameViewportPreset_ = GameViewportPreset::FreeAspect;
    bool gameMuteAudio_ = false;
    bool gameStatsHudEnabled_ = false;
    bool gameMaximizeOnPlay_ = false;
    float lastGameUiW_ = -1.0f;
    float lastGameUiH_ = -1.0f;
    bool lastGameUiFree_ = true;

    // Specialized Asset Inspector state (via AssetPreviewRegistry + SpriteSheetSlicer)
    InspectedAssetKind inspectedAssetKind_ = InspectedAssetKind::None;
    std::string inspectedAssetPath_;
    [[nodiscard]] bool ShowingSceneSettings() const noexcept {
        return activeEditorMode_ == EditorContextMode::Scene && !activeScenePath_.empty() &&
               inspectorSceneSettingsPath_ == activeScenePath_;
    }
    std::filesystem::path inspectorSceneSettingsPath_;
    bool inspectorShowingAsset_ = false;
    EditorContextMode activeEditorMode_ = EditorContextMode::Xaml;
    EditorContextMode prevNonAssetEditorMode_ = EditorContextMode::Scene;
    bool prevInspectorGraphNode_ = false;
    std::string prevInspectorBackLabel_ = "Entity";
    std::string selectedProjectAssetPath_;
    std::string selectedSceneAssetPath_;
    TextureImportSettings activeTextureImport_{};
    std::uint32_t activeTextureW_ = 0u;
    std::uint32_t activeTextureH_ = 0u;
    std::string activeTextureFormat_ = "RGBA8";
    bool activeTextureLoaded_ = false;
    std::vector<std::uint8_t> activeTextureRgba_;
    int activeTexSliceCols_ = 4;
    int activeTexSliceRows_ = 4;
    int activeTexSlicePad_ = 0;
    int activeTexSliceMargin_ = 0;
    int activeTexNineL_ = 8;
    int activeTexNineR_ = 8;
    int activeTexNineT_ = 8;
    int activeTexNineB_ = 8;
    int activeTexSelectedSliceIdx_ = -1;
    int activeTexSliceCellW_ = 64;
    int activeTexSliceCellH_ = 64;
    int activeTexAlphaThresh_ = 10;
    std::string activeTexSlicePrefix_ = "sprite_";
    std::vector<float> activeAudioPeaks_;
    std::uint32_t activeAudioSampleRate_ = 0u;
    std::uint16_t activeAudioChannels_ = 0u;
    std::uint64_t activeAudioFrameCount_ = 0u;
    double activeAudioDurationSec_ = 0.0;
    bool activeAudioLoaded_ = false;
    bool audioPreviewPlaying_ = false;
    float activeAudioScrubNorm_ = 0.0f;
    int activeMaterialPreviewShape_ = 0;
    GltfInspectStats activeGltfStats_{};
    bridge::GltfPreviewDocument activeGltfDoc_{};
    bool activeGltfLoaded_ = false;
    std::string activeGltfClipName_;
    bool activeGltfClipPlaying_ = false;
    float activeGltfClipTimeSec_ = 0.0f;
    float activeGltfOrbitYawDeg_ = 32.0f;
    float activeGltfOrbitPitchDeg_ = 22.0f;
    float activeGltfImportScale_ = 1.0f;
    std::vector<std::uint8_t> activeAssetPreviewRgba_;
    std::uint32_t activeAssetPreviewW_ = 0u;
    std::uint32_t activeAssetPreviewH_ = 0u;

    // UI deduplication state
    bool xamlStoryboardPlaying_ = false;
    bool scriptDiagnosticsDirty_ = false;
    std::string lastAppliedShellThemeId_;
    std::string lastAppliedLayoutPreset_;
    std::string lastSyncedXamlStatusSummary_;
    std::string lastSyncedStatusText_;
    std::string lastSyncedWindowTitle_;
    std::string lastSyncedStatusMode_;
    std::string lastSyncedVpBadge_;
    std::string lastSyncedPerfTelemetry_;
    std::uint64_t lastPerfTelemetryFrame_ = 0u;
    std::string lastSyncedGameBadge_;
    bool lastSyncedGameInPie_ = false;
    bool pieCameraEjected_ = false;
    bool outlinerRemotePieMode_ = false;
    std::string prePlaySceneText_;
    std::optional<bool> pendingExternalPlayStop_;
    bool resyncSceneAfterPlay_ = false;
    std::string gizmoSnapReadoutText_;
    std::size_t lastHardwareGizmoLineCount_ = 0u;
    struct Rect2DGizmoStartState {
        StudioVec3 position{};
        StudioVec2 size{1.0f, 1.0f};
        std::string cardId;
        std::string propName;
        bool isHalfExtents = false;
    };
    std::map<std::uint64_t, StudioTransform3D> gizmoDragStartTransforms_;
    std::map<std::uint64_t, Rect2DGizmoStartState> rect2DDragStartStates_;
    StudioVec3 gizmoDragStartPivot_{};
    StudioVec3 gizmoDragBasisX_{1.0f, 0.0f, 0.0f};
    StudioVec3 gizmoDragBasisY_{0.0f, 1.0f, 0.0f};
    StudioVec3 gizmoDragBasisZ_{0.0f, 0.0f, 1.0f};
    StudioVec3 gizmoDragPlaneNormal_{0.0f, 0.0f, 1.0f};
    float gizmoDragPivotScreenNx_ = 0.5f;
    float gizmoDragPivotScreenNy_ = 0.5f;
    float gizmoDragStartAngleRad_ = 0.0f;
    float gizmoDragStartAxisParam_ = 0.0f;
    StudioVec3 gizmoDragStartPlaneHit_{};
    bool gizmoDragActive_ = false;
    bool gizmoDragCloneCandidate_ = false;
    bool gizmoDragCloned_ = false;
    std::string gizmoDragPreCloneSceneText_;
    std::vector<std::uint64_t> gizmoDragPreCloneSelectedIds_;
    std::string lastSyncedGameToolbarPreset_;
    bool lastSyncedGameMute_ = false;
    bool lastSyncedGameStatsOn_ = false;
    bool lastSyncedGameMaxOnPlay_ = false;
    std::string lastSyncedGameStatsText_;
    std::string lastSyncedGameHudXaml_;
    bool lastSyncedGameHudVisible_ = false;
    bool hasSyncedGameHudOnce_ = false;
    std::vector<std::uint8_t> eyedropperRgba_;
    std::uint32_t eyedropperW_ = 0u;
    std::uint32_t eyedropperH_ = 0u;
    float eyedropperDpi_ = 1.0f;
    std::string lastSyncedIdentityHeaderKey_;
    std::string lastSyncedTelemetryPillKey_;
    std::uint32_t lastObservedCrashRecoveryCount_ = 0u;
    std::filesystem::path lastBuildOutputDir_;
    std::filesystem::path lastBuiltExePath_;
    PrebuiltPlayerExportReport lastPlayerExportReport_{};
    StudioCursorShape lastAppliedCursorShape_ = StudioCursorShape::Arrow;
    bool hasAppliedCursorOnce_ = false;
    int pendingCodeHoverLine_ = -1;
    int pendingCodeHoverCol_ = -1;
    bool hasPendingCodeHover_ = false;
    std::chrono::steady_clock::time_point lastCodeHoverEvalAt_{};
    std::chrono::steady_clock::time_point lastHorizontalWheelAt_{};
};

// Headless CLI helpers for authoring pipelines (SVG / .riv -> 64B-aligned .amob).
[[nodiscard]] bool CompileSvgFileToAmob(
    const std::filesystem::path& svgPath,
    const std::filesystem::path& amobPath,
    std::string* outError = nullptr,
    std::vector<std::string>* outDiagnostics = nullptr);

[[nodiscard]] bool CompileRivFileToAmob(
    const std::filesystem::path& rivPath,
    const std::filesystem::path& amobPath,
    std::string* outError = nullptr,
    std::vector<std::string>* outDiagnostics = nullptr);

} // namespace aero_studio
