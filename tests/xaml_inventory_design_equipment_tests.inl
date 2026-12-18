// Project-scoped data beyond the old 512-node ceiling, mounted with
// dictionaries resolved in the same way as an actual editable document.
int TestXamlInventoryDesignEquipment() {
    using namespace aero_studio;
    using detail::ReadFileUtf8;
    using detail::WriteFileUtf8;
    const ScopedTempDir fixture("xaml_inventory_design_equipment");
    const auto page = fixture.path / "ui/MainHud.xaml";
    const auto theme = fixture.path / "ui/Theme/Equipment.xaml";
    const auto sample = fixture.path / "ui/SampleData/ui/MainHud.xaml/Default.json";
    CHECK_TRUE(WriteFileUtf8(fixture.path / "Inventory.aeroproj", R"X({
        "format":"aeroproj-v2","projectName":"Design Equipment",
        "defaultRenderMode":"ui","startupXamlPath":"ui/MainHud.xaml"
    })X"));
    CHECK_TRUE(WriteFileUtf8(page, R"X(<Grid Width="820" Height="560"
      xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
      xmlns:aero="clr-namespace:AeroGUIExtensions"
      xmlns:tk="clr-namespace:Aero.UI.Toolkit;assembly=Aero.UI.Toolkit"
      xmlns:system="clr-namespace:System">
      <Grid.Resources><ResourceDictionary><ResourceDictionary.MergedDictionaries>
        <ResourceDictionary Source="Theme/Equipment.xaml"/>
      </ResourceDictionary.MergedDictionaries></ResourceDictionary></Grid.Resources>
      <StackPanel>
        <ContentControl x:Name="SlotHand" Style="{StaticResource HandSlot}" Content="{Binding Player.Slots[0], Mode=TwoWay}"/>
        <Control x:Name="DamageTotal" Style="{StaticResource RollingNumber}">
          <Custom.Number_Single><MultiBinding>
            <MultiBinding.Converter><aero:MathConverter Expression="{}{0}+{1}"/></MultiBinding.Converter>
            <Binding Path="Player.Dps"/><Binding Path="Content.Dps" ElementName="SlotHand"/>
          </MultiBinding></Custom.Number_Single>
        </Control>
        <ListBox x:Name="EquipmentPack" ItemsSource="{Binding Inventory}" ItemTemplate="{StaticResource EquipmentCard}" ItemsPanel="{StaticResource BagPanel}"/>
      </StackPanel>
    </Grid>)X"));
    CHECK_TRUE(WriteFileUtf8(theme, R"X(<ResourceDictionary
      xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
      xmlns:aero="clr-namespace:AeroGUIExtensions"
      xmlns:tk="clr-namespace:Aero.UI.Toolkit;assembly=Aero.UI.Toolkit"
      xmlns:system="clr-namespace:System">
      <DataTemplate x:Key="EquipmentCard"><Border Padding="2" Background="#223322">
        <TextBlock Text="{Binding Name}"/>
      </Border></DataTemplate>
      <DataTemplate x:Key="EquippedCard"><Border Background="#224466">
        <TextBlock Text="{Binding Name}"/>
      </Border></DataTemplate>
      <ItemsPanelTemplate x:Key="BagPanel"><UniformGrid Columns="5"/></ItemsPanelTemplate>
      <Style x:Key="SlotBase" TargetType="ContentControl">
        <Setter Property="ContentTemplate" Value="{StaticResource EquippedCard}"/>
      </Style>
      <Style x:Key="HandSlot" TargetType="ContentControl" BasedOn="{StaticResource SlotBase}"/>
      <ControlTemplate x:Key="RollingNumberTemplate" TargetType="Control">
        <ControlTemplate.CustomProperties><CustomProperty Name="Number" Type="system:Single"/></ControlTemplate.CustomProperties>
        <ControlTemplate.Resources>
          <Storyboard x:Key="Roll"><DoubleAnimationUsingKeyFrames Storyboard.TargetName="Reference" Storyboard.TargetProperty="(FrameworkElement.MaxHeight)">
            <SplineDoubleKeyFrame Value="{Binding Path=MaxWidth, ElementName=Reference}" KeyTime="0:0:0.300"/>
          </DoubleAnimationUsingKeyFrames></Storyboard>
        </ControlTemplate.Resources>
        <Grid>
          <tk:Interaction.Triggers><tk:PropertyChangedTrigger x:Name="OnNumberChanged" Binding="{Binding Path=MaxWidth, ElementName=Reference}">
            <tk:ControlStoryboardAction Storyboard="{StaticResource Roll}"/>
          </tk:PropertyChangedTrigger></tk:Interaction.Triggers>
          <Decorator x:Name="Reference" MaxWidth="{Binding Path=(Custom.Number_Single), RelativeSource={RelativeSource TemplatedParent}}" MaxHeight="0"/>
          <TextBlock Text="{Binding Path=MaxHeight, ElementName=Reference, StringFormat=F0}"/>
        </Grid>
      </ControlTemplate>
      <Style x:Key="RollingNumber" TargetType="Control">
        <Setter Property="Template" Value="{StaticResource RollingNumberTemplate}"/>
      </Style>
    </ResourceDictionary>)X"));
    std::string json = R"X({"Player":{"Dps":2174,"TotalDps":-9999,"Slots":[{"Name":"Equipped sample, not gameplay","Dps":8}]},"Inventory":[)X";
    for (int i=0; i<45; ++i) {
        if (i>0) json += ',';
        json += "{\"Name\":\"Bag row " + std::to_string(i) + '"';
        // Count actual model values, not whitespace or file size.
        for (int stat = 0; stat < 11; ++stat)
            json += ",\"Property" + std::to_string(stat) + "\":0";
        json += '}';
    }
    json += "]}";
    CHECK_TRUE(WriteFileUtf8(sample, json));
    std::string legendary = json;
    const auto modify = [&](std::string_view from, std::string_view to) {
        const auto at = legendary.find(from);
        if (at == std::string::npos) return false;
        legendary.replace(at, from.size(), to);
        return true;
    };
    CHECK_TRUE(modify("\"Dps\":2174", "\"Dps\":1800") && modify("\"Dps\":8", "\"Dps\":-12"));
    const auto legendarySample = sample.parent_path() / "Legendary.json";
    CHECK_TRUE(WriteFileUtf8(legendarySample, legendary));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(fixture.path, &error));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    const auto settle = [&] { for (int i=0; i<5; ++i) session.StepFrame(0.016f); };
    EditorCommandPayload open;
    open.assetPath = "ui/MainHud.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    CHECK_TRUE(host.InvokeScriptMethod(shell, "OpenXamlDataPanel", {}));
    settle();
    const auto sourceText = session.XamlController().SourceText();
    const auto pageBytes = ReadFileUtf8(page);
    const auto themeBytes = ReadFileUtf8(theme);
    const auto undo = session.TransactionBus().UndoCount();
    aero::UnifiedValue rawValid{};
    CHECK_TRUE(host.ReadScriptMember(shell, "_xamlDataPanelRawValid", rawValid) &&
        std::get_if<bool>(&rawValid) && *std::get_if<bool>(&rawValid));
    const auto textsOnStage = [&] {
        std::unordered_set<std::string> text;
        aero::UnifiedValue v{}, n{};
        aero::NativeHandle handle{};
        if (!host.ReadScriptMember(shell, "XamlLiveCanvasHost", v)) return text;
        const auto* board = std::get_if<aero::ObjectRef>(&v);
        if (!board || !host.ReadScriptMember(*board, "__nativeHandle", n) || !n.tryGetNativeHandle(handle)) return text;
        std::vector<aero::VisualNodeId> stack{host.World().ResolveHandle(handle)};
        while (!stack.empty()) {
            const auto id = stack.back();
            stack.pop_back();
            const auto* node = host.World().GetNode(id);
            if (!node) continue;
            if (node->HasTextData()) text.insert(node->Text().text);
            stack.insert(stack.end(), node->children.begin(), node->children.end());
        }
        return text;
    };
    const auto design = textsOnStage();
    for (int i=0; i<45; ++i) CHECK_TRUE(design.count("Bag row "+std::to_string(i)) == 1);
    CHECK_TRUE(design.count("Equipped sample, not gameplay") == 1 && design.count("2182") == 1);
    CHECK_TRUE(!design.count("-9999"));  // actual sum, not the deliberately stale TotalDps
    EditorCommandPayload preset;
    preset.textPayload = "Legendary";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset));
    settle();
    CHECK_TRUE(textsOnStage().count("1788") == 1 && !textsOnStage().count("2182"));
    EditorCommandPayload enable;
    enable.extras["enabled"] = "0";
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_sample_data", enable));
    settle();
    const auto off = textsOnStage();
    CHECK_TRUE(!off.count("Bag row 0") && !off.count("Equipped sample, not gameplay") &&
               !off.count("1788") && !off.count("2182"));
    enable.extras["enabled"] = "1";
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_sample_data", enable));
    settle();
    CHECK_TRUE(textsOnStage().count("Bag row 44") == 1 &&
               textsOnStage().count("Equipped sample, not gameplay") == 1 &&
               textsOnStage().count("1788") == 1);
    preset.textPayload = "Default";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset));
    settle();
    CHECK_TRUE(textsOnStage().count("2182") == 1 && !textsOnStage().count("1788"));
    CHECK_TRUE(session.XamlController().SourceText() == sourceText && ReadFileUtf8(page) == pageBytes &&
               ReadFileUtf8(theme) == themeBytes && ReadFileUtf8(sample) == json &&
               ReadFileUtf8(legendarySample) == legendary &&
               session.TransactionBus().UndoCount() == undo);
    return 0;
}
