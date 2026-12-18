module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    public string _xaml3DKeyToken;
    public string _xaml3DKeyTarget;
    public string[] _xaml3DKeyBase;
    public bool[] _xaml3DKeyAllowed;
    public Popup _xaml3DKeyMenu;
    public Popup _xaml3DKeyPopup;
    public TextBlock _xaml3DKeyStatus;
    public Button _btnXaml3DKey;
    public string[] _xaml3DTrackTargets;
    public string[] _xaml3DTrackProps;
    public string[] _xaml3DTrackCurves;

    public void ClearXaml3DTrackCurves() {
        this._xaml3DTrackTargets = new string[0];
        this._xaml3DTrackProps = new string[0];
        this._xaml3DTrackCurves = new string[0];
    }

    public void HostAddXaml3DTrackCurve(string target, string prop, string curve) {
        if (this._xaml3DTrackTargets == null) { this.ClearXaml3DTrackCurves(); }
        this._xaml3DTrackTargets.Push(target);
        this._xaml3DTrackProps.Push(prop);
        this._xaml3DTrackCurves.Push(curve);
    }

    public float Xaml3DTrackEase(int track, int rightKey, float t, float fallback) {
        if (this._xaml3DTrackTargets == null) { return fallback; }
        for (int i = 0; i < this._xaml3DTrackTargets.Length; i += 1) {
            if (this._xaml3DTrackTargets[i] != this._sbTrackTargets[track] ||
                this._xaml3DTrackProps[i] != this._sbTrackProps[track]) { continue; }
            string[] modes = this._xaml3DTrackCurves[i].Split(";");
            if (rightKey >= modes.Length) { return fallback; }
            string mode = modes[rightKey];
            if (mode == "L") { return t; }
            if (mode == "D") { return t < 1.0f ? 0.0f : 1.0f; }
            if (mode.StartsWith("S")) {
                float x1 = 0.0f; float y1 = 0.0f; float x2 = 1.0f; float y2 = 1.0f;
                this.ParseSplineQuad(mode.Substring(1), ref x1, ref y1, ref x2, ref y2);
                return this.EvaluateCubicBezierWith(t, x1, y1, x2, y2);
            }
            return fallback;
        }
        return fallback;
    }

    public void HostSetXaml3DKeyContext(string token, string target) {
        this._xaml3DKeyToken = token;
        this._xaml3DKeyTarget = target;
        this._xaml3DKeyBase = new string[0];
        this._xaml3DKeyAllowed = new bool[0];
        this.RefreshXaml3DKeyButton();
    }

    public void HostAddXaml3DKeyField(string value, bool editable) {
        this._xaml3DKeyBase.Push(value);
        this._xaml3DKeyAllowed.Push(editable);
        if (this._xaml3DKeyAllowed.Length == 9) { this.RefreshXaml3DKeyButton(); }
    }

    public void RefreshXaml3DKeyButton() {
        if (this._btnXaml3DKey != null) { this._btnXaml3DKey.IsEnabled = this.CanOpenXaml3DKeyframes(); }
    }

    public bool CanOpenXaml3DKeyframes() {
        return this._xaml3DKeyAllowed != null && this._xaml3DKeyAllowed.Length == 9 &&
            this._xaml3DKeyToken != null && this._xaml3DKeyToken.Length > 0 && !this._xamlSbPlaying;
    }

    public string Xaml3DKeyField(int index) {
        string[] keys = "RotationX|RotationY|RotationZ|TranslateX|TranslateY|TranslateZ|CenterX|CenterY|CenterZ".Split("|");
        return keys[index];
    }

    public string Xaml3DKeyLabel(int index) {
        string[] labels = "Rotate X|Rotate Y|Rotate Z|Translate X|Translate Y|Depth Z|Pivot X|Pivot Y|Pivot Z".Split("|");
        return labels[index];
    }

    public void OpenXaml3DKeyMenu(Button anchor) {
        if (!this.CanOpenXaml3DKeyframes()) { return; }
        var self = this;
        if (this._xaml3DKeyMenu != null) {
            this._xaml3DKeyMenu.IsOpen = false;
            this._xaml3DKeyMenu.DisposeSubtree();
        }
        // MenuItem closes all popups after Click, including an editor opened
        // from its callback. This button picker explicitly closes only itself.
        var picker = new Popup();
        picker.StaysOpen = false;
        picker.Placement = "Bottom";
        picker.PlacementTarget = anchor;
        var card = new Border();
        card.Width = 168.0f;
        card.Padding = new Thickness(4.0f);
        this.StyleFloatingOverlaySurface(card, 6.0f);
        var choices = new StackPanel();
        choices.Spacing = 2.0f;
        for (int i = 0; i < 9; i += 1) {
            if (!this._xaml3DKeyAllowed[i]) { continue; }
            int index = i;
            string label = this.Xaml3DKeyLabel(i);
            var item = this.MakeTinyButton(label, "Set storyboard " + label, "Theme.Transparent", "Theme.TextPrimary", "");
            item.Name = "Xaml3DKeyChoice" + EditorMath.IntToStr(i);
            item.HorizontalAlignment = HorizontalAlignment.Stretch;
            item.HorizontalContentAlignment = HorizontalAlignment.Left;
            item.Height = 21.0f;
            item.Click += (object s, RoutedEventArgs e) => {
                picker.IsOpen = false;
                self.OpenXaml3DKeyPopup(anchor, index);
            };
            choices.AddChild(item);
        }
        card.Child = choices;
        picker.Child = card;
        this._xaml3DKeyMenu = picker;
        picker.IsOpen = true;
    }

    public int FindXaml3DTrack(string target, string field) {
        return this.FindActiveStoryboardTrackIndex(target, "Transform3D." + field);
    }

    public void CloseXaml3DKeyPopup() {
        if (this._xaml3DKeyPopup != null) { this._xaml3DKeyPopup.IsOpen = false; }
    }

    public void OpenXaml3DKeyPopup(Button anchor, int index) {
        if (!this.CanOpenXaml3DKeyframes() || !this._xaml3DKeyAllowed[index]) { return; }
        var self = this;
        if (this._xaml3DKeyPopup != null) {
            this._xaml3DKeyPopup.IsOpen = false;
            this._xaml3DKeyPopup.DisposeSubtree();
        }
        string token = this._xaml3DKeyToken;
        string field = this.Xaml3DKeyField(index);
        string board = this._xamlSbName;
        string old = "";
        float currentSec = this._xamlSbPlayheadSec;
        int track = this.FindXaml3DTrack(this._xaml3DKeyTarget, field);
        string value = this._xaml3DKeyBase[index];
        if (track >= 0 && currentSec >= this._sbTrackStarts[track]) {
            value = this.EvaluateTrackValueStringAtTime(track, currentSec);
        }
        if (track >= 0 && this._sbSelectedTrackIdx == track) {
            float[] times = new float[0]; string[] values = new string[0];
            this.ParseTrackKeys(this._sbTrackKeysSpecs[track], "Double", ref times, ref values);
            int keyIndex = this._sbSelectedKeyIdx;
            if (keyIndex >= 0 && keyIndex < times.Length &&
                Math.Absf(times[keyIndex] - currentSec) <= 0.001f) {
                old = this.FormatStoryboardTime(times[keyIndex]);
                value = values[keyIndex];
            }
        }
        var popup = new Popup();
        popup.Placement = "Bottom";
        popup.PlacementTarget = anchor;
        popup.StaysOpen = false;
        var border = new Border();
        border.Width = 300.0f;
        border.Padding = new Thickness(8.0f);
        this.StyleFloatingOverlaySurface(border, 6.0f);
        var body = new StackPanel();
        body.Spacing = 5.0f;
        var headline = new TextBlock("3D keyframe · " + this.Xaml3DKeyLabel(index));
        this.BindThemeForeground(headline, "Theme.TextPrimary");
        body.AddChild(headline);
        var context = new TextBlock(board + " · " + this._xaml3DKeyTarget + " · base transform unchanged");
        context.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(context, "Theme.TextMuted");
        body.AddChild(context);
        var timeBox = this.MakeCompactXamlTextBox(this.FormatStoryboardTime(currentSec), "Time (seconds)", 11.5f);
        var valueBox = this.MakeCompactXamlTextBox(value, "3D value", 11.5f);
        body.AddChild(new TextBlock("Time (seconds)"));
        body.AddChild(timeBox);
        body.AddChild(new TextBlock(index < 3 ? "Value (degrees)" : "Value (DIP)"));
        body.AddChild(valueBox);
        timeBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Escape) { self.CloseXaml3DKeyPopup(); e.Handled = true; }
        };
        valueBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Escape) { self.CloseXaml3DKeyPopup(); e.Handled = true; }
        };
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 4.0f;
        var write = this.MakeTinyButton("Set key", "Add or update the key at this time.", "Theme.BgInput", "Theme.TextPrimary", "");
        write.Click += (object s, RoutedEventArgs e) => {
            self.SendXaml3DKeyEdit(token, field, board, timeBox.Text, valueBox.Text, "");
        };
        row.AddChild(write);
        if (old.Length > 0) {
            var move = this.MakeTinyButton("Move key", "Retime the selected key without changing its easing.", "Theme.BgInput", "Theme.TextPrimary", "");
            move.Click += (object s, RoutedEventArgs e) => {
                self.SendXaml3DKeyEdit(token, field, board, timeBox.Text, valueBox.Text, old);
            };
            row.AddChild(move);
        }
        var cancel = this.MakeTinyButton("Cancel", "Close without changing XAML.", "Theme.Transparent", "Theme.TextMuted", "");
        cancel.Click += (object s, RoutedEventArgs e) => { self.CloseXaml3DKeyPopup(); };
        row.AddChild(cancel);
        body.AddChild(row);
        var status = new TextBlock("");
        status.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(status, "Theme.Warning");
        this._xaml3DKeyStatus = status;
        body.AddChild(status);
        border.Child = body;
        popup.Child = border;
        this._xaml3DKeyPopup = popup;
        popup.IsOpen = true;
    }

    public void SendXaml3DKeyEdit(string token, string field, string board, string time, string value, string from) {
        if (this._timingTrackDraftDirty) {
            this.HostReportXaml3DKeyframe("Write the pending timeline edits to XAML before changing a 3D key.", false);
            return;
        }
        this.DispatchCommand("xaml_edit_3d_keyframe", this.EncodePayloadPair("extra.3dKeyToken", token) +
            this.EncodePayloadPair("extra.sbName", board) + this.EncodePayloadPair("extra.sbTime", time) +
            this.EncodePayloadPair("extra.fromTime", from) + this.EncodePayloadPair("propPath", field) +
            this.EncodePayloadPair("textPayload", value));
    }

    public void HostReportXaml3DKeyframe(string message, bool ok) {
        if (this._xaml3DKeyStatus != null) { this._xaml3DKeyStatus.Text = message; }
        if (ok) { this.CloseXaml3DKeyPopup(); }
    }

    public void HostRevealXaml3DKeyframe(string target, string field, string time) {
        int track = this.FindXaml3DTrack(target, field);
        if (track < 0) { return; }
        float timeSec = ParseUtil.ParseFloat(time, this._xamlSbPlayheadSec);
        this._sbSelectedTrackIdx = track;
        this._xamlSbPlayheadSec = timeSec;
        this._xamlSbScrubPreviewActive = true;
        float[] times = new float[0]; string[] values = new string[0];
        this.ParseTrackKeys(this._sbTrackKeysSpecs[track], "Double", ref times, ref values);
        for (int i = 0; i < times.Length; i += 1) {
            if (Math.Absf(times[i] - timeSec) <= 0.001f) { this._sbSelectedKeyIdx = i; break; }
        }
        this.UpdateStoryboardTimeReadout();
        this.SyncStoryboardKeyValueBox();
        this.ApplyXamlStoryboardPreviewAtTime(timeSec);
        this.SyncXamlInspectorPlayheadValues();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
    }

    // Writes the same rendered scalar channels as AeroGUI's runtime animator,
    // without mutating the authored CompositeTransform3D object used as the base.
    public bool ApplyXaml3DPreviewScalar(UIElement target, string prop, float value, bool useBase) {
        CompositeTransform3D base3D = target.Transform3D;
        if (useBase && base3D == null) { return false; }
        if (prop == "Rotation3DX" || prop == "Rot3DX") { target.Rotation3DX = useBase ? base3D.RotationX : value; }
        else if (prop == "Rotation3DY" || prop == "Rot3DY") { target.Rotation3DY = useBase ? base3D.RotationY : value; }
        else if (prop == "Rotation3DZ" || prop == "Rot3DZ") { target.Rotation3DZ = useBase ? base3D.RotationZ : value; }
        else if (prop == "Translation3DX" || prop == "Trans3DX") { target.Translation3DX = useBase ? base3D.TranslateX : value; }
        else if (prop == "Translation3DY" || prop == "Trans3DY") { target.Translation3DY = useBase ? base3D.TranslateY : value; }
        else if (prop == "Translation3DZ" || prop == "Trans3DZ") { target.Translation3DZ = useBase ? base3D.TranslateZ : value; }
        else if (prop == "Transform3D.CenterX") {
            target.SetPropertyValue(prop, DependencyObject.BoxFloat(useBase ? base3D.CenterX : value));
        } else if (prop == "Transform3D.CenterY") {
            target.SetPropertyValue(prop, DependencyObject.BoxFloat(useBase ? base3D.CenterY : value));
        } else if (prop == "Transform3D.CenterZ") {
            target.SetPropertyValue(prop, DependencyObject.BoxFloat(useBase ? base3D.CenterZ : value));
        } else { return false; }
        return true;
    }
}
