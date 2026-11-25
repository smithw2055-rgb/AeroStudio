#pragma once

#include "aero/app/AeroAppHost.hpp"
#include "aero_engine/anim/Sequencer.hpp"
#include "aero_engine/render/WorldRenderer.hpp"
#include "aero_engine/rhi/LightRhi.hpp"
#include "aero_engine/world/SceneDocument.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/pie/PieSessionController.hpp"
#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"
#include "aero_studio/window/StudioCursorManager.hpp"
#include "aero_studio/window/TearOffWindowManager.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace aero_studio {

enum class RhiBackendPreference : std::uint8_t {
    Auto = 0,
    OpenGL33 = 1,
    Software = 2,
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
    bool SaveAndHotReloadActiveScript(const std::string& newCode, ScriptReloadStats* outStats = nullptr);
    bool SaveActiveScene(std::string* outError = nullptr);
    bool SetLanguage(std::string_view langCode);
    bool ExecuteCommand(std::string_view cmd);

    [[nodiscard]] aero::AeroAppHost& AppHost() noexcept { return appHost_; }
    [[nodiscard]] const aero::AeroAppHost& AppHost() const noexcept { return appHost_; }
    [[nodiscard]] aero_engine::SceneDocument& ActiveScene() noexcept { return activeScene_; }
    [[nodiscard]] const aero_engine::SceneDocument& ActiveScene() const noexcept { return activeScene_; }
    [[nodiscard]] EditorTransactionBus& TransactionBus() noexcept { return transactionBus_; }
    [[nodiscard]] AssetDatabase& Assets() noexcept { return assetDb_; }
    [[nodiscard]] PieSessionController& Pie() noexcept { return *pie_; }
    [[nodiscard]] LanguageWorkbenchBridge& Language() noexcept { return langBridge_; }
    [[nodiscard]] XamlSplitDesignerSession& XamlDesigner() noexcept { return xamlDesigner_; }
    [[nodiscard]] FrameProfilerAndRewind& Profiler() noexcept { return profiler_; }
    [[nodiscard]] TearOffWindowManager& TearOffManager() noexcept { return tearOff_; }
    [[nodiscard]] ProjectAotPackager& AotPackager() noexcept { return packager_; }
    [[nodiscard]] aero_engine::SequencerPlayer& Sequencer() noexcept { return sequencer_; }
    [[nodiscard]] aero_engine::LightRhiTarget& ViewportRhi() noexcept { return viewportRhi_; }
    [[nodiscard]] aero_engine::ViewportCamera& Camera() noexcept { return camera_; }
    [[nodiscard]] std::uint64_t SelectedEntityId() const noexcept { return selectedEntityId_; }
    [[nodiscard]] float WindowDpiScale() noexcept { return appHost_.WindowHost().DpiScale(); }
    [[nodiscard]] aero_engine::TransformGizmoMode GizmoMode() const noexcept { return gizmoMode_; }
    void SetGizmoMode(aero_engine::TransformGizmoMode mode);
    [[nodiscard]] bool GizmoSnapEnabled() const noexcept { return gizmoSnapEnabled_; }
    void SetGizmoSnapEnabled(bool enabled);
    [[nodiscard]] aero_engine::GizmoAxis ActiveGizmoAxis() const noexcept { return activeGizmoAxis_; }
    [[nodiscard]] aero_engine::GizmoAxis HoveredGizmoAxis() const noexcept { return hoveredGizmoAxis_; }
    [[nodiscard]] const std::string& ActiveLanguageCode() const noexcept { return activeLanguageCode_; }
    [[nodiscard]] const aero_engine::SequencerClip& ActiveSequencerClip() const noexcept { return activeSequencerClip_; }
    [[nodiscard]] const AotCookReport& LastAotCookReport() const noexcept { return lastAotReport_; }
    [[nodiscard]] const ScriptReloadStats& LastReloadStats() const noexcept { return lastReloadStats_; }
    [[nodiscard]] StudioCursorShape CurrentCursorShape() const noexcept { return currentCursorShape_; }

private:
    bool SyncSceneViewportSizeToLayout();
    void RenderSceneViewportAndPublishTexture();
    bool ProcessPendingUiMailbox();
    void HandleViewportPointerDown(float normX, float normY, int button, int modifiers);
    void HandleViewportPointerMove(float normX, float normY, int modifiers);
    void HandleViewportPointerUp(float normX, float normY, int button);
    void HandleViewportWheel(float wheelDelta);
    void FocusCameraOnSelected();
    [[nodiscard]] bool FindSelectedEntityWorldPosition(aero_engine::FloatVec3& outPos) const;
    void SyncGizmoToolbarToUi();
    void SyncOutlinerToUi();
    void SyncInspectorToUi();
    void SyncAssetBrowserToUi();
    void SyncProfilerToUi();
    void SyncSequencerToUi();
    void SyncStatusBarToUi();
    void PollAndAutoRedockClosedTearOffWindows();
    void UpdateMouseCursor(bool isBusy = false);
    std::vector<realscript::compiler::SourceFile> GatherProjectScriptsAndGraphs();

    WorkbenchConfig config_;
    aero::AeroAppHost appHost_;
    aero_engine::LightRhiTarget viewportRhi_;
    aero_engine::WorldRenderer worldRenderer_;
    aero_engine::ViewportCamera camera_;
    aero::VisualNodeId sceneViewportNodeId_{};

    aero_engine::SceneDocument activeScene_;
    std::filesystem::path activeScenePath_;
    std::filesystem::path activeScriptPath_;
    std::filesystem::path activeXamlPath_;
    std::filesystem::path activeGraphPath_;

    EditorTransactionBus transactionBus_;
    AssetDatabase assetDb_;
    std::unique_ptr<PieSessionController> pie_;
    LanguageWorkbenchBridge langBridge_;
    XamlSplitDesignerSession xamlDesigner_;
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
    bool gizmoSnapEnabled_ = false;
    aero_engine::GizmoAxis activeGizmoAxis_ = aero_engine::GizmoAxis::None;
    aero_engine::GizmoAxis hoveredGizmoAxis_ = aero_engine::GizmoAxis::None;
    float gizmoDragStartNormX_ = 0.0f;
    float gizmoDragStartNormY_ = 0.0f;
    float gizmoAxisScreenDirX_ = 1.0f;
    float gizmoAxisScreenDirY_ = 0.0f;
    float gizmoPixelsPerUnit_ = 60.0f;
    aero_engine::FloatTransform3D gizmoStartTransform_{};
    ViewportCamDragMode camDragMode_ = ViewportCamDragMode::None;
    float lastPointerNormX_ = 0.0f;
    float lastPointerNormY_ = 0.0f;

    std::string activeLanguageCode_ = "en";
    aero_engine::SequencerClip activeSequencerClip_{};
    std::size_t currentRewindSnapshotIndex_ = 0u;
    AotCookReport lastAotReport_{};
    bool codePaneTornOff_ = false;
    StudioCursorManager cursorManager_{};
    StudioCursorShape currentCursorShape_ = StudioCursorShape::Arrow;

    std::uint64_t frameCounter_ = 0;
    std::uint64_t selectedEntityId_ = 0;
    std::int64_t lastHandledCommandSeq_ = 0;
    float lastObservedDpiScale_ = 1.0f;
    ScriptReloadStats lastReloadStats_{};
};

} // namespace aero_studio
