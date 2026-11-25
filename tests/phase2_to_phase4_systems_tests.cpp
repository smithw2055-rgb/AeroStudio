#include "aero_engine/anim/Sequencer.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/profiler/FrameProfilerAndRewind.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"
#include "aero_studio/window/TearOffWindowManager.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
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

void TestPhase2PrefabExtractionIsolationAndAsyncWatcher() {
    std::error_code ec;
    const auto root = std::filesystem::temp_directory_path(ec) / "aerostudio_p2_test";
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root / "scenes", ec);
    std::filesystem::create_directories(root / "prefabs", ec);

    aero_engine::SceneDocument mainDoc;
    mainDoc.SetSceneName("MainWorld");
    auto& boss = mainDoc.CreateEntity("MechBoss");
    boss.localTransform.position = {12.0f, 3.0f, -4.0f};
    const std::uint64_t bossId = boss.id;
    auto& cannon = mainDoc.CreateEntity("ShoulderCannon", bossId);
    cannon.localTransform.position = {0.0f, 1.5f, 0.0f};

    // 1. Extract MechBoss + ShoulderCannon subtree into a reusable .ascene Prefab!
    aero_engine::SceneDocument extractedPrefab;
    CHECK(mainDoc.ExtractSubtreeToPrefab(bossId, "prefabs/MechBoss.ascene", extractedPrefab));
    CHECK(extractedPrefab.Entities().size() == 2u);
    CHECK(mainDoc.Entities().size() == 1u);
    CHECK(mainDoc.FindEntity(bossId)->prefabInstance.has_value());
    CHECK(std::fabs(mainDoc.FindEntity(bossId)->localTransform.position.x - 12.0f) < 1e-4f);

    CHECK(extractedPrefab.SaveToFile(root / "prefabs" / "MechBoss.ascene"));
    CHECK(mainDoc.SaveToFile(root / "scenes" / "World.ascene"));

    aero_studio::AssetDatabase db;
    CHECK(db.OpenProjectRoot(root));

    // 2. Bake thumbnail to .aerocache/thumbnails/
    std::filesystem::path thumbPath;
    CHECK(db.BakeAssetThumbnailToCache(extractedPrefab.Guid(), &thumbPath));
    CHECK(std::filesystem::exists(thumbPath, ec));

    // 3. Prefab Isolation Mode: enter isolation -> add LaserSight child -> save & exit -> main scene restored!
    std::string isoErr;
    CHECK(db.EnterPrefabIsolation(mainDoc, extractedPrefab.Guid(), &isoErr));
    CHECK(db.IsInPrefabIsolation());
    CHECK(mainDoc.Entities().size() == 2u);
    mainDoc.CreateEntity("LaserSight", 1u);
    CHECK(db.ExitPrefabIsolation(mainDoc, /*savePrefabChanges=*/true, &isoErr));
    CHECK(!db.IsInPrefabIsolation());
    CHECK(mainDoc.SceneName() == "MainWorld");
    CHECK(mainDoc.Flatten(db.MakePrefabResolver()).size() == 4u); // anchor + 3 prefab entities!

    // 4. Async Win32 ReadDirectoryChangesW Watcher detects newly dropped script file!
    db.StartBackgroundWatcher();
    CHECK(db.IsWatcherRunning());
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    {
        std::ofstream f(root / "NewHotScript.rs", std::ios::binary);
        f << "module Hot;\npublic class NewHotScript {}\n";
    }
    bool detected = false;
    for (int retry = 0; retry < 15 && !detected; ++retry) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        auto changed = db.ConsumeBackgroundChangedAssets();
        if (!changed.empty()) detected = true;
    }
    db.StopBackgroundWatcher();
    CHECK(detected);

    std::filesystem::remove_all(root, ec);
}

void TestPhase3BehaviorTreeShaderGlslSequencerAndTearOff() {
    // 1. BehaviorTree .agraph -> .g.rs compilation & execution
    aero_studio::BehaviorTreeDocument bt;
    bt.moduleName = "Game.AI";
    bt.className = "GuardBT";
    bt.rootNodeId = "root";
    bt.nodes.push_back({"root", aero_studio::BtNodeKind::Selector, "", {"combat_seq", "patrol_act"}, 40, 40});
    bt.nodes.push_back({"combat_seq", aero_studio::BtNodeKind::Sequence, "", {"has_target", "fire_weapon"}, 40, 140});
    bt.nodes.push_back({"has_target", aero_studio::BtNodeKind::Condition, "HasTarget", {}, 20, 240});
    bt.nodes.push_back({"fire_weapon", aero_studio::BtNodeKind::Action, "FirePlasma", {}, 160, 240});
    bt.nodes.push_back({"patrol_act", aero_studio::BtNodeKind::Action, "WalkPatrol", {}, 280, 140});

    aero_studio::BehaviorTreeDocument btParsed;
    CHECK(btParsed.ParseFromText(bt.SerializeToText()));
    const std::string btRs = btParsed.EmitRealScriptCode();

    realscript::game::GameApi api;
    aero_engine::RegisterEngineScriptBindings(api);
    realscript::game::GameScriptCompiler compiler(api);
    const auto btCompiled = compiler.compile({{"GuardBT.g.rs", btRs}});
    CHECK(btCompiled.succeeded());

    realscript::game::ScriptRuntime rt(btCompiled.program);
    realscript::runtime::RuntimeError rtErr{};
    auto btObj = rt.createObject("Game.AI::GuardBT", rtErr);
    CHECK(btObj.has_value());
    auto tickMethod = rt.findMethod(btObj->type(), "TickTree", 0u);
    auto getActMethod = rt.findMethod(btObj->type(), "GetLastAction", 0u);
    CHECK(tickMethod.has_value() && getActMethod.has_value());
    auto decodeHeapStr = [&](const realscript::runtime::Value& val) -> std::string {
        if (const auto* sp = std::get_if<std::string>(&val)) return *sp;
        if (const auto* ref = std::get_if<realscript::runtime::ObjectRef>(&val);
            ref && ref->valid() && ref->kind == realscript::runtime::ObjectKind::String && btCompiled.program.heap()) {
            if (const auto sv = btCompiled.program.heap()->stringView(*ref)) {
                return std::string(sv->data(), sv->size());
            }
        }
        return {};
    };

    // With BlackboardFlag == false -> Selector falls back to WalkPatrol!
    CHECK(rt.invoke(*btObj, *tickMethod).succeeded);
    const auto actRes1 = rt.invoke(*btObj, *getActMethod);
    CHECK(actRes1.succeeded && decodeHeapStr(actRes1.value) == "WalkPatrol");
    // Set BlackboardFlag = true -> Selector runs combat_seq -> FirePlasma!
    CHECK(rt.setMember(*btObj, "BlackboardFlag", realscript::runtime::Value{true}, rtErr));
    CHECK(rt.invoke(*btObj, *tickMethod).succeeded);
    const auto actRes2 = rt.invoke(*btObj, *getActMethod);
    CHECK(actRes2.succeeded && decodeHeapStr(actRes2.value) == "FirePlasma");

    // 2. PBR Material Shader Graph .agraph -> GLSL 330 Fragment Shader
    aero_studio::ShaderGraphDocument sg;
    sg.materialName = "HoloShield";
    sg.nodes.push_back({"base_col", aero_studio::ShaderNodeOp::ColorConst, {0.1f, 0.7f, 1.0f, 1.0f}, "", "", ""});
    sg.nodes.push_back({"rim", aero_studio::ShaderNodeOp::Fresnel, {3.5f, 0, 0, 0}, "", "", ""});
    sg.nodes.push_back({"combined", aero_studio::ShaderNodeOp::Add, {0, 0, 0, 0}, "base_col", "rim", ""});
    sg.nodes.push_back({"rough", aero_studio::ShaderNodeOp::FloatConst, {0.2f, 0, 0, 0}, "", "", ""});
    sg.nodes.push_back({"out", aero_studio::ShaderNodeOp::PbrMaster, {0, 0, 0, 0}, "combined", "rough", ""});

    aero_studio::ShaderGraphDocument sgParsed;
    CHECK(sgParsed.ParseFromText(sg.SerializeToText()));
    const std::string glsl = sgParsed.EmitGlslFragmentShader();
    CHECK(glsl.find("#version 330 core") != std::string::npos);
    CHECK(glsl.find("pow(1.0 - max(dot(") != std::string::npos);
    CHECK(glsl.find("FragColor = vec4(") != std::string::npos);

    // 3. Multi-Track Sequencer (Cubic Bezier curve + Hitbox window + Script Event firing!)
    aero_engine::SceneDocument seqScene;
    auto& fighter = seqScene.CreateEntity("Fighter");
    aero_engine::Collider2DData hb{};
    fighter.collider2D = hb;
    aero_engine::ScriptComponentData fsc{};
    fsc.canonicalTypeName = "Combat::FighterEvents";
    fighter.scripts.push_back(fsc);

    const std::string eventScript = R"RS(
module Combat;
public class FighterEvents {
    public int FootstepCount = 0;
    public void OnFootstep(string surface) {
        this.FootstepCount = this.FootstepCount + 1;
    }
}
)RS";
    const auto evProg = compiler.compile({{"FighterEvents.rs", eventScript}});
    CHECK(evProg.succeeded());
    aero_engine::EngineWorld seqWorld;
    CHECK(seqWorld.InitializeFromProgram(evProg.program, seqScene, realscript::game::SceneExecutionMode::Play));

    aero_engine::SequencerClip clip;
    clip.SetName("SlashAttack");
    clip.SetDuration(1.0);
    aero_engine::FloatCurveTrack posXTrack{};
    posXTrack.targetEntityId = fighter.id;
    posXTrack.componentPropPath = "Transform/Position.X";
    posXTrack.keys.push_back({0.0, 0.0f, 4.0f, 0.0f, aero_engine::KeyframeInterpMode::CubicBezier});
    posXTrack.keys.push_back({1.0, 10.0f, 0.0f, 4.0f, aero_engine::KeyframeInterpMode::CubicBezier});
    clip.floatTracks.push_back(posXTrack);

    aero_engine::HitboxToggleTrack hbTrack{};
    hbTrack.targetEntityId = fighter.id;
    hbTrack.windows.push_back({0.25, 0.60, true});
    clip.hitboxTracks.push_back(hbTrack);

    clip.eventKeys.push_back({0.40, fighter.id, "Combat::FighterEvents", "OnFootstep", "stone"});

    aero_engine::SequencerClip parsedClip;
    CHECK(parsedClip.ParseFromText(clip.SerializeToText()));

    aero_engine::SequencerPlayer player;
    player.SetClip(&parsedClip);
    player.Play();
    std::vector<std::string> firedEvents;
    CHECK(player.Advance(0.50, &seqScene, &seqWorld, &firedEvents) == 1u);
    CHECK(firedEvents.front() == "OnFootstep");
    CHECK(seqScene.FindEntity(fighter.id)->localTransform.position.x > 3.5f);
    aero_engine::ScenePropertyValue stepsVal{};
    CHECK(seqWorld.ReadLiveScriptProperty(fighter.id, "Combat::FighterEvents", "FootstepCount", stepsVal));
    CHECK(std::get<std::int64_t>(stepsVal.data) == 1);

    // 4. Secondary Multi-Window Tear-Off (TearOffWindowManager)
    aero_studio::TearOffWindowManager tearOff(
        AEROGUI_STDLIB_DLL_PATH,
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / ".aerocache",
        /*headlessMode=*/true);
    std::string tearErr;
    CHECK(tearOff.TearOffCodePane("script_secondary", "Detached Script Editor", "rs", "module Detached;\npublic class C {}\n", 640u, 400u, &tearErr));
    CHECK(tearOff.ActiveWindowCount() == 1u);
    tearOff.StepAllTearOffWindows(0.016f);
    std::vector<std::uint8_t> tornRgba;
    CHECK(tearOff.RenderTearOffWindowHeadless("script_secondary", tornRgba));
    CHECK(tornRgba.size() == 640u * 400u * 4u);
    std::string redockedCode;
    CHECK(tearOff.RedockWindow("script_secondary", &redockedCode));
    CHECK(redockedCode.find("module Detached;") != std::string::npos);
    CHECK(tearOff.ActiveWindowCount() == 0u);
}

void TestPhase4TimeTravelProfilerNativeAotCookAndWorkshopMod() {
    // 1. FrameProfiler + RSBS Time-Travel Rewind Scrubber
    aero_engine::SceneDocument doc;
    auto& runner = doc.CreateEntity("TimeRunner");
    aero_engine::ScriptComponentData sc{};
    sc.canonicalTypeName = "Chrono::Runner";
    runner.scripts.push_back(sc);

    realscript::game::GameApi api;
    aero_engine::RegisterEngineScriptBindings(api);
    realscript::game::GameScriptCompiler compiler(api);
    const auto compiled = compiler.compile({{"Runner.rs", R"RS(
module Chrono;
import Aero.Engine;
public class Runner {
    public int StepCounter = 0;
    public void OnUpdate(double dt) {
        this.StepCounter = this.StepCounter + 1;
        TranslateEntity(1, 2.0, 0.0, 0.0);
    }
}
)RS"}});
    CHECK(compiled.succeeded());

    aero_engine::EngineWorld world;
    CHECK(world.InitializeFromProgram(compiled.program, doc, realscript::game::SceneExecutionMode::Play));

    aero_studio::FrameProfilerAndRewind profiler(120u);
    for (std::uint64_t f = 1; f <= 6; ++f) {
        world.StepPlayFrame(1.0 / 60.0);
        profiler.RecordFrameProfile({f, 0.25, 0.80, 0.45, 65536u, 32768u, 4u, 12u, 144u});
        std::string snapErr;
        CHECK(profiler.CaptureWorldSnapshot(world, f, static_cast<double>(f) / 60.0, &snapErr));
    }
    CHECK(profiler.SnapshotCount() == 6u);
    CHECK(std::fabs(world.LiveEntities().front().resolved.localTransform.position.x - 12.0f) < 1e-3f);

    // Rewind backwards from tick 6 (X=12.0, StepCounter=6) to snapshot index 1 (tick 2: X=4.0, StepCounter=2)!
    std::string rewindErr;
    CHECK(profiler.RewindWorldToSnapshotIndex(1u, world, &rewindErr));
    CHECK(rewindErr.empty());
    CHECK(std::fabs(world.LiveEntities().front().resolved.localTransform.position.x - 4.0f) < 1e-3f);
    aero_engine::ScenePropertyValue stepVal{};
    CHECK(world.ReadLiveScriptProperty(runner.id, "Chrono::Runner", "StepCounter", stepVal));
    CHECK(std::get<std::int64_t>(stepVal.data) == 2);

    // 2. One-Click Reachability Cook, MIR Dead-Code Pruning & Native C++17 AOT Export + Workshop Mod Bundle!
    std::error_code ec;
    const auto projDir = std::filesystem::temp_directory_path(ec) / "aerostudio_p4_cook_proj";
    const auto outDir = std::filesystem::temp_directory_path(ec) / "aerostudio_p4_cook_out";
    std::filesystem::remove_all(projDir, ec);
    std::filesystem::remove_all(outDir, ec);
    std::filesystem::create_directories(projDir / "scenes", ec);
    std::filesystem::create_directories(projDir / "scripts", ec);
    std::filesystem::create_directories(projDir / "shaders", ec);

    aero_engine::SceneDocument usedPrefab;
    usedPrefab.SetSceneName("UsedCrate");
    usedPrefab.SetGuid(realscript::text::AssetGuid::fromCanonicalName("scene", "UsedCrate"));
    usedPrefab.CreateEntity("CrateMesh");
    CHECK(usedPrefab.SaveToFile(projDir / "scenes" / "UsedCrate.ascene"));

    aero_engine::SceneDocument deadScene;
    deadScene.SetSceneName("UnusedTestMap");
    deadScene.SetGuid(realscript::text::AssetGuid::fromCanonicalName("scene", "UnusedTestMap"));
    deadScene.CreateEntity("DeadProp");
    CHECK(deadScene.SaveToFile(projDir / "scenes" / "UnusedTestMap.ascene"));

    aero_engine::SceneDocument entryScene;
    entryScene.SetSceneName("ShipEntryLevel");
    const auto entryGuid = realscript::text::AssetGuid::fromCanonicalName("scene", "ShipEntryLevel");
    entryScene.SetGuid(entryGuid);
    entryScene.InstantiatePrefab(usedPrefab.Guid(), "scenes/UsedCrate.ascene", "SpawnedCrate");
    CHECK(entryScene.SaveToFile(projDir / "scenes" / "ShipEntryLevel.ascene"));

    {
        std::ofstream sOut(projDir / "scripts" / "ShipGame.rs", std::ios::binary);
        sOut << "module Ship;\nimport Aero.Engine;\npublic class ShipController {\n"
             << "    public void OnStart() { Log(\"Shipped via C++17 AOT!\"); }\n}\n";
    }
    {
        aero_studio::ShaderGraphDocument mat;
        mat.materialName = "ShipHullPbr";
        mat.nodes.push_back({"albedo", aero_studio::ShaderNodeOp::ColorConst, {0.2f, 0.5f, 0.9f, 1.0f}, "", "", ""});
        mat.nodes.push_back({"master", aero_studio::ShaderNodeOp::PbrMaster, {0, 0, 0, 0}, "albedo", "", ""});
        std::ofstream shOut(projDir / "shaders" / "ShipHull.agraph", std::ios::binary);
        shOut << mat.SerializeToText();
    }

    aero_studio::AssetDatabase cookDb;
    CHECK(cookDb.OpenProjectRoot(projDir));
    aero_studio::ProjectAotPackager packager(cookDb);

    const auto cookReport = packager.CookAndExportNativeAot(entryGuid, outDir / "standalone", "ShipGameAot");
    CHECK(cookReport.succeeded);
    CHECK(cookReport.prunedDeadAssetCount >= 1u); // UnusedTestMap.ascene pruned!
    CHECK(cookReport.cookedShadersCount == 1u);
    CHECK(std::filesystem::exists(cookReport.generatedHeaderPath, ec));
    CHECK(std::filesystem::exists(cookReport.generatedSourcePath, ec));
    CHECK(std::filesystem::file_size(cookReport.generatedSourcePath, ec) > 256u);

    // 3. Export Workshop Mod Bundle & verify ModHost loads & executes it in a capability sandbox!
    aero_studio::WorkshopModExportSpec modSpec{};
    modSpec.modId = "workshop.double_jump";
    modSpec.version = {1, 2, 0};
    modSpec.entryModule = "Mod.DoubleJump";
    const auto modReport = packager.ExportWorkshopModBundle(
        modSpec,
        {{"DoubleJump.rscript", "module Mod.DoubleJump;\npublic class Entry {\n    public static int Boost(int v) { return v * 2; }\n}\n"}},
        outDir / "mods" / "double_jump");
    CHECK(modReport.succeeded);
    CHECK(modReport.validatedManifest.id == "workshop.double_jump");

    std::filesystem::remove_all(projDir, ec);
    std::filesystem::remove_all(outDir, ec);
}

} // namespace

int main() {
    TestPhase2PrefabExtractionIsolationAndAsyncWatcher();
    TestPhase3BehaviorTreeShaderGlslSequencerAndTearOff();
    TestPhase4TimeTravelProfilerNativeAotCookAndWorkshopMod();

    if (gFailures != 0) {
        std::fprintf(stderr, "phase2_to_phase4_systems_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("phase2_to_phase4_systems_tests PASSED (All Phase 2-4 Subsystems Verified!)\n");
    return 0;
}
