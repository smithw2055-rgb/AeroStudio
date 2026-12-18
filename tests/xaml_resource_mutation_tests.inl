int TestXamlResourceMutations() {
    using namespace aero_studio;
    using Service = XamlTemplateAndResourceService;
    ScopedTempDir tmp("xaml_resource_safety");
    const auto page = tmp.path / "ui" / "Inventory.xaml";
    std::filesystem::create_directories(page.parent_path());
    const std::string initial = "<!-- @aero-asset guid=" +
        realscript::text::AssetGuid::fromAssetPath("ui/Inventory.xaml").toString() + " -->\n" +
        R"X(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
    <Grid.Resources>
        <ResourceDictionary>
            <LinearGradientBrush x:Key="G"><GradientStop Color="#FFF" Offset="0"/><GradientStop Color="#000" Offset="1"/></LinearGradientBrush>
            <SolidColorBrush x:Key="Base" Color="#FF000000" Opacity="0.7"/>
            <SolidColorBrush x:Key="Linked" Color="{StaticResource Ink}"/>
            <Color x:Key='Ink' x:Name='Sample'> #FFAA2013 </Color>
            <Style x:Key="Themed" TargetType="Button"><Setter Property="Padding" Value="17"/></Style>
        </ResourceDictionary>
    </Grid.Resources>
    <TextBlock x:Name="Title" Text="#Equipment &amp; supplies" Foreground="{StaticResource Base}"/>
    <Button x:Name="Use" Style="{StaticResource Themed}" Width="70" Click="OnUse" Content="{Binding Label}"/>
    <Button x:Name="Drop" Style="{DynamicResource Themed}" Width="30"/>
</Grid>)X";
    std::ofstream(page, std::ios::binary) << initial;
    std::ofstream(tmp.path / "Inventory.aeroproj", std::ios::binary) <<
        R"({"format":"aeroproj-v2","projectName":"Inventory","capabilities":["ui"],"startupXamlPath":"ui/Inventory.xaml"})";
    WorkbenchConfig config{};
    config.studioRootDir = tmp.path;
    config.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    config.headless = true;
    config.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(config);
    std::string err;
    CHECK_TRUE(session.Assets().OpenProjectRoot(tmp.path, &err));
    EditorCommandPayload tab;
    tab.assetPath = "ui/Inventory.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_xaml_tab", tab));
    const auto& dom = session.XamlController().Dom();
    CHECK_TRUE(dom.SourceText() == initial);
    auto invoke = [&](const char* command, const char* target, const char* property, const char* value) {
        EditorCommandPayload args;
        args.SetExtraInt("elementId", dom.FindElementByName(target));
        args.propPath = property;
        args.textPayload = value;
        return session.ExecuteCommand(command, args);
    };
    for (const char* key : {"G", "Linked", "Themed"}) {
        CHECK_TRUE(!invoke("xaml_update_resource_token", "Use", key, "#FF2563EB"));
    }
    CHECK_TRUE(!invoke("xaml_extract_resource", "Title", "Text", "G"));
    CHECK_TRUE(!invoke("xaml_extract_resource", "Title", "Foreground", "LinkedBrush"));
    CHECK_TRUE(!invoke("xaml_extract_style", "Drop", "", "DropStyle"));
    CHECK_TRUE(dom.SourceText() == initial);
    CHECK_TRUE(invoke("xaml_update_resource_token", "Use", "Ink", "#FF2563EB"));
    CHECK_TRUE(dom.SourceText().find("<Color x:Key='Ink' x:Name='Sample'> #FF2563EB </Color>") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && dom.SourceText() == initial);
    CHECK_TRUE(invoke("xaml_update_resource_token", "Use", "Base", "#FFAABBCC"));
    CHECK_TRUE(dom.SourceText().find("Color=\"#FFAABBCC\" Opacity=\"0.7\"") != std::string::npos);
    CHECK_TRUE(invoke("xaml_extract_resource", "Title", "Text", "LabelText"));
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("Title"), "Text") == "{DynamicResource LabelText}");
    CHECK_TRUE(dom.SourceText().find("#Equipment &amp; supplies</sys:String>") != std::string::npos);
    const auto before = dom.SourceText();
    CHECK_TRUE(invoke("xaml_extract_style", "Use", "", "UseStyle"));
    const auto after = dom.SourceText();
    CHECK_TRUE(session.ExecuteCommand("undo") && dom.SourceText() == before);
    CHECK_TRUE(session.ExecuteCommand("redo") && dom.SourceText() == after);
    CHECK_TRUE(session.SaveActiveXaml(after, &err));
    std::ifstream input(page, std::ios::binary);
    const std::string saved(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>{});
    aero::XamlDomDocument reopened;
    CHECK_TRUE(saved == after && aero::XamlDomDocument::Parse(saved, reopened, &err));
    const auto id = reopened.FindElementByName("Use");
    CHECK_TRUE(reopened.GetAttributeValue(id, "Style") == "{StaticResource UseStyle}");
    CHECK_TRUE(reopened.GetAttributeValue(id, "Click") == "OnUse");
    CHECK_TRUE(reopened.GetAttributeValue(id, "Content") == "{Binding Label}");
    CHECK_TRUE(!reopened.FindAttribute(id, "Width"));
    CHECK_TRUE(saved.find("BasedOn=\"{StaticResource Themed}\"") != std::string::npos);
    CHECK_TRUE(saved.find("Property=\"Padding\" Value=\"17\"") != std::string::npos);
    CHECK_TRUE(saved.find("Property=\"Width\" Value=\"70\"") != std::string::npos);
    for (const auto& node : reopened.Elements()) {
        if (reopened.GetAttributeValue(node.id, "x:Key") == "UseStyle" ||
            reopened.GetAttributeValue(node.id, "x:Key") == "LabelText") {
            CHECK_TRUE(reopened.GetElement(node.parentId)->localName == "ResourceDictionary");
        }
    }

    aero::XamlDomDocument edge;
    CHECK_TRUE(aero::XamlDomDocument::Parse(R"(<Grid><Grid.Resources><Style TargetType="Button"/></Grid.Resources>
        <Button x:Name="B" Width="70" IsEnabled="False" Tag="#Tag" Background="#FF112233"/>
        <Border><Border.Resources><SolidColorBrush x:Key="X" Color="#F00"/></Border.Resources></Border>
        <Border><Border.Resources><SolidColorBrush x:Key="X" Color="#0F0"/></Border.Resources></Border></Grid>)", edge, &err));
    const auto start = edge.SourceText();
    const auto btn = edge.FindElementByName("B");
    CHECK_TRUE(!Service::UpdateResourceValueInDom(edge, "X", "#FF2563EB", &err) && !err.empty());
    CHECK_TRUE(!Service::ExtractElementToStyle(edge, btn, "Derived", &err) && !err.empty());
    CHECK_TRUE(edge.SourceText() == start);
    CHECK_TRUE(Service::ExtractAttributeToResource(edge, btn, "IsEnabled", "Enabled", false, &err));
    CHECK_TRUE(edge.SourceText().find("False</sys:Boolean>") != std::string::npos);
    CHECK_TRUE(Service::ExtractAttributeToResource(edge, edge.FindElementByName("B"), "Background", "Bg", false, &err));
    CHECK_TRUE(edge.SourceText().find("<SolidColorBrush x:Key=\"Bg\" Color=\"#FF112233\"/>") != std::string::npos);
    return 0;
}
