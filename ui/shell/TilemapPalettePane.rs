module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public CustomDrawElement TilemapPaletteCanvas;
    public TextBlock TilemapPaletteStatusText;
    public TextBlock TilemapStampBadgeText;

    // Streamlined Inspector Tilemap Brushes controls
    internal bool _tmInspectorCardMounted = false;
    internal bool _tmPaletteUpdateInProgress = false;
    internal int _tmPaletteIconMode = -2;
    internal bool _tmColLayerAtlasMode = false;
    private TextBlock _tmInspHeaderMeta;
    private Button _btnTmModeToggleSemanticAtlas;
    private Button _btnTmUnlockEntity;

    private Button _btnTmPalPick;
    private Button _btnTmPalBrush;
    private Button _btnTmPalEraser;
    private Button _btnTmPalRect;
    private Button _btnTmPalFlood;
    private Button _btnTmPalEyedropper;
    private Button _btnTmPalOff;

    private Border _tmSelCellCard;
    private TextBlock _tmSelCellLbl;
    private Button _btnTmSelCellClear;

    private StackPanel _tmSemanticPanel;
    private WrapPanel _tmLayerTestTools;
    private Button _btnTmSubgrid;
    private Button _btnTmTestPath;
    private Button _btnTmTestFootprint;
    private StackPanel _tmShapeSection;
    private StackPanel _tmNavPolyBox;
    private StackPanel _tmVisualPanel;
    private WrapPanel _tmVisualSelBar;
    private Grid _tmPaletteTabRow;

    private Button _btnTmRot90;
    private Button _btnTmFlipH;
    private Button _btnTmFlipV;
    private Button _btnTmBrushSz1;
    private Button _btnTmBrushSz2;
    private Button _btnTmBrushSz3;
    private Button _btnTmAutoTile;
    private Button _btnTmInspectTile;
    private Button _btnTmDimLayers;
    private Button _btnTmDbgOverlay;
    private Button _btnTmShowIds;
    private Button _btnTmShowCol;

    private Button _btnTmTabTiles;
    private Button _btnTmTabTerrains;
    private Button _btnTmTabDoodads;
    private Button _btnTmSourceCycle;
    internal TextBox _tmSearchBox;
    private TextBlock _tmTileIdFeedback;
    private Border _tmBrushesCard;
    private bool _tmRestorePaletteScroll = false;
    private float _tmSavedPaletteScrollX = 0.0f;
    private float _tmSavedPaletteScrollY = 0.0f;
    private int _tmPendingRevealTileId = 0;
    internal string _tmPaletteQuery = "";
    private int _tmDrawCol0 = -1;
    private int _tmDrawCol1 = -1;
    private int _tmDrawRow0 = -1;
    private int _tmDrawRow1 = -1;
    private ScrollViewer _tmSecondaryScroll;
    private WrapPanel _tmSecondaryWrap;
    private Button _btnTmZoomOut;
    private Button _btnTmZoomIn;
    private Button _btnTmZoomFit;
    internal Slider _tmZoomSlider;
    internal TextBlock _tmZoomValueText;
    internal ScrollViewer _tmPaletteScroll;

    private Button _btnTmVisApply;
    private Button _btnTmVisClear;
    private Button _btnTmVisRot;
    private Button _btnTmVisFlipH;
    private Button _btnTmVisFlipV;
    private Button _btnTmVisInspect;

    // Legacy compatibility fields (kept non-null or initialized cleanly)
    internal Border _tmTilesetDropBox;
    internal TextBox _tmTilesetPathBox;
    internal Button _btnTmPickTileset;
    internal TextBlock _tmTilesetLbl;
    internal TextBlock _tmBrushSzLbl;
    internal bool _suppressTilemapEvents = false;

    public bool _tmHasTilemap = false;
    public bool _tmAutoTileEnabled = false;
    public bool _tmShowTileIds = false;
    public bool _tmShowCollisionOverlay = false;
    public bool _tmShowFlagsOverlay = false;
    public bool _tmPanelFloating = false;
    public bool _tmEntityLocked = false;
    internal string _tmEntityName = "";
    internal string _tmTilesetPath = "";
    internal string _tmTilesetUri = "";
    public int _tmCols = 4;
    public int _tmRows = 4;
    public int _tmTexW = 0;
    public int _tmTexH = 0;
    public float _tmCellSize = 36.0f;
    internal bool _suppressTmZoomEvents = false;
    internal int _tmActiveTileId = 1;
    internal int _tmStampCols = 1;
    internal int _tmStampRows = 1;
    internal string _tmStampCsv = "1";
    internal int _tmActiveLayer = 0;
    internal string _tmLayersCsv = "0:1:0:Layer 0";
    internal int _tmMode = 11; // Default PickCell
    internal bool _tmEnabled = false;
    internal int _tmBrushRadius = 0;

    private string[] _tmSliceNames;
    private float[] _tmSliceU0;
    private float[] _tmSliceV0;
    private float[] _tmSliceU1;
    private float[] _tmSliceV1;
    private int[] _tmMetaTileIds;
    private Dictionary<int, int> _tmMetaIndex;
    private string _tmAtlasMetadataRevision = "";
    private int[] _tmMetaColKinds;
    private int[] _tmMetaFlagsMasks;
    private float[] _tmMetaBoxX;
    private float[] _tmMetaBoxY;
    private float[] _tmMetaBoxW;
    private float[] _tmMetaBoxH;

    private bool _tmPaletteSelecting = false;
    private bool _tmPalettePanning = false;
    private float _tmPanStartX = 0.0f;
    private float _tmPanStartY = 0.0f;
    private float _tmPanStartScrollH = 0.0f;
    private float _tmPanStartScrollV = 0.0f;
    internal int _tmHoverCol = -1;
    internal int _tmHoverRow = -1;
    private int _tmSelAnchorCol = 0;
    private int _tmSelAnchorRow = 0;
    private int _tmSelEndCol = 0;
    private int _tmSelEndRow = 0;
    public int TilemapPaletteDrawCount = 0;
    internal int _tmPaletteTab = 0; // 0=Tiles, 1=Terrains, 2=Doodads
    internal string _tmSourcesCsv = "";
    internal string _tmTerrainsCsv = "";
    internal string _tmDoodadsCsv = "";
    internal string _tmTagsCsv = "";
    internal int _tmActiveSourceId = 0;
    internal int _tmActiveTerrainId = 0;
    internal int _tmActiveDoodadId = 0;
    internal bool _tmPlaceFlipH = false;
    internal bool _tmPlaceFlipV = false;
    internal int _tmPlaceRot90 = 0;
    internal int _tmPlaceElev = 0;
    internal bool _tmDimLayers = false;
    internal int _tmDebugOverlayMode = 0;
    internal int _tmGridShape = 0;
    internal string _tmSearchFilter = "";
    internal string _tmTagFilter = "";

    internal int _tmNavLayerKind = 0;
    internal int _tmNavLayerMode = 0;
    internal bool _tmNavHasOverride = false;
    internal int _tmNavShape = 0;
    internal bool _tmNavInvert = false;
    internal bool _tmNavHasEditCell = false;
    internal int _tmNavEditTx = 0;
    internal int _tmNavEditTy = 0;
    internal bool _tmNavEditInvert = false;
    internal float[] _tmNavPolyX;
    internal float[] _tmNavPolyY;
    internal int _tmNavPolyDragIdx = -1;
    internal bool _tmNavPolyDragChanged = false;
    internal int _tmNavPolyHoverIdx = -1;
    internal int _tmNavPolySelIdx = 0;

    internal bool _tmSelHasCell = false;
    internal int _tmSelCellTx = 0;
    internal int _tmSelCellTy = 0;
    internal int _tmSelCellTileId = 0;
    internal int _tmSelCellRot90 = 0;
    internal bool _tmSelCellFlipH = false;
    internal bool _tmSelCellFlipV = false;
    internal int _tmSelCellElev = 0;
    internal int _tmSelCellNavShape = 0;
    internal bool _tmSelCellInvert = false;
    internal string _tmSelCellTileName = "";

    internal Border _tmNavDerivedBanner;
    internal TextBlock _tmNavDerivedTxt;
    internal Button _btnTmNavEditOv;
    internal Button _btnTmNavToManual;
    internal Button _btnTmNavWalk;
    internal Button _btnTmNavBlock;
    internal Button _btnTmNavClearOv;
    internal Button _btnTmNavShape0;
    internal Button _btnTmNavShape1;
    internal Button _btnTmNavShape2;
    internal Button _btnTmNavShape3;
    internal Button _btnTmNavShape4;
    internal Button _btnTmNavShape5;
    internal Button _btnTmNavRot;
    internal Button _btnTmNavFlipH;
    internal Button _btnTmNavFlipV;
    internal Button _btnTmNavInv;
    internal CustomDrawElement _tmNavPolyCanvas;
    internal Button _btnTmNavPolyDelPt;
    internal Button _btnTmNavPolyClear;

    internal void InitTilemapPaletteDefaults() {
        this._tmHasTilemap = false;
        this._tmAutoTileEnabled = false;
        this._tmShowTileIds = false;
        this._tmShowCollisionOverlay = false;
        this._tmShowFlagsOverlay = false;
        this._tmPanelFloating = false;
        this._tmEnabled = false;
        this._tmEntityName = "";
        this._tmTilesetPath = "";
        this._tmTilesetUri = "";
        this._tmCols = 4;
        this._tmRows = 4;
        this._tmTexW = 0;
        this._tmTexH = 0;
        this._tmCellSize = 36.0f;
        this._tmHoverCol = -1;
        this._tmHoverRow = -1;
        this._tmActiveTileId = 1;
        this._tmStampCols = 1;
        this._tmStampRows = 1;
        this._tmStampCsv = "1";
        this._tmActiveLayer = 0;
        this._tmLayersCsv = "0:1:0:Layer 0";
        this._tmMode = 11;
        this._tmBrushRadius = 0;
        this._tmSliceNames = new string[0];
        this._tmSliceU0 = new float[0];
        this._tmSliceV0 = new float[0];
        this._tmSliceU1 = new float[0];
        this._tmSliceV1 = new float[0];
        this._tmAtlasMetadataRevision = "";
        this._tmMetaIndex = new Dictionary<int, int>();
        this._tmMetaTileIds = new int[0];
        this._tmMetaColKinds = new int[0];
        this._tmMetaFlagsMasks = new int[0];
        this._tmMetaBoxX = new float[0];
        this._tmMetaBoxY = new float[0];
        this._tmMetaBoxW = new float[0];
        this._tmMetaBoxH = new float[0];
        this._tmNavLayerKind = 0;
        this._tmNavLayerMode = 0;
        this._tmNavHasOverride = false;
        this._tmNavShape = 0;
        this._tmNavInvert = false;
        this._tmNavHasEditCell = false;
        this._tmNavEditTx = 0;
        this._tmNavEditTy = 0;
        this._tmNavEditInvert = false;
        this._tmNavPolyDragIdx = -1;
        this._tmNavPolyHoverIdx = -1;
        this._tmNavPolySelIdx = 0;
        this._tmNavPolyX = new float[0];
        this._tmNavPolyY = new float[0];
        this._tmNavPolyX.Push(0.0f); this._tmNavPolyY.Push(0.0f);
        this._tmNavPolyX.Push(1.0f); this._tmNavPolyY.Push(0.0f);
        this._tmNavPolyX.Push(1.0f); this._tmNavPolyY.Push(1.0f);
        this._tmNavPolyX.Push(0.0f); this._tmNavPolyY.Push(1.0f);
    }

    // Legacy retired bottom pane host (kept collapsed for dock compatibility)
    private Grid BuildTilemapPalettePane() {
        this.InitTilemapPaletteDefaults();
        this._tmInspectorCardMounted = false;
        var self = this;
        var host = new Grid();
        host.Visibility = Visibility.Collapsed;
        this.TilemapPaletteStatusText = new TextBlock("");
        this.TilemapStampBadgeText = new TextBlock("1x1 (#1)");
        this.TilemapPaletteCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderTilemapPaletteCanvas(dc);
        });
        this.TilemapPaletteCanvas.Focusable = true;
        this.TilemapPaletteCanvas.FlowDirection = "LeftToRight";
        this.TilemapPaletteCanvas.Width = 220.0f;
        this.TilemapPaletteCanvas.Height = 200.0f;
        return host;
    }

    internal bool IsSemanticInspectorModeActive() {
        if (!this._tmHasTilemap) { return false; }
        if (this._tmNavLayerMode == 2) { return true; }
        if (this._tmNavLayerKind == 3 || this._tmNavLayerKind == 4 || this._tmNavLayerKind == 5) { return true; }
        if (this._tmNavLayerKind == 1 || this._tmNavLayerKind == 2) { return !this._tmColLayerAtlasMode; }
        return false;
    }

    internal bool IsSelectedCellEditMode() {
        return this._tmMode == 11 && this._tmSelHasCell;
    }

    internal string LayerKindDisplayName(int kind) {
        if (kind == 1) { return "Collision"; }
        if (kind == 2) { return "OneWayPlatform"; }
        if (kind == 3) { return "Navigation"; }
        if (kind == 4) { return "FogOfWar"; }
        if (kind == 5) { return "BuildGrid"; }
        return "Visual";
    }

    internal string LayerModeDisplayName(int mode) {
        if (mode == 1) { return "Derived"; }
        if (mode == 2) { return "Override"; }
        return "Manual";
    }

    internal string NavShapeDisplayName(int sh) {
        if (sh == 1) { return "Tri"; }
        if (sh == 2) { return "Half"; }
        if (sh == 3) { return "Chamfer"; }
        if (sh == 4) { return "Diamond"; }
        if (sh == 5) { return "Polygon"; }
        return "Full";
    }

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

    internal void TriggerSemanticValueAction(int val) {
        if (this.IsSelectedCellEditMode()) {
            string enc = this.EncodePayloadPair("extra.op", "set_value") +
                         this.EncodePayloadPair("extra.value", EditorMath.IntToStr(val));
            this.DispatchCommand("tilemap_edit_selected_cell", enc);
            return;
        }
        if (val <= 0) {
            this.DispatchCommand("tilemap_mode_eraser", "");
        } else {
            string enc = this.EncodePayloadPair("extra.activeTileId", EditorMath.IntToStr(val));
            this.DispatchCommand("tilemap_set_tile", enc);
            if (!this._tmEnabled || this._tmMode == 1 || this._tmMode == 4 || this._tmMode >= 11) {
                this.DispatchCommand("tilemap_mode_brush", "");
            }
        }
    }

    internal void TriggerSemanticShapeAction(int shape) {
        if (this.IsSelectedCellEditMode()) {
            string enc = this.EncodePayloadPair("extra.op", "set_shape") +
                         this.EncodePayloadPair("extra.navShape", EditorMath.IntToStr(shape));
            this.DispatchCommand("tilemap_edit_selected_cell", enc);
            return;
        }
        this.DispatchNavShape(shape);
    }

    internal void TriggerSemanticTransformAction(string op) {
        if (this.IsSelectedCellEditMode()) {
            string enc = this.EncodePayloadPair("extra.op", op);
            this.DispatchCommand("tilemap_edit_selected_cell", enc);
            return;
        }
        if (op == "rotate_90") { this.DispatchCommand("tilemap_rotate_90", ""); }
        else if (op == "flip_h") { this.DispatchCommand("tilemap_flip_h", ""); }
        else if (op == "flip_v") { this.DispatchCommand("tilemap_flip_v", ""); }
        else if (op == "toggle_invert") { this.DispatchCommand("tilemap_toggle_nav_invert", ""); }
    }

    public void HostSetTilemapBrushesCard(string customHostId) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        Border host = this.EntityInspector.GetCustomHostContainer(customHostId) as Border;
        // Inspector snapshots are refreshed while painting. Do not replace a live palette
        // with an identical one, which would reset its scroll offsets and steal keyboard focus.
        if (this._tmInspectorCardMounted && (host == null || this.IsSameElement(host.Child as UIElement, this._tmBrushesCard as UIElement))) {
            this.SyncTilemapBrushesPreviewLock();
            return;
        }
        if (this._tmPaletteScroll != null && !this._tmRestorePaletteScroll) {
            this._tmSavedPaletteScrollX = this._tmPaletteScroll.HorizontalOffset;
            this._tmSavedPaletteScrollY = this._tmPaletteScroll.VerticalOffset;
            this._tmRestorePaletteScroll = this._tmSavedPaletteScrollX > 0.0f || this._tmSavedPaletteScrollY > 0.0f;
        }
        if (this._tmNavPolyDragIdx >= 0) { this.EndNavPolyCanvasDrag(); }
        this._tmPaletteIconMode = -2;
        var self = this;

        var card = new Border();
        card.Padding = new Thickness(7.0f);
        card.CornerRadius = new CornerRadius(5.0f);
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.Border");

        var rootCol = new StackPanel();
        rootCol.Orientation = Orientation.Vertical;
        rootCol.Spacing = 7.0f;

        // 1. Header: Layer/Entity summary + Semantic/Atlas toggle (for Collision/OneWay) + Unlock
        var hdrGrid = new Grid();
        hdrGrid.SetColumnDefinitions("*,Auto,Auto");
        hdrGrid.ColumnSpacing = 4.0f;

        this._tmInspHeaderMeta = new TextBlock("Tilemap Layer");
        this._tmInspHeaderMeta.FontSize = 10.5f;
        this._tmInspHeaderMeta.FontWeight = "SemiBold";
        this._tmInspHeaderMeta.TextTrimming = TextTrimming.CharacterEllipsis;
        this._tmInspHeaderMeta.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._tmInspHeaderMeta, "Theme.TextSecondary");
        UIElement.SetGridColumn(this._tmInspHeaderMeta, 0);
        this.TilemapPaletteStatusText = this._tmInspHeaderMeta;

        this._btnTmModeToggleSemanticAtlas = this.MakeTinyButton("Atlas", "Switch between Semantic Cell Editor and Tileset Atlas", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmModeToggleSemanticAtlas.Height = 20.0f;
        this._btnTmModeToggleSemanticAtlas.Visibility = Visibility.Collapsed;
        this.MarkButtonLocalChrome(this._btnTmModeToggleSemanticAtlas);
        this._btnTmModeToggleSemanticAtlas.Click += (object s, RoutedEventArgs e) => {
            self._tmColLayerAtlasMode = !self._tmColLayerAtlasMode;
            self.SyncTilemapPaletteMainAreaVisibility();
            self.SyncTilemapPaletteToolbarBrushes();
        };
        UIElement.SetGridColumn(this._btnTmModeToggleSemanticAtlas, 1);

        this._btnTmUnlockEntity = this.MakeTinyButton("Unlock", "Unlock Tilemap layer to enable editing", "Theme.Warning", "Theme.TextOnAccent", "unlock_selected_tilemap");
        this._btnTmUnlockEntity.Height = 20.0f;
        this._btnTmUnlockEntity.Visibility = Visibility.Collapsed;
        UIElement.SetGridColumn(this._btnTmUnlockEntity, 2);

        hdrGrid.AddChild(this._tmInspHeaderMeta);
        hdrGrid.AddChild(this._btnTmModeToggleSemanticAtlas);
        hdrGrid.AddChild(this._btnTmUnlockEntity);
        rootCol.AddChild(hdrGrid);

        // 2. Derived Layer Banner (Read-only notice + quick Override / Convert actions)
        this._tmNavDerivedBanner = new Border();
        this._tmNavDerivedBanner.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this._tmNavDerivedBanner.CornerRadius = new CornerRadius(4.0f);
        this._tmNavDerivedBanner.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(this._tmNavDerivedBanner, "Theme.BgPanel");
        this.BindThemeBorder(this._tmNavDerivedBanner, "Theme.Info");
        this._tmNavDerivedBanner.Visibility = Visibility.Collapsed;

        var derivedCol = new StackPanel();
        derivedCol.Orientation = Orientation.Vertical;
        derivedCol.Spacing = 4.0f;
        this._tmNavDerivedTxt = new TextBlock("Derived Layer (Auto-generated) — Read-only");
        this._tmNavDerivedTxt.FontSize = 10.0f;
        this._tmNavDerivedTxt.FontWeight = "SemiBold";
        this._tmNavDerivedTxt.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._tmNavDerivedTxt, "Theme.Info");
        var derivedBtns = new WrapPanel();
        derivedBtns.Orientation = Orientation.Horizontal;
        derivedBtns.Spacing = 4.0f;
        this._btnTmNavToManual = this.MakeTinyButton("Convert to Manual", "Convert Derived layer into a direct Manual layer", "Theme.Warning", "Theme.TextOnAccent", "tilemap_convert_nav_manual");
        this._btnTmNavToManual.Height = 20.0f;
        derivedBtns.AddChild(this._btnTmNavToManual);
        derivedCol.AddChild(this._tmNavDerivedTxt);
        derivedCol.AddChild(derivedBtns);
        this._tmNavDerivedBanner.Child = derivedCol;
        rootCol.AddChild(this._tmNavDerivedBanner);

        // 3. Streamlined Tool Mode Bar (Pick first! + Brush / Eraser / Rect / Fill / Dropper / Off)
        var modeWrap = new WrapPanel();
        modeWrap.Orientation = Orientation.Horizontal;
        modeWrap.Spacing = 4.0f;

        this._btnTmPalPick = this.MakeTinyButton("Pick", "Pick / Select Cell in Scene (click cell to edit in Inspector)", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_pick");
        this._btnTmPalPick.Height = 22.0f;
        this.MarkButtonLocalChrome(this._btnTmPalPick);

        this._btnTmPalBrush = this.MakeCompactIconButton("brush", this.LocText("TipTmBrush", "Brush Paint"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_brush");
        this._btnTmPalBrush.Width = 24.0f; this._btnTmPalBrush.Height = 22.0f;
        this._btnTmPalEraser = this.MakeCompactIconButton("eraser", this.LocText("TipTmEraser", "Eraser"), "Theme.BgInput", "Theme.Danger", "tilemap_mode_eraser");
        this._btnTmPalEraser.Width = 24.0f; this._btnTmPalEraser.Height = 22.0f;
        this._btnTmPalRect = this.MakeCompactIconButton("rect_fill", this.LocText("TipTmRect", "Rectangle Fill"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_rect");
        this._btnTmPalRect.Width = 24.0f; this._btnTmPalRect.Height = 22.0f;
        this._btnTmPalFlood = this.MakeCompactIconButton("flood_fill", this.LocText("TipTmFlood", "Flood Fill"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_flood");
        this._btnTmPalFlood.Width = 24.0f; this._btnTmPalFlood.Height = 22.0f;
        this._btnTmPalEyedropper = this.MakeCompactIconButton("eyedropper", this.LocText("TipTmEyedropper", "Eyedropper"), "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_eyedropper");
        this._btnTmPalEyedropper.Width = 24.0f; this._btnTmPalEyedropper.Height = 22.0f;

        this._btnTmPalOff = this.MakeTinyButton("Exit", "Exit Tilemap Tool (back to Transform Gizmos)", "Theme.BgInput", "Theme.TextMuted", "tilemap_mode_off");
        this._btnTmPalOff.Height = 22.0f;
        this.MarkButtonLocalChrome(this._btnTmPalOff);

        modeWrap.AddChild(this._btnTmPalPick);
        modeWrap.AddChild(this._btnTmPalBrush);
        modeWrap.AddChild(this._btnTmPalEraser);
        modeWrap.AddChild(this._btnTmPalRect);
        modeWrap.AddChild(this._btnTmPalFlood);
        modeWrap.AddChild(this._btnTmPalEyedropper);
        modeWrap.AddChild(this._btnTmPalOff);
        rootCol.AddChild(modeWrap);

        // 4. Selected Cell Status Card
        this._tmSelCellCard = new Border();
        this._tmSelCellCard.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        this._tmSelCellCard.CornerRadius = new CornerRadius(4.0f);
        this._tmSelCellCard.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(this._tmSelCellCard, "Theme.BgPanel");
        this.BindThemeBorder(this._tmSelCellCard, "Theme.Border");

        var selHdrGrid = new Grid();
        selHdrGrid.SetColumnDefinitions("*,Auto");
        selHdrGrid.ColumnSpacing = 4.0f;

        this._tmSelCellLbl = new TextBlock("Click a cell in Scene with Pick tool to select & edit");
        this._tmSelCellLbl.FontSize = 10.5f;
        this._tmSelCellLbl.FontWeight = "SemiBold";
        this._tmSelCellLbl.TextWrapping = TextWrapping.Wrap;
        this._tmSelCellLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._tmSelCellLbl, "Theme.TextMuted");
        UIElement.SetGridColumn(this._tmSelCellLbl, 0);

        this._btnTmSelCellClear = this.MakeTinyButton("×", "Clear Selected Cell", "Theme.Transparent", "Theme.TextMuted", "tilemap_clear_selected_cell");
        this._btnTmSelCellClear.Width = 18.0f;
        this._btnTmSelCellClear.Height = 18.0f;
        this._btnTmSelCellClear.Visibility = Visibility.Collapsed;
        UIElement.SetGridColumn(this._btnTmSelCellClear, 1);

        selHdrGrid.AddChild(this._tmSelCellLbl);
        selHdrGrid.AddChild(this._btnTmSelCellClear);
        this._tmSelCellCard.Child = selHdrGrid;
        rootCol.AddChild(this._tmSelCellCard);

        // 5A. Semantic Layer Controls (Collision, Navigation, OneWayPlatform, BuildGrid, FogOfWar, Override)
        this._tmSemanticPanel = new StackPanel();
        this._tmSemanticPanel.Orientation = Orientation.Vertical;
        this._tmSemanticPanel.Spacing = 6.0f;

        var valWrap = new WrapPanel();
        valWrap.Orientation = Orientation.Horizontal;
        valWrap.Spacing = 4.0f;

        this._btnTmNavWalk = this.MakeTinyButton("1 · Walkable", "Set cell / brush to primary semantic value", "Theme.Success", "Theme.TextOnAccent", "");
        this._btnTmNavWalk.Height = 22.0f;
        this.MarkButtonLocalChrome(this._btnTmNavWalk);
        this._btnTmNavWalk.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticValueAction(1); };

        this._btnTmNavBlock = this.MakeTinyButton("2 · Blocked", "Set cell / brush to Blocked", "Theme.Danger", "Theme.TextOnAccent", "");
        this._btnTmNavBlock.Height = 22.0f;
        this.MarkButtonLocalChrome(this._btnTmNavBlock);
        this._btnTmNavBlock.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticValueAction(2); };

        this._btnTmNavClearOv = this.MakeTinyButton("0 · Clear", "Clear cell / erase", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavClearOv.Height = 22.0f;
        this.MarkButtonLocalChrome(this._btnTmNavClearOv);
        this._btnTmNavClearOv.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticValueAction(0); };

        valWrap.AddChild(this._btnTmNavWalk);
        valWrap.AddChild(this._btnTmNavBlock);
        valWrap.AddChild(this._btnTmNavClearOv);
        this._tmSemanticPanel.AddChild(valWrap);

        this._tmLayerTestTools = new WrapPanel();
        this._tmLayerTestTools.Orientation = Orientation.Horizontal;
        this._tmLayerTestTools.Spacing = 4.0f;
        this._btnTmSubgrid = this.MakeTinyButton(this.BpLoc("TmSubgridTool", "Subgrid 4x4", "4×4 子格"),
            this.BpLoc("TmSubgridToolTip", "Click a subcell to toggle it. Shift+click clears the cell override.",
                "点击子格切换通行状态；按住 Shift 点击可清除该格覆盖。"),
            "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmTestPath = this.MakeTinyButton(this.BpLoc("TmPathTool", "Test Path", "测试路径"),
            this.BpLoc("TmPathToolTip", "Click the start subcell, then the destination subcell.", "依次点击起点子格和终点子格。"),
            "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmTestFootprint = this.MakeTinyButton(this.BpLoc("TmFootprintTool", "Test 2x2", "测试 2×2"),
            this.BpLoc("TmFootprintToolTip", "Click the bottom-left cell of the footprint. Green: allowed; red: blocked.",
                "点击 2×2 范围的左下角。绿色可建，红色拒绝。"),
            "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmSubgrid.Height = 22.0f;
        this._btnTmTestPath.Height = 22.0f;
        this._btnTmTestFootprint.Height = 22.0f;
        this.MarkButtonLocalChrome(this._btnTmSubgrid);
        this.MarkButtonLocalChrome(this._btnTmTestPath);
        this.MarkButtonLocalChrome(this._btnTmTestFootprint);
        this._btnTmSubgrid.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tilemap_mode_subgrid", ""); };
        this._btnTmTestPath.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tilemap_mode_path", ""); };
        this._btnTmTestFootprint.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tilemap_mode_footprint", ""); };
        this._tmLayerTestTools.AddChild(this._btnTmSubgrid);
        this._tmLayerTestTools.AddChild(this._btnTmTestPath);
        this._tmLayerTestTools.AddChild(this._btnTmTestFootprint);
        this._tmSemanticPanel.AddChild(this._tmLayerTestTools);

        // Cell Shape + Transform + Invert Hole
        this._tmShapeSection = new StackPanel();
        this._tmShapeSection.Orientation = Orientation.Vertical;
        this._tmShapeSection.Spacing = 5.0f;

        var lblShape = new TextBlock("Cell Shape & Transform");
        lblShape.FontSize = 10.0f;
        this.BindThemeForeground(lblShape, "Theme.TextMuted");
        this._tmShapeSection.AddChild(lblShape);

        var shapeWrap = new WrapPanel();
        shapeWrap.Orientation = Orientation.Horizontal;
        shapeWrap.Spacing = 3.0f;

        this._btnTmNavShape0 = this.MakeTinyButton("■ Full", "Full square cell", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavShape0.Height = 21.0f; this.MarkButtonLocalChrome(this._btnTmNavShape0);
        this._btnTmNavShape0.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticShapeAction(0); };
        this._btnTmNavShape1 = this.MakeTinyButton("◣ Tri", "Right-triangle corner", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavShape1.Height = 21.0f; this.MarkButtonLocalChrome(this._btnTmNavShape1);
        this._btnTmNavShape1.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticShapeAction(1); };
        this._btnTmNavShape2 = this.MakeTinyButton("▄ Half", "Half-cell slab", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavShape2.Height = 21.0f; this.MarkButtonLocalChrome(this._btnTmNavShape2);
        this._btnTmNavShape2.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticShapeAction(2); };
        this._btnTmNavShape3 = this.MakeTinyButton("◰ Chamfer", "Beveled 5-gon corner", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavShape3.Height = 21.0f; this.MarkButtonLocalChrome(this._btnTmNavShape3);
        this._btnTmNavShape3.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticShapeAction(3); };
        this._btnTmNavShape4 = this.MakeTinyButton("◆ Diamond", "Rotated diamond", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavShape4.Height = 21.0f; this.MarkButtonLocalChrome(this._btnTmNavShape4);
        this._btnTmNavShape4.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticShapeAction(4); };
        this._btnTmNavShape5 = this.MakeTinyButton("⬠ Poly", "Custom cell polygon vertex editor", "Theme.BgInput", "Theme.Info", "");
        this._btnTmNavShape5.Height = 21.0f; this.MarkButtonLocalChrome(this._btnTmNavShape5);
        this._btnTmNavShape5.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticShapeAction(5); };

        shapeWrap.AddChild(this._btnTmNavShape0);
        shapeWrap.AddChild(this._btnTmNavShape1);
        shapeWrap.AddChild(this._btnTmNavShape2);
        shapeWrap.AddChild(this._btnTmNavShape3);
        shapeWrap.AddChild(this._btnTmNavShape4);
        shapeWrap.AddChild(this._btnTmNavShape5);
        this._tmShapeSection.AddChild(shapeWrap);

        var xformWrap = new WrapPanel();
        xformWrap.Orientation = Orientation.Horizontal;
        xformWrap.Spacing = 3.0f;

        this._btnTmNavRot = this.MakeTinyButton("↻ 90°", "Rotate 90° clockwise (R)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavRot.Height = 20.0f; this.MarkButtonLocalChrome(this._btnTmNavRot);
        this._btnTmNavRot.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticTransformAction("rotate_90"); };

        this._btnTmNavFlipH = this.MakeTinyButton("Flip H", "Flip horizontally (X)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavFlipH.Height = 20.0f; this.MarkButtonLocalChrome(this._btnTmNavFlipH);
        this._btnTmNavFlipH.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticTransformAction("flip_h"); };

        this._btnTmNavFlipV = this.MakeTinyButton("Flip V", "Flip vertically (Y)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavFlipV.Height = 20.0f; this.MarkButtonLocalChrome(this._btnTmNavFlipV);
        this._btnTmNavFlipV.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticTransformAction("flip_v"); };

        this._btnTmNavInv = this.MakeTinyButton("Invert Hole", "Invert shape (carve blocked hole inside walkable cell, or vice versa)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmNavInv.Height = 20.0f; this.MarkButtonLocalChrome(this._btnTmNavInv);
        this._btnTmNavInv.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticTransformAction("toggle_invert"); };

        xformWrap.AddChild(this._btnTmNavRot);
        xformWrap.AddChild(this._btnTmNavFlipH);
        xformWrap.AddChild(this._btnTmNavFlipV);
        xformWrap.AddChild(this._btnTmNavInv);
        this._tmShapeSection.AddChild(xformWrap);

        // Custom Single-Cell Polygon Canvas (spacious inside Inspector!)
        this._tmNavPolyBox = new StackPanel();
        this._tmNavPolyBox.Orientation = Orientation.Vertical;
        this._tmNavPolyBox.Spacing = 4.0f;
        this._tmNavPolyBox.Visibility = Visibility.Collapsed;

        var polyPreviewBorder = new Border();
        polyPreviewBorder.Width = 164.0f;
        polyPreviewBorder.Height = 164.0f;
        polyPreviewBorder.HorizontalAlignment = HorizontalAlignment.Center;
        polyPreviewBorder.Padding = new Thickness(1.0f);
        polyPreviewBorder.CornerRadius = new CornerRadius(4.0f);
        polyPreviewBorder.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(polyPreviewBorder, "Theme.BorderStrong");
        this.BindThemeBackground(polyPreviewBorder, "Theme.BgCanvas");

        this._tmNavPolyCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderNavPolyCanvas(dc);
        });
        this._tmNavPolyCanvas.Width = 160.0f;
        this._tmNavPolyCanvas.Height = 160.0f;
        this._tmNavPolyCanvas.FlowDirection = "LeftToRight";
        this._tmNavPolyCanvas.SetToolTip("LMB: Drag vertex or click edge to add · RMB: Delete vertex · Shift: Fine snap");
        this._tmNavPolyCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => { self.OnNavPolyCanvasMouseDown(e); };
        this._tmNavPolyCanvas.MouseMove += (object s, MouseEventArgs e) => { self.OnNavPolyCanvasMouseMove(e); };
        this._tmNavPolyCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => { self.OnNavPolyCanvasMouseUp(e); };
        this._tmNavPolyCanvas.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => { self.OnNavPolyCanvasRightUp(e); };
        this._tmNavPolyCanvas.MouseLeave += (object s, MouseEventArgs e) => {
            self._tmNavPolyHoverIdx = -1;
            if (self._tmNavPolyCanvas != null) { self._tmNavPolyCanvas.InvalidateDraw(); }
        };
        polyPreviewBorder.Child = this._tmNavPolyCanvas;
        this._tmNavPolyBox.AddChild(polyPreviewBorder);

        var polyHint = new TextBlock("LMB drag / add edge · RMB delete · Shift fine snap");
        polyHint.FontSize = 9.5f;
        polyHint.HorizontalAlignment = HorizontalAlignment.Center;
        this.BindThemeForeground(polyHint, "Theme.TextMuted");
        this._tmNavPolyBox.AddChild(polyHint);

        var polyBtns = new WrapPanel();
        polyBtns.Orientation = Orientation.Horizontal;
        polyBtns.Spacing = 3.0f;
        polyBtns.HorizontalAlignment = HorizontalAlignment.Center;

        var btnPreQuad = this.MakeTinyButton("Reset", "Reset shape to Full square", "Theme.BgInput", "Theme.TextSecondary", "");
        btnPreQuad.Height = 19.0f; btnPreQuad.Click += (object s, RoutedEventArgs e) => { self.TriggerSemanticShapeAction(0); };

        this._btnTmNavPolyDelPt = this.MakeTinyButton("- Pt", "Delete selected vertex (min 3)", "Theme.BgInput", "Theme.Danger", "");
        this._btnTmNavPolyDelPt.Height = 19.0f;
        this._btnTmNavPolyDelPt.Click += (object s, RoutedEventArgs e) => {
            if (self.RemoveNavPolyVertexAt(self._tmNavPolySelIdx)) {
                self.CommitNavCellPolygon();
                if (self._tmNavPolyCanvas != null) { self._tmNavPolyCanvas.InvalidateDraw(); }
            }
        };

        this._btnTmNavPolyClear = this.MakeTinyButton("Clear", "Remove custom polygon from selected cell", "Theme.BgInput", "Theme.TextMuted", "");
        this._btnTmNavPolyClear.Height = 19.0f;
        this._btnTmNavPolyClear.Click += (object s, RoutedEventArgs e) => {
            if (self._tmSelHasCell && self._tmSelCellNavShape == 5) {
                string enc = self.EncodePayloadPair("extra.tx", EditorMath.IntToStr(self._tmSelCellTx)) +
                             self.EncodePayloadPair("extra.ty", EditorMath.IntToStr(self._tmSelCellTy));
                self.DispatchCommand("tilemap_clear_cell_polygon", enc);
            } else {
                self.TriggerSemanticShapeAction(0);
            }
        };

        polyBtns.AddChild(btnPreQuad);
        polyBtns.AddChild(this._btnTmNavPolyDelPt);
        polyBtns.AddChild(this._btnTmNavPolyClear);
        this._tmNavPolyBox.AddChild(polyBtns);
        this._tmShapeSection.AddChild(this._tmNavPolyBox);

        this._tmSemanticPanel.AddChild(this._tmShapeSection);
        rootCol.AddChild(this._tmSemanticPanel);

        // 5B. Visual / Atlas Layer Controls (Streamlined!)
        this._tmVisualPanel = new StackPanel();
        this._tmVisualPanel.Orientation = Orientation.Vertical;
        this._tmVisualPanel.Spacing = 6.0f;

        // Selected Cell Quick Actions for Visual layers
        this._tmVisualSelBar = new WrapPanel();
        this._tmVisualSelBar.Orientation = Orientation.Horizontal;
        this._tmVisualSelBar.Spacing = 3.0f;
        this._tmVisualSelBar.Visibility = Visibility.Collapsed;

        this._btnTmVisApply = this.MakeTinyButton("Apply Tile", "Apply active palette tile to selected cell", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTmVisApply.Height = 20.0f;
        this._btnTmVisApply.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tilemap_edit_selected_cell", self.EncodePayloadPair("extra.op", "apply_brush_tile"));
        };
        this._btnTmVisClear = this.MakeTinyButton("Clear", "Clear selected cell", "Theme.BgInput", "Theme.Danger", "");
        this._btnTmVisClear.Height = 20.0f;
        this._btnTmVisClear.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tilemap_edit_selected_cell", self.EncodePayloadPair("extra.op", "clear_cell"));
        };
        this._btnTmVisRot = this.MakeTinyButton("↻90°", "Rotate selected cell 90°", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmVisRot.Height = 20.0f;
        this._btnTmVisRot.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tilemap_edit_selected_cell", self.EncodePayloadPair("extra.op", "rotate_90"));
        };
        this._btnTmVisFlipH = this.MakeTinyButton("⇆", "Flip selected cell horizontally", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmVisFlipH.Height = 20.0f;
        this._btnTmVisFlipH.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tilemap_edit_selected_cell", self.EncodePayloadPair("extra.op", "flip_h"));
        };
        this._btnTmVisFlipV = this.MakeTinyButton("⇅", "Flip selected cell vertically", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmVisFlipV.Height = 20.0f;
        this._btnTmVisFlipV.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tilemap_edit_selected_cell", self.EncodePayloadPair("extra.op", "flip_v"));
        };
        this._btnTmVisInspect = this.MakeTinyButton("Inspect", "Inspect selected cell's TileDef in .atileset", "Theme.BgInput", "Theme.AccentHover", "");
        this._btnTmVisInspect.Height = 20.0f;
        this._btnTmVisInspect.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tilemap_edit_selected_cell", self.EncodePayloadPair("extra.op", "inspect_tile"));
        };
        this._tmVisualSelBar.AddChild(this._btnTmVisApply);
        this._tmVisualSelBar.AddChild(this._btnTmVisClear);
        this._tmVisualSelBar.AddChild(this._btnTmVisRot);
        this._tmVisualSelBar.AddChild(this._btnTmVisFlipH);
        this._tmVisualSelBar.AddChild(this._btnTmVisFlipV);
        this._tmVisualSelBar.AddChild(this._btnTmVisInspect);
        this._tmVisualPanel.AddChild(this._tmVisualSelBar);

        // Visual Brush Options Row
        var visBrushWrap = new WrapPanel();
        visBrushWrap.Orientation = Orientation.Horizontal;
        visBrushWrap.Spacing = 3.0f;

        this._btnTmRot90 = this.MakeTinyButton("↻0°", "Rotate Brush Tile 90° (R)", "Theme.BgInput", "Theme.TextSecondary", "tilemap_rotate_90");
        this._btnTmRot90.Height = 20.0f;
        this._btnTmFlipH = this.MakeTinyButton("⇆", "Flip Brush Horizontal (X)", "Theme.BgInput", "Theme.TextSecondary", "tilemap_flip_h");
        this._btnTmFlipH.Height = 20.0f;
        this._btnTmFlipV = this.MakeTinyButton("⇅", "Flip Brush Vertical (Y)", "Theme.BgInput", "Theme.TextSecondary", "tilemap_flip_v");
        this._btnTmFlipV.Height = 20.0f;

        this._btnTmAutoTile = this.MakeTinyButton(this.LocText("BtnAutoTile", "Auto-Tile"), this.LocText("TipAutoTile", "Toggle Terrain Bitmask Auto-Tiling"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmAutoTile.Height = 20.0f;
        this.MarkButtonLocalChrome(this._btnTmAutoTile);
        this._btnTmAutoTile.Click += (object s, RoutedEventArgs e) => {
            self._tmAutoTileEnabled = !self._tmAutoTileEnabled;
            self.SyncTilemapPaletteToolbarBrushes();
            self.DispatchCommand("tilemap_toggle_autotile", "");
        };

        this._btnTmInspectTile = this.MakeTinyButton(this.LocText("BtnInspectTile", "Inspect Tile"), this.LocText("TipInspectTile", "Edit active tile's collision & gameplay flags"), "Theme.BgInput", "Theme.AccentHover", "");
        this._btnTmInspectTile.Height = 20.0f;
        this.MarkButtonLocalChrome(this._btnTmInspectTile);
        this._btnTmInspectTile.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.tileIds", self._tmStampCsv) +
                         self.EncodePayloadPair("extra.activeTileId", EditorMath.IntToStr(self._tmActiveTileId)) +
                         self.EncodePayloadPair("extra.stampCols", EditorMath.IntToStr(self._tmStampCols)) +
                         self.EncodePayloadPair("extra.stampRows", EditorMath.IntToStr(self._tmStampRows));
            self.DispatchCommand("tilemap_inspect_tile", enc);
        };

        visBrushWrap.AddChild(this._btnTmRot90);
        visBrushWrap.AddChild(this._btnTmFlipH);
        visBrushWrap.AddChild(this._btnTmFlipV);
        visBrushWrap.AddChild(this._btnTmAutoTile);
        visBrushWrap.AddChild(this._btnTmInspectTile);
        this._tmVisualPanel.AddChild(visBrushWrap);

        // Conditional Tabs Row (only visible when Terrains / Doodads / multiple Sources exist)
        this._tmPaletteTabRow = new Grid();
        this._tmPaletteTabRow.SetColumnDefinitions("Auto,Auto,Auto,Auto,*");
        this._tmPaletteTabRow.ColumnSpacing = 4.0f;
        this._tmPaletteTabRow.Visibility = Visibility.Collapsed;

        this._btnTmTabTiles = this.MakeTinyButton(this.LocText("BtnTmTiles", "Tiles"), "View Tiles Atlas", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTmTabTiles.Height = 19.0f;
        this._btnTmTabTiles.Click += (object s, RoutedEventArgs e) => { self.SwitchTilemapPaletteTab(0); };
        UIElement.SetGridColumn(this._btnTmTabTiles, 0);

        this._btnTmTabTerrains = this.MakeTinyButton(this.LocText("BtnTmTerrains", "Terrains"), "View Terrain Sets", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmTabTerrains.Height = 19.0f;
        this._btnTmTabTerrains.Click += (object s, RoutedEventArgs e) => { self.SwitchTilemapPaletteTab(1); };
        UIElement.SetGridColumn(this._btnTmTabTerrains, 1);

        this._btnTmTabDoodads = this.MakeTinyButton(this.LocText("BtnTmDoodads", "Doodads"), "View Prefab Doodads", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmTabDoodads.Height = 19.0f;
        this._btnTmTabDoodads.Click += (object s, RoutedEventArgs e) => { self.SwitchTilemapPaletteTab(2); };
        UIElement.SetGridColumn(this._btnTmTabDoodads, 2);

        this._btnTmSourceCycle = this.MakeTinyButton("Src:0", "Cycle TileSet Atlas Source", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmSourceCycle.Height = 19.0f;
        this._btnTmSourceCycle.Click += (object s, RoutedEventArgs e) => { self.CycleTilemapSourceFilter(); };
        UIElement.SetGridColumn(this._btnTmSourceCycle, 3);

        this._tmPaletteTabRow.AddChild(this._btnTmTabTiles);
        this._tmPaletteTabRow.AddChild(this._btnTmTabTerrains);
        this._tmPaletteTabRow.AddChild(this._btnTmTabDoodads);
        this._tmPaletteTabRow.AddChild(this._btnTmSourceCycle);
        this._tmVisualPanel.AddChild(this._tmPaletteTabRow);

        // Search + Zoom Row
        var filterZoomGrid = new Grid();
        filterZoomGrid.SetColumnDefinitions("*,Auto,Auto,Auto,Auto");
        filterZoomGrid.ColumnSpacing = 3.0f;

        this._tmSearchBox = new TextBox();
        this._tmSearchBox.Height = 20.0f;
        this._tmSearchBox.FontSize = 10.5f;
        this._tmSearchBox.Text = this._tmPaletteQuery;
        this._tmSearchBox.PlaceholderText = this.BpLoc("HintTmTileIdJump", "#ID + Enter", "#编号 + 回车");
        this._tmSearchBox.SetToolTip(this.BpLoc("TipTmTileIdJump",
            "Enter an atlas tile ID (for example #1332), then press Enter to select it.",
            "输入图集瓦片编号（如 #1332），回车即可定位并选中。"));
        this._tmSearchBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e != null && !e.Handled && e.Key == KeyCode.Enter && self._tmSearchBox != null) {
                e.Handled = true;
                self.SubmitTilemapPaletteQuery();
            }
        };
        this._tmSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            if (self._suppressTilemapEvents || self._tmSearchBox == null) { return; }
            self.SetTilemapPaletteIdFeedback("");
            self._tmPaletteQuery = self._tmSearchBox.Text == null ? "" : self._tmSearchBox.Text;
        };
        UIElement.SetGridColumn(this._tmSearchBox, 0);

        this._btnTmZoomOut = this.MakeTinyButton("-", "Zoom Out Palette", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmZoomOut.Width = 18.0f; this._btnTmZoomOut.Height = 20.0f;
        this.MarkButtonLocalChrome(this._btnTmZoomOut);
        this._btnTmZoomOut.Click += (object s, RoutedEventArgs e) => { self.SetTilemapPaletteZoom(self._tmCellSize / 1.25f, -1.0f, -1.0f); };
        UIElement.SetGridColumn(this._btnTmZoomOut, 1);

        this._btnTmZoomIn = this.MakeTinyButton("+", "Zoom In Palette", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmZoomIn.Width = 18.0f; this._btnTmZoomIn.Height = 20.0f;
        this.MarkButtonLocalChrome(this._btnTmZoomIn);
        this._btnTmZoomIn.Click += (object s, RoutedEventArgs e) => { self.SetTilemapPaletteZoom(self._tmCellSize * 1.25f, -1.0f, -1.0f); };
        UIElement.SetGridColumn(this._btnTmZoomIn, 2);

        this._btnTmZoomFit = this.MakeCompactIconButton("zoom_fit", "Fit Tileset Width", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmZoomFit.Width = 20.0f; this._btnTmZoomFit.Height = 20.0f;
        this.MarkButtonLocalChrome(this._btnTmZoomFit);
        this._btnTmZoomFit.Click += (object s, RoutedEventArgs e) => { self.FitTilemapPaletteZoom(); };
        UIElement.SetGridColumn(this._btnTmZoomFit, 3);

        this._tmZoomValueText = new TextBlock("36px");
        this._tmZoomValueText.FontSize = 10.0f;
        this.BindThemeForeground(this._tmZoomValueText, "Theme.TextMuted");
        this._tmZoomValueText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._tmZoomValueText, 4);

        filterZoomGrid.AddChild(this._tmSearchBox);
        filterZoomGrid.AddChild(this._btnTmZoomOut);
        filterZoomGrid.AddChild(this._btnTmZoomIn);
        filterZoomGrid.AddChild(this._btnTmZoomFit);
        filterZoomGrid.AddChild(this._tmZoomValueText);
        this._tmVisualPanel.AddChild(filterZoomGrid);
        this._tmTileIdFeedback = new TextBlock();
        this._tmTileIdFeedback.FontSize = 10.5f;
        this._tmTileIdFeedback.Visibility = Visibility.Collapsed;
        this.BindThemeForeground(this._tmTileIdFeedback, "Theme.Warning");
        this._tmVisualPanel.AddChild(this._tmTileIdFeedback);

        // Tileset Atlas ScrollViewer inside Inspector
        var paletteHostBorder = new Border();
        paletteHostBorder.Height = 220.0f;
        paletteHostBorder.CornerRadius = new CornerRadius(4.0f);
        paletteHostBorder.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(paletteHostBorder, "Theme.Border");
        this.BindThemeBackground(paletteHostBorder, "Theme.BgCanvas");

        var paletteHostGrid = new Grid();
        this._tmPaletteScroll = new ScrollViewer();
        this._tmPaletteScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._tmPaletteScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._tmPaletteScroll.SizeChanged += (object s, SizeChangedEventArgs e) => {
            self.ApplyPendingTilemapPaletteScroll();
            self.InvalidateTilemapPaletteVisibleRange();
        };
        this._tmPaletteScroll.ScrollChanged += (object s, ScrollEventArgs e) => {
            self.InvalidateTilemapPaletteVisibleRange();
        };

        this.TilemapPaletteCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderTilemapPaletteCanvas(dc);
        });
        this.TilemapPaletteCanvas.Focusable = true;
        this.TilemapPaletteCanvas.FlowDirection = "LeftToRight";
        this.TilemapPaletteCanvas.Width = 220.0f;
        this.TilemapPaletteCanvas.Height = 200.0f;
        this.TilemapPaletteCanvas.MinWidth = 188.0f;
        this.TilemapPaletteCanvas.MinHeight = 140.0f;
        this.TilemapPaletteCanvas.SizeChanged += (object s, SizeChangedEventArgs e) => {
            self.ApplyPendingTilemapPaletteScroll();
        };
        this.TilemapPaletteCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => { self.OnTilemapPaletteMouseDown(e); };
        this.TilemapPaletteCanvas.MouseMiddleButtonDown += (object s, MouseButtonEventArgs e) => { self.OnTilemapPalettePanStart(e); };
        this.TilemapPaletteCanvas.MouseMove += (object s, MouseEventArgs e) => { self.OnTilemapPaletteMouseMove(e); };
        this.TilemapPaletteCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => { self.OnTilemapPaletteMouseUp(e); };
        this.TilemapPaletteCanvas.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => { self.OnTilemapPalettePanEnd(e); };
        this.TilemapPaletteCanvas.MouseLeave += (object s, MouseEventArgs e) => {
            self._tmHoverCol = -1;
            self._tmHoverRow = -1;
            if (self.TilemapPaletteCanvas != null) { self.TilemapPaletteCanvas.InvalidateDraw(); }
        };
        this.TilemapPaletteCanvas.MouseWheel += (object s, MouseWheelEventArgs e) => { self.OnTilemapPaletteMouseWheel(e); };
        this._tmPaletteScroll.Content = this.TilemapPaletteCanvas;

        this._tmSecondaryWrap = new WrapPanel();
        this._tmSecondaryWrap.Orientation = Orientation.Horizontal;
        this._tmSecondaryWrap.Spacing = 5.0f;
        this._tmSecondaryWrap.Margin = new Thickness(6.0f);
        this._tmSecondaryScroll = new ScrollViewer();
        this._tmSecondaryScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._tmSecondaryScroll.Visibility = Visibility.Collapsed;
        this._tmSecondaryScroll.Content = this._tmSecondaryWrap;

        paletteHostGrid.AddChild(this._tmPaletteScroll);
        paletteHostGrid.AddChild(this._tmSecondaryScroll);
        paletteHostBorder.Child = paletteHostGrid;
        this._tmVisualPanel.AddChild(paletteHostBorder);

        // Compact Palette View Overlays Row
        var visOverlayWrap = new WrapPanel();
        visOverlayWrap.Orientation = Orientation.Horizontal;
        visOverlayWrap.Spacing = 3.0f;

        this._btnTmShowCol = this.MakeTinyButton("Col", "Show / Hide Tile Collision Overlay", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmShowCol.Height = 19.0f;
        this.MarkButtonLocalChrome(this._btnTmShowCol);
        this._btnTmShowCol.Click += (object s, RoutedEventArgs e) => {
            self._tmShowCollisionOverlay = !self._tmShowCollisionOverlay;
            self.SyncTilemapPaletteToolbarBrushes();
            if (self.TilemapPaletteCanvas != null) { self.TilemapPaletteCanvas.InvalidateDraw(); }
        };

        this._btnTmShowIds = this.MakeTinyButton("IDs", "Show / Hide Tile IDs", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmShowIds.Height = 19.0f;
        this.MarkButtonLocalChrome(this._btnTmShowIds);
        this._btnTmShowIds.Click += (object s, RoutedEventArgs e) => {
            self._tmShowTileIds = !self._tmShowTileIds;
            self.SyncTilemapPaletteToolbarBrushes();
            if (self.TilemapPaletteCanvas != null) { self.TilemapPaletteCanvas.InvalidateDraw(); }
        };

        this._btnTmDimLayers = this.MakeTinyButton("Dim", "Dim Inactive Tilemap Layers", "Theme.BgInput", "Theme.TextSecondary", "tilemap_toggle_dim_layers");
        this._btnTmDimLayers.Height = 19.0f;
        this.MarkButtonLocalChrome(this._btnTmDimLayers);

        this.TilemapStampBadgeText = new TextBlock("1x1 (#1)");
        this.TilemapStampBadgeText.FontSize = 10.5f;
        this.TilemapStampBadgeText.FontWeight = "Bold";
        this.BindThemeForeground(this.TilemapStampBadgeText, "Theme.AccentHover");
        this.TilemapStampBadgeText.VerticalAlignment = VerticalAlignment.Center;
        this.TilemapStampBadgeText.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);

        visOverlayWrap.AddChild(this._btnTmShowCol);
        visOverlayWrap.AddChild(this._btnTmShowIds);
        visOverlayWrap.AddChild(this._btnTmDimLayers);
        visOverlayWrap.AddChild(this.TilemapStampBadgeText);
        this._tmVisualPanel.AddChild(visOverlayWrap);

        rootCol.AddChild(this._tmVisualPanel);

        // 6. Shared Brush Size + Debug Heatmap Footer (compact!)
        var footerWrap = new WrapPanel();
        footerWrap.Orientation = Orientation.Horizontal;
        footerWrap.Spacing = 3.0f;

        var szLbl = new TextBlock("Size:");
        szLbl.FontSize = 10.0f;
        szLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(szLbl, "Theme.TextMuted");

        this._btnTmBrushSz1 = this.MakeTinyButton("1×1", "1x1 Brush", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTmBrushSz1.Height = 19.0f;
        this._btnTmBrushSz1.Click += (object s, RoutedEventArgs e) => { self.ApplyTilemapBrushStampSize(1); };
        this._btnTmBrushSz2 = this.MakeTinyButton("2×2", "2x2 Brush", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmBrushSz2.Height = 19.0f;
        this._btnTmBrushSz2.Click += (object s, RoutedEventArgs e) => { self.ApplyTilemapBrushStampSize(2); };
        this._btnTmBrushSz3 = this.MakeTinyButton("3×3", "3x3 Brush", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmBrushSz3.Height = 19.0f;
        this._btnTmBrushSz3.Click += (object s, RoutedEventArgs e) => { self.ApplyTilemapBrushStampSize(3); };

        this._btnTmDbgOverlay = this.MakeTinyButton("View:Terrain", "Cycle editor preview (Terrain / Walkable / Buildable / Elevation / Chunks / Collision / Navigation / Build Grid / Fog)", "Theme.BgInput", "Theme.TextSecondary", "tilemap_cycle_debug_overlay");
        this._btnTmDbgOverlay.Height = 19.0f;
        this.MarkButtonLocalChrome(this._btnTmDbgOverlay);

        footerWrap.AddChild(szLbl);
        footerWrap.AddChild(this._btnTmBrushSz1);
        footerWrap.AddChild(this._btnTmBrushSz2);
        footerWrap.AddChild(this._btnTmBrushSz3);
        footerWrap.AddChild(this._btnTmDbgOverlay);
        rootCol.AddChild(footerWrap);

        card.Child = rootCol;
        this._tmInspectorCardMounted = true;
        this._tmBrushesCard = card;
        this.ReplaceInspectorCustomHostChild(customHostId, card);
        this.SyncTilemapBrushesPreviewLock();
        this.EntityInspector.SetCardExpanded("Tilemap Brushes", true);
        card.RefreshDynamicResourcesRecursive();
        this.SyncTilemapBrushesInspectorUi();
    }

    internal void SyncTilemapBrushesPreviewLock() {
        if (this.EntityInspector == null || !this._tmInspectorCardMounted) { return; }
        UIElement host = this.EntityInspector.GetCustomHostContainer("tilemap_brushes_card");
        // Keep the card and selection visible, but give the runtime exclusive editing during preview.
        if (host != null) { host.IsEnabled = !this._tilemapPreviewLocked; }
    }

    internal void SyncTilemapPaletteMainAreaVisibility() {
        if (!this._tmInspectorCardMounted) { return; }
        bool showNavBanner = this._tmHasTilemap && this._tmNavLayerMode == 1;
        if (this._tmNavDerivedBanner != null) {
            this._tmNavDerivedBanner.Visibility = showNavBanner ? Visibility.Visible : Visibility.Collapsed;
        }
        bool semanticActive = this.IsSemanticInspectorModeActive();
        if (this._tmSemanticPanel != null) {
            this._tmSemanticPanel.Visibility = semanticActive ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._tmVisualPanel != null) {
            this._tmVisualPanel.Visibility = (!semanticActive && this._tmHasTilemap) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnTmPalEyedropper != null) {
            this._btnTmPalEyedropper.Visibility = semanticActive ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._tmShapeSection != null) {
            this._tmShapeSection.Visibility = (semanticActive && this._tmNavLayerKind != 4) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._tmNavPolyBox != null) {
            bool showPoly = semanticActive && this._tmNavLayerKind != 4;
            this._tmNavPolyBox.Visibility = showPoly ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._tmVisualSelBar != null) {
            this._tmVisualSelBar.Visibility = (!semanticActive && this._tmSelHasCell) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnTmModeToggleSemanticAtlas != null) {
            bool allowToggle = this._tmHasTilemap && (this._tmNavLayerKind == 1 || this._tmNavLayerKind == 2);
            this._btnTmModeToggleSemanticAtlas.Visibility = allowToggle ? Visibility.Visible : Visibility.Collapsed;
            this._btnTmModeToggleSemanticAtlas.SetContent(this._tmColLayerAtlasMode ? "Semantic" : "Atlas");
        }
        if (this._tmPaletteTabRow != null) {
            bool hasTabs = (this._tmTerrainsCsv != null && this._tmTerrainsCsv.Length > 0) ||
                           (this._tmDoodadsCsv != null && this._tmDoodadsCsv.Length > 0);
            this._tmPaletteTabRow.Visibility = hasTabs ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._tmPaletteScroll != null) {
            this._tmPaletteScroll.Visibility = (!semanticActive && this._tmPaletteTab == 0) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._tmSecondaryScroll != null) {
            this._tmSecondaryScroll.Visibility = (!semanticActive && this._tmPaletteTab != 0) ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    private void SyncTilemapLayerTestButton(Button button, int mode) {
        bool active = this._tmEnabled && this._tmMode == mode;
        this.BindThemeBackground(button, active ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(button, active ? "Theme.TextOnAccent" : "Theme.TextSecondary");
    }

    internal void SyncTilemapBrushesInspectorUi() {
        if (this._tmPaletteUpdateInProgress || !this._tmInspectorCardMounted) { return; }
        this.SyncTilemapPaletteMainAreaVisibility();

        if (this._tmInspHeaderMeta != null) {
            if (!this._tmHasTilemap) {
                this._tmInspHeaderMeta.Text = "Select a Tilemap layer";
            } else {
                string kLbl = this.LayerKindDisplayName(this._tmNavLayerKind);
                string mLbl = this.LayerModeDisplayName(this._tmNavLayerMode);
                string lck = this._tmEntityLocked ? " [LOCKED]" : "";
                this._tmInspHeaderMeta.Text = this._tmEntityName + " · " + kLbl + " (" + mLbl + ")" + lck;
            }
        }
        if (this._btnTmUnlockEntity != null) {
            this._btnTmUnlockEntity.Visibility = (this._tmHasTilemap && this._tmEntityLocked) ? Visibility.Visible : Visibility.Collapsed;
        }

        if (this._tmLayerTestTools != null) {
            bool probeSupported = this._tmHasTilemap && this._tmGridShape == 0 && this._tmNavLayerMode != 1;
            bool navigation = probeSupported && this._tmNavLayerKind == 3;
            bool buildGrid = probeSupported && this._tmNavLayerKind == 5;
            this._tmLayerTestTools.Visibility = navigation || buildGrid ? Visibility.Visible : Visibility.Collapsed;
            this._btnTmSubgrid.Visibility = navigation ? Visibility.Visible : Visibility.Collapsed;
            this._btnTmTestPath.Visibility = navigation ? Visibility.Visible : Visibility.Collapsed;
            this._btnTmTestFootprint.Visibility = buildGrid ? Visibility.Visible : Visibility.Collapsed;
            this.SyncTilemapLayerTestButton(this._btnTmSubgrid, 12);
            this.SyncTilemapLayerTestButton(this._btnTmTestPath, 13);
            this.SyncTilemapLayerTestButton(this._btnTmTestFootprint, 14);
        }

        // Adapt semantic action button labels to active LayerKind
        if (this._btnTmNavWalk != null && this._btnTmNavBlock != null && this._btnTmNavClearOv != null) {
            if (this._tmNavLayerKind == 1) {
                this._btnTmNavWalk.SetContent("1 · Solid");
                this._btnTmNavBlock.Visibility = (this._tmNavLayerMode == 2) ? Visibility.Visible : Visibility.Collapsed;
                this._btnTmNavBlock.SetContent("2 · Empty");
                this._btnTmNavClearOv.SetContent("0 · Clear");
            } else if (this._tmNavLayerKind == 2) {
                this._btnTmNavWalk.SetContent("1 · Platform");
                this._btnTmNavBlock.Visibility = (this._tmNavLayerMode == 2) ? Visibility.Visible : Visibility.Collapsed;
                this._btnTmNavBlock.SetContent("2 · Empty");
                this._btnTmNavClearOv.SetContent("0 · Clear");
            } else if (this._tmNavLayerKind == 4) {
                this._btnTmNavWalk.SetContent("1 · Fog");
                this._btnTmNavBlock.Visibility = Visibility.Collapsed;
                this._btnTmNavClearOv.SetContent("0 · Clear");
            } else if (this._tmNavLayerKind == 5) {
                this._btnTmNavWalk.SetContent("1 · Buildable");
                this._btnTmNavBlock.Visibility = Visibility.Visible;
                this._btnTmNavBlock.SetContent("2 · Blocked");
                this._btnTmNavClearOv.SetContent("0 · Clear");
            } else {
                this._btnTmNavWalk.SetContent("1 · Walkable");
                this._btnTmNavBlock.Visibility = Visibility.Visible;
                this._btnTmNavBlock.SetContent("2 · Blocked");
                this._btnTmNavClearOv.SetContent("0 · Clear");
            }
        }

        if (this._tmSelCellLbl != null && this._btnTmSelCellClear != null) {
            if (this._tmSelHasCell) {
                this._btnTmSelCellClear.Visibility = Visibility.Visible;
                string cTxt = "Cell (" + EditorMath.IntToStr(this._tmSelCellTx) + ", " + EditorMath.IntToStr(this._tmSelCellTy) + ")";
                if (this.IsSemanticInspectorModeActive()) {
                    string valStr = "Empty";
                    if (this._tmSelCellTileId == 1) {
                        if (this._tmNavLayerKind == 1) { valStr = "Solid"; }
                        else if (this._tmNavLayerKind == 2) { valStr = "Platform"; }
                        else if (this._tmNavLayerKind == 4) { valStr = "Fog"; }
                        else if (this._tmNavLayerKind == 5) { valStr = "Buildable"; }
                        else { valStr = "Walkable"; }
                    } else if (this._tmSelCellTileId == 2) {
                        valStr = "Blocked";
                    }
                    string shStr = this.NavShapeDisplayName(this._tmSelCellNavShape);
                    string invStr = this._tmSelCellInvert ? " · Hole" : "";
                    this._tmSelCellLbl.Text = cTxt + " · " + valStr + " · " + shStr + invStr;
                    this.BindThemeForeground(this._tmSelCellLbl, "Theme.TextPrimary");
                } else {
                    if (this._tmSelCellTileId > 0) {
                        string nm = (this._tmSelCellTileName != null && this._tmSelCellTileName.Length > 0)
                            ? (" (" + this._tmSelCellTileName + ")")
                            : "";
                        this._tmSelCellLbl.Text = cTxt + " · Tile #" + EditorMath.IntToStr(this._tmSelCellTileId) + nm;
                    } else {
                        this._tmSelCellLbl.Text = cTxt + " · Empty";
                    }
                    this.BindThemeForeground(this._tmSelCellLbl, "Theme.TextPrimary");
                }
            } else {
                this._btnTmSelCellClear.Visibility = Visibility.Collapsed;
                this._tmSelCellLbl.Text = this._tmEnabled && this._tmMode == 11
                    ? "Click any cell in Scene to select & edit"
                    : "Switch to Pick or click rail brush to select a cell";
                this.BindThemeForeground(this._tmSelCellLbl, "Theme.TextMuted");
            }
        }

        if (this._btnTmVisApply != null) {
            this._btnTmVisApply.SetContent("Apply #" + EditorMath.IntToStr(this._tmActiveTileId));
        }
        if (this._btnTmVisInspect != null) {
            this._btnTmVisInspect.IsEnabled = this._tmSelHasCell && this._tmSelCellTileId > 0;
        }
        if (this._btnTmNavPolyClear != null) {
            this._btnTmNavPolyClear.IsEnabled = this._tmHasTilemap && (this._tmSelHasCell || this._tmNavShape != 0);
        }

        this.SyncTilemapPaletteToolbarBrushes();
        this.SyncTilemapPaletteCanvasSize();
        this.ApplyPendingTilemapPaletteScroll();
        if (this.TilemapPaletteCanvas != null) { this.TilemapPaletteCanvas.InvalidateDraw(); }
        if (this._tmNavPolyCanvas != null) { this._tmNavPolyCanvas.InvalidateDraw(); }
    }

    internal void SwitchTilemapPaletteTab(int tabIdx) {
        this._tmPaletteTab = tabIdx;
        this.SyncTilemapPaletteMainAreaVisibility();
        this.RebuildTilemapSecondaryTabContent();
        this.SyncTilemapPaletteToolbarBrushes();
    }

    internal void CycleTilemapSourceFilter() {
        if (this._tmSourcesCsv == null || this._tmSourcesCsv.Length == 0) { return; }
        string[] entries = this._tmSourcesCsv.Split(";");
        if (entries.Length <= 1) { return; }
        int curIdx = 0;
        for (int i = 0; i < entries.Length; i += 1) {
            string[] parts = entries[i].Split(":");
            if (parts.Length > 0 && ParseUtil.ParseInt(parts[0], 0) == this._tmActiveSourceId) {
                curIdx = i;
                break;
            }
        }
        int nextIdx = (curIdx + 1) % entries.Length;
        string[] np = entries[nextIdx].Split(":");
        if (np.Length > 0) {
            int nextSrc = ParseUtil.ParseInt(np[0], 0);
            this.DispatchCommand("tilemap_set_source", this.EncodePayloadPair("extra.sourceId", EditorMath.IntToStr(nextSrc)));
        }
    }

    internal void RebuildTilemapSecondaryTabContent() {
        if (this._tmSecondaryWrap == null) { return; }
        this.ClearPanelChildrenSafely(this._tmSecondaryWrap);
        var self = this;
        if (this._tmPaletteTab == 1) {
            if (this._tmTerrainsCsv == null || this._tmTerrainsCsv.Length == 0) {
                var emptyLbl = new TextBlock("No TerrainSets in active .atileset");
                emptyLbl.FontSize = 11.0f;
                this.BindThemeForeground(emptyLbl, "Theme.TextMuted");
                this._tmSecondaryWrap.AddChild(emptyLbl);
                return;
            }
            string[] items = this._tmTerrainsCsv.Split(";");
            for (int i = 0; i < items.Length; i += 1) {
                string[] parts = items[i].Split(":");
                if (parts.Length < 2) { continue; }
                int tid = ParseUtil.ParseInt(parts[0], 0);
                string nm = parts[1];
                int capTid = tid;
                bool active = (this._tmActiveTerrainId == tid);
                Button b = this.MakeTinyButton(nm + " (#" + parts[0] + ")", "Paint Auto-Terrain: " + nm,
                    active ? "Theme.Accent" : "Theme.BgInput", active ? "Theme.TextOnAccent" : "Theme.TextPrimary", "");
                b.Height = 24.0f;
                b.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
                b.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("tilemap_set_terrain", self.EncodePayloadPair("extra.terrainId", EditorMath.IntToStr(capTid)));
                };
                this._tmSecondaryWrap.AddChild(b);
            }
        } else if (this._tmPaletteTab == 2) {
            if (this._tmDoodadsCsv == null || this._tmDoodadsCsv.Length == 0) {
                var emptyLbl = new TextBlock("No Doodads in active .atileset");
                emptyLbl.FontSize = 11.0f;
                this.BindThemeForeground(emptyLbl, "Theme.TextMuted");
                this._tmSecondaryWrap.AddChild(emptyLbl);
                return;
            }
            string[] items = this._tmDoodadsCsv.Split(";");
            for (int i = 0; i < items.Length; i += 1) {
                string[] parts = items[i].Split(":");
                if (parts.Length < 2) { continue; }
                int did = ParseUtil.ParseInt(parts[0], 1000);
                string nm = parts[1];
                string fp = parts.Length >= 4 ? parts[3] : "1x1";
                int capDid = did;
                bool active = (this._tmActiveDoodadId == did);
                Button b = this.MakeTinyButton(nm + " (" + fp + ")", "Place Prefab Doodad: " + nm,
                    active ? "Theme.Accent" : "Theme.BgInput", active ? "Theme.TextOnAccent" : "Theme.TextPrimary", "");
                b.Height = 24.0f;
                b.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
                b.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("tilemap_set_doodad", self.EncodePayloadPair("extra.doodadId", EditorMath.IntToStr(capDid)));
                };
                this._tmSecondaryWrap.AddChild(b);
            }
        }
    }

    public void HostSetTilemapPaletteExtended(
        string sourcesCsv, string terrainsCsv, string doodadsCsv, string tagsCsv,
        int activeSourceId, int activeTerrainId, int activeDoodadId,
        bool flipH, bool flipV, int rot90, int elevation,
        bool dimInactiveLayers, int debugOverlayMode, int gridShape,
        string searchFilter, string tagFilter) {
        bool secondaryChanged = (this._tmPaletteTab == 1 &&
            (this._tmTerrainsCsv != terrainsCsv || this._tmActiveTerrainId != activeTerrainId)) ||
            (this._tmPaletteTab == 2 &&
            (this._tmDoodadsCsv != doodadsCsv || this._tmActiveDoodadId != activeDoodadId));
        this._tmSourcesCsv = sourcesCsv == null ? "" : sourcesCsv;
        this._tmTerrainsCsv = terrainsCsv == null ? "" : terrainsCsv;
        this._tmDoodadsCsv = doodadsCsv == null ? "" : doodadsCsv;
        this._tmTagsCsv = tagsCsv == null ? "" : tagsCsv;
        this._tmActiveSourceId = activeSourceId;
        this._tmActiveTerrainId = activeTerrainId;
        this._tmActiveDoodadId = activeDoodadId;
        this._tmPlaceFlipH = flipH;
        this._tmPlaceFlipV = flipV;
        this._tmPlaceRot90 = rot90;
        this._tmPlaceElev = elevation;
        this._tmDimLayers = dimInactiveLayers;
        this._tmDebugOverlayMode = debugOverlayMode;
        this._tmGridShape = gridShape;
        this._tmSearchFilter = searchFilter == null ? "" : searchFilter;
        this._tmTagFilter = tagFilter == null ? "" : tagFilter;
        if (this._tmInspectorCardMounted && secondaryChanged) {
            this.RebuildTilemapSecondaryTabContent();
        }
        this.SyncTilemapBrushesInspectorUi();
    }

    internal void SetTilemapPaletteIdFeedback(string message) {
        if (this._tmTileIdFeedback == null) { return; }
        this._tmTileIdFeedback.Text = message;
        this._tmTileIdFeedback.Visibility = message.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    internal void SubmitTilemapPaletteQuery() {
        string query = this._tmPaletteQuery.Trim();
        if (query.Length > 0) {
            string lead = query.Substring(0, 1);
            if (lead == "#" || lead == "-" || lead == "+" || ParseUtil.DigitValue(lead) >= 0) {
                this.TryLocateTilemapPaletteTile(query);
                return;
            }
        }
        // Text/tag filtering remains a separate committed action. Atlas ID edits
        // never republish the metadata or change the existing filter.
        if (query != this._tmSearchFilter) {
            this.DispatchCommand("tilemap_set_search", this.EncodePayloadPair("textPayload", query));
        }
    }

    public bool TryLocateTilemapPaletteTile(string input) {
        if (!this._tmHasTilemap || this._tilemapPreviewLocked || this._tmCols <= 0 || this._tmRows <= 0) { return false; }
        string query = input == null ? "" : input.Trim();
        if (query.StartsWith("#")) { query = query.Substring(1).Trim(); }
        int limit = this._tmCols * this._tmRows;
        int tileId = 0;
        for (int i = 0; i < query.Length; i += 1) {
            int digit = ParseUtil.DigitValue(query.Substring(i, 1));
            if (digit < 0 || tileId > limit / 10 || (tileId == limit / 10 && digit > limit % 10)) {
                tileId = 0;
                break;
            }
            tileId = tileId * 10 + digit;
        }
        if (tileId == 0) {
            string maxId = EditorMath.IntToStr(limit);
            this.SetTilemapPaletteIdFeedback(this.BpLoc("TmTileIdInvalid",
                "Enter a tile ID from #1 to #", "请输入 #1 到 #") + maxId);
            return false;
        }
        this.SetTilemapPaletteIdFeedback("");
        this._tmRestorePaletteScroll = false;
        this._tmPendingRevealTileId = tileId;
        this.ApplyTilemapPaletteStamp(1, 1, tileId, EditorMath.IntToStr(tileId));
        this.ApplyPendingTilemapPaletteScroll();
        return true;
    }

    internal void ApplyPendingTilemapPaletteScroll() {
        if (this._tmPaletteScroll == null || this.TilemapPaletteCanvas == null ||
            this._tmPaletteScroll.Visibility != Visibility.Visible ||
            (this._tmPendingRevealTileId == 0 && !this._tmRestorePaletteScroll)) { return; }
        float viewW = this._tmPaletteScroll.ViewportWidth;
        float viewH = this._tmPaletteScroll.ViewportHeight;
        // Layout may not know the scroll extent until the replacement canvas is arranged.
        if (viewW <= 1.0f || viewH <= 1.0f ||
            this._tmPaletteScroll.ExtentWidth + 2.0f < this.TilemapPaletteCanvas.Width ||
            this._tmPaletteScroll.ExtentHeight + 2.0f < this.TilemapPaletteCanvas.Height) { return; }

        float x = this._tmSavedPaletteScrollX;
        float y = this._tmSavedPaletteScrollY;
        if (this._tmPendingRevealTileId > 0) {
            int index = this._tmPendingRevealTileId - 1;
            // DrawingContext and ScrollViewer both use logical units, independent of monitor DPI.
            x = this.TilemapPaletteGridOriginX() + ((float)(index % this._tmCols) + 0.5f) * this.TilemapPaletteCellW() - 0.5f * viewW;
            y = this.TilemapPaletteGridOriginY() + ((float)(index / this._tmCols) + 0.5f) * this.TilemapPaletteCellH() - 0.5f * viewH;
        }
        this._tmPendingRevealTileId = 0;
        this._tmRestorePaletteScroll = false;
        this._tmPaletteScroll.ScrollToHorizontalOffset(Math.Maxf(0.0f, x));
        this._tmPaletteScroll.ScrollToVerticalOffset(Math.Maxf(0.0f, y));
    }

    private float TilemapPaletteGridOriginX() { return 8.0f; }
    private float TilemapPaletteGridOriginY() { return 8.0f; }
    private float TilemapPaletteCellSize() {
        return Math.Clampf(this._tmCellSize, 16.0f, 72.0f);
    }
    private float TilemapPaletteCellW() {
        return this.TilemapPaletteCellSize();
    }
    private float TilemapPaletteCellH() {
        float cw = this.TilemapPaletteCellW();
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        int rows = this._tmRows > 0 ? this._tmRows : 4;
        if (this._tmTexW > 0 && this._tmTexH > 0) {
            float tw = (float)this._tmTexW / (float)cols;
            float th = (float)this._tmTexH / (float)rows;
            if (tw > 1.0f && th > 1.0f) {
                return cw * Math.Clampf(th / tw, 0.25f, 4.0f);
            }
        }
        return cw;
    }

    internal void SyncTilemapPaletteCanvasSize() {
        if (this.TilemapPaletteCanvas == null) { return; }
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        int rows = this._tmRows > 0 ? this._tmRows : 4;
        float ox = this.TilemapPaletteGridOriginX();
        float oy = this.TilemapPaletteGridOriginY();
        float gridW = this.TilemapPaletteCellW() * (float)cols;
        float gridH = this.TilemapPaletteCellH() * (float)rows;
        float viewW = (this._tmPaletteScroll != null && this._tmPaletteScroll.ActualWidth > 80.0f)
            ? (this._tmPaletteScroll.ActualWidth - 4.0f) : 240.0f;
        float viewH = (this._tmPaletteScroll != null && this._tmPaletteScroll.ActualHeight > 80.0f)
            ? (this._tmPaletteScroll.ActualHeight - 4.0f) : 180.0f;
        this.TilemapPaletteCanvas.Width = this._tmHasTilemap ? Math.Maxf(viewW, ox * 2.0f + gridW) : viewW;
        this.TilemapPaletteCanvas.Height = this._tmHasTilemap ? Math.Maxf(viewH, oy * 2.0f + gridH) : viewH;
        if (this._tmZoomValueText != null) {
            string meta = EditorMath.IntToStr((int)EditorMath.Floorf(this.TilemapPaletteCellW() + 0.5f)) + "px";
            if (this._tmHasTilemap) {
                meta = meta + " · " + EditorMath.IntToStr(cols) + "×" + EditorMath.IntToStr(rows);
            }
            this._tmZoomValueText.Text = meta;
        }
    }

    internal void SetTilemapPaletteZoom(float nextCellSize, float anchorCanvasX, float anchorCanvasY) {
        float prevCellW = this.TilemapPaletteCellW();
        float prevCellH = this.TilemapPaletteCellH();
        float clamped = Math.Clampf(nextCellSize, 16.0f, 72.0f);
        this._tmCellSize = clamped;
        this.SyncTilemapPaletteCanvasSize();
        if (anchorCanvasX >= 0.0f && anchorCanvasY >= 0.0f && this._tmPaletteScroll != null && prevCellW > 0.1f && prevCellH > 0.1f) {
            float ox = this.TilemapPaletteGridOriginX();
            float oy = this.TilemapPaletteGridOriginY();
            float newCellW = this.TilemapPaletteCellW();
            float newCellH = this.TilemapPaletteCellH();
            float tileFx = (anchorCanvasX - ox) / prevCellW;
            float tileFy = (anchorCanvasY - oy) / prevCellH;
            float viewX = anchorCanvasX - this._tmPaletteScroll.HorizontalOffset;
            float viewY = anchorCanvasY - this._tmPaletteScroll.VerticalOffset;
            float nextCanvasX = ox + tileFx * newCellW;
            float nextCanvasY = oy + tileFy * newCellH;
            this._tmPaletteScroll.ScrollToHorizontalOffset(Math.Maxf(0.0f, nextCanvasX - viewX));
            this._tmPaletteScroll.ScrollToVerticalOffset(Math.Maxf(0.0f, nextCanvasY - viewY));
        }
        if (this.TilemapPaletteCanvas != null) {
            this.TilemapPaletteCanvas.InvalidateDraw();
        }
    }

    internal void FitTilemapPaletteZoom() {
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        float availW = (this._tmPaletteScroll != null && this._tmPaletteScroll.ActualWidth > 80.0f)
            ? (this._tmPaletteScroll.ActualWidth - 20.0f) : 240.0f;
        float fitCell = Math.Clampf(availW / (float)cols, 16.0f, 52.0f);
        this.SetTilemapPaletteZoom(fitCell, -1.0f, -1.0f);
        if (this._tmPaletteScroll != null) {
            this._tmPaletteScroll.ScrollToHorizontalOffset(0.0f);
            this._tmPaletteScroll.ScrollToVerticalOffset(0.0f);
        }
    }

    public void OnTilemapPaletteMouseWheel(MouseWheelEventArgs e) {
        if (e == null || this.TilemapPaletteCanvas == null) { return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        if (ctrl && Math.Absf(dy) > 0.0001f) {
            Point mp = e.GetPosition(this.TilemapPaletteCanvas);
            float clampedDy = Math.Clampf(dy, -3.0f, 3.0f);
            float factor = clampedDy >= 0.0f ? (1.0f + 0.14f * clampedDy) : (1.0f / (1.0f - 0.14f * clampedDy));
            this.SetTilemapPaletteZoom(this._tmCellSize * factor, mp.X, mp.Y);
            e.Handled = true;
        }
    }

    internal void OnTilemapPalettePanStart(MouseButtonEventArgs e) {
        if (e == null || this._tmPaletteScroll == null || this.TilemapPaletteCanvas == null) { return; }
        Point mp = e.GetPosition(this._tmPaletteScroll);
        this._tmPalettePanning = true;
        this._tmPanStartX = mp.X;
        this._tmPanStartY = mp.Y;
        this._tmPanStartScrollH = this._tmPaletteScroll.HorizontalOffset;
        this._tmPanStartScrollV = this._tmPaletteScroll.VerticalOffset;
        this.TilemapPaletteCanvas.CaptureMouse();
        e.Handled = true;
    }

    internal void OnTilemapPalettePanEnd(MouseButtonEventArgs e) {
        if (!this._tmPalettePanning) { return; }
        this._tmPalettePanning = false;
        if (this.TilemapPaletteCanvas != null) { this.TilemapPaletteCanvas.ReleaseMouseCapture(); }
        if (e != null) { e.Handled = true; }
    }

    private void TilemapPalettePointToCell(float lx, float ly, ref int outCol, ref int outRow) {
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        int rows = this._tmRows > 0 ? this._tmRows : 4;
        float cw = this.TilemapPaletteCellW();
        float ch = this.TilemapPaletteCellH();
        int c = (int)EditorMath.Floorf((lx - this.TilemapPaletteGridOriginX()) / cw);
        int r = (int)EditorMath.Floorf((ly - this.TilemapPaletteGridOriginY()) / ch);
        outCol = EditorMath.Clampi(c, 0, cols - 1);
        outRow = EditorMath.Clampi(r, 0, rows - 1);
    }

    public void OnTilemapPaletteMouseDown(MouseButtonEventArgs e) {
        if (e == null || this.TilemapPaletteCanvas == null || !this._tmHasTilemap) { return; }
        this.TilemapPaletteCanvas.Focus();
        if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt()) && this._tmPaletteScroll != null) {
            this.OnTilemapPalettePanStart(e);
            return;
        }
        Point pt = e.GetPosition(this.TilemapPaletteCanvas);
        int c = 0;
        int r = 0;
        this.TilemapPalettePointToCell(pt.X, pt.Y, ref c, ref r);
        this._tmHoverCol = c;
        this._tmHoverRow = r;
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
        if (e == null || this.TilemapPaletteCanvas == null) { return; }
        if (this._tmPalettePanning && this._tmPaletteScroll != null) {
            Point mp = e.GetPosition(this._tmPaletteScroll);
            this._tmPaletteScroll.ScrollToHorizontalOffset(Math.Maxf(0.0f, this._tmPanStartScrollH - (mp.X - this._tmPanStartX)));
            this._tmPaletteScroll.ScrollToVerticalOffset(Math.Maxf(0.0f, this._tmPanStartScrollV - (mp.Y - this._tmPanStartY)));
            return;
        }
        if (!this._tmHasTilemap) { return; }
        Point pt = e.GetPosition(this.TilemapPaletteCanvas);
        int cols = this._tmCols > 0 ? this._tmCols : 4;
        int rows = this._tmRows > 0 ? this._tmRows : 4;
        float cw = this.TilemapPaletteCellW();
        float ch = this.TilemapPaletteCellH();
        int rawC = (int)EditorMath.Floorf((pt.X - this.TilemapPaletteGridOriginX()) / cw);
        int rawR = (int)EditorMath.Floorf((pt.Y - this.TilemapPaletteGridOriginY()) / ch);
        int c = EditorMath.Clampi(rawC, 0, cols - 1);
        int r = EditorMath.Clampi(rawR, 0, rows - 1);
        bool inGrid = rawC >= 0 && rawC < cols && rawR >= 0 && rawR < rows;
        bool hoverChanged = inGrid ? (c != this._tmHoverCol || r != this._tmHoverRow) : (this._tmHoverCol != -1 || this._tmHoverRow != -1);
        if (inGrid) {
            if (hoverChanged) {
                this._tmHoverCol = c;
                this._tmHoverRow = r;
            }
        } else if (hoverChanged) {
            this._tmHoverCol = -1;
            this._tmHoverRow = -1;
        }
        if (this._tmPaletteSelecting) {
            this._tmSelEndCol = c;
            this._tmSelEndRow = r;
            this.TilemapPaletteCanvas.InvalidateDraw();
        } else if (hoverChanged) {
            this.TilemapPaletteCanvas.InvalidateDraw();
        }
    }

    public void OnTilemapPaletteMouseUp(MouseButtonEventArgs e) {
        if (this._tmPalettePanning) {
            this.OnTilemapPalettePanEnd(e);
            return;
        }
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
        this.ApplyTilemapPaletteStamp(sCols, sRows, firstId, csv);
        if (e != null) { e.Handled = true; }
    }

    private void ApplyTilemapPaletteStamp(int sCols, int sRows, int firstId, string csv) {
        this._tmActiveTileId = firstId;
        this._tmStampCols = sCols;
        this._tmStampRows = sRows;
        this._tmStampCsv = csv;
        string enc = this.EncodePayloadPair("extra.stampCols", EditorMath.IntToStr(sCols)) +
                     this.EncodePayloadPair("extra.stampRows", EditorMath.IntToStr(sRows)) +
                     this.EncodePayloadPair("extra.tileIds", csv) +
                     this.EncodePayloadPair("extra.activeTileId", EditorMath.IntToStr(firstId));
        this.DispatchCommand("tilemap_set_stamp", enc);
        if (this._tmHasTilemap && (!this._tmEnabled || this._tmMode == 1 || this._tmMode == 4)) {
            this._tmEnabled = true;
            this._tmMode = 0;
            this._vpTilemapPaintActive = true;
            this.DispatchCommand("tilemap_mode_brush", "");
            this.SyncTilemapPaletteToolbarBrushes();
            this.SyncViewportContextBarAndRail();
        }
        if (this.TilemapPaletteCanvas != null) {
            this.TilemapPaletteCanvas.InvalidateDraw();
        }
    }

    public string HostGetTilemapPaletteMetadataRevision() {
        return this._tmAtlasMetadataRevision;
    }

    public void HostSetTilemapPaletteMetadataRevision(string revision) {
        this._tmAtlasMetadataRevision = revision == null ? "" : revision;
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

    public void HostClearTilemapPaletteMeta() {
        this._tmMetaIndex = new Dictionary<int, int>();
        this._tmMetaTileIds = new int[0];
        this._tmMetaColKinds = new int[0];
        this._tmMetaFlagsMasks = new int[0];
        this._tmMetaBoxX = new float[0];
        this._tmMetaBoxY = new float[0];
        this._tmMetaBoxW = new float[0];
        this._tmMetaBoxH = new float[0];
    }

    public void HostAddTilemapPaletteTileMeta(int tileId, int colKind, int flagsMask, float bx, float by, float bw, float bh) {
        if (this._tmMetaIndex == null) { this._tmMetaIndex = new Dictionary<int, int>(); }
        this._tmMetaIndex[tileId] = this._tmMetaTileIds.Length;
        this._tmMetaTileIds.Push(tileId);
        this._tmMetaColKinds.Push(colKind);
        this._tmMetaFlagsMasks.Push(flagsMask);
        this._tmMetaBoxX.Push(bx);
        this._tmMetaBoxY.Push(by);
        this._tmMetaBoxW.Push(bw);
        this._tmMetaBoxH.Push(bh);
    }

    private int FindTileMetaSlot(int tileId) {
        return this._tmMetaIndex != null && this._tmMetaIndex.ContainsKey(tileId)
            ? this._tmMetaIndex[tileId] : -1;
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

    public void HostSetTilemapPaletteTexSize(int texW, int texH) {
        this._tmTexW = texW > 0 ? texW : 0;
        this._tmTexH = texH > 0 ? texH : 0;
    }

    public void HostBeginTilemapPaletteUpdate() {
        this._tmPaletteUpdateInProgress = true;
    }

    public void HostCommitTilemapPaletteUpdate() {
        this._tmPaletteUpdateInProgress = false;
        this.SyncTilemapBrushesInspectorUi();
        this.SyncViewportContextBarAndRail();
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

        // Always keep bottom tilemap_palette drawer closed (Tilemap Brushes lives in Inspector)
        this._tilemapDrawerUserClosed = true;
        this.HostHideBottomDeckTab("tilemap_palette");
        if (this._tilemapDrawerBody != null) { this._tilemapDrawerBody.Child = null; }
        if (this.TilemapBrushesDrawer != null) {
            this.TilemapBrushesDrawer.Visibility = Visibility.Collapsed;
        }
        if (!hasTilemap) {
            this._vpTilemapPaintActive = false;
            this._tmEnabled = false;
        } else {
            this._vpTilemapPaintActive = this._tmEnabled;
        }

        this.SyncTilemapBrushesInspectorUi();
        if (!this._tmPaletteUpdateInProgress) { this.SyncViewportContextBarAndRail(); }
    }

    public void HostSetTilemapNavContext(
        int layerKind,
        int layerMode,
        bool hasOverrideSibling,
        int navShape,
        bool navInvert,
        bool hasEditCell,
        int editCellTx,
        int editCellTy,
        bool editCellInvert,
        string editCellPolyCsv)
    {
        if (this._tmNavPolyDragIdx >= 0 && (!hasEditCell || this._tmNavLayerKind != layerKind ||
            this._tmNavLayerMode != layerMode || this._tmNavEditTx != editCellTx || this._tmNavEditTy != editCellTy)) {
            this.EndNavPolyCanvasDrag();
        }
        this._tmNavLayerKind = layerKind;
        this._tmNavLayerMode = layerMode;
        this._tmNavHasOverride = hasOverrideSibling;
        this._tmNavShape = EditorMath.Clampi(navShape, 0, 5);
        this._tmNavInvert = navInvert;
        this._tmNavHasEditCell = hasEditCell;
        this._tmNavEditTx = editCellTx;
        this._tmNavEditTy = editCellTy;
        this._tmNavEditInvert = editCellInvert;

        if (this._tmNavPolyDragIdx < 0) {
            var pxList = new float[0];
            var pyList = new float[0];
            if (editCellPolyCsv != null && editCellPolyCsv.Length > 0) {
                string[] toks = editCellPolyCsv.Split(",");
                for (int i = 0; i + 1 < toks.Length; i += 2) {
                    pxList.Push(Math.Clampf(ParseUtil.ParseFloat(toks[i], 0.5f), 0.0f, 1.0f));
                    pyList.Push(Math.Clampf(ParseUtil.ParseFloat(toks[i + 1], 0.5f), 0.0f, 1.0f));
                }
            }
            if (pxList.Length < 3) {
                pxList = new float[0];
                pyList = new float[0];
                pxList.Push(0.0f); pyList.Push(0.0f);
                pxList.Push(1.0f); pyList.Push(0.0f);
                pxList.Push(1.0f); pyList.Push(1.0f);
                pxList.Push(0.0f); pyList.Push(1.0f);
            }
            this._tmNavPolyX = pxList;
            this._tmNavPolyY = pyList;
            if (this._tmNavPolySelIdx >= pxList.Length) { this._tmNavPolySelIdx = pxList.Length - 1; }
        }

        if (this._tmInspectorCardMounted) {
            if (this._tmNavDerivedTxt != null) {
                string kindLbl = this.LayerKindDisplayName(layerKind);
                this._tmNavDerivedTxt.Text = kindLbl + " Derived Layer — Editing auto-converts to Manual";
            }
        }

        this.SyncTilemapBrushesInspectorUi();
    }

    public void HostSetTilemapSelectedCellState(
        bool hasCell,
        int tx,
        int ty,
        int cellTileId,
        int cellRot90,
        bool cellFlipH,
        bool cellFlipV,
        int cellElev,
        int cellNavShape,
        bool cellInvert,
        string cellTileName)
    {
        this._tmSelHasCell = hasCell;
        this._tmSelCellTx = tx;
        this._tmSelCellTy = ty;
        this._tmSelCellTileId = cellTileId;
        this._tmSelCellRot90 = cellRot90;
        this._tmSelCellFlipH = cellFlipH;
        this._tmSelCellFlipV = cellFlipV;
        this._tmSelCellElev = cellElev;
        this._tmSelCellNavShape = EditorMath.Clampi(cellNavShape, 0, 5);
        this._tmSelCellInvert = cellInvert;
        this._tmSelCellTileName = cellTileName == null ? "" : cellTileName;
        this.SyncTilemapBrushesInspectorUi();
    }

    internal void DispatchNavShape(int shape) {
        string enc = this.EncodePayloadPair("extra.navShape", EditorMath.IntToStr(shape));
        this.DispatchCommand("tilemap_set_nav_shape", enc);
    }

    internal void ApplyNavPolyPreset(int preset) {
        var px = new float[0];
        var py = new float[0];
        if (preset == 1) {
            px.Push(0.0f); py.Push(0.0f);
            px.Push(1.0f); py.Push(0.0f);
            px.Push(0.0f); py.Push(1.0f);
        } else if (preset == 2) {
            px.Push(0.0f); py.Push(0.0f);
            px.Push(1.0f); py.Push(0.0f);
            px.Push(1.0f); py.Push(0.5f);
            px.Push(0.0f); py.Push(0.5f);
        } else if (preset == 3) {
            px.Push(0.0f); py.Push(0.0f);
            px.Push(1.0f); py.Push(0.0f);
            px.Push(1.0f); py.Push(0.5f);
            px.Push(0.5f); py.Push(1.0f);
            px.Push(0.0f); py.Push(1.0f);
        } else {
            px.Push(0.0f); py.Push(0.0f);
            px.Push(1.0f); py.Push(0.0f);
            px.Push(1.0f); py.Push(1.0f);
            px.Push(0.0f); py.Push(1.0f);
        }
        this._tmNavPolyX = px;
        this._tmNavPolyY = py;
        this._tmNavPolySelIdx = 0;
        if (this._tmSelHasCell || this._tmNavHasEditCell) {
            this.CommitNavCellPolygon();
        } else {
            this.DispatchNavShape(5);
        }
        if (this._tmNavPolyCanvas != null) { this._tmNavPolyCanvas.InvalidateDraw(); }
    }

    internal float SnapNavPolyCoord(float v, bool fine) {
        float step = fine ? 0.0625f : 0.125f;
        float snapped = EditorMath.Floorf(v / step + 0.5f) * step;
        return Math.Clampf(snapped, 0.0f, 1.0f);
    }

    internal int FindNavPolyVertexHit(float nx, float ny, float tol) {
        if (this._tmNavPolyX == null || this._tmNavPolyY == null) { return -1; }
        int n = EditorMath.Mini(this._tmNavPolyX.Length, this._tmNavPolyY.Length);
        int best = -1;
        float bestD2 = tol * tol;
        for (int i = 0; i < n; i += 1) {
            float dx = nx - this._tmNavPolyX[i];
            float dy = ny - this._tmNavPolyY[i];
            float d2 = dx * dx + dy * dy;
            if (d2 <= bestD2) {
                bestD2 = d2;
                best = i;
            }
        }
        return best;
    }

    internal int FindNavPolyEdgeHit(float nx, float ny, float maxDist) {
        if (this._tmNavPolyX == null || this._tmNavPolyY == null) { return -1; }
        int n = EditorMath.Mini(this._tmNavPolyX.Length, this._tmNavPolyY.Length);
        if (n < 2) { return -1; }
        int best = -1;
        float bestD2 = maxDist * maxDist;
        for (int i = 0; i < n; i += 1) {
            int j = (i + 1) % n;
            float ax = this._tmNavPolyX[i];
            float ay = this._tmNavPolyY[i];
            float bx = this._tmNavPolyX[j];
            float by = this._tmNavPolyY[j];
            float abx = bx - ax;
            float aby = by - ay;
            float len2 = abx * abx + aby * aby;
            float t = len2 > 0.00001f ? Math.Clampf(((nx - ax) * abx + (ny - ay) * aby) / len2, 0.0f, 1.0f) : 0.0f;
            float px = ax + abx * t;
            float py = ay + aby * t;
            float dx = nx - px;
            float dy = ny - py;
            float d2 = dx * dx + dy * dy;
            if (d2 <= bestD2) {
                bestD2 = d2;
                best = i;
            }
        }
        return best;
    }

    internal void InsertNavPolyVertexAfter(int afterIdx, float nx, float ny) {
        if (this._tmNavPolyX == null) { this._tmNavPolyX = new float[0]; }
        if (this._tmNavPolyY == null) { this._tmNavPolyY = new float[0]; }
        int n = EditorMath.Mini(this._tmNavPolyX.Length, this._tmNavPolyY.Length);
        int insAt = EditorMath.Clampi(afterIdx + 1, 0, n);
        float[] nxArr = new float[n + 1];
        float[] nyArr = new float[n + 1];
        for (int i = 0; i < insAt; i += 1) {
            nxArr[i] = this._tmNavPolyX[i];
            nyArr[i] = this._tmNavPolyY[i];
        }
        nxArr[insAt] = Math.Clampf(nx, 0.0f, 1.0f);
        nyArr[insAt] = Math.Clampf(ny, 0.0f, 1.0f);
        for (int i = insAt; i < n; i += 1) {
            nxArr[i + 1] = this._tmNavPolyX[i];
            nyArr[i + 1] = this._tmNavPolyY[i];
        }
        this._tmNavPolyX = nxArr;
        this._tmNavPolyY = nyArr;
        this._tmNavPolySelIdx = insAt;
    }

    internal bool RemoveNavPolyVertexAt(int idx) {
        if (this._tmNavPolyX == null || this._tmNavPolyY == null) { return false; }
        int n = EditorMath.Mini(this._tmNavPolyX.Length, this._tmNavPolyY.Length);
        if (n <= 3 || idx < 0 || idx >= n) { return false; }
        float[] nxArr = new float[n - 1];
        float[] nyArr = new float[n - 1];
        int k = 0;
        for (int i = 0; i < n; i += 1) {
            if (i == idx) { continue; }
            nxArr[k] = this._tmNavPolyX[i];
            nyArr[k] = this._tmNavPolyY[i];
            k += 1;
        }
        this._tmNavPolyX = nxArr;
        this._tmNavPolyY = nyArr;
        if (this._tmNavPolySelIdx >= n - 1) { this._tmNavPolySelIdx = n - 2; }
        if (this._tmNavPolyHoverIdx == idx) { this._tmNavPolyHoverIdx = -1; }
        return true;
    }

    internal void CommitNavCellPolygon() {
        bool cellEdit = (this.IsSelectedCellEditMode() || this._tmMode == 10) &&
                        (this._tmSelHasCell || this._tmNavHasEditCell);
        if (!cellEdit || this._tmNavPolyX == null || this._tmNavPolyY == null) { return; }
        int tx = this._tmSelHasCell ? this._tmSelCellTx : this._tmNavEditTx;
        int ty = this._tmSelHasCell ? this._tmSelCellTy : this._tmNavEditTy;
        int n = EditorMath.Mini(this._tmNavPolyX.Length, this._tmNavPolyY.Length);
        if (n < 3) { return; }
        string csv = "";
        for (int i = 0; i < n; i += 1) {
            if (i > 0) { csv = csv + ","; }
            csv = csv + this.FloatToStr(Math.Clampf(this._tmNavPolyX[i], 0.0f, 1.0f)) + "," +
                        this.FloatToStr(Math.Clampf(this._tmNavPolyY[i], 0.0f, 1.0f));
        }
        bool inv = this._tmSelHasCell
            ? (this._tmSelCellInvert || (this._tmNavLayerMode == 2 && this._tmSelCellTileId == 2))
            : (this._tmNavInvert || (this._tmNavLayerMode == 2 && this._tmActiveTileId == 2));
        string enc = this.EncodePayloadPair("extra.tx", EditorMath.IntToStr(tx)) +
                     this.EncodePayloadPair("extra.ty", EditorMath.IntToStr(ty)) +
                     this.EncodePayloadPair("extra.invert", inv ? "true" : "false") +
                     this.EncodePayloadPair("extra.polyCsv", csv);
        this.DispatchCommand("tilemap_set_cell_polygon", enc);
    }

    internal void OnNavPolyCanvasMouseDown(MouseButtonEventArgs e) {
        if (this._tmNavPolyCanvas == null || !ParseUtil.IsValidHandle(this._tmNavPolyCanvas.__nativeHandle)) { return; }
        float lx = Visual_ScreenToLocal(this._tmNavPolyCanvas.__nativeHandle, e.X, e.Y, 0);
        float ly = Visual_ScreenToLocal(this._tmNavPolyCanvas.__nativeHandle, e.X, e.Y, 1);
        bool fine = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        float rawNx = Math.Clampf(lx / 160.0f, 0.0f, 1.0f);
        float rawNy = Math.Clampf(1.0f - (ly / 160.0f), 0.0f, 1.0f);
        float nx = this.SnapNavPolyCoord(rawNx, fine);
        float ny = this.SnapNavPolyCoord(rawNy, fine);
        int vHit = this.FindNavPolyVertexHit(rawNx, rawNy, 0.09f);
        if (vHit >= 0) {
            this._tmNavPolyDragIdx = vHit;
            this._tmNavPolySelIdx = vHit;
        } else {
            int eHit = this.FindNavPolyEdgeHit(rawNx, rawNy, 0.09f);
            if (eHit >= 0) {
                this.InsertNavPolyVertexAfter(eHit, nx, ny);
                this._tmNavPolyDragIdx = this._tmNavPolySelIdx;
                this._tmNavPolyDragChanged = true;
            }
        }
        if (this._tmNavPolyDragIdx >= 0) {
            this._tmNavPolyCanvas.CaptureMouse();
            e.Handled = true;
        }
        this._tmNavPolyCanvas.InvalidateDraw();
    }

    internal void OnNavPolyCanvasMouseMove(MouseEventArgs e) {
        if (this._tmNavPolyCanvas == null || !ParseUtil.IsValidHandle(this._tmNavPolyCanvas.__nativeHandle)) { return; }
        float lx = Visual_ScreenToLocal(this._tmNavPolyCanvas.__nativeHandle, e.X, e.Y, 0);
        float ly = Visual_ScreenToLocal(this._tmNavPolyCanvas.__nativeHandle, e.X, e.Y, 1);
        bool fine = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        float rawNx = Math.Clampf(lx / 160.0f, 0.0f, 1.0f);
        float rawNy = Math.Clampf(1.0f - (ly / 160.0f), 0.0f, 1.0f);
        if (this._tmNavPolyDragIdx >= 0 && this._tmNavPolyX != null && this._tmNavPolyY != null &&
            this._tmNavPolyDragIdx < EditorMath.Mini(this._tmNavPolyX.Length, this._tmNavPolyY.Length)) {
            float nx = this.SnapNavPolyCoord(rawNx, fine);
            float ny = this.SnapNavPolyCoord(rawNy, fine);
            if (this._tmNavPolyX[this._tmNavPolyDragIdx] != nx || this._tmNavPolyY[this._tmNavPolyDragIdx] != ny) {
                this._tmNavPolyX[this._tmNavPolyDragIdx] = nx;
                this._tmNavPolyY[this._tmNavPolyDragIdx] = ny;
                this._tmNavPolyDragChanged = true;
                this._tmNavPolyCanvas.InvalidateDraw();
            }
            e.Handled = true;
            return;
        }
        int nh = this.FindNavPolyVertexHit(rawNx, rawNy, 0.09f);
        if (nh != this._tmNavPolyHoverIdx) {
            this._tmNavPolyHoverIdx = nh;
            this._tmNavPolyCanvas.InvalidateDraw();
        }
    }

    internal void OnNavPolyCanvasMouseUp(MouseButtonEventArgs e) {
        if (this._tmNavPolyDragIdx >= 0) {
            bool changed = this._tmNavPolyDragChanged;
            this.EndNavPolyCanvasDrag();
            e.Handled = true;
            if (changed) { this.CommitNavCellPolygon(); }
            if (this._tmNavPolyCanvas != null) { this._tmNavPolyCanvas.InvalidateDraw(); }
        }
    }

    internal void EndNavPolyCanvasDrag() {
        this._tmNavPolyDragIdx = -1;
        this._tmNavPolyDragChanged = false;
        if (this._tmNavPolyCanvas != null) { this._tmNavPolyCanvas.ReleaseMouseCapture(); }
    }

    internal void OnNavPolyCanvasRightUp(MouseButtonEventArgs e) {
        if (this._tmNavPolyCanvas == null || !ParseUtil.IsValidHandle(this._tmNavPolyCanvas.__nativeHandle)) { return; }
        float lx = Visual_ScreenToLocal(this._tmNavPolyCanvas.__nativeHandle, e.X, e.Y, 0);
        float ly = Visual_ScreenToLocal(this._tmNavPolyCanvas.__nativeHandle, e.X, e.Y, 1);
        float rawNx = Math.Clampf(lx / 160.0f, 0.0f, 1.0f);
        float rawNy = Math.Clampf(1.0f - (ly / 160.0f), 0.0f, 1.0f);
        int vHit = this.FindNavPolyVertexHit(rawNx, rawNy, 0.095f);
        if (vHit >= 0 && this.RemoveNavPolyVertexAt(vHit)) {
            this.CommitNavCellPolygon();
            this._tmNavPolyCanvas.InvalidateDraw();
        }
    }

    internal void RenderNavPolyCanvas(DrawingContext dc) {
        if (dc == null) { return; }
        float sz = 160.0f;
        uint bg = this.ThemeRgba("Theme.BgCanvas", 255u);
        uint gridFine = this.ThemeRgba("Theme.BorderSubtle", 70u);
        uint gridMid = this.ThemeRgba("Theme.BorderSubtle", 140u);
        uint outer = this.ThemeRgba("Theme.BorderStrong", 220u);
        dc.FillRect(0.0f, 0.0f, sz, sz, bg, -1);

        for (int gi = 1; gi < 8; gi += 1) {
            float g = (float)gi * (sz * 0.125f);
            uint gc = (gi % 2 == 0) ? gridMid : gridFine;
            dc.DrawLine(g, 0.0f, g, sz, gc, 1.0f);
            dc.DrawLine(0.0f, g, sz, g, gc, 1.0f);
        }
        dc.StrokeRect(0.5f, 0.5f, sz - 1.0f, sz - 1.0f, outer, 1.0f);

        bool cellEdit = this.IsSelectedCellEditMode();
        bool blocked = cellEdit
            ? (this._tmSelCellInvert || (this._tmNavLayerMode == 2 && this._tmSelCellTileId == 2))
            : (this._tmActiveTileId == 2 || this._tmNavInvert);
        uint strokeCol = this.ThemeRgba(blocked ? "Theme.Danger" : "Theme.Success", 245u);
        uint midCol = this.ThemeRgba("Theme.TextMuted", 160u);
        uint selCol = this.ThemeRgba("Theme.Warning", 255u);
        uint whiteCol = this.ThemeRgba("Theme.TextOnAccent", 255u);

        int pn = (this._tmNavPolyX != null && this._tmNavPolyY != null)
            ? EditorMath.Mini(this._tmNavPolyX.Length, this._tmNavPolyY.Length)
            : 0;
        if (pn >= 3) {
            for (int pi = 0; pi < pn; pi += 1) {
                int pj = (pi + 1) % pn;
                float x0 = this._tmNavPolyX[pi] * sz;
                float y0 = (1.0f - this._tmNavPolyY[pi]) * sz;
                float x1 = this._tmNavPolyX[pj] * sz;
                float y1 = (1.0f - this._tmNavPolyY[pj]) * sz;
                dc.DrawLine(x0, y0, x1, y1, strokeCol, 2.2f);
                dc.FillEllipse((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 2.2f, 2.2f, midCol);
            }
            for (int pi = 0; pi < pn; pi += 1) {
                float vx = this._tmNavPolyX[pi] * sz;
                float vy = (1.0f - this._tmNavPolyY[pi]) * sz;
                bool isAct = (pi == this._tmNavPolyDragIdx || pi == this._tmNavPolyHoverIdx || pi == this._tmNavPolySelIdx);
                float r = isAct ? 5.2f : 4.0f;
                dc.FillEllipse(vx, vy, r, r, isAct ? selCol : strokeCol);
                dc.FillEllipse(vx, vy, 1.6f, 1.6f, whiteCol);
            }
        }
    }

    internal void SyncTilemapPaletteToolbarBrushes() {
        if (this._tmPaletteUpdateInProgress || !this._tmInspectorCardMounted) { return; }
        bool en = this._tmEnabled;
        int iconMode = en ? this._tmMode : -1;
        int previousIconMode = this._tmPaletteIconMode;
        this._tmPaletteIconMode = iconMode;
        if (this._btnTmPalPick != null) {
            bool on = en && this._tmMode == 11;
            this.BindThemeBackground(this._btnTmPalPick, on ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmPalPick, on ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmPalBrush != null && (previousIconMode == -2 || (previousIconMode == 0) != (iconMode == 0))) {
            bool on = en && this._tmMode == 0;
            this.BindThemeBackground(this._btnTmPalBrush, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalBrush, "brush", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnTmPalEraser != null && (previousIconMode == -2 || (previousIconMode == 1) != (iconMode == 1))) {
            bool on = en && this._tmMode == 1;
            this.BindThemeBackground(this._btnTmPalEraser, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalEraser, "eraser", on ? "Theme.TextOnAccent" : "Theme.Danger", 12.0f);
        }
        if (this._btnTmPalRect != null && (previousIconMode == -2 || (previousIconMode == 2) != (iconMode == 2))) {
            bool on = en && this._tmMode == 2;
            this.BindThemeBackground(this._btnTmPalRect, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalRect, "rect_fill", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnTmPalFlood != null && (previousIconMode == -2 || (previousIconMode == 3) != (iconMode == 3))) {
            bool on = en && this._tmMode == 3;
            this.BindThemeBackground(this._btnTmPalFlood, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalFlood, "flood_fill", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnTmPalEyedropper != null && (previousIconMode == -2 || (previousIconMode == 4) != (iconMode == 4))) {
            bool on = en && this._tmMode == 4;
            this.BindThemeBackground(this._btnTmPalEyedropper, on ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmPalEyedropper, "eyedropper", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnTmPalOff != null) {
            this._btnTmPalOff.Visibility = en ? Visibility.Visible : Visibility.Collapsed;
        }

        bool cellEdit = this.IsSelectedCellEditMode();
        int activeVal = cellEdit ? this._tmSelCellTileId : (this._tmMode == 1 ? 0 : this._tmActiveTileId);
        int activeShape = cellEdit ? this._tmSelCellNavShape : this._tmNavShape;
        bool activeInv = cellEdit ? this._tmSelCellInvert : this._tmNavInvert;
        int activeRot = cellEdit ? this._tmSelCellRot90 : this._tmPlaceRot90;
        bool activeFlipH = cellEdit ? this._tmSelCellFlipH : this._tmPlaceFlipH;
        bool activeFlipV = cellEdit ? this._tmSelCellFlipV : this._tmPlaceFlipV;

        if (this._btnTmNavWalk != null) {
            bool on = (activeVal == 1);
            this.BindThemeBackground(this._btnTmNavWalk, on ? "Theme.Success" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmNavWalk, on ? "Theme.TextOnAccent" : "Theme.Success");
        }
        if (this._btnTmNavBlock != null) {
            bool on = (activeVal == 2) || (cellEdit && activeInv && this._tmNavLayerKind == 3);
            this.BindThemeBackground(this._btnTmNavBlock, on ? "Theme.Danger" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmNavBlock, on ? "Theme.TextOnAccent" : "Theme.Danger");
        }
        if (this._btnTmNavClearOv != null) {
            bool on = (activeVal == 0);
            this.BindThemeBackground(this._btnTmNavClearOv, on ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmNavClearOv, on ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }

        Button[] shapeBtns = new Button[] {
            this._btnTmNavShape0, this._btnTmNavShape1, this._btnTmNavShape2,
            this._btnTmNavShape3, this._btnTmNavShape4, this._btnTmNavShape5
        };
        for (int si = 0; si < 6; si += 1) {
            if (shapeBtns[si] != null) {
                bool son = (activeShape == si);
                this.BindThemeBackground(shapeBtns[si], son ? "Theme.Accent" : "Theme.BgInput");
                this.BindThemeForeground(shapeBtns[si], son ? "Theme.TextOnAccent" : "Theme.TextSecondary");
            }
        }
        if (this._btnTmNavRot != null) {
            this._btnTmNavRot.SetContent("↻ " + EditorMath.IntToStr((activeRot % 4) * 90) + "°");
            this.BindThemeBackground(this._btnTmNavRot, (activeRot % 4) != 0 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmNavRot, (activeRot % 4) != 0 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmNavFlipH != null) {
            this.BindThemeBackground(this._btnTmNavFlipH, activeFlipH ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmNavFlipH, activeFlipH ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmNavFlipV != null) {
            this.BindThemeBackground(this._btnTmNavFlipV, activeFlipV ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmNavFlipV, activeFlipV ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmNavInv != null) {
            this.BindThemeBackground(this._btnTmNavInv, activeInv ? "Theme.Warning" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmNavInv, activeInv ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }

        if (this._btnTmRot90 != null) {
            this._btnTmRot90.SetContent("↻" + EditorMath.IntToStr((this._tmPlaceRot90 % 4) * 90) + "°");
            this.BindThemeBackground(this._btnTmRot90, (this._tmPlaceRot90 % 4) != 0 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmRot90, (this._tmPlaceRot90 % 4) != 0 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmFlipH != null) {
            this.BindThemeBackground(this._btnTmFlipH, this._tmPlaceFlipH ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmFlipH, this._tmPlaceFlipH ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmFlipV != null) {
            this.BindThemeBackground(this._btnTmFlipV, this._tmPlaceFlipV ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmFlipV, this._tmPlaceFlipV ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmDimLayers != null) {
            this.BindThemeBackground(this._btnTmDimLayers, this._tmDimLayers ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmDimLayers, this._tmDimLayers ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmDbgOverlay != null) {
            string[] dbgLbls = new string[] { "View:Terrain", "View:Walk", "View:Buildable", "View:Elev", "View:Chunks",
                "View:Collision", "View:Navigation", "View:Build Grid", "View:Fog" };
            int dm = EditorMath.Clampi(this._tmDebugOverlayMode, 0, 8);
            this._btnTmDbgOverlay.SetContent(dbgLbls[dm]);
            this.BindThemeBackground(this._btnTmDbgOverlay, dm > 0 ? "Theme.Info" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmDbgOverlay, dm > 0 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmTabTiles != null) {
            this.BindThemeBackground(this._btnTmTabTiles, this._tmPaletteTab == 0 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmTabTiles, this._tmPaletteTab == 0 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmTabTerrains != null) {
            this.BindThemeBackground(this._btnTmTabTerrains, this._tmPaletteTab == 1 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmTabTerrains, this._tmPaletteTab == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmTabDoodads != null) {
            this.BindThemeBackground(this._btnTmTabDoodads, this._tmPaletteTab == 2 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmTabDoodads, this._tmPaletteTab == 2 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmSourceCycle != null) {
            this._btnTmSourceCycle.SetContent("Src:" + EditorMath.IntToStr(this._tmActiveSourceId));
        }
        if (this._btnTmAutoTile != null) {
            this.BindThemeBackground(this._btnTmAutoTile, this._tmAutoTileEnabled ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmAutoTile, this._tmAutoTileEnabled ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmShowCol != null) {
            this.BindThemeBackground(this._btnTmShowCol, this._tmShowCollisionOverlay ? "Theme.Info" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmShowCol, this._tmShowCollisionOverlay ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTmShowIds != null) {
            this.BindThemeBackground(this._btnTmShowIds, this._tmShowTileIds ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTmShowIds, this._tmShowTileIds ? "Theme.TextOnAccent" : "Theme.TextSecondary");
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

    public void HostSetTilemapEntityLocked(bool locked) {
        if (this._tmEntityLocked == locked) { return; }
        this._tmEntityLocked = locked;
        this.SyncTilemapBrushesInspectorUi();
    }

    public bool IsTilemapShapeEditorVisible() {
        return this._tmNavPolyBox != null && this._tmNavPolyBox.Visibility == Visibility.Visible;
    }

    public int GetTilemapShapePreviewVertexCount() {
        return (this._tmNavPolyX != null && this._tmNavPolyY != null)
            ? EditorMath.Mini(this._tmNavPolyX.Length, this._tmNavPolyY.Length)
            : 0;
    }

    public string GetTilemapShapePreviewSignature() {
        int n = this.GetTilemapShapePreviewVertexCount();
        string sig = "";
        for (int i = 0; i < n; i += 1) {
            if (i > 0) { sig = sig + ";"; }
            sig = sig + this.FloatToStr(this._tmNavPolyX[i]) + "," + this.FloatToStr(this._tmNavPolyY[i]);
        }
        return sig;
    }

    internal void ApplyLocalizedTilemapPaletteUi() {
        this.SyncTilemapBrushesInspectorUi();
    }

    private int TilemapPaletteVisibleIndex(bool horizontal, bool last) {
        int count = horizontal ? this._tmCols : this._tmRows;
        float cell = horizontal ? this.TilemapPaletteCellW() : this.TilemapPaletteCellH();
        float origin = horizontal ? this.TilemapPaletteGridOriginX() : this.TilemapPaletteGridOriginY();
        float offset = 0.0f;
        float extent = 260.0f;
        if (this._tmPaletteScroll != null) {
            offset = horizontal ? this._tmPaletteScroll.HorizontalOffset : this._tmPaletteScroll.VerticalOffset;
            float measured = horizontal ? this._tmPaletteScroll.ViewportWidth : this._tmPaletteScroll.ViewportHeight;
            if (measured > 1.0f) { extent = measured; }
        }
        float edge = last ? offset + extent : offset;
        int cellIndex = (int)EditorMath.Floorf((edge - origin) / cell) + (last ? 1 : -1);
        return EditorMath.Clampi(cellIndex, 0, EditorMath.Maxi(0, count - 1));
    }

    internal void InvalidateTilemapPaletteVisibleRange() {
        if (!this._tmHasTilemap || this.TilemapPaletteCanvas == null) { return; }
        int c0 = this.TilemapPaletteVisibleIndex(true, false);
        int c1 = this.TilemapPaletteVisibleIndex(true, true);
        int r0 = this.TilemapPaletteVisibleIndex(false, false);
        int r1 = this.TilemapPaletteVisibleIndex(false, true);
        if (this._tmDrawCol0 != c0 || this._tmDrawCol1 != c1 ||
            this._tmDrawRow0 != r0 || this._tmDrawRow1 != r1) {
            this._tmDrawCol0 = c0;
            this._tmDrawCol1 = c1;
            this._tmDrawRow0 = r0;
            this._tmDrawRow1 = r1;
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
        float cw = this.TilemapPaletteCellW();
        float ch = this.TilemapPaletteCellH();
        float gridW = cw * (float)cols;
        float gridH = ch * (float)rows;
        int c0 = this.TilemapPaletteVisibleIndex(true, false);
        int c1 = this.TilemapPaletteVisibleIndex(true, true);
        int r0 = this.TilemapPaletteVisibleIndex(false, false);
        int r1 = this.TilemapPaletteVisibleIndex(false, true);
        this._tmDrawCol0 = c0;
        this._tmDrawCol1 = c1;
        this._tmDrawRow0 = r0;
        this._tmDrawRow1 = r1;

        if (this._tmTilesetUri.Length > 0) {
            dc.DrawImage(this._tmTilesetUri, ox, oy, gridW, gridH, 4294967295u);
        } else {
            for (int r = r0; r <= r1; r += 1) {
                for (int c = c0; c <= c1; c += 1) {
                    int tid = 1 + r * cols + c;
                    string tok = "Theme.BgSurface";
                    int m = tid % 5;
                    if (m == 1) { tok = "Theme.Success"; }
                    else if (m == 2) { tok = "Theme.Accent"; }
                    else if (m == 3) { tok = "Theme.Warning"; }
                    else if (m == 4) { tok = "Theme.Purple"; }
                    else { tok = "Theme.Info"; }
                    float cx = ox + (float)c * cw;
                    float cy = oy + (float)r * ch;
                    dc.FillRect(cx + 2.0f, cy + 2.0f, cw - 4.0f, ch - 4.0f, this.ThemeRgba(tok, 175u), -1);
                }
            }
        }

        uint lineRgba = this._tmTilesetUri.Length > 0 ? this.ThemeRgba("Theme.Border", 110u) : gridRgba;
        for (int c = c0; c <= c1 + 1; c += 1) {
            float lx = ox + (float)c * cw;
            dc.DrawLine(lx, oy, lx, oy + gridH, lineRgba, 1.0f);
        }
        for (int r = r0; r <= r1 + 1; r += 1) {
            float ly = oy + (float)r * ch;
            dc.DrawLine(ox, ly, ox + gridW, ly, lineRgba, 1.0f);
        }

        if (this._tmShowCollisionOverlay && this._tmMetaTileIds != null && this._tmMetaTileIds.Length > 0 && cw >= 12.0f && ch >= 12.0f) {
            uint colFill = this.ThemeRgba("Theme.Info", 75u);
            uint colEdge = this.ThemeRgba("Theme.Info", 220u);
            uint oneWayEdge = this.ThemeRgba("Theme.Warning", 230u);
            uint noneEdge = this.ThemeRgba("Theme.TextMuted", 140u);
            for (int r = r0; r <= r1; r += 1) {
                for (int c = c0; c <= c1; c += 1) {
                    int tid = 1 + r * cols + c;
                    int slot = this.FindTileMetaSlot(tid);
                    if (slot < 0) { continue; }
                    int ck = this._tmMetaColKinds[slot];
                    if (ck <= 0) { continue; }
                    float cx = ox + (float)c * cw;
                    float cy = oy + (float)r * ch;
                    int fm = this._tmMetaFlagsMasks[slot];
                    bool ow = ((fm / 64) % 2) != 0;
                    uint eCol = ow ? oneWayEdge : colEdge;
                    if (ck == 1) {
                        dc.DrawLine(cx + 3.0f, cy + 3.0f, cx + cw - 3.0f, cy + ch - 3.0f, noneEdge, 1.0f);
                        dc.DrawLine(cx + cw - 3.0f, cy + 3.0f, cx + 3.0f, cy + ch - 3.0f, noneEdge, 1.0f);
                    } else if (ck == 2) {
                        dc.FillRect(cx + 1.0f, cy + 1.0f, cw - 2.0f, ch - 2.0f, colFill, -1);
                        dc.StrokeRect(cx + 1.5f, cy + 1.5f, cw - 3.0f, ch - 3.0f, eCol, 1.4f);
                    } else if (ck == 3) {
                        float bx = Math.Clampf(this._tmMetaBoxX[slot], 0.0f, 1.0f);
                        float by = Math.Clampf(this._tmMetaBoxY[slot], 0.0f, 1.0f);
                        float bw = Math.Clampf(this._tmMetaBoxW[slot], 0.05f, 1.0f - bx);
                        float bh = Math.Clampf(this._tmMetaBoxH[slot], 0.05f, 1.0f - by);
                        float rx = cx + bx * cw;
                        float ry = cy + (1.0f - by - bh) * ch;
                        float rw = bw * cw;
                        float rh = bh * ch;
                        dc.FillRect(rx, ry, rw, rh, colFill, -1);
                        dc.StrokeRect(rx, ry, rw, rh, eCol, 1.5f);
                    } else if (ck == 4) {
                        dc.DrawLine(cx + 1.5f, cy + ch - 1.5f, cx + cw - 1.5f, cy + ch - 1.5f, eCol, 1.5f);
                        dc.DrawLine(cx + cw - 1.5f, cy + ch - 1.5f, cx + cw - 1.5f, cy + 1.5f, eCol, 1.5f);
                        dc.DrawLine(cx + cw - 1.5f, cy + 1.5f, cx + 1.5f, cy + ch - 1.5f, eCol, 1.5f);
                    } else if (ck == 5) {
                        dc.DrawLine(cx + 1.5f, cy + ch - 1.5f, cx + cw - 1.5f, cy + ch - 1.5f, eCol, 1.5f);
                        dc.DrawLine(cx + 1.5f, cy + 1.5f, cx + 1.5f, cy + ch - 1.5f, eCol, 1.5f);
                        dc.DrawLine(cx + 1.5f, cy + 1.5f, cx + cw - 1.5f, cy + ch - 1.5f, eCol, 1.5f);
                    }
                }
            }
        }

        if (this._tmShowTileIds && cw >= 22.0f && ch >= 20.0f) {
            uint pillRgba = this.ThemeRgba("Theme.BgCanvas", 185u);
            for (int r = r0; r <= r1; r += 1) {
                for (int c = c0; c <= c1; c += 1) {
                    int tid = 1 + r * cols + c;
                    float cx = ox + (float)c * cw;
                    float cy = oy + (float)r * ch;
                    string idStr = EditorMath.IntToStr(tid);
                    float pillW = Math.Minf(cw - 4.0f, 6.0f + (float)idStr.Length * 5.8f);
                    dc.FillRect(cx + 2.0f, cy + 2.0f, pillW, 13.0f, pillRgba, -1);
                    dc.DrawText(idStr, cx + 4.0f, cy + 2.0f, pillW - 2.0f, 13.0f, "", 9.5f, textRgba, HorizontalAlignment.Left, VerticalAlignment.Center);
                }
            }
        }

        uint sliceRgba = this.ThemeRgba("Theme.Warning", 200u);
        for (int si = 0; si < this._tmSliceU0.Length; si += 1) {
            float sx0 = ox + this._tmSliceU0[si] * gridW;
            float sy0 = oy + this._tmSliceV0[si] * gridH;
            float sw = Math.Maxf(4.0f, (this._tmSliceU1[si] - this._tmSliceU0[si]) * gridW);
            float sh = Math.Maxf(4.0f, (this._tmSliceV1[si] - this._tmSliceV0[si]) * gridH);
            if (sx0 + sw < ox + (float)c0 * cw || sx0 > ox + (float)(c1 + 1) * cw ||
                sy0 + sh < oy + (float)r0 * ch || sy0 > oy + (float)(r1 + 1) * ch) { continue; }
            dc.StrokeRect(sx0, sy0, sw, sh, sliceRgba, 1.2f);
        }

        if (this._tmHoverCol >= 0 && this._tmHoverCol < cols && this._tmHoverRow >= 0 && this._tmHoverRow < rows) {
            float hvX = ox + (float)this._tmHoverCol * cw;
            float hvY = oy + (float)this._tmHoverRow * ch;
            dc.StrokeRect(hvX + 0.5f, hvY + 0.5f, cw - 1.0f, ch - 1.0f, this.ThemeRgba("Theme.AccentHover", 220u), 1.5f);
        }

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
        float hx = ox + (float)sc0 * cw;
        float hy = oy + (float)sr0 * ch;
        float hw = (float)(sc1 - sc0 + 1) * cw;
        float hh = (float)(sr1 - sr0 + 1) * ch;
        dc.FillRect(hx, hy, hw, hh, selFill, -1);
        dc.StrokeRect(hx, hy, hw, hh, selBorder, 2.5f);
    }

    public int GetTilemapPaletteStampCols() { return this._tmStampCols; }
    public int GetTilemapPaletteStampRows() { return this._tmStampRows; }
    public int GetTilemapPaletteActiveLayer() { return this._tmActiveLayer; }
}
