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
    internal Button _motionArtboardSelector = null;
    internal Button _motionMachineSelector = null;
    internal Button _motionTraceSelector = null;
    internal ContextMenu _motionScopeMenu = null;
    internal int _motionScopeMenuType = 0;
    internal string _motionScopeBoard = "";
    internal string _motionScopeMachine = "";

    public void HostSetMotionScopeSelectors(string board, string machine) {
        this._motionScopeBoard = board != null ? board : "";
        this._motionScopeMachine = machine != null ? machine : "";
        this.RefreshMotionScopeSelectors();
        this.RefreshMotionStructureButtons();
    }

    internal void RefreshMotionScopeSelectors() {
        if (this._motionArtboardSelector == null || this._motionMachineSelector == null || this._motionTraceSelector == null) { return; }
        string board = this._motionScopeBoard != null ? this._motionScopeBoard : "";
        string machine = this._motionScopeMachine != null ? this._motionScopeMachine : "";
        bool show = !this._motionAnim2dActive && board.Length > 0;
        this._motionArtboardSelector.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
        this._motionMachineSelector.Visibility = show && machine.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
        this._motionTraceSelector.Visibility = show && this._motionInteractiveActive ? Visibility.Visible : Visibility.Collapsed;
        this.SetDropdownButtonLabel(this._motionArtboardSelector, "Artboard: " + board, "Theme.TextSecondary");
        this.SetDropdownButtonLabel(this._motionMachineSelector, "Machine: " + machine, "Theme.TextSecondary");
    }

    public void HostBeginMotionScopeMenu(int type) {
        if (this._motionScopeMenu != null) {
            this._motionScopeMenu.IsOpen = false;
            this._motionScopeMenu.DisposeSubtree();
        }
        this._motionScopeMenuType = type;
        this._motionScopeMenu = new ContextMenu();
        this.PrepareCleanContextMenu(this._motionScopeMenu);
    }

    public void HostAddMotionScopeMenuLine(string label, int index, bool selected) {
        if (this._motionScopeMenu == null) { return; }
        var self = this;
        int type = this._motionScopeMenuType;
        var item = this.MakeStudioMenuItem(selected ? "check" : "", label, "", false, false, "Theme.TextPrimary");
        item.IsEnabled = index >= 0;
        if (index >= 0) {
            item.Click += (object s, RoutedEventArgs e) => {
                string key = type == 0 ? "extra.artboardIndex" : "extra.stateMachineIndex";
                self.DispatchCommand(type == 0 ? "motion_select_artboard" : "motion_select_state_machine",
                    self.EncodePayloadPair(key, EditorMath.IntToStr(index)));
            };
        }
        this._motionScopeMenu.AddItem(item);
    }

    public void HostOpenMotionScopeMenu() {
        if (this._motionScopeMenu == null) { return; }
        this._motionScopeMenu.PlacementTarget = this._motionScopeMenuType == 0 ? this._motionArtboardSelector :
            (this._motionScopeMenuType == 1 ? this._motionMachineSelector : this._motionTraceSelector);
        this._motionScopeMenu.IsOpen = true;
    }

    internal Button _motionInteractiveBtn = null;
    internal Button _motionInteractiveReset = null;
    internal bool _motionInteractiveActive = false;
    internal ContextMenu _motionListenerMenu = null;

    public void HostSetMotionInteractivePreview(bool enabled, string status) {
        this._motionInteractiveActive = enabled;
        if (this._motionInteractiveBtn == null) { return; }
        string label = status != null ? status : "Interactive";
        this._motionInteractiveBtn.SetContent(enabled ? label + " · Stop" : "Interactive Preview");
        if (this._motionInteractiveReset != null) { this._motionInteractiveReset.Visibility = enabled ? Visibility.Visible : Visibility.Collapsed; }
        this.RefreshMotionScopeSelectors();
    }

    public void HostBeginMotionListenerMenu() {
        if (this._motionListenerMenu != null) {
            this._motionListenerMenu.IsOpen = false;
            this._motionListenerMenu.DisposeSubtree();
        }
        this._motionListenerMenu = new ContextMenu();
        this.PrepareCleanContextMenu(this._motionListenerMenu);
    }

    public void HostAddMotionListenerChoice(string label, int node, int eventType, int input, int kind, int refIndex) {
        if (this._motionListenerMenu == null) { return; }
        var self = this;
        string pack = this.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(node))
                    + this.EncodePayloadPair("extra.eventType", EditorMath.IntToStr(eventType))
                    + this.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(input));
        if (refIndex >= 0) {
            var rm = this.MakeStudioMenuItem("trash", label, "", false, false, "Theme.Danger");
            rm.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("motion_listener_remove", pack + self.EncodePayloadPair("extra.listenerIndex", EditorMath.IntToStr(refIndex)));
            };
            this._motionListenerMenu.AddItem(rm);
        } else if (kind == 2) {
            var fire = this.MakeStudioMenuItem("check", "Fire " + label, "", false, false, "Theme.Info");
            fire.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_listener_upsert", pack); };
            this._motionListenerMenu.AddItem(fire);
        } else {
            var on = this.MakeStudioMenuItem("check", label + (kind == 1 ? " = true" : " = 1"), "", false, false, "Theme.Info");
            on.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("motion_listener_upsert", pack + self.EncodePayloadPair("extra.value", "1"));
            };
            var off = this.MakeStudioMenuItem("check", label + (kind == 1 ? " = false" : " = 0"), "", false, false, "Theme.Info");
            off.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_listener_upsert", pack); };
            this._motionListenerMenu.AddItem(on);
            this._motionListenerMenu.AddItem(off);
        }
    }

    public void HostOpenMotionListenerMenu(float x, float y) {
        if (this._motionListenerMenu != null) { this._motionListenerMenu.Open(this, x, y); }
    }

    internal void AddMotionListenerEventMenu(ContextMenu menu, int node, int eventType, string title, float x, float y) {
        var entry = this.MakeStudioMenuItem("cursor", title, "", false, false, "Theme.Info");
        var self = this;
        entry.Click += (object s, RoutedEventArgs e) => {
            string pack = self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(node))
                        + self.EncodePayloadPair("extra.eventType", EditorMath.IntToStr(eventType))
                        + self.EncodePayloadPair("extra.x", self.FloatToStr(x))
                        + self.EncodePayloadPair("extra.y", self.FloatToStr(y));
            self.DispatchCommand("motion_listener_menu", pack);
        };
        menu.AddItem(entry);
    }

    internal ContextMenu _motionRigNodeContextMenu = null;

    internal Button _btnMotionModeDesign;
    internal Button _btnMotionModeAnimate;
    internal Button _btnMotionModeStateMachine;
    internal Border _motionModeSegWrap;
    internal Border _anim2dModeSegWrap;
    internal Button _btnAnim2dModeStage;
    internal Button _btnAnim2dModeSm;
    internal Button _btnAnim2dPreviewFlipX;
    internal bool _anim2dPreviewFlipX = false;
    internal Border _anim2dBreadcrumbWrap;
    internal TextBlock _anim2dBreadcrumbText;
    internal Grid _amobHierContent;
    internal Grid _animTimelineFramePanel;
    internal Grid _motionViewportLayer;
    internal StackPanel _motionRailStack;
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
    internal bool _motionAnim2dActive = false;
    internal int _motionAnim2dDir32 = 16;
    internal string _motionAnim2dDirMode = "";
    internal bool _anim2dDirMirrored = false;
    internal int _anim2dDirSlot = 0;
    internal int _anim2dDirTotalSlots = 1;
    internal bool _anim2dTurntableActive = false;
    internal Grid _anim2dStageFloatingBar;
    internal Border _anim2dStagePlayPill;
    internal Button _btnAnim2dStagePlay;
    internal TextBlock _txtAnim2dStageTime;
    internal TextBlock _txtAnim2dStageFps;
    internal Button _btnAnim2dStageOnion;
    internal Button _btnAnim2dStageGuides;
    internal Border _anim2dDirCompassCard;
    internal StackPanel _anim2dDirStepperBar;
    internal Button _btnAnim2dDirPrev;
    internal Button _btnAnim2dDirReadout;
    internal TextBlock _txtAnim2dDirLabel;
    internal Button _btnAnim2dDirNext;
    internal Button _btnAnim2dTurntable;
    internal Border _motionRailCard;
    internal bool _motionPenEditingExisting = false;
    internal Border _motionPenHint;
    internal TextBlock _motionPenHintText;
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
    internal ContextMenu _motionSmContextMenu = null;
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
    internal Border _animTimelineToolbarBorder;
    internal Border _animZoomWell;
    internal TextBlock _a2TimelineCycleLabel;
    internal Button _btnA2BarCopyTrack;
    internal Button _btnA2BarPasteTrack;
    internal Button _btnA2BarAddKey;
    internal Thumb _animLeftSplit;
    internal Thumb _animRightSplit;
    internal Border _animRightHost;
    internal Grid _animSmHost;
    internal TextBlock _animSmTitleText;
    internal Button _animSmLayerBtn;
    internal Button _animSmAddStateBtn;
    internal Button _animSmAddTransBtn;
    internal Button _animSmAddCondBtn;
    internal Button _animSmForceBtn;
    internal Button _animSmCondVisBtn;
    internal bool _mSmShowConditionLabels = false;
    internal string _mSmLastFitKey = "";
    internal bool _lastChromeAnimPlaying = false;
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
    internal string[] _mSmClipGroups = new string[0];
    internal float[] _mSmClipFps = new float[0];
    internal int _mSmActiveClipIdx = 0;
    internal float _animClipFps = 60.0f;
    internal bool[] _aTrIsSprite = new bool[0];
    internal string[] _aKeyLabels = new string[0];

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
    internal Button _btnAnim2dDurMinus;
    internal Button _btnAnim2dDurPlus;
    internal Button _btnAnimAddEvent;
    internal Button _btnAnimAddClip;
    internal Button _btnAnimClipSwitch;
    internal Popup _animClipPopup;
    internal StackPanel _animClipPopupList;
    internal Button _btnAnimDopeCurve;
    private Button _btnAnimValueCurves;
    private Button _btnMotionKeyEasing;
    internal Popup _motionKeyEasingPopup;
    internal bool _motionEasingDetached = false;
    internal Button _btnAnimZoomOut;
    internal Button _btnAnimZoomFit;
    internal Button _btnAnimZoomIn;
    internal Button _btnAnim2dStepStart;
    internal Button _btnAnim2dPrevFrame;
    internal Button _btnAnim2dStepEnd;
    internal Button _btnAnim2dLoop;
    internal Button _btnAnim2dSpeed;
    internal Button _btnAnim2dInterp;
    internal Button _btnAnim2dMarkerPlay;
    internal Button _btnAnim2dZoomFitIcon;
    internal string[] _motionRailTipKeys = new string[0];
    internal string[] _motionRailTipFallbacks = new string[0];
    internal TextBlock _animTimeReadout;
    internal Grid _animTimelineDopeWrap;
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
        this._motionSmContextMenu = null;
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
        this._mSmClipGroups = new string[0];
        this._mSmClipFps = new float[0];
        this._mSmActiveClipIdx = 0;
        this._animClipFps = 60.0f;
        this._aTrIsSprite = new bool[0];
        this._aKeyLabels = new string[0];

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
        this._mSmShowConditionLabels = false;
        this._mSmLastFitKey = "";
        this._lastChromeAnimPlaying = false;

        this._animHasSceneSeq = false;
        this._animCurveView = false;
        this._animShowFrames = true;
        this._animTimelineMode = "";
        this._animClipName = "";
        this._animCurTime = 0.0f;
        this._animDuration = 1.0f;
        this._animPlaying = false;
        this.SetAnimRecording(false);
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
        this._animLeftW = 296.0f;
        this._animRightW = 238.0f;
        this.InitAnimStateMachineFields();
        this.InitAnim2dAuthoringFields();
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
        this._motionModeSegWrap = segWrap;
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
        this._btnMotionModeDesign.SetContent(this.LocText("ModeDesign", "Rig / Setup"));
        this._btnMotionModeDesign.SetToolTip(this.LocText("TipMotionStageDesign", "Edit Rest Pose, Vector Shapes & Rig"));
        this._btnMotionModeDesign.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "design"));
        };

        this._btnMotionModeAnimate = new Button();
        this._btnMotionModeAnimate.Height = 22.0f;
        this._btnMotionModeAnimate.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnMotionModeAnimate.SetContent(this.LocText("ModeAnimate", "Animate"));
        this._btnMotionModeAnimate.SetToolTip(this.LocText("TipMotionStageAnimate", "Animate Frames, Bones & Keyframes"));
        this._btnMotionModeAnimate.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "animate"));
        };

        this._btnMotionModeStateMachine = new Button();
        this._btnMotionModeStateMachine.Height = 22.0f;
        this._btnMotionModeStateMachine.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnMotionModeStateMachine.SetContent(this.LocText("ModeStateMachine", "State Machine"));
        this._btnMotionModeStateMachine.SetToolTip(this.LocText("TipMotionStageStateMachine", "Edit Animation State Machine, Parameters & Transitions"));
        this._btnMotionModeStateMachine.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "statemachine"));
        };
        segRow.AddChild(this._btnMotionModeDesign);
        segRow.AddChild(this._btnMotionModeAnimate);
        segRow.AddChild(this._btnMotionModeStateMachine);
        segWrap.Child = segRow;
        leftRow.AddChild(segWrap);

        var a2SegWrap = new Border();
        this._anim2dModeSegWrap = a2SegWrap;
        a2SegWrap.CornerRadius = new CornerRadius(4.0f);
        a2SegWrap.BorderThickness = new Thickness(1.0f);
        a2SegWrap.Padding = new Thickness(2.0f);
        a2SegWrap.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(a2SegWrap, "Theme.BgToolbarGroup");
        this.BindThemeBorder(a2SegWrap, "Theme.Border");

        var a2SegRow = new StackPanel();
        a2SegRow.Orientation = Orientation.Horizontal;
        a2SegRow.Spacing = 2.0f;

        this._btnAnim2dModeStage = new Button();
        this._btnAnim2dModeStage.Height = 22.0f;
        this._btnAnim2dModeStage.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnAnim2dModeStage.SetContent(this.BpLoc("ModeAnim2dStage", "Stage", "动作舞台"));
        this._btnAnim2dModeStage.SetToolTip(this.BpLoc("TipAnim2dModeStage", "Edit 2D Clip Frames, Sub-Anims, Hitboxes & Sockets", "编辑 2D 动作帧、子动画、判定框与挂点"));
        this._btnAnim2dModeStage.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "animate"));
        };

        this._btnAnim2dModeSm = new Button();
        this._btnAnim2dModeSm.Height = 22.0f;
        this._btnAnim2dModeSm.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnAnim2dModeSm.SetContent(this.LocText("ModeStateMachine", "State Machine"));
        this._btnAnim2dModeSm.SetToolTip(this.LocText("TipMotionStageStateMachine", "Edit Animation State Machine, Parameters & Transitions"));
        this._btnAnim2dModeSm.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "statemachine"));
        };
        a2SegRow.AddChild(this._btnAnim2dModeStage);
        a2SegRow.AddChild(this._btnAnim2dModeSm);
        a2SegWrap.Child = a2SegRow;
        leftRow.AddChild(a2SegWrap);

        this._anim2dBreadcrumbWrap = new Border();
        this._anim2dBreadcrumbWrap.Height = 24.0f;
        this._anim2dBreadcrumbWrap.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._anim2dBreadcrumbWrap.CornerRadius = new CornerRadius(4.0f);
        this._anim2dBreadcrumbWrap.BorderThickness = new Thickness(1.0f);
        this._anim2dBreadcrumbWrap.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(this._anim2dBreadcrumbWrap, "Theme.BgToolbarGroup");
        this.BindThemeBorder(this._anim2dBreadcrumbWrap, "Theme.Border");
        this._anim2dBreadcrumbText = new TextBlock("2D Animation");
        this._anim2dBreadcrumbText.FontSize = 11.5f;
        this._anim2dBreadcrumbText.FontWeight = "SemiBold";
        this._anim2dBreadcrumbText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._anim2dBreadcrumbText, "Theme.TextPrimary");
        this._anim2dBreadcrumbWrap.Child = this._anim2dBreadcrumbText;
        leftRow.AddChild(this._anim2dBreadcrumbWrap);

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
        this._motionInteractiveBtn = new Button();
        this._motionInteractiveBtn.SetContent("Interactive Preview");
        this._motionInteractiveBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand(self._motionInteractiveActive ? "motion_preview_stop" : "motion_preview_start", "");
        };
        leftRow.AddChild(this._motionInteractiveBtn);
        this._motionInteractiveReset = new Button();
        this._motionInteractiveReset.SetContent("Reset");
        this._motionInteractiveReset.Visibility = Visibility.Collapsed;
        this._motionInteractiveReset.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_preview_reset", "");
        };
        leftRow.AddChild(this._motionInteractiveReset);
        this._motionArtboardSelector = this.MakeDropdownButton("Artboard", "Select motion artboard", "Theme.BgInput", "Theme.TextSecondary");
        this._motionArtboardSelector.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_open_artboard_selector", ""); };
        leftRow.AddChild(this._motionArtboardSelector);
        this._motionMachineSelector = this.MakeDropdownButton("Machine", "Select active state machine", "Theme.BgInput", "Theme.TextSecondary");
        this._motionMachineSelector.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_open_state_machine_selector", ""); };
        leftRow.AddChild(this._motionMachineSelector);
        this._motionTraceSelector = new Button();
        this._motionTraceSelector.SetContent("Trace");
        this._motionTraceSelector.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_open_transition_trace", ""); };
        leftRow.AddChild(this._motionTraceSelector);
        this.BuildMotionStructureButtons(leftRow);
        this.RefreshMotionScopeSelectors();

        this._btnAnim2dPreviewFlipX = new Button();
        this._btnAnim2dPreviewFlipX.Height = 22.0f;
        this._btnAnim2dPreviewFlipX.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnAnim2dPreviewFlipX.CornerRadius = new CornerRadius(4.0f);
        this._btnAnim2dPreviewFlipX.Visibility = Visibility.Collapsed;
        this._btnAnim2dPreviewFlipX.SetContent(this.BpLoc("BtnAnim2dMirror", "Mirror", "镜像"));
        this._btnAnim2dPreviewFlipX.SetToolTip(this.BpLoc("TipAnim2dFlipX", "Preview horizontal FlipX mirroring (Sprite + Boxes + Sockets)", "左右镜像预览（同步翻转精灵、判定框与挂点）"));
        this._btnAnim2dPreviewFlipX.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_toggle_preview_flipx", "");
        };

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

        // Row 1: Motion Viewport Layer (Viewport + Tool Rail) vs Full-Stage State Machine Host
        var canvasHost = new Grid();
        UIElement.SetGridRow(canvasHost, 1);

        this._motionViewportLayer = new Grid();
        this._motionViewportLayer.ClipToBounds = true;

        var vpInner = new Grid();
        vpInner.ClipToBounds = true;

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
        this.MotionViewport.MouseLeave += (object s, MouseEventArgs e) => {
            if (self._motionInteractiveActive) { self.DispatchCommand("motion_preview_pointer_leave", ""); }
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
        vpInner.AddChild(this.MotionViewport);

        var railCard = new Border();
        this._motionRailCard = railCard;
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
        this._motionRailStack = railStack;
        railStack.Orientation = Orientation.Vertical;
        railStack.Spacing = 3.0f;
        railStack.HorizontalAlignment = HorizontalAlignment.Center;

        this._motionRailButtons = new Button[0];
        this._motionRailIds = new string[0];
        this._motionRailTipKeys = new string[0];
        this._motionRailTipFallbacks = new string[0];
        string[] toolIds = new string[12];
        toolIds[0] = "select"; toolIds[1] = "move"; toolIds[2] = "rotate"; toolIds[3] = "scale";
        toolIds[4] = "bone"; toolIds[5] = "ik"; toolIds[6] = "pen"; toolIds[7] = "points";
        toolIds[8] = "mesh"; toolIds[9] = "weight"; toolIds[10] = "physics"; toolIds[11] = "hitbox";
        string[] toolIcons = new string[12];
        toolIcons[0] = "cursor"; toolIcons[1] = "move"; toolIcons[2] = "rotate"; toolIcons[3] = "scale";
        toolIcons[4] = "bone"; toolIcons[5] = "ik"; toolIcons[6] = "pen"; toolIcons[7] = "cursor";
        toolIcons[8] = "mesh"; toolIcons[9] = "weight"; toolIcons[10] = "physics"; toolIcons[11] = "collider_2d";
        string[] toolTipKeys = new string[12];
        toolTipKeys[0] = "TipMotionToolSelect"; toolTipKeys[1] = "TipMotionToolMove";
        toolTipKeys[2] = "TipMotionToolRotate"; toolTipKeys[3] = "TipMotionToolScale";
        toolTipKeys[4] = "TipMotionToolBone"; toolTipKeys[5] = "TipMotionToolIk";
        toolTipKeys[6] = "TipMotionToolPen"; toolTipKeys[7] = "TipMotionToolPoints";
        toolTipKeys[8] = "TipMotionToolMesh"; toolTipKeys[9] = "TipMotionToolWeight";
        toolTipKeys[10] = "TipMotionToolPhysics"; toolTipKeys[11] = "TipMotionToolHitbox";
        string[] toolTips = new string[12];
        toolTips[0] = "Select artwork; drag to move (V)";
        toolTips[1] = "Drag artwork or a transform axis to move (G)";
        toolTips[2] = "Drag the rotation handle (R)";
        toolTips[3] = "Drag a corner to resize; Shift keeps proportions (E)";
        toolTips[4] = "Create / Translate Bone (B)";
        toolTips[5] = "IK Target & Constraint (I)";
        toolTips[6] = "Pen / Edit Selected Path (P)";
        toolTips[7] = "Edit Path Points (A)";
        toolTips[8] = "Mesh Deform Cage (M)";
        toolTips[9] = "Vertex Weights (W): select an anchor, then Left/Right chooses a bone and Up/Down edits its weight";
        toolTips[10] = "Spring Physics Bone (S)";
        toolTips[11] = "Hitbox / Hurtbox Collider (C)";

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
        vpInner.AddChild(railCard);

        this._motionPenHint = new Border();
        this._motionPenHint.Name = "MotionPenHint";
        this._motionPenHint.IsHitTestVisible = false;
        this._motionPenHint.HorizontalAlignment = HorizontalAlignment.Center;
        this._motionPenHint.VerticalAlignment = VerticalAlignment.Bottom;
        this._motionPenHint.Margin = new Thickness(50.0f, 0.0f, 16.0f, 10.0f);
        this._motionPenHint.Padding = new Thickness(9.0f, 5.0f, 9.0f, 5.0f);
        this.StyleFloatingOverlaySurface(this._motionPenHint, 6.0f);
        this._motionPenHint.Visibility = Visibility.Collapsed;
        this._motionPenHintText = new TextBlock();
        this._motionPenHintText.FontSize = 11.0f;
        this._motionPenHintText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._motionPenHintText, "Theme.TextPrimary");
        this._motionPenHint.Child = this._motionPenHintText;
        vpInner.AddChild(this._motionPenHint);

        // v4 Anim2D Floating Stage Controls: Left Playback/Onion/Mirror Pill + Right Multi-Dir Compass/Turntable Pill
        this._anim2dStageFloatingBar = new Grid();
        this._anim2dStageFloatingBar.Name = "Anim2dStageFloatingBar";
        this._anim2dStageFloatingBar.SetColumnDefinitions("Auto,*,Auto");
        this._anim2dStageFloatingBar.VerticalAlignment = VerticalAlignment.Top;
        this._anim2dStageFloatingBar.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._anim2dStageFloatingBar.Margin = new Thickness(10.0f, 10.0f, 10.0f, 0.0f);
        this._anim2dStageFloatingBar.Visibility = Visibility.Collapsed;

        // Top-Left Floating Pill: [▶] 0.12s / 0.32s  12 FPS  [Onion]  [Mirror]
        this._anim2dStagePlayPill = new Border();
        this._anim2dStagePlayPill.Padding = new Thickness(8.0f, 4.0f, 8.0f, 4.0f);
        this.StyleFloatingOverlaySurface(this._anim2dStagePlayPill, 6.0f);
        UIElement.SetGridColumn(this._anim2dStagePlayPill, 0);

        var playPillRow = new StackPanel();
        playPillRow.Orientation = Orientation.Horizontal;
        playPillRow.Spacing = 6.0f;
        playPillRow.VerticalAlignment = VerticalAlignment.Center;

        this._btnAnim2dStagePlay = new Button();
        this._btnAnim2dStagePlay.Width = 22.0f;
        this._btnAnim2dStagePlay.Height = 22.0f;
        this._btnAnim2dStagePlay.Padding = new Thickness(0.0f);
        this._btnAnim2dStagePlay.CornerRadius = new CornerRadius(4.0f);
        this.StyleFlatButton(this._btnAnim2dStagePlay);
        this.SetPureIconButtonContent(this._btnAnim2dStagePlay, "play", "Theme.Success", 12.0f);
        this._btnAnim2dStagePlay.SetToolTip(this.BpLoc("TipStagePlayPause", "Play / Pause Animation (Space)", "播放 / 暂停动画 (Space)"));
        this._btnAnim2dStagePlay.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand(self._animPlaying ? "motion_pause" : "motion_play", "");
        };

        this._txtAnim2dStageTime = new TextBlock("0.00s / 0.32s");
        this._txtAnim2dStageTime.FontSize = 11.5f;
        this._txtAnim2dStageTime.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._txtAnim2dStageTime.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._txtAnim2dStageTime, "Theme.TextPrimary");

        this._txtAnim2dStageFps = new TextBlock("12 FPS");
        this._txtAnim2dStageFps.FontSize = 11.0f;
        this._txtAnim2dStageFps.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._txtAnim2dStageFps.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._txtAnim2dStageFps, "Theme.TextMuted");

        this._btnAnim2dStageOnion = new Button();
        this._btnAnim2dStageOnion.Height = 22.0f;
        this._btnAnim2dStageOnion.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnAnim2dStageOnion.CornerRadius = new CornerRadius(4.0f);
        this._btnAnim2dStageOnion.SetContent(this.LocText("BtnOnionSkin", "Onion"));
        this._btnAnim2dStageOnion.SetToolTip(this.BpLoc("TipOnionSkinV4", "Toggle single-cycle Onion Skin ghost frames across all visible visual tracks", "开关单周期全可见视觉轨洋葱皮预览"));
        this._btnAnim2dStageOnion.Click += (object s, RoutedEventArgs e) => {
            self._motionOnionSkinEnabled = !self._motionOnionSkinEnabled;
            self.RefreshMotionStageChrome();
            self.DispatchCommand("motion_toggle_onion_skin", "");
            if (self.MotionViewport != null) { self.MotionViewport.InvalidateGizmos(); }
        };

        this._btnAnim2dStageGuides = new Button();
        this._btnAnim2dStageGuides.Height = 22.0f;
        this._btnAnim2dStageGuides.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnAnim2dStageGuides.CornerRadius = new CornerRadius(4.0f);
        this.StyleFlatButton(this._btnAnim2dStageGuides);
        this._btnAnim2dStageGuides.SetContent(this.BpLoc("BtnStageGuides", "Guides ▾", "辅助/光照 ▾"));
        this._btnAnim2dStageGuides.SetToolTip(this.BpLoc("TipStageGuidesV5", "Configure 2D Lit/GPU Preview, Grid/Ground/RootMotion Guides & Onion Skin Frames", "配置 2D 光照/GPU 同源预览、网格/地线/根运动轨迹与洋葱皮帧数"));
        this._btnAnim2dStageGuides.Click += (object s, RoutedEventArgs e) => {
            self.OpenAnim2dStageGuidesMenu(self._btnAnim2dStageGuides);
        };

        playPillRow.AddChild(this._btnAnim2dStagePlay);
        playPillRow.AddChild(this._txtAnim2dStageTime);
        playPillRow.AddChild(this._txtAnim2dStageFps);
        playPillRow.AddChild(this._btnAnim2dStageOnion);
        playPillRow.AddChild(this._btnAnim2dPreviewFlipX);
        playPillRow.AddChild(this._btnAnim2dStageGuides);
        this._anim2dStagePlayPill.Child = playPillRow;

        // Top-Right Floating Multi-Direction Compass Pill: [🧭] < Dir 04 (45°) > | [Turntable]
        this._anim2dDirCompassCard = new Border();
        this._anim2dDirCompassCard.Name = "Anim2dDirCompassPill";
        this._anim2dDirCompassCard.Padding = new Thickness(7.0f, 4.0f, 7.0f, 4.0f);
        this._anim2dDirCompassCard.Visibility = Visibility.Collapsed;
        this.StyleFloatingOverlaySurface(this._anim2dDirCompassCard, 6.0f);
        UIElement.SetGridColumn(this._anim2dDirCompassCard, 2);

        var dirCardRow = new StackPanel();
        dirCardRow.Orientation = Orientation.Horizontal;
        dirCardRow.Spacing = 4.0f;
        dirCardRow.VerticalAlignment = VerticalAlignment.Center;

        this._btnAnim2dCompass = new Button();
        this._btnAnim2dCompass.Width = 22.0f;
        this._btnAnim2dCompass.Height = 22.0f;
        this._btnAnim2dCompass.Padding = new Thickness(0.0f);
        this._btnAnim2dCompass.CornerRadius = new CornerRadius(4.0f);
        this._btnAnim2dCompass.Visibility = Visibility.Collapsed;
        this.StyleFlatButton(this._btnAnim2dCompass);
        this.SetPureIconButtonContent(this._btnAnim2dCompass, "compass", "Theme.TextSecondary", 13.0f);
        this._btnAnim2dCompass.SetToolTip(this.BpLoc("TipDirCompass", "Open Interactive Direction Compass", "打开交互式方向罗盘"));
        this.BuildAnim2dCompassPopup();
        this._btnAnim2dCompass.Click += (object s, RoutedEventArgs e) => {
            if (self._anim2dCompassPopup != null) {
                if (self._anim2dCompassCanvas != null) { self._anim2dCompassCanvas.InvalidateDraw(); }
                self._anim2dCompassPopup.IsOpen = !self._anim2dCompassPopup.IsOpen;
            }
        };

        this._anim2dDirStepperBar = new StackPanel();
        this._anim2dDirStepperBar.Orientation = Orientation.Horizontal;
        this._anim2dDirStepperBar.Spacing = 2.0f;
        this._anim2dDirStepperBar.VerticalAlignment = VerticalAlignment.Center;
        this._anim2dDirStepperBar.Visibility = Visibility.Collapsed;

        this._btnAnim2dDirPrev = new Button();
        this._btnAnim2dDirPrev.Width = 20.0f;
        this._btnAnim2dDirPrev.Height = 22.0f;
        this._btnAnim2dDirPrev.Padding = new Thickness(0.0f);
        this._btnAnim2dDirPrev.FontSize = 11.0f;
        this._btnAnim2dDirPrev.SetContent("‹");
        this._btnAnim2dDirPrev.SetToolTip(this.BpLoc("TipDirPrev", "Previous Direction", "上一个方向"));
        this._btnAnim2dDirPrev.Click += (object s, RoutedEventArgs e) => {
            int step = 1;
            if (self._motionAnim2dDirMode == "Way4") { step = 8; }
            else if (self._motionAnim2dDirMode == "Way8") { step = 4; }
            int nextDir = (self._motionAnim2dDir32 + 32 - step) % 32;
            self.DispatchCommand("motion_set_dir32", self.EncodePayloadPair("extra.dir", EditorMath.IntToStr(nextDir)));
        };

        this._btnAnim2dDirReadout = new Button();
        this._btnAnim2dDirReadout.Height = 22.0f;
        this._btnAnim2dDirReadout.MinWidth = 98.0f;
        this._btnAnim2dDirReadout.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._btnAnim2dDirReadout.CornerRadius = new CornerRadius(4.0f);
        this.StyleFlatButton(this._btnAnim2dDirReadout);
        this._txtAnim2dDirLabel = new TextBlock("Dir 00 (0°)");
        this._txtAnim2dDirLabel.FontSize = 11.5f;
        this._txtAnim2dDirLabel.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._txtAnim2dDirLabel.HorizontalAlignment = HorizontalAlignment.Center;
        this._txtAnim2dDirLabel.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._txtAnim2dDirLabel, "Theme.TextPrimary");
        this._btnAnim2dDirReadout.SetContent(this._txtAnim2dDirLabel);
        this._btnAnim2dDirReadout.SetToolTip(this.BpLoc("TipDirReadout", "Click to open Direction Compass", "点击打开方向罗盘"));
        this._btnAnim2dDirReadout.Click += (object s, RoutedEventArgs e) => {
            if (self._anim2dCompassPopup != null) {
                if (self._anim2dCompassCanvas != null) { self._anim2dCompassCanvas.InvalidateDraw(); }
                self._anim2dCompassPopup.IsOpen = !self._anim2dCompassPopup.IsOpen;
            }
        };

        this._btnAnim2dDirNext = new Button();
        this._btnAnim2dDirNext.Width = 20.0f;
        this._btnAnim2dDirNext.Height = 22.0f;
        this._btnAnim2dDirNext.Padding = new Thickness(0.0f);
        this._btnAnim2dDirNext.FontSize = 11.0f;
        this._btnAnim2dDirNext.SetContent("›");
        this._btnAnim2dDirNext.SetToolTip(this.BpLoc("TipDirNext", "Next Direction", "下一个方向"));
        this._btnAnim2dDirNext.Click += (object s, RoutedEventArgs e) => {
            int step = 1;
            if (self._motionAnim2dDirMode == "Way4") { step = 8; }
            else if (self._motionAnim2dDirMode == "Way8") { step = 4; }
            int nextDir = (self._motionAnim2dDir32 + step) % 32;
            self.DispatchCommand("motion_set_dir32", self.EncodePayloadPair("extra.dir", EditorMath.IntToStr(nextDir)));
        };

        this._anim2dDirStepperBar.AddChild(this._btnAnim2dDirPrev);
        this._anim2dDirStepperBar.AddChild(this._btnAnim2dDirReadout);
        this._anim2dDirStepperBar.AddChild(this._btnAnim2dDirNext);

        var dirSep = new Border();
        dirSep.Width = 1.0f;
        dirSep.Height = 14.0f;
        dirSep.Margin = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
        this.BindThemeBackground(dirSep, "Theme.Border");

        this._btnAnim2dTurntable = new Button();
        this._btnAnim2dTurntable.Height = 22.0f;
        this._btnAnim2dTurntable.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnAnim2dTurntable.CornerRadius = new CornerRadius(4.0f);
        this._btnAnim2dTurntable.SetContent(this.BpLoc("BtnTurntable", "Turntable", "转盘预览"));
        this._btnAnim2dTurntable.SetToolTip(this.BpLoc("TipTurntable", "Auto-rotate through all directions to verify multi-angle continuity", "自动循环旋转所有方向以检查多朝向连贯性"));
        this._btnAnim2dTurntable.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_toggle_turntable", "");
        };

        dirCardRow.AddChild(this._btnAnim2dCompass);
        dirCardRow.AddChild(this._anim2dDirStepperBar);
        dirCardRow.AddChild(dirSep);
        dirCardRow.AddChild(this._btnAnim2dTurntable);
        this._anim2dDirCompassCard.Child = dirCardRow;

        this._anim2dStageFloatingBar.AddChild(this._anim2dStagePlayPill);
        this._anim2dStageFloatingBar.AddChild(this._anim2dDirCompassCard);
        vpInner.AddChild(this._anim2dStageFloatingBar);

        this._motionViewportLayer.AddChild(vpInner);

        canvasHost.AddChild(this._motionViewportLayer);
        canvasHost.AddChild(this.BuildMotionSmFullStageHost());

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
        if (this.MotionViewport != null) {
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
        if (this._motionInteractiveActive && e != null) {
            if (e.Key == KeyCode.Escape) { this.DispatchCommand("motion_preview_stop", ""); }
            e.Handled = true;
            return;
        }
        if (e == null || e.Handled || this.IsTextInputFocused()) { return; }
        if (!this._motionAnim2dActive && this._motionStageMode == "design" &&
            this._motionActiveTool == "weight" && e.Modifiers == 0) {
            string step = "";
            if (e.Key == KeyCode.Left) { step = this.EncodePayloadPair("extra.paletteStep", "-1"); }
            else if (e.Key == KeyCode.Right) { step = this.EncodePayloadPair("extra.paletteStep", "1"); }
            else if (e.Key == KeyCode.Up) { step = this.EncodePayloadPair("extra.weightDelta", "0.05"); }
            else if (e.Key == KeyCode.Down) { step = this.EncodePayloadPair("extra.weightDelta", "-0.05"); }
            if (step.Length > 0) {
                this.DispatchCommand("motion_weight_vertex", step);
                e.Handled = true;
                return;
            }
        }
        bool keyPoints = !this._motionAnim2dActive && this._motionStageMode == "animate" && this._motionActiveTool == "points";
        bool pointEditing = keyPoints || (!this._motionAnim2dActive && this._motionStageMode == "design" &&
            (this._motionActiveTool == "points" || (this._motionActiveTool == "pen" && this._motionPenEditingExisting)));
        if (pointEditing && e.Modifiers == 0) {
            string pointCommand = "";
            if (e.Key == KeyCode.Escape) { pointCommand = "motion_point_cancel"; }
            else if (!keyPoints && (e.Key == KeyCode.Delete || e.Key == KeyCode.Backspace)) { pointCommand = "motion_point_delete"; }
            else if (!keyPoints && e.Key == KeyCode.S) { pointCommand = "motion_point_smooth"; }
            else if (!keyPoints && e.Key == KeyCode.C) { pointCommand = "motion_point_corner"; }
            if (pointCommand.Length > 0) {
                this.DispatchCommand(pointCommand, "");
                if (e.Key == KeyCode.Escape && this._motionVpActiveButton == 0) {
                    this._motionVpActiveButton = -1;
                    if (this.MotionViewport != null) { this.MotionViewport.EndPointerCapture(); }
                }
                e.Handled = true;
                return;
            }
        }
        if (e.Key == KeyCode.Escape && this._motionVpActiveButton == 0 &&
            !this._motionAnim2dActive && this._motionStageMode == "design" &&
            (this._motionActiveTool == "select" || this._motionActiveTool == "move" ||
             this._motionActiveTool == "scale" || this._motionActiveTool == "rotate")) {
            this.DispatchCommand("motion_vector_cancel_transform", "");
            this._motionVpActiveButton = -1;
            if (this.MotionViewport != null) { this.MotionViewport.EndPointerCapture(); }
            e.Handled = true;
            return;
        }
        if (!pointEditing && !this._motionAnim2dActive && this._motionStageMode == "design" &&
            this._motionActiveTool == "pen" && e.Modifiers == 0) {
            if (e.Key == KeyCode.Enter) {
                this.DispatchCommand("motion_pen_finish", "");
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.Escape) {
                this.DispatchCommand("motion_pen_cancel", "");
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.Backspace) {
                this.DispatchCommand("motion_pen_delete_anchor", "");
                e.Handled = true;
                return;
            }
        }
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
        else if (e.Key == KeyCode.G) { nextTool = "move"; }
        else if (e.Key == KeyCode.R) { nextTool = "rotate"; }
        else if (e.Key == KeyCode.E) { nextTool = "scale"; }
        else if (e.Key == KeyCode.B) { nextTool = "bone"; }
        else if (e.Key == KeyCode.I) { nextTool = "ik"; }
        else if (e.Key == KeyCode.P && !this._motionAnim2dActive && this._motionStageMode == "design") { nextTool = "pen"; }
        else if (e.Key == KeyCode.A && !this._motionAnim2dActive && (this._motionStageMode == "design" || this._motionStageMode == "animate")) { nextTool = "points"; }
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
        int btn = this._motionVpActiveButton >= 0 ? this._motionVpActiveButton : e.Button;
        this._motionVpActiveButton = -1;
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
        if (modeTag == "statemachine") {
            this._motionStageMode = "statemachine";
        } else if (modeTag == "animate") {
            this._motionStageMode = "animate";
        } else {
            this._motionStageMode = "design";
        }
        this._motionZoomPct = zoomPct > 5.0f ? zoomPct : 100.0f;
        this._motionIkPoseEnabled = ikPose;
        this._motionHitboxEnabled = showHitboxes;
        this._motionLiveBackdropEnabled = liveBackdrop;
        this._motionLiveBackdropLabel = (backdropLabel != null && backdropLabel.Length > 0) ? backdropLabel : (liveBackdrop ? "HUD" : "OFF");
        this._motionArtboardW = artW > 1.0f ? artW : 512.0f;
        this._motionArtboardH = artH > 1.0f ? artH : 512.0f;
        this.RefreshMotionStageChrome();
    }

    public void HostSetMotionActiveTool(string toolId, bool penEditingExisting) {
        this._motionPenEditingExisting = penEditingExisting;
        this._motionActiveTool = (toolId != null && toolId.Length > 0) ? toolId : "select";
        this.RefreshMotionStageChrome();
    }

    public void HostSetMotionAnim2dMode(bool active, int dir32, string dirModeLabel) {
        this._motionAnim2dActive = active;
        this._motionAnim2dDir32 = ((dir32 % 32) + 32) % 32;
        this._motionAnim2dDirMode = dirModeLabel != null ? dirModeLabel : "";
        this.RefreshMotionStageChrome();
    }

    public void HostSetAnim2dDirectionExtras(bool isMirrored, int dirSlot, int totalSlots, bool turntableActive) {
        this._anim2dDirMirrored = isMirrored;
        this._anim2dDirSlot = dirSlot;
        this._anim2dDirTotalSlots = totalSlots > 0 ? totalSlots : 1;
        this._anim2dTurntableActive = turntableActive;
        this.RefreshMotionStageChrome();
        if (this._anim2dCompassCanvas != null) {
            this._anim2dCompassCanvas.InvalidateDraw();
        }
    }

    internal void RefreshAnim2dStageFloatingReadout() {
        if (this._txtAnim2dStageTime != null) {
            this._txtAnim2dStageTime.Text = this.FormatFixed2(this._animCurTime) + "s / " + this.FormatFixed2(this._animDuration) + "s";
        }
        if (this._txtAnim2dStageFps != null) {
            float fps = (this._animClipFps > 0.5f) ? this._animClipFps : 12.0f;
            this._txtAnim2dStageFps.Text = EditorMath.IntToStr(EditorMath.RoundToInt(fps)) + " FPS";
        }
        if (this._btnAnim2dStagePlay != null) {
            this.SetPureIconButtonContent(this._btnAnim2dStagePlay, this._animPlaying ? "pause" : "play", "Theme.Success", 12.0f);
        }
    }

    public void HostSetAnim2dPreviewFlipX(bool flipX) {
        this._anim2dPreviewFlipX = flipX;
        this.RefreshMotionStageChrome();
    }

    public string HostGetMotionZoomLabel() {
        return EditorMath.IntToStr(EditorMath.RoundToInt(this._motionZoomPct)) + "%";
    }

    public string HostGetMotionHitboxLabel() {
        return this.LocText("BtnHitbox", "Hitbox");
    }

    internal void RefreshMotionStageChrome() {
        this.RefreshMotionStructureButtons();
        if (this._motionInteractiveBtn != null) {
            this._motionInteractiveBtn.Visibility = this._motionAnim2dActive ? Visibility.Collapsed : Visibility.Visible;
            this.RefreshMotionScopeSelectors();
        }
        bool isAnim = (this._motionStageMode == "animate");
        bool isSmStage = (this._motionStageMode == "statemachine");
        bool isDesign = !isAnim && !isSmStage;
        int zoomInt = EditorMath.RoundToInt(this._motionZoomPct);
        int awInt = EditorMath.RoundToInt(this._motionArtboardW);
        int ahInt = EditorMath.RoundToInt(this._motionArtboardH);
        string designLoc = this.LocText("ModeDesign", "Rig / Setup");
        string smLoc = this.LocText("ModeStateMachine", "State Machine");
        string dirModeSafe = this._motionAnim2dDirMode != null ? this._motionAnim2dDirMode : "";
        string mirrorSafe = this._a2MarkerPlayName != null ? this._a2MarkerPlayName : "";
        string a2KindSafe = this._anim2dCanvasKind != null ? this._anim2dCanvasKind : "";
        string a2CrumbSafe = this._anim2dBreadcrumb != null ? this._anim2dBreadcrumb : "";
        string sig = this._motionStageMode + "|" + EditorMath.IntToStr(zoomInt)
            + "|" + (this._motionIkPoseEnabled ? "1" : "0")
            + "|" + (this._motionHitboxEnabled ? "1" : "0")
            + "|" + (this._motionOnionSkinEnabled ? "1" : "0")
            + "|" + (this._anim2dPreviewFlipX ? "1" : "0")
            + "|" + (this._anim2dDirMirrored ? "1" : "0")
            + "|" + EditorMath.IntToStr(this._anim2dDirSlot)
            + "|" + EditorMath.IntToStr(this._anim2dDirTotalSlots)
            + "|" + (this._anim2dTurntableActive ? "1" : "0")
            + "|" + (this._motionLiveBackdropEnabled ? "1" : "0")
            + "|" + (this._splitRsActive ? "1" : "0")
            + "|" + (this._motionAnim2dActive ? "1" : "0")
            + "|" + a2KindSafe + "|" + a2CrumbSafe
            + "|" + EditorMath.IntToStr(this._motionAnim2dDir32)
            + "|" + dirModeSafe + "|" + mirrorSafe
            + "|" + EditorMath.IntToStr(awInt) + "x" + EditorMath.IntToStr(ahInt)
            + "|" + this._motionActiveTool + "|" + (this._motionPenEditingExisting ? "edit" : "draw") + "|" + designLoc + "|" + smLoc;
        if (this._lastMotionStageChromeSig == sig) {
            return;
        }
        this._lastMotionStageChromeSig = sig;
        if (this._motionPenHint != null) {
            bool showPen = isDesign && !this._motionAnim2dActive && this._motionActiveTool == "pen" && !this._motionPenEditingExisting;
            bool showPoints = isDesign && !this._motionAnim2dActive &&
                (this._motionActiveTool == "points" || (this._motionActiveTool == "pen" && this._motionPenEditingExisting));
            bool showPointKeys = isAnim && !this._motionAnim2dActive && this._motionActiveTool == "points";
            this._motionPenHint.Visibility = (showPen || showPoints || showPointKeys) ? Visibility.Visible : Visibility.Collapsed;
            if (showPointKeys && this._motionPenHintText != null) {
                this._motionPenHintText.Text = this.BpLoc("MotionPointKeyHint",
                    "Drag anchors or handles to set keys | Change path topology in Design",
                    "拖动锚点或手柄设置关键帧｜增删节点请切回设计模式");
            }
            if (showPen && this._motionPenHintText != null) {
                this._motionPenHintText.Text = this.BpLoc("MotionPenCanvasHint",
                    "Click anchors · Drag for curves · Click first to close · Enter: finish open · Esc: discard",
                    "点击落点 · 拖动拉出曲线 · 点首锚点闭合 · Enter 完成开放路径 · Esc 取消");
            }
        }
        if (isDesign && !this._motionAnim2dActive && this._motionPenHintText != null &&
            (this._motionActiveTool == "points" || (this._motionActiveTool == "pen" && this._motionPenEditingExisting))) {
            this._motionPenHintText.Text = this._motionActiveTool == "pen"
                ? this.BpLoc("MotionSmartPenHint",
                    "Click path: add/edit · Click blank: draw · Shift-click: draw anywhere · Del: remove point · Alt: change handles",
                    "点路径：加点/编辑 · 点空白：起笔 · Shift+单击：任意处起笔 · Del 删点 · Alt 调整手柄")
                : this.BpLoc("MotionPenEditHint",
                    "Ctrl-click segment: add · Ctrl-click anchor or Del: remove · Alt-click: corner/smooth · Alt-drag: pull handles",
                    "Ctrl+点曲线加点 · Ctrl+点锚点或 Del 删点 · Alt+点切换角点/平滑 · Alt+拖手柄");
        }
        if (this._motionModeSegWrap != null) {
            this._motionModeSegWrap.Visibility = this._motionAnim2dActive ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._anim2dModeSegWrap != null) {
            this._anim2dModeSegWrap.Visibility = this._motionAnim2dActive ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAnim2dModeStage != null) {
            this.StyleActionToggleButton(this._btnAnim2dModeStage, !isSmStage);
            this._btnAnim2dModeStage.SetContent(this.BpLoc("ModeAnim2dStage", "Stage", "动作舞台"));
        }
        if (this._btnAnim2dModeSm != null) {
            this.StyleActionToggleButton(this._btnAnim2dModeSm, isSmStage);
            this._btnAnim2dModeSm.SetContent(smLoc);
        }
        if (this._btnAnim2dPreviewFlipX != null) {
            this._btnAnim2dPreviewFlipX.Visibility = (this._motionAnim2dActive && !isSmStage) ? Visibility.Visible : Visibility.Collapsed;
            this.StyleActionToggleButton(this._btnAnim2dPreviewFlipX, this._anim2dPreviewFlipX);
            this._btnAnim2dPreviewFlipX.SetContent(this.BpLoc("BtnAnim2dMirror", "Mirror", "镜像"));
        }
        if (this._anim2dStageFloatingBar != null) {
            this._anim2dStageFloatingBar.Visibility = (this._motionAnim2dActive && !isSmStage) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._motionRailCard != null) {
            this._motionRailCard.Margin = (this._motionAnim2dActive && !isSmStage)
                ? new Thickness(10.0f, 52.0f, 0.0f, 0.0f)
                : new Thickness(10.0f, 10.0f, 0.0f, 0.0f);
        }
        if (this._btnAnim2dStageOnion != null) {
            this.StyleActionToggleButton(this._btnAnim2dStageOnion, this._motionOnionSkinEnabled);
            this._btnAnim2dStageOnion.SetContent(this.LocText("BtnOnionSkin", "Onion"));
        }
        this.RefreshAnim2dStageFloatingReadout();
        if (this._anim2dBreadcrumbWrap != null) {
            this._anim2dBreadcrumbWrap.Visibility = this._motionAnim2dActive ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._anim2dBreadcrumbText != null && this._anim2dBreadcrumb != null && this._anim2dBreadcrumb.Length > 0) {
            this._anim2dBreadcrumbText.Text = this._anim2dBreadcrumb;
        }
        if (this._btnMotionModeDesign != null) {
            this.StyleActionToggleButton(this._btnMotionModeDesign, isDesign);
            this._btnMotionModeDesign.SetContent(designLoc);
            this._btnMotionModeDesign.SetToolTip(this.LocText("TipMotionStageDesign", "Edit Rest Pose, Vector Shapes & Rig"));
        }
        if (this._btnMotionModeAnimate != null) {
            this.StyleActionToggleButton(this._btnMotionModeAnimate, isAnim);
            this._btnMotionModeAnimate.SetContent(this.LocText("ModeAnimate", "Animate"));
            this._btnMotionModeAnimate.SetToolTip(this.LocText("TipMotionStageAnimate", "Animate Frames, Bones & Keyframes"));
        }
        if (this._btnMotionModeStateMachine != null) {
            this.StyleActionToggleButton(this._btnMotionModeStateMachine, isSmStage);
            this._btnMotionModeStateMachine.SetContent(smLoc);
            this._btnMotionModeStateMachine.SetToolTip(this.LocText("TipMotionStageStateMachine", "Edit Animation State Machine, Parameters & Transitions"));
        }
        if (this._btnMotionZoom != null) {
            this._btnMotionZoom.Visibility = isSmStage ? Visibility.Collapsed : Visibility.Visible;
            this.SetDropdownButtonLabel(
                this._btnMotionZoom,
                EditorMath.IntToStr(EditorMath.RoundToInt(this._motionZoomPct)) + "%",
                "Theme.TextSecondary");
        }
        if (this._btnMotionIkPose != null) {
            this._btnMotionIkPose.Visibility = (this._motionAnim2dActive || isSmStage) ? Visibility.Collapsed : Visibility.Visible;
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
        this.RefreshMotionHierarchyChrome();
        this.RefreshAnim2dDrawerChrome();
        bool showMultiDir = this._motionAnim2dActive && !isSmStage && dirModeSafe.Length > 0 && dirModeSafe != "Single" && dirModeSafe != "FlipX2Way";
        bool isFlipDir = showMultiDir && this._anim2dDirMirrored;
        int angleDeg = EditorMath.RoundToInt(((float)this._motionAnim2dDir32 / 32.0f) * 360.0f) % 360;
        int dispDirNum = this._anim2dDirMirrored ? this._motionAnim2dDir32 : this._anim2dDirSlot;
        string dirNumStr = (dispDirNum < 10 ? "0" : "") + EditorMath.IntToStr(dispDirNum);
        string fullDirLabel = "Dir " + dirNumStr + " (" + EditorMath.IntToStr(angleDeg) + "°)";
        string srcStr = (this._anim2dDirSlot < 10 ? "0" : "") + EditorMath.IntToStr(this._anim2dDirSlot);
        if (this._anim2dDirCompassCard != null) {
            this._anim2dDirCompassCard.Visibility = showMultiDir ? Visibility.Visible : Visibility.Collapsed;
            this.BindThemeBorder(this._anim2dDirCompassCard, isFlipDir ? "Theme.Warning" : "Theme.BorderPopup");
        }
        if (this._anim2dDirStepperBar != null) {
            this._anim2dDirStepperBar.Visibility = showMultiDir ? Visibility.Visible : Visibility.Collapsed;
            if (this._btnAnim2dDirPrev != null) { this.StyleFlatButton(this._btnAnim2dDirPrev); }
            if (this._btnAnim2dDirNext != null) { this.StyleFlatButton(this._btnAnim2dDirNext); }
            if (this._btnAnim2dDirReadout != null) {
                this.StyleFlatButton(this._btnAnim2dDirReadout);
                this._btnAnim2dDirReadout.SetToolTip(isFlipDir
                    ? (fullDirLabel + " · FlipX Mirror of Dir " + srcStr + " (click to open compass)")
                    : this.BpLoc("TipDirReadout", "Click to open Direction Compass", "点击打开方向罗盘"));
            }
            if (this._txtAnim2dDirLabel != null) {
                this._txtAnim2dDirLabel.Text = fullDirLabel;
                this.BindThemeForeground(this._txtAnim2dDirLabel, isFlipDir ? "Theme.Warning" : "Theme.TextPrimary");
            }
        }
        if (this._btnAnim2dCompass != null) {
            this._btnAnim2dCompass.Visibility = showMultiDir ? Visibility.Visible : Visibility.Collapsed;
            this.StyleFlatButton(this._btnAnim2dCompass);
            this.SetPureIconButtonContent(this._btnAnim2dCompass, "compass", isFlipDir ? "Theme.Warning" : (showMultiDir ? "Theme.AccentHover" : "Theme.TextSecondary"), 13.0f);
        }
        if (this._btnAnim2dTurntable != null) {
            this._btnAnim2dTurntable.Visibility = showMultiDir ? Visibility.Visible : Visibility.Collapsed;
            this.StyleActionToggleButton(this._btnAnim2dTurntable, this._anim2dTurntableActive);
            this._btnAnim2dTurntable.SetContent(this._anim2dTurntableActive
                ? this.BpLoc("BtnTurntableActive", "⟳ Turntable", "⟳ 转盘中")
                : this.BpLoc("BtnTurntable", "Turntable", "转盘预览"));
        }
        if (this._btnMotionDesignDataPreset != null) {
            this._btnMotionDesignDataPreset.Visibility = this._motionAnim2dActive ? Visibility.Collapsed : Visibility.Visible;
        }
        this.RefreshAnim2dBottomTabsChrome();
        if (this._btnMotionHitbox != null) {
            this._btnMotionHitbox.Visibility = isSmStage ? Visibility.Collapsed : Visibility.Visible;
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
            this._btnMotionOnion.Visibility = (isSmStage || this._motionAnim2dActive) ? Visibility.Collapsed : Visibility.Visible;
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
            this._btnMotionLiveBackdrop.Visibility = isSmStage ? Visibility.Collapsed : Visibility.Visible;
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
            this.MotionViewport.OverlayBadgeText = (isSmStage ? "StateMachine" : (isAnim ? "Animate" : "Rig"))
                + " | " + this._motionActiveTool
                + " | " + EditorMath.IntToStr(EditorMath.RoundToInt(this._motionArtboardW))
                + "x" + EditorMath.IntToStr(EditorMath.RoundToInt(this._motionArtboardH));
        }
        string[] icons = new string[12];
        icons[0] = "cursor"; icons[1] = "move"; icons[2] = "rotate"; icons[3] = "scale";
        icons[4] = "bone"; icons[5] = "ik"; icons[6] = "pen"; icons[7] = "cursor";
        icons[8] = "mesh"; icons[9] = "weight"; icons[10] = "physics"; icons[11] = "collider_2d";
        for (int i = 0; i < this._motionRailButtons.Length; i += 1) {
            Button tb = this._motionRailButtons[i];
            if (tb == null) { continue; }
            string rid = (i < this._motionRailIds.Length) ? this._motionRailIds[i] : "";
            bool visibleTool = true;
            if (this._motionAnim2dActive) {
                visibleTool = (rid == "select" || rid == "move" || rid == "rotate" || rid == "scale" || rid == "hitbox");
            } else if (isAnim) {
                visibleTool = (rid == "select" || rid == "move" || rid == "rotate" || rid == "scale" || rid == "bone" || rid == "ik" || rid == "points" || rid == "hitbox");
            } else if (!isDesign) {
                visibleTool = (rid == "select" || rid == "bone" || rid == "ik" || rid == "hitbox");
            }
            tb.Visibility = visibleTool ? Visibility.Visible : Visibility.Collapsed;
            bool act = rid == this._motionActiveTool;
            string ic = i < icons.Length ? icons[i] : "cursor";
            this.StyleRestrainedTogglePill(tb, act, true);
            this.SetPureIconButtonContent(tb, ic, act ? "Theme.AccentHover" : "Theme.TextSecondary", 13.0f);
            if (this._motionRailTipKeys != null && i < this._motionRailTipKeys.Length) {
                tb.SetToolTip(this.LocText(this._motionRailTipKeys[i], this._motionRailTipFallbacks[i]));
            }
        }
        this.SyncMotionAndDeckLayout();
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
        var outerRoot = new Grid();
        outerRoot.Name = "MotionHierarchyRoot";

        var root = new Grid();
        root.Name = "AmobHierarchyContent";
        root.SetRowDefinitions("34,30,*");
        this._amobHierContent = root;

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

        this._btnMHierAddBone = this.MakeCompactIconButton("bone", "Add Child Bone / Socket", "Theme.Transparent", "Theme.AccentHover", "");
        this._btnMHierAddBone.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = self._motionAnim2dActive
                ? (self.EncodePayloadPair("extra.kind", "6") + self.EncodePayloadPair("textPayload", "socket"))
                : (self.EncodePayloadPair("extra.kind", "1") + self.EncodePayloadPair("textPayload", "Bone"));
            if (selId >= 0) {
                enc = enc + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(selId));
            }
            self.DispatchCommand("motion_add_node", enc);
        };

        this._btnMHierAddIk = this.MakeCompactIconButton("ik", "Attach IK Constraint", "Theme.Transparent", "Theme.Purple", "");
        this._btnMHierAddIk.Click += (object s, RoutedEventArgs e) => {
            if (self._motionAnim2dActive) {
                self.DispatchCommand("anim2d_add_visual_track", self.EncodePayloadPair("textPayload", "fx_overlay"));
                return;
            }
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

        var a2Nav = this.BuildAnim2dNavigatorHost();
        outerRoot.AddChild(root);
        outerRoot.AddChild(a2Nav);
        this._hierarchyMotionView = outerRoot;
        return outerRoot;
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

    private bool IsMotionVectorHierarchyKind(string kind) {
        return kind == "Shape" || kind == "ImageMesh" || kind == "Text";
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
        var miVis = this.MakeStudioMenuItem(hid ? "eye_off" : "eye", this.LocText("MenuToggleVis", "Toggle Visibility"), "", false, false, hid ? "Theme.Warning" : "Theme.TextSecondary");
        miVis.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_toggle_node_hidden", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
        };
        var miLock = this.MakeStudioMenuItem(lck ? "lock" : "unlock", this.LocText("MenuToggleLock", "Toggle Lock"), "", false, false, lck ? "Theme.Warning" : "Theme.TextSecondary");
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
        if (this._motionAnim2dActive) {
            var miSock = this.MakeStudioMenuItem("gizmo_move", this.LocText("BtnMotionAddSocket", "Add Socket"), "S", false, false, "Theme.Success");
            miSock.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", "6") + self.EncodePayloadPair("textPayload", "socket");
                self.DispatchCommand("motion_add_node", enc);
            };
            rowCm.AddItem(miSock);
        } else {
            rowCm.AddItem(miBone);
            rowCm.AddItem(miVec);
            rowCm.AddItem(miIk);
            for (int i = 0; i < this._mHierIds.Length && i < this._mHierKinds.Length; i += 1) {
                if (this._mHierIds[i] != nodeId || this._mHierKinds[i] != "Shape") { continue; }
                var bindVector = this.MakeStudioMenuItem("bone", this.BpLoc("MenuAutoBindVectorBones", "Auto Bind to Bones", "自动绑定骨骼"), "", false, false, "Theme.AccentHover");
                bindVector.IsEnabled = !lck;
                bindVector.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("motion_vector_auto_bind", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
                };
                var unbindVector = this.MakeStudioMenuItem("unlink", this.BpLoc("MenuUnbindVectorBones", "Remove Bone Binding", "移除骨骼绑定"), "", false, false, "Theme.TextSecondary");
                unbindVector.IsEnabled = !lck;
                unbindVector.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("motion_vector_unbind", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
                };
                rowCm.AddItem(bindVector);
                rowCm.AddItem(unbindVector);
                break;
            }
        }
        rowCm.AddItem(miHit);
        bool maskShape = false;
        for (int i = 0; i < this._mHierIds.Length && i < this._mHierKinds.Length; i += 1) {
            if (this._mHierIds[i] == nodeId) { maskShape = this._mHierKinds[i] == "Shape"; break; }
        }
        if (!this._motionAnim2dActive && !this._motionInteractiveActive && !lck) {
            for (int i = 0; i < this._mHierIds.Length && i < this._mHierKinds.Length; i += 1) {
                if (this._mHierIds[i] == nodeId && this._mHierKinds[i] == "ImageMesh" && this._motionStageMode == "design") {
                    var editMeshPoints = this.MakeStudioMenuItem("cursor", this.LocText("MotionEditImageMeshPoints", "Edit Mesh Points (Alt-drag UV; Ctrl+Alt-click seam)"), "", false, false, "Theme.Info");
                    editMeshPoints.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("motion_select_node", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
                        self.DispatchCommand("motion_set_tool", self.EncodePayloadPair("textPayload", "points"));
                    };
                    rowCm.AddItem(editMeshPoints);
                    var optimizeMesh = this.MakeStudioMenuItem("pen", this.LocText("MotionOptimizeImageMesh", "Optimize Mesh Triangulation"), "", false, false, "Theme.Info");
                    optimizeMesh.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("motion_optimize_image_mesh", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
                    };
                    rowCm.AddItem(optimizeMesh);
                    var unwrapMesh = this.MakeStudioMenuItem("pen", this.LocText("MotionPlanarUnwrapImageMesh", "Planar Unwrap and Pack UVs"), "", false, false, "Theme.Info");
                    unwrapMesh.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("motion_unwrap_image_mesh", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
                    };
                    rowCm.AddItem(unwrapMesh);
                    break;
                }
                if (this._mHierIds[i] == nodeId && this._mHierKinds[i] == "NestedArtboard") {
                    this.AddMotionNestedComponentMenu(rowCm, capId);
                    break;
                }
            }
        }
        if (!this._motionAnim2dActive && maskShape) {
            if (!lck && !this._motionInteractiveActive) {
                this.AddMotionListenerEventMenu(rowCm, capId, 0, "Listener: Hover Enter…", screenX, screenY);
                this.AddMotionListenerEventMenu(rowCm, capId, 1, "Listener: Hover Exit…", screenX, screenY);
                this.AddMotionListenerEventMenu(rowCm, capId, 2, "Listener: Pointer Down", screenX, screenY);
                this.AddMotionListenerEventMenu(rowCm, capId, 3, "Listener: Pointer Up", screenX, screenY);
                this.AddMotionListenerEventMenu(rowCm, capId, 5, "Listener: Click…", screenX, screenY);
                this.AddMotionPaintStackMenu(rowCm, capId, screenX, screenY);
            }
            if (this._motionStageMode == "design") {
                var editPoints = this.MakeStudioMenuItem("cursor", this.LocText("TipMotionToolPoints", "Edit Path Points (A)"), "", false, false, "Theme.Info");
                editPoints.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("motion_select_node", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
                    self.DispatchCommand("motion_set_tool", self.EncodePayloadPair("textPayload", "points"));
                };
                rowCm.AddItem(editPoints);
            }
            var pickMask = this.MakeStudioMenuItem("pen", this.BpLoc("MotionPickMask", "Pick as mask source", "选为蒙版源"), "", false, false, "Theme.Info");
            pickMask.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("motion_pick_mask_source", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
            };
            rowCm.AddItem(pickMask);
            var applyMask = this.MakeStudioMenuItem("check", this.BpLoc("MotionApplyMask", "Apply picked mask", "套用已选蒙版"), "", false, false, "Theme.Info");
            applyMask.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("motion_apply_vector_mask", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
            };
            rowCm.AddItem(applyMask);
            var clearMask = this.MakeStudioMenuItem("close", this.BpLoc("MotionClearMask", "Clear mask", "清除蒙版"), "", false, false, "Theme.TextSecondary");
            clearMask.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("motion_clear_vector_mask", self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)));
            };
            rowCm.AddItem(clearMask);
        }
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

        if (this._motionAnim2dActive) {
            var miSock2d = this.MakeStudioMenuItem("gizmo_move", this.LocText("BtnMotionAddSocket", "Add Socket"), "S", false, false, "Theme.Info");
            miSock2d.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", "6") + self.EncodePayloadPair("textPayload", "socket");
                self.DispatchCommand("motion_add_node", enc);
            };
            cm.AddItem(miSock2d);
            var miOv2d = this.MakeStudioMenuItem("eval", this.LocText("BtnAnim2dAddOverlay", "Add Overlay FX"), "", false, false, "Theme.Purple");
            miOv2d.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("anim2d_add_visual_track", self.EncodePayloadPair("textPayload", "fx_overlay"));
            };
            cm.AddItem(miOv2d);
            cm.AddItem(this.MakeStudioMenuSeparator());
            var miHurt2d = this.MakeStudioMenuItem("collider_2d", this.LocText("BtnAnim2dAddSharedHurtbox", "Add Shared Hurtbox"), "", false, false, "Theme.Success");
            miHurt2d.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("textPayload", "hitbox_hurt")
                           + self.EncodePayloadPair("extra.isDefault", "1")
                           + self.EncodePayloadPair("extra.role", "1");
                self.DispatchCommand("motion_add_collider", enc);
            };
            cm.AddItem(miHurt2d);
            var miHit2d = this.MakeStudioMenuItem("collider_2d", this.LocText("BtnMotionAddHitbox", "Attach Clip Hitbox"), "C", false, false, "Theme.Danger");
            miHit2d.Click += (object s, RoutedEventArgs e) => {
                int selId = self.SelectedMotionHierarchyNodeId();
                string enc = self.EncodePayloadPair("textPayload", "hitbox_collision");
                if (selId >= 0) { enc = enc + self.EncodePayloadPair("extra.boneNodeIndex", EditorMath.IntToStr(selId)); }
                self.DispatchCommand("motion_add_collider", enc);
            };
            cm.AddItem(miHit2d);
            this._motionRigQuickAddMenu = cm;
            if (atMousePoint) {
                cm.Open(this, screenX, screenY);
            } else {
                if (anchor != null) { cm.PlacementTarget = anchor; }
                cm.IsOpen = true;
            }
            return;
        }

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
        if (this._motionStageMode == "design") {
            var miText = this.MakeStudioMenuItem("edit", this.LocText("MenuAddMotionText", "Add Editable Text"), "", false, false, "Theme.Info");
            miText.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_add_text", ""); };
            cm.AddItem(miText);
            var miImageMesh = this.MakeStudioMenuItem("sprite", this.LocText("MenuAddImageMesh", "Add Image Mesh from Project Texture..."), "", false, false, "Theme.Info");
            miImageMesh.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_add_image_mesh", ""); };
            cm.AddItem(miImageMesh);
        }

        var miSlot = this.MakeStudioMenuItem("sprite", this.LocText("MenuAddSpriteSlot", "Add Sprite Slot"), "", false, false, "Theme.Info");
        miSlot.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = self.EncodePayloadPair("extra.kind", "4") + self.EncodePayloadPair("textPayload", "BodySprite");
            if (selId >= 0) { enc = enc + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(selId)); }
            self.DispatchCommand("motion_add_node", enc);
        };
        cm.AddItem(miSlot);

        var miSocket = this.MakeStudioMenuItem("gizmo_move", this.LocText("MenuAddWeaponSocket", "Add Weapon Socket"), "", false, false, "Theme.Success");
        miSocket.Click += (object s, RoutedEventArgs e) => {
            int selId = self.SelectedMotionHierarchyNodeId();
            string enc = self.EncodePayloadPair("extra.kind", "6") + self.EncodePayloadPair("textPayload", "Hand_R");
            if (selId >= 0) { enc = enc + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(selId)); }
            self.DispatchCommand("motion_add_node", enc);
        };
        cm.AddItem(miSocket);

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
            this.SetPureIconButtonContent(
                this._btnMHierAddBone,
                this._motionAnim2dActive ? "gizmo_move" : "bone",
                this._motionAnim2dActive ? "Theme.Success" : "Theme.AccentHover",
                12.0f);
            this._btnMHierAddBone.SetToolTip(this._motionAnim2dActive
                ? this.LocText("BtnMotionAddSocket", "Add 2D Socket")
                : this.LocText("BtnMotionAddBone", "Add Child Bone"));
        }
        if (this._btnMHierAddIk != null) {
            this._btnMHierAddIk.Visibility = Visibility.Visible;
            this.SetPureIconButtonContent(
                this._btnMHierAddIk,
                this._motionAnim2dActive ? "eval" : "ik",
                "Theme.Purple",
                12.0f);
            this._btnMHierAddIk.SetToolTip(this._motionAnim2dActive
                ? this.LocText("BtnAnim2dAddOverlay", "Add Overlay FX")
                : this.LocText("BtnMotionAddIk", "Attach IK Constraint"));
        }
        if (this._btnMHierAddHitbox != null) {
            this.SetPureIconButtonContent(this._btnMHierAddHitbox, "collider_2d", "Theme.Warning", 12.0f);
        }
        if (this._btnMHierDelete != null) {
            this.SetPureIconButtonContent(this._btnMHierDelete, "trash", "Theme.Danger", 12.0f);
            this._btnMHierDelete.SetToolTip(this.LocText("BtnDel", "Delete Selected Rig Node (Del)"));
        }
        if (this._motionHierSearchBox != null) {
            this._motionHierSearchBox.PlaceholderText = this._motionAnim2dActive
                ? this.LocText("Anim2dHierFilterPlaceholder", "Filter sprites, sockets, hitboxes...")
                : this.LocText("MotHierFilterPlaceholder", "Filter bones, vectors, hitboxes...");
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
        this.RebuildMotionNodeRenameTree();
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
            for (int i = 0; i < this._a2PartIdx.Length && i < this._a2PartNames.Length; i += 1) {
                if (this._a2PartIdx[i] == nid) {
                    this._a2PartNames[i] = nextName;
                    break;
                }
            }
            string enc = this.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(nid))
                + this.EncodePayloadPair("textPayload", nextName)
                + this.EncodePayloadPair("extra.name", nextName);
            this.DispatchCommand("motion_rename_node", enc);
        }
        this.RebuildMotionNodeRenameTree();
    }

    public void CancelMotionNodeRename() {
        this._renamingMotionNodeId = -999999;
        this._motionNodeRenameBox = null;
        this._motionRenameCommitSent = false;
        this.RebuildMotionNodeRenameTree();
    }

    internal void RebuildMotionNodeRenameTree() {
        if (this._motionAnim2dActive && this._activeStageDocKind == "motion") {
            this.RebuildAnim2dNavigatorUi();
        } else {
            this.RebuildMotionHierarchyTree();
        }
    }

    internal TextBox BuildMotionNodeRenameBox(int nodeId, string name) {
        var self = this;
        var box = new TextBox();
        this.StyleStudioTextBox(box);
        box.Text = name;
        box.MinWidth = 56.0f;
        box.HorizontalAlignment = HorizontalAlignment.Stretch;
        box.Height = 20.0f;
        box.FontSize = 11.5f;
        box.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        box.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Enter) {
                self.CommitMotionNodeRename();
                e.Handled = true;
            } else if (e.Key == KeyCode.Escape) {
                self.CancelMotionNodeRename();
                e.Handled = true;
            }
        };
        box.LostFocus += (object s, RoutedEventArgs e) => {
            if (self._renamingMotionNodeId == nodeId && !self._motionRenameCommitSent) {
                self.CommitMotionNodeRename();
            }
        };
        this._motionNodeRenameBox = box;
        return box;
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
        this.RefreshAnim2dDrawerChrome();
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
                    (this.IsMotionVectorHierarchyKind(this._mHierKinds[i]) && "vector".Contains(q)) ||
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
            else if (kd == "Sprite" || kd == "Slot") { iconName = "sprite"; iconTok = "Theme.Info"; }
            else if (kd == "ClipState") { iconName = "play"; iconTok = sel ? "Theme.Accent" : "Theme.AccentHover"; }
            else if (kd == "Socket") { iconName = "connect"; iconTok = "Theme.Info"; }
            else if (kd == "SocketInherited") { iconName = "connect"; iconTok = "Theme.TextMuted"; }
            else if (kd == "OverlayFX") { iconName = "eval"; iconTok = "Theme.Purple"; }
            else if (kd == "Material") { iconName = "material"; iconTok = "Theme.Info"; }
            else if (kd == "Script") { iconName = "script"; iconTok = "Theme.BadgeScript"; }
            else if (kd == "Bone") { iconName = "bone"; iconTok = "Theme.AccentHover"; }
            else if (this.IsMotionVectorHierarchyKind(kd)) { iconName = "pen"; iconTok = "Theme.Info"; }
            else if (kd == "Hurtbox" || kd == "HurtboxInherited") { iconName = "collider_2d"; iconTok = "Theme.Danger"; }
            else if (kd == "Trigger" || kd == "TriggerInherited") { iconName = "collider_2d"; iconTok = "Theme.Warning"; }
            else if (nid < 0 || kd == "Hitbox" || kd == "HitboxInherited") { iconName = "collider_2d"; iconTok = "Theme.Success"; }

            Path nodeIc = this.MakeVectorIcon(iconName, 12.0f, sel ? "Theme.TextPrimary" : iconTok);
            UIElement.SetGridColumn(nodeIc, 0);
            leftRow.AddChild(nodeIc);

            TextBlock rowLbl = null;
            if (nid >= 0 && nid < 10000 && this._renamingMotionNodeId == nid) {
                var renBox = this.BuildMotionNodeRenameBox(capId, nm);
                UIElement.SetGridColumn(renBox, 1);
                leftRow.AddChild(renBox);
            } else {
                var lbl = new TextBlock(nm);
                rowLbl = lbl;
                lbl.FontSize = 11.5f;
                lbl.FontWeight = (sel || kd == "Artboard" || kd == "ClipState") ? "SemiBold" : "Normal";
                lbl.TextTrimming = TextTrimming.CharacterEllipsis;
                lbl.VerticalAlignment = VerticalAlignment.Center;
                bool isInherited = kd.EndsWith("Inherited");
                this.BindThemeForeground(lbl, sel ? "Theme.TextPrimary" : (hid ? "Theme.TextMuted" : (lck ? "Theme.Warning" : (isInherited ? "Theme.TextSecondary" : "Theme.TextPrimary"))));
                UIElement.SetGridColumn(lbl, 1);
                leftRow.AddChild(lbl);
            }

            if (hasIk) {
                UIElement ikPill = this.MakeMotionBadgePill(this.LocText("BadgeIK", "IK"), "Theme.Purple");
                UIElement.SetGridColumn(ikPill, 2);
                leftRow.AddChild(ikPill);
            }
            if ((hasCol && kd != "ClipState" && kd != "Sprite" && kd != "Socket" && kd != "SocketInherited") || (nid < 0 && kd != "Material" && kd != "Script")) {
                string cleanBadge = kd.Replace("Inherited", "");
                string pillTok = (cleanBadge == "Hurtbox") ? "Theme.Danger" : ((cleanBadge == "Hitbox") ? "Theme.Success" : "Theme.Warning");
                UIElement colPill = this.MakeMotionBadgePill(cleanBadge, pillTok);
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

            bool showVisLock = (nid >= 0 && nid < 10000) || (nid >= 20000);
            if (showVisLock) {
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
                    if (!(self._mHierLocked.ContainsKey(capId) && self._mHierLocked[capId]) && capId > 0 && capId < 10000) {
                        self._mHierDragCandId = capId;
                        self._mHierDragStartX = e.X;
                        self._mHierDragStartY = e.Y;
                        self._mHierDragActive = false;
                    }
                    if (self.SelectedMotionHierarchyNodeId() != capId || capId >= 10000) {
                        self.SelectMotionHierarchyNodeVisualOnly(capId);
                        string enc = self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("floatVal", self.FloatToStr((float)capId));
                        self.DispatchCommand("motion_select_node", enc);
                    }
                } else if (capId <= -1000) {
                    string enc = self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(capId));
                    self.DispatchCommand("motion_select_node", enc);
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

        // XAML takes the full deck width; its navigator lives with Outline.
        this._animXamlHost = new Grid();
        this._animXamlHost.Visibility = Visibility.Collapsed;
        if (this.PaneRootXamlStoryboard != null) {
            this.PaneRootXamlStoryboard.Visibility = Visibility.Visible;
            this._animXamlHost.AddChild(this.PaneRootXamlStoryboard);
        }

        // Active Motion / Sequencer 3-column split grid
        this._animTimelineActiveGrid = new Grid();
        this._animTimelineActiveGrid.SetColumnDefinitions("240,4,*,4,224");
        this._animTimelineActiveGrid.Visibility = Visibility.Collapsed;

        // Col 0: Adaptive Left Pane (Motion State Machine Graph)
        this._animLeftHost = new Border();
        this._animLeftHost.ClipToBounds = true;
        this._animLeftHost.BorderThickness = new Thickness(0.0f, 0.0f, 1.0f, 0.0f);
        this.BindThemeBackground(this._animLeftHost, "Theme.BgPanel");
        this.BindThemeBorder(this._animLeftHost, "Theme.Border");
        UIElement.SetGridColumn(this._animLeftHost, 0);

        this._animSmHost = this.BuildMotionSmPanel();
        this._animLeftHost.Child = this._animSmHost;

        this._animLeftSplit = this.MakeAnimColumnSplitter(this._animTimelineActiveGrid, 0, 180.0f, 480.0f);
        UIElement.SetGridColumn(this._animLeftSplit, 1);

        // Col 2: Center Shared Timeline
        var centerPane = this.BuildSharedTimelineCenterPane();
        UIElement.SetGridColumn(centerPane, 2);

        this._animRightSplit = this.MakeAnimColumnSplitter(this._animTimelineActiveGrid, 4, 180.0f, 420.0f);
        UIElement.SetGridColumn(this._animRightSplit, 3);

        // Col 4: Right Interactive Easing Curve + Spring Physics
        this._animRightHost = this.BuildEasingAndSpringRightPane();
        UIElement.SetGridColumn(this._animRightHost, 4);

        this._animTimelineActiveGrid.AddChild(this._animLeftHost);
        this._animTimelineActiveGrid.AddChild(this._animLeftSplit);
        this._animTimelineActiveGrid.AddChild(centerPane);
        this._animTimelineActiveGrid.AddChild(this._animRightSplit);
        this._animTimelineActiveGrid.AddChild(this._animRightHost);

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
            if (targetGrid == self._animTimelineActiveGrid) {
                if (targetCol == 0) {
                    self._animLeftW = Math.Clampf(self._animLeftW + e.HorizontalChange, minW, maxW);
                } else {
                    self._animRightW = Math.Clampf(self._animRightW - e.HorizontalChange, minW, maxW);
                }
                bool showL = (self._activeStageDocKind == "motion") && !self._motionAnim2dActive && (self._motionStageMode == "design");
                bool showR = (self._activeStageDocKind == "seq") || (self._activeStageDocKind == "scene" && self._animHasSceneSeq);
                string lPart = showL ? (EditorMath.IntToStr(EditorMath.RoundToInt(self._animLeftW)) + ",4,") : "0,0,";
                string rPart = showR ? (",4," + EditorMath.IntToStr(EditorMath.RoundToInt(self._animRightW))) : ",0,0";
                targetGrid.SetColumnDefinitions(lPart + "*" + rPart);
            }
        };
        return sp;
    }

    private void ConfigureAnimTimelineIcon(Button button, string icon, string tooltip) {
        button.Width = 24.0f;
        button.Height = 22.0f;
        this.SetPureIconButtonContent(button, icon, "Theme.TextSecondary", 12.0f);
        button.SetToolTip(tooltip);
    }

    private Grid BuildSharedTimelineCenterPane() {
        var self = this;
        var outer = new Grid();
        outer.SetRowDefinitions("Auto,*");

        var tabBar = this.BuildAnim2dBottomTabBar();

        var g = new Grid();
        g.SetRowDefinitions("Auto,*");
        UIElement.SetGridRow(g, 1);
        this._animTimelineFramePanel = g;

        var tbar = new Border();
        this._animTimelineToolbarBorder = tbar;
        tbar.Height = 32.0f;
        tbar.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        tbar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(tbar, "Theme.BgHeader");
        this.BindThemeBorder(tbar, "Theme.Border");
        UIElement.SetGridRow(tbar, 0);

        var tScroll = new ScrollViewer();
        tScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
        tScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;

        var tRow = new Grid();
        tRow.SetColumnDefinitions("Auto,*,Auto");

        var leftControls = new StackPanel();
        leftControls.Orientation = Orientation.Horizontal;
        leftControls.Spacing = 0.0f;
        leftControls.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(leftControls, 0);

        this._btnAnimRec = new Button();
        this._btnAnimRec.Height = 22.0f;
        this._btnAnimRec.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._btnAnimRec.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this.RefreshAnimRecordButton();
        this._btnAnimRec.Click += (object s, RoutedEventArgs e) => {
            if (self._animTimelineMode == "motion" || self._animTimelineMode == "seq") {
                self.DispatchCommand("seq_toggle_autokey", "");
            }
        };

        this._btnAnim2dStepStart = new Button();
        this._btnAnim2dStepStart.Width = 22.0f;
        this._btnAnim2dStepStart.Height = 22.0f;
        this._btnAnim2dStepStart.Padding = new Thickness(0.0f);
        this._btnAnim2dStepStart.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this._btnAnim2dStepStart.Visibility = Visibility.Collapsed;
        this._btnAnim2dStepStart.FontSize = 10.5f;
        this._btnAnim2dStepStart.SetContent("|<");
        this._btnAnim2dStepStart.SetToolTip(this.BpLoc("TipAnimJumpStart", "Jump to Clip / Segment Start", "跳到开头"));
        this._btnAnim2dStepStart.Click += (object s, RoutedEventArgs e) => {
            float t0 = (self._a2MarkerPlayName.Length > 0 && self._a2MarkerPlayEnd > self._a2MarkerPlayStart) ? self._a2MarkerPlayStart : 0.0f;
            self.DispatchCommand("motion_scrub", self.EncodePayloadPair("extra.timeSec", self.FloatToStr(t0)));
        };

        this._btnAnim2dPrevFrame = new Button();
        this._btnAnim2dPrevFrame.Width = 22.0f;
        this._btnAnim2dPrevFrame.Height = 22.0f;
        this._btnAnim2dPrevFrame.Padding = new Thickness(0.0f);
        this._btnAnim2dPrevFrame.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this._btnAnim2dPrevFrame.Visibility = Visibility.Collapsed;
        this._btnAnim2dPrevFrame.FontSize = 11.0f;
        this._btnAnim2dPrevFrame.SetContent("<");
        this._btnAnim2dPrevFrame.SetToolTip(this.BpLoc("TipAnimPrevFrame", "Previous Frame", "上一帧"));
        this._btnAnim2dPrevFrame.Click += (object s, RoutedEventArgs e) => {
            float fps = (self._animClipFps > 0.5f) ? self._animClipFps : 12.0f;
            float nextT = Math.Maxf(0.0f, self._animCurTime - (1.0f / fps));
            self.DispatchCommand("motion_scrub", self.EncodePayloadPair("extra.timeSec", self.FloatToStr(nextT)));
        };

        this._btnAnimPlay = new Button();
        this._btnAnimPlay.Width = 24.0f;
        this._btnAnimPlay.Height = 22.0f;
        this._btnAnimPlay.Padding = new Thickness(0.0f);
        this._btnAnimPlay.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this.SetPureIconButtonContent(this._btnAnimPlay, "play", "Theme.TextSecondary", 11.5f);
        this._btnAnimPlay.SetToolTip(this.BpLoc("TipAnimTimelinePlayPause", "Play / Pause Animation", "播放 / 暂停动画"));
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
        this._btnAnimStop.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this.SetPureIconButtonContent(this._btnAnimStop, "stop", "Theme.TextSecondary", 11.0f);
        this._btnAnimStop.SetToolTip(this.BpLoc("TipAnimTimelineStop", "Stop Animation", "停止动画"));
        this._btnAnimStop.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand(self._animTimelineMode == "motion" ? "motion_stop" : "seq_stop", "");
        };

        this._btnAnim2dStepEnd = new Button();
        this._btnAnim2dStepEnd.Width = 22.0f;
        this._btnAnim2dStepEnd.Height = 22.0f;
        this._btnAnim2dStepEnd.Padding = new Thickness(0.0f);
        this._btnAnim2dStepEnd.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this._btnAnim2dStepEnd.Visibility = Visibility.Collapsed;
        this._btnAnim2dStepEnd.FontSize = 10.5f;
        this._btnAnim2dStepEnd.SetContent(">|");
        this._btnAnim2dStepEnd.SetToolTip(this.BpLoc("TipAnimJumpEnd", "Jump to Clip / Segment End", "跳到末尾"));
        this._btnAnim2dStepEnd.Click += (object s, RoutedEventArgs e) => {
            float t1 = (self._a2MarkerPlayName.Length > 0 && self._a2MarkerPlayEnd > self._a2MarkerPlayStart) ? self._a2MarkerPlayEnd : Math.Maxf(0.0f, self._animDuration - 0.001f);
            self.DispatchCommand("motion_scrub", self.EncodePayloadPair("extra.timeSec", self.FloatToStr(t1)));
        };

        this._animTimeReadout = new TextBlock();
        this._animTimeReadout.FontSize = 11.5f;
        this._animTimeReadout.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this._animTimeReadout.VerticalAlignment = VerticalAlignment.Center;
        this._animTimeReadout.Margin = new Thickness(2.0f, 0.0f, 3.0f, 0.0f);
        this._animTimeReadout.Text = "0.00s / 1.00s";
        this.BindThemeForeground(this._animTimeReadout, "Theme.TextSecondary");

        this._btnAnim2dLoop = new Button();
        this._btnAnim2dLoop.Height = 22.0f;
        this._btnAnim2dLoop.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnAnim2dLoop.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this._btnAnim2dLoop.Visibility = Visibility.Collapsed;
        this._btnAnim2dLoop.SetContent("⟳ Loop");
        this._btnAnim2dLoop.SetToolTip(this.BpLoc("TipAnimLoopMode", "Cycle Loop Mode (Once / Loop / PingPong)", "切换循环模式"));
        this._btnAnim2dLoop.Click += (object s, RoutedEventArgs e) => {
            int nextLoop = (self._a2PlaybackLoop + 1) % 3;
            self.DispatchCommand("anim2d_set_clip_playback", self.EncodePayloadPair("extra.loopMode", EditorMath.IntToStr(nextLoop)));
        };

        this._btnAnim2dSpeed = new Button();
        this._btnAnim2dSpeed.Height = 22.0f;
        this._btnAnim2dSpeed.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnAnim2dSpeed.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this._btnAnim2dSpeed.Visibility = Visibility.Collapsed;
        this._btnAnim2dSpeed.SetContent("Speed: 1.0x");
        this._btnAnim2dSpeed.SetToolTip(this.BpLoc("TipAnimPlaybackSpeed", "Cycle Playback Speed", "切换播放倍速"));
        this._btnAnim2dSpeed.Click += (object s, RoutedEventArgs e) => {
            float cur = self._a2PlaybackSpeed;
            float nxt = 1.0f;
            if (cur < 0.4f) { nxt = 0.5f; }
            else if (cur < 0.9f) { nxt = 1.0f; }
            else if (cur < 1.4f) { nxt = 1.5f; }
            else if (cur < 1.9f) { nxt = 2.0f; }
            else { nxt = 0.25f; }
            self.DispatchCommand("anim2d_set_clip_playback", self.EncodePayloadPair("extra.speed", self.FloatToStr(nxt)));
        };

        this._btnAnimAddTrack = new Button();
        this._btnAnimAddTrack.Height = 22.0f;
        this._btnAnimAddTrack.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this._btnAnimAddTrack.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this.ConfigureAnimTimelineIcon(this._btnAnimAddTrack, "seq_add",
            this.BpLoc("TipAnimAddTrack", "Add Animation Track", "添加动画轨道"));
        this._btnAnimAddTrack.Click += (object s, RoutedEventArgs e) => {
            if (self._animTimelineMode == "motion" && self._motionAnim2dActive) {
                self.OpenAnim2dAddTrackMenu(self._btnAnimAddTrack);
            } else if (self._animTimelineMode == "seq" && self._activeStageDocKind == "seq") {
                self.DispatchCommand("seq_choose_track_for_entity", "");
            } else if (self._animTimelineMode == "seq" || self._animTimelineMode == "motion") {
                self.DispatchCommand("seq_add_track", "");
            }
        };

        this._btnAnimAddKey = new Button();
        this._btnAnimAddKey.Height = 22.0f;
        this._btnAnimAddKey.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this._btnAnimAddKey.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this.ConfigureAnimTimelineIcon(this._btnAnimAddKey, "keyframe_add",
            this.BpLoc("TipAnimAddKey", "Add Keyframe at Playhead", "在播放头位置添加关键帧"));
        this._btnAnimAddKey.Click += (object s, RoutedEventArgs e) => {
            if (self._animTimelineMode == "motion" && self._motionAnim2dActive) {
                string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                           + self.EncodePayloadPair("extra.interp", EditorMath.IntToStr(self._a2DefaultKfInterp));
                self.DispatchCommand("anim2d_add_track_keyframe", enc);
                return;
            }
            if (self._animTimelineMode == "motion" && !self._motionAnim2dActive && self._motionStageMode != "animate") {
                self._animCurveView = true;
                self.SyncMotionAndDeckLayout();
            }
            if (self._animTimelineMode == "seq") {
                self.DispatchCommand("seq_add_key", self.EncodePayloadPair("extra.useActiveTrack", "1"));
            } else {
                self.DispatchCommand("seq_add_key", "");
            }
        };

        this._btnAnimDelKey = new Button();
        this._btnAnimDelKey.Height = 22.0f;
        this._btnAnimDelKey.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this._btnAnimDelKey.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this.ConfigureAnimTimelineIcon(this._btnAnimDelKey, "keyframe_del",
            this.BpLoc("TipAnimDeleteKey", "Delete Selected Keyframe", "删除选中的关键帧"));
        this._btnAnimDelKey.Click += (object s, RoutedEventArgs e) => {
            if (self._animTimelineMode == "motion" && self._motionAnim2dActive) {
                for (int i = 0; i < self._a2KfSel.Length; i += 1) {
                    if (self._a2KfSel[i]) {
                        string encKf = self.EncodePayloadPair("extra.kind", self._a2KfKind[i])
                                     + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(self._a2KfRowIdx[i]))
                                     + self.EncodePayloadPair("extra.isDefault", self._a2KfIsDef[i] ? "1" : "0")
                                     + self.EncodePayloadPair("extra.kfIndex", EditorMath.IntToStr(self._a2KfLocalIdx[i]));
                        self.DispatchCommand("anim2d_remove_track_keyframe", encKf);
                        return;
                    }
                }
            }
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
                if (enc.Length == 0 && self._animTimelineMode == "motion" && self._motionAnim2dActive) {
                    int selFi = self.SelectedAnim2dFrameIndex();
                    if (selFi >= 0) {
                        enc = self.EncodePayloadPair("extra.keys", "0:" + EditorMath.IntToStr(selFi));
                    }
                }
                self.DispatchCommand("seq_delete_keys", enc);
            }
        };

        this._btnAnim2dInterp = new Button();
        this._btnAnim2dInterp.Height = 22.0f;
        this._btnAnim2dInterp.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnAnim2dInterp.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this._btnAnim2dInterp.Visibility = Visibility.Collapsed;
        this._btnAnim2dInterp.SetContent("Linear ▾");
        this._btnAnim2dInterp.SetToolTip(this.BpLoc("TipAnimKfInterp", "Toggle Keyframe Interpolation (Linear / Step)", "切换关键帧插值模式（线性 / 突变）"));
        this._btnAnim2dInterp.Click += (object s, RoutedEventArgs e) => {
            int nextInterp = (self._a2DefaultKfInterp == 0) ? 1 : 0;
            self._a2DefaultKfInterp = nextInterp;
            for (int i = 0; i < self._a2KfSel.Length; i += 1) {
                if (self._a2KfSel[i]) {
                    string encKf = self.EncodePayloadPair("extra.kind", self._a2KfKind[i])
                                 + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(self._a2KfRowIdx[i]))
                                 + self.EncodePayloadPair("extra.isDefault", self._a2KfIsDef[i] ? "1" : "0")
                                 + self.EncodePayloadPair("extra.kfIndex", EditorMath.IntToStr(self._a2KfLocalIdx[i]))
                                 + self.EncodePayloadPair("extra.interp", EditorMath.IntToStr(nextInterp));
                    self.DispatchCommand("anim2d_patch_track_keyframe", encKf);
                    break;
                }
            }
            self.RefreshAnimTimelineChrome();
        };

        this._btnAnim2dMarkerPlay = new Button();
        this._btnAnim2dMarkerPlay.Height = 22.0f;
        this._btnAnim2dMarkerPlay.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnAnim2dMarkerPlay.Margin = new Thickness(0.0f, 0.0f, 2.0f, 0.0f);
        this._btnAnim2dMarkerPlay.Visibility = Visibility.Collapsed;
        this._btnAnim2dMarkerPlay.SetToolTip(this.BpLoc("TipAnimMarkerSegStop", "Playing Marker Segment (Click to Stop Segment Loop)", "正在播放标记区间（点击恢复全片播放）"));
        this._btnAnim2dMarkerPlay.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_clear_marker_play", "");
        };

        this._btnAnim2dDurMinus = new Button();
        this._btnAnim2dDurMinus.Height = 22.0f;
        this._btnAnim2dDurMinus.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this._btnAnim2dDurMinus.Visibility = Visibility.Collapsed;
        this._btnAnim2dDurMinus.SetContent("-1f");
        this._btnAnim2dDurMinus.SetToolTip(this.LocText("TipAnim2dDurMinus", "Decrease Selected Frame Duration"));
        this._btnAnim2dDurMinus.Click += (object s, RoutedEventArgs e) => {
            int fi = self.SelectedAnim2dFrameIndex();
            if (fi >= 0) {
                float step = 1.0f / (self._animClipFps > 0.5f ? self._animClipFps : 12.0f);
                float nextD = Math.Maxf(0.02f, self.SelectedAnim2dFrameDuration() - step);
                string enc = self.EncodePayloadPair("extra.frameIndex", EditorMath.IntToStr(fi))
                    + self.EncodePayloadPair("extra.duration", self.FloatToStr(nextD));
                self.DispatchCommand("anim2d_set_frame_dur", enc);
            }
        };

        this._btnAnim2dDurPlus = new Button();
        this._btnAnim2dDurPlus.Height = 22.0f;
        this._btnAnim2dDurPlus.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this._btnAnim2dDurPlus.Visibility = Visibility.Collapsed;
        this._btnAnim2dDurPlus.SetContent("+1f");
        this._btnAnim2dDurPlus.SetToolTip(this.LocText("TipAnim2dDurPlus", "Increase Selected Frame Duration"));
        this._btnAnim2dDurPlus.Click += (object s, RoutedEventArgs e) => {
            int fi = self.SelectedAnim2dFrameIndex();
            if (fi >= 0) {
                float step = 1.0f / (self._animClipFps > 0.5f ? self._animClipFps : 12.0f);
                float nextD = Math.Minf(5.0f, self.SelectedAnim2dFrameDuration() + step);
                string enc = self.EncodePayloadPair("extra.frameIndex", EditorMath.IntToStr(fi))
                    + self.EncodePayloadPair("extra.duration", self.FloatToStr(nextD));
                self.DispatchCommand("anim2d_set_frame_dur", enc);
            }
        };

        this._btnAnimAddEvent = new Button();
        this._btnAnimAddEvent.Height = 22.0f;
        this._btnAnimAddEvent.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
        this.ConfigureAnimTimelineIcon(this._btnAnimAddEvent, "event_flag",
            this.BpLoc("TipAnimAddEvent", "Add Animation Event at Playhead", "在播放头位置添加动画事件"));
        this._btnAnimAddEvent.Click += (object s, RoutedEventArgs e) => {
            if (self._animTimelineMode == "motion") {
                string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                    + self.EncodePayloadPair("textPayload", "OnAnimEvent");
                self.DispatchCommand("motion_add_event", enc);
            }
        };

        this._a2TimelineCycleLabel = new TextBlock("Animation · Single Cycle");
        this._a2TimelineCycleLabel.FontSize = 11.5f;
        this._a2TimelineCycleLabel.FontWeight = "SemiBold";
        this._a2TimelineCycleLabel.VerticalAlignment = VerticalAlignment.Center;
        this._a2TimelineCycleLabel.Margin = new Thickness(2.0f, 0.0f, 8.0f, 0.0f);
        this._a2TimelineCycleLabel.Visibility = Visibility.Collapsed;
        this.BindThemeForeground(this._a2TimelineCycleLabel, "Theme.TextPrimary");

        this._btnAnimDopeCurve = this.MakeTinyButton("Keyframes", "Show animations on a timeline", "Theme.BgInput", "Theme.TextPrimary", "");
        this._btnAnimDopeCurve.Name = "MotionKeyframesTab";
        this._btnAnimDopeCurve.Click += (object s, RoutedEventArgs e) => { self.HostSetAnimCurveView(false); };
        this._btnAnimValueCurves = this.MakeTinyButton("Value Curves", "Edit property values over time (F-curves)", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnAnimValueCurves.Name = "MotionValueCurvesTab";
        this._btnAnimValueCurves.Click += (object s, RoutedEventArgs e) => { self.HostSetAnimCurveView(true); };
        this._btnMotionKeyEasing = this.MakeTinyButton("Easing", "Edit key interpolation and spring settings separately from property curves", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnMotionKeyEasing.Name = "MotionEasingTool";
        this._btnMotionKeyEasing.Click += (object s, RoutedEventArgs e) => {
            if (self._motionKeyEasingPopup == null || !self._motionEasingDetached) { return; }
            self._motionKeyEasingPopup.IsOpen = !self._motionKeyEasingPopup.IsOpen;
        };
        this._motionKeyEasingPopup = new Popup();
        this._motionKeyEasingPopup.PlacementTarget = this._btnMotionKeyEasing;
        this._motionKeyEasingPopup.Placement = "Top";
        this._motionKeyEasingPopup.StaysOpen = false;

        leftControls.AddChild(this._btnAnimDopeCurve);
        leftControls.AddChild(this._btnAnimValueCurves);
        leftControls.AddChild(this._btnMotionKeyEasing);
        leftControls.AddChild(this._a2TimelineCycleLabel);
        leftControls.AddChild(this._btnAnimRec);
        leftControls.AddChild(this._btnAnim2dStepStart);
        leftControls.AddChild(this._btnAnim2dPrevFrame);
        leftControls.AddChild(this._btnAnimPlay);
        leftControls.AddChild(this._btnAnimStop);
        leftControls.AddChild(this._btnAnim2dStepEnd);
        leftControls.AddChild(this._animTimeReadout);
        leftControls.AddChild(this._btnAnim2dLoop);
        leftControls.AddChild(this._btnAnim2dSpeed);
        leftControls.AddChild(this._btnAnimAddTrack);
        leftControls.AddChild(this._btnAnimAddKey);
        leftControls.AddChild(this._btnAnimDelKey);
        leftControls.AddChild(this._btnAnim2dInterp);
        leftControls.AddChild(this._btnAnim2dMarkerPlay);
        leftControls.AddChild(this._btnAnim2dDurMinus);
        leftControls.AddChild(this._btnAnim2dDurPlus);
        leftControls.AddChild(this._btnAnimAddEvent);

        var rightControls = new StackPanel();
        rightControls.Orientation = Orientation.Horizontal;
        rightControls.Spacing = 4.0f;
        rightControls.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightControls, 2);

        this._btnAnimAddClip = new Button();
        this._btnAnimAddClip.Height = 22.0f;
        this._btnAnimAddClip.Padding = new Thickness(5.5f, 0.0f, 5.5f, 0.0f);
        this.ConfigureAnimTimelineIcon(this._btnAnimAddClip, "anim_clip",
            this.BpLoc("TipAnimAddClip", "Add Animation Clip", "添加动画片段"));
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

        var unitRow = new StackPanel();
        this._btnAnimUnitFrames = new Button();
        this._btnAnimUnitFrames.Height = 20.0f;
        this._btnAnimUnitFrames.Padding = new Thickness(5.5f, 0.0f, 5.5f, 0.0f);
        this._btnAnimUnitFrames.FontSize = 11.0f;
        this._btnAnimUnitFrames.SetContent(this.LocText("TimelineUnitFrames", "Frames"));
        this._btnAnimUnitFrames.SetToolTip("Display timeline ruler and playhead in clip FPS integer frames");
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

        var zoomRow = new StackPanel();
        zoomRow.Orientation = Orientation.Horizontal;
        this._btnAnimZoomOut = new Button();
        this._btnAnimZoomOut.Width = 20.0f;
        this._btnAnimZoomOut.Height = 20.0f;
        this._btnAnimZoomOut.Padding = new Thickness(0.0f);
        this._btnAnimZoomOut.FontSize = 12.0f;
        this._btnAnimZoomOut.SetContent("−");
        this._btnAnimZoomOut.SetToolTip(this.BpLoc("TipTimelineZoomOut", "Zoom Out Timeline", "缩小时间线"));
        this.StyleRestrainedTogglePill(this._btnAnimZoomOut, false, true);
        this._btnAnimZoomOut.Click += (object s, RoutedEventArgs e) => {
            self.ZoomAnimTimelineByFactor(1.25f);
        };

        this._btnAnimZoomFit = new Button();
        this._btnAnimZoomFit.Height = 20.0f;
        this._btnAnimZoomFit.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        this._btnAnimZoomFit.FontSize = 10.5f;
        this._btnAnimZoomFit.SetContent("100%");
        this._btnAnimZoomFit.SetToolTip(this.BpLoc("TipTimelineZoomFit", "Reset Timeline Zoom to Fit Clip", "重置时间线缩放到完整动作"));
        this.StyleRestrainedTogglePill(this._btnAnimZoomFit, false, true);
        this._btnAnimZoomFit.Click += (object s, RoutedEventArgs e) => {
            self.ResetAnimTimelineZoom();
        };

        this._btnAnimZoomIn = new Button();
        this._btnAnimZoomIn.Width = 20.0f;
        this._btnAnimZoomIn.Height = 20.0f;
        this._btnAnimZoomIn.Padding = new Thickness(0.0f);
        this._btnAnimZoomIn.FontSize = 12.0f;
        this._btnAnimZoomIn.SetContent("+");
        this._btnAnimZoomIn.SetToolTip(this.BpLoc("TipTimelineZoomIn", "Zoom In Timeline", "放大时间线"));
        this.StyleRestrainedTogglePill(this._btnAnimZoomIn, false, true);
        this._btnAnimZoomIn.Click += (object s, RoutedEventArgs e) => {
            self.ZoomAnimTimelineByFactor(0.8f);
        };
        zoomRow.AddChild(this._btnAnimZoomOut);
        zoomRow.AddChild(this._btnAnimZoomFit);
        zoomRow.AddChild(this._btnAnimZoomIn);
        Border zoomWell = this.MakeSegmentedCapsuleHost(zoomRow);
        this._animZoomWell = zoomWell;

        this._btnAnim2dZoomFitIcon = new Button();
        this._btnAnim2dZoomFitIcon.Width = 22.0f;
        this._btnAnim2dZoomFitIcon.Height = 20.0f;
        this._btnAnim2dZoomFitIcon.Padding = new Thickness(0.0f);
        this._btnAnim2dZoomFitIcon.FontSize = 11.0f;
        this._btnAnim2dZoomFitIcon.SetContent("⊡");
        this._btnAnim2dZoomFitIcon.SetToolTip(this.BpLoc("TipTimelineZoomFit", "Reset Timeline Zoom to Fit Clip", "重置时间线缩放到完整动作"));
        this.StyleRestrainedTogglePill(this._btnAnim2dZoomFitIcon, false, true);
        this._btnAnim2dZoomFitIcon.Click += (object s, RoutedEventArgs e) => {
            self.ResetAnimTimelineZoom();
        };

        this._btnA2BarCopyTrack = new Button();
        this._btnA2BarCopyTrack.Height = 22.0f;
        this._btnA2BarCopyTrack.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnA2BarCopyTrack.CornerRadius = new CornerRadius(4.0f);
        this._btnA2BarCopyTrack.Visibility = Visibility.Collapsed;
        this.StyleFlatButton(this._btnA2BarCopyTrack);
        this.SetIconChipContent(this._btnA2BarCopyTrack, "copy", this.BpLoc("BtnCopyTrack", "Copy Track", "复制轨道"), "Theme.TextSecondary", "Theme.TextPrimary", 11.0f);
        this._btnA2BarCopyTrack.SetToolTip(this.BpLoc("TipCopyTrack", "Copy Selected Track for Cross-Clip Paste", "复制当前选中的轨道以便跨动画粘贴"));
        this._btnA2BarCopyTrack.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_copy_track", "");
        };

        this._btnA2BarPasteTrack = new Button();
        this._btnA2BarPasteTrack.Height = 22.0f;
        this._btnA2BarPasteTrack.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnA2BarPasteTrack.CornerRadius = new CornerRadius(4.0f);
        this._btnA2BarPasteTrack.Visibility = Visibility.Collapsed;
        this.StyleFlatButton(this._btnA2BarPasteTrack);
        this.SetIconChipContent(this._btnA2BarPasteTrack, "paste", this.BpLoc("BtnPasteTrackShort", "Paste", "粘贴"), "Theme.TextMuted", "Theme.TextSecondary", 11.0f);
        this._btnA2BarPasteTrack.SetToolTip(this.BpLoc("TipPasteTrack", "Paste Copied Track into Current Animation", "粘贴已复制的轨道到当前动画"));
        this._btnA2BarPasteTrack.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_paste_track", "");
        };

        this._btnA2BarAddKey = new Button();
        this._btnA2BarAddKey.Height = 22.0f;
        this._btnA2BarAddKey.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnA2BarAddKey.CornerRadius = new CornerRadius(4.0f);
        this._btnA2BarAddKey.Visibility = Visibility.Collapsed;
        this.StyleFlatButton(this._btnA2BarAddKey);
        this.SetIconChipContent(this._btnA2BarAddKey, "add", this.BpLoc("BtnAddKeyShort", "Key", "关键帧"), "Theme.AccentHover", "Theme.TextPrimary", 11.0f);
        this._btnA2BarAddKey.SetToolTip(this.BpLoc("TipAddTrackKey", "Add Keyframe on Selected Track at Playhead", "在当前播放头位置添加轨道关键帧"));
        this._btnA2BarAddKey.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("extra.interp", EditorMath.IntToStr(self._a2DefaultKfInterp));
            self.DispatchCommand("anim2d_add_track_keyframe", enc);
        };

        rightControls.AddChild(zoomWell);
        rightControls.AddChild(this._btnAnim2dZoomFitIcon);
        rightControls.AddChild(this._btnA2BarCopyTrack);
        rightControls.AddChild(this._btnA2BarPasteTrack);
        rightControls.AddChild(this._btnA2BarAddKey);
        this.BuildAnim2dV4TimelineButtons(rightControls);
        rightControls.AddChild(this._btnAnimAddClip);
        rightControls.AddChild(this._btnAnimClipSwitch);


        this._anim2dAudioWaveWrap = new Border();
        this._anim2dAudioWaveWrap.Height = 20.0f;
        this._anim2dAudioWaveWrap.Margin = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._anim2dAudioWaveWrap.CornerRadius = new CornerRadius(3.0f);
        this._anim2dAudioWaveWrap.BorderThickness = new Thickness(1.0f);
        this._anim2dAudioWaveWrap.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(this._anim2dAudioWaveWrap, "Theme.BgDeep");
        this.BindThemeBorder(this._anim2dAudioWaveWrap, "Theme.BorderSubtle");
        this._anim2dAudioWaveCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnim2dAudioWaveform(dc);
        });
        this._anim2dAudioWaveCanvas.FlowDirection = "LeftToRight";
        this._anim2dAudioWaveWrap.Child = this._anim2dAudioWaveCanvas;
        UIElement.SetGridColumn(this._anim2dAudioWaveWrap, 1);

        tRow.AddChild(leftControls);
        tRow.AddChild(this._anim2dAudioWaveWrap);
        tRow.AddChild(rightControls);
        tScroll.Content = tRow;
        // Pin units outside the scrolling secondary commands. Sprite and
        // vector editors must retain direct unit switching at narrow widths.
        var pinnedToolbar = new Grid();
        pinnedToolbar.SetColumnDefinitions("*,Auto");
        pinnedToolbar.AddChild(tScroll);
        UIElement.SetGridColumn(unitWell, 1);
        unitWell.Margin = new Thickness(3.0f, 0.0f, 0.0f, 0.0f);
        pinnedToolbar.AddChild(unitWell);
        tbar.Child = pinnedToolbar;

        var dopeWrap = new Grid();
        dopeWrap.ClipToBounds = true;
        UIElement.SetGridRow(dopeWrap, 1);
        this._animTimelineDopeWrap = dopeWrap;

        this._animTimelineDopeCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnimTimelineDopeSheet(dc);
        });
        this._animTimelineDopeCanvas.ClipToBounds = true;
        this._animTimelineDopeCanvas.FlowDirection = "LeftToRight";
        this._animTimelineDopeCanvas.Focusable = true;
        this._animTimelineDopeCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnAnimTimelinePointerDown(e);
        };
        this._animTimelineDopeCanvas.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnAnimTimelineRightUp(e);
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
        var a2CurvePanel = this.BuildAnim2dCurveGraphPanel();
        a2CurvePanel.Visibility = Visibility.Collapsed;
        dopeWrap.AddChild(a2CurvePanel);
        if (this.PaneRootSequencer != null) {
            this.PaneRootSequencer.Visibility = Visibility.Collapsed;
            dopeWrap.AddChild(this.PaneRootSequencer);
        }

        g.AddChild(tbar);
        g.AddChild(dopeWrap);

        var treeStrip = this.BuildAnim2dTreeBottomStrip();
        UIElement.SetGridRow(treeStrip, 1);
        var sfPanel = this.BuildAnim2dSpriteFramesTab();
        var treeDock = this.BuildAnim2dTreeDockTab();

        outer.AddChild(tabBar);
        outer.AddChild(g);
        outer.AddChild(treeStrip);
        outer.AddChild(sfPanel);
        outer.AddChild(treeDock);
        outer.AddChild(this.BuildSceneAnimNodePanel());
        return outer;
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
        this.BuildGroupedClipPopupContent(this._animClipPopupList, this._animClipPopup, false, false, this._mSmActiveClipIdx, false);
        if (this._mSmClipNames.Length > 1) {
            var self = this;
            var delBtn = new Button();
            delBtn.Height = 22.0f;
            delBtn.MinWidth = 136.0f;
            delBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            delBtn.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
            delBtn.SetContent(this.BpLoc("MenuDeleteActiveClip", "Delete Active Clip", "删除当前片段"));
            this.StyleFlatButton(delBtn);
            this.BindThemeForeground(delBtn, "Theme.Danger");
            delBtn.Click += (object s, RoutedEventArgs e) => {
                if (self._animClipPopup != null) { self._animClipPopup.IsOpen = false; }
                self.DispatchCommand("motion_remove_clip", "");
            };
            this._animClipPopupList.AddChild(delBtn);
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

    internal void SyncMotionAndDeckLayout() {
        string k = this._activeStageDocKind;
        bool isMotion = (k == "motion");
        bool isSceneAnim = (k == "scene") && (this._sceneAnimEntityId > 0);
        bool isSeq = (k == "seq") || (k == "scene" && this._animHasSceneSeq);
        bool isSmStage = isMotion && (this._motionStageMode == "statemachine");
        // Motion already has a full main Stage for its State Machine; don't
        // make a second graph mandatory while editing keyframes.
        bool showLeftSm = isMotion && !this._motionAnim2dActive && this._motionStageMode == "design";
        bool motionKeyEasing = isMotion && !this._motionAnim2dActive && !isSmStage;
        bool showRightCurve = isSeq;
        if (this._animRightHost != null && this._motionKeyEasingPopup != null && this._animTimelineActiveGrid != null &&
            motionKeyEasing != this._motionEasingDetached) {
            if (motionKeyEasing) {
                this._animTimelineActiveGrid.RemoveChild(this._animRightHost);
                var easer = new Border();
                easer.Width = 246.0f;
                easer.Height = 200.0f;
                this.BindThemeBackground(easer, "Theme.BgPanel");
                easer.Child = this._animRightHost;
                this._motionKeyEasingPopup.Child = easer;
            } else {
                this._motionKeyEasingPopup.IsOpen = false;
                Border easer = this._motionKeyEasingPopup.Child as Border;
                if (easer != null) { easer.Child = null; }
                this._motionKeyEasingPopup.Child = null;
                this._animTimelineActiveGrid.AddChild(this._animRightHost);
            }
            this._motionEasingDetached = motionKeyEasing;
        }
        if (this._btnMotionKeyEasing != null) {
            this._btnMotionKeyEasing.Visibility = motionKeyEasing ? Visibility.Visible : Visibility.Collapsed;
        }

        if (this._motionViewportLayer != null) {
            this._motionViewportLayer.Visibility = isSmStage ? Visibility.Collapsed : Visibility.Visible;
        }
        if (((isMotion && this._motionAnim2dActive && !isSmStage) || isSceneAnim)) {
            this.RefreshAnim2dDrawerChrome();
        }
        if (this._motionSmStageHost != null) {
            this._motionSmStageHost.Visibility = isSmStage ? Visibility.Visible : Visibility.Collapsed;
        }
        this.SyncMotionSmStageDocking(isSmStage);

        if (this._animTimelineActiveGrid != null) {
            this._animTimelineActiveGrid.Visibility = (isMotion || isSeq || isSceneAnim) ? Visibility.Visible : Visibility.Collapsed;
            string lPart = showLeftSm ? (EditorMath.IntToStr(EditorMath.RoundToInt(this._animLeftW)) + ",4,") : "0,0,";
            string rPart = showRightCurve ? (",4," + EditorMath.IntToStr(EditorMath.RoundToInt(this._animRightW))) : ",0,0";
            this._animTimelineActiveGrid.SetColumnDefinitions(lPart + "*" + rPart);
        }
        if (this._animLeftHost != null) {
            this._animLeftHost.Visibility = showLeftSm ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animLeftSplit != null) {
            this._animLeftSplit.Visibility = showLeftSm ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animRightHost != null) {
            this._animRightHost.Visibility = showRightCurve || motionKeyEasing ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animRightSplit != null) {
            this._animRightSplit.Visibility = showRightCurve ? Visibility.Visible : Visibility.Collapsed;
        }
        this.SyncAnim2dCenterStageAndDeck();
    }

    internal void SyncAnim2dCenterStageAndDeck() {
        bool isMotion = (this._activeStageDocKind == "motion");
        bool isA2 = isMotion && this._motionAnim2dActive;
        bool isTreeOrBs = isA2 && (this._anim2dCanvasKind == "tree" || this._anim2dCanvasKind == "blendspace2d" || this._motionStageMode == "statemachine");

        if (this._paneHierarchy != null) {
            this._paneHierarchy.Title = isA2 ? this.LocText("PaneAnimation", "Animation") : this.LocText("PaneHierarchy", "Hierarchy");
        }
        if (this._amobHierContent != null) {
            this._amobHierContent.Visibility = isA2 ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._anim2dNavHost != null) {
            this._anim2dNavHost.Visibility = isA2 ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._anim2dBottomTabBar != null) {
            this._anim2dBottomTabBar.Visibility = (isA2 && !isTreeOrBs) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animTimelineFramePanel != null) {
            bool showPlayer = !isA2 || !isTreeOrBs;
            this._animTimelineFramePanel.Visibility = showPlayer ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._anim2dSpriteFramesPanel != null) {
            this._anim2dSpriteFramesPanel.Visibility = Visibility.Collapsed;
        }
        if (this._anim2dTreeDockPanel != null) {
            this._anim2dTreeDockPanel.Visibility = Visibility.Collapsed;
        }
        if (this._sceneAnimNodePanel != null) {
            this._sceneAnimNodePanel.Visibility = Visibility.Collapsed;
        }
        if (this._anim2dTreeBottomStrip != null) {
            this._anim2dTreeBottomStrip.Visibility = isTreeOrBs ? Visibility.Visible : Visibility.Collapsed;
        }
        this.RefreshAnim2dBottomTabsChrome();
    }

    public void SyncAnimationDeckForDocumentKind() {
        string k = this._activeStageDocKind;
        bool enteredXaml = (k == "xaml" && this._lastSyncedAnimDocKind != "xaml");
        bool leftXaml = (k != "xaml" && this._lastSyncedAnimDocKind == "xaml");
        this._lastSyncedAnimDocKind = k == null ? "" : k;
        bool isXaml = (k == "xaml");
        bool isMotion = (k == "motion");
        bool isSeq = (k == "seq") || (k == "scene" && this._animHasSceneSeq);
        bool isIdle = !isXaml && !isMotion && !isSeq;

        if (isXaml && this.MainDock != null) {
            bool wantAnim = (this._xamlWorkspaceMode == "Animate");
            this.MainDock.SetBottomZoneCollapsed(!wantAnim);
            if (wantAnim) {
                this.MainDock.ActivatePane("animation");
            }
        } else if (leftXaml && this.MainDock != null) {
            this.MainDock.SetBottomZoneCollapsed(false);
        }

        if (this._animIdleOverlay != null) {
            this._animIdleOverlay.Visibility = isIdle ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animXamlHost != null) {
            this._animXamlHost.Visibility = isXaml ? Visibility.Visible : Visibility.Collapsed;
            if (isXaml) {
                this.SyncXamlStatesScrollBarAutoHide();
                this.SyncXamlAnimationNavigator();
            }
        }
        this.SyncMotionAndDeckLayout();
        if (this._btnAnimAddClip != null) {
            this._btnAnimAddClip.Visibility = (isMotion && !this._motionAnim2dActive) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAnimClipSwitch != null) {
            this._btnAnimClipSwitch.Visibility = (isMotion && !this._motionAnim2dActive) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animSpringPanel != null) {
            this._animSpringPanel.Visibility = (isMotion && !this._motionAnim2dActive) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        if (this._animEasingCanvas != null) { this._animEasingCanvas.InvalidateDraw(); }
    }

    private void SetAnimRecording(bool active) {
        if (this._animRec == active) { return; }
        this._animRec = active;
        this.RefreshAnimRecordButton();
    }

    private void RefreshAnimRecordButton() {
        if (this._btnAnimRec == null) { return; }
        this.StyleActionToggleButton(this._btnAnimRec, this._animRec);
        this.SetDualIconButtonContent(this._btnAnimRec, "record_dot", "BtnRec", "REC",
            this._animRec ? "Theme.Danger" : "Theme.TextMuted",
            this._animRec ? "Theme.TextPrimary" : "Theme.TextSecondary", 8.0f);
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
        this.SetAnimRecording(autoKey);
        this._animStatusSummary = statusText == null ? "" : statusText;
        if (this._animTimeReadout != null) {
            float fps = (this._animTimelineMode == "motion" && this._animClipFps > 0.5f) ? this._animClipFps : 60.0f;
            if (this._animShowFrames) {
                int curF = EditorMath.RoundToInt(this._animCurTime * fps);
                int totF = EditorMath.Maxi(1, EditorMath.RoundToInt(this._animDuration * fps));
                this._animTimeReadout.Text = "F" + EditorMath.IntToStr(curF) + " / " + EditorMath.IntToStr(totF) + "f (" + EditorMath.IntToStr(EditorMath.RoundToInt(fps)) + "fps)";
            } else {
                this._animTimeReadout.Text = this.FormatFixed2(this._animCurTime) + "s / " + this.FormatFixed2(this._animDuration) + "s";
            }
        }
        if (this._btnAnimPlay != null && this._lastChromeAnimPlaying != this._animPlaying) {
            this._lastChromeAnimPlaying = this._animPlaying;
            this.StyleActionToggleButton(this._btnAnimPlay, this._animPlaying);
            this.SetPureIconButtonContent(this._btnAnimPlay, this._animPlaying ? "pause" : "play", this._animPlaying ? "Theme.Success" : "Theme.TextSecondary", 11.5f);
        }
        this.RefreshAnim2dStageFloatingReadout();
    }

    public void HostSetAnimPlayheadState(string mode, float curTime, float duration, bool isPlaying, string statusText) {
        this._animTimelineMode = (mode == "motion") ? "motion" : "seq";
        this._animCurTime = curTime;
        this._animDuration = duration > 0.05f ? duration : 0.05f;
        bool playChanged = (this._animPlaying != isPlaying);
        this._animPlaying = isPlaying;
        this._animStatusSummary = statusText == null ? "" : statusText;
        if (this._animTimeReadout != null) {
            float fps = (this._animTimelineMode == "motion" && this._animClipFps > 0.5f) ? this._animClipFps : 60.0f;
            if (this._animShowFrames) {
                int curF = EditorMath.RoundToInt(this._animCurTime * fps);
                int totF = EditorMath.Maxi(1, EditorMath.RoundToInt(this._animDuration * fps));
                this._animTimeReadout.Text = "F" + EditorMath.IntToStr(curF) + " / " + EditorMath.IntToStr(totF) + "f (" + EditorMath.IntToStr(EditorMath.RoundToInt(fps)) + "fps)";
            } else {
                this._animTimeReadout.Text = this.FormatFixed2(this._animCurTime) + "s / " + this.FormatFixed2(this._animDuration) + "s";
            }
        }
        if (playChanged && this._btnAnimPlay != null) {
            this._lastChromeAnimPlaying = this._animPlaying;
            this.StyleActionToggleButton(this._btnAnimPlay, this._animPlaying);
            this.SetPureIconButtonContent(this._btnAnimPlay, this._animPlaying ? "pause" : "play", this._animPlaying ? "Theme.Success" : "Theme.TextSecondary", 11.5f);
        }
        if (this._animTimelineDopeCanvas != null) {
            this._animTimelineDopeCanvas.InvalidateDraw();
        }
        if (this._animCurveView && this._animTimelineMode == "motion" && this._a2CurveCanvas != null) {
            this._a2CurveCanvas.InvalidateDraw();
        }
        this.RefreshAnim2dStageFloatingReadout();
    }

    internal bool[] _amobCurveTrackEnabled = new bool[0];
    internal int _amobCurveClip = -1;

    public void HostSetMotionValueCurveClip(int clipIndex) { this._amobCurveClip = clipIndex; }
    public void HostEnableMotionValueCurveTrack(int index) {
        if (index >= 0 && index < this._amobCurveTrackEnabled.Length) { this._amobCurveTrackEnabled[index] = true; }
    }

    public void HostClearAnimTimelineTracks() {
        this._amobCurveTrackEnabled = new bool[0];
        this._amobCurveClip = -1;
        this._aTrLocalIdx = new int[0];
        this._aTrGlobalIdx = new int[0];
        this._aTrLabels = new string[0];
        this._aTrActive = new bool[0];
        this._aTrIsSprite = new bool[0];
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
            this._aKeyLabels = new string[0];
        }

        this._aEvTimes = new float[0];
        this._aEvNames = new string[0];
    }

    public void HostAddAnimTimelineTrack(int localIdx, int globalIdx, string label, bool isActive, float stiff, float damp, float mass) {
        this._aTrLocalIdx.Push(localIdx);
        this._aTrGlobalIdx.Push(globalIdx);
        this._aTrLabels.Push(label == null ? "Track" : label);
        this._aTrActive.Push(isActive);
        this._aTrIsSprite.Push(false);
        this._amobCurveTrackEnabled.Push(false);
        this._aTrStiff.Push(stiff);
        this._aTrDamp.Push(damp);
        this._aTrMass.Push(mass);
    }

    public void HostSetAnimTimelineFps(float fps) {
        this._animClipFps = fps > 0.5f ? fps : 60.0f;
    }

    public void HostSetAnimTimelineTrackKind(int trackIdx, bool isSprite) {
        if (trackIdx >= 0 && trackIdx < this._aTrIsSprite.Length) {
            this._aTrIsSprite[trackIdx] = isSprite;
        }
    }

    public void HostSetAnimTimelineKeyLabel(string label) {
        if (this._aKeyDragging) { return; }
        this._aKeyLabels.Push(label == null ? "" : label);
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

    public void HostSetAnimCurveView(bool enabled) {
        this._animCurveView = enabled;
        if (enabled && this.IsAmobCurveSource()) { this.SyncAmobValueCurves(); }
        this.RefreshAnimTimelineChrome();
    }

    public void HostCommitAnimTimeline() {
        if (this._animCurveView && this.IsAmobCurveSource()) { this.SyncAmobValueCurves(); }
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
        if (this._animSmCondVisBtn != null) {
            this._animSmCondVisBtn.SetContent(this.LocText("BtnMotionCondLabels", "Labels"));
            this.StyleActionToggleButton(this._animSmCondVisBtn, this._mSmShowConditionLabels);
        }
        if (this._btnAnimAddClip != null) {
            this.StyleFlatButton(this._btnAnimAddClip);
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
            float fps = (this._animTimelineMode == "motion" && this._animClipFps > 0.5f) ? this._animClipFps : 60.0f;
            if (this._animShowFrames) {
                int curF = EditorMath.RoundToInt(this._animCurTime * fps);
                int totF = EditorMath.Maxi(1, EditorMath.RoundToInt(this._animDuration * fps));
                this._animTimeReadout.Text = "F" + EditorMath.IntToStr(curF) + " / " + EditorMath.IntToStr(totF) + "f";
            } else {
                this._animTimeReadout.Text = this.FormatFixed2(this._animCurTime) + "s / " + this.FormatFixed2(this._animDuration) + "s";
            }
            this._animTimeReadout.SetToolTip(EditorMath.IntToStr(EditorMath.RoundToInt(fps)) + " fps");
        }
        if (this._btnAnimPlay != null) {
            if (this._lastChromeAnimPlaying != this._animPlaying) {
                this._lastChromeAnimPlaying = this._animPlaying;
                this.StyleActionToggleButton(this._btnAnimPlay, this._animPlaying);
                this.SetPureIconButtonContent(this._btnAnimPlay, this._animPlaying ? "pause" : "play", this._animPlaying ? "Theme.Success" : "Theme.TextSecondary", 11.5f);
            }
        }
        bool canShowMotionCurve = this._motionAnim2dActive || this.IsAmobCurveSource();
        bool isA2CurveMode = (this._animCurveView && this._animTimelineMode == "motion" && canShowMotionCurve && this._a2CurveGraphRoot != null);
        if (this._btnAnimDopeCurve != null) {
            this._btnAnimDopeCurve.Visibility = Visibility.Visible;
            this.StyleRestrainedTogglePill(this._btnAnimDopeCurve, !this._animCurveView, true);
        }
        if (this._btnAnimValueCurves != null) {
            this._btnAnimValueCurves.Visibility = (this._animTimelineMode == "seq" || canShowMotionCurve) ? Visibility.Visible : Visibility.Collapsed;
            this.StyleRestrainedTogglePill(this._btnAnimValueCurves, this._animCurveView, true);
        }
        bool showSeqCurve = (this._animCurveView && this._animTimelineMode == "seq" && this.PaneRootSequencer != null);
        if (this._animTimelineDopeCanvas != null) {
            this._animTimelineDopeCanvas.Visibility = (showSeqCurve || isA2CurveMode) ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._a2CurveGraphRoot != null) {
            this._a2CurveGraphRoot.Visibility = isA2CurveMode ? Visibility.Visible : Visibility.Collapsed;
            if (isA2CurveMode && this._a2CurveCanvas != null) {
                this._a2CurveCanvas.InvalidateDraw();
            }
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
        }
        bool isA2Motion = (this._animTimelineMode == "motion" && this._motionAnim2dActive);
        if (this._animTimelineToolbarBorder != null) {
            this._animTimelineToolbarBorder.Visibility = Visibility.Visible;
        }
        if (this._a2TimelineCycleLabel != null) {
            this._a2TimelineCycleLabel.Visibility = isA2Motion ? Visibility.Visible : Visibility.Collapsed;
            if (isA2Motion) {
                string clipLbl = this.FormatClipDisplayLabel(this._mSmActiveClipIdx, this._animClipName.Length > 0 ? this._animClipName : "Animation");
                int nFrames = this._a2FrameSliceNames != null ? this._a2FrameSliceNames.Length : 0;
                string cycleInfo = " · Single Cycle (" + EditorMath.IntToStr(nFrames) + " Frames · " + this.FormatFixed2(this._animDuration) + "s)";
                this._a2TimelineCycleLabel.Text = clipLbl + cycleInfo;
                this.BindThemeForeground(this._a2TimelineCycleLabel, (this._anim2dDirMirrored || this._anim2dPreviewFlipX) ? "Theme.Warning" : "Theme.TextPrimary");
            }
        }
        if (this._btnAnimRec != null) {
            this._btnAnimRec.Visibility = isA2Motion ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._btnAnimPlay != null) {
            this._btnAnimPlay.Visibility = isA2Motion ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._btnAnimStop != null) {
            this._btnAnimStop.Visibility = isA2Motion ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._animZoomWell != null) {
            this._animZoomWell.Visibility = isA2Motion ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._btnA2BarCopyTrack != null) {
            this._btnA2BarCopyTrack.Visibility = isA2Motion ? Visibility.Visible : Visibility.Collapsed;
            if (isA2Motion) {
                this.StyleFlatButton(this._btnA2BarCopyTrack);
                this.SetIconChipContent(this._btnA2BarCopyTrack, "copy", this.BpLoc("BtnCopyTrack", "Copy Track", "复制轨道"), "Theme.TextSecondary", "Theme.TextPrimary", 11.0f);
            }
        }
        if (this._btnA2BarPasteTrack != null) {
            this._btnA2BarPasteTrack.Visibility = isA2Motion ? Visibility.Visible : Visibility.Collapsed;
            if (isA2Motion) {
                bool hasClip = this._a2TrackClipKind != null && this._a2TrackClipKind.Length > 0;
                this.StyleActionToggleButton(this._btnA2BarPasteTrack, hasClip);
                string pLbl = hasClip && this._a2TrackClipLabel != null && this._a2TrackClipLabel.Length > 0
                    ? ("Paste " + this._a2TrackClipLabel)
                    : this.BpLoc("BtnPasteTrackShort", "Paste", "粘贴");
                this.SetIconChipContent(this._btnA2BarPasteTrack, "paste", pLbl, hasClip ? "Theme.AccentHover" : "Theme.TextMuted", hasClip ? "Theme.TextPrimary" : "Theme.TextMuted", 11.0f);
            }
        }
        if (this._btnA2BarAddKey != null) {
            this._btnA2BarAddKey.Visibility = isA2Motion ? Visibility.Visible : Visibility.Collapsed;
            if (isA2Motion) {
                this.StyleFlatButton(this._btnA2BarAddKey);
                this.SetIconChipContent(this._btnA2BarAddKey, "add", this.BpLoc("BtnAddKeyShort", "Key", "关键帧"), "Theme.AccentHover", "Theme.TextPrimary", 11.0f);
            }
        }
        this.RefreshAnim2dV4TimelineButtons(isA2Motion);
        if (this._animTimeReadout != null) {
            this._animTimeReadout.Visibility = isA2Motion ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._btnAnim2dStepStart != null) {
            this._btnAnim2dStepStart.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dPrevFrame != null) {
            this._btnAnim2dPrevFrame.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dStepEnd != null) {
            this._btnAnim2dStepEnd.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dLoop != null) {
            this._btnAnim2dLoop.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dSpeed != null) {
            this._btnAnim2dSpeed.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dInterp != null) {
            this._btnAnim2dInterp.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dMarkerPlay != null) {
            this._btnAnim2dMarkerPlay.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dZoomFitIcon != null) {
            this._btnAnim2dZoomFitIcon.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnimAddTrack != null) {
            this.StyleFlatButton(this._btnAnimAddTrack);
            if (this._activeStageDocKind == "seq" && this._animTimelineMode == "seq") {
                this._btnAnimAddTrack.SetToolTip(this.BpLoc("TipSeqTrackDrop",
                    "Choose a property for the selection, or drag an entity from Hierarchy to the timeline",
                    "为选中对象选择属性，或从层级树拖实体到时间轴"));
            } else {
                this._btnAnimAddTrack.SetToolTip(this.BpLoc("TipAnimAddTrack", "Add Animation Track", "添加动画轨道"));
            }
            this._btnAnimAddTrack.Visibility = (this._animTimelineMode == "seq" || (this._animTimelineMode == "motion" && !isA2Motion))
                ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAnimAddKey != null) {
            this.StyleFlatButton(this._btnAnimAddKey);
            this._btnAnimAddKey.Visibility = (this._animTimelineMode == "seq" || (this._animTimelineMode == "motion" && !isA2Motion))
                ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAnimDelKey != null) {
            this.StyleFlatButton(this._btnAnimDelKey);
            this._btnAnimDelKey.Visibility = (this._animTimelineMode == "seq" || (this._animTimelineMode == "motion" && !isA2Motion)) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._anim2dAudioWaveWrap != null) {
            this._anim2dAudioWaveWrap.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dDurMinus != null) {
            this.StyleFlatButton(this._btnAnim2dDurMinus);
            this._btnAnim2dDurMinus.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnim2dDurPlus != null) {
            this.StyleFlatButton(this._btnAnim2dDurPlus);
            this._btnAnim2dDurPlus.Visibility = Visibility.Collapsed;
        }
        if (this._btnAnimAddEvent != null) {
            this.StyleFlatButton(this._btnAnimAddEvent);
            this._btnAnimAddEvent.Visibility = (this._animTimelineMode == "motion" && !isA2Motion) ? Visibility.Visible : Visibility.Collapsed;
        }
        this.RefreshAnimTimelineZoomReadout();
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
    // 5. Shared Timeline Dope Sheet Rendering & Interaction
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

    internal void RefreshAnimTimelineZoomReadout() {
        if (this._btnAnimZoomFit == null) { return; }
        float span = this.AnimTimelineViewSpan();
        float contentEnd = Math.Maxf(0.05f, this._animDuration);
        int pct = EditorMath.Maxi(10, EditorMath.RoundToInt((contentEnd / Math.Maxf(0.05f, span)) * 100.0f));
        this._btnAnimZoomFit.SetContent(EditorMath.IntToStr(pct) + "%");
    }

    internal void ZoomAnimTimelineByFactor(float factor) {
        this.EnsureAnimTimelineViewInitialized();
        float oldSpan = this.AnimTimelineViewSpan();
        float contentEnd = Math.Maxf(0.05f, this._animDuration);
        float maxTime = Math.Maxf(contentEnd * 2.5f, 10.0f);
        float newSpan = Math.Clampf(oldSpan * factor, 0.08f, maxTime);
        float anchor = Math.Clampf(this._animCurTime, this._animViewStart, this._animViewEnd);
        float u = (oldSpan > 0.001f) ? ((anchor - this._animViewStart) / oldSpan) : 0.0f;
        float maxStart = Math.Maxf(0.0f, contentEnd - newSpan);
        float newStart = Math.Clampf(anchor - u * newSpan, 0.0f, maxStart);
        this._animViewStart = newStart;
        this._animViewEnd = newStart + newSpan;
        this.RefreshAnimTimelineZoomReadout();
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        if (this._a2CurveCanvas != null) { this._a2CurveCanvas.InvalidateDraw(); }
    }

    internal void ResetAnimTimelineZoom() {
        this._animViewStart = 0.0f;
        this._animViewEnd = Math.Maxf(0.05f, this._animDuration);
        this._animViewInitialized = true;
        this._animViewLastDur = this._animDuration;
        this.RefreshAnimTimelineZoomReadout();
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        if (this._a2CurveCanvas != null) { this._a2CurveCanvas.InvalidateDraw(); }
    }

    internal void DispatchAnimScrub(float lx) {
        float w = this._animTimelineDopeCanvas != null && this._animTimelineDopeCanvas.ActualWidth > 40.0f
            ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
        float labelW = (this._animTimelineMode == "motion" && this._motionAnim2dActive) ? 196.0f : 148.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float t = Math.Clampf(this.AnimTimelineXToTime(lx, labelW, timelineW), 0.0f, Math.Maxf(0.05f, this._animDuration));
        string cmd = (this._animTimelineMode == "motion") ? "motion_scrub" : "seq_seek";
        this.DispatchCommand(cmd, this.EncodePayloadPair("sequencerTime", this.FloatToStr(t)));
    }

    internal void ApplyAnimTimelineWheelDeltaAt(float dy, float dx, bool ctrl, bool shift, float lx, float ly) {
        if (this._animTimelineDopeCanvas == null) { return; }
        this.EnsureAnimTimelineViewInitialized();
        float oldSpan = this.AnimTimelineViewSpan();
        float contentEnd = Math.Maxf(0.05f, this._animDuration);
        float maxTime = Math.Maxf(contentEnd * 2.5f, 10.0f);
        bool isA2 = (this._animTimelineMode == "motion" && this._motionAnim2dActive);
        float labelW = isA2 ? 196.0f : 148.0f;
        float rulerH = isA2 ? 34.0f : 22.0f;

        // 1. Wheel over Track Header column -> vertical scroll of tracks
        if (isA2 && !ctrl && lx >= 0.0f && lx <= labelW && ly > rulerH) {
            if (Math.Absf(dy) > 0.0001f) {
                this.ScrollAnim2dTracksBy(-dy * 26.0f);
            }
            return;
        }

        // 2. Wheel over Time Ruler -> horizontal scroll left/right
        bool onRulerPan = (lx > labelW && ly >= 0.0f && ly <= rulerH && !ctrl);
        if (onRulerPan || (!ctrl && (shift || (Math.Absf(dx) > 0.0001f && Math.Absf(dx) >= Math.Absf(dy) * 0.5f)))) {
            float panDir = Math.Absf(dx) > 0.0001f ? dx : dy;
            float shiftSec = -panDir * oldSpan * 0.14f;
            float maxStart = Math.Maxf(0.0f, contentEnd - oldSpan);
            float nextStart = Math.Clampf(this._animViewStart + shiftSec, 0.0f, maxStart);
            this._animViewStart = nextStart;
            this._animViewEnd = nextStart + oldSpan;
            this._animTimelineDopeCanvas.InvalidateDraw();
            return;
        }

        // 3. Wheel over Timeline Body (or Ctrl+Wheel) -> zoom in/out
        if (Math.Absf(dy) > 0.0001f) {
            float clampedDy = Math.Clampf(dy, -3.0f, 3.0f);
            float factor = clampedDy >= 0.0f
                ? (1.0f / (1.0f + 0.16f * clampedDy))
                : (1.0f - 0.16f * clampedDy);
            float newSpan = Math.Clampf(oldSpan * factor, 0.08f, maxTime);
            float maxStart = Math.Maxf(0.0f, contentEnd - newSpan);
            float newStart = this._animViewStart;
            if (lx > labelW) {
                float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
                float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
                float u = Math.Clampf((lx - labelW) / timelineW, 0.0f, 1.0f);
                float tAnchor = this._animViewStart + u * oldSpan;
                newStart = tAnchor - u * newSpan;
            }
            newStart = Math.Clampf(newStart, 0.0f, maxStart);
            this._animViewStart = newStart;
            this._animViewEnd = newStart + newSpan;
            this.RefreshAnimTimelineZoomReadout();
            this._animTimelineDopeCanvas.InvalidateDraw();
        }
    }

    public void ApplyAnimTimelineWheelDelta(float dy, float dx, bool ctrl, bool shift) {
        this.ApplyAnimTimelineWheelDeltaAt(dy, dx, ctrl, shift, -1.0f, -1.0f);
    }

    internal void OnAnimTimelineWheel(MouseWheelEventArgs e) {
        if (e == null || this._animTimelineDopeCanvas == null) { return; }
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        float dx = Math.Absf(e.DeltaX) >= 20.0f ? (e.DeltaX / 120.0f) : e.DeltaX;
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._animTimelineDopeCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        this.ApplyAnimTimelineWheelDeltaAt(dy, dx, ctrl, shift, lx, ly);
        e.Handled = true;
    }

    internal void OnAnimTimelineRightUp(MouseButtonEventArgs e) {
        if (this._animTimelineMode == "motion" && this._motionAnim2dActive) {
            this.OnAnim2dStripRightUp(e);
        }
    }

    internal void OnAnimTimelinePointerDown(MouseButtonEventArgs e) {
        if (this._animTimelineMode == "motion" && this._motionAnim2dActive) {
            this.OnAnim2dStripPointerDown(e);
            return;
        }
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
            float stepSec = this.HostAnimTimelineFrameStepSeconds(shift);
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
            float labelWPan = (this._animTimelineMode == "motion" && this._motionAnim2dActive) ? 196.0f : 148.0f;
            float timelineW = Math.Maxf(40.0f, w - labelWPan - 14.0f);
            float span = this.AnimTimelineViewSpan();
            float contentEnd = Math.Maxf(0.05f, this._animDuration);
            float dtPan = -((e.X - this._aMmbStartX) / timelineW) * span;
            float nextStart = Math.Clampf(this._aMmbStartViewT + dtPan, 0.0f, Math.Maxf(0.0f, contentEnd - span));
            this._animViewStart = nextStart;
            this._animViewEnd = nextStart + span;
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        if (this._animTimelineMode == "motion" && this._motionAnim2dActive && (this._a2DragSpanKind > 0 || this._a2DraggingFrameIdx >= 0 || this._aTimelineScrubbing)) {
            this.OnAnim2dStripPointerMove(e);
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
        if (this._animTimelineMode == "motion" && this._motionAnim2dActive && (this._a2DragSpanKind > 0 || this._a2DraggingFrameIdx >= 0 || this._aTimelineScrubbing)) {
            this.OnAnim2dStripPointerUp(e);
            return;
        }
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
        if (this._animTimelineMode == "motion" && this._motionAnim2dActive) {
            this.RenderAnim2dFrameStrip(dc);
            return;
        }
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
        float rulerFps = (this._animTimelineMode == "motion" && this._animClipFps > 0.5f) ? this._animClipFps : 60.0f;
        for (int ti = 0; ti <= ticks; ti += 1) {
            float frac = (float)ti / (float)ticks;
            float tx = labelW + frac * timelineW;
            dc.DrawLine(tx, rulerH - 5.0f, tx, h, gridCol, 1.0f);
            float tTick = this._animViewStart + frac * span;
            string tickLbl = this._animShowFrames
                ? (EditorMath.IntToStr(EditorMath.RoundToInt(tTick * rulerFps)) + "f")
                : (this.FormatFixed2(tTick) + "s");
            if (ti == ticks) {
                dc.DrawText(tickLbl, tx - 44.0f, 2.0f, 42.0f, 16.0f, "", 10.5f, txtCol, HorizontalAlignment.Right, VerticalAlignment.Center);
            } else if (ti < ticks - 1 || (timelineW / (float)ticks) >= 56.0f) {
                dc.DrawText(tickLbl, tx + 3.0f, 2.0f, 44.0f, 16.0f, "", 10.5f, txtCol, HorizontalAlignment.Left, VerticalAlignment.Center);
            }
        }

        dc.PushClip(labelW, 0.0f, Math.Maxf(20.0f, w - labelW), h);

        // Event markers on ruler
        for (int ei = 0; ei < this._aEvTimes.Length; ei += 1) {
            float ex = this.AnimTimelineTimeToX(this._aEvTimes[ei], labelW, timelineW);
            dc.DrawLine(ex, 2.0f, ex, h, evCol, 1.2f);
            dc.FillRect(ex - 3.0f, 3.0f, 6.0f, 6.0f, evCol);
            if (ei < this._aEvNames.Length && this._aEvNames[ei] != null && this._aEvNames[ei].Length > 0) {
                dc.DrawText(this._aEvNames[ei], ex + 5.0f, 1.0f, 96.0f, 16.0f, "", 9.5f, evCol, HorizontalAlignment.Left, VerticalAlignment.Center);
            }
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

        // Sprite Filmstrip Blocks for SlotAttachment tracks
        uint stripFill = this.ThemeRgba("Theme.AnimInterpBg", 180u);
        uint stripSelFill = this.ThemeRgba("Theme.AccentSubtle", 220u);
        uint stripBorder = this.ThemeRgba("Theme.Info", 210u);
        for (int ri = 0; ri < this._aTrLabels.Length; ri += 1) {
            if (ri >= this._aTrIsSprite.Length || !this._aTrIsSprite[ri]) { continue; }
            float ry = rulerH + (float)ri * rowH;
            if (ry > h) { break; }
            for (int ki = 0; ki < this._aKeyTrIdx.Length; ki += 1) {
                if (this._aKeyTrIdx[ki] != ri) { continue; }
                float t0 = this._aKeyTimes[ki];
                float t1 = this._animDuration;
                for (int nj = ki + 1; nj < this._aKeyTrIdx.Length; nj += 1) {
                    if (this._aKeyTrIdx[nj] == ri) {
                        t1 = this._aKeyTimes[nj];
                        break;
                    }
                }
                float x0 = this.AnimTimelineTimeToX(t0, labelW, timelineW);
                float x1 = this.AnimTimelineTimeToX(t1, labelW, timelineW);
                float bw = Math.Maxf(14.0f, x1 - x0 - 2.0f);
                bool sel = (ki < this._aKeySel.Length) ? this._aKeySel[ki] : false;
                dc.FillRect(x0 + 1.0f, ry + 2.0f, bw, rowH - 4.0f, sel ? stripSelFill : stripFill);
                dc.StrokeRect(x0 + 1.0f, ry + 2.0f, bw, rowH - 4.0f, sel ? keySelCol : stripBorder, 1.0f);
                string lbl = (ki < this._aKeyLabels.Length && this._aKeyLabels[ki].Length > 0) ? this._aKeyLabels[ki] : "Frame";
                if (bw >= 24.0f) {
                    dc.DrawText(lbl, x0 + 4.0f, ry + 2.0f, bw - 6.0f, rowH - 4.0f, "", 10.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                }
            }
        }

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
