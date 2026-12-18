int TestXamlCanvasPropertySafety() {
    using namespace aero_studio;
    ScopedTempDir temp("xaml_canvas_safety");
    WorkbenchConfig config{};
    config.studioRootDir = temp.path;
    config.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    config.headless = true;
    config.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(config);
    auto& ctrl = session.XamlController();
    const auto id = [&](const char* name) { return ctrl.Dom().FindElementByName(name); };
    const auto prop = [&](const char* name, const char* key) { return ctrl.Dom().GetAttributeValue(id(name), key); };
    const auto open = [&](const std::string& source, const char* name = "B") {
        if (!ctrl.LoadSource(source) || id(name) < 0) return false;
        ctrl.SelectElement(id(name));
        (void)ctrl.ComputeFallbackVisualBounds(800.0f, 600.0f);
        return true;
    };
    const auto geometry = [&](int handle, float x, float y) {
        EditorCommandPayload p;
        p.xamlHandleIndex = handle;
        p.xamlResizeDx = x;
        p.xamlResizeDy = y;
        p.SetExtraInt("gridStep", 1);
        return session.ExecuteCommand("xaml_resize_selected", p);
    };

    const std::string move = R"x(<Canvas xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Button x:Name="B" Canvas.Left="{Binding X}" Canvas.Top="10" Width="90" Height="20"/></Canvas>)x";
    CHECK_TRUE(open(move));
    CHECK_TRUE(!geometry(-1, 2, 0) && ctrl.SourceText() == move);
    CHECK_TRUE(geometry(-1, 0, 1));
    CHECK_TRUE(prop("B", "Canvas.Left") == "{Binding X}");
    CHECK_TRUE(prop("B", "Canvas.Top") == "11");
    const auto firstMove = ctrl.SourceText();
    CHECK_TRUE(geometry(-1, 0, 2));
    CHECK_TRUE(prop("B", "Canvas.Left") == "{Binding X}" && prop("B", "Canvas.Top") == "13");
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == firstMove);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == move);

    CHECK_TRUE(open(R"x(<Canvas xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Button x:Name="B" Canvas.Left="15" Canvas.Top="{Binding Y}" Width="90" Height="20"/></Canvas>)x"));
    CHECK_TRUE(geometry(3, 10, 0));
    CHECK_TRUE(prop("B", "Canvas.Left") == "25" && prop("B", "Width") == "80");
    CHECK_TRUE(prop("B", "Canvas.Top") == "{Binding Y}");
    const std::string noMargin = R"x(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Button x:Name="B" Margin="{Binding Insets}" Width="{Binding W}" Height="20"/></Grid>)x";
    CHECK_TRUE(open(noMargin));
    CHECK_TRUE(!geometry(-1, 5, 10) && !geometry(4, 10, 0) && ctrl.SourceText() == noMargin);

    const std::string original = R"x(<Canvas xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Grid x:Name="B"><TextBox x:Name="Value"/><TextBlock Text="{Binding ElementName=Value, Path=Text}"/><TextBlock Tag="{Binding Source={x:Reference Value}}"/><TextBlock Text="{Binding ElementName=External, Path=Text}"/></Grid><TextBox x:Name="External"/><TextBox x:Name="Value_Copy"/></Canvas>)x";
    CHECK_TRUE(open(original));
    CHECK_TRUE(session.ExecuteCommand("xaml_duplicate_selected"));
    CHECK_TRUE(id("B_Copy") >= 0 && id("Value_Copy2") >= 0);
    CHECK_TRUE(ctrl.SourceText().find("ElementName=Value_Copy2") != std::string::npos);
    CHECK_TRUE(ctrl.SourceText().find("{x:Reference Value_Copy2}") != std::string::npos);
    CHECK_TRUE(ctrl.SourceText().find("ElementName=External", ctrl.SourceText().find("B_Copy")) != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == original);

    const std::string locked = R"x(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Button x:Name="B"/></Grid>)x";
    CHECK_TRUE(open(locked));
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_element_locked") && ctrl.IsElementLocked(id("B")));
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == locked && !ctrl.IsElementLocked(id("B")));
    CHECK_TRUE(session.ExecuteCommand("redo") && ctrl.IsElementLocked(id("B")));

    CHECK_TRUE(open(R"x(<Canvas xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Button x:Name="B" Canvas.Left="85" Canvas.Top="65" Width="90" Height="20"/></Canvas>)x"));
    const auto ungrouped = ctrl.SourceText();
    CHECK_TRUE(session.ExecuteCommand("xaml_wrap_selected"));
    CHECK_TRUE(ctrl.SelectedElementId() == ctrl.Dom().GetElement(id("B"))->parentId);
    CHECK_TRUE(session.ExecuteCommand("xaml_unwrap_selected"));
    CHECK_TRUE(prop("B", "Canvas.Left") == "85" && prop("B", "Canvas.Top") == "65");
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() != ungrouped);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == ungrouped);
    const std::string withScope = R"x(<Canvas xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Grid DataContext="{Binding Context}" Canvas.Left="85"><Grid.Resources><SolidColorBrush x:Key="Ink" Color="Red"/></Grid.Resources><Button x:Name="B" Background="{StaticResource Ink}"/></Grid></Canvas>)x";
    CHECK_TRUE(open(withScope));
    ctrl.SelectElement(ctrl.Dom().GetElement(id("B"))->parentId);
    CHECK_TRUE(!session.ExecuteCommand("xaml_unwrap_selected") && ctrl.SourceText() == withScope);
    const std::string grid = R"x(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions><Button x:Name="B" Grid.Column="1" Margin="{Binding Insets}"/></Grid>)x";
    CHECK_TRUE(open(grid) && session.ExecuteCommand("xaml_wrap_selected"));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(ctrl.Dom().GetElement(id("B"))->parentId, "Grid.Column") == "1");
    CHECK_TRUE(session.ExecuteCommand("xaml_unwrap_selected"));
    CHECK_TRUE(prop("B", "Grid.Column") == "1" && prop("B", "Margin") == "{Binding Insets}");

    const std::string transform = R"x(<Canvas xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Button x:Name="B"><Button.RenderTransform><TransformGroup><TranslateTransform X="5"/><!-- order matters --><ScaleTransform x:Name="Zoom" ScaleX="{Binding Scale}" ScaleY="2"/></TransformGroup></Button.RenderTransform></Button></Canvas>)x";
    CHECK_TRUE(open(transform));
    EditorCommandPayload xf;
    xf.SetExtraInt("tx", 12);
    CHECK_TRUE(session.ExecuteCommand("xaml_set_transform_2d", xf));
    auto expected = transform;
    expected.replace(expected.find("X=\"5\""), 5u, "X=\"12\"");
    CHECK_TRUE(ctrl.SourceText() == expected && id("Zoom") >= 0);
    EditorCommandPayload scale;
    scale.SetExtraInt("sx", 3);
    CHECK_TRUE(!session.ExecuteCommand("xaml_set_transform_2d", scale) && ctrl.SourceText() == expected);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == transform);

    const std::string multi = R"x(<Canvas xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:d="http://schemas.microsoft.com/expression/blend/2008"><Grid x:Name="B"><Button x:Name="Child"/></Grid><Button x:Name="C"/><Button x:Name="Locked" d:IsLocked="True"/></Canvas>)x";
    CHECK_TRUE(open(multi));
    for (const char* name : {"Child", "C", "Locked"}) ctrl.ToggleSelectElement(id(name));
    CHECK_TRUE(session.ExecuteCommand("xaml_delete_selected"));
    CHECK_TRUE(id("B") < 0 && id("Child") < 0 && id("C") < 0 && id("Locked") >= 0);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == multi);
    CHECK_TRUE(session.ExecuteCommand("redo") && id("C") < 0 && id("Locked") >= 0);

    std::cout << "[PASS] XAML canvas binding-safe gestures, clone, locks, grouping, transform and selection.\n";
    return 0;
}
