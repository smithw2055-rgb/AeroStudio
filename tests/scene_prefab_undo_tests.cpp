#include "aero_engine/world/SceneDocument.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

int gFailures = 0;

void CheckImpl(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] %s:%d: %s\n", file, line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) CheckImpl((expr), #expr, __FILE__, __LINE__)

void TestCoalescedUndoRedoAndEntitySubtreeRestore() {
    aero_engine::SceneDocument doc;
    aero_studio::EditorTransactionBus bus(std::chrono::milliseconds(1000));

    auto createRoot = std::make_unique<aero_studio::CreateEntityCommand>(doc, "ParentNode", 0);
    CHECK(bus.Commit(std::move(createRoot)));
    const std::uint64_t parentId = doc.Entities().front().id;

    auto createChild = std::make_unique<aero_studio::CreateEntityCommand>(doc, "ChildTurret", parentId);
    CHECK(bus.Commit(std::move(createChild)));
    CHECK(doc.Entities().size() == 2u);
    CHECK(bus.UndoCount() == 2u);

    // Simulate 30 rapid scrubber drag updates with the same mergeKey -> coalesced into 1 Undo transaction!
    bus.BreakCoalesceChain();
    for (int step = 1; step <= 30; ++step) {
        CHECK(bus.Commit(std::make_unique<aero_studio::SetScenePropertyCommand>(
            doc,
            parentId,
            0u,
            "Transform/Position.X",
            aero_engine::ScenePropertyValue(static_cast<double>(step) * 0.5),
            "scrub_pos_x")));
    }
    CHECK(bus.UndoCount() == 3u);
    CHECK(std::fabs(doc.FindEntity(parentId)->localTransform.position.x - 15.0f) < 1e-4f);

    // Single Undo reverts all 30 coalesced drag steps back to 0.0!
    CHECK(bus.Undo());
    CHECK(std::fabs(doc.FindEntity(parentId)->localTransform.position.x - 0.0f) < 1e-4f);
    CHECK(bus.Redo());
    CHECK(std::fabs(doc.FindEntity(parentId)->localTransform.position.x - 15.0f) < 1e-4f);

    // Delete parent subtree -> Undo restores both ParentNode and ChildTurret!
    CHECK(bus.Commit(std::make_unique<aero_studio::DeleteEntityCommand>(doc, parentId)));
    CHECK(doc.Entities().empty());
    CHECK(bus.Undo());
    CHECK(doc.Entities().size() == 2u);
}

void TestNestedPrefabOverridesRevertApplyAndTextOfpa() {
    std::error_code ec;
    const auto tempRoot = std::filesystem::temp_directory_path(ec) / "aerostudio_prefab_ofpa_test";
    std::filesystem::remove_all(tempRoot, ec);
    std::filesystem::create_directories(tempRoot / "prefabs", ec);
    std::filesystem::create_directories(tempRoot / "scenes", ec);
    std::filesystem::create_directories(tempRoot / "textures", ec);

    // Write a binary dummy .png to verify .import sidecar GUID persistence across renames
    {
        std::ofstream binOut(tempRoot / "textures" / "hero.png", std::ios::binary);
        binOut << "\x89PNG\r\n\x1a\n";
    }

    aero_engine::SceneDocument turretPrefab;
    turretPrefab.SetSceneName("TurretPrefab");
    const auto pfGuid = realscript::text::AssetGuid::fromCanonicalName("prefab", "TurretPrefab");
    turretPrefab.SetGuid(pfGuid);
    auto& baseEnt = turretPrefab.CreateEntity("TurretBase");
    baseEnt.localTransform.position = {0.0f, 1.0f, 0.0f};
    aero_engine::MeshRenderer3D mr{};
    mr.metallic = 0.2f;
    baseEnt.mesh3D = mr;
    CHECK(turretPrefab.SaveToFile(tempRoot / "prefabs" / "Turret.ascene"));

    aero_engine::SceneDocument levelDoc;
    levelDoc.SetSceneName("ArenaLevel");
    auto& inst = levelDoc.InstantiatePrefab(pfGuid, "prefabs/Turret.ascene", "BossTurret");
    const std::uint64_t instId = inst.id;
    CHECK(levelDoc.SetPrefabOverride(instId, baseEnt.id, "MeshRenderer3D/Metallic", aero_engine::ScenePropertyValue(0.85)));
    CHECK(levelDoc.SaveToFile(tempRoot / "scenes" / "Arena.ascene"));

    // Scan AssetDatabase & check reverse reference impact warning!
    aero_studio::AssetDatabase db;
    CHECK(db.OpenProjectRoot(tempRoot));
    const auto* texRec = db.FindByRelativePath("textures/hero.png");
    CHECK(texRec != nullptr);
    const auto originalTexGuid = texRec ? texRec->guid : realscript::text::AssetGuid{};
    CHECK(originalTexGuid.valid());

    // Move hero.png -> sprites/hero_renamed.png and verify 128-bit AssetGuid is 100% preserved!
    CHECK(db.MoveAsset("textures/hero.png", "sprites/hero_renamed.png"));
    const auto* movedRec = db.FindByRelativePath("sprites/hero_renamed.png");
    CHECK(movedRec != nullptr && movedRec->guid == originalTexGuid);

    // Deleting Turret.ascene should warn that scenes/Arena.ascene references it!
    const auto impact = db.AnalyzeDeleteImpact(pfGuid);
    CHECK(!impact.SafeToDelete());
    CHECK(!impact.referencingAssetPaths.empty() && impact.referencingAssetPaths.front() == "scenes/Arena.ascene");

    // Flatten levelDoc and verify nested prefab override applied + marked in overriddenPaths
    const auto flattened = levelDoc.Flatten(db.MakePrefabResolver());
    CHECK(flattened.size() == 2u); // anchor + expanded TurretBase
    CHECK(std::fabs(flattened[1].resolved.mesh3D->metallic - 0.85f) < 1e-4f);
    CHECK(flattened[1].overriddenPaths.count("MeshRenderer3D/Metallic") == 1u);

    // ApplyOverridesToPrefab pushes 0.85 metallic into TurretPrefab and clears instance overrides
    CHECK(levelDoc.ApplyOverridesToPrefab(instId, turretPrefab));
    CHECK(std::fabs(turretPrefab.FindEntity(baseEnt.id)->mesh3D->metallic - 0.85f) < 1e-4f);
    CHECK(levelDoc.FindEntity(instId)->prefabInstance->overrides.empty());

    // Verify Text-OFPA directory sharding round-trip
    const auto shardedDir = tempRoot / "sharded_arena";
    CHECK(levelDoc.SaveShardedDirectory(shardedDir));
    aero_engine::SceneDocument reloadedSharded;
    CHECK(reloadedSharded.LoadShardedDirectory(shardedDir));
    CHECK(reloadedSharded.Entities().size() == levelDoc.Entities().size());
    CHECK(reloadedSharded.Guid() == levelDoc.Guid());

    std::filesystem::remove_all(tempRoot, ec);
}

} // namespace

int main() {
    TestCoalescedUndoRedoAndEntitySubtreeRestore();
    TestNestedPrefabOverridesRevertApplyAndTextOfpa();

    if (gFailures != 0) {
        std::fprintf(stderr, "scene_prefab_undo_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("scene_prefab_undo_tests PASSED\n");
    return 0;
}
