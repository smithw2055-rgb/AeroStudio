module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    internal Button MakeInspectorActionButton(string icon, string label, string tip, string bg, string fg, string command) {
        var button = this.MakeTinyButton(label, tip, bg, fg, command);
        this.SetInspectorActionLabel(button, icon, label, fg);
        return button;
    }

    internal void SetInspectorActionLabel(Button button, string icon, string label, string fg) {
        if (button == null) { return; }
        if (label == null || label.Length == 0) {
            this.SetPureIconButtonContent(button, icon, fg, 12.0f);
        } else {
            this.SetIconChipContent(button, icon, label, fg, fg, 11.5f);
        }
    }
    private Button _btnLockInspector;
    private TextBlock _lblInspectorSelectionInfo;
    private TextBox _txtInspectorUniqueName;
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
    internal bool _inspectorSceneScriptOnly = false;
    internal Button _btnNewSceneScript;
    internal TextBox _addComponentSearchBox;
    internal string _addComponentSearchQuery = "";
    internal bool _suppressInspHeaderEvents = false;
    internal string _inspOriginalObjectName = "";
    internal string _inspDrillDownKind = "";
    internal string _inspDrillDownPath = "";
    internal string _inspTileUri = "";
    internal int _inspTileId = 1;
    internal int _inspTileCols = 4;
    internal int _inspTileRows = 4;
    internal int _inspTileColKind = 0;
    internal float _inspTileBoxX = 0.0f;
    internal float _inspTileBoxY = 0.0f;
    internal float _inspTileBoxW = 1.0f;
    internal float _inspTileBoxH = 1.0f;
    internal int _inspTileFlags = 3;
    internal bool _inspTileDraggingBox = false;
    internal float _inspTileDragStartX = 0.0f;
    internal float _inspTileDragStartY = 0.0f;
    internal CustomDrawElement _inspTilePreviewCanvas;
    internal float[] _inspTilePolyX;
    internal float[] _inspTilePolyY;
    internal int _inspTilePolyDragIdx = -1;
    internal int _inspTilePolySelIdx = -1;
    internal int _inspTilePolyHoverIdx = -1;

    internal string BadgeTokenForInspectorKind(string kindBadge) {
        if (kindBadge == null || kindBadge.Length == 0) { return "Theme.BadgeScene"; }
        string low = kindBadge.ToLower();
        if (low.Contains("xaml") || low.Contains("worldui") || low.Contains("ui")) { return "Theme.BadgeXaml"; }
        if (low.Contains("motion") || low.Contains("amob") || low.Contains("bone") || low.Contains("vector") || low.Contains("hitbox") || low.Contains("ik")) { return "Theme.BadgeMotion"; }
        if (low.Contains("script") || low.Contains("graph") || low.Contains("rs")) { return "Theme.BadgeScript"; }
        if (low.Contains("tile")) { return "Theme.Info"; }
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

    public void HostSetInspectorUniqueName(string reference) {
        if (this._txtInspectorUniqueName == null) { return; }
        if (reference == null || reference.Length == 0) {
            this._txtInspectorUniqueName.Text = "";
            this._txtInspectorUniqueName.Visibility = Visibility.Collapsed;
            return;
        }
        this._txtInspectorUniqueName.Visibility = Visibility.Visible;
        this._txtInspectorUniqueName.Text = reference;
        this._txtInspectorUniqueName.SetToolTip(reference);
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
            this._txtInspObjectName.IsReadOnly = (safeName.Length == 0 || (cleanKind == "Scene" || cleanKind == "SceneRoot"));
            this._txtInspObjectName.PlaceholderText = this.LocText("LblNoSelection", "No Selection");
        }

        this._inspDrillDownKind = drillDownKind == null ? "" : drillDownKind;
        this._inspDrillDownPath = drillDownPath == null ? "" : drillDownPath;
        if (this._btnInspDrillDown != null) {
            bool hasDrill = this._inspDrillDownPath.Length > 0;
            this._btnInspDrillDown.Visibility = hasDrill ? Visibility.Visible : Visibility.Collapsed;
            if (hasDrill) {
                bool isAnim2d = (this._inspDrillDownKind == "anim2d" || this._inspDrillDownPath.ToLower().EndsWith(".anim2d"));
                bool isMot = (this._inspDrillDownKind == "motion" || this._inspDrillDownPath.ToLower().EndsWith(".amob"));
                string locKey = isAnim2d ? "EditAnim2dAsset" : (isMot ? "EditMotionAsset" : "EditXamlAsset");
                string fbTxt = isAnim2d
                    ? this.LocText("BtnEditAnim2d", "Edit .anim2d ↗")
                    : (isMot
                        ? this.LocText("BtnEditAmob", "Edit .amob ↗")
                        : this.LocText("BtnEditXaml", "Edit .xaml ↗"));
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
        inspHost.SetRowDefinitions("Auto,Auto,*,Auto,Auto,0,0");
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

        this._txtInspectorUniqueName = new TextBox();
        this.StyleStudioTextBox(this._txtInspectorUniqueName);
        this._txtInspectorUniqueName.IsReadOnly = true;
        this._txtInspectorUniqueName.FontSize = 10.5f;
        this._txtInspectorUniqueName.Height = 21.0f;
        this._txtInspectorUniqueName.Visibility = Visibility.Collapsed;
        idOuterCol.AddChild(this._txtInspectorUniqueName);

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

        // Row 2: PropertyGrid + Motion State Machine Inspector Host
        var inspBodyGrid = new Grid();
        UIElement.SetGridRow(inspBodyGrid, 2);

        this.EntityInspector = new PropertyGrid();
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
        inspBodyGrid.AddChild(this.EntityInspector);
        inspBodyGrid.AddChild(this.BuildMotionSmInspectorHost());
        inspHost.AddChild(inspBodyGrid);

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
        var actionsRow = new Grid();
        actionsRow.SetColumnDefinitions("*,Auto");
        actionsRow.AddChild(this._btnAddComponent);
        this._btnNewSceneScript = this.MakeInspectorActionButton("script_add",
            this.BpLoc("NewSceneScriptShort", "New Script", "新建脚本"),
            this.BpLoc("NewSceneScriptTip", "Create and attach a new scene script", "新建并挂载场景脚本"),
            "Theme.BgInput", "Theme.AccentHover", "");
        this._btnNewSceneScript.Height = 28.0f;
        this._btnNewSceneScript.Margin = new Thickness(5.0f, 0.0f, 0.0f, 0.0f);
        this._btnNewSceneScript.Visibility = Visibility.Collapsed;
        this._btnNewSceneScript.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("new_script", self.EncodePayloadPair("extra.attachToScene", "1"));
        };
        UIElement.SetGridColumn(this._btnNewSceneScript, 1);
        actionsRow.AddChild(this._btnNewSceneScript);
        this._addComponentFooterBar.Child = actionsRow;
        inspHost.AddChild(this._addComponentFooterBar);

        // Row 5-6: Shared Resizable Inspector Bottom Dock (Atlas Slices in Anim2D, Parameters in State Machine)
        this._anim2dSlicesSplitter = new Thumb();
        this._anim2dSlicesSplitter.Height = 4.0f;
        this._anim2dSlicesSplitter.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(this._anim2dSlicesSplitter, "Theme.Border");
        this._anim2dSlicesSplitter.DragDelta += (object s, DragDeltaEventArgs e) => {
            if (self._smInspParamsVisible) {
                self._smInspParamsH = Math.Clampf(self._smInspParamsH - e.VerticalChange, 120.0f, 520.0f);
            } else {
                self._anim2dInspSlicesH = Math.Clampf(self._anim2dInspSlicesH - e.VerticalChange, 130.0f, 520.0f);
            }
            self.ApplyInspectorMotionRowDefinitions();
        };
        UIElement.SetGridRow(this._anim2dSlicesSplitter, 5);
        inspHost.AddChild(this._anim2dSlicesSplitter);

        var bottomDockHost = new Grid();
        UIElement.SetGridRow(bottomDockHost, 6);
        bottomDockHost.AddChild(this.BuildAnim2dInspectorSlicesHost());
        bottomDockHost.AddChild(this.BuildMotionSmParamsInspectorHost());
        inspHost.AddChild(bottomDockHost);

        // Non-visual compatibility button & popup for legacy script attach callers
        this._btnAttachScript = this.MakeInspectorActionButton("script","Script", "Attach / Detach RealScript Component", "Theme.BgInput", "Theme.TextSecondary", "");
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
        if (this._inspectorSceneScriptOnly && e.PropertyPath.EndsWith("/__SceneBindingEnabled")) {
            // Checkboxes are one-click changes and may only emit PropertyEdited.
            if (e.Phase != EditLifecyclePhase.Begin && e.Phase != EditLifecyclePhase.Cancel) {
                this.DispatchCommand("commit_prop", this.EncodeInspectorValuePayload(e));
            }
            return;
        }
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

    internal void RefreshInspectorAddButtonLabel() {
        if (this._btnAddComponent == null) { return; }
        string label = this._inspectorSceneScriptOnly
            ? this.BpLoc("AttachSceneScriptAction", "Attach Script", "挂载脚本")
            : this.LocText("BtnAddComponent", "Add Component");
        if (label.StartsWith("+")) { label = label.Substring(1).Trim(); }
        this.SetIconChipContent(this._btnAddComponent, this._inspectorSceneScriptOnly ? "script" : "add",
            label, "Theme.AccentHover", "Theme.TextPrimary", 12.0f);
        if (this._addComponentSearchBox != null) {
            this._addComponentSearchBox.PlaceholderText = this._inspectorSceneScriptOnly
                ? this.BpLoc("SceneScriptSearchPlaceholder", "Search RealScript classes...", "搜索 RealScript 类...")
                : this.LocText("AddComponentSearch", "Search components & .rs scripts...");
        }
        this._btnAddComponent.SetToolTip(this._inspectorSceneScriptOnly
            ? label : this.LocText("TipAddComponent", "Add or Remove Built-In Engine Components"));
        if (this._btnNewSceneScript != null) {
            this.SetInspectorActionLabel(this._btnNewSceneScript, "script_add",
                this.BpLoc("NewSceneScriptShort", "New Script", "新建脚本"), "Theme.AccentHover");
            this._btnNewSceneScript.SetToolTip(
                this.BpLoc("NewSceneScriptTip", "Create and attach a new scene script", "新建并挂载场景脚本"));
        }
    }

    public void HostSetInspectorTargetHeader(string targetKind, string badgeText, bool showEntityActions) {
        bool sceneScriptOnly = targetKind == "Scene" || targetKind == "SceneRoot";
        if (this._inspectorSceneScriptOnly != sceneScriptOnly) {
            this._inspectorSceneScriptOnly = sceneScriptOnly;
            this.RefreshInspectorAddButtonLabel();
        }
        if (this._addComponentFooterBar != null) {
            this._addComponentFooterBar.Visibility = (showEntityActions && (!sceneScriptOnly || this._capScript)) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAddComponent != null) {
            this._btnAddComponent.Visibility = showEntityActions ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnNewSceneScript != null) {
            this._btnNewSceneScript.Visibility = (showEntityActions && sceneScriptOnly && this._capScript)
                ? Visibility.Visible : Visibility.Collapsed;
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
            this.HostSetInspectorUniqueName("");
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
        this.HostAddBuiltInComponent("Sprite2D", hasSprite);
        this.HostAddBuiltInComponent("Tilemap2D", hasTilemap);
        this.HostAddBuiltInComponent("CameraComponent", hasCam);
        this.HostAddBuiltInComponent("DirectionalLight3D", hasLight);
        this.HostAddBuiltInComponent("Collision2D", hasCol2D);
        this.HostAddBuiltInComponent("Socket2D", false);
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
                string lblTxt = compName + (present ? " (Remove)" : "");
                this.SetIconChipContent(btn, present ? "remove" : icName, lblTxt, present ? "Theme.Danger" : "Theme.AccentHover", present ? "Theme.Danger" : "Theme.TextPrimary", 11.5f);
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
                    string sLbl = scrType + (attached ? " (Detach)" : "");
                    this.SetIconChipContent(sBtn, attached ? "remove" : "script_rs", sLbl, attached ? "Theme.Danger" : "Theme.Success", attached ? "Theme.Danger" : "Theme.TextPrimary", 11.5f);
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
                bool forScene = this._inspectorSceneScriptOnly;
                string label = forScene
                    ? this.BpLoc("CreateAttachSceneScript", "New & Attach Script…", "新建并挂载脚本…")
                    : this.LocText("MenuCreateScript", "Create New Script (.rs)");
                this.SetIconChipContent(newScrBtn, "script_add", label, "Theme.AccentHover", "Theme.AccentHover", 11.5f);
                newScrBtn.Click += (object s, RoutedEventArgs e) => {
                    if (self.AddComponentPopup != null) { self.AddComponentPopup.IsOpen = false; }
                    self.DispatchCommand("new_script", forScene ? self.EncodePayloadPair("extra.attachToScene", "1") : "");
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
            this.SetInspectorActionLabel(btn, attached ? "remove" : "script_add",
                (attached ? "Detach " : "Attach ") + scrType, "Theme.TextPrimary");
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
            this.SetInspectorActionLabel(btnConnect, "connect", "Connect", "Theme.TextOnAccent");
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

    public void HostSetInspectorEditScriptAction(string customHostId, string command, string arg) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        if (this.HasCustomHostContent(customHostId)) { return; }
        var self = this;
        string label = this.BpLoc("EditBoundScript", "Edit Script", "编辑脚本");
        var button = this.MakeTinyButton(label, label, "Theme.BgInput", "Theme.TextPrimary", "");
        button.Height = 24.0f;
        button.HorizontalAlignment = HorizontalAlignment.Left;
        this.SetIconChipContent(button, "script", label, "Theme.AccentHover", "Theme.TextPrimary", 11.0f);
        button.Click += (object s, RoutedEventArgs e) => {
            string payload = command == "inspector_card_action"
                ? self.EncodePayloadPair("componentName", arg) + self.EncodePayloadPair("textPayload", "EditScript")
                : "";
            self.DispatchCommand(command, payload);
        };
        this.ReplaceInspectorCustomHostChild(customHostId, button);
    }

    public bool HasCustomHostContent(string customHostId) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return false; }
        UIElement cont = this.EntityInspector.GetCustomHostContainer(customHostId);
        if (!(cont is Border)) { return false; }
        Border b = cont as Border;
        return b.Child != null;
    }

    public float GetCustomHostActualWidth(string customHostId) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return 0.0f; }
        UIElement cont = this.EntityInspector.GetCustomHostContainer(customHostId);
        return (cont is UIElement) ? (cont as UIElement).ActualWidth : 0.0f;
    }

    public float GetCustomHostActualHeight(string customHostId) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return 0.0f; }
        UIElement cont = this.EntityInspector.GetCustomHostContainer(customHostId);
        return (cont is UIElement) ? (cont as UIElement).ActualHeight : 0.0f;
    }

    public void HostSetEntityUiHostCard(string customHostId, int entityId, string cardId, string primaryVal, string secVal, string evVal) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        var self = this;
        int capEid = entityId;
        var card = new Border();
        card.Padding = new Thickness(6.0f);
        card.CornerRadius = new CornerRadius(5.0f);
        bool isUiMount = (cardId == "UiDocumentMount");
        bool isAnim2dCard = (cardId == "Animator2D");
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, isUiMount ? "Theme.Info" : "Theme.Purple");

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 5.0f;

        var topRow = new WrapPanel();
        topRow.Orientation = Orientation.Horizontal;
        topRow.Spacing = 6.0f;
        var badge = new TextBlock(isUiMount ? "<WorldUI>" : (isAnim2dCard ? "<Animator2D>" : "<MotionComponent>"));
        badge.FontSize = 11.0f;
        badge.FontWeight = "Bold";
        badge.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        badge.VerticalAlignment = VerticalAlignment.Center;
        badge.Margin = new Thickness(0.0f, 3.0f, 0.0f, 3.0f);
        this.BindThemeForeground(badge, isUiMount ? "Theme.Info" : "Theme.Purple");

        var btnEdit = this.MakeTinyButton(
            isUiMount
                ? this.LocText("BtnEditXaml", "Edit .xaml ↗")
                : (isAnim2dCard ? this.LocText("BtnEditAnim2d", "Edit .anim2d ↗") : this.LocText("BtnEditAmob", "Edit .amob ↗")),
            "Drill Down In-Place to Asset", "Theme.Accent", "Theme.TextOnAccent", "");
        btnEdit.Height = 22.0f;
        btnEdit.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this.SetDualIconButtonContent(
            btnEdit,
            "external_edit",
            isUiMount ? "EditXamlAsset" : (isAnim2dCard ? "EditAnim2dAsset" : "EditMotionAsset"),
            isUiMount
                ? this.LocText("BtnEditXaml", "Edit .xaml ↗")
                : (isAnim2dCard ? this.LocText("BtnEditAnim2d", "Edit .anim2d ↗") : this.LocText("BtnEditAmob", "Edit .amob ↗")),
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
            this.SetInspectorActionLabel(btnBind, "connect", bindTxt, "Theme.TextOnAccent");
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
            this.SetInspectorActionLabel(btnEv, "bolt", evTxt, "Theme.TextOnAccent");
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

    internal float SnapTileBoxNorm(float v, bool fine) {
        float step = fine ? 0.02f : 0.125f;
        float snapped = EditorMath.Floorf(v / step + 0.5f) * step;
        return Math.Clampf(snapped, 0.0f, 1.0f);
    }

    internal int FindTilePolyVertexHit(float nx, float ny, float tol) {
        if (this._inspTilePolyX == null || this._inspTilePolyY == null) { return -1; }
        int n = EditorMath.Mini(this._inspTilePolyX.Length, this._inspTilePolyY.Length);
        int best = -1;
        float bestD2 = tol * tol;
        for (int i = 0; i < n; i += 1) {
            float dx = nx - this._inspTilePolyX[i];
            float dy = ny - this._inspTilePolyY[i];
            float d2 = dx * dx + dy * dy;
            if (d2 <= bestD2) {
                bestD2 = d2;
                best = i;
            }
        }
        return best;
    }

    internal int FindTilePolyEdgeHit(float nx, float ny, float maxDist, bool findNearestAny) {
        if (this._inspTilePolyX == null || this._inspTilePolyY == null) { return -1; }
        int n = EditorMath.Mini(this._inspTilePolyX.Length, this._inspTilePolyY.Length);
        if (n < 2) { return -1; }
        int best = -1;
        float bestD2 = findNearestAny ? 9999.0f : (maxDist * maxDist);
        for (int i = 0; i < n; i += 1) {
            int j = (i + 1) % n;
            float ax = this._inspTilePolyX[i];
            float ay = this._inspTilePolyY[i];
            float bx = this._inspTilePolyX[j];
            float by = this._inspTilePolyY[j];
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

    internal void InsertTilePolyVertexAfter(int afterIdx, float nx, float ny) {
        if (this._inspTilePolyX == null) { this._inspTilePolyX = new float[0]; }
        if (this._inspTilePolyY == null) { this._inspTilePolyY = new float[0]; }
        int n = EditorMath.Mini(this._inspTilePolyX.Length, this._inspTilePolyY.Length);
        int insAt = EditorMath.Clampi(afterIdx + 1, 0, n);
        float[] nxArr = new float[n + 1];
        float[] nyArr = new float[n + 1];
        for (int i = 0; i < insAt; i += 1) {
            nxArr[i] = this._inspTilePolyX[i];
            nyArr[i] = this._inspTilePolyY[i];
        }
        nxArr[insAt] = Math.Clampf(nx, 0.0f, 1.0f);
        nyArr[insAt] = Math.Clampf(ny, 0.0f, 1.0f);
        for (int i = insAt; i < n; i += 1) {
            nxArr[i + 1] = this._inspTilePolyX[i];
            nyArr[i + 1] = this._inspTilePolyY[i];
        }
        this._inspTilePolyX = nxArr;
        this._inspTilePolyY = nyArr;
        this._inspTilePolySelIdx = insAt;
    }

    internal bool RemoveTilePolyVertexAt(int idx) {
        if (this._inspTilePolyX == null || this._inspTilePolyY == null) { return false; }
        int n = EditorMath.Mini(this._inspTilePolyX.Length, this._inspTilePolyY.Length);
        if (n <= 3 || idx < 0 || idx >= n) { return false; }
        float[] nxArr = new float[n - 1];
        float[] nyArr = new float[n - 1];
        int k = 0;
        for (int i = 0; i < n; i += 1) {
            if (i == idx) { continue; }
            nxArr[k] = this._inspTilePolyX[i];
            nyArr[k] = this._inspTilePolyY[i];
            k += 1;
        }
        this._inspTilePolyX = nxArr;
        this._inspTilePolyY = nyArr;
        if (this._inspTilePolySelIdx >= n - 1) { this._inspTilePolySelIdx = n - 2; }
        if (this._inspTilePolyHoverIdx == idx) { this._inspTilePolyHoverIdx = -1; }
        return true;
    }

    internal void CommitInspectedTilePolygon() {
        if (this._inspTilePolyX == null || this._inspTilePolyY == null) { return; }
        int n = EditorMath.Mini(this._inspTilePolyX.Length, this._inspTilePolyY.Length);
        if (n < 3) { return; }
        string csv = "";
        for (int i = 0; i < n; i += 1) {
            if (i > 0) { csv = csv + ","; }
            csv = csv + this.FloatToStr(Math.Clampf(this._inspTilePolyX[i], 0.0f, 1.0f)) + "," +
                        this.FloatToStr(Math.Clampf(this._inspTilePolyY[i], 0.0f, 1.0f));
        }
        string enc = this.EncodePayloadPair("propPath", "Tile/Polygon") +
                     this.EncodePayloadPair("textPayload", csv);
        this.DispatchCommand("tilemap_tile_set_prop", enc);
    }

    internal void RenderTileInspectorPreviewCanvas(DrawingContext dc) {
        if (dc == null) { return; }
        float sz = 144.0f;
        uint bg = this.ThemeRgba("Theme.BgCanvas", 255u);
        uint grid = this.ThemeRgba("Theme.BorderSubtle", 120u);
        uint outer = this.ThemeRgba("Theme.BorderStrong", 220u);
        dc.FillRect(0.0f, 0.0f, sz, sz, bg, -1);

        if (this._inspTileUri != null && this._inspTileUri.Length > 0) {
            int cols = this._inspTileCols > 0 ? this._inspTileCols : 4;
            int rows = this._inspTileRows > 0 ? this._inspTileRows : 4;
            int zIdx = EditorMath.Maxi(0, this._inspTileId - 1);
            int tc = zIdx % cols;
            int tr = (zIdx / cols) % rows;
            float atlasW = (float)cols * sz;
            float atlasH = (float)rows * sz;
            dc.PushClip(0.0f, 0.0f, sz, sz);
            dc.DrawImage(this._inspTileUri, 0.0f - (float)tc * sz, 0.0f - (float)tr * sz, atlasW, atlasH, 4294967295u);
            dc.PopClip();
        }

        // 4x4 subgrid guides
        for (int gi = 1; gi < 4; gi += 1) {
            float g = (float)gi * (sz * 0.25f);
            dc.DrawLine(g, 0.0f, g, sz, grid, 1.0f);
            dc.DrawLine(0.0f, g, sz, g, grid, 1.0f);
        }
        dc.StrokeRect(0.5f, 0.5f, sz - 1.0f, sz - 1.0f, outer, 1.0f);

        int ck = this._inspTileColKind;
        bool ow = ((this._inspTileFlags / 64) % 2) != 0;
        uint colFill = this.ThemeRgba(ow ? "Theme.Warning" : "Theme.Info", 75u);
        uint colStroke = this.ThemeRgba(ow ? "Theme.Warning" : "Theme.Info", 240u);
        if (ck == 1) {
            uint mut = this.ThemeRgba("Theme.TextMuted", 160u);
            dc.DrawLine(14.0f, 14.0f, sz - 14.0f, sz - 14.0f, mut, 1.5f);
            dc.DrawLine(sz - 14.0f, 14.0f, 14.0f, sz - 14.0f, mut, 1.5f);
        } else if (ck == 2) {
            dc.FillRect(1.0f, 1.0f, sz - 2.0f, sz - 2.0f, colFill, -1);
            dc.StrokeRect(1.5f, 1.5f, sz - 3.0f, sz - 3.0f, colStroke, 2.0f);
        } else if (ck == 3) {
            float bx = Math.Clampf(this._inspTileBoxX, 0.0f, 0.95f);
            float by = Math.Clampf(this._inspTileBoxY, 0.0f, 0.95f);
            float bw = Math.Clampf(this._inspTileBoxW, 0.05f, 1.0f - bx);
            float bh = Math.Clampf(this._inspTileBoxH, 0.05f, 1.0f - by);
            float rx = bx * sz;
            float ry = (1.0f - by - bh) * sz;
            float rw = bw * sz;
            float rh = bh * sz;
            dc.FillRect(rx, ry, rw, rh, colFill, -1);
            dc.StrokeRect(rx, ry, rw, rh, colStroke, 2.0f);
            dc.FillRect(rx - 3.0f, ry - 3.0f, 6.0f, 6.0f, colStroke, -1);
            dc.FillRect(rx + rw - 3.0f, ry + rh - 3.0f, 6.0f, 6.0f, colStroke, -1);
        } else if (ck == 4) {
            dc.DrawLine(2.0f, sz - 2.0f, sz - 2.0f, sz - 2.0f, colStroke, 2.2f);
            dc.DrawLine(sz - 2.0f, sz - 2.0f, sz - 2.0f, 2.0f, colStroke, 2.2f);
            dc.DrawLine(sz - 2.0f, 2.0f, 2.0f, sz - 2.0f, colStroke, 2.2f);
        } else if (ck == 5) {
            dc.DrawLine(2.0f, sz - 2.0f, sz - 2.0f, sz - 2.0f, colStroke, 2.2f);
            dc.DrawLine(2.0f, 2.0f, 2.0f, sz - 2.0f, colStroke, 2.2f);
            dc.DrawLine(2.0f, 2.0f, sz - 2.0f, sz - 2.0f, colStroke, 2.2f);
        } else if (ck == 6) {
            int pn = (this._inspTilePolyX != null && this._inspTilePolyY != null)
                ? EditorMath.Mini(this._inspTilePolyX.Length, this._inspTilePolyY.Length)
                : 0;
            if (pn >= 3) {
                uint midCol = this.ThemeRgba("Theme.TextMuted", 150u);
                uint selCol = this.ThemeRgba("Theme.Warning", 255u);
                uint whiteCol = this.ThemeRgba("Theme.TextOnAccent", 255u);
                for (int pi = 0; pi < pn; pi += 1) {
                    int pj = (pi + 1) % pn;
                    float x0 = this._inspTilePolyX[pi] * sz;
                    float y0 = (1.0f - this._inspTilePolyY[pi]) * sz;
                    float x1 = this._inspTilePolyX[pj] * sz;
                    float y1 = (1.0f - this._inspTilePolyY[pj]) * sz;
                    dc.DrawLine(x0, y0, x1, y1, colStroke, 2.0f);
                    float mx = (x0 + x1) * 0.5f;
                    float my = (y0 + y1) * 0.5f;
                    dc.FillEllipse(mx, my, 2.0f, 2.0f, midCol);
                }
                for (int pi = 0; pi < pn; pi += 1) {
                    float vx = this._inspTilePolyX[pi] * sz;
                    float vy = (1.0f - this._inspTilePolyY[pi]) * sz;
                    bool isAct = (pi == this._inspTilePolyDragIdx || pi == this._inspTilePolyHoverIdx || pi == this._inspTilePolySelIdx);
                    float r = isAct ? 4.8f : 3.8f;
                    dc.FillEllipse(vx, vy, r, r, isAct ? selCol : colStroke);
                    dc.FillEllipse(vx, vy, 1.6f, 1.6f, whiteCol);
                }
            }
        } else if (ck == 0) {
            dc.StrokeRect(4.0f, 4.0f, sz - 8.0f, sz - 8.0f, this.ThemeRgba("Theme.TextMuted", 110u), 1.0f);
        }
    }

    public void HostSetTileInspectorCard(
        string customHostId,
        string backEntityName,
        string tilesetUri,
        int tileId,
        int selCount,
        int cols,
        int rows,
        int cellPxW,
        int cellPxH,
        int colKind,
        float boxX,
        float boxY,
        float boxW,
        float boxH,
        int flagsMask,
        float moveCost,
        string terrainTag,
        string tileName,
        string polyCsv) {
        if (this.EntityInspector == null || customHostId == null || customHostId.Length == 0) { return; }
        this._inspTileUri = tilesetUri == null ? "" : tilesetUri;
        this._inspTileId = tileId > 0 ? tileId : 1;
        this._inspTileCols = cols > 0 ? cols : 4;
        this._inspTileRows = rows > 0 ? rows : 4;
        this._inspTileColKind = colKind;
        this._inspTileBoxX = boxX;
        this._inspTileBoxY = boxY;
        this._inspTileBoxW = boxW;
        this._inspTileBoxH = boxH;
        this._inspTileFlags = flagsMask;
        this._inspTileDraggingBox = false;
        this._inspTilePolyDragIdx = -1;
        this._inspTilePolyHoverIdx = -1;

        var pxList = new float[0];
        var pyList = new float[0];
        if (polyCsv != null && polyCsv.Length > 0) {
            string[] toks = polyCsv.Split(",");
            for (int i = 0; i + 1 < toks.Length; i += 2) {
                pxList.Push(Math.Clampf(ParseUtil.ParseFloat(toks[i], 0.5f), 0.0f, 1.0f));
                pyList.Push(Math.Clampf(ParseUtil.ParseFloat(toks[i + 1], 0.5f), 0.0f, 1.0f));
            }
        }
        if (pxList.Length < 3) {
            pxList = new float[0];
            pyList = new float[0];
            pxList.Push(0.125f); pyList.Push(0.125f);
            pxList.Push(0.875f); pyList.Push(0.125f);
            pxList.Push(0.875f); pyList.Push(0.875f);
            pxList.Push(0.125f); pyList.Push(0.875f);
        }
        this._inspTilePolyX = pxList;
        this._inspTilePolyY = pyList;
        if (this._inspTilePolySelIdx >= pxList.Length) { this._inspTilePolySelIdx = pxList.Length - 1; }

        var self = this;
        var card = new Border();
        card.Padding = new Thickness(6.0f);
        card.CornerRadius = new CornerRadius(5.0f);
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.Info");

        var rootCol = new StackPanel();
        rootCol.Orientation = Orientation.Vertical;
        rootCol.Spacing = 6.0f;

        // Back-to-Entity breadcrumb + tile badge stacked cleanly
        var hdrRow = new WrapPanel();
        hdrRow.Orientation = Orientation.Horizontal;
        hdrRow.Spacing = 6.0f;
        var btnBack = this.MakeInspectorActionButton("chevron_left",
            "← " + (backEntityName != null && backEntityName.Length > 0 ? backEntityName : "Entity"),
            "Return Inspector to Entity Properties",
            "Theme.BgInput", "Theme.AccentHover", "tilemap_inspect_back");
        btnBack.Height = 21.0f;
        btnBack.HorizontalAlignment = HorizontalAlignment.Left;
        btnBack.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        hdrRow.AddChild(btnBack);

        string badgeTxt = selCount > 1
            ? (EditorMath.IntToStr(selCount) + " tiles · #" + EditorMath.IntToStr(this._inspTileId) + ".. (" + EditorMath.IntToStr(cellPxW) + "×" + EditorMath.IntToStr(cellPxH) + "px)")
            : ("Tile #" + EditorMath.IntToStr(this._inspTileId) + " · " + EditorMath.IntToStr(cellPxW) + "×" + EditorMath.IntToStr(cellPxH) + "px");
        var lblTileMeta = new TextBlock(badgeTxt);
        lblTileMeta.FontSize = 10.5f;
        lblTileMeta.FontWeight = "Bold";
        lblTileMeta.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lblTileMeta, "Theme.TextSecondary");
        hdrRow.AddChild(lblTileMeta);
        rootCol.AddChild(hdrRow);

        var previewBorder = new Border();
        previewBorder.Width = 148.0f;
        previewBorder.Height = 148.0f;
        previewBorder.HorizontalAlignment = HorizontalAlignment.Center;
        previewBorder.Padding = new Thickness(1.0f);
        previewBorder.CornerRadius = new CornerRadius(4.0f);
        previewBorder.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(previewBorder, "Theme.BorderStrong");
        this.BindThemeBackground(previewBorder, "Theme.BgCanvas");

        this._inspTilePreviewCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderTileInspectorPreviewCanvas(dc);
        });
        this._inspTilePreviewCanvas.Width = 144.0f;
        this._inspTilePreviewCanvas.Height = 144.0f;
        this._inspTilePreviewCanvas.FlowDirection = "LeftToRight";
        this._inspTilePreviewCanvas.SetToolTip(colKind == 6
            ? this.LocText("TipTilePolyCanvas", "LMB: Drag vertex or click edge to add · RMB: Delete vertex · Shift: Fine snap")
            : this.LocText("TipTileColCanvas", "Drag inside preview to define custom Collision Box (Hold Shift for fine snap)"));
        this._inspTilePreviewCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._inspTilePreviewCanvas == null || !ParseUtil.IsValidHandle(self._inspTilePreviewCanvas.__nativeHandle)) { return; }
            float lx = Visual_ScreenToLocal(self._inspTilePreviewCanvas.__nativeHandle, e.X, e.Y, 0);
            float ly = Visual_ScreenToLocal(self._inspTilePreviewCanvas.__nativeHandle, e.X, e.Y, 1);
            bool fine = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
            float rawNx = Math.Clampf(lx / 144.0f, 0.0f, 1.0f);
            float rawNy = Math.Clampf(1.0f - (ly / 144.0f), 0.0f, 1.0f);
            float nx = self.SnapTileBoxNorm(rawNx, fine);
            float ny = self.SnapTileBoxNorm(rawNy, fine);
            if (self._inspTileColKind == 6) {
                int vHit = self.FindTilePolyVertexHit(rawNx, rawNy, 0.08f);
                if (vHit >= 0) {
                    self._inspTilePolyDragIdx = vHit;
                    self._inspTilePolySelIdx = vHit;
                } else {
                    int eHit = self.FindTilePolyEdgeHit(rawNx, rawNy, 0.08f, false);
                    if (eHit < 0) {
                        eHit = self.FindTilePolyEdgeHit(rawNx, rawNy, 1.0f, true);
                    }
                    if (eHit >= 0) {
                        self.InsertTilePolyVertexAfter(eHit, nx, ny);
                        self._inspTilePolyDragIdx = eHit + 1;
                    } else {
                        int curN = self._inspTilePolyX != null ? self._inspTilePolyX.Length : 0;
                        self.InsertTilePolyVertexAfter(curN - 1, nx, ny);
                        self._inspTilePolyDragIdx = curN;
                    }
                }
                self._inspTilePreviewCanvas.CaptureMouse();
                self._inspTilePreviewCanvas.InvalidateDraw();
                e.Handled = true;
                return;
            }
            self._inspTileDraggingBox = true;
            self._inspTileDragStartX = nx;
            self._inspTileDragStartY = ny;
            self._inspTileColKind = 3;
            self._inspTileBoxX = Math.Clampf(nx, 0.0f, 0.875f);
            self._inspTileBoxY = Math.Clampf(ny, 0.0f, 0.875f);
            self._inspTileBoxW = 0.125f;
            self._inspTileBoxH = 0.125f;
            self._inspTilePreviewCanvas.CaptureMouse();
            self._inspTilePreviewCanvas.InvalidateDraw();
            e.Handled = true;
        };
        this._inspTilePreviewCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (self._inspTilePreviewCanvas == null || !ParseUtil.IsValidHandle(self._inspTilePreviewCanvas.__nativeHandle)) { return; }
            float lx = Visual_ScreenToLocal(self._inspTilePreviewCanvas.__nativeHandle, e.X, e.Y, 0);
            float ly = Visual_ScreenToLocal(self._inspTilePreviewCanvas.__nativeHandle, e.X, e.Y, 1);
            bool fine = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
            float rawNx = Math.Clampf(lx / 144.0f, 0.0f, 1.0f);
            float rawNy = Math.Clampf(1.0f - (ly / 144.0f), 0.0f, 1.0f);
            if (self._inspTileColKind == 6) {
                if (self._inspTilePolyDragIdx >= 0 && self._inspTilePolyX != null && self._inspTilePolyDragIdx < self._inspTilePolyX.Length) {
                    self._inspTilePolyX[self._inspTilePolyDragIdx] = self.SnapTileBoxNorm(rawNx, fine);
                    self._inspTilePolyY[self._inspTilePolyDragIdx] = self.SnapTileBoxNorm(rawNy, fine);
                    self._inspTilePreviewCanvas.InvalidateDraw();
                } else {
                    int hov = self.FindTilePolyVertexHit(rawNx, rawNy, 0.08f);
                    if (hov != self._inspTilePolyHoverIdx) {
                        self._inspTilePolyHoverIdx = hov;
                        self._inspTilePreviewCanvas.InvalidateDraw();
                    }
                }
                return;
            }
            if (!self._inspTileDraggingBox) { return; }
            float nx = self.SnapTileBoxNorm(rawNx, fine);
            float ny = self.SnapTileBoxNorm(rawNy, fine);
            float x0 = Math.Minf(self._inspTileDragStartX, nx);
            float x1 = Math.Maxf(self._inspTileDragStartX, nx);
            float y0 = Math.Minf(self._inspTileDragStartY, ny);
            float y1 = Math.Maxf(self._inspTileDragStartY, ny);
            self._inspTileBoxX = Math.Clampf(x0, 0.0f, 0.95f);
            self._inspTileBoxY = Math.Clampf(y0, 0.0f, 0.95f);
            self._inspTileBoxW = Math.Clampf(x1 - x0, 0.05f, 1.0f - self._inspTileBoxX);
            self._inspTileBoxH = Math.Clampf(y1 - y0, 0.05f, 1.0f - self._inspTileBoxY);
            self._inspTilePreviewCanvas.InvalidateDraw();
        };
        this._inspTilePreviewCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._inspTileColKind == 6 && self._inspTilePolyDragIdx >= 0) {
                self._inspTilePolyDragIdx = -1;
                if (self._inspTilePreviewCanvas != null) { self._inspTilePreviewCanvas.ReleaseMouseCapture(); }
                self.CommitInspectedTilePolygon();
                if (e != null) { e.Handled = true; }
                return;
            }
            if (!self._inspTileDraggingBox) { return; }
            self._inspTileDraggingBox = false;
            if (self._inspTilePreviewCanvas != null) { self._inspTilePreviewCanvas.ReleaseMouseCapture(); }
            string enc = self.EncodePayloadPair("propPath", "Tile/Box") +
                         self.EncodePayloadPair("extra.colBoxX", self.FloatToStr(self._inspTileBoxX)) +
                         self.EncodePayloadPair("extra.colBoxY", self.FloatToStr(self._inspTileBoxY)) +
                         self.EncodePayloadPair("extra.colBoxW", self.FloatToStr(self._inspTileBoxW)) +
                         self.EncodePayloadPair("extra.colBoxH", self.FloatToStr(self._inspTileBoxH));
            self.DispatchCommand("tilemap_tile_set_prop", enc);
            if (e != null) { e.Handled = true; }
        };
        this._inspTilePreviewCanvas.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._inspTileColKind != 6 || self._inspTilePreviewCanvas == null || !ParseUtil.IsValidHandle(self._inspTilePreviewCanvas.__nativeHandle)) { return; }
            float lx = Visual_ScreenToLocal(self._inspTilePreviewCanvas.__nativeHandle, e.X, e.Y, 0);
            float ly = Visual_ScreenToLocal(self._inspTilePreviewCanvas.__nativeHandle, e.X, e.Y, 1);
            float rawNx = Math.Clampf(lx / 144.0f, 0.0f, 1.0f);
            float rawNy = Math.Clampf(1.0f - (ly / 144.0f), 0.0f, 1.0f);
            int vHit = self.FindTilePolyVertexHit(rawNx, rawNy, 0.09f);
            if (vHit >= 0 && self.RemoveTilePolyVertexAt(vHit)) {
                self._inspTilePreviewCanvas.InvalidateDraw();
                self.CommitInspectedTilePolygon();
                if (e != null) { e.Handled = true; }
            }
        };
        this._inspTilePreviewCanvas.MouseLeave += (object s, MouseEventArgs e) => {
            if (self._inspTilePolyHoverIdx != -1) {
                self._inspTilePolyHoverIdx = -1;
                if (self._inspTilePreviewCanvas != null) { self._inspTilePreviewCanvas.InvalidateDraw(); }
            }
        };
        previewBorder.Child = this._inspTilePreviewCanvas;
        rootCol.AddChild(previewBorder);

        if (colKind == 6) {
            var polyBar = new WrapPanel();
            polyBar.Orientation = Orientation.Horizontal;
            polyBar.Spacing = 4.0f;
            polyBar.HorizontalAlignment = HorizontalAlignment.Center;

            var btnDelPt = this.MakeInspectorActionButton("remove",
                this.LocText("BtnPolyDelPt", "- Point"),
                "Delete selected polygon vertex (or Right-Click vertex)",
                "Theme.BgInput", "Theme.Danger", "");
            btnDelPt.Height = 19.0f;
            btnDelPt.Click += (object s, RoutedEventArgs e) => {
                int idx = self._inspTilePolySelIdx >= 0 ? self._inspTilePolySelIdx
                    : ((self._inspTilePolyX != null ? self._inspTilePolyX.Length : 0) - 1);
                if (self.RemoveTilePolyVertexAt(idx)) {
                    if (self._inspTilePreviewCanvas != null) { self._inspTilePreviewCanvas.InvalidateDraw(); }
                    self.CommitInspectedTilePolygon();
                }
            };
            polyBar.AddChild(btnDelPt);

            var btnResetPoly = this.MakeInspectorActionButton("reset",
                "",
                this.LocText("TipInspectorResetPolygon", "Reset polygon to 4-corner quad"),
                "Theme.BgInput", "Theme.TextSecondary", "");
            btnResetPoly.Height = 19.0f;
            btnResetPoly.Width = 22.0f;
            btnResetPoly.Padding = new Thickness(0.0f);
            btnResetPoly.SetResourceReference("ToolTip", "TipInspectorResetPolygon");
            btnResetPoly.Click += (object s, RoutedEventArgs e) => {
                self._inspTilePolyX = new float[0];
                self._inspTilePolyY = new float[0];
                self._inspTilePolyX.Push(0.125f); self._inspTilePolyY.Push(0.125f);
                self._inspTilePolyX.Push(0.875f); self._inspTilePolyY.Push(0.125f);
                self._inspTilePolyX.Push(0.875f); self._inspTilePolyY.Push(0.875f);
                self._inspTilePolyX.Push(0.125f); self._inspTilePolyY.Push(0.875f);
                self._inspTilePolySelIdx = 0;
                if (self._inspTilePreviewCanvas != null) { self._inspTilePreviewCanvas.InvalidateDraw(); }
                self.CommitInspectedTilePolygon();
            };
            polyBar.AddChild(btnResetPoly);
            rootCol.AddChild(polyBar);

            var polyHint = new TextBlock(this.LocText("HintPolyEdit", "LMB: Drag / Add on edge · RMB: Delete vertex"));
            polyHint.FontSize = 9.5f;
            polyHint.HorizontalAlignment = HorizontalAlignment.Center;
            this.BindThemeForeground(polyHint, "Theme.TextMuted");
            rootCol.AddChild(polyHint);
        }

        var colPickerCol = new StackPanel();
        colPickerCol.Orientation = Orientation.Vertical;
        colPickerCol.Spacing = 4.0f;

        var lblColHdr = new TextBlock(this.LocText("LblTileColShape", "Collision Shape"));
        lblColHdr.FontSize = 10.5f;
        lblColHdr.FontWeight = "SemiBold";
        this.BindThemeForeground(lblColHdr, "Theme.TextMuted");
        colPickerCol.AddChild(lblColHdr);

        var shapeWrap = new WrapPanel();
        shapeWrap.Orientation = Orientation.Horizontal;
        shapeWrap.Spacing = 3.0f;
        string[] shLabels = new string[] { "Inherit", "None", "Full", "Box", "Slope L", "Slope R", "Poly" };
        string[] shIcons = new string[] { "layers", "shape_none", "rect_fill", "shape_rect", "slope_left", "slope_right", "pen_hex" };
        for (int si = 0; si < 7; si += 1) {
            int capSi = si;
            bool act = (colKind == si);
            Button sb = this.MakeInspectorActionButton(
                shIcons[si], shLabels[si], "Set Tile Collision Shape: " + shLabels[si],
                act ? "Theme.Accent" : "Theme.BgInput",
                act ? "Theme.TextOnAccent" : "Theme.TextSecondary", "");
            sb.Height = 20.0f;
            sb.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("propPath", "Tile/CollisionShape") +
                             self.EncodePayloadPair("extra.intVal", EditorMath.IntToStr(capSi));
                self.DispatchCommand("tilemap_tile_set_prop", enc);
            };
            shapeWrap.AddChild(sb);
        }
        colPickerCol.AddChild(shapeWrap);

        var lblPreHdr = new TextBlock(this.LocText("LblTilePresets", "Quick Presets"));
        lblPreHdr.FontSize = 10.5f;
        lblPreHdr.FontWeight = "SemiBold";
        lblPreHdr.Margin = new Thickness(0.0f, 2.0f, 0.0f, 0.0f);
        this.BindThemeForeground(lblPreHdr, "Theme.TextMuted");
        colPickerCol.AddChild(lblPreHdr);

        var presetWrap = new WrapPanel();
        presetWrap.Orientation = Orientation.Horizontal;
        presetWrap.Spacing = 3.0f;
        string[] preIds = new string[] { "Ground", "Cliff", "Ramp", "Platform", "Hazard", "Reset" };
        string[] preIcons = new string[] { "tilemap", "layers", "slope_right", "rect_fill", "warning", "reset" };
        for (int pi = 0; pi < 6; pi += 1) {
            string capPre = preIds[pi];
            Button pb = this.MakeInspectorActionButton(
                preIcons[pi], capPre == "Reset" ? "" : capPre,
                capPre == "Reset" ? this.LocText("TipInspectorResetTile", "Reset Tile Preset") : ("Apply Tile Preset: " + capPre),
                "Theme.BgInput", capPre == "Reset" ? "Theme.TextMuted" : "Theme.TextSecondary", "");
            pb.Height = 19.0f;
            if (capPre == "Reset") {
                pb.Width = 22.0f;
                pb.Padding = new Thickness(0.0f);
                pb.SetResourceReference("ToolTip", "TipInspectorResetTile");
            }
            pb.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("propPath", "Tile/Preset") +
                             self.EncodePayloadPair("textPayload", capPre);
                self.DispatchCommand("tilemap_tile_set_prop", enc);
            };
            presetWrap.AddChild(pb);
        }
        colPickerCol.AddChild(presetWrap);
        rootCol.AddChild(colPickerCol);

        // Gameplay Flag Icon Pills Bar
        var flagWrap = new WrapPanel();
        flagWrap.Orientation = Orientation.Horizontal;
        flagWrap.Spacing = 4.0f;
        string[] flgProps = new string[] { "Walkable", "Buildable", "BlocksVision", "OneWay", "Hazard", "Liquid", "Ramp" };
        string[] flgLabels = new string[] { "Walk", "Build", "Vision", "1-Way", "Hazard", "Liquid", "Ramp" };
        string[] flagIcons = new string[] { "nav_agent", "build", "eye_off", "arrow_up", "warning", "liquid", "slope_right" };
        int[] flgBits = new int[] { 1, 2, 4, 64, 8, 16, 32 };
        string[] flgThemes = new string[] { "Theme.Success", "Theme.Info", "Theme.Purple", "Theme.Warning", "Theme.Danger", "Theme.Accent", "Theme.AccentHover" };
        for (int fi = 0; fi < 7; fi += 1) {
            string capProp = flgProps[fi];
            bool on = ((flagsMask / flgBits[fi]) % 2) != 0;
            Button fb = this.MakeInspectorActionButton(
                flagIcons[fi], flgLabels[fi],
                "Toggle " + capProp + (on ? " (On)" : " (Off)"),
                on ? flgThemes[fi] : "Theme.BgInput",
                on ? "Theme.TextOnAccent" : "Theme.TextMuted", "");
            fb.Height = 20.0f;
            bool nextVal = !on;
            fb.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("propPath", "Tile/" + capProp) +
                             self.EncodePayloadPair("hasBoolVal", "1") +
                             self.EncodePayloadPair("boolVal", nextVal ? "1" : "0");
                self.DispatchCommand("tilemap_tile_set_prop", enc);
            };
            flagWrap.AddChild(fb);
        }
        rootCol.AddChild(flagWrap);

        // RuleTile quick action bar inside Inspector Tile card
        var ruleRow = new WrapPanel();
        ruleRow.Orientation = Orientation.Horizontal;
        ruleRow.Spacing = 4.0f;
        var btnSaveRule = this.MakeInspectorActionButton("save",
            this.LocText("BtnSaveRuleTile", "+ Save as RuleTile"),
            this.LocText("TipSaveRuleTile", "Add RuleTile entry for this tile using its active 3x3 pattern"),
            "Theme.BgInput", "Theme.AccentHover", "");
        btnSaveRule.Height = 20.0f;
        btnSaveRule.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("propPath", "Tile/AddRule") +
                         self.EncodePayloadPair("textPayload", "0,0,0,0,1,0,0,0,0");
            self.DispatchCommand("tilemap_tile_set_prop", enc);
        };
        ruleRow.AddChild(btnSaveRule);
        rootCol.AddChild(ruleRow);

        card.Child = rootCol;
        this.ReplaceInspectorCustomHostChild(customHostId, card);
        this.EntityInspector.SetCardExpanded("Tile Definition", true);
        if (this.MainDock != null) { this.MainDock.ActivatePane("inspector"); }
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
        this.SetInspectorActionLabel(btnBind, "connect", bindLbl, "Theme.TextOnAccent");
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
        this.SetInspectorActionLabel(btnEv, "bolt", evLbl, "Theme.TextOnAccent");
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
        if (this._tmNavPolyDragIdx >= 0) { this.EndNavPolyCanvasDrag(); }
        this._tmInspectorCardMounted = false;
        if (this.EntityInspector != null) {
            UIElement tmCont = this.EntityInspector.GetCustomHostContainer("tilemap_brushes_card");
            UIElement oldTmCh = (tmCont is Border) ? ((tmCont as Border).Child as UIElement) : null;
            this.EntityInspector.SetCustomHostContent("tilemap_brushes_card", null);
            if (oldTmCh != null) { oldTmCh.DisposeSubtree(); }
        }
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
        // Drag previews set native values directly; reconcile with the next
        // authoritative snapshot even when the edit is cancelled.
        this.EntityInspector.InvalidateInspectorValues();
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
            bool hasTmCustomHost = false;
            if (this._stagingInspector != null) {
                for (int hi = 0; hi < this._stagingInspector.Length; hi += 1) {
                    InspectorPropertyItem hItem = this._stagingInspector[hi];
                    if (this._inspectorSceneScriptOnly && hItem != null &&
                        hItem.PropertyPath != null && hItem.PropertyPath.EndsWith("/__SceneBindingEnabled")) {
                        this.EntityInspector.SetCardEnabled(hItem.GroupKey, hItem.BoolValue);
                    }
                    if (hItem != null && hItem.CustomHostId == "tilemap_brushes_card") {
                        hasTmCustomHost = true;
                        break;
                    }
                }
            }
            if (!hasTmCustomHost) {
                if (this._tmNavPolyDragIdx >= 0) { this.EndNavPolyCanvasDrag(); }
                this._tmInspectorCardMounted = false;
                UIElement tmCont = this.EntityInspector.GetCustomHostContainer("tilemap_brushes_card");
                UIElement oldTmCh = (tmCont is Border) ? ((tmCont as Border).Child as UIElement) : null;
                this.EntityInspector.SetCustomHostContent("tilemap_brushes_card", null);
                if (oldTmCh != null) { oldTmCh.DisposeSubtree(); }
            }
            this.EntityInspector.SetInspectorSnapshot(this._stagingInspector);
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
