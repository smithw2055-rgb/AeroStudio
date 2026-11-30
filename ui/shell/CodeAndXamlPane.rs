module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public int[] _xamlElIds;
    public string[] _xamlElTags;
    public float[] _xamlElXs;
    public float[] _xamlElYs;
    public float[] _xamlElWs;
    public float[] _xamlElHs;
    public bool[] _xamlGuideVertical;
    public float[] _xamlGuidePos;
    public float[] _xamlGuideStart;
    public float[] _xamlGuideEnd;
    public string[] _xamlGuideKinds;
    public string[] _xamlGuideLabels;

    // Multi-selection & Key Object mirror
    public int[] _xamlMultiSelIds;
    public int _xamlKeyObjectId = -1;

    // Active Grid Rail Tracks mirror
    public int _xamlActiveGridId = -1;
    public bool[] _xamlTrackIsCol;
    public int[] _xamlTrackIndices;
    public string[] _xamlTrackSpecs;
    public float[] _xamlTrackStarts;
    public float[] _xamlTrackLengths;

    // Four-Mode Split Viewport & L-Shaped Toolbar State (P0: Sections 2.1 & 2.2)
    public int _xamlSplitMode = 1; // 0=UI Only, 1=Vertical (L/R), 2=Horizontal (T/B), 3=XAML Only
    public bool _xamlSplitSwapped = false;
    public float _xamlSplitRatio = 0.52f;
    public string _xamlActiveTool = "select"; // select, direct, pan, eyedropper, styledropper, shape, pen, panel, text, media
    public string _xamlDrawControlKind = "Border";
    public int _xamlStyleDropperSourceId = -1;
    public bool _xaml3DBackdropOn = false;
    public bool _xamlCheckerGridOn = true;
    public bool _xamlRulersOn = true;
    public bool _xamlSnapGridOn = false;
    public bool _xamlSnapGuidesOn = true;
    public bool _xamlShowGridRailsOn = true;
    public bool _xamlSampleDataOn = true;
    public float _xamlArtboardZoom = 1.0f;
    public float _xamlPanX = 0.0f;
    public float _xamlPanY = 0.0f;
    public bool _xamlPanDragActive = false;
    public float _xamlPanStartMouseX = 0.0f;
    public float _xamlPanStartMouseY = 0.0f;
    public float _xamlPanOrigX = 0.0f;
    public float _xamlPanOrigY = 0.0f;
    public string _xamlResolutionLabel = "Free Stage";
    public string _lastMountedPreviewXaml = "";
    public bool _suppressXamlLiveEdit = false;

    // L-Toolbar & Split UI references
    public Border _xamlTopContextBar;
    public Border _xamlLeftToolStrip;
    public StackPanel _xamlBreadcrumbPanel;
    public StackPanel _xamlArtboardEnvGroup;
    public StackPanel _xamlSnapAlignGroup;
    public Grid _xamlArtboardOuterWrap;
    public Grid _xamlCodePaneWrap;
    public Border _xamlSplitDivider;
    public bool _xamlSplitDragging = false;
    public TextBlock _xamlCodeStatusText;
    public Image _xaml3DBackdropImage;
    public Border _xaml3DBackdropDim;
    public Button _btnXamlModeUi;
    public Button _btnXamlModeSplitV;
    public Button _btnXamlModeSplitH;
    public Button _btnXamlModeCode;
    public Button _btnXamlSwap;
    public Button _btnXamlBackdrop;
    public Button _btnXamlChecker;
    public Button _btnXamlRulers;
    public Button _btnXamlZoom;
    public Button _btnXamlResPreset;
    public Button _btnXamlSnapGuides;
    public Button _btnXamlGridSnap;
    public Button _btnXamlGridRails;
    public Button _btnXamlAddButton;
    public Button[] _xamlToolButtons;
    public string[] _xamlToolIds;

    // Quick Insert Component Popup (Ctrl+Space)
    public Popup XamlInsertComponentPopup;
    public TextBox _xamlInsertSearchBox;
    public StackPanel _xamlInsertListPanel;
    public string _xamlInsertCategory = "Built-in";
    public Button _btnInsTabBuiltIn;
    public Button _btnInsTabUser;
    public Button _btnInsTabTemplates;

    // Direct Manipulation & Rubberband Draw State
    public bool _xamlDragActive = false;
    public bool _xamlRubberbandActive = false;
    public int _xamlDragHandle = -1;
    public int _xamlHoveredElemId = -1;
    public string _xamlHoveredElemTag = "";
    public float _xamlDragStartLX = 0.0f;
    public float _xamlDragStartLY = 0.0f;
    public float _xamlDragOrigX = 0.0f;
    public float _xamlDragOrigY = 0.0f;
    public float _xamlDragOrigW = 0.0f;
    public float _xamlDragOrigH = 0.0f;
    public float _xamlDragCurDx = 0.0f;
    public float _xamlDragCurDy = 0.0f;
    public bool _xamlLiveHasGuideX = false;
    public float _xamlLiveGuideX = 0.0f;
    public bool _xamlLiveHasGuideY = false;
    public float _xamlLiveGuideY = 0.0f;
    public float _xamlHoverMouseX = -1.0f;
    public float _xamlHoverMouseY = -1.0f;

    public Grid BuildCodeEditorPane() {
        var self = this;
        var codeHost = new Grid();
        codeHost.SetRowDefinitions("30,34,*,24");

        var tabBar = new ScrollViewer();
        tabBar.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
        tabBar.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridRow(tabBar, 0);
        this.CodeTabStrip = new StackPanel();
        this.CodeTabStrip.Orientation = Orientation.Horizontal;
        this.CodeTabStrip.Spacing = 3.0f;
        this.CodeTabStrip.Margin = new Thickness(4.0f, 3.0f, 4.0f, 2.0f);
        tabBar.Content = this.CodeTabStrip;

        var codeHeader = this.MakeStandardToolBar();
        codeHeader.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 1.0f);
        UIElement.SetGridRow(codeHeader, 1);

        this._btnCodeComplete = this.MakeTinyButton("Complete", "Trigger RealScript IntelliSense (Ctrl+Space)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnCodeComplete, "complete", "BtnComplete", "Complete", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnCodeComplete.Click += (object s, RoutedEventArgs e) => { self.RequestCodeComplete(); };
        this._btnCodeFormat = this.MakeTinyButton("Format", "Format Current Script via RealScript Language Server", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnCodeFormat, "format", "BtnFormat", "Format", "Theme.TextSecondary", "Theme.TextSecondary", 11.5f);
        this._btnCodeFormat.Click += (object s, RoutedEventArgs e) => { self.RequestCodeFormat(); };
        this._btnCodeSave = this.MakeTinyButton("Save & Hot-Reload", "Save Script & Trigger Live Hot-Reload (Ctrl+S)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnCodeSave, "save", "BtnSave", "Save & HotReload", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnCodeSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveScript(); };
        var btnTearOff = this.MakeIconButton("tearoff", "Detach / Redock Script Editor in Secondary OS Window", "Theme.BgInput", "Theme.TextSecondary", "toggle_tearoff_code");

        codeHeader.AddItem(this._btnCodeComplete);
        codeHeader.AddItem(this._btnCodeFormat);
        codeHeader.AddItem(this.MakeToolbarSeparator());
        codeHeader.AddItem(this._btnCodeSave);
        codeHeader.AddItem(btnTearOff);

        this.CodeWorkbench = new CodeEditorView();
        this.CodeWorkbench.Language = "rs";
        this.CodeWorkbench.FontSize = 13.0f;
        UIElement.SetGridRow(this.CodeWorkbench, 2);
        this.CodeWorkbench.SaveRequested += (object s, EventArgs e) => { self.RequestSaveScript(); };
        this.CodeWorkbench.CaretMoved += (object s, EventArgs e) => { self.UpdateCodeCaretStatus(); };
        this.CodeWorkbench.BreakpointsChanged += (object s, EventArgs e) => {
            if (!self._suppressBreakpointEvents) {
                self.OnCodeBreakpointsChanged();
            }
        };
        this.CodeWorkbench.KeyDown += (object s, KeyEventArgs e) => { self.OnCodeWorkbenchKeyDown(e); };
        this.CodeWorkbench.MouseMove += (object s, MouseEventArgs e) => { self.OnCodeWorkbenchMouseMove(e); };

        var hoverBar = new Border();
        this.BindThemeBackground(hoverBar, "Theme.BgPanel");
        this.BindThemeBorder(hoverBar, "Theme.Border");
        hoverBar.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        hoverBar.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(hoverBar, 3);
        this.CodeHoverStatusText = new TextBlock("Ln 1, Col 1 | Ready");
        this.CodeHoverStatusText.FontSize = 11.0f;
        this.CodeHoverStatusText.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this.BindThemeForeground(this.CodeHoverStatusText, "Theme.TextMuted");
        this.CodeHoverStatusText.VerticalAlignment = VerticalAlignment.Center;
        hoverBar.Child = this.CodeHoverStatusText;

        codeHost.AddChild(tabBar);
        codeHost.AddChild(codeHeader);
        codeHost.AddChild(this.CodeWorkbench);
        codeHost.AddChild(hoverBar);
        return codeHost;
    }

    public void WireXamlPaletteButtonDrag(Button btn, string controlKind) {
        if (btn == null) { return; }
        var self = this;
        string kind = controlKind;
        btn.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.BeginDragCandidate("xaml_control", "xaml", 0, "", "", kind, e.X, e.Y);
        };
    }

    public Button MakeLeftStripToolButton(string toolId, string defaultDrawKind, string iconName, string tipText, ContextMenu subMenu) {
        var self = this;
        string capTool = toolId;
        string capKind = defaultDrawKind;
        var btn = new Button();
        btn.Width = 28.0f;
        btn.Height = 28.0f;
        btn.Padding = new Thickness(0.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        btn.HorizontalAlignment = HorizontalAlignment.Center;
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(btn, "Theme.BgInput");
        this.BindThemeBorder(btn, "Theme.BorderSubtle");
        this.MarkButtonLocalChrome(btn);
        this.SetPureIconButtonContent(btn, iconName, "Theme.TextSecondary", 15.0f);
        btn.SetToolTip(tipText);
        if (subMenu != null) {
            btn.ContextMenu = subMenu;
        }
        btn.Click += (object s, RoutedEventArgs e) => {
            if (capKind.Length > 0) {
                self._xamlDrawControlKind = capKind;
            }
            self.SelectXamlModalTool(capTool);
        };
        if (capKind.Length > 0) {
            this.WireXamlPaletteButtonDrag(btn, capKind);
            btn.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (e.ClickCount >= 2) {
                    self._xamlDrawControlKind = capKind;
                    self.DispatchCommand("xaml_insert_control", self.EncodePayloadPair("textPayload", capKind));
                    e.Handled = true;
                }
            };
        }
        this._xamlToolButtons.Push(btn);
        this._xamlToolIds.Push(capTool);
        return btn;
    }

    public Border MakeLeftStripDivider() {
        var sep = new Border();
        sep.Height = 1.0f;
        sep.Width = 22.0f;
        sep.Margin = new Thickness(0.0f, 5.0f, 0.0f, 5.0f);
        sep.HorizontalAlignment = HorizontalAlignment.Center;
        this.BindThemeBackground(sep, "Theme.Border");
        return sep;
    }

    public Button MakeTopBarIconBtn(string iconName, string tip, string cmd, int alignMode) {
        var self = this;
        int capAlign = alignMode;
        string capCmd = cmd;
        var b = new Button();
        b.Width = 24.0f;
        b.Height = 24.0f;
        b.Padding = new Thickness(0.0f);
        b.CornerRadius = new CornerRadius(4.0f);
        b.BorderThickness = new Thickness(1.0f);
        b.VerticalAlignment = VerticalAlignment.Center;
        b.HorizontalContentAlignment = HorizontalAlignment.Center;
        b.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(b, "Theme.BgInput");
        this.BindThemeBorder(b, "Theme.BorderSubtle");
        this.MarkButtonLocalChrome(b);
        this.SetPureIconButtonContent(b, iconName, "Theme.TextSecondary", 13.5f);
        b.SetToolTip(tip);
        b.Click += (object s, RoutedEventArgs e) => {
            if (capAlign >= 0) {
                self.DispatchCommand("xaml_align_selected", self.EncodePayloadPair("extra.alignMode", EditorMath.IntToStr(capAlign)));
            } else if (capCmd == "dist_h") {
                self.DispatchCommand("xaml_distribute_selected", self.EncodePayloadPair("extra.horizontal", "1"));
            } else if (capCmd == "dist_v") {
                self.DispatchCommand("xaml_distribute_selected", self.EncodePayloadPair("extra.horizontal", "0"));
            }
        };
        return b;
    }

    public Grid BuildXamlDesignerPane() {
        var self = this;
        this._xamlElIds = new int[0];
        this._xamlElTags = new string[0];
        this._xamlElXs = new float[0];
        this._xamlElYs = new float[0];
        this._xamlElWs = new float[0];
        this._xamlElHs = new float[0];
        this._xamlGuideVertical = new bool[0];
        this._xamlGuidePos = new float[0];
        this._xamlGuideStart = new float[0];
        this._xamlGuideEnd = new float[0];
        this._xamlGuideKinds = new string[0];
        this._xamlGuideLabels = new string[0];
        this._xamlMultiSelIds = new int[0];
        this._xamlTrackIsCol = new bool[0];
        this._xamlTrackIndices = new int[0];
        this._xamlTrackSpecs = new string[0];
        this._xamlTrackStarts = new float[0];
        this._xamlTrackLengths = new float[0];
        this._xamlToolButtons = new Button[0];
        this._xamlToolIds = new string[0];

        var xamlHost = new Grid();
        xamlHost.SetRowDefinitions("32,*");
        this._xamlKeyObjectId = -1;
        this._xamlActiveGridId = -1;
        this._xamlSplitMode = 1;
        this._xamlSplitSwapped = false;
        this._xamlSplitRatio = 0.52f;
        this._xamlActiveTool = "select";
        this._xamlDrawControlKind = "Border";
        this._xamlStyleDropperSourceId = -1;
        this._xaml3DBackdropOn = false;
        this._xamlCheckerGridOn = true;
        this._xamlRulersOn = true;
        this._xamlSnapGridOn = false;
        this._xamlSnapGuidesOn = true;
        this._xamlShowGridRailsOn = true;
        this._xamlSampleDataOn = true;
        this._xamlArtboardZoom = 1.0f;
        this._xamlPanX = 0.0f;
        this._xamlPanY = 0.0f;
        this._xamlPanDragActive = false;
        this._xamlResolutionLabel = "Free Stage";
        this._lastMountedPreviewXaml = "";
        this._xamlInsertCategory = "Built-in";
        this._xamlDragHandle = -1;
        this._xamlHoveredElemId = -1;
        this._xamlHoveredElemTag = "";
        this._xamlHoverMouseX = -1.0f;
        this._xamlHoverMouseY = -1.0f;
        this._xamlElIds = new int[0];
        this._xamlElTags = new string[0];
        this._xamlElXs = new float[0];
        this._xamlElYs = new float[0];
        this._xamlElWs = new float[0];
        this._xamlElHs = new float[0];
        this._xamlGuideVertical = new bool[0];
        this._xamlGuidePos = new float[0];
        this._xamlGuideStart = new float[0];
        this._xamlGuideEnd = new float[0];
        this._xamlGuideKinds = new string[0];
        this._xamlGuideLabels = new string[0];
        this._xamlMultiSelIds = new int[0];
        this._xamlTrackIsCol = new bool[0];
        this._xamlTrackIndices = new int[0];
        this._xamlTrackSpecs = new string[0];
        this._xamlTrackStarts = new float[0];
        this._xamlTrackLengths = new float[0];

        // ====================================================================
        // 1. Top Context Bar (Fixed 32px height, Scrollable Left + Pinned Right)
        // ====================================================================
        this._xamlTopContextBar = new Border();
        this._xamlTopContextBar.Height = 32.0f;
        this._xamlTopContextBar.Padding = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        this._xamlTopContextBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this._xamlTopContextBar.ClipToBounds = true;
        this.BindThemeBackground(this._xamlTopContextBar, "Theme.BgHeader");
        this.BindThemeBorder(this._xamlTopContextBar, "Theme.Border");
        UIElement.SetGridRow(this._xamlTopContextBar, 0);

        var topGrid = new Grid();
        topGrid.SetColumnDefinitions("*,Auto");
        topGrid.ColumnSpacing = 6.0f;

        var leftScroll = new ScrollViewer();
        leftScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
        leftScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridColumn(leftScroll, 0);

        var leftFlow = new StackPanel();
        leftFlow.Orientation = Orientation.Horizontal;
        leftFlow.Spacing = 4.0f;
        leftFlow.VerticalAlignment = VerticalAlignment.Center;
        leftScroll.Content = leftFlow;

        // Segment 1: Scope Breadcrumbs + Save & HotReload
        this._xamlBreadcrumbPanel = new StackPanel();
        this._xamlBreadcrumbPanel.Orientation = Orientation.Horizontal;
        this._xamlBreadcrumbPanel.Spacing = 2.0f;
        this._xamlBreadcrumbPanel.VerticalAlignment = VerticalAlignment.Center;
        var rootCrumb = new TextBlock("Root");
        rootCrumb.FontSize = 11.0f;
        rootCrumb.FontWeight = "Bold";
        this.BindThemeForeground(rootCrumb, "Theme.AccentHover");
        this._xamlBreadcrumbPanel.AddChild(rootCrumb);

        this._btnXamlSave = this.MakeTinyButton("Save & HotReload", "Save Active XAML & Hot-Reload Preview (Ctrl+S)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnXamlSave, "save", "MenuSaveXaml", "Save XAML", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnXamlSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveXaml(); };

        leftFlow.AddChild(this._xamlBreadcrumbPanel);
        leftFlow.AddChild(this._btnXamlSave);

        // Segment 2: Artboard Resolution, Zoom, Checkerboard & 3D Backdrop
        this._xamlArtboardEnvGroup = new StackPanel();
        this._xamlArtboardEnvGroup.Orientation = Orientation.Horizontal;
        this._xamlArtboardEnvGroup.Spacing = 3.0f;
        this._xamlArtboardEnvGroup.VerticalAlignment = VerticalAlignment.Center;

        this._btnXamlResPreset = this.MakeTinyButton("Free Stage", "Select Target HUD Aspect / Safe Area Frame", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnXamlResPreset);
        var resMenu = new ContextMenu();
        this.PrepareCleanContextMenu(resMenu);
        string[] resOpts = new string[5];
        resOpts[0] = "Free Stage";
        resOpts[1] = "1920x1080";
        resOpts[2] = "1280x720";
        resOpts[3] = "800x480";
        resOpts[4] = "TV Safe 90%";
        for (int ri = 0; ri < 5; ri += 1) {
            string capRes = resOpts[ri];
            var mi = new MenuItem(capRes);
            mi.Click += (object s, RoutedEventArgs e) => {
                self._xamlResolutionLabel = capRes;
                if (self._btnXamlResPreset != null) { self._btnXamlResPreset.SetContent(capRes); }
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
            };
            resMenu.AddItem(mi);
        }
        this._btnXamlResPreset.ContextMenu = resMenu;
        this._btnXamlResPreset.Click += (object s, RoutedEventArgs e) => {
            resMenu.PlacementTarget = self._btnXamlResPreset;
            resMenu.IsOpen = true;
        };

        this._btnXamlZoom = this.MakeTinyButton("100%", "Artboard Zoom & Reset Pan (Ctrl+MouseWheel)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnXamlZoom);
        var zoomMenu = new ContextMenu();
        this.PrepareCleanContextMenu(zoomMenu);
        float[] zLevels = new float[0];
        zLevels.Push(0.50f); zLevels.Push(0.75f); zLevels.Push(1.00f); zLevels.Push(1.25f); zLevels.Push(1.50f);
        string[] zLabels = new string[5];
        zLabels[0] = "50%"; zLabels[1] = "75%"; zLabels[2] = "100% (Reset View)"; zLabels[3] = "125%"; zLabels[4] = "150%";
        for (int zi = 0; zi < 5; zi += 1) {
            float capZ = zLevels[zi];
            var zmi = new MenuItem(zLabels[zi]);
            zmi.Click += (object s, RoutedEventArgs e) => {
                if (Math.Absf(capZ - 1.0f) < 0.01f) {
                    self._xamlPanX = 0.0f;
                    self._xamlPanY = 0.0f;
                }
                self.SetXamlArtboardZoom(capZ);
            };
            zoomMenu.AddItem(zmi);
        }
        this._btnXamlZoom.ContextMenu = zoomMenu;
        this._btnXamlZoom.Click += (object s, RoutedEventArgs e) => {
            zoomMenu.PlacementTarget = self._btnXamlZoom;
            zoomMenu.IsOpen = true;
        };

        this._btnXamlChecker = this.MakeTopBarIconBtn("checkerboard", "Toggle Studio Canvas Dot-Grid Backdrop (Makes Dark HUDs Visible)", "", -1);
        this.BindThemeBackground(this._btnXamlChecker, "Theme.Accent");
        this.SetPureIconButtonContent(this._btnXamlChecker, "checkerboard", "Theme.TextOnAccent", 13.0f);
        this._btnXamlChecker.Click += (object s, RoutedEventArgs e) => {
            self._xamlCheckerGridOn = !self._xamlCheckerGridOn;
            self.BindThemeBackground(self._btnXamlChecker, self._xamlCheckerGridOn ? "Theme.Accent" : "Theme.BgInput");
            self.SetPureIconButtonContent(self._btnXamlChecker, "checkerboard", self._xamlCheckerGridOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };

        this._btnXamlRulers = this.MakeTopBarIconBtn("ruler", "Toggle Pixel Rulers & Cursor Crosshair Ticks", "", -1);
        this.BindThemeBackground(this._btnXamlRulers, "Theme.Accent");
        this.SetPureIconButtonContent(this._btnXamlRulers, "ruler", "Theme.TextOnAccent", 13.0f);
        this._btnXamlRulers.Click += (object s, RoutedEventArgs e) => {
            self._xamlRulersOn = !self._xamlRulersOn;
            self.BindThemeBackground(self._btnXamlRulers, self._xamlRulersOn ? "Theme.Accent" : "Theme.BgInput");
            self.SetPureIconButtonContent(self._btnXamlRulers, "ruler", self._xamlRulersOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };

        this._btnXamlBackdrop = this.MakeTinyButton("Stage Backdrop", "Overlay XAML Artboard Over Stage Backdrop / External Runtime Surface", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnXamlBackdrop);
        this.SetDualIconButtonContent(this._btnXamlBackdrop, "backdrop_3d", "", "Stage", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnXamlBackdrop.Click += (object s, RoutedEventArgs e) => {
            self.SetXaml3DBackdrop(!self._xaml3DBackdropOn);
        };

        this._xamlArtboardEnvGroup.AddChild(this.MakeToolbarSeparator());
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlResPreset);
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlZoom);
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlChecker);
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlRulers);
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlBackdrop);
        leftFlow.AddChild(this._xamlArtboardEnvGroup);

        // Segment 3: Snap Controls + 6 Align + 2 Distribute Buttons
        this._xamlSnapAlignGroup = new StackPanel();
        this._xamlSnapAlignGroup.Orientation = Orientation.Horizontal;
        this._xamlSnapAlignGroup.Spacing = 2.0f;
        this._xamlSnapAlignGroup.VerticalAlignment = VerticalAlignment.Center;

        this._btnXamlSnapGuides = this.MakeTopBarIconBtn("align_snap", "Toggle Smart Alignment & Baseline Guides", "", -1);
        this.BindThemeBackground(this._btnXamlSnapGuides, "Theme.Accent");
        this.SetPureIconButtonContent(this._btnXamlSnapGuides, "align_snap", "Theme.TextOnAccent", 13.0f);
        this._btnXamlSnapGuides.Click += (object s, RoutedEventArgs e) => {
            self._xamlSnapGuidesOn = !self._xamlSnapGuidesOn;
            self.BindThemeBackground(self._btnXamlSnapGuides, self._xamlSnapGuidesOn ? "Theme.Accent" : "Theme.BgInput");
            self.SetPureIconButtonContent(self._btnXamlSnapGuides, "align_snap", self._xamlSnapGuidesOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
            self.DispatchCommand("xaml_toggle_alignment_guides", "");
        };

        this._btnXamlGridSnap = this.MakeTopBarIconBtn("snap", "Toggle 8px Layout Grid Snapping (Off = 1px Crisp Pixel Rounding)", "", -1);
        this._btnXamlGridSnap.Click += (object s, RoutedEventArgs e) => {
            self._xamlSnapGridOn = !self._xamlSnapGridOn;
            self.BindThemeBackground(self._btnXamlGridSnap, self._xamlSnapGridOn ? "Theme.Accent" : "Theme.BgInput");
            self.SetPureIconButtonContent(self._btnXamlGridSnap, "snap", self._xamlSnapGridOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
            string stepStr = self._xamlSnapGridOn ? "8" : "1";
            self.DispatchCommand("xaml_set_grid_snap", self.EncodePayloadPair("extra.gridStep", stepStr));
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };

        this._btnXamlGridRails = this.MakeTopBarIconBtn("grid", "Toggle Blend Grid Row/Column Rail Adorners", "", -1);
        this.BindThemeBackground(this._btnXamlGridRails, "Theme.Accent");
        this.SetPureIconButtonContent(this._btnXamlGridRails, "grid", "Theme.TextOnAccent", 13.0f);
        this._btnXamlGridRails.Click += (object s, RoutedEventArgs e) => {
            self._xamlShowGridRailsOn = !self._xamlShowGridRailsOn;
            self.BindThemeBackground(self._btnXamlGridRails, self._xamlShowGridRailsOn ? "Theme.Accent" : "Theme.BgInput");
            self.SetPureIconButtonContent(self._btnXamlGridRails, "grid", self._xamlShowGridRailsOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };

        this._xamlSnapAlignGroup.AddChild(this.MakeToolbarSeparator());
        this._xamlSnapAlignGroup.AddChild(this._btnXamlSnapGuides);
        this._xamlSnapAlignGroup.AddChild(this._btnXamlGridSnap);
        this._xamlSnapAlignGroup.AddChild(this._btnXamlGridRails);
        this._xamlSnapAlignGroup.AddChild(this.MakeTopBarIconBtn("align_left", "Align Left (Single: Parent/Cell | Multi: Key Object)", "", 0));
        this._xamlSnapAlignGroup.AddChild(this.MakeTopBarIconBtn("align_center_h", "Align Horizontal Center", "", 1));
        this._xamlSnapAlignGroup.AddChild(this.MakeTopBarIconBtn("align_right", "Align Right", "", 2));
        this._xamlSnapAlignGroup.AddChild(this.MakeTopBarIconBtn("align_top", "Align Top", "", 3));
        this._xamlSnapAlignGroup.AddChild(this.MakeTopBarIconBtn("align_center_v", "Align Vertical Center", "", 4));
        this._xamlSnapAlignGroup.AddChild(this.MakeTopBarIconBtn("align_bottom", "Align Bottom", "", 5));
        this._xamlSnapAlignGroup.AddChild(this.MakeTopBarIconBtn("dist_h", "Distribute Horizontally (>=3 Selected)", "dist_h", -1));
        this._xamlSnapAlignGroup.AddChild(this.MakeTopBarIconBtn("dist_v", "Distribute Vertically (>=3 Selected)", "dist_v", -1));
        leftFlow.AddChild(this._xamlSnapAlignGroup);

        // Segment 4 (Right): Four-State Split Capsule + Swap
        var rightCapsule = new StackPanel();
        rightCapsule.Orientation = Orientation.Horizontal;
        rightCapsule.Spacing = 2.0f;
        rightCapsule.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightCapsule, 1);

        this._btnXamlModeUi = this.MakeTopBarIconBtn("split_ui", "UI Artboard Only (Alt+1)", "", -1);
        this._btnXamlModeUi.Click += (object s, RoutedEventArgs e) => { self.SetXamlSplitViewMode(0); };
        this._btnXamlModeSplitV = this.MakeTopBarIconBtn("split_v", "Vertical Split: UI | XAML (Alt+2)", "", -1);
        this._btnXamlModeSplitV.Click += (object s, RoutedEventArgs e) => { self.SetXamlSplitViewMode(1); };
        this._btnXamlModeSplitH = this.MakeTopBarIconBtn("split_h", "Horizontal Split: UI / XAML (Alt+3)", "", -1);
        this._btnXamlModeSplitH.Click += (object s, RoutedEventArgs e) => { self.SetXamlSplitViewMode(2); };
        this._btnXamlModeCode = this.MakeTopBarIconBtn("split_code", "XAML Source Only (Alt+4)", "", -1);
        this._btnXamlModeCode.Click += (object s, RoutedEventArgs e) => { self.SetXamlSplitViewMode(3); };
        this._btnXamlSwap = this.MakeTopBarIconBtn("swap_panes", "Swap Artboard & XAML Editor Order", "", -1);
        this._btnXamlSwap.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlSplitSwap(); };

        rightCapsule.AddChild(this._btnXamlModeUi);
        rightCapsule.AddChild(this._btnXamlModeSplitV);
        rightCapsule.AddChild(this._btnXamlModeSplitH);
        rightCapsule.AddChild(this._btnXamlModeCode);
        rightCapsule.AddChild(this._btnXamlSwap);

        topGrid.AddChild(leftScroll);
        topGrid.AddChild(rightCapsule);
        this._xamlTopContextBar.Child = topGrid;

        // ====================================================================
        // 2. Left 36px Modal Tool Strip + Split Artboard / Code Workspace
        // ====================================================================
        var bodyRow = new Grid();
        bodyRow.SetColumnDefinitions("Auto,*");
        UIElement.SetGridRow(bodyRow, 1);

        this._xamlLeftToolStrip = new Border();
        this._xamlLeftToolStrip.Width = 36.0f;
        this._xamlLeftToolStrip.Padding = new Thickness(4.0f, 6.0f, 4.0f, 6.0f);
        this._xamlLeftToolStrip.BorderThickness = new Thickness(0.0f, 0.0f, 1.0f, 0.0f);
        this.BindThemeBackground(this._xamlLeftToolStrip, "Theme.BgHeader");
        this.BindThemeBorder(this._xamlLeftToolStrip, "Theme.Border");
        UIElement.SetGridColumn(this._xamlLeftToolStrip, 0);

        var stripDockGrid = new Grid();
        stripDockGrid.SetRowDefinitions("*,Auto");

        var toolCol = new StackPanel();
        toolCol.Orientation = Orientation.Vertical;
        toolCol.Spacing = 2.0f;
        UIElement.SetGridRow(toolCol, 0);

        // Submenus for multi-control tool families
        var shapeMenu = new ContextMenu();
        this.PrepareCleanContextMenu(shapeMenu);
        string[] shapeKinds = new string[4];
        shapeKinds[0] = "Border"; shapeKinds[1] = "Rectangle"; shapeKinds[2] = "Ellipse"; shapeKinds[3] = "Line";
        for (int si = 0; si < 4; si += 1) {
            string capK = shapeKinds[si];
            var mi = new MenuItem("<" + capK + ">");
            mi.Click += (object s, RoutedEventArgs e) => { self._xamlDrawControlKind = capK; self.SelectXamlModalTool("shape"); };
            shapeMenu.AddItem(mi);
        }

        var pathMenu = new ContextMenu();
        this.PrepareCleanContextMenu(pathMenu);
        var miChamfer = new MenuItem("Sci-Fi Chamfer Armor Frame (<Path>)");
        miChamfer.Click += (object s, RoutedEventArgs e) => { self._xamlDrawControlKind = "PathChamfer"; self.SelectXamlModalTool("pen"); };
        var miHex = new MenuItem("Hexagon Skill Slot (<Path>)");
        miHex.Click += (object s, RoutedEventArgs e) => { self._xamlDrawControlKind = "PathHex"; self.SelectXamlModalTool("pen"); };
        pathMenu.AddItem(miChamfer);
        pathMenu.AddItem(miHex);

        var panelMenu = new ContextMenu();
        this.PrepareCleanContextMenu(panelMenu);
        string[] panelKinds = new string[6];
        panelKinds[0] = "Grid"; panelKinds[1] = "StackPanel"; panelKinds[2] = "Canvas";
        panelKinds[3] = "WrapPanel"; panelKinds[4] = "DockPanel"; panelKinds[5] = "ScrollViewer";
        for (int pi = 0; pi < 6; pi += 1) {
            string capP = panelKinds[pi];
            var mi = new MenuItem("<" + capP + ">");
            mi.Click += (object s, RoutedEventArgs e) => { self._xamlDrawControlKind = capP; self.SelectXamlModalTool("panel"); };
            panelMenu.AddItem(mi);
        }

        var textMenu = new ContextMenu();
        this.PrepareCleanContextMenu(textMenu);
        var miTb = new MenuItem("<TextBlock>");
        miTb.Click += (object s, RoutedEventArgs e) => { self._xamlDrawControlKind = "TextBlock"; self.SelectXamlModalTool("text"); };
        var miTbx = new MenuItem("<TextBox>");
        miTbx.Click += (object s, RoutedEventArgs e) => { self._xamlDrawControlKind = "TextBox"; self.SelectXamlModalTool("text"); };
        textMenu.AddItem(miTb);
        textMenu.AddItem(miTbx);

        var mediaMenu = new ContextMenu();
        this.PrepareCleanContextMenu(mediaMenu);
        var miImg = new MenuItem("<Image>");
        miImg.Click += (object s, RoutedEventArgs e) => { self._xamlDrawControlKind = "Image"; self.SelectXamlModalTool("media"); };
        var miRtv = new MenuItem("<RenderTargetView> (3D Viewport Feed)");
        miRtv.Click += (object s, RoutedEventArgs e) => { self._xamlDrawControlKind = "RenderTargetView"; self.SelectXamlModalTool("media"); };
        mediaMenu.AddItem(miImg);
        mediaMenu.AddItem(miRtv);

        // Group 1: Selection & Navigation
        toolCol.AddChild(this.MakeLeftStripToolButton("select", "", "cursor_select", "Selection Tool (V) — Select, Move, Resize &Ctrl+Click Key Object", null));
        toolCol.AddChild(this.MakeLeftStripToolButton("direct", "", "cursor_direct", "Direct Selection (A) — Pierce Nested Containers to Select Leaf Controls", null));
        toolCol.AddChild(this.MakeLeftStripToolButton("pan", "", "hand_pan", "Pan & Zoom Artboard (H / Hold Space)", null));
        toolCol.AddChild(this.MakeLeftStripDivider());

        // Group 2: Sampling & Styling
        toolCol.AddChild(this.MakeLeftStripToolButton("eyedropper", "", "eyedropper", "Color Eyedropper (I) — Pick Brush Color from Element", null));
        toolCol.AddChild(this.MakeLeftStripToolButton("styledropper", "", "style_dropper", "Style Dropper (K) — Copy & Stamp Visual Appearance Across Controls", null));
        toolCol.AddChild(this.MakeLeftStripDivider());

        // Group 3: Vector & Shapes
        toolCol.AddChild(this.MakeLeftStripToolButton("shape", "Border", "shape_rect", "Border & Shapes (M) — Right-Click for Border / Rectangle / Ellipse / Line", shapeMenu));
        toolCol.AddChild(this.MakeLeftStripToolButton("pen", "PathChamfer", "pen_path", "Pen / Sci-Fi Path Presets (P) — Right-Click for Chamfer / Hex Geometry", pathMenu));
        toolCol.AddChild(this.MakeLeftStripDivider());

        // Group 4: Layout & Controls
        toolCol.AddChild(this.MakeLeftStripToolButton("panel", "Grid", "layout_grid", "Layout Panels (G) — Right-Click for Grid / StackPanel / Canvas / WrapPanel", panelMenu));
        this._btnXamlAddButton = this.MakeLeftStripToolButton("button", "Button", "widget_btn", "Button Control — Drag onto Artboard or Click to Draw", null);
        toolCol.AddChild(this._btnXamlAddButton);
        toolCol.AddChild(this.MakeLeftStripToolButton("text", "TextBlock", "widget_text", "Text Controls (T) — Right-Click for TextBlock / TextBox", textMenu));
        toolCol.AddChild(this.MakeLeftStripToolButton("media", "Image", "media_img", "Media & 3D Viewport (U) — Right-Click for Image / RenderTargetView", mediaMenu));

        // Group 5 (Bottom-Pinned): Insert Component Library (+ / Ctrl+Space)
        var btnInsertPopup = new Button();
        btnInsertPopup.Width = 28.0f;
        btnInsertPopup.Height = 28.0f;
        btnInsertPopup.Padding = new Thickness(0.0f);
        btnInsertPopup.CornerRadius = new CornerRadius(5.0f);
        btnInsertPopup.BorderThickness = new Thickness(1.0f);
        btnInsertPopup.HorizontalAlignment = HorizontalAlignment.Center;
        btnInsertPopup.HorizontalContentAlignment = HorizontalAlignment.Center;
        btnInsertPopup.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(btnInsertPopup, "Theme.Accent");
        this.BindThemeBorder(btnInsertPopup, "Theme.BorderStrong");
        this.MarkButtonLocalChrome(btnInsertPopup);
        this.SetPureIconButtonContent(btnInsertPopup, "add", "Theme.TextOnAccent", 15.0f);
        btnInsertPopup.SetToolTip("Insert Component Library (Ctrl+Space) — Built-in / UserControls / Templates");
        UIElement.SetGridRow(btnInsertPopup, 1);
        btnInsertPopup.Click += (object s, RoutedEventArgs e) => {
            self.OpenXamlQuickInsertPopup();
        };

        stripDockGrid.AddChild(toolCol);
        stripDockGrid.AddChild(btnInsertPopup);
        this._xamlLeftToolStrip.Child = stripDockGrid;
        this.BuildXamlQuickInsertPopup(btnInsertPopup);

        // ====================================================================
        // 3. Split Workspace (ArtboardStage <-> Interactive Splitter <-> XamlCodeWorkbench)
        // ====================================================================
        this.XamlSplitPane = new Grid();
        this.XamlSplitPane.SetColumnDefinitions("52*,5,48*");
        this.XamlSplitPane.FlowDirection = "LeftToRight";
        UIElement.SetGridColumn(this.XamlSplitPane, 1);

        this._xamlArtboardOuterWrap = new Grid();
        this._xamlArtboardOuterWrap.FlowDirection = "LeftToRight";
        this._xamlArtboardOuterWrap.ClipToBounds = true;
        this.BindThemeBackground(this._xamlArtboardOuterWrap, "Theme.BgCanvas");

        // Layer 0: 3D Scene Viewport Live Backdrop + Dimming Tint
        this._xaml3DBackdropImage = new Image();
        this._xaml3DBackdropImage.FlowDirection = "LeftToRight";
        this._xaml3DBackdropImage.Source = "viewport://scene_main";
        this._xaml3DBackdropImage.Stretch = Stretch.UniformToFill;
        this._xaml3DBackdropImage.Visibility = Visibility.Collapsed;
        this._xaml3DBackdropImage.IsHitTestVisible = false;

        this._xaml3DBackdropDim = new Border();
        this._xaml3DBackdropDim.Background = new SolidColorBrush("#880D1017");
        this._xaml3DBackdropDim.Visibility = Visibility.Collapsed;
        this._xaml3DBackdropDim.IsHitTestVisible = false;

        // Layer 1: Live Aero.UI XamlReader Visual Tree Host (Transparent so Studio Grid / 3D Backdrop shows behind HUD!)
        this.XamlLiveCanvasHost = new Border();
        this.XamlLiveCanvasHost.FlowDirection = "LeftToRight";
        this.XamlLiveCanvasHost.Background = new SolidColorBrush("#00000000");
        this.XamlLiveCanvasHost.BorderThickness = new Thickness(0.0f);
        this.XamlLiveCanvasHost.ClipToBounds = false;
        this.XamlLiveCanvasHost.RenderTransformOrigin = new Point(0.0f, 0.0f);

        // Layer 2: Blend Adorners, Rulers, Grid Rails, Margin Chains & Smart Guides
        this.XamlAdornerCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderXamlSelectionAdorner(dc);
        });
        this.XamlAdornerCanvas.FlowDirection = "LeftToRight";
        this.XamlAdornerCanvas.ClipToBounds = true;
        this.XamlAdornerCanvas.Focusable = true;
        this.XamlAdornerCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnXamlAdornerLeftDown(e);
        };
        this.XamlAdornerCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnXamlAdornerMouseMove(e);
        };
        this.XamlAdornerCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnXamlAdornerLeftUp(e);
        };
        this.XamlAdornerCanvas.MouseWheel += (object s, MouseWheelEventArgs e) => {
            self.OnXamlAdornerMouseWheel(e);
        };
        this.XamlAdornerCanvas.KeyDown += (object s, KeyEventArgs e) => {
            self.OnXamlArtboardKeyDown(e);
        };

        this._xamlArtboardOuterWrap.AddChild(this._xaml3DBackdropImage);
        this._xamlArtboardOuterWrap.AddChild(this._xaml3DBackdropDim);
        this._xamlArtboardOuterWrap.AddChild(this.XamlLiveCanvasHost);
        this._xamlArtboardOuterWrap.AddChild(this.XamlAdornerCanvas);

        // Interactive Split Divider
        this._xamlSplitDivider = new Border();
        this.BindThemeBackground(this._xamlSplitDivider, "Theme.Border");
        this._xamlSplitDivider.SetToolTip("Drag to Resize Split Ratio (Double-Click to Reset 50/50)");
        var gripDot = new Border();
        gripDot.Width = 3.0f;
        gripDot.Height = 28.0f;
        gripDot.CornerRadius = new CornerRadius(1.5f);
        gripDot.HorizontalAlignment = HorizontalAlignment.Center;
        gripDot.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(gripDot, "Theme.TextMuted");
        gripDot.Opacity = 0.55f;
        this._xamlSplitDivider.Child = gripDot;
        this._xamlSplitDivider.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e.ClickCount >= 2) {
                self._xamlSplitRatio = 0.52f;
                self.ApplyXamlSplitLayout();
                e.Handled = true;
                return;
            }
            self._xamlSplitDragging = true;
            self._xamlSplitDivider.CaptureMouse();
            e.Handled = true;
        };
        this._xamlSplitDivider.MouseMove += (object s, MouseEventArgs e) => {
            if (!self._xamlSplitDragging || self.XamlSplitPane == null) { return; }
            Point sp = e.GetPosition(self.XamlSplitPane);
            if (self._xamlSplitMode == 1) {
                float totW = self.XamlSplitPane.ActualWidth > 40.0f ? self.XamlSplitPane.ActualWidth : 600.0f;
                self._xamlSplitRatio = Math.Clampf(sp.X / totW, 0.20f, 0.80f);
                self.ApplyXamlSplitLayout();
            } else if (self._xamlSplitMode == 2) {
                float totH = self.XamlSplitPane.ActualHeight > 40.0f ? self.XamlSplitPane.ActualHeight : 400.0f;
                self._xamlSplitRatio = Math.Clampf(sp.Y / totH, 0.20f, 0.80f);
                self.ApplyXamlSplitLayout();
            }
        };
        this._xamlSplitDivider.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._xamlSplitDragging) {
                self._xamlSplitDragging = false;
                self._xamlSplitDivider.ReleaseMouseCapture();
                e.Handled = true;
            }
        };

        // XAML Code Workbench + Bottom Parse/Caret Status Bar
        this._xamlCodePaneWrap = new Grid();
        this._xamlCodePaneWrap.SetRowDefinitions("*,22");
        this._xamlCodePaneWrap.FlowDirection = "LeftToRight";

        this.XamlCodeWorkbench = new CodeEditorView();
        this.XamlCodeWorkbench.Language = "xaml";
        this.XamlCodeWorkbench.FontSize = 12.5f;
        this.XamlCodeWorkbench.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        UIElement.SetGridRow(this.XamlCodeWorkbench, 0);
        this.XamlCodeWorkbench.SaveRequested += (object s, EventArgs e) => { self.RequestSaveXaml(); };
        this.XamlCodeWorkbench.TextChanged += (object s, TextChangedEventArgs e) => {
            if (!self._suppressXamlLiveEdit && !self._suppressXamlCaretEvents) {
                string curTxt = self.XamlCodeWorkbench.Text == null ? "" : self.XamlCodeWorkbench.Text;
                string encLive = self.EncodePayloadPair("xamlPayload", curTxt) +
                                 self.EncodePayloadPair("textPayload", curTxt);
                self.DispatchCommand("xaml_live_edit_source", encLive);
            }
        };
        this.XamlCodeWorkbench.CaretMoved += (object s, EventArgs e) => {
            self.UpdateXamlCodeFooterCaret();
            if (!self._suppressXamlCaretEvents) {
                string enc = self.EncodePayloadPair("codeLine", EditorMath.IntToStr(self.XamlCodeWorkbench.CaretLine)) +
                             self.EncodePayloadPair("codeCol", EditorMath.IntToStr(self.XamlCodeWorkbench.CaretColumn));
                self.DispatchCommand("xaml_code_cursor_sync", enc);
            }
        };

        var xamlStatusBar = new Border();
        this.BindThemeBackground(xamlStatusBar, "Theme.BgPanel");
        this.BindThemeBorder(xamlStatusBar, "Theme.Border");
        xamlStatusBar.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        xamlStatusBar.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(xamlStatusBar, 1);
        this._xamlCodeStatusText = new TextBlock("✓ Valid XAML  |  Ln 1, Col 1");
        this._xamlCodeStatusText.FontSize = 10.5f;
        this._xamlCodeStatusText.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this.BindThemeForeground(this._xamlCodeStatusText, "Theme.Success");
        this._xamlCodeStatusText.VerticalAlignment = VerticalAlignment.Center;
        xamlStatusBar.Child = this._xamlCodeStatusText;

        this._xamlCodePaneWrap.AddChild(this.XamlCodeWorkbench);
        this._xamlCodePaneWrap.AddChild(xamlStatusBar);

        this.XamlSplitPane.AddChild(this._xamlArtboardOuterWrap);
        this.XamlSplitPane.AddChild(this._xamlSplitDivider);
        this.XamlSplitPane.AddChild(this._xamlCodePaneWrap);

        bodyRow.AddChild(this._xamlLeftToolStrip);
        bodyRow.AddChild(this.XamlSplitPane);

        xamlHost.AddChild(this._xamlTopContextBar);
        xamlHost.AddChild(bodyRow);

        this.SelectXamlModalTool("select");
        this.ApplyXamlSplitLayout();

        if (this._paneXaml != null) {
            this._paneXaml.SetContent(xamlHost);
        }
        return xamlHost;
    }

    public void BuildXamlQuickInsertPopup(UIElement anchor) {
        var self = this;
        this.XamlInsertComponentPopup = new Popup();
        this.XamlInsertComponentPopup.PlacementTarget = anchor;
        this.XamlInsertComponentPopup.Placement = "Right";
        this.XamlInsertComponentPopup.StaysOpen = false;

        var card = new Border();
        card.Width = 264.0f;
        card.Padding = new Thickness(6.0f);
        card.CornerRadius = new CornerRadius(6.0f);
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.BorderStrong");

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 5.0f;

        var title = new TextBlock("Insert Component (Ctrl+Space)");
        title.FontSize = 11.0f;
        title.FontWeight = "Bold";
        this.BindThemeForeground(title, "Theme.AccentHover");
        col.AddChild(title);

        var tabs = new StackPanel();
        tabs.Orientation = Orientation.Horizontal;
        tabs.Spacing = 3.0f;
        this._btnInsTabBuiltIn = this.MakeTinyButton("Built-in", "Built-in Aero.UI Controls", "Theme.Accent", "Theme.TextOnAccent", "");
        this.MarkButtonLocalChrome(this._btnInsTabBuiltIn);
        this._btnInsTabBuiltIn.Click += (object s, RoutedEventArgs e) => { self.SelectXamlInsertTab("Built-in"); };
        this._btnInsTabUser = this.MakeTinyButton("UserControls", "Project Reusable HUD Widgets", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnInsTabUser);
        this._btnInsTabUser.Click += (object s, RoutedEventArgs e) => { self.SelectXamlInsertTab("UserControls"); };
        this._btnInsTabTemplates = this.MakeTinyButton("Templates", "Sci-Fi Vector & Bar Templates", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnInsTabTemplates);
        this._btnInsTabTemplates.Click += (object s, RoutedEventArgs e) => { self.SelectXamlInsertTab("Templates"); };
        tabs.AddChild(this._btnInsTabBuiltIn);
        tabs.AddChild(this._btnInsTabUser);
        tabs.AddChild(this._btnInsTabTemplates);
        col.AddChild(tabs);

        this._xamlInsertSearchBox = new TextBox();
        this._xamlInsertSearchBox.PlaceholderText = "Search controls (Button, Grid, SkillSlot...)";
        this._xamlInsertSearchBox.MinWidth = 0.0f;
        this._xamlInsertSearchBox.MinHeight = 0.0f;
        this._xamlInsertSearchBox.Height = 24.0f;
        this._xamlInsertSearchBox.FontSize = 11.0f;
        this._xamlInsertSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.RebuildXamlInsertCatalogList();
        };
        this._xamlInsertSearchBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Escape) {
                self.XamlInsertComponentPopup.IsOpen = false;
                e.Handled = true;
            }
        };
        col.AddChild(this._xamlInsertSearchBox);

        var scroll = new ScrollViewer();
        scroll.MaxHeight = 220.0f;
        this._xamlInsertListPanel = new StackPanel();
        this._xamlInsertListPanel.Orientation = Orientation.Vertical;
        this._xamlInsertListPanel.Spacing = 2.0f;
        scroll.Content = this._xamlInsertListPanel;
        col.AddChild(scroll);

        card.Child = col;
        this.XamlInsertComponentPopup.Child = card;
    }

    public void SelectXamlInsertTab(string cat) {
        this._xamlInsertCategory = cat == null ? "Built-in" : cat;
        bool b0 = this._xamlInsertCategory == "Built-in";
        bool b1 = this._xamlInsertCategory == "UserControls";
        bool b2 = this._xamlInsertCategory == "Templates";
        if (this._btnInsTabBuiltIn != null) {
            this.BindThemeBackground(this._btnInsTabBuiltIn, b0 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnInsTabBuiltIn, b0 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnInsTabUser != null) {
            this.BindThemeBackground(this._btnInsTabUser, b1 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnInsTabUser, b1 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnInsTabTemplates != null) {
            this.BindThemeBackground(this._btnInsTabTemplates, b2 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnInsTabTemplates, b2 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        this.RebuildXamlInsertCatalogList();
    }

    public void OpenXamlQuickInsertPopup() {
        if (this.XamlInsertComponentPopup == null) { return; }
        this.RebuildXamlInsertCatalogList();
        this.XamlInsertComponentPopup.IsOpen = true;
        if (this._xamlInsertSearchBox != null) {
            this._xamlInsertSearchBox.Focus();
        }
    }

    public void RebuildXamlInsertCatalogList() {
        if (this._xamlInsertListPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlInsertListPanel);
        var self = this;
        string q = (this._xamlInsertSearchBox != null && this._xamlInsertSearchBox.Text != null)
            ? this._xamlInsertSearchBox.Text.Trim().ToLower()
            : "";

        string[] kinds = new string[16];
        string[] labels = new string[16];
        string[] cats = new string[16];
        kinds[0] = "Grid"; labels[0] = "Grid (Row/Column Layout)"; cats[0] = "Built-in";
        kinds[1] = "StackPanel"; labels[1] = "StackPanel (Directional Flow)"; cats[1] = "Built-in";
        kinds[2] = "Border"; labels[2] = "Border (Rounded Card)"; cats[2] = "Built-in";
        kinds[3] = "Button"; labels[3] = "Button (Interactive Command)"; cats[3] = "Built-in";
        kinds[4] = "TextBlock"; labels[4] = "TextBlock (Typography Label)"; cats[4] = "Built-in";
        kinds[5] = "TextBox"; labels[5] = "TextBox (Editable Input)"; cats[5] = "Built-in";
        kinds[6] = "ProgressBar"; labels[6] = "ProgressBar (HUD Meter)"; cats[6] = "Built-in";
        kinds[7] = "Slider"; labels[7] = "Slider (Range Control)"; cats[7] = "Built-in";
        kinds[8] = "CheckBox"; labels[8] = "CheckBox (Boolean Toggle)"; cats[8] = "Built-in";
        kinds[9] = "Canvas"; labels[9] = "Canvas (Absolute Coordinates)"; cats[9] = "Built-in";
        kinds[10] = "Image"; labels[10] = "Image (2D Sprite / Atlas)"; cats[10] = "Built-in";
        kinds[11] = "RenderTargetView"; labels[11] = "RenderTargetView (Live 3D Feed)"; cats[11] = "Built-in";
        kinds[12] = "SkillSlot"; labels[12] = "SkillSlot (Action Bar Slot)"; cats[12] = "UserControls";
        kinds[13] = "PathChamfer"; labels[13] = "Sci-Fi Chamfer Armor Frame"; cats[13] = "Templates";
        kinds[14] = "PathHex"; labels[14] = "Sci-Fi Hexagon Badge"; cats[14] = "Templates";
        kinds[15] = "HealthHudBar"; labels[15] = "Sci-Fi Armor HealthBar"; cats[15] = "Templates";

        for (int i = 0; i < 16; i += 1) {
            if (q.Length == 0 && cats[i] != this._xamlInsertCategory) { continue; }
            if (q.Length > 0 && !kinds[i].ToLower().Contains(q) && !labels[i].ToLower().Contains(q)) { continue; }
            string capKind = kinds[i];
            var rowBtn = new Button();
            rowBtn.SetContent(labels[i]);
            rowBtn.Height = 24.0f;
            rowBtn.FontSize = 11.0f;
            rowBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            rowBtn.Padding = new Thickness(7.0f, 1.0f, 7.0f, 1.0f);
            rowBtn.CornerRadius = new CornerRadius(4.0f);
            rowBtn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(rowBtn, "Theme.BgInput");
            this.BindThemeBorder(rowBtn, "Theme.BorderSubtle");
            this.BindThemeForeground(rowBtn, "Theme.TextPrimary");
            this.MarkButtonLocalChrome(rowBtn);
            this.WireXamlPaletteButtonDrag(rowBtn, capKind);
            rowBtn.Click += (object s, RoutedEventArgs e) => {
                if (self.XamlInsertComponentPopup != null) { self.XamlInsertComponentPopup.IsOpen = false; }
                self.DispatchCommand("xaml_insert_control", self.EncodePayloadPair("textPayload", capKind));
            };
            this._xamlInsertListPanel.AddChild(rowBtn);
        }
    }

    public bool _xamlLiveParseOk = true;
    public string _xamlLiveParseMsg = "Valid XAML";

    public void ApplyXamlArtboardTransform() {
        if (this.XamlLiveCanvasHost != null) {
            float zm = this._xamlArtboardZoom;
            if (Math.Absf(zm - 1.0f) < 0.005f && Math.Absf(this._xamlPanX) < 0.2f && Math.Absf(this._xamlPanY) < 0.2f) {
                this.XamlLiveCanvasHost.RenderTransform = null;
            } else {
                var tg = new TransformGroup();
                tg.Add(new ScaleTransform(zm, zm));
                tg.Add(new TranslateTransform(this._xamlPanX, this._xamlPanY));
                this.XamlLiveCanvasHost.RenderTransform = tg;
            }
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void SetXamlArtboardZoom(float zoomVal) {
        this._xamlArtboardZoom = Math.Clampf(zoomVal, 0.35f, 2.50f);
        if (this._btnXamlZoom != null) {
            int pct = EditorMath.RoundToInt(this._xamlArtboardZoom * 100.0f);
            this._btnXamlZoom.SetContent(EditorMath.IntToStr(pct) + "%");
        }
        this.ApplyXamlArtboardTransform();
    }

    public float XamlScreenToArtboardX(float sx) {
        float zm = this._xamlArtboardZoom > 0.05f ? this._xamlArtboardZoom : 1.0f;
        return (sx - this._xamlPanX) / zm;
    }

    public float XamlScreenToArtboardY(float sy) {
        float zm = this._xamlArtboardZoom > 0.05f ? this._xamlArtboardZoom : 1.0f;
        return (sy - this._xamlPanY) / zm;
    }

    public void OnXamlAdornerMouseWheel(MouseWheelEventArgs e) {
        if (e == null || this.XamlAdornerCanvas == null) { return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        if (ctrl || this._xamlActiveTool == "pan") {
            Point mp = e.GetPosition(this.XamlAdornerCanvas);
            float beforeX = this.XamlScreenToArtboardX(mp.X);
            float beforeY = this.XamlScreenToArtboardY(mp.Y);
            float factor = e.DeltaY > 0.0f ? 1.12f : 0.89f;
            float nextZ = Math.Clampf(this._xamlArtboardZoom * factor, 0.35f, 2.50f);
            this._xamlArtboardZoom = nextZ;
            this._xamlPanX = mp.X - beforeX * nextZ;
            this._xamlPanY = mp.Y - beforeY * nextZ;
            this.SetXamlArtboardZoom(nextZ);
            e.Handled = true;
            return;
        }
        if (shift) {
            this._xamlPanX = this._xamlPanX + e.DeltaY * 28.0f;
        } else {
            this._xamlPanY = this._xamlPanY + e.DeltaY * 28.0f;
            this._xamlPanX = this._xamlPanX + e.DeltaX * 28.0f;
        }
        this.ApplyXamlArtboardTransform();
        e.Handled = true;
    }

    public void UpdateXamlCodeFooterCaret() {
        if (this._xamlCodeStatusText == null) { return; }
        int ln = this.XamlCodeWorkbench != null ? (this.XamlCodeWorkbench.CaretLine + 1) : 1;
        int col = this.XamlCodeWorkbench != null ? (this.XamlCodeWorkbench.CaretColumn + 1) : 1;
        string prefix = this._xamlLiveParseOk ? ("✓ " + this._xamlLiveParseMsg) : ("⚠ " + this._xamlLiveParseMsg);
        this._xamlCodeStatusText.Text = prefix + "  |  Ln " + EditorMath.IntToStr(ln) + ", Col " + EditorMath.IntToStr(col);
        this.BindThemeForeground(this._xamlCodeStatusText, this._xamlLiveParseOk ? "Theme.Success" : "Theme.Warning");
    }

    public void HostSetXamlLiveParseStatus(bool isValid, string statusMsg) {
        this._xamlLiveParseOk = isValid;
        this._xamlLiveParseMsg = (statusMsg != null && statusMsg.Length > 0) ? statusMsg : (isValid ? "Valid XAML" : "XML Incomplete");
        this.UpdateXamlCodeFooterCaret();
    }

    public void SetXamlSplitViewMode(int mode) {
        this._xamlSplitMode = EditorMath.Clampi(mode, 0, 3);
        this.ApplyXamlSplitLayout();
    }

    public int GetXamlSplitViewMode() {
        return this._xamlSplitMode;
    }

    public void ToggleXamlSplitSwap() {
        this._xamlSplitSwapped = !this._xamlSplitSwapped;
        this.ApplyXamlSplitLayout();
    }

    public bool IsXamlSplitSwapped() {
        return this._xamlSplitSwapped;
    }

    public void ApplyXamlSplitLayout() {
        UIElement codePane = this._xamlCodePaneWrap != null ? (this._xamlCodePaneWrap as UIElement) : (this.XamlCodeWorkbench as UIElement);
        if (this.XamlSplitPane == null || this._xamlArtboardOuterWrap == null || codePane == null) { return; }

        bool showArtboard = (this._xamlSplitMode != 3);
        bool showCode = (this._xamlSplitMode != 0);
        bool showDivider = showArtboard && showCode;

        if (this._xamlLeftToolStrip != null) {
            this._xamlLeftToolStrip.Visibility = showArtboard ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._xamlArtboardEnvGroup != null) {
            this._xamlArtboardEnvGroup.Visibility = showArtboard ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._xamlSnapAlignGroup != null) {
            this._xamlSnapAlignGroup.Visibility = showArtboard ? Visibility.Visible : Visibility.Collapsed;
        }

        this._xamlArtboardOuterWrap.Visibility = showArtboard ? Visibility.Visible : Visibility.Collapsed;
        codePane.Visibility = showCode ? Visibility.Visible : Visibility.Collapsed;
        if (this.XamlCodeWorkbench != null) {
            this.XamlCodeWorkbench.Visibility = showCode ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._xamlSplitDivider != null) {
            this._xamlSplitDivider.Visibility = showDivider ? Visibility.Visible : Visibility.Collapsed;
        }

        int pctA = EditorMath.Clampi(EditorMath.RoundToInt(this._xamlSplitRatio * 100.0f), 20, 80);
        int pctB = 100 - pctA;
        string spec3 = EditorMath.IntToStr(pctA) + "*,5," + EditorMath.IntToStr(pctB) + "*";

        if (this._xamlSplitMode == 0) {
            this.XamlSplitPane.SetRowDefinitions("*");
            this.XamlSplitPane.SetColumnDefinitions("*");
            UIElement.SetGridRow(this._xamlArtboardOuterWrap, 0);
            UIElement.SetGridColumn(this._xamlArtboardOuterWrap, 0);
        } else if (this._xamlSplitMode == 3) {
            this.XamlSplitPane.SetRowDefinitions("*");
            this.XamlSplitPane.SetColumnDefinitions("*");
            UIElement.SetGridRow(codePane, 0);
            UIElement.SetGridColumn(codePane, 0);
        } else if (this._xamlSplitMode == 1) {
            this.XamlSplitPane.SetRowDefinitions("*");
            this.XamlSplitPane.SetColumnDefinitions(spec3);
            UIElement.SetGridRow(this._xamlArtboardOuterWrap, 0);
            UIElement.SetGridRow(codePane, 0);
            UIElement.SetGridColumn(this._xamlArtboardOuterWrap, this._xamlSplitSwapped ? 2 : 0);
            UIElement.SetGridColumn(codePane, this._xamlSplitSwapped ? 0 : 2);
            if (this._xamlSplitDivider != null) {
                UIElement.SetGridRow(this._xamlSplitDivider, 0);
                UIElement.SetGridColumn(this._xamlSplitDivider, 1);
                var g = this._xamlSplitDivider.Child as Border;
                if (g != null) { g.Width = 3.0f; g.Height = 28.0f; }
            }
        } else {
            this.XamlSplitPane.SetColumnDefinitions("*");
            this.XamlSplitPane.SetRowDefinitions(spec3);
            UIElement.SetGridColumn(this._xamlArtboardOuterWrap, 0);
            UIElement.SetGridColumn(codePane, 0);
            UIElement.SetGridRow(this._xamlArtboardOuterWrap, this._xamlSplitSwapped ? 2 : 0);
            UIElement.SetGridRow(codePane, this._xamlSplitSwapped ? 0 : 2);
            if (this._xamlSplitDivider != null) {
                UIElement.SetGridColumn(this._xamlSplitDivider, 0);
                UIElement.SetGridRow(this._xamlSplitDivider, 1);
                var g2 = this._xamlSplitDivider.Child as Border;
                if (g2 != null) { g2.Width = 28.0f; g2.Height = 3.0f; }
            }
        }

        Button[] mBtns = new Button[4];
        mBtns[0] = this._btnXamlModeUi;
        mBtns[1] = this._btnXamlModeSplitV;
        mBtns[2] = this._btnXamlModeSplitH;
        mBtns[3] = this._btnXamlModeCode;
        string[] mIcons = new string[4];
        mIcons[0] = "split_ui"; mIcons[1] = "split_v"; mIcons[2] = "split_h"; mIcons[3] = "split_code";
        for (int mi = 0; mi < 4; mi += 1) {
            if (mBtns[mi] != null) {
                bool on = (this._xamlSplitMode == mi);
                this.BindThemeBackground(mBtns[mi], on ? "Theme.Accent" : "Theme.BgInput");
                this.SetPureIconButtonContent(mBtns[mi], mIcons[mi], on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.5f);
            }
        }
        if (this._btnXamlSwap != null) {
            this.BindThemeBackground(this._btnXamlSwap, this._xamlSplitSwapped ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnXamlSwap, "swap_panes", this._xamlSplitSwapped ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.5f);
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void SelectXamlModalTool(string toolId) {
        this._xamlActiveTool = (toolId == null || toolId.Length == 0) ? "select" : toolId;
        string[] icons = new string[11];
        icons[0] = "cursor_select"; icons[1] = "cursor_direct"; icons[2] = "hand_pan";
        icons[3] = "eyedropper"; icons[4] = "style_dropper";
        icons[5] = "shape_rect"; icons[6] = "pen_path";
        icons[7] = "layout_grid"; icons[8] = "widget_btn"; icons[9] = "widget_text"; icons[10] = "media_img";
        for (int i = 0; i < this._xamlToolButtons.Length && i < this._xamlToolIds.Length; i += 1) {
            bool active = (this._xamlToolIds[i] == this._xamlActiveTool);
            this.BindThemeBackground(this._xamlToolButtons[i], active ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeBorder(this._xamlToolButtons[i], active ? "Theme.BorderStrong" : "Theme.BorderSubtle");
            if (i < 11) {
                this.SetPureIconButtonContent(this._xamlToolButtons[i], icons[i], active ? "Theme.TextOnAccent" : "Theme.TextSecondary", 15.0f);
            }
        }
    }

    public string GetXamlModalTool() {
        return this._xamlActiveTool;
    }

    public void SetXaml3DBackdrop(bool enabled) {
        this._xaml3DBackdropOn = enabled;
        if (this._xaml3DBackdropImage != null) {
            this._xaml3DBackdropImage.Visibility = enabled ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._xaml3DBackdropDim != null) {
            this._xaml3DBackdropDim.Visibility = enabled ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.XamlLiveCanvasHost != null) {
            this.XamlLiveCanvasHost.Background = new SolidColorBrush("#00000000");
        }
        if (this._btnXamlBackdrop != null) {
            this.BindThemeBackground(this._btnXamlBackdrop, enabled ? "Theme.Accent" : "Theme.BgInput");
            string fg = enabled ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            string ic = enabled ? "Theme.TextOnAccent" : "Theme.AccentHover";
            this.SetDualIconButtonContent(this._btnXamlBackdrop, "backdrop_3d", "", enabled ? "Stage ON" : "Stage", ic, fg, 11.5f);
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void SetXaml3DBackdropEnabled(bool enabled) {
        this.SetXaml3DBackdrop(enabled);
    }

    public bool IsXaml3DBackdropEnabled() {
        return this._xaml3DBackdropOn;
    }

    public void OnXamlArtboardKeyDown(KeyEventArgs e) {
        if (e == null) { return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
        if (alt) {
            if (e.Key == KeyCode.D1) { this.SetXamlSplitViewMode(0); e.Handled = true; return; }
            if (e.Key == KeyCode.D2) { this.SetXamlSplitViewMode(1); e.Handled = true; return; }
            if (e.Key == KeyCode.D3) { this.SetXamlSplitViewMode(2); e.Handled = true; return; }
            if (e.Key == KeyCode.D4) { this.SetXamlSplitViewMode(3); e.Handled = true; return; }
        }
        if (ctrl && e.Key == KeyCode.Space) {
            this.OpenXamlQuickInsertPopup();
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.D) {
            this.DispatchCommand("xaml_duplicate_selected", "");
            e.Handled = true;
            return;
        }
        if (ctrl && shift && e.Key == KeyCode.G) {
            this.DispatchCommand("xaml_unwrap_selected", "");
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.G) {
            this.DispatchCommand("xaml_wrap_selected", this.EncodePayloadPair("textPayload", "Grid"));
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.D0) {
            this._xamlPanX = 0.0f;
            this._xamlPanY = 0.0f;
            this.SetXamlArtboardZoom(1.0f);
            e.Handled = true;
            return;
        }
        if (!ctrl && !alt) {
            if (e.Key == KeyCode.V) { this.SelectXamlModalTool("select"); e.Handled = true; return; }
            if (e.Key == KeyCode.A) { this.SelectXamlModalTool("direct"); e.Handled = true; return; }
            if (e.Key == KeyCode.H || e.Key == KeyCode.Z) { this.SelectXamlModalTool("pan"); e.Handled = true; return; }
            if (e.Key == KeyCode.I) { this.SelectXamlModalTool("eyedropper"); e.Handled = true; return; }
            if (e.Key == KeyCode.K) { this.SelectXamlModalTool("styledropper"); e.Handled = true; return; }
            if (e.Key == KeyCode.M) { this._xamlDrawControlKind = "Border"; this.SelectXamlModalTool("shape"); e.Handled = true; return; }
            if (e.Key == KeyCode.P) { this._xamlDrawControlKind = "PathChamfer"; this.SelectXamlModalTool("pen"); e.Handled = true; return; }
            if (e.Key == KeyCode.G) { this._xamlDrawControlKind = "Grid"; this.SelectXamlModalTool("panel"); e.Handled = true; return; }
            if (e.Key == KeyCode.B) { this._xamlDrawControlKind = "Button"; this.SelectXamlModalTool("button"); e.Handled = true; return; }
            if (e.Key == KeyCode.T) { this._xamlDrawControlKind = "TextBlock"; this.SelectXamlModalTool("text"); e.Handled = true; return; }
            if (e.Key == KeyCode.U) { this._xamlDrawControlKind = "Image"; this.SelectXamlModalTool("media"); e.Handled = true; return; }
            if (e.Key == KeyCode.Delete) { this.DispatchCommand("xaml_delete_selected", ""); e.Handled = true; return; }
        }
    }

    public void RequestSaveScript() {
        string text = this.CodeWorkbench != null ? this.CodeWorkbench.Text : "";
        this.DispatchCommand("save_hotreload", this.EncodePayloadPair("textPayload", text));
    }

    public void RequestSaveXaml() {
        string xamlText = this.XamlCodeWorkbench != null ? this.XamlCodeWorkbench.Text : "";
        string enc = this.EncodePayloadPair("xamlPayload", xamlText) +
                     this.EncodePayloadPair("textPayload", xamlText);
        this.DispatchCommand("save_xaml", enc);
    }

    public void RequestSaveAll() {
        string text = this.CodeWorkbench != null ? this.CodeWorkbench.Text : "";
        string xamlText = this.XamlCodeWorkbench != null ? this.XamlCodeWorkbench.Text : "";
        string enc = this.EncodePayloadPair("textPayload", text) +
                     this.EncodePayloadPair("xamlPayload", xamlText);
        this.DispatchCommand("save_all", enc);
    }

    public void RequestCodeComplete() {
        if (this.CodeWorkbench == null) { return; }
        string enc = this.EncodePayloadPair("codeLine", EditorMath.IntToStr(this.CodeWorkbench.CaretLine)) +
                     this.EncodePayloadPair("codeCol", EditorMath.IntToStr(this.CodeWorkbench.CaretColumn)) +
                     this.EncodePayloadPair("textPayload", this.CodeWorkbench.Text);
        this.DispatchCommand("code_complete", enc);
    }

    public void RequestCodeFormat() {
        if (this.CodeWorkbench == null) { return; }
        this.DispatchCommand("code_format", this.EncodePayloadPair("textPayload", this.CodeWorkbench.Text));
    }

    public void UpdateCodeCaretStatus() {
        if (this.CodeWorkbench == null || this.CodeHoverStatusText == null) { return; }
        this.CodeHoverStatusText.Text = "Ln " + EditorMath.IntToStr(this.CodeWorkbench.CaretLine + 1) +
                                        ", Col " + EditorMath.IntToStr(this.CodeWorkbench.CaretColumn + 1);
    }

    public void OnCodeWorkbenchKeyDown(KeyEventArgs e) {
        if (e == null) { return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        if (ctrl && e.Key == KeyCode.Space) {
            this.RequestCodeComplete();
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.S) {
            this.RequestSaveScript();
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.F9 && this.CodeWorkbench != null) {
            this.CodeWorkbench.ToggleBreakpoint(this.CodeWorkbench.CaretLine + 1);
            e.Handled = true;
        }
    }

    public void OnCodeWorkbenchMouseMove(MouseEventArgs e) {
        if (e == null || this.CodeWorkbench == null) { return; }
        Point mp = e.GetPosition(this.CodeWorkbench);
        float relX = mp.X - 48.0f;
        float relY = mp.Y - 4.0f;
        int estLine = EditorMath.Clampi((int)EditorMath.Floorf(relY / 20.0f) + this.CodeWorkbench.ScrollFirstLine, 0, EditorMath.Maxi(0, this.CodeWorkbench.LineCount() - 1));
        int estCol = relX > 0.0f ? EditorMath.Maxi(0, EditorMath.RoundToInt(relX / 7.8f)) : 0;
        if (estLine == this._lastHoverLine && estCol == this._lastHoverCol) { return; }
        this._lastHoverLine = estLine;
        this._lastHoverCol = estCol;
        string enc = this.EncodePayloadPair("codeLine", EditorMath.IntToStr(estLine)) +
                     this.EncodePayloadPair("codeCol", EditorMath.IntToStr(estCol));
        this.DispatchCommand("code_hover", enc);
    }

    public void HostSetScriptLanguage(string langTag) {
        string lang = (langTag != null && langTag.Length > 0) ? langTag : "rs";
        if (this.CodeWorkbench != null) {
            this.CodeWorkbench.Language = lang;
        }
        if (this._paneScript != null) {
            this._paneScript.Title = (lang == "cs")
                ? "Code (.cs)"
                : this.LocText("PaneScript", "Code (.rs)");
        }
    }

    public void HostGotoScriptLine(int line1Based, int col1Based) {
        if (this.CodeWorkbench == null) { return; }
        int line0 = line1Based > 0 ? line1Based - 1 : 0;
        int col0 = col1Based > 0 ? col1Based - 1 : 0;
        this.CodeWorkbench.SetCaretPosition(line0, col0);
        this.CodeWorkbench.Focus();
        this.UpdateCodeCaretStatus();
    }

    public void HostSetScriptBuffer(string code) {
        if (this.CodeWorkbench == null) { return; }
        this.CodeWorkbench.Text = code == null ? "" : code;
    }

    public string HostGetScriptBuffer() {
        return this.CodeWorkbench != null ? this.CodeWorkbench.Text : "";
    }

    public void HostClearScriptTabs() {
        this._scriptTabPaths = new string[0];
        this._scriptTabTitles = new string[0];
        this._scriptTabActive = new bool[0];
        if (this.CodeTabStrip != null) { this.CodeTabStrip.ClearChildren(); }
    }

    public void HostAddScriptTab(string relPath, string title, bool isActive) {
        this._scriptTabPaths.Push(relPath == null ? "" : relPath);
        this._scriptTabTitles.Push(title == null ? "" : title);
        this._scriptTabActive.Push(isActive);
    }

    public void HostCommitScriptTabs() {
        if (this.CodeTabStrip == null) { return; }
        this.CodeTabStrip.ClearChildren();
        var self = this;
        for (int i = 0; i < this._scriptTabPaths.Length; i += 1) {
            string path = this._scriptTabPaths[i];
            string title = this._scriptTabTitles[i];
            bool active = this._scriptTabActive[i];
            string capturedPath = path;

            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 2.0f;

            var tabBtn = new Button();
            tabBtn.SetContent(title);
            tabBtn.SetToolTip(path);
            tabBtn.Height = 22.0f;
            tabBtn.FontSize = 11.0f;
            tabBtn.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
            tabBtn.CornerRadius = new CornerRadius(4.0f);
            tabBtn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(tabBtn, "Theme.BorderSubtle");
            this.BindThemeBackground(tabBtn, active ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(tabBtn, active ? "Theme.TextOnAccent" : "Theme.TextSecondary");
            this.MarkButtonLocalChrome(tabBtn);
            tabBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("open_script_tab", self.EncodePayloadPair("assetPath", capturedPath));
            };
            row.AddChild(tabBtn);

            if (this._scriptTabPaths.Length > 1) {
                var closeBtn = new Button();
                closeBtn.Height = 22.0f;
                closeBtn.Width = 20.0f;
                closeBtn.Padding = new Thickness(0.0f);
                closeBtn.CornerRadius = new CornerRadius(4.0f);
                closeBtn.BorderThickness = new Thickness(1.0f);
                closeBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
                closeBtn.VerticalContentAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(closeBtn, "Theme.BgInput");
                this.BindThemeBorder(closeBtn, "Theme.BorderSubtle");
                this.MarkButtonLocalChrome(closeBtn);
                this.SetPureIconButtonContent(closeBtn, "close", "Theme.TextMuted", 9.0f);
                closeBtn.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("close_script_tab", self.EncodePayloadPair("assetPath", capturedPath));
                };
                row.AddChild(closeBtn);
            }
            this.CodeTabStrip.AddChild(row);
        }
    }

    public void HostBeginCodeCompletions() {
        this._stagingCompletions = new string[0];
    }

    public void HostAddCodeCompletion(string label) {
        if (label != null && label.Length > 0) {
            this._stagingCompletions.Push(label);
        }
    }

    public void HostCommitCodeCompletions() {
        this.LastCompletionCount = this._stagingCompletions != null ? this._stagingCompletions.Length : 0;
        if (this.CodeWorkbench != null) {
            if (this.LastCompletionCount > 0) {
                this.CodeWorkbench.ShowCompletions(this._stagingCompletions);
            } else {
                this.CodeWorkbench.HideCompletions();
            }
        }
    }

    public void HostSetCodeHoverText(string statusLine) {
        if (this.CodeHoverStatusText != null) {
            this.CodeHoverStatusText.Text = statusLine == null ? "" : statusLine;
        }
    }

    public string StripXmlCommentsForPreview(string raw) {
        if (raw == null || raw.Length == 0) { return ""; }
        string s = raw;
        int guard = 0;
        while (guard < 64) {
            int start = s.IndexOf("<!--");
            if (start < 0) { break; }
            string tail = s.Substring(start + 4);
            int relEnd = tail.IndexOf("-->");
            if (relEnd < 0) {
                s = s.Substring(0, start);
                break;
            }
            s = s.Substring(0, start) + tail.Substring(relEnd + 3);
            guard += 1;
        }
        return s.Trim();
    }

    public void MountLiveXamlPreviewTree(string xamlText) {
        if (this.XamlLiveCanvasHost == null) { return; }
        string safe = xamlText == null ? "" : xamlText;
        if (safe == this._lastMountedPreviewXaml) { return; }
        this._lastMountedPreviewXaml = safe;
        string cleanXaml = this.StripXmlCommentsForPreview(safe);
        if (cleanXaml.Length == 0) {
            UIElement oldEmpty = this.XamlLiveCanvasHost.Child;
            this.XamlLiveCanvasHost.Child = null;
            if (oldEmpty != null) { oldEmpty.DisposeSubtree(); }
            return;
        }
        UIElement parsed = XamlReader.Parse(cleanXaml);
        if (parsed != null) {
            parsed.IsHitTestVisible = false;
            if (!ParseUtil.IsNaN(parsed.Width)) {
                parsed.HorizontalAlignment = HorizontalAlignment.Left;
            }
            if (!ParseUtil.IsNaN(parsed.Height)) {
                parsed.VerticalAlignment = VerticalAlignment.Top;
            }
            UIElement prev = this.XamlLiveCanvasHost.Child;
            this.XamlLiveCanvasHost.Child = parsed;
            if (prev != null && prev != parsed) { prev.DisposeSubtree(); }
        }
    }

    public void HostSetXamlBuffer(string xamlText) {
        string safe = xamlText == null ? "" : xamlText;
        if (this.XamlCodeWorkbench != null) {
            this._suppressXamlCaretEvents = true;
            this._suppressXamlLiveEdit = true;
            this.XamlCodeWorkbench.Text = safe;
            this._suppressXamlLiveEdit = false;
            this._suppressXamlCaretEvents = false;
        }
        this.MountLiveXamlPreviewTree(safe);
        this.HostSetXamlLiveParseStatus(true, "Valid XAML");
    }

    public string HostGetXamlBuffer() {
        return this.XamlCodeWorkbench != null ? this.XamlCodeWorkbench.Text : "";
    }

    public void HostClearXamlElementBounds() {
        this._xamlElIds = new int[0];
        this._xamlElTags = new string[0];
        this._xamlElXs = new float[0];
        this._xamlElYs = new float[0];
        this._xamlElWs = new float[0];
        this._xamlElHs = new float[0];
    }

    public void HostAddXamlElementBounds(int elemId, string tagName, float x, float y, float w, float h) {
        this._xamlElIds.Push(elemId);
        this._xamlElTags.Push(tagName == null ? "" : tagName);
        this._xamlElXs.Push(x);
        this._xamlElYs.Push(y);
        this._xamlElWs.Push(w);
        this._xamlElHs.Push(h);
    }

    public void HostClearXamlGuides() {
        this._xamlGuideVertical = new bool[0];
        this._xamlGuidePos = new float[0];
        this._xamlGuideStart = new float[0];
        this._xamlGuideEnd = new float[0];
        this._xamlGuideKinds = new string[0];
        this._xamlGuideLabels = new string[0];
    }

    public void HostAddXamlGuide(bool vertical, float pos, float start, float end, string kind) {
        this.HostAddXamlGuideEx(vertical, pos, start, end, kind, "");
    }

    public void HostAddXamlGuideEx(bool vertical, float pos, float start, float end, string kind, string label) {
        this._xamlGuideVertical.Push(vertical);
        this._xamlGuidePos.Push(pos);
        this._xamlGuideStart.Push(start);
        this._xamlGuideEnd.Push(end);
        this._xamlGuideKinds.Push(kind == null ? "" : kind);
        this._xamlGuideLabels.Push(label == null ? "" : label);
    }

    public void HostSetXamlMultiSelection(string selectedCsv, int keyObjectId) {
        this._xamlKeyObjectId = keyObjectId;
        this._xamlMultiSelIds = new int[0];
        if (selectedCsv != null && selectedCsv.Length > 0) {
            string[] parts = selectedCsv.Split(",");
            for (int i = 0; i < parts.Length; i += 1) {
                int parsed = ParseUtil.ParseInt(parts[i], -1);
                if (parsed >= 0) { this._xamlMultiSelIds.Push(parsed); }
            }
        }
    }

    public void HostClearXamlGridTracks() {
        this._xamlActiveGridId = -1;
        this._xamlTrackIsCol = new bool[0];
        this._xamlTrackIndices = new int[0];
        this._xamlTrackSpecs = new string[0];
        this._xamlTrackStarts = new float[0];
        this._xamlTrackLengths = new float[0];
    }

    public void HostAddXamlGridTrack(int gridId, bool isCol, int idx, string spec, float startPx, float lenPx) {
        this._xamlActiveGridId = gridId;
        this._xamlTrackIsCol.Push(isCol);
        this._xamlTrackIndices.Push(idx);
        this._xamlTrackSpecs.Push(spec == null ? "1*" : spec);
        this._xamlTrackStarts.Push(startPx);
        this._xamlTrackLengths.Push(lenPx);
    }

    public void HostSetXamlScopeBreadcrumb(string idsCsv, string labelsCsv) {
        if (this._xamlBreadcrumbPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlBreadcrumbPanel);
        var self = this;
        string[] ids = (idsCsv != null && idsCsv.Length > 0) ? idsCsv.Split("|") : new string[0];
        string[] lbls = (labelsCsv != null && labelsCsv.Length > 0) ? labelsCsv.Split("|") : new string[0];
        if (ids.Length == 0 || lbls.Length == 0) {
            var rootTb = new TextBlock("XAML");
            rootTb.FontSize = 11.0f;
            this.BindThemeForeground(rootTb, "Theme.AccentHover");
            this._xamlBreadcrumbPanel.AddChild(rootTb);
            return;
        }
        for (int i = 0; i < ids.Length && i < lbls.Length; i += 1) {
            if (i > 0) {
                var sep = new TextBlock(">");
                sep.FontSize = 10.0f;
                sep.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(sep, "Theme.TextMuted");
                this._xamlBreadcrumbPanel.AddChild(sep);
            }
            int capId = ParseUtil.ParseInt(ids[i], -1);
            bool isLast = (i == ids.Length - 1);
            var b = new Button();
            b.SetContent(lbls[i]);
            b.Height = 20.0f;
            b.FontSize = 10.5f;
            b.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
            b.CornerRadius = new CornerRadius(3.0f);
            b.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(b, isLast ? "Theme.AccentSubtle" : "Theme.BgInput");
            this.BindThemeBorder(b, isLast ? "Theme.BorderStrong" : "Theme.BorderSubtle");
            this.BindThemeForeground(b, isLast ? "Theme.AccentHover" : "Theme.TextSecondary");
            this.MarkButtonLocalChrome(b);
            b.Click += (object s, RoutedEventArgs e) => {
                if (capId >= 0) {
                    self.DispatchCommand("xaml_select_element", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)));
                }
            };
            this._xamlBreadcrumbPanel.AddChild(b);
        }
    }

    public bool IsCreationToolActive() {
        return this._xamlActiveTool == "shape" ||
               this._xamlActiveTool == "pen" ||
               this._xamlActiveTool == "panel" ||
               this._xamlActiveTool == "button" ||
               this._xamlActiveTool == "text" ||
               this._xamlActiveTool == "media";
    }

    public int HitTestXamlAdornerHandleLocal(float lx, float ly) {
        if (!this._xamlAdornerVisible) { return -1; }
        float x = this._xamlAdornerX;
        float y = this._xamlAdornerY;
        float w = this._xamlAdornerW > 2.0f ? this._xamlAdornerW : 64.0f;
        float h = this._xamlAdornerH > 2.0f ? this._xamlAdornerH : 28.0f;
        float mx = x + w * 0.5f;
        float my = y + h * 0.5f;
        float rx = x + w;
        float by = y + h;
        float hitR = 6.5f / (this._xamlArtboardZoom > 0.2f ? this._xamlArtboardZoom : 1.0f);
        if (Math.Absf(lx - x) <= hitR && Math.Absf(ly - y) <= hitR) { return 0; }
        if (Math.Absf(lx - mx) <= hitR && Math.Absf(ly - y) <= hitR) { return 1; }
        if (Math.Absf(lx - rx) <= hitR && Math.Absf(ly - y) <= hitR) { return 2; }
        if (Math.Absf(lx - x) <= hitR && Math.Absf(ly - my) <= hitR) { return 3; }
        if (Math.Absf(lx - rx) <= hitR && Math.Absf(ly - my) <= hitR) { return 4; }
        if (Math.Absf(lx - x) <= hitR && Math.Absf(ly - by) <= hitR) { return 5; }
        if (Math.Absf(lx - mx) <= hitR && Math.Absf(ly - by) <= hitR) { return 6; }
        if (Math.Absf(lx - rx) <= hitR && Math.Absf(ly - by) <= hitR) { return 7; }
        return -1;
    }

    public float SnapXamlCoord(float v) {
        float step = this._xamlSnapGridOn ? 8.0f : 1.0f;
        return (float)EditorMath.RoundToInt(v / step) * step;
    }

    public void OnXamlAdornerLeftDown(MouseButtonEventArgs e) {
        if (e == null || this.XamlAdornerCanvas == null) { return; }
        this.XamlAdornerCanvas.Focus();
        Point pt = e.GetPosition(this.XamlAdornerCanvas);
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());

        // 0. Hand Pan Tool (H)
        if (this._xamlActiveTool == "pan") {
            if (e.ClickCount >= 2) {
                this._xamlPanX = 0.0f;
                this._xamlPanY = 0.0f;
                this.SetXamlArtboardZoom(1.0f);
                e.Handled = true;
                return;
            }
            this._xamlPanDragActive = true;
            this._xamlPanStartMouseX = pt.X;
            this._xamlPanStartMouseY = pt.Y;
            this._xamlPanOrigX = this._xamlPanX;
            this._xamlPanOrigY = this._xamlPanY;
            this.XamlAdornerCanvas.CaptureMouse();
            e.Handled = true;
            return;
        }

        float lx = this.XamlScreenToArtboardX(pt.X);
        float ly = this.XamlScreenToArtboardY(pt.Y);

        // 1. Check Blend Grid Rail Adorner Header Click (Top 18px = Columns, Left 18px = Rows)
        if (this._xamlShowGridRailsOn && this._xamlActiveGridId >= 0 && this._xamlTrackIsCol.Length > 0) {
            float gx = 0.0f;
            float gy = 0.0f;
            for (int bi = 0; bi < this._xamlElIds.Length; bi += 1) {
                if (this._xamlElIds[bi] == this._xamlActiveGridId) {
                    gx = this._xamlElXs[bi];
                    gy = this._xamlElYs[bi];
                    break;
                }
            }
            if (ly >= 0.0f && ly <= 18.0f && lx >= gx) {
                float relColX = lx - gx;
                for (int ti = 0; ti < this._xamlTrackIsCol.Length; ti += 1) {
                    if (!this._xamlTrackIsCol[ti]) { continue; }
                    float mid = this._xamlTrackStarts[ti] + this._xamlTrackLengths[ti] * 0.5f;
                    if (Math.Absf(relColX - mid) <= 20.0f) {
                        string encCyc = this.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(this._xamlActiveGridId)) +
                                        this.EncodePayloadPair("extra.isColumn", "1") +
                                        this.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(this._xamlTrackIndices[ti]));
                        this.DispatchCommand("xaml_cycle_grid_track", encCyc);
                        e.Handled = true;
                        return;
                    }
                }
                string encSplit = this.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(this._xamlActiveGridId)) +
                                  this.EncodePayloadPair("extra.isColumn", "1") +
                                  this.EncodePayloadPair("extra.offsetPx", this.FloatToStr(relColX));
                this.DispatchCommand("xaml_split_grid_track", encSplit);
                e.Handled = true;
                return;
            }
            if (lx >= 0.0f && lx <= 18.0f && ly >= gy) {
                float relRowY = ly - gy;
                for (int ti = 0; ti < this._xamlTrackIsCol.Length; ti += 1) {
                    if (this._xamlTrackIsCol[ti]) { continue; }
                    float mid = this._xamlTrackStarts[ti] + this._xamlTrackLengths[ti] * 0.5f;
                    if (Math.Absf(relRowY - mid) <= 16.0f) {
                        string encCycR = this.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(this._xamlActiveGridId)) +
                                         this.EncodePayloadPair("extra.isColumn", "0") +
                                         this.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(this._xamlTrackIndices[ti]));
                        this.DispatchCommand("xaml_cycle_grid_track", encCycR);
                        e.Handled = true;
                        return;
                    }
                }
                string encSplitR = this.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(this._xamlActiveGridId)) +
                                   this.EncodePayloadPair("extra.isColumn", "0") +
                                   this.EncodePayloadPair("extra.offsetPx", this.FloatToStr(relRowY));
                this.DispatchCommand("xaml_split_grid_track", encSplitR);
                e.Handled = true;
                return;
            }
        }

        // 2. Draw-to-Insert Rubberband Mode
        if (this.IsCreationToolActive()) {
            this._xamlRubberbandActive = true;
            this._xamlDragStartLX = this.SnapXamlCoord(lx);
            this._xamlDragStartLY = this.SnapXamlCoord(ly);
            this._xamlDragCurDx = 0.0f;
            this._xamlDragCurDy = 0.0f;
            this.XamlAdornerCanvas.CaptureMouse();
            e.Handled = true;
            return;
        }

        // 3. Eyedropper (I) or Style Dropper Tool (K)
        if (this._xamlActiveTool == "eyedropper") {
            string encEye = this.EncodePayloadPair("xamlClickX", this.FloatToStr(lx)) +
                            this.EncodePayloadPair("xamlClickY", this.FloatToStr(ly)) +
                            this.EncodePayloadPair("extra.directLeaf", "1");
            this.DispatchCommand("xaml_canvas_click", encEye);
            this.SelectXamlModalTool("select");
            e.Handled = true;
            return;
        }
        if (this._xamlActiveTool == "styledropper") {
            if (this._xamlStyleDropperSourceId < 0 && this._xamlAdornerElemId >= 0) {
                this._xamlStyleDropperSourceId = this._xamlAdornerElemId;
            }
            string encStyle = this.EncodePayloadPair("xamlClickX", this.FloatToStr(lx)) +
                              this.EncodePayloadPair("xamlClickY", this.FloatToStr(ly)) +
                              this.EncodePayloadPair("extra.styleDropperSourceId", EditorMath.IntToStr(this._xamlStyleDropperSourceId));
            this.DispatchCommand("xaml_canvas_click", encStyle);
            e.Handled = true;
            return;
        }

        // 4. Resize Handle or Drag Move (unless Ctrl multi-selecting or Direct Select tool)
        if (this._xamlAdornerVisible && !ctrl && this._xamlActiveTool == "select") {
            int hIdx = this.HitTestXamlAdornerHandleLocal(lx, ly);
            float aw = this._xamlAdornerW > 2.0f ? this._xamlAdornerW : 64.0f;
            float ah = this._xamlAdornerH > 2.0f ? this._xamlAdornerH : 28.0f;
            bool insideBody = lx >= this._xamlAdornerX && lx <= this._xamlAdornerX + aw &&
                              ly >= this._xamlAdornerY && ly <= this._xamlAdornerY + ah;
            if (hIdx >= 0 || insideBody) {
                this._xamlDragActive = true;
                this._xamlDragHandle = hIdx;
                this._xamlDragStartLX = lx;
                this._xamlDragStartLY = ly;
                this._xamlDragOrigX = this._xamlAdornerX;
                this._xamlDragOrigY = this._xamlAdornerY;
                this._xamlDragOrigW = aw;
                this._xamlDragOrigH = ah;
                this._xamlDragCurDx = 0.0f;
                this._xamlDragCurDy = 0.0f;
                this._xamlLiveHasGuideX = false;
                this._xamlLiveHasGuideY = false;
                this.XamlAdornerCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
        }

        string enc = this.EncodePayloadPair("xamlClickX", this.FloatToStr(lx)) +
                     this.EncodePayloadPair("xamlClickY", this.FloatToStr(ly)) +
                     this.EncodePayloadPair("extra.ctrlToggle", ctrl ? "1" : "0") +
                     this.EncodePayloadPair("extra.directLeaf", this._xamlActiveTool == "direct" ? "1" : "0");
        this.DispatchCommand("xaml_canvas_click", enc);
        e.Handled = true;
    }

    public void OnXamlAdornerMouseMove(MouseEventArgs e) {
        if (e == null || this.XamlAdornerCanvas == null) { return; }
        Point pt = e.GetPosition(this.XamlAdornerCanvas);
        float prevMouseX = this._xamlHoverMouseX;
        float prevMouseY = this._xamlHoverMouseY;
        this._xamlHoverMouseX = pt.X;
        this._xamlHoverMouseY = pt.Y;

        if (this._xamlPanDragActive) {
            this._xamlPanX = this._xamlPanOrigX + (pt.X - this._xamlPanStartMouseX);
            this._xamlPanY = this._xamlPanOrigY + (pt.Y - this._xamlPanStartMouseY);
            this.ApplyXamlArtboardTransform();
            return;
        }

        float lx = this.XamlScreenToArtboardX(pt.X);
        float ly = this.XamlScreenToArtboardY(pt.Y);

        if (this._xamlRubberbandActive) {
            this._xamlDragCurDx = this.SnapXamlCoord(lx) - this._xamlDragStartLX;
            this._xamlDragCurDy = this.SnapXamlCoord(ly) - this._xamlDragStartLY;
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }

        if (!this._xamlDragActive) {
            int nextHoverId = -1;
            string nextHoverTag = "";
            for (int hi = this._xamlElIds.Length - 1; hi >= 0; hi -= 1) {
                int candId = this._xamlElIds[hi];
                if (candId <= 0 || candId == this._xamlAdornerElemId) { continue; }
                if (lx >= this._xamlElXs[hi] && lx <= this._xamlElXs[hi] + this._xamlElWs[hi] &&
                    ly >= this._xamlElYs[hi] && ly <= this._xamlElYs[hi] + this._xamlElHs[hi]) {
                    nextHoverId = candId;
                    nextHoverTag = this._xamlElTags[hi];
                    break;
                }
            }
            bool hoverChanged = (nextHoverId != this._xamlHoveredElemId);
            this._xamlHoveredElemId = nextHoverId;
            this._xamlHoveredElemTag = nextHoverTag;
            bool inRailZone = this._xamlShowGridRailsOn && (lx <= 22.0f || ly <= 22.0f);
            bool rulerTickMoved = this._xamlRulersOn && (Math.Absf(pt.X - prevMouseX) >= 2.0f || Math.Absf(pt.Y - prevMouseY) >= 2.0f);
            if (hoverChanged || inRailZone || rulerTickMoved) {
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            return;
        }

        float rawDx = lx - this._xamlDragStartLX;
        float rawDy = ly - this._xamlDragStartLY;
        this._xamlDragCurDx = rawDx;
        this._xamlDragCurDy = rawDy;

        float cw = this.XamlAdornerCanvas.ActualWidth > 20.0f ? this.XamlAdornerCanvas.ActualWidth : 420.0f;
        float ch = this.XamlAdornerCanvas.ActualHeight > 20.0f ? this.XamlAdornerCanvas.ActualHeight : 360.0f;

        float cx = this._xamlDragOrigX;
        float cy = this._xamlDragOrigY;
        float nw = this._xamlDragOrigW;
        float nh = this._xamlDragOrigH;
        int hIdx = this._xamlDragHandle;
        if (hIdx < 0) {
            cx = this.SnapXamlCoord(this._xamlDragOrigX + rawDx);
            cy = this.SnapXamlCoord(this._xamlDragOrigY + rawDy);
        } else {
            bool aL = (hIdx == 0 || hIdx == 3 || hIdx == 5);
            bool aR = (hIdx == 2 || hIdx == 4 || hIdx == 7);
            bool aT = (hIdx == 0 || hIdx == 1 || hIdx == 2);
            bool aB = (hIdx == 5 || hIdx == 6 || hIdx == 7);
            if (aR) { nw = Math.Maxf(8.0f, this.SnapXamlCoord(this._xamlDragOrigW + rawDx)); }
            else if (aL) { nw = Math.Maxf(8.0f, this.SnapXamlCoord(this._xamlDragOrigW - rawDx)); cx = this._xamlDragOrigX + (this._xamlDragOrigW - nw); }
            if (aB) { nh = Math.Maxf(8.0f, this.SnapXamlCoord(this._xamlDragOrigH + rawDy)); }
            else if (aT) { nh = Math.Maxf(8.0f, this.SnapXamlCoord(this._xamlDragOrigH - rawDy)); cy = this._xamlDragOrigY + (this._xamlDragOrigH - nh); }
        }

        this._xamlLiveHasGuideX = false;
        this._xamlLiveHasGuideY = false;
        if (this._xamlSnapGuidesOn) {
            float bestDx = 6.0f;
            float bestDy = 6.0f;
            float snapShiftX = 0.0f;
            float snapShiftY = 0.0f;
            float midX = cx + nw * 0.5f;
            float midY = cy + nh * 0.5f;
            bool checkL = (hIdx < 0 || hIdx == 0 || hIdx == 3 || hIdx == 5);
            bool checkR = (hIdx < 0 || hIdx == 2 || hIdx == 4 || hIdx == 7);
            bool checkT = (hIdx < 0 || hIdx == 0 || hIdx == 1 || hIdx == 2);
            bool checkB = (hIdx < 0 || hIdx == 5 || hIdx == 6 || hIdx == 7);
            if (hIdx < 0 && Math.Absf(midX - cw * 0.5f) < bestDx) {
                bestDx = Math.Absf(midX - cw * 0.5f);
                snapShiftX = (cw * 0.5f) - midX;
                this._xamlLiveHasGuideX = true;
                this._xamlLiveGuideX = cw * 0.5f;
            }
            if (hIdx < 0 && Math.Absf(midY - ch * 0.5f) < bestDy) {
                bestDy = Math.Absf(midY - ch * 0.5f);
                snapShiftY = (ch * 0.5f) - midY;
                this._xamlLiveHasGuideY = true;
                this._xamlLiveGuideY = ch * 0.5f;
            }
            for (int si = 0; si < this._xamlElIds.Length; si += 1) {
                if (this._xamlElIds[si] == this._xamlAdornerElemId || this._xamlElIds[si] <= 0) { continue; }
                float sx0 = this._xamlElXs[si];
                float sy0 = this._xamlElYs[si];
                float sxM = sx0 + this._xamlElWs[si] * 0.5f;
                float syM = sy0 + this._xamlElHs[si] * 0.5f;
                float sx1 = sx0 + this._xamlElWs[si];
                float sy1 = sy0 + this._xamlElHs[si];
                if (checkL && Math.Absf(cx - sx0) < bestDx) { bestDx = Math.Absf(cx - sx0); snapShiftX = sx0 - cx; this._xamlLiveHasGuideX = true; this._xamlLiveGuideX = sx0; }
                if (checkL && Math.Absf(cx - sx1) < bestDx) { bestDx = Math.Absf(cx - sx1); snapShiftX = sx1 - cx; this._xamlLiveHasGuideX = true; this._xamlLiveGuideX = sx1; }
                if (hIdx < 0 && Math.Absf(midX - sxM) < bestDx) { bestDx = Math.Absf(midX - sxM); snapShiftX = sxM - midX; this._xamlLiveHasGuideX = true; this._xamlLiveGuideX = sxM; }
                if (checkR && Math.Absf(cx + nw - sx0) < bestDx) { bestDx = Math.Absf(cx + nw - sx0); snapShiftX = sx0 - (cx + nw); this._xamlLiveHasGuideX = true; this._xamlLiveGuideX = sx0; }
                if (checkR && Math.Absf(cx + nw - sx1) < bestDx) { bestDx = Math.Absf(cx + nw - sx1); snapShiftX = sx1 - (cx + nw); this._xamlLiveHasGuideX = true; this._xamlLiveGuideX = sx1; }
                if (checkT && Math.Absf(cy - sy0) < bestDy) { bestDy = Math.Absf(cy - sy0); snapShiftY = sy0 - cy; this._xamlLiveHasGuideY = true; this._xamlLiveGuideY = sy0; }
                if (checkT && Math.Absf(cy - sy1) < bestDy) { bestDy = Math.Absf(cy - sy1); snapShiftY = sy1 - cy; this._xamlLiveHasGuideY = true; this._xamlLiveGuideY = sy1; }
                if (hIdx < 0 && Math.Absf(midY - syM) < bestDy) { bestDy = Math.Absf(midY - syM); snapShiftY = syM - midY; this._xamlLiveHasGuideY = true; this._xamlLiveGuideY = syM; }
                if (checkB && Math.Absf(cy + nh - sy0) < bestDy) { bestDy = Math.Absf(cy + nh - sy0); snapShiftY = sy0 - (cy + nh); this._xamlLiveHasGuideY = true; this._xamlLiveGuideY = sy0; }
                if (checkB && Math.Absf(cy + nh - sy1) < bestDy) { bestDy = Math.Absf(cy + nh - sy1); snapShiftY = sy1 - (cy + nh); this._xamlLiveHasGuideY = true; this._xamlLiveGuideY = sy1; }
            }
            if (hIdx < 0) {
                cx = (float)EditorMath.RoundToInt(cx + snapShiftX);
                cy = (float)EditorMath.RoundToInt(cy + snapShiftY);
            } else {
                if (checkR) { nw = Math.Maxf(8.0f, (float)EditorMath.RoundToInt(nw + snapShiftX)); }
                else if (checkL) { float nextW = Math.Maxf(8.0f, (float)EditorMath.RoundToInt(nw - snapShiftX)); cx = cx + (nw - nextW); nw = nextW; }
                if (checkB) { nh = Math.Maxf(8.0f, (float)EditorMath.RoundToInt(nh + snapShiftY)); }
                else if (checkT) { float nextH = Math.Maxf(8.0f, (float)EditorMath.RoundToInt(nh - snapShiftY)); cy = cy + (nh - nextH); nh = nextH; }
            }
        }

        if (hIdx < 0) {
            cx = Math.Clampf(cx, 0.0f, Math.Maxf(0.0f, cw - nw));
            cy = Math.Clampf(cy, 0.0f, Math.Maxf(0.0f, ch - nh));
            this._xamlDragCurDx = cx - this._xamlDragOrigX;
            this._xamlDragCurDy = cy - this._xamlDragOrigY;
        } else {
            if (cx < 0.0f) { nw = Math.Maxf(8.0f, nw + cx); cx = 0.0f; }
            if (cy < 0.0f) { nh = Math.Maxf(8.0f, nh + cy); cy = 0.0f; }
            nw = Math.Clampf(nw, 8.0f, Math.Maxf(8.0f, cw - cx));
            nh = Math.Clampf(nh, 8.0f, Math.Maxf(8.0f, ch - cy));
            bool checkL = (hIdx == 0 || hIdx == 3 || hIdx == 5);
            bool checkR = (hIdx == 2 || hIdx == 4 || hIdx == 7);
            bool checkT = (hIdx == 0 || hIdx == 1 || hIdx == 2);
            bool checkB = (hIdx == 5 || hIdx == 6 || hIdx == 7);
            if (checkL) { this._xamlDragCurDx = cx - this._xamlDragOrigX; }
            else if (checkR) { this._xamlDragCurDx = nw - this._xamlDragOrigW; }
            if (checkT) { this._xamlDragCurDy = cy - this._xamlDragOrigY; }
            else if (checkB) { this._xamlDragCurDy = nh - this._xamlDragOrigH; }
        }
        this._xamlAdornerX = cx;
        this._xamlAdornerY = cy;
        this._xamlAdornerW = nw;
        this._xamlAdornerH = nh;
        this.XamlAdornerCanvas.InvalidateDraw();
    }

    public void OnXamlAdornerLeftUp(MouseButtonEventArgs e) {
        if (this._xamlPanDragActive) {
            this._xamlPanDragActive = false;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.ReleaseMouseCapture(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._xamlRubberbandActive) {
            this._xamlRubberbandActive = false;
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.ReleaseMouseCapture();
            }
            float rx = Math.Minf(this._xamlDragStartLX, this._xamlDragStartLX + this._xamlDragCurDx);
            float ry = Math.Minf(this._xamlDragStartLY, this._xamlDragStartLY + this._xamlDragCurDy);
            float rw = Math.Absf(this._xamlDragCurDx);
            float rh = Math.Absf(this._xamlDragCurDy);
            float cw = this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualWidth > 20.0f ? this.XamlAdornerCanvas.ActualWidth : 800.0f;
            float ch = this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualHeight > 20.0f ? this.XamlAdornerCanvas.ActualHeight : 600.0f;
            string encIns = this.EncodePayloadPair("textPayload", this._xamlDrawControlKind) +
                            this.EncodePayloadPair("xamlClickX", this.FloatToStr(rx)) +
                            this.EncodePayloadPair("xamlClickY", this.FloatToStr(ry)) +
                            this.EncodePayloadPair("xamlResizeDx", this.FloatToStr(rw)) +
                            this.EncodePayloadPair("xamlResizeDy", this.FloatToStr(rh)) +
                            this.EncodePayloadPair("extra.canvasW", this.FloatToStr(cw)) +
                            this.EncodePayloadPair("extra.canvasH", this.FloatToStr(ch));
            this.DispatchCommand("xaml_draw_insert", encIns);
            bool keepDrawing = (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt()));
            if (!keepDrawing) {
                this.SelectXamlModalTool("select");
            }
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (!this._xamlDragActive) { return; }
        this._xamlDragActive = false;
        this._xamlLiveHasGuideX = false;
        this._xamlLiveHasGuideY = false;
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.ReleaseMouseCapture();
        }
        float cw2 = this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualWidth > 20.0f ? this.XamlAdornerCanvas.ActualWidth : 420.0f;
        float ch2 = this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualHeight > 20.0f ? this.XamlAdornerCanvas.ActualHeight : 360.0f;
        if (Math.Absf(this._xamlDragCurDx) >= 1.0f || Math.Absf(this._xamlDragCurDy) >= 1.0f) {
            string enc = this.EncodePayloadPair("xamlResizeDx", this.FloatToStr(this._xamlDragCurDx)) +
                         this.EncodePayloadPair("xamlResizeDy", this.FloatToStr(this._xamlDragCurDy)) +
                         this.EncodePayloadPair("xamlHandleIndex", EditorMath.IntToStr(this._xamlDragHandle)) +
                         this.EncodePayloadPair("extra.snapToGuides", this._xamlSnapGuidesOn ? "1" : "0") +
                         this.EncodePayloadPair("extra.gridStep", this._xamlSnapGridOn ? "8" : "1") +
                         this.EncodePayloadPair("extra.canvasW", this.FloatToStr(cw2)) +
                         this.EncodePayloadPair("extra.canvasH", this.FloatToStr(ch2)) +
                         this.EncodePayloadPair("extra.editPhase", "2");
            this.DispatchCommand("xaml_resize_selected", enc);
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
        if (e != null) { e.Handled = true; }
    }

    public void HostSetXamlSelectionAdorner(int elemId, string tagName, int line1Based, float x, float y, float w, float h, bool visible) {
        this.HostSetXamlSelectionAdornerEx(elemId, tagName, line1Based, line1Based, x, y, w, h, visible);
    }

    public void HostSetXamlSelectionAdornerEx(int elemId, string tagName, int startLine1, int endLine1, float x, float y, float w, float h, bool visible) {
        this._xamlAdornerElemId = elemId;
        this._xamlAdornerTag = tagName == null ? "" : tagName;
        this._xamlAdornerX = x;
        this._xamlAdornerY = y;
        this._xamlAdornerW = w;
        this._xamlAdornerH = h;
        this._xamlAdornerVisible = visible;
        if (this.XamlCodeWorkbench != null) {
            if (visible && startLine1 >= 1) {
                this._suppressXamlCaretEvents = true;
                this.XamlCodeWorkbench.SetCaretPosition(startLine1 - 1, 0);
                this.XamlCodeWorkbench.ActiveExecutionLine = startLine1;
                this._suppressXamlCaretEvents = false;
            } else {
                this.XamlCodeWorkbench.ActiveExecutionLine = -1;
            }
            this.UpdateXamlCodeFooterCaret();
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
        if (this._xamlSbDopeCanvas != null) {
            this._xamlSbDopeCanvas.InvalidateDraw();
        }
    }

    public void RenderXamlSelectionAdorner(DrawingContext dc) {
        if (dc == null) { return; }
        float cw = this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualWidth > 20.0f ? this.XamlAdornerCanvas.ActualWidth : 420.0f;
        float ch = this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualHeight > 20.0f ? this.XamlAdornerCanvas.ActualHeight : 360.0f;

        float zm = this._xamlArtboardZoom > 0.05f ? this._xamlArtboardZoom : 1.0f;
        bool hasXform = (Math.Absf(zm - 1.0f) >= 0.005f || Math.Absf(this._xamlPanX) >= 0.2f || Math.Absf(this._xamlPanY) >= 0.2f);
        if (hasXform) {
            dc.PushTransform(this._xamlPanX, this._xamlPanY, zm, zm, 0.0f);
        }

        // 0. Studio Dot/Sub-Grid Stage Backdrop (Makes dark semi-transparent HUDs visible!)
        if (this._xamlCheckerGridOn && !this._xaml3DBackdropOn) {
            uint minorGrid = this.ThemeRgba("Theme.BorderSubtle", 36u);
            uint majorGrid = this.ThemeRgba("Theme.BorderStrong", 65u);
            float stageW = Math.Maxf(cw, 960.0f);
            float stageH = Math.Maxf(ch, 640.0f);
            float subStep = this._xamlSnapGridOn ? 16.0f : 32.0f;
            for (float gx = 0.0f; gx <= stageW; gx += subStep) {
                bool isMaj = (EditorMath.RoundToInt(gx) % 128 == 0);
                dc.DrawLine(gx, 0.0f, gx, stageH, isMaj ? majorGrid : minorGrid, isMaj ? 1.0f : 0.6f);
            }
            for (float gy = 0.0f; gy <= stageH; gy += subStep) {
                bool isMajY = (EditorMath.RoundToInt(gy) % 128 == 0);
                dc.DrawLine(0.0f, gy, stageW, gy, isMajY ? majorGrid : minorGrid, isMajY ? 1.0f : 0.6f);
            }
        }

        // 1. Resolution / Safe-Area Reference Frame
        if (this._xamlResolutionLabel != null && this._xamlResolutionLabel != "Free Stage") {
            uint frameCol = this.ThemeRgba("Theme.Warning", 155u);
            if (this._xamlResolutionLabel == "TV Safe 90%") {
                float sx = cw * 0.05f;
                float sy = ch * 0.05f;
                dc.StrokeRect(sx, sy, cw * 0.90f, ch * 0.90f, frameCol, 1.0f);
                dc.DrawText("TV Safe 90%", sx + 6.0f, sy + 3.0f, 110.0f, 14.0f, "", 9.0f, frameCol, HorizontalAlignment.Left, VerticalAlignment.Center);
            } else {
                float refAspect = 16.0f / 9.0f;
                if (this._xamlResolutionLabel.IndexOf("800x480") >= 0) { refAspect = 800.0f / 480.0f; }
                float pad = 20.0f;
                float availW = Math.Maxf(80.0f, cw - pad * 2.0f);
                float availH = Math.Maxf(60.0f, ch - pad * 2.0f);
                float fw = availW;
                float fh = fw / refAspect;
                if (fh > availH) { fh = availH; fw = fh * refAspect; }
                dc.StrokeRect(pad, pad, fw, fh, frameCol, 1.1f);
                dc.DrawText(this._xamlResolutionLabel, pad + 6.0f, pad + 3.0f, 160.0f, 14.0f, "", 9.0f, frameCol, HorizontalAlignment.Left, VerticalAlignment.Center);
            }
        }

        // 2. Subtle Unselected Element Wireframes + Hover Element Highlight
        uint subtleWire = this.ThemeRgba("Theme.BorderStrong", 55u);
        uint hoverCol = ParseUtil.PackArgb(215u, 34u, 211u, 238u);
        for (int wi = 0; wi < this._xamlElIds.Length; wi += 1) {
            int eid = this._xamlElIds[wi];
            if (eid == this._xamlAdornerElemId) { continue; }
            float ex = this._xamlElXs[wi];
            float ey = this._xamlElYs[wi];
            float ew = this._xamlElWs[wi];
            float eh = this._xamlElHs[wi];
            if (ew <= 1.0f || eh <= 1.0f) { continue; }
            if (eid == this._xamlHoveredElemId && !this._xamlDragActive) {
                dc.FillRect(ex, ey, ew, eh, ParseUtil.PackArgb(20u, 34u, 211u, 238u), -1);
                dc.StrokeRect(ex, ey, ew, eh, hoverCol, 1.1f);
                string hTag = "<" + this._xamlElTags[wi] + ">";
                float hPillW = Math.Clampf((float)hTag.Length * 6.2f + 10.0f, 44.0f, 150.0f);
                float hPillY = ey >= 16.0f ? (ey - 15.0f) : (ey + 2.0f);
                dc.FillRoundedRect(ex, hPillY, hPillW, 14.0f, 3.0f, 3.0f, ParseUtil.PackArgb(210u, 15u, 23u, 42u), -1);
                dc.DrawText(hTag, ex + 4.0f, hPillY, hPillW - 6.0f, 14.0f, "", 9.0f, hoverCol, HorizontalAlignment.Left, VerticalAlignment.Center);
            } else {
                dc.StrokeRect(ex, ey, ew, eh, subtleWire, 0.75f);
            }
        }

        // 3. Blend Grid Row/Column Rail Adorners
        if (this._xamlShowGridRailsOn && this._xamlActiveGridId >= 0 && this._xamlTrackIsCol.Length > 0) {
            float gx = 0.0f;
            float gy = 0.0f;
            float gw = cw;
            float gh = ch;
            for (int bi = 0; bi < this._xamlElIds.Length; bi += 1) {
                if (this._xamlElIds[bi] == this._xamlActiveGridId) {
                    gx = this._xamlElXs[bi];
                    gy = this._xamlElYs[bi];
                    gw = this._xamlElWs[bi];
                    gh = this._xamlElHs[bi];
                    break;
                }
            }
            uint railBg = ParseUtil.PackArgb(215u, 15u, 28u, 46u);
            uint railCyan = ParseUtil.PackArgb(235u, 6u, 182u, 212u);
            uint cellLine = ParseUtil.PackArgb(95u, 56u, 189u, 248u);
            dc.FillRect(gx, 0.0f, gw, 17.0f, railBg, -1);
            dc.FillRect(0.0f, gy, 17.0f, gh, railBg, -1);

            for (int ti = 0; ti < this._xamlTrackIsCol.Length; ti += 1) {
                float st = this._xamlTrackStarts[ti];
                float ln = this._xamlTrackLengths[ti];
                string sp = this._xamlTrackSpecs[ti];
                if (this._xamlTrackIsCol[ti]) {
                    float xLine = gx + st;
                    if (this._xamlTrackIndices[ti] > 0) {
                        dc.DrawLine(xLine, 0.0f, xLine, gy + gh, cellLine, 1.0f);
                    }
                    float pillX = gx + st + ln * 0.5f - 18.0f;
                    dc.FillRoundedRect(pillX, 2.0f, 36.0f, 13.0f, 3.0f, 3.0f, ParseUtil.PackArgb(210u, 30u, 38u, 54u), -1);
                    dc.StrokeRoundedRect(pillX, 2.0f, 36.0f, 13.0f, 3.0f, 3.0f, railCyan, 1.0f);
                    dc.DrawText(sp, pillX, 2.0f, 36.0f, 13.0f, "", 9.0f, railCyan, HorizontalAlignment.Center, VerticalAlignment.Center);
                } else {
                    float yLine = gy + st;
                    if (this._xamlTrackIndices[ti] > 0) {
                        dc.DrawLine(0.0f, yLine, gx + gw, yLine, cellLine, 1.0f);
                    }
                    dc.DrawText(sp, 1.0f, gy + st + ln * 0.5f - 7.0f, 16.0f, 14.0f, "", 8.0f, railCyan, HorizontalAlignment.Center, VerticalAlignment.Center);
                }
            }
            float artMouseX = this.XamlScreenToArtboardX(this._xamlHoverMouseX);
            float artMouseY = this.XamlScreenToArtboardY(this._xamlHoverMouseY);
            if (artMouseY >= 0.0f && artMouseY <= 18.0f && artMouseX >= gx && artMouseX <= gx + gw) {
                dc.DrawLine(artMouseX, 0.0f, artMouseX, gy + gh, this.ThemeRgba("Theme.Warning", 210u), 1.2f);
            }
        }

        // 4. Smart Guides: Magenta Edge/Center, Cyan Baseline & Magenta Equal-Spacing Pills
        uint magentaRgba = ParseUtil.PackArgb(240u, 236u, 72u, 153u);
        uint cyanBaseRgba = ParseUtil.PackArgb(240u, 34u, 211u, 238u);
        for (int gi = 0; gi < this._xamlGuidePos.Length; gi += 1) {
            string gk = this._xamlGuideKinds[gi];
            string gl = this._xamlGuideLabels[gi];
            uint gCol = (gk == "BaselineY") ? cyanBaseRgba : magentaRgba;
            if (this._xamlGuideVertical[gi]) {
                dc.DrawLine(this._xamlGuidePos[gi], this._xamlGuideStart[gi], this._xamlGuidePos[gi], this._xamlGuideEnd[gi], gCol, 1.2f);
            } else {
                dc.DrawLine(this._xamlGuideStart[gi], this._xamlGuidePos[gi], this._xamlGuideEnd[gi], this._xamlGuidePos[gi], gCol, 1.2f);
                if (gl.Length > 0) {
                    float midX = (this._xamlGuideStart[gi] + this._xamlGuideEnd[gi]) * 0.5f;
                    float py = this._xamlGuidePos[gi] - 15.0f;
                    dc.FillRoundedRect(midX - 18.0f, py, 36.0f, 13.0f, 3.0f, 3.0f, gCol, -1);
                    dc.DrawText(gl, midX - 18.0f, py, 36.0f, 13.0f, "", 8.5f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), HorizontalAlignment.Center, VerticalAlignment.Center);
                }
            }
        }
        if (this._xamlLiveHasGuideX) {
            dc.DrawLine(this._xamlLiveGuideX, 0.0f, this._xamlLiveGuideX, ch, magentaRgba, 1.2f);
        }
        if (this._xamlLiveHasGuideY) {
            dc.DrawLine(0.0f, this._xamlLiveGuideY, cw, this._xamlLiveGuideY, magentaRgba, 1.2f);
        }

        // 5. Rubberband Draw-to-Insert Preview Box
        if (this._xamlRubberbandActive) {
            float rx = Math.Minf(this._xamlDragStartLX, this._xamlDragStartLX + this._xamlDragCurDx);
            float ry = Math.Minf(this._xamlDragStartLY, this._xamlDragStartLY + this._xamlDragCurDy);
            float rw = Math.Maxf(4.0f, Math.Absf(this._xamlDragCurDx));
            float rh = Math.Maxf(4.0f, Math.Absf(this._xamlDragCurDy));
            uint rbCol = ParseUtil.PackArgb(230u, 6u, 182u, 212u);
            dc.FillRect(rx, ry, rw, rh, ParseUtil.PackArgb(45u, 6u, 182u, 212u), -1);
            dc.StrokeRect(rx, ry, rw, rh, rbCol, 1.5f);
            string rbLbl = "+" + this._xamlDrawControlKind + " (" + EditorMath.IntToStr(EditorMath.RoundToInt(rw)) + "×" + EditorMath.IntToStr(EditorMath.RoundToInt(rh)) + ")";
            dc.DrawText(rbLbl, rx + 4.0f, ry + 2.0f, 190.0f, 14.0f, "", 10.0f, rbCol, HorizontalAlignment.Left, VerticalAlignment.Center);
        }

        // 6. Multi-Selection & Key-Object White Frame
        if (this._xamlMultiSelIds != null && this._xamlMultiSelIds.Length > 1) {
            for (int ms = 0; ms < this._xamlMultiSelIds.Length; ms += 1) {
                int mid = this._xamlMultiSelIds[ms];
                for (int bi = 0; bi < this._xamlElIds.Length; bi += 1) {
                    if (this._xamlElIds[bi] == mid) {
                        bool isKey = (mid == this._xamlKeyObjectId);
                        uint mCol = isKey ? ParseUtil.PackArgb(255u, 255u, 255u, 255u) : this.ThemeRgba("Theme.AccentHover", 220u);
                        dc.StrokeRect(this._xamlElXs[bi], this._xamlElYs[bi], this._xamlElWs[bi], this._xamlElHs[bi], mCol, isKey ? 2.4f : 1.3f);
                        if (isKey) {
                            dc.DrawText("[Key]", this._xamlElXs[bi], Math.Maxf(0.0f, this._xamlElYs[bi] - 14.0f), 48.0f, 13.0f, "", 9.0f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), HorizontalAlignment.Left, VerticalAlignment.Center);
                        }
                        break;
                    }
                }
            }
        }

        if (this._xamlAdornerVisible) {
            this.XamlAdornerDrawCount += 1;
            uint skyRgba = this.ThemeRgba("Theme.AccentHover", 255u);
            uint fillRgba = this.ThemeRgba("Theme.AccentHover", 22u);
            uint whiteRgba = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
            uint badgeBg = ParseUtil.PackArgb(230u, 15u, 23u, 42u);
            float x = this._xamlAdornerX;
            float y = this._xamlAdornerY;
            float w = this._xamlAdornerW > 2.0f ? this._xamlAdornerW : 64.0f;
            float h = this._xamlAdornerH > 2.0f ? this._xamlAdornerH : 28.0f;

            // 7. 4-Edge Margin Anchor Lines + Numeric Distance Pills to Parent / Cell
            if (this._xamlHasMarginAnchors) {
                uint lockCol = ParseUtil.PackArgb(205u, 56u, 189u, 248u);
                float midY = y + h * 0.5f;
                float midX = x + w * 0.5f;
                if (this._xamlAnchorLeft && x > this._xamlAnchorRefX + 4.0f) {
                    dc.DrawLine(this._xamlAnchorRefX, midY, x, midY, lockCol, 1.0f);
                    int dL = EditorMath.RoundToInt(x - this._xamlAnchorRefX);
                    if (dL >= 8) {
                        float mxL = (this._xamlAnchorRefX + x) * 0.5f - 14.0f;
                        dc.FillRoundedRect(mxL, midY - 7.0f, 28.0f, 13.0f, 3.0f, 3.0f, badgeBg, -1);
                        dc.DrawText(EditorMath.IntToStr(dL), mxL, midY - 7.0f, 28.0f, 13.0f, "", 8.5f, lockCol, HorizontalAlignment.Center, VerticalAlignment.Center);
                    }
                }
                if (this._xamlAnchorRight && (this._xamlAnchorRefX + this._xamlAnchorRefW) > (x + w + 4.0f)) {
                    float refR = this._xamlAnchorRefX + this._xamlAnchorRefW;
                    dc.DrawLine(x + w, midY, refR, midY, lockCol, 1.0f);
                    int dR = EditorMath.RoundToInt(refR - (x + w));
                    if (dR >= 8) {
                        float mxR = (x + w + refR) * 0.5f - 14.0f;
                        dc.FillRoundedRect(mxR, midY - 7.0f, 28.0f, 13.0f, 3.0f, 3.0f, badgeBg, -1);
                        dc.DrawText(EditorMath.IntToStr(dR), mxR, midY - 7.0f, 28.0f, 13.0f, "", 8.5f, lockCol, HorizontalAlignment.Center, VerticalAlignment.Center);
                    }
                }
                if (this._xamlAnchorTop && y > this._xamlAnchorRefY + 4.0f) {
                    dc.DrawLine(midX, this._xamlAnchorRefY, midX, y, lockCol, 1.0f);
                    int dT = EditorMath.RoundToInt(y - this._xamlAnchorRefY);
                    if (dT >= 8) {
                        float myT = (this._xamlAnchorRefY + y) * 0.5f - 6.5f;
                        dc.FillRoundedRect(midX - 15.0f, myT, 30.0f, 13.0f, 3.0f, 3.0f, badgeBg, -1);
                        dc.DrawText(EditorMath.IntToStr(dT), midX - 15.0f, myT, 30.0f, 13.0f, "", 8.5f, lockCol, HorizontalAlignment.Center, VerticalAlignment.Center);
                    }
                }
                if (this._xamlAnchorBottom && (this._xamlAnchorRefY + this._xamlAnchorRefH) > (y + h + 4.0f)) {
                    float refB = this._xamlAnchorRefY + this._xamlAnchorRefH;
                    dc.DrawLine(midX, y + h, midX, refB, lockCol, 1.0f);
                    int dB = EditorMath.RoundToInt(refB - (y + h));
                    if (dB >= 8) {
                        float myB = (y + h + refB) * 0.5f - 6.5f;
                        dc.FillRoundedRect(midX - 15.0f, myB, 30.0f, 13.0f, 3.0f, 3.0f, badgeBg, -1);
                        dc.DrawText(EditorMath.IntToStr(dB), midX - 15.0f, myB, 30.0f, 13.0f, "", 8.5f, lockCol, HorizontalAlignment.Center, VerticalAlignment.Center);
                    }
                }
            }

            dc.FillRect(x, y, w, h, fillRgba, -1);
            dc.StrokeRect(x, y, w, h, skyRgba, 1.5f);

            // Crisp White-Core Blue-Bordered 8 Resize Handles (Zero-alloc per frame)
            float hs = 6.5f;
            float hh = 3.25f;
            float mx = x + w * 0.5f;
            float my = y + h * 0.5f;
            dc.FillRect(x - hh, y - hh, hs, hs, whiteRgba, -1); dc.StrokeRect(x - hh, y - hh, hs, hs, skyRgba, 1.3f);
            dc.FillRect(mx - hh, y - hh, hs, hs, whiteRgba, -1); dc.StrokeRect(mx - hh, y - hh, hs, hs, skyRgba, 1.3f);
            dc.FillRect(x + w - hh, y - hh, hs, hs, whiteRgba, -1); dc.StrokeRect(x + w - hh, y - hh, hs, hs, skyRgba, 1.3f);
            dc.FillRect(x - hh, my - hh, hs, hs, whiteRgba, -1); dc.StrokeRect(x - hh, my - hh, hs, hs, skyRgba, 1.3f);
            dc.FillRect(x + w - hh, my - hh, hs, hs, whiteRgba, -1); dc.StrokeRect(x + w - hh, my - hh, hs, hs, skyRgba, 1.3f);
            dc.FillRect(x - hh, y + h - hh, hs, hs, whiteRgba, -1); dc.StrokeRect(x - hh, y + h - hh, hs, hs, skyRgba, 1.3f);
            dc.FillRect(mx - hh, y + h - hh, hs, hs, whiteRgba, -1); dc.StrokeRect(mx - hh, y + h - hh, hs, hs, skyRgba, 1.3f);
            dc.FillRect(x + w - hh, y + h - hh, hs, hs, whiteRgba, -1); dc.StrokeRect(x + w - hh, y + h - hh, hs, hs, skyRgba, 1.3f);

            // Selected Element Header Pill (<Tag>  W×H)
            if (this._xamlAdornerTag.Length > 0) {
                string dimStr = EditorMath.IntToStr(EditorMath.RoundToInt(w)) + "×" + EditorMath.IntToStr(EditorMath.RoundToInt(h));
                string hdrTxt = "<" + this._xamlAdornerTag + ">  " + dimStr;
                float pillW = Math.Clampf((float)hdrTxt.Length * 6.0f + 12.0f, 76.0f, 220.0f);
                float labelY = y >= 20.0f ? (y - 19.0f) : (y + h + 4.0f);
                dc.FillRoundedRect(x, labelY, pillW, 16.0f, 3.5f, 3.5f, skyRgba, -1);
                dc.DrawText(hdrTxt, x + 5.0f, labelY, pillW - 8.0f, 16.0f, "", 9.5f, whiteRgba, HorizontalAlignment.Left, VerticalAlignment.Center);
            }

            // Live Drag / Resize Floating Readout Badge
            if (this._xamlDragActive) {
                string hudTxt = "X:" + EditorMath.IntToStr(EditorMath.RoundToInt(x)) +
                                " Y:" + EditorMath.IntToStr(EditorMath.RoundToInt(y)) +
                                "  ·  " + EditorMath.IntToStr(EditorMath.RoundToInt(w)) +
                                "×" + EditorMath.IntToStr(EditorMath.RoundToInt(h));
                float hudW = 148.0f;
                float hudY = Math.Minf(ch - 22.0f, y + h + 6.0f);
                dc.FillRoundedRect(x, hudY, hudW, 17.0f, 4.0f, 4.0f, badgeBg, -1);
                dc.StrokeRoundedRect(x, hudY, hudW, 17.0f, 4.0f, 4.0f, skyRgba, 1.0f);
                dc.DrawText(hudTxt, x + 6.0f, hudY, hudW - 10.0f, 17.0f, "", 9.0f, cyanBaseRgba, HorizontalAlignment.Left, VerticalAlignment.Center);
            }
        }

        if (hasXform) {
            dc.PopTransform();
        }

        // 8. Screen-Space Top & Left Pixel Rulers + Live Cursor Crosshair Ticks
        if (this._xamlRulersOn) {
            uint rulerBg = this.ThemeRgba("Theme.BgHeader", 225u);
            uint rulerBorder = this.ThemeRgba("Theme.Border", 200u);
            uint tickCol = this.ThemeRgba("Theme.TextMuted", 160u);
            uint curTickCol = ParseUtil.PackArgb(235u, 34u, 211u, 238u);
            float rThick = 14.0f;
            dc.FillRect(0.0f, 0.0f, cw, rThick, rulerBg, -1);
            dc.FillRect(0.0f, rThick, rThick, ch - rThick, rulerBg, -1);
            dc.DrawLine(0.0f, rThick, cw, rThick, rulerBorder, 1.0f);
            dc.DrawLine(rThick, 0.0f, rThick, ch, rulerBorder, 1.0f);

            float worldStep = zm < 0.65f ? 200.0f : 100.0f;
            for (float wx = 0.0f; wx <= 2400.0f; wx += worldStep) {
                float sx = this._xamlPanX + wx * zm;
                if (sx >= rThick && sx <= cw - 4.0f) {
                    dc.DrawLine(sx, rThick - 5.0f, sx, rThick, tickCol, 1.0f);
                    dc.DrawText(EditorMath.IntToStr(EditorMath.RoundToInt(wx)), sx + 2.0f, 0.0f, 38.0f, 12.0f, "", 8.0f, tickCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                }
                float midSx = this._xamlPanX + (wx + worldStep * 0.5f) * zm;
                if (midSx >= rThick && midSx <= cw - 2.0f) {
                    dc.DrawLine(midSx, rThick - 3.0f, midSx, rThick, tickCol, 0.8f);
                }
            }
            for (float wy = 0.0f; wy <= 1600.0f; wy += worldStep) {
                float sy = this._xamlPanY + wy * zm;
                if (sy >= rThick && sy <= ch - 4.0f) {
                    dc.DrawLine(rThick - 5.0f, sy, rThick, sy, tickCol, 1.0f);
                }
                float midSy = this._xamlPanY + (wy + worldStep * 0.5f) * zm;
                if (midSy >= rThick && midSy <= ch - 2.0f) {
                    dc.DrawLine(rThick - 3.0f, midSy, rThick, midSy, tickCol, 0.8f);
                }
            }
            if (this._xamlHoverMouseX >= rThick && this._xamlHoverMouseX <= cw) {
                dc.DrawLine(this._xamlHoverMouseX, 0.0f, this._xamlHoverMouseX, rThick, curTickCol, 1.4f);
            }
            if (this._xamlHoverMouseY >= rThick && this._xamlHoverMouseY <= ch) {
                dc.DrawLine(0.0f, this._xamlHoverMouseY, rThick, this._xamlHoverMouseY, curTickCol, 1.4f);
            }
        }

        // 9. Screen-Space VSM Red Recording Frame Indicator
        if (this._xamlVsmRecording) {
            uint recRed = this.ThemeRgba("Theme.Danger", 240u);
            dc.StrokeRect(1.5f, 1.5f, cw - 3.0f, ch - 3.0f, recRed, 2.5f);
            dc.FillRoundedRect(cw - 148.0f, 18.0f, 140.0f, 18.0f, 4.0f, 4.0f, recRed, -1);
            dc.DrawText("● REC: " + this._xamlActiveVsmState, cw - 142.0f, 19.0f, 132.0f, 16.0f, "", 9.5f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), HorizontalAlignment.Left, VerticalAlignment.Center);
        }
    }

    public bool IsXamlAdornerVisible() {
        return this._xamlAdornerVisible;
    }

    public int GetXamlAdornerDrawCount() {
        return this.XamlAdornerDrawCount;
    }

    public int GetXamlCaretLine1Based() {
        return this.XamlCodeWorkbench != null ? this.XamlCodeWorkbench.CaretLine + 1 : 0;
    }

    public void HostClearDiagnostics() {
        this._cachedDiags = new CodeDiagnosticItem[0];
        if (this.CodeWorkbench != null) {
            this.CodeWorkbench.SetDiagnostics(this._cachedDiags);
        }
    }

    public void HostAddDiagnostic(int line1Based, int col1Based, int severity, string message) {
        var diag = new CodeDiagnosticItem(line1Based, col1Based, 4, severity, message == null ? "" : message);
        this._cachedDiags.Push(diag);
        if (this.CodeWorkbench != null) {
            this.CodeWorkbench.SetDiagnostics(this._cachedDiags);
        }
    }
}
