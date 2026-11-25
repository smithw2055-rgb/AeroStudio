#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/pie/PieSessionController.hpp"

#include <cmath>
#include <cstdio>
#include <string>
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

void TestDualDomainPieHotReloadAndKeepPlayChanges() {
    aero_engine::SceneDocument doc;
    doc.SetSceneName("PieTestScene");
    auto& hero = doc.CreateEntity("HeroEntity");
    hero.localTransform.position = {0.0f, 0.0f, 0.0f};
    aero_engine::ScriptComponentData sc{};
    sc.canonicalTypeName = "Game::Mover";
    sc.properties["Speed"] = aero_engine::ScenePropertyValue(2.0);
    hero.scripts.push_back(sc);

    aero_studio::EditorTransactionBus bus;
    aero_studio::AssetDatabase db;
    aero_studio::PieSessionController pie(doc, bus, db);

    const std::string scriptV1 = R"RS(
module Game;
import Aero.Engine;

public class Mover {
    public double Speed = 2.0;
    public int Counter = 0;

    public void OnUpdate(double dt) {
        this.Counter = this.Counter + 1;
        TranslateEntity(1, this.Speed * dt, 0.0, 0.0);
    }
}
)RS";

    const auto compileV1 = pie.CompileOrHotReloadScripts({{"Mover.rs", scriptV1}});
    CHECK(compileV1.succeeded);

    // Check InspectorTypeSchema discovery
    const auto schemaV1 = pie.GetInspectorSchema("Game::Mover");
    CHECK(schemaV1.has_value());

    // Enter Play Mode -> isolated heap clone
    std::string err;
    CHECK(pie.StartPlay(&err));
    CHECK(err.empty());
    CHECK(pie.LastPlayCloneMs() < 100.0);

    // Step 10 Play frames (dt = 0.1 -> Counter = 10, X = 2.0 * 1.0 = 2.0)
    for (int i = 0; i < 10; ++i) {
        pie.TickFrame(0.1);
    }
    const auto playEnts1 = pie.CurrentViewportEntities();
    CHECK(!playEnts1.empty() && playEnts1.front().resolved.localTransform.position.x > 1.8f);
    // Authoritative Edit Mode SceneDocument MUST remain untouched at X = 0.0!
    CHECK(std::fabs(doc.FindEntity(hero.id)->localTransform.position.x - 0.0f) < 1e-4f);

    // Stateful HotReload V2 while paused/playing: preserve Counter == 10 and add NewBonusField = 42!
    const std::string scriptV2 = R"RS(
module Game;
import Aero.Engine;

public class Mover {
    public double Speed = 2.0;
    public int Counter = 0;
    public int BonusAfterReload = 42;

    public void OnUpdate(double dt) {
        this.Counter = this.Counter + 10;
        TranslateEntity(1, this.Speed * dt, 0.0, 0.0);
    }
}
)RS";

    const auto hrStats = pie.CompileOrHotReloadScripts({{"Mover.rs", scriptV2}});
    std::printf("[PERF] Incremental HotReload took %.2f ms (updated=%zu, addedFields=%zu)\n",
                hrStats.compileAndReloadMs, hrStats.updatedInstances, hrStats.addedDefaultMembers);
    CHECK(hrStats.succeeded);
    CHECK(hrStats.updatedInstances >= 1u);

    // Verify Counter == 10 survived HotReload AND BonusAfterReload == 42 was migrated!
    aero_engine::ScenePropertyValue counterVal{}, bonusVal{};
    CHECK(pie.ActivePlayWorld()->ReadLiveScriptProperty(hero.id, "Game::Mover", "Counter", counterVal));
    CHECK(std::get<std::int64_t>(counterVal.data) == 10);
    CHECK(pie.ActivePlayWorld()->ReadLiveScriptProperty(hero.id, "Game::Mover", "BonusAfterReload", bonusVal));
    CHECK(std::get<std::int64_t>(bonusVal.data) == 42);

    // Live Inspector tweak during Play Mode -> recorded in PlayPatchLog
    CHECK(pie.ModifyPropertyInActiveDomain(hero.id, 0u, "Game::Mover/Speed", aero_engine::ScenePropertyValue(9.5)));
    CHECK(pie.PlayPatchLog().size() == 1u);

    // StopPlay(keepPlayChanges = true) -> drops Play heap in O(1) AND commits PlayPatchLog as 1 Undo transaction!
    pie.StopPlay(/*keepPlayChanges=*/true);
    CHECK(pie.Mode() == aero_studio::EditorSessionMode::Edit);
    aero_engine::ScenePropertyValue savedSpeed{};
    CHECK(aero_engine::SceneDocument::GetEntityProperty(*doc.FindEntity(hero.id), "Game::Mover/Speed", savedSpeed));
    CHECK(std::fabs(std::get<double>(savedSpeed.data) - 9.5) < 1e-4);
    // One Ctrl+Z reverts Keep Play Changes back to 2.0!
    CHECK(bus.Undo());
    CHECK(aero_engine::SceneDocument::GetEntityProperty(*doc.FindEntity(hero.id), "Game::Mover/Speed", savedSpeed));
    CHECK(std::fabs(std::get<double>(savedSpeed.data) - 2.0) < 1e-4);
}

void TestEditModeToolInstructionBudgetSandbox() {
    aero_engine::SceneDocument doc;
    auto& toolEnt = doc.CreateEntity("RunawayTool");
    aero_engine::ScriptComponentData sc{};
    sc.canonicalTypeName = "Tools::InfiniteLoopTool";
    toolEnt.scripts.push_back(sc);

    aero_studio::EditorTransactionBus bus;
    aero_studio::AssetDatabase db;
    aero_studio::PieSessionController pie(doc, bus, db);
    pie.SetEditToolInstructionBudget(5000u);

    const std::string runawayScript = R"RS(
module Tools;

[ExecuteInEditMode]
public class InfiniteLoopTool {
    public void OnEditorUpdate(double dt) {
        int x = 0;
        while (true) {
            x = x + 1;
        }
    }
}
)RS";

    CHECK(pie.CompileOrHotReloadScripts({{"Runaway.rs", runawayScript}}).succeeded);
    // TickFrame must NOT hang! InstructionBudget trips and records diagnostic cleanly!
    pie.TickFrame(0.016);
    CHECK(!pie.LastToolTrapDiagnostic().empty());
}

void TestLanguageServiceXamlSplitDesignerAndStateGraphCompiler() {
    // 1. In-process LanguageService diagnostics & completions
    realscript::game::GameApi api = realscript::game::createIsolatedGameApi();
    aero_engine::RegisterEngineScriptBindings(api);

    aero_studio::LanguageWorkbenchBridge lang;
    lang.InjectEngineAmbientStubs(api);

    const auto brokenDiags = lang.OpenOrUpdateDocument(
        "Player.rs",
        "module Demo;\npublic class P {\n    public void Test() { UndefinedCall(); }\n}\n");
    CHECK(!brokenDiags.empty());

    const auto cleanDiags = lang.OpenOrUpdateDocument(
        "Player.rs",
        "module Demo;\nimport Aero.Engine;\npublic class P {\n    public void Test() { Log(\"ok\"); }\n}\n");
    CHECK(cleanDiags.empty());

    // 2. Bidirectional Lossless XAML Split Designer + Undo
    aero_studio::EditorTransactionBus bus;
    aero_studio::XamlSplitDesignerSession xaml(bus);
    const std::string srcXaml =
        "<!-- Designer Comment Kept -->\n"
        "<Border xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "        x:Name=\"Card\" Padding=\"8\">\n"
        "    <Button x:Name=\"ActionBtn\" Content=\"Start\" />\n"
        "</Border>\n";
    CHECK(xaml.LoadSource(srcXaml));
    const std::int32_t hitBtn = xaml.SyncSelectionFromCodeCursor(5, 16);
    CHECK(hitBtn >= 0);
    CHECK(xaml.SetAttributeFromDesigner(hitBtn, "Content", "Launch PIE"));
    CHECK(xaml.SourceText().find("<!-- Designer Comment Kept -->") != std::string::npos);
    CHECK(xaml.SourceText().find("Content=\"Launch PIE\"") != std::string::npos);
    CHECK(bus.Undo());
    CHECK(xaml.SourceText() == srcXaml);

    // 3. Deterministic .agraph -> .g.rs State Machine compilation + execution
    aero_studio::StateGraphDocument graph;
    graph.moduleName = "AI";
    graph.className = "BossFsm";
    graph.states.push_back({"Sleep", "Sleep", 20.0f, 20.0f, true, "", ""});
    graph.states.push_back({"Rage", "Rage", 220.0f, 20.0f, false, "", ""});
    graph.transitions.push_back({"Sleep", "Rage", "WakeUp"});

    const std::string agraphText = graph.SerializeToText();
    aero_studio::StateGraphDocument parsedGraph;
    CHECK(parsedGraph.ParseFromText(agraphText));
    const std::string emittedRs = parsedGraph.EmitRealScriptCode();
    CHECK(lang.OpenOrUpdateDocument("BossFsm.g.rs", emittedRs).empty());
}

} // namespace

int main() {
    TestDualDomainPieHotReloadAndKeepPlayChanges();
    TestEditModeToolInstructionBudgetSandbox();
    TestLanguageServiceXamlSplitDesignerAndStateGraphCompiler();

    if (gFailures != 0) {
        std::fprintf(stderr, "pie_hotreload_and_tooling_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("pie_hotreload_and_tooling_tests PASSED\n");
    return 0;
}
