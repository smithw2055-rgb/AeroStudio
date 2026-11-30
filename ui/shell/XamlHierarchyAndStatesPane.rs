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
    public string _xamlActiveVsmState = "Normal";
    public string _xamlVsmTransitionSec = "0.25s";
    public string[] _xamlStateGroups;
    public string[] _xamlStateNames;
    public string[] _xamlStateDurations;
    public string[] _xamlResKeys;
    public string[] _xamlResKinds;
    public string[] _xamlResValues;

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

    // Interactive Storyboard Track Model
    public string[] _sbTrackTargets;
    public string[] _sbTrackProps;
    public float[] _sbTrackStarts;
    public float[] _sbTrackEnds;
    public float[] _sbTrackFroms;
    public float[] _sbTrackTos;
    public bool _sbHasDomTracks = false;
    public int _sbSelectedTrackIdx = 0;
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
        this._xamlTemplateContractList.Spacing = 2.0f;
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
            if (ke.Key == KeyCode.Delete) {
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

    public Grid BuildXamlStatesPane() {
        var self = this;
        this._xamlLeftSubTab = "States";
        this._xamlVsmRecording = false;
        this._xamlActiveVsmState = "Normal";
        this._xamlVsmTransitionSec = "0.25s";
        this._xamlStateGroups = new string[0];
        this._xamlStateNames = new string[0];
        this._xamlStateDurations = new string[0];
        this._xamlResKeys = new string[0];
        this._xamlResKinds = new string[0];
        this._xamlResValues = new string[0];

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

        this._btnXamlTabResources = this.MakeTinyButton("Resources", "Document & App.xaml ResourceDictionary", "Theme.BgInput", "Theme.TextSecondary", "");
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
    }

    public void HostAddXamlResourceItem(string resKey, string resKind, string previewVal) {
        this._xamlResKeys.Push(resKey == null ? "" : resKey);
        this._xamlResKinds.Push(resKind == null ? "Resource" : resKind);
        this._xamlResValues.Push(previewVal == null ? "" : previewVal);
    }

    public void HostClearXamlStates() {
        this._xamlStateGroups = new string[0];
        this._xamlStateNames = new string[0];
        this._xamlStateDurations = new string[0];
    }

    public void HostAddXamlStateItem(string groupName, string stateName, string durationStr) {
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
        return Math.Clampf(ParseUtil.ParseFloat(s, fallbackSec), 0.05f, 10.0f);
    }

    public void HostAddXamlStoryboardDomTrack(
        string sbName, string targetName, string targetProp, string fromStr, string toStr, string durStr) {
        if (!this._sbHasDomTracks) {
            this._sbTrackTargets = new string[0];
            this._sbTrackProps = new string[0];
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
        float endSec = this.ParseXamlDurationSeconds(durStr, 0.35f);
        this._sbTrackTargets.Push(targetName == null ? "" : targetName);
        this._sbTrackProps.Push(targetProp == null ? "Opacity" : targetProp);
        this._sbTrackStarts.Push(0.0f);
        this._sbTrackEnds.Push(endSec);
        this._sbTrackFroms.Push(ParseUtil.ParseFloat(fromStr, 0.0f));
        this._sbTrackTos.Push(ParseUtil.ParseFloat(toStr, 1.0f));
        if (endSec > this._xamlSbDurationSec) {
            this._xamlSbDurationSec = endSec;
        }
    }

    public void HostCommitXamlStatesAndResources() {
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) {
            this.InitDefaultStoryboardTracks();
        }
        this.SyncStoryboardKeyValueBox();
        this.RebuildXamlStatesAndResourcesUi();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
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
                "Toggle Blend Red-Frame VisualState Delta Recording",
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
                string capState = stName;
                bool active = (this._xamlActiveVsmState == stName);

                var stBtn = new Button();
                string prefix = (active && this._xamlVsmRecording) ? "● " : (active ? "▸ " : "  ");
                stBtn.SetContent(prefix + grpName + " / " + stName + "   (" + this._xamlVsmTransitionSec + ")");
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
                    self._xamlActiveVsmState = capState;
                    self._xamlSbName = capState + "_Transition";
                    if (self._xamlSbTitleText != null) {
                        self._xamlSbTitleText.Text = self._xamlSbName;
                    }
                    self.RebuildXamlStatesAndResourcesUi();
                };
                this._xamlStatesBody.AddChild(stBtn);
            }
        }

        if (this._xamlTriggersBody != null) {
            this.ClearPanelChildrenSafely(this._xamlTriggersBody);
            var tip = new TextBlock("WPF Triggers (<Style.Triggers> / <ControlTemplate.Triggers>)");
            tip.FontSize = 10.5f;
            this.BindThemeForeground(tip, "Theme.TextMuted");
            this._xamlTriggersBody.AddChild(tip);

            string[] trigPresets = new string[3];
            trigPresets[0] = "IsMouseOver == True  ->  Opacity = 0.92";
            trigPresets[1] = "IsPressed == True  ->  BorderBrush = #60A5FA";
            trigPresets[2] = "DataTrigger: LowHealth == True  ->  BorderBrush = #EF4444";
            for (int ti = 0; ti < trigPresets.Length; ti += 1) {
                var card = new Border();
                card.CornerRadius = new CornerRadius(4.0f);
                card.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
                card.BorderThickness = new Thickness(1.0f);
                this.BindThemeBackground(card, "Theme.BgSurface");
                this.BindThemeBorder(card, "Theme.BorderSubtle");
                var tb = new TextBlock(trigPresets[ti]);
                tb.FontSize = 10.0f;
                tb.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
                this.BindThemeForeground(tb, "Theme.TextSecondary");
                card.Child = tb;
                this._xamlTriggersBody.AddChild(card);
            }
        }

        if (this._xamlResourcesBody != null) {
            this.ClearPanelChildrenSafely(this._xamlResourcesBody);
            if (this._xamlResKeys.Length == 0) {
                var emptyTb = new TextBlock("No local <Resources> keys in active XAML.");
                emptyTb.FontSize = 10.5f;
                this.BindThemeForeground(emptyTb, "Theme.TextMuted");
                this._xamlResourcesBody.AddChild(emptyTb);
            } else {
                for (int ri = 0; ri < this._xamlResKeys.Length; ri += 1) {
                    string rKey = this._xamlResKeys[ri];
                    string rKind = this._xamlResKinds[ri];
                    string rVal = this._xamlResValues[ri];
                    string capKey = rKey;

                    var resRow = new Grid();
                    resRow.SetColumnDefinitions("16,*,Auto");
                    resRow.ColumnSpacing = 6.0f;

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
                    UIElement.SetGridColumn(swatch, 0);

                    var lbl = new TextBlock(rKey + "  [" + rKind + "]");
                    lbl.FontSize = 10.5f;
                    lbl.VerticalAlignment = VerticalAlignment.Center;
                    this.BindThemeForeground(lbl, "Theme.TextPrimary");
                    UIElement.SetGridColumn(lbl, 1);

                    string targetBrushProp = (this._xamlInspBrushTarget != null && this._xamlInspBrushTarget.Length > 0) ? this._xamlInspBrushTarget : "Background";
                    var applyBtn = this.MakeTinyButton("Apply", "Bind Selected Element " + targetBrushProp + " to {DynamicResource " + rKey + "}", "Theme.BgInput", "Theme.Success", "");
                    this.MarkButtonLocalChrome(applyBtn);
                    applyBtn.Click += (object s, RoutedEventArgs e) => {
                        string bProp = (self._xamlInspBrushTarget != null && self._xamlInspBrushTarget.Length > 0) ? self._xamlInspBrushTarget : "Background";
                        string expr = "{DynamicResource " + capKey + "}";
                        string enc = self.EncodePayloadPair("propPath", bProp) +
                                     self.EncodePayloadPair("textPayload", expr);
                        self.DispatchCommand("xaml_set_attr", enc);
                    };
                    UIElement.SetGridColumn(applyBtn, 2);

                    resRow.AddChild(swatch);
                    resRow.AddChild(lbl);
                    resRow.AddChild(applyBtn);
                    this._xamlResourcesBody.AddChild(resRow);
                }
            }
        }
    }

    // ========================================================================
    // Interactive UI Storyboard & Cubic-Bezier Easing Editor
    // ========================================================================
    public void InitDefaultStoryboardTracks() {
        this._sbTrackTargets = new string[0];
        this._sbTrackProps = new string[0];
        this._sbTrackStarts = new float[0];
        this._sbTrackEnds = new float[0];
        this._sbTrackFroms = new float[0];
        this._sbTrackTos = new float[0];

        this._sbTrackTargets.Push("");
        this._sbTrackProps.Push("Opacity");
        this._sbTrackStarts.Push(0.0f);
        this._sbTrackEnds.Push(0.35f);
        this._sbTrackFroms.Push(0.15f);
        this._sbTrackTos.Push(1.0f);

        this._sbTrackTargets.Push("");
        this._sbTrackProps.Push("ScaleX");
        this._sbTrackStarts.Push(0.0f);
        this._sbTrackEnds.Push(0.35f);
        this._sbTrackFroms.Push(0.90f);
        this._sbTrackTos.Push(1.0f);

        this._sbSelectedTrackIdx = 0;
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

    public float EvaluateStoryboardBezier(float t) {
        float u = Math.Clampf(t, 0.0f, 1.0f);
        // Solve x(s) = u via 6 Newton/bisection steps, then evaluate y(s)
        float lo = 0.0f;
        float hi = 1.0f;
        float s = u;
        for (int it = 0; it < 8; it += 1) {
            float inv = 1.0f - s;
            float bx = 3.0f * inv * inv * s * this._sbBezX1 +
                       3.0f * inv * s * s * this._sbBezX2 +
                       s * s * s;
            if (bx < u) { lo = s; } else { hi = s; }
            s = (lo + hi) * 0.5f;
        }
        float invS = 1.0f - s;
        return 3.0f * invS * invS * s * this._sbBezY1 +
               3.0f * invS * s * s * this._sbBezY2 +
               s * s * s;
    }

    public void UpdateStoryboardTimeReadout() {
        if (this._xamlSbTimeReadout != null) {
            this._xamlSbTimeReadout.Text = this.FormatFixed2(this._xamlSbPlayheadSec) + "s / " + this.FormatFixed2(this._xamlSbDurationSec) + "s";
        }
    }

    public void SyncStoryboardKeyValueBox() {
        if (this._xamlSbKeyValBox == null || this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
        int idx = EditorMath.Clampi(this._sbSelectedTrackIdx, 0, this._sbTrackTargets.Length - 1);
        float v = this._sbSelectedKeyIsEnd ? this._sbTrackTos[idx] : this._sbTrackFroms[idx];
        this._suppressSbKeyValBox = true;
        this._xamlSbKeyValBox.Text = this.FormatFixed2(v);
        this._suppressSbKeyValBox = false;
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

            float t0 = this._sbTrackStarts[i];
            float t1 = Math.Maxf(t0 + 0.02f, this._sbTrackEnds[i]);
            float rawNorm = Math.Clampf((sec - t0) / (t1 - t0), 0.0f, 1.0f);
            float eased = this.EvaluateStoryboardBezier(rawNorm);
            float val = this._sbTrackFroms[i] + (this._sbTrackTos[i] - this._sbTrackFroms[i]) * eased;

            string prop = this._sbTrackProps[i];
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
        if (this._sbTrackTargets == null) { this.InitDefaultStoryboardTracks(); }
        string tgt = this.GetSelectedXamlElementName();
        this._sbTrackTargets.Push(tgt);
        this._sbTrackProps.Push(propName);
        this._sbTrackStarts.Push(0.0f);
        this._sbTrackEnds.Push(Math.Minf(this._xamlSbDurationSec, 0.45f));
        this._sbTrackFroms.Push(fromVal);
        this._sbTrackTos.Push(toVal);
        this._sbSelectedTrackIdx = this._sbTrackTargets.Length - 1;
        this._sbSelectedKeyIsEnd = true;
        this.SyncStoryboardKeyValueBox();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
    }

    public void CommitStoryboardToXamlDom() {
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
        string spec = "";
        string fallbackTarget = this.GetSelectedXamlElementName();
        for (int i = 0; i < this._sbTrackTargets.Length; i += 1) {
            if (i > 0) { spec = spec + ";"; }
            string tgt = (this._sbTrackTargets[i] != null && this._sbTrackTargets[i].Length > 0) ? this._sbTrackTargets[i] : fallbackTarget;
            string dur = this.FormatFixed2(Math.Maxf(0.05f, this._sbTrackEnds[i]));
            spec = spec + tgt + "|" + this._sbTrackProps[i] + "|" +
                   this.FormatFixed2(this._sbTrackFroms[i]) + "|" +
                   this.FormatFixed2(this._sbTrackTos[i]) + "|" + dur;
        }
        string enc = this.EncodePayloadPair("textPayload", this._xamlSbName) +
                     this.EncodePayloadPair("extra.tracksSpec", spec);
        this.DispatchCommand("xaml_commit_storyboard", enc);
    }

    public Grid BuildXamlStoryboardPane() {
        var self = this;
        this._xamlSbEasingPreset = "CubicOut";
        this._xamlSbPlayheadSec = 0.25f;
        this._xamlSbDurationSec = 1.0f;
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

        // + Track Context Menu
        var btnAddTrack = this.MakeTinyButton("+ Track", "Add Animated Property Track for Selected Element", "Theme.BgInput", "Theme.AccentHover", "");
        this.MarkButtonLocalChrome(btnAddTrack);
        var addTrackMenu = new ContextMenu();
        this.PrepareCleanContextMenu(addTrackMenu);
        string[] trProps = new string[6];
        trProps[0] = "Opacity"; trProps[1] = "ScaleX"; trProps[2] = "ScaleY";
        trProps[3] = "TranslateX"; trProps[4] = "TranslateY"; trProps[5] = "Width";
        float[] trFroms = new float[0];
        trFroms.Push(0.0f); trFroms.Push(0.88f); trFroms.Push(0.88f); trFroms.Push(-24.0f); trFroms.Push(16.0f); trFroms.Push(80.0f);
        float[] trTos = new float[0];
        trTos.Push(1.0f); trTos.Push(1.0f); trTos.Push(1.0f); trTos.Push(0.0f); trTos.Push(0.0f); trTos.Push(180.0f);
        for (int ti = 0; ti < 6; ti += 1) {
            string capP = trProps[ti];
            float capF = trFroms[ti];
            float capT = trTos[ti];
            var mi = new MenuItem("Animate " + capP + " (" + this.FormatFixed2(capF) + " -> " + this.FormatFixed2(capT) + ")");
            mi.Click += (object s, RoutedEventArgs e) => { self.AddStoryboardTrack(capP, capF, capT); };
            addTrackMenu.AddItem(mi);
        }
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
            var nS = new float[0]; var nE = new float[0];
            var nF = new float[0]; var nTo = new float[0];
            for (int i = 0; i < self._sbTrackTargets.Length; i += 1) {
                if (i == rem) { continue; }
                nT.Push(self._sbTrackTargets[i]); nP.Push(self._sbTrackProps[i]);
                nS.Push(self._sbTrackStarts[i]); nE.Push(self._sbTrackEnds[i]);
                nF.Push(self._sbTrackFroms[i]); nTo.Push(self._sbTrackTos[i]);
            }
            self._sbTrackTargets = nT; self._sbTrackProps = nP;
            self._sbTrackStarts = nS; self._sbTrackEnds = nE;
            self._sbTrackFroms = nF; self._sbTrackTos = nTo;
            self._sbSelectedTrackIdx = EditorMath.Clampi(self._sbSelectedTrackIdx, 0, nT.Length - 1);
            self.SyncStoryboardKeyValueBox();
            if (self._xamlSbDopeCanvas != null) { self._xamlSbDopeCanvas.InvalidateDraw(); }
        };

        // Selected Keyframe Value Input
        var keyValLbl = new TextBlock("Key:");
        keyValLbl.FontSize = 10.0f;
        keyValLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(keyValLbl, "Theme.TextMuted");

        this._xamlSbKeyValBox = new TextBox();
        this._xamlSbKeyValBox.MinWidth = 0.0f;
        this._xamlSbKeyValBox.MinHeight = 0.0f;
        this._xamlSbKeyValBox.Width = 50.0f;
        this._xamlSbKeyValBox.Height = 21.0f;
        this._xamlSbKeyValBox.FontSize = 10.0f;
        this._xamlSbKeyValBox.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this._xamlSbKeyValBox.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
        this._xamlSbKeyValBox.SetToolTip("Selected Keyframe Value (Click Start/End Diamond on Dope Sheet)");
        this._xamlSbKeyValBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter && !self._suppressSbKeyValBox && self._sbTrackTargets != null && self._sbTrackTargets.Length > 0) {
                int idx = EditorMath.Clampi(self._sbSelectedTrackIdx, 0, self._sbTrackTargets.Length - 1);
                float nv = ParseUtil.ParseFloat(self._xamlSbKeyValBox.Text, 1.0f);
                if (self._sbSelectedKeyIsEnd) { self._sbTrackTos[idx] = nv; }
                else { self._sbTrackFroms[idx] = nv; }
                self.ApplyXamlStoryboardPreviewAtTime(self._xamlSbPlayheadSec);
                if (self._xamlSbDopeCanvas != null) { self._xamlSbDopeCanvas.InvalidateDraw(); }
                ke.Handled = true;
            }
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

        var btnWriteXaml = this.MakeTinyButton("Write XAML", "Serialize Storyboard & DoubleAnimation Tracks into <Root.Resources>", "Theme.BgInput", "Theme.Success", "");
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
        this.SyncStoryboardKeyValueBox();
        return host;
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
        this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
        if (this._xamlSbEasingCanvas != null) { this._xamlSbEasingCanvas.InvalidateDraw(); }
    }

    public float DopeXToSec(float px, float w) {
        float hdrW = 168.0f;
        float spanW = Math.Maxf(80.0f, w - hdrW - 24.0f);
        float norm = Math.Clampf((px - (hdrW + 12.0f)) / spanW, 0.0f, 1.0f);
        return norm * this._xamlSbDurationSec;
    }

    public float SecToDopeX(float sec, float w) {
        float hdrW = 168.0f;
        float spanW = Math.Maxf(80.0f, w - hdrW - 24.0f);
        float dur = Math.Maxf(0.1f, this._xamlSbDurationSec);
        return hdrW + 12.0f + spanW * Math.Clampf(sec / dur, 0.0f, 1.0f);
    }

    public void OnStoryboardDopeMouseDown(MouseButtonEventArgs e) {
        if (e == null || this._xamlSbDopeCanvas == null) { return; }
        Point pt = e.GetPosition(this._xamlSbDopeCanvas);
        float w = this._xamlSbDopeCanvas.ActualWidth > 40.0f ? this._xamlSbDopeCanvas.ActualWidth : 480.0f;
        float hdrW = 168.0f;
        float rulerH = 20.0f;
        float rowH = 26.0f;

        if (this._sbTrackTargets != null && this._sbTrackTargets.Length > 0 && pt.Y > rulerH) {
            int rowIdx = (int)EditorMath.Floorf((pt.Y - rulerH) / rowH);
            if (rowIdx >= 0 && rowIdx < this._sbTrackTargets.Length) {
                this._sbSelectedTrackIdx = rowIdx;
                if (pt.X > hdrW) {
                    float kx0 = this.SecToDopeX(this._sbTrackStarts[rowIdx], w);
                    float kx1 = this.SecToDopeX(this._sbTrackEnds[rowIdx], w);
                    if (Math.Absf(pt.X - kx1) <= 8.0f) {
                        this._sbSelectedKeyIsEnd = true;
                        this._sbKeyDragging = true;
                        this.SyncStoryboardKeyValueBox();
                        this._xamlSbDopeCanvas.CaptureMouse();
                        this._xamlSbDopeCanvas.InvalidateDraw();
                        e.Handled = true;
                        return;
                    }
                    if (Math.Absf(pt.X - kx0) <= 8.0f) {
                        this._sbSelectedKeyIsEnd = false;
                        this._sbKeyDragging = true;
                        this.SyncStoryboardKeyValueBox();
                        this._xamlSbDopeCanvas.CaptureMouse();
                        this._xamlSbDopeCanvas.InvalidateDraw();
                        e.Handled = true;
                        return;
                    }
                } else {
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
            if (this._sbSelectedKeyIsEnd) {
                this._sbTrackEnds[idx] = Math.Clampf(snappedSec, this._sbTrackStarts[idx] + 0.05f, this._xamlSbDurationSec);
            } else {
                this._sbTrackStarts[idx] = Math.Clampf(snappedSec, 0.0f, this._sbTrackEnds[idx] - 0.05f);
            }
            this.ApplyXamlStoryboardPreviewAtTime(this._xamlSbPlayheadSec);
            this._xamlSbDopeCanvas.InvalidateDraw();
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

        float hdrW = 168.0f;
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

        // Time Ruler Major & Minor Ticks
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
        uint keyEndCol = ParseUtil.PackArgb(255u, 245u, 158u, 11u);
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

            string tLbl = (this._sbTrackTargets[r] != null && this._sbTrackTargets[r].Length > 0)
                ? ("#" + this._sbTrackTargets[r])
                : defaultLabelTarget;
            string rowTitle = tLbl + "." + this._sbTrackProps[r];
            dc.DrawText(rowTitle, 8.0f, ry + 1.0f, hdrW - 12.0f, 14.0f, "", 10.0f,
                isSelRow ? whiteRgba : this.ThemeRgba("Theme.TextPrimary", 245u),
                HorizontalAlignment.Left, VerticalAlignment.Center);

            string rangeSub = this.FormatFixed2(this._sbTrackFroms[r]) + " -> " + this.FormatFixed2(this._sbTrackTos[r]);
            dc.DrawText(rangeSub, 8.0f, ry + 13.0f, hdrW - 12.0f, 11.0f, "", 8.5f,
                this.ThemeRgba("Theme.TextMuted", 215u), HorizontalAlignment.Left, VerticalAlignment.Center);

            float kx0 = this.SecToDopeX(this._sbTrackStarts[r], w);
            float kx1 = this.SecToDopeX(this._sbTrackEnds[r], w);
            float midY = ry + rowH * 0.5f;

            // Tween Span Bar
            if (kx1 > kx0 + 2.0f) {
                dc.FillRoundedRect(kx0, midY - 4.0f, kx1 - kx0, 8.0f, 3.0f, 3.0f, barFill, -1);
                dc.StrokeRoundedRect(kx0, midY - 4.0f, kx1 - kx0, 8.0f, 3.0f, 3.0f, barStroke, 1.0f);
            }

            // Crisp Vector Diamond Keyframes (◆)
            bool selStart = (isSelRow && !this._sbSelectedKeyIsEnd);
            bool selEnd = (isSelRow && this._sbSelectedKeyIsEnd);
            dc.DrawPath("M 5 0 L 10 5 L 5 10 L 0 5 Z", kx0 - 5.0f, midY - 5.0f, 10.0f, 10.0f,
                keyStartCol, selStart ? whiteRgba : keyStartCol, selStart ? 1.6f : 1.0f);
            dc.DrawPath("M 5 0 L 10 5 L 5 10 L 0 5 Z", kx1 - 5.0f, midY - 5.0f, 10.0f, 10.0f,
                keyEndCol, selEnd ? whiteRgba : keyEndCol, selEnd ? 1.6f : 1.0f);
        }

        // Crisp Red Playhead Cap + Vertical Line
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

        dc.DrawText("Easing · " + this._xamlSbEasingPreset, 6.0f, 2.0f, w - 12.0f, 13.0f, "", 9.5f,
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

        // Subtle 4x4 Unit Box Grid + Diagonal Linear Reference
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

        // Control Point Tangent Arms
        uint armCol = ParseUtil.PackArgb(165u, 245u, 158u, 11u);
        dc.DrawLine(x0, y0, c1x, c1y, armCol, 1.1f);
        dc.DrawLine(x3, y3, c2x, c2y, armCol, 1.1f);

        // Smooth 28-Segment Cubic Bezier Curve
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

        // Live Playhead Progress Dot Along Curve
        float normTime = Math.Clampf(this._xamlSbPlayheadSec / Math.Maxf(0.1f, this._xamlSbDurationSec), 0.0f, 1.0f);
        if (this._sbTrackTargets != null && this._sbSelectedTrackIdx >= 0 && this._sbSelectedTrackIdx < this._sbTrackTargets.Length) {
            float st0 = this._sbTrackStarts[this._sbSelectedTrackIdx];
            float st1 = Math.Maxf(st0 + 0.02f, this._sbTrackEnds[this._sbSelectedTrackIdx]);
            normTime = Math.Clampf((this._xamlSbPlayheadSec - st0) / (st1 - st0), 0.0f, 1.0f);
        }
        float evalY = this.EvaluateStoryboardBezier(normTime);
        dc.FillEllipse(x0 + gw * normTime, y0 - gh * evalY, 3.5f, 3.5f, this.ThemeRgba("Theme.Danger", 255u));

        // Draggable P1 / P2 Bezier Handles
        uint whiteRgba = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
        uint p1Col = ParseUtil.PackArgb(255u, 245u, 158u, 11u);
        uint p2Col = ParseUtil.PackArgb(255u, 34u, 211u, 238u);
        dc.FillEllipse(c1x, c1y, 4.0f, 4.0f, p1Col);
        dc.StrokeEllipse(c1x, c1y, 4.0f, 4.0f, whiteRgba, 1.1f);
        dc.FillEllipse(c2x, c2y, 4.0f, 4.0f, p2Col);
        dc.StrokeEllipse(c2x, c2y, 4.0f, 4.0f, whiteRgba, 1.1f);

        // Footer Bezier Readout
        string bezTxt = "(" + this.FormatFixed2(this._sbBezX1) + ", " + this.FormatFixed2(this._sbBezY1) + ", " +
                        this.FormatFixed2(this._sbBezX2) + ", " + this.FormatFixed2(this._sbBezY2) + ")";
        dc.DrawText(bezTxt, 4.0f, h - 14.0f, w - 8.0f, 12.0f, "", 8.5f,
            this.ThemeRgba("Theme.TextMuted", 215u), HorizontalAlignment.Center, VerticalAlignment.Center);
    }
}
