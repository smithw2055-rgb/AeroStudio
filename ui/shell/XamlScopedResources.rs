module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    public string _xamlResourceDocumentToken = "";
    public string[] _xamlResIdentities;
    public UIElement[] _xamlBrushDropSlots;
    public string[] _xamlBrushDropProps;
    public int _xamlBrushDropTarget = -1;

    public void HostSetXamlResourceDocument(string token) {
        this._xamlResourceDocumentToken = token == null ? "" : token;
    }

    public bool CanApplyXamlResourceRow(string scope, string kind, string identity) {
        return identity != null && identity.Length > 0 && (scope == "Local" || scope == "Merged") &&
            (kind == "SolidColorBrush" || kind == "LinearGradientBrush" || kind == "RadialGradientBrush");
    }

    public bool CanApplyXamlStyleRow(string scope, string kind, string identity) {
        return identity != null && identity.Length > 0 && (scope == "Local" || scope == "Merged") &&
            kind == "Style";
    }

    public void ApplyXamlResourceRow(string identity, string docToken, int target, string prop) {
        this.ApplyXamlResourceRowEx(identity, docToken, target, prop, false);
    }

    public void ApplyXamlResourceRowEx(string identity, string docToken, int target, string prop, bool fromArtboardDrop) {
        if (identity == null || identity.Length == 0 || docToken == null || docToken.Length == 0 || target < 0) { return; }
        if (prop == null || prop.Length == 0) { prop = "Background"; }
        string enc = this.EncodePayloadPair("extra.resourceRef", identity) +
            this.EncodePayloadPair("extra.document", docToken) +
            this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(target)) +
            this.EncodePayloadPair("extra.recording", this._xamlVsmRecording ? "1" : "0") +
            this.EncodePayloadPair("extra.artboardDrop", fromArtboardDrop ? "1" : "0") +
            this.EncodePayloadPair("propPath", prop);
        this.DispatchCommand("xaml_apply_scoped_resource", enc);
    }

    public void GoToXamlResourceRow(string identity) {
        if (identity == null || identity.Length == 0) { return; }
        this.DispatchCommand("xaml_goto_resource", this.EncodePayloadPair("extra.resourceRef", identity));
    }

    public void AttachXamlResourceDrag(UIElement dragLabel, string key, string identity, string docToken) {
        if (dragLabel == null || identity == null || identity.Length == 0) { return; }
        StudioShell self = this;
        dragLabel.IsHitTestVisible = true;
        dragLabel.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e == null || self._xamlInlinePreviewOn || self._isPlayMode || self._xamlVsmRecording) { return; }
            self.BeginDragCandidate("xaml_brush_resource", "xaml", self._xamlCtxSelectedId, identity, docToken, key, e.X, e.Y);
            e.Handled = true;
        };
    }

    public void AttachXamlStyleDrag(UIElement dragLabel, string key, string identity, string docToken) {
        if (dragLabel == null || identity == null || identity.Length == 0) { return; }
        StudioShell self = this;
        dragLabel.IsHitTestVisible = true;
        dragLabel.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e == null || self._xamlInlinePreviewOn || self._isPlayMode || self._xamlVsmRecording) { return; }
            self.BeginDragCandidate("xaml_style_resource", "xaml", self._xamlCtxSelectedId, identity, docToken, key, e.X, e.Y);
            e.Handled = true;
        };
    }

    public void ClearXamlBrushDropSlots(int target) {
        this._xamlBrushDropTarget = target;
        this._xamlBrushDropSlots = new UIElement[0];
        this._xamlBrushDropProps = new string[0];
    }

    public void RegisterXamlBrushDropSlot(UIElement slot, string prop, int target) {
        if (target != this._xamlBrushDropTarget || this._xamlBrushDropSlots == null) { return; }
        this._xamlBrushDropSlots.Push(slot);
        this._xamlBrushDropProps.Push(prop);
    }

    public int FindXamlBrushDropSlot(float x, float y, int target, string docToken) {
        if (this._xamlBrushDropSlots == null || this._xamlBrushDropTarget < 0 || this._xamlBrushDropTarget != target ||
            this._xamlBrushDropTarget != this._xamlCtxSelectedId || docToken != this._xamlResourceDocumentToken ||
            this._xamlInlinePreviewOn || this._isPlayMode || this._xamlVsmRecording) { return -1; }
        for (int i = 0; i < this._xamlBrushDropSlots.Length; i += 1) {
            var slot = this._xamlBrushDropSlots[i];
            if (this.IsPointInElement(slot, x, y)) { return i; }
        }
        return -1;
    }
}
