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
#include "aero_studio/editors/SequencerEditorController.hpp"
#include "aero_studio/editors/SpriteSheetSlicer.hpp"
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

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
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
    bool loadSystemFonts = true;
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
    bool orthographic2D = false;
};

enum class InspectedAssetKind : std::uint8_t {
    None = 0,
    Material = 1,
    Texture = 2,
    Audio = 3,
    MeshGltf = 4,
};

enum class EditorContextMode : std::uint8_t {
    Scene = 0,
    Xaml = 1,
    Script = 2,
    Graph = 3,
    Sequencer = 4,
    AssetPreview = 5,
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
};

class StudioWorkbenchSession {
public:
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

    // Structured Console API
    void AppendConsoleLog(ConsoleSeverity severity, std::string source, std::string message);
    void ClearConsoleLogs();
    [[nodiscard]] const std::vector<ConsoleLogEntry>& ConsoleEntries() const noexcept { return consoleEntries_; }

    // Play Preview / External Runtime Input Forwarding
    void SetGameInputAction(std::string_view action, bool pressed);
    void SetGameInputKey(std::uint16_t aeroKeyCode, bool pressed);

    // Viewport Shading, Gizmo & Orientation Cube controls
    [[nodiscard]] StudioShadingMode ShadingMode() const noexcept { return shadingMode_; }
    void SetShadingMode(StudioShadingMode mode);
    [[nodiscard]] bool ShowColliderGizmos() const noexcept { return drawColliderGizmos_; }
    [[nodiscard]] bool ShowCameraGizmos() const noexcept { return drawCameraGizmos_; }
    [[nodiscard]] bool ShowLightGizmos() const noexcept { return drawLightGizmos_; }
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

    // Safety Net: AutoSave & Crash Recovery, Project Validator, Preview Viewport Presets
    [[nodiscard]] AutoSaveService& AutoSave() noexcept { return autoSave_; }
    [[nodiscard]] const AutoSaveService& AutoSave() const noexcept { return autoSave_; }
    [[nodiscard]] bool IsActiveSceneDirty() const noexcept {
        return autoSave_.IsDocumentDirty(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
    }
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
    [[nodiscard]] float FlySpeed() const noexcept { return flySpeed_; }
    void SetFlySpeed(float speed) noexcept;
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
    [[nodiscard]] const std::vector<std::filesystem::path>& OpenScriptTabs() const noexcept { return openScriptTabs_; }
    [[nodiscard]] const std::vector<std::filesystem::path>& OpenXamlTabs() const noexcept { return openXamlTabs_; }
    [[nodiscard]] bool IsXamlSampleDataEnabled() const noexcept { return xamlSampleDataEnabled_; }
    [[nodiscard]] const StudioGizmoDrawList& LastPluginGizmos() const noexcept { return lastPluginGizmos_; }

private:
    bool SyncSceneViewportSizeToLayout();
    bool SyncGameViewportSizeToLayout();
    void RenderSceneViewportAndPublishTexture();
    void RenderGameViewportAndPublishTexture();
    void RenderSceneViewportIfNeeded(bool forceRender = false);
    void RenderGameViewportIfNeeded(bool forceRender = false);
    [[nodiscard]] bool IsVisualNodeTreeVisible(aero::VisualNodeId nid) const noexcept;
    [[nodiscard]] bool IsShellPaneVisible(std::string_view paneId) const noexcept;
    [[nodiscard]] bool HasContinuousDesktopActivity() const noexcept;
    void SyncGameViewportHudToUi();
    bool ProcessPendingUiMailbox();
    void PollBackgroundAssetChanges();
    void DrainRuntimeDiagnosticsToConsole();
    void OpenScriptInTab(const std::filesystem::path& absPath, bool activatePane);
    void SyncScriptTabsToUi();
    void OpenXamlInTab(const std::filesystem::path& absPath, bool activatePane);
    void SyncXamlTabsToUi();
    [[nodiscard]] std::string BuildActiveXamlPreviewMarkup() const;
    [[nodiscard]] std::filesystem::path ResolvePairedXamlCodeBehindPath() const;
    void SyncSceneViewportOverlaysToUi();
    void HandleViewportPointerDown(float normX, float normY, int button, int modifiers);
    void HandleViewportPointerMove(float normX, float normY, int modifiers);
    void HandleViewportPointerUp(float normX, float normY, int button);
    void HandleViewportWheel(float wheelDelta);
    void HandleViewportKeyInput(std::uint16_t aeroKeyCode, std::uint8_t modifiers, bool isDown);
    void SetViewportFlyInputState(std::uint32_t mask, bool shiftHeld);
    void StepViewportCamera(float dtSeconds);
    void ClearViewportNavState();
    void CancelViewportMarquee();
    void SyncKeybindingsToUi();
    void SyncMarqueeOverlayToUi(bool visible, float x0, float y0, float x1, float y1);
    void FocusCameraOnSelected();
    [[nodiscard]] bool FindNodeLocalPosition(std::uint64_t nodeId, StudioVec3& outPos) const;
    void SyncGizmoToolbarToUi();
    void SyncOutlinerToUi();
    void SyncInspectorToUi();
    void SyncAssetBrowserToUi();
    bool InspectAsset(std::string_view relPath);
    void ClearInspectedAsset();
    void ShowEntityInspectorMode();
    void SyncAssetInspectorToUi();
    void SyncContextInspectorToUi();
    void SyncXamlContextInspectorToUi();
    void SyncScriptContextInspectorToUi();
    void SyncGraphOverviewInspectorToUi();
    void SyncSequencerContextInspectorToUi();
    void SyncSceneAssetInspectorToUi(std::string_view relPath);
    void RenderAssetPreviewAndPublishTexture();
    void SyncProfilerToUi();
    void SyncSequencerToUi();
    void ApplyTimelineSampleToSchema(std::uint64_t entityId, std::string_view propPath, float value);
    void SyncVisualGraphToUi();
    void SyncTilemapPaletteToUi();
    void RenderShaderPreviewAndPublishTexture();
    void RefreshXamlVisualBounds();
    void SyncXamlDesignerToUi(bool pushSourceBuffer = false);
    [[nodiscard]] std::uint64_t PickViewportEntityAtNorm(float normX, float normY);
    [[nodiscard]] std::string ResolveScriptTypeForAssetPath(std::string_view relPath) const;
    void UnregisterCachedAssetThumbnails();
    bool TryAutoKeyPropertyCommit(std::uint64_t entityId, std::string_view propPath, float floatVal);
    bool InsertXamlPaletteControl(std::string_view controlKind);
    void SyncStatusBarToUi();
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
    void SyncAutoSaveToUi();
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

    WorkbenchConfig config_;
    aero::AeroAppHost appHost_;
    aero::VisualNodeId sceneViewportNodeId_{};
    aero::VisualNodeId gameViewportNodeId_{};
    aero::VisualNodeId gameViewportStageNodeId_{};
    aero::VisualNodeId xamlCanvasHostNodeId_{};
    aero::VisualNodeId xamlBackdropImageNodeId_{};
    aero::VisualNodeId cameraPipImageNodeId_{};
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
    std::filesystem::path activeScriptPath_;
    std::filesystem::path activeXamlPath_;
    std::filesystem::path activeGraphPath_;
    std::filesystem::path activeSequencerPath_;
    std::vector<std::filesystem::path> openScriptTabs_;
    std::unordered_map<std::string, std::string> scriptBuffersByPath_;
    std::vector<std::filesystem::path> openXamlTabs_;
    std::unordered_map<std::string, std::string> xamlBuffersByPath_;
    std::unordered_map<std::string, std::string> xamlSavedBuffersByPath_;
    bool xamlSampleDataEnabled_ = true;
    std::string activePreviewVsmGroup_;
    std::string activePreviewVsmState_;

    LanguageWorkbenchBridge langBridge_;
    XamlLanguageService xamlLanguageService_;
    XamlTemplateAndResourceService xamlTemplateService_;
    XamlVsmAndStoryboardCodec xamlVsmCodec_;
    XamlDesignDataSynthesizer xamlDataSynth_;
    XamlDesignerController xamlController_;
    VisualGraphEditorController graphEditor_;
    SequencerEditorController sequencerEditor_;
    FrameProfilerAndRewind profiler_;
    TearOffWindowManager tearOff_;
    ProjectAotPackager packager_;

    // Viewport state & lightweight camera proxy (used for UI overlays / forwarded to external host)
    std::uint32_t sceneViewportW_ = 800u;
    std::uint32_t sceneViewportH_ = 480u;
    std::uint32_t gameViewportW_ = 800u;
    std::uint32_t gameViewportH_ = 450u;
    std::uint64_t lastPublishedSceneRevision_ = 0u;
    std::uint64_t lastPublishedGameRevision_ = 0u;
    std::vector<std::uint8_t> lastSceneTearOffRgba_;
    std::vector<std::uint8_t> lastGameTearOffRgba_;
    bridge::ViewportFrameMetadata latestViewportMeta_{};

    StudioVec3 cameraPos_{0.0f, 3.5f, 8.5f};
    StudioVec3 cameraTarget_{0.0f, 0.5f, 0.0f};
    float cameraFovDeg_ = 60.0f;
    bool cameraOrtho2D_ = false;

    StudioGizmoMode gizmoMode_ = StudioGizmoMode::Translate;
    StudioShadingMode shadingMode_ = StudioShadingMode::Lit;
    bool gizmoSnapEnabled_ = false;
    bool gizmoSelectToolOnly_ = false;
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
    bool drawOrientationCube_ = true;
    bool localGizmoSpace_ = false;
    StudioOrientationFace lastSnappedOrientationFace_ = StudioOrientationFace::None;
    StudioGizmoAxis activeGizmoAxis_ = StudioGizmoAxis::None;
    StudioGizmoAxis hoveredGizmoAxis_ = StudioGizmoAxis::None;
    bool isCameraDragging_ = false;
    float lastPointerNormX_ = 0.5f;
    float lastPointerNormY_ = 0.5f;
    float flySpeed_ = 8.0f;
    bool rightMouseHeld_ = false;
    bool flyShiftHeld_ = false;
    std::uint32_t flyInputMask_ = 0u;
    std::unordered_set<std::uint16_t> heldViewportKeys_;
    bool marqueeActive_ = false;
    float lmbDownNormX_ = 0.0f;
    float lmbDownNormY_ = 0.0f;
    int lmbDownModifiers_ = 0;
    bool lmbHeldInViewport_ = false;
    bool mmbViewportCaptured_ = false;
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
    std::vector<std::string> registeredThumbUris_;
    float lastDragNormX_ = 0.5f;
    float lastDragNormY_ = 0.5f;
    std::vector<std::string> lastCodeCompletions_;
    std::string lastCodeHoverText_;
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
    bool debuggerWatchError_ = false;

    // Project Hub, .aeroproj Settings & Git/OFPA Status
    ProjectSettings projectSettings_{};
    std::filesystem::path projectSettingsPath_;
    ProjectHubService projectHub_;
    GitStatusScanner gitScanner_;
    GitStatusReport lastGitStatus_{};
    std::unordered_map<std::string, std::int64_t> fsTimestampBaseline_;
    std::set<std::string> sessionModifiedRelPaths_;

    // Self-Hosted Editor Plugins
    EditorPluginRegistry pluginRegistry_{100000u};
    PluginExecutionResult lastPluginResult_{};
    std::vector<std::string> syncedPluginPaneIds_;
    bool insidePluginTxScope_ = false;
    std::vector<std::unique_ptr<IEditorCommand>> activePluginTxCommands_;
    StudioGizmoDrawList lastPluginGizmos_;

    // Safety Net & Play Preview Viewport
    AutoSaveService autoSave_{};
    ProjectValidator validator_{};
    ValidationReport lastValidationReport_{};
    std::uint64_t lastSyncedHistoryRevision_ = ~0ull;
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
    bool inspectorShowingAsset_ = false;
    EditorContextMode activeEditorMode_ = EditorContextMode::Xaml;
    std::string selectedSceneAssetPath_;
    TextureImportSettings activeTextureImport_{};
    std::uint32_t activeTextureW_ = 0u;
    std::uint32_t activeTextureH_ = 0u;
    std::string activeTextureFormat_ = "RGBA8";
    bool activeTextureLoaded_ = false;
    std::vector<std::uint8_t> activeTextureRgba_;
    std::vector<float> activeAudioPeaks_;
    std::uint32_t activeAudioSampleRate_ = 0u;
    std::uint16_t activeAudioChannels_ = 0u;
    std::uint64_t activeAudioFrameCount_ = 0u;
    double activeAudioDurationSec_ = 0.0;
    bool activeAudioLoaded_ = false;
    bool audioPreviewPlaying_ = false;
    GltfInspectStats activeGltfStats_{};
    bool activeGltfLoaded_ = false;
    std::vector<std::uint8_t> activeAssetPreviewRgba_;
    std::uint32_t activeAssetPreviewW_ = 0u;
    std::uint32_t activeAssetPreviewH_ = 0u;

    // UI deduplication state
    bool xamlStoryboardPlaying_ = false;
    std::string lastSyncedXamlStatusSummary_;
    std::string lastSyncedStatusText_;
    std::string lastSyncedStatusMode_;
    std::string lastSyncedVpBadge_;
    std::string lastSyncedPerfTelemetry_;
    std::uint64_t lastPerfTelemetryFrame_ = 0u;
    std::string lastSyncedGameBadge_;
    bool lastSyncedGameInPie_ = false;
    std::string lastSyncedGameToolbarPreset_;
    bool lastSyncedGameMute_ = false;
    bool lastSyncedGameStatsOn_ = false;
    bool lastSyncedGameMaxOnPlay_ = false;
    std::string lastSyncedGameStatsText_;
    std::string lastSyncedGameHudXaml_;
    bool lastSyncedGameHudVisible_ = false;
    bool hasSyncedGameHudOnce_ = false;
    StudioCursorShape lastAppliedCursorShape_ = StudioCursorShape::Arrow;
    bool hasAppliedCursorOnce_ = false;
};

} // namespace aero_studio
