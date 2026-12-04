module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    // Left-Top: Objects & Timeline (XAML Visual Tree + Template Parts Contract Banner)
    public DockPane _paneXamlObjects;
    public UIElement PaneRootXamlObjects;
    public TextBox _xamlObjectsSearchBox;
    public string _xamlObjectsFilter = "";
    public TextBlock _xamlObjectsSummaryText;
    public Button _btnXamlShowNonVisual;
    public Border _xamlTemplateContractCard;
    public StackPanel _xamlTemplateContractList;
    public string _xamlTemplateTargetType = "";
    public string[] _xamlTplPartNames;
    public string[] _xamlTplPartTypes;
    public bool[] _xamlTplPartPresent;
    public bool[] _xamlTplPartTypeOk;

    // Left-Bottom: States (VSM), Triggers & Resources
    public DockPane _paneXamlStates;
    public UIElement PaneRootXamlStates;
    public string _xamlLeftSubTab = "States";
    public Button _btnXamlTabStates;
    public Button _btnXamlTabTriggers;
    public Button _btnXamlTabResources;
    public StackPanel _xamlStatesBody;
    public StackPanel _xamlTriggersBody;
    public StackPanel _xamlResourcesBody;
    public Border _xamlVsmRecordFrame;
    public bool _xamlVsmRecording = false;
    public string _xamlActiveVsmGroup = "CommonStates";
    public string _xamlActiveVsmState = "Normal";
    public string _xamlVsmTransitionSec = "0.25s";
    internal bool _xamlVsmSnapInstant = false;
    public string _xamlNewVsmGroupDraft = "CommonStates";
    public string _xamlNewVsmStateDraft = "";
    public string[] _xamlStateGroups;
    public string[] _xamlStateNames;
    public string[] _xamlStateDurations;
    public string[] _xamlCollapsedVsmGroups;
    public string[] _xamlActiveVsmGroupsMap;
    public string[] _xamlActiveVsmStatesMap;

    // Real DOM Triggers State
    public int[] _xamlTrigIndices;
    public string[] _xamlTrigKinds;
    public string[] _xamlTrigConditions;
    public string[] _xamlTrigSetters;
    public bool _xamlNewTrigIsData = false;
    public bool _xamlNewTrigIsAction = false;
    public string _xamlNewTrigProp = "IsMouseOver";
    public string _xamlNewTrigMatch = "True";
    public string _xamlNewTrigSetterProp = "Opacity";
    public string _xamlNewTrigSetterVal = "0.90";
    public string _xamlNewTrigActionKind = "PlayStoryboard";
    public string _xamlNewTrigActionTarget = "Intro_Transition";

    // Resources 2.0 / Design Tokens State
    public string[] _xamlResKeys;
    public string[] _xamlResKinds;
    public string[] _xamlResValues;
    public string[] _xamlResScopes;
    public string[] _xamlResFiles;
    public int[] _xamlResLines;
    public int[] _xamlResUsageCounts;
    public ContextMenu _xamlResSwatchMenu;

    // Bottom: Interactive UI Storyboard & Easing Curve Editor
    public DockPane _paneXamlStoryboard;
    public UIElement PaneRootXamlStoryboard;
    public Grid _xamlSbBodyGrid;
    public Border _xamlSbEaseCard;
    public Button _btnSbCurveToggle;
    public bool _xamlSbCurveExpanded = false;
    public string _xamlSbName = "Normal_Transition";
    public TextBlock _xamlSbTitleText;
    public TextBlock _xamlSbTimeReadout;
    public TextBox _xamlSbKeyValBox;
    public bool _suppressSbKeyValBox = false;
    public StackPanel _xamlSbTracksPanel;
    public CustomDrawElement _xamlSbDopeCanvas;
    public CustomDrawElement _xamlSbEasingCanvas;
    public string _xamlSbEasingPreset = "CubicOut";
    public float _xamlSbPlayheadSec = 0.25f;
    public float _xamlSbDurationSec = 1.0f;
    public bool _xamlSbPlaying = false;
    public bool _xamlSbLooping = true;
    public Button _btnSbPlay;
    public Button _btnSbLoop;
    public Button _btnSbEaseLinear;
    public Button _btnSbEaseCubic;
    public Button _btnSbEaseInOut;
    public Button _btnSbEaseBack;
    public Button _btnSbEaseSpring;
    public Button _btnSbEaseDrop;
    internal TextBlock _xamlSbEaseHdrText;
    public ContextMenu _sbEaseMenu;
    public ContextMenu _vsmDurMenu;
    public ContextMenu _vsmGroupMenu;
    public ScrollViewer _xamlStatesScroll;
    public StackPanel _xamlStatesRootStack;
    public ContextMenu _trigKindMenu;
    public ContextMenu _trigPropMenu;
    public ContextMenu _trigMatchMenu;
    public ContextMenu _trigSetPropMenu;
    public ContextMenu _trigSetValMenu;
    public ContextMenu _trigActionKindMenu;
    public ContextMenu _trigActionTargetMenu;

    // Interactive Multi-Keyframe Storyboard Track Model
    public string[] _sbTrackTargets;
    public string[] _sbTrackProps;
    public string[] _sbTrackKinds;
    public string[] _sbTrackKeysSpecs;
    public string[] _sbTrackSplineSpecs;
    public float[] _sbTrackStarts;
    public float[] _sbTrackEnds;
    public float[] _sbTrackFroms;
    public float[] _sbTrackTos;
    public bool _sbHasDomTracks = false;
    public int _sbSelectedTrackIdx = 0;
    public int _sbSelectedKeyIdx = 1;
    public bool _sbSelectedKeyIsEnd = true;
    public bool _sbScrubDragging = false;
    public bool _sbKeyDragging = false;
    public bool _xamlSbScrubPreviewActive = false;
    public int _sbEaseDragHandle = 0; // 0=none, 1=P1, 2=P2
    public float _sbBezX1 = 0.22f;
    public float _sbBezY1 = 1.00f;
    public float _sbBezX2 = 0.36f;
    public float _sbBezY2 = 1.00f;

    public Grid BuildXamlObjectsPane() {
        var self = this;
        this._xamlObjectsFilter = "";
        this._xamlTemplateTargetType = "";
        this._xamlTplPartNames = new string[0];
        this._xamlTplPartTypes = new string[0];
        this._xamlTplPartPresent = new bool[0];
        this._xamlTplPartTypeOk = new bool[0];

        var host = new Grid();
        host.SetRowDefinitions("34,30,Auto,*");

        var bar = this.MakeStandardToolBar();
        UIElement.SetGridRow(bar, 0);

        var btnAddCtrl = this.MakeIconDropdownButton("add", this.BpLoc("BtnHierAddShort", "Add", "添加"), "Insert Child Control (Shift+A)", "Theme.BgInput", "Theme.AccentHover", "Theme.TextPrimary");
        btnAddCtrl.Height = 22.0f;
        btnAddCtrl.Padding = new Thickness(7.0f, 0.0f, 6.0f, 0.0f);
        this.MarkButtonLocalChrome(btnAddCtrl);
        btnAddCtrl.Click += (object s, RoutedEventArgs e) => { self.OpenXamlQuickInsertPopupAt(btnAddCtrl, "Bottom"); };

        var btnWrapGrid = this.MakeCompactIconButton("layout_grid", "Wrap Selected in <Grid> (Ctrl+G)", "Theme.Transparent", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(btnWrapGrid);
        btnWrapGrid.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "Grid"));
        };

        var btnDup = this.MakeCompactIconButton("duplicate", "Duplicate Selected Element (Ctrl+D)", "Theme.Transparent", "Theme.TextSecondary", "xaml_duplicate_selected");
        var btnDelElem = this.MakeCompactIconButton("trash", "Delete Selected XAML Element (Del)", "Theme.Transparent", "Theme.Danger", "xaml_delete_selected");

        this._btnXamlShowNonVisual = this.MakeCompactIconButton("code_dom", "Show/Hide Non-Visual XAML Nodes (<Resources>, <RowDefinition>, <Storyboard>)", "Theme.Transparent", "Theme.TextMuted", "");
        this.MarkButtonLocalChrome(this._btnXamlShowNonVisual);
        this._btnXamlShowNonVisual.Click += (object s, RoutedEventArgs e) => {
            self._xamlShowNonVisualNodes = !self._xamlShowNonVisualNodes;
            self.ApplyFlatIconToggleVisualWithColor(self._btnXamlShowNonVisual, "code_dom", self._xamlShowNonVisualNodes, "Theme.AccentHover", "Theme.TextMuted", 12.0f);
            self.HostCommitXamlDomTree();
        };

        this._xamlObjectsSummaryText = new TextBlock("0 elems");
        this._xamlObjectsSummaryText.FontSize = 11.0f;
        this._xamlObjectsSummaryText.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this.BindThemeForeground(this._xamlObjectsSummaryText, "Theme.TextMuted");
        this._xamlObjectsSummaryText.VerticalAlignment = VerticalAlignment.Center;
        this._xamlObjectsSummaryText.Margin = new Thickness(6.0f, 0.0f, 2.0f, 0.0f);

        bar.AddItem(btnAddCtrl);
        bar.AddItem(this.MakeToolbarSeparator());
        bar.AddItem(btnWrapGrid);
        bar.AddItem(btnDup);
        bar.AddItem(btnDelElem);
        bar.AddItem(this._btnXamlShowNonVisual);
        bar.AddItem(this._xamlObjectsSummaryText);

        this._xamlObjectsSearchBox = new TextBox();
        Border xamlSearchWrap = this.WrapStudioSearchBox(
            this._xamlObjectsSearchBox,
            this.LocText("XamlFilterObjectsHint", "Filter Objects & Timeline..."));
        xamlSearchWrap.Margin = new Thickness(6.0f, 3.0f, 6.0f, 2.0f);
        this._xamlObjectsSearchBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Escape && self._xamlObjectsSearchBox.Text != null && self._xamlObjectsSearchBox.Text.Length > 0) {
                self._xamlObjectsSearchBox.Text = "";
                ke.Handled = true;
            }
        };
        UIElement.SetGridRow(xamlSearchWrap, 1);
        this._xamlObjectsSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._xamlObjectsFilter = self._xamlObjectsSearchBox.Text == null ? "" : self._xamlObjectsSearchBox.Text.Trim().ToLower();
            self.HostCommitXamlDomTree();
        };

        // Template Parts Contract banner (auto-shown when inspecting/editing a ControlTemplate)
        this._xamlTemplateContractCard = new Border();
        this.BindThemeBackground(this._xamlTemplateContractCard, "Theme.BgSurface");
        this.BindThemeBorder(this._xamlTemplateContractCard, "Theme.Warning");
        this._xamlTemplateContractCard.BorderThickness = new Thickness(1.0f);
        this._xamlTemplateContractCard.CornerRadius = new CornerRadius(5.0f);
        this._xamlTemplateContractCard.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        this._xamlTemplateContractCard.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        this._xamlTemplateContractCard.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this._xamlTemplateContractCard, 2);
        this._xamlTemplateContractList = new StackPanel();
        this._xamlTemplateContractList.Orientation = Orientation.Vertical;
        this._xamlTemplateContractList.Spacing = 3.0f;
        this._xamlTemplateContractCard.Child = this._xamlTemplateContractList;

        if (this.XamlDomTree == null) {
            this.XamlDomTree = new TreeView();
        }
        this.XamlDomTree.Focusable = true;
        this.XamlDomTree.Margin = new Thickness(2.0f, 0.0f, 2.0f, 2.0f);
        this.XamlDomTree.Padding = new Thickness(2.0f, 2.0f, 2.0f, 4.0f);
        UIElement.SetGridRow(this.XamlDomTree, 3);
        this.XamlDomTree.KeyDown += (object s, KeyEventArgs ke) => {
            bool ctrl = KeyModifiers.Has(ke.Modifiers, KeyModifiers.Ctrl());
            if (ke.Key == KeyCode.F2) {
                self.BeginXamlElementRenameSelected();
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Delete) {
                self.DispatchCommand("xaml_delete_selected", "");
                ke.Handled = true;
            } else if (ctrl && ke.Key == KeyCode.D) {
                self.DispatchCommand("xaml_duplicate_selected", "");
                ke.Handled = true;
            }
        };

        host.AddChild(bar);
        host.AddChild(xamlSearchWrap);
        host.AddChild(this._xamlTemplateContractCard);
        host.AddChild(this.XamlDomTree);
        return host;
    }

    // ========================================================================
    // Template Parts Contract Validator (PART_*)
    // ========================================================================
    public void HostClearXamlTemplateParts() {
        this._xamlTemplateTargetType = "";
        this._xamlTplPartNames = new string[0];
        this._xamlTplPartTypes = new string[0];
        this._xamlTplPartPresent = new bool[0];
        this._xamlTplPartTypeOk = new bool[0];
        if (this._xamlTemplateContractList != null) {
            this.ClearPanelChildrenSafely(this._xamlTemplateContractList);
        }
        if (this._xamlTemplateContractCard != null) {
            this._xamlTemplateContractCard.Visibility = Visibility.Collapsed;
        }
    }

    public void HostAddXamlTemplatePart(string partName, string expectedType, bool present, bool typeOk) {
        if (this._xamlTplPartNames == null) {
            this._xamlTplPartNames = new string[0];
            this._xamlTplPartTypes = new string[0];
            this._xamlTplPartPresent = new bool[0];
            this._xamlTplPartTypeOk = new bool[0];
        }
        this._xamlTplPartNames.Push(partName == null ? "" : partName);
        this._xamlTplPartTypes.Push(expectedType == null ? "UIElement" : expectedType);
        this._xamlTplPartPresent.Push(present);
        this._xamlTplPartTypeOk.Push(typeOk);
    }

    public void HostCommitXamlTemplateParts(string targetControlType) {
        this._xamlTemplateTargetType = targetControlType == null ? "" : targetControlType;
        if (this._xamlTemplateContractCard == null || this._xamlTemplateContractList == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlTemplateContractList);

        if (this._xamlTplPartNames == null || this._xamlTplPartNames.Length == 0) {
            this._xamlTemplateContractCard.Visibility = Visibility.Collapsed;
            return;
        }

        var self = this;
        bool allHealthy = true;
        for (int i = 0; i < this._xamlTplPartNames.Length; i += 1) {
            if (!this._xamlTplPartPresent[i] || !this._xamlTplPartTypeOk[i]) {
                allHealthy = false;
                break;
            }
        }
        this.BindThemeBorder(this._xamlTemplateContractCard, allHealthy ? "Theme.Success" : "Theme.Warning");

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        string ctrlLbl = this._xamlTemplateTargetType.Length > 0 ? ("<" + this._xamlTemplateTargetType + ">") : "ControlTemplate";
        var hdrTb = new TextBlock("Template Contract · " + ctrlLbl);
        hdrTb.FontSize = 12.0f;
        hdrTb.FontWeight = "Bold";
        this.BindThemeForeground(hdrTb, allHealthy ? "Theme.Success" : "Theme.Warning");
        hdrTb.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(hdrTb, 0);

        var btnExitScope = this.MakeTinyButton("Exit", "Exit Template Isolation Scope", "Theme.BgInput", "Theme.AccentHover", "");
        btnExitScope.Height = 22.0f;
        this.SetIconChipContent(btnExitScope, "exit_iso", "Exit", "Theme.AccentHover", "Theme.AccentHover", 11.5f);
        this.MarkButtonLocalChrome(btnExitScope);
        btnExitScope.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_exit_template_scope", "");
        };
        UIElement.SetGridColumn(btnExitScope, 1);

        hdrRow.AddChild(hdrTb);
        hdrRow.AddChild(btnExitScope);
        this._xamlTemplateContractList.AddChild(hdrRow);

        for (int pi = 0; pi < this._xamlTplPartNames.Length; pi += 1) {
            string pName = this._xamlTplPartNames[pi];
            string pType = this._xamlTplPartTypes[pi];
            bool present = this._xamlTplPartPresent[pi];
            bool typeOk = this._xamlTplPartTypeOk[pi];
            string capPart = pName;
            string capType = pType;

            var pRow = new Grid();
            pRow.SetColumnDefinitions("*,Auto");
            pRow.ColumnSpacing = 4.0f;

            string statusTxt = "";
            string statusIcon = "check";
            string fgKey = "Theme.Success";
            if (present && typeOk) {
                statusTxt = pName + " (" + pType + ")";
                statusIcon = "check";
                fgKey = "Theme.Success";
            } else if (present && !typeOk) {
                statusTxt = "Type mismatch " + pName + " (expect " + pType + ")";
                statusIcon = "warning";
                fgKey = "Theme.Warning";
            } else {
                statusTxt = "Missing " + pName + " (" + pType + ")";
                statusIcon = "warning";
                fgKey = "Theme.Warning";
            }

            var pFlow = new StackPanel();
            pFlow.Orientation = Orientation.Horizontal;
            pFlow.Spacing = 5.0f;
            pFlow.VerticalAlignment = VerticalAlignment.Center;
            pFlow.AddChild(this.MakeVectorIcon(statusIcon, 12.0f, fgKey));

            var pTb = new TextBlock(statusTxt);
            pTb.FontSize = 11.5f;
            pTb.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
            pTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(pTb, fgKey);
            pFlow.AddChild(pTb);
            UIElement.SetGridColumn(pFlow, 0);
            pRow.AddChild(pFlow);

            if (!present || !typeOk) {
                var btnFix = this.MakeTinyButton("Fix", "Synthesize Missing " + pName + " (<" + pType + ">)", "Theme.AccentSubtle", "Theme.AccentHover", "");
                btnFix.Height = 22.0f;
                this.SetIconChipContent(btnFix, "wrench", "Fix", "Theme.AccentHover", "Theme.AccentHover", 11.5f);
                this.MarkButtonLocalChrome(btnFix);
                btnFix.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("textPayload", capPart) +
                                 self.EncodePayloadPair("extra.expectedType", capType);
                    self.DispatchCommand("xaml_fix_missing_template_part", enc);
                };
                UIElement.SetGridColumn(btnFix, 1);
                pRow.AddChild(btnFix);
            }

            this._xamlTemplateContractList.AddChild(pRow);
        }

        this._xamlTemplateContractCard.Visibility = Visibility.Visible;
    }

    // ========================================================================
    // States (VSM), Triggers & Resources Pane
    // ========================================================================
    public Grid BuildXamlStatesPane() {
        var self = this;
        this._xamlLeftSubTab = "States";
        this._xamlVsmRecording = false;
        this._xamlActiveVsmGroup = "CommonStates";
        this._xamlActiveVsmState = "Normal";
        this._xamlVsmTransitionSec = "0.25s";
        this._xamlNewVsmGroupDraft = "CommonStates";
        this._xamlNewVsmStateDraft = "";
        this._xamlStateGroups = new string[0];
        this._xamlStateNames = new string[0];
        this._xamlStateDurations = new string[0];
        this._xamlCollapsedVsmGroups = new string[0];
        this._xamlActiveVsmGroupsMap = new string[0];
        this._xamlActiveVsmStatesMap = new string[0];

        this._xamlTrigIndices = new int[0];
        this._xamlTrigKinds = new string[0];
        this._xamlTrigConditions = new string[0];
        this._xamlTrigSetters = new string[0];
        this._xamlNewTrigIsData = false;
        this._xamlNewTrigIsAction = false;
        this._xamlNewTrigProp = "IsMouseOver";
        this._xamlNewTrigMatch = "True";
        this._xamlNewTrigSetterProp = "Opacity";
        this._xamlNewTrigSetterVal = "0.90";
        this._xamlNewTrigActionKind = "PlayStoryboard";
        this._xamlNewTrigActionTarget = "Intro_Transition";

        this._xamlResKeys = new string[0];
        this._xamlResKinds = new string[0];
        this._xamlResValues = new string[0];
        this._xamlResScopes = new string[0];
        this._xamlResFiles = new string[0];
        this._xamlResLines = new int[0];
        this._xamlResUsageCounts = new int[0];

        var host = new Grid();
        host.SetRowDefinitions("30,*");

        var tabBar = this.MakeStandardToolBar();
        UIElement.SetGridRow(tabBar, 0);

        this._btnXamlTabStates = this.MakeTinyButton("Visual States (VSM)", "Visual State Manager Groups & Recording", "Theme.Transparent", "Theme.TextPrimary", "");
        this._btnXamlTabStates.Height = 24.0f;
        this._btnXamlTabStates.FontSize = 12.0f;
        this._btnXamlTabStates.CornerRadius = new CornerRadius(0.0f);
        this._btnXamlTabStates.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 2.0f);
        this.BindThemeBorder(this._btnXamlTabStates, "Theme.Accent");
        this.MarkButtonLocalChrome(this._btnXamlTabStates);
        this._btnXamlTabStates.Click += (object s, RoutedEventArgs e) => { self.SelectXamlLeftSubTab("States"); };

        this._btnXamlTabTriggers = this.MakeTinyButton("Triggers", "WPF Property & Data Triggers", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnXamlTabTriggers.Height = 24.0f;
        this._btnXamlTabTriggers.FontSize = 12.0f;
        this._btnXamlTabTriggers.CornerRadius = new CornerRadius(0.0f);
        this._btnXamlTabTriggers.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 2.0f);
        this.BindThemeBorder(this._btnXamlTabTriggers, "Theme.Transparent");
        this.MarkButtonLocalChrome(this._btnXamlTabTriggers);
        this._btnXamlTabTriggers.Click += (object s, RoutedEventArgs e) => { self.SelectXamlLeftSubTab("Triggers"); };

        tabBar.AddItem(this._btnXamlTabStates);
        tabBar.AddItem(this._btnXamlTabTriggers);

        this._xamlVsmRecordFrame = new Border();
        this.BindThemeBackground(this._xamlVsmRecordFrame, "Theme.BgPanel");
        this.BindThemeBorder(this._xamlVsmRecordFrame, "Theme.BorderSubtle");
        this._xamlVsmRecordFrame.BorderThickness = new Thickness(0.0f);
        UIElement.SetGridRow(this._xamlVsmRecordFrame, 1);

        var scroll = new ScrollViewer();
        scroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._xamlStatesScroll = scroll;
        var rootStack = new StackPanel();
        rootStack.Orientation = Orientation.Vertical;
        rootStack.HorizontalAlignment = HorizontalAlignment.Left;
        rootStack.ClipToBounds = true;
        rootStack.Margin = new Thickness(6.0f, 6.0f, 8.0f, 8.0f);
        rootStack.Width = 294.0f;
        rootStack.Spacing = 4.0f;
        this._xamlStatesRootStack = rootStack;
        scroll.SizeChanged += (object s, SizeChangedEventArgs e) => {
            if (e != null && e.WidthChanged && self._xamlStatesScroll != null) {
                float sw = self._xamlStatesScroll.ActualWidth > 40.0f
                    ? self._xamlStatesScroll.ActualWidth
                    : self._xamlStatesScroll.ScreenBoundsWidth;
                if (sw > 40.0f) {
                    self.SyncXamlStatesScrollContentWidth(sw);
                }
            }
        };

        this._xamlStatesBody = new StackPanel();
        this._xamlStatesBody.Orientation = Orientation.Vertical;
        this._xamlStatesBody.Spacing = 4.0f;

        this._xamlTriggersBody = new StackPanel();
        this._xamlTriggersBody.Orientation = Orientation.Vertical;
        this._xamlTriggersBody.Spacing = 4.0f;
        this._xamlTriggersBody.Visibility = Visibility.Collapsed;

        this._xamlResourcesBody = new StackPanel();
        this._xamlResourcesBody.Orientation = Orientation.Vertical;
        this._xamlResourcesBody.Spacing = 4.0f;
        this._xamlResourcesBody.Visibility = Visibility.Collapsed;

        rootStack.AddChild(this._xamlStatesBody);
        rootStack.AddChild(this._xamlTriggersBody);
        rootStack.AddChild(this._xamlResourcesBody);
        scroll.Content = rootStack;
        scroll.ApplyTemplate();
        this.HookAutoHideScrollViewer(scroll);
        this._xamlVsmRecordFrame.Child = scroll;

        host.AddChild(tabBar);
        host.AddChild(this._xamlVsmRecordFrame);
        this.RebuildXamlStatesAndResourcesUi();
        return host;
    }

    public void SyncXamlStatesScrollBarAutoHide() {
        if (this._xamlStatesScroll == null) { return; }
        this.HookAutoHideScrollViewer(this._xamlStatesScroll);
        int found = this.SetScrollViewerBarsOpacity(
            this._xamlStatesScroll,
            this._xamlStatesScroll.IsMouseOver ? 1.0f : 0.0f,
            false);
        if (found == 0) {
            if (this._pendingScrollBarInit == null) {
                this._pendingScrollBarInit = new ScrollViewer[0];
            }
            this._pendingScrollBarInit.Push(this._xamlStatesScroll);
            this._autoHideScrollNeedsRescan = true;
        }
    }

    public void SyncXamlStatesScrollContentWidth(float scrollW) {
        this.SyncXamlStatesScrollBarAutoHide();
        if (this._xamlStatesRootStack == null || scrollW <= 40.0f) { return; }
        // Match Inspector inner content spacing (6px left + 8px right = 14px) with hover auto-hiding ScrollBar
        float nextW = Math.Maxf(120.0f, scrollW - 14.0f);
        if (Math.Absf(this._xamlStatesRootStack.Width - nextW) > 0.5f) {
            this._xamlStatesRootStack.Width = nextW;
        }
    }

    public void SelectXamlLeftSubTab(string tab) {
        if (tab == "Resources") {
            this.SetProjectBrowserMode("resources");
            if (this.MainDock != null) { this.MainDock.ActivatePane("project"); }
            return;
        }
        this._xamlLeftSubTab = (tab == "Triggers") ? "Triggers" : "States";
        bool isSt = (this._xamlLeftSubTab == "States");
        bool isTr = (this._xamlLeftSubTab == "Triggers");
        if (this._btnXamlTabStates != null) {
            this.BindThemeBackground(this._btnXamlTabStates, "Theme.Transparent");
            this.BindThemeBorder(this._btnXamlTabStates, isSt ? "Theme.Accent" : "Theme.Transparent");
            this.BindThemeForeground(this._btnXamlTabStates, isSt ? "Theme.TextPrimary" : "Theme.TextMuted");
        }
        if (this._btnXamlTabTriggers != null) {
            this.BindThemeBackground(this._btnXamlTabTriggers, "Theme.Transparent");
            this.BindThemeBorder(this._btnXamlTabTriggers, isTr ? "Theme.Accent" : "Theme.Transparent");
            this.BindThemeForeground(this._btnXamlTabTriggers, isTr ? "Theme.TextPrimary" : "Theme.TextMuted");
        }
        if (this._xamlStatesBody != null) { this._xamlStatesBody.Visibility = isSt ? Visibility.Visible : Visibility.Collapsed; }
        if (this._xamlTriggersBody != null) { this._xamlTriggersBody.Visibility = isTr ? Visibility.Visible : Visibility.Collapsed; }
        if (this._xamlStatesScroll != null) {
            float sw = this._xamlStatesScroll.ActualWidth > 40.0f
                ? this._xamlStatesScroll.ActualWidth
                : this._xamlStatesScroll.ScreenBoundsWidth;
            if (sw > 40.0f) {
                this.SyncXamlStatesScrollContentWidth(sw);
            } else {
                this.SyncXamlStatesScrollBarAutoHide();
            }
            this._xamlStatesScroll.ScrollToVerticalOffset(0.0f);
        }
    }

    public void HostClearXamlResources() {
        this._xamlResKeys = new string[0];
        this._xamlResKinds = new string[0];
        this._xamlResValues = new string[0];
        this._xamlResScopes = new string[0];
        this._xamlResFiles = new string[0];
        this._xamlResLines = new int[0];
        this._xamlResUsageCounts = new int[0];
    }

    public void HostSetXamlResourceUsageCounts(string countsCsv) {
        this._xamlResUsageCounts = new int[0];
        if (countsCsv == null || countsCsv.Length == 0) { return; }
        string[] parts = countsCsv.Split(",");
        for (int i = 0; i < parts.Length; i += 1) {
            string tok = parts[i].Trim();
            this._xamlResUsageCounts.Push(tok.Length > 0 ? EditorMath.RoundToInt(ParseUtil.ParseFloat(tok, 0.0f)) : 0);
        }
    }

    public bool IsColorOrBrushResourceItem(string resKind, string resVal) {
        string k = resKind == null ? "" : resKind;
        string v = resVal == null ? "" : resVal.Trim();
        if (v.StartsWith("#")) { return true; }
        return k == "Color" || k == "SolidColorBrush" || k == "LinearGradientBrush" || k == "RadialGradientBrush" || k == "Brush";
    }

    public void ApplyXamlResourceTokenToSelected(string resKey, string resKind) {
        if (resKey == null || resKey.Length == 0 || this._xamlCtxSelectedId < 0) { return; }
        string k = resKind == null ? "" : resKind;
        if (k == "Style") {
            this.CommitXamlAttrEdit(this._xamlCtxSelectedId, "Style", "{StaticResource " + resKey + "}");
            return;
        }
        if (k == "ControlTemplate") {
            this.CommitXamlAttrEdit(this._xamlCtxSelectedId, "Template", "{StaticResource " + resKey + "}");
            return;
        }
        if (k == "DataTemplate") {
            this.CommitXamlAttrEdit(this._xamlCtxSelectedId, "ItemTemplate", "{StaticResource " + resKey + "}");
            return;
        }
        string bProp = (this._xamlInspBrushTarget != null && this._xamlInspBrushTarget.Length > 0) ? this._xamlInspBrushTarget : "Background";
        this.CommitXamlAttrEdit(this._xamlCtxSelectedId, bProp, "{DynamicResource " + resKey + "}");
    }

    public void OpenResourceTokenColorMenu(UIElement anchor, string resKey, string curVal) {
        if (anchor == null || resKey == null || resKey.Length == 0) { return; }
        var self = this;
        if (this._xamlResSwatchMenu != null && this._xamlResSwatchMenu.IsOpen &&
            this.IsSameElement(this._xamlResSwatchMenu.PlacementTarget, anchor)) {
            this._xamlResSwatchMenu.IsOpen = false;
            return;
        }
        if (this._xamlResSwatchMenu != null) {
            this._xamlResSwatchMenu.IsOpen = false;
            this._xamlResSwatchMenu.DisposeSubtree();
            this._xamlResSwatchMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        string[] lbls = new string[8];
        string[] hexes = new string[8];
        lbls[0] = "Token · Cobalt Accent (#FF2563EB)"; hexes[0] = "#FF2563EB";
        lbls[1] = "Token · Sky Highlight (#FF38BDF8)"; hexes[1] = "#FF38BDF8";
        lbls[2] = "Token · Emerald Ready (#FF22C55E)"; hexes[2] = "#FF22C55E";
        lbls[3] = "Token · Amber Caution (#FFF59E0B)"; hexes[3] = "#FFF59E0B";
        lbls[4] = "Token · Crimson Alert (#FFEF4444)"; hexes[4] = "#FFEF4444";
        lbls[5] = "Token · Violet Arcane (#FFA855F7)"; hexes[5] = "#FFA855F7";
        lbls[6] = "Token · Slate Surface (#FF1E293B)"; hexes[6] = "#FF1E293B";
        lbls[7] = "Token · Crisp White (#FFFFFFFF)"; hexes[7] = "#FFFFFFFF";
        string capKey = resKey;
        for (int ci = 0; ci < 8; ci += 1) {
            string capHex = hexes[ci];
            var mi = new MenuItem(lbls[ci]);
            mi.Click += (object s2, RoutedEventArgs e2) => {
                string enc = self.EncodePayloadPair("propPath", capKey) +
                             self.EncodePayloadPair("extra.resourceKey", capKey) +
                             self.EncodePayloadPair("textPayload", capHex);
                self.DispatchCommand("xaml_update_resource_token", enc);
            };
            cm.AddItem(mi);
        }
        this._xamlResSwatchMenu = cm;
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    public bool IsVsmGroupCollapsed(string grp) {
        if (grp == null || this._xamlCollapsedVsmGroups == null) { return false; }
        for (int i = 0; i < this._xamlCollapsedVsmGroups.Length; i += 1) {
            if (this._xamlCollapsedVsmGroups[i] == grp) { return true; }
        }
        return false;
    }

    public void ToggleVsmGroupCollapsed(string grp) {
        if (grp == null || grp.Length == 0) { return; }
        if (this._xamlCollapsedVsmGroups == null) { this._xamlCollapsedVsmGroups = new string[0]; }
        var next = new string[0];
        bool removed = false;
        for (int i = 0; i < this._xamlCollapsedVsmGroups.Length; i += 1) {
            if (this._xamlCollapsedVsmGroups[i] == grp) {
                removed = true;
                continue;
            }
            next.Push(this._xamlCollapsedVsmGroups[i]);
        }
        if (!removed) { next.Push(grp); }
        this._xamlCollapsedVsmGroups = next;
    }

    public string GetActiveVsmStateForGroup(string grp) {
        if (grp == null || this._xamlActiveVsmGroupsMap == null || this._xamlActiveVsmStatesMap == null) { return ""; }
        for (int i = 0; i < this._xamlActiveVsmGroupsMap.Length && i < this._xamlActiveVsmStatesMap.Length; i += 1) {
            if (this._xamlActiveVsmGroupsMap[i] == grp) {
                return this._xamlActiveVsmStatesMap[i];
            }
        }
        return "";
    }

    public void SetActiveVsmStateForGroup(string grp, string st) {
        if (grp == null || grp.Length == 0) { return; }
        if (this._xamlActiveVsmGroupsMap == null || this._xamlActiveVsmStatesMap == null) {
            this._xamlActiveVsmGroupsMap = new string[0];
            this._xamlActiveVsmStatesMap = new string[0];
        }
        for (int i = 0; i < this._xamlActiveVsmGroupsMap.Length && i < this._xamlActiveVsmStatesMap.Length; i += 1) {
            if (this._xamlActiveVsmGroupsMap[i] == grp) {
                this._xamlActiveVsmStatesMap[i] = st == null ? "" : st;
                return;
            }
        }
        this._xamlActiveVsmGroupsMap.Push(grp);
        this._xamlActiveVsmStatesMap.Push(st == null ? "" : st);
    }

    public void ClearAllActiveVsmGroupStates() {
        this._xamlActiveVsmGroupsMap = new string[0];
        this._xamlActiveVsmStatesMap = new string[0];
    }

    public void HostAddXamlResourceItem(string resKey, string resKind, string previewVal) {
        this.HostAddXamlResourceItemEx(resKey, resKind, previewVal, "Local", "", 1);
    }

    public void HostAddXamlResourceItemEx(
        string resKey, string resKind, string previewVal, string sourceScope, string sourceFile, int line1) {
        if (this._xamlResKeys == null) {
            this.HostClearXamlResources();
        }
        this._xamlResKeys.Push(resKey == null ? "" : resKey);
        this._xamlResKinds.Push(resKind == null ? "Resource" : resKind);
        this._xamlResValues.Push(previewVal == null ? "" : previewVal);
        this._xamlResScopes.Push((sourceScope == null || sourceScope.Length == 0) ? "Local" : sourceScope);
        this._xamlResFiles.Push(sourceFile == null ? "" : sourceFile);
        this._xamlResLines.Push(line1 > 0 ? line1 : 1);
    }

    public void HostClearXamlTriggers() {
        this._xamlTrigIndices = new int[0];
        this._xamlTrigKinds = new string[0];
        this._xamlTrigConditions = new string[0];
        this._xamlTrigSetters = new string[0];
    }

    public void HostAddXamlTriggerItem(int triggerIdx, string kind, string conditionText, string settersSummary) {
        if (this._xamlTrigIndices == null) {
            this.HostClearXamlTriggers();
        }
        this._xamlTrigIndices.Push(triggerIdx);
        this._xamlTrigKinds.Push((kind == null || kind.Length == 0) ? "Trigger" : kind);
        this._xamlTrigConditions.Push(conditionText == null ? "" : conditionText);
        this._xamlTrigSetters.Push(settersSummary == null ? "" : settersSummary);
    }

    public void HostCommitXamlTriggers() {
        this.RebuildXamlTriggersUi();
    }

    public void HostClearXamlStates() {
        this._xamlStateGroups = new string[0];
        this._xamlStateNames = new string[0];
        this._xamlStateDurations = new string[0];
    }

    public void HostAddXamlStateItem(string groupName, string stateName, string durationStr) {
        if (this._xamlStateGroups == null) {
            this.HostClearXamlStates();
        }
        this._xamlStateGroups.Push(groupName == null ? "CommonStates" : groupName);
        this._xamlStateNames.Push(stateName == null ? "Normal" : stateName);
        this._xamlStateDurations.Push(durationStr == null ? "0.25s" : durationStr);
    }

    public void HostClearXamlStoryboardDomTracks() {
        if (this._sbTrackTargets == null) {
            this.InitDefaultStoryboardTracks();
        }
        if (this._sbHasDomTracks) {
            this._sbTrackTargets = new string[0];
            this._sbTrackProps = new string[0];
            this._sbTrackKinds = new string[0];
            this._sbTrackKeysSpecs = new string[0];
            this._sbTrackSplineSpecs = new string[0];
            this._sbTrackStarts = new float[0];
            this._sbTrackEnds = new float[0];
            this._sbTrackFroms = new float[0];
            this._sbTrackTos = new float[0];
            this._sbHasDomTracks = false;
        }
    }

    public float ParseXamlDurationSeconds(string durStr, float fallbackSec) {
        if (durStr == null || durStr.Length == 0) { return fallbackSec; }
        string s = durStr.Trim();
        if (s.EndsWith("s")) { s = s.Substring(0, s.Length - 1); }
        int lastColon = -1;
        for (int i = 0; i < s.Length; i += 1) {
            if (s.Substring(i, 1) == ":") { lastColon = i; }
        }
        if (lastColon >= 0 && lastColon + 1 < s.Length) {
            s = s.Substring(lastColon + 1);
        }
        return Math.Clampf(ParseUtil.ParseFloat(s, fallbackSec), 0.0f, 30.0f);
    }

    public void HostAddXamlStoryboardDomTrack(
        string sbName, string targetName, string targetProp, string fromStr, string toStr, string durStr) {
        float endSec = Math.Maxf(0.05f, this.ParseXamlDurationSeconds(durStr, 0.35f));
        string fClean = (fromStr == null || fromStr.Length == 0) ? "0.00" : fromStr.Trim();
        string tClean = (toStr == null || toStr.Length == 0) ? "1.00" : toStr.Trim();
        string kind = "Double";
        if (fClean.StartsWith("#") || tClean.StartsWith("#") || (targetProp != null && targetProp.EndsWith(".Color"))) {
            kind = "Color";
        } else if (targetProp == "Visibility" || fClean == "Visible" || fClean == "Collapsed" || fClean == "Hidden") {
            kind = "Discrete";
        }
        string kSpec = "0.00:" + fClean + "," + this.FormatFixed2(endSec) + ":" + tClean;
        this.HostAddXamlStoryboardTrackEx(sbName, targetName, targetProp, kind, 2, kSpec, "0.22,1.00,0.36,1.00");
    }

    public void HostAddXamlStoryboardTrackEx(
        string sbName,
        string targetName,
        string targetProp,
        string trackKind,
        int keyCount,
        string keysSpec,
        string splineSpec) {
        if (!this._sbHasDomTracks) {
            this._sbTrackTargets = new string[0];
            this._sbTrackProps = new string[0];
            this._sbTrackKinds = new string[0];
            this._sbTrackKeysSpecs = new string[0];
            this._sbTrackSplineSpecs = new string[0];
            this._sbTrackStarts = new float[0];
            this._sbTrackEnds = new float[0];
            this._sbTrackFroms = new float[0];
            this._sbTrackTos = new float[0];
            this._sbHasDomTracks = true;
        }
        if (sbName != null && sbName.Length > 0) {
            this._xamlSbName = sbName;
            this.SyncStoryboardTitleVisual();
        }
        string kind = (trackKind == null || trackKind.Length == 0) ? "Double" : trackKind;
        string prop = (targetProp == null || targetProp.Length == 0) ? "Opacity" : targetProp;
        string sp = (splineSpec == null || splineSpec.Length == 0) ? "0.22,1.00,0.36,1.00" : splineSpec;

        float[] kTimes = new float[0];
        string[] kVals = new string[0];
        this.ParseTrackKeys(keysSpec, kind, ref kTimes, ref kVals);
        string normKeys = this.EncodeTrackKeys(kTimes, kVals);

        float startSec = kTimes.Length > 0 ? kTimes[0] : 0.0f;
        float endSec = kTimes.Length > 0 ? kTimes[kTimes.Length - 1] : 0.35f;
        float fromNum = kVals.Length > 0 ? ParseUtil.ParseFloat(kVals[0], 0.0f) : 0.0f;
        float toNum = kVals.Length > 0 ? ParseUtil.ParseFloat(kVals[kVals.Length - 1], 1.0f) : 1.0f;

        this._sbTrackTargets.Push(targetName == null ? "" : targetName);
        this._sbTrackProps.Push(prop);
        this._sbTrackKinds.Push(kind);
        this._sbTrackKeysSpecs.Push(normKeys);
        this._sbTrackSplineSpecs.Push(sp);
        this._sbTrackStarts.Push(startSec);
        this._sbTrackEnds.Push(endSec);
        this._sbTrackFroms.Push(fromNum);
        this._sbTrackTos.Push(toNum);

        if (endSec > this._xamlSbDurationSec) {
            this._xamlSbDurationSec = endSec;
        }
        if (this._sbTrackTargets.Length == 1) {
            this.LoadSplineFromTrack(0);
        }
    }

    public void HostCommitXamlStatesAndResources() {
        if (this._xamlStateGroups != null && this._xamlStateGroups.Length > 0) {
            bool hasActiveGroup = false;
            for (int gi = 0; gi < this._xamlStateGroups.Length; gi += 1) {
                if (this._xamlStateGroups[gi] == this._xamlActiveVsmGroup) {
                    hasActiveGroup = true;
                    break;
                }
            }
            if (!hasActiveGroup) {
                string firstGroup = this._xamlStateGroups[0];
                this._xamlActiveVsmGroup = firstGroup;
                this._xamlNewVsmGroupDraft = firstGroup;
            }
            bool hasActiveStateInGroup = false;
            string firstStateInGroup = "";
            for (int si = 0; si < this._xamlStateGroups.Length; si += 1) {
                if (this._xamlStateGroups[si] == this._xamlActiveVsmGroup) {
                    string st = (this._xamlStateNames != null && si < this._xamlStateNames.Length) ? this._xamlStateNames[si] : "";
                    if (firstStateInGroup.Length == 0 && st.Length > 0) {
                        firstStateInGroup = st;
                    }
                    if (st == this._xamlActiveVsmState) {
                        hasActiveStateInGroup = true;
                        break;
                    }
                }
            }
            if (!hasActiveStateInGroup && firstStateInGroup.Length > 0 && this._xamlActiveVsmState != "Base") {
                this._xamlActiveVsmState = firstStateInGroup;
            }
            if (this._xamlActiveVsmState != "Base" && this.GetActiveVsmStateForGroup(this._xamlActiveVsmGroup).Length == 0) {
                this.SetActiveVsmStateForGroup(this._xamlActiveVsmGroup, this._xamlActiveVsmState);
            }
        }
        if (this._sbTrackTargets == null) {
            this.InitDefaultStoryboardTracks();
        }
        this.UpdateStoryboardTimeReadout();
        this.SyncStoryboardKeyValueBox();
        this.RebuildXamlStatesAndResourcesUi();
        this.HostCommitXamlResources();
        this.SyncAllRecordingChrome();
        this.SyncXamlInspectorPlayheadValues();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
    }

    public string InferTriggerPropValueKind(string propName, bool isDataTrig) {
        if (propName == null || propName.Length == 0) { return "String"; }
        if (!isDataTrig) {
            if (propName == "IsMouseOver" || propName == "IsPressed" || propName == "IsFocused" ||
                propName == "IsEnabled" || propName == "IsChecked" || propName == "IsSelected" ||
                propName == "IsExpanded" || propName == "IsKeyboardFocusWithin" ||
                propName == "IsHitTestVisible" || propName == "ClipToBounds") {
                return "Bool";
            }
            if (propName == "Visibility" || propName == "Orientation" || propName == "FontWeight" ||
                propName == "HorizontalAlignment" || propName == "VerticalAlignment" || propName == "Cursor") {
                return "Enum";
            }
        }
        if (this.IsBrushOrColorXamlProp(propName)) { return "Brush"; }
        if (propName == "Opacity" || propName == "FontSize" || propName == "Width" || propName == "Height" ||
            propName == "Spacing" || propName == "StrokeThickness") {
            return "Float";
        }
        if (propName == "RenderTransform") { return "Transform"; }
        if (propName == "Margin" || propName == "Padding" || propName == "BorderThickness") { return "Thickness"; }
        if (propName == "CornerRadius") { return "CornerRadius"; }
        return "String";
    }

    public string GetTriggerEnumCsv(string propName) {
        if (propName == "Visibility") { return "Visible,Hidden,Collapsed"; }
        if (propName == "Orientation") { return "Horizontal,Vertical"; }
        if (propName == "FontWeight") { return "Light,Normal,SemiBold,Bold"; }
        if (propName == "HorizontalAlignment") { return "Left,Center,Right,Stretch"; }
        if (propName == "VerticalAlignment") { return "Top,Center,Bottom,Stretch"; }
        if (propName == "Cursor") { return "Arrow,Hand,IBeam,Cross,SizeWE,SizeNS,SizeAll"; }
        return "";
    }

    public string DefaultValueForTriggerSetter(string propName) {
        if (propName == "Opacity") { return "0.85"; }
        if (propName == "Background") { return "#FF007ACC"; }
        if (propName == "Foreground") { return "#FFFFFFFF"; }
        if (propName == "BorderBrush") { return "#FF3794FF"; }
        if (propName == "BorderThickness") { return "1"; }
        if (propName == "CornerRadius") { return "6"; }
        if (propName == "FontSize") { return "14"; }
        if (propName == "FontWeight") { return "Bold"; }
        if (propName == "Visibility") { return "Collapsed"; }
        if (propName == "Padding") { return "8,4"; }
        if (propName == "Margin") { return "0"; }
        if (propName == "RenderTransform") { return "rotate(5)"; }
        if (propName == "Cursor") { return "Hand"; }
        if (propName == "IsEnabled") { return "False"; }
        return "1";
    }

    public void SetXamlTriggerDraft(bool isData, string setProp) {
        this._xamlNewTrigIsData = isData;
        if (setProp != null && setProp.Length > 0) {
            this._xamlNewTrigSetterProp = setProp;
            this._xamlNewTrigSetterVal = this.DefaultValueForTriggerSetter(setProp);
        }
        this.RebuildXamlTriggersUi();
    }

    public void RebuildXamlTriggersUi() {
        if (this._xamlTriggersBody == null) { return; }
        var self = this;
        this.ClearPanelChildrenSafely(this._xamlTriggersBody);

        var tip = new TextBlock("DOM Triggers (<Style / Template.Triggers>)");
        tip.FontSize = 11.0f;
        tip.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(tip, "Theme.TextMuted");
        this._xamlTriggersBody.AddChild(tip);

        int trigCnt = this._xamlTrigIndices != null ? this._xamlTrigIndices.Length : 0;
        if (trigCnt == 0) {
            var emptyCard = new Border();
            emptyCard.CornerRadius = new CornerRadius(4.0f);
            emptyCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
            emptyCard.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(emptyCard, "Theme.BgSurface");
            this.BindThemeBorder(emptyCard, "Theme.BorderSubtle");
            var emptyTb = new TextBlock("No DOM triggers on active element/template. Configure a trigger rule below.");
            emptyTb.FontSize = 11.5f;
            emptyTb.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            emptyCard.Child = emptyTb;
            this._xamlTriggersBody.AddChild(emptyCard);
        } else {
            for (int ti = 0; ti < trigCnt; ti += 1) {
                int capIdx = this._xamlTrigIndices[ti];
                string tKind = this._xamlTrigKinds[ti];
                string tCond = this._xamlTrigConditions[ti];
                string tSet = this._xamlTrigSetters[ti];
                bool isData = (tKind == "DataTrigger" || tKind == "Data");

                var card = new Border();
                card.CornerRadius = new CornerRadius(4.0f);
                card.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
                card.BorderThickness = new Thickness(1.0f);
                this.BindThemeBackground(card, "Theme.BgSurface");
                this.BindThemeBorder(card, isData ? "Theme.Info" : "Theme.BorderSubtle");

                var row = new Grid();
                row.SetColumnDefinitions("Auto,*,22");
                row.ColumnSpacing = 5.0f;

                string trigBadgeFg = isData ? "Theme.AccentHover" : "Theme.Warning";
                var badge = new Border();
                badge.CornerRadius = new CornerRadius(3.0f);
                badge.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
                badge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(badge, "Theme.BgInput");
                var badgeFlow = new StackPanel();
                badgeFlow.Orientation = Orientation.Horizontal;
                badgeFlow.Spacing = 3.5f;
                badgeFlow.VerticalAlignment = VerticalAlignment.Center;
                badgeFlow.AddChild(this.MakeVectorIcon(isData ? "database" : "sliders", 11.5f, trigBadgeFg));
                var badgeTb = new TextBlock(isData ? "Data" : "Prop");
                badgeTb.FontSize = 11.5f;
                badgeTb.FontWeight = "SemiBold";
                badgeTb.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(badgeTb, trigBadgeFg);
                badgeFlow.AddChild(badgeTb);
                badge.Child = badgeFlow;
                UIElement.SetGridColumn(badge, 0);

                string bodyTxt = tCond + (tSet.Length > 0 ? ("  ->  " + tSet) : "");
                var tb = new TextBlock(bodyTxt);
                tb.FontSize = 11.5f;
                tb.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
                tb.TextWrapping = TextWrapping.Wrap;
                tb.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(tb, "Theme.TextPrimary");
                UIElement.SetGridColumn(tb, 1);

                var btnDel = this.MakeIconButton("close", "Delete Trigger #" + EditorMath.IntToStr(capIdx), "Theme.BgInput", "Theme.Danger", "");
                btnDel.Width = 22.0f;
                btnDel.Height = 22.0f;
                this.SetPureIconButtonContent(btnDel, "close", "Theme.Danger", 10.0f);
                this.MarkButtonLocalChrome(btnDel);
                btnDel.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlCtxSelectedId)) +
                                 self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlCtxSelectedId)) +
                                 self.EncodePayloadPair("extra.triggerIndex", EditorMath.IntToStr(capIdx));
                    self.DispatchCommand("xaml_remove_trigger", enc);
                };
                UIElement.SetGridColumn(btnDel, 2);

                row.AddChild(badge);
                row.AddChild(tb);
                row.AddChild(btnDel);
                card.Child = row;
                this._xamlTriggersBody.AddChild(card);
            }
        }

        // Structured Type-Aware Trigger Composer Card
        var addCard = new Border();
        addCard.CornerRadius = new CornerRadius(4.0f);
        addCard.Padding = new Thickness(7.0f, 6.0f, 7.0f, 6.0f);
        addCard.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(addCard, "Theme.BgHeader");
        this.BindThemeBorder(addCard, "Theme.Border");

        var addStack = new StackPanel();
        addStack.Orientation = Orientation.Vertical;
        addStack.Spacing = 5.0f;

        // Header: Trigger Kind Dropdown + Setter/Action Toggle + Primary "+ Add" Button
        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto,Auto");
        hdrRow.ColumnSpacing = 4.0f;

        string trigKindLbl = this._xamlNewTrigIsData ? "DataTrigger" : "Property Trigger";
        var btnTrigKindDrop = this.MakeDropdownButton(trigKindLbl, "Select Trigger Kind", "Theme.BgInput", "Theme.TextPrimary");
        btnTrigKindDrop.Height = 22.0f;
        btnTrigKindDrop.MinWidth = 0.0f;
        btnTrigKindDrop.ClipToBounds = true;
        btnTrigKindDrop.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnTrigKindDrop.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        btnTrigKindDrop.Padding = new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
        this.SetDropdownButtonLabel(btnTrigKindDrop, trigKindLbl, "Theme.TextPrimary");
        this.MarkButtonLocalChrome(btnTrigKindDrop);
        btnTrigKindDrop.Click += (object s, RoutedEventArgs e) => {
            if (self._trigKindMenu != null && self._trigKindMenu.IsOpen &&
                self.IsSameElement(self._trigKindMenu.PlacementTarget, btnTrigKindDrop)) {
                self._trigKindMenu.IsOpen = false;
                return;
            }
            if (self._trigKindMenu != null) {
                self._trigKindMenu.IsOpen = false;
                self._trigKindMenu.DisposeSubtree();
                self._trigKindMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            MenuItem miProp = self.MakeStudioMenuItem("sliders", "Property Trigger (<Trigger>)", "", true, !self._xamlNewTrigIsData, "Theme.AccentHover");
            miProp.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlNewTrigIsData = false;
                if (self._xamlNewTrigProp == "LowHealth" || self._xamlNewTrigProp.Length == 0) {
                    self._xamlNewTrigProp = "IsMouseOver";
                    self._xamlNewTrigMatch = "True";
                }
                self.RebuildXamlTriggersUi();
            };
            MenuItem miData = self.MakeStudioMenuItem("database", "DataTrigger (<DataTrigger>)", "", true, self._xamlNewTrigIsData, "Theme.Info");
            miData.Click += (object s2, RoutedEventArgs e2) => {
                self._xamlNewTrigIsData = true;
                if (self._xamlNewTrigProp == "IsMouseOver" || self._xamlNewTrigProp.Length == 0) {
                    self._xamlNewTrigProp = (self._xamlBindMemberNames != null && self._xamlBindMemberNames.Length > 0)
                        ? self._xamlBindMemberNames[0]
                        : "LowHealth";
                    self._xamlNewTrigMatch = "True";
                }
                self.RebuildXamlTriggersUi();
            };
            cm.AddItem(miProp);
            cm.AddItem(miData);
            self._trigKindMenu = cm;
            cm.PlacementTarget = btnTrigKindDrop;
            cm.IsOpen = true;
        };
        UIElement.SetGridColumn(btnTrigKindDrop, 0);

        var btnTrigMode = this.MakeTinyButton(
            this._xamlNewTrigIsAction ? "⚡ Action" : "Setter",
            "Switch between Property Setter (<Setter>) and No-Code Trigger Action (Storyboard / VSM / Sound)",
            this._xamlNewTrigIsAction ? "Theme.BgToggleActive" : "Theme.BgInput",
            this._xamlNewTrigIsAction ? "Theme.Warning" : "Theme.TextSecondary",
            "");
        btnTrigMode.Height = 22.0f;
        btnTrigMode.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this.MarkButtonLocalChrome(btnTrigMode);
        btnTrigMode.Click += (object s, RoutedEventArgs e) => {
            self._xamlNewTrigIsAction = !self._xamlNewTrigIsAction;
            self.RebuildXamlTriggersUi();
        };
        UIElement.SetGridColumn(btnTrigMode, 1);

        var btnAddTrig = this.MakeTinyButton("", "Insert or Update Trigger in XAML DOM", "Theme.AccentSubtle", "Theme.AccentHover", "");
        btnAddTrig.Height = 22.0f;
        btnAddTrig.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        btnAddTrig.CornerRadius = new CornerRadius(3.0f);
        this.SetIconChipContent(btnAddTrig, "add", "Add", "Theme.AccentHover", "Theme.AccentHover", 11.5f);
        this.MarkButtonLocalChrome(btnAddTrig);
        UIElement.SetGridColumn(btnAddTrig, 2);

        hdrRow.AddChild(btnTrigKindDrop);
        hdrRow.AddChild(btnTrigMode);
        hdrRow.AddChild(btnAddTrig);
        addStack.AddChild(hdrRow);

        // Mutable drafts synced live by dropdowns / scrubbers / textboxes
        TextBox dataPathBox = null;
        TextBox customMatchBox = null;
        TextBox customSetValBox = null;
        TextBox customActionTargetBox = null;

        // ---- Row 1: When [Condition Prop] == [Type-Aware Condition Value] ----
        var condRow = new Grid();
        condRow.SetColumnDefinitions("28,1.18*,14,0.82*");
        condRow.ColumnSpacing = 3.0f;

        var whenLbl = new TextBlock("When");
        whenLbl.FontSize = 11.5f;
        whenLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(whenLbl, "Theme.TextMuted");
        UIElement.SetGridColumn(whenLbl, 0);
        condRow.AddChild(whenLbl);

        if (!this._xamlNewTrigIsData) {
            string curCondProp = (this._xamlNewTrigProp != null && this._xamlNewTrigProp.Length > 0) ? this._xamlNewTrigProp : "IsMouseOver";
            var btnCondProp = this.MakeDropdownButton(curCondProp, "Choose Trigger Condition Property", "Theme.BgInput", "Theme.TextPrimary");
            btnCondProp.Height = 22.0f;
            btnCondProp.MinWidth = 0.0f;
            btnCondProp.ClipToBounds = true;
            btnCondProp.HorizontalAlignment = HorizontalAlignment.Stretch;
            btnCondProp.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            btnCondProp.Padding = new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
            this.SetDropdownButtonLabel(btnCondProp, curCondProp, "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btnCondProp);
            btnCondProp.Click += (object s, RoutedEventArgs e) => {
                if (self._trigPropMenu != null && self._trigPropMenu.IsOpen &&
                    self.IsSameElement(self._trigPropMenu.PlacementTarget, btnCondProp)) {
                    self._trigPropMenu.IsOpen = false;
                    return;
                }
                if (self._trigPropMenu != null) {
                    self._trigPropMenu.IsOpen = false;
                    self._trigPropMenu.DisposeSubtree();
                    self._trigPropMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                var pOpts = new string[0];
                pOpts.Push("IsMouseOver");
                pOpts.Push("IsPressed");
                pOpts.Push("IsFocused");
                pOpts.Push("IsEnabled");
                pOpts.Push("IsChecked");
                pOpts.Push("IsSelected");
                pOpts.Push("IsExpanded");
                pOpts.Push("IsKeyboardFocusWithin");
                pOpts.Push("Visibility");
                pOpts.Push("Orientation");
                for (int pi = 0; pi < pOpts.Length; pi += 1) {
                    if (pi == 8) { cm.AddItem(new Separator()); }
                    string capP = pOpts[pi];
                    var mi = new MenuItem(capP);
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self._xamlNewTrigProp = capP;
                        string k = self.InferTriggerPropValueKind(capP, false);
                        if (k == "Bool") { self._xamlNewTrigMatch = "True"; }
                        else if (capP == "Visibility") { self._xamlNewTrigMatch = "Collapsed"; }
                        else if (capP == "Orientation") { self._xamlNewTrigMatch = "Horizontal"; }
                        self.RebuildXamlTriggersUi();
                    };
                    cm.AddItem(mi);
                }
                self._trigPropMenu = cm;
                cm.PlacementTarget = btnCondProp;
                cm.IsOpen = true;
            };
            UIElement.SetGridColumn(btnCondProp, 1);
            condRow.AddChild(btnCondProp);
        } else {
            // DataTrigger: Binding Path TextBox + Reflected ViewModel Property Picker
            var pathWrap = new Grid();
            pathWrap.SetColumnDefinitions("*,22");
            pathWrap.ColumnSpacing = 2.0f;
            dataPathBox = this.MakeCompactXamlTextBox(this._xamlNewTrigProp, "Binding Path", 12.0f);
            UIElement.SetGridColumn(dataPathBox, 0);
            var btnVmPick = this.MakeIconButton("chevron_down", "Pick ViewModel Binding Path", "Theme.BgInput", "Theme.TextMuted", "");
            btnVmPick.Width = 22.0f;
            btnVmPick.Height = 24.0f;
            btnVmPick.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(btnVmPick, "Theme.BgInput");
            this.BindThemeBorder(btnVmPick, "Theme.Border");
            this.MarkButtonLocalChrome(btnVmPick);
            this.SetPureIconButtonContent(btnVmPick, "chevron_down", "Theme.TextMuted", 8.0f);
            btnVmPick.Click += (object s, RoutedEventArgs e) => {
                if (self._trigPropMenu != null && self._trigPropMenu.IsOpen &&
                    self.IsSameElement(self._trigPropMenu.PlacementTarget, btnVmPick)) {
                    self._trigPropMenu.IsOpen = false;
                    return;
                }
                if (self._trigPropMenu != null) {
                    self._trigPropMenu.IsOpen = false;
                    self._trigPropMenu.DisposeSubtree();
                    self._trigPropMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                int vmCnt = self._xamlBindMemberNames != null ? self._xamlBindMemberNames.Length : 0;
                if (vmCnt > 0) {
                    for (int vi = 0; vi < vmCnt && vi < 16; vi += 1) {
                        string capMem = self._xamlBindMemberNames[vi];
                        string vt = (self._xamlBindValueTypes != null && vi < self._xamlBindValueTypes.Length) ? self._xamlBindValueTypes[vi] : "";
                        var mi = new MenuItem(vt.Length > 0 ? (capMem + " : " + vt) : capMem);
                        mi.Click += (object s2, RoutedEventArgs e2) => {
                            self._xamlNewTrigProp = capMem;
                            self.RebuildXamlTriggersUi();
                        };
                        cm.AddItem(mi);
                    }
                } else {
                    var miEmpty = new MenuItem("(Type any ViewModel property path)");
                    miEmpty.IsEnabled = false;
                    cm.AddItem(miEmpty);
                }
                self._trigPropMenu = cm;
                cm.PlacementTarget = btnVmPick;
                cm.IsOpen = true;
            };
            UIElement.SetGridColumn(btnVmPick, 1);
            pathWrap.AddChild(dataPathBox);
            pathWrap.AddChild(btnVmPick);
            UIElement.SetGridColumn(pathWrap, 1);
            condRow.AddChild(pathWrap);
        }

        var eqLbl = new TextBlock("==");
        eqLbl.FontSize = 11.5f;
        eqLbl.HorizontalAlignment = HorizontalAlignment.Center;
        eqLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(eqLbl, "Theme.TextMuted");
        UIElement.SetGridColumn(eqLbl, 2);
        condRow.AddChild(eqLbl);

        string condKind = this.InferTriggerPropValueKind(this._xamlNewTrigProp, this._xamlNewTrigIsData);
        if (condKind == "Bool" || condKind == "Enum") {
            string condCsv = condKind == "Bool" ? "True,False" : this.GetTriggerEnumCsv(this._xamlNewTrigProp);
            string curM = (this._xamlNewTrigMatch != null && this._xamlNewTrigMatch.Length > 0) ? this._xamlNewTrigMatch : (condKind == "Bool" ? "True" : "Visible");
            var btnMatchDrop = this.MakeDropdownButton(curM, "Select Condition Value", "Theme.BgInput", "Theme.TextPrimary");
            btnMatchDrop.Height = 22.0f;
            btnMatchDrop.MinWidth = 0.0f;
            btnMatchDrop.ClipToBounds = true;
            btnMatchDrop.HorizontalAlignment = HorizontalAlignment.Stretch;
            btnMatchDrop.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            btnMatchDrop.Padding = new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
            this.SetDropdownButtonLabel(btnMatchDrop, curM, "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btnMatchDrop);
            string capCondCsv = condCsv;
            btnMatchDrop.Click += (object s, RoutedEventArgs e) => {
                if (self._trigMatchMenu != null && self._trigMatchMenu.IsOpen &&
                    self.IsSameElement(self._trigMatchMenu.PlacementTarget, btnMatchDrop)) {
                    self._trigMatchMenu.IsOpen = false;
                    return;
                }
                if (self._trigMatchMenu != null) {
                    self._trigMatchMenu.IsOpen = false;
                    self._trigMatchMenu.DisposeSubtree();
                    self._trigMatchMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string[] mOpts = capCondCsv.Split(",");
                for (int miIdx = 0; miIdx < mOpts.Length; miIdx += 1) {
                    string tok = mOpts[miIdx].Trim();
                    if (tok.Length == 0) { continue; }
                    string capTok = tok;
                    var mi = new MenuItem(capTok);
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self._xamlNewTrigMatch = capTok;
                        self.RebuildXamlTriggersUi();
                    };
                    cm.AddItem(mi);
                }
                self._trigMatchMenu = cm;
                cm.PlacementTarget = btnMatchDrop;
                cm.IsOpen = true;
            };
            UIElement.SetGridColumn(btnMatchDrop, 3);
            condRow.AddChild(btnMatchDrop);
        } else {
            customMatchBox = this.MakeCompactXamlTextBox(this._xamlNewTrigMatch, "True / Value", 12.0f);
            UIElement.SetGridColumn(customMatchBox, 3);
            condRow.AddChild(customMatchBox);
        }
        addStack.AddChild(condRow);

        // ---- Row 2: Set [Setter Prop Dropdown] = [Type-Aware Setter Value] ----
        var setRow = new Grid();
        setRow.SetColumnDefinitions("28,1.18*,14,0.82*");
        setRow.ColumnSpacing = 3.0f;

        var setLbl = new TextBlock("Set");
        setLbl.FontSize = 11.5f;
        setLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(setLbl, "Theme.TextMuted");
        UIElement.SetGridColumn(setLbl, 0);
        setRow.AddChild(setLbl);

        string curSetProp = (this._xamlNewTrigSetterProp != null && this._xamlNewTrigSetterProp.Length > 0) ? this._xamlNewTrigSetterProp : "Opacity";
        var btnSetPropDrop = this.MakeDropdownButton(curSetProp, "Choose Target Property to Override", "Theme.BgInput", "Theme.TextPrimary");
        btnSetPropDrop.Height = 22.0f;
        btnSetPropDrop.MinWidth = 0.0f;
        btnSetPropDrop.ClipToBounds = true;
        btnSetPropDrop.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnSetPropDrop.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        btnSetPropDrop.Padding = new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
        this.SetDropdownButtonLabel(btnSetPropDrop, curSetProp, "Theme.TextPrimary");
        this.MarkButtonLocalChrome(btnSetPropDrop);
        btnSetPropDrop.Click += (object s, RoutedEventArgs e) => {
            if (self._trigSetPropMenu != null && self._trigSetPropMenu.IsOpen &&
                self.IsSameElement(self._trigSetPropMenu.PlacementTarget, btnSetPropDrop)) {
                self._trigSetPropMenu.IsOpen = false;
                return;
            }
            if (self._trigSetPropMenu != null) {
                self._trigSetPropMenu.IsOpen = false;
                self._trigSetPropMenu.DisposeSubtree();
                self._trigSetPropMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            var sProps = new string[0];
            sProps.Push("Opacity");
            sProps.Push("Background");
            sProps.Push("Foreground");
            sProps.Push("BorderBrush");
            sProps.Push("BorderThickness");
            sProps.Push("CornerRadius");
            sProps.Push("FontSize");
            sProps.Push("FontWeight");
            sProps.Push("Visibility");
            sProps.Push("Padding");
            sProps.Push("Margin");
            sProps.Push("RenderTransform");
            sProps.Push("Cursor");
            sProps.Push("IsEnabled");
            for (int spi = 0; spi < sProps.Length; spi += 1) {
                if (spi == 4 || spi == 8 || spi == 11) { cm.AddItem(new Separator()); }
                string capSp = sProps[spi];
                var mi = new MenuItem(capSp);
                mi.Click += (object s2, RoutedEventArgs e2) => {
                    self._xamlNewTrigSetterProp = capSp;
                    self._xamlNewTrigSetterVal = self.DefaultValueForTriggerSetter(capSp);
                    self.RebuildXamlTriggersUi();
                };
                cm.AddItem(mi);
            }
            self._trigSetPropMenu = cm;
            cm.PlacementTarget = btnSetPropDrop;
            cm.IsOpen = true;
        };
        UIElement.SetGridColumn(btnSetPropDrop, 1);
        setRow.AddChild(btnSetPropDrop);

        var arrowLbl = new TextBlock("=");
        arrowLbl.FontSize = 11.5f;
        arrowLbl.HorizontalAlignment = HorizontalAlignment.Center;
        arrowLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(arrowLbl, "Theme.TextMuted");
        UIElement.SetGridColumn(arrowLbl, 2);
        setRow.AddChild(arrowLbl);

        string setKind = this.InferTriggerPropValueKind(curSetProp, false);
        if (setKind == "Float") {
            bool isOpacity = (curSetProp == "Opacity");
            var sc = new NumericScrubber();
            sc.IsCompact = true;
            sc.Height = 22.0f;
            sc.MinWidth = 44.0f;
            sc.Label = isOpacity ? "α" : "#";
            sc.Minimum = 0.0f;
            sc.Maximum = isOpacity ? 1.0f : 4096.0f;
            sc.Step = isOpacity ? 0.02f : 1.0f;
            sc.Decimals = isOpacity ? 2 : 0;
            sc.Value = ParseUtil.ParseFloat(this._xamlNewTrigSetterVal, isOpacity ? 0.85f : 14.0f);
            bool capIsOp = isOpacity;
            sc.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                self._xamlNewTrigSetterVal = capIsOp
                    ? self.FormatFixed2(ev.NewValue)
                    : EditorMath.IntToStr(EditorMath.RoundToInt(ev.NewValue));
            };
            sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                self._xamlNewTrigSetterVal = capIsOp
                    ? self.FormatFixed2(ev.NewValue)
                    : EditorMath.IntToStr(EditorMath.RoundToInt(ev.NewValue));
            };
            UIElement.SetGridColumn(sc, 3);
            setRow.AddChild(sc);
        } else if (setKind == "Brush") {
            var bWrap = new Grid();
            bWrap.SetColumnDefinitions("22,*");
            bWrap.ColumnSpacing = 3.0f;
            string curCol = (this._xamlNewTrigSetterVal != null && this._xamlNewTrigSetterVal.Length > 0) ? this._xamlNewTrigSetterVal : "#FF007ACC";
            var sw = new Border();
            sw.Width = 22.0f; sw.Height = 22.0f;
            sw.CornerRadius = new CornerRadius(3.0f);
            sw.BorderThickness = new Thickness(1.0f);
            sw.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeBorder(sw, "Theme.BorderStrong");
            sw.Background = new SolidColorBrush(curCol.StartsWith("#") ? curCol : "#FF007ACC");
            sw.SetToolTip("Pick quick color or theme resource");
            sw.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (self._trigSetValMenu != null && self._trigSetValMenu.IsOpen &&
                    self.IsSameElement(self._trigSetValMenu.PlacementTarget, sw)) {
                    self._trigSetValMenu.IsOpen = false;
                    if (e != null) { e.Handled = true; }
                    return;
                }
                if (self._trigSetValMenu != null) {
                    self._trigSetValMenu.IsOpen = false;
                    self._trigSetValMenu.DisposeSubtree();
                    self._trigSetValMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                var cLbls = new string[0];
                var cVals = new string[0];
                cLbls.Push("Accent Blue (#FF007ACC)"); cVals.Push("#FF007ACC");
                cLbls.Push("Hover Blue (#FF3794FF)"); cVals.Push("#FF3794FF");
                cLbls.Push("Success Green (#FF3FB950)"); cVals.Push("#FF3FB950");
                cLbls.Push("Warning Amber (#FFD29922)"); cVals.Push("#FFD29922");
                cLbls.Push("Danger Red (#FFF14C4C)"); cVals.Push("#FFF14C4C");
                cLbls.Push("White (#FFFFFFFF)"); cVals.Push("#FFFFFFFF");
                cLbls.Push("Transparent (#00000000)"); cVals.Push("#00000000");
                cLbls.Push("{DynamicResource Theme.Accent}"); cVals.Push("{DynamicResource Theme.Accent}");
                cLbls.Push("{DynamicResource Theme.BgSurface}"); cVals.Push("{DynamicResource Theme.BgSurface}");
                for (int ci = 0; ci < cLbls.Length; ci += 1) {
                    if (ci == 7) { cm.AddItem(new Separator()); }
                    string capCv = cVals[ci];
                    var mi = new MenuItem(cLbls[ci]);
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self._xamlNewTrigSetterVal = capCv;
                        self.RebuildXamlTriggersUi();
                    };
                    cm.AddItem(mi);
                }
                self._trigSetValMenu = cm;
                cm.PlacementTarget = sw;
                cm.IsOpen = true;
                if (e != null) { e.Handled = true; }
            };
            UIElement.SetGridColumn(sw, 0);
            customSetValBox = this.MakeCompactXamlTextBox(curCol, "#FFRRGGBB", 12.0f);
            UIElement.SetGridColumn(customSetValBox, 1);
            bWrap.AddChild(sw);
            bWrap.AddChild(customSetValBox);
            UIElement.SetGridColumn(bWrap, 3);
            setRow.AddChild(bWrap);
        } else if (setKind == "Bool" || setKind == "Enum" || setKind == "Transform") {
            string optCsv = setKind == "Bool" ? "True,False"
                : (setKind == "Transform" ? "rotate(0),rotate(5),rotate(-5),rotate(45),rotate(90)" : this.GetTriggerEnumCsv(curSetProp));
            string curSv = (this._xamlNewTrigSetterVal != null && this._xamlNewTrigSetterVal.Length > 0)
                ? this._xamlNewTrigSetterVal
                : this.DefaultValueForTriggerSetter(curSetProp);
            var btnSetValDrop = this.MakeDropdownButton(curSv, "Select Setter Value", "Theme.BgInput", "Theme.TextPrimary");
            btnSetValDrop.Height = 22.0f;
            btnSetValDrop.MinWidth = 0.0f;
            btnSetValDrop.ClipToBounds = true;
            btnSetValDrop.HorizontalAlignment = HorizontalAlignment.Stretch;
            btnSetValDrop.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            btnSetValDrop.Padding = new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
            this.SetDropdownButtonLabel(btnSetValDrop, curSv, "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btnSetValDrop);
            string capOptCsv = optCsv;
            btnSetValDrop.Click += (object s, RoutedEventArgs e) => {
                if (self._trigSetValMenu != null && self._trigSetValMenu.IsOpen &&
                    self.IsSameElement(self._trigSetValMenu.PlacementTarget, btnSetValDrop)) {
                    self._trigSetValMenu.IsOpen = false;
                    return;
                }
                if (self._trigSetValMenu != null) {
                    self._trigSetValMenu.IsOpen = false;
                    self._trigSetValMenu.DisposeSubtree();
                    self._trigSetValMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string[] opts = capOptCsv.Split(",");
                for (int oi = 0; oi < opts.Length; oi += 1) {
                    string tok = opts[oi].Trim();
                    if (tok.Length == 0) { continue; }
                    string capTok = tok;
                    var mi = new MenuItem(capTok);
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self._xamlNewTrigSetterVal = capTok;
                        self.RebuildXamlTriggersUi();
                    };
                    cm.AddItem(mi);
                }
                self._trigSetValMenu = cm;
                cm.PlacementTarget = btnSetValDrop;
                cm.IsOpen = true;
            };
            UIElement.SetGridColumn(btnSetValDrop, 3);
            setRow.AddChild(btnSetValDrop);
        } else {
            string ph = setKind == "Thickness" ? "0 or L,T,R,B" : (setKind == "CornerRadius" ? "0 or TL,TR,BR,BL" : "Value");
            customSetValBox = this.MakeCompactXamlTextBox(this._xamlNewTrigSetterVal, ph, 12.0f);
            UIElement.SetGridColumn(customSetValBox, 3);
            setRow.AddChild(customSetValBox);
        }
        addStack.AddChild(setRow);
        if (this._xamlNewTrigIsAction) {
            setRow.Visibility = Visibility.Collapsed;
            var actRow = new Grid();
            actRow.SetColumnDefinitions("28,1.15*,14,0.85*");
            actRow.ColumnSpacing = 3.0f;

            var doLbl = new TextBlock("Do");
            doLbl.FontSize = 11.5f;
            doLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(doLbl, "Theme.Warning");
            UIElement.SetGridColumn(doLbl, 0);
            actRow.AddChild(doLbl);

            string curActKind = (this._xamlNewTrigActionKind != null && this._xamlNewTrigActionKind.Length > 0)
                ? this._xamlNewTrigActionKind
                : "PlayStoryboard";
            var btnActKind = this.MakeDropdownButton(curActKind, "Choose Trigger EnterAction", "Theme.BgInput", "Theme.Warning");
            btnActKind.Height = 22.0f;
            btnActKind.MinWidth = 0.0f;
            btnActKind.ClipToBounds = true;
            btnActKind.HorizontalAlignment = HorizontalAlignment.Stretch;
            btnActKind.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            btnActKind.Padding = new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
            this.SetDropdownButtonLabel(btnActKind, curActKind, "Theme.Warning");
            this.MarkButtonLocalChrome(btnActKind);
            btnActKind.Click += (object s, RoutedEventArgs e) => {
                if (self._trigActionKindMenu != null && self._trigActionKindMenu.IsOpen &&
                    self.IsSameElement(self._trigActionKindMenu.PlacementTarget, btnActKind)) {
                    self._trigActionKindMenu.IsOpen = false;
                    return;
                }
                if (self._trigActionKindMenu != null) {
                    self._trigActionKindMenu.IsOpen = false;
                    self._trigActionKindMenu.DisposeSubtree();
                    self._trigActionKindMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string[] ak = new string[4];
                ak[0] = "PlayStoryboard"; ak[1] = "StopStoryboard"; ak[2] = "GoToState"; ak[3] = "PlaySound";
                for (int ai = 0; ai < 4; ai += 1) {
                    string capAk = ak[ai];
                    var mi = new MenuItem(capAk);
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self._xamlNewTrigActionKind = capAk;
                        if (capAk == "GoToState") {
                            self._xamlNewTrigActionTarget = (self._xamlStateNames != null && self._xamlStateNames.Length > 0) ? self._xamlStateNames[0] : "MouseOver";
                        } else if (capAk == "PlaySound") {
                            self._xamlNewTrigActionTarget = "ui_click";
                        } else {
                            self._xamlNewTrigActionTarget = (self._xamlSbName != null && self._xamlSbName.Length > 0) ? self._xamlSbName : "Normal_Transition";
                        }
                        self.RebuildXamlTriggersUi();
                    };
                    cm.AddItem(mi);
                }
                self._trigActionKindMenu = cm;
                cm.PlacementTarget = btnActKind;
                cm.IsOpen = true;
            };
            UIElement.SetGridColumn(btnActKind, 1);
            actRow.AddChild(btnActKind);

            var toLbl = new TextBlock("->");
            toLbl.FontSize = 11.0f;
            toLbl.HorizontalAlignment = HorizontalAlignment.Center;
            toLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(toLbl, "Theme.TextMuted");
            UIElement.SetGridColumn(toLbl, 2);
            actRow.AddChild(toLbl);

            var tgtWrap = new Grid();
            tgtWrap.SetColumnDefinitions("*,20");
            tgtWrap.ColumnSpacing = 2.0f;
            string actPh = curActKind == "GoToState" ? "StateName" : (curActKind == "PlaySound" ? "SoundKey" : "StoryboardKey");
            customActionTargetBox = this.MakeCompactXamlTextBox(this._xamlNewTrigActionTarget, actPh, 11.5f);
            UIElement.SetGridColumn(customActionTargetBox, 0);
            var btnPickActTgt = this.MakeIconButton("chevron_down", "Pick Storyboard, VisualState, or UI Sound", "Theme.BgInput", "Theme.TextSecondary", "");
            btnPickActTgt.Width = 20.0f;
            btnPickActTgt.Height = 22.0f;
            this.SetPureIconButtonContent(btnPickActTgt, "chevron_down", "Theme.TextSecondary", 9.5f);
            this.MarkButtonLocalChrome(btnPickActTgt);
            btnPickActTgt.Click += (object s, RoutedEventArgs e) => {
                if (self._trigActionTargetMenu != null && self._trigActionTargetMenu.IsOpen &&
                    self.IsSameElement(self._trigActionTargetMenu.PlacementTarget, btnPickActTgt)) {
                    self._trigActionTargetMenu.IsOpen = false;
                    return;
                }
                if (self._trigActionTargetMenu != null) {
                    self._trigActionTargetMenu.IsOpen = false;
                    self._trigActionTargetMenu.DisposeSubtree();
                    self._trigActionTargetMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                var cands = new string[0];
                if (curActKind == "GoToState") {
                    if (self._xamlStateNames != null && self._xamlStateNames.Length > 0) {
                        for (int si = 0; si < self._xamlStateNames.Length; si += 1) { cands.Push(self._xamlStateNames[si]); }
                    } else {
                        cands.Push("Normal"); cands.Push("MouseOver"); cands.Push("Pressed"); cands.Push("CombatAlert");
                    }
                } else if (curActKind == "PlaySound") {
                    cands.Push("ui_click"); cands.Push("ui_hover"); cands.Push("ui_confirm"); cands.Push("ui_alert");
                } else {
                    if (self._xamlSbName != null && self._xamlSbName.Length > 0) { cands.Push(self._xamlSbName); }
                    cands.Push("Intro_Transition"); cands.Push("PulseGlow_Loop");
                }
                for (int ci = 0; ci < cands.Length; ci += 1) {
                    string capTgt = cands[ci];
                    var mi = new MenuItem(capTgt);
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self._xamlNewTrigActionTarget = capTgt;
                        self.RebuildXamlTriggersUi();
                    };
                    cm.AddItem(mi);
                }
                self._trigActionTargetMenu = cm;
                cm.PlacementTarget = btnPickActTgt;
                cm.IsOpen = true;
            };
            UIElement.SetGridColumn(btnPickActTgt, 1);
            tgtWrap.AddChild(customActionTargetBox);
            tgtWrap.AddChild(btnPickActTgt);
            UIElement.SetGridColumn(tgtWrap, 3);
            actRow.AddChild(tgtWrap);
            addStack.AddChild(actRow);
        }

        btnAddTrig.Click += (object s, RoutedEventArgs e) => {
            string pPath = (dataPathBox != null && dataPathBox.Text != null) ? dataPathBox.Text.Trim() : self._xamlNewTrigProp;
            string mVal = (customMatchBox != null && customMatchBox.Text != null) ? customMatchBox.Text.Trim() : self._xamlNewTrigMatch;
            if (pPath == null || pPath.Length == 0) { return; }
            self._xamlNewTrigProp = pPath;
            self._xamlNewTrigMatch = mVal == null ? "" : mVal;
            if (self._xamlNewTrigIsAction) {
                string aTgt = (customActionTargetBox != null && customActionTargetBox.Text != null)
                    ? customActionTargetBox.Text.Trim()
                    : self._xamlNewTrigActionTarget;
                if (aTgt == null || aTgt.Length == 0) { return; }
                self._xamlNewTrigActionTarget = aTgt;
                string actEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlCtxSelectedId)) +
                                self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlCtxSelectedId)) +
                                self.EncodePayloadPair("extra.isDataTrigger", self._xamlNewTrigIsData ? "1" : "0") +
                                self.EncodePayloadPair("propPath", pPath) +
                                self.EncodePayloadPair("extra.matchValue", self._xamlNewTrigMatch) +
                                self.EncodePayloadPair("extra.actionKind", self._xamlNewTrigActionKind) +
                                self.EncodePayloadPair("textPayload", self._xamlNewTrigActionTarget);
                self.DispatchCommand("xaml_upsert_trigger_action", actEnc);
                return;
            }
            string sProp = self._xamlNewTrigSetterProp;
            string sVal = (customSetValBox != null && customSetValBox.Text != null) ? customSetValBox.Text.Trim() : self._xamlNewTrigSetterVal;
            if (sProp == null || sProp.Length == 0) { return; }
            self._xamlNewTrigSetterProp = sProp;
            self._xamlNewTrigSetterVal = sVal == null ? "" : sVal;
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlCtxSelectedId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlCtxSelectedId)) +
                         self.EncodePayloadPair("extra.isDataTrigger", self._xamlNewTrigIsData ? "1" : "0") +
                         self.EncodePayloadPair("propPath", pPath) +
                         self.EncodePayloadPair("extra.matchValue", self._xamlNewTrigMatch) +
                         self.EncodePayloadPair("extra.setterProp", sProp) +
                         self.EncodePayloadPair("textPayload", self._xamlNewTrigSetterVal);
            self.DispatchCommand("xaml_upsert_trigger", enc);
        };

        addCard.Child = addStack;
        this._xamlTriggersBody.AddChild(addCard);
        this.SyncXamlStatesScrollBarAutoHide();
    }

    public void RebuildXamlStatesAndResourcesUi() {
        var self = this;
        if (this._xamlStatesBody != null) {
            this.ClearPanelChildrenSafely(this._xamlStatesBody);

            var recRow = new Grid();
            recRow.SetColumnDefinitions("*,Auto,Auto");
            recRow.ColumnSpacing = 4.0f;
            var btnRec = this.MakeTinyButton(
                this._xamlVsmRecording ? "REC ON" : "Record State",
                "Toggle Blend Red-Frame VisualState Delta Recording (Intercepts Inspector & Artboard Edits)",
                this._xamlVsmRecording ? "Theme.Danger" : "Theme.BgInput",
                this._xamlVsmRecording ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                "");
            this.SetIconChipContent(btnRec, "record_dot",
                this._xamlVsmRecording ? "REC ON" : "Record",
                this._xamlVsmRecording ? "Theme.TextOnAccent" : "Theme.Danger",
                this._xamlVsmRecording ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
            btnRec.Height = 24.0f;
            this.MarkButtonLocalChrome(btnRec);
            UIElement.SetGridColumn(btnRec, 0);
            btnRec.Click += (object s, RoutedEventArgs e) => {
                self.SetXamlVsmRecording(!self._xamlVsmRecording);
            };
            recRow.AddChild(btnRec);

            var btnDurDrop = this.MakeDropdownButton(this._xamlVsmTransitionSec, "State Transition Duration", "Theme.BgInput", "Theme.TextSecondary");
            btnDurDrop.Height = 24.0f;
            btnDurDrop.FontSize = 11.5f;
            this.SetDropdownButtonLabel(btnDurDrop, this._xamlVsmTransitionSec, "Theme.TextSecondary");
            this.MarkButtonLocalChrome(btnDurDrop);
            UIElement.SetGridColumn(btnDurDrop, 1);
            btnDurDrop.Click += (object s, RoutedEventArgs e) => {
                if (self._vsmDurMenu != null && self._vsmDurMenu.IsOpen &&
                    self.IsSameElement(self._vsmDurMenu.PlacementTarget, btnDurDrop)) {
                    self._vsmDurMenu.IsOpen = false;
                    return;
                }
                if (self._vsmDurMenu != null) {
                    self._vsmDurMenu.IsOpen = false;
                    self._vsmDurMenu.DisposeSubtree();
                    self._vsmDurMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string[] durChips = new string[4];
                durChips[0] = "0.10s"; durChips[1] = "0.15s"; durChips[2] = "0.25s"; durChips[3] = "0.40s";
                for (int di = 0; di < 4; di += 1) {
                    string capD = durChips[di];
                    var mi = new MenuItem(capD);
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self._xamlVsmTransitionSec = capD;
                        self.RebuildXamlStatesAndResourcesUi();
                    };
                    cm.AddItem(mi);
                }
                self._vsmDurMenu = cm;
                cm.PlacementTarget = btnDurDrop;
                cm.IsOpen = true;
            };
            recRow.AddChild(btnDurDrop);
            var btnSnapPlay = this.MakeTinyButton(
                this._xamlVsmSnapInstant ? "⚡ Snap" : "▶ Play",
                "Toggle Instant End-State Snap vs Animated Transition Preview",
                this._xamlVsmSnapInstant ? "Theme.BgToggleActive" : "Theme.BgInput",
                this._xamlVsmSnapInstant ? "Theme.TextPrimary" : "Theme.TextSecondary",
                "");
            btnSnapPlay.Height = 24.0f;
            btnSnapPlay.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
            this.StyleRestrainedTogglePill(btnSnapPlay, this._xamlVsmSnapInstant, false);
            UIElement.SetGridColumn(btnSnapPlay, 2);
            btnSnapPlay.Click += (object s, RoutedEventArgs e) => {
                self._xamlVsmSnapInstant = !self._xamlVsmSnapInstant;
                self.RebuildXamlStatesAndResourcesUi();
            };
            recRow.AddChild(btnSnapPlay);
            this._xamlStatesBody.AddChild(recRow);

            // + State Creator Strip
            var addStateRow = new Grid();
            addStateRow.SetColumnDefinitions("Auto,*,Auto");
            addStateRow.ColumnSpacing = 3.0f;
            string curGrpLbl = (this._xamlNewVsmGroupDraft != null && this._xamlNewVsmGroupDraft.Length > 0) ? this._xamlNewVsmGroupDraft : "CommonStates";
            var grpDropBtn = this.MakeDropdownButton(curGrpLbl, "Select VisualStateGroup", "Theme.BgInput", "Theme.TextSecondary");
            grpDropBtn.Height = 24.0f;
            grpDropBtn.FontSize = 11.5f;
            this.SetDropdownButtonLabel(grpDropBtn, curGrpLbl, "Theme.TextSecondary");
            this.MarkButtonLocalChrome(grpDropBtn);
            grpDropBtn.Click += (object s, RoutedEventArgs e) => {
                if (self._vsmGroupMenu != null && self._vsmGroupMenu.IsOpen &&
                    self.IsSameElement(self._vsmGroupMenu.PlacementTarget, grpDropBtn)) {
                    self._vsmGroupMenu.IsOpen = false;
                    return;
                }
                if (self._vsmGroupMenu != null) {
                    self._vsmGroupMenu.IsOpen = false;
                    self._vsmGroupMenu.DisposeSubtree();
                    self._vsmGroupMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string[] gOpts = new string[4];
                gOpts[0] = "CommonStates"; gOpts[1] = "GameplayStates"; gOpts[2] = "FocusStates"; gOpts[3] = "CheckStates";
                for (int gi = 0; gi < 4; gi += 1) {
                    string capG = gOpts[gi];
                    var mi = new MenuItem(capG);
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self._xamlNewVsmGroupDraft = capG;
                        self.SetDropdownButtonLabel(grpDropBtn, capG, "Theme.TextSecondary");
                    };
                    cm.AddItem(mi);
                }
                self._vsmGroupMenu = cm;
                cm.PlacementTarget = grpDropBtn;
                cm.IsOpen = true;
            };
            var stBox = this.MakeCompactXamlTextBox(this._xamlNewVsmStateDraft, "New State...", 12.0f);
            var btnAddSt = this.MakeIconButton("add", "Add VisualState to VisualStateGroup", "Theme.Transparent", "Theme.AccentHover", "");
            btnAddSt.Width = 24.0f;
            btnAddSt.Height = 24.0f;
            this.MarkButtonLocalChrome(btnAddSt);
            UIElement.SetGridColumn(grpDropBtn, 0);
            UIElement.SetGridColumn(stBox, 1);
            UIElement.SetGridColumn(btnAddSt, 2);

            btnAddSt.Click += (object s, RoutedEventArgs e) => {
                string gName = (self._xamlNewVsmGroupDraft == null || self._xamlNewVsmGroupDraft.Trim().Length == 0) ? "CommonStates" : self._xamlNewVsmGroupDraft.Trim();
                string sName = stBox.Text == null ? "" : stBox.Text.Trim();
                if (sName.Length == 0) { return; }
                self._xamlNewVsmGroupDraft = gName;
                self._xamlNewVsmStateDraft = "";
                self._xamlActiveVsmGroup = gName;
                self._xamlActiveVsmState = sName;
                string enc = self.EncodePayloadPair("extra.groupName", gName) +
                             self.EncodePayloadPair("textPayload", sName) +
                             self.EncodePayloadPair("extra.transitionSec", self._xamlVsmTransitionSec);
                self.DispatchCommand("xaml_vsm_add_state", enc);
            };
            stBox.KeyDown += (object s, KeyEventArgs ke) => {
                if (ke.Key == KeyCode.Enter) {
                    string gName = (self._xamlNewVsmGroupDraft == null || self._xamlNewVsmGroupDraft.Trim().Length == 0) ? "CommonStates" : self._xamlNewVsmGroupDraft.Trim();
                    string sName = stBox.Text == null ? "" : stBox.Text.Trim();
                    if (sName.Length > 0) {
                        self._xamlNewVsmGroupDraft = gName;
                        self._xamlNewVsmStateDraft = "";
                        self._xamlActiveVsmGroup = gName;
                        self._xamlActiveVsmState = sName;
                        string enc = self.EncodePayloadPair("extra.groupName", gName) +
                                     self.EncodePayloadPair("textPayload", sName) +
                                     self.EncodePayloadPair("extra.transitionSec", self._xamlVsmTransitionSec);
                        self.DispatchCommand("xaml_vsm_add_state", enc);
                    }
                    ke.Handled = true;
                }
            };
            addStateRow.AddChild(grpDropBtn);
            addStateRow.AddChild(stBox);
            addStateRow.AddChild(btnAddSt);
            this._xamlStatesBody.AddChild(addStateRow);

            // Base (Default Unmodified Layout) Explicit Exit Row
            bool isBaseActive = (this._xamlActiveVsmState == "Base" && !this._xamlVsmRecording);
            var baseBtn = new Button();
            var baseRow = new StackPanel();
            baseRow.Orientation = Orientation.Horizontal;
            baseRow.Spacing = 6.0f;
            baseRow.VerticalAlignment = VerticalAlignment.Center;
            baseRow.IsHitTestVisible = false;
            baseRow.AddChild(this.MakeVectorIcon("layers", 10.5f, isBaseActive ? "Theme.AccentHover" : "Theme.TextMuted"));
            var baseLbl = new TextBlock("Base  ·  Default Layout (Reset States)");
            baseLbl.FontSize = 11.5f;
            baseLbl.FontWeight = isBaseActive ? "SemiBold" : "Normal";
            baseLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(baseLbl, isBaseActive ? "Theme.TextPrimary" : "Theme.TextSecondary");
            baseRow.AddChild(baseLbl);
            baseBtn.SetContent(baseRow);
            baseBtn.Height = 24.0f;
            baseBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            baseBtn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            baseBtn.CornerRadius = new CornerRadius(3.5f);
            baseBtn.BorderThickness = new Thickness(isBaseActive ? 1.5f : 1.0f);
            this.BindThemeBorder(baseBtn, isBaseActive ? "Theme.Accent" : "Theme.BorderSubtle");
            this.BindThemeBackground(baseBtn, isBaseActive ? "Theme.BgSelected" : "Theme.BgHeader");
            this.MarkButtonLocalChrome(baseBtn);
            baseBtn.Click += (object s, RoutedEventArgs e) => {
                self._xamlVsmRecording = false;
                self._xamlSbScrubPreviewActive = false;
                self._xamlActiveVsmState = "Base";
                self.ClearAllActiveVsmGroupStates();
                string bEnc = self.EncodePayloadPair("textPayload", "Base") +
                              self.EncodePayloadPair("extra.recording", "0");
                self.DispatchCommand("xaml_vsm_preview_state", bEnc);
                self.SyncAllRecordingChrome();
                self.RebuildXamlStatesAndResourcesUi();
                self.SyncXamlInspectorPlayheadValues();
                self.RefreshStatusBarForActiveContext();
            };
            this._xamlStatesBody.AddChild(baseBtn);

            string[] defaultStates = new string[5];
            defaultStates[0] = "Normal";
            defaultStates[1] = "MouseOver";
            defaultStates[2] = "Pressed";
            defaultStates[3] = "Disabled";
            defaultStates[4] = "CombatAlert";

            int count = this._xamlStateNames.Length > 0 ? this._xamlStateNames.Length : defaultStates.Length;
            var uniqueGroups = new string[0];
            for (int gi = 0; gi < count; gi += 1) {
                string gCand = this._xamlStateNames.Length > 0 ? this._xamlStateGroups[gi] : (gi < 4 ? "CommonStates" : "GameplayStates");
                bool seenG = false;
                for (int ug = 0; ug < uniqueGroups.Length; ug += 1) {
                    if (uniqueGroups[ug] == gCand) { seenG = true; break; }
                }
                if (!seenG) { uniqueGroups.Push(gCand); }
            }

            for (int ug = 0; ug < uniqueGroups.Length; ug += 1) {
                string grpName = uniqueGroups[ug];
                string capHeaderGroup = grpName;
                bool isCollapsed = this.IsVsmGroupCollapsed(grpName);
                int grpStateCount = 0;
                for (int ci = 0; ci < count; ci += 1) {
                    string cg = this._xamlStateNames.Length > 0 ? this._xamlStateGroups[ci] : (ci < 4 ? "CommonStates" : "GameplayStates");
                    if (cg == grpName) { grpStateCount += 1; }
                }
                string grpActiveSt = this.GetActiveVsmStateForGroup(grpName);
                if (grpActiveSt.Length == 0 && this._xamlActiveVsmGroup == grpName && this._xamlActiveVsmState != "Base") {
                    grpActiveSt = this._xamlActiveVsmState;
                }

                var grpHdrBtn = new Button();
                var grpHdrGrid = new Grid();
                grpHdrGrid.SetColumnDefinitions("Auto,*,Auto");
                grpHdrGrid.ColumnSpacing = 5.0f;
                grpHdrGrid.IsHitTestVisible = false;
                var chevIcon = this.MakeVectorIcon(isCollapsed ? "chevron_right" : "chevron_down", 9.5f, "Theme.TextMuted");
                UIElement.SetGridColumn(chevIcon, 0);
                var grpHdrTb = new TextBlock(grpName + " (" + EditorMath.IntToStr(grpStateCount) + ")");
                grpHdrTb.FontSize = 11.0f;
                grpHdrTb.FontWeight = "SemiBold";
                grpHdrTb.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(grpHdrTb, "Theme.TextSecondary");
                UIElement.SetGridColumn(grpHdrTb, 1);
                grpHdrGrid.AddChild(chevIcon);
                grpHdrGrid.AddChild(grpHdrTb);
                if (grpActiveSt.Length > 0 && grpActiveSt != "Normal") {
                    var orthoPill = new Border();
                    orthoPill.CornerRadius = new CornerRadius(3.0f);
                    orthoPill.Padding = new Thickness(4.0f, 0.5f, 4.0f, 0.5f);
                    this.BindThemeBackground(orthoPill, "Theme.AccentSubtle");
                    var orthoTb = new TextBlock("● " + grpActiveSt);
                    orthoTb.FontSize = 10.0f;
                    this.BindThemeForeground(orthoTb, "Theme.AccentHover");
                    orthoPill.Child = orthoTb;
                    UIElement.SetGridColumn(orthoPill, 2);
                    grpHdrGrid.AddChild(orthoPill);
                }
                grpHdrBtn.SetContent(grpHdrGrid);
                grpHdrBtn.Height = 22.0f;
                grpHdrBtn.HorizontalContentAlignment = HorizontalAlignment.Stretch;
                grpHdrBtn.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
                grpHdrBtn.CornerRadius = new CornerRadius(3.0f);
                grpHdrBtn.BorderThickness = new Thickness(0.0f);
                this.BindThemeBackground(grpHdrBtn, "Theme.Transparent");
                this.BindThemeBorder(grpHdrBtn, "Theme.Transparent");
                this.MarkButtonLocalChrome(grpHdrBtn);
                grpHdrBtn.Click += (object s, RoutedEventArgs e) => {
                    self.ToggleVsmGroupCollapsed(capHeaderGroup);
                    self.RebuildXamlStatesAndResourcesUi();
                };
                this._xamlStatesBody.AddChild(grpHdrBtn);

                if (isCollapsed) { continue; }

                for (int i = 0; i < count; i += 1) {
                    string rowGrp = this._xamlStateNames.Length > 0 ? this._xamlStateGroups[i] : (i < 4 ? "CommonStates" : "GameplayStates");
                    if (rowGrp != grpName) { continue; }
                    string stName = this._xamlStateNames.Length > 0 ? this._xamlStateNames[i] : defaultStates[i];
                    string durLbl = (this._xamlStateDurations.Length > i && this._xamlStateDurations[i].Length > 0)
                        ? this._xamlStateDurations[i]
                        : this._xamlVsmTransitionSec;
                    string capState = stName;
                    string capGroup = rowGrp;
                    bool primaryActive = (this._xamlActiveVsmState == stName && (this._xamlActiveVsmGroup == rowGrp || this._xamlActiveVsmGroup.Length == 0));
                    bool orthoActive = (!primaryActive && this._xamlActiveVsmState != "Base" && grpActiveSt == stName && stName != "Normal");
                    bool active = primaryActive || orthoActive;

                    var itemGrid = new Grid();
                    itemGrid.SetColumnDefinitions("*,22");
                    itemGrid.ColumnSpacing = 3.0f;
                    itemGrid.Margin = new Thickness(8.0f, 0.0f, 0.0f, 0.0f);

                    var stBtn = new Button();
                    var stRow = new StackPanel();
                    stRow.Orientation = Orientation.Horizontal;
                    stRow.Spacing = 5.0f;
                    stRow.VerticalAlignment = VerticalAlignment.Center;
                    stRow.IsHitTestVisible = false;
                    if (primaryActive) {
                        stRow.AddChild(this.MakeVectorIcon(this._xamlVsmRecording ? "record_dot" : "chevron_right", 9.5f, this._xamlVsmRecording ? "Theme.TextOnAccent" : "Theme.AccentHover"));
                    } else if (orthoActive) {
                        stRow.AddChild(this.MakeVectorIcon("check", 9.5f, "Theme.AccentHover"));
                    }
                    var stLbl = new TextBlock(stName + "   (" + durLbl + ")");
                    stLbl.FontSize = 11.5f;
                    stLbl.FontWeight = active ? "SemiBold" : "Normal";
                    stLbl.VerticalAlignment = VerticalAlignment.Center;
                    this.BindThemeForeground(stLbl, primaryActive ? (this._xamlVsmRecording ? "Theme.TextOnAccent" : "Theme.TextPrimary") : (orthoActive ? "Theme.AccentHover" : "Theme.TextSecondary"));
                    stRow.AddChild(stLbl);
                    stBtn.SetContent(stRow);
                    stBtn.Height = 23.0f;
                    stBtn.FontSize = 11.5f;
                    stBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
                    stBtn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
                    stBtn.CornerRadius = new CornerRadius(3.5f);
                    stBtn.BorderThickness = active && !(primaryActive && this._xamlVsmRecording) ? new Thickness(2.0f, 0.0f, 0.0f, 0.0f) : new Thickness(0.0f);
                    this.BindThemeBorder(stBtn, active && !(primaryActive && this._xamlVsmRecording) ? "Theme.Accent" : "Theme.Transparent");
                    this.BindThemeBackground(stBtn, primaryActive ? (this._xamlVsmRecording ? "Theme.Danger" : "Theme.BgSelected") : (orthoActive ? "Theme.BgHeader" : "Theme.BgSurface"));
                    this.BindThemeForeground(stBtn, active ? "Theme.TextPrimary" : "Theme.TextSecondary");
                    this.MarkButtonLocalChrome(stBtn);
                    stBtn.Click += (object s, RoutedEventArgs e) => {
                        self._xamlActiveVsmGroup = capGroup;
                        self._xamlActiveVsmState = capState;
                        self._xamlNewVsmGroupDraft = capGroup;
                        self.SetActiveVsmStateForGroup(capGroup, capState);
                        self._xamlSbName = capState + "_Transition";
                        self.SyncStoryboardTitleVisual();
                        if (!self._xamlVsmRecording && capState == "Normal") {
                            self._xamlSbScrubPreviewActive = false;
                        }
                        string prevEnc = self.EncodePayloadPair("extra.groupName", capGroup) +
                                         self.EncodePayloadPair("textPayload", capState) +
                                         self.EncodePayloadPair("extra.composeGroups", "1") +
                                         self.EncodePayloadPair("extra.snapInstant", self._xamlVsmSnapInstant ? "1" : "0") +
                                         self.EncodePayloadPair("extra.recording", self._xamlVsmRecording ? "1" : "0");
                        self.DispatchCommand("xaml_vsm_preview_state", prevEnc);
                        self.SyncAllRecordingChrome();
                        self.RebuildXamlStatesAndResourcesUi();
                        self.SyncXamlInspectorPlayheadValues();
                        self.RefreshStatusBarForActiveContext();
                    };
                    UIElement.SetGridColumn(stBtn, 0);

                    var btnRemSt = this.MakeIconButton("close", "Remove VisualState '" + stName + "'", "Theme.Transparent", "Theme.TextMuted", "");
                    btnRemSt.Width = 22.0f;
                    btnRemSt.Height = 23.0f;
                    btnRemSt.BorderThickness = new Thickness(0.0f);
                    this.BindThemeBorder(btnRemSt, "Theme.Transparent");
                    this.SetPureIconButtonContent(btnRemSt, "close", "Theme.TextMuted", 10.0f);
                    this.MarkButtonLocalChrome(btnRemSt);
                    btnRemSt.Click += (object s, RoutedEventArgs e) => {
                        string remEnc = self.EncodePayloadPair("extra.groupName", capGroup) +
                                        self.EncodePayloadPair("textPayload", capState);
                        self.DispatchCommand("xaml_vsm_remove_state", remEnc);
                    };
                    UIElement.SetGridColumn(btnRemSt, 1);

                    itemGrid.AddChild(stBtn);
                    itemGrid.AddChild(btnRemSt);
                    this._xamlStatesBody.AddChild(itemGrid);
                }
            }
        }

        this.RebuildXamlTriggersUi();

        if (this._xamlResourcesBody != null) {
            this.ClearPanelChildrenSafely(this._xamlResourcesBody);
            if (this._xamlResKeys == null || this._xamlResKeys.Length == 0) {
                var emptyTb = new TextBlock("No <Resources>, App.xaml, or MergedDictionaries keys indexed yet.");
                emptyTb.FontSize = 11.5f;
                emptyTb.TextWrapping = TextWrapping.Wrap;
                this.BindThemeForeground(emptyTb, "Theme.TextMuted");
                this._xamlResourcesBody.AddChild(emptyTb);
            } else {
                for (int pass = 0; pass < 2; pass += 1) {
                    bool wantColorGroup = (pass == 0);
                    bool addedHdr = false;
                    for (int ri = 0; ri < this._xamlResKeys.Length; ri += 1) {
                        string rKey = this._xamlResKeys[ri];
                        string rKind = this._xamlResKinds[ri];
                        string rVal = this._xamlResValues[ri];
                        bool isCol = this.IsColorOrBrushResourceItem(rKind, rVal);
                        if (isCol != wantColorGroup) { continue; }
                        if (!addedHdr) {
                            var grpLbl = new TextBlock(wantColorGroup ? "DESIGN TOKENS · COLORS & BRUSHES" : "STYLES, TEMPLATES & METRICS");
                            grpLbl.FontSize = 10.0f;
                            grpLbl.FontWeight = "SemiBold";
                            grpLbl.Margin = new Thickness(2.0f, pass == 0 ? 0.0f : 4.0f, 0.0f, 1.0f);
                            this.BindThemeForeground(grpLbl, "Theme.TextMuted");
                            this._xamlResourcesBody.AddChild(grpLbl);
                            addedHdr = true;
                        }
                        string rScope = (this._xamlResScopes != null && ri < this._xamlResScopes.Length) ? this._xamlResScopes[ri] : "Local";
                        string rFile = (this._xamlResFiles != null && ri < this._xamlResFiles.Length) ? this._xamlResFiles[ri] : "";
                        int rLine = (this._xamlResLines != null && ri < this._xamlResLines.Length) ? this._xamlResLines[ri] : 1;
                        int useCnt = (this._xamlResUsageCounts != null && ri < this._xamlResUsageCounts.Length) ? this._xamlResUsageCounts[ri] : 0;
                        string capKey = rKey;
                        string capKind = rKind;
                        string capVal = rVal;
                        string capFile = rFile;
                        int capLine = rLine;

                        var resRow = new Grid();
                        resRow.SetColumnDefinitions("16,Auto,*,Auto,Auto,Auto");
                        resRow.ColumnSpacing = 4.0f;

                        var swatch = new Border();
                        swatch.Width = 14.0f;
                        swatch.Height = 14.0f;
                        swatch.CornerRadius = new CornerRadius(3.0f);
                        swatch.BorderThickness = new Thickness(1.0f);
                        this.BindThemeBorder(swatch, "Theme.Border");
                        if (rVal.StartsWith("#") && (rVal.Length == 7 || rVal.Length == 9)) {
                            swatch.Background = new SolidColorBrush(rVal);
                        } else {
                            this.BindThemeBackground(swatch, isCol ? "Theme.Accent" : "Theme.Purple");
                        }
                        swatch.VerticalAlignment = VerticalAlignment.Center;
                        if (isCol) {
                            swatch.SetToolTip("Click to edit Design Token color '" + rKey + "' in-place");
                            swatch.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                                self.OpenResourceTokenColorMenu(swatch, capKey, capVal);
                                if (e != null) { e.Handled = true; }
                            };
                        }
                        UIElement.SetGridColumn(swatch, 0);

                        string scopeFg = "Theme.AccentHover";
                        if (rScope == "App") { scopeFg = "Theme.Purple"; }
                        else if (rScope == "Merged") { scopeFg = "Theme.Warning"; }
                        var scopeBadge = new Border();
                        scopeBadge.CornerRadius = new CornerRadius(3.0f);
                        scopeBadge.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
                        scopeBadge.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeBackground(scopeBadge, "Theme.BgInput");
                        var scopeTb = new TextBlock(rScope);
                        scopeTb.FontSize = 11.0f;
                        scopeTb.FontWeight = "SemiBold";
                        this.BindThemeForeground(scopeTb, scopeFg);
                        scopeBadge.Child = scopeTb;
                        UIElement.SetGridColumn(scopeBadge, 1);

                        var lbl = new TextBlock(rKey + (rVal.StartsWith("#") ? ("  " + rVal) : (" · " + rKind)));
                        lbl.FontSize = 11.5f;
                        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
                        lbl.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeForeground(lbl, "Theme.TextPrimary");
                        UIElement.SetGridColumn(lbl, 2);

                        var usePill = new TextBlock("×" + EditorMath.IntToStr(useCnt));
                        usePill.FontSize = 10.5f;
                        usePill.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeForeground(usePill, useCnt > 0 ? "Theme.Info" : "Theme.TextMuted");
                        UIElement.SetGridColumn(usePill, 3);

                        var gotoBtn = this.MakeIconButton("goto_code", "Jump to Resource Definition '" + rKey + "'", "Theme.BgInput", "Theme.AccentHover", "");
                        gotoBtn.Width = 22.0f;
                        gotoBtn.Height = 22.0f;
                        this.MarkButtonLocalChrome(gotoBtn);
                        gotoBtn.Click += (object s, RoutedEventArgs e) => {
                            string gEnc = self.EncodePayloadPair("textPayload", capKey) +
                                          self.EncodePayloadPair("assetPath", capFile) +
                                          self.EncodePayloadPair("codeLine", EditorMath.IntToStr(capLine));
                            self.DispatchCommand("xaml_goto_resource", gEnc);
                        };
                        UIElement.SetGridColumn(gotoBtn, 4);

                        var applyBtn = this.MakeTinyButton("Apply", "Apply '" + rKey + "' to Selected Element", "Theme.BgInput", "Theme.Success", "");
                        applyBtn.Height = 22.0f;
                        applyBtn.FontSize = 11.5f;
                        this.MarkButtonLocalChrome(applyBtn);
                        applyBtn.Click += (object s, RoutedEventArgs e) => {
                            self.ApplyXamlResourceTokenToSelected(capKey, capKind);
                        };
                        UIElement.SetGridColumn(applyBtn, 5);

                        resRow.AddChild(swatch);
                        resRow.AddChild(scopeBadge);
                        resRow.AddChild(lbl);
                        resRow.AddChild(usePill);
                        resRow.AddChild(gotoBtn);
                        resRow.AddChild(applyBtn);
                        this._xamlResourcesBody.AddChild(resRow);
                    }
                }
            }
        }
        this.SyncXamlStatesScrollBarAutoHide();
    }

    // ========================================================================
    // Multi-Keyframe UI Storyboard & Per-Track KeySpline Editor
    // ========================================================================
    public void InitDefaultStoryboardTracks() {
        this._sbTrackTargets = new string[0];
        this._sbTrackProps = new string[0];
        this._sbTrackKinds = new string[0];
        this._sbTrackKeysSpecs = new string[0];
        this._sbTrackSplineSpecs = new string[0];
        this._sbTrackStarts = new float[0];
        this._sbTrackEnds = new float[0];
        this._sbTrackFroms = new float[0];
        this._sbTrackTos = new float[0];
        this._sbHasDomTracks = false;
        this._sbSelectedTrackIdx = 0;
        this._sbSelectedKeyIdx = 0;
        this._sbSelectedKeyIsEnd = false;
    }

    public string FormatFixed2(float v) {
        int scaled = EditorMath.RoundToInt(v * 100.0f);
        string sign = scaled < 0 ? "-" : "";
        int absV = scaled < 0 ? -scaled : scaled;
        int whole = absV / 100;
        int frac = absV % 100;
        string fracStr = frac < 10 ? ("0" + EditorMath.IntToStr(frac)) : EditorMath.IntToStr(frac);
        return sign + EditorMath.IntToStr(whole) + "." + fracStr;
    }

    public string FormatCurrentSplineSpec() {
        return this.FormatFixed2(this._sbBezX1) + "," +
               this.FormatFixed2(this._sbBezY1) + "," +
               this.FormatFixed2(this._sbBezX2) + "," +
               this.FormatFixed2(this._sbBezY2);
    }

    public void ParseSplineQuad(string splineSpec, ref float x1, ref float y1, ref float x2, ref float y2) {
        x1 = 0.22f; y1 = 1.00f; x2 = 0.36f; y2 = 1.00f;
        if (splineSpec == null || splineSpec.Length == 0) { return; }
        string norm = splineSpec.Replace(" ", ",");
        string[] parts = norm.Split(",");
        var nums = new float[0];
        for (int i = 0; i < parts.Length; i += 1) {
            if (parts[i].Trim().Length > 0) {
                nums.Push(ParseUtil.ParseFloat(parts[i].Trim(), 0.0f));
            }
        }
        if (nums.Length >= 4) {
            x1 = Math.Clampf(nums[0], 0.0f, 1.0f);
            y1 = Math.Clampf(nums[1], -0.5f, 1.6f);
            x2 = Math.Clampf(nums[2], 0.0f, 1.0f);
            y2 = Math.Clampf(nums[3], -0.5f, 1.6f);
        }
    }

    public void LoadSplineFromTrack(int trackIdx) {
        if (this._sbTrackSplineSpecs == null || trackIdx < 0 || trackIdx >= this._sbTrackSplineSpecs.Length) { return; }
        float x1 = 0.22f; float y1 = 1.00f; float x2 = 0.36f; float y2 = 1.00f;
        this.ParseSplineQuad(this._sbTrackSplineSpecs[trackIdx], ref x1, ref y1, ref x2, ref y2);
        this._sbBezX1 = x1;
        this._sbBezY1 = y1;
        this._sbBezX2 = x2;
        this._sbBezY2 = y2;
        if (Math.Absf(x1 - 0.33f) < 0.02f && Math.Absf(y1 - 0.33f) < 0.02f) { this._xamlSbEasingPreset = "Linear"; }
        else if (Math.Absf(x1 - 0.22f) < 0.02f && Math.Absf(y1 - 1.00f) < 0.02f && Math.Absf(x2 - 0.36f) < 0.02f) { this._xamlSbEasingPreset = "CubicOut"; }
        else if (Math.Absf(x1 - 0.42f) < 0.02f && Math.Absf(y1 - 0.00f) < 0.02f && Math.Absf(x2 - 0.58f) < 0.02f) { this._xamlSbEasingPreset = "EaseInOut"; }
        else if (Math.Absf(x1 - 0.34f) < 0.02f && Math.Absf(y1 - 1.32f) < 0.02f) { this._xamlSbEasingPreset = "BackOut"; }
        else if (Math.Absf(x1 - 0.18f) < 0.02f && Math.Absf(y1 - 1.38f) < 0.02f) { this._xamlSbEasingPreset = "Spring"; }
        else { this._xamlSbEasingPreset = "Custom"; }
        this.SyncEasingPresetButtons();
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
    }

    public void ParseTrackKeys(string keysSpec, string trackKind, ref float[] outTimes, ref string[] outVals) {
        outTimes = new float[0];
        outVals = new string[0];
        if (keysSpec != null && keysSpec.Length > 0) {
            string[] pairs = keysSpec.Split(",");
            for (int i = 0; i < pairs.Length; i += 1) {
                string tok = pairs[i].Trim();
                int colon = tok.IndexOf(":");
                if (colon > 0 && colon + 1 <= tok.Length) {
                    float t = Math.Maxf(0.0f, ParseUtil.ParseFloat(tok.Substring(0, colon).Trim(), 0.0f));
                    string v = tok.Substring(colon + 1).Trim();
                    outTimes.Push(t);
                    outVals.Push(v);
                }
            }
        }
        if (outTimes.Length == 0) {
            outTimes.Push(0.0f);
            outTimes.Push(0.35f);
            if (trackKind == "Color") {
                outVals.Push("#FF1E2636");
                outVals.Push("#FF2563EB");
            } else if (trackKind == "Discrete") {
                outVals.Push("Visible");
                outVals.Push("Collapsed");
            } else {
                outVals.Push("0.00");
                outVals.Push("1.00");
            }
        }
        // Insertion sort by keyframe time ascending
        for (int i = 1; i < outTimes.Length; i += 1) {
            float kt = outTimes[i];
            string kv = outVals[i];
            int j = i - 1;
            while (j >= 0 && outTimes[j] > kt) {
                outTimes[j + 1] = outTimes[j];
                outVals[j + 1] = outVals[j];
                j -= 1;
            }
            outTimes[j + 1] = kt;
            outVals[j + 1] = kv;
        }
    }

    public string EncodeTrackKeys(float[] times, string[] vals) {
        if (times == null || vals == null || times.Length == 0) { return "0.00:0.00,0.35:1.00"; }
        string acc = "";
        for (int i = 0; i < times.Length && i < vals.Length; i += 1) {
            if (i > 0) { acc = acc + ","; }
            acc = acc + this.FormatFixed2(times[i]) + ":" + vals[i];
        }
        return acc;
    }

    public void CommitTrackKeysAt(int trackIdx, float[] times, string[] vals) {
        if (this._sbTrackTargets == null || trackIdx < 0 || trackIdx >= this._sbTrackTargets.Length) { return; }
        this._sbTrackKeysSpecs[trackIdx] = this.EncodeTrackKeys(times, vals);
        if (times.Length > 0) {
            this._sbTrackStarts[trackIdx] = times[0];
            this._sbTrackEnds[trackIdx] = times[times.Length - 1];
            this._sbTrackFroms[trackIdx] = ParseUtil.ParseFloat(vals[0], 0.0f);
            this._sbTrackTos[trackIdx] = ParseUtil.ParseFloat(vals[vals.Length - 1], 1.0f);
        }
    }

    public float EvaluateCubicBezierWith(float t, float x1, float y1, float x2, float y2) {
        float u = Math.Clampf(t, 0.0f, 1.0f);
        float lo = 0.0f;
        float hi = 1.0f;
        float s = u;
        for (int it = 0; it < 8; it += 1) {
            float inv = 1.0f - s;
            float bx = 3.0f * inv * inv * s * x1 +
                       3.0f * inv * s * s * x2 +
                       s * s * s;
            if (bx < u) { lo = s; } else { hi = s; }
            s = (lo + hi) * 0.5f;
        }
        float invS = 1.0f - s;
        return 3.0f * invS * invS * s * y1 +
               3.0f * invS * s * s * y2 +
               s * s * s;
    }

    public float EvaluateStoryboardBezier(float t) {
        return this.EvaluateCubicBezierWith(t, this._sbBezX1, this._sbBezY1, this._sbBezX2, this._sbBezY2);
    }

    public string InterpolateHexColor(string hexA, string hexB, float t) {
        uint defCol = ParseUtil.PackArgb(255u, 37u, 99u, 235u);
        uint cA = ParseUtil.ParseHexColor((hexA == null || hexA.Length == 0) ? "#FF1E2636" : hexA, defCol);
        uint cB = ParseUtil.ParseHexColor((hexB == null || hexB.Length == 0) ? "#FF2563EB" : hexB, defCol);
        float a0 = (float)((cA / 16777216u) % 256u);
        float b0 = (float)((cA / 65536u) % 256u);
        float g0 = (float)((cA / 256u) % 256u);
        float r0 = (float)(cA % 256u);

        float a1 = (float)((cB / 16777216u) % 256u);
        float b1 = (float)((cB / 65536u) % 256u);
        float g1 = (float)((cB / 256u) % 256u);
        float r1 = (float)(cB % 256u);

        uint rOut = (uint)EditorMath.Clampi(EditorMath.RoundToInt(r0 + (r1 - r0) * t), 0, 255);
        uint gOut = (uint)EditorMath.Clampi(EditorMath.RoundToInt(g0 + (g1 - g0) * t), 0, 255);
        uint bOut = (uint)EditorMath.Clampi(EditorMath.RoundToInt(b0 + (b1 - b0) * t), 0, 255);
        uint aOut = (uint)EditorMath.Clampi(EditorMath.RoundToInt(a0 + (a1 - a0) * t), 0, 255);
        return ParseUtil.FormatArgbHex(ParseUtil.PackArgb(aOut, rOut, gOut, bOut));
    }

    public string EvaluateTrackValueStringAtTime(int trackIdx, float sec) {
        if (this._sbTrackTargets == null || trackIdx < 0 || trackIdx >= this._sbTrackTargets.Length) { return "0.00"; }
        string kind = (this._sbTrackKinds != null && trackIdx < this._sbTrackKinds.Length) ? this._sbTrackKinds[trackIdx] : "Double";
        string kSpec = (this._sbTrackKeysSpecs != null && trackIdx < this._sbTrackKeysSpecs.Length) ? this._sbTrackKeysSpecs[trackIdx] : "";
        float[] kt = new float[0];
        string[] kv = new string[0];
        this.ParseTrackKeys(kSpec, kind, ref kt, ref kv);
        int n = kt.Length;
        if (n == 0) { return "0.00"; }
        if (sec <= kt[0]) { return kv[0]; }
        if (kind == "Discrete") {
            string held = kv[0];
            for (int k = 0; k < n; k += 1) {
                if (sec >= kt[k]) { held = kv[k]; }
            }
            return held;
        }
        if (sec >= kt[n - 1]) { return kv[n - 1]; }

        int seg = 0;
        for (int k = 0; k + 1 < n; k += 1) {
            if (sec >= kt[k] && sec <= kt[k + 1]) {
                seg = k;
                break;
            }
        }
        float dt = Math.Maxf(0.01f, kt[seg + 1] - kt[seg]);
        float rawNorm = Math.Clampf((sec - kt[seg]) / dt, 0.0f, 1.0f);
        float x1 = 0.22f; float y1 = 1.00f; float x2 = 0.36f; float y2 = 1.00f;
        if (this._sbTrackSplineSpecs != null && trackIdx < this._sbTrackSplineSpecs.Length) {
            this.ParseSplineQuad(this._sbTrackSplineSpecs[trackIdx], ref x1, ref y1, ref x2, ref y2);
        }
        float eased = this.EvaluateCubicBezierWith(rawNorm, x1, y1, x2, y2);
        if (kind == "Color") {
            return this.InterpolateHexColor(kv[seg], kv[seg + 1], Math.Clampf(eased, 0.0f, 1.0f));
        }
        float v0 = ParseUtil.ParseFloat(kv[seg], 0.0f);
        float v1 = ParseUtil.ParseFloat(kv[seg + 1], 1.0f);
        return this.FormatFixed2(v0 + (v1 - v0) * eased);
    }

    public string FormatCompactStoryboardTitle(string rawName) {
        if (rawName == null || rawName.Length == 0) { return "Normal"; }
        if (rawName.EndsWith("_Transition") && rawName.Length > 11) {
            return rawName.Substring(0, rawName.Length - 11);
        }
        return rawName;
    }

    public void SyncStoryboardTitleVisual() {
        if (this._xamlSbTitleText == null) { return; }
        string fullName = (this._xamlSbName != null && this._xamlSbName.Length > 0) ? this._xamlSbName : "Normal_Transition";
        this._xamlSbTitleText.Text = this.FormatCompactStoryboardTitle(fullName);
        this._xamlSbTitleText.SetToolTip(fullName);
    }

    public void UpdateStoryboardTimeReadout() {
        if (this._xamlSbTimeReadout != null) {
            this._xamlSbTimeReadout.Text = this.FormatFixed2(this._xamlSbPlayheadSec) + "/" + this.FormatFixed2(this._xamlSbDurationSec) + "s";
        }
    }

    public void SyncStoryboardKeyValueBox() {
        if (this._xamlSbKeyValBox == null) { return; }
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) {
            this._suppressSbKeyValBox = true;
            this._xamlSbKeyValBox.Text = "";
            this._suppressSbKeyValBox = false;
            return;
        }
        int idx = EditorMath.Clampi(this._sbSelectedTrackIdx, 0, this._sbTrackTargets.Length - 1);
        string kind = (this._sbTrackKinds != null && idx < this._sbTrackKinds.Length) ? this._sbTrackKinds[idx] : "Double";
        string kSpec = (this._sbTrackKeysSpecs != null && idx < this._sbTrackKeysSpecs.Length) ? this._sbTrackKeysSpecs[idx] : "";
        float[] kt = new float[0];
        string[] kv = new string[0];
        this.ParseTrackKeys(kSpec, kind, ref kt, ref kv);
        int kIdx = EditorMath.Clampi(this._sbSelectedKeyIdx, 0, EditorMath.Maxi(0, kv.Length - 1));
        this._sbSelectedKeyIdx = kIdx;
        this._sbSelectedKeyIsEnd = (kIdx > 0);
        this._suppressSbKeyValBox = true;
        this._xamlSbKeyValBox.Text = kv.Length > 0 ? kv[kIdx] : "0.00";
        this._suppressSbKeyValBox = false;
    }

    public string NormalizeStoryboardPropKey(string rawProp) {
        if (rawProp == null || rawProp.Length == 0) { return ""; }
        string s = rawProp.Trim();
        if (s.StartsWith("(") && s.EndsWith(")")) {
            s = s.Substring(1, s.Length - 2);
        }
        if (s.Contains("SolidColorBrush.Color")) {
            int dot = s.IndexOf(".");
            int paren = s.IndexOf(")");
            if (dot >= 0 && paren > dot) {
                s = s.Substring(dot + 1, paren - dot - 1);
            }
        }
        if (s.EndsWith(".Color")) {
            s = s.Substring(0, s.Length - 6);
        }
        if (s.Contains("ScaleTransform.ScaleX")) { return "ScaleX"; }
        if (s.Contains("ScaleTransform.ScaleY")) { return "ScaleY"; }
        if (s.Contains("TranslateTransform.X")) { return "TranslateX"; }
        if (s.Contains("TranslateTransform.Y")) { return "TranslateY"; }
        if (s.Contains("RotateTransform.Angle")) { return "RotateAngle"; }
        if (s == "Rotation" || s == "Angle") { return "RotateAngle"; }
        if (s.StartsWith("UIElement.") || s.StartsWith("FrameworkElement.") || s.StartsWith("Control.") || s.StartsWith("Shape.")) {
            int d = s.IndexOf(".");
            if (d >= 0 && d + 1 < s.Length) {
                s = s.Substring(d + 1);
            }
        }
        return s;
    }

    public bool StoryboardPropMatches(string trackProp, string inspProp) {
        string a = this.NormalizeStoryboardPropKey(trackProp);
        string b = this.NormalizeStoryboardPropKey(inspProp);
        if (a.Length == 0 || b.Length == 0) { return false; }
        if (a == b) { return true; }
        if (b == "RenderTransform" &&
            (a == "ScaleX" || a == "ScaleY" || a == "Scale" || a == "TranslateX" || a == "TranslateY" || a == "RotateAngle")) {
            return true;
        }
        return false;
    }

    public int FindActiveStoryboardTrackIndex(string elemName, string propName) {
        if (this._sbTrackTargets == null || this._sbTrackProps == null || this._sbTrackTargets.Length == 0) { return -1; }
        string wantName = elemName == null ? "" : elemName.Trim();
        for (int i = 0; i < this._sbTrackTargets.Length && i < this._sbTrackProps.Length; i += 1) {
            if (!this.StoryboardPropMatches(this._sbTrackProps[i], propName)) { continue; }
            string tgt = this._sbTrackTargets[i] == null ? "" : this._sbTrackTargets[i].Trim();
            if (wantName.Length > 0 && tgt == wantName) {
                return i;
            }
            if (wantName.Length == 0 && tgt.Length == 0) {
                return i;
            }
        }
        return -1;
    }

    public bool IsStoryboardLiveEvalActive() {
        return this._xamlVsmRecording || this._xamlSbPlaying || this._xamlSbScrubPreviewActive;
    }

    public int TryEvalActiveStoryboardProperty(string elemName, string propName, ref string outVal, ref string outSbName) {
        outVal = "";
        outSbName = (this._xamlSbName != null && this._xamlSbName.Length > 0) ? this._xamlSbName : "Storyboard";
        int idx = this.FindActiveStoryboardTrackIndex(elemName, propName);
        if (idx < 0) { return 0; }
        string kind = (this._sbTrackKinds != null && idx < this._sbTrackKinds.Length) ? this._sbTrackKinds[idx] : "Double";
        string kSpec = (this._sbTrackKeysSpecs != null && idx < this._sbTrackKeysSpecs.Length) ? this._sbTrackKeysSpecs[idx] : "";
        float[] kt = new float[0];
        string[] kv = new string[0];
        this.ParseTrackKeys(kSpec, kind, ref kt, ref kv);
        for (int k = 0; k < kt.Length; k += 1) {
            if (Math.Absf(kt[k] - this._xamlSbPlayheadSec) <= 0.015f) {
                outVal = kv[k];
                return 2;
            }
        }
        outVal = this.EvaluateTrackValueStringAtTime(idx, this._xamlSbPlayheadSec);
        return 1;
    }

    public string InferStoryboardTrackKind(string propName, string valStr) {
        string pn = propName == null ? "" : propName;
        string vs = valStr == null ? "" : valStr.Trim();
        if (this.IsBrushOrColorXamlProp(pn) || vs.StartsWith("#")) {
            return "Color";
        }
        if (pn == "Visibility" || vs == "Visible" || vs == "Collapsed" || vs == "Hidden" ||
            vs == "True" || vs == "False" || vs == "true" || vs == "false") {
            return "Discrete";
        }
        return "Double";
    }

    public void UpsertLocalStoryboardTrackKeyframe(string elemName, string propName, string valStr, float timeSec) {
        if (this._sbTrackTargets == null) {
            this.InitDefaultStoryboardTracks();
        }
        float tIns = (float)EditorMath.RoundToInt(Math.Clampf(timeSec, 0.0f, Math.Maxf(0.1f, this._xamlSbDurationSec)) * 100.0f) * 0.01f;
        if (tIns > this._xamlSbDurationSec) {
            this._xamlSbDurationSec = tIns;
        }
        string cleanVal = valStr == null ? "" : valStr.Trim();
        int idx = this.FindActiveStoryboardTrackIndex(elemName, propName);
        if (idx < 0) {
            string kind = this.InferStoryboardTrackKind(propName, cleanVal);
            string trackProp = (kind == "Color" && !propName.EndsWith(".Color")) ? (propName + ".Color") : propName;
            if (cleanVal.Length == 0) {
                if (kind == "Color") { cleanVal = "#FF007ACC"; }
                else if (kind == "Discrete") { cleanVal = "Visible"; }
                else { cleanVal = "1.00"; }
            }
            string vNorm = cleanVal;
            if (kind == "Double") {
                vNorm = this.FormatFixed2(ParseUtil.ParseFloat(cleanVal, 1.0f));
            }
            string kSpec = this.FormatFixed2(tIns) + ":" + vNorm;
            this._sbTrackTargets.Push(elemName == null ? "" : elemName);
            this._sbTrackProps.Push(trackProp);
            this._sbTrackKinds.Push(kind);
            this._sbTrackKeysSpecs.Push(kSpec);
            this._sbTrackSplineSpecs.Push(this.FormatCurrentSplineSpec());
            this._sbTrackStarts.Push(tIns);
            this._sbTrackEnds.Push(tIns);
            float fNum = ParseUtil.ParseFloat(vNorm, 0.0f);
            this._sbTrackFroms.Push(fNum);
            this._sbTrackTos.Push(fNum);
            this._sbSelectedTrackIdx = this._sbTrackTargets.Length - 1;
            this._sbSelectedKeyIdx = 0;
            this._sbSelectedKeyIsEnd = false;
        } else {
            string kind = (this._sbTrackKinds != null && idx < this._sbTrackKinds.Length) ? this._sbTrackKinds[idx] : "Double";
            float[] kt = new float[0];
            string[] kv = new string[0];
            this.ParseTrackKeys(this._sbTrackKeysSpecs[idx], kind, ref kt, ref kv);
            string vNorm = cleanVal;
            if (vNorm.Length == 0) {
                vNorm = this.EvaluateTrackValueStringAtTime(idx, tIns);
            } else if (kind == "Double") {
                vNorm = this.FormatFixed2(ParseUtil.ParseFloat(cleanVal, 1.0f));
            } else if (kind == "Color") {
                if (!vNorm.StartsWith("#") && (vNorm.Length == 6 || vNorm.Length == 8)) { vNorm = "#" + vNorm; }
                vNorm = vNorm.ToUpper();
            }
            int existing = -1;
            for (int k = 0; k < kt.Length; k += 1) {
                if (Math.Absf(kt[k] - tIns) <= 0.015f) {
                    existing = k;
                    break;
                }
            }
            if (existing >= 0) {
                kv[existing] = vNorm;
                this._sbSelectedKeyIdx = existing;
            } else {
                kt.Push(tIns);
                kv.Push(vNorm);
                string merged = this.EncodeTrackKeys(kt, kv);
                this.ParseTrackKeys(merged, kind, ref kt, ref kv);
                this._sbSelectedKeyIdx = 0;
                for (int k = 0; k < kt.Length; k += 1) {
                    if (Math.Absf(kt[k] - tIns) <= 0.015f) {
                        this._sbSelectedKeyIdx = k;
                        break;
                    }
                }
            }
            this._sbSelectedTrackIdx = idx;
            this.CommitTrackKeysAt(idx, kt, kv);
        }
        this.SyncStoryboardKeyValueBox();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
    }

    public void UpsertOrRemoveStoryboardKeyframeAtPlayhead(
        int elemId, string propName, string fallbackVal, bool forceAddOnly, bool forceRemoveOnly) {
        if (propName == null || propName.Length == 0) { return; }
        string elemName = this.GetSelectedXamlElementName();
        float tSec = (float)EditorMath.RoundToInt(Math.Clampf(this._xamlSbPlayheadSec, 0.0f, Math.Maxf(0.1f, this._xamlSbDurationSec)) * 100.0f) * 0.01f;
        string tStr = this.FormatFixed2(tSec);
        string sbNm = (this._xamlSbName != null && this._xamlSbName.Length > 0) ? this._xamlSbName : "Normal_Transition";

        int idx = this.FindActiveStoryboardTrackIndex(elemName, propName);
        int hitKeyIdx = -1;
        float[] kt = new float[0];
        string[] kv = new string[0];
        if (idx >= 0) {
            string kind = (this._sbTrackKinds != null && idx < this._sbTrackKinds.Length) ? this._sbTrackKinds[idx] : "Double";
            this.ParseTrackKeys(this._sbTrackKeysSpecs[idx], kind, ref kt, ref kv);
            for (int k = 0; k < kt.Length; k += 1) {
                if (Math.Absf(kt[k] - tSec) <= 0.015f) {
                    hitKeyIdx = k;
                    break;
                }
            }
        }

        if (hitKeyIdx >= 0 && !forceAddOnly) {
            // Remove existing keyframe at playhead
            if (kt.Length > 1) {
                var nextT = new float[0];
                var nextV = new string[0];
                for (int k = 0; k < kt.Length; k += 1) {
                    if (k == hitKeyIdx) { continue; }
                    nextT.Push(kt[k]);
                    nextV.Push(kv[k]);
                }
                this._sbSelectedTrackIdx = idx;
                this._sbSelectedKeyIdx = EditorMath.Clampi(hitKeyIdx, 0, nextT.Length - 1);
                this.CommitTrackKeysAt(idx, nextT, nextV);
            } else if (this._sbTrackTargets != null && idx >= 0 && idx < this._sbTrackTargets.Length) {
                var nT = new string[0]; var nP = new string[0];
                var nK = new string[0]; var nKs = new string[0]; var nSp = new string[0];
                var nS = new float[0]; var nE = new float[0];
                var nF = new float[0]; var nTo = new float[0];
                for (int i = 0; i < this._sbTrackTargets.Length; i += 1) {
                    if (i == idx) { continue; }
                    nT.Push(this._sbTrackTargets[i]); nP.Push(this._sbTrackProps[i]);
                    nK.Push(this._sbTrackKinds[i]); nKs.Push(this._sbTrackKeysSpecs[i]); nSp.Push(this._sbTrackSplineSpecs[i]);
                    nS.Push(this._sbTrackStarts[i]); nE.Push(this._sbTrackEnds[i]);
                    nF.Push(this._sbTrackFroms[i]); nTo.Push(this._sbTrackTos[i]);
                }
                this._sbTrackTargets = nT; this._sbTrackProps = nP;
                this._sbTrackKinds = nK; this._sbTrackKeysSpecs = nKs; this._sbTrackSplineSpecs = nSp;
                this._sbTrackStarts = nS; this._sbTrackEnds = nE;
                this._sbTrackFroms = nF; this._sbTrackTos = nTo;
                this._sbSelectedTrackIdx = nT.Length > 0 ? EditorMath.Clampi(this._sbSelectedTrackIdx, 0, nT.Length - 1) : 0;
                this._sbSelectedKeyIdx = 0;
            }
            string remEnc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(elemId)) +
                            this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elemId)) +
                            this.EncodePayloadPair("propPath", propName) +
                            this.EncodePayloadPair("extra.sbName", sbNm) +
                            this.EncodePayloadPair("extra.sbTime", tStr);
            this.DispatchCommand("xaml_storyboard_remove_keyframe", remEnc);
            this.SyncStoryboardKeyValueBox();
            if (this.IsStoryboardLiveEvalActive()) {
                this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
            }
            this.SyncXamlInspectorPlayheadValues();
            if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
            if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
            return;
        }

        if (forceRemoveOnly) { return; }

        // Insert or update keyframe at playhead without mutating base Local XAML attribute
        string vIns = fallbackVal == null ? "" : fallbackVal.Trim();
        if (idx >= 0 && vIns.Length == 0) {
            vIns = this.EvaluateTrackValueStringAtTime(idx, tSec);
        }
        if (vIns.Length == 0) {
            vIns = this.FindStagedXamlPropVal(propName, "");
        }
        if (vIns.Length == 0) {
            string kInf = this.InferStoryboardTrackKind(propName, "");
            if (kInf == "Color") { vIns = "#FF007ACC"; }
            else if (kInf == "Discrete") { vIns = "Visible"; }
            else if (propName == "Opacity") { vIns = "1.00"; }
            else { vIns = "0.00"; }
        }
        this._xamlSbScrubPreviewActive = true;
        this.UpsertLocalStoryboardTrackKeyframe(elemName, propName, vIns, tSec);

        string addEnc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(elemId)) +
                        this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elemId)) +
                        this.EncodePayloadPair("propPath", propName) +
                        this.EncodePayloadPair("textPayload", vIns) +
                        this.EncodePayloadPair("extra.vsmRecording", "0") +
                        this.EncodePayloadPair("extra.sbRecording", "1") +
                        this.EncodePayloadPair("extra.sbName", sbNm) +
                        this.EncodePayloadPair("extra.sbTime", tStr);
        this.DispatchCommand("xaml_set_attr", addEnc);
        this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
        this.SyncAllRecordingChrome();
        this.SyncXamlInspectorPlayheadValues();
    }

    public string BuildRecordingStateLabel() {
        string grp = (this._xamlActiveVsmGroup != null && this._xamlActiveVsmGroup.Length > 0) ? this._xamlActiveVsmGroup : "CommonStates";
        string st = (this._xamlActiveVsmState != null && this._xamlActiveVsmState.Length > 0) ? this._xamlActiveVsmState : "Normal";
        return grp + " / " + st;
    }

    public void SyncAllRecordingChrome() {
        if (this._xamlVsmRecordFrame != null) {
            this.BindThemeBorder(this._xamlVsmRecordFrame, this._xamlVsmRecording ? "Theme.Danger" : "Theme.Border");
            this._xamlVsmRecordFrame.BorderThickness = new Thickness(this._xamlVsmRecording ? 2.0f : 1.0f);
        }
        string stateLbl = this.BuildRecordingStateLabel();
        string timeLbl = this.FormatFixed2(this._xamlSbPlayheadSec) + "s";
        this.SyncXamlArtboardRecordingFrame(this._xamlVsmRecording, stateLbl, timeLbl);
        this.RefreshXamlInspectorRecordingBanner(this._xamlVsmRecording, stateLbl, timeLbl);
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
    }

    public void SetXamlVsmRecording(bool active) {
        this._xamlVsmRecording = active;
        if (!active) {
            if (this._xamlSbPlaying) {
                this.SetXamlStoryboardPlayingState(false);
            }
            this._xamlSbScrubPreviewActive = false;
            this._lastMountedPreviewXaml = "";
            this.MountLiveXamlPreviewTree(this.HostGetXamlBuffer());
        } else {
            this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
        }
        this.SyncAllRecordingChrome();
        this.RebuildXamlStatesAndResourcesUi();
        this.RebuildBlendXamlInspector(this._xamlLastInspectedTag, this._xamlCtxSelectedId, this._xamlLastInspectedLine1);
        this.RefreshStatusBarForActiveContext();
    }

    public void InsertStoryboardKeyAtPlayhead() {
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
        int idx = EditorMath.Clampi(this._sbSelectedTrackIdx, 0, this._sbTrackTargets.Length - 1);
        string kind = this._sbTrackKinds[idx];
        float[] kt = new float[0];
        string[] kv = new string[0];
        this.ParseTrackKeys(this._sbTrackKeysSpecs[idx], kind, ref kt, ref kv);
        float tIns = (float)EditorMath.RoundToInt(Math.Clampf(this._xamlSbPlayheadSec, 0.0f, this._xamlSbDurationSec) * 100.0f) * 0.01f;
        string vIns = this.EvaluateTrackValueStringAtTime(idx, tIns);

        int existing = -1;
        for (int k = 0; k < kt.Length; k += 1) {
            if (Math.Absf(kt[k] - tIns) < 0.01f) {
                existing = k;
                break;
            }
        }
        if (existing >= 0) {
            kv[existing] = vIns;
            this._sbSelectedKeyIdx = existing;
        } else {
            kt.Push(tIns);
            kv.Push(vIns);
            string merged = this.EncodeTrackKeys(kt, kv);
            this.ParseTrackKeys(merged, kind, ref kt, ref kv);
            this._sbSelectedKeyIdx = 0;
            for (int k = 0; k < kt.Length; k += 1) {
                if (Math.Absf(kt[k] - tIns) < 0.01f) {
                    this._sbSelectedKeyIdx = k;
                    break;
                }
            }
        }
        this.CommitTrackKeysAt(idx, kt, kv);
        this.SyncStoryboardKeyValueBox();
        this.SyncXamlInspectorPlayheadValues();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
    }

    public void DeleteSelectedStoryboardKey() {
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
        int idx = EditorMath.Clampi(this._sbSelectedTrackIdx, 0, this._sbTrackTargets.Length - 1);
        string kind = this._sbTrackKinds[idx];
        float[] kt = new float[0];
        string[] kv = new string[0];
        this.ParseTrackKeys(this._sbTrackKeysSpecs[idx], kind, ref kt, ref kv);
        if (kt.Length <= 1) { return; }
        int rem = EditorMath.Clampi(this._sbSelectedKeyIdx, 0, kt.Length - 1);
        var nextT = new float[0];
        var nextV = new string[0];
        for (int k = 0; k < kt.Length; k += 1) {
            if (k == rem) { continue; }
            nextT.Push(kt[k]);
            nextV.Push(kv[k]);
        }
        this._sbSelectedKeyIdx = EditorMath.Clampi(rem, 0, nextT.Length - 1);
        this.CommitTrackKeysAt(idx, nextT, nextV);
        this.SyncStoryboardKeyValueBox();
        this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
        this.SyncXamlInspectorPlayheadValues();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
    }

    public void CommitStoryboardKeyBoxEdit() {
        if (this._suppressSbKeyValBox || this._xamlSbKeyValBox == null || this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
        int idx = EditorMath.Clampi(this._sbSelectedTrackIdx, 0, this._sbTrackTargets.Length - 1);
        string kind = this._sbTrackKinds[idx];
        float[] kt = new float[0];
        string[] kv = new string[0];
        this.ParseTrackKeys(this._sbTrackKeysSpecs[idx], kind, ref kt, ref kv);
        if (kv.Length == 0) { return; }
        int kIdx = EditorMath.Clampi(this._sbSelectedKeyIdx, 0, kv.Length - 1);
        string raw = this._xamlSbKeyValBox.Text == null ? "" : this._xamlSbKeyValBox.Text.Trim();
        if (raw.Length == 0) { return; }

        if (kind == "Color") {
            if (!raw.StartsWith("#") && (raw.Length == 6 || raw.Length == 8)) {
                raw = "#" + raw;
            }
            kv[kIdx] = raw.ToUpper();
        } else if (kind == "Discrete") {
            kv[kIdx] = raw;
        } else {
            float nv = ParseUtil.ParseFloat(raw, ParseUtil.ParseFloat(kv[kIdx], 1.0f));
            kv[kIdx] = this.FormatFixed2(nv);
        }
        this.CommitTrackKeysAt(idx, kt, kv);
        this.SyncStoryboardKeyValueBox();
        this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
        this.SyncXamlInspectorPlayheadValues();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
    }

    public void ApplyXamlStoryboardPreviewAtTime(float sec) {
        if (this.XamlLiveCanvasHost == null || this.XamlLiveCanvasHost.Child == null) { return; }
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
        UIElement rootEl = this.XamlLiveCanvasHost.Child;

        for (int i = 0; i < this._sbTrackTargets.Length; i += 1) {
            string tgtName = this._sbTrackTargets[i];
            UIElement target = rootEl;
            if (tgtName != null && tgtName.Length > 0) {
                UIElement found = rootEl.FindName(tgtName);
                if (found != null) { target = found; }
            } else {
                string selNm = this.GetSelectedXamlElementName();
                if (selNm.Length > 0) {
                    UIElement foundSel = rootEl.FindName(selNm);
                    if (foundSel != null) { target = foundSel; }
                }
            }
            if (target == null) { continue; }

            string kind = (this._sbTrackKinds != null && i < this._sbTrackKinds.Length) ? this._sbTrackKinds[i] : "Double";
            string prop = this._sbTrackProps[i];
            string evalStr = this.EvaluateTrackValueStringAtTime(i, sec);

            if (kind == "Color") {
                SolidColorBrush br = new SolidColorBrush(evalStr);
                if (prop == "Background" || prop == "Background.Color") {
                    target.Background = br;
                } else if (prop == "Foreground" || prop == "Foreground.Color") {
                    if (target is Control) { (target as Control).Foreground = br; }
                    else if (target is TextBlock) { (target as TextBlock).Foreground = br; }
                } else if (prop == "BorderBrush" || prop == "BorderBrush.Color") {
                    if (target is Border) { (target as Border).BorderBrush = br; }
                    else if (target is Control) { (target as Control).BorderBrush = br; }
                }
                continue;
            }

            if (kind == "Discrete" || prop == "Visibility") {
                if (evalStr == "Collapsed") { target.Visibility = Visibility.Collapsed; }
                else if (evalStr == "Hidden") { target.Visibility = Visibility.Hidden; }
                else { target.Visibility = Visibility.Visible; }
                continue;
            }

            float val = ParseUtil.ParseFloat(evalStr, 1.0f);
            if (prop == "Opacity") {
                target.Opacity = Math.Clampf(val, 0.0f, 1.0f);
            } else if (prop == "Width") {
                target.Width = Math.Maxf(4.0f, val);
            } else if (prop == "Height") {
                target.Height = Math.Maxf(4.0f, val);
            } else if (prop == "ScaleX" || prop == "ScaleY" || prop == "Scale") {
                target.RenderTransformOrigin = new Point(0.5f, 0.5f);
                float sx = (prop == "ScaleY") ? 1.0f : val;
                float sy = (prop == "ScaleX") ? 1.0f : val;
                if (target.RenderTransform is ScaleTransform) {
                    var st = target.RenderTransform as ScaleTransform;
                    if (prop != "ScaleY") { st.ScaleX = sx; }
                    if (prop != "ScaleX") { st.ScaleY = sy; }
                    target.RenderTransform = new ScaleTransform(st.ScaleX, st.ScaleY);
                } else {
                    target.RenderTransform = new ScaleTransform(sx, sy);
                }
            } else if (prop == "TranslateX" || prop == "TranslateY") {
                float tx = (prop == "TranslateX") ? val : 0.0f;
                float ty = (prop == "TranslateY") ? val : 0.0f;
                if (target.RenderTransform is TranslateTransform) {
                    var tt = target.RenderTransform as TranslateTransform;
                    if (prop == "TranslateX") { tx = val; ty = tt.Y; }
                    else { tx = tt.X; ty = val; }
                }
                target.RenderTransform = new TranslateTransform(tx, ty);
            } else if (prop == "RotateAngle" || prop == "Angle") {
                target.RenderTransformOrigin = new Point(0.5f, 0.5f);
                target.RenderTransform = new RotateTransform(val);
            }
        }
    }

    public void SetXamlStoryboardPlayingState(bool play) {
        this._xamlSbPlaying = play;
        if (play) {
            this._xamlSbScrubPreviewActive = true;
        }
        if (this._btnSbPlay != null) {
            this.BindThemeBackground(this._btnSbPlay, play ? "Theme.Success" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnSbPlay, play ? "pause" : "play", play ? "Theme.TextOnAccent" : "Theme.Success", 12.0f);
        }
        string enc = this.EncodePayloadPair("boolVal", play ? "true" : "false") +
                     this.EncodePayloadPair("extra.playing", play ? "1" : "0");
        this.DispatchCommand("xaml_storyboard_set_playing", enc);
        this.SyncXamlInspectorPlayheadValues();
    }

    public bool HostStepXamlStoryboard(float dtSeconds) {
        if (!this._xamlSbPlaying) { return false; }
        this._xamlSbScrubPreviewActive = true;
        float dt = Math.Clampf(dtSeconds, 0.0f, 0.1f);
        float nextSec = this._xamlSbPlayheadSec + dt;
        if (nextSec >= this._xamlSbDurationSec) {
            if (this._xamlSbLooping) {
                nextSec = nextSec - this._xamlSbDurationSec;
            } else {
                this._xamlSbPlayheadSec = this._xamlSbDurationSec;
                this.UpdateStoryboardTimeReadout();
                this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
                this.SyncAllRecordingChrome();
                this.SyncXamlInspectorPlayheadValues();
                this.SetXamlStoryboardPlayingState(false);
                if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
                if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
                return false;
            }
        }
        this._xamlSbPlayheadSec = nextSec;
        this.UpdateStoryboardTimeReadout();
        this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
        this.SyncAllRecordingChrome();
        this.SyncXamlInspectorPlayheadValues();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
        return true;
    }

    public void AddStoryboardTrack(string propName, float fromVal, float toVal) {
        float endSec = Math.Minf(this._xamlSbDurationSec, 0.45f);
        string kSpec = "0.00:" + this.FormatFixed2(fromVal) + "," + this.FormatFixed2(endSec) + ":" + this.FormatFixed2(toVal);
        this.AddStoryboardTypedTrack(propName, "Double", kSpec);
    }

    public void AddStoryboardTypedTrack(string propName, string trackKind, string keysSpec) {
        if (this._sbTrackTargets == null) { this.InitDefaultStoryboardTracks(); }
        string tgt = this.GetSelectedXamlElementName();
        string sp = this.FormatCurrentSplineSpec();
        float[] kt = new float[0];
        string[] kv = new string[0];
        this.ParseTrackKeys(keysSpec, trackKind, ref kt, ref kv);

        this._sbTrackTargets.Push(tgt);
        this._sbTrackProps.Push(propName);
        this._sbTrackKinds.Push(trackKind);
        this._sbTrackKeysSpecs.Push(this.EncodeTrackKeys(kt, kv));
        this._sbTrackSplineSpecs.Push(sp);
        this._sbTrackStarts.Push(kt[0]);
        this._sbTrackEnds.Push(kt[kt.Length - 1]);
        this._sbTrackFroms.Push(ParseUtil.ParseFloat(kv[0], 0.0f));
        this._sbTrackTos.Push(ParseUtil.ParseFloat(kv[kv.Length - 1], 1.0f));

        this._sbSelectedTrackIdx = this._sbTrackTargets.Length - 1;
        this._sbSelectedKeyIdx = EditorMath.Maxi(0, kv.Length - 1);
        this._sbSelectedKeyIsEnd = (this._sbSelectedKeyIdx > 0);
        this.SyncStoryboardKeyValueBox();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
    }

    public void CommitStoryboardToXamlDom() {
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
        string spec = "";
        string fallbackTarget = this.GetSelectedXamlElementName();
        string globalSpline = this.FormatCurrentSplineSpec();

        for (int i = 0; i < this._sbTrackTargets.Length; i += 1) {
            if (i > 0) { spec = spec + ";"; }
            string tgt = (this._sbTrackTargets[i] != null && this._sbTrackTargets[i].Length > 0) ? this._sbTrackTargets[i] : fallbackTarget;
            string kind = (this._sbTrackKinds != null && i < this._sbTrackKinds.Length) ? this._sbTrackKinds[i] : "Double";
            string kSpec = (this._sbTrackKeysSpecs != null && i < this._sbTrackKeysSpecs.Length) ? this._sbTrackKeysSpecs[i] : "";
            string trSpline = (this._sbTrackSplineSpecs != null && i < this._sbTrackSplineSpecs.Length && this._sbTrackSplineSpecs[i].Length > 0)
                ? this._sbTrackSplineSpecs[i]
                : globalSpline;

            float[] kt = new float[0];
            string[] kv = new string[0];
            this.ParseTrackKeys(kSpec, kind, ref kt, ref kv);
            string normKeys = this.EncodeTrackKeys(kt, kv);

            float beginSec = kt.Length > 0 ? kt[0] : 0.0f;
            float endSec = kt.Length > 0 ? kt[kt.Length - 1] : 0.35f;
            float spanDur = Math.Maxf(0.05f, endSec - beginSec);
            string firstVal = kv.Length > 0 ? kv[0] : "0.00";
            string lastVal = kv.Length > 0 ? kv[kv.Length - 1] : "1.00";

            // Fields: target|prop|from|to|dur|beginTime|trackKind|keysSpec|splineSpec
            spec = spec + tgt + "|" + this._sbTrackProps[i] + "|" +
                   firstVal + "|" + lastVal + "|" +
                   this.FormatFixed2(spanDur) + "|" +
                   this.FormatFixed2(beginSec) + "|" +
                   kind + "|" + normKeys + "|" + trSpline;
        }
        string enc = this.EncodePayloadPair("textPayload", this._xamlSbName) +
                     this.EncodePayloadPair("extra.tracksSpec", spec) +
                     this.EncodePayloadPair("extra.splineSpec", globalSpline) +
                     this.EncodePayloadPair("extra.easingPreset", this._xamlSbEasingPreset) +
                     this.EncodePayloadPair("extra.durationSec", this.FormatFixed2(this._xamlSbDurationSec));
        this.DispatchCommand("xaml_commit_storyboard", enc);
    }

    public Grid BuildXamlStoryboardPane() {
        var self = this;
        this._xamlSbName = "Normal_Transition";
        this._xamlSbEasingPreset = "CubicOut";
        this._sbBezX1 = 0.22f;
        this._sbBezY1 = 1.00f;
        this._sbBezX2 = 0.36f;
        this._sbBezY2 = 1.00f;
        this._xamlSbPlayheadSec = 0.25f;
        this._xamlSbDurationSec = 1.0f;
        this._xamlSbPlaying = false;
        this._xamlSbLooping = true;
        this._sbScrubDragging = false;
        this._sbKeyDragging = false;
        this._xamlSbScrubPreviewActive = false;
        this._sbEaseDragHandle = 0;
        if (this._sbTrackTargets == null) {
            this.InitDefaultStoryboardTracks();
        }

        var host = new Grid();
        host.SetRowDefinitions("34,*");

        var bar = this.MakeStandardToolBar();
        bar.Padding = new Thickness(2.0f, 2.0f, 4.0f, 2.0f);
        UIElement.SetGridRow(bar, 0);

        this._xamlSbTitleText = new TextBlock(this.FormatCompactStoryboardTitle(this._xamlSbName));
        this._xamlSbTitleText.FontSize = 11.5f;
        this._xamlSbTitleText.FontWeight = "Bold";
        this._xamlSbTitleText.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._xamlSbTitleText.VerticalAlignment = VerticalAlignment.Center;
        this._xamlSbTitleText.MaxWidth = 86.0f;
        this._xamlSbTitleText.TextTrimming = TextTrimming.CharacterEllipsis;
        this._xamlSbTitleText.Margin = new Thickness(2.0f, 0.0f, 4.0f, 0.0f);
        this._xamlSbTitleText.SetToolTip(this._xamlSbName);
        this.BindThemeForeground(this._xamlSbTitleText, "Theme.AccentHover");

        // Transport Controls: Rewind | Play/Pause | Stop | Loop
        var btnRewind = this.MakeCompactIconButton("prev_key", "Rewind Playhead to 0.00s", "Theme.BgInput", "Theme.TextSecondary", "");
        btnRewind.Width = 22.0f;
        this.MarkButtonLocalChrome(btnRewind);
        btnRewind.Click += (object s, RoutedEventArgs e) => {
            self._xamlSbPlayheadSec = 0.0f;
            self._xamlSbScrubPreviewActive = true;
            self.UpdateStoryboardTimeReadout();
            self.ApplyXamlStoryboardPreviewAtTime(0.0f);
            self.SyncAllRecordingChrome();
            self.SyncXamlInspectorPlayheadValues();
            if (self._xamlSbDopeCanvas != null) { self._xamlSbDopeCanvas.InvalidateDraw(); }
            if (self._xamlSbEasingCanvas != null) { self._xamlSbEasingCanvas.InvalidateDraw(); }
        };

        this._btnSbPlay = this.MakeCompactIconButton("play", "Play / Pause UI Storyboard Preview on Live Artboard", "Theme.BgInput", "Theme.Success", "");
        this._btnSbPlay.Width = 22.0f;
        this.MarkButtonLocalChrome(this._btnSbPlay);
        this._btnSbPlay.Click += (object s, RoutedEventArgs e) => {
            if (!self._xamlSbPlaying && self._xamlSbPlayheadSec >= self._xamlSbDurationSec - 0.01f) {
                self._xamlSbPlayheadSec = 0.0f;
            }
            self.SetXamlStoryboardPlayingState(!self._xamlSbPlaying);
        };

        var btnStop = this.MakeCompactIconButton("stop", "Stop Storyboard & Restore Design-Time XAML Preview", "Theme.BgInput", "Theme.Danger", "");
        btnStop.Width = 22.0f;
        this.MarkButtonLocalChrome(btnStop);
        btnStop.Click += (object s, RoutedEventArgs e) => {
            self.SetXamlStoryboardPlayingState(false);
            self._xamlSbPlayheadSec = 0.0f;
            self._xamlSbScrubPreviewActive = false;
            self.UpdateStoryboardTimeReadout();
            self._lastMountedPreviewXaml = "";
            self.MountLiveXamlPreviewTree(self.HostGetXamlBuffer());
            self.SyncAllRecordingChrome();
            self.SyncXamlInspectorPlayheadValues();
            if (self._xamlSbDopeCanvas != null) { self._xamlSbDopeCanvas.InvalidateDraw(); }
            if (self._xamlSbEasingCanvas != null) { self._xamlSbEasingCanvas.InvalidateDraw(); }
        };

        this._btnSbLoop = this.MakeCompactIconButton("loop", "Toggle Loop Playback", "Theme.Transparent", "Theme.AccentHover", "");
        this._btnSbLoop.Width = 22.0f;
        this.ApplyFlatIconToggleVisualWithColor(this._btnSbLoop, "loop", this._xamlSbLooping, "Theme.AccentHover", "Theme.TextMuted", 12.0f);
        this._btnSbLoop.Click += (object s, RoutedEventArgs e) => {
            self._xamlSbLooping = !self._xamlSbLooping;
            self.ApplyFlatIconToggleVisualWithColor(self._btnSbLoop, "loop", self._xamlSbLooping, "Theme.AccentHover", "Theme.TextMuted", 12.0f);
        };

        this._xamlSbTimeReadout = new TextBlock("0.25/1.00s");
        this._xamlSbTimeReadout.FontSize = 11.0f;
        this._xamlSbTimeReadout.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._xamlSbTimeReadout.VerticalAlignment = VerticalAlignment.Center;
        this._xamlSbTimeReadout.Margin = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
        this.BindThemeForeground(this._xamlSbTimeReadout, "Theme.TextPrimary");

        // + Track Context Menu (Double + Color + Discrete) — icon button with toggle-dismiss
        var btnAddTrack = this.MakeCompactIconButton("add", "Add Double, Color, or Discrete Animation Track", "Theme.BgInput", "Theme.AccentHover", "");
        btnAddTrack.Width = 22.0f;
        this.MarkButtonLocalChrome(btnAddTrack);
        var addTrackMenu = new ContextMenu();
        this.PrepareCleanContextMenu(addTrackMenu);
        string[] trProps = new string[7];
        trProps[0] = "Opacity"; trProps[1] = "ScaleX"; trProps[2] = "ScaleY";
        trProps[3] = "TranslateX"; trProps[4] = "TranslateY"; trProps[5] = "Width"; trProps[6] = "RotateAngle";
        float[] trFroms = new float[0];
        trFroms.Push(0.0f); trFroms.Push(0.88f); trFroms.Push(0.88f); trFroms.Push(-24.0f); trFroms.Push(16.0f); trFroms.Push(80.0f); trFroms.Push(-12.0f);
        float[] trTos = new float[0];
        trTos.Push(1.0f); trTos.Push(1.0f); trTos.Push(1.0f); trTos.Push(0.0f); trTos.Push(0.0f); trTos.Push(180.0f); trTos.Push(0.0f);
        for (int ti = 0; ti < 7; ti += 1) {
            string capP = trProps[ti];
            float capF = trFroms[ti];
            float capT = trTos[ti];
            var mi = this.MakeStudioMenuItem("keyframe_add", "Double · " + capP + " (" + this.FormatFixed2(capF) + " -> " + this.FormatFixed2(capT) + ")", "", false, false, "Theme.AccentHover");
            mi.Click += (object s, RoutedEventArgs e) => { self.AddStoryboardTrack(capP, capF, capT); };
            addTrackMenu.AddItem(mi);
        }
        addTrackMenu.AddItem(new Separator());

        string[] colProps = new string[3];
        colProps[0] = "Background.Color";
        colProps[1] = "Foreground.Color";
        colProps[2] = "BorderBrush.Color";
        string[] colSpecs = new string[3];
        colSpecs[0] = "0.00:#FF1E2636,0.45:#FF2563EB";
        colSpecs[1] = "0.00:#FF94A3B8,0.45:#FFFFFFFF";
        colSpecs[2] = "0.00:#FF334155,0.45:#FF38BDF8";
        for (int ci = 0; ci < 3; ci += 1) {
            string capCp = colProps[ci];
            string capCs = colSpecs[ci];
            var miCol = this.MakeStudioMenuItem("material", "Color · " + capCp, "", false, false, "Theme.Warning");
            miCol.Click += (object s, RoutedEventArgs e) => {
                self.AddStoryboardTypedTrack(capCp, "Color", capCs);
            };
            addTrackMenu.AddItem(miCol);
        }

        addTrackMenu.AddItem(new Separator());
        var miDisc = this.MakeStudioMenuItem("eye", "Discrete · Visibility (Visible -> Collapsed)", "", false, false, "Theme.Purple");
        miDisc.Click += (object s, RoutedEventArgs e) => {
            self.AddStoryboardTypedTrack("Visibility", "Discrete", "0.00:Visible,0.50:Collapsed");
        };
        addTrackMenu.AddItem(miDisc);

        btnAddTrack.ContextMenu = addTrackMenu;
        btnAddTrack.Click += (object s, RoutedEventArgs e) => {
            if (addTrackMenu.IsOpen) {
                addTrackMenu.IsOpen = false;
                return;
            }
            addTrackMenu.PlacementTarget = btnAddTrack;
            addTrackMenu.IsOpen = true;
        };

        var btnRemTrack = this.MakeCompactIconButton("trash", "Remove Selected Track", "Theme.BgInput", "Theme.TextMuted", "");
        btnRemTrack.Width = 22.0f;
        this.MarkButtonLocalChrome(btnRemTrack);
        btnRemTrack.Click += (object s, RoutedEventArgs e) => {
            if (self._sbTrackTargets == null || self._sbTrackTargets.Length == 0) { return; }
            int rem = EditorMath.Clampi(self._sbSelectedTrackIdx, 0, self._sbTrackTargets.Length - 1);
            var nT = new string[0]; var nP = new string[0];
            var nK = new string[0]; var nKs = new string[0]; var nSp = new string[0];
            var nS = new float[0]; var nE = new float[0];
            var nF = new float[0]; var nTo = new float[0];
            for (int i = 0; i < self._sbTrackTargets.Length; i += 1) {
                if (i == rem) { continue; }
                nT.Push(self._sbTrackTargets[i]); nP.Push(self._sbTrackProps[i]);
                nK.Push(self._sbTrackKinds[i]); nKs.Push(self._sbTrackKeysSpecs[i]); nSp.Push(self._sbTrackSplineSpecs[i]);
                nS.Push(self._sbTrackStarts[i]); nE.Push(self._sbTrackEnds[i]);
                nF.Push(self._sbTrackFroms[i]); nTo.Push(self._sbTrackTos[i]);
            }
            self._sbTrackTargets = nT; self._sbTrackProps = nP;
            self._sbTrackKinds = nK; self._sbTrackKeysSpecs = nKs; self._sbTrackSplineSpecs = nSp;
            self._sbTrackStarts = nS; self._sbTrackEnds = nE;
            self._sbTrackFroms = nF; self._sbTrackTos = nTo;
            self._sbSelectedTrackIdx = nT.Length > 0 ? EditorMath.Clampi(self._sbSelectedTrackIdx, 0, nT.Length - 1) : 0;
            self._sbSelectedKeyIdx = 0;
            if (nT.Length > 0) { self.LoadSplineFromTrack(self._sbSelectedTrackIdx); }
            self.SyncStoryboardKeyValueBox();
            self.SyncXamlInspectorPlayheadValues();
            if (self._xamlSbDopeCanvas != null) { self._xamlSbDopeCanvas.InvalidateDraw(); }
        };

        // Multi-Keyframe Insert / Delete Icon Buttons
        var btnAddKey = this.MakeCompactIconButton("keyframe_add", "Insert Keyframe at Current Playhead Time", "Theme.Transparent", "Theme.AccentHover", "");
        btnAddKey.Width = 22.0f;
        this.MarkButtonLocalChrome(btnAddKey);
        btnAddKey.Click += (object s, RoutedEventArgs e) => {
            self.InsertStoryboardKeyAtPlayhead();
        };

        var btnDelKey = this.MakeCompactIconButton("keyframe_del", "Delete Selected Keyframe from Active Track", "Theme.Transparent", "Theme.Danger", "");
        btnDelKey.Width = 22.0f;
        this.MarkButtonLocalChrome(btnDelKey);
        btnDelKey.Click += (object s, RoutedEventArgs e) => {
            self.DeleteSelectedStoryboardKey();
        };

        // Selected Keyframe Value / #RRGGBB / Discrete Input
        this._xamlSbKeyValBox = new TextBox();
        this.StyleStudioTextBox(this._xamlSbKeyValBox);
        this._xamlSbKeyValBox.PlaceholderText = "Val";
        this._xamlSbKeyValBox.MinWidth = 0.0f;
        this._xamlSbKeyValBox.MinHeight = 0.0f;
        this._xamlSbKeyValBox.Width = 44.0f;
        this._xamlSbKeyValBox.Height = 22.0f;
        this._xamlSbKeyValBox.FontSize = 11.0f;
        this._xamlSbKeyValBox.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._xamlSbKeyValBox.Padding = new Thickness(3.0f, 1.0f, 3.0f, 1.0f);
        this._xamlSbKeyValBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                self.CommitStoryboardKeyBoxEdit();
                ke.Handled = true;
            }
        };
        this._xamlSbKeyValBox.LostFocus += (object s, RoutedEventArgs re) => {
            self.CommitStoryboardKeyBoxEdit();
        };

        // Single Easing Preset Dropdown (replaces 5 separate buttons)
        this._btnSbEaseDrop = this.MakeDropdownButton("CubicOut", "Select KeySpline Easing Preset", "Theme.BgInput", "Theme.TextSecondary");
        this._btnSbEaseDrop.Height = 22.0f;
        this._btnSbEaseDrop.FontSize = 11.0f;
        this._btnSbEaseDrop.Padding = new Thickness(5.0f, 0.0f, 4.0f, 0.0f);
        this.SetDropdownButtonLabel(this._btnSbEaseDrop, "CubicOut", "Theme.TextSecondary");
        this.MarkButtonLocalChrome(this._btnSbEaseDrop);
        this._btnSbEaseDrop.Click += (object s, RoutedEventArgs e) => {
            if (self._sbEaseMenu != null && self._sbEaseMenu.IsOpen &&
                self.IsSameElement(self._sbEaseMenu.PlacementTarget, self._btnSbEaseDrop)) {
                self._sbEaseMenu.IsOpen = false;
                return;
            }
            if (self._sbEaseMenu == null) {
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string[] eNames = new string[5];
                eNames[0] = "Linear"; eNames[1] = "CubicOut"; eNames[2] = "EaseInOut"; eNames[3] = "BackOut"; eNames[4] = "Spring";
                for (int ei = 0; ei < 5; ei += 1) {
                    string capE = eNames[ei];
                    var mi = self.MakeStudioMenuItem("", capE, "", false, false, "Theme.TextSecondary");
                    mi.Click += (object s2, RoutedEventArgs e2) => { self.SetXamlStoryboardEasing(capE); };
                    cm.AddItem(mi);
                }
                self._sbEaseMenu = cm;
            }
            self._sbEaseMenu.PlacementTarget = self._btnSbEaseDrop;
            self._sbEaseMenu.IsOpen = true;
        };

        this._btnSbCurveToggle = this.MakeCompactIconButton("sliders", "Show / Hide KeySpline Bezier Curve Drawer", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnSbCurveToggle.Width = 22.0f;
        this.MarkButtonLocalChrome(this._btnSbCurveToggle);
        this._btnSbCurveToggle.Click += (object s, RoutedEventArgs e) => {
            self.SetStoryboardCurveDrawerExpanded(!self._xamlSbCurveExpanded);
        };

        var btnWriteXaml = this.MakeCompactIconButton("save", "Write Storyboard & KeySpline Curves to XAML DOM", "Theme.BgInput", "Theme.Success", "");
        btnWriteXaml.Width = 22.0f;
        this.MarkButtonLocalChrome(btnWriteXaml);
        btnWriteXaml.Click += (object s, RoutedEventArgs e) => { self.CommitStoryboardToXamlDom(); };

        Separator sep1 = this.MakeToolbarSeparator();
        sep1.Margin = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
        Separator sep2 = this.MakeToolbarSeparator();
        sep2.Margin = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
        Separator sep3 = this.MakeToolbarSeparator();
        sep3.Margin = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);

        bar.AddItem(this._xamlSbTitleText);
        bar.AddItem(btnRewind);
        bar.AddItem(this._btnSbPlay);
        bar.AddItem(btnStop);
        bar.AddItem(this._btnSbLoop);
        bar.AddItem(this._xamlSbTimeReadout);
        bar.AddItem(sep1);
        bar.AddItem(btnAddTrack);
        bar.AddItem(btnRemTrack);
        bar.AddItem(btnAddKey);
        bar.AddItem(btnDelKey);
        bar.AddItem(this._xamlSbKeyValBox);
        bar.AddItem(sep2);
        bar.AddItem(this._btnSbEaseDrop);
        bar.AddItem(this._btnSbCurveToggle);
        bar.AddItem(sep3);
        bar.AddItem(btnWriteXaml);

        var body = new Grid();
        this._xamlSbBodyGrid = body;
        this._xamlSbCurveExpanded = false;
        body.SetColumnDefinitions("*,0");
        body.ColumnSpacing = 0.0f;
        UIElement.SetGridRow(body, 1);

        this._xamlSbDopeCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderXamlStoryboardDopeSheet(dc);
        });
        this._xamlSbDopeCanvas.ClipToBounds = true;
        this._xamlSbDopeCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnStoryboardDopeMouseDown(e);
        };
        this._xamlSbDopeCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnStoryboardDopeMouseMove(e);
        };
        this._xamlSbDopeCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnStoryboardDopeMouseUp(e);
        };
        this._xamlSbDopeCanvas.MouseWheel += (object s, MouseWheelEventArgs e) => {
            self.OnStoryboardDopeMouseWheel(e);
        };
        UIElement.SetGridColumn(this._xamlSbDopeCanvas, 0);

        var easeCard = new Border();
        this._xamlSbEaseCard = easeCard;
        easeCard.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(easeCard, "Theme.BgPanel");
        this.BindThemeBorder(easeCard, "Theme.Border");
        easeCard.BorderThickness = new Thickness(1.0f, 0.0f, 0.0f, 0.0f);
        easeCard.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridColumn(easeCard, 1);

        var easeCol = new Grid();
        easeCol.SetRowDefinitions("Auto,Auto,*");

        this._xamlSbEaseHdrText = new TextBlock("Curve · CubicOut");
        this._xamlSbEaseHdrText.FontSize = 11.5f;
        this._xamlSbEaseHdrText.FontWeight = "SemiBold";
        this.BindThemeForeground(this._xamlSbEaseHdrText, "Theme.TextSecondary");
        UIElement.SetGridRow(this._xamlSbEaseHdrText, 0);

        var sbPresetRow = new StackPanel();
        string[] sbIds = new string[5];
        sbIds[0] = "Linear"; sbIds[1] = "CubicOut"; sbIds[2] = "EaseInOut"; sbIds[3] = "BackOut"; sbIds[4] = "Spring";
        string[] sbShort = new string[5];
        sbShort[0] = "Linear"; sbShort[1] = "Out"; sbShort[2] = "InOut"; sbShort[3] = "Back"; sbShort[4] = "Spring";
        Button[] sbBtns = new Button[5];
        for (int pi = 0; pi < 5; pi += 1) {
            string capId = sbIds[pi];
            var pb = new Button();
            pb.Height = 20.0f;
            pb.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
            pb.FontSize = 11.0f;
            pb.SetContent(sbShort[pi]);
            this.StyleRestrainedTogglePill(pb, capId == "CubicOut", true);
            pb.Click += (object s2, RoutedEventArgs e2) => {
                self.SetXamlStoryboardEasing(capId);
            };
            sbBtns[pi] = pb;
            sbPresetRow.AddChild(pb);
        }
        this._btnSbEaseLinear = sbBtns[0];
        this._btnSbEaseCubic = sbBtns[1];
        this._btnSbEaseInOut = sbBtns[2];
        this._btnSbEaseBack = sbBtns[3];
        this._btnSbEaseSpring = sbBtns[4];
        Border sbPresetWell = this.MakeSegmentedCapsuleHost(sbPresetRow);
        sbPresetWell.Margin = new Thickness(0.0f, 3.0f, 0.0f, 4.0f);
        UIElement.SetGridRow(sbPresetWell, 1);

        var sbCanvasCard = new Border();
        sbCanvasCard.BorderThickness = new Thickness(1.0f);
        sbCanvasCard.CornerRadius = new CornerRadius(4.0f);
        this.BindThemeBackground(sbCanvasCard, "Theme.BgDeep");
        this.BindThemeBorder(sbCanvasCard, "Theme.Border");
        UIElement.SetGridRow(sbCanvasCard, 2);

        this._xamlSbEasingCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderXamlStoryboardEasingCurve(dc);
        });
        this._xamlSbEasingCanvas.ClipToBounds = true;
        this._xamlSbEasingCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnStoryboardEasingMouseDown(e);
        };
        this._xamlSbEasingCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnStoryboardEasingMouseMove(e);
        };
        this._xamlSbEasingCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnStoryboardEasingMouseUp(e);
        };
        sbCanvasCard.Child = this._xamlSbEasingCanvas;
        easeCol.AddChild(this._xamlSbEaseHdrText);
        easeCol.AddChild(sbPresetWell);
        easeCol.AddChild(sbCanvasCard);
        easeCard.Child = easeCol;

        body.AddChild(this._xamlSbDopeCanvas);
        body.AddChild(easeCard);
        host.AddChild(bar);
        host.AddChild(body);

        this.SetXamlStoryboardEasing("CubicOut");
        this.SyncStoryboardKeyValueBox();
        return host;
    }

    public void SetStoryboardCurveDrawerExpanded(bool expanded) {
        this._xamlSbCurveExpanded = expanded;
        if (this._xamlSbBodyGrid != null) {
            this._xamlSbBodyGrid.SetColumnDefinitions(expanded ? "*,224" : "*,0");
        }
        if (this._xamlSbEaseCard != null) {
            this._xamlSbEaseCard.Visibility = expanded ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnSbCurveToggle != null) {
            this.BindThemeBackground(this._btnSbCurveToggle, expanded ? "Theme.BgToggleActive" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnSbCurveToggle, "sliders",
                expanded ? "Theme.AccentHover" : "Theme.TextSecondary", 12.0f);
        }
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
    }

    public void OnStoryboardDopeMouseWheel(MouseWheelEventArgs e) {
        if (e == null || this._xamlSbDopeCanvas == null) { return; }
        Point pt = e.GetPosition(this._xamlSbDopeCanvas);
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        if (!ctrl && pt.Y > 22.0f) { return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        if (Math.Absf(dy) <= 0.001f) { return; }
        float factor = dy > 0.0f ? 0.85f : 1.18f;
        this._xamlSbDurationSec = Math.Clampf(this._xamlSbDurationSec * factor, 0.20f, 10.00f);
        this._xamlSbPlayheadSec = Math.Clampf(this._xamlSbPlayheadSec, 0.0f, this._xamlSbDurationSec);
        this.UpdateStoryboardTimeReadout();
        this._xamlSbDopeCanvas.InvalidateDraw();
        e.Handled = true;
    }

    public void SyncEasingPresetButtons() {
        string lbl = (this._xamlSbEasingPreset != null && this._xamlSbEasingPreset.Length > 0) ? this._xamlSbEasingPreset : "CubicOut";
        if (this._btnSbEaseDrop != null) {
            this.SetDropdownButtonLabel(this._btnSbEaseDrop, lbl, "Theme.TextSecondary");
        }
        if (this._xamlSbEaseHdrText != null) {
            this._xamlSbEaseHdrText.Text = this.LocText("HdrEasingCurve", "Curve") + " · " + lbl;
        }
        if (this._btnSbEaseLinear != null) { this.StyleRestrainedTogglePill(this._btnSbEaseLinear, lbl == "Linear", true); }
        if (this._btnSbEaseCubic != null) { this.StyleRestrainedTogglePill(this._btnSbEaseCubic, lbl == "CubicOut", true); }
        if (this._btnSbEaseInOut != null) { this.StyleRestrainedTogglePill(this._btnSbEaseInOut, lbl == "EaseInOut", true); }
        if (this._btnSbEaseBack != null) { this.StyleRestrainedTogglePill(this._btnSbEaseBack, lbl == "BackOut", true); }
        if (this._btnSbEaseSpring != null) { this.StyleRestrainedTogglePill(this._btnSbEaseSpring, lbl == "Spring", true); }
    }

    public void SetXamlStoryboardEasing(string preset) {
        this._xamlSbEasingPreset = preset == null ? "CubicOut" : preset;
        if (this._xamlSbEasingPreset == "Linear") {
            this._sbBezX1 = 0.33f; this._sbBezY1 = 0.33f; this._sbBezX2 = 0.67f; this._sbBezY2 = 0.67f;
        } else if (this._xamlSbEasingPreset == "EaseInOut") {
            this._sbBezX1 = 0.42f; this._sbBezY1 = 0.00f; this._sbBezX2 = 0.58f; this._sbBezY2 = 1.00f;
        } else if (this._xamlSbEasingPreset == "BackOut") {
            this._sbBezX1 = 0.34f; this._sbBezY1 = 1.32f; this._sbBezX2 = 0.64f; this._sbBezY2 = 1.00f;
        } else if (this._xamlSbEasingPreset == "Spring") {
            this._sbBezX1 = 0.18f; this._sbBezY1 = 1.38f; this._sbBezX2 = 0.32f; this._sbBezY2 = 1.00f;
        } else if (this._xamlSbEasingPreset != "Custom") {
            this._sbBezX1 = 0.22f; this._sbBezY1 = 1.00f; this._sbBezX2 = 0.36f; this._sbBezY2 = 1.00f;
        }
        if (this._sbTrackSplineSpecs != null &&
            this._sbSelectedTrackIdx >= 0 &&
            this._sbSelectedTrackIdx < this._sbTrackSplineSpecs.Length) {
            this._sbTrackSplineSpecs[this._sbSelectedTrackIdx] = this.FormatCurrentSplineSpec();
        }
        this.SyncEasingPresetButtons();
        this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
        this.SyncXamlInspectorPlayheadValues();
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
    }

    public float DopeXToSec(float px, float w) {
        float hdrW = 142.0f;
        float spanW = Math.Maxf(80.0f, w - hdrW - 24.0f);
        float norm = Math.Clampf((px - (hdrW + 12.0f)) / spanW, 0.0f, 1.0f);
        return norm * this._xamlSbDurationSec;
    }

    public float SecToDopeX(float sec, float w) {
        float hdrW = 142.0f;
        float spanW = Math.Maxf(80.0f, w - hdrW - 24.0f);
        float dur = Math.Maxf(0.1f, this._xamlSbDurationSec);
        return hdrW + 12.0f + spanW * Math.Clampf(sec / dur, 0.0f, 1.0f);
    }

    public void OnStoryboardDopeMouseDown(MouseButtonEventArgs e) {
        if (e == null || this._xamlSbDopeCanvas == null) { return; }
        Point pt = e.GetPosition(this._xamlSbDopeCanvas);
        float w = this._xamlSbDopeCanvas.ActualWidth > 40.0f ? this._xamlSbDopeCanvas.ActualWidth : 480.0f;
        float hdrW = 142.0f;
        float rulerH = 20.0f;
        float rowH = 26.0f;

        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) {
            float hEmpty = this._xamlSbDopeCanvas.ActualHeight > 30.0f ? this._xamlSbDopeCanvas.ActualHeight : 115.0f;
            float pillW = 148.0f;
            float pillH = 24.0f;
            float pillX = hdrW + Math.Maxf(16.0f, (w - hdrW - pillW) * 0.5f);
            float pillY = rulerH + Math.Maxf(10.0f, (hEmpty - rulerH - pillH) * 0.5f + 8.0f);
            if (pt.X >= pillX && pt.X <= pillX + pillW && pt.Y >= pillY && pt.Y <= pillY + pillH) {
                this.AddStoryboardTrack("Opacity", 0.0f, 1.0f);
                this.SyncXamlInspectorPlayheadValues();
                e.Handled = true;
                return;
            }
        }

        if (this._sbTrackTargets != null && this._sbTrackTargets.Length > 0 && pt.Y > rulerH) {
            int rowIdx = (int)EditorMath.Floorf((pt.Y - rulerH) / rowH);
            if (rowIdx >= 0 && rowIdx < this._sbTrackTargets.Length) {
                bool changedTrack = (this._sbSelectedTrackIdx != rowIdx);
                this._sbSelectedTrackIdx = rowIdx;
                if (changedTrack) {
                    this.LoadSplineFromTrack(rowIdx);
                }
                string kind = (this._sbTrackKinds != null && rowIdx < this._sbTrackKinds.Length) ? this._sbTrackKinds[rowIdx] : "Double";
                float[] kt = new float[0];
                string[] kv = new string[0];
                this.ParseTrackKeys(this._sbTrackKeysSpecs[rowIdx], kind, ref kt, ref kv);

                if (pt.X > hdrW) {
                    int hitKey = -1;
                    float bestDist = 9.0f;
                    for (int k = 0; k < kt.Length; k += 1) {
                        float kx = this.SecToDopeX(kt[k], w);
                        float d = Math.Absf(pt.X - kx);
                        if (d <= bestDist) {
                            bestDist = d;
                            hitKey = k;
                        }
                    }
                    if (hitKey >= 0) {
                        this._sbSelectedKeyIdx = hitKey;
                        this._sbSelectedKeyIsEnd = (hitKey > 0);
                        this._sbKeyDragging = true;
                        this.SyncStoryboardKeyValueBox();
                        this._xamlSbDopeCanvas.CaptureMouse();
                        this._xamlSbDopeCanvas.InvalidateDraw();
                        e.Handled = true;
                        return;
                    }
                } else {
                    this._sbSelectedKeyIdx = EditorMath.Clampi(this._sbSelectedKeyIdx, 0, EditorMath.Maxi(0, kt.Length - 1));
                    this.SyncStoryboardKeyValueBox();
                    this._xamlSbDopeCanvas.InvalidateDraw();
                    e.Handled = true;
                    return;
                }
            }
        }

        if (pt.X >= hdrW) {
            this._sbScrubDragging = true;
            this._xamlSbScrubPreviewActive = true;
            this._xamlSbPlayheadSec = this.DopeXToSec(pt.X, w);
            this.UpdateStoryboardTimeReadout();
            this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
            this.SyncAllRecordingChrome();
            this.SyncXamlInspectorPlayheadValues();
            this._xamlSbDopeCanvas.CaptureMouse();
            this._xamlSbDopeCanvas.InvalidateDraw();
            if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
            e.Handled = true;
        }
    }

    public void OnStoryboardDopeMouseMove(MouseEventArgs e) {
        if (e == null || this._xamlSbDopeCanvas == null) { return; }
        if (!this._sbScrubDragging && !this._sbKeyDragging) { return; }
        Point pt = e.GetPosition(this._xamlSbDopeCanvas);
        float w = this._xamlSbDopeCanvas.ActualWidth > 40.0f ? this._xamlSbDopeCanvas.ActualWidth : 480.0f;
        float snappedSec = (float)EditorMath.RoundToInt(this.DopeXToSec(pt.X, w) * 100.0f) * 0.01f;

        if (this._sbKeyDragging && this._sbTrackTargets != null && this._sbSelectedTrackIdx >= 0 && this._sbSelectedTrackIdx < this._sbTrackTargets.Length) {
            int idx = this._sbSelectedTrackIdx;
            string kind = this._sbTrackKinds[idx];
            float[] kt = new float[0];
            string[] kv = new string[0];
            this.ParseTrackKeys(this._sbTrackKeysSpecs[idx], kind, ref kt, ref kv);
            int kIdx = EditorMath.Clampi(this._sbSelectedKeyIdx, 0, EditorMath.Maxi(0, kt.Length - 1));
            if (kt.Length > 0) {
                float minT = (kIdx > 0) ? (kt[kIdx - 1] + 0.02f) : 0.0f;
                float maxT = (kIdx + 1 < kt.Length) ? (kt[kIdx + 1] - 0.02f) : this._xamlSbDurationSec;
                if (maxT < minT) { maxT = minT; }
                kt[kIdx] = Math.Clampf(snappedSec, minT, maxT);
                this._xamlSbScrubPreviewActive = true;
                this.CommitTrackKeysAt(idx, kt, kv);
                this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
                this.SyncAllRecordingChrome();
                this.SyncXamlInspectorPlayheadValues();
                this._xamlSbDopeCanvas.InvalidateDraw();
                if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
            }
            return;
        }

        if (this._sbScrubDragging) {
            this._xamlSbScrubPreviewActive = true;
            this._xamlSbPlayheadSec = snappedSec;
            this.UpdateStoryboardTimeReadout();
            this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
            this.SyncAllRecordingChrome();
            this.SyncXamlInspectorPlayheadValues();
            this._xamlSbDopeCanvas.InvalidateDraw();
            if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
        }
    }

    public void OnStoryboardDopeMouseUp(MouseButtonEventArgs e) {
        if (this._sbScrubDragging || this._sbKeyDragging) {
            this._sbScrubDragging = false;
            this._sbKeyDragging = false;
            if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.ReleaseMouseCapture(); }
            if (e != null) { e.Handled = true; }
        }
    }

    public void RenderXamlStoryboardDopeSheet(DrawingContext dc) {
        if (dc == null) { return; }
        float w = this._xamlSbDopeCanvas != null && this._xamlSbDopeCanvas.ActualWidth > 40.0f ? this._xamlSbDopeCanvas.ActualWidth : 480.0f;
        float h = this._xamlSbDopeCanvas != null && this._xamlSbDopeCanvas.ActualHeight > 30.0f ? this._xamlSbDopeCanvas.ActualHeight : 115.0f;
        dc.FillRect(0.0f, 0.0f, w, h, this.ThemeRgba("Theme.BgCanvas", 255u), -1);

        float hdrW = 142.0f;
        float rulerH = 20.0f;
        float rowH = 26.0f;

        dc.FillRect(0.0f, 0.0f, hdrW, h, this.ThemeRgba("Theme.BgPanel", 255u), -1);
        dc.FillRect(0.0f, 0.0f, w, rulerH, this.ThemeRgba("Theme.BgHeader", 255u), -1);
        dc.DrawLine(hdrW, 0.0f, hdrW, h, this.ThemeRgba("Theme.Border", 255u), 1.0f);
        dc.DrawLine(0.0f, rulerH, w, rulerH, this.ThemeRgba("Theme.Border", 255u), 1.0f);

        dc.DrawText("TARGET · PROPERTY", 8.0f, 2.0f, hdrW - 14.0f, 16.0f, "", 10.5f, this.ThemeRgba("Theme.TextMuted", 220u), HorizontalAlignment.Left, VerticalAlignment.Center);

        uint gridCol = this.ThemeRgba("Theme.BorderSubtle", 170u);
        uint tickCol = this.ThemeRgba("Theme.TextMuted", 210u);
        float dur = Math.Maxf(0.1f, this._xamlSbDurationSec);

        float spanW = Math.Maxf(80.0f, w - hdrW - 24.0f);
        for (int t = 0; t <= 8; t += 1) {
            float sec = dur * ((float)t / 8.0f);
            float tx = this.SecToDopeX(sec, w);
            bool isMaj = (t % 2 == 0);
            bool showLbl = (spanW >= 235.0f) ? isMaj : (t == 0 || t == 4 || t == 8);
            if (isMaj) {
                dc.DrawLine(tx, rulerH - 5.0f, tx, h, gridCol, 1.0f);
                if (showLbl) {
                    string lbl = this.FormatFixed2(sec) + "s";
                    if (t == 0) {
                        dc.DrawText(lbl, tx + 2.0f, 1.0f, 44.0f, 14.0f, "", 10.5f, tickCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                    } else if (t == 8) {
                        dc.DrawText(lbl, tx - 42.0f, 1.0f, 42.0f, 14.0f, "", 10.5f, tickCol, HorizontalAlignment.Right, VerticalAlignment.Center);
                    } else {
                        dc.DrawText(lbl, tx - 21.0f, 1.0f, 42.0f, 14.0f, "", 10.5f, tickCol, HorizontalAlignment.Center, VerticalAlignment.Center);
                    }
                }
            } else {
                dc.DrawLine(tx, rulerH - 3.0f, tx, rulerH, tickCol, 0.8f);
            }
        }

        string fallbackTag = (this._xamlAdornerTag != null && this._xamlAdornerTag.Length > 0) ? this._xamlAdornerTag : "Element";
        string selName = this.GetSelectedXamlElementName();
        string defaultLabelTarget = selName.Length > 0 ? ("#" + selName) : fallbackTag;

        uint keyStartCol = ParseUtil.PackArgb(255u, 56u, 189u, 248u);
        uint keyMidCol = ParseUtil.PackArgb(255u, 34u, 197u, 94u);
        uint keyEndCol = ParseUtil.PackArgb(255u, 245u, 158u, 11u);
        uint keyDiscCol = ParseUtil.PackArgb(255u, 168u, 85u, 247u);
        uint whiteRgba = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
        uint barFill = this.ThemeRgba("Theme.Accent", 52u);
        uint barStroke = this.ThemeRgba("Theme.AccentHover", 150u);

        int trCount = this._sbTrackTargets != null ? this._sbTrackTargets.Length : 0;
        if (trCount == 0) {
            dc.DrawText("No animated tracks", 8.0f, rulerH + 10.0f, hdrW - 14.0f, 16.0f, "", 11.0f,
                this.ThemeRgba("Theme.TextMuted", 215u), HorizontalAlignment.Left, VerticalAlignment.Center);
            dc.DrawText("Ctrl+Wheel: Zoom", 8.0f, rulerH + 26.0f, hdrW - 14.0f, 14.0f, "", 10.0f,
                this.ThemeRgba("Theme.TextMuted", 165u), HorizontalAlignment.Left, VerticalAlignment.Center);

            string hintTxt = "Honest State · Toggle [● Record] or click below to keyframe";
            dc.DrawText(hintTxt, hdrW + 14.0f, rulerH + 8.0f, Math.Maxf(120.0f, w - hdrW - 28.0f), 16.0f, "", 11.0f,
                this.ThemeRgba("Theme.TextSecondary", 220u), HorizontalAlignment.Center, VerticalAlignment.Center);

            float pillW = 148.0f;
            float pillH = 24.0f;
            float pillX = hdrW + Math.Maxf(16.0f, (w - hdrW - pillW) * 0.5f);
            float pillY = rulerH + Math.Maxf(10.0f, (h - rulerH - pillH) * 0.5f + 8.0f);
            uint ctaFill = ParseUtil.PackArgb(235u, 0u, 122u, 204u);
            uint ctaStroke = ParseUtil.PackArgb(255u, 55u, 148u, 255u);
            dc.FillRoundedRect(pillX, pillY, pillW, pillH, 4.0f, 4.0f, ctaFill, -1);
            dc.StrokeRoundedRect(pillX, pillY, pillW, pillH, 4.0f, 4.0f, ctaStroke, 1.0f);
            dc.DrawText("+ Add Opacity Track", pillX + 6.0f, pillY + 2.0f, pillW - 12.0f, pillH - 4.0f, "", 11.0f,
                whiteRgba, HorizontalAlignment.Center, VerticalAlignment.Center);
        }
        for (int r = 0; r < trCount; r += 1) {
            float ry = rulerH + (float)r * rowH;
            if (ry > h) { break; }
            bool isSelRow = (r == this._sbSelectedTrackIdx);
            if (isSelRow) {
                dc.FillRect(0.0f, ry, hdrW, rowH, this.ThemeRgba("Theme.BgSelected", 120u), -1);
                dc.FillRect(hdrW + 1.0f, ry, w - hdrW, rowH, this.ThemeRgba("Theme.Accent", 20u), -1);
            }
            dc.DrawLine(0.0f, ry + rowH, w, ry + rowH, gridCol, 0.8f);

            string kind = (this._sbTrackKinds != null && r < this._sbTrackKinds.Length) ? this._sbTrackKinds[r] : "Double";
            float[] kt = new float[0];
            string[] kv = new string[0];
            this.ParseTrackKeys(this._sbTrackKeysSpecs[r], kind, ref kt, ref kv);

            string tLbl = (this._sbTrackTargets[r] != null && this._sbTrackTargets[r].Length > 0)
                ? ("#" + this._sbTrackTargets[r])
                : defaultLabelTarget;
            string rowTitle = tLbl + "." + this._sbTrackProps[r];
            dc.DrawText(rowTitle, 8.0f, ry + 1.0f, hdrW - 12.0f, 14.0f, "", 11.5f,
                isSelRow ? whiteRgba : this.ThemeRgba("Theme.TextPrimary", 245u),
                HorizontalAlignment.Left, VerticalAlignment.Center);

            string subTxt = EditorMath.IntToStr(kt.Length) + " keys";
            if (kt.Length >= 2) {
                subTxt = kv[0] + " -> " + kv[kv.Length - 1] + (kt.Length > 2 ? (" (" + EditorMath.IntToStr(kt.Length) + "k)") : "");
            }
            dc.DrawText(subTxt, 8.0f, ry + 13.0f, hdrW - 12.0f, 12.0f, "", 10.5f,
                this.ThemeRgba("Theme.TextMuted", 215u), HorizontalAlignment.Left, VerticalAlignment.Center);

            if (kt.Length > 0) {
                float kxFirst = this.SecToDopeX(kt[0], w);
                float kxLast = this.SecToDopeX(kt[kt.Length - 1], w);
                float midY = ry + rowH * 0.5f;

                if (kxLast > kxFirst + 2.0f) {
                    dc.FillRoundedRect(kxFirst, midY - 4.0f, kxLast - kxFirst, 8.0f, 3.0f, 3.0f, barFill, -1);
                    dc.StrokeRoundedRect(kxFirst, midY - 4.0f, kxLast - kxFirst, 8.0f, 3.0f, 3.0f, barStroke, 1.0f);
                }

                for (int k = 0; k < kt.Length; k += 1) {
                    float kx = this.SecToDopeX(kt[k], w);
                    bool isSelKey = (isSelRow && k == this._sbSelectedKeyIdx);
                    uint fillCol = keyMidCol;
                    if (kind == "Color") {
                        fillCol = ParseUtil.ParseHexColor(kv[k], keyStartCol);
                    } else if (kind == "Discrete") {
                        fillCol = keyDiscCol;
                    } else if (k == 0) {
                        fillCol = keyStartCol;
                    } else if (k == kt.Length - 1) {
                        fillCol = keyEndCol;
                    }
                    dc.DrawPath("M 5 0 L 10 5 L 5 10 L 0 5 Z", kx - 5.0f, midY - 5.0f, 10.0f, 10.0f,
                        fillCol, isSelKey ? whiteRgba : fillCol, isSelKey ? 1.8f : 1.0f);
                }
            }
        }

        uint playRed = this.ThemeRgba("Theme.Danger", 255u);
        float phX = this.SecToDopeX(this._xamlSbPlayheadSec, w);
        dc.FillRoundedRect(phX - 5.0f, rulerH - 8.0f, 10.0f, 8.0f, 2.0f, 2.0f, playRed, -1);
        dc.DrawLine(phX, rulerH, phX, h, playRed, 1.6f);
    }

    public void OnStoryboardEasingMouseDown(MouseButtonEventArgs e) {
        if (e == null || this._xamlSbEasingCanvas == null) { return; }
        Point pt = e.GetPosition(this._xamlSbEasingCanvas);
        float w = this._xamlSbEasingCanvas.ActualWidth > 30.0f ? this._xamlSbEasingCanvas.ActualWidth : 210.0f;
        float h = this._xamlSbEasingCanvas.ActualHeight > 30.0f ? this._xamlSbEasingCanvas.ActualHeight : 110.0f;
        float padL = 16.0f;
        float padT = 10.0f;
        float padB = 20.0f;
        float gw = Math.Maxf(30.0f, w - padL * 2.0f);
        float gh = Math.Maxf(24.0f, h - padT - padB);
        float x0 = padL;
        float y0 = padT + gh;

        float p1x = x0 + gw * this._sbBezX1;
        float p1y = y0 - gh * this._sbBezY1;
        float p2x = x0 + gw * this._sbBezX2;
        float p2y = y0 - gh * this._sbBezY2;

        float d1 = Math.Absf(pt.X - p1x) + Math.Absf(pt.Y - p1y);
        float d2 = Math.Absf(pt.X - p2x) + Math.Absf(pt.Y - p2y);
        if (d1 <= 14.0f && d1 <= d2) {
            this._sbEaseDragHandle = 1;
        } else if (d2 <= 14.0f) {
            this._sbEaseDragHandle = 2;
        } else {
            this._sbEaseDragHandle = (d1 < d2) ? 1 : 2;
            this.UpdateEasingHandleFromPoint(pt.X, pt.Y, x0, y0, gw, gh);
        }
        this._xamlSbEasingCanvas.CaptureMouse();
        e.Handled = true;
    }

    public void UpdateEasingHandleFromPoint(float px, float py, float x0, float y0, float gw, float gh) {
        float nx = Math.Clampf((px - x0) / gw, 0.0f, 1.0f);
        float ny = Math.Clampf((y0 - py) / gh, -0.35f, 1.45f);
        if (this._sbEaseDragHandle == 1) {
            this._sbBezX1 = nx;
            this._sbBezY1 = ny;
        } else if (this._sbEaseDragHandle == 2) {
            this._sbBezX2 = nx;
            this._sbBezY2 = ny;
        }
        this._xamlSbEasingPreset = "Custom";
        this.SetXamlStoryboardEasing("Custom");
    }

    public void OnStoryboardEasingMouseMove(MouseEventArgs e) {
        if (e == null || this._xamlSbEasingCanvas == null || this._sbEaseDragHandle == 0) { return; }
        Point pt = e.GetPosition(this._xamlSbEasingCanvas);
        float w = this._xamlSbEasingCanvas.ActualWidth > 30.0f ? this._xamlSbEasingCanvas.ActualWidth : 210.0f;
        float h = this._xamlSbEasingCanvas.ActualHeight > 30.0f ? this._xamlSbEasingCanvas.ActualHeight : 110.0f;
        float padL = 16.0f;
        float padT = 10.0f;
        float padB = 20.0f;
        float gw = Math.Maxf(30.0f, w - padL * 2.0f);
        float gh = Math.Maxf(24.0f, h - padT - padB);
        this.UpdateEasingHandleFromPoint(pt.X, pt.Y, padL, padT + gh, gw, gh);
    }

    public void OnStoryboardEasingMouseUp(MouseButtonEventArgs e) {
        if (this._sbEaseDragHandle != 0) {
            this._sbEaseDragHandle = 0;
            if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.ReleaseMouseCapture(); }
            if (e != null) { e.Handled = true; }
        }
    }

    public void RenderXamlStoryboardEasingCurve(DrawingContext dc) {
        if (dc == null) { return; }
        float w = this._xamlSbEasingCanvas != null && this._xamlSbEasingCanvas.ActualWidth > 30.0f ? this._xamlSbEasingCanvas.ActualWidth : 210.0f;
        float h = this._xamlSbEasingCanvas != null && this._xamlSbEasingCanvas.ActualHeight > 30.0f ? this._xamlSbEasingCanvas.ActualHeight : 110.0f;
        dc.FillRoundedRect(0.0f, 0.0f, w, h, 4.0f, 4.0f, this.ThemeRgba("Theme.BgDeep", 255u), -1);

        float padL = 16.0f;
        float padT = 10.0f;
        float padB = 20.0f;
        float gw = Math.Maxf(30.0f, w - padL * 2.0f);
        float gh = Math.Maxf(24.0f, h - padT - padB);
        float x0 = padL;
        float y0 = padT + gh;
        float x3 = padL + gw;
        float y3 = padT;

        uint boxBorder = this.ThemeRgba("Theme.Border", 200u);
        uint subGrid = this.ThemeRgba("Theme.BorderSubtle", 110u);
        for (int gi = 1; gi < 4; gi += 1) {
            float gx = x0 + gw * ((float)gi * 0.25f);
            float gy = y3 + gh * ((float)gi * 0.25f);
            dc.DrawLine(gx, y3, gx, y0, subGrid, 0.7f);
            dc.DrawLine(x0, gy, x3, gy, subGrid, 0.7f);
        }
        dc.StrokeRect(x0, y3, gw, gh, boxBorder, 1.0f);
        dc.DrawLine(x0, y0, x3, y3, subGrid, 0.9f);

        float c1x = x0 + gw * this._sbBezX1;
        float c1y = y0 - gh * this._sbBezY1;
        float c2x = x0 + gw * this._sbBezX2;
        float c2y = y0 - gh * this._sbBezY2;

        uint armCol = ParseUtil.PackArgb(165u, 245u, 158u, 11u);
        dc.DrawLine(x0, y0, c1x, c1y, armCol, 1.1f);
        dc.DrawLine(x3, y3, c2x, c2y, armCol, 1.1f);

        uint curveCol = this.ThemeRgba("Theme.AccentHover", 255u);
        float px = x0;
        float py = y0;
        for (int s = 1; s <= 28; s += 1) {
            float t = (float)s / 28.0f;
            float u = 1.0f - t;
            float bx = u * u * u * x0 + 3.0f * u * u * t * c1x + 3.0f * u * t * t * c2x + t * t * t * x3;
            float by = u * u * u * y0 + 3.0f * u * u * t * c1y + 3.0f * u * t * t * c2y + t * t * t * y3;
            dc.DrawLine(px, py, bx, by, curveCol, 2.0f);
            px = bx;
            py = by;
        }

        float normTime = Math.Clampf(this._xamlSbPlayheadSec / Math.Maxf(0.1f, this._xamlSbDurationSec), 0.0f, 1.0f);
        if (this._sbTrackTargets != null && this._sbSelectedTrackIdx >= 0 && this._sbSelectedTrackIdx < this._sbTrackTargets.Length) {
            float st0 = this._sbTrackStarts[this._sbSelectedTrackIdx];
            float st1 = Math.Maxf(st0 + 0.02f, this._sbTrackEnds[this._sbSelectedTrackIdx]);
            normTime = Math.Clampf((this._xamlSbPlayheadSec - st0) / (st1 - st0), 0.0f, 1.0f);
        }
        float evalY = this.EvaluateStoryboardBezier(normTime);
        dc.FillEllipse(x0 + gw * normTime, y0 - gh * evalY, 3.5f, 3.5f, this.ThemeRgba("Theme.Danger", 255u));

        uint whiteRgba = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
        uint p1Col = ParseUtil.PackArgb(255u, 245u, 158u, 11u);
        uint p2Col = ParseUtil.PackArgb(255u, 34u, 211u, 238u);
        dc.FillEllipse(c1x, c1y, 4.0f, 4.0f, p1Col);
        dc.StrokeEllipse(c1x, c1y, 4.0f, 4.0f, whiteRgba, 1.1f);
        dc.FillEllipse(c2x, c2y, 4.0f, 4.0f, p2Col);
        dc.StrokeEllipse(c2x, c2y, 4.0f, 4.0f, whiteRgba, 1.1f);

        string bezTxt = "(" + this.FormatFixed2(this._sbBezX1) + ", " + this.FormatFixed2(this._sbBezY1) + ", " +
                        this.FormatFixed2(this._sbBezX2) + ", " + this.FormatFixed2(this._sbBezY2) + ")";
        dc.DrawText(bezTxt, 4.0f, h - 15.0f, w - 8.0f, 13.0f, "", 10.5f,
            this.ThemeRgba("Theme.TextMuted", 215u), HorizontalAlignment.Center, VerticalAlignment.Center);
    }
}
