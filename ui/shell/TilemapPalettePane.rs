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
    private Button _btnTmAutoTile;
    private Button _btnTmBrushSz1;
    private Button _btnTmBrushSz2;
    private Button _btnTmBrushSz3;
    internal Button _btnTmAddLayer;
    internal Button _btnTmRemoveLayer;
    internal Button _btnTmToggleLayerVis;
    internal Border _tmTilesetDropBox;
    internal TextBox _tmTilesetPathBox;
    internal Button _btnTmPickTileset;
    internal TextBlock _tmTilesetLbl;
    internal TextBlock _tmBrushSzLbl;
    internal TextBlock _tmLayerLbl;
    internal bool _suppressTilemapEvents = false;

    public bool _tmHasTilemap = false;
    public bool _tmAutoTileEnabled = false;
    internal string _tmEntityName = "";
    internal string _tmTilesetPath = "";
    internal string _tmTilesetUri = "";
    internal int _tmCols = 4;
    internal int _tmRows = 4;
    internal int _tmActiveTileId = 1;
    internal int _tmStampCols = 1;
    internal int _tmStampRows = 1;
    internal string _tmStampCsv = "1";
    internal int _tmActiveLayer = 0;
    internal string _tmLayersCsv = "0:1:0:Layer 0";
    internal int _tmMode = 0;
    internal bool _tmEnabled = false;
    internal int _tmBrushRadius = 0;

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

    internal void ApplyTilemapBrushStampSize(int dim) {
        int s = EditorMath.Clampi(dim, 1, 3);
        this._tmBrushRadius = s - 1;
        this._tmStampCols = s;
        this._tmStampRows = s;
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        int rows = this._tmRows > 0 ? this._tmRows : 4;
        int baseIdx = EditorMath.Maxi(0, this._tmActiveTileId - 1);
        int c0 = baseIdx % cols;
        int r0 = (baseIdx / cols) % rows;
        string csv = "";
        for (int r = 0; r < s; r += 1) {
            for (int c = 0; c < s; c += 1) {
                int cc = EditorMath.Mini(cols - 1, c0 + c);
                int rr = EditorMath.Mini(rows - 1, r0 + r);
                int tid = 1 + rr * cols + cc;
                if (csv.Length > 0) { csv = csv + ","; }
                csv = csv + EditorMath.IntToStr(tid);
            }
        }
        this._tmStampCsv = csv;
        string enc = this.EncodePayloadPair("extra.stampCols", EditorMath.IntToStr(s)) +
                     this.EncodePayloadPair("extra.stampRows", EditorMath.IntToStr(s)) +
                     this.EncodePayloadPair("extra.tileIds", csv) +
                     this.EncodePayloadPair("extra.activeTileId", EditorMath.IntToStr(this._tmActiveTileId));
        this.DispatchCommand("tilemap_set_stamp", enc);
        this.SyncTilemapPaletteToolbarBrushes();
        if (this.TilemapPaletteCanvas != null) { this.TilemapPaletteCanvas.InvalidateDraw(); }
    }

    private Grid BuildTilemapPalettePane() {
        var self = this;
        this._tmHasTilemap = false;
        this._tmAutoTileEnabled = false;
        this._tmEnabled = false;
        this._tmEntityName = "";
        this._tmTilesetPath = "";
        this._tmTilesetUri = "";
        this._tmCols = 4;
        this._tmRows = 4;
        this._tmActiveTileId = 1;
        this._tmStampCols = 1;
        this._tmStampRows = 1;
        this._tmStampCsv = "1";
        this._tmActiveLayer = 0;
        this._tmLayersCsv = "0:1:0:Layer 0";
        this._tmMode = 0;
        this._tmBrushRadius = 0;
        this._tmSliceNames = new string[0];
        this._tmSliceU0 = new float[0];
        this._tmSliceV0 = new float[0];
        this._tmSliceU1 = new float[0];
        this._tmSliceV1 = new float[0];

        var host = new Grid();
        host.SetRowDefinitions("30,26,26,26,*");

        var tmHeader = this.MakeStandardToolBar();
        UIElement.SetGridRow(tmHeader, 0);

        this._btnTmPalOff = this.MakeCompactIconButton("cursor", this.LocText("TipTmOff", "Select / Disable Tilemap Paint"), "Theme.Accent", "Theme.TextOnAccent", "tilemap_mode_off");
        this._btnTmPalBrush = this.MakeCompactIconButton("brush", this.LocText("TipTmBrush", "Tilemap Brush Paint"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_brush");
        this._btnTmPalEraser = this.MakeCompactIconButton("eraser", this.LocText("TipTmEraser", "Tilemap Eraser"), "Theme.BgInput", "Theme.Danger", "tilemap_mode_eraser");
        this._btnTmPalRect = this.MakeCompactIconButton("rect_fill", this.LocText("TipTmRect", "Tilemap Rectangle Fill"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_rect");
        this._btnTmPalFlood = this.MakeCompactIconButton("flood_fill", this.LocText("TipTmFlood", "Tilemap Flood Fill"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_flood");
        this._btnTmPalEyedropper = this.MakeCompactIconButton("eyedropper", this.LocText("TipTmEyedropper", "Tilemap Eyedropper"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_eyedropper");

        this._btnTmAutoTile = this.MakeTinyButton(this.LocText("BtnAutoTile", "Auto-Tile"), this.LocText("TipAutoTile", "Toggle Terrain Bitmask Auto-Tiling"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmAutoTile.Height = 20.0f;
        this.MarkButtonLocalChrome(this._btnTmAutoTile);
        this._btnTmAutoTile.Click += (object s, RoutedEventArgs e) => {
            self._tmAutoTileEnabled = !self._tmAutoTileEnabled;
            self.SyncTilemapPaletteToolbarBrushes();
            self.DispatchCommand("tilemap_toggle_autotile", "");
        };

        tmHeader.AddItem(this._btnTmPalOff);
        tmHeader.AddItem(this._btnTmPalBrush);
        tmHeader.AddItem(this._btnTmPalEraser);
        tmHeader.AddItem(this._btnTmPalRect);
        tmHeader.AddItem(this._btnTmPalFlood);
        tmHeader.AddItem(this._btnTmPalEyedropper);
        tmHeader.AddItem(this.MakeToolbarSeparator());
        tmHeader.AddItem(this._btnTmAutoTile);

        // Row 1: Compact Tileset Picker / Path Row (accepts drag-drop & QuickOpen)
        this._tmTilesetDropBox = new Border();
        this._tmTilesetDropBox.Margin = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
        this._tmTilesetDropBox.Padding = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
        this._tmTilesetDropBox.CornerRadius = new CornerRadius(3.0f);
        this.BindThemeBackground(this._tmTilesetDropBox, "Theme.Transparent");
        UIElement.SetGridRow(this._tmTilesetDropBox, 1);

        var tilesetRow = new Grid();
        tilesetRow.SetColumnDefinitions("Auto,*,Auto");
        tilesetRow.ColumnSpacing = 4.0f;

        this._tmTilesetLbl = new TextBlock(this.LocText("LblTileset", "Tileset"));
        this._tmTilesetLbl.FontSize = 12.0f;
        this.BindThemeForeground(this._tmTilesetLbl, "Theme.TextMuted");
        this._tmTilesetLbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._tmTilesetLbl, 0);

        this._tmTilesetPathBox = new TextBox();
        this.StyleStudioTextBox(this._tmTilesetPathBox);
        this._tmTilesetPathBox.PlaceholderText = this.LocText("HintTilesetPath", "Assign .png tileset...");
        this._tmTilesetPathBox.Height = 20.0f;
        this._tmTilesetPathBox.FontSize = 11.0f;
        this._tmTilesetPathBox.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
        this._tmTilesetPathBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter && !self._suppressTilemapEvents) {
                self.CommitTilemapTilesetPath(self._tmTilesetPathBox.Text);
                ke.Handled = true;
            }
        };
        this._tmTilesetPathBox.LostFocus += (object s, RoutedEventArgs re) => {
            if (!self._suppressTilemapEvents && self._tmHasTilemap) {
                string nextPath = self._tmTilesetPathBox.Text == null ? "" : self._tmTilesetPathBox.Text.Trim();
                if (nextPath != self._tmTilesetPath) {
                    self.CommitTilemapTilesetPath(nextPath);
                }
            }
        };
        UIElement.SetGridColumn(this._tmTilesetPathBox, 1);

        this._btnTmPickTileset = this.MakeCompactIconButton("asset_pick", this.LocText("TipPickTileset", "Pick Tileset Texture Asset"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmPickTileset.Width = 22.0f;
        this._btnTmPickTileset.Height = 20.0f;
        this.MarkButtonLocalChrome(this._btnTmPickTileset);
        this._btnTmPickTileset.Click += (object s, RoutedEventArgs e) => {
            self.HostOpenQuickOpenForAssetSlot("tilemap:tileset");
        };
        UIElement.SetGridColumn(this._btnTmPickTileset, 2);

        tilesetRow.AddChild(this._tmTilesetLbl);
        tilesetRow.AddChild(this._tmTilesetPathBox);
        tilesetRow.AddChild(this._btnTmPickTileset);
        this._tmTilesetDropBox.Child = tilesetRow;

        // Row 2: Brush Size + Active Stamp Badge
        var brushRow = new Grid();
        brushRow.SetColumnDefinitions("Auto,*,Auto");
        brushRow.ColumnSpacing = 4.0f;
        brushRow.Margin = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(brushRow, 2);

        this._tmBrushSzLbl = new TextBlock(this.LocText("LblBrushSize", "Size"));
        this._tmBrushSzLbl.FontSize = 12.0f;
        this.BindThemeForeground(this._tmBrushSzLbl, "Theme.TextMuted");
        this._tmBrushSzLbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._tmBrushSzLbl, 0);

        var szPills = new StackPanel();
        szPills.Orientation = Orientation.Horizontal;
        szPills.Spacing = 3.0f;
        szPills.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(szPills, 1);

        this._btnTmBrushSz1 = this.MakeTinyButton("1×1", "1x1 Single-Tile Brush", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTmBrushSz1.Height = 19.0f;
        this._btnTmBrushSz1.Click += (object s, RoutedEventArgs e) => { self.ApplyTilemapBrushStampSize(1); };

        this._btnTmBrushSz2 = this.MakeTinyButton("2×2", "2x2 Brush Stamp", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmBrushSz2.Height = 19.0f;
        this._btnTmBrushSz2.Click += (object s, RoutedEventArgs e) => { self.ApplyTilemapBrushStampSize(2); };

        this._btnTmBrushSz3 = this.MakeTinyButton("3×3", "3x3 Brush Stamp", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmBrushSz3.Height = 19.0f;
        this._btnTmBrushSz3.Click += (object s, RoutedEventArgs e) => { self.ApplyTilemapBrushStampSize(3); };

        szPills.AddChild(this._btnTmBrushSz1);
        szPills.AddChild(this._btnTmBrushSz2);
        szPills.AddChild(this._btnTmBrushSz3);

        this.TilemapStampBadgeText = new TextBlock("1x1");
        this.TilemapStampBadgeText.FontSize = 10.5f;
        this.TilemapStampBadgeText.FontWeight = "Bold";
        this.BindThemeForeground(this.TilemapStampBadgeText, "Theme.AccentHover");
        this.TilemapStampBadgeText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this.TilemapStampBadgeText, 2);

        brushRow.AddChild(this._tmBrushSzLbl);
        brushRow.AddChild(szPills);
        brushRow.AddChild(this.TilemapStampBadgeText);

        var layerRow = new StackPanel();
        layerRow.Orientation = Orientation.Horizontal;
        layerRow.Spacing = 3.0f;
        layerRow.Margin = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(layerRow, 3);

        this._tmLayerLbl = new TextBlock(this.LocText("LblTilemapLayer", "Layer"));
        this._tmLayerLbl.SetResourceReference("Text", "LblTilemapLayer");
        this._tmLayerLbl.FontSize = 12.0f;
        this.BindThemeForeground(this._tmLayerLbl, "Theme.TextMuted");
        this._tmLayerLbl.VerticalAlignment = VerticalAlignment.Center;

        this.TilemapLayerStrip = new StackPanel();
        this.TilemapLayerStrip.Orientation = Orientation.Horizontal;
        this.TilemapLayerStrip.Spacing = 3.0f;

        this._btnTmAddLayer = this.MakeTinyButton("Layer", this.LocText("TipAddTilemapLayer", "Add Tilemap Layer"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_add_layer");
        this._btnTmAddLayer.Height = 20.0f;
        this.SetIconChipContent(this._btnTmAddLayer, "add", this.LocText("LblTilemapLayer", "Layer"), "Theme.AccentHover", "Theme.TextSecondary", 11.0f);

        this._btnTmRemoveLayer = this.MakeCompactIconButton("remove", this.LocText("TipRemoveTilemapLayer", "Remove Active Tilemap Layer"), "Theme.BgInput", "Theme.Danger", "");
        this._btnTmRemoveLayer.Width = 20.0f;
        this._btnTmRemoveLayer.Height = 20.0f;
        this._btnTmRemoveLayer.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tilemap_remove_layer", self.EncodePayloadPair("extra.layerIdx", EditorMath.IntToStr(self._tmActiveLayer)));
        };

        this._btnTmToggleLayerVis = this.MakeCompactIconButton("eye", this.LocText("TipToggleLayerVis", "Toggle Active Layer Visibility"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmToggleLayerVis.Width = 20.0f;
        this._btnTmToggleLayerVis.Height = 20.0f;
        this._btnTmToggleLayerVis.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tilemap_toggle_layer_visible", self.EncodePayloadPair("extra.layerIdx", EditorMath.IntToStr(self._tmActiveLayer)));
        };

        this.TilemapPaletteStatusText = new TextBlock("");
        this.TilemapPaletteStatusText.FontSize = 11.0f;
        this.TilemapPaletteStatusText.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(this.TilemapPaletteStatusText, "Theme.TextMuted");
        this.TilemapPaletteStatusText.VerticalAlignment = VerticalAlignment.Center;

        layerRow.AddChild(this._tmLayerLbl);
        layerRow.AddChild(this.TilemapLayerStrip);
        layerRow.AddChild(this._btnTmAddLayer);
        layerRow.AddChild(this._btnTmRemoveLayer);
        layerRow.AddChild(this._btnTmToggleLayerVis);
        layerRow.AddChild(this.TilemapPaletteStatusText);

        var scroll = new ScrollViewer();
        UIElement.SetGridRow(scroll, 4);
        this.TilemapPaletteCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderTilemapPaletteCanvas(dc);
        });
        this.TilemapPaletteCanvas.Focusable = true;
        this.TilemapPaletteCanvas.FlowDirection = "LeftToRight";
        this.TilemapPaletteCanvas.MinWidth = 188.0f;
        this.TilemapPaletteCanvas.MinHeight = 180.0f;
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
        host.AddChild(this._tmTilesetDropBox);
        host.AddChild(brushRow);
        host.AddChild(layerRow);
        host.AddChild(scroll);
        return host;
    }

    private float TilemapPaletteGridOriginX() { return 8.0f; }
    private float TilemapPaletteGridOriginY() { return 8.0f; }
    private float TilemapPaletteCellSize() {
        float w = this.TilemapPaletteCanvas != null && this.TilemapPaletteCanvas.ActualWidth > 48.0f
            ? this.TilemapPaletteCanvas.ActualWidth
            : 204.0f;
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        float avail = Math.Maxf(64.0f, w - 16.0f);
        return Math.Clampf(avail / (float)cols, 22.0f, 52.0f);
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
        if (!this._tmEnabled && this._tmHasTilemap) {
            this._tmEnabled = true;
            this._vpTilemapPaintActive = true;
            this.DispatchCommand("tilemap_mode_brush", "");
            this.SyncTilemapPaletteToolbarBrushes();
            this.SyncViewportContextBarAndRail();
        }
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

    internal void CommitTilemapTilesetPath(string rawPath) {
        string clean = rawPath == null ? "" : rawPath.Trim();
        this._tmTilesetPath = clean;
        string enc = this.EncodePayloadPair("assetPath", clean) +
                     this.EncodePayloadPair("textPayload", clean);
        this.DispatchCommand("tilemap_set_tileset", enc);
    }

    public void HostSetTilemapAutoTile(bool enabled) {
        this._tmAutoTileEnabled = enabled;
        this.SyncTilemapPaletteToolbarBrushes();
    }

    public bool IsTilemapAutoTileEnabled() {
        return this._tmAutoTileEnabled;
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

        if (this._tmTilesetPathBox != null) {
            this._suppressTilemapEvents = true;
            this._tmTilesetPathBox.Text = this._tmTilesetPath;
            this._tmTilesetPathBox.IsEnabled = hasTilemap;
            this._suppressTilemapEvents = false;
        }
        if (this._btnTmPickTileset != null) {
            this._btnTmPickTileset.IsEnabled = hasTilemap;
        }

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
        if (!hasTilemap) {
            this._tilemapDrawerUserClosed = false;
            this._vpTilemapPaintActive = false;
            this._tmEnabled = false;
            if (this.TilemapBrushesDrawer != null) {
                this.TilemapBrushesDrawer.Visibility = Visibility.Collapsed;
            }
        } else {
            this._vpTilemapPaintActive = this._tmEnabled;
            if (this.TilemapBrushesDrawer != null) {
                this.TilemapBrushesDrawer.Visibility = this._tilemapDrawerUserClosed ? Visibility.Collapsed : Visibility.Visible;
            }
        }
        this.SyncTilemapPaletteToolbarBrushes();
        this.SyncViewportContextBarAndRail();
        this.RebuildTilemapLayerButtons();
        if (this.TilemapPaletteCanvas != null) {
            this.TilemapPaletteCanvas.InvalidateDraw();
        }
    }

    internal void SyncTilemapPaletteToolbarBrushes() {
        bool en = this._tmEnabled;
        if (this._btnTmPalOff != null) {
            this.BindThemeBackground(this._btnTmPalOff, !en ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalOff, "cursor", !en ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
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
        if (this._btnTmAutoTile != null) {
            this.BindThemeBackground(this._btnTmAutoTile, this._tmAutoTileEnabled ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmAutoTile, this._tmAutoTileEnabled ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        int curSz = (this._tmStampCols == this._tmStampRows && this._tmStampCols >= 1 && this._tmStampCols <= 3) ? this._tmStampCols : 0;
        if (this._btnTmBrushSz1 != null) {
            this.BindThemeBackground(this._btnTmBrushSz1, curSz == 1 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmBrushSz1, curSz == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmBrushSz2 != null) {
            this.BindThemeBackground(this._btnTmBrushSz2, curSz == 2 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmBrushSz2, curSz == 2 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmBrushSz3 != null) {
            this.BindThemeBackground(this._btnTmBrushSz3, curSz == 3 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmBrushSz3, curSz == 3 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
    }

    private void RebuildTilemapLayerButtons() {
        if (this.TilemapLayerStrip == null) { return; }
        this.ClearPanelChildrenSafely(this.TilemapLayerStrip);
        if (this._tmLayersCsv == null || this._tmLayersCsv.Length == 0) { return; }
        var self = this;
        string[] entries = this._tmLayersCsv.Split(";");
        for (int i = 0; i < entries.Length; i += 1) {
            string ent = entries[i];
            if (ent == null || ent.Length == 0) { continue; }
            string[] parts = ent.Split(":");
            if (parts.Length < 4) { continue; }
            int lIdx = ParseUtil.ParseInt(parts[0], i);
            bool vis = parts[1] != "0";
            string lName = parts[3];
            int capturedIdx = lIdx;
            bool active = (lIdx == this._tmActiveLayer);

            var pill = new Border();
            pill.CornerRadius = new CornerRadius(4.0f);
            pill.BorderThickness = new Thickness(1.0f);
            pill.Padding = new Thickness(1.0f, 0.0f, 1.0f, 0.0f);
            this.BindThemeBorder(pill, active ? "Theme.BorderFocus" : "Theme.BorderSubtle");
            this.BindThemeBackground(pill, active ? "Theme.Accent" : "Theme.BgInput");

            var pillRow = new StackPanel();
            pillRow.Orientation = Orientation.Horizontal;
            pillRow.Spacing = 1.0f;
            pillRow.VerticalAlignment = VerticalAlignment.Center;

            var visBtn = new Button();
            visBtn.Width = 17.0f;
            visBtn.Height = 18.0f;
            visBtn.Padding = new Thickness(0.0f);
            visBtn.BorderThickness = new Thickness(0.0f);
            visBtn.CornerRadius = new CornerRadius(3.0f);
            visBtn.SetToolTip(this.LocText("MenuToggleLayerVis", "Toggle Layer Visibility"));
            this.BindThemeBackground(visBtn, "Theme.Transparent");
            this.BindThemeBorder(visBtn, "Theme.Transparent");
            this.MarkButtonLocalChrome(visBtn);
            string eyeIcon = vis ? "eye" : "eye_off";
            string eyeColor = active ? "Theme.TextOnAccent" : (vis ? "Theme.TextSecondary" : "Theme.Warning");
            this.SetPureIconButtonContent(visBtn, eyeIcon, eyeColor, 10.5f);
            visBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("tilemap_toggle_layer_visible", self.EncodePayloadPair("extra.layerIdx", EditorMath.IntToStr(capturedIdx)));
            };

            var btn = new Button();
            btn.SetContent(vis ? lName : (lName + " (H)"));
            btn.FontSize = 10.5f;
            btn.Height = 18.0f;
            btn.Padding = new Thickness(4.0f, 0.0f, 5.0f, 0.0f);
            btn.CornerRadius = new CornerRadius(3.0f);
            btn.BorderThickness = new Thickness(0.0f);
            this.BindThemeBorder(btn, "Theme.Transparent");
            this.BindThemeBackground(btn, "Theme.Transparent");
            this.BindThemeForeground(btn, active ? "Theme.TextOnAccent" : (vis ? "Theme.TextSecondary" : "Theme.TextMuted"));
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("tilemap_set_layer", self.EncodePayloadPair("extra.layerIdx", EditorMath.IntToStr(capturedIdx)));
            };

            var cm = new ContextMenu();
            this.PrepareCleanContextMenu(cm);
            var miVis = this.MakeStudioMenuItem(vis ? "eye_off" : "eye", this.LocText("MenuToggleLayerVis", "Toggle Layer Visibility"), "", true, vis, "Theme.AccentHover");
            miVis.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("tilemap_toggle_layer_visible", self.EncodePayloadPair("extra.layerIdx", EditorMath.IntToStr(capturedIdx)));
            };
            cm.AddItem(miVis);
            var miDel = this.MakeStudioMenuItem("trash", this.LocText("MenuDeleteLayer", "Delete Layer"), "", false, false, "Theme.Danger");
            miDel.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("tilemap_remove_layer", self.EncodePayloadPair("extra.layerIdx", EditorMath.IntToStr(capturedIdx)));
            };
            cm.AddItem(miDel);
            btn.ContextMenu = cm;
            pill.ContextMenu = cm;

            pillRow.AddChild(visBtn);
            pillRow.AddChild(btn);
            pill.Child = pillRow;
            this.TilemapLayerStrip.AddChild(pill);
        }
    }

    internal void ApplyLocalizedTilemapPaletteUi() {
        if (this._btnTmAutoTile != null) {
            this._btnTmAutoTile.SetContent(this.LocText("BtnAutoTile", "Auto-Tile"));
            this._btnTmAutoTile.SetToolTip(this.LocText("TipAutoTile", "Toggle Terrain Bitmask Auto-Tiling"));
        }
        if (this._tmTilesetLbl != null) {
            this._tmTilesetLbl.Text = this.LocText("LblTileset", "Tileset");
        }
        if (this._tmTilesetPathBox != null) {
            this._tmTilesetPathBox.PlaceholderText = this.LocText("HintTilesetPath", "Assign .png tileset...");
        }
        if (this._btnTmPickTileset != null) {
            this.SetPureIconButtonContent(this._btnTmPickTileset, "asset_pick", "Theme.TextSecondary", 12.0f);
            this._btnTmPickTileset.SetToolTip(this.LocText("TipPickTileset", "Pick Tileset Texture Asset"));
        }
        if (this._tmBrushSzLbl != null) {
            this._tmBrushSzLbl.Text = this.LocText("LblBrushSize", "Size");
        }
        if (this._btnTmAddLayer != null) {
            this.SetIconChipContent(this._btnTmAddLayer, "add", this.LocText("LblTilemapLayer", "Layer"), "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
            this._btnTmAddLayer.SetToolTip(this.LocText("TipAddTilemapLayer", "Add Tilemap Layer"));
        }
        if (this._btnTmRemoveLayer != null) {
            this._btnTmRemoveLayer.SetToolTip(this.LocText("TipRemoveTilemapLayer", "Remove Active Tilemap Layer"));
        }
        if (this._btnTmToggleLayerVis != null) {
            this._btnTmToggleLayerVis.SetToolTip(this.LocText("TipToggleLayerVis", "Toggle Active Layer Visibility"));
        }
        if (!this._tmHasTilemap && this.TilemapPaletteStatusText != null) {
            this.TilemapPaletteStatusText.Text = this.LocText("TilemapNoEntity", "Select a Tilemap2D entity");
        }
        this.RebuildTilemapLayerButtons();
        if (this.TilemapPaletteCanvas != null) {
            this.TilemapPaletteCanvas.InvalidateDraw();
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
