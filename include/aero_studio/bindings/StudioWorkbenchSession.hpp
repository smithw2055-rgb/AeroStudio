#pragma once

#include "aero/app/AeroAppHost.hpp"
#include "aero_engine/anim/Sequencer.hpp"
#include "aero_engine/render/WorldRenderer.hpp"
#include "aero_engine/rhi/LightRhi.hpp"
#include "aero_engine/world/SceneDocument.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/debug/ScriptDebuggerSession.hpp"
#include "aero_studio/editors/SequencerEditorController.hpp"
#include "aero_studio/editors/TilemapAndSpriteTool.hpp"
#include "aero_studio/editors/VisualGraphEditorController.hpp"
#include "aero_studio/editors/XamlDesignerController.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/pie/PieSessionController.hpp"
#include "aero_studio/plugins/EditorPluginRegistry.hpp"
#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"
#include "aero_studio/window/StudioCursorManager.hpp"
#include "aero_studio/window/TearOffWindowManager.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace aero_studio {

enum class RhiBackendPreference : std::uint8_t {
    Auto = 0,
    OpenGL33 = 1,
    Software = 2,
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
    bool enableHighDpi = true;
    float dpiScale = 0.0f; // 0.0f = auto system / per-monitor DPI; > 0.0f = explicit scale override
    std::string initialLanguage = "en";
    bool loadSystemFonts = true;
    std::filesystem::path studioRootDir = AEROSTUDIO_ROOT_DIR;
    std::filesystem::path stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
};

class StudioWorkbenchSession {
public:
    explicit StudioWorkbenchSession(const WorkbenchConfig& config = {});
    ~StudioWorkbenchSession();

    bool InitializeUI(std::string* outError = nullptr);
    bool OpenProject(const std::filesystem::path& projectDir, std::string* outError = nullptr);

    void StepFrame(float dtSeconds = 0.016f);
    std::uint64_t RunDesktopLoop(std::uint64_t maxFrames = 0u);

    // Programmatic & UI-driven actions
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

    // Dock layout persistence (.aerocache/layout.cfg)
    bool SaveDockLayout(const std::filesystem::path& explicitPath = {});
    bool RestoreDockLayout(const std::filesystem::path& explicitPath = {});
    [[nodiscard]] std::filesystem::path DefaultLayoutConfigPath() const;

    // Structured Console API
    void AppendConsoleLog(ConsoleSeverity severity, std::string source, std::string message);
    void ClearConsoleLogs();
    [[nodiscard]] const std::vector<ConsoleLogEntry>& ConsoleEntries() const noexcept { return consoleEntries_; }

    // Game Viewport PIE input forwarding (Actions + InputMap Aero KeyCode)
    void SetGameInputAction(std::string_view action, bool pressed);
    void SetGameInputKey(std::uint16_t aeroKeyCode, bool pressed);

    // Phase 7.1-7.3 Shading, Gizmo & Orientation Cube controls
    [[nodiscard]] aero_engine::RhiShadingMode ShadingMode() const noexcept { return shadingMode_; }
    void SetShadingMode(aero_engine::RhiShadingMode mode);
    [[nodiscard]] bool ShowColliderGizmos() const noexcept { return drawColliderGizmos_; }
    [[nodiscard]] bool ShowCameraGizmos() const noexcept { return drawCameraGizmos_; }
    [[nodiscard]] bool ShowLightGizmos() const noexcept { return drawLightGizmos_; }
    [[nodiscard]] bool ShowOrientationCube() const noexcept { return drawOrientationCube_; }
    [[nodiscard]] aero_engine::OrientationCubeFace LastSnappedOrientationFace() const noexcept { return lastSnappedOrientationFace_; }
    void SnapCameraToOrientationFace(aero_engine::OrientationCubeFace face);

    // Phase 8.3 Integrated Script Debugger
    [[nodiscard]] ScriptDebuggerSession& Debugger() noexcept { return debugger_; }
    [[nodiscard]] const ScriptDebuggerSession& Debugger() const noexcept { return debugger_; }
    [[nodiscard]] std::size_t ActiveDebugExecutionLine() const noexcept { return activeDebugExecutionLine_; }
    [[nodiscard]] const std::string& LastWatchExpression() const noexcept { return lastWatchExpression_; }
    [[nodiscard]] const std::string& LastWatchResult() const noexcept { return lastWatchResult_; }
    [[nodiscard]] std::uint64_t DebuggerStopCount() const noexcept { return debuggerStopCount_; }

    // Phase 9.1 Profiler & RSBS Snapshot Diff
    [[nodiscard]] std::size_t DiffBaselineSnapshotIndex() const noexcept { return diffBaselineSnapshotIndex_; }
    [[nodiscard]] const SnapshotDiffReport& LastSnapshotDiff() const noexcept { return lastSnapshotDiff_; }

    // Phase 9.2 Project Hub, Project Settings (.aeroproj), Text-OFPA & Git Status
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

    // Phase 9.3 Self-Hosted Editor Plugins
    [[nodiscard]] EditorPluginRegistry& Plugins() noexcept { return pluginRegistry_; }
    [[nodiscard]] const EditorPluginRegistry& Plugins() const noexcept { return pluginRegistry_; }
    [[nodiscard]] const PluginExecutionResult& LastPluginResult() const noexcept { return lastPluginResult_; }
    void ScanAndLoadEditorPlugins();

    // AssetDatabase 2.0 Reference Report & Thumbnail Cache
    [[nodiscard]] const AssetReferenceReport& LastAssetReferenceReport() const noexcept { return lastAssetReferenceReport_; }
    [[nodiscard]] std::size_t BakedThumbnailCount() const noexcept { return bakedThumbnailCount_; }

    [[nodiscard]] aero::AeroAppHost& AppHost() noexcept { return appHost_; }
    [[nodiscard]] const aero::AeroAppHost& AppHost() const noexcept { return appHost_; }
    [[nodiscard]] aero_engine::SceneDocument& ActiveScene() noexcept { return activeScene_; }
    [[nodiscard]] const aero_engine::SceneDocument& ActiveScene() const noexcept { return activeScene_; }
    [[nodiscard]] EditorTransactionBus& TransactionBus() noexcept { return transactionBus_; }
    [[nodiscard]] AssetDatabase& Assets() noexcept { return assetDb_; }
    [[nodiscard]] PieSessionController& Pie() noexcept { return *pie_; }
    [[nodiscard]] LanguageWorkbenchBridge& Language() noexcept { return langBridge_; }
    [[nodiscard]] XamlSplitDesignerSession& XamlDesigner() noexcept { return xamlController_.Session(); }
    [[nodiscard]] XamlDesignerController& XamlController() noexcept { return xamlController_; }
    [[nodiscard]] const XamlDesignerController& XamlController() const noexcept { return xamlController_; }
    [[nodiscard]] VisualGraphEditorController& GraphEditor() noexcept { return graphEditor_; }
    [[nodiscard]] const VisualGraphEditorController& GraphEditor() const noexcept { return graphEditor_; }
    [[nodiscard]] aero_engine::LightRhiTarget& ShaderPreviewRhi() noexcept { return shaderPreviewRhi_; }
    [[nodiscard]] const std::string& LastCompiledGraphCode() const noexcept { return lastCompiledGraphCode_; }
    [[nodiscard]] bool LastCompiledGraphIsGlsl() const noexcept { return lastCompiledGraphIsGlsl_; }
    [[nodiscard]] SequencerEditorController& SequencerEditor() noexcept { return sequencerEditor_; }
    [[nodiscard]] const SequencerEditorController& SequencerEditor() const noexcept { return sequencerEditor_; }
    [[nodiscard]] TilemapBrushController& TilemapTool() noexcept { return tilemapTool_; }
    [[nodiscard]] const TilemapBrushController& TilemapTool() const noexcept { return tilemapTool_; }
    [[nodiscard]] bool IsTilemapToolActive() const noexcept { return tilemapToolEnabled_; }
    [[nodiscard]] FrameProfilerAndRewind& Profiler() noexcept { return profiler_; }
    [[nodiscard]] TearOffWindowManager& TearOffManager() noexcept { return tearOff_; }
    [[nodiscard]] ProjectAotPackager& AotPackager() noexcept { return packager_; }
    [[nodiscard]] aero_engine::SequencerPlayer& Sequencer() noexcept { return sequencer_; }
    [[nodiscard]] aero_engine::LightRhiTarget& ViewportRhi() noexcept { return viewportRhi_; }
    [[nodiscard]] aero_engine::LightRhiTarget& GameViewportRhi() noexcept { return gameViewportRhi_; }
    [[nodiscard]] aero_engine::ViewportCamera& Camera() noexcept { return camera_; }
    [[nodiscard]] const aero_engine::ViewportCamera& GameCamera() const noexcept { return gameCamera_; }
    [[nodiscard]] std::uint64_t SelectedEntityId() const noexcept { return selectedEntityId_; }
    [[nodiscard]] float WindowDpiScale() noexcept { return appHost_.WindowHost().DpiScale(); }
    [[nodiscard]] aero_engine::TransformGizmoMode GizmoMode() const noexcept { return gizmoMode_; }
    void SetGizmoMode(aero_engine::TransformGizmoMode mode);
    [[nodiscard]] bool GizmoSnapEnabled() const noexcept { return gizmoSnapEnabled_; }
    void SetGizmoSnapEnabled(bool enabled);
    [[nodiscard]] bool ShowWorldGrid() const noexcept { return drawWorldGrid_; }
    [[nodiscard]] bool Show2DColliderGizmos() const noexcept { return draw2DColliderGizmos_; }
    [[nodiscard]] bool IsLocalGizmoSpace() const noexcept { return localGizmoSpace_; }
    [[nodiscard]] aero_engine::GizmoAxis ActiveGizmoAxis() const noexcept { return activeGizmoAxis_; }
    [[nodiscard]] aero_engine::GizmoAxis HoveredGizmoAxis() const noexcept { return hoveredGizmoAxis_; }
    [[nodiscard]] const std::string& ActiveLanguageCode() const noexcept { return activeLanguageCode_; }
    [[nodiscard]] const aero_engine::SequencerClip& ActiveSequencerClip() const noexcept { return sequencerEditor_.Clip(); }
    [[nodiscard]] const AotCookReport& LastAotCookReport() const noexcept { return lastAotReport_; }
    [[nodiscard]] const ScriptReloadStats& LastReloadStats() const noexcept { return lastReloadStats_; }
    [[nodiscard]] StudioCursorShape CurrentCursorShape() const noexcept { return currentCursorShape_; }
    [[nodiscard]] const DeleteImpactReport& LastDeleteImpactReport() const noexcept { return lastDeleteImpactReport_; }
    [[nodiscard]] const std::vector<std::string>& LastAssetReferencerPaths() const noexcept { return lastAssetReferencerPaths_; }
    [[nodiscard]] const std::vector<std::string>& LastCodeCompletions() const noexcept { return lastCodeCompletions_; }
    [[nodiscard]] const std::string& LastCodeHoverText() const noexcept { return lastCodeHoverText_; }
    [[nodiscard]] const std::filesystem::path& ActiveScriptPath() const noexcept { return activeScriptPath_; }
    [[nodiscard]] const std::filesystem::path& ActiveXamlPath() const noexcept { return activeXamlPath_; }
    [[nodiscard]] const std::vector<std::filesystem::path>& OpenScriptTabs() const noexcept { return openScriptTabs_; }

private:
    bool SyncSceneViewportSizeToLayout();
    bool SyncGameViewportSizeToLayout();
    void ComputePrimaryGameCamera();
    void RenderSceneViewportAndPublishTexture();
    void RenderGameViewportAndPublishTexture();
    void SyncGameViewportHudToUi();
    bool ProcessPendingUiMailbox();
    void PollBackgroundAssetChanges();
    void DrainRuntimeDiagnosticsToConsole();
    void OpenScriptInTab(const std::filesystem::path& absPath, bool activatePane);
    void SyncScriptTabsToUi();
    void SyncSceneViewportOverlaysToUi();
    void HandleViewportPointerDown(float normX, float normY, int button, int modifiers);
    void HandleViewportPointerMove(float normX, float normY, int modifiers);
    void HandleViewportPointerUp(float normX, float normY, int button);
    void HandleViewportWheel(float wheelDelta);
    void FocusCameraOnSelected();
    [[nodiscard]] bool FindSelectedEntityWorldPosition(aero_engine::FloatVec3& outPos) const;
    [[nodiscard]] bool FindSelectedEntityWorldMatrix(aero_engine::FloatMat4& outWorldMat, aero_engine::FloatVec3& outPos) const;
    bool ApplyBuiltInComponentPropertyEdit(
        std::uint64_t entityId,
        std::string_view propPath,
        float floatVal,
        bool boolVal,
        const std::string& textVal,
        bool commitNow);
    void SyncGizmoToolbarToUi();
    void SyncOutlinerToUi();
    void SyncInspectorToUi();
    void SyncAssetBrowserToUi();
    void SyncProfilerToUi();
    void SyncSequencerToUi();
    void SyncSequencerPlayerMirror();
    void SyncVisualGraphToUi();
    void RenderShaderPreviewAndPublishTexture();
    void UpdateVisualGraphLivePieHighlight();
    void SyncXamlDesignerToUi(bool pushSourceBuffer);
    void RefreshXamlVisualBounds();
    [[nodiscard]] bool ScreenNormToWorld2D(float normX, float normY, float& outWorldX, float& outWorldY) const noexcept;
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
    void AttachDebuggerToActivePlayWorld();
    void ApplyProjectInputBindingsToWorld(aero_engine::EngineWorld& world);
    void PollAndAutoRedockClosedTearOffWindows();
    void UpdateMouseCursor(bool isBusy = false);
    std::vector<realscript::compiler::SourceFile> GatherProjectScriptsAndGraphs();
    std::vector<realscript::compiler::SourceFile> GatherPluginSources();

    WorkbenchConfig config_;
    aero::AeroAppHost appHost_;
    aero_engine::LightRhiTarget viewportRhi_;
    aero_engine::LightRhiTarget gameViewportRhi_;
    aero_engine::LightRhiTarget shaderPreviewRhi_;
    aero_engine::WorldRenderer worldRenderer_;
    aero_engine::ViewportCamera camera_;
    aero_engine::ViewportCamera gameCamera_;
    aero::VisualNodeId sceneViewportNodeId_{};
    aero::VisualNodeId gameViewportNodeId_{};
    aero::VisualNodeId xamlCanvasHostNodeId_{};

    aero_engine::SceneDocument activeScene_;
    std::filesystem::path activeScenePath_;
    std::filesystem::path activeScriptPath_;
    std::filesystem::path activeXamlPath_;
    std::filesystem::path activeGraphPath_;
    std::filesystem::path activeSequencerPath_;
    std::vector<std::filesystem::path> openScriptTabs_;
    std::unordered_map<std::string, std::string> scriptBuffersByPath_;

    EditorTransactionBus transactionBus_;
    AssetDatabase assetDb_;
    std::unique_ptr<PieSessionController> pie_;
    LanguageWorkbenchBridge langBridge_;
    XamlDesignerController xamlController_;
    VisualGraphEditorController graphEditor_;
    SequencerEditorController sequencerEditor_;
    TilemapBrushController tilemapTool_;
    FrameProfilerAndRewind profiler_;
    TearOffWindowManager tearOff_;
    ProjectAotPackager packager_;
    aero_engine::SequencerPlayer sequencer_;

    enum class ViewportCamDragMode : std::uint8_t {
        None = 0,
        Orbit = 1,
        Pan = 2,
    };

    aero_engine::TransformGizmoMode gizmoMode_ = aero_engine::TransformGizmoMode::Translate;
    aero_engine::RhiShadingMode shadingMode_ = aero_engine::RhiShadingMode::Lit;
    bool gizmoSnapEnabled_ = false;
    bool drawWorldGrid_ = true;
    bool draw2DColliderGizmos_ = false;
    bool drawColliderGizmos_ = false;
    bool drawCameraGizmos_ = false;
    bool drawLightGizmos_ = false;
    bool drawOrientationCube_ = true;
    bool localGizmoSpace_ = false;
    aero_engine::OrientationCubeFace lastSnappedOrientationFace_ = aero_engine::OrientationCubeFace::None;
    aero_engine::GizmoAxis activeGizmoAxis_ = aero_engine::GizmoAxis::None;
    aero_engine::GizmoAxis hoveredGizmoAxis_ = aero_engine::GizmoAxis::None;
    float gizmoDragStartNormX_ = 0.0f;
    float gizmoDragStartNormY_ = 0.0f;
    float gizmoAxisScreenDirX_ = 1.0f;
    float gizmoAxisScreenDirY_ = 0.0f;
    float gizmoPixelsPerUnit_ = 60.0f;
    aero_engine::FloatVec3 gizmoBasisX_{1.0f, 0.0f, 0.0f};
    aero_engine::FloatVec3 gizmoBasisY_{0.0f, 1.0f, 0.0f};
    aero_engine::FloatVec3 gizmoBasisZ_{0.0f, 0.0f, 1.0f};
    aero_engine::FloatVec2 gizmoScreenAxisX_{60.0f, 0.0f};
    aero_engine::FloatVec2 gizmoScreenAxisY_{0.0f, -60.0f};
    aero_engine::FloatVec2 gizmoScreenAxisZ_{42.0f, 42.0f};
    aero_engine::FloatVec2 gizmoStartSpriteSize_{1.0f, 1.0f};
    aero_engine::FloatTransform3D gizmoStartTransform_{};
    std::vector<std::pair<std::uint64_t, aero_engine::FloatTransform3D>> gizmoMultiStartTransforms_;
    ViewportCamDragMode camDragMode_ = ViewportCamDragMode::None;
    float lastPointerNormX_ = 0.0f;
    float lastPointerNormY_ = 0.0f;

    std::string activeLanguageCode_ = "en";
    std::size_t currentRewindSnapshotIndex_ = 0u;

    // Phase 8.1 / 8.2 / 7.3 / 8.4 Interactive Authoring UI state
    std::string selectedGraphNodeId_;
    std::string lastCompiledGraphCode_;
    bool lastCompiledGraphIsGlsl_ = false;
    std::unordered_set<std::string> lastGraphRuntimeNodes_;
    bool tilemapToolEnabled_ = false;
    bool tilemapRectDragActive_ = false;
    int tilemapRectStartX_ = 0;
    int tilemapRectStartY_ = 0;
    int tilemapRectEndX_ = 0;
    int tilemapRectEndY_ = 0;
    std::string lastSyncedXamlSource_;
    bool xamlBoundsDirty_ = false;
    std::size_t diffBaselineSnapshotIndex_ = 0u;
    SnapshotDiffReport lastSnapshotDiff_{};
    AotCookReport lastAotReport_{};
    bool codePaneTornOff_ = false;
    StudioCursorManager cursorManager_{};
    StudioCursorShape currentCursorShape_ = StudioCursorShape::Arrow;

    std::uint64_t frameCounter_ = 0;
    std::uint64_t selectedEntityId_ = 0;
    std::vector<std::uint64_t> selectedEntityIds_;
    std::int64_t lastHandledCommandSeq_ = 0;
    float lastObservedDpiScale_ = 1.0f;
    ScriptReloadStats lastReloadStats_{};

    // Structured Console & Runtime diagnostic drain cursors
    std::vector<ConsoleLogEntry> consoleEntries_;
    std::size_t drainedPlayLogCount_ = 0u;
    std::size_t drainedEditToolLogCount_ = 0u;
    std::string lastDrainedToolTrap_;

    // Phase 5.4 / 6.4 / 7.x inspection state
    DeleteImpactReport lastDeleteImpactReport_{};
    AssetReferenceReport lastAssetReferenceReport_{};
    std::vector<std::string> lastAssetReferencerPaths_;
    std::size_t bakedThumbnailCount_ = 0u;
    std::vector<std::string> lastCodeCompletions_;
    std::string lastCodeHoverText_;
    std::uint32_t newAssetCounter_ = 1u;
    bool layoutDirty_ = false;

    // Phase 8.3 Integrated Script Debugger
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

    // Phase 9.2 Project Hub, .aeroproj Settings & Git/OFPA Status
    ProjectSettings projectSettings_{};
    std::filesystem::path projectSettingsPath_;
    ProjectHubService projectHub_;
    GitStatusScanner gitScanner_;
    GitStatusReport lastGitStatus_{};
    std::unordered_map<std::string, std::int64_t> fsTimestampBaseline_;
    std::set<std::string> sessionModifiedRelPaths_;

    // Phase 9.3 Self-Hosted Editor Plugins
    EditorPluginRegistry pluginRegistry_{100000u};
    PluginExecutionResult lastPluginResult_{};
};

} // namespace aero_studio
