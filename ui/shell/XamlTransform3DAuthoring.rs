module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    private string _xaml3DToken = "";
    private int _xaml3DOwner = -1;
    private int _xaml3DKind = 0;
    private string[] _xaml3DValues;
    private bool[] _xaml3DEditable;

    public void HostResetXamlTransform3D(string token, int owner, int kind) {
        this._xaml3DToken = token;
        this._xaml3DOwner = owner;
        this._xaml3DKind = kind;
        this._xaml3DValues = new string[0];
        this._xaml3DEditable = new bool[0];
    }

    public void HostAddXamlTransform3DField(string value, bool editable) {
        this._xaml3DValues.Push(value);
        this._xaml3DEditable.Push(editable);
    }

    public void SendXamlTransform3DEdit(string token, string field, string value) {
        if (token.Length == 0 || token != this._xaml3DToken) { return; }
        this.DispatchCommand("xaml_edit_transform_3d",
            this.EncodePayloadPair("extra.transform3DToken", token) +
            this.EncodePayloadPair("propPath", field) +
            this.EncodePayloadPair("textPayload", value));
    }

    private void AppendXamlTransform3D(StackPanel target, int owner) {
        if (owner != this._xaml3DOwner) { return; }
        var self = this;
        string token = this._xaml3DToken;
        bool canEditBase = token.Length > 0 && this._xamlAnimationTarget == "Base" &&
            !this._xamlSbPlaying && !this._xamlSbScrubPreviewActive && !this._xamlInlinePreviewOn && !this._isPlayMode;
        var card = this.MakeCtxCardBorder();
        card.Name = "XamlInspectorTransform3D";
        var body = new StackPanel();
        body.Spacing = 3.0f;
        var title = new TextBlock("3D Transform");
        title.FontSize = 12.0f;
        this.BindThemeForeground(title, "Theme.TextPrimary");
        body.AddChild(title);
        card.Child = body;
        target.AddChild(card);
        if (this._xaml3DKind == 0) {
            var add = this.MakeTinyButton("Add 3D Transform", "Adds a CompositeTransform3D with a small Y rotation.", "Theme.BgInput", "Theme.TextPrimary", "");
            add.IsEnabled = canEditBase;
            add.Click += (object s, RoutedEventArgs e) => { self.SendXamlTransform3DEdit(token, "Add", ""); };
            body.AddChild(add);
            return;
        }
        if (this._xaml3DKind != 1 || this._xaml3DValues == null || this._xaml3DValues.Length != 9) {
            var message = new TextBlock("This projection or linked transform is edited in XAML.");
            message.FontSize = 10.0f;
            message.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(message, "Theme.TextMuted");
            body.AddChild(message);
            return;
        }
        string[] captions = "Rotation (degrees)|Translate / depth (DIP)|Center / pivot (DIP)".Split("|");
        string[] axes = "X|Y|Z".Split("|");
        string[] fields = "RotationX|RotationY|RotationZ|TranslateX|TranslateY|TranslateZ|CenterX|CenterY|CenterZ".Split("|");
        bool hasReadonly = false;
        for (int rowIndex = 0; rowIndex < 3; rowIndex += 1) {
            var group = new TextBlock(captions[rowIndex]);
            group.FontSize = 10.0f;
            this.BindThemeForeground(group, "Theme.TextMuted");
            body.AddChild(group);
            var row = new Grid();
            row.SetColumnDefinitions("*,*,*");
            row.ColumnSpacing = 2.0f;
            body.AddChild(row);
            for (int axis = 0; axis < 3; axis += 1) {
                int index = rowIndex * 3 + axis;
                string field = fields[index];
                string literal = this._xaml3DValues[index];
                if (!this._xaml3DEditable[index]) {
                    var lockedField = new TextBlock(axes[axis] + ": XAML");
                    lockedField.FontSize = 10.0f;
                    lockedField.SetToolTip(field + ": " + literal);
                    this.BindThemeForeground(lockedField, "Theme.TextMuted");
                    UIElement.SetGridColumn(lockedField, axis);
                    row.AddChild(lockedField);
                    hasReadonly = true;
                } else {
                    var fieldInput = new NumericScrubber();
                    fieldInput.Height = 22.0f;
                    fieldInput.Label = axes[axis];
                    fieldInput.SetToolTip(field);
                    fieldInput.Minimum = -100000.0f;
                    fieldInput.Maximum = 100000.0f;
                    fieldInput.Step = 0.1f;
                    fieldInput.Decimals = 2;
                    fieldInput.Value = ParseUtil.ParseFloat(literal, 0.0f);
                    fieldInput.IsEnabled = canEditBase;
                    fieldInput.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                        self.SendXamlTransform3DEdit(token, field, self.FloatToStr(ev.NewValue));
                    };
                    UIElement.SetGridColumn(fieldInput, axis);
                    row.AddChild(fieldInput);
                }
            }
        }
        if (!canEditBase && token.Length > 0) {
            var baseNote = new TextBlock("Return to Base to change these static values.");
            baseNote.FontSize = 10.0f;
            baseNote.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(baseNote, "Theme.TextMuted");
            body.AddChild(baseNote);
        }
        if (this.CanOpenXaml3DKeyframes()) {
            var keys = this.MakeTinyButton("3D Keyframes…", "Set a storyboard key at the playhead; does not change the base transform.", "Theme.BgInput", "Theme.AccentHover", "");
            keys.Click += (object s, RoutedEventArgs e) => { self.OpenXaml3DKeyMenu(keys); };
            body.AddChild(keys);
        }
        if (hasReadonly) {
            var note = new TextBlock("XAML fields keep their authored expressions.");
            note.FontSize = 10.0f;
            note.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(note, "Theme.TextMuted");
            body.AddChild(note);
        }
    }
}
