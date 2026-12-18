module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public class XamlVfxSlotRow {
    public string Group = "";
    public string Kind = "";
    public bool SourceOnly;
    public bool Removable;
    public string[] Keys = new string[0];
    public string[] Values = new string[0];
}

public partial class StudioShell {
    public string _xamlVfxToken = "";
    public int _xamlVfxOwner = -1;
    public bool _xamlVfxHasClip;
    public XamlVfxSlotRow[] _xamlVfxSlots;
    private Popup _xamlVfxColorPopup = null;

    public void HostResetXamlVfx(string token, int owner, bool hasClip) {
        this._xamlVfxToken = token == null ? "" : token;
        this._xamlVfxOwner = owner;
        this._xamlVfxHasClip = hasClip;
        this._xamlVfxSlots = new XamlVfxSlotRow[0];
    }

    public void HostAddXamlVfxSlot(string group, string kind, bool sourceOnly, bool removable) {
        var entry = new XamlVfxSlotRow();
        entry.Group = group;
        entry.Kind = kind;
        entry.SourceOnly = sourceOnly;
        entry.Removable = removable;
        this._xamlVfxSlots.Push(entry);
    }

    public void HostAddXamlVfxField(string key, string literal) {
        if (this._xamlVfxSlots == null || this._xamlVfxSlots.Length == 0) { return; }
        var entry = this._xamlVfxSlots[this._xamlVfxSlots.Length - 1];
        entry.Keys.Push(key);
        entry.Values.Push(literal);
    }

    public void SendXamlVfxEdit(string token, string group, string key, string literal) {
        if (token == null || token.Length == 0 || token != this._xamlVfxToken) { return; }
        this.DispatchCommand("xaml_edit_visual_effect",
            this.EncodePayloadPair("extra.vfxToken", token) +
            this.EncodePayloadPair("extra.vfxGroup", group) +
            this.EncodePayloadPair("propPath", key) +
            this.EncodePayloadPair("textPayload", literal));
    }

    public void OpenVfxColorPickerPopup(UIElement anchor, string group, string token, string key, string currentHex) {
        var self = this;
        if (this._xamlVfxColorPopup != null) {
            this._xamlVfxColorPopup.IsOpen = false;
            this._xamlVfxColorPopup = null;
        }
        var pop = new Popup();
        pop.Placement = "Bottom";
        pop.StaysOpen = false;
        var card = new Border();
        card.Padding = new Thickness(6.0f);
        this.StyleFloatingOverlaySurface(card, 6.0f);
        var col = new StackPanel();
        col.Spacing = 4.0f;
        var title = new TextBlock("Pick " + key);
        title.FontSize = 10.5f;
        this.BindThemeForeground(title, "Theme.TextMuted");
        col.AddChild(title);
        string[] swatches = "#FF000000|#CC000000|#80000000|#00000000|#FFFFFFFF|#CCFFFFFF|#40FFFFFF|#00FFFFFF|#FF06B6D4|#FF3B82F6|#FF6366F1|#FFA855F7|#FF22C55E|#FFF59E0B|#FFEF4444|#FFEC4899".Split("|");
        for (int r = 0; r < 2; r += 1) {
            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 3.0f;
            for (int c = 0; c < 8; c += 1) {
                string hex = swatches[r * 8 + c];
                var sw = new Button();
                sw.Width = 18.0f;
                sw.Height = 18.0f;
                sw.Padding = new Thickness(0.0f);
                sw.CornerRadius = new CornerRadius(3.0f);
                sw.BorderThickness = new Thickness(hex == currentHex ? 1.6f : 1.0f);
                sw.Background = new SolidColorBrush(hex);
                this.BindThemeBorder(sw, hex == currentHex ? "Theme.AccentHover" : "Theme.Border");
                this.MarkButtonLocalChrome(sw);
                sw.SetToolTip(hex);
                sw.Click += (object s, RoutedEventArgs e) => {
                    pop.IsOpen = false;
                    self.SendXamlVfxEdit(token, group, key, hex);
                };
                row.AddChild(sw);
            }
            col.AddChild(row);
        }
        card.Child = col;
        pop.Child = card;
        pop.PlacementTarget = anchor;
        this._xamlVfxColorPopup = pop;
        pop.IsOpen = true;
    }

    private void AddVfxButton(Panel row, string label, string group, string token, string operation, string value) {
        var self = this;
        var button = this.MakeTinyButton(label, label, "Theme.BgInput", "Theme.TextPrimary", "");
        button.Click += (object sender, RoutedEventArgs e) => { self.SendXamlVfxEdit(token, group, operation, value); };
        row.AddChild(button);
    }

    private void AddVfxParameter(Panel row, string group, string token, string key, string value) {
        var self = this;
        bool isColor = key.Contains("Color");
        bool isComposite = key.Contains("Point") || key == "Rect" || key == "Center";
        bool isNumeric = !isColor && !isComposite;
        var grid = new Grid();
        grid.SetColumnDefinitions(isColor ? "*,20,*" : (isNumeric ? "*,*,18,18" : "*,*"));
        grid.ColumnSpacing = 3.0f;
        var nameText = new TextBlock(key);
        nameText.FontSize = 10.5f;
        nameText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(nameText, "Theme.TextSecondary");
        grid.AddChild(nameText);

        var input = this.MakeCompactXamlTextBox(value, key, 11.0f);
        input.IsEnabled = token.Length > 0;
        input.KeyDown += (object sender, KeyEventArgs ke) => {
            if (ke != null && ke.Key == KeyCode.Enter && input.Text != null && token.Length > 0) {
                self.SendXamlVfxEdit(token, group, key, input.Text.Trim());
                ke.Handled = true;
            }
        };
        input.LostFocus += (object sender, RoutedEventArgs re) => {
            if (input.Text != null && token.Length > 0) {
                string nextVal = input.Text.Trim();
                if (nextVal.Length > 0 && nextVal != value) {
                    self.SendXamlVfxEdit(token, group, key, nextVal);
                }
            }
        };

        int nextCol = 1;
        if (isColor) {
            var swatch = new Border();
            swatch.Width = 18.0f;
            swatch.Height = 18.0f;
            swatch.CornerRadius = new CornerRadius(3.0f);
            swatch.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(swatch, "Theme.Border");
            if (value != null && value.StartsWith("#") && (value.Length == 7 || value.Length == 9)) {
                swatch.Background = new SolidColorBrush(value);
            } else {
                this.BindThemeBackground(swatch, "Theme.Accent");
            }
            swatch.VerticalAlignment = VerticalAlignment.Center;
            swatch.SetToolTip("Click to open color & alpha palette");
            swatch.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (token.Length == 0) { return; }
                self.OpenVfxColorPickerPopup(swatch, group, token, key, value);
                if (e != null) { e.Handled = true; }
            };
            UIElement.SetGridColumn(swatch, nextCol);
            grid.AddChild(swatch);
            nextCol += 1;
        }

        UIElement.SetGridColumn(input, nextCol);
        grid.AddChild(input);
        nextCol += 1;

        if (isNumeric) {
            float step = (key == "Opacity" || key.Contains("Offset")) && !key.Contains("Global") && !key.Contains("Local")
                ? 0.1f : (key == "Direction" || key.StartsWith("Rotation") ? 5.0f : 2.0f);
            var btnDec = this.MakeTinyButton("−", "Decrease " + key, "Theme.BgInput", "Theme.TextSecondary", "");
            var btnInc = this.MakeTinyButton("+", "Increase " + key, "Theme.BgInput", "Theme.TextSecondary", "");
            btnDec.Width = 18.0f; btnInc.Width = 18.0f;
            btnDec.Padding = new Thickness(0.0f); btnInc.Padding = new Thickness(0.0f);
            btnDec.IsEnabled = token.Length > 0;
            btnInc.IsEnabled = token.Length > 0;
            btnDec.Click += (object s, RoutedEventArgs e) => {
                float cur = ParseUtil.ParseFloat(input.Text, 0.0f);
                self.SendXamlVfxEdit(token, group, key, self.FloatToStr(cur - step));
            };
            btnInc.Click += (object s, RoutedEventArgs e) => {
                float cur = ParseUtil.ParseFloat(input.Text, 0.0f);
                self.SendXamlVfxEdit(token, group, key, self.FloatToStr(cur + step));
            };
            UIElement.SetGridColumn(btnDec, nextCol);
            UIElement.SetGridColumn(btnInc, nextCol + 1);
            grid.AddChild(btnDec);
            grid.AddChild(btnInc);
        }
        row.AddChild(grid);
    }

    public void AppendXamlVfxEditor(Panel stack, int elemId) {
        if (this._xamlVfxOwner != elemId || this._xamlVfxSlots == null || this._xamlVfxSlots.Length == 0) {
            if (this.FindStagedXamlPropSource("Effect") != 0) {
                stack.AddChild(this.MakeCtxSectionTitle("Effect  ·  " + this.LocText("XamlVfxSourceOnly", "Read-only here; edit XAML")));
            }
            return;
        }
        string token = this._xamlVfxToken;
        string sourceOnly = this.LocText("XamlVfxSourceOnly", "Read-only here; edit XAML");
        for (int i = 0; i < this._xamlVfxSlots.Length; i += 1) {
            var entry = this._xamlVfxSlots[i];
            string group = entry.Group;
            string label = group == "Effect" ? this.LocText("XamlVfxEffect", "Visual effect") :
                (group == "OpacityMask" ? this.LocText("XamlVfxMask", "Opacity mask") :
                (group == "Clip" ? "Geometry Clip" :
                 this.LocText("XamlVfxProjection", "Aero 3D projection")));
            if (entry.SourceOnly) {
                stack.AddChild(this.MakeCtxSectionTitle(label + "  ·  " + sourceOnly));
                continue;
            }
            if (entry.Kind.Length == 0 && token.Length == 0) { continue; }
            stack.AddChild(this.MakeCtxSectionTitle(entry.Kind.Length > 0 ? label + "  ·  " + entry.Kind : label));
            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 3.0f;
            if (entry.Kind.Length == 0) {
                if (group == "Effect") {
                    this.AddVfxButton(row, this.LocText("XamlVfxAddBlur", "+ Blur"), group, token, "Add", "BlurEffect");
                    this.AddVfxButton(row, this.LocText("XamlVfxAddShadow", "+ Drop Shadow"), group, token, "Add", "DropShadowEffect");
                } else if (group == "OpacityMask") {
                    this.AddVfxButton(row, this.LocText("XamlVfxAddMask", "+ Linear Fade"), group, token, "Add", "LinearGradientBrush");
                } else if (group == "Clip") {
                    this.AddVfxButton(row, "+ Rect Clip", group, token, "Add", "RectangleGeometry");
                    this.AddVfxButton(row, "+ Circle Clip", group, token, "Add", "EllipseGeometry");
                } else {
                    this.AddVfxButton(row, this.LocText("XamlVfxAddProjection", "+ Plane Projection"), group, token, "Add", "PlaneProjection");
                }
                stack.AddChild(row);
                continue;
            }
            for (int p = 0; p < entry.Keys.Length; p += 1) {
                this.AddVfxParameter(stack, group, token, entry.Keys[p], entry.Values[p]);
            }
            if (token.Length > 0 && entry.Removable) {
                this.AddVfxButton(row, this.LocText("XamlVfxRemove", "Remove"), group, token, "Remove", "");
                stack.AddChild(row);
            }
        }
    }
}
