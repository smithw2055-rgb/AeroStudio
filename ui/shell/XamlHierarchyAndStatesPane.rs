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
    public string _xamlNewVsmGroupDraft = "CommonStates";
    public string _xamlNewVsmStateDraft = "";
    public string[] _xamlStateGroups;
    public string[] _xamlStateNames;
    public string[] _xamlStateDurations;

    // Real DOM Triggers State
    public int[] _xamlTrigIndices;
    public string[] _xamlTrigKinds;
    public string[] _xamlTrigConditions;
    public string[] _xamlTrigSetters;
    public bool _xamlNewTrigIsData = false;
    public string _xamlNewTrigProp = "IsMouseOver";
    public string _xamlNewTrigMatch = "True";
    public string _xamlNewTrigSetterProp = "Opacity";
    public string _xamlNewTrigSetterVal = "0.90";

    // Resources 2.0 State
    public string[] _xamlResKeys;
    public string[] _xamlResKinds;
    public string[] _xamlResValues;
    public string[] _xamlResScopes;
    public string[] _xamlResFiles;
    public int[] _xamlResLines;

    // Bottom: Interactive UI Storyboard & Easing Curve Editor
    public DockPane _paneXamlStoryboard;
    public UIElement PaneRootXamlStoryboard;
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
        host.SetRowDefinitions("32,28,Auto,*");

        var bar = this.MakeStandardToolBar();
        UIElement.SetGridRow(bar, 0);

        var btnAddCtrl = this.MakeCompactIconButton("add", "Insert Child Control (Ctrl+Space)", "Theme.Accent", "Theme.TextOnAccent", "");
        this.MarkButtonLocalChrome(btnAddCtrl);
        btnAddCtrl.Click += (object s, RoutedEventArgs e) => { self.OpenXamlQuickInsertPopup(); };

        var btnWrapGrid = this.MakeCompactIconButton("layout_grid", "Wrap Selected in <Grid> (Ctrl+G)", "Theme.BgInput", "Theme.AccentHover", "");
        this.MarkButtonLocalChrome(btnWrapGrid);
        btnWrapGrid.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "Grid"));
        };

        var btnWrapStack = this.MakeCompactIconButton("widget_stack", "Wrap Selected in <StackPanel>", "Theme.BgInput", "Theme.Info", "");
        this.MarkButtonLocalChrome(btnWrapStack);
        btnWrapStack.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "StackPanel"));
        };

        var btnUnwrap = this.MakeCompactIconButton("unwrap", "Unwrap Selected Container (Ctrl+Shift+G)", "Theme.BgInput", "Theme.TextSecondary", "xaml_unwrap_selected");

        var btnMoveUp = this.MakeCompactIconButton("arrow_up", "Move Element Up in Parent", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(btnMoveUp);
        btnMoveUp.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_reorder_selected", self.EncodePayloadPair("extra.delta", "-1"));
        };

        var btnMoveDown = this.MakeCompactIconButton("arrow_down", "Move Element Down in Parent", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(btnMoveDown);
        btnMoveDown.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_reorder_selected", self.EncodePayloadPair("extra.delta", "1"));
        };

        var btnDup = this.MakeCompactIconButton("duplicate", "Duplicate Selected Element (Ctrl+D)", "Theme.BgInput", "Theme.TextSecondary", "xaml_duplicate_selected");
        var btnDelElem = this.MakeCompactIconButton("trash", "Delete Selected XAML Element (Del)", "Theme.BgInput", "Theme.Danger", "xaml_delete_selected");

        this._btnXamlShowNonVisual = this.MakeTinyButton("DOM", "Show/Hide Non-Visual XAML Nodes (<Resources>, <RowDefinition>, <Storyboard>)", "Theme.BgInput", "Theme.TextMuted", "");
        this._btnXamlShowNonVisual.Height = 22.0f;
        this._btnXamlShowNonVisual.FontSize = 9.5f;
        this.MarkButtonLocalChrome(this._btnXamlShowNonVisual);
        this._btnXamlShowNonVisual.Click += (object s, RoutedEventArgs e) => {
            self._xamlShowNonVisualNodes = !self._xamlShowNonVisualNodes;
            self.BindThemeBackground(self._btnXamlShowNonVisual, self._xamlShowNonVisualNodes ? "Theme.AccentSubtle" : "Theme.BgInput");
            self.BindThemeForeground(self._btnXamlShowNonVisual, self._xamlShowNonVisualNodes ? "Theme.AccentHover" : "Theme.TextMuted");
            self.HostCommitXamlDomTree();
        };

        this._xamlObjectsSummaryText = new TextBlock("0 elems");
        this._xamlObjectsSummaryText.FontSize = 10.0f;
        this.BindThemeForeground(this._xamlObjectsSummaryText, "Theme.TextMuted");
        this._xamlObjectsSummaryText.VerticalAlignment = VerticalAlignment.Center;
        this._xamlObjectsSummaryText.Margin = new Thickness(3.0f, 0.0f, 0.0f, 0.0f);

        bar.AddItem(btnAddCtrl);
        bar.AddItem(btnWrapGrid);
        bar.AddItem(btnWrapStack);
        bar.AddItem(btnUnwrap);
        bar.AddItem(this.MakeToolbarSeparator());
        bar.AddItem(btnMoveUp);
        bar.AddItem(btnMoveDown);
        bar.AddItem(btnDup);
        bar.AddItem(btnDelElem);
        bar.AddItem(this._btnXamlShowNonVisual);
        bar.AddItem(this._xamlObjectsSummaryText);

        this._xamlObjectsSearchBox = new TextBox();
        this._xamlObjectsSearchBox.MinWidth = 0.0f;
        this._xamlObjectsSearchBox.MinHeight = 0.0f;
        this._xamlObjectsSearchBox.PlaceholderText = "Filter Objects & Timeline (<Tag>, #Name, Text)...";
        this._xamlObjectsSearchBox.Height = 23.0f;
        this._xamlObjectsSearchBox.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        this._xamlObjectsSearchBox.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        this._xamlObjectsSearchBox.FontSize = 10.5f;
        UIElement.SetGridRow(this._xamlObjectsSearchBox, 1);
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

        var scroll = new ScrollViewer();
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        scroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(scroll, 3);
        if (this.XamlDomTree == null) {
            this.XamlDomTree = new TreeView();
        }
        this.XamlDomTree.Focusable = true;
        this.XamlDomTree.Margin = new Thickness(4.0f);
        this.XamlDomTree.Padding = new Thickness(2.0f, 3.0f, 2.0f, 3.0f);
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
        scroll.Content = this.XamlDomTree;

        host.AddChild(bar);
        host.AddChild(this._xamlObjectsSearchBox);
        host.AddChild(this._xamlTemplateContractCard);
        host.AddChild(scroll);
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
        hdrTb.FontSize = 10.0f;
        hdrTb.FontWeight = "Bold";
        this.BindThemeForeground(hdrTb, allHealthy ? "Theme.Success" : "Theme.Warning");
        hdrTb.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(hdrTb, 0);

        var btnExitScope = this.MakeTinyButton("← Exit", "Exit Template Isolation Scope", "Theme.BgInput", "Theme.AccentHover", "");
        btnExitScope.Height = 18.0f;
        btnExitScope.FontSize = 9.0f;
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
            string fgKey = "Theme.Success";
            if (present && typeOk) {
                statusTxt = "✓ " + pName + " (" + pType + ")";
                fgKey = "Theme.Success";
            } else if (present && !typeOk) {
                statusTxt = "⚠ Type mismatch " + pName + " (expect " + pType + ")";
                fgKey = "Theme.Warning";
            } else {
                statusTxt = "⚠ Missing " + pName + " (" + pType + ")";
                fgKey = "Theme.Warning";
            }

            var pTb = new TextBlock(statusTxt);
            pTb.FontSize = 9.8f;
            pTb.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
            pTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(pTb, fgKey);
            UIElement.SetGridColumn(pTb, 0);
            pRow.AddChild(pTb);

            if (!present || !typeOk) {
                var btnFix = this.MakeTinyButton("+ Fix", "Synthesize Missing " + pName + " (<" + pType + ">)", "Theme.AccentSubtle", "Theme.AccentHover", "");
                btnFix.Height = 18.0f;
                btnFix.FontSize = 9.0f;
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

        this._xamlTrigIndices = new int[0];
        this._xamlTrigKinds = new string[0];
        this._xamlTrigConditions = new string[0];
        this._xamlTrigSetters = new string[0];
        this._xamlNewTrigIsData = false;
        this._xamlNewTrigProp = "IsMouseOver";
        this._xamlNewTrigMatch = "True";
        this._xamlNewTrigSetterProp = "Opacity";
        this._xamlNewTrigSetterVal = "0.90";

        this._xamlResKeys = new string[0];
        this._xamlResKinds = new string[0];
        this._xamlResValues = new string[0];
        this._xamlResScopes = new string[0];
        this._xamlResFiles = new string[0];
        this._xamlResLines = new int[0];

        var host = new Grid();
        host.SetRowDefinitions("30,*");

        var tabBar = this.MakeStandardToolBar();
        UIElement.SetGridRow(tabBar, 0);

        this._btnXamlTabStates = this.MakeTinyButton("States (VSM)", "Visual State Manager Groups & Recording", "Theme.Accent", "Theme.TextOnAccent", "");
        this.MarkButtonLocalChrome(this._btnXamlTabStates);
        this._btnXamlTabStates.Click += (object s, RoutedEventArgs e) => { self.SelectXamlLeftSubTab("States"); };

        this._btnXamlTabTriggers = this.MakeTinyButton("Triggers", "WPF Property & Data Triggers", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnXamlTabTriggers);
        this._btnXamlTabTriggers.Click += (object s, RoutedEventArgs e) => { self.SelectXamlLeftSubTab("Triggers"); };

        this._btnXamlTabResources = this.MakeTinyButton("Resources", "Document, App.xaml & Merged ResourceDictionaries", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnXamlTabResources);
        this._btnXamlTabResources.Click += (object s, RoutedEventArgs e) => { self.SelectXamlLeftSubTab("Resources"); };

        tabBar.AddItem(this._btnXamlTabStates);
        tabBar.AddItem(this._btnXamlTabTriggers);
        tabBar.AddItem(this._btnXamlTabResources);

        this._xamlVsmRecordFrame = new Border();
        this.BindThemeBackground(this._xamlVsmRecordFrame, "Theme.BgPanel");
        this.BindThemeBorder(this._xamlVsmRecordFrame, "Theme.Border");
        this._xamlVsmRecordFrame.BorderThickness = new Thickness(1.0f);
        UIElement.SetGridRow(this._xamlVsmRecordFrame, 1);

        var scroll = new ScrollViewer();
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        var rootStack = new StackPanel();
        rootStack.Orientation = Orientation.Vertical;
        rootStack.Margin = new Thickness(6.0f);
        rootStack.Spacing = 4.0f;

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
        this._xamlVsmRecordFrame.Child = scroll;

        host.AddChild(tabBar);
        host.AddChild(this._xamlVsmRecordFrame);
        this.RebuildXamlStatesAndResourcesUi();
        return host;
    }

    public void SelectXamlLeftSubTab(string tab) {
        this._xamlLeftSubTab = tab == null ? "States" : tab;
        bool isSt = (this._xamlLeftSubTab == "States");
        bool isTr = (this._xamlLeftSubTab == "Triggers");
        bool isRs = (this._xamlLeftSubTab == "Resources");
        if (this._btnXamlTabStates != null) {
            this.BindThemeBackground(this._btnXamlTabStates, isSt ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnXamlTabStates, isSt ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnXamlTabTriggers != null) {
            this.BindThemeBackground(this._btnXamlTabTriggers, isTr ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnXamlTabTriggers, isTr ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnXamlTabResources != null) {
            this.BindThemeBackground(this._btnXamlTabResources, isRs ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnXamlTabResources, isRs ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._xamlStatesBody != null) { this._xamlStatesBody.Visibility = isSt ? Visibility.Visible : Visibility.Collapsed; }
        if (this._xamlTriggersBody != null) { this._xamlTriggersBody.Visibility = isTr ? Visibility.Visible : Visibility.Collapsed; }
        if (this._xamlResourcesBody != null) { this._xamlResourcesBody.Visibility = isRs ? Visibility.Visible : Visibility.Collapsed; }
    }

    public void HostClearXamlResources() {
        this._xamlResKeys = new string[0];
        this._xamlResKinds = new string[0];
        this._xamlResValues = new string[0];
        this._xamlResScopes = new string[0];
        this._xamlResFiles = new string[0];
        this._xamlResLines = new int[0];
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
            if (this._xamlSbTitleText != null) {
                this._xamlSbTitleText.Text = sbName;
            }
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
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) {
            this.InitDefaultStoryboardTracks();
        }
        this.UpdateStoryboardTimeReadout();
        this.SyncStoryboardKeyValueBox();
        this.RebuildXamlStatesAndResourcesUi();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
    }

    public void RebuildXamlTriggersUi() {
        if (this._xamlTriggersBody == null) { return; }
        var self = this;
        this.ClearPanelChildrenSafely(this._xamlTriggersBody);

        var tip = new TextBlock("DOM Triggers (<Style.Triggers> / <ControlTemplate.Triggers>)");
        tip.FontSize = 10.0f;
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
            var emptyTb = new TextBlock("No DOM triggers on active element/template. Add a Property Trigger or DataTrigger below.");
            emptyTb.FontSize = 9.8f;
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
                row.SetColumnDefinitions("Auto,*,20");
                row.ColumnSpacing = 5.0f;

                var badge = new TextBlock(isData ? "[Data]" : "[Prop]");
                badge.FontSize = 9.5f;
                badge.FontWeight = "Bold";
                badge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(badge, isData ? "Theme.AccentHover" : "Theme.Warning");
                UIElement.SetGridColumn(badge, 0);

                string bodyTxt = tCond + (tSet.Length > 0 ? ("  ->  " + tSet) : "");
                var tb = new TextBlock(bodyTxt);
                tb.FontSize = 9.8f;
                tb.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
                tb.TextWrapping = TextWrapping.Wrap;
                tb.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(tb, "Theme.TextPrimary");
                UIElement.SetGridColumn(tb, 1);

                var btnDel = this.MakeTinyButton("×", "Delete Trigger #" + EditorMath.IntToStr(capIdx), "Theme.BgInput", "Theme.Danger", "");
                btnDel.Width = 18.0f;
                btnDel.Height = 18.0f;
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

        // Inline Creator Card (+ Property Trigger / + DataTrigger)
        var addCard = new Border();
        addCard.CornerRadius = new CornerRadius(4.0f);
        addCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        addCard.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(addCard, "Theme.BgHeader");
        this.BindThemeBorder(addCard, "Theme.Border");

        var addStack = new StackPanel();
        addStack.Orientation = Orientation.Vertical;
        addStack.Spacing = 4.0f;

        var kindRow = new Grid();
        kindRow.SetColumnDefinitions("*,*");
        kindRow.ColumnSpacing = 3.0f;
        var btnPropKind = this.MakeTinyButton("Property Trigger", "Create <Trigger Property=\"...\" Value=\"...\">",
            !this._xamlNewTrigIsData ? "Theme.Accent" : "Theme.BgInput",
            !this._xamlNewTrigIsData ? "Theme.TextOnAccent" : "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(btnPropKind);
        UIElement.SetGridColumn(btnPropKind, 0);
        btnPropKind.Click += (object s, RoutedEventArgs e) => {
            self._xamlNewTrigIsData = false;
            if (self._xamlNewTrigProp == "LowHealth") { self._xamlNewTrigProp = "IsMouseOver"; }
            self.RebuildXamlTriggersUi();
        };

        var btnDataKind = this.MakeTinyButton("DataTrigger", "Create <DataTrigger Binding=\"{Binding ...}\" Value=\"...\">",
            this._xamlNewTrigIsData ? "Theme.Accent" : "Theme.BgInput",
            this._xamlNewTrigIsData ? "Theme.TextOnAccent" : "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(btnDataKind);
        UIElement.SetGridColumn(btnDataKind, 1);
        btnDataKind.Click += (object s, RoutedEventArgs e) => {
            self._xamlNewTrigIsData = true;
            if (self._xamlNewTrigProp == "IsMouseOver") { self._xamlNewTrigProp = "LowHealth"; }
            self.RebuildXamlTriggersUi();
        };
        kindRow.AddChild(btnPropKind);
        kindRow.AddChild(btnDataKind);
        addStack.AddChild(kindRow);

        var condRow = new Grid();
        condRow.SetColumnDefinitions("*,18,*");
        condRow.ColumnSpacing = 3.0f;
        var propBox = this.MakeCompactXamlTextBox(this._xamlNewTrigProp, this._xamlNewTrigIsData ? "Binding Path" : "Property", 10.0f);
        var eqLbl = new TextBlock("==");
        eqLbl.FontSize = 9.5f;
        eqLbl.HorizontalAlignment = HorizontalAlignment.Center;
        eqLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(eqLbl, "Theme.TextMuted");
        var matchBox = this.MakeCompactXamlTextBox(this._xamlNewTrigMatch, "Value", 10.0f);
        UIElement.SetGridColumn(propBox, 0);
        UIElement.SetGridColumn(eqLbl, 1);
        UIElement.SetGridColumn(matchBox, 2);
        condRow.AddChild(propBox);
        condRow.AddChild(eqLbl);
        condRow.AddChild(matchBox);
        addStack.AddChild(condRow);

        var setRow = new Grid();
        setRow.SetColumnDefinitions("*,18,*,Auto");
        setRow.ColumnSpacing = 3.0f;
        var setPropBox = this.MakeCompactXamlTextBox(this._xamlNewTrigSetterProp, "Setter Prop", 10.0f);
        var arrowLbl = new TextBlock("=");
        arrowLbl.FontSize = 9.5f;
        arrowLbl.HorizontalAlignment = HorizontalAlignment.Center;
        arrowLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(arrowLbl, "Theme.TextMuted");
        var setValBox = this.MakeCompactXamlTextBox(this._xamlNewTrigSetterVal, "Setter Val", 10.0f);

        string btnAddLbl = this._xamlNewTrigIsData ? "+ DataTrigger" : "+ Property Trigger";
        var btnAddTrig = this.MakeTinyButton(btnAddLbl, "Insert or Update Trigger in XAML DOM", "Theme.AccentSubtle", "Theme.AccentHover", "");
        btnAddTrig.Height = 22.0f;
        this.MarkButtonLocalChrome(btnAddTrig);
        btnAddTrig.Click += (object s, RoutedEventArgs e) => {
            string pPath = propBox.Text == null ? "" : propBox.Text.Trim();
            string mVal = matchBox.Text == null ? "" : matchBox.Text.Trim();
            string sProp = setPropBox.Text == null ? "" : setPropBox.Text.Trim();
            string sVal = setValBox.Text == null ? "" : setValBox.Text.Trim();
            if (pPath.Length == 0 || sProp.Length == 0) { return; }
            self._xamlNewTrigProp = pPath;
            self._xamlNewTrigMatch = mVal;
            self._xamlNewTrigSetterProp = sProp;
            self._xamlNewTrigSetterVal = sVal;
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlCtxSelectedId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlCtxSelectedId)) +
                         self.EncodePayloadPair("extra.isDataTrigger", self._xamlNewTrigIsData ? "1" : "0") +
                         self.EncodePayloadPair("propPath", pPath) +
                         self.EncodePayloadPair("extra.matchValue", mVal) +
                         self.EncodePayloadPair("extra.setterProp", sProp) +
                         self.EncodePayloadPair("textPayload", sVal);
            self.DispatchCommand("xaml_upsert_trigger", enc);
        };

        UIElement.SetGridColumn(setPropBox, 0);
        UIElement.SetGridColumn(arrowLbl, 1);
        UIElement.SetGridColumn(setValBox, 2);
        UIElement.SetGridColumn(btnAddTrig, 3);
        setRow.AddChild(setPropBox);
        setRow.AddChild(arrowLbl);
        setRow.AddChild(setValBox);
        setRow.AddChild(btnAddTrig);
        addStack.AddChild(setRow);

        addCard.Child = addStack;
        this._xamlTriggersBody.AddChild(addCard);
    }

    public void RebuildXamlStatesAndResourcesUi() {
        var self = this;
        if (this._xamlStatesBody != null) {
            this.ClearPanelChildrenSafely(this._xamlStatesBody);

            var recRow = new WrapPanel();
            recRow.Orientation = Orientation.Horizontal;
            recRow.Spacing = 4.0f;
            var btnRec = this.MakeTinyButton(
                this._xamlVsmRecording ? "● REC ON" : "○ Record State",
                "Toggle Blend Red-Frame VisualState Delta Recording (Intercepts Inspector & Artboard Edits)",
                this._xamlVsmRecording ? "Theme.Danger" : "Theme.BgInput",
                this._xamlVsmRecording ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                "");
            this.MarkButtonLocalChrome(btnRec);
            btnRec.Click += (object s, RoutedEventArgs e) => {
                self._xamlVsmRecording = !self._xamlVsmRecording;
                if (self._xamlVsmRecordFrame != null) {
                    self.BindThemeBorder(self._xamlVsmRecordFrame, self._xamlVsmRecording ? "Theme.Danger" : "Theme.Border");
                    self._xamlVsmRecordFrame.BorderThickness = new Thickness(self._xamlVsmRecording ? 2.0f : 1.0f);
                }
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.InvalidateDraw(); }
                self.RebuildXamlStatesAndResourcesUi();
                self.RebuildBlendXamlInspector(self._xamlLastInspectedTag, self._xamlCtxSelectedId, self._xamlLastInspectedLine1);
                self.RefreshStatusBarForActiveContext();
            };
            recRow.AddChild(btnRec);

            string[] durChips = new string[3];
            durChips[0] = "0.15s"; durChips[1] = "0.25s"; durChips[2] = "0.40s";
            for (int di = 0; di < 3; di += 1) {
                string capD = durChips[di];
                bool dOn = (this._xamlVsmTransitionSec == capD);
                var db = this.MakeTinyButton(capD, "State Transition Duration " + capD, dOn ? "Theme.AccentSubtle" : "Theme.BgInput", dOn ? "Theme.AccentHover" : "Theme.TextMuted", "");
                db.Height = 20.0f;
                db.FontSize = 9.5f;
                this.MarkButtonLocalChrome(db);
                db.Click += (object s, RoutedEventArgs e) => {
                    self._xamlVsmTransitionSec = capD;
                    self.RebuildXamlStatesAndResourcesUi();
                };
                recRow.AddChild(db);
            }
            this._xamlStatesBody.AddChild(recRow);

            // + State Creator Strip
            var addStateRow = new Grid();
            addStateRow.SetColumnDefinitions("88,*,Auto");
            addStateRow.ColumnSpacing = 3.0f;
            var grpBox = this.MakeCompactXamlTextBox(this._xamlNewVsmGroupDraft, "Group", 9.8f);
            var stBox = this.MakeCompactXamlTextBox(this._xamlNewVsmStateDraft, "New State...", 9.8f);
            var btnAddSt = this.MakeTinyButton("+ State", "Add VisualState to VisualStateGroup", "Theme.AccentSubtle", "Theme.AccentHover", "");
            btnAddSt.Height = 22.0f;
            this.MarkButtonLocalChrome(btnAddSt);
            UIElement.SetGridColumn(grpBox, 0);
            UIElement.SetGridColumn(stBox, 1);
            UIElement.SetGridColumn(btnAddSt, 2);

            btnAddSt.Click += (object s, RoutedEventArgs e) => {
                string gName = (grpBox.Text == null || grpBox.Text.Trim().Length == 0) ? "CommonStates" : grpBox.Text.Trim();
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
                    string gName = (grpBox.Text == null || grpBox.Text.Trim().Length == 0) ? "CommonStates" : grpBox.Text.Trim();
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
            addStateRow.AddChild(grpBox);
            addStateRow.AddChild(stBox);
            addStateRow.AddChild(btnAddSt);
            this._xamlStatesBody.AddChild(addStateRow);

            string[] defaultStates = new string[5];
            defaultStates[0] = "Normal";
            defaultStates[1] = "MouseOver";
            defaultStates[2] = "Pressed";
            defaultStates[3] = "Disabled";
            defaultStates[4] = "CombatAlert";

            int count = this._xamlStateNames.Length > 0 ? this._xamlStateNames.Length : defaultStates.Length;
            for (int i = 0; i < count; i += 1) {
                string stName = this._xamlStateNames.Length > 0 ? this._xamlStateNames[i] : defaultStates[i];
                string grpName = this._xamlStateNames.Length > 0 ? this._xamlStateGroups[i] : (i < 4 ? "CommonStates" : "GameplayStates");
                string durLbl = (this._xamlStateDurations.Length > i && this._xamlStateDurations[i].Length > 0)
                    ? this._xamlStateDurations[i]
                    : this._xamlVsmTransitionSec;
                string capState = stName;
                string capGroup = grpName;
                bool active = (this._xamlActiveVsmState == stName && (this._xamlActiveVsmGroup == grpName || this._xamlActiveVsmGroup.Length == 0));

                var itemGrid = new Grid();
                itemGrid.SetColumnDefinitions("*,22");
                itemGrid.ColumnSpacing = 3.0f;

                var stBtn = new Button();
                string prefix = (active && this._xamlVsmRecording) ? "● " : (active ? "▸ " : "  ");
                stBtn.SetContent(prefix + grpName + " / " + stName + "   (" + durLbl + ")");
                stBtn.Height = 24.0f;
                stBtn.FontSize = 10.5f;
                stBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
                stBtn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
                stBtn.CornerRadius = new CornerRadius(4.0f);
                stBtn.BorderThickness = new Thickness(1.0f);
                this.BindThemeBorder(stBtn, (active && this._xamlVsmRecording) ? "Theme.Danger" : (active ? "Theme.BorderStrong" : "Theme.BorderSubtle"));
                this.BindThemeBackground(stBtn, active ? (this._xamlVsmRecording ? "Theme.Danger" : "Theme.BgSelected") : "Theme.BgSurface");
                this.BindThemeForeground(stBtn, active ? "Theme.TextOnAccent" : "Theme.TextPrimary");
                this.MarkButtonLocalChrome(stBtn);
                stBtn.Click += (object s, RoutedEventArgs e) => {
                    self._xamlActiveVsmGroup = capGroup;
                    self._xamlActiveVsmState = capState;
                    self._xamlNewVsmGroupDraft = capGroup;
                    self._xamlSbName = capState + "_Transition";
                    if (self._xamlSbTitleText != null) {
                        self._xamlSbTitleText.Text = self._xamlSbName;
                    }
                    string prevEnc = self.EncodePayloadPair("extra.groupName", capGroup) +
                                     self.EncodePayloadPair("textPayload", capState) +
                                     self.EncodePayloadPair("extra.recording", self._xamlVsmRecording ? "1" : "0");
                    self.DispatchCommand("xaml_vsm_preview_state", prevEnc);
                    self.RebuildXamlStatesAndResourcesUi();
                    self.RefreshStatusBarForActiveContext();
                };
                UIElement.SetGridColumn(stBtn, 0);

                var btnRemSt = this.MakeTinyButton("×", "Remove VisualState '" + stName + "'", "Theme.BgInput", "Theme.TextMuted", "");
                btnRemSt.Width = 20.0f;
                btnRemSt.Height = 24.0f;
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

        this.RebuildXamlTriggersUi();

        if (this._xamlResourcesBody != null) {
            this.ClearPanelChildrenSafely(this._xamlResourcesBody);
            if (this._xamlResKeys == null || this._xamlResKeys.Length == 0) {
                var emptyTb = new TextBlock("No <Resources>, App.xaml, or MergedDictionaries keys indexed yet.");
                emptyTb.FontSize = 10.5f;
                emptyTb.TextWrapping = TextWrapping.Wrap;
                this.BindThemeForeground(emptyTb, "Theme.TextMuted");
                this._xamlResourcesBody.AddChild(emptyTb);
            } else {
                for (int ri = 0; ri < this._xamlResKeys.Length; ri += 1) {
                    string rKey = this._xamlResKeys[ri];
                    string rKind = this._xamlResKinds[ri];
                    string rVal = this._xamlResValues[ri];
                    string rScope = (this._xamlResScopes != null && ri < this._xamlResScopes.Length) ? this._xamlResScopes[ri] : "Local";
                    string rFile = (this._xamlResFiles != null && ri < this._xamlResFiles.Length) ? this._xamlResFiles[ri] : "";
                    int rLine = (this._xamlResLines != null && ri < this._xamlResLines.Length) ? this._xamlResLines[ri] : 1;
                    string capKey = rKey;
                    string capFile = rFile;
                    int capLine = rLine;

                    var resRow = new Grid();
                    resRow.SetColumnDefinitions("16,Auto,*,Auto,Auto");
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
                        this.BindThemeBackground(swatch, "Theme.Accent");
                    }
                    swatch.VerticalAlignment = VerticalAlignment.Center;
                    UIElement.SetGridColumn(swatch, 0);

                    string scopeFg = "Theme.AccentHover";
                    if (rScope == "App") { scopeFg = "Theme.Purple"; }
                    else if (rScope == "Merged") { scopeFg = "Theme.Warning"; }
                    var scopeBadge = new TextBlock("[" + rScope + "]");
                    scopeBadge.FontSize = 9.0f;
                    scopeBadge.FontWeight = "Bold";
                    scopeBadge.VerticalAlignment = VerticalAlignment.Center;
                    this.BindThemeForeground(scopeBadge, scopeFg);
                    UIElement.SetGridColumn(scopeBadge, 1);

                    var lbl = new TextBlock(rKey + " · " + rKind);
                    lbl.FontSize = 10.0f;
                    lbl.VerticalAlignment = VerticalAlignment.Center;
                    lbl.SetToolTip(rKey + " (" + rKind + ") = " + rVal + (rFile.Length > 0 ? ("\n" + rFile + ":" + EditorMath.IntToStr(rLine)) : ""));
                    this.BindThemeForeground(lbl, "Theme.TextPrimary");
                    UIElement.SetGridColumn(lbl, 2);

                    var gotoBtn = this.MakeTinyButton("↗", "Jump to Resource Definition '" + rKey + "'", "Theme.BgInput", "Theme.AccentHover", "");
                    gotoBtn.Width = 20.0f;
                    gotoBtn.Height = 19.0f;
                    this.MarkButtonLocalChrome(gotoBtn);
                    gotoBtn.Click += (object s, RoutedEventArgs e) => {
                        string gEnc = self.EncodePayloadPair("textPayload", capKey) +
                                      self.EncodePayloadPair("assetPath", capFile) +
                                      self.EncodePayloadPair("codeLine", EditorMath.IntToStr(capLine));
                        self.DispatchCommand("xaml_goto_resource", gEnc);
                    };
                    UIElement.SetGridColumn(gotoBtn, 3);

                    string targetBrushProp = (this._xamlInspBrushTarget != null && this._xamlInspBrushTarget.Length > 0) ? this._xamlInspBrushTarget : "Background";
                    var applyBtn = this.MakeTinyButton("Apply", "Bind Selected Element " + targetBrushProp + " to {DynamicResource " + rKey + "}", "Theme.BgInput", "Theme.Success", "");
                    applyBtn.Height = 19.0f;
                    this.MarkButtonLocalChrome(applyBtn);
                    applyBtn.Click += (object s, RoutedEventArgs e) => {
                        string bProp = (self._xamlInspBrushTarget != null && self._xamlInspBrushTarget.Length > 0) ? self._xamlInspBrushTarget : "Background";
                        string expr = "{DynamicResource " + capKey + "}";
                        self.CommitXamlAttrEdit(self._xamlCtxSelectedId, bProp, expr);
                    };
                    UIElement.SetGridColumn(applyBtn, 4);

                    resRow.AddChild(swatch);
                    resRow.AddChild(scopeBadge);
                    resRow.AddChild(lbl);
                    resRow.AddChild(gotoBtn);
                    resRow.AddChild(applyBtn);
                    this._xamlResourcesBody.AddChild(resRow);
                }
            }
        }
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

        this._sbTrackTargets.Push("");
        this._sbTrackProps.Push("Opacity");
        this._sbTrackKinds.Push("Double");
        this._sbTrackKeysSpecs.Push("0.00:0.15,0.35:1.00");
        this._sbTrackSplineSpecs.Push("0.22,1.00,0.36,1.00");
        this._sbTrackStarts.Push(0.0f);
        this._sbTrackEnds.Push(0.35f);
        this._sbTrackFroms.Push(0.15f);
        this._sbTrackTos.Push(1.0f);

        this._sbTrackTargets.Push("");
        this._sbTrackProps.Push("ScaleX");
        this._sbTrackKinds.Push("Double");
        this._sbTrackKeysSpecs.Push("0.00:0.90,0.35:1.00");
        this._sbTrackSplineSpecs.Push("0.22,1.00,0.36,1.00");
        this._sbTrackStarts.Push(0.0f);
        this._sbTrackEnds.Push(0.35f);
        this._sbTrackFroms.Push(0.90f);
        this._sbTrackTos.Push(1.0f);

        this._sbSelectedTrackIdx = 0;
        this._sbSelectedKeyIdx = 1;
        this._sbSelectedKeyIsEnd = true;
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

    public void UpdateStoryboardTimeReadout() {
        if (this._xamlSbTimeReadout != null) {
            this._xamlSbTimeReadout.Text = this.FormatFixed2(this._xamlSbPlayheadSec) + "s / " + this.FormatFixed2(this._xamlSbDurationSec) + "s";
        }
    }

    public void SyncStoryboardKeyValueBox() {
        if (this._xamlSbKeyValBox == null || this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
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
        if (this._btnSbPlay != null) {
            this.BindThemeBackground(this._btnSbPlay, play ? "Theme.Success" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnSbPlay, play ? "pause" : "play", play ? "Theme.TextOnAccent" : "Theme.Success", 12.0f);
        }
        string enc = this.EncodePayloadPair("boolVal", play ? "true" : "false") +
                     this.EncodePayloadPair("extra.playing", play ? "1" : "0");
        this.DispatchCommand("xaml_storyboard_set_playing", enc);
    }

    public bool HostStepXamlStoryboard(float dtSeconds) {
        if (!this._xamlSbPlaying) { return false; }
        float dt = Math.Clampf(dtSeconds, 0.0f, 0.1f);
        float nextSec = this._xamlSbPlayheadSec + dt;
        if (nextSec >= this._xamlSbDurationSec) {
            if (this._xamlSbLooping) {
                nextSec = nextSec - this._xamlSbDurationSec;
            } else {
                this._xamlSbPlayheadSec = this._xamlSbDurationSec;
                this.UpdateStoryboardTimeReadout();
                this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
                this.SetXamlStoryboardPlayingState(false);
                if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
                if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
                return false;
            }
        }
        this._xamlSbPlayheadSec = nextSec;
        this.UpdateStoryboardTimeReadout();
        this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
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
        this._sbEaseDragHandle = 0;
        if (this._sbTrackTargets == null) {
            this.InitDefaultStoryboardTracks();
        }

        var host = new Grid();
        host.SetRowDefinitions("34,*");

        var bar = this.MakeStandardToolBar();
        UIElement.SetGridRow(bar, 0);

        this._xamlSbTitleText = new TextBlock(this._xamlSbName);
        this._xamlSbTitleText.FontSize = 11.0f;
        this._xamlSbTitleText.FontWeight = "Bold";
        this._xamlSbTitleText.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this._xamlSbTitleText.VerticalAlignment = VerticalAlignment.Center;
        this._xamlSbTitleText.Margin = new Thickness(4.0f, 0.0f, 6.0f, 0.0f);
        this.BindThemeForeground(this._xamlSbTitleText, "Theme.AccentHover");

        // Transport Controls: Rewind | Play/Pause | Stop | Loop
        var btnRewind = this.MakeCompactIconButton("prev_key", "Rewind Playhead to 0.00s", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(btnRewind);
        btnRewind.Click += (object s, RoutedEventArgs e) => {
            self._xamlSbPlayheadSec = 0.0f;
            self.UpdateStoryboardTimeReadout();
            self.ApplyXamlStoryboardPreviewAtTime(0.0f);
            if (self._xamlSbDopeCanvas != null) { self._xamlSbDopeCanvas.InvalidateDraw(); }
            if (self._xamlSbEasingCanvas != null) { self._xamlSbEasingCanvas.InvalidateDraw(); }
        };

        this._btnSbPlay = this.MakeCompactIconButton("play", "Play / Pause UI Storyboard Preview on Live Artboard", "Theme.BgInput", "Theme.Success", "");
        this.MarkButtonLocalChrome(this._btnSbPlay);
        this._btnSbPlay.Click += (object s, RoutedEventArgs e) => {
            if (!self._xamlSbPlaying && self._xamlSbPlayheadSec >= self._xamlSbDurationSec - 0.01f) {
                self._xamlSbPlayheadSec = 0.0f;
            }
            self.SetXamlStoryboardPlayingState(!self._xamlSbPlaying);
        };

        var btnStop = this.MakeCompactIconButton("stop", "Stop Storyboard & Restore Design-Time XAML Preview", "Theme.BgInput", "Theme.Danger", "");
        this.MarkButtonLocalChrome(btnStop);
        btnStop.Click += (object s, RoutedEventArgs e) => {
            self.SetXamlStoryboardPlayingState(false);
            self._xamlSbPlayheadSec = 0.0f;
            self.UpdateStoryboardTimeReadout();
            self._lastMountedPreviewXaml = "";
            self.MountLiveXamlPreviewTree(self.HostGetXamlBuffer());
            if (self._xamlSbDopeCanvas != null) { self._xamlSbDopeCanvas.InvalidateDraw(); }
            if (self._xamlSbEasingCanvas != null) { self._xamlSbEasingCanvas.InvalidateDraw(); }
        };

        this._btnSbLoop = this.MakeCompactIconButton("loop", "Toggle Loop Playback", "Theme.AccentSubtle", "Theme.AccentHover", "");
        this.MarkButtonLocalChrome(this._btnSbLoop);
        this._btnSbLoop.Click += (object s, RoutedEventArgs e) => {
            self._xamlSbLooping = !self._xamlSbLooping;
            self.BindThemeBackground(self._btnSbLoop, self._xamlSbLooping ? "Theme.AccentSubtle" : "Theme.BgInput");
            self.SetPureIconButtonContent(self._btnSbLoop, "loop", self._xamlSbLooping ? "Theme.AccentHover" : "Theme.TextMuted", 12.0f);
        };

        this._xamlSbTimeReadout = new TextBlock("0.25s / 1.00s");
        this._xamlSbTimeReadout.FontSize = 10.5f;
        this._xamlSbTimeReadout.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this._xamlSbTimeReadout.VerticalAlignment = VerticalAlignment.Center;
        this._xamlSbTimeReadout.Margin = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this.BindThemeForeground(this._xamlSbTimeReadout, "Theme.TextPrimary");

        // + Track Context Menu (Double + Color + Discrete)
        var btnAddTrack = this.MakeTinyButton("+ Track", "Add Double, Color, or Discrete Animation Track", "Theme.BgInput", "Theme.AccentHover", "");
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
            var mi = new MenuItem("Double · " + capP + " (" + this.FormatFixed2(capF) + " -> " + this.FormatFixed2(capT) + ")");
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
            var miCol = new MenuItem("Color · " + capCp);
            miCol.Click += (object s, RoutedEventArgs e) => {
                self.AddStoryboardTypedTrack(capCp, "Color", capCs);
            };
            addTrackMenu.AddItem(miCol);
        }

        addTrackMenu.AddItem(new Separator());
        var miDisc = new MenuItem("Discrete · Visibility (Visible -> Collapsed)");
        miDisc.Click += (object s, RoutedEventArgs e) => {
            self.AddStoryboardTypedTrack("Visibility", "Discrete", "0.00:Visible,0.50:Collapsed");
        };
        addTrackMenu.AddItem(miDisc);

        btnAddTrack.ContextMenu = addTrackMenu;
        btnAddTrack.Click += (object s, RoutedEventArgs e) => {
            addTrackMenu.PlacementTarget = btnAddTrack;
            addTrackMenu.IsOpen = true;
        };

        var btnRemTrack = this.MakeCompactIconButton("trash", "Remove Selected Track", "Theme.BgInput", "Theme.TextMuted", "");
        this.MarkButtonLocalChrome(btnRemTrack);
        btnRemTrack.Click += (object s, RoutedEventArgs e) => {
            if (self._sbTrackTargets == null || self._sbTrackTargets.Length <= 1) { return; }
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
            self._sbSelectedTrackIdx = EditorMath.Clampi(self._sbSelectedTrackIdx, 0, nT.Length - 1);
            self._sbSelectedKeyIdx = 0;
            self.LoadSplineFromTrack(self._sbSelectedTrackIdx);
            self.SyncStoryboardKeyValueBox();
            if (self._xamlSbDopeCanvas != null) { self._xamlSbDopeCanvas.InvalidateDraw(); }
        };

        // Multi-Keyframe Insert / Delete Buttons
        var btnAddKey = this.MakeTinyButton("+ Key", "Insert Keyframe at Current Playhead Time", "Theme.AccentSubtle", "Theme.AccentHover", "");
        this.MarkButtonLocalChrome(btnAddKey);
        btnAddKey.Click += (object s, RoutedEventArgs e) => {
            self.InsertStoryboardKeyAtPlayhead();
        };

        var btnDelKey = this.MakeTinyButton("Del Key", "Delete Selected Keyframe from Active Track", "Theme.BgInput", "Theme.Danger", "");
        this.MarkButtonLocalChrome(btnDelKey);
        btnDelKey.Click += (object s, RoutedEventArgs e) => {
            self.DeleteSelectedStoryboardKey();
        };

        // Selected Keyframe Value / #RRGGBB / Discrete Input
        var keyValLbl = new TextBlock("Val:");
        keyValLbl.FontSize = 10.0f;
        keyValLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(keyValLbl, "Theme.TextMuted");

        this._xamlSbKeyValBox = new TextBox();
        this._xamlSbKeyValBox.MinWidth = 0.0f;
        this._xamlSbKeyValBox.MinHeight = 0.0f;
        this._xamlSbKeyValBox.Width = 76.0f;
        this._xamlSbKeyValBox.Height = 21.0f;
        this._xamlSbKeyValBox.FontSize = 10.0f;
        this._xamlSbKeyValBox.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this._xamlSbKeyValBox.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
        this._xamlSbKeyValBox.SetToolTip("Selected Keyframe Value (Number, #AARRGGBB Color, or Discrete Enum)");
        this._xamlSbKeyValBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                self.CommitStoryboardKeyBoxEdit();
                ke.Handled = true;
            }
        };
        this._xamlSbKeyValBox.LostFocus += (object s, RoutedEventArgs re) => {
            self.CommitStoryboardKeyBoxEdit();
        };

        // Easing Curve Presets
        this._btnSbEaseLinear = this.MakeTinyButton("Linear", "Linear Easing (0.33, 0.33, 0.67, 0.67)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnSbEaseLinear);
        this._btnSbEaseLinear.Click += (object s, RoutedEventArgs e) => { self.SetXamlStoryboardEasing("Linear"); };

        this._btnSbEaseCubic = this.MakeTinyButton("CubicOut", "Cubic EaseOut (0.22, 1.0, 0.36, 1.0)", "Theme.Accent", "Theme.TextOnAccent", "");
        this.MarkButtonLocalChrome(this._btnSbEaseCubic);
        this._btnSbEaseCubic.Click += (object s, RoutedEventArgs e) => { self.SetXamlStoryboardEasing("CubicOut"); };

        this._btnSbEaseInOut = this.MakeTinyButton("InOut", "Smooth EaseInOut (0.42, 0.0, 0.58, 1.0)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnSbEaseInOut);
        this._btnSbEaseInOut.Click += (object s, RoutedEventArgs e) => { self.SetXamlStoryboardEasing("EaseInOut"); };

        this._btnSbEaseBack = this.MakeTinyButton("BackOut", "Overshoot BackOut (0.34, 1.32, 0.64, 1.0)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnSbEaseBack);
        this._btnSbEaseBack.Click += (object s, RoutedEventArgs e) => { self.SetXamlStoryboardEasing("BackOut"); };

        this._btnSbEaseSpring = this.MakeTinyButton("Spring", "Snappy UI Spring (0.18, 1.38, 0.32, 1.0)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnSbEaseSpring);
        this._btnSbEaseSpring.Click += (object s, RoutedEventArgs e) => { self.SetXamlStoryboardEasing("Spring"); };

        var btnWriteXaml = this.MakeTinyButton("Write XAML", "Serialize Multi-Keyframe Storyboard & KeySpline Curves into XAML DOM", "Theme.BgInput", "Theme.Success", "");
        this.SetDualIconButtonContent(btnWriteXaml, "save", "", "Write XAML", "Theme.Success", "Theme.TextSecondary", 11.0f);
        this.MarkButtonLocalChrome(btnWriteXaml);
        btnWriteXaml.Click += (object s, RoutedEventArgs e) => { self.CommitStoryboardToXamlDom(); };

        bar.AddItem(this._xamlSbTitleText);
        bar.AddItem(btnRewind);
        bar.AddItem(this._btnSbPlay);
        bar.AddItem(btnStop);
        bar.AddItem(this._btnSbLoop);
        bar.AddItem(this._xamlSbTimeReadout);
        bar.AddItem(this.MakeToolbarSeparator());
        bar.AddItem(btnAddTrack);
        bar.AddItem(btnRemTrack);
        bar.AddItem(btnAddKey);
        bar.AddItem(btnDelKey);
        bar.AddItem(keyValLbl);
        bar.AddItem(this._xamlSbKeyValBox);
        bar.AddItem(this.MakeToolbarSeparator());
        bar.AddItem(this._btnSbEaseLinear);
        bar.AddItem(this._btnSbEaseCubic);
        bar.AddItem(this._btnSbEaseInOut);
        bar.AddItem(this._btnSbEaseBack);
        bar.AddItem(this._btnSbEaseSpring);
        bar.AddItem(this.MakeToolbarSeparator());
        bar.AddItem(btnWriteXaml);

        var body = new Grid();
        body.SetColumnDefinitions("*,224");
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
        UIElement.SetGridColumn(this._xamlSbDopeCanvas, 0);

        var easeCard = new Border();
        this.BindThemeBackground(easeCard, "Theme.BgSurface");
        this.BindThemeBorder(easeCard, "Theme.Border");
        easeCard.BorderThickness = new Thickness(1.0f, 0.0f, 0.0f, 0.0f);
        easeCard.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridColumn(easeCard, 1);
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
        easeCard.Child = this._xamlSbEasingCanvas;

        body.AddChild(this._xamlSbDopeCanvas);
        body.AddChild(easeCard);
        host.AddChild(bar);
        host.AddChild(body);

        this.SetXamlStoryboardEasing("CubicOut");
        this.SyncStoryboardKeyValueBox();
        return host;
    }

    public void SyncEasingPresetButtons() {
        Button[] eBtns = new Button[5];
        eBtns[0] = this._btnSbEaseLinear;
        eBtns[1] = this._btnSbEaseCubic;
        eBtns[2] = this._btnSbEaseInOut;
        eBtns[3] = this._btnSbEaseBack;
        eBtns[4] = this._btnSbEaseSpring;
        string[] eNames = new string[5];
        eNames[0] = "Linear"; eNames[1] = "CubicOut"; eNames[2] = "EaseInOut"; eNames[3] = "BackOut"; eNames[4] = "Spring";
        for (int i = 0; i < 5; i += 1) {
            if (eBtns[i] != null) {
                bool on = (this._xamlSbEasingPreset == eNames[i]);
                this.BindThemeBackground(eBtns[i], on ? "Theme.Accent" : "Theme.BgInput");
                this.BindThemeForeground(eBtns[i], on ? "Theme.TextOnAccent" : "Theme.TextSecondary");
            }
        }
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
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
    }

    public float DopeXToSec(float px, float w) {
        float hdrW = 176.0f;
        float spanW = Math.Maxf(80.0f, w - hdrW - 24.0f);
        float norm = Math.Clampf((px - (hdrW + 12.0f)) / spanW, 0.0f, 1.0f);
        return norm * this._xamlSbDurationSec;
    }

    public float SecToDopeX(float sec, float w) {
        float hdrW = 176.0f;
        float spanW = Math.Maxf(80.0f, w - hdrW - 24.0f);
        float dur = Math.Maxf(0.1f, this._xamlSbDurationSec);
        return hdrW + 12.0f + spanW * Math.Clampf(sec / dur, 0.0f, 1.0f);
    }

    public void OnStoryboardDopeMouseDown(MouseButtonEventArgs e) {
        if (e == null || this._xamlSbDopeCanvas == null) { return; }
        Point pt = e.GetPosition(this._xamlSbDopeCanvas);
        float w = this._xamlSbDopeCanvas.ActualWidth > 40.0f ? this._xamlSbDopeCanvas.ActualWidth : 480.0f;
        float hdrW = 176.0f;
        float rulerH = 20.0f;
        float rowH = 26.0f;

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
            this._xamlSbPlayheadSec = this.DopeXToSec(pt.X, w);
            this.UpdateStoryboardTimeReadout();
            this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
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
                this.CommitTrackKeysAt(idx, kt, kv);
                this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
                this._xamlSbDopeCanvas.InvalidateDraw();
                if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
            }
            return;
        }

        if (this._sbScrubDragging) {
            this._xamlSbPlayheadSec = snappedSec;
            this.UpdateStoryboardTimeReadout();
            this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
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

        float hdrW = 176.0f;
        float rulerH = 20.0f;
        float rowH = 26.0f;

        dc.FillRect(0.0f, 0.0f, hdrW, h, this.ThemeRgba("Theme.BgPanel", 255u), -1);
        dc.FillRect(0.0f, 0.0f, w, rulerH, this.ThemeRgba("Theme.BgHeader", 255u), -1);
        dc.DrawLine(hdrW, 0.0f, hdrW, h, this.ThemeRgba("Theme.Border", 255u), 1.0f);
        dc.DrawLine(0.0f, rulerH, w, rulerH, this.ThemeRgba("Theme.Border", 255u), 1.0f);

        dc.DrawText("TARGET · PROPERTY", 8.0f, 2.0f, hdrW - 14.0f, 16.0f, "", 9.0f, this.ThemeRgba("Theme.TextMuted", 220u), HorizontalAlignment.Left, VerticalAlignment.Center);

        uint gridCol = this.ThemeRgba("Theme.BorderSubtle", 170u);
        uint tickCol = this.ThemeRgba("Theme.TextMuted", 210u);
        float dur = Math.Maxf(0.1f, this._xamlSbDurationSec);

        for (int t = 0; t <= 8; t += 1) {
            float sec = dur * ((float)t / 8.0f);
            float tx = this.SecToDopeX(sec, w);
            bool isMaj = (t % 2 == 0);
            if (isMaj) {
                dc.DrawLine(tx, rulerH - 5.0f, tx, h, gridCol, 1.0f);
                string lbl = this.FormatFixed2(sec) + "s";
                dc.DrawText(lbl, tx - 18.0f, 1.0f, 36.0f, 14.0f, "", 9.0f, tickCol, HorizontalAlignment.Center, VerticalAlignment.Center);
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
            dc.DrawText(rowTitle, 8.0f, ry + 1.0f, hdrW - 12.0f, 14.0f, "", 10.0f,
                isSelRow ? whiteRgba : this.ThemeRgba("Theme.TextPrimary", 245u),
                HorizontalAlignment.Left, VerticalAlignment.Center);

            string subTxt = EditorMath.IntToStr(kt.Length) + " keys";
            if (kt.Length >= 2) {
                subTxt = kv[0] + " -> " + kv[kv.Length - 1] + (kt.Length > 2 ? (" (" + EditorMath.IntToStr(kt.Length) + "k)") : "");
            }
            dc.DrawText(subTxt, 8.0f, ry + 13.0f, hdrW - 12.0f, 11.0f, "", 8.5f,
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
        float padT = 28.0f;
        float padB = 22.0f;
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
        float padT = 28.0f;
        float padB = 22.0f;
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
        dc.FillRoundedRect(0.0f, 0.0f, w, h, 4.0f, 4.0f, this.ThemeRgba("Theme.BgCanvas", 255u), -1);

        dc.DrawText("KeySpline · " + this._xamlSbEasingPreset, 6.0f, 2.0f, w - 12.0f, 13.0f, "", 9.5f,
            this.ThemeRgba("Theme.AccentHover", 240u), HorizontalAlignment.Left, VerticalAlignment.Center);

        float padL = 16.0f;
        float padT = 28.0f;
        float padB = 22.0f;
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
        dc.DrawText(bezTxt, 4.0f, h - 14.0f, w - 8.0f, 12.0f, "", 8.5f,
            this.ThemeRgba("Theme.TextMuted", 215u), HorizontalAlignment.Center, VerticalAlignment.Center);
    }
}
