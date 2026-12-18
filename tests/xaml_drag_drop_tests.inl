#include "../src/editor/bindings/XamlDragDropAuthoring.hpp"

int TestXamlDragDropAuthoring() {
    using namespace aero_studio;
    const ScopedTempDir project("xaml_drag_drop");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = project.path / "ui/DragDrop.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(file, R"X(<Window x:Class="DnD.Probe"
 xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
 xmlns:tk="urn:unrelated">
 <Window.Resources>
  <Style x:Key="InventoryStyle" TargetType="ListBoxItem">
   <!-- preserve this unrelated Setter -->
   <Setter Property="Opacity" Value="0.8"/>
   <Setter xmlns:i="clr-namespace:Aero.UI.Toolkit;assembly=Aero.UI.Toolkit" Property="i:DragDrop.Transfer" Value="Swap"/>
  </Style>
 </Window.Resources>
 <Grid x:Name="Host">
  <ContentControl x:Name="Slot"/>
  <ListBox x:Name="Inventory" ItemContainerStyle="{StaticResource InventoryStyle}"/>
 </Grid>
</Window>)X"));
    CHECK_TRUE(detail::WriteFileUtf8(project.path / "ui/DragDrop.rs", R"RS(module DnD;
import Aero.UI;
public partial class Probe : Window {
    public Probe() { this.InitializeComponent(); }
    public string ReadSlotRole() {
        return DependencyObject.UnboxString(this.Slot.GetPropertyValue("DragDrop.Role"), "missing");
    }
})RS"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(project.path, &error));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    EditorCommandPayload open{};
    open.assetPath = "ui/DragDrop.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    session.StepFrame(0.016f);
    auto& ctrl = session.XamlController();
    auto& shell = session.AppHost();
    const auto select = [&](const char* name) {
        const int id = ctrl.Dom().FindElementByName(name);
        if (id < 0) return false;
        EditorCommandPayload sel{};
        sel.entityId = static_cast<std::uint64_t>(id);
        return session.ExecuteCommand("xaml_select_element", sel);
    };
    const auto readShell = [&](std::string_view member) {
        aero::UnifiedValue val{};
        std::string text;
        if (shell.ReadScriptMember(shell.RootScriptObject(), member, val))
            (void)detail::ReadUnifiedValueString(shell, val, text);
        return text;
    };
    const auto edit = [&](const char* key, const char* value, std::string token = {}) {
        EditorCommandPayload p{};
        p.SetExtraString("dragDropToken", token.empty() ? readShell("_dragDropToken") : token);
        p.propPath = key;
        p.textPayload = value;
        return session.ExecuteCommand("xaml_edit_drag_drop", p);
    };

    CHECK_TRUE(select("Host"));
    const auto original = ctrl.SourceText();
    const auto oldToken = readShell("_dragDropToken");
    CHECK_TRUE(!oldToken.empty() && edit("IsOverlayHost", "True"));
    CHECK_TRUE(ctrl.SourceText().find("tk1:DragDrop.IsOverlayHost=\"True\"") != std::string::npos);
    CHECK_TRUE(ctrl.SourceText().find("xmlns:tk=\"urn:unrelated\"") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == original);
    CHECK_TRUE(session.ExecuteCommand("redo") && select("Slot"));
    CHECK_TRUE(readShell("_dragDropHost") == "Host");
    CHECK_TRUE(!edit("Role", "Drag", oldToken));
    CHECK_TRUE(!edit("Role", "DragOnly")); // Not an AeroGUI token.
    CHECK_TRUE(edit("Role", "Drop"));
    CHECK_TRUE(edit("Kind", "{Binding Path=GearKind}"));
    CHECK_TRUE(edit("MatchKind", "True"));
    auto slot = ctrl.Dom().FindElementByName("Slot");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(slot, "tk1:DragDrop.Role") == "Drop");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(slot, "tk1:DragDrop.Kind") == "{Binding Path=GearKind}");
    CHECK_TRUE(edit("Kind", "") && !ctrl.Dom().FindAttribute(slot, "tk1:DragDrop.Kind"));

    CHECK_TRUE(select("Inventory"));
    CHECK_TRUE(readShell("_dragDropCaption") == "Shared item style: InventoryStyle");
    const auto before = ctrl.SourceText();
    const auto snapshot = xaml_drag_drop::Inspect(ctrl, "DragDrop.xaml");
    CHECK_TRUE(snapshot.style && snapshot.fields.size() == 4u);
    CHECK_TRUE(snapshot.fields.back().configured && !snapshot.fields.back().editable &&
        snapshot.fields.back().value == "Swap");
    CHECK_TRUE(!edit("Transfer", "Copy") && ctrl.SourceText() == before);
    CHECK_TRUE(edit("Role", "DragAndDrop") && edit("MatchKind", "False"));
    CHECK_TRUE(ctrl.SourceText().find("<!-- preserve this unrelated Setter -->") != std::string::npos);
    CHECK_TRUE(ctrl.SourceText().find("DragDrop.Role\" Value=\"DragAndDrop\"") != std::string::npos);
    CHECK_TRUE(ctrl.SourceText().find("DragDrop.MatchKind\" Value=\"False\"") != std::string::npos);
    auto inventory = ctrl.Dom().FindElementByName("Inventory");
    CHECK_TRUE(!ctrl.Dom().FindAttribute(inventory, "tk1:DragDrop.Role"));
    CHECK_TRUE(edit("Role", "") && ctrl.SourceText().find("DragDrop.Role\" Value=\"DragAndDrop\"") == std::string::npos);
    const auto authored = ctrl.SourceText();
    const auto toolkitImport = authored.find("<tk1:Interaction.Triggers/>");
    CHECK_TRUE(toolkitImport != std::string::npos);
    CHECK_TRUE(authored.find("<tk1:Interaction.Triggers/>", toolkitImport + 1u) == std::string::npos);
    EditorCommandPayload save{};
    save.xamlPayload = authored;
    CHECK_TRUE(session.ExecuteCommand("save_xaml", save) && detail::ReadFileUtf8(file) == authored);
    const bool started = session.ExecuteCommand("play");
    session.StepFrame(0.016f);
    auto& runner = session.UiPreviewRunner();
    auto* live = runner.SandboxUiHost();
    if (!started || !live || !runner.IsRunning())
        for (const auto& log : session.ConsoleEntries()) std::cerr << log.source << ": " << log.message << '\n';
    CHECK_TRUE(started && live && runner.IsRunning() && runner.MountedXamlText() == authored);
    aero::UnifiedValue val{};
    std::string role;
    CHECK_TRUE(live->InvokeScriptMethod(live->RootScriptObject(), "ReadSlotRole", {}, &val) &&
        detail::ReadUnifiedValueString(*live, val, role) && role == "Drop");
    return 0;
}
