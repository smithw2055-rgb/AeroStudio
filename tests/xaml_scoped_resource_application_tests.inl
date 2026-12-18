int TestXamlScopedResourceApplication() {
    using namespace aero_studio;
    const ScopedTempDir project("xaml_scoped_resource");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto page = project.path / "ui/ResourcePage.xaml";
    const auto first = project.path / "ui/First.xaml";
    const auto last = project.path / "ui/Last.xaml";
    const std::string firstText = R"X(<ResourceDictionary xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><SolidColorBrush x:Key="Accent" Color="#FF1122EE"/><SolidColorBrush x:Key="Local" Color="#FF111111"/></ResourceDictionary>)X";
    const std::string lastText = R"X(<ResourceDictionary xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><SolidColorBrush x:Key="Accent" Color="#FFCC3311"/></ResourceDictionary>)X";
    const std::string sourceText = R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
  <Grid.Resources><ResourceDictionary>
    <ResourceDictionary.MergedDictionaries><ResourceDictionary Source="First.xaml"/><ResourceDictionary Source="Last.xaml"/></ResourceDictionary.MergedDictionaries>
    <SolidColorBrush x:Key="Local" Color="#FFBB8923"/>
    <SolidColorBrush x:Key="Button" Color="#FF445566"/>
    <SolidColorBrush x:Key="Aliased" Color="#FF224466"/>
    <SolidColorBrush x:Key="Duplicate" Color="#FF00FF00"/>
    <SolidColorBrush x:Key="Duplicate" Color="#FFFF0000"/>
  </ResourceDictionary></Grid.Resources>
  <StackPanel>
    <Border x:Name="Target" Width="88" Height="28" Background="#FF334455"/>
    <Border x:Name="Bound" Width="88" Height="28" Background="{Binding Ink}"/>
    <Border x:Name="Dynamic" Width="88" Height="28" Background="{DynamicResource Accent}"/>
    <Border x:Name="Object" Width="88" Height="28"><Border.Background><SolidColorBrush Color="#FFAA0011"/></Border.Background></Border>
    <Border x:Name="Inner" Width="88" Height="28">
      <Border.Resources><SolidColorBrush x:Key="Accent" Color="#FF22EE11"/><SolidColorBrush x:Key="Local" Color="#FF48B969"/><Style TargetType="Button"/><SolidColorBrush Key="Aliased" Color="#FFFF0011"/></Border.Resources>
      <Border x:Name="Nested" Width="32" Height="24" Background="#FF223344"/>
    </Border>
  </StackPanel>
</Grid>)X";
    const auto unrelated = project.path / "ui/Unmerged.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(page, sourceText));
    CHECK_TRUE(detail::WriteFileUtf8(first, firstText));
    CHECK_TRUE(detail::WriteFileUtf8(last, lastText));
    CHECK_TRUE(detail::WriteFileUtf8(unrelated, R"X(<ResourceDictionary xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><SolidColorBrush x:Key="Unused" Color="#FF123456"/></ResourceDictionary>)X"));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    cfg.windowWidth = 1560u;
    cfg.windowHeight = 990u;
    StudioWorkbenchSession session(cfg);
    std::string error;
    const bool ready = session.InitializeUI(&error);
    if (!ready) std::cerr << error << '\n';
    CHECK_TRUE(ready && session.OpenProject(project.path, &error) && session.ApplyLayoutPreset("ui"));
    EditorCommandPayload opening{};
    opening.assetPath = "ui/ResourcePage.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", opening));
    auto& ctrl = session.XamlController();
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    const auto step = [&] { for (int i = 0; i < 4; ++i) session.StepFrame(0.016f); };
    step();
    const auto before = ctrl.SourceText();
    const auto diskPage = detail::ReadFileUtf8(page);
    const auto diskFirst = detail::ReadFileUtf8(first);
    const auto diskLast = detail::ReadFileUtf8(last);
    const auto undo = session.TransactionBus().UndoCount();
    const auto& index = session.XamlTemplatesAndResources().ResourceIndex();
    const auto find = [&](std::string_view key, std::string_view file, std::string_view value = {}) {
        for (const auto& row : index.Entries()) {
            if (row.key == key && row.relPath == file && (value.empty() || row.previewValue == value))
                return row.sourceIdentity;
        }
        return std::string{};
    };
    const auto one = find("Accent", "ui/First.xaml");
    const auto two = find("Accent", "ui/Last.xaml");
    const auto nested = find("Accent", "ui/ResourcePage.xaml", "#FF22EE11");
    const auto nestedLocal = find("Local", "ui/ResourcePage.xaml", "#FF48B969");
    CHECK_TRUE(!one.empty() && !two.empty() && !nested.empty() && !nestedLocal.empty() && one != two && two != nested);
    const auto select = [&](const char* name) {
        const auto elem = ctrl.Dom().FindElementByName(name);
        if (elem < 0) return false;
        if (ctrl.SelectedElementId() == elem) return true;
        EditorCommandPayload args{};
        args.SetExtraInt("elementId", elem);
        return session.ExecuteCommand("xaml_select_element", args);
    };
    const auto version = [&] { return XamlResourceGraphIndex::DocumentIdentity(session.ActiveXamlPath(), ctrl.SourceText()); };
    const auto apply = [&](const std::string& row, const char* name, const char* property, std::string document = {}) {
        if (!select(name)) return false;
        EditorCommandPayload p{};
        p.extras["resourceRef"] = row;
        p.extras["document"] = document.empty() ? version() : document;
        p.SetExtraInt("elementId", ctrl.Dom().FindElementByName(name));
        p.propPath = property;
        return session.ExecuteCommand("xaml_apply_scoped_resource", p);
    };

    CHECK_TRUE(!apply(one, "Target", "Background")); // Last merge is the actual winner.
    CHECK_TRUE(!apply(two, "Nested", "Background")); // Nearest Resources wins.
    CHECK_TRUE(!apply(nested, "Target", "Background")); // A sibling scope is not visible.
    CHECK_TRUE(!apply(find("Button", "ui/ResourcePage.xaml"), "Nested", "Background")); // Implicit Style key.
    CHECK_TRUE(!apply(find("Aliased", "ui/ResourcePage.xaml"), "Nested", "Background")); // Runtime accepts bare Key.
    CHECK_TRUE(!apply(two, "Target", "Width"));
    CHECK_TRUE(!apply(two, "Target", "Background", "stale-document"));
    CHECK_TRUE(!apply(two, "Bound", "Background"));
    CHECK_TRUE(!apply(two, "Dynamic", "Background"));
    CHECK_TRUE(!apply(two, "Object", "Background"));
    CHECK_TRUE(!apply(find("Duplicate", "ui/ResourcePage.xaml"), "Target", "Background"));
    CHECK_TRUE(!apply(find("Unused", "ui/Unmerged.xaml"), "Target", "Background"));
    CHECK_TRUE(!apply(find("Local", "ui/First.xaml"), "Target", "Background")); // Direct owner beats merges.
    CHECK_TRUE(ctrl.SourceText() == before && session.TransactionBus().UndoCount() == undo);

    CHECK_TRUE(apply(two, "Target", "Background"));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(ctrl.Dom().FindElementByName("Target"), "Background") == "{StaticResource Accent}");
    CHECK_TRUE(session.TransactionBus().UndoCount() == undo + 1u);
    const auto applied = ctrl.SourceText();
    EditorCommandPayload live{};
    live.SetExtraInt("enabled", 1);
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", live));
    step();
    const auto* sandbox = session.UiPreviewRunner().SandboxUiHost();
    CHECK_TRUE(sandbox);
    const auto* resolved = sandbox->World().GetNode(sandbox->FindVisualByOwnerName("Target"));
    CHECK_TRUE(resolved && resolved->box.bgRgba == aero::ParseColorRgba32("#FFCC3311"));
    live.SetExtraInt("enabled", 0);
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", live));
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == before);
    CHECK_TRUE(session.ExecuteCommand("redo") && ctrl.SourceText() == applied);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == before);

    EditorCommandPayload color{};
    color.textPayload = "#FF00ACCC";
    color.extras["resourceRef"] = two;
    CHECK_TRUE(!session.ExecuteCommand("xaml_update_resource_token", color));
    color.extras["resourceRef"] = nestedLocal;
    CHECK_TRUE(session.ExecuteCommand("xaml_update_resource_token", color));
    CHECK_TRUE(ctrl.SourceText().find(R"(x:Key="Local" Color="#FF00ACCC")") != std::string::npos);
    CHECK_TRUE(ctrl.SourceText().find(R"(x:Key="Local" Color="#FFBB8923")") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == before);

    // Restore a single selected target and use the real Workbench mouse loop.
    CHECK_TRUE(select("Target"));
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SelectXamlLeftSubTab",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Resources"}}}}));
    step();
    auto visual = [&](aero::ObjectRef object) -> aero::VisualNodeId {
        aero::UnifiedValue value{};
        aero::NativeHandle h{};
        return object.valid() && host.ReadScriptMember(object, "__nativeHandle", value) && value.tryGetNativeHandle(h)
            ? host.World().ResolveHandle(h) : aero::VisualNodeId{};
    };
    const auto object = [&](const char* field) -> aero::ObjectRef {
        aero::UnifiedValue value{};
        if (host.ReadScriptMember(shell, field, value)) {
            if (const auto* p = std::get_if<aero::ObjectRef>(&value)) return *p;
        }
        return {};
    };
    const auto resources = visual(object("_projectResourcesList"));
    CHECK_TRUE(resources.IsValid());
    aero::VisualNodeId label{};
    std::vector<aero::VisualNodeId> walk{resources};
    for (std::size_t i = 0; i < walk.size() && !label.IsValid(); ++i) {
        if (const auto* n = host.World().GetNode(walk[i])) {
            if (n->HasTextData() && n->Text().text.find("Accent") == 0u && n->Text().text.find("#FFCC3311") != std::string::npos) { label = walk[i]; break; }
            for (auto child : n->children) walk.push_back(child);
        }
    }
    aero::VisualNodeId slot{};
    const auto props = visual(object("_xamlPropsPanel"));
    CHECK_TRUE(props.IsValid());
    walk = {props};
    for (std::size_t i = 0; i < walk.size() && !slot.IsValid(); ++i) {
        if (const auto* n = host.World().GetNode(walk[i])) {
            if (n->HasTextData() && n->Text().text == "Bg") { slot = n->parent; break; }
            for (auto child : n->children) walk.push_back(child);
        }
    }
    CHECK_TRUE(label.IsValid()); // Actual merged-definition label in the Project Resources surface.
    CHECK_TRUE(slot.IsValid());  // Actual Inspector Background slot.
    using Q = aero::VisualLayoutRectQuery;
    const auto x = [&](auto node) { return host.World().GetLayoutRectScalar(node, Q::ViewportX) +
        host.World().GetLayoutRectScalar(node, Q::ViewportWidth) * 0.5f; };
    const auto y = [&](auto node) { return host.World().GetLayoutRectScalar(node, Q::ViewportY) +
        host.World().GetLayoutRectScalar(node, Q::ViewportHeight) * 0.5f; };
    host.InjectPointerButton(x(label), y(label), aero::PointerButton::Left, true); step();
    host.InjectPointerMove(x(slot), y(slot)); step();
    host.InjectPointerButton(x(slot), y(slot), aero::PointerButton::Left, false); step();
    CHECK_TRUE(ctrl.SourceText() == applied && session.TransactionBus().UndoCount() == undo + 1u);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == before);

    CHECK_TRUE(apply(nested, "Nested", "Background"));
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == before);

    // Create and safely delete a Local Design Token via xaml_create_resource_token / xaml_delete_resource_token.
    EditorCommandPayload createTok{};
    createTok.propPath = "Phase2Accent";
    createTok.SetExtraString("kind", "SolidColorBrush");
    createTok.textPayload = "#FF22C55E";
    CHECK_TRUE(session.ExecuteCommand("xaml_create_resource_token", createTok));
    CHECK_TRUE(ctrl.SourceText().find("x:Key=\"Phase2Accent\"") != std::string::npos);
    const auto createdRef = [&]() -> std::string {
        for (const auto& r : session.XamlTemplatesAndResources().ResourceIndex().Entries()) {
            if (r.key == "Phase2Accent" && r.scopeLabel == "Local") return r.sourceIdentity;
        }
        return {};
    }();
    CHECK_TRUE(!createdRef.empty());
    EditorCommandPayload delTok{};
    delTok.SetExtraString("resourceRef", createdRef);
    CHECK_TRUE(session.ExecuteCommand("xaml_delete_resource_token", delTok));
    CHECK_TRUE(ctrl.SourceText().find("Phase2Accent") == std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText().find("Phase2Accent") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == before);
    // A stale external row must not move to a same-name replacement or silently choose another dictionary.
    CHECK_TRUE(detail::WriteFileUtf8(last, diskLast + "\n<!-- external revision -->"));
    CHECK_TRUE(!apply(two, "Target", "Background"));
    CHECK_TRUE(ctrl.SourceText() == before && session.TransactionBus().UndoCount() == undo);
    CHECK_TRUE(detail::ReadFileUtf8(page) == diskPage);
    CHECK_TRUE(detail::ReadFileUtf8(first) == diskFirst);
    EditorCommandPayload go{};
    go.extras["resourceRef"] = one;
    CHECK_TRUE(session.ExecuteCommand("xaml_goto_resource", go));
    CHECK_TRUE(session.ActiveXamlPath().filename() == "First.xaml" && ctrl.SourceText() == diskFirst);
    std::cout << "[PASS] Resource identity, nearest scope, merged precedence, Shell drag, and Undo.\n";
    return 0;
}
