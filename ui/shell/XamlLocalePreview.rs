module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

public partial class StudioShell {
    public Button _btnXamlLocalePreview = null;
    public Button _btnXamlRtlPreview = null;
    public string _xamlLocaleDocument = "";
    public bool _xamlLocaleRtl = false;
    private string _xamlLocaleChoices = "";
    private string _xamlLocaleSelection = "";
    private string _xamlLocaleCaption = "";
    private bool _xamlLocaleUnavailable = false;
    private ContextMenu _xamlLocaleMenu = null;
    private ResourceDictionary _xamlLocalePending = null;
    private ResourceDictionary _xamlLocaleResources = null;
    private ResourceDictionary _xamlLastMountedLocaleResources = null;

    public void AddXamlLocalePreviewControls(StackPanel panel) {
        var self = this;
        this._btnXamlLocalePreview = this.MakeDropdownButton(
            this.LocText("XamlLocaleBtn", "Locale"),
            this.LocText("TipXamlLocaleBtn", "Preview a project language dictionary on this artboard only"),
            "Theme.BgInput", "Theme.TextSecondary");
        this._btnXamlLocalePreview.Height = 22.0f;
        this._btnXamlLocalePreview.Click += (object s, RoutedEventArgs e) => { self.OpenXamlLocalePreviewMenu(); };
        panel.AddChild(this._btnXamlLocalePreview);

        this._btnXamlRtlPreview = this.MakeTinyButton(
            this.LocText("XamlRtlBtn", "RTL"),
            this.LocText("TipXamlRtlOff", "Preview inherited right-to-left layout on this artboard. Authored direction overrides still apply."),
            "Theme.Transparent", "Theme.TextSecondary", "");
        this._btnXamlRtlPreview.Height = 22.0f;
        this._btnXamlRtlPreview.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlLocaleRtl(); };
        panel.AddChild(this._btnXamlRtlPreview);
        this.SyncXamlLocaleButtons();
    }

    public void HostBeginXamlLocaleResources() {
        this._xamlLocalePending = null;
    }

    public void HostAddXamlLocaleString(string key, string value) {
        if (this._xamlLocalePending == null) { this._xamlLocalePending = new ResourceDictionary(); }
        this._xamlLocalePending.Set(key, value);
    }

    public void HostCommitXamlLocaleResources(bool hasTranslations) {
        this._xamlLocaleResources = hasTranslations ? this._xamlLocalePending : null;
        this._xamlLocalePending = null;
    }

    public void HostSetXamlLocalePreviewState(string document, string choices, string selected, string caption, bool rtl, bool unavailable) {
        if (this._xamlLocaleDocument != document && this._xamlLocaleMenu != null) {
            this._xamlLocaleMenu.IsOpen = false;
        }
        this._xamlLocaleDocument = document;
        this._xamlLocaleChoices = choices;
        this._xamlLocaleSelection = selected;
        this._xamlLocaleCaption = caption;
        this._xamlLocaleUnavailable = unavailable;
        if (this._xamlLocaleRtl != rtl) {
            this.CancelXamlGeometryForLocale();
            this._xamlLocaleRtl = rtl;
            if (rtl) { this.SelectXamlModalTool("select"); }
        }
        this.ApplyXamlLocalePreviewFlow();
        this.SyncXamlLocaleButtons();
    }

    public void ApplyXamlLocalePreviewFlow() {
        if (this.XamlLiveCanvasHost != null) {
            this.XamlLiveCanvasHost.FlowDirection = this._xamlLocaleRtl ? "RightToLeft" : "LeftToRight";
        }
    }

    public void SyncXamlLocaleButtons() {
        bool shown = this._xamlLocaleDocument != null && this._xamlLocaleDocument.Length > 0 && !this._xamlInlinePreviewOn;
        if (this._btnXamlLocalePreview != null) {
            this._btnXamlLocalePreview.Visibility = shown ? Visibility.Visible : Visibility.Collapsed;
            string label = this.LocText("XamlLocaleBtn", "Locale");
            if (this._xamlLocaleUnavailable) { label = this.LocText("XamlLocaleUnavailable", "Locale unavailable"); }
            else if (this._xamlLocaleCaption != null && this._xamlLocaleCaption.Length > 0) { label = this.LocText("XamlLocaleBtn", "Locale") + ": " + this._xamlLocaleCaption; }
            this.SetDropdownButtonLabel(this._btnXamlLocalePreview, label, this._xamlLocaleUnavailable ? "Theme.Warning" : "Theme.TextSecondary");
        }
        if (this._btnXamlRtlPreview != null) {
            this._btnXamlRtlPreview.Visibility = shown ? Visibility.Visible : Visibility.Collapsed;
            this.StyleRestrainedTogglePill(this._btnXamlRtlPreview, this._xamlLocaleRtl, false);
            var label = new TextBlock(this._xamlLocaleRtl ? this.LocText("XamlRtlViewBtn", "RTL: View") : this.LocText("XamlRtlBtn", "RTL"));
            label.FontSize = 10.5f;
            this.BindThemeForeground(label, this._xamlLocaleRtl ? "Theme.TextPrimary" : "Theme.TextSecondary");
            this.ReplaceButtonContentSafely(this._btnXamlRtlPreview, label);
            this._btnXamlRtlPreview.SetToolTip(this._xamlLocaleRtl
                ? this.LocText("TipXamlRtlOn", "RTL preview: select, pan or zoom. Turn off RTL to move, resize or draw. Inspector and XAML remain editable.")
                : this.LocText("TipXamlRtlOff", "Preview inherited right-to-left layout on this artboard. Authored direction overrides still apply."));
        }
        this.RefreshXamlPreviewEnvButtonLabel();
    }

    public void OpenXamlLocalePreviewMenu() {
        if (this._btnXamlLocalePreview == null || this._xamlLocaleDocument == null ||
            this._xamlLocaleDocument.Length == 0 || this._xamlInlinePreviewOn) { return; }
        if (this._xamlLocaleMenu != null) {
            if (this._xamlLocaleMenu.IsOpen) { this._xamlLocaleMenu.IsOpen = false; return; }
            this._xamlLocaleMenu.DisposeSubtree();
        }
        var self = this;
        var menu = new ContextMenu();
        this.PrepareCleanContextMenu(menu);
        string doc = this._xamlLocaleDocument;
        var baseItem = this.MakeStudioMenuItem("", this.LocText("XamlLocaleDefault", "Document Default"),
            this.LocText("XamlLocaleNoDicts", "No preview dictionary"), true,
            this._xamlLocaleSelection.Length == 0, "Theme.TextSecondary");
        baseItem.Click += (object s, RoutedEventArgs e) => { self.ChooseXamlLocalePreview(doc, ""); };
        menu.AddItem(baseItem);
        if (this._xamlLocaleChoices.Length == 0) {
            var empty = this.MakeStudioMenuItem("", this.LocText("XamlLocaleEmptyList", "No project Language-*.xaml dictionaries"), "", false, false, "Theme.TextMuted");
            menu.AddItem(empty);
        } else {
            string[] choices = this._xamlLocaleChoices.Split("|");
            for (int i = 0; i < choices.Length; i += 1) {
                string path = choices[i];
                var item = this.MakeStudioMenuItem("", path, "", true, path == this._xamlLocaleSelection, "Theme.TextSecondary");
                item.Click += (object s, RoutedEventArgs e) => { self.ChooseXamlLocalePreview(doc, path); };
                menu.AddItem(item);
            }
        }
        this._xamlLocaleMenu = menu;
        menu.PlacementTarget = this._btnXamlPreviewEnvMenu != null ? this._btnXamlPreviewEnvMenu : this._btnXamlLocalePreview;
        menu.IsOpen = true;
    }

    public void ChooseXamlLocalePreview(string document, string choice) {
        if (document != this._xamlLocaleDocument || this._xamlInlinePreviewOn) { return; }
        this.DispatchCommand("xaml_set_locale_preview", this.EncodePayloadPair("extra.document", document) +
            this.EncodePayloadPair("extra.change", "locale") + this.EncodePayloadPair("textPayload", choice));
    }

    public void ToggleXamlLocaleRtl() {
        if (this._xamlLocaleDocument == null || this._xamlLocaleDocument.Length == 0 || this._xamlInlinePreviewOn) { return; }
        this.DispatchCommand("xaml_set_locale_preview", this.EncodePayloadPair("extra.document", this._xamlLocaleDocument) +
            this.EncodePayloadPair("extra.change", "rtl") + this.EncodePayloadPair("extra.rtl", this._xamlLocaleRtl ? "0" : "1"));
    }

    private void CancelXamlGeometryForLocale() {
        bool captured = this._xamlDragActive || this._xamlFlowDragActive || this._xamlXfDragActive ||
            this._xamlRotateDragActive || this._xamlPivotDragActive || this._xamlRubberbandActive ||
            this._xamlGridSplitDragging || this._xamlArtboardResizeActive || this._xamlMarqueeSelectActive;
        this.CancelXamlPathVertexDrag();
        if (this._xamlInlineEditActive) { this.CancelXamlInlineTextEdit(); }
        this._xamlDragActive = false;
        this._xamlFlowDragActive = false;
        this._xamlXfDragActive = false;
        this._xamlRotateDragActive = false;
        this._xamlPivotDragActive = false;
        this._xamlRubberbandActive = false;
        this._xamlGridSplitDragging = false;
        this._xamlArtboardResizeActive = false;
        this._xamlMarqueeSelectActive = false;
        this._xamlLayoutLockedCueActive = false;
        this._xamlCanvasCloneSource = -1;
        this._xamlGridAltDrag = false;
        this._xamlFlowSlotVisible = false;
        this._xamlLiveHasGuideX = false;
        this._xamlLiveHasGuideY = false;
        if (this.XamlAdornerCanvas != null) {
            if (captured) { this.XamlAdornerCanvas.ReleaseMouseCapture(); }
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }
}
