int TestXamlScopedRename() {
    using namespace aero_studio;
    // Only the marked references may change. Equal names in another template,
    // resource keys, string-format text, escaped markup and path segments are data.
    const auto document = [](std::string part, std::string page) {
        std::string text = R"xml(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
  <Grid.Resources>
    <ControlTemplate x:Key="Primary" TargetType="Button">
      <Grid>
        <Border x:Name="@part"/>
        <TextBlock Name="Taken" Text="{Binding Path=Title, ElementName = '@part', FallbackValue='Title, ElementName=Title'}"/>
        <TextBlock Text="{MultiBinding {Binding ElementName=@part}, {Binding ElementName=&quot;@part&quot;, Path=Title}}"/>
        <TextBlock Text="{Binding Converter={StaticResource Title}, StringFormat='&#65; &amp; {0}', ElementName=@part}"/>
        <TextBlock><TextBlock.Text><Binding ElementName="@part" Path="Title"/></TextBlock.Text></TextBlock>
        <TextBlock><TextBlock.Text><Binding><Binding.ElementName> @part </Binding.ElementName></Binding></TextBlock.Text></TextBlock>
        <TextBlock Text="{}{Binding ElementName=Title}"/>
        <TextBlock Text="{Binding ElementName=TitleSuffix}"/>
        <TextBlock Text="{Binding Path=Items[0,ElementName=Title], FallbackValue='ElementName=Title'}"/>
        <TextBlock Text="ElementName=Title"/>
        <TextBlock Text="{Custom ElementName=Title}"/>
        <Grid.Resources>
          <Storyboard x:Key="Pulse"><DoubleAnimation Storyboard.TargetName="@part" Storyboard.TargetProperty="Opacity"/></Storyboard>
        </Grid.Resources>
      </Grid>
      <ControlTemplate.Triggers>
        <Trigger Property="IsMouseOver" Value="True"><Setter TargetName="@part" Property="Opacity" Value="1"/></Trigger>
      </ControlTemplate.Triggers>
    </ControlTemplate>
    <DataTemplate x:Key="Other"><Grid>
      <Border x:Name="Title"/><Border x:Name="Renamed"/>
      <TextBlock Text="{Binding ElementName=Title}"/>
      <Grid.Resources><Storyboard x:Key="Pulse"><DoubleAnimation Storyboard.TargetName="Title" Storyboard.TargetProperty="Opacity"/></Storyboard></Grid.Resources>
    </Grid></DataTemplate>
  </Grid.Resources>
  <Button Name="@page" Content="{Binding ElementName=@page}"/>
</Grid>)xml";
        const auto fill = [&text](std::string_view marker, const std::string& value) {
            for (auto pos = text.find(marker); pos != std::string::npos; pos = text.find(marker, pos + value.size())) {
                text.replace(pos, marker.size(), value);
            }
        };
        fill("@part", part);
        fill("@page", page);
        return text;
    };
    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    const auto original = document("Title", "Title");
    CHECK_TRUE(ctrl.LoadSource(original));
    const auto part = ctrl.Dom().FindElementByName("Title");
    CHECK_TRUE(part >= 0);
    CHECK_TRUE(!ctrl.RenameElementXName(part, "Taken"));
    CHECK_TRUE(!ctrl.RenameElementXName(part, "Bad-Name"));
    CHECK_TRUE(ctrl.SourceText() == original);
    CHECK_TRUE(ctrl.RenameElementXName(part, " Renamed "));
    const auto expected = document("Renamed", "Title");
    CHECK_TRUE(ctrl.SourceText() == expected);
    CHECK_TRUE(bus.Undo() && ctrl.SourceText() == original);
    CHECK_TRUE(bus.Redo() && ctrl.SourceText() == expected);

    EditorTransactionBus secondBus;
    XamlDesignerController reopened(secondBus);
    CHECK_TRUE(reopened.LoadSource(ctrl.SourceText()));
    const auto page = reopened.Dom().FindElementAtOffset(expected.find("Name=\"Title\" Content="));
    CHECK_TRUE(page >= 0);
    CHECK_TRUE(reopened.ClassifyPropertySource(page, "Opacity") != XamlValueSourceKind::AnimatedOrVsm);
    CHECK_TRUE(reopened.RenameElementXName(page, "PageTitle"));
    CHECK_TRUE(reopened.SourceText() == document("Renamed", "PageTitle"));
    return 0;
}
