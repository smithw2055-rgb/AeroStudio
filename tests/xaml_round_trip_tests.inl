int TestImportedXamlTemplateCommands() {
    using namespace aero_studio;
    ScopedTempDir temp("merged_template_copy");
    const auto ui = temp.path / "ui";
    std::filesystem::create_directories(ui / "Views");
    std::filesystem::create_directories(ui / "Themes");
    const auto write = [](const std::filesystem::path& file, std::string_view text) {
        std::ofstream out(file, std::ios::binary);
        out << text;
        return out.good();
    };
    const auto read = [](const std::filesystem::path& file) {
        std::ifstream input(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    };
    // ScanWorkspace stamps new XAML assets. Start with normal, stamped assets
    // so a byte comparison isolates writes made by Edit Copy and Save.
    const auto stamp = [](std::string_view path) {
        return "<!-- @aero-asset guid=" + realscript::text::AssetGuid::fromAssetPath(path).toString() + " -->\n";
    };
    const std::string primary = stamp("ui/Themes/Primary.xaml") + R"X(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:gear="clr-namespace:Equipment">
    <SolidColorBrush x:Key="Ink" Color="#ff4080ee"/>
    <Style x:Key='Shared' TargetType="Button">
        <Setter Property="Padding" Value="17,23"/>
        <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="Button">
            <!-- carry over the original layout -->
            <Border x:Name="Badge" Background="{StaticResource Ink}"><Image Source="icons/ruby.png"/></Border>
        </ControlTemplate></Setter.Value></Setter>
    </Style>
    <ControlTemplate x:Key="ButtonChrome" TargetType="Button"><Border CornerRadius="19"/></ControlTemplate>
    <DataTemplate x:Key="Row" DataType="{x:Type gear:Item}"><TextBlock Text="{Binding Disk.Power}"/></DataTemplate>
    <Style x:Key="Inherited" TargetType="Button" BasedOn="{StaticResource Shared}"/>
    <DataTemplate x:Key="Dynamic"><Border Background="{DynamicResource Ink}"/></DataTemplate>
</ResourceDictionary>)X";
    const std::string earlier = stamp("ui/Themes/Earlier.xaml") + R"(<ResourceDictionary>
        <Style x:Key="Shared" TargetType="Button"/>
        <ControlTemplate x:Key="Shared2" TargetType="Button"><Grid/></ControlTemplate>
        <DataTemplate x:Key="Row"><TextBlock Text="Wrong"/></DataTemplate>
    </ResourceDictionary>)";
    const std::string chain = stamp("ui/Themes/Group.xaml") + R"(<ResourceDictionary><ResourceDictionary.MergedDictionaries>
        <ResourceDictionary Source="Earlier.xaml"/><ResourceDictionary Source="Primary.xaml"/>
    </ResourceDictionary.MergedDictionaries></ResourceDictionary>)";
    const std::string page = stamp("ui/Views/Bag.xaml") + R"X(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:gear="clr-namespace:NotEquipment">
    <Grid.Resources><ResourceDictionary>
        <ResourceDictionary.MergedDictionaries><ResourceDictionary Source="../Themes/Group.xaml"/></ResourceDictionary.MergedDictionaries>
    </ResourceDictionary></Grid.Resources>
    <Button x:Name="First" Style="{StaticResource Shared}"/>
    <Button x:Name="Second" Style="{StaticResource Shared}"/>
    <Button x:Name="Direct" Template="{StaticResource ButtonChrome}"/>
    <ListBox x:Name="A" ItemTemplate="{StaticResource Row}"/>
    <ListBox x:Name="B" ItemTemplate="{StaticResource Row}"/>
    <Button x:Name="Inherited" Style="{StaticResource Inherited}"/>
    <ListBox x:Name="Dynamic" ItemTemplate="{StaticResource Dynamic}"/>
</Grid>)X";
    const auto file = ui / "Views/Bag.xaml";
    const auto dictionary = ui / "Themes/Primary.xaml";
    CHECK_TRUE(write(file, page) && write(dictionary, primary));
    CHECK_TRUE(write(ui / "Themes/Earlier.xaml", earlier) && write(ui / "Themes/Group.xaml", chain));
    CHECK_TRUE(write(ui / "Views/Primary.xaml", R"(<ResourceDictionary><DataTemplate x:Key="Row"/></ResourceDictionary>)")); // wrong base URI, never imported
    CHECK_TRUE(write(temp.path / "Bag.aeroproj",
        R"({"format":"aeroproj-v2","projectName":"Bag","capabilities":["ui"],"startupXamlPath":"ui/Views/Bag.xaml"})"));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = temp.path;
    cfg.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    auto& controller = session.XamlController();
    const auto& dom = controller.Dom();
    std::string err;
    CHECK_TRUE(session.Assets().OpenProjectRoot(temp.path, &err));
    const auto open = [&](std::string path) {
        EditorCommandPayload tab;
        tab.assetPath = std::move(path);
        return session.ExecuteCommand("open_xaml_tab", tab);
    };
    const auto copy = [&](std::string_view name, std::string key, bool item = false) {
        EditorCommandPayload payload;
        const auto id = dom.FindElementByName(name);
        if (id < 0) return false;
        payload.entityId = static_cast<std::uint64_t>(id);
        payload.SetExtraInt("elementId", id);
        payload.textPayload = std::move(key);
        return session.ExecuteCommand(item ? "xaml_edit_data_template_copy" : "xaml_edit_template_copy", payload);
    };
    CHECK_TRUE(open("ui/Themes/Primary.xaml"));
    CHECK_TRUE(read(dictionary) == primary);
    CHECK_TRUE(session.ActiveXamlPath().filename() == "Primary.xaml");
    CHECK_TRUE(dom.SourceText() == primary);
    auto unsaved = primary;
    unsaved.replace(unsaved.find("Disk.Power"), 10, "Draft.Power");
    CHECK_TRUE(controller.LoadSource(unsaved, &err));
    CHECK_TRUE(open("ui/Views/Bag.xaml"));
    CHECK_TRUE(dom.SourceText() == page);
    EditorCommandPayload originalTemplate;
    originalTemplate.SetExtraInt("elementId", dom.FindElementByName("A"));
    originalTemplate.SetExtraBool("itemTemplate", true);
    const auto navigationUndo = session.TransactionBus().UndoCount();
    CHECK_TRUE(session.ExecuteCommand("xaml_open_template_original", originalTemplate));
    CHECK_TRUE(session.ActiveXamlPath().filename() == "Primary.xaml" && dom.SourceText() == unsaved &&
        controller.IsolatedScopeElementId() >= 0 &&
        dom.GetAttributeValue(controller.IsolatedScopeElementId(), "x:Key") == "Row");
    CHECK_TRUE(session.ExecuteCommand("xaml_exit_template_scope"));
    CHECK_TRUE(session.ActiveXamlPath().filename() == "Bag.xaml" && dom.SourceText() == page &&
        controller.SelectedElementId() == dom.FindElementByName("A") &&
        session.TransactionBus().UndoCount() == navigationUndo);
    CHECK_TRUE(copy("Second", "Shared"));
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("First"), "Style") == "{StaticResource Shared}");
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("Second"), "Style") == "{StaticResource Shared3}");
    CHECK_TRUE(dom.SourceText().find("<!-- carry over the original layout -->") != std::string::npos);
    CHECK_TRUE(dom.SourceText().find("Property=\"Padding\" Value=\"17,23\"") != std::string::npos);
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("Badge"), "Background") == "{StaticResource Ink}");
    CHECK_TRUE(dom.SourceText().find("Source=\"../Themes/icons/ruby.png\"") != std::string::npos);
    CHECK_TRUE(controller.IsolatedScopeElementId() == XamlTemplateAndResourceService::ResolveAuthoredTemplate(
        dom, dom.FindElementByName("Second"), false));
    controller.ExitIsolationScope();
    const auto copiedStyle = dom.SourceText();
    CHECK_TRUE(session.ExecuteCommand("undo") && dom.SourceText() == page);
    CHECK_TRUE(session.ExecuteCommand("redo") && dom.SourceText() == copiedStyle);
    controller.ExitIsolationScope();
    // Match the inspector: item copy omits textPayload; control copy passes Tag + TemplateStyle.
    CHECK_TRUE(copy("A", "", true));
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("A"), "ItemTemplate") == "{StaticResource AItemTemplate}");
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("B"), "ItemTemplate") == "{StaticResource Row}");
    const auto scope = controller.IsolatedScopeElementId();
    CHECK_TRUE(scope >= 0 && dom.GetAttributeValue(scope, "xmlns:gear") == "clr-namespace:Equipment");
    CHECK_TRUE(dom.GetAttributeValue(dom.GetElement(scope)->children.front(), "Text") == "{Binding Draft.Power}");
    controller.ExitIsolationScope();
    const auto beforeDirect = dom.SourceText();
    CHECK_TRUE(copy("Direct", "ButtonTemplateStyle"));
    CHECK_TRUE(dom.SourceText().find("CornerRadius=\"19\"") != std::string::npos);
    controller.ExitIsolationScope();
    const auto saved = dom.SourceText();
    CHECK_TRUE(session.SaveActiveXaml(saved, &err));
    CHECK_TRUE(read(dictionary) == primary && read(ui / "Themes/Group.xaml") == chain);
    CHECK_TRUE(read(ui / "Themes/Earlier.xaml") == earlier && read(file) == saved);
    aero::XamlDomDocument reopened;
    CHECK_TRUE(aero::XamlDomDocument::Parse(read(file), reopened, &err));
    for (const auto* name : {"Second", "Direct", "A"}) {
        CHECK_TRUE(XamlTemplateAndResourceService::ResolveAuthoredTemplate(
            reopened, reopened.FindElementByName(name), std::string_view(name) == "A") >= 0);
    }
    // History is global. Undo from the source tab must target the copied page,
    // not overwrite the draft of the shared dictionary in the active controller.
    CHECK_TRUE(open("ui/Themes/Primary.xaml") && dom.SourceText() == unsaved);
    CHECK_TRUE(session.ExecuteCommand("undo") && dom.SourceText() == unsaved);
    CHECK_TRUE(open("ui/Views/Bag.xaml") && dom.SourceText() == beforeDirect);
    CHECK_TRUE(open("ui/Themes/Primary.xaml") && dom.SourceText() == unsaved);
    CHECK_TRUE(session.ExecuteCommand("redo") && dom.SourceText() == unsaved);
    CHECK_TRUE(open("ui/Views/Bag.xaml") && dom.SourceText() == saved);
    CHECK_TRUE(!copy("Inherited", "Unsafe") && !copy("Dynamic", "Unsafe", true));
    CHECK_TRUE(dom.SourceText() == saved && controller.IsolatedScopeElementId() < 0);

    auto local = page;
    local.insert(local.find("</ResourceDictionary>"), R"(<DataTemplate x:Key="Row"><Border Width="117"/></DataTemplate>)");
    CHECK_TRUE(controller.LoadSource(local, &err) && copy("A", "Near", true));
    CHECK_TRUE(dom.GetAttributeValue(dom.GetElement(controller.IsolatedScopeElementId())->children.front(), "Width") == "117");
    controller.ExitIsolationScope();
    auto shadowed = page;
    shadowed.insert(shadowed.find("</ResourceDictionary>"), R"(<SolidColorBrush x:Key="Ink" Color="#ff123456"/>)");
    CHECK_TRUE(controller.LoadSource(shadowed, &err) && !copy("Second", "Unsafe") && dom.SourceText() == shadowed);
    CHECK_TRUE(write(ui / "Themes/Cycle.xaml", R"(<ResourceDictionary><ResourceDictionary.MergedDictionaries>
        <ResourceDictionary Source="Cycle.xaml"/></ResourceDictionary.MergedDictionaries></ResourceDictionary>)"));
    CHECK_TRUE(write(ui / "Themes/Broken.xaml", "<ResourceDictionary>"));
    CHECK_TRUE(write(ui / "Themes/Duplicate.xaml",
        R"(<ResourceDictionary><DataTemplate x:Key="Row"/><DataTemplate x:Key="Row"/></ResourceDictionary>)"));
    for (const auto* bad : {"Missing.xaml", "Broken.xaml", "Cycle.xaml", "Duplicate.xaml"}) {
        auto unsafe = page;
        unsafe.insert(unsafe.find("</ResourceDictionary.MergedDictionaries>"),
            std::string("<ResourceDictionary Source=\"../Themes/") + bad + "\"/>");
        CHECK_TRUE(controller.LoadSource(unsafe, &err));
        CHECK_TRUE(!copy("A", "Unsafe", true) && dom.SourceText() == unsafe);
    }
    CHECK_TRUE(read(dictionary) == primary && read(file) == saved);
    std::cout << "[PASS] Imported XAML template commands, unsaved buffers, dependencies and rejection." << std::endl;
    return 0;
}

int TestScopedXamlStatePreview() {
    using namespace aero_studio;
    ScopedTempDir tmp("xaml_preview_scope");
    const auto ui = tmp.path / "ui";
    std::filesystem::create_directories(ui);
    const std::string templates = R"X(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
    <Grid.Resources>
        <ControlTemplate x:Key="A" TargetType="Button">
            <Border x:Name="PART_Panel" Width="{TemplateBinding Width}" Opacity="0.21">
                <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
                    <VisualState x:Name="MouseOver"><Storyboard>
                        <DoubleAnimation Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="Opacity" To="0.71"/>
                    </Storyboard></VisualState>
                </VisualStateGroup></VisualStateManager.VisualStateGroups>
            </Border>
        </ControlTemplate>
        <ControlTemplate x:Key="B" TargetType="Button">
            <Border x:Name="PART_Panel" Width="{TemplateBinding Width}" Height="{TemplateBinding Height}" Opacity="0.32">
                <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
                    <VisualState x:Name="MouseOver"><Storyboard>
                        <DoubleAnimation Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="Opacity" To="0.82"/>
                    </Storyboard></VisualState>
                </VisualStateGroup></VisualStateManager.VisualStateGroups>
            </Border>
        </ControlTemplate>
    </Grid.Resources>
    <Button x:Name="First" Width="65" Template="{StaticResource A}"/>
    <Button x:Name="Second" Width="90" Template="{StaticResource B}"/>
</Grid>)X";
    std::ofstream(ui / "A.xaml") << templates;
    std::ofstream(ui / "B.xaml") << R"X(<Border xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Opacity="0.17">
        <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
            <VisualState x:Name="MouseOver"><Storyboard>
                <DoubleAnimation Storyboard.TargetProperty="Opacity" To="0.97"/>
            </Storyboard></VisualState>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
    </Border>)X";
    std::ofstream(tmp.path / "Scope.aeroproj") <<
        R"({"format":"aeroproj-v2","projectName":"Scope","capabilities":["ui"],"startupXamlPath":"ui/A.xaml"})";
    WorkbenchConfig config{};
    config.studioRootDir = tmp.path;
    config.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    config.headless = true;
    config.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(config);
    std::string err;
    CHECK_TRUE(session.Assets().OpenProjectRoot(tmp.path, &err));
    EditorCommandPayload tab;
    tab.assetPath = "ui/A.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_xaml_tab", tab));
    const auto& dom = session.XamlController().Dom();
    const auto original = dom.SourceText();
    auto enter = [&](const char* name) {
        const auto id = XamlTemplateAndResourceService::ResolveAuthoredTemplate(dom, dom.FindElementByName(name), false);
        EditorCommandPayload args;
        args.SetExtraInt("elementId", id);
        return id >= 0 && session.ExecuteCommand("xaml_enter_template_scope", args);
    };
    auto preview = [&](const char* opacity, const char* width) {
        aero::XamlDomDocument markup;
        if (!aero::XamlDomDocument::Parse(session.ActivePreviewXamlMarkupForTest(), markup, &err)) return false;
        const auto root = markup.RootElementId();
        return markup.GetAttributeValue(root, "Opacity") == opacity &&
            (!width || markup.GetAttributeValue(root, "Width") == width) && !markup.FindAttribute(root, "Height");
    };
    EditorCommandPayload state;
    state.textPayload = "MouseOver";
    CHECK_TRUE(enter("Second") && preview("0.32", "90"));
    CHECK_TRUE(session.ExecuteCommand("xaml_vsm_preview_state", state) && preview("0.82", "90"));
    CHECK_TRUE(enter("First") && preview("0.21", "65"));
    CHECK_TRUE(session.ExecuteCommand("xaml_vsm_preview_state", state) && preview("0.71", "65"));
    CHECK_TRUE(dom.SourceText() == original);
    tab.assetPath = "ui/B.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_xaml_tab", tab) && preview("0.17", nullptr));
    CHECK_TRUE(session.ExecuteCommand("xaml_vsm_preview_state", state) && preview("0.97", nullptr));
    return 0;
}

int TestImportedXamlDesignData() {
    using namespace aero_studio;
    ScopedTempDir tmp("xaml_external_design_projection");
    const auto ui = tmp.path / "ui";
    const auto page = ui / "Bag.xaml";
    const auto dictionary = ui / "Dictionaries/Widgets.xaml";
    const auto images = ui / "Dictionaries/images";
    const auto data = ui / "SampleData/ui/Bag.xaml/Default.json";
    std::filesystem::create_directories(images);
    std::filesystem::create_directories(tmp.path / "images");
    std::filesystem::create_directories(data.parent_path());
    const auto write = [](const std::filesystem::path& path, std::string_view value) {
        std::ofstream file(path, std::ios::binary);
        file << value;
        return file.good();
    };
    CHECK_TRUE(write(images / "frame.png", "dictionary relative") &&
               write(tmp.path / "images/frame.png", "wrong root decoy"));
    const auto rootTag = R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:d="http://schemas.microsoft.com/expression/blend/2008"
 d:DataContext="Foreign named data set">
 <Grid.Resources><ResourceDictionary><ResourceDictionary.MergedDictionaries>
   <ResourceDictionary Source="Dictionaries/Widgets.xaml"/>
 </ResourceDictionary.MergedDictionaries></ResourceDictionary></Grid.Resources>
 <ListBox x:Name="Bag" ItemsSource="{Binding Rows}" ItemTemplate="{StaticResource Row}"
    ItemsPanel="{StaticResource Panel}" ItemContainerStyle="{StaticResource Cells}"/>
 <ContentControl x:Name="Slot" Style="{StaticResource SlotSide}" Content="{Binding Equipped[0], Mode=TwoWay}"/>
 </Grid>)X";
    const auto dictText = R"X(<ResourceDictionary xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <ItemsPanelTemplate x:Key="Panel"><UniformGrid Columns="5"/></ItemsPanelTemplate>
 <Style x:Key="Cells" TargetType="ListBoxItem"><Setter Property="Width" Value="131"/></Style>
 <DataTemplate x:Key="Row"><Grid x:Name="Repeated">
     <Image Source="images/frame.png"/>
     <TextBlock Text="{Binding Name}"/>
 </Grid></DataTemplate>
 <DataTemplate x:Key="EquippedTemplate">
  <DataTemplate.Resources><SolidColorBrush x:Key="LocalTone" Color="#FFAA4400"/></DataTemplate.Resources>
  <Grid x:Name="SlotTemplateRoot" Background="{StaticResource LocalTone}">
   <Image x:Name="SlotRealIcon" Source="{Binding Icon}"/>
   <TextBlock Text="{Binding Name}"/>
  </Grid>
 </DataTemplate>
 <Style x:Key="SlotBase" TargetType="ContentControl">
    <Setter Property="ContentTemplate" Value="{StaticResource EquippedTemplate}"/>
 </Style>
 <Style x:Key="SlotSide" TargetType="ContentControl" BasedOn="{StaticResource SlotBase}"/>
 </ResourceDictionary>)X";
    CHECK_TRUE(write(page,rootTag) && write(dictionary,dictText));
    CHECK_TRUE(write(tmp.path / "Bag.aeroproj",
        R"({"format":"aeroproj-v2","projectName":"Bag","capabilities":["ui"],"startupXamlPath":"ui/Bag.xaml"})"));
    std::string json = "{\"Rows\":[";
    for (int row = 0; row < 45; ++row) {
        if (row) json += ",";
        json += "{\"Name\":\"Item " + std::to_string(row) + "\"";
        for (int field = 0; field < 12; ++field) json += ",\"Field" + std::to_string(field) + "\":0";
        json += "}";
    }
    json += "],\"Equipped\":[{\"Name\":\"Mounted item\",\"Icon\":\"images/frame.png\"}]}";
    design_dataset::Index realistic(json);
    CHECK_TRUE(realistic.Parse() && realistic.rows.size() > 512);
    CHECK_TRUE(write(data,json));
    std::string oversized = "{\"a\":[0";
    for (std::size_t i = 0; i < design_dataset::kMaxRows; ++i) oversized += ",0";
    oversized += "]}";
    design_dataset::Index capped(oversized);
    CHECK_TRUE(!capped.Parse() && capped.Error().message.find("4096 JSON nodes") != std::string::npos);

    WorkbenchConfig cfg{};
    cfg.studioRootDir = tmp.path;
    cfg.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.Assets().OpenProjectRoot(tmp.path, &error));
    EditorCommandPayload open;
    open.assetPath = "ui/Bag.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_xaml_tab", open));
    const auto authored = session.XamlController().SourceText();
    const auto undo = session.TransactionBus().UndoCount();
    const auto originalList = session.XamlController().Dom().FindElementByName("Bag");
    EditorCommandPayload enable;
    enable.SetExtraBool("enabled",true);
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_sample_data", enable));
    const auto getList = [&]() {
        aero::XamlDomDocument preview;
        (void)aero::XamlDomDocument::Parse(session.ActivePreviewXamlMarkupForTest(), preview);
        return preview;
    };
    auto preview = getList();
    auto id = preview.FindElementByName("Bag");
    CHECK_TRUE(id == originalList && preview.GetElement(id)->children.size() == 45u);
    CHECK_TRUE(preview.GetAttributeValue(id,"ItemsPanel") == "{StaticResource Panel}" &&
               preview.GetAttributeValue(id,"ItemContainerStyle") == "{StaticResource Cells}");
    CHECK_TRUE(!preview.FindAttribute(id,"ItemsSource") && !preview.FindAttribute(id,"ItemTemplate"));
    const auto* first = preview.GetElement(preview.GetElement(id)->children.front());
    CHECK_TRUE(first && first->localName == "Grid" && !preview.FindAttribute(first->id,"x:Name"));
    CHECK_TRUE(preview.GetAttributeValue(first->children.back(),"Text") == "Item 0");
    const auto canonicalUri=std::filesystem::weakly_canonical(images/"frame.png").generic_u8string();
    CHECK_TRUE(preview.GetAttributeValue(first->children.front(),"Source") ==
        std::string(canonicalUri.begin(),canonicalUri.end()));
    const auto slot = preview.FindElementByName("Slot");
    CHECK_TRUE(preview.GetAttributeValue(slot,"Style") == "{StaticResource SlotSide}" &&
               !preview.FindAttribute(slot,"Content") && preview.GetElement(slot)->children.size() == 1u);
    const auto* property = preview.GetElement(preview.GetElement(slot)->children.front());
    CHECK_TRUE(property && property->localName == "ContentControl.ContentTemplate");
    const auto* tpl = preview.GetElement(property->children.front());
    CHECK_TRUE(tpl && tpl->localName == "DataTemplate" && !preview.FindAttribute(tpl->id,"x:Key"));
    CHECK_TRUE(preview.GetElement(tpl->children.front())->localName == "DataTemplate.Resources");
    const auto* slotRoot = preview.GetElement(tpl->children.back());
    CHECK_TRUE(preview.GetAttributeValue(slotRoot->id, "x:Name") == "SlotTemplateRoot" &&
               preview.GetAttributeValue(slotRoot->children.back(), "Text") == "Mounted item" &&
               preview.GetAttributeValue(slotRoot->children.front(), "Source").has_value());
    CHECK_TRUE(write(data,R"({"Rows":[]})"));
    preview=getList();
    id=preview.FindElementByName("Bag");
    CHECK_TRUE(preview.GetElement(id)->children.empty() && !preview.FindAttribute(id,"ItemsSource"));
    enable.SetExtraBool("enabled",false);
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_sample_data",enable));
    preview=getList();
    id=preview.FindElementByName("Bag");
    CHECK_TRUE(preview.GetAttributeValue(id,"ItemsSource") == "{Binding Rows}" &&
               preview.GetAttributeValue(id,"ItemTemplate") == "{StaticResource Row}" &&
               preview.GetElement(id)->children.empty());
    CHECK_TRUE(session.XamlController().SourceText()==authored && session.TransactionBus().UndoCount()==undo);
    std::cout << "[PASS] Imported design sample uses 45 scoped rows, URI origin and exact empty/disabled state." << std::endl;
    return 0;
}

int TestStaticAnimatedStatPreview() {
    using namespace aero_studio;
    ScopedTempDir tmp("xaml_static_animated_stat");
    const auto ui = tmp.path / "ui";
    const auto json = ui / "SampleData/ui/Digits.xaml";
    std::filesystem::create_directories(json);
    const auto write = [](const std::filesystem::path& file, std::string_view bytes) {
        std::ofstream out(file, std::ios::binary);
        out << bytes;
        return out.good();
    };
    const auto dict = R"D(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
 xmlns:tk="clr-namespace:Aero.UI.Toolkit;assembly=Aero.UI.Toolkit">
 <ControlTemplate x:Key="DigitTemplate" TargetType="Control">
  <ControlTemplate.Resources><Storyboard x:Key="Roll">
   <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Ref" Storyboard.TargetProperty="(FrameworkElement.MaxHeight)">
    <LinearDoubleKeyFrame KeyTime="0:0:0.3" Value="{Binding Path=MaxWidth, ElementName=Ref}"/>
   </DoubleAnimationUsingKeyFrames>
  </Storyboard></ControlTemplate.Resources>
  <Grid>
   <tk:Interaction.Triggers><tk:EventTrigger x:Name="Rolling"/></tk:Interaction.Triggers>
   <Decorator x:Name="Ref" MaxWidth="{Binding Path=(Custom.Points_Single), RelativeSource={RelativeSource TemplatedParent}}" MaxHeight="0"/>
   <TextBlock x:Name="ResolvedReadout" Text="{Binding Path=MaxHeight, ElementName=Ref, StringFormat=F0}" Foreground="#FFAABBCC"/>
  </Grid>
 </ControlTemplate>
 <Style x:Key="Digits" TargetType="Control"><Setter Property="Template" Value="{StaticResource DigitTemplate}"/></Style>
 </ResourceDictionary>)D";
    std::string page = R"X(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
 xmlns:fx="clr-namespace:AeroGUIExtensions" xmlns:other="clr-namespace:CustomConverters">
 <Grid.Resources><ResourceDictionary><ResourceDictionary.MergedDictionaries>
   <ResourceDictionary Source="DigitsResources.xaml"/>
 </ResourceDictionary.MergedDictionaries></ResourceDictionary></Grid.Resources>
 <ContentControl x:Name="Equipped" Content="{Binding Loadout[0], Mode=TwoWay}"/>
 )X";
    const auto control = [](std::string name, std::string expression, std::string alias,
                            std::string source = "Equipped") {
        return "<Control x:Name=\"" + name + "\" Style=\"{StaticResource Digits}\"><Custom.Points_Single><MultiBinding>"
            "<MultiBinding.Converter><" + alias + ":MathConverter Expression=\"" + expression + "\"/></MultiBinding.Converter>"
            "<Binding Path=\"Player.Dps\"/><Binding Path=\"Content.Dps\" ElementName=\"" + source + "\"/>"
            "</MultiBinding></Custom.Points_Single></Control>";
    };
    page += control("Total", "{}{0}+{1}", "fx") + control("Unknown", "{}{0}+{1}", "other") +
            control("Product", "{}{0}*{1}", "fx") + control("Missing", "{}{0}+{1}", "fx", "Absent") + "</Grid>";
    CHECK_TRUE(write(ui / "Digits.xaml",page) && write(ui / "DigitsResources.xaml",dict));
    CHECK_TRUE(write(json / "Default.json",R"({"Player":{"Dps":2174},"Loadout":[{"Dps":0}]})") &&
               write(json / "Legendary.json",R"({"Player":{"Dps":2174},"Loadout":[{"Dps":13}]})"));
    CHECK_TRUE(write(tmp.path / "Test.aeroproj",
        R"({"format":"aeroproj-v2","projectName":"Digits","capabilities":["ui"],"startupXamlPath":"ui/Digits.xaml"})"));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = tmp.path; cfg.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    cfg.headless = true; cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.Assets().OpenProjectRoot(tmp.path,&error));
    EditorCommandPayload open;
    open.assetPath = "ui/Digits.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_xaml_tab",open));
    const auto authored=session.XamlController().SourceText();
    const auto undo=session.TransactionBus().UndoCount();
    const auto read = [&](std::string_view expected) {
        aero::XamlDomDocument dom;
        if (!aero::XamlDomDocument::Parse(session.ActivePreviewXamlMarkupForTest(),dom)) return false;
        const auto readout = dom.FindElementByName("Total");
        const auto* node = dom.GetElement(readout);
        if (expected.empty()) return node && node->localName == "Control" &&
            !dom.FindAttribute(readout, "Text");
        if (!node || node->localName != "TextBlock" || dom.GetAttributeValue(readout,"Text") != expected ||
            dom.GetAttributeValue(readout,"Foreground") != "#FFAABBCC") return false;
        for (const auto* name : {"Unknown","Product","Missing"}) {
            const auto* owner = dom.GetElement(dom.FindElementByName(name));
            if (!owner || owner->children.size() != 1u ||
                dom.GetElement(owner->children.front())->localName != "Custom.Points_Single") return false;
        }
        return dom.SourceText().find("x:Name=\"Rolling\"") == std::string::npos;
    };
    EditorCommandPayload preset;
    preset.textPayload="Default";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset",preset) && read("2174"));
    preset.textPayload="Legendary";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset",preset) && read("2187"));
    EditorCommandPayload off;
    off.SetExtraBool("enabled",false);
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_sample_data",off) && read(""));
    CHECK_TRUE(session.XamlController().SourceText()==authored && session.TransactionBus().UndoCount()==undo);
    CHECK_TRUE(authored.find("Custom.Points_Single")!=std::string::npos && authored.find("ResolvedReadout")==std::string::npos);
    std::cout << "[PASS] Approved numeric Design projection; preset swap, scoped references and unsupported sources." << std::endl;
    return 0;
}

int TestXamlTemplateAndStoryboardRoundTrip() {
    if (int rc = TestStaticAnimatedStatPreview(); rc != 0) return rc;
    if (int rc = TestImportedXamlDesignData(); rc != 0) return rc;
    if (int rc = TestScopedXamlStatePreview(); rc != 0) return rc;
    using namespace aero_studio;
    if (int rc = TestImportedXamlTemplateCommands(); rc != 0) return rc;
    using Templates = XamlTemplateAndResourceService;
    using Codec = XamlVsmAndStoryboardCodec;
    ScopedTempDir temp("template_round_trip");
    WorkbenchConfig config{};
    config.studioRootDir = temp.path;
    config.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    config.headless = true;
    config.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(config);
    auto& controller = session.XamlController();
    std::string err;
    const std::string untouched = R"(<BooleanAnimationUsingKeyFrames Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="IsEnabled"><DiscreteBooleanKeyFrame KeyTime="0:0:0.2" Value="True"/></BooleanAnimationUsingKeyFrames>)";
    const std::string style = R"X(<Style x:Key='Themed' TargetType="Button">
            <Setter Property="Padding" Value="23,17"/>
            <Setter Property="Template"><Setter.Value>
                <ControlTemplate TargetType="Button">
                    <Grid x:Name="PART_Panel" Opacity="0.84" Background="{StaticResource Accent}">
                        <VisualStateManager.VisualStateGroups>
                            <VisualStateGroup x:Name="CommonStates">
                                <VisualStateGroup.Transitions>
                                    <VisualTransition To="MouseOver" GeneratedDuration="0:0:0.674"/>
                                </VisualStateGroup.Transitions>
                                <VisualState x:Name="MouseOver">
                                    <Storyboard AutoReverse="True" RepeatBehavior="3x" FillBehavior="Stop" SpeedRatio="1.2">
                                        <!-- preserve this animation and the easing below -->
                                        )X" + untouched + R"X(
                                        <DoubleAnimationUsingKeyFrames Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="Opacity" BeginTime="0:0:0.1" RepeatBehavior="2x">
                                            <LinearDoubleKeyFrame KeyTime="0" Value="0.2"/>
                                            <EasingDoubleKeyFrame KeyTime="0:0:0.75" Value="0.7">
                                                <EasingDoubleKeyFrame.EasingFunction><BackEase Amplitude="0.42" EasingMode="EaseIn"/></EasingDoubleKeyFrame.EasingFunction>
                                            </EasingDoubleKeyFrame>
                                        </DoubleAnimationUsingKeyFrames>
                                    </Storyboard>
                                </VisualState>
                            </VisualStateGroup>
                        </VisualStateManager.VisualStateGroups>
                        <ContentPresenter Content="{TemplateBinding Content}"/>
                    </Grid>
                </ControlTemplate>
            </Setter.Value></Setter>
        </Style>)X";
    const std::string page = R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
    <Grid.Resources>
        <SolidColorBrush x:Key="Accent" Color="#FF112233"/>
        <DataTemplate x:Key="Slot"><TextBlock Text="{Binding Stats.Power}"/></DataTemplate>
        )X" + style + R"X(
    </Grid.Resources>
    <Button x:Name="First" Style="{StaticResource Themed}"/>
    <Button x:Name="Second" Style="{StaticResource Themed}"/>
    <ListBox x:Name="Items" ItemTemplate="{StaticResource Slot}"/>
    <ListBox x:Name="Other" ItemTemplate="{StaticResource Slot}"/>
</Grid>)X";
    CHECK_TRUE(controller.LoadSource(page, &err));
    const auto& dom = controller.Dom();
    EditorCommandPayload copy;
    copy.SetExtraInt("elementId", dom.FindElementByName("Second"));
    copy.textPayload = "Themed"; // duplicate key must be made unique
    CHECK_TRUE(session.ExecuteCommand("xaml_edit_template_copy", copy));
    const auto firstTemplate = Templates::ResolveAuthoredTemplate(dom, dom.FindElementByName("First"), false);
    const auto scope = Templates::ResolveAuthoredTemplate(dom, dom.FindElementByName("Second"), false);
    CHECK_TRUE(firstTemplate >= 0 && scope > firstTemplate && controller.IsolatedScopeElementId() == scope);
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("First"), "Style") == "{StaticResource Themed}");
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("Second"), "Style") == "{StaticResource Themed2}");
    CHECK_TRUE(dom.SourceText().find(style) != std::string::npos);
    const auto copyStart = dom.SourceText().find("x:Key='Themed2'");
    CHECK_TRUE(copyStart != std::string::npos);
    CHECK_TRUE(dom.SourceText().find("Padding\" Value=\"23,17\"", copyStart) != std::string::npos);
    const auto part = dom.GetElement(scope)->children.front();
    CHECK_TRUE(dom.GetAttributeValue(part, "Background") == "{StaticResource Accent}");

    EditorCommandPayload rec;
    rec.SetExtraInt("elementId", part);
    rec.SetExtraBool("sbRecording", true);
    rec.SetExtraString("sbName", "MouseOver");
    rec.SetExtraString("sbTime", "0.85");
    rec.propPath = "Opacity";
    rec.textPayload = "0.99";
    const auto beforeEdit = dom.SourceText();
    CHECK_TRUE(session.ExecuteCommand("xaml_set_attr", rec));
    auto expected = beforeEdit;
    expected.replace(expected.rfind("Value=\"0.7\""), 11, "Value=\"0.99\"");
    CHECK_TRUE(dom.SourceText() == expected && controller.SelectedElementId() == part);
    rec.SetExtraString("sbTime", "0.45");
    rec.textPayload = "0.57";
    CHECK_TRUE(session.ExecuteCommand("xaml_set_attr", rec));
    CHECK_TRUE(dom.SourceText().find(style) != std::string::npos);
    CHECK_TRUE(dom.SourceText().find(untouched, copyStart) != std::string::npos);
    CHECK_TRUE(dom.SourceText().find("AutoReverse=\"True\" RepeatBehavior=\"3x\" FillBehavior=\"Stop\" SpeedRatio=\"1.2\"", copyStart) != std::string::npos);
    CHECK_TRUE(dom.SourceText().find("BackEase Amplitude=\"0.42\"", copyStart) != std::string::npos);
    CHECK_TRUE(dom.GetAttributeValue(part, "Opacity") == "0.84");
    const auto boards = Codec::ParseStoryboardsFromDom(dom);
    CHECK_TRUE(boards.size() == 2u && boards[0].tracks.front().keyFrames.size() == 2u);
    CHECK_TRUE(boards[1].tracks.front().keyFrames.size() == 3u);
    CHECK_TRUE(std::fabs(boards[1].tracks.front().keyFrames[1].timeSec - 0.35f) < 0.001f);
    auto ambiguous = dom;
    CHECK_TRUE(!Codec::UpsertStoryboardInDom(ambiguous, "MouseOver", boards[1].tracks, &err));
    CHECK_TRUE(ambiguous.SourceText() == dom.SourceText());

    EditorCommandPayload commit;
    commit.textPayload = "MouseOver";
    commit.SetExtraString("tracksSpec", "PART_Panel|Opacity|0.2|0.99|0.75|0.10|Double|0.10:0.2,0.45:0.58,0.85:0.99|0.22,1,0.36,1");
    CHECK_TRUE(session.ExecuteCommand("xaml_commit_storyboard", commit));
    CHECK_TRUE(dom.SourceText().find("Value=\"0.58\"", copyStart) != std::string::npos);
    CHECK_TRUE(dom.SourceText().find(untouched, copyStart) != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("xaml_storyboard_remove_keyframe", rec));
    CHECK_TRUE(dom.SourceText().find("Value=\"0.58\"") == std::string::npos);
    CHECK_TRUE(dom.SourceText().find("BackEase Amplitude=\"0.42\"", copyStart) != std::string::npos);
    CHECK_TRUE(dom.SourceText().find(style) != std::string::npos);

    rec.SetExtraBool("sbRecording", false);
    rec.SetExtraBool("vsmRecording", true);
    rec.SetExtraString("vsmState", "MouseOver");
    rec.textPayload = "0.51";
    CHECK_TRUE(session.ExecuteCommand("xaml_set_attr", rec));
    CHECK_TRUE(dom.SourceText().find("Value=\"0.51\"", copyStart) != std::string::npos);
    CHECK_TRUE(dom.SourceText().find("GeneratedDuration=\"0:0:0.674\"", copyStart) != std::string::npos);
    CHECK_TRUE(dom.SourceText().find(style) != std::string::npos);

    controller.ExitIsolationScope();
    copy.SetExtraInt("elementId", dom.FindElementByName("Items"));
    copy.textPayload = "SlotClone";
    CHECK_TRUE(session.ExecuteCommand("xaml_edit_data_template_copy", copy));
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("Other"), "ItemTemplate") == "{StaticResource Slot}");
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("Items"), "ItemTemplate") == "{StaticResource SlotClone}");
    CHECK_TRUE(dom.SourceText().find("x:Key=\"SlotClone\"><TextBlock Text=\"{Binding Stats.Power}\"") != std::string::npos);
    aero::XamlDomDocument reopened;
    CHECK_TRUE(aero::XamlDomDocument::Parse(dom.SourceText(), reopened, &err));
    CHECK_TRUE(Templates::ResolveAuthoredTemplate(reopened, reopened.FindElementByName("Items"), true) == controller.IsolatedScopeElementId());

    CHECK_TRUE(aero::XamlDomDocument::Parse(R"(<Grid><Button Style="{StaticResource Missing}"/><Button/></Grid>)", reopened, &err));
    const auto unresolved = reopened.SourceText();
    CHECK_TRUE(!Templates::InjectControlTemplateCopy(reopened, 1, {}, nullptr, &err) && !err.empty());
    CHECK_TRUE(!Templates::InjectControlTemplateCopy(reopened, 2, {}, nullptr, &err));
    CHECK_TRUE(reopened.SourceText() == unresolved);
    CHECK_TRUE(Templates::InjectControlTemplateCopy(reopened, 2, {}, nullptr, &err, Templates::TemplateEdit::Create));
    CHECK_TRUE(aero::XamlDomDocument::Parse(R"X(<Grid>
        <Grid.Resources><DataTemplate x:Key="Slot"><TextBlock Text="Wrong"/></DataTemplate></Grid.Resources>
        <StackPanel><StackPanel.Resources><ResourceDictionary>
            <DataTemplate x:Key="Slot"><TextBlock Text="{Binding Durability}"/></DataTemplate>
        </ResourceDictionary></StackPanel.Resources>
        <ListBox x:Name="Near" ItemTemplate="{StaticResource Slot}"/>
        <ListBox x:Name="Inline"><ListBox.ItemTemplate><DataTemplate><TextBlock Text="{Binding XP}"/></DataTemplate></ListBox.ItemTemplate></ListBox>
        </StackPanel></Grid>)X", reopened, &err));
    std::int32_t inserted = -1;
    CHECK_TRUE(Templates::InjectDataTemplateCopy(reopened, reopened.FindElementByName("Near"), "NearCopy", &inserted, &err));
    CHECK_TRUE(reopened.GetAttributeValue(reopened.GetElement(inserted)->children.front(), "Text") == "{Binding Durability}");
    CHECK_TRUE(Templates::InjectDataTemplateCopy(reopened, reopened.FindElementByName("Inline"), "InlineCopy", &inserted, &err));
    CHECK_TRUE(reopened.GetAttributeValue(reopened.GetElement(inserted)->children.front(), "Text") == "{Binding XP}");
    CHECK_TRUE(reopened.SourceText().find("<ListBox.ItemTemplate>") == std::string::npos);
    CHECK_TRUE(aero::XamlDomDocument::Parse(R"X(<Grid><Grid.Resources><Storyboard x:Key="Pulse" RepeatBehavior="3x"><DoubleAnimation From="0" To="1" Duration="0:0:1" AutoReverse="True" Storyboard.TargetName="Badge" Storyboard.TargetProperty="Opacity"/></Storyboard></Grid.Resources><Border x:Name="Badge"/></Grid>)X", reopened, &err));
    CHECK_TRUE(Codec::RecordStoryboardKeyframe(reopened, "Pulse", reopened.FindElementByName("Badge"), "Opacity", .5f, ".65", .015f, &err));
    const auto promoted = Codec::ParseAllTracksFromDom(reopened);
    CHECK_TRUE(promoted.size() == 1 && promoted[0].keyFrames.size() == 3 && promoted[0].autoReverse);
    CHECK_TRUE(promoted[0].keyFrames[0].value == "0" && promoted[0].keyFrames[1].value == ".65" && promoted[0].keyFrames[2].value == "1");
    std::cout << "[PASS] XAML template and scoped Storyboard command roundtrip." << std::endl;
    return 0;
}
