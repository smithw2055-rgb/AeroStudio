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
    public bool[] _xamlDomNodeDesignHidden;
    public bool[] _xamlDomNodeHasBinding;
    public bool[] _xamlDomNodeHasTemplate;
    public bool _xamlShowNonVisualNodes = false;
    public Dictionary<int, bool> _xamlDomCollapsed;
    public int _xamlCtxSelectedId = -1;
    public UIElement[] _xamlDomItemHeaders;
    public int[] _xamlOutlineDepths;
    private int _xamlOutlineRevealId = -1;
    private int _xamlOutlineRevealFrames = 0;
    private ScrollViewer _xamlOutlineViewport;
    private float _xamlOutlineViewportWidth = -1.0f;
    public TreeViewItem[] _xamlDomItemTvis;
    public Path[] _xamlDomItemIcons;
    public string[] _xamlDomItemIconNames;
    public TextBlock[] _xamlDomItemTagTexts;
    public TextBlock[] _xamlDomItemNameTexts;
    public TextBlock[] _xamlDomItemSnipTexts;
    public TextBlock[] _xamlDomItemCntTexts;
    public StackPanel[] _xamlDomItemGutters;
    public bool[] _xamlDomItemVisFlags;
    public bool[] _xamlDomItemLockFlags;
    public bool[] _xamlDomItemNonVisualFlags;
    public int[] _xamlDomItemIds;
    public int[] _xamlDomItemParentIds;
    public string[] _xamlDomItemTags;
    public int[] _xamlDomItemSiblingIndices;
    public ContextMenu _xamlDomNodeMenu;
    public int _xamlDomMenuElemId = -1;
    public string _xamlDomMenuTag = "";
    public string _xamlDomMenuName = "";
    public int _renamingXamlElemId = -1;
    public string _renamingXamlOriginal = "";
    public bool _renamingXamlCommitSent = false;
    public TextBox _xamlDomRenameBox;

    // 2. Script Context Panel (.rs / .cs)
    private StackPanel _scriptCtxPanel;
    private TextBlock _scriptCtxStatsText;
    private TextBlock _scriptCtxDiagsTitle;
    private TextBlock _scriptCtxRefsTitle;
    private StackPanel _scriptDiagPanel;
    private StackPanel _scriptRefsPanel;
    public Border _scriptRefsCard;
    public Button _btnScriptCtxDiagBadge;
    private Button _btnCtxScriptSave;
    private Button _btnCtxScriptFormat;
    private Button _btnCtxScriptComplete;
    private string[] _scrSymKinds;
    private string[] _scrSymNames;
    private string[] _scrSymDetails;
    private string[] _scrSymVis;
    private int[] _scrSymDepths;
    private int[] _scrSymLines;
    private int[] _scrDiagLines;
    private int[] _scrDiagCols;
    private string[] _scrDiagMsgs;
    private int[] _scrRefEntIds;
    private string[] _scrRefEntNames;
    private string[] _scrRefTypeNames;
    internal TextBlock _scriptCtxExportsTitle;
    internal StackPanel _scriptExportsPanel;

    // 3. Visual Graph Overview Context Panel
    private StackPanel _graphCtxPanel;
    private TextBlock _graphCtxStatsText;
    private TextBlock _graphCtxNodesTitle;
    private StackPanel _graphCtxNodesPanel;
    internal TextBlock _graphCtxSummaryTitle;
    internal StackPanel _graphSummaryPanel;
    internal string _graphCtxDomainUi = "FSM";
    internal int _graphCtxNodeCountUi = 0;
    internal int _graphCtxLinkCountUi = 0;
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
        this._xamlDomMenuElemId = -1;
        this._xamlDomMenuTag = "";
        this._xamlDomMenuName = "";
        this._graphCtxDomainUi = "FSM";
        this._graphCtxNodeCountUi = 0;
        this._graphCtxLinkCountUi = 0;
        this._sceneAssetCtxPath = "";
        this._sceneAssetCtxIsPrefab = false;
        this._scrSymKinds = new string[0];
        this._scrSymNames = new string[0];
        this._scrSymDetails = new string[0];
        this._scrSymVis = new string[0];
        this._scrSymDepths = new int[0];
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

        this._btnCtxInspBack = this.MakeInspectorActionButton("chevron_left", 
            this.GetInspectorBackButtonLabel(),
            this.LocText("TipBackToEntity", "Switch Inspector Back to Selected Entity"),
            "Theme.BgInput", "Theme.AccentHover", "show_entity_inspector");

        var badgePill = new Border();
        badgePill.CornerRadius = new CornerRadius(3.0f);
        badgePill.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        badgePill.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(badgePill, "Theme.AccentSubtle");
        this._ctxInspBadge = new TextBlock("CTX");
        this._ctxInspBadge.FontSize = 11.5f;
        this._ctxInspBadge.FontWeight = "SemiBold";
        this.BindThemeForeground(this._ctxInspBadge, "Theme.AccentHover");
        this._ctxInspBadge.VerticalAlignment = VerticalAlignment.Center;
        badgePill.Child = this._ctxInspBadge;

        this._ctxInspPathText = new TextBlock("");
        this._ctxInspPathText.FontSize = 12.0f;
        this.BindThemeForeground(this._ctxInspPathText, "Theme.TextPrimary");
        this._ctxInspPathText.VerticalAlignment = VerticalAlignment.Center;

        hdrRow.AddChild(this._btnCtxInspBack);
        hdrRow.AddChild(badgePill);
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
        tb.FontSize = 12.0f;
        tb.FontWeight = "SemiBold";
        tb.Margin = new Thickness(1.0f, 5.0f, 0.0f, 2.0f);
        this.BindThemeForeground(tb, "Theme.TextPrimary");
        return tb;
    }

    private Border MakeCtxCardBorder() {
        var b = new Border();
        this.BindThemeBackground(b, "Theme.BgHeader");
        this.BindThemeBorder(b, "Theme.BorderSubtle");
        b.BorderThickness = new Thickness(1.0f);
        b.CornerRadius = new CornerRadius(3.0f);
        b.Padding = new Thickness(6.0f);
        return b;
    }

    private void BuildXamlContextPanel() {
        var self = this;
        this._xamlCtxPanel = new StackPanel();
        this._xamlCtxPanel.Orientation = Orientation.Vertical;
        this._xamlCtxPanel.Spacing = 5.0f;
        this._xamlCtxPanel.Visibility = Visibility.Collapsed;

        this._xamlCtxSelInfo = new TextBlock("(No element selected)");
        this._xamlCtxSelInfo.FontSize = 11.5f;
        this._xamlCtxSelInfo.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._xamlCtxSelInfo.Visibility = Visibility.Collapsed;
        this.BindThemeForeground(this._xamlCtxSelInfo, "Theme.AccentHover");
        this._xamlCtxPanel.AddChild(this._xamlCtxSelInfo);

        var filterGrid = new Grid();
        filterGrid.SetColumnDefinitions("*,Auto");
        filterGrid.ColumnSpacing = 3.0f;

        this._xamlInspFilterBox = new TextBox();
        this.StyleStudioTextBox(this._xamlInspFilterBox);
        this._xamlInspFilterBox.Height = 24.0f;
        this._xamlInspFilterBox.FontSize = 12.0f;
        this._xamlInspFilterBox.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this._xamlInspFilterBox.PlaceholderText = this.LocText("InspFilterPropsHint", "Filter properties (Margin, Brush, Text...)");
        this._xamlInspFilterBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Escape && self._xamlInspFilterBox.Text != null && self._xamlInspFilterBox.Text.Length > 0) {
                self._xamlInspFilterBox.Text = "";
                ke.Handled = true;
            }
        };
        UIElement.SetGridColumn(this._xamlInspFilterBox, 0);
        this._xamlInspFilterBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._xamlInspFilterQuery = self._xamlInspFilterBox.Text == null ? "" : self._xamlInspFilterBox.Text;
            self.RebuildBlendXamlInspector(self._xamlLastInspectedTag, self._xamlCtxSelectedId, self._xamlLastInspectedLine1);
        };

        var btnClearFilter = this.MakeIconButton("close", "Clear Property Filter", "Theme.BgInput", "Theme.TextMuted", "");
        btnClearFilter.Width = 24.0f;
        btnClearFilter.Height = 24.0f;
        this.SetPureIconButtonContent(btnClearFilter, "close", "Theme.TextMuted", 10.5f);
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

        // Compact stats + clickable Problems pill (jumps to bottom Problems tab)
        var metaRow = new Grid();
        metaRow.SetColumnDefinitions("*,Auto");
        metaRow.ColumnSpacing = 6.0f;

        this._scriptCtxStatsText = new TextBlock("0 lines · 0 B");
        this._scriptCtxStatsText.FontSize = 11.5f;
        this._scriptCtxStatsText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._scriptCtxStatsText, "Theme.TextMuted");
        UIElement.SetGridColumn(this._scriptCtxStatsText, 0);

        this._btnScriptCtxDiagBadge = this.MakeTinyButton("0", "Open Problems & Diagnostics Panel (Bottom)", "Theme.BgSurface", "Theme.Success", "");
        this._btnScriptCtxDiagBadge.Height = 22.0f;
        this.SetIconChipContent(this._btnScriptCtxDiagBadge, "check", "0", "Theme.Success", "Theme.Success", 11.5f);
        this.MarkButtonLocalChrome(this._btnScriptCtxDiagBadge);
        this._btnScriptCtxDiagBadge.Click += (object s, RoutedEventArgs e) => { self.OpenBottomProblemsPane(); };
        UIElement.SetGridColumn(this._btnScriptCtxDiagBadge, 1);

        metaRow.AddChild(this._scriptCtxStatsText);
        metaRow.AddChild(this._btnScriptCtxDiagBadge);
        this._scriptCtxPanel.AddChild(metaRow);

        var scriptActRow = new WrapPanel();
        scriptActRow.Orientation = Orientation.Horizontal;
        scriptActRow.Spacing = 4.0f;
        this._btnCtxScriptSave = this.MakeInspectorActionButton("save", this.LocText("BtnSave", "Save"), "Save Script & Trigger Live Hot-Reload (Ctrl+S)", "Theme.BgInput", "Theme.Success", "");
        this.SetDualIconButtonContent(this._btnCtxScriptSave, "save", "BtnSave", "Save", "Theme.Success", "Theme.TextSecondary", 11.0f);
        this.MarkButtonLocalChrome(this._btnCtxScriptSave);
        this._btnCtxScriptSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveScript(); };

        this._btnCtxScriptFormat = this.MakeInspectorActionButton("format", this.LocText("BtnFormat", "Format"), "Format Current Script via RealScript Language Server", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnCtxScriptFormat, "format", "BtnFormat", "Format", "Theme.TextSecondary", "Theme.TextSecondary", 11.0f);
        this.MarkButtonLocalChrome(this._btnCtxScriptFormat);
        this._btnCtxScriptFormat.Click += (object s, RoutedEventArgs e) => { self.RequestCodeFormat(); };

        this._btnCtxScriptComplete = this.MakeInspectorActionButton("complete", this.LocText("BtnComplete", "IntelliSense"), "Trigger RealScript IntelliSense (Ctrl+Space)", "Theme.BgInput", "Theme.AccentHover", "");
        this.SetDualIconButtonContent(this._btnCtxScriptComplete, "complete", "BtnComplete", "IntelliSense", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
        this.MarkButtonLocalChrome(this._btnCtxScriptComplete);
        this._btnCtxScriptComplete.Click += (object s, RoutedEventArgs e) => { self.RequestCodeComplete(); };

        scriptActRow.AddChild(this._btnCtxScriptSave);
        scriptActRow.AddChild(this._btnCtxScriptFormat);
        scriptActRow.AddChild(this._btnCtxScriptComplete);
        this._scriptCtxPanel.AddChild(scriptActRow);

        // Keep legacy outline widgets initialized off-screen; left Hierarchy owns the symbol tree
        // 1. [Export] Properties Preview Card
        this._scriptCtxExportsTitle = this.MakeCtxSectionTitle(this.LocText("CtxScriptExportsTitle", "[Export] Properties"));
        this._scriptCtxPanel.AddChild(this._scriptCtxExportsTitle);
        var exportsCard = this.MakeCtxCardBorder();
        exportsCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this._scriptExportsPanel = new StackPanel();
        this._scriptExportsPanel.Orientation = Orientation.Vertical;
        this._scriptExportsPanel.Spacing = 2.0f;
        var initExpTb = new TextBlock(this.LocText("CtxNoExportProps", "No public / [Export] properties declared"));
        initExpTb.FontSize = 11.5f;
        this.BindThemeForeground(initExpTb, "Theme.TextMuted");
        this._scriptExportsPanel.AddChild(initExpTb);
        exportsCard.Child = this._scriptExportsPanel;
        this._scriptCtxPanel.AddChild(exportsCard);

        // 2. Attached Entities Card (click-to-select in active scene)
        this._scriptCtxRefsTitle = this.MakeCtxSectionTitle(this.LocText("CtxScriptRefsTitle", "Attached Entities"));
        this._scriptCtxPanel.AddChild(this._scriptCtxRefsTitle);
        this._scriptRefsCard = this.MakeCtxCardBorder();
        this._scriptRefsCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this._scriptRefsPanel = new StackPanel();
        this._scriptRefsPanel.Orientation = Orientation.Vertical;
        this._scriptRefsPanel.Spacing = 2.0f;
        var initRefTb = new TextBlock(this.LocText("CtxNoEntityRefs", "Not attached to any entity in active scene"));
        initRefTb.FontSize = 11.5f;
        this.BindThemeForeground(initRefTb, "Theme.TextMuted");
        this._scriptRefsPanel.AddChild(initRefTb);
        this._scriptRefsCard.Child = this._scriptRefsPanel;
        this._scriptCtxPanel.AddChild(this._scriptRefsCard);

        // 3. Diagnostics Summary Card
        this._scriptCtxDiagsTitle = this.MakeCtxSectionTitle(this.LocText("CtxScriptDiagsTitle", "Diagnostics Summary"));
        this._scriptCtxPanel.AddChild(this._scriptCtxDiagsTitle);
        var diagsCard = this.MakeCtxCardBorder();
        diagsCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this._scriptDiagPanel = new StackPanel();
        this._scriptDiagPanel.Orientation = Orientation.Vertical;
        this._scriptDiagPanel.Spacing = 2.0f;
        var initDiagRow = new StackPanel();
        initDiagRow.Orientation = Orientation.Horizontal;
        initDiagRow.Spacing = 5.0f;
        initDiagRow.VerticalAlignment = VerticalAlignment.Center;
        initDiagRow.AddChild(this.MakeVectorIcon("check", 12.0f, "Theme.Success"));
        var initDiagTb = new TextBlock(this.LocText("CtxNoScriptErrors", "No compiler diagnostics").Replace("✓ ", "").Replace("✓", ""));
        initDiagTb.FontSize = 11.5f;
        initDiagTb.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(initDiagTb, "Theme.Success");
        initDiagRow.AddChild(initDiagTb);
        this._scriptDiagPanel.AddChild(initDiagRow);
        diagsCard.Child = this._scriptDiagPanel;
        this._scriptCtxPanel.AddChild(diagsCard);
    }

    private void BuildGraphContextPanel() {
        var self = this;
        this._graphCtxPanel = new StackPanel();
        this._graphCtxPanel.Orientation = Orientation.Vertical;
        this._graphCtxPanel.Spacing = 5.0f;
        this._graphCtxPanel.Visibility = Visibility.Collapsed;

        this._graphCtxStatsText = new TextBlock("Domain: FSM | 0 nodes | 0 links");
        this._graphCtxStatsText.FontSize = 11.5f;
        this.BindThemeForeground(this._graphCtxStatsText, "Theme.TextSecondary");
        this._graphCtxPanel.AddChild(this._graphCtxStatsText);

        var actRow = new WrapPanel();
        actRow.Orientation = Orientation.Horizontal;
        actRow.Spacing = 4.0f;
        actRow.AddChild(this.MakeInspectorActionButton("node_add", this.LocText("BtnAddNode", "+Node"), "Add Node to Graph", "Theme.BgInput", "Theme.AccentHover", "graph_add_node"));
        actRow.AddChild(this.MakeInspectorActionButton("connect", this.LocText("BtnConnect", "Connect"), "Connect Selected Nodes", "Theme.BgInput", "Theme.TextSecondary", "graph_connect"));
        actRow.AddChild(this.MakeInspectorActionButton("compile", this.LocText("BtnSaveCompile", "Save & Compile"), "Save & Compile Graph", "Theme.BgInput", "Theme.Success", "graph_save_compile"));
        this._graphCtxPanel.AddChild(actRow);

        // Keep legacy node list off-screen; left Hierarchy owns the full node tree
        var hiddenNodesHost = new StackPanel();
        hiddenNodesHost.Visibility = Visibility.Collapsed;
        this._graphCtxNodesTitle = this.MakeCtxSectionTitle(this.LocText("CtxGraphNodesTitle", "Graph Nodes"));
        hiddenNodesHost.AddChild(this._graphCtxNodesTitle);
        var nodesCard = this.MakeCtxCardBorder();
        this._graphCtxNodesPanel = new StackPanel();
        this._graphCtxNodesPanel.Orientation = Orientation.Vertical;
        this._graphCtxNodesPanel.Spacing = 2.0f;
        nodesCard.Child = this._graphCtxNodesPanel;
        hiddenNodesHost.AddChild(nodesCard);
        this._graphCtxPanel.AddChild(hiddenNodesHost);

        this._graphCtxSummaryTitle = this.MakeCtxSectionTitle(this.LocText("CtxGraphSummaryTitle", "Graph Overview & Diagnostics"));
        this._graphCtxPanel.AddChild(this._graphCtxSummaryTitle);
        var summaryCard = this.MakeCtxCardBorder();
        summaryCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this._graphSummaryPanel = new StackPanel();
        this._graphSummaryPanel.Orientation = Orientation.Vertical;
        this._graphSummaryPanel.Spacing = 4.0f;
        summaryCard.Child = this._graphSummaryPanel;
        this._graphCtxPanel.AddChild(summaryCard);
    }

    private void BuildSequencerContextPanel() {
        this._seqCtxPanel = new StackPanel();
        this._seqCtxPanel.Orientation = Orientation.Vertical;
        this._seqCtxPanel.Spacing = 5.0f;
        this._seqCtxPanel.Visibility = Visibility.Collapsed;

        this._seqCtxStatsText = new TextBlock("Clip: MainTimeline | 0 tracks");
        this._seqCtxStatsText.FontSize = 11.5f;
        this.BindThemeForeground(this._seqCtxStatsText, "Theme.TextSecondary");
        this._seqCtxPanel.AddChild(this._seqCtxStatsText);

        var actRow = new WrapPanel();
        actRow.Orientation = Orientation.Horizontal;
        actRow.Spacing = 4.0f;
        actRow.AddChild(this.MakeInspectorActionButton("play", "Play", "Play Clip", "Theme.BgInput", "Theme.Success", "seq_play"));
        actRow.AddChild(this.MakeInspectorActionButton("pause", "Pause", "Pause Clip", "Theme.BgInput", "Theme.Warning", "seq_pause"));
        actRow.AddChild(this.MakeInspectorActionButton("stop", "Stop", "Stop & Rewind", "Theme.BgInput", "Theme.Danger", "seq_stop"));
        actRow.AddChild(this.MakeInspectorActionButton("autokey", "AutoKey", "Toggle Auto-Key", "Theme.BgInput", "Theme.AccentHover", "seq_toggle_autokey"));
        actRow.AddChild(this.MakeInspectorActionButton("keyframe_add", "+Key", "Insert Keyframe", "Theme.BgInput", "Theme.TextSecondary", "seq_add_key"));
        actRow.AddChild(this.MakeInspectorActionButton("save", "Save", "Save Clip (.aseq)", "Theme.BgInput", "Theme.Success", "seq_save"));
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
        this._sceneAssetCtxInfo.FontSize = 12.0f;
        this.BindThemeForeground(this._sceneAssetCtxInfo, "Theme.TextSecondary");
        this._sceneAssetCtxPanel.AddChild(this._sceneAssetCtxInfo);

        var btnCol = new StackPanel();
        btnCol.Orientation = Orientation.Vertical;
        btnCol.Spacing = 4.0f;

        this._btnCtxOpenScene = this.MakeInspectorActionButton("folder_open", this.LocText("BtnOpenScene", "Open Scene"), "Load Scene in Viewport & Outliner", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnCtxOpenScene.Height = 26.0f;
        this._btnCtxOpenScene.Click += (object s, RoutedEventArgs e) => {
            if (self._sceneAssetCtxPath.Length > 0) {
                self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", self._sceneAssetCtxPath));
            }
        };

        this._btnCtxSpawnPrefab = this.MakeInspectorActionButton("cube_add", this.LocText("BtnSpawn", "+Spawn"), "Instantiate Prefab into Active Scene", "Theme.Success", "Theme.TextOnAccent", "");
        this._btnCtxSpawnPrefab.Height = 24.0f;
        this._btnCtxSpawnPrefab.Click += (object s, RoutedEventArgs e) => {
            if (self._sceneAssetCtxPath.Length > 0) {
                self.DispatchCommand("instantiate_prefab", self.EncodePayloadPair("assetPath", self._sceneAssetCtxPath));
            }
        };

        this._btnCtxIsolatePrefab = this.MakeInspectorActionButton("prefab", this.LocText("BtnIsolate", "Isolate"), "Edit Prefab in Isolation Stage", "Theme.Purple", "Theme.TextOnAccent", "");
        this._btnCtxIsolatePrefab.Height = 24.0f;
        this._btnCtxIsolatePrefab.Click += (object s, RoutedEventArgs e) => {
            if (self._sceneAssetCtxPath.Length > 0) {
                self.DispatchCommand("enter_prefab_isolation", self.EncodePayloadPair("assetPath", self._sceneAssetCtxPath));
            }
        };

        this._btnCtxFindSceneRefs = this.MakeInspectorActionButton("search_scan", this.LocText("BtnRefs", "Refs"), "Inspect Asset References", "Theme.BgInput", "Theme.TextSecondary", "");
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
        if (this._ctxInspHeader != null) { this._ctxInspHeader.Visibility = (m == "Xaml") ? Visibility.Collapsed : Visibility.Visible; }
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
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = "XAML"; }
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
        this._xamlDomNodeDesignHidden = new bool[0];
        this._xamlDomNodeHasBinding = new bool[0];
        this._xamlDomNodeHasTemplate = new bool[0];
    }

    public void HostSetLastXamlDomNodeBadges(bool isDesignHidden, bool hasBinding, bool hasTemplate) {
        if (this._xamlDomNodeDesignHidden != null && this._xamlDomNodeDesignHidden.Length > 0) {
            int last = this._xamlDomNodeDesignHidden.Length - 1;
            this._xamlDomNodeDesignHidden[last] = isDesignHidden;
            this._xamlDomNodeHasBinding[last] = hasBinding;
            this._xamlDomNodeHasTemplate[last] = hasTemplate;
        }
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
        this._xamlDomNodeDesignHidden.Push(false);
        this._xamlDomNodeHasBinding.Push(false);
        this._xamlDomNodeHasTemplate.Push(false);
    }

    public string FindDomNodeXNameById(int targetId) {
        if (this._xamlDomNodeIds == null || this._xamlDomNodeNames == null) { return ""; }
        for (int i = 0; i < this._xamlDomNodeIds.Length && i < this._xamlDomNodeNames.Length; i += 1) {
            if (this._xamlDomNodeIds[i] == targetId) {
                return this._xamlDomNodeNames[i] == null ? "" : this._xamlDomNodeNames[i];
            }
        }
        return "";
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

    public void OpenXamlDomNodeContextMenu(UIElement target, int elemId, string tag, string xName, float x, float y) {
        this._xamlDomMenuElemId = elemId;
        this._xamlDomMenuTag = tag == null ? "" : tag;
        this._xamlDomMenuName = xName == null ? "" : xName;
        if (this._xamlDomNodeMenu == null) {
            var self = this;
            var nodeMenu = new ContextMenu();
            this.PrepareCleanContextMenu(nodeMenu);

            var miAddChild = this.MakeStudioMenuItem("add", "Insert Child Control...", "Shift+A", false, false, "Theme.AccentHover");
            miAddChild.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.OpenXamlQuickInsertPopup();
            };
            nodeMenu.AddItem(miAddChild);

            var miRename = this.MakeStudioMenuItem("pen", "Rename x:Name", "F2", false, false, "Theme.TextSecondary");
            miRename.Click += (object s, RoutedEventArgs e) => {
                self.BeginXamlElementRename(self._xamlDomMenuElemId);
            };
            nodeMenu.AddItem(miRename);
            var miDesignVisible = this.MakeStudioMenuItem("eye", "Toggle Design Visibility", "", false, false, "Theme.TextSecondary");
            miDesignVisible.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("xaml_toggle_element_visibility",
                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)));
            };
            nodeMenu.AddItem(miDesignVisible);
            var miLock = this.MakeStudioMenuItem("lock", "Toggle Design Lock", "", false, false, "Theme.TextSecondary");
            miLock.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("xaml_toggle_element_locked",
                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)));
            };
            nodeMenu.AddItem(miLock);
            var miRuntimeVisible = this.MakeStudioMenuItem("eye", "Toggle Runtime Visibility", "", false, false, "Theme.TextSecondary");
            miRuntimeVisible.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("xaml_toggle_element_visibility",
                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                    self.EncodePayloadPair("extra.runtimeVisibility", "1"));
            };
            nodeMenu.AddItem(miRuntimeVisible);

            var miEditTplSub = this.MakeStudioSubmenuItem("template", "Edit Template", "Theme.Info");
            var originalControl = this.MakeStudioMenuItem("template", "Edit original ControlTemplate…", "", false, false, "Theme.AccentHover");
            originalControl.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("xaml_open_template_original",
                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)));
            };
            miEditTplSub.AddItem(originalControl);
            var originalItem = this.MakeStudioMenuItem("template", "Edit original ItemTemplate…", "", false, false, "Theme.AccentHover");
            originalItem.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("xaml_open_template_original",
                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                    self.EncodePayloadPair("extra.itemTemplate", "1"));
            };
            miEditTplSub.AddItem(originalItem);
            var miEditTplCopy = this.MakeStudioMenuItem("copy", "Edit ControlTemplate Copy...", "", false, false, "Theme.TextSecondary");
            miEditTplCopy.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                self.DispatchCommand("xaml_select_element", sEnc);
                string tEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("textPayload", self._xamlDomMenuTag + "TemplateStyle");
                self.DispatchCommand("xaml_edit_template_copy", tEnc);
            };
            miEditTplSub.AddItem(miEditTplCopy);

            var miEditDataTpl = this.MakeStudioMenuItem("list_columns", "Edit ItemTemplate Copy...", "", false, false, "Theme.AccentHover");
            miEditDataTpl.Click += (object s, RoutedEventArgs e) => {
                string dEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                self.DispatchCommand("xaml_edit_data_template_copy", dEnc);
            };
            miEditTplSub.AddItem(miEditDataTpl);

            var miNewControlTpl = this.MakeStudioMenuItem("template", "Create New ControlTemplate...", "", false, false, "Theme.TextSecondary");
            miNewControlTpl.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                             self.EncodePayloadPair("extra.createNew", "1");
                self.DispatchCommand("xaml_edit_template_copy", enc);
            };
            miEditTplSub.AddItem(miNewControlTpl);

            var miNewItemTpl = this.MakeStudioMenuItem("list_columns", "Create New ItemTemplate...", "", false, false, "Theme.TextSecondary");
            miNewItemTpl.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                             self.EncodePayloadPair("extra.createNew", "1");
                self.DispatchCommand("xaml_edit_data_template_copy", enc);
            };
            miEditTplSub.AddItem(miNewItemTpl);

            var miPanelWrap = this.MakeStudioMenuItem("layout_wrap", "ItemsPanel -> WrapPanel", "", false, false, "Theme.TextSecondary");
            miPanelWrap.Click += (object s, RoutedEventArgs e) => {
                string pEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("textPayload", "WrapPanel");
                self.DispatchCommand("xaml_set_items_panel", pEnc);
            };
            miEditTplSub.AddItem(miPanelWrap);

            var miPanelGrid = this.MakeStudioMenuItem("layout_grid", "ItemsPanel -> UniformGrid (4 Cols)", "", false, false, "Theme.TextSecondary");
            miPanelGrid.Click += (object s, RoutedEventArgs e) => {
                string pEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("textPayload", "UniformGrid");
                self.DispatchCommand("xaml_set_items_panel", pEnc);
            };
            miEditTplSub.AddItem(miPanelGrid);
            nodeMenu.AddItem(miEditTplSub);

            var miMakeUc = this.MakeStudioMenuItem("prefab", "Make Into UserControl...", "", false, false, "Theme.Purple");
            miMakeUc.Click += (object s, RoutedEventArgs e) => {
                string ucKey = (self._xamlDomMenuName.Length > 0 ? self._xamlDomMenuName : self._xamlDomMenuTag) + "Component";
                string ucEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                               self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                               self.EncodePayloadPair("textPayload", ucKey);
                self.DispatchCommand("xaml_make_user_control", ucEnc);
            };
            nodeMenu.AddItem(miMakeUc);

            var miExtStyle = this.MakeStudioMenuItem("style_extract", "Extract Element to Style...", "", false, false, "Theme.Purple");
            miExtStyle.Click += (object s, RoutedEventArgs e) => {
                string sKey = (self._xamlDomMenuName.Length > 0 ? self._xamlDomMenuName : self._xamlDomMenuTag) + "Style";
                string stEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                               self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                               self.EncodePayloadPair("textPayload", sKey);
                self.DispatchCommand("xaml_extract_style", stEnc);
            };
            nodeMenu.AddItem(miExtStyle);

            nodeMenu.AddItem(this.MakeStudioMenuSeparator());

            var miDup = this.MakeStudioMenuItem("duplicate", "Duplicate Element", "Ctrl+D", false, false, "Theme.TextSecondary");
            miDup.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_duplicate_selected", "");
            };
            nodeMenu.AddItem(miDup);

            var miUp = this.MakeStudioMenuItem("arrow_up", "Move Up in Parent", "", false, false, "Theme.TextSecondary");
            miUp.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_reorder_selected", self.EncodePayloadPair("extra.delta", "-1"));
            };
            nodeMenu.AddItem(miUp);

            var miDown = this.MakeStudioMenuItem("arrow_down", "Move Down in Parent", "", false, false, "Theme.TextSecondary");
            miDown.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_reorder_selected", self.EncodePayloadPair("extra.delta", "1"));
            };
            nodeMenu.AddItem(miDown);

            var miWrapG = this.MakeStudioMenuItem("layout_grid", "Wrap in <Grid>", "Ctrl+G", false, false, "Theme.AccentHover");
            miWrapG.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                if (!self.IsXamlElemInMultiSelection(self._xamlDomMenuElemId)) { self.DispatchCommand("xaml_select_element", sEnc); }
                self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "Grid"));
            };
            nodeMenu.AddItem(miWrapG);

            var miWrapS = this.MakeStudioMenuItem("widget_stack", "Wrap in <StackPanel>", "", false, false, "Theme.AccentHover");
            miWrapS.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                if (!self.IsXamlElemInMultiSelection(self._xamlDomMenuElemId)) { self.DispatchCommand("xaml_select_element", sEnc); }
                self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "StackPanel"));
            };
            nodeMenu.AddItem(miWrapS);

            var miUnwrap = this.MakeStudioMenuItem("unwrap", "Unwrap Container", "Ctrl+Shift+G", false, false, "Theme.TextSecondary");
            miUnwrap.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                self.DispatchCommand("xaml_select_element", sEnc);
                self.DispatchCommand("xaml_unwrap_selected", "");
            };
            nodeMenu.AddItem(miUnwrap);

            nodeMenu.AddItem(this.MakeStudioMenuSeparator());

            var miDel = this.MakeStudioMenuItem("trash", "Delete Element", "Del", false, false, "Theme.Danger");
            miDel.Click += (object s, RoutedEventArgs e) => {
                string sEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlDomMenuElemId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlDomMenuElemId));
                if (!self.IsXamlElemInMultiSelection(self._xamlDomMenuElemId)) { self.DispatchCommand("xaml_select_element", sEnc); }
                self.DispatchCommand("xaml_delete_selected", "");
            };
            nodeMenu.AddItem(miDel);

            this._xamlDomNodeMenu = nodeMenu;
        }
        this._xamlDomNodeMenu.Open(this, x, y);
    }

    public void SyncSingleXamlDomTreeRowVisual(int i, bool wantSel) {
        if (this._xamlDomItemTvis == null || i < 0 || i >= this._xamlDomItemTvis.Length) { return; }
        TreeViewItem tvi = this._xamlDomItemTvis[i];
        if (tvi != null) {
            if (tvi.IsSelected != wantSel) {
                tvi.IsSelected = wantSel;
            }
            UIElement[] tviCh = tvi.Children();
            if (tviCh != null && tviCh.Length > 0 && (tviCh[0] is StackPanel)) {
                UIElement[] rCh = (tviCh[0] as StackPanel).Children();
                if (rCh != null && rCh.Length > 0 && (rCh[0] is Border)) {
                    this.SyncPolishedTreeRowBackground(tvi, rCh[0] as Border);
                }
            }
        }
        bool isNonVis = (this._xamlDomItemNonVisualFlags != null && i < this._xamlDomItemNonVisualFlags.Length) ? this._xamlDomItemNonVisualFlags[i] : false;
        bool isVis = (this._xamlDomItemVisFlags != null && i < this._xamlDomItemVisFlags.Length) ? this._xamlDomItemVisFlags[i] : true;
        bool isLck = (this._xamlDomItemLockFlags != null && i < this._xamlDomItemLockFlags.Length) ? this._xamlDomItemLockFlags[i] : false;

        if (this._xamlDomItemIcons != null && i < this._xamlDomItemIcons.Length && this._xamlDomItemIcons[i] != null) {
            Path ic = this._xamlDomItemIcons[i];
            string icNm = (this._xamlDomItemIconNames != null && i < this._xamlDomItemIconNames.Length) ? this._xamlDomItemIconNames[i] : "xaml";
            string icTok = wantSel ? "Theme.TextOnAccent" : (isNonVis ? "Theme.TextMuted" : "Theme.TextSecondary");
            if (this.IsStrokedIcon(icNm)) {
                ic.Stroke = this.ThemeBrush(icTok);
                ic.SetResourceReference("Stroke", icTok);
            } else {
                ic.Fill = this.ThemeBrush(icTok);
                ic.SetResourceReference("Fill", icTok);
            }
        }
        if (this._xamlDomItemTagTexts != null && i < this._xamlDomItemTagTexts.Length && this._xamlDomItemTagTexts[i] != null) {
            TextBlock tb = this._xamlDomItemTagTexts[i];
            tb.FontWeight = wantSel ? "Bold" : "Normal";
            this.BindThemeForeground(tb, wantSel ? "Theme.TextOnAccent" : (isNonVis ? "Theme.TextMuted" : "Theme.TextPrimary"));
        }
        if (this._xamlDomItemNameTexts != null && i < this._xamlDomItemNameTexts.Length && this._xamlDomItemNameTexts[i] != null) {
            this.BindThemeForeground(this._xamlDomItemNameTexts[i], wantSel ? "Theme.TextOnAccent" : "Theme.TextMuted");
        }
        if (this._xamlDomItemSnipTexts != null && i < this._xamlDomItemSnipTexts.Length && this._xamlDomItemSnipTexts[i] != null) {
            this.BindThemeForeground(this._xamlDomItemSnipTexts[i], wantSel ? "Theme.TextOnAccent" : "Theme.TextMuted");
        }
        if (this._xamlDomItemCntTexts != null && i < this._xamlDomItemCntTexts.Length && this._xamlDomItemCntTexts[i] != null) {
            this.BindThemeForeground(this._xamlDomItemCntTexts[i], wantSel ? "Theme.TextOnAccent" : "Theme.TextMuted");
        }
        if (this._xamlDomItemGutters != null && i < this._xamlDomItemGutters.Length && this._xamlDomItemGutters[i] != null) {
            StackPanel gRow = this._xamlDomItemGutters[i];
            bool pinG = (!isVis || isLck || wantSel);
            gRow.Name = pinG ? "TreeGutterPinned" : "TreeGutterHover";
            gRow.Opacity = pinG ? 1.0f : 0.0f;
        }
    }

    public ScrollViewer XamlHierarchyScrollViewer() {
        if (this.XamlDomTree == null) { return null; }
        UIElement[] tCh = this.XamlDomTree.Children();
        if (tCh == null || tCh.Length == 0) { return null; }
        return tCh[0] as ScrollViewer;
    }

    public void SyncXamlOutlineWidths() {
        ScrollViewer sv = this.XamlHierarchyScrollViewer();
        if (sv == null || this.XamlDomTree == null || this._xamlDomItemHeaders == null) { return; }
        // Give all Grid star columns a finite width, even under the stock tree
        // header presenter (a horizontal StackPanel). Use viewport DIP, not screen pixels.
        sv.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        float w = sv.ViewportWidth > 0.0f ? sv.ViewportWidth : this.XamlDomTree.ActualWidth;
        if (w <= 0.0f) { return; }
        this._xamlOutlineViewport = sv;
        this._xamlOutlineViewportWidth = w;
        for (int i = 0; i < this._xamlDomItemHeaders.Length; i += 1) {
            Grid row = this._xamlDomItemHeaders[i] as Grid;
            if (row == null) { continue; }
            int depth = this._xamlOutlineDepths != null && i < this._xamlOutlineDepths.Length
                ? this._xamlOutlineDepths[i] : 0;
            float inset = 31.0f + (float)(depth < 3 ? depth : 3) * 8.0f;
            if (row.ActualWidth > 0.0f) {
                // Keep actual chrome/indent inside the viewport when a saved dock is narrower.
                float laidOutInset = row.ViewportX - sv.ViewportX + 3.0f;
                if (laidOutInset >= 0.0f && laidOutInset < w) { inset = Math.Maxf(inset, laidOutInset); }
            }
            float width = Math.Maxf(12.0f, w - inset);
            if (Math.Absf(row.Width - width) > 0.5f || !(row.Width > 0.0f)) { row.Width = width; }
            if (this._xamlDomItemNameTexts != null && i < this._xamlDomItemNameTexts.Length) {
                TextBlock typeLabel = this._xamlDomItemNameTexts[i];
                if (typeLabel != null) { typeLabel.Visibility = width >= 165.0f ? Visibility.Visible : Visibility.Collapsed; }
            }
            if (this._xamlDomItemGutters != null && i < this._xamlDomItemGutters.Length) {
                StackPanel gutter = this._xamlDomItemGutters[i];
                // The same visibility/lock commands are always in the row menu.
                if (gutter != null) { gutter.Visibility = width >= 110.0f ? Visibility.Visible : Visibility.Collapsed; }
            }
        }
    }

    public void ScrollXamlDomItemIntoView(int targetElemId) {
        if (targetElemId < 0) { return; }
        // Selection may have just expanded, rebuilt or loaded the tree; wait
        // one layout frame before querying the selected header geometry.
        this._xamlOutlineRevealId = targetElemId;
        this._xamlOutlineRevealFrames = 3;
    }

    public void TickXamlOutlineSelection() {
        // Some restored dock layouts arrange the internal viewport after the
        // outer TreeView SizeChanged event. Reconcile once for each real width.
        ScrollViewer widthProbe = this._xamlOutlineViewport;
        if (widthProbe != null && widthProbe.ViewportWidth > 0.0f &&
            Math.Absf(widthProbe.ViewportWidth - this._xamlOutlineViewportWidth) > 0.5f) {
            this.SyncXamlOutlineWidths();
        }
        if (this._xamlOutlineRevealFrames <= 0) { return; }
        this._xamlOutlineRevealFrames -= 1;
        if (this._xamlOutlineRevealFrames == 2 || this._xamlDomItemIds == null ||
            this._xamlDomItemHeaders == null) { return; }
        ScrollViewer sv = this.XamlHierarchyScrollViewer();
        if (sv == null || sv.ViewportHeight <= 0.0f) { return; }
        for (int i = 0; i < this._xamlDomItemIds.Length && i < this._xamlDomItemHeaders.Length; i += 1) {
            if (this._xamlDomItemIds[i] != this._xamlOutlineRevealId) { continue; }
            UIElement header = this._xamlDomItemHeaders[i];
            if (header == null || header.ScreenBoundsHeight <= 0.0f) { return; }
            float top = Visual_ScreenToLocal(sv.__nativeHandle, header.ViewportX, header.ViewportY, 1);
            float bottom = Visual_ScreenToLocal(sv.__nativeHandle, header.ViewportX, header.ViewportY + header.ScreenBoundsHeight, 1);
            float current = sv.VerticalOffset;
            if (top < 0.0f) {
                sv.ScrollToVerticalOffset(Math.Maxf(0.0f, current + top - 2.0f));
            } else if (bottom > sv.ViewportHeight) {
                sv.ScrollToVerticalOffset(current + bottom - sv.ViewportHeight + 2.0f);
            }
            this._xamlOutlineRevealFrames = 0;
            return;
        }
    }

    public bool HostUpdateXamlDomSelection(string selectedIdsCsv, int primarySelId) {
        if (this._xamlDomItemTvis == null || this._xamlDomItemIds == null || this._xamlDomItemTvis.Length == 0) {
            return false;
        }
        var selSet = new Dictionary<int, bool>();
        if (selectedIdsCsv != null && selectedIdsCsv.Length > 0) {
            string[] parts = selectedIdsCsv.Split(",");
            for (int pi = 0; pi < parts.Length; pi += 1) {
                string s = parts[pi].Trim();
                if (s.Length > 0) {
                    int idVal = ParseUtil.ParseInt(s, -1);
                    if (idVal >= 0) { selSet[idVal] = true; }
                }
            }
        }
        if (primarySelId >= 0) {
            selSet[primarySelId] = true;
        }
        var itemIdxById = new Dictionary<int, int>();
        for (int i = 0; i < this._xamlDomItemIds.Length; i += 1) {
            itemIdxById[this._xamlDomItemIds[i]] = i;
        }
        // If a newly selected non-visual node isn't currently present in the visible tree, fall back to full rebuild
        if (primarySelId >= 0 && !itemIdxById.ContainsKey(primarySelId)) {
            return false;
        }
        // Expand any collapsed ancestors of primarySelId so the selected node is visible in Hierarchy
        if (primarySelId >= 0 && itemIdxById.ContainsKey(primarySelId)) {
            var ancChain = new int[0];
            int curIdx = itemIdxById[primarySelId];
            int pid = (this._xamlDomItemParentIds != null && curIdx < this._xamlDomItemParentIds.Length) ? this._xamlDomItemParentIds[curIdx] : -1;
            int guard = 0;
            while (pid >= 0 && guard < 32 && itemIdxById.ContainsKey(pid)) {
                int pIdx = itemIdxById[pid];
                ancChain.Push(pIdx);
                pid = (this._xamlDomItemParentIds != null && pIdx < this._xamlDomItemParentIds.Length) ? this._xamlDomItemParentIds[pIdx] : -1;
                guard += 1;
            }
            for (int ai = ancChain.Length - 1; ai >= 0; ai -= 1) {
                int aIdx = ancChain[ai];
                int aId = this._xamlDomItemIds[aIdx];
                if (this._xamlDomCollapsed != null) {
                    this._xamlDomCollapsed[aId] = false;
                }
                TreeViewItem aTvi = this._xamlDomItemTvis[aIdx];
                if (aTvi != null && !aTvi.IsExpanded) {
                    aTvi.IsExpanded = true;
                    int level = this._xamlOutlineDepths != null && aIdx < this._xamlOutlineDepths.Length
                        ? this._xamlOutlineDepths[aIdx] : 0;
                    this.PolishStudioTreeItemRecursive(aTvi, 1.0f, 8.0f, 1.0f, level);
                }
            }
        }
        if (this._xamlDomNodeIds != null && this._xamlDomNodeSelected != null) {
            int selCnt = 0;
            string primaryLabel = "";
            for (int ni = 0; ni < this._xamlDomNodeIds.Length && ni < this._xamlDomNodeSelected.Length; ni += 1) {
                bool isSel = selSet.ContainsKey(this._xamlDomNodeIds[ni]);
                this._xamlDomNodeSelected[ni] = isSel;
                if (isSel) {
                    selCnt += 1;
                    if (primaryLabel.Length == 0) {
                        primaryLabel = (this._xamlDomNodeNames[ni] != null && this._xamlDomNodeNames[ni].Length > 0)
                            ? ("#" + this._xamlDomNodeNames[ni])
                            : ("<" + this._xamlDomNodeTags[ni] + ">");
                    }
                }
            }
            this._xamlStatusSelCount = selCnt;
            this._xamlStatusPrimarySel = selCnt > 0 ? primaryLabel : "";
            this.RefreshStatusBarForActiveContext();
        }
        TreeViewItem primaryTvi = (primarySelId >= 0 && itemIdxById.ContainsKey(primarySelId))
            ? this._xamlDomItemTvis[itemIdxById[primarySelId]]
            : null;
        if (this.XamlDomTree != null) {
            this.XamlDomTree.SelectTreeItem(primaryTvi);
        }
        for (int i = 0; i < this._xamlDomItemIds.Length && i < this._xamlDomItemTvis.Length; i += 1) {
            bool wantSel = selSet.ContainsKey(this._xamlDomItemIds[i]);
            this.SyncSingleXamlDomTreeRowVisual(i, wantSel);
        }
        this._xamlCtxSelectedId = primarySelId;
        if (primarySelId >= 0) {
            this.ScrollXamlDomItemIntoView(primarySelId);
        }
        return true;
    }

    public Dictionary<int, bool> _xamlAnimatedDomIds = new Dictionary<int, bool>();

    public void HostSetXamlAnimatedDomIds(string idsCsv) {
        this._xamlAnimatedDomIds = new Dictionary<int, bool>();
        if (idsCsv == null || idsCsv.Length == 0) { return; }
        string[] parts = idsCsv.Split(",");
        for (int i = 0; i < parts.Length; i += 1) {
            int id = ParseUtil.ParseInt(parts[i], -1);
            if (id >= 0) { this._xamlAnimatedDomIds[id] = true; }
        }
    }

    public void HostCommitXamlDomTree() {
        this._xamlDomItemHeaders = new UIElement[0];
        this._xamlOutlineDepths = new int[0];
        this._xamlDomItemTvis = new TreeViewItem[0];
        this._xamlDomItemIcons = new Path[0];
        this._xamlDomItemIconNames = new string[0];
        this._xamlDomItemTagTexts = new TextBlock[0];
        this._xamlDomItemNameTexts = new TextBlock[0];
        this._xamlDomItemSnipTexts = new TextBlock[0];
        this._xamlDomItemCntTexts = new TextBlock[0];
        this._xamlDomItemGutters = new StackPanel[0];
        this._xamlDomItemVisFlags = new bool[0];
        this._xamlDomItemLockFlags = new bool[0];
        this._xamlDomItemNonVisualFlags = new bool[0];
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
            bool hasNonVisAnc = false;
            if (!isNonVis && !this._xamlShowNonVisualNodes) {
                int ancId = this._xamlDomNodeParents[i];
                int gAnc = 0;
                while (ancId >= 0 && gAnc < 32 && idxById.ContainsKey(ancId)) {
                    int aIdx = idxById[ancId];
                    bool aNonVis = (this._xamlDomNodeNonVisual != null && aIdx < this._xamlDomNodeNonVisual.Length) ? this._xamlDomNodeNonVisual[aIdx] : false;
                    bool templateScopeRoot = this._xamlDomNodeParents[aIdx] < 0 &&
                        (this._xamlDomNodeTags[aIdx] == "DataTemplate" || this._xamlDomNodeTags[aIdx] == "ControlTemplate");
                    if (aNonVis && !templateScopeRoot) { hasNonVisAnc = true; break; }
                    ancId = this._xamlDomNodeParents[aIdx];
                    gAnc += 1;
                }
            }
            if ((isNonVis || hasNonVisAnc) && !this._xamlShowNonVisualNodes &&
                this._xamlDomNodeParents[i] >= 0) {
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
            if (tag == "Grid" || tag == "UniformGrid") { iconKey = "layout_grid"; }
            else if (tag == "StackPanel") { iconKey = "widget_stack"; }
            else if (tag == "WrapPanel") { iconKey = "layout_wrap"; }
            else if (tag == "DockPanel") { iconKey = "layout_dock"; }
            else if (tag == "Canvas") { iconKey = "layout_canvas"; }
            else if (tag == "ScrollViewer" || tag == "ScrollBar") { iconKey = "layout_scroll"; }
            else if (tag == "Button" || tag == "RepeatButton" || tag == "ToggleButton") { iconKey = "widget_btn"; }
            else if (tag == "TextBlock" || tag == "Label") { iconKey = "widget_text"; }
            else if (tag == "TextBox" || tag == "PasswordBox") { iconKey = "widget_textbox"; }
            else if (tag == "Slider") { iconKey = "widget_slider"; }
            else if (tag == "ProgressBar") { iconKey = "sliders"; }
            else if (tag == "CheckBox" || tag == "RadioButton") { iconKey = "widget_check"; }
            else if (tag == "ComboBox" || tag == "ListBox" || tag == "ListView") { iconKey = "list_columns"; }
            else if (tag == "Path" || tag == "Line" || tag == "Polygon" || tag == "Polyline") { iconKey = "pen_path"; }
            else if (tag == "Border") { iconKey = "shape_border"; }
            else if (tag == "Rectangle") { iconKey = "shape_rect"; }
            else if (tag == "Ellipse") { iconKey = "shape_ellipse"; }
            else if (tag == "Image" || tag == "RenderTargetView") { iconKey = "media_img"; }
            else if (tag == "MotionView") { iconKey = "motion_amob"; }

            var tvi = new TreeViewItem();
            var hdr = new Grid();
            hdr.SetColumnDefinitions("*,Auto");
            hdr.Height = 22.0f;
            hdr.ClipToBounds = true;
            hdr.HorizontalAlignment = HorizontalAlignment.Stretch;
            if (!isVis) { hdr.Opacity = 0.55f; }
            bool hasBindBadge = (this._xamlDomNodeHasBinding != null && i < this._xamlDomNodeHasBinding.Length) && this._xamlDomNodeHasBinding[i];
            bool hasTplBadge = (this._xamlDomNodeHasTemplate != null && i < this._xamlDomNodeHasTemplate.Length) && this._xamlDomNodeHasTemplate[i];
            int depth = 0;
            string path = capName.Length > 0 ? ("#" + capName) : tag;
            int parentWalk = capParentId;
            while (parentWalk >= 0 && depth < 128 && idxById.ContainsKey(parentWalk)) {
                int p = idxById[parentWalk];
                if (!includeNode[p]) { break; }
                string parentName = this._xamlDomNodeNames[p];
                path = ((parentName != null && parentName.Length > 0)
                    ? ("#" + parentName) : this._xamlDomNodeTags[p]) + " / " + path;
                parentWalk = this._xamlDomNodeParents[p];
                depth += 1;
            }
            string details = path + "\n" + tag + " · " + EditorMath.IntToStr(childCnt) + " children";
            if (snip != null && snip.Length > 0) { details += "\n" + snip; }
            if (hasBindBadge) { details += "\nData binding"; }
            if (hasTplBadge) { details += "\nTemplate or style"; }
            if (!isVis) { details += "\nHidden"; }
            if (isLck) { details += "\nLocked"; }
            hdr.SetToolTip(details);

            var leftRow = new Grid();
            leftRow.SetColumnDefinitions("14,*,Auto");
            leftRow.ColumnSpacing = 4.0f;
            leftRow.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(leftRow, 0);

            var adornments = new StackPanel();
            adornments.Orientation = Orientation.Horizontal;
            adornments.Spacing = 3.0f;
            adornments.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(adornments, 2);

            string iconTint = sel ? "Theme.TextOnAccent" : (isNonVis ? "Theme.TextMuted" : "Theme.TextSecondary");
            Path rowIc = this.MakeVectorIcon(iconKey, 12.0f, iconTint);
            UIElement.SetGridColumn(rowIc, 0);
            leftRow.AddChild(rowIc);

            var tagTb = new TextBlock(capName.Length > 0 ? capName : tag);
            tagTb.Name = "XamlOutlineLabel_" + EditorMath.IntToStr(capId);
            tagTb.FontSize = 12.0f;
            tagTb.FontWeight = sel ? "Bold" : "Normal";
            tagTb.TextTrimming = TextTrimming.CharacterEllipsis;
            tagTb.ClipToBounds = true;
            tagTb.SetToolTip(details);
            this.BindThemeForeground(tagTb, sel ? "Theme.TextOnAccent" : (isNonVis ? "Theme.TextMuted" : "Theme.TextPrimary"));
            tagTb.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(tagTb, 1);

            TextBlock rowNmTb = null;
            StackPanel rowGutter = null;

            if (this._renamingXamlElemId == eid) {
                var renBox = new TextBox();
                this.StyleStudioTextBox(renBox);
                renBox.Text = capName;
                renBox.PlaceholderText = "x:Name...";
                renBox.HorizontalAlignment = HorizontalAlignment.Stretch;
                renBox.MinWidth = 0.0f;
                renBox.Height = 22.0f;
                renBox.FontSize = 12.0f;
                renBox.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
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
                UIElement.SetGridColumn(renBox, 1);
                leftRow.AddChild(renBox);
            } else {
                leftRow.AddChild(tagTb);
                if (capName.Length > 0) {
                    var typeLabel = new TextBlock(tag);
                    typeLabel.FontSize = 10.5f;
                    typeLabel.MaxWidth = 58.0f;
                    typeLabel.TextTrimming = TextTrimming.CharacterEllipsis;
                    typeLabel.VerticalAlignment = VerticalAlignment.Center;
                    typeLabel.Visibility = Visibility.Collapsed;
                    this.BindThemeForeground(typeLabel, sel ? "Theme.TextOnAccent" : "Theme.TextMuted");
                    rowNmTb = typeLabel;
                    adornments.AddChild(typeLabel);
                }
            }
            if (this._xamlWorkspaceMode == "Animate" && this._xamlAnimatedDomIds.ContainsKey(capId)) {
                var aDia = new TextBlock("◆");
                aDia.FontSize = 10.0f;
                aDia.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(aDia, "Theme.Warning");
                aDia.SetToolTip("Animated in this XAML name scope");
                adornments.AddChild(aDia);
            }
            if (hasTplBadge) {
                var tBadge = new Border();
                tBadge.CornerRadius = new CornerRadius(2.5f);
                tBadge.Padding = new Thickness(3.0f, 0.0f, 3.0f, 0.0f);
                tBadge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(tBadge, "Theme.BgInput");
                var tTb = new TextBlock("T▸");
                tTb.FontSize = 9.5f;
                tTb.FontWeight = "Bold";
                this.BindThemeForeground(tTb, "Theme.BadgeXaml");
                tBadge.Child = tTb;
                tBadge.SetToolTip("Open the shared original template without copying it.");
                tBadge.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                    bool item = capTag == "ItemsControl" || capTag == "ListBox" || capTag == "ListView" || capTag == "ComboBox" || capTag == "TabControl";
                    string tEnc = self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                  self.EncodePayloadPair("extra.itemTemplate", item ? "1" : "0") +
                                  self.EncodePayloadPair("extra.autoTemplate", "1");
                    self.DispatchCommand("xaml_open_template_original", tEnc);
                    if (e != null) { e.Handled = true; }
                };
                adornments.AddChild(tBadge);
            }
            leftRow.AddChild(adornments);
            hdr.AddChild(leftRow);

            if (!isNonVis) {
                var gutterRow = new StackPanel();
                gutterRow.Orientation = Orientation.Horizontal;
                gutterRow.Spacing = 2.0f;
                gutterRow.VerticalAlignment = VerticalAlignment.Center;
                gutterRow.Margin = new Thickness(4.0f, 0.0f, 2.0f, 0.0f);
                bool pinGutter = (!isVis || isLck || sel);
                gutterRow.Name = pinGutter ? "TreeGutterPinned" : "TreeGutterHover";
                gutterRow.Opacity = pinGutter ? 1.0f : 0.0f;
                UIElement.SetGridColumn(gutterRow, 1);

                var eyeBtn = new Border();
                eyeBtn.Width = 18.0f;
                eyeBtn.Height = 18.0f;
                eyeBtn.CornerRadius = new CornerRadius(3.0f);
                eyeBtn.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(eyeBtn, "Theme.Transparent");
                eyeBtn.SetToolTip("Click: Toggle Design-Time Hidden (d:IsHidden) · Alt+Click: Toggle Runtime Visibility");
                Path eyeIc = this.MakeVectorIcon(isVis ? "eye" : "eye_off", 11.0f,
                    !isVis ? "Theme.Warning" : (sel ? "Theme.TextOnAccent" : "Theme.TextMuted"));
                eyeIc.HorizontalAlignment = HorizontalAlignment.Center;
                eyeIc.VerticalAlignment = VerticalAlignment.Center;
                eyeBtn.Child = eyeIc;
                eyeBtn.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                    bool altHeld = (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt()));
                    string encVis = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                    self.EncodePayloadPair("extra.runtimeVisibility", altHeld ? "1" : "0");
                    self.DispatchCommand("xaml_toggle_element_visibility", encVis);
                    if (e != null) { e.Handled = true; }
                };
                gutterRow.AddChild(eyeBtn);

                var lockBtn = new Border();
                lockBtn.Width = 18.0f;
                lockBtn.Height = 18.0f;
                lockBtn.CornerRadius = new CornerRadius(3.0f);
                lockBtn.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(lockBtn, "Theme.Transparent");
                Path lockIc = this.MakeVectorIcon(isLck ? "lock" : "unlock", 11.0f,
                    isLck ? "Theme.Warning" : (sel ? "Theme.TextOnAccent" : "Theme.TextMuted"));
                lockIc.HorizontalAlignment = HorizontalAlignment.Center;
                lockIc.VerticalAlignment = VerticalAlignment.Center;
                lockBtn.Child = lockIc;
                lockBtn.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                    string encLck = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                    self.DispatchCommand("xaml_toggle_element_locked", encLck);
                    if (e != null) { e.Handled = true; }
                };
                gutterRow.AddChild(lockBtn);
                rowGutter = gutterRow;
                hdr.AddChild(gutterRow);
            }

            hdr.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                if (e != null && !e.Handled) {
                    self.OpenXamlDomNodeContextMenu(hdr, capId, capTag, capName, e.X, e.Y);
                    e.Handled = true;
                }
            };

            this._xamlDomItemHeaders.Push(hdr);
            this._xamlOutlineDepths.Push(depth);
            this._xamlDomItemTvis.Push(tvi);
            this._xamlDomItemIcons.Push(rowIc);
            this._xamlDomItemIconNames.Push(iconKey);
            this._xamlDomItemTagTexts.Push(tagTb);
            this._xamlDomItemNameTexts.Push(rowNmTb);
            this._xamlDomItemSnipTexts.Push(null);
            this._xamlDomItemCntTexts.Push(null);
            this._xamlDomItemGutters.Push(rowGutter);
            this._xamlDomItemVisFlags.Push(isVis);
            this._xamlDomItemLockFlags.Push(isLck);
            this._xamlDomItemNonVisualFlags.Push(isNonVis);
            this._xamlDomItemIds.Push(eid);
            this._xamlDomItemParentIds.Push(capParentId);
            this._xamlDomItemTags.Push(capTag);
            this._xamlDomItemSiblingIndices.Push(capSibIdx);

            tvi.SetHeader(hdr);
            bool collapsed = (this._xamlDomCollapsed != null && this._xamlDomCollapsed.ContainsKey(eid) && this._xamlDomCollapsed[eid]);
            tvi.IsExpanded = (qFilter.Length > 0) ? true : !collapsed;
            tvi.IsSelected = sel;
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
                if (e.ClickCount >= 2 && capTag == "MotionView") {
                    string dEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                  self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                    self.DispatchCommand("drill_down", dEnc);
                    e.Handled = true;
                    return;
                }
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
        // Attach all child items while detached, then attach roots ONCE to XamlDomTree
        var rootIds = new int[0];
        for (int i = 0; i < totalNodes; i += 1) {
            int eid = this._xamlDomNodeIds[i];
            int pid = this._xamlDomNodeParents[i];
            if (!map.ContainsKey(eid)) { continue; }
            if (pid >= 0 && map.ContainsKey(pid)) {
                map[pid].AddItem(map[eid]);
            } else {
                rootIds.Push(eid);
            }
        }
        for (int ri = 0; ri < rootIds.Length; ri += 1) {
            TreeViewItem rootTvi = map[rootIds[ri]];
            this.PolishStudioTreeItemRecursive(rootTvi, 1.0f, 8.0f, 1.0f, 0);
            this.XamlDomTree.AddItem(rootTvi);
        }
        this.PolishStudioTreeViewChrome(this.XamlDomTree, 1.0f);
        this.SyncXamlOutlineWidths();
        this.PolishTreeHoverGutter(this.XamlDomTree);
        if (this._xamlCtxSelectedId >= 0 && map.ContainsKey(this._xamlCtxSelectedId)) {
            this.XamlDomTree.SelectTreeItem(map[this._xamlCtxSelectedId]);
            this.ScrollXamlDomItemIntoView(this._xamlCtxSelectedId);
        } else {
            for (int si = 0; si < this._xamlDomItemIds.Length; si += 1) {
                if (this._xamlDomItemTvis[si] != null && this._xamlDomItemTvis[si].IsSelected) {
                    this.XamlDomTree.SelectTreeItem(this._xamlDomItemTvis[si]);
                    this.ScrollXamlDomItemIntoView(this._xamlDomItemIds[si]);
                    break;
                }
            }
        }
    }

    public void HostClearXamlElementProps() {
        this._xamlPropNames = new string[0];
        this._xamlPropVals = new string[0];
        this._xamlPropExplicit = new bool[0];
        this._xamlPropSourceKinds = new int[0];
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
        string lt = (langTag == "cs") ? "CS" : "RS";
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = lt; }
        if (this._ctxInspPathText != null) { this._ctxInspPathText.Text = relPath == null ? "" : relPath; }
        if (this._scriptCtxStatsText != null) {
            this._scriptCtxStatsText.Text = EditorMath.IntToStr(lineCount) + " lines · " +
                                            EditorMath.IntToStr(charCount) + " B";
        }
        this.UpdateProblemsTabBadgeVisual();
    }

    public void HostBeginScriptOutline(string path) {
        if (this._scriptOutlinePath != path) {
            this._scriptOutlinePath = path;
            this._scriptOutlineExpanded = new Dictionary<string, bool>();
        }
        this.HostClearScriptOutline();
    }

    public void HostClearScriptOutline() {
        this._scrSymKinds = new string[0];
        this._scrSymNames = new string[0];
        this._scrSymDetails = new string[0];
        this._scrSymVis = new string[0];
        this._scrSymDepths = new int[0];
        this._scrSymLines = new int[0];
    }

    public void HostAddScriptSymbol(string kind, string symName, int line1) {
        this.HostAddScriptSymbolEx(kind, symName, "", "", 0, line1);
    }

    public void HostAddScriptSymbolEx(string kind, string symName, string detail, string vis, int depth, int line1) {
        if (this._scrSymKinds == null) { this.HostClearScriptOutline(); }
        this._scrSymKinds.Push(kind == null ? "sym" : kind);
        this._scrSymNames.Push(symName == null ? "" : symName);
        this._scrSymDetails.Push(detail == null ? "" : detail);
        this._scrSymVis.Push(vis == null ? "" : vis);
        this._scrSymDepths.Push(depth >= 0 ? depth : 0);
        this._scrSymLines.Push(line1);
    }

    public void HostCommitScriptOutline() {
        this.RebuildScriptExportsUi();
    }

    internal void RebuildScriptExportsUi() {
        if (this._scriptExportsPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._scriptExportsPanel);
        var self = this;
        int total = this._scrSymNames != null ? this._scrSymNames.Length : 0;
        int shown = 0;
        for (int i = 0; i < total; i += 1) {
            string kind = (this._scrSymKinds != null && i < this._scrSymKinds.Length && this._scrSymKinds[i] != null) ? this._scrSymKinds[i] : "";
            if (kind != "field" && kind != "prop") { continue; }
            string vis = (this._scrSymVis != null && i < this._scrSymVis.Length && this._scrSymVis[i] != null) ? this._scrSymVis[i] : "";
            if (vis == "private") { continue; }
            string nm = this._scrSymNames[i] == null ? "" : this._scrSymNames[i];
            string det = (this._scrSymDetails != null && i < this._scrSymDetails.Length && this._scrSymDetails[i] != null) ? this._scrSymDetails[i] : "";
            int capLn = this._scrSymLines[i];
            shown += 1;

            var rowBorder = new Border();
            rowBorder.CornerRadius = new CornerRadius(3.0f);
            rowBorder.Padding = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
            rowBorder.Background = Brushes.Transparent();
            Border capRow = rowBorder;
            rowBorder.AddStateInvalidatedHook(() => {
                capRow.Background = capRow.IsMouseOver ? self.ThemeBrush("Theme.BgHover") : Brushes.Transparent();
            });
            rowBorder.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                self.DispatchCommand("code_goto_line", self.EncodePayloadPair("codeLine", EditorMath.IntToStr(capLn)));
                if (e != null) { e.Handled = true; }
            };

            var rg = new Grid();
            rg.SetColumnDefinitions("Auto,*,Auto");
            rg.ColumnSpacing = 5.0f;

            var pill = new Border();
            pill.CornerRadius = new CornerRadius(2.5f);
            pill.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
            pill.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeBackground(pill, "Theme.BadgeScript");
            var pillTb = new TextBlock("Export");
            pillTb.FontSize = 11.5f;
            pillTb.FontWeight = "SemiBold";
            this.BindThemeForeground(pillTb, "Theme.AccentHover");
            pill.Child = pillTb;
            UIElement.SetGridColumn(pill, 0);

            var nameFlow = new StackPanel();
            nameFlow.Orientation = Orientation.Horizontal;
            nameFlow.Spacing = 5.0f;
            nameFlow.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(nameFlow, 1);

            var nmTb = new TextBlock(nm);
            nmTb.FontSize = 12.0f;
            this.BindThemeForeground(nmTb, "Theme.TextPrimary");
            nameFlow.AddChild(nmTb);

            if (det != null && det.Length > 0) {
                var detTb = new TextBlock(det);
                detTb.FontSize = 11.5f;
                detTb.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
                detTb.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(detTb, "Theme.TextMuted");
                nameFlow.AddChild(detTb);
            }

            var lnTb = new TextBlock(":" + EditorMath.IntToStr(capLn));
            lnTb.FontSize = 11.5f;
            lnTb.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
            lnTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lnTb, "Theme.TextMuted");
            UIElement.SetGridColumn(lnTb, 2);

            rg.AddChild(pill);
            rg.AddChild(nameFlow);
            rg.AddChild(lnTb);
            rowBorder.Child = rg;
            this._scriptExportsPanel.AddChild(rowBorder);
        }

        if (shown == 0) {
            var emptyTb = new TextBlock(this.LocText("CtxNoExportProps", "No public / [Export] properties declared"));
            emptyTb.FontSize = 11.5f;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            this._scriptExportsPanel.AddChild(emptyTb);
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
        this.RebuildBottomProblemsRows();
        this.RebuildScriptDiagnosticsSummaryUi();
    }

    internal void RebuildScriptDiagnosticsSummaryUi() {
        if (this._scriptDiagPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._scriptDiagPanel);
        var self = this;
        int count = this._scrDiagLines != null ? this._scrDiagLines.Length : 0;
        if (count == 0) {
            var okRow = new StackPanel();
            okRow.Orientation = Orientation.Horizontal;
            okRow.Spacing = 5.0f;
            okRow.VerticalAlignment = VerticalAlignment.Center;
            okRow.AddChild(this.MakeVectorIcon("check", 12.0f, "Theme.Success"));
            var okTb = new TextBlock(this.LocText("CtxNoScriptErrors", "No compiler diagnostics").Replace("✓ ", "").Replace("✓", ""));
            okTb.FontSize = 11.5f;
            okTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(okTb, "Theme.Success");
            okRow.AddChild(okTb);
            this._scriptDiagPanel.AddChild(okRow);
            return;
        }

        int maxShown = count > 8 ? 8 : count;
        for (int i = 0; i < maxShown; i += 1) {
            int capLn = this._scrDiagLines[i];
            int col = (this._scrDiagCols != null && i < this._scrDiagCols.Length) ? this._scrDiagCols[i] : 1;
            string msg = (this._scrDiagMsgs != null && i < this._scrDiagMsgs.Length) ? this._scrDiagMsgs[i] : "";

            var btn = new Button();
            btn.SetContent("Ln " + EditorMath.IntToStr(capLn) + ":" + EditorMath.IntToStr(col) + " · " + msg);
            btn.Height = 24.0f;
            btn.FontSize = 11.5f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            btn.CornerRadius = new CornerRadius(3.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, "Theme.BgInput");
            this.BindThemeForeground(btn, "Theme.Danger");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("code_goto_line", self.EncodePayloadPair("codeLine", EditorMath.IntToStr(capLn)));
            };
            this._scriptDiagPanel.AddChild(btn);
        }

        if (count > maxShown) {
            var moreBtn = this.MakeTinyButton(
                "+" + EditorMath.IntToStr(count - maxShown) + " more in Diagnostics...",
                "Open Diagnostics Panel",
                "Theme.BgSurface", "Theme.Warning", "");
            this.MarkButtonLocalChrome(moreBtn);
            moreBtn.Click += (object s, RoutedEventArgs e) => { self.OpenBottomProblemsPane(); };
            this._scriptDiagPanel.AddChild(moreBtn);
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
        if (this._scriptCtxRefsTitle != null) { this._scriptCtxRefsTitle.Visibility = Visibility.Visible; }
        if (this._scriptRefsCard != null) { this._scriptRefsCard.Visibility = Visibility.Visible; }
        bool hasRefs = this._scrRefEntIds.Length > 0;
        if (!hasRefs) {
            var emptyRefTb = new TextBlock(this.LocText("CtxNoEntityRefs", "Not attached to any entity in active scene"));
            emptyRefTb.FontSize = 11.5f;
            this.BindThemeForeground(emptyRefTb, "Theme.TextMuted");
            this._scriptRefsPanel.AddChild(emptyRefTb);
            return;
        }
        for (int i = 0; i < this._scrRefEntIds.Length; i += 1) {
            int eid = this._scrRefEntIds[i];
            int capEid = eid;
            string enm = this._scrRefEntNames[i];
            string st = this._scrRefTypeNames[i];
            var btn = new Button();
            btn.SetContent("#" + EditorMath.IntToStr(eid) + " " + enm + " (" + st + ")");
            btn.Height = 24.0f;
            btn.FontSize = 12.0f;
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
                self.HostActivateDockPane("viewport");
            };
            this._scriptRefsPanel.AddChild(btn);
        }
    }

    // ---- Graph Context Host APIs ----
    public void HostSetGraphContextHeader(string relPath, string domainLabel, int nodeCount, int linkCount) {
        this._graphCtxDomainUi = (domainLabel == null || domainLabel.Length == 0) ? "FSM" : domainLabel;
        this._graphCtxNodeCountUi = nodeCount;
        this._graphCtxLinkCountUi = linkCount;
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = this._graphCtxDomainUi; }
        if (this._ctxInspPathText != null) { this._ctxInspPathText.Text = relPath == null ? "" : relPath; }
        if (this._graphCtxStatsText != null) {
            this._graphCtxStatsText.Text = "Domain: " + this._graphCtxDomainUi +
                                           " | " + EditorMath.IntToStr(nodeCount) + " nodes | " +
                                           EditorMath.IntToStr(linkCount) + " links";
        }
        this.RebuildGraphSummaryUi();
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
        this.RebuildHierarchyGraphList();
        this.RebuildGraphSummaryUi();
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
            btn.SetContent((init ? "* " : "") + title + " (" + cat + ")");
            btn.Height = 24.0f;
            btn.FontSize = 12.0f;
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

    internal void RebuildGraphSummaryUi() {
        if (this._graphSummaryPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._graphSummaryPanel);
        var self = this;

        int total = this._gCtxNodeIds != null ? this._gCtxNodeIds.Length : 0;
        string entryId = "";
        string entryTitle = "";
        int stateCount = 0;
        int logicCount = 0;
        for (int i = 0; i < total; i += 1) {
            if (this._gCtxNodeInitials != null && i < this._gCtxNodeInitials.Length && this._gCtxNodeInitials[i] && entryId.Length == 0) {
                entryId = this._gCtxNodeIds[i] == null ? "" : this._gCtxNodeIds[i];
                entryTitle = (this._gCtxNodeTitles != null && i < this._gCtxNodeTitles.Length && this._gCtxNodeTitles[i] != null)
                    ? this._gCtxNodeTitles[i]
                    : entryId;
            }
            string cat = (this._gCtxNodeCats != null && i < this._gCtxNodeCats.Length && this._gCtxNodeCats[i] != null)
                ? this._gCtxNodeCats[i].ToLower()
                : "";
            if (cat.Contains("state") || cat.Contains("entry") || cat.Contains("root") || cat.Contains("out")) {
                stateCount += 1;
            } else {
                logicCount += 1;
            }
        }

        string domUpper = this._graphCtxDomainUi != null ? this._graphCtxDomainUi.ToUpper() : "FSM";
        string targetDesc = (domUpper.Contains("SHADER") || domUpper.Contains("MAT"))
            ? "Target: GLSL / Shader Pipeline"
            : "Target: Deterministic .g.rs Codegen";
        var targetTb = new TextBlock(targetDesc);
        targetTb.FontSize = 12.0f;
        this.BindThemeForeground(targetTb, "Theme.TextSecondary");
        this._graphSummaryPanel.AddChild(targetTb);

        var countsTb = new TextBlock(
            "Primary States/Outputs: " + EditorMath.IntToStr(stateCount) +
            " · Action/Math Nodes: " + EditorMath.IntToStr(logicCount) +
            " · Links: " + EditorMath.IntToStr(this._graphCtxLinkCountUi));
        countsTb.FontSize = 11.5f;
        this.BindThemeForeground(countsTb, "Theme.TextMuted");
        this._graphSummaryPanel.AddChild(countsTb);

        if (entryId.Length > 0) {
            string capEntry = entryId;
            var entryBtn = new Button();
            this.SetIconChipContent(entryBtn, "play", "Entry Node: " + entryTitle + " (" + entryId + ")", "Theme.AccentHover", "Theme.AccentHover", 11.5f);
            entryBtn.Height = 24.0f;
            entryBtn.FontSize = 11.5f;
            entryBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            entryBtn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            entryBtn.CornerRadius = new CornerRadius(3.0f);
            entryBtn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(entryBtn, "Theme.BorderFocus");
            this.BindThemeBackground(entryBtn, "Theme.AccentSubtle");
            this.BindThemeForeground(entryBtn, "Theme.AccentHover");
            this.MarkButtonLocalChrome(entryBtn);
            entryBtn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("graphNodeId", capEntry) +
                             self.EncodePayloadPair("extra.selectedIds", capEntry);
                self.DispatchCommand("graph_select_nodes", enc);
            };
            this._graphSummaryPanel.AddChild(entryBtn);

            var readyRow = new StackPanel();
            readyRow.Orientation = Orientation.Horizontal;
            readyRow.Spacing = 5.0f;
            readyRow.VerticalAlignment = VerticalAlignment.Center;
            readyRow.AddChild(this.MakeVectorIcon("check", 12.0f, "Theme.Success"));
            var readyTb = new TextBlock(this.LocText("CtxGraphReady", "Graph entry valid · Ready to compile").Replace("✓ ", "").Replace("✓", ""));
            readyTb.FontSize = 11.5f;
            readyTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(readyTb, "Theme.Success");
            readyRow.AddChild(readyTb);
            this._graphSummaryPanel.AddChild(readyRow);
        } else if (total == 0) {
            var emptyTb = new TextBlock(this.LocText("CtxGraphEmpty", "Empty graph · Click +Node to add an initial node"));
            emptyTb.FontSize = 11.5f;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            this._graphSummaryPanel.AddChild(emptyTb);
        } else {
            var warnRow = new StackPanel();
            warnRow.Orientation = Orientation.Horizontal;
            warnRow.Spacing = 5.0f;
            warnRow.VerticalAlignment = VerticalAlignment.Center;
            warnRow.AddChild(this.MakeVectorIcon("warning", 12.0f, "Theme.Warning"));
            var warnTb = new TextBlock(this.LocText("CtxGraphNoEntry", "No initial/output node marked in graph").Replace("⚠ ", "").Replace("⚠", ""));
            warnTb.FontSize = 11.5f;
            warnTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(warnTb, "Theme.Warning");
            warnRow.AddChild(warnTb);
            this._graphSummaryPanel.AddChild(warnRow);
        }
    }

    // ---- Sequencer Context Host APIs ----
    public void HostSetSequencerContextHeader(string relPath, float curTime, float duration, bool isPlaying, bool autoKey, int trackCount, int keyCount) {
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = "SEQ"; }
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
            btn.Height = 24.0f;
            btn.FontSize = 12.0f;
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
        if (this._ctxInspBadge != null) { this._ctxInspBadge.Text = isPrefab ? "PREFAB" : "SCENE"; }
        if (this._ctxInspPathText != null) { this._ctxInspPathText.Text = this._sceneAssetCtxPath; }
        if (this._sceneAssetCtxInfo != null) {
            this._sceneAssetCtxInfo.Text = (isPrefab ? "Prefab Asset: " : "Scene Asset: ") + this._sceneAssetCtxPath +
                                           (isActiveScene ? " (Currently Active)" : "");
        }
        if (this._btnCtxOpenScene != null) {
            this.SetInspectorActionLabel(this._btnCtxOpenScene, "folder_open", isPrefab
                ? this.BpLoc("BtnEditPrefabIsolate", "Edit Prefab (Isolate)", "独立编辑预制体")
                : this.LocText("BtnOpenScene", "Open Scene"), "Theme.TextOnAccent");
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
            this.SetInspectorActionLabel(this._btnCtxInspBack, "chevron_left", this.GetInspectorBackButtonLabel(), "Theme.AccentHover");
            string target = (this._inspectorBackTargetLabel != null && this._inspectorBackTargetLabel.Length > 0)
                ? this._inspectorBackTargetLabel
                : this.LocText("BtnBackToEntity", "Entity");
            this._btnCtxInspBack.SetToolTip(this.LocText("TipBackToTarget", "Return Inspector to ") + target);
        }
        if (this._xamlCtxTreeTitle != null) { this._xamlCtxTreeTitle.Text = this.LocText("CtxXamlTreeTitle", "XAML Visual Tree"); }
        if (this._xamlCtxPropsTitle != null) { this._xamlCtxPropsTitle.Text = this.LocText("CtxXamlPropsTitle", "Element Properties"); }
        if (this._scriptCtxExportsTitle != null) { this._scriptCtxExportsTitle.Text = this.LocText("CtxScriptExportsTitle", "[Export] Properties"); }
        if (this._scriptCtxDiagsTitle != null) { this._scriptCtxDiagsTitle.Text = this.LocText("CtxScriptDiagsTitle", "Diagnostics Summary"); }
        if (this._scriptCtxRefsTitle != null) { this._scriptCtxRefsTitle.Text = this.LocText("CtxScriptRefsTitle", "Attached Entities"); }
        if (this._graphCtxNodesTitle != null) { this._graphCtxNodesTitle.Text = this.LocText("CtxGraphNodesTitle", "Graph Nodes"); }
        if (this._graphCtxSummaryTitle != null) { this._graphCtxSummaryTitle.Text = this.LocText("CtxGraphSummaryTitle", "Graph Overview & Diagnostics"); }
        if (this._seqCtxTracksTitle != null) { this._seqCtxTracksTitle.Text = this.LocText("CtxSeqTracksTitle", "Animation Tracks"); }
        if (this._btnCtxOpenScene != null) {
            this.SetInspectorActionLabel(this._btnCtxOpenScene, "folder_open", this._sceneAssetCtxIsPrefab
                ? this.BpLoc("BtnEditPrefabIsolate", "Edit Prefab (Isolate)", "独立编辑预制体")
                : this.LocText("BtnOpenScene", "Open Scene"), "Theme.TextOnAccent");
        }
        if (this._btnCtxSpawnPrefab != null) { this.SetInspectorActionLabel(this._btnCtxSpawnPrefab, "cube_add", this.LocText("BtnSpawn", "+Spawn"), "Theme.TextOnAccent"); }
        if (this._btnCtxIsolatePrefab != null) { this.SetInspectorActionLabel(this._btnCtxIsolatePrefab, "prefab", this.LocText("BtnIsolate", "Isolate"), "Theme.TextOnAccent"); }
        if (this._btnCtxFindSceneRefs != null) { this.SetInspectorActionLabel(this._btnCtxFindSceneRefs, "search_scan", this.LocText("BtnRefs", "Refs"), "Theme.TextSecondary"); }
        if (this._xamlInspFilterBox != null) {
            this._xamlInspFilterBox.PlaceholderText = this.LocText("InspFilterPropsHint", "Filter properties (Margin, Brush, Text...)");
        }
        if (this._xamlObjectsSearchBox != null) {
            this._xamlObjectsSearchBox.PlaceholderText = this.LocText("XamlFilterObjectsHint", "Filter Objects & Timeline (<Tag>, #Name, Text)...");
        }
        if (this._btnXamlExitScope != null) {
            this.SetDualIconButtonContent(
                this._btnXamlExitScope,
                "exit_iso",
                "BtnExitTemplateScope",
                this.LocText("BtnExitTemplateScope", "Exit Template Scope").Replace("← ", "").Replace("←", ""),
                "Theme.TextOnAccent",
                "Theme.TextOnAccent",
                11.5f);
        }
        if (this._xamlPropsPanel != null && this._rightContextModeUi == "Xaml") {
            this.RebuildBlendXamlInspector(this._xamlLastInspectedTag, this._xamlCtxSelectedId, this._xamlLastInspectedLine1);
        }
        this.RebuildScriptDiagnosticsSummaryUi();
        this.RebuildGraphSummaryUi();
    }
}
