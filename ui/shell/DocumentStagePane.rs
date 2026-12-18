module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    public UIElement PaneRootHierarchy;
    public UIElement PaneRootProject;
    public UIElement PaneRootDocumentStage;
    public UIElement PaneRootAnimation;
    public UIElement PaneRootDiagnostics;

    public StackPanel DocumentTabStrip;
    internal ScrollViewer _docTabScroll;
    private string _docTabRevealPath = "";
    private int _docTabRevealIndex = -1;
    private bool _docTabRevealPending = false;
    public Border BreadcrumbBar;
    public TextBlock DocumentBreadcrumbText;
    public Grid DocumentStageContentHost;
    public Border InPlacePlayBanner;
    public TextBlock InPlacePlayBadgeText;
    private Border _pieStageBorderOverlay;
    private Border _pieLiveDot;
    private Button _btnStageSplitGame;
    private Button _btnStagePopOutGame;
    private Button _btnStageStopPlay;
    internal Button _btnNewDocTab;
    internal Button _btnDocTabsOverflow;
    internal ContextMenu _newDocTabMenu;
    internal ContextMenu _docTabsOverflowMenu;
    private ContextMenu _activeDocTabContextMenu;
    internal int _docTabDragIndex = -1;
    internal float _docTabDragStartX = 0.0f;
    internal bool _docTabDragging = false;
    internal Border[] _docTabWrapBorders = new Border[0];

    private Border _emptyStagePlaceholder;
    public UIElement PaneRootAssetStage;
    internal TextBlock _assetStageKindBadge;
    internal TextBlock _assetStageTitleText;
    internal TextBlock _assetStageMetaText;
    internal Border _assetStagePreviewBox;
    internal Image _assetStagePreviewImage;
    internal Grid _assetStageTexHost;
    internal ScrollViewer _assetStageTexScroll;
    internal Grid _assetStageTexStageGrid;
    internal Image _assetStageTexImage;
    internal CustomDrawElement _assetStageSliceCanvas;
    internal TextBlock _assetStageTexZoomText;
    internal TextBlock _assetStageTexReadout;
    internal float _assetStageTexZoom = 1.0f;
    internal bool _assetStageTexFitMode = true;
    internal int _texStageDragMode = 0;
    internal float _texStageDragStartX = 0.0f;
    internal float _texStageDragStartY = 0.0f;
    internal float _texStagePanStartH = 0.0f;
    internal float _texStagePanStartV = 0.0f;
    internal float _texStageOrigU0 = 0.0f;
    internal float _texStageOrigV0 = 0.0f;
    internal float _texStageOrigU1 = 1.0f;
    internal float _texStageOrigV1 = 1.0f;
    internal float _texStageOrigPivX = 0.5f;
    internal float _texStageOrigPivY = 0.5f;
    internal Border _assetStageWaveformBox;
    internal CustomDrawElement _assetStageWaveformCanvas;
    internal Button _btnAssetStagePrimary;
    internal Button _btnAssetStageSecondary;
    internal Button _btnAssetStageBackScene;

    public Popup DirtyCloseConfirmPopup;
    public TextBlock DirtyCloseConfirmText;
    internal TextBlock _dirtyCloseTitleText;
    private Button _btnDirtyCloseSave;
    private Button _btnDirtyCloseDiscard;
    private Button _btnDirtyCloseCancel;
    internal string _dirtyClosePendingPath = "";

    internal string[] _docTabPaths;
    internal string[] _docTabKinds;
    private string[] _docTabTitles;
    private bool[] _docTabActive;
    private bool[] _docTabDirty;

    public string _activeStageDocKind = "scene";
    public string _activeStageDocPath = "";
    public string _activeStageDocTitle = "";
    public bool _inPlacePlayActive = false;
    public bool _splitGameViewActive = false;
    public bool _liveBackdropEnabled = false;
    public bool _splitRsActive = false;
    public string _splitRsPath = "";
    public bool _splitRsNeedsPrompt = false;
    public string _splitRsSuggestedRel = "";
    public string _splitRsCandidateCsv = "";
    internal StackPanel _breadcrumbSegmentsPanel;
    internal string[] _breadcrumbPaths = new string[0];
    internal string[] _breadcrumbLabels = new string[0];
    internal string[] _breadcrumbKinds = new string[0];

    private string _hierarchyMode = "scene";
    private string _hierarchyDocTitle = "";
    private Border _hierarchyScriptView;
    private TextBlock _hierarchyScriptHeaderText;
    private StackPanel _hierarchyScriptList;
    private string _scriptOutlinePath = "";
    private Dictionary<string, bool> _scriptOutlineExpanded = new Dictionary<string, bool>();
    private Border _hierarchyGraphView;
    private TextBlock _hierarchyGraphHeaderText;
    private StackPanel _hierarchyGraphList;
    private Border _hierarchyEmptyView;

    public string _diagMode = "all";
    private Grid _diagBodyGrid;
    private ScrollViewer _diagUnifiedScroll;
    private StackPanel _diagUnifiedStream;
    private Button _btnDiagAll;
    private Button _btnDiagConsole;
    private Button _btnDiagValidator;
    private Button _btnDiagErrPill;
    private Button _btnDiagWarnPill;
    private Button _btnDiagCollapse;
    private Button _btnDiagScan;
    private Button _btnDiagFixAll;
    private Button _btnDiagClear;
    internal int _diagLastTotErr = 0;
    internal int _diagLastTotWarn = 0;
    public TextBlock _diagSummaryBadge;

    private Grid BuildDocumentStagePane() {
        var self = this;
        this._dirtyClosePendingPath = "";
        this._activeStageDocKind = "scene";
        this._activeStageDocPath = "";
        this._activeStageDocTitle = "";
        this._inPlacePlayActive = false;
        this._splitGameViewActive = false;
        this._liveBackdropEnabled = false;
        this._splitRsActive = false;
        this._splitRsPath = "";
        this._splitRsNeedsPrompt = false;
        this._splitRsSuggestedRel = "";
        this._splitRsCandidateCsv = "";
        this._breadcrumbPaths = new string[0];
        this._breadcrumbLabels = new string[0];
        this._breadcrumbKinds = new string[0];
        this._hierarchyMode = "scene";
        this._hierarchyDocTitle = "";
        this._docTabPaths = new string[0];
        this._docTabKinds = new string[0];
        this._docTabTitles = new string[0];
        this._docTabActive = new bool[0];
        this._docTabDirty = new bool[0];

        this.CollapseInnerStageTabBars();

        var root = new Grid();
        root.SetRowDefinitions("28,Auto,*");

        // Row 0: Unified Document-Driven Top Tab Bar + [+] Menu
        var tabBarBorder = new Border();
        tabBarBorder.Name = "DocumentTabBar";
        tabBarBorder.Height = 28.0f;
        tabBarBorder.Padding = new Thickness(4.0f, 2.0f, 6.0f, 0.0f);
        tabBarBorder.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(tabBarBorder, "Theme.BgHeader");
        this.BindThemeBorder(tabBarBorder, "Theme.Border");
        UIElement.SetGridRow(tabBarBorder, 0);

        var tabBarGrid = new Grid();
        tabBarGrid.SetColumnDefinitions("*,Auto,Auto");
        tabBarGrid.ColumnSpacing = 3.0f;

        var tabScroll = new ScrollViewer();
        this._docTabScroll = tabScroll;
        tabScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
        tabScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridColumn(tabScroll, 0);

        this.DocumentTabStrip = new StackPanel();
        this.DocumentTabStrip.Orientation = Orientation.Horizontal;
        this.DocumentTabStrip.Spacing = 2.0f;
        this.DocumentTabStrip.VerticalAlignment = VerticalAlignment.Bottom;
        tabScroll.Content = this.DocumentTabStrip;

        this._btnNewDocTab = this.MakeCompactIconButton("add", "Create / Open New Asset Tab", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnNewDocTab.Width = 22.0f;
        this._btnNewDocTab.Height = 22.0f;
        this._btnNewDocTab.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._btnNewDocTab, 1);
        this._btnNewDocTab.Click += (object s, RoutedEventArgs e) => {
            if (self._newDocTabMenu != null && self._newDocTabMenu.IsOpen) {
                self._newDocTabMenu.IsOpen = false;
                return;
            }
            if (self._newDocTabMenu == null) {
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                bool hasScene = self._capScene3D || self._capScene2D;
                if (hasScene) {
                    var miScene = self.MakeStudioMenuItem("scene", self.LocText("MenuNewScene", "New Scene (.ascene)"), "", false, false, "Theme.AccentHover");
                    miScene.Click += (object s2, RoutedEventArgs e2) => { self.OpenNewSceneModal(""); };
                    cm.AddItem(miScene);
                }
                if (self._capUi) {
                    var miXaml = self.MakeStudioMenuItem("xaml", self.LocText("MenuNewXaml", "New XAML View (.xaml)"), "", false, false, "Theme.Info");
                    miXaml.Click += (object s2, RoutedEventArgs e2) => { self.DispatchCommand("new_xaml", ""); };
                    cm.AddItem(miXaml);
                }
                if (self._capMotion) {
                    var miAnim2d = self.MakeStudioMenuItem("autokey", self.LocText("MenuNewAnim2D", "New 2D Sprite Animation (.anim2d)"), "", false, false, "Theme.Purple");
                    miAnim2d.Click += (object s2, RoutedEventArgs e2) => { self.DispatchCommand("new_anim2d", ""); };
                    cm.AddItem(miAnim2d);
                    var miMotion = self.MakeStudioMenuItem("motion_amob", self.LocText("MenuNewMotion", "New Vector & Rig Motion (.amob)"), "", false, false, "Theme.Purple");
                    miMotion.Click += (object s2, RoutedEventArgs e2) => { self.DispatchCommand("new_motion", ""); };
                    cm.AddItem(miMotion);
                }
                if (self._capScript) {
                    var miScript = self.MakeStudioMenuItem("script", self.LocText("MenuNewScript", "New Script (.rs)"), "", false, false, "Theme.Success");
                    miScript.Click += (object s2, RoutedEventArgs e2) => { self.DispatchCommand("new_script", ""); };
                    cm.AddItem(miScript);
                    var miGraph = self.MakeStudioMenuItem("graph", self.BpLoc("MenuNewGraph", "New Visual Graph (.agraph)", "新建可视化图 (.agraph)"), "", false, false, "Theme.Warning");
                    miGraph.Click += (object s2, RoutedEventArgs e2) => { self.DispatchCommand("new_graph", ""); };
                    cm.AddItem(miGraph);
                }
                if (hasScene) {
                    var miSeq = self.MakeStudioMenuItem("seq", self.LocText("MenuNewSequencer", "New Scene Sequencer (.aseq)"), "", false, false, "Theme.Danger");
                    miSeq.Click += (object s2, RoutedEventArgs e2) => { self.DispatchCommand("new_sequencer", ""); };
                    cm.AddItem(miSeq);
                }
                if (cm.ItemCount() == 0) {
                    var miFallback = self.MakeStudioMenuItem("xaml", self.LocText("MenuNewXaml", "New XAML View (.xaml)"), "", false, false, "Theme.Info");
                    miFallback.Click += (object s2, RoutedEventArgs e2) => { self.DispatchCommand("new_xaml", ""); };
                    cm.AddItem(miFallback);
                }
                self._newDocTabMenu = cm;
            }
            self._newDocTabMenu.PlacementTarget = self._btnNewDocTab;
            self._newDocTabMenu.IsOpen = true;
        };

        this._btnDocTabsOverflow = this.MakeCompactIconButton("chevron_down", "All Open Tabs & Tab Actions", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnDocTabsOverflow.Width = 22.0f;
        this._btnDocTabsOverflow.Height = 22.0f;
        this._btnDocTabsOverflow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._btnDocTabsOverflow, 2);
        this._btnDocTabsOverflow.Click += (object s, RoutedEventArgs e) => {
            self.OpenDocumentTabsOverflowMenu();
        };

        tabBarBorder.MouseMove += (object s, MouseEventArgs e) => {
            self.OnDocumentTabStripMouseMove(e);
        };
        tabBarBorder.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._docTabDragging) {
                tabBarBorder.ReleaseMouseCapture();
            }
            self._docTabDragIndex = -1;
            self._docTabDragging = false;
        };
        tabBarBorder.MouseWheel += (object s, MouseWheelEventArgs e) => {
            if (e == null || e.Handled || self._docTabScroll == null) { return; }
            float raw = Math.Absf(e.DeltaX) > Math.Absf(e.DeltaY) ? e.DeltaX : e.DeltaY;
            float step = Math.Absf(raw) >= 20.0f ? (raw / 120.0f) : raw;
            if (Math.Absf(step) > 0.0001f && self._docTabScroll.ScrollableWidth > 0.5f) {
                self._docTabScroll.ScrollToHorizontalOffset(self._docTabScroll.HorizontalOffset - step * 48.0f);
                e.Handled = true;
            }
        };

        tabBarGrid.AddChild(tabScroll);
        tabBarGrid.AddChild(this._btnNewDocTab);
        tabBarGrid.AddChild(this._btnDocTabsOverflow);
        tabBarBorder.Child = tabBarGrid;
        root.AddChild(tabBarBorder);

        // Row 1: Smart Auto-Collapsing Interactive Breadcrumb Bar (expands 24px when depth >= 2 or in isolation)
        var crumbBar = new Border();
        this.BreadcrumbBar = crumbBar;
        crumbBar.Name = "BreadcrumbBar";
        crumbBar.Height = 24.0f;
        crumbBar.Padding = new Thickness(10.0f, 1.0f, 10.0f, 1.0f);
        crumbBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        crumbBar.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(crumbBar, "Theme.BgPanel");
        this.BindThemeBorder(crumbBar, "Theme.BorderSubtle");
        UIElement.SetGridRow(crumbBar, 1);

        var crumbHost = new Grid();
        this._breadcrumbSegmentsPanel = new StackPanel();
        this._breadcrumbSegmentsPanel.Orientation = Orientation.Horizontal;
        this._breadcrumbSegmentsPanel.Spacing = 4.0f;
        this._breadcrumbSegmentsPanel.VerticalAlignment = VerticalAlignment.Center;

        this.DocumentBreadcrumbText = new TextBlock("No Document Open");
        this.DocumentBreadcrumbText.FontSize = 10.5f;
        this.DocumentBreadcrumbText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this.DocumentBreadcrumbText, "Theme.TextSecondary");
        crumbHost.AddChild(this._breadcrumbSegmentsPanel);
        crumbHost.AddChild(this.DocumentBreadcrumbText);
        crumbBar.Child = crumbHost;
        root.AddChild(crumbBar);

        // Row 2 (*): Stage Content Host (Col 0 = Editor Stage / In-Place Play, Col 1 = Split Game / Split .rs)
        this.DocumentStageContentHost = new Grid();
        this.DocumentStageContentHost.SetColumnDefinitions("*,0");
        UIElement.SetGridRow(this.DocumentStageContentHost, 2);

        if (this.PaneRootViewport != null) {
            UIElement.SetGridColumn(this.PaneRootViewport, 0);
            this.DocumentStageContentHost.AddChild(this.PaneRootViewport);
        }
        if (this.PaneRootXaml != null) {
            UIElement.SetGridColumn(this.PaneRootXaml, 0);
            this.PaneRootXaml.Visibility = Visibility.Collapsed;
            this.DocumentStageContentHost.AddChild(this.PaneRootXaml);
        }
        if (this.PaneRootScript != null) {
            UIElement.SetGridColumn(this.PaneRootScript, 0);
            this.PaneRootScript.Visibility = Visibility.Collapsed;
            this.DocumentStageContentHost.AddChild(this.PaneRootScript);
        }
        if (this.PaneRootGraph != null) {
            UIElement.SetGridColumn(this.PaneRootGraph, 0);
            this.PaneRootGraph.Visibility = Visibility.Collapsed;
            this.DocumentStageContentHost.AddChild(this.PaneRootGraph);
        }

        this.DocumentStageContentHost.AddChild(this.BuildMotionStagePane());
        if (this.PaneRootMotionStage != null) {
            UIElement.SetGridColumn(this.PaneRootMotionStage, 0);
            this.PaneRootMotionStage.Visibility = Visibility.Collapsed;
        }
        this.DocumentStageContentHost.AddChild(this.BuildSequencerStagePane());
        if (this.PaneRootSequencerStage != null) {
            UIElement.SetGridColumn(this.PaneRootSequencerStage, 0);
            this.PaneRootSequencerStage.Visibility = Visibility.Collapsed;
        }
        this.DocumentStageContentHost.AddChild(this.BuildAssetStagePane());
        if (this.PaneRootAssetStage != null) {
            UIElement.SetGridColumn(this.PaneRootAssetStage, 0);
            this.PaneRootAssetStage.Visibility = Visibility.Collapsed;
        }

        this._emptyStagePlaceholder = new Border();
        this.BindThemeBackground(this._emptyStagePlaceholder, "Theme.BgCanvas");
        this._emptyStagePlaceholder.Visibility = Visibility.Collapsed;
        UIElement.SetGridColumn(this._emptyStagePlaceholder, 0);
        var empTb = new TextBlock("Open a document from Project or click + to begin.");
        empTb.FontSize = 12.0f;
        empTb.HorizontalAlignment = HorizontalAlignment.Center;
        empTb.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(empTb, "Theme.TextMuted");
        this._emptyStagePlaceholder.Child = empTb;
        this.DocumentStageContentHost.AddChild(this._emptyStagePlaceholder);

        if (this.PaneRootGameViewport != null) {
            UIElement.SetGridColumn(this.PaneRootGameViewport, 0);
            this.PaneRootGameViewport.Visibility = Visibility.Collapsed;
            this.DocumentStageContentHost.AddChild(this.PaneRootGameViewport);
        }

        // Zero-Displacement PIE Active Stage Border + Top-Center Floating Pill Overlay (0px viewport jump!)
        this._pieStageBorderOverlay = new Border();
        this._pieStageBorderOverlay.IsHitTestVisible = false;
        this._pieStageBorderOverlay.Background = Brushes.Transparent();
        this._pieStageBorderOverlay.BorderThickness = new Thickness(1.5f);
        this._pieStageBorderOverlay.Visibility = Visibility.Collapsed;
        this._pieStageBorderOverlay.ZIndex = 200;
        this.BindThemeBorder(this._pieStageBorderOverlay, "Theme.Success");
        UIElement.SetGridColumn(this._pieStageBorderOverlay, 0);
        UIElement.SetGridColumnSpan(this._pieStageBorderOverlay, 2);
        this.DocumentStageContentHost.AddChild(this._pieStageBorderOverlay);

        this.InPlacePlayBanner = new Border();
        this.InPlacePlayBanner.Height = 24.0f;
        this.InPlacePlayBanner.Padding = new Thickness(8.0f, 2.0f, 6.0f, 2.0f);
        this.InPlacePlayBanner.Margin = new Thickness(0.0f, 6.0f, 0.0f, 0.0f);
        this.InPlacePlayBanner.CornerRadius = new CornerRadius(12.0f);
        this.InPlacePlayBanner.BorderThickness = new Thickness(1.0f);
        this.InPlacePlayBanner.HorizontalAlignment = HorizontalAlignment.Center;
        this.InPlacePlayBanner.VerticalAlignment = VerticalAlignment.Top;
        this.InPlacePlayBanner.Visibility = Visibility.Collapsed;
        this.InPlacePlayBanner.ZIndex = 205;
        this.BindThemeBackground(this.InPlacePlayBanner, "Theme.OverlayBg");
        this.BindThemeBorder(this.InPlacePlayBanner, "Theme.Success");
        UIElement.SetGridColumn(this.InPlacePlayBanner, 0);
        UIElement.SetGridColumnSpan(this.InPlacePlayBanner, 2);

        var playPillRow = new StackPanel();
        playPillRow.Orientation = Orientation.Horizontal;
        playPillRow.Spacing = 6.0f;
        playPillRow.VerticalAlignment = VerticalAlignment.Center;

        this._pieLiveDot = new Border();
        this._pieLiveDot.Width = 7.0f;
        this._pieLiveDot.Height = 7.0f;
        this._pieLiveDot.CornerRadius = new CornerRadius(3.5f);
        this._pieLiveDot.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(this._pieLiveDot, "Theme.Success");

        this.InPlacePlayBadgeText = new TextBlock("PLAYING · F8 Eject");
        this.InPlacePlayBadgeText.FontSize = 10.0f;
        this.InPlacePlayBadgeText.FontWeight = "Bold";
        this.InPlacePlayBadgeText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this.InPlacePlayBadgeText, "Theme.Success");

        this._btnStageEjectCam = this.MakeTinyButton("F8", "Detach Free Editor Camera while Simulation Continues (F8)", "Theme.BgInput", "Theme.TextSecondary", "eject_camera");
        this._btnStageEjectCam.Height = 18.0f;
        this._btnStageEjectCam.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this.SetIconChipContent(this._btnStageEjectCam, "eject", "F8", "Theme.TextSecondary", "Theme.TextSecondary", 10.0f);

        this._btnStageSplitGame = this.MakeTinyButton(this.LocText("BtnSplitGameView", "Split"), "Toggle Side-by-Side Scene + Game View", "Theme.BgInput", "Theme.TextSecondary", "toggle_split_game_view");
        this._btnStageSplitGame.Height = 18.0f;
        this._btnStagePopOutGame = this.MakeTinyButton(this.LocText("BtnPopOutGameView", "Pop Out"), "Pop Out Game View to Floating Window", "Theme.BgInput", "Theme.TextSecondary", "popout_game_view");
        this._btnStagePopOutGame.Height = 18.0f;

        this._btnStageStopKeep = this.MakeTinyButton(this.LocText("BtnKeepStop", "Keep & Stop"), "Stop Play Mode and Keep Live Edits (Undoable)", "Theme.Purple", "Theme.TextOnAccent", "stop_keep");
        this._btnStageStopKeep.Height = 18.0f;
        this._btnStageStopKeep.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);

        this._btnStageStopPlay = this.MakeTinyButton(this.LocText("BtnStop", "Stop"), "Stop Play (F5 or Shift+Esc). Esc goes to the game.", "Theme.Danger", "Theme.TextOnAccent", "stop");
        this._btnStageStopPlay.Height = 18.0f;
        this._btnStageStopPlay.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);

        playPillRow.AddChild(this._pieLiveDot);
        playPillRow.AddChild(this.InPlacePlayBadgeText);
        playPillRow.AddChild(this._btnStageEjectCam);
        playPillRow.AddChild(this._btnStageSplitGame);
        playPillRow.AddChild(this._btnStagePopOutGame);
        playPillRow.AddChild(this._btnStageStopKeep);
        playPillRow.AddChild(this._btnStageStopPlay);
        this.InPlacePlayBanner.Child = playPillRow;
        this.DocumentStageContentHost.AddChild(this.InPlacePlayBanner);

        root.AddChild(this.DocumentStageContentHost);
        return root;
    }

    private void BuildDirtyCloseConfirmModal() {
        var self = this;
        this.DirtyCloseConfirmPopup = this.MakeModalPopupCompatShim();

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.Warning");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(16.0f);
        card.Width = 420.0f;

        var layout = new StackPanel();
        layout.Orientation = Orientation.Vertical;
        layout.Spacing = 10.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        this._dirtyCloseTitleText = new TextBlock(this.LocText("DirtyCloseTitle", "Unsaved Document Changes"));
        this._dirtyCloseTitleText.FontSize = 13.0f;
        this._dirtyCloseTitleText.FontWeight = "Bold";
        this._dirtyCloseTitleText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._dirtyCloseTitleText, "Theme.Warning");
        UIElement.SetGridColumn(this._dirtyCloseTitleText, 0);
        var closeBtn = this.MakeIconCloseButton(this.LocText("BtnClose", "Close (Esc)"));
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseDirtyCloseConfirmModal(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(this._dirtyCloseTitleText);
        hdrRow.AddChild(closeBtn);

        this.DirtyCloseConfirmText = new TextBlock("Save changes before closing?");
        this.DirtyCloseConfirmText.FontSize = 11.5f;
        this.DirtyCloseConfirmText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this.DirtyCloseConfirmText, "Theme.TextPrimary");

        var btnRow = new StackPanel();
        btnRow.Orientation = Orientation.Horizontal;
        btnRow.Spacing = 8.0f;
        btnRow.HorizontalAlignment = HorizontalAlignment.Right;

        this._btnDirtyCloseSave = this.MakeMiniButton(this.BpLoc("BtnSaveShort", "Save", "保存"), "Save Changes & Close", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnDirtyCloseSave.Click += (object s, RoutedEventArgs e) => {
            string p = self._dirtyClosePendingPath;
            self.HostCloseDirtyCloseConfirmModal();
            if (p != null && p.Length > 0) {
                string enc = self.EncodePayloadPair("assetPath", p) + self.EncodePayloadPair("extra.action", "save");
                self.DispatchCommand("confirm_close_dirty_document", enc);
            }
        };
        this._btnDirtyCloseDiscard = this.MakeMiniButton(this.LocText("BtnDontSave", "Don't Save"), "Discard Changes & Close", "Theme.Danger", "Theme.TextOnAccent", "");
        this._btnDirtyCloseDiscard.Click += (object s, RoutedEventArgs e) => {
            string p = self._dirtyClosePendingPath;
            self.HostCloseDirtyCloseConfirmModal();
            if (p != null && p.Length > 0) {
                string enc = self.EncodePayloadPair("assetPath", p) + self.EncodePayloadPair("extra.action", "discard");
                self.DispatchCommand("confirm_close_dirty_document", enc);
            }
        };
        this._btnDirtyCloseCancel = this.MakeMiniButton(this.LocText("BtnCancel", "Cancel"), "Keep Document Open", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnDirtyCloseCancel.Click += (object s, RoutedEventArgs e) => {
            self.HostCloseDirtyCloseConfirmModal();
        };

        btnRow.AddChild(this._btnDirtyCloseSave);
        btnRow.AddChild(this._btnDirtyCloseDiscard);
        btnRow.AddChild(this._btnDirtyCloseCancel);

        layout.AddChild(hdrRow);
        layout.AddChild(this.DirtyCloseConfirmText);
        layout.AddChild(btnRow);
        card.Child = layout;
        this._dirtyCloseModalCard = card;
    }

    public void HostPromptCloseDirtyDocument(string relPath, string displayName) {
        this._dirtyClosePendingPath = relPath == null ? "" : relPath;
        if (this.DirtyCloseConfirmText != null) {
            string nm = (displayName != null && displayName.Length > 0) ? displayName : this._dirtyClosePendingPath;
            this.DirtyCloseConfirmText.Text = "Save changes to '" + nm + "' before closing?";
        }
        this.ShowStudioModal("dirty_close", this._dirtyCloseModalCard, this.DirtyCloseConfirmPopup, false);
    }

    public void HostCloseDirtyCloseConfirmModal() {
        this._dirtyClosePendingPath = "";
        this.CloseStudioModal("dirty_close");
    }

    public bool IsDirtyClosePromptVisible() {
        return this.DirtyCloseConfirmPopup != null && this.DirtyCloseConfirmPopup.IsOpen;
    }

    public void HostClearDocumentTabs() {
        this._docTabPaths = new string[0];
        this._docTabKinds = new string[0];
        this._docTabTitles = new string[0];
        this._docTabActive = new bool[0];
        this._docTabDirty = new bool[0];
        if (this.DocumentTabStrip != null) {
            this.ClearPanelChildrenSafely(this.DocumentTabStrip);
        }
    }

    public void HostAddDocumentTab(string relPath, string kindTag, string displayName, bool isActive, bool isDirty) {
        if (this._docTabPaths == null) {
            this.HostClearDocumentTabs();
        }
        this._docTabPaths.Push(relPath == null ? "" : relPath);
        this._docTabKinds.Push(kindTag == null ? "scene" : kindTag);
        this._docTabTitles.Push((displayName != null && displayName.Length > 0) ? displayName : (relPath == null ? "" : relPath));
        this._docTabActive.Push(isActive);
        this._docTabDirty.Push(isDirty);
    }

    private string DocKindBrushKey(string kindTag) {
        if (kindTag == "scene") { return "Theme.BadgeScene"; }
        if (kindTag == "xaml") { return "Theme.BadgeXaml"; }
        if (kindTag == "motion") { return "Theme.BadgeMotion"; }
        if (kindTag == "script") { return "Theme.BadgeScript"; }
        if (kindTag == "seq") { return "Theme.Danger"; }
        if (kindTag == "graph") { return "Theme.Warning"; }
        if (kindTag == "asset") { return "Theme.Info"; }
        return "Theme.TextMuted";
    }

    private string DocKindIconName(string kindTag) {
        if (kindTag == "scene") { return "scene"; }
        if (kindTag == "xaml") { return "xaml"; }
        if (kindTag == "motion") { return "motion_amob"; }
        if (kindTag == "script") { return "script_rs"; }
        if (kindTag == "seq") { return "seq"; }
        if (kindTag == "graph") { return "graph"; }
        if (kindTag == "asset") { return "material"; }
        return "file";
    }

    private ContextMenu BuildDocumentTabContextMenu(string tabPath) {
        var self = this;
        string capPath = tabPath == null ? "" : tabPath;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        var miClose = this.MakeStudioMenuItem("close", this.LocText("MenuTabClose", "Close"), "Ctrl+W", false, false, "Theme.TextSecondary");
        miClose.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
            self.DispatchCommand("close_document_tab", enc);
        };
        cm.AddItem(miClose);

        var miCloseOthers = this.MakeStudioMenuItem("close", this.LocText("MenuTabCloseOthers", "Close Others"), "", false, false, "Theme.TextSecondary");
        miCloseOthers.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
            self.DispatchCommand("close_other_document_tabs", enc);
        };
        cm.AddItem(miCloseOthers);

        var miCloseAll = this.MakeStudioMenuItem("trash", this.LocText("MenuTabCloseAll", "Close All"), "", false, false, "Theme.Danger");
        miCloseAll.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
            self.DispatchCommand("close_all_document_tabs", enc);
        };
        cm.AddItem(miCloseAll);

        cm.AddItem(this.MakeStudioMenuSeparator());

        var miSave = this.MakeStudioMenuItem("save", this.LocText("BtnSaveShort", "Save"), "Ctrl+S", false, false, "Theme.Success");
        miSave.Click += (object s, RoutedEventArgs e) => {
            string selEnc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
            if (self._activeStageDocPath != capPath) {
                self.DispatchCommand("select_document_tab", selEnc);
            }
            self.DispatchCommand("file.save", selEnc);
        };
        cm.AddItem(miSave);
        if (this._activeStageDocKind == "xaml" && this._activeStageDocPath == capPath) {
            var reload = this.MakeStudioMenuItem("folder_open", this.BpLoc("XamlReloadUndoable", "Reload from Disk (Undoable)", "从磁盘重新加载（可撤销）"), "", false, false, "Theme.TextSecondary");
            reload.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("xamlPayload", self.HostGetXamlBuffer());
                self.DispatchCommand("xaml_reload_from_disk", enc);
            };
            cm.AddItem(reload);
        }

        cm.AddItem(this.MakeStudioMenuSeparator());

        var miCopy = this.MakeStudioMenuItem("copy", this.LocText("MenuTabCopyPath", "Copy Path"), "", false, false, "Theme.TextSecondary");
        miCopy.Click += (object s, RoutedEventArgs e) => {
            Host_SetClipboardText(capPath);
            self.HostSetAssetImpactText("Copied path: " + capPath, false);
        };
        cm.AddItem(miCopy);

        var miReveal = this.MakeStudioMenuItem("folder_open", this.LocText("MenuTabRevealInProject", "Reveal in Project"), "", false, false, "Theme.AccentHover");
        miReveal.Click += (object s, RoutedEventArgs e) => {
            int sl = capPath.LastIndexOf("/");
            string folderRel = sl > 0 ? capPath.Substring(0, sl) : "";
            self.SelectAssetFolder(folderRel);
            self.HostSelectAssetPath(capPath);
            self.HostActivateDockPane("project");
            self.DispatchCommand("select_asset", self.EncodePayloadPair("assetPath", capPath));
        };
        cm.AddItem(miReveal);

        return cm;
    }

    internal void OpenDocumentTabContextMenu(UIElement target, string tabPath, float x, float y) {
        if (this._activeDocTabContextMenu != null) {
            this.CloseContextMenuSubmenus(this._activeDocTabContextMenu);
            this._activeDocTabContextMenu.IsOpen = false;
            this._activeDocTabContextMenu.DisposeSubtree();
            this._activeDocTabContextMenu = null;
        }
        ContextMenu cm = this.BuildDocumentTabContextMenu(tabPath);
        this._activeDocTabContextMenu = cm;
        cm.Open(this, x, y);
    }

    internal void OpenDocumentTabsOverflowMenu() {
        if (this._docTabsOverflowMenu != null) {
            this._docTabsOverflowMenu.IsOpen = false;
            this._docTabsOverflowMenu.DisposeSubtree();
            this._docTabsOverflowMenu = null;
        }
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        if (this._docTabPaths != null && this._docTabPaths.Length > 0) {
            for (int i = 0; i < this._docTabPaths.Length; i += 1) {
                string capP = this._docTabPaths[i];
                string ttl = this._docTabTitles[i];
                string kind = this._docTabKinds[i];
                bool act = this._docTabActive[i];
                bool drt = this._docTabDirty[i];
                string label = ttl + (drt ? "  ●" : "");
                var mi = this.MakeStudioMenuItem(
                    this.DocKindIconName(kind),
                    label,
                    "",
                    true,
                    act,
                    this.DocKindBrushKey(kind));
                mi.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("assetPath", capP) + self.EncodePayloadPair("textPayload", capP);
                    self.DispatchCommand("select_document_tab", enc);
                };
                cm.AddItem(mi);
            }
            cm.AddItem(new Separator());
        }
        var miSaveAll = this.MakeStudioMenuItem("save", this.LocText("MenuSaveAll", "Save All"), "Ctrl+Shift+S", false, false, "Theme.Success");
        miSaveAll.Click += (object s, RoutedEventArgs e) => { self.RequestSaveAll(); };
        cm.AddItem(miSaveAll);

        var miCloseSaved = this.MakeStudioMenuItem("close", this.BpLoc("MenuCloseSavedTabs", "Close All Saved Tabs", "关闭所有已保存标签"), "", false, false, "Theme.TextSecondary");
        miCloseSaved.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("close_saved_document_tabs", ""); };
        cm.AddItem(miCloseSaved);

        var miCloseAll = this.MakeStudioMenuItem("trash", this.BpLoc("MenuCloseAllTabs", "Close All Tabs", "关闭全部标签"), "", false, false, "Theme.Danger");
        miCloseAll.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("close_all_document_tabs", ""); };
        cm.AddItem(miCloseAll);

        this._docTabsOverflowMenu = cm;
        if (this._btnDocTabsOverflow != null) {
            cm.PlacementTarget = this._btnDocTabsOverflow;
        }
        cm.IsOpen = true;
    }

    internal void OnDocumentTabStripMouseMove(MouseEventArgs e) {
        if (e == null || this._docTabDragIndex < 0 || this._docTabWrapBorders == null || this._docTabWrapBorders.Length <= 1) {
            return;
        }
        if (!this._docTabDragging) {
            if (Math.Absf(e.X - this._docTabDragStartX) < 14.0f) { return; }
            this._docTabDragging = true;
        }
        int targetIdx = this._docTabDragIndex;
        for (int i = 0; i < this._docTabWrapBorders.Length; i += 1) {
            Border b = this._docTabWrapBorders[i];
            if (b == null) { continue; }
            float bw = b.ActualWidth > 1.0f ? b.ActualWidth : b.ScreenBoundsWidth;
            float midX = b.ViewportX + bw * 0.5f;
            if (i < this._docTabDragIndex && e.X < midX) {
                targetIdx = i;
                break;
            } else if (i > this._docTabDragIndex && e.X > midX) {
                targetIdx = i;
            }
        }
        if (targetIdx != this._docTabDragIndex) {
            int fromIdx = this._docTabDragIndex;
            this._docTabDragIndex = targetIdx;
            this._docTabDragStartX = e.X;
            string enc = this.EncodePayloadPair("extra.fromIndex", EditorMath.IntToStr(fromIdx))
                       + this.EncodePayloadPair("extra.toIndex", EditorMath.IntToStr(targetIdx));
            this.DispatchCommand("reorder_document_tab", enc);
        }
    }

    public void HostCommitDocumentTabs() {
        if (!this._docTabDragging) {
            this._docTabDragIndex = -1;
        }
        if (this.DocumentTabStrip == null) { return; }
        if (this._activeDocTabContextMenu != null && this._activeDocTabContextMenu.IsOpen) {
            this.CloseContextMenuSubmenus(this._activeDocTabContextMenu);
            this._activeDocTabContextMenu.IsOpen = false;
        }
        this.ClearPanelChildrenSafely(this.DocumentTabStrip);
        this._docTabWrapBorders = new Border[0];
        if (this._docTabPaths == null || this._docTabPaths.Length == 0) {
            this._docTabRevealPath = "";
            this._docTabRevealIndex = -1;
            this._docTabRevealPending = false;
            return;
        }
        var self = this;
        for (int i = 0; i < this._docTabPaths.Length; i += 1) {
            string p = this._docTabPaths[i];
            string k = this._docTabKinds[i];
            string t = this._docTabTitles[i];
            bool act = this._docTabActive[i];
            bool drt = this._docTabDirty[i];
            string capPath = p;
            int capIdx = i;

            var wrap = new Border();
            wrap.Height = 26.0f;
            wrap.CornerRadius = new CornerRadius(3.0f, 3.0f, 0.0f, 0.0f);
            wrap.BorderThickness = new Thickness(0.0f);
            this.BindThemeBorder(wrap, "Theme.Transparent");
            this.BindThemeBackground(wrap, act ? "Theme.BgPanel" : "Theme.Transparent");
            wrap.SetToolTip(p);

            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 2.0f;
            row.VerticalAlignment = VerticalAlignment.Center;

            var tabBtn = new Button();
            tabBtn.Height = 24.0f;
            tabBtn.Padding = new Thickness(8.0f, 0.0f, 4.0f, 0.0f);
            tabBtn.BorderThickness = new Thickness(0.0f);
            tabBtn.CornerRadius = new CornerRadius(0.0f);
            this.BindThemeBackground(tabBtn, "Theme.Transparent");
            this.BindThemeBorder(tabBtn, "Theme.Transparent");
            this.MarkButtonLocalChrome(tabBtn);

            var inner = new StackPanel();
            inner.Orientation = Orientation.Horizontal;
            inner.Spacing = 5.0f;
            inner.VerticalAlignment = VerticalAlignment.Center;
            inner.AddChild(this.MakeVectorIcon(this.DocKindIconName(k), 12.0f, this.DocKindBrushKey(k)));

            var lbl = new TextBlock(t);
            lbl.FontSize = 12.0f;
            lbl.FontWeight = "Medium";
            lbl.MaxWidth = 180.0f;
            lbl.TextTrimming = TextTrimming.CharacterEllipsis;
            lbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lbl, act ? "Theme.TextPrimary" : "Theme.TextMuted");
            inner.AddChild(lbl);

            if (drt) {
                var dirtyDot = new Border();
                dirtyDot.Width = 6.0f;
                dirtyDot.Height = 6.0f;
                dirtyDot.CornerRadius = new CornerRadius(3.0f);
                dirtyDot.Margin = new Thickness(2.0f, 0.0f, 0.0f, 0.0f);
                dirtyDot.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(dirtyDot, "Theme.Warning");
                inner.AddChild(dirtyDot);
            }

            tabBtn.SetContent(inner);
            tabBtn.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (e != null && e.ClickCount == 1) {
                    self._docTabDragIndex = capIdx;
                    self._docTabDragStartX = e.X;
                    self._docTabDragging = false;
                }
                if (e != null && e.ClickCount >= 2) {
                    self._docTabDragIndex = -1;
                    self._docTabDragging = false;
                    self._lastInteractedPaneId = "document_stage";
                    if (self._activeStageDocPath != capPath) {
                        string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
                        self.DispatchCommand("select_document_tab", enc);
                    }
                    if (self.MainDock != null) {
                        self.MainDock.ActivatePane("document_stage");
                        self.MainDock.ToggleMaximizeActivePane();
                    }
                    e.Handled = true;
                }
            };
            tabBtn.Click += (object s, RoutedEventArgs e) => {
                if (self._docTabDragging) {
                    self._docTabDragging = false;
                    self._docTabDragIndex = -1;
                    return;
                }
                self._docTabDragIndex = -1;
                self._lastInteractedPaneId = "document_stage";
                string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
                self.DispatchCommand("select_document_tab", enc);
            };
            tabBtn.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
                string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
                self.DispatchCommand("close_document_tab", enc);
                if (e != null) { e.Handled = true; }
            };
            Border capWrap = wrap;
            tabBtn.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                if (e != null && !e.Handled) {
                    self.OpenDocumentTabContextMenu(capWrap, capPath, e.X, e.Y);
                    e.Handled = true;
                }
            };
            row.AddChild(tabBtn);

            var closeBtn = new Button();
            closeBtn.Width = 18.0f;
            closeBtn.Height = 18.0f;
            closeBtn.Margin = new Thickness(0.0f, 0.0f, 3.0f, 0.0f);
            closeBtn.Padding = new Thickness(0.0f);
            closeBtn.BorderThickness = new Thickness(0.0f);
            closeBtn.CornerRadius = new CornerRadius(2.0f);
            closeBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            closeBtn.VerticalContentAlignment = VerticalAlignment.Center;
            this.BindThemeBackground(closeBtn, "Theme.Transparent");
            this.BindThemeBorder(closeBtn, "Theme.Transparent");
            this.MarkButtonLocalChrome(closeBtn);
            this.SetPureIconButtonContent(closeBtn, "close", "Theme.TextMuted", 8.5f);
            closeBtn.SetToolTip(this.LocText("MenuTabClose", "Close") + " " + t);
            closeBtn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
                self.DispatchCommand("close_document_tab", enc);
            };
            row.AddChild(closeBtn);

            wrap.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
                if (e != null && !e.Handled) {
                    string enc = self.EncodePayloadPair("assetPath", capPath) + self.EncodePayloadPair("textPayload", capPath);
                    self.DispatchCommand("close_document_tab", enc);
                    e.Handled = true;
                }
            };
            wrap.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                if (e != null && !e.Handled) {
                    self.OpenDocumentTabContextMenu(capWrap, capPath, e.X, e.Y);
                    e.Handled = true;
                }
            };

            if (act) {
                var tabCell = new Grid();
                var actBar = new Border();
                actBar.Height = 2.5f;
                actBar.VerticalAlignment = VerticalAlignment.Top;
                actBar.HorizontalAlignment = HorizontalAlignment.Stretch;
                actBar.IsHitTestVisible = false;
                if (k == "xaml") {
                    actBar.MarkLocalProperty("Background");
                    actBar.Background = new SolidColorBrush("#FF007ACC");
                } else {
                    this.BindThemeBackground(actBar, this.DocKindBrushKey(k));
                }
                tabCell.AddChild(row);
                tabCell.AddChild(actBar);
                wrap.Child = tabCell;
            } else {
                wrap.Child = row;
            }
            this._docTabWrapBorders.Push(wrap);
            this.DocumentTabStrip.AddChild(wrap);
        }
        int activeIndex = -1;
        for (int i = 0; i < this._docTabActive.Length; i += 1) {
            if (this._docTabActive[i]) { activeIndex = i; break; }
        }
        string activePath = activeIndex >= 0 ? this._docTabPaths[activeIndex] : "";
        if (activePath != this._docTabRevealPath || activeIndex != this._docTabRevealIndex) {
            this._docTabRevealPath = activePath;
            this._docTabRevealIndex = activeIndex;
            this._docTabRevealPending = activeIndex >= 0;
        }
    }

    internal void TickDocumentTabReveal() {
        if (!this._docTabRevealPending || this._docTabScroll == null || this._docTabWrapBorders == null) { return; }
        int index = this._docTabRevealIndex;
        if (index < 0 || index >= this._docTabWrapBorders.Length) { return; }
        float view = this._docTabScroll.ActualWidth;
        if (view <= 1.0f || !this.IsElementEffectivelyVisible(this._docTabScroll)) { return; }
        // This runs after a layout pass, so it uses real widths instead of counting
        // variable-width tabs or scrolling against the previous content extent.
        float left = 0.0f;
        float right = 0.0f;
        float measuredWidth = 0.0f;
        for (int i = 0; i < this._docTabWrapBorders.Length; i += 1) {
            float width = this._docTabWrapBorders[i].ActualWidth;
            if (width <= 1.0f) { return; }
            if (i == index) { left = measuredWidth; right = left + width; }
            measuredWidth += width;
            if (i + 1 < this._docTabWrapBorders.Length) { measuredWidth += this.DocumentTabStrip.Spacing; }
        }
        float maxOffset = this._docTabScroll.ScrollableWidth;
        if (measuredWidth > view + 1.0f && maxOffset < measuredWidth - view - 2.0f) { return; }
        float current = this._docTabScroll.HorizontalOffset;
        float target = current;
        if (right - left >= view || left < current) { target = left; }
        else if (right > current + view) { target = right - view; }
        target = Math.Clampf(target, 0.0f, maxOffset);
        if (Math.Absf(target - current) > 0.5f) {
            this._docTabScroll.ScrollToHorizontalOffset(target);
        } else {
            this._docTabRevealPending = false;
        }
    }

    public bool HostIsActiveDocumentTabVisible() {
        int i = this._docTabRevealIndex;
        if (i < 0 || i >= this._docTabWrapBorders.Length || this._docTabScroll == null) { return false; }
        Border active = this._docTabWrapBorders[i];
        if (active.ActualWidth <= 1.0f || this._docTabScroll.ActualWidth <= 1.0f) { return false; }
        float left = Visual_ScreenToLocal(this._docTabScroll.__nativeHandle, active.ViewportX, active.ViewportY, 0);
        return left >= -1.0f && left + Math.Minf(active.ActualWidth, this._docTabScroll.ActualWidth)
            <= this._docTabScroll.ActualWidth + 1.0f;
    }

    public int DocumentTabCount() {
        return this._docTabPaths != null ? this._docTabPaths.Length : 0;
    }

    public string HostGetActiveDocumentTabPath() {
        return this._activeStageDocPath == null ? "" : this._activeStageDocPath;
    }

    public int HostGetOpenDocumentTabCount() {
        return this.DocumentTabCount();
    }

    public string HostSerializeDocumentTabs() {
        if (this._docTabPaths == null || this._docTabPaths.Length == 0) {
            return "";
        }
        string outStr = "";
        for (int i = 0; i < this._docTabPaths.Length; i += 1) {
            if (i > 0) { outStr = outStr + " | "; }
            string title = (this._docTabTitles != null && i < this._docTabTitles.Length) ? this._docTabTitles[i] : this._docTabPaths[i];
            bool dirty = (this._docTabDirty != null && i < this._docTabDirty.Length) ? this._docTabDirty[i] : false;
            outStr = outStr + title + (dirty ? " ●" : "");
        }
        return outStr;
    }

    private bool ShouldShowStageBreadcrumbBar() {
        int pathDepth = this._breadcrumbPaths != null ? this._breadcrumbPaths.Length : 0;
        int labelDepth = this._breadcrumbLabels != null ? this._breadcrumbLabels.Length : 0;
        if (pathDepth >= 2 || labelDepth >= 2) { return true; }
        if (this._xamlIsolationActive) { return true; }
        if (this.PrefabIsolationBanner != null && this.PrefabIsolationBanner.Visibility == Visibility.Visible) { return true; }
        return false;
    }

    public void SyncBreadcrumbBarVisibility() {
        if (this.BreadcrumbBar == null) { return; }
        bool show = this.ShouldShowStageBreadcrumbBar();
        this.BreadcrumbBar.Height = 24.0f;
        this.BreadcrumbBar.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
    }

    public void HostSetBreadcrumbs(string pathsPipe, string labelsPipe, string kindsPipe, bool liveBackdrop) {
        this._breadcrumbPaths = (pathsPipe != null && pathsPipe.Length > 0) ? pathsPipe.Split("|") : new string[0];
        this._breadcrumbLabels = (labelsPipe != null && labelsPipe.Length > 0) ? labelsPipe.Split("|") : new string[0];
        this._breadcrumbKinds = (kindsPipe != null && kindsPipe.Length > 0) ? kindsPipe.Split("|") : new string[0];
        this.HostSetLiveBackdropState(liveBackdrop);

        if (this.DocumentBreadcrumbText != null) {
            string stackTxt = this.HostGetBreadcrumbStack();
            string docTitle = this._activeStageDocTitle == null ? "" : this._activeStageDocTitle;
            this.DocumentBreadcrumbText.Text = (stackTxt != null && stackTxt.Length > 0) ? stackTxt : (docTitle.Length > 0 ? docTitle : "No Document Open");
            this.DocumentBreadcrumbText.Visibility = this._breadcrumbLabels.Length > 0 ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._breadcrumbSegmentsPanel != null) {
            this.ClearPanelChildrenSafely(this._breadcrumbSegmentsPanel);
            var self = this;
            for (int i = 0; i < this._breadcrumbLabels.Length; i += 1) {
                if (i > 0) {
                    Path chev = this.MakeVectorIcon("chevron_right", 9.0f, "Theme.TextMuted");
                    this._breadcrumbSegmentsPanel.AddChild(chev);
                }
                int capIdx = i;
                string segLbl = this._breadcrumbLabels[i];
                string segKind = (this._breadcrumbKinds != null && i < this._breadcrumbKinds.Length) ? this._breadcrumbKinds[i] : "";
                bool isLast = (i == this._breadcrumbLabels.Length - 1);
                var segBtn = new Button();
                segBtn.Height = 20.0f;
                segBtn.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
                segBtn.BorderThickness = new Thickness(0.0f);
                segBtn.CornerRadius = new CornerRadius(3.0f);
                segBtn.FontSize = 10.5f;
                segBtn.FontWeight = isLast ? "Bold" : "Normal";
                this.BindThemeBackground(segBtn, isLast ? "Theme.AccentSubtle" : "Theme.Transparent");
                this.MarkButtonLocalChrome(segBtn);
                this.SetIconChipContent(
                    segBtn,
                    this.DocKindIconName(segKind),
                    segLbl,
                    this.DocKindBrushKey(segKind),
                    isLast ? "Theme.TextPrimary" : "Theme.TextSecondary",
                    10.5f);
                if (!isLast) {
                    segBtn.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("breadcrumb_pop_to", self.EncodePayloadPair("extra.index", EditorMath.IntToStr(capIdx)));
                    };
                }
                this._breadcrumbSegmentsPanel.AddChild(segBtn);
            }
            if (liveBackdrop && this._breadcrumbLabels.Length >= 2) {
                var bdChip = new Button();
                bdChip.Height = 19.0f;
                bdChip.Margin = new Thickness(6.0f, 0.0f, 0.0f, 0.0f);
                bdChip.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
                bdChip.BorderThickness = new Thickness(0.0f);
                bdChip.CornerRadius = new CornerRadius(3.0f);
                this.MarkButtonLocalChrome(bdChip);
                bdChip.Background = new SolidColorBrush("#FF007ACC");
                this.SetIconChipContent(bdChip, "scene", "3D Backdrop", "Theme.TextOnAccent", "Theme.TextOnAccent", 10.0f);
                bdChip.SetToolTip("Live 3D Scene Backdrop Active (Click to Toggle)");
                bdChip.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("toggle_live_backdrop", self.EncodePayloadPair("extra.enabled", "0"));
                };
                this._breadcrumbSegmentsPanel.AddChild(bdChip);
            }
        }
        this.SyncBreadcrumbBarVisibility();
    }

    public string HostGetBreadcrumbStack() {
        if (this._breadcrumbLabels != null && this._breadcrumbLabels.Length > 0) {
            string res = "";
            for (int i = 0; i < this._breadcrumbLabels.Length; i += 1) {
                if (i > 0) { res = res + " > "; }
                res = res + this._breadcrumbLabels[i];
            }
            return res;
        }
        return this._activeStageDocTitle == null ? "" : this._activeStageDocTitle;
    }

    public void HostSetLiveBackdropState(bool enabled) {
        this._liveBackdropEnabled = enabled;
        this.SetXaml3DBackdrop(enabled);
        this._motionLiveBackdropEnabled = enabled;
        this._motionLiveBackdropLabel = enabled ? "HUD" : "OFF";
        this.RefreshMotionStageChrome();
        this.SyncAllSplitRsStageButtons();
    }

    public void HostSetSplitRsState(bool active, string relPath, string code, bool needsCreateOrSelect, string suggestedRel, string candidateScriptsPipe) {
        this._splitRsActive = active;
        this._splitRsPath = relPath == null ? "" : relPath;
        this._splitRsNeedsPrompt = needsCreateOrSelect;
        this._splitRsSuggestedRel = suggestedRel == null ? "" : suggestedRel;
        this._splitRsCandidateCsv = candidateScriptsPipe == null ? "" : candidateScriptsPipe;
        if (active && !needsCreateOrSelect && this.CodeWorkbench != null) {
            this.CodeWorkbench.Language = "rs";
            this.CodeWorkbench.Text = code == null ? "" : code;
        }
        this.RefreshSplitRsPaneChrome();
        this.SyncDocumentStageVisibility();
    }

    public string HostGetSplitRsBuffer() {
        return this.CodeWorkbench != null ? this.CodeWorkbench.Text : "";
    }

    public void HostSetDocumentStageMode(string kindTag, string relPath, string displayName) {
        string k = (kindTag == null || kindTag.Length == 0) ? "empty" : kindTag;
        this._activeStageDocKind = k;
        if (k != "xaml") { this.HostCheckXamlDataPanelScope(""); }
        this._activeStageDocPath = relPath == null ? "" : relPath;
        this._activeStageDocTitle = (displayName != null && displayName.Length > 0) ? displayName : this._activeStageDocPath;

        if (this.DocumentBreadcrumbText != null) {
            this.DocumentBreadcrumbText.Text = this._activeStageDocTitle.Length > 0 ? this._activeStageDocTitle : "No Document Open";
        }
        this.SyncDocumentStageVisibility();
        this.SyncAnimationDeckForDocumentKind();
        if (this.MainDock != null) {
            if (k == "motion" || k == "seq") {
                this.MainDock.ActivatePane("animation");
            } else if (k == "graph" || k == "script" || k == "empty" || k == "asset") {
                this.MainDock.ActivatePane("diagnostics");
            } else if (k == "scene" && !this._animHasSceneSeq) {
                string curBottom = this.ActivePaneIdForZone(DockZone.Bottom);
                if (!this._tmEnabled && !this._vpTilemapPaintActive &&
                    curBottom != "tilemap_palette" && (curBottom == "animation" || curBottom.Length == 0)) {
                    this.MainDock.ActivatePane("diagnostics");
                }
            }
        }
        this.RebuildProjectXamlResourcesList();
        if (k == "scene" || k == "asset") { this.HostSetHierarchyContext("scene", this._activeStageDocTitle); }
        else if (k == "xaml") { this.HostSetHierarchyContext("xaml", this._activeStageDocTitle); }
        else if (k == "script") { this.HostSetHierarchyContext("script", this._activeStageDocTitle); }
        else if (k == "graph") { this.HostSetHierarchyContext("graph", this._activeStageDocTitle); }
        else if (k == "motion") { this.HostSetHierarchyContext("motion", this._activeStageDocTitle); }
        else if (k == "seq") { this.HostSetHierarchyContext("seq", this._activeStageDocTitle); }
        else if (k == "empty") { this.HostSetHierarchyContext("empty", "No Document"); }
    }

    private void SyncDocumentStageVisibility() {
        string k = this._activeStageDocKind;
        bool fullInPlacePlay = this._inPlacePlayActive && !this._pieEjected && !this._splitGameViewActive;
        bool showEditor = !fullInPlacePlay;
        bool showSplitRs = showEditor && !this._splitGameViewActive && this._splitRsActive && k != "script" && k != "empty" && k != "asset";
        bool pieOverlayVisible = this._inPlacePlayActive || this._splitGameViewActive;
        string pieStateTok = this._pieEjected ? "Theme.Warning" : "Theme.Success";

        if (this.DocumentStageContentHost != null) {
            this.DocumentStageContentHost.SetColumnDefinitions((this._splitGameViewActive || showSplitRs) ? "*,*" : "*,0");
        }
        this.SyncBreadcrumbBarVisibility();
        if (this._pieStageBorderOverlay != null) {
            this._pieStageBorderOverlay.Visibility = pieOverlayVisible ? Visibility.Visible : Visibility.Collapsed;
            this.BindThemeBorder(this._pieStageBorderOverlay, pieStateTok);
        }
        if (this.InPlacePlayBanner != null) {
            this.InPlacePlayBanner.Visibility = pieOverlayVisible ? Visibility.Visible : Visibility.Collapsed;
            this.BindThemeBorder(this.InPlacePlayBanner, pieStateTok);
        }
        if (this._pieLiveDot != null) {
            this.BindThemeBackground(this._pieLiveDot, pieStateTok);
        }
        if (this.InPlacePlayBadgeText != null) {
            this.BindThemeForeground(this.InPlacePlayBadgeText, pieStateTok);
        }
        if (this._btnStageEjectCam != null) {
            this.BindThemeBackground(this._btnStageEjectCam, this._pieEjected ? "Theme.Warning" : "Theme.BgInput");
            string ejFg = this._pieEjected ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetIconChipContent(this._btnStageEjectCam, "eject", "F8", ejFg, ejFg, 10.0f);
        }
        if (this._btnStageSplitGame != null) {
            this.BindThemeBackground(this._btnStageSplitGame, this._splitGameViewActive ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnStageSplitGame, this._splitGameViewActive ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }

        if (this.PaneRootViewport != null) {
            this.PaneRootViewport.Visibility = (showEditor && k == "scene") ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.PaneRootAssetStage != null) {
            this.PaneRootAssetStage.Visibility = (showEditor && k == "asset") ? Visibility.Visible : Visibility.Collapsed;
            if (showEditor && k == "asset") {
                this.SyncAssetStagePaneVisuals();
            }
        }
        if (this.PaneRootSequencerStage != null) {
            this.PaneRootSequencerStage.Visibility = (showEditor && k == "seq") ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.PaneRootXaml != null) {
            this.PaneRootXaml.Visibility = (showEditor && k == "xaml") ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.PaneRootScript != null) {
            if (showSplitRs) {
                UIElement.SetGridColumn(this.PaneRootScript, 1);
                this.PaneRootScript.Visibility = Visibility.Visible;
            } else {
                UIElement.SetGridColumn(this.PaneRootScript, 0);
                this.PaneRootScript.Visibility = (showEditor && k == "script") ? Visibility.Visible : Visibility.Collapsed;
            }
        }
        if (this.PaneRootGraph != null) {
            this.PaneRootGraph.Visibility = (showEditor && k == "graph") ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.PaneRootMotionStage != null) {
            this.PaneRootMotionStage.Visibility = (showEditor && k == "motion") ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._emptyStagePlaceholder != null) {
            this._emptyStagePlaceholder.Visibility = (showEditor && k == "empty") ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.PaneRootGameViewport != null) {
            bool showGame = (this._inPlacePlayActive && !this._pieEjected) || this._splitGameViewActive;
            UIElement.SetGridColumn(this.PaneRootGameViewport, this._splitGameViewActive ? 1 : 0);
            this.PaneRootGameViewport.Visibility = showGame ? Visibility.Visible : Visibility.Collapsed;
        }
        this.RefreshSplitRsPaneChrome();
        this.SyncAllSplitRsStageButtons();
        this.SyncToolbarDynamicThemeBrushes();
    }

    public void HostEnterInPlacePlay(bool isExternal) {
        this._inPlacePlayActive = true;
        this._pieEjected = false;
        this._inPlacePlayExternal = isExternal;
        if (this._btnStageStopKeep != null) {
            this._btnStageStopKeep.Visibility = isExternal ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.InPlacePlayBadgeText != null) {
            this.InPlacePlayBadgeText.Text = isExternal ? "PLAYING · F8 Eject" : "PLAYING · UI Sandbox";
        }
        this.HostHideBottomDeckTab("tilemap_palette");
        if (this.TilemapBrushesDrawer != null) {
            this.TilemapBrushesDrawer.Visibility = Visibility.Collapsed;
        }
        this.SyncDocumentStageVisibility();
    }

    private Grid BuildAssetStagePane() {
        var self = this;
        this._assetStageTexZoom = 1.0f;
        this._assetStageTexFitMode = true;
        this._texStageDragMode = 0;
        var host = new Grid();
        host.SetRowDefinitions("32,*");
        this.BindThemeBackground(host, "Theme.BgCanvas");

        var hdr = new Border();
        hdr.Height = 32.0f;
        hdr.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        hdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(hdr, "Theme.BgHeader");
        this.BindThemeBorder(hdr, "Theme.Border");
        UIElement.SetGridRow(hdr, 0);

        var hdrGrid = new Grid();
        hdrGrid.SetColumnDefinitions("Auto,*,Auto");
        hdrGrid.ColumnSpacing = 8.0f;

        var leftRow = new StackPanel();
        leftRow.Orientation = Orientation.Horizontal;
        leftRow.Spacing = 6.0f;
        leftRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(leftRow, 0);

        this._btnAssetStageBackScene = this.MakeTinyButton(this.LocText("BtnBackToScene", "Scene"), "Return to Active Scene Tab", "Theme.BgInput", "Theme.AccentHover", "");
        this._btnAssetStageBackScene.Height = 22.0f;
        this.SetIconChipContent(this._btnAssetStageBackScene, "chevron_left", this.LocText("BtnBackToScene", "Scene"), "Theme.AccentHover", "Theme.AccentHover", 10.5f);
        this._btnAssetStageBackScene.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("return_to_active_scene", "");
        };

        var badgeBorder = new Border();
        badgeBorder.CornerRadius = new CornerRadius(3.0f);
        badgeBorder.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        badgeBorder.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(badgeBorder, "Theme.AccentSubtle");
        this._assetStageKindBadge = new TextBlock("ASSET");
        this._assetStageKindBadge.FontSize = 10.0f;
        this._assetStageKindBadge.FontWeight = "Bold";
        this.BindThemeForeground(this._assetStageKindBadge, "Theme.AccentHover");
        badgeBorder.Child = this._assetStageKindBadge;

        this._assetStageTitleText = new TextBlock("");
        this._assetStageTitleText.FontSize = 11.5f;
        this._assetStageTitleText.FontWeight = "SemiBold";
        this._assetStageTitleText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._assetStageTitleText, "Theme.TextPrimary");

        leftRow.AddChild(this._btnAssetStageBackScene);
        leftRow.AddChild(badgeBorder);
        leftRow.AddChild(this._assetStageTitleText);

        this._assetStageMetaText = new TextBlock("");
        this._assetStageMetaText.FontSize = 10.5f;
        this._assetStageMetaText.Margin = new Thickness(10.0f, 0.0f, 8.0f, 0.0f);
        this._assetStageMetaText.VerticalAlignment = VerticalAlignment.Center;
        this._assetStageMetaText.HorizontalAlignment = HorizontalAlignment.Left;
        this.BindThemeForeground(this._assetStageMetaText, "Theme.TextMuted");
        UIElement.SetGridColumn(this._assetStageMetaText, 1);

        var rightRow = new StackPanel();
        rightRow.Orientation = Orientation.Horizontal;
        rightRow.Spacing = 6.0f;
        rightRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightRow, 2);

        this._btnAssetStageSecondary = this.MakeTinyButton("", "", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnAssetStageSecondary.Height = 22.0f;
        this._btnAssetStageSecondary.Visibility = Visibility.Collapsed;
        this._btnAssetStageSecondary.Click += (object s, RoutedEventArgs e) => {
            string k = self._inspectedAssetKindUi;
            if (k == "Audio") { self.DispatchCommand("audio_preview_stop", ""); }
            else if (k == "MeshGltf") { self.DispatchCommand("gltf_preview_toggle_play", ""); }
            else if (k == "Material") { self.DispatchCommand("mat_open_shader_graph", ""); }
        };

        this._btnAssetStagePrimary = this.MakeTinyButton("", "", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnAssetStagePrimary.Height = 22.0f;
        this._btnAssetStagePrimary.Click += (object s, RoutedEventArgs e) => {
            string k = self._inspectedAssetKindUi;
            if (k == "MeshGltf") { self.DispatchCommand("gltf_instantiate_in_scene", ""); }
            else if (k == "Material") { self.DispatchCommand("mat_save", ""); }
            else if (k == "Texture") { self.DispatchCommand("tex_save_import", ""); }
            else if (k == "Audio") { self.DispatchCommand("audio_preview_play", ""); }
        };

        rightRow.AddChild(this._btnAssetStageSecondary);
        rightRow.AddChild(this._btnAssetStagePrimary);

        hdrGrid.AddChild(leftRow);
        hdrGrid.AddChild(this._assetStageMetaText);
        hdrGrid.AddChild(rightRow);
        hdr.Child = hdrGrid;

        var body = new Grid();
        UIElement.SetGridRow(body, 1);

        this._assetStagePreviewBox = new Border();
        this._assetStagePreviewBox.Width = 400.0f;
        this._assetStagePreviewBox.Height = 400.0f;
        this._assetStagePreviewBox.HorizontalAlignment = HorizontalAlignment.Center;
        this._assetStagePreviewBox.VerticalAlignment = VerticalAlignment.Center;
        this._assetStagePreviewBox.CornerRadius = new CornerRadius(6.0f);
        this._assetStagePreviewBox.BorderThickness = new Thickness(1.0f);
        this._assetStagePreviewBox.Padding = new Thickness(4.0f);
        this.BindThemeBackground(this._assetStagePreviewBox, "Theme.BgPanel");
        this.BindThemeBorder(this._assetStagePreviewBox, "Theme.BorderStrong");

        var prevGrid = new Grid();
        this._assetStagePreviewImage = new Image();
        this._assetStagePreviewImage.FlowDirection = "LeftToRight";
        this._assetStagePreviewImage.Source = "viewport://asset_preview";
        this._assetStagePreviewImage.Width = 390.0f;
        this._assetStagePreviewImage.Height = 390.0f;
        this._assetStagePreviewImage.Stretch = Stretch.Uniform;

        prevGrid.AddChild(this._assetStagePreviewImage);
        this._assetStagePreviewBox.Child = prevGrid;
        this.WirePreviewOrbitHandlers(this._assetStagePreviewBox, "asset_preview_orbit");

        // Spacious Interactive Texture & Sprite Sheet Slicer Stage
        this._assetStageTexHost = new Grid();
        this._assetStageTexHost.SetRowDefinitions("Auto,*");
        this._assetStageTexHost.Visibility = Visibility.Collapsed;

        var texToolbar = new Border();
        this.BindThemeBackground(texToolbar, "Theme.BgPanel");
        this.BindThemeBorder(texToolbar, "Theme.Border");
        texToolbar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        texToolbar.Padding = new Thickness(10.0f, 5.0f, 10.0f, 5.0f);

        var texToolRow = new StackPanel();
        texToolRow.Orientation = Orientation.Horizontal;
        texToolRow.Spacing = 6.0f;

        var btnZoomOut = this.MakeTinyButton("-", "Zoom Out", "Theme.BgInput", "Theme.TextPrimary", "");
        btnZoomOut.Click += (object s, RoutedEventArgs e) => {
            self._assetStageTexFitMode = false;
            self._assetStageTexZoom = Math.Clampf(self._assetStageTexZoom / 1.25f, 0.25f, 6.0f);
            self.SyncAssetStageTexCanvasSize();
        };
        var btnZoomFit = this.MakeTinyButton(this.LocText("BtnZoomFit", "Fit"), "Fit Texture to Stage", "Theme.BgInput", "Theme.AccentHover", "");
        btnZoomFit.Click += (object s, RoutedEventArgs e) => {
            self._assetStageTexFitMode = true;
            self.SyncAssetStageTexCanvasSize();
        };
        var btnZoom100 = this.MakeTinyButton("100%", "Actual Pixel Size (1:1)", "Theme.BgInput", "Theme.TextSecondary", "");
        btnZoom100.Click += (object s, RoutedEventArgs e) => {
            self._assetStageTexFitMode = false;
            self._assetStageTexZoom = 1.0f;
            self.SyncAssetStageTexCanvasSize();
        };
        var btnZoomIn = this.MakeTinyButton("+", "Zoom In", "Theme.BgInput", "Theme.TextPrimary", "");
        btnZoomIn.Click += (object s, RoutedEventArgs e) => {
            self._assetStageTexFitMode = false;
            self._assetStageTexZoom = Math.Clampf(self._assetStageTexZoom * 1.25f, 0.25f, 6.0f);
            self.SyncAssetStageTexCanvasSize();
        };
        this._assetStageTexZoomText = new TextBlock("Fit");
        this._assetStageTexZoomText.FontSize = 10.5f;
        this._assetStageTexZoomText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._assetStageTexZoomText, "Theme.TextMuted");

        var sepTex = new Border();
        sepTex.Width = 1.0f;
        sepTex.Height = 16.0f;
        this.BindThemeBackground(sepTex, "Theme.Border");

        var btnStageAuto = this.MakeTinyButton(this.LocText("BtnAutoSlice", "Auto Slice"), this.LocText("TipAutoSlice", "Automatically detect sprite islands by alpha channel"), "Theme.BgInput", "Theme.AccentHover", "");
        btnStageAuto.Click += (object s, RoutedEventArgs e) => {
            string ath = self._texAlphaThreshBox != null ? self._texAlphaThreshBox.Text : "10";
            self.DispatchCommand("tex_slice_auto", self.EncodePayloadPair("textPayload", ath + ",4,1"));
        };
        var btnStageGrid = this.MakeTinyButton(this.LocText("BtnSliceGrid", "Slice Grid"), this.LocText("TipSliceGrid", "Slice Sprite Sheet by Uniform Grid"), "Theme.BgInput", "Theme.TextPrimary", "");
        btnStageGrid.Click += (object s, RoutedEventArgs e) => {
            string cols = self._texColsBox != null ? self._texColsBox.Text : "4";
            string rows = self._texRowsBox != null ? self._texRowsBox.Text : "4";
            string pad = self._texPadBox != null ? self._texPadBox.Text : "0";
            string mrg = self._texMarginBox != null ? self._texMarginBox.Text : "0";
            self.DispatchCommand("tex_slice_grid", self.EncodePayloadPair("textPayload", cols + "," + rows + "," + pad + "," + mrg));
        };
        var btnStageAdd = this.MakeTinyButton("+ Slice", this.LocText("TipAddSlice", "Add New Sprite Slice"), "Theme.BgInput", "Theme.Success", "");
        btnStageAdd.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tex_slice_add", ""); };
        var btnStageDel = this.MakeTinyButton(this.LocText("BtnDelSlice", "Del"), this.LocText("TipDelSlice", "Delete Selected Slice"), "Theme.BgInput", "Theme.Danger", "");
        btnStageDel.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tex_slice_delete", self.EncodePayloadPair("extra.index", EditorMath.IntToStr(self._texSelectedSliceIdx)));
        };

        this._assetStageTexReadout = new TextBlock("Click slice to select · Drag box/corners to adjust · Wheel to zoom · Alt+Drag to pan");
        this._assetStageTexReadout.FontSize = 10.0f;
        this._assetStageTexReadout.VerticalAlignment = VerticalAlignment.Center;
        this._assetStageTexReadout.Margin = new Thickness(8.0f, 0.0f, 0.0f, 0.0f);
        this.BindThemeForeground(this._assetStageTexReadout, "Theme.TextMuted");

        texToolRow.AddChild(btnZoomOut);
        texToolRow.AddChild(btnZoomFit);
        texToolRow.AddChild(btnZoom100);
        texToolRow.AddChild(btnZoomIn);
        texToolRow.AddChild(this._assetStageTexZoomText);
        texToolRow.AddChild(sepTex);
        texToolRow.AddChild(btnStageAuto);
        texToolRow.AddChild(btnStageGrid);
        texToolRow.AddChild(btnStageAdd);
        texToolRow.AddChild(btnStageDel);
        texToolRow.AddChild(this._assetStageTexReadout);
        texToolbar.Child = texToolRow;
        UIElement.SetGridRow(texToolbar, 0);

        this._assetStageTexScroll = new ScrollViewer();
        this._assetStageTexScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._assetStageTexScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._assetStageTexScroll.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._assetStageTexScroll.VerticalAlignment = VerticalAlignment.Stretch;
        this._assetStageTexScroll.Padding = new Thickness(12.0f);
        this.BindThemeBackground(this._assetStageTexScroll, "Theme.BgCanvas");
        UIElement.SetGridRow(this._assetStageTexScroll, 1);

        this._assetStageTexStageGrid = new Grid();
        this._assetStageTexStageGrid.HorizontalAlignment = HorizontalAlignment.Center;
        this._assetStageTexStageGrid.VerticalAlignment = VerticalAlignment.Center;

        this._assetStageTexImage = new Image();
        this._assetStageTexImage.FlowDirection = "LeftToRight";
        this._assetStageTexImage.Source = "viewport://asset_preview";
        this._assetStageTexImage.Width = 640.0f;
        this._assetStageTexImage.Height = 360.0f;
        this._assetStageTexImage.Stretch = Stretch.Uniform;

        this._assetStageSliceCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAssetStageSliceOverlay(dc);
        });
        this._assetStageSliceCanvas.FlowDirection = "LeftToRight";
        this._assetStageSliceCanvas.Width = 640.0f;
        this._assetStageSliceCanvas.Height = 360.0f;
        this._assetStageSliceCanvas.IsHitTestVisible = true;
        this._assetStageSliceCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => { self.OnAssetStageTexMouseDown(e); };
        this._assetStageSliceCanvas.MouseMiddleButtonDown += (object s, MouseButtonEventArgs e) => { self.OnAssetStageTexPanStart(e); };
        this._assetStageSliceCanvas.MouseMove += (object s, MouseEventArgs e) => { self.OnAssetStageTexMouseMove(e); };
        this._assetStageSliceCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => { self.OnAssetStageTexMouseUp(e); };
        this._assetStageSliceCanvas.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => { self.OnAssetStageTexPanEnd(e); };
        this._assetStageSliceCanvas.MouseWheel += (object s, MouseWheelEventArgs e) => { self.OnAssetStageTexMouseWheel(e); };

        this._assetStageTexStageGrid.AddChild(this._assetStageTexImage);
        this._assetStageTexStageGrid.AddChild(this._assetStageSliceCanvas);
        this._assetStageTexScroll.Content = this._assetStageTexStageGrid;

        this._assetStageTexHost.AddChild(texToolbar);
        this._assetStageTexHost.AddChild(this._assetStageTexScroll);

        this._assetStageWaveformBox = new Border();
        this._assetStageWaveformBox.Height = 200.0f;
        this._assetStageWaveformBox.Margin = new Thickness(32.0f);
        this._assetStageWaveformBox.VerticalAlignment = VerticalAlignment.Center;
        this._assetStageWaveformBox.CornerRadius = new CornerRadius(6.0f);
        this._assetStageWaveformBox.BorderThickness = new Thickness(1.0f);
        this._assetStageWaveformBox.Padding = new Thickness(4.0f);
        this._assetStageWaveformBox.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(this._assetStageWaveformBox, "Theme.BgPanel");
        this.BindThemeBorder(this._assetStageWaveformBox, "Theme.BorderStrong");

        this._assetStageWaveformCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAssetStageWaveformCanvas(dc);
        });
        this._assetStageWaveformCanvas.FlowDirection = "LeftToRight";
        this._assetStageWaveformCanvas.Height = 190.0f;
        this._assetStageWaveformCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            float w = self._assetStageWaveformCanvas.ActualWidth > 20.0f ? self._assetStageWaveformCanvas.ActualWidth : 480.0f;
            if (ParseUtil.IsValidHandle(self._assetStageWaveformCanvas.__nativeHandle)) {
                float lx = Visual_ScreenToLocal(self._assetStageWaveformCanvas.__nativeHandle, e.X, e.Y, 0);
                self._audioScrubNorm = Math.Clampf(lx / w, 0.0f, 1.0f);
                self._assetStageWaveformCanvas.InvalidateDraw();
                if (self.AudioWaveformCanvas != null) { self.AudioWaveformCanvas.InvalidateDraw(); }
                string scrubEnc = self.EncodePayloadPair("floatVal", self.FloatToStr(self._audioScrubNorm)) +
                                  self.EncodePayloadPair("extra.floatPayload", self.FloatToStr(self._audioScrubNorm));
                self.DispatchCommand("audio_preview_scrub", scrubEnc);
                e.Handled = true;
            }
        };
        this._assetStageWaveformBox.Child = this._assetStageWaveformCanvas;

        body.AddChild(this._assetStagePreviewBox);
        body.AddChild(this._assetStageTexHost);
        body.AddChild(this._assetStageWaveformBox);

        host.AddChild(hdr);
        host.AddChild(body);
        this.PaneRootAssetStage = host;
        return host;
    }

    internal void SyncAssetStageTexCanvasSize() {
        if (this._assetStageTexImage == null || this._assetStageSliceCanvas == null) { return; }
        float tw = this._texWVal > 0 ? (float)this._texWVal : 512.0f;
        float th = this._texHVal > 0 ? (float)this._texHVal : 512.0f;
        float zm = this._assetStageTexZoom;
        if (this._assetStageTexFitMode) {
            float availW = (this._assetStageTexScroll != null && this._assetStageTexScroll.ActualWidth > 80.0f) ? (this._assetStageTexScroll.ActualWidth - 32.0f) : 720.0f;
            float availH = (this._assetStageTexScroll != null && this._assetStageTexScroll.ActualHeight > 80.0f) ? (this._assetStageTexScroll.ActualHeight - 32.0f) : 440.0f;
            float sx = availW / tw;
            float sy = availH / th;
            zm = Math.Clampf(sx < sy ? sx : sy, 0.15f, 6.0f);
            this._assetStageTexZoom = zm;
        }
        float dw = Math.Maxf(64.0f, tw * zm);
        float dh = Math.Maxf(64.0f, th * zm);
        this._assetStageTexImage.Width = dw;
        this._assetStageTexImage.Height = dh;
        this._assetStageSliceCanvas.Width = dw;
        this._assetStageSliceCanvas.Height = dh;
        if (this._assetStageTexStageGrid != null) {
            this._assetStageTexStageGrid.Width = dw;
            this._assetStageTexStageGrid.Height = dh;
        }
        if (this._assetStageTexZoomText != null) {
            int pct = (int)(zm * 100.0f + 0.5f);
            this._assetStageTexZoomText.Text = this._assetStageTexFitMode ? ("Fit (" + EditorMath.IntToStr(pct) + "%)") : (EditorMath.IntToStr(pct) + "%");
        }
        this._assetStageSliceCanvas.InvalidateDraw();
    }

    internal void OnAssetStageTexPanStart(MouseButtonEventArgs e) {
        if (e == null || this._assetStageTexScroll == null || this._assetStageSliceCanvas == null) { return; }
        Point mp = e.GetPosition(this._assetStageTexScroll);
        this._texStageDragMode = 7;
        this._texStageDragStartX = mp.X;
        this._texStageDragStartY = mp.Y;
        this._texStagePanStartH = this._assetStageTexScroll.HorizontalOffset;
        this._texStagePanStartV = this._assetStageTexScroll.VerticalOffset;
        this._assetStageSliceCanvas.CaptureMouse();
        e.Handled = true;
    }

    internal void OnAssetStageTexPanEnd(MouseButtonEventArgs e) {
        if (this._texStageDragMode == 7) {
            this._texStageDragMode = 0;
            if (this._assetStageSliceCanvas != null) { this._assetStageSliceCanvas.ReleaseMouseCapture(); }
            if (e != null) { e.Handled = true; }
        }
    }

    internal void OnAssetStageTexMouseWheel(MouseWheelEventArgs e) {
        if (e == null) { return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        if (Math.Absf(dy) > 0.001f) {
            float factor = dy > 0.0f ? 1.18f : (1.0f / 1.18f);
            this._assetStageTexFitMode = false;
            this._assetStageTexZoom = Math.Clampf(this._assetStageTexZoom * factor, 0.15f, 8.0f);
            this.SyncAssetStageTexCanvasSize();
            e.Handled = true;
        }
    }

    internal void OnAssetStageTexMouseDown(MouseButtonEventArgs e) {
        if (e == null || this._assetStageSliceCanvas == null) { return; }
        if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt())) {
            this.OnAssetStageTexPanStart(e);
            return;
        }
        float cw = this._assetStageSliceCanvas.ActualWidth > 20.0f ? this._assetStageSliceCanvas.ActualWidth : this._assetStageSliceCanvas.Width;
        float ch = this._assetStageSliceCanvas.ActualHeight > 20.0f ? this._assetStageSliceCanvas.ActualHeight : this._assetStageSliceCanvas.Height;
        float ox = 0.0f; float oy = 0.0f; float dw = cw; float dh = ch;
        this.ComputeTextureUniformFit(cw, ch, ref ox, ref oy, ref dw, ref dh);
        Point pt = e.GetPosition(this._assetStageSliceCanvas);

        int si = this._texSelectedSliceIdx;
        if (si >= 0 && this._texSliceU0 != null && si < this._texSliceU0.Length) {
            float x0 = ox + this._texSliceU0[si] * dw;
            float y0 = oy + this._texSliceV0[si] * dh;
            float x1 = ox + this._texSliceU1[si] * dw;
            float y1 = oy + this._texSliceV1[si] * dh;
            float pivX = (this._texSlicePivX != null && si < this._texSlicePivX.Length) ? this._texSlicePivX[si] : 0.5f;
            float pivY = (this._texSlicePivY != null && si < this._texSlicePivY.Length) ? this._texSlicePivY[si] : 0.5f;
            float cx = x0 + pivX * Math.Maxf(1.0f, x1 - x0);
            float cy = y0 + pivY * Math.Maxf(1.0f, y1 - y0);

            int mode = 0;
            if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()) || (Math.Absf(pt.X - cx) <= 6.5f && Math.Absf(pt.Y - cy) <= 6.5f)) {
                mode = 6;
            } else if (Math.Absf(pt.X - x0) <= 8.0f && Math.Absf(pt.Y - y0) <= 8.0f) { mode = 2; }
            else if (Math.Absf(pt.X - x1) <= 8.0f && Math.Absf(pt.Y - y0) <= 8.0f) { mode = 3; }
            else if (Math.Absf(pt.X - x0) <= 8.0f && Math.Absf(pt.Y - y1) <= 8.0f) { mode = 4; }
            else if (Math.Absf(pt.X - x1) <= 8.0f && Math.Absf(pt.Y - y1) <= 8.0f) { mode = 5; }
            else if (pt.X >= x0 && pt.X <= x1 && pt.Y >= y0 && pt.Y <= y1) { mode = 1; }

            if (mode > 0) {
                this._texStageDragMode = mode;
                this._texStageDragStartX = pt.X;
                this._texStageDragStartY = pt.Y;
                this._texStageOrigU0 = this._texSliceU0[si];
                this._texStageOrigV0 = this._texSliceV0[si];
                this._texStageOrigU1 = this._texSliceU1[si];
                this._texStageOrigV1 = this._texSliceV1[si];
                this._texStageOrigPivX = pivX;
                this._texStageOrigPivY = pivY;
                this._assetStageSliceCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
        }
        this.SelectTextureSliceAtPoint(pt.X, pt.Y, cw, ch);
        e.Handled = true;
    }

    internal void OnAssetStageTexMouseMove(MouseEventArgs e) {
        if (e == null || this._assetStageSliceCanvas == null || this._texStageDragMode == 0) { return; }
        if (this._texStageDragMode == 7 && this._assetStageTexScroll != null) {
            Point mp = e.GetPosition(this._assetStageTexScroll);
            this._assetStageTexScroll.ScrollToHorizontalOffset(Math.Maxf(0.0f, this._texStagePanStartH - (mp.X - this._texStageDragStartX)));
            this._assetStageTexScroll.ScrollToVerticalOffset(Math.Maxf(0.0f, this._texStagePanStartV - (mp.Y - this._texStageDragStartY)));
            return;
        }
        int si = this._texSelectedSliceIdx;
        if (si < 0 || this._texSliceU0 == null || si >= this._texSliceU0.Length) { return; }
        float cw = this._assetStageSliceCanvas.ActualWidth > 20.0f ? this._assetStageSliceCanvas.ActualWidth : this._assetStageSliceCanvas.Width;
        float ch = this._assetStageSliceCanvas.ActualHeight > 20.0f ? this._assetStageSliceCanvas.ActualHeight : this._assetStageSliceCanvas.Height;
        float ox = 0.0f; float oy = 0.0f; float dw = cw; float dh = ch;
        this.ComputeTextureUniformFit(cw, ch, ref ox, ref oy, ref dw, ref dh);
        Point pt = e.GetPosition(this._assetStageSliceCanvas);
        float du = (pt.X - this._texStageDragStartX) / Math.Maxf(1.0f, dw);
        float dv = (pt.Y - this._texStageDragStartY) / Math.Maxf(1.0f, dh);
        float minDu = this._texWVal > 0 ? (2.0f / (float)this._texWVal) : 0.005f;
        float minDv = this._texHVal > 0 ? (2.0f / (float)this._texHVal) : 0.005f;

        if (this._texStageDragMode == 1) {
            float spanU = this._texStageOrigU1 - this._texStageOrigU0;
            float spanV = this._texStageOrigV1 - this._texStageOrigV0;
            float nu0 = Math.Clampf(this._texStageOrigU0 + du, 0.0f, Math.Maxf(0.0f, 1.0f - spanU));
            float nv0 = Math.Clampf(this._texStageOrigV0 + dv, 0.0f, Math.Maxf(0.0f, 1.0f - spanV));
            this._texSliceU0[si] = nu0;
            this._texSliceV0[si] = nv0;
            this._texSliceU1[si] = nu0 + spanU;
            this._texSliceV1[si] = nv0 + spanV;
        } else if (this._texStageDragMode == 2) {
            this._texSliceU0[si] = Math.Clampf(this._texStageOrigU0 + du, 0.0f, this._texStageOrigU1 - minDu);
            this._texSliceV0[si] = Math.Clampf(this._texStageOrigV0 + dv, 0.0f, this._texStageOrigV1 - minDv);
        } else if (this._texStageDragMode == 3) {
            this._texSliceU1[si] = Math.Clampf(this._texStageOrigU1 + du, this._texStageOrigU0 + minDu, 1.0f);
            this._texSliceV0[si] = Math.Clampf(this._texStageOrigV0 + dv, 0.0f, this._texStageOrigV1 - minDv);
        } else if (this._texStageDragMode == 4) {
            this._texSliceU0[si] = Math.Clampf(this._texStageOrigU0 + du, 0.0f, this._texStageOrigU1 - minDu);
            this._texSliceV1[si] = Math.Clampf(this._texStageOrigV1 + dv, this._texStageOrigV0 + minDv, 1.0f);
        } else if (this._texStageDragMode == 5) {
            this._texSliceU1[si] = Math.Clampf(this._texStageOrigU1 + du, this._texStageOrigU0 + minDu, 1.0f);
            this._texSliceV1[si] = Math.Clampf(this._texStageOrigV1 + dv, this._texStageOrigV0 + minDv, 1.0f);
        } else if (this._texStageDragMode == 6 && this._texSlicePivX != null && si < this._texSlicePivX.Length) {
            float spanU = Math.Maxf(minDu, this._texSliceU1[si] - this._texSliceU0[si]);
            float spanV = Math.Maxf(minDv, this._texSliceV1[si] - this._texSliceV0[si]);
            this._texSlicePivX[si] = Math.Clampf(this._texStageOrigPivX + du / spanU, 0.0f, 1.0f);
            this._texSlicePivY[si] = Math.Clampf(this._texStageOrigPivY + dv / spanV, 0.0f, 1.0f);
        }
        this._assetStageSliceCanvas.InvalidateDraw();
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.InvalidateDraw(); }
    }

    internal void OnAssetStageTexMouseUp(MouseButtonEventArgs e) {
        if (this._texStageDragMode == 0) { return; }
        if (this._texStageDragMode == 7) {
            this.OnAssetStageTexPanEnd(e);
            return;
        }
        int mode = this._texStageDragMode;
        this._texStageDragMode = 0;
        if (this._assetStageSliceCanvas != null) { this._assetStageSliceCanvas.ReleaseMouseCapture(); }
        int si = this._texSelectedSliceIdx;
        if (si >= 0 && this._texSliceU0 != null && si < this._texSliceU0.Length && this._texWVal > 0 && this._texHVal > 0 && mode >= 1 && mode <= 6) {
            int pxX = (int)(this._texSliceU0[si] * (float)this._texWVal + 0.5f);
            int pxY = (int)(this._texSliceV0[si] * (float)this._texHVal + 0.5f);
            int pxW = (int)((this._texSliceU1[si] - this._texSliceU0[si]) * (float)this._texWVal + 0.5f);
            int pxH = (int)((this._texSliceV1[si] - this._texSliceV0[si]) * (float)this._texHVal + 0.5f);
            float pivX = (this._texSlicePivX != null && si < this._texSlicePivX.Length) ? this._texSlicePivX[si] : 0.5f;
            float pivY = (this._texSlicePivY != null && si < this._texSlicePivY.Length) ? this._texSlicePivY[si] : 0.5f;
            string enc = this.EncodePayloadPair("extra.index", EditorMath.IntToStr(si))
                       + this.EncodePayloadPair("extra.pxX", EditorMath.IntToStr(pxX))
                       + this.EncodePayloadPair("extra.pxY", EditorMath.IntToStr(pxY))
                       + this.EncodePayloadPair("extra.pxW", EditorMath.IntToStr(pxW < 1 ? 1 : pxW))
                       + this.EncodePayloadPair("extra.pxH", EditorMath.IntToStr(pxH < 1 ? 1 : pxH))
                       + this.EncodePayloadPair("extra.pivotX", this.FloatToStr(pivX))
                       + this.EncodePayloadPair("extra.pivotY", this.FloatToStr(pivY));
            this.DispatchCommand("tex_slice_update", enc);
        }
        if (e != null) { e.Handled = true; }
    }

    internal void SyncAssetStagePaneVisuals() {
        if (this.PaneRootAssetStage == null) { return; }
        string k = this._inspectedAssetKindUi == null ? "None" : this._inspectedAssetKindUi;
        string p = this._inspectedAssetPathUi == null ? this._activeStageDocPath : this._inspectedAssetPathUi;
        if (this._assetStageTitleText != null) {
            this._assetStageTitleText.Text = p == null ? "" : p;
        }
        if (this._btnAssetStageBackScene != null) {
            this.SetIconChipContent(this._btnAssetStageBackScene, "chevron_left", this.LocText("BtnBackToScene", "Scene"), "Theme.AccentHover", "Theme.AccentHover", 10.5f);
        }
        bool isAudio = (k == "Audio");
        bool isTex = (k == "Texture");
        if (this._assetStagePreviewBox != null) {
            this._assetStagePreviewBox.Visibility = (!isAudio && !isTex) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._assetStageTexHost != null) {
            this._assetStageTexHost.Visibility = isTex ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._assetStageWaveformBox != null) {
            this._assetStageWaveformBox.Visibility = isAudio ? Visibility.Visible : Visibility.Collapsed;
        }
        if (isTex) {
            this.SyncAssetStageTexCanvasSize();
            if (this._assetStageTexReadout != null) {
                if (this._texSelectedSliceIdx >= 0 && this._texSliceNames != null && this._texSelectedSliceIdx < this._texSliceNames.Length) {
                    this._assetStageTexReadout.Text = "[" + EditorMath.IntToStr(this._texSelectedSliceIdx + 1) + "] " + this._texSelNameVal + " (" + EditorMath.IntToStr(this._texSelPxXVal) + "," + EditorMath.IntToStr(this._texSelPxYVal) + " " + EditorMath.IntToStr(this._texSelPxWVal) + "×" + EditorMath.IntToStr(this._texSelPxHVal) + ")";
                } else {
                    this._assetStageTexReadout.Text = "Click slice to select · Drag box/corners to adjust · Wheel to zoom · Alt+Drag to pan";
                }
            }
        }
        if (this._assetStageSliceCanvas != null) {
            this._assetStageSliceCanvas.Visibility = isTex ? Visibility.Visible : Visibility.Collapsed;
            if (isTex) { this._assetStageSliceCanvas.InvalidateDraw(); }
        }
        if (isAudio && this._assetStageWaveformCanvas != null) {
            this._assetStageWaveformCanvas.InvalidateDraw();
        }
        if (k == "MeshGltf") {
            if (this._assetStageKindBadge != null) { this._assetStageKindBadge.Text = "3D glTF"; }
            if (this._assetStageMetaText != null) {
                this._assetStageMetaText.Text = "·  " + EditorMath.IntToStr(this._gltfVertCountUi) + " verts · " + EditorMath.IntToStr(this._gltfTriCountUi) + " tris";
            }
            if (this._btnAssetStageSecondary != null) {
                this._btnAssetStageSecondary.Visibility = Visibility.Visible;
                this._btnAssetStageSecondary.SetContent(this._gltfPlayingUi ? this.LocText("BtnGltfPauseClip", "Pause Clip") : this.LocText("BtnGltfPlayClip", "Play Clip"));
            }
            if (this._btnAssetStagePrimary != null) {
                this._btnAssetStagePrimary.SetContent(this.LocText("BtnGltfInstantiate", "Instantiate in Scene"));
            }
        } else if (k == "Material") {
            if (this._assetStageKindBadge != null) { this._assetStageKindBadge.Text = "MATERIAL"; }
            if (this._assetStageMetaText != null) {
                this._assetStageMetaText.Text = "·  " + this.BpLoc("AssetStageDragOrbitHint", "Drag preview to orbit PBR light · Edit parameters in Inspector", "拖拽球体可旋转 PBR 光照预览 · 右侧检视器调整材质参数");
            }
            if (this._btnAssetStageSecondary != null) {
                this._btnAssetStageSecondary.Visibility = Visibility.Collapsed;
            }
            if (this._btnAssetStagePrimary != null) {
                this._btnAssetStagePrimary.SetContent(this.LocText("BtnSaveMaterial", "Save Material (.amat)"));
            }
        } else if (k == "Texture") {
            if (this._assetStageKindBadge != null) { this._assetStageKindBadge.Text = "TEXTURE"; }
            if (this._assetStageMetaText != null) {
                int slCnt = this._texSliceNames != null ? this._texSliceNames.Length : 0;
                this._assetStageMetaText.Text = "·  " + EditorMath.IntToStr(this._texWVal) + " × " + EditorMath.IntToStr(this._texHVal) + " px · " + EditorMath.IntToStr(slCnt) + " slices";
            }
            if (this._btnAssetStageSecondary != null) {
                this._btnAssetStageSecondary.Visibility = Visibility.Collapsed;
            }
            if (this._btnAssetStagePrimary != null) {
                this._btnAssetStagePrimary.SetContent(this.LocText("BtnSaveImport", "Write .import"));
            }
        } else if (k == "Audio") {
            if (this._assetStageKindBadge != null) { this._assetStageKindBadge.Text = "AUDIO"; }
            if (this._assetStageMetaText != null) {
                this._assetStageMetaText.Text = (this._audioMetaText != null && this._audioMetaText.Text != null) ? this._audioMetaText.Text : "";
            }
            if (this._btnAssetStageSecondary != null) {
                this._btnAssetStageSecondary.Visibility = Visibility.Visible;
                this._btnAssetStageSecondary.SetContent(this.LocText("BtnAudioStop", "Stop"));
            }
            if (this._btnAssetStagePrimary != null) {
                this._btnAssetStagePrimary.SetContent(this.LocText("BtnAudioPlay", "Play"));
            }
        }
    }

    public void HostSetPieEjectState(bool ejected) {
        this._pieEjected = ejected;
        if (this.InPlacePlayBadgeText != null) {
            this.InPlacePlayBadgeText.Text = ejected
                ? "EJECTED FREE CAM · F8"
                : "PLAYING · F8 Eject";
        }
        this.SyncDocumentStageVisibility();
    }

    public void HostFocusInPlacePlay() {
        if (this.GameViewport != null && this.IsElementAttachedToWindow(this.GameViewport)) {
            this.GameViewport.Focus();
        }
    }

    public void HostExitInPlacePlay() {
        this.HostResetLiveXamlTree("game");
        this.HostClearXamlFocusGraph("game");
        this._inPlacePlayActive = false;
        this._pieEjected = false;
        this._splitGameViewActive = false;
        this.SyncDocumentStageVisibility();
        if (this._tmHasTilemap && !this._tilemapDrawerUserClosed) {
            this.HostSetTilemapDrawerOpen(true);
        }
    }

    public void HostSetSplitGameView(bool enabled) {
        this._splitGameViewActive = enabled;
        this.SyncDocumentStageVisibility();
    }

    public bool IsInPlacePlayActive() {
        return this._inPlacePlayActive;
    }

    public bool IsSplitGameViewActive() {
        return this._splitGameViewActive;
    }

    // =========================================================================
    // Slot 1: Unified Hierarchy Pane (Outliner / XAML Tree / Script / Graph)
    // =========================================================================
    private Grid _xamlAnimationNavigatorHost;
    private Grid _xamlAnimationNavigatorContent;
    private Button _btnXamlNavigatorOutline;
    private Button _btnXamlNavigatorStates;
    private Button _btnXamlNavigatorLayout;
    private TextBlock _xamlNavigatorWideTitle;
    private Thumb _xamlNavigatorSplitter;
    public bool _xamlNavigatorShowsStates = true;
    private bool _xamlNavigatorAllowsSplit = true;
    public bool _xamlNavigatorUsesSplit = false;
    private bool _xamlNavigatorCompact = false;
    private int _xamlNavigatorBandDip = -1;
    private int _xamlNavigatorOutlineDip = -1;
    private string _xamlNavigatorScrollScope = "";
    private float _xamlNavigatorSavedOutline = -1.0f;
    private float _xamlNavigatorSavedStates = -1.0f;
    private int _xamlNavigatorRestoreFrames = 0;

    private void RememberXamlAnimationNavigatorScroll() {
        if (this._xamlNavigatorScrollScope != this._activeStageDocPath) {
            this._xamlNavigatorScrollScope = this._activeStageDocPath;
            this._xamlNavigatorSavedOutline = -1.0f;
            this._xamlNavigatorSavedStates = -1.0f;
            return;
        }
        var outline = this.XamlHierarchyScrollViewer();
        if (outline != null && this.IsElementAttachedToWindow(outline)) {
            this._xamlNavigatorSavedOutline = outline.VerticalOffset;
        }
        if (this._xamlStatesScroll != null && this.IsElementAttachedToWindow(this._xamlStatesScroll)) {
            this._xamlNavigatorSavedStates = this._xamlStatesScroll.VerticalOffset;
        }
    }

    public DockTabGroup XamlAnimationDockGroup() {
        UIElement cur = this.PaneRootAnimation;
        for (int i = 0; cur != null && i < 20; i += 1) {
            if (cur is DockTabGroup) {
                var group = cur as DockTabGroup;
                var active = group.ActivePane();
                return active != null && active.PaneId == "animation" ? group : null;
            }
            cur = cur.Parent;
        }
        return null; // maximized, hidden, or floated outside this workspace
    }

    private bool CanSplitXamlAnimationNavigator() {
        if (this._xamlAnimationNavigatorContent.ActualWidth < 208.0f ||
            this._xamlAnimationNavigatorContent.ActualHeight < 350.0f ||
            (this.LayoutRoot != null && this.LayoutRoot.ActualWidth < 860.0f)) { return false; }
        var bottom = this.XamlAnimationDockGroup();
        if (bottom == null || !this.IsElementAttachedToWindow(bottom)) { return false; }
        float dockTop = bottom.ViewportY - this._xamlAnimationNavigatorContent.ViewportY;
        float bottomEdge = dockTop + bottom.ActualHeight;
        return bottom.ViewportX >= this._xamlAnimationNavigatorContent.ViewportX +
                 this._xamlAnimationNavigatorContent.ActualWidth - 2.0f &&
            dockTop >= 151.0f && bottom.ActualHeight >= 104.0f &&
            bottomEdge <= this._xamlAnimationNavigatorContent.ActualHeight + 2.0f;
    }

    private void LayoutXamlAnimationNavigatorSplit() {
        var bottom = this.XamlAnimationDockGroup();
        if (bottom == null) { return; }
        float navHeight = this._xamlAnimationNavigatorHost.ActualHeight;
        if (navHeight < 1.0f) { navHeight = 22.0f; }
        // The Auto row also includes the navigator header's outer margin.
        navHeight += this._xamlAnimationNavigatorHost.Margin.Top + this._xamlAnimationNavigatorHost.Margin.Bottom;
        int top = EditorMath.RoundToInt(bottom.ViewportY - this._xamlAnimationNavigatorContent.ViewportY - navHeight - 5.0f);
        int band = EditorMath.RoundToInt(bottom.ActualHeight);
        if (top < 110 || band < 104) { return; }
        if (top == this._xamlNavigatorOutlineDip && band == this._xamlNavigatorBandDip) { return; }
        this._xamlNavigatorOutlineDip = top;
        this._xamlNavigatorBandDip = band;
        // Last row absorbs any deliberate lower offset in custom dock layouts.
        // Only this navigator is arranged; the Stage and other panes keep their dock slots.
        this._xamlAnimationNavigatorContent.SetRowDefinitions("Auto," + EditorMath.IntToStr(top) +
            ",5," + EditorMath.IntToStr(band) + ",*");
    }

    private DockSplitNode XamlAnimationVerticalSplit() {
        var bottom = this.XamlAnimationDockGroup();
        if (bottom == null) { return null; }
        UIElement child = bottom;
        UIElement cur = child.Parent;
        for (int i = 0; cur != null && i < 20; i += 1) {
            if (cur is DockSplitNode) {
                var split = cur as DockSplitNode;
                if (split.Orientation == Orientation.Vertical && this.IsSameElement(split.Second, child)) {
                    return split;
                }
                child = cur;
            }
            cur = cur.Parent;
        }
        return null;
    }

    public void ResizeXamlAnimationNavigator(float delta) {
        if (!this._xamlNavigatorUsesSplit || this._xamlAnimationNavigatorContent == null) { return; }
        var split = this.XamlAnimationVerticalSplit();
        var bottom = this.XamlAnimationDockGroup();
        if (split == null || bottom == null || split.ActualHeight <= 100.0f) { return; }
        float y = bottom.ViewportY - this._xamlAnimationNavigatorContent.ViewportY;
        float applied = Math.Clampf(delta, Math.Minf(0.0f, 155.0f - y), Math.Maxf(0.0f, bottom.ActualHeight - 113.0f));
        if (Math.Absf(applied) < 0.01f) { return; }
        split.SplitRatio = split.SplitRatio + applied / split.ActualHeight;
        // The animation dock is the only resize authority. Reconcile once the
        // dock has arranged, through SyncXamlAnimationNavigatorWidth.
    }

    public void ToggleXamlAnimationNavigatorLayout() {
        this._xamlNavigatorAllowsSplit = !this._xamlNavigatorAllowsSplit;
        this.SyncXamlAnimationNavigator();
    }

    public void SyncXamlAnimationNavigator() {
        if (this._xamlAnimationNavigatorHost == null || this._xamlAnimationNavigatorContent == null) { return; }
        bool xaml = this._hierarchyMode == "xaml";
        bool animate = xaml && this._xamlWorkspaceMode == "Animate";
        bool canSplit = animate && this.CanSplitXamlAnimationNavigator();
        bool split = canSplit && this._xamlNavigatorAllowsSplit;
        bool showOutline = xaml && (!animate || split || !this._xamlNavigatorShowsStates);
        bool showStates = animate && (split || this._xamlNavigatorShowsStates);
        bool oldOutline = this.PaneRootXamlObjects != null && this.PaneRootXamlObjects.Visibility == Visibility.Visible;
        bool oldStates = this.PaneRootXamlStates != null && this.PaneRootXamlStates.Visibility == Visibility.Visible;
        if (oldOutline != showOutline || oldStates != showStates || this._xamlNavigatorUsesSplit != split) {
            this.RememberXamlAnimationNavigatorScroll();
            this._xamlNavigatorRestoreFrames = 3;
        }
        if (split != this._xamlNavigatorUsesSplit) {
            this._xamlNavigatorUsesSplit = split;
            this._xamlNavigatorOutlineDip = -1;
            this._xamlNavigatorBandDip = -1;
            if (!split) { this._xamlAnimationNavigatorContent.SetRowDefinitions("Auto,*,0,0,0"); }
            if (this.PaneRootXamlStates != null) { UIElement.SetGridRow(this.PaneRootXamlStates, split ? 3 : 1); }
        }
        if (split) { this.LayoutXamlAnimationNavigatorSplit(); }
        this._xamlAnimationNavigatorHost.Visibility = animate ? Visibility.Visible : Visibility.Collapsed;
        this._xamlNavigatorSplitter.Visibility = split ? Visibility.Visible : Visibility.Collapsed;
        this._xamlNavigatorSplitter.IsHitTestVisible = split && this.XamlAnimationVerticalSplit() != null;
        this._xamlNavigatorWideTitle.Visibility = split ? Visibility.Visible : Visibility.Collapsed;
        this._btnXamlNavigatorOutline.Visibility = split ? Visibility.Collapsed : Visibility.Visible;
        this._btnXamlNavigatorStates.Visibility = split ? Visibility.Collapsed : Visibility.Visible;
        this._btnXamlNavigatorLayout.Visibility = canSplit ? Visibility.Visible : Visibility.Collapsed;
        if (oldOutline != showOutline && this.PaneRootXamlObjects != null) {
            this.PaneRootXamlObjects.Visibility = showOutline ? Visibility.Visible : Visibility.Collapsed;
        }
        if (oldStates != showStates && this.PaneRootXamlStates != null) {
            this.PaneRootXamlStates.Visibility = showStates ? Visibility.Visible : Visibility.Collapsed;
        }
        if (animate && !split) {
            this.StyleRestrainedTogglePill(this._btnXamlNavigatorOutline, !showStates, true);
            this.StyleRestrainedTogglePill(this._btnXamlNavigatorStates, showStates, true);
        }
    }

    public void SyncXamlAnimationNavigatorWidth() {
        if (this._xamlAnimationNavigatorContent == null) { return; }
        if (this._hierarchyMode == "xaml" && this._xamlWorkspaceMode == "Animate") {
            bool canSplit = this.CanSplitXamlAnimationNavigator();
            if (this._xamlNavigatorUsesSplit != (canSplit && this._xamlNavigatorAllowsSplit) ||
                (this._btnXamlNavigatorLayout.Visibility == Visibility.Visible) != canSplit) {
                this.SyncXamlAnimationNavigator();
            } else if (this._xamlNavigatorUsesSplit) {
                this.LayoutXamlAnimationNavigatorSplit();
            }
        }
        if (this._xamlNavigatorRestoreFrames > 0 && this._xamlNavigatorScrollScope == this._activeStageDocPath) {
            this._xamlNavigatorRestoreFrames -= 1;
            if (this._xamlNavigatorRestoreFrames == 0) {
                var outline = this.XamlHierarchyScrollViewer();
                if (this._xamlNavigatorSavedOutline >= 0.0f && outline != null && this.IsElementAttachedToWindow(outline)) {
                    outline.ScrollToVerticalOffset(this._xamlNavigatorSavedOutline);
                }
                if (this._xamlNavigatorSavedStates >= 0.0f && this._xamlStatesScroll != null &&
                    this.IsElementAttachedToWindow(this._xamlStatesScroll)) {
                    this._xamlStatesScroll.ScrollToVerticalOffset(this._xamlNavigatorSavedStates);
                }
            }
        }
        if (this.PaneRootXamlStates == null || this.PaneRootXamlStates.Visibility != Visibility.Visible ||
            this._xamlStatesRootStack == null) { return; }
        float width = this.PaneRootXamlStates.ActualWidth;
        bool compact = width > 0.0f && width < 184.0f;
        if (compact != this._xamlNavigatorCompact) {
            this._xamlNavigatorCompact = compact;
            this._btnXamlNavigatorStates.SetContent(compact ? "States" : "States & Clips");
        }
        if (width > 40.0f && Math.Absf(this._xamlStatesRootStack.Width - Math.Maxf(96.0f, width - 14.0f)) > 0.5f) {
            this.SyncXamlStatesScrollContentWidth(width);
        }
    }

    public void ShowXamlAnimationNavigator(bool showStates) {
        this._xamlNavigatorShowsStates = showStates;
        // The States close button intentionally returns to an Outline-only
        // view; the header can reopen the split without changing target.
        if (!showStates && this._xamlNavigatorUsesSplit) { this._xamlNavigatorAllowsSplit = false; }
        if (this.MainDock != null) { this.MainDock.ActivatePane("hierarchy"); }
        this.SyncXamlAnimationNavigator();
    }

    private Grid BuildHierarchyPane() {
        var host = new Grid();
        if (this.PaneRootOutliner != null) {
            host.AddChild(this.PaneRootOutliner);
        }
        var self = this;
        var xamlHost = new Grid();
        xamlHost.Name = "XamlAnimationNavigator";
        xamlHost.SetRowDefinitions("Auto,*,0,0,0");
        this._xamlAnimationNavigatorContent = xamlHost;
        this._xamlNavigatorShowsStates = true;
        this._xamlNavigatorAllowsSplit = true;
        this._xamlNavigatorOutlineDip = -1;
        this._xamlNavigatorBandDip = -1;
        var navigationHost = new Grid();
        navigationHost.SetColumnDefinitions("*,*,Auto");
        navigationHost.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        navigationHost.Visibility = Visibility.Collapsed;
        this._xamlAnimationNavigatorHost = navigationHost;
        this._btnXamlNavigatorOutline = this.MakeTinyButton("Outline", "Show the XAML visual outline", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnXamlNavigatorOutline.Name = "XamlAnimationOutlineTab";
        this._btnXamlNavigatorOutline.Click += (object s, RoutedEventArgs e) => { self.ShowXamlAnimationNavigator(false); };
        this._btnXamlNavigatorStates = this.MakeTinyButton("States & Clips", "Show Base layout, visual states and storyboards", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnXamlNavigatorStates.Name = "XamlAnimationStatesTab";
        this._btnXamlNavigatorStates.Click += (object s, RoutedEventArgs e) => { self.ShowXamlAnimationNavigator(true); };
        UIElement.SetGridColumn(this._btnXamlNavigatorStates, 1);
        navigationHost.AddChild(this._btnXamlNavigatorOutline);
        navigationHost.AddChild(this._btnXamlNavigatorStates);
        this._xamlNavigatorWideTitle = new TextBlock("Outline");
        this._xamlNavigatorWideTitle.FontSize = 11.5f;
        this._xamlNavigatorWideTitle.FontWeight = "SemiBold";
        this._xamlNavigatorWideTitle.Margin = new Thickness(5.0f, 0.0f, 0.0f, 0.0f);
        this._xamlNavigatorWideTitle.VerticalAlignment = VerticalAlignment.Center;
        this._xamlNavigatorWideTitle.Visibility = Visibility.Collapsed;
        this.BindThemeForeground(this._xamlNavigatorWideTitle, "Theme.TextPrimary");
        UIElement.SetGridColumnSpan(this._xamlNavigatorWideTitle, 2);
        navigationHost.AddChild(this._xamlNavigatorWideTitle);
        var layout = this.MakeCompactIconButton("layers", "Toggle split Outline and States / tabs", "Theme.Transparent", "Theme.TextSecondary", "");
        layout.Name = "XamlAnimationNavigatorLayout";
        layout.Width = 24.0f;
        layout.Height = 22.0f;
        layout.Visibility = Visibility.Collapsed;
        layout.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlAnimationNavigatorLayout(); };
        this._btnXamlNavigatorLayout = layout;
        UIElement.SetGridColumn(layout, 2);
        navigationHost.AddChild(layout);
        xamlHost.AddChild(navigationHost);

        var divider = new Thumb();
        divider.Name = "XamlAnimationNavigatorSplitter";
        divider.Height = 5.0f;
        divider.Cursor = CursorKind.SizeNS;
        divider.Visibility = Visibility.Collapsed;
        divider.SetToolTip("Resize the aligned States and Animation panels together");
        this.BindThemeBackground(divider, "Theme.BorderStrong");
        divider.DragDelta += (object s, DragDeltaEventArgs e) => { self.ResizeXamlAnimationNavigator(e.VerticalChange); };
        this._xamlNavigatorSplitter = divider;
        UIElement.SetGridRow(divider, 2);
        xamlHost.AddChild(divider);
        if (this.PaneRootXamlObjects != null) {
            this.PaneRootXamlObjects.Visibility = Visibility.Collapsed;
            UIElement.SetGridRow(this.PaneRootXamlObjects, 1);
            xamlHost.AddChild(this.PaneRootXamlObjects);
        }
        if (this.PaneRootXamlStates != null) {
            this.PaneRootXamlStates.Visibility = Visibility.Collapsed;
            UIElement.SetGridRow(this.PaneRootXamlStates, 1);
            xamlHost.AddChild(this.PaneRootXamlStates);
        }
        host.AddChild(xamlHost);
        if (this.BuildMotionHierarchyView() != null) {
            this._hierarchyMotionView.Visibility = Visibility.Collapsed;
            host.AddChild(this._hierarchyMotionView);
        }

        this._hierarchyScriptView = new Border();
        this._hierarchyScriptView.Padding = new Thickness(6.0f);
        this._hierarchyScriptView.Visibility = Visibility.Collapsed;
        var scrScroll = new ScrollViewer();
        var scrStack = new StackPanel();
        scrStack.Orientation = Orientation.Vertical;
        scrStack.Spacing = 4.0f;
        this._hierarchyScriptHeaderText = new TextBlock("Script Symbols");
        this._hierarchyScriptHeaderText.FontSize = 11.0f;
        this._hierarchyScriptHeaderText.FontWeight = "Bold";
        this.BindThemeForeground(this._hierarchyScriptHeaderText, "Theme.TextSecondary");
        this._hierarchyScriptList = new StackPanel();
        this._hierarchyScriptList.Orientation = Orientation.Vertical;
        this._hierarchyScriptList.Spacing = 2.0f;
        scrStack.AddChild(this._hierarchyScriptHeaderText);
        scrStack.AddChild(this._hierarchyScriptList);
        scrScroll.Content = scrStack;
        this._hierarchyScriptView.Child = scrScroll;
        host.AddChild(this._hierarchyScriptView);

        this._hierarchyGraphView = new Border();
        this._hierarchyGraphView.Padding = new Thickness(6.0f);
        this._hierarchyGraphView.Visibility = Visibility.Collapsed;
        var gScroll = new ScrollViewer();
        var gStack = new StackPanel();
        gStack.Orientation = Orientation.Vertical;
        gStack.Spacing = 4.0f;
        this._hierarchyGraphHeaderText = new TextBlock("Graph Nodes");
        this._hierarchyGraphHeaderText.FontSize = 11.0f;
        this._hierarchyGraphHeaderText.FontWeight = "Bold";
        this.BindThemeForeground(this._hierarchyGraphHeaderText, "Theme.TextSecondary");
        this._hierarchyGraphList = new StackPanel();
        this._hierarchyGraphList.Orientation = Orientation.Vertical;
        this._hierarchyGraphList.Spacing = 2.0f;
        gStack.AddChild(this._hierarchyGraphHeaderText);
        gStack.AddChild(this._hierarchyGraphList);
        gScroll.Content = gStack;
        this._hierarchyGraphView.Child = gScroll;
        host.AddChild(this._hierarchyGraphView);

        this._hierarchyEmptyView = new Border();
        this._hierarchyEmptyView.Padding = new Thickness(10.0f);
        this._hierarchyEmptyView.Visibility = Visibility.Collapsed;
        var emptyHierTb = new TextBlock("No Document Open");
        emptyHierTb.FontSize = 11.0f;
        emptyHierTb.HorizontalAlignment = HorizontalAlignment.Center;
        emptyHierTb.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(emptyHierTb, "Theme.TextMuted");
        this._hierarchyEmptyView.Child = emptyHierTb;
        host.AddChild(this._hierarchyEmptyView);

        return host;
    }

    public void HostSetHierarchyContext(string modeTag, string docTitle) {
        string m = (modeTag == null || modeTag.Length == 0) ? "scene" : modeTag;
        this._hierarchyMode = m;
        this.RefreshSceneSettingsButton();
        this._hierarchyDocTitle = docTitle == null ? "" : docTitle;

        if (this.PaneRootOutliner != null) {
            this.PaneRootOutliner.Visibility = (m == "scene" || m == "seq") ? Visibility.Visible : Visibility.Collapsed;
        }
        this.SyncXamlAnimationNavigator();
        if (this._hierarchyMotionView != null) {
            this._hierarchyMotionView.Visibility = (m == "motion") ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._hierarchyScriptView != null) {
            this._hierarchyScriptView.Visibility = (m == "script") ? Visibility.Visible : Visibility.Collapsed;
            if (m == "script") { this.RebuildHierarchyScriptList(); }
        }
        if (this._hierarchyGraphView != null) {
            this._hierarchyGraphView.Visibility = (m == "graph") ? Visibility.Visible : Visibility.Collapsed;
            if (m == "graph") { this.RebuildHierarchyGraphList(); }
        }
        if (this._hierarchyEmptyView != null) {
            this._hierarchyEmptyView.Visibility = (m == "empty") ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    private bool IsScriptOutlineExpanded(string key) {
        return this._scriptOutlineExpanded.ContainsKey(key) && this._scriptOutlineExpanded[key];
    }

    public void ToggleScriptOutlineBranch(string key) {
        if (key == null || key.Length == 0) { return; }
        this._scriptOutlineExpanded[key] = !this.IsScriptOutlineExpanded(key);
        this.RebuildHierarchyScriptList();
    }

    private int ScriptOutlineMemberGroup(string kind) {
        if (kind == "fn" || kind == "ctor") { return 1; }
        if (kind == "event") { return 2; }
        return 0;
    }

    private string ScriptOutlineSymbolIcon(string kind) {
        if (kind == "class" || kind == "iface") { return "sym_class"; }
        if (kind == "struct") { return "sym_struct"; }
        if (kind == "enum") { return "sym_enum"; }
        if (kind == "mod" || kind == "ns") { return "script_rs"; }
        if (kind == "prop") { return "outline_property"; }
        if (kind == "event") { return "bolt"; }
        if (kind == "fn" || kind == "ctor") { return "outline_method"; }
        return "outline_field";
    }

    private Button MakeScriptOutlineButton() {
        var btn = new Button();
        btn.Height = 24.0f;
        btn.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        btn.Padding = new Thickness(2.0f, 1.0f, 3.0f, 1.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        btn.BorderThickness = new Thickness(0.0f);
        this.BindThemeBackground(btn, "Theme.Transparent");
        this.BindThemeForeground(btn, "Theme.TextPrimary");
        this.MarkButtonLocalChrome(btn);
        return btn;
    }

    private void AddScriptOutlineRow(string label, string kind, string access, string detail, int line, int level, string branch) {
        var self = this;
        var row = new Grid();
        row.Margin = new Thickness((float)level * 14.0f, 0.0f, 0.0f, 0.0f);
        row.SetColumnDefinitions("19,*");
        var btn = this.MakeScriptOutlineButton();
        UIElement.SetGridColumn(btn, 1);
        var content = new Grid();
        content.SetColumnDefinitions("20,*");
        content.IsHitTestVisible = false;
        bool group = line <= 0;
        bool method = kind == "fn" || kind == "ctor";
        string icon = this.ScriptOutlineSymbolIcon(kind);
        // Visibility only changes the brush, never the silhouette.
        bool dim = level > 1 && access != "public";
        string fg = group ? "Theme.TextSecondary" : (dim ? "Theme.TextMuted" : (method ? "Theme.Purple" : "Theme.AccentHover"));
        var glyph = this.MakeVectorIcon(icon, 13.0f, fg);
        glyph.VerticalAlignment = VerticalAlignment.Center;
        content.AddChild(glyph);

        var name = new TextBlock(label);
        name.FontSize = 11.5f;
        name.FontWeight = level == 0 || group ? "SemiBold" : "Normal";
        name.TextTrimming = TextTrimming.CharacterEllipsis;
        name.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(name, group ? "Theme.TextSecondary" : "Theme.TextPrimary");
        UIElement.SetGridColumn(name, 1);
        content.AddChild(name);

        btn.SetContent(content);
        if (line > 0) {
            string tip = (access.Length > 0 ? access + " " : "") + label + (detail.Length > 0 ? " : " + detail : "");
            btn.SetToolTip(tip);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("code_goto_line", self.EncodePayloadPair("codeLine", EditorMath.IntToStr(line)));
            };
        } else {
            btn.Click += (object s, RoutedEventArgs e) => { self.ToggleScriptOutlineBranch(branch); };
        }
        if (branch.Length > 0) {
            bool open = this.IsScriptOutlineExpanded(branch);
            var toggle = this.MakeScriptOutlineButton();
            this.SetPureIconButtonContent(toggle, open ? "chevron_down" : "chevron_right", "Theme.TextSecondary", 11.0f);
            toggle.SetToolTip((open ? "Collapse " : "Expand ") + label);
            toggle.Click += (object s, RoutedEventArgs e) => { self.ToggleScriptOutlineBranch(branch); };
            row.AddChild(toggle);
        }
        row.AddChild(btn);
        this._hierarchyScriptList.AddChild(row);
    }

    public void RebuildHierarchyScriptList() {
        if (this._hierarchyScriptList == null) { return; }
        this.ClearPanelChildrenSafely(this._hierarchyScriptList);
        if (this._hierarchyScriptHeaderText != null) {
            string title = this._hierarchyDocTitle == null ? "" : this._hierarchyDocTitle;
            this._hierarchyScriptHeaderText.Text = title.Length > 0 ? ("Symbols: " + title) : "Script Symbols";
        }
        int cnt = this._scrSymNames != null ? this._scrSymNames.Length : 0;
        if (cnt == 0) {
            var empty = new TextBlock(this.LocText("CtxNoSymbols", "No symbols detected"));
            empty.FontSize = 11.0f;
            this.BindThemeForeground(empty, "Theme.TextMuted");
            this._hierarchyScriptList.AddChild(empty);
            return;
        }

        // Materialize only visible rows; even property and method rows are not
        // built until their containing group has been expanded.
        int i = 0;
        var typeOccurrences = new Dictionary<string, int>();
        while (i < cnt) {
            int end = i + 1;
            while (end < cnt && this._scrSymDepths[end] > this._scrSymDepths[i]) { end += 1; }
            string nm = this._scrSymNames[i];
            string kind = this._scrSymKinds[i];
            string key = "";
            if (end > i + 1) {
                key = kind + ":" + nm;
                int ordinal = typeOccurrences.ContainsKey(key) ? typeOccurrences[key] : 0;
                typeOccurrences[key] = ordinal + 1;
                key = key + ":" + EditorMath.IntToStr(ordinal);
            }
            this.AddScriptOutlineRow(nm, kind, this._scrSymVis[i], this._scrSymDetails[i], this._scrSymLines[i], 0, key);
            if (key.Length > 0 && this.IsScriptOutlineExpanded(key)) {
                int[] groupCounts = new int[3];
                for (int j = i + 1; j < end; j += 1) {
                    int g = this.ScriptOutlineMemberGroup(this._scrSymKinds[j]);
                    groupCounts[g] = groupCounts[g] + 1;
                }
                for (int g = 0; g < 3; g += 1) {
                    if (groupCounts[g] == 0) { continue; }
                    string groupKey = key + "/" + EditorMath.IntToStr(g);
                    string groupName = g == 0 ? this.LocText("CtxOutlineProperties", "Fields & Properties") :
                        (g == 1 ? this.LocText("CtxOutlineMethods", "Methods") : this.LocText("CtxOutlineEvents", "Events"));
                    this.AddScriptOutlineRow(groupName + " (" + EditorMath.IntToStr(groupCounts[g]) + ")", g == 0 ? "prop" : (g == 1 ? "fn" : "event"), "", "", 0, 1, groupKey);
                    if (!this.IsScriptOutlineExpanded(groupKey)) { continue; }
                    for (int j = i + 1; j < end; j += 1) {
                        if (this.ScriptOutlineMemberGroup(this._scrSymKinds[j]) != g) { continue; }
                        string member = this._scrSymNames[j];
                        string memberKind = this._scrSymKinds[j];
                        if (memberKind == "fn" || memberKind == "ctor") {
                            string signature = this._scrSymDetails[j];
                            int parens = signature.IndexOf(")");
                            if (parens >= 0) { member = member + signature.Substring(0, parens + 1); }
                        }
                        this.AddScriptOutlineRow(member, memberKind, this._scrSymVis[j], (memberKind == "fn" || memberKind == "ctor") ? "" : this._scrSymDetails[j], this._scrSymLines[j], 2, "");
                    }
                }
            }
            i = end;
        }
    }

    public void RebuildHierarchyGraphList() {
        if (this._hierarchyGraphList == null) { return; }
        this.ClearPanelChildrenSafely(this._hierarchyGraphList);
        if (this._hierarchyGraphHeaderText != null) {
            string hTitle = this._hierarchyDocTitle == null ? "" : this._hierarchyDocTitle;
            this._hierarchyGraphHeaderText.Text = hTitle.Length > 0 ? ("Nodes: " + hTitle) : "Graph Nodes";
        }
        var self = this;
        int cnt = this._gCtxNodeIds != null ? this._gCtxNodeIds.Length : 0;
        if (cnt == 0) {
            var emptyTb = new TextBlock("No graph nodes.");
            emptyTb.FontSize = 11.0f;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            this._hierarchyGraphList.AddChild(emptyTb);
            return;
        }
        for (int i = 0; i < cnt; i += 1) {
            string nid = this._gCtxNodeIds[i];
            string title = this._gCtxNodeTitles[i];
            string cat = this._gCtxNodeCats[i];
            string capId = nid;
            var btn = new Button();
            btn.Height = 24.0f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(3.0f);
            btn.BorderThickness = new Thickness(0.0f);
            this.BindThemeBackground(btn, "Theme.Transparent");
            this.BindThemeForeground(btn, "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btn);

            var gRow = new Grid();
            gRow.SetColumnDefinitions("16,*,Auto");
            gRow.ColumnSpacing = 5.0f;
            gRow.IsHitTestVisible = false;
            var catIc = this.MakeVectorIcon("folder", 12.5f, "Theme.TextSecondary");
            catIc.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(catIc, 0);
            var nLbl = new TextBlock(title);
            nLbl.FontSize = 11.5f;
            nLbl.FontWeight = "Medium";
            nLbl.TextTrimming = TextTrimming.CharacterEllipsis;
            nLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(nLbl, "Theme.TextPrimary");
            UIElement.SetGridColumn(nLbl, 1);
            var catLbl = new TextBlock(cat);
            catLbl.FontSize = 10.0f;
            catLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(catLbl, "Theme.TextMuted");
            UIElement.SetGridColumn(catLbl, 2);
            gRow.AddChild(catIc);
            gRow.AddChild(nLbl);
            gRow.AddChild(catLbl);
            btn.SetContent(gRow);

            btn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("graphNodeId", capId) +
                             self.EncodePayloadPair("extra.selectedIds", capId);
                self.DispatchCommand("graph_select_nodes", enc);
            };
            this._hierarchyGraphList.AddChild(btn);
        }
    }

    // =========================================================================
    // Slot 5-A: Unified Animation Deck (Sequencer / UI Storyboard)
    // =========================================================================


    // =========================================================================
    // Slot 5-B: Unified Diagnostics Deck (Console + Validator) & On-Demand Tabs
    // =========================================================================
    private Grid BuildDiagnosticsPane() {
        var self = this;
        this._diagMode = "all";
        this._diagLastTotErr = 0;
        this._diagLastTotWarn = 0;
        var host = new Grid();
        host.SetRowDefinitions("30,*");

        // Collapse inner redundant toolbars & nested scrollbars when hosted inside Unified Diagnostics
        if (this._conInnerToolbar != null) {
            this._conInnerToolbar.Visibility = Visibility.Collapsed;
        }
        if (this.PaneRootConsole is Grid) {
            (this.PaneRootConsole as Grid).SetRowDefinitions("0,*");
        }
        if (this._consoleLogScroll != null) {
            this._consoleLogScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        }
        if (this._consoleProblemsScroll != null) {
            this._consoleProblemsScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        }
        if (this._valInnerToolbar != null) {
            this._valInnerToolbar.Visibility = Visibility.Collapsed;
        }
        if (this.PaneRootValidator is Grid) {
            (this.PaneRootValidator as Grid).SetRowDefinitions("0,*");
        }
        if (this._valInnerScroll != null) {
            this._valInnerScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        }

        // Row 0: Single 30px Unified Diagnostics Header
        var hdrBorder = new Border();
        hdrBorder.Height = 30.0f;
        hdrBorder.Padding = new Thickness(6.0f, 2.0f, 8.0f, 2.0f);
        hdrBorder.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(hdrBorder, "Theme.BgHeader");
        this.BindThemeBorder(hdrBorder, "Theme.Border");
        UIElement.SetGridRow(hdrBorder, 0);

        var hdrGrid = new Grid();
        hdrGrid.SetColumnDefinitions("Auto,*,Auto");
        hdrGrid.ColumnSpacing = 6.0f;

        var leftRow = new StackPanel();
        leftRow.Orientation = Orientation.Horizontal;
        leftRow.Spacing = 4.0f;
        leftRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(leftRow, 0);

        // [All] [Console] [Validator] Segmented Capsule
        var modeRow = new StackPanel();
        this._btnDiagAll = this.MakeTinyButton(this.LocText("FilterDiagnosticsAll", "All"), "Show Console Logs & Project Validator", "Theme.BgToggleActive", "Theme.TextPrimary", "");
        this._btnDiagAll.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnDiagAll, true, true);
        this._btnDiagAll.Click += (object s, RoutedEventArgs e) => { self.HostSetDiagnosticsFilter("all"); };

        this._btnDiagConsole = this.MakeTinyButton(this.LocText("FilterDiagnosticsConsole", "Console"), "Show Console & Script Problems Only", "Theme.Transparent", "Theme.TextSecondary", "");
        this._btnDiagConsole.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnDiagConsole, false, true);
        this._btnDiagConsole.Click += (object s, RoutedEventArgs e) => { self.HostSetDiagnosticsFilter("console"); };

        this._btnDiagValidator = this.MakeTinyButton(this.LocText("FilterDiagnosticsValidator", "Validator"), "Show Project Validator Issues Only", "Theme.Transparent", "Theme.TextSecondary", "");
        this._btnDiagValidator.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnDiagValidator, false, true);
        this._btnDiagValidator.Click += (object s, RoutedEventArgs e) => { self.HostSetDiagnosticsFilter("validator"); };

        modeRow.AddChild(this._btnDiagAll);
        modeRow.AddChild(this._btnDiagConsole);
        modeRow.AddChild(this._btnDiagValidator);
        Border modePod = this.MakeSegmentedCapsuleHost(modeRow);
        leftRow.AddChild(modePod);
        leftRow.AddChild(this.MakeToolbarSeparator());

        // Error & Warning Counter Filter Pills
        this._btnDiagErrPill = this.MakeTinyButton("0 Errors", "Toggle Error Severity Filter", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnDiagErrPill.Height = 21.0f;
        this.MarkButtonLocalChrome(this._btnDiagErrPill);
        this._btnDiagErrPill.Click += (object s, RoutedEventArgs e) => {
            int nextSev = (self._consoleSeverityFilter == 2) ? -1 : 2;
            self.SetConsoleFilter(nextSev);
            self.SetValidatorFilter(nextSev);
            self.SyncUnifiedDiagnosticsHeaderPills(self._diagLastTotErr, self._diagLastTotWarn);
        };

        this._btnDiagWarnPill = this.MakeTinyButton("0 Warnings", "Toggle Warning Severity Filter", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnDiagWarnPill.Height = 21.0f;
        this.MarkButtonLocalChrome(this._btnDiagWarnPill);
        this._btnDiagWarnPill.Click += (object s, RoutedEventArgs e) => {
            int nextSev = (self._consoleSeverityFilter == 1) ? -1 : 1;
            self.SetConsoleFilter(nextSev);
            self.SetValidatorFilter(nextSev);
            self.SyncUnifiedDiagnosticsHeaderPills(self._diagLastTotErr, self._diagLastTotWarn);
        };

        this._diagSummaryBadge = new TextBlock("0 Errors | 0 Warnings");
        this._diagSummaryBadge.FontSize = 10.5f;
        this._diagSummaryBadge.Visibility = Visibility.Collapsed;
        this.BindThemeForeground(this._diagSummaryBadge, "Theme.TextMuted");

        leftRow.AddChild(this._btnDiagErrPill);
        leftRow.AddChild(this._btnDiagWarnPill);
        leftRow.AddChild(this._diagSummaryBadge);
        leftRow.AddChild(this.MakeToolbarSeparator());

        // Collapse | Scan | Fix All | Clear Action Buttons
        this._btnDiagCollapse = this.MakeTinyButton(this.LocText("BtnCollapse", "Collapse"), this.LocText("TipCollapse", "Collapse Identical Console Entries"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnDiagCollapse.Height = 21.0f;
        this.MarkButtonLocalChrome(this._btnDiagCollapse);
        this._btnDiagCollapse.Click += (object s, RoutedEventArgs e) => { self.ToggleConsoleCollapse(); };

        this._btnDiagScan = this.MakeTinyButton("Scan", this.LocText("TipScanProject", "Scan Scenes, Materials, Scripts & Asset References"), "Theme.BgInput", "Theme.TextSecondary", "validate_project");
        this._btnDiagScan.Height = 21.0f;
        this.MarkButtonLocalChrome(this._btnDiagScan);

        this._btnDiagFixAll = this.MakeTinyButton(this.LocText("BtnFixAll", "Fix All"), this.LocText("TipFixAll", "Apply All Available Quick Fixes (Undoable)"), "Theme.Success", "Theme.TextOnAccent", "validate_fix_all");
        this._btnDiagFixAll.Height = 21.0f;
        this._btnDiagFixAll.Visibility = Visibility.Collapsed;
        this.MarkButtonLocalChrome(this._btnDiagFixAll);

        this._btnDiagClear = this.MakeTinyButton(this.LocText("BtnClear", "Clear"), this.LocText("TipClear", "Clear Console Log"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnDiagClear.Height = 21.0f;
        this.MarkButtonLocalChrome(this._btnDiagClear);
        this._btnDiagClear.Click += (object s, RoutedEventArgs e) => {
            self.HostClearConsole();
            self.DispatchCommand("console_clear", "");
        };

        leftRow.AddChild(this._btnDiagCollapse);
        leftRow.AddChild(this._btnDiagScan);
        leftRow.AddChild(this._btnDiagFixAll);
        leftRow.AddChild(this._btnDiagClear);

        var rightRow = new StackPanel();
        rightRow.Orientation = Orientation.Horizontal;
        rightRow.Spacing = 4.0f;
        rightRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightRow, 2);
        if (this.ConsoleSearchBox != null) {
            if (this.ConsoleSearchBox.Parent != null) {
                this.ConsoleSearchBox.Parent.RemoveChild(this.ConsoleSearchBox);
            }
            this.ConsoleSearchBox.VerticalAlignment = VerticalAlignment.Center;
            rightRow.AddChild(this.ConsoleSearchBox);
        }

        hdrGrid.AddChild(leftRow);
        hdrGrid.AddChild(rightRow);
        hdrBorder.Child = hdrGrid;
        host.AddChild(hdrBorder);

        // Row 1 (*): Single Scrollable Unified Diagnostics Stream (eliminates *,* vertical split!)
        this._diagBodyGrid = new Grid();
        this._diagBodyGrid.Background = new SolidColorBrush("#01000000");
        this._diagBodyGrid.SetRowDefinitions("*");
        UIElement.SetGridRow(this._diagBodyGrid, 1);
        this._diagBodyGrid.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if ((e == null || !e.Handled) && (e == null || !self.IsInsideButtonOrTextBox(e.OriginalSource)) && self.ConsoleSearchBox != null) {
                self.ConsoleSearchBox.Focus();
            }
        };
        this._diagBodyGrid.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if ((e == null || !e.Handled) && !(InputDispatcher.FocusedElement() is Button) && self.ConsoleSearchBox != null) {
                self.ConsoleSearchBox.Focus();
            }
        };

        this._diagUnifiedScroll = new ScrollViewer();
        this._diagUnifiedScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._diagUnifiedScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridRow(this._diagUnifiedScroll, 0);

        this._diagUnifiedStream = new StackPanel();
        this._diagUnifiedStream.Orientation = Orientation.Vertical;
        this._diagUnifiedStream.Spacing = 0.0f;

        if (this.PaneRootValidator != null) {
            this._diagUnifiedStream.AddChild(this.PaneRootValidator);
        }
        if (this.PaneRootConsole != null) {
            this._diagUnifiedStream.AddChild(this.PaneRootConsole);
        }
        this._diagUnifiedScroll.Content = this._diagUnifiedStream;
        this._diagBodyGrid.AddChild(this._diagUnifiedScroll);
        host.AddChild(this._diagBodyGrid);

        this.RefreshDiagnosticsHeaderLocalization();
        this.SyncUnifiedDiagnosticsCollapseVisual();
        this.SyncUnifiedDiagnosticsHeaderPills(0, 0);
        return host;
    }

    public void SyncUnifiedDiagnosticsCollapseVisual() {
        if (this._btnDiagCollapse == null) { return; }
        bool on = this._consoleCollapse;
        this.BindThemeBackground(this._btnDiagCollapse, on ? "Theme.AccentSubtle" : "Theme.BgInput");
        this.BindThemeBorder(this._btnDiagCollapse, on ? "Theme.BorderFocus" : "Theme.Border");
        string fg = on ? "Theme.AccentHover" : "Theme.TextSecondary";
        this.SetIconChipContent(this._btnDiagCollapse, "collapse", this.LocText("BtnCollapse", "Collapse"), fg, fg, 11.0f);
    }

    public void SyncUnifiedDiagnosticsHeaderPills(int totErr, int totWarn) {
        this._diagLastTotErr = totErr;
        this._diagLastTotWarn = totWarn;
        bool errFilterOn = (this._consoleSeverityFilter == 2);
        bool warnFilterOn = (this._consoleSeverityFilter == 1);
        if (this._btnDiagErrPill != null) {
            this.BindThemeBackground(this._btnDiagErrPill, errFilterOn ? "Theme.Danger" : "Theme.BgInput");
            this.BindThemeBorder(this._btnDiagErrPill, totErr > 0 ? "Theme.Danger" : "Theme.BorderSubtle");
            string errLbl = EditorMath.IntToStr(totErr) + " " + this.LocText("FilterErrors", "Errors");
            string icTok = errFilterOn ? "Theme.TextOnAccent" : (totErr > 0 ? "Theme.Danger" : "Theme.TextMuted");
            string txTok = errFilterOn ? "Theme.TextOnAccent" : (totErr > 0 ? "Theme.Danger" : "Theme.TextSecondary");
            this.SetIconChipContent(this._btnDiagErrPill, "error", errLbl, icTok, txTok, 11.0f);
        }
        if (this._btnDiagWarnPill != null) {
            this.BindThemeBackground(this._btnDiagWarnPill, warnFilterOn ? "Theme.Warning" : "Theme.BgInput");
            this.BindThemeBorder(this._btnDiagWarnPill, totWarn > 0 ? "Theme.Warning" : "Theme.BorderSubtle");
            string warnLbl = EditorMath.IntToStr(totWarn) + " " + this.LocText("FilterWarnings", "Warnings");
            string icTok = warnFilterOn ? "Theme.TextOnAccent" : (totWarn > 0 ? "Theme.Warning" : "Theme.TextMuted");
            string txTok = warnFilterOn ? "Theme.TextOnAccent" : (totWarn > 0 ? "Theme.Warning" : "Theme.TextSecondary");
            this.SetIconChipContent(this._btnDiagWarnPill, "warning", warnLbl, icTok, txTok, 11.0f);
        }
        if (this._btnDiagFixAll != null) {
            int fixCnt = 0;
            if (this._valCanFix != null) {
                for (int i = 0; i < this._valCanFix.Length; i += 1) {
                    if (this._valCanFix[i]) { fixCnt += 1; }
                }
            }
            this._btnDiagFixAll.Visibility = fixCnt > 0 ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void RefreshDiagnosticsHeaderLocalization() {
        if (this._btnDiagAll != null) {
            this._btnDiagAll.SetContent(this.LocText("FilterDiagnosticsAll", "All"));
        }
        if (this._btnDiagConsole != null) {
            this._btnDiagConsole.SetContent(this.LocText("FilterDiagnosticsConsole", "Console"));
        }
        if (this._btnDiagValidator != null) {
            this._btnDiagValidator.SetContent(this.LocText("FilterDiagnosticsValidator", "Validator"));
        }
        if (this._btnDiagScan != null) {
            string scanTxt = this.LocText("BtnScanShort", this.ActiveLanguageCode == "zh" ? "扫描" : "Scan");
            this.SetIconChipContent(this._btnDiagScan, "search_scan", scanTxt, "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
        }
        if (this._btnDiagFixAll != null) {
            this.SetIconChipContent(this._btnDiagFixAll, "wrench", this.LocText("BtnFixAll", "Fix All"), "Theme.TextOnAccent", "Theme.TextOnAccent", 11.0f);
        }
        if (this._btnDiagClear != null) {
            this.SetIconChipContent(this._btnDiagClear, "trash", this.LocText("BtnClear", "Clear"), "Theme.Danger", "Theme.TextSecondary", 11.0f);
        }
        this.SyncUnifiedDiagnosticsCollapseVisual();
        this.SyncUnifiedDiagnosticsHeaderPills(this._diagLastTotErr, this._diagLastTotWarn);
    }

    public void HostSetDiagnosticsFilter(string mode) {
        string m = (mode == null || mode.Length == 0) ? "all" : mode.Trim().ToLower();
        this._diagMode = m;
        if (m == "console") {
            if (this.PaneRootConsole != null) { this.PaneRootConsole.Visibility = Visibility.Visible; }
            if (this.PaneRootValidator != null) { this.PaneRootValidator.Visibility = Visibility.Collapsed; }
        } else if (m == "validator") {
            if (this.PaneRootConsole != null) { this.PaneRootConsole.Visibility = Visibility.Collapsed; }
            if (this.PaneRootValidator != null) { this.PaneRootValidator.Visibility = Visibility.Visible; }
        } else {
            if (this.PaneRootConsole != null) { this.PaneRootConsole.Visibility = Visibility.Visible; }
            if (this.PaneRootValidator != null) { this.PaneRootValidator.Visibility = Visibility.Visible; }
        }
        this.RebuildValidatorRows();
        if (this._btnDiagAll != null) {
            this.StyleRestrainedTogglePill(this._btnDiagAll, m == "all", true);
        }
        if (this._btnDiagConsole != null) {
            this.StyleRestrainedTogglePill(this._btnDiagConsole, m == "console", true);
        }
        if (this._btnDiagValidator != null) {
            this.StyleRestrainedTogglePill(this._btnDiagValidator, m == "validator", true);
        }
    }

    public void HostEnsureBottomDeckTabVisible(string paneId, bool selectIt) {
        if (this.MainDock == null || (paneId != "debugger" && paneId != "profiler" && paneId != "tilemap_palette")) { return; }
        if (this.IsPaneRegisteredInDock(paneId)) {
            if (selectIt) {
                this.MainDock.ActivatePane(paneId);
                this._lastInteractedPaneId = paneId;
            }
            return;
        }
        UIElement content = this.PaneRootProfiler;
        if (paneId == "debugger") { content = this.PaneRootDebugger; }
        else if (paneId == "tilemap_palette") {
            if (this._tilemapDrawerBody != null && this._tilemapDrawerBody.Child != null) {
                this._tilemapDrawerBody.Child = null;
            }
            content = this.PaneRootTilemapPalette;
        }
        if (content == null) { return; }
        string title = this.HostGetPaneTitle(paneId);
        DockPane dp = this.MainDock.RegisterPane(paneId, title, content, DockZone.Bottom);
        if (paneId == "debugger") { this._paneDebugger = dp; }
        else if (paneId == "profiler") { this._paneProfiler = dp; }
        else if (paneId == "tilemap_palette") {
            this._paneTilemapPalette = dp;
            if (this.PaneRootTilemapPalette != null) {
                this.PaneRootTilemapPalette.Visibility = Visibility.Visible;
            }
        }
        if (selectIt) {
            this.MainDock.ActivatePane(paneId);
            this._lastInteractedPaneId = paneId;
        }
        this.WireAllDockGroupEvents();
        this.ApplyThemeToDockOnly();
    }

    public void HostHideBottomDeckTab(string paneId) {
        if (this.MainDock == null || (paneId != "debugger" && paneId != "profiler" && paneId != "tilemap_palette")) { return; }
        if (!this.IsPaneRegisteredInDock(paneId)) { return; }
        this.MainDock.UnregisterPane(paneId);
        if (paneId == "debugger") { this._paneDebugger = null; }
        else if (paneId == "profiler") { this._paneProfiler = null; }
        else if (paneId == "tilemap_palette") { this._paneTilemapPalette = null; }
        this.WireAllDockGroupEvents();
        this.ApplyThemeToDockOnly();
    }

    public void HostToggleBottomDeckTab(string paneId) {
        if (this.MainDock == null || (paneId != "debugger" && paneId != "profiler" && paneId != "tilemap_palette")) { return; }
        if (this.IsPaneRegisteredInDock(paneId)) {
            this.HostHideBottomDeckTab(paneId);
        } else {
            this.HostEnsureBottomDeckTabVisible(paneId, true);
        }
    }

    public bool IsPaneRegisteredInDock(string paneId) {
        if (this.MainDock == null || paneId == null || paneId.Length == 0) { return false; }
        return this.FindZoneTagForPane(this.MainDock.RootDockNode(), paneId).Length > 0;
    }

    public void HostSyncWorkflowDockContext(string mode) {
        // Context-only in 5-slot workbench: never swaps dock layout geometry.
        string m = mode == null ? "" : mode.Trim().ToLower();
        if (m == "xaml") {
            this.HostSetDocumentStageMode("xaml", this._activeStageDocPath, this._activeStageDocTitle);
        } else if (m == "viewport" || m == "scene") {
            this.HostSetDocumentStageMode("scene", this._activeStageDocPath, this._activeStageDocTitle);
        }
    }
}
