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
#include "aero_studio/window/TearOffWindowManager.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace aero_studio {

struct WorkbenchConfig {
    std::uint32_t windowWidth = 1440u;
    std::uint32_t windowHeight = 860u;
    std::uint32_t sceneViewportWidth = 800u;
    std::uint32_t sceneViewportHeight = 480u;
    bool headless = false;
    bool preferSoftwareRasterizer = false;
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
    [[nodiscard]] const ScriptReloadStats& LastReloadStats() const noexcept { return lastReloadStats_; }

private:
    void RenderSceneViewportAndPublishTexture();
    void ProcessPendingUiMailbox();
    void SyncOutlinerToUi();
    void SyncInspectorToUi();
    void SyncStatusBarToUi();
    std::vector<realscript::compiler::SourceFile> GatherProjectScriptsAndGraphs();

    WorkbenchConfig config_;
    aero::AeroAppHost appHost_;
    aero_engine::LightRhiTarget viewportRhi_;
    aero_engine::WorldRenderer worldRenderer_;
    aero_engine::ViewportCamera camera_;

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

    std::uint64_t frameCounter_ = 0;
    std::uint64_t selectedEntityId_ = 0;
    std::int64_t lastHandledCommandSeq_ = 0;
    ScriptReloadStats lastReloadStats_{};
};

} // namespace aero_studio
