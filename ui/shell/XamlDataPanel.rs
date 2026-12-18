module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

public partial class StudioShell {
    public Grid _xamlDockedDataBody;
    // Kept for existing native API/Inspector callers. Data has one docked editor now.
    public bool _xamlDataPanelEmbeddedOnly = true;
    public string _xamlDataPanelScope = "";
    public int _xamlDataPanelRevision = -1;
    public string[] _xamlDataPanelNames;
    public string[] _xamlDataPanelKinds;
    public string[] _xamlDataPanelValues;
    public int[] _xamlDataPanelDepth;
    public string[] _xamlDataPanelPointers;
    public int[] _xamlDataPanelParents;
    public int[] _xamlDataPanelArrayIndices;
    private bool[] _xamlDataPanelWritable;
    public int _xamlDataPanelSelection = 0;
    public bool _xamlDataPanelPreview = false;
    public bool _xamlDataPanelRawValid = true;
    public string _xamlDataPanelRawText = "";
    public string _xamlDataPanelTargetToken = "";
    private bool _xamlDataPanelDirty = false;
    private bool _xamlDataPanelSaved = false;
    private string _xamlDataPanelPath = "";
    private string _xamlDataPanelStatus = "";
    private string _xamlDataPanelError = "";
    private int _xamlDataPanelErrorLine = 0;
    private int _xamlDataPanelErrorColumn = 0;
    private bool _dataJsonMode = false;
    private bool _dataJsonSyncing = false;
    private bool _dataRawPending = false;
    private int _dataRawRequestRev = -1;
    private string _dataRawSent = "";
    private string _dataContainerPointer = "";
    private string _dataSelectionPointer = "";
    private int _dataContainerRow = 0;
    internal bool _dataReveal = false;
    private int _dataRevealFrames = 0;
    internal bool _dataAddFieldOpen = false;
    private bool _dataResetScroll = false;
    private int _dataReportedSelection = -1;

    private StackPanel _dataHeader;
    private StackPanel _dataContext;
    private string _dataTargetScope = "";
    private string _dataTemplateCollection = "";
    private StackPanel _dataRecordRows;
    private ScrollViewer _dataRecordsScroll;
    private CodeEditorView _dataJsonEditor;
    private Button[] _dataVisibleRows;
    private int[] _dataVisibleIndices;
    private Grid[] _dataVisibleGeometry;
    private Grid[] _dataValueHosts;
    private Button[] _dataValueButtons;
    private TextBlock[] _dataValueIssues;
    private Canvas _dataFloatingActionLayer;
    private Border _dataFloatingActions;
    private Button[] _dataFloatingActionButtons;
    private bool _dataFloatingActionMouseOver = false;
    private bool _dataFloatingActionKeyboard = false;
    private bool _dataFloatingActionFocus = false;
    private bool _dataRestoreActionRowFocus = false;
    private float _dataFloatingActionGrace = 0.0f;
    private float _dataFloatingScrollOffset = 0.0f;
    private float _dataFloatingScrollSettle = 0.0f;
    private float _dataFloatingActionX = -1.0f;
    private float _dataFloatingActionY = -1.0f;
    private int _dataDismissedFloatingRow = -1;
    private int _dataFloatingRow = -1;
    private int _dataHoverRow = -1;
    private TextBox _dataInlineEditor;
    private Button _dataInlineButton;
    private Grid _dataInlineHost;
    private TextBlock _dataInlineIssue;
    private int _dataInlineRow = -1;
    private string _dataInlineScope = "";
    private string _dataInlinePointer = "";
    private string _dataInlineToken = "";
    private int _dataInlineRevision = -1;
    private bool _dataInlinePending = false;
    private string _dataInlineRestorePointer = "";

    // Authority travels with the original gesture; do not re-read mutable row
    // indices/revision or a different template after the pointer has moved.
    private string _dataDragScope = "";
    private string _dataDragToken = "";
    private string _dataDragPointer = "";
    private int _dataDragRevision = -1;
    private int _dataDragParent = -1;
    private int _dataDragToIndex = -1;

    public void OpenXamlDataPanel() { this.OpenDockedXamlDataTab(); }

    public void OpenDockedXamlDataTab() {
        this._xamlDataPanelEmbeddedOnly = true;
        this.SelectXamlLeftSubTab("Data");
        if (this.XamlDataEffectiveScope().Length > 0) {
            this.DispatchCommand("xaml_data_panel", this.EncodePayloadPair("extra.operation", "open") +
                this.EncodePayloadPair("extra.sampleScope", this.XamlDataEffectiveScope()));
        }
    }

    private string XamlDataEffectiveScope() {
        if (this._dataTargetScope != null) {
            if (this._dataTargetScope.Length > 0) { return this._dataTargetScope; }
        }
        return this._xamlDesignDataScope != null ? this._xamlDesignDataScope : "";
    }

    public void HostXamlDataPanelTarget(string dataScope, string targetToken, string collectionPointer) {
        this._dataTargetScope = dataScope == null ? "" : dataScope;
        this._dataTemplateCollection = collectionPointer == null ? "" : collectionPointer;
        string next = targetToken == null ? "" : targetToken;
        if (next != this._xamlDataPanelTargetToken) { this.ClearXamlDataFloatingActions(); }
        if (this._dataInlineEditor != null && (next != this._dataInlineToken || dataScope != this._dataInlineScope)) {
            this.CancelXamlDataInlineEdit(false);
        }
        if (next != this._xamlDataPanelTargetToken && this._xamlDataPanelStatus != null &&
            (this._xamlDataPanelStatus.StartsWith("Bound ") || this._xamlDataPanelStatus.StartsWith("Inserted bound "))) {
            this._xamlDataPanelStatus = "";
            this.RebuildXamlDataChrome();
        }
        this._xamlDataPanelTargetToken = next;
        if (this._dataTargetScope.Length > 0) { this.HostCheckXamlDataPanelScope(this._dataTargetScope); }
    }

    public void HostCheckXamlDataPanelScope(string currentScope) {
        if (currentScope == null || currentScope.Length == 0) {
            this._dataTargetScope = "";
            this._dataTemplateCollection = "";
            return;
        }
        if (this._dataTargetScope != null) {
            if (this._dataTargetScope.Length > 0) { currentScope = this._dataTargetScope; }
        }
        if ((this._projectBrowserMode == "data" || this._xamlLeftSubTab == "Data") &&
            currentScope != null && currentScope.Length > 0 && currentScope != this._xamlDataPanelScope) {
            this._xamlDataPanelEmbeddedOnly = true;
            this.DispatchCommand("xaml_data_panel", this.EncodePayloadPair("extra.operation", "open") +
                this.EncodePayloadPair("extra.sampleScope", currentScope));
        }
    }

    public void HostBeginXamlDataPanel(string scope, int revision, string path, string status,
                                      bool preview, bool dirty, bool saved) {
        if (this._dataInlineEditor != null && (scope != this._dataInlineScope || revision != this._dataInlineRevision)) {
            if (this._dataInlinePending && scope == this._dataInlineScope &&
                this.IsElementInside(InputDispatcher.FocusedElement(), this._dataInlineEditor)) {
                this._dataInlineRestorePointer = this._dataInlinePointer;
            }
            this.CancelXamlDataInlineEdit(false);
        }
        if (scope != this._xamlDataPanelScope || revision != this._xamlDataPanelRevision) {
            this.ClearXamlDataFloatingActions();
        }
        if (scope != this._xamlDataPanelScope) {
            this._dataRestoreActionRowFocus = false;
            this._dataInlineRestorePointer = "";
            this._xamlDataPanelSelection = 0;
            this._dataContainerPointer = "";
            this._dataSelectionPointer = "";
            this._dataAddFieldOpen = false;
            this._dataRawPending = false;
            this._dataResetScroll = true;
        }
        this._xamlDataPanelScope = scope;
        this._xamlDataPanelRevision = revision;
        this._xamlDataPanelPath = path;
        this._xamlDataPanelStatus = status;
        this._xamlDataPanelPreview = preview;
        this._xamlDataPanelDirty = dirty;
        this._xamlDataPanelSaved = saved;
        this._xamlDataPanelNames = new string[0];
        this._xamlDataPanelKinds = new string[0];
        this._xamlDataPanelValues = new string[0];
        this._xamlDataPanelDepth = new int[0];
        this._xamlDataPanelWritable = new bool[0];
        this._xamlDataPanelPointers = new string[0];
        this._xamlDataPanelParents = new int[0];
        this._xamlDataPanelArrayIndices = new int[0];
    }

    public void HostAddXamlDataPanelRow(string name, string type, string value, int depth, bool writable) {
        this._xamlDataPanelNames.Push(name);
        this._xamlDataPanelKinds.Push(type);
        this._xamlDataPanelValues.Push(value);
        this._xamlDataPanelDepth.Push(depth);
        this._xamlDataPanelWritable.Push(writable);
    }

    public void HostAddXamlDataPanelRowMeta(string pointer, int parent, int arrayIndex) {
        this._xamlDataPanelPointers.Push(pointer);
        this._xamlDataPanelParents.Push(parent);
        this._xamlDataPanelArrayIndices.Push(arrayIndex);
    }

    public void HostXamlDataPanelJson(string raw, bool valid, string diagnostic, int line,
                                    int column, int selectedRow, string targetToken) {
        this._xamlDataPanelRawText = raw == null ? "" : raw;
        this._xamlDataPanelRawValid = valid;
        this._xamlDataPanelError = diagnostic == null ? "" : diagnostic;
        this._xamlDataPanelErrorLine = line;
        this._xamlDataPanelErrorColumn = column;
        this._xamlDataPanelTargetToken = targetToken;
        this._dataReportedSelection = selectedRow;
    }

    public void HostCommitXamlDataPanel() {
        // Native publishes JSON diagnostics before row metadata. Resolve
        // its selection only once the whole snapshot has arrived.
        int row = this._dataReportedSelection;
        if (row >= 0 && row < this._xamlDataPanelPointers.Length) {
            this._dataSelectionPointer = this._xamlDataPanelPointers[row];
            if (this._dataReveal) { this._dataRevealFrames = 4; }
        }
        this._dataReveal = false;
        // A queued acknowledgement must never erase keystrokes the user
        // entered while the native revision was being processed.
        bool submitNewerText = false;
        if (this._dataRawPending && this._dataJsonEditor != null &&
            (this._xamlDataPanelRevision != this._dataRawRequestRev || this.XamlDataRawEditBlocked())) {
            submitNewerText = this._dataJsonEditor.Text != this._dataRawSent;
            this._dataRawPending = false;
        }
        if (!this._dataRawPending && !submitNewerText) { this.SyncDataJsonEditor(); }
        if (submitNewerText) { this.QueueXamlDataRawEdit(); }
        // JSON typing needs diagnostics and save state, not packet-by-packet
        // reconstruction of the unrelated Record controls or Inspector.
        this.RebuildXamlDataChrome();
        if (!this._dataJsonMode) { this.RebuildXamlDataRecords(); }
        if (this._dataInlineRestorePointer != null && this._dataInlineRestorePointer.Length > 0) {
            int at = this.XamlDataVisibleIndex(this.XamlDataRowAtPointer(this._dataInlineRestorePointer));
            this._dataInlineRestorePointer = "";
            if (at >= 0 && this._projectBrowserMode == "data" && !this._dataJsonMode && this._dataValueButtons[at] != null) {
                this._dataValueButtons[at].Focus();
            }
        }
        if (this.XamlBindingBuilderPopup != null && this.XamlBindingBuilderPopup.IsOpen) {
            this.RebuildXamlBindingCandidatesList();
        }
    }

    private bool DataHasRows() {
        return this._xamlDataPanelNames != null && this._xamlDataPanelNames.Length > 0 &&
            this._xamlDataPanelPointers != null && this._xamlDataPanelPointers.Length == this._xamlDataPanelNames.Length;
    }

    public bool XamlDataScopeReady() {
        // At the first click, this partial's bridge fields have not been
        // initialized by native Begin/Target yet (even empty strings may
        // still be null on RealScript's root object).
        if (this._activeStageDocKind != "xaml" || this._xamlDataPanelRevision < 0 ||
            this._xamlDataPanelScope == null) { return false; }
        if (this._xamlDataPanelScope.Length == 0) { return false; }
        return this._xamlDataPanelScope == this.XamlDataEffectiveScope();
    }

    private bool CanEditXamlDataRecords() {
        return this.XamlDataScopeReady() && this.DataHasRows() && this._xamlDataPanelRawValid &&
            !this._dataRawPending && !this._isPlayMode && !this._xamlInlinePreviewOn && !this._inPlacePlayActive;
    }

    private string XamlDataRevisionPayload(string operation, string scope, int revision, int row) {
        return this.EncodePayloadPair("extra.operation", operation) +
            this.EncodePayloadPair("extra.sampleScope", scope) +
            this.EncodePayloadPair("extra.revision", EditorMath.IntToStr(revision)) +
            this.EncodePayloadPair("extra.node", EditorMath.IntToStr(row));
    }

    // Shared bridge entry point used by existing regression tests.
    public void SubmitXamlDataPanel(string operation, int row, string key, string kind, string value, bool preview) {
        this.SubmitXamlDataPanelEx(operation, row, key, kind, value, preview, false, -1, 0.0f, 0.0f, false);
    }

    public void SubmitXamlDataPanelEx(string operation, int row, string key, string kind, string value, bool preview,
                                      bool autoPreview, int targetElemId, float dropX, float dropY, bool useDropPos) {
        if (this._xamlDataPanelScope == null || this._xamlDataPanelScope.Length == 0) { return; }
        string enc = this.XamlDataRevisionPayload(operation, this._xamlDataPanelScope, this._xamlDataPanelRevision, row) +
            this.EncodePayloadPair("extra.kind", kind) +
            this.EncodePayloadPair("extra.enabled", preview ? "1" : "0") +
            this.EncodePayloadPair("extra.autoPreview", autoPreview ? "1" : "0") +
            this.EncodePayloadPair("propPath", key) + this.EncodePayloadPair("textPayload", value);
        if (targetElemId >= 0) {
            enc += this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(targetElemId));
        }
        if (useDropPos) {
            enc += this.EncodePayloadPair("extra.useDropPos", "1") +
                this.EncodePayloadPair("xamlClickX", this.FloatToStr(dropX)) +
                this.EncodePayloadPair("xamlClickY", this.FloatToStr(dropY));
        }
        this.DispatchCommand("xaml_data_panel", enc);
    }

    public void RebuildDockedXamlDataTab() {
        if (this._xamlDockedDataBody == null || this._projectBrowserMode != "data") { return; }
        this.EnsureXamlDataWorkbench();
        this.SyncDataJsonEditor();
        this.RebuildXamlDataChrome();
        this.RebuildXamlDataRecords();
    }

    private void EnsureXamlDataWorkbench() {
        if (this._dataHeader != null) { return; }
        var self = this;
        this._xamlDockedDataBody.SetRowDefinitions("Auto,Auto,*");
        this._xamlDockedDataBody.RowSpacing = 4.0f;

        this._dataHeader = new StackPanel();
        this._dataHeader.Spacing = 3.0f;
        this._xamlDockedDataBody.AddChild(this._dataHeader);

        this._dataContext = new StackPanel();
        UIElement.SetGridRow(this._dataContext, 1);
        this._xamlDockedDataBody.AddChild(this._dataContext);

        this._dataRecordsScroll = new ScrollViewer();
        this._dataRecordsScroll.Name = "XamlDataRecordList";
        this._dataRecordsScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        this._dataRecordsScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._dataRecordRows = new StackPanel();
        this._dataRecordRows.Spacing = 2.0f;
        // Keep final glyphs clear of the narrow overlay scrollbar.
        this._dataRecordRows.Margin = new Thickness(0.0f, 0.0f, 9.0f, 0.0f);
        this._dataRecordsScroll.Content = this._dataRecordRows;
        UIElement.SetGridRow(this._dataRecordsScroll, 2);
        this._xamlDockedDataBody.AddChild(this._dataRecordsScroll);
        this._dataRecordsScroll.ScrollChanged += (object s, ScrollEventArgs e) => { self.XamlDataRecordsScrolled(); };

        this._dataJsonEditor = new CodeEditorView();
        this._dataJsonEditor.Name = "XamlDataJson";
        this._dataJsonEditor.Language = "json";
        this._dataJsonEditor.FontSize = 11.0f;
        this._dataJsonEditor.EmitEmptyTextChangedPayload = true;
        this._dataJsonEditor.TextChanged += (object s, TextChangedEventArgs e) => {
            self.QueueXamlDataRawEdit();
        };
        this._dataJsonEditor.SaveRequested += (object s, EventArgs e) => {
            self.RequestSaveXamlDataset();
        };
        UIElement.SetGridRow(this._dataJsonEditor, 2);
        this._xamlDockedDataBody.AddChild(this._dataJsonEditor);
        this.EnsureXamlDataFloatingActionLayer();
    }

    private bool XamlDataRawEditBlocked() {
        // Malformed JSON includes a line and can be repaired. A location,
        // permission or byte-limit problem cannot be corrected by typing.
        return !this._xamlDataPanelRawValid && this._xamlDataPanelErrorLine <= 0 &&
            this._xamlDataPanelError != null && this._xamlDataPanelError.Length > 0;
    }

    public void QueueXamlDataRawEdit() {
        if (this._dataJsonSyncing || this._dataRawPending || this._dataJsonEditor == null ||
            !this.XamlDataScopeReady() || this.XamlDataRawEditBlocked() || this._isPlayMode ||
            this._xamlInlinePreviewOn || this._inPlacePlayActive || this._dataJsonEditor.Text == this._xamlDataPanelRawText) { return; }
        this._dataRawSent = this._dataJsonEditor.Text;
        this._dataRawPending = true;
        this._dataRawRequestRev = this._xamlDataPanelRevision;
        string enc = this.XamlDataRevisionPayload("raw", this._xamlDataPanelScope, this._xamlDataPanelRevision, 0) +
            this.EncodePayloadPair("textPayload", this._dataRawSent);
        this.DispatchCommand("xaml_data_panel", enc);
    }

    private void SyncDataJsonEditor() {
        if (this._dataJsonEditor == null || this._dataRawPending) { return; }
        this._dataJsonSyncing = true;
        string current = (this.XamlDataScopeReady() && this._xamlDataPanelRawText != null) ? this._xamlDataPanelRawText : "";
        // CodeEditorView stores LF. Compare normalized text, otherwise every
        // read-back of authored CRLF JSON resets its active selection.
        current = current.Replace("\r\n", "\n").Replace("\r", "\n");
        if (this._dataJsonEditor.Text != current) { this._dataJsonEditor.Text = current; }
        var diags = new CodeDiagnosticItem[0];
        if (!this._xamlDataPanelRawValid && this._xamlDataPanelErrorLine > 0) {
            diags.Push(new CodeDiagnosticItem(this._xamlDataPanelErrorLine, this._xamlDataPanelErrorColumn,
                1, 2, this._xamlDataPanelError));
        }
        this._dataJsonEditor.SetDiagnostics(diags);
        this._dataJsonSyncing = false;
    }

    public void RequestSaveXamlDataset() {
        if (this.CanEditXamlDataRecords() && (this._xamlDataPanelDirty || !this._xamlDataPanelSaved)) {
            this.SubmitXamlDataPanel("save", 0, "", "", "", false);
        }
    }

    public bool XamlDataOwnsShortcut(KeyEventArgs e, bool ctrl, bool shift, bool alt) {
        if (e == null || alt || this._xamlDockedDataBody == null || this._projectBrowserMode != "data") { return false; }
        var focused = InputDispatcher.FocusedElement();
        bool inTools = this._dataFloatingActions != null && this.IsElementInside(focused, this._dataFloatingActions);
        if (!inTools && !this.IsElementInside(focused, this._xamlDockedDataBody)) { return false; }
        bool inlineEdit = this._dataInlineEditor != null && this.IsElementInside(focused, this._dataInlineEditor);
        if (!inlineEdit && shift && !ctrl && e.Key == KeyCode.F10 && this.OpenXamlDataKeyboardActions(focused)) {
            return true;
        }
        if (inTools && !shift && !ctrl && (e.Key == KeyCode.Left || e.Key == KeyCode.Right) &&
            this.MoveXamlDataActionFocus(focused, e.Key == KeyCode.Left ? -1 : 1)) {
            return true;
        }
        if (inlineEdit && !ctrl && !shift && e.Key == KeyCode.Escape) {
            this.CancelXamlDataInlineEdit(true);
            return true;
        }
        if (inlineEdit && !ctrl && !shift && e.Key == KeyCode.Enter) {
            this.CommitXamlDataInlineEdit();
            return true;
        }
        if (e.Key == KeyCode.Escape && !ctrl && !shift && this._dataFloatingActions != null &&
            !(this._dndCandidate || this._dndActive)) {
            int row = this._dataFloatingRow;
            this._dataDismissedFloatingRow = row;
            this._dataHoverRow = -1;
            this.ClearXamlDataFloatingActions();
            if (inTools) { this.FocusXamlDataActionRow(row); }
            return true;
        }
        bool json = this.IsElementInside(InputDispatcher.FocusedElement(), this._dataJsonEditor);
        bool text = this.IsTextInputFocused();
        if (!ctrl && e.Key == KeyCode.Delete && !text) { return true; }
        if (!ctrl) { return false; }
        if (e.Key == KeyCode.S && !shift) { this.RequestSaveXamlDataset(); return true; }
        if (e.Key == KeyCode.Z && (json || !text)) {
            // Route JSON and Records through the same typed history. Local
            // editor Undo would be interpreted by the model as a new edit.
            if (!shift && !this._dataRawPending) { this.SubmitXamlDataPanel("undo", 0, "", "", "", false); }
            return true;
        }
        if (e.Key == KeyCode.Y && (json || !text)) {
            // Model does not expose draft redo; do not leak to XAML redo.
            return true;
        }
        return false;
    }

    private TextBlock XamlDataLabel(string text, string theme, float size) {
        var label = new TextBlock(text);
        label.FontSize = size;
        label.TextTrimming = TextTrimming.CharacterEllipsis;
        label.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(label, theme);
        return label;
    }

    private Button XamlDataButton(string name, string label, string tip, bool accent) {
        var b = this.MakeTinyButton(label, tip, accent ? "Theme.AccentSubtle" : "Theme.BgInput",
            accent ? "Theme.AccentHover" : "Theme.TextPrimary", "");
        b.Name = name;
        b.Height = 22.0f;
        b.Padding = new Thickness(3.0f, 0.0f, 3.0f, 0.0f);
        b.ClipToBounds = true;
        return b;
    }

    private void AddDataGridColumn(Grid g, UIElement node, int col) {
        UIElement.SetGridColumn(node, col);
        g.AddChild(node);
    }

    public void SwitchXamlDataView(bool json) {
        this.CancelXamlDataInlineEdit(false);
        this.ClearXamlDataFloatingActions();
        this._dataJsonMode = json;
        this.RebuildDockedXamlDataTab();
        if (json && this._dataJsonEditor != null) { this._dataJsonEditor.Focus(); }
    }

    private void RebuildXamlDataChrome() {
        if (this._xamlDockedDataBody == null || this._projectBrowserMode != "data") { return; }
        this.EnsureXamlDataWorkbench();
        this.ClearPanelChildrenSafely(this._dataHeader);
        var self = this;
        bool ready = this.XamlDataScopeReady();
        bool typed = this.CanEditXamlDataRecords();

        var header = new Grid();
        header.SetColumnDefinitions("*,*");
        header.ColumnSpacing = 3.0f;
        var records = this.XamlDataButton("XamlDataRecordsTab", "Records", "Edit fields or focus an array", !this._dataJsonMode);
        records.Click += (object s, RoutedEventArgs e) => { self.SwitchXamlDataView(false); };
        this.AddDataGridColumn(header, records, 0);
        var json = this.XamlDataButton("XamlDataJsonTab", "JSON", "Edit the same dataset draft as raw JSON", this._dataJsonMode);
        json.Click += (object s, RoutedEventArgs e) => { self.SwitchXamlDataView(true); };
        this.AddDataGridColumn(header, json, 1);
        this._dataHeader.AddChild(header);

        this._dataJsonEditor.Visibility = this._dataJsonMode && ready ? Visibility.Visible : Visibility.Collapsed;
        this._dataJsonEditor.IsReadOnly = !ready || this.XamlDataRawEditBlocked() || this._isPlayMode ||
            this._xamlInlinePreviewOn || this._inPlacePlayActive;
        this._dataRecordsScroll.Visibility = this._dataJsonMode ? Visibility.Collapsed : Visibility.Visible;
        this._dataContext.Visibility = this._dataJsonMode ? Visibility.Collapsed : Visibility.Visible;

        if (!ready) {
            var info = this.XamlDataLabel("Open a XAML page to edit its design samples.", "Theme.TextMuted", 10.0f);
            info.TextWrapping = TextWrapping.Wrap;
            this._dataHeader.AddChild(info);
            return;
        }

        var presets = new Grid();
        presets.SetColumnDefinitions("*,Auto");
        presets.ColumnSpacing = 3.0f;
        string current = this._activeDesignDataPresetUi;
        if (current == null || current.Length == 0) { current = "Default"; }
        string presetName = current == "LocalizationLong" ? "Loc Long" : current;
        var picker = this.XamlDataButton("XamlDataPreset", "Sample: " + presetName, this._xamlDataPanelPath, false);
        picker.IsEnabled = !this._dataRawPending;
        picker.Click += (object s, RoutedEventArgs e) => { self.OpenXamlDataPresetPicker(picker); };
        this.AddDataGridColumn(presets, picker, 0);

        // Saved/synthetic sample, draft injection, and no design sample are
        // explicit distinct states. F5 remains runtime, not a form preview.
        string state = this._dataRawPending ? "Checking…" :
            (this._xamlDataPanelPreview ? (this._xamlDataPanelRawValid ? "Draft live" : "Last valid") :
                (!this._designDataEnabledUi ? "Off" : (this._xamlDataPanelSaved ? "Saved" : "Preset")));
        var sample = this.XamlDataButton("XamlDataPreviewToggle", state,
            "Design canvas sample: Draft live / saved preset / off. F5 tests game input separately.", this._xamlDataPanelPreview);
        sample.IsEnabled = !this._dataRawPending && !this._isPlayMode;
        sample.Click += (object s, RoutedEventArgs e) => { self.OpenXamlDataPreviewPicker(sample); };
        this.AddDataGridColumn(presets, sample, 1);
        this._dataHeader.AddChild(presets);

        var actions = new Grid();
        actions.SetColumnDefinitions("*,*,Auto");
        actions.ColumnSpacing = 3.0f;
        var save = this.XamlDataButton("XamlDataSave", this._xamlDataPanelDirty ? "Save *" : "Save",
            "Save this design dataset only (Ctrl+S in Data). " + this._xamlDataPanelPath, true);
        save.IsEnabled = typed && (this._xamlDataPanelDirty || !this._xamlDataPanelSaved);
        save.Click += (object s, RoutedEventArgs e) => { self.RequestSaveXamlDataset(); };
        this.AddDataGridColumn(actions, save, 0);
        var undo = this.XamlDataButton("XamlDataUndo", "Undo", "Undo one dataset edit (not XAML)", false);
        undo.IsEnabled = !this._dataRawPending && !this._isPlayMode;
        undo.Click += (object s, RoutedEventArgs e) => { self.SubmitXamlDataPanel("undo", 0, "", "", "", false); };
        this.AddDataGridColumn(actions, undo, 1);
        var more = this.XamlDataButton("XamlDataMore", "…", "Dataset actions", false);
        more.Width = 22.0f;
        more.IsEnabled = !this._dataRawPending && !this._isPlayMode;
        more.Click += (object s, RoutedEventArgs e) => { self.OpenXamlDataMore(more); };
        this.AddDataGridColumn(actions, more, 2);
        this._dataHeader.AddChild(actions);

        if (!this._xamlDataPanelRawValid) {
            string at = this._xamlDataPanelErrorLine > 0 ?
                ("JSON " + EditorMath.IntToStr(this._xamlDataPanelErrorLine) + ":" +
                    EditorMath.IntToStr(this._xamlDataPanelErrorColumn) + " — ") : "JSON — ";
            var fault = this.XamlDataLabel(at + this._xamlDataPanelError, "Theme.Warning", 10.0f);
            fault.Name = "XamlDataDiagnostic";
            fault.TextWrapping = TextWrapping.Wrap;
            fault.TextTrimming = TextTrimming.None;
            fault.SetToolTip("The last valid sample stays visible. Correct JSON or Undo to resume Records and Save.");
            this._dataHeader.AddChild(fault);
        } else if (this._xamlDataPanelStatus != null && this._xamlDataPanelStatus.Length > 0) {
            var status = this.XamlDataLabel(this._xamlDataPanelStatus, "Theme.TextMuted", 9.5f);
            status.SetToolTip(this._xamlDataPanelStatus);
            this._dataHeader.AddChild(status);
        }
    }

    public void OpenXamlDataPresetPicker(Button anchor) {
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        string presetIds = this._xamlPreviewPresetIds;
        if (presetIds == null || presetIds.Length == 0) { presetIds = "Default|Empty|Legendary|LocalizationLong"; }
        string[] choices = presetIds.Split("|");
        for (int i = 0; i < choices.Length; i += 1) {
            string id = choices[i];
            if (id.Length == 0) { continue; }
            string text = id == "LocalizationLong" ? "Localization / long text" : id;
            var item = this.MakeStudioMenuItem("database", text, "", true,
                id == this._activeDesignDataPresetUi, "Theme.TextPrimary");
            item.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("set_design_data_preset", self.EncodePayloadPair("extra.preset", id));
            };
            cm.AddItem(item);
        }
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    public void OpenXamlDataPreviewPicker(Button anchor) {
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        var live = this.MakeStudioMenuItem("play", "Draft on design canvas", "", true,
            this._xamlDataPanelPreview, "Theme.TextPrimary");
        live.IsEnabled = this._xamlDataPanelRawValid;
        live.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_toggle_sample_data", self.EncodePayloadPair("extra.enabled", "1"));
            self.SubmitXamlDataPanel("preview", 0, "", "", "", true);
        };
        cm.AddItem(live);
        var saved = this.MakeStudioMenuItem("database", "Saved sample / preset", "", true,
            !this._xamlDataPanelPreview && this._designDataEnabledUi, "Theme.TextPrimary");
        saved.Click += (object s, RoutedEventArgs e) => {
            self.SubmitXamlDataPanel("preview", 0, "", "", "", false);
            self.DispatchCommand("xaml_toggle_sample_data", self.EncodePayloadPair("extra.enabled", "1"));
        };
        cm.AddItem(saved);
        var off = this.MakeStudioMenuItem("close", "No design sample", "", true,
            !this._designDataEnabledUi && !this._xamlDataPanelPreview, "Theme.TextPrimary");
        off.Click += (object s, RoutedEventArgs e) => {
            self.SubmitXamlDataPanel("preview", 0, "", "", "", false);
            self.DispatchCommand("xaml_toggle_sample_data", self.EncodePayloadPair("extra.enabled", "0"));
        };
        cm.AddItem(off);
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    public void OpenXamlDataMore(Button anchor) {
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        var reload = this.MakeStudioMenuItem("refresh", "Discard draft and reload", "", false, false, "Theme.Warning");
        reload.Click += (object s, RoutedEventArgs e) => { self.SubmitXamlDataPanel("reload", 0, "", "", "", false); };
        cm.AddItem(reload);
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    private int XamlDataRowAtPointer(string pointer) {
        if (!this.DataHasRows()) { return -1; }
        for (int i = 0; i < this._xamlDataPanelPointers.Length; i += 1) {
            if (this._xamlDataPanelPointers[i] == pointer) { return i; }
        }
        return -1;
    }

    private bool IsXamlDataContainer(int row) {
        if (row < 0 || !this.DataHasRows() || row >= this._xamlDataPanelKinds.Length) { return false; }
        string k = this._xamlDataPanelKinds[row];
        return k == "Object" || k == "List";
    }

    private int CountXamlDataChildren(int row) {
        int count = 0;
        for (int i = row + 1; i < this._xamlDataPanelParents.Length; i += 1) {
            if (this._xamlDataPanelDepth[i] <= this._xamlDataPanelDepth[row]) { break; }
            if (this._xamlDataPanelParents[i] == row) { count += 1; }
        }
        return count;
    }

    private string XamlDataRecordLabel(int row) {
        string label = this._xamlDataPanelNames[row];
        if (this._xamlDataPanelKinds[row] != "Object") { return label; }
        string recordName = "";
        for (int i = row + 1; i < this._xamlDataPanelNames.Length; i += 1) {
            if (this._xamlDataPanelDepth[i] <= this._xamlDataPanelDepth[row]) { break; }
            if (this._xamlDataPanelParents[i] != row || this._xamlDataPanelKinds[i] != "String") { continue; }
            string k = this._xamlDataPanelNames[i].ToLower();
            string v = this._xamlDataPanelValues[i];
            if (v.Length == 0) { continue; }
            if (k == "name") { recordName = v; break; }
            if (k == "title" || k == "id" || k == "label") { recordName = v; }
        }
        return recordName.Length > 0 ? recordName : label;
    }

    public void FocusXamlDataContainer(int row, int select) {
        if (!this.IsXamlDataContainer(row)) { return; }
        this.CancelXamlDataInlineEdit(false);
        this._dataContainerPointer = this._xamlDataPanelPointers[row];
        this._dataSelectionPointer = select >= 0 ? this._xamlDataPanelPointers[select] : this._dataContainerPointer;
        this._dataAddFieldOpen = false;
        this._dataResetScroll = true;
        this._dataRevealFrames = select >= 0 ? 4 : 0;
        this.RebuildXamlDataRecords();
    }

    public void SelectXamlDataRow(int row) {
        if (row < 0 || !this.DataHasRows() || row >= this._xamlDataPanelPointers.Length) { return; }
        if (this._dataInlineEditor != null && row != this._dataInlineRow) { this.CancelXamlDataInlineEdit(false); }
        this._dataSelectionPointer = this._xamlDataPanelPointers[row];
        this._xamlDataPanelSelection = row;
        this._dataDismissedFloatingRow = -1;
        this._dataAddFieldOpen = false;
        // Do not recreate the active row while a click is handled. The
        // scroll offset/focus only changes after structural transactions.
        for (int i = 0; i < this._dataVisibleRows.Length; i += 1) {
            bool active = this._dataVisibleIndices[i] == row;
            this.StyleRestrainedTogglePill(this._dataVisibleRows[i], active, false);
            if (this._dataValueButtons[i] != null) { this.StyleRestrainedTogglePill(this._dataValueButtons[i], active, false); }
        }
        this.RebuildXamlDataContext();
        this.RefreshXamlDataFloatingActions();
    }

    public void DispatchXamlDataArrayEdit(string op, int row, int other) {
        if (!this.CanEditXamlDataRecords()) { return; }
        if (this._dataFloatingActions != null && this._dataFloatingActionKeyboard &&
            this.IsElementInside(InputDispatcher.FocusedElement(), this._dataFloatingActions)) {
            this._dataRestoreActionRowFocus = true;
        }
        this._dataReveal = true;
        this._dataAddFieldOpen = false;
        string enc = this.XamlDataRevisionPayload(op, this._xamlDataPanelScope, this._xamlDataPanelRevision, row);
        if (op == "append") {
            enc += this.EncodePayloadPair("extra.kind", "Schema") +
                this.EncodePayloadPair("extra.templateRow", EditorMath.IntToStr(other));
        } else if (op == "move") {
            enc += this.EncodePayloadPair("extra.toIndex", EditorMath.IntToStr(other));
        }
        this.DispatchCommand("xaml_data_panel", enc);
    }

    public bool XamlDataVisibleTarget(int row, string pointer, string scope, int revision) {
        return this.CanEditXamlDataRecords() && this._projectBrowserMode == "data" && !this._dataJsonMode &&
            row > 0 && row < this._xamlDataPanelPointers.Length && pointer.Length > 0 &&
            scope == this._xamlDataPanelScope && revision == this._xamlDataPanelRevision &&
            this._xamlDataPanelPointers[row] == pointer;
    }

    private int XamlDataVisibleIndex(int row) {
        if (this._dataVisibleIndices == null) { return -1; }
        for (int k = 0; k < this._dataVisibleIndices.Length; k += 1) {
            if (this._dataVisibleIndices[k] == row) { return k; }
        }
        return -1;
    }

    private void ClearXamlDataFloatingActions() {
        if (this._dataFloatingActions != null) {
            var old = this._dataFloatingActions;
            this._dataFloatingActions = null;
            if (old.Parent != null) { old.Parent.RemoveChild(old); }
            old.DisposeSubtree();
        }
        this._dataFloatingActionButtons = null;
        this._dataFloatingActionMouseOver = false;
        this._dataFloatingActionKeyboard = false;
        this._dataFloatingActionFocus = false;
        this._dataFloatingActionX = -1.0f;
        this._dataFloatingActionY = -1.0f;
        this._dataFloatingRow = -1;
    }

    public void XamlDataRowHover(int row, bool over) {
        if (this._dataFloatingScrollSettle > 0.0f) { return; }
        if (over) {
            this._dataDismissedFloatingRow = -1;
            this._dataHoverRow = row;
            this._dataFloatingActionGrace = 0.0f;
            this.RefreshXamlDataFloatingActions();
        } else if (this._dataHoverRow == row) {
            // Grace for the pointer crossing the scrollbar/splitter into the rail.
            this._dataFloatingActionGrace = 0.28f;
        }
    }

    public void XamlDataFloatingActionHover(bool over) {
        this._dataFloatingActionMouseOver = over;
        this._dataFloatingActionGrace = over ? 0.0f : 0.28f;
        if (over) { this._dataHoverRow = this._dataFloatingRow; }
    }

    public void XamlDataRecordsScrolled() {
        float next = this._dataRecordsScroll.VerticalOffset;
        if (Math.Absf(this._dataFloatingScrollOffset - next) < 0.1f) { return; }
        this._dataFloatingScrollOffset = next;
        // Remove before the next input dispatch; old geometry must not be
        // clickable while a wheel gesture is moving the list. Ignore hover
        // re-entry from the scroll relayout, then re-anchor visible selection.
        int focusRow = this._dataFloatingActionKeyboard ? this._dataFloatingRow : -1;
        this.ClearXamlDataFloatingActions();
        this._dataHoverRow = -1;
        this._dataFloatingActionGrace = 0.0f;
        this._dataFloatingScrollSettle = 0.10f;
        if (focusRow >= 0) { this.FocusXamlDataActionRow(focusRow); }
    }

    private void FocusXamlDataActionRow(int row) {
        int slot = this.XamlDataVisibleIndex(row);
        if (slot >= 0 && this.IsElementAttachedToWindow(this._dataVisibleRows[slot])) {
            this._dataVisibleRows[slot].Focus();
        }
    }

    private bool OpenXamlDataKeyboardActions(UIElement focused) {
        if (!this.CanEditXamlDataRecords() || this._dataJsonMode || this._dndCandidate || this._dndActive ||
            this._dataVisibleGeometry == null) { return false; }
        for (int i = 0; i < this._dataVisibleGeometry.Length; i += 1) {
            if (!this.IsElementInside(focused, this._dataVisibleGeometry[i])) { continue; }
            int row = this._dataVisibleIndices[i];
            this.ClearXamlDataFloatingActions();
            this._dataDismissedFloatingRow = -1;
            this._dataHoverRow = row;
            this._dataFloatingActionGrace = 0.0f;
            this.RefreshXamlDataFloatingActions();
            if (this._dataFloatingActions == null) { return false; }
            this._dataFloatingActionKeyboard = true;
            this._dataFloatingActionFocus = true;
            return true;
        }
        return false;
    }

    private bool MoveXamlDataActionFocus(UIElement focused, int step) {
        if (this._dataFloatingActionButtons == null) { return false; }
        int count = this._dataFloatingActionButtons.Length;
        int current = -1;
        for (int i = 0; i < count; i += 1) {
            if (this.IsElementInside(focused, this._dataFloatingActionButtons[i])) { current = i; break; }
        }
        for (int i = 1; i <= count; i += 1) {
            int target = (current + step * i + count + count) % count;
            if (this._dataFloatingActionButtons[target].IsEnabled) {
                this._dataFloatingActionButtons[target].Focus();
                return true;
            }
        }
        return false;
    }

    private void PositionXamlDataActionRail(float x, float y) {
        if (Math.Absf(this._dataFloatingActionX - x) >= 0.1f) {
            UIElement.SetCanvasLeft(this._dataFloatingActions, x);
            this._dataFloatingActionX = x;
        }
        if (Math.Absf(this._dataFloatingActionY - y) >= 0.1f) {
            UIElement.SetCanvasTop(this._dataFloatingActions, y);
            this._dataFloatingActionY = y;
        }
    }

    private bool XamlDataActionRailPosition(int slot, float w, float h, ref float x, ref float y) {
        var layer = this._dataFloatingActionLayer;
        var sv = this._dataRecordsScroll;
        if (layer == null || !this.IsElementEffectivelyVisible(sv)) { return false; }
        var row = this._dataVisibleRows[slot];
        var rowGrid = this._dataVisibleGeometry[slot];
        float viewportLeft = Visual_ScreenToLocal(layer.__nativeHandle, sv.ViewportX, sv.ViewportY, 0);
        float viewportTop = Visual_ScreenToLocal(layer.__nativeHandle, sv.ViewportX, sv.ViewportY, 1);
        float viewportRight = Math.Minf(layer.ActualWidth, viewportLeft + sv.ActualWidth);
        float viewportBottom = Math.Minf(layer.ActualHeight, viewportTop + sv.ViewportHeight);
        float top = Visual_ScreenToLocal(layer.__nativeHandle, row.ViewportX, row.ViewportY, 1);
        float bottom = Visual_ScreenToLocal(layer.__nativeHandle, row.ViewportX, row.ViewportY + row.ScreenBoundsHeight, 1);
        if (row.ScreenBoundsHeight <= 1.0f || viewportBottom - viewportTop < h + 4.0f ||
            Math.Minf(viewportBottom, bottom) - Math.Maxf(viewportTop, top) < 8.0f) { return false; }

        float rowRight = Visual_ScreenToLocal(layer.__nativeHandle,
            rowGrid.ViewportX + rowGrid.ScreenBoundsWidth, rowGrid.ViewportY, 0);
        // Right-align inside the viewport, clear of the existing scrollbar
        // and all drag grips. Child position never participates in row sizing.
        x = Math.Minf(viewportRight - 9.0f, rowRight) - w - 2.0f;
        if (x < viewportLeft + 21.0f) { return false; }
        float mid = (top + bottom) * 0.5f;
        y = mid + 0.75f;
        if (y + h > viewportBottom - 2.0f) { y = mid - h - 0.75f; }

        // A record label can sit behind the offset rail. Its editable value
        // must stay completely accessible, so use the nearest non-overlapping
        // placement for scalar rows, including near the viewport's bottom.
        var value = this._dataValueHosts[slot];
        if (value != null) {
            float valueLeft = Visual_ScreenToLocal(layer.__nativeHandle, value.ViewportX, value.ViewportY, 0);
            if (x + w > valueLeft && y < bottom && y + h > top) {
                y = bottom + 2.0f;
                if (y + h > viewportBottom - 2.0f) { y = top - h - 2.0f; }
                if (y < viewportTop + 2.0f || y + h > viewportBottom - 2.0f) { return false; }
            }
        }
        y = Math.Maxf(viewportTop + 2.0f, Math.Minf(viewportBottom - h - 2.0f, y));
        return true;
    }

    private void EnsureXamlDataFloatingActionLayer() {
        if (this._dataFloatingActionLayer != null || this._xamlDockedDataBody == null) { return; }
        // The background-less Canvas shares the Records grid cell, not its
        // rows. It clips to the pane, measures none of its positioned children,
        // and does not use PopupService or intercept the empty background.
        this._dataFloatingActionLayer = new Canvas();
        this._dataFloatingActionLayer.Name = "XamlDataRowActionOverlay";
        this._dataFloatingActionLayer.ClipToBounds = true;
        this._dataFloatingActionLayer.ZIndex = 20;
        UIElement.SetGridRow(this._dataFloatingActionLayer, 2);
        this._xamlDockedDataBody.AddChild(this._dataFloatingActionLayer);
    }

    private bool XamlDataTextBoxOwnsInput() {
        if (this._dataInlineEditor != null || this._dataInlinePending) { return true; }
        return this.IsElementInside(InputDispatcher.FocusedElement(), this._xamlDockedDataBody) &&
            this.IsTextInputFocused();
    }

    public bool XamlDataRailTarget(int row, string pointer, string scope, int revision, string token) {
        return this._dataFloatingRow == row && this._dataFloatingActions != null &&
            !this.XamlDataTextBoxOwnsInput() && !this._dndCandidate && !this._dndActive &&
            token == this._xamlDataPanelTargetToken && this.XamlDataVisibleTarget(row, pointer, scope, revision);
    }

    private Button XamlDataRowIcon(string name, string icon, string tip, bool danger, bool enabled) {
        var b = this.MakeIconButton(icon, tip, "Theme.Transparent", danger ? "Theme.Danger" : "Theme.TextSecondary", "");
        b.Name = name;
        b.Width = 17.0f;
        b.Height = 20.0f;
        b.IsEnabled = enabled;
        this.SetPureIconButtonContent(b, icon, enabled ? (danger ? "Theme.Danger" : "Theme.TextSecondary") : "Theme.TextMuted", 11.0f);
        return b;
    }

    private void RefreshXamlDataFloatingActions() {
        bool keepRail = this._dataFloatingActions != null && (this._dataFloatingActionMouseOver ||
            this._dataFloatingActionKeyboard);
        int row = keepRail ? this._dataFloatingRow :
            (this._dataHoverRow > 0 ? this._dataHoverRow : this._xamlDataPanelSelection);
        int slot = this.XamlDataVisibleIndex(row);
        if (!this.CanEditXamlDataRecords() || this._projectBrowserMode != "data" || this._dataJsonMode ||
            this.XamlDataTextBoxOwnsInput() || this._dndCandidate || this._dndActive || slot < 0 ||
            this._dataFloatingScrollSettle > 0.0f || row == this._dataDismissedFloatingRow || this._xamlDataPanelPointers[row].Length == 0) {
            this.ClearXamlDataFloatingActions();
            return;
        }
        bool item = this._xamlDataPanelArrayIndices[row] >= 0;
        bool bindable = !item && this._xamlDataPanelKinds[row] != "Object" && this._xamlDataPanelKinds[row] != "Null";
        float w = item ? 74.0f : bindable ? 40.0f : 23.0f;
        float h = 24.0f;
        float x = 0.0f;
        float y = 0.0f;
        if (!this.XamlDataActionRailPosition(slot, w, h, ref x, ref y)) {
            this.ClearXamlDataFloatingActions();
            return;
        }
        if (row == this._dataFloatingRow && this._dataFloatingActions != null) {
            this.PositionXamlDataActionRail(x, y);
            return;
        }
        this.ClearXamlDataFloatingActions();

        var self = this;
        string scope = this._xamlDataPanelScope;
        string token = this._xamlDataPanelTargetToken;
        string pointer = this._xamlDataPanelPointers[row];
        int rev = this._xamlDataPanelRevision;
        var rail = new Border();
        rail.Name = "XamlDataRowActions";
        rail.Width = w;
        rail.Height = h;
        rail.Padding = new Thickness(2.0f, 1.0f, 2.0f, 1.0f);
        rail.BorderThickness = new Thickness(1.0f);
        rail.CornerRadius = new CornerRadius(4.0f);
        this.BindThemeBackground(rail, "Theme.BgHeader");
        this.BindThemeBorder(rail, "Theme.BorderStrong");
        rail.MouseEnter += (object s, MouseEventArgs e) => { self.XamlDataFloatingActionHover(true); };
        rail.MouseLeave += (object s, MouseEventArgs e) => { self.XamlDataFloatingActionHover(false); };
        var icons = new StackPanel();
        icons.Orientation = Orientation.Horizontal;
        var buttons = new Button[0];
        if (item) {
            int pos = this._xamlDataPanelArrayIndices[row];
            int count = this.CountXamlDataChildren(this._xamlDataPanelParents[row]);
            var copy = this.XamlDataRowIcon("XamlDataDuplicateRow", "duplicate", "Duplicate row and its values", false, true);
            copy.Click += (object s, RoutedEventArgs e) => {
                if (self.XamlDataRailTarget(row, pointer, scope, rev, token)) { self.DispatchXamlDataArrayEdit("duplicate", row, -1); }
            };
            icons.AddChild(copy);
            buttons.Push(copy);
            var up = this.XamlDataRowIcon("XamlDataMoveUp", "arrow_up", "Move this row up", false, pos > 0);
            up.Click += (object s, RoutedEventArgs e) => {
                if (pos > 0 && self.XamlDataRailTarget(row, pointer, scope, rev, token)) { self.DispatchXamlDataArrayEdit("move", row, pos - 1); }
            };
            icons.AddChild(up);
            buttons.Push(up);
            var down = this.XamlDataRowIcon("XamlDataMoveDown", "arrow_down", "Move this row down", false, pos + 1 < count);
            down.Click += (object s, RoutedEventArgs e) => {
                if (pos + 1 < count && self.XamlDataRailTarget(row, pointer, scope, rev, token)) { self.DispatchXamlDataArrayEdit("move", row, pos + 1); }
            };
            icons.AddChild(down);
            buttons.Push(down);
        } else if (bindable) {
            var bind = this.XamlDataRowIcon("XamlDataBindSelection", "connect", "Bind this field to the selected XAML element", false, true);
            bind.Click += (object s, RoutedEventArgs e) => {
                if (self.XamlDataRailTarget(row, pointer, scope, rev, token)) {
                    self.SelectXamlDataRow(row);
                    self.BindXamlDataToSelection(row);
                }
            };
            icons.AddChild(bind);
            buttons.Push(bind);
        }
        var remove = this.XamlDataRowIcon(item ? "XamlDataDeleteRow" : "XamlDataDeleteField", "trash",
            item ? "Remove row from draft (Undo restores it)" : "Remove sample field from draft (Undo restores it)", true, true);
        remove.Click += (object s, RoutedEventArgs e) => {
            if (self.XamlDataRailTarget(row, pointer, scope, rev, token)) { self.DispatchXamlDataArrayEdit("delete", row, -1); }
        };
        icons.AddChild(remove);
        buttons.Push(remove);
        rail.Child = icons;
        this._dataFloatingActionLayer.AddChild(rail);
        this._dataFloatingActions = rail;
        this._dataFloatingActionButtons = buttons;
        this._dataFloatingRow = row;
        this.PositionXamlDataActionRail(x, y);
    }

    private bool CanEditXamlDataCell(int row) {
        if (!this.CanEditXamlDataRecords() || row <= 0 || row >= this._xamlDataPanelKinds.Length ||
            !this._xamlDataPanelWritable[row] || this._xamlDataPanelPointers[row].Length == 0) { return false; }
        string kind = this._xamlDataPanelKinds[row];
        return kind == "String" || kind == "Number" || kind == "Boolean";
    }

    public void BeginXamlDataInlineEdit(int row) {
        int k = this.XamlDataVisibleIndex(row);
        if (!this.CanEditXamlDataCell(row) || k < 0 || this._dataValueHosts[k] == null ||
            this._dndActive || this._dataInlinePending) { return; }
        if (this._dataInlineRow == row && this._dataInlineEditor != null) { this._dataInlineEditor.Focus(); return; }
        this.CancelXamlDataInlineEdit(false);
        this.SelectXamlDataRow(row);
        this.ClearXamlDataFloatingActions();
        this._dataInlineRow = row;
        this._dataInlineScope = this._xamlDataPanelScope;
        this._dataInlinePointer = this._xamlDataPanelPointers[row];
        this._dataInlineToken = this._xamlDataPanelTargetToken;
        this._dataInlineRevision = this._xamlDataPanelRevision;
        this._dataInlineHost = this._dataValueHosts[k];
        this._dataInlineButton = this._dataValueButtons[k];
        this._dataInlineIssue = this._dataValueIssues[k];
        var self = this;
        var box = this.MakeCompactXamlTextBox(this._xamlDataPanelValues[row], "Value", 10.5f);
        box.Name = "XamlDataInlineValue";
        box.Height = 22.0f;
        box.SetToolTip("Enter to apply · Esc to cancel");
        this._dataInlineEditor = box;
        box.KeyDown += (object s, KeyEventArgs e) => {
            if (e == null || !self.IsCurrentXamlDataInlineEditor(box)) { return; }
            if (e.Key == KeyCode.Enter) { e.Handled = true; self.CommitXamlDataInlineEdit(); }
            else if (e.Key == KeyCode.Escape) { e.Handled = true; self.CancelXamlDataInlineEdit(true); }
        };
        box.LostFocus += (object s, RoutedEventArgs e) => {
            self.OnXamlDataInlineLostFocus(box);
        };
        this._dataInlineButton.Visibility = Visibility.Collapsed;
        this._dataInlineHost.AddChild(box);
        box.Focus();
        box.SelectAll();
    }

    public bool IsCurrentXamlDataInlineEditor(TextBox box) {
        return this.IsSameElement(this._dataInlineEditor, box);
    }

    public void OnXamlDataInlineLostFocus(TextBox box) {
        if (!this._dataInlinePending && this.IsCurrentXamlDataInlineEditor(box)) {
            this.CancelXamlDataInlineEdit(false);
        }
    }

    public void CancelXamlDataInlineEdit(bool refocus) {
        if (this._dataInlineEditor == null) { return; }
        var box = this._dataInlineEditor;
        var btn = this._dataInlineButton;
        var host = this._dataInlineHost;
        var issue = this._dataInlineIssue;
        this._dataInlineEditor = null;
        this._dataInlineButton = null;
        this._dataInlineHost = null;
        this._dataInlineIssue = null;
        this._dataInlinePending = false;
        this._dataInlineRow = -1;
        if (issue != null) { issue.Visibility = Visibility.Collapsed; }
        if (btn != null) { btn.Visibility = Visibility.Visible; }
        if (host != null) { host.RemoveChild(box); }
        box.DisposeSubtree();
        this.RefreshXamlDataFloatingActions();
        if (refocus && btn != null) { btn.Focus(); }
    }

    public void CommitXamlDataInlineEdit() {
        if (this._dataInlineEditor == null || this._dataInlinePending) { return; }
        int row = this._dataInlineRow;
        if (!this.XamlDataVisibleTarget(row, this._dataInlinePointer, this._dataInlineScope, this._dataInlineRevision) ||
            this._dataInlineToken != this._xamlDataPanelTargetToken) {
            this.CancelXamlDataInlineEdit(true);
            return;
        }
        string value = this._dataInlineEditor.Text == null ? "" : this._dataInlineEditor.Text;
        if (value == this._xamlDataPanelValues[row]) { this.CancelXamlDataInlineEdit(true); return; }
        this._dataInlinePending = true;
        this._dataInlineIssue.Visibility = Visibility.Collapsed;
        this.DispatchCommand("xaml_data_panel",
            this.XamlDataRevisionPayload("edit", this._dataInlineScope, this._dataInlineRevision, row) +
            this.EncodePayloadPair("extra.inlineEdit", "1") +
            this.EncodePayloadPair("extra.rowPointer", this._dataInlinePointer) +
            this.EncodePayloadPair("extra.targetToken", this._dataInlineToken) +
            this.EncodePayloadPair("textPayload", value));
    }

    public void HostRejectXamlDataInlineEdit(string scope, int rev, string pointer, string detail) {
        if (this._dataInlineEditor == null || !this._dataInlinePending || this._dataInlineScope != scope ||
            this._dataInlineRevision != rev || this._dataInlinePointer != pointer) { return; }
        this._dataInlinePending = false;
        this._dataInlineIssue.Text = detail;
        this._dataInlineIssue.SetToolTip(detail);
        this._dataInlineIssue.Visibility = Visibility.Visible;
    }

    private void RebuildXamlDataRecords() {
        if (this._dataRecordRows == null || this._dataJsonMode) { return; }
        this.CancelXamlDataInlineEdit(false);
        this.ClearXamlDataFloatingActions();
        this._dataHoverRow = -1;
        this._dataDismissedFloatingRow = -1;
        this._dataFloatingActionGrace = 0.0f;
        this.ClearPanelChildrenSafely(this._dataRecordRows);
        this._dataVisibleRows = new Button[0];
        this._dataVisibleIndices = new int[0];
        this._dataVisibleGeometry = new Grid[0];
        this._dataValueHosts = new Grid[0];
        this._dataValueButtons = new Button[0];
        this._dataValueIssues = new TextBlock[0];
        if (!this.XamlDataScopeReady() || !this.DataHasRows()) {
            this.ClearPanelChildrenSafely(this._dataContext);
            if (this.XamlDataScopeReady()) {
                var noRows = this.XamlDataLabel("No valid Records. Open JSON to repair the draft.", "Theme.TextMuted", 10.0f);
                noRows.TextWrapping = TextWrapping.Wrap;
                this._dataRecordRows.AddChild(noRows);
            }
            return;
        }

        int container = this.XamlDataRowAtPointer(this._dataContainerPointer);
        if (!this.IsXamlDataContainer(container)) { container = 0; this._dataContainerPointer = ""; }
        this._dataContainerRow = container;
        int selected = this.XamlDataRowAtPointer(this._dataSelectionPointer);
        if (selected != container && (selected < 0 || this._xamlDataPanelParents[selected] != container)) { selected = container; }
        this._xamlDataPanelSelection = selected;
        bool list = this._xamlDataPanelKinds[container] == "List";
        var self = this;

        if (this._dataResetScroll) { this._dataRecordsScroll.ScrollToVerticalOffset(0.0f); this._dataResetScroll = false; }
        if (this.CountXamlDataChildren(container) == 0) {
            var empty = this.XamlDataLabel(list ? "No records." : "No fields.", "Theme.TextMuted", 10.5f);
            this._dataRecordRows.AddChild(empty);
        }
        for (int i = container + 1; i < this._xamlDataPanelNames.Length; i += 1) {
            if (this._xamlDataPanelDepth[i] <= this._xamlDataPanelDepth[container]) { break; }
            if (this._xamlDataPanelParents[i] != container) { continue; }
            int id = i;
            string kind = this._xamlDataPanelKinds[i];
            string name = list ? this.XamlDataRecordLabel(i) : this._xamlDataPanelNames[i];
            string pointer = this._xamlDataPanelPointers[i];
            string value = this._xamlDataPanelValues[i];
            bool child = this.IsXamlDataContainer(i);
            bool editable = this.CanEditXamlDataCell(i);
            bool draggable = this.CanEditXamlDataRecords() && ((list && this._xamlDataPanelArrayIndices[i] >= 0) ||
                (kind != "Null" && kind != "Object"));
            var rowGrid = new Grid();
            rowGrid.Name = "XamlDataRowGeometry_" + EditorMath.IntToStr(i);
            rowGrid.SetColumnDefinitions(child ? (draggable ? "19,*" : "0,*") :
                (draggable ? "19,3*,2*" : "0,3*,2*"));
            rowGrid.SetRowDefinitions("Auto,Auto");
            rowGrid.ColumnSpacing = 2.0f;
            rowGrid.MouseEnter += (object s, MouseEventArgs e) => { self.XamlDataRowHover(id, true); };
            rowGrid.MouseLeave += (object s, MouseEventArgs e) => { self.XamlDataRowHover(id, false); };
            if (draggable) {
                var grip = this.XamlDataButton("XamlDataGrip_" + EditorMath.IntToStr(i), "⋮⋮",
                    list ? "Drag to reorder in this array. Compatible scalar rows can also bind in their ItemTemplate." :
                        "Drag this field onto a compatible control. Source: " + pointer, false);
                grip.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                    if (e != null && e.ClickCount == 1) { self.BeginXamlDataRowDrag(id, e.X, e.Y); }
                };
                this.AddDataGridColumn(rowGrid, grip, 0);
            }

            string title = name;
            if (list && this._xamlDataPanelArrayIndices[i] >= 0 && name != this._xamlDataPanelNames[i]) {
                title = this._xamlDataPanelNames[i] + " " + name;
            }
            string detail = pointer + " · " + kind;
            if (child) { detail += list && kind == "Object" ? "\nDouble-click to open record fields" : "\nOpen fields"; }
            else if (editable) { detail += "\nDouble-click the value to edit"; }
            if (this.CanEditXamlDataRecords()) { detail += "\nShift+F10 for row actions"; }
            var row = this.XamlDataButton("XamlDataRow_" + EditorMath.IntToStr(i), "", detail, i == selected);
            row.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            var inner = new Grid();
            inner.SetColumnDefinitions(child ? "*,Auto" : "*");
            inner.ColumnSpacing = 3.0f;
            inner.IsHitTestVisible = false;
            this.AddDataGridColumn(inner, this.XamlDataLabel(title, "Theme.TextPrimary", 10.7f), 0);
            if (child) {
                this.AddDataGridColumn(inner,
                    this.XamlDataLabel(EditorMath.IntToStr(this.CountXamlDataChildren(i)) + " ›", "Theme.TextMuted", 9.7f), 1);
            }
            row.SetContent(inner);
            row.Click += (object s, RoutedEventArgs e) => {
                if (kind == "List" || (kind == "Object" && !list)) { self.FocusXamlDataContainer(id, -1); }
                else { self.SelectXamlDataRow(id); }
            };
            if (kind == "Object" && list) {
                row.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                    if (e != null && e.ClickCount == 2) {
                        e.Handled = true;
                        self.FocusXamlDataContainer(id, -1);
                    }
                };
            }
            if (editable) {
                row.KeyDown += (object s, KeyEventArgs e) => {
                    if (e != null && e.Key == KeyCode.F2) { e.Handled = true; self.BeginXamlDataInlineEdit(id); }
                };
            }
            this.AddDataGridColumn(rowGrid, row, 1);
            Grid valueHost = null;
            Button valueButton = null;
            TextBlock fieldIssue = null;
            if (!child) {
                valueHost = new Grid();
                valueHost.ClipToBounds = true;
                valueButton = this.XamlDataButton("XamlDataValue_" + EditorMath.IntToStr(i), "",
                    value + (editable ? "\nDouble-click to edit; Enter applies, Esc cancels." : ""), i == selected);
                valueButton.HorizontalContentAlignment = HorizontalAlignment.Stretch;
                var valueLabel = this.XamlDataLabel(value, "Theme.TextSecondary", 10.3f);
                valueLabel.IsHitTestVisible = false;
                valueButton.SetContent(valueLabel);
                valueButton.Click += (object s, RoutedEventArgs e) => { self.SelectXamlDataRow(id); };
                if (editable) {
                    valueButton.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                        if (e != null && e.ClickCount == 2) { e.Handled = true; self.BeginXamlDataInlineEdit(id); }
                    };
                    valueButton.KeyDown += (object s, KeyEventArgs e) => {
                        if (e != null && (e.Key == KeyCode.F2 || e.Key == KeyCode.Enter)) {
                            e.Handled = true;
                            self.BeginXamlDataInlineEdit(id);
                        }
                    };
                }
                valueHost.AddChild(valueButton);
                this.AddDataGridColumn(rowGrid, valueHost, 2);
                fieldIssue = this.XamlDataLabel("", "Theme.Danger", 9.4f);
                fieldIssue.Name = "XamlDataInlineIssue_" + EditorMath.IntToStr(i);
                fieldIssue.TextWrapping = TextWrapping.Wrap;
                fieldIssue.TextTrimming = TextTrimming.None;
                fieldIssue.Visibility = Visibility.Collapsed;
                UIElement.SetGridRow(fieldIssue, 1);
                UIElement.SetGridColumnSpan(fieldIssue, 2);
                this.AddDataGridColumn(rowGrid, fieldIssue, 1);
            }
            this._dataRecordRows.AddChild(rowGrid);
            this._dataVisibleRows.Push(row);
            this._dataVisibleIndices.Push(i);
            this._dataVisibleGeometry.Push(rowGrid);
            this._dataValueHosts.Push(valueHost);
            this._dataValueButtons.Push(valueButton);
            this._dataValueIssues.Push(fieldIssue);
        }
        this.RebuildXamlDataContext();
        this.RefreshXamlDataFloatingActions();
    }

    public void RebuildXamlDataContext() {
        this.ClearPanelChildrenSafely(this._dataContext);
        if (!this.XamlDataScopeReady() || !this.DataHasRows()) { return; }
        var self = this;
        int row = this._xamlDataPanelSelection;
        int container = this._dataContainerRow;
        bool typed = this.CanEditXamlDataRecords();
        bool list = this._xamlDataPanelKinds[container] == "List";

        // Pin row context and operations above the list, not inside it.
        var context = new Grid();
        context.SetColumnDefinitions(container > 0 ? "Auto,*,Auto" : "*,Auto");
        context.ColumnSpacing = 3.0f;
        int titleCol = 0;
        if (container > 0) {
            int parent = this._xamlDataPanelParents[container];
            var back = this.XamlDataButton("XamlDataParent", "‹", "Back to " + this.XamlDataRecordLabel(parent), false);
            back.Width = 20.0f;
            back.Click += (object s, RoutedEventArgs e) => { self.FocusXamlDataContainer(parent, container); };
            this.AddDataGridColumn(context, back, 0);
            titleCol = 1;
        }
        string title = container == 0 ? "Dataset" : this.XamlDataRecordLabel(container);
        title += " · " + EditorMath.IntToStr(this.CountXamlDataChildren(container)) + (list ? " rows" : " fields");
        var head = this.XamlDataLabel(title, "Theme.TextSecondary", 10.3f);
        head.Name = "XamlDataRecordsTitle";
        head.SetToolTip(this._dataContainerPointer + "   " + title);
        this.AddDataGridColumn(context, head, titleCol);
        int cloneFrom = row == container ? -1 : row;
        var add = this.XamlDataButton(list ? "XamlDataAppendRow" : "XamlDataAddField", list ? "+ Row" : "+ Field",
            list ? "Append a row with the selected or first row’s field types, not its values." : "Add a field to the shown object", true);
        add.IsEnabled = typed;
        add.Click += (object s, RoutedEventArgs e) => {
            if (list) { self.DispatchXamlDataArrayEdit("append", container, cloneFrom); }
            else { self._dataAddFieldOpen = !self._dataAddFieldOpen; self.RebuildXamlDataContext(); }
        };
        this.AddDataGridColumn(context, add, titleCol + 1);
        this._dataContext.AddChild(context);

        if (!list && this._dataAddFieldOpen) { this.AddXamlDataFieldForm(container, typed); }
    }

    private void AddXamlDataFieldForm(int target, bool typed) {
        var self = this;
        var form = new Grid();
        form.SetColumnDefinitions("*,*");
        form.SetRowDefinitions("Auto,Auto");
        form.ColumnSpacing = 3.0f;
        form.RowSpacing = 3.0f;
        var key = this.MakeCompactXamlTextBox("", "Field name", 10.5f);
        key.Name = "XamlDataNewKey";
        key.IsEnabled = typed;
        this.AddDataGridColumn(form, key, 0);
        var choices = new ComboBox();
        choices.Height = 22.0f;
        choices.FontSize = 10.4f;
        choices.IsEnabled = typed;
        var types = "String|Number|Boolean|Object|List|Null".Split("|");
        for (int i = 0; i < types.Length; i += 1) { choices.AddItem(types[i]); }
        choices.SelectedIndex = 0;
        this.AddDataGridColumn(form, choices, 1);
        var value = this.MakeCompactXamlTextBox("", "Value", 10.5f);
        value.IsEnabled = typed;
        UIElement.SetGridRow(value, 1);
        this.AddDataGridColumn(form, value, 0);
        var add = this.XamlDataButton("XamlDataCommitField", "Add field", "Create a sample field", true);
        add.IsEnabled = typed;
        add.Click += (object s, RoutedEventArgs e) => {
            if (key.Text == null || key.Text.Trim().Length == 0 || choices.SelectedIndex < 0) { return; }
            string kind = types[choices.SelectedIndex];
            string v = value.Text == null ? "" : value.Text;
            if (v.Length == 0 && kind == "Number") { v = "0"; }
            if (v.Length == 0 && kind == "Boolean") { v = "false"; }
            self._dataAddFieldOpen = false;
            self._dataReveal = true;
            self.SubmitXamlDataPanel("add", target, key.Text.Trim(), kind, v, false);
        };
        UIElement.SetGridRow(add, 1);
        this.AddDataGridColumn(form, add, 1);
        this._dataContext.AddChild(form);
    }

    // The generic Binding dialog only lists paths that are valid on the page.
    // Item-relative scopes are validated by the dedicated native Data command.
    public string BuildXamlDataPanelBindingPath(int row) {
        if (!this._xamlDataPanelRawValid || !this.DataHasRows() || row <= 0 ||
            (this._dataTemplateCollection != null && this._dataTemplateCollection.Length > 0) ||
            row >= this._xamlDataPanelNames.Length) { return ""; }
        string path = "";
        for (int i = row; i > 0; i = this._xamlDataPanelParents[i]) {
            if (this._xamlDataPanelArrayIndices[i] >= 0) { return ""; }
            string k = this._xamlDataPanelNames[i];
            if (k.Length == 0 || k.Contains(".") || k.Contains("[") || k.Contains("]") ||
                k.Contains("{") || k.Contains("}") || k.Contains(",") || k.Contains(" ")) { return ""; }
            path = path.Length == 0 ? k : k + "." + path;
        }
        return path;
    }

    public void BeginXamlDataRowDrag(int row, float x, float y) {
        if (!this.CanEditXamlDataRecords() || this._xamlInlinePreviewOn || this._isPlayMode ||
            this._dataInlinePending || row <= 0 || row >= this._xamlDataPanelPointers.Length) { return; }
        this.CancelXamlDataInlineEdit(false);
        this.ClearXamlDataFloatingActions();
        this._dataDragScope = this._xamlDataPanelScope;
        this._dataDragRevision = this._xamlDataPanelRevision;
        this._dataDragToken = this._xamlDataPanelTargetToken;
        this._dataDragPointer = this._xamlDataPanelPointers[row];
        this._dataDragParent = this._xamlDataPanelArrayIndices[row] >= 0 ? this._xamlDataPanelParents[row] : -1;
        this._dataDragToIndex = -1;
        this.BeginDragCandidate("xaml_data_field", "xaml", row, this._dataDragPointer,
            this._xamlDataPanelKinds[row], this.XamlDataRecordLabel(row), x, y);
    }

    private bool ValidXamlDataDrag() {
        return this.CanEditXamlDataRecords() && this._dataDragScope == this._xamlDataPanelScope &&
            this._dataDragRevision == this._xamlDataPanelRevision && this._dataDragToken == this._xamlDataPanelTargetToken;
    }

    // Bound to the common shell gesture. Only same-array reordering is
    // available in Records; no drag silently moves a record across arrays.
    public bool EvaluateXamlDataReorderAt(float screenX, float screenY) {
        this._dataDragToIndex = -1;
        if (!this.ValidXamlDataDrag() || this._dataDragParent < 0 || this._dataRecordsScroll == null ||
            this._dataVisibleRows == null || this._dataRecordsScroll.Visibility != Visibility.Visible ||
            !this.IsPointInElement(this._dataRecordsScroll, screenX, screenY)) { return false; }
        for (int i = 0; i < this._dataVisibleRows.Length; i += 1) {
            int row = this._dataVisibleIndices[i];
            if (this._xamlDataPanelParents[row] != this._dataDragParent ||
                !this.IsPointInElement(this._dataVisibleGeometry[i], screenX, screenY)) { continue; }
            this._dataDragToIndex = this._xamlDataPanelArrayIndices[row];
            this.PositionHighlightForElement(this._dataVisibleGeometry[i], row != this._dndEntityId);
            return true;
        }
        return false;
    }

    public bool XamlDataBindingScopeMatches(int row) {
        return this.ValidXamlDataDrag() && this.XamlDataRowMatchesContext(row);
    }

    private bool XamlDataRowMatchesContext(int row) {
        if (!this.CanEditXamlDataRecords() || row <= 0 || row >= this._xamlDataPanelParents.Length) { return false; }
        for (int i = row; i > 0; i = this._xamlDataPanelParents[i]) {
            if (this._xamlDataPanelArrayIndices[i] < 0) { continue; }
            return this._dataTemplateCollection != null && this._dataTemplateCollection.Length > 0 &&
                this._xamlDataPanelPointers[this._xamlDataPanelParents[i]] == this._dataTemplateCollection;
        }
        return this._dataTemplateCollection == null || this._dataTemplateCollection.Length == 0;
    }

    public string XamlDataDropProperty(string tag, string kind, int row) {
        if (!this.XamlDataRowMatchesContext(row) || kind == "Object" || kind == "Null" ||
            tag == null || tag.Length == 0) { return ""; }
        if (kind == "List") {
            bool items = tag == "ListBox" || tag == "ListView" || tag == "ItemsControl" || tag == "ComboBox";
            bool page = this._dataTemplateCollection == null || this._dataTemplateCollection.Length == 0;
            return items && page ? "ItemsSource" : "";
        }
        if (tag == "TextBlock" || tag == "TextBox") { return "Text"; }
        if (tag == "Label" || tag == "Button" || tag == "ToggleButton" ||
            tag == "RadioButton" || tag == "ContentControl") { return "Content"; }
        if (tag == "CheckBox") { return kind == "Boolean" ? "IsChecked" : (kind == "String" ? "Content" : ""); }
        if (kind == "Number" && (tag == "ProgressBar" || tag == "Slider")) { return "Value"; }
        if (kind == "String" && tag == "Image") { return "Source"; }
        if (kind == "String" && tag == "Expander") { return "Header"; }
        return "";
    }

    public void BindXamlDataToSelection(int row) {
        if (!this.CanEditXamlDataRecords() || this._xamlDomNodeIds == null ||
            row <= 0 || row >= this._xamlDataPanelKinds.Length || row != this._xamlDataPanelSelection) { return; }
        int element = this._xamlCtxSelectedId;
        string tag = "";
        int selectedCount = 0;
        for (int i = 0; i < this._xamlDomNodeIds.Length; i += 1) {
            if (this._xamlDomNodeIds[i] == element) { tag = this._xamlDomNodeTags[i]; }
            if (this._xamlDomNodeSelected[i]) { selectedCount += 1; }
        }
        if (element < 0 || selectedCount != 1 || tag.Length == 0) {
            this.HostShowViewportToast("Select one XAML element in Hierarchy or on Canvas.");
            return;
        }
        if (!this.XamlDataRowMatchesContext(row)) {
            this.HostShowViewportToast("This field needs its matching ItemTemplate.");
            return;
        }
        string property = this.XamlDataDropProperty(tag, this._xamlDataPanelKinds[row], row);
        if (property.Length == 0) {
            this.HostShowViewportToast("The selected " + tag + " has no compatible default binding property.");
            return;
        }
        // An explicit current DOM selection is safe even when a child of an
        // isolated template currently has no projected canvas hit bounds.
        // Same native authority, property guards and one undo as canvas drop.
        string enc = this.XamlDataRevisionPayload("bind_selected", this._xamlDataPanelScope, this._xamlDataPanelRevision, row) +
            this.EncodePayloadPair("extra.rowPointer", this._xamlDataPanelPointers[row]) +
            this.EncodePayloadPair("extra.targetToken", this._xamlDataPanelTargetToken) +
            this.EncodePayloadPair("extra.bindIntent", "existing") +
            this.EncodePayloadPair("extra.targetProperty", property) +
            this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(element));
        this.DispatchCommand("xaml_data_panel", enc);
    }

    public bool XamlDataIsInsertContainer(string tag) {
        return tag == "Grid" || tag == "Canvas" || tag == "StackPanel" ||
            tag == "WrapPanel" || tag == "DockPanel" || tag == "UniformGrid";
    }

    public void CommitXamlDataGesture(int row, int target, string kind, bool insert, float x, float y) {
        if (!this.ValidXamlDataDrag()) { return; }
        if (this._dataDragToIndex >= 0) {
            this.DispatchXamlDataArrayEdit("move", row, this._dataDragToIndex);
            return;
        }
        if (target < 0) { return; }
        string enc = this.XamlDataRevisionPayload("bind_selected", this._dataDragScope, this._dataDragRevision, row) +
            this.EncodePayloadPair("extra.rowPointer", this._dataDragPointer) +
            this.EncodePayloadPair("extra.targetToken", this._dataDragToken) +
            this.EncodePayloadPair("extra.bindIntent", insert ? "insert" : "existing") +
            this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(target));
        if (insert) {
            enc += this.EncodePayloadPair("extra.useDropPos", "1") +
                this.EncodePayloadPair("xamlClickX", this.FloatToStr(x)) +
                this.EncodePayloadPair("xamlClickY", this.FloatToStr(y));
        }
        this.DispatchCommand("xaml_data_panel", enc);
    }

    public void TickXamlDataReveal(float dt) {
        if (this._dataFloatingActions != null && this._dataFloatingActionKeyboard &&
            !this._dataFloatingActionFocus &&
            !this.IsElementInside(InputDispatcher.FocusedElement(), this._dataFloatingActions)) {
            this._dataFloatingActionKeyboard = false;
            this._dataHoverRow = -1;
        }
        if (this._dataFloatingActionGrace > 0.0f && !this._dataFloatingActionMouseOver) {
            this._dataFloatingActionGrace -= dt;
            if (this._dataFloatingActionGrace <= 0.0f) { this._dataHoverRow = -1; }
        }
        if (this._dataFloatingScrollSettle > 0.0f) { this._dataFloatingScrollSettle -= dt; }
        if (this._dataFloatingActions != null || this._projectBrowserMode == "data") {
            this.RefreshXamlDataFloatingActions();
            if (this._dataFloatingActionFocus && this._dataFloatingActions != null) {
                this._dataFloatingActionFocus = false;
                this.MoveXamlDataActionFocus(null, 1);
            }
        }
        if (this._dataRestoreActionRowFocus) {
            this._dataRestoreActionRowFocus = false;
            this.FocusXamlDataActionRow(this._xamlDataPanelSelection);
        }
        if (this._dataRevealFrames <= 0 || this._dataRecordsScroll == null || this._dataJsonMode) { return; }
        this._dataRevealFrames -= 1;
        var sv = this._dataRecordsScroll;
        if (sv.ViewportHeight <= 0.0f || this._dataVisibleRows == null) { return; }
        for (int i = 0; i < this._dataVisibleRows.Length; i += 1) {
            if (this._dataVisibleIndices[i] != this._xamlDataPanelSelection) { continue; }
            var row = this._dataVisibleRows[i];
            if (row.ScreenBoundsHeight <= 0.0f) { return; }
            float at = Visual_ScreenToLocal(sv.__nativeHandle, row.ViewportX, row.ViewportY, 1);
            float end = Visual_ScreenToLocal(sv.__nativeHandle, row.ViewportX, row.ViewportY + row.ScreenBoundsHeight, 1);
            if (at < 0.0f) { sv.ScrollToVerticalOffset(Math.Maxf(0.0f, sv.VerticalOffset + at - 2.0f)); }
            else if (end > sv.ViewportHeight) { sv.ScrollToVerticalOffset(sv.VerticalOffset + end - sv.ViewportHeight + 2.0f); }
            return;
        }
    }
}
