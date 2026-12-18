int TestXamlRenderDiagnostics() {
    using namespace aero_studio;
    const ScopedTempDir project("xaml_render_diagnostics");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto page = project.path / "ui/DiagWindow.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(page, R"X(<Window x:Class="DiagFixture.DiagWindow"
    xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="640" Height="360">
    <Canvas Background="#152035">
        <Button x:Name="Probe" Canvas.Left="45" Canvas.Top="90" Width="120" Height="32" Content="Click" Click="OnClick"/>
        <Rectangle Canvas.Left="20" Canvas.Top="20" Width="120" Height="32" Fill="#75D3EC"/>
    </Canvas>
</Window>)X"));
    CHECK_TRUE(detail::WriteFileUtf8(project.path / "ui/DiagWindow.rs", R"RS(module DiagFixture;
import Aero.UI;
public partial class DiagWindow : Window {
    public int Hits = 0;
    public DiagWindow() { this.InitializeComponent(); }
    public void OnClick(object sender, RoutedEventArgs e) { this.Hits = this.Hits + 1; }
})RS"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;
    StudioWorkbenchSession session(cfg);
    std::string error;
    const bool ready = session.InitializeUI(&error);
    if (!ready) std::cerr << error << '\n';
    CHECK_TRUE(ready && session.AppHost().RootScriptObject().valid());
    CHECK_TRUE(session.OpenProject(project.path, &error));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    EditorCommandPayload open{};
    open.assetPath = "ui/DiagWindow.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    const auto frame = [&] {
        for (int i = 0; i < 4; ++i) session.StepFrame(0.016f);
    };
    frame();
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto source = session.XamlController().SourceText();
    const auto original = detail::ReadFileUtf8(page);
    const auto undo = session.TransactionBus().UndoCount();
    const auto redo = session.TransactionBus().RedoCount();
    CHECK_TRUE(!source.empty());
    const auto object = [&](const char* member) -> aero::ObjectRef {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(root, member, v)) {
            if (const auto* obj = std::get_if<aero::ObjectRef>(&v)) return *obj;
        }
        return {};
    };
    const auto visual = [&](aero::ObjectRef obj) -> aero::VisualNodeId {
        aero::UnifiedValue v{};
        aero::NativeHandle h{};
        if (!obj.valid() || !host.ReadScriptMember(obj, "__nativeHandle", v) || !v.tryGetNativeHandle(h)) return {};
        return host.World().ResolveHandle(h);
    };
    const auto gizmo = [&](aero::ObjectRef view) -> aero::VisualNodeId {
        aero::UnifiedValue v{};
        if (view.valid() && host.InvokeScriptMethod(view, "GizmoLayer", {}, &v)) {
            if (const auto* obj = std::get_if<aero::ObjectRef>(&v)) return visual(*obj);
        }
        return {};
    };
    const auto toggle = [&](const char* mode) {
        return host.InvokeScriptMethod(root, "ToggleXamlRenderDiagnostic",
            {aero::UnifiedValue{aero::StringValue{std::string_view{mode}}}});
    };
    const auto commands = [&](aero::VisualNodeId id) -> const aero::DrawingCommandList* {
        return host.DrawBuffer().FindCommands(id);
    };
    const auto contains = [&](aero::VisualNodeId id, std::string_view expected) {
        const auto* list = commands(id);
        return list && std::any_of(list->commands.begin(), list->commands.end(), [&](const auto& cmd) {
            return cmd.text.find(expected) != std::string::npos;
        });
    };
    const auto text = [&](const char* member) {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(root, member, v)) {
            if (const auto* s = std::get_if<aero::StringValue>(&v)) return s->str();
        }
        return std::string{};
    };
    const auto inlineView = object("XamlInlinePreviewSurface");
    const auto design = visual(object("XamlAdornerCanvas"));
    const auto overlay = gizmo(inlineView);
    const auto game = gizmo(object("GameViewport"));
    CHECK_TRUE(design.IsValid() && overlay.IsValid() && game.IsValid());
    CHECK_TRUE(!host.World().GetNode(overlay)->layout.isHitTestVisible);
    CHECK_TRUE(!host.World().GetNode(game)->layout.isHitTestVisible);
    CHECK_TRUE(!contains(design, "Action 95%"));
    CHECK_TRUE(toggle("safe"));
    CHECK_TRUE(toggle("hud"));
    CHECK_TRUE(toggle("bounds"));
    frame();
    CHECK_TRUE(contains(design, "Action 95% / Title 90%"));
    CHECK_TRUE(text("_xamlDiagInlineHud").empty() && text("_xamlDiagGameHud").empty());

    EditorCommandPayload preview{};
    preview.SetExtraInt("enabled", 1);
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", preview));
    frame();
    auto* sandbox = session.UiPreviewRunner().SandboxUiHost();
    CHECK_TRUE(sandbox && sandbox->World().LiveNodeCount() > 0);
    const std::string counts = text("_xamlDiagInlineHud");
    CHECK_TRUE(counts.find("Visual nodes " + std::to_string(sandbox->World().LiveNodeCount()) + " |") != std::string::npos);
    CHECK_TRUE(counts.find("Render nodes " + std::to_string(sandbox->RenderTree().NodeCount()) + " |") != std::string::npos);
    const auto triangleCount = counts.find("Recorded tri ");
    CHECK_TRUE(triangleCount != std::string::npos && std::stoull(counts.substr(triangleCount + 13u)) > 0u);
    CHECK_TRUE(!text("_xamlDiagInlineBounds").empty());
    CHECK_TRUE(contains(overlay, "GPU draw calls / layout timing: unavailable"));
    CHECK_TRUE(contains(overlay, "Action 95% / Title 90%"));

    using Q = aero::VisualLayoutRectQuery;
    const auto surface = visual(inlineView);
    const float x = host.World().GetLayoutRectScalar(surface, Q::ViewportX);
    const float y = host.World().GetLayoutRectScalar(surface, Q::ViewportY);
    const float w = host.World().GetLayoutRectScalar(surface, Q::ViewportWidth);
    const float h = host.World().GetLayoutRectScalar(surface, Q::ViewportHeight);
    CHECK_TRUE(w >= 210.0f && h >= 100.0f);
    const auto* guideList = commands(overlay);
    CHECK_TRUE(guideList && std::any_of(guideList->commands.begin(), guideList->commands.end(), [&](const auto& c) {
        return c.kind == aero::DrawCommandKind::DrawRect &&
            std::fabs(c.rect.x - w * 0.025f) < 0.5f && std::fabs(c.rect.height - h * 0.95f) < 0.5f;
    }));

    const auto probe = sandbox->FindVisualByOwnerName("Probe");
    CHECK_TRUE(probe.IsValid());
    const float nx = sandbox->World().GetLayoutRectScalar(probe, Q::ViewportX);
    const float ny = sandbox->World().GetLayoutRectScalar(probe, Q::ViewportY);
    const float nw = sandbox->World().GetLayoutRectScalar(probe, Q::ViewportWidth);
    const float nh = sandbox->World().GetLayoutRectScalar(probe, Q::ViewportHeight);
    const float scaleX = w / sandbox->Config().viewportWidth;
    const float scaleY = h / sandbox->Config().viewportHeight;
    CHECK_TRUE(std::any_of(guideList->commands.begin(), guideList->commands.end(), [&](const auto& c) {
        return c.kind == aero::DrawCommandKind::DrawRect &&
            std::fabs(c.rect.x - nx * scaleX) < 0.5f && std::fabs(c.rect.y - ny * scaleY) < 0.5f &&
            std::fabs(c.rect.width - nw * scaleX) < 0.5f && std::fabs(c.rect.height - nh * scaleY) < 0.5f;
    }));
    const float px = nx + 0.5f * nw;
    const float py = ny + 0.5f * nh;
    host.InjectClick(x + w * px / sandbox->Config().viewportWidth,
        y + h * py / sandbox->Config().viewportHeight, aero::PointerButton::Left);
    frame();
    aero::UnifiedValue hits{};
    std::int64_t hitsValue = 0;
    CHECK_TRUE(sandbox->ReadScriptMember(sandbox->RootScriptObject(), "Hits", hits) &&
        hits.tryGetInt64(hitsValue) && hitsValue == 1);

    CHECK_TRUE(toggle("hud") && toggle("bounds") && toggle("safe"));
    frame();
    CHECK_TRUE(!contains(overlay, "Visual nodes") && !contains(overlay, "Action 95%"));
    CHECK_TRUE(text("_xamlDiagInlineHud").empty() && text("_xamlDiagInlineBounds").empty());
    CHECK_TRUE(toggle("hud") && toggle("bounds") && toggle("safe"));
    frame();
    CHECK_TRUE(contains(overlay, "Visual nodes") && contains(overlay, "Action 95%"));
    preview.SetExtraInt("enabled", 0);
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", preview));
    frame();
    CHECK_TRUE(!session.UiPreviewRunner().IsRunning());
    CHECK_TRUE(text("_xamlDiagInlineHud").empty() && text("_xamlDiagInlineBounds").empty());

    CHECK_TRUE(session.ExecuteCommand("play"));
    frame();
    CHECK_TRUE(session.UiPreviewRunner().IsRunning());
    CHECK_TRUE(text("_xamlDiagGameHud").find("Visual nodes ") != std::string::npos);
    CHECK_TRUE(!text("_xamlDiagGameBounds").empty());
    CHECK_TRUE(session.ExecuteCommand("stop"));
    frame();
    CHECK_TRUE(text("_xamlDiagGameHud").empty() && text("_xamlDiagGameBounds").empty());
    CHECK_TRUE(session.XamlController().SourceText() == source && detail::ReadFileUtf8(page) == original);
    CHECK_TRUE(session.TransactionBus().UndoCount() == undo && session.TransactionBus().RedoCount() == redo);
    std::cout << "[PASS] XAML render diagnostics are live, non-intercepting, and view-only.\n";
    return 0;
}
