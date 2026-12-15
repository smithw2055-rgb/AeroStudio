module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    // =========================================================================
    // Undo History Jump Panel
    // =========================================================================
    private Grid BuildHistoryPane() {
        var self = this;
        var host = new Grid();
        host.SetRowDefinitions("34,*");

        var bar = this.MakeStandardToolBar();
        UIElement.SetGridRow(bar, 0);

        this._btnHistUndo = this.MakeCompactIconButton("undo", this.LocText("TipUndo", "Undo Last Edit (Ctrl+Z)"), "Theme.BgInput", "Theme.TextSecondary", "undo");
        this._btnHistRedo = this.MakeCompactIconButton("redo", this.LocText("TipRedo", "Redo Last Edit (Ctrl+Y)"), "Theme.BgInput", "Theme.TextSecondary", "redo");
        this._btnHistClear = this.MakeCompactIconButton("trash", this.LocText("TipHistoryClear", "Clear Undo History"), "Theme.BgInput", "Theme.Danger", "history_clear");
        this.HistorySummaryText = new TextBlock("Undo: 0 | Redo: 0");
        this.HistorySummaryText.FontSize = 11.0f;
        this.HistorySummaryText.VerticalAlignment = VerticalAlignment.Center;
        this.HistorySummaryText.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);
        this.BindThemeForeground(this.HistorySummaryText, "Theme.TextMuted");

        bar.AddItem(this._btnHistUndo);
        bar.AddItem(this._btnHistRedo);
        bar.AddItem(this.MakeToolbarSeparator());
        bar.AddItem(this._btnHistClear);
        bar.AddItem(this.HistorySummaryText);

        var scroll = new ScrollViewer();
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(scroll, 1);

        this.HistoryEntriesList = new StackPanel();
        this.HistoryEntriesList.Orientation = Orientation.Vertical;
        this.HistoryEntriesList.Spacing = 2.0f;
        this.HistoryEntriesList.Margin = new Thickness(6.0f);
        scroll.Content = this.HistoryEntriesList;

        host.AddChild(bar);
        host.AddChild(scroll);
        return host;
    }

    public bool HostIsUndoHistoryOpen() {
        return this.UndoHistoryPopup != null && this.UndoHistoryPopup.IsOpen;
    }

    public void HostBeginUndoHistory(int currentUndoCount, int totalCount, bool isDirty) {
        this._histCurrentUndoCount = currentUndoCount;
        this._histTotalCount = totalCount;
        this._histSceneDirty = isDirty;
        this._histIndices = new int[0];
        this._histDescs = new string[0];
        this._histRevs = new int[0];
        this._histTimes = new string[0];
        this._histUndone = new bool[0];
        this._histCurrent = new bool[0];
    }

    public void HostAddUndoHistoryEntry(int index, string description, int revision, string timeText, bool isUndone, bool isCurrent) {
        this._histIndices.Push(index);
        this._histDescs.Push(description == null ? "" : description);
        this._histRevs.Push(revision);
        this._histTimes.Push(timeText == null ? "" : timeText);
        this._histUndone.Push(isUndone);
        this._histCurrent.Push(isCurrent);
    }

    public void HostCommitUndoHistory() {
        // The host keeps the history data current even while the popup is
        // closed. Build its visual rows on open, never on every brush stroke.
        if (this.UndoHistoryPopup != null && this.UndoHistoryPopup.IsOpen) {
            this.RebuildHistoryRows();
        }
    }

    public void RebuildHistoryRows() {
        if (this.HistorySummaryText != null) {
            int redoCnt = this._histTotalCount - this._histCurrentUndoCount;
            if (redoCnt < 0) { redoCnt = 0; }
            string dirtyLbl = this._histSceneDirty ? " *" : "";
            this.HistorySummaryText.Text = "Undo: " + EditorMath.IntToStr(this._histCurrentUndoCount) +
                " | Redo: " + EditorMath.IntToStr(redoCnt) + dirtyLbl;
        }
        if (this.HistoryEntriesList == null) { return; }
        this.ClearPanelChildrenSafely(this.HistoryEntriesList);

        var self = this;

        // Initial state row (jump to targetUndoCount = 0)
        bool atInitial = (this._histCurrentUndoCount == 0);
        var initBtn = new Button();
        initBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
        initBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
        initBtn.Padding = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        initBtn.CornerRadius = new CornerRadius(4.0f);
        initBtn.BorderThickness = new Thickness(1.0f);
        initBtn.FontSize = 11.0f;
        this.BindThemeBorder(initBtn, "Theme.BorderSubtle");
        this.BindThemeBackground(initBtn, atInitial ? "Theme.BgSelected" : "Theme.BgPanel");
        this.BindThemeForeground(initBtn, atInitial ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.MarkButtonLocalChrome(initBtn);
        string initPrefix = atInitial ? ("[" + this.LocText("HistoryCurrentMarker", "CURRENT") + "] ") : "  ";
        initBtn.SetContent(initPrefix + "0. " + this.LocText("HistoryInitialState", "Initial Scene State"));
        initBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("history_jump", self.EncodePayloadPair("rewindIndex", "0"));
        };
        this.HistoryEntriesList.AddChild(initBtn);

        if (this._histIndices == null || this._histIndices.Length == 0) {
            var emptyTb = new TextBlock(this.LocText("HistoryEmpty", "No undo transactions recorded yet."));
            emptyTb.FontSize = 11.0f;
            emptyTb.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            this.HistoryEntriesList.AddChild(emptyTb);
            return;
        }

        for (int i = 0; i < this._histIndices.Length; i += 1) {
            int entryIdx = this._histIndices[i];
            int targetUndoCount = entryIdx + 1;
            bool isCur = this._histCurrent[i];
            bool isUnd = this._histUndone[i];
            string desc = this._histDescs[i];
            string tStr = this._histTimes[i];
            string revStr = EditorMath.IntToStr(this._histRevs[i]);

            var rowBtn = new Button();
            rowBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
            rowBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            rowBtn.Padding = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
            rowBtn.CornerRadius = new CornerRadius(4.0f);
            rowBtn.BorderThickness = new Thickness(1.0f);
            rowBtn.FontSize = 11.0f;
            this.BindThemeBorder(rowBtn, "Theme.BorderSubtle");
            if (isCur) {
                this.BindThemeBackground(rowBtn, "Theme.BgSelected");
                this.BindThemeForeground(rowBtn, "Theme.TextOnAccent");
            } else if (isUnd) {
                this.BindThemeBackground(rowBtn, "Theme.BgCanvas");
                this.BindThemeForeground(rowBtn, "Theme.TextMuted");
            } else {
                this.BindThemeBackground(rowBtn, "Theme.BgInput");
                this.BindThemeForeground(rowBtn, "Theme.TextPrimary");
            }
            this.MarkButtonLocalChrome(rowBtn);

            string marker = isCur ? ("[" + this.LocText("HistoryCurrentMarker", "CURRENT") + "] ") : (isUnd ? "[Redo] " : "  ");
            string lbl = marker + EditorMath.IntToStr(targetUndoCount) + ". " + desc + "  (r" + revStr + " @ " + tStr + ")";
            rowBtn.SetContent(lbl);
            int capTarget = targetUndoCount;
            rowBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("history_jump", self.EncodePayloadPair("rewindIndex", EditorMath.IntToStr(capTarget)));
            };
            this.HistoryEntriesList.AddChild(rowBtn);
        }
    }

    public int HistoryEntryCount() {
        return this._histIndices != null ? this._histIndices.Length : 0;
    }

    public int HistoryCurrentUndoCount() {
        return this._histCurrentUndoCount;
    }

    public string HistorySummaryString() {
        return this.HistorySummaryText != null ? this.HistorySummaryText.Text : "";
    }

    internal ToolBar _valInnerToolbar;
    internal ScrollViewer _valInnerScroll;

    // =========================================================================
    // Project Validator Panel
    // =========================================================================
    private Grid BuildValidatorPane() {
        var self = this;
        var host = new Grid();
        host.SetRowDefinitions("34,*");

        var bar = this.MakeStandardToolBar();
        this._valInnerToolbar = bar;
        UIElement.SetGridRow(bar, 0);

        this._btnValScan = this.MakeTinyButton(this.LocText("BtnScanProject", "Scan Project"), this.LocText("TipScanProject", "Scan Scenes, Materials, Scripts & Asset References"), "Theme.BgInput", "Theme.TextSecondary", "validate_project");
        this.SetDualIconButtonContent(this._btnValScan, "search_scan", "BtnScanProject", "Scan Project", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnValFixAll = this.MakeTinyButton(this.LocText("BtnFixAll", "Fix All"), this.LocText("TipFixAll", "Apply All Available Quick Fixes (Undoable)"), "Theme.BgInput", "Theme.TextSecondary", "validate_fix_all");
        this.SetDualIconButtonContent(this._btnValFixAll, "wrench", "BtnFixAll", "Fix All", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnValAll = this.MakeTinyButton(this.LocText("FilterAll", "All"), "Show All Validation Issues", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnValAll.Click += (object s, RoutedEventArgs e) => { self.SetValidatorFilter(-1); };
        this._btnValErr = this.MakeTinyButton("0", "Show Errors Only", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetIconChipContent(this._btnValErr, "error", "0", "Theme.Danger", "Theme.TextSecondary", 11.5f);
        this._btnValErr.Click += (object s, RoutedEventArgs e) => { self.SetValidatorFilter(2); };
        this._btnValWarn = this.MakeTinyButton("0", "Show Warnings Only", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetIconChipContent(this._btnValWarn, "warning", "0", "Theme.Warning", "Theme.TextSecondary", 11.5f);
        this._btnValWarn.Click += (object s, RoutedEventArgs e) => { self.SetValidatorFilter(1); };

        this.ValidatorSummaryText = new TextBlock("0 Errors | 0 Warnings");
        this.ValidatorSummaryText.FontSize = 11.0f;
        this.ValidatorSummaryText.VerticalAlignment = VerticalAlignment.Center;
        this.ValidatorSummaryText.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);
        this.BindThemeForeground(this.ValidatorSummaryText, "Theme.TextMuted");

        bar.AddItem(this._btnValScan);
        bar.AddItem(this._btnValFixAll);
        bar.AddItem(this.MakeToolbarSeparator());
        bar.AddItem(this._btnValAll);
        bar.AddItem(this._btnValErr);
        bar.AddItem(this._btnValWarn);
        bar.AddItem(this.ValidatorSummaryText);

        var scroll = new ScrollViewer();
        this._valInnerScroll = scroll;
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(scroll, 1);

        this.ValidatorIssuesList = new StackPanel();
        this.ValidatorIssuesList.Orientation = Orientation.Vertical;
        this.ValidatorIssuesList.Spacing = 2.0f;
        this.ValidatorIssuesList.Margin = new Thickness(6.0f, 4.0f, 6.0f, 2.0f);
        scroll.Content = this.ValidatorIssuesList;

        host.AddChild(bar);
        host.AddChild(scroll);
        return host;
    }

    public void SetValidatorFilter(int severityFilter) {
        this._valSeverityFilter = severityFilter;
        this.RebuildValidatorRows();
    }

    public void HostBeginValidationIssues(int errorCount, int warningCount, int infoCount, int sceneCount, int assetCount) {
        this._valErrorCount = errorCount;
        this._valWarningCount = warningCount;
        this._valInfoCount = infoCount;
        this._valSceneCount = sceneCount;
        this._valAssetCount = assetCount;
        this._valIds = new string[0];
        this._valSevs = new int[0];
        this._valCats = new string[0];
        this._valSources = new string[0];
        this._valEntIds = new int[0];
        this._valEntNames = new string[0];
        this._valProps = new string[0];
        this._valTargets = new string[0];
        this._valCanFix = new bool[0];
        this._valFixLabels = new string[0];
        this._valMsgs = new string[0];
    }

    public void HostAddValidationIssue(
        string id,
        int severity,
        string category,
        string sourcePath,
        int entityId,
        string entityName,
        string propertyPath,
        string brokenTarget,
        bool canQuickFix,
        string quickFixLabel,
        string message) {
        this._valIds.Push(id == null ? "" : id);
        this._valSevs.Push(severity);
        this._valCats.Push(category == null ? "" : category);
        this._valSources.Push(sourcePath == null ? "" : sourcePath);
        this._valEntIds.Push(entityId);
        this._valEntNames.Push(entityName == null ? "" : entityName);
        this._valProps.Push(propertyPath == null ? "" : propertyPath);
        this._valTargets.Push(brokenTarget == null ? "" : brokenTarget);
        this._valCanFix.Push(canQuickFix);
        this._valFixLabels.Push(quickFixLabel == null ? "" : quickFixLabel);
        this._valMsgs.Push(message == null ? "" : message);
    }

    public void HostCommitValidationIssues() {
        this.RebuildValidatorRows();
    }

    public void RebuildValidatorRows() {
        bool allOn = this._valSeverityFilter == -1;
        bool errOn = this._valSeverityFilter == 2;
        bool warnOn = this._valSeverityFilter == 1;
        this.BindThemeBackground(this._btnValAll, allOn ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(this._btnValAll, allOn ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.BindThemeBackground(this._btnValErr, errOn ? "Theme.Danger" : "Theme.BgInput");
        this.SetIconChipContent(this._btnValErr, "error", EditorMath.IntToStr(this._valErrorCount), errOn ? "Theme.TextOnAccent" : "Theme.Danger", errOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        this.BindThemeBackground(this._btnValWarn, warnOn ? "Theme.Warning" : "Theme.BgInput");
        this.SetIconChipContent(this._btnValWarn, "warning", EditorMath.IntToStr(this._valWarningCount), warnOn ? "Theme.TextOnAccent" : "Theme.Warning", warnOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);

        if (this.ValidatorSummaryText != null) {
            this.ValidatorSummaryText.Text =
                EditorMath.IntToStr(this._valErrorCount) + " Errors | " +
                EditorMath.IntToStr(this._valWarningCount) + " Warnings | " +
                EditorMath.IntToStr(this._valSceneCount) + " Scenes | " +
                EditorMath.IntToStr(this._valAssetCount) + " Assets";
            this.BindThemeForeground(
                this.ValidatorSummaryText,
                this._valErrorCount > 0 ? "Theme.Danger" : (this._valWarningCount > 0 ? "Theme.Warning" : "Theme.Success"));
        }
        this.UpdateDiagnosticsSummaryBadge();

        if (this.ValidatorIssuesList == null) { return; }
        this.ClearPanelChildrenSafely(this.ValidatorIssuesList);

        if (this._valIds == null || this._valIds.Length == 0) {
            if (this._diagMode != "all") {
                var okRow = new StackPanel();
                okRow.Orientation = Orientation.Horizontal;
                okRow.Spacing = 6.0f;
                okRow.Margin = new Thickness(4.0f, 4.0f, 4.0f, 4.0f);
                okRow.AddChild(this.MakeVectorIcon("check", 13.0f, "Theme.Success"));
                var okTb = new TextBlock(this.LocText("ValidatorHealthy", "No validation issues detected."));
                okTb.FontSize = 11.5f;
                okTb.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(okTb, "Theme.Success");
                okRow.AddChild(okTb);
                this.ValidatorIssuesList.AddChild(okRow);
            }
            return;
        }

        string q = this._consoleSearchText == null ? "" : this._consoleSearchText;
        var self = this;
        for (int i = 0; i < this._valIds.Length; i += 1) {
            int sev = this._valSevs[i];
            if (this._valSeverityFilter != -1 && sev != this._valSeverityFilter) { continue; }
            string msgText = this._valMsgs[i] == null ? "" : this._valMsgs[i];
            string catText = this._valCats[i] == null ? "" : this._valCats[i];
            string srcText = this._valSources[i] == null ? "" : this._valSources[i];
            string entName = this._valEntNames[i] == null ? "" : this._valEntNames[i];
            if (q.Length > 0 &&
                !msgText.ToLower().Contains(q) &&
                !catText.ToLower().Contains(q) &&
                !srcText.ToLower().Contains(q) &&
                !entName.ToLower().Contains(q)) {
                continue;
            }

            string issueId = this._valIds[i];
            string sevLabel = sev == 2 ? "ERR" : (sev == 1 ? "WARN" : "INFO");
            string sevTok = sev == 2 ? "Theme.Danger" : (sev == 1 ? "Theme.Warning" : "Theme.Info");

            var card = new Border();
            this.BindThemeBackground(card, "Theme.BgSurface");
            this.BindThemeBorder(card, "Theme.BorderSubtle");
            card.BorderThickness = new Thickness(1.0f);
            card.CornerRadius = new CornerRadius(4.0f);
            card.Padding = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);

            var rowGrid = new Grid();
            rowGrid.SetColumnDefinitions("Auto,*,Auto,Auto");
            rowGrid.ColumnSpacing = 6.0f;

            var badge = new Border();
            this.BindThemeBackground(badge, sevTok);
            badge.CornerRadius = new CornerRadius(3.0f);
            badge.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
            badge.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(badge, 0);
            var badgeTxt = new TextBlock(sevLabel);
            badgeTxt.FontSize = 9.5f;
            badgeTxt.FontWeight = "Bold";
            this.BindThemeForeground(badgeTxt, "Theme.TextOnAccent");
            badge.Child = badgeTxt;

            var infoStack = new StackPanel();
            infoStack.Orientation = Orientation.Horizontal;
            infoStack.Spacing = 8.0f;
            infoStack.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(infoStack, 1);

            var msgTb = new TextBlock(msgText);
            msgTb.FontSize = 11.0f;
            msgTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(msgTb, "Theme.TextPrimary");

            string metaStr = "[" + catText + "] " + srcText;
            if (this._valEntIds[i] != 0) {
                metaStr = metaStr + " -> " + entName + " (#" + EditorMath.IntToStr(this._valEntIds[i]) + ")";
            }
            var metaTb = new TextBlock(metaStr);
            metaTb.FontSize = 10.0f;
            metaTb.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
            metaTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(metaTb, "Theme.TextMuted");
            infoStack.AddChild(msgTb);
            infoStack.AddChild(metaTb);

            var locBtn = this.MakeTinyButton(this.LocText("BtnLocate", "Locate"), "Locate Issue Target", "Theme.BgInput", "Theme.TextSecondary", "");
            locBtn.Height = 20.0f;
            UIElement.SetGridColumn(locBtn, 2);
            string capId = issueId;
            locBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("validate_locate", self.EncodePayloadPair("textPayload", capId));
            };

            rowGrid.AddChild(badge);
            rowGrid.AddChild(infoStack);
            rowGrid.AddChild(locBtn);

            if (this._valCanFix[i]) {
                string rawFixLbl = this._valFixLabels[i] == null ? "" : this._valFixLabels[i];
                string fixTxt = rawFixLbl.Length > 0 ? rawFixLbl : this.LocText("BtnQuickFix", "Fix");
                var fixBtn = this.MakeTinyButton(fixTxt, "Apply Undoable Quick Fix", "Theme.Success", "Theme.TextOnAccent", "");
                fixBtn.Height = 20.0f;
                UIElement.SetGridColumn(fixBtn, 3);
                fixBtn.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("validate_quick_fix", self.EncodePayloadPair("textPayload", capId));
                };
                rowGrid.AddChild(fixBtn);
            }

            card.Child = rowGrid;
            this.ValidatorIssuesList.AddChild(card);
        }
    }

    public int ValidatorIssueCount() {
        return this._valIds != null ? this._valIds.Length : 0;
    }

    public int ValidatorVisibleRowCount() {
        return this.ValidatorIssuesList != null ? this.ValidatorIssuesList.Children().Length : 0;
    }

    public string ValidatorSummaryString() {
        return this.ValidatorSummaryText != null ? this.ValidatorSummaryText.Text : "";
    }

    // =========================================================================
    // AutoSave State & Crash Recovery Modal
    // =========================================================================
    private void BuildCrashRecoveryModal() {
        var self = this;
        this.CrashRecoveryPopup = this.MakeModalPopupCompatShim();

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.Warning");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(16.0f);
        card.Width = 440.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("24,Auto,28");
        layout.RowSpacing = 10.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        this.CrashRecoveryTitleText = new TextBlock(this.LocText("CrashRecoveryTitle", "Recover Unsaved Session?"));
        this.CrashRecoveryTitleText.FontSize = 12.5f;
        this.CrashRecoveryTitleText.FontWeight = "SemiBold";
        this.BindThemeForeground(this.CrashRecoveryTitleText, "Theme.Warning");
        this.CrashRecoveryTitleText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this.CrashRecoveryTitleText, 0);
        var closeBtn = this.MakeIconCloseButton("Discard Recovery");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("autosave_discard", ""); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(this.CrashRecoveryTitleText);
        hdrRow.AddChild(closeBtn);

        this.CrashRecoveryInfoText = new TextBlock(this.LocText("CrashRecoveryPrompt", "An unsaved auto-save snapshot was found from an unclean shutdown."));
        this.CrashRecoveryInfoText.FontSize = 11.0f;
        this.CrashRecoveryInfoText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this.CrashRecoveryInfoText, "Theme.TextSecondary");
        UIElement.SetGridRow(this.CrashRecoveryInfoText, 1);

        var footBar = new StackPanel();
        footBar.Orientation = Orientation.Horizontal;
        footBar.HorizontalAlignment = HorizontalAlignment.Right;
        footBar.Spacing = 8.0f;
        UIElement.SetGridRow(footBar, 2);
        this._btnCrashDiscard = this.MakeMiniButton(this.LocText("BtnDiscard", "Discard"), "Discard Auto-Save Snapshot", "Theme.BgInput", "Theme.TextSecondary", "autosave_discard");
        this._btnCrashRecover = this.MakeMiniButton(this.LocText("BtnRecover", "Recover"), "Recover Unsaved Auto-Save Snapshot", "Theme.Accent", "Theme.TextOnAccent", "autosave_recover");
        footBar.AddChild(this._btnCrashDiscard);
        footBar.AddChild(this._btnCrashRecover);

        layout.AddChild(hdrRow);
        layout.AddChild(this.CrashRecoveryInfoText);
        layout.AddChild(footBar);
        card.Child = layout;
        this._crashRecoveryModalCard = card;
    }

    public void HostSetAutoSaveState(bool enabled, float intervalSec, bool isDirty, string statusText) {
        this._autoSaveEnabledUi = enabled;
        this._autoSaveIntervalSecUi = intervalSec;
        this._autoSaveDirtyUi = isDirty;
        this._autoSaveStatusText = statusText == null ? "" : statusText;
        if (this.EditorPreferencesPopup != null && this.EditorPreferencesPopup.IsOpen) {
            this.RefreshEditorPreferencesModalUi();
        }
    }

    public void HostSetAutoSaveRecoveryPrompt(bool visible, string snapshotPath, string scenePath, string timestampText) {
        if (this.CrashRecoveryTitleText != null) {
            this.CrashRecoveryTitleText.Text = this.LocText("CrashRecoveryTitle", "Recover Unsaved Session?");
        }
        if (this.CrashRecoveryInfoText != null) {
            string basePrompt = this.LocText("CrashRecoveryPrompt", "An unsaved auto-save snapshot was found from an unclean shutdown.");
            string sc = scenePath == null ? "" : scenePath;
            string ts = timestampText == null ? "" : timestampText;
            string sn = snapshotPath == null ? "" : snapshotPath;
            this.CrashRecoveryInfoText.Text = basePrompt + "\nScene: " + sc + "\nSnapshot: " + sn + "\nTime: " + ts;
        }
        if (visible) {
            this.ShowStudioModal("crash_recovery", this._crashRecoveryModalCard, this.CrashRecoveryPopup, false);
        } else {
            this.CloseStudioModal("crash_recovery");
        }
    }

    public bool IsCrashRecoveryModalVisible() {
        return this.CrashRecoveryPopup != null && this.CrashRecoveryPopup.IsOpen;
    }

    public void HostSelectAssetInDrawer(string relPath) {
        if (relPath == null || relPath.Length == 0) { return; }
        string norm = relPath.Replace("\\", "/");
        int lastSlash = norm.LastIndexOf("/");
        string folder = lastSlash >= 0 ? norm.Substring(0, lastSlash) : "";
        this._assetFilterText = "";
        if (this.AssetSearchBox != null) {
            this.AssetSearchBox.Text = "";
        }
        this.HostSetAssetCategoryFilter("All");
        this.SelectAssetFolder(folder);
        this.HostSetAssetImpactText("Located: " + norm, false);
    }
}
