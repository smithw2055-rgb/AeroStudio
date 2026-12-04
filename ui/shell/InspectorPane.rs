module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    private Button _btnLockInspector;
    private TextBlock _lblInspectorSelectionInfo;
    private bool _inspectorLockedUi = false;
    public string _pendingAssetPickPropPath = "";
    private string[] _inspPathCache;
    private string[] _inspKindCache;
    private string[] _stagingSignalFulls;
    private string[] _stagingSignalLabels;
    private string _lastSignalsSignature = "";
    private string[] _cachedCustomHostIds;
    private string[] _cachedCustomHostSigs;
    internal string _lastCommittedInspectorThemeId = "";
    private string _lastBuiltInCompSig = "";
    private string _lastAvailScriptsSig = "";
    private bool _lastLockStateInit = false;
    private bool _lastLockStateBool = false;
    private string _lastLockStateSummary = "";
    public ContextMenu _activeEntityEnumMenu;

    // Unified Object Identity Header & Searchable Add Component Drawer
    internal Border _inspectorIdentityHeader;
    internal CheckBox _chkInspActive;
    internal Border _inspKindBadgeBorder;
    internal TextBlock _inspKindBadgeText;
    internal TextBox _txtInspObjectName;
    internal Button _btnInspDrillDown;
    internal Border _addComponentFooterBar;
    internal TextBox _addComponentSearchBox;
    internal string _addComponentSearchQuery = "";
    internal bool _suppressInspHeaderEvents = false;
    internal string _inspOriginalObjectName = "";
    internal string _inspDrillDownKind = "";
    internal string _inspDrillDownPath = "";

    internal string BadgeTokenForInspectorKind(string kindBadge) {
        if (kindBadge == null || kindBadge.Length == 0) { return "Theme.BadgeScene"; }
        string low = kindBadge.ToLower();
        if (low.Contains("xaml") || low.Contains("worldui") || low.Contains("ui")) { return "Theme.BadgeXaml"; }
        if (low.Contains("motion") || low.Contains("amob") || low.Contains("bone") || low.Contains("vector") || low.Contains("hitbox") || low.Contains("ik")) { return "Theme.BadgeMotion"; }
        if (low.Contains("script") || low.Contains("graph") || low.Contains("rs")) { return "Theme.BadgeScript"; }
        return "Theme.BadgeScene";
    }

    internal void CommitInspectorIdentityRename() {
        if (this._suppressInspHeaderEvents || this._txtInspObjectName == null) { return; }
        string orig = this._inspOriginalObjectName == null ? "" : this._inspOriginalObjectName;
        string raw = this._txtInspObjectName.Text == null ? "" : this._txtInspObjectName.Text.Trim();
        if (raw.Length == 0 || raw == orig) {
            this._suppressInspHeaderEvents = true;
            this._txtInspObjectName.Text = orig;
            this._suppressInspHeaderEvents = false;
            return;
        }
        this._inspOriginalObjectName = raw;
        this.DispatchCommand("rename_entity", this.EncodePayloadPair("textPayload", raw));
    }

    public void HostSetInspectorIdentityHeader(
        string kindBadge,
        string objectName,
        bool showActiveToggle,
        bool isActive,
        string drillDownKind,
        string drillDownPath) {
        this._suppressInspHeaderEvents = true;
        string cleanKind = (kindBadge != null && kindBadge.Length > 0) ? kindBadge : "Entity";
        string formattedBadge = (cleanKind.StartsWith("<") || cleanKind.StartsWith("[")) ? cleanKind : ("<" + cleanKind + ">");
        string badgeTok = this.BadgeTokenForInspectorKind(cleanKind);

        if (this._inspKindBadgeText != null) {
            this._inspKindBadgeText.Text = formattedBadge;
            this.BindThemeForeground(this._inspKindBadgeText, badgeTok);
        }
        if (this._inspKindBadgeBorder != null) {
            this.BindThemeBorder(this._inspKindBadgeBorder, badgeTok);
            this.BindThemeBackground(this._inspKindBadgeBorder, "Theme.BgSurface");
        }

        if (this._chkInspActive != null) {
            this._chkInspActive.Visibility = showActiveToggle ? Visibility.Visible : Visibility.Collapsed;
            this._chkInspActive.IsChecked = isActive;
        }

        string safeName = objectName == null ? "" : objectName;
        this._inspOriginalObjectName = safeName;
        if (this._txtInspObjectName != null) {
            this._txtInspObjectName.Text = safeName;
            this._txtInspObjectName.IsReadOnly = (safeName.Length == 0);
            this._txtInspObjectName.PlaceholderText = this.LocText("LblNoSelection", "No Selection");
        }

        this._inspDrillDownKind = drillDownKind == null ? "" : drillDownKind;
        this._inspDrillDownPath = drillDownPath == null ? "" : drillDownPath;
        if (this._btnInspDrillDown != null) {
            bool hasDrill = this._inspDrillDownPath.Length > 0;
            this._btnInspDrillDown.Visibility = hasDrill ? Visibility.Visible : Visibility.Collapsed;
            if (hasDrill) {
                bool isMot = (this._inspDrillDownKind == "motion" || this._inspDrillDownPath.ToLower().EndsWith(".amob"));
                string locKey = isMot ? "EditMotionAsset" : "EditXamlAsset";
                string fbTxt = isMot
                    ? this.LocText("BtnEditAmob", "Edit .amob ↗")
                    : this.LocText("BtnEditXaml", "Edit .xaml ↗");
                this.BindThemeBackground(this._btnInspDrillDown, "Theme.Accent");
                this.BindThemeBorder(this._btnInspDrillDown, "Theme.BorderFocus");
                this.SetDualIconButtonContent(
                    this._btnInspDrillDown,
                    "external_edit",
                    locKey,
                    fbTxt,
                    "Theme.TextOnAccent",
                    "Theme.TextOnAccent",
                    11.5f);
                this._btnInspDrillDown.SetToolTip(this._inspDrillDownPath);
            }
        }
        this._suppressInspHeaderEvents = false;
    }

    private Grid BuildInspectorPane() {
        var self = this;
        this._pendingAssetPickPropPath = "";
        this._lastSignalsSignature = "";
        this._lastBuiltInCompSig = "";
        this._lastAvailScriptsSig = "";
        this._lastLockStateInit = false;
        this._lastLockStateBool = false;
        this._lastLockStateSummary = "";
        this._addComponentSearchQuery = "";
        this._suppressInspHeaderEvents = false;
        this._inspOriginalObjectName = "";
        this._inspDrillDownKind = "";
        this._inspDrillDownPath = "";
        this._builtInCompNames = new string[0];
        this._builtInCompPresent = new bool[0];
        this._availScriptTypes = new string[0];
        this._availScriptAttached = new bool[0];
        this._inspPathCache = new string[0];
        this._inspKindCache = new string[0];
        this._stagingSignalFulls = new string[0];
        this._stagingSignalLabels = new string[0];
        this._cachedCustomHostIds = new string[0];
        this._cachedCustomHostSigs = new string[0];

        var rootHost = new Grid();
        var inspHost = new Grid();
        inspHost.SetRowDefinitions("Auto,Auto,*,Auto,Auto");
        this.EntityInspectorPanel = inspHost;

        // Row 0: Crisp Unified Object Identity Header
        this._inspectorIdentityHeader = new Border();
        this._inspectorIdentityHeader.Name = "InspectorIdentityHeader";
        this.BindThemeBackground(this._inspectorIdentityHeader, "Theme.BgCardHeader");
        this.BindThemeBorder(this._inspectorIdentityHeader, "Theme.Border");
        this._inspectorIdentityHeader.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this._inspectorIdentityHeader.Padding = new Thickness(8.0f, 6.0f, 8.0f, 6.0f);
        UIElement.SetGridRow(this._inspectorIdentityHeader, 0);

        var idOuterCol = new StackPanel();
        idOuterCol.Orientation = Orientation.Vertical;
        idOuterCol.Spacing = 3.0f;

        var idMainRow = new Grid();
        idMainRow.SetColumnDefinitions("Auto,Auto,*,Auto,Auto");
        idMainRow.ColumnSpacing = 5.0f;

        this._chkInspActive = new CheckBox();
        this._chkInspActive.IsChecked = true;
        this._chkInspActive.VerticalAlignment = VerticalAlignment.Center;
        this._chkInspActive.SetToolTip(this.LocText("TipHideEntity", "Toggle Entity Active State"));
        this._chkInspActive.Checked += (object s, RoutedEventArgs e) => {
            if (!self._suppressInspHeaderEvents) {
                self.DispatchCommand("toggle_entity_active", "");
            }
        };
        this._chkInspActive.Unchecked += (object s, RoutedEventArgs e) => {
            if (!self._suppressInspHeaderEvents) {
                self.DispatchCommand("toggle_entity_active", "");
            }
        };
        UIElement.SetGridColumn(this._chkInspActive, 0);

        this._inspKindBadgeBorder = new Border();
        this._inspKindBadgeBorder.CornerRadius = new CornerRadius(4.0f);
        this._inspKindBadgeBorder.BorderThickness = new Thickness(1.0f);
        this._inspKindBadgeBorder.Padding = new Thickness(5.0f, 2.0f, 5.0f, 2.0f);
        this._inspKindBadgeBorder.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(this._inspKindBadgeBorder, "Theme.BgSurface");
        this.BindThemeBorder(this._inspKindBadgeBorder, "Theme.BadgeScene");

        this._inspKindBadgeText = new TextBlock("<Entity>");
        this._inspKindBadgeText.FontSize = 10.0f;
        this._inspKindBadgeText.FontWeight = "Bold";
        this._inspKindBadgeText.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        this._inspKindBadgeText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._inspKindBadgeText, "Theme.BadgeScene");
        this._inspKindBadgeBorder.Child = this._inspKindBadgeText;
        UIElement.SetGridColumn(this._inspKindBadgeBorder, 1);

        this._txtInspObjectName = new TextBox();
        this.StyleStudioTextBox(this._txtInspObjectName);
        this._txtInspObjectName.Height = 23.0f;
        this._txtInspObjectName.MinWidth = 0.0f;
        this._txtInspObjectName.FontSize = 11.5f;
        this._txtInspObjectName.FontWeight = "SemiBold";
        this._txtInspObjectName.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        this._txtInspObjectName.PlaceholderText = this.LocText("LblNoSelection", "No Selection");
        this._txtInspObjectName.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                self.CommitInspectorIdentityRename();
                if (self.EntityInspector != null) { self.EntityInspector.Focus(); }
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                self._suppressInspHeaderEvents = true;
                self._txtInspObjectName.Text = self._inspOriginalObjectName;
                self._suppressInspHeaderEvents = false;
                if (self.EntityInspector != null) { self.EntityInspector.Focus(); }
                ke.Handled = true;
            }
        };
        this._txtInspObjectName.LostFocus += (object s, RoutedEventArgs re) => {
            self.CommitInspectorIdentityRename();
        };
        UIElement.SetGridColumn(this._txtInspObjectName, 2);

        this._btnInspDrillDown = this.MakeTinyButton(this.LocText("BtnEditXaml", "Edit .xaml ↗"), "Drill Down In-Place to Asset", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnInspDrillDown.Height = 23.0f;
        this._btnInspDrillDown.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnInspDrillDown.Visibility = Visibility.Collapsed;
        this.SetDualIconButtonContent(this._btnInspDrillDown, "external_edit", "EditXamlAsset", "Edit .xaml ↗", "Theme.TextOnAccent", "Theme.TextOnAccent", 11.5f);
        this._btnInspDrillDown.Click += (object s, RoutedEventArgs e) => {
            if (self._inspDrillDownPath != null && self._inspDrillDownPath.Length > 0) {
                string enc = self.EncodePayloadPair("assetPath", self._inspDrillDownPath) +
                             self.EncodePayloadPair("textPayload", self._inspDrillDownPath) +
                             self.EncodePayloadPair("extra.kind", self._inspDrillDownKind);
                self.DispatchCommand("drill_down_asset", enc);
            }
        };
        UIElement.SetGridColumn(this._btnInspDrillDown, 3);

        this._btnLockInspector = this.MakeIconButton("unlock", "Lock Inspector Target", "Theme.BgInput", "Theme.TextSecondary", "toggle_inspector_lock");
        this._btnLockInspector.Width = 23.0f;
        this._btnLockInspector.Height = 23.0f;
        this._btnLockInspector.SetResourceReference("ToolTip", "TipLockInspector");
        UIElement.SetGridColumn(this._btnLockInspector, 4);

        idMainRow.AddChild(this._chkInspActive);
        idMainRow.AddChild(this._inspKindBadgeBorder);
        idMainRow.AddChild(this._txtInspObjectName);
        idMainRow.AddChild(this._btnInspDrillDown);
        idMainRow.AddChild(this._btnLockInspector);
        idOuterCol.AddChild(idMainRow);

        this._lblInspectorSelectionInfo = new TextBlock("");
        this._lblInspectorSelectionInfo.FontSize = 10.0f;
        this.BindThemeForeground(this._lblInspectorSelectionInfo, "Theme.TextMuted");
        this._lblInspectorSelectionInfo.Visibility = Visibility.Collapsed;
        idOuterCol.AddChild(this._lblInspectorSelectionInfo);

        this._inspectorIdentityHeader.Child = idOuterCol;
        inspHost.AddChild(this._inspectorIdentityHeader);

        // Row 1: Prefab Action Bar (collapsed unless prefab instance)
        this.PrefabActionBar = new Border();
        this.BindThemeBackground(this.PrefabActionBar, "Theme.BgHeader");
        this.BindThemeBorder(this.PrefabActionBar, "Theme.Info");
        this.PrefabActionBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.PrefabActionBar.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this.PrefabActionBar.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this.PrefabActionBar, 1);

        var pfStack = new StackPanel();
        pfStack.Orientation = Orientation.Vertical;
        pfStack.Spacing = 4.0f;
        var pfInfoRow = new StackPanel();
        pfInfoRow.Orientation = Orientation.Horizontal;
        pfInfoRow.Spacing = 5.0f;
        Path pfIcon = this.MakeVectorIcon("prefab", 12.0f, "Theme.Info");
        pfIcon.VerticalAlignment = VerticalAlignment.Center;
        this.PrefabInfoText = new TextBlock("Prefab");
        this.PrefabInfoText.FontSize = 11.0f;
        this.BindThemeForeground(this.PrefabInfoText, "Theme.TextPrimary");
        this.PrefabInfoText.VerticalAlignment = VerticalAlignment.Center;
        pfInfoRow.AddChild(pfIcon);
        pfInfoRow.AddChild(this.PrefabInfoText);

        var pfBtnRow = new StackPanel();
        pfBtnRow.Orientation = Orientation.Horizontal;
        pfBtnRow.Spacing = 4.0f;
        this._btnPrefabApply = this.MakeTinyButton("Apply All", "Apply Prefab Overrides", "Theme.BgInput", "Theme.TextSecondary", "prefab_apply_all");
        this.SetDualIconButtonContent(this._btnPrefabApply, "apply", "BtnApplyAll", "Apply All", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnPrefabRevert = this.MakeTinyButton("Revert All", "Revert Prefab Overrides", "Theme.BgInput", "Theme.TextSecondary", "prefab_revert_all");
        this.SetDualIconButtonContent(this._btnPrefabRevert, "reset", "BtnRevertAll", "Revert All", "Theme.Danger", "Theme.TextSecondary", 11.5f);
        this._btnPrefabOpen = this.MakeTinyButton("Open", "Open Prefab Asset", "Theme.BgInput", "Theme.TextSecondary", "prefab_open_isolated");
        this.SetDualIconButtonContent(this._btnPrefabOpen, "open_external", "BtnOpenPrefab", "Open", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        pfBtnRow.AddChild(this._btnPrefabApply);
        pfBtnRow.AddChild(this._btnPrefabRevert);
        pfBtnRow.AddChild(this._btnPrefabOpen);

        pfStack.AddChild(pfInfoRow);
        pfStack.AddChild(pfBtnRow);
        this.PrefabActionBar.Child = pfStack;
        inspHost.AddChild(this.PrefabActionBar);

        // Row 2: PropertyGrid
        this.EntityInspector = new PropertyGrid();
        UIElement.SetGridRow(this.EntityInspector, 2);
        this.EntityInspector.PropertyEdited += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorEdited(e);
        };
        this.EntityInspector.PropertyCommitted += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorCommitted(e);
        };
        this.EntityInspector.PropertyRevertRequested += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorRevert(e);
        };
        this.EntityInspector.PropertyAssetPickRequested += (object s, PropertyAssetActionEventArgs e) => {
            self.OnInspectorAssetAction(e);
        };
        this.EntityInspector.PropertyCardActionRequested += (object s, PropertyCardActionEventArgs e) => {
            self.OnInspectorCardAction(e);
        };
        inspHost.AddChild(this.EntityInspector);

        // Permanently retired legacy EnumPickersExpander (kept non-null & Collapsed)
        this.EnumPickersExpander = new Expander();
        this.EnumPickersExpander.SetHeader("Enums & Mode Pickers");
        this.EnumPickersExpander.IsExpanded = false;
        this.EnumPickersExpander.Visibility = Visibility.Collapsed;
        this.EnumPickersPanel = new StackPanel();
        this.EnumPickersPanel.Orientation = Orientation.Vertical;
        this.EnumPickersExpander.SetContent(this.EnumPickersPanel);

        // Row 3: RealScript Signals Expander
        this.SignalsExpander = new Expander();
        this.SignalsExpander.SetHeader("RealScript Signals");
        this.SignalsExpander.IsExpanded = false;
        this.SignalsExpander.Visibility = Visibility.Collapsed;
        this.SignalsExpander.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        UIElement.SetGridRow(this.SignalsExpander, 3);
        this.SignalsPanel = new StackPanel();
        this.SignalsPanel.Orientation = Orientation.Vertical;
        this.SignalsPanel.Spacing = 3.0f;
        this.SignalsPanel.Margin = new Thickness(4.0f);
        this.SignalsExpander.SetContent(this.SignalsPanel);
        inspHost.AddChild(this.SignalsExpander);

        // Row 4: Sleek Searchable [+ Add Component] Footer Bar & Unified Component + .rs Script Popup
        this._addComponentFooterBar = new Border();
        this.BindThemeBackground(this._addComponentFooterBar, "Theme.BgPanel");
        this.BindThemeBorder(this._addComponentFooterBar, "Theme.Border");
        this._addComponentFooterBar.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        this._addComponentFooterBar.Padding = new Thickness(12.0f, 6.0f, 12.0f, 8.0f);
        UIElement.SetGridRow(this._addComponentFooterBar, 4);

        this._btnAddComponent = new Button();
        this._btnAddComponent.Height = 28.0f;
        this._btnAddComponent.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._btnAddComponent.HorizontalContentAlignment = HorizontalAlignment.Center;
        this._btnAddComponent.VerticalContentAlignment = VerticalAlignment.Center;
        this._btnAddComponent.CornerRadius = new CornerRadius(5.0f);
        this._btnAddComponent.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(this._btnAddComponent, "Theme.BgCardHeader");
        this.BindThemeBorder(this._btnAddComponent, "Theme.BorderStrong");
        this.MarkButtonLocalChrome(this._btnAddComponent);
        this.SetIconChipContent(this._btnAddComponent, "add", this.LocText("BtnAddComponent", "Add Component"), "Theme.AccentHover", "Theme.TextPrimary", 12.0f);
        this._addComponentFooterBar.Child = this._btnAddComponent;
        inspHost.AddChild(this._addComponentFooterBar);

        // Non-visual compatibility button & popup for legacy script attach callers
        this._btnAttachScript = this.MakeTinyButton("Script", "Attach / Detach RealScript Component", "Theme.BgInput", "Theme.TextSecondary", "");
        this.AttachScriptPopup = new Popup();
        this.AttachScriptPopup.PlacementTarget = this._btnAddComponent;
        this.AttachScriptPopup.Placement = "Top";
        this.AttachScriptPopup.StaysOpen = false;
        var attachScrBorder = new Border();
        this.BindThemeBackground(attachScrBorder, "Theme.BgSurface");
        this.BindThemeBorder(attachScrBorder, "Theme.BorderStrong");
        attachScrBorder.BorderThickness = new Thickness(1.0f);
        attachScrBorder.CornerRadius = new CornerRadius(5.0f);
        attachScrBorder.Padding = new Thickness(4.0f);
        attachScrBorder.Width = 240.0f;
        this.AttachScriptList = new StackPanel();
        this.AttachScriptList.Orientation = Orientation.Vertical;
        this.AttachScriptList.Spacing = 2.0f;
        attachScrBorder.Child = this.AttachScriptList;
        this.AttachScriptPopup.Child = attachScrBorder;

        // Unified Searchable Add Component + RealScript Popup
        this.AddComponentPopup = new Popup();
        this.AddComponentPopup.PlacementTarget = this._btnAddComponent;
        this.AddComponentPopup.Placement = "Top";
        this.AddComponentPopup.StaysOpen = false;
        var addCompBorder = new Border();
        this.BindThemeBackground(addCompBorder, "Theme.BgSurface");
        this.BindThemeBorder(addCompBorder, "Theme.BorderStrong");
        addCompBorder.BorderThickness = new Thickness(1.0f);
        addCompBorder.CornerRadius = new CornerRadius(6.0f);
        addCompBorder.Padding = new Thickness(6.0f);
        addCompBorder.Width = 268.0f;

        var addCompOuterCol = new StackPanel();
        addCompOuterCol.Orientation = Orientation.Vertical;
        addCompOuterCol.Spacing = 5.0f;

        this._addComponentSearchBox = new TextBox();
        this.StyleStudioTextBox(this._addComponentSearchBox);
        this._addComponentSearchBox.Height = 24.0f;
        this._addComponentSearchBox.FontSize = 11.0f;
        this._addComponentSearchBox.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        this._addComponentSearchBox.PlaceholderText = this.LocText("AddComponentSearch", "Search components & .rs scripts...");
        this._addComponentSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._addComponentSearchQuery = self._addComponentSearchBox.Text == null ? "" : self._addComponentSearchBox.Text.Trim().ToLower();
            self.RebuildAddComponentPopup();
        };
        this._addComponentSearchBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Escape && self.AddComponentPopup != null) {
                self.AddComponentPopup.IsOpen = false;
                ke.Handled = true;
            }
        };

        var addCompScroll = new ScrollViewer();
        addCompScroll.MaxHeight = 260.0f;
        addCompScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this.AddComponentList = new StackPanel();
        this.AddComponentList.Orientation = Orientation.Vertical;
        this.AddComponentList.Spacing = 2.0f;
        addCompScroll.Content = this.AddComponentList;

        addCompOuterCol.AddChild(this._addComponentSearchBox);
        addCompOuterCol.AddChild(addCompScroll);
        addCompBorder.Child = addCompOuterCol;
        this.AddComponentPopup.Child = addCompBorder;

        this._btnAddComponent.Click += (object s, RoutedEventArgs e) => {
            if (self.AttachScriptPopup != null && self.AttachScriptPopup.IsOpen) {
                self.AttachScriptPopup.IsOpen = false;
            }
            if (self.AddComponentPopup != null) {
                bool nextOpen = !self.AddComponentPopup.IsOpen;
                if (nextOpen) {
                    if (self._addComponentSearchBox != null) {
                        self._addComponentSearchBox.Text = "";
                    }
                    self._addComponentSearchQuery = "";
                    self.RebuildAddComponentPopup();
                }
                self.AddComponentPopup.IsOpen = nextOpen;
                if (nextOpen && self._addComponentSearchBox != null) {
                    self._addComponentSearchBox.Focus();
                }
            }
        };
        this._btnAttachScript.Click += (object s, RoutedEventArgs e) => {
            if (self.AddComponentPopup != null && self.AddComponentPopup.IsOpen) {
                self.AddComponentPopup.IsOpen = false;
            }
            if (self.AttachScriptPopup != null) {
                self.AttachScriptPopup.IsOpen = !self.AttachScriptPopup.IsOpen;
            }
        };

        var assetInspScroll = this.BuildAssetInspectorHost();
        var ctxInspScroll = this.BuildContextInspectorHost();
        rootHost.AddChild(inspHost);
        rootHost.AddChild(assetInspScroll);
        rootHost.AddChild(ctxInspScroll);

        return rootHost;
    }

    private string LookupCachedKindForPath(string propPath) {
        if (propPath != null && this._inspPathCache != null) {
            for (int i = 0; i < this._inspPathCache.Length; i += 1) {
                if (this._inspPathCache[i] == propPath) {
                    return this._inspKindCache[i];
                }
            }
        }
        return "float";
    }

    private string EncodeInspectorValuePayload(ValueEditLifecycleEventArgs e) {
        string kind = this.LookupCachedKindForPath(e.PropertyPath);
        int phaseInt = 1;
        if (e.Phase == EditLifecyclePhase.Begin) { phaseInt = 0; }
        else if (e.Phase == EditLifecyclePhase.Commit) { phaseInt = 2; }
        else if (e.Phase == EditLifecyclePhase.Cancel) { phaseInt = 3; }
        bool useIntFloat = (kind == "layermask" || kind == "int" || kind == "int_range" || kind == "enum" || kind == "entity_ref");
        string floatStr = useIntFloat ? EditorMath.IntToStr(e.IntValue) : this.FloatToStr(e.NewValue);
        string enc = this.EncodePayloadPair("propPath", e.PropertyPath) +
                     this.EncodePayloadPair("valueKind", kind) +
                     this.EncodePayloadPair("editPhase", EditorMath.IntToStr(phaseInt)) +
                     this.EncodePayloadPair("floatVal", floatStr) +
                     this.EncodePayloadPair("boolVal", e.NewValue > 0.5f ? "1" : "0") +
                     this.EncodePayloadPair("textPayload", e.NewText == null ? "" : e.NewText) +
                     this.EncodePayloadPair("extra.intVal", EditorMath.IntToStr(e.IntValue)) +
                     this.EncodePayloadPair("extra.valY", this.FloatToStr(e.ValueY)) +
                     this.EncodePayloadPair("extra.valZ", this.FloatToStr(e.ValueZ)) +
                     this.EncodePayloadPair("extra.valW", this.FloatToStr(e.ValueW)) +
                     this.EncodePayloadPair("extra.colorR", this.FloatToStr(e.ColorR)) +
                     this.EncodePayloadPair("extra.colorG", this.FloatToStr(e.ColorG)) +
                     this.EncodePayloadPair("extra.colorB", this.FloatToStr(e.ColorB)) +
                     this.EncodePayloadPair("extra.colorA", this.FloatToStr(e.ColorA));
        return enc;
    }

    public void OnInspectorEdited(ValueEditLifecycleEventArgs e) {
        if (e == null || e.PropertyPath == null || e.PropertyPath.Length == 0) { return; }
        this.DispatchCommand("edit_prop", this.EncodeInspectorValuePayload(e));
    }

    public void OnInspectorCommitted(ValueEditLifecycleEventArgs e) {
        if (e == null || e.PropertyPath == null || e.PropertyPath.Length == 0) { return; }
        this.DispatchCommand("commit_prop", this.EncodeInspectorValuePayload(e));
    }

    public void OnInspectorRevert(ValueEditLifecycleEventArgs e) {
        if (e == null || e.PropertyPath == null || e.PropertyPath.Length == 0) { return; }
        if (this.PrefabActionBar != null && this.PrefabActionBar.Visibility == Visibility.Visible) {
            this.DispatchCommand("revert_override", this.EncodePayloadPair("propPath", e.PropertyPath));
        } else {
            this.DispatchCommand("reset_prop_default", this.EncodePayloadPair("propPath", e.PropertyPath));
        }
    }

    public void OnInspectorCardAction(PropertyCardActionEventArgs e) {
        if (e == null || e.GroupKey == null || e.GroupKey.Length == 0 || e.Action == null || e.Action.Length == 0) { return; }
        if (e.Action == "Enable" || e.Action == "Disable") {
            string enPayload = this.EncodePayloadPair("componentName", e.GroupKey) +
                               this.EncodePayloadPair("boolVal", (e.Action == "Enable") ? "1" : "0") +
                               this.EncodePayloadPair("extra.hasBoolVal", "1");
            this.DispatchCommand("toggle_component_enabled", enPayload);
            return;
        }
        string enc = this.EncodePayloadPair("componentName", e.GroupKey) +
                     this.EncodePayloadPair("textPayload", e.Action) +
                     this.EncodePayloadPair("propPath", e.Category == null ? "" : e.Category);
        this.DispatchCommand("inspector_card_action", enc);
    }

    public void OnInspectorAssetAction(PropertyAssetActionEventArgs e) {
        if (e == null || e.PropertyPath == null || e.PropertyPath.Length == 0) { return; }
        if (e.Action == "Pick") {
            this.HostOpenQuickOpenForAssetSlot(e.PropertyPath);
        } else if (e.Action == "Ping") {
            string curPath = e.AssetPath == null ? "" : e.AssetPath.Trim();
            if (curPath.Length > 0) {
                int slash = curPath.LastIndexOf("/");
                string folderRel = slash > 0 ? curPath.Substring(0, slash) : "";
                this.SelectAssetFolder(folderRel);
                this.HostSelectAssetPath(curPath);
                this.HostActivateDockPane("project");
                this.HostShowViewportToast(this.BpLoc("ToastPingAsset", "Located asset: ", "已定位资产: ") + curPath);
            }
        } else if (e.Action == "Open") {
            string curPath = e.AssetPath == null ? "" : e.AssetPath.Trim();
            if (curPath.Length > 0) {
                this.DispatchCommand("open_asset", this.EncodePayloadPair("assetPath", curPath));
            }
        } else if (e.Action == "PickEntity") {
            this.HostOpenQuickOpenForEntitySlot(e.PropertyPath);
        } else if (e.Action == "EyedropperEntity") {
            if (this._entityEyedropperPropPath == e.PropertyPath) {
                this._entityEyedropperPropPath = "";
                this.HostShowViewportToast(this.BpLoc("ToastEyedropperCancelled", "Entity eyedropper cancelled", "已取消实体吸管拾取"));
            } else {
                this._entityEyedropperPropPath = e.PropertyPath;
                this.HostShowViewportToast(this.BpLoc("ToastEyedropperActive", "Eyedropper: Click an entity in Viewport or Outliner (Esc to cancel)", "实体吸管：请点击视口或大纲中的目标实体（Esc 取消）"));
            }
        } else if (e.Action == "PingEntity") {
            int eid = ParseUtil.ParseInt(e.AssetPath == null ? "0" : e.AssetPath, 0);
            if (eid > 0) {
                this.PingOutlinerEntity(eid);
            }
        }
    }

    public void CompleteEntityEyedropperPick(int entityId, string entityName) {
        string targetProp = this._entityEyedropperPropPath == null ? "" : this._entityEyedropperPropPath;
        this._entityEyedropperPropPath = "";
        if (targetProp.Length == 0 || entityId <= 0) { return; }
        string nm = entityName == null ? "" : entityName;
        if (this.EntityInspector != null) {
            this.EntityInspector.AssignEntityRef(targetProp, entityId, nm);
        } else {
            string enc = this.EncodePayloadPair("propPath", targetProp) +
                         this.EncodePayloadPair("valueKind", "entity_ref") +
                         this.EncodePayloadPair("floatVal", EditorMath.IntToStr(entityId)) +
                         this.EncodePayloadPair("extra.intVal", EditorMath.IntToStr(entityId)) +
                         this.EncodePayloadPair("textPayload", nm);
            this.DispatchCommand("commit_prop", enc);
        }
        this.HostShowViewportToast(
            this.BpLoc("ToastAssignedEntity", "Assigned entity: #", "已绑定实体: #") +
            EditorMath.IntToStr(entityId) +
            (nm.Length > 0 ? (" (" + nm + ")") : ""));
    }

    public void HostSetInspectorTargetHeader(string targetKind, string badgeText, bool showEntityActions) {
        if (this._addComponentFooterBar != null) {
            this._addComponentFooterBar.Visibility = showEntityActions ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAddComponent != null) {
            this._btnAddComponent.Visibility = showEntityActions ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAttachScript != null) {
            this._btnAttachScript.Visibility = showEntityActions ? Visibility.Visible : Visibility.Collapsed;
        }
        if (!showEntityActions) {
            if (this.PrefabActionBar != null) { this.PrefabActionBar.Visibility = Visibility.Collapsed; }
            if (this.EnumPickersExpander != null) { this.EnumPickersExpander.Visibility = Visibility.Collapsed; }
            if (this.SignalsExpander != null) { this.SignalsExpander.Visibility = Visibility.Collapsed; }
            string kindStr = (targetKind != null && targetKind.Length > 0) ? targetKind : "Node";
            string objNm = (badgeText != null && badgeText.Length > 0) ? badgeText : kindStr;
            this.HostSetInspectorIdentityHeader(kindStr, objNm, false, true, "", "");
        }
        if (this._lblInspectorSelectionInfo != null) {
            this._lblInspectorSelectionInfo.Visibility = Visibility.Collapsed;
        }
    }

    public void HostSetInspectorLockState(bool isLocked, string summaryText) {
        string nextSummary = summaryText == null ? "" : summaryText;
        if (this._lastLockStateInit &&
            this._lastLockStateBool == isLocked &&
            this._lastLockStateSummary == nextSummary) {
            return;
        }
        bool iconChanged = (!this._lastLockStateInit || this._lastLockStateBool != isLocked);
        this._lastLockStateInit = true;
        this._lastLockStateBool = isLocked;
        this._lastLockStateSummary = nextSummary;
        this._inspectorLockedUi = isLocked;
        if (iconChanged && this._btnLockInspector != null) {
            this.BindThemeBackground(this._btnLockInspector, isLocked ? "Theme.Warning" : "Theme.BgInput");
            string fgKey = isLocked ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetPureIconButtonContent(
                this._btnLockInspector,
                isLocked ? "lock" : "unlock",
                fgKey,
                12.5f);
            this._btnLockInspector.SetToolTip(this.LocText(isLocked ? "BtnUnlockInspector" : "BtnLockInspector", isLocked ? "Locked" : "Lock"));
        }
        if (this._lblInspectorSelectionInfo != null) {
            this._lblInspectorSelectionInfo.Text = nextSummary;
            this._lblInspectorSelectionInfo.Visibility = (isLocked && nextSummary.Length > 0) ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void HostSetPrefabActionBar(bool isPrefabInst, string prefabPath, int overrideCount) {
        if (this.PrefabActionBar == null) { return; }
        this.PrefabActionBar.Visibility = isPrefabInst ? Visibility.Visible : Visibility.Collapsed;
        if (this.PrefabInfoText != null) {
            string p = prefabPath == null ? "" : prefabPath;
            this.PrefabInfoText.Text = "Prefab: " + p + " (" + EditorMath.IntToStr(overrideCount) + " overrides)";
        }
    }

    public void HostClearBuiltInComponents() {
        this._builtInCompNames = new string[0];
        this._builtInCompPresent = new bool[0];
    }

    public void HostAddBuiltInComponent(string name, bool present) {
        if (name == null || name.Length == 0) { return; }
        this._builtInCompNames.Push(name);
        this._builtInCompPresent.Push(present);
    }

    private void CommitBuiltInComponentsPopupIfChanged() {
        if (this.AddComponentList == null) { return; }
        string sig = "";
        for (int i = 0; i < this._builtInCompNames.Length; i += 1) {
            sig = sig + this._builtInCompNames[i] + (this._builtInCompPresent[i] ? "=1;" : "=0;");
        }
        if (sig == this._lastBuiltInCompSig) { return; }
        this._lastBuiltInCompSig = sig;
        this.RebuildAddComponentPopup();
    }

    public void HostSetBuiltInComponentPresence(bool hasMesh, bool hasSprite, bool hasTilemap, bool hasCam, bool hasLight, bool hasCol2D, bool hasCol3D) {
        this.HostClearBuiltInComponents();
        this.HostAddBuiltInComponent("MeshRenderer3D", hasMesh);
        this.HostAddBuiltInComponent("SpriteRenderer2D", hasSprite);
        this.HostAddBuiltInComponent("Tilemap2D", hasTilemap);
        this.HostAddBuiltInComponent("CameraComponent", hasCam);
        this.HostAddBuiltInComponent("DirectionalLight3D", hasLight);
        this.HostAddBuiltInComponent("Collider2D", hasCol2D);
        this.HostAddBuiltInComponent("Collider3D", hasCol3D);
        this.CommitBuiltInComponentsPopupIfChanged();
    }

    public void RebuildAddComponentPopup() {
        if (this.AddComponentList == null) { return; }
        this.ClearPanelChildrenSafely(this.AddComponentList);
        var self = this;
        string q = this._addComponentSearchQuery == null ? "" : this._addComponentSearchQuery.Trim().ToLower();
        int shownTotal = 0;

        // 1. Built-In Engine Components
        int compMatches = 0;
        if (this._builtInCompNames != null) {
            for (int i = 0; i < this._builtInCompNames.Length; i += 1) {
                string cn = this._builtInCompNames[i];
                if (cn != null && (q.Length == 0 || cn.ToLower().Contains(q))) {
                    compMatches += 1;
                }
            }
        }
        if (compMatches > 0 && this._builtInCompNames != null) {
            var compSecHdr = new TextBlock(this.LocText("HdrEngineComponents", "Engine Components"));
            compSecHdr.FontSize = 10.0f;
            compSecHdr.FontWeight = "Bold";
            compSecHdr.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
            this.BindThemeForeground(compSecHdr, "Theme.TextMuted");
            this.AddComponentList.AddChild(compSecHdr);

            for (int i = 0; i < this._builtInCompNames.Length; i += 1) {
                string compName = this._builtInCompNames[i];
                if (compName == null) { continue; }
                if (q.Length > 0 && !compName.ToLower().Contains(q)) { continue; }
                bool present = (this._builtInCompPresent != null && i < this._builtInCompPresent.Length) ? this._builtInCompPresent[i] : false;
                string capturedName = compName;
                bool capturedPresent = present;
                shownTotal += 1;

                var btn = new Button();
                btn.Height = 24.0f;
                btn.HorizontalContentAlignment = HorizontalAlignment.Left;
                btn.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
                btn.CornerRadius = new CornerRadius(4.0f);
                btn.BorderThickness = new Thickness(1.0f);
                this.BindThemeBorder(btn, present ? "Theme.Danger" : "Theme.BorderSubtle");
                this.BindThemeBackground(btn, present ? "Theme.BgSurface" : "Theme.BgInput");
                this.MarkButtonLocalChrome(btn);
                string icName = "cube";
                if (compName.Contains("Sprite")) { icName = "sprite"; }
                else if (compName.Contains("Tilemap")) { icName = "tilemap"; }
                else if (compName.Contains("Camera")) { icName = "camera"; }
                else if (compName.Contains("Light")) { icName = "light"; }
                else if (compName.Contains("Collider")) { icName = "collider"; }
                string lblTxt = (present ? "✓ " : "+ ") + compName + (present ? " (Remove)" : "");
                this.SetIconChipContent(btn, icName, lblTxt, present ? "Theme.Danger" : "Theme.AccentHover", present ? "Theme.Danger" : "Theme.TextPrimary", 11.5f);
                btn.Click += (object s, RoutedEventArgs e) => {
                    if (self.AddComponentPopup != null) { self.AddComponentPopup.IsOpen = false; }
                    self.DispatchCommand(
                        capturedPresent ? "remove_component" : "add_component",
                        self.EncodePayloadPair("componentName", capturedName));
                };
                this.AddComponentList.AddChild(btn);
            }
        }

        // 2. RealScript (.rs) Components
        int scrMatches = 0;
        if (this._availScriptTypes != null) {
            for (int si = 0; si < this._availScriptTypes.Length; si += 1) {
                string st = this._availScriptTypes[si];
                if (st != null && (q.Length == 0 || st.ToLower().Contains(q))) {
                    scrMatches += 1;
                }
            }
        }
        if (scrMatches > 0 || q.Length == 0) {
            var scrSecHdr = new TextBlock("RealScript (.rs)");
            scrSecHdr.FontSize = 10.0f;
            scrSecHdr.FontWeight = "Bold";
            scrSecHdr.Margin = new Thickness(4.0f, 6.0f, 4.0f, 2.0f);
            this.BindThemeForeground(scrSecHdr, "Theme.BadgeScript");
            this.AddComponentList.AddChild(scrSecHdr);

            if (this._availScriptTypes != null) {
                for (int si = 0; si < this._availScriptTypes.Length; si += 1) {
                    string scrType = this._availScriptTypes[si];
                    if (scrType == null) { continue; }
                    if (q.Length > 0 && !scrType.ToLower().Contains(q)) { continue; }
                    bool attached = (this._availScriptAttached != null && si < this._availScriptAttached.Length) ? this._availScriptAttached[si] : false;
                    string capturedType = scrType;
                    bool capturedAttached = attached;
                    shownTotal += 1;

                    var sBtn = new Button();
                    sBtn.Height = 24.0f;
                    sBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
                    sBtn.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
                    sBtn.CornerRadius = new CornerRadius(4.0f);
                    sBtn.BorderThickness = new Thickness(1.0f);
                    this.BindThemeBorder(sBtn, attached ? "Theme.Danger" : "Theme.BorderSubtle");
                    this.BindThemeBackground(sBtn, attached ? "Theme.BgSurface" : "Theme.BgInput");
                    this.MarkButtonLocalChrome(sBtn);
                    string sLbl = (attached ? "✓ " : "+ ") + scrType + (attached ? " (Detach)" : "");
                    this.SetIconChipContent(sBtn, "script_rs", sLbl, attached ? "Theme.Danger" : "Theme.Success", attached ? "Theme.Danger" : "Theme.TextPrimary", 11.5f);
                    sBtn.Click += (object s, RoutedEventArgs e) => {
                        if (self.AddComponentPopup != null) { self.AddComponentPopup.IsOpen = false; }
                        self.DispatchCommand(
                            capturedAttached ? "detach_script" : "attach_script",
                            self.EncodePayloadPair("componentName", capturedType));
                    };
                    this.AddComponentList.AddChild(sBtn);
                }
            }

            if (q.Length == 0 || "new script".Contains(q) || ".rs".Contains(q)) {
                var newScrBtn = new Button();
                newScrBtn.Height = 24.0f;
                newScrBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
                newScrBtn.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
                newScrBtn.Margin = new Thickness(0.0f, 2.0f, 0.0f, 0.0f);
                newScrBtn.CornerRadius = new CornerRadius(4.0f);
                newScrBtn.BorderThickness = new Thickness(1.0f);
                this.BindThemeBorder(newScrBtn, "Theme.Accent");
                this.BindThemeBackground(newScrBtn, "Theme.AccentSubtle");
                this.MarkButtonLocalChrome(newScrBtn);
                this.SetIconChipContent(newScrBtn, "script_add", this.LocText("MenuCreateScript", "Create New Script (.rs)"), "Theme.AccentHover", "Theme.AccentHover", 11.5f);
                newScrBtn.Click += (object s, RoutedEventArgs e) => {
                    if (self.AddComponentPopup != null) { self.AddComponentPopup.IsOpen = false; }
                    self.DispatchCommand("new_script", "");
                };
                this.AddComponentList.AddChild(newScrBtn);
                shownTotal += 1;
            }
        }

        if (shownTotal == 0) {
            var emptyTb = new TextBlock("No matching components or scripts.");
            emptyTb.FontSize = 11.0f;
            emptyTb.Padding = new Thickness(6.0f);
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            this.AddComponentList.AddChild(emptyTb);
        }
    }

    public void HostClearAvailableScripts() {
        this._availScriptTypes = new string[0];
        this._availScriptAttached = new bool[0];
    }

    public void HostAddAvailableScript(string canonicalType, bool isAttached) {
        if (canonicalType == null || canonicalType.Length == 0) { return; }
        this._availScriptTypes.Push(canonicalType);
        this._availScriptAttached.Push(isAttached);
    }

    private void CommitAvailableScriptsPopupIfChanged() {
        if (this.AttachScriptList == null) { return; }
        string sig = "";
        for (int i = 0; i < this._availScriptTypes.Length; i += 1) {
            sig = sig + this._availScriptTypes[i] + (this._availScriptAttached[i] ? "=1;" : "=0;");
        }
        if (sig == this._lastAvailScriptsSig && this.AttachScriptList.ChildCount() > 0) { return; }
        this._lastAvailScriptsSig = sig;
        this.RebuildAttachScriptPopup();
        this.RebuildAddComponentPopup();
    }

    public void RebuildAttachScriptPopup() {
        if (this.AttachScriptList == null) { return; }
        this.ClearPanelChildrenSafely(this.AttachScriptList);
        var self = this;
        if (this._availScriptTypes.Length == 0) {
            var emptyTxt = new TextBlock("No script types compiled");
            emptyTxt.FontSize = 11.0f;
            this.BindThemeForeground(emptyTxt, "Theme.TextMuted");
            emptyTxt.Padding = new Thickness(6.0f);
            this.AttachScriptList.AddChild(emptyTxt);
            return;
        }
        for (int i = 0; i < this._availScriptTypes.Length; i += 1) {
            string scrType = this._availScriptTypes[i];
            bool attached = this._availScriptAttached[i];
            string capturedType = scrType;
            bool capturedAttached = attached;
            var btn = new Button();
            btn.SetContent((attached ? "- Detach " : "+ Attach ") + scrType);
            btn.Height = 24.0f;
            btn.FontSize = 11.5f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(4.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, attached ? "Theme.Danger" : "Theme.Success");
            this.BindThemeForeground(btn, "Theme.TextOnAccent");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                if (self.AttachScriptPopup != null) { self.AttachScriptPopup.IsOpen = false; }
                self.DispatchCommand(
                    capturedAttached ? "detach_script" : "attach_script",
                    self.EncodePayloadPair("componentName", capturedType));
            };
            this.AttachScriptList.AddChild(btn);
        }
    }

    public void HostClearInspectorExtras() {
        if (this.EnumPickersPanel != null) { this.ClearPanelChildrenSafely(this.EnumPickersPanel); }
        if (this.EnumPickersExpander != null) { this.EnumPickersExpander.Visibility = Visibility.Collapsed; }
        this._stagingSignalFulls = new string[0];
        this._stagingSignalLabels = new string[0];
    }

    public void HostAddInspectorEnumPicker(string propPath, string label, string optionsCsv, int selectedValue) {
        // Legacy bottom EnumPickersExpander is retired (PropertyGrid renders enum fields natively)
        if (this.EnumPickersExpander != null) {
            this.EnumPickersExpander.Visibility = Visibility.Collapsed;
        }
    }

    public void HostAddInspectorSignal(string ownerType, string signalName, string signatureSummary) {
        string fullSig = (ownerType == null ? "" : ownerType) + "::" + (signalName == null ? "" : signalName);
        string lbl = fullSig + "(" + (signatureSummary == null ? "" : signatureSummary) + ")";
        this._stagingSignalFulls.Push(fullSig);
        this._stagingSignalLabels.Push(lbl);
    }

    private void CommitStagedSignalsIfChanged() {
        if (this.SignalsPanel == null || this.SignalsExpander == null) { return; }
        string sig = "";
        for (int i = 0; i < this._stagingSignalLabels.Length; i += 1) {
            sig = sig + this._stagingSignalLabels[i] + "\n";
        }
        if (sig == this._lastSignalsSignature) {
            this.SignalsExpander.Visibility = this._stagingSignalLabels.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
            return;
        }
        this._lastSignalsSignature = sig;
        this.ClearPanelChildrenSafely(this.SignalsPanel);
        if (this._stagingSignalLabels.Length == 0) {
            this.SignalsExpander.Visibility = Visibility.Collapsed;
            return;
        }
        this.SignalsExpander.Visibility = Visibility.Visible;
        var self = this;
        for (int i = 0; i < this._stagingSignalLabels.Length; i += 1) {
            string capturedFull = this._stagingSignalFulls[i];
            var row = new Grid();
            row.SetColumnDefinitions("*,auto");
            var sigTxt = new TextBlock(this._stagingSignalLabels[i]);
            sigTxt.FontSize = 11.0f;
            this.BindThemeForeground(sigTxt, "Theme.AccentHover");
            sigTxt.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(sigTxt, 0);

            var btnConnect = new Button();
            btnConnect.SetContent("Connect");
            btnConnect.Height = 22.0f;
            btnConnect.FontSize = 10.5f;
            btnConnect.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
            btnConnect.CornerRadius = new CornerRadius(4.0f);
            btnConnect.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btnConnect, "Theme.BorderSubtle");
            this.BindThemeBackground(btnConnect, "Theme.Success");
            this.BindThemeForeground(btnConnect, "Theme.TextOnAccent");
            this.MarkButtonLocalChrome(btnConnect);
            btnConnect.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("connect_signal", self.EncodePayloadPair("signalName", capturedFull));
            };
            UIElement.SetGridColumn(btnConnect, 1);

            row.AddChild(sigTxt);
            row.AddChild(btnConnect);
            this.SignalsPanel.AddChild(row);
        }
    }

    public void HostBeginInspector() {
        this._stagingInspector = new InspectorPropertyItem[0];
        this._inspectorSlotPaths = new string[0];
        this._inspectorSlotKinds = new string[0];
        this._inspectorSlotFilters = new string[0];
        this._inspPathCache = new string[0];
        this._inspKindCache = new string[0];
    }

    private void PushStagingInspectorItem(InspectorPropertyItem item) {
        this._stagingInspector.Push(item);
        this._inspPathCache.Push(item.PropertyPath == null ? "" : item.PropertyPath);
        this._inspKindCache.Push(item.TypeKind == null ? "float" : item.TypeKind);
    }

    public void HostSetLastInspectorItemMeta(string groupKey, bool isMixed, string headerText, bool canRemoveCard, bool isReadOnly) {
        if (this._stagingInspector == null || this._stagingInspector.Length == 0) { return; }
        InspectorPropertyItem item = this._stagingInspector[this._stagingInspector.Length - 1];
        if (groupKey != null && groupKey.Length > 0) { item.GroupKey = groupKey; }
        item.IsMixedValue = isMixed;
        if (headerText != null && headerText.Length > 0) { item.HeaderText = headerText; }
        item.CanRemoveCard = canRemoveCard;
        if (isReadOnly) { item.IsReadOnly = true; }
    }

    public void HostAddInspectorFloat(string category, string path, string label, float val, float step, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "float");
        item.FloatX = val;
        item.Step = step;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorFloatRange(string category, string path, string label, float val, float step, float mn, float mx, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "float_range");
        item.FloatX = val;
        item.Step = step;
        item.MinValue = mn;
        item.MaxValue = mx;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorInt(string category, string path, string label, int val, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "int");
        item.FloatX = (float)val;
        item.IntValue = val;
        item.Step = 1.0f;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorIntRange(string category, string path, string label, int val, int mn, int mx, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "int_range");
        item.FloatX = (float)val;
        item.IntValue = val;
        item.MinValue = (float)mn;
        item.MaxValue = (float)mx;
        item.Step = 1.0f;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorBool(string category, string path, string label, bool val, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "bool");
        item.BoolValue = val;
        item.FloatX = val ? 1.0f : 0.0f;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorString(string category, string path, string label, string val, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "string");
        item.StringValue = val == null ? "" : val;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorAsset(string category, string path, string label, string val, string assetFilter, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "asset");
        item.StringValue = val == null ? "" : val;
        item.AssetFilter = assetFilter == null ? "" : assetFilter;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
        this._inspectorSlotPaths.Push(path == null ? "" : path);
        this._inspectorSlotKinds.Push("asset");
        this._inspectorSlotFilters.Push(item.AssetFilter);
    }

    public void HostAddInspectorEntityRef(string category, string path, string label, int entityId, string entityName, string filterType, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "entity_ref");
        item.IntValue = entityId > 0 ? entityId : 0;
        item.FloatX = (float)item.IntValue;
        item.StringValue = entityName == null ? "" : entityName;
        item.AssetFilter = filterType == null ? "" : filterType;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
        this._inspectorSlotPaths.Push(path == null ? "" : path);
        this._inspectorSlotKinds.Push("entity_ref");
        this._inspectorSlotFilters.Push(item.AssetFilter);
    }

    public void HostAddInspectorColor(string category, string path, string label, float r, float g, float b, float a, bool hdr, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "color");
        item.ColorR = r;
        item.ColorG = g;
        item.ColorB = b;
        item.ColorA = a;
        item.ColorHdr = hdr;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorVec2(string category, string path, string label, float x, float y, float step, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "vec2");
        item.FloatX = x;
        item.FloatY = y;
        item.Step = step;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorVec3(string category, string path, string label, float x, float y, float z, float step, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "vec3");
        item.FloatX = x;
        item.FloatY = y;
        item.FloatZ = z;
        item.Step = step;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorEnum(string category, string path, string label, string optionsSemiCsv, int intVal, string strVal, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "enum");
        item.EnumOptions = (optionsSemiCsv != null && optionsSemiCsv.Length > 0) ? optionsSemiCsv.Split(";") : new string[0];
        item.IntValue = intVal;
        item.FloatX = (float)intVal;
        item.StringValue = strVal == null ? "" : strVal;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorLayerMask(string category, string path, string label, int maskVal, string layerNamesCsv, bool overridden) {
        var item = new InspectorPropertyItem(category, path, label, "layermask");
        item.IntValue = maskVal;
        if (layerNamesCsv != null && layerNamesCsv.Length > 0) {
            item.EnumOptions = layerNamesCsv.Split(";");
        }
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
    }

    public void HostAddInspectorCustomHost(string category, string path, string label, string customHostId) {
        var item = new InspectorPropertyItem(category, path, label, "custom_host");
        item.CustomHostId = customHostId == null ? "" : customHostId;
        this.PushStagingInspectorItem(item);
    }

    public void HostSetInspectorCustomHostSummary(string customHostId, string title, string subtitle, string badge) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        string sig = (title == null ? "" : title) + "|" + (subtitle == null ? "" : subtitle) + "|" + (badge == null ? "" : badge);
        int foundIdx = -1;
        for (int i = 0; i < this._cachedCustomHostIds.Length; i += 1) {
            if (this._cachedCustomHostIds[i] == customHostId) {
                if (this._cachedCustomHostSigs[i] == sig && this.EntityInspector.GetCustomHostContainer(customHostId) != null) {
                    return;
                }
                foundIdx = i;
                break;
            }
        }
        if (foundIdx >= 0) {
            this._cachedCustomHostSigs[foundIdx] = sig;
        } else {
            this._cachedCustomHostIds.Push(customHostId);
            this._cachedCustomHostSigs.Push(sig);
        }

        var box = new StackPanel();
        box.Orientation = Orientation.Vertical;
        box.Spacing = 2.0f;
        var hdr = new StackPanel();
        hdr.Orientation = Orientation.Horizontal;
        hdr.Spacing = 6.0f;
        var tLbl = new TextBlock(title == null ? customHostId : title);
        tLbl.FontSize = 11.0f;
        tLbl.FontWeight = "Bold";
        this.BindThemeForeground(tLbl, "Theme.AccentHover");
        var bLbl = new TextBlock("[" + (badge == null ? "Custom" : badge) + "]");
        bLbl.FontSize = 10.0f;
        this.BindThemeForeground(bLbl, "Theme.TextMuted");
        hdr.AddChild(tLbl);
        hdr.AddChild(bLbl);
        box.AddChild(hdr);
        if (subtitle != null && subtitle.Length > 0) {
            var sLbl = new TextBlock(subtitle);
            sLbl.FontSize = 10.5f;
            this.BindThemeForeground(sLbl, "Theme.TextSecondary");
            box.AddChild(sLbl);
        }
        UIElement oldCustomHostCont = this.EntityInspector.GetCustomHostContainer(customHostId);
        UIElement oldCustomChild = (oldCustomHostCont is Border) ? ((oldCustomHostCont as Border).Child as UIElement) : null;
        this.EntityInspector.SetCustomHostContent(customHostId, box);
        if (oldCustomChild != null && !this.IsSameElement(oldCustomChild, box)) {
            oldCustomChild.DisposeSubtree();
        }
    }

    private void ReplaceInspectorCustomHostChild(string customHostId, UIElement content) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        UIElement oldCustomHostCont = this.EntityInspector.GetCustomHostContainer(customHostId);
        UIElement oldCustomChild = (oldCustomHostCont is Border) ? ((oldCustomHostCont as Border).Child as UIElement) : null;
        this.EntityInspector.SetCustomHostContent(customHostId, content);
        if (oldCustomChild != null && !this.IsSameElement(oldCustomChild, content)) {
            oldCustomChild.DisposeSubtree();
        }
    }

    public void HostSetEntityUiHostCard(string customHostId, int entityId, string cardId, string primaryVal, string secVal, string evVal) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        var self = this;
        int capEid = entityId;
        var card = new Border();
        card.Padding = new Thickness(6.0f);
        card.CornerRadius = new CornerRadius(5.0f);
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, cardId == "UiDocumentMount" ? "Theme.Info" : "Theme.Purple");

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 5.0f;

        var topRow = new WrapPanel();
        topRow.Orientation = Orientation.Horizontal;
        topRow.Spacing = 6.0f;
        var badge = new TextBlock(cardId == "UiDocumentMount" ? "<WorldUI>" : "<MotionComponent>");
        badge.FontSize = 11.0f;
        badge.FontWeight = "Bold";
        badge.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        badge.VerticalAlignment = VerticalAlignment.Center;
        badge.Margin = new Thickness(0.0f, 3.0f, 0.0f, 3.0f);
        this.BindThemeForeground(badge, cardId == "UiDocumentMount" ? "Theme.Info" : "Theme.Purple");

        bool isUiMount = (cardId == "UiDocumentMount");
        var btnEdit = this.MakeTinyButton(
            isUiMount ? this.LocText("BtnEditXaml", "Edit .xaml ↗") : this.LocText("BtnEditAmob", "Edit .amob ↗"),
            "Drill Down In-Place to Asset", "Theme.Accent", "Theme.TextOnAccent", "");
        btnEdit.Height = 22.0f;
        btnEdit.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this.SetDualIconButtonContent(
            btnEdit,
            "external_edit",
            isUiMount ? "EditXamlAsset" : "EditMotionAsset",
            isUiMount ? this.LocText("BtnEditXaml", "Edit .xaml ↗") : this.LocText("BtnEditAmob", "Edit .amob ↗"),
            "Theme.TextOnAccent",
            "Theme.TextOnAccent",
            11.0f);
        btnEdit.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("drill_down", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)));
        };
        topRow.AddChild(badge);
        topRow.AddChild(btnEdit);
        col.AddChild(topRow);

        if (cardId == "UiDocumentMount") {
            var pillRow = new WrapPanel();
            pillRow.Orientation = Orientation.Horizontal;
            pillRow.Spacing = 5.0f;

            string bindTxt = (secVal != null && secVal.Length > 0) ? secVal : this.LocText("BtnDataBinding", "Data Binding");
            var btnBind = new Button();
            btnBind.Height = 20.0f;
            btnBind.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
            btnBind.CornerRadius = new CornerRadius(10.0f);
            btnBind.BorderThickness = new Thickness(1.0f);
            btnBind.FontSize = 10.0f;
            btnBind.FontWeight = "Bold";
            btnBind.SetContent(bindTxt);
            this.BindThemeBackground(btnBind, "Theme.Accent");
            this.BindThemeBorder(btnBind, "Theme.BorderFocus");
            this.BindThemeForeground(btnBind, "Theme.TextOnAccent");
            this.MarkButtonLocalChrome(btnBind);
            btnBind.Click += (object s, RoutedEventArgs e) => {
                self.OpenCustomBindingBuilderPopup(btnBind, "entity_ui", capEid, "DataContext", secVal == null ? "" : secVal);
            };

            string evTxt = (evVal != null && evVal.Length > 0) ? evVal : this.LocText("BtnEvents", "Events");
            var btnEv = new Button();
            btnEv.Height = 20.0f;
            btnEv.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
            btnEv.CornerRadius = new CornerRadius(10.0f);
            btnEv.BorderThickness = new Thickness(1.0f);
            btnEv.FontSize = 10.0f;
            btnEv.FontWeight = "Bold";
            btnEv.SetContent(evTxt);
            this.BindThemeBackground(btnEv, "Theme.Purple");
            this.BindThemeBorder(btnEv, "Theme.Purple");
            this.BindThemeForeground(btnEv, "Theme.TextOnAccent");
            this.MarkButtonLocalChrome(btnEv);
            btnEv.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)) +
                             self.EncodePayloadPair("propPath", "OnInteract");
                self.DispatchCommand("entity_bind_ui_event", enc);
            };

            pillRow.AddChild(btnBind);
            pillRow.AddChild(btnEv);
            col.AddChild(pillRow);
        }

        card.Child = col;
        this.ReplaceInspectorCustomHostChild(customHostId, card);
        card.RefreshDynamicResourcesRecursive();
    }

    internal bool CheckAndCacheCustomHostSig(string customHostId, string sig) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return false; }
        if (this._cachedCustomHostIds == null) { this._cachedCustomHostIds = new string[0]; }
        if (this._cachedCustomHostSigs == null) { this._cachedCustomHostSigs = new string[0]; }
        UIElement cont = this.EntityInspector.GetCustomHostContainer(customHostId);
        bool hasLiveChild = (cont is Border) && ((cont as Border).Child != null);
        int foundIdx = -1;
        for (int i = 0; i < this._cachedCustomHostIds.Length; i += 1) {
            if (this._cachedCustomHostIds[i] == customHostId) {
                if (this._cachedCustomHostSigs[i] == sig && hasLiveChild) {
                    return true;
                }
                foundIdx = i;
                break;
            }
        }
        if (foundIdx >= 0) {
            this._cachedCustomHostSigs[foundIdx] = sig;
        } else {
            this._cachedCustomHostIds.Push(customHostId);
            this._cachedCustomHostSigs.Push(sig);
        }
        return false;
    }

    public void HostSetInspectorSpringPreview(string customHostId, float stiff, float damp, float mass, string samplesCsv) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        string sig = this._activeThemeId + "|" + EditorMath.IntToStr(EditorMath.RoundToInt(stiff * 100.0f))
            + "|" + this.FormatFixed2(damp) + "|" + this.FormatFixed2(mass) + "|" + (samplesCsv == null ? "" : samplesCsv);
        if (this.CheckAndCacheCustomHostSig(customHostId, sig)) {
            return;
        }
        var self = this;
        var vals = new float[0];
        if (samplesCsv != null && samplesCsv.Length > 0) {
            string[] toks = samplesCsv.Split(",");
            for (int i = 0; i < toks.Length; i += 1) {
                vals.Push(ParseUtil.ParseFloat(toks[i], 1.0f));
            }
        }
        var card = new Border();
        card.Padding = new Thickness(6.0f);
        card.CornerRadius = new CornerRadius(4.0f);
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card, "Theme.BgPanel");
        this.BindThemeBorder(card, "Theme.Border");

        var stack = new StackPanel();
        stack.Orientation = Orientation.Vertical;
        stack.Spacing = 3.0f;
        var cap = new TextBlock("Spring Curve  k=" + EditorMath.IntToStr(EditorMath.RoundToInt(stiff)) +
                                "  c=" + this.FormatFixed2(damp) + "  m=" + this.FormatFixed2(mass));
        cap.FontSize = 9.5f;
        this.BindThemeForeground(cap, "Theme.TextSecondary");

        var waveCanvas = new CustomDrawElement((DrawingContext dc) => {
            float w = 220.0f;
            float h = 44.0f;
            float baseLineY = h * 0.35f;
            float startY = h - 6.0f;
            uint baseRgba = self.ThemeRgba("Theme.Border", 200u);
            dc.DrawLine(2.0f, baseLineY, w - 2.0f, baseLineY, baseRgba, 1.0f);
            uint waveRgba = self.ThemeRgba("Theme.AccentHover", 255u);
            if (vals.Length >= 2) {
                for (int i = 1; i < vals.Length; i += 1) {
                    float x0 = 4.0f + ((float)(i - 1) / (float)(vals.Length - 1)) * (w - 8.0f);
                    float x1 = 4.0f + ((float)i / (float)(vals.Length - 1)) * (w - 8.0f);
                    float y0 = startY + (baseLineY - startY) * vals[i - 1];
                    float y1 = startY + (baseLineY - startY) * vals[i];
                    y0 = Math.Clampf(y0, 2.0f, h - 2.0f);
                    y1 = Math.Clampf(y1, 2.0f, h - 2.0f);
                    dc.DrawLine(x0, y0, x1, y1, waveRgba, 2.4f);
                }
            }
        });
        waveCanvas.Height = 46.0f;
        waveCanvas.FlowDirection = "LeftToRight";
        stack.AddChild(cap);
        stack.AddChild(waveCanvas);
        card.Child = stack;
        this.ReplaceInspectorCustomHostChild(customHostId, card);
        card.RefreshDynamicResourcesRecursive();
    }

    public void HostSetMotionInputBindingCard(string customHostId, int inputIndex, string inputName, string bindExpr, string evExpr) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        string evLblCheck = (evExpr != null && evExpr.Length > 0) ? evExpr : this.LocText("BtnEvents", "Events");
        string sig = this._activeThemeId + "|" + EditorMath.IntToStr(inputIndex) + "|"
            + (inputName == null ? "" : inputName) + "|"
            + (bindExpr == null ? "" : bindExpr) + "|" + evLblCheck;
        if (this.CheckAndCacheCustomHostSig(customHostId, sig)) {
            return;
        }
        var self = this;
        int capIdx = inputIndex;
        string capName = inputName == null ? "Input" : inputName;
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 6.0f;
        row.Margin = new Thickness(0.0f, 1.0f, 0.0f, 2.0f);

        string bindLbl = (bindExpr != null && bindExpr.Length > 0) ? bindExpr : "{Bind ...}";
        var btnBind = new Button();
        btnBind.Height = 19.0f;
        btnBind.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        btnBind.CornerRadius = new CornerRadius(9.0f);
        btnBind.BorderThickness = new Thickness(1.0f);
        btnBind.FontSize = 9.5f;
        btnBind.FontWeight = "Bold";
        btnBind.SetContent(bindLbl);
        this.BindThemeBackground(btnBind, "Theme.AccentHover");
        this.BindThemeBorder(btnBind, "Theme.BorderFocus");
        this.BindThemeForeground(btnBind, "Theme.TextOnAccent");
        this.MarkButtonLocalChrome(btnBind);
        btnBind.Click += (object s, RoutedEventArgs e) => {
            self.OpenCustomBindingBuilderPopup(btnBind, "motion_input", capIdx, capName, bindExpr == null ? "" : bindExpr);
        };

        string evLbl = (evExpr != null && evExpr.Length > 0) ? evExpr : this.LocText("BtnEvents", "Events");
        var btnEv = new Button();
        btnEv.Height = 19.0f;
        btnEv.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        btnEv.CornerRadius = new CornerRadius(9.0f);
        btnEv.BorderThickness = new Thickness(1.0f);
        btnEv.FontSize = 9.5f;
        btnEv.FontWeight = "Bold";
        btnEv.SetContent(evLbl);
        this.BindThemeBackground(btnEv, "Theme.Purple");
        this.BindThemeBorder(btnEv, "Theme.Purple");
        this.BindThemeForeground(btnEv, "Theme.TextOnAccent");
        this.MarkButtonLocalChrome(btnEv);
        btnEv.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("propPath", "MotionEvent");
            self.DispatchCommand("motion_bind_event", enc);
        };

        row.AddChild(btnBind);
        row.AddChild(btnEv);
        this.ReplaceInspectorCustomHostChild(customHostId, row);
        row.RefreshDynamicResourcesRecursive();
    }

    public void HostClearInspectorCustomHosts() {
        if (this.EntityInspector != null && this._cachedCustomHostIds != null) {
            for (int i = 0; i < this._cachedCustomHostIds.Length; i += 1) {
                string cid = this._cachedCustomHostIds[i];
                UIElement cont = this.EntityInspector.GetCustomHostContainer(cid);
                UIElement oldCh = (cont is Border) ? ((cont as Border).Child as UIElement) : null;
                this.EntityInspector.SetCustomHostContent(cid, null);
                if (oldCh != null) { oldCh.DisposeSubtree(); }
            }
        }
        this._cachedCustomHostIds = new string[0];
        this._cachedCustomHostSigs = new string[0];
    }

    public void HostSetInspectorCustomHostXaml(string customHostId, string xamlText, string title, string subtitle, string badge) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        if (xamlText == null || xamlText.Length == 0 || !xamlText.StartsWith("<")) {
            this.HostSetInspectorCustomHostSummary(customHostId, title, subtitle, badge);
            return;
        }
        string sig = "xaml|" + xamlText;
        int foundIdx = -1;
        for (int i = 0; i < this._cachedCustomHostIds.Length; i += 1) {
            if (this._cachedCustomHostIds[i] == customHostId) {
                if (this._cachedCustomHostSigs[i] == sig && this.EntityInspector.GetCustomHostContainer(customHostId) != null) {
                    return;
                }
                foundIdx = i;
                break;
            }
        }
        UIElement parsed = XamlReader.Parse(xamlText);
        if (parsed == null) {
            this.HostSetInspectorCustomHostSummary(customHostId, title, subtitle, badge);
            return;
        }
        if (foundIdx >= 0) {
            this._cachedCustomHostSigs[foundIdx] = sig;
        } else {
            this._cachedCustomHostIds.Push(customHostId);
            this._cachedCustomHostSigs.Push(sig);
        }
        var box = new Border();
        this.BindThemeBackground(box, "Theme.BgSurface");
        this.BindThemeBorder(box, "Theme.Border");
        box.BorderThickness = new Thickness(1.0f);
        box.Padding = new Thickness(4.0f);
        box.Child = parsed;
        box.RefreshDynamicResourcesRecursive();
        UIElement oldCustomHostCont = this.EntityInspector.GetCustomHostContainer(customHostId);
        UIElement oldCustomChild = (oldCustomHostCont is Border) ? ((oldCustomHostCont as Border).Child as UIElement) : null;
        this.EntityInspector.SetCustomHostContent(customHostId, box);
        if (oldCustomChild != null && !this.IsSameElement(oldCustomChild, box)) {
            oldCustomChild.DisposeSubtree();
        }
    }

    public InspectorPropertyItem HostFindInspectorItem(string propPath) {
        if (this._stagingInspector == null || propPath == null) { return null; }
        for (int i = 0; i < this._stagingInspector.Length; i += 1) {
            InspectorPropertyItem item = this._stagingInspector[i];
            if (item != null && item.PropertyPath == propPath) {
                return item;
            }
        }
        return null;
    }

    private void SetScrubberValueFast(string propPath, float val) {
        if (this.EntityInspector == null) { return; }
        UIElement ed = this.EntityInspector.GetRowEditor(propPath);
        if (ed is NumericScrubber) {
            (ed as NumericScrubber).Value = val;
        }
    }

    public void HostUpdateInspectorTransform(float px, float py, float pz, float rx, float ry, float rz, float sx, float sy, float sz) {
        if (this.EntityInspector == null) { return; }
        this.SetScrubberValueFast("Transform/Position.X", px);
        this.SetScrubberValueFast("Transform/Position.Y", py);
        this.SetScrubberValueFast("Transform/Position.Z", pz);
        this.SetScrubberValueFast("Transform/Rotation.X", rx);
        this.SetScrubberValueFast("Transform/Rotation.Y", ry);
        this.SetScrubberValueFast("Transform/Rotation.Z", rz);
        this.SetScrubberValueFast("Transform/Scale.X", sx);
        this.SetScrubberValueFast("Transform/Scale.Y", sy);
        this.SetScrubberValueFast("Transform/Scale.Z", sz);
    }

    public void HostCommitInspector() {
        this.CommitBuiltInComponentsPopupIfChanged();
        this.CommitAvailableScriptsPopupIfChanged();
        if (this.EntityInspector != null) {
            this.EntityInspector.SetProperties(this._stagingInspector);
            this.EntityInspector.Background = this.ThemeBrush("Theme.BgPanel");
            if (this._lastCommittedInspectorThemeId != this._activeThemeId) {
                this._lastCommittedInspectorThemeId = this._activeThemeId;
                this.WalkAndThemeInspectorSubtree(this.EntityInspector);
            }
        }
        this.CommitStagedSignalsIfChanged();
    }

    public void HostSetInspectorFloatItems(string cat1, string path1, string lbl1, float val1, float step1, string cat2, string path2, string lbl2, float val2, float step2, string cat3, string path3, string lbl3, float val3, float step3) {
        this.HostBeginInspector();
        if (path1 != null && path1.Length > 0) { this.HostAddInspectorFloat(cat1, path1, lbl1, val1, step1, false); }
        if (path2 != null && path2.Length > 0) { this.HostAddInspectorFloat(cat2, path2, lbl2, val2, step2, false); }
        if (path3 != null && path3.Length > 0) { this.HostAddInspectorFloat(cat3, path3, lbl3, val3, step3, false); }
        this.HostCommitInspector();
    }
}
