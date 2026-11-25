#include "aero_engine/anim/Sequencer.hpp"
#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_engine/world/SceneDocument.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/debug/ScriptDebuggerSession.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/plugins/EditorPluginRegistry.hpp"
#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"
#include "realscript/game/GameScriptCompiler.h"
#include "realscript/tooling/Json.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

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

// ============================================================================
// 1. Rich Undo Commands & SelectionSet
// ============================================================================
void TestRichUndoCommandsAndSelectionSet() {
    // SelectionSet deterministic iteration, toggle, primary, range
    aero_studio::SelectionSet sel;
    CHECK(sel.Empty() && sel.Primary() == 0);
    sel.SelectSingle(10);
    CHECK(sel.Count() == 1u && sel.Primary() == 10 && sel.Contains(10));
    sel.Add(30);
    sel.Add(20);
    CHECK(sel.Count() == 3u && sel.Primary() == 20);
    const std::vector<std::uint64_t> expectedOrder{10, 30, 20};
    CHECK(sel.Ids() == expectedOrder);
    const std::vector<std::uint64_t> expectedSorted{10, 20, 30};
    CHECK(sel.SortedIds() == expectedSorted);

    CHECK(!sel.Toggle(20)); // removed -> primary falls back to 30
    CHECK(!sel.Contains(20) && sel.Primary() == 30);
    CHECK(sel.Toggle(40));  // added -> primary becomes 40
    CHECK(sel.Contains(40) && sel.Primary() == 40);

    const std::vector<std::uint64_t> visible{1, 2, 3, 4, 5, 6};
    sel.SelectRange(5, 2, visible, /*additive=*/false);
    CHECK(sel.Count() == 4u && sel.Primary() == 2);
    CHECK(sel.Contains(2) && sel.Contains(3) && sel.Contains(4) && sel.Contains(5));
    sel.Clear();
    CHECK(sel.Empty() && sel.Primary() == 0);

    // Rich Undo Commands on SceneDocument
    aero_engine::SceneDocument doc;
    aero_studio::EditorTransactionBus bus(std::chrono::milliseconds(1000));

    const std::uint64_t rootAId = doc.CreateEntity("RootA").id;
    const std::uint64_t rootBId = doc.CreateEntity("RootB").id;
    const std::uint64_t childId = doc.CreateEntity("Child", rootAId).id;

    // ReparentEntityCommand + cycle rejection
    CHECK(bus.Commit(std::make_unique<aero_studio::ReparentEntityCommand>(doc, childId, rootBId)));
    CHECK(doc.FindEntity(childId)->parentId == rootBId);
    CHECK(!bus.Commit(std::make_unique<aero_studio::ReparentEntityCommand>(doc, rootBId, childId))); // cycle rejected!
    CHECK(bus.Undo());
    CHECK(doc.FindEntity(childId)->parentId == rootAId);
    CHECK(bus.Redo());
    CHECK(doc.FindEntity(childId)->parentId == rootBId);

    // AttachScriptCommand & DetachScriptCommand
    aero_engine::ScriptComponentData sc{};
    sc.canonicalTypeName = "Game::HeroController";
    sc.properties["JumpForce"] = aero_engine::ScenePropertyValue(14.5);
    CHECK(bus.Commit(std::make_unique<aero_studio::AttachScriptCommand>(doc, childId, sc)));
    CHECK(doc.FindEntity(childId)->scripts.size() == 1u);
    CHECK(!bus.Commit(std::make_unique<aero_studio::AttachScriptCommand>(doc, childId, "Game::HeroController"))); // duplicate rejected
    CHECK(bus.Commit(std::make_unique<aero_studio::DetachScriptCommand>(doc, childId, "Game::HeroController")));
    CHECK(doc.FindEntity(childId)->scripts.empty());
    CHECK(bus.Undo()); // restores detached script with properties intact!
    CHECK(doc.FindEntity(childId)->scripts.size() == 1u);
    CHECK(std::fabs(std::get<double>(doc.FindEntity(childId)->scripts[0].properties.at("JumpForce").data) - 14.5) < 1e-4);
    CHECK(bus.Undo()); // undoes attach!
    CHECK(doc.FindEntity(childId)->scripts.empty());

    // ToggleBuiltInComponentCommand (add & remove with full snapshot undo!)
    bus.BreakCoalesceChain();
    auto addMeshCmd = std::make_unique<aero_studio::ToggleBuiltInComponentCommand>(
        doc, rootAId, aero_studio::BuiltInComponentKind::Mesh3D, /*addComponent=*/true);
    aero_engine::MeshRenderer3D customMesh{};
    customMesh.metallic = 0.77f;
    customMesh.roughness = 0.22f;
    addMeshCmd->SetInitialMesh3D(customMesh);
    CHECK(bus.Commit(std::move(addMeshCmd)));
    CHECK(doc.FindEntity(rootAId)->mesh3D.has_value());
    CHECK(std::fabs(doc.FindEntity(rootAId)->mesh3D->metallic - 0.77f) < 1e-4f);

    CHECK(bus.Commit(std::make_unique<aero_studio::ToggleBuiltInComponentCommand>(
        doc, rootAId, aero_studio::BuiltInComponentKind::Mesh3D, /*addComponent=*/false)));
    CHECK(!doc.FindEntity(rootAId)->mesh3D.has_value());
    CHECK(bus.Undo()); // restores exact metallic/roughness snapshot!
    CHECK(doc.FindEntity(rootAId)->mesh3D.has_value());
    CHECK(std::fabs(doc.FindEntity(rootAId)->mesh3D->metallic - 0.77f) < 1e-4f);
    CHECK(std::fabs(doc.FindEntity(rootAId)->mesh3D->roughness - 0.22f) < 1e-4f);

    // Also add Tilemap2D + Collider2D + Camera + DirLight3D + Sprite2D + Collider3D
    CHECK(bus.Commit(std::make_unique<aero_studio::ToggleBuiltInComponentCommand>(
        doc, rootAId, aero_studio::BuiltInComponentKind::Tilemap2D, true)));
    CHECK(bus.Commit(std::make_unique<aero_studio::ToggleBuiltInComponentCommand>(
        doc, rootAId, aero_studio::BuiltInComponentKind::Camera, true)));
    CHECK(bus.Commit(std::make_unique<aero_studio::ToggleBuiltInComponentCommand>(
        doc, rootAId, aero_studio::BuiltInComponentKind::Sprite2D, true)));
    CHECK(bus.Commit(std::make_unique<aero_studio::ToggleBuiltInComponentCommand>(
        doc, rootAId, aero_studio::BuiltInComponentKind::DirLight3D, true)));
    CHECK(bus.Commit(std::make_unique<aero_studio::ToggleBuiltInComponentCommand>(
        doc, rootAId, aero_studio::BuiltInComponentKind::Collider2D, true)));
    CHECK(bus.Commit(std::make_unique<aero_studio::ToggleBuiltInComponentCommand>(
        doc, rootAId, aero_studio::BuiltInComponentKind::Collider3D, true)));
    CHECK(doc.FindEntity(rootAId)->tilemap2D.has_value() && doc.FindEntity(rootAId)->collider3D.has_value());

    // TilemapPaintCommand with coalesced brush stroke
    bus.BreakCoalesceChain();
    const std::size_t undoBeforePaint = bus.UndoCount();
    CHECK(bus.Commit(aero_studio::TilemapPaintCommand::FromTargetCells(
        doc, rootAId, {{0, 0, 0, 3}, {1, 0, 0, 3}}, "tile_stroke_1")));
    CHECK(bus.Commit(aero_studio::TilemapPaintCommand::FromTargetCells(
        doc, rootAId, {{1, 0, 0, 7}, {2, 1, 0, 5}}, "tile_stroke_1")));
    CHECK(bus.UndoCount() == undoBeforePaint + 1u); // coalesced into 1 stroke!
    const auto& tm = *doc.FindEntity(rootAId)->tilemap2D;
    CHECK(tm.cells[0] == 3 && tm.cells[1] == 7 && tm.cells[static_cast<std::size_t>(tm.width + 2)] == 5);
    CHECK(bus.Undo()); // reverts ENTIRE coalesced stroke back to 0!
    CHECK(tm.cells[0] == 0 && tm.cells[1] == 0 && tm.cells[static_cast<std::size_t>(tm.width + 2)] == 0);
    CHECK(bus.Redo());
    CHECK(tm.cells[0] == 3 && tm.cells[1] == 7 && tm.cells[static_cast<std::size_t>(tm.width + 2)] == 5);

    // MultiEntityPropertyCommand with coalescing across 3 entities
    doc.FindEntity(rootAId)->localTransform.position.y = 1.0f;
    doc.FindEntity(rootBId)->localTransform.position.y = 2.0f;
    doc.FindEntity(childId)->localTransform.position.y = 3.0f;
    bus.BreakCoalesceChain();
    const std::size_t undoBeforeMulti = bus.UndoCount();
    const std::vector<std::uint64_t> multiIds{rootAId, rootBId, childId};
    CHECK(bus.Commit(std::make_unique<aero_studio::MultiEntityPropertyCommand>(
        doc, multiIds, "Transform/Position.Y", aero_engine::ScenePropertyValue(10.0), "multi_y")));
    CHECK(bus.Commit(std::make_unique<aero_studio::MultiEntityPropertyCommand>(
        doc, multiIds, "Transform/Position.Y", aero_engine::ScenePropertyValue(25.0), "multi_y")));
    CHECK(bus.UndoCount() == undoBeforeMulti + 1u);
    CHECK(std::fabs(doc.FindEntity(rootAId)->localTransform.position.y - 25.0f) < 1e-4f);
    CHECK(std::fabs(doc.FindEntity(rootBId)->localTransform.position.y - 25.0f) < 1e-4f);
    CHECK(std::fabs(doc.FindEntity(childId)->localTransform.position.y - 25.0f) < 1e-4f);
    CHECK(bus.Undo()); // restores distinct original Y values 1, 2, 3!
    CHECK(std::fabs(doc.FindEntity(rootAId)->localTransform.position.y - 1.0f) < 1e-4f);
    CHECK(std::fabs(doc.FindEntity(rootBId)->localTransform.position.y - 2.0f) < 1e-4f);
    CHECK(std::fabs(doc.FindEntity(childId)->localTransform.position.y - 3.0f) < 1e-4f);
}

// ============================================================================
// 2. AssetDatabase 2.0: CRUD, .amat/.aseq, Reference Viewer & 64x64 Thumbnails
// ============================================================================
void TestAssetDatabase20CrudRefViewerAndThumbnails() {
    std::error_code ec;
    const auto root = std::filesystem::temp_directory_path(ec) / "aerostudio_p6_assetdb_test";
    std::filesystem::remove_all(root, ec);

    aero_studio::AssetDatabase db;
    CHECK(db.OpenProjectRoot(root));

    realscript::text::AssetGuid folderGuid{}, sceneGuid{}, scriptGuid{}, graphGuid{}, seqGuid{}, matGuid{}, xamlGuid{};
    std::string err;

    CHECK(db.CreateNewAsset(aero_studio::AssetKind::Folder, "art/materials", "", &folderGuid, &err));
    CHECK(std::filesystem::is_directory(root / "art" / "materials", ec));

    CHECK(db.CreateNewAsset(aero_studio::AssetKind::Scene, "scenes/Level01", "3d", &sceneGuid, &err));
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::RealScript, "scripts/HeroLogic", "component", &scriptGuid, &err));
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::StateGraph, "shaders/NeonHull", "shader", &graphGuid, &err));
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::Sequencer, "anims/IntroCutscene", "loop", &seqGuid, &err));
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::Material, "art/materials/NeonMat", "", &matGuid, &err));
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::Xaml, "ui/MainMenu", "", &xamlGuid, &err));

    // Reject duplicate create cleanly
    CHECK(!db.CreateNewAsset(aero_studio::AssetKind::Material, "art/materials/NeonMat.amat", "", nullptr, &err));

    const auto* matRec = db.FindByGuid(matGuid);
    const auto* seqRec = db.FindByGuid(seqGuid);
    CHECK(matRec != nullptr && matRec->kind == aero_studio::AssetKind::Material);
    CHECK(seqRec != nullptr && seqRec->kind == aero_studio::AssetKind::Sequencer);

    // Verify starter .aseq parses via SequencerClip & .ascene parses via SceneDocument
    aero_engine::SequencerClip parsedSeq;
    CHECK(parsedSeq.ParseFromText(ReadFileText(seqRec->absolutePath)));
    CHECK(parsedSeq.Guid() == seqGuid && parsedSeq.Looping());

    const auto* loadedScene = db.GetOrLoadSceneAsset(sceneGuid);
    CHECK(loadedScene != nullptr && loadedScene->Entities().size() == 3u);

    // Wire dependency graph: Level01.ascene -> NeonMat.amat -> NeonHull.agraph
    {
        std::ofstream matOut(matRec->absolutePath, std::ios::binary | std::ios::app);
        matOut << "shader_guid=" << graphGuid.toString() << "\n";
    }
    {
        const auto* sceneRec = db.FindByGuid(sceneGuid);
        CHECK(sceneRec != nullptr);
        std::ofstream sceneOut(sceneRec->absolutePath, std::ios::binary | std::ios::app);
        sceneOut << "# material_ref guid=" << matGuid.toString() << "\n";
    }
    db.ScanWorkspace(nullptr);

    const auto refReport = db.GetAssetReferenceReport(matGuid);
    CHECK(refReport.targetGuid == matGuid);
    CHECK(refReport.targetKind == aero_studio::AssetKind::Material);
    CHECK(refReport.outgoingDeps.size() == 1u);
    CHECK(refReport.outgoingDeps[0].guid == graphGuid);
    CHECK(refReport.outgoingDeps[0].kind == aero_studio::AssetKind::StateGraph);
    CHECK(refReport.incomingReferencers.size() == 1u);
    CHECK(refReport.incomingReferencers[0].guid == sceneGuid);
    CHECK(refReport.incomingReferencers[0].kind == aero_studio::AssetKind::Scene);

    // Bake 64x64 RGBA thumbnails into .aerocache/thumbs/<guid>.rgba and reload via LoadThumbnailRgba!
    std::filesystem::path matThumbPath, scriptThumbPath;
    CHECK(db.BakeAssetThumbnailToCache(matGuid, &matThumbPath));
    CHECK(db.BakeAssetThumbnailToCache(scriptGuid, &scriptThumbPath));
    CHECK(matThumbPath.generic_string().find(".aerocache/thumbs/") != std::string::npos);
    CHECK(matThumbPath.extension() == ".rgba");

    std::uint32_t w = 0, h = 0;
    std::vector<std::uint8_t> matPixels, scriptPixels;
    CHECK(db.LoadThumbnailRgba(matGuid, w, h, matPixels));
    CHECK(w == 64u && h == 64u && matPixels.size() == 64u * 64u * 4u);
    CHECK(db.LoadThumbnailRgba(scriptGuid, w, h, scriptPixels));
    CHECK(w == 64u && h == 64u && scriptPixels != matPixels);

    std::filesystem::remove_all(root, ec);
}

// ============================================================================
// 3. ScriptDebuggerSession: Breakpoints, Watch Eval, Stepping, DAP & LSP
// ============================================================================
void TestScriptDebuggerSessionBreakpointsEvalDapAndLsp() {
    const std::string src =
        "module DebugDemo;\n"               // line 1
        "public class Calc {\n"             // line 2
        "    public static int Double(int v) {\n" // line 3
        "        int doubled = v * 2;\n"    // line 4
        "        return doubled;\n"         // line 5
        "    }\n"                           // line 6
        "    public static int Compute(int seed) {\n" // line 7
        "        int sum = 0;\n"            // line 8
        "        for (int i = 1; i <= 4; i = i + 1) {\n" // line 9
        "            int step = Double(seed + i);\n"     // line 10
        "            sum = sum + step;\n"   // line 11
        "        }\n"                       // line 12
        "        return sum;\n"             // line 13
        "    }\n"                           // line 14
        "}\n";                              // line 15

    realscript::game::GameApi api;
    aero_engine::RegisterEngineScriptBindings(api);
    realscript::game::GameScriptCompiler compiler(api);
    const auto compiled = compiler.compile({{"DebugDemo.rs", src}});
    CHECK(compiled.succeeded());

    realscript::game::ScriptRuntime rt(compiled.program);
    aero_studio::ScriptDebuggerSession dbg;

    // Toggle & conditional breakpoints
    CHECK(dbg.ToggleBreakpoint("DebugDemo.rs", 11));
    CHECK(dbg.BreakpointsForFile("DebugDemo.rs").size() == 1u);
    CHECK(!dbg.ToggleBreakpoint("DebugDemo.rs", 11)); // toggle off
    CHECK(dbg.BreakpointsForFile("DebugDemo.rs").empty());

    // Set conditional breakpoint on line 11 when i == 3
    dbg.SetConditionalBreakpoint("DebugDemo.rs", 11, "i == 3");
    dbg.AttachToScriptRuntime(rt);
    const auto bps = dbg.BreakpointsForFile("DebugDemo.rs");
    CHECK(bps.size() == 1u && bps[0].verified);

    int stopHits = 0;
    std::string evaluatedExpr;
    std::set<std::string> hitLoopIndices;
    std::size_t capturedLine = 0;
    bool sawSumLocal = false;

    dbg.SetStopDecisionCallback([&](const aero_studio::DebugStopSnapshot& snap, aero_studio::ScriptDebuggerSession& session) {
        ++stopHits;
        if (!snap.callStack.empty()) {
            capturedLine = snap.callStack.front().line1Based;
            for (const auto& loc : snap.callStack.front().locals) {
                if (loc.name == "sum") sawSumLocal = true;
            }
            if (const auto iv = session.EvaluateWatch("i", snap.callStack.front().frameId)) {
                hitLoopIndices.insert(*iv);
            }
            if (const auto watch = session.EvaluateWatch("i * 10 + step", snap.callStack.front().frameId)) {
                evaluatedExpr = *watch;
            }
        }
        return realscript::debug::ResumeMode::Continue;
    });

    const auto calcType = rt.findType("DebugDemo::Calc");
    CHECK(calcType.has_value());
    const auto computeFn = rt.findMethod(*calcType, "Compute", 1u);
    CHECK(computeFn.has_value());
    const auto res = rt.invokeStatic(*computeFn, {realscript::runtime::Value{std::int64_t{2}}});
    CHECK(res.succeeded);
    // Conditional breakpoint i == 3 fires ONLY when i == 3; seed=2, i=3 -> Double(5)=10 -> i*10+step = 40!
    CHECK(stopHits >= 1);
    CHECK(hitLoopIndices.size() == 1u && *hitLoopIndices.begin() == "3");
    CHECK(capturedLine == 11u);
    CHECK(sawSumLocal);
    CHECK(evaluatedExpr == "40");

    // Blocking pause + StepOver + Continue on background worker thread
    dbg.SetStopDecisionCallback(nullptr);
    dbg.ClearAllBreakpoints();
    CHECK(dbg.ToggleBreakpoint("DebugDemo.rs", 4)); // inside Double() -> 2 frames on stack!
    dbg.SetBlockOnStop(true);

    std::size_t pausedStackDepth = 0;
    std::string watchedV;
    std::thread worker([&]() {
        (void)rt.invokeStatic(*computeFn, {realscript::runtime::Value{std::int64_t{1}}});
    });

    CHECK(dbg.WaitForPaused(std::chrono::milliseconds(3000)));
    CHECK(dbg.IsPaused());
    const auto stack = dbg.CallStack();
    pausedStackDepth = stack.size();
    if (!stack.empty()) {
        if (const auto v = dbg.EvaluateWatch("v", stack.front().frameId)) {
            watchedV = *v;
        }
    }
    dbg.StepOver();
    CHECK(dbg.WaitForPaused(std::chrono::milliseconds(3000)));
    dbg.ClearAllBreakpoints();
    dbg.Continue();
    worker.join();
    CHECK(pausedStackDepth >= 2u);
    CHECK(watchedV == "2");

    // External IDE Bridge: EmbeddedDapServer start/stop
    std::string dapErr;
    CHECK(dbg.StartDapServer(0, "127.0.0.1", &dapErr));
    CHECK(dbg.IsDapServerRunning());
    CHECK(dbg.DapBoundPort() > 0u);
    dbg.StopDapServer();
    CHECK(!dbg.IsDapServerRunning());

    // In-process LSP JSON-RPC Bridge
    std::vector<std::string> notifs;
    const std::string initResp = dbg.HandleLspJsonRpc(
        R"JSON({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}})JSON",
        &notifs);
    CHECK(initResp.find("\"capabilities\"") != std::string::npos);

    (void)dbg.HandleLspJsonRpc(
        R"JSON({"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///BrokenLsp.rs","languageId":"realscript","version":1,"text":"module M;\npublic class C { public void F() { MissingSymbol(); } }\n"}}})JSON",
        &notifs);
    bool sawPublishDiags = false;
    for (const auto& n : notifs) {
        std::string parseErr;
        if (const auto j = realscript::tooling::Json::parse(n, parseErr); j && j->isObject()) {
            const auto* m = j->find("method");
            const auto* p = j->find("params");
            const auto* d = p ? p->find("diagnostics") : nullptr;
            if (m && m->isString() && m->stringValue() == "textDocument/publishDiagnostics" &&
                d && d->isArray() && !d->arrayValue().empty()) {
                sawPublishDiags = true;
            }
        }
    }
    CHECK(sawPublishDiags);

    const std::string symResp = dbg.HandleLspJsonRpc(
        R"JSON({"jsonrpc":"2.0","id":2,"method":"textDocument/documentSymbol","params":{"textDocument":{"uri":"file:///BrokenLsp.rs"}}})JSON",
        &notifs);
    CHECK(symResp.find("\"result\"") != std::string::npos);
}

// ============================================================================
// 4. ProjectManager: .aeroproj Settings, ProjectHub Templates & Git/OFPA Status
// ============================================================================
void TestProjectHubSettingsAndGitStatusScanner() {
    std::error_code ec;
    const auto baseTmp = std::filesystem::temp_directory_path(ec) / "aerostudio_p9_projmgr_test";
    std::filesystem::remove_all(baseTmp, ec);
    std::filesystem::create_directories(baseTmp / "hub", ec);

    // .aeroproj ProjectSettings roundtrip
    aero_studio::ProjectSettings cfg{};
    cfg.projectName = "StarRunner";
    cfg.startupScenePath = "scenes/Orbit.ascene";
    cfg.useTextOfpaShards = true;
    cfg.defaultRenderMode = "3D";
    cfg.targetWidth = 1920u;
    cfg.targetHeight = 1080u;
    cfg.inputActions.push_back({"Fire", {"Space", "J"}, {"Left"}, "", 1.0f});
    cfg.inputActions.push_back({"Steer", {"A", "D"}, {}, "Horizontal", 1.0f});
    cfg.physicsLayers.layerNames[1] = "Ship";
    cfg.physicsLayers.layerNames[2] = "Asteroid";
    cfg.physicsLayers.SetLayersCollide(1, 2, false);
    CHECK(!cfg.physicsLayers.LayersCollide(1, 2));
    CHECK(!cfg.physicsLayers.LayersCollide(2, 1)); // symmetric!

    const auto projFile = baseTmp / "StarRunner.aeroproj";
    CHECK(cfg.SaveToFile(projFile));

    aero_studio::ProjectSettings loaded{};
    CHECK(loaded.LoadFromFile(projFile));
    CHECK(loaded.projectName == "StarRunner");
    CHECK(loaded.startupScenePath == "scenes/Orbit.ascene");
    CHECK(loaded.useTextOfpaShards);
    CHECK(loaded.targetWidth == 1920u && loaded.targetHeight == 1080u);
    CHECK(loaded.inputActions.size() == 2u && loaded.inputActions[0].actionName == "Fire");
    CHECK(loaded.physicsLayers.layerNames[1] == "Ship");
    CHECK(!loaded.physicsLayers.LayersCollide(1, 2));
    CHECK(loaded.physicsLayers.LayersCollide(0, 1));

    // ProjectHubService: generate all 4 project templates & compile generated scripts!
    aero_studio::ProjectHubService hub(baseTmp / "hub");
    struct TplCase {
        const char* name;
        aero_studio::TemplateKind kind;
        const char* expectedScript;
    };
    const TplCase cases[] = {
        {"BlankDemo", aero_studio::TemplateKind::Blank, "scripts/Bootstrap.rs"},
        {"JumpDemo", aero_studio::TemplateKind::Platformer2D, "scripts/PlatformerController.rs"},
        {"ArenaDemo", aero_studio::TemplateKind::Action3D, "scripts/ActionHero3D.rs"},
        {"ToolUiDemo", aero_studio::TemplateKind::UiApp, "scripts/UiAppController.rs"},
    };

    realscript::game::GameApi api;
    aero_engine::RegisterEngineScriptBindings(api);
    realscript::game::GameScriptCompiler compiler(api);

    for (const auto& tc : cases) {
        const auto dest = baseTmp / tc.name;
        std::filesystem::path createdProj;
        std::string err;
        CHECK(hub.CreateProjectFromTemplate(dest, tc.name, tc.kind, &createdProj, &err));
        CHECK(std::filesystem::exists(createdProj, ec));
        CHECK(std::filesystem::exists(dest / "ui" / "MainHud.xaml", ec));
        CHECK(std::filesystem::exists(dest / "graphs" / "MainState.agraph", ec));

        aero_engine::SceneDocument tplScene;
        CHECK(tplScene.LoadFromFile(dest / "scenes" / "Main.ascene"));
        CHECK(!tplScene.Entities().empty());

        const std::string rsText = ReadFileText(dest / tc.expectedScript);
        CHECK(!rsText.empty());
        const auto compRes = compiler.compile({{tc.expectedScript, rsText}});
        CHECK(compRes.succeeded());
    }

    // Recent projects persistence roundtrip
    CHECK(hub.RecentProjects().size() == 4u);
    aero_studio::ProjectHubService reloadedHub(baseTmp / "hub");
    CHECK(reloadedHub.RecentProjects().size() == 4u);

    // GitStatusScanner: porcelain parser + pure-filesystem fallback + async scan
    const std::string samplePorcelain =
        " M scenes/Main.ascene\n"
        "A  scripts/NewHero.rs\n"
        "?? ui/Draft.xaml\n"
        "UU scenes/entities/42.aent\n"
        "R  old/Foo.rs -> scripts/Foo.rs\n";
    const auto parsed = aero_studio::GitStatusScanner::ParsePorcelainOutput(samplePorcelain);
    CHECK(parsed.at("scenes/Main.ascene") == aero_studio::VcsFileStatus::Modified);
    CHECK(parsed.at("scripts/NewHero.rs") == aero_studio::VcsFileStatus::Added);
    CHECK(parsed.at("ui/Draft.xaml") == aero_studio::VcsFileStatus::Untracked);
    CHECK(parsed.at("scenes/entities/42.aent") == aero_studio::VcsFileStatus::Conflict);
    CHECK(parsed.at("scripts/Foo.rs") == aero_studio::VcsFileStatus::Modified);

    // Non-git pure-filesystem fallback
    const auto nonGitDir = baseTmp / "non_git_proj";
    std::filesystem::create_directories(nonGitDir, ec);
    {
        std::ofstream f(nonGitDir / "existing.rs", std::ios::binary);
        f << "// v1\n";
    }
    auto baseline = aero_studio::GitStatusScanner::CaptureFilesystemTimestamps(nonGitDir);
    baseline["existing.rs"] -= 5000000; // simulate older baseline mtime deterministically
    {
        std::ofstream f(nonGitDir / "brand_new.ascene", std::ios::binary);
        f << "@aero-scene\n";
    }
    aero_studio::GitStatusScanner scanner;
    auto asyncFuture = scanner.ScanDirectoryAsync(nonGitDir, baseline);
    const auto fallbackReport = asyncFuture.get();
    CHECK(!fallbackReport.isGitRepo);
    CHECK(fallbackReport.StatusFor("existing.rs") == aero_studio::VcsFileStatus::Modified);
    CHECK(fallbackReport.StatusFor("brand_new.ascene") == aero_studio::VcsFileStatus::Untracked);

    std::filesystem::remove_all(baseTmp, ec);
}

// ============================================================================
// 5. FrameProfiler Telemetry Aggregates & RSBS Time-Travel Snapshot Diff
// ============================================================================
void TestProfilerAggregatesAndRsbsSnapshotDiff() {
    aero_studio::FrameProfilerAndRewind profiler(64u);
    for (std::uint64_t f = 1; f <= 20; ++f) {
        const bool isSpike = (f == 10 || f == 19);
        profiler.RecordFrameProfile({
            f,
            isSpike ? 12.0 : 1.5,
            isSpike ? 6.0 : 2.0,
            isSpike ? 2.0 : 0.5,
            32768u,
            16384u,
            3u,
            isSpike ? 80u : 20u,
            isSpike ? 4000u : 1000u,
        });
    }

    const auto history5 = profiler.GetFrameTimeHistory(5u);
    CHECK(history5.size() == 5u && history5.front().frameNumber == 16u && history5.back().frameNumber == 20u);

    const auto stats = profiler.ComputeStatsSummary();
    CHECK(stats.sampleCount == 20u);
    CHECK(stats.spikeCountOver16_6Ms == 2u);
    CHECK(std::fabs(stats.maxTotalCpuMs - 20.0) < 1e-6);
    CHECK(stats.p95TotalCpuMs >= 19.9);
    CHECK(stats.maxDrawCalls == 80u && stats.maxTriangles == 4000u);

    // Live EngineWorld + RSBS Snapshot Diff Engine
    aero_engine::SceneDocument doc;
    auto& runner = doc.CreateEntity("DiffRunner");
    aero_engine::ScriptComponentData sc{};
    sc.canonicalTypeName = "Chrono::DiffScript";
    runner.scripts.push_back(sc);

    realscript::game::GameApi api;
    aero_engine::RegisterEngineScriptBindings(api);
    realscript::game::GameScriptCompiler compiler(api);
    const auto compiled = compiler.compile({{"DiffScript.rs", R"RS(
module Chrono;
import Aero.Engine;
public class DiffScript {
    public int StepCounter = 0;
    public void OnUpdate(double dt) {
        this.StepCounter = this.StepCounter + 1;
        TranslateEntity(1, 2.0, 0.5, 0.0);
    }
}
)RS"}});
    CHECK(compiled.succeeded());

    aero_engine::EngineWorld world;
    CHECK(world.InitializeFromProgram(compiled.program, doc, realscript::game::SceneExecutionMode::Play));

    for (std::uint64_t tick = 1; tick <= 5; ++tick) {
        world.StepPlayFrame(1.0 / 60.0);
        CHECK(profiler.CaptureWorldSnapshot(world, tick, static_cast<double>(tick) / 60.0));
    }

    // Diff snapshot index 1 (tick 2: X=4.0, Y=1.0, StepCounter=2) vs index 4 (tick 5: X=10.0, Y=2.5, StepCounter=5)
    std::string diffErr;
    const auto diff = profiler.DiffSnapshots(1u, 4u, world, &diffErr);
    CHECK(diff.succeeded && diffErr.empty());
    CHECK(diff.tickA == 2u && diff.tickB == 5u);
    CHECK(diff.entityDiffs.size() == 1u);
    CHECK(diff.entityDiffs[0].entityName == "DiffRunner");

    bool sawPosX = false;
    bool sawPosY = false;
    bool sawStepCounter = false;
    for (const auto& fd : diff.entityDiffs[0].changedFields) {
        if (fd.path == "Transform/Position.X" && fd.beforeVal == "4.0000" && fd.afterVal == "10.0000") sawPosX = true;
        if (fd.path == "Transform/Position.Y" && fd.beforeVal == "1.0000" && fd.afterVal == "2.5000") sawPosY = true;
        if (fd.path == "Chrono::DiffScript/StepCounter" && fd.beforeVal == "2" && fd.afterVal == "5") sawStepCounter = true;
    }
    CHECK(sawPosX && sawPosY && sawStepCounter);

    // Self-diff produces zero entity diffs
    const auto zeroDiff = profiler.DiffSnapshots(2u, 2u, world);
    CHECK(zeroDiff.succeeded && zeroDiff.entityDiffs.empty());
}

// ============================================================================
// 6. AeroPakArchive/Reader & Truly Buildable /GR- Shippable AOT Packager
// ============================================================================
void TestAeroPakAndShippableZeroRttiAotPackager() {
    std::error_code ec;
    const auto tmp = std::filesystem::temp_directory_path(ec) / "aerostudio_p9_aotpak_test";
    std::filesystem::remove_all(tmp, ec);

    // 6a. Direct AeroPakArchive <-> AeroPakReader zero-copy roundtrip + tamper detection
    aero_studio::AeroPakArchive pak;
    const auto g1 = realscript::text::AssetGuid::fromAssetPath("scenes/Main.ascene");
    const auto g2 = realscript::text::AssetGuid::fromAssetPath("bin/payload.bin");
    pak.AddTextEntry("scenes/Main.ascene", g1, "@aero-scene name=\"PakDemo\"\n");
    pak.AddEntry("bin/payload.bin", g2, {0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02});
    const auto pakPath = tmp / "test.aeropak";
    CHECK(pak.WriteToFile(pakPath));

    aero_studio::AeroPakReader reader;
    CHECK(reader.OpenFile(pakPath));
    CHECK(reader.EntryCount() == 2u);
    CHECK(reader.VerifyIntegrity());
    const auto view1 = reader.ReadView("scenes/Main.ascene");
    const auto view2 = reader.ReadViewByGuid(g2);
    CHECK(view1.has_value() && view1->asStringView().find("PakDemo") != std::string_view::npos);
    CHECK(view2.has_value() && view2->size == 6u && view2->data[0] == 0xDE && view2->data[3] == 0xEF);

    // Tamper detection (flip a byte inside entry payload, not alignment padding)
    auto tamperedBytes = pak.SerializeToBytes();
    const auto* binMeta = reader.FindMeta("bin/payload.bin");
    CHECK(binMeta != nullptr && binMeta->dataOffset < tamperedBytes.size());
    if (binMeta && binMeta->dataOffset < tamperedBytes.size()) {
        tamperedBytes[static_cast<std::size_t>(binMeta->dataOffset)] ^= 0xFFu;
    }
    aero_studio::AeroPakReader tamperedReader;
    CHECK(tamperedReader.OpenBuffer(tamperedBytes));
    CHECK(!tamperedReader.VerifyIntegrity());

    // 6b. Full ProjectAotPackager cook -> game.aeropak + buildable /GR- main_ship.cpp + CMakeLists.ship.txt
    const auto projDir = tmp / "proj";
    const auto outDir = tmp / "ship_out";
    aero_studio::AssetDatabase db;
    CHECK(db.OpenProjectRoot(projDir));

    realscript::text::AssetGuid entryGuid{}, deadGuid{}, scriptGuid{}, shaderGuid{};
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::Scene, "scenes/Entry.ascene", "3d", &entryGuid));
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::Scene, "scenes/Unused.ascene", "2d", &deadGuid));
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::RealScript, "scripts/ShipEntry.rs", "component", &scriptGuid));
    CHECK(db.CreateNewAsset(aero_studio::AssetKind::StateGraph, "shaders/Hull.agraph", "shader", &shaderGuid));

    aero_studio::ProjectAotPackager packager(db);
    const auto report = packager.CookAndExportNativeAot(
        entryGuid, outDir, "MyShipGame", aero_studio::AotExportPreset::ReleaseAot);

    CHECK(report.succeeded);
    CHECK(report.preset == aero_studio::AotExportPreset::ReleaseAot);
    CHECK(report.prunedDeadAssetCount >= 1u);
    CHECK(report.cookedShadersCount == 1u);
    CHECK(std::filesystem::exists(report.generatedPakPath, ec));
    CHECK(std::filesystem::exists(outDir / "cooked_assets" / "cook_manifest.txt", ec));
    CHECK(std::filesystem::exists(outDir / "aot" / "realscript_aot_generated.h", ec));
    CHECK(std::filesystem::exists(report.generatedMainShipPath, ec));
    CHECK(std::filesystem::exists(report.generatedCmakePath, ec));

    // Verify cooked game.aeropak contents!
    aero_studio::AeroPakReader gamePak;
    CHECK(gamePak.OpenFile(report.generatedPakPath));
    CHECK(gamePak.VerifyIntegrity());
    CHECK(gamePak.ReadView("scenes/Entry.ascene").has_value());
    CHECK(gamePak.ReadView("shaders/Hull.agraph.frag.glsl").has_value());
    CHECK(gamePak.ReadView("cook_manifest.txt").has_value());
    CHECK(!gamePak.ReadView("scenes/Unused.ascene").has_value()); // pruned!

    // Verify main_ship.cpp & CMakeLists.ship.txt enforce /GR- zero-RTTI & link only Engine + AotRuntime
    const std::string mainCpp = ReadFileText(report.generatedMainShipPath);
    CHECK(mainCpp.find("#if defined(_CPPRTTI) || defined(__GXX_RTTI)") != std::string::npos);
    CHECK(mainCpp.find("aero_aot_ship::MyShipGameProgram()") != std::string::npos);
    CHECK(mainCpp.find("game.aeropak") != std::string::npos);

    const std::string shipCmake = ReadFileText(report.generatedCmakePath);
    CHECK(shipCmake.find("AeroStudio::Engine") != std::string::npos);
    CHECK(shipCmake.find("RealScript::AotRuntime") != std::string::npos);
    CHECK(shipCmake.find("/GR-") != std::string::npos);
    CHECK(shipCmake.find("-fno-rtti") != std::string::npos);
    CHECK(shipCmake.find("AeroStudio::EditorCore") == std::string::npos);

    std::filesystem::remove_all(tmp, ec);
}

// ============================================================================
// 7. EditorPluginRegistry: [CustomEditor], [MenuItem], [EditorPane] Sandbox
// ============================================================================
void TestEditorPluginRegistrySandboxedExecution() {
    const std::string pluginSrc = R"RS(
module StudioPlugins;
import Aero.Editor;

[CustomEditor(target = "Game::Hero", xaml = "ui/HeroInspector.xaml")]
public class HeroCustomInspector {
    public string OnInspectorGui() {
        Log("Rendered custom Hero inspector");
        return "HeroInspectorOK";
    }
}

[EditorPane(id = "scene_metrics", title = "Scene Metrics", zone = "Right", xaml = "ui/Metrics.xaml")]
public class SceneMetricsPane {
    public int OnPaneOpen() {
        Log("Metrics pane opened");
        return 7;
    }
}

public class GridToolsPlugin {
    [MenuItem(path = "Tools/Snap All To Grid", shortcut = "Ctrl+G", priority = 10)]
    public static int SnapAllToGrid() {
        Log("Snapped selection to grid");
        return 42;
    }

    [MenuItem(path = "Tools/Runaway Plugin Loop", priority = 99)]
    public static void RunawayLoop() {
        int counter = 0;
        while (true) {
            counter = counter + 1;
        }
    }
}
)RS";

    aero_studio::EditorPluginRegistry registry(50000u);
    std::vector<std::string> diags;
    CHECK(registry.CompileAndLoadPlugins({{"StudioPlugins.rs", pluginSrc}}, &diags));

    CHECK(registry.CustomEditors().size() == 1u);
    CHECK(registry.MenuItems().size() == 2u);
    CHECK(registry.EditorPanes().size() == 1u);

    const auto* ce = registry.FindCustomEditorForTarget("Game::Hero");
    CHECK(ce != nullptr && ce->xamlPath == "ui/HeroInspector.xaml");

    const auto* pane = registry.FindEditorPane("scene_metrics");
    CHECK(pane != nullptr && pane->title == "Scene Metrics" && pane->defaultZone == "Right");

    // Execute [MenuItem] cleanly
    const auto menuRes = registry.ExecuteMenuItem("Tools/Snap All To Grid");
    CHECK(menuRes.succeeded && !menuRes.budgetExceeded);
    CHECK(menuRes.returnValueText == "42");
    CHECK(menuRes.logs.size() == 1u && menuRes.logs[0] == "Snapped selection to grid");

    // Execute [CustomEditor] hook cleanly
    const auto inspRes = registry.InvokeCustomEditorHook("Game::Hero");
    CHECK(inspRes.succeeded && inspRes.returnValueText == "HeroInspectorOK");

    // Execute [EditorPane] hook cleanly
    const auto paneRes = registry.InvokeEditorPaneHook("scene_metrics");
    CHECK(paneRes.succeeded && paneRes.returnValueText == "7");

    // Execute runaway infinite loop inside strict instructionBudget -> MUST halt immediately!
    const auto trapRes = registry.ExecuteMenuItem("Tools/Runaway Plugin Loop", 4000u);
    CHECK(!trapRes.succeeded);
    CHECK(trapRes.budgetExceeded);
    CHECK(!trapRes.error.empty());
}

} // namespace

int main() {
    TestRichUndoCommandsAndSelectionSet();
    TestAssetDatabase20CrudRefViewerAndThumbnails();
    TestScriptDebuggerSessionBreakpointsEvalDapAndLsp();
    TestProjectHubSettingsAndGitStatusScanner();
    TestProfilerAggregatesAndRsbsSnapshotDiff();
    TestAeroPakAndShippableZeroRttiAotPackager();
    TestEditorPluginRegistrySandboxedExecution();

    if (gFailures != 0) {
        std::fprintf(stderr, "phase6_to_phase9_services_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("phase6_to_phase9_services_tests PASSED (All Phase 6-9 Editor Services Verified!)\n");
    return 0;
}
