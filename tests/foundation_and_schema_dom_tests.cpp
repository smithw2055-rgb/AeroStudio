#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/core/AutoSaveService.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/core/ProjectValidator.hpp"
#include "aero_studio/project/ProjectManager.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#define CHECK_TRUE(cond)                                                                      \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
            return 1;                                                                         \
        }                                                                                     \
    } while (0)

namespace {

std::filesystem::path MakeTempWorkspace(const char* name) {
    auto p = std::filesystem::temp_directory_path() / "aerostudio_decoupled_tests" / name;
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

    CHECK_TRUE(db.MoveAsset("ui/Main.xaml", "ui/RenamedMain.xaml"));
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

} // namespace

int main() {
    if (int rc = TestTransactionBusAndSelectionSet(); rc != 0) return rc;
    if (int rc = TestSchemaRegistryAndSchemaDocumentModel(); rc != 0) return rc;
    if (int rc = TestAssetDatabaseAutoSaveAndValidator(); rc != 0) return rc;
    std::cout << "[PASS] foundation_and_schema_dom_tests passed all checks.\n";
    return 0;
}
