#include "aero_engine/anim/Sequencer.hpp"
#include "aero_engine/assets/MaterialAsset.hpp"
#include "aero_engine/world/SceneDocument.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/plugins/EditorPluginRegistry.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"
#include "realscript/plugin/ModHost.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

int gFailures = 0;

void CheckImpl(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] %s:%d: %s\n", file, line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) CheckImpl((expr), #expr, __FILE__, __LINE__)

std::string ReadFileText(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string QuoteArg(std::string_view arg) {
    std::string out;
    out.reserve(arg.size() + 2u);
    out.push_back('"');
    for (char c : arg) {
        if (c == '"') out += "\\\"";
        else out.push_back(c);
    }
    out.push_back('"');
    return out;
}

bool RunSubprocessWithOptionalStdin(
    const std::vector<std::string>& args,
    const std::string& stdinPayload,
    std::string& outOutput,
    int& outExitCode) {
    outOutput.clear();
    outExitCode = -1;
    if (args.empty()) return false;

    std::string cmdLine;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i > 0u) cmdLine.push_back(' ');
        cmdLine += QuoteArg(args[i]);
    }

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE outRead = nullptr;
    HANDLE outWrite = nullptr;
    if (!CreatePipe(&outRead, &outWrite, &sa, 0)) return false;
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE inRead = nullptr;
    HANDLE inWrite = nullptr;
    if (!CreatePipe(&inRead, &inWrite, &sa, 0)) {
        CloseHandle(outRead);
        CloseHandle(outWrite);
        return false;
    }
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = outWrite;
    si.hStdError = outWrite;
    si.hStdInput = inRead;

    PROCESS_INFORMATION pi{};
    std::vector<char> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back('\0');
    const BOOL ok = CreateProcessA(
        nullptr,
        mutableCmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi);
    CloseHandle(outWrite);
    CloseHandle(inRead);
    if (!ok) {
        CloseHandle(outRead);
        CloseHandle(inWrite);
        return false;
    }

    if (!stdinPayload.empty()) {
        DWORD written = 0;
        (void)WriteFile(inWrite, stdinPayload.data(), static_cast<DWORD>(stdinPayload.size()), &written, nullptr);
    }
    CloseHandle(inWrite);

    char buf[4096];
    DWORD bytesRead = 0;
    while (ReadFile(outRead, buf, sizeof(buf), &bytesRead, nullptr) && bytesRead > 0) {
        outOutput.append(buf, bytesRead);
    }
    WaitForSingleObject(pi.hProcess, 60000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(outRead);
    outExitCode = static_cast<int>(exitCode);
    return true;
#else
    (void)stdinPayload;
    FILE* pipe = popen((cmdLine + " 2>&1").c_str(), "r");
    if (!pipe) return false;
    char buf[4096];
    while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
        outOutput += buf;
    }
    outExitCode = pclose(pipe);
    return true;
#endif
}

std::string FrameLspMessage(std::string_view jsonBody) {
    return "Content-Length: " + std::to_string(jsonBody.size()) + "\r\n\r\n" + std::string(jsonBody);
}

// ============================================================================
// 1. Sample Showcase Assets + Multi-Preset AOT Cook + .aeropak Verification
//    + Real Standalone /GR- Executable Build & Headless Run!
// ============================================================================
void TestMultiPresetCookAeroPakAndStandaloneZeroRttiBuild() {
    std::error_code ec;
    const auto rootDir = std::filesystem::path(AEROSTUDIO_ROOT_DIR);
    const auto proj3D = rootDir / "examples" / "3d_physics_playground";
    const auto proj2D = rootDir / "examples" / "2d_platformer";
    const auto tmpRoot = std::filesystem::temp_directory_path(ec) / "aero_p9_ship";
    std::filesystem::remove_all(tmpRoot, ec);
    std::filesystem::create_directories(tmpRoot, ec);

    // 1a. Verify showcase sample assets in both 3d_physics_playground and 2d_platformer
    aero_studio::ProjectSettings cfg3D{};
    std::string err;
    CHECK(cfg3D.LoadFromFile(proj3D / "project.aeroproj", &err));
    CHECK(cfg3D.projectName == "Playground3D");
    CHECK(cfg3D.startupScenePath == "scenes/Playground3D.ascene");
    CHECK(cfg3D.defaultRenderMode == "3D");
    CHECK(cfg3D.inputActions.size() >= 5u);
    CHECK(!cfg3D.physicsLayers.LayersCollide(3, 6)); // World vs UI disabled!

    aero_engine::MaterialAsset heroMat;
    CHECK(heroMat.LoadFromFile(proj3D / "materials" / "HeroMetal.amat", &err));
    CHECK(heroMat.name == "HeroMetal");
    CHECK(std::fabs(heroMat.metallic - 0.85f) < 1e-3f);
    CHECK(std::fabs(heroMat.roughness - 0.22f) < 1e-3f);

    aero_engine::SequencerClip hoverClip;
    CHECK(hoverClip.ParseFromText(ReadFileText(proj3D / "animations" / "HeroHover.aseq"), &err));
    CHECK(hoverClip.Name() == "HeroHover" && hoverClip.Looping());
    CHECK(hoverClip.floatTracks.size() == 1u && hoverClip.floatTracks[0].keys.size() == 3u);
    CHECK(hoverClip.floatTracks[0].Evaluate(1.0) > 1.6f);

    aero_studio::ProjectSettings cfg2D{};
    CHECK(cfg2D.LoadFromFile(proj2D / "project.aeroproj", &err));
    CHECK(cfg2D.projectName == "Platformer2D");
    CHECK(cfg2D.startupScenePath == "scenes/Level1.ascene");
    CHECK(cfg2D.defaultRenderMode == "2D");

    aero_engine::SequencerClip coinClip;
    CHECK(coinClip.ParseFromText(ReadFileText(proj2D / "animations" / "CoinSpin.aseq"), &err));
    CHECK(coinClip.Name() == "CoinSpin" && coinClip.Looping());
    CHECK(coinClip.floatTracks.size() == 2u);

    // 1b. Cook examples/3d_physics_playground across ALL 3 presets (Debug, Profile, ReleaseAot)
    aero_studio::AssetDatabase db;
    CHECK(db.OpenProjectRoot(proj3D, &err));
    const auto* entryRec = db.FindByRelativePath("scenes/Playground3D.ascene");
    CHECK(entryRec != nullptr);
    if (!entryRec) return;

    aero_studio::ProjectAotPackager packager(db);
    struct PresetCase {
        aero_studio::AotExportPreset preset;
        const char* folder;
        const char* expectedMacro;
    };
    const PresetCase presets[] = {
        {aero_studio::AotExportPreset::Debug, "ship_debug", "AERO_SHIP_PRESET_DEBUG=1"},
        {aero_studio::AotExportPreset::Profile, "ship_profile", "AERO_SHIP_PRESET_PROFILE=1"},
        {aero_studio::AotExportPreset::ReleaseAot, "ship_release", "AERO_SHIP_PRESET_RELEASE_AOT=1"},
    };

    std::filesystem::path releaseOutDir;
    for (const auto& pc : presets) {
        const auto outDir = tmpRoot / pc.folder;
        const auto report = packager.CookAndExportNativeAot(entryRec->guid, outDir, "PlaygroundShip", pc.preset);
        CHECK(report.succeeded);
        CHECK(report.preset == pc.preset);
        CHECK(report.aotContentHash != 0u);
        CHECK(std::filesystem::exists(report.generatedPakPath, ec));
        CHECK(std::filesystem::exists(report.generatedMainShipPath, ec));
        CHECK(std::filesystem::exists(report.generatedCmakePath, ec));
        CHECK(std::filesystem::exists(outDir / "CMakeLists.txt", ec));

        // Verify game.aeropak loads every cooked scene, prefab, material, animation, XAML, and project manifest
        aero_studio::AeroPakReader pak;
        std::string pakErr;
        CHECK(pak.OpenFile(report.generatedPakPath, &pakErr));
        CHECK(pak.VerifyIntegrity(&pakErr));

        const auto sceneView = pak.ReadView("scenes/Playground3D.ascene");
        CHECK(sceneView.has_value());
        if (sceneView) {
            aero_engine::SceneDocument pakScene;
            CHECK(pakScene.ParseFromText(sceneView->asStringView(), &err));
            CHECK(pakScene.Entities().size() == 5u);
        }

        const auto prefabView = pak.ReadView("prefabs/CratePrefab.ascene");
        CHECK(prefabView.has_value());
        if (prefabView) {
            aero_engine::SceneDocument pakPrefab;
            CHECK(pakPrefab.ParseFromText(prefabView->asStringView(), &err));
            CHECK(pakPrefab.Entities().size() == 1u);
        }

        const auto matView = pak.ReadView("materials/HeroMetal.amat");
        CHECK(matView.has_value());
        if (matView) {
            aero_engine::MaterialAsset pakMat;
            CHECK(pakMat.ParseFromText(matView->asStringView(), &err));
            CHECK(pakMat.name == "HeroMetal");
        }

        const auto seqView = pak.ReadView("animations/HeroHover.aseq");
        CHECK(seqView.has_value());
        if (seqView) {
            aero_engine::SequencerClip pakSeq;
            CHECK(pakSeq.ParseFromText(seqView->asStringView(), &err));
            CHECK(pakSeq.Name() == "HeroHover");
        }

        CHECK(pak.ReadView("ui/DebugHud.xaml").has_value());
        CHECK(pak.ReadView("project.aeroproj").has_value());
        CHECK(pak.ReadView("cook_manifest.txt").has_value());

        // Verify zero-RTTI guarantees in generated main_ship.cpp and CMakeLists.ship.txt
        const std::string mainCpp = ReadFileText(report.generatedMainShipPath);
        CHECK(mainCpp.find("#if defined(_CPPRTTI) || defined(__GXX_RTTI)") != std::string::npos);
        CHECK(mainCpp.find("dynamic_cast") == std::string::npos);
        CHECK(mainCpp.find("typeid(") == std::string::npos);
        CHECK(mainCpp.find("EngineWorld") != std::string::npos);
        CHECK(mainCpp.find("LightRhiTarget") != std::string::npos);

        const std::string shipCmake = ReadFileText(report.generatedCmakePath);
        CHECK(shipCmake.find("/GR-") != std::string::npos);
        CHECK(shipCmake.find("-fno-rtti") != std::string::npos);
        CHECK(shipCmake.find(pc.expectedMacro) != std::string::npos);
        CHECK(shipCmake.find("AeroStudio::Engine") != std::string::npos);
        CHECK(shipCmake.find("RealScript::AotRuntime") != std::string::npos);
        CHECK(shipCmake.find("AeroStudio::EditorCore") == std::string::npos);

        if (pc.preset == aero_studio::AotExportPreset::ReleaseAot) {
            releaseOutDir = outDir;
        }
    }

    // 1c. Actually configure, compile (/GR-), link, and smoke-run the standalone ReleaseAot executable!
    aero_studio::ShipBuildOptions buildOpts{};
    buildOpts.aeroStudioSourceDir = rootDir;
    buildOpts.aeroStudioBuildDir = std::filesystem::path(AEROSTUDIO_BUILD_DIR);
    buildOpts.realScriptBuildDir = std::filesystem::path(REALSCRIPT_BUILD_DIR);
    buildOpts.realScriptGamePackBuildDir = std::filesystem::path(REALSCRIPT_GAMEPACK_BUILD_DIR);
    buildOpts.aeroGui2BuildDir = std::filesystem::path(AEROGUI2_BUILD_DIR);
    buildOpts.cmakeExecutable = std::filesystem::path(AEROSTUDIO_CMAKE_EXE);
    buildOpts.buildConfig = "Release";
    buildOpts.runSmokeAfterBuild = true;
    buildOpts.smokeFrames = 3;

    const auto buildReport = aero_studio::ProjectAotPackager::BuildShippableExecutable(releaseOutDir, buildOpts);
    if (!buildReport.configureSucceeded || !buildReport.buildSucceeded || !buildReport.smokeRunSucceeded) {
        std::fprintf(stderr, "[ShipBuild Diagnostic] error=%s\n%s\n[Smoke]\n%s\n",
            buildReport.error.c_str(), buildReport.buildLog.c_str(), buildReport.smokeOutput.c_str());
    }
    CHECK(buildReport.configureSucceeded);
    CHECK(buildReport.buildSucceeded);
    CHECK(std::filesystem::exists(buildReport.executablePath, ec));
    CHECK(buildReport.smokeRunSucceeded);
    CHECK(buildReport.exitCode == 0);
    CHECK(buildReport.smokeOutput.find("[AeroShip] Booted PlaygroundShip") != std::string::npos);
    CHECK(buildReport.smokeOutput.find("rhi=Software") != std::string::npos);
    CHECK(buildReport.smokeOutput.find("frames=3") != std::string::npos);

    std::printf("%s", buildReport.smokeOutput.c_str());
    std::filesystem::remove_all(tmpRoot, ec);
}

// ============================================================================
// 2. EditorPluginRegistry on Sample Project's Real Plugin Script
// ============================================================================
void TestSampleProjectPluginDiscoveryAndBudgetSandbox() {
    const auto pluginPath = std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "examples" / "3d_physics_playground" / "scripts" / "z_StudioSamplePlugin.rs";
    const std::string pluginCode = ReadFileText(pluginPath);
    CHECK(!pluginCode.empty());

    aero_studio::EditorPluginRegistry registry(50000u);
    std::vector<std::string> diags;
    CHECK(registry.CompileAndLoadPlugins({{"scripts/z_StudioSamplePlugin.rs", pluginCode}}, &diags));
    if (!diags.empty()) {
        for (const auto& d : diags) {
            std::fprintf(stderr, "[Plugin Diag] %s\n", d.c_str());
        }
    }

    const auto* menu = registry.FindMenuItem("Tools/Spawn Ring");
    CHECK(menu != nullptr);
    if (menu) {
        CHECK(menu->shortcut == "Ctrl+Shift+R");
        CHECK(menu->priority == 10);
    }

    const auto* customEd = registry.FindCustomEditorForTarget("Playground::CrateMover");
    CHECK(customEd != nullptr);

    const auto menuRes = registry.ExecuteMenuItem("Tools/Spawn Ring");
    CHECK(menuRes.succeeded && !menuRes.budgetExceeded);
    CHECK(menuRes.returnValueText == "8");

    const auto inspRes = registry.InvokeCustomEditorHook("Playground::CrateMover");
    CHECK(inspRes.succeeded && !inspRes.budgetExceeded);
    CHECK(inspRes.returnValueText == "CrateMoverInspectorOK");

    // Verify strict instruction budget traps cleanly if exceeded
    const auto tightBudgetRes = registry.ExecuteMenuItem("Tools/Spawn Ring", 4u);
    CHECK(!tightBudgetRes.succeeded);
    CHECK(tightBudgetRes.budgetExceeded);
}

// ============================================================================
// 3. Production CLI Modes End-to-End (--export-aot, --export-mod, --dap-port, --lsp-stdio)
// ============================================================================
void TestProductionCliModesEndToEnd() {
    std::error_code ec;
    const auto cliExe = std::filesystem::path(AEROSTUDIO_CLI_EXE);
    const auto proj3D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    const auto tmpCli = std::filesystem::temp_directory_path(ec) / "aerostudio_phase9_cli_e2e";
    std::filesystem::remove_all(tmpCli, ec);
    std::filesystem::create_directories(tmpCli, ec);

    CHECK(std::filesystem::exists(cliExe, ec));
    if (!std::filesystem::exists(cliExe, ec)) return;

    // 3a. --export-aot <outDir> --preset release --project examples/3d_physics_playground
    {
        const auto outAot = tmpCli / "cli_aot_out";
        std::string outLog;
        int rc = -1;
        CHECK(RunSubprocessWithOptionalStdin(
            {cliExe.string(), "--export-aot", outAot.string(), "--preset", "release", "--project", proj3D.string()},
            {},
            outLog,
            rc));
        CHECK(rc == 0);
        CHECK(outLog.find("Export AOT OK") != std::string::npos);

        aero_studio::AeroPakReader pak;
        CHECK(pak.OpenFile(outAot / "cooked_assets" / "game.aeropak"));
        CHECK(pak.VerifyIntegrity());
        CHECK(pak.ReadView("scenes/Playground3D.ascene").has_value());
        CHECK(pak.ReadView("materials/HeroMetal.amat").has_value());
        CHECK(pak.ReadView("animations/HeroHover.aseq").has_value());
    }

    // 3b. --export-mod <outDir> --mod-id workshop.playground_sample
    {
        const auto outMod = tmpCli / "cli_mod_out";
        std::string outLog;
        int rc = -1;
        CHECK(RunSubprocessWithOptionalStdin(
            {cliExe.string(), "--export-mod", outMod.string(), "--mod-id", "workshop.playground_sample", "--project", proj3D.string()},
            {},
            outLog,
            rc));
        CHECK(rc == 0);
        CHECK(outLog.find("Export Mod OK") != std::string::npos);

        const std::string manifestTxt = ReadFileText(outMod / "mod.json");
        realscript::plugin::ModManifest parsedMod{};
        std::string parseErr;
        CHECK(realscript::plugin::parseModManifestJson(manifestTxt, parsedMod, parseErr));
        CHECK(parsedMod.id == "workshop.playground_sample");
    }

    // 3c. --headless-smoke --dap-port 0
    {
        std::string outLog;
        int rc = -1;
        CHECK(RunSubprocessWithOptionalStdin(
            {cliExe.string(), "--headless-smoke", "--dap-port", "0", "--project", proj3D.string()},
            {},
            outLog,
            rc));
        CHECK(rc == 0);
        CHECK(outLog.find("DAP server listening on 127.0.0.1:") != std::string::npos);
        CHECK(outLog.find("Headless smoke OK") != std::string::npos);
    }

    // 3d. --lsp-stdio JSON-RPC handshake (initialize -> shutdown -> exit)
    {
        const std::string lspInput =
            FrameLspMessage(R"JSON({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}})JSON") +
            FrameLspMessage(R"JSON({"jsonrpc":"2.0","id":2,"method":"shutdown","params":null})JSON") +
            FrameLspMessage(R"JSON({"jsonrpc":"2.0","method":"exit","params":null})JSON");
        std::string outLog;
        int rc = -1;
        CHECK(RunSubprocessWithOptionalStdin(
            {cliExe.string(), "--lsp-stdio"},
            lspInput,
            outLog,
            rc));
        CHECK(rc == 0);
        CHECK(outLog.find("Content-Length:") != std::string::npos);
        CHECK(outLog.find("\"capabilities\"") != std::string::npos);
    }

    std::filesystem::remove_all(tmpCli, ec);
}

} // namespace

int main() {
    TestMultiPresetCookAeroPakAndStandaloneZeroRttiBuild();
    TestSampleProjectPluginDiscoveryAndBudgetSandbox();
    TestProductionCliModesEndToEnd();

    if (gFailures != 0) {
        std::fprintf(stderr, "phase9_shippable_build_and_plugins_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("phase9_shippable_build_and_plugins_tests PASSED (Real /GR- Ship Build, Sample Plugins & CLI Verified!)\n");
    return 0;
}
