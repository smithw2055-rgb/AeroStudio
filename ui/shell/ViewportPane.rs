module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    private Button _btnVpMode2D;
    private Button _btnVpMode3D;
    private Button _btnVpGizmoSelect;
    private Button _btnVpGizmoMove;
    private Button _btnVpGizmoRotate;
    private Button _btnVpGizmoScale;
    private Button _btnVpGizmoSnap;
    internal Button _btnVpCamMenu;
    internal Button _btnVpGizmosMenu;
    internal ContextMenu _vpCamContextMenu;
    internal ContextMenu _vpGizmosContextMenu;
    internal ContextMenu _vpShadingContextMenu;
    internal ContextMenu _vpSnapContextMenu;
    private Border _vpLeftFloatingRail;
    private Button _btnRailSelect;
    private Button _btnRailMove;
    private Button _btnRailRotate;
    private Button _btnRailScale;
    private Button _btnRailRect2D;
    private Button _btnRailSnap;
    private Button _btnRailFrame;
    private Button _btnRailGrid;
    internal Button _btnRailTilemapPaint;
    internal bool _vpRect2DToolActive = false;
    internal bool _vpTilemapPaintActive = false;
    private bool _sceneViewportLeftDown = false;
    private bool _sceneViewportTilemapPress = false;
    private bool _tilemapPreviewLocked = false;
    public bool _vpGizmoDragActive = false;
    private bool _vpColliders2DOn = false;
    private bool _vpCollidersAllOn = false;
    private bool _vpCamGizmosOn = false;
    private bool _vpLightGizmosOn = false;
    internal bool _vpNavMeshGizmosOn = false;
    internal int _vpNavMeshCells = 0;
    public Border TilemapBrushesDrawer;
    internal Grid _sceneVpHost;
    private Border _tilemapDrawerBody;
    private Button _btnTilemapDrawerCollapse;
    private Button _btnTilemapDrawerExpand;
    internal CustomDrawElement _tmDrawerResizeGrip;
    private TextBlock _tilemapDrawerTitleText;
    internal bool _tilemapDrawerCollapsed = false;
    internal bool _tilemapDrawerExpanded = false;
    internal bool _tilemapDrawerUserClosed = false;
    internal float _tilemapDrawerWidth = 340.0f;
    internal float _tilemapDrawerHeight = 456.0f;
    internal float _tmDrawerPosX = 0.0f;
    internal float _tmDrawerPosY = 0.0f;
    internal bool _tmDrawerHasCustomPos = false;
    internal bool _tmDrawerDragging = false;
    internal float _tmDragStartX = 0.0f;
    internal float _tmDragStartY = 0.0f;
    internal float _tmDragStartPosX = 0.0f;
    internal float _tmDragStartPosY = 0.0f;
    internal bool _tmDrawerResizing = false;
    internal float _tmResizeStartX = 0.0f;
    internal float _tmResizeStartY = 0.0f;
    internal float _tmResizeStartW = 340.0f;
    internal float _tmResizeStartH = 456.0f;
    private Border _vpToastBanner;
    private TextBlock _vpToastText;
    private int _vpToastExpireMs = -1;
    public bool _vpIs2DMode = false;
    internal bool _spacePanHeld = false;
    internal bool _vpGridOn = true;
    internal Button _btnVpSplitScript;
    private Button _btnGameSplitView;
    private Button _btnGamePopOut;
    public TextBlock CameraPipSubtitleText;
    internal string _cameraPipSubtitle = "";
    internal string _lastOriSnapCmd = "";
    private Border _tmMinimapCard;
    internal CustomDrawElement _tmMinimapCanvas;
    private Button _btnTmMinimapCollapse;
    internal bool _tmMinimapCollapsed = false;
    internal bool _tmMinimapHasMap = false;
    private string _tmMinimapCells = "";
    internal int _tmMiniMinX = 0;
    internal int _tmMiniMinY = 0;
    internal int _tmMiniMaxX = 8;
    internal int _tmMiniMaxY = 4;
    internal float _tmMiniCamX = 0.0f;
    internal float _tmMiniCamY = 0.0f;
    internal float _tmMiniHalfH = 5.0f;
    internal float _tmMiniOx = 0.0f;
    internal float _tmMiniOy = 0.0f;
    internal float _tmMiniCw = 1.0f;
    internal float _tmMiniCh = 1.0f;
    internal bool _tmMinimapDragging = false;

    private Grid BuildSceneViewportPane() {
        var self = this;
        this._vpGridOn = true;
        this._vpRect2DToolActive = false;
        this._vpTilemapPaintActive = false;
        this._vpIs2DMode = false;
        this._tilemapDrawerCollapsed = false;
        this._tilemapDrawerExpanded = false;
        this._tilemapDrawerUserClosed = false;
        this._tilemapDrawerWidth = 360.0f;
        this._tilemapDrawerHeight = 468.0f;
        this._tmDrawerHasCustomPos = false;
        this._tmDrawerDragging = false;
        this._tmDrawerResizing = false;
        this._vpToastExpireMs = -1;
        this._vpColliders2DOn = false;
        this._vpCollidersAllOn = false;
        this._vpCamGizmosOn = false;
        this._vpLightGizmosOn = false;
        this._vpNavMeshGizmosOn = false;
        this._vpNavMeshCells = 0;
        this.SceneViewport = new ViewportSurface();
        this.SceneViewport.TextureUri = "viewport://scene_main";
        this.SceneViewport.OverlayBadgeText = "3D Perspective | Lit | Edit Mode";
        this.SceneViewport.GizmoRenderCallback = (DrawingContext dc) => {
            self.RenderOrientationCubeOverlay(dc);
        };
        this.SceneViewport.ViewportPointerDown += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerDown(e);
        };
        this.SceneViewport.ViewportPointerMove += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerMove(e);
        };
        this.SceneViewport.ViewportPointerUp += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerUp(e);
        };
        this.SceneViewport.MouseLeave += (object s, MouseEventArgs e) => {
            self.EndSceneTilemapPointerAtBoundary();
        };
        this.SceneViewport.LostFocus += (object s, RoutedEventArgs e) => {
            self.EndSceneTilemapPointerAtBoundary();
        };
        this.SceneViewport.ViewportWheel += (object s, ViewportInputEventArgs e) => {
            self.OnViewportWheel(e);
        };
        this.SceneViewport.KeyDown += (object s, KeyEventArgs e) => {
            self.OnViewportKeyDown(e);
        };
        this.SceneViewport.KeyUp += (object s, KeyEventArgs e) => {
            self.OnViewportKeyUp(e);
        };
        this.BuildViewportContextMenu();

        var outerVpHost = new Grid();
        outerVpHost.SetRowDefinitions("32,*");

        // Left Floating Vertical Tool Rail (36px — sole pointer/creation tool strip)
        this._vpLeftFloatingRail = new Border();
        this.BindThemeBackground(this._vpLeftFloatingRail, "Theme.OverlayBg");
        this.BindThemeBorder(this._vpLeftFloatingRail, "Theme.BorderPopup");
        this._vpLeftFloatingRail.BorderThickness = new Thickness(1.0f);
        this._vpLeftFloatingRail.CornerRadius = new CornerRadius(6.0f);
        this._vpLeftFloatingRail.Padding = new Thickness(3.0f);
        this._vpLeftFloatingRail.Margin = new Thickness(10.0f);
        this._vpLeftFloatingRail.Width = 36.0f;
        this._vpLeftFloatingRail.HorizontalAlignment = HorizontalAlignment.Left;
        this._vpLeftFloatingRail.VerticalAlignment = VerticalAlignment.Top;
        var railStack = new StackPanel();
        railStack.Orientation = Orientation.Vertical;
        railStack.Spacing = 3.0f;
        railStack.HorizontalAlignment = HorizontalAlignment.Center;

        this._btnRailSelect = this.MakeCompactIconButton("cursor_select", this.LocText("TipGizmoSelect", "Select Tool (Q)"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnRailSelect.Width = 28.0f;
        this._btnRailSelect.Height = 28.0f;
        this._btnRailSelect.Click += (object s, RoutedEventArgs e) => {
            self._vpRect2DToolActive = false;
            self._vpTilemapPaintActive = false;
            self.DispatchCommand("gizmo_select", "");
            self.SyncViewportContextBarAndRail();
        };

        this._btnRailMove = this.MakeCompactIconButton("move", this.LocText("TipGizmoMove", "Move Gizmo (W)"), "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnRailMove.Width = 28.0f;
        this._btnRailMove.Height = 28.0f;
        this._btnRailMove.Click += (object s, RoutedEventArgs e) => {
            self._vpRect2DToolActive = false;
            self._vpTilemapPaintActive = false;
            self.DispatchCommand("gizmo_translate", "");
            self.SyncViewportContextBarAndRail();
        };

        this._btnRailRotate = this.MakeCompactIconButton("rotate", this.LocText("TipGizmoRotate", "Rotate Gizmo (E)"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnRailRotate.Width = 28.0f;
        this._btnRailRotate.Height = 28.0f;
        this._btnRailRotate.Click += (object s, RoutedEventArgs e) => {
            self._vpRect2DToolActive = false;
            self._vpTilemapPaintActive = false;
            self.DispatchCommand("gizmo_rotate", "");
            self.SyncViewportContextBarAndRail();
        };

        this._btnRailScale = this.MakeCompactIconButton("scale", this.LocText("TipGizmoScale", "Scale Gizmo (R)"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnRailScale.Width = 28.0f;
        this._btnRailScale.Height = 28.0f;
        this._btnRailScale.Click += (object s, RoutedEventArgs e) => {
            self._vpRect2DToolActive = false;
            self._vpTilemapPaintActive = false;
            self.DispatchCommand("gizmo_scale", "");
            self.SyncViewportContextBarAndRail();
        };

        this._btnRailRect2D = this.MakeCompactIconButton("gizmo_rect", this.LocText("TipGizmoRect", "Rect Transform 2D (T)"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnRailRect2D.Width = 28.0f;
        this._btnRailRect2D.Height = 28.0f;
        this._btnRailRect2D.Click += (object s, RoutedEventArgs e) => {
            self._vpRect2DToolActive = true;
            self._vpTilemapPaintActive = false;
            self._selectToolOnly = false;
            self.DispatchCommand("gizmo_rect2d", "");
            self.SyncViewportContextBarAndRail();
        };

        var railSep = new Border();
        railSep.Height = 1.0f;
        railSep.Width = 22.0f;
        railSep.Margin = new Thickness(0.0f, 2.0f, 0.0f, 2.0f);
        railSep.HorizontalAlignment = HorizontalAlignment.Center;
        this.BindThemeBackground(railSep, "Theme.Border");

        this._btnRailFrame = this.MakeCompactIconButton("fit_view", this.LocText("MenuFocusSelected", "Focus Selected (F)"), "Theme.BgInput", "Theme.TextSecondary", "focus_selected");
        this._btnRailFrame.Width = 28.0f;
        this._btnRailFrame.Height = 28.0f;

        this._btnRailTilemapPaint = this.MakeCompactIconButton("brush", this.LocText("TipTmPick", "Tilemap Pick & Brush Tool (Click cell in Scene to edit in Inspector)"), "Theme.BgInput", "Theme.Success", "");
        this._btnRailTilemapPaint.Width = 28.0f;
        this._btnRailTilemapPaint.Height = 28.0f;
        this._btnRailTilemapPaint.Visibility = Visibility.Collapsed;
        this._btnRailTilemapPaint.Click += (object s, RoutedEventArgs e) => {
            if (self._vpTilemapPaintActive) {
                self._vpTilemapPaintActive = false;
                self._tmEnabled = false;
                self.DispatchCommand("tilemap_mode_off", "");
            } else {
                self._vpTilemapPaintActive = true;
                self._tmEnabled = true;
                self._tmMode = 11;
                if (self.MainDock != null) { self.MainDock.ActivatePane("inspector"); }
                self.DispatchCommand("tilemap_mode_pick", "");
            }
            self.SyncTilemapPaletteToolbarBrushes();
            self.SyncViewportContextBarAndRail();
        };

        railStack.AddChild(this._btnRailSelect);
        railStack.AddChild(this._btnRailMove);
        railStack.AddChild(this._btnRailRotate);
        railStack.AddChild(this._btnRailScale);
        railStack.AddChild(this._btnRailRect2D);
        railStack.AddChild(railSep);
        railStack.AddChild(this._btnRailFrame);
        railStack.AddChild(this._btnRailTilemapPaint);
        this._vpLeftFloatingRail.Child = railStack;

        // Bind legacy gizmo button references to left floating rail buttons so StudioShell.rs localization & E2E tooltip probes work seamlessly
        this._btnVpGizmoSelect = this._btnRailSelect;
        this._btnVpGizmoMove = this._btnRailMove;
        this._btnVpGizmoRotate = this._btnRailRotate;
        this._btnVpGizmoScale = this._btnRailScale;

        // SceneContextBar (32px — strictly view & stage state, zero duplicate gizmo buttons)
        var vpHeaderBar = new Border();
        vpHeaderBar.Name = "SceneContextBar";
        vpHeaderBar.Height = 32.0f;
        vpHeaderBar.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this.BindThemeBackground(vpHeaderBar, "Theme.BgHeader");
        this.BindThemeBorder(vpHeaderBar, "Theme.Border");
        vpHeaderBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        UIElement.SetGridRow(vpHeaderBar, 0);

        var vpHeaderGrid = new Grid();
        vpHeaderGrid.SetColumnDefinitions("*,Auto");
        vpHeaderGrid.ColumnSpacing = 6.0f;

        var vpLeftScroll = new ScrollViewer();
        vpLeftScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
        vpLeftScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridColumn(vpLeftScroll, 0);

        var vpLeftBar = new StackPanel();
        vpLeftBar.Orientation = Orientation.Horizontal;
        vpLeftBar.Spacing = 5.0f;
        vpLeftBar.VerticalAlignment = VerticalAlignment.Center;
        vpLeftScroll.Content = vpLeftBar;

        // Group 1: [2D | 3D] Segmented Capsule
        var seg2D3DRow = new StackPanel();
        this._btnVpMode2D = this.MakeTinyButton("2D", "Switch Scene Viewport to 2D Orthographic Mode", "Theme.Transparent", "Theme.TextSecondary", "");
        this._btnVpMode2D.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnVpMode2D, false, true);
        this._btnVpMode2D.Click += (object s, RoutedEventArgs e) => {
            if (!self._vpIs2DMode) { self.DispatchCommand("toggle_2d_3d", ""); }
        };
        this._btnVpMode3D = this.MakeTinyButton("3D", "Switch Scene Viewport to 3D Perspective Mode", "Theme.BgToggleActive", "Theme.TextPrimary", "");
        this._btnVpMode3D.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnVpMode3D, true, true);
        this._btnVpMode3D.Click += (object s, RoutedEventArgs e) => {
            if (self._vpIs2DMode) { self.DispatchCommand("toggle_2d_3d", ""); }
        };
        seg2D3DRow.AddChild(this._btnVpMode2D);
        seg2D3DRow.AddChild(this._btnVpMode3D);
        Border seg2D3D = this.MakeSegmentedCapsuleHost(seg2D3DRow);

        // Group 2: [World/Local] [Pivot/Center]
        this._btnVpSpace = this.MakeTinyButton("World", "Toggle World / Local Transform Gizmo Space (X)", "Theme.BgInput", "Theme.TextSecondary", "toggle_gizmo_space");
        this._btnVpSpace.Height = 22.0f;
        this.SetDualIconButtonContent(this._btnVpSpace, "world", "BtnSpaceWorld", "World", "Theme.TextSecondary", "Theme.TextSecondary", 11.5f);
        this._btnVpPivot = this.MakeTinyButton("Pivot", "Toggle Pivot / Center Gizmo Origin (Z)", "Theme.BgInput", "Theme.TextSecondary", "toggle_gizmo_pivot_mode");
        this._btnVpPivot.Height = 22.0f;
        this.SetDualIconButtonContent(this._btnVpPivot, "pivot", "BtnPivotModePivot", "Pivot", "Theme.TextSecondary", "Theme.TextSecondary", 11.5f);

        // Group 3: [Snap · 0.5 ▾] Combined Snap Toggle + Step/Surface-Snap Dropdown Capsule
        var snapCapsule = new Border();
        this.BindThemeBackground(snapCapsule, "Theme.BgInput");
        this.BindThemeBorder(snapCapsule, "Theme.Border");
        snapCapsule.BorderThickness = new Thickness(1.0f);
        snapCapsule.CornerRadius = new CornerRadius(4.0f);
        snapCapsule.Padding = new Thickness(1.0f);
        var snapRow = new StackPanel();
        snapRow.Orientation = Orientation.Horizontal;
        snapRow.Spacing = 1.0f;

        this._btnVpGizmoSnap = this.MakeTinyButton("Snap · 0.5", "Toggle Transform Snap (G)", "Theme.Transparent", "Theme.TextSecondary", "gizmo_toggle_snap");
        this._btnVpGizmoSnap.Height = 20.0f;
        this._btnVpGizmoSnap.BorderThickness = new Thickness(0.0f);
        this.SetIconChipContent(this._btnVpGizmoSnap, "snap", "Snap · 0.5", "Theme.TextMuted", "Theme.TextSecondary", 11.0f);
        this._btnRailSnap = this._btnVpGizmoSnap;

        this._btnVpSnapStep = this.MakeCompactIconButton("chevron_down", "Snap Steps & Surface Snap Options", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnVpSnapStep.Width = 18.0f;
        this._btnVpSnapStep.Height = 20.0f;
        this._btnVpSnapStep.BorderThickness = new Thickness(0.0f);
        this._btnVpSnapStep.Click += (object s, RoutedEventArgs e) => {
            self.OpenViewportSnapMenu();
        };
        snapRow.AddChild(this._btnVpGizmoSnap);
        snapRow.AddChild(this._btnVpSnapStep);
        snapCapsule.Child = snapRow;

        // Non-visual compatibility button fields referenced by StudioShell.rs localization/overlay sync
        this._btnVpSurfaceSnap = this.MakeCompactIconButton("surface_snap", "Toggle Surface Snap (V)", "Theme.BgInput", "Theme.TextSecondary", "gizmo_toggle_surface_snap");
        this._btnVpGrid = this.MakeTinyButton("Grid: ON", "Toggle Scene Viewport World Grid", "Theme.Accent", "Theme.TextOnAccent", "toggle_grid");
        this._btnRailGrid = this._btnVpGrid;
        this._btnVpColliders2D = this.MakeCompactIconButton("collider_2d", "Toggle 2D Collider Gizmo Overlays", "Theme.BgInput", "Theme.TextSecondary", "toggle_2d_colliders");
        this._btnVpCollidersAll = this.MakeCompactIconButton("collider", "Toggle 2D & 3D Collider Wireframes", "Theme.BgInput", "Theme.TextSecondary", "toggle_collider_gizmos");
        this._btnVpCamGizmos = this.MakeCompactIconButton("camera", "Toggle Camera Frustum Gizmos", "Theme.BgInput", "Theme.TextSecondary", "toggle_camera_gizmos");
        this._btnVpLightGizmos = this.MakeCompactIconButton("light", "Toggle Light Gizmos", "Theme.BgInput", "Theme.TextSecondary", "toggle_light_gizmos");
        this._btnVpFlySpeed = this.MakeTinyButton("8.0", "Viewport Fly Speed", "Theme.BgInput", "Theme.TextSecondary", "set_fly_speed");
        this._btnVpKeymap = this.MakeTinyButton("Unity", "Cycle Keybinding Preset", "Theme.BgInput", "Theme.TextSecondary", "");

        vpLeftBar.AddChild(seg2D3D);
        vpLeftBar.AddChild(this.MakeToolbarSeparator());
        vpLeftBar.AddChild(this._btnVpSpace);
        vpLeftBar.AddChild(this._btnVpPivot);
        vpLeftBar.AddChild(this.MakeToolbarSeparator());
        vpLeftBar.AddChild(snapCapsule);

        // Right Group: [Lit ▾] | [Gizmos ▾] | [Cam ▾] | [Split .rs]
        var vpRightBar = new StackPanel();
        vpRightBar.Orientation = Orientation.Horizontal;
        vpRightBar.Spacing = 5.0f;
        vpRightBar.VerticalAlignment = VerticalAlignment.Center;
        vpRightBar.HorizontalAlignment = HorizontalAlignment.Right;
        UIElement.SetGridColumn(vpRightBar, 1);

        this._btnVpShading = this.MakeIconDropdownButton("shading", this.LocText("ShadeLit", "Lit"), this.LocText("TipVpShading", "Select Viewport Shading Mode (Lit / Unlit / Wireframe / Normals / Entity ID)"), "Theme.BgInput", "Theme.AccentHover", "Theme.TextPrimary");
        this._btnVpShading.Height = 22.0f;
        this._btnVpShading.Click += (object s, RoutedEventArgs e) => {
            self.OpenViewportShadingMenu();
        };

        this._btnVpGizmosMenu = this.MakeIconDropdownButton("grid", this.LocText("BtnGizmos", "Gizmos"), this.LocText("TipVpGizmosMenu", "Scene Viewport Overlays & Gizmos (Grid, Colliders, Cameras, Lights, NavMesh)"), "Theme.BgInput", "Theme.AccentHover", "Theme.TextSecondary");
        this._btnVpGizmosMenu.Height = 22.0f;
        this._btnVpGizmosMenu.Click += (object s, RoutedEventArgs e) => {
            self.OpenViewportGizmosMenu();
        };

        this._btnVpCamMenu = this.MakeIconDropdownButton("camera", this.LocText("BtnCam3D", "Cam: 3D"), this.LocText("TipVpCamMenu", "Camera Projection, Align to View, Framing, Fly Speed & Keymap"), "Theme.BgInput", "Theme.TextSecondary", "Theme.TextSecondary");
        this._btnVpCamMenu.Height = 22.0f;
        this._btnVpCamMenu.Click += (object s, RoutedEventArgs e) => {
            self.OpenViewportCameraMenu();
        };

        this._btnVpSplitScript = this.MakeTinyButton(this.LocText("BtnSplitRs", "Split .rs"), this.LocText("TipVpSplitScript", "Toggle Companion .rs Script Split"), "Theme.BgInput", "Theme.TextSecondary", "toggle_split_rs");
        this._btnVpSplitScript.Height = 22.0f;
        this.SetDualIconButtonContent(this._btnVpSplitScript, "script_rs", "BtnSplitRs", "Split .rs", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);

        vpRightBar.AddChild(this._btnVpShading);
        vpRightBar.AddChild(this._btnVpGizmosMenu);
        vpRightBar.AddChild(this._btnVpCamMenu);
        vpRightBar.AddChild(this.MakeToolbarSeparator());
        vpRightBar.AddChild(this._btnVpSplitScript);

        vpHeaderGrid.AddChild(vpLeftScroll);
        vpHeaderGrid.AddChild(vpRightBar);
        vpHeaderBar.Child = vpHeaderGrid;
        outerVpHost.AddChild(vpHeaderBar);

        var sceneVpHost = new Grid();
        this._sceneVpHost = sceneVpHost;
        UIElement.SetGridRow(sceneVpHost, 1);
        sceneVpHost.AddChild(this.SceneViewport);
        this.RestyleViewportOverlayBadge(this.SceneViewport, true);
        sceneVpHost.AddChild(this._vpLeftFloatingRail);

        // Floating Resizable Tilemap Brushes Drawer (visible when a Tilemap entity is selected)
        this.TilemapBrushesDrawer = new Border();
        this.TilemapBrushesDrawer.Name = "TilemapBrushesDrawer";
        this.BindThemeBackground(this.TilemapBrushesDrawer, "Theme.OverlayBg");
        this.BindThemeBorder(this.TilemapBrushesDrawer, "Theme.BorderStrong");
        this.TilemapBrushesDrawer.BorderThickness = new Thickness(1.0f);
        this.TilemapBrushesDrawer.CornerRadius = new CornerRadius(6.0f);
        this.TilemapBrushesDrawer.Width = this._tilemapDrawerWidth;
        this.TilemapBrushesDrawer.Height = this._tilemapDrawerHeight;
        this.TilemapBrushesDrawer.Margin = new Thickness(12.0f, 12.0f, 14.0f, 14.0f);
        this.TilemapBrushesDrawer.HorizontalAlignment = HorizontalAlignment.Right;
        this.TilemapBrushesDrawer.VerticalAlignment = VerticalAlignment.Bottom;
        this.TilemapBrushesDrawer.Visibility = Visibility.Collapsed;

        var drawerGrid = new Grid();
        drawerGrid.SetRowDefinitions("28,*");
        var drawerHdr = new Border();
        this.BindThemeBackground(drawerHdr, "Theme.BgHeader");
        this.BindThemeBorder(drawerHdr, "Theme.Border");
        drawerHdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        drawerHdr.Padding = new Thickness(8.0f, 2.0f, 4.0f, 2.0f);
        drawerHdr.Cursor = CursorKind.SizeAll;
        UIElement.SetGridRow(drawerHdr, 0);
        Border capDrawerHdr = drawerHdr;
        drawerHdr.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e == null || self.IsInsideButtonOrTextBox(e.OriginalSource)) { return; }
            self.EnsureTilemapDrawerLeftTopPos();
            Point p = e.GetPosition(self);
            self._tmDrawerDragging = true;
            self._tmDragStartX = p.X;
            self._tmDragStartY = p.Y;
            self._tmDragStartPosX = self._tmDrawerPosX;
            self._tmDragStartPosY = self._tmDrawerPosY;
            capDrawerHdr.CaptureMouse();
            e.Handled = true;
        };
        drawerHdr.MouseMove += (object s, MouseEventArgs e) => {
            if (!self._tmDrawerDragging || e == null) { return; }
            Point p = e.GetPosition(self);
            self._tmDrawerPosX = self._tmDragStartPosX + (p.X - self._tmDragStartX);
            self._tmDrawerPosY = self._tmDragStartPosY + (p.Y - self._tmDragStartY);
            self.ApplyTilemapDrawerGeometry();
        };
        drawerHdr.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (!self._tmDrawerDragging) { return; }
            self._tmDrawerDragging = false;
            capDrawerHdr.ReleaseMouseCapture();
            if (e != null) { e.Handled = true; }
        };
        var drawerHdrGrid = new Grid();
        drawerHdrGrid.SetColumnDefinitions("*,Auto,Auto,Auto");
        drawerHdrGrid.ColumnSpacing = 2.0f;
        var drawerTitle = new TextBlock(this.LocText("TilemapBrushesTitle", "Tilemap Brushes"));
        this._tilemapDrawerTitleText = drawerTitle;
        drawerTitle.FontSize = 11.5f;
        drawerTitle.FontWeight = "SemiBold";
        drawerTitle.TextTrimming = TextTrimming.CharacterEllipsis;
        drawerTitle.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(drawerTitle, "Theme.TextPrimary");
        UIElement.SetGridColumn(drawerTitle, 0);

        this._btnTilemapDrawerExpand = this.MakeCompactIconButton("maximize", this.LocText("TipTmExpandDrawer", "Expand / Restore Tilemap Brushes Panel"), "Theme.Transparent", "Theme.TextMuted", "");
        this._btnTilemapDrawerExpand.Width = 20.0f;
        this._btnTilemapDrawerExpand.Height = 20.0f;
        this._btnTilemapDrawerExpand.BorderThickness = new Thickness(0.0f);
        this.SetPureIconButtonContent(this._btnTilemapDrawerExpand, "maximize", "Theme.TextMuted", 10.0f);
        this._btnTilemapDrawerExpand.Click += (object s, RoutedEventArgs e) => {
            self._tilemapDrawerCollapsed = false;
            self._tilemapDrawerExpanded = !self._tilemapDrawerExpanded;
            if (self._tilemapDrawerBody != null) { self._tilemapDrawerBody.Visibility = Visibility.Visible; }
            self.ApplyTilemapDrawerGeometry();
            self.BindThemeBackground(self._btnTilemapDrawerExpand, self._tilemapDrawerExpanded ? "Theme.AccentSubtle" : "Theme.Transparent");
            self.SetPureIconButtonContent(self._btnTilemapDrawerExpand, "maximize", self._tilemapDrawerExpanded ? "Theme.AccentHover" : "Theme.TextMuted", 10.0f);
            self.SetPureIconButtonContent(self._btnTilemapDrawerCollapse, "chevron_up", "Theme.TextMuted", 9.0f);
        };
        UIElement.SetGridColumn(this._btnTilemapDrawerExpand, 1);

        this._btnTilemapDrawerCollapse = this.MakeCompactIconButton("chevron_up", "Collapse / Expand Tilemap Brushes", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnTilemapDrawerCollapse.Width = 20.0f;
        this._btnTilemapDrawerCollapse.Height = 20.0f;
        this._btnTilemapDrawerCollapse.BorderThickness = new Thickness(0.0f);
        this.SetPureIconButtonContent(this._btnTilemapDrawerCollapse, "chevron_up", "Theme.TextMuted", 9.0f);
        this._btnTilemapDrawerCollapse.Click += (object s, RoutedEventArgs e) => {
            self._tilemapDrawerCollapsed = !self._tilemapDrawerCollapsed;
            if (self._tilemapDrawerBody != null) {
                self._tilemapDrawerBody.Visibility = self._tilemapDrawerCollapsed ? Visibility.Collapsed : Visibility.Visible;
            }
            self.ApplyTilemapDrawerGeometry();
            self.SetPureIconButtonContent(
                self._btnTilemapDrawerCollapse,
                self._tilemapDrawerCollapsed ? "chevron_down" : "chevron_up",
                "Theme.TextMuted",
                9.0f);
        };
        UIElement.SetGridColumn(this._btnTilemapDrawerCollapse, 2);

        var drawerCloseBtn = this.MakeIconCloseButton("Close Tilemap Brushes");
        drawerCloseBtn.Click += (object s, RoutedEventArgs e) => {
            self._tmPanelFloating = false;
            self._tilemapDrawerUserClosed = false;
            self.HostSetTilemapDrawerOpen(true);
            self.SyncTilemapPaletteToolbarBrushes();
        };
        UIElement.SetGridColumn(drawerCloseBtn, 3);
        drawerHdrGrid.AddChild(drawerTitle);
        drawerHdrGrid.AddChild(this._btnTilemapDrawerExpand);
        drawerHdrGrid.AddChild(this._btnTilemapDrawerCollapse);
        drawerHdrGrid.AddChild(drawerCloseBtn);
        drawerHdr.Child = drawerHdrGrid;
        drawerGrid.AddChild(drawerHdr);

        var bodyHost = new Grid();
        UIElement.SetGridRow(bodyHost, 1);

        this._tilemapDrawerBody = new Border();
        bodyHost.AddChild(this._tilemapDrawerBody);

        this._tmDrawerResizeGrip = new CustomDrawElement((DrawingContext dc) => {
            uint gripCol = self.ThemeRgba("Theme.TextMuted", 180u);
            dc.DrawLine(5.0f, 13.0f, 13.0f, 5.0f, gripCol, 1.3f);
            dc.DrawLine(9.0f, 13.0f, 13.0f, 9.0f, gripCol, 1.3f);
        });
        this._tmDrawerResizeGrip.Width = 16.0f;
        this._tmDrawerResizeGrip.Height = 16.0f;
        this._tmDrawerResizeGrip.HorizontalAlignment = HorizontalAlignment.Right;
        this._tmDrawerResizeGrip.VerticalAlignment = VerticalAlignment.Bottom;
        this._tmDrawerResizeGrip.Cursor = CursorKind.SizeNWSE;
        this._tmDrawerResizeGrip.SetToolTip(this.LocText("TipTmResizeDrawer", "Drag to resize Tilemap Brushes panel"));
        this._tmDrawerResizeGrip.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.EnsureTilemapDrawerLeftTopPos();
            self.ApplyTilemapDrawerGeometry();
            Point p = e.GetPosition(self);
            self._tmDrawerResizing = true;
            self._tilemapDrawerExpanded = false;
            self._tmResizeStartX = p.X;
            self._tmResizeStartY = p.Y;
            self._tmResizeStartW = self.TilemapBrushesDrawer.ActualWidth > 100.0f ? self.TilemapBrushesDrawer.ActualWidth : self._tilemapDrawerWidth;
            self._tmResizeStartH = self.TilemapBrushesDrawer.ActualHeight > 100.0f ? self.TilemapBrushesDrawer.ActualHeight : self._tilemapDrawerHeight;
            self._tmDrawerResizeGrip.CaptureMouse();
            e.Handled = true;
        };
        this._tmDrawerResizeGrip.MouseMove += (object s, MouseEventArgs e) => {
            if (!self._tmDrawerResizing) { return; }
            Point p = e.GetPosition(self);
            float vpW = 1280.0f;
            float vpH = 800.0f;
            self.GetTilemapDrawerHostSize(ref vpW, ref vpH);
            float maxW = Math.Maxf(248.0f, vpW - self._tmDrawerPosX - 4.0f);
            float maxH = Math.Maxf(240.0f, vpH - self._tmDrawerPosY - 4.0f);
            self._tilemapDrawerWidth = Math.Clampf(self._tmResizeStartW + (p.X - self._tmResizeStartX), 248.0f, maxW);
            self._tilemapDrawerHeight = Math.Clampf(self._tmResizeStartH + (p.Y - self._tmResizeStartY), 240.0f, maxH);
            self.ApplyTilemapDrawerGeometry();
            if (self.TilemapPaletteCanvas != null) { self.TilemapPaletteCanvas.InvalidateDraw(); }
        };
        this._tmDrawerResizeGrip.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (!self._tmDrawerResizing) { return; }
            self._tmDrawerResizing = false;
            self._tmDrawerResizeGrip.ReleaseMouseCapture();
            e.Handled = true;
        };
        bodyHost.AddChild(this._tmDrawerResizeGrip);

        drawerGrid.AddChild(bodyHost);
        this.TilemapBrushesDrawer.Child = drawerGrid;
        if (this.LayoutRoot != null) {
            UIElement.SetGridRow(this.TilemapBrushesDrawer, 0);
            UIElement.SetGridRowSpan(this.TilemapBrushesDrawer, 3);
            this.TilemapBrushesDrawer.ZIndex = 4600;
            this.LayoutRoot.AddChild(this.TilemapBrushesDrawer);
        } else {
            sceneVpHost.AddChild(this.TilemapBrushesDrawer);
        }

        // Permanently retired duplicate bottom strip (kept non-null & Collapsed for E2E compatibility)
        this.TilemapToolStrip = new Border();
        this.TilemapToolStrip.Name = "TilemapToolStrip";
        this.TilemapToolStrip.Visibility = Visibility.Collapsed;
        var tmStack = new StackPanel();
        tmStack.Orientation = Orientation.Horizontal;
        this._btnTmOff = this.MakeCompactIconButton("close", "Disable 2D Tilemap Paint Tool", "Theme.BgHover", "Theme.TextSecondary", "tilemap_mode_off");
        this._btnTmBrush = this.MakeCompactIconButton("brush", "2D Tilemap Brush Paint Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_brush");
        this._btnTmEraser = this.MakeCompactIconButton("eraser", "2D Tilemap Eraser Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_eraser");
        this._btnTmRect = this.MakeCompactIconButton("rect_fill", "2D Tilemap Rectangle Fill Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_rect");
        this._btnTmFlood = this.MakeCompactIconButton("flood_fill", "2D Tilemap Flood Fill Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_flood");
        this._btnTmEyedropper = this.MakeCompactIconButton("eyedropper", "2D Tilemap Eyedropper Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_eyedropper");
        this._btnTmTile1 = this.MakeTinyButton("T1", "Select Tile ID 1", "Theme.Accent", "Theme.TextOnAccent", "tilemap_tile_1");
        this._btnTmTile2 = this.MakeTinyButton("T2", "Select Tile ID 2", "Theme.BgInput", "Theme.TextSecondary", "tilemap_tile_2");
        this._btnTmPalette = this.MakeTinyButton("Palette", "Open Tilemap Palette Pane", "Theme.BgInput", "Theme.TextSecondary", "focus_pane_tilemap_palette");
        tmStack.AddChild(this._btnTmOff);
        tmStack.AddChild(this._btnTmBrush);
        tmStack.AddChild(this._btnTmEraser);
        tmStack.AddChild(this._btnTmRect);
        tmStack.AddChild(this._btnTmFlood);
        tmStack.AddChild(this._btnTmEyedropper);
        tmStack.AddChild(this._btnTmTile1);
        tmStack.AddChild(this._btnTmTile2);
        tmStack.AddChild(this._btnTmPalette);
        this.TilemapToolStrip.Child = tmStack;
        sceneVpHost.AddChild(this.TilemapToolStrip);

        this.CameraPipOverlay = new Border();
        this.BindThemeBackground(this.CameraPipOverlay, "Theme.OverlayBg");
        this.BindThemeBorder(this.CameraPipOverlay, "Theme.BorderPopup");
        this.CameraPipOverlay.BorderThickness = new Thickness(1.0f);
        this.CameraPipOverlay.CornerRadius = new CornerRadius(6.0f);
        this.CameraPipOverlay.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this.CameraPipOverlay.Margin = new Thickness(10.0f);
        this.CameraPipOverlay.Width = 208.0f;
        this.CameraPipOverlay.HorizontalAlignment = HorizontalAlignment.Right;
        this.CameraPipOverlay.VerticalAlignment = VerticalAlignment.Bottom;
        this.CameraPipOverlay.IsHitTestVisible = false;
        this.CameraPipOverlay.Visibility = Visibility.Collapsed;
        var pipStack = new StackPanel();
        pipStack.Orientation = Orientation.Vertical;
        pipStack.Spacing = 3.0f;
        var pipHdrGrid = new Grid();
        pipHdrGrid.SetColumnDefinitions("*,Auto");
        pipHdrGrid.ColumnSpacing = 6.0f;
        this.CameraPipTitleText = new TextBlock("Camera Preview");
        this.CameraPipTitleText.FontSize = 10.5f;
        this.CameraPipTitleText.FontWeight = "SemiBold";
        this.CameraPipTitleText.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(this.CameraPipTitleText, "Theme.TextPrimary");
        UIElement.SetGridColumn(this.CameraPipTitleText, 0);
        this.CameraPipSubtitleText = new TextBlock("16:9");
        this.CameraPipSubtitleText.FontSize = 9.5f;
        this.CameraPipSubtitleText.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        this.BindThemeForeground(this.CameraPipSubtitleText, "Theme.TextMuted");
        this.CameraPipSubtitleText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this.CameraPipSubtitleText, 1);
        pipHdrGrid.AddChild(this.CameraPipTitleText);
        pipHdrGrid.AddChild(this.CameraPipSubtitleText);
        this.CameraPipImage = new Image();
        this.CameraPipImage.FlowDirection = "LeftToRight";
        this.CameraPipImage.Source = "viewport://game_main";
        this.CameraPipImage.Stretch = Stretch.Fill;
        this.CameraPipImage.Width = 194.0f;
        this.CameraPipImage.Height = 109.0f;
        pipStack.AddChild(pipHdrGrid);
        pipStack.AddChild(this.CameraPipImage);
        this.CameraPipOverlay.Child = pipStack;
        sceneVpHost.AddChild(this.CameraPipOverlay);

        // Top-Right Viewport HUD Toast Pill (e.g. "Fly Speed: 12.4 m/s")
        this._vpToastBanner = new Border();
        this.BindThemeBackground(this._vpToastBanner, "Theme.OverlayBg");
        this.BindThemeBorder(this._vpToastBanner, "Theme.BorderPopup");
        this._vpToastBanner.BorderThickness = new Thickness(1.0f);
        this._vpToastBanner.CornerRadius = new CornerRadius(12.0f);
        this._vpToastBanner.Padding = new Thickness(10.0f, 4.0f, 10.0f, 4.0f);
        this._vpToastBanner.Margin = new Thickness(12.0f, 12.0f, 98.0f, 12.0f);
        this._vpToastBanner.HorizontalAlignment = HorizontalAlignment.Right;
        this._vpToastBanner.VerticalAlignment = VerticalAlignment.Top;
        this._vpToastBanner.FlowDirection = "LeftToRight";
        this._vpToastBanner.IsHitTestVisible = false;
        this._vpToastBanner.Visibility = Visibility.Collapsed;
        var toastRow = new StackPanel();
        toastRow.Orientation = Orientation.Horizontal;
        toastRow.Spacing = 6.0f;
        toastRow.VerticalAlignment = VerticalAlignment.Center;
        toastRow.AddChild(this.MakeVectorIcon("speed", 12.0f, "Theme.AccentHover"));
        this._vpToastText = new TextBlock("");
        this._vpToastText.FontSize = 11.5f;
        this._vpToastText.FontWeight = "SemiBold";
        this._vpToastText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._vpToastText, "Theme.TextPrimary");
        toastRow.AddChild(this._vpToastText);
        this._vpToastBanner.Child = toastRow;
        sceneVpHost.AddChild(this._vpToastBanner);

        // Collapsible Bottom-Right Tilemap Minimap Navigator (shown when a Tilemap is active)
        this._tmMinimapCard = new Border();
        this.BindThemeBackground(this._tmMinimapCard, "Theme.OverlayBg");
        this.BindThemeBorder(this._tmMinimapCard, "Theme.BorderStrong");
        this._tmMinimapCard.BorderThickness = new Thickness(1.0f);
        this._tmMinimapCard.CornerRadius = new CornerRadius(6.0f);
        this._tmMinimapCard.Padding = new Thickness(4.0f);
        this._tmMinimapCard.Margin = new Thickness(12.0f, 12.0f, 12.0f, 12.0f);
        this._tmMinimapCard.HorizontalAlignment = HorizontalAlignment.Right;
        this._tmMinimapCard.VerticalAlignment = VerticalAlignment.Bottom;
        this._tmMinimapCard.Visibility = Visibility.Collapsed;
        var miniStack = new StackPanel();
        miniStack.Orientation = Orientation.Vertical;
        miniStack.Spacing = 2.0f;
        var miniHdr = new Grid();
        miniHdr.SetColumnDefinitions("*,Auto");
        var miniLbl = new TextBlock(this.LocText("HdrTmMinimap", "Minimap"));
        miniLbl.FontSize = 10.0f;
        miniLbl.FontWeight = "SemiBold";
        miniLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(miniLbl, "Theme.TextSecondary");
        UIElement.SetGridColumn(miniLbl, 0);
        this._btnTmMinimapCollapse = this.MakeTinyButton("—", this.LocText("TipTmMinimap", "Collapse / Expand Minimap"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTmMinimapCollapse.Height = 16.0f;
        this._btnTmMinimapCollapse.Click += (object s, RoutedEventArgs e) => {
            self._tmMinimapCollapsed = !self._tmMinimapCollapsed;
            if (self._tmMinimapCanvas != null) {
                self._tmMinimapCanvas.Visibility = self._tmMinimapCollapsed ? Visibility.Collapsed : Visibility.Visible;
            }
            if (self._btnTmMinimapCollapse != null) {
                self._btnTmMinimapCollapse.SetContent(self._tmMinimapCollapsed ? "+" : "—");
            }
        };
        UIElement.SetGridColumn(this._btnTmMinimapCollapse, 1);
        miniHdr.AddChild(miniLbl);
        miniHdr.AddChild(this._btnTmMinimapCollapse);
        miniStack.AddChild(miniHdr);

        this._tmMinimapCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderTilemapMinimapCanvas(dc);
        });
        this._tmMinimapCanvas.Width = 128.0f;
        this._tmMinimapCanvas.Height = 88.0f;
        this._tmMinimapCanvas.FlowDirection = "LeftToRight";
        this._tmMinimapCanvas.Cursor = CursorKind.Hand;
        this._tmMinimapCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._tmMinimapDragging = true;
            self._tmMinimapCanvas.CaptureMouse();
            self.PanViewportFromMinimapEvent(e);
            e.Handled = true;
        };
        this._tmMinimapCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (!self._tmMinimapDragging) { return; }
            self.PanViewportFromMinimapMouseMove(e);
        };
        this._tmMinimapCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (!self._tmMinimapDragging) { return; }
            self._tmMinimapDragging = false;
            self._tmMinimapCanvas.ReleaseMouseCapture();
            if (e != null) { e.Handled = true; }
        };
        miniStack.AddChild(this._tmMinimapCanvas);
        this._tmMinimapCard.Child = miniStack;
        sceneVpHost.AddChild(this._tmMinimapCard);

        outerVpHost.AddChild(sceneVpHost);
        return outerVpHost;
    }

    public void HostShowViewportToast(string msg) {
        if (this._vpToastBanner == null || this._vpToastText == null) { return; }
        string clean = msg == null ? "" : msg.Trim();
        if (clean.Length == 0) {
            this._vpToastBanner.Visibility = Visibility.Collapsed;
            this._vpToastExpireMs = -1;
            return;
        }
        this._vpToastText.Text = clean;
        this._vpToastBanner.Visibility = Visibility.Visible;
        this._vpToastExpireMs = (this.GetWallClockMs() + 1800) % 86400000;
        Host_RequestWakeAfterMs(1850);
    }

    internal void TickViewportToastTimer(float dt) {
        if (this._vpToastExpireMs < 0 || this._vpToastBanner == null ||
            this._vpToastBanner.Visibility != Visibility.Visible) {
            return;
        }
        int diff = this._vpToastExpireMs - this.GetWallClockMs();
        if (diff < -43200000) { diff = diff + 86400000; }
        else if (diff > 43200000) { diff = diff - 86400000; }
        if (diff <= 0) {
            this._vpToastBanner.Visibility = Visibility.Collapsed;
            this._vpToastExpireMs = -1;
        }
    }

    private Grid BuildGameViewportPane() {
        var self = this;
        var outer = new Grid();
        outer.SetRowDefinitions("32,*");

        var gameBar = this.MakeStandardToolBar();
        UIElement.SetGridRow(gameBar, 0);

        this._btnGamePreset = this.MakeTinyButton(this.LocText("GamePresetFree", "Free Aspect"), this.LocText("TipGamePreset", "Cycle Game Viewport Aspect / Resolution Preset"), "Theme.BgInput", "Theme.TextSecondary", "game_preset_cycle");
        this.SetIconChipContent(this._btnGamePreset, "scene", this.LocText("GamePresetFree", "Free Aspect"), "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        var presetMenu = new ContextMenu();
        this.PrepareCleanContextMenu(presetMenu);
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePresetFree", "Free Aspect"), "", "game_preset_free"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset1080p", "16:9 (1920x1080)"), "", "game_preset_1080p"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset720p", "1280x720"), "", "game_preset_720p"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset16x10", "16:10"), "", "game_preset_16_10"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset4x3", "4:3"), "", "game_preset_4_3"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset9x16", "9:16"), "", "game_preset_9_16"));
        this._btnGamePreset.ContextMenu = presetMenu;

        this._btnGameMute = this.MakeTinyButton(this.LocText("BtnMuteAudio", "Mute"), this.LocText("TipMuteAudio", "Mute / Unmute Play Audio"), "Theme.BgInput", "Theme.TextSecondary", "toggle_game_mute");
        this._btnGameStats = this.MakeTinyButton(this.LocText("BtnStatsHud", "Stats"), this.LocText("TipStatsHud", "Toggle Live Game Viewport Stats HUD"), "Theme.BgInput", "Theme.TextSecondary", "toggle_game_stats_hud");
        this._btnGameMaxOnPlay = this.MakeTinyButton(this.LocText("BtnMaximizeOnPlay", "Max on Play"), this.LocText("TipMaximizeOnPlay", "Maximize Document Stage on Play"), "Theme.BgInput", "Theme.TextSecondary", "toggle_game_maximize_on_play");
        this._btnGameSplitView = this.MakeTinyButton(this.LocText("BtnSplitGameView", "Split Game View"), "Split Scene + Game View Side-by-Side", "Theme.BgInput", "Theme.TextSecondary", "toggle_split_game_view");
        this._btnGamePopOut = this.MakeTinyButton(this.LocText("BtnPopOutGameView", "Pop Out"), "Pop Out Game View to Floating Window", "Theme.BgInput", "Theme.TextSecondary", "popout_game_view");

        this.GamePresetResolutionText = new TextBlock("");
        this.GamePresetResolutionText.FontSize = 10.5f;
        this.GamePresetResolutionText.VerticalAlignment = VerticalAlignment.Center;
        this.GamePresetResolutionText.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);
        this.BindThemeForeground(this.GamePresetResolutionText, "Theme.TextMuted");

        gameBar.AddItem(this._btnGamePreset);
        gameBar.AddItem(this.MakeToolbarSeparator());
        gameBar.AddItem(this._btnGameMute);
        gameBar.AddItem(this._btnGameStats);
        this._btnGameXamlLiveTree = this.MakeLiveXamlTreeButton("game");
        gameBar.AddItem(this._btnGameXamlLiveTree);
        gameBar.AddItem(this._btnGameMaxOnPlay);
        gameBar.AddItem(this.MakeToolbarSeparator());
        gameBar.AddItem(this._btnGameSplitView);
        gameBar.AddItem(this._btnGamePopOut);
        gameBar.AddItem(this.GamePresetResolutionText);
        this.BuildGameXamlDiagnosticsButton(gameBar);
        outer.AddChild(gameBar);

        this.GameViewportStage = new Grid();
        this.GameViewportStage.ClipToBounds = true;
        this.GameViewportStage.FlowDirection = "LeftToRight";
        this.BindThemeBackground(this.GameViewportStage, "Theme.BgCanvas");
        UIElement.SetGridRow(this.GameViewportStage, 1);

        this.GameViewport = new ViewportSurface();
        this.GameViewport.TextureUri = "viewport://game_main";
        this.GameViewport.OverlayBadgeText = "Interactive UI Preview | Edit Mode";
        this.GameViewport.FlowDirection = "LeftToRight";
        this.GameViewport.HorizontalAlignment = HorizontalAlignment.Stretch;
        this.GameViewport.VerticalAlignment = VerticalAlignment.Stretch;
        this.GameViewport.ViewportPointerDown += (object s, ViewportInputEventArgs e) => {
            if (self.InterceptLiveXamlPointer("game", "down", e)) { return; }
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX))
                + self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY))
                + self.EncodePayloadPair("button", EditorMath.IntToStr(e.Button))
                + self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_down", pl);
        };
        this.GameViewport.ViewportPointerMove += (object s, ViewportInputEventArgs e) => {
            if (self.InterceptLiveXamlPointer("game", "move", e)) { return; }
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX))
                + self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY))
                + self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_move", pl);
        };
        this.GameViewport.MouseLeave += (object s, MouseEventArgs e) => {
            // No stale edge pan after the pointer moves into editor chrome/letterbox.
            string pl = self.EncodePayloadPair("pointerX", "-1") + self.EncodePayloadPair("pointerY", "-1")
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_move", pl);
        };
        this.GameViewport.ViewportPointerUp += (object s, ViewportInputEventArgs e) => {
            if (self.InterceptLiveXamlPointer("game", "up", e)) { return; }
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX))
                + self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY))
                + self.EncodePayloadPair("button", EditorMath.IntToStr(e.Button))
                + self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_up", pl);
        };
        this.GameViewport.ViewportWheel += (object s, ViewportInputEventArgs e) => {
            if (self.InterceptLiveXamlPointer("game", "wheel", e)) { return; }
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX))
                + self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY))
                + self.EncodePayloadPair("wheelDelta", self.FloatToStr(e.WheelDelta))
                + self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_wheel", pl);
        };
        this.GameViewport.LostFocus += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("game_input_blur", "");
        };
        this.GameViewport.KeyDown += (object s, KeyEventArgs e) => {
            if (e != null && e.Key == KeyCode.Escape && self.CancelLiveXamlPick("game")) {
                e.Handled = true;
                return;
            }
            self.OnGameViewportKey(e, true);
        };
        this.GameViewport.KeyUp += (object s, KeyEventArgs e) => {
            if (self.IsPreviewStopChord(e)) { e.Handled = true; return; }
            self.OnGameViewportKey(e, false);
        };
        this.GameViewport.GizmoRenderCallback = (DrawingContext dc) => {
            self.DrawXamlRuntimeDiagnostics(dc, false);
        };
        this.GameViewportStage.AddChild(this.GameViewport);

        this.GameHudOverlayHost = new Border();
        this.GameHudOverlayHost.HorizontalAlignment = HorizontalAlignment.Left;
        this.GameHudOverlayHost.VerticalAlignment = VerticalAlignment.Top;
        this.GameHudOverlayHost.Margin = new Thickness(12.0f);
        this.GameHudOverlayHost.IsHitTestVisible = false;
        this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
        this.GameViewportStage.AddChild(this.GameHudOverlayHost);

        this.GameStatsHudOverlay = new Border();
        this.BindThemeBackground(this.GameStatsHudOverlay, "Theme.OverlayBg");
        this.BindThemeBorder(this.GameStatsHudOverlay, "Theme.BorderStrong");
        this.GameStatsHudOverlay.BorderThickness = new Thickness(1.0f);
        this.GameStatsHudOverlay.CornerRadius = new CornerRadius(4.0f);
        this.GameStatsHudOverlay.Padding = new Thickness(8.0f, 4.0f, 8.0f, 4.0f);
        this.GameStatsHudOverlay.Margin = new Thickness(10.0f);
        this.GameStatsHudOverlay.HorizontalAlignment = HorizontalAlignment.Right;
        this.GameStatsHudOverlay.VerticalAlignment = VerticalAlignment.Top;
        this.GameStatsHudOverlay.FlowDirection = "LeftToRight";
        this.GameStatsHudOverlay.IsHitTestVisible = false;
        this.GameStatsHudOverlay.Visibility = Visibility.Collapsed;
        this.GameStatsHudText = new TextBlock("FPS: 60.0 | Frame: 16.67 ms");
        this.GameStatsHudText.FontSize = 10.5f;
        this.BindThemeForeground(this.GameStatsHudText, "Theme.TextPrimary");
        this.GameStatsHudOverlay.Child = this.GameStatsHudText;
        this.GameViewportStage.AddChild(this.GameStatsHudOverlay);

        outer.AddChild(this.GameViewportStage);
        return outer;
    }

    private string HitTestOrientationCubeAxis(float normX, float normY) {
        if (!this._oriCubeVisible || this.SceneViewport == null) { return ""; }
        float vw = this.SceneViewport.ActualWidth > 120.0f ? this.SceneViewport.ActualWidth : 640.0f;
        float vh = this.SceneViewport.ActualHeight > 80.0f ? this.SceneViewport.ActualHeight : 400.0f;
        float px = normX * vw;
        float py = normY * vh;
        float size = 76.0f;
        float margin = 14.0f;
        float left = vw - margin - size;
        float top = margin;
        if (px < left - 4.0f || px > left + size + 4.0f || py < top - 4.0f || py > top + size + 4.0f) {
            return "";
        }
        float cx = left + size * 0.5f;
        float cy = top + size * 0.5f;
        float half = size * 0.34f;

        float[] axX = new float[6];
        float[] axY = new float[6];
        float[] axZ = new float[6];
        string[] posCmds = new string[6];
        string[] oppCmds = new string[6];

        axX[0] = cx + this._oriR0 * half; axY[0] = cy - this._oriU0 * half; axZ[0] = this._oriF0;
        posCmds[0] = "snap_camera_right"; oppCmds[0] = "snap_camera_left";
        axX[1] = cx + this._oriR1 * half; axY[1] = cy - this._oriU1 * half; axZ[1] = this._oriF1;
        posCmds[1] = "snap_camera_top"; oppCmds[1] = "snap_camera_bottom";
        axX[2] = cx + this._oriR2 * half; axY[2] = cy - this._oriU2 * half; axZ[2] = this._oriF2;
        posCmds[2] = "snap_camera_front"; oppCmds[2] = "snap_camera_back";

        axX[3] = cx - this._oriR0 * half; axY[3] = cy + this._oriU0 * half; axZ[3] = -this._oriF0;
        posCmds[3] = "snap_camera_left"; oppCmds[3] = "snap_camera_right";
        axX[4] = cx - this._oriR1 * half; axY[4] = cy + this._oriU1 * half; axZ[4] = -this._oriF1;
        posCmds[4] = "snap_camera_bottom"; oppCmds[4] = "snap_camera_top";
        axX[5] = cx - this._oriR2 * half; axY[5] = cy + this._oriU2 * half; axZ[5] = -this._oriF2;
        posCmds[5] = "snap_camera_back"; oppCmds[5] = "snap_camera_front";

        int bestIdx = -1;
        float bestScore = 999999.0f;
        float hitRadSq = 11.5f * 11.5f;
        for (int i = 0; i < 6; i += 1) {
            float dx = px - axX[i];
            float dy = py - axY[i];
            float d2 = dx * dx + dy * dy;
            if (d2 <= hitRadSq) {
                float score = d2 - axZ[i] * 8.0f;
                if (score < bestScore) {
                    bestScore = score;
                    bestIdx = i;
                }
            }
        }
        if (bestIdx < 0) { return ""; }
        string chosen = posCmds[bestIdx];
        float cdx = axX[bestIdx] - cx;
        float cdy = axY[bestIdx] - cy;
        if (cdx * cdx + cdy * cdy < 9.0f && this._lastOriSnapCmd == chosen) {
            chosen = oppCmds[bestIdx];
        }
        this._lastOriSnapCmd = chosen;
        return chosen;
    }

    public void OnViewportPointerDown(ViewportInputEventArgs e) {
        if (e.Button == 0 && this._entityEyedropperPropPath != null && this._entityEyedropperPropPath.Length > 0) {
            string pickProp = this._entityEyedropperPropPath;
            this._entityEyedropperPropPath = "";
            string pickPayload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
                + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
                + this.EncodePayloadPair("propPath", pickProp)
                + this.EncodePayloadPair("extra.hasPointer", "1");
            this.DispatchCommand("viewport_eyedropper_pick", pickPayload);
            return;
        }
        if (e.Button == 0) {
            string snapCmd = this.HitTestOrientationCubeAxis(e.NormalizedX, e.NormalizedY);
            if (snapCmd.Length > 0) {
                this.DispatchCommand(snapCmd, "");
                return;
            }
        }
        if (e.Button == 1) {
            this._viewportRightDown = true;
        }
        if (e.Button == 0) {
            this._sceneViewportLeftDown = true;
            this._sceneViewportTilemapPress = this._tmEnabled && this._tmHasTilemap &&
                !this._tilemapPreviewLocked && !this._spacePanHeld;
        }
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("button", EditorMath.IntToStr(e.Button))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("extra.clickCount", EditorMath.IntToStr(e.ClickCount))
            + this.EncodePayloadPair("extra.spacePan", this._spacePanHeld ? "1" : "0")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_pointer_down", payload);
    }

    internal void EndSceneTilemapPointerAtBoundary() {
        if (!this._sceneViewportTilemapPress) { return; }
        this._sceneViewportTilemapPress = false;
        this._sceneViewportLeftDown = false;
        // Do not synthesize a sample on the last pixel of the surface. The
        // native stroke finalizer commits at its last valid sample.
        string payload = this.EncodePayloadPair("pointerX", "-1")
            + this.EncodePayloadPair("pointerY", "-1")
            + this.EncodePayloadPair("extra.leftHeld", "0")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_pointer_move", payload);
        this.SceneViewport.EndPointerCapture();
    }

    public void OnViewportPointerMove(ViewportInputEventArgs e) {
        if (this._sceneViewportTilemapPress &&
            (e.LocalX < 0.0f || e.LocalY < 0.0f ||
             e.LocalX >= this.SceneViewport.ActualWidth || e.LocalY >= this.SceneViewport.ActualHeight)) {
            this.EndSceneTilemapPointerAtBoundary();
            return;
        }
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("extra.leftHeld", this._sceneViewportLeftDown ? "1" : "0")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_pointer_move", payload);
    }

    public void OnViewportPointerUp(ViewportInputEventArgs e) {
        if (e.Button == 0) {
            this._sceneViewportLeftDown = false;
            this._sceneViewportTilemapPress = false;
        }
        if (e.Button == 1) {
            this._viewportRightDown = false;
            if (this._flyKeysMask != 0) {
                this._flyKeysMask = 0;
                this.DispatchCommand("viewport_fly_state", this.EncodePayloadPair("modifiers", "0"));
            }
        }
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("button", EditorMath.IntToStr(e.Button))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_pointer_up", payload);
    }

    public void OnViewportWheel(ViewportInputEventArgs e) {
        if (e == null) { return; }
        float d = e.WheelDelta;
        if (Math.Absf(d) >= 20.0f) {
            d = d / 120.0f;
        }
        float dx = e.WheelDeltaX;
        if (Math.Absf(dx) >= 20.0f) {
            dx = dx / 120.0f;
        }
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("wheelDelta", this.FloatToStr(d))
            + this.EncodePayloadPair("extra.wheelDeltaX", this.FloatToStr(dx))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("extra.fromUi", "1")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_wheel", payload);
    }

    internal int KeyCodeToAeroInt(KeyCode key) {
        if (key == KeyCode.Tab) { return 1; }
        if (key == KeyCode.Enter) { return 2; }
        if (key == KeyCode.Space) { return 3; }
        if (key == KeyCode.Escape) { return 4; }
        if (key == KeyCode.Backspace) { return 5; }
        if (key == KeyCode.Delete) { return 6; }
        if (key == KeyCode.Left) { return 7; }
        if (key == KeyCode.Right) { return 8; }
        if (key == KeyCode.Up) { return 9; }
        if (key == KeyCode.Down) { return 10; }
        if (key == KeyCode.Home) { return 11; }
        if (key == KeyCode.End) { return 12; }
        if (key == KeyCode.PageUp) { return 13; }
        if (key == KeyCode.PageDown) { return 14; }
        if (key == KeyCode.A) { return 15; }
        if (key == KeyCode.B) { return 16; }
        if (key == KeyCode.C) { return 17; }
        if (key == KeyCode.D) { return 18; }
        if (key == KeyCode.E) { return 19; }
        if (key == KeyCode.F) { return 20; }
        if (key == KeyCode.G) { return 21; }
        if (key == KeyCode.H) { return 22; }
        if (key == KeyCode.I) { return 23; }
        if (key == KeyCode.J) { return 24; }
        if (key == KeyCode.K) { return 25; }
        if (key == KeyCode.L) { return 26; }
        if (key == KeyCode.M) { return 27; }
        if (key == KeyCode.N) { return 28; }
        if (key == KeyCode.O) { return 29; }
        if (key == KeyCode.P) { return 30; }
        if (key == KeyCode.Q) { return 31; }
        if (key == KeyCode.R) { return 32; }
        if (key == KeyCode.S) { return 33; }
        if (key == KeyCode.T) { return 34; }
        if (key == KeyCode.U) { return 35; }
        if (key == KeyCode.V) { return 36; }
        if (key == KeyCode.W) { return 37; }
        if (key == KeyCode.X) { return 38; }
        if (key == KeyCode.Y) { return 39; }
        if (key == KeyCode.Z) { return 40; }
        if (key == KeyCode.D0) { return 41; }
        if (key == KeyCode.D1) { return 42; }
        if (key == KeyCode.D2) { return 43; }
        if (key == KeyCode.D3) { return 44; }
        if (key == KeyCode.D4) { return 45; }
        if (key == KeyCode.D5) { return 46; }
        if (key == KeyCode.D6) { return 47; }
        if (key == KeyCode.D7) { return 48; }
        if (key == KeyCode.D8) { return 49; }
        if (key == KeyCode.D9) { return 50; }
        if (key == KeyCode.F1) { return 51; }
        if (key == KeyCode.F2) { return 52; }
        if (key == KeyCode.F3) { return 53; }
        if (key == KeyCode.F4) { return 54; }
        if (key == KeyCode.F5) { return 55; }
        if (key == KeyCode.F6) { return 56; }
        if (key == KeyCode.F7) { return 57; }
        if (key == KeyCode.F8) { return 58; }
        if (key == KeyCode.F9) { return 59; }
        if (key == KeyCode.F10) { return 60; }
        if (key == KeyCode.F11) { return 61; }
        if (key == KeyCode.F12) { return 62; }
        return 0;
    }

    private string MapKeyToGameAction(KeyCode key) {
        if (key == KeyCode.W || key == KeyCode.Up) { return "MoveUp"; }
        if (key == KeyCode.S || key == KeyCode.Down) { return "MoveDown"; }
        if (key == KeyCode.A || key == KeyCode.Left) { return "MoveLeft"; }
        if (key == KeyCode.D || key == KeyCode.Right) { return "MoveRight"; }
        if (key == KeyCode.Space) { return "Jump"; }
        return "";
    }

    public void OnGameViewportKey(KeyEventArgs e, bool isDown) {
        if (e.Key == KeyCode.F8 && isDown && this._inPlacePlayExternal && !this._xamlInlinePreviewOn) {
            this.DispatchCommand("eject_camera", "");
            e.Handled = true;
            return;
        }
        int kc = this.KeyCodeToAeroInt(e.Key);
        string act = this.MapKeyToGameAction(e.Key);
        if (kc == 0 && act.Length == 0) { return; }
        string payload = this.EncodePayloadPair("keyCode", EditorMath.IntToStr(kc))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("inputAction", act);
        this.DispatchCommand(isDown ? "game_input_down" : "game_input_up", payload);
        e.Handled = true;
    }

    public void OnViewportKeyDown(KeyEventArgs e) {
        if (this.IsTextInputFocused()) { return; }
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        int aeroKey = this.KeyCodeToAeroInt(e.Key);
        if (this._viewportRightDown) {
            string flyAct = this.MatchKeybindingAction(aeroKey, 0, "viewport_fly");
            if (flyAct.Length > 0) {
                int bit = 0;
                if (flyAct == "viewport.fly_forward") { bit = 1; }
                else if (flyAct == "viewport.fly_backward") { bit = 2; }
                else if (flyAct == "viewport.fly_left") { bit = 4; }
                else if (flyAct == "viewport.fly_right") { bit = 8; }
                else if (flyAct == "viewport.fly_up") { bit = 16; }
                else if (flyAct == "viewport.fly_down") { bit = 32; }
                if (bit > 0) {
                    if ((this._flyKeysMask / bit) % 2 == 0) {
                        this._flyKeysMask = this._flyKeysMask + bit;
                    }
                    string flyPayload = this.EncodePayloadPair("modifiers", EditorMath.IntToStr(this._flyKeysMask))
                        + this.EncodePayloadPair("extra.shift", shift ? "1" : "0");
                    this.DispatchCommand("viewport_fly_state", flyPayload);
                    e.Handled = true;
                    return;
                }
            }
        }
        string act = this.MatchKeybindingAction(aeroKey, e.Modifiers, "viewport");
        if (act.Length > 0 && this.DispatchMatchedKeyAction(act)) {
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Space) {
            this._spacePanHeld = true;
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.T && e.Modifiers == 0) {
            this._vpRect2DToolActive = true;
            this._vpTilemapPaintActive = false;
            this._selectToolOnly = false;
            this.DispatchCommand("gizmo_rect2d", "");
            this.SyncViewportContextBarAndRail();
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.B && e.Modifiers == 0 && this._tmHasTilemap &&
            !this._tilemapPreviewLocked && !this._viewportRightDown) {
            this._vpTilemapPaintActive = true;
            this._tmEnabled = true;
            if (this.MainDock != null) { this.MainDock.ActivatePane("inspector"); }
            this.DispatchCommand("tilemap_mode_brush", "");
            this.SyncTilemapPaletteToolbarBrushes();
            this.SyncViewportContextBarAndRail();
            e.Handled = true;
            return;
        }
        if (this._tmEnabled && this._tmHasTilemap && !this._tilemapPreviewLocked && e.Modifiers == 0) {
            if (e.Key == KeyCode.R) {
                if (this._tmMode == 11 && this._tmSelHasCell) {
                    this.DispatchCommand("tilemap_edit_selected_cell", this.EncodePayloadPair("extra.op", "rotate_90"));
                } else {
                    this.DispatchCommand("tilemap_rotate_90", "");
                }
                e.Handled = true; return;
            }
            if (e.Key == KeyCode.X) {
                if (this._tmMode == 11 && this._tmSelHasCell) {
                    this.DispatchCommand("tilemap_edit_selected_cell", this.EncodePayloadPair("extra.op", "flip_h"));
                } else {
                    this.DispatchCommand("tilemap_flip_h", "");
                }
                e.Handled = true; return;
            }
            if (e.Key == KeyCode.Y) {
                if (this._tmMode == 11 && this._tmSelHasCell) {
                    this.DispatchCommand("tilemap_edit_selected_cell", this.EncodePayloadPair("extra.op", "flip_v"));
                } else {
                    this.DispatchCommand("tilemap_flip_v", "");
                }
                e.Handled = true; return;
            }
            if (e.Key == KeyCode.PageUp) { this.DispatchCommand("tilemap_elev_up", ""); e.Handled = true; return; }
            if (e.Key == KeyCode.PageDown) { this.DispatchCommand("tilemap_elev_down", ""); e.Handled = true; return; }
        }
        if (e.Key == KeyCode.Up) { this.DispatchCommand("cam_fly_fwd", ""); e.Handled = true; return; }
        if (e.Key == KeyCode.Down) { this.DispatchCommand("cam_fly_back", ""); e.Handled = true; return; }
        if (e.Key == KeyCode.Left) { this.DispatchCommand("cam_fly_left", ""); e.Handled = true; return; }
        if (e.Key == KeyCode.Right) { this.DispatchCommand("cam_fly_right", ""); e.Handled = true; return; }
    }

    public void OnViewportKeyUp(KeyEventArgs e) {
        if (e.Key == KeyCode.Space) {
            this._spacePanHeld = false;
        }
        int aeroKey = this.KeyCodeToAeroInt(e.Key);
        if (aeroKey <= 0) { return; }
        string flyAct = this.MatchKeybindingAction(aeroKey, 0, "viewport_fly");
        if (flyAct.Length == 0) { return; }
        int bit = 0;
        if (flyAct == "viewport.fly_forward") { bit = 1; }
        else if (flyAct == "viewport.fly_backward") { bit = 2; }
        else if (flyAct == "viewport.fly_left") { bit = 4; }
        else if (flyAct == "viewport.fly_right") { bit = 8; }
        else if (flyAct == "viewport.fly_up") { bit = 16; }
        else if (flyAct == "viewport.fly_down") { bit = 32; }
        if (bit > 0 && (this._flyKeysMask / bit) % 2 == 1) {
            this._flyKeysMask = this._flyKeysMask - bit;
            bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
            string flyPayload = this.EncodePayloadPair("modifiers", EditorMath.IntToStr(this._flyKeysMask))
                + this.EncodePayloadPair("extra.shift", shift ? "1" : "0");
            this.DispatchCommand("viewport_fly_state", flyPayload);
        }
    }

    public void HostSetGizmoToolbarState(int mode, bool snapEnabled) {
        bool nextRect2D = (mode == 3);
        if (this._gizmoToolbarSynced && mode == this._activeToolbarGizmoMode &&
            snapEnabled == this._activeToolbarSnap && nextRect2D == this._vpRect2DToolActive) {
            return;
        }
        this._gizmoToolbarSynced = true;
        this._activeToolbarGizmoMode = mode;
        this._activeToolbarSnap = snapEnabled;
        this._vpRect2DToolActive = nextRect2D;
        this.SyncToolbarDynamicThemeBrushes();
    }

    private string FormatSnapStepSummary() {
        int sTenths = EditorMath.RoundToInt(this._snapTranslateStep * 100.0f);
        string sLbl = EditorMath.IntToStr(sTenths / 100) + "." + EditorMath.IntToStr((sTenths % 100) / 10);
        if (sTenths % 10 != 0) { sLbl = sLbl + EditorMath.IntToStr(sTenths % 10); }
        return sLbl;
    }

    internal void OpenViewportSnapMenu() {
        var self = this;
        if (this._vpSnapContextMenu != null && this._vpSnapContextMenu.IsOpen) {
            this._vpSnapContextMenu.IsOpen = false;
            return;
        }
        if (this._vpSnapContextMenu != null) {
            this._vpSnapContextMenu.IsOpen = false;
            this._vpSnapContextMenu.DisposeSubtree();
            this._vpSnapContextMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        var miGridSnap = this.MakeStudioMenuItem("snap", this.LocText("MenuToggleSnap", "Grid Snap"), this.FormatKeybindingGesture("viewport.toggle_snap", "G"), true, this._activeToolbarSnap, this._activeToolbarSnap ? "Theme.AccentHover" : "Theme.TextMuted");
        miGridSnap.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("gizmo_toggle_snap", ""); };
        cm.AddItem(miGridSnap);

        var miSurfSnap = this.MakeStudioMenuItem("surface_snap", this.LocText("TipSurfaceSnap", "Surface Snap"), "V", true, this._surfaceSnapEnabled, this._surfaceSnapEnabled ? "Theme.AccentHover" : "Theme.TextMuted");
        miSurfSnap.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("gizmo_toggle_surface_snap", ""); };
        cm.AddItem(miSurfSnap);

        var miSnapDown = this.MakeStudioMenuItem("arrow_down", this.LocText("MenuSnapToSurface", "Snap to Surface Below"), "", false, false, "Theme.TextSecondary");
        miSnapDown.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("snap_selected_to_surface", ""); };
        cm.AddItem(miSnapDown);

        cm.AddItem(this.MakeStudioMenuSeparator());

        float[] trSteps = new float[4];
        trSteps[0] = 0.25f; trSteps[1] = 0.5f; trSteps[2] = 1.0f; trSteps[3] = 2.0f;
        float[] rotSteps = new float[4];
        rotSteps[0] = 5.0f; rotSteps[1] = 15.0f; rotSteps[2] = 30.0f; rotSteps[3] = 45.0f;
        float[] scSteps = new float[4];
        scSteps[0] = 0.1f; scSteps[1] = 0.25f; scSteps[2] = 0.5f; scSteps[3] = 1.0f;
        string[] stepLabels = new string[4];
        stepLabels[0] = "Fine (0.25m · 5° · 0.1x)";
        stepLabels[1] = "Default (0.5m · 15° · 0.25x)";
        stepLabels[2] = "Grid 1m (1.0m · 30° · 0.5x)";
        stepLabels[3] = "Coarse (2.0m · 45° · 1.0x)";

        for (int si = 0; si < 4; si += 1) {
            float capTr = trSteps[si];
            float capRot = rotSteps[si];
            float capSc = scSteps[si];
            bool stepActive = Math.Absf(this._snapTranslateStep - capTr) < 0.05f;
            var miStep = this.MakeStudioMenuItem("sliders", stepLabels[si], "", true, stepActive, stepActive ? "Theme.AccentHover" : "Theme.TextMuted");
            miStep.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.snapTranslateStep", self.FloatToStr(capTr)) +
                             self.EncodePayloadPair("extra.snapRotateStep", self.FloatToStr(capRot)) +
                             self.EncodePayloadPair("extra.snapScaleStep", self.FloatToStr(capSc));
                self.DispatchCommand("set_snap_steps", enc);
            };
            cm.AddItem(miStep);
        }

        this._vpSnapContextMenu = cm;
        cm.PlacementTarget = this._btnVpGizmoSnap != null ? this._btnVpGizmoSnap : this._btnVpSnapStep;
        cm.IsOpen = true;
    }

    internal void OpenViewportShadingMenu() {
        var self = this;
        if (this._vpShadingContextMenu != null && this._vpShadingContextMenu.IsOpen) {
            this._vpShadingContextMenu.IsOpen = false;
            return;
        }
        if (this._vpShadingContextMenu != null) {
            this._vpShadingContextMenu.IsOpen = false;
            this._vpShadingContextMenu.DisposeSubtree();
            this._vpShadingContextMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        string[] labels = new string[5];
        labels[0] = this.LocText("ShadeLit", "Lit");
        labels[1] = this.LocText("ShadeUnlit", "Unlit");
        labels[2] = this.LocText("ShadeWireframe", "Wireframe");
        labels[3] = this.LocText("ShadeNormals", "Normals");
        labels[4] = this.LocText("ShadeEntityId", "Entity ID");
        string[] cmds = new string[5];
        cmds[0] = "shading_lit";
        cmds[1] = "shading_unlit";
        cmds[2] = "shading_wireframe";
        cmds[3] = "shading_normals";
        cmds[4] = "shading_entity_id";

        for (int mi = 0; mi < 5; mi += 1) {
            string capCmd = cmds[mi];
            bool act = (this._shadingMode == mi);
            var item = this.MakeStudioMenuItem("shading", labels[mi], "", true, act, act ? "Theme.AccentHover" : "Theme.TextMuted");
            item.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand(capCmd, ""); };
            cm.AddItem(item);
        }

        this._vpShadingContextMenu = cm;
        cm.PlacementTarget = this._btnVpShading;
        cm.IsOpen = true;
    }

    internal void OpenViewportGizmosMenu() {
        var self = this;
        if (this._vpGizmosContextMenu != null && this._vpGizmosContextMenu.IsOpen) {
            this._vpGizmosContextMenu.IsOpen = false;
            return;
        }
        if (this._vpGizmosContextMenu != null) {
            this._vpGizmosContextMenu.IsOpen = false;
            this._vpGizmosContextMenu.DisposeSubtree();
            this._vpGizmosContextMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        var miGrid = this.MakeStudioMenuItem("grid", this.LocText("MenuToggleGrid", "World Grid"), this.FormatKeybindingGesture("viewport.toggle_grid", "Ctrl+G"), true, this._vpGridOn, this._vpGridOn ? "Theme.AccentHover" : "Theme.TextMuted");
        miGrid.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_grid", ""); };
        cm.AddItem(miGrid);

        cm.AddItem(this.MakeStudioMenuSeparator());

        var miCol2d = this.MakeStudioMenuItem("collider_2d", this.LocText("TipColliders2D", "2D Colliders"), "", true, this._vpColliders2DOn, this._vpColliders2DOn ? "Theme.Success" : "Theme.TextMuted");
        miCol2d.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_2d_colliders", ""); };
        cm.AddItem(miCol2d);

        var miColAll = this.MakeStudioMenuItem("collider", this.LocText("TipCollidersAll", "3D & 2D Collider Wireframes"), "", true, this._vpCollidersAllOn, this._vpCollidersAllOn ? "Theme.Success" : "Theme.TextMuted");
        miColAll.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_collider_gizmos", ""); };
        cm.AddItem(miColAll);

        var miCam = this.MakeStudioMenuItem("camera", this.LocText("TipCamGizmos", "Camera Gizmos"), "", true, this._vpCamGizmosOn, this._vpCamGizmosOn ? "Theme.Info" : "Theme.TextMuted");
        miCam.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_camera_gizmos", ""); };
        cm.AddItem(miCam);

        var miLight = this.MakeStudioMenuItem("light", this.LocText("TipLightGizmos", "Light Gizmos"), "", true, this._vpLightGizmosOn, this._vpLightGizmosOn ? "Theme.Warning" : "Theme.TextMuted");
        miLight.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_light_gizmos", ""); };
        cm.AddItem(miLight);

        string navLbl = this.LocText("MenuToggleNavMeshGizmos", "NavMesh Wireframe");
        if (this._vpNavMeshCells > 0) {
            navLbl = navLbl + " (" + EditorMath.IntToStr(this._vpNavMeshCells) + ")";
        }
        var miNav = this.MakeStudioMenuItem("mesh", navLbl, "", true, this._vpNavMeshGizmosOn, this._vpNavMeshGizmosOn ? "Theme.AccentHover" : "Theme.TextMuted");
        miNav.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_navmesh_gizmos", ""); };
        cm.AddItem(miNav);

        cm.AddItem(this.MakeStudioMenuSeparator());

        var miBakeNav = this.MakeStudioMenuItem("bolt", this.LocText("MenuBakeNavMesh3D", "Bake 3D NavMesh"), "", false, false, "Theme.Success");
        miBakeNav.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("bake_navmesh_3d", ""); };
        cm.AddItem(miBakeNav);

        this._vpGizmosContextMenu = cm;
        cm.PlacementTarget = this._btnVpGizmosMenu;
        cm.IsOpen = true;
    }

    internal void OpenViewportCameraMenu() {
        var self = this;
        if (this._vpCamContextMenu != null && this._vpCamContextMenu.IsOpen) {
            this._vpCamContextMenu.IsOpen = false;
            return;
        }
        if (this._vpCamContextMenu != null) {
            this._vpCamContextMenu.IsOpen = false;
            this._vpCamContextMenu.DisposeSubtree();
            this._vpCamContextMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        string projLbl = this._vpIs2DMode
            ? this.LocText("MenuSwitchTo3DPersp", "Switch to 3D Perspective")
            : this.LocText("MenuSwitchTo2DOrtho", "Switch to 2D Orthographic");
        var miProj = this.MakeStudioMenuItem("scene", projLbl, "", false, false, "Theme.AccentHover");
        miProj.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_2d_3d", ""); };
        cm.AddItem(miProj);

        var miAlignCam = this.MakeStudioMenuItem("camera", this.LocText("MenuAlignCameraToView", "Align Selected Camera to View"), "", false, false, "Theme.Info");
        miAlignCam.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("align_camera_with_view", ""); };
        cm.AddItem(miAlignCam);

        var miFocus = this.MakeStudioMenuItem("fit_view", this.LocText("MenuFocusSelected", "Focus Selected"), this.FormatKeybindingGesture("viewport.focus", "F"), false, false, "Theme.TextSecondary");
        miFocus.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("focus_selected", ""); };
        cm.AddItem(miFocus);

        var miFrame = this.MakeStudioMenuItem("zoom_fit", this.LocText("MenuFrameAll", "Frame All"), "", false, false, "Theme.TextSecondary");
        miFrame.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("frame_all", ""); };
        cm.AddItem(miFrame);

        cm.AddItem(this.MakeStudioMenuSeparator());

        float[] speeds = new float[4];
        speeds[0] = 4.0f; speeds[1] = 8.0f; speeds[2] = 16.0f; speeds[3] = 32.0f;
        string[] speedLabels = new string[4];
        speedLabels[0] = this.LocText("MenuFlySpeedSlow", "Fly Speed: Slow (4.0)");
        speedLabels[1] = this.LocText("MenuFlySpeedNormal", "Fly Speed: Normal (8.0)");
        speedLabels[2] = this.LocText("MenuFlySpeedFast", "Fly Speed: Fast (16.0)");
        speedLabels[3] = this.LocText("MenuFlySpeedTurbo", "Fly Speed: Turbo (32.0)");
        for (int fi = 0; fi < 4; fi += 1) {
            float capSpd = speeds[fi];
            bool spdAct = Math.Absf(this._flySpeed - capSpd) < 0.5f;
            var miSpd = this.MakeStudioMenuItem("speed", speedLabels[fi], "", true, spdAct, spdAct ? "Theme.AccentHover" : "Theme.TextMuted");
            miSpd.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("set_fly_speed", self.EncodePayloadPair("floatVal", self.FloatToStr(capSpd)));
            };
            cm.AddItem(miSpd);
        }
        var miResetSpd = this.MakeStudioMenuItem("reset", this.LocText("MenuResetFlySpeed", "Reset Fly Speed (8 m/s)"), "", false, false, "Theme.AccentHover");
        miResetSpd.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("reset_fly_speed", self.EncodePayloadPair("floatVal", "8.0"));
        };
        cm.AddItem(miResetSpd);

        cm.AddItem(this.MakeStudioMenuSeparator());

        string[] presets = new string[3];
        presets[0] = "UnityUe"; presets[1] = "Godot"; presets[2] = "Blender";
        string[] presetLabels = new string[3];
        presetLabels[0] = this.LocText("MenuKeymapUnityUe", "Keymap: Unity / Unreal");
        presetLabels[1] = this.LocText("MenuKeymapGodot", "Keymap: Godot");
        presetLabels[2] = this.LocText("MenuKeymapBlender", "Keymap: Blender");
        for (int ki = 0; ki < 3; ki += 1) {
            string capP = presets[ki];
            bool pAct = (this._activeKeybindingPreset == capP);
            var miKb = this.MakeStudioMenuItem("keyboard", presetLabels[ki], "", true, pAct, pAct ? "Theme.AccentHover" : "Theme.TextMuted");
            miKb.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset(capP); };
            cm.AddItem(miKb);
        }

        this._vpCamContextMenu = cm;
        cm.PlacementTarget = this._btnVpCamMenu;
        cm.IsOpen = true;
    }

    public void SyncViewportContextBarAndRail() {
        bool selOn = this._selectToolOnly && !this._vpRect2DToolActive;
        bool moveOn = !this._selectToolOnly && !this._vpRect2DToolActive && this._activeToolbarGizmoMode == 0;
        bool rotOn = !this._selectToolOnly && !this._vpRect2DToolActive && this._activeToolbarGizmoMode == 1;
        bool scaleOn = !this._selectToolOnly && !this._vpRect2DToolActive && this._activeToolbarGizmoMode == 2;
        bool rectOn = this._vpRect2DToolActive;
        bool snapOn = this._activeToolbarSnap;

        if (this._btnVpMode2D != null) {
            this.StyleRestrainedTogglePill(this._btnVpMode2D, this._vpIs2DMode, true);
        }
        if (this._btnVpMode3D != null) {
            this.StyleRestrainedTogglePill(this._btnVpMode3D, !this._vpIs2DMode, true);
        }
        if (this._btnVpCamMenu != null) {
            this.SetIconDropdownButtonContent(this._btnVpCamMenu, "camera", this._vpIs2DMode ? "Cam: 2D" : "Cam: 3D", "Theme.TextSecondary", "Theme.TextSecondary");
        }

        if (this._btnRailSelect != null) { this.ApplyFlatIconToggleVisual(this._btnRailSelect, "cursor_select", selOn, 13.0f); }
        if (this._btnRailMove != null) { this.ApplyFlatIconToggleVisual(this._btnRailMove, "move", moveOn, 13.0f); }
        if (this._btnRailRotate != null) { this.ApplyFlatIconToggleVisual(this._btnRailRotate, "rotate", rotOn, 13.0f); }
        if (this._btnRailScale != null) { this.ApplyFlatIconToggleVisual(this._btnRailScale, "scale", scaleOn, 13.0f); }
        if (this._btnRailRect2D != null) {
            this._btnRailRect2D.Visibility = (this._vpIs2DMode || this._capScene2D) ? Visibility.Visible : Visibility.Collapsed;
            this.ApplyFlatIconToggleVisual(this._btnRailRect2D, "gizmo_rect", rectOn, 13.0f);
        }

        if (this._btnRailTilemapPaint != null) {
            this._btnRailTilemapPaint.Visibility = this._tmHasTilemap && !this._tilemapPreviewLocked
                ? Visibility.Visible : Visibility.Collapsed;
            bool tmAct = this._tmHasTilemap && this._vpTilemapPaintActive;
            this.ApplyFlatIconToggleVisualWithColor(this._btnRailTilemapPaint, "brush", tmAct, "Theme.TextOnAccent", "Theme.Success", 13.0f);
        }

        if (this._btnVpGizmoSnap != null) {
            string snapLbl = this.LocText("BtnSnapShort", "Snap") + " · " + this.FormatSnapStepSummary();
            this.BindThemeBackground(this._btnVpGizmoSnap, snapOn ? "Theme.Accent" : "Theme.Transparent");
            string sFg = snapOn ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            string sIc = snapOn ? "Theme.TextOnAccent" : (this._surfaceSnapEnabled ? "Theme.AccentHover" : "Theme.TextMuted");
            this.SetIconChipContent(this._btnVpGizmoSnap, this._surfaceSnapEnabled ? "surface_snap" : "snap", snapLbl, sIc, sFg, 11.0f);
        }
        if (this._btnVpSnapStep != null) {
            this.SetPureIconButtonContent(this._btnVpSnapStep, "chevron_down", "Theme.TextMuted", 8.5f);
        }
        if (this._btnVpGizmosMenu != null) {
            bool anyGizmo = this._vpGridOn || this._vpColliders2DOn || this._vpCollidersAllOn || this._vpCamGizmosOn || this._vpLightGizmosOn || this._vpNavMeshGizmosOn;
            this.SetIconDropdownButtonContent(
                this._btnVpGizmosMenu,
                "grid",
                this.LocText("BtnGizmos", "Gizmos"),
                anyGizmo ? "Theme.AccentHover" : "Theme.TextMuted",
                anyGizmo ? "Theme.TextPrimary" : "Theme.TextSecondary");
        }
    }

    private void UpdateViewportToolbarDynamicText() {
        if (this._btnVpGizmoSnap != null) {
            string snapLbl = this.LocText("BtnSnapShort", "Snap") + " · " + this.FormatSnapStepSummary();
            bool snapOn = this._activeToolbarSnap;
            string sFg = snapOn ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            string sIc = snapOn ? "Theme.TextOnAccent" : (this._surfaceSnapEnabled ? "Theme.AccentHover" : "Theme.TextMuted");
            this.SetIconChipContent(this._btnVpGizmoSnap, this._surfaceSnapEnabled ? "surface_snap" : "snap", snapLbl, sIc, sFg, 11.0f);
        }
        if (this._btnVpSnapStep != null) {
            this.SetPureIconButtonContent(this._btnVpSnapStep, "chevron_down", "Theme.TextMuted", 8.5f);
            this._btnVpSnapStep.SetToolTip(this.LocText("TipSnapStep", "Snap Step & Surface Snap Options"));
        }
        if (this._btnVpFlySpeed != null) {
            int fTenths = EditorMath.RoundToInt(this._flySpeed * 10.0f);
            string fLbl = EditorMath.IntToStr(fTenths / 10) + "." + EditorMath.IntToStr(fTenths % 10);
            this.SetIconChipContent(this._btnVpFlySpeed, "speed", fLbl, "Theme.TextMuted", "Theme.TextSecondary", 11.0f);
            this._btnVpFlySpeed.SetToolTip(this.LocText("TipFlySpeed", "Viewport Fly Speed (RMB + Wheel to Adjust, Click to Reset)"));
        }
        if (this._btnVpKeymap != null) {
            string pShort = "Unity";
            if (this._activeKeybindingPreset == "Godot") { pShort = "Godot"; }
            else if (this._activeKeybindingPreset == "Blender") { pShort = "Blender"; }
            this.SetIconChipContent(this._btnVpKeymap, "keyboard", pShort, "Theme.TextMuted", "Theme.TextSecondary", 11.5f);
            this._btnVpKeymap.SetToolTip(this.LocText("TipKeymap", "Cycle Keybinding Preset (Unity/UE, Godot, Blender)"));
        }
        if (this._btnVpCamMenu != null) {
            string camLbl = this._vpIs2DMode
                ? this.LocText("BtnCam2D", "Cam: 2D")
                : this.LocText("BtnCam3D", "Cam: 3D");
            this.SetIconDropdownButtonContent(this._btnVpCamMenu, "camera", camLbl, "Theme.TextSecondary", "Theme.TextSecondary");
        }
        if (this._btnVpGizmosMenu != null) {
            bool anyGizmo = this._vpGridOn || this._vpColliders2DOn || this._vpCollidersAllOn || this._vpCamGizmosOn || this._vpLightGizmosOn || this._vpNavMeshGizmosOn;
            this.SetIconDropdownButtonContent(
                this._btnVpGizmosMenu,
                "grid",
                this.LocText("BtnGizmos", "Gizmos"),
                anyGizmo ? "Theme.AccentHover" : "Theme.TextMuted",
                anyGizmo ? "Theme.TextPrimary" : "Theme.TextSecondary");
        }
    }

    public void HostSetNavMeshGizmoState(bool enabled, int walkableCells) {
        this._vpNavMeshGizmosOn = enabled;
        this._vpNavMeshCells = walkableCells >= 0 ? walkableCells : 0;
        this.SyncViewportContextBarAndRail();
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    internal void ApplyLocalizedViewportUi() {
        if (this._vpGizmosContextMenu != null) {
            this._vpGizmosContextMenu.IsOpen = false;
            this._vpGizmosContextMenu.DisposeSubtree();
            this._vpGizmosContextMenu = null;
        }
        if (this._vpCamContextMenu != null) {
            this._vpCamContextMenu.IsOpen = false;
            this._vpCamContextMenu.DisposeSubtree();
            this._vpCamContextMenu = null;
        }
        if (this._vpShadingContextMenu != null) {
            this._vpShadingContextMenu.IsOpen = false;
            this._vpShadingContextMenu.DisposeSubtree();
            this._vpShadingContextMenu = null;
        }
        if (this._vpSnapContextMenu != null) {
            this._vpSnapContextMenu.IsOpen = false;
            this._vpSnapContextMenu.DisposeSubtree();
            this._vpSnapContextMenu = null;
        }
        if (this._btnVpShading != null) {
            string sKey = "ShadeLit";
            string sFb = "Lit";
            string iconTok = "Theme.AccentHover";
            if (this._shadingMode == 1) { sKey = "ShadeUnlit"; sFb = "Unlit"; iconTok = "Theme.TextSecondary"; }
            else if (this._shadingMode == 2) { sKey = "ShadeWireframe"; sFb = "Wireframe"; iconTok = "Theme.Purple"; }
            else if (this._shadingMode == 3) { sKey = "ShadeNormals"; sFb = "Normals"; iconTok = "Theme.Success"; }
            else if (this._shadingMode == 4) { sKey = "ShadeEntityId"; sFb = "Entity ID"; iconTok = "Theme.Warning"; }
            this.SetIconDropdownButtonContent(this._btnVpShading, "shading", this.LocText(sKey, sFb), iconTok, "Theme.TextPrimary");
            this._btnVpShading.SetToolTip(this.LocText("TipVpShading", "Select Viewport Shading Mode (Lit / Unlit / Wireframe / Normals / Entity ID)"));
        }
        if (this._btnVpGizmosMenu != null) {
            this._btnVpGizmosMenu.SetToolTip(this.LocText("TipVpGizmosMenu", "Scene Viewport Overlays & Gizmos (Grid, Colliders, Cameras, Lights, NavMesh)"));
        }
        if (this._btnVpCamMenu != null) {
            this._btnVpCamMenu.SetToolTip(this.LocText("TipVpCamMenu", "Camera Projection, Align to View, Framing, Fly Speed & Keymap"));
        }
        if (this._btnVpSplitScript != null) {
            this.SetDualIconButtonContent(this._btnVpSplitScript, "script_rs", "BtnSplitRs", "Split .rs", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
            this._btnVpSplitScript.SetToolTip(this.LocText("TipVpSplitScript", "Toggle Companion .rs Script Split"));
        }
        if (this._tilemapDrawerTitleText != null) {
            this._tilemapDrawerTitleText.Text = this.LocText("TilemapBrushesTitle", "Tilemap Brushes");
        }
        this.UpdateViewportToolbarDynamicText();
    }

    public void HostSetViewportToolOptions(
        int pivotMode,
        bool surfaceSnap,
        float snapTrans,
        float snapRot,
        float snapScale,
        float flySpeed,
        bool selectOnly) {
        bool flyChangedWhileRmb = this._viewportRightDown && Math.Absf(flySpeed - this._flySpeed) > 0.02f;
        this._gizmoPivotMode = pivotMode;
        this._surfaceSnapEnabled = surfaceSnap;
        this._snapTranslateStep = snapTrans;
        this._snapRotateStep = snapRot;
        this._snapScaleStep = snapScale;
        this._flySpeed = flySpeed;
        this._selectToolOnly = selectOnly;
        if (flyChangedWhileRmb) {
            int fTenths = EditorMath.RoundToInt(flySpeed * 10.0f);
            string fStr = EditorMath.IntToStr(fTenths / 10) + "." + EditorMath.IntToStr(fTenths % 10);
            string fmt = this.LocText("LocFlySpeedFmt", "Fly Speed: {0} m/s");
            string toastTxt = fmt.Contains("{0}") ? fmt.Replace("{0}", fStr) : (fmt + " " + fStr + " m/s");
            this.HostShowViewportToast(toastTxt);
        }
        if (this._btnVpPivot != null) {
            bool isCenter = (pivotMode == 1);
            this.BindThemeBackground(this._btnVpPivot, isCenter ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = isCenter ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(
                this._btnVpPivot,
                isCenter ? "center" : "pivot",
                isCenter ? "BtnPivotModeCenter" : "BtnPivotModePivot",
                isCenter ? "Center" : "Pivot",
                fgTok,
                fgTok,
                11.5f);
        }
        if (this._btnVpSurfaceSnap != null) {
            this.BindThemeBackground(this._btnVpSurfaceSnap, surfaceSnap ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpSurfaceSnap, "surface_snap", surfaceSnap ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        this.UpdateViewportToolbarDynamicText();
        this.SyncViewportContextBarAndRail();
    }

    public void HostSetViewportMarqueeRect(bool visible, float x0, float y0, float x1, float y1) {
        this._marqueeVisible = visible;
        this._marqueeX0 = x0;
        this._marqueeY0 = y0;
        this._marqueeX1 = x1;
        this._marqueeY1 = y1;
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    public bool IsViewportMarqueeVisible() {
        return this._marqueeVisible;
    }

    internal string AeroKeyIntToDisplayName(int code) {
        if (code == 1) { return "Tab"; }
        if (code == 2) { return "Enter"; }
        if (code == 3) { return "Space"; }
        if (code == 4) { return "Esc"; }
        if (code == 5) { return "Backspace"; }
        if (code == 6) { return "Del"; }
        if (code == 7) { return "Left"; }
        if (code == 8) { return "Right"; }
        if (code == 9) { return "Up"; }
        if (code == 10) { return "Down"; }
        if (code == 11) { return "Home"; }
        if (code == 12) { return "End"; }
        if (code == 13) { return "PageUp"; }
        if (code == 14) { return "PageDown"; }
        if (code >= 15 && code <= 40) {
            string alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
            return alpha.Substring(code - 15, 1);
        }
        if (code >= 41 && code <= 50) {
            string digits = "0123456789";
            return digits.Substring(code - 41, 1);
        }
        if (code >= 51 && code <= 62) {
            return "F" + EditorMath.IntToStr(code - 50);
        }
        return "";
    }

    internal string FormatChordDisplay(int keyCode, int modifiers) {
        string keyName = this.AeroKeyIntToDisplayName(keyCode);
        if (keyName.Length == 0) { return ""; }
        string prefix = "";
        if ((modifiers / 2) % 2 == 1) { prefix = prefix + "Ctrl+"; }
        if ((modifiers / 4) % 2 == 1) { prefix = prefix + "Alt+"; }
        if (modifiers % 2 == 1) { prefix = prefix + "Shift+"; }
        return prefix + keyName;
    }

    internal string FormatKeybindingGesture(string actionId, string fallback) {
        if (this._kbActionIds != null && actionId != null && actionId.Length > 0) {
            for (int i = 0; i < this._kbActionIds.Length; i += 1) {
                if (this._kbActionIds[i] == actionId) {
                    string chordStr = this.FormatChordDisplay(this._kbKeyCodes[i], this._kbModifiers[i]);
                    if (chordStr.Length > 0) {
                        return chordStr;
                    }
                }
            }
        }
        return fallback;
    }

    public string GetViewportContextMenuGesture(string actionId) {
        if (actionId == "viewport.focus") { return this.FormatKeybindingGesture(actionId, "F"); }
        if (actionId == "edit.duplicate") { return this.FormatKeybindingGesture(actionId, "Ctrl+D"); }
        if (actionId == "edit.delete") { return this.FormatKeybindingGesture(actionId, "Del"); }
        if (actionId == "viewport.toggle_snap") { return this.FormatKeybindingGesture(actionId, "G"); }
        if (actionId == "viewport.toggle_grid") { return this.FormatKeybindingGesture(actionId, "Ctrl+G"); }
        if (actionId == "viewport.toggle_space") { return this.FormatKeybindingGesture(actionId, "X"); }
        if (actionId == "viewport.toggle_pivot_mode") { return this.FormatKeybindingGesture(actionId, "Z"); }
        return this.FormatKeybindingGesture(actionId, "");
    }

    private void BuildViewportContextMenu() {
        if (this.ViewportContextMenu == null) {
            this.ViewportContextMenu = new ContextMenu();
        } else {
            this.ViewportContextMenu.ClearItems();
        }
        this.PrepareCleanContextMenu(this.ViewportContextMenu);
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateEmpty", "Create Empty"), "", "create_empty"));
        if (this._capScene3D) {
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
            this.ViewportContextMenu.AddItem(this.MakeActorsAndLighting3DSubmenu());
        }
        if (this._capScene2D) {
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite"));
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemap", "Create 2D Tilemap"), "", "create_tilemap"));
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight2D", "Create 2D Point Light"), "", "create_point_light_2d"));
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateParticle2D", "Create 2D Particle Emitter"), "", "create_particle_2d"));
        }
        if (this._capScene3D || this._capScene2D) {
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
            this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateAudioSource", "Create Audio Source"), "", "create_audio_source"));
        }
        if (this._capScene2D && !this._capScene3D) {
            MenuItem primSub = this.MakeStudioSubmenuItem("mesh", this.LocText("MenuPrimitives3D", "3D Primitives"), "Theme.AccentHover");
            primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
            primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
            primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
            primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
            this.ViewportContextMenu.AddItem(primSub);
        }
        this.ViewportContextMenu.AddItem(new Separator());
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuFocusSelected", "Focus Selected"), this.FormatKeybindingGesture("viewport.focus", "F"), "focus_selected"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuFrameAll", "Frame All"), "", "frame_all"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnDup", "Duplicate"), this.FormatKeybindingGesture("edit.duplicate", "Ctrl+D"), "duplicate_entity"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnDel", "Delete"), this.FormatKeybindingGesture("edit.delete", "Del"), "delete_entity"));
        this.ViewportContextMenu.AddItem(new Separator());
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuSnapToSurface", "Snap to Surface Below"), "", "snap_selected_to_surface"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuToggleSnap", "Toggle Snap"), this.FormatKeybindingGesture("viewport.toggle_snap", "G"), "gizmo_toggle_snap"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuToggleGrid", "Toggle Grid"), this.FormatKeybindingGesture("viewport.toggle_grid", "Ctrl+G"), "toggle_grid"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuToggleGizmoSpace", "Toggle Local / World"), this.FormatKeybindingGesture("viewport.toggle_space", "X"), "toggle_gizmo_space"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuTogglePivotMode", "Toggle Pivot / Center"), this.FormatKeybindingGesture("viewport.toggle_pivot_mode", "Z"), "toggle_gizmo_pivot_mode"));
        this.AppendPluginContextMenuItems(this.ViewportContextMenu, "Viewport", "");
    }

    public void HostOpenViewportContextMenu(float normX, float normY) {
        if (this.ViewportContextMenu == null || this.SceneViewport == null) { return; }
        float vw = this.SceneViewport.ActualWidth > 1.0f ? this.SceneViewport.ActualWidth : 640.0f;
        float vh = this.SceneViewport.ActualHeight > 1.0f ? this.SceneViewport.ActualHeight : 400.0f;
        float rootX = this.SceneViewport.ViewportX + normX * vw;
        float rootY = this.SceneViewport.ViewportY + normY * vh;
        this.ViewportContextMenu.Open(this.SceneViewport, rootX, rootY);
    }

    public bool IsViewportContextMenuOpen() {
        return this.ViewportContextMenu != null && this.ViewportContextMenu.IsOpen;
    }

    public void HostSetSceneViewportOverlayState(bool gridOn, bool colliders2DOn, bool localSpace, bool showCameraPip, string camName) {
        this._localGizmoSpace = localSpace;
        this._vpGridOn = gridOn;
        this._vpColliders2DOn = colliders2DOn;
        if (this._btnVpGrid != null) {
            this.BindThemeBackground(this._btnVpGrid, gridOn ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = gridOn ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetIconChipContent(this._btnVpGrid, "grid", gridOn ? "Grid: ON" : "Grid: OFF", fgTok, fgTok, 11.5f);
        }
        this.SyncViewportContextBarAndRail();
        if (this._btnVpColliders2D != null) {
            this.BindThemeBackground(this._btnVpColliders2D, colliders2DOn ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpColliders2D, "collider_2d", colliders2DOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnVpSpace != null) {
            this.BindThemeBackground(this._btnVpSpace, localSpace ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = localSpace ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(
                this._btnVpSpace,
                localSpace ? "local" : "world",
                localSpace ? "BtnSpaceLocal" : "BtnSpaceWorld",
                localSpace ? "Local" : "World",
                fgTok,
                fgTok,
                11.5f);
        }
        if (this.CameraPipOverlay != null) {
            this.CameraPipOverlay.Visibility = showCameraPip ? Visibility.Visible : Visibility.Collapsed;
            if (showCameraPip && this.CameraPipTitleText != null) {
                string baseLbl = this.LocText("CameraPipTitle", "Camera");
                this.CameraPipTitleText.Text = (camName != null && camName.Length > 0) ? camName : baseLbl;
            }
            if (showCameraPip && this.CameraPipSubtitleText != null && (this._cameraPipSubtitle == null || this._cameraPipSubtitle.Length == 0)) {
                this.CameraPipSubtitleText.Text = this._vpIs2DMode ? "Ortho · 16:9" : "Persp · 16:9";
            }
        }
    }

    public void HostSetCameraPipSubtitle(string text) {
        string clean = text == null ? "" : text.Trim();
        this._cameraPipSubtitle = clean;
        if (this.CameraPipSubtitleText != null) {
            this.CameraPipSubtitleText.Text = clean.Length > 0
                ? clean
                : (this._vpIs2DMode ? "Ortho · 16:9" : "Persp · 16:9");
        }
    }

    public void HostSetSceneViewportExtendedOverlays(int shadingMode, bool collidersAll, bool cameraGizmos, bool lightGizmos, bool showOriCube) {
        this._shadingMode = shadingMode;
        this._oriCubeVisible = showOriCube;
        this._vpCollidersAllOn = collidersAll;
        this._vpCamGizmosOn = cameraGizmos;
        this._vpLightGizmosOn = lightGizmos;
        if (this._btnVpShading != null) {
            string sKey = "ShadeLit";
            string sFb = "Lit";
            string iconTok = "Theme.AccentHover";
            if (shadingMode == 1) { sKey = "ShadeUnlit"; sFb = "Unlit"; iconTok = "Theme.TextSecondary"; }
            else if (shadingMode == 2) { sKey = "ShadeWireframe"; sFb = "Wireframe"; iconTok = "Theme.Purple"; }
            else if (shadingMode == 3) { sKey = "ShadeNormals"; sFb = "Normals"; iconTok = "Theme.Success"; }
            else if (shadingMode == 4) { sKey = "ShadeEntityId"; sFb = "Entity ID"; iconTok = "Theme.Warning"; }
            this.BindThemeBackground(this._btnVpShading, "Theme.BgInput");
            this.SetIconDropdownButtonContent(this._btnVpShading, "shading", this.LocText(sKey, sFb), iconTok, "Theme.TextPrimary");
        }
        if (this._btnVpCollidersAll != null) {
            this.BindThemeBackground(this._btnVpCollidersAll, collidersAll ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpCollidersAll, "collider", collidersAll ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnVpCamGizmos != null) {
            this.BindThemeBackground(this._btnVpCamGizmos, cameraGizmos ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpCamGizmos, "camera", cameraGizmos ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnVpLightGizmos != null) {
            this.BindThemeBackground(this._btnVpLightGizmos, lightGizmos ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpLightGizmos, "light", lightGizmos ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        this.SyncViewportContextBarAndRail();
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    public void HostSetOrientationCubeBasis(
        float r0, float r1, float r2,
        float u0, float u1, float u2,
        float f0, float f1, float f2,
        bool visible) {
        this._oriR0 = r0; this._oriR1 = r1; this._oriR2 = r2;
        this._oriU0 = u0; this._oriU1 = u1; this._oriU2 = u2;
        this._oriF0 = f0; this._oriF1 = f1; this._oriF2 = f2;
        this._oriCubeVisible = visible;
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    private int _hwGizmoUsed;

    public void HostBeginHardwareGizmos() {
        // Repaint updates existing slots: clearing all ten arrays here made
        // each mouse move and tile edit allocate the same grid buffers again.
        this._hwGizmoUsed = 0;
    }

    public void HostAddHardwareGizmoPrim(
        int kind,
        float nx0,
        float ny0,
        float nx1,
        float ny1,
        int a,
        int r,
        int g,
        int b,
        float thickness) {
        int slot = this._hwGizmoUsed;
        if (slot == this._hwGizmoKinds.Length) {
            this._hwGizmoKinds.Push(kind);
            this._hwGizmoX0.Push(nx0);
            this._hwGizmoY0.Push(ny0);
            this._hwGizmoX1.Push(nx1);
            this._hwGizmoY1.Push(ny1);
            this._hwGizmoA.Push(a);
            this._hwGizmoR.Push(r);
            this._hwGizmoG.Push(g);
            this._hwGizmoB.Push(b);
            this._hwGizmoThick.Push(thickness);
        } else {
            this._hwGizmoKinds[slot] = kind;
            this._hwGizmoX0[slot] = nx0;
            this._hwGizmoY0[slot] = ny0;
            this._hwGizmoX1[slot] = nx1;
            this._hwGizmoY1[slot] = ny1;
            this._hwGizmoA[slot] = a;
            this._hwGizmoR[slot] = r;
            this._hwGizmoG[slot] = g;
            this._hwGizmoB[slot] = b;
            this._hwGizmoThick[slot] = thickness;
        }
        this._hwGizmoUsed = slot + 1;
    }

    public void HostCommitHardwareGizmos(string readoutText, float readoutNx, float readoutNy) {
        this._hwGizmoReadout = readoutText == null ? "" : readoutText;
        this._hwGizmoReadoutX = readoutNx;
        this._hwGizmoReadoutY = readoutNy;
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    public int HardwareGizmoPrimCount() {
        return this._hwGizmoUsed;
    }

    public float TestTilemapPolygonHandleCoord(int index, bool horizontal) {
        for (int i = 0; i < this.HardwareGizmoPrimCount(); i += 1) {
            bool normal = this._hwGizmoG[i] == 211 && this._hwGizmoB[i] == 238;
            bool inverted = this._hwGizmoG[i] == 113 && this._hwGizmoB[i] == 113;
            bool active = this._hwGizmoG[i] == 204 && this._hwGizmoB[i] == 21;
            if (this._hwGizmoKinds[i] != 2 || this._hwGizmoA[i] != 255 || this._hwGizmoThick[i] != 1.5f ||
                !(normal || inverted || active)) { continue; }
            if (index == 0) {
                return horizontal ? (this._hwGizmoX0[i] + this._hwGizmoX1[i]) * 0.5f :
                    (this._hwGizmoY0[i] + this._hwGizmoY1[i]) * 0.5f;
            }
            index -= 1;
        }
        return -1.0f;
    }

    public bool IsTilemapDrawerHostedAtWindowRoot() {
        if (this.LayoutRoot == null || this.TilemapBrushesDrawer == null) { return false; }
        UIElement[] ch = this.LayoutRoot.Children();
        for (int i = 0; i < ch.Length; i += 1) {
            if (this.IsSameElement(ch[i], this.TilemapBrushesDrawer)) { return true; }
        }
        return false;
    }

    public float TestSetTilemapDrawerFloatingPos(float x, float y) {
        this._tmPanelFloating = true;
        this._tilemapDrawerExpanded = false;
        this._tilemapDrawerCollapsed = false;
        this._tmDrawerHasCustomPos = true;
        this._tmDrawerPosX = x;
        this._tmDrawerPosY = y;
        this.HostSetTilemapDrawerOpen(this._tmHasTilemap);
        return this._tmDrawerPosX;
    }

    public void HostSetTilemapDrawerFloating(bool floating) {
        this._tmPanelFloating = floating;
        this.HostSetTilemapDrawerOpen(this._tmHasTilemap);
    }

    public void HostSetGizmoDragActive(bool active) {
        this._vpGizmoDragActive = active;
    }

    public void HostInvalidateSceneViewport() {
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateTexture();
        }
    }

    public void RenderOrientationCubeOverlay(DrawingContext dc) {
        if (this.SceneViewport == null) { return; }
        float mvw = this.SceneViewport.ActualWidth > 1.0f ? this.SceneViewport.ActualWidth : 640.0f;
        float mvh = this.SceneViewport.ActualHeight > 1.0f ? this.SceneViewport.ActualHeight : 400.0f;

        if (this._hwGizmoUsed > 0) {
            for (int gi = 0; gi < this._hwGizmoUsed; gi += 1) {
                int gk = this._hwGizmoKinds[gi];
                float x0 = this._hwGizmoX0[gi] * mvw;
                float y0 = this._hwGizmoY0[gi] * mvh;
                float x1 = this._hwGizmoX1[gi] * mvw;
                float y1 = this._hwGizmoY1[gi] * mvh;
                uint gCol = ParseUtil.PackArgb(
                    (uint)this._hwGizmoA[gi],
                    (uint)this._hwGizmoR[gi],
                    (uint)this._hwGizmoG[gi],
                    (uint)this._hwGizmoB[gi]);
                float th = this._hwGizmoThick[gi];
                if (gk == 0) {
                    dc.DrawLine(x0, y0, x1, y1, gCol, th);
                } else if (gk == 1) {
                    dc.DrawLine(x0, y0, x1, y1, gCol, th);
                    float dx = x1 - x0;
                    float dy = y1 - y0;
                    float dLen = Math.Sqrtf(dx * dx + dy * dy);
                    if (dLen > 6.0f) {
                        float ux = dx / dLen;
                        float uy = dy / dLen;
                        float headLen = 9.0f;
                        float headW = 4.5f;
                        float bx = x1 - ux * headLen;
                        float by = y1 - uy * headLen;
                        dc.DrawLine(x1, y1, bx - uy * headW, by + ux * headW, gCol, th + 0.6f);
                        dc.DrawLine(x1, y1, bx + uy * headW, by - ux * headW, gCol, th + 0.6f);
                    }
                    dc.FillEllipse(x1, y1, 3.2f, 3.2f, gCol);
                } else if (gk == 2) {
                    float rx = Math.Minf(x0, x1);
                    float ry = Math.Minf(y0, y1);
                    float rw = Math.Maxf(4.0f, Math.Absf(x1 - x0));
                    float rh = Math.Maxf(4.0f, Math.Absf(y1 - y0));
                    dc.FillRect(rx, ry, rw, rh, gCol);
                    uint bdr = ParseUtil.PackArgb(235u, 255u, 255u, 255u);
                    dc.StrokeRect(rx, ry, rw, rh, bdr, 1.0f);
                } else if (gk == 3) {
                    float rad = Math.Maxf(2.5f, th);
                    dc.FillEllipse(x0, y0, rad, rad, gCol);
                } else if (gk == 4) {
                    float rx = Math.Minf(x0, x1);
                    float ry = Math.Minf(y0, y1);
                    float rw = Math.Maxf(2.0f, Math.Absf(x1 - x0));
                    float rh = Math.Maxf(2.0f, Math.Absf(y1 - y0));
                    dc.FillRect(rx, ry, rw, rh, gCol);
                } else if (gk == 5) {
                    float rx = Math.Minf(x0, x1);
                    float ry = Math.Minf(y0, y1);
                    float rw = Math.Maxf(2.0f, Math.Absf(x1 - x0));
                    float rh = Math.Maxf(2.0f, Math.Absf(y1 - y0));
                    dc.StrokeRect(rx, ry, rw, rh, gCol, Math.Maxf(1.0f, th));
                }
            }
        }

        if (this._hwGizmoReadout != null && this._hwGizmoReadout.Length > 0) {
            float rpx = Math.Clampf(this._hwGizmoReadoutX * mvw - 68.0f, 8.0f, Math.Maxf(8.0f, mvw - 168.0f));
            float rpy = Math.Clampf(this._hwGizmoReadoutY * mvh - 34.0f, 8.0f, Math.Maxf(8.0f, mvh - 28.0f));
            float rpw = 160.0f;
            float rph = 22.0f;
            uint badgeBg = this.ThemeRgba("Theme.OverlayBg", 230u);
            uint badgeBdr = this.ThemeRgba("Theme.AccentHover", 235u);
            uint badgeTxt = this.ThemeRgba("Theme.TextPrimary", 255u);
            dc.FillRoundedRect(rpx, rpy, rpw, rph, 5.0f, 5.0f, badgeBg);
            dc.StrokeRoundedRect(rpx, rpy, rpw, rph, 5.0f, 5.0f, badgeBdr, 1.2f);
            dc.DrawText(
                this._hwGizmoReadout,
                rpx + 6.0f,
                rpy + 3.0f,
                rpw - 12.0f,
                rph - 4.0f,
                "",
                10.5f,
                badgeTxt,
                HorizontalAlignment.Center,
                VerticalAlignment.Center);
        }

        if (this._marqueeVisible) {
            float rx = this._marqueeX0 * mvw;
            float ry = this._marqueeY0 * mvh;
            float rw = Math.Maxf(2.0f, (this._marqueeX1 - this._marqueeX0) * mvw);
            float rh = Math.Maxf(2.0f, (this._marqueeY1 - this._marqueeY0) * mvh);
            uint mFill = this.ThemeRgba("Theme.AccentHover", 52u);
            uint mBorder = this.ThemeRgba("Theme.AccentHover", 230u);
            dc.FillRect(rx, ry, rw, rh, mFill);
            dc.StrokeRect(rx, ry, rw, rh, mBorder, 1.5f);
        }
        if (!this._oriCubeVisible) { return; }
        float vw = this.SceneViewport.ActualWidth > 120.0f ? this.SceneViewport.ActualWidth : 640.0f;
        float size = 76.0f;
        float margin = 14.0f;
        float left = vw - margin - size;
        float top = margin;
        float cx = left + size * 0.5f;
        float cy = top + size * 0.5f;
        float half = size * 0.34f;

        uint cardBg = this.ThemeRgba("Theme.OverlayBg", 200u);
        uint cardBorder = this.ThemeRgba("Theme.Border", 210u);
        uint colX = ParseUtil.PackArgb(255u, 244u, 63u, 94u);
        uint colY = ParseUtil.PackArgb(255u, 34u, 197u, 94u);
        uint colZ = ParseUtil.PackArgb(255u, 59u, 130u, 246u);
        uint colWhite = this.ThemeRgba("Theme.TextPrimary", 255u);

        dc.FillRoundedRect(left, top, size, size, 8.0f, 8.0f, cardBg);
        dc.StrokeRoundedRect(left, top, size, size, 8.0f, 8.0f, cardBorder, 1.0f);

        float xx = cx + this._oriR0 * half;
        float xy = cy - this._oriU0 * half;
        float yx = cx + this._oriR1 * half;
        float yy = cy - this._oriU1 * half;
        float zx = cx + this._oriR2 * half;
        float zy = cy - this._oriU2 * half;

        float nxx = cx - this._oriR0 * half;
        float nxy = cy + this._oriU0 * half;
        float nyx = cx - this._oriR1 * half;
        float nyy = cy + this._oriU1 * half;
        float nzx = cx - this._oriR2 * half;
        float nzy = cy + this._oriU2 * half;

        uint colXDim = ParseUtil.PackArgb(120u, 244u, 63u, 94u);
        uint colYDim = ParseUtil.PackArgb(120u, 34u, 197u, 94u);
        uint colZDim = ParseUtil.PackArgb(120u, 59u, 130u, 246u);

        dc.FillEllipse(nxx, nxy, 4.8f, 4.8f, colXDim);
        dc.FillEllipse(nyx, nyy, 4.8f, 4.8f, colYDim);
        dc.FillEllipse(nzx, nzy, 4.8f, 4.8f, colZDim);

        dc.DrawLine(cx, cy, xx, xy, colX, 2.2f);
        dc.DrawLine(cx, cy, yx, yy, colY, 2.2f);
        dc.DrawLine(cx, cy, zx, zy, colZ, 2.2f);

        dc.FillEllipse(xx, xy, 7.0f, 7.0f, colX);
        dc.FillEllipse(yx, yy, 7.0f, 7.0f, colY);
        dc.FillEllipse(zx, zy, 7.0f, 7.0f, colZ);
        dc.DrawText("X", xx - 4.0f, xy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.DrawText("Y", yx - 4.0f, yy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.DrawText("Z", zx - 4.0f, zy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
    }

    public void HostSetGameViewportState(string badgeText, bool isPlaying) {
        string nextBadge = badgeText == null ? "" : badgeText;
        if (this.GameViewport != null && this.GameViewport.OverlayBadgeText != nextBadge) {
            this.GameViewport.OverlayBadgeText = nextBadge;
        }
        if (!this._gamePlayStateSynced || this._isPlayMode != isPlaying) {
            this._gamePlayStateSynced = true;
            this._isPlayMode = isPlaying;
            this.SyncToolbarDynamicThemeBrushes();
        }
    }

    public void HostSetGameViewportFrame(float uiW, float uiH, bool isFreeAspect, string presetLabel, int rhiW, int rhiH) {
        this._gamePresetLabel = presetLabel == null ? "Free Aspect" : presetLabel;
        if (this.GameViewport != null) {
            if (isFreeAspect) {
                this.GameViewport.HorizontalAlignment = HorizontalAlignment.Stretch;
                this.GameViewport.VerticalAlignment = VerticalAlignment.Stretch;
                this.GameViewport.Width = ParseUtil.NaN();
                this.GameViewport.Height = ParseUtil.NaN();
            } else {
                this.GameViewport.HorizontalAlignment = HorizontalAlignment.Center;
                this.GameViewport.VerticalAlignment = VerticalAlignment.Center;
                this.GameViewport.Width = Math.Maxf(64.0f, uiW);
                this.GameViewport.Height = Math.Maxf(64.0f, uiH);
            }
        }
        if (this.GamePresetResolutionText != null) {
            this.GamePresetResolutionText.Text = EditorMath.IntToStr(rhiW) + "x" + EditorMath.IntToStr(rhiH);
        }
        if (this._btnGamePreset != null) {
            this.SetIconChipContent(this._btnGamePreset, "scene", this._gamePresetLabel, "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        }
    }

    public void SyncGameToolbarThemeBrushes() {
        if (this._btnGameMute != null) {
            this.BindThemeBackground(this._btnGameMute, this._gameMutedUi ? "Theme.Danger" : "Theme.BgInput");
            string muteKey = this._gameMutedUi ? "BtnMutedAudio" : "BtnMuteAudio";
            string muteFb = this._gameMutedUi ? "Muted" : "Mute";
            string iconTok = this._gameMutedUi ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            string txtTok = this._gameMutedUi ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(this._btnGameMute, this._gameMutedUi ? "mute" : "audio", muteKey, muteFb, iconTok, txtTok, 11.5f);
        }
        if (this._btnGameStats != null) {
            this.BindThemeBackground(this._btnGameStats, this._gameStatsUi ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = this._gameStatsUi ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(this._btnGameStats, "stats", "BtnStatsHud", "Stats", fgTok, fgTok, 11.5f);
        }
        if (this._btnGameMaxOnPlay != null) {
            this.BindThemeBackground(this._btnGameMaxOnPlay, this._gameMaxOnPlayUi ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = this._gameMaxOnPlayUi ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(this._btnGameMaxOnPlay, "maximize", "BtnMaximizeOnPlay", "Max on Play", fgTok, fgTok, 11.5f);
        }
        if (this._btnGamePreset != null) {
            this.BindThemeBackground(this._btnGamePreset, "Theme.BgInput");
            this.SetIconChipContent(this._btnGamePreset, "scene", this._gamePresetLabel, "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        }
    }

    public void HostSetGameViewportToolbarState(string presetLabel, bool muted, bool showStats, bool maxOnPlay) {
        string nextPreset = presetLabel == null ? "Free Aspect" : presetLabel;
        if (this._gameToolbarSynced &&
            nextPreset == this._gamePresetLabel &&
            muted == this._gameMutedUi &&
            showStats == this._gameStatsUi &&
            maxOnPlay == this._gameMaxOnPlayUi) {
            return;
        }
        this._gameToolbarSynced = true;
        this._gamePresetLabel = nextPreset;
        this._gameMutedUi = muted;
        this._gameStatsUi = showStats;
        this._gameMaxOnPlayUi = maxOnPlay;
        this.SyncGameToolbarThemeBrushes();
    }

    public void HostSetGameStatsHud(bool visible, string statsText) {
        if (this.GameStatsHudText != null) {
            this.GameStatsHudText.Text = statsText == null ? "" : statsText;
        }
        if (this.GameStatsHudOverlay != null) {
            this.GameStatsHudOverlay.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public bool IsGameStatsHudVisible() {
        return this.GameStatsHudOverlay != null && this.GameStatsHudOverlay.Visibility == Visibility.Visible;
    }

    public string GameStatsHudTextValue() {
        return this.GameStatsHudText != null ? this.GameStatsHudText.Text : "";
    }

    public void HostOnPlayStartedMaximize() {
        if (this.MainDock == null) { return; }
        this._prePlayMaximizedPaneId = this.MainDock.IsPaneMaximized ? this.MainDock.MaximizedPaneId : "";
        if (this._prePlayMaximizedPaneId == "document_stage") {
            this._maximizedByPlay = false;
            this._lastInteractedPaneId = "document_stage";
            if (this.GameViewport != null && this.IsElementAttachedToWindow(this.GameViewport)) {
                this.GameViewport.Focus();
            }
            return;
        }
        if (this.MainDock.MaximizePane("document_stage")) {
            this._maximizedByPlay = true;
            this._lastInteractedPaneId = "document_stage";
            if (this.GameViewport != null && this.IsElementAttachedToWindow(this.GameViewport)) {
                this.GameViewport.Focus();
            }
        }
    }

    public void HostOnPlayStoppedRestore() {
        if (this.MainDock == null || !this._maximizedByPlay) { return; }
        this._maximizedByPlay = false;
        if (this.MainDock.IsPaneMaximized && this.MainDock.MaximizedPaneId == "document_stage") {
            if (this._prePlayMaximizedPaneId != null && this._prePlayMaximizedPaneId.Length > 0 &&
                this._prePlayMaximizedPaneId != "document_stage") {
                this.MainDock.MaximizePane(this._prePlayMaximizedPaneId);
            } else {
                this.MainDock.RestoreMaximizedPane();
            }
        }
        this._prePlayMaximizedPaneId = "";
        this.RecoverDetachedFocus(null);
    }

    public void HostSetGameHudXaml(string xamlCode, bool visible) {
        if (this.GameHudOverlayHost == null) { return; }
        string nextXaml = xamlCode == null ? "" : xamlCode;
        if (this._lastGameHudVisible == visible && this._lastGameHudXaml == nextXaml) {
            return;
        }
        this._lastGameHudVisible = visible;
        this._lastGameHudXaml = nextXaml;
        if (!visible || nextXaml.Length == 0) {
            UIElement oldHud = this.GameHudOverlayHost.Child;
            this.GameHudOverlayHost.Child = null;
            if (oldHud != null) { oldHud.DisposeSubtree(); }
            this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
            return;
        }
        UIElement parsed = XamlReader.Parse(nextXaml);
        if (parsed != null) {
            UIElement prevHud = this.GameHudOverlayHost.Child;
            this.GameHudOverlayHost.Child = parsed;
            if (prevHud != null) { prevHud.DisposeSubtree(); }
            this.GameHudOverlayHost.Visibility = Visibility.Visible;
        } else {
            UIElement prevHud2 = this.GameHudOverlayHost.Child;
            this.GameHudOverlayHost.Child = null;
            if (prevHud2 != null) { prevHud2.DisposeSubtree(); }
            this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
        }
    }

    public bool GameHudOverlayActive() {
        return this.GameHudOverlayHost != null &&
               this.GameHudOverlayHost.Visibility == Visibility.Visible &&
               this.GameHudOverlayHost.Child != null;
    }

    public void HostSetTilemapToolbarState(bool enabled, int mode, int activeTileId, bool showStrip) {
        this._tmEnabled = enabled;
        this._vpTilemapPaintActive = enabled;
        this._tmMode = mode;
        this._tmActiveTileId = activeTileId > 0 ? activeTileId : 1;
        // Duplicate bottom TilemapToolStrip is permanently retired; all tilemap tools live in TilemapBrushesDrawer + left rail
        if (this.TilemapToolStrip != null) {
            this.TilemapToolStrip.Visibility = Visibility.Collapsed;
        }
        this.BindThemeBackground(this._btnTmOff, !enabled ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmOff, "close", !enabled ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        this.BindThemeBackground(this._btnTmBrush, (enabled && mode == 0) ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmBrush, "brush", (enabled && mode == 0) ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        this.BindThemeBackground(this._btnTmEraser, (enabled && mode == 1) ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmEraser, "eraser", (enabled && mode == 1) ? "Theme.TextOnAccent" : "Theme.Danger", 12.0f);
        this.BindThemeBackground(this._btnTmRect, (enabled && mode == 2) ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmRect, "rect_fill", (enabled && mode == 2) ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        this.BindThemeBackground(this._btnTmFlood, (enabled && mode == 3) ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmFlood, "flood_fill", (enabled && mode == 3) ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        if (this._btnTmEyedropper != null) {
            this.BindThemeBackground(this._btnTmEyedropper, (enabled && mode == 4) ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmEyedropper, "eyedropper", (enabled && mode == 4) ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        this.BindThemeBackground(this._btnTmTile1, activeTileId == 1 ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(this._btnTmTile1, activeTileId == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.BindThemeBackground(this._btnTmTile2, activeTileId == 2 ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(this._btnTmTile2, activeTileId == 2 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.SyncTilemapPaletteToolbarBrushes();
        this.SyncViewportContextBarAndRail();
    }

    public void AttachTilemapDrawerBody(UIElement content) {
        if (this._tilemapDrawerBody != null && content != null) {
            this._tilemapDrawerBody.Child = content;
        }
    }

    internal void GetTilemapDrawerHostSize(ref float outW, ref float outH) {
        if (this.LayoutRoot != null) {
            outW = this.LayoutRoot.ActualWidth > 160.0f ? this.LayoutRoot.ActualWidth : (this.ActualWidth > 160.0f ? this.ActualWidth : 1280.0f);
            outH = this.LayoutRoot.ActualHeight > 160.0f ? this.LayoutRoot.ActualHeight : (this.ActualHeight > 160.0f ? this.ActualHeight : 800.0f);
            return;
        }
        outW = (this._sceneVpHost != null && this._sceneVpHost.ActualWidth > 160.0f)
            ? this._sceneVpHost.ActualWidth
            : ((this.SceneViewport != null && this.SceneViewport.ActualWidth > 160.0f) ? this.SceneViewport.ActualWidth : 800.0f);
        outH = (this._sceneVpHost != null && this._sceneVpHost.ActualHeight > 160.0f)
            ? this._sceneVpHost.ActualHeight
            : ((this.SceneViewport != null && this.SceneViewport.ActualHeight > 160.0f) ? this.SceneViewport.ActualHeight : 540.0f);
    }

    internal void EnsureTilemapDrawerLeftTopPos() {
        if (this._tmDrawerHasCustomPos || this.TilemapBrushesDrawer == null) { return; }
        float hostW = 1280.0f;
        float hostH = 800.0f;
        this.GetTilemapDrawerHostSize(ref hostW, ref hostH);
        float curW = this.TilemapBrushesDrawer.ActualWidth > 100.0f ? this.TilemapBrushesDrawer.ActualWidth : this._tilemapDrawerWidth;
        float curH = this.TilemapBrushesDrawer.ActualHeight > 28.0f ? this.TilemapBrushesDrawer.ActualHeight : (this._tilemapDrawerCollapsed ? 30.0f : this._tilemapDrawerHeight);
        this._tmDrawerPosX = Math.Clampf(hostW - curW - 340.0f, 4.0f, Math.Maxf(4.0f, hostW - curW - 4.0f));
        this._tmDrawerPosY = Math.Clampf(hostH - curH - 48.0f, 4.0f, Math.Maxf(4.0f, hostH - curH - 4.0f));
        this._tmDrawerHasCustomPos = true;
    }

    internal void ApplyTilemapDrawerGeometry() {
        if (this.TilemapBrushesDrawer == null) { return; }
        float vpW = 1280.0f;
        float vpH = 800.0f;
        this.GetTilemapDrawerHostSize(ref vpW, ref vpH);
        float maxAvailW = vpW > 160.0f ? Math.Maxf(248.0f, vpW - 24.0f) : 960.0f;
        float maxAvailH = vpH > 160.0f ? Math.Maxf(220.0f, vpH - 24.0f) : 640.0f;
        float finalW = 0.0f;
        float finalH = 0.0f;
        if (this._tilemapDrawerCollapsed) {
            finalW = Math.Clampf(this._tilemapDrawerExpanded ? Math.Minf(maxAvailW, Math.Maxf(460.0f, maxAvailW - 16.0f)) : this._tilemapDrawerWidth, 248.0f, maxAvailW);
            finalH = 30.0f;
            this.TilemapBrushesDrawer.Width = finalW;
            this.TilemapBrushesDrawer.Height = finalH;
            if (this._tmDrawerResizeGrip != null) { this._tmDrawerResizeGrip.Visibility = Visibility.Collapsed; }
        } else {
            float targetW = this._tilemapDrawerExpanded ? Math.Minf(maxAvailW, Math.Maxf(520.0f, maxAvailW - 24.0f)) : this._tilemapDrawerWidth;
            float targetH = this._tilemapDrawerExpanded ? Math.Minf(maxAvailH, Math.Maxf(400.0f, maxAvailH - 24.0f)) : this._tilemapDrawerHeight;
            finalW = Math.Clampf(targetW, 248.0f, maxAvailW);
            finalH = Math.Clampf(targetH, 240.0f, maxAvailH);
            this.TilemapBrushesDrawer.Width = finalW;
            this.TilemapBrushesDrawer.Height = finalH;
            this.TilemapBrushesDrawer.MaxHeight = maxAvailH;
            if (this._tilemapDrawerBody != null) {
                this._tilemapDrawerBody.MaxHeight = Math.Maxf(140.0f, finalH - 28.0f);
            }
            if (this._tmDrawerResizeGrip != null) { this._tmDrawerResizeGrip.Visibility = Visibility.Visible; }
        }
        if (this._tilemapDrawerExpanded) {
            this.TilemapBrushesDrawer.HorizontalAlignment = HorizontalAlignment.Center;
            this.TilemapBrushesDrawer.VerticalAlignment = VerticalAlignment.Center;
            this.TilemapBrushesDrawer.Margin = new Thickness(12.0f);
        } else {
            this.EnsureTilemapDrawerLeftTopPos();
            this._tmDrawerPosX = Math.Clampf(this._tmDrawerPosX, 4.0f, Math.Maxf(4.0f, vpW - finalW - 4.0f));
            this._tmDrawerPosY = Math.Clampf(this._tmDrawerPosY, 4.0f, Math.Maxf(4.0f, vpH - finalH - 4.0f));
            this.TilemapBrushesDrawer.HorizontalAlignment = HorizontalAlignment.Left;
            this.TilemapBrushesDrawer.VerticalAlignment = VerticalAlignment.Top;
            this.TilemapBrushesDrawer.Margin = new Thickness(this._tmDrawerPosX, this._tmDrawerPosY, 0.0f, 0.0f);
        }
    }

    public void HostSetTilemapPreviewLocked(bool locked, bool brushEnabled) {
        this._tilemapPreviewLocked = locked;
        this.SyncTilemapBrushesPreviewLock();
        this._tmEnabled = brushEnabled && !locked;
        this._vpTilemapPaintActive = this._tmEnabled;
        if (locked) {
            this.HostHideBottomDeckTab("tilemap_palette");
            if (this.TilemapBrushesDrawer != null) { this.TilemapBrushesDrawer.Visibility = Visibility.Collapsed; }
        }
        this.SyncViewportContextBarAndRail();
    }

    public void HostSetTilemapDrawerOpen(bool open) {
        if (this._tilemapPreviewLocked) { return; }
        // Tilemap Brushes now live in the Inspector; keep bottom dock & floating drawer retired.
        this._tilemapDrawerUserClosed = true;
        this.HostHideBottomDeckTab("tilemap_palette");
        if (this._tilemapDrawerBody != null) { this._tilemapDrawerBody.Child = null; }
        if (this.TilemapBrushesDrawer != null) { this.TilemapBrushesDrawer.Visibility = Visibility.Collapsed; }
        if (open && this._tmHasTilemap && !this._inPlacePlayActive && this.MainDock != null) {
            this._lastInteractedPaneId = "inspector";
            this.MainDock.ActivatePane("inspector");
        }
    }

    public bool IsTilemapDrawerVisible() {
        return false;
    }

    public bool IsTilemapStripVisible() {
        return this.TilemapToolStrip != null && this.TilemapToolStrip.Visibility == Visibility.Visible;
    }

    public void HostSetViewportTilemapMinimapCells(string cells) {
        this._tmMinimapCells = cells ?? "";
        if (this._tmMinimapCanvas != null) { this._tmMinimapCanvas.InvalidateDraw(); }
    }

    public void HostSetViewportTilemapMinimap(
        bool hasMap, int minX, int minY, int maxX, int maxY,
        float camX, float camY, float halfH, float ox, float oy, float cw, float ch) {
        this._tmMinimapHasMap = hasMap;
        this._tmMiniMinX = minX;
        this._tmMiniMinY = minY;
        this._tmMiniMaxX = maxX > minX ? maxX : (minX + 1);
        this._tmMiniMaxY = maxY > minY ? maxY : (minY + 1);
        this._tmMiniCamX = camX;
        this._tmMiniCamY = camY;
        this._tmMiniHalfH = halfH > 0.2f ? halfH : 5.0f;
        this._tmMiniOx = ox;
        this._tmMiniOy = oy;
        this._tmMiniCw = cw > 0.05f ? cw : 1.0f;
        this._tmMiniCh = ch > 0.05f ? ch : 1.0f;
        if (this._tmMinimapCard != null) {
            this._tmMinimapCard.Visibility = (hasMap && !this._tmPanelFloating && !this._inPlacePlayActive) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._tmMinimapCanvas != null) {
            this._tmMinimapCanvas.InvalidateDraw();
        }
    }

    internal void PanViewportFromMinimapLocalXY(float lx, float ly) {
        float w = 128.0f;
        float h = 88.0f;
        float nx = Math.Clampf(lx / w, 0.0f, 1.0f);
        float ny = Math.Clampf(1.0f - (ly / h), 0.0f, 1.0f);
        float minWx = this._tmMiniOx + (float)this._tmMiniMinX * this._tmMiniCw;
        float maxWx = this._tmMiniOx + (float)this._tmMiniMaxX * this._tmMiniCw;
        float minWy = this._tmMiniOy + (float)this._tmMiniMinY * this._tmMiniCh;
        float maxWy = this._tmMiniOy + (float)this._tmMiniMaxY * this._tmMiniCh;
        float wx = minWx + nx * (maxWx - minWx);
        float wy = minWy + ny * (maxWy - minWy);
        string enc = this.EncodePayloadPair("extra.worldX", this.FloatToStr(wx)) +
                     this.EncodePayloadPair("extra.worldY", this.FloatToStr(wy));
        this.DispatchCommand("tilemap_minimap_pan", enc);
    }

    internal void PanViewportFromMinimapEvent(MouseButtonEventArgs e) {
        if (e == null || this._tmMinimapCanvas == null || !ParseUtil.IsValidHandle(this._tmMinimapCanvas.__nativeHandle)) { return; }
        float lx = Visual_ScreenToLocal(this._tmMinimapCanvas.__nativeHandle, e.X, e.Y, 0);
        float ly = Visual_ScreenToLocal(this._tmMinimapCanvas.__nativeHandle, e.X, e.Y, 1);
        this.PanViewportFromMinimapLocalXY(lx, ly);
    }

    internal void PanViewportFromMinimapMouseMove(MouseEventArgs e) {
        if (e == null || this._tmMinimapCanvas == null || !ParseUtil.IsValidHandle(this._tmMinimapCanvas.__nativeHandle)) { return; }
        float lx = Visual_ScreenToLocal(this._tmMinimapCanvas.__nativeHandle, e.X, e.Y, 0);
        float ly = Visual_ScreenToLocal(this._tmMinimapCanvas.__nativeHandle, e.X, e.Y, 1);
        this.PanViewportFromMinimapLocalXY(lx, ly);
    }

    internal void RenderTilemapMinimapCanvas(DrawingContext dc) {
        if (dc == null || !this._tmMinimapHasMap) { return; }
        float w = 128.0f;
        float h = 88.0f;
        dc.FillRect(0.0f, 0.0f, w, h, this.ThemeRgba("Theme.BgCanvas", 230u));
        if (this._tmMinimapCells.Length == 384) {
            float cellW = w / 24.0f;
            float cellH = h / 16.0f;
            uint a = this.ThemeRgba("Theme.Accent", 128u);
            uint b = this.ThemeRgba("Theme.AccentHover", 200u);
            uint c = this.ThemeRgba("Theme.TextSecondary", 160u);
            for (int y = 0; y < 16; y += 1) {
                for (int x = 0; x < 24; x += 1) {
                    string cell = this._tmMinimapCells.Substring(y * 24 + x, 1);
                    if (cell == "0") { continue; }
                    dc.FillRect((float)x * cellW, (float)y * cellH, cellW, cellH,
                        cell == "1" ? a : (cell == "2" ? b : c));
                }
            }
        }
        dc.StrokeRect(1.0f, 1.0f, w - 2.0f, h - 2.0f, this.ThemeRgba("Theme.BorderStrong", 180u), 1.0f);
        float minWx = this._tmMiniOx + (float)this._tmMiniMinX * this._tmMiniCw;
        float maxWx = this._tmMiniOx + (float)this._tmMiniMaxX * this._tmMiniCw;
        float minWy = this._tmMiniOy + (float)this._tmMiniMinY * this._tmMiniCh;
        float maxWy = this._tmMiniOy + (float)this._tmMiniMaxY * this._tmMiniCh;
        float spanW = Math.Maxf(1.0f, maxWx - minWx);
        float spanH = Math.Maxf(1.0f, maxWy - minWy);
        float cx = ((this._tmMiniCamX - minWx) / spanW) * w;
        float cy = (1.0f - ((this._tmMiniCamY - minWy) / spanH)) * h;
        float rh = Math.Clampf((this._tmMiniHalfH * 2.0f / spanH) * h, 8.0f, h);
        float rw = Math.Clampf(rh * 1.45f, 10.0f, w);
        rw = Math.Minf(rw, w - 2.0f);
        rh = Math.Minf(rh, h - 2.0f);
        dc.StrokeRect(Math.Clampf(cx - rw * 0.5f, 1.0f, w - rw - 1.0f),
                      Math.Clampf(cy - rh * 0.5f, 1.0f, h - rh - 1.0f),
                      rw, rh, this.ThemeRgba("Theme.AccentHover", 240u), 1.6f);
    }
}
