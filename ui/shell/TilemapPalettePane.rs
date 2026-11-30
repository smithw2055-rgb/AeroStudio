module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public CustomDrawElement TilemapPaletteCanvas;
    public StackPanel TilemapLayerStrip;
    public TextBlock TilemapPaletteStatusText;
    public TextBlock TilemapStampBadgeText;
    private Button _btnTmPalOff;
    private Button _btnTmPalBrush;
    private Button _btnTmPalEraser;
    private Button _btnTmPalRect;
    private Button _btnTmPalFlood;
    private Button _btnTmPalEyedropper;
    private Button _btnTmAddLayer;
    private Button _btnTmToggleLayerVis;

    private bool _tmHasTilemap = false;
    private string _tmEntityName = "";
    private string _tmTilesetPath = "";
    private string _tmTilesetUri = "";
    private int _tmCols = 4;
    private int _tmRows = 4;
    private int _tmActiveTileId = 1;
    private int _tmStampCols = 1;
    private int _tmStampRows = 1;
    private string _tmStampCsv = "1";
    private int _tmActiveLayer = 0;
    private string _tmLayersCsv = "0:1:0:Layer 0";
    private int _tmMode = 0;
    private bool _tmEnabled = false;
    private int _tmBrushRadius = 0;

    private string[] _tmSliceNames;
    private float[] _tmSliceU0;
    private float[] _tmSliceV0;
    private float[] _tmSliceU1;
    private float[] _tmSliceV1;

    private bool _tmPaletteSelecting = false;
    private int _tmSelAnchorCol = 0;
    private int _tmSelAnchorRow = 0;
    private int _tmSelEndCol = 0;
    private int _tmSelEndRow = 0;
    public int TilemapPaletteDrawCount = 0;

    private Grid BuildTilemapPalettePane() {
        var self = this;
        this._tmSliceNames = new string[0];
        this._tmSliceU0 = new float[0];
        this._tmSliceV0 = new float[0];
        this._tmSliceU1 = new float[0];
        this._tmSliceV1 = new float[0];

        var host = new Grid();
        host.SetRowDefinitions("34,28,*");

        var tmHeader = this.MakeStandardToolBar();
        UIElement.SetGridRow(tmHeader, 0);

        this._btnTmPalOff = this.MakeCompactIconButton("close", "Disable 2D Tilemap Tool", "Theme.Accent", "Theme.TextOnAccent", "tilemap_mode_off");
        this._btnTmPalBrush = this.MakeCompactIconButton("brush", "Tilemap Brush", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_brush");
        this._btnTmPalEraser = this.MakeCompactIconButton("eraser", "Tilemap Eraser", "Theme.BgInput", "Theme.Danger", "tilemap_mode_eraser");
        this._btnTmPalRect = this.MakeCompactIconButton("rect_fill", "Tilemap Rect Fill", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_rect");
        this._btnTmPalFlood = this.MakeCompactIconButton("flood_fill", "Tilemap Flood Fill", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_flood");
        this._btnTmPalEyedropper = this.MakeCompactIconButton("eyedropper", "Tilemap Eyedropper", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_eyedropper");

        this.TilemapStampBadgeText = new TextBlock("1x1");
        this.TilemapStampBadgeText.FontSize = 11.0f;
        this.TilemapStampBadgeText.FontWeight = "Bold";
        this.BindThemeForeground(this.TilemapStampBadgeText, "Theme.AccentHover");
        this.TilemapStampBadgeText.VerticalAlignment = VerticalAlignment.Center;

        tmHeader.AddItem(this._btnTmPalOff);
        tmHeader.AddItem(this._btnTmPalBrush);
        tmHeader.AddItem(this._btnTmPalEraser);
        tmHeader.AddItem(this._btnTmPalRect);
        tmHeader.AddItem(this._btnTmPalFlood);
        tmHeader.AddItem(this._btnTmPalEyedropper);
        tmHeader.AddItem(this.MakeToolbarSeparator());
        tmHeader.AddItem(this.TilemapStampBadgeText);

        var layerRow = new StackPanel();
        layerRow.Orientation = Orientation.Horizontal;
        layerRow.Spacing = 4.0f;
        layerRow.Margin = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(layerRow, 1);

        var layerLbl = new TextBlock(this.LocText("LblTilemapLayer", "Layer"));
        layerLbl.SetResourceReference("Text", "LblTilemapLayer");
        layerLbl.FontSize = 11.0f;
        this.BindThemeForeground(layerLbl, "Theme.TextMuted");
        layerLbl.VerticalAlignment = VerticalAlignment.Center;

        this.TilemapLayerStrip = new StackPanel();
        this.TilemapLayerStrip.Orientation = Orientation.Horizontal;
        this.TilemapLayerStrip.Spacing = 3.0f;

        this._btnTmAddLayer = this.MakeTinyButton("Layer", "Add Tilemap Layer", "Theme.BgInput", "Theme.TextSecondary", "tilemap_add_layer");
        this.SetIconChipContent(this._btnTmAddLayer, "add", "Layer", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
        this._btnTmToggleLayerVis = this.MakeCompactIconButton("eye", "Toggle Active Layer Visibility", "Theme.BgInput", "Theme.TextSecondary", "tilemap_toggle_layer_visible");
        this.TilemapPaletteStatusText = new TextBlock("");
        this.TilemapPaletteStatusText.FontSize = 10.5f;
        this.BindThemeForeground(this.TilemapPaletteStatusText, "Theme.TextMuted");
        this.TilemapPaletteStatusText.VerticalAlignment = VerticalAlignment.Center;

        layerRow.AddChild(layerLbl);
        layerRow.AddChild(this.TilemapLayerStrip);
        layerRow.AddChild(this._btnTmAddLayer);
        layerRow.AddChild(this._btnTmToggleLayerVis);
        layerRow.AddChild(this.TilemapPaletteStatusText);

        var scroll = new ScrollViewer();
        UIElement.SetGridRow(scroll, 2);
        this.TilemapPaletteCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderTilemapPaletteCanvas(dc);
        });
        this.TilemapPaletteCanvas.Focusable = true;
        this.TilemapPaletteCanvas.FlowDirection = "LeftToRight";
        this.TilemapPaletteCanvas.MinWidth = 220.0f;
        this.TilemapPaletteCanvas.MinHeight = 220.0f;
        this.TilemapPaletteCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnTilemapPaletteMouseDown(e);
        };
        this.TilemapPaletteCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnTilemapPaletteMouseMove(e);
        };
        this.TilemapPaletteCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnTilemapPaletteMouseUp(e);
        };
        scroll.Content = this.TilemapPaletteCanvas;

        host.AddChild(tmHeader);
        host.AddChild(layerRow);
        host.AddChild(scroll);
        return host;
    }

    private float TilemapPaletteGridOriginX() { return 12.0f; }
    private float TilemapPaletteGridOriginY() { return 12.0f; }
    private float TilemapPaletteCellSize() {
        float w = this.TilemapPaletteCanvas != null && this.TilemapPaletteCanvas.ActualWidth > 48.0f
            ? this.TilemapPaletteCanvas.ActualWidth
            : 260.0f;
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        float avail = Math.Maxf(64.0f, w - 24.0f);
        return Math.Clampf(avail / (float)cols, 24.0f, 56.0f);
    }

    private void TilemapPalettePointToCell(float lx, float ly, ref int outCol, ref int outRow) {
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        int rows = this._tmRows > 0 ? this._tmRows : 4;
        float cell = this.TilemapPaletteCellSize();
        int c = (int)EditorMath.Floorf((lx - this.TilemapPaletteGridOriginX()) / cell);
        int r = (int)EditorMath.Floorf((ly - this.TilemapPaletteGridOriginY()) / cell);
        outCol = EditorMath.Clampi(c, 0, cols - 1);
        outRow = EditorMath.Clampi(r, 0, rows - 1);
    }

    public void OnTilemapPaletteMouseDown(MouseButtonEventArgs e) {
        if (e == null || this.TilemapPaletteCanvas == null || !this._tmHasTilemap) { return; }
        this.TilemapPaletteCanvas.Focus();
        Point pt = e.GetPosition(this.TilemapPaletteCanvas);
        int c = 0;
        int r = 0;
        this.TilemapPalettePointToCell(pt.X, pt.Y, ref c, ref r);
        this._tmPaletteSelecting = true;
        this._tmSelAnchorCol = c;
        this._tmSelAnchorRow = r;
        this._tmSelEndCol = c;
        this._tmSelEndRow = r;
        this.TilemapPaletteCanvas.CaptureMouse();
        this.TilemapPaletteCanvas.InvalidateDraw();
        e.Handled = true;
    }

    public void OnTilemapPaletteMouseMove(MouseEventArgs e) {
        if (e == null || !this._tmPaletteSelecting || this.TilemapPaletteCanvas == null) { return; }
        Point pt = e.GetPosition(this.TilemapPaletteCanvas);
        int c = 0;
        int r = 0;
        this.TilemapPalettePointToCell(pt.X, pt.Y, ref c, ref r);
        this._tmSelEndCol = c;
        this._tmSelEndRow = r;
        this.TilemapPaletteCanvas.InvalidateDraw();
    }

    public void OnTilemapPaletteMouseUp(MouseButtonEventArgs e) {
        if (!this._tmPaletteSelecting) { return; }
        this._tmPaletteSelecting = false;
        if (this.TilemapPaletteCanvas != null) {
            this.TilemapPaletteCanvas.ReleaseMouseCapture();
        }
        int c0 = EditorMath.Mini(this._tmSelAnchorCol, this._tmSelEndCol);
        int c1 = EditorMath.Maxi(this._tmSelAnchorCol, this._tmSelEndCol);
        int r0 = EditorMath.Mini(this._tmSelAnchorRow, this._tmSelEndRow);
        int r1 = EditorMath.Maxi(this._tmSelAnchorRow, this._tmSelEndRow);
        int sCols = c1 - c0 + 1;
        int sRows = r1 - r0 + 1;
        int gridCols = this._tmCols > 0 ? this._tmCols : 4;

        string csv = "";
        int firstId = 1;
        for (int r = r0; r <= r1; r += 1) {
            for (int c = c0; c <= c1; c += 1) {
                int tid = 1 + r * gridCols + c;
                if (csv.Length == 0) { firstId = tid; }
                else { csv = csv + ","; }
                csv = csv + EditorMath.IntToStr(tid);
            }
        }
        this._tmActiveTileId = firstId;
        this._tmStampCols = sCols;
        this._tmStampRows = sRows;
        this._tmStampCsv = csv;
        string enc = this.EncodePayloadPair("extra.stampCols", EditorMath.IntToStr(sCols)) +
                     this.EncodePayloadPair("extra.stampRows", EditorMath.IntToStr(sRows)) +
                     this.EncodePayloadPair("extra.tileIds", csv) +
                     this.EncodePayloadPair("extra.activeTileId", EditorMath.IntToStr(firstId));
        this.DispatchCommand("tilemap_set_stamp", enc);
        if (this.TilemapPaletteCanvas != null) {
            this.TilemapPaletteCanvas.InvalidateDraw();
        }
        if (e != null) { e.Handled = true; }
    }

    public void HostClearTilemapPaletteSlices() {
        this._tmSliceNames = new string[0];
        this._tmSliceU0 = new float[0];
        this._tmSliceV0 = new float[0];
        this._tmSliceU1 = new float[0];
        this._tmSliceV1 = new float[0];
    }

    public void HostAddTilemapPaletteSlice(string name, float u0, float v0, float u1, float v1) {
        this._tmSliceNames.Push(name == null ? "" : name);
        this._tmSliceU0.Push(u0);
        this._tmSliceV0.Push(v0);
        this._tmSliceU1.Push(u1);
        this._tmSliceV1.Push(v1);
    }

    public void HostSetTilemapPaletteState(
        bool hasTilemap, string entityName, string tilesetPath, string tilesetUri,
        int cols, int rows, int activeTileId, int stampCols, int stampRows,
        string stampCsv, int activeLayer, string layersCsv, int mode, int brushRadius) {
        this._tmHasTilemap = hasTilemap;
        this._tmEntityName = entityName == null ? "" : entityName;
        this._tmTilesetPath = tilesetPath == null ? "" : tilesetPath;
        this._tmTilesetUri = tilesetUri == null ? "" : tilesetUri;
        this._tmCols = cols > 0 ? cols : 4;
        this._tmRows = rows > 0 ? rows : 4;
        this._tmActiveTileId = activeTileId > 0 ? activeTileId : 1;
        this._tmStampCols = stampCols > 0 ? stampCols : 1;
        this._tmStampRows = stampRows > 0 ? stampRows : 1;
        this._tmStampCsv = stampCsv == null ? "1" : stampCsv;
        this._tmActiveLayer = activeLayer >= 0 ? activeLayer : 0;
        this._tmLayersCsv = layersCsv == null ? "0:1:0:Layer 0" : layersCsv;
        this._tmMode = mode;
        this._tmBrushRadius = brushRadius;

        if (this.TilemapStampBadgeText != null) {
            this.TilemapStampBadgeText.Text = EditorMath.IntToStr(this._tmStampCols) + "x" +
                EditorMath.IntToStr(this._tmStampRows) + " (#" + EditorMath.IntToStr(this._tmActiveTileId) + ")";
        }
        if (this.TilemapPaletteStatusText != null) {
            if (!hasTilemap) {
                this.TilemapPaletteStatusText.Text = this.LocText("TilemapNoEntity", "Select a Tilemap2D entity");
            } else if (this._tmTilesetPath.Length > 0) {
                this.TilemapPaletteStatusText.Text = this._tmEntityName + " [" + this._tmTilesetPath + "]";
            } else {
                this.TilemapPaletteStatusText.Text = this._tmEntityName;
            }
        }
        this.SyncTilemapPaletteToolbarBrushes();
        this.RebuildTilemapLayerButtons();
        if (this.TilemapPaletteCanvas != null) {
            this.TilemapPaletteCanvas.InvalidateDraw();
        }
    }

    private void SyncTilemapPaletteToolbarBrushes() {
        bool en = this._tmEnabled;
        if (this._btnTmPalOff != null) {
            this.BindThemeBackground(this._btnTmPalOff, !en ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalOff, "close", !en ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnTmPalBrush != null) {
            bool on = en && this._tmMode == 0;
            this.BindThemeBackground(this._btnTmPalBrush, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalBrush, "brush", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnTmPalEraser != null) {
            bool on = en && this._tmMode == 1;
            this.BindThemeBackground(this._btnTmPalEraser, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalEraser, "eraser", on ? "Theme.TextOnAccent" : "Theme.Danger", 12.0f);
        }
        if (this._btnTmPalRect != null) {
            bool on = en && this._tmMode == 2;
            this.BindThemeBackground(this._btnTmPalRect, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalRect, "rect_fill", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnTmPalFlood != null) {
            bool on = en && this._tmMode == 3;
            this.BindThemeBackground(this._btnTmPalFlood, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalFlood, "flood_fill", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnTmPalEyedropper != null) {
            bool on = en && this._tmMode == 4;
            this.BindThemeBackground(this._btnTmPalEyedropper, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalEyedropper, "eyedropper", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
    }

    private void RebuildTilemapLayerButtons() {
        if (this.TilemapLayerStrip == null) { return; }
        this.TilemapLayerStrip.ClearChildren();
        if (this._tmLayersCsv == null || this._tmLayersCsv.Length == 0) { return; }
        var self = this;
        string[] entries = this._tmLayersCsv.Split(";");
        for (int i = 0; i < entries.Length; i += 1) {
            string ent = entries[i];
            if (ent == null || ent.Length == 0) { continue; }
            string[] parts = ent.Split(":");
            if (parts.Length < 4) { continue; }
            int lIdx = i;
            bool vis = parts[1] != "0";
            string lName = parts[3];
            int capturedIdx = lIdx;
            var btn = new Button();
            btn.SetContent(vis ? lName : (lName + " (H)"));
            btn.FontSize = 10.5f;
            btn.Height = 20.0f;
            btn.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
            btn.CornerRadius = new CornerRadius(4.0f);
            btn.BorderThickness = new Thickness(1.0f);
            bool active = (lIdx == this._tmActiveLayer);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, active ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(btn, active ? "Theme.TextOnAccent" : (vis ? "Theme.TextSecondary" : "Theme.TextMuted"));
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("tilemap_set_layer", self.EncodePayloadPair("extra.layerIdx", EditorMath.IntToStr(capturedIdx)));
            };
            this.TilemapLayerStrip.AddChild(btn);
        }
    }

    public void RenderTilemapPaletteCanvas(DrawingContext dc) {
        if (dc == null) { return; }
        this.TilemapPaletteDrawCount += 1;
        float w = this.TilemapPaletteCanvas != null && this.TilemapPaletteCanvas.ActualWidth > 40.0f ? this.TilemapPaletteCanvas.ActualWidth : 280.0f;
        float h = this.TilemapPaletteCanvas != null && this.TilemapPaletteCanvas.ActualHeight > 40.0f ? this.TilemapPaletteCanvas.ActualHeight : 240.0f;

        uint bgRgba = this.ThemeRgba("Theme.BgCanvas", 255u);
        uint gridRgba = this.ThemeRgba("Theme.Border", 255u);
        uint selBorder = this.ThemeRgba("Theme.BorderStrong", 255u);
        uint selFill = this.ThemeRgba("Theme.AccentSubtle", 120u);
        uint textRgba = this.ThemeRgba("Theme.TextSecondary", 255u);

        dc.FillRect(0.0f, 0.0f, w, h, bgRgba, -1);

        if (!this._tmHasTilemap) {
            dc.DrawText(this.LocText("TilemapNoEntity", "Select a Tilemap2D entity"), 12.0f, 16.0f, w - 24.0f, 24.0f, "", 12.0f, textRgba, HorizontalAlignment.Left, VerticalAlignment.Center);
            return;
        }

        int cols = this._tmCols > 0 ? this._tmCols : 4;
        int rows = this._tmRows > 0 ? this._tmRows : 4;
        float ox = this.TilemapPaletteGridOriginX();
        float oy = this.TilemapPaletteGridOriginY();
        float cell = this.TilemapPaletteCellSize();
        float gridW = cell * (float)cols;
        float gridH = cell * (float)rows;

        if (this._tmTilesetUri.Length > 0) {
            dc.DrawImage(this._tmTilesetUri, ox, oy, gridW, gridH, 4294967295u);
        } else {
            for (int r = 0; r < rows; r += 1) {
                for (int c = 0; c < cols; c += 1) {
                    int tid = 1 + r * cols + c;
                    string tok = "Theme.BgSurface";
                    int m = tid % 5;
                    if (m == 1) { tok = "Theme.Success"; }
                    else if (m == 2) { tok = "Theme.Accent"; }
                    else if (m == 3) { tok = "Theme.Warning"; }
                    else if (m == 4) { tok = "Theme.Purple"; }
                    else { tok = "Theme.Info"; }
                    float cx = ox + (float)c * cell;
                    float cy = oy + (float)r * cell;
                    dc.FillRect(cx + 2.0f, cy + 2.0f, cell - 4.0f, cell - 4.0f, this.ThemeRgba(tok, 175u), -1);
                }
            }
        }

        for (int r = 0; r < rows; r += 1) {
            for (int c = 0; c < cols; c += 1) {
                int tid = 1 + r * cols + c;
                float cx = ox + (float)c * cell;
                float cy = oy + (float)r * cell;
                dc.StrokeRect(cx, cy, cell, cell, gridRgba, 1.0f);
                dc.DrawText(EditorMath.IntToStr(tid), cx + 3.0f, cy + 2.0f, cell - 6.0f, 14.0f, "", 10.0f, textRgba, HorizontalAlignment.Left, VerticalAlignment.Top);
            }
        }

        // .import slice overlays when present
        uint sliceRgba = this.ThemeRgba("Theme.Warning", 200u);
        for (int si = 0; si < this._tmSliceU0.Length; si += 1) {
            float sx0 = ox + this._tmSliceU0[si] * gridW;
            float sy0 = oy + this._tmSliceV0[si] * gridH;
            float sw = Math.Maxf(4.0f, (this._tmSliceU1[si] - this._tmSliceU0[si]) * gridW);
            float sh = Math.Maxf(4.0f, (this._tmSliceV1[si] - this._tmSliceV0[si]) * gridH);
            dc.StrokeRect(sx0, sy0, sw, sh, sliceRgba, 1.2f);
        }

        // Active stamp or drag selection highlight
        int sc0 = 0;
        int sr0 = 0;
        int sc1 = 0;
        int sr1 = 0;
        if (this._tmPaletteSelecting) {
            sc0 = EditorMath.Mini(this._tmSelAnchorCol, this._tmSelEndCol);
            sc1 = EditorMath.Maxi(this._tmSelAnchorCol, this._tmSelEndCol);
            sr0 = EditorMath.Mini(this._tmSelAnchorRow, this._tmSelEndRow);
            sr1 = EditorMath.Maxi(this._tmSelAnchorRow, this._tmSelEndRow);
        } else {
            int zeroIdx = EditorMath.Maxi(0, this._tmActiveTileId - 1);
            sc0 = zeroIdx % cols;
            sr0 = (zeroIdx / cols) % rows;
            sc1 = EditorMath.Mini(cols - 1, sc0 + EditorMath.Maxi(1, this._tmStampCols) - 1);
            sr1 = EditorMath.Mini(rows - 1, sr0 + EditorMath.Maxi(1, this._tmStampRows) - 1);
        }
        float hx = ox + (float)sc0 * cell;
        float hy = oy + (float)sr0 * cell;
        float hw = (float)(sc1 - sc0 + 1) * cell;
        float hh = (float)(sr1 - sr0 + 1) * cell;
        dc.FillRect(hx, hy, hw, hh, selFill, -1);
        dc.StrokeRect(hx, hy, hw, hh, selBorder, 2.5f);
    }

    public int GetTilemapPaletteStampCols() { return this._tmStampCols; }
    public int GetTilemapPaletteStampRows() { return this._tmStampRows; }
    public int GetTilemapPaletteActiveLayer() { return this._tmActiveLayer; }
}
