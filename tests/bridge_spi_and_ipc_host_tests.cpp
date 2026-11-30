#include "aero_studio/bridge/IAssetPreviewProvider.hpp"
#include "aero_studio/bridge/IRuntimeSessionBridge.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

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
    // Handshake populated remote engine schemas into ComponentSchemaRegistry
    CHECK_TRUE(schemaReg.FindSchema("RigidBody") != nullptr || schemaReg.FindSchema("MeshRenderer3D") != nullptr);

    ViewportResizeDesc rz{};
    rz.logicalWidth = 320u;
    rz.logicalHeight = 180u;
    rz.physicalWidth = 320u;
    rz.physicalHeight = 180u;
    extBridge.OnViewportResized(rz);

    CHECK_TRUE(extBridge.SyncLoadScene("scenes/Playground3D.ascene", false));

    ViewportFrameOutput extFrame{};
    CHECK_TRUE(extBridge.PollFrameOutput(extFrame));
    CHECK_TRUE(extFrame.gpuTexture.width == 320u && extFrame.gpuTexture.height == 180u);

    // Play -> Tick -> Pause -> Stop over Named Pipe JSON-RPC
    std::string playErr;
    CHECK_TRUE(extBridge.Start(&playErr));
    CHECK_TRUE(extBridge.IsRunning());
    extBridge.Tick(1.0f / 60.0f);
    extBridge.Pause(true);
    CHECK_TRUE(extBridge.IsPaused());
    extBridge.Stop(false);
    CHECK_TRUE(!extBridge.IsRunning());

    extBridge.DisconnectAndTerminate();
    CHECK_TRUE(!extBridge.IsConnected());
    return 0;
}

} // namespace

int main() {
    if (int rc = TestStageBackdropAndAssetPreviewRegistry(); rc != 0) return rc;
    if (int rc = TestStandaloneUiPreviewRunnerLiveInteraction(); rc != 0) return rc;
    if (int rc = TestExternalAeroEngineProcessIpcBridge(); rc != 0) return rc;
    std::cout << "[PASS] bridge_spi_and_ipc_host_tests passed all checks.\n";
    return 0;
}
