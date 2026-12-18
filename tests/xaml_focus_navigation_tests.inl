int TestXamlFocusNavigation() {
    using namespace aero_studio;
    XamlLanguageService lang;
    CHECK_TRUE(lang.DefaultTabStop("Button") == true);
    CHECK_TRUE(lang.DefaultTabStop("UserControl") == false);
    CHECK_TRUE(lang.DefaultTabStop("Page") == false);
    CHECK_TRUE(!lang.DefaultTabStop("Grid").has_value());
    const auto schema = lang.InspectTypeSchema("Button");
    bool visible = false;
    for (const auto& p : schema.properties) {
        if (p.name == "IsTabStop") visible = p.inspectorVisible && p.kindStr == "Bool" && p.writable;
        if (p.name.find("XYFocus") == 0u) CHECK_TRUE(!p.inspectorVisible);
    }
    CHECK_TRUE(visible);

    const std::string source = R"XML(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
  <Grid.Resources>
    <DataTemplate x:Key="Row"><Grid><Button x:Name="Back"/><Button XYFocusUp="Back"/></Grid></DataTemplate>
    <Button x:Key="Spare" x:Name="Detached"/>
  </Grid.Resources>
  <Button x:Name="Equip" XYFocusRight="Back" XYFocusDown="Gone" XYFocusLeft="Hidden" XYFocusUp="Locked"/>
  <Button Name="Back" IsTabStop="False"/>
  <Button x:Name="Hidden" Visibility="Collapsed"/>
  <Button x:Name="Locked" Focusable="False"/>
  <Button x:Name="Disabled" IsEnabled="False"/>
  <Button XYFocusUp="{Binding Next}" XYFocusRight="Disabled" Content="Back"/>
</Grid>)XML";
    auto check = [&](const std::string& text) -> int {
        int missing = 0, blocked = 0;
        for (const auto& d : lang.ValidateXaml(text)) {
            if (d.code == "XAML007") {
                CHECK_TRUE(d.line1Based == 6 && d.length == 4 && d.message.find("Gone") != std::string::npos);
                ++missing;
            }
            if (d.code == "XAML008") ++blocked;
        }
        CHECK_TRUE(missing == 1 && blocked == 3);
        return 0;
    };
    CHECK_TRUE(check(source) == 0);
    const auto col = source.find("XYFocusRight=") + 14u - source.find("  <Button x:Name=\"Equip\"");
    const auto items = lang.CompleteXamlAt(source, 5, col);
    CHECK_TRUE(items.size() == 1 && items[0].label == "Back" && items[0].insertText == "Back");
    auto locate = [&](const std::string& text) {
        return lang.LocateDefinition(text, 5, col, std::vector<XamlResourceEntry>{},
            std::vector<XamlScriptSourceRef>{}, "ui/Panel.xaml");
    };
    const auto loc = locate(source);
    CHECK_TRUE(loc && loc->line1Based == 7 && loc->symbolName == "Back" && loc->filePath == "ui/Panel.xaml");
    auto duplicate = source;
    duplicate.insert(duplicate.rfind("</Grid>"),
        R"XML(<Button x:Name="Back"/>)XML");
    CHECK_TRUE(!locate(duplicate));
    bool ambiguous = false;
    for (const auto& d : lang.ValidateXaml(duplicate)) {
        if (d.code == "XAML007" && d.message.find("ambiguous") != std::string::npos) ambiguous = true;
    }
    CHECK_TRUE(ambiguous);

    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    CHECK_TRUE(ctrl.LoadSource(source));
    const auto id = ctrl.Dom().FindElementAtOffset(source.find("Name=\"Back\" IsTabStop"));
    CHECK_TRUE(id >= 0 && ctrl.RenameElementXName(id, "Leave"));
    const auto renamed = ctrl.SourceText();
    CHECK_TRUE(renamed.find("XYFocusRight=\"Leave\"") != std::string::npos);
    CHECK_TRUE(renamed.find("XYFocusUp=\"Back\"") != std::string::npos);
    CHECK_TRUE(renamed.find("Content=\"Back\"") != std::string::npos);
    CHECK_TRUE(check(renamed) == 0);
    CHECK_TRUE(bus.Undo() && ctrl.SourceText() == source);
    CHECK_TRUE(bus.Redo() && ctrl.SourceText() == renamed);
    return 0;
}

// Opt-in end-to-end test. These are injected key and D-pad events, not a device test.
int TestXamlFocusRuntime() {
    using namespace aero_studio;
    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    CHECK_TRUE(ctrl.LoadSource(R"XML(<Window x:Class="Shop.Navigation"
    xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
  <StackPanel Orientation="Horizontal">
    <Button x:Name="Equip" Width="80" Content="Equip"/>
    <Button x:Name="Sell" Width="80" Content="Sell"/>
    <Button x:Name="Back" Width="80" Content="Back"/>
  </StackPanel>
</Window>)XML"));
    auto id = [&](const char* name) { return ctrl.Dom().FindElementByName(name); };
    CHECK_TRUE(ctrl.Session().SetAttributeFromDesigner(id("Sell"), "IsTabStop", "False"));
    CHECK_TRUE(ctrl.Session().SetAttributeFromDesigner(id("Equip"), "XYFocusRight", "Back"));
    CHECK_TRUE(ctrl.RenameElementXName(id("Back"), "Leave"));

    aero::AeroV3CompileInput input{};
    input.xamlPath = "ui/Navigation.xaml";
    input.xamlContent = ctrl.SourceText();
    input.scriptSources.push_back({"ui/Navigation.rs", R"RS(module Shop;
import Aero.UI;
public partial class Navigation : Window {
    public Navigation() { this.InitializeComponent(); }
})RS"});
    input.stdlibRootDir = AEROGUI_STDLIB_DIR;
    input.allowDiskCache = false;
    const auto compiled = aero::AeroCompilerV3{}.Compile(input);
    for (const auto& d : compiled.diagnostics) std::cerr << d << '\n';
    CHECK_TRUE(compiled.succeeded && !compiled.programImageBytes.empty());
    aero::AeroAppHostConfig cfg{};
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.requestedBackend = aero::RequestedBackend::Software;
    cfg.viewportWidth = 320u;
    cfg.viewportHeight = 180u;
    aero::AeroAppHost host(cfg);
    CHECK_TRUE(host.InitializeRuntime());
    CHECK_TRUE(host.LoadProgramImageBytes(compiled.programImageBytes.data(), compiled.programImageBytes.size()));
    host.StepFrame(0.016f, true);
    const auto equip = host.FindVisualByOwnerName("Equip");
    const auto sell = host.FindVisualByOwnerName("Sell");
    const auto leave = host.FindVisualByOwnerName("Leave");
    CHECK_TRUE(equip.IsValid() && sell.IsValid() && leave.IsValid());
    CHECK_TRUE(host.World().GetXYFocusTarget(equip, aero::FocusDirection::Right) == leave);
    auto& router = host.InputRouter();
    CHECK_TRUE(router.SetFocus(equip));
    auto tab = [&](std::uint8_t mods) {
        for (bool down : {true, false}) {
            host.InjectKey(aero::KeyCode::Tab, down, mods);
            host.StepFrame(0.016f, true);
        }
    };
    tab(aero::KeyMod_None);
    CHECK_TRUE(router.FocusedNode() == leave);
    tab(aero::KeyMod_Shift);
    CHECK_TRUE(router.FocusedNode() == equip);
    CHECK_TRUE(router.DispatchGamepadButton(aero::GamepadButton::DPadRight, true).consumed);
    CHECK_TRUE(router.FocusedNode() == leave);
    CHECK_TRUE(router.DispatchGamepadButton(aero::GamepadButton::DPadLeft, true).consumed);
    CHECK_TRUE(router.FocusedNode() == sell);
    return 0;
}
