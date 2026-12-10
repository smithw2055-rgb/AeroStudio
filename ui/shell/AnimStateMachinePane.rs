module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    // =========================================================================
    // Animation State Machine Workspace (Full-Stage & Compact Host)
    // =========================================================================
    internal Grid _motionSmStageHost;
    internal Border _smStageCanvasSlot;
    internal StackPanel _smStageParamsList;
    internal Border _smInspectorHost;
    internal Border _smInspectorParamsHost;
    internal float _smInspParamsH = 240.0f;
    internal bool _smInspParamsVisible = false;
    internal StackPanel _smStageInspectorBody;
    internal TextBlock _smStageLayerLabel;
    internal TextBlock _smStageParamHeader;
    internal int _mSmSelectedKind = 3;
    internal int _mSmSelectedClipIndex = -1;
    internal string _mSmSelectedBlendSummary = "";
    internal Button _smStateClipDropdownBtn;
    internal Popup _smStateClipPopup;
    internal StackPanel _smStateClipPopupList;

    internal int[] _smParamIndices = new int[0];
    internal string[] _smParamNames = new string[0];
    internal string[] _smParamKinds = new string[0];
    internal float[] _smParamVals = new float[0];
    internal float[] _smParamDefaults = new float[0];

    internal string _mSmSelectedTitle = "";
    internal string _mSmSelectedClip = "";
    internal bool _mSmSelectedIsEntry = false;
    internal string _lastSmStageModeSynced = "";

    internal Button _smStageLayerBtn;
    internal TextBox _smNewParamBox;
    internal Button _smNewParamKindBtn;
    internal int _smNewParamKind = 0; // 0=Float, 2=Bool, 3=Trigger

    internal Border _smGraphHostSlot;
    internal Button _animSmDockBtn;
    internal Border _smLivePreviewPip;
    internal ViewportSurface _smMiniViewport;
    internal TextBlock _smPipStateText;
    internal Button _smPipPlayBtn;
    internal Button _smPipToggleBtn;
    internal bool _smPipCollapsed = false;

    internal int[] _smTransGlobalIdx = new int[0];
    internal string[] _smTransToName = new string[0];
    internal float[] _smTransDur = new float[0];
    internal bool[] _smTransHasExit = new bool[0];
    internal float[] _smTransExitTime = new float[0];
    internal bool[] _smTransCanInterrupt = new bool[0];

    internal int[] _smCondTransIdx = new int[0];
    internal int[] _smCondGlobalIdx = new int[0];
    internal int[] _smCondLocalIdx = new int[0];
    internal int[] _smCondInputIdx = new int[0];
    internal string[] _smCondInputName = new string[0];
    internal int[] _smCondOp = new int[0];
    internal string[] _smCondOpSym = new string[0];
    internal float[] _smCondThresh = new float[0];

    // BlendSpace2D Interactive Canvas State
    internal Grid _anim2dBlendSpaceHost;
    internal CustomDrawElement _bs2dCanvas;
    internal TextBlock _bs2dTitleText;
    internal Button _bs2dParamXBtn;
    internal Button _bs2dParamYBtn;
    internal Button _animSmAddBsBtn;
    internal int _bs2dLayerIdx = 0;
    internal int _bs2dStateIdx = -1;
    internal string _bs2dStateName = "Locomotion2D";
    internal string _bs2dParamX = "MoveX";
    internal string _bs2dParamY = "MoveY";
    internal float _bs2dCurX = 0.0f;
    internal float _bs2dCurY = 0.0f;
    internal int _bs2dSelectedPtIdx = -1;
    internal int[] _bs2dPtIndices = new int[0];
    internal string[] _bs2dPtClips = new string[0];
    internal float[] _bs2dPtXs = new float[0];
    internal float[] _bs2dPtYs = new float[0];
    internal bool[] _bs2dPtFlipX = new bool[0];
    internal bool[] _bs2dPtActive = new bool[0];
    internal int _bs2dDragMode = 0; // 0=none, 1=dragCursor, 2=dragPoint
    internal int _bs2dDragPtIdx = -1;
    internal Button _bs2dInspClipBtn;
    internal Popup _bs2dInspClipPopup;
    internal StackPanel _bs2dInspClipPopupList;

    public void InitAnimStateMachineFields() {
        this._smParamIndices = new int[0];
        this._smParamNames = new string[0];
        this._smParamKinds = new string[0];
        this._smParamVals = new float[0];
        this._smParamDefaults = new float[0];
        this._mSmSelectedTitle = "";
        this._mSmSelectedClip = "";
        this._mSmSelectedIsEntry = false;
        this._mSmSelectedKind = 3;
        this._mSmSelectedClipIndex = -1;
        this._mSmSelectedBlendSummary = "";
        this._lastSmStageModeSynced = "";
        this._bs2dLayerIdx = 0;
        this._bs2dStateIdx = -1;
        this._bs2dStateName = "Locomotion2D";
        this._bs2dParamX = "MoveX";
        this._bs2dParamY = "MoveY";
        this._bs2dCurX = 0.0f;
        this._bs2dCurY = 0.0f;
        this._bs2dSelectedPtIdx = -1;
        this._bs2dDragMode = 0;
        this._bs2dDragPtIdx = -1;
        this.HostClearAnim2dBlendSpace();
    }

    public void HostClearAnim2dBlendSpace() {
        this._bs2dPtIndices = new int[0];
        this._bs2dPtClips = new string[0];
        this._bs2dPtXs = new float[0];
        this._bs2dPtYs = new float[0];
        this._bs2dPtFlipX = new bool[0];
        this._bs2dPtActive = new bool[0];
    }

    public void HostSetAnim2dBlendSpaceMeta(
        int layerIdx,
        int stateIdx,
        string stateName,
        string paramX,
        string paramY,
        float curX,
        float curY,
        int selectedPtIdx) {
        this._bs2dLayerIdx = layerIdx;
        this._bs2dStateIdx = stateIdx;
        this._bs2dStateName = (stateName != null && stateName.Length > 0) ? stateName : "BlendSpace2D";
        this._bs2dParamX = (paramX != null && paramX.Length > 0) ? paramX : "MoveX";
        this._bs2dParamY = (paramY != null && paramY.Length > 0) ? paramY : "MoveY";
        this._bs2dCurX = curX;
        this._bs2dCurY = curY;
        this._bs2dSelectedPtIdx = selectedPtIdx;
    }

    public void HostAddAnim2dBlendPoint(int ptIdx, string clipName, float x, float y, bool flipX, bool isActiveNearest) {
        this._bs2dPtIndices.Push(ptIdx);
        this._bs2dPtClips.Push(clipName == null ? "Clip" : clipName);
        this._bs2dPtXs.Push(x);
        this._bs2dPtYs.Push(y);
        this._bs2dPtFlipX.Push(flipX);
        this._bs2dPtActive.Push(isActiveNearest);
    }

    public void HostCommitAnim2dBlendSpace() {
        if (this._bs2dTitleText != null) {
            this._bs2dTitleText.Text = this._bs2dStateName + " · BlendSpace2D";
        }
        if (this._bs2dParamXBtn != null) {
            this._bs2dParamXBtn.SetContent("X: " + this._bs2dParamX);
        }
        if (this._bs2dParamYBtn != null) {
            this._bs2dParamYBtn.SetContent("Y: " + this._bs2dParamY);
        }
        if (this._bs2dCanvas != null) {
            this._bs2dCanvas.InvalidateDraw();
        }
        if (this._motionStageMode == "statemachine") {
            this.RebuildSmStageSidebars();
        }
    }

    internal Grid BuildMotionSmFullStageHost() {
        var self = this;
        var host = new Grid();
        host.Name = "MotionSmFullStageHost";
        host.Visibility = Visibility.Collapsed;

        // Full-Stage State Machine Graph Slot + Corner Live Preview PiP
        this._smStageCanvasSlot = new Border();
        this._smStageCanvasSlot.ClipToBounds = true;
        this.BindThemeBackground(this._smStageCanvasSlot, "Theme.BgDeep");

        var centerLayer = new Grid();
        centerLayer.ClipToBounds = true;

        this._smGraphHostSlot = new Border();
        centerLayer.AddChild(this._smGraphHostSlot);

        this._anim2dBlendSpaceHost = this.BuildBlendSpace2DCanvas();
        this._anim2dBlendSpaceHost.Visibility = Visibility.Collapsed;
        centerLayer.AddChild(this._anim2dBlendSpaceHost);

        this._smLivePreviewPip = new Border();
        this._smLivePreviewPip.Name = "SmLivePreviewPip";
        this._smLivePreviewPip.Width = 216.0f;
        this._smLivePreviewPip.HorizontalAlignment = HorizontalAlignment.Right;
        this._smLivePreviewPip.VerticalAlignment = VerticalAlignment.Bottom;
        this._smLivePreviewPip.Margin = new Thickness(0.0f, 0.0f, 10.0f, 10.0f);
        this._smLivePreviewPip.CornerRadius = new CornerRadius(6.0f);
        this._smLivePreviewPip.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(this._smLivePreviewPip, "Theme.OverlayBg");
        this.BindThemeBorder(this._smLivePreviewPip, "Theme.BorderPopup");

        var pipGrid = new Grid();
        pipGrid.SetRowDefinitions("24,Auto");

        var pipHdr = new Border();
        pipHdr.Padding = new Thickness(7.0f, 0.0f, 4.0f, 0.0f);
        pipHdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(pipHdr, "Theme.BgHeader");
        this.BindThemeBorder(pipHdr, "Theme.Border");
        UIElement.SetGridRow(pipHdr, 0);

        var pipHdrGrid = new Grid();
        pipHdrGrid.SetColumnDefinitions("*,Auto,Auto");

        this._smPipStateText = new TextBlock("Live Preview");
        this._smPipStateText.FontSize = 10.5f;
        this._smPipStateText.FontWeight = "SemiBold";
        this._smPipStateText.VerticalAlignment = VerticalAlignment.Center;
        this._smPipStateText.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(this._smPipStateText, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._smPipStateText, 0);

        this._smPipPlayBtn = this.MakeTinyButton("▶", "Play / Pause Live Preview", "Theme.BgInput", "Theme.Success", "");
        this._smPipPlayBtn.Width = 20.0f;
        this._smPipPlayBtn.Height = 18.0f;
        this._smPipPlayBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand(self._animPlaying ? "motion_pause" : "motion_play", "");
        };
        UIElement.SetGridColumn(this._smPipPlayBtn, 1);

        this._smPipToggleBtn = this.MakeTinyButton("▾", "Collapse / Expand Preview", "Theme.BgInput", "Theme.TextSecondary", "");
        this._smPipToggleBtn.Width = 20.0f;
        this._smPipToggleBtn.Height = 18.0f;
        this._smPipToggleBtn.Margin = new Thickness(3.0f, 0.0f, 0.0f, 0.0f);
        this._smPipToggleBtn.Click += (object s, RoutedEventArgs e) => {
            self._smPipCollapsed = !self._smPipCollapsed;
            if (self._smMiniViewport != null) {
                self._smMiniViewport.Visibility = self._smPipCollapsed ? Visibility.Collapsed : Visibility.Visible;
            }
            if (self._smPipToggleBtn != null) {
                self._smPipToggleBtn.SetContent(self._smPipCollapsed ? "▸" : "▾");
            }
        };
        UIElement.SetGridColumn(this._smPipToggleBtn, 2);

        pipHdrGrid.AddChild(this._smPipStateText);
        pipHdrGrid.AddChild(this._smPipPlayBtn);
        pipHdrGrid.AddChild(this._smPipToggleBtn);
        pipHdr.Child = pipHdrGrid;

        this._smMiniViewport = new ViewportSurface();
        this._smMiniViewport.Name = "SmMiniPreviewViewport";
        this._smMiniViewport.Height = 152.0f;
        this._smMiniViewport.FlowDirection = "LeftToRight";
        this._smMiniViewport.TextureUri = "viewport://motion_main";
        UIElement.SetGridRow(this._smMiniViewport, 1);

        pipGrid.AddChild(pipHdr);
        pipGrid.AddChild(this._smMiniViewport);
        this._smLivePreviewPip.Child = pipGrid;
        centerLayer.AddChild(this._smLivePreviewPip);
        this._smStageCanvasSlot.Child = centerLayer;

        host.AddChild(this._smStageCanvasSlot);

        this._motionSmStageHost = host;
        return host;
    }

    internal Border BuildMotionSmParamsInspectorHost() {
        var self = this;
        var host = new Border();
        host.Name = "MotionSmInspectorParamsHost";
        host.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        host.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(host, "Theme.BgPanel");
        this.BindThemeBorder(host, "Theme.Border");

        var grid = new Grid();
        grid.SetRowDefinitions("Auto,*");

        // Row 0: Layers + Parameters Header & Inline Parameter Creator
        var hdrBorder = new Border();
        hdrBorder.Padding = new Thickness(8.0f, 5.0f, 8.0f, 5.0f);
        hdrBorder.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(hdrBorder, "Theme.BgHeader");
        this.BindThemeBorder(hdrBorder, "Theme.Border");
        UIElement.SetGridRow(hdrBorder, 0);

        var hdrStack = new StackPanel();
        hdrStack.Orientation = Orientation.Vertical;
        hdrStack.Spacing = 4.0f;

        var topRow = new Grid();
        topRow.SetColumnDefinitions("*,Auto,Auto");
        topRow.ColumnSpacing = 4.0f;

        this._smStageParamHeader = new TextBlock(this.LocText("HdrSmParameters", "Parameters (Live Test)"));
        this._smStageParamHeader.FontSize = 11.5f;
        this._smStageParamHeader.FontWeight = "SemiBold";
        this._smStageParamHeader.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._smStageParamHeader, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._smStageParamHeader, 0);

        var lblLayerTag = new TextBlock(this.LocText("HdrSmLayers", "Layers") + ":");
        lblLayerTag.FontSize = 10.5f;
        lblLayerTag.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lblLayerTag, "Theme.TextMuted");
        UIElement.SetGridColumn(lblLayerTag, 1);

        var btnCycleLayer = new Button();
        this._smStageLayerBtn = btnCycleLayer;
        btnCycleLayer.Height = 20.0f;
        btnCycleLayer.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        btnCycleLayer.FontSize = 10.5f;
        btnCycleLayer.SetContent(this._animSmLayerName);
        btnCycleLayer.SetToolTip("Switch State Machine Layer");
        this.StyleFlatButton(btnCycleLayer);
        btnCycleLayer.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_cycle_layer", "");
        };
        UIElement.SetGridColumn(btnCycleLayer, 2);

        topRow.AddChild(this._smStageParamHeader);
        topRow.AddChild(lblLayerTag);
        topRow.AddChild(btnCycleLayer);

        this._smStageLayerLabel = new TextBlock("Base");
        this._smStageLayerLabel.FontSize = 11.0f;
        this._smStageLayerLabel.Visibility = Visibility.Collapsed;

        // Inline Parameter Creator Row
        var addParamRow = new Grid();
        addParamRow.SetColumnDefinitions("*,Auto,Auto");
        addParamRow.ColumnSpacing = 3.0f;

        this._smNewParamBox = new TextBox();
        this.StyleStudioTextBox(this._smNewParamBox);
        this._smNewParamBox.Height = 22.0f;
        this._smNewParamBox.FontSize = 11.0f;
        this._smNewParamBox.PlaceholderText = this.LocText("PlaceholderSmNewParam", "New param...");
        UIElement.SetGridColumn(this._smNewParamBox, 0);

        this._smNewParamKindBtn = new Button();
        this._smNewParamKindBtn.Height = 22.0f;
        this._smNewParamKindBtn.MinWidth = 44.0f;
        this._smNewParamKindBtn.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._smNewParamKindBtn.FontSize = 10.5f;
        this._smNewParamKindBtn.SetContent("Float");
        this.StyleFlatButton(this._smNewParamKindBtn);
        this._smNewParamKindBtn.Click += (object s, RoutedEventArgs e) => {
            if (self._motionAnim2dActive) {
                if (self._smNewParamKind == 0) { self._smNewParamKind = 1; self._smNewParamKindBtn.SetContent("Int"); }
                else if (self._smNewParamKind == 1) { self._smNewParamKind = 2; self._smNewParamKindBtn.SetContent("Bool"); }
                else if (self._smNewParamKind == 2) { self._smNewParamKind = 3; self._smNewParamKindBtn.SetContent("Trig"); }
                else { self._smNewParamKind = 0; self._smNewParamKindBtn.SetContent("Float"); }
            } else {
                if (self._smNewParamKind == 0) { self._smNewParamKind = 2; self._smNewParamKindBtn.SetContent("Bool"); }
                else if (self._smNewParamKind == 2) { self._smNewParamKind = 3; self._smNewParamKindBtn.SetContent("Trig"); }
                else { self._smNewParamKind = 0; self._smNewParamKindBtn.SetContent("Float"); }
            }
        };
        UIElement.SetGridColumn(this._smNewParamKindBtn, 1);

        var btnAddParam = this.MakeTinyButton("+", this.LocText("TipSmAddParam", "Add Parameter"), "Theme.Accent", "Theme.TextOnAccent", "");
        btnAddParam.Width = 22.0f;
        btnAddParam.Height = 22.0f;
        btnAddParam.Click += (object s, RoutedEventArgs e) => {
            string pName = (self._smNewParamBox != null && self._smNewParamBox.Text != null) ? self._smNewParamBox.Text.Trim() : "";
            if (pName.Length == 0) {
                pName = "Param_" + EditorMath.IntToStr(self._smParamNames.Length + 1);
            }
            int kVal = 0;
            if (self._smNewParamKind == 1) { kVal = self._motionAnim2dActive ? 1 : 0; }
            else if (self._smNewParamKind == 2) { kVal = self._motionAnim2dActive ? 2 : 1; }
            else if (self._smNewParamKind == 3) { kVal = self._motionAnim2dActive ? 3 : 2; }
            string enc = self.EncodePayloadPair("textPayload", pName)
                + self.EncodePayloadPair("extra.name", pName)
                + self.EncodePayloadPair("extra.kind", EditorMath.IntToStr(kVal));
            self.DispatchCommand("motion_add_input", enc);
            if (self._smNewParamBox != null) { self._smNewParamBox.Text = ""; }
        };
        UIElement.SetGridColumn(btnAddParam, 2);

        addParamRow.AddChild(this._smNewParamBox);
        addParamRow.AddChild(this._smNewParamKindBtn);
        addParamRow.AddChild(btnAddParam);

        hdrStack.AddChild(topRow);
        hdrStack.AddChild(addParamRow);
        hdrBorder.Child = hdrStack;

        var paramScroll = new ScrollViewer();
        paramScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        paramScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        paramScroll.Padding = new Thickness(8.0f, 6.0f, 8.0f, 6.0f);
        UIElement.SetGridRow(paramScroll, 1);

        this._smStageParamsList = new StackPanel();
        this._smStageParamsList.Orientation = Orientation.Vertical;
        this._smStageParamsList.Spacing = 6.0f;
        paramScroll.Content = this._smStageParamsList;

        grid.AddChild(hdrBorder);
        grid.AddChild(paramScroll);
        host.Child = grid;
        this._smInspectorParamsHost = host;
        return host;
    }

    internal Border BuildMotionSmInspectorHost() {
        var rightCard = new Border();
        rightCard.Name = "MotionSmInspectorHost";
        rightCard.Padding = new Thickness(8.0f);
        rightCard.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(rightCard, "Theme.BgPanel");

        var rightGrid = new Grid();
        rightGrid.SetRowDefinitions("Auto,*");
        rightGrid.RowSpacing = 6.0f;

        var rightHdr = new TextBlock(this.LocText("HdrSmInspector", "State & Transitions"));
        rightHdr.FontSize = 11.5f;
        rightHdr.FontWeight = "SemiBold";
        this.BindThemeForeground(rightHdr, "Theme.TextSecondary");
        UIElement.SetGridRow(rightHdr, 0);

        var rightScroll = new ScrollViewer();
        rightScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        rightScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(rightScroll, 1);

        this._smStageInspectorBody = new StackPanel();
        this._smStageInspectorBody.Orientation = Orientation.Vertical;
        this._smStageInspectorBody.Spacing = 6.0f;
        rightScroll.Content = this._smStageInspectorBody;

        rightGrid.AddChild(rightHdr);
        rightGrid.AddChild(rightScroll);
        rightCard.Child = rightGrid;
        this._smInspectorHost = rightCard;
        return rightCard;
    }

    internal void SyncMotionSmStageDocking(bool isSmStage) {
        if (this._animSmHost == null) { return; }
        if (isSmStage) {
            bool showBs2d = this._motionAnim2dActive && (this._anim2dCanvasKind == "blendspace2d");
            if (this._smGraphHostSlot != null) {
                this._smGraphHostSlot.Visibility = showBs2d ? Visibility.Collapsed : Visibility.Visible;
            }
            if (this._anim2dBlendSpaceHost != null) {
                this._anim2dBlendSpaceHost.Visibility = showBs2d ? Visibility.Visible : Visibility.Collapsed;
            }
            if (this._animSmAddBsBtn != null) {
                this._animSmAddBsBtn.Visibility = this._motionAnim2dActive ? Visibility.Visible : Visibility.Collapsed;
            }
            this.RefreshAnim2dV4SmButtons(this._motionAnim2dActive);
            if (this._animSmDockBtn != null) {
                this._animSmDockBtn.Visibility = this._motionAnim2dActive ? Visibility.Visible : Visibility.Collapsed;
            }
            if (this._animLeftHost != null && this.IsSameElement(this._animLeftHost.Child, this._animSmHost)) {
                this._animLeftHost.Child = null;
            }
            if (this._smGraphHostSlot != null && !this.IsSameElement(this._smGraphHostSlot.Child, this._animSmHost)) {
                this._smGraphHostSlot.Child = this._animSmHost;
            }
            if (this._lastSmStageModeSynced != "statemachine") {
                this._lastSmStageModeSynced = "statemachine";
                this._mSmShowConditionLabels = true;
                this._mSmLastFitKey = "";
                if (this._animSmCondVisBtn != null) {
                    this.StyleActionToggleButton(this._animSmCondVisBtn, this._mSmShowConditionLabels);
                }
                this.FitMotionSmGraphToViewport();
            }
            this.RebuildSmStageSidebars();
        } else {
            if (this._smGraphHostSlot != null && this.IsSameElement(this._smGraphHostSlot.Child, this._animSmHost)) {
                this._smGraphHostSlot.Child = null;
            }
            if (this._animLeftHost != null && !this.IsSameElement(this._animLeftHost.Child, this._animSmHost)) {
                this._animLeftHost.Child = this._animSmHost;
            }
            if (this._lastSmStageModeSynced == "statemachine") {
                this._lastSmStageModeSynced = this._motionStageMode;
                this._mSmLastFitKey = "";
            }
        }
        if (this.MotionSmGraph != null) {
            this.MotionSmGraph.InvalidateGraph();
        }
        if (this.MotionSmOverlayCanvas != null) {
            this.MotionSmOverlayCanvas.InvalidateDraw();
        }
    }

    internal void FitMotionSmGraphToViewport() {
        if (this.MotionSmGraph == null || this._mSmNodeIds == null || this._mSmNodeIds.Length == 0) { return; }
        float minX = this._mSmNodeXs[0];
        float maxX = this._mSmNodeXs[0] + 126.0f;
        float minY = this._mSmNodeYs[0];
        float maxY = this._mSmNodeYs[0] + 54.0f;
        for (int i = 1; i < this._mSmNodeIds.Length; i += 1) {
            if (this._mSmNodeXs[i] < minX) { minX = this._mSmNodeXs[i]; }
            if (this._mSmNodeXs[i] + 126.0f > maxX) { maxX = this._mSmNodeXs[i] + 126.0f; }
            if (this._mSmNodeYs[i] < minY) { minY = this._mSmNodeYs[i]; }
            if (this._mSmNodeYs[i] + 54.0f > maxY) { maxY = this._mSmNodeYs[i] + 54.0f; }
        }
        bool isSmStage = (this._motionStageMode == "statemachine");
        float availW = (this.MotionSmGraph.ActualWidth > 60.0f)
            ? this.MotionSmGraph.ActualWidth
            : (isSmStage ? 640.0f : (this._animLeftW - 8.0f));
        float availH = (this.MotionSmGraph.ActualHeight > 50.0f)
            ? this.MotionSmGraph.ActualHeight
            : (isSmStage ? 400.0f : 140.0f);
        float spanX = Math.Maxf(130.0f, maxX - minX + 42.0f);
        float spanY = Math.Maxf(64.0f, maxY - minY + 32.0f);
        if (isSmStage || maxX > availW - 10.0f || minX < 8.0f) {
            float zx = (availW - 36.0f) / spanX;
            float zy = (availH - 28.0f) / spanY;
            float zFit = Math.Clampf(Math.Minf(zx, zy), 0.45f, 1.15f);
            this.MotionSmGraph.Zoom = zFit;
            this.MotionSmGraph.PanX = (availW - (maxX - minX) * zFit) * 0.5f - minX * zFit;
            this.MotionSmGraph.PanY = (availH - (maxY - minY) * zFit) * 0.5f - minY * zFit;
        }
    }

    private Grid BuildMotionSmPanel() {
        var self = this;
        var g = new Grid();
        g.SetRowDefinitions("28,*");

        var hdr = new Border();
        hdr.ClipToBounds = true;
        hdr.Padding = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        hdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(hdr, "Theme.BgSurface");
        this.BindThemeBorder(hdr, "Theme.Border");
        UIElement.SetGridRow(hdr, 0);

        var hRow = new Grid();
        hRow.SetColumnDefinitions("*,Auto");
        hRow.ColumnSpacing = 3.0f;

        this._animSmTitleText = new TextBlock();
        this._animSmTitleText.FontSize = 11.5f;
        this._animSmTitleText.FontWeight = "SemiBold";
        this._animSmTitleText.MaxWidth = 140.0f;
        this._animSmTitleText.TextTrimming = TextTrimming.CharacterEllipsis;
        this._animSmTitleText.VerticalAlignment = VerticalAlignment.Center;
        this._animSmTitleText.Text = "SM: Base";
        this.BindThemeForeground(this._animSmTitleText, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._animSmTitleText, 0);

        var hBtns = new StackPanel();
        hBtns.Orientation = Orientation.Horizontal;
        hBtns.Spacing = 2.0f;
        UIElement.SetGridColumn(hBtns, 1);

        this._animSmLayerBtn = new Button();
        this._animSmLayerBtn.Height = 22.0f;
        this._animSmLayerBtn.FontSize = 10.5f;
        this._animSmLayerBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmLayerBtn.SetContent("Layer");
        this.StyleFlatButton(this._animSmLayerBtn);
        this._animSmLayerBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_cycle_layer", "");
        };

        this._animSmAddStateBtn = new Button();
        this._animSmAddStateBtn.Height = 22.0f;
        this._animSmAddStateBtn.FontSize = 10.5f;
        this._animSmAddStateBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmAddStateBtn.SetContent(this.LocText("BtnMotionAddState", "+State"));
        this.StyleFlatButton(this._animSmAddStateBtn);
        this._animSmAddStateBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_sm_state", self.EncodePayloadPair("extra.createClip", "1"));
        };

        this._animSmAddBsBtn = new Button();
        this._animSmAddBsBtn.Height = 22.0f;
        this._animSmAddBsBtn.FontSize = 10.5f;
        this._animSmAddBsBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmAddBsBtn.Visibility = Visibility.Collapsed;
        this._animSmAddBsBtn.SetContent("+BS2D");
        this._animSmAddBsBtn.SetToolTip("Add BlendSpace2D Directional State");
        this.StyleFlatButton(this._animSmAddBsBtn);
        this._animSmAddBsBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_add_blendspace2d", self.EncodePayloadPair("textPayload", "Locomotion2D"));
        };

        this._animSmAddTransBtn = new Button();
        this._animSmAddTransBtn.Height = 22.0f;
        this._animSmAddTransBtn.FontSize = 10.5f;
        this._animSmAddTransBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmAddTransBtn.SetContent(this.LocText("BtnMotionAddTrans", "+Trans"));
        this.StyleFlatButton(this._animSmAddTransBtn);
        this._animSmAddTransBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_transition", "");
        };

        this._animSmAddCondBtn = new Button();
        this._animSmAddCondBtn.Height = 22.0f;
        this._animSmAddCondBtn.FontSize = 10.5f;
        this._animSmAddCondBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmAddCondBtn.SetContent(this.LocText("BtnMotionAddCond", "+Cond"));
        this.StyleFlatButton(this._animSmAddCondBtn);
        this._animSmAddCondBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_condition", "");
        };

        this._animSmForceBtn = new Button();
        this._animSmForceBtn.Height = 22.0f;
        this._animSmForceBtn.FontSize = 10.5f;
        this._animSmForceBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmForceBtn.SetContent(this.LocText("BtnMotionForceState", "Force"));
        this.StyleFlatButton(this._animSmForceBtn);
        this._animSmForceBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_force_state", "");
        };

        this._animSmCondVisBtn = new Button();
        this._animSmCondVisBtn.Height = 22.0f;
        this._animSmCondVisBtn.FontSize = 10.5f;
        this._animSmCondVisBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmCondVisBtn.SetContent(this.LocText("BtnMotionCondLabels", "Labels"));
        this._animSmCondVisBtn.SetToolTip(this.LocText("TipMotionSmCondLabels", "Show / Hide Transition Condition Labels"));
        this.StyleActionToggleButton(this._animSmCondVisBtn, this._mSmShowConditionLabels);
        this._animSmCondVisBtn.Click += (object s, RoutedEventArgs e) => {
            self._mSmShowConditionLabels = !self._mSmShowConditionLabels;
            self.StyleActionToggleButton(self._animSmCondVisBtn, self._mSmShowConditionLabels);
            if (self.MotionSmOverlayCanvas != null) { self.MotionSmOverlayCanvas.InvalidateDraw(); }
        };

        this._animSmDockBtn = this.MakeTinyButton("↙ Dock", "Dock State Machine back to bottom tab", "Theme.BgInput", "Theme.AccentHover", "");
        this._animSmDockBtn.Height = 22.0f;
        this._animSmDockBtn.Visibility = Visibility.Collapsed;
        this._animSmDockBtn.Click += (object s, RoutedEventArgs e) => {
            self._a2BottomTab = "tree";
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "animate"));
        };

        hBtns.AddChild(this._animSmLayerBtn);
        hBtns.AddChild(this._animSmAddStateBtn);
        hBtns.AddChild(this._animSmAddBsBtn);
        this.BuildAnim2dV4SmButtons(hBtns);
        hBtns.AddChild(this._animSmAddTransBtn);
        hBtns.AddChild(this._animSmAddCondBtn);
        hBtns.AddChild(this._animSmForceBtn);
        hBtns.AddChild(this._animSmCondVisBtn);
        hBtns.AddChild(this._animSmDockBtn);
        hRow.AddChild(this._animSmTitleText);
        hRow.AddChild(hBtns);
        hdr.Child = hRow;

        var smCanvasHost = new Grid();
        smCanvasHost.ClipToBounds = true;
        UIElement.SetGridRow(smCanvasHost, 1);

        this.MotionSmGraph = new StudioMotionSmCanvas(this);
        this.MotionSmGraph.Name = "MotionSmGraph";
        this.MotionSmGraph.FlowDirection = "LeftToRight";
        this.MotionSmGraph.ClipToBounds = true;
        this.MotionSmGraph.SetToolTip(this.LocText("TipMotionSmCanvas", "Two-finger swipe / Drag RMB or MMB to Pan; Ctrl+Wheel / Pinch to Zoom"));

        this.MotionSmOverlayCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderMotionSmOverlay(dc);
        });
        this.MotionSmOverlayCanvas.IsHitTestVisible = false;
        this.MotionSmOverlayCanvas.FlowDirection = "LeftToRight";
        this.MotionSmOverlayCanvas.ClipToBounds = true;

        smCanvasHost.AddChild(this.MotionSmGraph);
        smCanvasHost.AddChild(this.MotionSmOverlayCanvas);

        g.AddChild(hdr);
        g.AddChild(smCanvasHost);
        return g;
    }

    // -------------------------------------------------------------------------
    // Host* Receivers for SM Graph & Full-Stage Sidebars
    // -------------------------------------------------------------------------
    public void HostClearMotionSmParams() {
        this._smParamIndices = new int[0];
        this._smParamNames = new string[0];
        this._smParamKinds = new string[0];
        this._smParamVals = new float[0];
        this._smParamDefaults = new float[0];
    }

    public void HostAddMotionSmParam(int index, string name, string kindTag, float curVal, float defaultVal) {
        this._smParamIndices.Push(index);
        this._smParamNames.Push(name == null ? "Param" : name);
        this._smParamKinds.Push(kindTag == null ? "Float" : kindTag);
        this._smParamVals.Push(curVal);
        this._smParamDefaults.Push(defaultVal);
    }

    public void HostCommitMotionSmParams() {
        if (this._motionStageMode == "statemachine") {
            this.RebuildSmStageSidebars();
        }
        this.RebuildAnim2dTreeDockUi();
        this.RebuildAnim2dTreeBottomStrip();
    }

    public void HostClearMotionSmSelectedTransitions() {
        this._smTransGlobalIdx = new int[0];
        this._smTransToName = new string[0];
        this._smTransDur = new float[0];
        this._smTransHasExit = new bool[0];
        this._smTransExitTime = new float[0];
        this._smTransCanInterrupt = new bool[0];
        this._smCondTransIdx = new int[0];
        this._smCondGlobalIdx = new int[0];
        this._smCondLocalIdx = new int[0];
        this._smCondInputIdx = new int[0];
        this._smCondInputName = new string[0];
        this._smCondOp = new int[0];
        this._smCondOpSym = new string[0];
        this._smCondThresh = new float[0];
    }

    public void HostAddMotionSmSelectedTransition(int trGlobalIdx, string toStateName, float durSec, bool hasExitTime, float exitNorm, bool canInterrupt) {
        this._smTransGlobalIdx.Push(trGlobalIdx);
        this._smTransToName.Push(toStateName == null ? "State" : toStateName);
        this._smTransDur.Push(durSec);
        this._smTransHasExit.Push(hasExitTime);
        this._smTransExitTime.Push(exitNorm);
        this._smTransCanInterrupt.Push(canInterrupt);
    }

    public void HostAddMotionSmTransitionCondition(int trGlobalIdx, int condGlobalIdx, int condLocalIdx, int inputIdx, string inputName, int op, string opSym, float thresh) {
        this._smCondTransIdx.Push(trGlobalIdx);
        this._smCondGlobalIdx.Push(condGlobalIdx);
        this._smCondLocalIdx.Push(condLocalIdx);
        this._smCondInputIdx.Push(inputIdx);
        this._smCondInputName.Push(inputName == null ? "Param" : inputName);
        this._smCondOp.Push(op);
        this._smCondOpSym.Push(opSym == null ? ">" : opSym);
        this._smCondThresh.Push(thresh);
    }

    public void HostSetMotionSmSelectedMeta(string stateId, string title, string clipName, bool isEntry) {
        this._mSmSelectedStateId = stateId == null ? "" : stateId;
        this._mSmSelectedTitle = title == null ? "" : title;
        this._mSmSelectedClip = clipName == null ? "" : clipName;
        this._mSmSelectedIsEntry = isEntry;
        if (this._motionStageMode == "statemachine") {
            this.RebuildSmStageSidebars();
        }
    }

    public void HostSetMotionSmSelectedExtra(int stateKind, int clipIndex, string blendSummary) {
        this._mSmSelectedKind = stateKind;
        this._mSmSelectedClipIndex = clipIndex;
        this._mSmSelectedBlendSummary = blendSummary == null ? "" : blendSummary;
        if (this._motionStageMode == "statemachine") {
            this.RebuildSmStageSidebars();
        }
    }

    internal void RebuildSmStageSidebars() {
        var self = this;
        if (this._smStageParamHeader != null) {
            this._smStageParamHeader.Text = this.LocText("HdrSmParameters", "Parameters (Live Test)");
        }
        if (this._smStageParamsList != null) {
            this.ClearPanelChildrenSafely(this._smStageParamsList);
            if (this._smParamNames == null || this._smParamNames.Length == 0) {
                var emptyLbl = new TextBlock(this.LocText("LblSmNoParams", "No parameters defined yet."));
                emptyLbl.FontSize = 11.0f;
                emptyLbl.TextWrapping = TextWrapping.Wrap;
                this.BindThemeForeground(emptyLbl, "Theme.TextMuted");
                this._smStageParamsList.AddChild(emptyLbl);
            } else {
                for (int i = 0; i < this._smParamNames.Length; i += 1) {
                    int pIdx = this._smParamIndices[i];
                    string pName = this._smParamNames[i];
                    string pKind = this._smParamKinds[i];
                    float pVal = this._smParamVals[i];

                    var card = new Border();
                    card.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
                    card.CornerRadius = new CornerRadius(4.0f);
                    card.BorderThickness = new Thickness(1.0f);
                    this.BindThemeBackground(card, "Theme.BgCard");
                    this.BindThemeBorder(card, "Theme.Border");

                    var row = new Grid();
                    row.SetColumnDefinitions("*,Auto");
                    row.ColumnSpacing = 6.0f;

                    var leftStack = new StackPanel();
                    leftStack.Orientation = Orientation.Vertical;
                    leftStack.Spacing = 1.0f;
                    var nm = new TextBlock(pName);
                    nm.FontSize = 11.5f;
                    nm.FontWeight = "SemiBold";
                    nm.TextTrimming = TextTrimming.CharacterEllipsis;
                    this.BindThemeForeground(nm, "Theme.TextPrimary");
                    var kd = new TextBlock(pKind);
                    kd.FontSize = 9.5f;
                    this.BindThemeForeground(kd, "Theme.TextMuted");
                    leftStack.AddChild(nm);
                    leftStack.AddChild(kd);
                    UIElement.SetGridColumn(leftStack, 0);
                    row.AddChild(leftStack);

                    if (pKind == "Trigger") {
                        var fireBtn = this.MakeTinyButton("⚡", "Fire Trigger", "Theme.Accent", "Theme.TextOnAccent", "");
                        fireBtn.MinWidth = 32.0f;
                        fireBtn.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("propPath", "MotionInput/" + EditorMath.IntToStr(pIdx))
                                       + self.EncodePayloadPair("valueKind", "bool")
                                       + self.EncodePayloadPair("boolVal", "1")
                                       + self.EncodePayloadPair("extra.hasBoolVal", "1");
                            self.DispatchCommand("commit_prop", enc);
                        };
                        var rmBtn = this.MakeTinyButton("×", "Remove Parameter", "Theme.BgInput", "Theme.Danger", "");
                        rmBtn.Width = 18.0f;
                        rmBtn.Click += (object s, RoutedEventArgs e) => {
                            self.DispatchCommand("motion_remove_input", self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(pIdx)));
                        };
                        var pCtrl = new StackPanel();
                        pCtrl.Orientation = Orientation.Horizontal;
                        pCtrl.Spacing = 3.0f;
                        pCtrl.AddChild(fireBtn);
                        pCtrl.AddChild(rmBtn);
                        UIElement.SetGridColumn(pCtrl, 1);
                        row.AddChild(pCtrl);
                    } else if (pKind == "Bool") {
                        bool isOn = (pVal > 0.5f);
                        var boolBtn = this.MakeTinyButton(isOn ? "ON" : "OFF", "Toggle Bool Parameter", isOn ? "Theme.Success" : "Theme.BgInput", isOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", "");
                        boolBtn.MinWidth = 36.0f;
                        bool nextOn = !isOn;
                        boolBtn.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("propPath", "MotionInput/" + EditorMath.IntToStr(pIdx))
                                       + self.EncodePayloadPair("valueKind", "bool")
                                       + self.EncodePayloadPair("boolVal", nextOn ? "1" : "0")
                                       + self.EncodePayloadPair("extra.hasBoolVal", "1");
                            self.DispatchCommand("commit_prop", enc);
                        };
                        var rmBtn = this.MakeTinyButton("×", "Remove Parameter", "Theme.BgInput", "Theme.Danger", "");
                        rmBtn.Width = 18.0f;
                        rmBtn.Click += (object s, RoutedEventArgs e) => {
                            self.DispatchCommand("motion_remove_input", self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(pIdx)));
                        };
                        var pCtrl = new StackPanel();
                        pCtrl.Orientation = Orientation.Horizontal;
                        pCtrl.Spacing = 3.0f;
                        pCtrl.AddChild(boolBtn);
                        pCtrl.AddChild(rmBtn);
                        UIElement.SetGridColumn(pCtrl, 1);
                        row.AddChild(pCtrl);
                    } else {
                        var pCtrl = new StackPanel();
                        pCtrl.Orientation = Orientation.Horizontal;
                        pCtrl.Spacing = 2.0f;
                        float stepDelta = (pKind == "Int") ? 1.0f : 0.5f;
                        var minusBtn = this.MakeTinyButton("-", "Decrease Value", "Theme.BgInput", "Theme.TextSecondary", "");
                        minusBtn.Width = 16.0f;
                        minusBtn.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("propPath", "MotionInput/" + EditorMath.IntToStr(pIdx))
                                       + self.EncodePayloadPair("valueKind", "float")
                                       + self.EncodePayloadPair("floatVal", self.FloatToStr(pVal - stepDelta));
                            self.DispatchCommand("commit_prop", enc);
                        };
                        var numBox = new TextBox();
                        this.StyleStudioTextBox(numBox);
                        numBox.Width = 44.0f;
                        numBox.Height = 22.0f;
                        numBox.FontSize = 10.5f;
                        numBox.Text = this.FormatFixed2(pVal);
                        TextBox capBox = numBox;
                        numBox.KeyDown += (object s, KeyEventArgs ke) => {
                            if (ke.Key == KeyCode.Enter) {
                                float nv = ParseUtil.ParseFloat(capBox.Text, pVal);
                                string enc = self.EncodePayloadPair("propPath", "MotionInput/" + EditorMath.IntToStr(pIdx))
                                           + self.EncodePayloadPair("valueKind", "float")
                                           + self.EncodePayloadPair("floatVal", self.FloatToStr(nv));
                                self.DispatchCommand("commit_prop", enc);
                                ke.Handled = true;
                            }
                        };
                        var plusBtn = this.MakeTinyButton("+", "Increase Value", "Theme.BgInput", "Theme.TextSecondary", "");
                        plusBtn.Width = 16.0f;
                        plusBtn.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("propPath", "MotionInput/" + EditorMath.IntToStr(pIdx))
                                       + self.EncodePayloadPair("valueKind", "float")
                                       + self.EncodePayloadPair("floatVal", self.FloatToStr(pVal + stepDelta));
                            self.DispatchCommand("commit_prop", enc);
                        };
                        var rmBtn = this.MakeTinyButton("×", "Remove Parameter", "Theme.BgInput", "Theme.Danger", "");
                        rmBtn.Width = 16.0f;
                        rmBtn.Click += (object s, RoutedEventArgs e) => {
                            self.DispatchCommand("motion_remove_input", self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(pIdx)));
                        };
                        pCtrl.AddChild(minusBtn);
                        pCtrl.AddChild(numBox);
                        pCtrl.AddChild(plusBtn);
                        pCtrl.AddChild(rmBtn);
                        UIElement.SetGridColumn(pCtrl, 1);
                        row.AddChild(pCtrl);
                    }

                    card.Child = row;
                    this._smStageParamsList.AddChild(card);
                }
            }
        }

        if (this._smStageInspectorBody != null) {
            this.ClearPanelChildrenSafely(this._smStageInspectorBody);
            if (this._motionAnim2dActive && this._anim2dCanvasKind == "blendspace2d" && this._bs2dStateIdx >= 0) {
                this.BuildBlendSpace2DInspectorBody();
                return;
            }
            if (this._mSmSelectedStateId == null || this._mSmSelectedStateId.Length == 0) {
                var hint = new TextBlock(this.LocText("LblSmSelectHint", "Click a state node to inspect its clip & transitions, or drag from Out to In to connect states."));
                hint.FontSize = 11.0f;
                hint.TextWrapping = TextWrapping.Wrap;
                this.BindThemeForeground(hint, "Theme.TextMuted");
                this._smStageInspectorBody.AddChild(hint);
            } else {
                var stCard = new Border();
                stCard.Padding = new Thickness(8.0f);
                stCard.CornerRadius = new CornerRadius(4.0f);
                stCard.BorderThickness = new Thickness(1.0f);
                this.BindThemeBackground(stCard, "Theme.BgCard");
                this.BindThemeBorder(stCard, "Theme.Border");

                var col = new StackPanel();
                col.Orientation = Orientation.Vertical;
                col.Spacing = 6.0f;

                string stTitle = this._mSmSelectedTitle.Length > 0 ? this._mSmSelectedTitle : this._mSmSelectedStateId;
                var ttl = new TextBlock(stTitle + (this._mSmSelectedIsEntry ? "  [Entry]" : ""));
                ttl.FontSize = 12.5f;
                ttl.FontWeight = "Bold";
                this.BindThemeForeground(ttl, "Theme.TextPrimary");
                col.AddChild(ttl);

                if ((this._mSmSelectedKind == 4 || this._mSmSelectedKind == 6) && this._motionAnim2dActive) {
                    bool is1D = (this._mSmSelectedKind == 6);
                    var blLbl = new TextBlock((is1D ? "BlendSpace1D: " : "BlendSpace2D: ") + (this._mSmSelectedBlendSummary.Length > 0 ? this._mSmSelectedBlendSummary : "<Empty>"));
                    blLbl.FontSize = 11.0f;
                    blLbl.TextWrapping = TextWrapping.Wrap;
                    this.BindThemeForeground(blLbl, "Theme.TextSecondary");
                    col.AddChild(blLbl);

                    var openBsBtn = this.MakeTinyButton(is1D ? "Open BlendSpace1D ↗" : "Open BlendSpace2D ↗", "Edit BlendSpace Axis & Sample Clips", "Theme.Accent", "Theme.TextOnAccent", "");
                    openBsBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
                    openBsBtn.Height = 24.0f;
                    openBsBtn.Click += (object s, RoutedEventArgs e) => {
                        int stIdx = self.ParseSmStateLocalIndex(self._mSmSelectedStateId);
                        if (stIdx >= 0) {
                            string enc = self.EncodePayloadPair("textPayload", "blendspace2d")
                                       + self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._anim2dNavActiveLayer))
                                       + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(stIdx));
                            self.DispatchCommand("anim2d_select_nav_item", enc);
                        }
                    };
                    col.AddChild(openBsBtn);
                } else if (this._mSmSelectedKind == 7 && this._motionAnim2dActive) {
                    var subLbl = new TextBlock("Sub-StateMachine Container");
                    subLbl.FontSize = 11.0f;
                    this.BindThemeForeground(subLbl, "Theme.Info");
                    col.AddChild(subLbl);

                    string capSubTitle = stTitle;
                    var enterSubBtn = this.MakeTinyButton("Enter SubStateMachine ↗", "Drill into nested SubStateMachine graph", "Theme.Accent", "Theme.TextOnAccent", "");
                    enterSubBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
                    enterSubBtn.Height = 24.0f;
                    enterSubBtn.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("anim2d_enter_subsm", self.EncodePayloadPair("textPayload", capSubTitle));
                    };
                    col.AddChild(enterSubBtn);
                } else if (this._mSmSelectedKind >= 4) {
                    var blLbl = new TextBlock("Blend1D: " + (this._mSmSelectedBlendSummary.Length > 0 ? this._mSmSelectedBlendSummary : "<Empty>"));
                    blLbl.FontSize = 11.0f;
                    blLbl.TextWrapping = TextWrapping.Wrap;
                    this.BindThemeForeground(blLbl, "Theme.TextSecondary");
                    col.AddChild(blLbl);
                } else if (this._mSmSelectedKind == 3) {
                    var clipRow = new Grid();
                    clipRow.SetColumnDefinitions("Auto,*");
                    clipRow.ColumnSpacing = 6.0f;

                    var clipTag = new TextBlock(this.LocText("LblClip", "Clip") + ":");
                    clipTag.FontSize = 11.0f;
                    clipTag.VerticalAlignment = VerticalAlignment.Center;
                    this.BindThemeForeground(clipTag, "Theme.TextSecondary");
                    UIElement.SetGridColumn(clipTag, 0);

                    string curClipLabel = this.FormatClipDisplayLabel(this._mSmSelectedClipIndex, this._mSmSelectedClip.Length > 0 ? this._mSmSelectedClip : "<None>");
                    var clipDropBtn = this.MakeDropdownButton(curClipLabel, "Select Clip for State", "Theme.BgInput", "Theme.TextPrimary");
                    clipDropBtn.Height = 22.0f;
                    clipDropBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
                    this._smStateClipDropdownBtn = clipDropBtn;

                    var clipPop = new Popup();
                    clipPop.PlacementTarget = clipDropBtn;
                    clipPop.Placement = "Bottom";
                    clipPop.StaysOpen = false;
                    var popBox = new Border();
                    popBox.Padding = new Thickness(4.0f);
                    this.StyleFloatingOverlaySurface(popBox, 6.0f);
                    var popScroll = new ScrollViewer();
                    popScroll.MaxHeight = 260.0f;
                    popScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
                    popScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
                    var popList = new StackPanel();
                    popList.Orientation = Orientation.Vertical;
                    popList.Spacing = 2.0f;
                    popScroll.Content = popList;
                    popBox.Child = popScroll;
                    clipPop.Child = popBox;
                    this._smStateClipPopup = clipPop;
                    this._smStateClipPopupList = popList;

                    clipDropBtn.Click += (object s, RoutedEventArgs e) => {
                        if (self._smStateClipPopup != null && self._smStateClipPopupList != null) {
                            self.BuildGroupedClipPopupContent(self._smStateClipPopupList, self._smStateClipPopup, false, true, self._mSmSelectedClipIndex, true);
                            self._smStateClipPopup.IsOpen = !self._smStateClipPopup.IsOpen;
                        }
                    };
                    UIElement.SetGridColumn(clipDropBtn, 1);
                    clipRow.AddChild(clipTag);
                    clipRow.AddChild(clipDropBtn);
                    col.AddChild(clipRow);
                }

                if (this._mSmSelectedClip.Length > 0) {
                    var editBtn = this.MakeTinyButton(this.LocText("BtnSmEditClip", "Edit Clip in Animate ↗"), "Switch to Animate View on this Clip", "Theme.Accent", "Theme.TextOnAccent", "");
                    editBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
                    editBtn.Height = 24.0f;
                    editBtn.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "animate"));
                    };
                    col.AddChild(editBtn);
                }

                var btnRow = new StackPanel();
                btnRow.Orientation = Orientation.Horizontal;
                btnRow.Spacing = 4.0f;
                var forceBtn = this.MakeTinyButton(this.LocText("BtnMotionForceState", "Force"), "Force Preview State", "Theme.BgInput", "Theme.Success", "motion_force_state");
                btnRow.AddChild(forceBtn);
                if (this._mSmSelectedKind >= 3) {
                    var entryBtn = this.MakeTinyButton(this.LocText("BtnSmSetEntry", "Set Entry"), "Set as Entry State", "Theme.BgInput", "Theme.Warning", "");
                    entryBtn.Click += (object s, RoutedEventArgs e) => {
                        string enc = self.EncodePayloadPair("propPath", "MotionState/IsEntry")
                                   + self.EncodePayloadPair("valueKind", "bool")
                                   + self.EncodePayloadPair("boolVal", "1")
                                   + self.EncodePayloadPair("extra.hasBoolVal", "1");
                        self.DispatchCommand("commit_prop", enc);
                    };
                    var delStBtn = this.MakeTinyButton("×", "Delete State", "Theme.BgInput", "Theme.Danger", "motion_remove_sm_state");
                    btnRow.AddChild(entryBtn);
                    btnRow.AddChild(delStBtn);
                }
                col.AddChild(btnRow);

                stCard.Child = col;
                this._smStageInspectorBody.AddChild(stCard);

                // Outgoing Transitions + Inline Condition Editor
                var trHdrRow = new Grid();
                trHdrRow.SetColumnDefinitions("*,Auto");
                trHdrRow.Margin = new Thickness(0.0f, 4.0f, 0.0f, 0.0f);
                var trHdrLbl = new TextBlock(this.LocText("HdrSmTransitions", "Transitions") + " (" + EditorMath.IntToStr(this._smTransGlobalIdx.Length) + ")");
                trHdrLbl.FontSize = 11.0f;
                trHdrLbl.FontWeight = "SemiBold";
                trHdrLbl.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(trHdrLbl, "Theme.TextSecondary");
                UIElement.SetGridColumn(trHdrLbl, 0);

                var addTrBtn = this.MakeTinyButton(this.LocText("BtnMotionAddTrans", "+Trans"), "Add Transition to Next State (or Drag Out->In)", "Theme.BgInput", "Theme.AccentHover", "motion_add_transition");
                UIElement.SetGridColumn(addTrBtn, 1);
                trHdrRow.AddChild(trHdrLbl);
                trHdrRow.AddChild(addTrBtn);
                this._smStageInspectorBody.AddChild(trHdrRow);

                for (int ti = 0; ti < this._smTransGlobalIdx.Length; ti += 1) {
                    int trIdx = this._smTransGlobalIdx[ti];
                    string toName = this._smTransToName[ti];
                    float blendDur = this._smTransDur[ti];
                    bool hasExit = this._smTransHasExit[ti];
                    float exitNorm = this._smTransExitTime[ti];

                    var trCard = new Border();
                    trCard.Padding = new Thickness(7.0f, 5.0f, 7.0f, 5.0f);
                    trCard.CornerRadius = new CornerRadius(4.0f);
                    trCard.BorderThickness = new Thickness(1.0f);
                    this.BindThemeBackground(trCard, "Theme.BgCard");
                    this.BindThemeBorder(trCard, "Theme.Border");

                    var trCol = new StackPanel();
                    trCol.Orientation = Orientation.Vertical;
                    trCol.Spacing = 4.0f;

                    var trTop = new Grid();
                    trTop.SetColumnDefinitions("*,Auto");
                    var toLbl = new TextBlock("→ " + toName);
                    toLbl.FontSize = 11.5f;
                    toLbl.FontWeight = "SemiBold";
                    toLbl.VerticalAlignment = VerticalAlignment.Center;
                    this.BindThemeForeground(toLbl, "Theme.TextPrimary");
                    UIElement.SetGridColumn(toLbl, 0);

                    var rmTrBtn = this.MakeTinyButton("×", "Delete Transition", "Theme.BgInput", "Theme.Danger", "");
                    rmTrBtn.Width = 18.0f;
                    rmTrBtn.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("motion_remove_transition", self.EncodePayloadPair("extra.transitionGlobalIndex", EditorMath.IntToStr(trIdx)));
                    };
                    UIElement.SetGridColumn(rmTrBtn, 1);
                    trTop.AddChild(toLbl);
                    trTop.AddChild(rmTrBtn);
                    trCol.AddChild(trTop);

                    // Timing & Exit Row
                    var tmRow = new StackPanel();
                    tmRow.Orientation = Orientation.Horizontal;
                    tmRow.Spacing = 4.0f;

                    var blendLbl = new TextBlock("Blend:");
                    blendLbl.FontSize = 10.0f;
                    blendLbl.VerticalAlignment = VerticalAlignment.Center;
                    this.BindThemeForeground(blendLbl, "Theme.TextMuted");
                    var blendBox = new TextBox();
                    this.StyleStudioTextBox(blendBox);
                    blendBox.Width = 42.0f;
                    blendBox.Height = 20.0f;
                    blendBox.FontSize = 10.0f;
                    blendBox.Text = this.FormatFixed2(blendDur);
                    TextBox capBlend = blendBox;
                    blendBox.KeyDown += (object s, KeyEventArgs ke) => {
                        if (ke.Key == KeyCode.Enter) {
                            float nv = ParseUtil.ParseFloat(capBlend.Text, blendDur);
                            string enc = self.EncodePayloadPair("propPath", "MotionTransition/" + EditorMath.IntToStr(trIdx) + "/Duration")
                                       + self.EncodePayloadPair("valueKind", "float")
                                       + self.EncodePayloadPair("floatVal", self.FloatToStr(nv));
                            self.DispatchCommand("commit_prop", enc);
                            ke.Handled = true;
                        }
                    };

                    var exitToggle = this.MakeTinyButton(hasExit ? "Exit:ON" : "Exit:OFF", "Toggle Has Exit Time", hasExit ? "Theme.AccentSubtle" : "Theme.BgInput", hasExit ? "Theme.AccentHover" : "Theme.TextSecondary", "");
                    bool nextExit = !hasExit;
                    exitToggle.Click += (object s, RoutedEventArgs e) => {
                        string enc = self.EncodePayloadPair("propPath", "MotionTransition/" + EditorMath.IntToStr(trIdx) + "/HasExitTime")
                                   + self.EncodePayloadPair("valueKind", "bool")
                                   + self.EncodePayloadPair("boolVal", nextExit ? "1" : "0")
                                   + self.EncodePayloadPair("extra.hasBoolVal", "1");
                        self.DispatchCommand("commit_prop", enc);
                    };

                    var exitBox = new TextBox();
                    this.StyleStudioTextBox(exitBox);
                    exitBox.Width = 38.0f;
                    exitBox.Height = 20.0f;
                    exitBox.FontSize = 10.0f;
                    exitBox.Text = this.FormatFixed2(exitNorm);
                    TextBox capExit = exitBox;
                    exitBox.KeyDown += (object s, KeyEventArgs ke) => {
                        if (ke.Key == KeyCode.Enter) {
                            float nv = Math.Clampf(ParseUtil.ParseFloat(capExit.Text, exitNorm), 0.0f, 10.0f);
                            string enc = self.EncodePayloadPair("propPath", "MotionTransition/" + EditorMath.IntToStr(trIdx) + "/ExitTime")
                                       + self.EncodePayloadPair("valueKind", "float")
                                       + self.EncodePayloadPair("floatVal", self.FloatToStr(nv));
                            self.DispatchCommand("commit_prop", enc);
                            ke.Handled = true;
                        }
                    };

                    tmRow.AddChild(blendLbl);
                    tmRow.AddChild(blendBox);
                    tmRow.AddChild(exitToggle);
                    tmRow.AddChild(exitBox);
                    trCol.AddChild(tmRow);

                    if (this._motionAnim2dActive) {
                        var v4TrRow = new StackPanel();
                        v4TrRow.Orientation = Orientation.Horizontal;
                        v4TrRow.Spacing = 4.0f;
                        var prioBtn = this.MakeTinyButton("Prio+10", "Boost Transition Priority (v5)", "Theme.BgInput", "Theme.Warning", "");
                        prioBtn.Height = 19.0f;
                        prioBtn.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("extra.transitionIndex", EditorMath.IntToStr(trIdx))
                                       + self.EncodePayloadPair("extra.fadeSec", self.FloatToStr(blendDur))
                                       + self.EncodePayloadPair("extra.priority", "10")
                                       + self.EncodePayloadPair("extra.interruptSource", "3")
                                       + self.EncodePayloadPair("extra.hasExitTime", hasExit ? "1" : "0")
                                       + self.EncodePayloadPair("extra.exitTime", self.FloatToStr(exitNorm));
                            self.DispatchCommand("anim2d_patch_transition_v4", enc);
                        };
                        var winBtn = this.MakeTinyButton("+Win(Cancel)", "Add Combat Cancel Window Condition", "Theme.BgInput", "Theme.Info", "");
                        winBtn.Height = 19.0f;
                        winBtn.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("extra.transitionIndex", EditorMath.IntToStr(trIdx))
                                       + self.EncodePayloadPair("extra.windowKind", "Cancel")
                                       + self.EncodePayloadPair("extra.tag", "");
                            self.DispatchCommand("anim2d_add_window_cond", enc);
                        };
                        v4TrRow.AddChild(prioBtn);
                        v4TrRow.AddChild(winBtn);
                        trCol.AddChild(v4TrRow);
                    }

                    // Conditions for this Transition
                    for (int ci = 0; ci < this._smCondTransIdx.Length; ci += 1) {
                        if (this._smCondTransIdx[ci] != trIdx) { continue; }
                        int condGlob = this._smCondGlobalIdx[ci];
                        int condLoc = this._smCondLocalIdx[ci];
                        int cInIdx = this._smCondInputIdx[ci];
                        string cInName = this._smCondInputName[ci];
                        int cOp = this._smCondOp[ci];
                        string cSym = this._smCondOpSym[ci];
                        float cTh = this._smCondThresh[ci];

                        var condRow = new Grid();
                        condRow.SetColumnDefinitions("*,Auto,42,Auto");
                        condRow.ColumnSpacing = 3.0f;

                        var inCycleBtn = this.MakeTinyButton(cInName, "Click to cycle Parameter", "Theme.BgInput", "Theme.TextPrimary", "");
                        inCycleBtn.Click += (object s, RoutedEventArgs e) => {
                            if (self._smParamIndices.Length > 0) {
                                int nextPos = 0;
                                for (int pi = 0; pi < self._smParamIndices.Length; pi += 1) {
                                    if (self._smParamIndices[pi] == cInIdx) { nextPos = (pi + 1) % self._smParamIndices.Length; break; }
                                }
                                int nextIn = self._smParamIndices[nextPos];
                                string enc = self.EncodePayloadPair("propPath", "MotionCondition/" + EditorMath.IntToStr(condGlob) + "/Input")
                                           + self.EncodePayloadPair("valueKind", "int")
                                           + self.EncodePayloadPair("intVal", EditorMath.IntToStr(nextIn));
                                self.DispatchCommand("commit_prop", enc);
                            }
                        };
                        UIElement.SetGridColumn(inCycleBtn, 0);

                        var opCycleBtn = this.MakeTinyButton(cSym, "Click to cycle Operator", "Theme.BgInput", "Theme.AccentHover", "");
                        opCycleBtn.MinWidth = 24.0f;
                        opCycleBtn.Click += (object s, RoutedEventArgs e) => {
                            int nextOp = (cOp + 1) % 7;
                            string enc = self.EncodePayloadPair("propPath", "MotionCondition/" + EditorMath.IntToStr(condGlob) + "/Op")
                                       + self.EncodePayloadPair("valueKind", "int")
                                       + self.EncodePayloadPair("intVal", EditorMath.IntToStr(nextOp));
                            self.DispatchCommand("commit_prop", enc);
                        };
                        UIElement.SetGridColumn(opCycleBtn, 1);

                        var thBox = new TextBox();
                        this.StyleStudioTextBox(thBox);
                        thBox.Width = 42.0f;
                        thBox.Height = 20.0f;
                        thBox.FontSize = 10.0f;
                        thBox.Text = this.FormatFixed2(cTh);
                        TextBox capTh = thBox;
                        thBox.KeyDown += (object s, KeyEventArgs ke) => {
                            if (ke.Key == KeyCode.Enter) {
                                float nv = ParseUtil.ParseFloat(capTh.Text, cTh);
                                string enc = self.EncodePayloadPair("propPath", "MotionCondition/" + EditorMath.IntToStr(condGlob) + "/Threshold")
                                           + self.EncodePayloadPair("valueKind", "float")
                                           + self.EncodePayloadPair("floatVal", self.FloatToStr(nv));
                                self.DispatchCommand("commit_prop", enc);
                                ke.Handled = true;
                            }
                        };
                        UIElement.SetGridColumn(thBox, 2);

                        var rmCondBtn = this.MakeTinyButton("×", "Remove Condition", "Theme.BgInput", "Theme.Danger", "");
                        rmCondBtn.Width = 18.0f;
                        rmCondBtn.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("extra.transitionGlobalIndex", EditorMath.IntToStr(trIdx))
                                       + self.EncodePayloadPair("extra.condLocalIndex", EditorMath.IntToStr(condLoc));
                            self.DispatchCommand("motion_remove_condition", enc);
                        };
                        UIElement.SetGridColumn(rmCondBtn, 3);

                        condRow.AddChild(inCycleBtn);
                        condRow.AddChild(opCycleBtn);
                        condRow.AddChild(thBox);
                        condRow.AddChild(rmCondBtn);
                        trCol.AddChild(condRow);
                    }

                    var addCondBtn = this.MakeTinyButton("+ Cond", "Add Transition Condition", "Theme.BgInput", "Theme.Info", "");
                    addCondBtn.HorizontalAlignment = HorizontalAlignment.Left;
                    addCondBtn.Click += (object s, RoutedEventArgs e) => {
                        int firstIn = self._smParamIndices.Length > 0 ? self._smParamIndices[0] : 0;
                        bool isTrig = (self._smParamKinds.Length > 0 && self._smParamKinds[0] == "Trigger");
                        string enc = self.EncodePayloadPair("extra.transitionGlobalIndex", EditorMath.IntToStr(trIdx))
                                   + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(firstIn))
                                   + self.EncodePayloadPair("extra.op", isTrig ? "6" : "5")
                                   + self.EncodePayloadPair("extra.threshold", isTrig ? "0" : "0.5");
                        self.DispatchCommand("motion_add_condition", enc);
                    };
                    trCol.AddChild(addCondBtn);

                    trCard.Child = trCol;
                    this._smStageInspectorBody.AddChild(trCard);
                }
            }
        }
    }

    public void HostClearMotionSmGraph(string smName, string layerName) {
        this._animSmName = (smName != null && smName.Length > 0) ? smName : "StateMachine";
        this._animSmLayerName = (layerName != null && layerName.Length > 0) ? layerName : "Base";
        this._mSmNodeIds = new string[0];
        this._mSmNodeTitles = new string[0];
        this._mSmNodeXs = new float[0];
        this._mSmNodeYs = new float[0];
        this._mSmNodeInitial = new bool[0];
        this._mSmNodeActive = new bool[0];
        this._mSmNodeCats = new string[0];
        this._mSmLinkFroms = new string[0];
        this._mSmLinkTos = new string[0];
        this._mSmLinkHot = new bool[0];
        this._mSmLinkLabels = new string[0];
    }

    public void HostAddMotionSmNode(string nodeId, string title, float x, float y, bool isInitial, bool isActive, string category) {
        this._mSmNodeIds.Push(nodeId == null ? "" : nodeId);
        this._mSmNodeTitles.Push(title == null ? "State" : title);
        this._mSmNodeXs.Push(x);
        this._mSmNodeYs.Push(y);
        this._mSmNodeInitial.Push(isInitial);
        this._mSmNodeActive.Push(isActive);
        this._mSmNodeCats.Push(category == null ? "MotionState" : category);
    }

    public void HostAddMotionSmLink(string fromId, string toId, bool isHot, string label) {
        this._mSmLinkFroms.Push(fromId == null ? "" : fromId);
        this._mSmLinkTos.Push(toId == null ? "" : toId);
        this._mSmLinkHot.Push(isHot);
        this._mSmLinkLabels.Push(label == null ? "" : label);
    }

    public void HostSetMotionSmClips(string clipsPipe, int activeClipIdx) {
        this._mSmClipNames = new string[0];
        if (clipsPipe != null && clipsPipe.Length > 0) {
            string[] parts = clipsPipe.Split("|");
            for (int i = 0; i < parts.Length; i += 1) {
                if (parts[i].Length > 0) { this._mSmClipNames.Push(parts[i]); }
            }
        }
        this._mSmActiveClipIdx = activeClipIdx;
        if (this._btnAnimClipSwitch != null) {
            string cur = (activeClipIdx >= 0 && activeClipIdx < this._mSmClipNames.Length) ? this._mSmClipNames[activeClipIdx] : "Clip";
            string grp = (activeClipIdx >= 0 && activeClipIdx < this._mSmClipGroups.Length && this._mSmClipGroups[activeClipIdx].Length > 0)
                ? (this._mSmClipGroups[activeClipIdx] + "/")
                : "";
            this.SetDropdownButtonLabel(this._btnAnimClipSwitch, "Clip: " + grp + cur, "Theme.TextSecondary");
        }
    }

    public void HostSetMotionClipMeta(string groupsPipe, string fpsPipe) {
        this._mSmClipGroups = new string[0];
        this._mSmClipFps = new float[0];
        if (groupsPipe != null && groupsPipe.Length > 0) {
            string[] gparts = groupsPipe.Split("|");
            for (int i = 0; i < gparts.Length; i += 1) {
                this._mSmClipGroups.Push(gparts[i]);
            }
        }
        if (fpsPipe != null && fpsPipe.Length > 0) {
            string[] fparts = fpsPipe.Split("|");
            for (int i = 0; i < fparts.Length; i += 1) {
                float fv = ParseUtil.ParseFloat(fparts[i], 60.0f);
                this._mSmClipFps.Push(fv > 0.5f ? fv : 60.0f);
            }
        }
        if (this._btnAnimClipSwitch != null && this._mSmActiveClipIdx >= 0 && this._mSmActiveClipIdx < this._mSmClipNames.Length) {
            string cur = this._mSmClipNames[this._mSmActiveClipIdx];
            string grp = (this._mSmActiveClipIdx < this._mSmClipGroups.Length && this._mSmClipGroups[this._mSmActiveClipIdx].Length > 0)
                ? (this._mSmClipGroups[this._mSmActiveClipIdx] + "/")
                : "";
            this.SetDropdownButtonLabel(this._btnAnimClipSwitch, "Clip: " + grp + cur, "Theme.TextSecondary");
        }
    }

    public void HostSetMotionSmSelectedState(string stateId) {
        this._mSmSelectedStateId = stateId == null ? "" : stateId;
    }

    public void HostSetMotionSmActiveRuntime(string activeNodeId, string hotFromId, string hotToId) {
        string actId = activeNodeId == null ? "" : activeNodeId;
        string hFrom = hotFromId == null ? "" : hotFromId;
        string hTo = hotToId == null ? "" : hotToId;
        bool changed = false;
        for (int i = 0; i < this._mSmNodeIds.Length && i < this._mSmNodeActive.Length; i += 1) {
            bool nextAct = (actId.Length > 0 && this._mSmNodeIds[i] == actId);
            if (this._mSmNodeActive[i] != nextAct) {
                this._mSmNodeActive[i] = nextAct;
                changed = true;
            }
        }
        for (int i = 0; i < this._mSmLinkFroms.Length && i < this._mSmLinkHot.Length; i += 1) {
            bool nextHot = (hFrom.Length > 0 && this._mSmLinkFroms[i] == hFrom && this._mSmLinkTos[i] == hTo);
            if (this._mSmLinkHot[i] != nextHot) {
                this._mSmLinkHot[i] = nextHot;
                changed = true;
            }
        }
        if (changed && this.MotionSmOverlayCanvas != null) {
            this.MotionSmOverlayCanvas.InvalidateDraw();
        }
        if (changed && this._smPipStateText != null) {
            string pipLbl = "Preview";
            for (int ni = 0; ni < this._mSmNodeIds.Length && ni < this._mSmNodeActive.Length; ni += 1) {
                if (this._mSmNodeActive[ni]) { pipLbl = "Preview: " + this._mSmNodeTitles[ni]; break; }
            }
            this._smPipStateText.Text = pipLbl;
        }
    }

    public int AnimSmSelectedTransCount() {
        return this._smTransGlobalIdx.Length;
    }

    public void HostCommitMotionSmGraph() {
        if (this._animSmTitleText != null) {
            this._animSmTitleText.Text = this._animSmName + " (" + this._animSmLayerName + ")";
        }
        if (this._animSmLayerBtn != null) {
            this._animSmLayerBtn.SetContent(this._animSmLayerName);
        }
        if (this._smStageLayerBtn != null) {
            this._smStageLayerBtn.SetContent(this._animSmLayerName);
        }
        if (this._smPipStateText != null) {
            string pipLbl = "Preview";
            for (int ni = 0; ni < this._mSmNodeIds.Length && ni < this._mSmNodeActive.Length; ni += 1) {
                if (this._mSmNodeActive[ni]) { pipLbl = "Preview: " + this._mSmNodeTitles[ni]; break; }
            }
            this._smPipStateText.Text = pipLbl;
        }
        if (this.MotionSmGraph != null) {
            NodeGraphNodeData[] gNodes = new NodeGraphNodeData[this._mSmNodeIds.Length];
            for (int i = 0; i < this._mSmNodeIds.Length; i += 1) {
                var nd = new NodeGraphNodeData();
                nd.NodeId = this._mSmNodeIds[i];
                nd.Title = this._mSmNodeTitles[i];
                nd.X = this._mSmNodeXs[i];
                nd.Y = this._mSmNodeYs[i];
                nd.Width = 126.0f;
                nd.Height = 52.0f;
                bool isAny = (i < this._mSmNodeCats.Length && this._mSmNodeCats[i] == "AnyState");
                bool isBs = (i < this._mSmNodeCats.Length && this._mSmNodeCats[i] == "BlendSpace2D");
                bool isEmptySt = (i < this._mSmNodeCats.Length && this._mSmNodeCats[i] == "Empty");
                nd.AccentRgba = (nd.NodeId == this._mSmSelectedStateId)
                    ? this.ThemeRgba("Theme.Accent", 255u)
                    : (isBs ? this.ThemeRgba("Theme.Info", 255u)
                    : (isAny ? this.ThemeRgba("Theme.Purple", 255u)
                    : (isEmptySt ? this.ThemeRgba("Theme.TextMuted", 180u) : this.ThemeRgba("Theme.Border", 255u))));
                string[] ins = new string[1]; ins[0] = "In";
                string[] outs = new string[1]; outs[0] = "Out";
                nd.Inputs = ins;
                nd.Outputs = outs;
                gNodes[i] = nd;
            }
            NodeGraphLinkData[] gLinks = new NodeGraphLinkData[this._mSmLinkFroms.Length];
            for (int i = 0; i < this._mSmLinkFroms.Length; i += 1) {
                var lk = new NodeGraphLinkData();
                lk.FromNodeId = this._mSmLinkFroms[i];
                lk.FromPinIndex = 0;
                lk.ToNodeId = this._mSmLinkTos[i];
                lk.ToPinIndex = 0;
                gLinks[i] = lk;
            }
            this._mSmNodeObjects = gNodes;
            this.MotionSmGraph.SetGraph(gNodes, gLinks);
            string fitKey = this._animSmName + "|" + this._animSmLayerName + "|" + this._motionStageMode + "|" + EditorMath.IntToStr(gNodes.Length);
            if (!this._mSmDragNode && !this._mSmPanning && !this._mSmMmbPanning && gNodes.Length > 0 && this._mSmLastFitKey != fitKey) {
                this._mSmLastFitKey = fitKey;
                this.FitMotionSmGraphToViewport();
            }
            this.MotionSmGraph.InvalidateGraph();
        }
        if (this.MotionSmOverlayCanvas != null) {
            this.MotionSmOverlayCanvas.InvalidateDraw();
        }
    }

    // -------------------------------------------------------------------------
    // Motion SM Graph Pointer & Overlay Rendering
    // -------------------------------------------------------------------------
    internal void MotionSmScreenToWorld(float sx, float sy, ref float wx, ref float wy) {
        if (this.MotionSmGraph == null) { wx = sx; wy = sy; return; }
        float lx = sx;
        float ly = sy;
        if (ParseUtil.IsValidHandle(this.MotionSmGraph.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this.MotionSmGraph.__nativeHandle, sx, sy, 0);
            ly = Visual_ScreenToLocal(this.MotionSmGraph.__nativeHandle, sx, sy, 1);
        }
        float z = this.MotionSmGraph.Zoom > 0.05f ? this.MotionSmGraph.Zoom : 1.0f;
        wx = (lx - this.MotionSmGraph.PanX) / z;
        wy = (ly - this.MotionSmGraph.PanY) / z;
    }

    private int HitTestMotionSmNode(float wx, float wy) {
        for (int i = this._mSmNodeIds.Length - 1; i >= 0; i -= 1) {
            float nx = this._mSmNodeXs[i];
            float ny = this._mSmNodeYs[i];
            if (wx >= nx && wx <= nx + 126.0f && wy >= ny && wy <= ny + 52.0f) {
                return i;
            }
        }
        return -1;
    }

    public void OnMotionSmCanvasLeftDown(MouseButtonEventArgs e) {
        if (e == null || this.MotionSmGraph == null) { return; }
        this.MotionSmGraph.Focus();
        float wx = 0.0f;
        float wy = 0.0f;
        this.MotionSmScreenToWorld(e.X, e.Y, ref wx, ref wy);
        float z = this.MotionSmGraph.Zoom > 0.05f ? this.MotionSmGraph.Zoom : 1.0f;
        float portR = 12.0f / z;

        // Check Out port hit on right side of node (width=126, height=52)
        for (int i = this._mSmNodeIds.Length - 1; i >= 0; i -= 1) {
            float px = this._mSmNodeXs[i] + 126.0f;
            float py = this._mSmNodeYs[i] + 38.0f;
            float dx = wx - px;
            float dy = wy - py;
            if (dx * dx + dy * dy <= portR * portR) {
                this.MotionSmGraph.CaptureMouse();
                this._mSmWiring = true;
                this._mSmWireFromId = this._mSmNodeIds[i];
                this._mSmWireX1 = wx;
                this._mSmWireY1 = wy;
                if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
                e.Handled = true;
                return;
            }
        }

        int hit = this.HitTestMotionSmNode(wx, wy);
        if (hit >= 0) {
            if (e.ClickCount >= 2 && this._motionAnim2dActive &&
                hit < this._mSmNodeCats.Length && this._mSmNodeCats[hit] == "BlendSpace2D") {
                int stIdx = this.ParseSmStateLocalIndex(this._mSmNodeIds[hit]);
                if (stIdx >= 0) {
                    string enc = this.EncodePayloadPair("textPayload", "blendspace2d")
                               + this.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(this._anim2dNavActiveLayer))
                               + this.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(stIdx));
                    this.DispatchCommand("anim2d_select_nav_item", enc);
                    e.Handled = true;
                    return;
                }
            }
            this.MotionSmGraph.CaptureMouse();
            this._mSmDragNode = true;
            this._mSmDragNodeId = this._mSmNodeIds[hit];
            this._mSmDragOrigX = this._mSmNodeXs[hit];
            this._mSmDragOrigY = this._mSmNodeYs[hit];
            this._mSmDragOffX = wx - this._mSmNodeXs[hit];
            this._mSmDragOffY = wy - this._mSmNodeYs[hit];
            this.DispatchCommand("motion_sm_select_state", this.EncodePayloadPair("graphNodeId", this._mSmDragNodeId));
            e.Handled = true;
            return;
        }
        if (this._mSmSelectedStateId.Length > 0) {
            this._mSmSelectedStateId = "";
            this._mSmSelectedTitle = "";
            this._mSmSelectedClip = "";
            this.DispatchCommand("motion_sm_select_state", "");
            if (this._motionStageMode == "statemachine") { this.RebuildSmStageSidebars(); }
            if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
        }
        // If user clicked directly on a transition wire in empty space, focus its source state
        for (int li = 0; li < this._mSmLinkFroms.Length && li < this._mSmLinkTos.Length; li += 1) {
            float sx = 0.0f; float sy = 0.0f; float dx = 0.0f; float dy = 0.0f;
            bool fOk = false; bool tOk = false;
            for (int n = 0; n < this._mSmNodeIds.Length; n += 1) {
                if (this._mSmNodeIds[n] == this._mSmLinkFroms[li]) { sx = this._mSmNodeXs[n] + 126.0f; sy = this._mSmNodeYs[n] + 38.0f; fOk = true; }
                if (this._mSmNodeIds[n] == this._mSmLinkTos[li]) { dx = this._mSmNodeXs[n]; dy = this._mSmNodeYs[n] + 38.0f; tOk = true; }
            }
            if (fOk && tOk) {
                float vx = dx - sx;
                float vy = dy - sy;
                float len2 = vx * vx + vy * vy;
                if (len2 > 1.0f) {
                    float proj = Math.Clampf(((wx - sx) * vx + (wy - sy) * vy) / len2, 0.0f, 1.0f);
                    float px = sx + proj * vx;
                    float py = sy + proj * vy;
                    float dist2 = (wx - px) * (wx - px) + (wy - py) * (wy - py);
                    float hitR = 11.0f / z;
                    if (dist2 <= hitR * hitR) {
                        this.DispatchCommand("motion_sm_select_state", this.EncodePayloadPair("graphNodeId", this._mSmLinkFroms[li]));
                        e.Handled = true;
                        return;
                    }
                }
            }
        }
        e.Handled = true;
    }

    public void OnMotionSmCanvasMiddleDown(MouseButtonEventArgs e) {
        if (e == null || this.MotionSmGraph == null) { return; }
        this.MotionSmGraph.Focus();
        this.MotionSmGraph.CaptureMouse();
        this._mSmMmbPanning = true;
        this._mSmPanning = true;
        this._mSmPanStartX = e.X;
        this._mSmPanStartY = e.Y;
        this._mSmPanOriginX = this.MotionSmGraph.PanX;
        this._mSmPanOriginY = this.MotionSmGraph.PanY;
        e.Handled = true;
    }

    public void OnMotionSmCanvasMiddleUp(MouseButtonEventArgs e) {
        this._mSmMmbPanning = false;
        if (!this._mSmRmbDidPan) {
            this._mSmPanning = false;
            if (this.MotionSmGraph != null && !this._mSmWiring && !this._mSmDragNode) {
                this.MotionSmGraph.ReleaseMouseCapture();
            }
        }
        if (e != null) { e.Handled = true; }
    }

    public void OnMotionSmCanvasRightDown(MouseButtonEventArgs e) {
        if (e == null || this.MotionSmGraph == null) { return; }
        this.MotionSmGraph.Focus();
        this.MotionSmGraph.CaptureMouse();
        this._mSmRmbCandidate = true;
        this._mSmRmbDidPan = false;
        this._mSmPanStartX = e.X;
        this._mSmPanStartY = e.Y;
        this._mSmPanOriginX = this.MotionSmGraph.PanX;
        this._mSmPanOriginY = this.MotionSmGraph.PanY;
        e.Handled = true;
    }

    public void OnMotionSmCanvasMouseMove(MouseEventArgs e) {
        if (e == null || this.MotionSmGraph == null) { return; }
        if (this._mSmMmbPanning || this._mSmRmbCandidate || this._mSmPanning) {
            float dx = e.X - this._mSmPanStartX;
            float dy = e.Y - this._mSmPanStartY;
            if (this._mSmMmbPanning || this._mSmPanning || (dx * dx + dy * dy) > 16.0f) {
                if (this._mSmRmbCandidate) {
                    this._mSmRmbDidPan = true;
                }
                this._mSmPanning = true;
                this.MotionSmGraph.PanX = this._mSmPanOriginX + dx;
                this.MotionSmGraph.PanY = this._mSmPanOriginY + dy;
                if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
            }
            e.Handled = true;
            return;
        }
        float wx = 0.0f;
        float wy = 0.0f;
        this.MotionSmScreenToWorld(e.X, e.Y, ref wx, ref wy);
        if (this._mSmWiring) {
            this._mSmWireX1 = wx;
            this._mSmWireY1 = wy;
            if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
            e.Handled = true;
            return;
        }
        if (this._mSmDragNode) {
            float nx = wx - this._mSmDragOffX;
            float ny = wy - this._mSmDragOffY;
            for (int i = 0; i < this._mSmNodeIds.Length; i += 1) {
                if (this._mSmNodeIds[i] == this._mSmDragNodeId) {
                    this._mSmNodeXs[i] = nx;
                    this._mSmNodeYs[i] = ny;
                    if (i < this._mSmNodeObjects.Length && this._mSmNodeObjects[i] != null) {
                        this._mSmNodeObjects[i].X = nx;
                        this._mSmNodeObjects[i].Y = ny;
                    }
                    break;
                }
            }
            this.MotionSmGraph.InvalidateGraph();
            if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
            e.Handled = true;
        }
    }

    public void OnMotionSmCanvasLeftUp(MouseButtonEventArgs e) {
        bool hadLeftOp = this._mSmWiring || this._mSmDragNode;
        if (this.MotionSmGraph != null && hadLeftOp && !this._mSmPanning) {
            this.MotionSmGraph.ReleaseMouseCapture();
        }
        if (this._mSmWiring && e != null) {
            this._mSmWiring = false;
            float wx = 0.0f;
            float wy = 0.0f;
            this.MotionSmScreenToWorld(e.X, e.Y, ref wx, ref wy);
            float z = this.MotionSmGraph != null && this.MotionSmGraph.Zoom > 0.05f ? this.MotionSmGraph.Zoom : 1.0f;
            float inTol = 12.0f / z;
            int dst = this.HitTestMotionSmNode(wx, wy);
            if (dst < 0) {
                for (int i = this._mSmNodeIds.Length - 1; i >= 0; i -= 1) {
                    float nx = this._mSmNodeXs[i];
                    float ny = this._mSmNodeYs[i];
                    if (wx >= nx - inTol && wx <= nx + 126.0f && wy >= ny && wy <= ny + 52.0f) {
                        dst = i;
                        break;
                    }
                }
            }
            if (dst >= 0 && this._mSmNodeIds[dst] != this._mSmWireFromId) {
                string enc = this.EncodePayloadPair("graphFromNode", this._mSmWireFromId)
                    + this.EncodePayloadPair("graphToNode", this._mSmNodeIds[dst]);
                this.DispatchCommand("motion_sm_connect", enc);
            } else if (dst < 0) {
                float fromX = wx;
                float fromY = wy;
                for (int i = 0; i < this._mSmNodeIds.Length; i += 1) {
                    if (this._mSmNodeIds[i] == this._mSmWireFromId) {
                        fromX = this._mSmNodeXs[i] + 126.0f;
                        fromY = this._mSmNodeYs[i] + 38.0f;
                        break;
                    }
                }
                float ddx = wx - fromX;
                float ddy = wy - fromY;
                if ((ddx * ddx + ddy * ddy) >= 256.0f) {
                    string spawnEnc = this.EncodePayloadPair("graphFromNode", this._mSmWireFromId)
                        + this.EncodePayloadPair("extra.x", this.FloatToStr(wx))
                        + this.EncodePayloadPair("extra.y", this.FloatToStr(wy - 22.0f));
                    this.DispatchCommand("motion_sm_add_and_connect", spawnEnc);
                }
            }
            this._mSmWireFromId = "";
            if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
            e.Handled = true;
            return;
        }
        if (this._mSmDragNode && e != null) {
            this._mSmDragNode = false;
            float wx = 0.0f;
            float wy = 0.0f;
            this.MotionSmScreenToWorld(e.X, e.Y, ref wx, ref wy);
            float nx = wx - this._mSmDragOffX;
            float ny = wy - this._mSmDragOffY;
            if (Math.Absf(nx - this._mSmDragOrigX) > 0.5f || Math.Absf(ny - this._mSmDragOrigY) > 0.5f) {
                string enc = this.EncodePayloadPair("graphNodeId", this._mSmDragNodeId)
                    + this.EncodePayloadPair("extra.x", this.FloatToStr(nx))
                    + this.EncodePayloadPair("extra.y", this.FloatToStr(ny));
                this.DispatchCommand("motion_sm_move_state", enc);
            }
            this._mSmDragNodeId = "";
            e.Handled = true;
        }
    }

    public void OnMotionSmCanvasRightUp(MouseButtonEventArgs e) {
        bool wasPan = this._mSmRmbDidPan;
        this._mSmRmbCandidate = false;
        this._mSmRmbDidPan = false;
        if (!this._mSmMmbPanning) {
            this._mSmPanning = false;
            if (this.MotionSmGraph != null && !this._mSmWiring && !this._mSmDragNode) {
                this.MotionSmGraph.ReleaseMouseCapture();
            }
        }
        if (!wasPan && e != null && this.MotionSmGraph != null) {
            float wx = 0.0f;
            float wy = 0.0f;
            this.MotionSmScreenToWorld(e.X, e.Y, ref wx, ref wy);
            int hit = this.HitTestMotionSmNode(wx, wy);
            if (hit >= 0) {
                this.DispatchCommand("motion_sm_select_state", this.EncodePayloadPair("graphNodeId", this._mSmNodeIds[hit]));
            }
            this.OpenMotionSmContextMenu(e.X, e.Y, hit);
        }
        if (e != null) { e.Handled = true; }
    }

    public void OnMotionSmCanvasKeyDown(KeyEventArgs e) {
        if (e == null || this.IsTextInputFocused()) { return; }
        if ((e.Key == KeyCode.Delete || e.Key == KeyCode.Backspace) && this._mSmSelectedStateId.Length > 0) {
            this.DispatchCommand("motion_remove_sm_state", "");
            e.Handled = true;
        }
    }

    internal void OpenMotionSmContextMenu(float screenX, float screenY, int hitIdx) {
        if (this._motionSmContextMenu != null) {
            this._motionSmContextMenu.IsOpen = false;
            this._motionSmContextMenu.DisposeSubtree();
            this._motionSmContextMenu = null;
        }
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        if (hitIdx >= 0 && hitIdx < this._mSmNodeIds.Length) {
            int capIdx = hitIdx;
            var miForce = this.MakeStudioMenuItem("play", this.BpLoc("MenuSmForceState", "Force Preview State", "强制预览该状态"), "", false, false, "Theme.Success");
            miForce.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("motion_force_state", self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(capIdx)));
            };
            var miEntry = this.MakeStudioMenuItem("flag", this.BpLoc("MenuSmSetEntry", "Set as Entry State", "设为默认入口状态"), "", false, false, "Theme.Warning");
            miEntry.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("propPath", "MotionState/IsEntry")
                           + self.EncodePayloadPair("valueKind", "bool")
                           + self.EncodePayloadPair("boolVal", "1")
                           + self.EncodePayloadPair("extra.hasBoolVal", "1");
                self.DispatchCommand("commit_prop", enc);
            };
            var miDel = this.MakeStudioMenuItem("trash", this.BpLoc("MenuSmDeleteState", "Delete State", "删除状态"), "Del", false, false, "Theme.Danger");
            miDel.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("motion_remove_sm_state", "");
            };
            cm.AddItem(miForce);
            cm.AddItem(miEntry);
            cm.AddItem(this.MakeStudioMenuSeparator());
            cm.AddItem(miDel);
            cm.AddItem(this.MakeStudioMenuSeparator());
        }
        var miAdd = this.MakeStudioMenuItem("plus", this.BpLoc("MenuSmAddStateClip", "New State (+ New Clip)", "新建状态 (+ 新建片段)"), "", false, false, "Theme.AccentHover");
        miAdd.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_sm_state", self.EncodePayloadPair("extra.createClip", "1"));
        };
        cm.AddItem(miAdd);
        this._motionSmContextMenu = cm;
        cm.Open(this, screenX, screenY);
    }

    public void OnMotionSmCanvasWheel(MouseWheelEventArgs e) {
        if (e == null || this.MotionSmGraph == null) { return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        float dx = Math.Absf(e.DeltaX) >= 20.0f ? (e.DeltaX / 120.0f) : e.DeltaX;
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());

        // Ctrl+Wheel / Precision Touchpad pinch-to-zoom zooms smoothly around cursor
        if (ctrl && Math.Absf(dy) > 0.0001f) {
            float lx = e.X;
            float ly = e.Y;
            if (ParseUtil.IsValidHandle(this.MotionSmGraph.__nativeHandle)) {
                lx = Visual_ScreenToLocal(this.MotionSmGraph.__nativeHandle, e.X, e.Y, 0);
                ly = Visual_ScreenToLocal(this.MotionSmGraph.__nativeHandle, e.X, e.Y, 1);
            }
            float z = this.MotionSmGraph.Zoom > 0.05f ? this.MotionSmGraph.Zoom : 1.0f;
            float wx = (lx - this.MotionSmGraph.PanX) / z;
            float wy = (ly - this.MotionSmGraph.PanY) / z;
            float clampedDy = Math.Clampf(dy, -3.0f, 3.0f);
            float factor = clampedDy >= 0.0f
                ? (1.0f + 0.12f * clampedDy)
                : (1.0f / (1.0f - 0.12f * clampedDy));
            float nz = Math.Clampf(z * factor, 0.35f, 2.2f);
            this.MotionSmGraph.Zoom = nz;
            this.MotionSmGraph.PanX = lx - wx * nz;
            this.MotionSmGraph.PanY = ly - wy * nz;
            if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
            e.Handled = true;
            return;
        }

        // Two-finger touchpad swipe / scroll wheel pans 2D (Shift+Wheel pans horizontally)
        float panStep = 48.0f;
        float panDx = dx * panStep;
        float panDy = dy * panStep;
        if (shift && Math.Absf(dx) < 0.0001f && Math.Absf(dy) > 0.0001f) {
            panDx = dy * panStep;
            panDy = 0.0f;
        }
        if (Math.Absf(panDx) > 0.0001f || Math.Absf(panDy) > 0.0001f) {
            this.MotionSmGraph.PanX = this.MotionSmGraph.PanX + panDx;
            this.MotionSmGraph.PanY = this.MotionSmGraph.PanY + panDy;
            if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
        }
        e.Handled = true;
    }

    internal string FormatCompactSmCondLabel(string raw) {
        if (raw == null || raw.Length == 0) { return ""; }
        if (raw.EndsWith(".00")) {
            return raw.Substring(0, raw.Length - 3);
        }
        return raw;
    }

    internal void RenderMotionSmOverlay(DrawingContext dc) {
        if (dc == null || this.MotionSmGraph == null) { return; }
        float clipW = (this.MotionSmOverlayCanvas != null && this.MotionSmOverlayCanvas.ActualWidth > 1.0f)
            ? this.MotionSmOverlayCanvas.ActualWidth
            : (this.MotionSmGraph.ActualWidth > 1.0f ? this.MotionSmGraph.ActualWidth : 640.0f);
        float clipH = (this.MotionSmOverlayCanvas != null && this.MotionSmOverlayCanvas.ActualHeight > 1.0f)
            ? this.MotionSmOverlayCanvas.ActualHeight
            : (this.MotionSmGraph.ActualHeight > 1.0f ? this.MotionSmGraph.ActualHeight : 320.0f);
        dc.PushClip(0.0f, 0.0f, clipW, clipH);
        dc.PushTransform(this.MotionSmGraph.PanX, this.MotionSmGraph.PanY, this.MotionSmGraph.Zoom, this.MotionSmGraph.Zoom, 0.0f);

        uint colActive = this.ThemeRgba("Theme.Success", 255u);
        uint colInit = this.ThemeRgba("Theme.Warning", 255u);
        uint colAny = this.ThemeRgba("Theme.Purple", 255u);
        uint colHot = this.ThemeRgba("Theme.Accent", 255u);
        uint colTxt = this.ThemeRgba("Theme.TextSecondary", 255u);

        for (int i = 0; i < this._mSmNodeIds.Length; i += 1) {
            float x = this._mSmNodeXs[i];
            float y = this._mSmNodeYs[i];
            bool isAny = (i < this._mSmNodeCats.Length && this._mSmNodeCats[i] == "AnyState");
            if (this._mSmNodeIds[i] == this._mSmSelectedStateId) {
                dc.StrokeRect(x - 3.0f, y - 3.0f, 132.0f, 58.0f, colHot, 2.2f);
            }
            if (this._mSmNodeActive[i]) {
                dc.StrokeRect(x - 2.0f, y - 2.0f, 130.0f, 56.0f, colActive, 2.2f);
            } else if (isAny) {
                dc.StrokeRect(x - 1.5f, y - 1.5f, 129.0f, 55.0f, colAny, 1.8f);
            } else if (this._mSmNodeInitial[i]) {
                dc.StrokeRect(x - 1.5f, y - 1.5f, 129.0f, 55.0f, colInit, 1.5f);
            }
        }
        uint pillBg = this.ThemeRgba("Theme.BgHeader", 238u);
        uint pillBorder = this.ThemeRgba("Theme.BorderPopup", 225u);
        float[] placedX = new float[0];
        float[] placedY = new float[0];
        for (int i = 0; i < this._mSmLinkFroms.Length; i += 1) {
            bool isHot = this._mSmLinkHot[i];
            bool drawLabel = this._mSmShowConditionLabels && this._mSmLinkLabels[i].Length > 0;
            if (!isHot && !drawLabel) { continue; }
            float sx = 0.0f; float sy = 0.0f; float dx = 0.0f; float dy = 0.0f;
            bool fOk = false; bool tOk = false;
            for (int n = 0; n < this._mSmNodeIds.Length; n += 1) {
                if (this._mSmNodeIds[n] == this._mSmLinkFroms[i]) { sx = this._mSmNodeXs[n] + 126.0f; sy = this._mSmNodeYs[n] + 38.0f; fOk = true; }
                if (this._mSmNodeIds[n] == this._mSmLinkTos[i]) { dx = this._mSmNodeXs[n]; dy = this._mSmNodeYs[n] + 38.0f; tOk = true; }
            }
            if (fOk && tOk) {
                float mx = (sx + dx) * 0.5f;
                float my = (sy + dy) * 0.5f;
                if (isHot) {
                    dc.DrawLine(sx, sy, dx, dy, colHot, 2.4f);
                }
                if (drawLabel) {
                    string lbl = this.FormatCompactSmCondLabel(this._mSmLinkLabels[i]);
                    float pillW = Math.Clampf((float)lbl.Length * 6.2f + 12.0f, 40.0f, 108.0f);
                    float pillH = 16.0f;
                    float ly = my - 14.0f;
                    for (int att = 0; att < 6; att += 1) {
                        bool clash = false;
                        for (int pi = 0; pi < placedX.Length; pi += 1) {
                            if (Math.Absf(mx - placedX[pi]) < (pillW * 0.85f) && Math.Absf(ly - placedY[pi]) < 17.5f) {
                                clash = true;
                                break;
                            }
                        }
                        if (!clash) { break; }
                        ly = ly + ((att % 2 == 0) ? 18.5f : -37.0f);
                    }
                    placedX.Push(mx);
                    placedY.Push(ly);
                    dc.FillRoundedRect(mx - pillW * 0.5f, ly, pillW, pillH, 3.5f, 3.5f, pillBg, -1);
                    dc.StrokeRoundedRect(mx - pillW * 0.5f, ly, pillW, pillH, 3.5f, 3.5f, isHot ? colHot : pillBorder, 1.0f);
                    dc.DrawText(lbl, mx - pillW * 0.5f + 4.0f, ly, pillW - 8.0f, pillH, "", 10.5f, isHot ? colHot : colTxt, HorizontalAlignment.Center, VerticalAlignment.Center);
                }
            }
        }
        if (this._mSmWiring) {
            for (int n = 0; n < this._mSmNodeIds.Length; n += 1) {
                if (this._mSmNodeIds[n] == this._mSmWireFromId) {
                    dc.DrawLine(this._mSmNodeXs[n] + 126.0f, this._mSmNodeYs[n] + 38.0f, this._mSmWireX1, this._mSmWireY1, colHot, 2.0f);
                    break;
                }
            }
        }
        dc.PopTransform();
        dc.PopClip();
    }

    // -------------------------------------------------------------------------
    // BlendSpace2D Interactive Canvas + Inspector (Godot AnimationTree)
    // -------------------------------------------------------------------------
    internal int ParseSmStateLocalIndex(string stateId) {
        if (stateId == null || stateId.Length == 0) { return -1; }
        int pos = stateId.IndexOf("_s");
        if (pos < 0 || pos + 2 >= stateId.Length) { return -1; }
        return ParseUtil.ParseInt(stateId.Substring(pos + 2), -1);
    }

    internal string CycleNextFloatParam(string currentName) {
        var floatNames = new string[0];
        for (int i = 0; i < this._smParamNames.Length && i < this._smParamKinds.Length; i += 1) {
            if (this._smParamKinds[i] == "Float" || this._smParamKinds[i] == "Int") {
                floatNames.Push(this._smParamNames[i]);
            }
        }
        if (floatNames.Length == 0) { return currentName; }
        for (int i = 0; i < floatNames.Length; i += 1) {
            if (floatNames[i] == currentName) {
                return floatNames[(i + 1) % floatNames.Length];
            }
        }
        return floatNames[0];
    }

    internal Grid BuildBlendSpace2DCanvas() {
        var self = this;
        var root = new Grid();
        root.Name = "Anim2dBlendSpace2DHost";
        root.SetRowDefinitions("32,*");

        var bar = new Border();
        bar.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        bar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(bar, "Theme.BgSurface");
        this.BindThemeBorder(bar, "Theme.Border");
        UIElement.SetGridRow(bar, 0);

        var row = new Grid();
        row.SetColumnDefinitions("Auto,Auto,*,Auto");
        row.ColumnSpacing = 6.0f;

        var backBtn = this.MakeTinyButton("← State Machine", "Return to Layer State Machine Graph", "Theme.BgInput", "Theme.TextPrimary", "");
        backBtn.Height = 22.0f;
        backBtn.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("textPayload", "tree")
                       + self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx));
            self.DispatchCommand("anim2d_select_nav_item", enc);
        };
        UIElement.SetGridColumn(backBtn, 0);

        this._bs2dTitleText = new TextBlock("Locomotion2D · BlendSpace2D");
        this._bs2dTitleText.FontSize = 11.5f;
        this._bs2dTitleText.FontWeight = "SemiBold";
        this._bs2dTitleText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bs2dTitleText, "Theme.Info");
        UIElement.SetGridColumn(this._bs2dTitleText, 1);

        var tools = new StackPanel();
        tools.Orientation = Orientation.Horizontal;
        tools.Spacing = 4.0f;
        tools.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(tools, 3);

        this._bs2dParamXBtn = this.MakeTinyButton("X: MoveX", "Cycle X Axis Parameter", "Theme.BgInput", "Theme.AxisX", "");
        this._bs2dParamXBtn.Height = 22.0f;
        this._bs2dParamXBtn.Click += (object s, RoutedEventArgs e) => {
            string nextP = self.CycleNextFloatParam(self._bs2dParamX);
            string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx))
                       + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(self._bs2dStateIdx))
                       + self.EncodePayloadPair("extra.paramX", nextP)
                       + self.EncodePayloadPair("extra.paramY", self._bs2dParamY);
            self.DispatchCommand("anim2d_set_blendspace_params", enc);
        };

        this._bs2dParamYBtn = this.MakeTinyButton("Y: MoveY", "Cycle Y Axis Parameter", "Theme.BgInput", "Theme.AxisY", "");
        this._bs2dParamYBtn.Height = 22.0f;
        this._bs2dParamYBtn.Click += (object s, RoutedEventArgs e) => {
            string nextP = self.CycleNextFloatParam(self._bs2dParamY);
            string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx))
                       + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(self._bs2dStateIdx))
                       + self.EncodePayloadPair("extra.paramX", self._bs2dParamX)
                       + self.EncodePayloadPair("extra.paramY", nextP);
            self.DispatchCommand("anim2d_set_blendspace_params", enc);
        };

        var p2Btn = this.MakeTinyButton("2-Dir", "Apply 2-Dir FlipX Preset", "Theme.BgInput", "Theme.TextSecondary", "");
        p2Btn.Height = 22.0f;
        p2Btn.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx))
                       + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(self._bs2dStateIdx))
                       + self.EncodePayloadPair("extra.presetKind", "2");
            self.DispatchCommand("anim2d_apply_blend_preset", enc);
        };

        var p4Btn = this.MakeTinyButton("4-Dir", "Apply 4-Direction Preset (N/S/E/W)", "Theme.BgInput", "Theme.TextSecondary", "");
        p4Btn.Height = 22.0f;
        p4Btn.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx))
                       + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(self._bs2dStateIdx))
                       + self.EncodePayloadPair("extra.presetKind", "0");
            self.DispatchCommand("anim2d_apply_blend_preset", enc);
        };

        var p8Btn = this.MakeTinyButton("8-Dir", "Apply 8-Direction Preset", "Theme.BgInput", "Theme.TextSecondary", "");
        p8Btn.Height = 22.0f;
        p8Btn.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx))
                       + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(self._bs2dStateIdx))
                       + self.EncodePayloadPair("extra.presetKind", "1");
            self.DispatchCommand("anim2d_apply_blend_preset", enc);
        };

        var addPtBtn = this.MakeTinyButton("+ Point", "Add Active Clip as Sample Point at (0, 0)", "Theme.Accent", "Theme.TextOnAccent", "");
        addPtBtn.Height = 22.0f;
        addPtBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_drop_clip_to_blend", self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(self._anim2dNavActiveClip)));
        };

        tools.AddChild(this._bs2dParamXBtn);
        tools.AddChild(this._bs2dParamYBtn);
        tools.AddChild(p2Btn);
        tools.AddChild(p4Btn);
        tools.AddChild(p8Btn);
        tools.AddChild(addPtBtn);

        row.AddChild(backBtn);
        row.AddChild(this._bs2dTitleText);
        row.AddChild(tools);
        bar.Child = row;

        this._bs2dCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderBlendSpace2DCanvas(dc);
        });
        this._bs2dCanvas.Name = "BlendSpace2DCanvas";
        this._bs2dCanvas.ClipToBounds = true;
        this._bs2dCanvas.FlowDirection = "LeftToRight";
        this._bs2dCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnBlendSpace2DPointerDown(e);
        };
        this._bs2dCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnBlendSpace2DPointerMove(e);
        };
        this._bs2dCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnBlendSpace2DPointerUp(e);
        };
        UIElement.SetGridRow(this._bs2dCanvas, 1);

        root.AddChild(bar);
        root.AddChild(this._bs2dCanvas);
        return root;
    }

    internal void BlendSpacePlotRect(ref float rx, ref float ry, ref float rw, ref float rh) {
        float w = (this._bs2dCanvas != null && this._bs2dCanvas.ActualWidth > 40.0f) ? this._bs2dCanvas.ActualWidth : 520.0f;
        float h = (this._bs2dCanvas != null && this._bs2dCanvas.ActualHeight > 40.0f) ? this._bs2dCanvas.ActualHeight : 340.0f;
        float side = Math.Maxf(140.0f, Math.Minf(w - 72.0f, h - 56.0f));
        rx = (w - side) * 0.5f;
        ry = (h - side) * 0.5f;
        rw = side;
        rh = side;
    }

    internal void RenderBlendSpace2DCanvas(DrawingContext dc) {
        if (dc == null || this._bs2dCanvas == null) { return; }
        float w = this._bs2dCanvas.ActualWidth > 40.0f ? this._bs2dCanvas.ActualWidth : 520.0f;
        float h = this._bs2dCanvas.ActualHeight > 40.0f ? this._bs2dCanvas.ActualHeight : 340.0f;
        dc.FillRect(0.0f, 0.0f, w, h, this.ThemeRgba("Theme.BgDeep", 255u));

        float rx = 0.0f; float ry = 0.0f; float rw = 200.0f; float rh = 200.0f;
        this.BlendSpacePlotRect(ref rx, ref ry, ref rw, ref rh);

        uint cardCol = this.ThemeRgba("Theme.BgPanel", 255u);
        uint gridCol = this.ThemeRgba("Theme.Border", 160u);
        uint axisXCol = this.ThemeRgba("Theme.AxisX", 160u);
        uint axisYCol = this.ThemeRgba("Theme.AxisY", 160u);
        uint txtMut = this.ThemeRgba("Theme.TextMuted", 255u);
        uint txtPri = this.ThemeRgba("Theme.TextPrimary", 255u);
        uint accCol = this.ThemeRgba("Theme.Accent", 255u);
        uint okCol = this.ThemeRgba("Theme.Success", 255u);
        uint curCol = this.ThemeRgba("Theme.Danger", 255u);

        dc.FillRect(rx, ry, rw, rh, cardCol);
        dc.StrokeRect(rx, ry, rw, rh, gridCol, 1.5f);

        for (int g = 1; g < 4; g += 1) {
            float f = (float)g * 0.25f;
            dc.DrawLine(rx + f * rw, ry, rx + f * rw, ry + rh, gridCol, (g == 2) ? 1.5f : 0.7f);
            dc.DrawLine(rx, ry + f * rh, rx + rw, ry + f * rh, gridCol, (g == 2) ? 1.5f : 0.7f);
        }
        float cx = rx + rw * 0.5f;
        float cy = ry + rh * 0.5f;
        dc.DrawLine(rx, cy, rx + rw, cy, axisXCol, 1.2f);
        dc.DrawLine(cx, ry, cx, ry + rh, axisYCol, 1.2f);

        // Diamond guide connecting cardinal points
        dc.DrawLine(cx, ry, rx + rw, cy, gridCol, 1.0f);
        dc.DrawLine(rx + rw, cy, cx, ry + rh, gridCol, 1.0f);
        dc.DrawLine(cx, ry + rh, rx, cy, gridCol, 1.0f);
        dc.DrawLine(rx, cy, cx, ry, gridCol, 1.0f);

        dc.DrawText("N (+1)", cx - 22.0f, ry - 18.0f, 44.0f, 16.0f, "", 10.0f, txtMut, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText("S (-1)", cx - 22.0f, ry + rh + 2.0f, 44.0f, 16.0f, "", 10.0f, txtMut, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText("W (-1)", rx - 42.0f, cy - 8.0f, 40.0f, 16.0f, "", 10.0f, txtMut, HorizontalAlignment.Right, VerticalAlignment.Center);
        dc.DrawText("E (+1)", rx + rw + 4.0f, cy - 8.0f, 40.0f, 16.0f, "", 10.0f, txtMut, HorizontalAlignment.Left, VerticalAlignment.Center);

        float curPx = rx + ((this._bs2dCurX + 1.0f) * 0.5f) * rw;
        float curPy = ry + ((1.0f - this._bs2dCurY) * 0.5f) * rh;

        for (int i = 0; i < this._bs2dPtIndices.Length; i += 1) {
            float px = rx + ((this._bs2dPtXs[i] + 1.0f) * 0.5f) * rw;
            float py = ry + ((1.0f - this._bs2dPtYs[i]) * 0.5f) * rh;
            bool isAct = this._bs2dPtActive[i];
            bool isSel = (this._bs2dPtIndices[i] == this._bs2dSelectedPtIdx);
            if (isAct) {
                dc.DrawLine(curPx, curPy, px, py, okCol, 1.4f);
            }
            uint ptCol = isSel ? accCol : (isAct ? okCol : txtMut);
            dc.FillRect(px - 6.0f, py - 6.0f, 12.0f, 12.0f, ptCol);
            dc.StrokeRect(px - 6.0f, py - 6.0f, 12.0f, 12.0f, txtPri, isSel ? 2.0f : 1.0f);
            string lbl = this._bs2dPtClips[i] + (this._bs2dPtFlipX[i] ? " [Fx]" : "");
            dc.DrawText(lbl, px - 48.0f, py + 8.0f, 96.0f, 15.0f, "", 10.0f, isAct ? okCol : txtPri, HorizontalAlignment.Center, VerticalAlignment.Center);
        }

        // Red Live Test Crosshair
        dc.DrawLine(curPx - 9.0f, curPy, curPx + 9.0f, curPy, curCol, 2.0f);
        dc.DrawLine(curPx, curPy - 9.0f, curPx, curPy + 9.0f, curCol, 2.0f);
        dc.StrokeRect(curPx - 5.0f, curPy - 5.0f, 10.0f, 10.0f, curCol, 1.5f);
        dc.DrawText("(" + this.FormatFixed2(this._bs2dCurX) + ", " + this.FormatFixed2(this._bs2dCurY) + ")",
            rx + 6.0f, ry + 4.0f, 120.0f, 16.0f, "", 10.0f, curCol, HorizontalAlignment.Left, VerticalAlignment.Center);
    }

    internal void BlendSpaceScreenToCoords(float sx, float sy, ref float bx, ref float by) {
        float lx = sx;
        float ly = sy;
        if (this._bs2dCanvas != null && ParseUtil.IsValidHandle(this._bs2dCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._bs2dCanvas.__nativeHandle, sx, sy, 0);
            ly = Visual_ScreenToLocal(this._bs2dCanvas.__nativeHandle, sx, sy, 1);
        }
        float rx = 0.0f; float ry = 0.0f; float rw = 200.0f; float rh = 200.0f;
        this.BlendSpacePlotRect(ref rx, ref ry, ref rw, ref rh);
        float nx = Math.Clampf((lx - rx) / Math.Maxf(1.0f, rw), 0.0f, 1.0f);
        float ny = Math.Clampf((ly - ry) / Math.Maxf(1.0f, rh), 0.0f, 1.0f);
        bx = nx * 2.0f - 1.0f;
        by = 1.0f - ny * 2.0f;
    }

    internal void OnBlendSpace2DPointerDown(MouseButtonEventArgs e) {
        if (e == null || this._bs2dCanvas == null) { return; }
        this._bs2dCanvas.Focus();
        this._bs2dCanvas.CaptureMouse();
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._bs2dCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._bs2dCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._bs2dCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float rx = 0.0f; float ry = 0.0f; float rw = 200.0f; float rh = 200.0f;
        this.BlendSpacePlotRect(ref rx, ref ry, ref rw, ref rh);
        for (int i = this._bs2dPtIndices.Length - 1; i >= 0; i -= 1) {
            float px = rx + ((this._bs2dPtXs[i] + 1.0f) * 0.5f) * rw;
            float py = ry + ((1.0f - this._bs2dPtYs[i]) * 0.5f) * rh;
            if (Math.Absf(lx - px) <= 10.0f && Math.Absf(ly - py) <= 10.0f) {
                this._bs2dDragMode = 2;
                this._bs2dDragPtIdx = this._bs2dPtIndices[i];
                this._bs2dSelectedPtIdx = this._bs2dPtIndices[i];
                this.DispatchCommand("anim2d_set_blend_point",
                    this.EncodePayloadPair("extra.pointIndex", EditorMath.IntToStr(this._bs2dDragPtIdx))
                    + this.EncodePayloadPair("extra.selectOnly", "1"));
                this._bs2dCanvas.InvalidateDraw();
                e.Handled = true;
                return;
            }
        }
        this._bs2dDragMode = 1;
        this.DriveBlendSpaceCursorFromScreen(e.X, e.Y);
        e.Handled = true;
    }

    internal void OnBlendSpace2DPointerMove(MouseEventArgs e) {
        if (e == null || this._bs2dDragMode == 0) { return; }
        if (this._bs2dDragMode == 2 && this._bs2dDragPtIdx >= 0) {
            float bx = 0.0f; float by = 0.0f;
            this.BlendSpaceScreenToCoords(e.X, e.Y, ref bx, ref by);
            for (int i = 0; i < this._bs2dPtIndices.Length; i += 1) {
                if (this._bs2dPtIndices[i] == this._bs2dDragPtIdx) {
                    this._bs2dPtXs[i] = bx;
                    this._bs2dPtYs[i] = by;
                    break;
                }
            }
            if (this._bs2dCanvas != null) { this._bs2dCanvas.InvalidateDraw(); }
        } else if (this._bs2dDragMode == 1) {
            this.DriveBlendSpaceCursorFromScreen(e.X, e.Y);
        }
        e.Handled = true;
    }

    internal void OnBlendSpace2DPointerUp(MouseButtonEventArgs e) {
        if (this._bs2dCanvas != null) { this._bs2dCanvas.ReleaseMouseCapture(); }
        if (this._bs2dDragMode == 2 && this._bs2dDragPtIdx >= 0 && e != null) {
            float bx = 0.0f; float by = 0.0f;
            this.BlendSpaceScreenToCoords(e.X, e.Y, ref bx, ref by);
            string clipNm = "";
            bool fx = false;
            for (int i = 0; i < this._bs2dPtIndices.Length; i += 1) {
                if (this._bs2dPtIndices[i] == this._bs2dDragPtIdx) {
                    clipNm = this._bs2dPtClips[i];
                    fx = this._bs2dPtFlipX[i];
                    break;
                }
            }
            string enc = this.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(this._bs2dLayerIdx))
                       + this.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(this._bs2dStateIdx))
                       + this.EncodePayloadPair("extra.pointIndex", EditorMath.IntToStr(this._bs2dDragPtIdx))
                       + this.EncodePayloadPair("extra.clip", clipNm)
                       + this.EncodePayloadPair("extra.x", this.FloatToStr(bx))
                       + this.EncodePayloadPair("extra.y", this.FloatToStr(by))
                       + this.EncodePayloadPair("extra.flipX", fx ? "1" : "0");
            this.DispatchCommand("anim2d_set_blend_point", enc);
        }
        this._bs2dDragMode = 0;
        this._bs2dDragPtIdx = -1;
        if (e != null) { e.Handled = true; }
    }

    internal void DriveBlendSpaceCursorFromScreen(float sx, float sy) {
        float bx = 0.0f; float by = 0.0f;
        this.BlendSpaceScreenToCoords(sx, sy, ref bx, ref by);
        this._bs2dCurX = bx;
        this._bs2dCurY = by;
        if (this._bs2dCanvas != null) { this._bs2dCanvas.InvalidateDraw(); }
        this.DispatchCommand("motion_set_input",
            this.EncodePayloadPair("propPath", this._bs2dParamX)
            + this.EncodePayloadPair("floatVal", this.FloatToStr(bx)));
        this.DispatchCommand("motion_set_input",
            this.EncodePayloadPair("propPath", this._bs2dParamY)
            + this.EncodePayloadPair("floatVal", this.FloatToStr(by)));
    }

    internal void BuildBlendSpace2DInspectorBody() {
        var self = this;
        if (this._smStageInspectorBody == null) { return; }

        var headCard = new Border();
        headCard.Padding = new Thickness(8.0f);
        headCard.CornerRadius = new CornerRadius(4.0f);
        headCard.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(headCard, "Theme.BgCard");
        this.BindThemeBorder(headCard, "Theme.Border");

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 6.0f;

        var ttl = new TextBlock(this._bs2dStateName + " (BlendSpace2D)");
        ttl.FontSize = 12.0f;
        ttl.FontWeight = "Bold";
        this.BindThemeForeground(ttl, "Theme.Info");
        col.AddChild(ttl);

        var axesLbl = new TextBlock("Axes: X = " + this._bs2dParamX + "   Y = " + this._bs2dParamY);
        axesLbl.FontSize = 11.0f;
        this.BindThemeForeground(axesLbl, "Theme.TextSecondary");
        col.AddChild(axesLbl);

        var hint = new TextBlock("Drag red crosshair to test directions, drag diamonds to move points, or click +BS in Animation Assets.");
        hint.FontSize = 10.5f;
        hint.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(hint, "Theme.TextMuted");
        col.AddChild(hint);

        headCard.Child = col;
        this._smStageInspectorBody.AddChild(headCard);

        var ptsHdr = new TextBlock("Sample Points (" + EditorMath.IntToStr(this._bs2dPtIndices.Length) + ")");
        ptsHdr.FontSize = 11.0f;
        ptsHdr.FontWeight = "SemiBold";
        ptsHdr.Margin = new Thickness(0.0f, 4.0f, 0.0f, 0.0f);
        this.BindThemeForeground(ptsHdr, "Theme.TextSecondary");
        this._smStageInspectorBody.AddChild(ptsHdr);

        for (int i = 0; i < this._bs2dPtIndices.Length; i += 1) {
            int capPt = this._bs2dPtIndices[i];
            string ptClip = this._bs2dPtClips[i];
            float ptx = this._bs2dPtXs[i];
            float pty = this._bs2dPtYs[i];
            bool ptfx = this._bs2dPtFlipX[i];
            bool isSel = (capPt == this._bs2dSelectedPtIdx);

            var ptCard = new Border();
            ptCard.Padding = new Thickness(7.0f, 5.0f, 7.0f, 5.0f);
            ptCard.CornerRadius = new CornerRadius(4.0f);
            ptCard.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(ptCard, isSel ? "Theme.BgSelected" : "Theme.BgCard");
            this.BindThemeBorder(ptCard, isSel ? "Theme.Accent" : "Theme.Border");

            var pRow = new Grid();
            pRow.SetColumnDefinitions("*,Auto,Auto,Auto");
            pRow.ColumnSpacing = 4.0f;

            var cBtn = this.MakeTinyButton(ptClip, "Cycle Clip for Sample Point", "Theme.BgInput", "Theme.TextPrimary", "");
            cBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
            cBtn.Click += (object s, RoutedEventArgs e) => {
                string nextClip = ptClip;
                if (self._mSmClipNames.Length > 0) {
                    int nextIdx = 0;
                    for (int ci = 0; ci < self._mSmClipNames.Length; ci += 1) {
                        if (self._mSmClipNames[ci] == ptClip) { nextIdx = (ci + 1) % self._mSmClipNames.Length; break; }
                    }
                    nextClip = self._mSmClipNames[nextIdx];
                }
                string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx))
                           + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(self._bs2dStateIdx))
                           + self.EncodePayloadPair("extra.pointIndex", EditorMath.IntToStr(capPt))
                           + self.EncodePayloadPair("extra.clip", nextClip)
                           + self.EncodePayloadPair("extra.x", self.FloatToStr(ptx))
                           + self.EncodePayloadPair("extra.y", self.FloatToStr(pty))
                           + self.EncodePayloadPair("extra.flipX", ptfx ? "1" : "0");
                self.DispatchCommand("anim2d_set_blend_point", enc);
            };
            UIElement.SetGridColumn(cBtn, 0);

            var coordLbl = new TextBlock("(" + this.FormatFixed2(ptx) + "," + this.FormatFixed2(pty) + ")");
            coordLbl.FontSize = 10.0f;
            coordLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(coordLbl, "Theme.TextMuted");
            UIElement.SetGridColumn(coordLbl, 1);

            var fxBtn = this.MakeTinyButton(ptfx ? "FlipX" : "Norm", "Toggle FlipX Mirror", ptfx ? "Theme.AccentSubtle" : "Theme.BgInput", ptfx ? "Theme.Info" : "Theme.TextSecondary", "");
            bool nextFx = !ptfx;
            fxBtn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx))
                           + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(self._bs2dStateIdx))
                           + self.EncodePayloadPair("extra.pointIndex", EditorMath.IntToStr(capPt))
                           + self.EncodePayloadPair("extra.clip", ptClip)
                           + self.EncodePayloadPair("extra.x", self.FloatToStr(ptx))
                           + self.EncodePayloadPair("extra.y", self.FloatToStr(pty))
                           + self.EncodePayloadPair("extra.flipX", nextFx ? "1" : "0");
                self.DispatchCommand("anim2d_set_blend_point", enc);
            };
            UIElement.SetGridColumn(fxBtn, 2);

            var rmBtn = this.MakeTinyButton("×", "Remove Sample Point", "Theme.BgInput", "Theme.Danger", "");
            rmBtn.Width = 18.0f;
            rmBtn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._bs2dLayerIdx))
                           + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(self._bs2dStateIdx))
                           + self.EncodePayloadPair("extra.pointIndex", EditorMath.IntToStr(capPt));
                self.DispatchCommand("anim2d_remove_blend_point", enc);
            };
            UIElement.SetGridColumn(rmBtn, 3);

            pRow.AddChild(cBtn);
            pRow.AddChild(coordLbl);
            pRow.AddChild(fxBtn);
            pRow.AddChild(rmBtn);
            ptCard.Child = pRow;
            this._smStageInspectorBody.AddChild(ptCard);
        }
    }
}
