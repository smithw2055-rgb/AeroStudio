#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/core/AutoSaveService.hpp"
#include "aero_studio/core/EditorDragDropService.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/core/ProjectValidator.hpp"
#include "aero_studio/editors/TileSetDocument.hpp"
#include "aero_studio/lang/EngineScriptSdkManifest.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "realscript/game/GameScriptCompiler.h"

#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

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

std::filesystem::path MakeTempWorkspace(const char* name) {
    static TempRootCleanup cleanup{
        std::filesystem::temp_directory_path() /
        ("aerostudio_foundation_" + std::to_string(CurrentProcessIdForTests()))};
    static std::atomic<std::uint64_t> seq{0};
    auto p = cleanup.root / (std::to_string(++seq) + "_" + name);
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p;
}

void WriteText(const std::filesystem::path& p, std::string_view txt) {
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary);
    out.write(txt.data(), static_cast<std::streamsize>(txt.size()));
}

int TestTransactionBusAndSelectionSet() {
    using namespace aero_studio;

    EditorTransactionBus bus;
    std::string doc = "v0";
    CHECK_TRUE(bus.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Edit v1", "v0", "v1", [&](const std::string& s) { doc = s; }, "prop_drag")));
    CHECK_TRUE(bus.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Edit v2", "v1", "v2", [&](const std::string& s) { doc = s; }, "prop_drag")));
    // Coalesced into 1 entry
    CHECK_TRUE(bus.UndoCount() == 1u);
    CHECK_TRUE(doc == "v2");

    bus.BreakCoalesceChain();
    CHECK_TRUE(bus.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Edit v3", "v2", "v3", [&](const std::string& s) { doc = s; }, "prop_drag")));
    CHECK_TRUE(bus.UndoCount() == 2u);
    CHECK_TRUE(doc == "v3");

    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(doc == "v2");
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(doc == "v0");
    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(doc == "v2");
    CHECK_TRUE(bus.JumpToHistoryCount(2u));
    CHECK_TRUE(doc == "v3");

    SelectionSet sel;
    sel.SelectSingle(10u);
    CHECK_TRUE(sel.Primary() == 10u && sel.Count() == 1u);
    sel.Toggle(20u);
    CHECK_TRUE(sel.Count() == 2u && sel.Contains(20u));
    sel.SelectRange(10u, 40u, {10u, 20u, 30u, 40u, 50u}, false);
    CHECK_TRUE(sel.Count() == 4u && sel.Contains(30u) && !sel.Contains(50u));
    return 0;
}

int TestSchemaRegistryAndSchemaDocumentModel() {
    using namespace aero_studio;
    using namespace aero_studio::bridge;

    EditorTransactionBus bus;
    ComponentSchemaRegistry reg;
    CHECK_TRUE(reg.FindSchema("Transform") != nullptr);

    const char* customSchemaJson = R"JSON({
      "schemas": [
        {
          "typeId": "UIViewModel",
          "displayName": "UI ViewModel",
          "category": "UI",
          "fields": [
            { "path": "Mode", "label": "Mode", "kind": "Enum", "default": "HUD", "enumOptions": ["HUD", "Modal"] },
            { "path": "ModalDim", "label": "Modal Dim", "kind": "Float", "default": "0.65", "visibleWhen": "Mode==Modal" }
          ]
        }
      ]
    })JSON";
    std::string jsonErr;
    CHECK_TRUE(reg.RegisterSchemasFromJson(customSchemaJson, &jsonErr) == 1u);
    CHECK_TRUE(ComponentSchemaRegistry::EvaluateVisibleWhen("Mode==Modal", {{"Mode", "Modal"}}));
    CHECK_TRUE(!ComponentSchemaRegistry::EvaluateVisibleWhen("Mode==Modal", {{"Mode", "HUD"}}));

    SchemaDocumentModel doc(bus, reg);
    const std::uint64_t n1 = doc.CreateNode("HeaderPanel", 0u);
    const std::uint64_t n2 = doc.CreateNode("FooterPanel", 0u);
    const std::uint64_t child = doc.CreateNode("ActionBtn", n1);
    CHECK_TRUE(n1 != 0u && n2 != 0u && child != 0u);
    // Reject reparenting parent under its own descendant
    CHECK_TRUE(!doc.ReparentNode(n1, child));

    CHECK_TRUE(doc.AddComponentCard(n1, "UIViewModel"));
    CHECK_TRUE(doc.AddComponentCard(n2, "UIViewModel"));
    CHECK_TRUE(doc.ApplyPropertyMutation(n1, "UIViewModel", "Mode", "HUD"));
    CHECK_TRUE(doc.ApplyPropertyMutation(n2, "UIViewModel", "Mode", "Modal"));

    std::vector<PropertyCardSchema> multiCards;
    CHECK_TRUE(doc.GetMultiNodePropertySchema({n1, n2}, multiCards));
    bool sawMixedMode = false;
    for (const auto& c : multiCards) {
        if (c.cardId == "UIViewModel") {
            for (const auto& f : c.fields) {
                if (f.path == "Mode" && f.isMixed) sawMixedMode = true;
            }
        }
    }
    CHECK_TRUE(sawMixedMode);

    // Multi-node batch mutation resolves Mixed state in 1 Undo step
    bus.BreakCoalesceChain();
    const std::size_t undoBefore = bus.UndoCount();
    CHECK_TRUE(doc.ApplyMultiPropertyMutation({n1, n2}, "UIViewModel", "Mode", "Modal"));
    CHECK_TRUE(bus.UndoCount() == undoBefore + 1u);
    CHECK_TRUE(doc.GetPropertyValue(n1, "UIViewModel", "Mode") == "Modal");
    CHECK_TRUE(doc.GetPropertyValue(n2, "UIViewModel", "Mode") == "Modal");

    // Round-trip text & OFPA shards
    const std::size_t expectedNodes = doc.NodeCount();
    CHECK_TRUE(expectedNodes >= 3u);
    const std::string serialized = doc.SerializeToText();
    SchemaDocumentModel roundTrip(bus, reg);
    CHECK_TRUE(roundTrip.ParseFromText(serialized));
    CHECK_TRUE(roundTrip.NodeCount() == expectedNodes);
    CHECK_TRUE(roundTrip.GetPropertyValue(n1, "UIViewModel", "Mode") == "Modal");

    const auto shardDir = MakeTempWorkspace("ofpa_shards");
    CHECK_TRUE(doc.SaveShardedDirectory(shardDir));
    SchemaDocumentModel fromShards(bus, reg);
    CHECK_TRUE(fromShards.LoadShardedDirectory(shardDir));
    CHECK_TRUE(fromShards.GetPropertyValue(n1, "UIViewModel", "Mode") == "Modal");

    // M4.4 Text-OFPA Collaboration: per-entity dirty tracking, .aent.lock, teammate shard discovery & 3-Way Merge
    {
        CHECK_TRUE(!fromShards.IsNodeModifiedSinceBaseline(n1));
        CHECK_TRUE(fromShards.SetPropertyDirectWithoutUndo(n1, "UIViewModel", "TitleText", "EditedByLocalDev"));
        CHECK_TRUE(fromShards.IsNodeModifiedSinceBaseline(n1));
        const auto baselineDiffs = fromShards.ComputeDiffAgainstBaseline();
        CHECK_TRUE(baselineDiffs.size() == 1u);
        CHECK_TRUE(SchemaDocumentModel::FormatDiffSummaryText(baselineDiffs).find("UIViewModel.TitleText") != std::string::npos);

        // Persist shard lock sidecar and auto-discover teammate-added .aent shard
        fromShards.SetShardLockOwner(n1, "Alice", shardDir);
        CHECK_TRUE(fromShards.SaveShardedDirectory(shardDir));
        WriteText(
            shardDir / "entities/00000099.aent",
            "@aero-scene version=2 name=\"TeammateShard\"\n\n"
            "[entity id=99]\n"
            "name=\"TeammateTower\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Animator3D\"\n"
            "prop.Animator3D.ClipName=\"Idle\"\n");

        SchemaDocumentModel reloadedOfpa(bus, reg);
        CHECK_TRUE(reloadedOfpa.LoadShardedDirectory(shardDir));
        CHECK_TRUE(reloadedOfpa.NodeExists(99u));
        CHECK_TRUE(reloadedOfpa.GetPropertyValue(99u, "Animator3D", "ClipName") == "Idle");
        CHECK_TRUE(reloadedOfpa.GetShardLockOwner(n1) == "Alice");

        // Property-level 3-Way Merge: non-conflicting edits on same & different entities merge cleanly!
        EditorTransactionBus mBus;
        SchemaDocumentModel ours(mBus, reg);
        SchemaDocumentModel theirs(mBus, reg);
        SchemaDocumentModel merged(mBus, reg);
        CHECK_TRUE(ours.ParseFromText(reloadedOfpa.SerializeToText()));
        CHECK_TRUE(theirs.ParseFromText(reloadedOfpa.SerializeToText()));

        CHECK_TRUE(ours.SetPropertyDirectWithoutUndo(n1, "UIViewModel", "ModalDim", "0.85"));
        CHECK_TRUE(theirs.SetPropertyDirectWithoutUndo(n1, "UIViewModel", "TitleText", "MergedTitle"));
        const std::uint64_t theirNewId = theirs.CreateNode("TheirSpawnPoint", 0u);
        std::vector<SceneMergeConflict> conflicts;
        CHECK_TRUE(SchemaDocumentModel::ThreeWayMerge(reloadedOfpa, ours, theirs, merged, conflicts));
        CHECK_TRUE(conflicts.empty());
        CHECK_TRUE(merged.GetPropertyValue(n1, "UIViewModel", "ModalDim") == "0.85");
        CHECK_TRUE(merged.GetPropertyValue(n1, "UIViewModel", "TitleText") == "MergedTitle");
        CHECK_TRUE(merged.NodeExists(theirNewId));

        // Conflicting edits to the exact same property produce a structured SceneMergeConflict
        CHECK_TRUE(theirs.SetPropertyDirectWithoutUndo(n1, "UIViewModel", "ModalDim", "0.25"));
        CHECK_TRUE(!SchemaDocumentModel::ThreeWayMerge(reloadedOfpa, ours, theirs, merged, conflicts));
        CHECK_TRUE(conflicts.size() == 1u && conflicts[0].propertyPath == "UIViewModel.ModalDim");
    }

    // Incremental Undo/Redo verification (CreateNode, ReparentNode, RemoveComponentCard, DeleteNode)
    {
        EditorTransactionBus incBus;
        SchemaDocumentModel incDoc(incBus, reg);
        const std::size_t baseCount = incDoc.NodeCount();
        const std::uint64_t rId = incDoc.CreateNode("RootEnt", 0u);
        const std::uint64_t cId = incDoc.CreateNode("ChildEnt", 0u);
        CHECK_TRUE(incDoc.NodeCount() == baseCount + 2u);
        CHECK_TRUE(incDoc.ReparentNode(cId, rId));
        CHECK_TRUE(incDoc.AddComponentCard(cId, "UIViewModel"));
        incBus.BreakCoalesceChain();
        CHECK_TRUE(incDoc.ApplyPropertyMutation(cId, "UIViewModel", "ModalDim", "0.90"));
        CHECK_TRUE(incDoc.GetPropertyValue(cId, "UIViewModel", "ModalDim") == "0.90");
        CHECK_TRUE(incBus.Undo());
        CHECK_TRUE(incDoc.GetPropertyValue(cId, "UIViewModel", "ModalDim") == "0.65");
        CHECK_TRUE(incBus.Redo());
        CHECK_TRUE(incDoc.GetPropertyValue(cId, "UIViewModel", "ModalDim") == "0.90");

        CHECK_TRUE(incDoc.DeleteNode(rId));
        CHECK_TRUE(incDoc.NodeCount() == baseCount);
        CHECK_TRUE(incBus.Undo());
        CHECK_TRUE(incDoc.NodeCount() == baseCount + 2u);
        CHECK_TRUE(incDoc.GetPropertyValue(cId, "UIViewModel", "ModalDim") == "0.90");
    }

    // .ascene v2 lossless preservation of blob.Tilemap2D.Cells, unique_name, script.begin, and prefab overrides
    {
        const std::string v2Sample =
            "ascene version=2 name=\"V2Preserve\" guid=11111111-1111-4000-8000-000000000001\n\n"
            "[entity id=5 name=\"MapNode\" parent=0 active=true locked=false]\n"
            "unique_name=\"LevelMap\"\n"
            "prefab.guid=22222222-2222-4000-8000-000000000002\n"
            "prefab.path=\"prefabs/TileChunk.ascene\"\n"
            "prefab.override.1/Transform/Position.X=4.0\n"
            "card.add=\"Tilemap2D\"\n"
            "prop.Tilemap2D.Width=16\n"
            "blob.Tilemap2D.Cells=\"rle64:AAAAAQAAAAc=\"\n"
            "script.begin=\"Platformer::Player2D\",true\n"
            "script.prop.MoveSpeed=6.5\n"
            "script.end\n";
        SchemaDocumentModel v2Doc(bus, reg);
        CHECK_TRUE(v2Doc.ParseFromText(v2Sample));
        const std::string reemitted = v2Doc.SerializeToText();
        CHECK_TRUE(reemitted.find("unique_name=\"LevelMap\"") != std::string::npos);
        CHECK_TRUE(reemitted.find("blob.Tilemap2D.Cells=\"rle64:AAAAAQAAAAc=\"") != std::string::npos);
        CHECK_TRUE(reemitted.find("script.begin=\"Platformer::Player2D\"") != std::string::npos);
        CHECK_TRUE(reemitted.find("prefab.override.1/Transform/Position.X=4.0") != std::string::npos);
    }

    // TilemapGrid parent + TilemapLayer child entities + MoveNode sibling reorder with Undo/Redo
    {
        EditorTransactionBus gridBus;
        SchemaDocumentModel gridDoc(gridBus, reg);
        const std::uint64_t gridId = gridDoc.CreateNode("MapGrid", 0u);
        CHECK_TRUE(gridDoc.AddComponentCard(gridId, "TilemapGrid"));
        CHECK_TRUE(gridDoc.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "Width", "12"));
        const std::uint64_t l1 = gridDoc.CreateNode("LayerBg", gridId);
        CHECK_TRUE(gridDoc.AddComponentCard(l1, "TilemapLayer"));
        const std::uint64_t l2 = gridDoc.CreateNode("LayerCol", gridId);
        CHECK_TRUE(gridDoc.AddComponentCard(l2, "TilemapLayer"));
        CHECK_TRUE(gridDoc.SetPropertyDirectWithoutUndo(l2, "TilemapLayer", "Cells", "rle64:AAAAAQAAAAc="));

        const std::string saved = gridDoc.SerializeToText();
        CHECK_TRUE(saved.find("card.add=\"TilemapGrid\"") != std::string::npos);
        CHECK_TRUE(saved.find("card.add=\"TilemapLayer\"") != std::string::npos);
        CHECK_TRUE(saved.find("blob.TilemapLayer.Cells=\"rle64:AAAAAQAAAAc=\"") != std::string::npos);

        // Move l2 above l1 (index 0 is UiRootStage, index 1 is MapGrid)
        CHECK_TRUE(gridDoc.MoveNode(l2, gridId, l1, 0u));
        std::vector<SchemaTreeNode> tree;
        gridDoc.EnumerateTreeNodes(tree);
        CHECK_TRUE(tree.size() == 4u && tree[2].nodeId == l2 && tree[3].nodeId == l1);
        CHECK_TRUE(gridBus.Undo());
        gridDoc.EnumerateTreeNodes(tree);
        CHECK_TRUE(tree.size() == 4u && tree[2].nodeId == l1 && tree[3].nodeId == l2);
    }
    CHECK_TRUE(fromShards.NodeCount() == expectedNodes);
    return 0;
}

int TestAssetDatabaseAutoSaveAndValidator() {
    using namespace aero_studio;
    using namespace aero_studio::bridge;

    const auto ws = MakeTempWorkspace("asset_autosave_validator");
    ProjectSettings settings{};
    settings.projectName = "FoundationTest";
    settings.startupXamlPath = "ui/Main.xaml";
    settings.startupScenePath = "scenes/Stage.ascene";
    settings.buildRoots = {"ui/Main.xaml"};
    CHECK_TRUE(settings.SaveToFile(ws / "project.aeroproj"));

    AssetDatabase db;
    CHECK_TRUE(db.OpenProjectRoot(ws));

    realscript::text::AssetGuid xamlGuid{};
    realscript::text::AssetGuid sceneGuid{};
    CHECK_TRUE(db.CreateNewAsset(AssetKind::Xaml, "ui/Main.xaml", {}, &xamlGuid));
    CHECK_TRUE(db.CreateNewAsset(AssetKind::Scene, "scenes/Stage.ascene", {}, &sceneGuid));
    CHECK_TRUE(xamlGuid.valid() && sceneGuid.valid());

    // Reference tracking & GUID preservation across MoveAsset
    WriteText(ws / "scenes/Stage.ascene",
              "@aero-scene guid=" + sceneGuid.toString() + " name=\"Stage\"\n"
              "[entity id=1]\n"
              "name=\"HudHost\"\n"
              "prop.UI.XamlPath=\"ui/Main.xaml\"\n"
              "xaml.guid=\"" + xamlGuid.toString() + "\"\n");
    db.ScanWorkspace();
    const auto impact = db.AnalyzeDeleteImpact(xamlGuid);
    CHECK_TRUE(!impact.SafeToDelete());

    CHECK_TRUE(!db.AnalyzeDeleteImpact(sceneGuid).SafeToDelete());
    const auto sceneRefs = db.GetAssetReferenceReport(sceneGuid);
    CHECK_TRUE(sceneRefs.incomingReferencers.size() == 1u);
    CHECK_TRUE(sceneRefs.incomingReferencers.front().relativePath == "project.aeroproj");
    EditorTransactionBus moves;
    CHECK_TRUE(moves.Commit(std::make_unique<MoveAssetCommand>(db, "ui/Main.xaml", "ui/RenamedMain.xaml")));
    ProjectSettings afterMove{};
    CHECK_TRUE(afterMove.LoadFromFile(ws / "project.aeroproj"));
    CHECK_TRUE(afterMove.startupXamlPath == "ui/RenamedMain.xaml");
    CHECK_TRUE(afterMove.buildRoots == std::vector<std::string>{"ui/RenamedMain.xaml"});
    const auto revisionBeforeCollision = moves.Revision();
    WriteText(ws / "ui/Main.xaml", "<Grid/>");
    CHECK_TRUE(!moves.Undo());
    CHECK_TRUE(moves.Revision() == revisionBeforeCollision && moves.UndoCount() == 1u && !moves.CanRedo());
    std::filesystem::remove(ws / "ui/Main.xaml");
    CHECK_TRUE(moves.Undo());
    CHECK_TRUE(afterMove.LoadFromFile(ws / "project.aeroproj"));
    CHECK_TRUE(afterMove.startupXamlPath == "ui/Main.xaml");
    CHECK_TRUE(afterMove.buildRoots == settings.buildRoots);
    CHECK_TRUE(moves.Redo());
    const auto* movedRec = db.FindByRelativePath("ui/RenamedMain.xaml");
    CHECK_TRUE(movedRec != nullptr && movedRec->guid == xamlGuid);

    // Document Isolation stack
    std::string isoText;
    CHECK_TRUE(db.EnterDocumentIsolation("MAIN_DOC_V1", sceneGuid, isoText));
    CHECK_TRUE(db.IsInPrefabIsolation());
    std::string restoredMain;
    CHECK_TRUE(db.ExitDocumentIsolation(isoText, false, restoredMain));
    CHECK_TRUE(!db.IsInPrefabIsolation() && restoredMain == "MAIN_DOC_V1");

    // AutoSave crash simulation & recovery
    {
        AutoSaveService autoSave;
        auto cand0 = autoSave.BeginSession(ws, "scenes/Stage.ascene", 1u, 0u);
        CHECK_TRUE(!cand0.hasPendingRecovery);
        std::filesystem::path snapPath;
        CHECK_TRUE(autoSave.SaveSnapshotNow("RECOVERED_DOC_PAYLOAD", 2u, &snapPath));
        CHECK_TRUE(std::filesystem::exists(snapPath));
        autoSave.SetSimulateCrashOnShutdown(true);
        autoSave.ShutdownCleanly();
    }
    {
        AutoSaveService autoSave2;
        auto cand = autoSave2.BeginSession(ws, "scenes/Stage.ascene", 1u, 0u);
        CHECK_TRUE(cand.hasPendingRecovery && cand.staleLockDetected);
        std::string recovered;
        CHECK_TRUE(autoSave2.RecoverSnapshotText(recovered));
        CHECK_TRUE(recovered == "RECOVERED_DOC_PAYLOAD");
        autoSave2.ShutdownCleanly();
    }

    // ProjectValidator detects broken startupXamlPath (ui/Main.xaml was moved to ui/RenamedMain.xaml)
    ProjectValidator validator;
    const auto report = validator.Validate(db, settings);
    CHECK_TRUE(!report.issues.empty());
    return 0;
}

int TestProjectCapabilitiesAndStartupDefaults() {
    using namespace aero_studio;

    // 1. Default ProjectSettings leaves startupXamlPath & startupScenePath empty
    {
        ProjectSettings defaults{};
        CHECK_TRUE(defaults.startupXamlPath.empty());
        CHECK_TRUE(defaults.startupScenePath.empty());
    }

    // 2. 2D .aeroproj omitting startupXamlPath validates with 0 errors (TEST_READY #6)
    {
        const auto ws2d = MakeTempWorkspace("caps_2d_defaults");
        ProjectSettings s2d{};
        const std::string json2d =
            R"({"format":"aeroproj-v1","projectName":"Plat2D","defaultRenderMode":"2D","startupScenePath":"scenes/Level1.ascene"})";
        std::string err;
        CHECK_TRUE(s2d.ParseFromJson(json2d, &err));
        CHECK_TRUE(s2d.startupXamlPath.empty());
        CHECK_TRUE(s2d.HasCapability("scene2d"));
        CHECK_TRUE(!s2d.HasCapability("scene3d"));
        CHECK_TRUE(s2d.CapabilitiesSummary() == "scene2d,ui,motion,script");

        AssetDatabase db2d;
        CHECK_TRUE(db2d.OpenProjectRoot(ws2d));
        CHECK_TRUE(db2d.CreateNewAsset(AssetKind::Scene, "scenes/Level1.ascene", "2d"));
        db2d.ScanWorkspace();
        ProjectValidator val;
        const auto rep = val.Validate(db2d, s2d);
        CHECK_TRUE(rep.errorCount == 0u);
    }

    // 3. UI .aeroproj omitting startupScenePath validates with 0 errors and infers UI+Motion+Script
    {
        const auto wsUi = MakeTempWorkspace("caps_ui_defaults");
        ProjectSettings sUi{};
        const std::string jsonUi =
            R"({"format":"aeroproj-v2","projectName":"UiOnly","defaultRenderMode":"UI","startupXamlPath":"ui/Hud.xaml"})";
        CHECK_TRUE(sUi.ParseFromJson(jsonUi));
        CHECK_TRUE(sUi.startupScenePath.empty());
        CHECK_TRUE(sUi.CapabilitiesSummary() == "ui,motion,script");

        AssetDatabase dbUi;
        CHECK_TRUE(dbUi.OpenProjectRoot(wsUi));
        CHECK_TRUE(dbUi.CreateNewAsset(AssetKind::Xaml, "ui/Hud.xaml", "usercontrol"));
        dbUi.ScanWorkspace();
        ProjectValidator val;
        const auto rep = val.Validate(dbUi, sUi);
        CHECK_TRUE(rep.errorCount == 0u);
    }

    // 4. Explicit capabilities round-trip, unknown token ignoring, and empty fallback inference
    {
        ProjectSettings sRound{};
        sRound.projectName = "CapRound";
        sRound.defaultRenderMode = "2D";
        sRound.capabilities = {"scene2d", "ui", "script"};
        const std::string dumped = sRound.SerializeToJson();
        ProjectSettings sLoaded{};
        CHECK_TRUE(sLoaded.ParseFromJson(dumped));
        CHECK_TRUE(sLoaded.CapabilitiesSummary() == "scene2d,ui,script");

        ProjectSettings invalidRoots{};
        CHECK_TRUE(!invalidRoots.ParseFromJson(R"({"buildRoots":["../other/scene.ascene"]})"));
        CHECK_TRUE(!invalidRoots.ParseFromJson(R"({"buildRoots":"scenes/wrong.ascene"})"));

        ProjectSettings sUnknown{};
        CHECK_TRUE(sUnknown.ParseFromJson(R"({"defaultRenderMode":"UI","capabilities":["ui","vr_experimental"]})"));
        CHECK_TRUE(sUnknown.EffectiveCapabilities() == std::vector<std::string>({"ui"}));
        CHECK_TRUE(sUnknown.CapabilitiesSummary() == "ui");
        CHECK_TRUE(sUnknown.HasCapability("ui") && !sUnknown.HasCapability("scene3d"));

        ProjectSettings sEmpty{};
        CHECK_TRUE(sEmpty.ParseFromJson(R"({"defaultRenderMode":"3D","capabilities":[]})"));
        CHECK_TRUE(sEmpty.CapabilitiesSummary() == "scene3d,scene2d,ui,motion,script");
    }

    // 5. UTF-8 BOM .aeroproj file loading (M4 R2 Challenger Finding 3)
    {
        const auto wsBom = MakeTempWorkspace("caps_utf8_bom");
        const std::filesystem::path bomProj = wsBom / "project.aeroproj";
        {
            std::ofstream out(bomProj, std::ios::binary);
            const unsigned char bom[3] = {0xEFu, 0xBBu, 0xBFu};
            out.write(reinterpret_cast<const char*>(bom), 3);
            out << R"({"format":"aeroproj-v2","projectName":"BomProject","defaultRenderMode":"UI","capabilities":["ui","motion","script"],"startupXamlPath":"ui/Main.xaml"})";
        }
        ProjectSettings sBom{};
        std::string bomErr;
        CHECK_TRUE(sBom.LoadFromFile(bomProj, &bomErr));
        CHECK_TRUE(sBom.projectName == "BomProject");
        CHECK_TRUE(sBom.CapabilitiesSummary() == "ui,motion,script");
    }

    return 0;
}

int TestStudio3DSchemaParityAndAction3DTemplate() {
    using namespace aero_studio;
    using namespace aero_studio::bridge;

    EditorTransactionBus bus;
    ComponentSchemaRegistry reg;

    auto hasField = [&](std::string_view typeId, std::string_view fieldPath) -> bool {
        const auto* schema = reg.FindSchema(typeId);
        if (!schema) return false;
        for (const auto& f : schema->fields) {
            if (f.path == fieldPath) return true;
        }
        return false;
    };

    // 1. Verify Wave 1/2 3D Schema fields & ParticleEmitter3D registration
    CHECK_TRUE(hasField("SequencerPlayer", "PlayOnStart"));
    CHECK_TRUE(hasField("RigidBody3D", "LinearDamping"));
    CHECK_TRUE(hasField("RigidBody3D", "Restitution"));
    CHECK_TRUE(hasField("RigidBody3D", "Friction"));
    CHECK_TRUE(hasField("Collider3D", "Shape"));
    CHECK_TRUE(hasField("Collider3D", "LayerMask"));
    CHECK_TRUE(hasField("WorldEnvironment", "SkyTop"));
    CHECK_TRUE(hasField("WorldEnvironment", "SkyHorizon"));
    CHECK_TRUE(hasField("WorldEnvironment", "GroundColor"));
    CHECK_TRUE(hasField("WorldEnvironment", "FogDensity"));
    CHECK_TRUE(hasField("WorldEnvironment", "FogColor"));
    CHECK_TRUE(hasField("PointLight3D", "CastShadows"));
    CHECK_TRUE(hasField("AudioSource", "Spatial3D"));
    CHECK_TRUE(hasField("AudioSource", "MaxDistance"));
    CHECK_TRUE(hasField("UiDocumentMount", "DepthOcclude"));
    CHECK_TRUE(hasField("NavAgent3D", "AutoRepath"));
    CHECK_TRUE(hasField("CameraComponent", "FollowTargetId"));
    CHECK_TRUE(hasField("CameraComponent", "ArmLength"));
    CHECK_TRUE(hasField("CameraComponent", "SocketOffset"));
    CHECK_TRUE(hasField("CameraComponent", "SpringCollision"));
    CHECK_TRUE(hasField("CameraComponent", "PositionSmoothing"));

    for (const char* pf : {
             "StartColor", "EndColor", "EmissionRate", "Lifetime", "Speed",
             "SpreadDeg", "StartSize", "EndSize", "GravityY", "WorldSpace", "Emitting"}) {
        CHECK_TRUE(hasField("ParticleEmitter3D", pf));
    }

    // 2. Verify .ascene v2 round-trip for ParticleEmitter3D, SpringArm Camera, Collider3D Shape & legacy SequencerPlayer.Playing
    {
        SchemaDocumentModel doc(bus, reg);
        const std::uint64_t heroId = doc.CreateNode("VanguardHero", 0u);
        const std::uint64_t camId = doc.CreateNode("SpringCam3D", 0u);
        CHECK_TRUE(doc.AddComponentCard(heroId, "Collider3D"));
        CHECK_TRUE(doc.ApplyPropertyMutation(heroId, "Collider3D", "Shape", "Capsule"));
        CHECK_TRUE(doc.ApplyPropertyMutation(heroId, "Collider3D", "LayerMask", "3"));
        CHECK_TRUE(doc.AddComponentCard(heroId, "ParticleEmitter3D"));
        CHECK_TRUE(doc.ApplyPropertyMutation(heroId, "ParticleEmitter3D", "EmissionRate", "48.0"));
        CHECK_TRUE(doc.ApplyPropertyMutation(heroId, "ParticleEmitter3D", "SpreadDeg", "25.0"));
        CHECK_TRUE(doc.AddComponentCard(camId, "CameraComponent"));
        CHECK_TRUE(doc.ApplyPropertyMutation(camId, "CameraComponent", "FollowTargetId", std::to_string(heroId)));
        CHECK_TRUE(doc.ApplyPropertyMutation(camId, "CameraComponent", "ArmLength", "6.25"));

        const std::string text = doc.SerializeToText();
        SchemaDocumentModel reloaded(bus, reg);
        CHECK_TRUE(reloaded.ParseFromText(text));
        CHECK_TRUE(reloaded.GetPropertyValue(heroId, "Collider3D", "Shape") == "Capsule");
        CHECK_TRUE(reloaded.GetPropertyValue(heroId, "ParticleEmitter3D", "EmissionRate") == "48.0");
        CHECK_TRUE(reloaded.GetPropertyValue(camId, "CameraComponent", "ArmLength") == "6.25");

        const char* legacySeqScene =
            "@aero-scene version=2 name=\"LegacySeq\"\n\n"
            "[entity id=7]\n"
            "name=\"Director\"\n"
            "card.order=\"Transform,SequencerPlayer\"\n"
            "prop.SequencerPlayer.ClipPath=\"animations/Intro.aseq\"\n"
            "prop.SequencerPlayer.Playing=true\n";
        SchemaDocumentModel seqDoc(bus, reg);
        CHECK_TRUE(seqDoc.ParseFromText(legacySeqScene));
        CHECK_TRUE(seqDoc.GetPropertyValue(7u, "SequencerPlayer", "PlayOnStart") == "true");
    }

    // 3. Verify ProjectSettings physicsBackend3D + mouseButtons JSON round-trip
    {
        ProjectSettings ps3d{};
        ps3d.projectName = "Sentinel3D";
        ps3d.defaultRenderMode = "3D";
        ps3d.physicsBackend3D = "Jolt";
        InputActionBinding shoot{};
        shoot.actionName = "Shoot";
        shoot.keys = {"J"};
        shoot.mouseButtons = {"Left"};
        ps3d.inputActions.push_back(shoot);

        const std::string dumped = ps3d.SerializeToJson();
        ProjectSettings loaded3d{};
        std::string parseErr;
        CHECK_TRUE(loaded3d.ParseFromJson(dumped, &parseErr));
        CHECK_TRUE(loaded3d.physicsBackend3D == "Jolt");
        CHECK_TRUE(loaded3d.inputActions.size() == 1u);
        CHECK_TRUE(!loaded3d.inputActions[0].mouseButtons.empty());
        CHECK_TRUE(loaded3d.inputActions[0].mouseButtons[0] == "Left");
    }

    // Blank is a true game scene, not a copy of the UI App starter.
    {
        const auto wsTpl = MakeTempWorkspace("blank_2d_template");
        ProjectHubService hub(wsTpl / "hub_data");
        const auto projDir = wsTpl / "Blank2D";
        std::filesystem::path manifest;
        std::string error;
        CHECK_TRUE(hub.CreateProjectFromTemplate(projDir, "Blank2D", TemplateKind::Blank, &manifest, &error));
        ProjectSettings settings{};
        CHECK_TRUE(settings.LoadFromFile(manifest, &error));
        CHECK_TRUE(settings.defaultRenderMode == "2D");
        CHECK_TRUE(settings.HasCapability("scene2d"));
        CHECK_TRUE(settings.startupXamlPath.empty());
        SchemaDocumentModel emptyScene(bus, reg);
        CHECK_TRUE(emptyScene.LoadFromFile(projDir / settings.startupScenePath, &error));
        CHECK_TRUE(emptyScene.NodeCount() == 0u);
        CHECK_TRUE(!std::filesystem::exists(projDir / "ui/MainHud.xaml"));
        CHECK_TRUE(!std::filesystem::exists(projDir / "scripts/UiAppController.rs"));
        CHECK_TRUE(!std::filesystem::exists(projDir / "graphs/MainState.agraph"));
        CHECK_TRUE(ProjectHubService::FindProjectManifest(projDir) == manifest);
        CHECK_TRUE(!hub.CreateProjectFromTemplate(projDir, "Refuse to overwrite", TemplateKind::Blank3D, nullptr, &error));
        CHECK_TRUE(settings.LoadFromFile(manifest, &error));
        CHECK_TRUE(settings.projectName == "Blank2D");

        const auto blank3d = wsTpl / "Blank3D";
        CHECK_TRUE(hub.CreateProjectFromTemplate(blank3d, "Blank3D", TemplateKind::Blank3D, &manifest, &error));
        CHECK_TRUE(settings.LoadFromFile(manifest, &error));
        CHECK_TRUE(settings.defaultRenderMode == "3D");
        CHECK_TRUE(settings.HasCapability("scene3d"));
        CHECK_TRUE(!settings.HasCapability("scene2d"));
        CHECK_TRUE(settings.startupXamlPath.empty());
        CHECK_TRUE(emptyScene.LoadFromFile(blank3d / settings.startupScenePath, &error));
        CHECK_TRUE(emptyScene.NodeCount() == 0u);
        CHECK_TRUE(!std::filesystem::exists(blank3d / "ui/MainHud.xaml"));

        CHECK_TRUE(ProjectHubService::FindProjectManifest(wsTpl).empty());
        const auto unsafe = wsTpl / "InvalidName";
        CHECK_TRUE(!hub.CreateProjectFromTemplate(unsafe, "Invalid|Name", TemplateKind::Blank, nullptr, &error));
        CHECK_TRUE(!std::filesystem::exists(unsafe));
    }

    // 4. Verify TemplateKind::Action3D starter template completeness & 0-error script compilation
    {
        const auto wsTpl = MakeTempWorkspace("action3d_starter_template");
        ProjectHubService hub(wsTpl / "hub_data");
        const auto projDir = wsTpl / "StarterAction3D";
        std::filesystem::path aeroProjPath;
        std::string createErr;
        CHECK_TRUE(hub.CreateProjectFromTemplate(projDir, "StarterAction3D", TemplateKind::Action3D, &aeroProjPath, &createErr));
        CHECK_TRUE(std::filesystem::is_regular_file(aeroProjPath));

        ProjectSettings tplSettings{};
        CHECK_TRUE(tplSettings.LoadFromFile(aeroProjPath, &createErr));
        CHECK_TRUE(tplSettings.defaultRenderMode == "3D");
        CHECK_TRUE(tplSettings.startupScenePath == "scenes/Main.ascene");
        CHECK_TRUE(!tplSettings.inputActions.empty());

        AssetDatabase tplDb;
        CHECK_TRUE(tplDb.OpenProjectRoot(projDir, &createErr));
        (void)tplDb.ScanWorkspace();

        SchemaDocumentModel tplScene(bus, reg);
        const auto mainScenePath = projDir / tplSettings.startupScenePath;
        CHECK_TRUE(std::filesystem::is_regular_file(mainScenePath));
        CHECK_TRUE(tplScene.LoadFromFile(mainScenePath, &createErr));
        CHECK_TRUE(tplScene.NodeCount() >= 5u);

        ProjectValidator validator;
        const auto valReport = validator.Validate(tplDb, tplSettings, &tplScene, mainScenePath, nullptr);
        CHECK_TRUE(valReport.errorCount == 0u);

        const auto ctrlScriptPath = projDir / "scripts/PlayerController3D.rs";
        CHECK_TRUE(std::filesystem::is_regular_file(ctrlScriptPath));
        std::ifstream ifs(ctrlScriptPath, std::ios::binary);
        std::ostringstream ss;
        ss << ifs.rdbuf();

        realscript::game::GameApi api;
        RegisterEngineScriptSdkStubs(api);
        realscript::game::GameScriptCompiler compiler(api);
        std::vector<realscript::compiler::SourceFile> sources{
            {"scripts/PlayerController3D.rs", ss.str()}};
        PrependBehaviorSdkIfMissing(sources);
        const auto compileRes = compiler.compile(sources);
        CHECK_TRUE(compileRes.succeeded());
    }

    return 0;
}

int TestTileSetDocumentAndChunkSchemaRoundtrip() {
    using namespace aero_studio;
    using namespace aero_studio::bridge;

    TileSetDocument doc;
    doc.name = "DungeonMultiAtlas";
    doc.tilePxW = 32;
    doc.tilePxH = 32;
    doc.sources.clear();
    TileSetSource s0{};
    s0.id = 0;
    s0.path = "textures/Floors.png";
    s0.cols = 4;
    s0.rows = 4;
    s0.tileW = 32;
    s0.tileH = 32;
    s0.nearestFilter = true;
    TileSetSource s1{};
    s1.id = 1;
    s1.path = "textures/Cliffs.png";
    s1.cols = 4;
    s1.rows = 2;
    s1.tileW = 32;
    s1.tileH = 32;
    doc.sources.push_back(s0);
    doc.sources.push_back(s1);

    TileSetTerrainSet tset{};
    tset.id = 1;
    tset.name = "Plateau";
    tset.mode = TileSetTerrainMode::Blob47;
    tset.terrains.push_back(TileSetTerrainEntry{0, "Low", "#408040FF", 1, 0, 0, 0});
    tset.terrains.push_back(TileSetTerrainEntry{1, "High", "#C09040FF", 2, 1, 10, 11});
    doc.terrainSets.push_back(tset);

    TileSetRuleEntry rule{};
    rule.id = 1;
    rule.terrainSetId = 1;
    rule.terrainId = 0;
    rule.priority = 10;
    rule.outputTileId = 3;
    rule.weight = 1.5f;
    rule.allowFlipH = true;
    rule.match3x3 = {0, 1, 0, 1, 1, 1, 0, -1, 0};
    doc.rules.push_back(rule);

    auto& t1 = doc.EnsureTile(1, 0);
    t1.name = "Grass";
    t1.walkable = true;
    t1.buildable = true;
    t1.elevation = 0;
    t1.terrainTag = "Grass";
    t1.terrainSetId = 1;
    t1.terrainId = 0;

    auto& t10 = doc.EnsureTile(10, 1);
    t10.name = "CliffFace";
    t10.collisionKind = TileSetCollisionKind::FullRect;
    t10.walkable = false;
    t10.buildable = false;
    t10.blocksVision = true;
    t10.elevation = 1;
    t10.yOffset = -0.25f;
    t10.moveCost = 2.5f;
    t10.terrainTag = "Cliff";
    t10.terrainSetId = 1;
    t10.terrainId = 1;

    TileSetAnimDef anim{};
    anim.tileId = 1;
    anim.sourceId = 0;
    anim.fps = 8.0f;
    anim.frames = {1, 2, 3, 4};
    doc.animations.push_back(anim);

    TileSetDoodadDef doodad{};
    doodad.id = 1000;
    doodad.name = "Bunker";
    doodad.prefabPath = "prefabs/Bunker.ascene";
    doodad.footprintW = 3;
    doodad.footprintH = 2;
    doodad.requiresWalkable = true;
    doodad.blocksBuild = true;
    doc.doodads.push_back(doodad);

    const std::string text = doc.SerializeToText();
    CHECK_TRUE(text.find("@aero-tileset-asset") != std::string::npos);

    TileSetDocument parsed;
    std::string err;
    CHECK_TRUE(parsed.ParseFromText(text, &err));
    CHECK_TRUE(parsed.name == "DungeonMultiAtlas");
    CHECK_TRUE(parsed.sources.size() == 2u && parsed.sources[1].path == "textures/Cliffs.png");
    CHECK_TRUE(parsed.terrainSets.size() == 1u && parsed.terrainSets[0].terrains.size() == 2u);
    CHECK_TRUE(parsed.rules.size() == 1u && parsed.rules[0].outputTileId == 3 && parsed.rules[0].allowFlipH);
    const TileSetTileDef* pt10 = parsed.FindTile(10);
    CHECK_TRUE(pt10 != nullptr && !pt10->walkable && pt10->blocksVision && pt10->elevation == 1);
    CHECK_TRUE(pt10->terrainTag == "Cliff" && pt10->moveCost > 2.4f && pt10->yOffset < -0.2f);
    CHECK_TRUE(parsed.ResolveAnimatedTileId(1, 0.25) == 3);
    CHECK_TRUE(parsed.doodads.size() == 1u && parsed.doodads[0].footprintW == 3);

    const auto solved = parsed.SolveTerrainCell(
        1, 0, {0, 0, 0, 0, 0, 0, 0, -1, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 0}, 42u);
    CHECK_TRUE(solved.tileId == 3);

    float uv[4]{};
    int outSrc = -1;
    CHECK_TRUE(parsed.ResolveTileUv(10, -1, 128, 64, outSrc, uv));
    CHECK_TRUE(outSrc == 1);

    // Sparse chunk.-1.-2 roundtrip through SchemaDocumentModel
    ComponentSchemaRegistry reg;
    EditorTransactionBus bus;
    SchemaDocumentModel chunkDoc(bus, reg);
    const std::uint64_t lId = chunkDoc.CreateNode("ChunkLayer", 0u);
    CHECK_TRUE(chunkDoc.AddComponentCard(lId, "TilemapLayer"));
    const std::string chunkPayload = "-1,-2|rle64:AAEAAAMAAAA=|rle64:AAEAAAQAAAA=";
    CHECK_TRUE(chunkDoc.SetPropertyDirectWithoutUndo(lId, "TilemapLayer", "Chunk.-1.-2", chunkPayload));
    const std::string polyPayload = "5,6|0.0,0.0,1.0,0.0,0.5,1.0";
    CHECK_TRUE(chunkDoc.SetPropertyDirectWithoutUndo(lId, "TilemapLayer", "NavPoly.5.6", polyPayload));
    const std::string savedScene = chunkDoc.SerializeToText();
    CHECK_TRUE(savedScene.find("chunk.TilemapLayer=\"-1,-2|rle64:AAEAAAMAAAA=|rle64:AAEAAAQAAAA=\"") != std::string::npos);
    CHECK_TRUE(savedScene.find("navpoly.TilemapLayer=\"5,6|0.0,0.0,1.0,0.0,0.5,1.0\"") != std::string::npos);

    SchemaDocumentModel reloadedDoc(bus, reg);
    CHECK_TRUE(reloadedDoc.ParseFromText(savedScene));
    std::vector<SchemaTreeNode> tree;
    reloadedDoc.EnumerateTreeNodes(tree);
    bool foundChunk = false;
    for (const auto& node : tree) {
        if (node.name == "ChunkLayer") {
            CHECK_TRUE(reloadedDoc.GetPropertyValue(node.nodeId, "TilemapLayer", "Chunk.-1.-2") == chunkPayload);
            CHECK_TRUE(reloadedDoc.GetPropertyValue(node.nodeId, "TilemapLayer", "NavPoly.5.6") == polyPayload);
            foundChunk = true;
        }
    }
    CHECK_TRUE(foundChunk);
    return 0;
}

int TestPreviewPropertiesDoNotModifyScene() {
    using namespace aero_studio;
    using namespace aero_studio::bridge;
    ComponentSchemaRegistry registry;
    EditorTransactionBus tx;
    SchemaDocumentModel doc(tx, registry);
    const auto actor = doc.CreateNode("Beacon", 0u);
    CHECK_TRUE(doc.SetPropertyDirectWithoutUndo(actor, "Transform", "Position", "21.79,82,0"));
    const auto scene = doc.SerializeToText();
    const auto revision = tx.Revision();

    SchemaDocumentModel::PreviewProperties preview;
    preview[actor]["Transform/Position.X"] = "16.0000";
    CHECK_TRUE(doc.SetRenderPreviewProperties(&preview) == nullptr);
    CHECK_TRUE(doc.GetPropertyValue(actor, "Transform", "Position.X") == "16.0000");
    CHECK_TRUE(doc.GetPropertyValue(actor, "Transform", "Position.Y") == "82");
    CHECK_TRUE(doc.SerializeToText() == scene);
    CHECK_TRUE(tx.Revision() == revision);
    CHECK_TRUE(doc.SetRenderPreviewProperties(nullptr) == &preview);
    CHECK_TRUE(doc.GetPropertyValue(actor, "Transform", "Position.X") == "21.79");
    return 0;
}

int TestTileSetInspectorDropCompatibility() {
    using namespace aero_studio;
    EditorDragDropService drag;
    DragPayload payload{};
    payload.kind = DragPayloadKind::Asset;
    payload.assetKind = "TileSet";
    payload.assetPaths = {"tilesets/Badlands.atileset"};
    CHECK_TRUE(drag.BeginDrag(std::move(payload)));
    (void)drag.UpdateTarget(DragDropTargetKind::Inspector, "inspector", 1, "Sprite2D/TexturePath");
    CHECK_TRUE(!drag.CanDrop());
    (void)drag.UpdateTarget(DragDropTargetKind::Viewport, "viewport");
    CHECK_TRUE(!drag.CanDrop());
    (void)drag.UpdateTarget(DragDropTargetKind::Inspector, "inspector", 1, "tilemap:tileset");
    CHECK_TRUE(drag.CanDrop());
    (void)drag.UpdateTarget(DragDropTargetKind::Inspector, "inspector", 1, "TilemapLayer/TileSetPath");
    CHECK_TRUE(drag.CanDrop());
    CHECK_TRUE(drag.CommitDrop());
    return 0;
}

} // namespace

int main() {
    if (int rc = TestPreviewPropertiesDoNotModifyScene(); rc != 0) return rc;
    if (int rc = TestTileSetInspectorDropCompatibility(); rc != 0) return rc;
    if (int rc = TestTransactionBusAndSelectionSet(); rc != 0) return rc;
    if (int rc = TestSchemaRegistryAndSchemaDocumentModel(); rc != 0) return rc;
    if (int rc = TestTileSetDocumentAndChunkSchemaRoundtrip(); rc != 0) return rc;
    if (int rc = TestAssetDatabaseAutoSaveAndValidator(); rc != 0) return rc;
    if (int rc = TestProjectCapabilitiesAndStartupDefaults(); rc != 0) return rc;
    if (int rc = TestStudio3DSchemaParityAndAction3DTemplate(); rc != 0) return rc;
    std::cout << "[PASS] foundation_and_schema_dom_tests passed all checks.\n";
    return 0;
}
