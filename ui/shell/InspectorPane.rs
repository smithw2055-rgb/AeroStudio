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
    private string _lastBuiltInCompSig = "";
    private string _lastAvailScriptsSig = "";
    private bool _lastLockStateInit = false;
    private bool _lastLockStateBool = false;
    private string _lastLockStateSummary = "";

    private Grid BuildInspectorPane() {
        var self = this;
        this._inspPathCache = new string[0];
        this._inspKindCache = new string[0];
        this._stagingSignalFulls = new string[0];
        this._stagingSignalLabels = new string[0];
        this._cachedCustomHostIds = new string[0];
        this._cachedCustomHostSigs = new string[0];

        var rootHost = new Grid();
        var inspHost = new Grid();
        inspHost.SetRowDefinitions("auto,34,*,auto,auto");
        this.EntityInspectorPanel = inspHost;

        this.PrefabActionBar = new Border();
        this.BindThemeBackground(this.PrefabActionBar, "Theme.BgHeader");
        this.BindThemeBorder(this.PrefabActionBar, "Theme.Info");
        this.PrefabActionBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.PrefabActionBar.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this.PrefabActionBar.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this.PrefabActionBar, 0);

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

        var compHeaderBorder = new Border();
        this.BindThemeBackground(compHeaderBorder, "Theme.BgHeader");
        this.BindThemeBorder(compHeaderBorder, "Theme.Border");
        compHeaderBorder.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        compHeaderBorder.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridRow(compHeaderBorder, 1);

        var compBarGrid = new Grid();
        compBarGrid.SetColumnDefinitions("*,Auto");
        compBarGrid.ColumnSpacing = 4.0f;

        var compLeft = new StackPanel();
        compLeft.Orientation = Orientation.Horizontal;
        compLeft.Spacing = 4.0f;
        compLeft.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(compLeft, 0);

        this._btnAddComponent = this.MakeTinyButton("+ Component", "Add / Remove Built-in Component", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnAddComponent, "add", "BtnAddComponent", "+ Component", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
        this._btnAttachScript = this.MakeTinyButton("+ Script", "Attach / Detach RealScript Component", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnAttachScript, "script", "BtnAttachScript", "+ Script", "Theme.Success", "Theme.TextSecondary", 11.0f);
        this._lblInspectorSelectionInfo = new TextBlock("");
        this._lblInspectorSelectionInfo.FontSize = 10.5f;
        this.BindThemeForeground(this._lblInspectorSelectionInfo, "Theme.TextMuted");
        this._lblInspectorSelectionInfo.VerticalAlignment = VerticalAlignment.Center;
        this._lblInspectorSelectionInfo.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);
        compLeft.AddChild(this._btnAddComponent);
        compLeft.AddChild(this._btnAttachScript);
        compLeft.AddChild(this._lblInspectorSelectionInfo);

        this._btnLockInspector = this.MakeIconButton("unlock", "Lock Inspector Target", "Theme.BgInput", "Theme.TextSecondary", "toggle_inspector_lock");
        this._btnLockInspector.SetResourceReference("ToolTip", "TipLockInspector");
        UIElement.SetGridColumn(this._btnLockInspector, 1);

        compBarGrid.AddChild(compLeft);
        compBarGrid.AddChild(this._btnLockInspector);
        compHeaderBorder.Child = compBarGrid;

        this.AddComponentPopup = new Popup();
        this.AddComponentPopup.PlacementTarget = this._btnAddComponent;
        this.AddComponentPopup.Placement = "Bottom";
        this.AddComponentPopup.StaysOpen = false;
        var addCompBorder = new Border();
        this.BindThemeBackground(addCompBorder, "Theme.BgSurface");
        this.BindThemeBorder(addCompBorder, "Theme.Border");
        addCompBorder.BorderThickness = new Thickness(1.0f);
        addCompBorder.CornerRadius = new CornerRadius(4.0f);
        addCompBorder.Padding = new Thickness(4.0f);
        addCompBorder.Width = 220.0f;
        this.AddComponentList = new StackPanel();
        this.AddComponentList.Orientation = Orientation.Vertical;
        this.AddComponentList.Spacing = 2.0f;
        addCompBorder.Child = this.AddComponentList;
        this.AddComponentPopup.Child = addCompBorder;

        this.AttachScriptPopup = new Popup();
        this.AttachScriptPopup.PlacementTarget = this._btnAttachScript;
        this.AttachScriptPopup.Placement = "Bottom";
        this.AttachScriptPopup.StaysOpen = false;
        var attachScrBorder = new Border();
        this.BindThemeBackground(attachScrBorder, "Theme.BgSurface");
        this.BindThemeBorder(attachScrBorder, "Theme.Border");
        attachScrBorder.BorderThickness = new Thickness(1.0f);
        attachScrBorder.CornerRadius = new CornerRadius(4.0f);
        attachScrBorder.Padding = new Thickness(4.0f);
        attachScrBorder.Width = 240.0f;
        this.AttachScriptList = new StackPanel();
        this.AttachScriptList.Orientation = Orientation.Vertical;
        this.AttachScriptList.Spacing = 2.0f;
        attachScrBorder.Child = this.AttachScriptList;
        this.AttachScriptPopup.Child = attachScrBorder;

        this._btnAddComponent.Click += (object s, RoutedEventArgs e) => {
            if (self.AddComponentPopup != null) {
                self.AddComponentPopup.IsOpen = !self.AddComponentPopup.IsOpen;
            }
        };
        this._btnAttachScript.Click += (object s, RoutedEventArgs e) => {
            if (self.AttachScriptPopup != null) {
                self.AttachScriptPopup.IsOpen = !self.AttachScriptPopup.IsOpen;
            }
        };
        inspHost.AddChild(compHeaderBorder);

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

        this.EnumPickersExpander = new Expander();
        this.EnumPickersExpander.SetHeader("Enums & Mode Pickers");
        this.EnumPickersExpander.IsExpanded = false;
        this.EnumPickersExpander.Visibility = Visibility.Collapsed;
        this.EnumPickersExpander.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        UIElement.SetGridRow(this.EnumPickersExpander, 3);
        this.EnumPickersPanel = new StackPanel();
        this.EnumPickersPanel.Orientation = Orientation.Vertical;
        this.EnumPickersPanel.Spacing = 4.0f;
        this.EnumPickersPanel.Margin = new Thickness(4.0f);
        this.EnumPickersExpander.SetContent(this.EnumPickersPanel);
        inspHost.AddChild(this.EnumPickersExpander);

        this.SignalsExpander = new Expander();
        this.SignalsExpander.SetHeader("RealScript Signals");
        this.SignalsExpander.IsExpanded = false;
        this.SignalsExpander.Visibility = Visibility.Collapsed;
        this.SignalsExpander.Margin = new Thickness(4.0f, 2.0f, 4.0f, 4.0f);
        UIElement.SetGridRow(this.SignalsExpander, 4);
        this.SignalsPanel = new StackPanel();
        this.SignalsPanel.Orientation = Orientation.Vertical;
        this.SignalsPanel.Spacing = 3.0f;
        this.SignalsPanel.Margin = new Thickness(4.0f);
        this.SignalsExpander.SetContent(this.SignalsPanel);
        inspHost.AddChild(this.SignalsExpander);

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
        bool useIntFloat = (kind == "layermask" || kind == "int" || kind == "int_range" || kind == "enum");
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
        this.DispatchCommand("revert_override", this.EncodePayloadPair("propPath", e.PropertyPath));
    }

    public void OnInspectorCardAction(PropertyCardActionEventArgs e) {
        if (e == null || e.GroupKey == null || e.GroupKey.Length == 0 || e.Action == null || e.Action.Length == 0) { return; }
        string enc = this.EncodePayloadPair("componentName", e.GroupKey) +
                     this.EncodePayloadPair("textPayload", e.Action) +
                     this.EncodePayloadPair("propPath", e.Category == null ? "" : e.Category);
        this.DispatchCommand("inspector_card_action", enc);
    }

    public void OnInspectorAssetAction(PropertyAssetActionEventArgs e) {
        if (e == null || e.PropertyPath == null || e.PropertyPath.Length == 0) { return; }
        if (e.Action == "Pick") {
            this.HostOpenQuickOpenForAssetSlot(e.PropertyPath);
        }
    }

    public void HostSetInspectorTargetHeader(string targetKind, string badgeText, bool showEntityActions) {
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
        }
        if (this._lblInspectorSelectionInfo != null && !showEntityActions) {
            string kindStr = (targetKind != null && targetKind.Length > 0) ? targetKind : "Node";
            string badge = (badgeText != null && badgeText.Length > 0) ? (": " + badgeText) : "";
            this._lblInspectorSelectionInfo.Text = kindStr + badge;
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
        for (int i = 0; i < this._builtInCompNames.Length; i += 1) {
            string compName = this._builtInCompNames[i];
            bool present = this._builtInCompPresent[i];
            string capturedName = compName;
            bool capturedPresent = present;
            var btn = new Button();
            btn.SetContent((present ? "- Remove " : "+ Add ") + compName);
            btn.Height = 24.0f;
            btn.FontSize = 11.5f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(4.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, present ? "Theme.Danger" : "Theme.BgInput");
            this.BindThemeForeground(btn, present ? "Theme.TextOnAccent" : "Theme.TextSecondary");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                if (self.AddComponentPopup != null) { self.AddComponentPopup.IsOpen = false; }
                self.DispatchCommand(
                    capturedPresent ? "remove_component" : "add_component",
                    self.EncodePayloadPair("componentName", capturedName));
            };
            this.AddComponentList.AddChild(btn);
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
        if (this.EnumPickersPanel == null || this.EnumPickersExpander == null) { return; }
        if (propPath == null || optionsCsv == null) { return; }
        var self = this;
        string capturedPath = propPath;
        this.EnumPickersExpander.Visibility = Visibility.Visible;

        var row = new Grid();
        row.SetColumnDefinitions("130,*");
        var lbl = new TextBlock(label == null ? propPath : label);
        lbl.FontSize = 11.5f;
        this.BindThemeForeground(lbl, "Theme.TextSecondary");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        var pillRow = new StackPanel();
        pillRow.Orientation = Orientation.Horizontal;
        pillRow.Spacing = 3.0f;
        UIElement.SetGridColumn(pillRow, 1);

        string[] parts = optionsCsv.Split(";");
        for (int i = 0; i < parts.Length; i += 1) {
            string entry = parts[i].Trim();
            if (entry.Length == 0) { continue; }
            int eqIdx = entry.IndexOf("=");
            string optLabel = entry;
            int optVal = i;
            if (eqIdx > 0) {
                optLabel = entry.Substring(0, eqIdx).Trim();
                optVal = ParseUtil.ParseInt(entry.Substring(eqIdx + 1).Trim(), i);
            }
            bool isSelected = (optVal == selectedValue);
            int capturedVal = optVal;
            string capturedLabel = optLabel;
            var optBtn = new Button();
            optBtn.SetContent(optLabel);
            optBtn.Height = 22.0f;
            optBtn.FontSize = 11.0f;
            optBtn.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
            optBtn.CornerRadius = new CornerRadius(4.0f);
            optBtn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(optBtn, "Theme.BorderSubtle");
            this.BindThemeBackground(optBtn, isSelected ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(optBtn, isSelected ? "Theme.TextOnAccent" : "Theme.TextSecondary");
            this.MarkButtonLocalChrome(optBtn);
            optBtn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("propPath", capturedPath) +
                             self.EncodePayloadPair("valueKind", "enum") +
                             self.EncodePayloadPair("floatVal", EditorMath.IntToStr(capturedVal)) +
                             self.EncodePayloadPair("extra.intVal", EditorMath.IntToStr(capturedVal)) +
                             self.EncodePayloadPair("boolVal", capturedVal > 0 ? "1" : "0") +
                             self.EncodePayloadPair("textPayload", capturedLabel);
                self.DispatchCommand("commit_prop", enc);
            };
            pillRow.AddChild(optBtn);
        }
        row.AddChild(lbl);
        row.AddChild(pillRow);
        this.EnumPickersPanel.AddChild(row);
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
        var item = new InspectorPropertyItem(category, path, label, "string");
        if (entityId > 0) {
            string nm = (entityName != null && entityName.Length > 0) ? (" (" + entityName + ")") : "";
            item.StringValue = "#" + EditorMath.IntToStr(entityId) + nm;
        } else {
            item.StringValue = "None (Entity)";
        }
        item.IsReadOnly = true;
        item.IsOverridden = overridden;
        this.PushStagingInspectorItem(item);
        this._inspectorSlotPaths.Push(path == null ? "" : path);
        this._inspectorSlotKinds.Push("entity_ref");
        this._inspectorSlotFilters.Push(filterType == null ? "" : filterType);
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
            this.WalkAndThemeInspectorSubtree(this.EntityInspector);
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
