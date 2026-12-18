// =============================================================================
// AeroStudio Shell — Anim2D Clip List, Atlas Slice Picker & Visual Frame Strip
// Split out from MotionAndAnimationDeckPane.rs for Phase 2 (.anim2d UX)
// =============================================================================

module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    // Inspector Bottom Atlas Slices Host + Inspector Grouped Clips Dropdown
    internal Border _anim2dInspectorSlicesHost;
    internal Thumb _anim2dSlicesSplitter;
    internal float _anim2dInspSlicesH = 250.0f;
    internal bool _anim2dInspSlicesVisible = false;
    internal bool _anim2dSlicesDrawerExpanded = false;
    internal Button _anim2dBtnToggleSlicesDrawer;
    internal Border _anim2dSliceHeaderExtras;
    internal Border _anim2dAudioWaveWrap;
    internal CustomDrawElement _anim2dAudioWaveCanvas;
    internal float[] _a2AudioPeaks = new float[0];
    internal string _a2AudioLabel = "";
    internal float _a2AudioStartSec = 0.0f;
    internal int[] _mSmClipFrameCounts = new int[0];

    internal Grid _inspClipPickerRow;
    internal Button _inspClipDropdownBtn;
    internal Button _inspClipAddBtn;
    internal Button _inspClipDelBtn;
    internal Popup _inspClipPopup;
    internal StackPanel _inspClipPopupList;

    internal Button _anim2dBtnReplaceMode;
    internal TextBlock _anim2dHdrSlicesText;
    internal TextBlock _anim2dAtlasSummaryText;
    internal TextBox _anim2dSliceSearchBox;
    internal ScrollViewer _anim2dSliceScroll;
    internal CustomDrawElement _anim2dSliceGridCanvas;

    internal bool _anim2dSliceReplaceMode = false;
    internal bool _a2AtlasMultiSelect = false;
    internal bool _a2AtlasPressActive = false;
    internal bool _a2AtlasBoxActive = false;
    internal float _a2AtlasPressX = 0.0f;
    internal float _a2AtlasPressY = 0.0f;
    internal float _a2AtlasPointerX = 0.0f;
    internal float _a2AtlasPointerY = 0.0f;
    internal int _a2AtlasFrameDropPreview = -1;
    internal string _anim2dSliceSearchQuery = "";
    internal string _a2AtlasUri = "";
    internal int _a2AtlasW = 0;
    internal int _a2AtlasH = 0;
    internal string[] _a2SliceNames = new string[0];
    internal float[] _a2SliceU0 = new float[0];
    internal float[] _a2SliceV0 = new float[0];
    internal float[] _a2SliceU1 = new float[0];
    internal float[] _a2SliceV1 = new float[0];
    internal int[] _a2SlicePxW = new int[0];
    internal int[] _a2SlicePxH = new int[0];
    internal int[] _a2FilteredSliceIndices = new int[0];
    internal int _a2HoverSliceIdx = -1;

    // Visual Thumbnail Frame Strip + Collapsible Sub-Tracks State
    internal string[] _a2FrameSliceNames = new string[0];
    internal float[] _a2FrameStartSec = new float[0];
    internal float[] _a2FrameDurSec = new float[0];
    internal float[] _a2FrameU0 = new float[0];
    internal float[] _a2FrameV0 = new float[0];
    internal float[] _a2FrameU1 = new float[0];
    internal float[] _a2FrameV1 = new float[0];
    internal bool[] _a2FrameSelected = new bool[0];
    internal string[] _a2FrameUris = new string[0];
    internal int[] _a2FrameSockCount = new int[0];

    internal int[] _a2ColIdx = new int[0];
    internal string[] _a2ColNames = new string[0];
    internal int[] _a2ColRoles = new int[0];
    internal float[] _a2ColStartSec = new float[0];
    internal float[] _a2ColEndSec = new float[0];
    internal bool[] _a2ColClipSpec = new bool[0];
    internal bool[] _a2ColByDir = new bool[0];
    internal bool[] _a2ColIsKeyDir = new bool[0];
    internal bool[] _a2ColHasEquip = new bool[0];
    internal string[] _a2ColEquipName = new string[0];
    internal bool[] _a2ColSelected = new bool[0];

    // v4 Unified Multi-Visual Tracks & Equal Frame-Thumbnail Cards (0..N-1)
    internal int[] _a2VtIdx = new int[0];
    internal string[] _a2VtName = new string[0];
    internal string[] _a2VtSlot = new string[0];
    internal string[] _a2VtAttach = new string[0];
    internal int[] _a2VtBlend = new int[0];
    internal bool[] _a2VtHasSkin = new bool[0];
    internal bool[] _a2VtVisible = new bool[0];
    internal bool[] _a2VtLocked = new bool[0];
    internal bool[] _a2VtSelected = new bool[0];

    internal int[] _a2VfTrackIdx = new int[0];
    internal int[] _a2VfFrameIdx = new int[0];
    internal string[] _a2VfSlice = new string[0];
    internal float[] _a2VfStartSec = new float[0];
    internal float[] _a2VfDurSec = new float[0];
    internal float[] _a2VfU0 = new float[0];
    internal float[] _a2VfV0 = new float[0];
    internal float[] _a2VfU1 = new float[0];
    internal float[] _a2VfV1 = new float[0];
    internal bool[] _a2VfSelected = new bool[0];
    internal string[] _a2VfUri = new string[0];
    internal int[] _a2VfTexW = new int[0];
    internal int[] _a2VfTexH = new int[0];
    internal bool[] _a2VfHasDirOv = new bool[0];
    internal bool[] _a2VfFlipX = new bool[0];

    internal int[] _a2AudWaveTrackIdx = new int[0];
    internal int[] _a2AudWaveStart = new int[0];
    internal int[] _a2AudWaveCount = new int[0];
    internal float[] _a2AudWavePeaks = new float[0];
    internal bool[] _a2AudioSelFlags = new bool[0];
    internal string _a2SelFocusKind = "";
    internal int _a2SelFocusIdx = -1;
    internal bool _a2GrpVisualOpen = true;
    internal bool _a2GrpMountOpen = true;
    internal bool _a2GrpAudioOpen = true;
    internal bool _a2GrpEventWinOpen = true;
    internal int _a2DragVisualTrackIdx = 0;
    internal Button _btnA2CopyTrack;
    internal Button _btnA2AddKey;
    internal ContextMenu _a2GroupAddMenu;
    internal string _a2AtlasFileName = "";
    internal float _a2AtlasPpu = 32.0f;
    internal int _a2AtlasGridCols = 0;
    internal int _a2AtlasGridRows = 0;
    internal TextBlock _anim2dAtlasMetaText;
    internal Button _anim2dBtnAutoPattern;

    internal string[] _a2SockNames = new string[0];
    internal int[] _a2SockFrameIdx = new int[0];
    internal float[] _a2SockStartSec = new float[0];
    internal float[] _a2SockDurSec = new float[0];

    internal int[] _a2OvIdx = new int[0];
    internal string[] _a2OvNames = new string[0];
    internal string[] _a2OvSockets = new string[0];
    internal float[] _a2OvStartSec = new float[0];
    internal float[] _a2OvEndSec = new float[0];
    internal bool[] _a2OvVisible = new bool[0];

    internal int[] _a2SaIdx = new int[0];
    internal float[] _a2SaTimeSec = new float[0];
    internal float[] _a2SaDurSec = new float[0];
    internal int[] _a2SaKinds = new int[0];
    internal string[] _a2SaNames = new string[0];
    internal string[] _a2SaPills = new string[0];
    internal string[] _a2SaTargets = new string[0];
    internal string[] _a2SaEvents = new string[0];
    internal bool[] _a2SaPerSeg = new bool[0];
    internal string _a2PrimaryTrackName = "Body";
    internal bool _a2HasPrimaryTrack = true;
    internal bool _a2PrimaryVisible = true;
    internal bool _a2PrimaryLocked = false;
    internal float _a2TrackScrollY = 0.0f;
    internal float _a2LastMaxTrackScrollY = 0.0f;

    internal int[] _a2KfIdxByOv = new int[0];
    internal bool[] _a2OvVisibleFlags = new bool[0];
    internal bool[] _a2OvLockedFlags = new bool[0];
    internal bool[] _a2ColVisibleFlags = new bool[0];
    internal bool[] _a2ColLockedFlags = new bool[0];
    internal bool[] _a2SaVisibleFlags = new bool[0];
    internal bool[] _a2SaLockedFlags = new bool[0];
    internal float[] _a2AudioBaseVol = new float[0];
    internal bool[] _a2EvVisibleFlags = new bool[0];
    internal bool[] _a2EvLockedFlags = new bool[0];

    internal string[] _a2KfKind = new string[0];
    internal int[] _a2KfRowIdx = new int[0];
    internal bool[] _a2KfIsDef = new bool[0];
    internal int[] _a2KfLocalIdx = new int[0];
    internal float[] _a2KfTime = new float[0];
    internal int[] _a2KfInterp = new int[0];
    internal float[] _a2KfX = new float[0];
    internal float[] _a2KfY = new float[0];
    internal float[] _a2KfRot = new float[0];
    internal float[] _a2KfVol = new float[0];
    internal bool[] _a2KfSel = new bool[0];
    internal int _a2DefaultKfInterp = 0;

    internal int _a2PlaybackLoop = 1;
    internal float _a2PlaybackSpeed = 1.0f;
    internal string _a2MarkerPlayName = "";
    internal float _a2MarkerPlayStart = 0.0f;
    internal float _a2MarkerPlayEnd = 0.0f;

    internal string _a2DragKfKind = "";
    internal int _a2DragKfRowIdx = -1;
    internal bool _a2DragKfIsDef = false;
    internal int _a2DragKfIdx = -1;
    internal float _a2DragKfOrigTime = 0.0f;
    internal float _a2DragKfOrigVol = 1.0f;
    internal float _a2DragKfCurTime = 0.0f;
    internal float _a2DragKfCurVol = 1.0f;
    internal float _a2DragKfLaneY = 0.0f;
    internal float _a2DragKfLaneH = 24.0f;

    internal string[] _a2FlatKind = new string[0];
    internal int[] _a2FlatIdx = new int[0];
    internal float[] _a2FlatY = new float[0];
    internal float[] _a2FlatH = new float[0];
    internal bool[] _a2FlatCanUp = new bool[0];
    internal bool[] _a2FlatCanDown = new bool[0];

    internal TextBox _a2InlineRenameBox;
    internal string _a2InlineRenameKind = "";
    internal int _a2InlineRenameIdx = -1;
    internal bool _a2InlineRenameIsDef = false;
    internal bool _a2InlineRenameCommitted = false;

    internal int[] _a2DirMarkerDirs = new int[0];
    internal string[] _a2DirMarkerNames = new string[0];
    internal float[] _a2DirMarkerStarts = new float[0];
    internal float[] _a2DirMarkerEnds = new float[0];
    internal string _a2TrackClipKind = "";
    internal string _a2TrackClipLabel = "";

    internal bool _a2SubTracksExpanded = true;
    internal bool _a2GroupOverlaysOpen = true;
    internal bool _a2GroupSocketsOpen = true;
    internal bool _a2GroupHitboxesOpen = true;
    internal bool _a2GroupAudioOpen = true;
    internal bool _a2GroupEventsOpen = true;
    internal bool _a2GroupScriptsOpen = true;
    internal int _a2DraggingFrameIdx = -1;
    internal int _a2DropTargetFrameIdx = -1;
    internal bool _a2FrameDragMoved = false;
    internal float _a2DragStartX = 0.0f;
    internal int _a2DragSpanKind = 0; // 0=none, 1=frameRightEdge, 2=overlay/visualSpan, 3=collider/mountSpan, 4=audioSpan, 5=event/scriptTime
    internal int _a2DragSpanRowIdx = -1;
    internal int _a2DragSpanEdge = 0; // 0=body, 1=leftEdge, 2=rightEdge
    internal float _a2DragSpanOrigStart = 0.0f;
    internal float _a2DragSpanOrigEnd = 0.0f;
    internal float _a2DragSpanAnchorTime = 0.0f;
    internal float _a2DragSpanCurStart = 0.0f;
    internal float _a2DragSpanCurEnd = 0.0f;
    internal string[] _a2ScriptMethods = new string[0];
    internal StackPanel _a2EvAddActionPopCol;
    internal Popup _a2MethodPickPopup;
    internal StackPanel _a2MethodPickList;
    internal Button _btnA2AddTrack;
    internal ContextMenu _a2AddTrackMenu;
    internal ContextMenu _a2TrackContextMenu;
    internal ContextMenu _a2MarkerContextMenu;
    internal Button _btnA2QuickAddHitbox;
    internal Button _btnA2QuickAddMount;
    internal Button _btnA2QuickAddFx;
    internal Button _btnA2QuickAddAudio;
    internal Button _btnA2QuickPasteTrack;

    // Inspector Event & Scripts form-driven + read-only RealScript preview host
    internal Border _a2EvScrHost;
    internal Button _a2EvDropdownBtn;
    internal Popup _a2EvPopup;
    internal StackPanel _a2EvPopupList;
    internal TextBlock _a2EvTriggerLbl;
    internal StackPanel _a2EvActionsPanel;
    internal TextBlock _a2EvCodePreviewText;
    internal Button _a2EvOpenScriptBtn;
    internal Button _a2EvAddEventBtn;
    internal Button _a2EvAddActionBtn;
    internal Popup _a2EvAddActionPopup;
    internal int[] _a2EvChoiceIdx = new int[0];
    internal string[] _a2EvChoiceNames = new string[0];
    internal float[] _a2EvChoiceTimes = new float[0];
    internal string[] _a2EvChoiceArgs = new string[0];
    internal int _a2EvSelectedChoiceIdx = 0;
    internal string _a2EvControllerScript = "";
    internal string _a2EvCodePreviewStr = "";
    internal int[] _a2ActIdx = new int[0];
    internal int[] _a2ActKinds = new int[0];
    internal string[] _a2ActKindNames = new string[0];
    internal string[] _a2ActNames = new string[0];
    internal string[] _a2ActEvents = new string[0];
    internal string[] _a2ActTargets = new string[0];
    internal float[] _a2ActTimes = new float[0];
    internal float[] _a2ActArgX = new float[0];
    internal float[] _a2ActArgY = new float[0];
    internal string[] _a2ActArgStr = new string[0];

    // Anim2D Left Navigator (Actor Setup / 2-Layer Animator + AnimationTree / Flat Animation Assets)
    internal string _anim2dCanvasKind = "clip";
    internal string _anim2dBreadcrumb = "";
    internal string _anim2dNavDocTitle = "";
    internal string _anim2dNavActorName = "Actor2D";
    internal int _anim2dNavActiveLayer = 0;
    internal int _anim2dNavActiveClip = 0;
    internal int _anim2dNavActiveBsState = -1;

    internal int[] _a2LayIdx = new int[0];
    internal string[] _a2LayNames = new string[0];
    internal bool[] _a2LayEnabled = new bool[0];
    internal float[] _a2LayWeights = new float[0];
    internal int[] _a2LayBlendModes = new int[0];
    internal bool[] _a2LayTreeSel = new bool[0];
    internal string[] _a2LayActiveStates = new string[0];
    internal string[] _a2LayResolvedClips = new string[0];
    internal string[] _a2LayMasks = new string[0];

    internal int[] _a2BsLayIdx = new int[0];
    internal int[] _a2BsStateIdx = new int[0];
    internal string[] _a2BsNames = new string[0];
    internal int[] _a2BsPtCounts = new int[0];
    internal string[] _a2BsParamX = new string[0];
    internal string[] _a2BsParamY = new string[0];
    internal bool[] _a2BsSel = new bool[0];

    internal int[] _a2ClipIdx = new int[0];
    internal string[] _a2ClipNames = new string[0];
    internal int[] _a2ClipFrameCnt = new int[0];
    internal float[] _a2ClipFps = new float[0];
    internal string[] _a2ClipLoop = new string[0];
    internal string[] _a2ClipUri = new string[0];
    internal float[] _a2ClipU0 = new float[0];
    internal float[] _a2ClipV0 = new float[0];
    internal float[] _a2ClipU1 = new float[0];
    internal float[] _a2ClipV1 = new float[0];
    internal bool[] _a2ClipSel = new bool[0];

    internal Grid _anim2dNavHost;
    internal StackPanel _anim2dNavBody;
    internal TextBlock _anim2dNavHeaderLabel;
    internal bool _a2NavPartTreeOpen = true;
    internal Dictionary<string, bool> _a2CollapsedBranches = new Dictionary<string, bool>();
    internal string _a2NavScriptPath = "";
    internal string _a2SelectedPartKey = "body";
    internal int[] _a2PartIdx = new int[0];
    internal int[] _a2PartParentIdx = new int[0];
    internal string[] _a2PartNames = new string[0];
    internal string[] _a2PartKinds = new string[0];
    internal string[] _a2PartMats = new string[0];
    internal bool[] _a2PartVisible = new bool[0];
    internal bool[] _a2PartLocked = new bool[0];
    internal bool[] _a2PartSel = new bool[0];
    internal ContextMenu _a2PartAddMenu;
    internal ContextMenu _a2InstantiateMenu;
    internal ContextMenu _a2NodeContextMenu;
    internal ContextMenu _a2ClipContextMenu;
    internal Button _a2BtnAddPart;
    internal Button _a2BtnInstantiateChild;
    internal Button _a2BtnHeaderSm;
    internal Button _a2BtnHeaderScript;
    internal Button _a2BtnHeaderSettings;
    internal TextBox _anim2dHierSearchBox;
    internal TreeView _anim2dNavTree;
    internal StackPanel _a2NavEmptyOverlay;
    internal Dictionary<int, bool> _a2TreeCollapsed = new Dictionary<int, bool>();
    internal Dictionary<int, TreeViewItem> _a2TreeRows;
    internal UIElement[] _a2TreeItemHeaders = new UIElement[0];
    internal int[] _a2TreeItemIds = new int[0];
    internal int _a2TreeDragCandId = -1;
    internal float _a2TreeDragStartX = 0.0f;
    internal float _a2TreeDragStartY = 0.0f;
    internal bool _a2TreeDragActive = false;
    internal int _a2TreeDropTargetId = -1;

    // Scene-mode Godot 2D Bottom Dock binding state
    internal int _sceneAnimEntityId = 0;
    internal string _sceneAnimNodeName = "";
    internal bool _sceneAnimPinned = false;
    internal bool _sceneAnimHasSprite = false;
    internal bool _sceneAnimHasPlayer = false;
    internal bool _sceneAnimHasTree = false;
    internal string _sceneAnimAtlasPath = "";
    internal string _sceneAnimCurAnim = "";
    internal string _sceneAnimSfSpec = "";
    internal string _sceneAnimApSpec = "";
    internal string _sceneAnimAtSpec = "";
    internal string[] _sceneAnimFrames = new string[0];
    internal int _sceneAnimFrame = 0;
    internal string[] _sceneAnimSliceNames = new string[0];
    internal float[] _sceneAnimSliceU0 = new float[0];
    internal float[] _sceneAnimSliceV0 = new float[0];
    internal float[] _sceneAnimSliceU1 = new float[0];
    internal float[] _sceneAnimSliceV1 = new float[0];
    internal int _sceneAnimAtlasWidth = 0;
    internal int _sceneAnimAtlasHeight = 0;
    internal ScrollViewer _sceneAnimNodePanel;
    internal StackPanel _sceneAnimNodeRows;
    internal string _sceneAnimRenderedPanelKey = "";
    internal string _a2ActiveSliceFilter = "";

    // Godot 4 Bottom 3-Tab Dock (SpriteFrames | AnimationPlayer | AnimationTree)
    internal string _a2BottomTab = "player"; // "spriteframes" | "player" | "tree"
    internal Border _anim2dBottomTabBar;
    internal Button _btnA2TabSpriteFrames;
    internal Button _btnA2TabAnimPlayer;
    internal Button _btnA2TabAnimTree;
    internal Button _btnA2PinDock;
    internal Button _btnA2TabFullscreenTree;
    internal TextBlock _a2BottomTabMetaText;

    internal TextBox _a2SliceColsBox;
    internal TextBox _a2SliceRowsBox;

    // Tab 1: SpriteFrames Editor Panel
    internal Grid _anim2dSpriteFramesPanel;
    internal TextBlock _a2SfPartLabel;
    internal TextBlock _a2SfDirBadge;
    internal StackPanel _a2SfSeqList;
    internal CustomDrawElement _a2SfGridCanvas;
    internal int _a2SfHoverIdx = -1;

    // Tab 3: Docked AnimationTree + Part Mask Panel
    internal Grid _anim2dTreeDockPanel;
    internal StackPanel _a2DockLayersList;
    internal StackPanel _a2DockStatesWrap;
    internal StackPanel _a2DockParamsList;

    // Top Stage 32-Direction Compass Pill & Popup
    internal Button _btnAnim2dCompass;
    internal Popup _anim2dCompassPopup;
    internal CustomDrawElement _anim2dCompassCanvas;

    // Bottom Tree / BlendSpace2D Live Parameters & 2-Layer Composition Strip
    internal Grid _anim2dTreeBottomStrip;
    internal StackPanel _anim2dBottomLayerBadges;
    internal StackPanel _anim2dBottomParamsRow;
    internal TextBox _anim2dBottomNewParamBox;
    internal Button _anim2dBottomNewParamKindBtn;
    internal int _anim2dBottomNewParamKind = 0;

    public void InitAnim2dAuthoringFields() {
        this._anim2dInspSlicesH = 250.0f;
        this._anim2dInspSlicesVisible = false;
        this._anim2dSlicesDrawerExpanded = false;
        this._a2AudioPeaks = new float[0];
        this._a2AudioLabel = "";
        this._a2AudioStartSec = 0.0f;
        this._mSmClipFrameCounts = new int[0];

        this._anim2dSliceReplaceMode = false;
        this._anim2dSliceSearchQuery = "";
        this._a2AtlasUri = "";
        this._a2AtlasW = 0;
        this._a2AtlasH = 0;
        this._a2SliceNames = new string[0];
        this._a2SliceU0 = new float[0];
        this._a2SliceV0 = new float[0];
        this._a2SliceU1 = new float[0];
        this._a2SliceV1 = new float[0];
        this._a2SlicePxW = new int[0];
        this._a2SlicePxH = new int[0];
        this._a2FilteredSliceIndices = new int[0];
        this._a2HoverSliceIdx = -1;

        this._a2SubTracksExpanded = true;
        this._a2GroupOverlaysOpen = true;
        this._a2GroupSocketsOpen = true;
        this._a2GroupHitboxesOpen = true;
        this._a2GroupAudioOpen = true;
        this._a2GroupEventsOpen = true;
        this._a2GroupScriptsOpen = true;
        this._a2TrackClipKind = "";
        this._a2TrackClipLabel = "";
        this._a2DraggingFrameIdx = -1;
        this._a2DropTargetFrameIdx = -1;
        this._a2FrameDragMoved = false;
        this._a2DragStartX = 0.0f;

        this._a2EvChoiceIdx = new int[0];
        this._a2EvChoiceNames = new string[0];
        this._a2EvChoiceTimes = new float[0];
        this._a2EvChoiceArgs = new string[0];
        this._a2EvSelectedChoiceIdx = 0;
        this._a2EvControllerScript = "";
        this._a2EvCodePreviewStr = "";
        this._a2ActIdx = new int[0];
        this._a2ActKinds = new int[0];
        this._a2ActKindNames = new string[0];
        this._a2ActNames = new string[0];
        this._a2ActEvents = new string[0];
        this._a2ActTargets = new string[0];
        this._a2ActTimes = new float[0];
        this._a2ActArgX = new float[0];
        this._a2ActArgY = new float[0];
        this._a2ActArgStr = new string[0];

        this._anim2dCanvasKind = "clip";
        this._anim2dBreadcrumb = "";
        this._anim2dNavDocTitle = "";
        this._anim2dNavActorName = "Actor2D";
        this._anim2dNavActiveLayer = 0;
        this._anim2dNavActiveClip = 0;
        this._anim2dNavActiveBsState = -1;
        this._anim2dBottomNewParamKind = 0;
        this._a2NavPartTreeOpen = true;
        this._a2SelectedPartKey = "body";
        this._a2BottomTab = "player";
        this._a2SfHoverIdx = -1;
        this._sceneAnimEntityId = 0;
        this._sceneAnimNodeName = "";
        this._sceneAnimPinned = false;
        this._a2ActiveSliceFilter = "";
        this.HostClearAnim2dNavigator("", "");
        this.HostClearAnim2dFrameStrip();
    }

    public void HostSetAnim2dWorkspaceMode(bool active, string canvasKind, string breadcrumb) {
        if (!active) {
            this._anim2dCanvasKind = "clip";
            this._anim2dBreadcrumb = "";
        } else {
            this._anim2dCanvasKind = (canvasKind != null && canvasKind.Length > 0) ? canvasKind : "clip";
            this._anim2dBreadcrumb = breadcrumb == null ? "" : breadcrumb;
        }
        this.RefreshMotionStageChrome();
        this.SyncAnim2dCenterStageAndDeck();
        this.RebuildAnim2dTreeBottomStrip();
    }

    public void HostClearAnim2dNavigator(string docTitle, string actorName) {
        this._anim2dNavDocTitle = docTitle == null ? "" : docTitle;
        this._anim2dNavActorName = (actorName != null && actorName.Length > 0) ? actorName : "Actor2D";
        this._a2LayIdx = new int[0];
        this._a2LayNames = new string[0];
        this._a2LayEnabled = new bool[0];
        this._a2LayWeights = new float[0];
        this._a2LayBlendModes = new int[0];
        this._a2LayTreeSel = new bool[0];
        this._a2LayActiveStates = new string[0];
        this._a2LayResolvedClips = new string[0];
        this._a2LayMasks = new string[0];

        this._a2BsLayIdx = new int[0];
        this._a2BsStateIdx = new int[0];
        this._a2BsNames = new string[0];
        this._a2BsPtCounts = new int[0];
        this._a2BsParamX = new string[0];
        this._a2BsParamY = new string[0];
        this._a2BsSel = new bool[0];

        this._a2ClipIdx = new int[0];
        this._a2ClipNames = new string[0];
        this._a2ClipFrameCnt = new int[0];
        this._a2ClipFps = new float[0];
        this._a2ClipLoop = new string[0];
        this._a2ClipUri = new string[0];
        this._a2ClipU0 = new float[0];
        this._a2ClipV0 = new float[0];
        this._a2ClipU1 = new float[0];
        this._a2ClipV1 = new float[0];
        this._a2ClipSel = new bool[0];

        this._a2PartIdx = new int[0];
        this._a2PartParentIdx = new int[0];
        this._a2PartNames = new string[0];
        this._a2PartKinds = new string[0];
        this._a2PartMats = new string[0];
        this._a2PartVisible = new bool[0];
        this._a2PartLocked = new bool[0];
        this._a2PartSel = new bool[0];
    }

    public void HostSetAnim2dNavigatorScript(string path) {
        this._a2NavScriptPath = path == null ? "" : path;
    }

    public void HostAddAnim2dNavPart(
        int partIdx,
        int parentIdx,
        string name,
        string kindStr,
        string matName,
        bool visible,
        bool locked,
        bool selected) {
        this._a2PartIdx.Push(partIdx);
        this._a2PartParentIdx.Push(parentIdx);
        this._a2PartNames.Push(name == null ? "Node" : name);
        this._a2PartKinds.Push(kindStr == null ? "AnimatedSprite2D" : kindStr);
        this._a2PartMats.Push(matName == null ? "" : matName);
        this._a2PartVisible.Push(visible);
        this._a2PartLocked.Push(locked);
        this._a2PartSel.Push(selected);
    }

    public void HostSetActiveSpriteSliceName(string sliceName) {
        this._a2ActiveSliceFilter = sliceName == null ? "" : sliceName;
        if (this._anim2dSliceGridCanvas != null) { this._anim2dSliceGridCanvas.InvalidateDraw(); }
    }

    public void HostSelectSceneAnimDockTab(string tabId) {
        this.SelectAnim2dBottomTab(tabId);
    }

    public void HostClearSceneAnimDock() {
        if (this._sceneAnimEntityId == 0) { return; }
        this._sceneAnimEntityId = 0;
        this._sceneAnimNodeName = "";
        this._sceneAnimHasSprite = false;
        this._sceneAnimHasPlayer = false;
        this._sceneAnimHasTree = false;
        this._sceneAnimSfSpec = "";
        this._sceneAnimApSpec = "";
        this._sceneAnimAtSpec = "";
        this.SyncMotionAndDeckLayout();
    }

    public void HostSetSceneAnimDockTarget(
        int entityId,
        string nodeName,
        bool hasSprite,
        bool hasPlayer,
        bool hasTree,
        string preferredTab,
        string atlasPath,
        string curAnim,
        string sfSpec,
        string apSpec,
        string atSpec,
        string frame,
        bool pinned) {
        bool targetChanged = (this._sceneAnimEntityId != entityId);
        this._sceneAnimEntityId = entityId;
        this._sceneAnimNodeName = nodeName == null ? "Node2D" : nodeName;
        this._sceneAnimHasSprite = hasSprite;
        this._sceneAnimHasPlayer = hasPlayer;
        this._sceneAnimHasTree = hasTree;
        string nextAtlas = atlasPath == null ? "" : atlasPath;
        if (nextAtlas != this._sceneAnimAtlasPath) { this._sceneAnimSliceNames = new string[0]; }
        this._sceneAnimAtlasPath = nextAtlas;
        if (nextAtlas.Length > 0 && this._a2AtlasUri == "scene_atlas://" + nextAtlas) {
            this._sceneAnimSliceNames = this._a2SliceNames;
            this._sceneAnimSliceU0 = this._a2SliceU0;
            this._sceneAnimSliceV0 = this._a2SliceV0;
            this._sceneAnimSliceU1 = this._a2SliceU1;
            this._sceneAnimSliceV1 = this._a2SliceV1;
            this._sceneAnimAtlasWidth = this._a2AtlasW;
            this._sceneAnimAtlasHeight = this._a2AtlasH;
        }
        this._sceneAnimCurAnim = curAnim == null ? "" : curAnim;
        this._sceneAnimSfSpec = sfSpec == null ? "" : sfSpec;
        this._sceneAnimApSpec = apSpec == null ? "" : apSpec;
        this._sceneAnimAtSpec = atSpec == null ? "" : atSpec;
        this._sceneAnimFrame = ParseUtil.ParseInt(frame, 0);
        this._sceneAnimPinned = pinned;
        if (targetChanged) {
            if (preferredTab == "spriteframes" || preferredTab == "player" || preferredTab == "tree") {
                this._a2BottomTab = preferredTab;
            }
        }
        this.SyncMotionAndDeckLayout();
        this.RebuildAnim2dSpriteFramesUi();
        this.RefreshAnim2dBottomTabsChrome();
    }

    public void HostAddAnim2dNavLayer(
        int layerIdx,
        string name,
        bool enabled,
        float weight,
        int blendMode,
        bool treeSelected,
        string activeStateName,
        string resolvedClipName) {
        this._a2LayIdx.Push(layerIdx);
        this._a2LayNames.Push(name == null ? "Layer" : name);
        this._a2LayEnabled.Push(enabled);
        this._a2LayWeights.Push(weight);
        this._a2LayBlendModes.Push(blendMode);
        this._a2LayTreeSel.Push(treeSelected);
        this._a2LayActiveStates.Push(activeStateName == null ? "" : activeStateName);
        this._a2LayResolvedClips.Push(resolvedClipName == null ? "" : resolvedClipName);
        this._a2LayMasks.Push("");
    }

    public void HostSetAnim2dNavLayerMask(int layerIdx, string maskCsv) {
        string m = maskCsv == null ? "" : maskCsv;
        for (int i = 0; i < this._a2LayIdx.Length; i += 1) {
            if (this._a2LayIdx[i] == layerIdx && i < this._a2LayMasks.Length) {
                this._a2LayMasks[i] = m;
                return;
            }
        }
    }

    public void HostAddAnim2dNavBlendSpace(
        int layerIdx,
        int stateIdx,
        string name,
        int pointCount,
        string paramX,
        string paramY,
        bool selected) {
        this._a2BsLayIdx.Push(layerIdx);
        this._a2BsStateIdx.Push(stateIdx);
        this._a2BsNames.Push(name == null ? "BlendSpace2D" : name);
        this._a2BsPtCounts.Push(pointCount);
        this._a2BsParamX.Push(paramX == null ? "MoveX" : paramX);
        this._a2BsParamY.Push(paramY == null ? "MoveY" : paramY);
        this._a2BsSel.Push(selected);
    }

    public void HostAddAnim2dNavClip(
        int clipIdx,
        string name,
        int frameCount,
        float fps,
        string loopMode,
        string texUri,
        float u0,
        float v0,
        float u1,
        float v1,
        bool selected) {
        this._a2ClipIdx.Push(clipIdx);
        this._a2ClipNames.Push(name == null ? "Clip" : name);
        this._a2ClipFrameCnt.Push(frameCount);
        this._a2ClipFps.Push(fps);
        this._a2ClipLoop.Push(loopMode == null ? "Loop" : loopMode);
        this._a2ClipUri.Push(texUri == null ? "" : texUri);
        this._a2ClipU0.Push(u0);
        this._a2ClipV0.Push(v0);
        this._a2ClipU1.Push(u1);
        this._a2ClipV1.Push(v1);
        this._a2ClipSel.Push(selected);
    }

    public void HostCommitAnim2dNavigator(string canvasKind, int activeLayerIdx, int activeClipIdx, int activeBsStateIdx) {
        if (canvasKind != null && canvasKind.Length > 0) {
            this._anim2dCanvasKind = canvasKind;
        }
        this._anim2dNavActiveLayer = activeLayerIdx;
        this._anim2dNavActiveClip = activeClipIdx;
        this._anim2dNavActiveBsState = activeBsStateIdx;
        this.RefreshAnim2dHeaderIconsChrome();
        this.RebuildAnim2dNavigatorUi();
        this.RebuildAnim2dSpriteFramesUi();
        this.RebuildAnim2dTreeDockUi();
        this.RebuildAnim2dTreeBottomStrip();
        this.RefreshAnim2dBottomTabsChrome();
    }

    public void HostSetAnim2dAtlasGrid(int cols, int rows) {
        if (cols > 0 && this._a2SliceColsBox != null) {
            this._a2SliceColsBox.Text = EditorMath.IntToStr(cols);
        }
        if (rows > 0 && this._a2SliceRowsBox != null) {
            this._a2SliceRowsBox.Text = EditorMath.IntToStr(rows);
        }
    }

    public void HostAddAnim2dDirMarker(int dirIdx, string name, float startSec, float endSec) {
        this._a2DirMarkerDirs.Push(dirIdx);
        this._a2DirMarkerNames.Push(name == null ? ("dir:" + EditorMath.IntToStr(dirIdx)) : name);
        this._a2DirMarkerStarts.Push(startSec);
        this._a2DirMarkerEnds.Push(endSec);
    }

    public void HostSetAnim2dTrackClipboard(string kind, string label) {
        this._a2TrackClipKind = kind == null ? "" : kind;
        this._a2TrackClipLabel = label == null ? "" : label;
        this.RefreshAnim2dBottomTabsChrome();
    }

    // -------------------------------------------------------------------------
    // Host Ingestion API (Called by StudioWorkbenchSession.cpp)
    // -------------------------------------------------------------------------
    public void HostClearAnim2dAtlasSlices() {
        this.CancelAnim2dAtlasSelection();
        this._a2ActiveSliceFilter = "";
        this._a2SliceNames = new string[0];
        this._a2SliceU0 = new float[0];
        this._a2SliceV0 = new float[0];
        this._a2SliceU1 = new float[0];
        this._a2SliceV1 = new float[0];
        this._a2SlicePxW = new int[0];
        this._a2SlicePxH = new int[0];
        this._a2FilteredSliceIndices = new int[0];
        this._a2HoverSliceIdx = -1;
    }

    public void HostSetAnim2dAtlasMultiSelect(bool enabled) {
        this._a2AtlasMultiSelect = enabled;
        if (this._anim2dBtnReplaceMode != null) {
            this._anim2dBtnReplaceMode.SetToolTip(this.BpLoc("TipAtlasSliceSelection",
                "Click a slice to apply the displayed mode. In Clips, drop on a frame to replace it, or on + to append.",
                "单击切片按当前模式立即处理。在动画片段中，拖到已有帧会替换，拖到 + 会追加。"));
            this.RefreshAnim2dDrawerChrome();
        }
    }

    public void HostAddAnim2dAtlasSlice(string name, float u0, float v0, float u1, float v1, int pxW, int pxH) {
        this._a2SliceNames.Push(name == null ? "" : name);
        this._a2SliceU0.Push(u0);
        this._a2SliceV0.Push(v0);
        this._a2SliceU1.Push(u1);
        this._a2SliceV1.Push(v1);
        this._a2SlicePxW.Push(pxW);
        this._a2SlicePxH.Push(pxH);
    }

    public void HostCommitAnim2dAtlasSlices(string atlasUri, int texW, int texH) {
        this._a2AtlasUri = atlasUri == null ? "" : atlasUri;
        this._a2AtlasW = texW;
        this._a2AtlasH = texH;
        this.RebuildFilteredAnim2dSlices();
        this.RefreshAnim2dDrawerChrome();
        this.RefreshAnim2dBottomTabsChrome();
    }

    public void HostClearAnim2dFrameStrip() {
        this._a2FrameSliceNames = new string[0];
        this._a2FrameStartSec = new float[0];
        this._a2FrameDurSec = new float[0];
        this._a2FrameU0 = new float[0];
        this._a2FrameV0 = new float[0];
        this._a2FrameU1 = new float[0];
        this._a2FrameV1 = new float[0];
        this._a2FrameSelected = new bool[0];
        this._a2FrameUris = new string[0];
        this._a2FrameSockCount = new int[0];

        this._a2ColIdx = new int[0];
        this._a2ColNames = new string[0];
        this._a2ColRoles = new int[0];
        this._a2ColStartSec = new float[0];
        this._a2ColEndSec = new float[0];
        this._a2ColClipSpec = new bool[0];
        this._a2ColByDir = new bool[0];
        this._a2ColIsKeyDir = new bool[0];
        this._a2ColHasEquip = new bool[0];
        this._a2ColEquipName = new string[0];
        this._a2ColSelected = new bool[0];

        this._a2VtIdx = new int[0];
        this._a2VtName = new string[0];
        this._a2VtSlot = new string[0];
        this._a2VtAttach = new string[0];
        this._a2VtBlend = new int[0];
        this._a2VtHasSkin = new bool[0];
        this._a2VtVisible = new bool[0];
        this._a2VtLocked = new bool[0];
        this._a2VtSelected = new bool[0];

        this._a2VfTrackIdx = new int[0];
        this._a2VfFrameIdx = new int[0];
        this._a2VfSlice = new string[0];
        this._a2VfStartSec = new float[0];
        this._a2VfDurSec = new float[0];
        this._a2VfU0 = new float[0];
        this._a2VfV0 = new float[0];
        this._a2VfU1 = new float[0];
        this._a2VfV1 = new float[0];
        this._a2VfSelected = new bool[0];
        this._a2VfUri = new string[0];
        this._a2VfTexW = new int[0];
        this._a2VfTexH = new int[0];
        this._a2VfHasDirOv = new bool[0];
        this._a2VfFlipX = new bool[0];

        this._a2AudWaveTrackIdx = new int[0];
        this._a2AudWaveStart = new int[0];
        this._a2AudWaveCount = new int[0];
        this._a2AudWavePeaks = new float[0];
        this._a2AudioSelFlags = new bool[0];

        this._a2SockNames = new string[0];
        this._a2SockFrameIdx = new int[0];
        this._a2SockStartSec = new float[0];
        this._a2SockDurSec = new float[0];

        this._a2OvIdx = new int[0];
        this._a2OvNames = new string[0];
        this._a2OvSockets = new string[0];
        this._a2OvStartSec = new float[0];
        this._a2OvEndSec = new float[0];
        this._a2OvVisible = new bool[0];

        this._a2SaIdx = new int[0];
        this._a2SaTimeSec = new float[0];
        this._a2SaDurSec = new float[0];
        this._a2SaKinds = new int[0];
        this._a2SaNames = new string[0];
        this._a2SaPills = new string[0];
        this._a2SaTargets = new string[0];
        this._a2SaEvents = new string[0];
        this._a2SaPerSeg = new bool[0];
        this._a2PrimaryTrackName = "Body";
        this._a2HasPrimaryTrack = true;
        this._a2PrimaryVisible = true;
        this._a2PrimaryLocked = false;

        this._a2OvVisibleFlags = new bool[0];
        this._a2OvLockedFlags = new bool[0];
        this._a2ColVisibleFlags = new bool[0];
        this._a2ColLockedFlags = new bool[0];
        this._a2SaVisibleFlags = new bool[0];
        this._a2SaLockedFlags = new bool[0];
        this._a2AudioBaseVol = new float[0];
        this._a2EvVisibleFlags = new bool[0];
        this._a2EvLockedFlags = new bool[0];

        this._a2KfKind = new string[0];
        this._a2KfRowIdx = new int[0];
        this._a2KfIsDef = new bool[0];
        this._a2KfLocalIdx = new int[0];
        this._a2KfTime = new float[0];
        this._a2KfInterp = new int[0];
        this._a2KfX = new float[0];
        this._a2KfY = new float[0];
        this._a2KfRot = new float[0];
        this._a2KfVol = new float[0];
        this._a2KfSel = new bool[0];

        this._a2DirMarkerDirs = new int[0];
        this._a2DirMarkerNames = new string[0];
        this._a2DirMarkerStarts = new float[0];
        this._a2DirMarkerEnds = new float[0];
    }

    public void HostAddAnim2dFrameCard(
        int frameIdx,
        string sliceName,
        float startSec,
        float durSec,
        float u0,
        float v0,
        float u1,
        float v1,
        bool selected,
        string texUri,
        int sockCount) {
        this._a2FrameSliceNames.Push(sliceName == null ? "" : sliceName);
        this._a2FrameStartSec.Push(startSec);
        this._a2FrameDurSec.Push(durSec > 0.001f ? durSec : 0.08f);
        this._a2FrameU0.Push(u0);
        this._a2FrameV0.Push(v0);
        this._a2FrameU1.Push(u1);
        this._a2FrameV1.Push(v1);
        this._a2FrameSelected.Push(selected);
        this._a2FrameUris.Push(texUri == null ? "" : texUri);
        this._a2FrameSockCount.Push(sockCount);
    }

    public void HostAddAnim2dOverlaySpan(int ovIdx, string name, string socketName, float startSec, float endSec, bool visible) {
        this._a2OvIdx.Push(ovIdx);
        this._a2OvNames.Push(name == null ? "fx_overlay" : name);
        this._a2OvSockets.Push(socketName == null ? "" : socketName);
        this._a2OvStartSec.Push(startSec);
        this._a2OvEndSec.Push(endSec);
        this._a2OvVisible.Push(visible);
    }

    public void HostAddAnim2dColliderSpan(int colIdx, string name, int role, float startSec, float endSec, bool clipSpecific) {
        this._a2ColIdx.Push(colIdx);
        this._a2ColNames.Push(name == null ? "" : name);
        this._a2ColRoles.Push(role);
        this._a2ColStartSec.Push(startSec);
        this._a2ColEndSec.Push(endSec);
        this._a2ColClipSpec.Push(clipSpecific);
    }

    public void HostAddAnim2dVisualTrack(
        int vi,
        string name,
        string slotName,
        string attachMount,
        int blendMode,
        bool hasSkin,
        bool visible,
        bool locked,
        bool selected) {
        this._a2VtIdx.Push(vi);
        this._a2VtName.Push((name != null && name.Length > 0) ? name : ("Visual_" + EditorMath.IntToStr(vi)));
        this._a2VtSlot.Push(slotName == null ? "" : slotName);
        this._a2VtAttach.Push(attachMount == null ? "" : attachMount);
        this._a2VtBlend.Push(blendMode);
        this._a2VtHasSkin.Push(hasSkin);
        this._a2VtVisible.Push(visible);
        this._a2VtLocked.Push(locked);
        this._a2VtSelected.Push(selected);
    }

    public void HostAddAnim2dVisualFrameCard(
        int vi,
        int frameIdx,
        string sliceName,
        float startSec,
        float durSec,
        float u0,
        float v0,
        float u1,
        float v1,
        bool selected,
        string texUri,
        int texW,
        int texH,
        bool hasDirOv,
        bool flipX) {
        this._a2VfTrackIdx.Push(vi);
        this._a2VfFrameIdx.Push(frameIdx);
        this._a2VfSlice.Push(sliceName == null ? "" : sliceName);
        this._a2VfStartSec.Push(startSec);
        this._a2VfDurSec.Push(durSec > 0.001f ? durSec : 0.08f);
        this._a2VfU0.Push(u0);
        this._a2VfV0.Push(v0);
        this._a2VfU1.Push(u1);
        this._a2VfV1.Push(v1);
        this._a2VfSelected.Push(selected);
        this._a2VfUri.Push(texUri == null ? "" : texUri);
        this._a2VfTexW.Push(texW);
        this._a2VfTexH.Push(texH);
        this._a2VfHasDirOv.Push(hasDirOv);
        this._a2VfFlipX.Push(flipX);
    }

    public void HostAddAnim2dMountMeta(int mi, bool byDir, bool isKeyDir, bool hasEquip, string equipName, bool selected) {
        while (this._a2ColByDir.Length <= mi) { this._a2ColByDir.Push(false); }
        while (this._a2ColIsKeyDir.Length <= mi) { this._a2ColIsKeyDir.Push(false); }
        while (this._a2ColHasEquip.Length <= mi) { this._a2ColHasEquip.Push(false); }
        while (this._a2ColEquipName.Length <= mi) { this._a2ColEquipName.Push(""); }
        while (this._a2ColSelected.Length <= mi) { this._a2ColSelected.Push(false); }
        if (mi >= 0) {
            this._a2ColByDir[mi] = byDir;
            this._a2ColIsKeyDir[mi] = isKeyDir;
            this._a2ColHasEquip[mi] = hasEquip;
            this._a2ColEquipName[mi] = equipName == null ? "" : equipName;
            this._a2ColSelected[mi] = selected;
        }
    }

    public void HostSetAnim2dAudioTrackWaveform(int ai, string peaksCsv, bool selected) {
        int startOff = this._a2AudWavePeaks.Length;
        int cnt = 0;
        if (peaksCsv != null && peaksCsv.Length > 0) {
            string[] parts = peaksCsv.Split(",");
            for (int i = 0; i < parts.Length; i += 1) {
                this._a2AudWavePeaks.Push(ParseUtil.ParseFloat(parts[i], 0.0f));
                cnt += 1;
            }
        }
        this._a2AudWaveTrackIdx.Push(ai);
        this._a2AudWaveStart.Push(startOff);
        this._a2AudWaveCount.Push(cnt);
        while (this._a2AudioSelFlags.Length <= ai) { this._a2AudioSelFlags.Push(false); }
        if (ai >= 0) {
            this._a2AudioSelFlags[ai] = selected;
        }
    }

    public void HostSetAnim2dSelectedTrack(string focusKind, int focusIdx) {
        this._a2SelFocusKind = focusKind == null ? "" : focusKind;
        this._a2SelFocusIdx = focusIdx;
    }

    public void HostSetAnim2dAtlasMeta(string fileName, float ppu, int cols, int rows) {
        this._a2AtlasFileName = fileName == null ? "" : fileName;
        this._a2AtlasPpu = ppu > 0.5f ? ppu : 32.0f;
        this._a2AtlasGridCols = cols;
        this._a2AtlasGridRows = rows;
        this.RefreshAnim2dDrawerChrome();
    }

    public void HostSetAnim2dScriptMethods(string methodsPipe) {
        this._a2ScriptMethods = new string[0];
        if (methodsPipe != null && methodsPipe.Length > 0) {
            string[] parts = methodsPipe.Split("|");
            for (int i = 0; i < parts.Length; i += 1) {
                string m = parts[i] == null ? "" : parts[i].Trim();
                if (m.Length > 0) {
                    this._a2ScriptMethods.Push(m);
                }
            }
        }
    }

    public void HostAddAnim2dSocketMark(string name, int frameIdx, float startSec, float durSec) {
        this._a2SockNames.Push(name == null ? "" : name);
        this._a2SockFrameIdx.Push(frameIdx);
        this._a2SockStartSec.Push(startSec);
        this._a2SockDurSec.Push(durSec);
    }

    public void HostSetAnim2dPrimaryTrackName(string name) {
        this._a2HasPrimaryTrack = (name != null && name.Length > 0);
        this._a2PrimaryTrackName = this._a2HasPrimaryTrack ? name : "Body";
    }

    public void HostSetAnim2dPrimaryState(bool visible, bool locked) {
        this._a2PrimaryVisible = visible;
        this._a2PrimaryLocked = locked;
    }

    public void HostAddAnim2dTrackKeyframe(
        string kind,
        int rowIdx,
        bool isDefCol,
        int kfIdx,
        float timeSec,
        int interpKind,
        float x,
        float y,
        float rotDeg,
        float volume,
        bool selected) {
        this._a2KfKind.Push(kind == null ? "body" : kind);
        this._a2KfRowIdx.Push(rowIdx);
        this._a2KfIsDef.Push(isDefCol);
        this._a2KfLocalIdx.Push(kfIdx);
        this._a2KfTime.Push(timeSec);
        this._a2KfInterp.Push(interpKind);
        this._a2KfX.Push(x);
        this._a2KfY.Push(y);
        this._a2KfRot.Push(rotDeg);
        this._a2KfVol.Push(volume);
        this._a2KfSel.Push(selected);
        if (selected) {
            this._a2DefaultKfInterp = (interpKind == 1) ? 1 : 0;
        }
    }

    public void HostSetAnim2dTrackFlags(string kind, int rawIdx, bool visible, bool locked) {
        if (kind == "visual" || kind == "overlay") {
            for (int oi = 0; oi < this._a2OvIdx.Length; oi += 1) {
                if (this._a2OvIdx[oi] == rawIdx) {
                    while (this._a2OvVisibleFlags.Length <= oi) { this._a2OvVisibleFlags.Push(true); }
                    while (this._a2OvLockedFlags.Length <= oi) { this._a2OvLockedFlags.Push(false); }
                    this._a2OvVisibleFlags[oi] = visible;
                    this._a2OvLockedFlags[oi] = locked;
                }
            }
        } else if (kind == "mount" || kind == "collider" || kind == "collider_def") {
            bool wantClipSpec = (kind != "collider_def");
            for (int ci = 0; ci < this._a2ColIdx.Length; ci += 1) {
                bool isCs = (ci < this._a2ColClipSpec.Length) ? this._a2ColClipSpec[ci] : true;
                if (this._a2ColIdx[ci] == rawIdx && (kind == "mount" || isCs == wantClipSpec)) {
                    while (this._a2ColVisibleFlags.Length <= ci) { this._a2ColVisibleFlags.Push(true); }
                    while (this._a2ColLockedFlags.Length <= ci) { this._a2ColLockedFlags.Push(false); }
                    this._a2ColVisibleFlags[ci] = visible;
                    this._a2ColLockedFlags[ci] = locked;
                }
            }
        } else if (kind == "audio" || kind == "window" || kind == "script") {
            int wantK = (kind == "audio") ? 0 : 1;
            for (int sai = 0; sai < this._a2SaIdx.Length; sai += 1) {
                int sk = (sai < this._a2SaKinds.Length) ? this._a2SaKinds[sai] : 0;
                if (this._a2SaIdx[sai] == rawIdx && sk == wantK) {
                    while (this._a2SaVisibleFlags.Length <= sai) { this._a2SaVisibleFlags.Push(true); }
                    while (this._a2SaLockedFlags.Length <= sai) { this._a2SaLockedFlags.Push(false); }
                    this._a2SaVisibleFlags[sai] = visible;
                    this._a2SaLockedFlags[sai] = locked;
                }
            }
        } else if (kind == "event") {
            while (this._a2EvVisibleFlags.Length <= rawIdx) { this._a2EvVisibleFlags.Push(true); }
            while (this._a2EvLockedFlags.Length <= rawIdx) { this._a2EvLockedFlags.Push(false); }
            if (rawIdx >= 0) {
                this._a2EvVisibleFlags[rawIdx] = visible;
                this._a2EvLockedFlags[rawIdx] = locked;
            }
        }
    }

    public void HostSetAnim2dAudioBaseVolume(int sai, float volume) {
        for (int i = 0; i < this._a2SaIdx.Length; i += 1) {
            int sk = (i < this._a2SaKinds.Length) ? this._a2SaKinds[i] : 0;
            if (sk == 0 && this._a2SaIdx[i] == sai) {
                while (this._a2AudioBaseVol.Length <= i) { this._a2AudioBaseVol.Push(1.0f); }
                this._a2AudioBaseVol[i] = volume;
            }
        }
    }

    public void HostSetAnim2dPlaybackState(int loopMode, float speed, string markerPlayName, float markerStartSec, float markerEndSec) {
        this._a2PlaybackLoop = loopMode;
        this._a2PlaybackSpeed = speed > 0.05f ? speed : 1.0f;
        string nextMirror = markerPlayName == null ? "" : markerPlayName;
        bool mirrorChanged = (nextMirror != this._a2MarkerPlayName);
        this._a2MarkerPlayName = nextMirror;
        this._a2MarkerPlayStart = markerStartSec;
        this._a2MarkerPlayEnd = markerEndSec;
        if (mirrorChanged) {
            this.RefreshMotionStageChrome();
        }
    }

    public void HostAddAnim2dScriptAction(int saIdx, float timeSec, float durSec, int kind, string trackName, string pillLabel, string target, string eventName, bool perSegment) {
        this._a2SaIdx.Push(saIdx);
        this._a2SaTimeSec.Push(timeSec);
        this._a2SaDurSec.Push(durSec > 0.02f ? durSec : 0.25f);
        this._a2SaKinds.Push(kind);
        this._a2SaNames.Push((trackName != null && trackName.Length > 0) ? trackName : (pillLabel == null ? "Action" : pillLabel));
        this._a2SaPills.Push(pillLabel == null ? "Action()" : pillLabel);
        this._a2SaTargets.Push(target == null ? "" : target);
        this._a2SaEvents.Push(eventName == null ? "" : eventName);
        this._a2SaPerSeg.Push(perSegment);
    }

    public void HostSetAnim2dAudioWaveform(string peaksCsv, string audioLabel, float startSec) {
        this._a2AudioPeaks = new float[0];
        this._a2AudioLabel = audioLabel == null ? "" : audioLabel;
        this._a2AudioStartSec = startSec;
        if (peaksCsv != null && peaksCsv.Length > 0) {
            string[] parts = peaksCsv.Split(",");
            for (int i = 0; i < parts.Length; i += 1) {
                this._a2AudioPeaks.Push(ParseUtil.ParseFloat(parts[i], 0.0f));
            }
        }
        if (this._anim2dAudioWaveCanvas != null) {
            this._anim2dAudioWaveCanvas.InvalidateDraw();
        }
    }

    public void HostCommitAnim2dFrameStrip() {
        this.RefreshInspectorClipsPickerLabel();
        if (this._animTimelineDopeCanvas != null) {
            this._animTimelineDopeCanvas.InvalidateDraw();
        }
        if (this._anim2dAudioWaveCanvas != null) {
            this._anim2dAudioWaveCanvas.InvalidateDraw();
        }
        this.RebuildAnim2dSpriteFramesUi();
        if (this._anim2dSliceGridCanvas != null) {
            this._anim2dSliceGridCanvas.InvalidateDraw();
        }
        this.RefreshAnim2dBottomTabsChrome();
    }

    public void HostSetMotionClipFrameCounts(string countsPipe) {
        this._mSmClipFrameCounts = new int[0];
        if (countsPipe != null && countsPipe.Length > 0) {
            string[] parts = countsPipe.Split("|");
            for (int i = 0; i < parts.Length; i += 1) {
                this._mSmClipFrameCounts.Push(ParseUtil.ParseInt(parts[i], 0));
            }
        }
        this.RefreshInspectorClipsPickerLabel();
    }

    internal string FormatClipDisplayLabel(int clipIdx, string fallback) {
        if (clipIdx < 0 || clipIdx >= this._mSmClipNames.Length) {
            return (fallback != null && fallback.Length > 0) ? fallback : "Clip";
        }
        string cname = this._mSmClipNames[clipIdx];
        string grp = (clipIdx < this._mSmClipGroups.Length && this._mSmClipGroups[clipIdx] != null && this._mSmClipGroups[clipIdx].Length > 0)
            ? (this._mSmClipGroups[clipIdx] + " / ")
            : "";
        int frameCnt = (clipIdx < this._mSmClipFrameCounts.Length) ? this._mSmClipFrameCounts[clipIdx] : 0;
        if (this._motionAnim2dActive && frameCnt > 0) {
            return grp + cname + " [" + EditorMath.IntToStr(frameCnt) + "f]";
        }
        if (clipIdx < this._mSmClipFps.Length && this._mSmClipFps[clipIdx] > 0.5f) {
            return grp + cname + " (" + EditorMath.IntToStr(EditorMath.RoundToInt(this._mSmClipFps[clipIdx])) + "fps)";
        }
        return grp + cname;
    }

    internal void BuildGroupedClipPopupContent(
        StackPanel targetList,
        Popup targetPopup,
        bool showDeletePerRow,
        bool includeNoneOption,
        int selectedIdx,
        bool isStateClipBind) {
        if (targetList == null) { return; }
        this.ClearPanelChildrenSafely(targetList);
        var self = this;

        if (includeNoneOption) {
            var noneBtn = new Button();
            noneBtn.Height = 22.0f;
            noneBtn.MinWidth = 160.0f;
            noneBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            noneBtn.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
            noneBtn.SetContent((selectedIdx < 0 ? "● " : "  ") + "<None>");
            this.StyleFlatButton(noneBtn);
            noneBtn.Click += (object s, RoutedEventArgs e) => {
                if (targetPopup != null) { targetPopup.IsOpen = false; }
                string enc = self.EncodePayloadPair("propPath", "MotionState/Clip")
                           + self.EncodePayloadPair("valueKind", "int")
                           + self.EncodePayloadPair("intVal", "-1");
                self.DispatchCommand("commit_prop", enc);
            };
            targetList.AddChild(noneBtn);
        }

        string[] groupOrder = new string[0];
        bool hasUngrouped = false;
        for (int i = 0; i < this._mSmClipNames.Length; i += 1) {
            string grp = (i < this._mSmClipGroups.Length && this._mSmClipGroups[i] != null) ? this._mSmClipGroups[i].Trim() : "";
            if (grp.Length == 0) {
                hasUngrouped = true;
            } else {
                bool exists = false;
                for (int gi = 0; gi < groupOrder.Length; gi += 1) {
                    if (groupOrder[gi] == grp) { exists = true; break; }
                }
                if (!exists) { groupOrder.Push(grp); }
            }
        }

        int n = this._mSmClipNames.Length;
        if (n == 0) {
            var emptyLbl = new TextBlock("No Clips");
            emptyLbl.FontSize = 11.0f;
            emptyLbl.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
            this.BindThemeForeground(emptyLbl, "Theme.TextMuted");
            targetList.AddChild(emptyLbl);
            return;
        }

        int bucketCount = (groupOrder.Length == 0) ? 1 : (groupOrder.Length + (hasUngrouped ? 1 : 0));
        for (int bi = 0; bi < bucketCount; bi += 1) {
            string targetGroup = "";
            if (groupOrder.Length > 0) {
                targetGroup = bi < groupOrder.Length ? groupOrder[bi] : "";
                var hdr = new TextBlock(targetGroup.Length > 0 ? targetGroup : "General");
                hdr.FontSize = 10.0f;
                hdr.FontWeight = "Bold";
                hdr.Margin = new Thickness(6.0f, bi > 0 ? 5.0f : 2.0f, 6.0f, 2.0f);
                this.BindThemeForeground(hdr, "Theme.TextMuted");
                targetList.AddChild(hdr);
            }

            for (int i = 0; i < n; i += 1) {
                if (groupOrder.Length > 0) {
                    string cg = (i < this._mSmClipGroups.Length && this._mSmClipGroups[i] != null) ? this._mSmClipGroups[i].Trim() : "";
                    if (cg != targetGroup) { continue; }
                }
                int ci = i;
                string cname = this._mSmClipNames[i];
                int frameCnt = (i < this._mSmClipFrameCounts.Length) ? this._mSmClipFrameCounts[i] : 0;
                string metaTag = (this._motionAnim2dActive && frameCnt > 0)
                    ? ("  [" + EditorMath.IntToStr(frameCnt) + "f]")
                    : ((i < this._mSmClipFps.Length && this._mSmClipFps[i] > 0.5f)
                        ? ("  (" + EditorMath.IntToStr(EditorMath.RoundToInt(this._mSmClipFps[i])) + "fps)")
                        : "");
                bool isSel = (ci == selectedIdx);

                var rowGrid = new Grid();
                rowGrid.SetColumnDefinitions(showDeletePerRow && n > 1 ? "*,Auto" : "*");
                rowGrid.ColumnSpacing = 2.0f;

                var b = new Button();
                b.Height = 22.0f;
                b.MinWidth = 148.0f;
                b.HorizontalAlignment = HorizontalAlignment.Stretch;
                b.HorizontalContentAlignment = HorizontalAlignment.Left;
                b.Padding = new Thickness(groupOrder.Length > 0 ? 14.0f : 8.0f, 0.0f, 8.0f, 0.0f);
                b.SetContent((isSel ? "● " : "  ") + cname + metaTag);
                if (isSel) {
                    this.BindThemeBackground(b, "Theme.BgSelected");
                    this.BindThemeForeground(b, "Theme.TextPrimary");
                    this.MarkButtonLocalChrome(b);
                } else {
                    this.StyleFlatButton(b);
                }
                b.Click += (object s, RoutedEventArgs e) => {
                    if (targetPopup != null) { targetPopup.IsOpen = false; }
                    if (isStateClipBind) {
                        string enc = self.EncodePayloadPair("propPath", "MotionState/Clip")
                                   + self.EncodePayloadPair("valueKind", "int")
                                   + self.EncodePayloadPair("intVal", EditorMath.IntToStr(ci));
                        self.DispatchCommand("commit_prop", enc);
                    } else {
                        string enc = self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(ci))
                                   + self.EncodePayloadPair("floatVal", self.FloatToStr((float)ci));
                        self.DispatchCommand("motion_select_clip", enc);
                    }
                };
                UIElement.SetGridColumn(b, 0);
                rowGrid.AddChild(b);

                if (showDeletePerRow && n > 1) {
                    var rmBtn = new Button();
                    rmBtn.Width = 20.0f;
                    rmBtn.Height = 22.0f;
                    rmBtn.Padding = new Thickness(0.0f);
                    rmBtn.FontSize = 11.0f;
                    rmBtn.SetContent("×");
                    rmBtn.SetToolTip(this.BpLoc("MenuDeleteClip", "Delete Clip", "删除片段"));
                    this.StyleFlatButton(rmBtn);
                    this.BindThemeForeground(rmBtn, "Theme.Danger");
                    rmBtn.Click += (object ds, RoutedEventArgs de) => {
                        if (targetPopup != null) { targetPopup.IsOpen = false; }
                        self.DispatchCommand("motion_remove_clip", self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(ci)));
                    };
                    UIElement.SetGridColumn(rmBtn, 1);
                    rowGrid.AddChild(rmBtn);
                }

                targetList.AddChild(rowGrid);
            }
        }
    }

    internal void EnsureInspectorClipsPickerBuilt() {
        if (this._inspClipPickerRow != null) { return; }
        var self = this;

        var row = new Grid();
        row.Name = "InspClipPickerRow";
        row.SetColumnDefinitions("*,Auto,Auto");
        row.ColumnSpacing = 3.0f;

        this._inspClipDropdownBtn = this.MakeDropdownButton("Clip", "Select Active Animation Clip", "Theme.BgInput", "Theme.TextPrimary");
        this._inspClipDropdownBtn.Height = 22.0f;
        this._inspClipDropdownBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
        UIElement.SetGridColumn(this._inspClipDropdownBtn, 0);

        this._inspClipPopup = new Popup();
        this._inspClipPopup.PlacementTarget = this._inspClipDropdownBtn;
        this._inspClipPopup.Placement = "Bottom";
        this._inspClipPopup.StaysOpen = false;

        var popBox = new Border();
        popBox.Padding = new Thickness(4.0f);
        this.StyleFloatingOverlaySurface(popBox, 6.0f);

        var popScroll = new ScrollViewer();
        popScroll.MaxHeight = 280.0f;
        popScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        popScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;

        this._inspClipPopupList = new StackPanel();
        this._inspClipPopupList.Orientation = Orientation.Vertical;
        this._inspClipPopupList.Spacing = 2.0f;
        popScroll.Content = this._inspClipPopupList;
        popBox.Child = popScroll;
        this._inspClipPopup.Child = popBox;

        this._inspClipDropdownBtn.Click += (object s, RoutedEventArgs e) => {
            if (self._inspClipPopup != null && self._inspClipPopupList != null) {
                self.BuildGroupedClipPopupContent(self._inspClipPopupList, self._inspClipPopup, true, false, self._mSmActiveClipIdx, false);
                self._inspClipPopup.IsOpen = !self._inspClipPopup.IsOpen;
            }
        };

        this._inspClipAddBtn = new Button();
        this._inspClipAddBtn.Height = 22.0f;
        this._inspClipAddBtn.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._inspClipAddBtn.SetContent(this.LocText("BtnMotionAddClip", "+Clip"));
        this._inspClipAddBtn.SetToolTip(this.LocText("TipAddClip", "Add New Animation Clip"));
        this.StyleFlatButton(this._inspClipAddBtn);
        this._inspClipAddBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_clip", "");
        };
        UIElement.SetGridColumn(this._inspClipAddBtn, 1);

        this._inspClipDelBtn = new Button();
        this._inspClipDelBtn.Width = 22.0f;
        this._inspClipDelBtn.Height = 22.0f;
        this._inspClipDelBtn.Padding = new Thickness(0.0f);
        this._inspClipDelBtn.FontSize = 11.5f;
        this._inspClipDelBtn.SetContent("×");
        this._inspClipDelBtn.SetToolTip(this.BpLoc("MenuDeleteActiveClip", "Delete Active Clip", "删除当前片段"));
        this.StyleFlatButton(this._inspClipDelBtn);
        this.BindThemeForeground(this._inspClipDelBtn, "Theme.Danger");
        this._inspClipDelBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_remove_clip", "");
        };
        UIElement.SetGridColumn(this._inspClipDelBtn, 2);

        row.AddChild(this._inspClipDropdownBtn);
        row.AddChild(this._inspClipAddBtn);
        row.AddChild(this._inspClipDelBtn);
        this._inspClipPickerRow = row;
    }

    internal void RefreshInspectorClipsPickerLabel() {
        if (this._inspClipDropdownBtn != null) {
            string lbl = this.FormatClipDisplayLabel(this._mSmActiveClipIdx, "No Clip");
            this.SetDropdownButtonLabel(this._inspClipDropdownBtn, lbl, "Theme.TextPrimary");
        }
        if (this._inspClipAddBtn != null) {
            this._inspClipAddBtn.SetContent(this.LocText("BtnMotionAddClip", "+Clip"));
        }
        if (this._inspClipDelBtn != null) {
            this._inspClipDelBtn.Visibility = (this._mSmClipNames.Length > 1) ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void HostSyncInspectorClipsPicker() {
        if (this.EntityInspector == null) { return; }
        this.EnsureInspectorClipsPickerBuilt();
        this.RefreshInspectorClipsPickerLabel();
        UIElement cont = this.EntityInspector.GetCustomHostContainer("anim_clips_picker");
        UIElement curChild = (cont is Border) ? ((cont as Border).Child as UIElement) : null;
        if (!this.IsSameElement(curChild, this._inspClipPickerRow)) {
            this.EntityInspector.SetCustomHostContent("anim_clips_picker", this._inspClipPickerRow);
        }
    }

    // -------------------------------------------------------------------------
    // Inspector Bottom Atlas Slice Picker Host
    // -------------------------------------------------------------------------
    internal Border BuildAnim2dInspectorSlicesHost() {
        var self = this;
        var host = new Border();
        host.Name = "Anim2dInspectorSlicesHost";
        host.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        host.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(host, "Theme.BgPanel");
        this.BindThemeBorder(host, "Theme.Border");

        var grid = new Grid();
        grid.SetRowDefinitions("Auto,*");

        // Row 0: Collapsible Atlas Slices Header + Search
        var sliceHdr = new Border();
        sliceHdr.Padding = new Thickness(8.0f, 3.0f, 6.0f, 3.0f);
        sliceHdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(sliceHdr, "Theme.BgHeader");
        this.BindThemeBorder(sliceHdr, "Theme.Border");
        UIElement.SetGridRow(sliceHdr, 0);

        var sliceHdrStack = new StackPanel();
        sliceHdrStack.Orientation = Orientation.Vertical;
        sliceHdrStack.Spacing = 4.0f;

        var sliceTopRow = new Grid();
        sliceTopRow.SetColumnDefinitions("*,Auto,Auto");

        this._anim2dBtnToggleSlicesDrawer = new Button();
        this._anim2dBtnToggleSlicesDrawer.Height = 20.0f;
        this._anim2dBtnToggleSlicesDrawer.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._anim2dBtnToggleSlicesDrawer.HorizontalContentAlignment = HorizontalAlignment.Left;
        this._anim2dBtnToggleSlicesDrawer.Padding = new Thickness(2.0f, 0.0f, 4.0f, 0.0f);
        this.StyleFlatButton(this._anim2dBtnToggleSlicesDrawer);
        this._anim2dHdrSlicesText = new TextBlock();
        this._anim2dHdrSlicesText.Text = "▸ " + this.LocText("HdrAtlasSlices", "Atlas Slices");
        this._anim2dHdrSlicesText.FontSize = 11.5f;
        this._anim2dHdrSlicesText.FontWeight = "SemiBold";
        this._anim2dHdrSlicesText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._anim2dHdrSlicesText, "Theme.TextPrimary");
        this._anim2dBtnToggleSlicesDrawer.SetContent(this._anim2dHdrSlicesText);
        this._anim2dBtnToggleSlicesDrawer.Click += (object s, RoutedEventArgs e) => {
            self._anim2dSlicesDrawerExpanded = !self._anim2dSlicesDrawerExpanded;
            self.ApplyInspectorMotionRowDefinitions();
            self.RefreshAnim2dDrawerChrome();
        };
        UIElement.SetGridColumn(this._anim2dBtnToggleSlicesDrawer, 0);

        this._anim2dAtlasSummaryText = new TextBlock();
        this._anim2dAtlasSummaryText.Text = "0";
        this._anim2dAtlasSummaryText.FontSize = 10.5f;
        this._anim2dAtlasSummaryText.VerticalAlignment = VerticalAlignment.Center;
        this._anim2dAtlasSummaryText.Margin = new Thickness(4.0f, 0.0f, 6.0f, 0.0f);
        this.BindThemeForeground(this._anim2dAtlasSummaryText, "Theme.TextMuted");
        UIElement.SetGridColumn(this._anim2dAtlasSummaryText, 1);

        this._anim2dBtnReplaceMode = new Button();
        this._anim2dBtnReplaceMode.Height = 20.0f;
        this._anim2dBtnReplaceMode.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._anim2dBtnReplaceMode.SetContent(this.LocText("BtnSliceAppend", "Click: Append"));
        this._anim2dBtnReplaceMode.SetToolTip(this.LocText("TipClickSliceAppend", "Click slice to append frame (toggle to Replace current frame)"));
        this.StyleActionToggleButton(this._anim2dBtnReplaceMode, false);
        this._anim2dBtnReplaceMode.Click += (object s, RoutedEventArgs e) => {
            self._anim2dSliceReplaceMode = !self._anim2dSliceReplaceMode;
            self.RefreshAnim2dDrawerChrome();
        };
        UIElement.SetGridColumn(this._anim2dBtnReplaceMode, 2);

        sliceTopRow.AddChild(this._anim2dBtnToggleSlicesDrawer);
        sliceTopRow.AddChild(this._anim2dAtlasSummaryText);
        sliceTopRow.AddChild(this._anim2dBtnReplaceMode);

        this._anim2dSliceSearchBox = new TextBox();
        this.StyleStudioTextBox(this._anim2dSliceSearchBox);
        this._anim2dSliceSearchBox.Height = 22.0f;
        this._anim2dSliceSearchBox.FontSize = 11.0f;
        this._anim2dSliceSearchBox.PlaceholderText = this.LocText("PlaceholderFilterSlices", "Filter slices...");
        this._anim2dSliceSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._anim2dSliceSearchQuery = self._anim2dSliceSearchBox.Text == null
                ? "" : self._anim2dSliceSearchBox.Text.Trim().ToLower();
            self.RebuildFilteredAnim2dSlices();
            self.RefreshAnim2dDrawerChrome();
        };

        var slicerToolsRow = new WrapPanel();
        slicerToolsRow.Orientation = Orientation.Horizontal;
        slicerToolsRow.Spacing = 3.0f;

        var lblCol = new TextBlock("C"); lblCol.FontSize = 10.0f; lblCol.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblCol, "Theme.TextMuted");
        this._a2SliceColsBox = new TextBox();
        this.StyleStudioTextBox(this._a2SliceColsBox);
        this._a2SliceColsBox.Width = 34.0f;
        this._a2SliceColsBox.Height = 20.0f;
        this._a2SliceColsBox.FontSize = 10.5f;
        this._a2SliceColsBox.Text = "4";

        var lblRow = new TextBlock("R"); lblRow.FontSize = 10.0f; lblRow.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblRow, "Theme.TextMuted");
        this._a2SliceRowsBox = new TextBox();
        this.StyleStudioTextBox(this._a2SliceRowsBox);
        this._a2SliceRowsBox.Width = 34.0f;
        this._a2SliceRowsBox.Height = 20.0f;
        this._a2SliceRowsBox.FontSize = 10.5f;
        this._a2SliceRowsBox.Text = "4";

        var btnGridSlice = this.MakeTinyButton("Grid Slice", "Slice active atlas into grid", "Theme.BgInput", "Theme.Info", "");
        btnGridSlice.Height = 20.0f;
        btnGridSlice.Click += (object s, RoutedEventArgs e) => {
            int cols = EditorMath.Maxi(1, ParseUtil.ParseInt(self._a2SliceColsBox != null ? self._a2SliceColsBox.Text : "4", 4));
            int rows = EditorMath.Maxi(1, ParseUtil.ParseInt(self._a2SliceRowsBox != null ? self._a2SliceRowsBox.Text : "4", 4));
            string enc = self.EncodePayloadPair("extra.mode", "grid")
                       + self.EncodePayloadPair("extra.cols", EditorMath.IntToStr(cols))
                       + self.EncodePayloadPair("extra.rows", EditorMath.IntToStr(rows));
            self.DispatchCommand("atlas_slicer_apply", enc);
        };

        var btnAutoSlice = this.MakeTinyButton("Auto", "Auto-detect alpha islands", "Theme.BgInput", "Theme.Success", "");
        btnAutoSlice.Height = 20.0f;
        btnAutoSlice.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("atlas_slicer_apply", self.EncodePayloadPair("extra.mode", "auto"));
        };

        var atlasMetaRow = new Grid();
        atlasMetaRow.SetColumnDefinitions("*,Auto");
        atlasMetaRow.ColumnSpacing = 6.0f;

        this._anim2dAtlasMetaText = new TextBlock("Atlas · PPU 32 (.import)");
        this._anim2dAtlasMetaText.FontSize = 10.5f;
        this._anim2dAtlasMetaText.TextTrimming = TextTrimming.CharacterEllipsis;
        this._anim2dAtlasMetaText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._anim2dAtlasMetaText, "Theme.TextSecondary");
        UIElement.SetGridColumn(this._anim2dAtlasMetaText, 0);

        this._anim2dBtnAutoPattern = new Button();
        this._anim2dBtnAutoPattern.Height = 22.0f;
        this._anim2dBtnAutoPattern.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._anim2dBtnAutoPattern.CornerRadius = new CornerRadius(4.0f);
        this._anim2dBtnAutoPattern.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(this._anim2dBtnAutoPattern, "Theme.Accent");
        this.BindThemeBorder(this._anim2dBtnAutoPattern, "Theme.AccentHover");
        this.MarkButtonLocalChrome(this._anim2dBtnAutoPattern);
        this.SetIconChipContent(this._anim2dBtnAutoPattern, "diff", this.BpLoc("BtnAutoPattern", "Auto Pattern", "自动模板"), "Theme.TextOnAccent", "Theme.TextOnAccent", 10.5f);
        this._anim2dBtnAutoPattern.SetToolTip(this.BpLoc("TipAutoPattern", "Apply filtered slices and infer multi-direction slicePattern", "应用切片并自动推导多方向/多帧切片模板"));
        this._anim2dBtnAutoPattern.Click += (object s, RoutedEventArgs e) => {
            string list = "";
            for (int i = 0; i < self._a2FilteredSliceIndices.Length; i += 1) {
                int idx = self._a2FilteredSliceIndices[i];
                if (idx >= 0 && idx < self._a2SliceNames.Length && self._a2SliceNames[idx].Length > 0) {
                    list = list.Length == 0 ? self._a2SliceNames[idx] : (list + "\n" + self._a2SliceNames[idx]);
                }
            }
            if (list.Length > 0) {
                string enc = self.EncodePayloadPair("extra.slices", list)
                           + self.EncodePayloadPair("extra.replace", "0")
                           + self.EncodePayloadPair("extra.autoPattern", "1");
                self.DispatchCommand("anim2d_append_slice_frame", enc);
            }
        };
        UIElement.SetGridColumn(this._anim2dBtnAutoPattern, 1);

        atlasMetaRow.AddChild(this._anim2dAtlasMetaText);
        atlasMetaRow.AddChild(this._anim2dBtnAutoPattern);

        slicerToolsRow.AddChild(lblCol);
        slicerToolsRow.AddChild(this._a2SliceColsBox);
        slicerToolsRow.AddChild(lblRow);
        slicerToolsRow.AddChild(this._a2SliceRowsBox);
        slicerToolsRow.AddChild(btnGridSlice);
        slicerToolsRow.AddChild(btnAutoSlice);

        var sliceExtrasCol = new StackPanel();
        sliceExtrasCol.Orientation = Orientation.Vertical;
        sliceExtrasCol.Spacing = 4.0f;
        sliceExtrasCol.AddChild(atlasMetaRow);
        sliceExtrasCol.AddChild(slicerToolsRow);
        sliceExtrasCol.AddChild(this._anim2dSliceSearchBox);

        this._anim2dSliceHeaderExtras = new Border();
        this._anim2dSliceHeaderExtras.Child = sliceExtrasCol;
        this._anim2dSliceHeaderExtras.Visibility = Visibility.Collapsed;

        sliceHdrStack.AddChild(sliceTopRow);
        sliceHdrStack.AddChild(this._anim2dSliceHeaderExtras);
        sliceHdr.Child = sliceHdrStack;

        // Row 1: Atlas Slice Picker Thumbnail Grid
        this._anim2dSliceScroll = new ScrollViewer();
        this._anim2dSliceScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        this._anim2dSliceScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._anim2dSliceScroll.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this._anim2dSliceScroll, 1);

        this._anim2dSliceGridCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnim2dSliceGrid(dc);
        });
        this._anim2dSliceGridCanvas.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._anim2dSliceGridCanvas.Height = 160.0f;
        this._anim2dSliceGridCanvas.FlowDirection = "LeftToRight";
        this._anim2dSliceGridCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnAnim2dSliceGridPress(e);
        };
        this._anim2dSliceGridCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnAnim2dSliceGridRelease(e);
        };
        this._anim2dSliceGridCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnAnim2dSliceGridMove(e);
        };
        this._anim2dSliceGridCanvas.MouseLeave += (object s, MouseEventArgs e) => {
            if (self._a2HoverSliceIdx != -1) {
                self._a2HoverSliceIdx = -1;
                if (self._anim2dSliceGridCanvas != null) { self._anim2dSliceGridCanvas.InvalidateDraw(); }
            }
        };
        this._anim2dSliceScroll.Content = this._anim2dSliceGridCanvas;

        grid.AddChild(sliceHdr);
        grid.AddChild(this._anim2dSliceScroll);
        host.Child = grid;
        this._anim2dInspectorSlicesHost = host;
        return host;
    }

    internal void RebuildFilteredAnim2dSlices() {
        this.CancelAnim2dAtlasSelection();
        this._a2FilteredSliceIndices = new int[0];
        string q = this._anim2dSliceSearchQuery == null ? "" : this._anim2dSliceSearchQuery;
        for (int i = 0; i < this._a2SliceNames.Length; i += 1) {
            if (q.Length > 0 && !this._a2SliceNames[i].ToLower().Contains(q)) { continue; }
            this._a2FilteredSliceIndices.Push(i);
        }
        int count = this._a2FilteredSliceIndices.Length;
        int rows = count > 0 ? ((count + 3) / 4) : 1;
        float needH = Math.Maxf(140.0f, 8.0f + (float)rows * 68.0f);
        if (this._anim2dSliceGridCanvas != null) {
            this._anim2dSliceGridCanvas.Height = needH;
            this._anim2dSliceGridCanvas.InvalidateDraw();
        }
    }

    internal void RefreshAnim2dDrawerChrome() {
        this.RefreshInspectorClipsPickerLabel();
        if (this._anim2dHdrSlicesText != null) {
            this._anim2dHdrSlicesText.Text = (this._anim2dSlicesDrawerExpanded ? "▾ " : "▸ ")
                + this.LocText("HdrAtlasSlices", "Atlas Slices");
        }
        if (this._anim2dAtlasSummaryText != null) {
            this._anim2dAtlasSummaryText.Text = EditorMath.IntToStr(this._a2FilteredSliceIndices.Length);
        }
        if (this._anim2dAtlasMetaText != null) {
            string fn = (this._a2AtlasFileName != null && this._a2AtlasFileName.Length > 0) ? this._a2AtlasFileName : "Atlas";
            string ppuStr = EditorMath.IntToStr(EditorMath.RoundToInt(this._a2AtlasPpu > 0.5f ? this._a2AtlasPpu : 32.0f));
            string gridPart = (this._a2AtlasGridCols > 0 && this._a2AtlasGridRows > 0)
                ? (" · " + EditorMath.IntToStr(this._a2AtlasGridCols) + "x" + EditorMath.IntToStr(this._a2AtlasGridRows))
                : "";
            this._anim2dAtlasMetaText.Text = fn + " · PPU " + ppuStr + " (.import)" + gridPart;
        }
        if (this._anim2dSliceHeaderExtras != null) {
            this._anim2dSliceHeaderExtras.Visibility = this._anim2dSlicesDrawerExpanded ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._anim2dSliceScroll != null) {
            this._anim2dSliceScroll.Visibility = this._anim2dSlicesDrawerExpanded ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._anim2dBtnReplaceMode != null) {
            this._anim2dBtnReplaceMode.Visibility = this._anim2dSlicesDrawerExpanded && this._a2AtlasMultiSelect ? Visibility.Visible : Visibility.Collapsed;
            this._anim2dBtnReplaceMode.SetContent(this._anim2dSliceReplaceMode
                ? this.LocText("BtnSliceReplace", "Click: Replace")
                : this.LocText("BtnSliceAppend", "Click: Append"));
            this.StyleActionToggleButton(this._anim2dBtnReplaceMode, this._anim2dSliceReplaceMode);
        }
        if (this._anim2dSliceSearchBox != null) {
            this._anim2dSliceSearchBox.PlaceholderText = this.LocText("PlaceholderFilterSlices", "Filter slices...");
        }
        if (this._anim2dSliceGridCanvas != null && this._anim2dSlicesDrawerExpanded) {
            this._anim2dSliceGridCanvas.InvalidateDraw();
        }
    }

    internal float Anim2dAtlasCellWidth() {
        float width = this._anim2dSliceGridCanvas.ActualWidth;
        return Math.Maxf(48.0f, ((width > 60.0f ? width : 260.0f) - 8.0f) / 4.0f);
    }

    internal int HitTestAnim2dSliceCell(float lx, float ly) {
        if (lx < 4.0f || ly < 4.0f) { return -1; }
        float cellW = this.Anim2dAtlasCellWidth();
        int col = (int)((lx - 4.0f) / cellW);
        int row = (int)((ly - 4.0f) / 68.0f);
        if (col < 0 || col >= 4 || row < 0) { return -1; }
        if (lx >= 4.0f + (float)(col + 1) * cellW - 5.0f || ly >= 4.0f + (float)(row + 1) * 68.0f - 5.0f) { return -1; }
        int idx = row * 4 + col;
        if (idx < 0 || idx >= this._a2FilteredSliceIndices.Length) { return -1; }
        return this._a2FilteredSliceIndices[idx];
    }

    internal void TrackAnim2dAtlasPointer(float x, float y) {
        this._a2AtlasPointerX = x;
        this._a2AtlasPointerY = y;
        if (ParseUtil.IsValidHandle(this._anim2dSliceGridCanvas.__nativeHandle)) {
            this._a2AtlasPointerX = Visual_ScreenToLocal(this._anim2dSliceGridCanvas.__nativeHandle, x, y, 0);
            this._a2AtlasPointerY = Visual_ScreenToLocal(this._anim2dSliceGridCanvas.__nativeHandle, x, y, 1);
        }
        if (this._a2AtlasPressActive && this._a2AtlasMultiSelect) {
            float dx = this._a2AtlasPointerX - this._a2AtlasPressX;
            float dy = this._a2AtlasPointerY - this._a2AtlasPressY;
            this._a2AtlasBoxActive = this._a2AtlasBoxActive || dx * dx + dy * dy >= 25.0f;
        }
    }

    internal void OnAnim2dSliceGridMove(MouseEventArgs e) {
        if (e == null || this._anim2dSliceGridCanvas == null) { return; }
        this.TrackAnim2dAtlasPointer(e.X, e.Y);
        int preview = -1;
        if (this._a2AtlasBoxActive && this.HitTestAnim2dSliceCell(this._a2AtlasPressX, this._a2AtlasPressY) >= 0) {
            preview = this.HitAnim2dAtlasFrameDrop(e.X, e.Y);
        }
        if (preview != this._a2AtlasFrameDropPreview) {
            this._a2AtlasFrameDropPreview = preview;
            if (this._a2SfGridCanvas != null) { this._a2SfGridCanvas.InvalidateDraw(); }
        }
        int hit = this.HitTestAnim2dSliceCell(this._a2AtlasPointerX, this._a2AtlasPointerY);
        if (hit != this._a2HoverSliceIdx || this._a2AtlasBoxActive) {
            this._a2HoverSliceIdx = hit;
            this._anim2dSliceGridCanvas.InvalidateDraw();
        }
    }

    internal void OnAnim2dSliceGridPress(MouseButtonEventArgs e) {
        if (e == null || this._anim2dSliceGridCanvas == null) { return; }
        if (this._a2FilteredSliceIndices.Length == 0) { return; }
        this.TrackAnim2dAtlasPointer(e.X, e.Y);
        this._a2AtlasPressX = this._a2AtlasPointerX;
        this._a2AtlasPressY = this._a2AtlasPointerY;
        this._a2AtlasPressActive = true;
        this._a2AtlasBoxActive = false;
        this._anim2dSliceGridCanvas.CaptureMouse();
        e.Handled = true;
    }

    internal void CancelAnim2dAtlasSelection() {
        if (!this._a2AtlasPressActive) { return; }
        this._a2AtlasPressActive = false;
        this._a2AtlasBoxActive = false;
        if (this._a2AtlasFrameDropPreview >= 0) {
            this._a2AtlasFrameDropPreview = -1;
            if (this._a2SfGridCanvas != null) { this._a2SfGridCanvas.InvalidateDraw(); }
        }
        if (this._anim2dSliceGridCanvas != null) {
            this._anim2dSliceGridCanvas.ReleaseMouseCapture();
            this._anim2dSliceGridCanvas.InvalidateDraw();
        }
    }

    internal bool AtlasBoxIntersectsCell(float x, float y, float width, float height) {
        return this._a2AtlasBoxActive
            && Math.Minf(this._a2AtlasPressX, this._a2AtlasPointerX) < x + width
            && Math.Maxf(this._a2AtlasPressX, this._a2AtlasPointerX) >= x
            && Math.Minf(this._a2AtlasPressY, this._a2AtlasPointerY) < y + height
            && Math.Maxf(this._a2AtlasPressY, this._a2AtlasPointerY) >= y;
    }

    internal int HitAnim2dAtlasFrameDrop(float x, float y) {
        if (this._a2BottomTab != "spriteframes" || this._anim2dSpriteFramesPanel == null ||
            this._anim2dSpriteFramesPanel.Visibility != Visibility.Visible || this._a2SfGridCanvas == null ||
            !this.IsPointInElement(this._anim2dSpriteFramesPanel, x, y) || !this.IsPointInElement(this._a2SfGridCanvas, x, y) ||
            !ParseUtil.IsValidHandle(this._a2SfGridCanvas.__nativeHandle)) { return -1; }
        return this.HitTestAnim2dSfCell(
            Visual_ScreenToLocal(this._a2SfGridCanvas.__nativeHandle, x, y, 0),
            Visual_ScreenToLocal(this._a2SfGridCanvas.__nativeHandle, x, y, 1));
    }

    internal void OnAnim2dSliceGridRelease(MouseButtonEventArgs e) {
        if (e == null || !this._a2AtlasPressActive || this._anim2dSliceGridCanvas == null) { return; }
        this.TrackAnim2dAtlasPointer(e.X, e.Y);
        int pressed = this.HitTestAnim2dSliceCell(this._a2AtlasPressX, this._a2AtlasPressY);
        int dropFrame = this._a2AtlasBoxActive && pressed >= 0 ? this.HitAnim2dAtlasFrameDrop(e.X, e.Y) : -1;
        string list = "";
        if (dropFrame >= 0) {
            list = this._a2SliceNames[pressed];
        } else if (this._a2AtlasBoxActive && this.IsPointInElement(this._anim2dSliceScroll, e.X, e.Y)) {
            float width = this.Anim2dAtlasCellWidth();
            for (int i = 0; i < this._a2FilteredSliceIndices.Length; i += 1) {
                float x = 4.0f + (float)(i % 4) * width;
                float y = 4.0f + (float)(i / 4) * 68.0f;
                if (!this.AtlasBoxIntersectsCell(x, y, width - 5.0f, 63.0f)) { continue; }
                string name = this._a2SliceNames[this._a2FilteredSliceIndices[i]];
                if (name.Length == 0) { continue; }
                list = list.Length == 0 ? name : list + "\n" + name;
            }
        } else if (!this._a2AtlasBoxActive) {
            int hit = this.HitTestAnim2dSliceCell(this._a2AtlasPointerX, this._a2AtlasPointerY);
            if (hit >= 0 && hit == pressed) { list = this._a2SliceNames[hit]; }
        }
        this.CancelAnim2dAtlasSelection();
        e.Handled = true;
        if (list.Length == 0) { return; }
        bool scene = this._activeStageDocKind == "scene";
        int frameCount = scene ? this._sceneAnimFrames.Length : this._a2FrameSliceNames.Length;
        bool replace = this._anim2dSliceReplaceMode && dropFrame != frameCount && (scene || frameCount > 0);
        // In Clips, the drop target expresses the action, not the click mode.
        if (!scene && dropFrame >= 0) {
            replace = dropFrame < frameCount;
        }
        string enc = this.EncodePayloadPair("extra.slices", list) + this.EncodePayloadPair("extra.replace", replace ? "1" : "0");
        if (dropFrame >= 0 && replace) {
            enc = enc + this.EncodePayloadPair("extra.replaceFrame", EditorMath.IntToStr(dropFrame));
        }
        if (dropFrame >= 0 && scene) {
            enc = enc + this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._sceneAnimEntityId));
        }
        if (this._activeStageDocKind == "motion" && this._motionAnim2dActive) {
            this.DispatchCommand("anim2d_append_slice_frame", enc);
        } else {
            this.DispatchCommand("scene_pick_sprite_slice", enc);
        }
    }

    internal void RenderAnim2dSliceGrid(DrawingContext dc) {
        if (dc == null || this._anim2dSliceGridCanvas == null) { return; }
        float cw = this._anim2dSliceGridCanvas.ActualWidth > 40.0f ? this._anim2dSliceGridCanvas.ActualWidth : 220.0f;
        float ch = this._anim2dSliceGridCanvas.ActualHeight > 40.0f ? this._anim2dSliceGridCanvas.ActualHeight : 200.0f;
        uint bg = this.ThemeRgba("Theme.BgPanel", 255u);
        uint cardBg = this.ThemeRgba("Theme.BgDeep", 255u);
        uint cardHoverBg = this.ThemeRgba("Theme.BgSelected", 220u);
        uint borderCol = this.ThemeRgba("Theme.BorderSubtle", 200u);
        uint hoverCol = this.ThemeRgba("Theme.Accent", 255u);
        uint txtCol = this.ThemeRgba("Theme.TextSecondary", 255u);
        uint mutCol = this.ThemeRgba("Theme.TextMuted", 255u);

        dc.FillRect(0.0f, 0.0f, cw, ch, bg);
        if (this._a2FilteredSliceIndices.Length == 0) {
            dc.DrawText("No atlas slices\nSlice sprite texture first", 8.0f, 24.0f, cw - 16.0f, 44.0f, "", 11.0f, mutCol, HorizontalAlignment.Center, VerticalAlignment.Center);
            return;
        }

        string activeSlice = this._a2ActiveSliceFilter;
        if (this._activeStageDocKind == "motion") {
            for (int fi = 0; fi < this._a2FrameSelected.Length && fi < this._a2FrameSliceNames.Length; fi += 1) {
                if (this._a2FrameSelected[fi]) {
                    activeSlice = this._a2FrameSliceNames[fi];
                    break;
                }
            }
        }

        float cellW = this.Anim2dAtlasCellWidth();
        float cellH = 68.0f;
        uint ckLight = this.ThemeRgba("Theme.BgInput", 255u);
        uint ckDark = this.ThemeRgba("Theme.BgDeep", 255u);
        for (int idx = 0; idx < this._a2FilteredSliceIndices.Length; idx += 1) {
            int si = this._a2FilteredSliceIndices[idx];
            int col = idx % 4;
            int row = idx / 4;
            float x = 4.0f + (float)col * cellW;
            float y = 4.0f + (float)row * cellH;
            float cardW = cellW - 5.0f;
            float cardH = cellH - 5.0f;
            bool isHov = this._a2AtlasBoxActive && this._a2AtlasFrameDropPreview < 0
                ? this.AtlasBoxIntersectsCell(x, y, cardW, cardH) : si == this._a2HoverSliceIdx;
            bool isAct = (activeSlice.Length > 0 && this._a2SliceNames[si] == activeSlice);

            // Transparency checkerboard inside each slice tile (matching v4 concept render!)
            dc.FillRect(x, y, cardW, cardH, ckDark);
            float chk = 8.0f;
            dc.PushClip(x + 1.0f, y + 1.0f, Math.Maxf(2.0f, cardW - 2.0f), Math.Maxf(2.0f, cardH - 16.0f));
            for (int cyi = 0; (float)cyi * chk < cardH - 14.0f; cyi += 1) {
                for (int cxi = 0; (float)cxi * chk < cardW; cxi += 1) {
                    if (((cxi + cyi) % 2) == 0) {
                        dc.FillRect(x + (float)cxi * chk, y + (float)cyi * chk, chk, chk, ckLight);
                    }
                }
            }
            dc.PopClip();
            if (isHov || isAct) {
                dc.FillRect(x, y, cardW, cardH, this.ThemeRgba("Theme.Accent", 38u));
            }
            dc.StrokeRect(x + 0.5f, y + 0.5f, cardW - 1.0f, cardH - 1.0f, (isHov || isAct) ? hoverCol : borderCol, (isHov || isAct) ? 2.0f : 1.0f);

            if (this._a2AtlasUri.Length > 0) {
                float u0 = this._a2SliceU0[si];
                float v0 = this._a2SliceV0[si];
                float u1 = this._a2SliceU1[si];
                float v1 = this._a2SliceV1[si];
                float du = Math.Maxf(0.0001f, u1 - u0);
                float dv = Math.Maxf(0.0001f, v1 - v0);
                float srcW = this._a2SlicePxW[si] > 0 ? (float)this._a2SlicePxW[si] : (du * (float)EditorMath.Maxi(1, this._a2AtlasW));
                float srcH = this._a2SlicePxH[si] > 0 ? (float)this._a2SlicePxH[si] : (dv * (float)EditorMath.Maxi(1, this._a2AtlasH));
                float boxW = cardW - 6.0f;
                float boxH = cardH - 19.0f;
                float fitScale = Math.Minf(boxW / Math.Maxf(1.0f, srcW), boxH / Math.Maxf(1.0f, srcH));
                float dw = Math.Maxf(4.0f, srcW * fitScale);
                float dh = Math.Maxf(4.0f, srcH * fitScale);
                float fx = x + 3.0f + (boxW - dw) * 0.5f;
                float fy = y + 2.0f + (boxH - dh) * 0.5f;
                float atlasDrawW = dw / du;
                float atlasDrawH = dh / dv;
                dc.PushClip(fx, fy, dw, dh);
                dc.DrawImage(this._a2AtlasUri, fx - u0 * atlasDrawW, fy - v0 * atlasDrawH, atlasDrawW, atlasDrawH, 4294967295u);
                dc.PopClip();
            }

            dc.FillRect(x + 1.0f, y + cardH - 15.0f, cardW - 2.0f, 14.0f, this.ThemeRgba("Theme.BgHeader", 215u));
            dc.PushClip(x + 2.0f, y + cardH - 15.0f, cardW - 4.0f, 14.0f);
            dc.DrawText(this._a2SliceNames[si], x + 2.0f, y + cardH - 15.0f, cardW - 4.0f, 14.0f, "", 9.0f, txtCol, HorizontalAlignment.Center, VerticalAlignment.Center);
            dc.PopClip();
        }
        if (this._a2AtlasBoxActive && this._a2AtlasFrameDropPreview < 0) {
            float left = Math.Minf(this._a2AtlasPressX, this._a2AtlasPointerX);
            float top = Math.Minf(this._a2AtlasPressY, this._a2AtlasPointerY);
            float width = Math.Maxf(1.0f, Math.Absf(this._a2AtlasPointerX - this._a2AtlasPressX));
            float height = Math.Maxf(1.0f, Math.Absf(this._a2AtlasPointerY - this._a2AtlasPressY));
            dc.FillRect(left, top, width, height, this.ThemeRgba("Theme.Accent", 35u));
            dc.StrokeRect(left, top, width, height, hoverCol, 1.0f);
        }
    }

    // -------------------------------------------------------------------------
    // Audio Waveform Preview Strip in Timeline Toolbar
    // -------------------------------------------------------------------------
    internal void RenderAnim2dAudioWaveform(DrawingContext dc) {
        if (dc == null || this._anim2dAudioWaveCanvas == null) { return; }
        float w = Math.Maxf(48.0f, this._anim2dAudioWaveCanvas.ActualWidth > 4.0f ? this._anim2dAudioWaveCanvas.ActualWidth : 120.0f);
        float h = Math.Maxf(14.0f, this._anim2dAudioWaveCanvas.ActualHeight > 4.0f ? this._anim2dAudioWaveCanvas.ActualHeight : 18.0f);
        uint bg = this.ThemeRgba("Theme.BgDeep", 255u);
        uint barCol = this.ThemeRgba("Theme.Info", 210u);
        uint muteCol = this.ThemeRgba("Theme.TextMuted", 110u);
        uint phCol = this.ThemeRgba("Theme.TextPrimary", 220u);

        dc.FillRect(0.0f, 0.0f, w, h, bg);
        float midY = h * 0.5f;
        dc.DrawLine(2.0f, midY, w - 2.0f, midY, muteCol, 0.8f);

        int n = this._a2AudioPeaks != null ? this._a2AudioPeaks.Length : 0;
        if (n > 0) {
            float usableW = Math.Maxf(8.0f, w - 6.0f);
            float step = usableW / (float)n;
            float bw = Math.Maxf(1.2f, step - 0.8f);
            for (int i = 0; i < n; i += 1) {
                float amp = Math.Clampf(this._a2AudioPeaks[i], 0.08f, 1.0f);
                float bh = Math.Maxf(2.0f, amp * (h - 4.0f));
                float bx = 3.0f + (float)i * step;
                dc.FillRect(bx, midY - bh * 0.5f, bw, bh, barCol);
            }
        } else {
            dc.DrawText("No Audio", 4.0f, 0.0f, w - 8.0f, h, "", 9.0f, muteCol, HorizontalAlignment.Center, VerticalAlignment.Center);
        }

        float dur = this._animDuration > 0.01f ? this._animDuration : 1.0f;
        float phFrac = Math.Clampf(this._animCurTime / dur, 0.0f, 1.0f);
        float phX = 2.0f + phFrac * Math.Maxf(4.0f, w - 4.0f);
        dc.DrawLine(phX, 1.0f, phX, h - 1.0f, phCol, 1.5f);
    }

    // -------------------------------------------------------------------------
    // Inspector Event & Scripts Form + Read-Only RealScript Preview
    // -------------------------------------------------------------------------
    public void HostClearAnim2dEventScripts() {
        this._a2EvChoiceIdx = new int[0];
        this._a2EvChoiceNames = new string[0];
        this._a2EvChoiceTimes = new float[0];
        this._a2EvChoiceArgs = new string[0];
        this._a2ActIdx = new int[0];
        this._a2ActKinds = new int[0];
        this._a2ActKindNames = new string[0];
        this._a2ActNames = new string[0];
        this._a2ActEvents = new string[0];
        this._a2ActTargets = new string[0];
        this._a2ActTimes = new float[0];
        this._a2ActArgX = new float[0];
        this._a2ActArgY = new float[0];
        this._a2ActArgStr = new string[0];
    }

    public void HostAddAnim2dEventChoice(int idx, string name, float timeSec, string stringArg) {
        this._a2EvChoiceIdx.Push(idx);
        this._a2EvChoiceNames.Push(name == null ? "OnEvent" : name);
        this._a2EvChoiceTimes.Push(timeSec);
        this._a2EvChoiceArgs.Push(stringArg == null ? "" : stringArg);
    }

    public void HostAddAnim2dInspectorAction(
        int idx,
        int kind,
        string kindName,
        string name,
        string eventName,
        string target,
        float timeSec,
        float argX,
        float argY,
        string argStr) {
        this._a2ActIdx.Push(idx);
        this._a2ActKinds.Push(kind);
        this._a2ActKindNames.Push(kindName == null ? "PlaySound" : kindName);
        this._a2ActNames.Push(name == null ? "PlaySound" : name);
        this._a2ActEvents.Push(eventName == null ? "" : eventName);
        this._a2ActTargets.Push(target == null ? "" : target);
        this._a2ActTimes.Push(timeSec);
        this._a2ActArgX.Push(argX);
        this._a2ActArgY.Push(argY);
        this._a2ActArgStr.Push(argStr == null ? "" : argStr);
    }

    public void HostCommitAnim2dEventScripts(int selectedEventIdx, string controllerScript, string codePreview) {
        this._a2EvSelectedChoiceIdx = selectedEventIdx;
        this._a2EvControllerScript = controllerScript == null ? "" : controllerScript;
        this._a2EvCodePreviewStr = codePreview == null ? "" : codePreview;
        this.EnsureAnim2dEventScriptsBuilt();
        this.RefreshAnim2dEventScriptsUi();
        if (this.EntityInspector != null) {
            UIElement cont = this.EntityInspector.GetCustomHostContainer("anim2d_event_scripts");
            UIElement curChild = (cont is Border) ? ((cont as Border).Child as UIElement) : null;
            if (!this.IsSameElement(curChild, this._a2EvScrHost)) {
                this.EntityInspector.SetCustomHostContent("anim2d_event_scripts", this._a2EvScrHost);
            }
        }
    }

    internal void EnsureAnim2dEventScriptsBuilt() {
        if (this._a2EvScrHost != null) { return; }
        var self = this;

        var host = new Border();
        host.Name = "Anim2dEventScriptsHost";
        host.Padding = new Thickness(4.0f, 4.0f, 4.0f, 4.0f);

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 6.0f;

        // Row 0: Event Selector Dropdown
        this._a2EvDropdownBtn = this.MakeDropdownButton("OnFire", "Select Event to Inspect Actions", "Theme.BgInput", "Theme.TextPrimary");
        this._a2EvDropdownBtn.Height = 23.0f;
        this._a2EvDropdownBtn.HorizontalAlignment = HorizontalAlignment.Stretch;

        this._a2EvPopup = new Popup();
        this._a2EvPopup.PlacementTarget = this._a2EvDropdownBtn;
        this._a2EvPopup.Placement = "Bottom";
        this._a2EvPopup.StaysOpen = false;
        var evPopBox = new Border();
        evPopBox.Padding = new Thickness(4.0f);
        this.StyleFloatingOverlaySurface(evPopBox, 5.0f);
        this._a2EvPopupList = new StackPanel();
        this._a2EvPopupList.Orientation = Orientation.Vertical;
        this._a2EvPopupList.Spacing = 2.0f;
        evPopBox.Child = this._a2EvPopupList;
        this._a2EvPopup.Child = evPopBox;

        this._a2EvDropdownBtn.Click += (object s, RoutedEventArgs e) => {
            if (self._a2EvPopup == null || self._a2EvPopupList == null) { return; }
            self.ClearPanelChildrenSafely(self._a2EvPopupList);
            if (self._a2EvChoiceNames.Length == 0) {
                var emptyTxt = new TextBlock("No Events in Clip");
                emptyTxt.FontSize = 11.0f;
                emptyTxt.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
                self.BindThemeForeground(emptyTxt, "Theme.TextMuted");
                self._a2EvPopupList.AddChild(emptyTxt);
            } else {
                for (int i = 0; i < self._a2EvChoiceNames.Length; i += 1) {
                    int capEi = self._a2EvChoiceIdx[i];
                    bool isSel = (capEi == self._a2EvSelectedChoiceIdx);
                    var b = new Button();
                    b.Height = 22.0f;
                    b.MinWidth = 150.0f;
                    b.HorizontalContentAlignment = HorizontalAlignment.Left;
                    b.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
                    b.SetContent((isSel ? "● " : "  ") + self._a2EvChoiceNames[i] + "  @" + self.FormatFixed2(self._a2EvChoiceTimes[i]) + "s");
                    self.StyleFlatButton(b);
                    b.Click += (object bs, RoutedEventArgs be) => {
                        self._a2EvPopup.IsOpen = false;
                        self.DispatchCommand("anim2d_select_event", self.EncodePayloadPair("extra.eventIndex", EditorMath.IntToStr(capEi)));
                    };
                    self._a2EvPopupList.AddChild(b);
                }
            }
            self._a2EvPopup.IsOpen = !self._a2EvPopup.IsOpen;
        };
        col.AddChild(this._a2EvDropdownBtn);

        // Row 1: Trigger Header + Edit .rs shortcut
        var trigRow = new Grid();
        trigRow.SetColumnDefinitions("*,Auto");
        this._a2EvTriggerLbl = new TextBlock("Trigger: Script / Method");
        this._a2EvTriggerLbl.FontSize = 11.0f;
        this._a2EvTriggerLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._a2EvTriggerLbl, "Theme.TextSecondary");
        UIElement.SetGridColumn(this._a2EvTriggerLbl, 0);

        this._a2EvOpenScriptBtn = this.MakeInspectorActionButton("script", "Edit", "Open Bound RealScript Controller", "Theme.BgInput", "Theme.AccentHover", "");
        this._a2EvOpenScriptBtn.Height = 20.0f;
        this._a2EvOpenScriptBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_open_controller_script", "");
        };
        UIElement.SetGridColumn(this._a2EvOpenScriptBtn, 1);
        trigRow.AddChild(this._a2EvTriggerLbl);
        trigRow.AddChild(this._a2EvOpenScriptBtn);
        col.AddChild(trigRow);

        // Row 2: Read-Only RealScript Code Preview Box
        var codeBox = new Border();
        codeBox.CornerRadius = new CornerRadius(4.0f);
        codeBox.BorderThickness = new Thickness(1.0f);
        codeBox.Padding = new Thickness(8.0f, 6.0f, 8.0f, 6.0f);
        this.BindThemeBackground(codeBox, "Theme.BgDeep");
        this.BindThemeBorder(codeBox, "Theme.Border");
        this._a2EvCodePreviewText = new TextBlock("void OnFire()\n{\n}");
        this._a2EvCodePreviewText.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI";
        this._a2EvCodePreviewText.FontSize = 11.0f;
        this.BindThemeForeground(this._a2EvCodePreviewText, "Theme.Info");
        codeBox.Child = this._a2EvCodePreviewText;
        col.AddChild(codeBox);

        // Row 3: Form-Driven Structured Action Editor List
        this._a2EvActionsPanel = new StackPanel();
        this._a2EvActionsPanel.Orientation = Orientation.Vertical;
        this._a2EvActionsPanel.Spacing = 3.0f;
        col.AddChild(this._a2EvActionsPanel);

        // Row 4: Footer [+ Add Event] [+ Script Track]
        var btnRow = new Grid();
        btnRow.SetColumnDefinitions("*,*");
        btnRow.ColumnSpacing = 5.0f;

        this._a2EvAddEventBtn = this.MakeInspectorActionButton("add", "Event", "Add Animation Event at Playhead", "Theme.BgInput", "Theme.TextPrimary", "");
        this._a2EvAddEventBtn.Height = 24.0f;
        this._a2EvAddEventBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._a2EvAddEventBtn.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("textPayload", "OnFire");
            self.DispatchCommand("motion_add_event", enc);
        };
        UIElement.SetGridColumn(this._a2EvAddEventBtn, 0);

        this._a2EvAddActionBtn = this.MakeInspectorActionButton("script_add", "Track", "Add Script Action (PlaySound / SpawnFX / SetVelocity / Method)", "Theme.BgInput", "Theme.TextPrimary", "");
        this._a2EvAddActionBtn.Height = 24.0f;
        this._a2EvAddActionBtn.HorizontalAlignment = HorizontalAlignment.Stretch;

        this._a2EvAddActionPopup = new Popup();
        this._a2EvAddActionPopup.PlacementTarget = this._a2EvAddActionBtn;
        this._a2EvAddActionPopup.Placement = "Top";
        this._a2EvAddActionPopup.StaysOpen = false;
        var actPopBox = new Border();
        actPopBox.Padding = new Thickness(4.0f);
        this.StyleFloatingOverlaySurface(actPopBox, 5.0f);
        var actPopCol = new StackPanel();
        actPopCol.Orientation = Orientation.Vertical;
        actPopCol.Spacing = 2.0f;
        this._a2EvAddActionPopCol = actPopCol;
        actPopBox.Child = actPopCol;
        this._a2EvAddActionPopup.Child = actPopBox;
        this._a2EvAddActionBtn.Click += (object s, RoutedEventArgs e) => {
            if (self._a2EvAddActionPopup == null || self._a2EvAddActionPopCol == null) { return; }
            self.ClearPanelChildrenSafely(self._a2EvAddActionPopCol);
            string[] kindLbls = new string[4];
            kindLbls[0] = "+ PlaySound()"; kindLbls[1] = "+ SpawnFX()"; kindLbls[2] = "+ SetVelocity()"; kindLbls[3] = "+ CallMethod()";
            string[] kindDefs = new string[4];
            kindDefs[0] = "audio/Slash.wav"; kindDefs[1] = "muzzle_flash"; kindDefs[2] = "";
            kindDefs[3] = (self._a2ScriptMethods != null && self._a2ScriptMethods.Length > 0) ? self._a2ScriptMethods[0] : "OnFire";
            for (int ki = 0; ki < 4; ki += 1) {
                int capK = ki;
                string capTgt = kindDefs[ki];
                var ab = new Button();
                ab.Height = 22.0f;
                ab.MinWidth = 164.0f;
                ab.HorizontalContentAlignment = HorizontalAlignment.Left;
                ab.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
                ab.SetContent(kindLbls[ki]);
                self.StyleFlatButton(ab);
                ab.Click += (object bs, RoutedEventArgs be) => {
                    self._a2EvAddActionPopup.IsOpen = false;
                    string evNm = (self._a2EvSelectedChoiceIdx >= 0 && self._a2EvSelectedChoiceIdx < self._a2EvChoiceNames.Length)
                        ? self._a2EvChoiceNames[self._a2EvSelectedChoiceIdx] : "";
                    string enc = self.EncodePayloadPair("extra.kind", EditorMath.IntToStr(capK))
                               + self.EncodePayloadPair("extra.target", capTgt)
                               + self.EncodePayloadPair("extra.eventName", evNm)
                               + self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime));
                    self.DispatchCommand("anim2d_add_script_action", enc);
                };
                self._a2EvAddActionPopCol.AddChild(ab);
            }
            if (self._a2ScriptMethods != null && self._a2ScriptMethods.Length > 0) {
                var secHdr = new TextBlock(self.BpLoc("HdrRsScriptMethods", "Bound .rs Methods", "已绑定 .rs 脚本方法"));
                secHdr.FontSize = 10.0f;
                secHdr.FontWeight = "Bold";
                secHdr.Margin = new Thickness(6.0f, 5.0f, 6.0f, 2.0f);
                self.BindThemeForeground(secHdr, "Theme.AccentHover");
                self._a2EvAddActionPopCol.AddChild(secHdr);
                int maxShow = self._a2ScriptMethods.Length > 10 ? 10 : self._a2ScriptMethods.Length;
                for (int mi = 0; mi < maxShow; mi += 1) {
                    string capM = self._a2ScriptMethods[mi];
                    var mb = new Button();
                    mb.Height = 22.0f;
                    mb.MinWidth = 164.0f;
                    mb.HorizontalContentAlignment = HorizontalAlignment.Left;
                    mb.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
                    mb.SetContent("</> " + capM + "()");
                    self.StyleFlatButton(mb);
                    mb.Click += (object ms, RoutedEventArgs me) => {
                        self._a2EvAddActionPopup.IsOpen = false;
                        string evNm = (self._a2EvSelectedChoiceIdx >= 0 && self._a2EvSelectedChoiceIdx < self._a2EvChoiceNames.Length)
                            ? self._a2EvChoiceNames[self._a2EvSelectedChoiceIdx] : "";
                        string enc = self.EncodePayloadPair("extra.kind", "3")
                                   + self.EncodePayloadPair("extra.name", capM)
                                   + self.EncodePayloadPair("extra.target", capM)
                                   + self.EncodePayloadPair("extra.eventName", evNm)
                                   + self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime));
                        self.DispatchCommand("anim2d_add_script_action", enc);
                    };
                    self._a2EvAddActionPopCol.AddChild(mb);
                }
            }
            if (self._assetPaths != null && self._assetPaths.Length > 0) {
                string curDoc = self._activeStageDocPath == null ? "" : self._activeStageDocPath.Replace("\\", "/").ToLower();
                int spawnAdded = 0;
                for (int ai = 0; ai < self._assetPaths.Length && spawnAdded < 6; ai += 1) {
                    string rawP = self._assetPaths[ai];
                    if (rawP == null || rawP.Length == 0) { continue; }
                    string norm = rawP.Replace("\\", "/");
                    string low = norm.ToLower();
                    if (!low.EndsWith(".anim2d") && !low.EndsWith(".ascene")) { continue; }
                    if (curDoc.Length > 0 && low == curDoc) { continue; }
                    if (spawnAdded == 0) {
                        var spHdr = new TextBlock(self.BpLoc("HdrSpawnEntities", "Spawn Entity at Muzzle", "在挂点生成实体 / 炮弹"));
                        spHdr.FontSize = 10.0f;
                        spHdr.FontWeight = "Bold";
                        spHdr.Margin = new Thickness(6.0f, 5.0f, 6.0f, 2.0f);
                        self.BindThemeForeground(spHdr, "Theme.Info");
                        self._a2EvAddActionPopCol.AddChild(spHdr);
                    }
                    string capSpawn = rawP;
                    var sb = new Button();
                    sb.Height = 22.0f;
                    sb.MinWidth = 164.0f;
                    sb.HorizontalContentAlignment = HorizontalAlignment.Left;
                    sb.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
                    sb.SetContent("➤ Spawn " + norm);
                    self.StyleFlatButton(sb);
                    sb.Click += (object ss, RoutedEventArgs se) => {
                        self._a2EvAddActionPopup.IsOpen = false;
                        string enc = self.EncodePayloadPair("assetPath", capSpawn)
                                   + self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime));
                        self.DispatchCommand("anim2d_add_spawn_action", enc);
                    };
                    self._a2EvAddActionPopCol.AddChild(sb);
                    spawnAdded += 1;
                }
            }
            self._a2EvAddActionPopup.IsOpen = !self._a2EvAddActionPopup.IsOpen;
        };
        UIElement.SetGridColumn(this._a2EvAddActionBtn, 1);

        btnRow.AddChild(this._a2EvAddEventBtn);
        btnRow.AddChild(this._a2EvAddActionBtn);
        col.AddChild(btnRow);

        host.Child = col;
        this._a2EvScrHost = host;
    }

    internal void RefreshAnim2dEventScriptsUi() {
        if (this._a2EvScrHost == null) { return; }
        var self = this;
        if (this._a2EvDropdownBtn != null) {
            string evLbl = (this._a2EvSelectedChoiceIdx >= 0 && this._a2EvSelectedChoiceIdx < this._a2EvChoiceNames.Length)
                ? this._a2EvChoiceNames[this._a2EvSelectedChoiceIdx]
                : (this._a2EvChoiceNames.Length > 0 ? this._a2EvChoiceNames[0] : "No Event");
            this.SetDropdownButtonLabel(this._a2EvDropdownBtn, evLbl, "Theme.TextPrimary");
        }
        if (this._a2EvOpenScriptBtn != null) {
            this._a2EvOpenScriptBtn.Visibility = (this._a2EvControllerScript != null && this._a2EvControllerScript.Length > 0)
                ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._a2EvCodePreviewText != null) {
            this._a2EvCodePreviewText.Text = this._a2EvCodePreviewStr.Length > 0 ? this._a2EvCodePreviewStr : "void OnEvent()\n{\n}";
        }
        if (this._a2EvActionsPanel != null) {
            this.ClearPanelChildrenSafely(this._a2EvActionsPanel);
            for (int i = 0; i < this._a2ActIdx.Length; i += 1) {
                int capAi = this._a2ActIdx[i];
                int capKind = i < this._a2ActKinds.Length ? this._a2ActKinds[i] : 0;
                string kindNm = this._a2ActKindNames[i];
                string tgt = this._a2ActTargets[i];
                bool hasMethodPick = (capKind == 3 && this._a2ScriptMethods != null && this._a2ScriptMethods.Length > 0);

                var row = new Grid();
                row.SetColumnDefinitions(hasMethodPick ? "Auto,*,Auto,Auto" : "Auto,*,Auto");
                row.ColumnSpacing = 4.0f;

                var pill = new Border();
                pill.CornerRadius = new CornerRadius(3.0f);
                pill.Padding = new Thickness(5.0f, 2.0f, 5.0f, 2.0f);
                this.BindThemeBackground(pill, "Theme.BgSurface");
                this.BindThemeBorder(pill, "Theme.Success");
                pill.BorderThickness = new Thickness(1.0f);
                var pillTxt = new TextBlock(kindNm);
                pillTxt.FontSize = 10.0f;
                this.BindThemeForeground(pillTxt, "Theme.Success");
                pill.Child = pillTxt;
                UIElement.SetGridColumn(pill, 0);

                var tgtBox = new TextBox();
                this.StyleStudioTextBox(tgtBox);
                tgtBox.Height = 21.0f;
                tgtBox.FontSize = 10.5f;
                tgtBox.Text = tgt;
                tgtBox.PlaceholderText = "Target / Args";
                tgtBox.LostFocus += (object s, RoutedEventArgs e) => {
                    string val = tgtBox.Text == null ? "" : tgtBox.Text.Trim();
                    string enc = self.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(capAi))
                               + self.EncodePayloadPair("extra.kind", EditorMath.IntToStr(capKind))
                               + self.EncodePayloadPair("extra.target", val);
                    self.DispatchCommand("anim2d_patch_script_action", enc);
                };
                tgtBox.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        string val = tgtBox.Text == null ? "" : tgtBox.Text.Trim();
                        string enc = self.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(capAi))
                                   + self.EncodePayloadPair("extra.kind", EditorMath.IntToStr(capKind))
                                   + self.EncodePayloadPair("extra.target", val);
                        self.DispatchCommand("anim2d_patch_script_action", enc);
                        ke.Handled = true;
                    }
                };
                UIElement.SetGridColumn(tgtBox, 1);

                var delBtn = new Button();
                delBtn.Width = 20.0f;
                delBtn.Height = 20.0f;
                delBtn.Padding = new Thickness(0.0f);
                delBtn.SetContent("×");
                this.StyleFlatButton(delBtn);
                this.BindThemeForeground(delBtn, "Theme.Danger");
                delBtn.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("anim2d_remove_script_action", self.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(capAi)));
                };
                UIElement.SetGridColumn(delBtn, hasMethodPick ? 3 : 2);

                row.AddChild(pill);
                row.AddChild(tgtBox);
                if (hasMethodPick) {
                    var pickBtn = this.MakeTinyButton("▾", this.BpLoc("TipPickRsMethod", "Pick method from bound .rs script", "从绑定 .rs 脚本选择方法"), "Theme.BgInput", "Theme.AccentHover", "");
                    pickBtn.Width = 22.0f;
                    pickBtn.Height = 21.0f;
                    pickBtn.Padding = new Thickness(0.0f);
                    pickBtn.Click += (object ps, RoutedEventArgs pe) => {
                        if (self._a2MethodPickPopup == null) {
                            self._a2MethodPickPopup = new Popup();
                            self._a2MethodPickPopup.Placement = "Bottom";
                            self._a2MethodPickPopup.StaysOpen = false;
                            var mBox = new Border();
                            mBox.Padding = new Thickness(4.0f);
                            self.StyleFloatingOverlaySurface(mBox, 5.0f);
                            self._a2MethodPickList = new StackPanel();
                            self._a2MethodPickList.Orientation = Orientation.Vertical;
                            self._a2MethodPickList.Spacing = 2.0f;
                            mBox.Child = self._a2MethodPickList;
                            self._a2MethodPickPopup.Child = mBox;
                        }
                        self.ClearPanelChildrenSafely(self._a2MethodPickList);
                        for (int mi = 0; mi < self._a2ScriptMethods.Length; mi += 1) {
                            string capM = self._a2ScriptMethods[mi];
                            var mb = new Button();
                            mb.Height = 22.0f;
                            mb.MinWidth = 148.0f;
                            mb.HorizontalContentAlignment = HorizontalAlignment.Left;
                            mb.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
                            mb.SetContent("</> " + capM + "()");
                            self.StyleFlatButton(mb);
                            mb.Click += (object ms, RoutedEventArgs me) => {
                                self._a2MethodPickPopup.IsOpen = false;
                                string enc = self.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(capAi))
                                           + self.EncodePayloadPair("extra.kind", EditorMath.IntToStr(capKind))
                                           + self.EncodePayloadPair("extra.name", capM)
                                           + self.EncodePayloadPair("extra.target", capM);
                                self.DispatchCommand("anim2d_patch_script_action", enc);
                            };
                            self._a2MethodPickList.AddChild(mb);
                        }
                        self._a2MethodPickPopup.PlacementTarget = pickBtn;
                        self._a2MethodPickPopup.IsOpen = true;
                    };
                    UIElement.SetGridColumn(pickBtn, 2);
                    row.AddChild(pickBtn);
                }
                row.AddChild(delBtn);
                this._a2EvActionsPanel.AddChild(row);
            }
        }
    }

    // -------------------------------------------------------------------------
    // Visual Thumbnail Frame Strip + 6 Color-Coded Collapsible Tracks
    // -------------------------------------------------------------------------
    internal string[] Anim2dUniqueSocketNames() {
        var uniq = new string[0];
        for (int i = 0; i < this._a2SockNames.Length; i += 1) {
            string sn = this._a2SockNames[i];
            if (sn == null || sn.Length == 0) { continue; }
            bool found = false;
            for (int j = 0; j < uniq.Length; j += 1) {
                if (uniq[j] == sn) { found = true; break; }
            }
            if (!found) { uniq.Push(sn); }
        }
        return uniq;
    }

    internal string Anim2dCleanTrackName(string raw) {
        if (raw == null) { return ""; }
        string s = raw;
        if (s.EndsWith(" [AllDir]")) { s = s.Substring(0, s.Length - 9); }
        if (s.EndsWith(" [.anim2d]")) { s = s.Substring(0, s.Length - 10); }
        return s;
    }

    internal void EnsureAnim2dInlineRenameBox() {
        if (this._a2InlineRenameBox != null) { return; }
        var self = this;
        var box = new TextBox();
        this.StyleStudioTextBox(box);
        box.FontSize = 10.5f;
        box.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        box.HorizontalAlignment = HorizontalAlignment.Left;
        box.VerticalAlignment = VerticalAlignment.Top;
        box.Visibility = Visibility.Collapsed;
        box.KeyDown += (object s, KeyEventArgs e) => {
            if (e == null) { return; }
            if (e.Key == KeyCode.Enter) {
                self.CommitAnim2dInlineRename();
                e.Handled = true;
            } else if (e.Key == KeyCode.Escape) {
                self.CancelAnim2dInlineRename();
                e.Handled = true;
            }
        };
        box.LostFocus += (object s, RoutedEventArgs e) => {
            if (self._a2InlineRenameBox != null && self._a2InlineRenameBox.Visibility == Visibility.Visible && !self._a2InlineRenameCommitted) {
                self.CommitAnim2dInlineRename();
            }
        };
        if (this._animTimelineDopeWrap != null) {
            this._animTimelineDopeWrap.AddChild(box);
        }
        this._a2InlineRenameBox = box;
    }

    internal void BeginAnim2dInlineRename(string kind, int idx, bool isDef, string initialText, float x, float y, float w, float h) {
        this.EnsureAnim2dInlineRenameBox();
        if (this._a2InlineRenameBox == null || this._animTimelineDopeWrap == null) { return; }
        this._a2InlineRenameKind = kind == null ? "" : kind;
        this._a2InlineRenameIdx = idx;
        this._a2InlineRenameIsDef = isDef;
        this._a2InlineRenameCommitted = false;
        this._a2InlineRenameBox.Text = initialText == null ? "" : initialText;
        this._a2InlineRenameBox.Margin = new Thickness(Math.Maxf(2.0f, x), Math.Maxf(1.0f, y), 0.0f, 0.0f);
        this._a2InlineRenameBox.Width = Math.Maxf(56.0f, w);
        this._a2InlineRenameBox.Height = Math.Maxf(18.0f, h);
        this._a2InlineRenameBox.Visibility = Visibility.Visible;
        this._a2InlineRenameBox.Focus();
    }

    internal void CommitAnim2dInlineRename() {
        if (this._a2InlineRenameBox == null || this._a2InlineRenameCommitted) { return; }
        this._a2InlineRenameCommitted = true;
        string nextName = this._a2InlineRenameBox.Text == null ? "" : this._a2InlineRenameBox.Text.Trim();
        string kind = this._a2InlineRenameKind;
        int idx = this._a2InlineRenameIdx;
        bool isDef = this._a2InlineRenameIsDef;
        this._a2InlineRenameBox.Visibility = Visibility.Collapsed;
        this._a2InlineRenameKind = "";
        this._a2InlineRenameIdx = -1;
        if (nextName.Length == 0 || idx < 0) { return; }
        if (kind == "marker") {
            string enc = this.EncodePayloadPair("extra.markerIndex", EditorMath.IntToStr(idx))
                       + this.EncodePayloadPair("textPayload", nextName);
            this.DispatchCommand("anim2d_rename_dir_marker", enc);
        } else {
            string enc = this.EncodePayloadPair("extra.kind", kind)
                       + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(idx))
                       + this.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0")
                       + this.EncodePayloadPair("textPayload", nextName);
            this.DispatchCommand("anim2d_rename_track", enc);
        }
    }

    internal void CancelAnim2dInlineRename() {
        this._a2InlineRenameCommitted = true;
        this._a2InlineRenameKind = "";
        this._a2InlineRenameIdx = -1;
        if (this._a2InlineRenameBox != null) {
            this._a2InlineRenameBox.Visibility = Visibility.Collapsed;
        }
    }

    internal string FormatAnim2dTimecode(float sec) {
        float clamped = Math.Maxf(0.0f, sec);
        int mins = (int)(clamped / 60.0f);
        float rem = clamped - (float)mins * 60.0f;
        string mStr = (mins < 10) ? ("0" + EditorMath.IntToStr(mins)) : EditorMath.IntToStr(mins);
        string rStr = (rem < 9.995f) ? ("0" + this.FormatFixed2(rem)) : this.FormatFixed2(rem);
        return mStr + ":" + rStr;
    }

    internal void DrawAnim2dTinyEye(DrawingContext dc, float cx, float cy, bool visible, uint col) {
        dc.StrokeRect(cx - 4.5f, cy - 2.8f, 9.0f, 5.6f, col, 1.0f);
        if (visible) {
            dc.FillRect(cx - 1.5f, cy - 1.5f, 3.0f, 3.0f, col);
        } else {
            dc.DrawLine(cx - 5.0f, cy + 3.5f, cx + 5.0f, cy - 3.5f, col, 1.1f);
        }
    }

    internal void DrawAnim2dTinyLock(DrawingContext dc, float cx, float cy, bool locked, uint col) {
        dc.StrokeRect(cx - 3.2f, cy - 0.5f, 6.4f, 4.5f, col, 1.0f);
        if (locked) {
            dc.FillRect(cx - 2.2f, cy + 0.5f, 4.4f, 2.5f, col);
            dc.DrawLine(cx - 2.0f, cy - 0.5f, cx - 2.0f, cy - 3.4f, col, 1.0f);
            dc.DrawLine(cx - 2.0f, cy - 3.4f, cx + 2.0f, cy - 3.4f, col, 1.0f);
            dc.DrawLine(cx + 2.0f, cy - 3.4f, cx + 2.0f, cy - 0.5f, col, 1.0f);
        } else {
            dc.DrawLine(cx - 2.0f, cy - 0.5f, cx - 2.0f, cy - 3.4f, col, 1.0f);
            dc.DrawLine(cx - 2.0f, cy - 3.4f, cx + 1.5f, cy - 3.4f, col, 1.0f);
        }
    }

    internal void DrawAnim2dTinyDelete(DrawingContext dc, float cx, float cy, uint col) {
        dc.DrawLine(cx - 3.0f, cy - 3.0f, cx + 3.0f, cy + 3.0f, col, 1.1f);
        dc.DrawLine(cx - 3.0f, cy + 3.0f, cx + 3.0f, cy - 3.0f, col, 1.1f);
    }

    internal void DrawAnim2dTrackHeaderTools(DrawingContext dc, float labelW, float curY, float rowH, bool visible, bool locked, bool canUp, bool canDn, uint swatchCol, uint txtCol, uint txtMutCol, uint accCol, uint dangerCol) {
        float cy = curY + Math.Minf(12.0f, rowH * 0.5f);
        if (rowH < 40.0f) { cy = curY + rowH * 0.5f; }
        this.DrawAnim2dTinyEye(dc, labelW - 78.0f, cy, visible, visible ? txtCol : dangerCol);
        this.DrawAnim2dTinyLock(dc, labelW - 63.0f, cy, locked, locked ? accCol : txtMutCol);
        dc.DrawText("↑", labelW - 55.0f, cy - 7.0f, 12.0f, 14.0f, "", 9.0f, canUp ? txtCol : txtMutCol, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText("↓", labelW - 43.0f, cy - 7.0f, 12.0f, 14.0f, "", 9.0f, canDn ? txtCol : txtMutCol, HorizontalAlignment.Center, VerticalAlignment.Center);
        this.DrawAnim2dTinyDelete(dc, labelW - 23.0f, cy, txtMutCol);
        dc.FillRect(labelW - 14.0f, cy - 4.0f, 8.0f, 8.0f, swatchCol);
    }

    internal float Anim2dKeyframeY(string kind, float curY, float rowH, float vol) {
        if (kind == "audio") {
            float topPad = 4.0f;
            float botPad = 4.0f;
            float norm = Math.Clampf(vol / 1.5f, 0.0f, 1.0f);
            return (curY + rowH - botPad) - norm * Math.Maxf(6.0f, rowH - topPad - botPad);
        }
        if (kind == "body") {
            return curY + rowH - 8.0f;
        }
        return curY + rowH * 0.5f;
    }

    internal void DrawAnim2dTrackKeyframes(DrawingContext dc, string kind, int rowIdx, bool isDefCol, float curY, float rowH, float labelW, float timelineW, uint lineCol, uint kfCol, uint selCol, uint stepCol) {
        float lastX = -1.0f;
        float lastY = 0.0f;
        int lastInterp = 0;
        bool hasLast = false;
        for (int i = 0; i < this._a2KfKind.Length; i += 1) {
            if (this._a2KfKind[i] != kind || this._a2KfRowIdx[i] != rowIdx || this._a2KfIsDef[i] != isDefCol) { continue; }
            float kTime = this._a2KfTime[i];
            float kVol = (i < this._a2KfVol.Length) ? this._a2KfVol[i] : 1.0f;
            if (this._a2DragSpanKind == 7 && this._a2DragKfKind == kind && this._a2DragKfRowIdx == rowIdx && this._a2DragKfIsDef == isDefCol && this._a2DragKfIdx == this._a2KfLocalIdx[i]) {
                kTime = this._a2DragKfCurTime;
                kVol = this._a2DragKfCurVol;
            }
            float kx = this.AnimTimelineTimeToX(kTime, labelW, timelineW);
            float ky = this.Anim2dKeyframeY(kind, curY, rowH, kVol);
            if (hasLast) {
                if (lastInterp == 1) {
                    dc.DrawLine(lastX, lastY, kx, lastY, stepCol, 1.4f);
                    dc.DrawLine(kx, lastY, kx, ky, stepCol, 1.4f);
                } else {
                    dc.DrawLine(lastX, lastY, kx, ky, lineCol, 1.4f);
                }
            }
            lastX = kx;
            lastY = ky;
            lastInterp = (i < this._a2KfInterp.Length) ? this._a2KfInterp[i] : 0;
            hasLast = true;
        }
        for (int i = 0; i < this._a2KfKind.Length; i += 1) {
            if (this._a2KfKind[i] != kind || this._a2KfRowIdx[i] != rowIdx || this._a2KfIsDef[i] != isDefCol) { continue; }
            float kTime = this._a2KfTime[i];
            float kVol = (i < this._a2KfVol.Length) ? this._a2KfVol[i] : 1.0f;
            if (this._a2DragSpanKind == 7 && this._a2DragKfKind == kind && this._a2DragKfRowIdx == rowIdx && this._a2DragKfIsDef == isDefCol && this._a2DragKfIdx == this._a2KfLocalIdx[i]) {
                kTime = this._a2DragKfCurTime;
                kVol = this._a2DragKfCurVol;
            }
            float kx = this.AnimTimelineTimeToX(kTime, labelW, timelineW);
            float ky = this.Anim2dKeyframeY(kind, curY, rowH, kVol);
            int interp = (i < this._a2KfInterp.Length) ? this._a2KfInterp[i] : 0;
            bool isSel = (i < this._a2KfSel.Length) && this._a2KfSel[i];
            uint dCol = isSel ? selCol : ((interp == 1) ? stepCol : kfCol);
            float r = isSel ? 5.0f : 4.2f;
            if (interp == 1) {
                dc.FillRect(kx - r + 1.0f, ky - r + 1.0f, (r - 1.0f) * 2.0f, (r - 1.0f) * 2.0f, dCol);
                dc.StrokeRect(kx - r, ky - r, r * 2.0f, r * 2.0f, selCol, isSel ? 1.5f : 0.8f);
            } else {
                dc.DrawLine(kx, ky - r, kx + r, ky, dCol, 1.8f);
                dc.DrawLine(kx + r, ky, kx, ky + r, dCol, 1.8f);
                dc.DrawLine(kx, ky + r, kx - r, ky, dCol, 1.8f);
                dc.DrawLine(kx - r, ky, kx, ky - r, dCol, 1.8f);
                dc.FillRect(kx - 2.0f, ky - 2.0f, 4.0f, 4.0f, isSel ? selCol : dCol);
            }
        }
    }

    internal float RebuildAnim2dFlatTrackIndex(float bodyTop) {
        this._a2FlatKind = new string[0];
        this._a2FlatIdx = new int[0];
        this._a2FlatY = new float[0];
        this._a2FlatH = new float[0];
        this._a2FlatCanUp = new bool[0];
        this._a2FlatCanDown = new bool[0];

        float groupH = 24.0f;
        float visualRowH = 34.0f;
        float laneH = 26.0f;
        float audioRowH = 28.0f;
        float y = 0.0f;

        // Group 1: VISUAL [+] (ALL visual tracks 0..N-1 render equal frame-thumbnail cards!)
        this._a2FlatKind.Push("grp_visual");
        this._a2FlatIdx.Push(0);
        this._a2FlatY.Push(y);
        this._a2FlatH.Push(groupH);
        this._a2FlatCanUp.Push(false);
        this._a2FlatCanDown.Push(false);
        y += groupH;

        if (this._a2GrpVisualOpen) {
            int vtCount = this._a2VtIdx.Length;
            if (vtCount > 0) {
                for (int vi = 0; vi < vtCount; vi += 1) {
                    this._a2FlatKind.Push("vtrack");
                    this._a2FlatIdx.Push(vi);
                    this._a2FlatY.Push(y);
                    this._a2FlatH.Push(visualRowH);
                    this._a2FlatCanUp.Push(vi > 0);
                    this._a2FlatCanDown.Push(vi + 1 < vtCount);
                    y += visualRowH;
                }
            } else if (this._a2HasPrimaryTrack || this._a2FrameSliceNames.Length > 0) {
                this._a2FlatKind.Push("body");
                this._a2FlatIdx.Push(0);
                this._a2FlatY.Push(y);
                this._a2FlatH.Push(visualRowH);
                this._a2FlatCanUp.Push(false);
                this._a2FlatCanDown.Push(false);
                y += visualRowH;
            }
        }

        // Group 2: MOUNT [+] (Hitbox / Hurtbox / Trigger / AnchorPoint)
        this._a2FlatKind.Push("grp_mount");
        this._a2FlatIdx.Push(0);
        this._a2FlatY.Push(y);
        this._a2FlatH.Push(groupH);
        this._a2FlatCanUp.Push(false);
        this._a2FlatCanDown.Push(false);
        y += groupH;

        if (this._a2GrpMountOpen) {
            int mtCount = this._a2ColNames.Length;
            for (int ci = 0; ci < mtCount; ci += 1) {
                this._a2FlatKind.Push("mount");
                this._a2FlatIdx.Push(ci);
                this._a2FlatY.Push(y);
                this._a2FlatH.Push(laneH);
                this._a2FlatCanUp.Push(ci > 0);
                this._a2FlatCanDown.Push(ci + 1 < mtCount);
                y += laneH;
            }
        }

        // Group 3: AUDIO [+]
        this._a2FlatKind.Push("grp_audio");
        this._a2FlatIdx.Push(0);
        this._a2FlatY.Push(y);
        this._a2FlatH.Push(groupH);
        this._a2FlatCanUp.Push(false);
        this._a2FlatCanDown.Push(false);
        y += groupH;

        if (this._a2GrpAudioOpen) {
            int audioCount = 0;
            for (int sai = 0; sai < this._a2SaTimeSec.Length; sai += 1) {
                if (sai < this._a2SaKinds.Length && this._a2SaKinds[sai] == 0) { audioCount += 1; }
            }
            int audioSeen = 0;
            for (int sai = 0; sai < this._a2SaTimeSec.Length; sai += 1) {
                if (sai >= this._a2SaKinds.Length || this._a2SaKinds[sai] != 0) { continue; }
                this._a2FlatKind.Push("audio");
                this._a2FlatIdx.Push(sai);
                this._a2FlatY.Push(y);
                this._a2FlatH.Push(audioRowH);
                this._a2FlatCanUp.Push(audioSeen > 0);
                this._a2FlatCanDown.Push(audioSeen + 1 < audioCount);
                audioSeen += 1;
                y += audioRowH;
            }
        }

        // Group 4: EVENT & WINDOW [+]
        this._a2FlatKind.Push("grp_eventwin");
        this._a2FlatIdx.Push(0);
        this._a2FlatY.Push(y);
        this._a2FlatH.Push(groupH);
        this._a2FlatCanUp.Push(false);
        this._a2FlatCanDown.Push(false);
        y += groupH;

        if (this._a2GrpEventWinOpen) {
            int evCount = this._aEvTimes.Length;
            for (int ei = 0; ei < evCount; ei += 1) {
                this._a2FlatKind.Push("event");
                this._a2FlatIdx.Push(ei);
                this._a2FlatY.Push(y);
                this._a2FlatH.Push(laneH);
                this._a2FlatCanUp.Push(ei > 0);
                this._a2FlatCanDown.Push(ei + 1 < evCount);
                y += laneH;
            }
            int winCount = 0;
            for (int sai = 0; sai < this._a2SaTimeSec.Length; sai += 1) {
                if (sai < this._a2SaKinds.Length && this._a2SaKinds[sai] != 0) { winCount += 1; }
            }
            int winSeen = 0;
            for (int sai = 0; sai < this._a2SaTimeSec.Length; sai += 1) {
                if (sai < this._a2SaKinds.Length && this._a2SaKinds[sai] == 0) { continue; }
                this._a2FlatKind.Push("window");
                this._a2FlatIdx.Push(sai);
                this._a2FlatY.Push(y);
                this._a2FlatH.Push(laneH);
                this._a2FlatCanUp.Push(winSeen > 0);
                this._a2FlatCanDown.Push(winSeen + 1 < winCount);
                winSeen += 1;
                y += laneH;
            }
        }

        return y;
    }

    internal void ScrollAnim2dTracksBy(float deltaY) {
        if (this._animTimelineDopeCanvas == null) { return; }
        float h = Math.Maxf(100.0f, this._animTimelineDopeCanvas.ActualHeight > 10.0f ? this._animTimelineDopeCanvas.ActualHeight : 180.0f);
        float rulerH = 26.0f;
        float bodyTop = rulerH;
        float totalH = this.RebuildAnim2dFlatTrackIndex(bodyTop);
        float viewH = Math.Maxf(20.0f, h - bodyTop);
        float maxScroll = Math.Maxf(0.0f, totalH - viewH);
        this._a2LastMaxTrackScrollY = maxScroll;
        this._a2TrackScrollY = Math.Clampf(this._a2TrackScrollY + deltaY, 0.0f, maxScroll);
        this._animTimelineDopeCanvas.InvalidateDraw();
    }

    internal void DrawAnim2dDiamond(DrawingContext dc, float cx, float cy, float r, uint fillCol, uint strokeCol, bool hollow) {
        dc.PushTransform(cx, cy, 1.0f, 1.0f, 45.0f);
        if (!hollow) {
            dc.FillRect(-r, -r, r * 2.0f, r * 2.0f, fillCol);
        } else {
            dc.FillRect(-r, -r, r * 2.0f, r * 2.0f, this.ThemeRgba("Theme.BgDeep", 240u));
        }
        dc.StrokeRect(-r, -r, r * 2.0f, r * 2.0f, strokeCol, 1.4f);
        dc.PopTransform();
    }

    internal void OpenAnim2dGroupQuickAddMenu(string groupKind, float screenX, float screenY) {
        var self = this;
        if (this._a2GroupAddMenu != null) {
            this._a2GroupAddMenu.IsOpen = false;
            this._a2GroupAddMenu.DisposeSubtree();
            this._a2GroupAddMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        if (groupKind == "grp_mount") {
            MenuItem miHit = this.MakeStudioMenuItem("collider_2d", this.BpLoc("MenuAddHitboxTrack", "Hitbox", "攻击框 (Hitbox)"), "", false, false, "Theme.Danger");
            miHit.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", "0")
                           + self.EncodePayloadPair("extra.start", self.FloatToStr(self._animCurTime))
                           + self.EncodePayloadPair("extra.end", self.FloatToStr(self._animCurTime + 0.12f));
                self.DispatchCommand("anim2d_add_mount", enc);
            };
            cm.AddItem(miHit);

            MenuItem miHurt = this.MakeStudioMenuItem("collider_2d", this.BpLoc("MenuAddHurtboxTrack", "Hurtbox", "受击框 (Hurtbox)"), "", false, false, "Theme.Success");
            miHurt.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", "1")
                           + self.EncodePayloadPair("extra.start", "0")
                           + self.EncodePayloadPair("extra.end", "-1");
                self.DispatchCommand("anim2d_add_mount", enc);
            };
            cm.AddItem(miHurt);

            MenuItem miTrig = this.MakeStudioMenuItem("diamond_hollow", this.BpLoc("MenuAddTriggerTrack", "Trigger", "触发区 (Trigger)"), "", false, false, "Theme.Warning");
            miTrig.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", "2")
                           + self.EncodePayloadPair("extra.start", self.FloatToStr(self._animCurTime))
                           + self.EncodePayloadPair("extra.end", self.FloatToStr(self._animCurTime + 0.12f));
                self.DispatchCommand("anim2d_add_mount", enc);
            };
            cm.AddItem(miTrig);

            MenuItem miAnc = this.MakeStudioMenuItem("pivot", this.BpLoc("MenuAddAnchorTrack", "AnchorPoint", "挂点 (AnchorPoint)"), "", false, false, "Theme.Info");
            miAnc.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", "3")
                           + self.EncodePayloadPair("extra.start", "0")
                           + self.EncodePayloadPair("extra.end", "-1");
                self.DispatchCommand("anim2d_add_mount", enc);
            };
            cm.AddItem(miAnc);
        } else {
            MenuItem miEv = this.MakeStudioMenuItem("event_flag", this.BpLoc("MenuAddEventTrack", "Event", "脚本事件 (Event)"), "", false, false, "Theme.Warning");
            miEv.Click += (object s, RoutedEventArgs e) => {
                string nm = "Event_" + EditorMath.IntToStr(self._aEvTimes.Length + 1);
                string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                           + self.EncodePayloadPair("textPayload", nm);
                self.DispatchCommand("motion_add_event", enc);
            };
            cm.AddItem(miEv);

            MenuItem miWin = this.MakeStudioMenuItem("step", this.BpLoc("MenuAddWindowTrack", "Combat Window (Cancel / Invuln)", "战斗窗口 (Cancel / Invuln)"), "", false, false, "Theme.Info");
            miWin.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", "0")
                           + self.EncodePayloadPair("textPayload", "Cancel")
                           + self.EncodePayloadPair("extra.start", self.FloatToStr(self._animCurTime))
                           + self.EncodePayloadPair("extra.end", self.FloatToStr(self._animCurTime + 0.16f));
                self.DispatchCommand("anim2d_add_window", enc);
            };
            cm.AddItem(miWin);
        }
        this._a2GroupAddMenu = cm;
        cm.Open(this, screenX, screenY);
    }

    internal string FormatAnim2dVisualTrackLabel(int vi) {
        string baseNm = (vi >= 0 && vi < this._a2VtName.Length) ? this._a2VtName[vi] : "Visual";
        bool hasSkin = (vi >= 0 && vi < this._a2VtHasSkin.Length) && this._a2VtHasSkin[vi];
        string attach = (vi >= 0 && vi < this._a2VtAttach.Length) ? this._a2VtAttach[vi] : "";
        int blend = (vi >= 0 && vi < this._a2VtBlend.Length) ? this._a2VtBlend[vi] : 0;
        string suffix = "";
        if (hasSkin) { suffix = suffix + " [Skin]"; }
        if (blend == 1 && attach.Length > 0) {
            suffix = suffix + " (Add · @" + attach + ")";
        } else if (blend == 2 && attach.Length > 0) {
            suffix = suffix + " (Mul · @" + attach + ")";
        } else if (attach.Length > 0) {
            suffix = suffix + " (@" + attach + ")";
        } else if (blend == 1) {
            suffix = suffix + " (Add)";
        } else if (blend == 2) {
            suffix = suffix + " (Mul)";
        }
        return baseNm + suffix;
    }

    internal void RenderAnim2dFrameStrip(DrawingContext dc) {
        if (dc == null || this._animTimelineDopeCanvas == null) { return; }
        float w = Math.Maxf(200.0f, this._animTimelineDopeCanvas.ActualWidth > 10.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f);
        float h = Math.Maxf(100.0f, this._animTimelineDopeCanvas.ActualHeight > 10.0f ? this._animTimelineDopeCanvas.ActualHeight : 180.0f);

        uint bgCol = this.ThemeRgba("Theme.BgDeep", 255u);
        uint hdrCol = this.ThemeRgba("Theme.BgHeader", 255u);
        uint panelCol = this.ThemeRgba("Theme.BgPanel", 255u);
        uint surfaceCol = this.ThemeRgba("Theme.BgSurface", 255u);
        uint gridCol = this.ThemeRgba("Theme.Border", 145u);
        uint subGridCol = this.ThemeRgba("Theme.BorderSubtle", 105u);
        uint txtCol = this.ThemeRgba("Theme.TextSecondary", 255u);
        uint txtPriCol = this.ThemeRgba("Theme.TextPrimary", 255u);
        uint txtMutCol = this.ThemeRgba("Theme.TextMuted", 255u);
        uint accCol = this.ThemeRgba("Theme.Accent", 255u);
        uint accHoverCol = this.ThemeRgba("Theme.AccentHover", 255u);
        uint accBgCol = this.ThemeRgba("Theme.BgSelected", 215u);
        uint infoCol = this.ThemeRgba("Theme.Info", 255u);
        uint warnCol = this.ThemeRgba("Theme.Warning", 255u);
        uint purpleCol = this.ThemeRgba("Theme.Purple", 255u);
        uint dangerCol = this.ThemeRgba("Theme.Danger", 255u);
        uint successCol = this.ThemeRgba("Theme.Success", 255u);

        // Group header tinted band colors matching v4 concept render
        uint grpVisBg = this.ThemeRgba("Theme.Accent", 44u);
        uint grpMntBg = this.ThemeRgba("Theme.Warning", 40u);
        uint grpAudBg = this.ThemeRgba("Theme.Purple", 44u);
        uint grpEvBg = this.ThemeRgba("Theme.Info", 40u);

        // Track fill/border colors matching v4 concept render
        uint frameCardBg = this.ThemeRgba("Theme.BgInput", 240u);
        uint hurtFill = this.ThemeRgba("Theme.Success", 62u);
        uint hurtStroke = this.ThemeRgba("Theme.Success", 215u);
        uint hitFill = this.ThemeRgba("Theme.Danger", 72u);
        uint hitStroke = this.ThemeRgba("Theme.Danger", 235u);
        uint trigFill = this.ThemeRgba("Theme.Warning", 62u);
        uint trigStroke = this.ThemeRgba("Theme.Warning", 220u);
        uint audFill = this.ThemeRgba("Theme.Purple", 68u);
        uint audStroke = this.ThemeRgba("Theme.Purple", 210u);
        uint audWaveCol = this.ThemeRgba("Theme.Purple", 255u);
        uint winFill = this.ThemeRgba("Theme.Info", 55u);
        uint winStroke = this.ThemeRgba("Theme.Info", 215u);
        uint winHatchCol = this.ThemeRgba("Theme.Info", 95u);

        dc.FillRect(0.0f, 0.0f, w, h, bgCol);
        float labelW = 196.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float rulerH = 26.0f;
        float bodyTop = rulerH;

        float totalTracksH = this.RebuildAnim2dFlatTrackIndex(bodyTop);
        float viewH = Math.Maxf(20.0f, h - bodyTop);
        float maxScrollY = Math.Maxf(0.0f, totalTracksH - viewH);
        this._a2LastMaxTrackScrollY = maxScrollY;
        this._a2TrackScrollY = Math.Clampf(this._a2TrackScrollY, 0.0f, maxScrollY);

        // Single-Cycle Time Ruler Row: 0.00s (F0)  0.08s (F1)  0.16s (F2)  0.24s (F3)  0.32s
        dc.FillRect(0.0f, 0.0f, w, rulerH, hdrCol);
        dc.DrawLine(labelW, 0.0f, labelW, h, gridCol, 1.0f);
        dc.DrawLine(0.0f, rulerH, w, rulerH, gridCol, 1.0f);

        float rulerFps = (this._animClipFps > 0.5f) ? this._animClipFps : 12.0f;
        int f0Count = this._a2FrameStartSec.Length;
        bool useDirectFrameTicks = (f0Count > 0 && f0Count <= 12 && this._animViewStart <= 0.001f && Math.Absf(this._animViewEnd - this._animDuration) < 0.01f);
        if (useDirectFrameTicks) {
            float lastLblX = -999.0f;
            for (int fi = 0; fi < f0Count; fi += 1) {
                float tTick = this._a2FrameStartSec[fi];
                float tx = this.AnimTimelineTimeToX(tTick, labelW, timelineW);
                dc.DrawLine(tx, rulerH - 7.0f, tx, rulerH, gridCol, 1.0f);
                dc.DrawLine(tx, bodyTop, tx, h, subGridCol, 0.5f);
                if (tx - lastLblX >= 58.0f) {
                    string lbl = this.FormatFixed2(tTick) + "s (F" + EditorMath.IntToStr(fi) + ")";
                    dc.DrawText(lbl, tx + 3.0f, 4.0f, 72.0f, rulerH - 6.0f, "", 10.0f, txtCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                    lastLblX = tx;
                }
            }
            float endX = this.AnimTimelineTimeToX(this._animDuration, labelW, timelineW);
            dc.DrawLine(endX, rulerH - 7.0f, endX, rulerH, gridCol, 1.0f);
            dc.DrawLine(endX, bodyTop, endX, h, subGridCol, 0.5f);
            dc.DrawText(this.FormatFixed2(this._animDuration) + "s", endX - 44.0f, 4.0f, 42.0f, rulerH - 6.0f, "", 10.0f, txtMutCol, HorizontalAlignment.Right, VerticalAlignment.Center);
        } else {
            int ticks = EditorMath.Clampi((int)(timelineW / 78.0f), 4, 14);
            float span = this.AnimTimelineViewSpan();
            for (int ti = 0; ti <= ticks; ti += 1) {
                float frac = (float)ti / (float)ticks;
                float tx = labelW + frac * timelineW;
                dc.DrawLine(tx, rulerH - 7.0f, tx, rulerH, gridCol, 1.0f);
                dc.DrawLine(tx, bodyTop, tx, h, subGridCol, 0.5f);
                float tTick = this._animViewStart + frac * span;
                int fNum = EditorMath.RoundToInt(tTick * rulerFps);
                string tickLbl = (ti == ticks)
                    ? (this.FormatFixed2(tTick) + "s")
                    : (this.FormatFixed2(tTick) + "s (F" + EditorMath.IntToStr(fNum) + ")");
                if (ti == ticks) {
                    dc.DrawText(tickLbl, tx - 48.0f, 4.0f, 46.0f, rulerH - 6.0f, "", 10.0f, txtMutCol, HorizontalAlignment.Right, VerticalAlignment.Center);
                } else {
                    dc.DrawText(tickLbl, tx + 3.0f, 4.0f, 70.0f, rulerH - 6.0f, "", 10.0f, txtCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                }
            }
        }

        // Draw A/B Work-Area loop range highlight on the ruler when enabled
        if (this._a2V4WorkAreaEnabled || (this._a2MarkerPlayEnd > this._a2MarkerPlayStart + 0.005f &&
            (this._a2MarkerPlayStart > 0.002f || this._a2MarkerPlayEnd < this._animDuration - 0.002f))) {
            float waX0 = Math.Maxf(labelW, this.AnimTimelineTimeToX(this._a2MarkerPlayStart, labelW, timelineW));
            float waX1 = Math.Minf(w, this.AnimTimelineTimeToX(this._a2MarkerPlayEnd, labelW, timelineW));
            if (waX1 > waX0 + 2.0f) {
                dc.FillRect(waX0, 0.0f, waX1 - waX0, 5.0f, accCol);
                dc.DrawLine(waX0, 0.0f, waX0, rulerH, accHoverCol, 2.0f);
                dc.DrawLine(waX1, 0.0f, waX1, rulerH, accHoverCol, 2.0f);
            }
        }

        string dirBadgeNum = (this._anim2dDirSlot < 10 ? "0" : "") + EditorMath.IntToStr(this._anim2dDirSlot);

        // Scrollable 4-Group Single-Cycle Rows
        dc.PushClip(0.0f, bodyTop, w, viewH);
        for (int ri = 0; ri < this._a2FlatKind.Length; ri += 1) {
            string rk = this._a2FlatKind[ri];
            int rIdx = this._a2FlatIdx[ri];
            float curY = bodyTop + this._a2FlatY[ri] - this._a2TrackScrollY;
            float rowH = this._a2FlatH[ri];
            if (curY + rowH <= bodyTop || curY >= h) { continue; }
            float clipY0 = Math.Maxf(bodyTop, curY);
            float clipH = Math.Maxf(1.0f, Math.Minf(h, curY + rowH) - clipY0);

            if (rk == "grp_visual" || rk == "grp_mount" || rk == "grp_audio" || rk == "grp_eventwin") {
                uint bandBg = grpVisBg;
                uint lblCol = accHoverCol;
                string gTitle = "VISUAL";
                bool isOpen = this._a2GrpVisualOpen;
                if (rk == "grp_mount") {
                    bandBg = grpMntBg; lblCol = warnCol; gTitle = "MOUNT"; isOpen = this._a2GrpMountOpen;
                } else if (rk == "grp_audio") {
                    bandBg = grpAudBg; lblCol = purpleCol; gTitle = "AUDIO"; isOpen = this._a2GrpAudioOpen;
                } else if (rk == "grp_eventwin") {
                    bandBg = grpEvBg; lblCol = infoCol; gTitle = "EVENT & WINDOW"; isOpen = this._a2GrpEventWinOpen;
                }
                dc.FillRect(0.0f, curY, w, rowH, bandBg);
                dc.DrawLine(0.0f, curY + rowH, w, curY + rowH, gridCol, 1.0f);
                dc.DrawText((isOpen ? "▾ " : "▸ ") + gTitle, 8.0f, curY, labelW - 34.0f, rowH, "", 10.5f, lblCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                // Inline [+] button at right edge of track-header column
                dc.DrawText("+", labelW - 24.0f, curY, 20.0f, rowH, "", 13.0f, lblCol, HorizontalAlignment.Center, VerticalAlignment.Center);
                continue;
            }

            if (rk == "vtrack" || rk == "body") {
                int vi = (rk == "vtrack" && rIdx >= 0 && rIdx < this._a2VtIdx.Length) ? this._a2VtIdx[rIdx] : 0;
                bool vis = (rk == "vtrack" && rIdx < this._a2VtVisible.Length) ? this._a2VtVisible[rIdx] : this._a2PrimaryVisible;
                bool lck = (rk == "vtrack" && rIdx < this._a2VtLocked.Length) ? this._a2VtLocked[rIdx] : this._a2PrimaryLocked;
                bool isSelRow = (this._a2SelFocusKind == "visual_track" && this._a2SelFocusIdx == vi)
                    || (rk == "vtrack" && rIdx < this._a2VtSelected.Length && this._a2VtSelected[rIdx]);
                string vLabel = (rk == "vtrack") ? this.FormatAnim2dVisualTrackLabel(rIdx) : this._a2PrimaryTrackName;

                dc.FillRect(0.0f, curY, w, rowH, bgCol);
                dc.FillRect(0.0f, curY, labelW, rowH, isSelRow ? accBgCol : panelCol);
                if (isSelRow) { dc.FillRect(0.0f, curY, 3.0f, rowH, accCol); }
                dc.DrawLine(0.0f, curY + rowH, w, curY + rowH, subGridCol, 1.0f);
                dc.DrawText(vLabel, 14.0f, curY, labelW - 60.0f, rowH, "", 10.5f, vis ? (isSelRow ? txtPriCol : txtCol) : txtMutCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                this.DrawAnim2dTinyEye(dc, labelW - 36.0f, curY + rowH * 0.5f, vis, vis ? txtMutCol : dangerCol);
                this.DrawAnim2dTinyLock(dc, labelW - 18.0f, curY + rowH * 0.5f, lck, lck ? warnCol : txtMutCol);

                dc.PushClip(labelW, clipY0, Math.Maxf(20.0f, w - labelW), clipH);
                int drawnCards = 0;
                for (int fi = 0; fi < this._a2VfTrackIdx.Length; fi += 1) {
                    if (this._a2VfTrackIdx[fi] != vi) { continue; }
                    drawnCards += 1;
                    int fLocal = this._a2VfFrameIdx[fi];
                    float t0 = this._a2VfStartSec[fi];
                    float dur = this._a2VfDurSec[fi];
                    if (this._a2DragSpanKind == 1 && this._a2DragVisualTrackIdx == vi && this._a2DragSpanRowIdx == fLocal) {
                        dur = Math.Maxf(0.01f, this._a2DragSpanCurEnd - t0);
                    }
                    float x0 = this.AnimTimelineTimeToX(t0, labelW, timelineW);
                    float x1 = this.AnimTimelineTimeToX(t0 + dur, labelW, timelineW);
                    float cardX = x0 + 2.0f;
                    float cardY = curY + 3.0f;
                    float cardW = Math.Maxf(14.0f, (x1 - x0) - 4.0f);
                    float cardH = rowH - 6.0f;
                    bool isSelF = (fi < this._a2VfSelected.Length) && this._a2VfSelected[fi];
                    bool hasDirOv = (fi < this._a2VfHasDirOv.Length) && this._a2VfHasDirOv[fi];
                    bool flipX = (fi < this._a2VfFlipX.Length) && this._a2VfFlipX[fi];

                    dc.FillRoundedRect(cardX, cardY, cardW, cardH, 4.0f, 4.0f, isSelF ? accBgCol : frameCardBg, -1);
                    dc.StrokeRoundedRect(cardX, cardY, cardW, cardH, 4.0f, 4.0f, isSelF ? accCol : gridCol, isSelF ? 1.5f : 1.0f);

                    string fUri = (fi < this._a2VfUri.Length && this._a2VfUri[fi].Length > 0) ? this._a2VfUri[fi] : this._a2AtlasUri;
                    if (fUri.Length > 0 && cardW >= 16.0f) {
                        float u0 = this._a2VfU0[fi];
                        float v0 = this._a2VfV0[fi];
                        float u1 = this._a2VfU1[fi];
                        float v1 = this._a2VfV1[fi];
                        float du = Math.Maxf(0.0001f, u1 - u0);
                        float dv = Math.Maxf(0.0001f, v1 - v0);
                        int twPx = (fi < this._a2VfTexW.Length && this._a2VfTexW[fi] > 0) ? this._a2VfTexW[fi] : this._a2AtlasW;
                        int thPx = (fi < this._a2VfTexH.Length && this._a2VfTexH[fi] > 0) ? this._a2VfTexH[fi] : this._a2AtlasH;
                        float aspect = du / dv;
                        if (twPx > 0 && thPx > 0) {
                            aspect = (du * (float)twPx) / Math.Maxf(1.0f, dv * (float)thPx);
                        }
                        float thumbMaxH = Math.Maxf(10.0f, cardH - 4.0f);
                        float thumbMaxW = Math.Minf(cardW - 8.0f, thumbMaxH * 1.6f);
                        float dw = thumbMaxW;
                        float dh = dw / Math.Maxf(0.15f, aspect);
                        if (dh > thumbMaxH) {
                            dh = thumbMaxH;
                            dw = dh * Math.Maxf(0.15f, aspect);
                        }
                        float fx = cardX + 5.0f;
                        float fy = cardY + (cardH - dh) * 0.5f;
                        float atlasDrawW = dw / du;
                        float atlasDrawH = dh / dv;
                        dc.PushClip(fx, fy, dw, dh);
                        if (flipX) {
                            dc.PushTransform(fx + dw * 0.5f, fy + dh * 0.5f, -1.0f, 1.0f, 0.0f);
                            dc.DrawImage(fUri, -dw * 0.5f - u0 * atlasDrawW, -dh * 0.5f - v0 * atlasDrawH, atlasDrawW, atlasDrawH, 4294967295u);
                            dc.PopTransform();
                        } else {
                            dc.DrawImage(fUri, fx - u0 * atlasDrawW, fy - v0 * atlasDrawH, atlasDrawW, atlasDrawH, 4294967295u);
                        }
                        dc.PopClip();
                    }
                    if (hasDirOv && cardW >= 18.0f) {
                        dc.FillEllipse(cardX + cardW - 6.0f, cardY + 6.0f, 2.8f, 2.8f, warnCol, -1);
                    }
                }
                if (drawnCards == 0 && vi == 0 && this._a2FrameSliceNames.Length == 0) {
                    dc.DrawText(this.LocText("TipClickSliceAppend", "Click Atlas Slices on right to add frames"),
                        labelW + 10.0f, curY, timelineW - 20.0f, rowH, "", 10.0f, txtMutCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                }

                this.DrawAnim2dTrackKeyframes(dc, "visual", vi, false, curY, rowH, labelW, timelineW, accHoverCol, warnCol, txtPriCol, infoCol);

                if (this._a2DraggingFrameIdx >= 0 && this._a2DragVisualTrackIdx == vi && this._a2FrameDragMoved && this._a2DropTargetFrameIdx >= 0 && this._aDropInsertXValid()) {
                    float gx = this.AnimTimelineTimeToX(this._animCurTime, labelW, timelineW);
                    for (int fi = 0; fi < this._a2VfTrackIdx.Length; fi += 1) {
                        if (this._a2VfTrackIdx[fi] == vi && this._a2VfFrameIdx[fi] == this._a2DropTargetFrameIdx) {
                            float seamT = (this._a2DropTargetFrameIdx > this._a2DraggingFrameIdx)
                                ? (this._a2VfStartSec[fi] + this._a2VfDurSec[fi])
                                : this._a2VfStartSec[fi];
                            gx = this.AnimTimelineTimeToX(seamT, labelW, timelineW);
                            break;
                        }
                    }
                    dc.DrawLine(gx, curY + 2.0f, gx, curY + rowH - 2.0f, accCol, 2.5f);
                }
                dc.PopClip();
                continue;
            }

            // Standard Group 2 / 3 / 4 Track Rows
            dc.FillRect(0.0f, curY, w, rowH, bgCol);
            dc.DrawLine(0.0f, curY + rowH, w, curY + rowH, subGridCol, 1.0f);

            if (rk == "mount") {
                int ci = rIdx;
                int role = this._a2ColRoles[ci];
                int colIdxVal = ci < this._a2ColIdx.Length ? this._a2ColIdx[ci] : ci;
                bool vis = (ci < this._a2ColVisibleFlags.Length) ? this._a2ColVisibleFlags[ci] : true;
                bool lck = (ci < this._a2ColLockedFlags.Length) ? this._a2ColLockedFlags[ci] : false;
                bool byDir = (ci < this._a2ColByDir.Length) && this._a2ColByDir[ci];
                bool isKeyDir = (ci < this._a2ColIsKeyDir.Length) && this._a2ColIsKeyDir[ci];
                bool hasEq = (ci < this._a2ColHasEquip.Length) && this._a2ColHasEquip[ci];
                bool isSelRow = (this._a2SelFocusKind == "mount" && this._a2SelFocusIdx == colIdxVal)
                    || (ci < this._a2ColSelected.Length && this._a2ColSelected[ci]);

                dc.FillRect(0.0f, curY, labelW, rowH, isSelRow ? accBgCol : panelCol);
                if (isSelRow) { dc.FillRect(0.0f, curY, 3.0f, rowH, accCol); }
                string mTitle = this._a2ColNames[ci] + (hasEq ? " [Equip]" : "");
                dc.DrawText(mTitle, 14.0f, curY, labelW - 60.0f, rowH, "", 10.5f, vis ? (isSelRow ? txtPriCol : txtCol) : txtMutCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                this.DrawAnim2dTinyEye(dc, labelW - 36.0f, curY + rowH * 0.5f, vis, vis ? txtMutCol : dangerCol);
                this.DrawAnim2dTinyLock(dc, labelW - 18.0f, curY + rowH * 0.5f, lck, lck ? warnCol : txtMutCol);

                dc.PushClip(labelW, clipY0, Math.Maxf(20.0f, w - labelW), clipH);
                float cSt = (this._a2DragSpanKind == 3 && this._a2DragSpanRowIdx == ci) ? this._a2DragSpanCurStart : this._a2ColStartSec[ci];
                float cEn = (this._a2DragSpanKind == 3 && this._a2DragSpanRowIdx == ci) ? this._a2DragSpanCurEnd : this._a2ColEndSec[ci];
                float cx0 = this.AnimTimelineTimeToX(cSt, labelW, timelineW);
                float cx1 = this.AnimTimelineTimeToX(cEn, labelW, timelineW);
                float bw = Math.Maxf(18.0f, cx1 - cx0 - 2.0f);
                float midY = curY + rowH * 0.5f;

                if (role == 3) {
                    // AnchorPoint (e.g. hand_r [Equip]): amber ◆ Key (Dir XX) or hollow ◇ Auto diamonds
                    dc.DrawLine(cx0 + 4.0f, midY, cx1 - 4.0f, midY, this.ThemeRgba("Theme.Warning", 90u), 1.0f);
                    bool hollow = byDir && !isKeyDir;
                    string dirBadge = byDir ? (isKeyDir ? ("Key (Dir " + dirBadgeNum + ")") : ("Auto (Dir " + dirBadgeNum + ")")) : "All Dirs";
                    int kfCount = 0;
                    for (int ki = 0; ki < this._a2KfKind.Length; ki += 1) {
                        if (this._a2KfKind[ki] == "mount" && this._a2KfRowIdx[ki] == colIdxVal) {
                            float kx = this.AnimTimelineTimeToX(this._a2KfTime[ki], labelW, timelineW);
                            bool kSel = (ki < this._a2KfSel.Length) && this._a2KfSel[ki];
                            this.DrawAnim2dDiamond(dc, kx, midY, kSel ? 5.0f : 4.2f, warnCol, kSel ? txtPriCol : warnCol, hollow);
                            dc.DrawText(dirBadge, kx + 8.0f, curY, 90.0f, rowH, "", 9.5f, warnCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                            kfCount += 1;
                        }
                    }
                    if (kfCount == 0) {
                        this.DrawAnim2dDiamond(dc, cx0 + 6.0f, midY, 4.2f, warnCol, warnCol, hollow);
                        dc.DrawText(dirBadge, cx0 + 14.0f, curY, 96.0f, rowH, "", 9.5f, byDir ? warnCol : txtCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                    }
                } else {
                    uint fCol = (role == 1) ? hurtFill : ((role == 0) ? hitFill : trigFill);
                    uint sCol = (role == 1) ? hurtStroke : ((role == 0) ? hitStroke : trigStroke);
                    dc.FillRoundedRect(cx0 + 1.0f, curY + 4.0f, bw, rowH - 8.0f, 3.5f, 3.5f, fCol, -1);
                    dc.StrokeRoundedRect(cx0 + 1.0f, curY + 4.0f, bw, rowH - 8.0f, 3.5f, 3.5f, sCol, isSelRow ? 1.6f : 1.1f);
                    if (role == 0 || role == 2) {
                        this.DrawAnim2dDiamond(dc, cx0 + 1.5f, midY, 3.4f, sCol, sCol, false);
                        this.DrawAnim2dDiamond(dc, cx0 + bw + 0.5f, midY, 3.4f, sCol, sCol, false);
                    }
                    if (bw >= 44.0f) {
                        string inBarTxt = byDir
                            ? (isKeyDir ? ("◆ Key (Dir " + dirBadgeNum + ")") : "◇ Auto")
                            : (role == 1 ? "All Dirs" : "");
                        if (inBarTxt.Length > 0) {
                            dc.DrawText(inBarTxt, cx0 + 8.0f, curY + 2.0f, bw - 14.0f, rowH - 4.0f, "", 9.5f, (role == 1) ? successCol : txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                        }
                    }
                    this.DrawAnim2dTrackKeyframes(dc, "mount", colIdxVal, false, curY, rowH, labelW, timelineW, txtPriCol, warnCol, txtPriCol, infoCol);
                }
                dc.PopClip();
            } else if (rk == "audio") {
                int sai = rIdx;
                int rawSa = (sai < this._a2SaIdx.Length) ? this._a2SaIdx[sai] : sai;
                bool vis = (sai < this._a2SaVisibleFlags.Length) ? this._a2SaVisibleFlags[sai] : true;
                bool lck = (sai < this._a2SaLockedFlags.Length) ? this._a2SaLockedFlags[sai] : false;
                bool isSelRow = (this._a2SelFocusKind == "audio" && this._a2SelFocusIdx == rawSa)
                    || (rawSa >= 0 && rawSa < this._a2AudioSelFlags.Length && this._a2AudioSelFlags[rawSa]);
                string aName = (sai < this._a2SaNames.Length && this._a2SaNames[sai].Length > 0) ? this._a2SaNames[sai] : this._a2SaPills[sai];

                dc.FillRect(0.0f, curY, labelW, rowH, isSelRow ? accBgCol : panelCol);
                if (isSelRow) { dc.FillRect(0.0f, curY, 3.0f, rowH, accCol); }
                dc.DrawText(aName, 14.0f, curY, labelW - 60.0f, rowH, "", 10.5f, vis ? (isSelRow ? txtPriCol : txtCol) : txtMutCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                this.DrawAnim2dTinyEye(dc, labelW - 36.0f, curY + rowH * 0.5f, vis, vis ? txtMutCol : dangerCol);
                this.DrawAnim2dTinyLock(dc, labelW - 18.0f, curY + rowH * 0.5f, lck, lck ? warnCol : txtMutCol);

                dc.PushClip(labelW, clipY0, Math.Maxf(20.0f, w - labelW), clipH);
                float aDur = (sai < this._a2SaDurSec.Length) ? this._a2SaDurSec[sai] : 0.25f;
                float aSt = (this._a2DragSpanKind == 4 && this._a2DragSpanRowIdx == sai) ? this._a2DragSpanCurStart : this._a2SaTimeSec[sai];
                float aEn = (this._a2DragSpanKind == 4 && this._a2DragSpanRowIdx == sai) ? this._a2DragSpanCurEnd : (this._a2SaTimeSec[sai] + aDur);
                float ax0 = this.AnimTimelineTimeToX(aSt, labelW, timelineW);
                float ax1 = this.AnimTimelineTimeToX(aEn, labelW, timelineW);
                float bw = Math.Maxf(24.0f, ax1 - ax0 - 2.0f);
                float bx = ax0 + 1.0f;
                float by = curY + 3.0f;
                float bh = rowH - 6.0f;

                dc.FillRoundedRect(bx, by, bw, bh, 4.0f, 4.0f, audFill, -1);
                dc.StrokeRoundedRect(bx, by, bw, bh, 4.0f, 4.0f, audStroke, isSelRow ? 1.5f : 1.1f);

                // Inline WAV Waveform inside the purple Audio clip bar!
                int wStart = 0;
                int wCnt = 0;
                bool useTrackPeaks = false;
                for (int wi = 0; wi < this._a2AudWaveTrackIdx.Length; wi += 1) {
                    if (this._a2AudWaveTrackIdx[wi] == rawSa && this._a2AudWaveCount[wi] > 0) {
                        wStart = this._a2AudWaveStart[wi];
                        wCnt = this._a2AudWaveCount[wi];
                        useTrackPeaks = true;
                        break;
                    }
                }
                float midY = by + bh * 0.5f;
                dc.DrawLine(bx + 3.0f, midY, bx + bw - 3.0f, midY, this.ThemeRgba("Theme.Purple", 140u), 0.8f);
                int peakTotal = useTrackPeaks ? wCnt : (this._a2AudioPeaks != null ? this._a2AudioPeaks.Length : 0);
                if (peakTotal > 0) {
                    float usableW = Math.Maxf(6.0f, bw - 6.0f);
                    float step = usableW / (float)peakTotal;
                    float barW = Math.Maxf(1.2f, step - 0.6f);
                    for (int pi = 0; pi < peakTotal; pi += 1) {
                        float rawAmp = useTrackPeaks ? this._a2AudWavePeaks[wStart + pi] : this._a2AudioPeaks[pi];
                        float amp = Math.Clampf(rawAmp, 0.08f, 1.0f);
                        float wh = Math.Maxf(2.0f, amp * (bh - 5.0f));
                        dc.FillRect(bx + 3.0f + (float)pi * step, midY - wh * 0.5f, barW, wh, audWaveCol);
                    }
                } else if (bw >= 44.0f) {
                    dc.DrawText("♪ " + aName, bx + 6.0f, by, bw - 10.0f, bh, "", 9.0f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                }
                this.DrawAnim2dTrackKeyframes(dc, "audio", rawSa, false, curY, rowH, labelW, timelineW, successCol, warnCol, txtPriCol, trigStroke);
                dc.PopClip();
            } else if (rk == "event") {
                int ei = rIdx;
                bool vis = (ei < this._a2EvVisibleFlags.Length) ? this._a2EvVisibleFlags[ei] : true;
                bool lck = (ei < this._a2EvLockedFlags.Length) ? this._a2EvLockedFlags[ei] : false;
                bool isSelRow = (this._a2SelFocusKind == "event" && this._a2SelFocusIdx == ei);
                string eName = (ei < this._aEvNames.Length && this._aEvNames[ei].Length > 0) ? this._aEvNames[ei] : "Event";

                dc.FillRect(0.0f, curY, labelW, rowH, isSelRow ? accBgCol : panelCol);
                if (isSelRow) { dc.FillRect(0.0f, curY, 3.0f, rowH, accCol); }
                dc.DrawText(eName, 14.0f, curY, labelW - 60.0f, rowH, "", 10.5f, vis ? (isSelRow ? txtPriCol : txtCol) : txtMutCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                this.DrawAnim2dTinyEye(dc, labelW - 36.0f, curY + rowH * 0.5f, vis, vis ? txtMutCol : dangerCol);
                this.DrawAnim2dTinyLock(dc, labelW - 18.0f, curY + rowH * 0.5f, lck, lck ? warnCol : txtMutCol);

                dc.PushClip(labelW, clipY0, Math.Maxf(20.0f, w - labelW), clipH);
                float evT = (this._a2DragSpanKind == 5 && this._a2DragSpanRowIdx == ei) ? this._a2DragSpanCurStart : this._aEvTimes[ei];
                float ex = this.AnimTimelineTimeToX(evT, labelW, timelineW);
                this.DrawAnim2dDiamond(dc, ex, curY + rowH * 0.5f, 4.6f, warnCol, isSelRow ? txtPriCol : warnCol, false);
                dc.PopClip();
            } else if (rk == "window") {
                int sai = rIdx;
                int rawSa = (sai < this._a2SaIdx.Length) ? this._a2SaIdx[sai] : sai;
                bool vis = (sai < this._a2SaVisibleFlags.Length) ? this._a2SaVisibleFlags[sai] : true;
                bool lck = (sai < this._a2SaLockedFlags.Length) ? this._a2SaLockedFlags[sai] : false;
                bool isSelRow = (this._a2SelFocusKind == "window" && this._a2SelFocusIdx == rawSa);
                string wLabel = (sai < this._a2SaPills.Length && this._a2SaPills[sai].Length > 0) ? this._a2SaPills[sai] : this._a2SaNames[sai];

                dc.FillRect(0.0f, curY, labelW, rowH, isSelRow ? accBgCol : panelCol);
                if (isSelRow) { dc.FillRect(0.0f, curY, 3.0f, rowH, accCol); }
                dc.DrawText(wLabel, 14.0f, curY, labelW - 60.0f, rowH, "", 10.5f, vis ? (isSelRow ? txtPriCol : txtCol) : txtMutCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                this.DrawAnim2dTinyEye(dc, labelW - 36.0f, curY + rowH * 0.5f, vis, vis ? txtMutCol : dangerCol);
                this.DrawAnim2dTinyLock(dc, labelW - 18.0f, curY + rowH * 0.5f, lck, lck ? warnCol : txtMutCol);

                dc.PushClip(labelW, clipY0, Math.Maxf(20.0f, w - labelW), clipH);
                float wDur = (sai < this._a2SaDurSec.Length) ? this._a2SaDurSec[sai] : 0.16f;
                float wSt = (this._a2DragSpanKind == 6 && this._a2DragSpanRowIdx == sai) ? this._a2DragSpanCurStart : this._a2SaTimeSec[sai];
                float wEn = (this._a2DragSpanKind == 6 && this._a2DragSpanRowIdx == sai) ? this._a2DragSpanCurEnd : (this._a2SaTimeSec[sai] + wDur);
                float wx0 = this.AnimTimelineTimeToX(wSt, labelW, timelineW);
                float wx1 = this.AnimTimelineTimeToX(wEn, labelW, timelineW);
                float bw = Math.Maxf(20.0f, wx1 - wx0 - 2.0f);
                float bx = wx0 + 1.0f;
                float by = curY + 4.0f;
                float bh = rowH - 8.0f;

                dc.FillRoundedRect(bx, by, bw, bh, 3.5f, 3.5f, winFill, -1);
                // Diagonal hatch stripes inside Combat Window bar (matching v4 concept render!)
                dc.PushClip(bx + 1.0f, by + 1.0f, Math.Maxf(2.0f, bw - 2.0f), Math.Maxf(2.0f, bh - 2.0f));
                for (float hx = bx - bh; hx < bx + bw + bh; hx += 8.0f) {
                    dc.DrawLine(hx, by + bh, hx + bh, by, winHatchCol, 1.1f);
                }
                dc.PopClip();
                dc.StrokeRoundedRect(bx, by, bw, bh, 3.5f, 3.5f, winStroke, isSelRow ? 1.5f : 1.1f);
                dc.PopClip();
            }
        }
        dc.PopClip();

        // Track header vertical scrollbar thumb (when scrollable)
        if (maxScrollY > 0.5f && totalTracksH > 1.0f) {
            float thumbH = Math.Maxf(18.0f, viewH * (viewH / totalTracksH));
            float thumbY = bodyTop + (this._a2TrackScrollY / maxScrollY) * Math.Maxf(1.0f, viewH - thumbH);
            dc.FillRect(labelW - 4.0f, thumbY, 3.0f, thumbH, accCol);
        }

        // Cobalt/Sky Blue Playhead Needle + Rounded Thumb
        dc.PushClip(labelW, 0.0f, Math.Maxf(20.0f, w - labelW), h);
        float phX = this.AnimTimelineTimeToX(this._animCurTime, labelW, timelineW);
        dc.DrawLine(phX, 12.0f, phX, h, infoCol, 1.8f);
        dc.FillRoundedRect(phX - 4.5f, 3.0f, 9.0f, 11.0f, 2.0f, 2.0f, infoCol, -1);
        dc.PopClip();
    }

    internal bool _aDropInsertXValid() {
        return this._a2FrameDragMoved && this._a2DraggingFrameIdx >= 0 && this._a2DropTargetFrameIdx >= 0 && this._a2DropTargetFrameIdx != this._a2DraggingFrameIdx;
    }

    internal int SelectedAnim2dFrameIndex() {
        for (int i = 0; i < this._a2FrameSelected.Length; i += 1) {
            if (this._a2FrameSelected[i]) { return i; }
        }
        return this._a2FrameSliceNames.Length > 0 ? 0 : -1;
    }

    internal float SelectedAnim2dFrameDuration() {
        int fi = this.SelectedAnim2dFrameIndex();
        if (fi >= 0 && fi < this._a2FrameDurSec.Length) {
            return this._a2FrameDurSec[fi];
        }
        float fps = this._animClipFps > 0.5f ? this._animClipFps : 12.0f;
        return 1.0f / fps;
    }

    public int Anim2dAtlasSliceCount() {
        return this._a2SliceNames.Length;
    }

    public int Anim2dFrameCardCount() {
        return this._a2FrameSliceNames.Length;
    }

    public int Anim2dScriptMethodCount() {
        return this._a2ScriptMethods != null ? this._a2ScriptMethods.Length : 0;
    }

    public bool HasInspectorPathPrefix(string prefix) {
        if (prefix == null || this._inspPathCache == null) { return false; }
        for (int i = 0; i < this._inspPathCache.Length; i += 1) {
            string p = this._inspPathCache[i];
            if (p != null && p.Contains(prefix)) { return true; }
        }
        return false;
    }

    internal float Anim2dSnapTimeToFrameEdge(float tSec, float labelW, float timelineW, bool bypassSnap) {
        if (tSec < 0.0f) { tSec = 0.0f; }
        if (bypassSnap || this._a2FrameStartSec == null || this._a2FrameStartSec.Length == 0) {
            return tSec;
        }
        float bestT = tSec;
        float bestPx = 7.0f;
        float tx = this.AnimTimelineTimeToX(tSec, labelW, timelineW);
        for (int fi = 0; fi < this._a2FrameStartSec.Length && fi < this._a2FrameDurSec.Length; fi += 1) {
            float t0 = this._a2FrameStartSec[fi];
            float t1 = t0 + this._a2FrameDurSec[fi];
            float d0 = Math.Absf(tx - this.AnimTimelineTimeToX(t0, labelW, timelineW));
            if (d0 < bestPx) { bestPx = d0; bestT = t0; }
            float d1 = Math.Absf(tx - this.AnimTimelineTimeToX(t1, labelW, timelineW));
            if (d1 < bestPx) { bestPx = d1; bestT = t1; }
        }
        return bestT < 0.0f ? 0.0f : bestT;
    }

    internal void OpenAnim2dMarkerContextMenu(int markerIdx, float screenX, float screenY, float mx0, float mx1, float rulerH, float markerH) {
        var self = this;
        if (this._a2MarkerContextMenu != null) {
            this._a2MarkerContextMenu.IsOpen = false;
            this._a2MarkerContextMenu.DisposeSubtree();
            this._a2MarkerContextMenu = null;
        }
        var menu = new ContextMenu();
        this.PrepareCleanContextMenu(menu);
        int capMi = markerIdx;
        string curNm = (markerIdx >= 0 && markerIdx < this._a2DirMarkerNames.Length) ? this._a2DirMarkerNames[markerIdx] : "Marker";
        if (markerIdx >= 0) {
            MenuItem playSegItem = this.MakeStudioMenuItem("play", this.BpLoc("MenuPlayMarkerSegment", "Play Segment", "播放该段"), "", false, false, "Theme.Success");
            playSegItem.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("anim2d_play_marker", self.EncodePayloadPair("extra.markerIndex", EditorMath.IntToStr(capMi)));
            };
            menu.AddItem(playSegItem);
            if (this._a2MarkerPlayName.Length > 0) {
                MenuItem clrSegItem = this.MakeStudioMenuItem("stop", this.BpLoc("MenuClearMarkerPlay", "Stop Segment Loop", "退出分段播放"), "", false, false, "Theme.TextSecondary");
                clrSegItem.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("anim2d_clear_marker_play", "");
                };
                menu.AddItem(clrSegItem);
            }
            menu.AddItem(new Separator());
            MenuItem renItem = this.MakeStudioMenuItem("pen", this.BpLoc("MenuRenameMarker", "Rename Marker", "重命名标签"), "", false, false, "Theme.TextSecondary");
            renItem.Click += (object s, RoutedEventArgs e) => {
                self.BeginAnim2dInlineRename("marker", capMi, false, curNm, Math.Maxf(196.0f, mx0), rulerH, Math.Clampf(mx1 - mx0, 72.0f, 180.0f), markerH);
            };
            menu.AddItem(renItem);
            MenuItem jmpItem = this.MakeStudioMenuItem("arrow_right", this.BpLoc("MenuJumpToMarker", "Jump to Marker", "跳转到该标记"), "", false, false, "Theme.AccentHover");
            jmpItem.Click += (object s, RoutedEventArgs e) => {
                if (capMi >= 0 && capMi < self._a2DirMarkerStarts.Length) {
                    self.DispatchCommand("anim2d_jump_dir_marker", self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._a2DirMarkerStarts[capMi] + 0.0005f)));
                }
            };
            menu.AddItem(jmpItem);
            menu.AddItem(new Separator());
            MenuItem delMItem = this.MakeStudioMenuItem("trash", this.BpLoc("MenuDeleteMarker", "Delete Marker", "删除标记"), "", false, false, "Theme.Danger");
            delMItem.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", "marker") + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(capMi));
                self.DispatchCommand("anim2d_remove_track", enc);
            };
            menu.AddItem(delMItem);
        } else {
            MenuItem addMItem = this.MakeStudioMenuItem("add", this.BpLoc("MenuAddMarkerHere", "Add Marker Here", "在此添加标记"), "", false, false, "Theme.Info");
            addMItem.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                           + self.EncodePayloadPair("textPayload", "marker_" + EditorMath.IntToStr(self._a2DirMarkerNames.Length + 1));
                self.DispatchCommand("anim2d_add_dir_marker", enc);
            };
            menu.AddItem(addMItem);
        }
        this._a2MarkerContextMenu = menu;
        menu.Open(this, screenX, screenY);
    }

    internal void OpenAnim2dTrackContextMenu(string kind, int rawIdx, bool isDef, string curName, bool canUp, bool canDn, float rowY, float screenX, float screenY, int hitKfIdx) {
        var self = this;
        if (this._a2TrackContextMenu != null) {
            this._a2TrackContextMenu.IsOpen = false;
            this._a2TrackContextMenu.DisposeSubtree();
            this._a2TrackContextMenu = null;
        }
        var menu = new ContextMenu();
        this.PrepareCleanContextMenu(menu);

        if (kind == "body" || kind == "visual" || kind == "mount" || kind == "audio") {
            MenuItem addKfItem = this.MakeStudioMenuItem("diamond", this.BpLoc("MenuAddKeyframe", "Add Keyframe Here", "在当前时间添加关键帧"), "", false, false, "Theme.Warning");
            addKfItem.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", kind)
                           + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                           + self.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0")
                           + self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                           + self.EncodePayloadPair("extra.interp", EditorMath.IntToStr(self._a2DefaultKfInterp));
                self.DispatchCommand("anim2d_add_track_keyframe", enc);
            };
            menu.AddItem(addKfItem);
            if (hitKfIdx >= 0) {
                int capKf = hitKfIdx;
                MenuItem linItem = this.MakeStudioMenuItem("curve", this.BpLoc("MenuKfLinear", "Linear Interpolation", "线性插值 (Linear)"), "", false, false, "Theme.Info");
                linItem.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("extra.kind", kind)
                               + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                               + self.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0")
                               + self.EncodePayloadPair("extra.kfIndex", EditorMath.IntToStr(capKf))
                               + self.EncodePayloadPair("extra.interp", "0");
                    self.DispatchCommand("anim2d_patch_track_keyframe", enc);
                };
                menu.AddItem(linItem);
                MenuItem stepItem = this.MakeStudioMenuItem("step", this.BpLoc("MenuKfStep", "Step (Constant)", "突变插值 (Step)"), "", false, false, "Theme.Warning");
                stepItem.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("extra.kind", kind)
                               + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                               + self.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0")
                               + self.EncodePayloadPair("extra.kfIndex", EditorMath.IntToStr(capKf))
                               + self.EncodePayloadPair("extra.interp", "1");
                    self.DispatchCommand("anim2d_patch_track_keyframe", enc);
                };
                menu.AddItem(stepItem);
                MenuItem delKfItem = this.MakeStudioMenuItem("trash", this.BpLoc("MenuDeleteKf", "Delete Keyframe", "删除关键帧"), "", false, false, "Theme.Danger");
                delKfItem.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("extra.kind", kind)
                               + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                               + self.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0")
                               + self.EncodePayloadPair("extra.kfIndex", EditorMath.IntToStr(capKf));
                    self.DispatchCommand("anim2d_remove_track_keyframe", enc);
                };
                menu.AddItem(delKfItem);
            }
            menu.AddItem(new Separator());
        }

        MenuItem renItem = this.MakeStudioMenuItem("pen", this.LocText("MenuRename", "Rename"), "", false, false, "Theme.TextSecondary");
        renItem.Click += (object s, RoutedEventArgs e) => {
            self.BeginAnim2dInlineRename(kind, rawIdx, isDef, curName, 4.0f, rowY + 2.0f, 184.0f, 20.0f);
        };
        menu.AddItem(renItem);

        if (kind == "visual" || kind == "mount" || kind == "audio" || kind == "event" || kind == "window") {
            MenuItem upItem = this.MakeStudioMenuItem("arrow_up", this.BpLoc("MenuMoveTrackUp", "Move Up", "上移轨道"), "", false, false, "Theme.TextSecondary");
            upItem.IsEnabled = canUp;
            upItem.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", kind)
                           + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                           + self.EncodePayloadPair("extra.delta", "-1");
                self.DispatchCommand("anim2d_move_track", enc);
            };
            menu.AddItem(upItem);

            MenuItem dnItem = this.MakeStudioMenuItem("arrow_down", this.BpLoc("MenuMoveTrackDown", "Move Down", "下移轨道"), "", false, false, "Theme.TextSecondary");
            dnItem.IsEnabled = canDn;
            dnItem.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", kind)
                           + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                           + self.EncodePayloadPair("extra.delta", "1");
                self.DispatchCommand("anim2d_move_track", enc);
            };
            menu.AddItem(dnItem);
        }

        if (kind == "body" || kind == "visual" || kind == "mount") {
            menu.AddItem(new Separator());
            string dupCopyKind = (kind == "body") ? "visual" : kind;
            MenuItem dupItem = this.MakeStudioMenuItem("duplicate", this.BpLoc("MenuDupTrack", "Duplicate Track", "复制轨道"), "", false, false, "Theme.Info");
            dupItem.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", dupCopyKind)
                           + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx));
                self.DispatchCommand("anim2d_duplicate_track", enc);
            };
            menu.AddItem(dupItem);

            MenuItem copyItem = this.MakeStudioMenuItem("copy", this.BpLoc("MenuCopyTrack", "Copy Track to Clipboard", "复制到剪贴板"), "", false, false, "Theme.TextSecondary");
            copyItem.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("extra.kind", dupCopyKind)
                           + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx));
                self.DispatchCommand("anim2d_copy_track", enc);
            };
            menu.AddItem(copyItem);
        }

        menu.AddItem(new Separator());
        MenuItem delItem = this.MakeStudioMenuItem("trash", this.BpLoc("MenuDeleteTrack", "Delete Track", "删除轨道"), "", false, false, "Theme.Danger");
        delItem.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.kind", kind)
                       + self.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                       + self.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0");
            self.DispatchCommand("anim2d_remove_track", enc);
        };
        menu.AddItem(delItem);

        this._a2TrackContextMenu = menu;
        menu.Open(this, screenX, screenY);
    }

    internal int HitTestAnim2dTrackKeyframe(string kind, int rowIdx, bool isDefCol, float lx, float labelW, float timelineW) {
        float bestDist = 9.0f;
        int bestArrIdx = -1;
        for (int i = 0; i < this._a2KfKind.Length; i += 1) {
            if (this._a2KfKind[i] != kind || this._a2KfRowIdx[i] != rowIdx || this._a2KfIsDef[i] != isDefCol) { continue; }
            float kx = this.AnimTimelineTimeToX(this._a2KfTime[i], labelW, timelineW);
            float d = Math.Absf(lx - kx);
            if (d <= bestDist) {
                bestDist = d;
                bestArrIdx = i;
            }
        }
        return bestArrIdx;
    }

    internal void OnAnim2dStripRightUp(MouseButtonEventArgs e) {
        if (e == null || this._animTimelineDopeCanvas == null) { return; }
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._animTimelineDopeCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
        float labelW = 196.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float rulerH = 26.0f;
        float bodyTop = rulerH;

        this.RebuildAnim2dFlatTrackIndex(bodyTop);
        if (ly >= bodyTop) {
            for (int ri = 0; ri < this._a2FlatKind.Length; ri += 1) {
                float curY = bodyTop + this._a2FlatY[ri] - this._a2TrackScrollY;
                float rowH = this._a2FlatH[ri];
                if (ly >= curY && ly < curY + rowH) {
                    string rk = this._a2FlatKind[ri];
                    int rIdx = this._a2FlatIdx[ri];
                    bool canUp = this._a2FlatCanUp[ri];
                    bool canDn = this._a2FlatCanDown[ri];
                    if (rk == "vtrack") {
                        int vtIdx = (rIdx >= 0 && rIdx < this._a2VtIdx.Length) ? this._a2VtIdx[rIdx] : rIdx;
                        string vName = (rIdx >= 0 && rIdx < this._a2VtName.Length) ? this._a2VtName[rIdx] : "Visual";
                        int kHit = (lx > labelW) ? this.HitTestAnim2dTrackKeyframe("visual", vtIdx, false, lx, labelW, timelineW) : -1;
                        int kLocal = (kHit >= 0 && kHit < this._a2KfLocalIdx.Length) ? this._a2KfLocalIdx[kHit] : -1;
                        this.OpenAnim2dTrackContextMenu(vtIdx == 0 ? "body" : "visual", vtIdx, false, vName, canUp, canDn, curY, e.X, e.Y, kLocal);
                    } else if (rk == "body") {
                        int kHit = (lx > labelW) ? this.HitTestAnim2dTrackKeyframe("body", 0, false, lx, labelW, timelineW) : -1;
                        int kLocal = (kHit >= 0 && kHit < this._a2KfLocalIdx.Length) ? this._a2KfLocalIdx[kHit] : -1;
                        this.OpenAnim2dTrackContextMenu("body", 0, false, this._a2PrimaryTrackName, false, false, curY, e.X, e.Y, kLocal);
                    } else if (rk == "visual") {
                        int idx = rIdx < this._a2OvIdx.Length ? this._a2OvIdx[rIdx] : (rIdx + 1);
                        int kHit = (lx > labelW) ? this.HitTestAnim2dTrackKeyframe("visual", idx, false, lx, labelW, timelineW) : -1;
                        int kLocal = (kHit >= 0 && kHit < this._a2KfLocalIdx.Length) ? this._a2KfLocalIdx[kHit] : -1;
                        this.OpenAnim2dTrackContextMenu("visual", idx, false, this.Anim2dCleanTrackName(this._a2OvNames[rIdx]), canUp, canDn, curY, e.X, e.Y, kLocal);
                    } else if (rk == "mount") {
                        int idx = rIdx < this._a2ColIdx.Length ? this._a2ColIdx[rIdx] : rIdx;
                        int kHit = (lx > labelW) ? this.HitTestAnim2dTrackKeyframe("mount", idx, false, lx, labelW, timelineW) : -1;
                        int kLocal = (kHit >= 0 && kHit < this._a2KfLocalIdx.Length) ? this._a2KfLocalIdx[kHit] : -1;
                        this.OpenAnim2dTrackContextMenu("mount", idx, false, this.Anim2dCleanTrackName(this._a2ColNames[rIdx]), canUp, canDn, curY, e.X, e.Y, kLocal);
                    } else if (rk == "audio") {
                        int rawSa = rIdx < this._a2SaIdx.Length ? this._a2SaIdx[rIdx] : rIdx;
                        string nm = (rIdx < this._a2SaNames.Length && this._a2SaNames[rIdx].Length > 0) ? this._a2SaNames[rIdx] : this._a2SaPills[rIdx];
                        int kHit = (lx > labelW) ? this.HitTestAnim2dTrackKeyframe("audio", rawSa, false, lx, labelW, timelineW) : -1;
                        int kLocal = (kHit >= 0 && kHit < this._a2KfLocalIdx.Length) ? this._a2KfLocalIdx[kHit] : -1;
                        this.OpenAnim2dTrackContextMenu("audio", rawSa, false, nm, canUp, canDn, curY, e.X, e.Y, kLocal);
                    } else if (rk == "event") {
                        string nm = (rIdx < this._aEvNames.Length) ? this._aEvNames[rIdx] : "Event";
                        this.OpenAnim2dTrackContextMenu("event", rIdx, false, nm, canUp, canDn, curY, e.X, e.Y, -1);
                    } else if (rk == "window") {
                        int rawSa = rIdx < this._a2SaIdx.Length ? this._a2SaIdx[rIdx] : rIdx;
                        string nm = (rIdx < this._a2SaNames.Length && this._a2SaNames[rIdx].Length > 0) ? this._a2SaNames[rIdx] : this._a2SaPills[rIdx];
                        this.OpenAnim2dTrackContextMenu("window", rawSa, false, nm, canUp, canDn, curY, e.X, e.Y, -1);
                    }
                    e.Handled = true;
                    return;
                }
            }
        }
    }

    internal bool TryHandleAnim2dHeaderButtons(string kind, int rawIdx, bool isDef, bool vis, bool lck, bool canUp, bool canDn, float lx, float labelW, string moveKind) {
        if (lx >= labelW - 85.0f && lx < labelW - 71.0f) {
            string enc = this.EncodePayloadPair("extra.kind", kind)
                       + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                       + this.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0")
                       + this.EncodePayloadPair("extra.visible", vis ? "0" : "1");
            this.DispatchCommand("anim2d_set_track_visible", enc);
            return true;
        }
        if (lx >= labelW - 70.0f && lx < labelW - 56.0f) {
            string enc = this.EncodePayloadPair("extra.kind", kind)
                       + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                       + this.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0")
                       + this.EncodePayloadPair("extra.locked", lck ? "0" : "1");
            this.DispatchCommand("anim2d_set_track_locked", enc);
            return true;
        }
        if (moveKind.Length > 0 && lx >= labelW - 55.0f && lx < labelW - 43.0f && canUp) {
            string enc = this.EncodePayloadPair("extra.kind", moveKind)
                       + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                       + this.EncodePayloadPair("extra.delta", "-1");
            this.DispatchCommand("anim2d_move_track", enc);
            return true;
        }
        if (moveKind.Length > 0 && lx >= labelW - 43.0f && lx < labelW - 30.0f && canDn) {
            string enc = this.EncodePayloadPair("extra.kind", moveKind)
                       + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                       + this.EncodePayloadPair("extra.delta", "1");
            this.DispatchCommand("anim2d_move_track", enc);
            return true;
        }
        if (lx >= labelW - 30.0f && lx < labelW - 15.0f) {
            string enc = this.EncodePayloadPair("extra.kind", kind)
                       + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawIdx))
                       + this.EncodePayloadPair("extra.isDefault", isDef ? "1" : "0");
            this.DispatchCommand("anim2d_remove_track", enc);
            return true;
        }
        return false;
    }

    internal bool TryStartAnim2dKeyframeDrag(string kind, int rowIdx, bool isDefCol, float lx, float labelW, float timelineW, float curY, float rowH) {
        int arrIdx = this.HitTestAnim2dTrackKeyframe(kind, rowIdx, isDefCol, lx, labelW, timelineW);
        if (arrIdx < 0) { return false; }
        int kLocal = (arrIdx < this._a2KfLocalIdx.Length) ? this._a2KfLocalIdx[arrIdx] : 0;
        float kTime = (arrIdx < this._a2KfTime.Length) ? this._a2KfTime[arrIdx] : 0.0f;
        float kVol = (arrIdx < this._a2KfVol.Length) ? this._a2KfVol[arrIdx] : 1.0f;
        this._a2DragSpanKind = 7;
        this._a2DragSpanRowIdx = rowIdx;
        this._a2DragKfKind = kind;
        this._a2DragKfRowIdx = rowIdx;
        this._a2DragKfIsDef = isDefCol;
        this._a2DragKfIdx = kLocal;
        this._a2DragKfOrigTime = kTime;
        this._a2DragKfOrigVol = kVol;
        this._a2DragKfCurTime = kTime;
        this._a2DragKfCurVol = kVol;
        this._a2DragKfLaneY = curY;
        this._a2DragKfLaneH = rowH;
        string selEnc = this.EncodePayloadPair("extra.kind", kind)
                      + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rowIdx))
                      + this.EncodePayloadPair("extra.isDefault", isDefCol ? "1" : "0")
                      + this.EncodePayloadPair("extra.kfIndex", EditorMath.IntToStr(kLocal));
        this.DispatchCommand("anim2d_select_track_keyframe", selEnc);
        this._animTimelineDopeCanvas.InvalidateDraw();
        return true;
    }

    internal void OnAnim2dStripPointerDown(MouseButtonEventArgs e) {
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
        float labelW = 196.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float rulerH = 26.0f;
        float bodyTop = rulerH;
        this._a2DragSpanKind = 0;
        this._a2DragSpanRowIdx = -1;

        if (ly <= rulerH || KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt())) {
            if (ly <= rulerH && this._a2V4WorkAreaEnabled && this._a2MarkerPlayEnd > this._a2MarkerPlayStart + 0.005f) {
                float waX0 = this.AnimTimelineTimeToX(this._a2MarkerPlayStart, labelW, timelineW);
                float waX1 = this.AnimTimelineTimeToX(this._a2MarkerPlayEnd, labelW, timelineW);
                if (Math.Absf(lx - waX0) <= 8.0f) {
                    this._a2DragSpanKind = 8;
                    this._a2DragSpanRowIdx = 0;
                    e.Handled = true;
                    return;
                }
                if (Math.Absf(lx - waX1) <= 8.0f) {
                    this._a2DragSpanKind = 9;
                    this._a2DragSpanRowIdx = 0;
                    e.Handled = true;
                    return;
                }
            }
            this._aTimelineScrubbing = true;
            this._a2DraggingFrameIdx = -1;
            this.DispatchAnimScrub(lx);
            e.Handled = true;
            return;
        }

        this.RebuildAnim2dFlatTrackIndex(bodyTop);
        if (ly >= bodyTop) {
            for (int ri = 0; ri < this._a2FlatKind.Length; ri += 1) {
                float curY = bodyTop + this._a2FlatY[ri] - this._a2TrackScrollY;
                float rowH = this._a2FlatH[ri];
                if (ly < curY || ly >= curY + rowH) { continue; }
                string rk = this._a2FlatKind[ri];
                int rIdx = this._a2FlatIdx[ri];
                bool canUp = this._a2FlatCanUp[ri];
                bool canDn = this._a2FlatCanDown[ri];

                if (rk == "grp_visual" || rk == "grp_mount" || rk == "grp_audio" || rk == "grp_eventwin") {
                    if (lx >= labelW - 26.0f && lx <= labelW) {
                        this._animTimelineDopeCanvas.ReleaseMouseCapture();
                        if (rk == "grp_visual") {
                            this.DispatchCommand("anim2d_add_visual_track", "");
                        } else if (rk == "grp_audio") {
                            string nm = "Audio_" + EditorMath.IntToStr(this._a2SaIdx.Length + 1);
                            string enc = this.EncodePayloadPair("extra.kind", "0")
                                       + this.EncodePayloadPair("textPayload", nm)
                                       + this.EncodePayloadPair("extra.timeSec", this.FloatToStr(this._animCurTime))
                                       + this.EncodePayloadPair("extra.duration", "0.25")
                                       + this.EncodePayloadPair("extra.target", "audio/sfx.wav");
                            this.DispatchCommand("anim2d_add_script_action", enc);
                        } else {
                            this.OpenAnim2dGroupQuickAddMenu(rk, e.X, e.Y);
                        }
                    } else if (lx <= labelW) {
                        if (rk == "grp_visual") { this._a2GrpVisualOpen = !this._a2GrpVisualOpen; }
                        else if (rk == "grp_mount") { this._a2GrpMountOpen = !this._a2GrpMountOpen; }
                        else if (rk == "grp_audio") { this._a2GrpAudioOpen = !this._a2GrpAudioOpen; }
                        else { this._a2GrpEventWinOpen = !this._a2GrpEventWinOpen; }
                        this._animTimelineDopeCanvas.InvalidateDraw();
                    }
                    e.Handled = true;
                    return;
                }

                if (rk == "vtrack") {
                    int vi = (rIdx >= 0 && rIdx < this._a2VtIdx.Length) ? this._a2VtIdx[rIdx] : rIdx;
                    bool vis = (rIdx < this._a2VtVisible.Length) ? this._a2VtVisible[rIdx] : true;
                    bool lck = (rIdx < this._a2VtLocked.Length) ? this._a2VtLocked[rIdx] : false;
                    if (lx <= labelW) {
                        if (lx >= labelW - 44.0f && lx < labelW - 26.0f) {
                            string vEnc = this.EncodePayloadPair("extra.kind", "visual")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(vi))
                                        + this.EncodePayloadPair("extra.visible", vis ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_visible", vEnc);
                            e.Handled = true;
                            return;
                        }
                        if (lx >= labelW - 26.0f && lx <= labelW - 6.0f) {
                            string lEnc = this.EncodePayloadPair("extra.kind", "visual")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(vi))
                                        + this.EncodePayloadPair("extra.locked", lck ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_locked", lEnc);
                            e.Handled = true;
                            return;
                        }
                        if (e.ClickCount >= 2) {
                            this._animTimelineDopeCanvas.ReleaseMouseCapture();
                            string curNm = (rIdx < this._a2VtName.Length) ? this._a2VtName[rIdx] : "Visual";
                            this.BeginAnim2dInlineRename(vi == 0 ? "body" : "visual", vi, false, curNm, 8.0f, curY + 4.0f, labelW - 60.0f, 24.0f);
                        } else {
                            this.DispatchCommand("anim2d_select_overlay", this.EncodePayloadPair("extra.overlayIndex", EditorMath.IntToStr(vi)));
                        }
                        e.Handled = true;
                        return;
                    }
                    if (this.TryStartAnim2dKeyframeDrag("visual", vi, false, lx, labelW, timelineW, curY, rowH)) {
                        e.Handled = true;
                        return;
                    }
                    int hitFi = -1;
                    int hitFlatFi = -1;
                    bool hitRightEdge = false;
                    for (int fi = 0; fi < this._a2VfTrackIdx.Length; fi += 1) {
                        if (this._a2VfTrackIdx[fi] != vi) { continue; }
                        float x0 = this.AnimTimelineTimeToX(this._a2VfStartSec[fi], labelW, timelineW);
                        float x1 = this.AnimTimelineTimeToX(this._a2VfStartSec[fi] + this._a2VfDurSec[fi], labelW, timelineW);
                        if (lx >= x0 && lx <= x1 + 4.0f) {
                            hitFi = this._a2VfFrameIdx[fi];
                            hitFlatFi = fi;
                            if (Math.Absf(lx - x1) <= 6.0f && (x1 - x0) >= 14.0f) {
                                hitRightEdge = true;
                            }
                            break;
                        }
                    }
                    if (hitFi >= 0 && hitFlatFi >= 0) {
                        this._a2DragVisualTrackIdx = vi;
                        string sfEnc = this.EncodePayloadPair("extra.vtIndex", EditorMath.IntToStr(vi))
                                     + this.EncodePayloadPair("extra.frameIndex", EditorMath.IntToStr(hitFi));
                        this.DispatchCommand("anim2d_select_visual_frame", sfEnc);
                        if (hitRightEdge && !lck) {
                            this._a2DragSpanKind = 1;
                            this._a2DragSpanRowIdx = hitFi;
                            this._a2DragSpanEdge = 2;
                            this._a2DragSpanOrigStart = this._a2VfStartSec[hitFlatFi];
                            this._a2DragSpanOrigEnd = this._a2VfStartSec[hitFlatFi] + this._a2VfDurSec[hitFlatFi];
                            this._a2DragSpanCurStart = this._a2DragSpanOrigStart;
                            this._a2DragSpanCurEnd = this._a2DragSpanOrigEnd;
                            this._a2DraggingFrameIdx = -1;
                        } else if (!lck) {
                            this._a2DraggingFrameIdx = hitFi;
                            this._a2DropTargetFrameIdx = hitFi;
                            this._a2FrameDragMoved = false;
                            this._a2DragStartX = lx;
                        }
                        this._animTimelineDopeCanvas.InvalidateDraw();
                        e.Handled = true;
                        return;
                    }
                    this.DispatchCommand("anim2d_select_overlay", this.EncodePayloadPair("extra.overlayIndex", EditorMath.IntToStr(vi)));
                    e.Handled = true;
                    return;
                }

                if (rk == "body") {
                    if (lx <= labelW) {
                        if (this.TryHandleAnim2dHeaderButtons("body", 0, false, this._a2PrimaryVisible, this._a2PrimaryLocked, false, false, lx, labelW, "")) {
                            e.Handled = true;
                            return;
                        }
                        if (lx >= 4.0f && lx <= 70.0f && ly >= curY + 32.0f && ly <= curY + rowH) {
                            string cEnc = this.EncodePayloadPair("extra.kind", "visual") + this.EncodePayloadPair("extra.index", "0");
                            this.DispatchCommand("anim2d_copy_track", cEnc);
                        } else if (e.ClickCount >= 2) {
                            this._animTimelineDopeCanvas.ReleaseMouseCapture();
                            this.BeginAnim2dInlineRename("body", 0, false, this._a2PrimaryTrackName, 4.0f, curY + 3.0f, labelW - 92.0f, 22.0f);
                        } else {
                            this.DispatchCommand("anim2d_select_body", "");
                        }
                        e.Handled = true;
                        return;
                    }
                    if (ly >= curY + rowH - 14.0f && this.TryStartAnim2dKeyframeDrag("body", 0, false, lx, labelW, timelineW, curY, rowH)) {
                        e.Handled = true;
                        return;
                    }
                    int hitFi = -1;
                    bool hitRightEdge = false;
                    for (int fi = 0; fi < this._a2FrameStartSec.Length && fi < this._a2FrameDurSec.Length; fi += 1) {
                        float x0 = this.AnimTimelineTimeToX(this._a2FrameStartSec[fi], labelW, timelineW);
                        float x1 = this.AnimTimelineTimeToX(this._a2FrameStartSec[fi] + this._a2FrameDurSec[fi], labelW, timelineW);
                        if (lx >= x0 && lx <= x1 + 4.0f) {
                            hitFi = fi;
                            if (Math.Absf(lx - x1) <= 6.0f && (x1 - x0) >= 14.0f) {
                                hitRightEdge = true;
                            }
                            break;
                        }
                    }
                    if (hitFi >= 0) {
                        for (int si = 0; si < this._a2FrameSelected.Length; si += 1) {
                            this._a2FrameSelected[si] = (si == hitFi);
                        }
                        this.DispatchCommand("seq_select_keys", this.EncodePayloadPair("extra.keys", "0:" + EditorMath.IntToStr(hitFi)));
                        float scrubT = this._a2FrameStartSec[hitFi] + 0.0005f;
                        this._animCurTime = scrubT;
                        this.DispatchCommand("motion_scrub", this.EncodePayloadPair("extra.timeSec", this.FloatToStr(scrubT)));
                        if (hitRightEdge) {
                            this._a2DragSpanKind = 1;
                            this._a2DragSpanRowIdx = hitFi;
                            this._a2DragSpanEdge = 2;
                            this._a2DragSpanOrigStart = this._a2FrameStartSec[hitFi];
                            this._a2DragSpanOrigEnd = this._a2FrameStartSec[hitFi] + this._a2FrameDurSec[hitFi];
                            this._a2DragSpanCurStart = this._a2DragSpanOrigStart;
                            this._a2DragSpanCurEnd = this._a2DragSpanOrigEnd;
                            this._a2DraggingFrameIdx = -1;
                        } else {
                            this._a2DraggingFrameIdx = hitFi;
                            this._a2DropTargetFrameIdx = hitFi;
                            this._a2FrameDragMoved = false;
                            this._a2DragStartX = lx;
                        }
                        this._animTimelineDopeCanvas.InvalidateDraw();
                        e.Handled = true;
                        return;
                    }
                    this.DispatchCommand("anim2d_select_body", "");
                    e.Handled = true;
                    return;
                } else if (rk == "visual") {
                    int oi = rIdx;
                    int vtIdx = oi < this._a2OvIdx.Length ? this._a2OvIdx[oi] : (oi + 1);
                    bool vis = (oi < this._a2OvVisibleFlags.Length) ? this._a2OvVisibleFlags[oi] : true;
                    bool lck = (oi < this._a2OvLockedFlags.Length) ? this._a2OvLockedFlags[oi] : false;
                    if (lx <= labelW) {
                        if (this.TryHandleAnim2dHeaderButtons("visual", vtIdx, false, vis, lck, canUp, canDn, lx, labelW, "visual")) {
                            e.Handled = true;
                            return;
                        }
                        if (e.ClickCount >= 2) {
                            this._animTimelineDopeCanvas.ReleaseMouseCapture();
                            this.BeginAnim2dInlineRename("visual", vtIdx, false, this.Anim2dCleanTrackName(this._a2OvNames[oi]), 4.0f, curY + 2.0f, labelW - 92.0f, 20.0f);
                            e.Handled = true;
                            return;
                        }
                    }
                    if (lx > labelW && !lck && this.TryStartAnim2dKeyframeDrag("visual", vtIdx, false, lx, labelW, timelineW, curY, rowH)) {
                        e.Handled = true;
                        return;
                    }
                    this.DispatchCommand("anim2d_select_overlay", this.EncodePayloadPair("extra.overlayIndex", EditorMath.IntToStr(vtIdx)));
                    if (lx > labelW && !lck) {
                        float x0 = this.AnimTimelineTimeToX(this._a2OvStartSec[oi], labelW, timelineW);
                        float x1 = this.AnimTimelineTimeToX(this._a2OvEndSec[oi], labelW, timelineW);
                        this._a2DragSpanKind = 2;
                        this._a2DragSpanRowIdx = oi;
                        this._a2DragSpanOrigStart = this._a2OvStartSec[oi];
                        this._a2DragSpanOrigEnd = this._a2OvEndSec[oi];
                        this._a2DragSpanCurStart = this._a2DragSpanOrigStart;
                        this._a2DragSpanCurEnd = this._a2DragSpanOrigEnd;
                        this._a2DragSpanAnchorTime = this.AnimTimelineXToTime(lx, labelW, timelineW);
                        this._a2DragSpanEdge = (Math.Absf(lx - x0) <= 7.0f) ? 1 : ((Math.Absf(lx - x1) <= 7.0f) ? 2 : 0);
                    }
                    e.Handled = true;
                    return;
                } else if (rk == "mount") {
                    int ci = rIdx;
                    int mtIdx = ci < this._a2ColIdx.Length ? this._a2ColIdx[ci] : ci;
                    bool vis = (ci < this._a2ColVisibleFlags.Length) ? this._a2ColVisibleFlags[ci] : true;
                    bool lck = (ci < this._a2ColLockedFlags.Length) ? this._a2ColLockedFlags[ci] : false;
                    if (lx <= labelW) {
                        if (lx >= labelW - 44.0f && lx < labelW - 26.0f) {
                            string vEnc = this.EncodePayloadPair("extra.kind", "mount")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(mtIdx))
                                        + this.EncodePayloadPair("extra.visible", vis ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_visible", vEnc);
                            e.Handled = true;
                            return;
                        }
                        if (lx >= labelW - 26.0f && lx <= labelW - 6.0f) {
                            string lEnc = this.EncodePayloadPair("extra.kind", "mount")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(mtIdx))
                                        + this.EncodePayloadPair("extra.locked", lck ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_locked", lEnc);
                            e.Handled = true;
                            return;
                        }
                        if (e.ClickCount >= 2) {
                            this._animTimelineDopeCanvas.ReleaseMouseCapture();
                            this.BeginAnim2dInlineRename("mount", mtIdx, false, this.Anim2dCleanTrackName(this._a2ColNames[ci]), 8.0f, curY + 2.0f, labelW - 60.0f, 20.0f);
                            e.Handled = true;
                            return;
                        }
                    }
                    if (lx > labelW && !lck && this.TryStartAnim2dKeyframeDrag("mount", mtIdx, false, lx, labelW, timelineW, curY, rowH)) {
                        e.Handled = true;
                        return;
                    }
                    string selEnc = this.EncodePayloadPair("extra.colliderIndex", EditorMath.IntToStr(mtIdx));
                    this.DispatchCommand("anim2d_select_collider", selEnc);
                    if (lx > labelW && !lck) {
                        float cx0 = this.AnimTimelineTimeToX(this._a2ColStartSec[ci], labelW, timelineW);
                        float cx1 = this.AnimTimelineTimeToX(this._a2ColEndSec[ci], labelW, timelineW);
                        this._a2DragSpanKind = 3;
                        this._a2DragSpanRowIdx = ci;
                        this._a2DragSpanOrigStart = this._a2ColStartSec[ci];
                        this._a2DragSpanOrigEnd = this._a2ColEndSec[ci];
                        this._a2DragSpanCurStart = this._a2DragSpanOrigStart;
                        this._a2DragSpanCurEnd = this._a2DragSpanOrigEnd;
                        this._a2DragSpanAnchorTime = this.AnimTimelineXToTime(lx, labelW, timelineW);
                        this._a2DragSpanEdge = (Math.Absf(lx - cx0) <= 7.0f) ? 1 : ((Math.Absf(lx - cx1) <= 7.0f) ? 2 : 0);
                    }
                    e.Handled = true;
                    return;
                } else if (rk == "audio") {
                    int sai = rIdx;
                    int rawSa = sai < this._a2SaIdx.Length ? this._a2SaIdx[sai] : sai;
                    bool vis = (sai < this._a2SaVisibleFlags.Length) ? this._a2SaVisibleFlags[sai] : true;
                    bool lck = (sai < this._a2SaLockedFlags.Length) ? this._a2SaLockedFlags[sai] : false;
                    string aName = (sai < this._a2SaNames.Length && this._a2SaNames[sai].Length > 0) ? this._a2SaNames[sai] : this._a2SaPills[sai];
                    if (lx <= labelW) {
                        if (lx >= labelW - 44.0f && lx < labelW - 26.0f) {
                            string vEnc = this.EncodePayloadPair("extra.kind", "audio")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawSa))
                                        + this.EncodePayloadPair("extra.visible", vis ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_visible", vEnc);
                            e.Handled = true;
                            return;
                        }
                        if (lx >= labelW - 26.0f && lx <= labelW - 6.0f) {
                            string lEnc = this.EncodePayloadPair("extra.kind", "audio")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawSa))
                                        + this.EncodePayloadPair("extra.locked", lck ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_locked", lEnc);
                            e.Handled = true;
                            return;
                        }
                        if (e.ClickCount >= 2) {
                            this._animTimelineDopeCanvas.ReleaseMouseCapture();
                            this.BeginAnim2dInlineRename("audio", rawSa, false, aName, 8.0f, curY + 2.0f, labelW - 60.0f, 20.0f);
                            e.Handled = true;
                            return;
                        }
                    }
                    if (lx > labelW && this.TryStartAnim2dKeyframeDrag("audio", rawSa, false, lx, labelW, timelineW, curY, rowH)) {
                        e.Handled = true;
                        return;
                    }
                    string selAudEnc = this.EncodePayloadPair("extra.kind", "0")
                                     + this.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(rawSa));
                    this.DispatchCommand("anim2d_select_script_action", selAudEnc);
                    if (lx > labelW) {
                        float aDur = (sai < this._a2SaDurSec.Length) ? this._a2SaDurSec[sai] : 0.25f;
                        float aSt = this._a2SaTimeSec[sai];
                        float aEn = aSt + aDur;
                        float ax0 = this.AnimTimelineTimeToX(aSt, labelW, timelineW);
                        float ax1 = this.AnimTimelineTimeToX(aEn, labelW, timelineW);
                        this._a2DragSpanKind = 4;
                        this._a2DragSpanRowIdx = sai;
                        this._a2DragSpanOrigStart = aSt;
                        this._a2DragSpanOrigEnd = aEn;
                        this._a2DragSpanCurStart = aSt;
                        this._a2DragSpanCurEnd = aEn;
                        this._a2DragSpanAnchorTime = this.AnimTimelineXToTime(lx, labelW, timelineW);
                        this._a2DragSpanEdge = (Math.Absf(lx - ax0) <= 7.0f) ? 1 : ((Math.Absf(lx - ax1) <= 7.0f) ? 2 : 0);
                    }
                    e.Handled = true;
                    return;
                } else if (rk == "event") {
                    int ei = rIdx;
                    bool vis = (ei < this._a2EvVisibleFlags.Length) ? this._a2EvVisibleFlags[ei] : true;
                    bool lck = (ei < this._a2EvLockedFlags.Length) ? this._a2EvLockedFlags[ei] : false;
                    if (lx <= labelW) {
                        if (lx >= labelW - 44.0f && lx < labelW - 26.0f) {
                            string vEnc = this.EncodePayloadPair("extra.kind", "event")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(ei))
                                        + this.EncodePayloadPair("extra.visible", vis ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_visible", vEnc);
                            e.Handled = true;
                            return;
                        }
                        if (lx >= labelW - 26.0f && lx <= labelW - 6.0f) {
                            string lEnc = this.EncodePayloadPair("extra.kind", "event")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(ei))
                                        + this.EncodePayloadPair("extra.locked", lck ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_locked", lEnc);
                            e.Handled = true;
                            return;
                        }
                        if (e.ClickCount >= 2) {
                            this._animTimelineDopeCanvas.ReleaseMouseCapture();
                            string eName = (ei < this._aEvNames.Length) ? this._aEvNames[ei] : "Event";
                            this.BeginAnim2dInlineRename("event", ei, false, eName, 8.0f, curY + 2.0f, labelW - 60.0f, 20.0f);
                            e.Handled = true;
                            return;
                        }
                    }
                    this.DispatchCommand("anim2d_select_event_track", this.EncodePayloadPair("extra.eventIndex", EditorMath.IntToStr(ei)));
                    this.DispatchCommand("anim2d_select_event", this.EncodePayloadPair("extra.eventIndex", EditorMath.IntToStr(ei)));
                    if (lx > labelW) {
                        this._a2DragSpanKind = 5;
                        this._a2DragSpanRowIdx = ei;
                        this._a2DragSpanOrigStart = this._aEvTimes[ei];
                        this._a2DragSpanOrigEnd = this._aEvTimes[ei] + 0.05f;
                        this._a2DragSpanCurStart = this._a2DragSpanOrigStart;
                        this._a2DragSpanCurEnd = this._a2DragSpanOrigEnd;
                        this._a2DragSpanAnchorTime = this.AnimTimelineXToTime(lx, labelW, timelineW);
                        this._a2DragSpanEdge = 0;
                    }
                    e.Handled = true;
                    return;
                } else if (rk == "window") {
                    int sai = rIdx;
                    int rawSa = sai < this._a2SaIdx.Length ? this._a2SaIdx[sai] : sai;
                    bool vis = (sai < this._a2SaVisibleFlags.Length) ? this._a2SaVisibleFlags[sai] : true;
                    bool lck = (sai < this._a2SaLockedFlags.Length) ? this._a2SaLockedFlags[sai] : false;
                    string wName = (sai < this._a2SaNames.Length && this._a2SaNames[sai].Length > 0) ? this._a2SaNames[sai] : this._a2SaPills[sai];
                    if (lx <= labelW) {
                        if (lx >= labelW - 44.0f && lx < labelW - 26.0f) {
                            string vEnc = this.EncodePayloadPair("extra.kind", "window")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawSa))
                                        + this.EncodePayloadPair("extra.visible", vis ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_visible", vEnc);
                            e.Handled = true;
                            return;
                        }
                        if (lx >= labelW - 26.0f && lx <= labelW - 6.0f) {
                            string lEnc = this.EncodePayloadPair("extra.kind", "window")
                                        + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(rawSa))
                                        + this.EncodePayloadPair("extra.locked", lck ? "0" : "1");
                            this.DispatchCommand("anim2d_set_track_locked", lEnc);
                            e.Handled = true;
                            return;
                        }
                        if (e.ClickCount >= 2) {
                            this._animTimelineDopeCanvas.ReleaseMouseCapture();
                            this.BeginAnim2dInlineRename("window", rawSa, false, wName, 8.0f, curY + 2.0f, labelW - 60.0f, 20.0f);
                            e.Handled = true;
                            return;
                        }
                    }
                    string selWinEnc = this.EncodePayloadPair("extra.kind", "1")
                                     + this.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(rawSa));
                    this.DispatchCommand("anim2d_select_script_action", selWinEnc);
                    if (lx > labelW) {
                        float wDur = (sai < this._a2SaDurSec.Length) ? this._a2SaDurSec[sai] : 0.16f;
                        float wSt = this._a2SaTimeSec[sai];
                        float wEn = wSt + wDur;
                        float wx0 = this.AnimTimelineTimeToX(wSt, labelW, timelineW);
                        float wx1 = this.AnimTimelineTimeToX(wEn, labelW, timelineW);
                        this._a2DragSpanKind = 6;
                        this._a2DragSpanRowIdx = sai;
                        this._a2DragSpanOrigStart = wSt;
                        this._a2DragSpanOrigEnd = wEn;
                        this._a2DragSpanCurStart = wSt;
                        this._a2DragSpanCurEnd = wEn;
                        this._a2DragSpanAnchorTime = this.AnimTimelineXToTime(lx, labelW, timelineW);
                        this._a2DragSpanEdge = (Math.Absf(lx - wx0) <= 7.0f) ? 1 : ((Math.Absf(lx - wx1) <= 7.0f) ? 2 : 0);
                    }
                    e.Handled = true;
                    return;
                }
            }
        }

        // Fallback: scrub at pointer time
        this._aTimelineScrubbing = true;
        this._a2DraggingFrameIdx = -1;
        this.DispatchAnimScrub(lx);
        e.Handled = true;
    }

    internal void OnAnim2dStripPointerMove(MouseEventArgs e) {
        if (e == null || this._animTimelineDopeCanvas == null) { return; }
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._animTimelineDopeCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
        float labelW = 196.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        if (this._a2DragSpanKind == 7 && this._a2DragKfIdx >= 0) {
            bool bypassSnap = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
            float rawT = this.AnimTimelineXToTime(lx, labelW, timelineW);
            float snappedT = this.Anim2dSnapTimeToFrameEdge(rawT, labelW, timelineW, bypassSnap);
            this._a2DragKfCurTime = Math.Maxf(0.0f, snappedT);
            if (this._a2DragKfKind == "audio" && this._a2DragKfLaneH > 10.0f) {
                float topY = this._a2DragKfLaneY + 4.0f;
                float botY = this._a2DragKfLaneY + this._a2DragKfLaneH - 4.0f;
                float u = Math.Clampf((botY - ly) / Math.Maxf(6.0f, botY - topY), 0.0f, 1.0f);
                this._a2DragKfCurVol = u * 1.5f;
            }
            string enc = this.EncodePayloadPair("extra.kind", this._a2DragKfKind)
                       + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(this._a2DragKfRowIdx))
                       + this.EncodePayloadPair("extra.isDefault", this._a2DragKfIsDef ? "1" : "0")
                       + this.EncodePayloadPair("extra.kfIndex", EditorMath.IntToStr(this._a2DragKfIdx))
                       + this.EncodePayloadPair("extra.timeSec", this.FloatToStr(this._a2DragKfCurTime))
                       + this.EncodePayloadPair("extra.volume", this.FloatToStr(this._a2DragKfCurVol))
                       + this.EncodePayloadPair("extra.editPhase", "1");
            this.DispatchCommand("anim2d_patch_track_keyframe", enc);
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        if (this._a2DragSpanKind == 8 || this._a2DragSpanKind == 9) {
            float rawT = Math.Clampf(this.AnimTimelineXToTime(lx, labelW, timelineW), 0.0f, this._animDuration > 0.05f ? this._animDuration : 1.0f);
            float ns = this._a2MarkerPlayStart;
            float ne = this._a2MarkerPlayEnd;
            if (this._a2DragSpanKind == 8) { ns = Math.Minf(ne - 0.02f, rawT); }
            else { ne = Math.Maxf(ns + 0.02f, rawT); }
            this._a2MarkerPlayStart = ns;
            this._a2MarkerPlayEnd = ne;
            string enc = this.EncodePayloadPair("extra.enabled", "1")
                       + this.EncodePayloadPair("extra.startSec", this.FloatToStr(ns))
                       + this.EncodePayloadPair("extra.endSec", this.FloatToStr(ne));
            this.DispatchCommand("anim2d_set_work_area", enc);
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        if (this._a2DragSpanKind > 0 && this._a2DragSpanRowIdx >= 0) {
            bool bypassSnap = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
            float rawT = this.AnimTimelineXToTime(lx, labelW, timelineW);
            if (this._a2DragSpanKind == 1) {
                float snappedEnd = this.Anim2dSnapTimeToFrameEdge(rawT, labelW, timelineW, bypassSnap);
                float newEnd = Math.Maxf(this._a2DragSpanOrigStart + 0.02f, snappedEnd);
                this._a2DragSpanCurEnd = newEnd;
                float newDur = newEnd - this._a2DragSpanOrigStart;
                string enc = this.EncodePayloadPair("extra.vtIndex", EditorMath.IntToStr(this._a2DragVisualTrackIdx))
                           + this.EncodePayloadPair("extra.frameIndex", EditorMath.IntToStr(this._a2DragSpanRowIdx))
                           + this.EncodePayloadPair("extra.duration", this.FloatToStr(newDur))
                           + this.EncodePayloadPair("extra.editPhase", "1");
                this.DispatchCommand("anim2d_set_frame_dur", enc);
            } else if (this._a2DragSpanKind == 5) {
                float dt = rawT - this._a2DragSpanAnchorTime;
                float ns = this.Anim2dSnapTimeToFrameEdge(Math.Maxf(0.0f, this._a2DragSpanOrigStart + dt), labelW, timelineW, bypassSnap);
                this._a2DragSpanCurStart = ns;
                this._a2DragSpanCurEnd = ns + 0.05f;
            } else {
                float snappedT = this.Anim2dSnapTimeToFrameEdge(rawT, labelW, timelineW, bypassSnap);
                float ns = this._a2DragSpanOrigStart;
                float ne = this._a2DragSpanOrigEnd;
                float minLen = (this._a2DragSpanKind == 4) ? 0.04f : 0.02f;
                if (this._a2DragSpanEdge == 1) {
                    ns = Math.Minf(ne - minLen, snappedT);
                    if (ns < 0.0f) { ns = 0.0f; }
                } else if (this._a2DragSpanEdge == 2) {
                    ne = Math.Maxf(ns + minLen, snappedT);
                } else {
                    float dt = rawT - this._a2DragSpanAnchorTime;
                    float spanDur = Math.Maxf(minLen, this._a2DragSpanOrigEnd - this._a2DragSpanOrigStart);
                    ns = this.Anim2dSnapTimeToFrameEdge(Math.Maxf(0.0f, this._a2DragSpanOrigStart + dt), labelW, timelineW, bypassSnap);
                    ne = ns + spanDur;
                }
                this._a2DragSpanCurStart = ns;
                this._a2DragSpanCurEnd = ne;
            }
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        if (this._a2DraggingFrameIdx >= 0) {
            if (!this._a2FrameDragMoved && Math.Absf(lx - this._a2DragStartX) < 6.0f) {
                e.Handled = true;
                return;
            }
            this._a2FrameDragMoved = true;
            float t = this.AnimTimelineXToTime(lx, labelW, timelineW);
            int targetIdx = 0;
            int trackFrameCount = 0;
            for (int fi = 0; fi < this._a2VfTrackIdx.Length; fi += 1) {
                if (this._a2VfTrackIdx[fi] != this._a2DragVisualTrackIdx) { continue; }
                trackFrameCount += 1;
                float midT = this._a2VfStartSec[fi] + this._a2VfDurSec[fi] * 0.5f;
                if (t > midT) {
                    targetIdx = this._a2VfFrameIdx[fi] + 1;
                }
            }
            int maxIdx = trackFrameCount > 0 ? (trackFrameCount - 1) : 0;
            if (targetIdx > maxIdx) { targetIdx = maxIdx; }
            this._a2DropTargetFrameIdx = targetIdx;
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        if (this._aTimelineScrubbing) {
            this.DispatchAnimScrub(lx);
            e.Handled = true;
        }
    }

    internal void OnAnim2dStripPointerUp(MouseButtonEventArgs e) {
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.ReleaseMouseCapture(); }
        if (this._a2DragSpanKind == 1 && this._a2DragSpanRowIdx >= 0) {
            float finalDur = Math.Maxf(0.02f, this._a2DragSpanCurEnd - this._a2DragSpanOrigStart);
            string enc = this.EncodePayloadPair("extra.vtIndex", EditorMath.IntToStr(this._a2DragVisualTrackIdx))
                       + this.EncodePayloadPair("extra.frameIndex", EditorMath.IntToStr(this._a2DragSpanRowIdx))
                       + this.EncodePayloadPair("extra.duration", this.FloatToStr(finalDur))
                       + this.EncodePayloadPair("extra.editPhase", "2");
            this.DispatchCommand("anim2d_set_frame_dur", enc);
        } else if (this._a2DragSpanKind == 7 && this._a2DragKfIdx >= 0) {
            bool moved = Math.Absf(this._a2DragKfCurTime - this._a2DragKfOrigTime) > 0.002f
                      || Math.Absf(this._a2DragKfCurVol - this._a2DragKfOrigVol) > 0.01f;
            if (moved) {
                string enc = this.EncodePayloadPair("extra.kind", this._a2DragKfKind)
                           + this.EncodePayloadPair("extra.index", EditorMath.IntToStr(this._a2DragKfRowIdx))
                           + this.EncodePayloadPair("extra.isDefault", this._a2DragKfIsDef ? "1" : "0")
                           + this.EncodePayloadPair("extra.kfIndex", EditorMath.IntToStr(this._a2DragKfIdx))
                           + this.EncodePayloadPair("extra.timeSec", this.FloatToStr(this._a2DragKfCurTime))
                           + this.EncodePayloadPair("extra.volume", this.FloatToStr(this._a2DragKfCurVol))
                           + this.EncodePayloadPair("extra.editPhase", "2");
                this.DispatchCommand("anim2d_patch_track_keyframe", enc);
            }
            this._a2DragKfIdx = -1;
            this._a2DragKfKind = "";
        } else if (this._a2DragSpanKind == 2 && this._a2DragSpanRowIdx >= 0 && this._a2DragSpanRowIdx < this._a2OvIdx.Length) {
            bool moved = Math.Absf(this._a2DragSpanCurStart - this._a2DragSpanOrigStart) > 0.002f
                      || Math.Absf(this._a2DragSpanCurEnd - this._a2DragSpanOrigEnd) > 0.002f;
            if (moved) {
                int vtIdx = this._a2OvIdx[this._a2DragSpanRowIdx];
                string enc = this.EncodePayloadPair("extra.vtIndex", EditorMath.IntToStr(vtIdx))
                           + this.EncodePayloadPair("extra.start", this.FloatToStr(this._a2DragSpanCurStart))
                           + this.EncodePayloadPair("extra.end", this.FloatToStr(this._a2DragSpanCurEnd));
                this.DispatchCommand("anim2d_set_visual_track_span", enc);
            }
        } else if (this._a2DragSpanKind == 3 && this._a2DragSpanRowIdx >= 0 && this._a2DragSpanRowIdx < this._a2ColNames.Length) {
            bool moved = Math.Absf(this._a2DragSpanCurStart - this._a2DragSpanOrigStart) > 0.002f
                      || Math.Absf(this._a2DragSpanCurEnd - this._a2DragSpanOrigEnd) > 0.002f;
            if (moved) {
                int colIdx = this._a2DragSpanRowIdx < this._a2ColIdx.Length ? this._a2ColIdx[this._a2DragSpanRowIdx] : this._a2DragSpanRowIdx;
                string enc = this.EncodePayloadPair("extra.colliderIndex", EditorMath.IntToStr(colIdx))
                           + this.EncodePayloadPair("extra.start", this.FloatToStr(this._a2DragSpanCurStart))
                           + this.EncodePayloadPair("extra.end", this.FloatToStr(this._a2DragSpanCurEnd));
                this.DispatchCommand("anim2d_set_collider_span", enc);
            }
        } else if (this._a2DragSpanKind == 4 && this._a2DragSpanRowIdx >= 0 && this._a2DragSpanRowIdx < this._a2SaIdx.Length) {
            bool moved = Math.Absf(this._a2DragSpanCurStart - this._a2DragSpanOrigStart) > 0.002f
                      || Math.Absf(this._a2DragSpanCurEnd - this._a2DragSpanOrigEnd) > 0.002f;
            if (moved) {
                int rawSa = this._a2SaIdx[this._a2DragSpanRowIdx];
                string enc = this.EncodePayloadPair("extra.kind", "0")
                           + this.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(rawSa))
                           + this.EncodePayloadPair("extra.start", this.FloatToStr(this._a2DragSpanCurStart))
                           + this.EncodePayloadPair("extra.end", this.FloatToStr(this._a2DragSpanCurEnd));
                this.DispatchCommand("anim2d_set_script_span", enc);
            }
        } else if (this._a2DragSpanKind == 5 && this._a2DragSpanRowIdx >= 0 && this._a2DragSpanRowIdx < this._aEvTimes.Length) {
            bool moved = Math.Absf(this._a2DragSpanCurStart - this._a2DragSpanOrigStart) > 0.002f;
            if (moved) {
                string enc = this.EncodePayloadPair("extra.eventIndex", EditorMath.IntToStr(this._a2DragSpanRowIdx))
                           + this.EncodePayloadPair("extra.timeSec", this.FloatToStr(this._a2DragSpanCurStart));
                this.DispatchCommand("anim2d_set_event_time", enc);
            }
        } else if (this._a2DragSpanKind == 6 && this._a2DragSpanRowIdx >= 0 && this._a2DragSpanRowIdx < this._a2SaIdx.Length) {
            bool moved = Math.Absf(this._a2DragSpanCurStart - this._a2DragSpanOrigStart) > 0.002f
                      || Math.Absf(this._a2DragSpanCurEnd - this._a2DragSpanOrigEnd) > 0.002f;
            if (moved) {
                int rawSa = this._a2SaIdx[this._a2DragSpanRowIdx];
                string enc = this.EncodePayloadPair("extra.kind", "1")
                           + this.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(rawSa))
                           + this.EncodePayloadPair("extra.start", this.FloatToStr(this._a2DragSpanCurStart))
                           + this.EncodePayloadPair("extra.end", this.FloatToStr(this._a2DragSpanCurEnd));
                this.DispatchCommand("anim2d_set_script_span", enc);
            }
        }
        this._a2DragSpanKind = 0;
        this._a2DragSpanRowIdx = -1;
        if (this._a2DraggingFrameIdx >= 0 && this._a2FrameDragMoved && this._a2DropTargetFrameIdx >= 0 && this._a2DropTargetFrameIdx != this._a2DraggingFrameIdx) {
            string enc = this.EncodePayloadPair("extra.vtIndex", EditorMath.IntToStr(this._a2DragVisualTrackIdx))
                + this.EncodePayloadPair("extra.fromIndex", EditorMath.IntToStr(this._a2DraggingFrameIdx))
                + this.EncodePayloadPair("extra.toIndex", EditorMath.IntToStr(this._a2DropTargetFrameIdx));
            this.DispatchCommand("anim2d_move_frame", enc);
        }
        this._a2DraggingFrameIdx = -1;
        this._a2DropTargetFrameIdx = -1;
        this._a2FrameDragMoved = false;
        this._aTimelineScrubbing = false;
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        if (e != null) { e.Handled = true; }
    }

    // -------------------------------------------------------------------------
    // Anim2D Left Outliner: Godot 4 Scene Tree (Toolbar + Filter + TreeView)
    // -------------------------------------------------------------------------
    internal Grid BuildAnim2dNavigatorHost() {
        var self = this;
        var root = new Grid();
        root.Name = "Anim2dNavigatorRoot";
        root.SetRowDefinitions("34,*");
        root.Visibility = Visibility.Collapsed;

        // Row 0: Animation outliner actions and workspace shortcuts.
        var toolBarWrap = new Border();
        toolBarWrap.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        toolBarWrap.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(toolBarWrap, "Theme.BgHeader");
        this.BindThemeBorder(toolBarWrap, "Theme.Border");
        UIElement.SetGridRow(toolBarWrap, 0);

        var toolBarGrid = new Grid();
        toolBarGrid.SetColumnDefinitions("Auto,*,Auto");

        this._a2BtnAddPart = new Button();
        this._a2BtnAddPart.Height = 23.0f;
        this._a2BtnAddPart.Padding = new Thickness(8.0f, 0.0f, 9.0f, 0.0f);
        this._a2BtnAddPart.CornerRadius = new CornerRadius(4.0f);
        this._a2BtnAddPart.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(this._a2BtnAddPart, "Theme.BgInput");
        this.BindThemeBorder(this._a2BtnAddPart, "Theme.BorderSubtle");
        this.MarkButtonLocalChrome(this._a2BtnAddPart);
        var addAnimRow = new StackPanel();
        addAnimRow.Orientation = Orientation.Horizontal;
        addAnimRow.Spacing = 6.5f;
        addAnimRow.VerticalAlignment = VerticalAlignment.Center;
        addAnimRow.IsHitTestVisible = false;
        Path addAnimIc = this.MakeVectorIcon("add", 11.0f, "Theme.AccentHover");
        addAnimIc.VerticalAlignment = VerticalAlignment.Center;
        var addAnimTxt = new TextBlock(this.BpLoc("BtnAnim2dAddAnimation", "Animation", "Animation"));
        addAnimTxt.FontSize = 11.0f;
        addAnimTxt.VerticalAlignment = VerticalAlignment.Center;
        addAnimTxt.IsHitTestVisible = false;
        this.BindThemeForeground(addAnimTxt, "Theme.TextPrimary");
        addAnimRow.AddChild(addAnimIc);
        addAnimRow.AddChild(addAnimTxt);
        this._a2BtnAddPart.SetContent(addAnimRow);
        this._a2BtnAddPart.SetToolTip(this.BpLoc("TipAnim2dAddClip", "Add a new 2D animation", "新建 2D 动画"));
        this._a2BtnAddPart.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_clip", "");
        };
        UIElement.SetGridColumn(this._a2BtnAddPart, 0);

        var rightHeaderIcons = new StackPanel();
        rightHeaderIcons.Orientation = Orientation.Horizontal;
        rightHeaderIcons.Spacing = 3.0f;
        rightHeaderIcons.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightHeaderIcons, 2);

        this._a2BtnHeaderSm = new Button();
        this._a2BtnHeaderSm.Height = 22.0f;
        this._a2BtnHeaderSm.Width = 24.0f;
        this._a2BtnHeaderSm.Padding = new Thickness(0.0f);
        this._a2BtnHeaderSm.CornerRadius = new CornerRadius(4.0f);
        this._a2BtnHeaderSm.Name = "Anim2dStateMachineShortcut";
        this._a2BtnHeaderSm.SetContent(this.MakeVectorIcon("graph", 14.0f, "Theme.TextSecondary"));
        this._a2BtnHeaderSm.SetToolTip(this.BpLoc("TipHeaderStateMachine", "State Machine (Toggle Stage Graph)", "状态机 (切换状态机画布)"));
        this._a2BtnHeaderSm.Click += (object s, RoutedEventArgs e) => {
            if (self._anim2dCanvasKind == "tree" || self._anim2dCanvasKind == "blendspace2d") {
                string enc = self.EncodePayloadPair("extra.kind", "clip")
                           + self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(self._anim2dNavActiveClip >= 0 ? self._anim2dNavActiveClip : 0));
                self.DispatchCommand("anim2d_select_nav_item", enc);
            } else {
                string enc = self.EncodePayloadPair("extra.kind", "tree")
                           + self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(self._anim2dNavActiveLayer >= 0 ? self._anim2dNavActiveLayer : 0));
                self.DispatchCommand("anim2d_select_nav_item", enc);
            }
        };
        this._a2BtnInstantiateChild = this._a2BtnHeaderSm;

        this._a2BtnHeaderScript = new Button();
        this._a2BtnHeaderScript.Height = 22.0f;
        this._a2BtnHeaderScript.Width = 24.0f;
        this._a2BtnHeaderScript.Padding = new Thickness(0.0f);
        this._a2BtnHeaderScript.CornerRadius = new CornerRadius(4.0f);
        this._a2BtnHeaderScript.Name = "Anim2dControllerScriptShortcut";
        this._a2BtnHeaderScript.SetContent(this.MakeVectorIcon("script_scroll", 14.0f, "Theme.TextSecondary"));
        this._a2BtnHeaderScript.SetToolTip(this.BpLoc("TipHeaderScript", "Controller Script (.rs)", "绑定脚本 (.rs)"));
        this._a2BtnHeaderScript.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_select_nav_item", self.EncodePayloadPair("extra.kind", "script"));
        };

        rightHeaderIcons.AddChild(this._a2BtnHeaderSm);
        rightHeaderIcons.AddChild(this._a2BtnHeaderScript);

        toolBarGrid.AddChild(this._a2BtnAddPart);
        toolBarGrid.AddChild(rightHeaderIcons);
        toolBarWrap.Child = toolBarGrid;

        // Row 1: Animation TreeView (no filter search box)
        this._anim2dHierSearchBox = null;
        var treeHost = new Grid();
        UIElement.SetGridRow(treeHost, 1);

        this._anim2dNavTree = new TreeView();
        this._anim2dNavTree.Name = "Anim2dSceneTree";
        this._anim2dNavTree.Focusable = true;
        this._anim2dNavTree.Margin = new Thickness(4.0f);
        this._anim2dNavTree.Padding = new Thickness(2.0f, 4.0f, 2.0f, 6.0f);
        this._anim2dNavTree.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "hierarchy";
        };
        this._anim2dNavTree.SizeChanged += (object s, SizeChangedEventArgs e) => {
            if (e != null && e.WidthChanged) {
                self.SyncAnim2dNavRowHeaderWidths();
            }
        };
        this._anim2dNavTree.MouseMove += (object s, MouseEventArgs e) => {
            self.OnAnim2dNavTreeMouseMove(e);
        };
        this._anim2dNavTree.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnAnim2dNavTreeMouseUp(e);
        };
        this._anim2dNavTree.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            if (e != null && !e.Handled) {
                self._lastInteractedPaneId = "hierarchy";
                int selIdx = self.SelectedAnim2dPartIndex();
                self.OpenAnim2dNodeContextMenu(self._anim2dNavTree, selIdx >= 0 ? selIdx : 0, -1, "", e.X, e.Y, true);
                e.Handled = true;
            }
        };
        this._anim2dNavTree.KeyDown += (object s, KeyEventArgs e) => {
            if (e == null || self.IsTextInputFocused()) { return; }
            if (e.Key == KeyCode.Delete && self._anim2dCanvasKind == "clip" && self._anim2dNavActiveClip >= 0) {
                self.DispatchCommand("motion_remove_clip", self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(self._anim2dNavActiveClip)));
                e.Handled = true;
            }
        };
        treeHost.AddChild(this._anim2dNavTree);

        this._a2NavEmptyOverlay = new StackPanel();
        this._a2NavEmptyOverlay.Orientation = Orientation.Vertical;
        this._a2NavEmptyOverlay.Margin = new Thickness(12.0f);
        this._a2NavEmptyOverlay.IsHitTestVisible = false;
        this._a2NavEmptyOverlay.Visibility = Visibility.Collapsed;
        treeHost.AddChild(this._a2NavEmptyOverlay);

        root.AddChild(toolBarWrap);
        root.AddChild(treeHost);
        this._anim2dNavHost = root;
        this.RefreshAnim2dHeaderIconsChrome();
        return root;
    }

    internal void RefreshAnim2dHeaderIconsChrome() {
        bool isSm = (this._anim2dCanvasKind == "tree" || this._anim2dCanvasKind == "blendspace2d");
        bool isScript = (this._anim2dCanvasKind == "script");
        bool isActor = (this._anim2dCanvasKind == "actor");
        if (this._a2BtnHeaderSm != null) {
            this.StyleActionToggleButton(this._a2BtnHeaderSm, isSm);
            Path icon = this._a2BtnHeaderSm.Content as Path;
            if (icon != null) { icon.SetResourceReference("Fill", isSm ? "Theme.TextPrimary" : "Theme.TextSecondary"); }
        }
        if (this._a2BtnHeaderScript != null) {
            this.StyleActionToggleButton(this._a2BtnHeaderScript, isScript);
            Path icon = this._a2BtnHeaderScript.Content as Path;
            if (icon != null) { icon.SetResourceReference("Fill", isScript ? "Theme.TextPrimary" : "Theme.TextSecondary"); }
        }
        if (this._a2BtnHeaderSettings != null) {
            if (isActor) {
                this.StyleActionToggleButton(this._a2BtnHeaderSettings, true);
            } else {
                this.StyleFlatButton(this._a2BtnHeaderSettings);
            }
        }
    }

    internal int SelectedAnim2dPartIndex() {
        for (int i = 0; i < this._a2PartIdx.Length && i < this._a2PartSel.Length; i += 1) {
            if (this._a2PartSel[i]) { return this._a2PartIdx[i]; }
        }
        return -1;
    }

    internal int ComputeAnim2dPartDepth(int partIdx) {
        if (this._a2PartIdx == null || this._a2PartParentIdx == null) { return 0; }
        int depth = 0;
        int cur = partIdx;
        int guard = 0;
        while (cur >= 0 && guard < 32) {
            guard += 1;
            int pid = -1;
            for (int i = 0; i < this._a2PartIdx.Length && i < this._a2PartParentIdx.Length; i += 1) {
                if (this._a2PartIdx[i] == cur) {
                    pid = this._a2PartParentIdx[i];
                    break;
                }
            }
            if (pid < 0 || pid == cur) { break; }
            depth += 1;
            cur = pid;
        }
        return depth;
    }

    internal bool IsAnim2dPartOrDescendant(int ancestorIdx, int candidateIdx) {
        if (ancestorIdx < 0 || candidateIdx < 0) { return false; }
        if (ancestorIdx == candidateIdx) { return true; }
        int cur = candidateIdx;
        int guard = 0;
        while (cur >= 0 && guard < 32) {
            if (cur == ancestorIdx) { return true; }
            int nextPar = -1;
            for (int i = 0; i < this._a2PartIdx.Length && i < this._a2PartParentIdx.Length; i += 1) {
                if (this._a2PartIdx[i] == cur) {
                    nextPar = this._a2PartParentIdx[i];
                    break;
                }
            }
            if (nextPar == cur) { break; }
            cur = nextPar;
            guard += 1;
        }
        return false;
    }

    internal void SyncAnim2dNavRowHeaderWidths() {
        if (this._anim2dNavTree == null || this._a2TreeItemHeaders == null || this._a2TreeItemIds == null) { return; }
        float treeW = this._anim2dNavTree.ActualWidth > 60.0f
            ? this._anim2dNavTree.ActualWidth
            : (this._anim2dNavTree.ScreenBoundsWidth > 60.0f ? this._anim2dNavTree.ScreenBoundsWidth : 268.0f);
        for (int i = 0; i < this._a2TreeItemHeaders.Length && i < this._a2TreeItemIds.Length; i += 1) {
            UIElement hEl = this._a2TreeItemHeaders[i];
            if (hEl != null) {
                int depth = this.ComputeAnim2dPartDepth(this._a2TreeItemIds[i]);
                hEl.Width = Math.Maxf(110.0f, treeW - (float)depth * 15.0f - 46.0f);
            }
        }
    }

    internal string ResolveAnim2dPartIcon(string pkind) {
        if (pkind == "ActorRoot" || pkind == "Root") { return "anim_root"; }
        if (pkind == "AnimatedSprite2D" || pkind == "AnimatedSprite") { return "anim_sprite"; }
        if (pkind == "Sprite2D" || pkind == "Sprite") { return "sprite"; }
        if (pkind == "Socket2D" || pkind == "Socket") { return "pivot"; }
        if (pkind == "Collision2D" || pkind == "Hitbox" || pkind == "Hurtbox") { return "diamond_hollow"; }
        if (pkind == "AnimationPlayer") { return "anim_player"; }
        if (pkind == "AnimationTree") { return "graph"; }
        return "entity_empty";
    }

    internal string ResolveAnim2dPartIconBrush(string pkind) {
        if (pkind == "ActorRoot" || pkind == "Root") { return "Theme.Info"; }
        if (pkind == "AnimatedSprite2D" || pkind == "AnimatedSprite") { return "Theme.AccentHover"; }
        if (pkind == "Sprite2D" || pkind == "Sprite") { return "Theme.Info"; }
        if (pkind == "Socket2D" || pkind == "Socket") { return "Theme.Info"; }
        if (pkind == "Collision2D" || pkind == "Hitbox" || pkind == "Hurtbox") { return "Theme.Info"; }
        if (pkind == "AnimationPlayer" || pkind == "AnimationTree") { return "Theme.Purple"; }
        return "Theme.TextSecondary";
    }

    internal void AddAnim2dNodeMenuItem(
        MenuItem targetSub,
        ContextMenu targetCm,
        string icon,
        string label,
        string kind,
        string brush,
        string explicitParentName) {
        var self = this;
        string capParent = explicitParentName == null ? "" : explicitParentName;
        string capKind = kind;
        MenuItem mi = this.MakeStudioMenuItem(icon, label, "", false, false, brush);
        mi.Click += (object ms, RoutedEventArgs me) => {
            string enc = self.EncodePayloadPair("extra.kind", capKind);
            if (capParent.Length > 0) {
                enc = enc + self.EncodePayloadPair("extra.parentName", capParent);
            }
            self.DispatchCommand("anim2d_add_part", enc);
        };
        if (targetSub != null) { targetSub.AddItem(mi); }
        else if (targetCm != null) { targetCm.AddItem(mi); }
    }

    internal void PopulateAnim2dAddNodeItems(MenuItem targetSub, ContextMenu targetCm, string explicitParentName) {
        this.AddAnim2dNodeMenuItem(targetSub, targetCm, "diamond_hollow", this.BpLoc("MenuAddCombatBox", "Combat Box (Hurtbox / Hitbox)", "判定框 (Hurtbox / Hitbox)"), "Collision2D", "Theme.Warning", explicitParentName);
        this.AddAnim2dNodeMenuItem(targetSub, targetCm, "pivot", this.BpLoc("MenuAddDefaultSocket", "Socket / Marker (Muzzle)", "挂点 (Muzzle / Socket)"), "Socket2D", "Theme.Success", explicitParentName);
        if (targetSub != null) { targetSub.AddItem(new Separator()); }
        else if (targetCm != null) { targetCm.AddItem(new Separator()); }
        this.AddAnim2dNodeMenuItem(targetSub, targetCm, "anim_sprite", this.BpLoc("MenuAddAnimVisualLayer", "Visual Layer (Animated)", "视觉层 (序列帧)"), "AnimatedSprite2D", "Theme.AccentHover", explicitParentName);
        this.AddAnim2dNodeMenuItem(targetSub, targetCm, "sprite", this.BpLoc("MenuAddStaticVisualLayer", "Visual Layer (Static)", "视觉层 (静态贴图)"), "Sprite2D", "Theme.Info", explicitParentName);
        if (targetCm != null) {
            targetCm.AddItem(new Separator());
            MenuItem subAnimMenu = this.MakeStudioSubmenuItem("layers", this.BpLoc("MenuAttachSubAnim", "Sub-Animation (.anim2d)", "引用外部子动画 (.anim2d)"), "Theme.AccentHover");
            this.PopulateAnim2dInstantiateItems(subAnimMenu, null, -1);
            targetCm.AddItem(subAnimMenu);
        }
    }

    internal void OpenAnim2dAddNodeMenu(UIElement anchor, int parentPartIdx, float screenX, float screenY, bool atPoint) {
        if (!atPoint && this._a2PartAddMenu != null && this._a2PartAddMenu.IsOpen &&
            this.IsSameElement(this._a2PartAddMenu.PlacementTarget, anchor)) {
            this._a2PartAddMenu.IsOpen = false;
            return;
        }
        if (this._a2PartAddMenu != null) {
            this._a2PartAddMenu.IsOpen = false;
            this._a2PartAddMenu.DisposeSubtree();
            this._a2PartAddMenu = null;
        }
        string parentName = "";
        if (parentPartIdx >= 0) {
            for (int i = 0; i < this._a2PartIdx.Length && i < this._a2PartNames.Length; i += 1) {
                if (this._a2PartIdx[i] == parentPartIdx) {
                    parentName = this._a2PartNames[i];
                    break;
                }
            }
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        this.PopulateAnim2dAddNodeItems(null, cm, parentName);
        this._a2PartAddMenu = cm;
        if (atPoint) {
            cm.Open(this, screenX, screenY);
        } else {
            cm.PlacementTarget = anchor;
            cm.IsOpen = true;
        }
    }

    internal void PopulateAnim2dInstantiateItems(MenuItem targetSub, ContextMenu targetCm, int parentPartIdx) {
        var self = this;
        int capParentIdx = parentPartIdx;
        string curDoc = this._activeStageDocPath == null ? "" : this._activeStageDocPath.Replace("\\", "/").ToLower();
        int added = 0;
        if (this._assetPaths != null) {
            for (int i = 0; i < this._assetPaths.Length; i += 1) {
                string rawP = this._assetPaths[i];
                if (rawP == null || rawP.Length == 0) { continue; }
                string norm = rawP.Replace("\\", "/");
                string low = norm.ToLower();
                if (!low.EndsWith(".anim2d")) { continue; }
                if (curDoc.Length > 0 && low == curDoc) { continue; }
                string capPath = rawP;
                MenuItem mi = this.MakeStudioMenuItem("motion_amob", norm, "", false, false, "Theme.AccentHover");
                mi.Click += (object ms, RoutedEventArgs me) => {
                    string enc = self.EncodePayloadPair("assetPath", capPath);
                    if (capParentIdx >= 0) {
                        enc = enc + self.EncodePayloadPair("extra.parentIndex", EditorMath.IntToStr(capParentIdx));
                    }
                    self.DispatchCommand("anim2d_instantiate_child", enc);
                };
                if (targetSub != null) { targetSub.AddItem(mi); }
                else if (targetCm != null) { targetCm.AddItem(mi); }
                added += 1;
            }
        }
        if (added == 0) {
            MenuItem none = this.MakeMenuAction(this.BpLoc("MsgNoChildAnim2d", "No other .anim2d assets in project", "项目中没有其他 .anim2d 资产"), "", "");
            none.IsEnabled = false;
            if (targetSub != null) { targetSub.AddItem(none); }
            else if (targetCm != null) { targetCm.AddItem(none); }
        }
    }

    internal void OpenAnim2dInstantiateMenu(UIElement anchor, int parentPartIdx, float screenX, float screenY, bool atPoint) {
        if (!atPoint && this._a2InstantiateMenu != null && this._a2InstantiateMenu.IsOpen &&
            this.IsSameElement(this._a2InstantiateMenu.PlacementTarget, anchor)) {
            this._a2InstantiateMenu.IsOpen = false;
            return;
        }
        if (this._a2InstantiateMenu != null) {
            this._a2InstantiateMenu.IsOpen = false;
            this._a2InstantiateMenu.DisposeSubtree();
            this._a2InstantiateMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        this.PopulateAnim2dInstantiateItems(null, cm, parentPartIdx);
        this._a2InstantiateMenu = cm;
        if (atPoint) {
            cm.Open(this, screenX, screenY);
        } else {
            cm.PlacementTarget = anchor;
            cm.IsOpen = true;
        }
    }

    internal void OpenAnim2dClipContextMenu(UIElement anchor, int clipIdx, string clipName, float screenX, float screenY) {
        var self = this;
        if (this._a2ClipContextMenu != null) {
            this._a2ClipContextMenu.IsOpen = false;
            this._a2ClipContextMenu.DisposeSubtree();
            this._a2ClipContextMenu = null;
        }
        var menu = new ContextMenu();
        this.PrepareCleanContextMenu(menu);

        int capIdx = clipIdx;
        MenuItem addItem = this.MakeStudioMenuItem("add", this.BpLoc("MenuNewClip", "New Clip", "新建动作"), "", false, false, "Theme.AccentHover");
        addItem.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_add_clip", "");
        };
        menu.AddItem(addItem);

        MenuItem dupItem = this.MakeStudioMenuItem("copy", this.BpLoc("MenuDupClip", "Duplicate Clip", "复制动作"), "", false, false, "Theme.Info");
        dupItem.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_duplicate_clip", self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(capIdx)));
        };
        menu.AddItem(dupItem);

        menu.AddItem(new Separator());
        MenuItem delItem = this.MakeStudioMenuItem("trash", this.LocText("BtnDel", "Delete"), "", false, false, "Theme.Danger");
        delItem.IsEnabled = this._a2ClipIdx != null && this._a2ClipIdx.Length > 1;
        delItem.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_remove_clip", self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(capIdx)));
        };
        menu.AddItem(delItem);

        this._a2ClipContextMenu = menu;
        menu.Open(this, screenX, screenY);
    }

    internal Grid MakeAnim2dSectionHeader(string iconKey, string iconBrush, string title, string badgeText, float width) {
        var hdr = new Grid();
        hdr.SetColumnDefinitions("Auto,*,Auto");
        hdr.ColumnSpacing = 6.0f;
        hdr.Height = 23.0f;
        hdr.Width = Math.Maxf(110.0f, width);

        Path ic = this.MakeVectorIcon(iconKey, 12.5f, iconBrush);
        ic.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(ic, 0);
        hdr.AddChild(ic);

        var lbl = new TextBlock(title);
        lbl.FontSize = 11.5f;
        lbl.FontWeight = "SemiBold";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lbl, "Theme.TextSecondary");
        UIElement.SetGridColumn(lbl, 1);
        hdr.AddChild(lbl);

        if (badgeText != null && badgeText.Length > 0) {
            var bdg = new TextBlock(badgeText);
            bdg.FontSize = 10.5f;
            bdg.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(bdg, "Theme.TextMuted");
            UIElement.SetGridColumn(bdg, 2);
            hdr.AddChild(bdg);
        }
        return hdr;
    }

    internal void RebuildAnim2dNavigatorUi() {
        if (this._anim2dNavTree == null) { return; }
        bool hadTreeFocus = this.IsElementInside(InputDispatcher.FocusedElement(), this._anim2dNavTree);
        int oldCnt = this._anim2dNavTree.ItemCount();
        var oldItems = new UIElement[0];
        for (int oi = 0; oi < oldCnt; oi += 1) {
            DependencyObject obox = this._anim2dNavTree.GetItemBoxAt(oi);
            if (obox is UIElement) {
                oldItems.Push(obox as UIElement);
            }
        }
        this._anim2dNavTree.ClearItems();
        for (int oi = 0; oi < oldItems.Length; oi += 1) {
            if (oldItems[oi] != null) {
                oldItems[oi].DisposeSubtree();
            }
        }
        if (this._a2NavEmptyOverlay != null) {
            this.ClearPanelChildrenSafely(this._a2NavEmptyOverlay);
        }
        this._a2TreeItemHeaders = new UIElement[0];
        this._a2TreeItemIds = new int[0];
        this._motionNodeRenameBox = null;

        var self = this;
        var idToItem = new Dictionary<int, TreeViewItem>();
        this._a2TreeRows = idToItem;

        string filter = this._anim2dHierSearchBox != null && this._anim2dHierSearchBox.Text != null
            ? this._anim2dHierSearchBox.Text.Trim().ToLower()
            : "";

        float treeW = this._anim2dNavTree.ActualWidth > 60.0f
            ? this._anim2dNavTree.ActualWidth
            : (this._anim2dNavTree.ScreenBoundsWidth > 60.0f ? this._anim2dNavTree.ScreenBoundsWidth : 268.0f);
        float secW = Math.Maxf(110.0f, treeW - 38.0f);
        float rowW = Math.Maxf(110.0f, treeW - 56.0f);

        int totalRowsAdded = 0;

        // ---------------------------------------------------------------------
        // Selectable Actor2D Root Node (<ActorName> [Actor2D]) -> Global Properties in Right Inspector
        // ---------------------------------------------------------------------
        int clipCount = this._a2ClipIdx != null ? this._a2ClipIdx.Length : 0;
        string groupTitle = (this._anim2dNavActorName != null && this._anim2dNavActorName.Length > 0)
            ? this._anim2dNavActorName
            : "Actor2D";
        bool rootSel = (this._anim2dCanvasKind == "actor");
        var clipsSec = new TreeViewItem();
        var secHdr = new Grid();
        secHdr.SetColumnDefinitions("Auto,*,Auto,Auto");
        secHdr.ColumnSpacing = 6.0f;
        secHdr.Height = 25.0f;
        secHdr.Width = Math.Maxf(110.0f, secW);

        Path secIc = this.MakeVectorIcon("anim_group", 13.0f, rootSel ? "Theme.TextOnAccent" : "Theme.AccentHover");
        secIc.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(secIc, 0);
        secHdr.AddChild(secIc);

        var secLbl = new TextBlock(groupTitle);
        secLbl.FontSize = 12.5f;
        secLbl.FontWeight = "SemiBold";
        secLbl.TextTrimming = TextTrimming.CharacterEllipsis;
        secLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(secLbl, rootSel ? "Theme.TextOnAccent" : "Theme.TextPrimary");
        UIElement.SetGridColumn(secLbl, 1);
        secHdr.AddChild(secLbl);

        var rootTagPill = new Border();
        rootTagPill.CornerRadius = new CornerRadius(8.0f);
        rootTagPill.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        rootTagPill.BorderThickness = new Thickness(1.0f);
        rootTagPill.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(rootTagPill, rootSel ? "Theme.AccentHover" : "Theme.BgInput");
        this.BindThemeBorder(rootTagPill, rootSel ? "Theme.TextOnAccent" : "Theme.Purple");
        var rootTag = new TextBlock("Actor2D");
        rootTag.FontSize = 9.5f;
        rootTag.FontWeight = "SemiBold";
        rootTag.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(rootTag, rootSel ? "Theme.TextOnAccent" : "Theme.Purple");
        rootTagPill.Child = rootTag;
        UIElement.SetGridColumn(rootTagPill, 2);
        secHdr.AddChild(rootTagPill);

        var secBdg = new TextBlock(EditorMath.IntToStr(clipCount));
        secBdg.FontSize = 10.5f;
        secBdg.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(secBdg, rootSel ? "Theme.TextOnAccent" : "Theme.TextMuted");
        UIElement.SetGridColumn(secBdg, 3);
        secHdr.AddChild(secBdg);

        this._a2BtnHeaderSettings = null;
        this.RefreshAnim2dHeaderIconsChrome();

        clipsSec.SetHeader(secHdr);
        clipsSec.IsSelected = rootSel;
        bool clipsCollapsed = filter.Length == 0 && this._a2CollapsedBranches.ContainsKey("clips") && this._a2CollapsedBranches["clips"];
        clipsSec.IsExpanded = !clipsCollapsed;
        clipsSec.Expanded += (object s, RoutedEventArgs e) => { self._a2CollapsedBranches["clips"] = false; };
        clipsSec.Collapsed += (object s, RoutedEventArgs e) => { self._a2CollapsedBranches["clips"] = true; };
        clipsSec.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e != null && self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                return;
            }
            self._lastInteractedPaneId = "hierarchy";
            self.DispatchCommand("anim2d_select_nav_item", self.EncodePayloadPair("extra.kind", "actor"));
        };

        int matchedClips = 0;
        for (int ci = 0; ci < clipCount; ci += 1) {
            int capClipIdx = this._a2ClipIdx[ci];
            string cname = (ci < this._a2ClipNames.Length && this._a2ClipNames[ci] != null) ? this._a2ClipNames[ci] : ("Clip_" + EditorMath.IntToStr(ci));
            int fcnt = ci < this._a2ClipFrameCnt.Length ? this._a2ClipFrameCnt[ci] : 0;
            float cfps = ci < this._a2ClipFps.Length ? this._a2ClipFps[ci] : 12.0f;
            bool csel = (this._anim2dCanvasKind == "clip") && (ci < this._a2ClipSel.Length ? this._a2ClipSel[ci] : (capClipIdx == this._mSmActiveClipIdx));
            if (filter.Length > 0 && !cname.ToLower().Contains(filter)) { continue; }

            var clipTvi = new TreeViewItem();
            var hdr = new Grid();
            hdr.SetColumnDefinitions("Auto,*,Auto,Auto");
            hdr.ColumnSpacing = 5.0f;
            hdr.Height = 24.0f;
            hdr.Width = rowW;

            Path ic = this.MakeVectorIcon("anim_clip", 12.5f, csel ? "Theme.TextOnAccent" : "Theme.AccentHover");
            ic.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(ic, 0);
            hdr.AddChild(ic);

            var lbl = new TextBlock(cname);
            lbl.FontSize = 12.5f;
            lbl.FontWeight = csel ? "SemiBold" : "Medium";
            lbl.TextTrimming = TextTrimming.CharacterEllipsis;
            lbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lbl, csel ? "Theme.TextOnAccent" : "Theme.TextPrimary");
            UIElement.SetGridColumn(lbl, 1);
            hdr.AddChild(lbl);

            string meta = EditorMath.IntToStr(fcnt) + "f";
            if (cfps > 0.5f) { meta = meta + " · " + EditorMath.IntToStr(EditorMath.RoundToInt(cfps)) + "fps"; }
            var metaLbl = new TextBlock(meta);
            metaLbl.FontSize = 10.0f;
            metaLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(metaLbl, csel ? "Theme.TextOnAccent" : "Theme.TextMuted");
            UIElement.SetGridColumn(metaLbl, 2);
            hdr.AddChild(metaLbl);

            var dupBtn = new Button();
            dupBtn.Width = 20.0f;
            dupBtn.Height = 18.0f;
            dupBtn.Padding = new Thickness(0.0f);
            dupBtn.CornerRadius = new CornerRadius(3.0f);
            this.StyleFlatButton(dupBtn);
            dupBtn.SetContent(this.MakeVectorIcon("duplicate", 11.0f, csel ? "Theme.TextOnAccent" : "Theme.TextMuted"));
            dupBtn.SetToolTip(this.BpLoc("TipDuplicateClip", "Duplicate Clip", "复制动作"));
            dupBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("anim2d_duplicate_clip", self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(capClipIdx)));
                if (e != null) { e.Handled = true; }
            };
            UIElement.SetGridColumn(dupBtn, 3);
            hdr.AddChild(dupBtn);

            clipTvi.SetHeader(hdr);
            clipTvi.IsSelected = csel;
            string capClipName = cname;
            clipTvi.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (e != null && self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                    return;
                }
                self._lastInteractedPaneId = "hierarchy";
                string enc = self.EncodePayloadPair("extra.kind", "clip")
                           + self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(capClipIdx));
                self.DispatchCommand("anim2d_select_nav_item", enc);
            };
            clipTvi.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                if (e != null && !e.Handled) {
                    self._lastInteractedPaneId = "hierarchy";
                    self.OpenAnim2dClipContextMenu(self._anim2dNavTree, capClipIdx, capClipName, e.X, e.Y);
                    e.Handled = true;
                }
            };
            clipsSec.AddItem(clipTvi);
            matchedClips += 1;
            totalRowsAdded += 1;
        }
        if (matchedClips > 0 || filter.Length == 0) {
            this._anim2dNavTree.AddItem(clipsSec);
        }

        // Flash Pure Clip Outliner: State Machine, Script & Asset Settings live in header right icons.
        if (totalRowsAdded == 0) {
            if (this._a2NavEmptyOverlay != null) {
                this._a2NavEmptyOverlay.Visibility = Visibility.Visible;
                var emptyLbl = new TextBlock(filter.Length > 0
                    ? this.BpLoc("EmptyFilterAnim2d", "No matching clips or items", "无匹配的动作或装配项")
                    : this.BpLoc("EmptyAnim2dClips", "No clips in 2D animation", "2D 动画中暂无动作"));
                emptyLbl.FontSize = 12.0f;
                this.BindThemeForeground(emptyLbl, "Theme.TextMuted");
                this._a2NavEmptyOverlay.AddChild(emptyLbl);
            }
            return;
        }
        if (this._a2NavEmptyOverlay != null) {
            this._a2NavEmptyOverlay.Visibility = Visibility.Collapsed;
        }

        this.PolishStudioTreeView(this._anim2dNavTree, 1.0f, 15.0f, 1.0f);

        if (this._renamingMotionNodeId < 0 && !this.IsTextInputFocused() &&
            (hadTreeFocus || (this._lastInteractedPaneId == "hierarchy" && InputDispatcher.FocusedElement() == null))) {
            this._anim2dNavTree.Focus();
        }
    }

    internal void OnAnim2dNavTreeMouseMove(MouseEventArgs e) {
        if (e == null || this._a2TreeDragCandId < 0) { return; }
        if (!this._a2TreeDragActive) {
            float dx = e.X - this._a2TreeDragStartX;
            float dy = e.Y - this._a2TreeDragStartY;
            if (dx * dx + dy * dy < 25.0f) { return; }
            this._a2TreeDragActive = true;
            if (this._anim2dNavTree != null) { this._anim2dNavTree.CaptureMouse(); }
        }
        int bestTarget = -1;
        UIElement hitHdr = null;
        for (int i = 0; i < this._a2TreeItemHeaders.Length && i < this._a2TreeItemIds.Length; i += 1) {
            UIElement hdr = this._a2TreeItemHeaders[i];
            int tid = this._a2TreeItemIds[i];
            if (hdr != null && this.IsPointInElement(hdr, e.X, e.Y)) {
                hitHdr = hdr;
                if (tid >= 0 && tid != this._a2TreeDragCandId && !this.IsAnim2dPartOrDescendant(this._a2TreeDragCandId, tid)) {
                    bestTarget = tid;
                }
                break;
            }
        }
        this._a2TreeDropTargetId = bestTarget;
        if (hitHdr != null) {
            this.PositionHighlightForElement(hitHdr, bestTarget >= 0);
        } else if (this._dndDropHighlight != null) {
            this._dndDropHighlight.Visibility = Visibility.Collapsed;
        }
    }

    internal void OnAnim2dNavTreeMouseUp(MouseButtonEventArgs e) {
        int dragId = this._a2TreeDragCandId;
        bool wasActive = this._a2TreeDragActive;
        int dropId = this._a2TreeDropTargetId;
        this._a2TreeDragCandId = -1;
        this._a2TreeDragActive = false;
        this._a2TreeDropTargetId = -1;
        if (this._dndDropHighlight != null) {
            this._dndDropHighlight.Visibility = Visibility.Collapsed;
        }
        if (wasActive && this._anim2dNavTree != null) {
            this._anim2dNavTree.ReleaseMouseCapture();
        }
        if (wasActive && dragId > 0 && dropId >= 0 && dragId != dropId && !this.IsAnim2dPartOrDescendant(dragId, dropId)) {
            string enc = this.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(dragId)) +
                         this.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(dropId));
            this.DispatchCommand("motion_reparent_bone", enc);
            if (e != null) { e.Handled = true; }
        }
    }

    internal void OpenAnim2dNodeContextMenu(UIElement anchor, int nodeIndex, int parentIndex, string nodeKind, float screenX, float screenY, bool atPoint) {
        var self = this;
        if (this._a2NodeContextMenu != null) {
            this._a2NodeContextMenu.IsOpen = false;
            this._a2NodeContextMenu.DisposeSubtree();
            this._a2NodeContextMenu = null;
        }
        var menu = new ContextMenu();
        this.PrepareCleanContextMenu(menu);

        string parentName = "";
        bool isVis = true;
        bool isLock = false;
        for (int i = 0; i < this._a2PartIdx.Length; i += 1) {
            if (this._a2PartIdx[i] == nodeIndex) {
                parentName = this._a2PartNames[i];
                isVis = this._a2PartVisible[i];
                if (i < this._a2PartLocked.Length) { isLock = this._a2PartLocked[i]; }
                break;
            }
        }

        MenuItem addSub = this.MakeStudioSubmenuItem("add", this.BpLoc("MenuAddChildNode", "Add Child Node", "添加子节点"), "Theme.AccentHover");
        this.PopulateAnim2dAddNodeItems(addSub, null, parentName);
        menu.AddItem(addSub);

        MenuItem instSub = this.MakeStudioSubmenuItem("chain_lock", this.BpLoc("BtnAnim2dInstantiateChild", "Instantiate Child Scene", "实例化子场景"), "Theme.Info");
        this.PopulateAnim2dInstantiateItems(instSub, null, nodeIndex);
        menu.AddItem(instSub);

        if (nodeIndex >= 0) {
            menu.AddItem(new Separator());
            MenuItem rename = this.MakeStudioMenuItem("pen", this.LocText("MenuRename", "Rename"), "F2", false, false, "Theme.TextSecondary");
            rename.Click += (object s, RoutedEventArgs e) => { self.BeginMotionNodeRename(nodeIndex); };
            menu.AddItem(rename);

            bool isMeta = (nodeKind == "AnimationPlayer" || nodeKind == "AnimationTree");
            if (!isMeta) {
                MenuItem visItem = this.MakeStudioMenuItem(isVis ? "eye" : "eye_off", this.LocText("MenuToggleVis", "Toggle Visibility"), "", false, false, isVis ? "Theme.TextSecondary" : "Theme.Warning");
                visItem.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("anim2d_toggle_part_visible", self.EncodePayloadPair("extra.partIndex", EditorMath.IntToStr(nodeIndex)));
                };
                menu.AddItem(visItem);

                MenuItem lockItem = this.MakeStudioMenuItem(isLock ? "lock" : "unlock", this.LocText("MenuToggleLock", "Toggle Lock"), "", false, false, isLock ? "Theme.Warning" : "Theme.TextSecondary");
                lockItem.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("anim2d_toggle_part_locked", self.EncodePayloadPair("extra.partIndex", EditorMath.IntToStr(nodeIndex)));
                };
                menu.AddItem(lockItem);
            }

            if (parentIndex >= 0) {
                var move = this.MakeStudioSubmenuItem("reparent", this.BpLoc("MenuMoveUnder", "Move Under", "移动到节点下"), "Theme.TextSecondary");
                for (int i = 0; i < this._a2PartIdx.Length; i += 1) {
                    int nextParent = this._a2PartIdx[i];
                    if (nextParent == parentIndex || this.IsAnim2dPartOrDescendant(nodeIndex, nextParent)) { continue; }
                    var target = this.MakeMenuAction(this._a2PartNames[i], "", "");
                    target.Click += (object s, RoutedEventArgs e) => {
                        string enc = self.EncodePayloadPair("extra.nodeIndex", EditorMath.IntToStr(nodeIndex))
                            + self.EncodePayloadPair("extra.parentNodeIndex", EditorMath.IntToStr(nextParent));
                        self.DispatchCommand("motion_reparent_bone", enc);
                    };
                    move.AddItem(target);
                }
                menu.AddItem(move);
            }

            if (this._a2NavScriptPath.Length > 0) {
                MenuItem scrItem = this.MakeStudioMenuItem("script", this.BpLoc("MenuOpenControllerScript", "Open Controller Script (.rs)", "打开控制脚本 (.rs)"), "", false, false, "Theme.AccentHover");
                scrItem.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("anim2d_open_controller_script", "");
                };
                menu.AddItem(scrItem);
            }

            menu.AddItem(new Separator());
            MenuItem delItem = this.MakeStudioMenuItem("trash", this.LocText("BtnDel", "Delete"), "Del", false, false, "Theme.Danger");
            delItem.IsEnabled = (nodeIndex > 0);
            delItem.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("anim2d_remove_part", self.EncodePayloadPair("extra.partIndex", EditorMath.IntToStr(nodeIndex)));
            };
            menu.AddItem(delItem);
        }

        this._a2NodeContextMenu = menu;
        if (atPoint) {
            menu.Open(this, screenX, screenY);
        } else {
            menu.PlacementTarget = anchor;
            menu.IsOpen = true;
        }
    }

    // -------------------------------------------------------------------------
    // Godot 4 Bottom 3-Tab Dock: SpriteFrames | AnimationPlayer | AnimationTree
    // -------------------------------------------------------------------------
    internal void SelectAnim2dBottomTab(string tabId) {
        if (tabId == "spriteframes" || tabId == "player" || tabId == "tree") {
            this._a2BottomTab = tabId;
        } else {
            this._a2BottomTab = "player";
        }
        if (this._motionAnim2dActive && this._motionStageMode == "statemachine" && this._a2BottomTab != "tree") {
            this.DispatchCommand("motion_set_edit_mode", this.EncodePayloadPair("textPayload", "animate"));
            return;
        }
        this.SyncAnim2dCenterStageAndDeck();
        this.RefreshAnim2dBottomTabsChrome();
    }

    internal Border BuildAnim2dBottomTabBar() {
        var self = this;
        var bar = new Border();
        bar.Name = "Anim2dBottomTabBar";
        bar.Height = 0.0f;
        bar.Padding = new Thickness(0.0f);
        bar.BorderThickness = new Thickness(0.0f);
        bar.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(bar, "Theme.BgHeader");
        this.BindThemeBorder(bar, "Theme.Border");
        UIElement.SetGridRow(bar, 0);

        var row = new Grid();
        row.SetColumnDefinitions("Auto,*,Auto");
        row.ColumnSpacing = 8.0f;

        var tabs = new StackPanel();
        tabs.Orientation = Orientation.Horizontal;
        tabs.Spacing = 4.0f;
        tabs.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(tabs, 0);

        this._btnA2TabSpriteFrames = new Button();
        this._btnA2TabSpriteFrames.Height = 23.0f;
        this._btnA2TabSpriteFrames.Padding = new Thickness(9.0f, 0.0f, 9.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnA2TabSpriteFrames, "sprite", "TabA2SpriteFrames", "SpriteFrames", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnA2TabSpriteFrames.Click += (object s, RoutedEventArgs e) => {
            self.SelectAnim2dBottomTab("spriteframes");
        };

        this._btnA2TabAnimPlayer = new Button();
        this._btnA2TabAnimPlayer.Height = 23.0f;
        this._btnA2TabAnimPlayer.Padding = new Thickness(9.0f, 0.0f, 9.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnA2TabAnimPlayer, "play", "TabA2AnimPlayer", "AnimationPlayer", "Theme.Success", "Theme.TextPrimary", 11.5f);
        this._btnA2TabAnimPlayer.Click += (object s, RoutedEventArgs e) => {
            self.SelectAnim2dBottomTab("player");
        };

        this._btnA2TabAnimTree = new Button();
        this._btnA2TabAnimTree.Height = 23.0f;
        this._btnA2TabAnimTree.Padding = new Thickness(9.0f, 0.0f, 9.0f, 0.0f);
        this.SetDualIconButtonContent(this._btnA2TabAnimTree, "graph", "TabA2AnimTree", "AnimationTree", "Theme.Purple", "Theme.TextSecondary", 11.5f);
        this._btnA2TabAnimTree.Click += (object s, RoutedEventArgs e) => {
            self.SelectAnim2dBottomTab("tree");
        };

        tabs.AddChild(this._btnA2TabSpriteFrames);
        tabs.AddChild(this._btnA2TabAnimPlayer);
        tabs.AddChild(this._btnA2TabAnimTree);

        this._a2BottomTabMetaText = new TextBlock("Body · 0f");
        this._a2BottomTabMetaText.FontSize = 11.0f;
        this._a2BottomTabMetaText.VerticalAlignment = VerticalAlignment.Center;
        this._a2BottomTabMetaText.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(this._a2BottomTabMetaText, "Theme.TextMuted");
        UIElement.SetGridColumn(this._a2BottomTabMetaText, 1);

        var rightBtns = new StackPanel();
        rightBtns.Orientation = Orientation.Horizontal;
        rightBtns.Spacing = 4.0f;
        rightBtns.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(rightBtns, 2);

        this._btnA2CopyTrack = new Button();
        this._btnA2CopyTrack.Height = 22.0f;
        this._btnA2CopyTrack.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnA2CopyTrack.CornerRadius = new CornerRadius(4.0f);
        this.StyleFlatButton(this._btnA2CopyTrack);
        this.SetIconChipContent(this._btnA2CopyTrack, "copy", this.BpLoc("BtnCopyTrack", "Copy Track", "复制轨道"), "Theme.TextSecondary", "Theme.TextPrimary", 11.0f);
        this._btnA2CopyTrack.SetToolTip(this.BpLoc("TipCopyTrack", "Copy Selected Track (Visual / Mount / Audio / Window) for Cross-Clip Paste", "复制当前选中的轨道以便跨动画粘贴"));
        this._btnA2CopyTrack.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_copy_track", "");
        };

        this._btnA2QuickPasteTrack = new Button();
        this._btnA2QuickPasteTrack.Height = 22.0f;
        this._btnA2QuickPasteTrack.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnA2QuickPasteTrack.CornerRadius = new CornerRadius(4.0f);
        this.StyleFlatButton(this._btnA2QuickPasteTrack);
        this.SetIconChipContent(this._btnA2QuickPasteTrack, "paste", this.BpLoc("BtnPasteTrackShort", "Paste", "粘贴"), "Theme.TextMuted", "Theme.TextSecondary", 11.0f);
        this._btnA2QuickPasteTrack.SetToolTip(this.BpLoc("TipPasteTrack", "Paste Copied Track into Current Animation", "粘贴已复制的轨道到当前动画"));
        this._btnA2QuickPasteTrack.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_paste_track", "");
        };

        this._btnA2AddKey = new Button();
        this._btnA2AddKey.Height = 22.0f;
        this._btnA2AddKey.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnA2AddKey.CornerRadius = new CornerRadius(4.0f);
        this.StyleFlatButton(this._btnA2AddKey);
        this.SetIconChipContent(this._btnA2AddKey, "add", this.BpLoc("BtnAddKeyShort", "Key", "关键帧"), "Theme.AccentHover", "Theme.TextPrimary", 11.0f);
        this._btnA2AddKey.SetToolTip(this.BpLoc("TipAddTrackKey", "Add Keyframe on Selected Track at Playhead", "在当前播放头位置添加轨道关键帧"));
        this._btnA2AddKey.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("extra.interp", EditorMath.IntToStr(self._a2DefaultKfInterp));
            self.DispatchCommand("anim2d_add_track_keyframe", enc);
        };

        this._btnA2AddTrack = this.MakeIconDropdownButton("add", this.BpLoc("BtnAddTrackMenu", "Track", "添加轨道"),
            this.BpLoc("TipAddTrackMenu", "Add Timeline Track (Choose Type)", "添加时间线轨道（选择类型）"), "Theme.BgInput", "Theme.AccentHover", "Theme.TextPrimary");
        this._btnA2AddTrack.Height = 22.0f;
        this._btnA2AddTrack.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnA2AddTrack.Visibility = Visibility.Collapsed;
        this._btnA2AddTrack.Click += (object s, RoutedEventArgs e) => {
            self.OpenAnim2dAddTrackMenu(self._btnA2AddTrack);
        };

        this._btnA2PinDock = this.MakeTinyButton("Pin", "Pin / Lock Bottom Dock to Current Node", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnA2PinDock.Height = 22.0f;
        this._btnA2PinDock.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
        this._btnA2PinDock.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("scene_pin_anim_dock", self.EncodePayloadPair("extra.pinned", self._sceneAnimPinned ? "0" : "1"));
            self.RefreshAnim2dBottomTabsChrome();
        };

        this._btnA2TabFullscreenTree = this.MakeTinyButton("↗ Expand Tree", "Expand AnimationTree to Full Viewport", "Theme.BgInput", "Theme.AccentHover", "");
        this._btnA2TabFullscreenTree.Height = 22.0f;
        this._btnA2TabFullscreenTree.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        this._btnA2TabFullscreenTree.Visibility = Visibility.Collapsed;
        this._btnA2TabFullscreenTree.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "statemachine"));
        };

        rightBtns.AddChild(this._btnA2CopyTrack);
        rightBtns.AddChild(this._btnA2QuickPasteTrack);
        rightBtns.AddChild(this._btnA2AddKey);
        rightBtns.AddChild(this._btnA2AddTrack);
        rightBtns.AddChild(this._btnA2PinDock);
        rightBtns.AddChild(this._btnA2TabFullscreenTree);

        row.AddChild(tabs);
        row.AddChild(this._a2BottomTabMetaText);
        row.AddChild(rightBtns);
        bar.Child = row;
        this._anim2dBottomTabBar = bar;
        return bar;
    }

    internal void OpenAnim2dAddTrackMenu(UIElement anchor) {
        var self = this;
        if (this._a2AddTrackMenu != null && this._a2AddTrackMenu.IsOpen &&
            this.IsSameElement(this._a2AddTrackMenu.PlacementTarget, anchor)) {
            this._a2AddTrackMenu.IsOpen = false;
            return;
        }
        if (this._a2AddTrackMenu != null) {
            this._a2AddTrackMenu.IsOpen = false;
            this._a2AddTrackMenu.DisposeSubtree();
            this._a2AddTrackMenu = null;
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        MenuItem miVis = this.MakeStudioMenuItem("anim_sprite", this.BpLoc("MenuAddVisualTrack", "Visual Track", "视觉轨道 (Visual)"), "", false, false, "Theme.Purple");
        miVis.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_add_visual_track", "");
        };
        cm.AddItem(miVis);

        cm.AddItem(new Separator());
        MenuItem miHit = this.MakeStudioMenuItem("collider_2d", this.BpLoc("MenuAddHitboxTrack", "Hitbox Track", "攻击框轨道 (Hitbox)"), "", false, false, "Theme.Danger");
        miHit.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.kind", "0")
                       + self.EncodePayloadPair("extra.start", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("extra.end", self.FloatToStr(self._animCurTime + 0.12f));
            self.DispatchCommand("anim2d_add_mount", enc);
        };
        cm.AddItem(miHit);

        MenuItem miHurt = this.MakeStudioMenuItem("collider_2d", this.BpLoc("MenuAddHurtboxTrack", "Hurtbox Track", "受击框轨道 (Hurtbox)"), "", false, false, "Theme.Success");
        miHurt.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.kind", "1")
                       + self.EncodePayloadPair("extra.start", "0")
                       + self.EncodePayloadPair("extra.end", "-1");
            self.DispatchCommand("anim2d_add_mount", enc);
        };
        cm.AddItem(miHurt);

        MenuItem miTrig = this.MakeStudioMenuItem("diamond_hollow", this.BpLoc("MenuAddTriggerTrack", "Trigger Track", "触发区轨道 (Trigger)"), "", false, false, "Theme.Warning");
        miTrig.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.kind", "2")
                       + self.EncodePayloadPair("extra.start", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("extra.end", self.FloatToStr(self._animCurTime + 0.12f));
            self.DispatchCommand("anim2d_add_mount", enc);
        };
        cm.AddItem(miTrig);

        MenuItem miAnc = this.MakeStudioMenuItem("pivot", this.BpLoc("MenuAddAnchorTrack", "Anchor Point Track", "挂点轨道 (Anchor)"), "", false, false, "Theme.Info");
        miAnc.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.kind", "3")
                       + self.EncodePayloadPair("extra.start", "0")
                       + self.EncodePayloadPair("extra.end", "-1");
            self.DispatchCommand("anim2d_add_mount", enc);
        };
        cm.AddItem(miAnc);

        cm.AddItem(new Separator());
        MenuItem miAud = this.MakeStudioMenuItem("audio", this.BpLoc("MenuAddAudioTrack", "Audio Track", "音频轨道 (Audio)"), "", false, false, "Theme.Info");
        miAud.Click += (object s, RoutedEventArgs e) => {
            string nm = "Audio_" + EditorMath.IntToStr(self._a2SaIdx.Length + 1);
            string enc = self.EncodePayloadPair("extra.kind", "0")
                       + self.EncodePayloadPair("textPayload", nm)
                       + self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("extra.duration", "0.25")
                       + self.EncodePayloadPair("extra.target", "audio/sfx.wav");
            self.DispatchCommand("anim2d_add_script_action", enc);
        };
        cm.AddItem(miAud);

        MenuItem miEv = this.MakeStudioMenuItem("event_flag", this.BpLoc("MenuAddEventTrack", "Event Track", "事件轨道 (Event)"), "", false, false, "Theme.Warning");
        miEv.Click += (object s, RoutedEventArgs e) => {
            string nm = "Event_" + EditorMath.IntToStr(self._aEvTimes.Length + 1);
            string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("textPayload", nm);
            self.DispatchCommand("motion_add_event", enc);
        };
        cm.AddItem(miEv);

        MenuItem miWin = this.MakeStudioMenuItem("step", this.BpLoc("MenuAddWindowTrack", "Combat Window (Cancel/Invuln)", "战斗窗口轨道 (Cancel/Invuln)"), "", false, false, "Theme.Success");
        miWin.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.kind", "0")
                       + self.EncodePayloadPair("textPayload", "Cancel")
                       + self.EncodePayloadPair("extra.start", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("extra.end", self.FloatToStr(self._animCurTime + 0.16f));
            self.DispatchCommand("anim2d_add_window", enc);
        };
        cm.AddItem(miWin);

        this._a2AddTrackMenu = cm;
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    internal void RefreshAnim2dBottomTabsChrome() {
        bool isA2 = (this._activeStageDocKind == "motion") && this._motionAnim2dActive;
        bool isSmStage = isA2 && (this._motionStageMode == "statemachine" || this._anim2dCanvasKind == "tree" || this._anim2dCanvasKind == "blendspace2d");
        if (this._anim2dBottomTabBar != null) {
            this._anim2dBottomTabBar.Visibility = (isA2 && !isSmStage) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnA2AddTrack != null) {
            this._btnA2AddTrack.Visibility = (isA2 && !isSmStage) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnA2TabSpriteFrames != null) { this._btnA2TabSpriteFrames.Visibility = Visibility.Collapsed; }
        if (this._btnA2TabAnimPlayer != null) { this._btnA2TabAnimPlayer.Visibility = Visibility.Collapsed; }
        if (this._btnA2TabAnimTree != null) { this._btnA2TabAnimTree.Visibility = Visibility.Collapsed; }
        if (this._btnA2PinDock != null) { this._btnA2PinDock.Visibility = Visibility.Collapsed; }
        this.RefreshAnimTimelineChrome();
    }

    internal ScrollViewer BuildSceneAnimNodePanel() {
        var scroll = new ScrollViewer();
        scroll.Name = "SceneAnimNodePanel";
        scroll.Visibility = Visibility.Collapsed;
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(scroll, 1);
        var rows = new StackPanel();
        rows.Margin = new Thickness(10.0f);
        rows.Spacing = 5.0f;
        scroll.Content = rows;
        this._sceneAnimNodeRows = rows;
        this._sceneAnimNodePanel = scroll;
        return scroll;
    }

    internal void RebuildSceneAnimNodePanel() {
        if (this._sceneAnimNodeRows == null) { return; }
        bool player = this._a2BottomTab == "player";
        bool bound = player ? this._sceneAnimHasPlayer : this._sceneAnimHasTree;
        string spec = player ? this._sceneAnimApSpec : this._sceneAnimAtSpec;
        string key = this._a2BottomTab + "|" + EditorMath.IntToStr(this._sceneAnimEntityId) + (bound ? "|1|" : "|0|") + spec;
        if (this._sceneAnimRenderedPanelKey == key) { return; }
        this._sceneAnimRenderedPanelKey = key;
        this.ClearPanelChildrenSafely(this._sceneAnimNodeRows);
        if (!bound) {
            this.AddSceneAnimNodeRow(player ? "Select an AnimationPlayer node" : "Select an AnimationTree node", false);
            return;
        }
        var self = this;
        var name = new TextBox();
        this.StyleStudioTextBox(name);
        name.PlaceholderText = player ? "Clip name" : "State name";
        name.MinWidth = 140.0f;
        var add = this.MakeTinyButton(player ? "+ Clip" : "+ State", "Add to selected node", "Theme.AccentSubtle", "Theme.AccentHover", "");
        add.Click += (object s, RoutedEventArgs e) => {
            string value = name.Text == null ? "" : name.Text.Trim();
            if (value.Length > 0) {
                self.DispatchCommand(player ? "scene_anim_player_add_clip" : "scene_anim_tree_add_state", self.EncodePayloadPair("textPayload", value));
            }
        };
        var form = new StackPanel();
        form.Orientation = Orientation.Horizontal;
        form.Spacing = 6.0f;
        form.AddChild(name);
        form.AddChild(add);
        this._sceneAnimNodeRows.AddChild(form);

        string[] records = spec.Split(";");
        for (int i = 0; i < records.Length; i += 1) {
            string row = records[i];
            if (row.StartsWith("clip:")) {
                string[] clip = row.Substring(5).Split("|");
                string duration = clip.Length > 1 ? " · " + clip[1] + "s" : "";
                this.AddSceneAnimNodeRow(clip[0] + duration, true);
            } else if (row.StartsWith("trk:")) {
                string[] track = row.Substring(4).Split("|");
                string keys = track.Length > 1 ? "    " + track[1] : "";
                this.AddSceneAnimNodeRow("    " + track[0] + keys, false);
            } else if (row.StartsWith("state:")) {
                string[] state = row.Substring(6).Split("|");
                string clip = state.Length > 2 ? " · " + state[2] : "";
                this.AddSceneAnimNodeRow(state[0] + clip, true);
            } else if (row.StartsWith("trans:")) {
                string[] transition = row.Substring(6).Split("|");
                if (transition.Length >= 2) {
                    string condition = transition.Length > 2 ? " · " + transition[2] : "";
                    this.AddSceneAnimNodeRow("    " + transition[0] + " → " + transition[1] + condition, false);
                }
            }
        }
    }

    internal void AddSceneAnimNodeRow(string content, bool title) {
        var label = new TextBlock(content);
        label.FontSize = 11.5f;
        label.FontWeight = title ? "SemiBold" : "Normal";
        this.BindThemeForeground(label, title ? "Theme.TextPrimary" : "Theme.TextSecondary");
        this._sceneAnimNodeRows.AddChild(label);
    }

    // --- Tab 1: SpriteFrames Panel ---
    internal Grid BuildAnim2dSpriteFramesTab() {
        var self = this;
        var root = new Grid();
        root.Name = "Anim2dSpriteFramesPanel";
        root.SetColumnDefinitions("204,4,*");
        root.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(root, 1);

        var leftPane = new Border();
        leftPane.BorderThickness = new Thickness(0.0f, 0.0f, 1.0f, 0.0f);
        this.BindThemeBackground(leftPane, "Theme.BgPanel");
        this.BindThemeBorder(leftPane, "Theme.Border");
        UIElement.SetGridColumn(leftPane, 0);

        var lGrid = new Grid();
        lGrid.SetRowDefinitions("28,*");
        var lHdr = new Border();
        lHdr.Padding = new Thickness(8.0f, 3.0f, 6.0f, 3.0f);
        lHdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(lHdr, "Theme.BgSurface");
        this.BindThemeBorder(lHdr, "Theme.Border");
        UIElement.SetGridRow(lHdr, 0);

        var lHdrRow = new Grid();
        lHdrRow.SetColumnDefinitions("*,Auto");
        this._a2SfPartLabel = new TextBlock("Body · Sequences");
        this._a2SfPartLabel.FontSize = 11.0f;
        this._a2SfPartLabel.FontWeight = "SemiBold";
        this._a2SfPartLabel.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._a2SfPartLabel, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._a2SfPartLabel, 0);

        var addSeqBtn = this.MakeTinyButton("+ Seq", "Add New Animation Sequence", "Theme.BgInput", "Theme.AccentHover", "motion_add_clip");
        addSeqBtn.Height = 20.0f;
        UIElement.SetGridColumn(addSeqBtn, 1);
        lHdrRow.AddChild(this._a2SfPartLabel);
        lHdrRow.AddChild(addSeqBtn);
        lHdr.Child = lHdrRow;

        var lScroll = new ScrollViewer();
        lScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        lScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(lScroll, 1);
        this._a2SfSeqList = new StackPanel();
        this._a2SfSeqList.Orientation = Orientation.Vertical;
        this._a2SfSeqList.Spacing = 3.0f;
        this._a2SfSeqList.Margin = new Thickness(6.0f);
        lScroll.Content = this._a2SfSeqList;

        lGrid.AddChild(lHdr);
        lGrid.AddChild(lScroll);
        leftPane.Child = lGrid;

        var sp = new Border();
        this.BindThemeBackground(sp, "Theme.Border");
        UIElement.SetGridColumn(sp, 1);

        var rightPane = new Grid();
        rightPane.SetRowDefinitions("30,*");
        UIElement.SetGridColumn(rightPane, 2);

        var rHdr = new Border();
        rHdr.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        rHdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(rHdr, "Theme.BgSurface");
        this.BindThemeBorder(rHdr, "Theme.Border");
        UIElement.SetGridRow(rHdr, 0);

        var rHdrRow = new Grid();
        rHdrRow.SetColumnDefinitions("*,Auto");
        this._a2SfDirBadge = new TextBlock("Frames · Dir 16 (S)");
        this._a2SfDirBadge.FontSize = 11.0f;
        this._a2SfDirBadge.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._a2SfDirBadge, "Theme.TextSecondary");
        UIElement.SetGridColumn(this._a2SfDirBadge, 0);

        var rBtns = new StackPanel();
        rBtns.Orientation = Orientation.Horizontal;
        rBtns.Spacing = 4.0f;
        var toAtlasBtn = this.MakeTinyButton("+ From Inspector Atlas ↓", "Open Atlas Slicer at bottom of Inspector", "Theme.AccentSubtle", "Theme.AccentHover", "");
        toAtlasBtn.Height = 22.0f;
        toAtlasBtn.Click += (object s, RoutedEventArgs e) => {
            self.HostSetAnim2dInspectorSlicesVisible(true);
        };
        var toPlayerBtn = this.MakeTinyButton("Open in Timeline", "Switch to AnimationPlayer Timeline", "Theme.BgInput", "Theme.TextSecondary", "");
        toPlayerBtn.Height = 22.0f;
        toPlayerBtn.Click += (object s, RoutedEventArgs e) => {
            self.SelectAnim2dBottomTab("player");
        };
        rBtns.AddChild(toAtlasBtn);
        rBtns.AddChild(toPlayerBtn);
        UIElement.SetGridColumn(rBtns, 1);
        rHdrRow.AddChild(this._a2SfDirBadge);
        rHdrRow.AddChild(rBtns);
        rHdr.Child = rHdrRow;

        var rScroll = new ScrollViewer();
        rScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        rScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(rScroll, 1);

        this._a2SfGridCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnim2dSfGrid(dc);
        });
        this._a2SfGridCanvas.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._a2SfGridCanvas.Height = 140.0f;
        this._a2SfGridCanvas.FlowDirection = "LeftToRight";
        this._a2SfGridCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnAnim2dSfGridClick(e);
        };
        this._a2SfGridCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnAnim2dSfGridMove(e);
        };
        this._a2SfGridCanvas.MouseLeave += (object s, MouseEventArgs e) => {
            if (self._a2SfHoverIdx != -1) {
                self._a2SfHoverIdx = -1;
                if (self._a2SfGridCanvas != null) { self._a2SfGridCanvas.InvalidateDraw(); }
            }
        };
        rScroll.Content = this._a2SfGridCanvas;

        rightPane.AddChild(rHdr);
        rightPane.AddChild(rScroll);

        root.AddChild(leftPane);
        root.AddChild(sp);
        root.AddChild(rightPane);
        this._anim2dSpriteFramesPanel = root;
        return root;
    }

    internal void RebuildAnim2dSpriteFramesUi() {
        var self = this;
        if (this._a2SfPartLabel != null) {
            string pLabel = (this._activeStageDocKind == "scene" && this._sceneAnimEntityId > 0)
                ? this._sceneAnimNodeName
                : ((this._a2SelectedPartKey != null && this._a2SelectedPartKey.Length > 0) ? this._a2SelectedPartKey : "Body / Hull");
            this._a2SfPartLabel.Text = pLabel + " · SpriteFrames";
        }
        if (this._activeStageDocKind == "scene" && this._sceneAnimEntityId > 0 && this._a2SfSeqList != null) {
            this.ClearPanelChildrenSafely(this._a2SfSeqList);
            this._sceneAnimFrames = new string[0];
            if (this._sceneAnimSfSpec != null && this._sceneAnimSfSpec.Length > 0) {
                string[] blocks = this._sceneAnimSfSpec.Split(";;");
                for (int bi = 0; bi < blocks.Length; bi += 1) {
                    string blk = blocks[bi];
                    if (blk == null || !blk.StartsWith("seq:")) { continue; }
                    string[] parts = blk.Split(";");
                    string hdr = parts[0].Substring(4);
                    string[] htok = hdr.Split("|");
                    string sname = htok.Length > 0 ? htok[0] : "default";
                    bool cSel = (sname == this._sceneAnimCurAnim);
                    int fcnt = 0;
                    for (int fi = 1; fi < parts.Length; fi += 1) {
                        if (!parts[fi].StartsWith("f:")) { continue; }
                        fcnt += 1;
                        if (cSel) {
                            string[] frameFields = parts[fi].Substring(2).Split("|");
                            this._sceneAnimFrames.Push(frameFields[0]);
                        }
                    }
                    var sb = new Button();
                    sb.Height = 24.0f;
                    sb.HorizontalAlignment = HorizontalAlignment.Stretch;
                    sb.HorizontalContentAlignment = HorizontalAlignment.Left;
                    sb.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
                    sb.FontSize = 11.0f;
                    string fps = htok.Length > 1 ? htok[1] : "12";
                    string loop = htok.Length > 2 && htok[2] == "0" ? "Once" : (htok.Length > 2 && htok[2] == "2" ? "Ping-pong" : "Loop");
                    sb.SetContent((cSel ? "● " : "  ") + sname + " · " + EditorMath.IntToStr(fcnt) + "f · " + fps + " FPS · " + loop);
                    this.StyleActionToggleButton(sb, cSel);
                    string capSeq = sname;
                    sb.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("scene_anim_sprite_select_seq", self.EncodePayloadPair("textPayload", capSeq));
                    };
                    this._a2SfSeqList.AddChild(sb);
                }
            }
            var addSeqBtn = this.MakeTinyButton("+ New Animation", "Add SpriteFrames Animation", "Theme.AccentSubtle", "Theme.AccentHover", "");
            addSeqBtn.Height = 22.0f;
            addSeqBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("scene_anim_sprite_add_seq", "");
            };
            this._a2SfSeqList.AddChild(addSeqBtn);
            if (this._a2SfDirBadge != null) {
                this._a2SfDirBadge.Text = (this._sceneAnimCurAnim.Length > 0 ? this._sceneAnimCurAnim : "default") + " · Inspector Atlas Slicer";
            }
            this.ResizeAnim2dSpriteFrameGrid(this._sceneAnimFrames.Length);
            return;
        }
        if (this._a2SfDirBadge != null) {
            string cname = this.FormatClipDisplayLabel(this._mSmActiveClipIdx, "Clip");
            this._a2SfDirBadge.Text = cname + "  ·  " + EditorMath.IntToStr(this._a2FrameSliceNames.Length)
                + " frames  ·  Dir " + EditorMath.IntToStr(this._motionAnim2dDir32);
        }
        if (this._a2SfSeqList != null) {
            this.ClearPanelChildrenSafely(this._a2SfSeqList);
            for (int ci = 0; ci < this._a2ClipIdx.Length; ci += 1) {
                int capCi = this._a2ClipIdx[ci];
                string cname = this._a2ClipNames[ci];
                int fcnt = this._a2ClipFrameCnt[ci];
                int fpsInt = EditorMath.RoundToInt(this._a2ClipFps[ci]);
                bool cSel = (capCi == this._mSmActiveClipIdx);
                var b = new Button();
                b.Height = 24.0f;
                b.HorizontalAlignment = HorizontalAlignment.Stretch;
                b.HorizontalContentAlignment = HorizontalAlignment.Left;
                b.Padding = new Thickness(7.0f, 0.0f, 7.0f, 0.0f);
                b.FontSize = 11.0f;
                b.SetContent((cSel ? "● " : "  ") + cname + " (" + EditorMath.IntToStr(fcnt) + "f · " + EditorMath.IntToStr(fpsInt) + "fps)");
                this.StyleActionToggleButton(b, cSel);
                b.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(capCi))
                               + self.EncodePayloadPair("floatVal", self.FloatToStr((float)capCi));
                    self.DispatchCommand("motion_select_clip", enc);
                };
                this._a2SfSeqList.AddChild(b);
            }
        }
        this.ResizeAnim2dSpriteFrameGrid(this._a2FrameSliceNames.Length);
    }

    internal void ResizeAnim2dSpriteFrameGrid(int frameCount) {
        if (this._a2SfGridCanvas != null) {
            float cw = this._a2SfGridCanvas.ActualWidth > 100.0f ? this._a2SfGridCanvas.ActualWidth : 640.0f;
            int cols = EditorMath.Maxi(3, (int)((cw - 12.0f) / 96.0f));
            int totalCards = frameCount + 1;
            int rows = EditorMath.Maxi(1, (totalCards + cols - 1) / cols);
            this._a2SfGridCanvas.Height = Math.Maxf(116.0f, 8.0f + (float)rows * 102.0f);
            this._a2SfGridCanvas.InvalidateDraw();
        }
    }

    internal int HitTestAnim2dSfCell(float lx, float ly) {
        if (lx < 6.0f || ly < 6.0f || this._a2SfGridCanvas == null) { return -1; }
        float cw = this._a2SfGridCanvas.ActualWidth > 100.0f ? this._a2SfGridCanvas.ActualWidth : 640.0f;
        int cols = EditorMath.Maxi(3, (int)((cw - 12.0f) / 96.0f));
        float cellW = Math.Maxf(84.0f, (cw - 12.0f) / (float)cols);
        float cellH = 102.0f;
        int col = (int)((lx - 6.0f) / cellW);
        int row = (int)((ly - 6.0f) / cellH);
        if (col < 0 || col >= cols || row < 0) { return -1; }
        int idx = row * cols + col;
        int frameCount = this._activeStageDocKind == "scene" ? this._sceneAnimFrames.Length : this._a2FrameSliceNames.Length;
        if (idx < 0 || idx > frameCount) { return -1; }
        return idx; // == Length means "+ Add Frame" card
    }

    internal void OnAnim2dSfGridMove(MouseEventArgs e) {
        if (e == null || this._a2SfGridCanvas == null) { return; }
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._a2SfGridCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._a2SfGridCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._a2SfGridCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        int hit = this.HitTestAnim2dSfCell(lx, ly);
        if (hit != this._a2SfHoverIdx) {
            this._a2SfHoverIdx = hit;
            this._a2SfGridCanvas.InvalidateDraw();
        }
    }

    internal void OnAnim2dSfGridClick(MouseButtonEventArgs e) {
        if (e == null || this._a2SfGridCanvas == null) { return; }
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._a2SfGridCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._a2SfGridCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._a2SfGridCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        int idx = this.HitTestAnim2dSfCell(lx, ly);
        if (idx < 0) { return; }
        bool scene = this._activeStageDocKind == "scene";
        int frameCount = scene ? this._sceneAnimFrames.Length : this._a2FrameSliceNames.Length;
        if (idx == frameCount) {
            this.HostSetAnim2dInspectorSlicesVisible(true);
            this._anim2dSlicesDrawerExpanded = true;
            this.ApplyInspectorMotionRowDefinitions();
            this.RefreshAnim2dDrawerChrome();
            e.Handled = true;
            return;
        }
        if (scene) {
            this.DispatchCommand("scene_anim_sprite_select_frame", this.EncodePayloadPair("extra.index", EditorMath.IntToStr(idx)));
            e.Handled = true;
            return;
        }
        for (int si = 0; si < this._a2FrameSelected.Length; si += 1) {
            this._a2FrameSelected[si] = (si == idx);
        }
        this.DispatchCommand("seq_select_keys", this.EncodePayloadPair("extra.keys", "0:" + EditorMath.IntToStr(idx)));
        if (idx < this._a2FrameStartSec.Length) {
            float scrubT = this._a2FrameStartSec[idx] + 0.0005f;
            this._animCurTime = scrubT;
            this.DispatchCommand("motion_scrub", this.EncodePayloadPair("extra.timeSec", this.FloatToStr(scrubT)));
        }
        this._a2SfGridCanvas.InvalidateDraw();
        e.Handled = true;
    }

    internal void RenderAnim2dSfGrid(DrawingContext dc) {
        if (dc == null || this._a2SfGridCanvas == null) { return; }
        float cw = this._a2SfGridCanvas.ActualWidth > 80.0f ? this._a2SfGridCanvas.ActualWidth : 640.0f;
        float ch = this._a2SfGridCanvas.ActualHeight > 60.0f ? this._a2SfGridCanvas.ActualHeight : 140.0f;
        uint bg = this.ThemeRgba("Theme.BgDeep", 255u);
        uint cardBg = this.ThemeRgba("Theme.BgPanel", 255u);
        uint selBg = this.ThemeRgba("Theme.BgSelected", 230u);
        uint borderCol = this.ThemeRgba("Theme.Border", 180u);
        uint accCol = this.ThemeRgba("Theme.Accent", 255u);
        uint txtPri = this.ThemeRgba("Theme.TextPrimary", 255u);
        uint txtSec = this.ThemeRgba("Theme.TextSecondary", 255u);
        uint txtMut = this.ThemeRgba("Theme.TextMuted", 255u);

        dc.FillRect(0.0f, 0.0f, cw, ch, bg);
        int cols = EditorMath.Maxi(3, (int)((cw - 12.0f) / 96.0f));
        float cellW = Math.Maxf(84.0f, (cw - 12.0f) / (float)cols);
        float cellH = 102.0f;
        bool scene = this._activeStageDocKind == "scene";
        int n = scene ? this._sceneAnimFrames.Length : this._a2FrameSliceNames.Length;

        for (int fi = 0; fi <= n; fi += 1) {
            int col = fi % cols;
            int row = fi / cols;
            float x = 6.0f + (float)col * cellW;
            float y = 6.0f + (float)row * cellH;
            float cardW = cellW - 6.0f;
            float cardH = cellH - 6.0f;
            bool isHov = fi == this._a2SfHoverIdx || fi == this._a2AtlasFrameDropPreview;

            if (fi == n) {
                dc.FillRect(x, y, cardW, cardH, isHov ? selBg : cardBg);
                dc.StrokeRect(x + 0.5f, y + 0.5f, cardW - 1.0f, cardH - 1.0f, isHov ? accCol : borderCol, 1.2f);
                dc.DrawText("+", x, y + 14.0f, cardW, 38.0f, "", 22.0f, accCol, HorizontalAlignment.Center, VerticalAlignment.Center);
                dc.DrawText("Add Slice", x + 4.0f, y + 54.0f, cardW - 8.0f, 22.0f, "", 10.0f, txtMut, HorizontalAlignment.Center, VerticalAlignment.Center);
                continue;
            }

            bool isSel = scene ? fi == this._sceneAnimFrame : (fi < this._a2FrameSelected.Length) && this._a2FrameSelected[fi];
            dc.FillRect(x, y, cardW, cardH, isSel ? selBg : cardBg);
            dc.StrokeRect(x + 0.5f, y + 0.5f, cardW - 1.0f, cardH - 1.0f, (isSel || isHov) ? accCol : borderCol, isSel ? 1.8f : 1.0f);

            dc.DrawText("#" + EditorMath.IntToStr(fi), x + 5.0f, y + 2.0f, 28.0f, 14.0f, "", 9.5f, isSel ? txtPri : txtSec, HorizontalAlignment.Left, VerticalAlignment.Center);
            if (!scene && fi < this._a2FrameDurSec.Length) {
                string msStr = EditorMath.IntToStr(EditorMath.RoundToInt(this._a2FrameDurSec[fi] * 1000.0f)) + "ms";
                dc.DrawText(msStr, x + cardW - 42.0f, y + 2.0f, 37.0f, 14.0f, "", 9.0f, txtMut, HorizontalAlignment.Right, VerticalAlignment.Center);
            }

            string frameName = scene ? this._sceneAnimFrames[fi] : this._a2FrameSliceNames[fi];
            int sliceIndex = -1;
            if (scene) {
                for (int si = 0; si < this._sceneAnimSliceNames.Length; si += 1) {
                    if (this._sceneAnimSliceNames[si] == frameName) { sliceIndex = si; break; }
                }
            }
            string fUri = scene ? (sliceIndex >= 0 ? "scene_atlas://" + this._sceneAnimAtlasPath : "")
                : ((fi < this._a2FrameUris.Length && this._a2FrameUris[fi].Length > 0) ? this._a2FrameUris[fi] : this._a2AtlasUri);
            if (fUri.Length > 0) {
                float u0 = scene ? this._sceneAnimSliceU0[sliceIndex] : this._a2FrameU0[fi];
                float v0 = scene ? this._sceneAnimSliceV0[sliceIndex] : this._a2FrameV0[fi];
                float u1 = scene ? this._sceneAnimSliceU1[sliceIndex] : this._a2FrameU1[fi];
                float v1 = scene ? this._sceneAnimSliceV1[sliceIndex] : this._a2FrameV1[fi];
                float du = Math.Maxf(0.0001f, u1 - u0);
                float dv = Math.Maxf(0.0001f, v1 - v0);
                float aspect = du / dv;
                int textureWidth = scene ? this._sceneAnimAtlasWidth : this._a2AtlasW;
                int textureHeight = scene ? this._sceneAnimAtlasHeight : this._a2AtlasH;
                if (textureWidth > 0 && textureHeight > 0) {
                    aspect = (du * (float)textureWidth) / Math.Maxf(1.0f, dv * (float)textureHeight);
                }
                float boxW = cardW - 10.0f;
                float boxH = cardH - 34.0f;
                float dw = boxW;
                float dh = dw / Math.Maxf(0.1f, aspect);
                if (dh > boxH) {
                    dh = boxH;
                    dw = dh * Math.Maxf(0.1f, aspect);
                }
                float fx = x + 5.0f + (boxW - dw) * 0.5f;
                float fy = y + 16.0f + (boxH - dh) * 0.5f;
                float atlasDrawW = dw / du;
                float atlasDrawH = dh / dv;
                dc.PushClip(fx, fy, dw, dh);
                dc.DrawImage(fUri, fx - u0 * atlasDrawW, fy - v0 * atlasDrawH, atlasDrawW, atlasDrawH, 4294967295u);
                dc.PopClip();
            }

            dc.PushClip(x + 3.0f, y + cardH - 16.0f, cardW - 6.0f, 14.0f);
            dc.DrawText(frameName, x + 3.0f, y + cardH - 16.0f, cardW - 6.0f, 14.0f, "", 9.0f, txtSec, HorizontalAlignment.Center, VerticalAlignment.Center);
            dc.PopClip();
        }
    }

    // --- Tab 3: Docked AnimationTree Panel (Layers + Part Mask + Quick Expand) ---
    internal Grid BuildAnim2dTreeDockTab() {
        var self = this;
        var root = new Grid();
        root.Name = "Anim2dTreeDockPanel";
        root.SetRowDefinitions("32,*");
        root.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(root, 1);

        var hdr = new Border();
        hdr.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        hdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(hdr, "Theme.BgSurface");
        this.BindThemeBorder(hdr, "Theme.Border");
        UIElement.SetGridRow(hdr, 0);

        var hRow = new Grid();
        hRow.SetColumnDefinitions("*,Auto");
        var hTitle = new TextBlock(this.BpLoc("HdrDockedAnimTree", "AnimationTree · Layers (Part Mask) & State Overview", "AnimationTree · 图层部件遮罩与状态概览"));
        hTitle.FontSize = 11.5f;
        hTitle.FontWeight = "SemiBold";
        hTitle.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(hTitle, "Theme.TextPrimary");
        UIElement.SetGridColumn(hTitle, 0);

        var expandBtn = this.MakeTinyButton("↗ Expand Fullscreen Canvas", "Open Full-Stage StateMachine & BlendSpace2D Graph", "Theme.Accent", "Theme.TextOnAccent", "");
        expandBtn.Height = 22.0f;
        expandBtn.Padding = new Thickness(9.0f, 0.0f, 9.0f, 0.0f);
        expandBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "statemachine"));
        };
        UIElement.SetGridColumn(expandBtn, 1);
        hRow.AddChild(hTitle);
        hRow.AddChild(expandBtn);
        hdr.Child = hRow;

        var body = new Grid();
        body.SetColumnDefinitions("*,4,300");
        UIElement.SetGridRow(body, 1);

        var leftScroll = new ScrollViewer();
        leftScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        leftScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridColumn(leftScroll, 0);

        var leftCol = new StackPanel();
        leftCol.Orientation = Orientation.Vertical;
        leftCol.Spacing = 8.0f;
        leftCol.Margin = new Thickness(8.0f);

        this._a2DockLayersList = new StackPanel();
        this._a2DockLayersList.Orientation = Orientation.Vertical;
        this._a2DockLayersList.Spacing = 5.0f;
        this._a2DockStatesWrap = new StackPanel();
        this._a2DockStatesWrap.Orientation = Orientation.Horizontal;
        this._a2DockStatesWrap.Spacing = 6.0f;

        leftCol.AddChild(this._a2DockLayersList);
        leftCol.AddChild(this._a2DockStatesWrap);
        leftScroll.Content = leftCol;

        var midDiv = new Border();
        this.BindThemeBackground(midDiv, "Theme.Border");
        UIElement.SetGridColumn(midDiv, 1);

        var rightScroll = new ScrollViewer();
        rightScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        rightScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this.BindThemeBackground(rightScroll, "Theme.BgDeep");
        UIElement.SetGridColumn(rightScroll, 2);

        this._a2DockParamsList = new StackPanel();
        this._a2DockParamsList.Orientation = Orientation.Vertical;
        this._a2DockParamsList.Spacing = 4.0f;
        this._a2DockParamsList.Margin = new Thickness(8.0f);
        rightScroll.Content = this._a2DockParamsList;

        body.AddChild(leftScroll);
        body.AddChild(midDiv);
        body.AddChild(rightScroll);

        root.AddChild(hdr);
        root.AddChild(body);
        this._anim2dTreeDockPanel = root;
        return root;
    }

    internal void RebuildAnim2dTreeDockUi() {
        var self = this;
        if (this._a2DockLayersList != null) {
            this.ClearPanelChildrenSafely(this._a2DockLayersList);
            for (int li = 0; li < this._a2LayIdx.Length; li += 1) {
                int capLi = this._a2LayIdx[li];
                string lname = this._a2LayNames[li];
                bool len = this._a2LayEnabled[li];
                float lw = this._a2LayWeights[li];
                int lbm = this._a2LayBlendModes[li];
                string actSt = this._a2LayActiveStates[li];
                string rawMask = (li < this._a2LayMasks.Length) ? this._a2LayMasks[li] : "";
                string maskLbl = (rawMask.Length > 0) ? ("Mask: [" + rawMask + "]") : "Mask: [All Tracks]";

                var card = new Border();
                card.Padding = new Thickness(8.0f, 5.0f, 8.0f, 5.0f);
                card.CornerRadius = new CornerRadius(5.0f);
                card.BorderThickness = new Thickness(1.0f);
                this.BindThemeBackground(card, "Theme.BgCard");
                this.BindThemeBorder(card, (capLi == this._anim2dNavActiveLayer) ? "Theme.Accent" : "Theme.Border");

                var cRow = new Grid();
                cRow.SetColumnDefinitions("*,Auto,Auto,Auto");
                cRow.ColumnSpacing = 5.0f;

                var info = new StackPanel();
                info.Orientation = Orientation.Vertical;
                info.Spacing = 1.0f;
                var titleTxt = new TextBlock(lname + "  ·  Active: " + (actSt.Length > 0 ? actSt : "Entry"));
                titleTxt.FontSize = 11.5f;
                titleTxt.FontWeight = "SemiBold";
                this.BindThemeForeground(titleTxt, len ? "Theme.TextPrimary" : "Theme.TextMuted");
                var maskTxt = new TextBlock(maskLbl + "  ·  " + (lbm == 1 ? "Additive" : "Override") + " (" + EditorMath.IntToStr(EditorMath.RoundToInt(lw * 100.0f)) + "%)");
                maskTxt.FontSize = 10.0f;
                this.BindThemeForeground(maskTxt, "Theme.Info");
                info.AddChild(titleTxt);
                info.AddChild(maskTxt);
                UIElement.SetGridColumn(info, 0);
                cRow.AddChild(info);

                var openGraphBtn = this.MakeTinyButton("Edit Graph ↗", "Expand Layer StateMachine", "Theme.BgInput", "Theme.AccentHover", "");
                openGraphBtn.Height = 22.0f;
                openGraphBtn.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("textPayload", "tree")
                               + self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(capLi));
                    self.DispatchCommand("anim2d_select_nav_item", enc);
                };
                UIElement.SetGridColumn(openGraphBtn, 1);
                cRow.AddChild(openGraphBtn);

                var addBsBtn = this.MakeTinyButton("+BS2D", "Add BlendSpace2D Node", "Theme.BgInput", "Theme.Success", "");
                addBsBtn.Height = 22.0f;
                addBsBtn.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(capLi))
                               + self.EncodePayloadPair("textPayload", "Locomotion2D");
                    self.DispatchCommand("anim2d_add_blendspace2d", enc);
                };
                UIElement.SetGridColumn(addBsBtn, 2);
                cRow.AddChild(addBsBtn);

                if (capLi > 0) {
                    var enBtn = this.MakeTinyButton(len ? "ON" : "OFF", "Toggle Layer", len ? "Theme.AccentSubtle" : "Theme.BgInput", len ? "Theme.Success" : "Theme.TextMuted", "");
                    enBtn.Height = 22.0f;
                    bool nextEn = !len;
                    enBtn.Click += (object s, RoutedEventArgs e) => {
                        string enc = self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(capLi))
                                   + self.EncodePayloadPair("extra.enabled", nextEn ? "1" : "0");
                        self.DispatchCommand("anim2d_set_layer_config", enc);
                    };
                    UIElement.SetGridColumn(enBtn, 3);
                    cRow.AddChild(enBtn);
                }

                card.Child = cRow;
                this._a2DockLayersList.AddChild(card);
            }
        }
        if (this._a2DockStatesWrap != null) {
            this.ClearPanelChildrenSafely(this._a2DockStatesWrap);
            for (int bi = 0; bi < this._a2BsNames.Length; bi += 1) {
                int capLi = this._a2BsLayIdx[bi];
                int capSi = this._a2BsStateIdx[bi];
                var bsChip = this.MakeTinyButton("⌖ " + this._a2BsNames[bi] + " [" + EditorMath.IntToStr(this._a2BsPtCounts[bi]) + " pts]",
                    "Open BlendSpace2D Canvas", "Theme.AccentSubtle", "Theme.AccentHover", "");
                bsChip.Height = 24.0f;
                bsChip.Click += (object s, RoutedEventArgs e) => {
                    string enc = self.EncodePayloadPair("textPayload", "blendspace2d")
                               + self.EncodePayloadPair("extra.layerIndex", EditorMath.IntToStr(capLi))
                               + self.EncodePayloadPair("extra.stateIndex", EditorMath.IntToStr(capSi));
                    self.DispatchCommand("anim2d_select_nav_item", enc);
                };
                this._a2DockStatesWrap.AddChild(bsChip);
            }
        }
        if (this._a2DockParamsList != null) {
            this.ClearPanelChildrenSafely(this._a2DockParamsList);
            var hdr = new TextBlock("Live Parameters (" + EditorMath.IntToStr(this._smParamNames.Length) + ")");
            hdr.FontSize = 11.0f;
            hdr.FontWeight = "Bold";
            this.BindThemeForeground(hdr, "Theme.TextSecondary");
            this._a2DockParamsList.AddChild(hdr);

            for (int i = 0; i < this._smParamNames.Length; i += 1) {
                int capIdx = this._smParamIndices[i];
                string pname = this._smParamNames[i];
                string pkind = this._smParamKinds[i];
                float pval = this._smParamVals[i];

                var row = new Grid();
                row.SetColumnDefinitions("*,Auto");
                row.ColumnSpacing = 6.0f;
                var lbl = new TextBlock(pname + " (" + pkind + ")");
                lbl.FontSize = 11.0f;
                lbl.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(lbl, "Theme.TextPrimary");
                UIElement.SetGridColumn(lbl, 0);
                row.AddChild(lbl);

                if (pkind == "Trigger") {
                    var fire = this.MakeTinyButton("⚡ Fire", "Fire Trigger", "Theme.AccentSubtle", "Theme.Warning", "");
                    fire.Height = 20.0f;
                    fire.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("motion_fire_trigger", self.EncodePayloadPair("signalName", pname) + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx)));
                    };
                    UIElement.SetGridColumn(fire, 1);
                    row.AddChild(fire);
                } else if (pkind == "Bool") {
                    bool isOn = pval > 0.5f;
                    var tog = this.MakeTinyButton(isOn ? "TRUE" : "FALSE", "Toggle Bool", isOn ? "Theme.AccentSubtle" : "Theme.BgInput", isOn ? "Theme.Success" : "Theme.TextSecondary", "");
                    tog.Height = 20.0f;
                    tog.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("motion_set_input", self.EncodePayloadPair("propPath", pname) + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx)) + self.EncodePayloadPair("floatVal", isOn ? "0" : "1"));
                    };
                    UIElement.SetGridColumn(tog, 1);
                    row.AddChild(tog);
                } else {
                    var valLbl = this.MakeTinyButton(this.FormatFixed2(pval) + "  +0.5", "Bump Float", "Theme.BgInput", "Theme.Info", "");
                    valLbl.Height = 20.0f;
                    valLbl.Click += (object s, RoutedEventArgs e) => {
                        float nv = pval > 1.5f ? 0.0f : (pval + 0.5f);
                        self.DispatchCommand("motion_set_input", self.EncodePayloadPair("propPath", pname) + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx)) + self.EncodePayloadPair("floatVal", self.FloatToStr(nv)));
                    };
                    UIElement.SetGridColumn(valLbl, 1);
                    row.AddChild(valLbl);
                }
                this._a2DockParamsList.AddChild(row);
            }
        }
    }

    // Mode-Aware Interactive Direction Compass Popup (Way4 / Way8 / Way17FlipX / Way32)
    internal void BuildAnim2dCompassPopup() {
        if (this._btnAnim2dCompass == null) { return; }
        var self = this;
        this._anim2dCompassPopup = new Popup();
        this._anim2dCompassPopup.PlacementTarget = this._btnAnim2dCompass;
        this._anim2dCompassPopup.Placement = "Bottom";
        this._anim2dCompassPopup.StaysOpen = false;

        var box = new Border();
        box.Padding = new Thickness(8.0f);
        this.StyleFloatingOverlaySurface(box, 6.0f);

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 6.0f;

        var title = new TextBlock(this.BpLoc("HdrDirCompass", "Direction Compass (Single Cycle)", "方向罗盘（单周期热切换）"));
        title.FontSize = 11.0f;
        title.FontWeight = "SemiBold";
        title.HorizontalAlignment = HorizontalAlignment.Center;
        this.BindThemeForeground(title, "Theme.TextPrimary");

        this._anim2dCompassCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnim2dCompass(dc);
        });
        this._anim2dCompassCanvas.Width = 188.0f;
        this._anim2dCompassCanvas.Height = 188.0f;
        this._anim2dCompassCanvas.FlowDirection = "LeftToRight";
        this._anim2dCompassCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnAnim2dCompassClick(e);
        };

        col.AddChild(title);
        col.AddChild(this._anim2dCompassCanvas);
        box.Child = col;
        this._anim2dCompassPopup.Child = box;
    }

    internal void RenderAnim2dCompass(DrawingContext dc) {
        if (dc == null || this._anim2dCompassCanvas == null) { return; }
        float cx = 94.0f;
        float cy = 94.0f;
        float rOuter = 68.0f;
        uint bgCol = this.ThemeRgba("Theme.BgDeep", 255u);
        uint ringCol = this.ThemeRgba("Theme.Border", 200u);
        uint tickCol = this.ThemeRgba("Theme.TextMuted", 160u);
        uint mirCol = this.ThemeRgba("Theme.Warning", 165u);
        uint accCol = this.ThemeRgba("Theme.Accent", 255u);
        uint txtPri = this.ThemeRgba("Theme.TextPrimary", 255u);
        uint txtMut = this.ThemeRgba("Theme.TextMuted", 220u);

        int step = 1;
        bool is17Mir = (this._motionAnim2dDirMode == "Way17FlipX");
        if (this._motionAnim2dDirMode == "Way4") { step = 8; }
        else if (this._motionAnim2dDirMode == "Way8") { step = 4; }

        dc.FillRect(0.0f, 0.0f, 188.0f, 188.0f, bgCol);
        dc.StrokeEllipse(cx, cy, rOuter, rOuter, ringCol, 1.5f);
        dc.StrokeEllipse(cx, cy, 28.0f, 28.0f, ringCol, 1.0f);

        for (int d = 0; d < 32; d += step) {
            float rad = ((float)d / 32.0f) * 6.283185f - 1.570796f;
            float rx = Math.Cosf(rad);
            float ry = Math.Sinf(rad);
            bool isMajor = (d % 4 == 0);
            float r0 = isMajor ? (rOuter - 12.0f) : (rOuter - 6.0f);
            bool isCur = (d == this._motionAnim2dDir32);
            bool isMirHalf = is17Mir && (d >= 17);
            uint tCol = isCur ? accCol : (isMirHalf ? mirCol : tickCol);
            dc.DrawLine(cx + rx * r0, cy + ry * r0, cx + rx * rOuter, cy + ry * rOuter,
                tCol, isCur ? 2.6f : (isMajor ? 1.6f : 1.0f));
            if (isCur) {
                dc.DrawLine(cx, cy, cx + rx * (rOuter - 5.0f), cy + ry * (rOuter - 5.0f), accCol, 2.2f);
                dc.FillEllipse(cx + rx * (rOuter - 5.0f), cy + ry * (rOuter - 5.0f), 4.5f, 4.5f, accCol, -1);
            }
        }
        dc.DrawText("0°", cx - 12.0f, 4.0f, 24.0f, 14.0f, "", 9.5f, txtPri, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText("180°", cx - 16.0f, 170.0f, 32.0f, 14.0f, "", 9.5f, txtPri, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText(is17Mir ? "↔" : "270°", 2.0f, cy - 8.0f, 24.0f, 16.0f, "", 9.5f, is17Mir ? mirCol : txtMut, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText("90°", 162.0f, cy - 8.0f, 24.0f, 16.0f, "", 9.5f, txtPri, HorizontalAlignment.Center, VerticalAlignment.Center);

        int deg = EditorMath.RoundToInt(((float)this._motionAnim2dDir32 / 32.0f) * 360.0f) % 360;
        string dStr = (this._motionAnim2dDir32 < 10 ? "0" : "") + EditorMath.IntToStr(this._motionAnim2dDir32);
        dc.DrawText("D" + dStr, cx - 22.0f, cy - 13.0f, 44.0f, 14.0f, "", 11.0f, accCol, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText(EditorMath.IntToStr(deg) + "°", cx - 22.0f, cy + 1.0f, 44.0f, 13.0f, "", 9.5f, txtMut, HorizontalAlignment.Center, VerticalAlignment.Center);
    }

    internal void OnAnim2dCompassClick(MouseButtonEventArgs e) {
        if (e == null || this._anim2dCompassCanvas == null) { return; }
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._anim2dCompassCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._anim2dCompassCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._anim2dCompassCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float dx = lx - 94.0f;
        float dy = ly - 94.0f;
        float len = Math.Sqrtf(dx * dx + dy * dy);
        if (len < 4.0f) { return; }
        float nx = dx / len;
        float ny = dy / len;
        int step = 1;
        if (this._motionAnim2dDirMode == "Way4") { step = 8; }
        else if (this._motionAnim2dDirMode == "Way8") { step = 4; }
        int bestDir = 0;
        float bestDot = -9.0f;
        for (int d = 0; d < 32; d += step) {
            float rad = ((float)d / 32.0f) * 6.283185f - 1.570796f;
            float dot = nx * Math.Cosf(rad) + ny * Math.Sinf(rad);
            if (dot > bestDot) {
                bestDot = dot;
                bestDir = d;
            }
        }
        this._motionAnim2dDir32 = bestDir;
        this.DispatchCommand("motion_set_dir32", this.EncodePayloadPair("extra.dir", EditorMath.IntToStr(bestDir)));
        if (this._anim2dCompassCanvas != null) { this._anim2dCompassCanvas.InvalidateDraw(); }
        e.Handled = true;
    }

    // -------------------------------------------------------------------------
    // Bottom Tree / BlendSpace2D Live Parameters & 2-Layer Composition Strip
    // -------------------------------------------------------------------------
    internal Grid BuildAnim2dTreeBottomStrip() {
        var self = this;
        var root = new Grid();
        root.Name = "Anim2dTreeBottomStrip";
        root.SetRowDefinitions("32,*");
        root.Visibility = Visibility.Collapsed;

        var hdr = new Border();
        hdr.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        hdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(hdr, "Theme.BgHeader");
        this.BindThemeBorder(hdr, "Theme.Border");
        UIElement.SetGridRow(hdr, 0);

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        hdrRow.ColumnSpacing = 8.0f;

        this._anim2dBottomLayerBadges = new StackPanel();
        this._anim2dBottomLayerBadges.Orientation = Orientation.Horizontal;
        this._anim2dBottomLayerBadges.Spacing = 6.0f;
        this._anim2dBottomLayerBadges.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._anim2dBottomLayerBadges, 0);

        var addRow = new StackPanel();
        addRow.Orientation = Orientation.Horizontal;
        addRow.Spacing = 4.0f;
        addRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(addRow, 1);

        this._anim2dBottomNewParamBox = new TextBox();
        this.StyleStudioTextBox(this._anim2dBottomNewParamBox);
        this._anim2dBottomNewParamBox.Width = 110.0f;
        this._anim2dBottomNewParamBox.Height = 22.0f;
        this._anim2dBottomNewParamBox.FontSize = 11.0f;
        this._anim2dBottomNewParamBox.PlaceholderText = "New Param...";

        this._anim2dBottomNewParamKindBtn = this.MakeTinyButton("Float", "Cycle Parameter Type (Float / Bool / Trigger)", "Theme.BgInput", "Theme.Info", "");
        this._anim2dBottomNewParamKindBtn.Height = 22.0f;
        this._anim2dBottomNewParamKindBtn.MinWidth = 46.0f;
        this._anim2dBottomNewParamKindBtn.Click += (object s, RoutedEventArgs e) => {
            if (self._anim2dBottomNewParamKind == 0) { self._anim2dBottomNewParamKind = 2; self._anim2dBottomNewParamKindBtn.SetContent("Bool"); }
            else if (self._anim2dBottomNewParamKind == 2) { self._anim2dBottomNewParamKind = 3; self._anim2dBottomNewParamKindBtn.SetContent("Trig"); }
            else { self._anim2dBottomNewParamKind = 0; self._anim2dBottomNewParamKindBtn.SetContent("Float"); }
        };

        var btnAddP = this.MakeTinyButton("+ Param", "Add State Machine Parameter", "Theme.Accent", "Theme.TextOnAccent", "");
        btnAddP.Height = 22.0f;
        btnAddP.Click += (object s, RoutedEventArgs e) => {
            string nm = (self._anim2dBottomNewParamBox != null && self._anim2dBottomNewParamBox.Text != null)
                ? self._anim2dBottomNewParamBox.Text.Trim() : "";
            if (nm.Length == 0) { nm = "Param_" + EditorMath.IntToStr(self._smParamNames.Length + 1); }
            string enc = self.EncodePayloadPair("textPayload", nm)
                       + self.EncodePayloadPair("extra.kind", EditorMath.IntToStr(self._anim2dBottomNewParamKind));
            if (self._anim2dBottomNewParamBox != null) { self._anim2dBottomNewParamBox.Text = ""; }
            self.DispatchCommand("motion_add_input", enc);
        };

        addRow.AddChild(this._anim2dBottomNewParamBox);
        addRow.AddChild(this._anim2dBottomNewParamKindBtn);
        addRow.AddChild(btnAddP);

        hdrRow.AddChild(this._anim2dBottomLayerBadges);
        hdrRow.AddChild(addRow);
        hdr.Child = hdrRow;

        var scroll = new ScrollViewer();
        scroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(scroll, 1);

        this._anim2dBottomParamsRow = new StackPanel();
        this._anim2dBottomParamsRow.Orientation = Orientation.Horizontal;
        this._anim2dBottomParamsRow.Spacing = 6.0f;
        this._anim2dBottomParamsRow.Margin = new Thickness(8.0f, 8.0f, 8.0f, 8.0f);
        this._anim2dBottomParamsRow.VerticalAlignment = VerticalAlignment.Top;
        scroll.Content = this._anim2dBottomParamsRow;

        root.AddChild(hdr);
        root.AddChild(scroll);
        this._anim2dTreeBottomStrip = root;
        return root;
    }

    internal void RebuildAnim2dTreeBottomStrip() {
        if (this._anim2dTreeBottomStrip == null) { return; }
        var self = this;
        if (this._anim2dBottomLayerBadges != null) {
            this.ClearPanelChildrenSafely(this._anim2dBottomLayerBadges);
            for (int li = 0; li < this._a2LayIdx.Length; li += 1) {
                string ln = this._a2LayNames[li];
                string st = this._a2LayActiveStates[li].Length > 0 ? this._a2LayActiveStates[li] : "-";
                string cl = this._a2LayResolvedClips[li];
                string bm = (this._a2LayIdx[li] == 0) ? "Base" : (this._a2LayBlendModes[li] == 1 ? "Add" : "Ovr");
                string txt = ln + " [" + bm + "]: " + st + (cl.Length > 0 && cl != st ? (" → " + cl) : "");
                var badge = new Border();
                badge.Padding = new Thickness(7.0f, 2.0f, 7.0f, 2.0f);
                badge.CornerRadius = new CornerRadius(4.0f);
                badge.BorderThickness = new Thickness(1.0f);
                this.BindThemeBackground(badge, this._a2LayEnabled[li] ? "Theme.BgInput" : "Theme.BgDeep");
                this.BindThemeBorder(badge, this._a2LayIdx[li] == this._anim2dNavActiveLayer ? "Theme.Accent" : "Theme.Border");
                var bt = new TextBlock(txt);
                bt.FontSize = 10.5f;
                this.BindThemeForeground(bt, this._a2LayEnabled[li] ? "Theme.TextPrimary" : "Theme.TextMuted");
                badge.Child = bt;
                this._anim2dBottomLayerBadges.AddChild(badge);
            }
        }
        if (this._anim2dBottomParamsRow != null) {
            this.ClearPanelChildrenSafely(this._anim2dBottomParamsRow);
            if (this._smParamNames.Length == 0) {
                var emptyLbl = new TextBlock("No parameters yet — add Float / Bool / Trigger above to test transitions & BlendSpace2D.");
                emptyLbl.FontSize = 11.0f;
                this.BindThemeForeground(emptyLbl, "Theme.TextMuted");
                this._anim2dBottomParamsRow.AddChild(emptyLbl);
            } else {
                for (int i = 0; i < this._smParamNames.Length; i += 1) {
                    int capIdx = this._smParamIndices[i];
                    string pname = this._smParamNames[i];
                    string pkind = this._smParamKinds[i];
                    float pval = this._smParamVals[i];

                    var card = new Border();
                    card.MinWidth = 148.0f;
                    card.Padding = new Thickness(8.0f, 6.0f, 8.0f, 6.0f);
                    card.CornerRadius = new CornerRadius(5.0f);
                    card.BorderThickness = new Thickness(1.0f);
                    this.BindThemeBackground(card, "Theme.BgCard");
                    this.BindThemeBorder(card, "Theme.Border");

                    var col = new StackPanel();
                    col.Orientation = Orientation.Vertical;
                    col.Spacing = 4.0f;

                    var top = new Grid();
                    top.SetColumnDefinitions("*,Auto");
                    var nm = new TextBlock(pname + " (" + pkind + ")");
                    nm.FontSize = 11.0f;
                    nm.FontWeight = "SemiBold";
                    this.BindThemeForeground(nm, "Theme.TextPrimary");
                    UIElement.SetGridColumn(nm, 0);

                    var rm = this.MakeTinyButton("×", "Delete Parameter", "Theme.BgInput", "Theme.Danger", "");
                    rm.Width = 18.0f;
                    rm.Height = 18.0f;
                    rm.Click += (object s, RoutedEventArgs e) => {
                        self.DispatchCommand("motion_remove_input", self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx)));
                    };
                    UIElement.SetGridColumn(rm, 1);
                    top.AddChild(nm);
                    top.AddChild(rm);
                    col.AddChild(top);

                    if (pkind == "Trigger") {
                        var fire = this.MakeTinyButton("⚡ Fire " + pname, "Fire Trigger", "Theme.AccentSubtle", "Theme.Warning", "");
                        fire.Height = 22.0f;
                        fire.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("signalName", pname)
                                       + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx));
                            self.DispatchCommand("motion_fire_trigger", enc);
                        };
                        col.AddChild(fire);
                    } else if (pkind == "Bool") {
                        bool isOn = pval > 0.5f;
                        var tog = this.MakeTinyButton(isOn ? "TRUE" : "FALSE", "Toggle Bool", isOn ? "Theme.AccentSubtle" : "Theme.BgInput", isOn ? "Theme.Success" : "Theme.TextSecondary", "");
                        tog.Height = 22.0f;
                        tog.Click += (object s, RoutedEventArgs e) => {
                            float nextV = (pval > 0.5f) ? 0.0f : 1.0f;
                            string enc = self.EncodePayloadPair("propPath", pname)
                                       + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx))
                                       + self.EncodePayloadPair("floatVal", self.FloatToStr(nextV));
                            self.DispatchCommand("motion_set_input", enc);
                        };
                        col.AddChild(tog);
                    } else {
                        var fRow = new StackPanel();
                        fRow.Orientation = Orientation.Horizontal;
                        fRow.Spacing = 4.0f;
                        float step = (pkind == "Int") ? 1.0f : 0.25f;
                        var mBtn = this.MakeTinyButton("-", "Decrease", "Theme.BgInput", "Theme.TextPrimary", "");
                        mBtn.Width = 22.0f;
                        mBtn.Click += (object s, RoutedEventArgs e) => {
                            float nv = Math.Clampf(pval - step, -1.0f, 10.0f);
                            string enc = self.EncodePayloadPair("propPath", pname)
                                       + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx))
                                       + self.EncodePayloadPair("floatVal", self.FloatToStr(nv));
                            self.DispatchCommand("motion_set_input", enc);
                        };
                        var zBtn = this.MakeTinyButton(this.FormatFixed2(pval), "Reset to 0", "Theme.BgDeep", "Theme.Info", "");
                        zBtn.MinWidth = 46.0f;
                        zBtn.Click += (object s, RoutedEventArgs e) => {
                            string enc = self.EncodePayloadPair("propPath", pname)
                                       + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx))
                                       + self.EncodePayloadPair("floatVal", "0");
                            self.DispatchCommand("motion_set_input", enc);
                        };
                        var pBtn = this.MakeTinyButton("+", "Increase", "Theme.BgInput", "Theme.TextPrimary", "");
                        pBtn.Width = 22.0f;
                        pBtn.Click += (object s, RoutedEventArgs e) => {
                            float nv = Math.Clampf(pval + step, -1.0f, 10.0f);
                            string enc = self.EncodePayloadPair("propPath", pname)
                                       + self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(capIdx))
                                       + self.EncodePayloadPair("floatVal", self.FloatToStr(nv));
                            self.DispatchCommand("motion_set_input", enc);
                        };
                        fRow.AddChild(mBtn);
                        fRow.AddChild(zBtn);
                        fRow.AddChild(pBtn);
                        col.AddChild(fRow);
                    }
                    card.Child = col;
                    this._anim2dBottomParamsRow.AddChild(card);
                }
            }
        }
    }
}
