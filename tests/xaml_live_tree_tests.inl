// A real standalone workbench preview: native template instances, read-only
// selection/picking, source provenance, rebuild and stale token rejection.
int TestXamlLiveTree() {
    using namespace aero_studio;
    const ScopedTempDir project("xaml_live_tree");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = project.path / "ui/LiveTreeProbe.xaml";
    const std::string xaml = R"X(<Window x:Class="LiveTree.Probe" Width="420" Height="270"
 xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <Grid Background="SlateBlue">
  <Grid.Resources>
   <ControlTemplate x:Key="Repeat" TargetType="Button">
    <Border x:Name="PART_Repeated" Background="Orange" Width="115" Height="44"/>
   </ControlTemplate>
  </Grid.Resources>
  <StackPanel Orientation="Horizontal">
   <Button x:Name="LeftAuthored" Width="130" Height="54" Template="{StaticResource Repeat}"/>
   <Button x:Name="RightAuthored" Width="130" Height="54" Template="{StaticResource Repeat}"/>
  </StackPanel>
 </Grid>
</Window>)X";
    CHECK_TRUE(detail::WriteFileUtf8(file, xaml));
    CHECK_TRUE(detail::WriteFileUtf8(project.path / "ui/LiveTreeProbe.rs", R"RS(module LiveTree;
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
    open.assetPath = "ui/LiveTreeProbe.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    EditorCommandPayload mode{};
    mode.SetExtraString("enabled", "1");
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", mode));
    session.StepFrame(0.016f);
    auto& runner = session.UiPreviewRunner();
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    const auto first = runner.LiveXamlWorldId();
    CHECK_TRUE(first != 0u);
    const auto authored = session.XamlController().SourceText();
    const auto disk = detail::ReadFileUtf8(file);
    const auto undo = session.TransactionBus().UndoCount();
    const auto interaction = runner.InteractionCount();
    CHECK_TRUE(!disk.empty() && runner.MountedXamlText() == authored);

    const auto nodes = runner.SnapshotLiveXaml();
    std::vector<bridge::LiveXamlVisualNode> parts;
    std::optional<bridge::LiveXamlVisualNode> left;
    for (const auto& node : nodes) {
        if (node.name == "PART_Repeated") parts.push_back(node);
        if (node.name == "LeftAuthored") left = node;
    }
    if (parts.size() != 2u || !left || left->sourceLine <= 0) {
        for (const auto& node : nodes)
            std::cerr << "node " << node.id.index << ':' << node.id.generation << " " << node.kind
                      << " #" << node.name << " source=" << node.sourceLine << '\n';
    }
    CHECK_TRUE(parts.size() == 2u && parts[0].id != parts[1].id);
    CHECK_TRUE(parts[0].sourceLine == 0 && parts[1].sourceLine == 0);
    CHECK_TRUE(left && left->sourceLine > 0);
    const auto inspectedLeft = runner.InspectLiveXaml(first, left->id);
    CHECK_TRUE(inspectedLeft.has_value() && inspectedLeft->runtimeSummary.find("Op=100%") != std::string::npos);

    const auto request = [](std::string surface, std::uint64_t world, aero::VisualNodeId node = {}) {
        EditorCommandPayload p{};
        p.SetExtraString("surface", std::move(surface));
        p.SetExtraString("world", std::to_string(world));
        p.SetExtraInt("node", node.index);
        p.SetExtraInt("nodeGen", node.generation);
        return p;
    };
    const auto field = [&](const char* name) {
        aero::UnifiedValue data{};
        std::int64_t value = -2;
        if (host.ReadScriptMember(shell, name, data)) (void)data.tryGetInt64(value);
        return value;
    };
    const auto refresh = request("inline", first);
    CHECK_TRUE(session.ExecuteCommand("xaml_live_tree_refresh", refresh));
    CHECK_TRUE(field("_liveXamlTreeCount") == static_cast<std::int64_t>(nodes.size()));
    for (const auto& part : parts) {
        const auto p = request("inline", first, part.id);
        CHECK_TRUE(session.ExecuteCommand("xaml_live_tree_select", p));
        CHECK_TRUE(field("_liveXamlTreeSelected") == part.id.index && field("_liveXamlTreeSourceLine") == 0);
        CHECK_TRUE(!session.ExecuteCommand("xaml_live_tree_reveal", p));
    }
    const auto leftReq = request("inline", first, left->id);
    CHECK_TRUE(session.ExecuteCommand("xaml_live_tree_select", leftReq));
    CHECK_TRUE(field("_liveXamlTreeSelected") == left->id.index && field("_liveXamlTreeSourceLine") == left->sourceLine);
    CHECK_TRUE(session.ExecuteCommand("xaml_live_tree_reveal", leftReq));

    // Runtime pick uses the exact input router used by the preview surface;
    // it must not dispatch a pointer into the application.
    auto* sandbox = runner.SandboxUiHost();
    const auto& visual = sandbox->World();
    const auto partId = parts[0].id;
    const auto centerX = visual.GetLayoutRectScalar(partId, aero::VisualLayoutRectQuery::ViewportX) +
        visual.GetLayoutRectScalar(partId, aero::VisualLayoutRectQuery::ViewportWidth) * 0.5f;
    const auto centerY = visual.GetLayoutRectScalar(partId, aero::VisualLayoutRectQuery::ViewportY) +
        visual.GetLayoutRectScalar(partId, aero::VisualLayoutRectQuery::ViewportHeight) * 0.5f;
    auto pick = request("inline", first);
    pick.pointerX = centerX / static_cast<float>(sandbox->Config().viewportWidth);
    pick.pointerY = centerY / static_cast<float>(sandbox->Config().viewportHeight);
    CHECK_TRUE(session.ExecuteCommand("xaml_live_tree_pick", pick));
    CHECK_TRUE(field("_liveXamlTreeSelected") == partId.index && runner.InteractionCount() == interaction);
    // Arm the real shell picker, click its ViewportSurface, and verify that
    // both down and up are consumed instead of reaching the runtime input.
    aero::UnifiedValue pickButton;
    CHECK_TRUE(host.ReadScriptMember(shell, "_liveXamlTreePickButton", pickButton));
    const auto* pickObject = std::get_if<aero::ObjectRef>(&pickButton);
    CHECK_TRUE(pickObject && host.InvokeScriptMethod(*pickObject, "PerformClick", {}, nullptr));
    session.StepFrame(0.016f);
    const auto viewport = detail::ResolveScriptElementVisualNode(host, shell, "XamlInlinePreviewSurface");
    CHECK_TRUE(viewport.IsValid());
    const auto screen = [&](aero::VisualLayoutRectQuery field) { return host.World().GetLayoutRectScalar(viewport, field); };
    const auto sx = screen(aero::VisualLayoutRectQuery::ViewportX) +
        pick.pointerX * screen(aero::VisualLayoutRectQuery::ViewportWidth);
    const auto sy = screen(aero::VisualLayoutRectQuery::ViewportY) +
        pick.pointerY * screen(aero::VisualLayoutRectQuery::ViewportHeight);
    host.InjectClick(sx, sy);
    session.StepFrame(0.016f);
    CHECK_TRUE(field("_liveXamlTreeSelected") == partId.index && runner.InteractionCount() == interaction);
    pick.pointerX = -0.25f;
    CHECK_TRUE(!session.ExecuteCommand("xaml_live_tree_pick", pick));
    CHECK_TRUE(session.XamlController().SourceText() == authored && detail::ReadFileUtf8(file) == disk);
    CHECK_TRUE(session.TransactionBus().UndoCount() == undo);
    CHECK_TRUE(!session.ExecuteCommand("xaml_live_tree_refresh", request("game", first)));

    EditorCommandPayload save{};
    const auto firstTag = authored.find("<Window");
    CHECK_TRUE(firstTag != std::string::npos);
    // Keep the real asset identity header when testing a malformed edit.
    save.xamlPayload = authored.substr(0, firstTag) + "<Window><Grid></Window>";
    CHECK_TRUE(session.ExecuteCommand("save_xaml", save));
    session.StepFrame(0.016f);
    CHECK_TRUE(runner.LiveXamlWorldId() == first && runner.MountedXamlText() == authored);
    CHECK_TRUE(runner.InspectLiveXaml(first, partId).has_value());
    CHECK_TRUE(!session.ExecuteCommand("xaml_live_tree_reveal", leftReq));
    CHECK_TRUE(detail::ReadFileUtf8(file) == save.xamlPayload);

    save.xamlPayload = authored;
    const auto brush = save.xamlPayload.find("SlateBlue");
    CHECK_TRUE(brush != std::string::npos);
    save.xamlPayload.replace(brush, 9u, "ForestGreen");
    CHECK_TRUE(session.ExecuteCommand("save_xaml", save));
    session.StepFrame(0.016f);
    const auto next = runner.LiveXamlWorldId();
    CHECK_TRUE(next != 0u && next != first);
    CHECK_TRUE(!session.ExecuteCommand("xaml_live_tree_select", leftReq));
    CHECK_TRUE(!session.ExecuteCommand("xaml_live_tree_reveal", leftReq));
    CHECK_TRUE(!runner.InspectLiveXaml(first, partId).has_value());

    EditorCommandPayload off{};
    off.SetExtraString("enabled", "0");
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", off));
    CHECK_TRUE(!runner.LiveXamlWorldId() && field("_liveXamlTreeCount") == 0);
    CHECK_TRUE(session.ExecuteCommand("play"));
    session.StepFrame(0.016f);
    const auto play = runner.LiveXamlWorldId();
    CHECK_TRUE(play != 0u && play != next);
    CHECK_TRUE(session.ExecuteCommand("xaml_live_tree_refresh", request("game", play)));
    CHECK_TRUE(field("_liveXamlTreeCount") > 0);
    CHECK_TRUE(session.ExecuteCommand("stop"));
    CHECK_TRUE(!runner.LiveXamlWorldId() && field("_liveXamlTreeCount") == 0);
    CHECK_TRUE(!session.ExecuteCommand("xaml_live_tree_select", request("game", play, left->id)));
    std::cout << "[PASS] Live XAML instances, native picking, provenance, rebuild and teardown.\n";
    return 0;
}
