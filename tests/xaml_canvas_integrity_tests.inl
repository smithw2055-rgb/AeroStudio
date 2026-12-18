// Drive the real XAML shell's Direct Selection gesture, then exercise the
// workbench command dispatched by the outline drop handler.
int TestXamlCanvasIntegrity() {
    using namespace aero_studio;
    const ScopedTempDir project("xaml_canvas_integrity");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto paths = project.path / "ui/IntegrityPaths.xaml";
    const auto outline = project.path / "ui/IntegrityOutline.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(paths, R"X(<Canvas Width="280" Height="160"
      xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <Path x:Name="Open" Data="M2.25,3.5 L40.125,7 L20,45" Width="60" Height="60" Stroke="Red" StrokeThickness="2"/>
      <Path x:Name="Curve" Data="M2,3 C12,17 25,19 42,43 L25,55 Z" Width="60" Height="60"
            Canvas.Left="75" Stroke="Blue" Stretch="Fill" StrokeThickness="2"/>
      <Path x:Name="Relative" Data="m2,3 l38,4 l-20,38" Width="60" Height="60"
            Canvas.Left="150" Stroke="Green" StrokeThickness="2"/>
    </Canvas>)X"));
    CHECK_TRUE(detail::WriteFileUtf8(outline, R"X(<Grid
      xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <Grid.Resources>
        <SolidColorBrush x:Key="Ink" Color="Blue"/>
        <ControlTemplate x:Key="Chrome" TargetType="Button"><Grid x:Name="Inside"><Button x:Name="Part"/></Grid></ControlTemplate>
      </Grid.Resources>
      <Grid x:Name="Source">
        <Button x:Name="Safe" Margin="{Binding Insets}" Background="{StaticResource Ink}"
                Tag="keep
    inner spacing"/>
        <Button x:Name="Second"/>
        <Button x:Name="Third"/>
      </Grid>
      <StackPanel x:Name="Flow"/>
      <Canvas x:Name="Slots"><Button x:Name="Anchored" Canvas.Left="{Binding X}"/></Canvas>
      <Canvas x:Name="Slots2"/>
      <Grid x:Name="Local" DataContext="{Binding Inventory}"><TextBlock x:Name="InContext" Text="{Binding Caption}"/></Grid>
      <Grid x:Name="ResourceBox"><Grid.Resources><SolidColorBrush x:Key="Ink" Color="Red"/></Grid.Resources>
          <Button x:Name="UsesLocalInk" Background="{StaticResource Ink}"/>
      </Grid>
      <Grid x:Name="NamespaceBox" xmlns:p="clr-namespace:Different"><Button x:Name="InheritedPrefix"/></Grid>
      <Border x:Name="AlreadyOccupied"><Button x:Name="OriginalChild"/></Border>
      <Button x:Name="HasTemplate" Template="{StaticResource Chrome}"/>
    </Grid>)X"));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    auto open = [&](const char* asset) {
        EditorCommandPayload p{};
        p.assetPath = asset;
        return session.ExecuteCommand("open_asset", p);
    };
    CHECK_TRUE(open("ui/IntegrityPaths.xaml"));
    const auto step = [&] { session.StepFrame(0.016f); };
    step(); step();
    auto& ctrl = session.XamlController();
    auto& host = session.AppHost();
    const auto rootObj = host.RootScriptObject();
    CHECK_TRUE(rootObj.valid());

    const auto id = [&](const char* name) { return ctrl.Dom().FindElementByName(name); };
    const auto select = [&](const char* name) {
        EditorCommandPayload p{};
        const auto element = id(name);
        p.SetExtraInt("elementId", element);
        return element >= 0 && (ctrl.SelectedElementId() == element || session.ExecuteCommand("xaml_select_element", p));
    };
    const auto str = [](std::string_view s) { return aero::UnifiedValue{aero::StringValue{s}}; };
    CHECK_TRUE(host.InvokeScriptMethod(rootObj, "SelectXamlModalTool", {str("direct")}, nullptr));
    aero::UnifiedValue cv{}, nhv{};
    CHECK_TRUE(host.ReadScriptMember(rootObj, "XamlAdornerCanvas", cv));
    const auto* canvas = std::get_if<aero::rs_rt::ObjectRef>(&cv);
    aero::NativeHandle nh{};
    CHECK_TRUE(canvas && host.ReadScriptMember(*canvas, "__nativeHandle", nhv) && nhv.tryGetNativeHandle(nh));
    const auto canvasNode = host.World().ResolveHandle(nh);
    CHECK_TRUE(canvasNode.IsValid());
    const auto rect = [&](aero::VisualLayoutRectQuery q) { return host.World().GetLayoutRectScalar(canvasNode, q); };
    const auto readFloat = [&](const char* member) {
        aero::UnifiedValue v{};
        float f = -999999.0f;
        if (host.ReadScriptMember(rootObj, member, v)) (void)v.tryGetFloat(f);
        return f;
    };
    const auto pathBefore = ctrl.SourceText();
    const auto pathUndo = session.TransactionBus().UndoCount();
    const auto pathDisk = detail::ReadFileUtf8(paths);
    for (const char* name : {"Open", "Curve", "Relative"}) {
        CHECK_TRUE(select(name));
        step();
        aero::UnifiedValue guarded{};
        CHECK_TRUE(host.InvokeScriptMethod(rootObj, "IsXamlPathSourceEditOnly", {}, &guarded));
        const auto* enabled = std::get_if<bool>(&guarded);
        CHECK_TRUE(enabled);
        const bool relative = std::string_view(name) == "Relative";
        if (relative) CHECK_TRUE(*enabled);
        const auto zoom = readFloat("_xamlArtboardZoom");
        const auto x = rect(aero::VisualLayoutRectQuery::ViewportX) + readFloat("_xamlPanX") +
            (readFloat("_xamlAdornerX") + 2.25f) * zoom;
        const auto y = rect(aero::VisualLayoutRectQuery::ViewportY) + readFloat("_xamlPanY") +
            (readFloat("_xamlAdornerY") + 3.5f) * zoom;
        CHECK_TRUE(zoom > 0.0f && x > 0.0f && y > 0.0f);
        host.InjectClick(x, y, aero::PointerButton::Left);
        step();
        CHECK_TRUE(ctrl.SourceText() == pathBefore && session.TransactionBus().UndoCount() == pathUndo);
        if (!relative) continue;
        host.InjectPointerButton(x, y, aero::PointerButton::Left, true);
        step();
        host.InjectPointerMove(x + 12.0f, y + 10.0f);
        step();
        host.InjectPointerButton(x + 12.0f, y + 10.0f, aero::PointerButton::Left, false);
        step();
        CHECK_TRUE(ctrl.SourceText() == pathBefore && detail::ReadFileUtf8(paths) == pathDisk);
        CHECK_TRUE(session.TransactionBus().UndoCount() == pathUndo);
    }
    EditorCommandPayload draw{};
    draw.textPayload = "PathChamfer";
    draw.xamlClickX = 50;
    draw.xamlClickY = 80;
    draw.xamlResizeDx = 100;
    draw.xamlResizeDy = 50;
    CHECK_TRUE(session.ExecuteCommand("xaml_draw_insert", draw));
    CHECK_TRUE(ctrl.SourceText().find("H220") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == pathBefore);

    CHECK_TRUE(open("ui/IntegrityOutline.xaml"));
    const auto reparent = [&](const char* element, const char* parent, int slot = -1) {
        const auto from = id(element);
        const auto to = id(parent);
        EditorCommandPayload payload{};
        payload.SetExtraInt("elementId", from);
        payload.SetExtraInt("newParentId", to);
        payload.SetExtraInt("insertIndex", slot);
        return from >= 0 && to >= 0 && session.ExecuteCommand("xaml_reparent_or_reorder", payload);
    };
    const auto outlineBefore = ctrl.SourceText();
    const auto outlineDisk = detail::ReadFileUtf8(outline);
    const auto undoBefore = session.TransactionBus().UndoCount();
    CHECK_TRUE(!reparent("Safe", "Source", 1)); // Drop immediately after itself.
    CHECK_TRUE(!reparent("Anchored", "Flow")); // Bound Canvas.Left would stop applying.
    CHECK_TRUE(!reparent("InContext", "Flow"));
    CHECK_TRUE(!reparent("UsesLocalInk", "Flow"));
    CHECK_TRUE(!reparent("InheritedPrefix", "Flow"));
    CHECK_TRUE(!reparent("Part", "Flow"));
    CHECK_TRUE(!reparent("Safe", "AlreadyOccupied"));
    CHECK_TRUE(ctrl.SourceText() == outlineBefore && session.TransactionBus().UndoCount() == undoBefore);
    CHECK_TRUE(detail::ReadFileUtf8(outline) == outlineDisk);

    const auto nodeParent = [&](const char* name) {
        const auto* node = ctrl.Dom().GetElement(id(name));
        return node ? node->parentId : -1;
    };
    CHECK_TRUE(reparent("Safe", "Source", 2)); // Insert after Second, before Third.
    {
        const auto* parent = ctrl.Dom().GetElement(id("Source"));
        CHECK_TRUE(parent && parent->children.size() == 3u);
        CHECK_TRUE(parent->children[0] == id("Second") && parent->children[1] == id("Safe"));
    }
    CHECK_TRUE(ctrl.SelectedElementId() == id("Safe"));
    CHECK_TRUE(session.TransactionBus().UndoCount() == undoBefore + 1u);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == outlineBefore);
    CHECK_TRUE(reparent("Safe", "Flow"));
    CHECK_TRUE(nodeParent("Safe") == id("Flow") && ctrl.SelectedElementId() == id("Safe"));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(id("Safe"), "Margin") == "{Binding Insets}");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(id("Safe"), "Background") == "{StaticResource Ink}");
    CHECK_TRUE(ctrl.SourceText().find("Tag=\"keep\n    inner spacing\"") != std::string::npos);
    const auto moved = ctrl.SourceText();
    CHECK_TRUE(session.TransactionBus().UndoCount() == undoBefore + 1u);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == outlineBefore);
    CHECK_TRUE(session.ExecuteCommand("redo") && ctrl.SourceText() == moved);
    CHECK_TRUE(reparent("Anchored", "Slots2"));
    CHECK_TRUE(nodeParent("Anchored") == id("Slots2"));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(id("Anchored"), "Canvas.Left") == "{Binding X}");
    CHECK_TRUE(detail::ReadFileUtf8(outline) == outlineDisk);

    std::cout << "[PASS] XAML Path gestures and outline preserve source, bindings, context, and undo.\n";
    return 0;
}
