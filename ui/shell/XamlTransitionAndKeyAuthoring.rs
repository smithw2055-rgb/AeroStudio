module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

public partial class StudioShell {
    public Popup _timingEditPopup;
    public Button _btnTimingPair;
    public Button _btnTimingKey;
    public TextBlock _timingEditTitle;
    public TextBlock _timingEditStatus;
    public StackPanel _timingTransitionFields;
    public TextBox _timingFromBox;
    public TextBox _timingToBox;
    public TextBox _timingDurationBox;
    public Button _timingCurveButton;
    public Button _timingModeButton;
    public Button _timingApplyButton;
    public Button _timingDeleteButton;
    public bool _timingTrackDraftDirty = false;
    public string _timingEditKind = "";
    public string _timingEditGroup = "";
    public string _timingEditKeyRef = "";
    public string _timingEditToken = "";
    public string _timingEditCurve = "Keep";
    public string _timingEditMode = "EaseOut";

    private StackPanel _timingEndpointControls;
    private string _timingExactRef = "";
    private int _timingExactRowId = -1;
    private bool _timingExactHasStoryboard = false;
    private bool _xamlExactTransitionsCollapsed = false;
    private string _xamlTransitionScope = "";
    public int _xamlExactTransitionCount = 0;
    private int[] _xamlTransitionGroups;
    private string[] _xamlTransitionNames;
    private string[] _xamlTransitionOwners;
    private string[] _xamlTransitionFrom;
    private string[] _xamlTransitionTo;
    private string[] _xamlTransitionSummary;
    private bool[] _xamlTransitionEditable;
    private bool[] _xamlTransitionCustom;
    private string[] _xamlTransitionRefs;
    private int[] _xamlTransitionIds;

    public void HostBeginXamlExactTransitions(string token) {
        this._xamlTransitionScope = token;
        this._xamlExactTransitionCount = 0;
        this._xamlTransitionGroups = new int[0];
        this._xamlTransitionNames = new string[0];
        this._xamlTransitionOwners = new string[0];
        this._xamlTransitionFrom = new string[0];
        this._xamlTransitionTo = new string[0];
        this._xamlTransitionSummary = new string[0];
        this._xamlTransitionEditable = new bool[0];
        this._xamlTransitionCustom = new bool[0];
        this._xamlTransitionRefs = new string[0];
        this._xamlTransitionIds = new int[0];
    }

    public void HostAddXamlExactTransition(string groupName, string owner, string from, string to, string duration,
                                           string curve, string mode, int groupId, int transitionId, bool editable, bool custom) {
        string summary = custom ? "Custom Storyboard" : "Generated";
        if (duration.Length > 0) { summary += custom ? (" + " + duration) : (" · " + duration); }
        if (curve == "SourceOnly") { summary += " · Source easing"; }
        else if (curve != "Linear") { summary += " · " + curve + " " + mode; }
        else if (duration.Length > 0 && editable) { summary += " · Linear"; }
        this._xamlTransitionGroups.Push(groupId);
        this._xamlTransitionNames.Push(groupName);
        this._xamlTransitionOwners.Push(owner);
        this._xamlTransitionFrom.Push(from);
        this._xamlTransitionTo.Push(to);
        this._xamlTransitionSummary.Push(summary);
        this._xamlTransitionEditable.Push(editable);
        this._xamlTransitionCustom.Push(custom);
        this._xamlTransitionIds.Push(transitionId);
        this._xamlTransitionRefs.Push(this.EncodePayloadPair("extra.timingKind", "transition") +
            this.EncodePayloadPair("extra.groupName", groupName) +
            this.EncodePayloadPair("extra.from", from) + this.EncodePayloadPair("extra.to", to) +
            this.EncodePayloadPair("extra.groupId", EditorMath.IntToStr(groupId)) +
            this.EncodePayloadPair("extra.transitionId", EditorMath.IntToStr(transitionId)) +
            this.EncodePayloadPair("extra.transitionScope", this._xamlTransitionScope));
        this._xamlExactTransitionCount += 1;
    }

    public string XamlExactTransitionPairText(string from, string to) {
        return (from.Length > 0 ? from : "*") + " → " + (to.Length > 0 ? to : "*");
    }

    public void ToggleXamlExactTransitions() {
        this._xamlExactTransitionsCollapsed = !this._xamlExactTransitionsCollapsed;
        this.RebuildXamlStatesAndResourcesUi();
    }

    public void AppendXamlExactTransitions(StackPanel parent, bool hasStates) {
        if (!hasStates && this._xamlExactTransitionCount == 0) {
            this._btnTimingPair = null;
            return;
        }
        var self = this;
        var header = new Grid();
        header.SetColumnDefinitions("*,Auto");
        header.Margin = new Thickness(0.0f, 5.0f, 0.0f, 0.0f);
        var title = this.MakeTinyButton((this._xamlExactTransitionsCollapsed ? "▸ " : "▾ ") + "Transitions (From → To)",
            "Show or hide authored pairs; * means any state", "Theme.Transparent", "Theme.TextSecondary", "");
        title.Name = "XamlExactTransitionsHeader";
        title.HorizontalContentAlignment = HorizontalAlignment.Left;
        title.Click += (object s, RoutedEventArgs e) => { self.ToggleXamlExactTransitions(); };
        header.AddChild(title);
        this._btnTimingPair = this.MakeTinyButton("+", "Edit or add a transition pair in the active group", "Theme.BgInput", "Theme.TextSecondary", "");
        var manual = this._btnTimingPair;
        manual.Name = "XamlAddTransitionPair";
        manual.Click += (object s, RoutedEventArgs e) => { self.OpenXamlTransitionTiming(manual); };
        UIElement.SetGridColumn(manual, 1);
        header.AddChild(manual);
        parent.AddChild(header);
        if (this._xamlExactTransitionsCollapsed) { return; }
        if (this._xamlExactTransitionCount == 0) {
            var empty = new TextBlock("No authored transitions");
            empty.FontSize = 10.5f;
            this.BindThemeForeground(empty, "Theme.TextMuted");
            parent.AddChild(empty);
            return;
        }
        int lastGroup = -1;
        for (int i = 0; i < this._xamlExactTransitionCount; i += 1) {
            string group = this._xamlTransitionNames[i];
            string owner = this._xamlTransitionOwners[i];
            string caption = this.XamlExactTransitionPairText(this._xamlTransitionFrom[i], this._xamlTransitionTo[i]);
            if (this._xamlTransitionGroups[i] != lastGroup) {
                var grp = new TextBlock(group + (owner.Length > 0 ? (" · " + owner) : ""));
                grp.FontSize = 10.5f;
                grp.TextTrimming = TextTrimming.CharacterEllipsis;
                this.BindThemeForeground(grp, "Theme.TextMuted");
                parent.AddChild(grp);
                lastGroup = this._xamlTransitionGroups[i];
            }
            string pair = this._xamlTransitionRefs[i];
            int rowId = this._xamlTransitionIds[i];
            bool editable = this._xamlTransitionEditable[i];
            bool custom = this._xamlTransitionCustom[i];
            string summary = this._xamlTransitionSummary[i];
            var row = new Grid();
            row.SetColumnDefinitions("*,Auto");
            row.ColumnSpacing = 3.0f;
            row.Margin = new Thickness(6.0f, 0.0f, 0.0f, 0.0f);
            string tooltip = group + " / " + caption + " — " + summary +
                (custom ? " (edits generated timing only; open XAML for authored keys)" : "");
            var action = this.MakeTinyButton("", tooltip, "Theme.BgSurface", "Theme.TextSecondary", "");
            action.Name = "XamlExactTransition" + EditorMath.IntToStr(i);
            action.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            action.Height = 31.0f;
            var labels = new StackPanel();
            labels.IsHitTestVisible = false;
            var lhs = new TextBlock(caption);
            lhs.FontSize = 11.0f;
            lhs.TextTrimming = TextTrimming.CharacterEllipsis;
            this.BindThemeForeground(lhs, "Theme.TextPrimary");
            labels.AddChild(lhs);
            var rhs = new TextBlock(summary);
            rhs.FontSize = 9.5f;
            rhs.TextTrimming = TextTrimming.CharacterEllipsis;
            this.BindThemeForeground(rhs, "Theme.TextMuted");
            labels.AddChild(rhs);
            action.SetContent(labels);
            action.Click += (object s, RoutedEventArgs e) => {
                if (editable) { self.OpenXamlExactTransition(action, pair, group, caption, rowId, custom); }
                else { self.ShowXamlExactTransitionSource(pair); }
            };
            row.AddChild(action);
            if (custom && editable) {
                var source = this.MakeTinyButton("XAML", "Open the authored transition Storyboard in XAML source", "Theme.Transparent", "Theme.TextMuted", "");
                source.Name = "XamlExactTransitionSource" + EditorMath.IntToStr(i);
                source.Click += (object s, RoutedEventArgs e) => { self.ShowXamlExactTransitionSource(pair); };
                UIElement.SetGridColumn(source, 1);
                row.AddChild(source);
            }
            parent.AddChild(row);
        }
    }

    public void ShowXamlExactTransitionSource(string pair) {
        if (this.MayOpenXamlTimingEditor()) { this.DispatchCommand("xaml_timing_open_source", pair); }
    }

    public void HostShowXamlTransitionSource(int line1, int col1) {
        if (this._timingEditPopup != null) { this._timingEditPopup.IsOpen = false; }
        if (this.GetXamlSplitViewMode() == 0) { this.SetXamlSplitViewMode(2); }
        this.HostGotoXamlLine(line1, col1);
    }

    public void OpenXamlExactTransition(Button anchor, string pair, string group, string caption, int rowId, bool custom) {
        if (!this.MayOpenXamlTimingEditor()) { return; }
        this.EnsureXamlTimingEditPopup();
        this._timingEditKind = "transition";
        this._timingEditGroup = group;
        this._timingExactRef = pair;
        this._timingExactRowId = rowId;
        this._timingExactHasStoryboard = custom;
        this._timingEditTitle.Text = group + " · " + caption;
        this._timingTransitionFields.Visibility = Visibility.Visible;
        this._timingEndpointControls.Visibility = Visibility.Collapsed;
        this.ShowXamlTimingEditPopup(anchor);
    }

    public bool MayOpenXamlTimingEditor() {
        if (!this._xamlLiveParseOk) {
            this.HostShowToast("warning", "Fix the incomplete XAML before opening timing edits.");
            return false;
        }
        if (!this._timingTrackDraftDirty) { return true; }
        this.HostShowToast("warning", "Write the current timeline draft to XAML before editing an authored key or transition.");
        return false;
    }

    public void OpenXamlTransitionTiming(Button anchor) {
        if (!this.MayOpenXamlTimingEditor()) { return; }
        this.EnsureXamlTimingEditPopup();
        this._timingEditKind = "transition";
        this._timingExactRef = "";
        this._timingExactRowId = -1;
        this._timingExactHasStoryboard = false;
        this._timingEndpointControls.Visibility = Visibility.Visible;
        this._timingEditGroup = this._xamlActiveVsmGroup;
        if (this._timingEditGroup == null || this._timingEditGroup.Length == 0) {
            this._timingEditGroup = this._xamlNewVsmGroupDraft;
        }
        if (this._timingEditGroup == null || this._timingEditGroup.Length == 0) {
            this._timingEditGroup = "CommonStates";
        }
        this._timingEditTitle.Text = "Transition in " + this._timingEditGroup;
        this._timingTransitionFields.Visibility = Visibility.Visible;
        this._timingFromBox.Text = "";
        this._timingToBox.Text = this._xamlActiveVsmState == "Base" || this._xamlActiveVsmState == null
            ? "" : this._xamlActiveVsmState;
        this.ShowXamlTimingEditPopup(anchor);
    }

    public void OpenSelectedXamlKeyTiming(Button anchor) {
        if (anchor == null) { return; }
        // The timing editor is intentionally non-dismissive while typing.
        // Pressing its own anchor is a close, not a fresh load of the same key.
        if (this._timingEditPopup != null && this._timingEditPopup.IsOpen &&
            this._timingEditKind == "key" && this.IsSameElement(this._timingEditPopup.PlacementTarget, anchor)) {
            this._timingEditPopup.IsOpen = false;
            return;
        }
        if (!this.MayOpenXamlTimingEditor()) { return; }
        if (this._sbTrackTargets == null || this._sbTrackTargets.Length == 0) { return; }
        int idx = EditorMath.Clampi(this._sbSelectedTrackIdx, 0, this._sbTrackTargets.Length - 1);
        float[] times = new float[0];
        string[] values = new string[0];
        this.ParseTrackKeys(this._sbTrackKeysSpecs[idx], this._sbTrackKinds[idx], ref times, ref values);
        if (this._sbSelectedKeyIdx < 0 || this._sbSelectedKeyIdx >= times.Length) { return; }
        this.EnsureXamlTimingEditPopup();
        this._timingEditKind = "key";
        this._timingExactRef = "";
        this._timingExactRowId = -1;
        this._timingExactHasStoryboard = false;
        string seconds = this.FormatStoryboardTime(times[this._sbSelectedKeyIdx]);
        this._timingEditKeyRef = this.EncodePayloadPair("extra.storyboard", this._xamlSbName) +
            this.EncodePayloadPair("extra.target", this._sbTrackTargets[idx]) +
            this.EncodePayloadPair("extra.property", this._sbTrackProps[idx]) +
            this.EncodePayloadPair("extra.keySeconds", seconds) +
            this.EncodePayloadPair("extra.timelineBoardId", EditorMath.IntToStr(this._sbTimelineBoardId)) +
            this.EncodePayloadPair("extra.timelineTrackId", EditorMath.IntToStr(this._sbTimelineTrackIds[idx]));
        this._timingEditTitle.Text = "Keyframe " + seconds + "s | " + this._sbTrackProps[idx];
        this._timingTransitionFields.Visibility = Visibility.Collapsed;
        this.ShowXamlTimingEditPopup(anchor);
    }

    public string XamlTimingRefPayload() {
        string prefix = this.EncodePayloadPair("extra.timingKind", this._timingEditKind);
        if (this._timingEditKind == "key") { return prefix + this._timingEditKeyRef; }
        if (this._timingExactRef.Length > 0) { return this._timingExactRef; }
        return prefix + this.EncodePayloadPair("extra.groupName", this._timingEditGroup) +
            this.EncodePayloadPair("extra.from", this._timingFromBox.Text.Trim()) +
            this.EncodePayloadPair("extra.to", this._timingToBox.Text.Trim());
    }

    public void ShowXamlTimingEditPopup(Button anchor) {
        this._timingEditPopup.PlacementTarget = anchor;
        this._timingEditPopup.IsOpen = true;
        this.ReadXamlTimingEdit();
    }

    public void ReadXamlTimingEdit() {
        this._timingEditToken = "";
        this._timingApplyButton.IsEnabled = false;
        this._timingEditStatus.Text = "Reading the authored timing...";
        this.DispatchCommand("xaml_timing_read", this.XamlTimingRefPayload());
    }

    public void XamlTimingPairChanged() {
        if (this._timingEditKind != "transition" || this._timingEditPopup == null || !this._timingEditPopup.IsOpen) { return; }
        this._timingEditToken = "";
        this._timingApplyButton.IsEnabled = false;
        this._timingEditStatus.Text = "Load the current pair before applying.";
    }

    public void HostTimingEditContext(string token, string curve, string easeMode, float duration,
                                      bool editable, string note, int rowId) {
        if (this._timingEditPopup == null || !this._timingEditPopup.IsOpen) { return; }
        if (rowId != this._timingExactRowId) { return; }
        this._timingEditToken = token;
        this._timingEditCurve = curve == "SourceOnly" ? "Keep" : curve;
        this._timingEditMode = easeMode;
        this._timingDurationBox.Text = this.FormatStoryboardTime(duration);
        this._timingEditStatus.Text = note;
        this._timingApplyButton.IsEnabled = editable;
        if (this._timingDeleteButton != null) {
            bool canDelete = this._timingEditKind == "transition" && editable && !this._timingExactHasStoryboard &&
                note != null && note.StartsWith("Editing this exact");
            this._timingDeleteButton.Visibility = this._timingEditKind == "transition" ? Visibility.Visible : Visibility.Collapsed;
            this._timingDeleteButton.IsEnabled = canDelete;
        }
        this._timingCurveButton.IsEnabled = editable && curve != "SourceOnly";
        this.SyncXamlTimingButtons();
    }

    public void SyncXamlTimingButtons() {
        this._timingCurveButton.SetContent("Curve: " + this._timingEditCurve);
        this._timingModeButton.SetContent(this._timingEditMode);
        this._timingModeButton.IsEnabled = this._timingCurveButton.IsEnabled &&
            this._timingEditCurve != "Keep" && this._timingEditCurve != "Linear";
    }

    public void SetXamlTimingCurve(string curve) {
        if (!this._timingCurveButton.IsEnabled) { return; }
        this._timingEditCurve = curve;
        this.SyncXamlTimingButtons();
    }

    public void ApplyXamlTimingEdit() {
        if (!this.MayOpenXamlTimingEditor() || !this._timingApplyButton.IsEnabled || this._timingEditToken == null || this._timingEditToken.Length == 0) { return; }
        string enc = this.XamlTimingRefPayload() + this.EncodePayloadPair("extra.timingToken", this._timingEditToken) +
            this.EncodePayloadPair("extra.curve", this._timingEditCurve) +
            this.EncodePayloadPair("extra.easeMode", this._timingEditMode) +
            this.EncodePayloadPair("extra.duration", this._timingDurationBox.Text.Trim());
        this.DispatchCommand("xaml_timing_apply", enc);
    }

    public void DeleteXamlTimingTransition() {
        if (!this.MayOpenXamlTimingEditor() || this._timingExactHasStoryboard || this._timingEditKind != "transition" ||
            this._timingEditToken == null || this._timingEditToken.Length == 0) { return; }
        string enc = this.XamlTimingRefPayload() + this.EncodePayloadPair("extra.timingToken", this._timingEditToken);
        this.DispatchCommand("xaml_timing_delete", enc);
    }

    public void OpenXamlTimingStatePicker(Button anchor, TextBox targetBox) {
        var self = this;
        var menu = new ContextMenu();
        this.PrepareCleanContextMenu(menu);
        var anyItem = new MenuItem("(Any / Wildcard)");
        anyItem.Click += (object s, RoutedEventArgs e) => {
            targetBox.Text = "";
            self.ReadXamlTimingEdit();
        };
        menu.AddItem(anyItem);
        if (this._xamlStateNames != null && this._xamlStateGroups != null) {
            for (int i = 0; i < this._xamlStateNames.Length && i < this._xamlStateGroups.Length; i += 1) {
                if (this._xamlStateGroups[i] != this._timingEditGroup) { continue; }
                string capState = this._xamlStateNames[i];
                var item = new MenuItem(capState);
                item.Click += (object s, RoutedEventArgs e) => {
                    targetBox.Text = capState;
                    self.ReadXamlTimingEdit();
                };
                menu.AddItem(item);
            }
        }
        menu.PlacementTarget = anchor;
        anchor.ContextMenu = menu;
        menu.IsOpen = true;
    }

    public void HostTimingEditResult(bool ok, string note) {
        if (this._timingEditPopup == null || !this._timingEditPopup.IsOpen) { return; }
        this._timingEditStatus.Text = note;
        if (ok) { this._timingEditPopup.IsOpen = false; }
    }

    public void EnsureXamlTimingEditPopup() {
        if (this._timingEditPopup != null) { return; }
        var self = this;
        this._timingEditPopup = new Popup();
        this._timingEditPopup.Placement = "Bottom";
        this._timingEditPopup.StaysOpen = true;
        var card = new Border();
        card.Width = 320.0f;
        card.Padding = new Thickness(8.0f);
        this.StyleFloatingOverlaySurface(card, 6.0f);
        var body = new StackPanel();
        body.Spacing = 5.0f;
        this._timingEditTitle = new TextBlock("");
        body.AddChild(this._timingEditTitle);

        this._timingTransitionFields = new StackPanel();
        this._timingTransitionFields.Spacing = 4.0f;
        var endpoints = new StackPanel();
        this._timingEndpointControls = endpoints;
        endpoints.Spacing = 4.0f;
        endpoints.Orientation = Orientation.Horizontal;
        this._timingFromBox = this.MakeCompactXamlTextBox("", "From (any)", 11.0f);
        this._timingToBox = this.MakeCompactXamlTextBox("", "To (any)", 11.0f);
        this._timingFromBox.Width = 76.0f;
        this._timingToBox.Width = 76.0f;
        this._timingFromBox.TextChanged += (object s, TextChangedEventArgs e) => { self.XamlTimingPairChanged(); };
        this._timingToBox.TextChanged += (object s, TextChangedEventArgs e) => { self.XamlTimingPairChanged(); };
        this._timingFromBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke != null && ke.Key == KeyCode.Enter) { self.ReadXamlTimingEdit(); ke.Handled = true; }
        };
        this._timingToBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke != null && ke.Key == KeyCode.Enter) { self.ReadXamlTimingEdit(); ke.Handled = true; }
        };
        this._timingFromBox.LostFocus += (object s, RoutedEventArgs re) => { self.ReadXamlTimingEdit(); };
        this._timingToBox.LostFocus += (object s, RoutedEventArgs re) => { self.ReadXamlTimingEdit(); };
        var pickFrom = this.MakeTinyButton("▾", "Pick From state from this VisualStateGroup", "Theme.BgInput", "Theme.TextMuted", "");
        pickFrom.Click += (object s, RoutedEventArgs e) => { self.OpenXamlTimingStatePicker(pickFrom, self._timingFromBox); };
        var pickTo = this.MakeTinyButton("▾", "Pick To state from this VisualStateGroup", "Theme.BgInput", "Theme.TextMuted", "");
        pickTo.Click += (object s, RoutedEventArgs e) => { self.OpenXamlTimingStatePicker(pickTo, self._timingToBox); };
        endpoints.AddChild(this._timingFromBox);
        endpoints.AddChild(pickFrom);
        endpoints.AddChild(this._timingToBox);
        endpoints.AddChild(pickTo);
        var reload = this.MakeTinyButton("Load pair", "Look up the exact pair; both blank is the default", "Theme.BgInput", "Theme.TextSecondary", "");
        reload.Click += (object s, RoutedEventArgs e) => { self.ReadXamlTimingEdit(); };
        endpoints.AddChild(reload);
        this._timingTransitionFields.AddChild(endpoints);

        var durRow = new StackPanel();
        durRow.Orientation = Orientation.Horizontal;
        durRow.Spacing = 7.0f;
        durRow.AddChild(new TextBlock("Generated duration (s)"));
        this._timingDurationBox = this.MakeCompactXamlTextBox("0", "Seconds", 11.0f);
        this._timingDurationBox.Width = 63.0f;
        durRow.AddChild(this._timingDurationBox);
        this._timingTransitionFields.AddChild(durRow);
        body.AddChild(this._timingTransitionFields);

        var buttons = new StackPanel();
        buttons.Spacing = 4.0f;
        buttons.Orientation = Orientation.Horizontal;
        this._timingCurveButton = this.MakeTinyButton("Curve", "Select a supported interpolation", "Theme.BgInput", "Theme.TextSecondary", "");
        this._timingCurveButton.Click += (object s, RoutedEventArgs e) => {
            var menu = new ContextMenu();
            self.PrepareCleanContextMenu(menu);
            string[] kinds = new string[0];
            if (self._timingEditKind == "transition") { kinds.Push("Keep"); }
            kinds.Push("Linear"); kinds.Push("QuadraticEase"); kinds.Push("CubicEase"); kinds.Push("SineEase");
            kinds.Push("BackEase"); kinds.Push("BounceEase"); kinds.Push("ElasticEase"); kinds.Push("ExponentialEase");
            for (int i = 0; i < kinds.Length; i += 1) {
                string kind = kinds[i];
                var item = new MenuItem(kind);
                item.Click += (object s2, RoutedEventArgs e2) => { self.SetXamlTimingCurve(kind); };
                menu.AddItem(item);
            }
            menu.PlacementTarget = self._timingCurveButton;
            self._timingCurveButton.ContextMenu = menu;
            menu.IsOpen = true;
        };
        this._timingModeButton = this.MakeTinyButton("EaseOut", "Cycle EaseOut / EaseIn / EaseInOut", "Theme.BgInput", "Theme.TextSecondary", "");
        this._timingModeButton.Click += (object s, RoutedEventArgs e) => {
            self._timingEditMode = self._timingEditMode == "EaseOut" ? "EaseIn" :
                (self._timingEditMode == "EaseIn" ? "EaseInOut" : "EaseOut");
            self.SyncXamlTimingButtons();
        };
        this._timingApplyButton = this.MakeTinyButton("Apply", "Update this node in one Undo step", "Theme.BgInput", "Theme.AccentHover", "");
        this._timingApplyButton.Click += (object s, RoutedEventArgs e) => { self.ApplyXamlTimingEdit(); };
        this._timingDeleteButton = this.MakeTinyButton("Del", "Delete this exact VisualTransition", "Theme.BgInput", "Theme.Danger", "");
        this._timingDeleteButton.IsEnabled = false;
        this._timingDeleteButton.Click += (object s, RoutedEventArgs e) => { self.DeleteXamlTimingTransition(); };
        var close = this.MakeTinyButton("Close", "Close without changing XAML", "Theme.BgInput", "Theme.TextSecondary", "");
        close.Click += (object s, RoutedEventArgs e) => { self._timingEditPopup.IsOpen = false; };
        buttons.AddChild(this._timingCurveButton);
        buttons.AddChild(this._timingModeButton);
        buttons.AddChild(this._timingApplyButton);
        buttons.AddChild(this._timingDeleteButton);
        buttons.AddChild(close);
        body.AddChild(buttons);
        this._timingEditStatus = new TextBlock("");
        this._timingEditStatus.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._timingEditStatus, "Theme.TextMuted");
        body.AddChild(this._timingEditStatus);
        card.Child = body;
        this._timingEditPopup.Child = card;
    }
}
