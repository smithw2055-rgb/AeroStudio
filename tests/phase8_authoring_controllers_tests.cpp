#include "aero_studio/editors/SequencerEditorController.hpp"
#include "aero_studio/editors/TilemapAndSpriteTool.hpp"
#include "aero_studio/editors/VisualGraphEditorController.hpp"
#include "aero_studio/editors/XamlDesignerController.hpp"

#include "aero/app/AeroAppHost.hpp"
#include "aero/compiler/AeroCompilerV3.hpp"
#include "aero_engine/rhi/LightRhi.hpp"
#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_engine/world/SceneDocument.hpp"
#include "realscript/game/GameBindings.h"
#include "realscript/game/GameScriptCompiler.h"
#include "realscript/game/GameScripting.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <unordered_set>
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

const aero_studio::VisualGraphViewNode* FindViewNode(
    const std::vector<aero_studio::VisualGraphViewNode>& nodes,
    std::string_view id) {
    for (const auto& n : nodes) {
        if (n.id == id) return &n;
    }
    return nullptr;
}

const aero_studio::VisualGraphViewLink* FindViewLink(
    const std::vector<aero_studio::VisualGraphViewLink>& links,
    std::string_view fromId,
    std::string_view toId) {
    for (const auto& l : links) {
        if (l.fromNodeId == fromId && l.toNodeId == toId) return &l;
    }
    return nullptr;
}

void TestVisualGraphEditorController() {
    std::error_code ec;
    const auto tmpDir = std::filesystem::temp_directory_path(ec) / "aerostudio_phase8_graph_tests";
    std::filesystem::remove_all(tmpDir, ec);
    std::filesystem::create_directories(tmpDir, ec);

    // ------------------------------------------------------------------------
    // 1A. FSM Domain: CRUD, coalesced MoveNode, Undo/Redo, Save/Load, Compile, PIE Highlight
    // ------------------------------------------------------------------------
    aero_studio::EditorTransactionBus fsmBus;
    aero_studio::VisualGraphEditorController fsmCtrl(fsmBus);
    fsmCtrl.NewGraph(aero_studio::VisualGraphDomain::StateMachine, "GuardFsm");
    CHECK(fsmCtrl.Domain() == aero_studio::VisualGraphDomain::StateMachine);
    CHECK(fsmCtrl.BuildViewNodes().size() == 1u);

    const std::string chaseId = fsmCtrl.AddNode("Chase", 260.0f, 120.0f);
    const std::string attackId = fsmCtrl.AddNode("Attack", 480.0f, 120.0f);
    CHECK(chaseId == "Chase");
    CHECK(attackId == "Attack");
    CHECK(fsmCtrl.ConnectPins("Idle", "Out", "Chase", "In", "SeePlayer"));
    CHECK(fsmCtrl.ConnectPins("Chase", "Out", "Attack", "In", "InRange"));
    CHECK(fsmCtrl.SetNodeProperty("Chase", "title", "Chase Target"));
    CHECK(fsmCtrl.SetNodeProperty("Chase", "hookName", "OnEnterChase"));
    CHECK(fsmCtrl.SetNodeProperty("Idle", "trigger:Chase", "SpotTarget"));

    const auto linksBefore = fsmCtrl.BuildViewLinks();
    const auto* idleToChase = FindViewLink(linksBefore, "Idle", "Chase");
    CHECK(idleToChase != nullptr && idleToChase->label == "SpotTarget");

    // Coalesced MoveNode drag: 3 rapid moves should collapse into ONE Undo step!
    fsmBus.BreakCoalesceChain();
    const std::size_t undoCountBeforeDrag = fsmBus.UndoCount();
    CHECK(fsmCtrl.MoveNode("Chase", 280.0f, 140.0f));
    CHECK(fsmCtrl.MoveNode("Chase", 310.0f, 170.0f));
    CHECK(fsmCtrl.MoveNode("Chase", 340.0f, 200.0f));
    CHECK(fsmBus.UndoCount() == undoCountBeforeDrag + 1u);
    {
        const auto nodes = fsmCtrl.BuildViewNodes();
        const auto* n = FindViewNode(nodes, "Chase");
        CHECK(n != nullptr && std::fabs(n->x - 340.0f) < 1e-3f && std::fabs(n->y - 200.0f) < 1e-3f);
    }
    CHECK(fsmBus.Undo());
    {
        const auto nodes = fsmCtrl.BuildViewNodes();
        const auto* n = FindViewNode(nodes, "Chase");
        CHECK(n != nullptr && std::fabs(n->x - 260.0f) < 1e-3f && std::fabs(n->y - 120.0f) < 1e-3f);
    }
    CHECK(fsmBus.Redo());
    {
        const auto nodes = fsmCtrl.BuildViewNodes();
        const auto* n = FindViewNode(nodes, "Chase");
        CHECK(n != nullptr && std::fabs(n->x - 340.0f) < 1e-3f && std::fabs(n->y - 200.0f) < 1e-3f);
    }

    // DisconnectLink + Undo, RemoveNode + Undo
    CHECK(fsmCtrl.DisconnectLink("Chase", "Attack"));
    CHECK(fsmCtrl.BuildViewLinks().size() == 1u);
    CHECK(fsmBus.Undo());
    CHECK(fsmCtrl.BuildViewLinks().size() == 2u);

    CHECK(fsmCtrl.RemoveNode("Attack"));
    CHECK(fsmCtrl.BuildViewNodes().size() == 2u);
    CHECK(fsmCtrl.BuildViewLinks().size() == 1u);
    CHECK(fsmBus.Undo());
    CHECK(fsmCtrl.BuildViewNodes().size() == 3u);
    CHECK(fsmCtrl.BuildViewLinks().size() == 2u);

    // Save & Load roundtrip with domain auto-detection
    const auto fsmPath = tmpDir / "GuardFsm.agraph";
    std::string err;
    CHECK(fsmCtrl.SaveToFile(fsmPath, &err));

    aero_studio::EditorTransactionBus fsmBus2;
    aero_studio::VisualGraphEditorController fsmLoaded(fsmBus2);
    fsmLoaded.NewGraph(aero_studio::VisualGraphDomain::ShaderGraph); // start on a different domain
    CHECK(fsmLoaded.LoadFromFile(fsmPath, &err));
    CHECK(fsmLoaded.Domain() == aero_studio::VisualGraphDomain::StateMachine);
    CHECK(fsmLoaded.BuildViewNodes().size() == 3u);
    CHECK(fsmLoaded.BuildViewLinks().size() == 2u);

    // Compile FSM -> .g.rs, run in EngineWorld, verify PIE live runtime debug highlighting!
    std::string fsmCode;
    bool fsmIsGlsl = true;
    CHECK(fsmLoaded.CompileOutput(fsmCode, fsmIsGlsl, &err));
    CHECK(!fsmIsGlsl);
    CHECK(fsmCode.find("public class GuardFsm") != std::string::npos);

    realscript::game::GameApi api;
    aero_engine::RegisterEngineScriptBindings(api);
    realscript::game::GameScriptCompiler compiler(api);
    const auto fsmCompiled = compiler.compile({{"GuardFsm.g.rs", fsmCode}});
    CHECK(fsmCompiled.succeeded());

    aero_engine::SceneDocument fsmScene;
    auto& guardEnt = fsmScene.CreateEntity("Guard");
    aero_engine::ScriptComponentData fsmComp{};
    fsmComp.canonicalTypeName = "Game.AI::GuardFsm";
    guardEnt.scripts.push_back(fsmComp);

    aero_engine::EngineWorld fsmWorld;
    CHECK(fsmWorld.InitializeFromProgram(
        fsmCompiled.program,
        fsmScene,
        realscript::game::SceneExecutionMode::Play,
        nullptr,
        &err));

    // Initial state is "Idle"
    CHECK(fsmLoaded.UpdateLivePieHighlight(fsmWorld, guardEnt.id));
    {
        const auto nodes = fsmLoaded.BuildViewNodes();
        const auto* idle = FindViewNode(nodes, "Idle");
        const auto* chase = FindViewNode(nodes, "Chase");
        CHECK(idle != nullptr && idle->isActiveRuntime);
        CHECK(chase != nullptr && !chase->isActiveRuntime);
    }

    // Fire trigger "SpotTarget" on live GuardFsm component -> transitions Idle -> Chase!
    const auto guardReid = fsmWorld.LookupRuntimeEntity(guardEnt.id);
    CHECK(guardReid != 0);
    const auto trigRes = fsmWorld.SceneRuntime()->invokeComponent(
        guardReid,
        "Game.AI::GuardFsm",
        "FireTrigger",
        {realscript::runtime::Value{std::string("SpotTarget")}});
    CHECK(trigRes.succeeded);

    CHECK(fsmLoaded.UpdateLivePieHighlight(fsmWorld, guardEnt.id));
    {
        const auto nodes = fsmLoaded.BuildViewNodes();
        const auto links = fsmLoaded.BuildViewLinks();
        const auto* idle = FindViewNode(nodes, "Idle");
        const auto* chase = FindViewNode(nodes, "Chase");
        const auto* edge = FindViewLink(links, "Idle", "Chase");
        CHECK(idle != nullptr && !idle->isActiveRuntime);
        CHECK(chase != nullptr && chase->isActiveRuntime);
        CHECK(edge != nullptr && edge->isHotRuntime);
    }

    // ------------------------------------------------------------------------
    // 1B. BehaviorTree Domain: Add/Connect/CycleReject/Save/Load/Compile/PIE Highlight
    // ------------------------------------------------------------------------
    aero_studio::EditorTransactionBus btBus;
    aero_studio::VisualGraphEditorController btCtrl(btBus);
    btCtrl.NewGraph(aero_studio::VisualGraphDomain::BehaviorTree, "TurretBT");
    const std::string seqId = btCtrl.AddNode("Sequence", 120.0f, 160.0f, "combat_seq");
    const std::string condId = btCtrl.AddNode("Condition:HasTarget", 40.0f, 280.0f, "has_target");
    const std::string actFireId = btCtrl.AddNode("Action:FireLaser", 220.0f, 280.0f, "fire_laser");
    const std::string actIdleId = btCtrl.AddNode("Action:ScanArea", 360.0f, 160.0f, "scan_area");

    CHECK(btCtrl.ConnectPins("root", "Children", seqId, "Parent"));
    CHECK(btCtrl.ConnectPins("root", "Children", actIdleId, "Parent"));
    CHECK(btCtrl.ConnectPins(seqId, "Children", condId, "Parent"));
    CHECK(btCtrl.ConnectPins(seqId, "Children", actFireId, "Parent"));
    // Cycle and leaf-as-parent must be rejected
    CHECK(!btCtrl.ConnectPins(seqId, "Children", "root", "Parent"));
    CHECK(!btCtrl.ConnectPins(actFireId, "Children", seqId, "Parent"));

    CHECK(btCtrl.MoveNode(actFireId, 240.0f, 300.0f));
    const auto btPath = tmpDir / "TurretBT.agraph";
    CHECK(btCtrl.SaveToFile(btPath, &err));

    aero_studio::EditorTransactionBus btBus2;
    aero_studio::VisualGraphEditorController btLoaded(btBus2);
    CHECK(btLoaded.LoadFromFile(btPath, &err));
    CHECK(btLoaded.Domain() == aero_studio::VisualGraphDomain::BehaviorTree);
    {
        const auto nodes = btLoaded.BuildViewNodes();
        const auto* fireNode = FindViewNode(nodes, "fire_laser");
        CHECK(fireNode != nullptr && std::fabs(fireNode->x - 240.0f) < 1e-3f && std::fabs(fireNode->y - 300.0f) < 1e-3f);
    }

    std::string btCode;
    bool btIsGlsl = true;
    CHECK(btLoaded.CompileOutput(btCode, btIsGlsl, &err));
    CHECK(!btIsGlsl);
    const auto btCompiled = compiler.compile({{"TurretBT.g.rs", btCode}});
    CHECK(btCompiled.succeeded());

    aero_engine::SceneDocument btScene;
    auto& turret = btScene.CreateEntity("Turret");
    aero_engine::ScriptComponentData btComp{};
    btComp.canonicalTypeName = "Game.AI::TurretBT";
    turret.scripts.push_back(btComp);

    aero_engine::EngineWorld btWorld;
    CHECK(btWorld.InitializeFromProgram(
        btCompiled.program,
        btScene,
        realscript::game::SceneExecutionMode::Play,
        nullptr,
        &err));
    CHECK(btWorld.SetLiveScriptProperty(
        turret.id,
        "Game.AI::TurretBT",
        "BlackboardFlag",
        aero_engine::ScenePropertyValue(true)));
    const auto turretReid = btWorld.LookupRuntimeEntity(turret.id);
    CHECK(btWorld.SceneRuntime()->invokeComponent(turretReid, "Game.AI::TurretBT", "TickTree", {}).succeeded);
    CHECK(btLoaded.UpdateLivePieHighlight(btWorld, turret.id));
    {
        const auto nodes = btLoaded.BuildViewNodes();
        const auto links = btLoaded.BuildViewLinks();
        const auto* rootN = FindViewNode(nodes, "root");
        const auto* seqN = FindViewNode(nodes, "combat_seq");
        const auto* fireN = FindViewNode(nodes, "fire_laser");
        const auto* scanN = FindViewNode(nodes, "scan_area");
        const auto* link1 = FindViewLink(links, "root", "combat_seq");
        const auto* link2 = FindViewLink(links, "combat_seq", "fire_laser");
        CHECK(rootN && rootN->isActiveRuntime);
        CHECK(seqN && seqN->isActiveRuntime);
        CHECK(fireN && fireN->isActiveRuntime);
        CHECK(scanN && !scanN->isActiveRuntime);
        CHECK(link1 && link1->isHotRuntime);
        CHECK(link2 && link2->isHotRuntime);
    }

    // ------------------------------------------------------------------------
    // 1C. PBR Shader Graph Domain: Build out-of-order, Save/Load, Compile GLSL, Live Preview Sphere
    // ------------------------------------------------------------------------
    aero_studio::EditorTransactionBus sgBus;
    aero_studio::VisualGraphEditorController sgCtrl(sgBus);
    sgCtrl.NewGraph(aero_studio::VisualGraphDomain::ShaderGraph, "NeonPlasma");
    const std::string rimId = sgCtrl.AddNode("Fresnel", 60.0f, 260.0f, "rim_fresnel");
    const std::string addId = sgCtrl.AddNode("Add", 210.0f, 180.0f, "lit_add");
    const std::string roughId = sgCtrl.AddNode("FloatConst", 210.0f, 300.0f, "rough_const");
    CHECK(sgCtrl.SetNodeProperty("base_col", "color", "0.15,0.65,0.95,1.0"));
    CHECK(sgCtrl.SetNodeProperty(rimId, "scalar", "3.2"));
    CHECK(sgCtrl.SetNodeProperty(roughId, "scalar", "0.22"));

    CHECK(sgCtrl.ConnectPins("base_col", "Out", addId, "A"));
    CHECK(sgCtrl.ConnectPins(rimId, "Out", addId, "B"));
    CHECK(sgCtrl.ConnectPins(addId, "Out", "master", "Albedo"));
    CHECK(sgCtrl.ConnectPins(roughId, "Out", "master", "Roughness"));
    // Cycle check: cannot connect master back into addId
    CHECK(!sgCtrl.ConnectPins("master", "Out", addId, "A"));

    const auto sgPath = tmpDir / "NeonPlasma.agraph";
    CHECK(sgCtrl.SaveToFile(sgPath, &err));

    aero_studio::EditorTransactionBus sgBus2;
    aero_studio::VisualGraphEditorController sgLoaded(sgBus2);
    CHECK(sgLoaded.LoadFromFile(sgPath, &err));
    CHECK(sgLoaded.Domain() == aero_studio::VisualGraphDomain::ShaderGraph);
    CHECK(sgLoaded.BuildViewNodes().size() == 5u);

    std::string glsl;
    bool isGlsl = false;
    CHECK(sgLoaded.CompileOutput(glsl, isGlsl, &err));
    CHECK(isGlsl);
    CHECK(glsl.find("#version 330 core") != std::string::npos);
    CHECK(glsl.find("vec3 n_lit_add = n_base_col + n_rim_fresnel;") != std::string::npos);
    CHECK(glsl.find("FragColor = vec4(") != std::string::npos);

    // Live Material Preview Sphere rendering into LightRhiTarget
    aero_engine::LightRhiTarget previewTarget;
    CHECK(previewTarget.Initialize(128u, 128u, /*preferOpenGlFbo=*/false));
    CHECK(sgLoaded.RenderShaderPreview(previewTarget, 0.5f, 30.0f, &err));
    CHECK(previewTarget.HasCustomMaterialShader("shader_preview:NeonPlasma"));
    CHECK(previewTarget.DrawCallCount() >= 1u);
    CHECK(previewTarget.TriangleCount() > 100u);

    std::vector<std::uint8_t> previewRgba;
    CHECK(previewTarget.ReadbackColorRgba(previewRgba));
    CHECK(previewRgba.size() == 128u * 128u * 4u);
    std::unordered_set<std::uint32_t> distinctColors;
    for (std::size_t i = 0; i + 3u < previewRgba.size(); i += 16u) {
        const std::uint32_t c =
            (static_cast<std::uint32_t>(previewRgba[i]) << 16u) |
            (static_cast<std::uint32_t>(previewRgba[i + 1u]) << 8u) |
            static_cast<std::uint32_t>(previewRgba[i + 2u]);
        distinctColors.insert(c);
    }
    CHECK(distinctColors.size() > 8u);
    // Center pixel should be the lit blue-cyan sphere, distinct from corner background
    const std::size_t centerIdx = (64u * 128u + 64u) * 4u;
    CHECK(previewRgba[centerIdx + 2u] > previewRgba[2u] + 25u);

    std::filesystem::remove_all(tmpDir, ec);
}

void TestSequencerEditorController() {
    std::error_code ec;
    const auto tmpDir = std::filesystem::temp_directory_path(ec) / "aerostudio_phase8_seq_tests";
    std::filesystem::remove_all(tmpDir, ec);
    std::filesystem::create_directories(tmpDir, ec);

    aero_studio::EditorTransactionBus bus;
    aero_studio::SequencerEditorController seq(bus);
    seq.NewClip("HeroDash", 2.0, true);

    // 1. Add / Move / Delete / Tangents + Undo/Redo
    CHECK(seq.AddOrUpdateFloatKey(1u, "Transform/Position.X", 0.0, 0.0f, aero_engine::KeyframeInterpMode::CubicBezier));
    CHECK(seq.AddOrUpdateFloatKey(1u, "Transform/Position.X", 1.0, 10.0f, aero_engine::KeyframeInterpMode::CubicBezier));
    CHECK(seq.Clip().floatTracks.size() == 1u);
    CHECK(seq.Clip().floatTracks[0].keys.size() == 2u);

    CHECK(seq.SetKeyTangents(0u, 0u, 0.0f, 14.0f, aero_engine::KeyframeInterpMode::CubicBezier));
    CHECK(seq.SetKeyTangents(0u, 1u, 14.0f, 0.0f, aero_engine::KeyframeInterpMode::CubicBezier));

    // Verify Bezier curve sampling & tangent handle geometry
    std::vector<double> sampleTimes;
    std::vector<float> sampleVals;
    CHECK(seq.SampleTrackCurvePoints(0u, 21u, sampleTimes, sampleVals));
    CHECK(sampleTimes.size() == 21u && sampleVals.size() == 21u);
    CHECK(std::fabs(sampleTimes.front() - 0.0) < 1e-6 && std::fabs(sampleVals.front() - 0.0f) < 1e-4f);
    CHECK(std::fabs(sampleTimes.back() - 1.0) < 1e-6 && std::fabs(sampleVals.back() - 10.0f) < 1e-4f);
    // Midpoint at t=0.5 should equal 5.0 (symmetric tangents), while t=0.25 bends above linear 2.5 due to outTangent=14 > 10!
    CHECK(std::fabs(sampleVals[10] - 5.0f) < 1e-3f);
    CHECK(sampleVals[5] > 2.6f);

    aero_studio::BezierTangentHandles handles{};
    CHECK(seq.ComputeKeyTangentHandles(0u, 0u, handles));
    CHECK(handles.outHandleTime > handles.keyTime);
    CHECK(handles.outHandleValue > handles.keyValue);

    // Move key and undo/redo
    CHECK(seq.MoveFloatKey(0u, 1u, 0.8, 12.0f));
    CHECK(std::fabs(seq.Clip().floatTracks[0].keys[1].time - 0.8) < 1e-5);
    CHECK(std::fabs(seq.Clip().floatTracks[0].keys[1].value - 12.0f) < 1e-4f);
    CHECK(bus.Undo());
    CHECK(std::fabs(seq.Clip().floatTracks[0].keys[1].time - 1.0) < 1e-5);
    CHECK(std::fabs(seq.Clip().floatTracks[0].keys[1].value - 10.0f) < 1e-4f);

    // Delete key and undo
    CHECK(seq.DeleteFloatKey(0u, 1u));
    CHECK(seq.Clip().floatTracks[0].keys.size() == 1u);
    CHECK(bus.Undo());
    CHECK(seq.Clip().floatTracks[0].keys.size() == 2u);

    // 2. CopyKeys / PasteKeysAt + Single-Step Undo
    CHECK(seq.CopyKeys(0u, {0u, 1u}) == 2u);
    CHECK(seq.PasteKeysAt(1.5) == 2u);
    CHECK(seq.Clip().floatTracks[0].keys.size() == 4u);
    CHECK(std::fabs(seq.Clip().floatTracks[0].keys[2].time - 1.5) < 1e-4);
    CHECK(std::fabs(seq.Clip().floatTracks[0].keys[3].time - 2.5) < 1e-4);
    CHECK(seq.Clip().Duration() >= 2.5);
    CHECK(bus.Undo());
    CHECK(seq.Clip().floatTracks[0].keys.size() == 2u);

    // 3. Auto-Key Recording Mode
    seq.SetCurrentTime(0.6);
    CHECK(!seq.IsAutoKeyEnabled());
    CHECK(!seq.OnPropertyMutated(1u, "Transform/Position.Y", 4.5f));
    CHECK(seq.FindFloatTrackIndex(1u, "Transform/Position.Y") == -1);

    seq.SetAutoKeyEnabled(true);
    CHECK(seq.OnPropertyMutated(1u, "Transform/Position.Y", 4.5f));
    const int yTrackIdx = seq.FindFloatTrackIndex(1u, "Transform/Position.Y");
    CHECK(yTrackIdx >= 0);
    CHECK(seq.Clip().floatTracks[static_cast<std::size_t>(yTrackIdx)].keys.size() == 1u);
    CHECK(std::fabs(seq.Clip().floatTracks[static_cast<std::size_t>(yTrackIdx)].keys[0].time - 0.6) < 1e-4);
    CHECK(std::fabs(seq.Clip().floatTracks[static_cast<std::size_t>(yTrackIdx)].keys[0].value - 4.5f) < 1e-4f);

    // Mutate again at same time -> updates existing key in place (coalesced)
    CHECK(seq.OnPropertyMutated(1u, "Transform/Position.Y", 6.25f));
    CHECK(seq.Clip().floatTracks[static_cast<std::size_t>(yTrackIdx)].keys.size() == 1u);
    CHECK(std::fabs(seq.Clip().floatTracks[static_cast<std::size_t>(yTrackIdx)].keys[0].value - 6.25f) < 1e-4f);

    // 4. Sprite / Hitbox / Script Event tracks
    CHECK(seq.AddSpriteKey(1u, 0.0, "sprites/dash_0.png"));
    CHECK(seq.AddSpriteKey(1u, 0.25, "sprites/dash_1.png"));
    CHECK(seq.AddHitboxWindow(1u, 0.2, 0.5, true));
    CHECK(seq.AddScriptEventKey(0.3, 1u, "Game::Hero", "OnDashPeak", "burst"));

    // 5. .aseq SaveToFile / LoadFromFile roundtrip
    const auto aseqPath = tmpDir / "HeroDash.aseq";
    std::string err;
    CHECK(seq.SaveToFile(aseqPath, &err));

    aero_studio::EditorTransactionBus bus2;
    aero_studio::SequencerEditorController loaded(bus2);
    CHECK(loaded.LoadFromFile(aseqPath, &err));
    CHECK(loaded.Clip().Name() == "HeroDash");
    CHECK(loaded.Clip().Looping());
    CHECK(loaded.Clip().floatTracks.size() == 2u);
    CHECK(loaded.Clip().spriteTracks.size() == 1u && loaded.Clip().spriteTracks[0].keys.size() == 2u);
    CHECK(loaded.Clip().hitboxTracks.size() == 1u && loaded.Clip().hitboxTracks[0].windows.size() == 1u);
    CHECK(loaded.Clip().eventKeys.size() == 1u && loaded.Clip().eventKeys[0].methodName == "OnDashPeak");

    std::filesystem::remove_all(tmpDir, ec);
}

void TestTilemapAndSpriteTool() {
    std::error_code ec;
    const auto tmpDir = std::filesystem::temp_directory_path(ec) / "aerostudio_phase8_tile_tests";
    std::filesystem::remove_all(tmpDir, ec);
    std::filesystem::create_directories(tmpDir, ec);

    aero_engine::SceneDocument doc;
    auto& parent = doc.CreateEntity("LevelRoot");
    parent.localTransform.position = {2.0f, 1.0f, 0.0f};
    auto& mapEnt = doc.CreateEntity("GroundTilemap", parent.id);
    mapEnt.localTransform.position = {4.0f, 2.0f, 0.0f};
    aero_engine::Tilemap2D tm{};
    tm.width = 10;
    tm.height = 8;
    tm.tileSize = 2.0f;
    tm.cells.assign(static_cast<std::size_t>(tm.width * tm.height), 0);
    mapEnt.tilemap2D = tm;
    const std::uint64_t mapId = mapEnt.id;

    aero_studio::EditorTransactionBus bus;
    aero_studio::TilemapBrushController brush(doc, bus);
    brush.SetTargetEntity(mapId);

    // 1. WorldToTileCell (local entity + world-hierarchy matrix overload)
    int tx = -1, ty = -1;
    CHECK(aero_studio::TilemapBrushController::WorldToTileCell(mapEnt, 7.0f, 5.0f, tx, ty));
    CHECK(tx == 1 && ty == 1); // local (3.0, 3.0) / 2.0 -> (1, 1)
    CHECK(!aero_studio::TilemapBrushController::WorldToTileCell(mapEnt, 2.0f, 5.0f, tx, ty)); // negative local X

    // World position including parent (2,1) + child (4,2) = origin (6,3)
    CHECK(brush.WorldToTileCell(mapId, 11.0f, 7.5f, tx, ty));
    CHECK(tx == 2 && ty == 2); // (11-6)/2=2.5 -> 2, (7.5-3)/2=2.25 -> 2

    // 2. Brush stroke: live preview + single atomic Undo transaction!
    brush.SetMode(aero_studio::TilemapToolMode::Brush);
    brush.SetActiveTileId(3);
    CHECK(brush.BeginStroke(mapId));
    CHECK(brush.PaintAt(1, 1));
    CHECK(brush.PaintAt(2, 1));
    CHECK(brush.PaintAt(3, 1));
    // Verify immediate live preview in SceneDocument before EndStroke()
    CHECK(brush.PickTile(mapId, 2, 1) == 3);
    CHECK(bus.UndoCount() == 0u);
    CHECK(brush.EndStroke());
    CHECK(bus.UndoCount() == 1u);
    CHECK(brush.PickTile(mapId, 1, 1) == 3);
    CHECK(brush.PickTile(mapId, 3, 1) == 3);

    // Single Undo restores all 3 cells!
    CHECK(bus.Undo());
    CHECK(brush.PickTile(mapId, 1, 1) == 0);
    CHECK(brush.PickTile(mapId, 2, 1) == 0);
    CHECK(brush.PickTile(mapId, 3, 1) == 0);
    CHECK(bus.Redo());
    CHECK(brush.PickTile(mapId, 2, 1) == 3);

    // 3. Eraser stroke + Undo
    brush.SetMode(aero_studio::TilemapToolMode::Eraser);
    CHECK(brush.BeginStroke(mapId));
    CHECK(brush.PaintAt(2, 1));
    CHECK(brush.EndStroke());
    CHECK(brush.PickTile(mapId, 2, 1) == 0);
    CHECK(bus.Undo());
    CHECK(brush.PickTile(mapId, 2, 1) == 3);

    // 4. Eyedropper mode
    brush.SetActiveTileId(1);
    brush.SetMode(aero_studio::TilemapToolMode::Eyedropper);
    CHECK(brush.PaintAt(3, 1));
    CHECK(brush.ActiveTileId() == 3);

    // 5. RectFill (single transaction) + FloodFill inside walled box (bounded BFS + single Undo)
    // Draw walls forming a 5x5 hollow box from (1,2) to (5,6) with tile 9
    CHECK(brush.RectFill(mapId, 1, 2, 5, 2, 9));
    CHECK(brush.RectFill(mapId, 1, 6, 5, 6, 9));
    CHECK(brush.RectFill(mapId, 1, 2, 1, 6, 9));
    CHECK(brush.RectFill(mapId, 5, 2, 5, 6, 9));
    CHECK(brush.PickTile(mapId, 3, 4) == 0); // interior empty
    CHECK(brush.PickTile(mapId, 8, 7) == 0); // exterior empty

    const std::size_t undosBeforeFlood = bus.UndoCount();
    CHECK(brush.FloodFill(mapId, 3, 4, 7));
    CHECK(bus.UndoCount() == undosBeforeFlood + 1u);
    // Interior 3x3 cells (x in [2..4], y in [3..5]) must all be 7; exterior remains 0!
    for (int y = 3; y <= 5; ++y) {
        for (int x = 2; x <= 4; ++x) {
            CHECK(brush.PickTile(mapId, x, y) == 7);
        }
    }
    CHECK(brush.PickTile(mapId, 0, 0) == 0);
    CHECK(brush.PickTile(mapId, 8, 7) == 0);
    CHECK(brush.PickTile(mapId, 1, 2) == 9);

    CHECK(bus.Undo());
    CHECK(brush.PickTile(mapId, 3, 4) == 0);
    CHECK(bus.Redo());
    CHECK(brush.PickTile(mapId, 3, 4) == 7);

    // 6. SpriteSheetSlicer: Grid slicing, 9-slice, and .import sidecar serialize/parse roundtrip
    const auto gridSlices = aero_studio::SpriteSheetSlicer::SliceGrid(256, 128, 4, 2, 2, 4, "hero_");
    CHECK(gridSlices.size() == 8u);
    // usableW = 256 - 8 - 6 = 242 -> cellW = 60; usableH = 128 - 8 - 2 = 118 -> cellH = 59
    CHECK(gridSlices[0].name == "hero_0_0");
    CHECK(gridSlices[0].pxX == 4 && gridSlices[0].pxY == 4 && gridSlices[0].pxW == 60 && gridSlices[0].pxH == 59);
    CHECK(gridSlices[1].name == "hero_0_1" && gridSlices[1].pxX == 66 && gridSlices[1].pxY == 4);
    CHECK(gridSlices[4].name == "hero_1_0" && gridSlices[4].pxX == 4 && gridSlices[4].pxY == 65);
    CHECK(std::fabs(gridSlices[0].u0 - (4.0f / 256.0f)) < 1e-5f);
    CHECK(std::fabs(gridSlices[0].u1 - (64.0f / 256.0f)) < 1e-5f);

    const auto nineSlices = aero_studio::SpriteSheetSlicer::SliceNinePatch(100, 80, 10, 12, 8, 16, "panel_");
    CHECK(nineSlices.size() == 9u);
    CHECK(nineSlices[0].name == "panel_top_left" && nineSlices[0].pxW == 10 && nineSlices[0].pxH == 8);
    CHECK(nineSlices[4].name == "panel_center" && nineSlices[4].pxX == 10 && nineSlices[4].pxY == 8 &&
          nineSlices[4].pxW == 78 && nineSlices[4].pxH == 56);
    CHECK(nineSlices[8].name == "panel_bottom_right" && nineSlices[8].pxX == 88 && nineSlices[8].pxY == 64 &&
          nineSlices[8].pxW == 12 && nineSlices[8].pxH == 16);

    const auto importPath = tmpDir / "hero.png.import";
    std::string err;
    CHECK(aero_studio::SpriteSheetSlicer::SaveImportSidecar(importPath, gridSlices, 256, 128, &err));

    std::vector<aero_studio::SpriteSliceRect> parsedSlices;
    int parsedW = 0, parsedH = 0;
    CHECK(aero_studio::SpriteSheetSlicer::LoadImportSidecar(importPath, parsedSlices, &parsedW, &parsedH, &err));
    CHECK(parsedW == 256 && parsedH == 128);
    CHECK(parsedSlices.size() == gridSlices.size());
    CHECK(parsedSlices[7].name == "hero_1_3");
    CHECK(parsedSlices[7].pxX == gridSlices[7].pxX && parsedSlices[7].pxW == gridSlices[7].pxW);
    CHECK(std::fabs(parsedSlices[7].v1 - gridSlices[7].v1) < 1e-5f);

    std::filesystem::remove_all(tmpDir, ec);
}

void TestXamlDesignerController() {
    const std::string originalXaml =
R"XAML(<Window x:Class="DesignerTest.PreviewView"
        xmlns="http://schemas.aerogui.dev/2026/xaml"
        xmlns:x="http://schemas.aerogui.dev/2026/xaml"
        Title="Designer Preview"
        Width="640"
        Height="400">
    <!-- Preserve this design comment verbatim! -->
    <Grid x:Name="RootGrid" Background="#111827">
        <StackPanel x:Name="MainPanel" Orientation="Vertical" Margin="20,20,20,20" Spacing="8">
            <TextBlock x:Name="TitleLbl" Text="HUD Title" Width="180" Height="28" Foreground="#F8FAFC" />
            <Button x:Name="ActionBtn" Content="Start" Width="120" Height="32" Margin="10,12,0,0" />
        </StackPanel>
    </Grid>
</Window>
)XAML";

    const std::string codeBehind = R"RS(
module DesignerTest;
import Aero.UI;
public partial class PreviewView : Window {
    public PreviewView() {
        this.InitializeComponent();
    }
}
)RS";

    aero_studio::EditorTransactionBus bus;
    aero_studio::XamlDesignerController designer(bus);
    std::string err;
    CHECK(designer.LoadSource(originalXaml, &err));

    const std::int32_t mainPanelId = designer.Dom().FindElementByName("MainPanel");
    const std::int32_t actionBtnId = designer.Dom().FindElementByName("ActionBtn");
    const std::int32_t titleLblId = designer.Dom().FindElementByName("TitleLbl");
    CHECK(mainPanelId >= 0 && actionBtnId >= 0 && titleLblId >= 0);

    // 1. Mount real XAML in headless AeroAppHost & sync live visual layout bounds!
    aero::AeroAppHostConfig hostCfg{};
    hostCfg.viewportWidth = 640u;
    hostCfg.viewportHeight = 400u;
    hostCfg.headless = true;
    hostCfg.preferSoftwareRasterizer = true;
    hostCfg.entryClassName = "DesignerTest::PreviewView";

    aero::AeroAppHost host(hostCfg);
    CHECK(host.InitializeRuntime());

    aero::AeroV3CompileInput compileIn{};
    compileIn.xamlPath = "PreviewView.xaml";
    compileIn.xamlContent = originalXaml;
    compileIn.scriptSources.push_back({"PreviewView.rs", codeBehind});
    compileIn.stdlibRootDir = AEROGUI_STDLIB_DIR;
    compileIn.includeStdlib = true;
    compileIn.useStdlibDll = true;
    compileIn.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    compileIn.allowDiskCache = false;
    compileIn.allowStdlibCache = true;

    std::string compileErr;
    const bool compiledHost = host.CompileAndLoad(compileIn, &compileErr);
    if (!compiledHost) {
        std::fprintf(stderr, "[INFO] AeroAppHost CompileAndLoad note: %s\n", compileErr.c_str());
    }
    CHECK(compiledHost);
    host.StepFrame(1.0f / 60.0f, true);

    const std::size_t syncedCount = designer.SyncVisualBoundsFromAppHost(host, host.RootVisualNode());
    CHECK(syncedCount >= 3u);

    const auto* btnBounds = designer.FindElementBounds(actionBtnId);
    const auto* panelBounds = designer.FindElementBounds(mainPanelId);
    CHECK(btnBounds != nullptr && btnBounds->width > 50.0f && btnBounds->height > 15.0f);
    CHECK(panelBounds != nullptr && panelBounds->width >= btnBounds->width);

    // 2. Hit-testing returns innermost element (ActionBtn, NOT parent MainPanel/RootGrid) + 8-handle adorner!
    std::int32_t hitId = -1;
    aero_studio::SelectionAdornerRect adorner{};
    const float btnCenterX = btnBounds->x + btnBounds->width * 0.5f;
    const float btnCenterY = btnBounds->y + btnBounds->height * 0.5f;
    CHECK(designer.HitTestCanvasPoint(btnCenterX, btnCenterY, hitId, &adorner));
    CHECK(hitId == actionBtnId);
    CHECK(adorner.elementId == actionBtnId);
    CHECK(adorner.tagName == "Button");
    CHECK(std::fabs(adorner.w - btnBounds->width) < 1e-3f);
    CHECK(std::fabs(adorner.h - btnBounds->height) < 1e-3f);

    designer.SelectElement(hitId);
    // Bottom-right handle (index 7) sits centered at (x + w, y + h)
    const float brX = adorner.x + adorner.w;
    const float brY = adorner.y + adorner.h;
    CHECK(designer.HitTestAdornerHandle(brX, brY) == 7);

    // 3. Resize via Bottom-Right handle (7): surgical Width+Height patch preserving comments & formatting, ONE Undo!
    CHECK(designer.ResizeOrMoveSelectedElement(30.0f, 18.0f, 7));
    CHECK(designer.SourceText().find("<!-- Preserve this design comment verbatim! -->") != std::string::npos);
    CHECK(designer.SourceText().find("Width=\"150\"") != std::string::npos);
    CHECK(designer.SourceText().find("Height=\"50\"") != std::string::npos);
    CHECK(designer.SourceText().find("<TextBlock x:Name=\"TitleLbl\" Text=\"HUD Title\" Width=\"180\" Height=\"28\" Foreground=\"#F8FAFC\" />") != std::string::npos);

    CHECK(bus.Undo());
    CHECK(designer.SourceText() == originalXaml);
    CHECK(bus.Redo());
    CHECK(designer.SourceText().find("Width=\"150\"") != std::string::npos);
    CHECK(designer.SourceText().find("Height=\"50\"") != std::string::npos);

    // Move element (handleIndex == -1): surgical Margin patch + Undo
    CHECK(designer.ResizeOrMoveSelectedElement(15.0f, 8.0f, -1));
    CHECK(designer.SourceText().find("Margin=\"25,20,0,0\"") != std::string::npos);
    CHECK(bus.Undo());
    CHECK(designer.SourceText().find("Margin=\"10,12,0,0\"") != std::string::npos);

    // 4. Palette templates (all 9 required controls) & surgical InsertPaletteControl + lossless Undo
    const auto& templates = aero_studio::XamlDesignerController::PaletteControlTemplates();
    std::set<std::string> paletteKinds;
    for (const auto& t : templates) paletteKinds.insert(t.kind);
    const char* requiredKinds[] = {
        "Button", "TextBlock", "StackPanel", "Grid", "Slider", "Border", "CheckBox", "TextBox", "Image"
    };
    for (const char* k : requiredKinds) {
        CHECK(paletteKinds.count(k) == 1u);
    }

    const std::string beforeInsert = designer.SourceText();
    const std::int32_t refreshedPanelId = designer.Dom().FindElementByName("MainPanel");
    CHECK(refreshedPanelId >= 0);
    CHECK(designer.InsertPaletteControl(refreshedPanelId, "Slider"));
    CHECK(designer.SourceText().find("<Slider ") != std::string::npos);
    CHECK(designer.SourceText().find("<!-- Preserve this design comment verbatim! -->") != std::string::npos);
    CHECK(bus.Undo());
    CHECK(designer.SourceText() == beforeInsert);
}

} // namespace

int main() {
    TestVisualGraphEditorController();
    TestSequencerEditorController();
    TestTilemapAndSpriteTool();
    TestXamlDesignerController();

    if (gFailures == 0) {
        std::printf("[PASS] phase8_authoring_controllers_tests: all Phase 8.1, 8.2, 8.4 & 7.3 controller checks passed!\n");
        return 0;
    }
    std::fprintf(stderr, "[FAIL] phase8_authoring_controllers_tests: %d assertion(s) failed\n", gFailures);
    return 1;
}
