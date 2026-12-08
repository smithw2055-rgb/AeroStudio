module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public class StudioNodeGraphCanvas : NodeGraphCanvas {
    private StudioShell _shell;

    public StudioNodeGraphCanvas(StudioShell shell) : base() {
        this._shell = shell;
        this.Focusable = true;
    }

    public override string GetTypeName() {
        return "NodeGraphCanvas";
    }

    public override void OnMouseLeftButtonDown(MouseButtonEventArgs e) {
        this.Focus();
        if (this._shell != null) {
            this._shell.OnGraphCanvasLeftDown(e);
        }
    }

    public override void OnMouseRightButtonDown(MouseButtonEventArgs e) {
        this.Focus();
        if (this._shell != null) {
            this._shell.OnGraphCanvasRightDown(e);
        }
    }

    public override void OnMouseMove(MouseEventArgs e) {
        if (this._shell != null) {
            this._shell.OnGraphCanvasMouseMove(e);
        }
    }

    public override void OnMouseLeftButtonUp(MouseButtonEventArgs e) {
        if (this._shell != null) {
            this._shell.OnGraphCanvasLeftUp(e);
        }
    }

    public override void OnMouseRightButtonUp(MouseButtonEventArgs e) {
        if (this._shell != null) {
            this._shell.OnGraphCanvasRightUp(e);
        }
    }

    public override void OnMouseMiddleButtonDown(MouseButtonEventArgs e) {
        this.Focus();
        if (this._shell != null) {
            this._shell.OnGraphCanvasMiddleDown(e);
        }
    }

    public override void OnMouseMiddleButtonUp(MouseButtonEventArgs e) {
        if (this._shell != null) {
            this._shell.OnGraphCanvasMiddleUp(e);
        }
    }

    public override void OnMouseWheel(MouseWheelEventArgs e) {
        if (this._shell != null) {
            this._shell.OnGraphCanvasWheel(e);
        }
    }

    public override void OnKeyDown(KeyEventArgs e) {
        if (this._shell != null && e != null && !e.Handled) {
            this._shell.OnGraphCanvasKeyDown(e);
        }
    }
}

public class StudioMotionSmCanvas : NodeGraphCanvas {
    private StudioShell _shell;

    public StudioMotionSmCanvas(StudioShell shell) : base() {
        this._shell = shell;
        this.Focusable = true;
    }

    public override string GetTypeName() {
        return "NodeGraphCanvas";
    }

    public override void OnMouseLeftButtonDown(MouseButtonEventArgs e) {
        this.Focus();
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasLeftDown(e);
        }
    }

    public override void OnMouseRightButtonDown(MouseButtonEventArgs e) {
        this.Focus();
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasRightDown(e);
        }
    }

    public override void OnMouseMove(MouseEventArgs e) {
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasMouseMove(e);
        }
    }

    public override void OnMouseLeftButtonUp(MouseButtonEventArgs e) {
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasLeftUp(e);
        }
    }

    public override void OnMouseRightButtonUp(MouseButtonEventArgs e) {
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasRightUp(e);
        }
    }

    public override void OnMouseMiddleButtonDown(MouseButtonEventArgs e) {
        this.Focus();
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasMiddleDown(e);
        }
    }

    public override void OnMouseMiddleButtonUp(MouseButtonEventArgs e) {
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasMiddleUp(e);
        }
    }

    public override void OnMouseWheel(MouseWheelEventArgs e) {
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasWheel(e);
        }
    }

    public override void OnKeyDown(KeyEventArgs e) {
        if (this._shell != null) {
            this._shell.OnMotionSmCanvasKeyDown(e);
        }
    }
}

public partial class StudioShell {
    public CustomDrawElement GraphOverlayCanvas;
    public Popup GraphSearchPopup;
    public TextBox _graphSearchBox;
    public StackPanel _graphSearchList;

    private string[] _gNodeIds;
    private string[] _gNodeTitles;
    private string[] _gNodeCats;
    private float[] _gNodeXs;
    private float[] _gNodeYs;
    private float[] _gNodeWs;
    private float[] _gNodeHs;
    private string[] _gNodeIns;
    private string[] _gNodeOuts;
    private bool[] _gNodeInitial;
    private bool[] _gNodeActiveRt;
    private bool[] _gNodeSelected;
    private NodeGraphNodeData[] _gNodeObjects;

    private string[] _gLinkFroms;
    private int[] _gLinkFromPins;
    private string[] _gLinkTos;
    private int[] _gLinkToPins;
    private bool[] _gLinkHotRt;
    private NodeGraphLinkData[] _gLinkObjects;

    private string[] _gCatalogKinds;
    private string[] _gCatalogNames;
    private string[] _gCatalogCats;
    private string[] _gCatalogDescs;

    private bool _gPinDragActive = false;
    private string _gPinDragNodeId = "";
    private string _gPinDragPinName = "";
    internal bool _gPendingWireActive = false;
    internal string _gPendingWireNodeId = "";
    internal string _gPendingWirePinName = "";
    internal bool _gPendingWireIsOut = true;
    private int _gPinDragPinIdx = 0;
    private bool _gPinDragIsOut = true;
    private float _gPinDragStartWX = 0.0f;
    private float _gPinDragStartWY = 0.0f;
    private float _gPinDragCurWX = 0.0f;
    private float _gPinDragCurWY = 0.0f;

    private bool _gMultiDragActive = false;
    private float _gDragStartWX = 0.0f;
    private float _gDragStartWY = 0.0f;
    private float[] _gDragOrigXs;
    private float[] _gDragOrigYs;
    private bool _gMarqueeActive = false;
    private float _gMarqueeX0 = 0.0f;
    private float _gMarqueeY0 = 0.0f;
    private float _gMarqueeX1 = 0.0f;
    private float _gMarqueeY1 = 0.0f;
    private bool _gPanActive = false;
    private bool _gRmbPanCandidate = false;
    private bool _gRmbDidPan = false;
    private float _gPanLastSX = 0.0f;
    private float _gPanLastSY = 0.0f;
    private float _gRmbDownSX = 0.0f;
    private float _gRmbDownSY = 0.0f;
    private float _gPopupWorldX = 120.0f;
    private float _gPopupWorldY = 120.0f;

    // Sequencer 2.0 UI state
    public StackPanel SequencerTrackStrip;
    private Button _btnSeqCopy;
    private Button _btnSeqPaste;
    private Button _btnSeqDelKey;
    private Button _btnSeqZoomFit;
    private Button _btnSeqBezier;
    private string[] _seqTrackLabels;
    private int[] _seqTrackIndices;
    private bool[] _seqTrackActive;
    private int[] _seqKeyTrackIdx;
    private int[] _seqKeyIdx;
    private float[] _seqKeyInT;
    private float[] _seqKeyOutT;
    private float[] _seqKeyInHT;
    private float[] _seqKeyInHV;
    private float[] _seqKeyOutHT;
    private float[] _seqKeyOutHV;
    private bool[] _seqKeySelected;

    private float _seqViewStart = 0.0f;
    private float _seqViewEnd = 2.0f;
    private bool _seqViewInitialized = false;
    private bool _seqAutoFitVal = true;
    private float _seqValMin = -1.0f;
    private float _seqValMax = 1.0f;
    private string _seqDragMode = "";
    private float _seqDragStartT = 0.0f;
    private float _seqDragStartV = 0.0f;
    private float[] _seqDragOrigT;
    private float[] _seqDragOrigV;
    private int _seqActiveKeyArrIdx = -1;
    private float _seqPanLastX = 0.0f;
    private float _seqPanLastY = 0.0f;
    private float _seqMarqueeX0 = 0.0f;
    private float _seqMarqueeY0 = 0.0f;
    private float _seqMarqueeX1 = 0.0f;
    private float _seqMarqueeY1 = 0.0f;
    internal Button _btnGraphSplitScript;
    internal Button _btnGraphPalette;

    private void InitGraphAndSequencerArrays() {
        this._gNodeIds = new string[0];
        this._gNodeTitles = new string[0];
        this._gNodeCats = new string[0];
        this._gNodeXs = new float[0];
        this._gNodeYs = new float[0];
        this._gNodeWs = new float[0];
        this._gNodeHs = new float[0];
        this._gNodeIns = new string[0];
        this._gNodeOuts = new string[0];
        this._gNodeInitial = new bool[0];
        this._gNodeActiveRt = new bool[0];
        this._gNodeSelected = new bool[0];
        this._gNodeObjects = new NodeGraphNodeData[0];
        this._gLinkFroms = new string[0];
        this._gLinkFromPins = new int[0];
        this._gLinkTos = new string[0];
        this._gLinkToPins = new int[0];
        this._gLinkHotRt = new bool[0];
        this._gLinkObjects = new NodeGraphLinkData[0];
        this._gCatalogKinds = new string[0];
        this._gCatalogNames = new string[0];
        this._gCatalogCats = new string[0];
        this._gCatalogDescs = new string[0];
        this._gDragOrigXs = new float[0];
        this._gDragOrigYs = new float[0];

        this._seqTrackLabels = new string[0];
        this._seqTrackIndices = new int[0];
        this._seqTrackActive = new bool[0];
        this._seqKeyTrackIdx = new int[0];
        this._seqKeyIdx = new int[0];
        this._seqKeyInT = new float[0];
        this._seqKeyOutT = new float[0];
        this._seqKeyInHT = new float[0];
        this._seqKeyInHV = new float[0];
        this._seqKeyOutHT = new float[0];
        this._seqKeyOutHV = new float[0];
        this._seqKeySelected = new bool[0];
        this._seqDragOrigT = new float[0];
        this._seqDragOrigV = new float[0];
    }

    private Grid BuildVisualGraphPane() {
        this.InitGraphAndSequencerArrays();
        var self = this;
        var graphHost = new Grid();
        graphHost.SetRowDefinitions("32,*");

        var graphHeaderBorder = new Border();
        graphHeaderBorder.Height = 32.0f;
        graphHeaderBorder.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        graphHeaderBorder.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(graphHeaderBorder, "Theme.BgHeader");
        this.BindThemeBorder(graphHeaderBorder, "Theme.Border");
        UIElement.SetGridRow(graphHeaderBorder, 0);

        var graphHdrGrid = new Grid();
        graphHdrGrid.SetColumnDefinitions("*,Auto");
        graphHdrGrid.ColumnSpacing = 6.0f;

        var graphLeftRow = new StackPanel();
        graphLeftRow.Orientation = Orientation.Horizontal;
        graphLeftRow.Spacing = 5.0f;
        graphLeftRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(graphLeftRow, 0);

        this.GraphDomainBadgeBorder = new Border();
        this.BindThemeBackground(this.GraphDomainBadgeBorder, "Theme.BgToolbarGroup");
        this.BindThemeBorder(this.GraphDomainBadgeBorder, "Theme.BorderStrong");
        this.GraphDomainBadgeBorder.BorderThickness = new Thickness(1.0f);
        this.GraphDomainBadgeBorder.CornerRadius = new CornerRadius(4.0f);
        this.GraphDomainBadgeBorder.Padding = new Thickness(7.0f, 2.0f, 7.0f, 2.0f);
        this.GraphDomainBadgeText = new TextBlock("FSM");
        this.GraphDomainBadgeText.FontSize = 11.5f;
        this.GraphDomainBadgeText.FontWeight = "Bold";
        this.BindThemeForeground(this.GraphDomainBadgeText, "Theme.AccentHover");
        this.GraphDomainBadgeText.VerticalAlignment = VerticalAlignment.Center;
        this.GraphDomainBadgeBorder.Child = this.GraphDomainBadgeText;

        this._btnGraphAddNode = this.MakeTinyButton("+Node", "Add Visual Graph Node", "Theme.BgInput", "Theme.TextSecondary", "graph_add_node");
        this._btnGraphAddNode.Height = 22.0f;
        this.SetDualIconButtonContent(this._btnGraphAddNode, "node_add", "BtnGraphAddNode", "+Node", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnGraphPalette = this.MakeDropdownButton(this.BpLoc("BtnGraphPalette", "Palette", "节点库"), "Browse & Search Visual Graph Node Palette (Space / Right-Click)", "Theme.BgInput", "Theme.TextSecondary");
        this._btnGraphPalette.Height = 22.0f;
        this._btnGraphPalette.Click += (object s, RoutedEventArgs e) => {
            self.OpenGraphNodePaletteCentered(true);
        };
        this._btnGraphConnect = this.MakeIconButton("connect", "Connect Selected/Recent Nodes", "Theme.BgInput", "Theme.TextSecondary", "graph_connect");
        this._btnGraphConnect.Height = 22.0f;
        this._btnGraphDelNode = this.MakeIconButton("trash", "Remove Selected Graph Node", "Theme.BgInput", "Theme.Danger", "graph_remove_nodes");
        this._btnGraphDelNode.Height = 22.0f;
        this._btnGraphSaveCompile = this.MakeTinyButton("Save & Compile", "Save .agraph & Compile (.g.rs / GLSL)", "Theme.BgInput", "Theme.TextSecondary", "graph_save_compile");
        this._btnGraphSaveCompile.Height = 22.0f;
        this.SetDualIconButtonContent(this._btnGraphSaveCompile, "compile", "BtnGraphSaveCompile", "Save & Compile", "Theme.Success", "Theme.TextSecondary", 11.5f);

        graphLeftRow.AddChild(this.GraphDomainBadgeBorder);
        graphLeftRow.AddChild(this.MakeToolbarSeparator());
        graphLeftRow.AddChild(this._btnGraphAddNode);
        graphLeftRow.AddChild(this._btnGraphPalette);
        graphLeftRow.AddChild(this._btnGraphConnect);
        graphLeftRow.AddChild(this._btnGraphDelNode);
        graphLeftRow.AddChild(this.MakeToolbarSeparator());
        graphLeftRow.AddChild(this._btnGraphSaveCompile);

        this._btnGraphSplitScript = this.MakeTinyButton(this.LocText("BtnSplitRs", "Split .rs"), "Toggle Companion .rs Script Split", "Theme.BgInput", "Theme.TextSecondary", "toggle_split_rs");
        this._btnGraphSplitScript.Height = 22.0f;
        this._btnGraphSplitScript.VerticalAlignment = VerticalAlignment.Center;
        this.SetDualIconButtonContent(this._btnGraphSplitScript, "script_rs", "BtnSplitRs", "Split .rs", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        UIElement.SetGridColumn(this._btnGraphSplitScript, 1);

        graphHdrGrid.AddChild(graphLeftRow);
        graphHdrGrid.AddChild(this._btnGraphSplitScript);
        graphHeaderBorder.Child = graphHdrGrid;

        var bodyGrid = new Grid();
        UIElement.SetGridRow(bodyGrid, 1);
        this.StateMachineGraph = new StudioNodeGraphCanvas(this);
        this.StateMachineGraph.FlowDirection = "LeftToRight";
        this.StateMachineGraph.Background = this.ThemeBrush("Theme.BgCanvas");
        this.StateMachineGraph.KeyDown += (object s, KeyEventArgs e) => {
            if (e != null && !e.Handled) {
                self.OnGraphCanvasKeyDown(e);
            }
        };
        bodyGrid.AddChild(this.StateMachineGraph);

        this.GraphOverlayCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderGraphOverlayCanvas(dc);
        });
        this.GraphOverlayCanvas.IsHitTestVisible = false;
        this.GraphOverlayCanvas.FlowDirection = "LeftToRight";
        bodyGrid.AddChild(this.GraphOverlayCanvas);

        this.BuildGraphSearchPopup();

        this.GraphShaderPreviewBox = new Border();
        this.BindThemeBackground(this.GraphShaderPreviewBox, "Theme.OverlayBg");
        this.BindThemeBorder(this.GraphShaderPreviewBox, "Theme.BorderStrong");
        this.GraphShaderPreviewBox.BorderThickness = new Thickness(1.0f);
        this.GraphShaderPreviewBox.CornerRadius = new CornerRadius(5.0f);
        this.GraphShaderPreviewBox.Padding = new Thickness(4.0f);
        this.GraphShaderPreviewBox.Margin = new Thickness(8.0f);
        this.GraphShaderPreviewBox.Width = 172.0f;
        this.GraphShaderPreviewBox.Height = 148.0f;
        this.GraphShaderPreviewBox.HorizontalAlignment = HorizontalAlignment.Right;
        this.GraphShaderPreviewBox.VerticalAlignment = VerticalAlignment.Bottom;
        this.GraphShaderPreviewBox.Visibility = Visibility.Collapsed;
        this.GraphShaderPreviewImage = new Image();
        this.GraphShaderPreviewImage.FlowDirection = "LeftToRight";
        this.GraphShaderPreviewImage.Source = "viewport://shader_preview";
        this.GraphShaderPreviewBox.Child = this.GraphShaderPreviewImage;
        bodyGrid.AddChild(this.GraphShaderPreviewBox);

        graphHost.AddChild(graphHeaderBorder);
        graphHost.AddChild(bodyGrid);
        return graphHost;
    }

    private void BuildGraphSearchPopup() {
        var self = this;
        this.GraphSearchPopup = new Popup();
        this.GraphSearchPopup.PlacementTarget = this.StateMachineGraph;
        this.GraphSearchPopup.Placement = "Bottom";
        this.GraphSearchPopup.StaysOpen = false;

        var box = new Border();
        this.BindThemeBackground(box, "Theme.BgSurface");
        this.BindThemeBorder(box, "Theme.BorderStrong");
        box.BorderThickness = new Thickness(1.0f);
        box.CornerRadius = new CornerRadius(5.0f);
        box.Padding = new Thickness(6.0f);
        box.Width = 240.0f;

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 4.0f;

        this._graphSearchBox = new TextBox();
        this.StyleStudioTextBox(this._graphSearchBox);
        this._graphSearchBox.PlaceholderText = this.LocText("GraphSearchPlaceholder", "Search node type...");
        this._graphSearchBox.Height = 24.0f;
        this._graphSearchBox.FontSize = 12.0f;
        this._graphSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.RebuildGraphSearchCatalogList();
        };
        this._graphSearchBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Escape) {
                self.GraphSearchPopup.IsOpen = false;
                e.Handled = true;
            } else if (e.Key == KeyCode.Enter) {
                self.CreateFirstMatchingGraphCatalogNode();
                e.Handled = true;
            }
        };

        var scroll = new ScrollViewer();
        scroll.MaxHeight = 200.0f;
        this._graphSearchList = new StackPanel();
        this._graphSearchList.Orientation = Orientation.Vertical;
        this._graphSearchList.Spacing = 2.0f;
        scroll.Content = this._graphSearchList;

        col.AddChild(this._graphSearchBox);
        col.AddChild(scroll);
        box.Child = col;
        this.GraphSearchPopup.Child = box;
    }

    public void RebuildGraphSearchCatalogList() {
        if (this._graphSearchList == null) { return; }
        this._graphSearchList.ClearChildren();
        string query = this._graphSearchBox != null && this._graphSearchBox.Text != null
            ? this._graphSearchBox.Text.Trim().ToLower()
            : "";
        var self = this;
        int shown = 0;
        for (int i = 0; i < this._gCatalogKinds.Length; i += 1) {
            string kind = this._gCatalogKinds[i];
            string dname = this._gCatalogNames[i];
            string cat = this._gCatalogCats[i];
            if (query.Length > 0 &&
                !kind.ToLower().Contains(query) &&
                !dname.ToLower().Contains(query) &&
                !cat.ToLower().Contains(query)) {
                continue;
            }
            string capturedKind = kind;
            var btn = new Button();
            btn.SetContent(dname + "  [" + cat + "]");
            btn.FontSize = 12.0f;
            btn.Height = 24.0f;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Padding = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
            btn.CornerRadius = new CornerRadius(4.0f);
            btn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeBackground(btn, "Theme.BgInput");
            this.BindThemeForeground(btn, "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.SpawnCatalogGraphNodeAtPopupPos(capturedKind);
            };
            this._graphSearchList.AddChild(btn);
            shown += 1;
        }
        if (shown == 0) {
            var empty = new TextBlock(this.LocText("GraphNoNodesFound", "No matching node types"));
            empty.FontSize = 12.0f;
            this.BindThemeForeground(empty, "Theme.TextMuted");
            empty.Margin = new Thickness(4.0f);
            this._graphSearchList.AddChild(empty);
        }
    }

    public void CreateFirstMatchingGraphCatalogNode() {
        string query = this._graphSearchBox != null && this._graphSearchBox.Text != null
            ? this._graphSearchBox.Text.Trim().ToLower()
            : "";
        for (int i = 0; i < this._gCatalogKinds.Length; i += 1) {
            string kind = this._gCatalogKinds[i];
            string dname = this._gCatalogNames[i];
            if (query.Length == 0 || kind.ToLower().Contains(query) || dname.ToLower().Contains(query)) {
                this.SpawnCatalogGraphNodeAtPopupPos(kind);
                return;
            }
        }
    }

    public void SpawnCatalogGraphNodeAtPopupPos(string kind) {
        if (this.GraphSearchPopup != null) {
            this.GraphSearchPopup.IsOpen = false;
        }
        bool wireConn = this._gPendingWireActive && this._gPendingWireNodeId != null && this._gPendingWireNodeId.Length > 0;
        string wireNode = this._gPendingWireNodeId;
        string wirePin = this._gPendingWirePinName;
        bool wireOut = this._gPendingWireIsOut;
        this._gPendingWireActive = false;
        this._gPendingWireNodeId = "";
        this._gPendingWirePinName = "";

        string enc = this.EncodePayloadPair("graphNodeKind", kind) +
                     this.EncodePayloadPair("extra.hasCanvasPos", "1") +
                     this.EncodePayloadPair("extra.canvasX", this.FloatToStr(this._gPopupWorldX)) +
                     this.EncodePayloadPair("extra.canvasY", this.FloatToStr(this._gPopupWorldY)) +
                     this.EncodePayloadPair("pointerX", this.FloatToStr(this._gPopupWorldX)) +
                     this.EncodePayloadPair("pointerY", this.FloatToStr(this._gPopupWorldY));
        if (wireConn) {
            enc = enc + this.EncodePayloadPair("extra.autoConnect", "1")
                      + this.EncodePayloadPair("graphFromNode", wireNode)
                      + this.EncodePayloadPair("graphFromPin", wirePin == null ? "" : wirePin)
                      + this.EncodePayloadPair("extra.dragIsOut", wireOut ? "1" : "0");
        }
        this.DispatchCommand("graph_add_node", enc);
    }

    private void GraphScreenToLocal(float sx, float sy, ref float outLx, ref float outLy) {
        if (this.StateMachineGraph != null && ParseUtil.IsValidHandle(this.StateMachineGraph.__nativeHandle)) {
            outLx = Visual_ScreenToLocal(this.StateMachineGraph.__nativeHandle, sx, sy, 0);
            outLy = Visual_ScreenToLocal(this.StateMachineGraph.__nativeHandle, sx, sy, 1);
        } else {
            outLx = sx;
            outLy = sy;
        }
    }

    private void GraphLocalToWorld(float lx, float ly, ref float outWX, ref float outWY) {
        float px = this.StateMachineGraph != null ? this.StateMachineGraph.PanX : 0.0f;
        float py = this.StateMachineGraph != null ? this.StateMachineGraph.PanY : 0.0f;
        float zm = this.StateMachineGraph != null && this.StateMachineGraph.Zoom > 0.05f ? this.StateMachineGraph.Zoom : 1.0f;
        outWX = (lx - px) / zm;
        outWY = (ly - py) / zm;
    }

    private bool HitTestGraphPin(float wx, float wy, bool requireCompatible, ref string outNodeId, ref string outPinName, ref int outPinIdx, ref bool outIsOutput, ref float outPinWX, ref float outPinWY) {
        float zm = this.StateMachineGraph != null && this.StateMachineGraph.Zoom > 0.05f ? this.StateMachineGraph.Zoom : 1.0f;
        float r2 = (10.0f / zm) * (10.0f / zm);
        for (int ni = this._gNodeIds.Length - 1; ni >= 0; ni -= 1) {
            if (requireCompatible && this._gNodeIds[ni] == this._gPinDragNodeId) { continue; }
            float nx = this._gNodeXs[ni];
            float ny = this._gNodeYs[ni];
            float nw = this._gNodeWs[ni];

            if (!requireCompatible || !this._gPinDragIsOut) {
                string[] outs = this._gNodeOuts[ni].Length > 0 ? this._gNodeOuts[ni].Split(",") : new string[0];
                for (int po = 0; po < outs.Length; po += 1) {
                    float px = nx + nw;
                    float py = ny + 38.0f + (float)po * 18.0f;
                    float dx = wx - px;
                    float dy = wy - py;
                    if (dx * dx + dy * dy <= r2) {
                        outNodeId = this._gNodeIds[ni];
                        outPinName = outs[po];
                        outPinIdx = po;
                        outIsOutput = true;
                        outPinWX = px;
                        outPinWY = py;
                        return true;
                    }
                }
            }
            if (!requireCompatible || this._gPinDragIsOut) {
                string[] ins = this._gNodeIns[ni].Length > 0 ? this._gNodeIns[ni].Split(",") : new string[0];
                for (int pi = 0; pi < ins.Length; pi += 1) {
                    float px = nx;
                    float py = ny + 38.0f + (float)pi * 18.0f;
                    float dx = wx - px;
                    float dy = wy - py;
                    if (dx * dx + dy * dy <= r2) {
                        outNodeId = this._gNodeIds[ni];
                        outPinName = ins[pi];
                        outPinIdx = pi;
                        outIsOutput = false;
                        outPinWX = px;
                        outPinWY = py;
                        return true;
                    }
                }
            }
        }
        return false;
    }

    private void DispatchSelectedGraphNodesToSession() {
        string csv = "";
        string primary = "";
        for (int i = 0; i < this._gNodeSelected.Length; i += 1) {
            if (this._gNodeSelected[i]) {
                if (primary.Length == 0) { primary = this._gNodeIds[i]; }
                if (csv.Length > 0) { csv = csv + ","; }
                csv = csv + this._gNodeIds[i];
            }
        }
        string enc = this.EncodePayloadPair("graphNodeId", primary) +
                     this.EncodePayloadPair("textPayload", primary) +
                     this.EncodePayloadPair("extra.selectedIds", csv);
        this.DispatchCommand("graph_select_nodes", enc);
    }

    public void OnGraphCanvasLeftDown(MouseButtonEventArgs e) {
        if (e == null || this.StateMachineGraph == null) { return; }
        float lx = 0.0f;
        float ly = 0.0f;
        this.GraphScreenToLocal(e.X, e.Y, ref lx, ref ly);
        float wx = 0.0f;
        float wy = 0.0f;
        this.GraphLocalToWorld(lx, ly, ref wx, ref wy);

        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());

        string pinNodeId = "";
        string pinName = "";
        int pinIdx = 0;
        bool isOut = true;
        float pwx = 0.0f;
        float pwy = 0.0f;
        bool hitPin = this.HitTestGraphPin(wx, wy, false, ref pinNodeId, ref pinName, ref pinIdx, ref isOut, ref pwx, ref pwy);
        if (alt && hitPin) {
            string discEnc = this.EncodePayloadPair("graphNodeId", pinNodeId) +
                             this.EncodePayloadPair("textPayload", pinName) +
                             this.EncodePayloadPair("extra.isOutput", isOut ? "1" : "0");
            this.DispatchCommand("graph_disconnect_pin", discEnc);
            e.Handled = true;
            return;
        }
        if (alt) {
            this._gPanActive = true;
            this._gPanLastSX = e.X;
            this._gPanLastSY = e.Y;
            this.StateMachineGraph.CaptureMouse();
            e.Handled = true;
            return;
        }
        if (hitPin) {
            this._gPinDragActive = true;
            this._gPinDragNodeId = pinNodeId;
            this._gPinDragPinName = pinName;
            this._gPinDragPinIdx = pinIdx;
            this._gPinDragIsOut = isOut;
            this._gPinDragStartWX = pwx;
            this._gPinDragStartWY = pwy;
            this._gPinDragCurWX = wx;
            this._gPinDragCurWY = wy;
            this.StateMachineGraph.CaptureMouse();
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            e.Handled = true;
            return;
        }

        int hitIdx = -1;
        for (int i = this._gNodeIds.Length - 1; i >= 0; i -= 1) {
            if (wx >= this._gNodeXs[i] && wx <= this._gNodeXs[i] + this._gNodeWs[i] &&
                wy >= this._gNodeYs[i] && wy <= this._gNodeYs[i] + this._gNodeHs[i]) {
                hitIdx = i;
                break;
            }
        }

        bool modMulti = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()) || KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        if (hitIdx >= 0) {
            if (modMulti) {
                this._gNodeSelected[hitIdx] = !this._gNodeSelected[hitIdx];
            } else if (!this._gNodeSelected[hitIdx]) {
                for (int i = 0; i < this._gNodeSelected.Length; i += 1) {
                    this._gNodeSelected[i] = (i == hitIdx);
                }
            }
            this.DispatchSelectedGraphNodesToSession();
            this._gMultiDragActive = true;
            this._gDragStartWX = wx;
            this._gDragStartWY = wy;
            this._gDragOrigXs = new float[0];
            this._gDragOrigYs = new float[0];
            for (int i = 0; i < this._gNodeIds.Length; i += 1) {
                this._gDragOrigXs.Push(this._gNodeXs[i]);
                this._gDragOrigYs.Push(this._gNodeYs[i]);
            }
            this.StateMachineGraph.CaptureMouse();
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            e.Handled = true;
            return;
        }

        this._gMarqueeActive = true;
        this._gMarqueeX0 = wx;
        this._gMarqueeY0 = wy;
        this._gMarqueeX1 = wx;
        this._gMarqueeY1 = wy;
        this.StateMachineGraph.CaptureMouse();
        if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
        e.Handled = true;
    }

    public void OnGraphCanvasMiddleDown(MouseButtonEventArgs e) {
        if (e == null || this.StateMachineGraph == null) { return; }
        this._gPanActive = true;
        this._gPanLastSX = e.X;
        this._gPanLastSY = e.Y;
        this.StateMachineGraph.CaptureMouse();
        e.Handled = true;
    }

    public void OnGraphCanvasMiddleUp(MouseButtonEventArgs e) {
        if (this.StateMachineGraph != null) {
            this.StateMachineGraph.ReleaseMouseCapture();
        }
        this._gPanActive = false;
        if (e != null) { e.Handled = true; }
    }

    public void OnGraphCanvasRightDown(MouseButtonEventArgs e) {
        if (e == null || this.StateMachineGraph == null) { return; }
        this._gRmbPanCandidate = true;
        this._gRmbDidPan = false;
        this._gRmbDownSX = e.X;
        this._gRmbDownSY = e.Y;
        this._gPanLastSX = e.X;
        this._gPanLastSY = e.Y;
        this.StateMachineGraph.CaptureMouse();
        e.Handled = true;
    }

    public void OnGraphCanvasMouseMove(MouseEventArgs e) {
        if (e == null || this.StateMachineGraph == null) { return; }
        if (this._gPanActive || this._gRmbPanCandidate) {
            float dx = e.X - this._gPanLastSX;
            float dy = e.Y - this._gPanLastSY;
            this._gPanLastSX = e.X;
            this._gPanLastSY = e.Y;
            float distSq = (e.X - this._gRmbDownSX) * (e.X - this._gRmbDownSX) +
                           (e.Y - this._gRmbDownSY) * (e.Y - this._gRmbDownSY);
            if (this._gPanActive || distSq > 16.0f) {
                if (this._gRmbPanCandidate && distSq > 16.0f) {
                    this._gRmbDidPan = true;
                }
                this.StateMachineGraph.PanX = this.StateMachineGraph.PanX + dx;
                this.StateMachineGraph.PanY = this.StateMachineGraph.PanY + dy;
                if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            }
            return;
        }

        float lx = 0.0f;
        float ly = 0.0f;
        this.GraphScreenToLocal(e.X, e.Y, ref lx, ref ly);
        float wx = 0.0f;
        float wy = 0.0f;
        this.GraphLocalToWorld(lx, ly, ref wx, ref wy);

        if (this._gPinDragActive) {
            this._gPinDragCurWX = wx;
            this._gPinDragCurWY = wy;
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            return;
        }
        if (this._gMultiDragActive) {
            float ddx = wx - this._gDragStartWX;
            float ddy = wy - this._gDragStartWY;
            for (int i = 0; i < this._gNodeIds.Length; i += 1) {
                if (this._gNodeSelected[i]) {
                    this._gNodeXs[i] = this._gDragOrigXs[i] + ddx;
                    this._gNodeYs[i] = this._gDragOrigYs[i] + ddy;
                    if (this._gNodeObjects[i] != null) {
                        this._gNodeObjects[i].X = this._gNodeXs[i];
                        this._gNodeObjects[i].Y = this._gNodeYs[i];
                    }
                }
            }
            this.StateMachineGraph.InvalidateGraph();
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            return;
        }
        if (this._gMarqueeActive) {
            this._gMarqueeX1 = wx;
            this._gMarqueeY1 = wy;
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
        }
    }

    public void OnGraphCanvasLeftUp(MouseButtonEventArgs e) {
        if (this.StateMachineGraph == null) { return; }
        this.StateMachineGraph.ReleaseMouseCapture();
        if (this._gPanActive) {
            this._gPanActive = false;
            return;
        }

        float lx = 0.0f;
        float ly = 0.0f;
        if (e != null) { this.GraphScreenToLocal(e.X, e.Y, ref lx, ref ly); }
        float wx = 0.0f;
        float wy = 0.0f;
        this.GraphLocalToWorld(lx, ly, ref wx, ref wy);

        if (this._gPinDragActive) {
            this._gPinDragActive = false;
            string tNodeId = "";
            string tPinName = "";
            int tPinIdx = 0;
            bool tIsOut = false;
            float twx = 0.0f;
            float twy = 0.0f;
            if (this.HitTestGraphPin(wx, wy, true, ref tNodeId, ref tPinName, ref tPinIdx, ref tIsOut, ref twx, ref twy)) {
                this._gPendingWireActive = false;
                string fromN = this._gPinDragIsOut ? this._gPinDragNodeId : tNodeId;
                string fromP = this._gPinDragIsOut ? this._gPinDragPinName : tPinName;
                string toN = this._gPinDragIsOut ? tNodeId : this._gPinDragNodeId;
                string toP = this._gPinDragIsOut ? tPinName : this._gPinDragPinName;
                string enc = this.EncodePayloadPair("graphFromNode", fromN) +
                             this.EncodePayloadPair("graphFromPin", fromP) +
                             this.EncodePayloadPair("graphToNode", toN) +
                             this.EncodePayloadPair("graphToPin", toP);
                this.DispatchCommand("graph_connect", enc);
            } else {
                float dragDx = wx - this._gPinDragStartWX;
                float dragDy = wy - this._gPinDragStartWY;
                if ((dragDx * dragDx + dragDy * dragDy) >= 144.0f && this.GraphSearchPopup != null) {
                    this._gPendingWireActive = true;
                    this._gPendingWireNodeId = this._gPinDragNodeId;
                    this._gPendingWirePinName = this._gPinDragPinName;
                    this._gPendingWireIsOut = this._gPinDragIsOut;
                    this._gPopupWorldX = this._gPinDragIsOut ? wx : (wx - 150.0f);
                    this._gPopupWorldY = wy - 28.0f;
                    if (this._graphSearchBox != null) { this._graphSearchBox.Text = ""; }
                    this.RebuildGraphSearchCatalogList();
                    float gw = this.StateMachineGraph.ActualWidth > 40.0f ? this.StateMachineGraph.ActualWidth : 640.0f;
                    float gh = this.StateMachineGraph.ActualHeight > 40.0f ? this.StateMachineGraph.ActualHeight : 320.0f;
                    this.GraphSearchPopup.HorizontalOffset = Math.Clampf(lx, 4.0f, Math.Maxf(4.0f, gw - 250.0f));
                    this.GraphSearchPopup.VerticalOffset = Math.Clampf(ly - gh, -gh + 4.0f, -20.0f);
                    this.GraphSearchPopup.IsOpen = true;
                    if (this._graphSearchBox != null) { this._graphSearchBox.Focus(); }
                }
            }
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._gMultiDragActive) {
            this._gMultiDragActive = false;
            float ddx = wx - this._gDragStartWX;
            float ddy = wy - this._gDragStartWY;
            if (Math.Absf(ddx) > 0.5f || Math.Absf(ddy) > 0.5f) {
                string moves = "";
                for (int i = 0; i < this._gNodeIds.Length; i += 1) {
                    if (this._gNodeSelected[i]) {
                        if (moves.Length > 0) { moves = moves + ";"; }
                        moves = moves + this._gNodeIds[i] + ":" +
                                this.FloatToStr(this._gNodeXs[i]) + "," +
                                this.FloatToStr(this._gNodeYs[i]);
                    }
                }
                if (moves.Length > 0) {
                    string enc = this.EncodePayloadPair("extra.nodeMoves", moves) +
                                 this.EncodePayloadPair("extra.editPhase", "2") +
                                 this.EncodePayloadPair("extra.commit", "1");
                    this.DispatchCommand("graph_move_nodes", enc);
                }
            }
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
            return;
        }

        if (this._gMarqueeActive) {
            this._gMarqueeActive = false;
            float minX = Math.Minf(this._gMarqueeX0, this._gMarqueeX1);
            float maxX = Math.Maxf(this._gMarqueeX0, this._gMarqueeX1);
            float minY = Math.Minf(this._gMarqueeY0, this._gMarqueeY1);
            float maxY = Math.Maxf(this._gMarqueeY0, this._gMarqueeY1);
            bool modMulti = e != null && (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()) || KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
            if ((maxX - minX) > 4.0f || (maxY - minY) > 4.0f) {
                for (int i = 0; i < this._gNodeIds.Length; i += 1) {
                    float nx0 = this._gNodeXs[i];
                    float ny0 = this._gNodeYs[i];
                    float nx1 = nx0 + this._gNodeWs[i];
                    float ny1 = ny0 + this._gNodeHs[i];
                    bool intersects = nx1 >= minX && nx0 <= maxX && ny1 >= minY && ny0 <= maxY;
                    if (modMulti) {
                        if (intersects) { this._gNodeSelected[i] = !this._gNodeSelected[i]; }
                    } else {
                        this._gNodeSelected[i] = intersects;
                    }
                }
                this.DispatchSelectedGraphNodesToSession();
            } else if (!modMulti) {
                for (int i = 0; i < this._gNodeSelected.Length; i += 1) {
                    this._gNodeSelected[i] = false;
                }
                this.DispatchSelectedGraphNodesToSession();
            }
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            if (e != null) { e.Handled = true; }
        }
    }

    public void OnGraphCanvasRightUp(MouseButtonEventArgs e) {
        if (this.StateMachineGraph == null) { return; }
        this.StateMachineGraph.ReleaseMouseCapture();
        this._gRmbPanCandidate = false;
        bool didPan = this._gRmbDidPan;
        this._gRmbDidPan = false;
        if (e == null) { return; }

        float distSq = (e.X - this._gRmbDownSX) * (e.X - this._gRmbDownSX) +
                       (e.Y - this._gRmbDownSY) * (e.Y - this._gRmbDownSY);
        if (!didPan && distSq <= 16.0f) {
            this._gPendingWireActive = false;
            float lx = 0.0f;
            float ly = 0.0f;
            this.GraphScreenToLocal(e.X, e.Y, ref lx, ref ly);
            this.GraphLocalToWorld(lx, ly, ref this._gPopupWorldX, ref this._gPopupWorldY);
            if (this.GraphSearchPopup != null) {
                if (this._graphSearchBox != null) { this._graphSearchBox.Text = ""; }
                this.RebuildGraphSearchCatalogList();
                float gw = this.StateMachineGraph.ActualWidth > 40.0f ? this.StateMachineGraph.ActualWidth : 640.0f;
                float gh = this.StateMachineGraph.ActualHeight > 40.0f ? this.StateMachineGraph.ActualHeight : 320.0f;
                this.GraphSearchPopup.HorizontalOffset = Math.Clampf(lx, 4.0f, Math.Maxf(4.0f, gw - 250.0f));
                this.GraphSearchPopup.VerticalOffset = Math.Clampf(ly - gh, -gh + 4.0f, -20.0f);
                this.GraphSearchPopup.IsOpen = true;
                if (this._graphSearchBox != null) { this._graphSearchBox.Focus(); }
            }
        }
        e.Handled = true;
    }

    public void OnGraphCanvasWheel(MouseWheelEventArgs e) {
        if (e == null || this.StateMachineGraph == null) { return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        float dx = Math.Absf(e.DeltaX) >= 20.0f ? (e.DeltaX / 120.0f) : e.DeltaX;
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());

        if (!ctrl && (shift || (Math.Absf(dx) > 0.0001f && Math.Absf(dy) < 0.0001f))) {
            float panStep = 48.0f;
            float panDx = (Math.Absf(dx) > 0.0001f ? dx : dy) * panStep;
            if (Math.Absf(panDx) > 0.0001f) {
                this.StateMachineGraph.PanX = this.StateMachineGraph.PanX + panDx;
                if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
                e.Handled = true;
            }
            return;
        }

        if (Math.Absf(dy) > 0.0001f) {
            float lx = 0.0f;
            float ly = 0.0f;
            this.GraphScreenToLocal(e.X, e.Y, ref lx, ref ly);
            float oldZoom = this.StateMachineGraph.Zoom > 0.05f ? this.StateMachineGraph.Zoom : 1.0f;
            float wx = (lx - this.StateMachineGraph.PanX) / oldZoom;
            float wy = (ly - this.StateMachineGraph.PanY) / oldZoom;
            float clampedDy = Math.Clampf(dy, -3.0f, 3.0f);
            float factor = clampedDy >= 0.0f
                ? (1.0f + 0.12f * clampedDy)
                : (1.0f / (1.0f - 0.12f * clampedDy));
            float newZoom = Math.Clampf(oldZoom * factor, 0.25f, 2.5f);
            this.StateMachineGraph.Zoom = newZoom;
            this.StateMachineGraph.PanX = lx - wx * newZoom;
            this.StateMachineGraph.PanY = ly - wy * newZoom;
            if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
            e.Handled = true;
        }
    }

    public void OpenGraphNodePaletteCentered(bool nearTopLeft) {
        if (this.StateMachineGraph == null || this.GraphSearchPopup == null) { return; }
        this._gPendingWireActive = false;
        float gw = this.StateMachineGraph.ActualWidth > 40.0f ? this.StateMachineGraph.ActualWidth : 640.0f;
        float gh = this.StateMachineGraph.ActualHeight > 40.0f ? this.StateMachineGraph.ActualHeight : 320.0f;
        float lx = nearTopLeft ? 20.0f : Math.Maxf(12.0f, gw * 0.5f - 120.0f);
        float ly = nearTopLeft ? 8.0f : Math.Maxf(12.0f, gh * 0.25f);
        this.GraphLocalToWorld(gw * 0.5f - 70.0f, gh * 0.45f - 40.0f, ref this._gPopupWorldX, ref this._gPopupWorldY);
        if (this._graphSearchBox != null) { this._graphSearchBox.Text = ""; }
        this.RebuildGraphSearchCatalogList();
        this.GraphSearchPopup.HorizontalOffset = Math.Clampf(lx, 4.0f, Math.Maxf(4.0f, gw - 250.0f));
        this.GraphSearchPopup.VerticalOffset = Math.Clampf(ly - gh, -gh + 4.0f, -20.0f);
        this.GraphSearchPopup.IsOpen = true;
        if (this._graphSearchBox != null) { this._graphSearchBox.Focus(); }
    }

    public void FrameSelectedOrAllGraphNodes() {
        if (this.StateMachineGraph == null || this._gNodeIds == null || this._gNodeIds.Length == 0) { return; }
        bool anySel = false;
        for (int i = 0; i < this._gNodeSelected.Length; i += 1) {
            if (this._gNodeSelected[i]) { anySel = true; break; }
        }
        float minX = 1000000000.0f;
        float minY = 1000000000.0f;
        float maxX = -1000000000.0f;
        float maxY = -1000000000.0f;
        for (int i = 0; i < this._gNodeIds.Length; i += 1) {
            if (anySel && !this._gNodeSelected[i]) { continue; }
            minX = Math.Minf(minX, this._gNodeXs[i]);
            minY = Math.Minf(minY, this._gNodeYs[i]);
            maxX = Math.Maxf(maxX, this._gNodeXs[i] + this._gNodeWs[i]);
            maxY = Math.Maxf(maxY, this._gNodeYs[i] + this._gNodeHs[i]);
        }
        if (minX > maxX) { return; }
        float gw = this.StateMachineGraph.ActualWidth > 60.0f ? this.StateMachineGraph.ActualWidth : 640.0f;
        float gh = this.StateMachineGraph.ActualHeight > 60.0f ? this.StateMachineGraph.ActualHeight : 340.0f;
        float bw = Math.Maxf(140.0f, (maxX - minX) + 80.0f);
        float bh = Math.Maxf(100.0f, (maxY - minY) + 80.0f);
        float fitZoom = Math.Clampf(Math.Minf(gw / bw, gh / bh), 0.35f, 1.35f);
        float cx = (minX + maxX) * 0.5f;
        float cy = (minY + maxY) * 0.5f;
        this.StateMachineGraph.Zoom = fitZoom;
        this.StateMachineGraph.PanX = gw * 0.5f - cx * fitZoom;
        this.StateMachineGraph.PanY = gh * 0.5f - cy * fitZoom;
        if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
    }

    public void OnGraphCanvasKeyDown(KeyEventArgs e) {
        if (e == null) { return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
        if (ctrl && !shift && !alt && e.Key == KeyCode.D) {
            this.DispatchCommand("graph_duplicate_nodes", "");
            e.Handled = true;
            return;
        }
        if (!ctrl && !shift && !alt && e.Key == KeyCode.F) {
            this.FrameSelectedOrAllGraphNodes();
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Space) {
            this.OpenGraphNodePaletteCentered(false);
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Delete || e.Key == KeyCode.Backspace) {
            string csv = "";
            for (int i = 0; i < this._gNodeSelected.Length; i += 1) {
                if (this._gNodeSelected[i]) {
                    if (csv.Length > 0) { csv = csv + ","; }
                    csv = csv + this._gNodeIds[i];
                }
            }
            if (csv.Length > 0) {
                this.DispatchCommand("graph_remove_nodes", this.EncodePayloadPair("extra.nodeIds", csv));
                e.Handled = true;
            }
        }
    }

    private void DrawGraphOverlayBezier(DrawingContext dc, float x0, float y0, float x3, float y3, uint rgba) {
        float dist = Math.Maxf(40.0f, Math.Absf(x3 - x0) * 0.5f);
        float x1 = x0 + dist;
        float y1 = y0;
        float x2 = x3 - dist;
        float y2 = y3;
        int segs = 16;
        float prevX = x0;
        float prevY = y0;
        for (int s = 1; s <= segs; s += 1) {
            float t = (float)s / (float)segs;
            float u = 1.0f - t;
            float bx = u * u * u * x0 + 3.0f * u * u * t * x1 + 3.0f * u * t * t * x2 + t * t * t * x3;
            float by = u * u * u * y0 + 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t * y3;
            dc.DrawLine(prevX, prevY, bx, by, rgba, 2.5f);
            prevX = bx;
            prevY = by;
        }
    }

    public void RenderGraphOverlayCanvas(DrawingContext dc) {
        if (dc == null || this.StateMachineGraph == null) { return; }
        float px = this.StateMachineGraph.PanX;
        float py = this.StateMachineGraph.PanY;
        float zm = this.StateMachineGraph.Zoom > 0.05f ? this.StateMachineGraph.Zoom : 1.0f;

        uint selStroke = this.ThemeRgba("Theme.AccentHover", 255u);
        uint selGlow = this.ThemeRgba("Theme.AccentSubtle", 60u);
        uint compatPin = this.ThemeRgba("Theme.Success", 255u);
        uint dragWire = this.ThemeRgba("Theme.Warning", 255u);
        uint marqFill = this.ThemeRgba("Theme.AccentSubtle", 80u);
        uint marqBorder = this.ThemeRgba("Theme.BorderStrong", 255u);

        dc.PushTransform(px, py, zm, zm, 0.0f);

        for (int i = 0; i < this._gNodeIds.Length; i += 1) {
            string sTok = this.SemanticGraphNodeCategoryAndTitleToken(this._gNodeCats[i], this._gNodeTitles[i], this._gNodeInitial[i], this._gNodeActiveRt[i]);
            uint topBarCol = this.ThemeRgba(sTok, 235u);
            dc.FillRoundedRect(this._gNodeXs[i] + 1.0f, this._gNodeYs[i] + 1.0f, Math.Maxf(8.0f, this._gNodeWs[i] - 2.0f), 4.0f, 3.0f, 3.0f, topBarCol, -1);
            if (this._gNodeSelected[i]) {
                dc.FillRoundedRect(this._gNodeXs[i] - 3.0f, this._gNodeYs[i] - 3.0f, this._gNodeWs[i] + 6.0f, this._gNodeHs[i] + 6.0f, 8.0f, 8.0f, selGlow, -1);
                dc.StrokeRoundedRect(this._gNodeXs[i] - 2.0f, this._gNodeYs[i] - 2.0f, this._gNodeWs[i] + 4.0f, this._gNodeHs[i] + 4.0f, 7.0f, 7.0f, selStroke, 2.2f);
            }
        }

        // PIE Live Active Transition Pulse Markers
        uint pulseGlow = this.ThemeRgba("Theme.Warning", 90u);
        uint pulseCore = this.ThemeRgba("Theme.Warning", 255u);
        for (int li = 0; li < this._gLinkHotRt.Length; li += 1) {
            if (!this._gLinkHotRt[li]) { continue; }
            int fIdx = -1;
            int tIdx = -1;
            for (int ni = 0; ni < this._gNodeIds.Length; ni += 1) {
                if (this._gNodeIds[ni] == this._gLinkFroms[li]) { fIdx = ni; }
                if (this._gNodeIds[ni] == this._gLinkTos[li]) { tIdx = ni; }
            }
            if (fIdx >= 0 && tIdx >= 0) {
                float x0 = this._gNodeXs[fIdx] + this._gNodeWs[fIdx];
                float y0 = this._gNodeYs[fIdx] + 38.0f + (float)this._gLinkFromPins[li] * 18.0f;
                float x3 = this._gNodeXs[tIdx];
                float y3 = this._gNodeYs[tIdx] + 38.0f + (float)this._gLinkToPins[li] * 18.0f;
                float mx = (x0 + x3) * 0.5f;
                float my = (y0 + y3) * 0.5f;
                dc.FillEllipse(mx, my, 7.0f, 7.0f, pulseGlow);
                dc.FillEllipse(mx, my, 3.5f, 3.5f, pulseCore);
            }
        }

        if (this._gPinDragActive) {
            for (int ni = 0; ni < this._gNodeIds.Length; ni += 1) {
                if (this._gNodeIds[ni] == this._gPinDragNodeId) { continue; }
                if (this._gPinDragIsOut) {
                    string[] ins = this._gNodeIns[ni].Length > 0 ? this._gNodeIns[ni].Split(",") : new string[0];
                    for (int pi = 0; pi < ins.Length; pi += 1) {
                        dc.StrokeEllipse(this._gNodeXs[ni], this._gNodeYs[ni] + 38.0f + (float)pi * 18.0f, 7.5f, 7.5f, compatPin, 2.0f);
                    }
                } else {
                    string[] outs = this._gNodeOuts[ni].Length > 0 ? this._gNodeOuts[ni].Split(",") : new string[0];
                    for (int po = 0; po < outs.Length; po += 1) {
                        dc.StrokeEllipse(this._gNodeXs[ni] + this._gNodeWs[ni], this._gNodeYs[ni] + 38.0f + (float)po * 18.0f, 7.5f, 7.5f, compatPin, 2.0f);
                    }
                }
            }
            if (this._gPinDragIsOut) {
                this.DrawGraphOverlayBezier(dc, this._gPinDragStartWX, this._gPinDragStartWY, this._gPinDragCurWX, this._gPinDragCurWY, dragWire);
            } else {
                this.DrawGraphOverlayBezier(dc, this._gPinDragCurWX, this._gPinDragCurWY, this._gPinDragStartWX, this._gPinDragStartWY, dragWire);
            }
        }

        if (this._gMarqueeActive) {
            float mx = Math.Minf(this._gMarqueeX0, this._gMarqueeX1);
            float my = Math.Minf(this._gMarqueeY0, this._gMarqueeY1);
            float mw = Math.Absf(this._gMarqueeX1 - this._gMarqueeX0);
            float mh = Math.Absf(this._gMarqueeY1 - this._gMarqueeY0);
            dc.FillRect(mx, my, mw, mh, marqFill, -1);
            dc.StrokeRect(mx, my, mw, mh, marqBorder, 1.5f);
        }

        dc.PopTransform();

        // Top-Right Graph Mini-map Navigation Overlay
        float viewW = this.GraphOverlayCanvas != null && this.GraphOverlayCanvas.ActualWidth > 40.0f ? this.GraphOverlayCanvas.ActualWidth : 0.0f;
        float viewH = this.GraphOverlayCanvas != null && this.GraphOverlayCanvas.ActualHeight > 40.0f ? this.GraphOverlayCanvas.ActualHeight : 0.0f;
        if (viewW >= 280.0f && viewH >= 160.0f && this._gNodeIds.Length > 0) {
            float mmW = 136.0f;
            float mmH = 84.0f;
            float mmX = viewW - mmW - 10.0f;
            float mmY = 10.0f;
            dc.FillRoundedRect(mmX, mmY, mmW, mmH, 5.0f, 5.0f, this.ThemeRgba("Theme.OverlayBg", 225u), -1);
            dc.StrokeRoundedRect(mmX, mmY, mmW, mmH, 5.0f, 5.0f, this.ThemeRgba("Theme.Border", 255u), 1.0f);

            float minWX = this._gNodeXs[0];
            float minWY = this._gNodeYs[0];
            float maxWX = this._gNodeXs[0] + this._gNodeWs[0];
            float maxWY = this._gNodeYs[0] + this._gNodeHs[0];
            for (int ni = 1; ni < this._gNodeIds.Length; ni += 1) {
                minWX = Math.Minf(minWX, this._gNodeXs[ni]);
                minWY = Math.Minf(minWY, this._gNodeYs[ni]);
                maxWX = Math.Maxf(maxWX, this._gNodeXs[ni] + this._gNodeWs[ni]);
                maxWY = Math.Maxf(maxWY, this._gNodeYs[ni] + this._gNodeHs[ni]);
            }
            float spanW = Math.Maxf(320.0f, (maxWX - minWX) + 80.0f);
            float spanH = Math.Maxf(200.0f, (maxWY - minWY) + 80.0f);
            float sc = Math.Minf((mmW - 12.0f) / spanW, (mmH - 18.0f) / spanH);
            float orgX = minWX - 40.0f;
            float orgY = minWY - 40.0f;

            for (int ni = 0; ni < this._gNodeIds.Length; ni += 1) {
                string nTok = this.SemanticGraphNodeCategoryAndTitleToken(this._gNodeCats[ni], this._gNodeTitles[ni], this._gNodeInitial[ni], this._gNodeActiveRt[ni]);
                float rx = mmX + 6.0f + (this._gNodeXs[ni] - orgX) * sc;
                float ry = mmY + 14.0f + (this._gNodeYs[ni] - orgY) * sc;
                float rw = Math.Maxf(4.0f, this._gNodeWs[ni] * sc);
                float rh = Math.Maxf(3.0f, this._gNodeHs[ni] * sc);
                dc.FillRect(rx, ry, rw, rh, this.ThemeRgba(nTok, this._gNodeSelected[ni] ? 255u : 185u), -1);
            }
            float camWX = (-px) / zm;
            float camWY = (-py) / zm;
            float camWW = viewW / zm;
            float camWH = viewH / zm;
            float vx = Math.Clampf(mmX + 6.0f + (camWX - orgX) * sc, mmX + 2.0f, mmX + mmW - 6.0f);
            float vy = Math.Clampf(mmY + 14.0f + (camWY - orgY) * sc, mmY + 12.0f, mmY + mmH - 6.0f);
            float vw = Math.Clampf(camWW * sc, 8.0f, mmX + mmW - vx - 2.0f);
            float vh = Math.Clampf(camWH * sc, 6.0f, mmY + mmH - vy - 2.0f);
            dc.StrokeRect(vx, vy, vw, vh, selStroke, 1.0f);
            dc.DrawText("MINI-MAP", mmX + 6.0f, mmY + 2.0f, 80.0f, 12.0f, "", 10.5f, this.ThemeRgba("Theme.TextMuted", 220u), HorizontalAlignment.Left, VerticalAlignment.Center);
        }
    }

    private string SemanticGraphNodeCategoryAndTitleToken(string category, string title, bool isInitial, bool isActiveRuntime) {
        if (isActiveRuntime) { return "Theme.Success"; }
        if (title != null && title.Length > 0) {
            string low = title.ToLower();
            if (low.Contains("alert") || low.Contains("chase") || low.Contains("warn")) { return "Theme.Warning"; }
            if (low.Contains("patrol") || low.Contains("move") || low.Contains("heal")) { return "Theme.Success"; }
            if (low.Contains("attack") || low.Contains("dead") || low.Contains("hit")) { return "Theme.Danger"; }
            if (low.Contains("idle") || low.Contains("watch")) { return "Theme.AccentHover"; }
        }
        return this.SemanticGraphNodeToken(category, isInitial, isActiveRuntime);
    }

    private string SemanticGraphNodeToken(string category, bool isInitial, bool isActiveRuntime) {
        if (isActiveRuntime) { return "Theme.Success"; }
        if (isInitial) { return "Theme.AccentHover"; }
        if (category == "Selector") { return "Theme.Purple"; }
        if (category == "Sequence") { return "Theme.Info"; }
        if (category == "Condition") { return "Theme.Warning"; }
        if (category == "Action") { return "Theme.Success"; }
        if (category == "Output") { return "Theme.Danger"; }
        if (category == "Math") { return "Theme.Purple"; }
        if (category == "Constant") { return "Theme.Success"; }
        return "Theme.Accent";
    }

    public void RefreshGraphThemeColors() {
        if (this.StateMachineGraph != null) {
            this.StateMachineGraph.Background = this.ThemeBrush("Theme.BgCanvas");
            for (int i = 0; i < this._gNodeObjects.Length; i += 1) {
                if (this._gNodeObjects[i] != null) {
                    string tok = this.SemanticGraphNodeToken(this._gNodeCats[i], this._gNodeInitial[i], this._gNodeActiveRt[i]);
                    this._gNodeObjects[i].AccentRgba = this.ThemeRgba(tok, 255u);
                }
            }
            for (int i = 0; i < this._gLinkObjects.Length; i += 1) {
                if (this._gLinkObjects[i] != null) {
                    this._gLinkObjects[i].WireRgba = this.ThemeRgba(this._gLinkHotRt[i] ? "Theme.Warning" : "Theme.AccentHover", 255u);
                }
            }
            this.StateMachineGraph.InvalidateGraph();
        }
        if (this.GraphOverlayCanvas != null) {
            this.GraphOverlayCanvas.InvalidateDraw();
        }
    }

    public void HostSetGraphDomain(int domainKind, string domainLabel, bool showShaderPreview) {
        this.GraphDomainName = domainLabel == null ? "FSM" : domainLabel;
        if (this.GraphDomainBadgeText != null) {
            this.GraphDomainBadgeText.Text = this.GraphDomainName;
            this.BindThemeForeground(this.GraphDomainBadgeText, "Theme.TextOnAccent");
        }
        if (this.GraphDomainBadgeBorder != null) {
            string tok = domainKind == 1 ? "Theme.Purple" : (domainKind == 2 ? "Theme.Info" : "Theme.Accent");
            this.BindThemeBackground(this.GraphDomainBadgeBorder, tok);
            this.BindThemeBorder(this.GraphDomainBadgeBorder, tok);
        }
        if (this._btnGraphSplitScript != null) {
            this._btnGraphSplitScript.Visibility = domainKind == 2 ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._btnGraphPalette != null) {
            this.SetDropdownButtonLabel(this._btnGraphPalette, this.BpLoc("BtnGraphPalette", "Palette", "节点库"), "Theme.TextSecondary");
        }
        if (this.GraphShaderPreviewBox != null) {
            this.GraphShaderPreviewBox.Visibility = showShaderPreview ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void HostClearGraphNodeCatalog() {
        this._gCatalogKinds = new string[0];
        this._gCatalogNames = new string[0];
        this._gCatalogCats = new string[0];
        this._gCatalogDescs = new string[0];
    }

    public void HostAddGraphNodeCatalogItem(string kind, string displayName, string category, string description) {
        this._gCatalogKinds.Push(kind == null ? "" : kind);
        this._gCatalogNames.Push(displayName == null ? "" : displayName);
        this._gCatalogCats.Push(category == null ? "" : category);
        this._gCatalogDescs.Push(description == null ? "" : description);
    }

    public void HostCommitGraphNodeCatalog() {
        if (this.GraphSearchPopup != null && this.GraphSearchPopup.IsOpen) {
            this.RebuildGraphSearchCatalogList();
        }
    }

    public void HostClearStateGraph() {
        this.GraphNodeCount = 0;
        this.GraphLinkCount = 0;
        this.GraphActiveRuntimeCount = 0;
        this._gNodeIds = new string[0];
        this._gNodeTitles = new string[0];
        this._gNodeCats = new string[0];
        this._gNodeXs = new float[0];
        this._gNodeYs = new float[0];
        this._gNodeWs = new float[0];
        this._gNodeHs = new float[0];
        this._gNodeIns = new string[0];
        this._gNodeOuts = new string[0];
        this._gNodeInitial = new bool[0];
        this._gNodeActiveRt = new bool[0];
        this._gNodeSelected = new bool[0];
        this._gNodeObjects = new NodeGraphNodeData[0];
        this._gLinkFroms = new string[0];
        this._gLinkFromPins = new int[0];
        this._gLinkTos = new string[0];
        this._gLinkToPins = new int[0];
        this._gLinkHotRt = new bool[0];
        this._gLinkObjects = new NodeGraphLinkData[0];
        if (this.StateMachineGraph != null) {
            this.StateMachineGraph.SetGraph(new NodeGraphNodeData[0], new NodeGraphLinkData[0]);
        }
        if (this.GraphOverlayCanvas != null) {
            this.GraphOverlayCanvas.InvalidateDraw();
        }
    }

    public void HostAddStateGraphNode(string id, string title, float x, float y, bool isInitial) {
        this.HostAddVisualGraphNode(id, title, x, y, "in", "out", "", false);
        this.HostSetLastGraphNodeCategory("", isInitial);
    }

    public void HostAddVisualGraphNode(string id, string title, float x, float y, string inputsCsv, string outputsCsv, string accentHex, bool isActiveRuntime) {
        if (this.StateMachineGraph == null) { return; }
        string safeId = id == null ? "" : id;
        string safeTitle = title == null ? "Node" : title;
        string safeIns = inputsCsv == null ? "" : inputsCsv;
        string safeOuts = outputsCsv == null ? "" : outputsCsv;
        var node = new NodeGraphNodeData(safeId, safeTitle, x, y);
        node.Inputs = safeIns.Length > 0 ? safeIns.Split(",") : new string[0];
        node.Outputs = safeOuts.Length > 0 ? safeOuts.Split(",") : new string[0];
        int pinRows = EditorMath.Maxi(node.Inputs.Length, node.Outputs.Length);
        node.Height = Math.Maxf(76.0f, 44.0f + (float)pinRows * 18.0f);
        node.AccentRgba = this.ThemeRgba(isActiveRuntime ? "Theme.Success" : "Theme.Accent", 255u);
        this.StateMachineGraph.AddNode(node);

        this._gNodeIds.Push(safeId);
        this._gNodeTitles.Push(safeTitle);
        this._gNodeCats.Push("");
        this._gNodeXs.Push(x);
        this._gNodeYs.Push(y);
        this._gNodeWs.Push(node.Width);
        this._gNodeHs.Push(node.Height);
        this._gNodeIns.Push(safeIns);
        this._gNodeOuts.Push(safeOuts);
        this._gNodeInitial.Push(false);
        this._gNodeActiveRt.Push(isActiveRuntime);
        this._gNodeSelected.Push(false);
        this._gNodeObjects.Push(node);

        this.GraphNodeCount += 1;
        if (isActiveRuntime) {
            this.GraphActiveRuntimeCount += 1;
        }
    }

    public void HostSetLastGraphNodeCategory(string category, bool isInitial) {
        int idx = this._gNodeIds.Length - 1;
        if (idx < 0) { return; }
        string cat = category == null ? "" : category;
        this._gNodeCats[idx] = cat;
        this._gNodeInitial[idx] = isInitial;
        if (this._gNodeObjects[idx] != null) {
            string tok = this.SemanticGraphNodeToken(cat, isInitial, this._gNodeActiveRt[idx]);
            this._gNodeObjects[idx].AccentRgba = this.ThemeRgba(tok, 255u);
            if (this.StateMachineGraph != null) { this.StateMachineGraph.InvalidateGraph(); }
        }
    }

    public void HostSetSelectedGraphNodes(string primaryId, string selectedCsv) {
        string[] parts = (selectedCsv != null && selectedCsv.Length > 0) ? selectedCsv.Split(",") : new string[0];
        for (int i = 0; i < this._gNodeIds.Length; i += 1) {
            bool sel = (primaryId != null && primaryId.Length > 0 && this._gNodeIds[i] == primaryId);
            if (!sel) {
                for (int pi = 0; pi < parts.Length; pi += 1) {
                    if (parts[pi] == this._gNodeIds[i]) {
                        sel = true;
                        break;
                    }
                }
            }
            this._gNodeSelected[i] = sel;
        }
        if (this.GraphOverlayCanvas != null) {
            this.GraphOverlayCanvas.InvalidateDraw();
        }
    }

    public void HostAddStateGraphLink(string fromId, int fromPin, string toId, int toPin) {
        this.HostAddVisualGraphLink(fromId, fromPin, toId, toPin, "", false);
    }

    public void HostAddVisualGraphLink(string fromId, int fromPin, string toId, int toPin, string wireHex, bool isHot) {
        if (this.StateMachineGraph == null) { return; }
        var link = new NodeGraphLinkData(fromId == null ? "" : fromId, fromPin, toId == null ? "" : toId, toPin);
        link.WireRgba = this.ThemeRgba(isHot ? "Theme.Warning" : "Theme.AccentHover", 255u);
        this.StateMachineGraph.AddLink(link);
        this._gLinkFroms.Push(link.FromNodeId);
        this._gLinkFromPins.Push(fromPin);
        this._gLinkTos.Push(link.ToNodeId);
        this._gLinkToPins.Push(toPin);
        this._gLinkHotRt.Push(isHot);
        this._gLinkObjects.Push(link);
        this.GraphLinkCount += 1;
    }

    public int GraphVisibleNodeCount() { return this.GraphNodeCount; }
    public int GraphVisibleLinkCount() { return this.GraphLinkCount; }
    public int GraphActiveRuntimeNodeCount() { return this.GraphActiveRuntimeCount; }

    public bool IsGraphShaderPreviewVisible() {
        return this.GraphShaderPreviewBox != null && this.GraphShaderPreviewBox.Visibility == Visibility.Visible;
    }

    public string GetGraphDomainBadgeText() {
        return this.GraphDomainBadgeText != null ? this.GraphDomainBadgeText.Text : this.GraphDomainName;
    }

    // =========================================================================
    // Sequencer 2.0
    // =========================================================================
    private Grid BuildSequencerPane() {
        var self = this;
        var seqHost = new Grid();
        seqHost.SetRowDefinitions("34,26,24,*");

        var seqHeader = this.MakeStandardToolBar();
        UIElement.SetGridRow(seqHeader, 0);

        this._btnSeqPlay = this.MakeCompactIconButton("play", "Play Sequencer Timeline", "Theme.BgInput", "Theme.Success", "seq_play");
        this._btnSeqPause = this.MakeCompactIconButton("pause", "Pause Sequencer Timeline", "Theme.BgInput", "Theme.Warning", "seq_pause");
        this._btnSeqStop = this.MakeCompactIconButton("stop", "Stop & Reset Timeline to t=0", "Theme.BgInput", "Theme.Danger", "seq_stop");
        this._btnSeqAddKey = this.MakeTinyButton("+Key", "Insert Keyframe at Current Time", "Theme.BgInput", "Theme.TextSecondary", "seq_add_key_pos_x");
        this.SetDualIconButtonContent(this._btnSeqAddKey, "keyframe", "BtnSeqAddKey", "+Key Pos.X", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
        this._btnSeqAutoKey = this.MakeCompactIconButton("autokey", "Toggle Auto-Key on Inspector Edits", "Theme.BgInput", "Theme.TextSecondary", "seq_toggle_autokey");
        this._btnSeqAddEvent = this.MakeCompactIconButton("event_flag", "Add Timeline Script Event Marker", "Theme.BgInput", "Theme.Purple", "seq_add_event");
        this._btnSeqCopy = this.MakeCompactIconButton("copy", "Copy Selected Keyframes (Ctrl+C)", "Theme.BgInput", "Theme.TextSecondary", "seq_copy_keys");
        this._btnSeqPaste = this.MakeCompactIconButton("paste", "Paste Keyframes at Playhead (Ctrl+V)", "Theme.BgInput", "Theme.TextSecondary", "seq_paste_keys");
        this._btnSeqDelKey = this.MakeCompactIconButton("trash", "Delete Selected Keyframes (Delete)", "Theme.BgInput", "Theme.Danger", "seq_delete_keys");
        this._btnSeqBezier = this.MakeCompactIconButton("bezier", "Set Selected Keys to Cubic Bezier", "Theme.BgInput", "Theme.TextSecondary", "seq_set_tangent_mode");
        this._btnSeqZoomFit = this.MakeCompactIconButton("zoom_fit", "Fit Sequencer Curve View (F)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnSeqZoomFit.Click += (object s, RoutedEventArgs e) => { self.SequencerZoomFit(); };
        this._btnSeqSave = this.MakeCompactIconButton("save", "Save Sequencer Clip (.aseq)", "Theme.BgInput", "Theme.Success", "seq_save");

        this.SequencerStatsText = new TextBlock("Sequencer Idle");
        this.SequencerStatsText.FontSize = 11.5f;
        this.BindThemeForeground(this.SequencerStatsText, "Theme.TextMuted");
        this.SequencerStatsText.VerticalAlignment = VerticalAlignment.Center;
        this.SequencerStatsText.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);

        seqHeader.AddItem(this._btnSeqPlay);
        seqHeader.AddItem(this._btnSeqPause);
        seqHeader.AddItem(this._btnSeqStop);
        seqHeader.AddItem(this.MakeToolbarSeparator());
        seqHeader.AddItem(this._btnSeqAddKey);
        seqHeader.AddItem(this._btnSeqAutoKey);
        seqHeader.AddItem(this._btnSeqAddEvent);
        seqHeader.AddItem(this.MakeToolbarSeparator());
        seqHeader.AddItem(this._btnSeqCopy);
        seqHeader.AddItem(this._btnSeqPaste);
        seqHeader.AddItem(this._btnSeqDelKey);
        seqHeader.AddItem(this._btnSeqBezier);
        seqHeader.AddItem(this._btnSeqZoomFit);
        seqHeader.AddItem(this.MakeToolbarSeparator());
        seqHeader.AddItem(this._btnSeqSave);
        seqHeader.AddItem(this.SequencerStatsText);

        this.SequencerTimeSlider = new Slider();
        this.SequencerTimeSlider.Minimum = 0.0f;
        this.SequencerTimeSlider.Maximum = 2.0f;
        this.SequencerTimeSlider.Value = 0.0f;
        this.SequencerTimeSlider.Margin = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(this.SequencerTimeSlider, 1);
        this.SequencerTimeSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressSliderEvents) {
                self.DispatchCommand("seq_seek", self.EncodePayloadPair("sequencerTime", self.FloatToStr(e.NewValue)));
            }
        };

        this.SequencerTrackStrip = new StackPanel();
        this.SequencerTrackStrip.Orientation = Orientation.Horizontal;
        this.SequencerTrackStrip.Spacing = 4.0f;
        this.SequencerTrackStrip.Margin = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        UIElement.SetGridRow(this.SequencerTrackStrip, 2);

        this.SequencerCurveCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderSequencerCurveCanvas(dc);
        });
        this.SequencerCurveCanvas.Focusable = true;
        this.SequencerCurveCanvas.FlowDirection = "LeftToRight";
        this.SequencerCurveCanvas.ClipToBounds = true;
        UIElement.SetGridRow(this.SequencerCurveCanvas, 3);
        this.SequencerCurveCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnSequencerCanvasLeftDown(e);
        };
        this.SequencerCurveCanvas.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnSequencerCanvasRightDown(e);
        };
        this.SequencerCurveCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnSequencerCanvasMouseMove(e);
        };
        this.SequencerCurveCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnSequencerCanvasLeftUp(e);
        };
        this.SequencerCurveCanvas.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnSequencerCanvasRightUp(e);
        };
        this.SequencerCurveCanvas.MouseMiddleButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnSequencerCanvasRightDown(e);
        };
        this.SequencerCurveCanvas.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnSequencerCanvasRightUp(e);
        };
        this.SequencerCurveCanvas.MouseWheel += (object s, MouseWheelEventArgs e) => {
            self.OnSequencerCanvasWheel(e);
        };
        this.SequencerCurveCanvas.KeyDown += (object s, KeyEventArgs e) => {
            self.OnSequencerCanvasKeyDown(e);
        };

        seqHost.AddChild(seqHeader);
        seqHost.AddChild(this.SequencerTimeSlider);
        seqHost.AddChild(this.SequencerTrackStrip);
        seqHost.AddChild(this.SequencerCurveCanvas);
        return seqHost;
    }

    public void SequencerZoomFit() {
        this._seqViewStart = 0.0f;
        this._seqViewEnd = this._seqDuration > 0.05f ? this._seqDuration : 2.0f;
        this._seqAutoFitVal = true;
        this._seqViewInitialized = true;
        if (this.SequencerCurveCanvas != null) {
            this.SequencerCurveCanvas.InvalidateDraw();
        }
    }

    public void HostSetSequencerZoom(float zoomFactor) {
        float z = Math.Clampf(zoomFactor, 0.1f, 20.0f);
        float dur = this._seqDuration > 0.05f ? this._seqDuration : 2.0f;
        float newSpan = Math.Clampf(dur / z, 0.05f, Math.Maxf(dur * 4.0f, 10.0f));
        float maxStart = Math.Maxf(0.0f, dur - newSpan);
        float ns = Math.Clampf(this._seqViewStart, 0.0f, maxStart);
        this._seqViewStart = ns;
        this._seqViewEnd = ns + newSpan;
        this._seqViewInitialized = true;
        if (this.SequencerCurveCanvas != null) {
            this.SequencerCurveCanvas.InvalidateDraw();
        }
    }

    private void SeqGetPlotMetrics(ref float padL, ref float padT, ref float plotW, ref float plotH, ref float minV, ref float maxV) {
        float w = this.SequencerCurveCanvas != null && this.SequencerCurveCanvas.ActualWidth > 40.0f ? this.SequencerCurveCanvas.ActualWidth : 640.0f;
        float h = this.SequencerCurveCanvas != null && this.SequencerCurveCanvas.ActualHeight > 40.0f ? this.SequencerCurveCanvas.ActualHeight : 140.0f;
        padL = 18.0f;
        padT = 22.0f;
        plotW = Math.Maxf(20.0f, w - padL - 16.0f);
        plotH = Math.Maxf(20.0f, h - padT - 18.0f);
        if (this._seqAutoFitVal) {
            bool hasMinMax = false;
            minV = 0.0f;
            maxV = 1.0f;
            for (int i = 0; i < this._seqSampleValues.Length; i += 1) {
                float v = this._seqSampleValues[i];
                if (!hasMinMax) { minV = v; maxV = v; hasMinMax = true; }
                else {
                    if (v < minV) { minV = v; }
                    if (v > maxV) { maxV = v; }
                }
            }
            for (int i = 0; i < this._seqKeyValues.Length; i += 1) {
                float v = this._seqKeyValues[i];
                if (!hasMinMax) { minV = v; maxV = v; hasMinMax = true; }
                else {
                    if (v < minV) { minV = v; }
                    if (v > maxV) { maxV = v; }
                }
            }
            if (Math.Absf(maxV - minV) < 0.001f) {
                minV = minV - 1.0f;
                maxV = maxV + 1.0f;
            }
            this._seqValMin = minV;
            this._seqValMax = maxV;
        } else {
            minV = this._seqValMin;
            maxV = this._seqValMax;
        }
    }

    private float SeqTimeToX(float t, float padL, float plotW) {
        float span = Math.Maxf(0.05f, this._seqViewEnd - this._seqViewStart);
        return padL + ((t - this._seqViewStart) / span) * plotW;
    }

    private float SeqXToTime(float lx, float padL, float plotW) {
        float span = Math.Maxf(0.05f, this._seqViewEnd - this._seqViewStart);
        return Math.Maxf(0.0f, this._seqViewStart + ((lx - padL) / plotW) * span);
    }

    private float SeqValToY(float v, float padT, float plotH, float minV, float maxV) {
        float invRange = 1.0f / Math.Maxf(0.001f, maxV - minV);
        return padT + (1.0f - (v - minV) * invRange) * plotH;
    }

    private float SeqYToVal(float ly, float padT, float plotH, float minV, float maxV) {
        return minV + (1.0f - (ly - padT) / plotH) * (maxV - minV);
    }

    private string BuildSelectedSeqKeysString() {
        string outStr = "";
        for (int i = 0; i < this._seqKeySelected.Length; i += 1) {
            if (this._seqKeySelected[i]) {
                int ti = i < this._seqKeyTrackIdx.Length ? this._seqKeyTrackIdx[i] : 0;
                int ki = i < this._seqKeyIdx.Length ? this._seqKeyIdx[i] : i;
                if (outStr.Length > 0) { outStr = outStr + ";"; }
                outStr = outStr + EditorMath.IntToStr(ti) + ":" + EditorMath.IntToStr(ki);
            }
        }
        return outStr;
    }

    public void OnSequencerCanvasLeftDown(MouseButtonEventArgs e) {
        if (e == null || this.SequencerCurveCanvas == null) { return; }
        this.SequencerCurveCanvas.Focus();
        Point pt = e.GetPosition(this.SequencerCurveCanvas);
        float padL = 18.0f;
        float padT = 22.0f;
        float plotW = 600.0f;
        float plotH = 100.0f;
        float minV = 0.0f;
        float maxV = 1.0f;
        this.SeqGetPlotMetrics(ref padL, ref padT, ref plotW, ref plotH, ref minV, ref maxV);

        if (pt.Y < padT) {
            this._seqDragMode = "scrub";
            this.SequencerCurveCanvas.CaptureMouse();
            float t = Math.Clampf(this.SeqXToTime(pt.X, padL, plotW), 0.0f, this._seqDuration);
            this.DispatchCommand("seq_seek", this.EncodePayloadPair("sequencerTime", this.FloatToStr(t)));
            e.Handled = true;
            return;
        }

        if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt())) {
            this._seqDragMode = "pan";
            this._seqPanLastX = e.X;
            this._seqPanLastY = e.Y;
            this.SequencerCurveCanvas.CaptureMouse();
            e.Handled = true;
            return;
        }

        // Hit-test Bezier tangent handles of selected/Bezier keys
        for (int i = 0; i < this._seqKeyTimes.Length; i += 1) {
            bool showH = (i < this._seqKeySelected.Length && this._seqKeySelected[i]) ||
                         (i < this._seqKeyModes.Length && this._seqKeyModes[i] == 2);
            if (!showH || i >= this._seqKeyInHT.Length) { continue; }
            float hxIn = this.SeqTimeToX(this._seqKeyInHT[i], padL, plotW);
            float hyIn = this.SeqValToY(this._seqKeyInHV[i], padT, plotH, minV, maxV);
            if ((pt.X - hxIn) * (pt.X - hxIn) + (pt.Y - hyIn) * (pt.Y - hyIn) <= 64.0f) {
                this._seqDragMode = "tangent_in";
                this._seqActiveKeyArrIdx = i;
                this.SequencerCurveCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
            float hxOut = this.SeqTimeToX(this._seqKeyOutHT[i], padL, plotW);
            float hyOut = this.SeqValToY(this._seqKeyOutHV[i], padT, plotH, minV, maxV);
            if ((pt.X - hxOut) * (pt.X - hxOut) + (pt.Y - hyOut) * (pt.Y - hyOut) <= 64.0f) {
                this._seqDragMode = "tangent_out";
                this._seqActiveKeyArrIdx = i;
                this.SequencerCurveCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
        }

        // Hit-test keyframe markers
        int hitKey = -1;
        for (int i = 0; i < this._seqKeyTimes.Length; i += 1) {
            float kx = this.SeqTimeToX(this._seqKeyTimes[i], padL, plotW);
            float ky = this.SeqValToY(this._seqKeyValues[i], padT, plotH, minV, maxV);
            if ((pt.X - kx) * (pt.X - kx) + (pt.Y - ky) * (pt.Y - ky) <= 64.0f) {
                hitKey = i;
                break;
            }
        }
        bool modMulti = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()) || KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        if (hitKey >= 0) {
            if (modMulti) {
                this._seqKeySelected[hitKey] = !this._seqKeySelected[hitKey];
            } else if (!this._seqKeySelected[hitKey]) {
                for (int i = 0; i < this._seqKeySelected.Length; i += 1) {
                    this._seqKeySelected[i] = (i == hitKey);
                }
            }
            string keysStr = this.BuildSelectedSeqKeysString();
            this.DispatchCommand("seq_select_keys", this.EncodePayloadPair("extra.keys", keysStr));
            this._seqDragMode = "move_keys";
            this._seqDragStartT = this.SeqXToTime(pt.X, padL, plotW);
            this._seqDragStartV = this.SeqYToVal(pt.Y, padT, plotH, minV, maxV);
            this._seqDragOrigT = new float[0];
            this._seqDragOrigV = new float[0];
            for (int i = 0; i < this._seqKeyTimes.Length; i += 1) {
                this._seqDragOrigT.Push(this._seqKeyTimes[i]);
                this._seqDragOrigV.Push(this._seqKeyValues[i]);
            }
            this.DispatchCommand("seq_move_keys", this.EncodePayloadPair("extra.keys", keysStr) + this.EncodePayloadPair("extra.editPhase", "0"));
            this.SequencerCurveCanvas.CaptureMouse();
            this.SequencerCurveCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }

        this._seqDragMode = "marquee";
        this._seqMarqueeX0 = pt.X;
        this._seqMarqueeY0 = pt.Y;
        this._seqMarqueeX1 = pt.X;
        this._seqMarqueeY1 = pt.Y;
        this.SequencerCurveCanvas.CaptureMouse();
        this.SequencerCurveCanvas.InvalidateDraw();
        e.Handled = true;
    }

    public void OnSequencerCanvasRightDown(MouseButtonEventArgs e) {
        if (e == null || this.SequencerCurveCanvas == null) { return; }
        this.SequencerCurveCanvas.Focus();
        this._seqDragMode = "pan";
        this._seqPanLastX = e.X;
        this._seqPanLastY = e.Y;
        this.SequencerCurveCanvas.CaptureMouse();
        e.Handled = true;
    }

    public void OnSequencerCanvasMouseMove(MouseEventArgs e) {
        if (e == null || this.SequencerCurveCanvas == null || this._seqDragMode.Length == 0) { return; }
        Point pt = e.GetPosition(this.SequencerCurveCanvas);
        float padL = 18.0f;
        float padT = 22.0f;
        float plotW = 600.0f;
        float plotH = 100.0f;
        float minV = 0.0f;
        float maxV = 1.0f;
        this.SeqGetPlotMetrics(ref padL, ref padT, ref plotW, ref plotH, ref minV, ref maxV);

        if (this._seqDragMode == "scrub") {
            float t = Math.Clampf(this.SeqXToTime(pt.X, padL, plotW), 0.0f, this._seqDuration);
            this.DispatchCommand("seq_seek", this.EncodePayloadPair("sequencerTime", this.FloatToStr(t)));
            return;
        }
        if (this._seqDragMode == "pan") {
            float dx = e.X - this._seqPanLastX;
            float dy = e.Y - this._seqPanLastY;
            this._seqPanLastX = e.X;
            this._seqPanLastY = e.Y;
            float span = Math.Maxf(0.05f, this._seqViewEnd - this._seqViewStart);
            float dur = this._seqDuration > 0.05f ? this._seqDuration : 2.0f;
            float maxStart = Math.Maxf(0.0f, dur - span);
            float dt = -(dx / plotW) * span;
            float ns = Math.Clampf(this._seqViewStart + dt, 0.0f, maxStart);
            this._seqViewStart = ns;
            this._seqViewEnd = ns + span;
            this._seqAutoFitVal = false;
            float dv = (dy / plotH) * (maxV - minV);
            this._seqValMin = minV + dv;
            this._seqValMax = maxV + dv;
            this.SequencerCurveCanvas.InvalidateDraw();
            return;
        }
        if (this._seqDragMode == "move_keys") {
            float curT = this.SeqXToTime(pt.X, padL, plotW);
            float curV = this.SeqYToVal(pt.Y, padT, plotH, minV, maxV);
            float dt = curT - this._seqDragStartT;
            float dv = curV - this._seqDragStartV;
            for (int i = 0; i < this._seqKeyTimes.Length; i += 1) {
                if (this._seqKeySelected[i]) {
                    this._seqKeyTimes[i] = Math.Maxf(0.0f, this._seqDragOrigT[i] + dt);
                    this._seqKeyValues[i] = this._seqDragOrigV[i] + dv;
                }
            }
            this.SequencerCurveCanvas.InvalidateDraw();
            string enc = this.EncodePayloadPair("extra.dt", this.FloatToStr(dt)) +
                         this.EncodePayloadPair("extra.dv", this.FloatToStr(dv)) +
                         this.EncodePayloadPair("extra.editPhase", "1");
            this.DispatchCommand("seq_move_keys", enc);
            return;
        }
        if (this._seqDragMode == "tangent_in" || this._seqDragMode == "tangent_out") {
            int ai = this._seqActiveKeyArrIdx;
            if (ai >= 0 && ai < this._seqKeyTimes.Length) {
                bool isOut = (this._seqDragMode == "tangent_out");
                float ht = this.SeqXToTime(pt.X, padL, plotW);
                float hv = this.SeqYToVal(pt.Y, padT, plotH, minV, maxV);
                if (isOut) {
                    this._seqKeyOutHT[ai] = Math.Maxf(this._seqKeyTimes[ai] + 0.02f, ht);
                    this._seqKeyOutHV[ai] = hv;
                } else {
                    this._seqKeyInHT[ai] = Math.Minf(this._seqKeyTimes[ai] - 0.02f, ht);
                    this._seqKeyInHV[ai] = hv;
                }
                string enc = this.EncodePayloadPair("extra.trackIdx", EditorMath.IntToStr(this._seqKeyTrackIdx[ai])) +
                             this.EncodePayloadPair("extra.keyIdx", EditorMath.IntToStr(this._seqKeyIdx[ai])) +
                             this.EncodePayloadPair("extra.isOutHandle", isOut ? "1" : "0") +
                             this.EncodePayloadPair("extra.handleTime", this.FloatToStr(ht)) +
                             this.EncodePayloadPair("extra.handleValue", this.FloatToStr(hv)) +
                             this.EncodePayloadPair("extra.mergeKey", "Sequencer.TangentDrag") +
                             this.EncodePayloadPair("extra.editPhase", "1");
                this.DispatchCommand("seq_set_tangent_handle", enc);
            }
            return;
        }
        if (this._seqDragMode == "marquee") {
            this._seqMarqueeX1 = pt.X;
            this._seqMarqueeY1 = pt.Y;
            this.SequencerCurveCanvas.InvalidateDraw();
        }
    }

    public void OnSequencerCanvasLeftUp(MouseButtonEventArgs e) {
        if (this.SequencerCurveCanvas != null) {
            this.SequencerCurveCanvas.ReleaseMouseCapture();
        }
        string mode = this._seqDragMode;
        this._seqDragMode = "";
        if (mode.Length == 0) { return; }

        float padL = 18.0f;
        float padT = 22.0f;
        float plotW = 600.0f;
        float plotH = 100.0f;
        float minV = 0.0f;
        float maxV = 1.0f;
        this.SeqGetPlotMetrics(ref padL, ref padT, ref plotW, ref plotH, ref minV, ref maxV);

        if (mode == "move_keys" && e != null) {
            Point pt = e.GetPosition(this.SequencerCurveCanvas);
            float dt = this.SeqXToTime(pt.X, padL, plotW) - this._seqDragStartT;
            float dv = this.SeqYToVal(pt.Y, padT, plotH, minV, maxV) - this._seqDragStartV;
            string enc = this.EncodePayloadPair("extra.dt", this.FloatToStr(dt)) +
                         this.EncodePayloadPair("extra.dv", this.FloatToStr(dv)) +
                         this.EncodePayloadPair("extra.editPhase", "2");
            this.DispatchCommand("seq_move_keys", enc);
        } else if ((mode == "tangent_in" || mode == "tangent_out") && e != null) {
            int ai = this._seqActiveKeyArrIdx;
            if (ai >= 0 && ai < this._seqKeyTimes.Length) {
                Point pt = e.GetPosition(this.SequencerCurveCanvas);
                bool isOut = (mode == "tangent_out");
                float ht = this.SeqXToTime(pt.X, padL, plotW);
                float hv = this.SeqYToVal(pt.Y, padT, plotH, minV, maxV);
                string enc = this.EncodePayloadPair("extra.trackIdx", EditorMath.IntToStr(this._seqKeyTrackIdx[ai])) +
                             this.EncodePayloadPair("extra.keyIdx", EditorMath.IntToStr(this._seqKeyIdx[ai])) +
                             this.EncodePayloadPair("extra.isOutHandle", isOut ? "1" : "0") +
                             this.EncodePayloadPair("extra.handleTime", this.FloatToStr(ht)) +
                             this.EncodePayloadPair("extra.handleValue", this.FloatToStr(hv)) +
                             this.EncodePayloadPair("extra.mergeKey", "Sequencer.TangentDrag") +
                             this.EncodePayloadPair("extra.editPhase", "2");
                this.DispatchCommand("seq_set_tangent_handle", enc);
            }
        } else if (mode == "marquee") {
            float x0 = Math.Minf(this._seqMarqueeX0, this._seqMarqueeX1);
            float x1 = Math.Maxf(this._seqMarqueeX0, this._seqMarqueeX1);
            float y0 = Math.Minf(this._seqMarqueeY0, this._seqMarqueeY1);
            float y1 = Math.Maxf(this._seqMarqueeY0, this._seqMarqueeY1);
            bool modMulti = e != null && (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()) || KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
            if ((x1 - x0) > 4.0f || (y1 - y0) > 4.0f) {
                for (int i = 0; i < this._seqKeyTimes.Length; i += 1) {
                    float kx = this.SeqTimeToX(this._seqKeyTimes[i], padL, plotW);
                    float ky = this.SeqValToY(this._seqKeyValues[i], padT, plotH, minV, maxV);
                    bool inside = kx >= x0 && kx <= x1 && ky >= y0 && ky <= y1;
                    if (modMulti) {
                        if (inside) { this._seqKeySelected[i] = !this._seqKeySelected[i]; }
                    } else {
                        this._seqKeySelected[i] = inside;
                    }
                }
            } else if (!modMulti) {
                for (int i = 0; i < this._seqKeySelected.Length; i += 1) {
                    this._seqKeySelected[i] = false;
                }
            }
            string keysStr = this.BuildSelectedSeqKeysString();
            this.DispatchCommand("seq_select_keys", this.EncodePayloadPair("extra.keys", keysStr) + this.EncodePayloadPair("extra.clear", "1"));
        }
        if (this.SequencerCurveCanvas != null) { this.SequencerCurveCanvas.InvalidateDraw(); }
        if (e != null) { e.Handled = true; }
    }

    public void OnSequencerCanvasRightUp(MouseButtonEventArgs e) {
        if (this.SequencerCurveCanvas != null) {
            this.SequencerCurveCanvas.ReleaseMouseCapture();
        }
        if (this._seqDragMode == "pan") {
            this._seqDragMode = "";
        }
        if (e != null) { e.Handled = true; }
    }

    public void ApplySequencerWheelDelta(float dy, float dx, bool ctrl, bool shift) {
        if (this.SequencerCurveCanvas == null) { return; }
        float oldSpan = Math.Maxf(0.05f, this._seqViewEnd - this._seqViewStart);
        float dur = this._seqDuration > 0.05f ? this._seqDuration : 2.0f;

        if (!ctrl && (Math.Absf(dx) > 0.0001f || shift)) {
            float panDir = Math.Absf(dx) > 0.0001f ? dx : dy;
            float shiftSec = -panDir * oldSpan * 0.12f;
            float maxStart = Math.Maxf(0.0f, dur - oldSpan);
            float nextStart = Math.Clampf(this._seqViewStart + shiftSec, 0.0f, maxStart);
            this._seqViewStart = nextStart;
            this._seqViewEnd = nextStart + oldSpan;
            this._seqViewInitialized = true;
            this.SequencerCurveCanvas.InvalidateDraw();
            return;
        }

        if (Math.Absf(dy) > 0.0001f) {
            float clampedDy = Math.Clampf(dy, -3.0f, 3.0f);
            float factor = clampedDy >= 0.0f
                ? (1.0f / (1.0f + 0.15f * clampedDy))
                : (1.0f - 0.15f * clampedDy);
            float maxSpan = Math.Maxf(dur * 2.5f, 10.0f);
            float newSpan = Math.Clampf(oldSpan * factor, 0.1f, maxSpan);
            float maxStart = Math.Maxf(0.0f, dur - newSpan);
            float newStart = Math.Clampf(this._seqViewStart, 0.0f, maxStart);
            this._seqViewStart = newStart;
            this._seqViewEnd = newStart + newSpan;
            this._seqViewInitialized = true;
            this.SequencerCurveCanvas.InvalidateDraw();
        }
    }

    public void OnSequencerCanvasWheel(MouseWheelEventArgs e) {
        if (e == null || this.SequencerCurveCanvas == null) { return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        float dx = Math.Absf(e.DeltaX) >= 20.0f ? (e.DeltaX / 120.0f) : e.DeltaX;
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        this.ApplySequencerWheelDelta(dy, dx, ctrl, shift);
        e.Handled = true;
    }

    public void OnSequencerCanvasKeyDown(KeyEventArgs e) {
        if (e == null) { return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        if (ctrl && e.Key == KeyCode.C) {
            this.DispatchCommand("seq_copy_keys", this.EncodePayloadPair("extra.keys", this.BuildSelectedSeqKeysString()));
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.V) {
            this.DispatchCommand("seq_paste_keys", "");
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Delete || e.Key == KeyCode.Backspace) {
            string ks = this.BuildSelectedSeqKeysString();
            if (ks.Length > 0) {
                this.DispatchCommand("seq_delete_keys", this.EncodePayloadPair("extra.keys", ks));
                e.Handled = true;
            }
            return;
        }
        if (e.Key == KeyCode.F) {
            this.SequencerZoomFit();
            e.Handled = true;
        }
    }

    public void HostClearSequencerTracks() {
        this._seqTrackLabels = new string[0];
        this._seqTrackIndices = new int[0];
        this._seqTrackActive = new bool[0];
        if (this.SequencerTrackStrip != null) {
            this.SequencerTrackStrip.ClearChildren();
        }
    }

    public void HostAddSequencerTrack(int trackIdx, string label, bool isActive) {
        this._seqTrackIndices.Push(trackIdx);
        this._seqTrackLabels.Push(label == null ? "" : label);
        this._seqTrackActive.Push(isActive);
    }

    public void HostSetSequencerState(float currentTime, float duration, bool isPlaying, string statsText) {
        this._seqCurTime = currentTime;
        this._seqDuration = duration > 0.05f ? duration : 2.0f;
        if (!this._seqViewInitialized) {
            this._seqViewStart = 0.0f;
            this._seqViewEnd = this._seqDuration;
            this._seqViewInitialized = true;
        }
        if (this.SequencerStatsText != null) {
            this.SequencerStatsText.Text = statsText == null ? "" : statsText;
        }
        if (this.SequencerTimeSlider != null) {
            this._suppressSliderEvents = true;
            this.SequencerTimeSlider.Minimum = 0.0f;
            this.SequencerTimeSlider.Maximum = this._seqDuration;
            this.SequencerTimeSlider.Value = Math.Clampf(currentTime, 0.0f, this._seqDuration);
            this._suppressSliderEvents = false;
        }
        if (this.SequencerCurveCanvas != null) {
            this.SequencerCurveCanvas.InvalidateDraw();
        }
    }

    public void HostBeginSequencerCurve(string trackLabel, float duration, float curTime, bool autoKeyOn) {
        this._seqTrackLabel = trackLabel == null ? "No Track" : trackLabel;
        this._seqDuration = duration > 0.05f ? duration : 2.0f;
        if (!this._seqViewInitialized) {
            this._seqViewStart = 0.0f;
            this._seqViewEnd = this._seqDuration;
            this._seqViewInitialized = true;
        }
        this._seqCurTime = curTime;
        this._seqAutoKeyOn = autoKeyOn;
        this._seqSampleTimes = new float[0];
        this._seqSampleValues = new float[0];
        this._seqEventTimes = new float[0];
        this._seqEventNames = new string[0];
        if (this._seqDragMode == "move_keys") {
            return;
        }
        this._seqKeyTimes = new float[0];
        this._seqKeyValues = new float[0];
        this._seqKeyModes = new int[0];
        this._seqKeyTrackIdx = new int[0];
        this._seqKeyIdx = new int[0];
        this._seqKeyInT = new float[0];
        this._seqKeyOutT = new float[0];
        this._seqKeyInHT = new float[0];
        this._seqKeyInHV = new float[0];
        this._seqKeyOutHT = new float[0];
        this._seqKeyOutHV = new float[0];
        this._seqKeySelected = new bool[0];
    }

    public void HostAddSequencerCurveSample(float t, float v) {
        this._seqSampleTimes.Push(t);
        this._seqSampleValues.Push(v);
    }

    public void HostAddSequencerKeyMarker(float t, float v, int mode) {
        if (this._seqDragMode == "move_keys") { return; }
        this._seqKeyTimes.Push(t);
        this._seqKeyValues.Push(v);
        this._seqKeyModes.Push(mode);
    }

    public void HostAddSequencerKeyEx(
        int trackIdx, int keyIdx, float t, float v, int mode,
        float inTangent, float outTangent,
        float inHandleT, float inHandleV,
        float outHandleT, float outHandleV,
        bool selected) {
        if (this._seqDragMode == "move_keys") { return; }
        this._seqKeyTrackIdx.Push(trackIdx);
        this._seqKeyIdx.Push(keyIdx);
        this._seqKeyInT.Push(inTangent);
        this._seqKeyOutT.Push(outTangent);
        this._seqKeyInHT.Push(inHandleT);
        this._seqKeyInHV.Push(inHandleV);
        this._seqKeyOutHT.Push(outHandleT);
        this._seqKeyOutHV.Push(outHandleV);
        this._seqKeySelected.Push(selected);
    }

    public void HostAddSequencerEventMarker(float t, string methodName) {
        this._seqEventTimes.Push(t);
        this._seqEventNames.Push(methodName == null ? "" : methodName);
    }

    public void HostCommitSequencerCurve() {
        this.BindThemeBackground(this._btnSeqAutoKey, this._seqAutoKeyOn ? "Theme.Danger" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnSeqAutoKey, "autokey", this._seqAutoKeyOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        if (this.SequencerTrackStrip != null) {
            this.SequencerTrackStrip.ClearChildren();
            var self = this;
            for (int i = 0; i < this._seqTrackIndices.Length; i += 1) {
                int ti = this._seqTrackIndices[i];
                bool act = this._seqTrackActive[i];
                int capturedIdx = ti;
                var tb = new Button();
                tb.SetContent(this._seqTrackLabels[i]);
                tb.FontSize = 11.5f;
                tb.Height = 22.0f;
                tb.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
                tb.CornerRadius = new CornerRadius(4.0f);
                tb.BorderThickness = new Thickness(1.0f);
                this.BindThemeBorder(tb, "Theme.BorderSubtle");
                this.BindThemeBackground(tb, act ? "Theme.Accent" : "Theme.BgInput");
                this.BindThemeForeground(tb, act ? "Theme.TextOnAccent" : "Theme.TextSecondary");
                this.MarkButtonLocalChrome(tb);
                tb.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("seq_select_track", self.EncodePayloadPair("extra.trackIdx", EditorMath.IntToStr(capturedIdx)));
                };
                this.SequencerTrackStrip.AddChild(tb);
            }
        }
        if (this.SequencerCurveCanvas != null) {
            this.SequencerCurveCanvas.InvalidateDraw();
        }
    }

    public void HostSetMotionToolbarState(bool isMotionMode, string clipName, string layerName, bool ikModeOn) {
        // Legacy compatibility shim: .amob now renders in dedicated MotionStage + unified Animation Deck.
    }

    public void RenderSequencerCurveCanvas(DrawingContext dc) {
        if (dc == null) { return; }
        this.SequencerCurveDrawCount += 1;
        float w = this.SequencerCurveCanvas != null && this.SequencerCurveCanvas.ActualWidth > 40.0f ? this.SequencerCurveCanvas.ActualWidth : 640.0f;
        float h = this.SequencerCurveCanvas != null && this.SequencerCurveCanvas.ActualHeight > 40.0f ? this.SequencerCurveCanvas.ActualHeight : 140.0f;

        uint bgRgba = this.ThemeRgba("Theme.BgCanvas", 255u);
        uint headerRgba = this.ThemeRgba("Theme.BgHeader", 255u);
        uint gridRgba = this.ThemeRgba("Theme.Border", 255u);
        uint curveRgba = this.ThemeRgba("Theme.AccentHover", 255u);
        uint keyRgba = this.ThemeRgba("Theme.Warning", 255u);
        uint keySelRgba = this.ThemeRgba("Theme.TextOnAccent", 255u);
        uint handleInRgba = this.ThemeRgba("Theme.Info", 255u);
        uint handleOutRgba = this.ThemeRgba("Theme.Success", 255u);
        uint evRgba = this.ThemeRgba("Theme.Purple", 255u);
        uint playheadRgba = this.ThemeRgba("Theme.Danger", 255u);
        uint textRgba = this.ThemeRgba("Theme.TextSecondary", 255u);

        dc.FillRect(0.0f, 0.0f, w, h, bgRgba, -1);
        float padL = 18.0f;
        float padT = 22.0f;
        float plotW = 600.0f;
        float plotH = 100.0f;
        float minV = 0.0f;
        float maxV = 1.0f;
        this.SeqGetPlotMetrics(ref padL, ref padT, ref plotW, ref plotH, ref minV, ref maxV);

        dc.FillRect(0.0f, 0.0f, w, padT, headerRgba, -1);
        dc.StrokeRect(padL, padT, plotW, plotH, gridRgba, 1.0f);

        // Time ruler ticks
        float span = Math.Maxf(0.05f, this._seqViewEnd - this._seqViewStart);
        int tickCount = 6;
        for (int ti = 0; ti <= tickCount; ti += 1) {
            float frac = (float)ti / (float)tickCount;
            float tx = padL + frac * plotW;
            dc.DrawLine(tx, padT - 4.0f, tx, padT + plotH, gridRgba, 1.0f);
            float tVal = this._seqViewStart + frac * span;
            dc.DrawText(this.FloatToStr(tVal), tx + 2.0f, 2.0f, 64.0f, 16.0f, "", 10.5f, textRgba, HorizontalAlignment.Left, VerticalAlignment.Center);
        }

        dc.PushClip(padL - 4.0f, padT - 4.0f, plotW + 8.0f, plotH + 8.0f);
        for (int i = 1; i < this._seqSampleTimes.Length; i += 1) {
            float x0 = this.SeqTimeToX(this._seqSampleTimes[i - 1], padL, plotW);
            float y0 = this.SeqValToY(this._seqSampleValues[i - 1], padT, plotH, minV, maxV);
            float x1 = this.SeqTimeToX(this._seqSampleTimes[i], padL, plotW);
            float y1 = this.SeqValToY(this._seqSampleValues[i], padT, plotH, minV, maxV);
            dc.DrawLine(x0, y0, x1, y1, curveRgba, 2.0f);
        }

        for (int i = 0; i < this._seqKeyTimes.Length; i += 1) {
            float kx = this.SeqTimeToX(this._seqKeyTimes[i], padL, plotW);
            float ky = this.SeqValToY(this._seqKeyValues[i], padT, plotH, minV, maxV);
            bool isSel = i < this._seqKeySelected.Length && this._seqKeySelected[i];
            bool isBez = i < this._seqKeyModes.Length && this._seqKeyModes[i] == 2;
            if ((isSel || isBez) && i < this._seqKeyInHT.Length) {
                float hxIn = this.SeqTimeToX(this._seqKeyInHT[i], padL, plotW);
                float hyIn = this.SeqValToY(this._seqKeyInHV[i], padT, plotH, minV, maxV);
                float hxOut = this.SeqTimeToX(this._seqKeyOutHT[i], padL, plotW);
                float hyOut = this.SeqValToY(this._seqKeyOutHV[i], padT, plotH, minV, maxV);
                dc.DrawLine(kx, ky, hxIn, hyIn, handleInRgba, 1.3f);
                dc.FillEllipse(hxIn, hyIn, 3.8f, 3.8f, handleInRgba, -1);
                dc.DrawLine(kx, ky, hxOut, hyOut, handleOutRgba, 1.3f);
                dc.FillEllipse(hxOut, hyOut, 3.8f, 3.8f, handleOutRgba, -1);
            }
            dc.FillEllipse(kx, ky, isSel ? 5.5f : 4.2f, isSel ? 5.5f : 4.2f, isSel ? keySelRgba : keyRgba, -1);
            if (isSel) {
                dc.StrokeEllipse(kx, ky, 6.5f, 6.5f, curveRgba, 1.8f);
            }
        }

        for (int i = 0; i < this._seqEventTimes.Length; i += 1) {
            float ex = this.SeqTimeToX(this._seqEventTimes[i], padL, plotW);
            dc.DrawLine(ex, padT, ex, padT + plotH, evRgba, 1.5f);
        }

        if (this._seqDragMode == "marquee") {
            float mx = Math.Minf(this._seqMarqueeX0, this._seqMarqueeX1);
            float my = Math.Minf(this._seqMarqueeY0, this._seqMarqueeY1);
            float mw = Math.Absf(this._seqMarqueeX1 - this._seqMarqueeX0);
            float mh = Math.Absf(this._seqMarqueeY1 - this._seqMarqueeY0);
            dc.FillRect(mx, my, mw, mh, this.ThemeRgba("Theme.AccentSubtle", 80u), -1);
            dc.StrokeRect(mx, my, mw, mh, this.ThemeRgba("Theme.BorderStrong", 255u), 1.2f);
        }
        dc.PopClip();

        float phX = this.SeqTimeToX(this._seqCurTime, padL, plotW);
        dc.DrawLine(phX, 2.0f, phX, padT + plotH + 4.0f, playheadRgba, 2.0f);
        dc.FillEllipse(phX, 10.0f, 4.5f, 4.5f, playheadRgba, -1);
    }

    public int GetSequencerCurveDrawCount() {
        return this.SequencerCurveDrawCount;
    }

    public float GetSequencerViewStart() { return this._seqViewStart; }
    public float GetSequencerViewEnd() { return this._seqViewEnd; }
}
