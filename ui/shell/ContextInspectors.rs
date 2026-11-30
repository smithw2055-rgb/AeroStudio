module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public ScrollViewer ContextInspectorHost;
    private StackPanel _ctxInspBody;
    private Border _ctxInspHeader;
    private TextBlock _ctxInspBadge;
    private TextBlock _ctxInspPathText;
    private Button _btnCtxInspBack;

    // 1. XAML Context Panel
    public StackPanel _xamlCtxPanel;
    public TextBlock _xamlCtxTreeTitle;
    public TextBlock _xamlCtxPropsTitle;
    public TextBlock _xamlCtxSelInfo;
    public TreeView XamlDomTree;
    public StackPanel _xamlPropsPanel;
    public Button _btnCtxXamlSave;
    public int[] _xamlDomNodeIds;
    public int[] _xamlDomNodeParents;
    public string[] _xamlDomNodeTags;
    public string[] _xamlDomNodeNames;
    public string[] _xamlDomNodeSnippets;
    public int[] _xamlDomNodeLines;
    public bool[] _xamlDomNodeSelected;
    public bool[] _xamlDomNodeVisible;
    public bool[] _xamlDomNodeLocked;
    public bool[] _xamlDomNodeNonVisual;
    public int[] _xamlDomNodeChildCounts;
    public bool _xamlShowNonVisualNodes = false;
    public Dictionary<int, bool> _xamlDomCollapsed;
    public int _xamlCtxSelectedId = -1;
    public UIElement[] _xamlDomItemHeaders;
    public int[] _xamlDomItemIds;
    public int[] _xamlDomItemParentIds;
    public string[] _xamlDomItemTags;
    public int[] _xamlDomItemSiblingIndices;
    public int _renamingXamlElemId = -1;
    public string _renamingXamlOriginal = "";
    public bool _renamingXamlCommitSent = false;
    public TextBox _xamlDomRenameBox;

    // 2. Script Context Panel (.rs / .cs)
    private StackPanel _scriptCtxPanel;
    private TextBlock _scriptCtxStatsText;
    private TextBlock _scriptCtxOutlineTitle;
    private TextBlock _scriptCtxDiagsTitle;
    private TextBlock _scriptCtxRefsTitle;
    private StackPanel _scriptOutlinePanel;
    private StackPanel _scriptDiagPanel;
    private StackPanel _scriptRefsPanel;
    private Button _btnCtxScriptSave;
    private Button _btnCtxScriptFormat;
    private Button _btnCtxScriptComplete;
    private string[] _scrSymKinds;
    private string[] _scrSymNames;
    private int[] _scrSymLines;
    private int[] _scrDiagLines;
    private int[] _scrDiagCols;
    private string[] _scrDiagMsgs;
    private int[] _scrRefEntIds;
    private string[] _scrRefEntNames;
    private string[] _scrRefTypeNames;

    // 3. Visual Graph Overview Context Panel
    private StackPanel _graphCtxPanel;
    private TextBlock _graphCtxStatsText;
    private TextBlock _graphCtxNodesTitle;
    private StackPanel _graphCtxNodesPanel;
    private string[] _gCtxNodeIds;
    private string[] _gCtxNodeTitles;
    private string[] _gCtxNodeCats;
    private bool[] _gCtxNodeInitials;

    // 4. Sequencer Context Panel
    private StackPanel _seqCtxPanel;
    private TextBlock _seqCtxStatsText;
    private TextBlock _seqCtxTracksTitle;
    private StackPanel _seqCtxTracksPanel;
    private int[] _seqCtxTrackIndices;
    private int[] _seqCtxTrackEntIds;
    private string[] _seqCtxTrackLabels;
    private int[] _seqCtxTrackKeyCounts;
    private bool[] _seqCtxTrackActives;

    // 5. Scene / Prefab Asset Context Panel
    private StackPanel _sceneAssetCtxPanel;
    private TextBlock _sceneAssetCtxInfo;
    private Button _btnCtxOpenScene;
    private Button _btnCtxSpawnPrefab;
    private Button _btnCtxIsolatePrefab;
    private Button _btnCtxFindSceneRefs;
    public string _sceneAssetCtxPath = "";
    public bool _sceneAssetCtxIsPrefab = false;

    private ScrollViewer BuildContextInspectorHost() {
        var self = this;
        this._xamlDomNodeIds = new int[0];
        this._xamlDomNodeParents = new int[0];
        this._xamlDomNodeTags = new string[0];
        this._xamlDomNodeNames = new string[0];
        this._xamlDomNodeSnippets = new string[0];
        this._xamlDomNodeLines = new int[0];
        this._xamlDomNodeSelected = new bool[0];
        this._xamlDomNodeVisible = new bool[0];
        this._xamlDomNodeLocked = new bool[0];
        this._xamlDomNodeNonVisual = new bool[0];
        this._xamlDomNodeChildCounts = new int[0];
        this._xamlShowNonVisualNodes = false;
        this._xamlCtxSelectedId = -1;
        this._xamlDomCollapsed = new Dictionary<int, bool>();
        this._xamlDomItemHeaders = new UIElement[0];
        this._xamlDomItemIds = new int[0];
        this._xamlDomItemParentIds = new int[0];
        this._xamlDomItemTags = new string[0];
        this._xamlDomItemSiblingIndices = new int[0];
        this._renamingXamlElemId = -1;
        this._renamingXamlOriginal = "";
        this._renamingXamlCommitSent = false;
        this._scrSymKinds = new string[0];
        this._scrSymNames = new string[0];
        this._scrSymLines = new int[0];
        this._scrDiagLines = new int[0];
        this._scrDiagCols = new int[0];
        this._scrDiagMsgs = new string[0];
        this._scrRefEntIds = new int[0];
        this._scrRefEntNames = new string[0];
        this._scrRefTypeNames = new string[0];
        this._gCtxNodeIds = new string[0];
        this._gCtxNodeTitles = new string[0];
        this._gCtxNodeCats = new string[0];
        this._gCtxNodeInitials = new bool[0];
        this._seqCtxTrackIndices = new int[0];
        this._seqCtxTrackEntIds = new int[0];
        this._seqCtxTrackLabels = new string[0];
        this._seqCtxTrackKeyCounts = new int[0];
        this._seqCtxTrackActives = new bool[0];

        this.ContextInspectorHost = new ScrollViewer();
        this.ContextInspectorHost.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this.ContextInspectorHost.Visibility = Visibility.Collapsed;

        this._ctxInspBody = new StackPanel();
        this._ctxInspBody.Orientation = Orientation.Vertical;
        this._ctxInspBody.Spacing = 6.0f;
        this._ctxInspBody.Margin = new Thickness(6.0f);

        // Shared Header
        this._ctxInspHeader = new Border();
        this.BindThemeBackground(this._ctxInspHeader, "Theme.BgHeader");
        this.BindThemeBorder(this._ctxInspHeader, "Theme.Border");
        this._ctxInspHeader.BorderThickness = new Thickness(1.0f);
        this._ctxInspHeader.CornerRadius = new CornerRadius(4.0f);
        this._ctxInspHeader.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);

        var hdrRow = new StackPanel();
        hdrRow.Orientation = Orientation.Horizontal;
        hdrRow.Spacing = 6.0f;

        this._btnCtxInspBack = this.MakeTinyButton(
            this.LocText("BtnBackToEntity", "Entity"),
            this.LocText("TipBackToEntity", "Switch Inspector Back to Selected Entity"),
            "Theme.BgInput", "Theme.TextSecondary", "show_entity_inspector");
        this.SetDualIconButtonContent(this._btnCtxInspBack, "exit_iso", "BtnBackToEntity", "Entity", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);

        this._ctxInspBadge = new TextBlock("[CTX]");
        this._ctxInspBadge.FontSize = 10.5f;
        this._ctxInspBadge.FontWeight = "Bold";
        this.BindThemeForeground(this._ctxInspBadge, "Theme.AccentHover");
        this._ctxInspBadge.VerticalAlignment = VerticalAlignment.Center;

        this._ctxInspPathText = new TextBlock("");
        this._ctxInspPathText.FontSize = 11.0f;
        this.BindThemeForeground(this._ctxInspPathText, "Theme.TextPrimary");
        this._ctxInspPathText.VerticalAlignment = VerticalAlignment.Center;

        hdrRow.AddChild(this._btnCtxInspBack);
        hdrRow.AddChild(this._ctxInspBadge);
        hdrRow.AddChild(this._ctxInspPathText);
        this._ctxInspHeader.Child = hdrRow;
        this._ctxInspBody.AddChild(this._ctxInspHeader);

        this.BuildXamlContextPanel();
        this.BuildScriptContextPanel();
        this.BuildGraphContextPanel();
        this.BuildSequencerContextPanel();
        this.BuildSceneAssetContextPanel();

        this._ctxInspBody.AddChild(this._xamlCtxPanel);
        this._ctxInspBody.AddChild(this._scriptCtxPanel);
        this._ctxInspBody.AddChild(this._graphCtxPanel);
        this._ctxInspBody.AddChild(this._seqCtxPanel);
        this._ctxInspBody.AddChild(this._sceneAssetCtxPanel);

        this.ContextInspectorHost.Content = this._ctxInspBody;
        return this.ContextInspectorHost;
    }

    private TextBlock MakeCtxSectionTitle(string txt) {
        var tb = new TextBlock(txt);
        tb.FontSize = 11.0f;
        tb.FontWeight = "Bold";
        tb.Margin = new Thickness(0.0f, 4.0f, 0.0f, 1.0f);
        this.BindThemeForeground(tb, "Theme.AccentHover");
        return tb;
    }

    private Border MakeCtxCardBorder() {
        var b = new Border();
        this.BindThemeBackground(b, "Theme.BgPanel");
        this.BindThemeBorder(b, "Theme.Border");
        b.BorderThickness = new Thickness(1.0f);
        b.CornerRadius = new CornerRadius(4.0f);
        b.Padding = new Thickness(5.0f);
        return b;
    }

    private void BuildXamlContextPanel() {
        var self = this;
        this._xamlCtxPanel = new StackPanel();
        this._xamlCtxPanel.Orientation = Orientation.Vertical;
        this._xamlCtxPanel.Spacing = 5.0f;
        this._xamlCtxPanel.Visibility = Visibility.Collapsed;

        this._xamlCtxSelInfo = new TextBlock("(No element selected)");
        this._xamlCtxSelInfo.FontSize = 10.0f;
        this._xamlCtxSelInfo.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this._xamlCtxSelInfo.Visibility = Visibility.Collapsed;
        this.BindThemeForeground(this._xamlCtxSelInfo, "Theme.AccentHover");
        this._xamlCtxPanel.AddChild(this._xamlCtxSelInfo);

        var filterGrid = new Grid();
        filterGrid.SetColumnDefinitions("*,Auto");
        filterGrid.ColumnSpacing = 3.0f;

        this._xamlInspFilterBox = new TextBox();
        this._xamlInspFilterBox.MinWidth = 0.0f;
        this._xamlInspFilterBox.MinHeight = 0.0f;
        this._xamlInspFilterBox.Height = 23.0f;
        this._xamlInspFilterBox.FontSize = 10.5f;
        this._xamlInspFilterBox.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        this._xamlInspFilterBox.PlaceholderText = "Filter properties (Margin, Brush, Text...)";
        UIElement.SetGridColumn(this._xamlInspFilterBox, 0);
        this._xamlInspFilterBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._xamlInspFilterQuery = self._xamlInspFilterBox.Text == null ? "" : self._xamlInspFilterBox.Text;
            self.RebuildBlendXamlInspector(self._xamlLastInspectedTag, self._xamlCtxSelectedId, self._xamlLastInspectedLine1);
        };

        var btnClearFilter = this.MakeTinyButton("×", "Clear Property Filter", "Theme.BgInput", "Theme.TextMuted", "");
        btnClearFilter.Width = 22.0f;
        btnClearFilter.Height = 23.0f;
        this.MarkButtonLocalChrome(btnClearFilter);
        UIElement.SetGridColumn(btnClearFilter, 1);
        btnClearFilter.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlInspFilterBox != null && self._xamlInspFilterBox.Text != null && self._xamlInspFilterBox.Text.Length > 0) {
                self._xamlInspFilterBox.Text = "";
            }
        };

        filterGrid.AddChild(this._xamlInspFilterBox);
        filterGrid.AddChild(btnClearFilter);
        this._xamlCtxPanel.AddChild(filterGrid);

        this._xamlPropsPanel = new StackPanel();
        this._xamlPropsPanel.Orientation = Orientation.Vertical;
        this._xamlPropsPanel.Spacing = 5.0f;
        this._xamlCtxPanel.AddChild(this._xamlPropsPanel);
    }

    private void BuildScriptContextPanel() {
        var self = this;
        this._scriptCtxPanel = new StackPanel();
        this._scriptCtxPanel.Orientation = Orientation.Vertical;
        this._scriptCtxPanel.Spacing = 5.0f;
        this._scriptCtxPanel.Visibility = Visibility.Collapsed;

        this._scriptCtxStatsText = new TextBlock("0 lines | 0 chars");
        this._scriptCtxStatsText.FontSize = 10.5f;
        this.BindThemeForeground(this._scriptCtxStatsText, "Theme.TextSecondary");
        this._scriptCtxPanel.AddChild(this._scriptCtxStatsText);

        var actRow = new WrapPanel();
        actRow.Orientation = Orientation.Horizontal;
        actRow.Spacing = 4.0f;
        this._btnCtxScriptSave = this.MakeTinyButton("Save", "Save Script (Ctrl+S)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnCtxScriptSave, "save", "BtnSave", "Save & HotReload", "Theme.Success", "Theme.TextSecondary", 11.0f);
        this._btnCtxScriptSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveScript(); };
        this._btnCtxScriptFormat = this.MakeTinyButton("Format", "Format Script", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnCtxScriptFormat, "format", "BtnFormat", "Format", "Theme.TextSecondary", "Theme.TextSecondary", 11.0f);
        this._btnCtxScriptFormat.Click += (object s, RoutedEventArgs e) => { self.RequestCodeFormat(); };
        this._btnCtxScriptComplete = this.MakeTinyButton("Complete", "Trigger IntelliSense", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnCtxScriptComplete, "complete", "BtnComplete", "Complete", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
        this._btnCtxScriptComplete.Click += (object s, RoutedEventArgs e) => { self.RequestCodeComplete(); };
        actRow.AddChild(this._btnCtxScriptSave);
        actRow.AddChild(this._btnCtxScriptFormat);
        actRow.AddChild(this._btnCtxScriptComplete);
        this._scriptCtxPanel.AddChild(actRow);

        this._scriptCtxOutlineTitle = this.MakeCtxSectionTitle(this.LocText("CtxScriptOutlineTitle", "Symbols & Outline"));
        this._scriptCtxPanel.AddChild(this._scriptCtxOutlineTitle);
        var outlineCard = this.MakeCtxCardBorder();
        this._scriptOutlinePanel = new StackPanel();
        this._scriptOutlinePanel.Orientation = Orientation.Vertical;
        this._scriptOutlinePanel.Spacing = 2.0f;
        outlineCard.Child = this._scriptOutlinePanel;
        this._scriptCtxPanel.AddChild(outlineCard);

        this._scriptCtxDiagsTitle = this.MakeCtxSectionTitle(this.LocText("CtxScriptDiagsTitle", "Diagnostics"));
        this._scriptCtxPanel.AddChild(this._scriptCtxDiagsTitle);
        var diagCard = this.MakeCtxCardBorder();
        this._scriptDiagPanel = new StackPanel();
        this._scriptDiagPanel.Orientation = Orientation.Vertical;
        this._scriptDiagPanel.Spacing = 2.0f;
        diagCard.Child = this._scriptDiagPanel;
        this._scriptCtxPanel.AddChild(diagCard);

        this._scriptCtxRefsTitle = this.MakeCtxSectionTitle(this.LocText("CtxScriptRefsTitle", "Attached Entities"));
        this._scriptCtxPanel.AddChild(this._scriptCtxRefsTitle);
        var refsCard = this.MakeCtxCardBorder();
        this._scriptRefsPanel = new StackPanel();
        this._scriptRefsPanel.Orientation = Orientation.Vertical;
        this._scriptRefsPanel.Spacing = 2.0f;
        refsCard.Child = this._scriptRefsPanel;
        this._scriptCtxPanel.AddChild(refsCard);
    }

    private void BuildGraphContextPanel() {
        var self = this;
        this._graphCtxPanel = new StackPanel();
        this._graphCtxPanel.Orientation = Orientation.Vertical;
        this._graphCtxPanel.Spacing = 5.0f;
        this._graphCtxPanel.Visibility = Visibility.Collapsed;

        this._graphCtxStatsText = new TextBlock("Domain: FSM | 0 nodes | 0 links");
        this._graphCtxStatsText.FontSize = 10.5f;
        this.BindThemeForeground(this._graphCtxStatsText, "Theme.TextSecondary");
        this._graphCtxPanel.AddChild(this._graphCtxStatsText);

        var actRow = new WrapPanel();
        actRow.Orientation = Orientation.Horizontal;
        actRow.Spacing = 4.0f;
        actRow.AddChild(this.MakeTinyButton("+Node", "Add Node to Graph", "Theme.BgInput", "Theme.AccentHover", "graph_add_node"));
        actRow.AddChild(this.MakeTinyButton("Connect", "Connect Selected Nodes", "Theme.BgInput", "Theme.TextSecondary", "graph_connect"));
        actRow.AddChild(this.MakeTinyButton("Save & Compile", "Save & Compile Graph", "Theme.BgInput", "Theme.Success", "graph_save_compile"));
        this._graphCtxPanel.AddChild(actRow);

        this._graphCtxNodesTitle = this.MakeCtxSectionTitle(this.LocText("CtxGraphNodesTitle", "Graph Nodes"));
        this._graphCtxPanel.AddChild(this._graphCtxNodesTitle);

        var nodesCard = this.MakeCtxCardBorder();
        this._graphCtxNodesPanel = new StackPanel();
        this._graphCtxNodesPanel.Orientation = Orientation.Vertical;
        this._graphCtxNodesPanel.Spacing = 2.0f;
        nodesCard.Child = this._graphCtxNodesPanel;
        this._graphCtxPanel.AddChild(nodesCard);
    }

    private void BuildSequencerContextPanel() {
        this._seqCtxPanel = new StackPanel();
        this._seqCtxPanel.Orientation = Orientation.Vertical;
        this._seqCtxPanel.Spacing = 5.0f;
        this._seqCtxPanel.Visibility = Visibility.Collapsed;

        this._seqCtxStatsText = new TextBlock("Clip: MainTimeline | 0 tracks");
        this._seqCtxStatsText.FontSize = 10.5f;
        this.BindThemeForeground(this._seqCtxStatsText, "Theme.TextSecondary");
        this._seqCtxPanel.AddChild(this._seqCtxStatsText);

        var actRow = new WrapPanel();
        actRow.Orientation = Orientation.Horizontal;
        actRow.Spacing = 4.0f;
        actRow.AddChild(this.MakeTinyButton("Play", "Play Clip", "Theme.BgInput", "Theme.Success", "seq_play"));
        actRow.AddChild(this.MakeTinyButton("Pause", "Pause Clip", "Theme.BgInput", "Theme.Warning", "seq_pause"));
        actRow.AddChild(this.MakeTinyButton("Stop", "Stop & Rewind", "Theme.BgInput", "Theme.Danger", "seq_stop"));
        actRow.AddChild(this.MakeTinyButton("AutoKey", "Toggle Auto-Key", "Theme.BgInput", "Theme.AccentHover", "seq_toggle_autokey"));
        actRow.AddChild(this.MakeTinyButton("+Key", "Insert Keyframe", "Theme.BgInput", "Theme.TextSecondary", "seq_add_key"));
        actRow.AddChild(this.MakeTinyButton("Save", "Save Clip (.aseq)", "Theme.BgInput", "Theme.Success", "seq_save"));
        this._seqCtxPanel.AddChild(actRow);

        this._seqCtxTracksTitle = this.MakeCtxSectionTitle(this.LocText("CtxSeqTracksTitle", "Animation Tracks"));
        this._seqCtxPanel.AddChild(this._seqCtxTracksTitle);

        var trCard = this.MakeCtxCardBorder();
        this._seqCtxTracksPanel = new StackPanel();
        this._seqCtxTracksPanel.Orientation = Orientation.Vertical;
        this._seqCtxTracksPanel.Spacing = 2.0f;
        trCard.Child = this._seqCtxTracksPanel;
        this._seqCtxPanel.AddChild(trCard);
    }

    private void BuildSceneAssetContextPanel() {
        var self = this;
        this._sceneAssetCtxPanel = new StackPanel();
        this._sceneAssetCtxPanel.Orientation = Orientation.Vertical;
        this._sceneAssetCtxPanel.Spacing = 6.0f;
        this._sceneAssetCtxPanel.Visibility = Visibility.Collapsed;

        this._sceneAssetCtxInfo = new TextBlock("Scene / Prefab Asset");
        this._sceneAssetCtxInfo.FontSize = 11.0f;
        this.BindThemeForeground(this._sceneAssetCtxInfo, "Theme.TextSecondary");
        this._sceneAssetCtxPanel.AddChild(this._sceneAssetCtxInfo);

        var btnCol = new StackPanel();
        btnCol.Orientation = Orientation.Vertical;
        btnCol.Spacing = 4.0f;

        this._btnCtxOpenScene = this.MakeTinyButton(this.LocText("BtnOpenScene", "Open Scene"), "Load Scene in Viewport & Outliner", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnCtxOpenScene.Height = 26.0f;
        this._btnCtxOpenScene.Click += (object s, RoutedEventArgs e) => {
            if (self._sceneAssetCtxPath.Length > 0) {
                self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", self._sceneAssetCtxPath));
            }
        };

        this._btnCtxSpawnPrefab = this.MakeTinyButton(this.LocText("BtnSpawn", "+Spawn"), "Instantiate Prefab into Active Scene", "Theme.Success", "Theme.TextOnAccent", "");
        this._btnCtxSpawnPrefab.Height = 24.0f;
        this._btnCtxSpawnPrefab.Click += (object s, RoutedEventArgs e) => {
            if (self._sceneAssetCtxPath.Length > 0) {
                self.DispatchCommand("instantiate_prefab", self.EncodePayloadPair("assetPath", self._sceneAssetCtxPath));
            }
        };

        this._btnCtxIsolatePrefab = this.MakeTinyButton(this.LocText("BtnIsolate", "Isolate"), "Edit Prefab in Isolation Stage", "Theme.Purple", "Theme.TextOnAccent", "");
        this._btnCtxIsolatePrefab.Height = 24.0f;
        this._btnCtxIsolatePrefab.Click += (object s, RoutedEventArgs e) => {
            if (self._sceneAssetCtxPath.Length > 0) {
                self.DispatchCommand("enter_prefab_isolation", self.EncodePayloadPair("assetPath", self._sceneAssetCtxPath));
            }
        };

        this._btnCtxFindSceneRefs = this.MakeTinyButton(this.LocText("BtnRefs", "Refs"), "Inspect Asset References", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnCtxFindSceneRefs.Height = 24.0f;
        this._btnCtxFindSceneRefs.Click += (object s, RoutedEventArgs e) => {
            if (self._sceneAssetCtxPath.Length > 0) {
                self.DispatchCommand("inspect_asset_refs", self.EncodePayloadPair("assetPath", self._sceneAssetCtxPath));
            }
        };

        btnCol.AddChild(this._btnCtxOpenScene);
        btnCol.AddChild(this._btnCtxSpawnPrefab);
        btnCol.AddChild(this._btnCtxIsolatePrefab);
        btnCol.AddChild(this._btnCtxFindSceneRefs);
        this._sceneAssetCtxPanel.AddChild(btnCol);
    }

    public void HostShowContextInspector(string mode) {
        string m = mode == null ? "Entity" : mode;
        this._inspectedAssetKindUi = "None";
        this._rightContextModeUi = m;
        if (this.EntityInspectorPanel != null) { this.EntityInspectorPanel.Visibility = Visibility.Collapsed; }
        if (this.AssetInspectorHost != null) { this.AssetInspectorHost.Visibility = Visibility.Collapsed; }
        if (this.ContextInspectorHost != null) { this.ContextInspectorHost.Visibility = Visibility.Visible; }
        if (this._xamlCtxPanel != null) { this._xamlCtxPanel.Visibility = (m == "Xaml") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._scriptCtxPanel != null) { this._scriptCtxPanel.Visibility = (m == "Script") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._graphCtxPanel != null) { this._graphCtxPanel.Visibility = (m == "Graph") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._seqCtxPanel != null) { this._seqCtxPanel.Visibility = (m == "Sequencer") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._sceneAssetCtxPanel != null) { this._sceneAssetCtxPanel.Visibility = (m == "SceneAsset") ? Visibility.Visible : Visibility.Collapsed; }
    }

    public string HostGetRightContextMode() {
        return this._rightContextModeUi;
    }

    // ---- XAML Context Host APIs ----
    public void HostSetXamlContextHeader(string relPath, int elemCount, int selectedId) {
        this._xamlCtxSelectedId = selectedId;
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = "[XAML]"; }
        if (this._ctxInspPathText != null) {
            string p = relPath == null ? "" : relPath;
            this._ctxInspPathText.Text = p + " (" + EditorMath.IntToStr(elemCount) + ")";
        }
        if (relPath != null && relPath.Length > 0 && (this._xamlStatusDocName == null || this._xamlStatusDocName.Length == 0)) {
            this._xamlStatusDocName = relPath;
        }
        this._xamlStatusElemCount = elemCount;
        this.RefreshStatusBarForActiveContext();
    }

    public bool CanXamlTagAcceptChildren(string tag) {
        if (tag == null || tag.Length == 0) { return false; }
        return tag == "Grid" || tag == "StackPanel" || tag == "WrapPanel" ||
               tag == "Canvas" || tag == "DockPanel" || tag == "Border" ||
               tag == "ScrollViewer" || tag == "Viewbox" || tag == "Button" ||
               tag == "CheckBox" || tag == "RadioButton" || tag == "Label" ||
               tag == "ContentControl" || tag == "Popup" || tag == "Window" ||
               tag == "UserControl" || tag == "Page" || tag == "ControlTemplate" ||
               tag == "DataTemplate" || tag == "ListBox" || tag == "ComboBox" ||
               tag == "TreeView" || tag == "TreeViewItem" || tag == "ToolBar" ||
               tag == "Menu" || tag == "MenuItem" || tag == "TabControl" ||
               tag == "TabItem" || tag == "Expander" || tag == "GroupBox";
    }

    public bool IsXamlDomNodeOrDescendant(int ancestorId, int candidateId) {
        if (ancestorId < 0 || candidateId < 0) { return false; }
        if (ancestorId == candidateId) { return true; }
        if (this._xamlDomNodeIds == null || this._xamlDomNodeParents == null) { return false; }
        int cur = candidateId;
        int guard = 0;
        while (cur >= 0 && guard < 64) {
            if (cur == ancestorId) { return true; }
            int nextParent = -1;
            for (int i = 0; i < this._xamlDomNodeIds.Length; i += 1) {
                if (this._xamlDomNodeIds[i] == cur) {
                    nextParent = this._xamlDomNodeParents[i];
                    break;
                }
            }
            cur = nextParent;
            guard += 1;
        }
        return false;
    }

    public int CountXamlDomDirectChildren(int parentElemId) {
        if (this._xamlDomNodeParents == null) { return 0; }
        int cnt = 0;
        for (int i = 0; i < this._xamlDomNodeParents.Length; i += 1) {
            if (this._xamlDomNodeParents[i] == parentElemId) {
                cnt += 1;
            }
        }
        return cnt;
    }

    public void BeginXamlElementRenameSelected() {
        if (this._xamlDomNodeIds == null || this._xamlDomNodeIds.Length == 0) { return; }
        for (int i = 0; i < this._xamlDomNodeIds.Length; i += 1) {
            if (this._xamlDomNodeSelected[i]) {
                this.BeginXamlElementRename(this._xamlDomNodeIds[i]);
                return;
            }
        }
        if (this._xamlCtxSelectedId >= 0) {
            this.BeginXamlElementRename(this._xamlCtxSelectedId);
        }
    }

    public void BeginXamlElementRename(int elemId) {
        if (elemId < 0 || this._xamlDomNodeIds == null) { return; }
        string curNm = "";
        bool found = false;
        for (int i = 0; i < this._xamlDomNodeIds.Length; i += 1) {
            if (this._xamlDomNodeIds[i] == elemId) {
                curNm = this._xamlDomNodeNames[i] == null ? "" : this._xamlDomNodeNames[i];
                found = true;
                break;
            }
        }
        if (!found) { return; }
        this._renamingXamlElemId = elemId;
        this._renamingXamlOriginal = curNm;
        this._renamingXamlCommitSent = false;
        this.HostCommitXamlDomTree();
        if (this._xamlDomRenameBox != null) {
            this._xamlDomRenameBox.Focus();
            this._xamlDomRenameBox.SelectAll();
        }
    }

    public void CommitXamlElementRename() {
        if (this._renamingXamlElemId < 0 || this._renamingXamlCommitSent) { return; }
        int targetId = this._renamingXamlElemId;
        string nextName = (this._xamlDomRenameBox != null && this._xamlDomRenameBox.Text != null)
            ? this._xamlDomRenameBox.Text.Trim()
            : "";
        this._renamingXamlCommitSent = true;
        this._renamingXamlElemId = -1;
        this._xamlDomRenameBox = null;
        if (nextName != this._renamingXamlOriginal) {
            string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(targetId)) +
                         this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(targetId)) +
                         this.EncodePayloadPair("textPayload", nextName);
            this.DispatchCommand("xaml_rename_element", enc);
        } else {
            this.HostCommitXamlDomTree();
        }
        if (this.XamlDomTree != null) { this.XamlDomTree.Focus(); }
    }

    public void CancelXamlElementRename() {
        if (this._renamingXamlElemId < 0) { return; }
        this._renamingXamlCommitSent = true;
        this._renamingXamlElemId = -1;
        this._xamlDomRenameBox = null;
        this.HostCommitXamlDomTree();
        if (this.XamlDomTree != null) { this.XamlDomTree.Focus(); }
    }

    public bool IsXamlElementRenaming() {
        return this._renamingXamlElemId >= 0;
    }

    public void HostClearXamlDomTree() {
        this._xamlDomNodeIds = new int[0];
        this._xamlDomNodeParents = new int[0];
        this._xamlDomNodeTags = new string[0];
        this._xamlDomNodeNames = new string[0];
        this._xamlDomNodeSnippets = new string[0];
        this._xamlDomNodeLines = new int[0];
        this._xamlDomNodeSelected = new bool[0];
        this._xamlDomNodeVisible = new bool[0];
        this._xamlDomNodeLocked = new bool[0];
        this._xamlDomNodeNonVisual = new bool[0];
        this._xamlDomNodeChildCounts = new int[0];
    }

    public void HostAddXamlDomNode(int elemId, int parentId, string tagName, string xName, string snippet, int line1, bool isSel) {
        this.HostAddXamlDomNodeEx(elemId, parentId, tagName, xName, snippet, line1, isSel, true, false, false, 0);
    }

    public void HostAddXamlDomNodeEx(
        int elemId, int parentId, string tagName, string xName, string snippet,
        int line1, bool isSel, bool isVisible, bool isLocked, bool isNonVisual, int visualChildCount) {
        this._xamlDomNodeIds.Push(elemId);
        this._xamlDomNodeParents.Push(parentId);
        this._xamlDomNodeTags.Push(tagName == null ? "" : tagName);
        this._xamlDomNodeNames.Push(xName == null ? "" : xName);
        this._xamlDomNodeSnippets.Push(snippet == null ? "" : snippet);
        this._xamlDomNodeLines.Push(line1);
        this._xamlDomNodeSelected.Push(isSel);
        this._xamlDomNodeVisible.Push(isVisible);
        this._xamlDomNodeLocked.Push(isLocked);
        this._xamlDomNodeNonVisual.Push(isNonVisual);
        this._xamlDomNodeChildCounts.Push(visualChildCount);
    }

    public string GetSelectedXamlElementName() {
        if (this._xamlDomNodeIds == null) { return ""; }
        for (int i = 0; i < this._xamlDomNodeIds.Length; i += 1) {
            if (this._xamlDomNodeSelected[i] && this._xamlDomNodeNames[i] != null) {
                return this._xamlDomNodeNames[i];
            }
        }
        return "";
    }

    public void HostCommitXamlDomTree() {
        this._xamlDomItemHeaders = new UIElement[0];
        this._xamlDomItemIds = new int[0];
        this._xamlDomItemParentIds = new int[0];
        this._xamlDomItemTags = new string[0];
        this._xamlDomItemSiblingIndices = new int[0];
        this._xamlDomRenameBox = null;

        if (this.XamlDomTree == null) { return; }
        int oldCnt = this.XamlDomTree.ItemCount();
        var oldItems = new UIElement[0];
        for (int oi = 0; oi < oldCnt; oi += 1) {
            DependencyObject obox = this.XamlDomTree.GetItemBoxAt(oi);
            if (obox is UIElement) { oldItems.Push(obox as UIElement); }
        }
        this.XamlDomTree.ClearItems();
        for (int oi = 0; oi < oldItems.Length; oi += 1) {
            if (oldItems[oi] != null) { oldItems[oi].DisposeSubtree(); }
        }

        int totalNodes = this._xamlDomNodeIds != null ? this._xamlDomNodeIds.Length : 0;
        if (totalNodes == 0) {
            if (this._xamlObjectsSummaryText != null) { this._xamlObjectsSummaryText.Text = "0 elems"; }
            return;
        }

        int[] domSibIndices = new int[totalNodes];
        var sibCounters = new Dictionary<int, int>();
        int selCnt = 0;
        string primaryLabel = "";
        for (int i = 0; i < totalNodes; i += 1) {
            int pKey = this._xamlDomNodeParents[i];
            int sIdx = sibCounters.ContainsKey(pKey) ? sibCounters[pKey] : 0;
            domSibIndices[i] = sIdx;
            sibCounters[pKey] = sIdx + 1;
            if (this._xamlDomNodeSelected[i]) {
                selCnt += 1;
                if (primaryLabel.Length == 0) {
                    primaryLabel = (this._xamlDomNodeNames[i] != null && this._xamlDomNodeNames[i].Length > 0)
                        ? ("#" + this._xamlDomNodeNames[i])
                        : ("<" + this._xamlDomNodeTags[i] + ">");
                }
            }
        }
        this._xamlStatusElemCount = totalNodes;
        this._xamlStatusSelCount = selCnt;
        if (selCnt > 0) { this._xamlStatusPrimarySel = primaryLabel; }
        else { this._xamlStatusPrimarySel = ""; }
        this.RefreshStatusBarForActiveContext();

        string qFilter = this._xamlObjectsFilter == null ? "" : this._xamlObjectsFilter;
        var idxById = new Dictionary<int, int>();
        for (int i = 0; i < totalNodes; i += 1) {
            idxById[this._xamlDomNodeIds[i]] = i;
        }

        bool[] includeNode = new bool[totalNodes];
        int visibleCount = 0;
        for (int i = 0; i < totalNodes; i += 1) {
            bool isNonVis = (this._xamlDomNodeNonVisual != null && i < this._xamlDomNodeNonVisual.Length) ? this._xamlDomNodeNonVisual[i] : false;
            if (isNonVis && !this._xamlShowNonVisualNodes && !this._xamlDomNodeSelected[i]) {
                includeNode[i] = false;
                continue;
            }
            if (qFilter.Length == 0) {
                includeNode[i] = true;
            } else {
                string tagL = this._xamlDomNodeTags[i].ToLower();
                string nmL = this._xamlDomNodeNames[i].ToLower();
                string snL = this._xamlDomNodeSnippets[i].ToLower();
                includeNode[i] = tagL.Contains(qFilter) || nmL.Contains(qFilter) || snL.Contains(qFilter);
            }
        }
        if (qFilter.Length > 0) {
            for (int i = 0; i < totalNodes; i += 1) {
                if (!includeNode[i]) { continue; }
                int pid = this._xamlDomNodeParents[i];
                int guard = 0;
                while (pid >= 0 && guard < 32 && idxById.ContainsKey(pid)) {
                    int pIdx = idxById[pid];
                    includeNode[pIdx] = true;
                    pid = this._xamlDomNodeParents[pIdx];
                    guard += 1;
                }
            }
        }
        for (int i = 0; i < totalNodes; i += 1) {
            if (includeNode[i]) { visibleCount += 1; }
        }
        if (this._xamlObjectsSummaryText != null) {
            this._xamlObjectsSummaryText.Text = EditorMath.IntToStr(visibleCount) + (visibleCount == 1 ? " elem" : " elems");
        }

        var self = this;
        var map = new Dictionary<int, TreeViewItem>();
        for (int i = 0; i < totalNodes; i += 1) {
            if (!includeNode[i]) { continue; }
            int eid = this._xamlDomNodeIds[i];
            int capId = eid;
            int capParentId = this._xamlDomNodeParents[i];
            int capSibIdx = domSibIndices[i];
            string tag = this._xamlDomNodeTags[i];
            string capTag = tag;
            string xnm = this._xamlDomNodeNames[i];
            string capName = xnm == null ? "" : xnm;
            string snip = this._xamlDomNodeSnippets[i];
            int line1 = this._xamlDomNodeLines[i];
            bool sel = this._xamlDomNodeSelected[i];
            bool isVis = (this._xamlDomNodeVisible != null && i < this._xamlDomNodeVisible.Length) ? this._xamlDomNodeVisible[i] : true;
            bool isLck = (this._xamlDomNodeLocked != null && i < this._xamlDomNodeLocked.Length) ? this._xamlDomNodeLocked[i] : false;
            bool isNonVis = (this._xamlDomNodeNonVisual != null && i < this._xamlDomNodeNonVisual.Length) ? this._xamlDomNodeNonVisual[i] : false;
            int childCnt = (this._xamlDomNodeChildCounts != null && i < this._xamlDomNodeChildCounts.Length) ? this._xamlDomNodeChildCounts[i] : 0;

            string iconKey = "xaml";
            if (tag == "Grid") { iconKey = "layout_grid"; }
            else if (tag == "StackPanel" || tag == "WrapPanel" || tag == "DockPanel") { iconKey = "widget_stack"; }
            else if (tag == "Button") { iconKey = "widget_btn"; }
            else if (tag == "TextBlock" || tag == "TextBox") { iconKey = "widget_text"; }
            else if (tag == "Border" || tag == "Rectangle" || tag == "Ellipse") { iconKey = "shape_rect"; }
            else if (tag == "Image" || tag == "RenderTargetView") { iconKey = "media_img"; }

            var tvi = new TreeViewItem();
            var hdr = new StackPanel();
            hdr.Orientation = Orientation.Horizontal;
            hdr.Spacing = 3.0f;
            hdr.Height = 22.0f;
            if (!isVis) { hdr.Opacity = 0.55f; }

            if (!isNonVis) {
                var eyeBtn = new Button();
                eyeBtn.Width = 17.0f;
                eyeBtn.Height = 17.0f;
                eyeBtn.Padding = new Thickness(0.0f);
                eyeBtn.CornerRadius = new CornerRadius(3.0f);
                eyeBtn.BorderThickness = new Thickness(0.0f);
                eyeBtn.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(eyeBtn, "Theme.Transparent");
                this.MarkButtonLocalChrome(eyeBtn);
                this.SetPureIconButtonContent(eyeBtn, isVis ? "eye" : "eye_off",
                    !isVis ? "Theme.Warning" : (sel ? "Theme.TextOnAccent" : "Theme.TextMuted"), 10.5f);
                eyeBtn.SetToolTip(isVis ? "Hide Element (Visibility=Collapsed)" : "Show Element (Visibility=Visible)");
                eyeBtn.Click += (object s, RoutedEventArgs e) => {
                    string encVis = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                    self.DispatchCommand("xaml_toggle_element_visibility", encVis);
                    e.Handled = true;
                };
                hdr.AddChild(eyeBtn);

                var lockBtn = new Button();
                lockBtn.Width = 17.0f;
                lockBtn.Height = 17.0f;
                lockBtn.Padding = new Thickness(0.0f);
                lockBtn.CornerRadius = new CornerRadius(3.0f);
                lockBtn.BorderThickness = new Thickness(0.0f);
                lockBtn.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(lockBtn, "Theme.Transparent");
                this.MarkButtonLocalChrome(lockBtn);
                this.SetPureIconButtonContent(lockBtn, isLck ? "lock" : "unlock",
                    isLck ? "Theme.Warning" : (sel ? "Theme.TextOnAccent" : "Theme.TextMuted"), 10.0f);
                lockBtn.SetToolTip(isLck ? "Unlock Artboard Move/Resize" : "Lock Artboard Move/Resize");
                lockBtn.Click += (object s, RoutedEventArgs e) => {
                    string encLck = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                    self.DispatchCommand("xaml_toggle_element_locked", encLck);
                    e.Handled = true;
                };
                hdr.AddChild(lockBtn);
            }

            hdr.AddChild(this.MakeVectorIcon(iconKey, 11.5f, sel ? "Theme.TextOnAccent" : (isNonVis ? "Theme.TextMuted" : "Theme.AccentHover")));

            var tagTb = new TextBlock("<" + tag + ">");
            tagTb.FontSize = 11.0f;
            tagTb.FontWeight = sel ? "Bold" : "Normal";
            this.BindThemeForeground(tagTb, sel ? "Theme.TextOnAccent" : (isNonVis ? "Theme.TextMuted" : "Theme.TextPrimary"));
            tagTb.VerticalAlignment = VerticalAlignment.Center;
            hdr.AddChild(tagTb);

            if (this._renamingXamlElemId == eid) {
                var renBox = new TextBox();
                renBox.MinWidth = 0.0f;
                renBox.MinHeight = 0.0f;
                renBox.Text = capName;
                renBox.PlaceholderText = "x:Name...";
                renBox.Width = 112.0f;
                renBox.Height = 19.0f;
                renBox.FontSize = 10.5f;
                renBox.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
                renBox.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
                renBox.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        self.CommitXamlElementRename();
                        ke.Handled = true;
                    } else if (ke.Key == KeyCode.Escape) {
                        self.CancelXamlElementRename();
                        ke.Handled = true;
                    }
                };
                renBox.LostFocus += (object s, RoutedEventArgs re) => {
                    if (self._renamingXamlElemId == capId && !self._renamingXamlCommitSent) {
                        self.CommitXamlElementRename();
                    }
                };
                this._xamlDomRenameBox = renBox;
                hdr.AddChild(renBox);
            } else {
                if (xnm.Length > 0) {
                    var nmTb = new TextBlock("#" + xnm);
                    nmTb.FontSize = 10.5f;
                    nmTb.FontWeight = "SemiBold";
                    nmTb.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
                    this.BindThemeForeground(nmTb, sel ? "Theme.TextOnAccent" : "Theme.AccentHover");
                    nmTb.VerticalAlignment = VerticalAlignment.Center;
                    hdr.AddChild(nmTb);
                }

                if (snip.Length > 0) {
                    string shortSnip = snip.Length > 16 ? (snip.Substring(0, 14) + "…") : snip;
                    var snTb = new TextBlock("\"" + shortSnip + "\"");
                    snTb.FontSize = 10.0f;
                    this.BindThemeForeground(snTb, sel ? "Theme.TextOnAccent" : "Theme.TextMuted");
                    snTb.VerticalAlignment = VerticalAlignment.Center;
                    hdr.AddChild(snTb);
                }
            }

            if (childCnt > 0) {
                var cntTb = new TextBlock("(" + EditorMath.IntToStr(childCnt) + ")");
                cntTb.FontSize = 9.5f;
                this.BindThemeForeground(cntTb, sel ? "Theme.TextOnAccent" : "Theme.TextMuted");
                cntTb.VerticalAlignment = VerticalAlignment.Center;
                hdr.AddChild(cntTb);
            }

            hdr.SetToolTip("<" + tag + ">" + (xnm.Length > 0 ? (" x:Name=\"" + xnm + "\"") : "") + "  (Ln " + EditorMath.IntToStr(line1) + ") — Drag to Reparent/Reorder, F2 to Rename");

            var nodeMenu = new ContextMenu();
            this.PrepareCleanContextMenu(nodeMenu);

            var miAddChild = new MenuItem("Insert Child Control... (Ctrl+Space)");
            miAddChild.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.OpenXamlQuickInsertPopup();
            };
            nodeMenu.AddItem(miAddChild);

            var miRename = new MenuItem("Rename x:Name (F2)");
            miRename.Click += (object s, RoutedEventArgs e) => {
                self.BeginXamlElementRename(capId);
            };
            nodeMenu.AddItem(miRename);

            var miEditTpl = new MenuItem("Edit Template → Edit a Copy...");
            miEditTpl.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                string tEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("textPayload", capTag + "TemplateStyle");
                self.DispatchCommand("xaml_edit_template_copy", tEnc);
            };
            nodeMenu.AddItem(miEditTpl);

            var miExtStyle = new MenuItem("Extract Element to Style...");
            miExtStyle.Click += (object s, RoutedEventArgs e) => {
                string sKey = (capName.Length > 0 ? capName : capTag) + "Style";
                string stEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                               self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                               self.EncodePayloadPair("textPayload", sKey);
                self.DispatchCommand("xaml_extract_style", stEnc);
            };
            nodeMenu.AddItem(miExtStyle);

            nodeMenu.AddItem(new Separator());

            var miDup = new MenuItem("Duplicate Element (Ctrl+D)");
            miDup.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_duplicate_selected", "");
            };
            nodeMenu.AddItem(miDup);

            var miUp = new MenuItem("Move Up in Parent (▲)");
            miUp.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_reorder_selected", self.EncodePayloadPair("extra.delta", "-1"));
            };
            nodeMenu.AddItem(miUp);

            var miDown = new MenuItem("Move Down in Parent (▼)");
            miDown.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_reorder_selected", self.EncodePayloadPair("extra.delta", "1"));
            };
            nodeMenu.AddItem(miDown);

            var miWrapG = new MenuItem("Wrap in <Grid> (Ctrl+G)");
            miWrapG.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "Grid"));
            };
            nodeMenu.AddItem(miWrapG);

            var miWrapS = new MenuItem("Wrap in <StackPanel>");
            miWrapS.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "StackPanel"));
            };
            nodeMenu.AddItem(miWrapS);

            var miUnwrap = new MenuItem("Unwrap Container (Ctrl+Shift+G)");
            miUnwrap.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_unwrap_selected", "");
            };
            nodeMenu.AddItem(miUnwrap);

            var miDel = new MenuItem("Delete Element (Del)");
            miDel.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_delete_selected", "");
            };
            nodeMenu.AddItem(miDel);

            hdr.ContextMenu = nodeMenu;

            this._xamlDomItemHeaders.Push(hdr);
            this._xamlDomItemIds.Push(eid);
            this._xamlDomItemParentIds.Push(capParentId);
            this._xamlDomItemTags.Push(capTag);
            this._xamlDomItemSiblingIndices.Push(capSibIdx);

            tvi.SetHeader(hdr);
            bool collapsed = (this._xamlDomCollapsed != null && this._xamlDomCollapsed.ContainsKey(eid) && this._xamlDomCollapsed[eid]);
            tvi.IsExpanded = (qFilter.Length > 0) ? true : !collapsed;
            tvi.IsSelected = sel;
            if (sel) { this.BindThemeBackground(tvi, "Theme.BgSelected"); }
            tvi.Expanded += (object s, RoutedEventArgs e) => {
                if (self._xamlDomCollapsed != null) { self._xamlDomCollapsed[capId] = false; }
            };
            tvi.Collapsed += (object s, RoutedEventArgs e) => {
                if (self._xamlDomCollapsed != null) { self._xamlDomCollapsed[capId] = true; }
            };
            hdr.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (self._renamingXamlElemId == capId || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                    return;
                }
                self._lastInteractedPaneId = "xaml_objects";
                bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
                bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
                if (capParentId >= 0) {
                    self._pendingXamlDomClickId = capId;
                    self._pendingXamlDomClickCtrl = ctrl;
                    self._pendingXamlDomClickShift = shift;
                    string dragLbl = "<" + capTag + ">" + (capName.Length > 0 ? (" #" + capName) : "");
                    self.BeginDragCandidate("xaml_dom_node", "xaml_objects", capId, "", "", dragLbl, e.X, e.Y);
                } else {
                    string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                 self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                 self.EncodePayloadPair("extra.ctrlToggle", ctrl ? "1" : "0") +
                                 self.EncodePayloadPair("extra.shiftRange", shift ? "1" : "0");
                    self.DispatchCommand("xaml_select_element", enc);
                }
                e.Handled = true;
            };
            map[eid] = tvi;
        }
        for (int i = 0; i < totalNodes; i += 1) {
            int eid = this._xamlDomNodeIds[i];
            int pid = this._xamlDomNodeParents[i];
            if (!map.ContainsKey(eid)) { continue; }
            if (pid >= 0 && map.ContainsKey(pid)) {
                map[pid].AddItem(map[eid]);
            } else {
                this.XamlDomTree.AddItem(map[eid]);
            }
        }
    }

    public void HostClearXamlElementProps() {
        this._xamlPropNames = new string[0];
        this._xamlPropVals = new string[0];
        this._xamlPropExplicit = new bool[0];
        this._xamlPropSourceKinds = new int[0];
        if (this._xamlPropsPanel != null) {
            this.ClearPanelChildrenSafely(this._xamlPropsPanel);
        }
    }

    public void HostAddXamlElementProp(string attrName, string attrVal, bool isExisting) {
        this.HostAddXamlElementPropEx(attrName, attrVal, isExisting, isExisting ? 1 : 0);
    }

    public void HostCommitXamlElementProps(string tagName, int elemId, int line1) {
        this._xamlCtxSelectedId = elemId;
        if (this._xamlCtxSelInfo != null) {
            if (elemId >= 0) {
                this._xamlCtxSelInfo.Text = "<" + (tagName == null ? "" : tagName) + "> (id=" + EditorMath.IntToStr(elemId) + ", Ln " + EditorMath.IntToStr(line1) + ")";
            } else {
                this._xamlCtxSelInfo.Text = "(No element selected)";
            }
        }
        this.RebuildBlendXamlInspector(tagName == null ? "" : tagName, elemId, line1);
    }

    // ---- Script Context Host APIs ----
    public void HostSetScriptContextHeader(string relPath, string langTag, int lineCount, int charCount, int diagCount) {
        string lt = (langTag == "cs") ? "[.CS]" : "[.RS]";
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = lt; }
        if (this._ctxInspPathText != null) { this._ctxInspPathText.Text = relPath == null ? "" : relPath; }
        if (this._scriptCtxStatsText != null) {
            this._scriptCtxStatsText.Text = EditorMath.IntToStr(lineCount) + " lines | " +
                                            EditorMath.IntToStr(charCount) + " chars | " +
                                            EditorMath.IntToStr(diagCount) + " diagnostics";
        }
    }

    public void HostClearScriptOutline() {
        this._scrSymKinds = new string[0];
        this._scrSymNames = new string[0];
        this._scrSymLines = new int[0];
        if (this._scriptOutlinePanel != null) { this.ClearPanelChildrenSafely(this._scriptOutlinePanel); }
    }

    public void HostAddScriptSymbol(string kind, string symName, int line1) {
        this._scrSymKinds.Push(kind == null ? "sym" : kind);
        this._scrSymNames.Push(symName == null ? "" : symName);
        this._scrSymLines.Push(line1);
    }

    public void HostCommitScriptOutline() {
        if (this._scriptOutlinePanel == null) { return; }
        this.ClearPanelChildrenSafely(this._scriptOutlinePanel);
        var self = this;
        if (this._scrSymNames.Length == 0) {
            var emptyTb = new TextBlock(this.LocText("CtxNoSymbols", "No symbols detected"));
            emptyTb.FontSize = 10.5f;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            this._scriptOutlinePanel.AddChild(emptyTb);
            return;
        }
        for (int i = 0; i < this._scrSymNames.Length; i += 1) {
            string kind = this._scrSymKinds[i];
            string nm = this._scrSymNames[i];
            int ln = this._scrSymLines[i];
            int capLn = ln;
            var btn = new Button();
            btn.SetContent("[" + kind + "] " + nm + "  (L" + EditorMath.IntToStr(ln) + ")");
            btn.Height = 22.0f;
            btn.FontSize = 10.5f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(3.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, "Theme.BgInput");
            this.BindThemeForeground(btn, kind == "class" ? "Theme.AccentHover" : "Theme.TextSecondary");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("code_goto_line", self.EncodePayloadPair("codeLine", EditorMath.IntToStr(capLn)));
            };
            this._scriptOutlinePanel.AddChild(btn);
        }
    }

    public void HostClearScriptDiagnostics() {
        this._scrDiagLines = new int[0];
        this._scrDiagCols = new int[0];
        this._scrDiagMsgs = new string[0];
        if (this._scriptDiagPanel != null) { this.ClearPanelChildrenSafely(this._scriptDiagPanel); }
    }

    public void HostAddScriptDiagnostic(int line1, int col1, string msg) {
        this._scrDiagLines.Push(line1);
        this._scrDiagCols.Push(col1);
        this._scrDiagMsgs.Push(msg == null ? "" : msg);
    }

    public void HostCommitScriptDiagnostics() {
        if (this._scriptDiagPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._scriptDiagPanel);
        var self = this;
        if (this._scrDiagMsgs.Length == 0) {
            var okTb = new TextBlock(this.LocText("CtxNoDiagnostics", "No errors or warnings"));
            okTb.FontSize = 10.5f;
            this.BindThemeForeground(okTb, "Theme.Success");
            this._scriptDiagPanel.AddChild(okTb);
            return;
        }
        for (int i = 0; i < this._scrDiagMsgs.Length; i += 1) {
            int ln = this._scrDiagLines[i];
            int col = this._scrDiagCols[i];
            string msg = this._scrDiagMsgs[i];
            int capLn = ln;
            int capCol = col;
            var btn = new Button();
            btn.SetContent("L" + EditorMath.IntToStr(ln) + ":" + EditorMath.IntToStr(col) + " " + msg);
            btn.Height = 22.0f;
            btn.FontSize = 10.5f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(3.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.Danger");
            this.BindThemeBackground(btn, "Theme.BgInput");
            this.BindThemeForeground(btn, "Theme.Danger");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("codeLine", EditorMath.IntToStr(capLn)) +
                             self.EncodePayloadPair("codeCol", EditorMath.IntToStr(capCol));
                self.DispatchCommand("code_goto_line", enc);
            };
            this._scriptDiagPanel.AddChild(btn);
        }
    }

    public void HostClearScriptEntityRefs() {
        this._scrRefEntIds = new int[0];
        this._scrRefEntNames = new string[0];
        this._scrRefTypeNames = new string[0];
        if (this._scriptRefsPanel != null) { this.ClearPanelChildrenSafely(this._scriptRefsPanel); }
    }

    public void HostAddScriptEntityRef(int entityId, string entityName, string scriptType) {
        this._scrRefEntIds.Push(entityId);
        this._scrRefEntNames.Push(entityName == null ? "" : entityName);
        this._scrRefTypeNames.Push(scriptType == null ? "" : scriptType);
    }

    public void HostCommitScriptEntityRefs() {
        if (this._scriptRefsPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._scriptRefsPanel);
        var self = this;
        if (this._scrRefEntIds.Length == 0) {
            var noneTb = new TextBlock(this.LocText("CtxNoEntityRefs", "Not attached to any entity in active scene"));
            noneTb.FontSize = 10.5f;
            this.BindThemeForeground(noneTb, "Theme.TextMuted");
            this._scriptRefsPanel.AddChild(noneTb);
            return;
        }
        for (int i = 0; i < this._scrRefEntIds.Length; i += 1) {
            int eid = this._scrRefEntIds[i];
            int capEid = eid;
            string enm = this._scrRefEntNames[i];
            string st = this._scrRefTypeNames[i];
            var btn = new Button();
            btn.SetContent("#" + EditorMath.IntToStr(eid) + " " + enm + " (" + st + ")");
            btn.Height = 22.0f;
            btn.FontSize = 10.5f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(3.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, "Theme.BgInput");
            this.BindThemeForeground(btn, "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("select_entity", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capEid)));
                if (self.MainDock != null) { self.MainDock.ActivatePane("viewport"); }
            };
            this._scriptRefsPanel.AddChild(btn);
        }
    }

    // ---- Graph Context Host APIs ----
    public void HostSetGraphContextHeader(string relPath, string domainLabel, int nodeCount, int linkCount) {
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = "[" + (domainLabel == null ? "GRAPH" : domainLabel) + "]"; }
        if (this._ctxInspPathText != null) { this._ctxInspPathText.Text = relPath == null ? "" : relPath; }
        if (this._graphCtxStatsText != null) {
            this._graphCtxStatsText.Text = "Domain: " + (domainLabel == null ? "FSM" : domainLabel) +
                                           " | " + EditorMath.IntToStr(nodeCount) + " nodes | " +
                                           EditorMath.IntToStr(linkCount) + " links";
        }
    }

    public void HostClearGraphContextNodes() {
        this._gCtxNodeIds = new string[0];
        this._gCtxNodeTitles = new string[0];
        this._gCtxNodeCats = new string[0];
        this._gCtxNodeInitials = new bool[0];
        if (this._graphCtxNodesPanel != null) { this.ClearPanelChildrenSafely(this._graphCtxNodesPanel); }
    }

    public void HostAddGraphContextNode(string id, string title, string category, bool isInitial) {
        this._gCtxNodeIds.Push(id == null ? "" : id);
        this._gCtxNodeTitles.Push(title == null ? "" : title);
        this._gCtxNodeCats.Push(category == null ? "" : category);
        this._gCtxNodeInitials.Push(isInitial);
    }

    public void HostCommitGraphContextNodes() {
        if (this._graphCtxNodesPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._graphCtxNodesPanel);
        var self = this;
        for (int i = 0; i < this._gCtxNodeIds.Length; i += 1) {
            string nid = this._gCtxNodeIds[i];
            string title = this._gCtxNodeTitles[i];
            string cat = this._gCtxNodeCats[i];
            bool init = this._gCtxNodeInitials[i];
            string capId = nid;
            var btn = new Button();
            btn.SetContent((init ? "* " : "") + title + " [" + cat + "]");
            btn.Height = 22.0f;
            btn.FontSize = 10.5f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(3.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, "Theme.BgInput");
            this.BindThemeForeground(btn, init ? "Theme.AccentHover" : "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("graphNodeId", capId) +
                             self.EncodePayloadPair("extra.selectedIds", capId);
                self.DispatchCommand("graph_select_nodes", enc);
            };
            this._graphCtxNodesPanel.AddChild(btn);
        }
    }

    // ---- Sequencer Context Host APIs ----
    public void HostSetSequencerContextHeader(string relPath, float curTime, float duration, bool isPlaying, bool autoKey, int trackCount, int keyCount) {
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = "[SEQ]"; }
        if (this._ctxInspPathText != null) { this._ctxInspPathText.Text = relPath == null ? "" : relPath; }
        if (this._seqCtxStatsText != null) {
            this._seqCtxStatsText.Text = this.FloatToStr(curTime) + "s / " + this.FloatToStr(duration) + "s | " +
                                         (isPlaying ? "PLAYING" : "PAUSED") + " | AutoKey=" + (autoKey ? "ON" : "OFF") +
                                         " | " + EditorMath.IntToStr(trackCount) + " tracks, " + EditorMath.IntToStr(keyCount) + " keys";
        }
    }

    public void HostClearSequencerContextTracks() {
        this._seqCtxTrackIndices = new int[0];
        this._seqCtxTrackEntIds = new int[0];
        this._seqCtxTrackLabels = new string[0];
        this._seqCtxTrackKeyCounts = new int[0];
        this._seqCtxTrackActives = new bool[0];
        if (this._seqCtxTracksPanel != null) { this.ClearPanelChildrenSafely(this._seqCtxTracksPanel); }
    }

    public void HostAddSequencerContextTrack(int trackIdx, int entId, string label, int keyCount, bool isActive) {
        this._seqCtxTrackIndices.Push(trackIdx);
        this._seqCtxTrackEntIds.Push(entId);
        this._seqCtxTrackLabels.Push(label == null ? "" : label);
        this._seqCtxTrackKeyCounts.Push(keyCount);
        this._seqCtxTrackActives.Push(isActive);
    }

    public void HostCommitSequencerContextTracks() {
        if (this._seqCtxTracksPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._seqCtxTracksPanel);
        var self = this;
        for (int i = 0; i < this._seqCtxTrackIndices.Length; i += 1) {
            int tidx = this._seqCtxTrackIndices[i];
            int capIdx = tidx;
            string lbl = this._seqCtxTrackLabels[i];
            int kc = this._seqCtxTrackKeyCounts[i];
            bool act = this._seqCtxTrackActives[i];
            var btn = new Button();
            btn.SetContent(lbl + " (" + EditorMath.IntToStr(kc) + " keys)");
            btn.Height = 22.0f;
            btn.FontSize = 10.5f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(3.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, act ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(btn, act ? "Theme.TextOnAccent" : "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("seq_select_track", self.EncodePayloadPair("extra.trackIdx", EditorMath.IntToStr(capIdx)));
            };
            this._seqCtxTracksPanel.AddChild(btn);
        }
    }

    // ---- Scene / Prefab Asset Context Host API ----
    public void HostSetSceneAssetContext(string relPath, bool isPrefab, bool isActiveScene) {
        this._sceneAssetCtxPath = relPath == null ? "" : relPath;
        this._sceneAssetCtxIsPrefab = isPrefab;
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = isPrefab ? "[PREFAB]" : "[SCENE]"; }
        if (this._ctxInspPathText != null) { this._ctxInspPathText.Text = this._sceneAssetCtxPath; }
        if (this._sceneAssetCtxInfo != null) {
            this._sceneAssetCtxInfo.Text = (isPrefab ? "Prefab Asset: " : "Scene Asset: ") + this._sceneAssetCtxPath +
                                           (isActiveScene ? " (Currently Active)" : "");
        }
        if (this._btnCtxSpawnPrefab != null) {
            this._btnCtxSpawnPrefab.Visibility = isPrefab ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnCtxIsolatePrefab != null) {
            this._btnCtxIsolatePrefab.Visibility = isPrefab ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    private void ApplyLocalizedContextInspectorUi() {
        if (this._btnCtxInspBack != null) {
            this.SetDualIconButtonContent(this._btnCtxInspBack, "exit_iso", "BtnBackToEntity", "Entity", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
            this._btnCtxInspBack.SetToolTip(this.LocText("TipBackToEntity", "Switch Inspector Back to Selected Entity"));
        }
        if (this._xamlCtxTreeTitle != null) { this._xamlCtxTreeTitle.Text = this.LocText("CtxXamlTreeTitle", "XAML Visual Tree"); }
        if (this._xamlCtxPropsTitle != null) { this._xamlCtxPropsTitle.Text = this.LocText("CtxXamlPropsTitle", "Element Properties"); }
        if (this._scriptCtxOutlineTitle != null) { this._scriptCtxOutlineTitle.Text = this.LocText("CtxScriptOutlineTitle", "Symbols & Outline"); }
        if (this._scriptCtxDiagsTitle != null) { this._scriptCtxDiagsTitle.Text = this.LocText("CtxScriptDiagsTitle", "Diagnostics"); }
        if (this._scriptCtxRefsTitle != null) { this._scriptCtxRefsTitle.Text = this.LocText("CtxScriptRefsTitle", "Attached Entities"); }
        if (this._graphCtxNodesTitle != null) { this._graphCtxNodesTitle.Text = this.LocText("CtxGraphNodesTitle", "Graph Nodes"); }
        if (this._seqCtxTracksTitle != null) { this._seqCtxTracksTitle.Text = this.LocText("CtxSeqTracksTitle", "Animation Tracks"); }
        if (this._btnCtxOpenScene != null) { this._btnCtxOpenScene.SetContent(this.LocText("BtnOpenScene", "Open Scene")); }
        if (this._btnCtxSpawnPrefab != null) { this._btnCtxSpawnPrefab.SetContent(this.LocText("BtnSpawn", "+Spawn")); }
        if (this._btnCtxIsolatePrefab != null) { this._btnCtxIsolatePrefab.SetContent(this.LocText("BtnIsolate", "Isolate")); }
        if (this._btnCtxFindSceneRefs != null) { this._btnCtxFindSceneRefs.SetContent(this.LocText("BtnRefs", "Refs")); }
    }
}
