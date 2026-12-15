module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    internal Button _motionComponentsEditorButton = null;
    internal Button _motionHostBindingsButton = null;
    internal Popup _motionStructurePopup = null;
    internal StackPanel _motionStructureContent = null;
    internal TextBox _motionBindingAliasBox = null;
    internal bool _motionStructureWasOpen = false;

    internal void BuildMotionStructureButtons(StackPanel row) {
        var self = this;
        this._motionComponentsEditorButton = this.MakeDropdownButton("Component", "Add or configure a nested artboard", "Theme.BgInput", "Theme.TextSecondary");
        this._motionComponentsEditorButton.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_open_nested_component_editor", "");
        };
        row.AddChild(this._motionComponentsEditorButton);
        this._motionHostBindingsButton = this.MakeDropdownButton("Host Inputs", "Manage persistent typed host bindings", "Theme.BgInput", "Theme.TextSecondary");
        this._motionHostBindingsButton.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_open_host_binding_editor", "");
        };
        row.AddChild(this._motionHostBindingsButton);
    }

    internal void RefreshMotionStructureButtons() {
        if (this._motionComponentsEditorButton == null || this._motionHostBindingsButton == null) { return; }
        string board = this._motionScopeBoard != null ? this._motionScopeBoard : "";
        string machine = this._motionScopeMachine != null ? this._motionScopeMachine : "";
        bool show = !this._motionAnim2dActive && board.Length > 0;
        this._motionComponentsEditorButton.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
        this._motionHostBindingsButton.Visibility = show && machine.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    public void HostBeginMotionStructureEditor(int mode) {
        string previousAlias = this._motionBindingAliasBox != null ? this._motionBindingAliasBox.Text : "";
        if (previousAlias == null) { previousAlias = ""; }
        this._motionStructureWasOpen = this._motionStructurePopup != null && this._motionStructurePopup.IsOpen;
        if (this._motionStructurePopup != null) {
            this._motionStructurePopup.IsOpen = false;
            this._motionStructurePopup.DisposeSubtree();
        }
        this._motionStructurePopup = new Popup();
        this._motionStructurePopup.PlacementTarget = mode == 1 ? this._motionHostBindingsButton : this._motionComponentsEditorButton;
        this._motionStructurePopup.Placement = "Bottom";
        this._motionStructurePopup.StaysOpen = false;
        var panel = new Border();
        panel.Width = 310.0f;
        panel.Padding = new Thickness(8.0f);
        this.BindThemeBackground(panel, "Theme.BgSurface");
        this.BindThemeBorder(panel, "Theme.Border");
        panel.BorderThickness = new Thickness(1.0f);
        var scroll = new ScrollViewer();
        scroll.MaxHeight = 370.0f;
        this._motionStructureContent = new StackPanel();
        this._motionStructureContent.Spacing = 3.0f;
        scroll.Content = this._motionStructureContent;
        panel.Child = scroll;
        this._motionStructurePopup.Child = panel;
        this._motionBindingAliasBox = null;
        this.HostAddMotionStructureEditorText(mode == 1 ? "Host input mappings · saved in this .amob" : "Nested artboard component");
        if (mode == 1) {
            this._motionBindingAliasBox = new TextBox();
            this.StyleStudioTextBox(this._motionBindingAliasBox);
            this._motionBindingAliasBox.PlaceholderText = "Alias, e.g. IsOpen";
            this._motionBindingAliasBox.Text = previousAlias;
            this._motionStructureContent.AddChild(this._motionBindingAliasBox);
            this.HostAddMotionStructureEditorText("Enter an alias, then choose its typed input.");
        }
    }

    public void HostAddMotionStructureEditorText(string label) {
        var text = new TextBlock(label);
        text.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(text, "Theme.TextSecondary");
        this._motionStructureContent.AddChild(text);
    }

    public void HostAddMotionStructureEditorAction(string label, string command, string payload) {
        var entry = new Button();
        entry.SetContent(label);
        this.StyleFlatButton(entry);
        var self = this;
        entry.Click += (object s, RoutedEventArgs e) => {
            if (command == "motion_set_host_binding") {
                if (self._motionBindingAliasBox == null) { return; }
                string alias = self._motionBindingAliasBox.Text;
                if (alias == null || alias.Length == 0) { return; }
                self.DispatchCommand(command, payload + self.EncodePayloadPair("extra.name", self._motionBindingAliasBox.Text));
            } else if (command == "motion_remove_host_binding") {
                self.DispatchCommand(command, payload);
            } else {
                if (self._motionStructurePopup != null) { self._motionStructurePopup.IsOpen = false; }
                self.DispatchCommand(command, payload);
            }
        };
        this._motionStructureContent.AddChild(entry);
    }

    public void HostShowMotionStructureEditor(bool open) {
        if (this._motionStructurePopup != null) { this._motionStructurePopup.IsOpen = open || this._motionStructureWasOpen; }
    }

    internal void AddMotionNestedComponentMenu(ContextMenu menu, int node) {
        var item = this.MakeStudioMenuItem("edit", "Configure Nested Component…", "", false, false, "Theme.Info");
        var self = this;
        item.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_open_nested_component_editor", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(node)));
        };
        menu.AddItem(item);
    }
}
