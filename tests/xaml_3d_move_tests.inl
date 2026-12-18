int TestXaml3DMoveThroughShell() {
    using namespace aero_studio;
    using Q = aero::VisualLayoutRectQuery;
    const ScopedTempDir project("xaml_projected_3d_move");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding",
        project.path, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);
    const auto page = project.path / "ui/ThreeDMove.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(page, R"X(<Grid Width="420" Height="250"
      xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
      xmlns:aero="clr-namespace:AeroGUIExtensions">
      <Grid.Resources>
        <Storyboard x:Key="Intro"><DoubleAnimation Storyboard.TargetName="Panel"
            Storyboard.TargetProperty="(aero:Element.Transform3D).(aero:CompositeTransform3D.RotationY)"
            To="38" Duration="0:0:1"/></Storyboard>
      </Grid.Resources>
      <Viewbox Stretch="Uniform">
        <Canvas Width="650" Height="380">
          <Border x:Name="Panel" Canvas.Left="205" Canvas.Top="112" Width="160" Height="132" Background="#FF5267B8">
            <Border.Transform3D><aero:CompositeTransform3D TranslateX="3" TranslateY="-5" TranslateZ="17"
                RotationY="-32" CenterX="75" CenterY="55" ScaleY="1.25"/></Border.Transform3D>
            <TextBlock Text="Projected" Foreground="White"/>
          </Border>
          <Border x:Name="Bound" Canvas.Left="30" Canvas.Top="16" Width="100" Height="80" Background="Blue">
            <Border.Transform3D><aero:CompositeTransform3D TranslateX="{Binding Distance}" RotationY="15"/></Border.Transform3D>
          </Border>
        </Canvas>
      </Viewbox>
    </Grid>)X"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;
    cfg.dpiScale = 2.0f;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string err;
    const bool started = session.InitializeUI(&err);
    if (!started) std::cerr << err << '\n';
    CHECK_TRUE(started && session.OpenProject(project.path, &err) && session.ApplyLayoutPreset("ui"));
    EditorCommandPayload open{};
    open.assetPath = "ui/ThreeDMove.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    auto& host = session.AppHost();
    auto& xaml = session.XamlController();
    const auto shell = host.RootScriptObject();
    const auto step = [&] { for (int i = 0; i < 3; ++i) session.StepFrame(0.016f); };
    step();
    const auto canvas = detail::ResolveScriptElementVisualNode(host, shell, "XamlAdornerCanvas");
    const auto mounted = detail::ResolveScriptElementVisualNode(host, shell, "XamlLiveCanvasHost");
    const float dpi = host.WindowHost().DpiScale();
    CHECK_TRUE(canvas.IsValid() && mounted.IsValid() && std::abs(dpi - 2.0f) < 0.001f);
    const auto num = [&](const char* member) {
        aero::UnifiedValue v{};
        float f = -100000.0f;
        if (host.ReadScriptMember(shell, member, v)) (void)v.tryGetFloat(f);
        return f;
    };
    const auto select = [&](const char* name) {
        EditorCommandPayload p{};
        p.SetExtraInt("elementId", xaml.Dom().FindElementByName(name));
        return session.ExecuteCommand("xaml_select_element", p);
    };
    const auto snapshot = [&] {
        const auto sel = xaml_transform_3d::Inspect(xaml, page.generic_string());
        return xaml_move_3d::Build(xaml, host.World(), mounted, sel);
    };
    const auto input = [&](const xaml_move_3d::Axis& axis, int i) {
        const auto tangent = axis.Tangent();
        const auto speed = axis.ScreenUnitsPerDip();
        const auto zoom = num("_xamlArtboardZoom");
        const auto length = i == 2 ? 67.0f : 44.0f;
        const float vx = tangent.x / speed;
        const float vy = tangent.y / speed;
        return std::array<float, 4>{
            (host.World().GetLayoutRectScalar(canvas, Q::ViewportX) + num("_xamlPanX") +
                zoom * axis.origin.x / axis.origin.w + vx * length) * dpi,
            (host.World().GetLayoutRectScalar(canvas, Q::ViewportY) + num("_xamlPanY") +
                zoom * axis.origin.y / axis.origin.w + vy * length) * dpi,
            vx * 19.0f * dpi, vy * 19.0f * dpi};
    };
    const std::string before = xaml.SourceText();
    const auto undo = session.TransactionBus().UndoCount();
    CHECK_TRUE(select("Panel"));
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SelectXamlModalTool", {aero::UnifiedValue{aero::StringValue{std::string_view{"move3d"}}}}));
    step();
    for (int i = 0; i < 3; ++i) {
        const float desiredZoom = i == 1 ? 0.60f : 0.82f;
        CHECK_TRUE(host.InvokeScriptMethod(shell, "SetXamlArtboardZoom", {aero::UnifiedValue{aero::FloatValue{desiredZoom}}}));
        step();
        CHECK_TRUE(session.ExecuteCommand("xaml_refresh_bounds"));
        step();
        const auto projection = snapshot();
        CHECK_TRUE(projection && projection->axes[i].editable);
        const auto& axis = projection->axes[i];
        const auto pt = input(axis, i);
        const auto zoom = num("_xamlArtboardZoom");
        CHECK_TRUE(zoom > 0.0f);
        CHECK_TRUE(pt[0] > 0.0f && pt[0] < cfg.windowWidth && pt[1] > 0.0f && pt[1] < cfg.windowHeight);
        host.InjectClick(pt[0], pt[1], aero::PointerButton::Left); step();
        CHECK_TRUE(xaml.SourceText() == before && session.TransactionBus().UndoCount() == undo);
        host.InjectPointerButton(pt[0], pt[1], aero::PointerButton::Left, true); step();
        host.InjectPointerMove(pt[0] + pt[2], pt[1] + pt[3]); step();
        CHECK_TRUE(xaml.SourceText() == before && session.TransactionBus().UndoCount() == undo);
        host.InjectKey(aero::KeyCode::Escape, true); step();
        host.InjectKey(aero::KeyCode::Escape, false); step();
        host.InjectPointerButton(pt[0] + pt[2], pt[1] + pt[3], aero::PointerButton::Left, false); step();
        CHECK_TRUE(xaml.SourceText() == before && session.TransactionBus().UndoCount() == undo);
        host.InjectPointerButton(pt[0], pt[1], aero::PointerButton::Left, true); step();
        host.InjectPointerMove(pt[0] + pt[2], pt[1] + pt[3]); step();
        host.InjectPointerButton(pt[0] + pt[2], pt[1] + pt[3], aero::PointerButton::Left, false); step();
        const auto expectedDelta = axis.Solve(19.0f / zoom);
        CHECK_TRUE(expectedDelta.has_value());
        const auto now = xaml_transform_3d::Inspect(xaml, page.generic_string());
        float result = 0;
        CHECK_TRUE(xaml_vfx::Number(now.fields[3+i].value, -100000.0f, 100000.0f, &result));
        if (std::abs(result - axis.value - *expectedDelta) > 2.5f)
            std::cerr << "3D axis " << i << " base=" << axis.value << " result=" << result
                      << " wanted delta=" << *expectedDelta << " pointer=" << pt[0] << "," << pt[1] << '\n';
        CHECK_TRUE(std::abs(result - axis.value - *expectedDelta) <= 2.5f);
        CHECK_TRUE(session.TransactionBus().UndoCount() == undo + 1u);
        auto expected = xaml.Dom();
        CHECK_TRUE(expected.SetAttributeInPlace(now.object, xaml_move_3d::kTranslate[i],
            i == 0 ? "3" : i == 1 ? "-5" : "17"));
        CHECK_TRUE(expected.SourceText() == before);
        CHECK_TRUE(session.ExecuteCommand("undo") && xaml.SourceText() == before);
        step();
    }
    CHECK_TRUE(select("Bound")); step();
    const auto bound = snapshot();
    CHECK_TRUE(bound && !bound->axes[0].editable && bound->axes[1].editable);
    CHECK_TRUE(detail::ReadFileUtf8(page) == before);
    return 0;
}
