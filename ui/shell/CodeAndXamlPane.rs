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
    public float[] _xamlElQuadX;
    public float[] _xamlElQuadY;
    public int[] _xamlElDepths;
    public int[] _xamlElZOrders;
    public bool[] _xamlElHitTestable;
    public bool[] _xamlElCanFreeMove;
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
    public int _xamlSplitMode = 0; // 0=UI Only, 1=Vertical (L/R), 2=Horizontal (T/B), 3=XAML Only
    public bool _xamlSplitSwapped = false;
    public float _xamlSplitRatio = 0.52f;
    public string _xamlActiveTool = "select"; // select, direct, transform, shape, pen_draw, gradient, panel, button, text, media, eyedropper, styledropper, pan, zoom
    public string _xamlDrawControlKind = "Rectangle";
    public int _xamlStyleDropperSourceId = -1;
    public bool _xaml3DBackdropOn = false;
    public bool _xamlCheckerGridOn = true;
    public bool _xamlRulersOn = true;
    public bool _xamlSnapGridOn = false;
    public bool _xamlSnapGuidesOn = true;
    public bool _xamlShowGridRailsOn = true;
    public bool _xamlAlwaysShowOutlines = false;
    public bool _xamlShowSpacingAdorners = true;
    public bool _xamlPreviewOrientationSwapped = false;
    public bool _xamlZoomPickActive = false;
    public bool _xamlZoomPickOut = false;
    public float _xamlZoomPickStartX = 0.0f;
    public float _xamlZoomPickStartY = 0.0f;
    public float _xamlZoomPickX = 0.0f;
    public float _xamlZoomPickY = 0.0f;
    public bool _xamlSampleDataOn = true;
    public bool _xamlInlinePreviewOn = false;
    public string[] _xamlDiscoveredUserControls;
    public string _xamlThemePresetsPipe = "Default|BuiltIn:Light|BuiltIn:CyberNeon|BuiltIn:HighContrast";
    public string _xamlActiveThemeDict = "Default";
    public Button _btnXamlThemePreset = null;
    public ContextMenu _xamlThemeMenu = null;
    public string _xamlLastBreadcrumbIds = "";
    public string _xamlLastBreadcrumbLabels = "";
    public bool _xamlArtboardResizeActive = false;
    public int _xamlArtboardResizeEdge = 0; // 1=Right, 2=Bottom, 3=Corner
    public float _xamlArtboardResizeStartX = 0.0f;
    public float _xamlArtboardResizeStartY = 0.0f;
    public float _xamlArtboardResizeOrigW = 800.0f;
    public float _xamlArtboardResizeOrigH = 450.0f;
    public float _xamlXfTx = 0.0f;
    public float _xamlXfTy = 0.0f;
    public float _xamlXfSx = 1.0f;
    public float _xamlXfSy = 1.0f;
    public float _xamlXfKx = 0.0f;
    public float _xamlXfKy = 0.0f;
    public bool _xamlXfDragActive = false;
    public int _xamlXfDragHandle = -1;
    public float _xamlXfOrigTx = 0.0f;
    public float _xamlXfOrigTy = 0.0f;
    public float _xamlXfOrigSx = 1.0f;
    public float _xamlXfOrigSy = 1.0f;
    public ViewportSurface XamlInlinePreviewSurface;
    public Border _xamlPreviewOverlayWrap;
    public Button _btnXamlPreviewToggle;
    public Border _xamlPreviewToggleTrack;
    public Border _xamlPreviewToggleKnob;
    public TextBlock _xamlPreviewToggleLbl;
    public Button _btnXamlPreviewReload;
    public Button _btnXamlViewMenu;
    public Button _btnXamlAlignMenu;
    public Button _btnXamlSplitMenu;
    public ContextMenu _xamlViewOptionsMenu;
    public ContextMenu _xamlAlignOptionsMenu;
    public ContextMenu _xamlSplitLayoutMenu;
    public float _xamlArtboardZoom = 1.0f;
    public TextBlock _xamlZoomLabelText = null;
    public Button _btnXamlVsmTimeline = null;
    public ContextMenu _xamlArtboardContextMenu = null;
    public bool _xamlMmbPanActive = false;
    public bool _xamlRmbCandidate = false;
    public bool _xamlRmbDidPan = false;
    public float _xamlRmbStartX = 0.0f;
    public float _xamlRmbStartY = 0.0f;
    public float _xamlPanX = 44.0f;
    public float _xamlPanY = 44.0f;
    public bool _xamlPanDragActive = false;
    public float _xamlPanStartMouseX = 0.0f;
    public float _xamlPanStartMouseY = 0.0f;
    public float _xamlPanOrigX = 0.0f;
    public float _xamlPanOrigY = 0.0f;
    public string _xamlResolutionLabel = "Free Stage";
    public float _xamlDesignW = 800.0f;
    public float _xamlDesignH = 450.0f;
    public bool _xamlHasExplicitDesignSize = true;
    public bool _xamlIsResourceDict = false;
    public bool _xamlDidInitialFit = false;
    public bool _xamlPendingRealFit = false;
    public bool _xamlFitOnResize = false;
    private float _xamlLastFitW = 0.0f;
    private float _xamlLastFitH = 0.0f;
    public bool _xamlSpaceHeld = false;
    public bool _xamlDragMoved = false;
    public bool _xamlClickSentOnDown = false;
    public float _xamlDragStartScreenX = 0.0f;
    public float _xamlDragStartScreenY = 0.0f;
    public string _xamlActiveDocTitle = "HudWorkbench";
    public string _lastMountedPreviewXaml = "";
    public bool _suppressXamlLiveEdit = false;

    // Multi-File XAML Document Tab Strip
    public StackPanel XamlTabStrip;
    public Border _xamlTabStripBar;
    public Button _btnNewXamlTab;
    public string[] _xamlTabPaths;
    public string[] _xamlTabTitles;
    public bool[] _xamlTabActive;
    public bool[] _xamlTabDirty;

    // Template Scope Isolation Banner & ResourceDictionary Visual Gallery
    public Border _xamlIsolationBanner;
    public TextBlock _xamlIsolationLabel;
    public Button _btnXamlExitScope;
    public bool _xamlIsolationActive = false;
    public int _xamlIsolationRootElemId = -1;
    public string _xamlIsolationTitle = "";
    public Border _xamlGalleryOverlay;
    public TextBlock _xamlGalleryCountBadge;
    public WrapPanel _xamlGalleryWrap;
    public string[] _xamlGalleryKeys;
    public string[] _xamlGalleryKinds;
    public string[] _xamlGalleryPreviews;
    public int[] _xamlGalleryElemIds;

    // L-Toolbar & Split UI references
    public Border _xamlTopContextBar;
    public Border _xamlContextSubBar;
    public Border _xamlFloatingContextBar;
    public Border _xamlFloatingRecBanner;
    public TextBlock _xamlFloatingRecText;
    public Border _xamlBottomBreadcrumbBar;
    public TextBlock _xamlBottomSnapStatus;
    public Button _btnXamlPreviewEnvMenu;
    public ContextMenu _xamlPreviewEnvMenu;
    public StackPanel _xamlContextToolSlot;
    public StackPanel _xamlContextEnvSlot;
    public Border _xamlLeftToolStrip;
    public ScrollViewer _xamlLeftToolScroll;
    public UIElement _xamlInsertDefaultAnchor;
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
    public Button _btnXamlFit;
    public Button _btnXamlResPreset;
    public Button _btnXamlSwapOrientation;
    public Button _btnXamlSnapGuides;
    public Button _btnXamlGridSnap;
    public Button _btnXamlGridRails;
    public Button _btnXamlAddButton;
    public Button[] _xamlToolButtons;
    public string[] _xamlToolIds;
    public string[] _xamlToolIcons;
    public string[] _xamlToolKinds;
    public bool[] _xamlToolHasFlyout;
    public Popup _xamlToolFlyoutPopup;
    public StackPanel _xamlToolFlyoutRow;
    public string _xamlOpenFlyoutToolId = "";
    internal string _xamlToolBeforeFlyout = "select";
    internal bool _xamlFlyoutSubToolChosen = false;
    internal bool _xamlClosingFlyoutExplicitly = false;
    internal bool _xamlPopupDismissedOnPointerDown = false;
    internal bool _xamlSuppressArtboardClickInsert = false;
    internal bool _xamlRubberbandDismissGuard = false;

    // Quick Insert Component Popup (Ctrl+Space)
    public Popup XamlInsertComponentPopup;
    public Button _btnCodeDiagBadge;
    public TextBox _xamlInsertSearchBox;
    public StackPanel _xamlInsertListPanel;
    public string _xamlInsertCategory = "Built-in";
    public Button _btnInsTabBuiltIn;
    public Button _btnInsTabUser;
    public Button _btnInsTabTemplates;

    // Direct Manipulation, Grid Splitter, Flow Slot, Marquee Selection, 2D Rotate/Pivot & Inline Text Edit State
    public bool _xamlDragActive = false;
    public int _xamlCanvasCloneSource = -1;
    public bool _xamlGridAltDrag = false;
    public bool _xamlRubberbandActive = false;
    public bool _xamlMarqueeSelectActive = false;
    public bool _xamlMarqueeMoved = false;
    public bool _xamlMarqueeAdditive = false;
    public float _xamlMarqueeStartLX = 0.0f;
    public float _xamlMarqueeStartLY = 0.0f;
    public float _xamlMarqueeCurLX = 0.0f;
    public float _xamlMarqueeCurLY = 0.0f;
    public bool _xamlFlowDragActive = false;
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
    public bool _xamlGridSplitDragging = false;
    public bool _xamlGridSplitIsCol = true;
    public int _xamlGridSplitTrackIdx = 0;
    public int _xamlGridSplitArrIdx = 0;
    public float _xamlGridSplitStartPos = 0.0f;
    public float _xamlGridSplitOrigLen = 0.0f;
    public float _xamlGridSplitPreviewLen = 0.0f;
    public ContextMenu _xamlGridTrackMenu;
    public bool _xamlFlowSlotVisible = false;
    public bool _xamlFlowSlotVerticalBar = false;
    public float _xamlFlowSlotPos = 0.0f;
    public float _xamlFlowSlotStart = 0.0f;
    public float _xamlFlowSlotEnd = 0.0f;
    public float _xamlAdornerAngleDeg = 0.0f;
    public float _xamlAdornerPivotX = 0.5f;
    public float _xamlAdornerPivotY = 0.5f;
    public bool _xamlAdornerLocked = false;
    public bool _xamlAdornerCanFreeMove = false;
    public string _xamlAdornerParentTag = "";
    public bool _xamlLayoutLockedCueActive = false;
    public string _xamlLayoutLockedCueText = "";
    public int[] _xamlLockedElemIds;
    public bool _xamlRotateDragActive = false;
    public bool _xamlPivotDragActive = false;
    public float _xamlRotateStartAngleDeg = 0.0f;
    public float _xamlRotateOrigDeg = 0.0f;
    public int _xamlHoverRotateZone = 0; // 0=none, 1=top knob, 2..5=outer corners TL/TR/BL/BR
    public Canvas _xamlInlineOverlayCanvas;
    public TextBox _xamlInlineEditBox;
    public bool _xamlInlineEditActive = false;
    public int _xamlInlineEditElemId = -1;
    public string _xamlInlineEditPropName = "Text";
    public bool _xamlInlineEditCommitted = false;

    // Blend Red Recording Frame Chrome State (synchronized via SyncXamlArtboardRecordingFrame)
    public bool _xamlArtboardRecActive = false;
    public string _xamlArtboardRecStateLabel = "";
    public string _xamlArtboardRecTimeLabel = "";

    // XAML Code Workbench LSP & Diagnostics State
    public string[] _stagingXamlCompletions;
    public int LastXamlCompletionCount = 0;
    public CodeDiagnosticItem[] _cachedXamlDiags;
    public int _lastXamlHoverLine = -1;
    public int _lastXamlHoverCol = -1;
    public string _xamlCodeHoverInfo = "";
    private Grid _codePaneHostGrid;
    private ScrollViewer _codeTabBarScroll;
    private Border _splitRsHeaderBar;
    private TextBlock _splitRsHeaderTitle;
    private Border _splitRsPromptBanner;
    private TextBlock _splitRsPromptText;
    private StackPanel _splitRsPromptButtons;
    internal Button _btnXamlDesignDataPreset;
    internal ContextMenu _designDataPresetMenu;
    internal Button _btnXamlSplitScript;
    internal string _activeDesignDataPresetUi = "Default";
    private string _xamlPreviewPresetIds = "Default|Empty|Legendary|LocalizationLong";
    internal bool _designDataEnabledUi = true;
    private Grid _xamlHostGrid;
    private Button _btnXamlPillDesign;
    internal Button _btnXamlPillSplit;
    private Button _btnXamlPillCode;
    private Button _btnXamlBackdropPill;

    public Grid BuildCodeEditorPane() {
        var self = this;
        var codeHost = new Grid();
        this._codePaneHostGrid = codeHost;
        codeHost.SetRowDefinitions("30,34,*,24");

        var tabBar = new ScrollViewer();
        this._codeTabBarScroll = tabBar;
        tabBar.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
        tabBar.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        ScrollViewer capCodeTabScroll = tabBar;
        tabBar.MouseWheel += (object s, MouseWheelEventArgs e) => {
            if (e == null || e.Handled || capCodeTabScroll == null) { return; }
            float raw = Math.Absf(e.DeltaX) > Math.Absf(e.DeltaY) ? e.DeltaX : e.DeltaY;
            float step = Math.Absf(raw) >= 20.0f ? (raw / 120.0f) : raw;
            if (Math.Absf(step) > 0.0001f && capCodeTabScroll.ScrollableWidth > 0.5f) {
                capCodeTabScroll.ScrollToHorizontalOffset(capCodeTabScroll.HorizontalOffset - step * 48.0f);
                e.Handled = true;
            }
        };
        UIElement.SetGridRow(tabBar, 0);
        this.CodeTabStrip = new StackPanel();
        this.CodeTabStrip.Orientation = Orientation.Horizontal;
        this.CodeTabStrip.Spacing = 3.0f;
        this.CodeTabStrip.Margin = new Thickness(4.0f, 3.0f, 4.0f, 2.0f);
        tabBar.Content = this.CodeTabStrip;

        this._splitRsHeaderBar = new Border();
        this._splitRsHeaderBar.Padding = new Thickness(8.0f, 2.0f, 6.0f, 2.0f);
        this._splitRsHeaderBar.BorderThickness = new Thickness(1.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(this._splitRsHeaderBar, "Theme.BgHeader");
        this.BindThemeBorder(this._splitRsHeaderBar, "Theme.Border");
        this._splitRsHeaderBar.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this._splitRsHeaderBar, 0);
        var splitHdrGrid = new Grid();
        splitHdrGrid.SetColumnDefinitions("*,Auto");
        this._splitRsHeaderTitle = new TextBlock("Split .rs");
        this._splitRsHeaderTitle.FontSize = 12.0f;
        this._splitRsHeaderTitle.FontWeight = "Bold";
        this._splitRsHeaderTitle.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._splitRsHeaderTitle, "Theme.AccentHover");
        UIElement.SetGridColumn(this._splitRsHeaderTitle, 0);
        var btnCloseSplitRs = this.MakeIconCloseButton("Close Companion .rs Split");
        UIElement.SetGridColumn(btnCloseSplitRs, 1);
        btnCloseSplitRs.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("toggle_split_rs", "");
        };
        splitHdrGrid.AddChild(this._splitRsHeaderTitle);
        splitHdrGrid.AddChild(btnCloseSplitRs);
        this._splitRsHeaderBar.Child = splitHdrGrid;

        var codeHeader = this.MakeStandardToolBar();
        codeHeader.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        UIElement.SetGridRow(codeHeader, 1);

        this._btnCodeComplete = this.MakeCompactIconButton("complete", "Trigger RealScript IntelliSense (Ctrl+Space)", "Theme.BgInput", "Theme.AccentHover", "");
        this._btnCodeComplete.Click += (object s, RoutedEventArgs e) => { self.RequestCodeComplete(); };
        this._btnCodeFormat = this.MakeCompactIconButton("format", "Format Current Script via RealScript Language Server", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnCodeFormat.Click += (object s, RoutedEventArgs e) => { self.RequestCodeFormat(); };
        this._btnCodeSave = this.MakeTinyButton("Save", "Save Script & Trigger Live Hot-Reload (Ctrl+S)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnCodeSave, "save", "BtnSave", "Save", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnCodeSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveScript(); };
        var btnTearOff = this.MakeCompactIconButton("tearoff", "Detach / Redock Script Editor in Secondary OS Window", "Theme.BgInput", "Theme.TextSecondary", "toggle_tearoff_code");

        codeHeader.AddItem(this._btnCodeSave);
        codeHeader.AddItem(this.MakeToolbarSeparator());
        codeHeader.AddItem(this._btnCodeComplete);
        codeHeader.AddItem(this._btnCodeFormat);
        codeHeader.AddItem(btnTearOff);

        this.CodeWorkbench = new CodeEditorView();
        this.CodeWorkbench.Language = "rs";
        this.CodeWorkbench.FontSize = 13.0f;
        this.CodeWorkbench.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this.CodeWorkbench.EmitEmptyTextChangedPayload = true;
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

        var codeBodyHost = new Grid();
        UIElement.SetGridRow(codeBodyHost, 2);
        codeBodyHost.AddChild(this.CodeWorkbench);

        this._splitRsPromptBanner = new Border();
        this._splitRsPromptBanner.Padding = new Thickness(14.0f);
        this._splitRsPromptBanner.Margin = new Thickness(12.0f);
        this._splitRsPromptBanner.CornerRadius = new CornerRadius(6.0f);
        this._splitRsPromptBanner.BorderThickness = new Thickness(1.0f);
        this._splitRsPromptBanner.VerticalAlignment = VerticalAlignment.Top;
        this.BindThemeBackground(this._splitRsPromptBanner, "Theme.BgSurface");
        this.BindThemeBorder(this._splitRsPromptBanner, "Theme.BorderStrong");
        this._splitRsPromptBanner.Visibility = Visibility.Collapsed;
        var promptStack = new StackPanel();
        promptStack.Orientation = Orientation.Vertical;
        promptStack.Spacing = 8.0f;
        this._splitRsPromptText = new TextBlock(this.LocText("NoCompanionScriptPrompt", "No companion .rs script found for this document."));
        this._splitRsPromptText.FontSize = 12.0f;
        this._splitRsPromptText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._splitRsPromptText, "Theme.TextPrimary");
        this._splitRsPromptButtons = new StackPanel();
        this._splitRsPromptButtons.Orientation = Orientation.Vertical;
        this._splitRsPromptButtons.Spacing = 4.0f;
        promptStack.AddChild(this._splitRsPromptText);
        promptStack.AddChild(this._splitRsPromptButtons);
        this._splitRsPromptBanner.Child = promptStack;
        codeBodyHost.AddChild(this._splitRsPromptBanner);

        var hoverBar = new Border();
        this.BindThemeBackground(hoverBar, "Theme.BgPanel");
        this.BindThemeBorder(hoverBar, "Theme.Border");
        hoverBar.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        hoverBar.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        UIElement.SetGridRow(hoverBar, 3);
        var hoverGrid = new Grid();
        hoverGrid.SetColumnDefinitions("*,Auto");
        hoverGrid.ColumnSpacing = 8.0f;
        this.CodeHoverStatusText = new TextBlock("Ln 1, Col 1 | Ready");
        this.CodeHoverStatusText.FontSize = 11.5f;
        this.CodeHoverStatusText.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this.BindThemeForeground(this.CodeHoverStatusText, "Theme.TextMuted");
        this.CodeHoverStatusText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this.CodeHoverStatusText, 0);

        this._btnCodeDiagBadge = this.MakeTinyButton("0 Problems", "Open Bottom Problems & Diagnostics Panel", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnCodeDiagBadge.Height = 22.0f;
        this._btnCodeDiagBadge.BorderThickness = new Thickness(0.0f);
        this.SetIconChipContent(this._btnCodeDiagBadge, "check", "0 Problems", "Theme.Success", "Theme.TextMuted", 11.0f);
        this.MarkButtonLocalChrome(this._btnCodeDiagBadge);
        this._btnCodeDiagBadge.Click += (object s, RoutedEventArgs e) => { self.OpenBottomProblemsPane(); };
        UIElement.SetGridColumn(this._btnCodeDiagBadge, 1);

        hoverGrid.AddChild(this.CodeHoverStatusText);
        hoverGrid.AddChild(this._btnCodeDiagBadge);
        hoverBar.Child = hoverGrid;

        codeHost.AddChild(tabBar);
        codeHost.AddChild(this._splitRsHeaderBar);
        codeHost.AddChild(codeHeader);
        codeHost.AddChild(codeBodyHost);
        codeHost.AddChild(hoverBar);
        return codeHost;
    }

    public void RefreshSplitRsPaneChrome() {
        bool inCompanion = this._splitRsActive && this._activeStageDocKind != "script" && this._activeStageDocKind != "empty" && this._activeStageDocKind != "asset";
        if (this._codePaneHostGrid != null) {
            bool tabsShown = !inCompanion && this._scriptTabPaths != null && this._scriptTabPaths.Length > 1;
            this._codePaneHostGrid.SetRowDefinitions(inCompanion ? "26,34,*,24" : (tabsShown ? "30,34,*,24" : "0,34,*,24"));
        }
        if (this._codeTabBarScroll != null) {
            this._codeTabBarScroll.Visibility = (!inCompanion && this._scriptTabPaths != null && this._scriptTabPaths.Length > 1) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._splitRsHeaderBar != null) {
            this._splitRsHeaderBar.Visibility = inCompanion ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._splitRsHeaderTitle != null && inCompanion) {
            string label = (this._splitRsPath != null && this._splitRsPath.Length > 0) ? this._splitRsPath : "Companion .rs";
            this._splitRsHeaderTitle.Text = this.LocText("BtnSplitRs", "Split .rs") + ": " + label;
        }
        if (this._splitRsPromptBanner != null) {
            bool showPrompt = inCompanion && this._splitRsNeedsPrompt;
            this._splitRsPromptBanner.Visibility = showPrompt ? Visibility.Visible : Visibility.Collapsed;
            if (showPrompt && this._splitRsPromptButtons != null) {
                this.ClearPanelChildrenSafely(this._splitRsPromptButtons);
                var self = this;
                string sug = (this._splitRsSuggestedRel != null && this._splitRsSuggestedRel.Length > 0)
                    ? this._splitRsSuggestedRel
                    : "scripts/CompanionScript.rs";
                var btnCreate = this.MakeTinyButton(
                    this.LocText("BtnCreateScript", "Create") + ": " + sug,
                    "Create Paired RealScript Companion File",
                    "Theme.Accent", "Theme.TextOnAccent", "");
                btnCreate.Height = 24.0f;
                btnCreate.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("create_companion_script", self.EncodePayloadPair("assetPath", sug));
                };
                this._splitRsPromptButtons.AddChild(btnCreate);
                if (this._splitRsCandidateCsv != null && this._splitRsCandidateCsv.Length > 0) {
                    string[] cands = this._splitRsCandidateCsv.Split("|");
                    int lim = cands.Length < 6 ? cands.Length : 6;
                    for (int ci = 0; ci < lim; ci += 1) {
                        string capP = cands[ci];
                        if (capP == null || capP.Length == 0) { continue; }
                        var btnSel = this.MakeTinyButton(
                            this.LocText("BtnSelectScript", "Open") + ": " + capP,
                            "Open Existing Script in Companion Split",
                            "Theme.BgInput", "Theme.TextPrimary", "");
                        btnSel.Height = 22.0f;
                        btnSel.Click += (object s2, RoutedEventArgs e2) => {
                            self.DispatchCommand("select_companion_script", self.EncodePayloadPair("assetPath", capP));
                        };
                        this._splitRsPromptButtons.AddChild(btnSel);
                    }
                }
            }
        }
    }

    public void SyncAllSplitRsStageButtons() {
        bool act = this._splitRsActive;
        if (this._btnVpSplitScript != null) {
            this.BindThemeBackground(this._btnVpSplitScript, act ? "Theme.Accent" : "Theme.BgInput");
            this.SetDualIconButtonContent(this._btnVpSplitScript, "script_rs", "BtnSplitRs", "Split .rs",
                act ? "Theme.TextOnAccent" : "Theme.AccentHover",
                act ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnXamlSplitScript != null) {
            this.BindThemeBackground(this._btnXamlSplitScript, act ? "Theme.Accent" : "Theme.BgInput");
            this.SetDualIconButtonContent(this._btnXamlSplitScript, "script_rs", "BtnSplitRs", "Split .rs",
                act ? "Theme.TextOnAccent" : "Theme.AccentHover",
                act ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnXamlBackdropPill != null) {
            string bdIc = this._liveBackdropEnabled ? "Theme.TextOnAccent" : "Theme.AccentHover";
            this.MarkButtonLocalChrome(this._btnXamlBackdropPill);
            if (this._liveBackdropEnabled) {
                this._btnXamlBackdropPill.Background = new SolidColorBrush("#FF007ACC");
            } else {
                this.BindThemeBackground(this._btnXamlBackdropPill, "Theme.BgInput");
            }
            this._btnXamlBackdropPill.Width = 26.0f;
            this._btnXamlBackdropPill.Height = 22.0f;
            this._btnXamlBackdropPill.Padding = new Thickness(0.0f);
            this.SetPureIconButtonContent(this._btnXamlBackdropPill, "scene", bdIc, 12.5f);
            this._btnXamlBackdropPill.SetToolTip(this.LocText("BtnLiveBackdrop", "Toggle 3D/2D Scene Live Backdrop Overlay"));
        }
        this.RefreshDesignDataPresetButtons();
        if (this._btnMotionSplitScript != null) {
            this.StyleActionToggleButton(this._btnMotionSplitScript, act);
            this.SetDualIconButtonContent(this._btnMotionSplitScript, "script_rs", "BtnSplitRs", "Split .rs",
                act ? "Theme.TextOnAccent" : "Theme.AccentHover",
                act ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnSeqSplitScript != null) {
            this.StyleActionToggleButton(this._btnSeqSplitScript, act);
            this.SetDualIconButtonContent(this._btnSeqSplitScript, "script_rs", "BtnSplitRs", "Split .rs",
                act ? "Theme.TextOnAccent" : "Theme.AccentHover",
                act ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnGraphSplitScript != null) {
            this.BindThemeBackground(this._btnGraphSplitScript, act ? "Theme.Accent" : "Theme.BgInput");
            this.SetDualIconButtonContent(this._btnGraphSplitScript, "script_rs", "BtnSplitRs", "Split .rs",
                act ? "Theme.TextOnAccent" : "Theme.AccentHover",
                act ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
    }

    public void OpenDesignDataPresetMenu(Button anchor) {
        if (anchor == null) { return; }
        var self = this;
        if (this._designDataPresetMenu != null && this._designDataPresetMenu.IsOpen &&
            this.IsSameElement(this._designDataPresetMenu.PlacementTarget, anchor)) {
            this._designDataPresetMenu.IsOpen = false;
            return;
        }
        if (this._designDataPresetMenu != null) {
            this._designDataPresetMenu.IsOpen = false;
            this._designDataPresetMenu.DisposeSubtree();
            this._designDataPresetMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        string[] ids = new string[4];
        ids[0] = "Default"; ids[1] = "Empty"; ids[2] = "Legendary"; ids[3] = "LocalizationLong";
        string[] lbls = new string[4];
        lbls[0] = this.LocText("PresetDesignDefault", "Default");
        lbls[1] = this.LocText("PresetEmpty", "Empty");
        lbls[2] = this.LocText("PresetLegendary", "Legendary");
        lbls[3] = this.LocText("PresetLocalizationLong", "Localization Long-Text");

        for (int i = 0; i < 4; i += 1) {
            string capId = ids[i];
            string capLbl = lbls[i];
            bool sel = (this._activeDesignDataPresetUi == capId);
            var mi = this.MakeStudioMenuItem("apply", capLbl, "", true, sel, sel ? "Theme.AccentHover" : "Theme.TextPrimary");
            mi.Click += (object s2, RoutedEventArgs e2) => {
                string enc = self.EncodePayloadPair("textPayload", capId) + self.EncodePayloadPair("extra.preset", capId);
                self.DispatchCommand("set_design_data_preset", enc);
            };
            cm.AddItem(mi);
        }
        cm.AddItem(new Separator());
        string curPreset = (this._activeDesignDataPresetUi != null && this._activeDesignDataPresetUi.Length > 0)
            ? this._activeDesignDataPresetUi
            : "Default";
        var miEditJson = this.MakeStudioMenuItem("code_dom", this.BpLoc("MenuEditSampleDataJson", "Edit Sample Data JSON", "编辑示例数据 JSON"), "", false, false, "Theme.Info");
        miEditJson.Click += (object s3, RoutedEventArgs e3) => {
            if (self._activeStageDocKind == "xaml") {
                self.OpenDockedXamlDataTab();
                self.SwitchXamlDataView(true);
            } else {
                self.DispatchCommand("xaml_open_sample_data_json", "");
            }
        };
        cm.AddItem(miEditJson);
        if (this.IsSameElement(anchor, this._btnXamlDesignDataPreset)) {
            var designDataPanel = this.MakeStudioMenuItem("code_dom", this.LocText("DataPanelTitle", "Data Panel"), "", true, false, "Theme.AccentHover");
            designDataPanel.Click += (object s3, RoutedEventArgs e3) => {
                cm.IsOpen = false;
                self.OpenXamlDataPanel();
            };
            cm.AddItem(designDataPanel);
        }
        this._designDataPresetMenu = cm;
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    public void RefreshDesignDataPresetButtons() {
        string disp = (this._activeDesignDataPresetUi != null && this._activeDesignDataPresetUi.Length > 0)
            ? this._activeDesignDataPresetUi
            : "Default";
        if (disp == "LocalizationLong") { disp = this.LocText("PresetLocalizationLong", "Loc Long-Text"); }
        else if (disp == "Default") { disp = this.LocText("PresetDesignDefault", "Default"); }
        else if (disp == "Empty") { disp = this.LocText("PresetEmpty", "Empty"); }
        else if (disp == "Legendary") { disp = this.LocText("PresetLegendary", "Legendary"); }
        string fullTxt = this.LocText("BtnDesignData", "Design Data") + ": " + disp;
        string xamlTxt = this._splitRsActive ? disp : fullTxt;
        string fg = this._designDataEnabledUi ? "Theme.AccentHover" : "Theme.TextSecondary";
        if (this._btnXamlDesignDataPreset != null) {
            this.SetDropdownButtonLabel(this._btnXamlDesignDataPreset, xamlTxt, fg);
        }
        if (this._btnMotionDesignDataPreset != null) {
            this.SetDropdownButtonLabel(this._btnMotionDesignDataPreset, fullTxt, fg);
        }
        this.RefreshXamlPreviewEnvButtonLabel();
    }

    public void RefreshXamlPreviewEnvButtonLabel() {
        if (this._btnXamlPreviewEnvMenu == null) { return; }
        string tag = "";
        if (this._activeDesignDataPresetUi != null && this._activeDesignDataPresetUi.Length > 0 && this._activeDesignDataPresetUi != "Default") {
            tag = this._activeDesignDataPresetUi == "LocalizationLong" ? "LocLong" : this._activeDesignDataPresetUi;
        }
        if (!this._designDataEnabledUi) { tag = "Data Off"; }
        if (this._xamlLocaleRtl) {
            tag = tag.Length > 0 ? (tag + " · RTL") : "RTL";
        } else if (this._xamlLocaleCaption != null && this._xamlLocaleCaption.Length > 0) {
            tag = tag.Length > 0 ? (tag + " · " + this._xamlLocaleCaption) : this._xamlLocaleCaption;
        }
        if (this._xamlActiveThemeDict != null && this._xamlActiveThemeDict.Length > 0 && this._xamlActiveThemeDict != "Default") {
            tag = tag.Length > 0 ? (tag + " · Theme") : "Theme";
        }
        string lbl = tag.Length > 0
            ? (this.LocText("BtnPreviewEnv", "Preview") + " · " + tag)
            : this.LocText("BtnPreviewEnv", "Preview");
        bool accented = tag.Length > 0 || this._liveBackdropEnabled || this._xaml3DBackdropOn || this._xamlDiagSafeOn || this._xamlDiagBoundsOn;
        this.SetIconDropdownButtonLabel(this._btnXamlPreviewEnvMenu, "eye", lbl, accented ? "Theme.AccentHover" : "Theme.TextSecondary", accented ? "Theme.TextPrimary" : "Theme.TextSecondary");
        if (this._xamlBottomSnapStatus != null) {
            this._xamlBottomSnapStatus.Text = this._xamlSnapGridOn ? "Snap: 8px · Grid" : (this._xamlSnapGuidesOn ? "Snap: Guides" : "Snap: Off");
        }
    }

    public void SetIconDropdownButtonLabel(Button btn, string iconName, string label, string iconThemeKey, string textThemeKey) {
        if (btn == null) { return; }
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 4.0f;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.IsHitTestVisible = false;
        Path ic = this.MakeVectorIcon(iconName, 11.5f, iconThemeKey);
        ic.VerticalAlignment = VerticalAlignment.Center;
        row.AddChild(ic);
        var tb = new TextBlock(label);
        tb.FontSize = 11.5f;
        tb.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(tb, textThemeKey);
        row.AddChild(tb);
        Path ch = this.MakeVectorIcon("chevron_down", 8.5f, "Theme.TextMuted");
        ch.VerticalAlignment = VerticalAlignment.Center;
        row.AddChild(ch);
        btn.SetContent(row);
    }

    public void OpenXamlPreviewEnvironmentMenu(Button anchor) {
        if (anchor == null) { return; }
        var self = this;
        if (this._xamlPreviewEnvMenu != null && this._xamlPreviewEnvMenu.IsOpen &&
            this.IsSameElement(this._xamlPreviewEnvMenu.PlacementTarget, anchor)) {
            this._xamlPreviewEnvMenu.IsOpen = false;
            return;
        }
        if (this._xamlPreviewEnvMenu != null) {
            this._xamlPreviewEnvMenu.IsOpen = false;
            this._xamlPreviewEnvMenu.DisposeSubtree();
            this._xamlPreviewEnvMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        // Use one popup hierarchy. Opening an unrelated ContextMenu from a leaf
        // Click loses it to the engine's close-all after command dispatch.
        var dataMenu = this.MakeStudioSubmenuItem("database", this.LocText("BtnDesignData", "Design Data"), "Theme.TextPrimary");
        string[] presets = this._xamlPreviewPresetIds.Split("|");
        for (int i = 0; i < presets.Length; i += 1) {
            string id = presets[i];
            if (id == null || id.Length == 0) { continue; }
            string label = id;
            if (id == "Default") { label = this.LocText("PresetDesignDefault", "Default"); }
            else if (id == "Empty") { label = this.LocText("PresetEmpty", "Empty"); }
            else if (id == "Legendary") { label = this.LocText("PresetLegendary", "Legendary"); }
            else if (id == "LocalizationLong") { label = this.LocText("PresetLocalizationLong", "Loc Long-Text"); }
            bool sel = this._designDataEnabledUi && this._activeDesignDataPresetUi == id;
            var item = this.MakeStudioMenuItem("apply", label, "", true, sel, sel ? "Theme.AccentHover" : "Theme.TextPrimary");
            item.Click += (object sx, RoutedEventArgs ex) => {
                self.DispatchCommand("set_design_data_preset", self.EncodePayloadPair("textPayload", id) +
                    self.EncodePayloadPair("extra.preset", id));
            };
            dataMenu.AddItem(item);
        }
        var miOpenData = this.MakeStudioMenuItem("code_dom", this.LocText("MenuOpenDataTab", "Open Design Data Panel..."), "", false, false, "Theme.AccentHover");
        miOpenData.Click += (object sx, RoutedEventArgs ex) => { self.OpenDockedXamlDataTab(); };
        dataMenu.AddItem(miOpenData);
        var miJson = this.MakeStudioMenuItem("code_dom", this.LocText("MenuEditSampleDataJson", "Edit Sample Data JSON"),
            "", false, false, "Theme.TextPrimary");
        miJson.Click += (object sx, RoutedEventArgs ex) => {
            self.OpenDockedXamlDataTab();
            self.SwitchXamlDataView(true);
        };
        dataMenu.AddItem(miJson);
        cm.AddItem(dataMenu);

        var themeMenu = this.MakeStudioSubmenuItem("material", "Theme: " + this._xamlActiveThemeDict, "Theme.Purple");
        string[] themes = this._xamlThemePresetsPipe.Split("|");
        for (int ti = 0; ti < themes.Length; ti += 1) {
            string theme = themes[ti];
            if (theme == null || theme.Length == 0) { continue; }
            string title = theme;
            if (theme == "Default") { title = "Document Default Theme"; }
            else if (theme == "BuiltIn:Light") { title = "Daylight Clean (Light Preview)"; }
            else if (theme == "BuiltIn:CyberNeon") { title = "Cyber Neon Faction Skin"; }
            else if (theme == "BuiltIn:HighContrast") { title = "Accessibility High-Contrast"; }
            bool active = theme == this._xamlActiveThemeDict;
            var item = this.MakeStudioMenuItem("material", title, "", true, active, "Theme.TextSecondary");
            item.Click += (object sx, RoutedEventArgs ex) => {
                self._xamlActiveThemeDict = theme;
                self.DispatchCommand("xaml_set_preview_theme", self.EncodePayloadPair("textPayload", theme));
                self.RefreshXamlPreviewEnvButtonLabel();
            };
            themeMenu.AddItem(item);
        }
        if (themes.Length > 0) { cm.AddItem(themeMenu); }

        string localeDoc = this._xamlLocaleDocument;
        if (localeDoc != null && localeDoc.Length > 0 && !this._xamlInlinePreviewOn) {
            var localeMenu = this.MakeStudioSubmenuItem("globe", "Locale Preview", "Theme.TextSecondary");
            var noDictionary = this.MakeStudioMenuItem("", this.LocText("XamlLocaleDefault", "Document Default"),
                "", true, this._xamlLocaleSelection.Length == 0, "Theme.TextSecondary");
            noDictionary.Click += (object sx, RoutedEventArgs ex) => { self.ChooseXamlLocalePreview(localeDoc, ""); };
            localeMenu.AddItem(noDictionary);
            if (this._xamlLocaleChoices != null && this._xamlLocaleChoices.Length > 0) {
                string[] choices = this._xamlLocaleChoices.Split("|");
                for (int li = 0; li < choices.Length; li += 1) {
                    string choice = choices[li];
                    var item = this.MakeStudioMenuItem("", choice, "", true, this._xamlLocaleSelection == choice, "Theme.TextSecondary");
                    item.Click += (object sx, RoutedEventArgs ex) => { self.ChooseXamlLocalePreview(localeDoc, choice); };
                    localeMenu.AddItem(item);
                }
            }
            cm.AddItem(localeMenu);
        }
        var miRtl = this.MakeStudioMenuItem("align_right", "RTL Mirror Preview", "", true, this._xamlLocaleRtl, this._xamlLocaleRtl ? "Theme.AccentHover" : "Theme.TextMuted");
        miRtl.Click += (object s2, RoutedEventArgs e2) => {
            self.ToggleXamlLocaleRtl();
            self.RefreshXamlPreviewEnvButtonLabel();
        };
        cm.AddItem(miRtl);

        cm.AddItem(this.MakeStudioMenuSeparator());

        // 3. Stage Overlays & Snapping
        var mi3d = this.MakeStudioMenuItem("scene", "3D Scene Backdrop", "", true, this._liveBackdropEnabled || this._xaml3DBackdropOn, (this._liveBackdropEnabled || this._xaml3DBackdropOn) ? "Theme.AccentHover" : "Theme.TextMuted");
        mi3d.Click += (object s2, RoutedEventArgs e2) => {
            string enc = self.EncodePayloadPair("extra.enabled", self._liveBackdropEnabled ? "0" : "1");
            self.DispatchCommand("toggle_live_backdrop", enc);
            self.SetXaml3DBackdrop(!self._xaml3DBackdropOn);
            self.RefreshXamlPreviewEnvButtonLabel();
        };
        cm.AddItem(mi3d);

        var miChk = this.MakeStudioMenuItem("checkerboard", "Canvas Dot-Grid Backdrop", "", true, this._xamlCheckerGridOn, this._xamlCheckerGridOn ? "Theme.AccentHover" : "Theme.TextMuted");
        miChk.Click += (object s2, RoutedEventArgs e2) => {
            self._xamlCheckerGridOn = !self._xamlCheckerGridOn;
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };
        cm.AddItem(miChk);

        var miRul = this.MakeStudioMenuItem("ruler", "Pixel Rulers & Crosshair", "", true, this._xamlRulersOn, this._xamlRulersOn ? "Theme.AccentHover" : "Theme.TextMuted");
        miRul.Click += (object s2, RoutedEventArgs e2) => {
            self._xamlRulersOn = !self._xamlRulersOn;
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };
        cm.AddItem(miRul);

        var miGuides = this.MakeStudioMenuItem("align_snap", "Smart Alignment Guides", "", true, this._xamlSnapGuidesOn, this._xamlSnapGuidesOn ? "Theme.AccentHover" : "Theme.TextMuted");
        miGuides.Click += (object s2, RoutedEventArgs e2) => {
            self._xamlSnapGuidesOn = !self._xamlSnapGuidesOn;
            self.DispatchCommand("xaml_toggle_alignment_guides", "");
            self.RefreshXamlPreviewEnvButtonLabel();
        };
        cm.AddItem(miGuides);

        var miSnap = this.MakeStudioMenuItem("snap", "8px Layout Grid Snap", "", true, this._xamlSnapGridOn, this._xamlSnapGridOn ? "Theme.AccentHover" : "Theme.TextMuted");
        miSnap.Click += (object s2, RoutedEventArgs e2) => {
            self._xamlSnapGridOn = !self._xamlSnapGridOn;
            string stepStr = self._xamlSnapGridOn ? "8" : "1";
            self.DispatchCommand("xaml_set_grid_snap", self.EncodePayloadPair("extra.gridStep", stepStr));
            if (self._btnXamlGridSnap != null) {
                self.ApplyFlatIconToggleVisual(self._btnXamlGridSnap, "grid", self._xamlSnapGridOn, 12.0f);
            }
            self.RefreshXamlPreviewEnvButtonLabel();
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };
        cm.AddItem(miSnap);

        var miRails = this.MakeStudioMenuItem("layout_grid", "Grid Row/Column Track Rails", "", true, this._xamlShowGridRailsOn, this._xamlShowGridRailsOn ? "Theme.AccentHover" : "Theme.TextMuted");
        miRails.Click += (object s2, RoutedEventArgs e2) => {
            self._xamlShowGridRailsOn = !self._xamlShowGridRailsOn;
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };
        cm.AddItem(miRails);

        var miOutlines = this.MakeStudioMenuItem("gizmo_rect", "Always Show All Element Outlines", "", true, this._xamlAlwaysShowOutlines, this._xamlAlwaysShowOutlines ? "Theme.AccentHover" : "Theme.TextMuted");
        miOutlines.Click += (object s2, RoutedEventArgs e2) => {
            self._xamlAlwaysShowOutlines = !self._xamlAlwaysShowOutlines;
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };
        cm.AddItem(miOutlines);

        var spacing = this.MakeStudioMenuItem("gizmo_rect", "Margin / Padding Adorners", "Ctrl+Shift+M", true,
            this._xamlShowSpacingAdorners, this._xamlShowSpacingAdorners ? "Theme.AccentHover" : "Theme.TextMuted");
        spacing.Click += (object s2, RoutedEventArgs e2) => { self.ToggleXamlSpacingAdorners(); };
        cm.AddItem(spacing);

        this.AppendXamlRenderDiagnosticsMenu(cm);

        this._xamlPreviewEnvMenu = cm;
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    public void HostSetDesignDataPresets(string presetsPipe, string activePreset, bool enabled) {
        this._xamlPreviewPresetIds = (presetsPipe != null && presetsPipe.Length > 0)
            ? presetsPipe : "Default|Empty|Legendary|LocalizationLong";
        this._activeDesignDataPresetUi = (activePreset != null && activePreset.Length > 0) ? activePreset : "Default";
        this._designDataEnabledUi = enabled;
        this.RefreshDesignDataPresetButtons();
        if (this._projectBrowserMode == "data") {
            this.RebuildDockedXamlDataTab();
        }
    }

    public void WireXamlPaletteButtonDrag(Button btn, string controlKind) {
        if (btn == null) { return; }
        var self = this;
        string kind = controlKind;
        btn.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.BeginDragCandidate("xaml_control", "xaml", 0, "", "", kind, e.X, e.Y);
        };
    }

    public void SetLeftStripToolVisual(Button btn, string iconName, bool isActive, bool hasSubTools) {
        if (btn == null) { return; }
        string fgKey = isActive ? "Theme.AccentHover" : "Theme.TextSecondary";
        if (!hasSubTools) {
            this.SetPureIconButtonContent(btn, iconName, fgKey, 13.5f);
            return;
        }
        var cell = new Grid();
        cell.Width = 24.0f;
        cell.Height = 24.0f;
        cell.IsHitTestVisible = false;

        Path mainIcon = this.MakeVectorIcon(iconName, 13.0f, fgKey);
        mainIcon.HorizontalAlignment = HorizontalAlignment.Center;
        mainIcon.VerticalAlignment = VerticalAlignment.Center;
        cell.AddChild(mainIcon);

        Path corner = this.MakeVectorIcon("flyout_corner", 5.5f, isActive ? "Theme.AccentHover" : "Theme.TextMuted");
        corner.HorizontalAlignment = HorizontalAlignment.Right;
        corner.VerticalAlignment = VerticalAlignment.Bottom;
        corner.Margin = new Thickness(0.0f, 0.0f, 1.0f, 1.0f);
        cell.AddChild(corner);

        this.ReplaceButtonContentSafely(btn, cell);
    }

    public int FindLeftStripToolIndex(string toolId) {
        if (this._xamlToolIds == null || toolId == null) { return -1; }
        for (int i = 0; i < this._xamlToolIds.Length; i += 1) {
            if (this._xamlToolIds[i] == toolId) { return i; }
        }
        return -1;
    }

    public void CloseXamlToolFlyout() {
        if (this._xamlToolFlyoutPopup != null && this._xamlToolFlyoutPopup.IsOpen) {
            bool prevExplicit = this._xamlClosingFlyoutExplicitly;
            this._xamlClosingFlyoutExplicitly = true;
            this._xamlToolFlyoutPopup.IsOpen = false;
            this._xamlClosingFlyoutExplicitly = prevExplicit;
        }
        this._xamlOpenFlyoutToolId = "";
    }

    public void EnsureXamlToolFlyoutPopup() {
        if (this._xamlToolFlyoutPopup != null) { return; }
        var self = this;
        this._xamlToolFlyoutPopup = new Popup();
        this._xamlToolFlyoutPopup.Placement = "Right";
        this._xamlToolFlyoutPopup.HorizontalOffset = 4.0f;
        this._xamlToolFlyoutPopup.VerticalOffset = 4.0f;
        this._xamlToolFlyoutPopup.StaysOpen = false;
        this._xamlToolFlyoutPopup.Closed += (object s, EventArgs e) => {
            self._xamlOpenFlyoutToolId = "";
            if (!self._xamlClosingFlyoutExplicitly) {
                self._xamlPopupDismissedOnPointerDown = true;
            }
        };

        var card = new Border();
        card.Padding = new Thickness(4.0f);
        this.StyleFloatingOverlaySurface(card, 6.0f);

        this._xamlToolFlyoutRow = new StackPanel();
        this._xamlToolFlyoutRow.Orientation = Orientation.Horizontal;
        this._xamlToolFlyoutRow.Spacing = 3.0f;
        card.Child = this._xamlToolFlyoutRow;
        this._xamlToolFlyoutPopup.Child = card;
    }

    public void OpenXamlToolFlyout(string toolId, Button anchorBtn) {
        if (anchorBtn == null || toolId == null || toolId.Length == 0) { return; }
        this.EnsureXamlToolFlyoutPopup();
        if (this._xamlToolFlyoutPopup.IsOpen && this._xamlOpenFlyoutToolId == toolId) {
            this.CloseXamlToolFlyout();
            return;
        }

        string[] subKinds = new string[0];
        string[] subIcons = new string[0];
        string[] subTips = new string[0];

        if (toolId == "transform") {
            subKinds.Push("Transform2D"); subIcons.Push("gizmo_rect"); subTips.Push("RenderTransform 2D (E) — Translate, Scale & Rotate without Layout Reflow");
            subKinds.Push("Move3D"); subIcons.Push("cube"); subTips.Push("3D Move — Drag X/Y/Z on a selected CompositeTransform3D");
        } else if (toolId == "shape") {
            subKinds.Push("Rectangle"); subIcons.Push("shape_rect"); subTips.Push("Rectangle (R) — Vector <Rectangle> shape");
            subKinds.Push("Ellipse"); subIcons.Push("shape_ellipse"); subTips.Push("Ellipse (O) — Circle / oval <Ellipse> shape");
            subKinds.Push("Line"); subIcons.Push("shape_line"); subTips.Push("Line (L) — Vector <Line> segment");
            subKinds.Push("Pen"); subIcons.Push("pen"); subTips.Push("Pen (P) — Vector Bézier Path drawing");
            subKinds.Push("Gradient"); subIcons.Push("brush_bg"); subTips.Push("Gradient (D) — Inline LinearGradientBrush stops & axis");
        } else if (toolId == "panel") {
            subKinds.Push("Grid"); subIcons.Push("layout_grid"); subTips.Push("Grid (<Grid>) — Rows & columns layout");
            subKinds.Push("Border"); subIcons.Push("shape_border"); subTips.Push("Border (<Border>) — Rounded container & frame");
            subKinds.Push("StackPanel"); subIcons.Push("widget_stack"); subTips.Push("StackPanel (<StackPanel>) — Linear stack flow");
            subKinds.Push("Canvas"); subIcons.Push("layout_canvas"); subTips.Push("Canvas (<Canvas>) — Absolute X/Y positioning");
            subKinds.Push("WrapPanel"); subIcons.Push("layout_wrap"); subTips.Push("WrapPanel (<WrapPanel>) — Auto-wrapping flow");
            subKinds.Push("DockPanel"); subIcons.Push("layout_dock"); subTips.Push("DockPanel (<DockPanel>) — Edge-docked layout");
            subKinds.Push("UniformGrid"); subIcons.Push("grid_view"); subTips.Push("UniformGrid (<UniformGrid>) — Equal-cell grid");
            subKinds.Push("Viewbox"); subIcons.Push("fit_view"); subTips.Push("Viewbox (<Viewbox>) — Proportional scale container");
            subKinds.Push("ScrollViewer"); subIcons.Push("layout_scroll"); subTips.Push("ScrollViewer (<ScrollViewer>) — Scrollable viewport");
        } else if (toolId == "button") {
            subKinds.Push("Button"); subIcons.Push("widget_btn"); subTips.Push("Button (<Button>) — Command button");
            subKinds.Push("CheckBox"); subIcons.Push("widget_check"); subTips.Push("CheckBox (<CheckBox>) — Boolean toggle");
            subKinds.Push("RadioButton"); subIcons.Push("widget_check"); subTips.Push("RadioButton (<RadioButton>) — Exclusive option");
            subKinds.Push("ToggleButton"); subIcons.Push("widget_btn"); subTips.Push("ToggleButton (<ToggleButton>) — Stateful button");
            subKinds.Push("Slider"); subIcons.Push("widget_slider"); subTips.Push("Slider (<Slider>) — Range input");
            subKinds.Push("ProgressBar"); subIcons.Push("widget_progress"); subTips.Push("ProgressBar (<ProgressBar>) — Progress meter");
            subKinds.Push("ComboBox"); subIcons.Push("widget_textbox"); subTips.Push("ComboBox (<ComboBox>) — Dropdown selector");
            subKinds.Push("ListBox"); subIcons.Push("widget_stack"); subTips.Push("ListBox (<ListBox>) — Selectable list");
            subKinds.Push("ItemsControl"); subIcons.Push("widget_stack"); subTips.Push("ItemsControl (<ItemsControl>) — DataTemplate list");
            subKinds.Push("TabControl"); subIcons.Push("layout_grid"); subTips.Push("TabControl (<TabControl>) — Tabbed panel");
            subKinds.Push("Expander"); subIcons.Push("shape_border"); subTips.Push("Expander (<Expander>) — Collapsible section");
            subKinds.Push("TextBlock"); subIcons.Push("widget_text"); subTips.Push("TextBlock (<TextBlock>) — Static / bound label");
            subKinds.Push("TextBox"); subIcons.Push("widget_textbox"); subTips.Push("TextBox (<TextBox>) — Editable text input");
        } else if (toolId == "media") {
            subKinds.Push("Image"); subIcons.Push("media_img"); subTips.Push("Image (<Image>) — Texture / sprite display");
            subKinds.Push("RenderTargetView"); subIcons.Push("backdrop_3d"); subTips.Push("RenderTargetView (<RenderTargetView>) — 3D viewport feed");
        }

        if (subKinds.Length <= 1) { return; }

        this.ClearPanelChildrenSafely(this._xamlToolFlyoutRow);
        var self = this;
        int toolIdx = this.FindLeftStripToolIndex(toolId);
        string activeSubKind = (toolIdx >= 0 && toolIdx < this._xamlToolKinds.Length)
            ? this._xamlToolKinds[toolIdx]
            : this._xamlDrawControlKind;

        for (int si = 0; si < subKinds.Length; si += 1) {
            string capTool = toolId;
            string capKind = subKinds[si];
            string capIcon = subIcons[si];
            string capTip = subTips[si];
            bool isCur = (capKind == activeSubKind);

            var sb = new Button();
            sb.Width = 28.0f;
            sb.Height = 28.0f;
            sb.Padding = new Thickness(0.0f);
            sb.CornerRadius = new CornerRadius(3.0f);
            sb.BorderThickness = new Thickness(0.0f);
            sb.HorizontalContentAlignment = HorizontalAlignment.Center;
            sb.VerticalContentAlignment = VerticalAlignment.Center;
            this.BindThemeBackground(sb, "Theme.Transparent");
            this.BindThemeBorder(sb, "Theme.Transparent");
            this.MarkButtonLocalChrome(sb);
            this.SetPureIconButtonContent(sb, capIcon, isCur ? "Theme.AccentHover" : "Theme.TextSecondary", 15.0f);
            sb.SetToolTip(capTip);

            sb.Click += (object s, RoutedEventArgs e) => {
                if (capTool == "transform" && capKind == "Move3D") {
                    self._xamlFlyoutSubToolChosen = true;
                    self.CloseXamlToolFlyout();
                    self.SelectXamlModalTool("move3d");
                    return;
                }
                if (capTool == "transform" && capKind == "Transform2D") {
                    self._xamlFlyoutSubToolChosen = true;
                    self.CloseXamlToolFlyout();
                    self.SelectXamlModalTool("transform");
                    return;
                }
                if (capTool == "shape" && capKind == "Pen") {
                    self._xamlFlyoutSubToolChosen = true;
                    self.CloseXamlToolFlyout();
                    self.SelectXamlModalTool("pen_draw");
                    return;
                }
                if (capTool == "shape" && capKind == "Gradient") {
                    self._xamlFlyoutSubToolChosen = true;
                    self.CloseXamlToolFlyout();
                    self.SelectXamlModalTool("gradient");
                    return;
                }
                int idx = self.FindLeftStripToolIndex(capTool);
                if (idx >= 0 && idx < self._xamlToolKinds.Length) {
                    self._xamlToolKinds[idx] = capKind;
                    self._xamlToolIcons[idx] = capIcon;
                    if (idx < self._xamlToolButtons.Length && self._xamlToolButtons[idx] != null) {
                        self._xamlToolButtons[idx].SetToolTip(capTip + " (Click to switch sub-tools)");
                    }
                }
                self._xamlFlyoutSubToolChosen = true;
                self._xamlDrawControlKind = capKind;
                self.CloseXamlToolFlyout();
                self.SelectXamlModalTool(capTool);
            };
            this.WireXamlPaletteButtonDrag(sb, capKind);
            this._xamlToolFlyoutRow.AddChild(sb);
        }

        this._xamlToolFlyoutPopup.PlacementTarget = anchorBtn;
        this._xamlOpenFlyoutToolId = toolId;
        this._xamlToolFlyoutPopup.IsOpen = true;
    }

    public Button MakeLeftStripToolButton(string toolId, string defaultDrawKind, string iconName, string tipText, bool hasSubTools) {
        var self = this;
        string capTool = toolId;
        bool capHasFlyout = hasSubTools;
        var btn = new Button();
        btn.Width = 26.0f;
        btn.Height = 26.0f;
        btn.Padding = new Thickness(0.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        btn.HorizontalAlignment = HorizontalAlignment.Center;
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(btn, "Theme.Transparent");
        this.BindThemeBorder(btn, "Theme.Transparent");
        this.MarkButtonLocalChrome(btn);
        this.SetLeftStripToolVisual(btn, iconName, false, hasSubTools);
        btn.SetToolTip(tipText);

        btn.Click += (object s, RoutedEventArgs e) => {
            int idx = self.FindLeftStripToolIndex(capTool);
            string curKind = (idx >= 0 && idx < self._xamlToolKinds.Length) ? self._xamlToolKinds[idx] : defaultDrawKind;
            if (curKind != null && curKind.Length > 0) {
                self._xamlDrawControlKind = curKind;
            }
            if (capHasFlyout) {
                bool wasOpen = (self._xamlToolFlyoutPopup != null && self._xamlToolFlyoutPopup.IsOpen && self._xamlOpenFlyoutToolId == capTool);
                if (wasOpen) {
                    self.CloseXamlToolFlyout();
                } else if (self._xamlActiveTool == capTool) {
                    // Clicking an already-active grouped tool opens its sub-tool flyout (Blend / Noesis / Figma ergonomics).
                    self._xamlFlyoutSubToolChosen = false;
                    self.OpenXamlToolFlyout(capTool, btn);
                } else {
                    // Clicking an inactive grouped tool activates its remembered tool immediately without blocking the canvas.
                    self.CloseXamlToolFlyout();
                    self._xamlFlyoutSubToolChosen = true;
                    self.SelectXamlModalTool(capTool);
                }
            } else {
                self.CloseXamlToolFlyout();
                if (self._xamlActiveTool == capTool && capTool != "select" && defaultDrawKind != null && defaultDrawKind.Length > 0) {
                    self.SelectXamlModalTool("select");
                } else {
                    self.SelectXamlModalTool(capTool);
                }
            }
        };
        if (capHasFlyout) {
            btn.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
                if (self._xamlActiveTool != capTool) {
                    self._xamlToolBeforeFlyout = (self._xamlActiveTool != null && self._xamlActiveTool.Length > 0 && !self.IsCreationToolActive())
                        ? self._xamlActiveTool
                        : "select";
                }
                self._xamlFlyoutSubToolChosen = false;
                self.OpenXamlToolFlyout(capTool, btn);
                if (e != null) { e.Handled = true; }
            };
        }
        if (defaultDrawKind != null && defaultDrawKind.Length > 0) {
            btn.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                int idx = self.FindLeftStripToolIndex(capTool);
                string curKind = (idx >= 0 && idx < self._xamlToolKinds.Length) ? self._xamlToolKinds[idx] : defaultDrawKind;
                if (e != null && e.ClickCount == 1) {
                    self.BeginDragCandidate("xaml_control", "xaml", 0, "", "", curKind, e.X, e.Y);
                }
            };
        }
        this._xamlToolButtons.Push(btn);
        this._xamlToolIds.Push(capTool);
        this._xamlToolIcons.Push(iconName);
        this._xamlToolKinds.Push(defaultDrawKind == null ? "" : defaultDrawKind);
        this._xamlToolHasFlyout.Push(hasSubTools);
        return btn;
    }

    public Border MakeLeftStripDivider() {
        var sep = new Border();
        sep.Height = 1.0f;
        sep.Width = 16.0f;
        sep.Margin = new Thickness(0.0f, 3.0f, 0.0f, 3.0f);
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
        b.CornerRadius = new CornerRadius(3.0f);
        b.BorderThickness = new Thickness(0.0f);
        b.VerticalAlignment = VerticalAlignment.Center;
        b.HorizontalContentAlignment = HorizontalAlignment.Center;
        b.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(b, "Theme.Transparent");
        this.BindThemeBorder(b, "Theme.Transparent");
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
        this._xamlElQuadX = new float[0];
        this._xamlElQuadY = new float[0];
        this._xamlElDepths = new int[0];
        this._xamlElZOrders = new int[0];
        this._xamlElHitTestable = new bool[0];
        this._xamlElCanFreeMove = new bool[0];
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
        this._xamlToolIcons = new string[0];
        this._xamlToolKinds = new string[0];
        this._xamlToolHasFlyout = new bool[0];
        this._xamlOpenFlyoutToolId = "";
        this._xamlAdornerLocked = false;
        this._xamlLockedElemIds = new int[0];
        this._xamlTabPaths = new string[0];
        this._xamlTabTitles = new string[0];
        this._xamlTabActive = new bool[0];
        this._xamlTabDirty = new bool[0];
        this._xamlGalleryKeys = new string[0];
        this._xamlGalleryKinds = new string[0];
        this._xamlGalleryPreviews = new string[0];
        this._xamlGalleryElemIds = new int[0];
        this._stagingXamlCompletions = new string[0];
        this._cachedXamlDiags = new CodeDiagnosticItem[0];

        var xamlHost = new Grid();
        this._xamlHostGrid = xamlHost;
        xamlHost.SetRowDefinitions("28,34,0,*,22");
        this._xamlKeyObjectId = -1;
        this._xamlActiveGridId = -1;
        this._xamlSplitMode = 0;
        this._xamlSplitSwapped = false;
        this._xamlSplitRatio = 0.52f;
        this._xamlSplitDragging = false;
        this._xamlActiveTool = "select";
        this._xamlDrawControlKind = "Rectangle";
        this._xamlStyleDropperSourceId = -1;
        this._xaml3DBackdropOn = false;
        this._xamlCheckerGridOn = true;
        this._xamlRulersOn = true;
        this._xamlSnapGridOn = false;
        this._xamlSnapGuidesOn = true;
        this._xamlShowGridRailsOn = true;
        this._xamlAlwaysShowOutlines = false;
        this._xamlShowSpacingAdorners = true;
        this._xamlPreviewOrientationSwapped = false;
        this._xamlZoomPickActive = false;
        this._xamlDiscoveredUserControls = new string[0];
        this._xamlArtboardResizeActive = false;
        this._xamlXfDragActive = false;
        this._xamlSampleDataOn = true;
        this._xamlInlinePreviewOn = false;
        this._xamlArtboardZoom = 1.0f;
        this._xamlMmbPanActive = false;
        this._xamlRmbCandidate = false;
        this._xamlRmbDidPan = false;
        this._xamlPanX = 44.0f;
        this._xamlPanY = 44.0f;
        this._xamlPanDragActive = false;
        this._xamlPanStartMouseX = 0.0f;
        this._xamlPanStartMouseY = 0.0f;
        this._xamlPanOrigX = 0.0f;
        this._xamlPanOrigY = 0.0f;
        this._xamlResolutionLabel = "Free Stage";
        this._xamlDesignW = 800.0f;
        this._xamlDesignH = 450.0f;
        this._xamlHasExplicitDesignSize = true;
        this._xamlIsResourceDict = false;
        this._xamlDidInitialFit = false;
        this._xamlPendingRealFit = false;
        this._xamlFitOnResize = false;
        this._xamlSpaceHeld = false;
        this._xamlDragMoved = false;
        this._xamlClickSentOnDown = false;
        this._xamlDragStartScreenX = 0.0f;
        this._xamlDragStartScreenY = 0.0f;
        this._xamlActiveDocTitle = "HudWorkbench";
        this._lastMountedPreviewXaml = "";
        this._suppressXamlLiveEdit = false;
        this._xamlLiveParseOk = true;
        this._xamlLiveParseMsg = "Valid XAML";
        this._xamlInsertCategory = "Built-in";
        this._xamlDragActive = false;
        this._xamlCanvasCloneSource = -1;
        this._xamlGridAltDrag = false;
        this._xamlRubberbandActive = false;
        this._xamlDragHandle = -1;
        this._xamlHoveredElemId = -1;
        this._xamlHoveredElemTag = "";
        this._xamlDragStartLX = 0.0f;
        this._xamlDragStartLY = 0.0f;
        this._xamlDragOrigX = 0.0f;
        this._xamlDragOrigY = 0.0f;
        this._xamlDragOrigW = 0.0f;
        this._xamlDragOrigH = 0.0f;
        this._xamlDragCurDx = 0.0f;
        this._xamlDragCurDy = 0.0f;
        this._xamlLiveHasGuideX = false;
        this._xamlLiveGuideX = 0.0f;
        this._xamlLiveHasGuideY = false;
        this._xamlLiveGuideY = 0.0f;
        this._xamlHoverMouseX = -1.0f;
        this._xamlHoverMouseY = -1.0f;
        this._xamlGridSplitDragging = false;
        this._xamlGridSplitIsCol = true;
        this._xamlGridSplitTrackIdx = 0;
        this._xamlGridSplitArrIdx = 0;
        this._xamlGridSplitStartPos = 0.0f;
        this._xamlGridSplitOrigLen = 0.0f;
        this._xamlGridSplitPreviewLen = 0.0f;
        this._xamlGridTrackMenu = null;
        this._xamlFlowSlotVisible = false;
        this._xamlFlowSlotVerticalBar = false;
        this._xamlFlowSlotPos = 0.0f;
        this._xamlFlowSlotStart = 0.0f;
        this._xamlFlowSlotEnd = 0.0f;
        this._xamlAdornerAngleDeg = 0.0f;
        this._xamlAdornerPivotX = 0.5f;
        this._xamlAdornerPivotY = 0.5f;
        this._xamlRotateDragActive = false;
        this._xamlPivotDragActive = false;
        this._xamlRotateStartAngleDeg = 0.0f;
        this._xamlRotateOrigDeg = 0.0f;
        this._xamlInlineEditActive = false;
        this._xamlInlineEditElemId = -1;
        this._xamlInlineEditPropName = "Text";
        this._xamlInlineEditCommitted = false;
        this._xamlIsolationActive = false;
        this._xamlIsolationRootElemId = -1;
        this._xamlIsolationTitle = "";
        this.LastXamlCompletionCount = 0;
        this._lastXamlHoverLine = -1;
        this._lastXamlHoverCol = -1;
        this._xamlCodeHoverInfo = "";
        this._activeDesignDataPresetUi = "Default";
        this._designDataEnabledUi = true;
        this._xamlOpenFlyoutToolId = "";
        this._xamlAdornerParentTag = "";
        this._xamlLayoutLockedCueText = "";
        this._xamlArtboardRecStateLabel = "";
        this._xamlArtboardRecTimeLabel = "";

        // ====================================================================
        // 0. Multi-File XAML Document Tab Strip (Row 0, 28px)
        // ====================================================================
        this._xamlTabStripBar = new Border();
        this._xamlTabStripBar.Height = 28.0f;
        this._xamlTabStripBar.Padding = new Thickness(4.0f, 2.0f, 6.0f, 2.0f);
        this._xamlTabStripBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(this._xamlTabStripBar, "Theme.BgPanel");
        this.BindThemeBorder(this._xamlTabStripBar, "Theme.Border");
        UIElement.SetGridRow(this._xamlTabStripBar, 0);

        var xamlTabRowGrid = new Grid();
        xamlTabRowGrid.SetColumnDefinitions("*,Auto");
        xamlTabRowGrid.ColumnSpacing = 4.0f;

        var xamlTabScroll = new ScrollViewer();
        xamlTabScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
        xamlTabScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridColumn(xamlTabScroll, 0);
        ScrollViewer capXamlTabScroll = xamlTabScroll;
        this._xamlTabStripBar.MouseWheel += (object s, MouseWheelEventArgs e) => {
            if (e == null || e.Handled || capXamlTabScroll == null) { return; }
            float raw = Math.Absf(e.DeltaX) > Math.Absf(e.DeltaY) ? e.DeltaX : e.DeltaY;
            float step = Math.Absf(raw) >= 20.0f ? (raw / 120.0f) : raw;
            if (Math.Absf(step) > 0.0001f && capXamlTabScroll.ScrollableWidth > 0.5f) {
                capXamlTabScroll.ScrollToHorizontalOffset(capXamlTabScroll.HorizontalOffset - step * 48.0f);
                e.Handled = true;
            }
        };

        this.XamlTabStrip = new StackPanel();
        this.XamlTabStrip.Orientation = Orientation.Horizontal;
        this.XamlTabStrip.Spacing = 3.0f;
        this.XamlTabStrip.VerticalAlignment = VerticalAlignment.Center;
        xamlTabScroll.Content = this.XamlTabStrip;

        this._btnNewXamlTab = this.MakeCompactIconButton("add", "New XAML Document / ResourceDictionary", "Theme.Transparent", "Theme.TextSecondary", "");
        this._btnNewXamlTab.Width = 22.0f;
        this._btnNewXamlTab.Height = 22.0f;
        UIElement.SetGridColumn(this._btnNewXamlTab, 1);
        this._btnNewXamlTab.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("new_xaml", "");
        };

        xamlTabRowGrid.AddChild(xamlTabScroll);
        xamlTabRowGrid.AddChild(this._btnNewXamlTab);
        this._xamlTabStripBar.Child = xamlTabRowGrid;
        this.RebuildDefaultXamlTabPlaceholder();

        // ====================================================================
        // 1. Single Orthogonal Stage Bar (Row 1, 34px — Noesis Studio / Blend)
        //    Left: [Design | Animate] + Live  |  Center: Size/Rotate/Zoom/Preview ▾  |  Right: [Canvas | Split | XAML] + Code
        // ====================================================================
        this._xamlTopContextBar = new Border();
        this._xamlTopContextBar.Height = 34.0f;
        this._xamlTopContextBar.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this._xamlTopContextBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this._xamlTopContextBar.ClipToBounds = true;
        this.BindThemeBackground(this._xamlTopContextBar, "Theme.BgHeader");
        this.BindThemeBorder(this._xamlTopContextBar, "Theme.Border");
        UIElement.SetGridRow(this._xamlTopContextBar, 1);

        var topGrid = new Grid();
        topGrid.SetColumnDefinitions("*,Auto");
        topGrid.ColumnSpacing = 6.0f;

        var leftScroll = new ScrollViewer();
        leftScroll.ClipToBounds = true;
        leftScroll.Margin = new Thickness(0.0f);
        leftScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
        leftScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridColumn(leftScroll, 0);

        var leftFlow = new StackPanel();
        leftFlow.Orientation = Orientation.Horizontal;
        leftFlow.Spacing = 5.0f;
        leftFlow.VerticalAlignment = VerticalAlignment.Center;
        leftScroll.Content = leftFlow;

        // Segment 1: Dual-Mode [ Design | Animate ] Capsule (Noesis Studio / Blend)
        var modeWell = new Border();
        this.BindThemeBackground(modeWell, "Theme.BgDeep");
        this.BindThemeBorder(modeWell, "Theme.BorderSubtle");
        modeWell.BorderThickness = new Thickness(1.0f);
        modeWell.CornerRadius = new CornerRadius(4.5f);
        modeWell.Padding = new Thickness(2.0f);
        var modeStack = new StackPanel();
        modeStack.Orientation = Orientation.Horizontal;
        modeStack.Spacing = 2.0f;

        this._btnXamlModeDesign = this.MakeTinyButton(this.LocText("XamlModeDesign", "Design"), "Static UI Layout, Styling & Data Mode (Collapses Timeline)", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnXamlModeDesign.Height = 20.0f;
        this._btnXamlModeDesign.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnXamlModeDesign.CornerRadius = new CornerRadius(3.0f);
        this._btnXamlModeDesign.Click += (object s, RoutedEventArgs e) => { self.SetXamlWorkspaceMode("Design"); };

        this._btnXamlModeAnimate = this.MakeTinyButton(this.LocText("XamlModeAnimate", "Animate"), "Animation, Visual States & Storyboard Timeline Mode", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnXamlModeAnimate.Height = 20.0f;
        this._btnXamlModeAnimate.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnXamlModeAnimate.CornerRadius = new CornerRadius(3.0f);
        this._btnXamlModeAnimate.Click += (object s, RoutedEventArgs e) => { self.SetXamlWorkspaceMode("Animate"); };

        modeStack.AddChild(this._btnXamlModeDesign);
        modeStack.AddChild(this._btnXamlModeAnimate);
        modeWell.Child = modeStack;
        leftFlow.AddChild(modeWell);
        this.SyncXamlWorkspaceModeVisuals();

        // Breadcrumb container (hosted in the clean 22px bottom bar along the canvas edge)
        this._xamlBreadcrumbPanel = new StackPanel();
        this._xamlBreadcrumbPanel.Orientation = Orientation.Horizontal;
        this._xamlBreadcrumbPanel.Spacing = 2.0f;
        this._xamlBreadcrumbPanel.ClipToBounds = false;
        this._xamlBreadcrumbPanel.VerticalAlignment = VerticalAlignment.Center;
        var rootCrumb = new TextBlock("Root");
        rootCrumb.FontSize = 11.0f;
        rootCrumb.FontWeight = "SemiBold";
        this.BindThemeForeground(rootCrumb, "Theme.AccentHover");
        this._xamlBreadcrumbPanel.AddChild(rootCrumb);

        this._btnXamlSave = this.MakeCompactIconButton("save", "Save Active XAML & Hot-Reload Preview (Ctrl+S)", "Theme.Transparent", "Theme.Success", "");
        this._btnXamlSave.Width = 22.0f;
        this._btnXamlSave.Height = 22.0f;
        this._btnXamlSave.Visibility = Visibility.Collapsed;
        this._btnXamlSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveXaml(); };
        leftFlow.AddChild(this._btnXamlSave);

        // Segment 1.5: Interactive Live Preview Capsule (No overlap, distinct from Canvas/Split/XAML!)
        var modeDivider = this.MakeToolbarSeparator();
        leftFlow.AddChild(modeDivider);

        this._btnXamlPreviewToggle = this.MakeTinyButton("", "Preview this page inline. Esc goes to the game; F5 or Shift+Esc returns to editing.", "Theme.Transparent", "Theme.TextSecondary", "");
        this._btnXamlPreviewToggle.Height = 22.0f;
        this._btnXamlPreviewToggle.Padding = new Thickness(0.0f);
        this._btnXamlPreviewToggle.CornerRadius = new CornerRadius(3.5f);
        this._btnXamlPreviewToggle.BorderThickness = new Thickness(0.0f);
        this._btnXamlPreviewToggle.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        this._btnXamlPreviewToggle.VerticalContentAlignment = VerticalAlignment.Stretch;
        this.BindThemeBackground(this._btnXamlPreviewToggle, "Theme.Transparent");
        this.BindThemeBorder(this._btnXamlPreviewToggle, "Theme.Transparent");

        this._xamlPreviewToggleTrack = new Border();
        this._xamlPreviewToggleTrack.Height = 22.0f;
        this._xamlPreviewToggleTrack.CornerRadius = new CornerRadius(3.5f);
        this._xamlPreviewToggleTrack.BorderThickness = new Thickness(1.0f);
        this._xamlPreviewToggleTrack.Padding = new Thickness(6.0f, 1.0f, 7.0f, 1.0f);
        this._xamlPreviewToggleTrack.VerticalAlignment = VerticalAlignment.Center;
        this._xamlPreviewToggleTrack.IsHitTestVisible = false;

        var toggleRow = new StackPanel();
        toggleRow.Orientation = Orientation.Horizontal;
        toggleRow.Spacing = 5.0f;
        toggleRow.VerticalAlignment = VerticalAlignment.Center;
        toggleRow.IsHitTestVisible = false;

        this._xamlPreviewToggleKnob = new Border();
        this._xamlPreviewToggleKnob.Width = 7.5f;
        this._xamlPreviewToggleKnob.Height = 7.5f;
        this._xamlPreviewToggleKnob.CornerRadius = new CornerRadius(4.0f);
        this._xamlPreviewToggleKnob.BorderThickness = new Thickness(1.0f);
        this._xamlPreviewToggleKnob.VerticalAlignment = VerticalAlignment.Center;

        this._xamlPreviewToggleLbl = new TextBlock("Live");
        this._xamlPreviewToggleLbl.FontSize = 11.0f;
        this._xamlPreviewToggleLbl.FontWeight = "Medium";
        this._xamlPreviewToggleLbl.VerticalAlignment = VerticalAlignment.Center;

        toggleRow.AddChild(this._xamlPreviewToggleKnob);
        toggleRow.AddChild(this._xamlPreviewToggleLbl);
        this._xamlPreviewToggleTrack.Child = toggleRow;
        this._btnXamlPreviewToggle.SetContent(this._xamlPreviewToggleTrack);
        this.MarkButtonLocalChrome(this._btnXamlPreviewToggle);
        this.SyncXamlPreviewToggleVisual();
        this._btnXamlPreviewToggle.Click += (object s, RoutedEventArgs e) => {
            self.RequestXamlInlinePreviewMode(!self._xamlInlinePreviewOn, false);
        };
        leftFlow.AddChild(this._btnXamlPreviewToggle);

        this._btnXamlPreviewReload = this.MakeTopBarIconBtn("refresh", "Hot-Reload Interactive Preview", "", -1);
        this._btnXamlPreviewReload.Visibility = Visibility.Collapsed;
        this._btnXamlPreviewReload.Click += (object s, RoutedEventArgs e) => {
            self.RequestXamlInlinePreviewMode(true, true);
        };
        leftFlow.AddChild(this._btnXamlPreviewReload);
        this._btnInlineXamlLiveTree = this.MakeLiveXamlTreeButton("inline");
        this._btnInlineXamlLiveTree.Visibility = Visibility.Collapsed;
        leftFlow.AddChild(this._btnInlineXamlLiveTree);

        // Segment 2: Stage Preset & Zoom Capsule (Compact so 870px stage never clips)
        this._xamlArtboardEnvGroup = new StackPanel();
        this._xamlArtboardEnvGroup.Orientation = Orientation.Horizontal;
        this._xamlArtboardEnvGroup.Spacing = 3.0f;
        this._xamlArtboardEnvGroup.VerticalAlignment = VerticalAlignment.Center;

        this._btnXamlResPreset = this.MakeDropdownButton("Free", "Stage Viewport Preset", "Theme.BgInput", "Theme.TextSecondary");
        this._btnXamlResPreset.Height = 22.0f;
        this._btnXamlResPreset.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
        this._btnXamlResPreset.MarkLocalProperty("Padding");
        var resMenu = new ContextMenu();
        this.PrepareCleanContextMenu(resMenu);
        var resOpts = new string[0];
        resOpts.Push("Free Stage");
        resOpts.Push("800x450");
        resOpts.Push("1280x720");
        resOpts.Push("1920x1080");
        resOpts.Push("800x480");
        resOpts.Push("1920x1200");
        resOpts.Push("1080x1920");
        resOpts.Push("2560x1080");
        resOpts.Push("TV Safe 90%");
        for (int ri = 0; ri < resOpts.Length; ri += 1) {
            string capRes = resOpts[ri];
            var mi = this.MakeStudioMenuItem("split_ui", capRes, "", false, false, "Theme.TextMuted");
            mi.Click += (object s, RoutedEventArgs e) => {
                self._xamlResolutionLabel = capRes;
                self._xamlPreviewOrientationSwapped = false;
                self.SyncXamlViewportPresetLabel();
                self.ApplyXamlStageConstraints();
                self.DispatchCommand("xaml_refresh_bounds", "");
                if (capRes != "Free Stage" && capRes != "TV Safe 90%") {
                    self.FitXamlArtboardToView();
                } else if (self.XamlAdornerCanvas != null) {
                    self.XamlAdornerCanvas.InvalidateDraw();
                }
            };
            resMenu.AddItem(mi);
        }
        resMenu.AddItem(this.MakeStudioMenuSeparator());
        var swapOrientation = this.MakeStudioMenuItem("fit_view", "Swap Preview Width and Height", "", false, false, "Theme.TextSecondary");
        swapOrientation.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlPreviewOrientation(); };
        resMenu.AddItem(swapOrientation);
        this._btnXamlResPreset.ContextMenu = resMenu;
        this._btnXamlResPreset.Click += (object s, RoutedEventArgs e) => {
            if (resMenu.IsOpen) {
                resMenu.IsOpen = false;
                return;
            }
            self._btnXamlResPreset.SetToolTip("");
            resMenu.PlacementTarget = self._btnXamlResPreset;
            resMenu.IsOpen = true;
        };

        this._btnXamlZoom = this.MakeDropdownButton("100%", "Artboard Zoom (Ctrl+Wheel / Pinch / Ctrl+0; MMB/RMB Drag or Scroll to Pan)", "Theme.BgInput", "Theme.TextSecondary");
        this._btnXamlZoom.Height = 22.0f;
        this._btnXamlZoom.MinWidth = 58.0f;
        this._btnXamlZoom.Padding = new Thickness(7.0f, 1.0f, 6.0f, 1.0f);
        this._btnXamlZoom.MarkLocalProperty("Padding");
        var zoomBtnContent = new StackPanel();
        zoomBtnContent.Orientation = Orientation.Horizontal;
        zoomBtnContent.Spacing = 4.0f;
        zoomBtnContent.VerticalAlignment = VerticalAlignment.Center;
        zoomBtnContent.IsHitTestVisible = false;
        this._xamlZoomLabelText = new TextBlock("100%");
        this._xamlZoomLabelText.FontSize = 11.5f;
        this._xamlZoomLabelText.MinWidth = 34.0f;
        this._xamlZoomLabelText.TextAlignment = TextAlignment.Right;
        this._xamlZoomLabelText.VerticalAlignment = VerticalAlignment.Center;
        this._xamlZoomLabelText.IsHitTestVisible = false;
        this.BindThemeForeground(this._xamlZoomLabelText, "Theme.TextSecondary");
        Path zoomChev = this.MakeVectorIcon("chevron_down", 8.5f, "Theme.TextMuted");
        zoomChev.VerticalAlignment = VerticalAlignment.Center;
        zoomBtnContent.AddChild(this._xamlZoomLabelText);
        zoomBtnContent.AddChild(zoomChev);
        this._btnXamlZoom.SetContent(zoomBtnContent);
        var zoomMenu = new ContextMenu();
        this.PrepareCleanContextMenu(zoomMenu);
        var zLevels = new float[0];
        zLevels.Push(0.35f); zLevels.Push(0.50f); zLevels.Push(0.75f); zLevels.Push(1.00f); zLevels.Push(1.25f); zLevels.Push(1.50f); zLevels.Push(2.00f);
        var zLabels = new string[0];
        zLabels.Push("35%"); zLabels.Push("50%"); zLabels.Push("75%"); zLabels.Push("100% (Reset)"); zLabels.Push("125%"); zLabels.Push("150%"); zLabels.Push("200%");
        for (int zi = 0; zi < zLevels.Length; zi += 1) {
            float capZ = zLevels[zi];
            var zmi = this.MakeStudioMenuItem("search", zLabels[zi], Math.Absf(capZ - 1.0f) < 0.01f ? "Ctrl+0" : "", false, false, "Theme.TextSecondary");
            zmi.Click += (object s, RoutedEventArgs e) => {
                if (Math.Absf(capZ - 1.0f) < 0.01f) {
                    self._xamlPanX = 44.0f;
                    self._xamlPanY = 44.0f;
                    self.SetXamlArtboardZoom(1.0f);
                } else {
                    self.ZoomXamlArtboardAroundCenter(capZ);
                }
            };
            zoomMenu.AddItem(zmi);
        }
        zoomMenu.AddItem(this.MakeStudioMenuSeparator());
        var zmiFit = this.MakeStudioMenuItem("fit_view", "Fit to View", "Ctrl+1", false, false, "Theme.AccentHover");
        zmiFit.Click += (object s, RoutedEventArgs e) => {
            self.FitXamlArtboardToView();
        };
        zoomMenu.AddItem(zmiFit);
        var fitSelection = this.MakeStudioMenuItem("fit_view", "Fit Selection", "F", false, false, "Theme.TextSecondary");
        fitSelection.Click += (object s, RoutedEventArgs e) => { self.FitXamlSelectionToView(); };
        zoomMenu.AddItem(fitSelection);
        this._btnXamlZoom.ContextMenu = zoomMenu;
        this._btnXamlZoom.Click += (object s, RoutedEventArgs e) => {
            if (zoomMenu.IsOpen) {
                zoomMenu.IsOpen = false;
                return;
            }
            self._btnXamlZoom.SetToolTip("");
            zoomMenu.PlacementTarget = self._btnXamlZoom;
            zoomMenu.IsOpen = true;
        };

        this._btnXamlFit = this.MakeTopBarIconBtn("fit_view", "Fit Stage and keep it fitted while the workspace resizes (Ctrl+1)", "", -1);
        this._btnXamlFit.Height = 22.0f;
        this._btnXamlFit.Width = 22.0f;
        this.ApplyFlatIconToggleVisual(this._btnXamlFit, "fit_view", false, 12.5f);
        this._btnXamlFit.Click += (object s, RoutedEventArgs e) => {
            self.FitXamlArtboardToView();
        };

        // Compact View & Snapping Dropdown (vector icon button + vector icons & checkmarks!)
        this._btnXamlViewMenu = this.MakeIconDropdownButton("eye", "View", "Canvas Overlays & Snapping Options (Grid, Rulers, 3D Backdrop, Guides, Snap)", "Theme.BgInput", "Theme.TextSecondary", "Theme.TextSecondary");
        this._btnXamlViewMenu.Height = 22.0f;
        this._btnXamlViewMenu.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
        this._btnXamlViewMenu.MarkLocalProperty("Padding");
        this._btnXamlViewMenu.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlViewOptionsMenu != null && self._xamlViewOptionsMenu.IsOpen &&
                self.IsSameElement(self._xamlViewOptionsMenu.PlacementTarget, self._btnXamlViewMenu)) {
                self._xamlViewOptionsMenu.IsOpen = false;
                return;
            }
            if (self._xamlViewOptionsMenu != null) {
                self._xamlViewOptionsMenu.IsOpen = false;
                self._xamlViewOptionsMenu.DisposeSubtree();
                self._xamlViewOptionsMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);

            var miChk = self.MakeStudioMenuItem("checkerboard", "Canvas Dot-Grid Backdrop", "", true, self._xamlCheckerGridOn, self._xamlCheckerGridOn ? "Theme.AccentHover" : "Theme.TextMuted");
            miChk.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlCheckerGridOn = !self._xamlCheckerGridOn;
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
            };
            cm.AddItem(miChk);

            var miRul = self.MakeStudioMenuItem("ruler", "Pixel Rulers & Crosshair", "", true, self._xamlRulersOn, self._xamlRulersOn ? "Theme.AccentHover" : "Theme.TextMuted");
            miRul.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlRulersOn = !self._xamlRulersOn;
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
            };
            cm.AddItem(miRul);

            var mi3d = self.MakeStudioMenuItem("backdrop_3d", "3D Scene Backdrop Overlay", "", true, self._xaml3DBackdropOn, self._xaml3DBackdropOn ? "Theme.AccentHover" : "Theme.TextMuted");
            mi3d.Click += (object s2, RoutedEventArgs e2) => {
                self.SetXaml3DBackdrop(!self._xaml3DBackdropOn);
            };
            cm.AddItem(mi3d);

            cm.AddItem(self.MakeStudioMenuSeparator());

            var miGuides = self.MakeStudioMenuItem("align_snap", "Smart Alignment Guides", "", true, self._xamlSnapGuidesOn, self._xamlSnapGuidesOn ? "Theme.AccentHover" : "Theme.TextMuted");
            miGuides.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlSnapGuidesOn = !self._xamlSnapGuidesOn;
                self.DispatchCommand("xaml_toggle_alignment_guides", "");
            };
            cm.AddItem(miGuides);

            var miSnap = self.MakeStudioMenuItem("snap", "8px Layout Grid Snap", "", true, self._xamlSnapGridOn, self._xamlSnapGridOn ? "Theme.AccentHover" : "Theme.TextMuted");
            miSnap.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlSnapGridOn = !self._xamlSnapGridOn;
                string stepStr = self._xamlSnapGridOn ? "8" : "1";
                self.DispatchCommand("xaml_set_grid_snap", self.EncodePayloadPair("extra.gridStep", stepStr));
                if (self._btnXamlGridSnap != null) {
                    self.ApplyFlatIconToggleVisual(self._btnXamlGridSnap, "grid", self._xamlSnapGridOn, 12.0f);
                }
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
            };
            cm.AddItem(miSnap);

            var miRails = self.MakeStudioMenuItem("layout_grid", "Grid Row/Column Track Rails", "", true, self._xamlShowGridRailsOn, self._xamlShowGridRailsOn ? "Theme.AccentHover" : "Theme.TextMuted");
            miRails.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlShowGridRailsOn = !self._xamlShowGridRailsOn;
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
            };
            cm.AddItem(miRails);

            var miOutlines = self.MakeStudioMenuItem("gizmo_rect", "Always Show All Element Outlines", "", true, self._xamlAlwaysShowOutlines, self._xamlAlwaysShowOutlines ? "Theme.AccentHover" : "Theme.TextMuted");
            miOutlines.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlAlwaysShowOutlines = !self._xamlAlwaysShowOutlines;
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
            };
            cm.AddItem(miOutlines);
            var spacing = self.MakeStudioMenuItem("gizmo_rect", "Margin / Padding Adorners", "Ctrl+Shift+M", true,
                self._xamlShowSpacingAdorners, self._xamlShowSpacingAdorners ? "Theme.AccentHover" : "Theme.TextMuted");
            spacing.Click += (object s2, RoutedEventArgs e2) => { self.ToggleXamlSpacingAdorners(); };
            cm.AddItem(spacing);
            self.AppendXamlRenderDiagnosticsMenu(cm);

            self._xamlViewOptionsMenu = cm;
            cm.PlacementTarget = self._btnXamlViewMenu;
            cm.IsOpen = true;
        };

        this._btnXamlGridSnap = this.MakeTopBarIconBtn("grid", "Toggle 8px Layout Grid Snap", "", -1);
        this._btnXamlGridSnap.Height = 20.0f;
        this._btnXamlGridSnap.Width = 22.0f;
        this.ApplyFlatIconToggleVisual(this._btnXamlGridSnap, "grid", this._xamlSnapGridOn, 12.0f);
        this._btnXamlGridSnap.Click += (object s, RoutedEventArgs e) => {
            self._xamlSnapGridOn = !self._xamlSnapGridOn;
            string stepStr = self._xamlSnapGridOn ? "8" : "1";
            self.DispatchCommand("xaml_set_grid_snap", self.EncodePayloadPair("extra.gridStep", stepStr));
            self.ApplyFlatIconToggleVisual(self._btnXamlGridSnap, "grid", self._xamlSnapGridOn, 12.0f);
            if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
        };

        this._btnXamlPreviewEnvMenu = this.MakeIconDropdownButton("eye", this.LocText("BtnPreviewEnv", "Preview"), "Preview Environment (Design Data Preset, Theme, Locale, RTL, 3D Backdrop, Overlays & Snap)", "Theme.BgInput", "Theme.TextSecondary", "Theme.TextSecondary");
        this._btnXamlPreviewEnvMenu.Height = 22.0f;
        this._btnXamlPreviewEnvMenu.Padding = new Thickness(6.0f, 1.0f, 5.0f, 1.0f);
        this._btnXamlPreviewEnvMenu.MarkLocalProperty("Padding");
        this._btnXamlPreviewEnvMenu.Click += (object s, RoutedEventArgs e) => {
            self.OpenXamlPreviewEnvironmentMenu(self._btnXamlPreviewEnvMenu);
        };

        this._xamlArtboardEnvGroup.AddChild(this.MakeToolbarSeparator());
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlResPreset);
        this._btnXamlSwapOrientation = this.MakeCompactIconButton("rotate", "Swap Preview Portrait / Landscape Orientation", "Theme.Transparent", "Theme.TextSecondary", "");
        this._btnXamlSwapOrientation.Width = 22.0f;
        this._btnXamlSwapOrientation.Height = 22.0f;
        this._btnXamlSwapOrientation.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlPreviewOrientation(); };
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlSwapOrientation);
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlZoom);
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlFit);
        this._xamlArtboardEnvGroup.AddChild(this._btnXamlPreviewEnvMenu);
        leftFlow.AddChild(this._xamlArtboardEnvGroup);

        // Segment 3: Compact Align & VSM Controls (hosted inside Row 2 contextual bar so Row 1 never clips!)
        this._xamlSnapAlignGroup = new StackPanel();
        this._xamlSnapAlignGroup.Orientation = Orientation.Horizontal;
        this._xamlSnapAlignGroup.Spacing = 3.0f;
        this._xamlSnapAlignGroup.VerticalAlignment = VerticalAlignment.Center;

        this._btnXamlAlignMenu = this.MakeIconDropdownButton("align_left", "", "Align & Distribute Selected Elements", "Theme.BgInput", "Theme.TextSecondary", "Theme.TextSecondary");
        this._btnXamlAlignMenu.Height = 20.0f;
        this._btnXamlAlignMenu.Padding = new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
        this._btnXamlAlignMenu.MarkLocalProperty("Padding");
        this._btnXamlAlignMenu.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlAlignOptionsMenu != null && self._xamlAlignOptionsMenu.IsOpen &&
                self.IsSameElement(self._xamlAlignOptionsMenu.PlacementTarget, self._btnXamlAlignMenu)) {
                self._xamlAlignOptionsMenu.IsOpen = false;
                return;
            }
            if (self._xamlAlignOptionsMenu != null) {
                self._xamlAlignOptionsMenu.IsOpen = false;
                self._xamlAlignOptionsMenu.DisposeSubtree();
                self._xamlAlignOptionsMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            var aLabels = new string[0];
            aLabels.Push("Align Left");
            aLabels.Push("Align Horizontal Center");
            aLabels.Push("Align Right");
            aLabels.Push("Align Top");
            aLabels.Push("Align Vertical Center");
            aLabels.Push("Align Bottom");
            var aIcons = new string[0];
            aIcons.Push("align_left");
            aIcons.Push("align_center_h");
            aIcons.Push("align_right");
            aIcons.Push("align_top");
            aIcons.Push("align_center_v");
            aIcons.Push("align_bottom");
            for (int ai = 0; ai < aLabels.Length; ai += 1) {
                if (ai == 3) { cm.AddItem(self.MakeStudioMenuSeparator()); }
                int capAi = ai;
                var mi = self.MakeStudioMenuItem(aIcons[ai], aLabels[ai], "", false, false, "Theme.TextSecondary");
                mi.Click += (object s2, RoutedEventArgs e2) => {
                    self.DispatchCommand("xaml_align_selected", self.EncodePayloadPair("extra.alignMode", EditorMath.IntToStr(capAi)));
                };
                cm.AddItem(mi);
            }
            cm.AddItem(self.MakeStudioMenuSeparator());
            var miDistH = self.MakeStudioMenuItem("dist_h", "Distribute Horizontally", ">=3", false, false, "Theme.TextSecondary");
            miDistH.Click += (object s2, RoutedEventArgs e2) => {
                self.DispatchCommand("xaml_distribute_selected", self.EncodePayloadPair("extra.horizontal", "1"));
            };
            cm.AddItem(miDistH);
            var miDistV = self.MakeStudioMenuItem("dist_v", "Distribute Vertically", ">=3", false, false, "Theme.TextSecondary");
            miDistV.Click += (object s2, RoutedEventArgs e2) => {
                self.DispatchCommand("xaml_distribute_selected", self.EncodePayloadPair("extra.horizontal", "0"));
            };
            cm.AddItem(miDistV);

            self._xamlAlignOptionsMenu = cm;
            cm.PlacementTarget = self._btnXamlAlignMenu;
            cm.IsOpen = true;
        };
        this._btnXamlVsmTimeline = this.MakeCompactIconButton("autokey", "Visual States (VSM) & Storyboard Timeline", "Theme.BgInput", "Theme.BadgeXaml", "");
        this._btnXamlVsmTimeline.Width = 22.0f;
        this._btnXamlVsmTimeline.Height = 20.0f;
        this._btnXamlVsmTimeline.Click += (object s, RoutedEventArgs e) => {
            if (self.MainDock != null) {
                self.MainDock.ActivatePane("animation");
            }
        };
        this._xamlSnapAlignGroup.AddChild(this._btnXamlGridSnap);
        this._xamlSnapAlignGroup.AddChild(this._btnXamlVsmTimeline);

        // Segment 4 (Row 1 Right — Compact & Never Overflows): [Canvas | Split | XAML] | [Split .rs]
        var rightWrap = new StackPanel();
        rightWrap.Orientation = Orientation.Horizontal;
        rightWrap.Spacing = 4.0f;
        rightWrap.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightWrap, 1);

        var splitPillWrap = new Border();
        this.BindThemeBackground(splitPillWrap, "Theme.BgDeep");
        this.BindThemeBorder(splitPillWrap, "Theme.BorderSubtle");
        splitPillWrap.BorderThickness = new Thickness(1.0f);
        splitPillWrap.CornerRadius = new CornerRadius(4.5f);
        splitPillWrap.Padding = new Thickness(2.0f);
        var splitPillStack = new StackPanel();
        splitPillStack.Orientation = Orientation.Horizontal;
        splitPillStack.Spacing = 2.0f;
        this._btnXamlPillDesign = this.MakeTinyButton(this.LocText("ModeCanvas", "Canvas"), "Artboard Canvas Only (Alt+1)", "Theme.BgToggleActive", "Theme.TextPrimary", "");
        this._btnXamlPillDesign.Height = 20.0f;
        this._btnXamlPillDesign.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this.StyleRestrainedTogglePill(this._btnXamlPillDesign, true, true);
        this._btnXamlPillDesign.Click += (object s, RoutedEventArgs e) => { self.SetXamlSplitViewMode(0); };
        this._btnXamlPillSplit = this.MakeDropdownButton("Split", "Split Canvas + XAML (Click again for Vertical / Horizontal / Swap)", "Theme.Transparent", "Theme.TextMuted");
        this._btnXamlPillSplit.Height = 20.0f;
        this._btnXamlPillSplit.Padding = new Thickness(6.0f, 0.0f, 5.0f, 0.0f);
        this.StyleRestrainedTogglePill(this._btnXamlPillSplit, false, true);
        this._btnXamlPillSplit.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlSplitMode == 1 || self._xamlSplitMode == 2) {
                self.OpenXamlSplitChoiceMenu(self._btnXamlPillSplit);
            } else {
                self.SetXamlSplitViewMode(1);
            }
        };
        this._btnXamlPillCode = this.MakeTinyButton("XAML", "XAML Markup Only (Alt+4)", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnXamlPillCode.Height = 20.0f;
        this._btnXamlPillCode.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this.StyleRestrainedTogglePill(this._btnXamlPillCode, false, true);
        this._btnXamlPillCode.Click += (object s, RoutedEventArgs e) => { self.SetXamlSplitViewMode(3); };
        splitPillStack.AddChild(this._btnXamlPillDesign);
        splitPillStack.AddChild(this._btnXamlPillSplit);
        splitPillStack.AddChild(this._btnXamlPillCode);
        splitPillWrap.Child = splitPillStack;
        rightWrap.AddChild(splitPillWrap);

        // Kept non-null & hidden for backward compatibility; split choices folded into _btnXamlPillSplit
        this._btnXamlSplitMenu = this.MakeIconDropdownButton("split_v", "Split V", "Switch Designer / XAML Split Layout & Swap Panes (Alt+1..4)", "Theme.BgInput", "Theme.AccentHover", "Theme.TextSecondary");
        this._btnXamlSplitMenu.Height = 22.0f;
        this._btnXamlSplitMenu.Visibility = Visibility.Collapsed;
        this._btnXamlSplitMenu.Click += (object s, RoutedEventArgs e) => {
            self.OpenXamlSplitChoiceMenu(self._btnXamlSplitMenu);
        };
        rightWrap.AddChild(this._btnXamlSplitMenu);

        rightWrap.AddChild(this.MakeToolbarSeparator());

        this._btnXamlSplitScript = this.MakeTinyButton(this.LocText("BtnSplitRs", "Split .rs"), "Toggle Companion .rs Script Split", "Theme.BgInput", "Theme.TextSecondary", "toggle_split_rs");
        this._btnXamlSplitScript.Height = 22.0f;
        this._btnXamlSplitScript.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
        this._btnXamlSplitScript.MarkLocalProperty("Padding");
        this.SetDualIconButtonContent(this._btnXamlSplitScript, "script_rs", "BtnSplitRs", "Split .rs", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        rightWrap.AddChild(this._btnXamlSplitScript);

        topGrid.AddChild(leftScroll);
        topGrid.AddChild(rightWrap);
        this._xamlTopContextBar.Child = topGrid;

        // ====================================================================
        // 1.5 Contextual Tool Options & Stage Preview Bar (Row 2, 26px)
        //     Separates active tool options & design preview environment (Data/Theme/Locale/RTL/Backdrop)
        //     from Row 1 so 1440px screens never clip breadcrumbs or zoom controls.
        // ====================================================================
        this._xamlIsolationBanner = new Border();
        this._xamlIsolationBanner.Visibility = Visibility.Collapsed;
        this._xamlIsolationLabel = new TextBlock("Scope: ControlTemplate");
        this._btnXamlExitScope = new Button();

        this._xamlContextSubBar = new Border();
        this._xamlContextSubBar.Height = 0.0f;
        this._xamlContextSubBar.Visibility = Visibility.Collapsed;
        this._xamlContextSubBar.ClipToBounds = true;
        UIElement.SetGridRow(this._xamlContextSubBar, 2);

        // Local Stage overlay: selected object actions stay by the selection;
        // breadcrumbs and the footer remain available without overlapping it.
        this._xamlFloatingContextBar = new Border();
        this._xamlFloatingContextBar.VerticalAlignment = VerticalAlignment.Top;
        this._xamlFloatingContextBar.HorizontalAlignment = HorizontalAlignment.Left;
        this._xamlFloatingContextBar.SizeChanged += (object s, SizeChangedEventArgs e) => { self.SyncXamlSelectionActionsPosition(); };
        this._xamlFloatingContextBar.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
        this._xamlFloatingContextBar.CornerRadius = new CornerRadius(4.0f);
        this._xamlFloatingContextBar.BorderThickness = new Thickness(1.0f);
        this._xamlFloatingContextBar.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(this._xamlFloatingContextBar, "Theme.BgCard");
        this.BindThemeBorder(this._xamlFloatingContextBar, "Theme.BorderSubtle");

        var floatRow = new StackPanel();
        floatRow.Orientation = Orientation.Horizontal;
        floatRow.Spacing = 4.0f;
        floatRow.VerticalAlignment = VerticalAlignment.Center;
        this._xamlContextToolSlot = new StackPanel();
        this._xamlContextToolSlot.Orientation = Orientation.Horizontal;
        this._xamlContextToolSlot.Spacing = 4.0f;
        this._xamlContextToolSlot.VerticalAlignment = VerticalAlignment.Center;
        floatRow.AddChild(this._xamlContextToolSlot);
        floatRow.AddChild(this.MakeToolbarSeparator());
        floatRow.AddChild(this._btnXamlAlignMenu);
        this._xamlFloatingContextBar.Child = floatRow;

        // Floating Artboard Recording Banner (Blend / Noesis recording cue with 1-click Done exit)
        this._xamlFloatingRecBanner = new Border();
        this._xamlFloatingRecBanner.HorizontalAlignment = HorizontalAlignment.Center;
        this._xamlFloatingRecBanner.VerticalAlignment = VerticalAlignment.Top;
        this._xamlFloatingRecBanner.Margin = new Thickness(0.0f, 8.0f, 0.0f, 0.0f);
        this._xamlFloatingRecBanner.Padding = new Thickness(10.0f, 4.0f, 6.0f, 4.0f);
        this._xamlFloatingRecBanner.CornerRadius = new CornerRadius(12.0f);
        this._xamlFloatingRecBanner.BorderThickness = new Thickness(1.0f);
        this._xamlFloatingRecBanner.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(this._xamlFloatingRecBanner, "Theme.RecBannerBg");
        this.BindThemeBorder(this._xamlFloatingRecBanner, "Theme.Danger");

        var floatRecRow = new StackPanel();
        floatRecRow.Orientation = Orientation.Horizontal;
        floatRecRow.Spacing = 7.0f;
        floatRecRow.VerticalAlignment = VerticalAlignment.Center;
        Path floatRecDot = this.MakeVectorIcon("record_dot", 8.5f, "Theme.Danger");
        floatRecDot.VerticalAlignment = VerticalAlignment.Center;
        this._xamlFloatingRecText = new TextBlock("Recording: Intro · 0.00s");
        this._xamlFloatingRecText.FontSize = 11.5f;
        this._xamlFloatingRecText.FontWeight = "SemiBold";
        this._xamlFloatingRecText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._xamlFloatingRecText, "Theme.TextPrimary");
        var btnFloatRecDone = this.MakeTinyButton(this.LocText("BtnDone", "Done"), "Exit Recording and Return to Safe Preview", "Theme.Danger", "Theme.TextOnAccent", "");
        btnFloatRecDone.Name = "XamlAnimationDone";
        btnFloatRecDone.Height = 20.0f;
        btnFloatRecDone.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        btnFloatRecDone.CornerRadius = new CornerRadius(9.0f);
        btnFloatRecDone.Click += (object s, RoutedEventArgs e) => { self.SetXamlVsmRecording(false); };
        floatRecRow.AddChild(floatRecDot);
        floatRecRow.AddChild(this._xamlFloatingRecText);
        floatRecRow.AddChild(btnFloatRecDone);
        this._xamlFloatingRecBanner.Child = floatRecRow;

        var subGrid = new Grid();
        subGrid.SetColumnDefinitions("*,Auto");
        subGrid.ColumnSpacing = 6.0f;

        this._xamlContextEnvSlot = new StackPanel();
        this._xamlContextEnvSlot.Orientation = Orientation.Horizontal;
        this._xamlContextEnvSlot.Spacing = 3.0f;
        this._xamlContextEnvSlot.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._xamlContextEnvSlot, 1);

        this._btnXamlBackdropPill = this.MakeCompactIconButton("scene", "Toggle 3D/2D Scene Live Backdrop Overlay", "Theme.BgInput", "Theme.AccentHover", "");
        this._btnXamlBackdropPill.Width = 24.0f;
        this._btnXamlBackdropPill.Height = 20.0f;
        this._btnXamlBackdropPill.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.enabled", self._liveBackdropEnabled ? "0" : "1");
            self.DispatchCommand("toggle_live_backdrop", enc);
        };
        this._xamlContextEnvSlot.AddChild(this._btnXamlBackdropPill);

        this._btnXamlDesignDataPreset = this.MakeDropdownButton("Data: Default", "Switch Non-Destructive Design Data Preset", "Theme.BgInput", "Theme.TextSecondary");
        this._btnXamlDesignDataPreset.Height = 20.0f;
        this._btnXamlDesignDataPreset.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._btnXamlDesignDataPreset.MarkLocalProperty("Padding");
        this._btnXamlDesignDataPreset.Click += (object s, RoutedEventArgs e) => {
            self.OpenDesignDataPresetMenu(self._btnXamlDesignDataPreset);
        };
        this._xamlContextEnvSlot.AddChild(this._btnXamlDesignDataPreset);

        this._btnXamlThemePreset = this.MakeIconDropdownButton("material", "", "Preview Theme ResourceDictionary Skin on Artboard (Non-Destructive)", "Theme.BgInput", "Theme.Purple", "Theme.TextSecondary");
        this._btnXamlThemePreset.Height = 20.0f;
        this._btnXamlThemePreset.Padding = new Thickness(5.0f, 0.0f, 4.0f, 0.0f);
        this._btnXamlThemePreset.MarkLocalProperty("Padding");
        this._btnXamlThemePreset.Click += (object s, RoutedEventArgs e) => {
            self.OpenXamlThemePreviewMenu(self._btnXamlThemePreset);
        };
        this._xamlContextEnvSlot.AddChild(this._btnXamlThemePreset);
        this.AddXamlLocalePreviewControls(this._xamlContextEnvSlot);
        if (this._btnXamlLocalePreview != null) { this._btnXamlLocalePreview.Height = 20.0f; }
        if (this._btnXamlRtlPreview != null) { this._btnXamlRtlPreview.Height = 20.0f; }

        subGrid.AddChild(this._xamlContextEnvSlot);
        this._xamlContextSubBar.Child = subGrid;

        // ====================================================================
        // 2. Left 36px Modal Tool Strip + Split Artboard / Code Workspace
        // ====================================================================
        var bodyRow = new Grid();
        bodyRow.SetColumnDefinitions("Auto,*");
        UIElement.SetGridRow(bodyRow, 3);

        this._xamlLeftToolStrip = new Border();
        this._xamlLeftToolStrip.Width = 36.0f;
        this._xamlLeftToolStrip.Padding = new Thickness(3.0f, 4.0f, 3.0f, 4.0f);
        this._xamlLeftToolStrip.BorderThickness = new Thickness(0.0f, 0.0f, 1.0f, 0.0f);
        this.BindThemeBackground(this._xamlLeftToolStrip, "Theme.BgHeader");
        this.BindThemeBorder(this._xamlLeftToolStrip, "Theme.Border");
        UIElement.SetGridColumn(this._xamlLeftToolStrip, 0);

        var stripDockGrid = new Grid();
        stripDockGrid.SetRowDefinitions("*,Auto");

        var toolScroll = new ScrollViewer();
        toolScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        toolScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Hidden;
        UIElement.SetGridRow(toolScroll, 0);
        this._xamlLeftToolScroll = toolScroll;

        var toolCol = new StackPanel();
        toolCol.Orientation = Orientation.Vertical;
        toolCol.Spacing = 2.0f;
        toolCol.HorizontalAlignment = HorizontalAlignment.Center;

        // Streamlined 7-Group Core Tool Strip (Noesis Studio / Blend / Figma)
        // Group 1: Selection & Transform (3D Move folded under Transform flyout; hotkeys V/A/E still work)
        toolCol.AddChild(this.MakeLeftStripToolButton("select", "", "cursor_select", "Layout Selection (V) — Select, Move, Resize & Edge Pins", false));
        toolCol.AddChild(this.MakeLeftStripToolButton("direct", "", "cursor_direct", "Direct Selection / Path Vertices (A) — Pierce Containers & Edit Bézier Handles", false));
        toolCol.AddChild(this.MakeLeftStripToolButton("transform", "Transform2D", "gizmo_rect", "Transform 2D / 3D (E) — RenderTransform or 3D Move (Click again / Right-click for 3D Move)", true));
        toolCol.AddChild(this.MakeLeftStripDivider());

        // Group 2: Draw, Containers, Controls, Text & Media (Pen P & Gradient D folded under Shapes flyout + hotkeys)
        toolCol.AddChild(this.MakeLeftStripToolButton("shape", "Rectangle", "shape_rect", "Shapes, Pen & Gradient (R/O/L/P/D) — Rectangle / Ellipse / Line / Pen / Gradient", true));
        toolCol.AddChild(this.MakeLeftStripToolButton("panel", "Grid", "layout_grid", "Layout Containers (G) — Grid / Border / StackPanel / Canvas / WrapPanel / DockPanel / UniformGrid / Viewbox / ScrollViewer", true));
        this._btnXamlAddButton = this.MakeLeftStripToolButton("button", "Button", "widget_btn", "Controls & Text (B/T) — Button / CheckBox / Radio / Toggle / Slider / Progress / ComboBox / ListBox / Tabs / Expander", true);
        toolCol.AddChild(this._btnXamlAddButton);
        toolCol.AddChild(this.MakeLeftStripToolButton("media", "Image", "media_img", "Media & 3D Viewport (U) — Image / RenderTargetView", true));
        toolScroll.Content = toolCol;

        // Forward wheel & touchpad two-finger vertical scroll anywhere on the left strip
        this._xamlLeftToolStrip.MouseWheel += (object s, MouseWheelEventArgs e) => {
            if (e == null || e.Handled || self._xamlLeftToolScroll == null) { return; }
            float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
            if (Math.Absf(dy) > 0.0001f && self._xamlLeftToolScroll.ScrollableHeight > 0.5f) {
                self._xamlLeftToolScroll.ScrollToVerticalOffset(self._xamlLeftToolScroll.VerticalOffset - dy * 40.0f);
                e.Handled = true;
            }
        };

        // Group 5 (Bottom-Pinned): Insert Component Library (+ / Ctrl+Space)
        var btnInsertPopup = new Button();
        btnInsertPopup.Width = 26.0f;
        btnInsertPopup.Height = 26.0f;
        btnInsertPopup.Margin = new Thickness(0.0f, 4.0f, 0.0f, 0.0f);
        btnInsertPopup.Padding = new Thickness(0.0f);
        btnInsertPopup.CornerRadius = new CornerRadius(4.0f);
        btnInsertPopup.BorderThickness = new Thickness(1.0f);
        btnInsertPopup.HorizontalAlignment = HorizontalAlignment.Center;
        btnInsertPopup.HorizontalContentAlignment = HorizontalAlignment.Center;
        btnInsertPopup.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(btnInsertPopup, "Theme.BgInput");
        this.BindThemeBorder(btnInsertPopup, "Theme.Border");
        this.MarkButtonLocalChrome(btnInsertPopup);
        this.SetPureIconButtonContent(btnInsertPopup, "add", "Theme.AccentHover", 13.5f);
        btnInsertPopup.SetToolTip("Insert Component Library (Shift+A) — Built-in / UserControls / Templates");
        UIElement.SetGridRow(btnInsertPopup, 1);
        btnInsertPopup.Click += (object s, RoutedEventArgs e) => {
            self.OpenXamlQuickInsertPopupAt(btnInsertPopup, "Right");
        };

        stripDockGrid.AddChild(toolScroll);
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
        this.BindThemeBackground(this._xaml3DBackdropDim, "Theme.BgModalScrim");
        this._xaml3DBackdropDim.Opacity = 0.55f;
        this._xaml3DBackdropDim.Visibility = Visibility.Collapsed;
        this._xaml3DBackdropDim.IsHitTestVisible = false;

        // Layer 1: Live Aero.UI XamlReader Visual Tree Host (Constrained to Pasteboard Artboard Design Size)
        this.XamlLiveCanvasHost = new Border();
        this.XamlLiveCanvasHost.FlowDirection = "LeftToRight";
        this.XamlLiveCanvasHost.HorizontalAlignment = HorizontalAlignment.Left;
        this.XamlLiveCanvasHost.VerticalAlignment = VerticalAlignment.Top;
        this.XamlLiveCanvasHost.Width = this._xamlDesignW;
        this.XamlLiveCanvasHost.Height = this._xamlDesignH;
        this.XamlLiveCanvasHost.Background = new SolidColorBrush("#00000000");
        this.XamlLiveCanvasHost.BorderThickness = new Thickness(0.0f);
        this.XamlLiveCanvasHost.ClipToBounds = false;
        this.XamlLiveCanvasHost.RenderTransformOrigin = new Point(0.0f, 0.0f);

        // Layer 2: Blend Adorners, Rulers, Grid Rails, Margin Chains, Rotation/Pivot Gizmos & Smart Guides
        this.XamlAdornerCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderXamlSelectionAdorner(dc);
        });
        this.XamlAdornerCanvas.FlowDirection = "LeftToRight";
        this.XamlAdornerCanvas.ClipToBounds = true;
        this.XamlAdornerCanvas.Focusable = true;
        this.XamlAdornerCanvas.SizeChanged += (object s, SizeChangedEventArgs e) => {
            // Work from measured layout, not the previous size during a dock/split transition.
            if (e != null && (e.WidthChanged || e.HeightChanged) && self._xamlFitOnResize &&
                self.XamlAdornerCanvas != null) {
                self._xamlPendingRealFit = true;
                self.XamlAdornerCanvas.InvalidateDraw();
            }
        };
        this.XamlAdornerCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnXamlAdornerLeftDown(e);
        };
        this.XamlAdornerCanvas.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnXamlAdornerRightDown(e);
        };
        this.XamlAdornerCanvas.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnXamlAdornerRightUp(e);
        };
        this.XamlAdornerCanvas.MouseMiddleButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnXamlAdornerMiddleDown(e);
        };
        this.XamlAdornerCanvas.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnXamlAdornerMiddleUp(e);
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
        this.XamlAdornerCanvas.LostFocus += (object s, RoutedEventArgs e) => { self.CancelXaml3DMove(); };
        this.XamlAdornerCanvas.KeyUp += (object s, KeyEventArgs e) => {
            if (e != null && e.Key == KeyCode.Space) {
                self._xamlSpaceHeld = false;
            }
        };

        // Layer 3: ResourceDictionary Design Tokens & Templates Visual Gallery Overlay
        this._xamlGalleryOverlay = new Border();
        this._xamlGalleryOverlay.Padding = new Thickness(16.0f);
        this.BindThemeBackground(this._xamlGalleryOverlay, "Theme.BgCanvas");
        this._xamlGalleryOverlay.Visibility = Visibility.Collapsed;

        var galleryRoot = new Grid();
        galleryRoot.SetRowDefinitions("Auto,*");
        galleryRoot.RowSpacing = 10.0f;

        var galleryHdrRow = new Grid();
        galleryHdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(galleryHdrRow, 0);

        var galleryTitle = new TextBlock("Design Tokens & Templates Gallery");
        galleryTitle.FontSize = 14.0f;
        galleryTitle.FontWeight = "Bold";
        this.BindThemeForeground(galleryTitle, "Theme.TextPrimary");
        UIElement.SetGridColumn(galleryTitle, 0);

        this._xamlGalleryCountBadge = new TextBlock("0 resources");
        this._xamlGalleryCountBadge.FontSize = 11.5f;
        this.BindThemeForeground(this._xamlGalleryCountBadge, "Theme.AccentHover");
        this._xamlGalleryCountBadge.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._xamlGalleryCountBadge, 1);

        galleryHdrRow.AddChild(galleryTitle);
        galleryHdrRow.AddChild(this._xamlGalleryCountBadge);

        var galleryScroll = new ScrollViewer();
        galleryScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        galleryScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridRow(galleryScroll, 1);

        this._xamlGalleryWrap = new WrapPanel();
        this._xamlGalleryWrap.Orientation = Orientation.Horizontal;
        this._xamlGalleryWrap.Margin = new Thickness(2.0f);
        galleryScroll.Content = this._xamlGalleryWrap;

        galleryRoot.AddChild(galleryHdrRow);
        galleryRoot.AddChild(galleryScroll);
        this._xamlGalleryOverlay.Child = galleryRoot;

        // Layer 4: Double-Click Inline Text / Content Overlay Editor
        this._xamlInlineOverlayCanvas = new Canvas();
        this._xamlInlineOverlayCanvas.Visibility = Visibility.Collapsed;
        this._xamlInlineEditBox = new TextBox();
        this._xamlInlineEditBox.FontSize = 12.0f;
        this._xamlInlineEditBox.Padding = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        this._xamlInlineEditBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e == null) { return; }
            if (e.Key == KeyCode.Enter) {
                self.CommitXamlInlineTextEdit();
                e.Handled = true;
            } else if (e.Key == KeyCode.Escape) {
                self.CancelXamlInlineTextEdit();
                e.Handled = true;
            }
        };
        this._xamlInlineEditBox.LostFocus += (object s, RoutedEventArgs re) => {
            if (self._xamlInlineEditActive && !self._xamlInlineEditCommitted) {
                self.CommitXamlInlineTextEdit();
            }
        };
        this._xamlInlineOverlayCanvas.AddChild(this._xamlInlineEditBox);

        // Layer 2.5: Inline Interactive Live Preview Surface (toggled directly in canvas, zero overlay clutter!)
        this._xamlPreviewOverlayWrap = new Border();
        this._xamlPreviewOverlayWrap.BorderThickness = new Thickness(0.0f);
        this.BindThemeBackground(this._xamlPreviewOverlayWrap, "Theme.BgCanvas");
        this._xamlPreviewOverlayWrap.ClipToBounds = true;
        this._xamlPreviewOverlayWrap.Visibility = Visibility.Collapsed;

        this.XamlInlinePreviewSurface = new ViewportSurface();
        this.XamlInlinePreviewSurface.TextureUri = "viewport://xaml_preview";
        this.XamlInlinePreviewSurface.OverlayBadgeText = "";
        this.XamlInlinePreviewSurface.FlowDirection = "LeftToRight";
        this.XamlInlinePreviewSurface.HorizontalAlignment = HorizontalAlignment.Stretch;
        this.XamlInlinePreviewSurface.VerticalAlignment = VerticalAlignment.Stretch;
        this.XamlInlinePreviewSurface.ViewportPointerDown += (object s, ViewportInputEventArgs e) => {
            if (self.InterceptLiveXamlPointer("inline", "down", e)) { return; }
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX)) +
                        self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY)) +
                        self.EncodePayloadPair("button", EditorMath.IntToStr(e.Button)) +
                        self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers)) +
                        self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_down", pl);
        };
        this.XamlInlinePreviewSurface.ViewportPointerMove += (object s, ViewportInputEventArgs e) => {
            if (self.InterceptLiveXamlPointer("inline", "move", e)) { return; }
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX)) +
                        self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY)) +
                        self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers)) +
                        self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_move", pl);
        };
        this.XamlInlinePreviewSurface.ViewportPointerUp += (object s, ViewportInputEventArgs e) => {
            if (self.InterceptLiveXamlPointer("inline", "up", e)) { return; }
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX)) +
                        self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY)) +
                        self.EncodePayloadPair("button", EditorMath.IntToStr(e.Button)) +
                        self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers)) +
                        self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_up", pl);
        };
        this.XamlInlinePreviewSurface.ViewportWheel += (object s, ViewportInputEventArgs e) => {
            if (self.InterceptLiveXamlPointer("inline", "wheel", e)) { return; }
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX)) +
                        self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY)) +
                        self.EncodePayloadPair("wheelDelta", self.FloatToStr(e.WheelDelta)) +
                        self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers)) +
                        self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_wheel", pl);
        };
        this.XamlInlinePreviewSurface.KeyDown += (object s, KeyEventArgs e) => {
            if (e != null && e.Key == KeyCode.Escape && self.CancelLiveXamlPick("inline")) {
                e.Handled = true;
                return;
            }
            self.OnGameViewportKey(e, true);
        };
        this.XamlInlinePreviewSurface.KeyUp += (object s, KeyEventArgs e) => {
            if (self.IsPreviewStopChord(e)) { e.Handled = true; return; }
            self.OnGameViewportKey(e, false);
        };
        this.XamlInlinePreviewSurface.LostFocus += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("game_input_blur", "");
        };
        this.XamlInlinePreviewSurface.GizmoRenderCallback = (DrawingContext dc) => {
            self.DrawXamlRuntimeDiagnostics(dc, true);
        };
        this._xamlPreviewOverlayWrap.Child = this.XamlInlinePreviewSurface;

        this._xamlArtboardOuterWrap.AddChild(this._xaml3DBackdropImage);
        this._xamlArtboardOuterWrap.AddChild(this._xaml3DBackdropDim);
        this._xamlArtboardOuterWrap.AddChild(this.XamlLiveCanvasHost);
        this._xamlArtboardOuterWrap.AddChild(this.XamlAdornerCanvas);
        this._xamlArtboardOuterWrap.AddChild(this._xamlPreviewOverlayWrap);
        this._xamlArtboardOuterWrap.AddChild(this._xamlGalleryOverlay);
        this._xamlArtboardOuterWrap.AddChild(this._xamlInlineOverlayCanvas);
        this._xamlArtboardOuterWrap.AddChild(this._xamlFloatingContextBar);
        this._xamlArtboardOuterWrap.AddChild(this._xamlFloatingRecBanner);

        // Interactive Split Divider
        this._xamlSplitDivider = new Border();
        this.BindThemeBackground(this._xamlSplitDivider, "Theme.Border");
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
                self.DispatchCommand("xaml_refresh_bounds", "");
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
        this.XamlCodeWorkbench.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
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
            self._xamlCodeHoverInfo = "";
            self.UpdateXamlCodeFooterCaret();
            if (!self._suppressXamlCaretEvents) {
                string enc = self.EncodePayloadPair("codeLine", EditorMath.IntToStr(self.XamlCodeWorkbench.CaretLine)) +
                             self.EncodePayloadPair("codeCol", EditorMath.IntToStr(self.XamlCodeWorkbench.CaretColumn));
                self.DispatchCommand("xaml_code_cursor_sync", enc);
            }
        };
        this.XamlCodeWorkbench.KeyDown += (object s, KeyEventArgs e) => {
            self.OnXamlCodeWorkbenchKeyDown(e);
        };
        this.XamlCodeWorkbench.MouseMove += (object s, MouseEventArgs e) => {
            self.OnXamlCodeWorkbenchMouseMove(e);
        };

        var xamlStatusBar = new Border();
        this.BindThemeBackground(xamlStatusBar, "Theme.BgPanel");
        this.BindThemeBorder(xamlStatusBar, "Theme.Border");
        xamlStatusBar.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        xamlStatusBar.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(xamlStatusBar, 1);
        this._xamlCodeStatusText = new TextBlock("✓ Valid XAML  |  Ln 1, Col 1");
        this._xamlCodeStatusText.FontSize = 11.5f;
        this._xamlCodeStatusText.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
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

        // Bottom 22px Breadcrumb & Snap Status Strip (Row 4 — zero canvas obstruction!)
        this._xamlBottomBreadcrumbBar = new Border();
        this._xamlBottomBreadcrumbBar.Height = 22.0f;
        this._xamlBottomBreadcrumbBar.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        this._xamlBottomBreadcrumbBar.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        this._xamlBottomBreadcrumbBar.ClipToBounds = true;
        this.BindThemeBackground(this._xamlBottomBreadcrumbBar, "Theme.BgPanel");
        this.BindThemeBorder(this._xamlBottomBreadcrumbBar, "Theme.BorderSubtle");
        UIElement.SetGridRow(this._xamlBottomBreadcrumbBar, 4);

        var btmGrid = new Grid();
        btmGrid.SetColumnDefinitions("*,Auto");
        btmGrid.ColumnSpacing = 8.0f;
        var btmCrumbScroll = new ScrollViewer();
        btmCrumbScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
        btmCrumbScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        btmCrumbScroll.Content = this._xamlBreadcrumbPanel;
        UIElement.SetGridColumn(btmCrumbScroll, 0);


        this._xamlBottomSnapStatus = new TextBlock("Snap: Guides");
        this._xamlBottomSnapStatus.FontSize = 10.5f;
        this._xamlBottomSnapStatus.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._xamlBottomSnapStatus, "Theme.TextMuted");
        UIElement.SetGridColumn(this._xamlBottomSnapStatus, 1);

        btmGrid.AddChild(btmCrumbScroll);
        btmGrid.AddChild(this._xamlBottomSnapStatus);
        this._xamlBottomBreadcrumbBar.Child = btmGrid;

        xamlHost.AddChild(this._xamlTabStripBar);
        xamlHost.AddChild(this._xamlTopContextBar);
        xamlHost.AddChild(this._xamlContextSubBar);
        xamlHost.AddChild(bodyRow);
        xamlHost.AddChild(this._xamlBottomBreadcrumbBar);

        this.SelectXamlModalTool("select");
        this.SyncXamlContextSubBar();
        this.ApplyXamlStageConstraints();
        this.ApplyXamlArtboardTransform();
        this.ApplyXamlSplitLayout();
        return xamlHost;
    }

    public void BuildXamlQuickInsertPopup(UIElement anchor) {
        var self = this;
        this._xamlInsertDefaultAnchor = anchor;
        this.XamlInsertComponentPopup = new Popup();
        this.XamlInsertComponentPopup.PlacementTarget = anchor;
        this.XamlInsertComponentPopup.Placement = "Right";
        this.XamlInsertComponentPopup.StaysOpen = false;
        this.XamlInsertComponentPopup.Closed += (object s, EventArgs e) => {
            if (!self._xamlClosingFlyoutExplicitly) {
                self._xamlPopupDismissedOnPointerDown = true;
            }
        };

        var card = new Border();
        card.Width = 268.0f;
        card.Padding = new Thickness(7.0f);
        this.StyleFloatingOverlaySurface(card, 6.0f);

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 6.0f;

        var title = new TextBlock("Insert Component (Shift+A)");
        title.FontSize = 11.5f;
        title.FontWeight = "SemiBold";
        this.BindThemeForeground(title, "Theme.TextPrimary");
        col.AddChild(title);

        var tabs = new StackPanel();
        tabs.Orientation = Orientation.Horizontal;
        tabs.Spacing = 2.0f;
        this._btnInsTabBuiltIn = this.MakeTinyButton("Built-in", "Built-in Aero.UI Controls", "Theme.BgToggleActive", "Theme.TextPrimary", "");
        this._btnInsTabBuiltIn.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnInsTabBuiltIn, true, true);
        this._btnInsTabBuiltIn.Click += (object s, RoutedEventArgs e) => { self.SelectXamlInsertTab("Built-in"); };
        this._btnInsTabUser = this.MakeTinyButton("UserControls", "Project Reusable HUD Widgets", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnInsTabUser.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnInsTabUser, false, true);
        this._btnInsTabUser.Click += (object s, RoutedEventArgs e) => { self.SelectXamlInsertTab("UserControls"); };
        this._btnInsTabTemplates = this.MakeTinyButton("Templates", "Sci-Fi Vector & Bar Templates", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnInsTabTemplates.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnInsTabTemplates, false, true);
        this._btnInsTabTemplates.Click += (object s, RoutedEventArgs e) => { self.SelectXamlInsertTab("Templates"); };
        tabs.AddChild(this._btnInsTabBuiltIn);
        tabs.AddChild(this._btnInsTabUser);
        tabs.AddChild(this._btnInsTabTemplates);
        col.AddChild(this.MakeSegmentedCapsuleHost(tabs));

        this._xamlInsertSearchBox = new TextBox();
        Border insSearchWrap = this.WrapStudioSearchBox(this._xamlInsertSearchBox, "Search controls (Button, Grid, SkillSlot...)");
        this._xamlInsertSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.RebuildXamlInsertCatalogList();
        };
        this._xamlInsertSearchBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Escape) {
                self._xamlClosingFlyoutExplicitly = true;
                self.XamlInsertComponentPopup.IsOpen = false;
                self._xamlClosingFlyoutExplicitly = false;
                e.Handled = true;
            }
        };
        col.AddChild(insSearchWrap);

        var scroll = new ScrollViewer();
        scroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        scroll.MaxHeight = 224.0f;
        this._xamlInsertListPanel = new StackPanel();
        this._xamlInsertListPanel.Orientation = Orientation.Vertical;
        this._xamlInsertListPanel.Spacing = 4.0f;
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
            this.StyleRestrainedTogglePill(this._btnInsTabBuiltIn, b0, true);
        }
        if (this._btnInsTabUser != null) {
            this.StyleRestrainedTogglePill(this._btnInsTabUser, b1, true);
        }
        if (this._btnInsTabTemplates != null) {
            this.StyleRestrainedTogglePill(this._btnInsTabTemplates, b2, true);
        }
        this.RebuildXamlInsertCatalogList();
    }

    public void OpenXamlQuickInsertPopup() {
        this.OpenXamlQuickInsertPopupAt(this._xamlInsertDefaultAnchor, "Right");
    }

    public void OpenXamlQuickInsertPopupAt(UIElement anchor, string placement) {
        if (this.XamlInsertComponentPopup == null) { return; }
        UIElement target = anchor != null ? anchor : this._xamlInsertDefaultAnchor;
        string place = (placement != null && placement.Length > 0) ? placement : "Bottom";
        if (this.XamlInsertComponentPopup.IsOpen &&
            this.IsSameElement(this.XamlInsertComponentPopup.PlacementTarget, target)) {
            this._xamlClosingFlyoutExplicitly = true;
            this.XamlInsertComponentPopup.IsOpen = false;
            this._xamlClosingFlyoutExplicitly = false;
            return;
        }
        if (this.XamlInsertComponentPopup.IsOpen) {
            this._xamlClosingFlyoutExplicitly = true;
            this.XamlInsertComponentPopup.IsOpen = false;
            this._xamlClosingFlyoutExplicitly = false;
        }
        this.XamlInsertComponentPopup.PlacementTarget = target;
        this.XamlInsertComponentPopup.Placement = place;
        this.XamlInsertComponentPopup.HorizontalOffset = (place == "Right") ? 4.0f : 0.0f;
        this.XamlInsertComponentPopup.VerticalOffset = (place == "Right") ? -178.0f : 2.0f;
        this.RebuildXamlInsertCatalogList();
        this.XamlInsertComponentPopup.IsOpen = true;
        this.HookAutoHideScrollBarsSubtree(this.XamlInsertComponentPopup.Child);
        if (this._xamlInsertSearchBox != null) {
            this._xamlInsertSearchBox.Focus();
        }
    }

    public void SyncInsertTileMonochromeState(Button tileBtn, Path ic, string iconName, TextBlock lbl, bool hovered) {
        if (tileBtn != null) {
            this.BindThemeBackground(tileBtn, hovered ? "Theme.BgHover" : "Theme.BgInput");
            this.BindThemeBorder(tileBtn, hovered ? "Theme.Border" : "Theme.BorderSubtle");
            this.MarkButtonLocalChrome(tileBtn);
        }
        string iconTok = hovered ? "Theme.TextOnAccent" : "Theme.TextMuted";
        string lblTok = hovered ? "Theme.TextOnAccent" : "Theme.TextMuted";
        if (ic != null) {
            if (this.IsStrokedIcon(iconName)) {
                ic.Stroke = this.ThemeBrush(iconTok);
                ic.SetResourceReference("Stroke", iconTok);
            } else {
                ic.Fill = this.ThemeBrush(iconTok);
                ic.SetResourceReference("Fill", iconTok);
            }
        }
        if (lbl != null) {
            this.BindThemeForeground(lbl, lblTok);
        }
    }

    private Button MakeXamlInsertIconTile(
        string capKind,
        string shortTitle,
        string fullTip,
        string iconName,
        bool isUserControl) {
        var self = this;
        var tileBtn = new Button();
        tileBtn.Height = 46.0f;
        tileBtn.Padding = new Thickness(3.0f, 4.0f, 3.0f, 3.0f);
        tileBtn.CornerRadius = new CornerRadius(4.5f);
        tileBtn.BorderThickness = new Thickness(1.0f);
        tileBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
        tileBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
        tileBtn.VerticalContentAlignment = VerticalAlignment.Center;
        tileBtn.SetToolTip(fullTip);
        this.BindThemeBackground(tileBtn, "Theme.BgInput");
        this.BindThemeBorder(tileBtn, "Theme.BorderSubtle");
        this.BindThemeForeground(tileBtn, "Theme.TextMuted");

        var tileCol = new StackPanel();
        tileCol.Orientation = Orientation.Vertical;
        tileCol.Spacing = 3.0f;
        tileCol.HorizontalAlignment = HorizontalAlignment.Center;
        tileCol.VerticalAlignment = VerticalAlignment.Center;
        tileCol.IsHitTestVisible = false;

        Path ic = this.MakeVectorIcon(iconName, 15.0f, "Theme.TextMuted");
        ic.HorizontalAlignment = HorizontalAlignment.Center;
        tileCol.AddChild(ic);

        var lbl = new TextBlock(shortTitle);
        lbl.FontSize = 10.0f;
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.HorizontalAlignment = HorizontalAlignment.Center;
        this.BindThemeForeground(lbl, "Theme.TextMuted");
        tileCol.AddChild(lbl);

        tileBtn.SetContent(tileCol);
        this.MarkButtonLocalChrome(tileBtn);

        Button capTile = tileBtn;
        Path capIc = ic;
        string capIconName = iconName;
        TextBlock capLbl = lbl;
        tileBtn.MouseEnter += (object s, MouseEventArgs e) => {
            self.SyncInsertTileMonochromeState(capTile, capIc, capIconName, capLbl, true);
        };
        tileBtn.MouseLeave += (object s, MouseEventArgs e) => {
            self.SyncInsertTileMonochromeState(capTile, capIc, capIconName, capLbl, false);
        };

        if (!isUserControl) {
            this.WireXamlPaletteButtonDrag(tileBtn, capKind);
        }
        string capturedKind = capKind;
        tileBtn.Click += (object s, RoutedEventArgs e) => {
            if (self.XamlInsertComponentPopup != null) {
                self._xamlClosingFlyoutExplicitly = true;
                self.XamlInsertComponentPopup.IsOpen = false;
                self._xamlClosingFlyoutExplicitly = false;
            }
            self.DispatchCommand("xaml_insert_control", self.EncodePayloadPair("textPayload", capturedKind));
        };
        return tileBtn;
    }

    public void RebuildXamlInsertCatalogList() {
        if (this._xamlInsertListPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlInsertListPanel);
        string q = (this._xamlInsertSearchBox != null && this._xamlInsertSearchBox.Text != null)
            ? this._xamlInsertSearchBox.Text.Trim().ToLower()
            : "";

        string[] kinds = new string[28];
        string[] shortNames = new string[28];
        string[] labels = new string[28];
        string[] icons = new string[28];
        string[] cats = new string[28];
        kinds[0] = "Grid"; shortNames[0] = "Grid"; labels[0] = "Grid (Row/Column Layout)"; icons[0] = "layout_grid"; cats[0] = "Built-in";
        kinds[1] = "StackPanel"; shortNames[1] = "StackPanel"; labels[1] = "StackPanel (Directional Flow)"; icons[1] = "widget_stack"; cats[1] = "Built-in";
        kinds[2] = "Border"; shortNames[2] = "Border"; labels[2] = "Border (Rounded Card)"; icons[2] = "shape_border"; cats[2] = "Built-in";
        kinds[3] = "Rectangle"; shortNames[3] = "Rect"; labels[3] = "Rectangle (Vector Shape)"; icons[3] = "shape_rect"; cats[3] = "Built-in";
        kinds[4] = "Ellipse"; shortNames[4] = "Ellipse"; labels[4] = "Ellipse (Circle / Oval Shape)"; icons[4] = "shape_ellipse"; cats[4] = "Built-in";
        kinds[5] = "Line"; shortNames[5] = "Line"; labels[5] = "Line (Vector Segment)"; icons[5] = "shape_line"; cats[5] = "Built-in";
        kinds[6] = "Button"; shortNames[6] = "Button"; labels[6] = "Button (Interactive Command)"; icons[6] = "widget_btn"; cats[6] = "Built-in";
        kinds[7] = "TextBlock"; shortNames[7] = "TextBlock"; labels[7] = "TextBlock (Typography Label)"; icons[7] = "widget_text"; cats[7] = "Built-in";
        kinds[8] = "TextBox"; shortNames[8] = "TextBox"; labels[8] = "TextBox (Editable Input)"; icons[8] = "widget_textbox"; cats[8] = "Built-in";
        kinds[9] = "ProgressBar"; shortNames[9] = "Progress"; labels[9] = "ProgressBar (HUD Meter)"; icons[9] = "widget_progress"; cats[9] = "Built-in";
        kinds[10] = "Slider"; shortNames[10] = "Slider"; labels[10] = "Slider (Range Control)"; icons[10] = "widget_slider"; cats[10] = "Built-in";
        kinds[11] = "CheckBox"; shortNames[11] = "CheckBox"; labels[11] = "CheckBox (Boolean Toggle)"; icons[11] = "widget_check"; cats[11] = "Built-in";
        kinds[12] = "RadioButton"; shortNames[12] = "Radio"; labels[12] = "RadioButton (Exclusive Choice)"; icons[12] = "widget_check"; cats[12] = "Built-in";
        kinds[13] = "ToggleButton"; shortNames[13] = "Toggle"; labels[13] = "ToggleButton (Stateful Button)"; icons[13] = "widget_btn"; cats[13] = "Built-in";
        kinds[14] = "ComboBox"; shortNames[14] = "ComboBox"; labels[14] = "ComboBox (Dropdown Selector)"; icons[14] = "widget_textbox"; cats[14] = "Built-in";
        kinds[15] = "ListBox"; shortNames[15] = "ListBox"; labels[15] = "ListBox (Selectable Collection)"; icons[15] = "widget_stack"; cats[15] = "Built-in";
        kinds[16] = "ItemsControl"; shortNames[16] = "Items"; labels[16] = "ItemsControl (DataTemplate List)"; icons[16] = "widget_stack"; cats[16] = "Built-in";
        kinds[17] = "TabControl"; shortNames[17] = "Tabs"; labels[17] = "TabControl (Tabbed Panel)"; icons[17] = "layout_grid"; cats[17] = "Built-in";
        kinds[18] = "Expander"; shortNames[18] = "Expander"; labels[18] = "Expander (Collapsible Section)"; icons[18] = "shape_border"; cats[18] = "Built-in";
        kinds[19] = "UniformGrid"; shortNames[19] = "Uniform"; labels[19] = "UniformGrid (Equal Cells Grid)"; icons[19] = "layout_grid"; cats[19] = "Built-in";
        kinds[20] = "Viewbox"; shortNames[20] = "Viewbox"; labels[20] = "Viewbox (Proportional Scale Box)"; icons[20] = "layout_canvas"; cats[20] = "Built-in";
        kinds[21] = "Canvas"; shortNames[21] = "Canvas"; labels[21] = "Canvas (Absolute Coordinates)"; icons[21] = "layout_canvas"; cats[21] = "Built-in";
        kinds[22] = "Image"; shortNames[22] = "Image"; labels[22] = "Image (2D Sprite / Atlas)"; icons[22] = "media_img"; cats[22] = "Built-in";
        kinds[23] = "RenderTargetView"; shortNames[23] = "3D View"; labels[23] = "RenderTargetView (Live 3D Feed)"; icons[23] = "backdrop_3d"; cats[23] = "Built-in";
        kinds[24] = "SkillSlot"; shortNames[24] = "SkillSlot"; labels[24] = "SkillSlot (Action Bar Slot)"; icons[24] = "prefab"; cats[24] = "UserControls";
        kinds[25] = "PathChamfer"; shortNames[25] = "Chamfer"; labels[25] = "Sci-Fi Chamfer Armor Frame"; icons[25] = "pen_chamfer"; cats[25] = "Templates";
        kinds[26] = "PathHex"; shortNames[26] = "HexBadge"; labels[26] = "Sci-Fi Hexagon Badge"; icons[26] = "pen_hex"; cats[26] = "Templates";
        kinds[27] = "HealthHudBar"; shortNames[27] = "HealthBar"; labels[27] = "Sci-Fi Armor HealthBar"; icons[27] = "widget_progress"; cats[27] = "Templates";

        var tiles = new Button[0];
        for (int i = 0; i < 28; i += 1) {
            if (q.Length == 0 && cats[i] != this._xamlInsertCategory) { continue; }
            if (q.Length > 0 && !kinds[i].ToLower().Contains(q) && !labels[i].ToLower().Contains(q)) { continue; }
            tiles.Push(this.MakeXamlInsertIconTile(
                kinds[i], shortNames[i], labels[i], icons[i], false));
        }
        if (this._xamlDiscoveredUserControls != null) {
            for (int ui = 0; ui < this._xamlDiscoveredUserControls.Length; ui += 1) {
                string ucName = this._xamlDiscoveredUserControls[ui];
                if (ucName == null || ucName.Length == 0 || ucName == "SkillSlot") { continue; }
                if (q.Length == 0 && this._xamlInsertCategory != "UserControls") { continue; }
                if (q.Length > 0 && !ucName.ToLower().Contains(q)) { continue; }
                tiles.Push(this.MakeXamlInsertIconTile(
                    "local:" + ucName, ucName, ucName + " (Project UserControl)", "prefab", true));
            }
        }

        int colCount = 4;
        Grid curRow = null;
        for (int ti = 0; ti < tiles.Length; ti += 1) {
            int colIdx = ti % colCount;
            if (colIdx == 0) {
                curRow = new Grid();
                curRow.SetColumnDefinitions("*,*,*,*");
                curRow.ColumnSpacing = 4.0f;
                this._xamlInsertListPanel.AddChild(curRow);
            }
            UIElement.SetGridColumn(tiles[ti], colIdx);
            curRow.AddChild(tiles[ti]);
        }
    }

    public void HostSetXamlUserControls(string namesPipe) {
        this._xamlDiscoveredUserControls = (namesPipe != null && namesPipe.Length > 0)
            ? namesPipe.Split("|")
            : new string[0];
    }

    public void HostSetXamlThemeDictionaries(string themesPipe, string activeTheme) {
        if (themesPipe != null && themesPipe.Length > 0) {
            this._xamlThemePresetsPipe = themesPipe;
        }
        this._xamlActiveThemeDict = (activeTheme != null && activeTheme.Length > 0) ? activeTheme : "Default";
    }

    public void OpenXamlThemePreviewMenu(Button anchor) {
        if (anchor == null) { return; }
        var self = this;
        if (this._xamlThemeMenu != null && this._xamlThemeMenu.IsOpen &&
            this.IsSameElement(this._xamlThemeMenu.PlacementTarget, anchor)) {
            this._xamlThemeMenu.IsOpen = false;
            return;
        }
        if (this._xamlThemeMenu != null) {
            this._xamlThemeMenu.IsOpen = false;
            this._xamlThemeMenu.DisposeSubtree();
            this._xamlThemeMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        string[] items = (this._xamlThemePresetsPipe != null && this._xamlThemePresetsPipe.Length > 0)
            ? this._xamlThemePresetsPipe.Split("|")
            : new string[0];
        for (int i = 0; i < items.Length; i += 1) {
            string rawT = items[i];
            if (rawT == null || rawT.Length == 0) { continue; }
            string disp = rawT;
            if (rawT == "Default") { disp = "Document Default Theme"; }
            else if (rawT == "BuiltIn:Light") { disp = "Daylight Clean (Light Preview)"; }
            else if (rawT == "BuiltIn:CyberNeon") { disp = "Cyber Neon Faction Skin"; }
            else if (rawT == "BuiltIn:HighContrast") { disp = "Accessibility High-Contrast"; }
            bool isCurr = (rawT == this._xamlActiveThemeDict);
            string capTheme = rawT;
            var mi = this.MakeStudioMenuItem("material", disp, "", true, isCurr, isCurr ? "Theme.Purple" : "Theme.TextSecondary");
            mi.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlActiveThemeDict = capTheme;
                self.DispatchCommand("xaml_set_preview_theme", self.EncodePayloadPair("textPayload", capTheme));
                self.RefreshXamlPreviewEnvButtonLabel();
            };
            cm.AddItem(mi);
        }
        this._xamlThemeMenu = cm;
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    public bool _xamlLiveParseOk = true;
    public string _xamlLiveParseMsg = "Valid XAML";

    public float GetXamlPresetBaseWidth() {
        if (this._xamlResolutionLabel == "1920x1200") { return 1920.0f; }
        if (this._xamlResolutionLabel == "1080x1920") { return 1080.0f; }
        if (this._xamlResolutionLabel == "2560x1080") { return 2560.0f; }
        if (this._xamlResolutionLabel == "1920x1080") { return 1920.0f; }
        if (this._xamlResolutionLabel == "1280x720") { return 1280.0f; }
        if (this._xamlResolutionLabel == "800x480") { return 800.0f; }
        if (this._xamlResolutionLabel == "800x450") { return 800.0f; }
        return this._xamlDesignW > 16.0f ? this._xamlDesignW : 800.0f;
    }

    public float GetXamlPresetBaseHeight() {
        if (this._xamlResolutionLabel == "1920x1200") { return 1200.0f; }
        if (this._xamlResolutionLabel == "1080x1920") { return 1920.0f; }
        if (this._xamlResolutionLabel == "2560x1080") { return 1080.0f; }
        if (this._xamlResolutionLabel == "1920x1080") { return 1080.0f; }
        if (this._xamlResolutionLabel == "1280x720") { return 720.0f; }
        if (this._xamlResolutionLabel == "800x480") { return 480.0f; }
        if (this._xamlResolutionLabel == "800x450") { return 450.0f; }
        return this._xamlDesignH > 16.0f ? this._xamlDesignH : 450.0f;
    }

    public float GetEffectiveXamlStageWidth() {
        return this._xamlPreviewOrientationSwapped ? this.GetXamlPresetBaseHeight() : this.GetXamlPresetBaseWidth();
    }

    public float GetEffectiveXamlStageHeight() {
        return this._xamlPreviewOrientationSwapped ? this.GetXamlPresetBaseWidth() : this.GetXamlPresetBaseHeight();
    }

    public void SyncXamlViewportPresetLabel() {
        if (this._btnXamlResPreset == null) { return; }
        string label = this._xamlResolutionLabel == "Free Stage" ? "Free" :
            (this._xamlResolutionLabel == "TV Safe 90%" ? "TV 90%" : this._xamlResolutionLabel);
        if (this._xamlPreviewOrientationSwapped) {
            label = EditorMath.IntToStr(EditorMath.RoundToInt(this.GetEffectiveXamlStageWidth())) + "x" +
                EditorMath.IntToStr(EditorMath.RoundToInt(this.GetEffectiveXamlStageHeight()));
        }
        this.SetDropdownButtonLabel(this._btnXamlResPreset, label, "Theme.TextSecondary");
    }

    public void ToggleXamlPreviewOrientation() {
        if (this._xamlIsResourceDict) { return; }
        this._xamlPreviewOrientationSwapped = !this._xamlPreviewOrientationSwapped;
        this.SyncXamlViewportPresetLabel();
        this.ApplyXamlStageConstraints();
        this.DispatchCommand("xaml_refresh_bounds", "");
        this.FitXamlArtboardToView();
    }

    public void ToggleXamlSpacingAdorners() {
        this._xamlShowSpacingAdorners = !this._xamlShowSpacingAdorners;
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
    }

    public void ApplyXamlStageConstraints() {
        if (this.XamlLiveCanvasHost == null) { return; }
        this.XamlLiveCanvasHost.HorizontalAlignment = HorizontalAlignment.Left;
        this.XamlLiveCanvasHost.VerticalAlignment = VerticalAlignment.Top;
        float sw = this.GetEffectiveXamlStageWidth();
        float sh = this.GetEffectiveXamlStageHeight();
        this.XamlLiveCanvasHost.Width = sw;
        this.XamlLiveCanvasHost.Height = sh;
    }

    // Native custom surfaces don't always raise a size event when their dock's
    // clip changes. Compare the measured viewport after layout as well.
    public void SyncXamlStageFitAfterLayout() {
        if (!this._xamlFitOnResize || this._activeStageDocKind != "xaml" || this._xamlInlinePreviewOn ||
            this._xamlIsResourceDict || this._xamlSplitMode == 3 || this._xamlArtboardOuterWrap == null ||
            this._xamlArtboardOuterWrap.Visibility != Visibility.Visible || this.MainDock == null ||
            (this.MainDock.IsPaneMaximized && this.MainDock.MaximizedPaneId != "document_stage")) { return; }
        float w = this.GetXamlFitViewportExtent(true);
        float h = this.GetXamlFitViewportExtent(false);
        if (w > 40.0f && h > 32.0f &&
            (this._xamlPendingRealFit || Math.Absf(w - this._xamlLastFitW) > 0.5f || Math.Absf(h - this._xamlLastFitH) > 0.5f)) {
            this.FitXamlArtboardToView();
        }
    }

    public float GetXamlFitViewportExtent(bool horizontal) {
        float outer = this._xamlArtboardOuterWrap == null ? 0.0f
            : (horizontal ? this._xamlArtboardOuterWrap.ActualWidth : this._xamlArtboardOuterWrap.ActualHeight);
        float inner = this.XamlAdornerCanvas == null ? 0.0f
            : (horizontal ? this.XamlAdornerCanvas.ActualWidth : this.XamlAdornerCanvas.ActualHeight);
        if (outer > 1.0f && inner > 1.0f) { return Math.Minf(outer, inner); }
        return Math.Maxf(outer, inner);
    }

    public void FitXamlArtboardToView() {
        float actualW = this.GetXamlFitViewportExtent(true);
        float actualH = this.GetXamlFitViewportExtent(false);
        bool hasRealSize = actualW > 40.0f && actualH > 32.0f;
        float viewW = actualW > 40.0f ? actualW : 540.0f;
        float viewH = actualH > 32.0f ? actualH : 420.0f;
        this._xamlLastFitW = actualW;
        this._xamlLastFitH = actualH;

        float stageW = this.GetEffectiveXamlStageWidth();
        float stageH = this.GetEffectiveXamlStageHeight();
        float padLeft = Math.Minf(44.0f, viewW * 0.16f);
        float padTop = Math.Minf(44.0f, viewH * 0.20f);
        float padRight = Math.Minf(24.0f, viewW * 0.10f);
        float padBottom = Math.Minf(24.0f, viewH * 0.11f);
        float availW = Math.Maxf(1.0f, viewW - padLeft - padRight);
        float availH = Math.Maxf(1.0f, viewH - padTop - padBottom);
        float fitZ = Math.Minf(availW / Math.Maxf(16.0f, stageW), availH / Math.Maxf(16.0f, stageH));
        fitZ = Math.Clampf(fitZ, 0.15f, 1.25f);

        this._xamlPanX = (float)EditorMath.RoundToInt(Math.Maxf(4.0f, padLeft + (availW - stageW * fitZ) * 0.5f));
        this._xamlPanY = (float)EditorMath.RoundToInt(Math.Maxf(4.0f, padTop + (availH - stageH * fitZ) * 0.5f));
        this.SetXamlArtboardZoom(fitZ);
        this._xamlFitOnResize = true;
        this._xamlPendingRealFit = !hasRealSize;
        this.SyncXamlZoomButtonLabel();
    }

    public void FitXamlRegionToView(float x, float y, float w, float h) {
        if (w <= 0.0f || h <= 0.0f || this.XamlAdornerCanvas == null) { return; }
        float vw = this.XamlAdornerCanvas.ActualWidth;
        float vh = this.XamlAdornerCanvas.ActualHeight;
        if (vw < 48.0f || vh < 48.0f) { return; }
        float z = Math.Clampf(Math.Minf((vw - 40.0f) / w, (vh - 40.0f) / h), 0.15f, 4.00f);
        this._xamlPanX = vw * 0.5f - (x + w * 0.5f) * z;
        this._xamlPanY = vh * 0.5f - (y + h * 0.5f) * z;
        this._xamlPendingRealFit = false;
        this.SetXamlArtboardZoom(z);
    }

    public void FitXamlSelectionToView() {
        if (this._xamlAdornerVisible) {
            this.FitXamlRegionToView(this._xamlAdornerX, this._xamlAdornerY, this._xamlAdornerW, this._xamlAdornerH);
        } else {
            this.FitXamlArtboardToView();
        }
    }

    public float ComputeXamlAngleDeg(float dx, float dy) {
        float ax = Math.Absf(dx);
        float ay = Math.Absf(dy);
        if (ax < 0.0001f && ay < 0.0001f) { return 0.0f; }
        float u = ax > ay ? (ay / ax) : (ax / ay);
        float baseDeg = u * (45.0f - (u - 1.0f) * (14.0f + 3.83f * u));
        float ang = ax >= ay ? baseDeg : (90.0f - baseDeg);
        if (dx < 0.0f) { ang = 180.0f - ang; }
        if (dy < 0.0f) { ang = -ang; }
        return ang;
    }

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
            this.OnXamlPathViewportApplied();
        }
        if (this._xamlInlineEditActive) {
            this.SyncXamlInlineEditBoxBounds();
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void SyncXamlZoomButtonLabel() {
        int pct = EditorMath.RoundToInt(this._xamlArtboardZoom * 100.0f);
        string pctStr = (this._xamlFitOnResize ? "Fit " : "") + EditorMath.IntToStr(pct) + "%";
        if (this._xamlZoomLabelText != null) {
            this._xamlZoomLabelText.Text = pctStr;
        } else if (this._btnXamlZoom != null) {
            this.SetDropdownButtonLabel(this._btnXamlZoom, pctStr, "Theme.TextSecondary");
        }
    }

    public void SetXamlArtboardZoom(float zoomVal) {
        this._xamlFitOnResize = false;
        this._xamlPendingRealFit = false;
        this._xamlArtboardZoom = Math.Clampf(zoomVal, 0.15f, 4.00f);
        this.SyncXamlZoomButtonLabel();
        this.ApplyXamlArtboardTransform();
    }

    public void ZoomXamlArtboardAroundCenter(float targetZoom) {
        float nextZ = Math.Clampf(targetZoom, 0.15f, 4.00f);
        float vw = (this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualWidth > 40.0f)
            ? this.XamlAdornerCanvas.ActualWidth : 540.0f;
        float vh = (this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualHeight > 40.0f)
            ? this.XamlAdornerCanvas.ActualHeight : 420.0f;
        float cx = vw * 0.5f;
        float cy = vh * 0.5f;
        float artX = this.XamlScreenToArtboardX(cx);
        float artY = this.XamlScreenToArtboardY(cy);
        this._xamlPanX = cx - artX * nextZ;
        this._xamlPanY = cy - artY * nextZ;
        this.SetXamlArtboardZoom(nextZ);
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
        if (this._move3DDragAxis >= 0) { e.Handled = true; return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        float dx = Math.Absf(e.DeltaX) >= 20.0f ? (e.DeltaX / 120.0f) : e.DeltaX;
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());

        // Ctrl+Wheel (and Windows Precision Touchpad pinch-to-zoom) zooms smoothly around cursor
        if (ctrl && Math.Absf(dy) > 0.0001f) {
            Point mp = e.GetPosition(this.XamlAdornerCanvas);
            float beforeX = this.XamlScreenToArtboardX(mp.X);
            float beforeY = this.XamlScreenToArtboardY(mp.Y);
            float clampedDy = Math.Clampf(dy, -3.0f, 3.0f);
            float factor = clampedDy >= 0.0f
                ? (1.0f + 0.12f * clampedDy)
                : (1.0f / (1.0f - 0.12f * clampedDy));
            float nextZ = Math.Clampf(this._xamlArtboardZoom * factor, 0.15f, 4.00f);
            this._xamlArtboardZoom = nextZ;
            this._xamlPanX = mp.X - beforeX * nextZ;
            this._xamlPanY = mp.Y - beforeY * nextZ;
            this.SetXamlArtboardZoom(nextZ);
            e.Handled = true;
            return;
        }

        // Scrollbar-like two-finger touchpad / wheel panning (vertical + horizontal; Shift+Wheel pans horizontally)
        float panStep = 48.0f;
        float panDx = dx * panStep;
        float panDy = dy * panStep;
        if (shift && Math.Absf(dx) < 0.0001f && Math.Absf(dy) > 0.0001f) {
            panDx = dy * panStep;
            panDy = 0.0f;
        }
        if (Math.Absf(panDx) > 0.0001f || Math.Absf(panDy) > 0.0001f) {
            this._xamlFitOnResize = false;
            this._xamlPendingRealFit = false;
            this._xamlPanX = this._xamlPanX + panDx;
            this._xamlPanY = this._xamlPanY + panDy;
            this.SyncXamlZoomButtonLabel();
            this.ApplyXamlArtboardTransform();
            e.Handled = true;
        }
    }

    public void UpdateXamlCodeFooterCaret() {
        if (this._xamlCodeStatusText == null) { return; }
        int ln = this.XamlCodeWorkbench != null ? (this.XamlCodeWorkbench.CaretLine + 1) : 1;
        int col = this.XamlCodeWorkbench != null ? (this.XamlCodeWorkbench.CaretColumn + 1) : 1;
        string prefix = this._xamlLiveParseOk ? ("✓ " + this._xamlLiveParseMsg) : ("⚠ " + this._xamlLiveParseMsg);
        string baseLine = prefix + "  |  Ln " + EditorMath.IntToStr(ln) + ", Col " + EditorMath.IntToStr(col);
        if (this._xamlCodeHoverInfo != null && this._xamlCodeHoverInfo.Length > 0) {
            baseLine = baseLine + "  ·  " + this._xamlCodeHoverInfo;
        }
        this._xamlCodeStatusText.Text = baseLine;
        this.BindThemeForeground(this._xamlCodeStatusText, this._xamlLiveParseOk ? "Theme.Success" : "Theme.Warning");
    }

    public void HostSetXamlLiveParseStatus(bool isValid, string statusMsg) {
        this._xamlLiveParseOk = isValid;
        this._xamlLiveParseMsg = (statusMsg != null && statusMsg.Length > 0) ? statusMsg : (isValid ? "Valid XAML" : "XML Incomplete");
        this.UpdateXamlCodeFooterCaret();
    }

    public void CollapseInnerStageTabBars() {
        if (this._xamlTabStripBar != null) {
            this._xamlTabStripBar.Visibility = Visibility.Collapsed;
        }
        if (this._xamlHostGrid != null) {
            this._xamlHostGrid.SetRowDefinitions("0,34,0,*,22");
        }
        if (this._codeTabBarScroll != null) {
            this._codeTabBarScroll.Visibility = Visibility.Collapsed;
        }
        if (this._codePaneHostGrid != null) {
            this._codePaneHostGrid.SetRowDefinitions("0,32,*,24");
        }
    }

    internal void OpenXamlSplitChoiceMenu(Button anchor) {
        var self = this;
        if (this._xamlSplitLayoutMenu != null && this._xamlSplitLayoutMenu.IsOpen &&
            this.IsSameElement(this._xamlSplitLayoutMenu.PlacementTarget, anchor)) {
            this._xamlSplitLayoutMenu.IsOpen = false;
            return;
        }
        if (this._xamlSplitLayoutMenu != null) {
            this._xamlSplitLayoutMenu.IsOpen = false;
            this._xamlSplitLayoutMenu.DisposeSubtree();
            this._xamlSplitLayoutMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        var miV = this.MakeStudioMenuItem("split_v", "Split Vertical (Side-by-Side)", "Alt+2", true, this._xamlSplitMode == 1, this._xamlSplitMode == 1 ? "Theme.AccentHover" : "Theme.TextSecondary");
        miV.Click += (object s2, RoutedEventArgs e2) => { self.SetXamlSplitViewMode(1); };
        cm.AddItem(miV);

        var miH = this.MakeStudioMenuItem("split_h", "Split Horizontal (Top / Bottom)", "Alt+3", true, this._xamlSplitMode == 2, this._xamlSplitMode == 2 ? "Theme.AccentHover" : "Theme.TextSecondary");
        miH.Click += (object s2, RoutedEventArgs e2) => { self.SetXamlSplitViewMode(2); };
        cm.AddItem(miH);

        cm.AddItem(this.MakeStudioMenuSeparator());

        bool canSwap = (this._xamlSplitMode == 1 || this._xamlSplitMode == 2);
        var miSwap = this.MakeStudioMenuItem("swap_panes", "Swap Design & Code Panes", "", true, this._xamlSplitSwapped && canSwap, (this._xamlSplitSwapped && canSwap) ? "Theme.AccentHover" : "Theme.TextMuted");
        miSwap.IsEnabled = canSwap;
        miSwap.Click += (object s2, RoutedEventArgs e2) => { self.ToggleXamlSplitSwap(); };
        cm.AddItem(miSwap);

        this._xamlSplitLayoutMenu = cm;
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    public void SetXamlSplitViewMode(int mode) {
        this._xamlSplitMode = EditorMath.Clampi(mode, 0, 3);
        if (this._btnXamlPillDesign != null) {
            bool on = (this._xamlSplitMode == 0);
            this.StyleRestrainedTogglePill(this._btnXamlPillDesign, on, true);
        }
        if (this._btnXamlPillSplit != null) {
            bool on = (this._xamlSplitMode == 1 || this._xamlSplitMode == 2);
            string spTxt = (this._xamlSplitMode == 2) ? "Split H" : (this._xamlSplitMode == 1 ? "Split V" : "Split");
            string spFg = on ? "Theme.TextPrimary" : "Theme.TextMuted";
            this.StyleRestrainedTogglePill(this._btnXamlPillSplit, on, true);
            this.SetDropdownButtonLabel(this._btnXamlPillSplit, spTxt, spFg);
        }
        if (this._btnXamlPillCode != null) {
            bool on = (this._xamlSplitMode == 3);
            this.StyleRestrainedTogglePill(this._btnXamlPillCode, on, true);
        }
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
        bool inDesignCanvas = showArtboard && !this._xamlInlinePreviewOn;

        if (this._xamlLeftToolStrip != null) {
            this._xamlLeftToolStrip.Visibility = inDesignCanvas ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._xamlBottomBreadcrumbBar != null) {
            this._xamlBottomBreadcrumbBar.Visibility = showArtboard ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._xamlContextSubBar != null) {
            this._xamlContextSubBar.Visibility = Visibility.Collapsed;
        }
        if (this._xamlArtboardEnvGroup != null) {
            this._xamlArtboardEnvGroup.Visibility = showArtboard ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._xamlSnapAlignGroup != null) {
            this._xamlSnapAlignGroup.Visibility = inDesignCanvas ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnXamlSwap != null) {
            this._btnXamlSwap.Visibility = showDivider ? Visibility.Visible : Visibility.Collapsed;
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

        if (this._btnXamlSplitMenu != null) {
            string spIcon = "split_v";
            string spLbl = "Split V";
            if (this._xamlSplitMode == 0) { spIcon = "split_ui"; spLbl = "Design"; }
            else if (this._xamlSplitMode == 2) { spIcon = "split_h"; spLbl = "Split H"; }
            else if (this._xamlSplitMode == 3) { spIcon = "split_code"; spLbl = "Code"; }
            this.SetIconDropdownButtonContent(this._btnXamlSplitMenu, spIcon, spLbl, "Theme.AccentHover", "Theme.TextSecondary");
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void RequestXamlInlinePreviewMode(bool enabled, bool forceReload) {
        string enc = this.EncodePayloadPair("boolVal", enabled ? "true" : "false") +
                     this.EncodePayloadPair("extra.enabled", enabled ? "1" : "0") +
                     this.EncodePayloadPair("extra.reload", forceReload ? "1" : "0");
        this.DispatchCommand("xaml_set_preview_mode", enc);
    }

    public void SyncXamlPreviewToggleVisual() {
        bool enabled = this._xamlInlinePreviewOn;
        bool isLight = (this._activeThemeId == "Light");
        bool isHc = (this._activeThemeId == "HighContrast");
        bool isMid = (this._activeThemeId == "Midnight");

        if (this._xamlPreviewToggleTrack != null) {
            if (enabled) {
                string liveBg = isLight ? "#FFDCFCE7" : (isHc ? "#FF002B12" : (isMid ? "#FF0A241A" : "#FF182D20"));
                string liveBd = isLight ? "#FF16A34A" : (isHc ? "#FF00FF66" : (isMid ? "#FF059669" : "#FF2A6641"));
                this._xamlPreviewToggleTrack.Background = new SolidColorBrush(liveBg);
                this._xamlPreviewToggleTrack.BorderBrush = new SolidColorBrush(liveBd);
            } else {
                this.BindThemeBackground(this._xamlPreviewToggleTrack, "Theme.BgCanvas");
                this.BindThemeBorder(this._xamlPreviewToggleTrack, "Theme.Border");
            }
        }
        if (this._xamlPreviewToggleLbl != null) {
            this._xamlPreviewToggleLbl.Text = enabled ? "Stop Inline" : "Inline";
            this._xamlPreviewToggleLbl.FontWeight = enabled ? "SemiBold" : "Normal";
            this._xamlPreviewToggleLbl.Margin = new Thickness(0.0f);
            if (enabled) {
                this.BindThemeForeground(this._xamlPreviewToggleLbl, "Theme.Success");
            } else {
                this.BindThemeForeground(this._xamlPreviewToggleLbl, "Theme.TextSecondary");
            }
        }
        if (this._xamlPreviewToggleKnob != null) {
            if (enabled) {
                this.BindThemeBackground(this._xamlPreviewToggleKnob, "Theme.Success");
                string knobBd = isLight ? "#FF15803D" : (isHc ? "#FF00FF66" : "#FF4CC75D");
                this._xamlPreviewToggleKnob.BorderBrush = new SolidColorBrush(knobBd);
            } else {
                this.BindThemeBackground(this._xamlPreviewToggleKnob, "Theme.AccentHover");
                this.BindThemeBorder(this._xamlPreviewToggleKnob, "Theme.Border");
            }
        }
    }

    public void HostSetXamlInlinePreviewMode(bool enabled) {
        bool wasEnabled = this._xamlInlinePreviewOn;
        if (enabled && !wasEnabled) {
            this.HostRememberPreviewEditFocus();
            this._preInlinePreviewSplitMode = this._xamlSplitMode;
            if (this._xamlSplitMode == 3) { this._xamlSplitMode = 1; }
            this.CancelXamlPenDraft();
            this.CancelXamlGradientDrag();
        }
        this._xamlInlinePreviewOn = enabled;
        if (!enabled && wasEnabled && this._preInlinePreviewSplitMode >= 0) {
            this._xamlSplitMode = this._preInlinePreviewSplitMode;
            this._preInlinePreviewSplitMode = -1;
        }
        if (this._btnInlineXamlLiveTree != null)
            this._btnInlineXamlLiveTree.Visibility = enabled ? Visibility.Visible : Visibility.Collapsed;
        if (!enabled) {
            this.HostResetLiveXamlTree("inline");
            this.HostClearXamlFocusGraph("inline");
        }
        this.SyncXamlLocaleButtons();
        if (!enabled) { this.HostSetXamlRenderDiagnostics(true, false, "", ""); }
        this.SyncXamlPreviewToggleVisual();
        if (this._btnXamlPreviewReload != null) {
            this._btnXamlPreviewReload.Visibility = enabled ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.XamlLiveCanvasHost != null) {
            this.XamlLiveCanvasHost.Visibility = enabled ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.Visibility = enabled ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._xamlPreviewOverlayWrap != null) {
            this._xamlPreviewOverlayWrap.Visibility = enabled ? Visibility.Visible : Visibility.Collapsed;
        }
        this.ApplyXamlSplitLayout();
        this.SyncXamlContextSubBar();
        if (enabled && this.XamlInlinePreviewSurface != null) {
            this.XamlInlinePreviewSurface.Focus();
        } else if (wasEnabled) {
            this.HostRestorePreviewEditFocus();
        }
    }

    public void SyncXamlToolStripVisualsOnly() {
        if (this._xamlToolFlyoutPopup != null && this._xamlToolFlyoutPopup.IsOpen && this._xamlOpenFlyoutToolId != this._xamlActiveTool) {
            this.CloseXamlToolFlyout();
        }
        string effTool = this._xamlActiveTool;
        if (effTool == "move3d") { effTool = "transform"; }
        else if (effTool == "pen_draw" || effTool == "gradient") { effTool = "shape"; }
        for (int i = 0; i < this._xamlToolButtons.Length && i < this._xamlToolIds.Length; i += 1) {
            bool active = (this._xamlToolIds[i] == effTool);
            this.StyleRestrainedTogglePill(this._xamlToolButtons[i], active, true);
            string ic = (this._xamlToolIcons != null && i < this._xamlToolIcons.Length) ? this._xamlToolIcons[i] : "cursor_select";
            if (active && this._xamlActiveTool == "move3d") { ic = "cube"; }
            else if (active && this._xamlActiveTool == "pen_draw") { ic = "pen"; }
            else if (active && this._xamlActiveTool == "gradient") { ic = "brush_bg"; }
            bool hasFly = (this._xamlToolHasFlyout != null && i < this._xamlToolHasFlyout.Length) ? this._xamlToolHasFlyout[i] : false;
            this.SetLeftStripToolVisual(this._xamlToolButtons[i], ic, active, hasFly);
        }
    }

    public void ActivateXamlShapeSubTool(string shapeKind, string iconName) {
        int sIdx = this.FindLeftStripToolIndex("shape");
        if (sIdx >= 0 && sIdx < this._xamlToolKinds.Length) {
            this._xamlToolKinds[sIdx] = shapeKind;
            this._xamlToolIcons[sIdx] = iconName;
        }
        this._xamlDrawControlKind = shapeKind;
        this.SelectXamlModalTool("shape");
    }

    public void ActivateXamlPanelSubTool(string panelKind, string iconName) {
        int pIdx = this.FindLeftStripToolIndex("panel");
        if (pIdx >= 0 && pIdx < this._xamlToolKinds.Length) {
            this._xamlToolKinds[pIdx] = panelKind;
            this._xamlToolIcons[pIdx] = iconName;
        }
        this._xamlDrawControlKind = panelKind;
        this.SelectXamlModalTool("panel");
    }

    public string PrimaryBindableXamlPropForTag(string tag) {
        if (tag == null || tag.Length == 0) { return ""; }
        if (tag == "TextBlock" || tag == "TextBox") { return "Text"; }
        if (tag == "Button" || tag == "ToggleButton" || tag == "RadioButton" || tag == "ContentControl" || tag == "Label") { return "Content"; }
        if (tag == "CheckBox") { return "IsChecked"; }
        if (tag == "ProgressBar" || tag == "Slider") { return "Value"; }
        if (tag == "ItemsControl" || tag == "ListBox" || tag == "ComboBox" || tag == "TabControl") { return "ItemsSource"; }
        if (tag == "Image") { return "Source"; }
        if (tag == "Expander") { return "Header"; }
        return "";
    }

    public void SyncXamlSelectionActionsPosition() {
        if (this._xamlArtboardOuterWrap == null || this._xamlFloatingContextBar == null ||
            this._xamlFloatingContextBar.Visibility != Visibility.Visible) { return; }
        float w = this._xamlArtboardOuterWrap.ActualWidth;
        float h = this._xamlArtboardOuterWrap.ActualHeight;
        if (w < 20.0f || h < 20.0f) { return; }
        float pillW = this._xamlFloatingContextBar.ActualWidth;
        float pillH = Math.Maxf(24.0f, this._xamlFloatingContextBar.ActualHeight);
        float x = 6.0f;
        float y = 6.0f;
        if (this._xamlAdornerVisible && this._xamlAdornerElemId >= 0 && this._xamlActiveTool == "select") {
            float z = Math.Maxf(0.05f, this._xamlArtboardZoom);
            x = this._xamlPanX + this._xamlAdornerX * z;
            float top = this._xamlPanY + this._xamlAdornerY * z;
            float bottom = top + this._xamlAdornerH * z;
            y = top - pillH - 5.0f;
            if (y < 5.0f && bottom + pillH + 5.0f < h) { y = bottom + 5.0f; }
        }
        x = Math.Clampf(x, 4.0f, Math.Maxf(4.0f, w - pillW - 4.0f));
        y = Math.Clampf(y, 4.0f, Math.Maxf(4.0f, h - pillH - 4.0f));
        var m = this._xamlFloatingContextBar.Margin;
        if (Math.Absf(m.Left - x) > 0.5f || Math.Absf(m.Top - y) > 0.5f) {
            this._xamlFloatingContextBar.Margin = new Thickness(x, y, 0.0f, 0.0f);
        }
    }

    public void SyncXamlContextSubBar() {
        if (this._xamlContextToolSlot == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlContextToolSlot);
        if (this._xamlInlinePreviewOn) {
            if (this._xamlFloatingContextBar != null) { this._xamlFloatingContextBar.Visibility = Visibility.Collapsed; }
            return;
        }
        if (this._xamlFloatingContextBar != null) {
            this._xamlFloatingContextBar.Visibility = Visibility.Collapsed;
        }
        var self = this;
        string tool = this._xamlActiveTool == null ? "select" : this._xamlActiveTool;
        if (tool == "shape") {
            if (this._xamlFloatingContextBar != null) { this._xamlFloatingContextBar.Visibility = Visibility.Visible; }
            var lbl = new TextBlock("Shape:");
            lbl.FontSize = 10.5f;
            lbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lbl, "Theme.TextMuted");
            this._xamlContextToolSlot.AddChild(lbl);
            string[] sks = new string[3]; sks[0] = "Rectangle"; sks[1] = "Ellipse"; sks[2] = "Line";
            string[] sic = new string[3]; sic[0] = "shape_rect"; sic[1] = "shape_ellipse"; sic[2] = "shape_line";
            string[] slb = new string[3]; slb[0] = "Rect (R)"; slb[1] = "Ellipse (O)"; slb[2] = "Line (L)";
            for (int i = 0; i < 3; i += 1) {
                string ck = sks[i]; string ci = sic[i];
                bool on = (this._xamlDrawControlKind == ck);
                var pb = this.MakeTinyButton(slb[i], "Draw <" + ck + ">", on ? "Theme.BgToggleActive" : "Theme.Transparent", on ? "Theme.TextPrimary" : "Theme.TextSecondary", "");
                pb.Height = 19.0f;
                pb.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
                this.StyleRestrainedTogglePill(pb, on, true);
                pb.Click += (object s, RoutedEventArgs e) => { self.ActivateXamlShapeSubTool(ck, ci); };
                this._xamlContextToolSlot.AddChild(pb);
            }
            return;
        }
        if (tool == "pen_draw") {
            if (this._xamlFloatingContextBar != null) { this._xamlFloatingContextBar.Visibility = Visibility.Visible; }
            string tTag = (this._xamlPenTargetTag != null && this._xamlPenTargetTag.Length > 0) ? this._xamlPenTargetTag : "";
            int pts = this._xamlPenXs != null ? this._xamlPenXs.Length : 0;
            string headTxt = tTag.Length > 0 ? ("Pen → " + tTag) : "Pen (No Target)";
            var badge = new TextBlock(headTxt);
            badge.FontSize = 10.5f;
            badge.FontWeight = "SemiBold";
            badge.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(badge, tTag.Length > 0 ? "Theme.AccentHover" : "Theme.Warning");
            this._xamlContextToolSlot.AddChild(badge);
            if (pts >= 2) {
                var btnDone = this.MakeTinyButton("Finish (" + EditorMath.IntToStr(pts) + ")", "Commit open Path (Enter / Double-Click)", "Theme.AccentSubtle", "Theme.AccentHover", "");
                btnDone.Height = 19.0f;
                btnDone.Click += (object s, RoutedEventArgs e) => { self.CommitXamlPenDraft(false); };
                this._xamlContextToolSlot.AddChild(btnDone);
                var btnClose = this.MakeTinyButton("Close", "Close Path loop", "Theme.BgInput", "Theme.Success", "");
                btnClose.Height = 19.0f;
                btnClose.Click += (object s, RoutedEventArgs e) => { self.CommitXamlPenDraft(true); };
                this._xamlContextToolSlot.AddChild(btnClose);
                var btnCancel = this.MakeTinyButton("Cancel", "Cancel Pen draft (Esc)", "Theme.BgInput", "Theme.TextMuted", "");
                btnCancel.Height = 19.0f;
                btnCancel.Click += (object s, RoutedEventArgs e) => { self.CancelXamlPenDraft(); };
                this._xamlContextToolSlot.AddChild(btnCancel);
            } else {
                if (tTag != "Canvas") {
                    var btnAddCanvas = this.MakeTinyButton("+ Canvas", "Insert a <Canvas> container for absolute vector drawing", "Theme.BgInput", "Theme.AccentHover", "");
                    btnAddCanvas.Height = 19.0f;
                    btnAddCanvas.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("xaml_insert_control", self.EncodePayloadPair("textPayload", "Canvas"));
                    };
                    this._xamlContextToolSlot.AddChild(btnAddCanvas);
                }
                var hint = new TextBlock("Click: corner · Drag: Bézier · Alt: break · DblClick/Enter: finish · Backspace: undo");
                hint.FontSize = 10.0f;
                hint.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(hint, "Theme.TextMuted");
                this._xamlContextToolSlot.AddChild(hint);
            }
            return;
        }
        if (tool == "gradient") {
            if (this._xamlFloatingContextBar != null) { this._xamlFloatingContextBar.Visibility = Visibility.Visible; }
            string gTag = (this._xamlAdornerTag != null && this._xamlAdornerTag.Length > 0) ? this._xamlAdornerTag : "";
            if (this.XamlGradientHandlesAvailable()) {
                int stopCnt = this._xamlGradOffsets != null ? this._xamlGradOffsets.Length : 0;
                var badge = new TextBlock("Gradient (" + gTag + " · " + EditorMath.IntToStr(stopCnt) + " stops)");
                badge.FontSize = 10.5f;
                badge.FontWeight = "SemiBold";
                badge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(badge, "Theme.AccentHover");
                this._xamlContextToolSlot.AddChild(badge);

                var btnDelStop = this.MakeTinyButton("Del Stop", "Delete selected gradient stop (Delete)", "Theme.BgInput", "Theme.Danger", "");
                btnDelStop.Height = 19.0f;
                btnDelStop.IsEnabled = this._xamlGradPicked >= 0 && stopCnt > 2;
                btnDelStop.Click += (object s, RoutedEventArgs e) => {
                    if (self._xamlGradPicked >= 0 && self._xamlGradOffsets != null && self._xamlGradOffsets.Length > 2) {
                        self.RequestXamlGradientStop("remove", self._xamlGradPicked, 0.0f, 0.0f);
                    }
                };
                this._xamlContextToolSlot.AddChild(btnDelStop);

                var btnDoneGrad = this.MakeTinyButton("Done", "Exit Gradient tool (Esc)", "Theme.AccentSubtle", "Theme.AccentHover", "");
                btnDoneGrad.Height = 19.0f;
                btnDoneGrad.Click += (object s, RoutedEventArgs e) => { self.SelectXamlModalTool("select"); };
                this._xamlContextToolSlot.AddChild(btnDoneGrad);

                var hint = new TextBlock("Drag stops & axis ends · Click line: +stop · Edit colors in Inspector Brush");
                hint.FontSize = 10.0f;
                hint.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(hint, "Theme.TextMuted");
                this._xamlContextToolSlot.AddChild(hint);
            } else if (this._xamlGradCreateToken != null && this._xamlGradCreateToken.Length > 0) {
                var badge = new TextBlock("Gradient → <" + gTag + ">");
                badge.FontSize = 10.5f;
                badge.FontWeight = "SemiBold";
                badge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(badge, "Theme.AccentHover");
                this._xamlContextToolSlot.AddChild(badge);

                var btnH = this.MakeTinyButton("+ Linear →", "Apply horizontal LinearGradientBrush", "Theme.AccentSubtle", "Theme.AccentHover", "");
                btnH.Height = 19.0f;
                btnH.Click += (object s, RoutedEventArgs e) => { self.ApplyPresetXamlCanvasGradient(0); };
                this._xamlContextToolSlot.AddChild(btnH);

                var btnV = this.MakeTinyButton("+ Linear ↓", "Apply vertical LinearGradientBrush", "Theme.BgInput", "Theme.TextPrimary", "");
                btnV.Height = 19.0f;
                btnV.Click += (object s, RoutedEventArgs e) => { self.ApplyPresetXamlCanvasGradient(1); };
                this._xamlContextToolSlot.AddChild(btnV);

                var btnD = this.MakeTinyButton("+ Linear ↘", "Apply diagonal LinearGradientBrush", "Theme.BgInput", "Theme.TextPrimary", "");
                btnD.Height = 19.0f;
                btnD.Click += (object s, RoutedEventArgs e) => { self.ApplyPresetXamlCanvasGradient(2); };
                this._xamlContextToolSlot.AddChild(btnD);

                var hint = new TextBlock("Or drag across element on canvas to draw gradient angle");
                hint.FontSize = 10.0f;
                hint.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(hint, "Theme.TextMuted");
                this._xamlContextToolSlot.AddChild(hint);
            } else {
                string msg = gTag.Length > 0
                    ? ("Gradient: <" + gTag + "> cannot use inline gradient (select Border / Shape / Path / Panel, or edit Brush in Inspector)")
                    : "Gradient (D): Click a Border, Shape, Path, or Panel on canvas, then drag or click + Linear";
                var warn = new TextBlock(msg);
                warn.FontSize = 10.5f;
                warn.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(warn, "Theme.Warning");
                this._xamlContextToolSlot.AddChild(warn);
            }
            return;
        }
        if (tool == "panel") {
            if (this._xamlFloatingContextBar != null) { this._xamlFloatingContextBar.Visibility = Visibility.Visible; }
            var lbl = new TextBlock("Container:");
            lbl.FontSize = 10.5f;
            lbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lbl, "Theme.TextMuted");
            this._xamlContextToolSlot.AddChild(lbl);
            string[] pks = new string[4]; pks[0] = "Grid"; pks[1] = "Border"; pks[2] = "StackPanel"; pks[3] = "Canvas";
            string[] pic = new string[4]; pic[0] = "layout_grid"; pic[1] = "shape_border"; pic[2] = "widget_stack"; pic[3] = "layout_canvas";
            for (int i = 0; i < 4; i += 1) {
                string ck = pks[i]; string ci = pic[i];
                bool on = (this._xamlDrawControlKind == ck);
                var pb = this.MakeTinyButton(ck, "Draw <" + ck + ">", on ? "Theme.BgToggleActive" : "Theme.Transparent", on ? "Theme.TextPrimary" : "Theme.TextSecondary", "");
                pb.Height = 19.0f;
                pb.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
                this.StyleRestrainedTogglePill(pb, on, true);
                pb.Click += (object s, RoutedEventArgs e) => { self.ActivateXamlPanelSubTool(ck, ci); };
                this._xamlContextToolSlot.AddChild(pb);
            }
            return;
        }
        if (tool == "direct" && this._xamlAdornerVisible && this._xamlAdornerElemId >= 0 && this._xamlAdornerTag == "Path") {
            if (this._xamlFloatingContextBar != null) { this._xamlFloatingContextBar.Visibility = Visibility.Visible; }
            if (this.HasXamlPathVertexHandles()) {
                int ptCount = this._xamlPathEditXs != null ? this._xamlPathEditXs.Length : 0;
                int selPt = this._xamlPathSelectedVertex;
                bool hasSel = selPt >= 0 && selPt < ptCount;
                var pBadge = new TextBlock("Path Edit (" + EditorMath.IntToStr(ptCount) + " pts)");
                pBadge.FontSize = 10.5f;
                pBadge.FontWeight = "SemiBold";
                pBadge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(pBadge, "Theme.AccentHover");
                this._xamlContextToolSlot.AddChild(pBadge);

                var btnSmooth = this.MakeTinyButton("Smooth/Corner", "Toggle selected vertex between smooth Bézier and sharp corner (or double-click point)", "Theme.BgInput", "Theme.TextPrimary", "");
                btnSmooth.Height = 19.0f;
                btnSmooth.IsEnabled = hasSel;
                btnSmooth.Click += (object s, RoutedEventArgs e) => {
                    if (self._xamlPathSelectedVertex >= 0) {
                        self.RequestXamlPathOp("toggle_smooth", self._xamlPathSelectedVertex, -1, 0.5f);
                    }
                };
                this._xamlContextToolSlot.AddChild(btnSmooth);

                var btnDelPt = this.MakeTinyButton("Del Point", "Delete selected vertex (Delete / Backspace)", "Theme.BgInput", "Theme.Danger", "");
                btnDelPt.Height = 19.0f;
                btnDelPt.IsEnabled = hasSel && ptCount > 2;
                btnDelPt.Click += (object s, RoutedEventArgs e) => {
                    if (self._xamlPathSelectedVertex >= 0 && self._xamlPathEditXs != null && self._xamlPathEditXs.Length > 2) {
                        int dIdx = self._xamlPathSelectedVertex;
                        self._xamlPathSelectedVertex = dIdx > 0 ? (dIdx - 1) : 0;
                        self.RequestXamlPathOp("delete_vertex", dIdx, -1, 0.5f);
                    }
                };
                this._xamlContextToolSlot.AddChild(btnDelPt);

                var btnCloseToggle = this.MakeTinyButton(this._xamlPathIsClosed ? "Open Path" : "Close Path (Z)", "Toggle closed loop (Z) on Path", "Theme.BgInput", "Theme.Success", "");
                btnCloseToggle.Height = 19.0f;
                btnCloseToggle.Click += (object s, RoutedEventArgs e) => {
                    self.RequestXamlPathOp("toggle_close", -1, -1, 0.5f);
                };
                this._xamlContextToolSlot.AddChild(btnCloseToggle);

                var btnDonePath = this.MakeTinyButton("Done", "Exit Path Edit mode (Esc / Enter)", "Theme.AccentSubtle", "Theme.AccentHover", "");
                btnDonePath.Height = 19.0f;
                btnDonePath.Click += (object s, RoutedEventArgs e) => { self.SelectXamlModalTool("select"); };
                this._xamlContextToolSlot.AddChild(btnDonePath);

                var pHint = new TextBlock("Click edge: +point · DblClick point: smooth/corner · Del: remove");
                pHint.FontSize = 10.0f;
                pHint.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(pHint, "Theme.TextMuted");
                this._xamlContextToolSlot.AddChild(pHint);
                return;
            }
            var roBadge = new TextBlock("<Path> (Stretch/Transform locked)");
            roBadge.FontSize = 10.5f;
            roBadge.FontWeight = "SemiBold";
            roBadge.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(roBadge, "Theme.Warning");
            this._xamlContextToolSlot.AddChild(roBadge);

            var btnMakeEd = this.MakeTinyButton("Make Editable (Stretch=None)", "Convert Path Stretch to None with explicit size so vertices can be edited directly", "Theme.AccentSubtle", "Theme.AccentHover", "");
            btnMakeEd.Height = 19.0f;
            btnMakeEd.Click += (object s, RoutedEventArgs e) => { self.RequestMakeXamlPathEditable(); };
            this._xamlContextToolSlot.AddChild(btnMakeEd);
            return;
        }
        // Selection mode: surface inline Align & Distribute icons directly when 2+ elements are selected!
        if (this._xamlMultiSelIds != null && this._xamlMultiSelIds.Length >= 2) {
            if (this._xamlFloatingContextBar != null) { this._xamlFloatingContextBar.Visibility = Visibility.Visible; }
            var selLbl = new TextBlock(EditorMath.IntToStr(this._xamlMultiSelIds.Length) + " selected");
            selLbl.FontSize = 10.5f;
            selLbl.FontWeight = "SemiBold";
            selLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(selLbl, "Theme.AccentHover");
            this._xamlContextToolSlot.AddChild(selLbl);
            string[] aIc = new string[6]; aIc[0] = "align_left"; aIc[1] = "align_center_h"; aIc[2] = "align_right"; aIc[3] = "align_top"; aIc[4] = "align_center_v"; aIc[5] = "align_bottom";
            string[] aTp = new string[6]; aTp[0] = "Align Left"; aTp[1] = "Align Center H"; aTp[2] = "Align Right"; aTp[3] = "Align Top"; aTp[4] = "Align Center V"; aTp[5] = "Align Bottom";
            for (int i = 0; i < 6; i += 1) {
                var ab = this.MakeTopBarIconBtn(aIc[i], aTp[i], "", i);
                ab.Width = 20.0f; ab.Height = 20.0f;
                this._xamlContextToolSlot.AddChild(ab);
            }
            if (this._xamlMultiSelIds.Length >= 3) {
                var dh = this.MakeTopBarIconBtn("dist_h", "Distribute Horizontally", "dist_h", -1);
                dh.Width = 20.0f; dh.Height = 20.0f;
                var dv = this.MakeTopBarIconBtn("dist_v", "Distribute Vertically", "dist_v", -1);
                dv.Width = 20.0f; dv.Height = 20.0f;
                this._xamlContextToolSlot.AddChild(dh);
                this._xamlContextToolSlot.AddChild(dv);
            }
            return;
        }
        if (tool == "select" && this._xamlAdornerVisible && this._xamlAdornerElemId >= 0 && this._xamlAdornerTag != null && this._xamlAdornerTag.Length > 0) {
            if (this._xamlFloatingContextBar != null && !this._xamlVsmRecording) { this._xamlFloatingContextBar.Visibility = Visibility.Visible; }
            string who = "<" + this._xamlAdornerTag + ">";
            if (this._xamlDomNodeIds != null && this._xamlDomNodeNames != null) {
                for (int ix = 0; ix < this._xamlDomNodeIds.Length && ix < this._xamlDomNodeNames.Length; ix += 1) {
                    if (this._xamlDomNodeIds[ix] == this._xamlAdornerElemId && this._xamlDomNodeNames[ix].Length > 0) {
                        who = who + "  #" + this._xamlDomNodeNames[ix];
                        break;
                    }
                }
            }
            var tagBadge = new TextBlock(who);
            tagBadge.MaxWidth = 116.0f;
            tagBadge.TextTrimming = TextTrimming.CharacterEllipsis;
            tagBadge.SetToolTip(who);
            tagBadge.FontSize = 10.5f;
            tagBadge.FontWeight = "SemiBold";
            tagBadge.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(tagBadge, "Theme.AccentHover");
            this._xamlContextToolSlot.AddChild(tagBadge);

            if (this._xamlAdornerTag == "Path") {
                if (this.IsSelectedPathEditable()) {
                    var btnEditP = this.MakeTinyButton("Edit Path (A)", "Enter Path vertex & Bézier editing mode (or double-click Path)", "Theme.AccentSubtle", "Theme.AccentHover", "");
                    btnEditP.Height = 19.0f;
                    btnEditP.Click += (object s, RoutedEventArgs e) => { self.SelectXamlModalTool("direct"); };
                    this._xamlContextToolSlot.AddChild(btnEditP);
                } else {
                    var btnMkP = this.MakeTinyButton("Make Editable", "Convert Path Stretch to None and edit vertices", "Theme.AccentSubtle", "Theme.AccentHover", "");
                    btnMkP.Height = 19.0f;
                    btnMkP.Click += (object s, RoutedEventArgs e) => { self.RequestMakeXamlPathEditable(); };
                    this._xamlContextToolSlot.AddChild(btnMkP);
                }
            }

            string primProp = this.PrimaryBindableXamlPropForTag(this._xamlAdornerTag);
            if (primProp.Length > 0) {
                int capElem = this._xamlAdornerElemId;
                string capProp = primProp;
                var btnBind = this.MakeTinyButton("Bind " + primProp, "Open Binding Builder for " + primProp + " (Design Data & ViewModel)", "Theme.BgInput", "Theme.AccentHover", "");
                btnBind.Height = 19.0f;
                btnBind.Click += (object s, RoutedEventArgs e) => {
                    string curV = self.FindStagedXamlPropVal(capProp, "");
                    self.OpenXamlBindingBuilderPopup(btnBind, capElem, capProp, curV);
                };
                this._xamlContextToolSlot.AddChild(btnBind);
            }

            var btnWrap = this.MakeTinyButton("Wrap Grid", "Wrap selected element in a <Grid> (Ctrl+G)", "Theme.BgInput", "Theme.TextSecondary", "");
            btnWrap.Height = 19.0f;
            btnWrap.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "Grid"));
            };
            this._xamlContextToolSlot.AddChild(btnWrap);

            var btnData = this.MakeTinyButton("Data", "Open Design Data tab to add fields or drag-bind to canvas", "Theme.BgInput", "Theme.TextSecondary", "");
            btnData.Height = 19.0f;
            btnData.Click += (object s, RoutedEventArgs e) => { self.OpenDockedXamlDataTab(); };
            this._xamlContextToolSlot.AddChild(btnData);
            return;
        }
        if (tool == "move3d") {
            if (this._xamlFloatingContextBar != null) { this._xamlFloatingContextBar.Visibility = Visibility.Visible; }
            var moveHelp = new TextBlock(this._xamlSbScrubPreviewActive || this._xamlSbPlaying || this._xamlVsmRecording || this._xamlArtboardRecActive
                ? "3D Move: leave the timeline preview or recording to edit base values"
                : "3D Move: select a CompositeTransform3D, then drag X/Y/Z • Shift snaps • Esc cancels");
            moveHelp.FontSize = 10.5f;
            moveHelp.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(moveHelp, "Theme.TextMuted");
            this._xamlContextToolSlot.AddChild(moveHelp);
            return;
        }
        string modeDesc = tool == "direct" ? "Direct Select (A) — Pierce containers & edit <Path> vertices"
            : (tool == "transform" ? "Transform (E) — RenderTransform without layout reflow"
            : (tool == "styledropper" ? "Style Dropper (K) — Click element to copy/apply appearance"
            : (tool == "zoom" ? "Zoom (Z) — Click in · Alt+Click out · Drag to fit"
            : (tool == "pan" ? "Pan (H / Space) — Drag to pan · Double-click to reset"
            : "Select (V) — Alt+Drag clones Canvas child / swaps Grid cell"))));
        var descTb = new TextBlock(modeDesc);
        descTb.FontSize = 10.5f;
        descTb.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(descTb, "Theme.TextMuted");
        this._xamlContextToolSlot.AddChild(descTb);
    }

    public void SelectXamlModalTool(string toolId) {
        string nextTool = (toolId == null || toolId.Length == 0) ? "select" : toolId;
        if (nextTool == "eyedropper") {
            this.StartXamlColorEyedropper("brush");
            return;
        }
        if (this._xamlEyedropperActive) {
            this._xamlEyedropperActive = false;
            if (this._xamlEyedropperOverlay != null) {
                this._xamlEyedropperOverlay.Visibility = Visibility.Collapsed;
            }
            this.SyncXamlEyedropperButtons();
        }
        if (nextTool != this._xamlActiveTool) {
            this.CancelXaml3DMove();
            this.CancelXamlPenDraft(); this.CancelXamlGradientDrag();
        }
        this._xamlActiveTool = nextTool;
        this.SyncXamlToolStripVisualsOnly();
        this.SyncXamlContextSubBar();
        if ((nextTool == "pen_draw" && (this._xamlPenTargetToken == null || this._xamlPenTargetToken.Length == 0)) ||
            (nextTool == "gradient" && (this._xamlGradEditToken == null || this._xamlGradEditToken.Length == 0))) {
            this.DispatchCommand("xaml_refresh_bounds", "");
        }
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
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
            this.ApplyFlatIconToggleVisual(this._btnXamlBackdrop, "scene", enabled, 13.0f);
        }
        if (this._btnXamlBackdropPill != null) {
            this.StyleActionToggleButton(this._btnXamlBackdropPill, enabled);
            this._btnXamlBackdropPill.Width = 26.0f;
            this._btnXamlBackdropPill.Height = 22.0f;
            this._btnXamlBackdropPill.Padding = new Thickness(0.0f);
            this.SetPureIconButtonContent(
                this._btnXamlBackdropPill,
                "scene",
                enabled ? "Theme.AccentHover" : "Theme.TextSecondary",
                12.5f);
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
        if (this._xamlInlinePreviewOn || this._inPlacePlayActive ||
            (this._xamlPreviewEnvMenu != null && this._xamlPreviewEnvMenu.IsOpen)) { return; }
        if (e.Key == KeyCode.Escape && this.CancelXaml3DMove()) { e.Handled = true; return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
        if (alt) {
            if (e.Key == KeyCode.D1) { this.SetXamlSplitViewMode(0); e.Handled = true; return; }
            if (e.Key == KeyCode.D2) { this.SetXamlSplitViewMode(1); e.Handled = true; return; }
            if (e.Key == KeyCode.D3) { this.SetXamlSplitViewMode(2); e.Handled = true; return; }
            if (e.Key == KeyCode.D4) { this.SetXamlSplitViewMode(3); e.Handled = true; return; }
        }
        if (this._xamlLocaleRtl && ((ctrl && (e.Key == KeyCode.D || e.Key == KeyCode.G)) ||
            (shift && !ctrl && !alt && e.Key == KeyCode.A) ||
            e.Key == KeyCode.Delete || e.Key == KeyCode.Left || e.Key == KeyCode.Right ||
            e.Key == KeyCode.Up || e.Key == KeyCode.Down)) {
            e.Handled = true;
            return;
        }
        if (shift && !ctrl && !alt && e.Key == KeyCode.A) {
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
            this._xamlPanX = 44.0f;
            this._xamlPanY = 44.0f;
            this.SetXamlArtboardZoom(1.0f);
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.D1) {
            this.FitXamlArtboardToView();
            e.Handled = true;
            return;
        }
        if (ctrl && shift && !alt && e.Key == KeyCode.M) {
            this.ToggleXamlSpacingAdorners();
            e.Handled = true;
            return;
        }
        if (!ctrl && !alt && this.HandleXamlDrawingKey(e)) { e.Handled = true; return; }
        if (!ctrl && !alt && this.HandleXamlPathEditKey(e)) { e.Handled = true; return; }
        if (e.Key == KeyCode.Escape) {
            if (this._xamlPathDragIndex >= 0) { this.CancelXamlPathVertexDrag(); e.Handled = true; return; }
            if (this._xamlZoomPickActive) {
                this._xamlZoomPickActive = false;
                if (this.XamlAdornerCanvas != null) {
                    this.XamlAdornerCanvas.ReleaseMouseCapture();
                    this.XamlAdornerCanvas.InvalidateDraw();
                }
                e.Handled = true;
                return;
            }
            if (this._xamlDragActive || this._xamlMarqueeSelectActive || this._xamlFlowDragActive ||
                this._xamlXfDragActive || this._xamlRotateDragActive || this._xamlPivotDragActive ||
                this._xamlLayoutLockedCueActive) {
                if (this._xamlDragActive || this._xamlXfDragActive) {
                    this._xamlAdornerX = this._xamlDragOrigX;
                    this._xamlAdornerY = this._xamlDragOrigY;
                    this._xamlAdornerW = this._xamlDragOrigW;
                    this._xamlAdornerH = this._xamlDragOrigH;
                }
                if (this._xamlRotateDragActive) {
                    this._xamlAdornerAngleDeg = this._xamlRotateOrigDeg;
                    this.PreviewLiveRotateOnArtboard(this._xamlRotateOrigDeg, this._xamlAdornerPivotX, this._xamlAdornerPivotY);
                }
                this._xamlDragActive = false;
                this._xamlCanvasCloneSource = -1;
                this._xamlGridAltDrag = false;
                this._xamlDragMoved = false;
                this._xamlMarqueeSelectActive = false;
                this._xamlMarqueeMoved = false;
                this._xamlFlowDragActive = false;
                this._xamlFlowSlotVisible = false;
                this._xamlXfDragActive = false;
                this._xamlRotateDragActive = false;
                this._xamlPivotDragActive = false;
                this._xamlLayoutLockedCueActive = false;
                this._xamlLayoutLockedCueText = "";
                this._xamlLiveHasGuideX = false;
                this._xamlLiveHasGuideY = false;
                if (this.XamlAdornerCanvas != null) {
                    this.XamlAdornerCanvas.ReleaseMouseCapture();
                    this.XamlAdornerCanvas.InvalidateDraw();
                }
                e.Handled = true;
                return;
            }
            if (this._xamlToolFlyoutPopup != null && this._xamlToolFlyoutPopup.IsOpen) {
                this.CloseXamlToolFlyout();
                e.Handled = true;
                return;
            }
            if (this._xamlInlineEditActive) {
                this.CancelXamlInlineTextEdit();
                e.Handled = true;
                return;
            }
            if (this._xamlActiveTool != "select") {
                this.SelectXamlModalTool("select");
                e.Handled = true;
                return;
            }
            if (this._xamlIsolationActive) {
                this.DispatchCommand("xaml_exit_template_scope", "");
                e.Handled = true;
                return;
            }
        }
        if (!ctrl && !alt) {
            if (e.Key == KeyCode.Space) { this._xamlSpaceHeld = true; e.Handled = true; return; }
            if (e.Key == KeyCode.V) { this.SelectXamlModalTool("select"); e.Handled = true; return; }
            if (e.Key == KeyCode.A) { this.SelectXamlModalTool("direct"); e.Handled = true; return; }
            if (e.Key == KeyCode.E) { this.SelectXamlModalTool("transform"); e.Handled = true; return; }
            if (e.Key == KeyCode.H) { this.SelectXamlModalTool("pan"); e.Handled = true; return; }
            if (e.Key == KeyCode.Z) { this.SelectXamlModalTool("zoom"); e.Handled = true; return; }
            if (!shift && e.Key == KeyCode.F) { this.FitXamlSelectionToView(); e.Handled = true; return; }
            if (e.Key == KeyCode.I) { this.SelectXamlModalTool("eyedropper"); e.Handled = true; return; }
            if (e.Key == KeyCode.K) { this.SelectXamlModalTool("styledropper"); e.Handled = true; return; }
            if (e.Key == KeyCode.R) { this.ActivateXamlShapeSubTool("Rectangle", "shape_rect"); e.Handled = true; return; }
            if (e.Key == KeyCode.O) { this.ActivateXamlShapeSubTool("Ellipse", "shape_ellipse"); e.Handled = true; return; }
            if (e.Key == KeyCode.L) { this.ActivateXamlShapeSubTool("Line", "shape_line"); e.Handled = true; return; }
            if (e.Key == KeyCode.M) {
                int sIdx = this.FindLeftStripToolIndex("shape");
                this._xamlDrawControlKind = (sIdx >= 0 && sIdx < this._xamlToolKinds.Length && this._xamlToolKinds[sIdx].Length > 0) ? this._xamlToolKinds[sIdx] : "Rectangle";
                this.SelectXamlModalTool("shape"); e.Handled = true; return;
            }
            if (e.Key == KeyCode.P) { this.SelectXamlModalTool("pen_draw"); e.Handled = true; return; }
            if (e.Key == KeyCode.D) { this.SelectXamlModalTool("gradient"); e.Handled = true; return; }
            if (e.Key == KeyCode.G) {
                int gIdx = this.FindLeftStripToolIndex("panel");
                this._xamlDrawControlKind = (gIdx >= 0 && gIdx < this._xamlToolKinds.Length && this._xamlToolKinds[gIdx].Length > 0) ? this._xamlToolKinds[gIdx] : "Grid";
                this.SelectXamlModalTool("panel"); e.Handled = true; return;
            }
            if (e.Key == KeyCode.B) {
                int bIdx = this.FindLeftStripToolIndex("button");
                this._xamlDrawControlKind = (bIdx >= 0 && bIdx < this._xamlToolKinds.Length && this._xamlToolKinds[bIdx].Length > 0) ? this._xamlToolKinds[bIdx] : "Button";
                this.SelectXamlModalTool("button"); e.Handled = true; return;
            }
            if (e.Key == KeyCode.T) {
                int tIdx = this.FindLeftStripToolIndex("button");
                if (tIdx >= 0 && tIdx < this._xamlToolKinds.Length) {
                    this._xamlToolKinds[tIdx] = "TextBlock";
                    this._xamlToolIcons[tIdx] = "widget_text";
                }
                this._xamlDrawControlKind = "TextBlock";
                this.SelectXamlModalTool("button"); e.Handled = true; return;
            }
            if (e.Key == KeyCode.U) {
                int uIdx = this.FindLeftStripToolIndex("media");
                this._xamlDrawControlKind = (uIdx >= 0 && uIdx < this._xamlToolKinds.Length && this._xamlToolKinds[uIdx].Length > 0) ? this._xamlToolKinds[uIdx] : "Image";
                this.SelectXamlModalTool("media"); e.Handled = true; return;
            }
            if (e.Key == KeyCode.Delete) {
                this.DispatchCommand("xaml_delete_selected", "");
                e.Handled = true;
                return;
            }
            if (this._xamlAdornerVisible && !this._xamlAdornerLocked && this._xamlAdornerElemId >= 0) {
                float step = shift ? 8.0f : 1.0f;
                float ndx = 0.0f;
                float ndy = 0.0f;
                if (e.Key == KeyCode.Left) { ndx = -step; }
                else if (e.Key == KeyCode.Right) { ndx = step; }
                else if (e.Key == KeyCode.Up) { ndy = -step; }
                else if (e.Key == KeyCode.Down) { ndy = step; }
                if (ndx != 0.0f || ndy != 0.0f) {
                    float stW = this.GetEffectiveXamlStageWidth();
                    float stH = this.GetEffectiveXamlStageHeight();
                    string encN = this.EncodePayloadPair("xamlResizeDx", this.FloatToStr(ndx)) +
                                  this.EncodePayloadPair("xamlResizeDy", this.FloatToStr(ndy)) +
                                  this.EncodePayloadPair("xamlHandleIndex", "-1") +
                                  this.EncodePayloadPair("extra.snapToGuides", "0") +
                                  this.EncodePayloadPair("extra.gridStep", "1") +
                                  this.EncodePayloadPair("extra.canvasW", this.FloatToStr(stW)) +
                                  this.EncodePayloadPair("extra.canvasH", this.FloatToStr(stH)) +
                                  this.EncodePayloadPair("extra.editPhase", "2") +
                                  this.BuildVsmRecordingExtraPayload();
                    this.DispatchCommand("xaml_resize_selected", encN);
                    e.Handled = true;
                    return;
                }
            }
        }
    }

    public void RequestSaveScript() {
        string text = this.CodeWorkbench != null ? this.CodeWorkbench.Text : "";
        bool inSplit = this._splitRsActive && this._activeStageDocKind != "script";
        this.DispatchCommand(inSplit ? "save_companion_script" : "save_hotreload", this.EncodePayloadPair("textPayload", text));
    }

    public void RequestSaveXaml() {
        string xamlText = this.XamlCodeWorkbench != null ? this.XamlCodeWorkbench.Text : "";
        string enc = this.EncodePayloadPair("xamlPayload", xamlText) +
                     this.EncodePayloadPair("textPayload", xamlText);
        this.DispatchCommand("save_xaml", enc);
        if (this._xamlInlinePreviewOn) {
            this.RequestXamlInlinePreviewMode(true, true);
        }
    }

    public void RequestSaveActiveDocument() {
        // XAML Inspector fields commit on focus loss. Flush the pending input
        // before taking the document snapshot, including when invoked with Ctrl+S.
        if (this.BtnSave != null && this._xamlPropsPanel != null &&
            this.IsElementInside(InputDispatcher.FocusedElement(), this._xamlPropsPanel)) {
            this.BtnSave.Focus();
        }
        // The native active tab is authoritative; dock/workflow modes can temporarily differ.
        this.DispatchCommand("save_active_document", "");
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
        this.CodeWorkbench.RecordExternalEditSnapshot();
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
        string nextActiveScriptPath = "";
        for (int ai = 0; ai < this._scriptTabPaths.Length && ai < this._scriptTabActive.Length; ai += 1) {
            if (this._scriptTabActive[ai]) {
                nextActiveScriptPath = this._scriptTabPaths[ai] == null ? "" : this._scriptTabPaths[ai];
                break;
            }
        }
        if (nextActiveScriptPath != this._lastActiveScriptTabPath) {
            this._lastActiveScriptTabPath = nextActiveScriptPath;
            if (this.CodeWorkbench != null) {
                this.CodeWorkbench.ClearUndoHistory();
            }
        }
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
            tabBtn.Height = 22.0f;
            tabBtn.FontSize = 12.0f;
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

    public void RequestXamlCodeComplete() {
        if (this.XamlCodeWorkbench == null) { return; }
        string txt = this.XamlCodeWorkbench.Text == null ? "" : this.XamlCodeWorkbench.Text;
        string enc = this.EncodePayloadPair("codeLine", EditorMath.IntToStr(this.XamlCodeWorkbench.CaretLine)) +
                     this.EncodePayloadPair("codeCol", EditorMath.IntToStr(this.XamlCodeWorkbench.CaretColumn)) +
                     this.EncodePayloadPair("xamlPayload", txt) +
                     this.EncodePayloadPair("textPayload", txt);
        this.DispatchCommand("xaml_code_complete", enc);
    }

    public void RequestXamlCodeFormat() {
        if (this.XamlCodeWorkbench == null) { return; }
        string txt = this.XamlCodeWorkbench.Text == null ? "" : this.XamlCodeWorkbench.Text;
        string enc = this.EncodePayloadPair("xamlPayload", txt) +
                     this.EncodePayloadPair("textPayload", txt);
        this.DispatchCommand("xaml_code_format", enc);
    }

    public void RequestXamlGotoDefinition() {
        if (this.XamlCodeWorkbench == null) { return; }
        string txt = this.XamlCodeWorkbench.Text == null ? "" : this.XamlCodeWorkbench.Text;
        string enc = this.EncodePayloadPair("codeLine", EditorMath.IntToStr(this.XamlCodeWorkbench.CaretLine)) +
                     this.EncodePayloadPair("codeCol", EditorMath.IntToStr(this.XamlCodeWorkbench.CaretColumn)) +
                     this.EncodePayloadPair("xamlPayload", txt) +
                     this.EncodePayloadPair("textPayload", txt);
        this.DispatchCommand("xaml_goto_definition", enc);
    }

    public void OnXamlCodeWorkbenchKeyDown(KeyEventArgs e) {
        if (e == null) { return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
        if (ctrl && e.Key == KeyCode.Space) {
            this.RequestXamlCodeComplete();
            e.Handled = true;
            return;
        }
        if (shift && alt && e.Key == KeyCode.F) {
            this.RequestXamlCodeFormat();
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.F12) {
            this.RequestXamlGotoDefinition();
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.S) {
            this.RequestSaveXaml();
            e.Handled = true;
            return;
        }
    }

    public void OnXamlCodeWorkbenchMouseMove(MouseEventArgs e) {
        if (e == null || this.XamlCodeWorkbench == null) { return; }
        Point mp = e.GetPosition(this.XamlCodeWorkbench);
        float relX = mp.X - 48.0f;
        float relY = mp.Y - 4.0f;
        int estLine = EditorMath.Clampi(
            (int)EditorMath.Floorf(relY / 20.0f) + this.XamlCodeWorkbench.ScrollFirstLine,
            0,
            EditorMath.Maxi(0, this.XamlCodeWorkbench.LineCount() - 1));
        int estCol = relX > 0.0f ? EditorMath.Maxi(0, EditorMath.RoundToInt(relX / 7.5f)) : 0;
        if (estLine == this._lastXamlHoverLine && estCol == this._lastXamlHoverCol) { return; }
        this._lastXamlHoverLine = estLine;
        this._lastXamlHoverCol = estCol;
        string enc = this.EncodePayloadPair("codeLine", EditorMath.IntToStr(estLine)) +
                     this.EncodePayloadPair("codeCol", EditorMath.IntToStr(estCol));
        this.DispatchCommand("xaml_code_hover", enc);
    }

    public void HostBeginXamlCompletions() {
        this._stagingXamlCompletions = new string[0];
    }

    public void HostAddXamlCompletion(string label) {
        if (this._stagingXamlCompletions == null) {
            this._stagingXamlCompletions = new string[0];
        }
        if (label != null && label.Length > 0) {
            this._stagingXamlCompletions.Push(label);
        }
    }

    public void HostCommitXamlCompletions() {
        this.LastXamlCompletionCount = this._stagingXamlCompletions != null ? this._stagingXamlCompletions.Length : 0;
        if (this.XamlCodeWorkbench != null) {
            if (this.LastXamlCompletionCount > 0) {
                this.XamlCodeWorkbench.ShowCompletions(this._stagingXamlCompletions);
            } else {
                this.XamlCodeWorkbench.HideCompletions();
            }
        }
    }

    public void HostClearXamlDiagnostics() {
        this._cachedXamlDiags = new CodeDiagnosticItem[0];
        if (this.XamlCodeWorkbench != null) {
            this.XamlCodeWorkbench.SetDiagnostics(this._cachedXamlDiags);
        }
    }

    public void HostAddXamlDiagnostic(int line1, int col1, int len, int severity, string msg) {
        if (this._cachedXamlDiags == null) {
            this._cachedXamlDiags = new CodeDiagnosticItem[0];
        }
        int safeLen = len > 0 ? len : 4;
        var diag = new CodeDiagnosticItem(line1, col1, safeLen, severity, msg == null ? "" : msg);
        this._cachedXamlDiags.Push(diag);
        if (this.XamlCodeWorkbench != null) {
            this.XamlCodeWorkbench.SetDiagnostics(this._cachedXamlDiags);
        }
    }

    public bool HostHasXamlDiagnostic(string text) {
        if (this._cachedXamlDiags == null || text == null || text.Length == 0) { return false; }
        for (int i = 0; i < this._cachedXamlDiags.Length; i += 1) {
            if (this._cachedXamlDiags[i].Message.Contains(text)) { return true; }
        }
        return false;
    }

    public void HostSetXamlCodeHoverText(string hoverText) {
        this._xamlCodeHoverInfo = hoverText == null ? "" : hoverText;
        this.UpdateXamlCodeFooterCaret();
    }

    public void HostGotoXamlLine(int line1Based, int col1Based) {
        if (this.XamlCodeWorkbench == null) { return; }
        int line0 = line1Based > 0 ? line1Based - 1 : 0;
        int col0 = col1Based > 0 ? col1Based - 1 : 0;
        this._suppressXamlCaretEvents = true;
        this.XamlCodeWorkbench.SetCaretPosition(line0, col0);
        this._suppressXamlCaretEvents = false;
        this.XamlCodeWorkbench.Focus();
        this.UpdateXamlCodeFooterCaret();
    }

    public string StripXamlFileStem(string rawTitle) {
        if (rawTitle == null || rawTitle.Length == 0) { return "Artboard"; }
        string s = rawTitle;
        int slash = s.LastIndexOf("/");
        if (slash >= 0 && slash + 1 < s.Length) { s = s.Substring(slash + 1); }
        int bslash = s.LastIndexOf("\\");
        if (bslash >= 0 && bslash + 1 < s.Length) { s = s.Substring(bslash + 1); }
        if (s.ToLower().EndsWith(".xaml") && s.Length > 5) {
            s = s.Substring(0, s.Length - 5);
        }
        return s.Length > 0 ? s : "Artboard";
    }

    public void RebuildDefaultXamlTabPlaceholder() {
        if (this.XamlTabStrip == null) { return; }
        this.XamlTabStrip.ClearChildren();
        var tabBtn = new Button();
        tabBtn.SetContent(this._xamlActiveDocTitle + ".xaml");
        tabBtn.Height = 24.0f;
        tabBtn.FontSize = 12.0f;
        tabBtn.Padding = new Thickness(10.0f, 0.0f, 10.0f, 0.0f);
        tabBtn.CornerRadius = new CornerRadius(2.0f, 2.0f, 0.0f, 0.0f);
        tabBtn.BorderThickness = new Thickness(0.0f, 2.0f, 0.0f, 0.0f);
        this.BindThemeBorder(tabBtn, "Theme.Accent");
        this.BindThemeBackground(tabBtn, "Theme.BgPanel");
        this.BindThemeForeground(tabBtn, "Theme.TextPrimary");
        this.MarkButtonLocalChrome(tabBtn);
        this.XamlTabStrip.AddChild(tabBtn);
    }

    public void HostClearXamlTabs() {
        this._xamlTabPaths = new string[0];
        this._xamlTabTitles = new string[0];
        this._xamlTabActive = new bool[0];
        this._xamlTabDirty = new bool[0];
        if (this.XamlTabStrip != null) {
            this.XamlTabStrip.ClearChildren();
        }
    }

    public void HostAddXamlTab(string relPath, string title, bool isActive, bool isDirty) {
        if (this._xamlTabPaths == null) {
            this._xamlTabPaths = new string[0];
            this._xamlTabTitles = new string[0];
            this._xamlTabActive = new bool[0];
            this._xamlTabDirty = new bool[0];
        }
        string safePath = relPath == null ? "" : relPath;
        string safeTitle = (title != null && title.Length > 0) ? title : safePath;
        this._xamlTabPaths.Push(safePath);
        this._xamlTabTitles.Push(safeTitle);
        this._xamlTabActive.Push(isActive);
        this._xamlTabDirty.Push(isDirty);
        if (isActive && safeTitle.Length > 0) {
            this._xamlActiveDocTitle = this.StripXamlFileStem(safeTitle);
        }
    }

    public void HostCommitXamlTabs() {
        if (this.XamlTabStrip == null) { return; }
        this.XamlTabStrip.ClearChildren();
        if (this._xamlTabPaths == null || this._xamlTabPaths.Length == 0) {
            this.RebuildDefaultXamlTabPlaceholder();
            return;
        }
        var self = this;
        for (int i = 0; i < this._xamlTabPaths.Length; i += 1) {
            string path = this._xamlTabPaths[i];
            string title = this._xamlTabTitles[i];
            bool active = this._xamlTabActive[i];
            bool dirty = this._xamlTabDirty[i];
            string capturedPath = path;

            var tabWrap = new Border();
            tabWrap.Height = 24.0f;
            tabWrap.CornerRadius = new CornerRadius(2.0f, 2.0f, 0.0f, 0.0f);
            tabWrap.BorderThickness = active ? new Thickness(0.0f, 2.0f, 0.0f, 0.0f) : new Thickness(0.0f);
            this.BindThemeBorder(tabWrap, active ? "Theme.Accent" : "Theme.Transparent");
            this.BindThemeBackground(tabWrap, active ? "Theme.BgPanel" : "Theme.Transparent");

            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 0.0f;
            row.VerticalAlignment = VerticalAlignment.Center;

            var tabBtn = new Button();
            string labelTxt = dirty ? (title + " ●") : title;
            tabBtn.SetContent(labelTxt);
            tabBtn.Height = 22.0f;
            tabBtn.FontSize = 12.0f;
            tabBtn.Padding = new Thickness(9.0f, 0.0f, this._xamlTabPaths.Length > 1 ? 4.0f : 9.0f, 0.0f);
            tabBtn.CornerRadius = new CornerRadius(0.0f);
            tabBtn.BorderThickness = new Thickness(0.0f);
            this.BindThemeBorder(tabBtn, "Theme.Transparent");
            this.BindThemeBackground(tabBtn, "Theme.Transparent");
            this.BindThemeForeground(tabBtn, active ? "Theme.TextPrimary" : "Theme.TextMuted");
            this.MarkButtonLocalChrome(tabBtn);
            tabBtn.Click += (object s, RoutedEventArgs e) => {
                string encOpen = self.EncodePayloadPair("assetPath", capturedPath) +
                                 self.EncodePayloadPair("textPayload", capturedPath);
                self.DispatchCommand("open_xaml_tab", encOpen);
            };
            row.AddChild(tabBtn);

            if (this._xamlTabPaths.Length > 1) {
                var closeBtn = new Button();
                closeBtn.Height = 22.0f;
                closeBtn.Width = 20.0f;
                closeBtn.Margin = new Thickness(0.0f, 0.0f, 3.0f, 0.0f);
                closeBtn.Padding = new Thickness(0.0f);
                closeBtn.CornerRadius = new CornerRadius(2.0f);
                closeBtn.BorderThickness = new Thickness(0.0f);
                closeBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
                closeBtn.VerticalContentAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(closeBtn, "Theme.Transparent");
                this.BindThemeBorder(closeBtn, "Theme.Transparent");
                this.MarkButtonLocalChrome(closeBtn);
                this.SetPureIconButtonContent(closeBtn, "close", "Theme.TextMuted", 8.5f);
                closeBtn.SetToolTip("Close " + title);
                closeBtn.Click += (object s, RoutedEventArgs e) => {
                    string encClose = self.EncodePayloadPair("assetPath", capturedPath) +
                                      self.EncodePayloadPair("textPayload", capturedPath);
                    self.DispatchCommand("close_xaml_tab", encClose);
                };
                row.AddChild(closeBtn);
            }
            tabWrap.Child = row;
            this.XamlTabStrip.AddChild(tabWrap);
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    private float _templateParentHierarchyOffset = 0.0f;
    private string _templateParentHierarchyDocument = "";
    private int _templateHierarchyRestoreFrames = 0;

    public void TickTemplateHierarchyRestore() {
        if (this._templateHierarchyRestoreFrames <= 0) { return; }
        this._templateHierarchyRestoreFrames -= 1;
        if (this._templateHierarchyRestoreFrames != 0 || this._xamlIsolationActive ||
            this._templateParentHierarchyDocument != this._activeStageDocPath) { return; }
        ScrollViewer scroll = this.XamlHierarchyScrollViewer();
        if (scroll != null) { scroll.ScrollToVerticalOffset(this._templateParentHierarchyOffset); }
    }

    public void HostSetXamlIsolationScope(bool active, int rootElemId, string scopeTitle) {
        if (active && !this._xamlIsolationActive) {
            ScrollViewer scroll = this.XamlHierarchyScrollViewer();
            this._templateParentHierarchyOffset = scroll != null ? scroll.VerticalOffset : 0.0f;
            this._templateParentHierarchyDocument = this._activeStageDocPath;
            this._templateHierarchyRestoreFrames = 0;
        } else if (!active && this._xamlIsolationActive) {
            // The original hierarchy is shorter until the scope is remounted and
            // laid out. Restoring immediately clamps its offset back to zero.
            this._templateHierarchyRestoreFrames = 2;
        }
        this._xamlIsolationActive = active;
        this._xamlIsolationRootElemId = rootElemId;
        this._xamlIsolationTitle = scopeTitle == null ? "" : scopeTitle;
        if (this._xamlIsolationBanner != null) {
            this._xamlIsolationBanner.Visibility = Visibility.Collapsed;
        }
        if (this._xamlIsolationLabel != null) {
            string disp = this._xamlIsolationTitle.Length > 0
                ? this._xamlIsolationTitle
                : ("Template #" + EditorMath.IntToStr(rootElemId));
            this._xamlIsolationLabel.Text = "Scope: " + disp;
        }
        this.HostSetXamlScopeBreadcrumb(this._xamlLastBreadcrumbIds, this._xamlLastBreadcrumbLabels);
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void HostSetXamlDesignSize(float designW, float designH, bool isResourceDict) {
        float nextW = designW > 16.0f ? designW : 800.0f;
        float nextH = designH > 16.0f ? designH : 450.0f;
        bool sizeChanged = (Math.Absf(nextW - this._xamlDesignW) > 1.0f || Math.Absf(nextH - this._xamlDesignH) > 1.0f);
        this._xamlDesignW = nextW;
        this._xamlDesignH = nextH;
        this._xamlHasExplicitDesignSize = true;
        this._xamlIsResourceDict = isResourceDict;

        this.ApplyXamlStageConstraints();
        if (this._xamlGalleryOverlay != null) {
            this._xamlGalleryOverlay.Visibility = isResourceDict ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.XamlLiveCanvasHost != null) {
            this.XamlLiveCanvasHost.Visibility = (isResourceDict || this._xamlInlinePreviewOn) ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.Visibility = (isResourceDict || this._xamlInlinePreviewOn) ? Visibility.Collapsed : Visibility.Visible;
        }

        if (!isResourceDict && (!this._xamlDidInitialFit || sizeChanged)) {
            this._xamlDidInitialFit = true;
            this.FitXamlArtboardToView();
        } else if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void HostClearXamlGalleryItems() {
        this._xamlGalleryKeys = new string[0];
        this._xamlGalleryKinds = new string[0];
        this._xamlGalleryPreviews = new string[0];
        this._xamlGalleryElemIds = new int[0];
        if (this._xamlGalleryWrap != null) {
            this.ClearPanelChildrenSafely(this._xamlGalleryWrap);
        }
    }

    public void HostAddXamlGalleryItem(string resKey, string resKind, string previewVal, int elemId) {
        if (this._xamlGalleryKeys == null) {
            this._xamlGalleryKeys = new string[0];
            this._xamlGalleryKinds = new string[0];
            this._xamlGalleryPreviews = new string[0];
            this._xamlGalleryElemIds = new int[0];
        }
        this._xamlGalleryKeys.Push(resKey == null ? "" : resKey);
        this._xamlGalleryKinds.Push(resKind == null ? "Resource" : resKind);
        this._xamlGalleryPreviews.Push(previewVal == null ? "" : previewVal);
        this._xamlGalleryElemIds.Push(elemId);
    }

    public void HostCommitXamlGalleryItems() {
        if (this._xamlGalleryWrap == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlGalleryWrap);
        int count = this._xamlGalleryKeys != null ? this._xamlGalleryKeys.Length : 0;
        if (this._xamlGalleryCountBadge != null) {
            this._xamlGalleryCountBadge.Text = EditorMath.IntToStr(count) + (count == 1 ? " resource" : " resources");
        }
        var self = this;
        for (int i = 0; i < count; i += 1) {
            string rKey = this._xamlGalleryKeys[i];
            string rKind = this._xamlGalleryKinds[i];
            string rPrev = this._xamlGalleryPreviews[i];
            int rElemId = this._xamlGalleryElemIds[i];
            string lowKind = rKind.ToLower();
            bool isTemplate = lowKind.Contains("template");
            bool isStyle = (lowKind == "style");
            bool isColorOrBrush = (lowKind.Contains("brush") || lowKind.Contains("color")) ||
                                  (rPrev.Length >= 4 && rPrev.StartsWith("#"));

            var card = new Border();
            card.Width = 186.0f;
            card.Margin = new Thickness(5.0f);
            card.Padding = new Thickness(10.0f);
            card.CornerRadius = new CornerRadius(6.0f);
            card.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(card, "Theme.BgSurface");
            if (isTemplate) {
                card.BorderBrush = new SolidColorBrush("#FF06B6D4");
            } else {
                this.BindThemeBorder(card, "Theme.BorderStrong");
            }

            var col = new StackPanel();
            col.Orientation = Orientation.Vertical;
            col.Spacing = 6.0f;

            // Visual Swatch / Preview Header
            var swatch = new Border();
            swatch.Height = 40.0f;
            swatch.CornerRadius = new CornerRadius(4.0f);
            swatch.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(swatch, "Theme.BorderSubtle");
            if (isColorOrBrush && rPrev.StartsWith("#")) {
                swatch.Background = new SolidColorBrush(rPrev);
            } else if (isTemplate) {
                swatch.Background = new SolidColorBrush("#FF1E1B4B");
                var tplLbl = new TextBlock("ControlTemplate · " + (rPrev.Length > 0 ? rPrev : "Template"));
                tplLbl.FontSize = 11.5f;
                tplLbl.FontWeight = "Bold";
                tplLbl.Foreground = new SolidColorBrush("#FF67E8F9");
                tplLbl.HorizontalAlignment = HorizontalAlignment.Center;
                tplLbl.VerticalAlignment = VerticalAlignment.Center;
                swatch.Child = tplLbl;
            } else if (isStyle) {
                swatch.Background = new SolidColorBrush("#FF0F172A");
                var styLbl = new TextBlock("Style · " + (rPrev.Length > 0 ? rPrev : "UIElement"));
                styLbl.FontSize = 11.5f;
                styLbl.Foreground = new SolidColorBrush("#FFC084FC");
                styLbl.HorizontalAlignment = HorizontalAlignment.Center;
                styLbl.VerticalAlignment = VerticalAlignment.Center;
                swatch.Child = styLbl;
            } else {
                this.BindThemeBackground(swatch, "Theme.BgInput");
                var valLbl = new TextBlock(rPrev.Length > 0 ? rPrev : rKind);
                valLbl.FontSize = 11.5f;
                this.BindThemeForeground(valLbl, "Theme.TextSecondary");
                valLbl.HorizontalAlignment = HorizontalAlignment.Center;
                valLbl.VerticalAlignment = VerticalAlignment.Center;
                swatch.Child = valLbl;
            }
            col.AddChild(swatch);

            var keyTb = new TextBlock(rKey.Length > 0 ? rKey : ("#" + EditorMath.IntToStr(rElemId)));
            keyTb.FontSize = 12.0f;
            keyTb.FontWeight = "Bold";
            this.BindThemeForeground(keyTb, "Theme.TextPrimary");
            col.AddChild(keyTb);

            var metaTb = new TextBlock(rKind + (rPrev.Length > 0 ? (" · " + rPrev) : ""));
            metaTb.FontSize = 11.5f;
            this.BindThemeForeground(metaTb, "Theme.TextMuted");
            col.AddChild(metaTb);

            int capElemId = rElemId;
            string capKey = rKey;
            var actBtn = new Button();
            actBtn.Height = 22.0f;
            actBtn.FontSize = 11.5f;
            actBtn.CornerRadius = new CornerRadius(4.0f);
            actBtn.BorderThickness = new Thickness(1.0f);
            this.MarkButtonLocalChrome(actBtn);
            if (isTemplate) {
                actBtn.SetContent("Edit Template Scope →");
                this.BindThemeBackground(actBtn, "Theme.Accent");
                this.BindThemeBorder(actBtn, "Theme.BorderStrong");
                this.BindThemeForeground(actBtn, "Theme.TextOnAccent");
                actBtn.Click += (object s, RoutedEventArgs e) => {
                    string encScope = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capElemId)) +
                                      self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capElemId)) +
                                      self.EncodePayloadPair("textPayload", capKey);
                    self.DispatchCommand("xaml_enter_template_scope", encScope);
                };
            } else {
                actBtn.SetContent("Inspect Source");
                this.BindThemeBackground(actBtn, "Theme.BgInput");
                this.BindThemeBorder(actBtn, "Theme.BorderSubtle");
                this.BindThemeForeground(actBtn, "Theme.TextSecondary");
                actBtn.Click += (object s, RoutedEventArgs e) => {
                    if (capElemId >= 0) {
                        self.DispatchCommand("xaml_select_element", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capElemId)));
                    }
                };
            }
            col.AddChild(actBtn);

            card.Child = col;
            this._xamlGalleryWrap.AddChild(card);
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

    private string _xamlPlayingGroup = "";

    // The mounted design tree contains only the current isolated subtree. Do
    // not cross a nested control template boundary or choose the first match.
    private void FindPreviewStateHosts(UIElement node, string groupName, string stateName,
                                       UIElement[] hosts, VisualStateGroup[] matches) {
        if (node == null || matches.Length > 1) { return; }
        VisualStateGroup[] groups = VisualStateManager.GetVisualStateGroups(node);
        for (int i = 0; i < groups.Length; i += 1) {
            VisualStateGroup group = groups[i];
            string name = group.Name.Length > 0 ? group.Name : "CommonStates";
            if (name == groupName && group.FindState(stateName) != null) {
                hosts.Push(node);
                matches.Push(group);
            }
        }
        for (int j = 0; j < node.ChildCount(); j += 1) {
            UIElement child = node.ChildAt(j);
            if (child != null && child.TemplatedParent == node.TemplatedParent) {
                this.FindPreviewStateHosts(child, groupName, stateName, hosts, matches);
            }
        }
    }

    public bool HostPlayXamlState(string neutralMarkup, string groupName, string stateName, string fromState, string targets) {
        if (this.XamlLiveCanvasHost == null || neutralMarkup.Length == 0) { return false; }
        bool continuing = this._xamlPlayingGroup == groupName && stateName != fromState &&
                          this._lastMountedPreviewXaml == neutralMarkup &&
                           this._xamlLastMountedLocaleResources == this._xamlLocaleResources;
        if (!continuing) {
            this.MountLiveXamlPreviewTree(neutralMarkup);
        }
        if (this._lastMountedPreviewXaml != neutralMarkup || this.XamlLiveCanvasHost.Child == null) { return false; }
        var hosts = new UIElement[0];
        var matches = new VisualStateGroup[0];
        this.FindPreviewStateHosts(this.XamlLiveCanvasHost.Child, groupName, stateName, hosts, matches);
        if (matches.Length != 1) { return false; }
        VisualStateGroup group = matches[0];
        UIElement scope = hosts[0];
        if (targets.Length > 0) {
            string[] names = targets.Split("|");
            for (int i = 0; i < names.Length; i += 1) {
                UIElement dest = scope.FindName(names[i]);
                if (dest == null || dest.TemplatedParent != scope.TemplatedParent) { return false; }
            }
        }
        if (!continuing) {
            VisualState start = group.FindState(fromState == stateName ? "Normal" : fromState);
            if (start != null && start.Name != stateName) { group.GoTo(start, scope, false); }
        }
        // Let the SDK own transition selection, interruption, easing, keyframes
        // and native target lifetimes instead of rebuilding markup every tick.
        this._xamlPlayingGroup = groupName;
        return group.GoTo(group.FindState(stateName), scope, true);
    }

    public void MountLiveXamlPreviewTree(string xamlText) {
        if (this.XamlLiveCanvasHost == null) { return; }
        string safe = xamlText == null ? "" : xamlText;
        // Base / Snap can have the exact markup used to seed playback but
        // still need a fresh tree without running tracks or held end values.
        if (safe == this._lastMountedPreviewXaml && this._xamlPlayingGroup.Length == 0 &&
            this._xamlLastMountedLocaleResources == this._xamlLocaleResources) { return; }
        this._xamlPlayingGroup = "";
        string cleanXaml = this.StripXmlCommentsForPreview(safe);
        if (cleanXaml.Length == 0 || cleanXaml.StartsWith("<ResourceDictionary")) {
            this._lastMountedPreviewXaml = safe;
            this._xamlLastMountedLocaleResources = this._xamlLocaleResources;
            UIElement oldEmpty = this.XamlLiveCanvasHost.Child;
            this.XamlLiveCanvasHost.Child = null;
            if (oldEmpty != null) { oldEmpty.DisposeSubtree(); }
            return;
        }
        UIElement parsed = XamlReader.Parse(cleanXaml, this._xamlLocaleResources);
        if (parsed != null) {
            this._lastMountedPreviewXaml = safe;
            this._xamlLastMountedLocaleResources = this._xamlLocaleResources;
            parsed.IsHitTestVisible = false;
            if (!ParseUtil.IsNaN(parsed.Width)) {
                parsed.HorizontalAlignment = HorizontalAlignment.Left;
                if (parsed.Width > 16.0f) {
                    this._xamlDesignW = parsed.Width;
                }
            }
            if (!ParseUtil.IsNaN(parsed.Height)) {
                parsed.VerticalAlignment = VerticalAlignment.Top;
                if (parsed.Height > 16.0f) {
                    this._xamlDesignH = parsed.Height;
                }
            }
            this.ApplyXamlStageConstraints();
            UIElement prev = this.XamlLiveCanvasHost.Child;
            this.XamlLiveCanvasHost.Child = parsed;
            parsed.ApplyTemplateSubtree();
            if (prev != null && prev != parsed) { prev.DisposeSubtree(); }
            this.ApplyXamlArtboardTransform();
        }
    }

    public void HostSetXamlSourceAndPreview(string sourceXaml, string previewXaml) {
        string safeSrc = sourceXaml == null ? "" : sourceXaml;
        string safePrev = (previewXaml != null && previewXaml.Length > 0) ? previewXaml : safeSrc;
        if (this.XamlCodeWorkbench != null) {
            this._suppressXamlCaretEvents = true;
            this._suppressXamlLiveEdit = true;
            this.XamlCodeWorkbench.Text = safeSrc;
            if (this._activeStageDocPath != this._lastActiveXamlDocPath) {
                this._lastActiveXamlDocPath = this._activeStageDocPath == null ? "" : this._activeStageDocPath;
                this.XamlCodeWorkbench.ClearUndoHistory();
            }
            this._suppressXamlLiveEdit = false;
            this._suppressXamlCaretEvents = false;
        }
        this.MountLiveXamlPreviewTree(safePrev);
        this.HostSetXamlLiveParseStatus(true, "Valid XAML");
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
        this._xamlElQuadX = new float[0];
        this._xamlElQuadY = new float[0];
        this._xamlElDepths = new int[0];
        this._xamlElZOrders = new int[0];
        this._xamlElHitTestable = new bool[0];
        this._xamlElCanFreeMove = new bool[0];
    }

    public void HostAddXamlElementBounds(int elemId, string tagName, float x, float y, float w, float h) {
        this.HostAddXamlElementBoundsEx(elemId, tagName, x, y, w, h, 0, 0, true, false);
    }

    public void HostAddXamlElementBoundsEx(int elemId, string tagName, float x, float y, float w, float h, int depth, int zOrder, bool hitTestable, bool canFreeMove) {
        this._xamlElIds.Push(elemId);
        this._xamlElTags.Push(tagName == null ? "" : tagName);
        this._xamlElXs.Push(x);
        this._xamlElYs.Push(y);
        this._xamlElWs.Push(w);
        this._xamlElHs.Push(h);
        this._xamlElQuadX.Push(x);     this._xamlElQuadY.Push(y);
        this._xamlElQuadX.Push(x + w); this._xamlElQuadY.Push(y);
        this._xamlElQuadX.Push(x + w); this._xamlElQuadY.Push(y + h);
        this._xamlElQuadX.Push(x);     this._xamlElQuadY.Push(y + h);
        this._xamlElDepths.Push(depth);
        this._xamlElZOrders.Push(zOrder);
        this._xamlElHitTestable.Push(hitTestable);
        this._xamlElCanFreeMove.Push(canFreeMove);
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
        this.SyncXamlContextSubBar();
    }

    public float _xamlRailScaleX = 1.0f;
    public float _xamlRailScaleY = 1.0f;

    public void HostSetXamlRailScale(float x, float y) {
        this._xamlRailScaleX = Math.Maxf(x, 0.01f);
        this._xamlRailScaleY = Math.Maxf(y, 0.01f);
    }

    public void HostClearXamlGridTracks() {
        this.HostSetXamlRailScale(1.0f, 1.0f);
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
        this._xamlLastBreadcrumbIds = idsCsv == null ? "" : idsCsv;
        this._xamlLastBreadcrumbLabels = labelsCsv == null ? "" : labelsCsv;
        if (this._xamlBreadcrumbPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlBreadcrumbPanel);
        var self = this;
        if (this._xamlIsolationActive) {
            string isoShort = this._xamlIsolationTitle != null && this._xamlIsolationTitle.Length > 0
                ? this._xamlIsolationTitle
                : "Template";
            if (isoShort.Length > 18) { isoShort = isoShort.Substring(0, 17) + "…"; }
            var btnExitIso = this.MakeTinyButton("↩ " + isoShort, "Exit Isolated Template Scope (Esc)", "Theme.AccentSubtle", "Theme.BadgeXaml", "");
            btnExitIso.Height = 20.0f;
            btnExitIso.FontSize = 11.0f;
            btnExitIso.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
            this.MarkButtonLocalChrome(btnExitIso);
            btnExitIso.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("xaml_exit_template_scope", "");
            };
            this._xamlBreadcrumbPanel.AddChild(btnExitIso);
            var isoSep = new TextBlock("▸");
            isoSep.FontSize = 10.5f;
            isoSep.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(isoSep, "Theme.BadgeXaml");
            this._xamlBreadcrumbPanel.AddChild(isoSep);
        }
        string[] ids = (idsCsv != null && idsCsv.Length > 0) ? idsCsv.Split("|") : new string[0];
        string[] lbls = (labelsCsv != null && labelsCsv.Length > 0) ? labelsCsv.Split("|") : new string[0];
        if (ids.Length == 0 || lbls.Length == 0) {
            var rootTb = new TextBlock("XAML");
            rootTb.FontSize = 11.5f;
            this.BindThemeForeground(rootTb, "Theme.AccentHover");
            this._xamlBreadcrumbPanel.AddChild(rootTb);
            return;
        }
        int total = ids.Length < lbls.Length ? ids.Length : lbls.Length;
        int maxShown = this._xamlIsolationActive ? 3 : 4;
        int startIdx = total > maxShown ? (total - maxShown) : 0;
        if (startIdx > 0) {
            int rootId0 = ParseUtil.ParseInt(ids[0], -1);
            var rootBtn = new Button();
            rootBtn.SetContent(lbls[0] != null && lbls[0].Length > 10 ? (lbls[0].Substring(0, 9) + "…") : lbls[0]);
            rootBtn.Height = 20.0f;
            rootBtn.FontSize = 11.0f;
            rootBtn.Padding = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
            rootBtn.BorderThickness = new Thickness(0.0f);
            this.BindThemeBackground(rootBtn, "Theme.Transparent");
            this.BindThemeBorder(rootBtn, "Theme.Transparent");
            this.BindThemeForeground(rootBtn, "Theme.TextMuted");
            this.MarkButtonLocalChrome(rootBtn);
            rootBtn.Click += (object s, RoutedEventArgs e) => {
                if (rootId0 >= 0) {
                    self.DispatchCommand("xaml_select_element", self.EncodePayloadPair("entityId", EditorMath.IntToStr(rootId0)));
                }
            };
            this._xamlBreadcrumbPanel.AddChild(rootBtn);
            var ell = new TextBlock("▸ … ▸");
            ell.FontSize = 10.0f;
            ell.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(ell, "Theme.TextMuted");
            this._xamlBreadcrumbPanel.AddChild(ell);
        }
        for (int i = startIdx; i < total; i += 1) {
            if (i > startIdx) {
                var sep = new TextBlock("▸");
                sep.FontSize = 10.0f;
                sep.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(sep, "Theme.TextMuted");
                this._xamlBreadcrumbPanel.AddChild(sep);
            }
            int capId = ParseUtil.ParseInt(ids[i], -1);
            bool isLast = (i == total - 1);
            string rawLbl = lbls[i] == null ? "" : lbls[i];
            string shortLbl = rawLbl.Length > 15 ? (rawLbl.Substring(0, 14) + "…") : rawLbl;
            var b = new Button();
            b.SetContent(shortLbl);
            if (rawLbl.Length > 15) { b.SetToolTip(rawLbl); }
            b.Height = 21.0f;
            b.FontSize = 11.5f;
            if (isLast) { b.FontWeight = "SemiBold"; }
            b.Padding = new Thickness(3.0f, 0.0f, 3.0f, 0.0f);
            b.CornerRadius = new CornerRadius(2.5f);
            b.BorderThickness = new Thickness(0.0f);
            this.BindThemeBackground(b, isLast ? "Theme.AccentSubtle" : "Theme.Transparent");
            this.BindThemeBorder(b, "Theme.Transparent");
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

    public string XamlDomParentTag(int elemId) {
        if (elemId < 0 || this._xamlDomNodeIds == null ||
            this._xamlDomNodeParents == null || this._xamlDomNodeTags == null) {
            return "";
        }
        int parentId = -1;
        for (int i = 0; i < this._xamlDomNodeIds.Length && i < this._xamlDomNodeParents.Length; i += 1) {
            if (this._xamlDomNodeIds[i] == elemId) {
                parentId = this._xamlDomNodeParents[i];
                break;
            }
        }
        if (parentId < 0) { return ""; }
        for (int j = 0; j < this._xamlDomNodeIds.Length && j < this._xamlDomNodeTags.Length; j += 1) {
            if (this._xamlDomNodeIds[j] == parentId) {
                return this._xamlDomNodeTags[j];
            }
        }
        return "";
    }

    public bool IsDomElemParentStackOrWrap(int elemId) {
        string tag = this.XamlDomParentTag(elemId);
        return tag == "StackPanel" || tag == "WrapPanel";
    }

    public bool IsXamlElemInMultiSelection(int elemId) {
        if (elemId < 0 || this._xamlMultiSelIds == null) { return false; }
        for (int i = 0; i < this._xamlMultiSelIds.Length; i += 1) {
            if (this._xamlMultiSelIds[i] == elemId) { return true; }
        }
        return false;
    }

    public bool IsArtboardStageBackdropElemIndex(int idx) {
        if (idx < 0 || this._xamlElIds == null || idx >= this._xamlElIds.Length) { return true; }
        int eid = this._xamlElIds[idx];
        if (eid < 0) { return true; }
        int depth = (this._xamlElDepths != null && idx < this._xamlElDepths.Length) ? this._xamlElDepths[idx] : 0;
        if (depth <= 0) { return true; }
        bool canMove = (this._xamlElCanFreeMove != null && idx < this._xamlElCanFreeMove.Length) ? this._xamlElCanFreeMove[idx] : false;
        if (depth == 1 && !canMove && !this.IsDomElemParentStackOrWrap(eid)) {
            string tag = this._xamlElTags[idx];
            if (tag == "Grid" || tag == "Canvas" || tag == "StackPanel" ||
                tag == "WrapPanel" || tag == "DockPanel" || tag == "UniformGrid") {
                return true;
            }
        }
        return false;
    }

    public bool IsSelectedParentFlowPanel() {
        if (this._xamlAdornerElemId < 0 || this._xamlDomNodeIds == null ||
            this._xamlDomNodeParents == null || this._xamlDomNodeTags == null) {
            return false;
        }
        int parentId = -1;
        for (int i = 0; i < this._xamlDomNodeIds.Length && i < this._xamlDomNodeParents.Length; i += 1) {
            if (this._xamlDomNodeIds[i] == this._xamlAdornerElemId) {
                parentId = this._xamlDomNodeParents[i];
                break;
            }
        }
        if (parentId < 0) { return false; }
        for (int j = 0; j < this._xamlDomNodeIds.Length && j < this._xamlDomNodeTags.Length; j += 1) {
            if (this._xamlDomNodeIds[j] == parentId) {
                string pt = this._xamlDomNodeTags[j];
                return pt == "StackPanel" || pt == "WrapPanel" || pt == "UniformGrid" || pt == "DockPanel";
            }
        }
        return false;
    }

    public int HitTestXamlMarginAnchorPinLocal(float lx, float ly) {
        if (this._xamlSelectionScrollClipped || this.GetXamlSelectedPerspectiveQuad() >= 0) { return -1; }
        if (!this._xamlShowSpacingAdorners || !this._xamlAdornerVisible || !this._xamlHasMarginAnchors ||
            this._xamlFlowSlotVisible || this.IsSelectedParentFlowPanel()) { return -1; }
        float zm = this._xamlArtboardZoom > 0.2f ? this._xamlArtboardZoom : 1.0f;
        float x = this._xamlAdornerX;
        float y = this._xamlAdornerY;
        float w = this._xamlAdornerW;
        float h = this._xamlAdornerH;
        float midX = x + w * 0.5f;
        float midY = y + h * 0.5f;
        float hitR = 6.5f / zm;
        float minGap = 22.0f / zm;
        float minTopGap = 52.0f / zm;
        float refR = this._xamlAnchorRefX + this._xamlAnchorRefW;
        float refB = this._xamlAnchorRefY + this._xamlAnchorRefH;
        if ((x - this._xamlAnchorRefX) >= minGap && Math.Absf(lx - (this._xamlAnchorRefX + x) * 0.5f) <= hitR && Math.Absf(ly - midY) <= hitR) { return 0; }
        if ((y - this._xamlAnchorRefY) >= minTopGap && Math.Absf(lx - midX) <= hitR && Math.Absf(ly - (this._xamlAnchorRefY + y) * 0.5f) <= hitR) { return 1; }
        if ((refR - (x + w)) >= minGap && Math.Absf(lx - (x + w + refR) * 0.5f) <= hitR && Math.Absf(ly - midY) <= hitR) { return 2; }
        if ((refB - (y + h)) >= minGap && Math.Absf(lx - midX) <= hitR && Math.Absf(ly - (y + h + refB) * 0.5f) <= hitR) { return 3; }
        return -1;
    }

    public int HitTestArtboardResizeGripLocal(float lx, float ly) {
        if (this._xamlIsResourceDict || this._xamlResolutionLabel != "Free Stage" ||
            this._xamlPreviewOrientationSwapped) { return 0; }
        float zm = this._xamlArtboardZoom > 0.2f ? this._xamlArtboardZoom : 1.0f;
        float sw = this.GetEffectiveXamlStageWidth();
        float sh = this.GetEffectiveXamlStageHeight();
        float tol = 8.0f / zm;
        if (Math.Absf(lx - sw) <= tol && Math.Absf(ly - sh) <= tol * 1.3f) { return 3; }
        if (Math.Absf(lx - sw) <= tol && Math.Absf(ly - sh * 0.5f) <= 22.0f / zm) { return 1; }
        if (Math.Absf(ly - sh) <= tol && Math.Absf(lx - sw * 0.5f) <= 22.0f / zm) { return 2; }
        return 0;
    }

    public bool IsXamlPathSourceEditOnly() {
        return this._xamlActiveTool == "direct" && this._xamlAdornerVisible && this._xamlAdornerTag == "Path" &&
            !this.HasXamlPathVertexHandles();
    }

    public bool IsCreationToolActive() {
        return this._xamlActiveTool == "shape" ||
               this._xamlActiveTool == "pen" ||
               this._xamlActiveTool == "panel" ||
               this._xamlActiveTool == "button" ||
               this._xamlActiveTool == "text" ||
               this._xamlActiveTool == "media";
    }

    private float UnrotateAdornerLocalX(float lx, float ly) {
        float deg = this._xamlAdornerAngleDeg;
        if (Math.Absf(deg) < 0.05f) { return lx; }
        float pivX = this._xamlAdornerX + this._xamlAdornerW * this._xamlAdornerPivotX;
        float pivY = this._xamlAdornerY + this._xamlAdornerH * this._xamlAdornerPivotY;
        float rad = deg * 0.0174532925f;
        float c = Math.Cosf(rad);
        float s = Math.Sinf(rad);
        float dx = lx - pivX;
        float dy = ly - pivY;
        return pivX + dx * c + dy * s;
    }

    private float UnrotateAdornerLocalY(float lx, float ly) {
        float deg = this._xamlAdornerAngleDeg;
        if (Math.Absf(deg) < 0.05f) { return ly; }
        float pivX = this._xamlAdornerX + this._xamlAdornerW * this._xamlAdornerPivotX;
        float pivY = this._xamlAdornerY + this._xamlAdornerH * this._xamlAdornerPivotY;
        float rad = deg * 0.0174532925f;
        float c = Math.Cosf(rad);
        float s = Math.Sinf(rad);
        float dx = lx - pivX;
        float dy = ly - pivY;
        return pivY - dx * s + dy * c;
    }

    private float RotateAdornerPointX(float px, float py, float pivX, float pivY, float c, float s) {
        return pivX + (px - pivX) * c - (py - pivY) * s;
    }

    private float RotateAdornerPointY(float px, float py, float pivX, float pivY, float c, float s) {
        return pivY + (px - pivX) * s + (py - pivY) * c;
    }

    public void PreviewLiveRotateOnArtboard(float angleDeg, float pivNx, float pivNy) {
        if (this.XamlLiveCanvasHost == null || this.XamlLiveCanvasHost.Child == null) { return; }
        UIElement rootEl = this.XamlLiveCanvasHost.Child;
        UIElement target = null;
        string selNm = this.GetSelectedXamlElementName();
        if (selNm != null && selNm.Length > 0) {
            target = rootEl.FindName(selNm);
        }
        if (target == null && this._xamlAdornerElemId == 0) {
            target = rootEl;
        }
        if (target == null) { return; }
        target.RenderTransformOrigin = new Point(pivNx, pivNy);
        if (Math.Absf(angleDeg) < 0.05f) {
            target.RenderTransform = null;
        } else {
            target.RenderTransform = new RotateTransform(angleDeg);
        }
    }

    public int HitTestXamlAdornerHandleLocal(float lx, float ly) {
        if (this._xamlSelectionScrollClipped || this.GetXamlSelectedPerspectiveQuad() >= 0) { return -1; }
        if (!this._xamlAdornerVisible || this._xamlAdornerW <= 0.5f || this._xamlAdornerH <= 0.5f) { return -1; }
        float ux = this.UnrotateAdornerLocalX(lx, ly);
        float uy = this.UnrotateAdornerLocalY(lx, ly);
        float x = this._xamlAdornerX;
        float y = this._xamlAdornerY;
        float w = this._xamlAdornerW;
        float h = this._xamlAdornerH;
        float mx = x + w * 0.5f;
        float my = y + h * 0.5f;
        float rx = x + w;
        float by = y + h;
        float hitR = 6.0f / (this._xamlArtboardZoom > 0.2f ? this._xamlArtboardZoom : 1.0f);
        if (Math.Absf(ux - x) <= hitR && Math.Absf(uy - y) <= hitR) { return 0; }
        if (Math.Absf(ux - mx) <= hitR && Math.Absf(uy - y) <= hitR) { return 1; }
        if (Math.Absf(ux - rx) <= hitR && Math.Absf(uy - y) <= hitR) { return 2; }
        if (Math.Absf(ux - x) <= hitR && Math.Absf(uy - my) <= hitR) { return 3; }
        if (Math.Absf(ux - rx) <= hitR && Math.Absf(uy - my) <= hitR) { return 4; }
        if (Math.Absf(ux - x) <= hitR && Math.Absf(uy - by) <= hitR) { return 5; }
        if (Math.Absf(ux - mx) <= hitR && Math.Absf(uy - by) <= hitR) { return 6; }
        if (Math.Absf(ux - rx) <= hitR && Math.Absf(uy - by) <= hitR) { return 7; }
        return -1;
    }

    public float SnapXamlCoord(float v) {
        float step = this._xamlSnapGridOn ? 8.0f : 1.0f;
        return (float)EditorMath.RoundToInt(v / step) * step;
    }

    private bool IsXamlPivotGizmoInteractive() {
        return this._xamlActiveTool == "transform" ||
               Math.Absf(this._xamlAdornerPivotX - 0.5f) > 0.01f ||
               Math.Absf(this._xamlAdornerPivotY - 0.5f) > 0.01f;
    }

    public bool HitTestXamlPivotHandleLocal(float lx, float ly) {
        if (this._xamlSelectionScrollClipped || this.GetXamlSelectedPerspectiveQuad() >= 0) { return false; }
        if (!this._xamlAdornerVisible || this._xamlAdornerW <= 0.5f || this._xamlAdornerH <= 0.5f) { return false; }
        if (!this.IsXamlPivotGizmoInteractive()) { return false; }
        float w = this._xamlAdornerW;
        float h = this._xamlAdornerH;
        float px = this._xamlAdornerX + w * this._xamlAdornerPivotX;
        float py = this._xamlAdornerY + h * this._xamlAdornerPivotY;
        float hitR = 6.5f / (this._xamlArtboardZoom > 0.2f ? this._xamlArtboardZoom : 1.0f);
        return Math.Absf(lx - px) <= hitR && Math.Absf(ly - py) <= hitR;
    }

    public int GetXamlRotateZoneKindLocal(float lx, float ly) {
        if (this._xamlSelectionScrollClipped || this.GetXamlSelectedPerspectiveQuad() >= 0) { return 0; }
        if (!this._xamlAdornerVisible || this._xamlAdornerW <= 0.5f || this._xamlAdornerH <= 0.5f) { return 0; }
        float zm = this._xamlArtboardZoom > 0.2f ? this._xamlArtboardZoom : 1.0f;
        float ux = this.UnrotateAdornerLocalX(lx, ly);
        float uy = this.UnrotateAdornerLocalY(lx, ly);
        float x = this._xamlAdornerX;
        float y = this._xamlAdornerY;
        float w = this._xamlAdornerW;
        float h = this._xamlAdornerH;
        float mx = x + w * 0.5f;

        // 1. Primary Top-Center Lollipop Rotation Knob
        float rotCenterY = y - 20.0f / zm;
        float knobR = 8.5f / zm;
        float dxTop = ux - mx;
        float dyTop = uy - rotCenterY;
        if ((dxTop * dxTop + dyTop * dyTop) <= knobR * knobR) {
            return 1;
        }

        // 2. Figma-style Outer-Corner Rotation Zones (strictly outside corner resize squares)
        float minCorner = 6.2f / zm;
        float maxCorner = 16.5f / zm;
        if (ux <= x && uy <= y) {
            float d2 = (x - ux) * (x - ux) + (y - uy) * (y - uy);
            if (d2 >= minCorner * minCorner && d2 <= maxCorner * maxCorner) { return 2; }
        }
        if (ux >= x + w && uy <= y) {
            float d2 = (ux - (x + w)) * (ux - (x + w)) + (y - uy) * (y - uy);
            if (d2 >= minCorner * minCorner && d2 <= maxCorner * maxCorner) { return 3; }
        }
        if (ux <= x && uy >= y + h) {
            float d2 = (x - ux) * (x - ux) + (uy - (y + h)) * (uy - (y + h));
            if (d2 >= minCorner * minCorner && d2 <= maxCorner * maxCorner) { return 4; }
        }
        if (ux >= x + w && uy >= y + h) {
            float d2 = (ux - (x + w)) * (ux - (x + w)) + (uy - (y + h)) * (uy - (y + h));
            if (d2 >= minCorner * minCorner && d2 <= maxCorner * maxCorner) { return 5; }
        }
        return 0;
    }

    public bool HitTestXamlRotateHandleLocal(float lx, float ly) {
        return this.GetXamlRotateZoneKindLocal(lx, ly) > 0;
    }

    public void SyncXamlInlineEditBoxBounds() {
        if (!this._xamlInlineEditActive || this._xamlInlineEditBox == null) { return; }
        float zm = this._xamlArtboardZoom > 0.05f ? this._xamlArtboardZoom : 1.0f;
        float sx = this._xamlPanX + this._xamlAdornerX * zm;
        float sy = this._xamlPanY + this._xamlAdornerY * zm;
        float sw = Math.Maxf(84.0f, this._xamlAdornerW * zm);
        float sh = Math.Maxf(24.0f, this._xamlAdornerH * zm);
        UIElement.SetCanvasLeft(this._xamlInlineEditBox, sx);
        UIElement.SetCanvasTop(this._xamlInlineEditBox, sy);
        this._xamlInlineEditBox.Width = sw;
        this._xamlInlineEditBox.Height = sh;
    }

    public bool IsTextEditableXamlTag(string tagName) {
        if (tagName == null || tagName.Length == 0) { return false; }
        return tagName == "TextBlock" || tagName == "TextBox" ||
               tagName == "Button" || tagName == "CheckBox" ||
               tagName == "RadioButton" || tagName == "Label" ||
               tagName == "ToggleButton" || tagName == "Run" ||
               tagName == "GroupBox" || tagName == "Expander" ||
               tagName == "TabItem" || tagName == "MenuItem";
    }

    public void BeginXamlInlineTextEdit(int elemId, string tagName) {
        if (elemId < 0 || this._xamlInlineOverlayCanvas == null || this._xamlInlineEditBox == null) { return; }
        string tag = tagName == null ? "" : tagName;
        if (!this.IsTextEditableXamlTag(tag)) { return; }
        string propName = "Text";
        if (tag == "Button" || tag == "Label" || tag == "CheckBox" || tag == "RadioButton" || tag == "ToggleButton") {
            propName = "Content";
        } else if (tag == "GroupBox" || tag == "Expander" || tag == "TabItem" || tag == "MenuItem") {
            propName = "Header";
        }
        string curVal = this.FindStagedXamlPropVal(propName, "");
        this._xamlInlineEditElemId = elemId;
        this._xamlInlineEditPropName = propName;
        this._xamlInlineEditCommitted = false;
        this._xamlInlineEditActive = true;
        this._xamlInlineEditBox.Text = curVal;
        this.SyncXamlInlineEditBoxBounds();
        this._xamlInlineOverlayCanvas.Visibility = Visibility.Visible;
        this._xamlInlineEditBox.Focus();
        this._xamlInlineEditBox.SelectAll();
    }

    public void CommitXamlInlineTextEdit() {
        if (!this._xamlInlineEditActive) { return; }
        this._xamlInlineEditCommitted = true;
        this._xamlInlineEditActive = false;
        if (this._xamlInlineOverlayCanvas != null) {
            this._xamlInlineOverlayCanvas.Visibility = Visibility.Collapsed;
        }
        int targetId = this._xamlInlineEditElemId;
        string prop = this._xamlInlineEditPropName;
        string nextVal = (this._xamlInlineEditBox != null && this._xamlInlineEditBox.Text != null)
            ? this._xamlInlineEditBox.Text
            : "";
        if (targetId >= 0 && prop != null && prop.Length > 0) {
            this.CommitXamlAttrEdit(targetId, prop, nextVal);
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.Focus();
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void CancelXamlInlineTextEdit() {
        this._xamlInlineEditCommitted = true;
        this._xamlInlineEditActive = false;
        if (this._xamlInlineOverlayCanvas != null) {
            this._xamlInlineOverlayCanvas.Visibility = Visibility.Collapsed;
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.Focus();
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void UpdateXamlFlowSlotFeedback(float pointerLX, float pointerLY) {
        this._xamlFlowSlotVisible = false;
        bool isFlow = this.IsDomElemParentStackOrWrap(this._xamlAdornerElemId) ||
                      (this._xamlAdornerParentTag == "StackPanel" || this._xamlAdornerParentTag == "WrapPanel") ||
                      (this._xamlInspParentTag == "StackPanel" || this._xamlInspParentTag == "WrapPanel");
        if (!isFlow || this._xamlElIds == null || this._xamlAdornerElemId < 0) { return; }

        // Locate enclosing StackPanel / WrapPanel in _xamlElIds pre-order array
        int selfArrIdx = -1;
        for (int i = 0; i < this._xamlElIds.Length; i += 1) {
            if (this._xamlElIds[i] == this._xamlAdornerElemId) {
                selfArrIdx = i;
                break;
            }
        }
        if (selfArrIdx <= 0) { return; }

        float origMidX = this._xamlDragOrigX + this._xamlDragOrigW * 0.5f;
        float origMidY = this._xamlDragOrigY + this._xamlDragOrigH * 0.5f;
        int parentArrIdx = -1;
        for (int pi = selfArrIdx - 1; pi >= 0; pi -= 1) {
            string pTag = this._xamlElTags[pi];
            if (pTag != "StackPanel" && pTag != "WrapPanel") { continue; }
            float px0 = this._xamlElXs[pi];
            float py0 = this._xamlElYs[pi];
            float px1 = px0 + this._xamlElWs[pi];
            float py1 = py0 + this._xamlElHs[pi];
            if (origMidX >= px0 - 4.0f && origMidX <= px1 + 4.0f &&
                origMidY >= py0 - 4.0f && origMidY <= py1 + 4.0f) {
                parentArrIdx = pi;
                break;
            }
        }
        if (parentArrIdx < 0) { return; }

        float px = this._xamlElXs[parentArrIdx];
        float py = this._xamlElYs[parentArrIdx];
        float pw = this._xamlElWs[parentArrIdx];
        float ph = this._xamlElHs[parentArrIdx];
        bool isWrap = (this._xamlElTags[parentArrIdx] == "WrapPanel");

        // Collect direct sibling candidates inside parent bounds
        int[] sibIdx = new int[0];
        for (int si = parentArrIdx + 1; si < this._xamlElIds.Length; si += 1) {
            if (this._xamlElIds[si] == this._xamlAdornerElemId) { continue; }
            float sx = this._xamlElXs[si];
            float sy = this._xamlElYs[si];
            float sw = this._xamlElWs[si];
            float sh = this._xamlElHs[si];
            if (sx < px - 2.0f || sy < py - 2.0f || sx + sw > px + pw + 4.0f || sy + sh > py + ph + 4.0f) {
                continue;
            }
            // Skip nested descendants of an already collected sibling
            bool insidePrevSib = false;
            for (int k = 0; k < sibIdx.Length; k += 1) {
                int prev = sibIdx[k];
                if (sx >= this._xamlElXs[prev] && sy >= this._xamlElYs[prev] &&
                    sx + sw <= this._xamlElXs[prev] + this._xamlElWs[prev] + 1.0f &&
                    sy + sh <= this._xamlElYs[prev] + this._xamlElHs[prev] + 1.0f) {
                    insidePrevSib = true;
                    break;
                }
            }
            if (!insidePrevSib) {
                sibIdx.Push(si);
            }
        }

        // Infer flow orientation from WrapPanel default or sibling axis spread
        bool horiz = isWrap;
        if (!isWrap && sibIdx.Length >= 1) {
            int s0 = sibIdx[0];
            float dx0 = Math.Absf((this._xamlElXs[s0] + this._xamlElWs[s0] * 0.5f) - origMidX);
            float dy0 = Math.Absf((this._xamlElYs[s0] + this._xamlElHs[s0] * 0.5f) - origMidY);
            horiz = dx0 > dy0;
        }

        this._xamlFlowSlotVisible = true;
        this._xamlFlowSlotVerticalBar = horiz;
        this._xamlFlowSlotStart = horiz ? (py + 4.0f) : (px + 4.0f);
        this._xamlFlowSlotEnd = horiz ? (py + ph - 4.0f) : (px + pw - 4.0f);

        if (sibIdx.Length == 0) {
            this._xamlFlowSlotPos = horiz ? (px + 6.0f) : (py + 6.0f);
            return;
        }

        for (int i = 0; i < sibIdx.Length; i += 1) {
            int bi = sibIdx[i];
            float bx = this._xamlElXs[bi];
            float by = this._xamlElYs[bi];
            float bw = this._xamlElWs[bi];
            float bh = this._xamlElHs[bi];
            bool before = horiz ? (pointerLX < bx + bw * 0.5f) : (pointerLY < by + bh * 0.5f);
            if (isWrap && horiz) {
                before = (pointerLY < by - 2.0f) || (pointerLY <= by + bh + 2.0f && pointerLX < bx + bw * 0.5f);
            }
            if (before) {
                if (horiz) {
                    this._xamlFlowSlotStart = by;
                    this._xamlFlowSlotEnd = by + bh;
                    if (i > 0) {
                        int prev = sibIdx[i - 1];
                        this._xamlFlowSlotPos = (this._xamlElXs[prev] + this._xamlElWs[prev] + bx) * 0.5f;
                    } else {
                        this._xamlFlowSlotPos = Math.Maxf(px + 2.0f, bx - 3.0f);
                    }
                } else {
                    this._xamlFlowSlotStart = bx;
                    this._xamlFlowSlotEnd = bx + bw;
                    if (i > 0) {
                        int prevV = sibIdx[i - 1];
                        this._xamlFlowSlotPos = (this._xamlElYs[prevV] + this._xamlElHs[prevV] + by) * 0.5f;
                    } else {
                        this._xamlFlowSlotPos = Math.Maxf(py + 2.0f, by - 3.0f);
                    }
                }
                return;
            }
        }

        int last = sibIdx[sibIdx.Length - 1];
        if (horiz) {
            this._xamlFlowSlotStart = this._xamlElYs[last];
            this._xamlFlowSlotEnd = this._xamlElYs[last] + this._xamlElHs[last];
            this._xamlFlowSlotPos = this._xamlElXs[last] + this._xamlElWs[last] + 3.0f;
        } else {
            this._xamlFlowSlotStart = this._xamlElXs[last];
            this._xamlFlowSlotEnd = this._xamlElXs[last] + this._xamlElWs[last];
            this._xamlFlowSlotPos = this._xamlElYs[last] + this._xamlElHs[last] + 3.0f;
        }
    }

    public void OpenXamlGridTrackContextMenu(int gridId, bool isCol, int trackIdx, string curSpec) {
        var self = this;
        int capGrid = gridId;
        string capCol = isCol ? "1" : "0";
        string capIdx = EditorMath.IntToStr(trackIdx);
        float stageW = this.GetEffectiveXamlStageWidth();
        float stageH = this.GetEffectiveXamlStageHeight();

        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        MenuItem miStar = this.MakeStudioMenuItem("align_stretch_h", "1* (Proportional Star)", "", false, false, "Theme.AccentHover");
        miStar.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                         self.EncodePayloadPair("extra.isColumn", capCol) +
                         self.EncodePayloadPair("extra.trackIndex", capIdx) +
                         self.EncodePayloadPair("extra.newLengthPx", "-2") +
                         self.EncodePayloadPair("floatVal", "-2") +
                         self.EncodePayloadPair("textPayload", "1*") +
                         self.EncodePayloadPair("extra.canvasW", self.FloatToStr(stageW)) +
                         self.EncodePayloadPair("extra.canvasH", self.FloatToStr(stageH));
            self.DispatchCommand("xaml_resize_grid_track", enc);
        };
        cm.AddItem(miStar);

        MenuItem miAuto = this.MakeStudioMenuItem("auto_size", "Auto (Size to Content)", "", false, false, "Theme.Info");
        miAuto.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                         self.EncodePayloadPair("extra.isColumn", capCol) +
                         self.EncodePayloadPair("extra.trackIndex", capIdx) +
                         self.EncodePayloadPair("extra.newLengthPx", "-1") +
                         self.EncodePayloadPair("floatVal", "-1") +
                         self.EncodePayloadPair("textPayload", "Auto") +
                         self.EncodePayloadPair("extra.canvasW", self.FloatToStr(stageW)) +
                         self.EncodePayloadPair("extra.canvasH", self.FloatToStr(stageH));
            self.DispatchCommand("xaml_resize_grid_track", enc);
        };
        cm.AddItem(miAuto);

        MenuItem miPx = this.MakeStudioMenuItem("ruler", "120px (Fixed Pixels)", "", false, false, "Theme.TextSecondary");
        miPx.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                         self.EncodePayloadPair("extra.isColumn", capCol) +
                         self.EncodePayloadPair("extra.trackIndex", capIdx) +
                         self.EncodePayloadPair("extra.newLengthPx", "120") +
                         self.EncodePayloadPair("floatVal", "120") +
                         self.EncodePayloadPair("textPayload", "120") +
                         self.EncodePayloadPair("extra.canvasW", self.FloatToStr(stageW)) +
                         self.EncodePayloadPair("extra.canvasH", self.FloatToStr(stageH));
            self.DispatchCommand("xaml_resize_grid_track", enc);
        };
        cm.AddItem(miPx);

        cm.AddItem(this.MakeStudioMenuSeparator());
        MenuItem miDel = this.MakeStudioMenuItem("trash", "Delete Track (" + curSpec + ")", "", false, false, "Theme.Danger");
        miDel.Click += (object s, RoutedEventArgs e) => {
            string encDel = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                            self.EncodePayloadPair("extra.isColumn", capCol) +
                            self.EncodePayloadPair("extra.trackIndex", capIdx);
            self.DispatchCommand("xaml_delete_grid_track", encDel);
        };
        cm.AddItem(miDel);

        this._xamlGridTrackMenu = cm;
        cm.PlacementTarget = this.XamlAdornerCanvas;
        cm.IsOpen = true;
    }

    public void OpenXamlArtboardElementContextMenu(int elemId, float screenX, float screenY) {
        if (this.XamlAdornerCanvas == null) { return; }
        var self = this;
        int capEid = elemId;
        bool hasElem = (capEid >= 0);
        if (this._xamlArtboardContextMenu != null) {
            this._xamlArtboardContextMenu.IsOpen = false;
            this._xamlArtboardContextMenu.DisposeSubtree();
            this._xamlArtboardContextMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        var miDup = this.MakeStudioMenuItem("duplicate", this.LocText("MenuDupElement", "Duplicate"), "Ctrl+D", false, false, "Theme.TextSecondary");
        miDup.IsEnabled = hasElem;
        miDup.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_duplicate_selected", "");
            }
        };
        cm.AddItem(miDup);

        var miDel = this.MakeStudioMenuItem("trash", this.LocText("MenuDelElement", "Delete"), "Del", false, false, "Theme.Danger");
        miDel.IsEnabled = hasElem;
        miDel.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                if (!self.IsXamlElemInMultiSelection(capEid)) { self.DispatchCommand("xaml_select_element", sEnc); }
                self.DispatchCommand("xaml_delete_selected", "");
            }
        };
        cm.AddItem(miDel);

        cm.AddItem(this.MakeStudioMenuSeparator());

        var miGroupGrid = this.MakeStudioMenuItem("layout_grid", this.LocText("MenuGroupGrid", "Group into Grid"), "Ctrl+G", false, false, "Theme.AccentHover");
        miGroupGrid.IsEnabled = hasElem;
        miGroupGrid.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                if (!self.IsXamlElemInMultiSelection(capEid)) { self.DispatchCommand("xaml_select_element", sEnc); }
                self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "Grid"));
            }
        };
        cm.AddItem(miGroupGrid);

        var miGroupStack = this.MakeStudioMenuItem("widget_stack", this.LocText("MenuGroupStackPanel", "Group into StackPanel"), "", false, false, "Theme.AccentHover");
        miGroupStack.IsEnabled = hasElem;
        miGroupStack.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                if (!self.IsXamlElemInMultiSelection(capEid)) { self.DispatchCommand("xaml_select_element", sEnc); }
                self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "StackPanel"));
            }
        };
        cm.AddItem(miGroupStack);

        var miMakeUc = this.MakeStudioMenuItem("prefab", "Make Into UserControl...", "", false, false, "Theme.Purple");
        miMakeUc.IsEnabled = hasElem;
        miMakeUc.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                self.DispatchCommand("xaml_make_user_control", sEnc);
            }
        };
        cm.AddItem(miMakeUc);

            var miOpenDataTpl = this.MakeStudioMenuItem("template", "Edit original ItemTemplate…", "", false, false, "Theme.AccentHover");
            miOpenDataTpl.IsEnabled = hasElem;
            miOpenDataTpl.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("xaml_open_template_original",
                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid)) +
                    self.EncodePayloadPair("extra.itemTemplate", "1"));
            };
            cm.AddItem(miOpenDataTpl);
        var miEditDataTpl = this.MakeStudioMenuItem("template", "Edit an ItemTemplate Copy…", "", false, false, "Theme.Info");
        miEditDataTpl.IsEnabled = hasElem;
        miEditDataTpl.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string dEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                self.DispatchCommand("xaml_edit_data_template_copy", dEnc);
            }
        };
        cm.AddItem(miEditDataTpl);

        cm.AddItem(this.MakeStudioMenuSeparator());

        var miBringFwd = this.MakeStudioMenuItem("arrow_down", this.LocText("MenuBringForward", "Bring Forward"), "", false, false, "Theme.TextSecondary");
        miBringFwd.IsEnabled = hasElem;
        miBringFwd.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_reorder_selected", self.EncodePayloadPair("extra.delta", "1"));
            }
        };
        cm.AddItem(miBringFwd);

        var miSendBwd = this.MakeStudioMenuItem("arrow_up", this.LocText("MenuSendBackward", "Send Backward"), "", false, false, "Theme.TextSecondary");
        miSendBwd.IsEnabled = hasElem;
        miSendBwd.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_reorder_selected", self.EncodePayloadPair("extra.delta", "-1"));
            }
        };
        cm.AddItem(miSendBwd);

        cm.AddItem(this.MakeStudioMenuSeparator());

        var miViewCode = this.MakeStudioMenuItem("goto_code", this.LocText("MenuViewCode", "View Code"), "Alt+2", false, false, "Theme.Info");
        miViewCode.Click += (object s, RoutedEventArgs e) => {
            if (capEid >= 0) {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capEid));
                self.DispatchCommand("xaml_select_element", sEnc);
            }
            if (self._xamlSplitMode == 0) {
                self.SetXamlSplitViewMode(1);
            }
            if (self.XamlCodeWorkbench != null) {
                self.XamlCodeWorkbench.Focus();
            }
        };
        cm.AddItem(miViewCode);

        this._xamlArtboardContextMenu = cm;
        cm.Open(this.XamlAdornerCanvas, screenX, screenY);
    }

    public void OnXamlAdornerMiddleDown(MouseButtonEventArgs e) {
        if (e == null || this.XamlAdornerCanvas == null) { return; }
        if (this.CancelXaml3DMove()) { e.Handled = true; return; }
        this.CloseXamlToolFlyout();
        this.XamlAdornerCanvas.Focus();
        Point pt = e.GetPosition(this.XamlAdornerCanvas);
        this._xamlMmbPanActive = true;
        this._xamlPanDragActive = true;
        this._xamlPanStartMouseX = pt.X;
        this._xamlPanStartMouseY = pt.Y;
        this._xamlPanOrigX = this._xamlPanX;
        this._xamlPanOrigY = this._xamlPanY;
        this.XamlAdornerCanvas.CaptureMouse();
        e.Handled = true;
    }

    public void OnXamlAdornerMiddleUp(MouseButtonEventArgs e) {
        if (this._xamlMmbPanActive) {
            this._xamlMmbPanActive = false;
            this._xamlPanDragActive = false;
            if (this.XamlAdornerCanvas != null && !this._xamlRmbCandidate) {
                this.XamlAdornerCanvas.ReleaseMouseCapture();
            }
            if (e != null) { e.Handled = true; }
        }
    }

    public void OnXamlAdornerRightDown(MouseButtonEventArgs e) {
        if (e == null || this.XamlAdornerCanvas == null) { return; }
        if (this.CancelXaml3DMove()) { e.Handled = true; return; }
        if (this.HandleXamlPenRightClick()) {
            e.Handled = true;
            return;
        }
        Point pt = e.GetPosition(this.XamlAdornerCanvas);
        float lx = this.XamlScreenToArtboardX(pt.X);
        float ly = this.XamlScreenToArtboardY(pt.Y);

        if (this._xamlShowGridRailsOn && this._xamlActiveGridId >= 0 && this._xamlTrackIsCol.Length > 0) {
            float gx = 0.0f;
            float gy = 0.0f;
            float gw = this.GetEffectiveXamlStageWidth();
            float gh = this.GetEffectiveXamlStageHeight();
            for (int bi = 0; bi < this._xamlElIds.Length; bi += 1) {
                if (this._xamlElIds[bi] == this._xamlActiveGridId) {
                    gx = this._xamlElXs[bi];
                    gy = this._xamlElYs[bi];
                    gw = this._xamlElWs[bi];
                    gh = this._xamlElHs[bi];
                    break;
                }
            }
            if (ly >= gy - 19.0f && ly <= gy && lx >= gx && lx <= gx + gw) {
                float relColX = lx - gx;
                for (int ti = 0; ti < this._xamlTrackIsCol.Length; ti += 1) {
                    if (!this._xamlTrackIsCol[ti]) { continue; }
                    if (relColX >= this._xamlTrackStarts[ti] && relColX <= this._xamlTrackStarts[ti] + this._xamlTrackLengths[ti]) {
                        this.OpenXamlGridTrackContextMenu(this._xamlActiveGridId, true, this._xamlTrackIndices[ti], this._xamlTrackSpecs[ti]);
                        e.Handled = true;
                        return;
                    }
                }
            }
            if (lx >= gx - 19.0f && lx <= gx && ly >= gy && ly <= gy + gh) {
                float relRowY = ly - gy;
                for (int ti = 0; ti < this._xamlTrackIsCol.Length; ti += 1) {
                    if (this._xamlTrackIsCol[ti]) { continue; }
                    if (relRowY >= this._xamlTrackStarts[ti] && relRowY <= this._xamlTrackStarts[ti] + this._xamlTrackLengths[ti]) {
                        this.OpenXamlGridTrackContextMenu(this._xamlActiveGridId, false, this._xamlTrackIndices[ti], this._xamlTrackSpecs[ti]);
                        e.Handled = true;
                        return;
                    }
                }
            }
        }

        this.XamlAdornerCanvas.Focus();
        this._xamlRmbCandidate = true;
        this._xamlRmbDidPan = false;
        this._xamlRmbStartX = pt.X;
        this._xamlRmbStartY = pt.Y;
        this._xamlPanOrigX = this._xamlPanX;
        this._xamlPanOrigY = this._xamlPanY;
        this.XamlAdornerCanvas.CaptureMouse();
        e.Handled = true;
    }

    public void OnXamlAdornerRightUp(MouseButtonEventArgs e) {
        if (!this._xamlRmbCandidate) { return; }
        this._xamlRmbCandidate = false;
        bool didPan = this._xamlRmbDidPan;
        this._xamlRmbDidPan = false;
        if (this.XamlAdornerCanvas != null && !this._xamlMmbPanActive && !this._xamlPanDragActive) {
            this.XamlAdornerCanvas.ReleaseMouseCapture();
        }
        if (e == null || this.XamlAdornerCanvas == null) { return; }
        Point pt = e.GetPosition(this.XamlAdornerCanvas);
        float rdx = pt.X - this._xamlRmbStartX;
        float rdy = pt.Y - this._xamlRmbStartY;
        if (!didPan && (rdx * rdx + rdy * rdy) <= 16.0f) {
            float lx = this.XamlScreenToArtboardX(pt.X);
            float ly = this.XamlScreenToArtboardY(pt.Y);
            int hitIdx = this.FindDeepestArtboardElemIndexAt(lx, ly);
            int targetEid = this._xamlAdornerElemId;
            if (hitIdx >= 0 && hitIdx < this._xamlElIds.Length) {
                int hitEid = this._xamlElIds[hitIdx];
                if (hitEid >= 0) {
                    targetEid = hitEid;
                    if (hitEid != this._xamlAdornerElemId) {
                        string sEnc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(hitEid)) +
                                      this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(hitEid));
                        this.DispatchCommand("xaml_select_element", sEnc);
                    }
                }
            }
            if (!this._xamlLocaleRtl) { this.OpenXamlArtboardElementContextMenu(targetEid, e.X, e.Y); }
        }
        e.Handled = true;
    }

    // The document polygon is in canvas DIPs before editor zoom/pan.
    public void HostSetLastXamlProjectedQuad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) {
        int i = this._xamlElIds.Length - 1;
        if (i < 0 || this._xamlElQuadX == null || this._xamlElQuadY == null) { return; }
        int at = i * 4;
        this._xamlElQuadX[at] = x0; this._xamlElQuadY[at] = y0;
        this._xamlElQuadX[at + 1] = x1; this._xamlElQuadY[at + 1] = y1;
        this._xamlElQuadX[at + 2] = x2; this._xamlElQuadY[at + 2] = y2;
        this._xamlElQuadX[at + 3] = x3; this._xamlElQuadY[at + 3] = y3;
    }

    // Affine transforms preserve the diagonal midpoint. A perspective quadrilateral
    // does not; rectangular 2D resize/pivot hit targets are unsafe in that case.
    private bool IsXamlPerspectiveQuad(int index) {
        int at = index * 4;
        if (index < 0 || this._xamlElQuadX == null || this._xamlElQuadY == null ||
            at + 3 >= this._xamlElQuadX.Length || at + 3 >= this._xamlElQuadY.Length) { return false; }
        float dx = this._xamlElQuadX[at] + this._xamlElQuadX[at + 2] - this._xamlElQuadX[at + 1] - this._xamlElQuadX[at + 3];
        float dy = this._xamlElQuadY[at] + this._xamlElQuadY[at + 2] - this._xamlElQuadY[at + 1] - this._xamlElQuadY[at + 3];
        return Math.Absf(dx) > 0.05f || Math.Absf(dy) > 0.05f;
    }

    private int GetXamlSelectedPerspectiveQuad() {
        if (this._xamlElIds != null && this._xamlAdornerElemId >= 0) {
            for (int i = 0; i < this._xamlElIds.Length; i += 1) {
                if (this._xamlElIds[i] == this._xamlAdornerElemId) {
                    return this.IsXamlPerspectiveQuad(i) ? i : -1;
                }
            }
        }
        return -1;
    }

    private void DrawXamlPerspectiveQuad(DrawingContext dc, int index, uint ink, float stroke, float dx, float dy) {
        int at = index * 4;
        for (int edge = 0; edge < 4; edge += 1) {
            int p = at + edge;
            int q = at + (edge + 1) % 4;
            dc.DrawLine(this._xamlElQuadX[p] + dx, this._xamlElQuadY[p] + dy,
                        this._xamlElQuadX[q] + dx, this._xamlElQuadY[q] + dy, ink, stroke);
        }
    }

    private bool XamlProjectedQuadContains(int index, float lx, float ly) {
        int at = index * 4;
        if (this._xamlElQuadX == null || at + 3 >= this._xamlElQuadX.Length) { return true; }
        bool pos = false;
        bool neg = false;
        for (int edge = 0; edge < 4; edge += 1) {
            int i = at + edge;
            int j = at + (edge + 1) % 4;
            float x = this._xamlElQuadX[i];
            float y = this._xamlElQuadY[i];
            float v = (this._xamlElQuadX[j] - x) * (ly - y) - (this._xamlElQuadY[j] - y) * (lx - x);
            if (v > 0.01f) { pos = true; }
            if (v < -0.01f) { neg = true; }
            if (pos && neg) { return false; }
        }
        return true;
    }

    public int FindDeepestArtboardElemIndexAt(float lx, float ly) {
        if (this._xamlElIds == null) { return -1; }
        int bestIdx = -1;
        int bestDepth = -1;
        int bestZ = -2147483647;
        for (int i = 0; i < this._xamlElIds.Length; i += 1) {
            int eid = this._xamlElIds[i];
            if (eid < 0) { continue; }
            if (this._xamlElHitTestable != null && i < this._xamlElHitTestable.Length && !this._xamlElHitTestable[i]) {
                continue;
            }
            if (this.IsXamlElementLockedLocal(eid)) { continue; }
            float ew = this._xamlElWs[i];
            float eh = this._xamlElHs[i];
            if (ew <= 0.5f || eh <= 0.5f) { continue; }
            if (lx < this._xamlElXs[i] || lx > this._xamlElXs[i] + ew ||
                ly < this._xamlElYs[i] || ly > this._xamlElYs[i] + eh) {
                continue;
            }
            if (!this.XamlProjectedQuadContains(i, lx, ly)) { continue; }
            int d = (this._xamlElDepths != null && i < this._xamlElDepths.Length) ? this._xamlElDepths[i] : 0;
            int z = (this._xamlElZOrders != null && i < this._xamlElZOrders.Length) ? this._xamlElZOrders[i] : 0;
            if (bestIdx < 0 || d > bestDepth ||
                (d == bestDepth && (z > bestZ || (z == bestZ && eid > this._xamlElIds[bestIdx])))) {
                bestIdx = i;
                bestDepth = d;
                bestZ = z;
            }
        }
        return bestIdx;
    }

    public void OnXamlAdornerLeftDown(MouseButtonEventArgs e) {
        if (e == null || this.XamlAdornerCanvas == null) { return; }
        this.CancelXaml3DMove();
        this.CloseXamlToolFlyout();
        if (this._xamlInlineEditActive) {
            this.CommitXamlInlineTextEdit();
        }
        this.XamlAdornerCanvas.Focus();
        Point pt = e.GetPosition(this.XamlAdornerCanvas);
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        float zm = this._xamlArtboardZoom > 0.1f ? this._xamlArtboardZoom : 1.0f;

        // 0. Hand Pan Tool (H) or Spacebar+Drag
        if (this._xamlActiveTool == "pan" || this._xamlSpaceHeld) {
            if (e.ClickCount >= 2) {
                this._xamlPanX = 44.0f;
                this._xamlPanY = 44.0f;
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

        if (this._xamlActiveTool == "move3d" && !ctrl && this.TryBeginXaml3DMove(pt.X, pt.Y, lx, ly, zm)) {
            e.Handled = true;
            return;
        }

        this._xamlCanvasCloneSource = -1;
        this._xamlGridAltDrag = false;
        bool altAtPress = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
        if (this._xamlActiveTool == "zoom") {
            this._xamlZoomPickActive = true;
            this._xamlZoomPickOut = altAtPress;
            this._xamlZoomPickStartX = pt.X;
            this._xamlZoomPickStartY = pt.Y;
            this._xamlZoomPickX = pt.X;
            this._xamlZoomPickY = pt.Y;
            this.XamlAdornerCanvas.CaptureMouse();
            e.Handled = true;
            return;
        }

        if (this._xamlLocaleRtl) {
            string pick = this.EncodePayloadPair("xamlClickX", this.FloatToStr(lx)) +
                this.EncodePayloadPair("xamlClickY", this.FloatToStr(ly)) +
                this.EncodePayloadPair("extra.directLeaf", "1") +
                this.EncodePayloadPair("extra.ctrlToggle", ctrl ? "1" : "0");
            this.DispatchCommand("xaml_canvas_click", pick);
            e.Handled = true;
            return;
        }

        bool shiftAtPress = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        if (this.BeginXamlDrawingPointer(lx, ly, zm, shiftAtPress, altAtPress, e.ClickCount)) { e.Handled = true; return; }

        // 0.5 ElementName Eyedropper Mode (triggered from Binding Builder 2.0)
        if (this._xamlActiveTool == "pick_element_name") {
            int pickIdx = this.FindDeepestArtboardElemIndexAt(lx, ly);
            if (pickIdx >= 0 && pickIdx < this._xamlElIds.Length) {
                int pickedId = this._xamlElIds[pickIdx];
                string pickedName = this.FindDomNodeXNameById(pickedId);
                if (pickedName.Length == 0) {
                    pickedName = this._xamlElTags[pickIdx] + EditorMath.IntToStr(pickedId);
                    string renEnc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(pickedId)) +
                                    this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(pickedId)) +
                                    this.EncodePayloadPair("textPayload", pickedName);
                    this.DispatchCommand("xaml_rename_element", renEnc);
                }
                this.ApplyPickedElementNameToBindingBuilder(pickedName);
            }
            this.SelectXamlModalTool("select");
            e.Handled = true;
            return;
        }

        // 0.8 Draggable Artboard Right / Bottom / Corner Responsive Resize Grips
        int artGrip = this.HitTestArtboardResizeGripLocal(lx, ly);
        if (artGrip > 0 && !ctrl) {
            this._xamlArtboardResizeActive = true;
            this._xamlArtboardResizeEdge = artGrip;
            this._xamlArtboardResizeStartX = lx;
            this._xamlArtboardResizeStartY = ly;
            this._xamlArtboardResizeOrigW = this._xamlDesignW;
            this._xamlArtboardResizeOrigH = this._xamlDesignH;
            this.XamlAdornerCanvas.CaptureMouse();
            e.Handled = true;
            return;
        }

        // 0.9 On-Canvas 4-Edge Margin Anchor Pin Stubs (Click to toggle Left/Top/Right/Bottom chain)
        if (!ctrl && !altAtPress && this._xamlAdornerElemId >= 0 && !this._xamlAdornerLocked) {
            int pinEdge = this.HitTestXamlMarginAnchorPinLocal(lx, ly);
            if (pinEdge >= 0) {
                string encPin = this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                                this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                                this.EncodePayloadPair("extra.edgeIndex", EditorMath.IntToStr(pinEdge));
                this.DispatchCommand("xaml_toggle_anchor_chain", encPin);
                e.Handled = true;
                return;
            }
        }

        // 1. Blend Grid Rail Header (Outside UI at [gy-22..gy] & [gx-22..gx]): Divider Drag, Mode Cycle, or Split
        if (this._xamlShowGridRailsOn && this._xamlActiveGridId >= 0 && this._xamlTrackIsCol.Length > 0) {
            float gx = 0.0f;
            float gy = 0.0f;
            float gw = this.GetEffectiveXamlStageWidth();
            float gh = this.GetEffectiveXamlStageHeight();
            for (int bi = 0; bi < this._xamlElIds.Length; bi += 1) {
                if (this._xamlElIds[bi] == this._xamlActiveGridId) {
                    gx = this._xamlElXs[bi];
                    gy = this._xamlElYs[bi];
                    gw = this._xamlElWs[bi];
                    gh = this._xamlElHs[bi];
                    break;
                }
            }
            float divTol = 6.0f / zm;
            if (ly >= gy - 23.0f && ly <= gy && lx >= gx && lx <= gx + gw + divTol) {
                float relColX = lx - gx;
                // 1a. Hit-test column splitter dividers first
                for (int ti = 0; ti < this._xamlTrackIsCol.Length; ti += 1) {
                    if (!this._xamlTrackIsCol[ti]) { continue; }
                    float endX = this._xamlTrackStarts[ti] + this._xamlTrackLengths[ti];
                    if (Math.Absf(relColX - endX) <= divTol) {
                        this._xamlGridSplitDragging = true;
                        this._xamlGridSplitIsCol = true;
                        this._xamlGridSplitTrackIdx = this._xamlTrackIndices[ti];
                        this._xamlGridSplitArrIdx = ti;
                        this._xamlGridSplitStartPos = relColX;
                        this._xamlGridSplitOrigLen = this._xamlTrackLengths[ti];
                        this._xamlGridSplitPreviewLen = this._xamlTrackLengths[ti];
                        this.XamlAdornerCanvas.CaptureMouse();
                        e.Handled = true;
                        return;
                    }
                }
                // 1b. Hit-test column pill to cycle mode (1* -> px -> Auto)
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
                                  this.EncodePayloadPair("extra.offsetPx", this.FloatToStr(relColX / this._xamlRailScaleX));
                this.DispatchCommand("xaml_split_grid_track", encSplit);
                e.Handled = true;
                return;
            }
            if (lx >= gx - 23.0f && lx <= gx && ly >= gy && ly <= gy + gh + divTol) {
                float relRowY = ly - gy;
                // 1a. Hit-test row splitter dividers first
                for (int ti = 0; ti < this._xamlTrackIsCol.Length; ti += 1) {
                    if (this._xamlTrackIsCol[ti]) { continue; }
                    float endY = this._xamlTrackStarts[ti] + this._xamlTrackLengths[ti];
                    if (Math.Absf(relRowY - endY) <= divTol) {
                        this._xamlGridSplitDragging = true;
                        this._xamlGridSplitIsCol = false;
                        this._xamlGridSplitTrackIdx = this._xamlTrackIndices[ti];
                        this._xamlGridSplitArrIdx = ti;
                        this._xamlGridSplitStartPos = relRowY;
                        this._xamlGridSplitOrigLen = this._xamlTrackLengths[ti];
                        this._xamlGridSplitPreviewLen = this._xamlTrackLengths[ti];
                        this.XamlAdornerCanvas.CaptureMouse();
                        e.Handled = true;
                        return;
                    }
                }
                // 1b. Hit-test row pill to cycle mode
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
                                   this.EncodePayloadPair("extra.offsetPx", this.FloatToStr(relRowY / this._xamlRailScaleY));
                this.DispatchCommand("xaml_split_grid_track", encSplitR);
                e.Handled = true;
                return;
            }
        }

        // 2. Draw-to-Insert Rubberband Mode
        if (this.IsCreationToolActive()) {
            this._xamlRubberbandDismissGuard = this._xamlSuppressArtboardClickInsert;
            this._xamlSuppressArtboardClickInsert = false;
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
            string brushProp = (this._xamlInspBrushTarget != null && this._xamlInspBrushTarget.Length > 0)
                ? this._xamlInspBrushTarget
                : "Background";
            string encEye = this.EncodePayloadPair("xamlClickX", this.FloatToStr(lx)) +
                            this.EncodePayloadPair("xamlClickY", this.FloatToStr(ly)) +
                            this.EncodePayloadPair("propPath", brushProp) +
                            this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._xamlAdornerElemId));
            this.DispatchCommand("xaml_eyedropper_pick", encEye);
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

        // Only the native-verified literal path handles may capture this click.
        if (!ctrl && this.BeginXamlPathVertexDrag(pt.X, pt.Y, e.ClickCount)) {
            e.Handled = true;
            return;
        }
        // Double-click outside path handles while in Direct Select (A) returns cleanly to Select (V).
        if (!ctrl && e.ClickCount >= 2 && this._xamlActiveTool == "direct") {
            this.SelectXamlModalTool("select");
            e.Handled = true;
            return;
        }

        // 3.9 RenderTransform Tool (E) or VSM/Storyboard Recording on Layout-Constrained Elements
        bool useRenderTransformDrag =
            (this._xamlActiveTool == "transform") ||
            ((this._xamlVsmRecording || this._xamlSbScrubPreviewActive) && !this._xamlAdornerCanFreeMove);
        if (this._xamlAdornerVisible && this._xamlAdornerW > 0.5f && this._xamlAdornerH > 0.5f &&
            this.GetXamlSelectedPerspectiveQuad() < 0 && !ctrl && !this._xamlAdornerLocked && useRenderTransformDrag &&
            (this._xamlActiveTool == "transform" || this._xamlActiveTool == "select")) {
            int xfHandle = this.HitTestXamlAdornerHandleLocal(lx, ly);
            bool inXfBody = lx >= this._xamlAdornerX && lx <= this._xamlAdornerX + this._xamlAdornerW &&
                            ly >= this._xamlAdornerY && ly <= this._xamlAdornerY + this._xamlAdornerH;
            if (this.HitTestXamlPivotHandleLocal(lx, ly)) {
                this._xamlPivotDragActive = true;
                this.XamlAdornerCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
            if (this.HitTestXamlRotateHandleLocal(lx, ly)) {
                if (e.ClickCount >= 2 && this._xamlAdornerElemId >= 0) {
                    this._xamlAdornerAngleDeg = 0.0f;
                    this.PreviewLiveRotateOnArtboard(0.0f, this._xamlAdornerPivotX, this._xamlAdornerPivotY);
                    string encReset0 = this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                                       this.EncodePayloadPair("floatVal", "0") +
                                       this.EncodePayloadPair("extra.angleDeg", "0") +
                                       this.EncodePayloadPair("extra.pivotX", this.FloatToStr(this._xamlAdornerPivotX)) +
                                       this.EncodePayloadPair("extra.pivotY", this.FloatToStr(this._xamlAdornerPivotY)) +
                                       this.BuildVsmRecordingExtraPayload();
                    this.DispatchCommand("xaml_set_rotate_transform", encReset0);
                    this.XamlAdornerCanvas.InvalidateDraw();
                    e.Handled = true;
                    return;
                }
                float pivX0 = this._xamlAdornerX + this._xamlAdornerW * this._xamlAdornerPivotX;
                float pivY0 = this._xamlAdornerY + this._xamlAdornerH * this._xamlAdornerPivotY;
                this._xamlRotateDragActive = true;
                this._xamlRotateStartAngleDeg = this.ComputeXamlAngleDeg(lx - pivX0, ly - pivY0);
                this._xamlRotateOrigDeg = this._xamlAdornerAngleDeg;
                this.XamlAdornerCanvas.Cursor = CursorKind.Hand;
                this.XamlAdornerCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
            if (xfHandle >= 0 || inXfBody) {
                this._xamlXfDragActive = true;
                this._xamlXfDragHandle = xfHandle;
                this._xamlDragStartLX = lx;
                this._xamlDragStartLY = ly;
                this._xamlDragOrigX = this._xamlAdornerX;
                this._xamlDragOrigY = this._xamlAdornerY;
                this._xamlDragOrigW = this._xamlAdornerW;
                this._xamlDragOrigH = this._xamlAdornerH;
                this._xamlXfOrigTx = this._xamlXfTx;
                this._xamlXfOrigTy = this._xamlXfTy;
                this._xamlXfOrigSx = this._xamlXfSx;
                this._xamlXfOrigSy = this._xamlXfSy;
                this.XamlAdornerCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
        }

        // 4. Gizmos, Double-Click Inline Text Edit, Resize Handle or Drag Move
        if (this._xamlAdornerVisible && this._xamlAdornerW > 0.5f && this._xamlAdornerH > 0.5f && !ctrl && this._xamlActiveTool == "select") {
            float aw = this._xamlAdornerW;
            float ah = this._xamlAdornerH;
            bool insideBody = lx >= this._xamlAdornerX && lx <= this._xamlAdornerX + aw &&
                              ly >= this._xamlAdornerY && ly <= this._xamlAdornerY + ah;

            // Alt is routed by the hit item's parent below, never to resize/pivot.
            if (!this._xamlAdornerLocked && !altAtPress) {
                // 4a-0. Double-click <MotionView> -> in-place breadcrumb drill-down to .amob
                if (e.ClickCount >= 2 && insideBody && this._xamlAdornerElemId >= 0 &&
                    this._xamlAdornerTag == "MotionView") {
                    string encDrill = this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                                      this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlAdornerElemId));
                    this.DispatchCommand("drill_down", encDrill);
                    e.Handled = true;
                    return;
                }

                // 4a-1. Double-click <Path> -> enter Path Edit mode (Direct Selection A)
                if (e.ClickCount >= 2 && insideBody && this._xamlAdornerElemId >= 0 &&
                    this._xamlAdornerTag == "Path") {
                    this.SelectXamlModalTool("direct");
                    e.Handled = true;
                    return;
                }

                // 4a. Double-click selected text-bearing element -> inline TextBox edit (Text / Content / Header)
                if (e.ClickCount >= 2 && insideBody && this._xamlAdornerElemId >= 0 &&
                    this.IsTextEditableXamlTag(this._xamlAdornerTag)) {
                    this.BeginXamlInlineTextEdit(this._xamlAdornerElemId, this._xamlAdornerTag);
                    e.Handled = true;
                    return;
                }

                // 4b. 8-point Resize Handles
                int hIdx = this.HitTestXamlAdornerHandleLocal(lx, ly);

                // 4c. Center Pivot Crosshair Drag (when not hitting a resize handle)
                if (hIdx < 0 && this.HitTestXamlPivotHandleLocal(lx, ly)) {
                    this._xamlPivotDragActive = true;
                    this.XamlAdornerCanvas.CaptureMouse();
                    e.Handled = true;
                    return;
                }

                // 4d. Top-Center Rotation Knob & Outer-Corner Rotation Zones (Double-click resets to 0°)
                if (hIdx < 0 && this.HitTestXamlRotateHandleLocal(lx, ly)) {
                    if (e.ClickCount >= 2 && this._xamlAdornerElemId >= 0) {
                        this._xamlAdornerAngleDeg = 0.0f;
                        this.PreviewLiveRotateOnArtboard(0.0f, this._xamlAdornerPivotX, this._xamlAdornerPivotY);
                        string encReset = this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                                          this.EncodePayloadPair("floatVal", "0") +
                                          this.EncodePayloadPair("extra.angleDeg", "0") +
                                          this.EncodePayloadPair("extra.pivotX", this.FloatToStr(this._xamlAdornerPivotX)) +
                                          this.EncodePayloadPair("extra.pivotY", this.FloatToStr(this._xamlAdornerPivotY)) +
                                          this.BuildVsmRecordingExtraPayload();
                        this.DispatchCommand("xaml_set_rotate_transform", encReset);
                        this.XamlAdornerCanvas.InvalidateDraw();
                        e.Handled = true;
                        return;
                    }
                    float pivX = this._xamlAdornerX + aw * this._xamlAdornerPivotX;
                    float pivY = this._xamlAdornerY + ah * this._xamlAdornerPivotY;
                    this._xamlRotateDragActive = true;
                    this._xamlRotateStartAngleDeg = this.ComputeXamlAngleDeg(lx - pivX, ly - pivY);
                    this._xamlRotateOrigDeg = this._xamlAdornerAngleDeg;
                    this.XamlAdornerCanvas.Cursor = CursorKind.Hand;
                    this.XamlAdornerCanvas.CaptureMouse();
                    e.Handled = true;
                    return;
                }

                if (hIdx >= 0) {
                    this._xamlClickSentOnDown = false;
                    this._xamlDragActive = true;
                    this._xamlDragMoved = true;
                    this._xamlDragStartScreenX = pt.X;
                    this._xamlDragStartScreenY = pt.Y;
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
                    this._xamlFlowSlotVisible = false;
                    this.XamlAdornerCanvas.CaptureMouse();
                    e.Handled = true;
                    return;
                }
            }
        }

        // 5. Single-Stroke Hit-Select + Drag, Flow Sibling Reorder, or Marquee Box Selection
        if (this._xamlActiveTool == "select" || this._xamlActiveTool == "direct") {
            int deepIdx = this.FindDeepestArtboardElemIndexAt(lx, ly);
            bool isBackdrop = this.IsArtboardStageBackdropElemIndex(deepIdx);
            bool shiftHeld = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());

            if (isBackdrop) {
                this._xamlMarqueeSelectActive = true;
                this._xamlMarqueeMoved = false;
                this._xamlMarqueeAdditive = ctrl || shiftHeld;
                this._xamlDragStartScreenX = pt.X;
                this._xamlDragStartScreenY = pt.Y;
                this._xamlMarqueeStartLX = lx;
                this._xamlMarqueeStartLY = ly;
                this._xamlMarqueeCurLX = lx;
                this._xamlMarqueeCurLY = ly;
                this.XamlAdornerCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }

            if (!ctrl && this._xamlActiveTool == "select") {
                int hitElemId = this._xamlElIds[deepIdx];
                if (altAtPress && this._xamlAdornerVisible && this._xamlAdornerElemId >= 0 &&
                    this.XamlDomParentTag(this._xamlAdornerElemId) == "Canvas" &&
                    lx >= this._xamlAdornerX && lx <= this._xamlAdornerX + this._xamlAdornerW &&
                    ly >= this._xamlAdornerY && ly <= this._xamlAdornerY + this._xamlAdornerH) {
                    // Keep the selected composite rather than cloning a hit descendant.
                    hitElemId = this._xamlAdornerElemId;
                }
                bool alreadyInMulti = (this._xamlMultiSelIds != null && this._xamlMultiSelIds.Length > 1 &&
                                       this.IsXamlElemInMultiSelection(hitElemId));
                this._xamlClickSentOnDown = false;
                if (hitElemId != this._xamlAdornerElemId && !alreadyInMulti) {
                    string encDeep = this.EncodePayloadPair("entityId", EditorMath.IntToStr(hitElemId)) +
                                     this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(hitElemId)) +
                                     this.EncodePayloadPair("extra.ctrlToggle", "0") +
                                     this.EncodePayloadPair("extra.shiftRange", shiftHeld ? "1" : "0");
                    this.DispatchCommand("xaml_select_element", encDeep);
                    this._xamlAdornerElemId = hitElemId;
                    this._xamlAdornerTag = this._xamlElTags[deepIdx];
                    this._xamlAdornerX = this._xamlElXs[deepIdx];
                    this._xamlAdornerY = this._xamlElYs[deepIdx];
                    this._xamlAdornerW = this._xamlElWs[deepIdx];
                    this._xamlAdornerH = this._xamlElHs[deepIdx];
                    this._xamlAdornerVisible = true;
                    this._xamlAdornerLocked = this.IsXamlElementLockedLocal(hitElemId);
                    this._xamlAdornerCanFreeMove = (this._xamlElCanFreeMove != null && deepIdx < this._xamlElCanFreeMove.Length)
                        ? this._xamlElCanFreeMove[deepIdx]
                        : false;
                    this._xamlClickSentOnDown = true;
                }

                if (this._xamlAdornerLocked) {
                    this.XamlAdornerCanvas.InvalidateDraw();
                    e.Handled = true;
                    return;
                }

                if (altAtPress) {
                    string parentTag = this.XamlDomParentTag(this._xamlAdornerElemId);
                    if (parentTag == "Grid") {
                        this._xamlGridAltDrag = true;
                    } else if (parentTag == "Canvas" && this._xamlAdornerCanFreeMove &&
                               (this._xamlMultiSelIds == null || this._xamlMultiSelIds.Length <= 1) &&
                               !this._xamlVsmRecording && !this._xamlArtboardRecActive) {
                        this._xamlCanvasCloneSource = this._xamlAdornerElemId;
                    } else {
                        this.HostShowToast("warning", "Alt-drag copies one Canvas child outside recording. Use Ctrl+D for other layouts.");
                        e.Handled = true;
                        return;
                    }
                }

                if (!this._xamlAdornerCanFreeMove) {
                    if (this.IsDomElemParentStackOrWrap(this._xamlAdornerElemId)) {
                        this._xamlFlowDragActive = true;
                        this._xamlDragMoved = false;
                        this._xamlDragStartScreenX = pt.X;
                        this._xamlDragStartScreenY = pt.Y;
                        this._xamlDragStartLX = lx;
                        this._xamlDragStartLY = ly;
                        this._xamlDragOrigX = this._xamlAdornerX;
                        this._xamlDragOrigY = this._xamlAdornerY;
                        this._xamlDragOrigW = this._xamlAdornerW;
                        this._xamlDragOrigH = this._xamlAdornerH;
                        this._xamlFlowSlotVisible = false;
                        this.XamlAdornerCanvas.CaptureMouse();
                        this.XamlAdornerCanvas.InvalidateDraw();
                        e.Handled = true;
                        return;
                    }
                    this._xamlLayoutLockedCueActive = true;
                    this._xamlLayoutLockedCueText = "";
                    this._xamlDragMoved = false;
                    this._xamlDragStartScreenX = pt.X;
                    this._xamlDragStartScreenY = pt.Y;
                    this._xamlDragStartLX = lx;
                    this._xamlDragStartLY = ly;
                    this.XamlAdornerCanvas.CaptureMouse();
                    this.XamlAdornerCanvas.InvalidateDraw();
                    e.Handled = true;
                    return;
                }

                this._xamlDragActive = true;
                this._xamlDragMoved = false;
                this._xamlDragStartScreenX = pt.X;
                this._xamlDragStartScreenY = pt.Y;
                this._xamlDragHandle = -1;
                this._xamlDragStartLX = lx;
                this._xamlDragStartLY = ly;
                this._xamlDragOrigX = this._xamlAdornerX;
                this._xamlDragOrigY = this._xamlAdornerY;
                this._xamlDragOrigW = this._xamlAdornerW;
                this._xamlDragOrigH = this._xamlAdornerH;
                this._xamlDragCurDx = 0.0f;
                this._xamlDragCurDy = 0.0f;
                this._xamlLiveHasGuideX = false;
                this._xamlLiveHasGuideY = false;
                this._xamlFlowSlotVisible = false;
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
        if (this.UpdateXaml3DMove(pt.X, pt.Y, KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()))) {
            e.Handled = true;
            return;
        }
        float drawZoom = this._xamlArtboardZoom > 0.1f ? this._xamlArtboardZoom : 1.0f;
        this.MoveXamlDrawingPointer(this.XamlScreenToArtboardX(pt.X), this.XamlScreenToArtboardY(pt.Y),
            drawZoom, KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt()));
        if (this.UpdateXamlPathVertexDrag(pt.X, pt.Y)) { return; }
        this.HoverXamlPathSegment(pt.X, pt.Y);
        float prevMouseX = this._xamlHoverMouseX;
        float prevMouseY = this._xamlHoverMouseY;
        this._xamlHoverMouseX = pt.X;
        this._xamlHoverMouseY = pt.Y;

        if (this._xamlZoomPickActive) {
            this._xamlZoomPickX = pt.X;
            this._xamlZoomPickY = pt.Y;
            e.Handled = true;
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }
        if (this._xamlPanDragActive) {
            this._xamlFitOnResize = false;
            this._xamlPendingRealFit = false;
            this.SyncXamlZoomButtonLabel();
            this._xamlPanX = this._xamlPanOrigX + (pt.X - this._xamlPanStartMouseX);
            this._xamlPanY = this._xamlPanOrigY + (pt.Y - this._xamlPanStartMouseY);
            this.ApplyXamlArtboardTransform();
            return;
        }

        if (this._xamlRmbCandidate) {
            float rdx = pt.X - this._xamlRmbStartX;
            float rdy = pt.Y - this._xamlRmbStartY;
            if (this._xamlRmbDidPan || (rdx * rdx + rdy * rdy) > 16.0f) {
                this._xamlRmbDidPan = true;
                this._xamlFitOnResize = false;
                this._xamlPendingRealFit = false;
                this.SyncXamlZoomButtonLabel();
                this._xamlPanX = this._xamlPanOrigX + rdx;
                this._xamlPanY = this._xamlPanOrigY + rdy;
                this.ApplyXamlArtboardTransform();
            }
            return;
        }

        float lx = this.XamlScreenToArtboardX(pt.X);
        float ly = this.XamlScreenToArtboardY(pt.Y);

        if (this._xamlArtboardResizeActive) {
            if (this._xamlArtboardResizeEdge == 1 || this._xamlArtboardResizeEdge == 3) {
                this._xamlDesignW = Math.Clampf(this.SnapXamlCoord(this._xamlArtboardResizeOrigW + (lx - this._xamlArtboardResizeStartX)), 160.0f, 3840.0f);
            }
            if (this._xamlArtboardResizeEdge == 2 || this._xamlArtboardResizeEdge == 3) {
                this._xamlDesignH = Math.Clampf(this.SnapXamlCoord(this._xamlArtboardResizeOrigH + (ly - this._xamlArtboardResizeStartY)), 120.0f, 2160.0f);
            }
            this.ApplyXamlStageConstraints();
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }

        if (this._xamlXfDragActive) {
            float dxXf = lx - this._xamlDragStartLX;
            float dyXf = ly - this._xamlDragStartLY;
            if (this._xamlXfDragHandle < 0) {
                this._xamlXfTx = (float)EditorMath.RoundToInt(this._xamlXfOrigTx + dxXf);
                this._xamlXfTy = (float)EditorMath.RoundToInt(this._xamlXfOrigTy + dyXf);
                this._xamlAdornerX = this._xamlDragOrigX + dxXf;
                this._xamlAdornerY = this._xamlDragOrigY + dyXf;
            } else {
                float baseW = Math.Maxf(8.0f, this._xamlDragOrigW);
                float baseH = Math.Maxf(8.0f, this._xamlDragOrigH);
                float mulX = Math.Clampf((baseW + dxXf) / baseW, 0.1f, 8.0f);
                float mulY = Math.Clampf((baseH + dyXf) / baseH, 0.1f, 8.0f);
                if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift())) {
                    mulY = mulX;
                }
                this._xamlXfSx = Math.Clampf(this._xamlXfOrigSx * mulX, 0.05f, 10.0f);
                this._xamlXfSy = Math.Clampf(this._xamlXfOrigSy * mulY, 0.05f, 10.0f);
            }
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }

        // Grid Rail Splitter Dragging
        if (this._xamlGridSplitDragging) {
            float gx = 0.0f;
            float gy = 0.0f;
            for (int bi = 0; bi < this._xamlElIds.Length; bi += 1) {
                if (this._xamlElIds[bi] == this._xamlActiveGridId) {
                    gx = this._xamlElXs[bi];
                    gy = this._xamlElYs[bi];
                    break;
                }
            }
            float curRel = this._xamlGridSplitIsCol ? (lx - gx) : (ly - gy);
            float nextLen = Math.Maxf(12.0f, this._xamlGridSplitOrigLen + (curRel - this._xamlGridSplitStartPos));
            this._xamlGridSplitPreviewLen = nextLen;
            int arrI = this._xamlGridSplitArrIdx;
            if (arrI >= 0 && arrI < this._xamlTrackLengths.Length) {
                float delta = nextLen - this._xamlTrackLengths[arrI];
                this._xamlTrackLengths[arrI] = nextLen;
                for (int sj = arrI + 1; sj < this._xamlTrackStarts.Length; sj += 1) {
                    if (this._xamlTrackIsCol[sj] == this._xamlGridSplitIsCol) {
                        this._xamlTrackStarts[sj] = this._xamlTrackStarts[sj] + delta;
                    }
                }
            }
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }

        // Center Pivot Crosshair Dragging
        if (this._xamlPivotDragActive) {
            if (this._xamlAdornerLocked) {
                this._xamlPivotDragActive = false;
                this.XamlAdornerCanvas.ReleaseMouseCapture();
                return;
            }
            float aw = Math.Maxf(1.0f, this._xamlAdornerW > 2.0f ? this._xamlAdornerW : 64.0f);
            float ah = Math.Maxf(1.0f, this._xamlAdornerH > 2.0f ? this._xamlAdornerH : 28.0f);
            float nx = Math.Clampf((lx - this._xamlAdornerX) / aw, 0.0f, 1.0f);
            float ny = Math.Clampf((ly - this._xamlAdornerY) / ah, 0.0f, 1.0f);
            if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift())) {
                nx = (float)EditorMath.RoundToInt(nx * 2.0f) * 0.5f;
                ny = (float)EditorMath.RoundToInt(ny * 2.0f) * 0.5f;
            }
            this._xamlAdornerPivotX = nx;
            this._xamlAdornerPivotY = ny;
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }

        // Outer-Corner 2D Rotation Dragging
        if (this._xamlRotateDragActive) {
            if (this._xamlAdornerLocked) {
                this._xamlRotateDragActive = false;
                this.XamlAdornerCanvas.ReleaseMouseCapture();
                return;
            }
            float awR = this._xamlAdornerW > 2.0f ? this._xamlAdornerW : 64.0f;
            float ahR = this._xamlAdornerH > 2.0f ? this._xamlAdornerH : 28.0f;
            float pivX = this._xamlAdornerX + awR * this._xamlAdornerPivotX;
            float pivY = this._xamlAdornerY + ahR * this._xamlAdornerPivotY;
            float curAng = this.ComputeXamlAngleDeg(lx - pivX, ly - pivY);
            float deltaAng = curAng - this._xamlRotateStartAngleDeg;
            if (deltaAng > 180.0f) { deltaAng = deltaAng - 360.0f; }
            if (deltaAng < -180.0f) { deltaAng = deltaAng + 360.0f; }
            float nextDeg = this._xamlRotateOrigDeg + deltaAng;
            if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift())) {
                nextDeg = (float)EditorMath.RoundToInt(nextDeg / 15.0f) * 15.0f;
            } else {
                nextDeg = (float)EditorMath.RoundToInt(nextDeg * 2.0f) * 0.5f;
            }
            this._xamlAdornerAngleDeg = nextDeg;
            this.PreviewLiveRotateOnArtboard(nextDeg, this._xamlAdornerPivotX, this._xamlAdornerPivotY);
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }

        if (this._xamlRubberbandActive) {
            this._xamlDragCurDx = this.SnapXamlCoord(lx) - this._xamlDragStartLX;
            this._xamlDragCurDy = this.SnapXamlCoord(ly) - this._xamlDragStartLY;
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }

        if (this._xamlMarqueeSelectActive) {
            if (!this._xamlMarqueeMoved &&
                (Math.Absf(pt.X - this._xamlDragStartScreenX) >= 3.0f ||
                 Math.Absf(pt.Y - this._xamlDragStartScreenY) >= 3.0f)) {
                this._xamlMarqueeMoved = true;
            }
            if (this._xamlMarqueeMoved) {
                this._xamlMarqueeCurLX = lx;
                this._xamlMarqueeCurLY = ly;
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            return;
        }

        if (this._xamlFlowDragActive) {
            if (!this._xamlDragMoved &&
                (Math.Absf(pt.X - this._xamlDragStartScreenX) >= 3.0f ||
                 Math.Absf(pt.Y - this._xamlDragStartScreenY) >= 3.0f)) {
                this._xamlDragMoved = true;
            }
            if (this._xamlDragMoved) {
                this._xamlDragCurDx = lx - this._xamlDragStartLX;
                this._xamlDragCurDy = ly - this._xamlDragStartLY;
                this.UpdateXamlFlowSlotFeedback(lx, ly);
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            return;
        }

        if (this._xamlLayoutLockedCueActive) {
            if (!this._xamlDragMoved &&
                (Math.Absf(pt.X - this._xamlDragStartScreenX) >= 3.0f ||
                 Math.Absf(pt.Y - this._xamlDragStartScreenY) >= 3.0f)) {
                this._xamlDragMoved = true;
                string pLabel = (this._xamlAdornerParentTag != null && this._xamlAdornerParentTag.Length > 0)
                    ? this._xamlAdornerParentTag
                    : "Root";
                this._xamlLayoutLockedCueText = "Layout-constrained (" + pLabel + ") · Use Canvas for free X/Y";
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            return;
        }

        if (!this._xamlDragActive || this._xamlAdornerLocked) {
            if (this._xamlDragActive && this._xamlAdornerLocked) {
                this._xamlDragActive = false;
                this.XamlAdornerCanvas.ReleaseMouseCapture();
            }
            int nextRotZone = 0;
            CursorKind nextCur = CursorKind.Arrow;
            if (this._xamlActiveTool == "pan" || this._xamlSpaceHeld) {
                nextCur = CursorKind.Hand;
            } else if (this.IsCreationToolActive() || this._xamlActiveTool == "zoom" ||
                       this._xamlActiveTool == "pen_draw" || this._xamlActiveTool == "gradient") {
                nextCur = CursorKind.Crosshair;
            } else if (this._xamlAdornerVisible && !this._xamlAdornerLocked &&
                       (this._xamlActiveTool == "select" || this._xamlActiveTool == "transform")) {
                int hovHandle = this.HitTestXamlAdornerHandleLocal(lx, ly);
                if (hovHandle >= 0) {
                    if (hovHandle == 0 || hovHandle == 7) { nextCur = CursorKind.SizeNWSE; }
                    else if (hovHandle == 2 || hovHandle == 5) { nextCur = CursorKind.SizeNESW; }
                    else if (hovHandle == 1 || hovHandle == 6) { nextCur = CursorKind.SizeNS; }
                    else { nextCur = CursorKind.SizeWE; }
                } else {
                    nextRotZone = this.GetXamlRotateZoneKindLocal(lx, ly);
                    if (nextRotZone > 0 || this.HitTestXamlPivotHandleLocal(lx, ly)) {
                        nextCur = CursorKind.Hand;
                    }
                }
            }
            if (this.XamlAdornerCanvas.Cursor != nextCur) {
                this.XamlAdornerCanvas.Cursor = nextCur;
            }
            bool rotZoneChanged = (nextRotZone != this._xamlHoverRotateZone);
            this._xamlHoverRotateZone = nextRotZone;

            int nextHoverId = -1;
            string nextHoverTag = "";
            int hoverIdx = this.FindDeepestArtboardElemIndexAt(lx, ly);
            if (hoverIdx >= 0 && this._xamlElIds[hoverIdx] != this._xamlAdornerElemId) {
                nextHoverId = this._xamlElIds[hoverIdx];
                nextHoverTag = this._xamlElTags[hoverIdx];
            }
            bool hoverChanged = (nextHoverId != this._xamlHoveredElemId);
            this._xamlHoveredElemId = nextHoverId;
            this._xamlHoveredElemTag = nextHoverTag;
            bool inRailZone = this._xamlShowGridRailsOn && (lx <= 32.0f || ly <= 32.0f);
            bool rulerTickMoved = this._xamlRulersOn && (Math.Absf(pt.X - prevMouseX) >= 8.0f || Math.Absf(pt.Y - prevMouseY) >= 8.0f);
            if (hoverChanged || rotZoneChanged || inRailZone || rulerTickMoved) {
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            return;
        }

        if (!this._xamlDragMoved) {
            if (Math.Absf(pt.X - this._xamlDragStartScreenX) < 3.0f &&
                Math.Absf(pt.Y - this._xamlDragStartScreenY) < 3.0f) {
                return;
            }
            this._xamlDragMoved = true;
        }

        // Defense-in-depth: never detach a layout-constrained element's selection box on body move
        if (this._xamlDragHandle < 0 && !this._xamlAdornerCanFreeMove) {
            this._xamlAdornerX = this._xamlDragOrigX;
            this._xamlAdornerY = this._xamlDragOrigY;
            this._xamlDragCurDx = 0.0f;
            this._xamlDragCurDy = 0.0f;
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }

        float rawDx = lx - this._xamlDragStartLX;
        float rawDy = ly - this._xamlDragStartLY;
        this._xamlDragCurDx = rawDx;
        this._xamlDragCurDy = rawDy;

        float stageW = this.GetEffectiveXamlStageWidth();
        float stageH = this.GetEffectiveXamlStageHeight();
        this._xamlFlowSlotVisible = false;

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
            else if (aL) {
                nw = Math.Maxf(8.0f, this.SnapXamlCoord(this._xamlDragOrigW - rawDx));
                if (this._xamlAdornerCanFreeMove) { cx = this._xamlDragOrigX + (this._xamlDragOrigW - nw); }
            }
            if (aB) { nh = Math.Maxf(8.0f, this.SnapXamlCoord(this._xamlDragOrigH + rawDy)); }
            else if (aT) {
                nh = Math.Maxf(8.0f, this.SnapXamlCoord(this._xamlDragOrigH - rawDy));
                if (this._xamlAdornerCanFreeMove) { cy = this._xamlDragOrigY + (this._xamlDragOrigH - nh); }
            }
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
            if (hIdx < 0 && Math.Absf(midX - stageW * 0.5f) < bestDx) {
                bestDx = Math.Absf(midX - stageW * 0.5f);
                snapShiftX = (stageW * 0.5f) - midX;
                this._xamlLiveHasGuideX = true;
                this._xamlLiveGuideX = stageW * 0.5f;
            }
            if (hIdx < 0 && Math.Absf(midY - stageH * 0.5f) < bestDy) {
                bestDy = Math.Absf(midY - stageH * 0.5f);
                snapShiftY = (stageH * 0.5f) - midY;
                this._xamlLiveHasGuideY = true;
                this._xamlLiveGuideY = stageH * 0.5f;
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
            // Grid/guides may adjust a moving axis, but a vertical/horizontal
            // gesture must not acquire a second axis from snap or clamping.
            cx = rawDx == 0.0f ? this._xamlDragOrigX : Math.Clampf(cx, 0.0f, Math.Maxf(0.0f, stageW - nw));
            cy = rawDy == 0.0f ? this._xamlDragOrigY : Math.Clampf(cy, 0.0f, Math.Maxf(0.0f, stageH - nh));
            if (rawDx == 0.0f) { this._xamlLiveHasGuideX = false; }
            if (rawDy == 0.0f) { this._xamlLiveHasGuideY = false; }
            this._xamlDragCurDx = cx - this._xamlDragOrigX;
            this._xamlDragCurDy = cy - this._xamlDragOrigY;
        } else {
            if (cx < 0.0f) { nw = Math.Maxf(8.0f, nw + cx); cx = 0.0f; }
            if (cy < 0.0f) { nh = Math.Maxf(8.0f, nh + cy); cy = 0.0f; }
            nw = Math.Clampf(nw, 8.0f, Math.Maxf(8.0f, stageW - cx));
            nh = Math.Clampf(nh, 8.0f, Math.Maxf(8.0f, stageH - cy));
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
        if (e != null && this.XamlAdornerCanvas != null && this._move3DDragAxis >= 0) {
            Point at3D = e.GetPosition(this.XamlAdornerCanvas);
            this.FinishXaml3DMove(at3D.X, at3D.Y, KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()));
            e.Handled = true;
            return;
        }
        if (e != null && this.XamlAdornerCanvas != null && !this._xamlPanDragActive) {
            Point at = e.GetPosition(this.XamlAdornerCanvas);
            if (this.EndXamlDrawingPointer(this.XamlScreenToArtboardX(at.X), this.XamlScreenToArtboardY(at.Y),
                this._xamlArtboardZoom > 0.05f ? this._xamlArtboardZoom : 1.0f)) { e.Handled = true; return; }
        }
        if (e != null && this.XamlAdornerCanvas != null && this._xamlPathDragIndex >= 0) {
            Point pt = e.GetPosition(this.XamlAdornerCanvas);
            if (this.FinishXamlPathVertexDrag(pt.X, pt.Y)) { e.Handled = true; return; }
        }
        if (this._xamlZoomPickActive) {
            this._xamlZoomPickActive = false;
            if (this.XamlAdornerCanvas == null) { return; }
            this.XamlAdornerCanvas.ReleaseMouseCapture();
            if (e == null || this._xamlActiveTool != "zoom") { return; }
            Point end = e.GetPosition(this.XamlAdornerCanvas);
            float dx = Math.Absf(end.X - this._xamlZoomPickStartX);
            float dy = Math.Absf(end.Y - this._xamlZoomPickStartY);
            if (!this._xamlZoomPickOut && dx >= 6.0f && dy >= 6.0f) {
                float x0 = this.XamlScreenToArtboardX(Math.Minf(this._xamlZoomPickStartX, end.X));
                float y0 = this.XamlScreenToArtboardY(Math.Minf(this._xamlZoomPickStartY, end.Y));
                this.FitXamlRegionToView(x0, y0, dx / this._xamlArtboardZoom, dy / this._xamlArtboardZoom);
            } else {
                float x = this.XamlScreenToArtboardX(end.X);
                float y = this.XamlScreenToArtboardY(end.Y);
                float factor = this._xamlZoomPickOut ? 0.8f : 1.25f;
                float zoom = Math.Clampf(this._xamlArtboardZoom * factor, 0.15f, 4.0f);
                this._xamlPanX = end.X - x * zoom;
                this._xamlPanY = end.Y - y * zoom;
                this.SetXamlArtboardZoom(zoom);
            }
            e.Handled = true;
            return;
        }
        if (this._xamlPanDragActive) {
            this._xamlPanDragActive = false;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.ReleaseMouseCapture(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._xamlArtboardResizeActive) {
            this._xamlArtboardResizeActive = false;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.ReleaseMouseCapture(); }
            string encArtSz = this.EncodePayloadPair("extra.designW", this.FloatToStr(this._xamlDesignW)) +
                              this.EncodePayloadPair("extra.designH", this.FloatToStr(this._xamlDesignH)) +
                              this.EncodePayloadPair("extra.editPhase", "2");
            this.DispatchCommand("xaml_set_artboard_design_size", encArtSz);
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._xamlXfDragActive) {
            this._xamlXfDragActive = false;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.ReleaseMouseCapture(); }
            if (this._xamlAdornerElemId >= 0) {
                string encXf = this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                               this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                               this.EncodePayloadPair("extra.tx", this.FloatToStr(this._xamlXfTx)) +
                               this.EncodePayloadPair("extra.ty", this.FloatToStr(this._xamlXfTy)) +
                               this.EncodePayloadPair("extra.sx", this.FloatToStr(this._xamlXfSx)) +
                               this.EncodePayloadPair("extra.sy", this.FloatToStr(this._xamlXfSy)) +
                               this.EncodePayloadPair("extra.angleDeg", this.FloatToStr(this._xamlAdornerAngleDeg)) +
                               this.EncodePayloadPair("extra.pivotX", this.FloatToStr(this._xamlAdornerPivotX)) +
                               this.EncodePayloadPair("extra.pivotY", this.FloatToStr(this._xamlAdornerPivotY)) +
                               this.EncodePayloadPair("extra.editPhase", "2") +
                               this.BuildVsmRecordingExtraPayload();
                this.DispatchCommand("xaml_set_transform_2d", encXf);
            }
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._xamlGridSplitDragging) {
            this._xamlGridSplitDragging = false;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.ReleaseMouseCapture(); }
            float stageW0 = this.GetEffectiveXamlStageWidth();
            float stageH0 = this.GetEffectiveXamlStageHeight();
            float layoutLen = this._xamlGridSplitPreviewLen / (this._xamlGridSplitIsCol ? this._xamlRailScaleX : this._xamlRailScaleY);
            string encSplit = this.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(this._xamlActiveGridId)) +
                              this.EncodePayloadPair("extra.isColumn", this._xamlGridSplitIsCol ? "1" : "0") +
                              this.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(this._xamlGridSplitTrackIdx)) +
                              this.EncodePayloadPair("extra.newLengthPx", this.FloatToStr(layoutLen)) +
                              this.EncodePayloadPair("floatVal", this.FloatToStr(layoutLen)) +
                              this.EncodePayloadPair("extra.canvasW", this.FloatToStr(stageW0)) +
                              this.EncodePayloadPair("extra.canvasH", this.FloatToStr(stageH0));
            this.DispatchCommand("xaml_resize_grid_track", encSplit);
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._xamlPivotDragActive || this._xamlRotateDragActive) {
            this._xamlPivotDragActive = false;
            this._xamlRotateDragActive = false;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.ReleaseMouseCapture(); }
            if (this._xamlAdornerElemId >= 0) {
                string encRot = this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                                this.EncodePayloadPair("floatVal", this.FloatToStr(this._xamlAdornerAngleDeg)) +
                                this.EncodePayloadPair("extra.angleDeg", this.FloatToStr(this._xamlAdornerAngleDeg)) +
                                this.EncodePayloadPair("extra.pivotX", this.FloatToStr(this._xamlAdornerPivotX)) +
                                this.EncodePayloadPair("extra.pivotY", this.FloatToStr(this._xamlAdornerPivotY)) +
                                this.BuildVsmRecordingExtraPayload();
                this.DispatchCommand("xaml_set_rotate_transform", encRot);
            }
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        float stageW = this.GetEffectiveXamlStageWidth();
        float stageH = this.GetEffectiveXamlStageHeight();

        if (this._xamlRubberbandActive) {
            bool dismissGuard = this._xamlRubberbandDismissGuard;
            this._xamlRubberbandDismissGuard = false;
            this._xamlRubberbandActive = false;
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.ReleaseMouseCapture();
            }
            float rx = Math.Minf(this._xamlDragStartLX, this._xamlDragStartLX + this._xamlDragCurDx);
            float ry = Math.Minf(this._xamlDragStartLY, this._xamlDragStartLY + this._xamlDragCurDy);
            float rw = Math.Absf(this._xamlDragCurDx);
            float rh = Math.Absf(this._xamlDragCurDy);
            if (dismissGuard && rw < 4.0f && rh < 4.0f) {
                if (!this._xamlFlyoutSubToolChosen) {
                    string prev = (this._xamlToolBeforeFlyout != null && this._xamlToolBeforeFlyout.Length > 0 && this._xamlToolBeforeFlyout != this._xamlActiveTool)
                        ? this._xamlToolBeforeFlyout
                        : "select";
                    this.SelectXamlModalTool(prev);
                }
                if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
                if (e != null) { e.Handled = true; }
                return;
            }
            string encIns = this.EncodePayloadPair("textPayload", this._xamlDrawControlKind) +
                            this.EncodePayloadPair("xamlClickX", this.FloatToStr(rx)) +
                            this.EncodePayloadPair("xamlClickY", this.FloatToStr(ry)) +
                            this.EncodePayloadPair("xamlResizeDx", this.FloatToStr(rw)) +
                            this.EncodePayloadPair("xamlResizeDy", this.FloatToStr(rh)) +
                            this.EncodePayloadPair("extra.lineRising", this._xamlDragCurDx * this._xamlDragCurDy < 0.0f ? "1" : "0") +
                            this.EncodePayloadPair("extra.canvasW", this.FloatToStr(stageW)) +
                            this.EncodePayloadPair("extra.canvasH", this.FloatToStr(stageH));
            this.DispatchCommand("xaml_draw_insert", encIns);
            bool keepDrawing = (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt()));
            if (!keepDrawing) {
                this.SelectXamlModalTool("select");
            }
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._xamlMarqueeSelectActive) {
            bool didMarquee = this._xamlMarqueeMoved;
            bool addMarquee = this._xamlMarqueeAdditive;
            this._xamlMarqueeSelectActive = false;
            this._xamlMarqueeMoved = false;
            this._xamlMarqueeAdditive = false;
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.ReleaseMouseCapture();
            }
            if (didMarquee) {
                string encMarq = this.EncodePayloadPair("xamlClickX", this.FloatToStr(this._xamlMarqueeStartLX)) +
                                 this.EncodePayloadPair("xamlClickY", this.FloatToStr(this._xamlMarqueeStartLY)) +
                                 this.EncodePayloadPair("extra.x1", this.FloatToStr(this._xamlMarqueeCurLX)) +
                                 this.EncodePayloadPair("extra.y1", this.FloatToStr(this._xamlMarqueeCurLY)) +
                                 this.EncodePayloadPair("extra.additive", addMarquee ? "1" : "0");
                this.DispatchCommand("xaml_marquee_select", encMarq);
            } else {
                bool ctrlClickM = (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
                string encClickM = this.EncodePayloadPair("xamlClickX", this.FloatToStr(this._xamlMarqueeStartLX)) +
                                   this.EncodePayloadPair("xamlClickY", this.FloatToStr(this._xamlMarqueeStartLY)) +
                                   this.EncodePayloadPair("extra.ctrlToggle", ctrlClickM ? "1" : "0") +
                                   this.EncodePayloadPair("extra.directLeaf", this._xamlActiveTool == "direct" ? "1" : "0");
                this.DispatchCommand("xaml_canvas_click", encClickM);
            }
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._xamlFlowDragActive) {
            bool didFlowDrag = this._xamlDragMoved && this._xamlFlowSlotVisible;
            float dropFlowX = this._xamlDragStartLX + this._xamlDragCurDx;
            float dropFlowY = this._xamlDragStartLY + this._xamlDragCurDy;
            this._xamlFlowDragActive = false;
            this._xamlFlowSlotVisible = false;
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.ReleaseMouseCapture();
            }
            if (didFlowDrag && this._xamlAdornerElemId >= 0) {
                string encFlow = this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                                 this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
                                 this.EncodePayloadPair("xamlClickX", this.FloatToStr(dropFlowX)) +
                                 this.EncodePayloadPair("xamlClickY", this.FloatToStr(dropFlowY));
                this.DispatchCommand("xaml_reorder_flow_slot", encFlow);
            } else if (!this._xamlDragMoved && !this._xamlClickSentOnDown) {
                bool ctrlUpF = (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
                string encClickF = this.EncodePayloadPair("xamlClickX", this.FloatToStr(this._xamlDragStartLX)) +
                                   this.EncodePayloadPair("xamlClickY", this.FloatToStr(this._xamlDragStartLY)) +
                                   this.EncodePayloadPair("extra.ctrlToggle", ctrlUpF ? "1" : "0") +
                                   this.EncodePayloadPair("extra.directLeaf", this._xamlActiveTool == "direct" ? "1" : "0");
                this.DispatchCommand("xaml_canvas_click", encClickF);
            }
            this._xamlDragMoved = false;
            this._xamlClickSentOnDown = false;
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._xamlLayoutLockedCueActive) {
            this._xamlLayoutLockedCueActive = false;
            this._xamlLayoutLockedCueText = "";
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.ReleaseMouseCapture();
            }
            if (!this._xamlDragMoved && !this._xamlClickSentOnDown) {
                bool ctrlUp0 = (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
                string encClick0 = this.EncodePayloadPair("xamlClickX", this.FloatToStr(this._xamlDragStartLX)) +
                                   this.EncodePayloadPair("xamlClickY", this.FloatToStr(this._xamlDragStartLY)) +
                                   this.EncodePayloadPair("extra.ctrlToggle", ctrlUp0 ? "1" : "0") +
                                   this.EncodePayloadPair("extra.directLeaf", this._xamlActiveTool == "direct" ? "1" : "0");
                this.DispatchCommand("xaml_canvas_click", encClick0);
            }
            this._xamlDragMoved = false;
            this._xamlClickSentOnDown = false;
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (!this._xamlDragActive) { return; }
        this._xamlDragActive = false;
        this._xamlLiveHasGuideX = false;
        this._xamlLiveHasGuideY = false;
        this._xamlFlowSlotVisible = false;
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.ReleaseMouseCapture();
        }
        int cloneSource = this._xamlCanvasCloneSource;
        this._xamlCanvasCloneSource = -1;
        bool altMoveCell = this._xamlGridAltDrag;
        this._xamlGridAltDrag = false;
        if (cloneSource >= 0) {
            this._xamlAdornerX = this._xamlDragOrigX;
            this._xamlAdornerY = this._xamlDragOrigY;
            if (this._xamlDragMoved && cloneSource == this._xamlAdornerElemId &&
                (Math.Absf(this._xamlDragCurDx) >= 1.0f || Math.Absf(this._xamlDragCurDy) >= 1.0f)) {
                string encClone = this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(cloneSource)) +
                    this.EncodePayloadPair("extra.canvasDrag", "1") +
                    this.EncodePayloadPair("xamlResizeDx", this.FloatToStr(this._xamlDragCurDx)) +
                    this.EncodePayloadPair("xamlResizeDy", this.FloatToStr(this._xamlDragCurDy));
                this.DispatchCommand("xaml_duplicate_selected", encClone);
            }
            this._xamlDragMoved = false;
            this._xamlClickSentOnDown = false;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }
        if (this._xamlDragMoved && (Math.Absf(this._xamlDragCurDx) >= 1.0f || Math.Absf(this._xamlDragCurDy) >= 1.0f)) {
            float dropX = this._xamlDragOrigX + this._xamlDragCurDx;
            float dropY = this._xamlDragOrigY + this._xamlDragCurDy;
            string enc = this.EncodePayloadPair("xamlResizeDx", this.FloatToStr(this._xamlDragCurDx)) +
                         this.EncodePayloadPair("xamlResizeDy", this.FloatToStr(this._xamlDragCurDy)) +
                         this.EncodePayloadPair("xamlClickX", this.FloatToStr(dropX)) +
                         this.EncodePayloadPair("xamlClickY", this.FloatToStr(dropY)) +
                         this.EncodePayloadPair("xamlHandleIndex", EditorMath.IntToStr(this._xamlDragHandle)) +
                         this.EncodePayloadPair("extra.snapToGuides", this._xamlSnapGuidesOn ? "1" : "0") +
                         this.EncodePayloadPair("extra.altMoveCell", altMoveCell ? "1" : "0") +
                         this.EncodePayloadPair("extra.gridStep", this._xamlSnapGridOn ? "8" : "1") +
                         this.EncodePayloadPair("extra.canvasW", this.FloatToStr(stageW)) +
                         this.EncodePayloadPair("extra.canvasH", this.FloatToStr(stageH)) +
                         this.EncodePayloadPair("extra.editPhase", "2") +
                         this.BuildVsmRecordingExtraPayload();
            this.DispatchCommand("xaml_resize_selected", enc);
        } else {
            this._xamlAdornerX = this._xamlDragOrigX;
            this._xamlAdornerY = this._xamlDragOrigY;
            this._xamlAdornerW = this._xamlDragOrigW;
            this._xamlAdornerH = this._xamlDragOrigH;
            if (!this._xamlDragMoved && this._xamlDragHandle < 0 && !this._xamlClickSentOnDown) {
                bool ctrlUp = (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
                string encClick = this.EncodePayloadPair("xamlClickX", this.FloatToStr(this._xamlDragStartLX)) +
                                  this.EncodePayloadPair("xamlClickY", this.FloatToStr(this._xamlDragStartLY)) +
                                  this.EncodePayloadPair("extra.ctrlToggle", ctrlUp ? "1" : "0") +
                                  this.EncodePayloadPair("extra.directLeaf", this._xamlActiveTool == "direct" ? "1" : "0");
                this.DispatchCommand("xaml_canvas_click", encClick);
            }
        }
        this._xamlDragMoved = false;
        this._xamlClickSentOnDown = false;
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
        if (e != null) { e.Handled = true; }
    }

    public bool IsXamlElementLockedLocal(int elemId) {
        if (elemId < 0 || this._xamlLockedElemIds == null) { return false; }
        for (int i = 0; i < this._xamlLockedElemIds.Length; i += 1) {
            if (this._xamlLockedElemIds[i] == elemId) { return true; }
        }
        return false;
    }

    public void HostSetXamlLockedElements(string lockedIdsCsv) {
        this._xamlLockedElemIds = new int[0];
        if (lockedIdsCsv != null && lockedIdsCsv.Length > 0) {
            string[] parts = lockedIdsCsv.Split(",");
            for (int i = 0; i < parts.Length; i += 1) {
                int lid = ParseUtil.ParseInt(parts[i], -1);
                if (lid >= 0) {
                    this._xamlLockedElemIds.Push(lid);
                }
            }
        }
        this._xamlAdornerLocked = this.IsXamlElementLockedLocal(this._xamlAdornerElemId);
    }

    public void HostSetXamlSelectionLocked(bool isLocked) {
        this._xamlAdornerLocked = isLocked;
        if (isLocked) {
            if (this._xamlDragActive || this._xamlRotateDragActive || this._xamlPivotDragActive) {
                this._xamlDragActive = false;
                this._xamlRotateDragActive = false;
                this._xamlPivotDragActive = false;
                if (this.XamlAdornerCanvas != null) {
                    this.XamlAdornerCanvas.ReleaseMouseCapture();
                }
            }
            if (this._xamlInlineEditActive) {
                this.CancelXamlInlineTextEdit();
            }
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void HostSetXamlSelectionTransform(float angleDeg, float pivotNormX, float pivotNormY) {
        this._xamlAdornerAngleDeg = angleDeg;
        this._xamlAdornerPivotX = Math.Clampf(pivotNormX, 0.0f, 1.0f);
        this._xamlAdornerPivotY = Math.Clampf(pivotNormY, 0.0f, 1.0f);
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void HostSetXamlSelectionTransformEx(
        float tx, float ty, float sx, float sy, float kx, float ky,
        float angleDeg, float pivotNormX, float pivotNormY) {
        this._xamlXfTx = tx;
        this._xamlXfTy = ty;
        this._xamlXfSx = sx;
        this._xamlXfSy = sy;
        this._xamlXfKx = kx;
        this._xamlXfKy = ky;
        this.HostSetXamlSelectionTransform(angleDeg, pivotNormX, pivotNormY);
    }

    public void HostSetXamlSelectionMovePolicy(bool canFreeMove, string parentTag) {
        this._xamlAdornerCanFreeMove = canFreeMove;
        this._xamlAdornerParentTag = parentTag == null ? "" : parentTag;
        if (!canFreeMove && this._xamlDragActive && this._xamlDragHandle < 0) {
            this._xamlDragActive = false;
            this._xamlAdornerX = this._xamlDragOrigX;
            this._xamlAdornerY = this._xamlDragOrigY;
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.ReleaseMouseCapture();
            }
        }
    }

    public bool _xamlSelectionScrollClipped = false;
    public void HostSetXamlSelectionScrollClip(bool clipped) {
        this._xamlSelectionScrollClipped = clipped;
        if (clipped) { this._xamlHoverRotateZone = 0; }
    }

    public void HostSetXamlSelectionAdorner(int elemId, string tagName, int line1Based, float x, float y, float w, float h, bool visible) {
        this.HostSetXamlSelectionAdornerEx(elemId, tagName, line1Based, line1Based, x, y, w, h, visible);
    }

    public void HostSetXamlSelectionAdornerEx(int elemId, string tagName, int startLine1, int endLine1, float x, float y, float w, float h, bool visible) {
        bool effectiveVisible = visible && w > 0.5f && h > 0.5f;
        if (elemId != this._xamlAdornerElemId) {
            this._xamlAdornerAngleDeg = 0.0f;
            this._xamlAdornerPivotX = 0.5f;
            this._xamlAdornerPivotY = 0.5f;
            string stagedOrigin = this.FindStagedXamlPropVal("RenderTransformOrigin", "");
            if (stagedOrigin != null && stagedOrigin.Contains(",")) {
                string[] oParts = stagedOrigin.Split(",");
                if (oParts.Length >= 2) {
                    this._xamlAdornerPivotX = Math.Clampf(ParseUtil.ParseFloat(oParts[0], 0.5f), 0.0f, 1.0f);
                    this._xamlAdornerPivotY = Math.Clampf(ParseUtil.ParseFloat(oParts[1], 0.5f), 0.0f, 1.0f);
                }
            }
        }
        bool keepLiveDragRect = this._xamlDragActive && effectiveVisible && elemId == this._xamlAdornerElemId;
        this._xamlAdornerElemId = elemId;
        this._xamlAdornerTag = tagName == null ? "" : tagName;
        if (!keepLiveDragRect) {
            this._xamlAdornerX = effectiveVisible ? x : 0.0f;
            this._xamlAdornerY = effectiveVisible ? y : 0.0f;
            this._xamlAdornerW = effectiveVisible ? w : 0.0f;
            this._xamlAdornerH = effectiveVisible ? h : 0.0f;
        }
        this._xamlAdornerVisible = effectiveVisible;
        if (!effectiveVisible) {
            if (this._xamlDragActive || this._xamlRotateDragActive || this._xamlPivotDragActive || this._xamlLayoutLockedCueActive) {
                this._xamlDragActive = false;
                this._xamlRotateDragActive = false;
                this._xamlPivotDragActive = false;
                this._xamlLayoutLockedCueActive = false;
                this._xamlLayoutLockedCueText = "";
                if (this.XamlAdornerCanvas != null) {
                    this.XamlAdornerCanvas.ReleaseMouseCapture();
                }
            }
            if (this._xamlInlineEditActive) {
                this.CancelXamlInlineTextEdit();
            }
        }
        if (this.XamlCodeWorkbench != null) {
            if (startLine1 >= 1) {
                this._suppressXamlCaretEvents = true;
                if (!this.XamlCodeWorkbench.IsFocused) {
                    this.XamlCodeWorkbench.SetCaretPosition(startLine1 - 1, 0);
                }
                this.XamlCodeWorkbench.ActiveExecutionLine = startLine1;
                this._suppressXamlCaretEvents = false;
            } else {
                this.XamlCodeWorkbench.ActiveExecutionLine = -1;
            }
            this.UpdateXamlCodeFooterCaret();
        }
        this.SyncXamlContextSubBar();
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
        if (this._xamlSbDopeCanvas != null) {
            this._xamlSbDopeCanvas.InvalidateDraw();
        }
    }

    public void SyncXamlArtboardRecordingFrame(bool recording, string stateLabel, string timeLabel) {
        this._xamlArtboardRecActive = recording;
        this._xamlArtboardRecStateLabel = stateLabel == null ? "" : stateLabel;
        this._xamlArtboardRecTimeLabel = timeLabel == null ? "" : timeLabel;
        if (this._xamlFloatingRecBanner != null) {
            this._xamlFloatingRecBanner.Visibility = recording ? Visibility.Visible : Visibility.Collapsed;
            if (this._xamlFloatingRecText != null) {
                string sLbl = this._xamlArtboardRecStateLabel.Length > 0 ? this._xamlArtboardRecStateLabel : (this._xamlSbName != null && this._xamlSbName.Length > 0 ? this._xamlSbName : "State");
                string tLbl = this._xamlArtboardRecTimeLabel.Length > 0 ? (" · " + this._xamlArtboardRecTimeLabel) : "";
                this._xamlFloatingRecText.Text = this.LocText("XamlRecPrefix", "Recording") + ": " + sLbl + tLbl;
            }
        }
        if (recording && this._xamlFloatingContextBar != null) {
            this._xamlFloatingContextBar.Visibility = Visibility.Collapsed;
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void RenderXamlSelectionAdorner(DrawingContext dc) {
        if (dc == null) { return; }
        this.SyncXamlSelectionActionsPosition();
        if (this._xamlPendingRealFit && this.GetXamlFitViewportExtent(true) > 40.0f && this.GetXamlFitViewportExtent(false) > 32.0f) {
            this._xamlPendingRealFit = false;
            this.FitXamlArtboardToView();
        }
        float cw = this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualWidth > 20.0f ? this.XamlAdornerCanvas.ActualWidth : 420.0f;
        float ch = this.XamlAdornerCanvas != null && this.XamlAdornerCanvas.ActualHeight > 20.0f ? this.XamlAdornerCanvas.ActualHeight : 360.0f;
        float stageW = this.GetEffectiveXamlStageWidth();
        float stageH = this.GetEffectiveXamlStageHeight();

        float zm = this._xamlArtboardZoom > 0.05f ? this._xamlArtboardZoom : 1.0f;
        bool hasXform = (Math.Absf(zm - 1.0f) >= 0.005f || Math.Absf(this._xamlPanX) >= 0.2f || Math.Absf(this._xamlPanY) >= 0.2f);
        if (hasXform) {
            dc.PushTransform(this._xamlPanX, this._xamlPanY, zm, zm, 0.0f);
        }

        // 0. Pasteboard Subtle Grid Backdrop & Crisp Artboard Stage Frame + Drop-Shadow
        if (this._xamlCheckerGridOn && !this._xaml3DBackdropOn) {
            uint minorGrid = ParseUtil.PackArgb(this._xamlSnapGridOn ? 14u : 7u, 255u, 255u, 255u);
            uint majorGrid = ParseUtil.PackArgb(this._xamlSnapGridOn ? 24u : 13u, 255u, 255u, 255u);
            float subStep = this._xamlSnapGridOn ? 16.0f : 40.0f;
            for (float gx = 0.0f; gx <= stageW; gx += subStep) {
                bool isMaj = (EditorMath.RoundToInt(gx) % 160 == 0);
                dc.DrawLine(gx, 0.0f, gx, stageH, isMaj ? majorGrid : minorGrid, (isMaj ? 0.8f : 0.5f) / zm);
            }
            for (float gy = 0.0f; gy <= stageH; gy += subStep) {
                bool isMajY = (EditorMath.RoundToInt(gy) % 160 == 0);
                dc.DrawLine(0.0f, gy, stageW, gy, isMajY ? majorGrid : minorGrid, (isMajY ? 0.8f : 0.5f) / zm);
            }
        }

        // Artboard Frame Drop-Shadow + Live Responsive Edge Resize Grips
        uint shadowOuter = ParseUtil.PackArgb(58u, 0u, 0u, 0u);
        uint shadowInner = ParseUtil.PackArgb(108u, 0u, 0u, 0u);
        dc.FillRect(stageW, 4.0f, 8.0f, stageH + 4.0f, shadowOuter, -1);
        dc.FillRect(4.0f, stageH, stageW, 8.0f, shadowOuter, -1);
        dc.FillRect(stageW, 2.0f, 3.5f, stageH + 1.5f, shadowInner, -1);
        dc.FillRect(2.0f, stageH, stageW, 3.5f, shadowInner, -1);
        if (!this._xamlIsResourceDict && this._xamlResolutionLabel == "Free Stage" &&
            !this._xamlPreviewOrientationSwapped) {
            uint gripCol = this._xamlArtboardResizeActive
                ? ParseUtil.PackArgb(245u, 56u, 189u, 248u)
                : ParseUtil.PackArgb(170u, 118u, 124u, 137u);
            float gwGrip = 3.2f / zm;
            float glGrip = 22.0f / zm;
            dc.FillRoundedRect(stageW + 2.0f / zm, stageH * 0.5f - glGrip * 0.5f, gwGrip, glGrip, 1.5f / zm, 1.5f / zm, gripCol, -1);
            dc.FillRoundedRect(stageW * 0.5f - glGrip * 0.5f, stageH + 2.0f / zm, glGrip, gwGrip, 1.5f / zm, 1.5f / zm, gripCol, -1);
            dc.FillRect(stageW - 2.0f / zm, stageH - 2.0f / zm, 5.5f / zm, 5.5f / zm, gripCol, -1);
        }

        bool isRecFrame = this._xamlArtboardRecActive || this._xamlVsmRecording;
        uint recBorderRed = ParseUtil.PackArgb(255u, 224u, 67u, 67u); // #FFE04343 Blend Recording Red
        uint stageFrameBorder = isRecFrame
            ? recBorderRed
            : (this._xamlIsolationActive
                ? ParseUtil.PackArgb(230u, 6u, 182u, 212u)
                : ParseUtil.PackArgb(220u, 82u, 82u, 91u));
        float stageBorderStroke = isRecFrame ? (2.0f / zm) : (1.0f / zm);
        dc.StrokeRect(-0.5f / zm, -0.5f / zm, stageW + 1.0f / zm, stageH + 1.0f / zm, stageFrameBorder, stageBorderStroke);

        // Safe areas use the same transformed stage rectangle as the authored design.
        if (this._xamlDiagSafeOn || this._xamlResolutionLabel == "TV Safe 90%") {
            this.DrawXamlSafeArea(dc, stageW, stageH, zm);
        }

        // 2. Progressive Element Outlines (Noesis/Figma High-SNR: Hover + Parent Reference + Optional Full Outlines)
        uint subtleWire = this.ThemeRgba("Theme.BorderStrong", 42u);
        uint parentRefWire = ParseUtil.PackArgb(105u, 117u, 190u, 255u);
        uint hoverCol = ParseUtil.PackArgb(215u, 34u, 211u, 238u);
        bool hasHoverBox = false;
        float hoverBoxX = 0.0f;
        float hoverBoxY = 0.0f;
        string hoverBoxTag = "";
        int selParentDomId = -1;
        if (this._xamlDomNodeIds != null && this._xamlDomNodeParents != null) {
            for (int di = 0; di < this._xamlDomNodeIds.Length; di += 1) {
                if (this._xamlDomNodeIds[di] == this._xamlAdornerElemId) {
                    selParentDomId = this._xamlDomNodeParents[di];
                    break;
                }
            }
        }
        bool showAllWires = this._xamlAlwaysShowOutlines || this._xamlDragActive || this._xamlRubberbandActive;
        for (int wi = 0; wi < this._xamlElIds.Length; wi += 1) {
            int eid = this._xamlElIds[wi];
            if (eid == this._xamlAdornerElemId) { continue; }
            float ex = this._xamlElXs[wi];
            float ey = this._xamlElYs[wi];
            float ew = this._xamlElWs[wi];
            float eh = this._xamlElHs[wi];
            if (ew <= 1.0f || eh <= 1.0f) { continue; }
            if (eid == this._xamlHoveredElemId && !this._xamlDragActive) {
                if (this.IsXamlPerspectiveQuad(wi)) {
                    this.DrawXamlPerspectiveQuad(dc, wi, hoverCol, 1.15f / zm, 0.0f, 0.0f);
                } else {
                    dc.FillRect(ex, ey, ew, eh, ParseUtil.PackArgb(20u, 34u, 211u, 238u), -1);
                    dc.StrokeRect(ex, ey, ew, eh, hoverCol, 1.15f / zm);
                }
                hasHoverBox = true;
                hoverBoxX = ex;
                hoverBoxY = ey;
                hoverBoxTag = "<" + this._xamlElTags[wi] + ">";
            } else if (eid == selParentDomId && selParentDomId >= 0) {
                if (this.IsXamlPerspectiveQuad(wi)) {
                    this.DrawXamlPerspectiveQuad(dc, wi, parentRefWire, 0.85f / zm, 0.0f, 0.0f);
                } else { dc.StrokeRect(ex, ey, ew, eh, parentRefWire, 0.85f / zm); }
            } else if (showAllWires) {
                if (this.IsXamlPerspectiveQuad(wi)) {
                    this.DrawXamlPerspectiveQuad(dc, wi, subtleWire, 0.7f / zm, 0.0f, 0.0f);
                } else { dc.StrokeRect(ex, ey, ew, eh, subtleWire, 0.7f / zm); }
            }
        }

        // 3. Blend Grid Row/Column Rail Adorners (22px Spacious Rails + ★/*/px/Auto Mode Indicators + Splitters)
        if (this._xamlShowGridRailsOn && this._xamlActiveGridId >= 0 && this._xamlTrackIsCol.Length > 0) {
            float gx = 0.0f;
            float gy = 0.0f;
            float gw = stageW;
            float gh = stageH;
            for (int bi = 0; bi < this._xamlElIds.Length; bi += 1) {
                if (this._xamlElIds[bi] == this._xamlActiveGridId) {
                    gx = this._xamlElXs[bi];
                    gy = this._xamlElYs[bi];
                    gw = this._xamlElWs[bi];
                    gh = this._xamlElHs[bi];
                    break;
                }
            }
            float topRailY = gy - 22.0f;
            float leftRailX = gx - 22.0f;
            uint railBg = ParseUtil.PackArgb(228u, 15u, 28u, 46u);
            uint railCyan = ParseUtil.PackArgb(240u, 56u, 189u, 248u);
            uint splitCol = ParseUtil.PackArgb(245u, 251u, 191u, 36u);
            uint cellLine = ParseUtil.PackArgb(85u, 56u, 189u, 248u);
            dc.FillRect(gx, topRailY, gw, 21.0f, railBg, -1);
            dc.FillRect(leftRailX, gy, 21.0f, gh, railBg, -1);

            for (int ti = 0; ti < this._xamlTrackIsCol.Length; ti += 1) {
                float st = this._xamlTrackStarts[ti];
                float ln = this._xamlTrackLengths[ti];
                string sp = this._xamlTrackSpecs[ti];
                bool isStar = sp != null && sp.Contains("*");
                bool isAutoSp = (sp == "Auto" || sp == "auto");
                string colBadge = isStar ? ("★" + sp) : (isAutoSp ? "↔Auto" : sp);
                string rowBadge = isStar ? sp : (isAutoSp ? "Auto" : sp);
                if (this._xamlTrackIsCol[ti]) {
                    float xLine = gx + st;
                    if (this._xamlTrackIndices[ti] > 0) {
                        dc.DrawLine(xLine, topRailY, xLine, gy + gh, cellLine, 1.0f);
                    }
                    float divX = gx + st + ln;
                    dc.FillRect(divX - 1.5f, topRailY + 3.0f, 3.0f, 15.0f, splitCol, -1);
                    float pillW = Math.Clampf((float)colBadge.Length * 5.6f + 10.0f, 36.0f, Math.Maxf(36.0f, ln - 6.0f));
                    float pillX = gx + st + ln * 0.5f - pillW * 0.5f;
                    dc.FillRoundedRect(pillX, topRailY + 3.0f, pillW, 15.0f, 3.0f, 3.0f, ParseUtil.PackArgb(220u, 26u, 36u, 52u), -1);
                    dc.StrokeRoundedRect(pillX, topRailY + 3.0f, pillW, 15.0f, 3.0f, 3.0f, railCyan, 1.0f);
                    dc.DrawText(colBadge, pillX, topRailY + 3.0f, pillW, 15.0f, "", 9.0f, railCyan, HorizontalAlignment.Center, VerticalAlignment.Center);
                } else {
                    float yLine = gy + st;
                    if (this._xamlTrackIndices[ti] > 0) {
                        dc.DrawLine(leftRailX, yLine, gx + gw, yLine, cellLine, 1.0f);
                    }
                    float divY = gy + st + ln;
                    dc.FillRect(leftRailX + 3.0f, divY - 1.5f, 15.0f, 3.0f, splitCol, -1);
                    dc.FillRoundedRect(leftRailX + 1.5f, gy + st + ln * 0.5f - 7.5f, 18.5f, 15.0f, 2.5f, 2.5f, ParseUtil.PackArgb(210u, 26u, 36u, 52u), -1);
                    dc.DrawText(rowBadge, leftRailX + 1.0f, gy + st + ln * 0.5f - 7.5f, 19.5f, 15.0f, "", 7.5f, railCyan, HorizontalAlignment.Center, VerticalAlignment.Center);
                }
            }
            if (this._xamlGridSplitDragging) {
                if (this._xamlGridSplitIsCol && this._xamlGridSplitArrIdx < this._xamlTrackStarts.Length) {
                    float activeDivX = gx + this._xamlTrackStarts[this._xamlGridSplitArrIdx] + this._xamlGridSplitPreviewLen;
                    dc.DrawLine(activeDivX, topRailY, activeDivX, gy + gh, splitCol, 1.6f);
                } else if (!this._xamlGridSplitIsCol && this._xamlGridSplitArrIdx < this._xamlTrackStarts.Length) {
                    float activeDivY = gy + this._xamlTrackStarts[this._xamlGridSplitArrIdx] + this._xamlGridSplitPreviewLen;
                    dc.DrawLine(leftRailX, activeDivY, gx + gw, activeDivY, splitCol, 1.6f);
                }
            } else {
                float artMouseX = this.XamlScreenToArtboardX(this._xamlHoverMouseX);
                float artMouseY = this.XamlScreenToArtboardY(this._xamlHoverMouseY);
                if (artMouseY >= topRailY && artMouseY <= gy && artMouseX >= gx && artMouseX <= gx + gw) {
                    dc.DrawLine(artMouseX, topRailY, artMouseX, gy + gh, this.ThemeRgba("Theme.Warning", 210u), 1.2f);
                }
            }
        }

        // 3.5 StackPanel / WrapPanel Cyan Flow Slot Insertion Bar
        uint cyanBaseRgba = ParseUtil.PackArgb(240u, 34u, 211u, 238u);
        if (this._xamlFlowSlotVisible) {
            uint slotCyan = ParseUtil.PackArgb(250u, 6u, 182u, 212u);
            if (this._xamlFlowSlotVerticalBar) {
                dc.DrawLine(this._xamlFlowSlotPos, this._xamlFlowSlotStart, this._xamlFlowSlotPos, this._xamlFlowSlotEnd, slotCyan, 3.0f);
                dc.FillEllipse(this._xamlFlowSlotPos, this._xamlFlowSlotStart, 3.5f, 3.5f, slotCyan, -1);
                dc.FillEllipse(this._xamlFlowSlotPos, this._xamlFlowSlotEnd, 3.5f, 3.5f, slotCyan, -1);
            } else {
                dc.DrawLine(this._xamlFlowSlotStart, this._xamlFlowSlotPos, this._xamlFlowSlotEnd, this._xamlFlowSlotPos, slotCyan, 3.0f);
                dc.FillEllipse(this._xamlFlowSlotStart, this._xamlFlowSlotPos, 3.5f, 3.5f, slotCyan, -1);
                dc.FillEllipse(this._xamlFlowSlotEnd, this._xamlFlowSlotPos, 3.5f, 3.5f, slotCyan, -1);
            }
        }

        // 4. Smart Guides: Magenta Edge/Center, Cyan Baseline & Magenta Equal-Spacing Pills
        uint magentaRgba = ParseUtil.PackArgb(240u, 236u, 72u, 153u);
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
            dc.DrawLine(this._xamlLiveGuideX, 0.0f, this._xamlLiveGuideX, stageH, magentaRgba, 1.2f);
        }
        if (this._xamlLiveHasGuideY) {
            dc.DrawLine(0.0f, this._xamlLiveGuideY, stageW, this._xamlLiveGuideY, magentaRgba, 1.2f);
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

        // 5.5 Marquee Box Selection Preview
        if (this._xamlMarqueeSelectActive && this._xamlMarqueeMoved) {
            float mx0 = Math.Minf(this._xamlMarqueeStartLX, this._xamlMarqueeCurLX);
            float my0 = Math.Minf(this._xamlMarqueeStartLY, this._xamlMarqueeCurLY);
            float mw0 = Math.Maxf(1.0f, Math.Absf(this._xamlMarqueeCurLX - this._xamlMarqueeStartLX));
            float mh0 = Math.Maxf(1.0f, Math.Absf(this._xamlMarqueeCurLY - this._xamlMarqueeStartLY));
            uint marqStroke = ParseUtil.PackArgb(235u, 56u, 189u, 248u);
            uint marqFill = ParseUtil.PackArgb(38u, 56u, 189u, 248u);
            dc.FillRect(mx0, my0, mw0, mh0, marqFill, -1);
            dc.StrokeRect(mx0, my0, mw0, mh0, marqStroke, 1.25f / zm);
        }

        // 6. Multi-Selection & Key-Object White Frame
        if (this._xamlMultiSelIds != null && this._xamlMultiSelIds.Length > 1) {
            float multiMoveDx = (this._xamlDragActive && this._xamlDragHandle < 0) ? this._xamlDragCurDx : 0.0f;
            float multiMoveDy = (this._xamlDragActive && this._xamlDragHandle < 0) ? this._xamlDragCurDy : 0.0f;
            for (int ms = 0; ms < this._xamlMultiSelIds.Length; ms += 1) {
                int mid = this._xamlMultiSelIds[ms];
                for (int bi = 0; bi < this._xamlElIds.Length; bi += 1) {
                    if (this._xamlElIds[bi] == mid) {
                        bool isKey = (mid == this._xamlKeyObjectId);
                        bool itemCanMove = (this._xamlElCanFreeMove != null && bi < this._xamlElCanFreeMove.Length && this._xamlElCanFreeMove[bi]);
                        float drawMx = this._xamlElXs[bi] + (itemCanMove ? multiMoveDx : 0.0f);
                        float drawMy = this._xamlElYs[bi] + (itemCanMove ? multiMoveDy : 0.0f);
                        uint mCol = isKey ? ParseUtil.PackArgb(255u, 255u, 255u, 255u) : this.ThemeRgba("Theme.AccentHover", 220u);
                        if (this.IsXamlPerspectiveQuad(bi)) {
                            this.DrawXamlPerspectiveQuad(dc, bi, mCol, (isKey ? 2.4f : 1.3f) / zm,
                                drawMx - this._xamlElXs[bi], drawMy - this._xamlElYs[bi]);
                        } else {
                            dc.StrokeRect(drawMx, drawMy, this._xamlElWs[bi], this._xamlElHs[bi], mCol, isKey ? 2.4f : 1.3f);
                        }
                        if (isKey) {
                            dc.DrawText("[Key]", drawMx, Math.Maxf(0.0f, drawMy - 14.0f), 48.0f, 13.0f, "", 9.0f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), HorizontalAlignment.Left, VerticalAlignment.Center);
                        }
                        break;
                    }
                }
            }
        }

        bool hasValidAdorner = this._xamlAdornerVisible && this._xamlAdornerW > 0.5f && this._xamlAdornerH > 0.5f;
        if (hasValidAdorner) {
            this.XamlAdornerDrawCount += 1;
            int perspectiveQuad = this.GetXamlSelectedPerspectiveQuad();
            uint adornerBlue = ParseUtil.PackArgb(255u, 55u, 148u, 255u);
            uint skyRgba = this._xamlAdornerLocked
                ? ParseUtil.PackArgb(245u, 210u, 153u, 34u)
                : adornerBlue;
            uint fillRgba = this._xamlAdornerLocked
                ? ParseUtil.PackArgb(16u, 210u, 153u, 34u)
                : ParseUtil.PackArgb(10u, 55u, 148u, 255u);
            uint whiteRgba = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
            uint knobCore = ParseUtil.PackArgb(240u, 30u, 30u, 30u);
            float x = this._xamlAdornerX;
            float y = this._xamlAdornerY;
            float w = this._xamlAdornerW;
            float h = this._xamlAdornerH;

            // 7. 4-Edge Margin Anchor Lines + Interactive On-Canvas Anchor Pin Stubs!
            if (this._xamlCanvasCloneSource >= 0 && this._xamlDragMoved) {
                uint cloneInk = ParseUtil.PackArgb(215u, 94u, 234u, 212u);
                dc.StrokeRect(this._xamlDragOrigX, this._xamlDragOrigY,
                    this._xamlDragOrigW, this._xamlDragOrigH, cloneInk, 1.0f / zm);
                dc.FillRoundedRect(x + w - (16.0f / zm), y - (7.0f / zm), 16.0f / zm, 14.0f / zm,
                    3.0f / zm, 3.0f / zm, cloneInk, -1);
                dc.DrawText("+", x + w - (16.0f / zm), y - (7.0f / zm), 16.0f / zm, 14.0f / zm,
                    "", 10.0f / zm, ParseUtil.PackArgb(255u, 20u, 39u, 44u), HorizontalAlignment.Center, VerticalAlignment.Center);
            }

            if (perspectiveQuad < 0 && !this._xamlSelectionScrollClipped && this._xamlShowSpacingAdorners) {
                string padding = this.FindStagedXamlPropVal("Padding", "");
                if (padding != null && padding.Length > 0 && !padding.Contains("{")) {
                    float pl = Math.Maxf(0.0f, ParseUtil.ParseFloat(this.ParseThicknessSide(padding, 0), 0.0f));
                    float pt = Math.Maxf(0.0f, ParseUtil.ParseFloat(this.ParseThicknessSide(padding, 1), 0.0f));
                    float pr = Math.Maxf(0.0f, ParseUtil.ParseFloat(this.ParseThicknessSide(padding, 2), 0.0f));
                    float pb = Math.Maxf(0.0f, ParseUtil.ParseFloat(this.ParseThicknessSide(padding, 3), 0.0f));
                    if (pl + pt + pr + pb > 0.0f && pl + pr < w && pt + pb < h) {
                        dc.StrokeRect(x + pl, y + pt, w - pl - pr, h - pt - pb,
                            ParseUtil.PackArgb(200u, 105u, 222u, 163u), 1.0f / zm);
                    }
                }
            }

            bool showCanvasAnchors = perspectiveQuad < 0 && !this._xamlSelectionScrollClipped && this._xamlShowSpacingAdorners && this._xamlHasMarginAnchors && !this._xamlFlowSlotVisible && !this.IsSelectedParentFlowPanel();
            if (showCanvasAnchors) {
                uint lockCol = ParseUtil.PackArgb(205u, 55u, 148u, 255u);
                uint unlockPinFill = ParseUtil.PackArgb(220u, 24u, 26u, 32u);
                uint unlockPinBorder = ParseUtil.PackArgb(180u, 118u, 124u, 137u);
                float midY = y + h * 0.5f;
                float midX = x + w * 0.5f;
                float lineW = 1.0f / zm;
                float pinSz = 6.6f / zm;
                float pinHalf = pinSz * 0.5f;
                float minGap = 22.0f / zm;
                float minTopGap = 52.0f / zm;
                if (this._xamlAnchorLeft && x > this._xamlAnchorRefX + 4.0f) {
                    dc.DrawLine(this._xamlAnchorRefX, midY, x, midY, lockCol, lineW);
                }
                if (this._xamlAnchorRight && (this._xamlAnchorRefX + this._xamlAnchorRefW) > (x + w + 4.0f)) {
                    float refR = this._xamlAnchorRefX + this._xamlAnchorRefW;
                    dc.DrawLine(x + w, midY, refR, midY, lockCol, lineW);
                }
                if (this._xamlAnchorTop && y > this._xamlAnchorRefY + 4.0f) {
                    dc.DrawLine(midX, this._xamlAnchorRefY, midX, y, lockCol, lineW);
                }
                if (this._xamlAnchorBottom && (this._xamlAnchorRefY + this._xamlAnchorRefH) > (y + h + 4.0f)) {
                    float refB = this._xamlAnchorRefY + this._xamlAnchorRefH;
                    dc.DrawLine(midX, y + h, midX, refB, lockCol, lineW);
                }
                if (!this._xamlAdornerLocked && !this._xamlLocaleRtl) {
                    float refR2 = this._xamlAnchorRefX + this._xamlAnchorRefW;
                    float refB2 = this._xamlAnchorRefY + this._xamlAnchorRefH;
                    if ((x - this._xamlAnchorRefX) >= minGap) {
                        float pLX = (this._xamlAnchorRefX + x) * 0.5f;
                        dc.FillRoundedRect(pLX - pinHalf, midY - pinHalf, pinSz, pinSz, 1.5f / zm, 1.5f / zm, this._xamlAnchorLeft ? lockCol : unlockPinFill, -1);
                        dc.StrokeRoundedRect(pLX - pinHalf, midY - pinHalf, pinSz, pinSz, 1.5f / zm, 1.5f / zm, this._xamlAnchorLeft ? whiteRgba : unlockPinBorder, lineW);
                    }
                    if ((y - this._xamlAnchorRefY) >= minTopGap) {
                        float pTY = (this._xamlAnchorRefY + y) * 0.5f;
                        dc.FillRoundedRect(midX - pinHalf, pTY - pinHalf, pinSz, pinSz, 1.5f / zm, 1.5f / zm, this._xamlAnchorTop ? lockCol : unlockPinFill, -1);
                        dc.StrokeRoundedRect(midX - pinHalf, pTY - pinHalf, pinSz, pinSz, 1.5f / zm, 1.5f / zm, this._xamlAnchorTop ? whiteRgba : unlockPinBorder, lineW);
                    }
                    if ((refR2 - (x + w)) >= minGap) {
                        float pRX = (x + w + refR2) * 0.5f;
                        dc.FillRoundedRect(pRX - pinHalf, midY - pinHalf, pinSz, pinSz, 1.5f / zm, 1.5f / zm, this._xamlAnchorRight ? lockCol : unlockPinFill, -1);
                        dc.StrokeRoundedRect(pRX - pinHalf, midY - pinHalf, pinSz, pinSz, 1.5f / zm, 1.5f / zm, this._xamlAnchorRight ? whiteRgba : unlockPinBorder, lineW);
                    }
                    if ((refB2 - (y + h)) >= minGap) {
                        float pBY = (y + h + refB2) * 0.5f;
                        dc.FillRoundedRect(midX - pinHalf, pBY - pinHalf, pinSz, pinSz, 1.5f / zm, 1.5f / zm, this._xamlAnchorBottom ? lockCol : unlockPinFill, -1);
                        dc.StrokeRoundedRect(midX - pinHalf, pBY - pinHalf, pinSz, pinSz, 1.5f / zm, 1.5f / zm, this._xamlAnchorBottom ? whiteRgba : unlockPinBorder, lineW);
                    }
                }
            }

            float frameStroke = 1.15f / zm;
            float pivX = x + w * this._xamlAdornerPivotX;
            float pivY = y + h * this._xamlAdornerPivotY;
            float angDeg = this._xamlAdornerAngleDeg;
            bool hasRot = !this._xamlSelectionScrollClipped && Math.Absf(angDeg) >= 0.05f;
            float rad = angDeg * 0.0174532925f;
            float rotC = hasRot ? Math.Cosf(rad) : 1.0f;
            float rotS = hasRot ? Math.Sinf(rad) : 0.0f;

            if (perspectiveQuad >= 0) {
                this.DrawXamlPerspectiveQuad(dc, perspectiveQuad, skyRgba, frameStroke,
                    x - this._xamlElXs[perspectiveQuad], y - this._xamlElYs[perspectiveQuad]);
            } else if (!hasRot) {
                dc.FillRect(x, y, w, h, fillRgba, -1);
                dc.StrokeRect(x, y, w, h, skyRgba, frameStroke);
            } else {
                float tlX = this.RotateAdornerPointX(x, y, pivX, pivY, rotC, rotS);
                float tlY = this.RotateAdornerPointY(x, y, pivX, pivY, rotC, rotS);
                float trX = this.RotateAdornerPointX(x + w, y, pivX, pivY, rotC, rotS);
                float trY = this.RotateAdornerPointY(x + w, y, pivX, pivY, rotC, rotS);
                float brX = this.RotateAdornerPointX(x + w, y + h, pivX, pivY, rotC, rotS);
                float brY = this.RotateAdornerPointY(x + w, y + h, pivX, pivY, rotC, rotS);
                float blX = this.RotateAdornerPointX(x, y + h, pivX, pivY, rotC, rotS);
                float blY = this.RotateAdornerPointY(x, y + h, pivX, pivY, rotC, rotS);
                dc.DrawLine(tlX, tlY, trX, trY, skyRgba, frameStroke);
                dc.DrawLine(trX, trY, brX, brY, skyRgba, frameStroke);
                dc.DrawLine(brX, brY, blX, blY, skyRgba, frameStroke);
                dc.DrawLine(blX, blY, tlX, tlY, skyRgba, frameStroke);
            }

            // Only show resize handles, top-center rotation lollipop, and active pivot when element is UNLOCKED
            // A visible fragment is not the actual layout rectangle. Keep
            // Inspector sizing, but do not present a virtual edge as a grip.
            if (perspectiveQuad < 0 && !this._xamlSelectionScrollClipped &&
                this._xamlActiveTool != "move3d" && !this._xamlAdornerLocked && !this._xamlLocaleRtl) {
                float hs = 5.8f / zm;
                float hh = hs * 0.5f;
                float hStroke = 1.0f / zm;
                float mx = x + w * 0.5f;
                float my = y + h * 0.5f;

                float[] rawHXs = new float[8];
                float[] rawHYs = new float[8];
                rawHXs[0] = x;     rawHYs[0] = y;
                rawHXs[1] = mx;    rawHYs[1] = y;
                rawHXs[2] = x + w; rawHYs[2] = y;
                rawHXs[3] = x;     rawHYs[3] = my;
                rawHXs[4] = x + w; rawHYs[4] = my;
                rawHXs[5] = x;     rawHYs[5] = y + h;
                rawHXs[6] = mx;    rawHYs[6] = y + h;
                rawHXs[7] = x + w; rawHYs[7] = y + h;

                for (int hi = 0; hi < 8; hi += 1) {
                    float hxP = hasRot ? this.RotateAdornerPointX(rawHXs[hi], rawHYs[hi], pivX, pivY, rotC, rotS) : rawHXs[hi];
                    float hyP = hasRot ? this.RotateAdornerPointY(rawHXs[hi], rawHYs[hi], pivX, pivY, rotC, rotS) : rawHYs[hi];
                    dc.FillRoundedRect(hxP - hh, hyP - hh, hs, hs, 1.0f / zm, 1.0f / zm, whiteRgba, -1);
                    dc.StrokeRoundedRect(hxP - hh, hyP - hh, hs, hs, 1.0f / zm, 1.0f / zm, skyRgba, hStroke);
                }

                // 7.5 Redesigned Top-Center Lollipop Rotation Handle + Curved Rotation Arrow + Protractor HUD
                bool rotEngaged = this._xamlRotateDragActive || (this._xamlHoverRotateZone > 0);
                uint rotCyan = ParseUtil.PackArgb(255u, 56u, 189u, 248u);
                uint rotAccent = rotEngaged ? rotCyan : adornerBlue;

                float stemStartLocalY = y - hh;
                float knobCenterLocalY = y - 20.0f / zm;
                float knobR = 6.6f / zm;
                float stemEndLocalY = knobCenterLocalY + knobR;

                float stemSX = hasRot ? this.RotateAdornerPointX(mx, stemStartLocalY, pivX, pivY, rotC, rotS) : mx;
                float stemSY = hasRot ? this.RotateAdornerPointY(mx, stemStartLocalY, pivX, pivY, rotC, rotS) : stemStartLocalY;
                float stemEX = hasRot ? this.RotateAdornerPointX(mx, stemEndLocalY, pivX, pivY, rotC, rotS) : mx;
                float stemEY = hasRot ? this.RotateAdornerPointY(mx, stemEndLocalY, pivX, pivY, rotC, rotS) : stemEndLocalY;
                float rotKnobX = hasRot ? this.RotateAdornerPointX(mx, knobCenterLocalY, pivX, pivY, rotC, rotS) : mx;
                float rotKnobY = hasRot ? this.RotateAdornerPointY(mx, knobCenterLocalY, pivX, pivY, rotC, rotS) : knobCenterLocalY;

                dc.DrawLine(stemSX, stemSY, stemEX, stemEY, rotAccent, 1.25f / zm);
                if (this._xamlRotateDragActive || this._xamlHoverRotateZone == 1) {
                    dc.FillEllipse(rotKnobX, rotKnobY, 9.4f / zm, 9.4f / zm, ParseUtil.PackArgb(58u, 56u, 189u, 248u), -1);
                }
                uint knobBg = (this._xamlRotateDragActive || this._xamlHoverRotateZone == 1)
                    ? ParseUtil.PackArgb(248u, 18u, 36u, 58u)
                    : ParseUtil.PackArgb(242u, 24u, 27u, 34u);
                dc.FillEllipse(rotKnobX, rotKnobY, knobR, knobR, knobBg, -1);
                dc.StrokeEllipse(rotKnobX, rotKnobY, knobR, knobR, rotAccent, 1.3f / zm);

                // Crisp 240° circular rotation arrow inside the top-center rotation badge
                float arcR = 3.5f / zm;
                uint arrowCol = (this._xamlRotateDragActive || this._xamlHoverRotateZone == 1) ? whiteRgba : rotCyan;
                float prevAx = 0.0f;
                float prevAy = 0.0f;
                for (int ai = 0; ai <= 6; ai += 1) {
                    float aDeg = angDeg - 135.0f + (float)ai * 40.0f;
                    float aRad = aDeg * 0.0174532925f;
                    float axP = rotKnobX + Math.Cosf(aRad) * arcR;
                    float ayP = rotKnobY + Math.Sinf(aRad) * arcR;
                    if (ai > 0) {
                        dc.DrawLine(prevAx, prevAy, axP, ayP, arrowCol, 1.15f / zm);
                    }
                    prevAx = axP;
                    prevAy = ayP;
                }
                // Arrowhead at end of arc (aDeg = angDeg + 105°)
                float tipRad = (angDeg + 105.0f) * 0.0174532925f;
                float tangRad = tipRad + 1.5707963f;
                float tipX = rotKnobX + Math.Cosf(tipRad) * arcR;
                float tipY = rotKnobY + Math.Sinf(tipRad) * arcR;
                float wingLen = 2.3f / zm;
                float w1Rad = tangRad + 2.55f;
                float w2Rad = tangRad - 2.55f;
                dc.DrawLine(tipX, tipY, tipX + Math.Cosf(w1Rad) * wingLen, tipY + Math.Sinf(w1Rad) * wingLen, arrowCol, 1.15f / zm);
                dc.DrawLine(tipX, tipY, tipX + Math.Cosf(w2Rad) * wingLen, tipY + Math.Sinf(w2Rad) * wingLen, arrowCol, 1.15f / zm);

                // Subtle outer-corner rotation cue when hovering an outer corner zone (2..5)
                if (!this._xamlRotateDragActive && this._xamlHoverRotateZone >= 2 && this._xamlHoverRotateZone <= 5) {
                    float ocLocalX = (this._xamlHoverRotateZone == 2 || this._xamlHoverRotateZone == 4) ? (x - 10.0f / zm) : (x + w + 10.0f / zm);
                    float ocLocalY = (this._xamlHoverRotateZone == 2 || this._xamlHoverRotateZone == 3) ? (y - 10.0f / zm) : (y + h + 10.0f / zm);
                    float ocX = hasRot ? this.RotateAdornerPointX(ocLocalX, ocLocalY, pivX, pivY, rotC, rotS) : ocLocalX;
                    float ocY = hasRot ? this.RotateAdornerPointY(ocLocalX, ocLocalY, pivX, pivY, rotC, rotS) : ocLocalY;
                    dc.FillEllipse(ocX, ocY, 5.2f / zm, 5.2f / zm, ParseUtil.PackArgb(220u, 18u, 36u, 58u), -1);
                    dc.StrokeEllipse(ocX, ocY, 5.2f / zm, 5.2f / zm, rotCyan, 1.2f / zm);
                }

                // Protractor guide ring + angle ray while rotating, and clean conditional Pivot Target
                bool showPivot = this._xamlRotateDragActive || this._xamlPivotDragActive || this.IsXamlPivotGizmoInteractive();
                if (this._xamlRotateDragActive) {
                    float proR = 16.0f / zm;
                    dc.StrokeEllipse(pivX, pivY, proR, proR, ParseUtil.PackArgb(135u, 56u, 189u, 248u), 1.0f / zm);
                    dc.DrawLine(pivX - proR * 1.35f, pivY, pivX + proR * 1.35f, pivY, ParseUtil.PackArgb(95u, 148u, 163u, 184u), 0.9f / zm);
                    dc.DrawLine(pivX, pivY, rotKnobX, rotKnobY, ParseUtil.PackArgb(195u, 56u, 189u, 248u), 1.1f / zm);
                }
                if (showPivot) {
                    float pivR = 3.8f / zm;
                    float pivArm = 6.2f / zm;
                    dc.FillEllipse(pivX, pivY, pivR, pivR, knobCore, -1);
                    dc.StrokeEllipse(pivX, pivY, pivR, pivR, rotEngaged ? rotCyan : adornerBlue, 1.15f / zm);
                    dc.DrawLine(pivX - pivArm, pivY, pivX + pivArm, pivY, rotEngaged ? rotCyan : adornerBlue, 0.9f / zm);
                    dc.DrawLine(pivX, pivY - pivArm, pivX, pivY + pivArm, rotEngaged ? rotCyan : adornerBlue, 0.9f / zm);
                }
            }
        }

        this.RenderXaml3DMoveGizmo(dc, zm);
        this.DrawXamlPathVertexHandles(dc, hasXform ? zm : 1.0f);
        this.RenderXamlNativeDrawing(dc, hasXform ? zm : 1.0f);
        if (hasXform) {
            dc.PopTransform();
        }
        if (this._xamlZoomPickActive && !this._xamlZoomPickOut) {
            float zw = Math.Absf(this._xamlZoomPickX - this._xamlZoomPickStartX);
            float zh = Math.Absf(this._xamlZoomPickY - this._xamlZoomPickStartY);
            if (zw >= 2.0f && zh >= 2.0f) {
                float zx = Math.Minf(this._xamlZoomPickX, this._xamlZoomPickStartX);
                float zy = Math.Minf(this._xamlZoomPickY, this._xamlZoomPickStartY);
                dc.FillRect(zx, zy, zw, zh, ParseUtil.PackArgb(40u, 80u, 190u, 250u), -1);
                dc.StrokeRect(zx, zy, zw, zh, ParseUtil.PackArgb(225u, 80u, 190u, 250u), 1.2f);
            }
        }

        // 7.8 Crisp Screen-Space Pills (Zoom-invariant & never clipped by top/left pixel rulers)
        float rulerMin = this._xamlRulersOn ? 16.0f : 4.0f;
        uint badgeBgS = ParseUtil.PackArgb(236u, 30u, 30u, 32u);
        uint whiteS = ParseUtil.PackArgb(255u, 255u, 255u, 255u);

        // Reserve the real centered recording capsule for the nearby artboard
        // label/selection badge. Only this one HUD element renders.
        float recPillX = -1.0f;
        float recPillY = -1.0f;
        float recPillW = 0.0f;
        float recPillH = 0.0f;
        if (isRecFrame && this._xamlFloatingRecBanner != null &&
            this._xamlFloatingRecBanner.Visibility == Visibility.Visible) {
            var banner = this._xamlFloatingRecBanner;
            recPillX = Visual_ScreenToLocal(this.XamlAdornerCanvas.__nativeHandle, banner.ViewportX, banner.ViewportY, 0);
            recPillY = Visual_ScreenToLocal(this.XamlAdornerCanvas.__nativeHandle, banner.ViewportX, banner.ViewportY, 1);
            recPillW = banner.ActualWidth;
            recPillH = banner.ActualHeight;
        }

        // Precompute selected element badge rect so stage pill & recording pill never collide/peek behind it
        bool hasSelPill = false;
        float selPillX = 0.0f;
        float selPillY = 0.0f;
        float selPillW = 0.0f;
        string selHdrTxt = "";
        if (hasValidAdorner && this._xamlAdornerTag.Length > 0) {
            string dimStr0 = EditorMath.IntToStr(EditorMath.RoundToInt(this._xamlAdornerW)) + "×" + EditorMath.IntToStr(EditorMath.RoundToInt(this._xamlAdornerH));
            selHdrTxt = (this._xamlAdornerLocked ? "LOCKED · " : "") + "<" + this._xamlAdornerTag + "> " + dimStr0;
            if (Math.Absf(this._xamlAdornerAngleDeg) >= 0.5f) {
                selHdrTxt = selHdrTxt + " · " + EditorMath.IntToStr(EditorMath.RoundToInt(this._xamlAdornerAngleDeg)) + "°";
            }
            float sx0p = this._xamlPanX + this._xamlAdornerX * zm;
            float sy0p = this._xamlPanY + this._xamlAdornerY * zm;
            float swSp = this._xamlAdornerW * zm;
            float shSp = this._xamlAdornerH * zm;
            selPillW = Math.Clampf((float)selHdrTxt.Length * 5.6f + 12.0f, 64.0f, 260.0f);
            // Anchor <Tag> W×H cleanly centered below the selection box (clearing bottom anchor pin if present) so top-center rotation lollipop stays 100% unobstructed
            bool hasBtmAnchorPin = this._xamlShowSpacingAdorners && this._xamlHasMarginAnchors && !this._xamlFlowSlotVisible && !this.IsSelectedParentFlowPanel() &&
                                   !this._xamlAdornerLocked &&
                                   (((this._xamlAnchorRefY + this._xamlAnchorRefH) - (this._xamlAdornerY + this._xamlAdornerH)) >= (22.0f / zm));
            float btmPinPad = hasBtmAnchorPin ? 16.5f : 7.0f;
            float belowClearY = sy0p + shSp + btmPinPad;
            float topClearY = sy0p - 40.0f;
            selPillY = (belowClearY + 17.0f <= ch - 4.0f) ? belowClearY : (topClearY >= rulerMin ? topClearY : belowClearY);
            selPillX = Math.Clampf(sx0p + (swSp - selPillW) * 0.5f, rulerMin + 2.0f, Math.Maxf(rulerMin + 2.0f, cw - selPillW - 4.0f));
            if (isRecFrame &&
                selPillX < recPillX + recPillW + 6.0f &&
                selPillX + selPillW > recPillX - 4.0f &&
                selPillY < recPillY + recPillH + 4.0f &&
                selPillY + 16.0f > recPillY - 4.0f) {
                float belowElY = sy0p + shSp + 6.0f;
                if (belowElY >= recPillY + recPillH + 4.0f && belowElY + 16.0f <= ch - 4.0f) {
                    selPillY = belowElY;
                } else {
                    selPillY = recPillY + recPillH + 4.0f;
                }
            }
            hasSelPill = true;
        }

        // Stage Header Pill: anchor cleanly to TOP-RIGHT of the stage (never collides with top-left REC pill or element badge!)
        {
            string docTitle = (this._xamlActiveDocTitle != null && this._xamlActiveDocTitle.Length > 0)
                ? this._xamlActiveDocTitle
                : "Artboard";
            string stageHdr = docTitle + " · " +
                              EditorMath.IntToStr(EditorMath.RoundToInt(stageW)) + "×" +
                              EditorMath.IntToStr(EditorMath.RoundToInt(stageH));
            if (this._xamlIsolationActive) {
                stageHdr = "◈ " + stageHdr + " (Template)";
            }
            float stageHdrW = Math.Clampf((float)stageHdr.Length * 5.6f + 14.0f, 96.0f, 260.0f);
            float stageScrX = this._xamlPanX + stageW * zm - stageHdrW;
            float stageScrY = this._xamlPanY - 19.0f;
            float clampedHdrX = Math.Clampf(stageScrX, rulerMin + 2.0f, Math.Maxf(rulerMin + 2.0f, cw - stageHdrW - 4.0f));
            float clampedHdrY = Math.Clampf(stageScrY, rulerMin + 2.0f, Math.Maxf(rulerMin + 2.0f, ch - 20.0f));
            bool overlapsRecPill = recPillW > 0.0f &&
                clampedHdrX < recPillX + recPillW + 6.0f &&
                clampedHdrX + stageHdrW > recPillX - 4.0f &&
                clampedHdrY < recPillY + recPillH + 4.0f &&
                clampedHdrY + 16.0f > recPillY - 4.0f;
            if (overlapsRecPill && (recPillX + recPillW + 8.0f + stageHdrW <= cw - 4.0f)) {
                clampedHdrX = recPillX + recPillW + 8.0f;
                overlapsRecPill = false;
            }
            bool overlapsSelPill = hasSelPill &&
                clampedHdrX < selPillX + selPillW + 4.0f &&
                clampedHdrX + stageHdrW > selPillX - 4.0f &&
                Math.Absf(clampedHdrY - selPillY) < 18.0f;
            if (!overlapsSelPill && !overlapsRecPill) {
                dc.FillRoundedRect(clampedHdrX, clampedHdrY, stageHdrW, 15.0f, 2.5f, 2.5f, badgeBgS, -1);
                dc.StrokeRoundedRect(clampedHdrX, clampedHdrY, stageHdrW, 15.0f, 2.5f, 2.5f, ParseUtil.PackArgb(180u, 62u, 62u, 68u), 1.0f);
                dc.DrawText(stageHdr, clampedHdrX + 6.0f, clampedHdrY, stageHdrW - 10.0f, 15.0f, "", 9.0f, ParseUtil.PackArgb(220u, 160u, 160u, 168u), HorizontalAlignment.Left, VerticalAlignment.Center);
            }
        }

        if (hasHoverBox && hoverBoxTag.Length > 0) {
            float hxS = this._xamlPanX + hoverBoxX * zm;
            float hyS = this._xamlPanY + hoverBoxY * zm;
            float hPillW = Math.Clampf((float)hoverBoxTag.Length * 5.8f + 12.0f, 44.0f, 160.0f);
            float hPillY = (hyS - 18.0f) >= rulerMin ? (hyS - 18.0f) : (hyS + 3.0f);
            float hPillX = Math.Clampf(hxS, rulerMin + 2.0f, Math.Maxf(rulerMin + 2.0f, cw - hPillW - 4.0f));
            dc.FillRoundedRect(hPillX, hPillY, hPillW, 15.0f, 2.5f, 2.5f, badgeBgS, -1);
            dc.DrawText(hoverBoxTag, hPillX + 5.0f, hPillY, hPillW - 8.0f, 15.0f, "", 9.0f, hoverCol, HorizontalAlignment.Left, VerticalAlignment.Center);
        }

        if (hasValidAdorner) {
            float ax = this._xamlAdornerX;
            float ay = this._xamlAdornerY;
            float aw = this._xamlAdornerW;
            float ah = this._xamlAdornerH;
            float sx0 = this._xamlPanX + ax * zm;
            float sy0 = this._xamlPanY + ay * zm;
            float swS = aw * zm;
            float shS = ah * zm;
            uint pillAccent = this._xamlAdornerLocked
                ? ParseUtil.PackArgb(245u, 210u, 153u, 34u)
                : ParseUtil.PackArgb(255u, 0u, 122u, 204u);

            // Screen-space Margin Distance Pills
            if (this._xamlShowSpacingAdorners && this._xamlHasMarginAnchors &&
                !this._xamlFlowSlotVisible && !this.IsSelectedParentFlowPanel()) {
                uint lockColS = ParseUtil.PackArgb(225u, 55u, 148u, 255u);
                float midYS = sy0 + shS * 0.5f;
                float midXS = sx0 + swS * 0.5f;
                if (this._xamlAnchorLeft && ax > this._xamlAnchorRefX + 4.0f) {
                    int dL = EditorMath.RoundToInt(ax - this._xamlAnchorRefX);
                    if (dL >= 12 && (ax - this._xamlAnchorRefX) * zm >= 22.0f) {
                        float mxL = this._xamlPanX + (this._xamlAnchorRefX + ax) * 0.5f * zm - 15.0f;
                        dc.FillRoundedRect(mxL, midYS - 7.0f, 30.0f, 14.0f, 2.5f, 2.5f, badgeBgS, -1);
                        dc.DrawText(EditorMath.IntToStr(dL), mxL, midYS - 7.0f, 30.0f, 14.0f, "", 8.5f, lockColS, HorizontalAlignment.Center, VerticalAlignment.Center);
                    }
                }
                if (this._xamlAnchorRight && (this._xamlAnchorRefX + this._xamlAnchorRefW) > (ax + aw + 4.0f)) {
                    float refR = this._xamlAnchorRefX + this._xamlAnchorRefW;
                    int dR = EditorMath.RoundToInt(refR - (ax + aw));
                    if (dR >= 12 && (refR - (ax + aw)) * zm >= 22.0f) {
                        float mxR = this._xamlPanX + (ax + aw + refR) * 0.5f * zm - 15.0f;
                        dc.FillRoundedRect(mxR, midYS - 7.0f, 30.0f, 14.0f, 2.5f, 2.5f, badgeBgS, -1);
                        dc.DrawText(EditorMath.IntToStr(dR), mxR, midYS - 7.0f, 30.0f, 14.0f, "", 8.5f, lockColS, HorizontalAlignment.Center, VerticalAlignment.Center);
                    }
                }
                if (this._xamlAnchorTop && ay > this._xamlAnchorRefY + 4.0f) {
                    int dT = EditorMath.RoundToInt(ay - this._xamlAnchorRefY);
                    if (dT >= 16 && (ay - this._xamlAnchorRefY) * zm >= 20.0f) {
                        float myT = this._xamlPanY + (this._xamlAnchorRefY + ay) * 0.5f * zm - 7.0f;
                        bool hitsTopPill = hasSelPill &&
                            (midXS + 15.0f > selPillX - 2.0f) && (midXS - 15.0f < selPillX + selPillW + 2.0f) &&
                            (myT + 14.0f > selPillY - 2.0f) && (myT < selPillY + 17.0f);
                        if (!hitsTopPill) {
                            dc.FillRoundedRect(midXS - 15.0f, myT, 30.0f, 14.0f, 2.5f, 2.5f, badgeBgS, -1);
                            dc.DrawText(EditorMath.IntToStr(dT), midXS - 15.0f, myT, 30.0f, 14.0f, "", 8.5f, lockColS, HorizontalAlignment.Center, VerticalAlignment.Center);
                        }
                    }
                }
                if (this._xamlAnchorBottom && (this._xamlAnchorRefY + this._xamlAnchorRefH) > (ay + ah + 4.0f)) {
                    float refB = this._xamlAnchorRefY + this._xamlAnchorRefH;
                    int dB = EditorMath.RoundToInt(refB - (ay + ah));
                    if (dB >= 16 && (refB - (ay + ah)) * zm >= 20.0f) {
                        float myB = this._xamlPanY + (ay + ah + refB) * 0.5f * zm - 7.0f;
                        dc.FillRoundedRect(midXS - 15.0f, myB, 30.0f, 14.0f, 2.5f, 2.5f, badgeBgS, -1);
                        dc.DrawText(EditorMath.IntToStr(dB), midXS - 15.0f, myB, 30.0f, 14.0f, "", 8.5f, lockColS, HorizontalAlignment.Center, VerticalAlignment.Center);
                    }
                }
            }

            // Screen-space Selected Element Header Pill (<Tag> W×H  or  LOCKED · <Tag> W×H)
            if (hasSelPill) {
                dc.FillRoundedRect(selPillX, selPillY, selPillW, 15.0f, 2.5f, 2.5f, pillAccent, -1);
                dc.DrawText(selHdrTxt, selPillX + 6.0f, selPillY, selPillW - 10.0f, 15.0f, "", 9.0f, whiteS, HorizontalAlignment.Left, VerticalAlignment.Center);
            }

            // Unsupported path geometry/mapping remains source-only.
            string editCue = this.IsXamlPathSourceEditOnly()
                ? this.LocText("XamlPathSourceEditOnly", "Edit Path.Data in XAML")
                : (this._xamlLayoutLockedCueActive ? this._xamlLayoutLockedCueText : "");
            if (editCue != null && editCue.Length > 0) {
                float cueW = Math.Clampf((float)editCue.Length * 7.0f + 16.0f, 150.0f, 320.0f);
                float cueX = Math.Clampf(sx0, rulerMin + 2.0f, Math.Maxf(rulerMin + 2.0f, cw - cueW - 4.0f));
                float cueY = Math.Clampf(sy0 + shS + 6.0f, rulerMin + 2.0f, Math.Maxf(rulerMin + 2.0f, ch - 22.0f));
                uint warnBorder = ParseUtil.PackArgb(220u, 210u, 153u, 34u);
                dc.FillRoundedRect(cueX, cueY, cueW, 17.0f, 3.0f, 3.0f, badgeBgS, -1);
                dc.StrokeRoundedRect(cueX, cueY, cueW, 17.0f, 3.0f, 3.0f, warnBorder, 1.0f);
                dc.DrawText(editCue, cueX + 6.0f, cueY, cueW - 10.0f, 17.0f, "", 9.0f, warnBorder, HorizontalAlignment.Left, VerticalAlignment.Center);
            }

            // Live Drag / Resize / Rotate / Pivot Floating Readout Badge (screen-space crisp)
            if (this._xamlDragActive || this._xamlRotateDragActive || this._xamlPivotDragActive) {
                string hudTxt = "";
                if (this._xamlRotateDragActive || this._xamlPivotDragActive) {
                    hudTxt = "↻ " + EditorMath.IntToStr(EditorMath.RoundToInt(this._xamlAdornerAngleDeg)) +
                             "°  ·  Origin (" + this.FloatToStr(this._xamlAdornerPivotX) + "," + this.FloatToStr(this._xamlAdornerPivotY) + ")";
                } else {
                    hudTxt = "X:" + EditorMath.IntToStr(EditorMath.RoundToInt(ax)) +
                             " Y:" + EditorMath.IntToStr(EditorMath.RoundToInt(ay)) +
                             "  ·  " + EditorMath.IntToStr(EditorMath.RoundToInt(aw)) +
                             "×" + EditorMath.IntToStr(EditorMath.RoundToInt(ah));
                }
                float hudW = 204.0f;
                float hudX = Math.Clampf(sx0, rulerMin + 2.0f, Math.Maxf(rulerMin + 2.0f, cw - hudW - 4.0f));
                float hudY = Math.Clampf(sy0 + shS + 8.0f, rulerMin + 2.0f, Math.Maxf(rulerMin + 2.0f, ch - 22.0f));
                dc.FillRoundedRect(hudX, hudY, hudW, 18.0f, 3.0f, 3.0f, badgeBgS, -1);
                dc.StrokeRoundedRect(hudX, hudY, hudW, 18.0f, 3.0f, 3.0f, pillAccent, 1.0f);
                dc.DrawText(hudTxt, hudX + 6.0f, hudY, hudW - 10.0f, 18.0f, "", 9.5f, ParseUtil.PackArgb(240u, 117u, 190u, 255u), HorizontalAlignment.Left, VerticalAlignment.Center);
            }
        }

        // 8. Screen-Space Top & Left Pixel Rulers + Adaptive Ticks + Live Cursor Crosshair Ticks
        if (this._xamlRulersOn) {
            uint rulerBg = ParseUtil.PackArgb(232u, 34u, 34u, 36u);
            uint rulerBorder = ParseUtil.PackArgb(208u, 51u, 51u, 55u);
            uint tickCol = ParseUtil.PackArgb(176u, 133u, 133u, 138u);
            uint curTickCol = ParseUtil.PackArgb(235u, 55u, 148u, 255u);
            float rThick = 14.0f;
            dc.FillRect(0.0f, 0.0f, cw, rThick, rulerBg, -1);
            dc.FillRect(0.0f, rThick, rThick, ch - rThick, rulerBg, -1);
            dc.DrawLine(0.0f, rThick, cw, rThick, rulerBorder, 1.0f);
            dc.DrawLine(rThick, 0.0f, rThick, ch, rulerBorder, 1.0f);
            dc.FillRect(0.0f, 0.0f, rThick, rThick, ParseUtil.PackArgb(245u, 37u, 37u, 38u), -1);
            dc.DrawText("px", 0.0f, 0.0f, rThick, rThick, "", 7.0f, tickCol, HorizontalAlignment.Center, VerticalAlignment.Center);

            float worldStep = zm >= 1.8f ? 50.0f : (zm < 0.65f ? 200.0f : 100.0f);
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
                if (sy >= rThick + 2.0f && sy <= ch - 4.0f) {
                    dc.DrawLine(rThick - 5.0f, sy, rThick, sy, tickCol, 1.0f);
                    dc.DrawText(EditorMath.IntToStr(EditorMath.RoundToInt(wy)), 0.0f, sy + 1.0f, rThick - 1.0f, 11.0f, "", 6.5f, tickCol, HorizontalAlignment.Center, VerticalAlignment.Top);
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
