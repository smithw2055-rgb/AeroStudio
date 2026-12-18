// Native workbench keyboard / pointer and simulated gamepad, with the
// read-only adorner enabled on both in-process surfaces.
int TestXamlFocusGraph() {
    using namespace aero_studio;
    const ScopedTempDir project("xaml_focus_graph");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = project.path / "ui/FocusProbe.xaml";
    const std::string xaml = R"X(<Window x:Class="FocusFixture.Probe" Width="420" Height="270"
 xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <Canvas Background="SlateBlue">
  <Canvas.Resources>
   <ControlTemplate x:Key="Repeat" TargetType="Button">
    <Border x:Name="PART_Repeated" Background="Orange" Focusable="True" Width="65" Height="24"/>
   </ControlTemplate>
  </Canvas.Resources>
  <Button x:Name="First" Content="First" Width="84" Height="30" Canvas.Left="96" Canvas.Top="76"
          TabIndex="90" XYFocusRight="Far" XYFocusDown="Disabled"/>
  <Button x:Name="Near" Content="Near" Width="84" Height="30" Canvas.Left="214" Canvas.Top="76" TabIndex="0"/>
  <Button x:Name="Far" Content="Far" Width="84" Height="30" Canvas.Left="24" Canvas.Top="145" TabIndex="4"/>
  <Button x:Name="Disabled" Content="Disabled" Width="84" Height="30" Canvas.Left="96" Canvas.Top="118" IsEnabled="False"/>
  <Button Canvas.Left="245" Canvas.Top="135" Width="75" Height="30" Template="{StaticResource Repeat}"/>
  <Button Canvas.Left="245" Canvas.Top="180" Width="75" Height="30" Template="{StaticResource Repeat}"/>
 </Canvas>
</Window>)X";
    CHECK_TRUE(detail::WriteFileUtf8(file, xaml));
    CHECK_TRUE(detail::WriteFileUtf8(project.path / "ui/FocusProbe.rs", R"RS(module FocusFixture;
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
    open.assetPath = "ui/FocusProbe.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    const auto authored = session.XamlController().SourceText();
    const auto disk = detail::ReadFileUtf8(file);
    const auto undo = session.TransactionBus().UndoCount();
    auto& host = session.AppHost();
    auto& runner = session.UiPreviewRunner();
    const auto shell = host.RootScriptObject();
    const auto read = [&](const char* field) {
        aero::UnifiedValue value{};
        if (host.ReadScriptMember(shell, field, value)) {
            if (const auto* s = std::get_if<aero::StringValue>(&value)) return s->str();
            if (const auto* s = std::get_if<std::string>(&value)) return *s;
            if (const auto* object = std::get_if<aero::ObjectRef>(&value)) {
                if (const auto s = host.Domains().stringViewAcrossDomains(*object)) return std::string(*s);
            }
        }
        return std::string{};
    };
    const auto tick = [&] { for (int i = 0; i < 4; ++i) session.StepFrame(0.016f); };
    const auto request = [](const char* surface, std::uint64_t world, const char* dir) {
        EditorCommandPayload p{};
        p.SetExtraString("surface", surface);
        p.SetExtraString("world", std::to_string(world));
        p.SetExtraString("direction", dir);
        return p;
    };
    CHECK_TRUE(host.InvokeScriptMethod(shell, "ToggleXamlFocusGraph"));
    tick();
    CHECK_TRUE(read("_xamlFocusInlineWorld").empty() && read("_xamlFocusGameWorld").empty());
    EditorCommandPayload mode{};
    mode.SetExtraString("enabled", "1");
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", mode));
    tick();
    const auto world = runner.LiveXamlWorldId();
    CHECK_TRUE(world && read("_xamlFocusInlineWorld") == std::to_string(world));
    CHECK_TRUE(read("_xamlFocusGameWorld").empty());
    CHECK_TRUE(read("_xamlFocusInlineNodes").find(",90") != std::string::npos);

    const auto key = [](aero::VisualNodeId id) { return std::to_string(id.index) + ":" + std::to_string(id.generation); };
    auto findId = [&](std::string_view name) {
        for (const auto& node : runner.SnapshotLiveXaml()) if (node.name == name) return node.id;
        return aero::VisualNodeId{};
    };
    const auto first = findId("First");
    const auto nearId = findId("Near");
    const auto farId = findId("Far");
    const auto blocked = findId("Disabled");
    CHECK_TRUE(first.IsValid() && nearId.IsValid() && farId.IsValid() && blocked.IsValid());
    std::vector<aero::VisualNodeId> repeated;
    for (const auto& node : runner.SnapshotLiveXaml())
        if (node.name == "PART_Repeated") {
            CHECK_TRUE(node.sourceLine == 0);
            repeated.push_back(node.id);
        }
    CHECK_TRUE(repeated.size() == 2u && repeated[0] != repeated[1]);
    const auto nodes = read("_xamlFocusInlineNodes");
    CHECK_TRUE(nodes.find("," + key(repeated[0]) + ",") != std::string::npos);
    CHECK_TRUE(nodes.find("," + key(repeated[1]) + ",") != std::string::npos);
    CHECK_TRUE(nodes.find("," + key(blocked) + ",") == std::string::npos);
    const auto pointAtFirst = [&]() {
        using Q = aero::VisualLayoutRectQuery;
        const auto* sandbox = runner.SandboxUiHost();
        const auto& native = sandbox->World();
        return aero::Point{
            (native.GetLayoutRectScalar(first, Q::ViewportX) + native.GetLayoutRectScalar(first, Q::ViewportWidth) * 0.5f) /
                static_cast<float>(sandbox->Config().viewportWidth),
            (native.GetLayoutRectScalar(first, Q::ViewportY) + native.GetLayoutRectScalar(first, Q::ViewportHeight) * 0.5f) /
                static_cast<float>(sandbox->Config().viewportHeight)};
    };
    const auto clickView = [&](const char* field, aero::Point normalized) {
        using Q = aero::VisualLayoutRectQuery;
        const auto viewport = detail::ResolveScriptElementVisualNode(host, shell, field);
        const auto& studioWorld = host.World();
        if (!viewport.IsValid()) return false;
        host.InjectClick(studioWorld.GetLayoutRectScalar(viewport, Q::ViewportX) + normalized.x *
            studioWorld.GetLayoutRectScalar(viewport, Q::ViewportWidth),
            studioWorld.GetLayoutRectScalar(viewport, Q::ViewportY) + normalized.y *
            studioWorld.GetLayoutRectScalar(viewport, Q::ViewportHeight));
        tick();
        return true;
    };
    CHECK_TRUE(clickView("XamlInlinePreviewSurface", pointAtFirst()));
    auto* sandbox = runner.SandboxUiHost();
    CHECK_TRUE(sandbox->InputRouter().FocusedNode() == first);
    CHECK_TRUE(read("_xamlFocusInlineCurrent").find("#First [" + key(first) + "]") != std::string::npos);
    CHECK_TRUE(read("_xamlFocusInlineCurrent").find("FocusProbe.xaml:") != std::string::npos);
    auto dirs = read("_xamlFocusInlineDirs");
    CHECK_TRUE(dirs.find("R#Far [" + key(farId) + "]") != std::string::npos);
    CHECK_TRUE(dirs.find("B#Disabled [" + key(blocked) + "]") != std::string::npos);
    CHECK_TRUE(!read("_xamlFocusInlineLinks").empty());
    CHECK_TRUE(!session.ExecuteCommand("xaml_focus_graph_gamepad", request("game", world, "right")));

    // No simulated reordering: Tab/Shift+Tab follow the actual router even
    // though the authored numeric metadata ranks Near ahead of First.
    host.InjectKey(aero::KeyCode::Tab, true);
    host.InjectKey(aero::KeyCode::Tab, false);
    tick();
    CHECK_TRUE(sandbox->InputRouter().FocusedNode() == nearId);
    CHECK_TRUE(read("_xamlFocusInlineCurrent").find("#Near") != std::string::npos);
    host.InjectKey(aero::KeyCode::Tab, true, aero::KeyMod_Shift);
    host.InjectKey(aero::KeyCode::Tab, false, aero::KeyMod_Shift);
    tick();
    CHECK_TRUE(sandbox->InputRouter().FocusedNode() == first);

    // Far is to the left of First: a D-pad Right move to Far can only be
    // the sandbox's authored XYFocus route, not a geometric editor guess.
    CHECK_TRUE(session.ExecuteCommand("xaml_focus_graph_gamepad", request("inline", world, "right")));
    CHECK_TRUE(sandbox->InputRouter().FocusedNode() == farId);
    CHECK_TRUE(read("_xamlFocusInlineCurrent").find("#Far") != std::string::npos);
    CHECK_TRUE(session.XamlController().SourceText() == authored && detail::ReadFileUtf8(file) == disk);
    CHECK_TRUE(session.TransactionBus().UndoCount() == undo);

    EditorCommandPayload save{};
    save.xamlPayload = authored;
    const auto pos = save.xamlPayload.find("SlateBlue");
    CHECK_TRUE(pos != std::string::npos);
    save.xamlPayload.replace(pos, 9u, "ForestGreen");
    CHECK_TRUE(session.ExecuteCommand("save_xaml", save));
    tick();
    const auto next = runner.LiveXamlWorldId();
    CHECK_TRUE(next && next != world && read("_xamlFocusInlineWorld") == std::to_string(next));
    CHECK_TRUE(read("_xamlFocusInlineCurrent").empty());
    CHECK_TRUE(!session.ExecuteCommand("xaml_focus_graph_gamepad", request("inline", world, "right")));

    mode.SetExtraString("enabled", "0");
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", mode));
    CHECK_TRUE(read("_xamlFocusInlineWorld").empty() && read("_xamlFocusInlineNodes").empty());
    CHECK_TRUE(session.ExecuteCommand("play"));
    tick();
    const auto play = runner.LiveXamlWorldId();
    CHECK_TRUE(play && play != next && read("_xamlFocusGameWorld") == std::to_string(play));
    const auto playFirst = findId("First");
    CHECK_TRUE(playFirst.IsValid());
    // This is the bridge's hardware D-pad path (no developer command).
    runner.SendGamepadButton(0u, aero::GamepadButton::DPadRight, true);
    runner.SendGamepadButton(0u, aero::GamepadButton::DPadRight, false);
    tick();
    CHECK_TRUE(runner.SandboxUiHost()->InputRouter().FocusedNode() == playFirst);
    CHECK_TRUE(session.ExecuteCommand("xaml_focus_graph_gamepad", request("game", play, "right")));
    CHECK_TRUE(runner.SandboxUiHost()->InputRouter().FocusedNode() == findId("Far"));
    CHECK_TRUE(read("_xamlFocusGameCurrent").find("#Far") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("stop"));
    CHECK_TRUE(read("_xamlFocusGameWorld").empty() && read("_xamlFocusGameLinks").empty());
    CHECK_TRUE(!session.ExecuteCommand("xaml_focus_graph_gamepad", request("game", play, "left")));
    std::cout << "[PASS] Native focus, authored links and TabIndex, input passthrough, instances, reload and stop.\n";
    return 0;
}
