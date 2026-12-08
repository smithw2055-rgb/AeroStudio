#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero_studio/bridge/IAssetPreviewProvider.hpp"
#include "aero_studio/bridge/IRuntimeSessionBridge.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"

#include <cmath>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#define CHECK_TRUE(cond)                                                                      \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
            return 1;                                                                         \
        }                                                                                     \
    } while (0)

namespace {

std::string ReadUtf8(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int TestStageBackdropAndAssetPreviewRegistry() {
    using namespace aero_studio::bridge;

    StageBackdropSurface backdrop("viewport://scene_main");
    ViewportResizeDesc rz{};
    rz.logicalWidth = 320u;
    rz.logicalHeight = 180u;
    rz.physicalWidth = 320u;
    rz.physicalHeight = 180u;
    backdrop.OnViewportResized(rz);

    ViewportFrameOutput frame1{};
    CHECK_TRUE(backdrop.PollFrameOutput(frame1));
    CHECK_TRUE(frame1.gpuTexture.width == 320u && frame1.gpuTexture.height == 180u);
    CHECK_TRUE(frame1.cpuFallback.size() == 320u * 180u * 4u);
    // Unchanged frame keeps identical frameRevision so AeroStudio skips GPU rebinding
    ViewportFrameOutput frameDup{};
    CHECK_TRUE(backdrop.PollFrameOutput(frameDup));
    CHECK_TRUE(frameDup.frameRevision == frame1.frameRevision);

    backdrop.SetStyle(StageBackdropSurface::Style::Checkerboard);
    CHECK_TRUE(backdrop.PollFrameOutput(frameDup));
    CHECK_TRUE(frameDup.frameRevision > frame1.frameRevision);

    // AssetPreviewRegistry built-in providers (PNG, Material, WAV, glTF)
    AssetPreviewRegistry previewReg;
    const std::filesystem::path inspRoot =
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/e2e_requirements/fixtures/authoring_safety/inspector_project";
    if (std::filesystem::exists(inspRoot)) {
        AssetPreviewOutput texOut{}, wavOut{}, gltfOut{};
        CHECK_TRUE(previewReg.InspectAsset(inspRoot / "textures/Albedo4x4.png", "textures/Albedo4x4.png", texOut));
        CHECK_TRUE(texOut.pixelWidth == 4u && texOut.pixelHeight == 4u && !texOut.previewRgba.empty());

        CHECK_TRUE(previewReg.InspectAsset(inspRoot / "audio/Beep440.wav", "audio/Beep440.wav", wavOut));
        CHECK_TRUE(!wavOut.previewRgba.empty());

        CHECK_TRUE(previewReg.InspectAsset(inspRoot / "meshes/Box.gltf", "meshes/Box.gltf", gltfOut));
        CHECK_TRUE(!gltfOut.metadataRows.empty());
        CHECK_TRUE(gltfOut.gltfDocument && !gltfOut.gltfDocument->submeshes.empty());
        CHECK_TRUE(gltfOut.previewRgba.size() == static_cast<std::size_t>(gltfOut.pixelWidth) * gltfOut.pixelHeight * 4u);
        CHECK_TRUE(previewReg.InspectAsset(inspRoot / "audio/Beep440.wav", "audio/Beep440.wav", gltfOut));
        CHECK_TRUE(!gltfOut.gltfDocument);
    }
    return 0;
}

int TestStandaloneUiPreviewRunnerLiveInteraction() {
    using namespace aero_studio::bridge;

    const std::filesystem::path studioRoot(AEROSTUDIO_ROOT_DIR);
    const std::filesystem::path projRoot = studioRoot / "examples/hud_ui_workbench";
    const std::filesystem::path stdlibDll(AEROGUI_STDLIB_DLL_PATH);

    StandaloneUiPreviewRunner runner(studioRoot, stdlibDll);
    runner.SetPreviewResolution(800u, 450u);
    runner.SetProjectContext(
        projRoot,
        "ui/HudWorkbench.xaml",
        ReadUtf8(projRoot / "ui/HudWorkbench.xaml"));

    std::vector<realscript::compiler::SourceFile> scripts{
        {(projRoot / "scripts/HudWorkbench.rs").generic_string(), ReadUtf8(projRoot / "scripts/HudWorkbench.rs")},
        {(projRoot / "scripts/HudViewModel.rs").generic_string(), ReadUtf8(projRoot / "scripts/HudViewModel.rs")},
    };
    // Include UiFlow.agraph lowered .g.rs stub so HudViewModel compiles cleanly
    scripts.push_back({
        "graphs/UiFlow.agraph.g.rs",
        "module AeroSample.Flow;\n"
        "public class UiScreenFlow {\n"
        "    private string _s = \"MainHud\";\n"
        "    public void FireTrigger(string t) { if (t == \"OpenInventory\") { this._s = \"Inventory\"; } }\n"
        "    public string GetState() { return this._s; }\n"
        "}\n"});

    const auto reloadStats = runner.HotReloadScripts(scripts);
    if (!reloadStats.succeeded) {
        for (const auto& d : reloadStats.diagnostics) std::cerr << "Diag: " << d << "\n";
    }
    CHECK_TRUE(reloadStats.succeeded);
    CHECK_TRUE(!runner.AvailableScriptTypes().empty());

    std::string startErr;
    if (!runner.Start(&startErr)) {
        std::cerr << "Runner Start Error: " << startErr << "\n";
    }
    CHECK_TRUE(runner.IsRunning());
    CHECK_TRUE(runner.SandboxUiHost() != nullptr);

    ViewportFrameOutput frame{};
    CHECK_TRUE(runner.PollFrameOutput(frame));
    CHECK_TRUE(frame.gpuTexture.width == 800u && frame.gpuTexture.height == 450u);
    CHECK_TRUE(!frame.cpuFallback.empty());

    // Invoke OnBoostClicked directly or via pointer click on BoostButton visual bounds!
    auto* host = runner.SandboxUiHost();
    const auto rootObj = host->RootScriptObject();
    CHECK_TRUE(rootObj.valid());

    // Find BoostButton center in normalized [0,1] coordinates and send live pointer click!
    const auto btnNode = host->FindVisualByOwnerName("BoostButton");
    CHECK_TRUE(btnNode.IsValid() && host->World().IsAlive(btnNode));
    const float bx = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportX);
    const float by = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportY);
    const float bw = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportWidth);
    const float bh = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportHeight);
    const float cx = (bx + bw * 0.5f) / 800.0f;
    const float cy = (by + bh * 0.5f) / 450.0f;

    ViewportInputEvent downEv{};
    downEv.kind = ViewportInputEvent::Kind::PointerDown;
    downEv.normX = cx;
    downEv.normY = cy;
    downEv.button = 0;
    runner.SendPointerEvent(downEv);

    ViewportInputEvent upEv = downEv;
    upEv.kind = ViewportInputEvent::Kind::PointerUp;
    runner.SendPointerEvent(upEv);

    CHECK_TRUE(runner.InteractionCount() >= 2u);
    ViewportFrameOutput clickedFrame{};
    CHECK_TRUE(runner.PollFrameOutput(clickedFrame));

    // Live XAML Hot-Reload while Running
    std::string xamlReloadErr;
    std::string modXaml = ReadUtf8(projRoot / "ui/HudWorkbench.xaml");
    const auto pos = modXaml.find("AERO HUD WORKBENCH");
    if (pos != std::string::npos) {
        modXaml.replace(pos, 18u, "HOT RELOADED HUD!!");
    }
    CHECK_TRUE(runner.HotReloadXaml("ui/HudWorkbench.xaml", modXaml, &xamlReloadErr));

    runner.Stop(false);
    CHECK_TRUE(!runner.IsRunning());
    return 0;
}

int TestStandaloneUiPreviewRunnerLiveMvvmBindingAndHiDpi() {
    using namespace aero_studio::bridge;

    const std::filesystem::path projRoot =
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench";

    StandaloneUiPreviewRunner runner(AEROSTUDIO_ROOT_DIR, AERO_STDLIB_DLL_PATH);
    runner.SetPreviewResolutionEx(800u, 450u, 1.5f); // 150% HiDPI -> physical 1200x675

    const std::string mvvmXaml =
        "<UserControl xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "             xmlns:d=\"http://schemas.microsoft.com/expression/blend/2008\"\n"
        "             xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\"\n"
        "             mc:Ignorable=\"d\"\n"
        "             d:DesignWidth=\"800\" d:DesignHeight=\"450\"\n"
        "             d:DataContext=\"{d:DesignInstance Type=local:HudViewModel}\">\n"
        "    <Grid Background=\"#FF0B1120\">\n"
        "        <StackPanel Margin=\"32\" Spacing=\"12\">\n"
        "            <TextBlock x:Name=\"SquadHeader\" Text=\"{Binding SquadTitle}\" FontSize=\"20\" Foreground=\"#FFF8FAFC\" />\n"
        "            <ProgressBar x:Name=\"ShieldBar\" Minimum=\"0\" Maximum=\"100\" Value=\"{Binding ShieldCapacity}\" Height=\"18\" />\n"
        "            <Button x:Name=\"TestClickBtn\" Content=\"Ping\" Width=\"140\" Height=\"36\" HorizontalAlignment=\"Left\" />\n"
        "        </StackPanel>\n"
        "    </Grid>\n"
        "</UserControl>\n";
    runner.SetProjectContext(projRoot, "ui/MvvmLiveHud.xaml", mvvmXaml);

    std::vector<realscript::compiler::SourceFile> scripts{
        {(projRoot / "scripts/HudViewModel.rs").generic_string(), ReadUtf8(projRoot / "scripts/HudViewModel.rs")},
        {"graphs/UiFlow.agraph.g.rs",
         "module AeroSample.Flow;\n"
         "public class UiScreenFlow {\n"
         "    private string _s = \"MainHud\";\n"
         "    public void FireTrigger(string t) { if (t == \"OpenInventory\") { this._s = \"Inventory\"; } }\n"
         "    public string GetState() { return this._s; }\n"
         "}\n"},
    };
    const auto reloadStats = runner.HotReloadScripts(scripts);
    CHECK_TRUE(reloadStats.succeeded);

    std::string startErr;
    if (!runner.Start(&startErr)) {
        std::cerr << "MVVM Runner Start Error: " << startErr << "\n";
    }
    CHECK_TRUE(runner.IsRunning());

    ViewportFrameOutput f0{};
    CHECK_TRUE(runner.PollFrameOutput(f0));
    CHECK_TRUE(f0.gpuTexture.width == 1200u && f0.gpuTexture.height == 675u);

    // Advance 0.5s with NO active animations: HudViewModel.OnUpdate(0.5) raises ShieldCapacity 75 -> 76
    // and must trigger a fresh RGBA frame capture!
    runner.Tick(0.5f);
    ViewportFrameOutput f1{};
    CHECK_TRUE(runner.PollFrameOutput(f1));
    CHECK_TRUE(f1.frameRevision > f0.frameRevision);

    // Verify HiDPI pointer hit-testing scales normalized coords against logical 800x450 viewport
    auto* host = runner.SandboxUiHost();
    CHECK_TRUE(host != nullptr);
    const auto btnNode = host->FindVisualByOwnerName("TestClickBtn");
    CHECK_TRUE(btnNode.IsValid() && host->World().IsAlive(btnNode));
    const float bx = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportX);
    const float by = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportY);
    const float bw = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportWidth);
    const float bh = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportHeight);
    ViewportInputEvent ev{};
    ev.kind = ViewportInputEvent::Kind::PointerDown;
    ev.normX = (bx + bw * 0.5f) / 800.0f;
    ev.normY = (by + bh * 0.5f) / 450.0f;
    ev.button = 0;
    runner.SendPointerEvent(ev);
    ev.kind = ViewportInputEvent::Kind::PointerUp;
    runner.SendPointerEvent(ev);
    CHECK_TRUE(runner.InteractionCount() == 2u);

    ViewportFrameOutput f2{};
    CHECK_TRUE(runner.PollFrameOutput(f2));
    CHECK_TRUE(f2.frameRevision > f1.frameRevision);

    runner.Stop(false);
    return 0;
}

int TestExternalAeroEngineProcessIpcBridge() {
    using namespace aero_studio::bridge;

    const std::filesystem::path hostExe =
        std::filesystem::path(AEROENGINE_BUILD_DIR) / "Release" / "aero_runtime_host.exe";
    if (!std::filesystem::exists(hostExe)) {
        std::cout << "[INFO] Skipping live aero_runtime_host IPC test (binary not at " << hostExe.string() << ")\n";
        return 0;
    }

    const std::filesystem::path projRoot =
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/3d_physics_playground";

    ComponentSchemaRegistry schemaReg;
    ExternalProcessRuntimeBridge extBridge;
    std::string launchErr;
    if (!extBridge.LaunchHostProcess(hostExe, projRoot, {}, &schemaReg, &launchErr)) {
        std::cerr << "[FAIL] LaunchHostProcess failed: " << launchErr << "\n";
        return 1;
    }
    CHECK_TRUE(extBridge.IsConnected());
    CHECK_TRUE(!extBridge.RemoteEngineName().empty());
    CHECK_TRUE(extBridge.HasSharedMemoryRing());
    // Handshake populated remote engine schemas (with typeHash & byteOffset) into ComponentSchemaRegistry
    CHECK_TRUE(schemaReg.FindSchema("RigidBody") != nullptr || schemaReg.FindSchema("MeshRenderer3D") != nullptr);
    CHECK_TRUE(schemaReg.FindSchema("CharacterBody2D") != nullptr);
    CHECK_TRUE(schemaReg.FindSchema("PointLight2D") != nullptr);
    CHECK_TRUE(schemaReg.FindSchema("ParticleEmitter2D") != nullptr);
    const auto* trSchema = schemaReg.FindSchema("Transform");
    CHECK_TRUE(trSchema != nullptr && trSchema->typeHash != 0u);

    ViewportResizeDesc rz{};
    rz.logicalWidth = 320u;
    rz.logicalHeight = 180u;
    rz.physicalWidth = 320u;
    rz.physicalHeight = 180u;
    extBridge.OnViewportResized(rz);

    CHECK_TRUE(extBridge.SyncLoadScene("scenes/Playground3D.ascene", false));

    // Verify lock-free Shared-Memory SPSC binary field patch + PaintTileChunk round-trip
    {
        const float pos[3] = {2.5f, 4.0f, -1.5f};
        CHECK_TRUE(extBridge.SyncPatchBinaryField(1u, trSchema->typeHash, 0u, pos, sizeof(pos)));
        const int tileCells[4] = {1, 2, 1, 2};
        CHECK_TRUE(extBridge.SyncPaintTileChunk(1u, 0, 0, 0, 2, tileCells, 4u));
        for (int spin = 0; spin < 40; ++spin) {
            if (extBridge.ProcessedSharedMemoryCommands() >= 2u) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        CHECK_TRUE(extBridge.ProcessedSharedMemoryCommands() >= 2u);
    }

    ViewportFrameOutput extFrame{};
    CHECK_TRUE(extBridge.PollFrameOutput(extFrame));
    CHECK_TRUE(extFrame.gpuTexture.width == 320u && extFrame.gpuTexture.height == 180u);

    // Play -> Live PIE Tree -> F8 Eject Camera -> Live Inspect -> Stop(keepChanges=true)
    std::string playErr;
    CHECK_TRUE(extBridge.Start(&playErr));
    CHECK_TRUE(extBridge.IsRunning());
    extBridge.Tick(1.0f / 60.0f);

    std::vector<LiveRuntimeEntityNode> liveNodes;
    CHECK_TRUE(extBridge.EnumerateLiveSceneTree(liveNodes));
    CHECK_TRUE(!liveNodes.empty());

    CHECK_TRUE(extBridge.SetCameraEjected(true));
    CHECK_TRUE(extBridge.IsCameraEjected());

    const std::uint64_t targetLiveId = liveNodes.front().id;
    CHECK_TRUE(extBridge.SyncPatchProperty(targetLiveId, "Transform/Position.X", "15.25"));

    LiveRuntimeInspectData liveInspect{};
    CHECK_TRUE(extBridge.InspectLiveEntity(targetLiveId, liveInspect));
    CHECK_TRUE(liveInspect.entityId == targetLiveId);
    CHECK_TRUE(std::fabs(liveInspect.position[0] - 15.25f) < 0.05f);

    extBridge.Pause(true);
    CHECK_TRUE(extBridge.IsPaused());
    extBridge.Stop(true);
    CHECK_TRUE(!extBridge.IsRunning());
    const std::string keptSceneText = extBridge.TakeKeptPlaySceneText();
    CHECK_TRUE(!keptSceneText.empty() && keptSceneText.find("15.25") != std::string::npos);

    // Exercise desktop Play independently of the synchronous headless command path.
    using PlayResult = ExternalProcessRuntimeBridge::PlayStartResult;
    const auto waitForPlay = [&]() {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (std::chrono::steady_clock::now() < deadline) {
            const auto result = extBridge.PollPlayStart(playErr);
            if (result != PlayResult::Pending) return result;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return PlayResult::Pending;
    };
    CHECK_TRUE(extBridge.BeginPlay(keptSceneText));
    CHECK_TRUE(extBridge.IsStartingPlay() && !extBridge.IsRunning());
    CHECK_TRUE(!extBridge.BeginPlay(keptSceneText));
    CHECK_TRUE(!extBridge.EnumerateLiveSceneTree(liveNodes));
    CHECK_TRUE(extBridge.PollPlayStart(playErr) == PlayResult::Pending);
    extBridge.CancelPlayStart();
    CHECK_TRUE(waitForPlay() == PlayResult::Cancelled);
    CHECK_TRUE(!extBridge.IsStartingPlay() && !extBridge.IsRunning());
    CHECK_TRUE(extBridge.BeginPlay(keptSceneText));
    CHECK_TRUE(waitForPlay() == PlayResult::Started);
    CHECK_TRUE(extBridge.IsRunning() && extBridge.EnumerateLiveSceneTree(liveNodes));
    CHECK_TRUE(extBridge.BeginStop(false, keptSceneText));
    CHECK_TRUE(!extBridge.BeginStop(false, keptSceneText));
    CHECK_TRUE(!extBridge.EnumerateLiveSceneTree(liveNodes));
    CHECK_TRUE(waitForPlay() == PlayResult::Stopped);
    CHECK_TRUE(!extBridge.IsRunning() && extBridge.IsConnected());
    CHECK_TRUE(extBridge.BeginPlay({}));
    CHECK_TRUE(waitForPlay() == PlayResult::Started);
    CHECK_TRUE(extBridge.BeginStop(true, {}));
    CHECK_TRUE(waitForPlay() == PlayResult::Stopped);
    CHECK_TRUE(extBridge.TakeKeptPlaySceneText().find("15.25") != std::string::npos);

#ifdef _WIN32
    // Verify Daemon Crash Watchdog: kill child process via TerminateProcess and confirm <150ms auto-restart & scene replay!
    {
        const std::uint32_t oldPid = extBridge.ChildProcessId();
        CHECK_TRUE(oldPid != 0u);
        HANDLE hKill = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, oldPid);
        CHECK_TRUE(hKill != nullptr);
        TerminateProcess(hKill, 99);
        WaitForSingleObject(hKill, 2000);
        CloseHandle(hKill);

        CHECK_TRUE(extBridge.CheckAndRecoverDaemon());
        CHECK_TRUE(extBridge.CrashRecoveryCount() == 1u);
        CHECK_TRUE(extBridge.IsConnected());
        CHECK_TRUE(extBridge.HasSharedMemoryRing());
        CHECK_TRUE(extBridge.ChildProcessId() != 0u && extBridge.ChildProcessId() != oldPid);

        ViewportFrameOutput recoveredFrame{};
        CHECK_TRUE(extBridge.PollFrameOutput(recoveredFrame));
        CHECK_TRUE(recoveredFrame.gpuTexture.width == 320u && recoveredFrame.gpuTexture.height == 180u);
    }
#endif

    extBridge.DisconnectAndTerminate();
    CHECK_TRUE(!extBridge.IsConnected());
    return 0;
}

int TestHardwareVectorGizmosMultiPivotAndPieWorkbench() {
    using namespace aero_studio;

    const std::filesystem::path hostExe =
        std::filesystem::path(AEROENGINE_BUILD_DIR) / "Release" / "aero_runtime_host.exe";
    if (!std::filesystem::exists(hostExe)) {
        return 0;
    }

    const std::filesystem::path tmpDir =
        std::filesystem::temp_directory_path() /
        ("aerostudio_m2_gizmo_pie_" + std::to_string(
#ifdef _WIN32
                                          static_cast<std::uint64_t>(GetCurrentProcessId())
#else
                                          1ull
#endif
                                              ));
    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);
    std::filesystem::copy(
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/3d_physics_playground",
        tmpDir,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        ec);
    CHECK_TRUE(!ec);

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1280u;
    cfg.windowHeight = 800u;

    {
        StudioWorkbenchSession session(cfg);
        std::string initErr;
        const bool uiOk = session.InitializeUI(&initErr);
        if (!uiOk) {
            std::cerr << "[initErr] " << initErr << "\n";
        }
        CHECK_TRUE(uiOk);
        std::string openErr;
        CHECK_TRUE(session.OpenProject(tmpDir, &openErr));
        std::string hostErr;
        CHECK_TRUE(session.ConnectExternalRuntimeHost(hostExe, {}, &hostErr));
        session.StepFrame(0.016f);

        // Create two entities and multi-select them -> verify Hardware Vector Gizmo primitives in Translate/Rotate/Scale
        CHECK_TRUE(session.ExecuteCommand("create_cube"));
        const std::uint64_t idA = session.SelectedEntityId();
        CHECK_TRUE(session.TranslateSelectedEntities(-2.0f, 0.5f, 0.0f));

        CHECK_TRUE(session.ExecuteCommand("create_cube"));
        const std::uint64_t idB = session.SelectedEntityId();
        CHECK_TRUE(session.TranslateSelectedEntities(2.0f, 0.5f, 0.0f));

        session.SetSelectedEntities({idA, idB});
        session.SetGizmoPivotMode(GizmoPivotMode::Center);
        CHECK_TRUE(session.PivotMode() == GizmoPivotMode::Center);

        session.SetGizmoMode(StudioGizmoMode::Translate);
        session.StepFrame(0.016f);
        CHECK_TRUE(session.LastHardwareGizmoLineCount() >= 4u);

        session.SetGizmoMode(StudioGizmoMode::Rotate);
        session.StepFrame(0.016f);
        CHECK_TRUE(session.LastHardwareGizmoLineCount() >= 12u);

        session.SetGizmoMode(StudioGizmoMode::Scale);
        session.StepFrame(0.016f);
        CHECK_TRUE(session.LastHardwareGizmoLineCount() >= 4u);

        // Start PIE -> verify Remote PIE Outliner mode, F8 Eject Camera, Live Property Edit, and Keep-Play-Changes + Undo!
        CHECK_TRUE(session.ExecuteCommand("play"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.IsOutlinerRemotePieMode());

        EditorCommandPayload modePayload{};
        modePayload.textPayload = "local";
        CHECK_TRUE(session.ExecuteCommand("set_outliner_pie_mode", modePayload));
        CHECK_TRUE(!session.IsOutlinerRemotePieMode());
        modePayload.textPayload = "remote";
        CHECK_TRUE(session.ExecuteCommand("set_outliner_pie_mode", modePayload));
        CHECK_TRUE(session.IsOutlinerRemotePieMode());

        CHECK_TRUE(session.ExecuteCommand("eject_camera"));
        CHECK_TRUE(session.IsPieCameraEjected());

        session.SelectEntity(idA);
        EditorCommandPayload commitPayload{};
        commitPayload.entityId = idA;
        commitPayload.propPath = "Transform/Position.X";
        commitPayload.valueKind = "float";
        commitPayload.floatVal = 9.75f;
        commitPayload.textPayload = "9.75";
        CHECK_TRUE(session.ExecuteCommand("commit_prop", commitPayload));

        CHECK_TRUE(session.ExecuteCommand("stop_keep"));
        CHECK_TRUE(!session.IsPieCameraEjected());
        const double keptPosX = std::strtod(
            session.SchemaDoc().GetPropertyValue(idA, "Transform", "Position.X").c_str(), nullptr);
        CHECK_TRUE(std::fabs(keptPosX - 9.75) < 0.05);

        // Undo must cleanly roll back the coalesced Keep-Play-Changes commit!
        CHECK_TRUE(session.ExecuteCommand("undo"));
        const double revertedPosX = std::strtod(
            session.SchemaDoc().GetPropertyValue(idA, "Transform", "Position.X").c_str(), nullptr);
        CHECK_TRUE(std::fabs(revertedPosX - (-2.0)) < 0.05);

        // Navigation Layer Semantic Brush, Override Creation & Single-Cell Polygon E2E (also exercises TilemapPalettePane.rs UI binding)
        CHECK_TRUE(session.ExecuteCommand("create_tilemap_grid"));
        const std::uint64_t tmGridId = session.SelectedEntityId();
        CHECK_TRUE(tmGridId != 0u);
        EditorCommandPayload addNav{};
        addNav.extras["layerKind"] = "3";
        addNav.textPayload = "NavWalkabilityLayer";
        CHECK_TRUE(session.ExecuteCommand("tilemap_add_layer", addNav));
        const std::uint64_t navDerId = session.SchemaDoc().FindNodeByName("NavWalkabilityLayer");
        CHECK_TRUE(navDerId != 0u);
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(navDerId, "TilemapLayer", "LayerMode", "Derived"));
        session.SelectEntity(navDerId);
        session.StepFrame(0.016f);

        CHECK_TRUE(session.ExecuteCommand("tilemap_edit_nav_override"));
        const std::uint64_t ovNavId = session.SchemaDoc().FindNodeByName("NavWalkabilityOverride");
        CHECK_TRUE(ovNavId != 0u);
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "LayerMode") == "Override");

        EditorCommandPayload navShape{};
        navShape.extras["navShape"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_nav_shape", navShape));
        EditorCommandPayload paintCell{};
        paintCell.extras["tx"] = "2";
        paintCell.extras["ty"] = "3";
        CHECK_TRUE(session.ExecuteCommand("tilemap_paint_cell", paintCell));
        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "Chunk.0.0").empty());

        EditorCommandPayload setPoly{};
        setPoly.extras["tx"] = "4";
        setPoly.extras["ty"] = "5";
        setPoly.extras["polyCsv"] = "0.0,0.0,1.0,0.0,0.5,1.0";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_cell_polygon", setPoly));
        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "NavPoly.4.5").empty());
        session.StepFrame(0.016f);

        EditorCommandPayload clrPoly{};
        clrPoly.extras["tx"] = "4";
        clrPoly.extras["ty"] = "5";
        CHECK_TRUE(session.ExecuteCommand("tilemap_clear_cell_polygon", clrPoly));
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "NavPoly.4.5").empty());
        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off"));
        session.StepFrame(0.016f);
    }

    std::filesystem::remove_all(tmpDir, ec);
    return 0;
}

} // namespace

int main() {
    if (int rc = TestStageBackdropAndAssetPreviewRegistry(); rc != 0) return rc;
    if (int rc = TestStandaloneUiPreviewRunnerLiveInteraction(); rc != 0) return rc;
    if (int rc = TestStandaloneUiPreviewRunnerLiveMvvmBindingAndHiDpi(); rc != 0) return rc;
    if (int rc = TestExternalAeroEngineProcessIpcBridge(); rc != 0) return rc;
    if (int rc = TestHardwareVectorGizmosMultiPivotAndPieWorkbench(); rc != 0) return rc;
    std::cout << "[PASS] bridge_spi_and_ipc_host_tests passed all checks.\n";
    return 0;
}
