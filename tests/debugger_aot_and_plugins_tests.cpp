#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/debug/ScriptDebuggerSession.hpp"
#include "aero_studio/plugins/EditorPluginRegistry.hpp"
#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define CHECK_TRUE(cond)                                                                      \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
            return 1;                                                                         \
        }                                                                                     \
    } while (0)

namespace {

std::uint64_t CurrentProcessIdForTests() {
#ifdef _WIN32
    return static_cast<std::uint64_t>(GetCurrentProcessId());
#else
    return static_cast<std::uint64_t>(getpid());
#endif
}

struct TempRootCleanup {
    std::filesystem::path root;
    ~TempRootCleanup() {
        if (!root.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(root, ec);
        }
    }
};

std::filesystem::path MakeTempDir(const char* sub) {
    static TempRootCleanup cleanup{
        std::filesystem::temp_directory_path() /
        ("aerostudio_dbg_aot_" + std::to_string(CurrentProcessIdForTests()))};
    static std::atomic<std::uint64_t> seq{0};
    auto p = cleanup.root / (std::to_string(++seq) + "_" + sub);
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p;
}

int TestDebuggerDapLspAndProfilerRewind() {
    using namespace aero_studio;
    using namespace aero_studio::bridge;

    // 1. ScriptDebuggerSession (breakpoints, program-bound TCP DAP server, in-process LSP JSON-RPC)
    realscript::game::GameApi dbgApi;
    realscript::game::GameScriptCompiler dbgComp(dbgApi);
    const auto dbgCompileRes = dbgComp.compile({{"scripts/HudViewModel.rs",
        "module Sample;\npublic class Probe {\n    public int Step(int x) {\n        return x + 1;\n    }\n}\n"}});
    CHECK_TRUE(dbgCompileRes.succeeded());

    ScriptDebuggerSession dbg;
    dbg.BindProgram(dbgCompileRes.program.program(), dbgApi.heap());
    CHECK_TRUE(dbg.ToggleBreakpoint("scripts/HudViewModel.rs", 4u));
    CHECK_TRUE(dbg.BreakpointsForFile("scripts/HudViewModel.rs").size() == 1u);

    std::string dapErr;
    CHECK_TRUE(dbg.StartDapServer(0, "127.0.0.1", &dapErr));
    CHECK_TRUE(dbg.IsDapServerRunning() && dbg.DapBoundPort() > 0u);
    dbg.StopDapServer();
    CHECK_TRUE(!dbg.IsDapServerRunning());

    const std::string lspResp = dbg.HandleLspJsonRpc(
        R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"capabilities":{}}})");
    CHECK_TRUE(lspResp.find("capabilities") != std::string::npos);

    // 2. FrameProfilerAndRewind (aggregates + SchemaDocumentModel time-travel diff & rewind)
    FrameProfilerAndRewind prof(120u);
    for (std::uint64_t f = 1u; f <= 10u; ++f) {
        FrameProfileSample s{};
        s.frameNumber = f;
        s.cpuSimMs = 1.5;
        s.cpuUiRenderMs = 2.5;
        s.rhiDrawCalls = 42u;
        prof.RecordFrameProfile(s);
    }
    const auto summary = prof.ComputeStatsSummary();
    CHECK_TRUE(summary.sampleCount == 10u && summary.avgUiRenderMs > 2.0);

    EditorTransactionBus bus;
    ComponentSchemaRegistry reg;
    SchemaDocumentModel doc(bus, reg);
    const std::uint64_t nid = doc.CreateNode("HeroCard", 0u);
    CHECK_TRUE(doc.ApplyPropertyMutation(nid, "Transform", "Position", "0,0,0"));
    CHECK_TRUE(prof.CaptureDocumentSnapshot(doc, 1u, 0.016));

    CHECK_TRUE(doc.ApplyPropertyMutation(nid, "Transform", "Position", "10,20,30"));
    CHECK_TRUE(prof.CaptureDocumentSnapshot(doc, 2u, 0.032));

    const auto diff = prof.DiffSnapshots(0u, 1u);
    CHECK_TRUE(diff.succeeded && !diff.entityDiffs.empty());

    CHECK_TRUE(prof.RewindDocumentToSnapshotIndex(0u, doc));
    CHECK_TRUE(doc.GetPropertyValue(nid, "Transform", "Position") == "0,0,0");
    return 0;
}

int TestAeroPakAotCookAndWorkshopMod() {
    using namespace aero_studio;

    // 1. AeroPakArchive & AeroPakReader integrity + tamper detection
    const auto outDir = MakeTempDir("pak_and_aot");
    const auto pakFile = outDir / "bundle.aeropak";
    const auto g1 = realscript::text::AssetGuid::fromAssetPath("ui/HudWorkbench.xaml");

    AeroPakArchive writer;
    writer.AddTextEntry("ui/HudWorkbench.xaml", g1, "<Grid/>");
    CHECK_TRUE(writer.WriteToFile(pakFile));

    AeroPakReader reader;
    CHECK_TRUE(reader.OpenFile(pakFile));
    CHECK_TRUE(reader.VerifyIntegrity());
    const auto span = reader.ReadView("ui/HudWorkbench.xaml");
    CHECK_TRUE(span.has_value() && span->asStringView() == "<Grid/>");
    reader.Close();

    // 2. ProjectAotPackager CookAndExportNativeAot + Workshop Mod Export
    const std::filesystem::path srcProjRoot =
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench";
    const std::filesystem::path projRoot = MakeTempDir("hud_proj_copy");
    std::error_code copyEc;
    std::filesystem::copy(
        srcProjRoot,
        projRoot,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        copyEc);
    CHECK_TRUE(!copyEc);
    AssetDatabase db;
    CHECK_TRUE(db.OpenProjectRoot(projRoot));
    const auto* xamlRec = db.FindByRelativePath("ui/HudWorkbench.xaml");
    CHECK_TRUE(xamlRec != nullptr);

    ProjectAotPackager packager(db);
    const auto cookOut = outDir / "aot_export";
    const auto report = packager.CookAndExportNativeAot(
        xamlRec->guid, cookOut, "HudWorkbenchApp", AotExportPreset::ReleaseAot);
    if (!report.succeeded) {
        for (const auto& d : report.diagnostics) std::cerr << "AOT Diag: " << d << "\n";
    }
    CHECK_TRUE(report.succeeded);
    CHECK_TRUE(std::filesystem::exists(report.generatedPakPath));
    CHECK_TRUE(std::filesystem::exists(report.generatedCmakePath));

    WorkshopModExportSpec modSpec{};
    modSpec.modId = "workshop.hud_theme_mod";
    modSpec.entryModule = "Mod.HudTheme";
    const auto modReport = packager.ExportWorkshopModBundle(
        modSpec,
        {{"ModMain.rs", "module Mod.HudTheme;\npublic class Entry { public int Version() { return 1; } }\n"}},
        outDir / "mod_export");
    CHECK_TRUE(modReport.succeeded && std::filesystem::exists(modReport.manifestJsonPath));

    // 3. M1 Dual-Mode Shippable Game Exporter on examples/2d_platformer (Player2D : Behavior)
    {
        const std::filesystem::path platSrc =
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/2d_platformer";
        const std::filesystem::path platCopy = MakeTempDir("plat2d_ship_copy");
        std::filesystem::copy(
            platSrc,
            platCopy,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            copyEc);
        CHECK_TRUE(!copyEc);

        AssetDatabase platDb;
        CHECK_TRUE(platDb.OpenProjectRoot(platCopy));
        const auto* levelRec = platDb.FindByRelativePath("scenes/Level1.ascene");
        CHECK_TRUE(levelRec != nullptr);

        ProjectAotPackager platPackager(platDb);

        // Mode A: Instant Zero-Compiler Prebuilt Player Export (+ single-file trailer smoke run!)
        const std::filesystem::path prebuiltPlayerCandidate =
            std::filesystem::path(AEROENGINE_BUILD_DIR) / "Release" / "aero_player.exe";
        if (std::filesystem::exists(prebuiltPlayerCandidate)) {
            PrebuiltPlayerExportOptions modeAOpts{};
            modeAOpts.prebuiltPlayerExe = prebuiltPlayerCandidate;
            modeAOpts.executableName = "Platformer2D_Instant";
            modeAOpts.singleFileExecutable = true;
            modeAOpts.runSmokeAfterExport = true;
            modeAOpts.smokeFrames = 3;
            const auto modeAReport = platPackager.ExportPrebuiltPlayerBundle(
                levelRec->guid, outDir / "mode_a_export", modeAOpts);
            if (!modeAReport.succeeded) {
                for (const auto& d : modeAReport.diagnostics) std::cerr << "Mode A Diag: " << d << "\n";
            }
            CHECK_TRUE(modeAReport.succeeded);
            CHECK_TRUE(modeAReport.smokeRunSucceeded);
            CHECK_TRUE(modeAReport.smokeOutput.find("[AeroShip] Booted") != std::string::npos);
            CHECK_TRUE(modeAReport.smokeOutput.find("mode=PrebuiltPlayer") != std::string::npos);
        }

        // Mode B: Native C++17 /GR- AOT Export + CMake Build + Smoke Run via AeroEngine::PlayerMain
        const auto modeBCookOut = outDir / "mode_b_aot";
        const auto modeBCook = platPackager.CookAndExportNativeAot(
            levelRec->guid, modeBCookOut, "Platformer2DAot", AotExportPreset::ReleaseAot);
        if (!modeBCook.succeeded) {
            for (const auto& d : modeBCook.diagnostics) std::cerr << "Mode B Cook Diag: " << d << "\n";
        }
        CHECK_TRUE(modeBCook.succeeded);

        if (std::filesystem::exists(std::filesystem::path(AEROENGINE_BUILD_DIR) / "AeroEngineConfig.cmake")) {
            ShipBuildOptions shipOpts{};
            shipOpts.aeroEngineBuildDir = AEROENGINE_BUILD_DIR;
            shipOpts.runSmokeAfterBuild = true;
            shipOpts.smokeFrames = 3;
            const auto shipBuild = ProjectAotPackager::BuildShippableExecutable(modeBCookOut, shipOpts);
            if (!shipBuild.smokeRunSucceeded) {
                std::cerr << "Mode B Build Error: " << shipBuild.error << "\n" << shipBuild.buildLog << "\n" << shipBuild.smokeOutput << "\n";
            }
            CHECK_TRUE(shipBuild.configureSucceeded);
            CHECK_TRUE(shipBuild.buildSucceeded);
            CHECK_TRUE(shipBuild.smokeRunSucceeded);
            CHECK_TRUE(shipBuild.smokeOutput.find("[AeroShip] Booted") != std::string::npos);
            CHECK_TRUE(shipBuild.smokeOutput.find("mode=NativeAOT") != std::string::npos);
        }
    }
    return 0;
}

int TestSandboxedEditorPluginRegistry() {
    using namespace aero_studio;

    EditorPluginRegistry plugins(50000u);

    // Path sandbox blocks traversal outside allowed root
    const auto rootDir = MakeTempDir("plugin_sandbox");
    std::filesystem::path resolved;
    std::string sbErr;
    CHECK_TRUE(!EditorPluginRegistry::ResolveSandboxedPath(rootDir, "../../Windows/System32/cmd.exe", resolved, sbErr));
    CHECK_TRUE(EditorPluginRegistry::ResolveSandboxedPath(rootDir, "ui/Card.xaml", resolved, sbErr));

    // Load MenuItem + SceneGizmo + Infinite-loop budget trap plugin package
    PluginManifest manifest{};
    manifest.id = "studio.test_plugin";
    manifest.name = "Decoupled Test Plugin";
    manifest.enabled = true;
    manifest.permissions = {"ui.menu", "viewport.gizmo"};
    manifest.instructionBudget = 50000u;
    manifest.rootDir = rootDir;

    std::vector<realscript::compiler::SourceFile> pluginSrcs{{
        "SampleEditorTool.rs",
        "module Studio.TestPlugin;\n"
        "import Aero.Editor;\n"
        "[SceneGizmo(target = \"*\")]\n"
        "public class SampleTool {\n"
        "    [MenuItem(\"Tools/Decoupled Smoke Action\")]\n"
        "    public void RunAction() {\n"
        "        Log(\"Plugin menu action executed\");\n"
        "    }\n"
        "    [MenuItem(\"Tools/Infinite Loop Trap\")]\n"
        "    public void RunInfinite() {\n"
        "        int i = 0;\n"
        "        while (true) { i = i + 1; }\n"
        "    }\n"
        "    public void OnSceneGui() {\n"
        "        Gizmos.DrawWireSphere(0.0, 1.0, 0.0, 2.5, 0.2, 0.8, 1.0, 1.0);\n"
        "    }\n"
        "}\n"}};

    std::vector<std::string> diags;
    if (!plugins.LoadPluginPackage(manifest, pluginSrcs, &diags)) {
        for (const auto& d : diags) std::cerr << "Plugin Diag: " << d << "\n";
    }
    CHECK_TRUE(plugins.FindMenuItem("Tools/Decoupled Smoke Action") != nullptr);

    const auto okRes = plugins.ExecuteMenuItem("Tools/Decoupled Smoke Action");
    CHECK_TRUE(okRes.succeeded);

    StudioGizmoDrawList gizmos{};
    CHECK_TRUE(plugins.InvokeSceneGizmos(gizmos, 1u, {}) >= 1u);
    CHECK_TRUE(!gizmos.Empty());

    const auto trapRes = plugins.ExecuteMenuItem("Tools/Infinite Loop Trap", 2000u);
    CHECK_TRUE(!trapRes.succeeded && trapRes.budgetExceeded);
    return 0;
}

} // namespace

int main() {
    if (int rc = TestDebuggerDapLspAndProfilerRewind(); rc != 0) return rc;
    if (int rc = TestAeroPakAotCookAndWorkshopMod(); rc != 0) return rc;
    if (int rc = TestSandboxedEditorPluginRegistry(); rc != 0) return rc;
    std::cout << "[PASS] debugger_aot_and_plugins_tests passed all checks.\n";
    return 0;
}
