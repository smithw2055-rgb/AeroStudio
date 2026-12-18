module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

public class XamlDragDropField {
    public string Key = "";
    public string Value = "";
    public bool Editable;
    public bool Configured;
}

public partial class StudioShell {
    public string _dragDropToken = "";
    public string _dragDropCaption = "";
    public string _dragDropHost = "";
    public bool _dragDropTargetOnly;
    public XamlDragDropField[] _dragDropFields;

    public void HostResetXamlDragDrop(string token, string caption, string host, bool targetOnly) {
        this._dragDropToken = token;
        this._dragDropCaption = caption;
        this._dragDropHost = host;
        this._dragDropTargetOnly = targetOnly;
        this._dragDropFields = new XamlDragDropField[0];
    }

    public void HostAddXamlDragDropField(string key, string value, bool editable, bool configured) {
        var f = new XamlDragDropField();
        f.Key = key;
        f.Value = value;
        f.Editable = editable;
        f.Configured = configured;
        this._dragDropFields.Push(f);
    }

    public void ApplyXamlDragDropField(string token, string key, string value) {
        if (token == null || token.Length == 0 || token != this._dragDropToken) { return; }
        string payload = this.EncodePayloadPair("extra.dragDropToken", token) +
                         this.EncodePayloadPair("propPath", key) +
                         this.EncodePayloadPair("textPayload", value);
        this.DispatchCommand("xaml_edit_drag_drop", payload);
    }

    private TextBlock MakeXamlDragDropLabel(string text, bool headline) {
        var label = new TextBlock(text);
        label.FontSize = headline ? 11.5f : 10.5f;
        label.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(label, headline ? "Theme.TextPrimary" : "Theme.TextMuted");
        return label;
    }

    public void AddXamlDragDropChoice(ContextMenu menu, string token, string key, string label, string value) {
        var self = this;
        var row = this.MakeStudioMenuItem("edit", label, "", false, false, "Theme.TextPrimary");
        row.Click += (object s, RoutedEventArgs e) => {
            self.ApplyXamlDragDropField(token, key, value);
        };
        menu.AddItem(row);
    }

    private string XamlDragDropRoleLabel(string value) {
        if (value == "DragAndDrop") { return "Source + target"; }
        if (value == "Drag") { return "Source only"; }
        if (value == "Drop") { return "Target only"; }
        if (value == "None") { return "Disabled"; }
        return value;
    }

    private void AddXamlDragDropFieldUi(StackPanel body, XamlDragDropField field, string token) {
        var self = this;
        string key = field.Key;
        if (key == "Transfer") {
            body.AddChild(this.MakeXamlDragDropLabel("Transfer: automatic move or swap", false));
            if (field.Configured) {
                body.AddChild(this.MakeXamlDragDropLabel("Authored Transfer=" + field.Value + " is not used by this runtime.", false));
            }
            return;
        }
        string label = key;
        if (key == "IsOverlayHost") { label = "Overlay host"; }
        if (key == "MatchKind") { label = "Match kind"; }
        string current = field.Configured ? field.Value : "Not set locally";
        if (key == "Role" && field.Configured) { current = this.XamlDragDropRoleLabel(current); }
        if (!field.Editable) {
            body.AddChild(this.MakeXamlDragDropLabel(label + ": " + current + " (edit in XAML)", false));
            return;
        }
        var row = new Grid();
        row.SetColumnDefinitions("Auto,*");
        row.ColumnSpacing = 6.0f;
        var name = this.MakeXamlDragDropLabel(label, false);
        name.VerticalAlignment = VerticalAlignment.Center;
        row.AddChild(name);
        if (key == "Kind") {
            var fields = new Grid();
            fields.SetColumnDefinitions("*,Auto");
            fields.ColumnSpacing = 3.0f;
            var box = this.MakeCompactXamlTextBox(field.Configured ? field.Value : "", "Literal or {Binding Path=Kind}", 11.0f);
            fields.AddChild(box);
            var apply = this.MakeTinyButton("Apply", "Apply a literal or simple Binding. Clear and apply to unset.", "Theme.BgInput", "Theme.TextPrimary", "");
            apply.Click += (object s, RoutedEventArgs e) => {
                self.ApplyXamlDragDropField(token, key, box.Text);
            };
            UIElement.SetGridColumn(apply, 1);
            fields.AddChild(apply);
            UIElement.SetGridColumn(fields, 1);
            row.AddChild(fields);
        } else {
            var pick = this.MakeDropdownButton(current, "Set " + label, "Theme.BgInput", "Theme.TextPrimary");
            pick.Click += (object s, RoutedEventArgs e) => {
                // Reuse the existing interaction popup lifetime management.
                if (self._interactionPickerMenu != null) {
                    self._interactionPickerMenu.IsOpen = false;
                    self._interactionPickerMenu.DisposeSubtree();
                }
                var menu = new ContextMenu();
                self.PrepareCleanContextMenu(menu);
                self.AddXamlDragDropChoice(menu, token, key, "Not set locally", "");
                if (key == "Role") {
                    self.AddXamlDragDropChoice(menu, token, key, "Disabled", "None");
                    self.AddXamlDragDropChoice(menu, token, key, "Target only", "Drop");
                    if (!self._dragDropTargetOnly) {
                        self.AddXamlDragDropChoice(menu, token, key, "Source only", "Drag");
                        self.AddXamlDragDropChoice(menu, token, key, "Source + target", "DragAndDrop");
                    }
                } else {
                    self.AddXamlDragDropChoice(menu, token, key, "Enabled", "True");
                    self.AddXamlDragDropChoice(menu, token, key, "Disabled", "False");
                }
                self._interactionPickerMenu = menu;
                menu.PlacementTarget = pick;
                menu.IsOpen = true;
            };
            UIElement.SetGridColumn(pick, 1);
            row.AddChild(pick);
        }
        body.AddChild(row);
    }

    public void AddXamlDragDropEditor() {
        if (this._dragDropFields == null || this._dragDropToken == null || this._dragDropToken.Length == 0) { return; }
        var body = new StackPanel();
        body.Spacing = 4.0f;
        body.AddChild(this.MakeXamlDragDropLabel("Drag & Drop", true));
        body.AddChild(this.MakeXamlDragDropLabel(this._dragDropCaption, false));
        if (this._dragDropHost.Length > 0) {
            body.AddChild(this.MakeXamlDragDropLabel("Authored host in ancestry: " + this._dragDropHost, false));
        } else {
            body.AddChild(this.MakeXamlDragDropLabel("No explicit host in this ancestry. Use Live to check the drag overlay.", false));
        }
        for (int i = 0; i < this._dragDropFields.Length; i += 1) {
            this.AddXamlDragDropFieldUi(body, this._dragDropFields[i], this._dragDropToken);
        }
        this._xamlTriggersBody.AddChild(body);
    }
}
