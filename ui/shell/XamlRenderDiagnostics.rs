module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

public partial class StudioShell {
    public bool _xamlDiagHudOn = false;
    public bool _xamlDiagSafeOn = false;
    public bool _xamlDiagBoundsOn = false;
    public string _xamlDiagInlineHud = "";
    public string _xamlDiagGameHud = "";
    public string _xamlDiagInlineBounds = "";
    public string _xamlDiagGameBounds = "";
    public bool _xamlDiagGameLocal = false;
    public ContextMenu _xamlDiagGameMenu;
    public Button _btnGameXamlDiagnostics;

    public void AppendXamlRenderDiagnosticsMenu(ContextMenu menu) {
        menu.AddItem(this.MakeStudioMenuSeparator());
        StudioShell self = this;
        var stats = this.MakeStudioMenuItem("eye", "Live UI Render HUD", "", true,
            this._xamlDiagHudOn, this._xamlDiagHudOn ? "Theme.AccentHover" : "Theme.TextMuted");
        stats.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlRenderDiagnostic("hud"); };
        menu.AddItem(stats);
        var guide = this.MakeStudioMenuItem("gizmo_rect", "Safe Area Guides (90% / 95%)", "", true,
            this._xamlDiagSafeOn, this._xamlDiagSafeOn ? "Theme.AccentHover" : "Theme.TextMuted");
        guide.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlRenderDiagnostic("safe"); };
        menu.AddItem(guide);
        var bounds = this.MakeStudioMenuItem("gizmo_rect", "Live UI Layout Bounds (not wireframe)", "", true,
            this._xamlDiagBoundsOn, this._xamlDiagBoundsOn ? "Theme.AccentHover" : "Theme.TextMuted");
        bounds.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlRenderDiagnostic("bounds"); };
        menu.AddItem(bounds);
        var unavailable = this.MakeStudioMenuItem("eye", "GPU Wireframe / Batches / Overdraw unavailable", "", false,
            false, "Theme.TextMuted");
        unavailable.IsEnabled = false;
        menu.AddItem(unavailable);
        this.AppendXamlFocusGraphMenu(menu);
    }

    public void BuildGameXamlDiagnosticsButton(ToolBar toolbar) {
        StudioShell self = this;
        this._btnGameXamlDiagnostics = this.MakeIconDropdownButton("eye", "UI Diag", "Local UI rendering diagnostics and safe-area guides",
            "Theme.BgInput", "Theme.TextSecondary", "Theme.TextSecondary");
        this._btnGameXamlDiagnostics.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlDiagGameMenu != null && self._xamlDiagGameMenu.IsOpen) {
                self._xamlDiagGameMenu.IsOpen = false;
                return;
            }
            if (self._xamlDiagGameMenu != null) { self._xamlDiagGameMenu.DisposeSubtree(); }
            var menu = new ContextMenu();
            self.PrepareCleanContextMenu(menu);
            self.AppendXamlRenderDiagnosticsMenu(menu);
            self._xamlDiagGameMenu = menu;
            menu.PlacementTarget = self._btnGameXamlDiagnostics;
            menu.IsOpen = true;
        };
        toolbar.AddItem(this._btnGameXamlDiagnostics);
    }

    public void ToggleXamlRenderDiagnostic(string which) {
        if (which == "hud") {
            this._xamlDiagHudOn = !this._xamlDiagHudOn;
            if (!this._xamlDiagHudOn) {
                this._xamlDiagInlineHud = "";
                this._xamlDiagGameHud = "";
            }
        } else if (which == "safe") {
            this._xamlDiagSafeOn = !this._xamlDiagSafeOn;
        } else if (which == "bounds") {
            this._xamlDiagBoundsOn = !this._xamlDiagBoundsOn;
            if (!this._xamlDiagBoundsOn) {
                this._xamlDiagInlineBounds = "";
                this._xamlDiagGameBounds = "";
            }
        } else { return; }
        string payload = this.EncodePayloadPair("extra.hud", this._xamlDiagHudOn ? "1" : "0") +
            this.EncodePayloadPair("extra.bounds", this._xamlDiagBoundsOn ? "1" : "0") +
            this.EncodePayloadPair("extra.safe", this._xamlDiagSafeOn ? "1" : "0");
        this.DispatchCommand("xaml_set_render_diagnostics", payload);
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
        if (this.XamlInlinePreviewSurface != null) { this.XamlInlinePreviewSurface.InvalidateGizmos(); }
        if (this.GameViewport != null) { this.GameViewport.InvalidateGizmos(); }
    }

    public void HostSetXamlRenderDiagnostics(bool inlinePreview, bool local, string hud, string bounds) {
        if (inlinePreview) {
            this._xamlDiagInlineHud = hud;
            this._xamlDiagInlineBounds = bounds;
            if (this.XamlInlinePreviewSurface != null) { this.XamlInlinePreviewSurface.InvalidateGizmos(); }
        } else {
            this._xamlDiagGameLocal = local;
            this._xamlDiagGameHud = hud;
            this._xamlDiagGameBounds = bounds;
            if (this.GameViewport != null) { this.GameViewport.InvalidateGizmos(); }
        }
    }

    public void DrawXamlSafeArea(DrawingContext dc, float w, float h, float zoom) {
        if (w < 20.0f || h < 20.0f) { return; }
        // Percent-of-frame guides; these are not device-specific cutout insets.
        uint action = this.ThemeRgba("Theme.Info", 195u);
        uint title = this.ThemeRgba("Theme.Warning", 208u);
        dc.StrokeRect(w * 0.025f, h * 0.025f, w * 0.95f, h * 0.95f, action, 1.0f / zoom);
        dc.StrokeRect(w * 0.05f, h * 0.05f, w * 0.90f, h * 0.90f, title, 1.0f / zoom);
        dc.DrawText("Action 95% / Title 90%", w * 0.05f + 5.0f / zoom, h * 0.05f + 3.0f / zoom,
            154.0f / zoom, 15.0f / zoom, "", 10.0f / zoom, title, HorizontalAlignment.Left, VerticalAlignment.Center);
    }

    public void DrawXamlRuntimeDiagnostics(DrawingContext dc, bool inlinePreview) {
        var viewport = inlinePreview ? this.XamlInlinePreviewSurface : this.GameViewport;
        if (dc == null || viewport == null || (inlinePreview && !this._xamlInlinePreviewOn)) { return; }
        float w = viewport.ActualWidth;
        float h = viewport.ActualHeight;
        if (w < 20.0f || h < 20.0f) { return; }
        if (this._xamlDiagSafeOn && (inlinePreview || this._xamlDiagGameLocal)) {
            this.DrawXamlSafeArea(dc, w, h, 1.0f);
        }
        if (this._xamlDiagBoundsOn) {
            string bounds = inlinePreview ? this._xamlDiagInlineBounds : this._xamlDiagGameBounds;
            if (bounds.Length > 0) {
                string[] data = bounds.Split(",");
                uint color = this.ThemeRgba("Theme.Info", 170u);
                for (int i = 0; i + 3 < data.Length; i += 4) {
                    float x = ParseUtil.ParseFloat(data[i], 0.0f) * w;
                    float y = ParseUtil.ParseFloat(data[i + 1], 0.0f) * h;
                    float bw = ParseUtil.ParseFloat(data[i + 2], 0.0f) * w;
                    float bh = ParseUtil.ParseFloat(data[i + 3], 0.0f) * h;
                    if (bw > 0.0f && bh > 0.0f) { dc.StrokeRect(x, y, bw, bh, color, 1.0f); }
                }
            }
        }
        this.DrawXamlFocusGraph(dc, inlinePreview, w, h);
        if (!this._xamlDiagHudOn) { return; }
        string line = inlinePreview ? this._xamlDiagInlineHud : this._xamlDiagGameHud;
        if (line.Length == 0 || w < 210.0f || h < 67.0f) { return; }
        bool compactForFocus = this._xamlFocusGraphOn && h < 126.0f;
        if (compactForFocus && h < 94.0f) { return; }
        float hudW = w < 386.0f ? w - 16.0f : 370.0f;
        uint bg = this.ThemeRgba("Theme.OverlayBg", 235u);
        uint fg = this.ThemeRgba("Theme.TextPrimary", 255u);
        if (compactForFocus) {
            float y0 = h - 30.0f;
            dc.FillRoundedRect(8.0f, y0, hudW, 22.0f, 4.0f, 4.0f, bg, -1);
            dc.DrawText(line, 15.0f, y0 + 2.0f, hudW - 14.0f, 18.0f, "", 10.0f, fg,
                HorizontalAlignment.Left, VerticalAlignment.Center);
            return;
        }
        float y0 = h - 58.0f;
        dc.FillRoundedRect(8.0f, y0, hudW, 50.0f, 4.0f, 4.0f, bg, -1);
        dc.DrawText(line, 15.0f, y0 + 4.0f, hudW - 14.0f, 18.0f, "", 10.5f, fg,
            HorizontalAlignment.Left, VerticalAlignment.Center);
        dc.DrawText("GPU draw calls / layout timing: unavailable", 15.0f, y0 + 24.0f, hudW - 14.0f, 18.0f, "",
            10.0f, fg, HorizontalAlignment.Left, VerticalAlignment.Center);
    }
}
