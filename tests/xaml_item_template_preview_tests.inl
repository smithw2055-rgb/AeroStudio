int TestXamlItemTemplatePreview() {
    using namespace aero_studio;
    using namespace aero_studio::detail;
    const ScopedTempDir fixture("xaml_item_template_preview");
    const auto page = fixture.path / "ui/MainHud.xaml";
    const auto dictionary = fixture.path / "ui/Theme/Cards.xaml";
    CHECK_TRUE(WriteFileUtf8(fixture.path / "Test.aeroproj",
        R"X({"format":"aeroproj-v2","projectName":"Template preview","defaultRenderMode":"ui","startupXamlPath":"ui/MainHud.xaml"})X"));
    const std::string pageSource = R"X(<!-- @aero-asset guid=57ce405b-61fc-5136-82b0-594d08446c2c -->
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
     xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="900" Height="520">
  <Grid.Resources><ResourceDictionary><ResourceDictionary.MergedDictionaries>
    <ResourceDictionary Source="Theme/Cards.xaml"/>
  </ResourceDictionary.MergedDictionaries></ResourceDictionary></Grid.Resources>
  <ListBox x:Name="Pack" Width="300" ItemsSource="{Binding Path=Inventory}" SelectedIndex="1" ItemTemplate="{StaticResource Card}"/>
  <ListBox x:Name="Other" ItemsSource="{Binding Decoy}" ItemTemplate="{StaticResource Card}"/>
</Grid>)X";
    const std::string dictionarySource = R"X(<!-- @aero-asset guid=4988ad05-9db3-59fb-a98e-b1f47d09c82b -->
<ResourceDictionary xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:r="clr-namespace:AeroGUIExtensions">
 <DataTemplate x:Key="Card">
  <Grid Height="88" Margin="3" Background="#8049391F">
   <Image x:Name="Icon" Width="67" Height="67" Source="{Binding Icon}">
    <Image.Transform3D><r:CompositeTransform3D RotationY="8"/></Image.Transform3D>
   </Image>
   <TextBlock x:Name="ItemLabel" Text="{Binding Tip}"/>
  </Grid>
 </DataTemplate>
</ResourceDictionary>)X";
    CHECK_TRUE(WriteFileUtf8(page, pageSource) && WriteFileUtf8(dictionary, dictionarySource));
    const auto outlineDoc = fixture.path / "ui/OutlineProof.xaml";
    std::string outlineSource =
        "<StackPanel xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" "
        "xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">";
    for (int i = 0; i < 28; ++i)
        outlineSource += "<TextBlock x:Name=\"Lead" + std::to_string(i) + "\" Text=\"row\"/>";
    for (int i = 0; i < 9; ++i) outlineSource += "<StackPanel>";
    const auto longName = "SelectedInventoryHudElementWithANameLongerThanTheNarrowOutlinePanel";
    outlineSource += "<TextBlock x:Name=\"" + std::string(longName) + "\" Text=\"Details\"/>";
    for (int i = 0; i < 10; ++i) outlineSource += "</StackPanel>";
    CHECK_TRUE(WriteFileUtf8(outlineDoc, outlineSource));
    CHECK_TRUE(WriteFileUtf8(fixture.path / "sampledata/Default.json", R"X({
        "Tip":"Do not select a page field",
        "Inventory":[{"Tip":"Wrong row"},{"Tip":"Club | DPS +8","Icon":"Items/Club.bmp"}],
        "Decoy":[{"Tip":"Wrong list"}]
    })X"));
    CHECK_TRUE(WriteFileUtf8(fixture.path / "sampledata/Empty.json", R"X({"Tip":"Do not use page data","Inventory":[],"Decoy":[]})X"));
    const unsigned char bmp[] = {
        'B','M',58,0,0,0, 0,0,0,0, 54,0,0,0, 40,0,0,0, 1,0,0,0, 1,0,0,0, 1,0,24,0,
        0,0,0,0, 4,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 16,64,180,0
    };
    CHECK_TRUE(WriteFileUtf8(fixture.path / "Items/Club.bmp",
        std::string_view(reinterpret_cast<const char*>(bmp), sizeof(bmp))));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string err;
    CHECK_TRUE(session.InitializeUI(&err) && session.OpenProject(fixture.path, &err));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    auto step = [&] { for (int i = 0; i < 4; ++i) session.StepFrame(0.016f); };
    EditorCommandPayload open;
    open.assetPath = "ui/MainHud.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    step();
    auto& ctrl = session.XamlController();
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto history = session.TransactionBus().UndoCount();
    const auto diskPage = ReadFileUtf8(page);
    const auto diskDictionary = ReadFileUtf8(dictionary);
    const auto localSource = ctrl.SourceText();
    EditorCommandPayload original;
    original.SetExtraInt("elementId", ctrl.Dom().FindElementByName("Pack"));
    original.SetExtraBool("itemTemplate", true);
    CHECK_TRUE(session.ExecuteCommand("xaml_open_template_original", original));
    step();
    CHECK_TRUE(session.ActiveXamlPath().filename() == "Cards.xaml" && ctrl.IsolatedScopeElementId() >= 0);
    CHECK_TRUE(session.TransactionBus().UndoCount() == history && ctrl.SourceText() == diskDictionary);
    auto text = [&] {
        const auto* label = host.World().GetNode(host.FindVisualByOwnerName("ItemLabel"));
        return label && label->HasTextData() ? label->Text().text : std::string{};
    };
    CHECK_TRUE(text() == "Club | DPS +8");
    const auto* icon = host.World().GetNode(host.FindVisualByOwnerName("Icon"));
    CHECK_TRUE(icon && icon->HasImageData() && icon->Transform3D().enabled && std::abs(icon->Transform3D().ry - 8.0f) < 0.01f);
    const auto preview = session.ActivePreviewXamlMarkupForTest();
    CHECK_TRUE(preview.find("xmlns:r=") != std::string::npos && preview.find("Items/Club.bmp") != std::string::npos);
    aero::UnifiedValue measured{};
    float width = 0.0f;
    CHECK_TRUE(host.ReadScriptMember(root, "_xamlDesignW", measured) && measured.tryGetFloat(width) &&
        width >= 67.0f && width < 320.0f);
    EditorCommandPayload preset;
    preset.textPayload = "Empty";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset));
    step();
    CHECK_TRUE(text().empty());
    CHECK_TRUE(session.ExecuteCommand("xaml_exit_template_scope"));
    step();
    CHECK_TRUE(session.ActiveXamlPath().filename() == "MainHud.xaml" && ctrl.IsolatedScopeElementId() < 0 &&
        ctrl.SelectedElementId() == ctrl.Dom().FindElementByName("Pack") && ctrl.SourceText() == localSource);
    CHECK_TRUE(ReadFileUtf8(page) == diskPage && ReadFileUtf8(dictionary) == diskDictionary &&
        session.TransactionBus().UndoCount() == history);

    // Deep rows retain a usable width, and canvas-driven selection uses the
    // mounted row's geometry rather than an index times a nominal row height.
    open.assetPath = "ui/OutlineProof.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    host.InjectResize(1010u, 820u);
    step();
    const int deepId = ctrl.Dom().FindElementByName(longName);
    CHECK_TRUE(deepId >= 0);
    EditorCommandPayload selectDeep;
    selectDeep.SetExtraInt("elementId", deepId);
    CHECK_TRUE(session.ExecuteCommand("xaml_select_element", selectDeep));
    step();
    const auto labelId = host.FindVisualByOwnerName("XamlOutlineLabel_" + std::to_string(deepId));
    const auto treeId = ResolveScriptElementVisualNode(host, root, "XamlDomTree");
    const auto* label = host.World().GetNode(labelId);
    CHECK_TRUE(label && label->HasTextData() && label->Text().text == longName &&
               label->Text().trim == aero::TextTrimming::CharacterEllipsis && treeId.IsValid());
    using Q = aero::VisualLayoutRectQuery;
    const auto box = [&](auto id, Q q) { return host.World().GetLayoutRectScalar(id, q); };
    const float labelX = box(labelId, Q::ViewportX);
    const float labelY = box(labelId, Q::ViewportY);
    const float labelW = box(labelId, Q::ViewportWidth);
    const float treeX = box(treeId, Q::ViewportX);
    const float treeY = box(treeId, Q::ViewportY);
    const float treeW = box(treeId, Q::ViewportWidth);
    const float treeH = box(treeId, Q::ViewportHeight);
    std::cout << "[OUTLINE] label " << labelX << ',' << labelY << ' ' << labelW << 'x'
              << box(labelId, Q::ViewportHeight) << " in tree " << treeX << ',' << treeY
              << ' ' << treeW << 'x' << treeH << '\n';
    // 24 DIP cap for nesting plus the measured tree chrome and icon.
    // Compare like-for-like labels: scrollbar/presenter padding and DPI
    // can move the entire tree content by several DIPs irrespective of depth.
    const int shallowId = ctrl.Dom().FindElementByName("Lead0");
    const auto shallowLabel = host.FindVisualByOwnerName("XamlOutlineLabel_" + std::to_string(shallowId));
    CHECK_TRUE(shallowId >= 0 && shallowLabel.IsValid());
    const float extraIndent = labelX - box(shallowLabel, Q::ViewportX);
    CHECK_TRUE(extraIndent >= 0.0f && extraIndent <= 26.0f);
    CHECK_TRUE(labelW >= 25.0f && labelX - treeX <= 70.0f &&
               labelX + labelW <= treeX + treeW + 1.0f &&
               labelY >= treeY && labelY + box(labelId, Q::ViewportHeight) <= treeY + treeH + 1.0f);
    return 0;
}
