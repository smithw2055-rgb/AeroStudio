#include "../src/editor/bindings/XamlInteractivityAuthoring.hpp"

int TestXamlInteractivity() {
    using namespace aero_studio;
    // Preserve opaque siblings and interior comments even when removing
    // the last supported action. Do not leak across template scopes.
    {
        EditorTransactionBus tx;
        XamlDesignerController probe(tx);
        const std::string opaque = R"X(<Grid xmlns:i='clr-namespace:Aero.UI.Toolkit;assembly=Aero.UI.Toolkit' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
<Grid.Resources><ControlTemplate x:Key='Hidden'><Border x:Name='Part'/></ControlTemplate></Grid.Resources>
<Button x:Name='B'><i:Interaction.Triggers>
<i:EventTrigger EventName='Click'><!-- keep --><i:ChangePropertyAction PropertyName='Width' Value='40'/></i:EventTrigger>
<i:EventTrigger EventName='Click'><i:CallMethodAction MethodName='Run'/></i:EventTrigger>
</i:Interaction.Triggers></Button></Grid>)X";
        CHECK_TRUE(probe.LoadSource(opaque));
        probe.SelectElement(probe.Dom().FindElementByName("B"));
        const auto view = xaml_interaction::Inspect(probe, "Actions.xaml");
        CHECK_TRUE(view.rows.size() == 2u && !view.rows[1].readOnly.empty());
        auto copy = probe.Dom();
        CHECK_TRUE(!xaml_interaction::Edit(copy, view, "remove", view.rows[1].id, {}));
        CHECK_TRUE(!xaml_interaction::Edit(copy, view, "add", -1, {"Click", "Width", "40", "Part"}));
        CHECK_TRUE(copy.SourceText() == opaque);
        CHECK_TRUE(xaml_interaction::Edit(copy, view, "remove", view.rows[0].id, {}));
        auto expected = opaque;
        const auto at = expected.find("<i:ChangePropertyAction");
        expected.erase(at, expected.find("/>", at) + 2u - at);
        CHECK_TRUE(copy.SourceText() == expected);
        // Stage 2: AeroGUI2-native actions + TranslateZoomRotateBehavior authoring round-trip.
        const std::string rich = R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Button x:Name="Btn"/></Grid>)X";
        CHECK_TRUE(probe.LoadSource(rich));
        probe.SelectElement(probe.Dom().FindElementByName("Btn"));
        auto richDom = probe.Dom();
        auto richView = xaml_interaction::Inspect(probe, "Rich.xaml");
        CHECK_TRUE(xaml_interaction::Edit(richDom, richView, "add", -1, {"Click", "@GoToState", "Pressed", ""}));
        CHECK_TRUE(probe.LoadSource(richDom.SourceText()));
        probe.SelectElement(probe.Dom().FindElementByName("Btn"));
        richDom = probe.Dom();
        richView = xaml_interaction::Inspect(probe, "Rich.xaml");
        CHECK_TRUE(xaml_interaction::Edit(richDom, richView, "add", -1, {"Click", "@InvokeCommand", "SubmitCmd", ""}));
        CHECK_TRUE(probe.LoadSource(richDom.SourceText()));
        probe.SelectElement(probe.Dom().FindElementByName("Btn"));
        richDom = probe.Dom();
        richView = xaml_interaction::Inspect(probe, "Rich.xaml");
        CHECK_TRUE(xaml_interaction::Edit(richDom, richView, "add", -1, {"TranslateZoomRotate", "", "True", ""}));
        CHECK_TRUE(richDom.SourceText().find("GoToStateAction") != std::string::npos &&
                   richDom.SourceText().find("InvokeCommandAction") != std::string::npos &&
                   richDom.SourceText().find("TranslateZoomRotateBehavior") != std::string::npos);
    }
    const ScopedTempDir project("xaml_interaction");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = project.path / "ui/Actions.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(file, R"X(<Window x:Class="Actions.Probe" Width="420" Height="240"
 xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:tk="urn:unrelated">
 <Canvas Background="SlateBlue">
  <!-- Preserve this and the unrelated tk: prefix -->
  <Button x:Name='Run' Width="120" Height="48" Canvas.Left="10" Canvas.Top="10" Content="Run"/>
  <TextBlock x:Name="Result" Canvas.Left="145" Canvas.Top="20" Text="idle"/>
  <Border x:Name="Tile" Width="48" Height="48" Canvas.Left="30" Canvas.Top="90" Background="Orange"/>
 </Canvas>
</Window>)X"));
    CHECK_TRUE(detail::WriteFileUtf8(project.path / "ui/Actions.rs", R"RS(module Actions;
import Aero.UI;
public partial class Probe : Window {
    public Probe() { this.InitializeComponent(); }
})RS"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    if (!session.InitializeUI(&error) || !session.OpenProject(project.path, &error)) {
        std::cerr << error << '\n';
        return 1;
    }
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    EditorCommandPayload open{};
    open.assetPath = "ui/Actions.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    session.StepFrame(0.016f);
    auto& ctrl = session.XamlController();
    auto& shell = session.AppHost();
    const auto select = [&](const char* name) {
        const int id = ctrl.Dom().FindElementByName(name);
        if (id < 0) return false;
        if (id == ctrl.SelectedElementId()) return true;
        EditorCommandPayload sel{};
        sel.entityId = static_cast<std::uint64_t>(id);
        return session.ExecuteCommand("xaml_select_element", sel);
    };
    const auto token = [&]() -> std::string {
        aero::UnifiedValue v{};
        if (!shell.ReadScriptMember(shell.RootScriptObject(), "_interactionToken", v)) return {};
        if (const auto* sv = std::get_if<aero::StringValue>(&v)) return sv->str();
        if (const auto* sp = std::get_if<std::string>(&v)) return *sp;
        if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v); ref && ref->valid())
            if (const auto str = shell.Domains().stringViewAcrossDomains(*ref)) return std::string(*str);
        return {};
    };
    const auto find = [&](const char* local) {
        for (const auto& node : ctrl.Dom().Elements()) if (node.localName == local) return node.id;
        return -1;
    };
    auto edit = [&](const char* op, int row, const char* event, const char* prop, const char* val, const char* target,
                    std::string expected = {}) {
        EditorCommandPayload req{};
        req.SetExtraString("interactionToken", expected.empty() ? token() : expected);
        req.SetExtraInt("rowId", row);
        req.SetExtraString("operation", op);
        req.SetExtraString("event", event);
        req.SetExtraString("target", target);
        req.propPath = prop;
        req.textPayload = val;
        return session.ExecuteCommand("xaml_edit_interaction", req);
    };
    CHECK_TRUE(select("Run") && !token().empty());
    const auto original = ctrl.SourceText();
    const auto stale = token();
    const auto undo = session.TransactionBus().UndoCount();
    CHECK_TRUE(!edit("add", -1, "Unsupported", "Width", "10", ""));
    CHECK_TRUE(!edit("add", -1, "Click", "Opacity", "1.5", ""));
    CHECK_TRUE(!edit("add", -1, "Click", "Text", "{Binding Secret}", "Result"));
    CHECK_TRUE(!edit("add", -1, "Click", "Text", "foo", "Run"));
    CHECK_TRUE(!edit("add", -1, "Click", "Width", "10", "Missing"));
    CHECK_TRUE(ctrl.SourceText() == original && session.TransactionBus().UndoCount() == undo);
    CHECK_TRUE(edit("add", -1, "Click", "Text", "first", "Result"));
    const auto once = ctrl.SourceText();
    CHECK_TRUE(once.find("tk1:Interaction.Triggers") != std::string::npos && once.find("x:Name='Run'") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == original);
    CHECK_TRUE(session.ExecuteCommand("redo") && ctrl.SourceText() == once);
    CHECK_TRUE(select("Run"));
    CHECK_TRUE(!edit("add", -1, "Click", "Width", "40", "", stale));
    const int action = find("ChangePropertyAction");
    CHECK_TRUE(action >= 0 && edit("update", action, "Click", "Text", "A & B", "Result"));
    CHECK_TRUE(ctrl.SourceText().find("A &amp; B") != std::string::npos);
    CHECK_TRUE(select("Run") && edit("append", action, "Click", "Text", "success", "Result"));
    const auto pair = ctrl.SourceText();
    CHECK_TRUE(pair.find("A &amp; B") < pair.find("success"));
    CHECK_TRUE(select("Run") && edit("remove", action, "", "", "", ""));
    CHECK_TRUE(ctrl.SourceText().find("success") != std::string::npos && ctrl.SourceText().find("A &amp; B") == std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == pair);
    CHECK_TRUE(select("Run") && edit("add", -1, "Key.Escape", "Text", "escape", "Result"));
    CHECK_TRUE(find("KeyTrigger") >= 0);
    CHECK_TRUE(select("Tile") && !edit("add", -1, "Click", "Opacity", "0.5", ""));
    CHECK_TRUE(edit("add", -1, "MouseDrag", "", "False", ""));
    const int behavior = find("MouseDragElementBehavior");
    CHECK_TRUE(behavior >= 0 && select("Tile") && !edit("add", -1, "MouseDrag", "", "True", ""));
    CHECK_TRUE(edit("update", behavior, "MouseDrag", "", "True", ""));
    const auto authored = ctrl.SourceText();
    CHECK_TRUE(authored.find("ConstrainToParentBounds=\"True\"") != std::string::npos);
    CHECK_TRUE(select("Tile") && edit("remove", behavior, "", "", "", ""));
    CHECK_TRUE(find("Interaction.Behaviors") < 0);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == authored);
    EditorCommandPayload save{};
    save.xamlPayload = authored;
    CHECK_TRUE(session.ExecuteCommand("save_xaml", save) && detail::ReadFileUtf8(file) == authored);
    auto& runner = session.UiPreviewRunner();
    const bool started = session.ExecuteCommand("play");
    session.StepFrame(0.016f);
    auto* host = runner.SandboxUiHost();
    if (!started || !host || !runner.IsRunning())
        for (const auto& log : session.ConsoleEntries()) std::cerr << log.source << ": " << log.message << '\n';
    CHECK_TRUE(started && host && runner.IsRunning() && runner.MountedXamlText() == authored);
    // Standalone Play must block XAML interaction edits from mutating the active DOM.
    CHECK_TRUE(!edit("add", -1, "Click", "Opacity", "0.5", "", stale));
    CHECK_TRUE(ctrl.SourceText() == authored);
    const auto button = host->FindVisualByOwnerName("Run");
    const auto tile = host->FindVisualByOwnerName("Tile");
    const auto text = [&]() {
        const auto* node = host->World().GetNode(host->FindVisualByOwnerName("Result"));
        return node ? node->Text().text : std::string{};
    };
    auto center = [&](aero::VisualNodeId node) {
        auto rect = [&](aero::VisualLayoutRectQuery field) { return host->World().GetLayoutRectScalar(node, field); };
        using Q = aero::VisualLayoutRectQuery;
        return aero::Point{rect(Q::ViewportX) + rect(Q::ViewportWidth) * 0.5f,
            rect(Q::ViewportY) + rect(Q::ViewportHeight) * 0.5f};
    };
    using Input = bridge::ViewportInputEvent;
    auto input = [&](Input::Kind kind, aero::Point pos) {
        Input ev{};
        ev.kind = kind;
        ev.button = 0;
        ev.normX = pos.x / static_cast<float>(host->Config().viewportWidth);
        ev.normY = pos.y / static_cast<float>(host->Config().viewportHeight);
        runner.SendPointerEvent(ev);
    };
    CHECK_TRUE(button.IsValid() && tile.IsValid() && text() == "idle");
    input(Input::Kind::PointerDown, center(button));
    input(Input::Kind::PointerUp, center(button));
    if (text() != "success") std::cerr << "Click result: " << text() << "\n" << authored << '\n';
    CHECK_TRUE(text() == "success");
    const auto start = center(tile);
    input(Input::Kind::PointerDown, start);
    input(Input::Kind::PointerMove, {start.x + 28.0f, start.y});
    input(Input::Kind::PointerUp, {start.x + 28.0f, start.y});
    CHECK_TRUE(center(tile).x > start.x + 10.0f);
    CHECK_TRUE(ctrl.SourceText() == authored && detail::ReadFileUtf8(file) == authored);
    CHECK_TRUE(session.ExecuteCommand("stop"));
    std::cout << "[PASS] Interaction authoring, ordered actions, save/undo and live Click/drag input.\n";
    return 0;
}
