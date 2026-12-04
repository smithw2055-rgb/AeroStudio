module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    // =========================================================================
    // Milestone M2: .amob Stage, .aseq Stage, .amob Hierarchy, & Unified Animation Deck
    // =========================================================================

    public Border PaneRootMotionStage;
    public ViewportSurface MotionViewport;
    public Border PaneRootSequencerStage;
    public ViewportSurface SequencerViewport;

    public StudioMotionSmCanvas MotionSmGraph;
    public CustomDrawElement MotionSmOverlayCanvas;

    internal string _motionStageMode = "design";
    internal float _motionZoomPct = 100.0f;
    public bool _motionIkPoseEnabled = false;
    public bool _motionHitboxEnabled = false;
    public bool _motionOnionSkinEnabled = false;
    internal bool _motionLiveBackdropEnabled = false;
    internal string _motionLiveBackdropLabel = "OFF";
    internal float _motionArtboardW = 512.0f;
    internal float _motionArtboardH = 512.0f;
    internal string _motionActiveTool = "select";
    internal string _lastMotionStageChromeSig = "";
    internal string _lastMotionHierSig = "";
    internal ContextMenu _motionRigNodeContextMenu = null;

    internal Button _btnMotionModeDesign;
    internal Button _btnMotionModeAnimate;
    internal Button _btnMotionZoom;
    internal Button _btnMotionIkPose;
    internal Button _btnMotionHitbox;
    internal Button _btnMotionOnion;
    internal Button _btnMotionSave;
    internal Button _btnMotionLiveBackdrop;
    internal Button _btnMotionDesignDataPreset;
    internal Button _btnMotionSplitScript;
    internal TextBlock _motionStageDimText;
    internal Popup _motionZoomPopup;
    internal Button[] _motionRailButtons = new Button[0];
    internal string[] _motionRailIds = new string[0];

    internal string _seqStageClipName = "Cutscene";
    internal bool _seqStageCamLocked = false;
    internal bool _seqStagePlaying = false;
    internal TextBlock _seqStageClipLabel;
    internal Button _btnSeqCamLock;
    internal Button _btnSeqPlayStop;
    internal Button _btnSeqSplitScript;

    // Motion Hierarchy view (Real Hierarchical TreeView)
    public TreeView MotionRigTree;
    internal Grid _hierarchyMotionView;
    internal TextBox _motionHierSearchBox;
    internal StackPanel _motionHierList;
    internal TextBlock _motionHierHeaderText;
    internal Button _btnMHierAddBone;
    internal Button _btnMHierAddIk;
    internal Button _btnMHierAddHitbox;
    internal Button _btnMHierDelete;
    internal string _motionHierArtboardTitle = "Artboard";
    internal float _motionHierArtW = 512.0f;
    internal float _motionHierArtH = 512.0f;
    internal int[] _mHierIds = new int[0];
    internal int[] _mHierParents = new int[0];
    internal string[] _mHierNames = new string[0];
    internal string[] _mHierKinds = new string[0];
    internal bool[] _mHierHasIk = new bool[0];
    internal bool[] _mHierHasCol = new bool[0];
    internal bool[] _mHierHidden = new bool[0];
    internal bool[] _mHierSelected = new bool[0];
    internal Dictionary<int, bool> _mHierCollapsed;
    internal Dictionary<int, bool> _mHierLocked;
    internal UIElement[] _mHierItemHeaders = new UIElement[0];
    internal int[] _mHierItemIds = new int[0];
    internal TreeViewItem[] _mHierTreeItems = new TreeViewItem[0];
    internal TextBlock[] _mHierTreeLabels = new TextBlock[0];
    internal ContextMenu _motionRigQuickAddMenu = null;
    internal int _mHierDragCandId = -999999;
    internal bool _mHierDragActive = false;
    internal float _mHierDragStartX = 0.0f;
    internal float _mHierDragStartY = 0.0f;
    internal int _mHierDropTargetId = -999999;
    internal int _renamingMotionNodeId = -999999;
    internal TextBox _motionNodeRenameBox = null;
    internal bool _motionRenameCommitSent = false;
    internal int _motionVpActiveButton = -1;

    // Motion State Machine Graph state
    internal Border _animLeftHost;
    internal Grid _animSmHost;
    internal TextBlock _animSmTitleText;
    internal Button _animSmLayerBtn;
    internal Button _animSmAddStateBtn;
    internal Button _animSmAddTransBtn;
    internal Button _animSmAddCondBtn;
    internal Button _animSmForceBtn;
    internal string _animSmName = "StateMachine";
    internal string _animSmLayerName = "Base";
    internal string[] _mSmNodeIds = new string[0];
    internal string[] _mSmNodeTitles = new string[0];
    internal float[] _mSmNodeXs = new float[0];
    internal float[] _mSmNodeYs = new float[0];
    internal bool[] _mSmNodeInitial = new bool[0];
    internal bool[] _mSmNodeActive = new bool[0];
    internal string[] _mSmNodeCats = new string[0];
    internal string[] _mSmLinkFroms = new string[0];
    internal string[] _mSmLinkTos = new string[0];
    internal bool[] _mSmLinkHot = new bool[0];
    internal string[] _mSmLinkLabels = new string[0];
    internal string _mSmSelectedStateId = "";
    internal string[] _mSmClipNames = new string[0];
    internal int _mSmActiveClipIdx = 0;

    internal bool _mSmDragNode = false;
    internal string _mSmDragNodeId = "";
    internal float _mSmDragOffX = 0.0f;
    internal float _mSmDragOffY = 0.0f;
    internal float _mSmDragOrigX = 0.0f;
    internal float _mSmDragOrigY = 0.0f;
    internal NodeGraphNodeData[] _mSmNodeObjects = new NodeGraphNodeData[0];
    internal bool _mSmWiring = false;
    internal string _mSmWireFromId = "";
    internal bool _motionSpaceHeld = false;
    internal bool _aMarqueeActive = false;
    internal float _aMarqueeX0 = 0.0f;
    internal float _aMarqueeY0 = 0.0f;
    internal float _aMarqueeX1 = 0.0f;
    internal float _aMarqueeY1 = 0.0f;
    internal bool _aMmbPanning = false;
    internal float _aMmbStartX = 0.0f;
    internal float _aMmbStartViewT = 0.0f;
    internal float _mSmWireX1 = 0.0f;
    internal float _mSmWireY1 = 0.0f;
    internal bool _mSmPanning = false;
    internal bool _mSmMmbPanning = false;
    internal bool _mSmRmbCandidate = false;
    internal bool _mSmRmbDidPan = false;
    internal float _mSmPanStartX = 0.0f;
    internal float _mSmPanStartY = 0.0f;
    internal float _mSmPanOriginX = 0.0f;
    internal float _mSmPanOriginY = 0.0f;

    // Unified Animation Deck
    internal Grid _animRootHost;
    internal Border _animIdleOverlay;
    internal TextBlock _animIdleTitleText;
    internal TextBlock _animIdleBodyText;
    internal Grid _animActiveSplitGrid;
    internal Grid _animXamlHost;
    internal Grid _animTimelineActiveGrid;
    internal bool _animHasSceneSeq = false;
    internal bool _animCurveView = false;
    internal bool _animShowFrames = true;
    internal Button _btnAnimUnitFrames;
    internal Button _btnAnimUnitSec;

    internal string _animTimelineMode = "";
    internal string _animClipName = "";
    internal float _animCurTime = 0.0f;
    internal float _animDuration = 1.0f;
    internal bool _animPlaying = false;
    internal bool _animRec = false;
    internal string _animStatusSummary = "";

    internal Button _btnAnimRec;
    internal Button _btnAnimPlay;
    internal Button _btnAnimStop;
    internal Button _btnAnimAddTrack;
    internal Button _btnAnimAddKey;
    internal Button _btnAnimDelKey;
    internal Button _btnAnimAddClip;
    internal Button _btnAnimClipSwitch;
    internal Popup _animClipPopup;
    internal StackPanel _animClipPopupList;
    internal Button _btnAnimDopeCurve;
    internal string[] _motionRailTipKeys = new string[0];
    internal string[] _motionRailTipFallbacks = new string[0];
    internal TextBlock _animTimeReadout;
    internal CustomDrawElement _animTimelineDopeCanvas;
    internal Grid _animLegacySeqCurveWrap;

    internal int[] _aTrLocalIdx = new int[0];
    internal int[] _aTrGlobalIdx = new int[0];
    internal string[] _aTrLabels = new string[0];
    internal bool[] _aTrActive = new bool[0];
    internal float[] _aTrStiff = new float[0];
    internal float[] _aTrDamp = new float[0];
    internal float[] _aTrMass = new float[0];

    internal int[] _aKeyTrIdx = new int[0];
    internal int[] _aKeyLocalIdx = new int[0];
    internal int[] _aKeyGlobalIdx = new int[0];
    internal float[] _aKeyTimes = new float[0];
    internal float[] _aKeyVals = new float[0];
    internal int[] _aKeyInterp = new int[0];
    internal float[] _aKeyP0 = new float[0];
    internal float[] _aKeyP1 = new float[0];
    internal float[] _aKeyP2 = new float[0];
    internal float[] _aKeyP3 = new float[0];
    internal bool[] _aKeySel = new bool[0];

    internal float[] _aEvTimes = new float[0];
    internal string[] _aEvNames = new string[0];

    internal CustomDrawElement _animEasingCanvas;
    internal TextBlock _animEasingHeaderText;
    internal TextBlock _animEasingValuesText;
    internal Button _btnEaseLinear;
    internal Button _btnEaseCubicOut;
    internal Button _btnEaseInOut;
    internal Button _btnEaseBackOut;
    internal Button _btnEaseSpring;
    internal Border _animSpringPanel;
    internal TextBox _animSpringStiffBox;
    internal TextBox _animSpringDampBox;
    internal TextBox _animSpringMassBox;
    internal Button _btnAnimSpringApply;

    internal int _aEaseInterp = 2;
    internal float _aEaseP0 = 0.22f;
    internal float _aEaseP1 = 1.00f;
    internal float _aEaseP2 = 0.36f;
    internal float _aEaseP3 = 1.00f;
    internal float _aSpringStiff = 0.0f;
    internal float _aSpringDamp = 0.0f;
    internal float _aSpringMass = 1.0f;
    internal int _aActiveTrackGlobalIdx = -1;
    internal int _aActiveKeyGlobalIdx = -1;

    internal int _aEaseDragHandle = 0; // 0 none, 1 p0/p1, 2 p2/p3
    internal bool _aTimelineScrubbing = false;
    internal bool _aKeyDragging = false;
    internal bool _aKeyDragMoved = false;
    internal string _aKeyDragSpec = "";
    internal float _aKeyDragStartT = 0.0f;
    internal float[] _aKeyDragOrigTimes = new float[0];
    internal float _animViewStart = 0.0f;
    internal float _animViewEnd = 1.0f;
    internal bool _animViewInitialized = false;
    internal float _animViewLastDur = -1.0f;
    internal float _animXamlLeftW = 308.0f;
    internal string _lastSyncedAnimDocKind = "";
    internal float _animLeftW = 296.0f;
    internal float _animRightW = 238.0f;

    public void InitMotionAndAnimationDeckFields() {
        this._motionStageMode = "design";
        this._motionZoomPct = 100.0f;
        this._motionIkPoseEnabled = false;
        this._motionHitboxEnabled = false;
        this._motionOnionSkinEnabled = false;
        this._motionLiveBackdropEnabled = false;
        this._motionLiveBackdropLabel = "OFF";
        this._motionArtboardW = 512.0f;
        this._motionArtboardH = 512.0f;
        this._motionActiveTool = "select";
        this._lastMotionStageChromeSig = "";
        this._lastMotionHierSig = "";
        this._motionRigNodeContextMenu = null;
        this._motionRailButtons = new Button[0];
        this._motionRailIds = new string[0];

        this._seqStageClipName = "Cutscene";
        this._seqStageCamLocked = false;
        this._seqStagePlaying = false;

        this._motionHierArtboardTitle = "Artboard";
        this._motionHierArtW = 512.0f;
        this._motionHierArtH = 512.0f;
        this._mHierIds = new int[0];
        this._mHierParents = new int[0];
        this._mHierNames = new string[0];
        this._mHierKinds = new string[0];
        this._mHierHasIk = new bool[0];
        this._mHierHasCol = new bool[0];
        this._mHierHidden = new bool[0];
        this._mHierSelected = new bool[0];
        this._mHierCollapsed = new Dictionary<int, bool>();
        this._mHierLocked = new Dictionary<int, bool>();
        this._mHierItemHeaders = new UIElement[0];
        this._mHierItemIds = new int[0];
        this._mHierTreeItems = new TreeViewItem[0];
        this._mHierTreeLabels = new TextBlock[0];
        this._motionRigQuickAddMenu = null;
        this._mHierDragCandId = -999999;
        this._mHierDragActive = false;
        this._mHierDropTargetId = -999999;

        this._animSmName = "StateMachine";
        this._animSmLayerName = "Base";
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
        this._mSmSelectedStateId = "";
        this._mSmClipNames = new string[0];
        this._mSmActiveClipIdx = 0;

        this._mSmDragNode = false;
        this._mSmDragNodeId = "";
        this._mSmDragOffX = 0.0f;
        this._mSmDragOffY = 0.0f;
        this._mSmDragOrigX = 0.0f;
        this._mSmDragOrigY = 0.0f;
        this._mSmNodeObjects = new NodeGraphNodeData[0];
        this._mSmWiring = false;
        this._mSmWireFromId = "";
        this._mSmWireX1 = 0.0f;
        this._mSmWireY1 = 0.0f;
        this._mSmPanning = false;
        this._mSmPanStartX = 0.0f;
        this._mSmPanStartY = 0.0f;
        this._mSmPanOriginX = 0.0f;
        this._mSmPanOriginY = 0.0f;

        this._animHasSceneSeq = false;
        this._animCurveView = false;
        this._animShowFrames = true;
        this._animTimelineMode = "";
        this._animClipName = "";
        this._animCurTime = 0.0f;
        this._animDuration = 1.0f;
        this._animPlaying = false;
        this._animRec = false;
        this._animStatusSummary = "";

        this._aTrLocalIdx = new int[0];
        this._aTrGlobalIdx = new int[0];
        this._aTrLabels = new string[0];
        this._aTrActive = new bool[0];
        this._aTrStiff = new float[0];
        this._aTrDamp = new float[0];
        this._aTrMass = new float[0];

        this._aKeyTrIdx = new int[0];
        this._aKeyLocalIdx = new int[0];
        this._aKeyGlobalIdx = new int[0];
        this._aKeyTimes = new float[0];
        this._aKeyVals = new float[0];
        this._aKeyInterp = new int[0];
        this._aKeyP0 = new float[0];
        this._aKeyP1 = new float[0];
        this._aKeyP2 = new float[0];
        this._aKeyP3 = new float[0];
        this._aKeySel = new bool[0];
        this._aEvTimes = new float[0];
        this._aEvNames = new string[0];

        this._aEaseInterp = 2;
        this._aEaseP0 = 0.22f;
        this._aEaseP1 = 1.00f;
        this._aEaseP2 = 0.36f;
        this._aEaseP3 = 1.00f;
        this._aSpringStiff = 0.0f;
        this._aSpringDamp = 0.0f;
        this._aSpringMass = 1.0f;
        this._aActiveTrackGlobalIdx = -1;
        this._aActiveKeyGlobalIdx = -1;
        this._aEaseDragHandle = 0;
        this._aTimelineScrubbing = false;
        this._animXamlLeftW = 308.0f;
        this._animLeftW = 296.0f;
        this._animRightW = 238.0f;
    }

    internal void StyleFlatButton(Button b) {
        if (b == null) { return; }
        b.CornerRadius = new CornerRadius(4.0f);
        b.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(b, "Theme.BgSurface");
        this.BindThemeBorder(b, "Theme.Border");
        this.BindThemeForeground(b, "Theme.TextSecondary");
        this.MarkButtonLocalChrome(b);
    }

    internal void StyleActionToggleButton(Button b, bool active) {
        if (b == null) { return; }
        b.CornerRadius = new CornerRadius(3.5f);
        b.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(b, active ? "Theme.BgToggleActive" : "Theme.BgInput");
        this.BindThemeBorder(b, active ? "Theme.BorderToggleActive" : "Theme.BorderSubtle");
        this.BindThemeForeground(b, active ? "Theme.TextPrimary" : "Theme.TextSecondary");
        this.MarkButtonLocalChrome(b);
    }

    // -------------------------------------------------------------------------
    // 1. .amob Native Document Stage (PaneRootMotionStage)
    // -------------------------------------------------------------------------
    public Border BuildMotionStagePane() {
        var self = this;
        var root = new Border();
        root.Name = "PaneRootMotionStage";
        this.BindThemeBackground(root, "Theme.BgDeep");

        var layout = new Grid();
        layout.SetRowDefinitions("32,*");

        // Row 0: Orthogonal Motion Stage Top Bar (32px)
        var bar = new Border();
        bar.Name = "MotionToolStrip";
        bar.Height = 32.0f;
        bar.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        bar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(bar, "Theme.BgHeader");
        this.BindThemeBorder(bar, "Theme.Border");
        UIElement.SetGridRow(bar, 0);

        var barGrid = new Grid();
        barGrid.SetColumnDefinitions("Auto,*,Auto");

        var leftRow = new StackPanel();
        leftRow.Orientation = Orientation.Horizontal;
        leftRow.Spacing = 5.0f;
        leftRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(leftRow, 0);

        var segWrap = new Border();
        segWrap.CornerRadius = new CornerRadius(4.0f);
        segWrap.BorderThickness = new Thickness(1.0f);
        segWrap.Padding = new Thickness(2.0f);
        this.BindThemeBackground(segWrap, "Theme.BgToolbarGroup");
        this.BindThemeBorder(segWrap, "Theme.Border");

        var segRow = new StackPanel();
        segRow.Orientation = Orientation.Horizontal;
        segRow.Spacing = 2.0f;

        this._btnMotionModeDesign = new Button();
        this._btnMotionModeDesign.Height = 22.0f;
        this._btnMotionModeDesign.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnMotionModeDesign.SetContent(this.LocText("ModeDesign", "Design"));
        this._btnMotionModeDesign.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "design"));
        };

        this._btnMotionModeAnimate = new Button();
        this._btnMotionModeAnimate.Height = 22.0f;
        this._btnMotionModeAnimate.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnMotionModeAnimate.SetContent(this.LocText("ModeAnimate", "Animate"));
        this._btnMotionModeAnimate.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "animate"));
        };
        segRow.AddChild(this._btnMotionModeDesign);
        segRow.AddChild(this._btnMotionModeAnimate);
        segWrap.Child = segRow;
        leftRow.AddChild(segWrap);

        this._btnMotionZoom = this.MakeDropdownButton("100%", this.LocText("TipMotionZoom", "Motion Stage Zoom (Wheel to Zoom-to-Cursor, MMB/RMB Drag to Pan)"), "Theme.BgInput", "Theme.TextSecondary");
        this._btnMotionZoom.Height = 22.0f;
        this._btnMotionZoom.MinWidth = 58.0f;
        this.BuildMotionZoomPopup();
        this._btnMotionZoom.Click += (object s, RoutedEventArgs e) => {
            if (self._motionZoomPopup != null) {
                self._motionZoomPopup.IsOpen = !self._motionZoomPopup.IsOpen;
            }
        };
        leftRow.AddChild(this._btnMotionZoom);

        this._btnMotionIkPose = new Button();
        this._btnMotionIkPose.Height = 22.0f;
        this._btnMotionIkPose.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnMotionIkPose, "ik", "BtnIkPose", "IK Pose", "Theme.Purple", "Theme.TextSecondary", 11.5f);
        this._btnMotionIkPose.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_toggle_ik_mode", "");
        };
        leftRow.AddChild(this._btnMotionIkPose);

        this._btnMotionHitbox = new Button();
        this._btnMotionHitbox.Height = 22.0f;
        this._btnMotionHitbox.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnMotionHitbox, "collider_2d", "BtnHitbox", "Hitbox", "Theme.Warning", "Theme.TextSecondary", 11.5f);
        this._btnMotionHitbox.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_toggle_hitbox_overlay", "");
        };
        leftRow.AddChild(this._btnMotionHitbox);

        this._btnMotionOnion = new Button();
        this._btnMotionOnion.Height = 22.0f;
        this._btnMotionOnion.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnMotionOnion, "onion", "BtnOnionSkin", "Onion", "Theme.Info", "Theme.TextSecondary", 11.5f);
        this._btnMotionOnion.Click += (object s, RoutedEventArgs e) => {
            self._motionOnionSkinEnabled = !self._motionOnionSkinEnabled;
            self.RefreshMotionStageChrome();
            self.DispatchCommand("motion_toggle_onion_skin", "");
            if (self.MotionViewport != null) { self.MotionViewport.InvalidateGizmos(); }
        };
        leftRow.AddChild(this._btnMotionOnion);

        this._btnMotionSave = new Button();
        this._btnMotionSave.Height = 22.0f;
        this._btnMotionSave.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnMotionSave.Visibility = Visibility.Collapsed;
        this.SetDualIconButtonContent(this._btnMotionSave, "save", "BtnMotionSave", "Save", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnMotionSave.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_save", "");
        };
        leftRow.AddChild(this._btnMotionSave);

        var rightRow = new StackPanel();
        rightRow.Orientation = Orientation.Horizontal;
        rightRow.Spacing = 4.0f;
        rightRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightRow, 2);

        this._motionStageDimText = new TextBlock();
        this._motionStageDimText.FontSize = 11.0f;
        this._motionStageDimText.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._motionStageDimText.VerticalAlignment = VerticalAlignment.Center;
        this._motionStageDimText.Text = "512×512";
        this._motionStageDimText.Visibility = Visibility.Collapsed;
        this.BindThemeForeground(this._motionStageDimText, "Theme.TextMuted");
        rightRow.AddChild(this._motionStageDimText);

        this._btnMotionDesignDataPreset = this.MakeDropdownButton("Data: Default", "Switch Non-Destructive Motion Design Data Preset", "Theme.BgInput", "Theme.TextSecondary");
        this._btnMotionDesignDataPreset.Height = 22.0f;
        this._btnMotionDesignDataPreset.Click += (object s, RoutedEventArgs e) => {
            self.OpenDesignDataPresetMenu(self._btnMotionDesignDataPreset);
        };
        rightRow.AddChild(this._btnMotionDesignDataPreset);

        this._btnMotionLiveBackdrop = new Button();
        this._btnMotionLiveBackdrop.Height = 22.0f;
        this._btnMotionLiveBackdrop.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnMotionLiveBackdrop, "scene", "BtnLiveBackdrop", "Live Backdrop", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnMotionLiveBackdrop.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.enabled", self._motionLiveBackdropEnabled ? "0" : "1");
            self.DispatchCommand("toggle_live_backdrop", enc);
        };
        rightRow.AddChild(this._btnMotionLiveBackdrop);

        rightRow.AddChild(this.MakeToolbarSeparator());

        this._btnMotionSplitScript = new Button();
        this._btnMotionSplitScript.Height = 22.0f;
        this._btnMotionSplitScript.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnMotionSplitScript, "script_rs", "BtnSplitRs", "Split .rs", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnMotionSplitScript.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("toggle_split_rs", "");
        };
        rightRow.AddChild(this._btnMotionSplitScript);

        barGrid.AddChild(leftRow);
        barGrid.AddChild(rightRow);
        bar.Child = barGrid;

        // Row 1: Motion Viewport Canvas + Floating Vertical 36px Creation Rail
        var canvasHost = new Grid();
        UIElement.SetGridRow(canvasHost, 1);

        this.MotionViewport = new ViewportSurface();
        this.MotionViewport.Name = "MotionViewport";
        this.MotionViewport.Focusable = true;
        this.MotionViewport.FlowDirection = "LeftToRight";
        this.MotionViewport.TextureUri = "viewport://motion_main";
        this.MotionViewport.OverlayBadgeText = "Motion Artboard";
        this.MotionViewport.ViewportPointerDown += (object s, ViewportInputEventArgs e) => {
            self.OnMotionViewportPointerDown(e);
        };
        this.MotionViewport.ViewportPointerMove += (object s, ViewportInputEventArgs e) => {
            self.OnMotionViewportPointerMove(e);
        };
        this.MotionViewport.ViewportPointerUp += (object s, ViewportInputEventArgs e) => {
            self.OnMotionViewportPointerUp(e);
        };
        this.MotionViewport.ViewportWheel += (object s, ViewportInputEventArgs e) => {
            self.OnMotionViewportWheel(e);
        };
        this.MotionViewport.MouseMiddleButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnMotionViewportMiddleDown(e);
        };
        this.MotionViewport.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnMotionViewportMiddleUp(e);
        };
        this.MotionViewport.KeyDown += (object s, KeyEventArgs e) => {
            self.OnMotionViewportKeyDown(e);
        };
        canvasHost.AddChild(this.MotionViewport);

        var railCard = new Border();
        railCard.Name = "MotionLeftToolRail";
        railCard.Width = 36.0f;
        railCard.HorizontalAlignment = HorizontalAlignment.Left;
        railCard.VerticalAlignment = VerticalAlignment.Top;
        railCard.Margin = new Thickness(10.0f, 10.0f, 0.0f, 0.0f);
        railCard.Padding = new Thickness(3.0f);
        railCard.CornerRadius = new CornerRadius(6.0f);
        railCard.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(railCard, "Theme.OverlayBg");
        this.BindThemeBorder(railCard, "Theme.BorderPopup");

        var railStack = new StackPanel();
        railStack.Orientation = Orientation.Vertical;
        railStack.Spacing = 3.0f;
        railStack.HorizontalAlignment = HorizontalAlignment.Center;

        this._motionRailButtons = new Button[0];
        this._motionRailIds = new string[0];
        this._motionRailTipKeys = new string[0];
        this._motionRailTipFallbacks = new string[0];
        string[] toolIds = new string[8];
        toolIds[0] = "select"; toolIds[1] = "bone"; toolIds[2] = "ik"; toolIds[3] = "pen";
        toolIds[4] = "mesh"; toolIds[5] = "weight"; toolIds[6] = "physics"; toolIds[7] = "hitbox";
        string[] toolIcons = new string[8];
        toolIcons[0] = "cursor"; toolIcons[1] = "bone"; toolIcons[2] = "ik"; toolIcons[3] = "pen";
        toolIcons[4] = "mesh"; toolIcons[5] = "weight"; toolIcons[6] = "physics"; toolIcons[7] = "collider_2d";
        string[] toolTipKeys = new string[8];
        toolTipKeys[0] = "TipMotionToolSelect"; toolTipKeys[1] = "TipMotionToolBone";
        toolTipKeys[2] = "TipMotionToolIk"; toolTipKeys[3] = "TipMotionToolPen";
        toolTipKeys[4] = "TipMotionToolMesh"; toolTipKeys[5] = "TipMotionToolWeight";
        toolTipKeys[6] = "TipMotionToolPhysics"; toolTipKeys[7] = "TipMotionToolHitbox";
        string[] toolTips = new string[8];
        toolTips[0] = "Select & Pose Tool (V)";
        toolTips[1] = "Create / Translate Bone (B)";
        toolTips[2] = "IK Target & Constraint (I)";
        toolTips[3] = "Vector Pen / Path (P)";
        toolTips[4] = "Mesh Deform Cage (M)";
        toolTips[5] = "Vertex Weight Paint (W)";
        toolTips[6] = "Spring Physics Bone (S)";
        toolTips[7] = "Hitbox / Hurtbox Collider (C)";

        for (int ti = 0; ti < toolIds.Length; ti += 1) {
            string tid = toolIds[ti];
            string ticon = toolIcons[ti];
            string tkey = toolTipKeys[ti];
            string ttip = toolTips[ti];
            var tb = new Button();
            tb.Width = 28.0f;
            tb.Height = 28.0f;
            tb.Padding = new Thickness(0.0f);
            tb.SetToolTip(this.LocText(tkey, ttip));
            this.SetPureIconButtonContent(tb, ticon, "Theme.TextSecondary", 13.0f);
            tb.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("motion_set_tool", self.EncodePayloadPair("textPayload", tid));
            };
            this._motionRailIds.Push(tid);
            this._motionRailButtons.Push(tb);
            this._motionRailTipKeys.Push(tkey);
            this._motionRailTipFallbacks.Push(ttip);
            railStack.AddChild(tb);
        }
        railCard.Child = railStack;
        canvasHost.AddChild(railCard);

        layout.AddChild(bar);
        layout.AddChild(canvasHost);
        root.Child = layout;
        this.PaneRootMotionStage = root;
        this.RefreshMotionStageChrome();
        return root;
    }

    internal void BuildMotionZoomPopup() {
        var self = this;
        this._motionZoomPopup = new Popup();
        this._motionZoomPopup.PlacementTarget = this._btnMotionZoom;
        this._motionZoomPopup.Placement = "Bottom";
        this._motionZoomPopup.StaysOpen = false;

        var box = new Border();
        box.Padding = new Thickness(4.0f);
        this.StyleFloatingOverlaySurface(box, 6.0f);

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 2.0f;

        float[] pcts = new float[6];
        pcts[0] = 50.0f; pcts[1] = 75.0f; pcts[2] = 100.0f; pcts[3] = 150.0f; pcts[4] = 200.0f; pcts[5] = -1.0f;
        string[] lbls = new string[6];
        lbls[0] = "50%"; lbls[1] = "75%"; lbls[2] = "100%"; lbls[3] = "150%"; lbls[4] = "200%"; lbls[5] = "Fit";

        for (int i = 0; i < pcts.Length; i += 1) {
            float pVal = pcts[i];
            string pLbl = lbls[i];
            var b = new Button();
            b.Height = 22.0f;
            b.Width = 76.0f;
            b.HorizontalContentAlignment = HorizontalAlignment.Left;
            b.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
            b.SetContent(pLbl);
            this.StyleFlatButton(b);
            b.Click += (object s, RoutedEventArgs e) => {
                if (self._motionZoomPopup != null) { self._motionZoomPopup.IsOpen = false; }
                string payload = pVal < 0.0f
                    ? self.EncodePayloadPair("textPayload", "fit")
                    : self.EncodePayloadPair("floatVal", self.FloatToStr(pVal));
                self.DispatchCommand("motion_set_zoom", payload);
            };
            col.AddChild(b);
        }
        box.Child = col;
        this._motionZoomPopup.Child = box;
    }

    private void MotionViewportNormalizeScreen(float sx, float sy, ref float nx, ref float ny) {
        if (this.MotionViewport == null) { nx = 0.5f; ny = 0.5f; return; }
        float lx = sx;
        float ly = sy;
        if (ParseUtil.IsValidHandle(this.MotionViewport.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this.MotionViewport.__nativeHandle, sx, sy, 0);
            ly = Visual_ScreenToLocal(this.MotionViewport.__nativeHandle, sx, sy, 1);
        }
        float vw = this.MotionViewport.ActualWidth > 1.0f ? this.MotionViewport.ActualWidth : 640.0f;
        float vh = this.MotionViewport.ActualHeight > 1.0f ? this.MotionViewport.ActualHeight : 480.0f;
        nx = Math.Clampf(lx / vw, 0.0f, 1.0f);
        ny = Math.Clampf(ly / vh, 0.0f, 1.0f);
    }

    public void OnMotionViewportMiddleDown(MouseButtonEventArgs e) {
        if (e == null || this.MotionViewport == null) { return; }
        if (this._motionVpActiveButton == 2) { return; }
        this._lastInteractedPaneId = "document_stage";
        if (!this.IsTextInputFocused()) { this.MotionViewport.Focus(); }
        this.MotionViewport.CaptureMouse();
        this._motionVpActiveButton = 2;
        float nx = 0.5f;
        float ny = 0.5f;
        this.MotionViewportNormalizeScreen(e.X, e.Y, ref nx, ref ny);
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(nx))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(ny))
            + this.EncodePayloadPair("button", "2")
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("hasPointer", "1")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("motion_viewport_pointer_down", payload);
        e.Handled = true;
    }

    public void OnMotionViewportMiddleUp(MouseButtonEventArgs e) {
        if (e == null || this.MotionViewport == null) { return; }
        if (this._motionVpActiveButton != 2) { return; }
        this.MotionViewport.ReleaseMouseCapture();
        this._motionVpActiveButton = -1;
        float nx = 0.5f;
        float ny = 0.5f;
        this.MotionViewportNormalizeScreen(e.X, e.Y, ref nx, ref ny);
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(nx))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(ny))
            + this.EncodePayloadPair("button", "2")
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("hasPointer", "1")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("motion_viewport_pointer_up", payload);
        e.Handled = true;
    }

    public void OnMotionViewportPointerDown(ViewportInputEventArgs e) {
        if (e == null) { return; }
        this._lastInteractedPaneId = "document_stage";
        if (this.MotionViewport != null && !this.IsTextInputFocused()) {
            this.MotionViewport.Focus();
        }
        int effBtn = (e.Button == 0 && this._motionSpaceHeld) ? 2 : e.Button;
        this._motionVpActiveButton = effBtn;
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("button", EditorMath.IntToStr(effBtn))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("hasPointer", "1")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("motion_viewport_pointer_down", payload);
    }

    public void OnMotionViewportKeyDown(KeyEventArgs e) {
        if (e == null || e.Handled || this.IsTextInputFocused()) { return; }
        if (e.Key == KeyCode.Space && !KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl())) {
            this._motionSpaceHeld = true;
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.F2) {
            int selId = this.SelectedMotionHierarchyNodeId();
            if (selId >= 0) {
                this.BeginMotionNodeRename(selId);
                e.Handled = true;
                return;
            }
        }
        if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()) ||
            KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt()) ||
            KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift())) {
            return;
        }
        string nextTool = "";
        if (e.Key == KeyCode.V) { nextTool = "select"; }
        else if (e.Key == KeyCode.B) { nextTool = "bone"; }
        else if (e.Key == KeyCode.I) { nextTool = "ik"; }
        else if (e.Key == KeyCode.P) { nextTool = "pen"; }
        else if (e.Key == KeyCode.M) { nextTool = "mesh"; }
        else if (e.Key == KeyCode.W) { nextTool = "weight"; }
        else if (e.Key == KeyCode.S) { nextTool = "physics"; }
        else if (e.Key == KeyCode.C) { nextTool = "hitbox"; }
        if (nextTool.Length > 0) {
            this._motionActiveTool = nextTool;
            this.RefreshMotionStageChrome();
            this.DispatchCommand("motion_set_tool", this.EncodePayloadPair("textPayload", nextTool));
            e.Handled = true;
        }
    }

    public void HostSetMotionOnionSkin(bool enabled) {
        this._motionOnionSkinEnabled = enabled;
        this.RefreshMotionStageChrome();
        if (this.MotionViewport != null) { this.MotionViewport.InvalidateGizmos(); }
    }

    public bool IsMotionOnionSkinEnabled() {
        return this._motionOnionSkinEnabled;
    }

    public void OnMotionViewportPointerMove(ViewportInputEventArgs e) {
        if (e == null) { return; }
        int btn = this._motionVpActiveButton >= 0 ? this._motionVpActiveButton : e.Button;
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("button", EditorMath.IntToStr(btn))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("hasPointer", "1")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("motion_viewport_pointer_move", payload);
    }

    public void OnMotionViewportPointerUp(ViewportInputEventArgs e) {
        if (e == null) { return; }
        int btn = e.Button;
        if (this._motionVpActiveButton == btn || btn == 0 || btn == 1 || btn == 2) {
            this._motionVpActiveButton = -1;
        }
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("button", EditorMath.IntToStr(btn))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("hasPointer", "1")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("motion_viewport_pointer_up", payload);
    }

    public void OnMotionViewportWheel(ViewportInputEventArgs e) {
        if (e == null) { return; }
        float d = e.WheelDelta;
        float normDelta = Math.Absf(d) >= 20.0f ? (d / 120.0f) : d;
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("wheelDelta", this.FloatToStr(normDelta))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("hasPointer", "1")
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("motion_viewport_wheel", payload);
    }

    public void HostSetMotionStageState(string modeTag, float zoomPct, bool ikPose, bool showHitboxes, bool liveBackdrop, string backdropLabel, float artW, float artH) {
        this._motionStageMode = (modeTag == "animate") ? "animate" : "design";
        this._motionZoomPct = zoomPct > 5.0f ? zoomPct : 100.0f;
        this._motionIkPoseEnabled = ikPose;
        this._motionHitboxEnabled = showHitboxes;
        this._motionLiveBackdropEnabled = liveBackdrop;
        this._motionLiveBackdropLabel = (backdropLabel != null && backdropLabel.Length > 0) ? backdropLabel : (liveBackdrop ? "HUD" : "OFF");
        this._motionArtboardW = artW > 1.0f ? artW : 512.0f;
        this._motionArtboardH = artH > 1.0f ? artH : 512.0f;
        this.RefreshMotionStageChrome();
    }

    public void HostSetMotionActiveTool(string toolId) {
        this._motionActiveTool = (toolId != null && toolId.Length > 0) ? toolId : "select";
        this.RefreshMotionStageChrome();
    }

    public string HostGetMotionZoomLabel() {
        return EditorMath.IntToStr(EditorMath.RoundToInt(this._motionZoomPct)) + "%";
    }

    public string HostGetMotionHitboxLabel() {
        return this.LocText("BtnHitbox", "Hitbox");
    }

    internal void RefreshMotionStageChrome() {
        bool isAnim = (this._motionStageMode == "animate");
        int zoomInt = EditorMath.RoundToInt(this._motionZoomPct);
        int awInt = EditorMath.RoundToInt(this._motionArtboardW);
        int ahInt = EditorMath.RoundToInt(this._motionArtboardH);
        string designLoc = this.LocText("ModeDesign", "Design");
        string sig = this._motionStageMode + "|" + EditorMath.IntToStr(zoomInt)
            + "|" + (this._motionIkPoseEnabled ? "1" : "0")
            + "|" + (this._motionHitboxEnabled ? "1" : "0")
            + "|" + (this._motionOnionSkinEnabled ? "1" : "0")
            + "|" + (this._motionLiveBackdropEnabled ? "1" : "0")
            + "|" + (this._splitRsActive ? "1" : "0")
            + "|" + EditorMath.IntToStr(awInt) + "x" + EditorMath.IntToStr(ahInt)
            + "|" + this._motionActiveTool + "|" + designLoc;
        if (this._lastMotionStageChromeSig == sig) {
            return;
        }
        this._lastMotionStageChromeSig = sig;
        if (this._btnMotionModeDesign != null) {
            this.StyleActionToggleButton(this._btnMotionModeDesign, !isAnim);
            this._btnMotionModeDesign.SetContent(this.LocText("ModeDesign", "Design"));
        }
        if (this._btnMotionModeAnimate != null) {
            this.StyleActionToggleButton(this._btnMotionModeAnimate, isAnim);
            this._btnMotionModeAnimate.SetContent(this.LocText("ModeAnimate", "Animate"));
        }
        if (this._btnMotionZoom != null) {
            this.SetDropdownButtonLabel(
                this._btnMotionZoom,
                EditorMath.IntToStr(EditorMath.RoundToInt(this._motionZoomPct)) + "%",
                "Theme.TextSecondary");
        }
        if (this._btnMotionIkPose != null) {
            this.StyleActionToggleButton(this._btnMotionIkPose, this._motionIkPoseEnabled);
            this.SetDualIconButtonContent(
                this._btnMotionIkPose,
                "ik",
                "BtnIkPose",
                "IK",
                "Theme.Purple",
                this._motionIkPoseEnabled ? "Theme.TextPrimary" : "Theme.TextSecondary",
                11.5f);
        }
        if (this._btnMotionHitbox != null) {
            this.StyleActionToggleButton(this._btnMotionHitbox, this._motionHitboxEnabled);
            this.SetDualIconButtonContent(
                this._btnMotionHitbox,
                "collider_2d",
                "BtnHitbox",
                "Hitbox",
                "Theme.Warning",
                this._motionHitboxEnabled ? "Theme.TextPrimary" : "Theme.TextSecondary",
                11.5f);
        }
        if (this._btnMotionOnion != null) {
            this.StyleActionToggleButton(this._btnMotionOnion, this._motionOnionSkinEnabled);
            this.SetDualIconButtonContent(
                this._btnMotionOnion,
                "onion",
                "BtnOnionSkin",
                "Onion",
                "Theme.Info",
                this._motionOnionSkinEnabled ? "Theme.TextPrimary" : "Theme.TextSecondary",
                11.5f);
        }
        if (this._btnMotionSave != null) {
            this.StyleFlatButton(this._btnMotionSave);
            this._btnMotionSave.Visibility = Visibility.Collapsed;
        }
        if (this._btnMotionLiveBackdrop != null) {
            this.StyleActionToggleButton(this._btnMotionLiveBackdrop, this._motionLiveBackdropEnabled);
            string bdLbl = this.LocText("BtnLiveBackdrop", "Backdrop");
            this.SetIconChipContent(
                this._btnMotionLiveBackdrop,
                "scene",
                bdLbl,
                "Theme.AccentHover",
                this._motionLiveBackdropEnabled ? "Theme.TextPrimary" : "Theme.TextSecondary",
                11.5f);
        }
        if (this._btnMotionSplitScript != null) {
            this.StyleActionToggleButton(this._btnMotionSplitScript, this._splitRsActive);
            this.SetDualIconButtonContent(
                this._btnMotionSplitScript,
                "script_rs",
                "BtnSplitRs",
                "Split .rs",
                "Theme.AccentHover",
                this._splitRsActive ? "Theme.TextPrimary" : "Theme.TextSecondary",
                11.5f);
        }
        if (this._motionStageDimText != null) {
            this._motionStageDimText.Text = EditorMath.IntToStr(EditorMath.RoundToInt(this._motionArtboardW))
                + "×" + EditorMath.IntToStr(EditorMath.RoundToInt(this._motionArtboardH));
        }
        if (this.MotionViewport != null) {
            this.MotionViewport.OverlayBadgeText = (isAnim ? "Animate" : "Design")
                + " | " + this._motionActiveTool
                + " | " + EditorMath.IntToStr(EditorMath.RoundToInt(this._motionArtboardW))
                + "x" + EditorMath.IntToStr(EditorMath.RoundToInt(this._motionArtboardH));
        }
        string[] icons = new string[8];
        icons[0] = "cursor"; icons[1] = "bone"; icons[2] = "ik"; icons[3] = "pen";
        icons[4] = "mesh"; icons[5] = "weight"; icons[6] = "physics"; icons[7] = "collider_2d";
        for (int i = 0; i < this._motionRailButtons.Length; i += 1) {
            Button tb = this._motionRailButtons[i];
            if (tb == null) { continue; }
            bool act = this._motionRailIds[i] == this._motionActiveTool;
            string ic = i < icons.Length ? icons[i] : "cursor";
            this.StyleRestrainedTogglePill(tb, act, true);
            this.SetPureIconButtonContent(tb, ic, act ? "Theme.AccentHover" : "Theme.TextSecondary", 13.0f);
            if (this._motionRailTipKeys != null && i < this._motionRailTipKeys.Length) {
                tb.SetToolTip(this.LocText(this._motionRailTipKeys[i], this._motionRailTipFallbacks[i]));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. .aseq Clean Cutscene Preview Stage (PaneRootSequencerStage)
    // -------------------------------------------------------------------------
    public Border BuildSequencerStagePane() {
        var self = this;
        var root = new Border();
        root.Name = "PaneRootSequencerStage";
        this.BindThemeBackground(root, "Theme.BgDeep");

        var layout = new Grid();
        layout.SetRowDefinitions("32,*");

        var bar = new Border();
        bar.Height = 32.0f;
        bar.Padding = new Thickness(10.0f, 2.0f, 10.0f, 2.0f);
        bar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(bar, "Theme.BgHeader");
        this.BindThemeBorder(bar, "Theme.Border");
        UIElement.SetGridRow(bar, 0);

        var row = new Grid();
        row.SetColumnDefinitions("*,Auto");

        this._seqStageClipLabel = new TextBlock();
        this._seqStageClipLabel.FontSize = 12.0f;
        this._seqStageClipLabel.FontWeight = "SemiBold";
        this._seqStageClipLabel.VerticalAlignment = VerticalAlignment.Center;
        this._seqStageClipLabel.Text = this.LocText("LblCutscenePreview", "Cutscene Preview");
        this.BindThemeForeground(this._seqStageClipLabel, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._seqStageClipLabel, 0);

        var rightBtns = new StackPanel();
        rightBtns.Orientation = Orientation.Horizontal;
        rightBtns.Spacing = 6.0f;
        rightBtns.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightBtns, 1);

        this._btnSeqCamLock = new Button();
        this._btnSeqCamLock.Height = 22.0f;
        this._btnSeqCamLock.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnSeqCamLock, "lock", "BtnLockCamera", "Lock Camera", "Theme.Warning", "Theme.TextSecondary", 11.5f);
        this._btnSeqCamLock.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("seq_toggle_cam_lock", "");
        };
        rightBtns.AddChild(this._btnSeqCamLock);

        this._btnSeqPlayStop = new Button();
        this._btnSeqPlayStop.Height = 22.0f;
        this._btnSeqPlayStop.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnSeqPlayStop, "play", "BtnPlay", "Play", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnSeqPlayStop.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand(self._seqStagePlaying ? "seq_stop" : "seq_play", "");
        };
        rightBtns.AddChild(this._btnSeqPlayStop);

        rightBtns.AddChild(this.MakeToolbarSeparator());

        this._btnSeqSplitScript = new Button();
        this._btnSeqSplitScript.Height = 22.0f;
        this._btnSeqSplitScript.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnSeqSplitScript, "script_rs", "BtnSplitRs", "Split .rs", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnSeqSplitScript.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("toggle_split_rs", "");
        };
        rightBtns.AddChild(this._btnSeqSplitScript);

        row.AddChild(this._seqStageClipLabel);
        row.AddChild(rightBtns);
        bar.Child = row;

        this.SequencerViewport = new ViewportSurface();
        this.SequencerViewport.Name = "SequencerViewport";
        this.SequencerViewport.FlowDirection = "LeftToRight";
        this.SequencerViewport.TextureUri = "viewport://sequencer_main";
        this.SequencerViewport.OverlayBadgeText = "Cutscene Preview";
        UIElement.SetGridRow(this.SequencerViewport, 1);

        layout.AddChild(bar);
        layout.AddChild(this.SequencerViewport);
        root.Child = layout;
        this.PaneRootSequencerStage = root;
        this.RefreshSequencerStageChrome();
        return root;
    }

    public void HostSetSequencerStageState(string clipName, bool camLocked, bool isPlaying) {
        this._seqStageClipName = (clipName != null && clipName.Length > 0) ? clipName : "Cutscene";
        this._seqStageCamLocked = camLocked;
        this._seqStagePlaying = isPlaying;
        this.RefreshSequencerStageChrome();
    }

    internal void RefreshSequencerStageChrome() {
        if (this._seqStageClipLabel != null) {
            this._seqStageClipLabel.Text = this.LocText("LblCutscenePreview", "Cutscene Preview")
                + " — " + this._seqStageClipName;
        }
        if (this._btnSeqCamLock != null) {
            this.StyleActionToggleButton(this._btnSeqCamLock, this._seqStageCamLocked);
            this.SetDualIconButtonContent(
                this._btnSeqCamLock,
                "lock",
                "BtnLockCamera",
                "Lock Camera",
                this._seqStageCamLocked ? "Theme.TextOnAccent" : "Theme.Warning",
                this._seqStageCamLocked ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                11.5f);
        }
        if (this._btnSeqPlayStop != null) {
            this.StyleActionToggleButton(this._btnSeqPlayStop, this._seqStagePlaying);
            this.SetDualIconButtonContent(
                this._btnSeqPlayStop,
                this._seqStagePlaying ? "stop" : "play",
                this._seqStagePlaying ? "BtnStop" : "BtnPlay",
                this._seqStagePlaying ? "Stop" : "Play",
                this._seqStagePlaying ? "Theme.TextOnAccent" : "Theme.Success",
                this._seqStagePlaying ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                11.5f);
        }
        if (this._btnSeqSplitScript != null) {
            this.StyleActionToggleButton(this._btnSeqSplitScript, this._splitRsActive);
            this.SetDualIconButtonContent(
                this._btnSeqSplitScript,
                "script_rs",
                "BtnSplitRs",
                "Split .rs",
                this._splitRsActive ? "Theme.TextOnAccent" : "Theme.AccentHover",
                this._splitRsActive ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                11.5f);
        }
        if (this.SequencerViewport != null) {
            this.SequencerViewport.OverlayBadgeText = this.LocText("LblCutscenePreview", "Cutscene Preview")
                + (this._seqStageCamLocked ? " (Locked)" : "");
        }
    }

    // -------------------------------------------------------------------------
    // 3. .amob Unified Hierarchy (_hierarchyMotionView)
    // -------------------------------------------------------------------------
    internal int SelectedMotionHierarchyNodeId() {
        for (int i = 0; i < this._mHierIds.Length && i < this._mHierSelected.Length; i += 1) {
            if (this._mHierSelected[i] && this._mHierIds[i] >= 0) {
                return this._mHierIds[i];
            }
        }
        return -1;
    }

    public Grid BuildMotionHierarchyView() {
        var self = this;
        var root = new Grid();
        root.Name = "MotionHierarchyRoot";
        root.SetRowDefinitions("34,30,*");

        // Row 0: Unified Hierarchy Header ([+ Add ▾] + compact icon actions + artboard readout)
        var toolBar = this.MakeStandardToolBar();
        UIElement.SetGridRow(toolBar, 0);

        var btnMHierAddMenu = this.MakeIconDropdownButton("add", this.BpLoc("BtnHierAddShort", "Add", "添加"), "Add Rig Bone, IK Constraint, Vector or Hitbox (Shift+A)", "Theme.BgInput", "Theme.AccentHover", "Theme.TextPrimary");
        btnMHierAddMenu.Height = 22.0f;
        btnMHierAddMenu.Padding = new Thickness(7.0f, 0.0f, 6.0f, 0.0f);
        this.MarkButtonLocalChrome(btnMHierAddMenu);
        btnMHierAddMenu.Click += (object s, RoutedEventArgs e) => {
            self.OpenMotionHierarchyQuickAddMenu(btnMHierAddMenu);
        };

        this._btnMHierAddBone = this.MakeCompactIconButton("bone", "Add Child Bone", "Theme.Transparent", "Theme.AccentHover", "");
        this._btnMHierAddBone.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = self.EncodePayloadPair("extra.kind", "1")
                + self.EncodePayloadPair("textPayload", "Bone");
            if (selId >= 0) {
                enc = enc + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(selId));
            }
            self.DispatchCommand("motion_add_node", enc);
        };

        this._btnMHierAddIk = this.MakeCompactIconButton("ik", "Attach IK Constraint", "Theme.Transparent", "Theme.Purple", "");
        this._btnMHierAddIk.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = selId >= 0 ? self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(selId)) : "";
            self.DispatchCommand("motion_add_ik", enc);
        };

        this._btnMHierAddHitbox = this.MakeCompactIconButton("collider_2d", "Attach Combat Hitbox / Hurtbox", "Theme.Transparent", "Theme.Warning", "");
        this._btnMHierAddHitbox.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = self.EncodePayloadPair("textPayload", "Hitbox");
            if (selId >= 0) {
                enc = enc + self.EncodePayloadPair("extra.boneNodeIndex", EditorMath.IntToStr(selId));
            }
            self.DispatchCommand("motion_add_collider", enc);
        };

        this._btnMHierDelete = this.MakeCompactIconButton("trash", "Delete Selected Rig Node (Del)", "Theme.Transparent", "Theme.Danger", "");
        this._btnMHierDelete.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = selId >= 0 ? self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(selId)) : "";
            self.DispatchCommand("motion_delete_node", enc);
        };

        this._motionHierHeaderText = new TextBlock("512×512");
        this._motionHierHeaderText.FontSize = 10.5f;
        this._motionHierHeaderText.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._motionHierHeaderText.VerticalAlignment = VerticalAlignment.Center;
        this._motionHierHeaderText.Margin = new Thickness(4.0f, 0.0f, 2.0f, 0.0f);
        this.BindThemeForeground(this._motionHierHeaderText, "Theme.TextMuted");

        toolBar.AddItem(btnMHierAddMenu);
        toolBar.AddItem(this.MakeToolbarSeparator());
        toolBar.AddItem(this._btnMHierAddBone);
        toolBar.AddItem(this._btnMHierAddIk);
        toolBar.AddItem(this._btnMHierAddHitbox);
        toolBar.AddItem(this._btnMHierDelete);
        toolBar.AddItem(this._motionHierHeaderText);

        // Row 1: Unified Studio Search Bar
        this._motionHierSearchBox = new TextBox();
        Border filterWrap = this.WrapStudioSearchBox(
            this._motionHierSearchBox,
            this.LocText("MotHierFilterPlaceholder", "Filter bones, vectors, hitboxes..."));
        filterWrap.Margin = new Thickness(6.0f, 3.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(filterWrap, 1);
        this._motionHierSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.RebuildMotionHierarchyTree();
        };

        // Row 2: Real Hierarchical .amob Rig TreeView (Artboard -> Root Bone -> Child Bones / Vector Shapes / Hitboxes)
        var treeHost = new Grid();
        UIElement.SetGridRow(treeHost, 2);

        this.MotionRigTree = new TreeView();
        this.MotionRigTree.Name = "MotionRigTree";
        this.MotionRigTree.Focusable = true;
        this.MotionRigTree.Margin = new Thickness(2.0f);
        this.MotionRigTree.Padding = new Thickness(2.0f, 2.0f, 2.0f, 6.0f);
        this.MotionRigTree.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "hierarchy";
        };
        this.MotionRigTree.MouseMove += (object s, MouseEventArgs e) => {
            self.OnMotionRigTreeMouseMove(e);
        };
        this.MotionRigTree.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnMotionRigTreeMouseUp(e);
        };
        this.MotionRigTree.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            if (e != null && !e.Handled) {
                self._lastInteractedPaneId = "hierarchy";
                self.OpenMotionHierarchyQuickAddAt(self.MotionRigTree, e.X, e.Y, true);
                e.Handled = true;
            }
        };
        this.MotionRigTree.KeyDown += (object s, KeyEventArgs e) => {
            if (e != null && e.Key == KeyCode.F2 && !self.IsTextInputFocused()) {
                int selId = self.SelectedMotionHierarchyNodeId();
                if (selId >= 0) {
                    self.BeginMotionNodeRename(selId);
                    e.Handled = true;
                }
            }
        };
        treeHost.AddChild(this.MotionRigTree);

        // Non-visual compatibility StackPanel (empty state message overlay when 0 nodes)
        this._motionHierList = new StackPanel();
        this._motionHierList.Name = "MotionHierarchyTree";
        this._motionHierList.Orientation = Orientation.Vertical;
        this._motionHierList.Margin = new Thickness(8.0f);
        this._motionHierList.IsHitTestVisible = false;
        treeHost.AddChild(this._motionHierList);

        root.AddChild(toolBar);
        root.AddChild(filterWrap);
        root.AddChild(treeHost);
        this._hierarchyMotionView = root;
        return root;
    }

    public void HostClearMotionHierarchy(string docTitle, float artW, float artH) {
        this._motionHierArtboardTitle = (docTitle != null && docTitle.Length > 0) ? docTitle : "Artboard";
        this._motionHierArtW = artW > 1.0f ? artW : 512.0f;
        this._motionHierArtH = artH > 1.0f ? artH : 512.0f;
        this._mHierIds = new int[0];
        this._mHierParents = new int[0];
        this._mHierNames = new string[0];
        this._mHierKinds = new string[0];
        this._mHierHasIk = new bool[0];
        this._mHierHasCol = new bool[0];
        this._mHierHidden = new bool[0];
        this._mHierSelected = new bool[0];
    }

    public void HostAddMotionHierarchyNode(int id, int parentId, string name, string kindTag, bool hasIk, bool hasCol, bool hidden, bool selected) {
        this._mHierIds.Push(id);
        this._mHierParents.Push(parentId);
        this._mHierNames.Push(name == null ? "Node" : name);
        this._mHierKinds.Push(kindTag == null ? "Group" : kindTag);
        this._mHierHasIk.Push(hasIk);
        this._mHierHasCol.Push(hasCol);
        this._mHierHidden.Push(hidden);
        this._mHierSelected.Push(selected);
    }

    internal void SyncMotionHierarchySelectionInPlace() {
        if (this._mHierTreeItems == null || this._mHierItemIds == null) { return; }
        for (int i = 0; i < this._mHierTreeItems.Length && i < this._mHierItemIds.Length; i += 1) {
            TreeViewItem tvi = this._mHierTreeItems[i];
            if (tvi == null) { continue; }
            int nid = this._mHierItemIds[i];
            bool sel = false;
            bool hid = false;
            string kd = "Bone";
            for (int j = 0; j < this._mHierIds.Length; j += 1) {
                if (this._mHierIds[j] == nid) {
                    if (j < this._mHierSelected.Length) { sel = this._mHierSelected[j]; }
                    if (j < this._mHierHidden.Length) { hid = this._mHierHidden[j]; }
                    if (j < this._mHierKinds.Length) { kd = this._mHierKinds[j]; }
                    break;
                }
            }
            if (tvi.IsSelected != sel) {
                tvi.IsSelected = sel;
            }
            if (this._mHierTreeLabels != null && i < this._mHierTreeLabels.Length) {
                TextBlock lbl = this._mHierTreeLabels[i];
                if (lbl != null) {
                    bool lck = this._mHierLocked != null && this._mHierLocked.ContainsKey(nid) && this._mHierLocked[nid];
                    lbl.FontWeight = (sel || kd == "Artboard") ? "SemiBold" : "Normal";
                    this.BindThemeForeground(lbl, sel ? "Theme.TextPrimary" : (hid ? "Theme.TextMuted" : (lck ? "Theme.Warning" : "Theme.TextPrimary")));
                }
            }
        }
    }

    internal void SelectMotionHierarchyNodeVisualOnly(int targetNodeId) {
        if (this._mHierIds == null || this._mHierSelected == null) { return; }
        for (int i = 0; i < this._mHierIds.Length && i < this._mHierSelected.Length; i += 1) {
            this._mHierSelected[i] = (this._mHierIds[i] == targetNodeId);
        }
        this.SyncMotionHierarchySelectionInPlace();
    }

    public void HostCommitMotionHierarchy() {
        string q = this._motionHierSearchBox != null && this._motionHierSearchBox.Text != null
            ? this._motionHierSearchBox.Text.Trim().ToLower()
            : "";
        string structSig = this._motionHierArtboardTitle + "|"
            + EditorMath.IntToStr(EditorMath.RoundToInt(this._motionHierArtW)) + "x"
            + EditorMath.IntToStr(EditorMath.RoundToInt(this._motionHierArtH)) + "|"
            + EditorMath.IntToStr(this._renamingMotionNodeId) + "|" + q + "|"
            + this.LocText("EmptyMotionHierarchy", "No nodes");
        for (int i = 0; i < this._mHierIds.Length; i += 1) {
            int nid = this._mHierIds[i];
            bool lck = this._mHierLocked != null && this._mHierLocked.ContainsKey(nid) && this._mHierLocked[nid];
            structSig = structSig + ";" + EditorMath.IntToStr(nid)
                + ":" + EditorMath.IntToStr(this._mHierParents[i])
                + ":" + this._mHierNames[i]
                + ":" + this._mHierKinds[i]
                + ":" + (this._mHierHasIk[i] ? "1" : "0")
                + (this._mHierHasCol[i] ? "1" : "0")
                + (this._mHierHidden[i] ? "1" : "0")
                + (lck ? "1" : "0");
        }
        if (this._lastMotionHierSig == structSig && this.MotionRigTree != null &&
            (this._mHierIds.Length == 0 || this.MotionRigTree.ItemCount() > 0)) {
            this.SyncMotionHierarchySelectionInPlace();
            return;
        }
        this._lastMotionHierSig = structSig;
        this.RebuildMotionHierarchyTree();
    }

    internal void OpenMotionRigNodeContextMenu(UIElement target, int nodeId, float screenX, float screenY) {
        if (nodeId < 0) { return; }
        var self = this;
        if (this._motionRigNodeContextMenu != null) {
            this._motionRigNodeContextMenu.IsOpen = false;
            this._motionRigNodeContextMenu.DisposeSubtree();
            this._motionRigNodeContextMenu = null;
        }
        bool hid = false;
        for (int i = 0; i < this._mHierIds.Length && i < this._mHierHidden.Length; i += 1) {
            if (this._mHierIds[i] == nodeId) {
                hid = this._mHierHidden[i];
                break;
            }
        }
        bool lck = this._mHierLocked != null && this._mHierLocked.ContainsKey(nodeId) && this._mHierLocked[nodeId];
        int capId = nodeId;

        var rowCm = new ContextMenu();
        this.PrepareCleanContextMenu(rowCm);
        var miBone = this.MakeStudioMenuItem("bone", this.LocText("BtnMotionAddBone", "Add Child Bone"), "B", false, false, "Theme.AccentHover");
        miBone.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.kind", "1")
                       + self.EncodePayloadPair("textPayload", "Bone")
                       + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(capId));
            self.DispatchCommand("motion_add_node", enc);
        };
        var miVec = this.MakeStudioMenuItem("pen", this.BpLoc("MenuAddVectorShape", "Add Vector Shape", "添加矢量图形"), "P", false, false, "Theme.Info");
        miVec.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.kind", "2")
                       + self.EncodePayloadPair("textPayload", "VectorShape")
                       + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(capId));
            self.DispatchCommand("motion_add_node", enc);
        };
        var miIk = this.MakeStudioMenuItem("ik", this.LocText("BtnMotionAddIk", "Attach IK Constraint"), "I", false, false, "Theme.Purple");
        miIk.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_ik", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
        };
        var miHit = this.MakeStudioMenuItem("collider_2d", this.LocText("BtnMotionAddHitbox", "Attach Hitbox"), "C", false, false, "Theme.Warning");
        miHit.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("textPayload", "Hitbox")
                       + self.EncodePayloadPair("extra.boneNodeIndex", EditorMath.IntToStr(capId));
            self.DispatchCommand("motion_add_collider", enc);
        };
        var miRename = this.MakeStudioMenuItem("pen", this.LocText("MenuRename", "Rename"), "F2", false, false, "Theme.TextSecondary");
        miRename.Click += (object s, RoutedEventArgs e) => {
            self.BeginMotionNodeRename(capId);
        };
        var miVis = this.MakeStudioMenuItem(hid ? "eye" : "eye_off", this.LocText("MenuToggleVis", "Toggle Visibility"), "", true, !hid, "Theme.TextSecondary");
        miVis.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_toggle_node_hidden", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
        };
        var miLock = this.MakeStudioMenuItem(lck ? "unlock" : "lock", this.LocText("MenuToggleLock", "Toggle Lock"), "", true, lck, "Theme.Warning");
        miLock.Click += (object s, RoutedEventArgs e) => {
            bool nextLock = !(self._mHierLocked.ContainsKey(capId) && self._mHierLocked[capId]);
            self._mHierLocked[capId] = nextLock;
            string lockEnc = self.EncodePayloadPair("extra.intPayload", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("floatVal", self.FloatToStr((float)capId)) +
                             self.EncodePayloadPair("boolVal", nextLock ? "1" : "0");
            self.DispatchCommand("motion_toggle_node_lock", lockEnc);
            self._lastMotionHierSig = "";
            self.RebuildMotionHierarchyTree();
        };
        var miDel = this.MakeStudioMenuItem("trash", this.LocText("BtnDel", "Delete"), "Del", false, false, "Theme.Danger");
        miDel.IsEnabled = (capId > 0);
        miDel.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId))
                       + self.EncodePayloadPair("floatVal", self.FloatToStr((float)capId));
            self.DispatchCommand("motion_delete_node", enc);
        };
        rowCm.AddItem(miBone);
        rowCm.AddItem(miVec);
        rowCm.AddItem(miIk);
        rowCm.AddItem(miHit);
        rowCm.AddItem(this.MakeStudioMenuSeparator());
        rowCm.AddItem(miRename);
        rowCm.AddItem(miVis);
        rowCm.AddItem(miLock);
        rowCm.AddItem(this.MakeStudioMenuSeparator());
        rowCm.AddItem(miDel);
        this._motionRigNodeContextMenu = rowCm;
        rowCm.Open(this, screenX, screenY);
    }

    public void HostSetMotionNodeLocked(int nodeId, bool locked) {
        if (this._mHierLocked == null) { this._mHierLocked = new Dictionary<int, bool>(); }
        this._mHierLocked[nodeId] = locked;
        this._lastMotionHierSig = "";
        this.RebuildMotionHierarchyTree();
    }

    private bool IsMotionNodeOrDescendant(int ancestorId, int candidateId) {
        if (ancestorId < 0 || candidateId < 0) { return false; }
        if (ancestorId == candidateId) { return true; }
        int cur = candidateId;
        int guard = 0;
        while (cur >= 0 && guard < 32) {
            if (cur == ancestorId) { return true; }
            int nextParent = -1;
            for (int i = 0; i < this._mHierIds.Length; i += 1) {
                if (this._mHierIds[i] == cur) {
                    nextParent = this._mHierParents[i];
                    break;
                }
            }
            if (nextParent == cur) { break; }
            cur = nextParent;
            guard += 1;
        }
        return false;
    }

    internal void OnMotionRigTreeMouseMove(MouseEventArgs e) {
        if (e == null || this._mHierDragCandId < 0) { return; }
        if (!this._mHierDragActive) {
            float dx = e.X - this._mHierDragStartX;
            float dy = e.Y - this._mHierDragStartY;
            if (dx * dx + dy * dy < 25.0f) { return; }
            this._mHierDragActive = true;
            if (this.MotionRigTree != null) { this.MotionRigTree.CaptureMouse(); }
        }
        int bestTarget = -999999;
        UIElement hitHdr = null;
        for (int i = 0; i < this._mHierItemHeaders.Length && i < this._mHierItemIds.Length; i += 1) {
            UIElement hdr = this._mHierItemHeaders[i];
            int tid = this._mHierItemIds[i];
            if (hdr != null && this.IsPointInElement(hdr, e.X, e.Y)) {
                hitHdr = hdr;
                if (tid >= 0 && tid != this._mHierDragCandId && !this.IsMotionNodeOrDescendant(this._mHierDragCandId, tid)) {
                    bestTarget = tid;
                } else if (tid == -5000 && this._mHierIds.Length > 0) {
                    bestTarget = 0;
                }
                break;
            }
        }
        this._mHierDropTargetId = bestTarget;
        if (hitHdr != null) {
            this.PositionHighlightForElement(hitHdr, bestTarget >= 0);
        } else if (this._dndDropHighlight != null) {
            this._dndDropHighlight.Visibility = Visibility.Collapsed;
        }
    }

    internal void OnMotionRigTreeMouseUp(MouseButtonEventArgs e) {
        int dragId = this._mHierDragCandId;
        bool wasActive = this._mHierDragActive;
        int dropId = this._mHierDropTargetId;
        this._mHierDragCandId = -999999;
        this._mHierDragActive = false;
        this._mHierDropTargetId = -999999;
        if (this._dndDropHighlight != null) {
            this._dndDropHighlight.Visibility = Visibility.Collapsed;
        }
        if (wasActive && this.MotionRigTree != null) {
            this.MotionRigTree.ReleaseMouseCapture();
        }
        if (wasActive && dragId >= 0 && dropId >= 0 && dragId != dropId && !this.IsMotionNodeOrDescendant(dragId, dropId)) {
            for (int i = 0; i < this._mHierIds.Length; i += 1) {
                if (this._mHierIds[i] == dragId) {
                    this._mHierParents[i] = dropId;
                    break;
                }
            }
            string enc = this.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(dragId)) +
                         this.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(dropId)) +
                         this.EncodePayloadPair("entityId", EditorMath.IntToStr(dragId)) +
                         this.EncodePayloadPair("parentEntityId", EditorMath.IntToStr(dropId));
            this.DispatchCommand("motion_reparent_bone", enc);
            this.RebuildMotionHierarchyTree();
            if (e != null) { e.Handled = true; }
        }
    }

    internal void OpenMotionHierarchyQuickAddMenu(UIElement anchor) {
        this.OpenMotionHierarchyQuickAddAt(anchor, 0.0f, 0.0f, false);
    }

    internal void OpenMotionHierarchyQuickAddAt(UIElement anchor, float screenX, float screenY, bool atMousePoint) {
        if (!atMousePoint && this._motionRigQuickAddMenu != null && this._motionRigQuickAddMenu.IsOpen &&
            this.IsSameElement(this._motionRigQuickAddMenu.PlacementTarget, anchor)) {
            this._motionRigQuickAddMenu.IsOpen = false;
            return;
        }
        if (this._motionRigQuickAddMenu != null) {
            this._motionRigQuickAddMenu.IsOpen = false;
            this._motionRigQuickAddMenu.DisposeSubtree();
            this._motionRigQuickAddMenu = null;
        }
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        var miBone = this.MakeStudioMenuItem("bone", this.LocText("BtnMotionAddBone", "Add Child Bone"), "B", false, false, "Theme.AccentHover");
        miBone.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = self.EncodePayloadPair("extra.kind", "1") + self.EncodePayloadPair("textPayload", "Bone");
            if (selId >= 0) { enc = enc + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(selId)); }
            self.DispatchCommand("motion_add_node", enc);
        };
        cm.AddItem(miBone);

        var miVec = this.MakeStudioMenuItem("pen", this.BpLoc("MenuAddVectorShape", "Add Vector Shape", "添加矢量图形"), "P", false, false, "Theme.Info");
        miVec.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = self.EncodePayloadPair("extra.kind", "2") + self.EncodePayloadPair("textPayload", "VectorShape");
            if (selId >= 0) { enc = enc + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(selId)); }
            self.DispatchCommand("motion_add_node", enc);
        };
        cm.AddItem(miVec);

        cm.AddItem(this.MakeStudioMenuSeparator());

        var miIk = this.MakeStudioMenuItem("ik", this.LocText("BtnMotionAddIk", "Attach IK Constraint"), "I", false, false, "Theme.Purple");
        miIk.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = selId >= 0 ? self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(selId)) : "";
            self.DispatchCommand("motion_add_ik", enc);
        };
        cm.AddItem(miIk);

        var miHit = this.MakeStudioMenuItem("collider_2d", this.LocText("BtnMotionAddHitbox", "Attach Hitbox"), "C", false, false, "Theme.Warning");
        miHit.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = self.EncodePayloadPair("textPayload", "Hitbox");
            if (selId >= 0) { enc = enc + self.EncodePayloadPair("extra.boneNodeIndex", EditorMath.IntToStr(selId)); }
            self.DispatchCommand("motion_add_collider", enc);
        };
        cm.AddItem(miHit);

        this._motionRigQuickAddMenu = cm;
        if (atMousePoint) {
            cm.Open(this, screenX, screenY);
        } else {
            if (anchor != null) { cm.PlacementTarget = anchor; }
            cm.IsOpen = true;
        }
    }

    internal void RefreshMotionHierarchyChrome() {
        if (this._btnMHierAddBone != null) {
            this.SetPureIconButtonContent(this._btnMHierAddBone, "bone", "Theme.AccentHover", 12.0f);
        }
        if (this._btnMHierAddIk != null) {
            this.SetPureIconButtonContent(this._btnMHierAddIk, "ik", "Theme.Purple", 12.0f);
        }
        if (this._btnMHierAddHitbox != null) {
            this.SetPureIconButtonContent(this._btnMHierAddHitbox, "collider_2d", "Theme.Warning", 12.0f);
        }
        if (this._btnMHierDelete != null) {
            this.SetPureIconButtonContent(this._btnMHierDelete, "trash", "Theme.Danger", 12.0f);
            this._btnMHierDelete.SetToolTip(this.LocText("BtnDel", "Delete Selected Rig Node (Del)"));
        }
        if (this._motionHierSearchBox != null) {
            this._motionHierSearchBox.PlaceholderText = this.LocText("MotHierFilterPlaceholder", "Filter bones, vectors, hitboxes...");
        }
        if (this._motionHierHeaderText != null) {
            this._motionHierHeaderText.Text = EditorMath.IntToStr(EditorMath.RoundToInt(this._motionHierArtW))
                + "×" + EditorMath.IntToStr(EditorMath.RoundToInt(this._motionHierArtH));
        }
    }

    public void BeginMotionNodeRename(int nodeId) {
        if (nodeId < 0) { return; }
        this._renamingMotionNodeId = nodeId;
        this._motionRenameCommitSent = false;
        this.RebuildMotionHierarchyTree();
        if (this._motionNodeRenameBox != null) {
            this._motionNodeRenameBox.Focus();
        }
    }

    public void CommitMotionNodeRename() {
        if (this._renamingMotionNodeId < 0 || this._motionRenameCommitSent) { return; }
        this._motionRenameCommitSent = true;
        int nid = this._renamingMotionNodeId;
        string nextName = (this._motionNodeRenameBox != null && this._motionNodeRenameBox.Text != null)
            ? this._motionNodeRenameBox.Text.Trim()
            : "";
        this._renamingMotionNodeId = -999999;
        this._motionNodeRenameBox = null;
        if (nextName.Length > 0) {
            for (int i = 0; i < this._mHierIds.Length && i < this._mHierNames.Length; i += 1) {
                if (this._mHierIds[i] == nid) {
                    this._mHierNames[i] = nextName;
                    break;
                }
            }
            string enc = this.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(nid))
                + this.EncodePayloadPair("textPayload", nextName)
                + this.EncodePayloadPair("extra.name", nextName);
            this.DispatchCommand("motion_rename_node", enc);
        }
        this.RebuildMotionHierarchyTree();
    }

    public void CancelMotionNodeRename() {
        this._renamingMotionNodeId = -999999;
        this._motionNodeRenameBox = null;
        this._motionRenameCommitSent = false;
        this.RebuildMotionHierarchyTree();
    }

    internal void PolishTreeHoverGutterItem(TreeViewItem tvi) {
        if (tvi == null) { return; }
        var self = this;
        TreeViewItem capTvi = tvi;
        UIElement[] tviCh = tvi.Children();
        if (tviCh != null && tviCh.Length > 0) {
            StackPanel root = tviCh[0] as StackPanel;
            UIElement[] rootCh = root != null ? root.Children() : null;
            if (root != null && rootCh != null && rootCh.Length >= 1) {
                Border rowHost = rootCh[0] as Border;
                if (rowHost != null) {
                    if (rowHost.Child is StackPanel) {
                        StackPanel row = rowHost.Child as StackPanel;
                        UIElement[] rowKids = row.Children();
                        if (rowKids != null && rowKids.Length >= 3) {
                            UIElement oldGlyph = rowKids[0];
                            UIElement expBtn = rowKids[1];
                            UIElement hdrPres = rowKids[2];
                            row.RemoveChild(oldGlyph);
                            row.RemoveChild(expBtn);
                            row.RemoveChild(hdrPres);
                            var rowGrid = new Grid();
                            rowGrid.SetColumnDefinitions("Auto,Auto,*");
                            rowGrid.ColumnSpacing = 2.0f;
                            rowGrid.HorizontalAlignment = HorizontalAlignment.Stretch;
                            UIElement.SetGridColumn(oldGlyph, 0);
                            UIElement.SetGridColumn(expBtn, 1);
                            hdrPres.HorizontalAlignment = HorizontalAlignment.Stretch;
                            UIElement.SetGridColumn(hdrPres, 2);
                            rowGrid.AddChild(oldGlyph);
                            rowGrid.AddChild(expBtn);
                            rowGrid.AddChild(hdrPres);
                            rowHost.Child = rowGrid;
                            row.DisposeSubtree();
                        }
                    }
                    Grid hdrGrid = tvi.Header as Grid;
                    if (hdrGrid != null) {
                        UIElement[] hCh = hdrGrid.Children();
                        if (hCh != null && hCh.Length >= 2) {
                            StackPanel gRow = hCh[1] as StackPanel;
                            if (gRow != null && (gRow.Name == "TreeGutterHover" || gRow.Name == "TreeGutterPinned")) {
                                Border capRowHost = rowHost;
                                StackPanel capGutter = gRow;
                                bool capPinned = (gRow.Name == "TreeGutterPinned");
                                capRowHost.AddStateInvalidatedHook(() => {
                                    capGutter.Opacity = (capPinned || capRowHost.IsMouseOver) ? 1.0f : 0.0f;
                                });
                                capGutter.Opacity = (capPinned || capRowHost.IsMouseOver) ? 1.0f : 0.0f;
                            }
                        }
                    }
                }
            }
        }
        tvi.Expanded += (object s, RoutedEventArgs e) => {
            int kc = capTvi.ItemCount();
            for (int ki = 0; ki < kc; ki += 1) {
                DependencyObject kbox = capTvi.GetItemBoxAt(ki);
                if (kbox is TreeViewItem) {
                    self.PolishTreeHoverGutterItem(kbox as TreeViewItem);
                }
            }
        };
        if (tvi.IsExpanded) {
            int c = tvi.ItemCount();
            for (int i = 0; i < c; i += 1) {
                DependencyObject cbox = tvi.GetItemBoxAt(i);
                if (cbox is TreeViewItem) {
                    this.PolishTreeHoverGutterItem(cbox as TreeViewItem);
                }
            }
        }
    }

    internal void PolishTreeHoverGutter(TreeView tree) {
        if (tree == null) { return; }
        int n = tree.ItemCount();
        for (int i = 0; i < n; i += 1) {
            DependencyObject box = tree.GetItemBoxAt(i);
            if (box is TreeViewItem) {
                this.PolishTreeHoverGutterItem(box as TreeViewItem);
            }
        }
    }

    public void RebuildMotionHierarchyTree() {
        this.RefreshMotionHierarchyChrome();
        if (this.MotionRigTree == null) { return; }

        if (this._mHierCollapsed == null) { this._mHierCollapsed = new Dictionary<int, bool>(); }
        if (this._mHierLocked == null) { this._mHierLocked = new Dictionary<int, bool>(); }

        int oldCnt = this.MotionRigTree.ItemCount();
        var oldItems = new UIElement[0];
        for (int oi = 0; oi < oldCnt; oi += 1) {
            DependencyObject obox = this.MotionRigTree.GetItemBoxAt(oi);
            if (obox is UIElement) {
                oldItems.Push(obox as UIElement);
            }
        }
        this.MotionRigTree.ClearItems();
        for (int oi = 0; oi < oldItems.Length; oi += 1) {
            if (oldItems[oi] != null) {
                oldItems[oi].DisposeSubtree();
            }
        }
        if (this._motionHierList != null) {
            this.ClearPanelChildrenSafely(this._motionHierList);
        }
        this._mHierItemHeaders = new UIElement[0];
        this._mHierItemIds = new int[0];
        this._mHierTreeItems = new TreeViewItem[0];
        this._mHierTreeLabels = new TextBlock[0];

        string q = this._motionHierSearchBox != null && this._motionHierSearchBox.Text != null
            ? this._motionHierSearchBox.Text.Trim().ToLower()
            : "";
        var self = this;

        if (this._mHierIds == null || this._mHierIds.Length == 0) {
            if (this._motionHierList != null) {
                this._motionHierList.Visibility = Visibility.Visible;
                var emptyLbl = new TextBlock(this.LocText("EmptyMotionHierarchy", "No nodes in .amob artboard."));
                emptyLbl.FontSize = 12.0f;
                this.BindThemeForeground(emptyLbl, "Theme.TextMuted");
                this._motionHierList.AddChild(emptyLbl);
            }
            return;
        }
        if (this._motionHierList != null) {
            this._motionHierList.Visibility = Visibility.Collapsed;
        }

        // Compute matched set + include ancestor chain when filtering
        var matchedIds = new Dictionary<int, bool>();
        for (int i = 0; i < this._mHierIds.Length; i += 1) {
            int nid = this._mHierIds[i];
            if (q.Length == 0) {
                matchedIds[nid] = true;
            } else {
                string nmLow = this._mHierNames[i].ToLower();
                string kdLow = this._mHierKinds[i].ToLower();
                if (nmLow.Contains(q) || kdLow.Contains(q) ||
                    (this._mHierHasIk[i] && "ik".Contains(q)) ||
                    (this._mHierHasCol[i] && "hitbox".Contains(q))) {
                    matchedIds[nid] = true;
                }
            }
        }
        if (q.Length > 0) {
            bool changed = true;
            int guard = 0;
            while (changed && guard < 16) {
                changed = false;
                guard += 1;
                for (int i = 0; i < this._mHierIds.Length; i += 1) {
                    int nid = this._mHierIds[i];
                    int pid = this._mHierParents[i];
                    if (matchedIds.ContainsKey(nid) && pid >= 0 && !matchedIds.ContainsKey(pid)) {
                        matchedIds[pid] = true;
                        changed = true;
                    }
                }
            }
        }

        // Check if node 0 is already Artboard; if not, wrap roots under an explicit Artboard root TreeViewItem
        bool hasExplicitArtboardNode = false;
        for (int i = 0; i < this._mHierIds.Length; i += 1) {
            if (this._mHierKinds[i] == "Artboard") {
                hasExplicitArtboardNode = true;
                break;
            }
        }

        TreeViewItem syntheticArtboardItem = null;
        if (!hasExplicitArtboardNode) {
            syntheticArtboardItem = new TreeViewItem();
            var abHdr = new StackPanel();
            abHdr.Orientation = Orientation.Horizontal;
            abHdr.Spacing = 5.0f;
            abHdr.Height = 22.0f;
            abHdr.AddChild(this.MakeVectorIcon("scene", 12.5f, "Theme.BadgeMotion"));
            var abTxt = new TextBlock(this._motionHierArtboardTitle + " (" +
                EditorMath.IntToStr(EditorMath.RoundToInt(this._motionHierArtW)) + "×" +
                EditorMath.IntToStr(EditorMath.RoundToInt(this._motionHierArtH)) + ")");
            abTxt.FontSize = 12.0f;
            abTxt.FontWeight = "Bold";
            abTxt.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(abTxt, "Theme.TextPrimary");
            abHdr.AddChild(abTxt);
            syntheticArtboardItem.SetHeader(abHdr);
            bool abCol = (q.Length == 0 && this._mHierCollapsed.ContainsKey(-5000) && this._mHierCollapsed[-5000]);
            syntheticArtboardItem.IsExpanded = !abCol;
            syntheticArtboardItem.Expanded += (object s, RoutedEventArgs e) => { self._mHierCollapsed[-5000] = false; };
            syntheticArtboardItem.Collapsed += (object s, RoutedEventArgs e) => { self._mHierCollapsed[-5000] = true; };
            this._mHierItemHeaders.Push(abHdr);
            this._mHierItemIds.Push(-5000);
        }

        var idToItem = new Dictionary<int, TreeViewItem>();
        for (int i = 0; i < this._mHierIds.Length; i += 1) {
            int nid = this._mHierIds[i];
            if (!matchedIds.ContainsKey(nid)) { continue; }
            if (this._motionHierList != null) {
                var compatNode = new Border();
                compatNode.Visibility = Visibility.Collapsed;
                this._motionHierList.AddChild(compatNode);
            }
            string nm = this._mHierNames[i];
            string kd = this._mHierKinds[i];
            bool hasIk = this._mHierHasIk[i];
            bool hasCol = this._mHierHasCol[i];
            bool hid = this._mHierHidden[i];
            bool sel = this._mHierSelected[i];
            bool lck = this._mHierLocked.ContainsKey(nid) && this._mHierLocked[nid];
            int capId = nid;

            var tvi = new TreeViewItem();
            var hdr = new Grid();
            hdr.SetColumnDefinitions("*,Auto");
            hdr.HorizontalAlignment = HorizontalAlignment.Stretch;
            hdr.Height = 22.0f;

            var leftRow = new Grid();
            leftRow.SetColumnDefinitions("Auto,*,Auto,Auto");
            leftRow.ColumnSpacing = 4.0f;
            leftRow.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(leftRow, 0);

            string iconName = "hierarchy";
            string iconTok = "Theme.TextSecondary";
            if (kd == "Artboard") { iconName = "scene"; iconTok = "Theme.BadgeMotion"; }
            else if (kd == "Bone") { iconName = "bone"; iconTok = "Theme.AccentHover"; }
            else if (kd == "Vector") { iconName = "pen"; iconTok = "Theme.Info"; }
            else if (nid < 0 || kd == "Hitbox" || kd == "Hurtbox") { iconName = "collider_2d"; iconTok = "Theme.Warning"; }

            Path nodeIc = this.MakeVectorIcon(iconName, 12.0f, sel ? "Theme.TextPrimary" : iconTok);
            UIElement.SetGridColumn(nodeIc, 0);
            leftRow.AddChild(nodeIc);

            TextBlock rowLbl = null;
            if (nid >= 0 && this._renamingMotionNodeId == nid) {
                var renBox = new TextBox();
                this.StyleStudioTextBox(renBox);
                renBox.Text = nm;
                renBox.MinWidth = 56.0f;
                renBox.HorizontalAlignment = HorizontalAlignment.Stretch;
                renBox.Height = 20.0f;
                renBox.FontSize = 11.5f;
                renBox.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
                renBox.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        self.CommitMotionNodeRename();
                        ke.Handled = true;
                    } else if (ke.Key == KeyCode.Escape) {
                        self.CancelMotionNodeRename();
                        ke.Handled = true;
                    }
                };
                renBox.LostFocus += (object s, RoutedEventArgs re) => {
                    if (self._renamingMotionNodeId == capId && !self._motionRenameCommitSent) {
                        self.CommitMotionNodeRename();
                    }
                };
                UIElement.SetGridColumn(renBox, 1);
                this._motionNodeRenameBox = renBox;
                leftRow.AddChild(renBox);
            } else {
                var lbl = new TextBlock(nm);
                rowLbl = lbl;
                lbl.FontSize = 11.5f;
                lbl.FontWeight = (sel || kd == "Artboard") ? "SemiBold" : "Normal";
                lbl.TextTrimming = TextTrimming.CharacterEllipsis;
                lbl.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(lbl, sel ? "Theme.TextPrimary" : (hid ? "Theme.TextMuted" : (lck ? "Theme.Warning" : "Theme.TextPrimary")));
                UIElement.SetGridColumn(lbl, 1);
                leftRow.AddChild(lbl);
            }

            if (hasIk) {
                UIElement ikPill = this.MakeMotionBadgePill(this.LocText("BadgeIK", "IK"), "Theme.Purple");
                UIElement.SetGridColumn(ikPill, 2);
                leftRow.AddChild(ikPill);
            }
            if (hasCol || nid < 0) {
                UIElement colPill = this.MakeMotionBadgePill(nid < 0 ? kd : this.LocText("BadgeHitbox", "Hitbox"), "Theme.Warning");
                UIElement.SetGridColumn(colPill, 3);
                leftRow.AddChild(colPill);
            }
            hdr.AddChild(leftRow);

            var gutterRow = new StackPanel();
            gutterRow.Name = (hid || lck) ? "TreeGutterPinned" : "TreeGutterHover";
            gutterRow.Orientation = Orientation.Horizontal;
            gutterRow.Spacing = 2.0f;
            gutterRow.VerticalAlignment = VerticalAlignment.Center;
            gutterRow.Margin = new Thickness(6.0f, 0.0f, 0.0f, 0.0f);
            gutterRow.Opacity = (hid || lck) ? 1.0f : 0.0f;
            UIElement.SetGridColumn(gutterRow, 1);

            if (nid >= 0) {
                var eyeBtn = new Button();
                eyeBtn.Width = 18.0f;
                eyeBtn.Height = 18.0f;
                eyeBtn.Padding = new Thickness(0.0f);
                eyeBtn.BorderThickness = new Thickness(0.0f);
                eyeBtn.CornerRadius = new CornerRadius(3.0f);
                this.BindThemeBackground(eyeBtn, "Theme.Transparent");
                this.BindThemeBorder(eyeBtn, "Theme.Transparent");
                this.MarkButtonLocalChrome(eyeBtn);
                this.SetPureIconButtonContent(eyeBtn, hid ? "eye_off" : "eye", hid ? "Theme.Warning" : "Theme.TextMuted", 11.5f);
                eyeBtn.SetToolTip(this.LocText("MenuToggleLayerVis", "Toggle Visibility"));
                eyeBtn.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("motion_toggle_node_hidden", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
                };
                gutterRow.AddChild(eyeBtn);

                var lockBtn = new Button();
                lockBtn.Width = 18.0f;
                lockBtn.Height = 18.0f;
                lockBtn.Padding = new Thickness(0.0f);
                lockBtn.BorderThickness = new Thickness(0.0f);
                lockBtn.CornerRadius = new CornerRadius(3.0f);
                this.BindThemeBackground(lockBtn, lck ? "Theme.BgHover" : "Theme.Transparent");
                this.BindThemeBorder(lockBtn, "Theme.Transparent");
                if (!lck) { lockBtn.Opacity = 0.75f; }
                this.MarkButtonLocalChrome(lockBtn);
                this.SetPureIconButtonContent(lockBtn, lck ? "lock" : "unlock", lck ? "Theme.Warning" : "Theme.TextMuted", 11.0f);
                lockBtn.SetToolTip(this.LocText("TipLockEntity", "Toggle Lock"));
                lockBtn.Click += (object s, RoutedEventArgs e) => {
                    bool nextLock = !(self._mHierLocked.ContainsKey(capId) && self._mHierLocked[capId]);
                    self._mHierLocked[capId] = nextLock;
                    string lockEnc = self.EncodePayloadPair("extra.intPayload", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("floatVal", self.FloatToStr((float)capId)) +
                                     self.EncodePayloadPair("boolVal", nextLock ? "1" : "0");
                    self.DispatchCommand("motion_toggle_node_lock", lockEnc);
                    self._lastMotionHierSig = "";
                    self.RebuildMotionHierarchyTree();
                };
                gutterRow.AddChild(lockBtn);

                TreeViewItem capTvi = tvi;
                tvi.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
                    self._lastInteractedPaneId = "hierarchy";
                    if (self.SelectedMotionHierarchyNodeId() != capId) {
                        self.SelectMotionHierarchyNodeVisualOnly(capId);
                        string enc = self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("floatVal", self.FloatToStr((float)capId));
                        self.DispatchCommand("motion_select_node", enc);
                    }
                };
                tvi.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                    if (e != null && !e.Handled) {
                        self.OpenMotionRigNodeContextMenu(capTvi, capId, e.X, e.Y);
                        e.Handled = true;
                    }
                };
            }
            hdr.AddChild(gutterRow);

            tvi.SetHeader(hdr);
            bool isCol = (q.Length == 0 && this._mHierCollapsed.ContainsKey(nid) && this._mHierCollapsed[nid]);
            tvi.IsExpanded = !isCol;
            tvi.IsSelected = sel;
            tvi.Expanded += (object s, RoutedEventArgs e) => { self._mHierCollapsed[capId] = false; };
            tvi.Collapsed += (object s, RoutedEventArgs e) => { self._mHierCollapsed[capId] = true; };

            hdr.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (self.IsInsideButtonOrTextBox(e.OriginalSource)) { return; }
                self._lastInteractedPaneId = "hierarchy";
                if (capId >= 0) {
                    if (!(self._mHierLocked.ContainsKey(capId) && self._mHierLocked[capId]) && capId > 0) {
                        self._mHierDragCandId = capId;
                        self._mHierDragStartX = e.X;
                        self._mHierDragStartY = e.Y;
                        self._mHierDragActive = false;
                    }
                    if (self.SelectedMotionHierarchyNodeId() != capId) {
                        self.SelectMotionHierarchyNodeVisualOnly(capId);
                        string enc = self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("floatVal", self.FloatToStr((float)capId));
                        self.DispatchCommand("motion_select_node", enc);
                    }
                }
            };

            this._mHierItemHeaders.Push(hdr);
            this._mHierItemIds.Push(nid);
            this._mHierTreeItems.Push(tvi);
            this._mHierTreeLabels.Push(rowLbl);
            idToItem[nid] = tvi;
        }

        for (int i = 0; i < this._mHierIds.Length; i += 1) {
            int nid = this._mHierIds[i];
            if (!idToItem.ContainsKey(nid)) { continue; }
            int pid = this._mHierParents[i];
            TreeViewItem item = idToItem[nid];
            if (pid >= 0 && idToItem.ContainsKey(pid) && pid != nid) {
                idToItem[pid].AddItem(item);
            } else if (syntheticArtboardItem != null) {
                syntheticArtboardItem.AddItem(item);
            } else {
                this.MotionRigTree.AddItem(item);
            }
        }
        if (syntheticArtboardItem != null) {
            this.MotionRigTree.AddItem(syntheticArtboardItem);
        }
        this.PolishStudioTreeView(this.MotionRigTree, 1.5f, 14.0f, 1.0f);
        this.PolishTreeHoverGutter(this.MotionRigTree);
    }

    private Border MakeMotionBadgePill(string text, string accentTok) {
        var b = new Border();
        b.CornerRadius = new CornerRadius(3.0f);
        b.BorderThickness = new Thickness(1.0f);
        b.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
        this.BindThemeBackground(b, "Theme.BgSurface");
        this.BindThemeBorder(b, accentTok);

        var t = new TextBlock();
        t.FontSize = 11.5f;
        t.FontWeight = "SemiBold";
        t.Text = text;
        this.BindThemeForeground(t, accentTok);
        b.Child = t;
        return b;
    }

    // -------------------------------------------------------------------------
    // 4. Unified Animation Bottom Deck (PaneRootAnimation / Slot ⑤)
    // -------------------------------------------------------------------------
    public Grid BuildAnimationDeckPane() {
        var self = this;
        var root = new Grid();
        root.Name = "PaneRootAnimation";
        this._animRootHost = root;

        // Idle / Collapsed overlay when non-animated document is active
        this._animIdleOverlay = new Border();
        this._animIdleOverlay.Padding = new Thickness(18.0f);
        this.BindThemeBackground(this._animIdleOverlay, "Theme.BgPanel");

        var idleCol = new StackPanel();
        idleCol.Orientation = Orientation.Vertical;
        idleCol.Spacing = 4.0f;
        idleCol.VerticalAlignment = VerticalAlignment.Center;
        idleCol.HorizontalAlignment = HorizontalAlignment.Center;

        this._animIdleTitleText = new TextBlock();
        this._animIdleTitleText.FontSize = 13.0f;
        this._animIdleTitleText.FontWeight = "SemiBold";
        this._animIdleTitleText.HorizontalAlignment = HorizontalAlignment.Center;
        this._animIdleTitleText.Text = this.LocText("AnimDeckIdleTitle", "Animation Deck Idle");
        this.BindThemeForeground(this._animIdleTitleText, "Theme.TextSecondary");

        this._animIdleBodyText = new TextBlock();
        this._animIdleBodyText.FontSize = 12.0f;
        this._animIdleBodyText.HorizontalAlignment = HorizontalAlignment.Center;
        this._animIdleBodyText.Text = this.LocText("AnimIdleHint", "No animation timeline active for current document. See Diagnostics.");
        this.BindThemeForeground(this._animIdleBodyText, "Theme.TextMuted");

        idleCol.AddChild(this._animIdleTitleText);
        idleCol.AddChild(this._animIdleBodyText);
        this._animIdleOverlay.Child = idleCol;

        // XAML mode host (States & Triggers | Storyboard Timeline & Spline)
        this._animXamlHost = new Grid();
        this._animXamlHost.SetColumnDefinitions("308,4,*");
        this._animXamlHost.Visibility = Visibility.Collapsed;

        if (this.PaneRootXamlStates != null) {
            UIElement.SetGridColumn(this.PaneRootXamlStates, 0);
            this.PaneRootXamlStates.Visibility = Visibility.Visible;
            this._animXamlHost.AddChild(this.PaneRootXamlStates);
        }
        var xamlSplit = this.MakeAnimColumnSplitter(this._animXamlHost, 0, 180.0f, 520.0f);
        UIElement.SetGridColumn(xamlSplit, 1);
        this._animXamlHost.AddChild(xamlSplit);

        if (this.PaneRootXamlStoryboard != null) {
            UIElement.SetGridColumn(this.PaneRootXamlStoryboard, 2);
            this.PaneRootXamlStoryboard.Visibility = Visibility.Visible;
            this._animXamlHost.AddChild(this.PaneRootXamlStoryboard);
        }

        // Active Motion / Sequencer 3-column split grid
        this._animTimelineActiveGrid = new Grid();
        this._animTimelineActiveGrid.SetColumnDefinitions("240,4,*,4,224");
        this._animTimelineActiveGrid.Visibility = Visibility.Collapsed;

        // Col 0: Adaptive Left Pane (Motion State Machine Graph)
        this._animLeftHost = new Border();
        this._animLeftHost.BorderThickness = new Thickness(0.0f, 0.0f, 1.0f, 0.0f);
        this.BindThemeBackground(this._animLeftHost, "Theme.BgPanel");
        this.BindThemeBorder(this._animLeftHost, "Theme.Border");
        UIElement.SetGridColumn(this._animLeftHost, 0);

        this._animSmHost = this.BuildMotionSmPanel();
        this._animLeftHost.Child = this._animSmHost;

        var leftSplit = this.MakeAnimColumnSplitter(this._animTimelineActiveGrid, 0, 180.0f, 480.0f);
        UIElement.SetGridColumn(leftSplit, 1);

        // Col 2: Center Shared Timeline
        var centerPane = this.BuildSharedTimelineCenterPane();
        UIElement.SetGridColumn(centerPane, 2);

        var rightSplit = this.MakeAnimColumnSplitter(this._animTimelineActiveGrid, 4, 180.0f, 420.0f);
        UIElement.SetGridColumn(rightSplit, 3);

        // Col 4: Right Interactive Easing Curve + Spring Physics
        var rightPane = this.BuildEasingAndSpringRightPane();
        UIElement.SetGridColumn(rightPane, 4);

        this._animTimelineActiveGrid.AddChild(this._animLeftHost);
        this._animTimelineActiveGrid.AddChild(leftSplit);
        this._animTimelineActiveGrid.AddChild(centerPane);
        this._animTimelineActiveGrid.AddChild(rightSplit);
        this._animTimelineActiveGrid.AddChild(rightPane);

        root.AddChild(this._animIdleOverlay);
        root.AddChild(this._animXamlHost);
        root.AddChild(this._animTimelineActiveGrid);

        this.SyncAnimationDeckForDocumentKind();
        return root;
    }

    private Thumb MakeAnimColumnSplitter(Grid targetGrid, int targetCol, float minW, float maxW) {
        var self = this;
        var sp = new Thumb();
        sp.Width = 4.0f;
        this.BindThemeBackground(sp, "Theme.Border");
        sp.DragDelta += (object s, DragDeltaEventArgs e) => {
            if (targetGrid == null) { return; }
            if (targetGrid == self._animXamlHost) {
                self._animXamlLeftW = Math.Clampf(self._animXamlLeftW + e.HorizontalChange, minW, maxW);
                targetGrid.SetColumnDefinitions(EditorMath.IntToStr(EditorMath.RoundToInt(self._animXamlLeftW)) + ",4,*");
                self.SyncXamlStatesScrollContentWidth(self._animXamlLeftW);
            } else if (targetGrid == self._animTimelineActiveGrid) {
                if (targetCol == 0) {
                    self._animLeftW = Math.Clampf(self._animLeftW + e.HorizontalChange, minW, maxW);
                } else {
                    self._animRightW = Math.Clampf(self._animRightW - e.HorizontalChange, minW, maxW);
                }
                bool showL = (self._activeStageDocKind == "motion");
                string lPart = showL ? (EditorMath.IntToStr(EditorMath.RoundToInt(self._animLeftW)) + ",4,") : "0,0,";
                targetGrid.SetColumnDefinitions(lPart + "*,4," + EditorMath.IntToStr(EditorMath.RoundToInt(self._animRightW)));
            }
        };
        return sp;
    }

    private Grid BuildMotionSmPanel() {
        var self = this;
        var g = new Grid();
        g.SetRowDefinitions("28,*");

        var hdr = new Border();
        hdr.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        hdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(hdr, "Theme.BgSurface");
        this.BindThemeBorder(hdr, "Theme.Border");
        UIElement.SetGridRow(hdr, 0);

        var hRow = new Grid();
        hRow.SetColumnDefinitions("*,Auto");

        this._animSmTitleText = new TextBlock();
        this._animSmTitleText.FontSize = 12.0f;
        this._animSmTitleText.FontWeight = "SemiBold";
        this._animSmTitleText.VerticalAlignment = VerticalAlignment.Center;
        this._animSmTitleText.Text = "SM: Base";
        this.BindThemeForeground(this._animSmTitleText, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._animSmTitleText, 0);

        var hBtns = new StackPanel();
        hBtns.Orientation = Orientation.Horizontal;
        hBtns.Spacing = 3.0f;
        UIElement.SetGridColumn(hBtns, 1);

        this._animSmLayerBtn = new Button();
        this._animSmLayerBtn.Height = 22.0f;
        this._animSmLayerBtn.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._animSmLayerBtn.SetContent("Layer");
        this.StyleFlatButton(this._animSmLayerBtn);
        this._animSmLayerBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_cycle_layer", "");
        };

        this._animSmAddStateBtn = new Button();
        this._animSmAddStateBtn.Height = 22.0f;
        this._animSmAddStateBtn.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._animSmAddStateBtn.SetContent(this.LocText("BtnMotionAddState", "+State"));
        this.StyleFlatButton(this._animSmAddStateBtn);
        this._animSmAddStateBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_sm_state", "");
        };

        this._animSmAddTransBtn = new Button();
        this._animSmAddTransBtn.Height = 22.0f;
        this._animSmAddTransBtn.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._animSmAddTransBtn.SetContent(this.LocText("BtnMotionAddTrans", "+Trans"));
        this.StyleFlatButton(this._animSmAddTransBtn);
        this._animSmAddTransBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_transition", "");
        };

        this._animSmAddCondBtn = new Button();
        this._animSmAddCondBtn.Height = 22.0f;
        this._animSmAddCondBtn.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._animSmAddCondBtn.SetContent(this.LocText("BtnMotionAddCond", "+Cond"));
        this.StyleFlatButton(this._animSmAddCondBtn);
        this._animSmAddCondBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_condition", "");
        };

        this._animSmForceBtn = new Button();
        this._animSmForceBtn.Height = 22.0f;
        this._animSmForceBtn.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._animSmForceBtn.SetContent(this.LocText("BtnMotionForceState", "Force"));
        this.StyleFlatButton(this._animSmForceBtn);
        this._animSmForceBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_force_state", "");
        };

        hBtns.AddChild(this._animSmLayerBtn);
        hBtns.AddChild(this._animSmAddStateBtn);
        hBtns.AddChild(this._animSmAddTransBtn);
        hBtns.AddChild(this._animSmAddCondBtn);
        hBtns.AddChild(this._animSmForceBtn);
        hRow.AddChild(this._animSmTitleText);
        hRow.AddChild(hBtns);
        hdr.Child = hRow;

        var smCanvasHost = new Grid();
        UIElement.SetGridRow(smCanvasHost, 1);

        this.MotionSmGraph = new StudioMotionSmCanvas(this);
        this.MotionSmGraph.Name = "MotionSmGraph";
        this.MotionSmGraph.FlowDirection = "LeftToRight";

        this.MotionSmOverlayCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderMotionSmOverlay(dc);
        });
        this.MotionSmOverlayCanvas.IsHitTestVisible = false;
        this.MotionSmOverlayCanvas.FlowDirection = "LeftToRight";

        smCanvasHost.AddChild(this.MotionSmGraph);
        smCanvasHost.AddChild(this.MotionSmOverlayCanvas);

        g.AddChild(hdr);
        g.AddChild(smCanvasHost);
        return g;
    }

    private Grid BuildSharedTimelineCenterPane() {
        var self = this;
        var g = new Grid();
        g.SetRowDefinitions("32,*");

        var tbar = new Border();
        tbar.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        tbar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(tbar, "Theme.BgHeader");
        this.BindThemeBorder(tbar, "Theme.Border");
        UIElement.SetGridRow(tbar, 0);

        var tScroll = new ScrollViewer();
        tScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
        tScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;

        var tRow = new Grid();
        tRow.SetColumnDefinitions("Auto,*,Auto");

        var leftControls = new StackPanel();
        leftControls.Orientation = Orientation.Horizontal;
        leftControls.Spacing = 2.5f;
        leftControls.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(leftControls, 0);

        this._btnAnimRec = new Button();
        this._btnAnimRec.Height = 22.0f;
        this._btnAnimRec.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._btnAnimRec.SetContent("● " + this.LocText("BtnRec", "REC"));
        this._btnAnimRec.Click += (object s, RoutedEventArgs e) => {
            if (self._animTimelineMode == "motion" || self._animTimelineMode == "seq") {
                self.DispatchCommand("seq_toggle_autokey", "");
            }
        };

        this._btnAnimPlay = new Button();
        this._btnAnimPlay.Width = 24.0f;
        this._btnAnimPlay.Height = 22.0f;
        this._btnAnimPlay.Padding = new Thickness(0.0f);
        this.SetPureIconButtonContent(this._btnAnimPlay, "play", "Theme.TextSecondary", 11.5f);
        this._btnAnimPlay.Click += (object s, RoutedEventArgs e) => {
            bool isM = (self._animTimelineMode == "motion");
            if (self._animPlaying) {
                self.DispatchCommand(isM ? "motion_pause" : "seq_pause", "");
            } else {
                self.DispatchCommand(isM ? "motion_play" : "seq_play", "");
            }
        };

        this._btnAnimStop = new Button();
        this._btnAnimStop.Width = 24.0f;
        this._btnAnimStop.Height = 22.0f;
        this._btnAnimStop.Padding = new Thickness(0.0f);
        this.SetPureIconButtonContent(this._btnAnimStop, "stop", "Theme.TextSecondary", 11.0f);
        this._btnAnimStop.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand(self._animTimelineMode == "motion" ? "motion_stop" : "seq_stop", "");
        };

        this._animTimeReadout = new TextBlock();
        this._animTimeReadout.FontSize = 11.5f;
        this._animTimeReadout.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._animTimeReadout.VerticalAlignment = VerticalAlignment.Center;
        this._animTimeReadout.Margin = new Thickness(2.0f, 0.0f, 4.0f, 0.0f);
        this._animTimeReadout.Text = "0.00s / 1.00s";
        this.BindThemeForeground(this._animTimeReadout, "Theme.TextSecondary");

        this._btnAnimAddTrack = new Button();
        this._btnAnimAddTrack.Height = 22.0f;
        this._btnAnimAddTrack.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this._btnAnimAddTrack.SetContent(this.LocText("BtnAnimAddTrack", "+Track"));
        this._btnAnimAddTrack.Click += (object s, RoutedEventArgs e) => {
            if (self._animTimelineMode == "seq" || self._animTimelineMode == "motion") {
                self.DispatchCommand("seq_add_track", "");
            }
        };

        this._btnAnimAddKey = new Button();
        this._btnAnimAddKey.Height = 22.0f;
        this._btnAnimAddKey.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this._btnAnimAddKey.SetContent(this.LocText("BtnAnimAddKey", "+Key"));
        this._btnAnimAddKey.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("seq_add_key", "");
        };

        this._btnAnimDelKey = new Button();
        this._btnAnimDelKey.Height = 22.0f;
        this._btnAnimDelKey.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this._btnAnimDelKey.SetContent(this.LocText("BtnSeqDelete", "Del Key"));
        this._btnAnimDelKey.Click += (object s, RoutedEventArgs e) => {
            if (self._animTimelineMode == "seq" || self._animTimelineMode == "motion") {
                string enc = "";
                for (int ki = 0; ki < self._aKeySel.Length; ki += 1) {
                    if (self._aKeySel[ki]) {
                        enc = self.EncodePayloadPair("extra.keys",
                            EditorMath.IntToStr(self._aKeyTrIdx[ki]) + ":" + EditorMath.IntToStr(self._aKeyLocalIdx[ki]));
                        break;
                    }
                }
                if (enc.Length == 0 && self._aActiveKeyGlobalIdx >= 0) {
                    for (int ki = 0; ki < self._aKeyGlobalIdx.Length; ki += 1) {
                        if (self._aKeyGlobalIdx[ki] == self._aActiveKeyGlobalIdx) {
                            enc = self.EncodePayloadPair("extra.keys",
                                EditorMath.IntToStr(self._aKeyTrIdx[ki]) + ":" + EditorMath.IntToStr(self._aKeyLocalIdx[ki]));
                            break;
                        }
                    }
                }
                self.DispatchCommand("seq_delete_keys", enc);
            }
        };

        leftControls.AddChild(this._btnAnimRec);
        leftControls.AddChild(this._btnAnimPlay);
        leftControls.AddChild(this._btnAnimStop);
        leftControls.AddChild(this._animTimeReadout);
        leftControls.AddChild(this._btnAnimAddTrack);
        leftControls.AddChild(this._btnAnimAddKey);
        leftControls.AddChild(this._btnAnimDelKey);

        var rightControls = new StackPanel();
        rightControls.Orientation = Orientation.Horizontal;
        rightControls.Spacing = 4.0f;
        rightControls.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightControls, 2);

        this._btnAnimAddClip = new Button();
        this._btnAnimAddClip.Height = 22.0f;
        this._btnAnimAddClip.Padding = new Thickness(5.5f, 0.0f, 5.5f, 0.0f);
        this._btnAnimAddClip.SetContent(this.LocText("BtnMotionAddClip", "+Clip"));
        this.StyleFlatButton(this._btnAnimAddClip);
        this._btnAnimAddClip.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_clip", "");
        };

        this._btnAnimClipSwitch = this.MakeDropdownButton("Clip", "Select Active Animation Clip", "Theme.BgInput", "Theme.TextSecondary");
        this._btnAnimClipSwitch.Height = 22.0f;
        this.BuildAnimClipPopup();
        this._btnAnimClipSwitch.Click += (object s, RoutedEventArgs e) => {
            if (self._animClipPopup != null) {
                self.RebuildAnimClipPopupList();
                self._animClipPopup.IsOpen = !self._animClipPopup.IsOpen;
            } else {
                self.DispatchCommand("motion_cycle_clip", "");
            }
        };

        this._btnAnimDopeCurve = new Button();
        this._btnAnimDopeCurve.Height = 22.0f;
        this._btnAnimDopeCurve.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnAnimDopeCurve.SetContent(this.LocText("BtnAnimDopeSheet", "Dope"));
        this._btnAnimDopeCurve.Click += (object s, RoutedEventArgs e) => {
            self._animCurveView = !self._animCurveView;
            self.RefreshAnimTimelineChrome();
        };

        var unitRow = new StackPanel();
        this._btnAnimUnitFrames = new Button();
        this._btnAnimUnitFrames.Height = 20.0f;
        this._btnAnimUnitFrames.Padding = new Thickness(5.5f, 0.0f, 5.5f, 0.0f);
        this._btnAnimUnitFrames.FontSize = 11.0f;
        this._btnAnimUnitFrames.SetContent(this.LocText("TimelineUnitFrames", "Frames"));
        this._btnAnimUnitFrames.SetToolTip("Display timeline ruler and playhead in 60fps integer frames");
        this.StyleRestrainedTogglePill(this._btnAnimUnitFrames, this._animShowFrames, true);
        this._btnAnimUnitFrames.Click += (object s, RoutedEventArgs e) => {
            self._animShowFrames = true;
            self.RefreshAnimTimelineChrome();
            if (self._animTimelineDopeCanvas != null) { self._animTimelineDopeCanvas.InvalidateDraw(); }
        };

        this._btnAnimUnitSec = new Button();
        this._btnAnimUnitSec.Height = 20.0f;
        this._btnAnimUnitSec.Padding = new Thickness(5.5f, 0.0f, 5.5f, 0.0f);
        this._btnAnimUnitSec.FontSize = 11.0f;
        this._btnAnimUnitSec.SetContent(this.LocText("TimelineUnitSec", "Sec"));
        this._btnAnimUnitSec.SetToolTip("Display timeline ruler and playhead in seconds");
        this.StyleRestrainedTogglePill(this._btnAnimUnitSec, !this._animShowFrames, true);
        this._btnAnimUnitSec.Click += (object s, RoutedEventArgs e) => {
            self._animShowFrames = false;
            self.RefreshAnimTimelineChrome();
            if (self._animTimelineDopeCanvas != null) { self._animTimelineDopeCanvas.InvalidateDraw(); }
        };
        unitRow.AddChild(this._btnAnimUnitFrames);
        unitRow.AddChild(this._btnAnimUnitSec);
        Border unitWell = this.MakeSegmentedCapsuleHost(unitRow);

        rightControls.AddChild(unitWell);
        rightControls.AddChild(this._btnAnimAddClip);
        rightControls.AddChild(this._btnAnimClipSwitch);
        rightControls.AddChild(this._btnAnimDopeCurve);

        tRow.AddChild(leftControls);
        tRow.AddChild(rightControls);
        tScroll.Content = tRow;
        tbar.Child = tScroll;

        var dopeWrap = new Grid();
        UIElement.SetGridRow(dopeWrap, 1);

        this._animTimelineDopeCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnimTimelineDopeSheet(dc);
        });
        this._animTimelineDopeCanvas.FlowDirection = "LeftToRight";
        this._animTimelineDopeCanvas.Focusable = true;
        this._animTimelineDopeCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnAnimTimelinePointerDown(e);
        };
        this._animTimelineDopeCanvas.MouseMiddleButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnAnimTimelineMiddleDown(e);
        };
        this._animTimelineDopeCanvas.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnAnimTimelineMiddleUp(e);
        };
        this._animTimelineDopeCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnAnimTimelinePointerMove(e);
        };
        this._animTimelineDopeCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnAnimTimelinePointerUp(e);
        };
        this._animTimelineDopeCanvas.MouseWheel += (object s, MouseWheelEventArgs e) => {
            self.OnAnimTimelineWheel(e);
        };
        this._animTimelineDopeCanvas.KeyDown += (object s, KeyEventArgs e) => {
            self.OnAnimTimelineKeyDown(e);
        };
        dopeWrap.AddChild(this._animTimelineDopeCanvas);
        if (this.PaneRootSequencer != null) {
            this.PaneRootSequencer.Visibility = Visibility.Collapsed;
            dopeWrap.AddChild(this.PaneRootSequencer);
        }

        g.AddChild(tbar);
        g.AddChild(dopeWrap);
        return g;
    }

    internal void BuildAnimClipPopup() {
        this._animClipPopup = new Popup();
        this._animClipPopup.PlacementTarget = this._btnAnimClipSwitch;
        this._animClipPopup.Placement = "Bottom";
        this._animClipPopup.StaysOpen = false;

        var box = new Border();
        box.Padding = new Thickness(4.0f);
        this.StyleFloatingOverlaySurface(box, 6.0f);

        this._animClipPopupList = new StackPanel();
        this._animClipPopupList.Orientation = Orientation.Vertical;
        this._animClipPopupList.Spacing = 2.0f;
        box.Child = this._animClipPopupList;
        this._animClipPopup.Child = box;
    }

    internal void RebuildAnimClipPopupList() {
        if (this._animClipPopupList == null) { return; }
        this._animClipPopupList.ClearChildren();
        var self = this;
        for (int i = 0; i < this._mSmClipNames.Length; i += 1) {
            int ci = i;
            string cname = this._mSmClipNames[i];
            var b = new Button();
            b.Height = 22.0f;
            b.MinWidth = 110.0f;
            b.HorizontalContentAlignment = HorizontalAlignment.Left;
            b.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
            b.SetContent((ci == this._mSmActiveClipIdx ? "● " : "  ") + cname);
            this.StyleFlatButton(b);
            b.Click += (object s, RoutedEventArgs e) => {
                if (self._animClipPopup != null) { self._animClipPopup.IsOpen = false; }
                string enc = self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(ci))
                    + self.EncodePayloadPair("floatVal", self.FloatToStr((float)ci));
                self.DispatchCommand("motion_select_clip", enc);
            };
            this._animClipPopupList.AddChild(b);
        }
    }

    private Border BuildEasingAndSpringRightPane() {
        var self = this;
        var root = new Border();
        root.BorderThickness = new Thickness(1.0f, 0.0f, 0.0f, 0.0f);
        root.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        this.BindThemeBackground(root, "Theme.BgPanel");
        this.BindThemeBorder(root, "Theme.Border");

        var col = new Grid();
        col.SetRowDefinitions("Auto,Auto,*,Auto");

        this._animEasingHeaderText = new TextBlock();
        this._animEasingHeaderText.FontSize = 11.5f;
        this._animEasingHeaderText.FontWeight = "SemiBold";
        this._animEasingHeaderText.Text = this.LocText("HdrEasingCurve", "Curve") + " · Out";
        this.BindThemeForeground(this._animEasingHeaderText, "Theme.TextSecondary");
        UIElement.SetGridRow(this._animEasingHeaderText, 0);

        // Compact Segmented Preset Capsule (never overflows 238px inspector width)
        var presetRow = new StackPanel();
        this._btnEaseLinear = this.MakeEasePresetButton("Linear", 0, 0.33f, 0.33f, 0.67f, 0.67f);
        this._btnEaseCubicOut = this.MakeEasePresetButton("Out", 2, 0.22f, 1.00f, 0.36f, 1.00f);
        this._btnEaseInOut = this.MakeEasePresetButton("InOut", 2, 0.45f, 0.00f, 0.55f, 1.00f);
        this._btnEaseBackOut = this.MakeEasePresetButton("Back", 2, 0.34f, 1.32f, 0.64f, 1.00f);
        this._btnEaseSpring = this.MakeEasePresetButton("Spring", 4, 0.20f, 1.15f, 0.35f, 0.98f);
        presetRow.AddChild(this._btnEaseLinear);
        presetRow.AddChild(this._btnEaseCubicOut);
        presetRow.AddChild(this._btnEaseInOut);
        presetRow.AddChild(this._btnEaseBackOut);
        presetRow.AddChild(this._btnEaseSpring);
        Border presetWell = this.MakeSegmentedCapsuleHost(presetRow);
        presetWell.Margin = new Thickness(0.0f, 4.0f, 0.0f, 4.0f);
        UIElement.SetGridRow(presetWell, 1);

        // Interactive Bezier Easing Canvas
        var canvasCard = new Border();
        canvasCard.BorderThickness = new Thickness(1.0f);
        canvasCard.CornerRadius = new CornerRadius(4.0f);
        this.BindThemeBackground(canvasCard, "Theme.BgDeep");
        this.BindThemeBorder(canvasCard, "Theme.Border");
        UIElement.SetGridRow(canvasCard, 2);

        this._animEasingCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnimEasingCanvas(dc);
        });
        this._animEasingCanvas.FlowDirection = "LeftToRight";
        this._animEasingCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnAnimEasingPointerDown(e);
        };
        this._animEasingCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnAnimEasingPointerMove(e);
        };
        this._animEasingCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnAnimEasingPointerUp(e);
        };
        canvasCard.Child = this._animEasingCanvas;

        // Bottom Spring Physics & Numeric readout
        this._animSpringPanel = new Border();
        this._animSpringPanel.Margin = new Thickness(0.0f, 4.0f, 0.0f, 0.0f);
        this._animSpringPanel.Padding = new Thickness(4.0f);
        this._animSpringPanel.CornerRadius = new CornerRadius(4.0f);
        this._animSpringPanel.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(this._animSpringPanel, "Theme.BgSurface");
        this.BindThemeBorder(this._animSpringPanel, "Theme.Border");
        UIElement.SetGridRow(this._animSpringPanel, 3);

        var sCol = new StackPanel();
        sCol.Orientation = Orientation.Vertical;
        sCol.Spacing = 3.0f;

        this._animEasingValuesText = new TextBlock();
        this._animEasingValuesText.FontSize = 11.5f;
        this._animEasingValuesText.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._animEasingValuesText.Text = "(0.22, 1.00, 0.36, 1.00)";
        this.BindThemeForeground(this._animEasingValuesText, "Theme.TextMuted");
        sCol.AddChild(this._animEasingValuesText);

        var spRow = new Grid();
        spRow.SetColumnDefinitions("*,*,*,Auto");

        this._animSpringStiffBox = new TextBox();
        this.StyleStudioTextBox(this._animSpringStiffBox);
        this._animSpringStiffBox.Height = 22.0f;
        this._animSpringStiffBox.FontSize = 11.5f;
        this._animSpringStiffBox.PlaceholderText = "Stiff";
        UIElement.SetGridColumn(this._animSpringStiffBox, 0);

        this._animSpringDampBox = new TextBox();
        this.StyleStudioTextBox(this._animSpringDampBox);
        this._animSpringDampBox.Height = 22.0f;
        this._animSpringDampBox.FontSize = 11.5f;
        this._animSpringDampBox.PlaceholderText = "Damp";
        this._animSpringDampBox.Margin = new Thickness(3.0f, 0.0f, 0.0f, 0.0f);
        UIElement.SetGridColumn(this._animSpringDampBox, 1);

        this._animSpringMassBox = new TextBox();
        this.StyleStudioTextBox(this._animSpringMassBox);
        this._animSpringMassBox.Height = 22.0f;
        this._animSpringMassBox.FontSize = 11.5f;
        this._animSpringMassBox.PlaceholderText = "Mass";
        this._animSpringMassBox.Margin = new Thickness(3.0f, 0.0f, 0.0f, 0.0f);
        UIElement.SetGridColumn(this._animSpringMassBox, 2);

        this._btnAnimSpringApply = new Button();
        this._btnAnimSpringApply.Height = 22.0f;
        this._btnAnimSpringApply.Margin = new Thickness(3.0f, 0.0f, 0.0f, 0.0f);
        this._btnAnimSpringApply.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._btnAnimSpringApply.SetContent(this.LocText("BtnApply", "Apply"));
        this.StyleFlatButton(this._btnAnimSpringApply);
        this._btnAnimSpringApply.Click += (object s, RoutedEventArgs e) => {
            self.CommitAnimSpringParameters();
        };
        UIElement.SetGridColumn(this._btnAnimSpringApply, 3);

        spRow.AddChild(this._animSpringStiffBox);
        spRow.AddChild(this._animSpringDampBox);
        spRow.AddChild(this._animSpringMassBox);
        spRow.AddChild(this._btnAnimSpringApply);
        sCol.AddChild(spRow);
        this._animSpringPanel.Child = sCol;

        col.AddChild(this._animEasingHeaderText);
        col.AddChild(presetWell);
        col.AddChild(canvasCard);
        col.AddChild(this._animSpringPanel);
        root.Child = col;
        return root;
    }

    private Button MakeEasePresetButton(string label, int interpKind, float p0, float p1, float p2, float p3) {
        var self = this;
        int capInterp = interpKind;
        float cp0 = p0;
        float cp1 = p1;
        float cp2 = p2;
        float cp3 = p3;
        var b = new Button();
        b.Height = 20.0f;
        b.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        b.FontSize = 11.0f;
        b.SetContent(label);
        this.StyleRestrainedTogglePill(b, false, true);
        b.Click += (object s, RoutedEventArgs e) => {
            self._aEaseInterp = capInterp;
            self._aEaseP0 = cp0;
            self._aEaseP1 = cp1;
            self._aEaseP2 = cp2;
            self._aEaseP3 = cp3;
            self.CommitAnimKeyframeEasing(capInterp, cp0, cp1, cp2, cp3);
        };
        return b;
    }

    internal void CommitAnimKeyframeEasing(int interpKind, float p0, float p1, float p2, float p3) {
        if (this._animTimelineMode == "motion") {
            string enc = this.EncodePayloadPair("extra.interpKind", EditorMath.IntToStr(interpKind))
                + this.EncodePayloadPair("extra.p0", this.FloatToStr(p0))
                + this.EncodePayloadPair("extra.p1", this.FloatToStr(p1))
                + this.EncodePayloadPair("extra.p2", this.FloatToStr(p2))
                + this.EncodePayloadPair("extra.p3", this.FloatToStr(p3));
            if (this._aActiveKeyGlobalIdx >= 0) {
                enc = enc + this.EncodePayloadPair("extra.keyframeGlobalIndex", EditorMath.IntToStr(this._aActiveKeyGlobalIdx));
            }
            this.DispatchCommand("motion_set_keyframe_easing", enc);
        } else if (this._animTimelineMode == "seq") {
            int seqMode = (interpKind == 0) ? 0 : (interpKind == 1 ? 1 : 2);
            string enc = this.EncodePayloadPair("extra.mode", EditorMath.IntToStr(seqMode));
            if (this._aActiveTrackGlobalIdx >= 0 && this._aActiveKeyGlobalIdx >= 0) {
                enc = enc + this.EncodePayloadPair("extra.trackIdx", EditorMath.IntToStr(this._aActiveTrackGlobalIdx))
                    + this.EncodePayloadPair("extra.keyIdx", EditorMath.IntToStr(this._aActiveKeyGlobalIdx));
            }
            if (seqMode == 2) {
                float outT = (p1 - 0.5f) / 0.35f;
                float inT = (p3 - 0.5f) / 0.35f;
                enc = enc + this.EncodePayloadPair("extra.outTangent", this.FloatToStr(outT))
                    + this.EncodePayloadPair("extra.inTangent", this.FloatToStr(inT));
            }
            this.DispatchCommand("seq_set_tangent_mode", enc);
        }
        if (this._animEasingCanvas != null) { this._animEasingCanvas.InvalidateDraw(); }
        this.RefreshAnimEasingChrome();
    }

    internal void CommitAnimSpringParameters() {
        if (this._animTimelineMode != "motion") { return; }
        float stiff = this._animSpringStiffBox != null ? ParseUtil.ParseFloat(this._animSpringStiffBox.Text, this._aSpringStiff) : this._aSpringStiff;
        float damp = this._animSpringDampBox != null ? ParseUtil.ParseFloat(this._animSpringDampBox.Text, this._aSpringDamp) : this._aSpringDamp;
        float mass = this._animSpringMassBox != null ? ParseUtil.ParseFloat(this._animSpringMassBox.Text, this._aSpringMass) : this._aSpringMass;
        string enc = this.EncodePayloadPair("extra.stiffness", this.FloatToStr(Math.Maxf(0.0f, stiff)))
            + this.EncodePayloadPair("extra.damping", this.FloatToStr(Math.Maxf(0.0f, damp)))
            + this.EncodePayloadPair("extra.mass", this.FloatToStr(Math.Maxf(0.05f, mass)));
        if (this._aActiveTrackGlobalIdx >= 0) {
            enc = enc + this.EncodePayloadPair("extra.trackGlobalIndex", EditorMath.IntToStr(this._aActiveTrackGlobalIdx));
        }
        this.DispatchCommand("motion_patch_track_spring", enc);
    }

    public string HostGetBottomActivePaneId() {
        if (this.MainDock == null) { return ""; }
        DockTabGroup grp = this.MainDock.ZoneGroup(DockZone.Bottom);
        if (grp != null) {
            DockPane act = grp.ActivePane();
            if (act != null) { return act.PaneId; }
        }
        return "";
    }

    public void SyncAnimationDeckForDocumentKind() {
        string k = this._activeStageDocKind;
        bool enteredXaml = (k == "xaml" && this._lastSyncedAnimDocKind != "xaml");
        this._lastSyncedAnimDocKind = k == null ? "" : k;
        bool isXaml = (k == "xaml");
        bool isMotion = (k == "motion");
        bool isSeq = (k == "seq") || (k == "scene" && this._animHasSceneSeq);
        bool isIdle = !isXaml && !isMotion && !isSeq;

        if (enteredXaml && this.MainDock != null) {
            this.MainDock.ActivatePane("animation");
        }

        if (this._animIdleOverlay != null) {
            this._animIdleOverlay.Visibility = isIdle ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animXamlHost != null) {
            this._animXamlHost.Visibility = isXaml ? Visibility.Visible : Visibility.Collapsed;
            if (isXaml) {
                this.SyncXamlStatesScrollBarAutoHide();
                this.SyncXamlStatesScrollContentWidth(this._animXamlLeftW);
            }
        }
        if (this._animTimelineActiveGrid != null) {
            this._animTimelineActiveGrid.Visibility = (isMotion || isSeq) ? Visibility.Visible : Visibility.Collapsed;
            string lPart = isMotion ? (EditorMath.IntToStr(EditorMath.RoundToInt(this._animLeftW)) + ",4,") : "0,0,";
            this._animTimelineActiveGrid.SetColumnDefinitions(lPart + "*,4," + EditorMath.IntToStr(EditorMath.RoundToInt(this._animRightW)));
        }
        if (this._animLeftHost != null) {
            this._animLeftHost.Visibility = isMotion ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAnimAddClip != null) {
            this._btnAnimAddClip.Visibility = isMotion ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAnimClipSwitch != null) {
            this._btnAnimClipSwitch.Visibility = isMotion ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animSpringPanel != null) {
            this._animSpringPanel.Visibility = isMotion ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        if (this._animEasingCanvas != null) { this._animEasingCanvas.InvalidateDraw(); }
    }

    // -------------------------------------------------------------------------
    // 5. Host* Receivers for Motion SM Graph & Shared Animation Timeline
    // -------------------------------------------------------------------------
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
            this.SetDropdownButtonLabel(this._btnAnimClipSwitch, "Clip: " + cur, "Theme.TextSecondary");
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
    }

    public void HostCommitMotionSmGraph() {
        if (this._animSmTitleText != null) {
            this._animSmTitleText.Text = this._animSmName + " (" + this._animSmLayerName + ")";
        }
        if (this._animSmLayerBtn != null) {
            this._animSmLayerBtn.SetContent(this._animSmLayerName);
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
                nd.AccentRgba = (nd.NodeId == this._mSmSelectedStateId) ? this.ThemeRgba("Theme.Accent", 255u) : this.ThemeRgba("Theme.Border", 255u);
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
            if (!this._mSmDragNode && !this._mSmPanning && !this._mSmMmbPanning && gNodes.Length > 0) {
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
                float availW = (this.MotionSmGraph.ActualWidth > 60.0f) ? this.MotionSmGraph.ActualWidth : (this._animLeftW - 8.0f);
                float availH = (this.MotionSmGraph.ActualHeight > 50.0f) ? this.MotionSmGraph.ActualHeight : 140.0f;
                float spanX = Math.Maxf(130.0f, maxX - minX + 42.0f);
                float spanY = Math.Maxf(64.0f, maxY - minY + 32.0f);
                if (maxX > availW - 10.0f || minX < 8.0f) {
                    float zx = (availW - 24.0f) / spanX;
                    float zy = (availH - 20.0f) / spanY;
                    float zFit = Math.Clampf(Math.Minf(zx, zy), 0.45f, 1.0f);
                    this.MotionSmGraph.Zoom = zFit;
                    this.MotionSmGraph.PanX = (availW - (maxX - minX) * zFit) * 0.5f - minX * zFit;
                    this.MotionSmGraph.PanY = (availH - (maxY - minY) * zFit) * 0.5f - minY * zFit;
                }
            }
            this.MotionSmGraph.InvalidateGraph();
        }
        if (this.MotionSmOverlayCanvas != null) {
            this.MotionSmOverlayCanvas.InvalidateDraw();
        }
    }

    public void HostSetAnimTimelineHeader(string mode, string clipName, float curTime, float duration, bool isPlaying, bool autoKey, string statusText) {
        this._animTimelineMode = (mode == "motion") ? "motion" : "seq";
        this._animClipName = clipName == null ? "" : clipName;
        this._animCurTime = curTime;
        this._animDuration = duration > 0.05f ? duration : 0.05f;
        if (!this._animViewInitialized || Math.Absf(this._animViewLastDur - this._animDuration) > 0.001f) {
            this._animViewStart = 0.0f;
            this._animViewEnd = this._animDuration;
            this._animViewInitialized = true;
            this._animViewLastDur = this._animDuration;
        }
        this._animPlaying = isPlaying;
        this._animRec = autoKey;
        this._animStatusSummary = statusText == null ? "" : statusText;
    }

    public void HostSetAnimPlayheadState(string mode, float curTime, float duration, bool isPlaying, string statusText) {
        this._animTimelineMode = (mode == "motion") ? "motion" : "seq";
        this._animCurTime = curTime;
        this._animDuration = duration > 0.05f ? duration : 0.05f;
        bool playChanged = (this._animPlaying != isPlaying);
        this._animPlaying = isPlaying;
        this._animStatusSummary = statusText == null ? "" : statusText;
        if (this._animTimeReadout != null) {
            if (this._animShowFrames) {
                int curF = EditorMath.RoundToInt(this._animCurTime * 60.0f);
                int totF = EditorMath.Maxi(1, EditorMath.RoundToInt(this._animDuration * 60.0f));
                this._animTimeReadout.Text = "F" + EditorMath.IntToStr(curF) + " / " + EditorMath.IntToStr(totF) + "f";
            } else {
                this._animTimeReadout.Text = this.FormatFixed2(this._animCurTime) + "s / " + this.FormatFixed2(this._animDuration) + "s";
            }
        }
        if (playChanged && this._btnAnimPlay != null) {
            this.StyleActionToggleButton(this._btnAnimPlay, this._animPlaying);
            this.SetPureIconButtonContent(this._btnAnimPlay, this._animPlaying ? "pause" : "play", this._animPlaying ? "Theme.Success" : "Theme.TextSecondary", 11.5f);
        }
        if (this._animTimelineDopeCanvas != null) {
            this._animTimelineDopeCanvas.InvalidateDraw();
        }
    }

    public void HostClearAnimTimelineTracks() {
        this._aTrLocalIdx = new int[0];
        this._aTrGlobalIdx = new int[0];
        this._aTrLabels = new string[0];
        this._aTrActive = new bool[0];
        this._aTrStiff = new float[0];
        this._aTrDamp = new float[0];
        this._aTrMass = new float[0];

        if (!this._aKeyDragging) {
            this._aKeyTrIdx = new int[0];
            this._aKeyLocalIdx = new int[0];
            this._aKeyGlobalIdx = new int[0];
            this._aKeyTimes = new float[0];
            this._aKeyVals = new float[0];
            this._aKeyInterp = new int[0];
            this._aKeyP0 = new float[0];
            this._aKeyP1 = new float[0];
            this._aKeyP2 = new float[0];
            this._aKeyP3 = new float[0];
            this._aKeySel = new bool[0];
        }

        this._aEvTimes = new float[0];
        this._aEvNames = new string[0];
    }

    public void HostAddAnimTimelineTrack(int localIdx, int globalIdx, string label, bool isActive, float stiff, float damp, float mass) {
        this._aTrLocalIdx.Push(localIdx);
        this._aTrGlobalIdx.Push(globalIdx);
        this._aTrLabels.Push(label == null ? "Track" : label);
        this._aTrActive.Push(isActive);
        this._aTrStiff.Push(stiff);
        this._aTrDamp.Push(damp);
        this._aTrMass.Push(mass);
    }

    public void HostAddAnimTimelineKey(int trackIdx, int keyIdx, int keyGlobalIdx, float timeSec, float val, int interpKind, float p0, float p1, float p2, float p3, bool selected) {
        if (this._aKeyDragging) { return; }
        this._aKeyTrIdx.Push(trackIdx);
        this._aKeyLocalIdx.Push(keyIdx);
        this._aKeyGlobalIdx.Push(keyGlobalIdx);
        this._aKeyTimes.Push(timeSec);
        this._aKeyVals.Push(val);
        this._aKeyInterp.Push(interpKind);
        this._aKeyP0.Push(p0);
        this._aKeyP1.Push(p1);
        this._aKeyP2.Push(p2);
        this._aKeyP3.Push(p3);
        this._aKeySel.Push(selected);
    }

    public void HostAddAnimTimelineEvent(float timeSec, string evName) {
        this._aEvTimes.Push(timeSec);
        this._aEvNames.Push(evName == null ? "Event" : evName);
    }

    public void HostSetAnimTimelineEasing(int interpKind, float p0, float p1, float p2, float p3, float stiff, float damp, float mass, int activeTrackGlobalIdx, int activeKeyGlobalIdx) {
        this._aEaseInterp = interpKind;
        this._aEaseP0 = p0;
        this._aEaseP1 = p1;
        this._aEaseP2 = p2;
        this._aEaseP3 = p3;
        this._aSpringStiff = stiff;
        this._aSpringDamp = damp;
        this._aSpringMass = mass > 0.01f ? mass : 1.0f;
        this._aActiveTrackGlobalIdx = activeTrackGlobalIdx;
        this._aActiveKeyGlobalIdx = activeKeyGlobalIdx;
        if (this._animSpringStiffBox != null) { this._animSpringStiffBox.Text = this.FormatFixed2(this._aSpringStiff); }
        if (this._animSpringDampBox != null) { this._animSpringDampBox.Text = this.FormatFixed2(this._aSpringDamp); }
        if (this._animSpringMassBox != null) { this._animSpringMassBox.Text = this.FormatFixed2(this._aSpringMass); }
    }

    public void HostCommitAnimTimeline() {
        this.RefreshAnimTimelineChrome();
        this.RefreshAnimEasingChrome();
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        if (this._animEasingCanvas != null) { this._animEasingCanvas.InvalidateDraw(); }
    }

    internal void RefreshAnimTimelineChrome() {
        if (this._animIdleTitleText != null) {
            this._animIdleTitleText.Text = this.LocText("AnimDeckIdleTitle", "Animation Deck Idle");
        }
        if (this._animIdleBodyText != null) {
            this._animIdleBodyText.Text = this.LocText("AnimIdleHint", "No animation timeline active for current document. See Diagnostics.");
        }
        if (this._animSmAddStateBtn != null) {
            this.StyleFlatButton(this._animSmAddStateBtn);
            this._animSmAddStateBtn.SetContent(this.LocText("BtnMotionAddState", "+State"));
        }
        if (this._animSmAddTransBtn != null) {
            this._animSmAddTransBtn.SetContent(this.LocText("BtnMotionAddTrans", "+Trans"));
        }
        if (this._animSmAddCondBtn != null) {
            this._animSmAddCondBtn.SetContent(this.LocText("BtnMotionAddCond", "+Cond"));
        }
        if (this._animSmForceBtn != null) {
            this._animSmForceBtn.SetContent(this.LocText("BtnMotionForceState", "Force"));
        }
        if (this._btnAnimAddClip != null) {
            this.StyleFlatButton(this._btnAnimAddClip);
            this._btnAnimAddClip.SetContent(this.LocText("BtnMotionAddClip", "+Clip"));
        }
        if (this._btnAnimUnitFrames != null) {
            this._btnAnimUnitFrames.SetContent(this.LocText("TimelineUnitFrames", "Frames"));
            this.StyleRestrainedTogglePill(this._btnAnimUnitFrames, this._animShowFrames, true);
        }
        if (this._btnAnimUnitSec != null) {
            this._btnAnimUnitSec.SetContent(this.LocText("TimelineUnitSec", "Sec"));
            this.StyleRestrainedTogglePill(this._btnAnimUnitSec, !this._animShowFrames, true);
        }
        if (this._animTimeReadout != null) {
            if (this._animShowFrames) {
                int curF = EditorMath.RoundToInt(this._animCurTime * 60.0f);
                int totF = EditorMath.Maxi(1, EditorMath.RoundToInt(this._animDuration * 60.0f));
                this._animTimeReadout.Text = "F" + EditorMath.IntToStr(curF) + " / " + EditorMath.IntToStr(totF) + "f";
            } else {
                this._animTimeReadout.Text = this.FormatFixed2(this._animCurTime) + "s / " + this.FormatFixed2(this._animDuration) + "s";
            }
        }
        if (this._btnAnimPlay != null) {
            this.StyleActionToggleButton(this._btnAnimPlay, this._animPlaying);
            this.SetPureIconButtonContent(this._btnAnimPlay, this._animPlaying ? "pause" : "play", this._animPlaying ? "Theme.Success" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnAnimRec != null) {
            this.StyleActionToggleButton(this._btnAnimRec, this._animRec);
            this._btnAnimRec.SetContent("● " + this.LocText("BtnRec", "REC"));
        }
        if (this._btnAnimDopeCurve != null) {
            this._btnAnimDopeCurve.Visibility = (this._animTimelineMode == "motion") ? Visibility.Collapsed : Visibility.Visible;
            this.StyleActionToggleButton(this._btnAnimDopeCurve, this._animCurveView);
            this._btnAnimDopeCurve.SetContent(this._animCurveView
                ? this.LocText("BtnAnimCurve", "Curve")
                : this.LocText("BtnAnimDopeSheet", "Dope"));
        }
        bool showSeqCurve = (this._animCurveView && this._animTimelineMode == "seq" && this.PaneRootSequencer != null);
        if (this._animTimelineDopeCanvas != null) {
            this._animTimelineDopeCanvas.Visibility = showSeqCurve ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this.PaneRootSequencer != null) {
            this.PaneRootSequencer.Visibility = showSeqCurve ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAnimClipSwitch != null) {
            string curClip = (this._mSmActiveClipIdx >= 0 && this._mSmActiveClipIdx < this._mSmClipNames.Length)
                ? this._mSmClipNames[this._mSmActiveClipIdx]
                : (this._animClipName.Length > 0 ? this._animClipName : "Clip");
            this.SetDropdownButtonLabel(this._btnAnimClipSwitch, "Clip: " + curClip, "Theme.TextSecondary");
        }
        if (this._btnAnimStop != null) {
            this.StyleFlatButton(this._btnAnimStop);
            this.SetPureIconButtonContent(this._btnAnimStop, "stop", "Theme.TextSecondary", 11.0f);
        }
        if (this._btnAnimAddTrack != null) {
            this.StyleFlatButton(this._btnAnimAddTrack);
            this._btnAnimAddTrack.SetContent(this.LocText("BtnAnimAddTrack", "+Track"));
            this._btnAnimAddTrack.Visibility = (this._animTimelineMode == "seq" || this._animTimelineMode == "motion") ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAnimAddKey != null) {
            this.StyleFlatButton(this._btnAnimAddKey);
            this._btnAnimAddKey.SetContent(this.LocText("BtnAnimAddKey", "+Key"));
        }
        if (this._btnAnimDelKey != null) {
            this.StyleFlatButton(this._btnAnimDelKey);
            this._btnAnimDelKey.SetContent(this.LocText("BtnSeqDelete", "Del Key"));
            this._btnAnimDelKey.Visibility = (this._animTimelineMode == "seq" || this._animTimelineMode == "motion") ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    internal void RefreshAnimEasingChrome() {
        bool isLin = (this._aEaseInterp == 0);
        bool isSpr = (this._aEaseInterp == 4);
        bool isCub = (this._aEaseInterp == 2) && Math.Absf(this._aEaseP0 - 0.22f) < 0.05f && this._aEaseP1 <= 1.05f;
        bool isIo = (this._aEaseInterp == 2) && Math.Absf(this._aEaseP0 - 0.45f) < 0.05f && this._aEaseP1 <= 1.05f;
        bool isBo = (this._aEaseInterp == 2) && this._aEaseP1 > 1.05f;
        string pName = isLin ? "Linear" : (isSpr ? "Spring" : (isBo ? "BackOut" : (isIo ? "InOut" : (isCub ? "CubicOut" : "Custom"))));
        if (this._animEasingHeaderText != null) {
            this._animEasingHeaderText.Text = this.LocText("HdrEasingCurve", "Curve") + " · " + pName;
        }
        if (this._btnAnimSpringApply != null) {
            this._btnAnimSpringApply.SetContent(this.LocText("BtnApply", "Apply"));
        }
        if (this._btnEaseLinear != null) { this.StyleRestrainedTogglePill(this._btnEaseLinear, isLin, true); }
        if (this._btnEaseCubicOut != null) { this.StyleRestrainedTogglePill(this._btnEaseCubicOut, isCub, true); }
        if (this._btnEaseInOut != null) { this.StyleRestrainedTogglePill(this._btnEaseInOut, isIo, true); }
        if (this._btnEaseBackOut != null) { this.StyleRestrainedTogglePill(this._btnEaseBackOut, isBo, true); }
        if (this._btnEaseSpring != null) { this.StyleRestrainedTogglePill(this._btnEaseSpring, isSpr, true); }
        if (this._animEasingValuesText != null) {
            this._animEasingValuesText.Text = "(" + this.FormatFixed2(this._aEaseP0)
                + ", " + this.FormatFixed2(this._aEaseP1)
                + ", " + this.FormatFixed2(this._aEaseP2)
                + ", " + this.FormatFixed2(this._aEaseP3) + ")";
        }
    }

    // -------------------------------------------------------------------------
    // 6. Motion SM Graph Pointer & Overlay Rendering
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
            this.DispatchCommand("motion_sm_select_state", "");
            if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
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
        this._mSmRmbCandidate = false;
        this._mSmRmbDidPan = false;
        if (!this._mSmMmbPanning) {
            this._mSmPanning = false;
            if (this.MotionSmGraph != null && !this._mSmWiring && !this._mSmDragNode) {
                this.MotionSmGraph.ReleaseMouseCapture();
            }
        }
        if (e != null) { e.Handled = true; }
    }

    public void OnMotionSmCanvasWheel(MouseWheelEventArgs e) {
        if (e == null || this.MotionSmGraph == null) { return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        float dx = Math.Absf(e.DeltaX) >= 20.0f ? (e.DeltaX / 120.0f) : e.DeltaX;
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());

        if (!ctrl && (shift || (Math.Absf(dx) > 0.0001f && Math.Absf(dy) < 0.0001f))) {
            float panStep = 48.0f;
            float panDx = (Math.Absf(dx) > 0.0001f ? dx : dy) * panStep;
            if (Math.Absf(panDx) > 0.0001f) {
                this.MotionSmGraph.PanX = this.MotionSmGraph.PanX + panDx;
                if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
            }
            e.Handled = true;
            return;
        }

        if (Math.Absf(dy) > 0.0001f) {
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
        }
        e.Handled = true;
    }

    internal void RenderMotionSmOverlay(DrawingContext dc) {
        if (dc == null || this.MotionSmGraph == null) { return; }
        dc.PushTransform(this.MotionSmGraph.PanX, this.MotionSmGraph.PanY, this.MotionSmGraph.Zoom, this.MotionSmGraph.Zoom, 0.0f);

        uint colActive = this.ThemeRgba("Theme.Success", 255u);
        uint colInit = this.ThemeRgba("Theme.Warning", 255u);
        uint colHot = this.ThemeRgba("Theme.Accent", 255u);
        uint colTxt = this.ThemeRgba("Theme.TextSecondary", 255u);

        for (int i = 0; i < this._mSmNodeIds.Length; i += 1) {
            float x = this._mSmNodeXs[i];
            float y = this._mSmNodeYs[i];
            if (this._mSmNodeIds[i] == this._mSmSelectedStateId) {
                dc.StrokeRect(x - 3.0f, y - 3.0f, 132.0f, 58.0f, colHot, 2.2f);
            }
            if (this._mSmNodeActive[i]) {
                dc.StrokeRect(x - 2.0f, y - 2.0f, 130.0f, 56.0f, colActive, 2.2f);
            } else if (this._mSmNodeInitial[i]) {
                dc.StrokeRect(x - 1.5f, y - 1.5f, 129.0f, 55.0f, colInit, 1.5f);
            }
        }
        uint pillBg = this.ThemeRgba("Theme.BgHeader", 238u);
        uint pillBorder = this.ThemeRgba("Theme.BorderPopup", 225u);
        float[] placedX = new float[0];
        float[] placedY = new float[0];
        for (int i = 0; i < this._mSmLinkFroms.Length; i += 1) {
            if (this._mSmLinkLabels[i].Length == 0 && !this._mSmLinkHot[i]) { continue; }
            float sx = 0.0f; float sy = 0.0f; float dx = 0.0f; float dy = 0.0f;
            bool fOk = false; bool tOk = false;
            for (int n = 0; n < this._mSmNodeIds.Length; n += 1) {
                if (this._mSmNodeIds[n] == this._mSmLinkFroms[i]) { sx = this._mSmNodeXs[n] + 126.0f; sy = this._mSmNodeYs[n] + 38.0f; fOk = true; }
                if (this._mSmNodeIds[n] == this._mSmLinkTos[i]) { dx = this._mSmNodeXs[n]; dy = this._mSmNodeYs[n] + 38.0f; tOk = true; }
            }
            if (fOk && tOk) {
                float mx = (sx + dx) * 0.5f;
                float my = (sy + dy) * 0.5f;
                if (this._mSmLinkHot[i]) {
                    dc.DrawLine(sx, sy, dx, dy, colHot, 2.4f);
                }
                if (this._mSmLinkLabels[i].Length > 0) {
                    string lbl = this._mSmLinkLabels[i];
                    float pillW = Math.Clampf((float)lbl.Length * 6.4f + 14.0f, 44.0f, 108.0f);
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
                    dc.StrokeRoundedRect(mx - pillW * 0.5f, ly, pillW, pillH, 3.5f, 3.5f, this._mSmLinkHot[i] ? colHot : pillBorder, 1.0f);
                    dc.DrawText(lbl, mx - pillW * 0.5f + 4.0f, ly, pillW - 8.0f, pillH, "", 10.5f, this._mSmLinkHot[i] ? colHot : colTxt, HorizontalAlignment.Center, VerticalAlignment.Center);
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
    }

    // -------------------------------------------------------------------------
    // 7. Shared Timeline Dope Sheet Rendering & Interaction
    // -------------------------------------------------------------------------
    private void EnsureAnimTimelineViewInitialized() {
        if (!this._animViewInitialized) {
            this._animViewStart = 0.0f;
            this._animViewEnd = Math.Maxf(0.05f, this._animDuration);
            this._animViewInitialized = true;
            this._animViewLastDur = this._animDuration;
        }
    }

    private float AnimTimelineViewSpan() {
        this.EnsureAnimTimelineViewInitialized();
        return Math.Maxf(0.05f, this._animViewEnd - this._animViewStart);
    }

    private float AnimTimelineTimeToX(float t, float labelW, float timelineW) {
        float span = this.AnimTimelineViewSpan();
        return labelW + ((t - this._animViewStart) / span) * timelineW;
    }

    private float AnimTimelineXToTime(float lx, float labelW, float timelineW) {
        float span = this.AnimTimelineViewSpan();
        float u = (lx - labelW) / Math.Maxf(20.0f, timelineW);
        float maxT = Math.Maxf(this._animDuration, this._animViewEnd);
        return Math.Clampf(this._animViewStart + u * span, 0.0f, Math.Maxf(0.05f, maxT));
    }

    internal void DispatchAnimScrub(float lx) {
        float w = this._animTimelineDopeCanvas != null && this._animTimelineDopeCanvas.ActualWidth > 40.0f
            ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
        float labelW = 148.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float t = Math.Clampf(this.AnimTimelineXToTime(lx, labelW, timelineW), 0.0f, Math.Maxf(0.05f, this._animDuration));
        string cmd = (this._animTimelineMode == "motion") ? "motion_scrub" : "seq_seek";
        this.DispatchCommand(cmd, this.EncodePayloadPair("sequencerTime", this.FloatToStr(t)));
    }

    internal void OnAnimTimelineWheel(MouseWheelEventArgs e) {
        if (e == null || this._animTimelineDopeCanvas == null) { return; }
        this.EnsureAnimTimelineViewInitialized();
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        float dx = Math.Absf(e.DeltaX) >= 20.0f ? (e.DeltaX / 120.0f) : e.DeltaX;
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        float oldSpan = this.AnimTimelineViewSpan();
        float maxTime = Math.Maxf(this._animDuration * 2.5f, 10.0f);

        if (!ctrl && (shift || (Math.Absf(dx) > 0.0001f && Math.Absf(dy) < 0.0001f))) {
            float panDir = Math.Absf(dx) > 0.0001f ? dx : dy;
            float shiftSec = -panDir * oldSpan * 0.12f;
            float maxStart = Math.Maxf(0.0f, maxTime - oldSpan);
            float nextStart = Math.Clampf(this._animViewStart + shiftSec, 0.0f, maxStart);
            this._animViewStart = nextStart;
            this._animViewEnd = nextStart + oldSpan;
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }

        if (Math.Absf(dy) > 0.0001f) {
            float lx = e.X;
            if (ParseUtil.IsValidHandle(this._animTimelineDopeCanvas.__nativeHandle)) {
                lx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 0);
            }
            float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
            float labelW = 148.0f;
            float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
            float u = Math.Clampf((lx - labelW) / timelineW, 0.0f, 1.0f);
            float tCursor = this._animViewStart + u * oldSpan;
            float clampedDy = Math.Clampf(dy, -3.0f, 3.0f);
            float factor = clampedDy >= 0.0f
                ? (1.0f / (1.0f + 0.15f * clampedDy))
                : (1.0f - 0.15f * clampedDy);
            float newSpan = Math.Clampf(oldSpan * factor, 0.08f, maxTime);
            float newStart = Math.Maxf(0.0f, tCursor - u * newSpan);
            this._animViewStart = newStart;
            this._animViewEnd = newStart + newSpan;
            this._animTimelineDopeCanvas.InvalidateDraw();
        }
        e.Handled = true;
    }

    internal void OnAnimTimelinePointerDown(MouseButtonEventArgs e) {
        if (e == null || this._animTimelineDopeCanvas == null) { return; }
        this._animTimelineDopeCanvas.Focus();
        this._animTimelineDopeCanvas.CaptureMouse();
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._animTimelineDopeCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
        float labelW = 148.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float rulerH = 22.0f;
        float rowH = 22.0f;
        bool altScrub = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());

        if (ly <= rulerH || altScrub) {
            this._aTimelineScrubbing = true;
            this._aKeyDragging = false;
            this._aMarqueeActive = false;
            this.DispatchAnimScrub(lx);
            e.Handled = true;
            return;
        }

        int trRow = (int)((ly - rulerH) / rowH);
        if (trRow >= 0 && trRow < this._aTrLocalIdx.Length) {
            if (lx > labelW) {
                int bestKi = -1;
                float bestDist = 8.0001f;
                for (int ki = 0; ki < this._aKeyTrIdx.Length; ki += 1) {
                    if (this._aKeyTrIdx[ki] != trRow) { continue; }
                    float kx = this.AnimTimelineTimeToX(this._aKeyTimes[ki], labelW, timelineW);
                    float dist = Math.Absf(lx - kx);
                    if (dist <= bestDist) {
                        bestDist = dist;
                        bestKi = ki;
                    }
                }
                if (bestKi >= 0) {
                    bool modMulti = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()) || KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
                    if (modMulti) {
                        this._aKeySel[bestKi] = !this._aKeySel[bestKi];
                    } else if (!this._aKeySel[bestKi]) {
                        for (int si = 0; si < this._aKeySel.Length; si += 1) {
                            this._aKeySel[si] = (si == bestKi);
                        }
                    }
                    this._aEaseInterp = this._aKeyInterp[bestKi];
                    this._aEaseP0 = this._aKeyP0[bestKi];
                    this._aEaseP1 = this._aKeyP1[bestKi];
                    this._aEaseP2 = this._aKeyP2[bestKi];
                    this._aEaseP3 = this._aKeyP3[bestKi];
                    this._aActiveKeyGlobalIdx = this._aKeyGlobalIdx[bestKi];
                    if (trRow < this._aTrGlobalIdx.Length) {
                        this._aActiveTrackGlobalIdx = this._aTrGlobalIdx[trRow];
                    }
                    if (trRow < this._aTrStiff.Length) {
                        this._aSpringStiff = this._aTrStiff[trRow];
                        this._aSpringDamp = this._aTrDamp[trRow];
                        this._aSpringMass = this._aTrMass[trRow] > 0.01f ? this._aTrMass[trRow] : 1.0f;
                        if (this._animSpringStiffBox != null) { this._animSpringStiffBox.Text = this.FormatFixed2(this._aSpringStiff); }
                        if (this._animSpringDampBox != null) { this._animSpringDampBox.Text = this.FormatFixed2(this._aSpringDamp); }
                        if (this._animSpringMassBox != null) { this._animSpringMassBox.Text = this.FormatFixed2(this._aSpringMass); }
                    }
                    string keySpec = "";
                    for (int si = 0; si < this._aKeySel.Length && si < this._aKeyTrIdx.Length; si += 1) {
                        if (this._aKeySel[si]) {
                            if (keySpec.Length > 0) { keySpec = keySpec + ","; }
                            keySpec = keySpec + EditorMath.IntToStr(this._aKeyTrIdx[si]) + ":" + EditorMath.IntToStr(this._aKeyLocalIdx[si]);
                        }
                    }
                    if (keySpec.Length == 0) {
                        this._aKeySel[bestKi] = true;
                        keySpec = EditorMath.IntToStr(trRow) + ":" + EditorMath.IntToStr(this._aKeyLocalIdx[bestKi]);
                    }
                    if (this._animTimelineMode == "motion") {
                        this.DispatchCommand("motion_select_track", this.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(trRow)));
                    }
                    this.DispatchCommand("seq_select_keys", this.EncodePayloadPair("extra.keys", keySpec));

                    this._aTimelineScrubbing = false;
                    this._aKeyDragging = true;
                    this._aKeyDragMoved = false;
                    this._aKeyDragSpec = keySpec;
                    this._aKeyDragStartT = this.AnimTimelineXToTime(lx, labelW, timelineW);
                    this._aKeyDragOrigTimes = new float[0];
                    for (int oi = 0; oi < this._aKeyTimes.Length; oi += 1) {
                        this._aKeyDragOrigTimes.Push(this._aKeyTimes[oi]);
                    }
                    this.DispatchCommand("seq_move_keys", this.EncodePayloadPair("extra.keys", keySpec) + this.EncodePayloadPair("extra.editPhase", "0"));

                    this.RefreshAnimEasingChrome();
                    if (this._animEasingCanvas != null) { this._animEasingCanvas.InvalidateDraw(); }
                    this._animTimelineDopeCanvas.InvalidateDraw();
                    e.Handled = true;
                    return;
                }
            }
            if (this._animTimelineMode == "motion") {
                this.DispatchCommand("motion_select_track", this.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(trRow)));
            } else {
                this.DispatchCommand("seq_select_track", this.EncodePayloadPair("extra.trackIdx", EditorMath.IntToStr(trRow)));
            }
            if (lx > labelW) {
                this._aMarqueeActive = true;
                this._aMarqueeX0 = lx;
                this._aMarqueeY0 = ly;
                this._aMarqueeX1 = lx;
                this._aMarqueeY1 = ly;
            }
            e.Handled = true;
            return;
        }
        if (lx > labelW) {
            this._aMarqueeActive = true;
            this._aMarqueeX0 = lx;
            this._aMarqueeY0 = ly;
            this._aMarqueeX1 = lx;
            this._aMarqueeY1 = ly;
        }
        e.Handled = true;
    }

    internal void OnAnimTimelineMiddleDown(MouseButtonEventArgs e) {
        if (e == null || this._animTimelineDopeCanvas == null) { return; }
        this.EnsureAnimTimelineViewInitialized();
        this._animTimelineDopeCanvas.Focus();
        this._animTimelineDopeCanvas.CaptureMouse();
        this._aMmbPanning = true;
        this._aMmbStartX = e.X;
        this._aMmbStartViewT = this._animViewStart;
        e.Handled = true;
    }

    internal void OnAnimTimelineMiddleUp(MouseButtonEventArgs e) {
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.ReleaseMouseCapture(); }
        this._aMmbPanning = false;
        if (e != null) { e.Handled = true; }
    }

    internal string BuildSelectedTimelineKeysSpec() {
        string keySpec = "";
        for (int si = 0; si < this._aKeySel.Length && si < this._aKeyTrIdx.Length; si += 1) {
            if (this._aKeySel[si]) {
                if (keySpec.Length > 0) { keySpec = keySpec + ","; }
                keySpec = keySpec + EditorMath.IntToStr(this._aKeyTrIdx[si]) + ":" + EditorMath.IntToStr(this._aKeyLocalIdx[si]);
            }
        }
        return keySpec;
    }

    internal void OnAnimTimelineKeyDown(KeyEventArgs e) {
        if (e == null || this.IsTextInputFocused()) { return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        if (e.Key == KeyCode.Delete || e.Key == KeyCode.Backspace) {
            string spec = this.BuildSelectedTimelineKeysSpec();
            if (spec.Length > 0) {
                this.DispatchCommand("seq_delete_keys", this.EncodePayloadPair("extra.keys", spec));
                e.Handled = true;
                return;
            }
        }
        if (ctrl && !shift && e.Key == KeyCode.C) {
            string spec = this.BuildSelectedTimelineKeysSpec();
            if (spec.Length > 0) {
                this.DispatchCommand("seq_copy_keys", this.EncodePayloadPair("extra.keys", spec));
                this.HostShowViewportToast(this.BpLoc("ToastCopiedKeyframes", "Copied selected keyframes", "已复制所选关键帧"));
                e.Handled = true;
                return;
            }
        }
        if (ctrl && !shift && e.Key == KeyCode.V) {
            string pasteEnc = this.EncodePayloadPair("sequencerTime", this.FloatToStr(this._animCurTime))
                            + this.EncodePayloadPair("extra.hasTime", "1");
            this.DispatchCommand("seq_paste_keys", pasteEnc);
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Left || e.Key == KeyCode.Right) {
            float stepSec = shift ? 0.05f : (1.0f / 60.0f);
            float dir = (e.Key == KeyCode.Right) ? 1.0f : -1.0f;
            float nextT = Math.Clampf(this._animCurTime + dir * stepSec, 0.0f, Math.Maxf(0.05f, this._animDuration));
            string cmd = (this._animTimelineMode == "motion") ? "motion_scrub" : "seq_seek";
            this.DispatchCommand(cmd, this.EncodePayloadPair("sequencerTime", this.FloatToStr(nextT)));
            e.Handled = true;
            return;
        }
    }

    internal void OnAnimTimelinePointerMove(MouseEventArgs e) {
        if (e == null || this._animTimelineDopeCanvas == null) { return; }
        if (this._aMmbPanning) {
            float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
            float timelineW = Math.Maxf(40.0f, w - 148.0f - 14.0f);
            float span = this.AnimTimelineViewSpan();
            float maxTime = Math.Maxf(this._animDuration * 2.5f, 10.0f);
            float dtPan = -((e.X - this._aMmbStartX) / timelineW) * span;
            float nextStart = Math.Clampf(this._aMmbStartViewT + dtPan, 0.0f, Math.Maxf(0.0f, maxTime - span));
            this._animViewStart = nextStart;
            this._animViewEnd = nextStart + span;
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        if (!this._aTimelineScrubbing && !this._aKeyDragging && !this._aMarqueeActive) { return; }
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._animTimelineDopeCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        if (this._aMarqueeActive) {
            this._aMarqueeX1 = lx;
            this._aMarqueeY1 = ly;
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        if (this._aKeyDragging) {
            float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
            float labelW = 148.0f;
            float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
            float curT = this.AnimTimelineXToTime(lx, labelW, timelineW);
            float dt = curT - this._aKeyDragStartT;
            if (this._aKeyDragMoved || Math.Absf(dt) > 0.0005f) {
                this._aKeyDragMoved = true;
                for (int ki = 0; ki < this._aKeyTimes.Length && ki < this._aKeyDragOrigTimes.Length && ki < this._aKeySel.Length; ki += 1) {
                    if (this._aKeySel[ki]) {
                        this._aKeyTimes[ki] = Math.Maxf(0.0f, this._aKeyDragOrigTimes[ki] + dt);
                    }
                }
                string enc = this.EncodePayloadPair("extra.keys", this._aKeyDragSpec)
                    + this.EncodePayloadPair("extra.dt", this.FloatToStr(dt))
                    + this.EncodePayloadPair("extra.dv", "0")
                    + this.EncodePayloadPair("extra.editPhase", "1");
                this.DispatchCommand("seq_move_keys", enc);
                this._animTimelineDopeCanvas.InvalidateDraw();
            }
            e.Handled = true;
            return;
        }
        this.DispatchAnimScrub(lx);
        e.Handled = true;
    }

    internal void OnAnimTimelinePointerUp(MouseButtonEventArgs e) {
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.ReleaseMouseCapture(); }
        if (this._aKeyDragging) {
            float dt = 0.0f;
            if (e != null && this._animTimelineDopeCanvas != null) {
                float lx = e.X;
                if (ParseUtil.IsValidHandle(this._animTimelineDopeCanvas.__nativeHandle)) {
                    lx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 0);
                }
                float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
                float labelW = 148.0f;
                float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
                dt = this.AnimTimelineXToTime(lx, labelW, timelineW) - this._aKeyDragStartT;
            }
            bool didMove = this._aKeyDragMoved;
            string spec = this._aKeyDragSpec;
            this._aKeyDragging = false;
            this._aKeyDragMoved = false;
            this._aKeyDragSpec = "";
            if (didMove && spec.Length > 0) {
                string enc = this.EncodePayloadPair("extra.keys", spec)
                    + this.EncodePayloadPair("extra.dt", this.FloatToStr(dt))
                    + this.EncodePayloadPair("extra.dv", "0")
                    + this.EncodePayloadPair("extra.editPhase", "2");
                this.DispatchCommand("seq_move_keys", enc);
            }
            if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        }
        this._aMmbPanning = false;
        if (this._aMarqueeActive) {
            this._aMarqueeActive = false;
            float minX = Math.Minf(this._aMarqueeX0, this._aMarqueeX1);
            float maxX = Math.Maxf(this._aMarqueeX0, this._aMarqueeX1);
            float minY = Math.Minf(this._aMarqueeY0, this._aMarqueeY1);
            float maxY = Math.Maxf(this._aMarqueeY0, this._aMarqueeY1);
            bool modMulti = e != null && (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()) || KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
            if ((maxX - minX) > 4.0f || (maxY - minY) > 4.0f) {
                float w = this._animTimelineDopeCanvas != null && this._animTimelineDopeCanvas.ActualWidth > 40.0f
                    ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
                float labelW = 148.0f;
                float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
                float rulerH = 22.0f;
                float rowH = 22.0f;
                for (int ki = 0; ki < this._aKeyTrIdx.Length && ki < this._aKeySel.Length; ki += 1) {
                    int tr = this._aKeyTrIdx[ki];
                    float kx = this.AnimTimelineTimeToX(this._aKeyTimes[ki], labelW, timelineW);
                    float ky = rulerH + (float)tr * rowH + rowH * 0.5f;
                    bool hit = (kx >= minX && kx <= maxX && ky >= minY && ky <= maxY);
                    if (modMulti) {
                        if (hit) { this._aKeySel[ki] = !this._aKeySel[ki]; }
                    } else {
                        this._aKeySel[ki] = hit;
                    }
                }
                string spec = this.BuildSelectedTimelineKeysSpec();
                this.DispatchCommand("seq_select_keys", this.EncodePayloadPair("extra.keys", spec));
            } else {
                if (!modMulti) {
                    for (int si = 0; si < this._aKeySel.Length; si += 1) {
                        this._aKeySel[si] = false;
                    }
                }
                this.DispatchAnimScrub(this._aMarqueeX1);
            }
            if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        }
        this._aTimelineScrubbing = false;
        if (e != null) { e.Handled = true; }
    }

    internal void RenderAnimTimelineDopeSheet(DrawingContext dc) {
        if (dc == null || this._animTimelineDopeCanvas == null) { return; }
        float w = Math.Maxf(200.0f, this._animTimelineDopeCanvas.ActualWidth > 10.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f);
        float h = Math.Maxf(100.0f, this._animTimelineDopeCanvas.ActualHeight > 10.0f ? this._animTimelineDopeCanvas.ActualHeight : 180.0f);

        uint bgCol = this.ThemeRgba("Theme.BgDeep", 255u);
        uint hdrCol = this.ThemeRgba("Theme.BgHeader", 255u);
        uint rowAlt = this.ThemeRgba("Theme.BgPanel", 255u);
        uint rowActHdr = this.ThemeRgba("Theme.BgSelected", 220u);
        uint rowActLane = this.ThemeRgba("Theme.BgSelected", 88u);
        uint gridCol = this.ThemeRgba("Theme.Border", 140u);
        uint txtCol = this.ThemeRgba("Theme.TextSecondary", 255u);
        uint txtPriCol = this.ThemeRgba("Theme.TextPrimary", 255u);
        uint keyCol = this.ThemeRgba("Theme.Warning", 255u);
        uint keySelCol = this.ThemeRgba("Theme.Accent", 255u);
        uint evCol = this.ThemeRgba("Theme.Purple", 255u);
        uint phCol = this.ThemeRgba("Theme.Danger", 255u);

        dc.FillRect(0.0f, 0.0f, w, h, bgCol);
        float labelW = 148.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float rulerH = 22.0f;
        float rowH = 22.0f;

        dc.FillRect(0.0f, 0.0f, w, rulerH, hdrCol);
        dc.DrawLine(labelW, 0.0f, labelW, h, gridCol, 1.0f);

        int ticks = 5;
        float span = this.AnimTimelineViewSpan();
        for (int ti = 0; ti <= ticks; ti += 1) {
            float frac = (float)ti / (float)ticks;
            float tx = labelW + frac * timelineW;
            dc.DrawLine(tx, rulerH - 5.0f, tx, h, gridCol, 1.0f);
            float tTick = this._animViewStart + frac * span;
            string tickLbl = this._animShowFrames
                ? (EditorMath.IntToStr(EditorMath.RoundToInt(tTick * 60.0f)) + "f")
                : (this.FormatFixed2(tTick) + "s");
            if (ti == ticks) {
                dc.DrawText(tickLbl, tx - 50.0f, 2.0f, 48.0f, 16.0f, "", 10.5f, txtCol, HorizontalAlignment.Right, VerticalAlignment.Center);
            } else {
                dc.DrawText(tickLbl, tx + 3.0f, 2.0f, 52.0f, 16.0f, "", 10.5f, txtCol, HorizontalAlignment.Left, VerticalAlignment.Center);
            }
        }

        dc.PushClip(labelW, 0.0f, Math.Maxf(20.0f, w - labelW), h);

        // Event markers on ruler
        for (int ei = 0; ei < this._aEvTimes.Length; ei += 1) {
            float ex = this.AnimTimelineTimeToX(this._aEvTimes[ei], labelW, timelineW);
            dc.DrawLine(ex, 2.0f, ex, h, evCol, 1.2f);
            dc.FillRect(ex - 3.0f, 3.0f, 6.0f, 6.0f, evCol);
        }
        dc.PopClip();

        // Tracks
        for (int ri = 0; ri < this._aTrLabels.Length; ri += 1) {
            float ry = rulerH + (float)ri * rowH;
            if (ry > h) { break; }
            if (this._aTrActive[ri]) {
                dc.FillRect(0.0f, ry, labelW, rowH, rowActHdr);
                dc.FillRect(labelW, ry, w - labelW, rowH, rowActLane);
                dc.FillRect(0.0f, ry, 2.0f, rowH, keySelCol);
            } else if ((ri % 2) == 1) {
                dc.FillRect(0.0f, ry, w, rowH, rowAlt);
            }
            dc.DrawLine(0.0f, ry + rowH, w, ry + rowH, gridCol, 1.0f);
            dc.DrawText(this._aTrLabels[ri], 7.0f, ry + 2.0f, labelW - 11.0f, rowH - 4.0f, "", 11.5f, this._aTrActive[ri] ? txtPriCol : txtCol, HorizontalAlignment.Left, VerticalAlignment.Center);

            // Curve overlay line inside track row when Dope/Curve toggled
            if (this._animCurveView) {
                dc.PushClip(labelW, ry, Math.Maxf(20.0f, w - labelW), rowH);
                bool hasPrev = false;
                float prevKx = 0.0f;
                float prevKy = ry + rowH * 0.5f;
                for (int ki = 0; ki < this._aKeyTrIdx.Length; ki += 1) {
                    if (this._aKeyTrIdx[ki] != ri) { continue; }
                    float kx = this.AnimTimelineTimeToX(this._aKeyTimes[ki], labelW, timelineW);
                    float ky = ry + rowH * 0.5f;
                    if (hasPrev) {
                        dc.DrawLine(prevKx, prevKy, kx, ky, keySelCol, 1.5f);
                    }
                    prevKx = kx;
                    prevKy = ky;
                    hasPrev = true;
                }
                dc.PopClip();
            }
        }

        dc.PushClip(labelW, 0.0f, Math.Maxf(20.0f, w - labelW), h);

        // Keyframe diamonds
        for (int ki = 0; ki < this._aKeyTrIdx.Length; ki += 1) {
            int tr = this._aKeyTrIdx[ki];
            if (tr < 0 || tr >= this._aTrLabels.Length) { continue; }
            float ry = rulerH + (float)tr * rowH + rowH * 0.5f;
            if (ry < rulerH || ry > h) { continue; }
            float kx = this.AnimTimelineTimeToX(this._aKeyTimes[ki], labelW, timelineW);
            bool sel = this._aKeySel[ki];
            uint col = sel ? keySelCol : keyCol;
            float r = sel ? 5.0f : 4.0f;
            dc.DrawLine(kx, ry - r, kx + r, ry, col, 2.0f);
            dc.DrawLine(kx + r, ry, kx, ry + r, col, 2.0f);
            dc.DrawLine(kx, ry + r, kx - r, ry, col, 2.0f);
            dc.DrawLine(kx - r, ry, kx, ry - r, col, 2.0f);
        }

        // Playhead
        float phX = this.AnimTimelineTimeToX(this._animCurTime, labelW, timelineW);
        dc.DrawLine(phX, 0.0f, phX, h, phCol, 2.0f);
        dc.FillRect(phX - 4.0f, 0.0f, 8.0f, 6.0f, phCol);

        // Multi-keyframe Marquee Box
        if (this._aMarqueeActive) {
            float mx = Math.Minf(this._aMarqueeX0, this._aMarqueeX1);
            float my = Math.Minf(this._aMarqueeY0, this._aMarqueeY1);
            float mw = Math.Absf(this._aMarqueeX1 - this._aMarqueeX0);
            float mh = Math.Absf(this._aMarqueeY1 - this._aMarqueeY0);
            if (mw > 1.0f || mh > 1.0f) {
                uint mqFill = this.ThemeRgba("Theme.AccentSubtle", 85u);
                uint mqStroke = this.ThemeRgba("Theme.BorderFocus", 230u);
                dc.FillRect(mx, my, mw, mh, mqFill);
                dc.StrokeRect(mx, my, mw, mh, mqStroke, 1.2f);
            }
        }
        dc.PopClip();
    }

    // -------------------------------------------------------------------------
    // 8. Interactive Cubic Bezier Easing Canvas
    // -------------------------------------------------------------------------
    internal void AnimEasingMetrics(ref float ox, ref float oy, ref float sz) {
        float w = this._animEasingCanvas != null && this._animEasingCanvas.ActualWidth > 20.0f
            ? this._animEasingCanvas.ActualWidth : 210.0f;
        float h = this._animEasingCanvas != null && this._animEasingCanvas.ActualHeight > 20.0f
            ? this._animEasingCanvas.ActualHeight : 120.0f;
        float pad = 18.0f;
        sz = Math.Maxf(40.0f, Math.Minf(w - pad * 2.0f, h - pad * 2.0f));
        ox = (w - sz) * 0.5f;
        oy = (h - sz) * 0.5f;
    }

    internal void OnAnimEasingPointerDown(MouseButtonEventArgs e) {
        if (e == null || this._animEasingCanvas == null) { return; }
        this._animEasingCanvas.Focus();
        this._animEasingCanvas.CaptureMouse();
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._animEasingCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._animEasingCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._animEasingCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float ox = 0.0f; float oy = 0.0f; float sz = 80.0f;
        this.AnimEasingMetrics(ref ox, ref oy, ref sz);

        float h1x = ox + this._aEaseP0 * sz;
        float h1y = oy + (1.0f - this._aEaseP1) * sz;
        float h2x = ox + this._aEaseP2 * sz;
        float h2y = oy + (1.0f - this._aEaseP3) * sz;

        float d1 = (lx - h1x) * (lx - h1x) + (ly - h1y) * (ly - h1y);
        float d2 = (lx - h2x) * (lx - h2x) + (ly - h2y) * (ly - h2y);
        if (d1 <= d2) {
            this._aEaseDragHandle = 1;
        } else {
            this._aEaseDragHandle = 2;
        }
        e.Handled = true;
    }

    internal void OnAnimEasingPointerMove(MouseEventArgs e) {
        if (this._aEaseDragHandle == 0 || e == null || this._animEasingCanvas == null) { return; }
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._animEasingCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._animEasingCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._animEasingCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float ox = 0.0f; float oy = 0.0f; float sz = 80.0f;
        this.AnimEasingMetrics(ref ox, ref oy, ref sz);

        float nx = Math.Clampf((lx - ox) / sz, 0.0f, 1.0f);
        float ny = Math.Clampf(1.0f - (ly - oy) / sz, -0.45f, 1.45f);
        this._aEaseInterp = 2;
        if (this._aEaseDragHandle == 1) {
            this._aEaseP0 = nx;
            this._aEaseP1 = ny;
        } else {
            this._aEaseP2 = nx;
            this._aEaseP3 = ny;
        }
        this.RefreshAnimEasingChrome();
        this._animEasingCanvas.InvalidateDraw();
        e.Handled = true;
    }

    internal void OnAnimEasingPointerUp(MouseButtonEventArgs e) {
        if (this._animEasingCanvas != null) { this._animEasingCanvas.ReleaseMouseCapture(); }
        if (this._aEaseDragHandle != 0) {
            this._aEaseDragHandle = 0;
            this.CommitAnimKeyframeEasing(this._aEaseInterp, this._aEaseP0, this._aEaseP1, this._aEaseP2, this._aEaseP3);
        }
        if (e != null) { e.Handled = true; }
    }

    internal void RenderAnimEasingCanvas(DrawingContext dc) {
        if (dc == null || this._animEasingCanvas == null) { return; }
        float w = Math.Maxf(80.0f, this._animEasingCanvas.ActualWidth > 10.0f ? this._animEasingCanvas.ActualWidth : 210.0f);
        float h = Math.Maxf(60.0f, this._animEasingCanvas.ActualHeight > 10.0f ? this._animEasingCanvas.ActualHeight : 120.0f);

        uint bgCol = this.ThemeRgba("Theme.BgDeep", 255u);
        uint gridCol = this.ThemeRgba("Theme.Border", 140u);
        uint curveCol = this.ThemeRgba("Theme.Accent", 255u);
        uint h1Col = this.ThemeRgba("Theme.Success", 255u);
        uint h2Col = this.ThemeRgba("Theme.Info", 255u);

        dc.FillRect(0.0f, 0.0f, w, h, bgCol);
        float ox = 0.0f; float oy = 0.0f; float sz = 80.0f;
        this.AnimEasingMetrics(ref ox, ref oy, ref sz);

        uint subGrid = this.ThemeRgba("Theme.BorderSubtle", 110u);
        for (int gi = 1; gi < 4; gi += 1) {
            float gpos = (float)gi * 0.25f * sz;
            dc.DrawLine(ox + gpos, oy, ox + gpos, oy + sz, subGrid, 0.7f);
            dc.DrawLine(ox, oy + gpos, ox + sz, oy + gpos, subGrid, 0.7f);
        }
        dc.StrokeRect(ox, oy, sz, sz, gridCol, 1.0f);
        dc.DrawLine(ox, oy + sz, ox + sz, oy, gridCol, 1.0f);

        float x0 = ox;
        float y0 = oy + sz;
        float x3 = ox + sz;
        float y3 = oy;
        float x1 = ox + this._aEaseP0 * sz;
        float y1 = oy + (1.0f - this._aEaseP1) * sz;
        float x2 = ox + this._aEaseP2 * sz;
        float y2 = oy + (1.0f - this._aEaseP3) * sz;

        int segs = 24;
        float px = x0;
        float py = y0;
        for (int s = 1; s <= segs; s += 1) {
            float t = (float)s / (float)segs;
            float u = 1.0f - t;
            float bx = u * u * u * x0 + 3.0f * u * u * t * x1 + 3.0f * u * t * t * x2 + t * t * t * x3;
            float by = u * u * u * y0 + 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t * y3;
            dc.DrawLine(px, py, bx, by, curveCol, 2.2f);
            px = bx;
            py = by;
        }

        dc.DrawLine(x0, y0, x1, y1, h1Col, 1.2f);
        dc.FillEllipse(x1, y1, 4.5f, 4.5f, h1Col, -1);
        dc.DrawLine(x3, y3, x2, y2, h2Col, 1.2f);
        dc.FillEllipse(x2, y2, 4.5f, 4.5f, h2Col, -1);
    }
}
