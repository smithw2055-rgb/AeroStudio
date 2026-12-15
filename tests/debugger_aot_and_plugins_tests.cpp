#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/debug/ScriptDebuggerSession.hpp"
#include "aero_studio/plugins/EditorPluginRegistry.hpp"
#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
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
        if (f == 10u) {
            s.frameRemainderMs = 16.0;
            s.remoteHierarchyPolled = true;
            s.remoteHierarchyMs = 9.0;
            s.remoteHierarchyRpcMs = 5.0;
            s.remoteHierarchyParseMs = 2.0;
            s.remoteHierarchyApplyMs = 1.0;
            s.remoteInspectorPolled = true;
            s.remoteInspectorMs = 3.0;
        }
        s.rhiDrawCalls = 42u;
        prof.RecordFrameProfile(s);
    }
    const auto summary = prof.ComputeStatsSummary();
    CHECK_TRUE(summary.sampleCount == 10u && summary.avgUiRenderMs == 2.5);
    CHECK_TRUE(summary.maxTotalCpuMs == 20.0 && summary.spikeCountOver16_6Ms == 1u);
    CHECK_TRUE(summary.maxFrameRemainderMs == 16.0 && prof.LatestProfile().TotalCpuMs() == 20.0);
    CHECK_TRUE(summary.remoteHierarchyPollCount == 1u && summary.maxRemoteHierarchyMs == 9.0);
    CHECK_TRUE(summary.maxRemoteHierarchyRpcMs == 5.0 && summary.maxRemoteHierarchyParseMs == 2.0 &&
        summary.maxRemoteHierarchyApplyMs == 1.0);
    CHECK_TRUE(summary.remoteInspectorPollCount == 1u && summary.maxRemoteInspectorMs == 3.0);
    CHECK_TRUE(prof.FormatSummaryReport().find("Tail 16.00") != std::string::npos);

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

#ifdef _WIN32
int TestBc1Publish() {
    using namespace aero_studio;
    const auto project = MakeTempDir("bc1_project");
    const auto out = MakeTempDir("bc1_export");
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session",
                          project, std::filesystem::copy_options::recursive);
    const std::string key = "textures/terrain/Atlas.png";
    const auto scene = project / "scenes/Atlas.ascene";
    std::ofstream(scene) << "prop.TilemapGrid.TilesetPath=\"" << key << "\"\n";
    std::filesystem::create_directories((project / key).parent_path());
    const auto dds = project / "textures/terrain/Atlas.dds";
    const auto write = [](const std::filesystem::path& dst, const std::vector<unsigned char>& bytes) {
        std::ofstream f(dst, std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        f.close();
        return f.good();
    };
    // Opaque black 4x4 RGBA PNG; no image dependency in this test.
    const std::vector<unsigned char> png{
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,4,0,0,0,4,8,6,0,0,0,169,241,158,
        126,0,0,0,17,73,68,65,84,120,156,99,96,96,96,248,143,134,73,21,0,0,6,90,15,241,44,
        192,164,73,0,0,0,0,73,69,78,68,174,66,96,130};
    CHECK_TRUE(write(project / key, png));
    std::vector<unsigned char> blocks(136u, 0);
    const auto le = [&](size_t index, unsigned value) {
        for (unsigned i = 0; i < 4; ++i) blocks[index+i] = static_cast<unsigned char>(value >> (8*i));
    };
    le(0,0x20534444u); le(4,124); le(8,0x81007u); le(12,4); le(16,4); le(20,8);
    le(28,1); le(76,32); le(80,4); le(84,0x31545844u); le(108,0x1000u);

    AssetDatabase db;
    CHECK_TRUE(db.OpenProjectRoot(project));
    const auto* level = db.FindByRelativePath("scenes/Level1.ascene");
    const auto* atlas = db.FindByRelativePath(key);
    CHECK_TRUE(level && atlas);
    ProjectAotPackager pack(db);
    auto cook = [&](std::string_view target) {
        return pack.CookAndExportNativeAot(level->guid, out / "aot", "Bc1Check", AotExportPreset::ReleaseAot, target);
    };
    auto rejected = [&](std::string_view reason) {
        auto report = cook(key);
        return !report.succeeded && !report.diagnostics.empty() &&
            report.diagnostics.front().find(reason) != std::string::npos &&
            !std::filesystem::exists(out / "aot/cooked_assets/game.aeropak");
    };
    CHECK_TRUE(rejected("missing or redirected"));
    CHECK_TRUE(write(dds, {1,2,3}) && rejected("DDS length"));
    auto invalid = blocks; invalid[84] = 0;
    CHECK_TRUE(write(dds, invalid) && rejected("opaque DXT1"));
    invalid = blocks; invalid[132] = 3; // transparent index
    CHECK_TRUE(write(dds, invalid) && rejected("opaque DXT1"));
    invalid = blocks; invalid[16] = 8; invalid[20] = 16; invalid.resize(144);
    CHECK_TRUE(write(dds, invalid) && rejected("dimensions"));
    invalid = blocks; invalid[128] = 255; // same dimensions, stale pixels
    CHECK_TRUE(write(dds, invalid) && rejected("decoded pixels"));
    CHECK_TRUE(write(dds, blocks));
    std::ofstream(scene, std::ios::app) << "prop.Sprite2D.TexturePath=\"" << key << "\"\n";
    CHECK_TRUE(rejected("shared reference"));
    std::ofstream(scene) << "prop.TilemapGrid.TilesetPath=\"" << key << "\"\n";
    CHECK_TRUE(!cook("textures/terrain/missing.png").succeeded);
    const auto matches = [&](const auto& file, const auto& bytes) {
        AeroPakReader reader;
        if (!reader.OpenFile(file) || !reader.VerifyIntegrity() || reader.FindMeta("textures/terrain/Atlas.dds")) return false;
        const auto view = reader.ReadViewByGuid(atlas->guid);
        const auto byKey = reader.ReadView(key);
        return view && byKey && view->data == byKey->data && view->size == bytes.size() &&
               std::equal(bytes.begin(), bytes.end(), view->data);
    };
    const auto bc = cook(key);
    CHECK_TRUE(bc.succeeded && matches(bc.generatedPakPath, blocks));
    CHECK_TRUE(std::filesystem::file_size(out / "aot/cooked_assets" / key) == blocks.size());
    CHECK_TRUE(write(dds, {1,2,3})); // default publish must never probe the sidecar
    const auto portable = cook({});
    CHECK_TRUE(portable.succeeded && matches(portable.generatedPakPath, png));
    CHECK_TRUE(std::filesystem::file_size(out / "aot/cooked_assets" / key) == png.size());
    PrebuiltPlayerExportOptions opts{};
    opts.prebuiltPlayerExe = std::filesystem::path(AEROENGINE_BUILD_DIR) / "Release/aero_player.exe";
    if (std::filesystem::exists(opts.prebuiltPlayerExe)) {
        opts.d3d11Bc1Terrain = key;
        opts.runSmokeAfterExport = false; // archive contract; separate real-scene smoke below
        CHECK_TRUE(!pack.ExportPrebuiltPlayerBundle(level->guid, out / "player", opts).succeeded);
        CHECK_TRUE(write(dds, blocks));
        const auto player = pack.ExportPrebuiltPlayerBundle(level->guid, out / "player", opts);
        CHECK_TRUE(player.succeeded && matches(player.pakPath, blocks));
        CHECK_TRUE(!std::filesystem::exists(out / "player/cooked_assets" / key));
    }
    return 0;
}
#endif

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
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding";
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

    // 3. M1 Dual-Mode Shippable Game Exporter on tests/fixtures/tilemap_session (Player2D : Behavior)
    {
        const std::filesystem::path platSrc =
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session";
        const std::filesystem::path platCopy = MakeTempDir("plat2d_ship_copy");
        std::filesystem::copy(
            platSrc,
            platCopy,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            copyEc);
        CHECK_TRUE(!copyEc);

        // Engine dispatches these optional events by name. The authoring SDK must
        // let a derived script implement them without a nonexistent virtual override.
        {
            std::ofstream script(platCopy / "scripts/AnimEventParityProbe.rs");
            script << "module Probe;\nimport Aero.Behavior;\npublic class EventProbe : Behavior {\n"
                      "public void OnAnimEvent(string name, int value, string arg) {}\n"
                      "public void OnHitboxHit(long other, string box) {}\n"
                      "public void OnHurtboxHit(long other, string box) {}\n"
                      "public void OnAnimTriggerEnter(long other, string name) {}\n"
                      "public void OnAnimTriggerExit(long other, string name) {}\n}\n";
            CHECK_TRUE(script.good());
        }

        AssetDatabase platDb;
        CHECK_TRUE(platDb.OpenProjectRoot(platCopy));
        realscript::text::AssetGuid secondary{};
        CHECK_TRUE(platDb.CreateNewAsset(AssetKind::Scene, "scenes/Secondary.ascene", {}, &secondary));
        const auto* levelRec = platDb.FindByRelativePath("scenes/Level1.ascene");
        CHECK_TRUE(levelRec != nullptr);

        ProjectAotPackager platPackager(platDb);

        // Invalid or unknown build entry GUID must fail closed for both publishers.
        {
            const auto badEntryAot = platPackager.CookAndExportNativeAot(
                realscript::text::AssetGuid{}, outDir / "bad-entry-aot", "BadEntryAot", AotExportPreset::ReleaseAot);
            CHECK_TRUE(!badEntryAot.succeeded && !badEntryAot.diagnostics.empty());
            CHECK_TRUE(badEntryAot.diagnostics.front().find("Build entry is missing") != std::string::npos);

            PrebuiltPlayerExportOptions badEntryOpts{};
            badEntryOpts.prebuiltPlayerExe = platCopy / "project.aeroproj";
            const auto badEntryPlayer = platPackager.ExportPrebuiltPlayerBundle(
                realscript::text::AssetGuid::fromAssetPath("scenes/DoesNotExist.ascene"),
                outDir / "bad-entry-player",
                badEntryOpts);
            CHECK_TRUE(!badEntryPlayer.succeeded && !badEntryPlayer.diagnostics.empty());
            CHECK_TRUE(badEntryPlayer.diagnostics.front().find("Build entry is missing") != std::string::npos);
        }

        // An explicit player is a pin, not a hint to fall back to a developer install.
        PrebuiltPlayerExportOptions badPlayer{};
        badPlayer.prebuiltPlayerExe = outDir / "absent-player.exe";
        const auto missingPlayer = platPackager.ExportPrebuiltPlayerBundle(
            levelRec->guid, outDir / "absent-player", badPlayer);
        CHECK_TRUE(!missingPlayer.succeeded && !missingPlayer.diagnostics.empty());
        CHECK_TRUE(missingPlayer.diagnostics.front().find("Explicit prebuilt player") != std::string::npos);

        // A startup HUD declared in the manifest must not silently disappear.
        // No working game executable is needed to test the failed cook.
        const auto manifest = platCopy / "project.aeroproj";
        ProjectSettings original{};
        CHECK_TRUE(original.LoadFromFile(manifest));
        // Runtime map selection is not a direct reference from the startup scene.
        auto includesSecondary = [&] {
            for (const auto& rec : platPackager.ComputeReachableAssets(levelRec->guid)) {
                if (rec.guid == secondary) return true;
            }
            return false;
        };
        CHECK_TRUE(includesSecondary());
        auto selection = original;
        selection.buildRoots = {"scenes/Level1.ascene"};
        CHECK_TRUE(selection.SaveToFile(manifest));
        CHECK_TRUE(!includesSecondary());
        selection.buildRoots = {"scenes/Secondary.ascene"};
        CHECK_TRUE(selection.SaveToFile(manifest));
        CHECK_TRUE(includesSecondary());
        CHECK_TRUE(!platDb.AnalyzeDeleteImpact(secondary).SafeToDelete());
        selection.buildRoots = {"scenes/MissingMap.ascene"};
        CHECK_TRUE(selection.SaveToFile(manifest));
        const auto missingMap = platPackager.CookAndExportNativeAot(
            levelRec->guid, outDir / "missing-map", "MissingMap", AotExportPreset::ReleaseAot);
        CHECK_TRUE(!missingMap.succeeded && !missingMap.diagnostics.empty());
        CHECK_TRUE(missingMap.diagnostics.front().find("scenes/MissingMap.ascene") != std::string::npos);
        CHECK_TRUE(!std::filesystem::exists(outDir / "missing-map/cooked_assets/game.aeropak"));

        auto broken = original;
        broken.startupXamlPath = "ui/missing-regression-hud.xaml";
        CHECK_TRUE(broken.SaveToFile(manifest));
        PrebuiltPlayerExportOptions cookOnly{};
        cookOnly.prebuiltPlayerExe = manifest; // valid file; failed cook never launches it
        cookOnly.runSmokeAfterExport = false;
        const auto missingHud = platPackager.ExportPrebuiltPlayerBundle(
            levelRec->guid, outDir / "missing-hud", cookOnly);
        CHECK_TRUE(!missingHud.succeeded && !missingHud.diagnostics.empty());
        CHECK_TRUE(missingHud.diagnostics.front().find("Configured startup HUD not found:") != std::string::npos);
        CHECK_TRUE(!std::filesystem::exists(outDir / "missing-hud/cooked_assets/game.aeropak"));

        // Startup HUD path traversal outside the project root must be rejected even if the target exists.
        {
            const auto outsideHud = platCopy.parent_path() / "outside_traversal_hud.xaml";
            {
                std::ofstream outHud(outsideHud);
                outHud << "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"><TextBlock Text=\"Out\"/></Window>\n";
                CHECK_TRUE(outHud.good());
            }
            auto traversal = original;
            traversal.startupXamlPath = "../outside_traversal_hud.xaml";
            CHECK_TRUE(traversal.SaveToFile(manifest));
            const auto travRes = platPackager.CookAndExportNativeAot(
                levelRec->guid, outDir / "traversal-hud", "TraversalHud", AotExportPreset::ReleaseAot);
            std::error_code rmEc;
            std::filesystem::remove(outsideHud, rmEc);
            CHECK_TRUE(!travRes.succeeded && !travRes.diagnostics.empty());
            CHECK_TRUE(travRes.diagnostics.front().find("Configured startup HUD not found:") != std::string::npos);
            CHECK_TRUE(!std::filesystem::exists(outDir / "traversal-hud/cooked_assets/game.aeropak"));
        }

        // Malformed manifest JSON must fail HUD/project cooking cleanly.
        {
            {
                std::ofstream badManifest(manifest, std::ios::binary | std::ios::trunc);
                badManifest << "{ broken json";
                CHECK_TRUE(badManifest.good());
            }
            const auto badJsonRes = platPackager.CookAndExportNativeAot(
                levelRec->guid, outDir / "bad-manifest", "BadManifest", AotExportPreset::ReleaseAot);
            CHECK_TRUE(!badJsonRes.succeeded && !badJsonRes.diagnostics.empty());
            CHECK_TRUE(badJsonRes.diagnostics.front().find("Cannot read project manifest:") != std::string::npos);
            CHECK_TRUE(!std::filesystem::exists(outDir / "bad-manifest/cooked_assets/game.aeropak"));
        }

        // Invalid startup HUD XAML must fail compilation without duplicating the first diagnostic.
        {
            const auto badHudPath = platCopy / "ui/broken_regression_hud.xaml";
            {
                std::ofstream badHud(badHudPath, std::ios::binary | std::ios::trunc);
                badHud << "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"><TextBlock></Window>\n";
                CHECK_TRUE(badHud.good());
            }
            auto badHudSettings = original;
            badHudSettings.startupXamlPath = "ui/broken_regression_hud.xaml";
            CHECK_TRUE(badHudSettings.SaveToFile(manifest));
            const auto badHudRes = platPackager.CookAndExportNativeAot(
                levelRec->guid, outDir / "broken-hud-xaml", "BrokenHud", AotExportPreset::ReleaseAot);
            std::error_code rmEc;
            std::filesystem::remove(badHudPath, rmEc);
            CHECK_TRUE(!badHudRes.succeeded && !badHudRes.diagnostics.empty());
            CHECK_TRUE(badHudRes.diagnostics.front().find("Could not compile startup HUD:") != std::string::npos);
            CHECK_TRUE(!std::filesystem::exists(outDir / "broken-hud-xaml/cooked_assets/game.aeropak"));
            if (badHudRes.diagnostics.size() >= 2u) {
                CHECK_TRUE(badHudRes.diagnostics.front().find(badHudRes.diagnostics[1]) == std::string::npos);
            }
        }
        CHECK_TRUE(original.SaveToFile(manifest));

        // Mode A: Instant Zero-Compiler Prebuilt Player Export (+ single-file trailer smoke run!)
        const std::filesystem::path prebuiltPlayerCandidate =
            std::filesystem::path(AEROENGINE_BUILD_DIR) / "Release" / "aero_player.exe";
        if (std::filesystem::exists(prebuiltPlayerCandidate)) {
            PrebuiltPlayerExportOptions modeAOpts{};
            modeAOpts.prebuiltPlayerExe = prebuiltPlayerCandidate;
            modeAOpts.executableName = "Platformer2D_Instant";
            modeAOpts.singleFileExecutable = true;
            CHECK_TRUE(modeAOpts.runSmokeAfterExport); // actual default publisher contract
#ifdef _WIN32
            modeAOpts.runWindowedSmoke = GetEnvironmentVariableW(L"AEROSTUDIO_TEST_WINDOWED_SMOKE", nullptr, 0) != 0;
#endif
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
        const auto modeBCookOut = platCopy / "deliveries" / "arbitrarily-named-release";
        const auto modeBCook = platPackager.CookAndExportNativeAot(
            levelRec->guid, modeBCookOut, "Platformer2DAot", AotExportPreset::ReleaseAot);
        if (!modeBCook.succeeded) {
            for (const auto& d : modeBCook.diagnostics) std::cerr << "Mode B Cook Diag: " << d << "\n";
        }
        CHECK_TRUE(modeBCook.succeeded);
        CHECK_TRUE(std::filesystem::is_regular_file(modeBCookOut / "cooked_assets/scenes/Secondary.ascene"));
        {
            // Reopening a project containing a previous native export must not
            // substitute staged loose copies for their original source GUIDs.
            AssetDatabase reopened;
            CHECK_TRUE(reopened.OpenProjectRoot(platCopy));
            const auto* authored = reopened.FindByGuid(levelRec->guid);
            CHECK_TRUE(authored && authored->relativePath == "scenes/Level1.ascene");
            CHECK_TRUE(!reopened.FindByRelativePath("deliveries/arbitrarily-named-release/cooked_assets/scenes/Level1.ascene"));
            ProjectAotPackager reopenedPackager(reopened);
            const auto after = reopenedPackager.ComputeReachableAssets(levelRec->guid);
            CHECK_TRUE(after.size() == modeBCook.reachableAssetCount);
            for (const auto& item : after) CHECK_TRUE(item.relativePath.find("deliveries/") != 0);
        }
        {
            std::ifstream mainShipIn(modeBCook.generatedMainShipPath, std::ios::binary);
            std::string mainShipSrc((std::istreambuf_iterator<char>(mainShipIn)), std::istreambuf_iterator<char>());
            CHECK_TRUE(mainShipSrc.find("AeroPlayerRun(") != std::string::npos);
            CHECK_TRUE(mainShipSrc.find("[AeroShip] Booted") == std::string::npos);
            CHECK_TRUE(std::filesystem::exists(modeBCookOut / "ship.verify"));
            ShipBuildOptions badSdk{};
            badSdk.aeroEngineBuildDir = outDir / "absent-engine-package";
            const auto bad = ProjectAotPackager::BuildShippableExecutable(modeBCookOut, badSdk);
            CHECK_TRUE(!bad.configureSucceeded && !bad.buildSucceeded && !bad.smokeRunSucceeded);
        }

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
            CHECK_TRUE(shipBuild.smokeOutput.find("entryScene=scenes/Level1.ascene,") != std::string::npos);
            // Identical executable, artifact, entities and frames: a different requested
            // logical scene must NOT pass even though the real process still exits zero.
            const auto path = modeBCookOut / "ship.verify";
            std::ifstream in(path);
            std::string oldEntry, count, digest;
            CHECK_TRUE(static_cast<bool>(std::getline(in, oldEntry) && std::getline(in, count) && std::getline(in, digest)));
            in.close();
            {
                std::ofstream mismatch(path, std::ios::trunc);
                mismatch << "scenes/NotRequested.ascene\n" << count << '\n' << digest << '\n';
                CHECK_TRUE(mismatch.good());
            }
            const auto wrong = ProjectAotPackager::BuildShippableExecutable(modeBCookOut, shipOpts);
            CHECK_TRUE(wrong.buildSucceeded && wrong.exitCode == 0 && !wrong.smokeRunSucceeded);
            CHECK_TRUE(wrong.smokeOutput.find("entryScene=scenes/Level1.ascene,") != std::string::npos);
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
#ifdef _WIN32
    if (int rc = TestBc1Publish(); rc != 0) return rc;
#endif
    if (int rc = TestDebuggerDapLspAndProfilerRewind(); rc != 0) return rc;
    if (int rc = TestAeroPakAotCookAndWorkshopMod(); rc != 0) return rc;
    if (int rc = TestSandboxedEditorPluginRegistry(); rc != 0) return rc;
    std::cout << "[PASS] debugger_aot_and_plugins_tests passed all checks.\n";
    return 0;
}
