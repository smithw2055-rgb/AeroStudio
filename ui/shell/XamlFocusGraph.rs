module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

// Drawn into the viewport's existing diagnostic gizmo callback. No focusable
// overlay element, hit target, authored change, or synthetic keyboard routing.
public partial class StudioShell {
    public bool _xamlFocusGraphOn = false;
    public string _xamlFocusInlineWorld = "";
    public string _xamlFocusGameWorld = "";
    public string _xamlFocusInlineNodes = "";
    public string _xamlFocusGameNodes = "";
    public string _xamlFocusInlineLinks = "";
    public string _xamlFocusGameLinks = "";
    public string _xamlFocusInlineCurrent = "";
    public string _xamlFocusGameCurrent = "";
    public string _xamlFocusInlineDirs = "";
    public string _xamlFocusGameDirs = "";
    public bool _xamlFocusInlineLimited;
    public bool _xamlFocusGameLimited;
    public Popup _xamlFocusDPadPopup;
    public string _xamlFocusDPadSurface = "";
    public string _xamlFocusDPadWorld = "";

    public void AppendXamlFocusGraphMenu(ContextMenu menu) {
        menu.AddItem(this.MakeStudioMenuSeparator());
        var self = this;
        var item = this.MakeStudioMenuItem("eye", this.LocText("XamlFocusGraph", "Focus Graph"),
            "", true, this._xamlFocusGraphOn, "Theme.TextMuted");
        item.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlFocusGraph(); };
        menu.AddItem(item);
        if (!this._xamlFocusGraphOn) { return; }
        bool inlinePreview = this._xamlFocusInlineWorld != null && this._xamlFocusInlineWorld.Length > 0;
        string token = inlinePreview ? this._xamlFocusInlineWorld : this._xamlFocusGameWorld;
        bool live = token != null && token.Length > 0;
        var status = this.MakeStudioMenuItem("eye", live ?
            this.LocText("XamlFocusDPad", "Simulated D-pad (native input)") :
            this.LocText("XamlFocusNeedsPlay", "Requires Interactive or Standalone Play"),
            "", false, false, "Theme.TextMuted");
        status.IsEnabled = false;
        menu.AddItem(status);
        if (!live) { return; }
        string surface = inlinePreview ? "inline" : "game";
        var padItem = this.MakeStudioMenuItem("eye", "D-pad Test Pad...", "", true, false, "Theme.AccentHover");
        padItem.Click += (object s, RoutedEventArgs e) => { self.OpenXamlFocusDPadPad(surface, token); };
        menu.AddItem(padItem);
        this.AppendXamlFocusDPadAction(menu, surface, token, "left", "←");
        this.AppendXamlFocusDPadAction(menu, surface, token, "right", "→");
        this.AppendXamlFocusDPadAction(menu, surface, token, "up", "↑");
        this.AppendXamlFocusDPadAction(menu, surface, token, "down", "↓");
    }

    public void OpenXamlFocusDPadPad(string surface, string token) {
        var self = this;
        this._xamlFocusDPadSurface = surface;
        this._xamlFocusDPadWorld = token;
        if (this._xamlFocusDPadPopup == null) {
            this._xamlFocusDPadPopup = new Popup();
            this._xamlFocusDPadPopup.StaysOpen = true;
            this._xamlFocusDPadPopup.Placement = "Bottom";
            var card = new Border();
            card.Padding = new Thickness(6.0f);
            this.StyleFloatingOverlaySurface(card, 6.0f);
            var bar = new StackPanel();
            bar.Orientation = Orientation.Horizontal;
            bar.Spacing = 4.0f;
            var lbl = new TextBlock("D-Pad");
            lbl.FontSize = 11.0f;
            lbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lbl, "Theme.TextSecondary");
            bar.AddChild(lbl);
            string[] dirs = new string[4];
            dirs[0] = "left"; dirs[1] = "up"; dirs[2] = "down"; dirs[3] = "right";
            string[] arrows = new string[4];
            arrows[0] = "←"; arrows[1] = "↑"; arrows[2] = "↓"; arrows[3] = "→";
            for (int i = 0; i < 4; i += 1) {
                string capDir = dirs[i];
                var btn = this.MakeTinyButton(arrows[i], "Send D-pad " + arrows[i], "Theme.BgInput", "Theme.TextPrimary", "");
                btn.Click += (object s, RoutedEventArgs e) => {
                    string liveWorld = self._xamlFocusDPadSurface == "inline" ? self._xamlFocusInlineWorld : self._xamlFocusGameWorld;
                    if (liveWorld == null || liveWorld.Length == 0) { liveWorld = self._xamlFocusDPadWorld; }
                    if (liveWorld == null || liveWorld.Length == 0) { return; }
                    string payload = self.EncodePayloadPair("extra.surface", self._xamlFocusDPadSurface) +
                        self.EncodePayloadPair("extra.world", liveWorld) + self.EncodePayloadPair("extra.direction", capDir);
                    self.DispatchCommand("xaml_focus_graph_gamepad", payload);
                };
                bar.AddChild(btn);
            }
            var close = this.MakeTinyButton("×", "Close D-Pad Test Pad", "Theme.BgInput", "Theme.TextMuted", "");
            close.Click += (object s, RoutedEventArgs e) => { self._xamlFocusDPadPopup.IsOpen = false; };
            bar.AddChild(close);
            card.Child = bar;
            this._xamlFocusDPadPopup.Child = card;
        }
        UIElement anchor = surface == "inline" ? this.XamlInlinePreviewSurface : this.GameViewport;
        if (anchor != null) { this._xamlFocusDPadPopup.PlacementTarget = anchor; }
        this._xamlFocusDPadPopup.IsOpen = true;
    }

    public void ToggleXamlFocusGraph() {
        this._xamlFocusGraphOn = !this._xamlFocusGraphOn;
        if (!this._xamlFocusGraphOn) {
            if (this._xamlFocusDPadPopup != null) { this._xamlFocusDPadPopup.IsOpen = false; }
            this.HostClearXamlFocusGraph("inline");
            this.HostClearXamlFocusGraph("game");
        }
        this.DispatchCommand("xaml_set_focus_graph", this.EncodePayloadPair("extra.enabled",
            this._xamlFocusGraphOn ? "1" : "0"));
    }

    public void AppendXamlFocusDPadAction(ContextMenu menu, string surface, string token, string dir, string arrow) {
        var self = this;
        var item = this.MakeStudioMenuItem("eye", "D-pad " + arrow, "", true, false, "Theme.TextMuted");
        string payload = this.EncodePayloadPair("extra.surface", surface) +
            this.EncodePayloadPair("extra.world", token) + this.EncodePayloadPair("extra.direction", dir);
        item.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("xaml_focus_graph_gamepad", payload); };
        menu.AddItem(item);
    }

    public void HostClearXamlFocusGraph(string surface) {
        this.HostSetXamlFocusGraph(surface == "inline", "", "", "", "", "", false);
    }

    public void HostSetXamlFocusGraph(bool inlinePreview, string world, string nodes, string links,
                                     string current, string dirs, bool limited) {
        if (inlinePreview) {
            this._xamlFocusInlineWorld = world;
            this._xamlFocusInlineNodes = nodes;
            this._xamlFocusInlineLinks = links;
            this._xamlFocusInlineCurrent = current;
            this._xamlFocusInlineDirs = dirs;
            this._xamlFocusInlineLimited = limited;
            if (this.XamlInlinePreviewSurface != null) { this.XamlInlinePreviewSurface.InvalidateGizmos(); }
        } else {
            this._xamlFocusGameWorld = world;
            this._xamlFocusGameNodes = nodes;
            this._xamlFocusGameLinks = links;
            this._xamlFocusGameCurrent = current;
            this._xamlFocusGameDirs = dirs;
            this._xamlFocusGameLimited = limited;
            if (this.GameViewport != null) { this.GameViewport.InvalidateGizmos(); }
        }
    }

    public string FormatXamlFocusDirection(string status, string arrow) {
        if (status == "A") { return arrow + " " + this.LocText("XamlFocusUnresolved", "authored / unresolved"); }
        if (status == "-" || status.Length == 0) { return arrow + " —"; }
        return arrow + " " + status.Substring(1) +
            (status.StartsWith("B") ? " (" + this.LocText("XamlFocusBlocked", "blocked") + ")" : "");
    }

    public void DrawXamlFocusGraph(DrawingContext dc, bool inlinePreview, float w, float h) {
        if (!this._xamlFocusGraphOn || w < 56.0f || h < 34.0f) { return; }
        string token = inlinePreview ? this._xamlFocusInlineWorld : this._xamlFocusGameWorld;
        if (token == null || token.Length == 0) { return; }
        string packedLinks = inlinePreview ? this._xamlFocusInlineLinks : this._xamlFocusGameLinks;
        string packedNodes = inlinePreview ? this._xamlFocusInlineNodes : this._xamlFocusGameNodes;
        uint ordinary = this.ThemeRgba("Theme.Info", 190u);
        uint selected = this.ThemeRgba("Theme.Warning", 255u);
        uint bg = this.ThemeRgba("Theme.OverlayBg", 225u);
        uint fg = this.ThemeRgba("Theme.TextPrimary", 255u);
        string[] links = packedLinks.Split(",");
        for (int i = 0; i + 4 < links.Length; i += 5) {
            float ax = ParseUtil.ParseFloat(links[i], 0.0f) * w;
            float ay = ParseUtil.ParseFloat(links[i + 1], 0.0f) * h;
            float bx = ParseUtil.ParseFloat(links[i + 2], 0.0f) * w;
            float by = ParseUtil.ParseFloat(links[i + 3], 0.0f) * h;
            uint color = links[i + 4] == "1" ? selected : ordinary;
            float dx = bx - ax;
            float dy = by - ay;
            float length = Math.Sqrtf(dx * dx + dy * dy);
            if (length >= 4.0f) {
                float ux = dx / length;
                float uy = dy / length;
                dc.DrawLine(ax, ay, bx, by, color, 1.5f);
                dc.DrawLine(bx, by, bx - ux * 8.0f + uy * 4.0f, by - uy * 8.0f - ux * 4.0f, color, 1.5f);
                dc.DrawLine(bx, by, bx - ux * 8.0f - uy * 4.0f, by - uy * 8.0f + ux * 4.0f, color, 1.5f);
            }
        }
        string[] nodes = packedNodes.Split(",");
        uint deadEndCol = this.ThemeRgba("Theme.Danger", 220u);
        bool hasWiredLinks = links.Length >= 5;
        for (int i = 0; i + 6 < nodes.Length; i += 7) {
            float x = ParseUtil.ParseFloat(nodes[i], 0.0f) * w;
            float y = ParseUtil.ParseFloat(nodes[i + 1], 0.0f) * h;
            float bw = ParseUtil.ParseFloat(nodes[i + 2], 0.0f) * w;
            float bh = ParseUtil.ParseFloat(nodes[i + 3], 0.0f) * h;
            bool current = nodes[i + 4] == "1";
            bool hasOutgoing = false;
            if (hasWiredLinks && bw > 0.0f && bh > 0.0f) {
                float cx = x + bw * 0.5f;
                float cy = y + bh * 0.5f;
                for (int li = 0; li + 4 < links.Length; li += 5) {
                    float ax = ParseUtil.ParseFloat(links[li], 0.0f) * w;
                    float ay = ParseUtil.ParseFloat(links[li + 1], 0.0f) * h;
                    if (Math.Absf(ax - cx) < 2.0f && Math.Absf(ay - cy) < 2.0f) { hasOutgoing = true; break; }
                }
            }
            bool deadEnd = hasWiredLinks && !hasOutgoing;
            uint color = current ? selected : (deadEnd ? deadEndCol : ordinary);
            if (bw > 0.0f && bh > 0.0f) {
                dc.StrokeRect(x, y, bw, bh, color, current ? 2.5f : (deadEnd ? 1.5f : 1.0f));
                string badge = nodes[i + 5];
                if (nodes[i + 6] != "-") { badge += "  TabIndex=" + nodes[i + 6]; }
                if (deadEnd) { badge += "  [No XY]"; }
                dc.DrawText(badge, x + 3.0f, y + 2.0f, 160.0f, 13.0f, "", 10.0f,
                    color, HorizontalAlignment.Left, VerticalAlignment.Center);
            }
        }
        string currentText = inlinePreview ? this._xamlFocusInlineCurrent : this._xamlFocusGameCurrent;
        string directionText = inlinePreview ? this._xamlFocusInlineDirs : this._xamlFocusGameDirs;
        bool limited = inlinePreview ? this._xamlFocusInlineLimited : this._xamlFocusGameLimited;
        string title = this.LocText("XamlFocusGraph", "Focus Graph") + "  |  " +
            (currentText.Length > 0 ? currentText : this.LocText("XamlFocusNoCurrent", "No current focus"));
        float panelW = w < 505.0f ? w - 12.0f : 493.0f;
        bool showDetail = h >= 125.0f && w >= 205.0f;
        float panelH = showDetail ? 65.0f : 22.0f;
        // Bottom diagnostics HUD is separate; this legend sits at the top.
        dc.FillRoundedRect(6.0f, 5.0f, panelW, panelH, 4.0f, 4.0f, bg, -1);
        dc.DrawText(title, 11.0f, 7.0f, panelW - 10.0f, 17.0f, "", 11.0f, fg,
            HorizontalAlignment.Left, VerticalAlignment.Center);
        if (showDetail) {
            string summary = this.LocText("XamlFocusLegend", "Arrows: wired XYFocus only; TabIndex: authored");
            if (limited) { summary += "  |  " + this.LocText("XamlFocusLimited", "Partial graph"); }
            dc.DrawText(summary, 11.0f, 23.0f, panelW - 10.0f, 14.0f, "", 10.0f, fg,
                HorizontalAlignment.Left, VerticalAlignment.Center);
            string[] dirs = directionText.Split("\n");
            if (dirs.Length == 4) {
                dc.DrawText(this.FormatXamlFocusDirection(dirs[0], "←") + "   " + this.FormatXamlFocusDirection(dirs[1], "→"),
                    11.0f, 37.0f, panelW - 10.0f, 14.0f, "", 10.0f, fg, HorizontalAlignment.Left, VerticalAlignment.Center);
                dc.DrawText(this.FormatXamlFocusDirection(dirs[2], "↑") + "   " + this.FormatXamlFocusDirection(dirs[3], "↓"),
                    11.0f, 51.0f, panelW - 10.0f, 14.0f, "", 10.0f, fg, HorizontalAlignment.Left, VerticalAlignment.Center);
            }
        }
    }
}
