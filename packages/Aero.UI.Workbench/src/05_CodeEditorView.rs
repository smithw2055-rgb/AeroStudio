module Aero.UI.Workbench;
import Aero.UI;
import Aero.Native;
import RealScript.Math;

// ============================================================================
// 4. CodeEditorView (Virtualized Multi-Color Code Workbench + LSP/DAP Hooks)
// ============================================================================

public class CodeDiagnosticItem : DependencyObject {
    public int Line { get; set; } = 1;
    public int Column { get; set; } = 1;
    public int Length { get; set; } = 4;
    public int Severity { get; set; } = 2;
    public string Message { get; set; } = "";

    public CodeDiagnosticItem() {}
    public CodeDiagnosticItem(int line, int col, int len, int severity, string msg) {
        Line = line;
        Column = col;
        Length = len;
        Severity = severity;
        Message = msg == null ? "" : msg;
    }
}

public class CodeEditorView : Control {
    private string[] _lines;
    private string _language = "rs";
    private string _themeMode = "DarkSlate";
    private bool _isReadOnly = false;
    private float _lineHeight = 20.0f;
    private float _gutterWidth = 48.0f;
    private int _scrollFirstLine = 0;
    private float _scrollOffsetX = 0.0f;
    private int _caretLine = 0;
    private int _caretCol = 0;
    private int _anchorLine = 0;
    private int _anchorCol = 0;
    private bool _isDragSelecting = false;
    private int _activeExecLine = -1;
    private Dictionary<int, bool> _breakpoints;
    private CodeDiagnosticItem[] _diagnostics;
    private string[] _completions;
    private int _completionIndex = 0;
    private bool _completionVisible = false;

    // Horizontal content width cache & interactive scrollbar drag state
    private float _cachedContentPixelWidth = 0.0f;
    private bool _contentWidthDirty = true;
    private float _lastMeasuredFontSize = -1.0f;
    private string _lastMeasuredFontFamily = "";
    private bool _draggingVScroll = false;
    private bool _draggingHScroll = false;
    private float _vScrollGrabOffset = 0.0f;
    private float _hScrollGrabOffset = 0.0f;
    private bool _hoverVScroll = false;
    private bool _hoverHScroll = false;

    // Lightweight gutter folding state
    private Dictionary<int, int> _foldEndByStart;
    private Dictionary<int, bool> _foldedStarts;
    private int[] _foldedLineList;
    private int[] _visibleDocLines;

    // Inline Find & Replace overlay bar state
    private Grid _hostGrid;
    private CustomDrawElement _canvas;
    private Border _findBar;
    private Grid _replaceRow;
    private TextBox _findBox;
    private TextBox _replaceBox;
    private TextBlock _findCountText;
    private Path _toggleReplaceChevron;
    private bool _findBarOpen = false;
    private bool _findWithReplace = false;
    private bool _syncingFindInputs = false;
    private string _findQuery = "";
    private string _replaceQuery = "";
    private int[] _findMatchLines;
    private int[] _findMatchCols;
    private int[] _findMatchLens;
    private int _activeFindMatchIdx = -1;

    // Local Token-Coalesced Text Undo / Redo Stack
    private string[] _undoTexts;
    private int[] _undoCaretLines;
    private int[] _undoCaretCols;
    private string[] _redoTexts;
    private int[] _redoCaretLines;
    private int[] _redoCaretCols;
    private int _lastUndoEditKind = 0;
    private bool _suppressUndoSnapshot = false;
    public bool EmitEmptyTextChangedPayload = false;

    public event TextChangedEventHandler TextChanged;
    public event EventHandler SaveRequested;
    public event EventHandler CaretMoved;
    public event EventHandler BreakpointsChanged;

    public CodeEditorView() : base() {
        Focusable = true;
        ClipToBounds = true;
        FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        FontSize = 13.0f;
        Background = new SolidColorBrush("#FF1E1E1E");
        SetResourceReference("Background", "Theme.BgPanel");
        BorderBrush = new SolidColorBrush("#FF333337");
        SetResourceReference("BorderBrush", "Theme.Border");
        BorderThickness = new Thickness(1.0f);

        _lines = new string[1];
        _lines[0] = "";
        _breakpoints = new Dictionary<int, bool>();
        _diagnostics = new CodeDiagnosticItem[0];
        _completions = new string[0];
        _foldEndByStart = new Dictionary<int, int>();
        _foldedStarts = new Dictionary<int, bool>();
        _foldedLineList = new int[0];
        _visibleDocLines = new int[1];
        _visibleDocLines[0] = 0;
        _findMatchLines = new int[0];
        _findMatchCols = new int[0];
        _findMatchLens = new int[0];
        _undoTexts = new string[0];
        _undoCaretLines = new int[0];
        _undoCaretCols = new int[0];
        _redoTexts = new string[0];
        _redoCaretLines = new int[0];
        _redoCaretCols = new int[0];

        _hostGrid = new Grid();
        AddChild(_hostGrid);

        CodeEditorView self = this;
        _canvas = new CustomDrawElement((DrawingContext dc) => { self.RenderCodeCanvas(dc); });
        _canvas.IsHitTestVisible = false;
        _hostGrid.AddChild(_canvas);

        BuildFindBarVisuals();
    }

    public override string GetTypeName() { return "CodeEditorView"; }

    public void SetThemeMode(string themeId) {
        _themeMode = (themeId == null || themeId.Length == 0) ? "DarkSlate" : themeId;
        InvalidateEditor();
    }

    private Button MakeFindBarIconButton(string svgData, float strokeW, float iconPx, string tipText) {
        var btn = new Button();
        var ic = new Path(svgData);
        ic.Width = iconPx;
        ic.Height = iconPx;
        ic.Stretch = Stretch.Uniform;
        ic.StrokeThickness = strokeW;
        ic.Stroke = new SolidColorBrush("#FFECECEC");
        ic.SetResourceReference("Stroke", "Theme.TextPrimary");
        ic.HorizontalAlignment = HorizontalAlignment.Center;
        ic.VerticalAlignment = VerticalAlignment.Center;
        ic.IsHitTestVisible = false;
        btn.Content = ic;
        btn.Width = 22.0f;
        btn.Height = 22.0f;
        btn.Padding = new Thickness(0.0f);
        btn.Background = new SolidColorBrush("#FF303034");
        btn.SetResourceReference("Background", "Theme.BgInput");
        btn.BorderBrush = new SolidColorBrush("#FF3E3E42");
        btn.SetResourceReference("BorderBrush", "Theme.Border");
        btn.BorderThickness = new Thickness(1.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        if (tipText != null && tipText.Length > 0) {
            btn.SetToolTip(tipText);
        }
        return btn;
    }

    private Button MakeFindBarButton(string glyph, float widthPx) {
        var btn = new Button();
        var txt = new TextBlock();
        txt.Text = glyph;
        txt.FontSize = 11.0f;
        txt.Foreground = new SolidColorBrush("#FFECECEC");
        txt.SetResourceReference("Foreground", "Theme.TextPrimary");
        txt.HorizontalAlignment = HorizontalAlignment.Center;
        txt.VerticalAlignment = VerticalAlignment.Center;
        btn.Content = txt;
        btn.Width = widthPx;
        btn.Height = 22.0f;
        btn.Padding = new Thickness(0.0f);
        btn.Background = new SolidColorBrush("#FF303034");
        btn.SetResourceReference("Background", "Theme.BgInput");
        btn.BorderBrush = new SolidColorBrush("#FF3E3E42");
        btn.SetResourceReference("BorderBrush", "Theme.Border");
        btn.BorderThickness = new Thickness(1.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        return btn;
    }

    private void BuildFindBarVisuals() {
        CodeEditorView self = this;
        _findBar = new Border();
        _findBar.Width = 346.0f;
        _findBar.HorizontalAlignment = HorizontalAlignment.Right;
        _findBar.VerticalAlignment = VerticalAlignment.Top;
        _findBar.Margin = new Thickness(0.0f, 6.0f, 14.0f, 0.0f);
        _findBar.Background = new SolidColorBrush("#F2252526");
        _findBar.SetResourceReference("Background", "Theme.BgSurface");
        _findBar.BorderBrush = new SolidColorBrush("#FF3E3E42");
        _findBar.SetResourceReference("BorderBrush", "Theme.Border");
        _findBar.BorderThickness = new Thickness(1.0f);
        _findBar.CornerRadius = new CornerRadius(4.0f);
        _findBar.Padding = new Thickness(6.0f);
        _findBar.Visibility = Visibility.Collapsed;
        _findBar.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            e.Handled = true;
        };

        var rootStack = new StackPanel();
        rootStack.Orientation = Orientation.Vertical;
        rootStack.Spacing = 4.0f;

        var findRow = new Grid();
        findRow.SetColumnDefinitions("22,*,56,22,22,22");
        findRow.ColumnSpacing = 4.0f;

        var btnToggle = new Button();
        _toggleReplaceChevron = new Path("M 6 3.5 L 10.5 8 L 6 12.5");
        _toggleReplaceChevron.Width = 8.5f;
        _toggleReplaceChevron.Height = 8.5f;
        _toggleReplaceChevron.Stretch = Stretch.Uniform;
        _toggleReplaceChevron.StrokeThickness = 1.4f;
        _toggleReplaceChevron.Stroke = new SolidColorBrush("#FF85858A");
        _toggleReplaceChevron.SetResourceReference("Stroke", "Theme.TextMuted");
        _toggleReplaceChevron.HorizontalAlignment = HorizontalAlignment.Center;
        _toggleReplaceChevron.VerticalAlignment = VerticalAlignment.Center;
        _toggleReplaceChevron.IsHitTestVisible = false;
        btnToggle.Content = _toggleReplaceChevron;
        btnToggle.Width = 22.0f;
        btnToggle.Height = 22.0f;
        btnToggle.Padding = new Thickness(0.0f);
        btnToggle.Background = new SolidColorBrush("#00000000");
        btnToggle.BorderBrush = new SolidColorBrush("#00000000");
        btnToggle.BorderThickness = new Thickness(0.0f);
        btnToggle.CornerRadius = new CornerRadius(3.0f);
        UIElement.SetGridColumn(btnToggle, 0);
        btnToggle.Click += (object s, RoutedEventArgs e) => {
            self.ToggleReplaceRowFromButton();
        };
        findRow.AddChild(btnToggle);

        _findBox = new TextBox();
        _findBox.Height = 22.0f;
        _findBox.FontSize = 11.5f;
        _findBox.PlaceholderText = "Find...";
        _findBox.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
        _findBox.BorderThickness = new Thickness(1.0f);
        _findBox.CornerRadius = new CornerRadius(3.0f);
        _findBox.SetResourceReference("Background", "Theme.BgInput");
        _findBox.SetResourceReference("Foreground", "Theme.TextPrimary");
        _findBox.SetResourceReference("BorderBrush", "Theme.Border");
        _findBox.MarkLocalProperty("Background");
        _findBox.MarkLocalProperty("Foreground");
        _findBox.MarkLocalProperty("BorderBrush");
        _findBox.MarkLocalProperty("BorderThickness");
        _findBox.MarkLocalProperty("CornerRadius");
        _findBox.MarkLocalProperty("Padding");
        UIElement.SetGridColumn(_findBox, 1);
        _findBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.OnFindBoxTextChanged();
        };
        _findBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                if (ke.IsShiftDown) { self.FindPrevious(); }
                else { self.FindNext(); }
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                self.CloseFindBar();
                ke.Handled = true;
            }
        };
        TextBoxUndoHelper.Attach(_findBox);
        findRow.AddChild(_findBox);

        _findCountText = new TextBlock();
        _findCountText.Text = "0/0";
        _findCountText.FontSize = 10.5f;
        _findCountText.Foreground = new SolidColorBrush("#FF85858A");
        _findCountText.SetResourceReference("Foreground", "Theme.TextMuted");
        _findCountText.HorizontalAlignment = HorizontalAlignment.Center;
        _findCountText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(_findCountText, 2);
        findRow.AddChild(_findCountText);

        Button btnPrev = MakeFindBarIconButton("M 3.5 10.5 L 8 6 L 12.5 10.5", 1.5f, 9.5f, "Previous Match (Shift+Enter)");
        UIElement.SetGridColumn(btnPrev, 3);
        btnPrev.Click += (object s, RoutedEventArgs e) => { self.FindPrevious(); };
        findRow.AddChild(btnPrev);

        Button btnNext = MakeFindBarIconButton("M 3.5 6 L 8 10.5 L 12.5 6", 1.5f, 9.5f, "Next Match (Enter)");
        UIElement.SetGridColumn(btnNext, 4);
        btnNext.Click += (object s, RoutedEventArgs e) => { self.FindNext(); };
        findRow.AddChild(btnNext);

        Button btnClose = MakeFindBarIconButton("M6,6 L18,18 M18,6 L6,18", 1.8f, 9.5f, "Close (Esc)");
        UIElement.SetGridColumn(btnClose, 5);
        btnClose.Click += (object s, RoutedEventArgs e) => { self.CloseFindBar(); };
        findRow.AddChild(btnClose);

        rootStack.AddChild(findRow);

        _replaceRow = new Grid();
        _replaceRow.SetColumnDefinitions("22,*,46,40");
        _replaceRow.ColumnSpacing = 4.0f;
        _replaceRow.Visibility = Visibility.Collapsed;

        _replaceBox = new TextBox();
        _replaceBox.Height = 22.0f;
        _replaceBox.FontSize = 11.5f;
        _replaceBox.PlaceholderText = "Replace...";
        _replaceBox.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
        _replaceBox.BorderThickness = new Thickness(1.0f);
        _replaceBox.CornerRadius = new CornerRadius(3.0f);
        _replaceBox.SetResourceReference("Background", "Theme.BgInput");
        _replaceBox.SetResourceReference("Foreground", "Theme.TextPrimary");
        _replaceBox.SetResourceReference("BorderBrush", "Theme.Border");
        _replaceBox.MarkLocalProperty("Background");
        _replaceBox.MarkLocalProperty("Foreground");
        _replaceBox.MarkLocalProperty("BorderBrush");
        _replaceBox.MarkLocalProperty("BorderThickness");
        _replaceBox.MarkLocalProperty("CornerRadius");
        _replaceBox.MarkLocalProperty("Padding");
        UIElement.SetGridColumn(_replaceBox, 1);
        _replaceBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.OnReplaceBoxTextChanged();
        };
        _replaceBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                if (ke.IsControlDown) { self.ReplaceAll(); }
                else { self.ReplaceCurrent(); }
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                self.CloseFindBar();
                ke.Handled = true;
            }
        };
        TextBoxUndoHelper.Attach(_replaceBox);
        _replaceRow.AddChild(_replaceBox);

        Button btnRepOne = MakeFindBarButton("Repl", 46.0f);
        UIElement.SetGridColumn(btnRepOne, 2);
        btnRepOne.Click += (object s, RoutedEventArgs e) => { self.ReplaceCurrent(); };
        _replaceRow.AddChild(btnRepOne);

        Button btnRepAll = MakeFindBarButton("All", 40.0f);
        UIElement.SetGridColumn(btnRepAll, 3);
        btnRepAll.Click += (object s, RoutedEventArgs e) => { self.ReplaceAll(); };
        _replaceRow.AddChild(btnRepAll);

        rootStack.AddChild(_replaceRow);
        _findBar.Child = rootStack;
        _hostGrid.AddChild(_findBar);
    }

    internal void ToggleReplaceRowFromButton() {
        SetReplaceRowVisible(!_findWithReplace);
    }

    internal void OnFindBoxTextChanged() {
        if (_syncingFindInputs || _findBox == null) { return; }
        _findQuery = _findBox.Text == null ? "" : _findBox.Text;
        RebuildFindMatches(false);
        if (_findMatchLines.Length > 0) {
            _activeFindMatchIdx = FindNearestMatchIndexAtOrAfter(SelectionStartLine, SelectionStartColumn);
            JumpToActiveFindMatch();
        } else {
            _activeFindMatchIdx = -1;
            InvalidateEditor();
        }
        UpdateFindCountBadge();
    }

    internal void OnReplaceBoxTextChanged() {
        if (_syncingFindInputs || _replaceBox == null) { return; }
        _replaceQuery = _replaceBox.Text == null ? "" : _replaceBox.Text;
    }

    private bool IsFindInputFocused() {
        if (!_findBarOpen) { return false; }
        if (_findBox != null && _findBox.IsFocused) { return true; }
        if (_replaceBox != null && _replaceBox.IsFocused) { return true; }
        return false;
    }

    private void SetReplaceRowVisible(bool withReplace) {
        _findWithReplace = withReplace;
        if (_replaceRow != null) {
            _replaceRow.Visibility = _findWithReplace ? Visibility.Visible : Visibility.Collapsed;
        }
        if (_toggleReplaceChevron != null) {
            _toggleReplaceChevron.Data = _findWithReplace
                ? "M 3.5 6 L 8 10.5 L 12.5 6"
                : "M 6 3.5 L 10.5 8 L 6 12.5";
        }
    }

    private void UpdateFindCountBadge() {
        if (_findCountText == null) { return; }
        int total = _findMatchLines.Length;
        if (_findQuery.Length == 0) {
            _findCountText.Text = "0/0";
            return;
        }
        if (total == 0) {
            _findCountText.Text = "No hit";
            return;
        }
        int oneIdx = _activeFindMatchIdx >= 0 ? (_activeFindMatchIdx + 1) : 1;
        _findCountText.Text = EditorMath.IntToStr(oneIdx) + "/" + EditorMath.IntToStr(total);
    }

    public bool IsFindBarOpen { get { return _findBarOpen; } }

    public string FindQuery {
        get { return _findQuery; }
        set {
            _findQuery = value == null ? "" : value;
            if (_findBox != null) {
                _syncingFindInputs = true;
                _findBox.Text = _findQuery;
                _syncingFindInputs = false;
            }
            RebuildFindMatches(true);
            UpdateFindCountBadge();
            InvalidateEditor();
        }
    }

    public string ReplaceText {
        get { return _replaceQuery; }
        set {
            _replaceQuery = value == null ? "" : value;
            if (_replaceBox != null) {
                _syncingFindInputs = true;
                _replaceBox.Text = _replaceQuery;
                _syncingFindInputs = false;
            }
        }
    }

    public int FindMatchCount() { return _findMatchLines.Length; }

    public void OpenFindBar(bool withReplace = false) {
        _findBarOpen = true;
        SetReplaceRowVisible(withReplace);
        if (_findBar != null) {
            _findBar.Visibility = Visibility.Visible;
        }
        if (HasSelection && SelectionStartLine == SelectionEndLine) {
            string sel = GetSelectedText();
            if (sel.Length > 0) {
                _findQuery = sel;
            }
        }
        if (_findBox != null) {
            _syncingFindInputs = true;
            _findBox.Text = _findQuery;
            if (_replaceBox != null) { _replaceBox.Text = _replaceQuery; }
            _syncingFindInputs = false;
        }
        RebuildFindMatches(true);
        if (_findMatchLines.Length > 0 && _activeFindMatchIdx < 0) {
            _activeFindMatchIdx = FindNearestMatchIndexAtOrAfter(SelectionStartLine, SelectionStartColumn);
        }
        UpdateFindCountBadge();
        if (_findBox != null) {
            _findBox.Focus();
            _findBox.SelectAll();
        }
        InvalidateEditor();
    }

    public void CloseFindBar() {
        if (!_findBarOpen) { return; }
        _findBarOpen = false;
        if (_findBar != null) {
            _findBar.Visibility = Visibility.Collapsed;
        }
        Focus();
        SyncCodeImeCaret();
        InvalidateEditor();
    }

    private int FindNearestMatchIndexAtOrAfter(int line, int col) {
        int count = _findMatchLines.Length;
        if (count == 0) { return -1; }
        for (int i = 0; i < count; i += 1) {
            int ml = _findMatchLines[i];
            int mc = _findMatchCols[i];
            if (ml > line || (ml == line && mc >= col)) {
                return i;
            }
        }
        return 0;
    }

    private void RebuildFindMatches(bool preserveActive) {
        int prevLine = (_activeFindMatchIdx >= 0 && _activeFindMatchIdx < _findMatchLines.Length) ? _findMatchLines[_activeFindMatchIdx] : -1;
        int prevCol = (_activeFindMatchIdx >= 0 && _activeFindMatchIdx < _findMatchCols.Length) ? _findMatchCols[_activeFindMatchIdx] : -1;

        _findMatchLines = new int[0];
        _findMatchCols = new int[0];
        _findMatchLens = new int[0];
        _activeFindMatchIdx = -1;

        if (_findQuery == null || _findQuery.Length == 0) { return; }
        string qLow = _findQuery.ToLower();
        int qCpLen = LineLen(_findQuery);
        if (qCpLen <= 0) { return; }
        bool qAscii = (qLow.Length == qCpLen);

        for (int ln = 0; ln < _lines.Length; ln += 1) {
            string rawLine = _lines[ln];
            if (rawLine == null || rawLine.Length == 0) { continue; }
            string lineLow = rawLine.ToLower();
            if (!lineLow.Contains(qLow)) { continue; }

            int lineCpLen = LineLen(rawLine);
            if (qAscii && lineLow.Length == lineCpLen) {
                int searchByte = 0;
                int maxByte = lineLow.Length - qLow.Length;
                while (searchByte <= maxByte) {
                    int rel = searchByte == 0 ? lineLow.IndexOf(qLow) : lineLow.Substring(searchByte).IndexOf(qLow);
                    if (rel < 0) { break; }
                    int col = searchByte + rel;
                    _findMatchLines.Push(ln);
                    _findMatchCols.Push(col);
                    _findMatchLens.Push(qCpLen);
                    searchByte = col + EditorMath.Maxi(1, qLow.Length);
                }
            } else {
                int cp = 0;
                int maxCp = lineCpLen - qCpLen;
                while (cp <= maxCp) {
                    if (LineSlice(lineLow, cp, qCpLen) == qLow) {
                        _findMatchLines.Push(ln);
                        _findMatchCols.Push(cp);
                        _findMatchLens.Push(qCpLen);
                        cp += EditorMath.Maxi(1, qCpLen);
                    } else {
                        cp += 1;
                    }
                }
            }
        }

        if (_findMatchLines.Length > 0 && preserveActive && prevLine >= 0) {
            _activeFindMatchIdx = FindNearestMatchIndexAtOrAfter(prevLine, prevCol);
        }
    }

    private void JumpToActiveFindMatch() {
        if (_activeFindMatchIdx < 0 || _activeFindMatchIdx >= _findMatchLines.Length) { return; }
        int mLine = _findMatchLines[_activeFindMatchIdx];
        int mCol = _findMatchCols[_activeFindMatchIdx];
        int mLen = _findMatchLens[_activeFindMatchIdx];
        EnsureLineUnfolded(mLine);
        _anchorLine = EditorMath.Clampi(mLine, 0, _lines.Length - 1);
        _anchorCol = EditorMath.Clampi(mCol, 0, LineLen(_lines[_anchorLine]));
        _caretLine = _anchorLine;
        _caretCol = EditorMath.Clampi(mCol + mLen, 0, LineLen(_lines[_caretLine]));
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        InvalidateEditor();
        CaretMoved(this, EventArgs.Empty());
    }

    public void FindNext() {
        if (_findQuery.Length == 0 && _findBox != null && _findBox.Text != null) {
            _findQuery = _findBox.Text;
        }
        RebuildFindMatches(true);
        int count = _findMatchLines.Length;
        if (count == 0) {
            _activeFindMatchIdx = -1;
            UpdateFindCountBadge();
            InvalidateEditor();
            return;
        }
        int nextIdx = 0;
        if (_activeFindMatchIdx >= 0 && _activeFindMatchIdx < count &&
            SelectionStartLine == _findMatchLines[_activeFindMatchIdx] &&
            SelectionStartColumn == _findMatchCols[_activeFindMatchIdx] &&
            SelectionEndLine == _findMatchLines[_activeFindMatchIdx] &&
            SelectionEndColumn == _findMatchCols[_activeFindMatchIdx] + _findMatchLens[_activeFindMatchIdx]) {
            nextIdx = (_activeFindMatchIdx + 1) % count;
        } else {
            nextIdx = FindNearestMatchIndexAtOrAfter(_caretLine, _caretCol);
        }
        _activeFindMatchIdx = nextIdx;
        UpdateFindCountBadge();
        JumpToActiveFindMatch();
    }

    public void FindPrevious() {
        if (_findQuery.Length == 0 && _findBox != null && _findBox.Text != null) {
            _findQuery = _findBox.Text;
        }
        RebuildFindMatches(true);
        int count = _findMatchLines.Length;
        if (count == 0) {
            _activeFindMatchIdx = -1;
            UpdateFindCountBadge();
            InvalidateEditor();
            return;
        }
        int refLine = SelectionStartLine;
        int refCol = SelectionStartColumn;
        int prevIdx = count - 1;
        for (int i = count - 1; i >= 0; i -= 1) {
            int ml = _findMatchLines[i];
            int mc = _findMatchCols[i];
            if (ml < refLine || (ml == refLine && mc < refCol)) {
                prevIdx = i;
                break;
            }
        }
        _activeFindMatchIdx = prevIdx;
        UpdateFindCountBadge();
        JumpToActiveFindMatch();
    }

    public void ReplaceCurrent() {
        if (_isReadOnly) { return; }
        if (_findBox != null && _findBox.Text != null && _findQuery.Length == 0) {
            _findQuery = _findBox.Text;
        }
        if (_replaceBox != null && _replaceBox.IsFocused && _replaceBox.Text != null) {
            _replaceQuery = _replaceBox.Text;
        }
        if (_findQuery.Length == 0) { return; }
        RebuildFindMatches(true);
        if (_findMatchLines.Length == 0) {
            UpdateFindCountBadge();
            return;
        }
        if (_activeFindMatchIdx < 0 || _activeFindMatchIdx >= _findMatchLines.Length) {
            _activeFindMatchIdx = FindNearestMatchIndexAtOrAfter(SelectionStartLine, SelectionStartColumn);
        }
        int mLine = _findMatchLines[_activeFindMatchIdx];
        int mCol = _findMatchCols[_activeFindMatchIdx];
        int mLen = _findMatchLens[_activeFindMatchIdx];
        EnsureLineUnfolded(mLine);
        _anchorLine = mLine;
        _anchorCol = mCol;
        _caretLine = mLine;
        _caretCol = mCol + mLen;
        if (_replaceQuery.Length == 0) {
            DeleteSelectionInternal(true);
        } else {
            InsertTextAtCaret(_replaceQuery);
        }
        RebuildFindMatches(false);
        if (_findMatchLines.Length > 0) {
            _activeFindMatchIdx = FindNearestMatchIndexAtOrAfter(_caretLine, _caretCol);
            JumpToActiveFindMatch();
        } else {
            _activeFindMatchIdx = -1;
        }
        UpdateFindCountBadge();
        InvalidateEditor();
    }

    public void ReplaceAll() {
        if (_isReadOnly) { return; }
        if (_findBox != null && _findBox.Text != null && _findQuery.Length == 0) {
            _findQuery = _findBox.Text;
        }
        if (_replaceBox != null && _replaceBox.IsFocused && _replaceBox.Text != null) {
            _replaceQuery = _replaceBox.Text;
        }
        if (_findQuery.Length == 0) { return; }
        RebuildFindMatches(false);
        int count = _findMatchLines.Length;
        if (count == 0) {
            UpdateFindCountBadge();
            return;
        }
        RecordCodeUndoSnapshot(4);
        string cleanRep = _replaceQuery.Replace("\r\n", "\n").Replace("\r", "\n");
        string[] repParts = cleanRep.Split("\n");
        for (int mi = count - 1; mi >= 0; mi -= 1) {
            int ln = _findMatchLines[mi];
            int col = _findMatchCols[mi];
            int len = _findMatchLens[mi];
            string cur = _lines[ln];
            string left = LineSlice(cur, 0, col);
            string right = LineTail(cur, col + len);
            if (repParts.Length <= 1) {
                _lines[ln] = left + cleanRep + right;
            } else {
                _lines[ln] = left + repParts[0];
                for (int p = 1; p < repParts.Length - 1; p += 1) {
                    _lines.Insert(ln + p, repParts[p]);
                }
                _lines.Insert(ln + repParts.Length - 1, repParts[repParts.Length - 1] + right);
            }
        }
        _caretLine = EditorMath.Clampi(_caretLine, 0, _lines.Length - 1);
        _caretCol = EditorMath.Clampi(_caretCol, 0, LineLen(_lines[_caretLine]));
        _anchorLine = _caretLine;
        _anchorCol = _caretCol;
        _contentWidthDirty = true;
        RebuildFoldRegions();
        RebuildFindMatches(false);
        UpdateFindCountBadge();
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        BumpPropEpoch();
        InvalidateEditor();
        CaretMoved(this, EventArgs.Empty());
        TextChanged(this, new TextChangedEventArgs(Text, this));
    }

    public string Language {
        get { return _language; }
        set {
            _language = value == null ? "rs" : value.ToLower();
            _foldedStarts = new Dictionary<int, bool>();
            _foldedLineList = new int[0];
            RebuildFoldRegions();
            InvalidateEditor();
        }
    }

    public bool IsReadOnly {
        get { return _isReadOnly; }
        set { _isReadOnly = value; InvalidateEditor(); }
    }

    public int LineCount() { return _lines.Length; }
    public int CaretLine { get { return _caretLine; } set { SetCaretPosition(value, _caretCol); } }
    public int CaretColumn { get { return _caretCol; } set { SetCaretPosition(_caretLine, value); } }
    public bool HasSelection { get { return _anchorLine != _caretLine || _anchorCol != _caretCol; } }

    private bool IsAnchorBeforeCaret() {
        return _anchorLine < _caretLine || (_anchorLine == _caretLine && _anchorCol <= _caretCol);
    }

    public int SelectionStartLine { get { return IsAnchorBeforeCaret() ? _anchorLine : _caretLine; } }
    public int SelectionStartColumn { get { return IsAnchorBeforeCaret() ? _anchorCol : _caretCol; } }
    public int SelectionEndLine { get { return IsAnchorBeforeCaret() ? _caretLine : _anchorLine; } }
    public int SelectionEndColumn { get { return IsAnchorBeforeCaret() ? _caretCol : _anchorCol; } }

    public int ScrollFirstLine {
        get { return _scrollFirstLine; }
        set {
            int maxFirst = EditorMath.Maxi(0, _lines.Length - 1);
            _scrollFirstLine = EditorMath.Clampi(value, 0, maxFirst);
            SyncCodeImeCaret();
            InvalidateEditor();
        }
    }

    public float ScrollOffsetX {
        get { return _scrollOffsetX; }
        set {
            float next = (ParseUtil.IsFinite(value) && value > 0.0f) ? value : 0.0f;
            if (ActualWidth > 0.0f) {
                float maxOff = ComputeMaxScrollOffsetX(ActualWidth, ActualHeight > 0.0f ? ActualHeight : 360.0f);
                if (next > maxOff) { next = maxOff; }
            }
            _scrollOffsetX = next;
            SyncCodeImeCaret();
            InvalidateEditor();
        }
    }

    public int ActiveExecutionLine {
        get { return _activeExecLine; }
        set { _activeExecLine = value; InvalidateEditor(); }
    }

    private int LineLen(string s) {
        return ParseUtil.Utf8CodePointCount(s);
    }

    private string LineSlice(string s, int start, int count) {
        return ParseUtil.SliceCodePoints(s, start, count);
    }

    private string LineTail(string s, int start) {
        int len = LineLen(s);
        if (start < 0) { start = 0; }
        if (start >= len) { return ""; }
        return LineSlice(s, start, len - start);
    }

    public string Text {
        get { return EditorMath.JoinLines(_lines); }
        set {
            string norm = (value == null ? "" : value).Replace("\r\n", "\n").Replace("\r", "\n");
            string[] split = norm.Split("\n");
            if (split == null || split.Length == 0) {
                _lines = new string[1];
                _lines[0] = "";
            } else {
                _lines = split;
            }
            _caretLine = EditorMath.Clampi(_caretLine, 0, _lines.Length - 1);
            _caretCol = EditorMath.Clampi(_caretCol, 0, LineLen(_lines[_caretLine]));
            _anchorLine = _caretLine;
            _anchorCol = _caretCol;
            _isDragSelecting = false;
            _scrollFirstLine = EditorMath.Clampi(_scrollFirstLine, 0, EditorMath.Maxi(0, _lines.Length - 1));
            _contentWidthDirty = true;
            _lastUndoEditKind = 0;
            RebuildFoldRegions();
            if (_findBarOpen && _findQuery.Length > 0) {
                RebuildFindMatches(true);
                UpdateFindCountBadge();
            }
            BumpPropEpoch();
            InvalidateEditor();
        }
    }

    public string GetLineText(int zeroBasedLine) {
        if (zeroBasedLine < 0 || zeroBasedLine >= _lines.Length) { return ""; }
        return _lines[zeroBasedLine];
    }

    private bool IsXmlNameStartChar(string ch) {
        if (ch == null || ch.Length == 0) { return false; }
        return "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_".Contains(ch);
    }

    private bool IsXmlNameChar(string ch) {
        if (ch == null || ch.Length == 0) { return false; }
        return "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.:" .Contains(ch);
    }

    private void RebuildXmlFoldRegions() {
        bool inComment = false;
        int commentStartLn = -1;
        bool inOpenTag = false;
        string openTagName = "";
        int openTagStartLn = -1;
        bool inDq = false;
        bool inSq = false;
        string lastNonWs = "";
        var tagStack = new string[0];
        var lineStack = new int[0];

        for (int ln = 0; ln < _lines.Length; ln += 1) {
            string s = _lines[ln];
            if (s == null || s.Length == 0) { continue; }
            if (!inComment && !inOpenTag && !s.Contains("<")) { continue; }
            int i = 0;
            int n = s.Length;
            while (i < n) {
                if (inComment) {
                    int relEnd = i == 0 ? s.IndexOf("-->") : s.Substring(i).IndexOf("-->");
                    if (relEnd < 0) { break; }
                    inComment = false;
                    if (ln > commentStartLn && !_foldEndByStart.ContainsKey(commentStartLn)) {
                        _foldEndByStart[commentStartLn] = ln;
                    }
                    i = i + relEnd + 3;
                    continue;
                }
                if (inOpenTag) {
                    string ch = s.Substring(i, 1);
                    if (!inSq && ch == "\"") {
                        inDq = !inDq;
                        i += 1;
                        continue;
                    }
                    if (!inDq && ch == "'") {
                        inSq = !inSq;
                        i += 1;
                        continue;
                    }
                    if (!inDq && !inSq) {
                        if (ch == ">") {
                            inOpenTag = false;
                            if (lastNonWs != "/" && openTagName.Length > 0) {
                                tagStack.Push(openTagName);
                                lineStack.Push(openTagStartLn);
                            }
                            i += 1;
                            continue;
                        }
                        if (ch == "<") {
                            inOpenTag = false;
                            continue;
                        }
                        if (ch != " " && ch != "\t" && ch != "\r") {
                            lastNonWs = ch;
                        }
                    }
                    i += 1;
                    continue;
                }

                int relLt = i == 0 ? s.IndexOf("<") : s.Substring(i).IndexOf("<");
                if (relLt < 0) { break; }
                i = i + relLt;
                if (i + 4 <= n && s.Substring(i, 4) == "<!--") {
                    inComment = true;
                    commentStartLn = ln;
                    i += 4;
                    continue;
                }
                if (i + 2 <= n && (s.Substring(i, 2) == "<?" || s.Substring(i, 2) == "<!")) {
                    int relGt = s.Substring(i + 2).IndexOf(">");
                    if (relGt < 0) { break; }
                    i = i + 2 + relGt + 1;
                    continue;
                }
                if (i + 2 <= n && s.Substring(i, 2) == "</") {
                    int k = i + 2;
                    while (k < n && IsXmlNameChar(s.Substring(k, 1))) { k += 1; }
                    string closeName = s.Substring(i + 2, k - (i + 2));
                    int relGt = k < n ? s.Substring(k).IndexOf(">") : -1;
                    i = relGt >= 0 ? (k + relGt + 1) : n;
                    if (closeName.Length > 0 && tagStack.Length > 0) {
                        int minSearch = EditorMath.Maxi(0, tagStack.Length - 8);
                        for (int st = tagStack.Length - 1; st >= minSearch; st -= 1) {
                            if (tagStack[st] == closeName) {
                                int startLn = lineStack[st];
                                while (tagStack.Length > st) {
                                    tagStack.RemoveAt(tagStack.Length - 1);
                                    lineStack.RemoveAt(lineStack.Length - 1);
                                }
                                if (ln > startLn) {
                                    int prevEnd = _foldEndByStart.ContainsKey(startLn) ? _foldEndByStart[startLn] : -1;
                                    if (ln > prevEnd) { _foldEndByStart[startLn] = ln; }
                                }
                                break;
                            }
                        }
                    }
                    continue;
                }
                if (i + 1 < n && IsXmlNameStartChar(s.Substring(i + 1, 1))) {
                    int k = i + 2;
                    while (k < n && IsXmlNameChar(s.Substring(k, 1))) { k += 1; }
                    openTagName = s.Substring(i + 1, k - (i + 1));
                    openTagStartLn = ln;
                    inOpenTag = true;
                    inDq = false;
                    inSq = false;
                    lastNonWs = "";
                    i = k;
                    continue;
                }
                i += 1;
            }
        }
    }

    private void RebuildBraceFoldRegions() {
        bool inBlockComment = false;
        int commentStartLn = -1;
        var braceStack = new int[0];

        for (int ln = 0; ln < _lines.Length; ln += 1) {
            string s = _lines[ln];
            if (s == null || s.Length == 0) { continue; }
            if (!inBlockComment && !s.Contains("{") && !s.Contains("}") && !s.Contains("/*")) { continue; }
            int i = 0;
            int n = s.Length;
            while (i < n) {
                if (inBlockComment) {
                    int relEnd = i == 0 ? s.IndexOf("*/") : s.Substring(i).IndexOf("*/");
                    if (relEnd < 0) { break; }
                    inBlockComment = false;
                    if (ln > commentStartLn && !_foldEndByStart.ContainsKey(commentStartLn)) {
                        _foldEndByStart[commentStartLn] = ln;
                    }
                    i = i + relEnd + 2;
                    continue;
                }
                if (i + 2 <= n && s.Substring(i, 2) == "//") {
                    break;
                }
                if (i + 2 <= n && s.Substring(i, 2) == "/*") {
                    inBlockComment = true;
                    commentStartLn = ln;
                    i += 2;
                    continue;
                }
                string ch = s.Substring(i, 1);
                if (ch == "\"") {
                    i += 1;
                    while (i < n) {
                        string sc = s.Substring(i, 1);
                        if (sc == "\\") { i += 2; continue; }
                        i += 1;
                        if (sc == "\"") { break; }
                    }
                    continue;
                }
                if (ch == "'") {
                    i += 1;
                    while (i < n) {
                        string sc = s.Substring(i, 1);
                        if (sc == "\\") { i += 2; continue; }
                        i += 1;
                        if (sc == "'") { break; }
                    }
                    continue;
                }
                if (ch == "{") {
                    braceStack.Push(ln);
                    i += 1;
                    continue;
                }
                if (ch == "}") {
                    if (braceStack.Length > 0) {
                        int startLn = braceStack[braceStack.Length - 1];
                        braceStack.RemoveAt(braceStack.Length - 1);
                        if (ln > startLn) {
                            int prevEnd = _foldEndByStart.ContainsKey(startLn) ? _foldEndByStart[startLn] : -1;
                            if (ln > prevEnd) { _foldEndByStart[startLn] = ln; }
                        }
                    }
                    i += 1;
                    continue;
                }
                i += 1;
            }
        }
    }

    private void ShiftFoldsOnLineDelta(int editLine, int deltaLines) {
        if (deltaLines == 0 || _foldedLineList.Length == 0) { return; }
        var nextList = new int[0];
        var nextMap = new Dictionary<int, bool>();
        for (int i = 0; i < _foldedLineList.Length; i += 1) {
            int st = _foldedLineList[i];
            if (!_foldedStarts.ContainsKey(st) || !_foldedStarts[st]) { continue; }
            int mapped = st > editLine ? (st + deltaLines) : st;
            if (mapped >= 0 && mapped < _lines.Length && !nextMap.ContainsKey(mapped)) {
                nextMap[mapped] = true;
                nextList.Push(mapped);
            }
        }
        _foldedStarts = nextMap;
        _foldedLineList = nextList;
    }

    private void RebuildFoldRegions() {
        _foldEndByStart = new Dictionary<int, int>();
        if (_language == "xaml" || _language == "xml") {
            RebuildXmlFoldRegions();
        } else {
            RebuildBraceFoldRegions();
        }
        var validList = new int[0];
        var validMap = new Dictionary<int, bool>();
        for (int i = 0; i < _foldedLineList.Length; i += 1) {
            int st = _foldedLineList[i];
            if (_foldedStarts.ContainsKey(st) && _foldedStarts[st] && _foldEndByStart.ContainsKey(st)) {
                if (!validMap.ContainsKey(st)) {
                    validMap[st] = true;
                    validList.Push(st);
                }
            }
        }
        _foldedStarts = validMap;
        _foldedLineList = validList;
        RebuildVisibleLines();
    }

    private void RebuildVisibleLines() {
        var vis = new int[0];
        int ln = 0;
        int total = _lines.Length;
        while (ln < total) {
            vis.Push(ln);
            if (_foldedStarts.ContainsKey(ln) && _foldedStarts[ln] && _foldEndByStart.ContainsKey(ln)) {
                int endLn = _foldEndByStart[ln];
                if (endLn > ln) {
                    ln = endLn + 1;
                    continue;
                }
            }
            ln += 1;
        }
        if (vis.Length == 0) { vis.Push(0); }
        _visibleDocLines = vis;
    }

    public bool HasFoldAtLine(int zeroBasedLine) {
        return _foldEndByStart.ContainsKey(zeroBasedLine);
    }

    public bool IsLineFolded(int zeroBasedLine) {
        return _foldedStarts.ContainsKey(zeroBasedLine) && _foldedStarts[zeroBasedLine] && _foldEndByStart.ContainsKey(zeroBasedLine);
    }

    public void ToggleFoldAtLine(int zeroBasedLine) {
        if (!_foldEndByStart.ContainsKey(zeroBasedLine)) { return; }
        int endLn = _foldEndByStart[zeroBasedLine];
        bool currentlyFolded = IsLineFolded(zeroBasedLine);
        if (currentlyFolded) {
            _foldedStarts[zeroBasedLine] = false;
            for (int i = _foldedLineList.Length - 1; i >= 0; i -= 1) {
                if (_foldedLineList[i] == zeroBasedLine) {
                    _foldedLineList.RemoveAt(i);
                }
            }
        } else {
            _foldedStarts[zeroBasedLine] = true;
            bool present = false;
            for (int i = 0; i < _foldedLineList.Length; i += 1) {
                if (_foldedLineList[i] == zeroBasedLine) { present = true; break; }
            }
            if (!present) { _foldedLineList.Push(zeroBasedLine); }
            if (_caretLine > zeroBasedLine && _caretLine <= endLn) {
                _caretLine = zeroBasedLine;
                _caretCol = LineLen(_lines[zeroBasedLine]);
                _anchorLine = _caretLine;
                _anchorCol = _caretCol;
                CaretMoved(this, EventArgs.Empty());
            }
            if (_scrollFirstLine > zeroBasedLine && _scrollFirstLine <= endLn) {
                _scrollFirstLine = zeroBasedLine;
            }
        }
        RebuildVisibleLines();
        SyncCodeImeCaret();
        InvalidateEditor();
    }

    public void UnfoldAll() {
        if (_foldedLineList.Length == 0) { return; }
        _foldedStarts = new Dictionary<int, bool>();
        _foldedLineList = new int[0];
        RebuildVisibleLines();
        SyncCodeImeCaret();
        InvalidateEditor();
    }

    private void EnsureLineUnfolded(int docLine) {
        if (_foldedLineList.Length == 0) { return; }
        bool changed = false;
        for (int i = _foldedLineList.Length - 1; i >= 0; i -= 1) {
            int st = _foldedLineList[i];
            if (_foldedStarts.ContainsKey(st) && _foldedStarts[st] && _foldEndByStart.ContainsKey(st)) {
                int endLn = _foldEndByStart[st];
                if (docLine > st && docLine <= endLn) {
                    _foldedStarts[st] = false;
                    _foldedLineList.RemoveAt(i);
                    changed = true;
                }
            }
        }
        if (changed) {
            RebuildVisibleLines();
        }
    }

    private int DocLineToVisibleRowIndex(int docLine) {
        if (_visibleDocLines == null || _visibleDocLines.Length == 0) { return 0; }
        if (docLine <= _visibleDocLines[0]) { return 0; }
        int lastIdx = _visibleDocLines.Length - 1;
        if (docLine >= _visibleDocLines[lastIdx]) { return lastIdx; }
        int lo = 0;
        int hi = lastIdx;
        while (lo < hi) {
            int mid = (lo + hi + 1) / 2;
            if (_visibleDocLines[mid] <= docLine) {
                lo = mid;
            } else {
                hi = mid - 1;
            }
        }
        return lo;
    }

    private void MoveCaretInternal(int line, int col, bool extendSelection) {
        _caretLine = EditorMath.Clampi(line, 0, _lines.Length - 1);
        _caretCol = EditorMath.Clampi(col, 0, LineLen(_lines[_caretLine]));
        if (!extendSelection) {
            _anchorLine = _caretLine;
            _anchorCol = _caretCol;
        }
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        InvalidateEditor();
        CaretMoved(this, EventArgs.Empty());
    }

    private void MoveCaretVisibleRowInternal(int visibleDocLine, int col, bool extendSelection) {
        _caretLine = EditorMath.Clampi(visibleDocLine, 0, _lines.Length - 1);
        _caretCol = EditorMath.Clampi(col, 0, LineLen(_lines[_caretLine]));
        if (!extendSelection) {
            _anchorLine = _caretLine;
            _anchorCol = _caretCol;
        }
        EnsureCaretScrolledIntoViewInternal(false);
        SyncCodeImeCaret();
        InvalidateEditor();
        CaretMoved(this, EventArgs.Empty());
    }

    public void SetCaretPosition(int line, int col) {
        MoveCaretInternal(line, col, false);
    }

    public void SetSelection(int startLine, int startCol, int endLine, int endCol) {
        int sLine = EditorMath.Clampi(startLine, 0, _lines.Length - 1);
        int sCol = EditorMath.Clampi(startCol, 0, LineLen(_lines[sLine]));
        int eLine = EditorMath.Clampi(endLine, 0, _lines.Length - 1);
        int eCol = EditorMath.Clampi(endCol, 0, LineLen(_lines[eLine]));
        EnsureLineUnfolded(sLine);
        EnsureLineUnfolded(eLine);
        _anchorLine = sLine;
        _anchorCol = sCol;
        _caretLine = eLine;
        _caretCol = eCol;
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        InvalidateEditor();
        CaretMoved(this, EventArgs.Empty());
    }

    public void ClearSelection() {
        _anchorLine = _caretLine;
        _anchorCol = _caretCol;
        InvalidateEditor();
    }

    public void SelectAll() {
        int lastLine = _lines.Length - 1;
        SetSelection(0, 0, lastLine, LineLen(_lines[lastLine]));
    }

    public string GetSelectedText() {
        if (!HasSelection) { return ""; }
        int sLine = SelectionStartLine;
        int sCol = SelectionStartColumn;
        int eLine = SelectionEndLine;
        int eCol = SelectionEndColumn;
        if (sLine == eLine) {
            return LineSlice(_lines[sLine], sCol, eCol - sCol);
        }
        string acc = LineTail(_lines[sLine], sCol);
        for (int i = sLine + 1; i < eLine; i += 1) {
            acc = acc + "\n" + _lines[i];
        }
        acc = acc + "\n" + LineSlice(_lines[eLine], 0, eCol);
        return acc;
    }

    public void CopySelection() {
        string sel = GetSelectedText();
        if (sel.Length > 0) { Host_SetClipboardText(sel); }
    }

    public void CutSelection() {
        if (_isReadOnly || !HasSelection) { return; }
        CopySelection();
        DeleteSelectionInternal(true);
    }

    public void ToggleBreakpoint(int oneBasedLine) {
        if (oneBasedLine < 1) { return; }
        if (_breakpoints.ContainsKey(oneBasedLine) && _breakpoints[oneBasedLine]) {
            _breakpoints[oneBasedLine] = false;
        } else {
            _breakpoints[oneBasedLine] = true;
        }
        InvalidateEditor();
        BreakpointsChanged(this, EventArgs.Empty());
    }

    public bool HasBreakpoint(int oneBasedLine) {
        return _breakpoints.ContainsKey(oneBasedLine) && _breakpoints[oneBasedLine];
    }

    public void SetDiagnostics(CodeDiagnosticItem[] items) {
        _diagnostics = items == null ? new CodeDiagnosticItem[0] : items;
        InvalidateEditor();
    }

    public void ShowCompletions(string[] items) {
        _completions = items == null ? new string[0] : items;
        _completionIndex = 0;
        _completionVisible = _completions.Length > 0;
        InvalidateEditor();
    }

    public void HideCompletions() {
        _completionVisible = false;
        InvalidateEditor();
    }

    private int ResolveLangKind() {
        if (_language == "rs" || _language == "realscript" || _language == "cs") { return 1; }
        if (_language == "xaml" || _language == "xml") { return 2; }
        if (_language == "ascene" || _language == "adata" || _language == "agraph") { return 3; }
        return 0;
    }

    private float MeasurePrefixX(string lineStr, int col) {
        int lineLen = LineLen(lineStr);
        int safeCol = EditorMath.Clampi(col, 0, lineLen);
        if (safeCol <= 0) { return 0.0f; }
        string sub = LineSlice(lineStr, 0, safeCol);
        if (ParseUtil.IsNativeReady()) {
            return Visual_MeasureText(sub, FontFamily, FontSize, 1000000.0f, 0, 0);
        }
        return (float)safeCol * (FontSize * 0.6f);
    }

    private float GetContentPixelWidth() {
        if (_lastMeasuredFontSize != FontSize || _lastMeasuredFontFamily != FontFamily) {
            _lastMeasuredFontSize = FontSize;
            _lastMeasuredFontFamily = FontFamily == null ? "" : FontFamily;
            _contentWidthDirty = true;
        }
        if (!_contentWidthDirty) {
            return _cachedContentPixelWidth;
        }
        _contentWidthDirty = false;
        float maxW = 0.0f;
        int maxByteLen = 0;
        int longestIdx = -1;
        int secondByteLen = 0;
        int secondIdx = -1;
        for (int i = 0; i < _lines.Length; i += 1) {
            string s = _lines[i];
            int bl = s == null ? 0 : s.Length;
            if (bl > maxByteLen) {
                secondByteLen = maxByteLen;
                secondIdx = longestIdx;
                maxByteLen = bl;
                longestIdx = i;
            } else if (bl > secondByteLen) {
                secondByteLen = bl;
                secondIdx = i;
            }
        }
        if (longestIdx >= 0) {
            string s0 = _lines[longestIdx];
            maxW = Math.Maxf(maxW, MeasurePrefixX(s0, LineLen(s0)));
        }
        if (secondIdx >= 0 && secondIdx != longestIdx) {
            string s1 = _lines[secondIdx];
            maxW = Math.Maxf(maxW, MeasurePrefixX(s1, LineLen(s1)));
        }
        int scanLimit = EditorMath.Mini(_lines.Length, 96);
        int thresholdBytes = (maxByteLen * 3) / 4;
        int measured = 0;
        for (int i = 0; i < _lines.Length && measured < scanLimit; i += 1) {
            string s = _lines[i];
            if (s != null && s.Length >= thresholdBytes && s.Length > 0 && i != longestIdx && i != secondIdx) {
                maxW = Math.Maxf(maxW, MeasurePrefixX(s, LineLen(s)));
                measured += 1;
            }
        }
        _cachedContentPixelWidth = maxW;
        return _cachedContentPixelWidth;
    }

    private float ComputeVScrollBarWidth(float w, float h) {
        int visTotal = _visibleDocLines.Length;
        int startVis = DocLineToVisibleRowIndex(_scrollFirstLine);
        int baseRows = EditorMath.Maxi(1, (int)((h - 6.0f) / _lineHeight));
        if (visTotal > baseRows || startVis > 0) { return 10.0f; }
        float textAreaNoV = Math.Maxf(40.0f, w - _gutterWidth - 12.0f);
        bool hNeeded = (GetContentPixelWidth() > textAreaNoV + 1.0f) || (_scrollOffsetX > 0.5f);
        if (hNeeded) {
            int rowsWithH = EditorMath.Maxi(1, (int)((h - 10.0f - 6.0f) / _lineHeight));
            if (visTotal > rowsWithH) { return 10.0f; }
        }
        return 0.0f;
    }

    private float ComputeHScrollBarHeight(float w, float h, float vScrollBarW) {
        float textAreaW = Math.Maxf(40.0f, w - _gutterWidth - 8.0f - vScrollBarW - 4.0f);
        float contentW = GetContentPixelWidth();
        if (contentW > textAreaW + 1.0f || _scrollOffsetX > 0.5f) {
            return 10.0f;
        }
        return 0.0f;
    }

    private float ComputeMaxScrollOffsetX(float w, float h) {
        float vBarW = ComputeVScrollBarWidth(w, h);
        float textAreaW = Math.Maxf(40.0f, w - _gutterWidth - 8.0f - vBarW - 4.0f);
        float contentW = GetContentPixelWidth() + 28.0f;
        return Math.Maxf(0.0f, contentW - textAreaW);
    }

    private int HitTestLineIndex(float localY) {
        int startVis = DocLineToVisibleRowIndex(_scrollFirstLine);
        int relRow = (int)EditorMath.Floorf((localY - 4.0f) / _lineHeight);
        int visIdx = EditorMath.Clampi(startVis + relRow, 0, _visibleDocLines.Length - 1);
        return EditorMath.Clampi(_visibleDocLines[visIdx], 0, _lines.Length - 1);
    }

    private int HitTestColumnInLine(string lineStr, float textRelX) {
        int lineLen = LineLen(lineStr);
        if (textRelX <= 0.0f || lineLen <= 0) { return 0; }
        if (!ParseUtil.IsNativeReady()) {
            float approxCharW = Math.Maxf(6.0f, FontSize * 0.58f);
            return EditorMath.Clampi(EditorMath.RoundToInt(textRelX / approxCharW), 0, lineLen);
        }
        float totalW = MeasurePrefixX(lineStr, lineLen);
        if (textRelX >= totalW) { return lineLen; }
        int lo = 0;
        int hi = lineLen;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            float wMid = MeasurePrefixX(lineStr, mid);
            if (wMid < textRelX) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo > 0) {
            float wPrev = MeasurePrefixX(lineStr, lo - 1);
            float wCur = MeasurePrefixX(lineStr, lo);
            if ((textRelX - wPrev) < (wCur - textRelX)) {
                return lo - 1;
            }
        }
        return lo;
    }

    private bool IsWordChar(string ch) {
        if (ch == null || ch.Length == 0) { return false; }
        if (ch.Length > 1) { return true; }
        return "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_".Contains(ch);
    }

    private void EnsureCaretScrolledIntoView() {
        EnsureCaretScrolledIntoViewInternal(true);
    }

    private void EnsureCaretScrolledIntoViewInternal(bool unfoldCaretLine) {
        if (unfoldCaretLine) {
            EnsureLineUnfolded(_caretLine);
        }
        float vw = ActualWidth > 80.0f ? ActualWidth : 640.0f;
        float vh = ActualHeight > 20.0f ? ActualHeight : 400.0f;
        float vBarW = ComputeVScrollBarWidth(vw, vh);
        float hBarH = ComputeHScrollBarHeight(vw, vh, vBarW);
        float effH = Math.Maxf(20.0f, vh - hBarH);
        int visibleRows = EditorMath.Maxi(1, (int)(effH / _lineHeight) - 1);

        int caretVis = DocLineToVisibleRowIndex(_caretLine);
        int scrollVis = DocLineToVisibleRowIndex(_scrollFirstLine);
        if (caretVis < scrollVis) {
            _scrollFirstLine = _visibleDocLines[caretVis];
        } else if (caretVis >= scrollVis + visibleRows) {
            int newFirstVis = EditorMath.Clampi(caretVis - visibleRows + 1, 0, _visibleDocLines.Length - 1);
            _scrollFirstLine = _visibleDocLines[newFirstVis];
        }

        string caretLineStr = _lines[_caretLine];
        float caretPx = MeasurePrefixX(caretLineStr, _caretCol);
        if (caretPx > _cachedContentPixelWidth) {
            _cachedContentPixelWidth = caretPx;
        }
        float textViewportW = Math.Maxf(40.0f, vw - _gutterWidth - 8.0f - vBarW - 8.0f);
        if (_caretCol <= 0) {
            _scrollOffsetX = 0.0f;
        } else if (caretPx < _scrollOffsetX + 8.0f) {
            _scrollOffsetX = Math.Maxf(0.0f, caretPx - 16.0f);
        } else if (caretPx > _scrollOffsetX + textViewportW - 12.0f) {
            _scrollOffsetX = Math.Maxf(0.0f, caretPx - textViewportW + 24.0f);
        }
    }

    private void SyncCodeImeCaret() {
        if (!ParseUtil.IsNativeReady()) { return; }
        if (IsFindInputFocused()) { return; }
        if (!IsFocused || _isReadOnly) {
            Host_SyncImeRect(0.0f, 0.0f, 0.0f, 0.0f, false);
            return;
        }
        float vw = Math.Maxf(120.0f, ActualWidth > 0.0f ? ActualWidth : 640.0f);
        float vh = Math.Maxf(60.0f, ActualHeight > 0.0f ? ActualHeight : 360.0f);
        float vBarW = ComputeVScrollBarWidth(vw, vh);
        float rawX = _gutterWidth + 8.0f + MeasurePrefixX(_lines[_caretLine], _caretCol) - _scrollOffsetX;
        float localX = Math.Clampf(rawX, _gutterWidth + 1.0f, Math.Maxf(_gutterWidth + 2.0f, vw - vBarW - 2.0f));
        int caretVis = DocLineToVisibleRowIndex(_caretLine);
        int scrollVis = DocLineToVisibleRowIndex(_scrollFirstLine);
        float localY = (float)(caretVis - scrollVis) * _lineHeight + 4.0f;
        float wy = Visual_GetLayoutRect(__nativeHandle, 1) + localY;
        float wx = Visual_GetLayoutRect(__nativeHandle, 0) + localX;
        Host_SyncImeRect(wx, wy, 2.0f, _lineHeight, true);
    }

    private void InvalidateEditor() {
        if (_canvas != null) { _canvas.InvalidateDraw(); }
    }

    private int FirstFindMatchOnOrAfterLine(int docLine) {
        int count = _findMatchLines.Length;
        if (count == 0) { return -1; }
        int lo = 0;
        int hi = count;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (_findMatchLines[mid] < docLine) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        return lo < count ? lo : -1;
    }

    internal void RenderCodeCanvas(DrawingContext dc) {
        float w = Math.Maxf(120.0f, ActualWidth > 0.0f ? ActualWidth : 640.0f);
        float h = Math.Maxf(60.0f, ActualHeight > 0.0f ? ActualHeight : 360.0f);

        bool isLight = (_themeMode == "Light");
        bool isMid = (_themeMode == "Midnight");
        bool isHc = (_themeMode == "HighContrast");

        uint colBg = isLight ? ParseUtil.PackArgb(255u, 255u, 255u, 255u)
                   : (isMid ? ParseUtil.PackArgb(255u, 7u, 12u, 26u)
                   : (isHc ? ParseUtil.PackArgb(255u, 0u, 0u, 0u)
                   : ParseUtil.PackArgb(255u, 30u, 30u, 30u)));
        uint colGutter = isLight ? ParseUtil.PackArgb(255u, 241u, 245u, 249u)
                       : (isMid ? ParseUtil.PackArgb(255u, 9u, 13u, 22u)
                       : (isHc ? ParseUtil.PackArgb(255u, 8u, 8u, 8u)
                       : ParseUtil.PackArgb(255u, 30u, 30u, 30u)));
        uint colBorder = isLight ? ParseUtil.PackArgb(255u, 203u, 213u, 225u)
                       : (isMid ? ParseUtil.PackArgb(255u, 30u, 41u, 59u)
                       : (isHc ? ParseUtil.PackArgb(255u, 255u, 255u, 255u)
                       : ParseUtil.PackArgb(255u, 45u, 45u, 48u)));
        uint colCaretRow = isLight ? ParseUtil.PackArgb(28u, 15u, 23u, 42u)
                         : ParseUtil.PackArgb(20u, 255u, 255u, 255u);
        uint colSelection = isLight ? ParseUtil.PackArgb(85u, 37u, 99u, 235u)
                          : (isHc ? ParseUtil.PackArgb(160u, 0u, 229u, 255u)
                          : ParseUtil.PackArgb(255u, 38u, 79u, 120u));
        uint colExecRow = ParseUtil.PackArgb(68u, 250u, 204u, 21u);
        uint colFindMatch = ParseUtil.PackArgb(92u, 245u, 158u, 11u);
        uint colFindActive = ParseUtil.PackArgb(156u, 250u, 204u, 21u);
        uint colFindBorder = ParseUtil.PackArgb(235u, 251u, 191u, 36u);
        uint colRed = isLight ? ParseUtil.PackArgb(255u, 220u, 38u, 38u) : ParseUtil.PackArgb(255u, 241u, 76u, 76u);
        uint colAmber = isLight ? ParseUtil.PackArgb(255u, 217u, 119u, 6u) : ParseUtil.PackArgb(255u, 210u, 153u, 34u);
        uint colText = isLight ? ParseUtil.PackArgb(255u, 15u, 23u, 42u)
                     : (isHc ? ParseUtil.PackArgb(255u, 255u, 255u, 255u)
                     : ParseUtil.PackArgb(255u, 212u, 212u, 212u));
        uint colMuted = isLight ? ParseUtil.PackArgb(255u, 100u, 116u, 139u)
                      : (isHc ? ParseUtil.PackArgb(255u, 255u, 234u, 0u)
                      : ParseUtil.PackArgb(255u, 133u, 133u, 133u));
        uint colFoldGlyph = isLight ? ParseUtil.PackArgb(255u, 71u, 85u, 105u) : ParseUtil.PackArgb(255u, 150u, 150u, 155u);
        uint colFoldBadgeBg = isLight ? ParseUtil.PackArgb(210u, 226u, 232u, 240u) : ParseUtil.PackArgb(180u, 45u, 45u, 48u);
        uint colAccent = isLight ? ParseUtil.PackArgb(255u, 37u, 99u, 235u)
                       : (isHc ? ParseUtil.PackArgb(255u, 0u, 229u, 255u)
                       : ParseUtil.PackArgb(255u, 55u, 148u, 255u));
        uint colScrollTrack = isLight ? ParseUtil.PackArgb(230u, 241u, 245u, 249u)
                            : (isMid ? ParseUtil.PackArgb(230u, 9u, 13u, 22u)
                            : ParseUtil.PackArgb(230u, 30u, 30u, 30u));
        uint colScrollThumb = isLight ? ParseUtil.PackArgb(180u, 148u, 163u, 184u) : ParseUtil.PackArgb(192u, 66u, 66u, 71u);
        uint colScrollThumbActive = isLight ? ParseUtil.PackArgb(235u, 100u, 116u, 139u) : ParseUtil.PackArgb(235u, 90u, 90u, 96u);

        dc.FillRect(0.0f, 0.0f, w, h, colBg);
        dc.FillRect(0.0f, 0.0f, _gutterWidth, h, colGutter);
        dc.DrawLine(_gutterWidth, 0.0f, _gutterWidth, h, colBorder, 1.0f);

        float contentPixelW = GetContentPixelWidth();
        float vScrollBarW = ComputeVScrollBarWidth(w, h);
        float hScrollBarH = ComputeHScrollBarHeight(w, h, vScrollBarW);
        float clipX = _gutterWidth + 1.0f;
        float clipRight = Math.Maxf(clipX + 1.0f, w - vScrollBarW);
        float clipW = clipRight - clipX;
        float clipH = Math.Maxf(1.0f, h - hScrollBarH);

        int startVis = DocLineToVisibleRowIndex(_scrollFirstLine);
        int visibleCount = EditorMath.Maxi(1, (int)(clipH / _lineHeight) + 2);
        int endVis = EditorMath.Mini(_visibleDocLines.Length, startVis + visibleCount);
        int langKind = ResolveLangKind();
        bool hasSel = HasSelection;
        int selSLine = hasSel ? SelectionStartLine : -1;
        int selSCol = hasSel ? SelectionStartColumn : 0;
        int selELine = hasSel ? SelectionEndLine : -1;
        int selECol = hasSel ? SelectionEndColumn : 0;
        bool drawFinds = _findBarOpen && _findQuery.Length > 0 && _findMatchLines.Length > 0;

        // Render gutter: breakpoints, line numbers, and fold toggles [34..46px]
        dc.PushClip(0.0f, 0.0f, _gutterWidth, clipH);
        for (int vi = startVis; vi < endVis; vi += 1) {
            int ln = _visibleDocLines[vi];
            float rowY = (float)(vi - startVis) * _lineHeight + 4.0f;
            int oneBased = ln + 1;

            if (HasBreakpoint(oneBased)) {
                dc.FillEllipse(8.5f, rowY + (_lineHeight * 0.42f), 4.2f, 4.2f, colRed);
            }

            uint lnCol = (ln == _caretLine) ? colText : colMuted;
            dc.DrawText(
                EditorMath.IntToStr(oneBased),
                12.0f,
                rowY,
                21.0f,
                _lineHeight,
                FontFamily,
                FontSize - 1.5f,
                lnCol,
                HorizontalAlignment.Right,
                VerticalAlignment.Top);

            if (_foldEndByStart.ContainsKey(ln)) {
                bool folded = IsLineFolded(ln);
                uint foldCol = folded ? colAccent : colFoldGlyph;
                float fcx = 40.0f;
                float fcy = rowY + _lineHeight * 0.5f - 1.0f;
                if (folded) {
                    dc.DrawLine(fcx - 2.0f, fcy - 3.2f, fcx + 1.8f, fcy, foldCol, 1.4f);
                    dc.DrawLine(fcx + 1.8f, fcy, fcx - 2.0f, fcy + 3.2f, foldCol, 1.4f);
                } else {
                    dc.DrawLine(fcx - 3.2f, fcy - 1.6f, fcx, fcy + 1.8f, foldCol, 1.4f);
                    dc.DrawLine(fcx, fcy + 1.8f, fcx + 3.2f, fcy - 1.6f, foldCol, 1.4f);
                }
            }
        }
        dc.PopClip();

        // Render horizontally scrolled code viewport clipped to [ _gutterWidth + 1, w - vScrollBarW ]
        dc.PushClip(clipX, 0.0f, clipW, clipH);
        float baseTextX = _gutterWidth + 8.0f - _scrollOffsetX;
        float maxObservedVisibleW = contentPixelW;

        for (int vi = startVis; vi < endVis; vi += 1) {
            int ln = _visibleDocLines[vi];
            float rowY = (float)(vi - startVis) * _lineHeight + 4.0f;
            int oneBased = ln + 1;

            if (!hasSel && ln == _caretLine) {
                dc.FillRect(clipX, rowY - 2.0f, clipW, _lineHeight, colCaretRow);
            }
            if (oneBased == _activeExecLine) {
                dc.FillRect(clipX, rowY - 2.0f, clipW, _lineHeight, colExecRow);
            }

            string codeLine = _lines[ln];
            int codeLineCpLen = LineLen(codeLine);
            float linePxW = codeLineCpLen > 0 ? MeasurePrefixX(codeLine, codeLineCpLen) : 0.0f;
            if (linePxW > maxObservedVisibleW) {
                maxObservedVisibleW = linePxW;
            }

            if (drawFinds) {
                int mIdx = FirstFindMatchOnOrAfterLine(ln);
                if (mIdx >= 0) {
                    while (mIdx < _findMatchLines.Length && _findMatchLines[mIdx] == ln) {
                        int mc = _findMatchCols[mIdx];
                        int ml = _findMatchLens[mIdx];
                        float fx0 = baseTextX + MeasurePrefixX(codeLine, mc);
                        float fx1 = baseTextX + MeasurePrefixX(codeLine, mc + ml);
                        if (fx1 > clipX && fx0 < clipRight && fx1 > fx0) {
                            bool isActiveHit = (mIdx == _activeFindMatchIdx);
                            dc.FillRoundedRect(fx0, rowY - 1.0f, fx1 - fx0, _lineHeight - 2.0f, 2.0f, 2.0f, isActiveHit ? colFindActive : colFindMatch);
                            if (isActiveHit) {
                                dc.StrokeRoundedRect(fx0, rowY - 1.0f, fx1 - fx0, _lineHeight - 2.0f, 2.0f, 2.0f, colFindBorder, 1.0f);
                            }
                        }
                        mIdx += 1;
                    }
                }
            }

            if (hasSel && ln >= selSLine && ln <= selELine) {
                int c0 = (ln == selSLine) ? selSCol : 0;
                int c1 = (ln == selELine) ? selECol : codeLineCpLen;
                float x0 = baseTextX + MeasurePrefixX(codeLine, c0);
                float x1 = baseTextX + MeasurePrefixX(codeLine, c1);
                if (ln < selELine) {
                    x1 = Math.Maxf(x1 + 8.0f, x0 + 8.0f);
                }
                float sx0 = Math.Maxf(clipX, x0);
                float sx1 = Math.Minf(clipRight, x1);
                if (sx1 > sx0) {
                    dc.FillRect(sx0, rowY - 2.0f, sx1 - sx0, _lineHeight, colSelection);
                }
            }

            if (codeLine.Length > 0) {
                dc.DrawSyntaxLine(
                    codeLine,
                    baseTextX,
                    rowY,
                    Math.Maxf(w + _scrollOffsetX, linePxW + 64.0f),
                    _lineHeight,
                    FontFamily,
                    langKind,
                    FontSize,
                    colText);
            }

            if (IsLineFolded(ln)) {
                float badgeX = baseTextX + linePxW + 6.0f;
                dc.FillRoundedRect(badgeX, rowY, 22.0f, _lineHeight - 4.0f, 3.0f, 3.0f, colFoldBadgeBg);
                dc.StrokeRoundedRect(badgeX, rowY, 22.0f, _lineHeight - 4.0f, 3.0f, 3.0f, colBorder, 1.0f);
                dc.DrawText("⋯", badgeX, rowY - 1.0f, 22.0f, _lineHeight - 2.0f, FontFamily, FontSize - 1.0f, colAccent, HorizontalAlignment.Center, VerticalAlignment.Top);
            }

            for (int di = 0; di < _diagnostics.Length; di += 1) {
                CodeDiagnosticItem diag = _diagnostics[di];
                if (diag.Line == oneBased) {
                    float sx = baseTextX + MeasurePrefixX(codeLine, EditorMath.Maxi(0, diag.Column - 1));
                    float sw = Math.Maxf(18.0f, (float)diag.Length * (FontSize * 0.58f));
                    uint dCol = diag.Severity >= 2 ? colRed : colAmber;
                    dc.DrawLine(sx, rowY + _lineHeight - 3.0f, sx + sw, rowY + _lineHeight - 3.0f, dCol, 1.8f);
                }
            }
        }

        if (maxObservedVisibleW > _cachedContentPixelWidth) {
            _cachedContentPixelWidth = maxObservedVisibleW;
        }

        int caretVis = DocLineToVisibleRowIndex(_caretLine);
        if (IsFocused && !_isReadOnly && _visibleDocLines[caretVis] == _caretLine && caretVis >= startVis && caretVis < endVis) {
            float cx = baseTextX + MeasurePrefixX(_lines[_caretLine], _caretCol);
            float cy = (float)(caretVis - startVis) * _lineHeight + 3.0f;
            if (cx >= clipX - 1.0f && cx <= clipRight) {
                dc.FillRect(cx, cy, 2.0f, _lineHeight - 2.0f, colAccent);
            }
        }
        dc.PopClip();

        if (_completionVisible && _completions.Length > 0) {
            float rawPx = _gutterWidth + 8.0f - _scrollOffsetX + MeasurePrefixX(_lines[_caretLine], _caretCol);
            float px = Math.Clampf(rawPx, clipX + 2.0f, Math.Maxf(clipX + 2.0f, clipRight - 204.0f));
            float py = (float)(caretVis - startVis + 1) * _lineHeight + 4.0f;
            int showCnt = EditorMath.Mini(6, _completions.Length);
            float popH = (float)showCnt * 22.0f + 6.0f;
            if (py + popH > clipH && py > popH + _lineHeight) {
                py = py - popH - _lineHeight - 2.0f;
            }
            uint popBg = isLight ? ParseUtil.PackArgb(255u, 255u, 255u, 255u) : ParseUtil.PackArgb(255u, 30u, 41u, 59u);
            uint popBorder = isLight ? ParseUtil.PackArgb(255u, 203u, 213u, 225u) : ParseUtil.PackArgb(255u, 71u, 85u, 105u);
            uint popSel = isLight ? ParseUtil.PackArgb(255u, 37u, 99u, 235u) : ParseUtil.PackArgb(255u, 2u, 132u, 199u);
            uint popFg = isLight ? ParseUtil.PackArgb(255u, 15u, 23u, 42u) : ParseUtil.PackArgb(255u, 248u, 250u, 252u);
            uint popSelFg = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
            dc.FillRoundedRect(px, py, 200.0f, popH, 4.0f, 4.0f, popBg);
            dc.StrokeRoundedRect(px, py, 200.0f, popH, 4.0f, 4.0f, popBorder, 1.0f);
            for (int ci = 0; ci < showCnt; ci += 1) {
                float iy = py + 3.0f + (float)ci * 22.0f;
                bool isSel = (ci == _completionIndex);
                if (isSel) {
                    dc.FillRoundedRect(px + 3.0f, iy, 194.0f, 20.0f, 3.0f, 3.0f, popSel);
                }
                dc.DrawText(_completions[ci], px + 8.0f, iy + 2.0f, 184.0f, 20.0f, FontFamily, 12.0f, isSel ? popSelFg : popFg);
            }
        }

        bool showEditorScrollBars = IsMouseOver || _draggingVScroll || _draggingHScroll;
        bool vFull = _draggingVScroll || _hoverVScroll;
        bool hFull = _draggingHScroll || _hoverHScroll;

        // Vertical Scrollbar: hidden when idle, compact 3.5px thumb on panel hover, full 10px bar on scrollbar hover/drag
        if (vScrollBarW > 0.0f && showEditorScrollBars) {
            float vTrackX = w - 10.0f;
            float vTrackH = Math.Maxf(20.0f, h - hScrollBarH);
            if (vFull) {
                dc.FillRect(vTrackX, 0.0f, 10.0f, vTrackH, colScrollTrack);
                dc.DrawLine(vTrackX, 0.0f, vTrackX, vTrackH, colBorder, 1.0f);
            }

            int fullRows = EditorMath.Maxi(1, (int)((vTrackH - 6.0f) / _lineHeight));
            int totalVis = EditorMath.Maxi(1, _visibleDocLines.Length);
            float vRatio = Math.Clampf((float)fullRows / (float)totalVis, 0.05f, 1.0f);
            float vThumbH = Math.Clampf(vTrackH * vRatio, 22.0f, vTrackH);
            int maxFirstVis = EditorMath.Maxi(1, totalVis - fullRows);
            float vNorm = Math.Clampf((float)startVis / (float)maxFirstVis, 0.0f, 1.0f);
            float vThumbY = vNorm * Math.Maxf(0.0f, vTrackH - vThumbH);
            uint vThumbCol = vFull ? colScrollThumbActive : colScrollThumb;
            if (vFull) {
                dc.FillRoundedRect(vTrackX + 2.0f, vThumbY + 1.0f, 6.0f, Math.Maxf(10.0f, vThumbH - 2.0f), 3.0f, 3.0f, vThumbCol);
            } else {
                dc.FillRoundedRect(w - 5.5f, vThumbY + 2.0f, 3.5f, Math.Maxf(10.0f, vThumbH - 4.0f), 1.75f, 1.75f, vThumbCol);
            }
        }

        // Horizontal Scrollbar: hidden when idle, compact 3.5px thumb on panel hover, full 10px bar on scrollbar hover/drag
        if (hScrollBarH > 0.0f && showEditorScrollBars) {
            float hTrackX = _gutterWidth;
            float hTrackY = h - 10.0f;
            float hTrackW = Math.Maxf(20.0f, w - _gutterWidth - vScrollBarW);
            if (hFull) {
                dc.FillRect(hTrackX, hTrackY, hTrackW, 10.0f, colScrollTrack);
                dc.DrawLine(hTrackX, hTrackY, hTrackX + hTrackW, hTrackY, colBorder, 1.0f);
            }

            float textAreaW = Math.Maxf(40.0f, w - _gutterWidth - 8.0f - vScrollBarW - 4.0f);
            float maxOffX = Math.Maxf(1.0f, _cachedContentPixelWidth + 28.0f - textAreaW);
            float totalHorizW = textAreaW + maxOffX;
            float hRatio = Math.Clampf(textAreaW / Math.Maxf(1.0f, totalHorizW), 0.05f, 1.0f);
            float hThumbW = Math.Clampf(hTrackW * hRatio, 22.0f, hTrackW);
            float hNorm = Math.Clampf(_scrollOffsetX / maxOffX, 0.0f, 1.0f);
            float hThumbX = hTrackX + hNorm * Math.Maxf(0.0f, hTrackW - hThumbW);
            uint hThumbCol = hFull ? colScrollThumbActive : colScrollThumb;
            if (hFull) {
                dc.FillRoundedRect(hThumbX + 1.0f, hTrackY + 2.0f, Math.Maxf(10.0f, hThumbW - 2.0f), 6.0f, 3.0f, 3.0f, hThumbCol);
            } else {
                dc.FillRoundedRect(hThumbX + 2.0f, h - 5.5f, Math.Maxf(10.0f, hThumbW - 4.0f), 3.5f, 1.75f, 1.75f, hThumbCol);
            }
        }

        if (vScrollBarW > 0.0f && hScrollBarH > 0.0f && (vFull || hFull)) {
            dc.FillRect(w - 10.0f, h - 10.0f, 10.0f, 10.0f, colGutter);
            dc.DrawLine(w - 10.0f, h - 10.0f, w, h - 10.0f, colBorder, 1.0f);
            dc.DrawLine(w - 10.0f, h - 10.0f, w - 10.0f, h, colBorder, 1.0f);
        }
    }

    private bool IsFoldDelimiterText(string s) {
        if (s == null || s.Length == 0) { return false; }
        return s.Contains("{") || s.Contains("}") || s.Contains("<") || s.Contains(">") || s.Contains("/") || s.Contains("*");
    }

    private void NotifyBufferEdited(int editLine, int deltaLines) {
        NotifyBufferEditedEx(editLine, deltaLines, true);
    }

    private void NotifyBufferEditedEx(int editLine, int deltaLines, bool maybeFoldChanged) {
        _contentWidthDirty = true;
        if (deltaLines != 0 || maybeFoldChanged) {
            ShiftFoldsOnLineDelta(editLine, deltaLines);
            RebuildFoldRegions();
        }
        if (_findBarOpen && _findQuery.Length > 0) {
            RebuildFindMatches(true);
            UpdateFindCountBadge();
        }
    }

    private void RaiseCodeTextChanged() {
        string payload = EmitEmptyTextChangedPayload ? "" : Text;
        TextChanged(this, new TextChangedEventArgs(payload, this));
    }

    public void ClearUndoHistory() {
        _undoTexts = new string[0];
        _undoCaretLines = new int[0];
        _undoCaretCols = new int[0];
        _redoTexts = new string[0];
        _redoCaretLines = new int[0];
        _redoCaretCols = new int[0];
        _lastUndoEditKind = 0;
    }

    public bool CanUndo() {
        return _undoTexts != null && _undoTexts.Length > 0;
    }

    public bool CanRedo() {
        return _redoTexts != null && _redoTexts.Length > 0;
    }

    public void RecordExternalEditSnapshot() {
        RecordCodeUndoSnapshot(4);
    }

    private void RecordCodeUndoSnapshot(int editKind) {
        if (_suppressUndoSnapshot) { return; }
        bool coalesce = (editKind == 1 && _lastUndoEditKind == 1 &&
                         _undoTexts != null && _undoTexts.Length > 0 &&
                         (_redoTexts == null || _redoTexts.Length == 0));
        if (!coalesce) {
            if (_undoTexts.Length >= 96) {
                string[] nt = new string[0];
                int[] nl = new int[0];
                int[] nc = new int[0];
                for (int i = 1; i < _undoTexts.Length; i += 1) {
                    nt.Push(_undoTexts[i]);
                    nl.Push(_undoCaretLines[i]);
                    nc.Push(_undoCaretCols[i]);
                }
                _undoTexts = nt;
                _undoCaretLines = nl;
                _undoCaretCols = nc;
            }
            _undoTexts.Push(Text);
            _undoCaretLines.Push(_caretLine);
            _undoCaretCols.Push(_caretCol);
        }
        _redoTexts = new string[0];
        _redoCaretLines = new int[0];
        _redoCaretCols = new int[0];
        _lastUndoEditKind = editKind;
    }

    private void RestoreCodeSnapshotInternal(string snapText, int snapLine, int snapCol) {
        _suppressUndoSnapshot = true;
        string norm = (snapText == null ? "" : snapText).Replace("\r\n", "\n").Replace("\r", "\n");
        string[] split = norm.Split("\n");
        if (split == null || split.Length == 0) {
            _lines = new string[1];
            _lines[0] = "";
        } else {
            _lines = split;
        }
        _caretLine = EditorMath.Clampi(snapLine, 0, _lines.Length - 1);
        _caretCol = EditorMath.Clampi(snapCol, 0, LineLen(_lines[_caretLine]));
        _anchorLine = _caretLine;
        _anchorCol = _caretCol;
        _isDragSelecting = false;
        _contentWidthDirty = true;
        RebuildFoldRegions();
        if (_findBarOpen && _findQuery.Length > 0) {
            RebuildFindMatches(false);
            UpdateFindCountBadge();
        }
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        BumpPropEpoch();
        InvalidateEditor();
        _suppressUndoSnapshot = false;
        CaretMoved(this, EventArgs.Empty());
        TextChanged(this, new TextChangedEventArgs(Text, this));
    }

    public bool Undo() {
        if (_isReadOnly) { return false; }
        if (_undoTexts == null || _undoTexts.Length == 0) { return true; }
        int topIdx = _undoTexts.Length - 1;
        string targetTxt = _undoTexts[topIdx];
        int targetLn = _undoCaretLines[topIdx];
        int targetCol = _undoCaretCols[topIdx];

        string[] nextU = new string[0];
        int[] nextUL = new int[0];
        int[] nextUC = new int[0];
        for (int i = 0; i < topIdx; i += 1) {
            nextU.Push(_undoTexts[i]);
            nextUL.Push(_undoCaretLines[i]);
            nextUC.Push(_undoCaretCols[i]);
        }
        _undoTexts = nextU;
        _undoCaretLines = nextUL;
        _undoCaretCols = nextUC;

        _redoTexts.Push(Text);
        _redoCaretLines.Push(_caretLine);
        _redoCaretCols.Push(_caretCol);
        _lastUndoEditKind = 0;
        RestoreCodeSnapshotInternal(targetTxt, targetLn, targetCol);
        return true;
    }

    public bool Redo() {
        if (_isReadOnly) { return false; }
        if (_redoTexts == null || _redoTexts.Length == 0) { return true; }
        int topIdx = _redoTexts.Length - 1;
        string targetTxt = _redoTexts[topIdx];
        int targetLn = _redoCaretLines[topIdx];
        int targetCol = _redoCaretCols[topIdx];

        string[] nextR = new string[0];
        int[] nextRL = new int[0];
        int[] nextRC = new int[0];
        for (int i = 0; i < topIdx; i += 1) {
            nextR.Push(_redoTexts[i]);
            nextRL.Push(_redoCaretLines[i]);
            nextRC.Push(_redoCaretCols[i]);
        }
        _redoTexts = nextR;
        _redoCaretLines = nextRL;
        _redoCaretCols = nextRC;

        _undoTexts.Push(Text);
        _undoCaretLines.Push(_caretLine);
        _undoCaretCols.Push(_caretCol);
        _lastUndoEditKind = 0;
        RestoreCodeSnapshotInternal(targetTxt, targetLn, targetCol);
        return true;
    }

    private bool DeleteSelectionInternal(bool notify) {
        if (_isReadOnly || !HasSelection) { return false; }
        if (notify) {
            RecordCodeUndoSnapshot(4);
        }
        int sLine = SelectionStartLine;
        int sCol = SelectionStartColumn;
        int eLine = SelectionEndLine;
        int eCol = SelectionEndColumn;

        string head = LineSlice(_lines[sLine], 0, sCol);
        string tail = LineTail(_lines[eLine], eCol);
        _lines[sLine] = head + tail;
        for (int r = eLine; r > sLine; r -= 1) {
            _lines.RemoveAt(r);
        }
        int removedLines = eLine - sLine;
        _caretLine = EditorMath.Clampi(sLine, 0, _lines.Length - 1);
        _caretCol = EditorMath.Clampi(sCol, 0, LineLen(_lines[_caretLine]));
        _anchorLine = _caretLine;
        _anchorCol = _caretCol;
        NotifyBufferEdited(sLine, -removedLines);
        if (notify) {
            EnsureCaretScrolledIntoView();
            SyncCodeImeCaret();
            BumpPropEpoch();
            InvalidateEditor();
            CaretMoved(this, EventArgs.Empty());
            TextChanged(this, new TextChangedEventArgs(Text, this));
        }
        return true;
    }

    private void InsertTextAtCaret(string ins) {
        if (_isReadOnly || ins == null || ins.Length == 0) { return; }
        int insKind = 4;
        if (!HasSelection && ins.Length == 1 && IsXmlNameChar(ins) && ins != "." && ins != "-" && ins != ":") {
            insKind = 1;
        } else if (!HasSelection && ins.Length == 1) {
            insKind = 2;
        }
        RecordCodeUndoSnapshot(insKind);
        bool hadSelection = HasSelection;
        if (hadSelection) {
            DeleteSelectionInternal(false);
        }
        int baseLine = _caretLine;
        string cur = _lines[_caretLine];
        int curLen = LineLen(cur);
        int col = EditorMath.Clampi(_caretCol, 0, curLen);
        string left = LineSlice(cur, 0, col);
        string right = LineTail(cur, col);

        string clean = ins.Replace("\r\n", "\n").Replace("\r", "\n");
        string[] parts = clean.Split("\n");
        int addedLines = 0;
        if (parts.Length <= 1) {
            _lines[_caretLine] = left + clean + right;
            _caretCol = col + LineLen(clean);
        } else {
            addedLines = parts.Length - 1;
            _lines[_caretLine] = left + parts[0];
            for (int p = 1; p < parts.Length - 1; p += 1) {
                _lines.Insert(_caretLine + p, parts[p]);
            }
            string lastPart = parts[parts.Length - 1];
            _lines.Insert(_caretLine + parts.Length - 1, lastPart + right);
            _caretLine += parts.Length - 1;
            _caretCol = LineLen(lastPart);
        }
        _anchorLine = _caretLine;
        _anchorCol = _caretCol;
        bool maybeFold = hadSelection || addedLines != 0 || IsFoldDelimiterText(clean);
        NotifyBufferEditedEx(baseLine, addedLines, maybeFold);
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        BumpPropEpoch();
        InvalidateEditor();
        CaretMoved(this, EventArgs.Empty());
        RaiseCodeTextChanged();
    }

    private string TryExtractXmlOpenTagForAutoClose() {
        int startScan = EditorMath.Maxi(0, _caretLine - 20);
        string prefix = "";
        for (int sl = startScan; sl < _caretLine; sl += 1) {
            prefix = prefix + _lines[sl] + "\n";
        }
        string curLine = _lines[_caretLine];
        int curCol = EditorMath.Clampi(_caretCol, 0, LineLen(curLine));
        prefix = prefix + LineSlice(curLine, 0, curCol);

        int lastLtByte = -1;
        int searchPos = 0;
        while (searchPos < prefix.Length) {
            int rel = searchPos == 0 ? prefix.IndexOf("<") : prefix.Substring(searchPos).IndexOf("<");
            if (rel < 0) { break; }
            lastLtByte = searchPos + rel;
            searchPos = lastLtByte + 1;
        }
        if (lastLtByte < 0) { return ""; }
        string body = prefix.Substring(lastLtByte + 1);
        if (body.Length == 0) { return ""; }
        if (body.StartsWith("/") || body.StartsWith("!") || body.StartsWith("?")) { return ""; }
        if (!IsXmlNameStartChar(body.Substring(0, 1))) { return ""; }

        int nameEnd = 1;
        while (nameEnd < body.Length && IsXmlNameChar(body.Substring(nameEnd, 1))) {
            nameEnd += 1;
        }
        string tagName = body.Substring(0, nameEnd);
        if (nameEnd < body.Length) {
            string sep = body.Substring(nameEnd, 1);
            if (sep != " " && sep != "\t" && sep != "\n" && sep != "\r") { return ""; }
        }

        bool inDq = false;
        bool inSq = false;
        string lastNonWs = "";
        for (int bi = nameEnd; bi < body.Length; bi += 1) {
            string ch = body.Substring(bi, 1);
            if (!inSq && ch == "\"") { inDq = !inDq; continue; }
            if (!inDq && ch == "'") { inSq = !inSq; continue; }
            if (!inDq && !inSq) {
                if (ch == ">" || ch == "<") { return ""; }
                if (ch != " " && ch != "\t" && ch != "\n" && ch != "\r") {
                    lastNonWs = ch;
                }
            }
        }
        if (inDq || inSq || lastNonWs == "/") { return ""; }

        string rightTrim = LineTail(curLine, curCol).Trim();
        if (rightTrim.StartsWith("</" + tagName + ">")) { return ""; }
        return tagName;
    }

    private void InsertXmlAutoClosedTag(string tagName) {
        RecordCodeUndoSnapshot(4);
        string cur = _lines[_caretLine];
        int curLen = LineLen(cur);
        int col = EditorMath.Clampi(_caretCol, 0, curLen);
        string left = LineSlice(cur, 0, col);
        string right = LineTail(cur, col);
        _lines[_caretLine] = left + "></" + tagName + ">" + right;
        _caretCol = col + 1;
        _anchorLine = _caretLine;
        _anchorCol = _caretCol;
        NotifyBufferEdited(_caretLine, 0);
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        BumpPropEpoch();
        InvalidateEditor();
        CaretMoved(this, EventArgs.Empty());
        TextChanged(this, new TextChangedEventArgs(Text, this));
    }

    private void InsertSmartNewline() {
        if (_isReadOnly) { return; }
        RecordCodeUndoSnapshot(4);
        bool prevSuppress = _suppressUndoSnapshot;
        _suppressUndoSnapshot = true;
        if (HasSelection) {
            DeleteSelectionInternal(false);
        }
        string cur = _lines[_caretLine];
        int curLen = LineLen(cur);
        int col = EditorMath.Clampi(_caretCol, 0, curLen);
        int spaces = 0;
        while (spaces < curLen && LineSlice(cur, spaces, 1) == " ") { spaces += 1; }
        string leftSlice = LineSlice(cur, 0, col);
        string rightSlice = LineTail(cur, col);
        string trimmedLeft = leftSlice.Trim();
        string trimmedRight = rightSlice.Trim();

        string baseIndent = "";
        for (int bi = 0; bi < spaces; bi += 1) { baseIndent = baseIndent + " "; }

        if ((_language == "xaml" || _language == "xml") &&
            trimmedLeft.EndsWith(">") && !trimmedLeft.EndsWith("/>") && !trimmedLeft.StartsWith("</") &&
            trimmedRight.StartsWith("</")) {
            string innerIndent = baseIndent + "    ";
            int origLine = _caretLine;
            _lines[origLine] = leftSlice;
            _lines.Insert(origLine + 1, innerIndent);
            _lines.Insert(origLine + 2, baseIndent + rightSlice);
            _caretLine = origLine + 1;
            _caretCol = LineLen(innerIndent);
            _anchorLine = _caretLine;
            _anchorCol = _caretCol;
            NotifyBufferEdited(origLine, 2);
            EnsureCaretScrolledIntoView();
            SyncCodeImeCaret();
            BumpPropEpoch();
            InvalidateEditor();
            CaretMoved(this, EventArgs.Empty());
            TextChanged(this, new TextChangedEventArgs(Text, this));
            _suppressUndoSnapshot = prevSuppress;
            return;
        }

        if (trimmedLeft.EndsWith("{") || (trimmedLeft.EndsWith(">") && !trimmedLeft.EndsWith("/>") && !trimmedLeft.StartsWith("</"))) {
            spaces += 4;
        }
        string indent = "";
        for (int i = 0; i < spaces; i += 1) { indent = indent + " "; }
        InsertTextAtCaret("\n" + indent);
        _suppressUndoSnapshot = prevSuppress;
    }

    private void BackspaceAtCaret() {
        if (_isReadOnly) { return; }
        if (HasSelection) {
            DeleteSelectionInternal(true);
            return;
        }
        RecordCodeUndoSnapshot(3);
        string cur = _lines[_caretLine];
        int editLn = _caretLine;
        int deltaLn = 0;
        string removedCh = "";
        if (_caretCol > 0) {
            removedCh = LineSlice(cur, _caretCol - 1, 1);
            _lines[_caretLine] = LineSlice(cur, 0, _caretCol - 1) + LineTail(cur, _caretCol);
            _caretCol -= 1;
        } else if (_caretLine > 0) {
            string prev = _lines[_caretLine - 1];
            int joinCol = LineLen(prev);
            _lines[_caretLine - 1] = prev + cur;
            _lines.RemoveAt(_caretLine);
            _caretLine -= 1;
            _caretCol = joinCol;
            editLn = _caretLine;
            deltaLn = -1;
        } else {
            return;
        }
        _anchorLine = _caretLine;
        _anchorCol = _caretCol;
        NotifyBufferEditedEx(editLn, deltaLn, deltaLn != 0 || IsFoldDelimiterText(removedCh));
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        BumpPropEpoch();
        InvalidateEditor();
        CaretMoved(this, EventArgs.Empty());
        RaiseCodeTextChanged();
    }

    private void DeleteAtCaret() {
        if (_isReadOnly) { return; }
        if (HasSelection) {
            DeleteSelectionInternal(true);
            return;
        }
        RecordCodeUndoSnapshot(3);
        string cur = _lines[_caretLine];
        int curLen = LineLen(cur);
        int deltaLn = 0;
        string removedCh = "";
        if (_caretCol < curLen) {
            removedCh = LineSlice(cur, _caretCol, 1);
            _lines[_caretLine] = LineSlice(cur, 0, _caretCol) + LineTail(cur, _caretCol + 1);
        } else if (_caretLine + 1 < _lines.Length) {
            _lines[_caretLine] = cur + _lines[_caretLine + 1];
            _lines.RemoveAt(_caretLine + 1);
            deltaLn = -1;
        } else {
            return;
        }
        _anchorLine = _caretLine;
        _anchorCol = _caretCol;
        NotifyBufferEditedEx(_caretLine, deltaLn, deltaLn != 0 || IsFoldDelimiterText(removedCh));
        EnsureCaretScrolledIntoView();
        SyncCodeImeCaret();
        BumpPropEpoch();
        InvalidateEditor();
        RaiseCodeTextChanged();
    }

    public override void OnGotFocus() {
        base.OnGotFocus();
        SyncCodeImeCaret();
        InvalidateEditor();
    }

    public override void OnLostFocus() {
        base.OnLostFocus();
        if (_isDragSelecting || _draggingVScroll || _draggingHScroll) {
            _isDragSelecting = false;
            _draggingVScroll = false;
            _draggingHScroll = false;
            ReleaseMouseCapture();
        }
        SyncCodeImeCaret();
        InvalidateEditor();
    }

    private void ApplyVScrollFromThumbY(float thumbY, float vTrackH, float vThumbH, int maxFirstVis) {
        float travel = Math.Maxf(1.0f, vTrackH - vThumbH);
        float norm = Math.Clampf(thumbY / travel, 0.0f, 1.0f);
        int targetVis = EditorMath.Clampi(EditorMath.RoundToInt(norm * (float)maxFirstVis), 0, _visibleDocLines.Length - 1);
        _scrollFirstLine = _visibleDocLines[targetVis];
        SyncCodeImeCaret();
        InvalidateEditor();
    }

    private void ApplyHScrollFromThumbX(float relThumbX, float hTrackW, float hThumbW, float maxOffX) {
        float travel = Math.Maxf(1.0f, hTrackW - hThumbW);
        float norm = Math.Clampf(relThumbX / travel, 0.0f, 1.0f);
        _scrollOffsetX = Math.Clampf(norm * maxOffX, 0.0f, maxOffX);
        SyncCodeImeCaret();
        InvalidateEditor();
    }

    public override void OnMouseLeftButtonDown(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonDown(e);
        if (e.Handled) { return; }
        Focus();
        if (_completionVisible) { _completionVisible = false; }
        float lx = ParseUtil.IsValidHandle(__nativeHandle) ? Visual_ScreenToLocal(__nativeHandle, e.X, e.Y, 0) : e.X;
        float ly = ParseUtil.IsValidHandle(__nativeHandle) ? Visual_ScreenToLocal(__nativeHandle, e.X, e.Y, 1) : e.Y;

        float w = Math.Maxf(120.0f, ActualWidth > 0.0f ? ActualWidth : 640.0f);
        float h = Math.Maxf(60.0f, ActualHeight > 0.0f ? ActualHeight : 360.0f);
        float vBarW = ComputeVScrollBarWidth(w, h);
        float hBarH = ComputeHScrollBarHeight(w, h, vBarW);

        // 1. Vertical scrollbar hit-test (right 10px edge)
        if (vBarW > 0.0f && lx >= w - 10.0f && ly < h - hBarH) {
            float vTrackH = Math.Maxf(20.0f, h - hBarH);
            int fullRows = EditorMath.Maxi(1, (int)((vTrackH - 6.0f) / _lineHeight));
            int totalVis = EditorMath.Maxi(1, _visibleDocLines.Length);
            float vRatio = Math.Clampf((float)fullRows / (float)totalVis, 0.05f, 1.0f);
            float vThumbH = Math.Clampf(vTrackH * vRatio, 22.0f, vTrackH);
            int maxFirstVis = EditorMath.Maxi(1, totalVis - fullRows);
            int startVis = DocLineToVisibleRowIndex(_scrollFirstLine);
            float vNorm = Math.Clampf((float)startVis / (float)maxFirstVis, 0.0f, 1.0f);
            float vThumbY = vNorm * Math.Maxf(0.0f, vTrackH - vThumbH);

            if (ly >= vThumbY && ly <= vThumbY + vThumbH) {
                _draggingVScroll = true;
                _vScrollGrabOffset = ly - vThumbY;
            } else {
                float jumpThumbY = Math.Clampf(ly - vThumbH * 0.5f, 0.0f, Math.Maxf(0.0f, vTrackH - vThumbH));
                ApplyVScrollFromThumbY(jumpThumbY, vTrackH, vThumbH, maxFirstVis);
                int jumpedVis = DocLineToVisibleRowIndex(_scrollFirstLine);
                float jumpedThumbY = Math.Clampf((float)jumpedVis / (float)maxFirstVis, 0.0f, 1.0f) * Math.Maxf(0.0f, vTrackH - vThumbH);
                _draggingVScroll = true;
                _vScrollGrabOffset = ly - jumpedThumbY;
            }
            CaptureMouse();
            e.Handled = true;
            return;
        }

        // 2. Horizontal scrollbar hit-test (bottom 10px edge)
        if (hBarH > 0.0f && ly >= h - 10.0f && lx >= _gutterWidth && lx < w - vBarW) {
            float hTrackW = Math.Maxf(20.0f, w - _gutterWidth - vBarW);
            float textAreaW = Math.Maxf(40.0f, w - _gutterWidth - 8.0f - vBarW - 4.0f);
            float maxOffX = Math.Maxf(1.0f, GetContentPixelWidth() + 28.0f - textAreaW);
            float totalHorizW = textAreaW + maxOffX;
            float hRatio = Math.Clampf(textAreaW / Math.Maxf(1.0f, totalHorizW), 0.05f, 1.0f);
            float hThumbW = Math.Clampf(hTrackW * hRatio, 22.0f, hTrackW);
            float hNorm = Math.Clampf(_scrollOffsetX / maxOffX, 0.0f, 1.0f);
            float hThumbRelX = hNorm * Math.Maxf(0.0f, hTrackW - hThumbW);
            float relClickX = lx - _gutterWidth;

            if (relClickX >= hThumbRelX && relClickX <= hThumbRelX + hThumbW) {
                _draggingHScroll = true;
                _hScrollGrabOffset = relClickX - hThumbRelX;
            } else {
                float jumpThumbX = Math.Clampf(relClickX - hThumbW * 0.5f, 0.0f, Math.Maxf(0.0f, hTrackW - hThumbW));
                ApplyHScrollFromThumbX(jumpThumbX, hTrackW, hThumbW, maxOffX);
                float jumpedThumbX = Math.Clampf(_scrollOffsetX / maxOffX, 0.0f, 1.0f) * Math.Maxf(0.0f, hTrackW - hThumbW);
                _draggingHScroll = true;
                _hScrollGrabOffset = relClickX - jumpedThumbX;
            }
            CaptureMouse();
            e.Handled = true;
            return;
        }

        if (vBarW > 0.0f && hBarH > 0.0f && lx >= w - 10.0f && ly >= h - 10.0f) {
            e.Handled = true;
            return;
        }

        // 3. Gutter hit-test: [34..46px] fold toggle vs breakpoint toggle
        int clickedLine = HitTestLineIndex(ly);
        if (lx < _gutterWidth) {
            if (lx >= 34.0f && HasFoldAtLine(clickedLine)) {
                ToggleFoldAtLine(clickedLine);
            } else {
                ToggleBreakpoint(clickedLine + 1);
            }
            e.Handled = true;
            return;
        }

        // 4. Code text column hit-testing with horizontal _scrollOffsetX
        string lnText = _lines[clickedLine];
        int lineLen = LineLen(lnText);
        int col = HitTestColumnInLine(lnText, lx - (_gutterWidth + 8.0f) + _scrollOffsetX);
        if (e.ClickCount >= 3) {
            int endSelLine = (IsLineFolded(clickedLine) && _foldEndByStart.ContainsKey(clickedLine)) ? _foldEndByStart[clickedLine] : clickedLine;
            if (endSelLine + 1 < _lines.Length) {
                int nextVisIdx = DocLineToVisibleRowIndex(clickedLine) + 1;
                if (nextVisIdx < _visibleDocLines.Length) {
                    _anchorLine = clickedLine;
                    _anchorCol = 0;
                    _caretLine = _visibleDocLines[nextVisIdx];
                    _caretCol = 0;
                    SyncCodeImeCaret();
                    InvalidateEditor();
                    CaretMoved(this, EventArgs.Empty());
                } else {
                    SetSelection(clickedLine, 0, clickedLine, lineLen);
                }
            } else {
                SetSelection(clickedLine, 0, clickedLine, lineLen);
            }
        } else if (e.ClickCount == 2) {
            int probe = col >= lineLen && lineLen > 0 ? lineLen - 1 : col;
            if (lineLen > 0 && IsWordChar(LineSlice(lnText, probe, 1))) {
                int wStart = probe;
                int wEnd = probe + 1;
                while (wStart > 0 && IsWordChar(LineSlice(lnText, wStart - 1, 1))) { wStart -= 1; }
                while (wEnd < lineLen && IsWordChar(LineSlice(lnText, wEnd, 1))) { wEnd += 1; }
                SetSelection(clickedLine, wStart, clickedLine, wEnd);
            } else {
                MoveCaretVisibleRowInternal(clickedLine, col, false);
            }
        } else {
            bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
            MoveCaretVisibleRowInternal(clickedLine, col, shift);
            _isDragSelecting = true;
            CaptureMouse();
        }
        e.Handled = true;
    }

    public override void OnMouseMove(MouseEventArgs e) {
        base.OnMouseMove(e);
        float lx = ParseUtil.IsValidHandle(__nativeHandle) ? Visual_ScreenToLocal(__nativeHandle, e.X, e.Y, 0) : e.X;
        float ly = ParseUtil.IsValidHandle(__nativeHandle) ? Visual_ScreenToLocal(__nativeHandle, e.X, e.Y, 1) : e.Y;
        float w = Math.Maxf(120.0f, ActualWidth > 0.0f ? ActualWidth : 640.0f);
        float h = Math.Maxf(60.0f, ActualHeight > 0.0f ? ActualHeight : 360.0f);
        float vBarW = ComputeVScrollBarWidth(w, h);
        float hBarH = ComputeHScrollBarHeight(w, h, vBarW);

        if (_draggingVScroll) {
            float vTrackH = Math.Maxf(20.0f, h - hBarH);
            int fullRows = EditorMath.Maxi(1, (int)((vTrackH - 6.0f) / _lineHeight));
            int totalVis = EditorMath.Maxi(1, _visibleDocLines.Length);
            float vRatio = Math.Clampf((float)fullRows / (float)totalVis, 0.05f, 1.0f);
            float vThumbH = Math.Clampf(vTrackH * vRatio, 22.0f, vTrackH);
            int maxFirstVis = EditorMath.Maxi(1, totalVis - fullRows);
            ApplyVScrollFromThumbY(ly - _vScrollGrabOffset, vTrackH, vThumbH, maxFirstVis);
            e.Handled = true;
            return;
        }

        if (_draggingHScroll) {
            float hTrackW = Math.Maxf(20.0f, w - _gutterWidth - vBarW);
            float textAreaW = Math.Maxf(40.0f, w - _gutterWidth - 8.0f - vBarW - 4.0f);
            float maxOffX = Math.Maxf(1.0f, GetContentPixelWidth() + 28.0f - textAreaW);
            float totalHorizW = textAreaW + maxOffX;
            float hRatio = Math.Clampf(textAreaW / Math.Maxf(1.0f, totalHorizW), 0.05f, 1.0f);
            float hThumbW = Math.Clampf(hTrackW * hRatio, 22.0f, hTrackW);
            ApplyHScrollFromThumbX((lx - _gutterWidth) - _hScrollGrabOffset, hTrackW, hThumbW, maxOffX);
            e.Handled = true;
            return;
        }

        bool hovV = vBarW > 0.0f && lx >= w - 10.0f && lx <= w && ly >= 0.0f && ly < h - hBarH;
        bool hovH = hBarH > 0.0f && ly >= h - 10.0f && ly <= h && lx >= _gutterWidth && lx < w - vBarW;
        if (hovV != _hoverVScroll || hovH != _hoverHScroll) {
            _hoverVScroll = hovV;
            _hoverHScroll = hovH;
            InvalidateEditor();
        }

        if (!_isDragSelecting) { return; }
        int curFirstVis = DocLineToVisibleRowIndex(_scrollFirstLine);
        if (ly < 4.0f && curFirstVis > 0) {
            _scrollFirstLine = _visibleDocLines[curFirstVis - 1];
        } else if (ly > h - hBarH - 4.0f && curFirstVis + 1 < _visibleDocLines.Length) {
            _scrollFirstLine = _visibleDocLines[curFirstVis + 1];
        }
        float maxDragOffX = ComputeMaxScrollOffsetX(w, h);
        if (lx < _gutterWidth + 6.0f && _scrollOffsetX > 0.0f) {
            _scrollOffsetX = Math.Maxf(0.0f, _scrollOffsetX - 24.0f);
        } else if (lx > w - vBarW - 6.0f && _scrollOffsetX < maxDragOffX) {
            _scrollOffsetX = Math.Minf(maxDragOffX, _scrollOffsetX + 24.0f);
        }
        int line = HitTestLineIndex(ly);
        int col = HitTestColumnInLine(_lines[line], lx - (_gutterWidth + 8.0f) + _scrollOffsetX);
        MoveCaretVisibleRowInternal(line, col, true);
        e.Handled = true;
    }

    public override void OnMouseEnter(MouseEventArgs e) {
        base.OnMouseEnter(e);
        InvalidateEditor();
    }

    public override void OnMouseLeave(MouseEventArgs e) {
        base.OnMouseLeave(e);
        _hoverVScroll = false;
        _hoverHScroll = false;
        InvalidateEditor();
    }

    public override void OnMouseLeftButtonUp(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonUp(e);
        if (_draggingVScroll || _draggingHScroll || _isDragSelecting) {
            _draggingVScroll = false;
            _draggingHScroll = false;
            _isDragSelecting = false;
            ReleaseMouseCapture();
            InvalidateEditor();
            e.Handled = true;
        }
    }

    public override void OnMouseWheel(MouseWheelEventArgs e) {
        base.OnMouseWheel(e);
        if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl())) {
            float rawZoomDelta = Math.Absf(e.DeltaY) > 0.001f ? e.DeltaY : e.Delta;
            if (Math.Absf(rawZoomDelta) > 0.0001f) {
                float step = rawZoomDelta > 0.0f ? 1.0f : -1.0f;
                float nextFs = Math.Clampf(FontSize + step, 10.0f, 24.0f);
                if (Math.Absf(nextFs - FontSize) > 0.01f) {
                    FontSize = nextFs;
                    _lineHeight = Math.Maxf(16.0f, EditorMath.Floorf(nextFs * 1.54f + 0.5f));
                    _contentWidthDirty = true;
                    SyncCodeImeCaret();
                    InvalidateEditor();
                }
            }
            e.Handled = true;
            return;
        }
        float w = Math.Maxf(120.0f, ActualWidth > 0.0f ? ActualWidth : 640.0f);
        float h = Math.Maxf(60.0f, ActualHeight > 0.0f ? ActualHeight : 360.0f);
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        float maxOffX = ComputeMaxScrollOffsetX(w, h);

        if (Math.Absf(e.DeltaX) > 0.001f) {
            float dxPx = -e.DeltaX * 48.0f;
            _scrollOffsetX = Math.Clampf(_scrollOffsetX + dxPx, 0.0f, maxOffX);
        }
        if (shift && Math.Absf(e.DeltaY) > 0.001f) {
            float shiftPx = (e.DeltaY > 0.0f ? -1.0f : 1.0f) * 56.0f;
            _scrollOffsetX = Math.Clampf(_scrollOffsetX + shiftPx, 0.0f, maxOffX);
            SyncCodeImeCaret();
            InvalidateEditor();
            e.Handled = true;
            return;
        }
        if (Math.Absf(e.DeltaY) > 0.001f || e.Delta != 0) {
            int deltaVis = e.Delta > 0 ? -3 : 3;
            int curVis = DocLineToVisibleRowIndex(_scrollFirstLine);
            int nextVis = EditorMath.Clampi(curVis + deltaVis, 0, _visibleDocLines.Length - 1);
            _scrollFirstLine = _visibleDocLines[nextVis];
        }
        SyncCodeImeCaret();
        InvalidateEditor();
        e.Handled = true;
    }

    public override void OnKeyDown(KeyEventArgs e) {
        base.OnKeyDown(e);
        if (!IsEnabled || e.Handled) { return; }
        bool shift = e.IsShiftDown;

        if (e.IsControlDown && e.Key == KeyCode.F) {
            OpenFindBar(false);
            e.Handled = true;
            return;
        }
        if (e.IsControlDown && e.Key == KeyCode.H) {
            OpenFindBar(true);
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.F3 && (_findBarOpen || _findQuery.Length > 0)) {
            if (shift) { FindPrevious(); }
            else { FindNext(); }
            e.Handled = true;
            return;
        }
        if (e.IsControlDown && e.Key == KeyCode.S) {
            SaveRequested(this, EventArgs.Empty());
            e.Handled = true;
            return;
        }

        if (IsFindInputFocused()) {
            if (e.Key == KeyCode.Escape) {
                CloseFindBar();
                e.Handled = true;
            }
            return;
        }

        if (e.IsControlDown && e.Key == KeyCode.Z) {
            if (shift) { Redo(); }
            else { Undo(); }
            e.Handled = true;
            return;
        }
        if (e.IsControlDown && e.Key == KeyCode.Y) {
            Redo();
            e.Handled = true;
            return;
        }
        if (e.IsControlDown && e.Key == KeyCode.A) {
            SelectAll();
            e.Handled = true;
            return;
        }
        if (e.IsControlDown && e.Key == KeyCode.C) {
            CopySelection();
            e.Handled = true;
            return;
        }
        if (e.IsControlDown && e.Key == KeyCode.X) {
            CutSelection();
            e.Handled = true;
            return;
        }
        if (e.IsControlDown && e.Key == KeyCode.V) {
            string clip = Host_GetClipboardText();
            if (clip != null && clip.Length > 0) { InsertTextAtCaret(clip); }
            e.Handled = true;
            return;
        }

        if (_completionVisible && _completions.Length > 0) {
            if (e.Key == KeyCode.Down) {
                _completionIndex = (_completionIndex + 1) % _completions.Length;
                InvalidateEditor();
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.Up) {
                _completionIndex = (_completionIndex - 1 + _completions.Length) % _completions.Length;
                InvalidateEditor();
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.Enter || e.Key == KeyCode.Tab) {
                string pick = _completions[_completionIndex];
                _completionVisible = false;
                InsertTextAtCaret(pick);
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.Escape) {
                HideCompletions();
                e.Handled = true;
                return;
            }
        }

        if (e.Key == KeyCode.Escape && _findBarOpen) {
            CloseFindBar();
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Escape && HasSelection) {
            ClearSelection();
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Left) {
            if (!shift && HasSelection) {
                MoveCaretInternal(SelectionStartLine, SelectionStartColumn, false);
            } else if (_caretCol > 0) {
                MoveCaretInternal(_caretLine, _caretCol - 1, shift);
            } else {
                int curVisL = DocLineToVisibleRowIndex(_caretLine);
                if (curVisL > 0) {
                    int prevDocLn = _visibleDocLines[curVisL - 1];
                    MoveCaretVisibleRowInternal(prevDocLn, LineLen(_lines[prevDocLn]), shift);
                }
            }
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Right) {
            if (!shift && HasSelection) {
                MoveCaretInternal(SelectionEndLine, SelectionEndColumn, false);
            } else if (_caretCol < LineLen(_lines[_caretLine])) {
                MoveCaretInternal(_caretLine, _caretCol + 1, shift);
            } else {
                int curVisR = DocLineToVisibleRowIndex(_caretLine);
                if (curVisR + 1 < _visibleDocLines.Length) {
                    MoveCaretVisibleRowInternal(_visibleDocLines[curVisR + 1], 0, shift);
                }
            }
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Up) {
            int curVisUp = DocLineToVisibleRowIndex(_caretLine);
            if (curVisUp > 0) {
                MoveCaretVisibleRowInternal(_visibleDocLines[curVisUp - 1], _caretCol, shift);
            } else {
                MoveCaretVisibleRowInternal(_caretLine, 0, shift);
            }
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Down) {
            int curVisDn = DocLineToVisibleRowIndex(_caretLine);
            if (curVisDn + 1 < _visibleDocLines.Length) {
                MoveCaretVisibleRowInternal(_visibleDocLines[curVisDn + 1], _caretCol, shift);
            } else {
                MoveCaretVisibleRowInternal(_caretLine, LineLen(_lines[_caretLine]), shift);
            }
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.PageUp) {
            float vh = ActualHeight > 20.0f ? ActualHeight : 400.0f;
            int stepRows = EditorMath.Maxi(1, (int)(vh / _lineHeight) - 2);
            int curVisPgUp = DocLineToVisibleRowIndex(_caretLine);
            int targetVisUp = EditorMath.Clampi(curVisPgUp - stepRows, 0, _visibleDocLines.Length - 1);
            MoveCaretVisibleRowInternal(_visibleDocLines[targetVisUp], _caretCol, shift);
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.PageDown) {
            float vh = ActualHeight > 20.0f ? ActualHeight : 400.0f;
            int stepRows = EditorMath.Maxi(1, (int)(vh / _lineHeight) - 2);
            int curVisPgDn = DocLineToVisibleRowIndex(_caretLine);
            int targetVisDn = EditorMath.Clampi(curVisPgDn + stepRows, 0, _visibleDocLines.Length - 1);
            MoveCaretVisibleRowInternal(_visibleDocLines[targetVisDn], _caretCol, shift);
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Home) { MoveCaretVisibleRowInternal(_caretLine, 0, shift); e.Handled = true; return; }
        if (e.Key == KeyCode.End) { MoveCaretVisibleRowInternal(_caretLine, LineLen(_lines[_caretLine]), shift); e.Handled = true; return; }
        if (e.Key == KeyCode.Backspace) { BackspaceAtCaret(); e.Handled = true; return; }
        if (e.Key == KeyCode.Delete) { DeleteAtCaret(); e.Handled = true; return; }
        if (e.Key == KeyCode.Enter) { InsertSmartNewline(); e.Handled = true; return; }
        if (e.Key == KeyCode.Tab) { InsertTextAtCaret("    "); e.Handled = true; return; }
    }

    public override void OnTextInput(TextCompositionEventArgs e) {
        base.OnTextInput(e);
        if (!IsEnabled || _isReadOnly || e.Handled || IsFindInputFocused() || e.Text == null || e.Text.Length == 0) { return; }
        string clean = e.Text.Replace("\r", "").Replace("\n", "");
        if (clean.Length <= 0) { return; }

        if (clean == ">" && (_language == "xaml" || _language == "xml")) {
            RecordCodeUndoSnapshot(4);
            bool prevSup = _suppressUndoSnapshot;
            _suppressUndoSnapshot = true;
            if (HasSelection) {
                DeleteSelectionInternal(false);
            }
            string openTag = TryExtractXmlOpenTagForAutoClose();
            if (openTag.Length > 0) {
                InsertXmlAutoClosedTag(openTag);
                _suppressUndoSnapshot = prevSup;
                e.Handled = true;
                return;
            }
            InsertTextAtCaret(clean);
            _suppressUndoSnapshot = prevSup;
            e.Handled = true;
            return;
        }

        InsertTextAtCaret(clean);
        e.Handled = true;
    }

    public override bool SetPropertyValue(string propName, DependencyObject value) {
        if (propName == "Text") { Text = DependencyObject.UnboxString(value, ""); return true; }
        if (propName == "Language") { Language = DependencyObject.UnboxString(value, "rs"); return true; }
        if (propName == "IsReadOnly") { IsReadOnly = DependencyObject.UnboxBool(value, false); return true; }
        if (propName == "ScrollFirstLine") { ScrollFirstLine = DependencyObject.UnboxInt(value, 0); return true; }
        if (propName == "ScrollOffsetX") { ScrollOffsetX = DependencyObject.UnboxFloat(value, 0.0f); return true; }
        return base.SetPropertyValue(propName, value);
    }

    public override DependencyObject GetPropertyValue(string propName) {
        if (propName == "Text") { return DependencyObject.BoxString(Text); }
        if (propName == "Language") { return DependencyObject.BoxString(_language); }
        if (propName == "IsReadOnly") { return DependencyObject.BoxBool(_isReadOnly); }
        if (propName == "ScrollFirstLine") { return DependencyObject.BoxInt(_scrollFirstLine); }
        if (propName == "ScrollOffsetX") { return DependencyObject.BoxFloat(_scrollOffsetX); }
        return base.GetPropertyValue(propName);
    }
}
