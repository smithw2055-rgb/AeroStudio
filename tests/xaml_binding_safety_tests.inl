int TestXamlBindingSafety() {
    using namespace aero_studio;
    using Data = XamlDesignDataSynthesizer;
    const std::string raw = " {Binding Path=Items[1,2], Source={StaticResource Vm}, UpdateSourceTrigger=PropertyChanged, "
                            "TargetNullValue=NA, FallbackValue='old', Unknown={Custom 'a,b'}} ";
    CHECK_TRUE(Data::PatchBindingMarkup(raw, {}).value_or("") == raw);
    std::string expected = raw;
    expected.replace(expected.find("'old'"), 5, "'two, values'");
    CHECK_TRUE(Data::PatchBindingMarkup(raw, {{"FallbackValue", "two, values"}}).value_or("") == expected);
    CHECK_TRUE(Data::PatchBindingMarkup("{Binding}", {}).value_or("") == "{Binding}");
    CHECK_TRUE(Data::PatchBindingMarkup("{Binding}", {{"Mode", "Default"}}).value_or("") == "{Binding}");
    CHECK_TRUE(!Data::PatchBindingMarkup("{MultiBinding}", {{"Path", "X"}}));
    CHECK_TRUE(!Data::PatchBindingMarkup("{Binding Path=Unclosed[1}", {{"FallbackValue", "X"}}));

    const std::string markup = R"(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" x:DataType="vm:Page">
      <StackPanel DataContext="{Binding Left}"><TextBlock x:Name="L" Text="{Binding Name}"/></StackPanel>
      <StackPanel DataContext="{Binding Right}"><TextBlock x:Name="R" Text="{Binding Name}"/></StackPanel>
      <TextBlock x:Name="C"><TextBlock.Text><Binding Path="Name"/></TextBlock.Text></TextBlock>
    </Grid>)";
    aero::XamlDomDocument dom;
    CHECK_TRUE(aero::XamlDomDocument::Parse(markup, dom));
    CHECK_TRUE(Data::HasPropertyElement(dom, dom.FindElementByName("C"), "Text"));
    CHECK_TRUE(!Data::HasPropertyElement(dom, dom.FindElementByName("L"), "Text"));
    const std::vector<XamlBindingCandidate> candidates = {
        {"Page", "Left", "Property", "LeftItem", "", 1},
        {"Page", "Right", "Property", "RightItem", "", 1}
    };
    CHECK_TRUE(Data::ResolveBindingContextType(dom, dom.FindElementByName("L"), candidates) == "LeftItem");
    CHECK_TRUE(Data::ResolveBindingContextType(dom, dom.FindElementByName("R"), candidates) == "RightItem");
    const auto preview = Data::BuildDesignTimePreviewXaml(
        markup, R"({"Name":"wrong","Left":{"Name":"left"},"Right":{"Name":"right"}})", true);
    CHECK_TRUE(aero::XamlDomDocument::Parse(preview, dom));
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("L"), "Text").value_or("") == "left");
    CHECK_TRUE(dom.GetAttributeValue(dom.FindElementByName("R"), "Text").value_or("") == "right");
    CHECK_TRUE(preview.find("DataContext=\"{Binding Left}\"") != std::string::npos);
    CHECK_TRUE(preview.find("<TextBlock.Text>") != std::string::npos);

    const auto root = std::filesystem::temp_directory_path() / "AeroStudio-Binding-Safety-Paths";
    const auto a = root / "ui" / "left" / "Same.xaml";
    const auto b = root / "ui" / "right" / "Same.xaml";
    CHECK_TRUE(!Data::ResolveSampleDataJsonPath(root, a).empty());
    CHECK_TRUE(Data::ResolveSampleDataJsonPath(root, a) != Data::ResolveSampleDataJsonPath(root, b));
    CHECK_TRUE(Data::ResolveSampleDataJsonPath(root, a) != Data::ResolveSampleDataJsonPath(root, a, "Empty"));
    CHECK_TRUE(Data::ResolveSampleDataJsonPath(root, root / ".." / "Other.xaml").empty());
    return 0;
}
