module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public Button _btnConModeConsole;
    public Button _btnConModeProblems;
    public bool _consoleShowProblems = false;
    public ScrollViewer _consoleLogScroll;
    public ScrollViewer _consoleProblemsScroll;
    public StackPanel _bottomProblemsList;
    public string _scrDiagFilePath = "";
    internal ToolBar _conInnerToolbar;
    private int _consoleRowsProcessed = 0;
    private string _consoleLastRowKey = "";
    private TextBlock _consoleLastRepeatBadge;
    private int _consoleLastRepeatCount = 1;

    private Grid BuildConsolePane() {
        var self = this;
        this._consoleShowProblems = false;
        if (this._scrDiagFilePath == null) { this._scrDiagFilePath = ""; }
        var conHost = new Grid();
        conHost.Background = new SolidColorBrush("#01000000");
        conHost.SetRowDefinitions("34,*");

        var conHeader = this.MakeStandardToolBar();
        this._conInnerToolbar = conHeader;
        UIElement.SetGridRow(conHeader, 0);

        this._btnConModeConsole = this.MakeTinyButton("Console", "Show Runtime & Editor Console Logs", "Theme.Accent", "Theme.TextOnAccent", "");
        this.MarkButtonLocalChrome(this._btnConModeConsole);
        this._btnConModeConsole.Click += (object s, RoutedEventArgs e) => { self.SetConsoleBottomMode(false); };

        this._btnConModeProblems = this.MakeTinyButton("Problems", "Show Script Compiler Diagnostics & Errors", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetIconChipContent(this._btnConModeProblems, "check", "Problems 0", "Theme.Success", "Theme.TextSecondary", 11.0f);
        this.MarkButtonLocalChrome(this._btnConModeProblems);
        this._btnConModeProblems.Click += (object s, RoutedEventArgs e) => { self.SetConsoleBottomMode(true); };

        this._btnConAll = this.MakeTinyButton("All", "Show All Console Entries", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnConAll.Click += (object s, RoutedEventArgs e) => { self.SetConsoleFilter(-1); };
        this._btnConInfo = this.MakeTinyButton("0", "Show Info Only", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetIconChipContent(this._btnConInfo, "info", "0", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnConInfo.Click += (object s, RoutedEventArgs e) => { self.SetConsoleFilter(0); };
        this._btnConWarn = this.MakeTinyButton("0", "Show Warnings Only", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetIconChipContent(this._btnConWarn, "warning", "0", "Theme.Warning", "Theme.TextSecondary", 11.5f);
        this._btnConWarn.Click += (object s, RoutedEventArgs e) => { self.SetConsoleFilter(1); };
        this._btnConError = this.MakeTinyButton("0", "Show Errors Only", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetIconChipContent(this._btnConError, "error", "0", "Theme.Danger", "Theme.TextSecondary", 11.5f);
        this._btnConError.Click += (object s, RoutedEventArgs e) => { self.SetConsoleFilter(2); };

        this._btnConCollapse = this.MakeIconButton("collapse", "Collapse Identical Consecutive Logs", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnConCollapse.Click += (object s, RoutedEventArgs e) => {
            self.ToggleConsoleCollapse();
        };
        this._btnConClear = this.MakeIconButton("trash", this.LocText("TipClear", "Clear Console Log"), "Theme.BgInput", "Theme.Danger", "");
        this._btnConClear.Click += (object s, RoutedEventArgs e) => {
            self.HostClearConsole();
            self.DispatchCommand("console_clear", "");
        };

        this.ConsoleSearchBox = new TextBox();
        this.StyleStudioTextBox(this.ConsoleSearchBox);
        this.ConsoleSearchBox.PlaceholderText = this.LocText("FilterLogsPlaceholder", "Filter logs...");
        this.ConsoleSearchBox.Width = 185.0f;
        this.ConsoleSearchBox.Height = 22.0f;
        this.ConsoleSearchBox.Padding = new Thickness(7.0f, 1.0f, 7.0f, 1.0f);
        this.ConsoleSearchBox.FontSize = 11.0f;
        this.ConsoleSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._consoleSearchText = self.ConsoleSearchBox.Text == null ? "" : self.ConsoleSearchBox.Text.Trim().ToLower();
            self.RebuildConsoleRows();
            self.RebuildBottomProblemsRows();
            self.RebuildValidatorRows();
        };

        conHeader.AddItem(this._btnConModeConsole);
        conHeader.AddItem(this._btnConModeProblems);
        conHeader.AddItem(this.MakeToolbarSeparator());
        conHeader.AddItem(this._btnConAll);
        conHeader.AddItem(this._btnConInfo);
        conHeader.AddItem(this._btnConWarn);
        conHeader.AddItem(this._btnConError);
        conHeader.AddItem(this.MakeToolbarSeparator());
        conHeader.AddItem(this._btnConCollapse);
        conHeader.AddItem(this._btnConClear);

        this._consoleLogScroll = new ScrollViewer();
        UIElement.SetGridRow(this._consoleLogScroll, 1);
        var conInner = new StackPanel();
        conInner.Orientation = Orientation.Vertical;
        conInner.Spacing = 2.0f;
        conInner.Margin = new Thickness(6.0f, 3.0f, 6.0f, 4.0f);
        this.ConsoleOutput = new TextBlock("AeroStudio Ready");
        this.ConsoleOutput.FontSize = 11.0f;
        this.ConsoleOutput.Visibility = Visibility.Collapsed;
        this.BindThemeForeground(this.ConsoleOutput, "Theme.TextMuted");
        this.ConsoleLogList = new StackPanel();
        this._consoleRowsProcessed = 0;
        this.ConsoleLogList.Orientation = Orientation.Vertical;
        this.ConsoleLogList.Spacing = 2.0f;
        conInner.AddChild(this.ConsoleOutput);
        conInner.AddChild(this.ConsoleLogList);
        this._consoleLogScroll.Content = conInner;

        this._consoleProblemsScroll = new ScrollViewer();
        this._consoleProblemsScroll.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this._consoleProblemsScroll, 1);
        this._bottomProblemsList = new StackPanel();
        this._bottomProblemsList.Orientation = Orientation.Vertical;
        this._bottomProblemsList.Spacing = 2.0f;
        this._bottomProblemsList.Margin = new Thickness(6.0f);
        this._consoleProblemsScroll.Content = this._bottomProblemsList;

        conHost.AddChild(conHeader);
        conHost.AddChild(this._consoleLogScroll);
        conHost.AddChild(this._consoleProblemsScroll);
        this.RebuildBottomProblemsRows();
        return conHost;
    }

    public void SetConsoleBottomMode(bool showProblems) {
        this._consoleShowProblems = showProblems;
        if (this._consoleLogScroll != null) {
            this._consoleLogScroll.Visibility = showProblems ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._consoleProblemsScroll != null) {
            this._consoleProblemsScroll.Visibility = showProblems ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnConModeConsole != null) {
            this.BindThemeBackground(this._btnConModeConsole, !showProblems ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnConModeConsole, !showProblems ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        this.UpdateProblemsTabBadgeVisual();
    }

    public void OpenBottomProblemsPane() {
        this.SetConsoleBottomMode(true);
        this.HostSetDiagnosticsFilter("console");
        if (this.MainDock != null) {
            this.MainDock.ActivatePane("diagnostics");
        }
    }

    public void HostSetScriptDiagnosticsFile(string relPath) {
        this._scrDiagFilePath = relPath == null ? "" : relPath;
    }

    public void UpdateProblemsTabBadgeVisual() {
        int diagCount = this._scrDiagMsgs != null ? this._scrDiagMsgs.Length : 0;
        bool hasErr = diagCount > 0;
        if (this._btnConModeProblems != null) {
            bool active = this._consoleShowProblems;
            this.BindThemeBackground(this._btnConModeProblems, active ? (hasErr ? "Theme.Danger" : "Theme.Accent") : "Theme.BgInput");
            string ic = hasErr ? "error" : "check";
            string icKey = active ? "Theme.TextOnAccent" : (hasErr ? "Theme.Danger" : "Theme.Success");
            string txKey = active ? "Theme.TextOnAccent" : (hasErr ? "Theme.Danger" : "Theme.TextSecondary");
            this.SetIconChipContent(this._btnConModeProblems, ic, "Problems " + EditorMath.IntToStr(diagCount), icKey, txKey, 11.0f);
        }
        if (this._btnCodeDiagBadge != null) {
            this.BindThemeBackground(this._btnCodeDiagBadge, hasErr ? "Theme.BgInput" : "Theme.Transparent");
            this.SetIconChipContent(
                this._btnCodeDiagBadge,
                hasErr ? "error" : "check",
                hasErr ? (EditorMath.IntToStr(diagCount) + " Problems") : "0 Problems",
                hasErr ? "Theme.Danger" : "Theme.Success",
                hasErr ? "Theme.Danger" : "Theme.TextMuted",
                10.5f);
        }
        if (this._btnScriptCtxDiagBadge != null) {
            this.BindThemeBackground(this._btnScriptCtxDiagBadge, hasErr ? "Theme.BgInput" : "Theme.BgSurface");
            this.BindThemeBorder(this._btnScriptCtxDiagBadge, hasErr ? "Theme.Danger" : "Theme.BorderSubtle");
            this.SetIconChipContent(
                this._btnScriptCtxDiagBadge,
                hasErr ? "error" : "check",
                EditorMath.IntToStr(diagCount),
                hasErr ? "Theme.Danger" : "Theme.Success",
                hasErr ? "Theme.Danger" : "Theme.Success",
                10.5f);
        }
    }

    public void RebuildBottomProblemsRows() {
        this.UpdateProblemsTabBadgeVisual();
        if (this._bottomProblemsList == null) { return; }
        this.ClearPanelChildrenSafely(this._bottomProblemsList);
        var self = this;
        int total = this._scrDiagMsgs != null ? this._scrDiagMsgs.Length : 0;
        if (total == 0) {
            var okRow = new StackPanel();
            okRow.Orientation = Orientation.Horizontal;
            okRow.Spacing = 6.0f;
            okRow.Margin = new Thickness(4.0f, 6.0f, 4.0f, 4.0f);
            okRow.AddChild(this.MakeVectorIcon("check", 13.0f, "Theme.Success"));
            var okTb = new TextBlock(this.LocText("CtxNoDiagnostics", "No problems detected in active script."));
            okTb.FontSize = 11.5f;
            okTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(okTb, "Theme.Success");
            okRow.AddChild(okTb);
            this._bottomProblemsList.AddChild(okRow);
            return;
        }
        string q = this._consoleSearchText == null ? "" : this._consoleSearchText;
        string fileLbl = (this._scrDiagFilePath != null && this._scrDiagFilePath.Length > 0) ? this._scrDiagFilePath : "Active Script";
        for (int i = 0; i < total; i += 1) {
            int ln = this._scrDiagLines[i];
            int col = this._scrDiagCols[i];
            string msg = this._scrDiagMsgs[i] == null ? "" : this._scrDiagMsgs[i];
            if (q.Length > 0 && !msg.ToLower().Contains(q) && !fileLbl.ToLower().Contains(q)) {
                continue;
            }
            int capLn = ln;
            int capCol = col;
            var rowCard = new Border();
            rowCard.CornerRadius = new CornerRadius(3.0f);
            rowCard.Padding = new Thickness(6.0f, 4.0f, 8.0f, 4.0f);
            rowCard.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
            rowCard.Background = Brushes.Transparent();
            this.BindThemeBorder(rowCard, "Theme.BorderSubtle");
            Border capRow = rowCard;
            rowCard.AddStateInvalidatedHook(() => {
                capRow.Background = capRow.IsMouseOver ? self.ThemeBrush("Theme.BgHover") : Brushes.Transparent();
            });
            rowCard.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                self.HostActivateDockPane("script");
                string enc = self.EncodePayloadPair("codeLine", EditorMath.IntToStr(capLn)) +
                             self.EncodePayloadPair("codeCol", EditorMath.IntToStr(capCol));
                self.DispatchCommand("code_goto_line", enc);
                if (e != null) { e.Handled = true; }
            };

            var rowGrid = new Grid();
            rowGrid.SetColumnDefinitions("18,*,Auto");
            rowGrid.ColumnSpacing = 6.0f;

            Path sevIc = this.MakeVectorIcon("error", 12.0f, "Theme.Danger");
            UIElement.SetGridColumn(sevIc, 0);

            var msgTb = new TextBlock(msg);
            msgTb.FontSize = 11.0f;
            msgTb.TextWrapping = TextWrapping.Wrap;
            msgTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(msgTb, "Theme.TextPrimary");
            UIElement.SetGridColumn(msgTb, 1);

            var locTb = new TextBlock(fileLbl + "  [" + EditorMath.IntToStr(ln) + ":" + EditorMath.IntToStr(col) + "]");
            locTb.FontSize = 10.5f;
            locTb.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
            locTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(locTb, "Theme.TextMuted");
            UIElement.SetGridColumn(locTb, 2);

            rowGrid.AddChild(sevIc);
            rowGrid.AddChild(msgTb);
            rowGrid.AddChild(locTb);
            rowCard.Child = rowGrid;
            this._bottomProblemsList.AddChild(rowCard);
        }
    }

    private Grid BuildProfilerPane() {
        var self = this;
        var profHost = new Grid();
        profHost.SetRowDefinitions("34,Auto,24,*,24");

        var profHeader = this.MakeStandardToolBar();
        UIElement.SetGridRow(profHeader, 0);

        this._btnProfCapture = this.MakeTinyButton("Capture", "Capture Deterministic RSBS World Snapshot", "Theme.BgInput", "Theme.TextSecondary", "profiler_capture");
        this.SetDualIconButtonContent(this._btnProfCapture, "capture", "BtnCapture", "Capture", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnProfPrev = this.MakeIconButton("rewind", "Rewind Play World to Previous Snapshot", "Theme.BgInput", "Theme.TextSecondary", "profiler_rewind_prev");
        this._btnProfLatest = this.MakeIconButton("latest", "Rewind Play World to Latest Snapshot", "Theme.BgInput", "Theme.TextSecondary", "profiler_rewind_latest");
        this._btnProfClear = this.MakeIconButton("trash", "Clear Recorded RSBS Snapshots", "Theme.BgInput", "Theme.Danger", "profiler_clear");
        this._btnProfSetBaseline = this.MakeTinyButton("Set A", "Set Snapshot Diff Baseline A", "Theme.BgInput", "Theme.TextSecondary", "profiler_set_baseline_a");
        this.SetDualIconButtonContent(this._btnProfSetBaseline, "baseline", "BtnSetBaselineA", "Set A", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnProfDiff = this.MakeTinyButton("Diff A->Cur", "Compute Deterministic Field-Level Diff", "Theme.BgInput", "Theme.TextSecondary", "profiler_diff_a_to_current");
        this.SetDualIconButtonContent(this._btnProfDiff, "diff", "BtnDiffSnapshots", "Diff A->Cur", "Theme.Purple", "Theme.TextSecondary", 11.5f);

        profHeader.AddItem(this._btnProfCapture);
        profHeader.AddItem(this.MakeToolbarSeparator());
        profHeader.AddItem(this._btnProfPrev);
        profHeader.AddItem(this._btnProfLatest);
        profHeader.AddItem(this._btnProfClear);
        profHeader.AddItem(this.MakeToolbarSeparator());
        profHeader.AddItem(this._btnProfSetBaseline);
        profHeader.AddItem(this._btnProfDiff);

        this.ProfilerStatsText = new TextBlock("No completed frame samples yet");
        this.ProfilerStatsText.TextWrapping = TextWrapping.Wrap;
        this.ProfilerStatsText.FontSize = 11.0f;
        this.BindThemeForeground(this.ProfilerStatsText, "Theme.TextSecondary");
        this.ProfilerStatsText.Margin = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(this.ProfilerStatsText, 1);

        this.ProfilerRewindSlider = new Slider();
        this.ProfilerRewindSlider.Minimum = 0.0f;
        this.ProfilerRewindSlider.Maximum = 0.0f;
        this.ProfilerRewindSlider.Value = 0.0f;
        this.ProfilerRewindSlider.Margin = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        UIElement.SetGridRow(this.ProfilerRewindSlider, 2);
        this.ProfilerRewindSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressSliderEvents) {
                self.DispatchCommand("profiler_rewind_index", self.EncodePayloadPair("rewindIndex", EditorMath.IntToStr(EditorMath.RoundToInt(e.NewValue))));
            }
        };

        this.ProfilerChartCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderProfilerChart(dc);
        });
        UIElement.SetGridRow(this.ProfilerChartCanvas, 3);

        this.ProfilerDiffText = new TextBlock("RSBS Diff: no baseline compared yet");
        this.ProfilerDiffText.FontSize = 11.0f;
        this.BindThemeForeground(this.ProfilerDiffText, "Theme.TextMuted");
        this.ProfilerDiffText.Margin = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(this.ProfilerDiffText, 4);

        profHost.AddChild(profHeader);
        profHost.AddChild(this.ProfilerStatsText);
        profHost.AddChild(this.ProfilerRewindSlider);
        profHost.AddChild(this.ProfilerChartCanvas);
        profHost.AddChild(this.ProfilerDiffText);
        return profHost;
    }

    private Grid BuildDebuggerPane() {
        var self = this;
        var dbgHost = new Grid();
        dbgHost.SetRowDefinitions("34,28,*");

        var dbgHeader = this.MakeStandardToolBar();
        UIElement.SetGridRow(dbgHeader, 0);

        this._btnDbgContinue = this.MakeIconButton("continue", "Resume Script Execution (F5)", "Theme.BgInput", "Theme.Success", "dbg_continue");
        this._btnDbgPause = this.MakeIconButton("pause", "Pause Script Execution", "Theme.BgInput", "Theme.Warning", "dbg_pause");
        this._btnDbgStepOver = this.MakeIconButton("step_over", "Step Over Current Line (F10)", "Theme.BgInput", "Theme.AccentHover", "dbg_step_over");
        this._btnDbgStepInto = this.MakeIconButton("step_into", "Step Into Call (F11)", "Theme.BgInput", "Theme.AccentHover", "dbg_step_into");
        this._btnDbgStepOut = this.MakeIconButton("step_out", "Step Out of Frame (Shift+F11)", "Theme.BgInput", "Theme.AccentHover", "dbg_step_out");
        this._btnDbgDap = this.MakeTinyButton("DAP", "Start / Stop Embedded DAP Server", "Theme.BgInput", "Theme.TextSecondary", "dbg_toggle_dap");
        this.SetIconChipContent(this._btnDbgDap, "dap", "DAP", "Theme.Info", "Theme.TextSecondary", 11.5f);
        this.DebugStatusText = new TextBlock("IDLE | BPs: 0");
        this.DebugStatusText.FontSize = 11.0f;
        this.BindThemeForeground(this.DebugStatusText, "Theme.AccentHover");
        this.DebugStatusText.VerticalAlignment = VerticalAlignment.Center;
        this.DebugStatusText.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);

        dbgHeader.AddItem(this._btnDbgContinue);
        dbgHeader.AddItem(this._btnDbgPause);
        dbgHeader.AddItem(this.MakeToolbarSeparator());
        dbgHeader.AddItem(this._btnDbgStepOver);
        dbgHeader.AddItem(this._btnDbgStepInto);
        dbgHeader.AddItem(this._btnDbgStepOut);
        dbgHeader.AddItem(this.MakeToolbarSeparator());
        dbgHeader.AddItem(this._btnDbgDap);
        dbgHeader.AddItem(this.DebugStatusText);

        var watchRow = new Grid();
        watchRow.SetColumnDefinitions("*,auto,220");
        watchRow.Margin = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        UIElement.SetGridRow(watchRow, 1);

        this.DebugWatchBox = new TextBox();
        this.StyleStudioTextBox(this.DebugWatchBox);
        this.DebugWatchBox.PlaceholderText = "Watch expression (e.g. speed)...";
        this.DebugWatchBox.Height = 22.0f;
        this.DebugWatchBox.FontSize = 11.0f;
        UIElement.SetGridColumn(this.DebugWatchBox, 0);
        this.DebugWatchBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e != null && e.Key == KeyCode.Enter && self.DebugWatchBox != null) {
                self.DispatchCommand("dbg_eval_watch", self.EncodePayloadPair("watchExpr", self.DebugWatchBox.Text == null ? "" : self.DebugWatchBox.Text));
            }
        };

        this._btnDbgEval = this.MakeTinyButton("Eval", "Evaluate Watch Expression", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnDbgEval, "eval", "BtnDbgEval", "Eval", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        UIElement.SetGridColumn(this._btnDbgEval, 1);
        this._btnDbgEval.Click += (object s, RoutedEventArgs e) => {
            string expr = self.DebugWatchBox != null && self.DebugWatchBox.Text != null ? self.DebugWatchBox.Text : "";
            self.DispatchCommand("dbg_eval_watch", self.EncodePayloadPair("watchExpr", expr));
        };

        this.DebugWatchResultText = new TextBlock("Watch: -");
        this.DebugWatchResultText.FontSize = 11.0f;
        this.BindThemeForeground(this.DebugWatchResultText, "Theme.TextSecondary");
        this.DebugWatchResultText.VerticalAlignment = VerticalAlignment.Center;
        this.DebugWatchResultText.Margin = new Thickness(8.0f, 0.0f, 0.0f, 0.0f);
        UIElement.SetGridColumn(this.DebugWatchResultText, 2);

        watchRow.AddChild(this.DebugWatchBox);
        watchRow.AddChild(this._btnDbgEval);
        watchRow.AddChild(this.DebugWatchResultText);

        var listsGrid = new Grid();
        listsGrid.SetColumnDefinitions("*,*");
        UIElement.SetGridRow(listsGrid, 2);

        var stackScroll = new ScrollViewer();
        UIElement.SetGridColumn(stackScroll, 0);
        this.DebugCallStackList = new StackPanel();
        this.DebugCallStackList.Orientation = Orientation.Vertical;
        this.DebugCallStackList.Spacing = 2.0f;
        this.DebugCallStackList.Margin = new Thickness(6.0f);
        stackScroll.Content = this.DebugCallStackList;

        var localsScroll = new ScrollViewer();
        UIElement.SetGridColumn(localsScroll, 1);
        this.DebugLocalsList = new StackPanel();
        this.DebugLocalsList.Orientation = Orientation.Vertical;
        this.DebugLocalsList.Spacing = 2.0f;
        this.DebugLocalsList.Margin = new Thickness(6.0f);
        localsScroll.Content = this.DebugLocalsList;

        listsGrid.AddChild(stackScroll);
        listsGrid.AddChild(localsScroll);

        dbgHost.AddChild(dbgHeader);
        dbgHost.AddChild(watchRow);
        dbgHost.AddChild(listsGrid);
        return dbgHost;
    }

    public void HostSetConsoleText(string line) {
        if (this.ConsoleOutput != null) {
            this.ConsoleOutput.Text = line == null ? "" : line;
        }
    }

    public void AppendConsoleInternal(int sev, string src, string msg) {
        this._consoleSevs.Push(sev);
        this._consoleSources.Push(src == null ? "" : src);
        this._consoleMsgs.Push(msg == null ? "" : msg);
        if (this._consoleSevs.Length > 400) {
            int start = this._consoleSevs.Length - 300;
            var nSev = new int[0];
            var nSrc = new string[0];
            var nMsg = new string[0];
            for (int i = start; i < this._consoleSevs.Length; i += 1) {
                nSev.Push(this._consoleSevs[i]);
                nSrc.Push(this._consoleSources[i]);
                nMsg.Push(this._consoleMsgs[i]);
            }
            this._consoleSevs = nSev;
            this._consoleSources = nSrc;
            this._consoleMsgs = nMsg;
            this._consoleRowsProcessed = 0;
        }
    }

    public void HostAddConsoleEntry(int severity, string source, string message) {
        this.AppendConsoleInternal(severity, source, message);
        this.HostSetConsoleText("[" + (source == null ? "Studio" : source) + "] " + (message == null ? "" : message));
        this.UpdateConsoleRows();
    }

    public void HostAppendConsoleEntry(int severity, string source, string message) {
        this.HostAddConsoleEntry(severity, source, message);
    }

    public void HostClearConsole() {
        this._consoleSevs = new int[0];
        this._consoleSources = new string[0];
        this._consoleMsgs = new string[0];
        if (this.ConsoleOutput != null) { this.ConsoleOutput.Text = "Console cleared"; }
        this.RebuildConsoleRows();
        if (this.ConsoleLogList == null) { this.UpdateConsoleFilterCounts(0, 0, 0); }
    }

    private void UpdateConsoleFilterCounts(int infoCount, int warnCount, int errCount) {
        if (this._btnConInfo != null) {
            bool on = this._consoleSeverityFilter == 0;
            this.SetIconChipContent(this._btnConInfo, "info", EditorMath.IntToStr(infoCount), on ? "Theme.TextOnAccent" : "Theme.AccentHover", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnConWarn != null) {
            bool on = this._consoleSeverityFilter == 1;
            this.SetIconChipContent(this._btnConWarn, "warning", EditorMath.IntToStr(warnCount), on ? "Theme.TextOnAccent" : "Theme.Warning", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnConError != null) {
            bool on = this._consoleSeverityFilter == 2;
            this.SetIconChipContent(this._btnConError, "error", EditorMath.IntToStr(errCount), on ? "Theme.TextOnAccent" : "Theme.Danger", on ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        }
        this.UpdateDiagnosticsSummaryBadge();
    }

    public void UpdateDiagnosticsSummaryBadge() {
        int conErr = 0;
        int conWarn = 0;
        if (this._consoleSevs != null) {
            for (int i = 0; i < this._consoleSevs.Length; i += 1) {
                if (this._consoleSevs[i] == 2) { conErr += 1; }
                else if (this._consoleSevs[i] == 1) { conWarn += 1; }
            }
        }
        int totErr = conErr + this._valErrorCount;
        int totWarn = conWarn + this._valWarningCount;
        if (this._diagSummaryBadge != null) {
            this._diagSummaryBadge.Text = EditorMath.IntToStr(totErr) + " Errors | " + EditorMath.IntToStr(totWarn) + " Warnings";
            this.BindThemeForeground(this._diagSummaryBadge, totErr > 0 ? "Theme.Danger" : (totWarn > 0 ? "Theme.Warning" : "Theme.Success"));
        }
        this.SyncUnifiedDiagnosticsHeaderPills(totErr, totWarn);
    }

    public void SetConsoleFilter(int sevFilter) {
        this._consoleSeverityFilter = sevFilter;
        this.BindThemeBackground(this._btnConAll, sevFilter == -1 ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(this._btnConAll, sevFilter == -1 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.BindThemeBackground(this._btnConInfo, sevFilter == 0 ? "Theme.Info" : "Theme.BgInput");
        this.BindThemeBackground(this._btnConWarn, sevFilter == 1 ? "Theme.Warning" : "Theme.BgInput");
        this.BindThemeBackground(this._btnConError, sevFilter == 2 ? "Theme.Danger" : "Theme.BgInput");
        this.RebuildConsoleRows();
    }

    public void ToggleConsoleCollapse() {
        this._consoleCollapse = !this._consoleCollapse;
        if (this._btnConCollapse != null) {
            this.ApplyFlatIconToggleVisual(this._btnConCollapse, "collapse", this._consoleCollapse, 12.5f);
        }
        this.SyncUnifiedDiagnosticsCollapseVisual();
        this.RebuildConsoleRows();
    }

    public void HostSetConsoleFilter(int sevFilter, bool collapse, string searchText) {
        this._consoleCollapse = collapse;
        this._consoleSearchText = searchText == null ? "" : searchText.Trim().ToLower();
        if (this._btnConCollapse != null) {
            this.ApplyFlatIconToggleVisual(this._btnConCollapse, "collapse", collapse, 12.5f);
        }
        this.SyncUnifiedDiagnosticsCollapseVisual();
        this.SetConsoleFilter(sevFilter);
    }

    public int ConsoleEntryCount() {
        return this._consoleSevs != null ? this._consoleSevs.Length : 0;
    }

    public int ConsoleVisibleRowCount() {
        return this.ConsoleLogList != null ? this.ConsoleLogList.ChildCount() : 0;
    }

    public void RebuildConsoleRows() {
        this._consoleRowsProcessed = 0;
        this.UpdateConsoleRows();
    }

    private void UpdateConsoleRows() {
        if (this.ConsoleLogList == null) { return; }
        if (this._consoleRowsProcessed == 0) {
            this.ClearPanelChildrenSafely(this.ConsoleLogList);
            this._consoleLastRowKey = "";
            this._consoleLastRepeatBadge = null;
            this._consoleLastRepeatCount = 1;
        }
        string q = this._consoleSearchText == null ? "" : this._consoleSearchText;
        int infoCount = 0;
        int warnCount = 0;
        int errCount = 0;

        for (int i = 0; i < this._consoleSevs.Length; i += 1) {
            int sev = this._consoleSevs[i];
            if (sev == 2) { errCount += 1; }
            else if (sev == 1) { warnCount += 1; }
            else { infoCount += 1; }
            if (i < this._consoleRowsProcessed) { continue; }
            if (this._consoleSeverityFilter >= 0 && sev != this._consoleSeverityFilter) { continue; }
            string src = this._consoleSources[i] == null ? "" : this._consoleSources[i];
            string msg = this._consoleMsgs[i] == null ? "" : this._consoleMsgs[i];
            if (q.Length > 0 && !src.ToLower().Contains(q) && !msg.ToLower().Contains(q)) { continue; }

            string key = EditorMath.IntToStr(sev) + "|" + src + "|" + msg;
            if (this._consoleCollapse && key == this._consoleLastRowKey) {
                this._consoleLastRepeatCount += 1;
                if (this._consoleLastRepeatBadge != null) {
                    this._consoleLastRepeatBadge.Text = "×" + EditorMath.IntToStr(this._consoleLastRepeatCount);
                    this._consoleLastRepeatBadge.Visibility = Visibility.Visible;
                }
                continue;
            }
            this._consoleLastRowKey = key;
            this._consoleLastRepeatCount = 1;

            string tag = sev == 2 ? "ERR" : (sev == 1 ? "WARN" : "INF");
            string pillBg = sev == 2 ? "Theme.Danger" : (sev == 1 ? "Theme.Warning" : "Theme.BgInput");
            string pillFg = (sev == 2 || sev == 1) ? "Theme.TextOnAccent" : "Theme.TextMuted";
            string msgTok = sev == 2 ? "Theme.Danger" : (sev == 1 ? "Theme.Warning" : "Theme.TextSecondary");

            string capSrc = src == null ? "" : src;
            string capMsg = msg == null ? "" : msg;

            var rowBorder = new Border();
            rowBorder.Background = Brushes.Transparent();
            rowBorder.BorderThickness = new Thickness(0.0f);
            rowBorder.CornerRadius = new CornerRadius(0.0f);
            rowBorder.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);

            var rowStack = new StackPanel();
            rowStack.Orientation = Orientation.Horizontal;
            rowStack.Spacing = 6.0f;

            var pill = new Border();
            pill.CornerRadius = new CornerRadius(3.0f);
            pill.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
            pill.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeBackground(pill, pillBg);
            var pillTxt = new TextBlock(tag);
            pillTxt.FontSize = 9.5f;
            pillTxt.FontWeight = "Bold";
            this.BindThemeForeground(pillTxt, pillFg);
            pill.Child = pillTxt;
            rowStack.AddChild(pill);

            var repTxt = new TextBlock("");
            repTxt.FontSize = 9.5f;
            repTxt.FontWeight = "Bold";
            repTxt.VerticalAlignment = VerticalAlignment.Center;
            repTxt.Visibility = Visibility.Collapsed;
            this.BindThemeForeground(repTxt, "Theme.AccentHover");
            this._consoleLastRepeatBadge = repTxt;
            rowStack.AddChild(repTxt);

            var row = new TextBlock("[" + capSrc + "] " + capMsg);
            row.FontSize = 11.0f;
            row.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
            row.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(row, msgTok);
            rowStack.AddChild(row);

            var self = this;
            rowBorder.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (!self.NavigateConsoleDiagnostic(capSrc, capMsg) && self.ConsoleSearchBox != null) {
                    self.ConsoleSearchBox.Focus();
                }
            };
            rowBorder.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
                if (self.ConsoleSearchBox != null && !(InputDispatcher.FocusedElement() is Button)) {
                    self.ConsoleSearchBox.Focus();
                }
            };
            rowBorder.Child = rowStack;
            this.ConsoleLogList.AddChild(rowBorder);
        }
        this._consoleRowsProcessed = this._consoleSevs.Length;
        this.UpdateConsoleFilterCounts(infoCount, warnCount, errCount);
    }

    private int ExtractFirstLineNumberFromDiagnostic(string msg) {
        if (msg == null || msg.Length == 0) { return 1; }
        for (int i = 0; i + 1 < msg.Length; i += 1) {
            string ch = msg.Substring(i, 1);
            if ((ch == "L" || ch == "l" || ch == "(" || ch == ":") && ParseUtil.DigitValue(msg.Substring(i + 1, 1)) >= 0) {
                int j = i + 1;
                int acc = 0;
                while (j < msg.Length) {
                    int d = ParseUtil.DigitValue(msg.Substring(j, 1));
                    if (d < 0) { break; }
                    acc = acc * 10 + d;
                    j += 1;
                }
                if (acc >= 1) { return acc; }
            }
        }
        return 1;
    }

    public bool NavigateConsoleDiagnostic(string src, string msg) {
        string lowSrc = src == null ? "" : src.ToLower();
        string lowMsg = msg == null ? "" : msg.ToLower();
        int ln = this.ExtractFirstLineNumberFromDiagnostic(msg);
        if (lowSrc.Contains("xaml") || lowMsg.Contains(".xaml")) {
            this.HostActivateDockPane("xaml");
            if (this.XamlCodeWorkbench != null) {
                this.XamlCodeWorkbench.SetCaretPosition(EditorMath.Maxi(0, ln - 1), 0);
                this.XamlCodeWorkbench.ActiveExecutionLine = ln;
            }
            return true;
        }
        if (lowSrc.Contains("script") || lowSrc.Contains("compile") || lowSrc.Contains("reload") || lowMsg.Contains(".rs")) {
            string enc = this.EncodePayloadPair("codeLine", EditorMath.IntToStr(ln)) +
                         this.EncodePayloadPair("codeCol", "1");
            this.DispatchCommand("code_goto_line", enc);
            return true;
        }
        return false;
    }

    public void HostSetStatusTelemetry(string perfLine) {
        if (this.StatusPerfText != null) {
            this.StatusPerfText.Text = perfLine == null ? "" : perfLine;
        }
    }

    public void HostBeginProfilerChart() {
        this._profSampleCount = 0;
    }

    public void HostAddProfilerSample(float simMs, float worldMs, float uiMs, float tailMs) {
        int i = this._profSampleCount;
        if (i == this._profSimMs.Length) {
            this._profSimMs.Push(simMs);
            this._profWorldMs.Push(worldMs);
            this._profUiMs.Push(uiMs);
            this._profTailMs.Push(tailMs);
        } else {
            this._profSimMs[i] = simMs;
            this._profWorldMs[i] = worldMs;
            this._profUiMs[i] = uiMs;
            this._profTailMs[i] = tailMs;
        }
        this._profSampleCount = i + 1;
    }

    public void HostCommitProfilerChart() {
        if (this.ProfilerChartCanvas != null) {
            this.ProfilerChartCanvas.InvalidateDraw();
        }
    }

    public void RenderProfilerChart(DrawingContext dc) {
        if (dc == null) { return; }
        this.ProfilerChartDrawCount += 1;
        float w = this.ProfilerChartCanvas != null && this.ProfilerChartCanvas.ActualWidth > 40.0f ? this.ProfilerChartCanvas.ActualWidth : 640.0f;
        float h = this.ProfilerChartCanvas != null && this.ProfilerChartCanvas.ActualHeight > 30.0f ? this.ProfilerChartCanvas.ActualHeight : 110.0f;

        uint bgRgba = this.ThemeRgba("Theme.BgCanvas", 255u);
        uint simRgba = this.ThemeRgba("Theme.AccentHover", 255u);
        uint worldRgba = this.ThemeRgba("Theme.Success", 255u);
        uint uiRgba = this.ThemeRgba("Theme.Warning", 255u);
        uint tailRgba = this.ThemeRgba("Theme.Purple", 255u);
        dc.FillRect(0.0f, 0.0f, w, h, bgRgba, -1);

        int n = this._profSampleCount;
        if (n <= 0) { return; }
        float maxTotal = 16.67f;
        for (int i = 0; i < n; i += 1) {
            float tot = this._profSimMs[i] + this._profWorldMs[i] + this._profUiMs[i] + this._profTailMs[i];
            if (tot > maxTotal) { maxTotal = tot; }
        }
        float barW = Math.Maxf(2.0f, w / (float)EditorMath.Maxi(n, 60));
        for (int i = 0; i < n; i += 1) {
            float bx = (float)i * barW;
            float sH = (this._profSimMs[i] / maxTotal) * (h - 6.0f);
            float wH = (this._profWorldMs[i] / maxTotal) * (h - 6.0f);
            float uH = (this._profUiMs[i] / maxTotal) * (h - 6.0f);
            float tH = (this._profTailMs[i] / maxTotal) * (h - 6.0f);
            float curY = h - 2.0f;
            if (sH > 0.5f) { curY -= sH; dc.FillRect(bx, curY, Math.Maxf(1.0f, barW - 1.0f), sH, simRgba, -1); }
            if (wH > 0.5f) { curY -= wH; dc.FillRect(bx, curY, Math.Maxf(1.0f, barW - 1.0f), wH, worldRgba, -1); }
            if (uH > 0.5f) { curY -= uH; dc.FillRect(bx, curY, Math.Maxf(1.0f, barW - 1.0f), uH, uiRgba, -1); }
            if (tH > 0.5f) { curY -= tH; dc.FillRect(bx, curY, Math.Maxf(1.0f, barW - 1.0f), tH, tailRgba, -1); }
        }
    }

    public void HostSetProfilerDiffReport(int idxA, int idxB, string reportText) {
        if (this.ProfilerDiffText != null) {
            this.ProfilerDiffText.Text = reportText == null ? "" : reportText;
        }
    }

    public void HostSetProfilerState(string summary, int snapCount, int curIdx) {
        if (this.ProfilerStatsText != null) {
            this.ProfilerStatsText.Text = summary == null ? "" : summary;
        }
        if (this.ProfilerRewindSlider != null) {
            this._suppressSliderEvents = true;
            this.ProfilerRewindSlider.Minimum = 0.0f;
            this.ProfilerRewindSlider.Maximum = (float)EditorMath.Maxi(0, snapCount - 1);
            this.ProfilerRewindSlider.Value = (float)EditorMath.Clampi(curIdx, 0, EditorMath.Maxi(0, snapCount - 1));
            this._suppressSliderEvents = false;
        }
    }

    public void OnCodeBreakpointsChanged() {
        if (this.CodeWorkbench == null) { return; }
        string acc = "";
        int totalLines = this.CodeWorkbench.LineCount();
        for (int ln = 1; ln <= totalLines; ln += 1) {
            if (this.CodeWorkbench.HasBreakpoint(ln)) {
                if (acc.Length > 0) { acc = acc + ","; }
                acc = acc + EditorMath.IntToStr(ln);
            }
        }
        this.DispatchCommand("dbg_sync_breakpoints", this.EncodePayloadPair("breakpointLines", acc));
    }

    public void HostSetCodeBreakpoints(string csvLines) {
        if (this.CodeWorkbench == null) { return; }
        var desired = new Dictionary<int, bool>();
        if (csvLines != null && csvLines.Length > 0) {
            string[] parts = csvLines.Split(",");
            for (int i = 0; i < parts.Length; i += 1) {
                int ln = ParseUtil.ParseInt(parts[i].Trim(), 0);
                if (ln > 0) { desired[ln] = true; }
            }
        }
        this._suppressBreakpointEvents = true;
        int totalLines = this.CodeWorkbench.LineCount();
        for (int ln = 1; ln <= totalLines; ln += 1) {
            bool want = desired.ContainsKey(ln);
            bool have = this.CodeWorkbench.HasBreakpoint(ln);
            if (want != have) {
                this.CodeWorkbench.ToggleBreakpoint(ln);
            }
        }
        this._suppressBreakpointEvents = false;
    }

    public void HostSetDebuggerState(bool isPaused, bool dapRunning, int dapPort, string statusText, int activeExecLine1Based) {
        this._dapRunning = dapRunning;
        if (this.DebugStatusText != null) {
            this.DebugStatusText.Text = statusText == null ? "" : statusText;
        }
        this.BindThemeBackground(this._btnDbgDap, dapRunning ? "Theme.Success" : "Theme.Info");
        if (this.CodeWorkbench != null) {
            this.CodeWorkbench.ActiveExecutionLine = activeExecLine1Based > 0 ? activeExecLine1Based : -1;
        }
    }

    public void HostClearDebugCallStack() {
        if (this.DebugCallStackList != null) { this.ClearPanelChildrenSafely(this.DebugCallStackList); }
    }

    public void HostAddDebugFrame(int frameId, string funcName, string sourcePath, int line1Based) {
        if (this.DebugCallStackList == null) { return; }
        string txt = "#" + EditorMath.IntToStr(frameId) + " " +
                     (funcName == null ? "<fn>" : funcName) + " @ " +
                     (sourcePath == null ? "" : sourcePath) + ":" + EditorMath.IntToStr(line1Based);
        var tb = new TextBlock(txt);
        tb.FontSize = 11.0f;
        this.BindThemeForeground(tb, "Theme.TextSecondary");
        this.DebugCallStackList.AddChild(tb);
    }

    public void HostCommitDebugCallStack() {}

    public void HostClearDebugLocals() {
        if (this.DebugLocalsList != null) { this.ClearPanelChildrenSafely(this.DebugLocalsList); }
    }

    public void HostAddDebugLocal(string name, string typeName, string valueText, bool isArgument) {
        if (this.DebugLocalsList == null) { return; }
        string prefix = isArgument ? "[arg] " : "[loc] ";
        var tb = new TextBlock(prefix + (name == null ? "" : name) + " : " + (typeName == null ? "" : typeName) + " = " + (valueText == null ? "" : valueText));
        tb.FontSize = 11.0f;
        this.BindThemeForeground(tb, isArgument ? "Theme.AccentHover" : "Theme.TextSecondary");
        this.DebugLocalsList.AddChild(tb);
    }

    public void HostCommitDebugLocals() {}

    public void HostSetDebugWatchResult(string expr, string val, bool isError) {
        if (this.DebugWatchResultText != null) {
            this.DebugWatchResultText.Text = (expr == null ? "" : expr) + " = " + (val == null ? "" : val);
            this.BindThemeForeground(this.DebugWatchResultText, isError ? "Theme.Danger" : "Theme.Success");
        }
    }
}
