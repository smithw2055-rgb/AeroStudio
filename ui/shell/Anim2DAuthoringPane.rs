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

    internal string[] _a2ColNames = new string[0];
    internal int[] _a2ColRoles = new int[0];
    internal float[] _a2ColStartSec = new float[0];
    internal float[] _a2ColEndSec = new float[0];
    internal bool[] _a2ColClipSpec = new bool[0];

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
    internal int[] _a2SaKinds = new int[0];
    internal string[] _a2SaPills = new string[0];
    internal string[] _a2SaTargets = new string[0];
    internal string[] _a2SaEvents = new string[0];

    internal bool _a2SubTracksExpanded = true;
    internal bool _a2GroupOverlaysOpen = true;
    internal bool _a2GroupSocketsOpen = true;
    internal bool _a2GroupHitboxesOpen = true;
    internal bool _a2GroupEventsOpen = true;
    internal bool _a2GroupScriptsOpen = true;
    internal int _a2DraggingFrameIdx = -1;
    internal int _a2DropTargetFrameIdx = -1;
    internal bool _a2FrameDragMoved = false;
    internal float _a2DragStartX = 0.0f;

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
    internal string _a2SelectedPartKey = "body";
    internal int[] _a2PartIdx = new int[0];
    internal int[] _a2PartParentIdx = new int[0];
    internal string[] _a2PartNames = new string[0];
    internal string[] _a2PartKinds = new string[0];
    internal string[] _a2PartMats = new string[0];
    internal bool[] _a2PartVisible = new bool[0];
    internal bool[] _a2PartSel = new bool[0];
    internal ContextMenu _a2PartAddMenu;
    internal Button _a2BtnAddPart;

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
        this._a2GroupEventsOpen = true;
        this._a2GroupScriptsOpen = true;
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
        this._a2PartSel = new bool[0];
    }

    public void HostAddAnim2dNavPart(
        int partIdx,
        int parentIdx,
        string name,
        string kindStr,
        string matName,
        bool visible,
        bool selected) {
        this._a2PartIdx.Push(partIdx);
        this._a2PartParentIdx.Push(parentIdx);
        this._a2PartNames.Push(name == null ? "Node" : name);
        this._a2PartKinds.Push(kindStr == null ? "AnimatedSprite2D" : kindStr);
        this._a2PartMats.Push(matName == null ? "" : matName);
        this._a2PartVisible.Push(visible);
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
        this.RebuildAnim2dNavigatorUi();
        this.RebuildAnim2dSpriteFramesUi();
        this.RebuildAnim2dTreeDockUi();
        this.RebuildAnim2dTreeBottomStrip();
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
                "Click a slice, drag it to SpriteFrames, or drag a box. Box replacement starts at the current frame.",
                "点击选片、拖到 SpriteFrames，或拖拽框选。框选替换从当前帧开始。"));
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

        this._a2ColNames = new string[0];
        this._a2ColRoles = new int[0];
        this._a2ColStartSec = new float[0];
        this._a2ColEndSec = new float[0];
        this._a2ColClipSpec = new bool[0];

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
        this._a2SaKinds = new int[0];
        this._a2SaPills = new string[0];
        this._a2SaTargets = new string[0];
        this._a2SaEvents = new string[0];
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

    public void HostAddAnim2dColliderSpan(string name, int role, float startSec, float endSec, bool clipSpecific) {
        this._a2ColNames.Push(name == null ? "" : name);
        this._a2ColRoles.Push(role);
        this._a2ColStartSec.Push(startSec);
        this._a2ColEndSec.Push(endSec);
        this._a2ColClipSpec.Push(clipSpecific);
    }

    public void HostAddAnim2dSocketMark(string name, int frameIdx, float startSec, float durSec) {
        this._a2SockNames.Push(name == null ? "" : name);
        this._a2SockFrameIdx.Push(frameIdx);
        this._a2SockStartSec.Push(startSec);
        this._a2SockDurSec.Push(durSec);
    }

    public void HostAddAnim2dScriptAction(int saIdx, float timeSec, int kind, string pillLabel, string target, string eventName) {
        this._a2SaIdx.Push(saIdx);
        this._a2SaTimeSec.Push(timeSec);
        this._a2SaKinds.Push(kind);
        this._a2SaPills.Push(pillLabel == null ? "Action()" : pillLabel);
        this._a2SaTargets.Push(target == null ? "" : target);
        this._a2SaEvents.Push(eventName == null ? "" : eventName);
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
        this._anim2dBtnReplaceMode.SetContent(this.LocText("BtnSliceAppend", "+Append"));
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

        slicerToolsRow.AddChild(lblCol);
        slicerToolsRow.AddChild(this._a2SliceColsBox);
        slicerToolsRow.AddChild(lblRow);
        slicerToolsRow.AddChild(this._a2SliceRowsBox);
        slicerToolsRow.AddChild(btnGridSlice);
        slicerToolsRow.AddChild(btnAutoSlice);

        var sliceExtrasCol = new StackPanel();
        sliceExtrasCol.Orientation = Orientation.Vertical;
        sliceExtrasCol.Spacing = 3.0f;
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
        int rows = count > 0 ? ((count + 2) / 3) : 1;
        float needH = Math.Maxf(140.0f, 8.0f + (float)rows * 78.0f);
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
        if (this._anim2dSliceHeaderExtras != null) {
            this._anim2dSliceHeaderExtras.Visibility = this._anim2dSlicesDrawerExpanded ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._anim2dSliceScroll != null) {
            this._anim2dSliceScroll.Visibility = this._anim2dSlicesDrawerExpanded ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._anim2dBtnReplaceMode != null) {
            this._anim2dBtnReplaceMode.Visibility = this._anim2dSlicesDrawerExpanded && this._a2AtlasMultiSelect ? Visibility.Visible : Visibility.Collapsed;
            this._anim2dBtnReplaceMode.SetContent(this._anim2dSliceReplaceMode
                ? this.LocText("BtnSliceReplace", "Replace")
                : this.LocText("BtnSliceAppend", "+Append"));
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
        return Math.Maxf(62.0f, ((width > 60.0f ? width : 260.0f) - 8.0f) / 3.0f);
    }

    internal int HitTestAnim2dSliceCell(float lx, float ly) {
        if (lx < 4.0f || ly < 4.0f) { return -1; }
        float cellW = this.Anim2dAtlasCellWidth();
        int col = (int)((lx - 4.0f) / cellW);
        int row = (int)((ly - 4.0f) / 78.0f);
        if (col < 0 || col >= 3 || row < 0) { return -1; }
        if (lx >= 4.0f + (float)(col + 1) * cellW - 5.0f || ly >= 4.0f + (float)(row + 1) * 78.0f - 5.0f) { return -1; }
        int idx = row * 3 + col;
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
                float x = 4.0f + (float)(i % 3) * width;
                float y = 4.0f + (float)(i / 3) * 78.0f;
                if (!this.AtlasBoxIntersectsCell(x, y, width - 5.0f, 73.0f)) { continue; }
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
        bool replace = this._anim2dSliceReplaceMode && dropFrame != frameCount;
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
        float cellH = 78.0f;
        for (int idx = 0; idx < this._a2FilteredSliceIndices.Length; idx += 1) {
            int si = this._a2FilteredSliceIndices[idx];
            int col = idx % 3;
            int row = idx / 3;
            float x = 4.0f + (float)col * cellW;
            float y = 4.0f + (float)row * cellH;
            float cardW = cellW - 5.0f;
            float cardH = cellH - 5.0f;
            bool isHov = this._a2AtlasBoxActive && this._a2AtlasFrameDropPreview < 0
                ? this.AtlasBoxIntersectsCell(x, y, cardW, cardH) : si == this._a2HoverSliceIdx;
            bool isAct = (activeSlice.Length > 0 && this._a2SliceNames[si] == activeSlice);

            dc.FillRect(x, y, cardW, cardH, isHov ? cardHoverBg : cardBg);
            dc.StrokeRect(x + 0.5f, y + 0.5f, cardW - 1.0f, cardH - 1.0f, (isHov || isAct) ? hoverCol : borderCol, (isHov || isAct) ? 1.5f : 1.0f);

            if (this._a2AtlasUri.Length > 0) {
                float u0 = this._a2SliceU0[si];
                float v0 = this._a2SliceV0[si];
                float u1 = this._a2SliceU1[si];
                float v1 = this._a2SliceV1[si];
                float du = Math.Maxf(0.0001f, u1 - u0);
                float dv = Math.Maxf(0.0001f, v1 - v0);
                float srcW = this._a2SlicePxW[si] > 0 ? (float)this._a2SlicePxW[si] : (du * (float)EditorMath.Maxi(1, this._a2AtlasW));
                float srcH = this._a2SlicePxH[si] > 0 ? (float)this._a2SlicePxH[si] : (dv * (float)EditorMath.Maxi(1, this._a2AtlasH));
                float boxW = cardW - 8.0f;
                float boxH = cardH - 22.0f;
                float fitScale = Math.Minf(boxW / Math.Maxf(1.0f, srcW), boxH / Math.Maxf(1.0f, srcH));
                float dw = Math.Maxf(4.0f, srcW * fitScale);
                float dh = Math.Maxf(4.0f, srcH * fitScale);
                float fx = x + 4.0f + (boxW - dw) * 0.5f;
                float fy = y + 3.0f + (boxH - dh) * 0.5f;
                float atlasDrawW = dw / du;
                float atlasDrawH = dh / dv;
                dc.PushClip(fx, fy, dw, dh);
                dc.DrawImage(this._a2AtlasUri, fx - u0 * atlasDrawW, fy - v0 * atlasDrawH, atlasDrawW, atlasDrawH, 4294967295u);
                dc.PopClip();
            }

            dc.PushClip(x + 2.0f, y + cardH - 17.0f, cardW - 4.0f, 15.0f);
            dc.DrawText(this._a2SliceNames[si], x + 2.0f, y + cardH - 17.0f, cardW - 4.0f, 15.0f, "", 9.5f, txtCol, HorizontalAlignment.Center, VerticalAlignment.Center);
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

        this._a2EvOpenScriptBtn = this.MakeTinyButton("Edit .rs", "Open Bound RealScript Controller", "Theme.BgInput", "Theme.AccentHover", "");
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

        this._a2EvAddEventBtn = this.MakeTinyButton("+ Add Event", "Add Animation Event at Playhead", "Theme.BgInput", "Theme.TextPrimary", "");
        this._a2EvAddEventBtn.Height = 24.0f;
        this._a2EvAddEventBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._a2EvAddEventBtn.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("textPayload", "OnFire");
            self.DispatchCommand("motion_add_event", enc);
        };
        UIElement.SetGridColumn(this._a2EvAddEventBtn, 0);

        this._a2EvAddActionBtn = this.MakeTinyButton("+ Script Track", "Add Script Action (PlaySound / SpawnFX / SetVelocity / Method)", "Theme.BgInput", "Theme.TextPrimary", "");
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

        string[] kindLbls = new string[4];
        kindLbls[0] = "+ PlaySound()"; kindLbls[1] = "+ SpawnFX()"; kindLbls[2] = "+ SetVelocity()"; kindLbls[3] = "+ CallMethod()";
        string[] kindDefs = new string[4];
        kindDefs[0] = "audio/scv_mine.wav"; kindDefs[1] = "muzzle_flash"; kindDefs[2] = ""; kindDefs[3] = "OnFire";
        for (int ki = 0; ki < 4; ki += 1) {
            int capK = ki;
            string capTgt = kindDefs[ki];
            var ab = new Button();
            ab.Height = 22.0f;
            ab.MinWidth = 148.0f;
            ab.HorizontalContentAlignment = HorizontalAlignment.Left;
            ab.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
            ab.SetContent(kindLbls[ki]);
            this.StyleFlatButton(ab);
            ab.Click += (object s, RoutedEventArgs e) => {
                self._a2EvAddActionPopup.IsOpen = false;
                string evNm = (self._a2EvSelectedChoiceIdx >= 0 && self._a2EvSelectedChoiceIdx < self._a2EvChoiceNames.Length)
                    ? self._a2EvChoiceNames[self._a2EvSelectedChoiceIdx] : "";
                string enc = self.EncodePayloadPair("extra.kind", EditorMath.IntToStr(capK))
                           + self.EncodePayloadPair("extra.target", capTgt)
                           + self.EncodePayloadPair("extra.eventName", evNm)
                           + self.EncodePayloadPair("extra.timeSec", self.FloatToStr(self._animCurTime));
                self.DispatchCommand("anim2d_add_script_action", enc);
            };
            actPopCol.AddChild(ab);
        }
        actPopBox.Child = actPopCol;
        this._a2EvAddActionPopup.Child = actPopBox;
        this._a2EvAddActionBtn.Click += (object s, RoutedEventArgs e) => {
            if (self._a2EvAddActionPopup != null) {
                self._a2EvAddActionPopup.IsOpen = !self._a2EvAddActionPopup.IsOpen;
            }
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
                string kindNm = this._a2ActKindNames[i];
                string tgt = this._a2ActTargets[i];

                var row = new Grid();
                row.SetColumnDefinitions("Auto,*,Auto");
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
                               + self.EncodePayloadPair("extra.target", val);
                    self.DispatchCommand("anim2d_patch_script_action", enc);
                };
                tgtBox.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        string val = tgtBox.Text == null ? "" : tgtBox.Text.Trim();
                        string enc = self.EncodePayloadPair("extra.actionIndex", EditorMath.IntToStr(capAi))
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
                UIElement.SetGridColumn(delBtn, 2);

                row.AddChild(pill);
                row.AddChild(tgtBox);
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

    internal void RenderAnim2dFrameStrip(DrawingContext dc) {
        if (dc == null || this._animTimelineDopeCanvas == null) { return; }
        float w = Math.Maxf(200.0f, this._animTimelineDopeCanvas.ActualWidth > 10.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f);
        float h = Math.Maxf(100.0f, this._animTimelineDopeCanvas.ActualHeight > 10.0f ? this._animTimelineDopeCanvas.ActualHeight : 180.0f);

        uint bgCol = this.ThemeRgba("Theme.BgDeep", 255u);
        uint hdrCol = this.ThemeRgba("Theme.BgHeader", 255u);
        uint panelCol = this.ThemeRgba("Theme.BgPanel", 255u);
        uint rowAlt = this.ThemeRgba("Theme.BgInput", 170u);
        uint gridCol = this.ThemeRgba("Theme.Border", 150u);
        uint txtCol = this.ThemeRgba("Theme.TextSecondary", 255u);
        uint txtPriCol = this.ThemeRgba("Theme.TextPrimary", 255u);
        uint txtMutCol = this.ThemeRgba("Theme.TextMuted", 255u);
        uint accCol = this.ThemeRgba("Theme.Accent", 255u);
        uint accBgCol = this.ThemeRgba("Theme.BgSelected", 230u);
        uint ovCol = this.ThemeRgba("Theme.Purple", 200u);
        uint ovStroke = this.ThemeRgba("Theme.Purple", 255u);
        uint sockBarCol = this.ThemeRgba("Theme.AnimInterpBg", 220u);
        uint sockBorderCol = this.ThemeRgba("Theme.AnimInterpBorder", 255u);
        uint sockKeyCol = this.ThemeRgba("Theme.Info", 255u);
        uint hitCol = this.ThemeRgba("Theme.Danger", 205u);
        uint hurtCol = this.ThemeRgba("Theme.Success", 195u);
        uint trigCol = this.ThemeRgba("Theme.Warning", 195u);
        uint evCol = this.ThemeRgba("Theme.Warning", 255u);
        uint scriptFillCol = this.ThemeRgba("Theme.Success", 210u);
        uint phCol = this.ThemeRgba("Theme.Danger", 255u);

        dc.FillRect(0.0f, 0.0f, w, h, bgCol);
        float labelW = 148.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float rulerH = 22.0f;
        float frameRowH = 68.0f;
        float grpHdrH = 20.0f;
        float laneH = 19.0f;

        // Top Ruler
        dc.FillRect(0.0f, 0.0f, w, rulerH, hdrCol);
        dc.DrawLine(labelW, 0.0f, labelW, h, gridCol, 1.0f);

        int ticks = 5;
        float span = this.AnimTimelineViewSpan();
        float rulerFps = (this._animClipFps > 0.5f) ? this._animClipFps : 12.0f;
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

        // 1. Frames Group
        dc.FillRect(0.0f, rulerH, labelW, frameRowH, panelCol);
        dc.DrawLine(0.0f, rulerH + frameRowH, w, rulerH + frameRowH, gridCol, 1.0f);
        dc.DrawText("▾ " + this.LocText("HdrAnim2dFrames", "Frames") + " (" + EditorMath.IntToStr(this._a2FrameSliceNames.Length) + ")",
            8.0f, rulerH + 6.0f, labelW - 14.0f, 18.0f, "", 11.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
        string subToggleLbl = (this._a2SubTracksExpanded ? "▼ " : "▶ ") + this.LocText("HdrSubTracks", "Sub-Tracks");
        dc.FillRect(8.0f, rulerH + 40.0f, 88.0f, 18.0f, hdrCol);
        dc.StrokeRect(8.0f, rulerH + 40.0f, 88.0f, 18.0f, gridCol, 1.0f);
        dc.DrawText(subToggleLbl, 12.0f, rulerH + 40.0f, 80.0f, 18.0f, "", 10.0f, txtCol, HorizontalAlignment.Left, VerticalAlignment.Center);

        dc.PushClip(labelW, rulerH, Math.Maxf(20.0f, w - labelW), h - rulerH);
        int nFrames = this._a2FrameSliceNames.Length;
        if (nFrames == 0) {
            dc.DrawText(this.LocText("TipClickSliceAppend", "Expand Atlas Slices in Inspector to add frames"),
                labelW + 12.0f, rulerH + 20.0f, timelineW - 24.0f, 24.0f, "", 11.0f, txtMutCol, HorizontalAlignment.Left, VerticalAlignment.Center);
        }
        for (int fi = 0; fi < nFrames; fi += 1) {
            float t0 = this._a2FrameStartSec[fi];
            float dur = this._a2FrameDurSec[fi];
            float x0 = this.AnimTimelineTimeToX(t0, labelW, timelineW);
            float x1 = this.AnimTimelineTimeToX(t0 + dur, labelW, timelineW);
            float cardX = x0 + 1.5f;
            float cardY = rulerH + 3.0f;
            float cardW = Math.Maxf(14.0f, (x1 - x0) - 3.0f);
            float cardH = frameRowH - 6.0f;
            bool isSel = (fi < this._a2FrameSelected.Length) && this._a2FrameSelected[fi];

            dc.FillRect(cardX, cardY, cardW, cardH, isSel ? accBgCol : panelCol);
            dc.StrokeRect(cardX, cardY, cardW, cardH, isSel ? accCol : gridCol, isSel ? 1.8f : 1.0f);

            if (cardW >= 24.0f) {
                dc.DrawText("#" + EditorMath.IntToStr(fi), cardX + 3.0f, cardY + 1.0f, 26.0f, 13.0f, "", 9.5f, isSel ? txtPriCol : txtCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                if (cardW >= 54.0f) {
                    string durLbl = this._animShowFrames
                        ? (EditorMath.IntToStr(EditorMath.Maxi(1, EditorMath.RoundToInt(dur * rulerFps))) + "f")
                        : (EditorMath.IntToStr(EditorMath.RoundToInt(dur * 1000.0f)) + "ms");
                    dc.DrawText(durLbl, cardX + cardW - 34.0f, cardY + 1.0f, 31.0f, 13.0f, "", 9.0f, txtMutCol, HorizontalAlignment.Right, VerticalAlignment.Center);
                }
            }

            string fUri = (fi < this._a2FrameUris.Length && this._a2FrameUris[fi].Length > 0) ? this._a2FrameUris[fi] : this._a2AtlasUri;
            if (fUri.Length > 0 && cardW >= 18.0f) {
                float u0 = this._a2FrameU0[fi];
                float v0 = this._a2FrameV0[fi];
                float u1 = this._a2FrameU1[fi];
                float v1 = this._a2FrameV1[fi];
                float du = Math.Maxf(0.0001f, u1 - u0);
                float dv = Math.Maxf(0.0001f, v1 - v0);
                float boxX = cardX + 3.0f;
                float boxY = cardY + 14.0f;
                float boxW = Math.Maxf(8.0f, cardW - 6.0f);
                float boxH = Math.Maxf(12.0f, cardH - 29.0f);
                float aspect = du / dv;
                if (this._a2AtlasW > 0 && this._a2AtlasH > 0) {
                    aspect = (du * (float)this._a2AtlasW) / Math.Maxf(1.0f, dv * (float)this._a2AtlasH);
                }
                float dw = boxW;
                float dh = dw / Math.Maxf(0.1f, aspect);
                if (dh > boxH) {
                    dh = boxH;
                    dw = dh * Math.Maxf(0.1f, aspect);
                }
                float fx = boxX + (boxW - dw) * 0.5f;
                float fy = boxY + (boxH - dh) * 0.5f;
                float atlasDrawW = dw / du;
                float atlasDrawH = dh / dv;
                dc.PushClip(fx, fy, dw, dh);
                dc.DrawImage(fUri, fx - u0 * atlasDrawW, fy - v0 * atlasDrawH, atlasDrawW, atlasDrawH, 4294967295u);
                dc.PopClip();
            }

            if (cardW >= 32.0f && this._a2FrameSliceNames[fi].Length > 0) {
                dc.PushClip(cardX + 2.0f, cardY + cardH - 14.0f, cardW - 4.0f, 13.0f);
                dc.DrawText(this._a2FrameSliceNames[fi], cardX + 2.0f, cardY + cardH - 14.0f, cardW - 4.0f, 13.0f, "", 9.0f, txtCol, HorizontalAlignment.Center, VerticalAlignment.Center);
                dc.PopClip();
            }
        }

        if (this._a2DraggingFrameIdx >= 0 && this._a2FrameDragMoved && this._a2DropTargetFrameIdx >= 0 && this._aDropInsertXValid()) {
            int ti = this._a2DropTargetFrameIdx;
            float gx = 0.0f;
            if (ti < nFrames) {
                float seamT = (ti > this._a2DraggingFrameIdx)
                    ? (this._a2FrameStartSec[ti] + this._a2FrameDurSec[ti])
                    : this._a2FrameStartSec[ti];
                gx = this.AnimTimelineTimeToX(seamT, labelW, timelineW);
            } else {
                gx = this.AnimTimelineTimeToX(this._animDuration, labelW, timelineW);
            }
            dc.DrawLine(gx, rulerH + 2.0f, gx, rulerH + frameRowH - 2.0f, accCol, 2.5f);
        }
        dc.PopClip();

        // 2..6 Color-Coded Collapsible Sub-Track Groups
        if (this._a2SubTracksExpanded) {
            float curY = rulerH + frameRowH;

            // Helper lambda style via inline group header draw
            // Group 2: Overlays & FX (Purple)
            if (curY < h) {
                dc.FillRect(0.0f, curY, w, grpHdrH, rowAlt);
                dc.FillRect(0.0f, curY, 3.0f, grpHdrH, ovStroke);
                dc.DrawLine(0.0f, curY + grpHdrH, w, curY + grpHdrH, gridCol, 1.0f);
                dc.DrawText((this._a2GroupOverlaysOpen ? "▾ " : "▸ ") + this.LocText("HdrTrackOverlays", "Overlays & FX"),
                    8.0f, curY, labelW - 14.0f, grpHdrH, "", 10.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                if (!this._a2GroupOverlaysOpen && this._a2OvNames.Length > 0) {
                    dc.PushClip(labelW, curY, Math.Maxf(20.0f, w - labelW), grpHdrH);
                    for (int oi = 0; oi < this._a2OvNames.Length; oi += 1) {
                        float x0 = this.AnimTimelineTimeToX(this._a2OvStartSec[oi], labelW, timelineW);
                        float x1 = this.AnimTimelineTimeToX(this._a2OvEndSec[oi], labelW, timelineW);
                        float bw = Math.Maxf(22.0f, x1 - x0 - 2.0f);
                        dc.FillRect(x0 + 1.0f, curY + 3.0f, bw, grpHdrH - 6.0f, ovCol);
                        if (bw >= 34.0f) { dc.DrawText("✦ " + this._a2OvNames[oi], x0 + 5.0f, curY + 2.0f, bw - 8.0f, grpHdrH - 4.0f, "", 9.0f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center); }
                    }
                    dc.PopClip();
                }
                curY += grpHdrH;
            }
            if (this._a2GroupOverlaysOpen) {
                for (int oi = 0; oi < this._a2OvNames.Length && curY < h; oi += 1) {
                    dc.FillRect(0.0f, curY, w, laneH, panelCol);
                    dc.DrawLine(0.0f, curY + laneH, w, curY + laneH, gridCol, 1.0f);
                    dc.DrawText("  ✦ " + this._a2OvNames[oi], 8.0f, curY, labelW - 14.0f, laneH, "", 10.0f, ovStroke, HorizontalAlignment.Left, VerticalAlignment.Center);
                    dc.PushClip(labelW, curY, Math.Maxf(20.0f, w - labelW), laneH);
                    float x0 = this.AnimTimelineTimeToX(this._a2OvStartSec[oi], labelW, timelineW);
                    float x1 = this.AnimTimelineTimeToX(this._a2OvEndSec[oi], labelW, timelineW);
                    float bw = Math.Maxf(24.0f, x1 - x0 - 2.0f);
                    dc.FillRect(x0 + 1.0f, curY + 2.0f, bw, laneH - 4.0f, ovCol);
                    dc.StrokeRect(x0 + 1.0f, curY + 2.0f, bw, laneH - 4.0f, ovStroke, 1.0f);
                    if (bw >= 36.0f) {
                        dc.DrawText("✦ " + this._a2OvNames[oi], x0 + 6.0f, curY + 1.0f, bw - 10.0f, laneH - 2.0f, "", 9.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                    }
                    dc.PopClip();
                    curY += laneH;
                }
            }

            // Group 3: Sockets (Blue continuous bars + diamond keyframes)
            string[] uniqSocks = this.Anim2dUniqueSocketNames();
            if (curY < h) {
                dc.FillRect(0.0f, curY, w, grpHdrH, rowAlt);
                dc.FillRect(0.0f, curY, 3.0f, grpHdrH, sockKeyCol);
                dc.DrawLine(0.0f, curY + grpHdrH, w, curY + grpHdrH, gridCol, 1.0f);
                dc.DrawText((this._a2GroupSocketsOpen ? "▾ " : "▸ ") + this.LocText("HdrSubTrackSocket", "Sockets"),
                    8.0f, curY, labelW - 14.0f, grpHdrH, "", 10.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                curY += grpHdrH;
            }
            if (this._a2GroupSocketsOpen) {
                for (int ui = 0; ui < uniqSocks.Length && curY < h; ui += 1) {
                    string sname = uniqSocks[ui];
                    dc.FillRect(0.0f, curY, w, laneH, panelCol);
                    dc.DrawLine(0.0f, curY + laneH, w, curY + laneH, gridCol, 1.0f);
                    dc.DrawText("  ⚓ " + sname, 8.0f, curY, labelW - 14.0f, laneH, "", 10.0f, sockKeyCol, HorizontalAlignment.Left, VerticalAlignment.Center);

                    float minT = 99999.0f;
                    float maxT = 0.0f;
                    for (int si = 0; si < this._a2SockNames.Length; si += 1) {
                        if (this._a2SockNames[si] == sname) {
                            if (this._a2SockStartSec[si] < minT) { minT = this._a2SockStartSec[si]; }
                            float endT = this._a2SockStartSec[si] + this._a2SockDurSec[si];
                            if (endT > maxT) { maxT = endT; }
                        }
                    }
                    dc.PushClip(labelW, curY, Math.Maxf(20.0f, w - labelW), laneH);
                    if (maxT > minT) {
                        float x0 = this.AnimTimelineTimeToX(minT, labelW, timelineW);
                        float x1 = this.AnimTimelineTimeToX(maxT, labelW, timelineW);
                        float bw = Math.Maxf(20.0f, x1 - x0 - 2.0f);
                        dc.FillRect(x0 + 1.0f, curY + 2.0f, bw, laneH - 4.0f, sockBarCol);
                        dc.StrokeRect(x0 + 1.0f, curY + 2.0f, bw, laneH - 4.0f, sockBorderCol, 1.0f);
                        if (bw >= 36.0f) {
                            dc.DrawText(sname, x0 + 6.0f, curY + 1.0f, bw - 10.0f, laneH - 2.0f, "", 9.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                        }
                    }
                    for (int si = 0; si < this._a2SockNames.Length; si += 1) {
                        if (this._a2SockNames[si] == sname) {
                            float sx = this.AnimTimelineTimeToX(this._a2SockStartSec[si], labelW, timelineW);
                            float sy = curY + laneH * 0.5f;
                            dc.DrawLine(sx, sy - 3.5f, sx + 3.5f, sy, sockKeyCol, 1.6f);
                            dc.DrawLine(sx + 3.5f, sy, sx, sy + 3.5f, sockKeyCol, 1.6f);
                            dc.DrawLine(sx, sy + 3.5f, sx - 3.5f, sy, sockKeyCol, 1.6f);
                            dc.DrawLine(sx - 3.5f, sy, sx, sy - 3.5f, sockKeyCol, 1.6f);
                        }
                    }
                    dc.PopClip();
                    curY += laneH;
                }
            }

            // Group 4: Hitboxes (Red Hurtbox / Green Hitbox / Amber Trigger)
            if (curY < h) {
                dc.FillRect(0.0f, curY, w, grpHdrH, rowAlt);
                dc.FillRect(0.0f, curY, 3.0f, grpHdrH, hitCol);
                dc.DrawLine(0.0f, curY + grpHdrH, w, curY + grpHdrH, gridCol, 1.0f);
                dc.DrawText((this._a2GroupHitboxesOpen ? "▾ " : "▸ ") + this.LocText("HdrSubTrackHitbox", "Hitboxes"),
                    8.0f, curY, labelW - 14.0f, grpHdrH, "", 10.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                curY += grpHdrH;
            }
            if (this._a2GroupHitboxesOpen) {
                for (int ci = 0; ci < this._a2ColNames.Length && curY < h; ci += 1) {
                    int role = this._a2ColRoles[ci];
                    uint barCol = (role == 1) ? hitCol : (role == 0 ? hurtCol : trigCol);
                    dc.FillRect(0.0f, curY, w, laneH, panelCol);
                    dc.DrawLine(0.0f, curY + laneH, w, curY + laneH, gridCol, 1.0f);
                    dc.DrawText("  ■ " + this._a2ColNames[ci], 8.0f, curY, labelW - 14.0f, laneH, "", 10.0f, barCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                    dc.PushClip(labelW, curY, Math.Maxf(20.0f, w - labelW), laneH);
                    float cx0 = this.AnimTimelineTimeToX(this._a2ColStartSec[ci], labelW, timelineW);
                    float cx1 = this.AnimTimelineTimeToX(this._a2ColEndSec[ci], labelW, timelineW);
                    float bw = Math.Maxf(18.0f, cx1 - cx0 - 2.0f);
                    dc.FillRect(cx0 + 1.0f, curY + 2.0f, bw, laneH - 4.0f, barCol);
                    if (bw >= 36.0f) {
                        dc.DrawText(this._a2ColNames[ci], cx0 + 6.0f, curY + 1.0f, bw - 10.0f, laneH - 2.0f, "", 9.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                    }
                    dc.PopClip();
                    curY += laneH;
                }
            }

            // Group 5: Events (Amber lane + Diamond Markers)
            if (curY < h) {
                dc.FillRect(0.0f, curY, w, grpHdrH, rowAlt);
                dc.FillRect(0.0f, curY, 3.0f, grpHdrH, evCol);
                dc.DrawLine(0.0f, curY + grpHdrH, w, curY + grpHdrH, gridCol, 1.0f);
                dc.DrawText((this._a2GroupEventsOpen ? "▾ " : "▸ ") + this.LocText("HdrSubTrackEvent", "Events"),
                    8.0f, curY, labelW - 14.0f, grpHdrH, "", 10.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                dc.PushClip(labelW, curY, Math.Maxf(20.0f, w - labelW), grpHdrH);
                for (int ei = 0; ei < this._aEvTimes.Length; ei += 1) {
                    float ex = this.AnimTimelineTimeToX(this._aEvTimes[ei], labelW, timelineW);
                    float ey = curY + grpHdrH * 0.5f;
                    dc.DrawLine(ex, ey - 4.0f, ex + 4.0f, ey, evCol, 1.8f);
                    dc.DrawLine(ex + 4.0f, ey, ex, ey + 4.0f, evCol, 1.8f);
                    dc.DrawLine(ex, ey + 4.0f, ex - 4.0f, ey, evCol, 1.8f);
                    dc.DrawLine(ex - 4.0f, ey, ex, ey - 4.0f, evCol, 1.8f);
                    if (ei < this._aEvNames.Length && this._aEvNames[ei].Length > 0) {
                        dc.DrawText(this._aEvNames[ei], ex + 7.0f, curY + 1.0f, 96.0f, grpHdrH - 2.0f, "", 9.5f, evCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                    }
                }
                dc.PopClip();
                curY += grpHdrH;
            }

            // Group 6: Scripts (Green action pills: </> PlaySound(), </> SetVelocity())
            if (curY < h) {
                dc.FillRect(0.0f, curY, w, grpHdrH + 2.0f, panelCol);
                dc.FillRect(0.0f, curY, 3.0f, grpHdrH + 2.0f, scriptFillCol);
                dc.DrawLine(0.0f, curY + grpHdrH + 2.0f, w, curY + grpHdrH + 2.0f, gridCol, 1.0f);
                dc.DrawText((this._a2GroupScriptsOpen ? "▾ " : "▸ ") + this.LocText("HdrSubTrackScripts", "Scripts"),
                    8.0f, curY, labelW - 14.0f, grpHdrH + 2.0f, "", 10.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                dc.PushClip(labelW, curY, Math.Maxf(20.0f, w - labelW), grpHdrH + 2.0f);
                for (int sai = 0; sai < this._a2SaTimeSec.Length; sai += 1) {
                    float sx = this.AnimTimelineTimeToX(this._a2SaTimeSec[sai], labelW, timelineW);
                    string pillTxt = "</> " + this._a2SaPills[sai];
                    float pw = Math.Maxf(72.0f, (float)pillTxt.Length * 6.2f + 12.0f);
                    dc.FillRect(sx, curY + 2.0f, pw, grpHdrH - 2.0f, scriptFillCol);
                    dc.DrawText(pillTxt, sx + 5.0f, curY + 2.0f, pw - 8.0f, grpHdrH - 2.0f, "", 9.5f, txtPriCol, HorizontalAlignment.Left, VerticalAlignment.Center);
                }
                dc.PopClip();
            }
        }

        // Playhead & Ruler Event Badges
        dc.PushClip(labelW, 0.0f, Math.Maxf(20.0f, w - labelW), h);
        for (int ei = 0; ei < this._aEvTimes.Length; ei += 1) {
            float ex = this.AnimTimelineTimeToX(this._aEvTimes[ei], labelW, timelineW);
            dc.DrawLine(ex, 2.0f, ex, rulerH, evCol, 1.5f);
            dc.FillRect(ex - 3.0f, 3.0f, 6.0f, 6.0f, evCol);
        }
        float phX = this.AnimTimelineTimeToX(this._animCurTime, labelW, timelineW);
        dc.DrawLine(phX, 0.0f, phX, h, phCol, 2.0f);
        dc.FillRect(phX - 4.0f, 0.0f, 8.0f, 6.0f, phCol);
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

    public bool HasInspectorPathPrefix(string prefix) {
        if (prefix == null || this._inspPathCache == null) { return false; }
        for (int i = 0; i < this._inspPathCache.Length; i += 1) {
            string p = this._inspPathCache[i];
            if (p != null && p.Contains(prefix)) { return true; }
        }
        return false;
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
        float labelW = 148.0f;
        float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
        float rulerH = 22.0f;
        float frameRowH = 68.0f;
        float grpHdrH = 20.0f;
        float laneH = 19.0f;

        if (lx >= 4.0f && lx <= 104.0f && ly >= rulerH + 36.0f && ly <= rulerH + 62.0f) {
            this._a2SubTracksExpanded = !this._a2SubTracksExpanded;
            this._animTimelineDopeCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }

        if (ly <= rulerH || KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt())) {
            this._aTimelineScrubbing = true;
            this._a2DraggingFrameIdx = -1;
            this.DispatchAnimScrub(lx);
            e.Handled = true;
            return;
        }

        if (ly > rulerH && ly <= rulerH + frameRowH && lx > labelW) {
            int hitFi = -1;
            for (int fi = 0; fi < this._a2FrameStartSec.Length && fi < this._a2FrameDurSec.Length; fi += 1) {
                float x0 = this.AnimTimelineTimeToX(this._a2FrameStartSec[fi], labelW, timelineW);
                float x1 = this.AnimTimelineTimeToX(this._a2FrameStartSec[fi] + this._a2FrameDurSec[fi], labelW, timelineW);
                if (lx >= x0 && lx <= x1) {
                    hitFi = fi;
                    break;
                }
            }
            if (hitFi >= 0) {
                for (int si = 0; si < this._a2FrameSelected.Length; si += 1) {
                    this._a2FrameSelected[si] = (si == hitFi);
                }
                this._a2DraggingFrameIdx = hitFi;
                this._a2DropTargetFrameIdx = hitFi;
                this._a2FrameDragMoved = false;
                this._a2DragStartX = lx;
                this.DispatchCommand("seq_select_keys", this.EncodePayloadPair("extra.keys", "0:" + EditorMath.IntToStr(hitFi)));
                float scrubT = this._a2FrameStartSec[hitFi] + 0.0005f;
                this._animCurTime = scrubT;
                this.DispatchCommand("motion_scrub", this.EncodePayloadPair("extra.timeSec", this.FloatToStr(scrubT)));
                this._animTimelineDopeCanvas.InvalidateDraw();
                e.Handled = true;
                return;
            }
        }

        // Sub-track group header collapse & overlay/event hit-test
        if (this._a2SubTracksExpanded && ly > rulerH + frameRowH) {
            float curY = rulerH + frameRowH;
            // Overlays group
            if (ly >= curY && ly < curY + grpHdrH && lx <= labelW) {
                this._a2GroupOverlaysOpen = !this._a2GroupOverlaysOpen;
                this._animTimelineDopeCanvas.InvalidateDraw();
                e.Handled = true;
                return;
            }
            curY += grpHdrH;
            if (this._a2GroupOverlaysOpen) {
                for (int oi = 0; oi < this._a2OvNames.Length; oi += 1) {
                    if (ly >= curY && ly < curY + laneH && lx > labelW) {
                        this.DispatchCommand("anim2d_select_overlay", this.EncodePayloadPair("extra.overlayIndex", EditorMath.IntToStr(this._a2OvIdx[oi])));
                        e.Handled = true;
                        return;
                    }
                    curY += laneH;
                }
            }
            // Sockets group
            string[] uniqSocks = this.Anim2dUniqueSocketNames();
            if (ly >= curY && ly < curY + grpHdrH && lx <= labelW) {
                this._a2GroupSocketsOpen = !this._a2GroupSocketsOpen;
                this._animTimelineDopeCanvas.InvalidateDraw();
                e.Handled = true;
                return;
            }
            curY += grpHdrH + (this._a2GroupSocketsOpen ? (float)uniqSocks.Length * laneH : 0.0f);
            // Hitboxes group
            if (ly >= curY && ly < curY + grpHdrH && lx <= labelW) {
                this._a2GroupHitboxesOpen = !this._a2GroupHitboxesOpen;
                this._animTimelineDopeCanvas.InvalidateDraw();
                e.Handled = true;
                return;
            }
            curY += grpHdrH + (this._a2GroupHitboxesOpen ? (float)this._a2ColNames.Length * laneH : 0.0f);
            // Events group
            if (ly >= curY && ly < curY + grpHdrH) {
                if (lx <= labelW) {
                    this._a2GroupEventsOpen = !this._a2GroupEventsOpen;
                    this._animTimelineDopeCanvas.InvalidateDraw();
                    e.Handled = true;
                    return;
                }
                for (int ei = 0; ei < this._aEvTimes.Length; ei += 1) {
                    float ex = this.AnimTimelineTimeToX(this._aEvTimes[ei], labelW, timelineW);
                    if (Math.Absf(lx - ex) <= 10.0f) {
                        this.DispatchCommand("anim2d_select_event", this.EncodePayloadPair("extra.eventIndex", EditorMath.IntToStr(ei)));
                    }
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
        if (ParseUtil.IsValidHandle(this._animTimelineDopeCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, e.X, e.Y, 0);
        }
        if (this._a2DraggingFrameIdx >= 0) {
            if (!this._a2FrameDragMoved && Math.Absf(lx - this._a2DragStartX) < 6.0f) {
                e.Handled = true;
                return;
            }
            this._a2FrameDragMoved = true;
            float w = this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
            float labelW = 148.0f;
            float timelineW = Math.Maxf(40.0f, w - labelW - 14.0f);
            float t = this.AnimTimelineXToTime(lx, labelW, timelineW);
            int targetIdx = 0;
            for (int fi = 0; fi < this._a2FrameStartSec.Length && fi < this._a2FrameDurSec.Length; fi += 1) {
                float midT = this._a2FrameStartSec[fi] + this._a2FrameDurSec[fi] * 0.5f;
                if (t > midT) {
                    targetIdx = fi + 1;
                }
            }
            int maxIdx = this._a2FrameSliceNames.Length > 0 ? (this._a2FrameSliceNames.Length - 1) : 0;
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
        if (this._a2DraggingFrameIdx >= 0 && this._a2FrameDragMoved && this._a2DropTargetFrameIdx >= 0 && this._a2DropTargetFrameIdx != this._a2DraggingFrameIdx) {
            string enc = this.EncodePayloadPair("extra.fromIndex", EditorMath.IntToStr(this._a2DraggingFrameIdx))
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
    // Anim2D Left Sidebar: Godot 4 Part Tree + Clips/Layers + Live Parameters
    // -------------------------------------------------------------------------
    internal Grid BuildAnim2dNavigatorHost() {
        var root = new Grid();
        root.Name = "Anim2dNavigatorRoot";
        root.SetRowDefinitions("32,*");
        root.Visibility = Visibility.Collapsed;

        // Row 0: Header
        var hdr = new Border();
        hdr.Padding = new Thickness(8.0f, 4.0f, 6.0f, 4.0f);
        hdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(hdr, "Theme.BgHeader");
        this.BindThemeBorder(hdr, "Theme.Border");
        UIElement.SetGridRow(hdr, 0);

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        hdrRow.ColumnSpacing = 4.0f;

        this._anim2dNavHeaderLabel = new TextBlock("2D Animation");
        this._anim2dNavHeaderLabel.FontSize = 11.5f;
        this._anim2dNavHeaderLabel.FontWeight = "SemiBold";
        this._anim2dNavHeaderLabel.VerticalAlignment = VerticalAlignment.Center;
        this._anim2dNavHeaderLabel.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(this._anim2dNavHeaderLabel, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._anim2dNavHeaderLabel, 0);

        var btnScript = this.MakeTinyButton(".rs", "Toggle Paired Behavior Script (.rs)", "Theme.BgInput", "Theme.AccentHover", "toggle_split_rs");
        btnScript.Height = 20.0f;
        UIElement.SetGridColumn(btnScript, 1);

        hdrRow.AddChild(this._anim2dNavHeaderLabel);
        hdrRow.AddChild(btnScript);
        hdr.Child = hdrRow;

        // Row 1: Scrollable Godot 4 Part Tree (full height, clean single hierarchy)
        var scroll = new ScrollViewer();
        scroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(scroll, 1);

        this._anim2dNavBody = new StackPanel();
        this._anim2dNavBody.Orientation = Orientation.Vertical;
        this._anim2dNavBody.Spacing = 6.0f;
        this._anim2dNavBody.Margin = new Thickness(6.0f, 6.0f, 6.0f, 8.0f);
        scroll.Content = this._anim2dNavBody;

        root.AddChild(hdr);
        root.AddChild(scroll);
        this._anim2dNavHost = root;
        return root;
    }

    internal Button MakePartTreeRowButton(int indentPx, string iconKey, string title, string badgeText, string badgeColorTok, bool selected) {
        var b = new Button();
        b.Height = 23.0f;
        b.HorizontalAlignment = HorizontalAlignment.Stretch;
        b.HorizontalContentAlignment = HorizontalAlignment.Left;
        b.Padding = new Thickness((float)indentPx + 4.0f, 0.0f, 4.0f, 0.0f);
        this.StyleActionToggleButton(b, selected);

        var row = new Grid();
        row.SetColumnDefinitions("Auto,*,Auto");
        row.ColumnSpacing = 5.0f;

        Path ic = this.MakeVectorIcon(iconKey, 12.0f, selected ? "Theme.AccentHover" : badgeColorTok);
        ic.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(ic, 0);

        var lbl = new TextBlock(title);
        lbl.FontSize = 11.0f;
        lbl.FontWeight = selected ? "SemiBold" : "Normal";
        lbl.VerticalAlignment = VerticalAlignment.Center;
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(lbl, selected ? "Theme.TextPrimary" : "Theme.TextSecondary");
        UIElement.SetGridColumn(lbl, 1);

        row.AddChild(ic);
        row.AddChild(lbl);

        if (badgeText != null && badgeText.Length > 0) {
            var tag = new TextBlock(badgeText);
            tag.FontSize = 9.5f;
            tag.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(tag, badgeColorTok);
            UIElement.SetGridColumn(tag, 2);
            row.AddChild(tag);
        }

        b.SetContent(row);
        return b;
    }

    internal void RebuildAnim2dNavigatorUi() {
        if (this._anim2dNavHeaderLabel != null) {
            this._anim2dNavHeaderLabel.Text = this._anim2dNavDocTitle.Length > 0 ? this._anim2dNavDocTitle : "2D Animation";
        }
        if (this._anim2dNavBody == null) { return; }
        this.ClearPanelChildrenSafely(this._anim2dNavBody);
        var self = this;

        // Godot 4 Free Node Tree (AnimatedSprite2D / Sprite2D / AnimationPlayer / AnimationTree / Collision2D / Socket2D)
        var ptHdrRow = new Grid();
        ptHdrRow.SetColumnDefinitions("*,Auto,Auto");
        ptHdrRow.ColumnSpacing = 3.0f;

        var ptHdrBtn = this.MakeTinyButton(
            (this._a2NavPartTreeOpen ? "▾ " : "▸ ") + "Node Tree (" + EditorMath.IntToStr(this._a2PartIdx.Length) + ")",
            "Collapse / Expand Scene Tree", "Theme.Transparent", "Theme.TextMuted", "");
        ptHdrBtn.Height = 20.0f;
        ptHdrBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
        ptHdrBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
        ptHdrBtn.FontWeight = "Bold";
        ptHdrBtn.Click += (object s, RoutedEventArgs e) => {
            self._a2NavPartTreeOpen = !self._a2NavPartTreeOpen;
            self.RebuildAnim2dNavigatorUi();
        };
        UIElement.SetGridColumn(ptHdrBtn, 0);

        this._a2BtnAddPart = this.MakeTinyButton("+ Node", "Add Godot 2D Node (AnimatedSprite2D / Sprite2D / AnimationPlayer / AnimationTree / Collision2D / Socket2D)", "Theme.AccentSubtle", "Theme.AccentHover", "");
        this._a2BtnAddPart.Height = 19.0f;
        this._a2BtnAddPart.Click += (object s, RoutedEventArgs e) => {
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            MenuItem mAnimSp = self.MakeMenuAction("AnimatedSprite2D", "", "");
            mAnimSp.Click += (object ms, RoutedEventArgs me) => { self.DispatchCommand("anim2d_add_part", self.EncodePayloadPair("extra.kind", "AnimatedSprite2D")); };
            MenuItem mSp = self.MakeMenuAction("Sprite2D", "", "");
            mSp.Click += (object ms, RoutedEventArgs me) => { self.DispatchCommand("anim2d_add_part", self.EncodePayloadPair("extra.kind", "Sprite2D")); };
            MenuItem mAp = self.MakeMenuAction("AnimationPlayer", "", "");
            mAp.Click += (object ms, RoutedEventArgs me) => { self.DispatchCommand("anim2d_add_part", self.EncodePayloadPair("extra.kind", "AnimationPlayer")); };
            MenuItem mAt = self.MakeMenuAction("AnimationTree", "", "");
            mAt.Click += (object ms, RoutedEventArgs me) => { self.DispatchCommand("anim2d_add_part", self.EncodePayloadPair("extra.kind", "AnimationTree")); };
            MenuItem mCol = self.MakeMenuAction("Collision2D", "", "");
            mCol.Click += (object ms, RoutedEventArgs me) => { self.DispatchCommand("anim2d_add_part", self.EncodePayloadPair("extra.kind", "Collision2D")); };
            MenuItem mSock = self.MakeMenuAction("Socket2D", "", "");
            mSock.Click += (object ms, RoutedEventArgs me) => { self.DispatchCommand("anim2d_add_part", self.EncodePayloadPair("extra.kind", "Socket2D")); };
            cm.AddItem(mAnimSp);
            cm.AddItem(mSp);
            cm.AddItem(mAp);
            cm.AddItem(mAt);
            cm.AddItem(mCol);
            cm.AddItem(mSock);
            self._a2PartAddMenu = cm;
            cm.PlacementTarget = self._a2BtnAddPart;
            cm.IsOpen = true;
        };
        UIElement.SetGridColumn(this._a2BtnAddPart, 1);

        var delPartBtn = this.MakeTinyButton("-", "Remove Selected Node", "Theme.BgInput", "Theme.Danger", "");
        delPartBtn.Width = 20.0f;
        delPartBtn.Height = 19.0f;
        delPartBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_remove_part", "");
        };
        UIElement.SetGridColumn(delPartBtn, 2);

        ptHdrRow.AddChild(ptHdrBtn);
        ptHdrRow.AddChild(this._a2BtnAddPart);
        ptHdrRow.AddChild(delPartBtn);
        this._anim2dNavBody.AddChild(ptHdrRow);

        if (this._a2NavPartTreeOpen) {
            var treeCard = new Border();
            treeCard.CornerRadius = new CornerRadius(5.0f);
            treeCard.BorderThickness = new Thickness(1.0f);
            treeCard.Padding = new Thickness(4.0f);
            this.BindThemeBackground(treeCard, "Theme.BgCard");
            this.BindThemeBorder(treeCard, "Theme.Border");

            var treeStack = new StackPanel();
            treeStack.Orientation = Orientation.Vertical;
            treeStack.Spacing = 2.0f;

            for (int pi = 0; pi < this._a2PartIdx.Length; pi += 1) {
                int capIdx = this._a2PartIdx[pi];
                int capParent = this._a2PartParentIdx[pi];
                string pname = this._a2PartNames[pi];
                string pkind = this._a2PartKinds[pi];
                bool pvis = this._a2PartVisible[pi];
                bool psel = this._a2PartSel[pi];

                int depth = 0;
                int curPar = capParent;
                for (int d = 0; d < this._a2PartIdx.Length && curPar >= 0; d += 1) {
                    depth += 1;
                    int nextPar = -1;
                    for (int sj = 0; sj < this._a2PartIdx.Length; sj += 1) {
                        if (this._a2PartIdx[sj] == curPar) {
                            nextPar = this._a2PartParentIdx[sj];
                            break;
                        }
                    }
                    curPar = nextPar;
                }
                int indent = depth * 12;

                string iconKey = "sprite";
                string colTok = "Theme.AccentHover";
                if (pkind == "ActorRoot" || pkind == "Root") { iconKey = "scene"; colTok = "Theme.Info"; }
                else if (pkind == "AnimationPlayer") { iconKey = "play"; colTok = "Theme.Success"; }
                else if (pkind == "AnimationTree") { iconKey = "graph"; colTok = "Theme.Purple"; }
                else if (pkind == "Collision2D" || pkind == "Hitbox") { iconKey = "collider_2d"; colTok = "Theme.Warning"; }
                else if (pkind == "Socket2D" || pkind == "Socket") { iconKey = "gizmo_move"; colTok = "Theme.Info"; }

                var rGrid = new Grid();
                rGrid.SetColumnDefinitions("*,Auto,Auto");
                rGrid.ColumnSpacing = 2.0f;

                var rowBtn = this.MakePartTreeRowButton(indent, iconKey, pname, pkind, colTok, psel);
                rowBtn.Click += (object s, RoutedEventArgs e) => {
                    self._a2SelectedPartKey = pname;
                    string enc = self.EncodePayloadPair("extra.partIndex", EditorMath.IntToStr(capIdx))
                               + self.EncodePayloadPair("extra.kind", pkind);
                    self.DispatchCommand("anim2d_select_part", enc);
                    if (pkind == "AnimatedSprite2D" || pkind == "AnimatedSprite" || pkind == "Sprite2D" || pkind == "Sprite") {
                        self.SelectAnim2dBottomTab("spriteframes");
                    } else if (pkind == "AnimationPlayer") {
                        self.SelectAnim2dBottomTab("player");
                    } else if (pkind == "AnimationTree") {
                        self.SelectAnim2dBottomTab("tree");
                    }
                };
                UIElement.SetGridColumn(rowBtn, 0);

                var eyeBtn = this.MakeTinyButton(pvis ? "●" : "○", "Toggle Node Visibility", "Theme.Transparent", pvis ? "Theme.TextSecondary" : "Theme.TextMuted", "");
                eyeBtn.Width = 20.0f;
                eyeBtn.Height = 20.0f;
                eyeBtn.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("anim2d_toggle_part_visible", self.EncodePayloadPair("extra.partIndex", EditorMath.IntToStr(capIdx)));
                };
                UIElement.SetGridColumn(eyeBtn, 1);

                if (this._renamingMotionNodeId == capIdx) {
                    rGrid.AddChild(this.BuildMotionNodeRenameBox(capIdx, pname));
                } else {
                    rGrid.AddChild(rowBtn);
                }
                rGrid.AddChild(eyeBtn);
                var actions = this.MakeTinyButton("⋯", "Node actions", "Theme.Transparent", "Theme.TextSecondary", "");
                UIElement.SetGridColumn(actions, 2);
                actions.Click += (object s, RoutedEventArgs e) => {
                    self.OpenAnim2dNodeActions(actions, capIdx, capParent);
                };
                rGrid.AddChild(actions);
                treeStack.AddChild(rGrid);
            }

            treeCard.Child = treeStack;
            this._anim2dNavBody.AddChild(treeCard);
        }
    }

    internal void OpenAnim2dNodeActions(Button anchor, int nodeIndex, int parentIndex) {
        var self = this;
        var menu = new ContextMenu();
        var rename = this.MakeMenuAction("Rename", "", "");
        rename.Click += (object s, RoutedEventArgs e) => { self.BeginMotionNodeRename(nodeIndex); };
        menu.AddItem(rename);
        if (parentIndex >= 0) {
            var move = this.MakeStudioSubmenuItem("scene", "Move under", "Theme.TextSecondary");
            for (int i = 0; i < this._a2PartIdx.Length; i += 1) {
                int nextParent = this._a2PartIdx[i];
                if (nextParent == parentIndex || this.IsMotionNodeOrDescendant(nodeIndex, nextParent)) { continue; }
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
        menu.PlacementTarget = anchor;
        menu.IsOpen = true;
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
        bar.Height = 30.0f;
        bar.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        bar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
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
        this._btnA2TabFullscreenTree.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_set_edit_mode", self.EncodePayloadPair("textPayload", "statemachine"));
        };

        rightBtns.AddChild(this._btnA2PinDock);
        rightBtns.AddChild(this._btnA2TabFullscreenTree);

        row.AddChild(tabs);
        row.AddChild(this._a2BottomTabMetaText);
        row.AddChild(rightBtns);
        bar.Child = row;
        this._anim2dBottomTabBar = bar;
        return bar;
    }

    internal void RefreshAnim2dBottomTabsChrome() {
        if (this._anim2dBottomTabBar == null) { return; }
        bool isA2 = (this._activeStageDocKind == "motion") && this._motionAnim2dActive;
        bool isSceneAnim = (this._activeStageDocKind == "scene") && (this._sceneAnimEntityId > 0);
        bool isSmStage = isA2 && (this._motionStageMode == "statemachine" || this._anim2dCanvasKind == "tree" || this._anim2dCanvasKind == "blendspace2d");
        this._anim2dBottomTabBar.Visibility = ((isA2 || isSceneAnim) && !isSmStage) ? Visibility.Visible : Visibility.Collapsed;
        if ((!isA2 && !isSceneAnim) || isSmStage) { return; }

        if (this._btnA2TabSpriteFrames != null) {
            bool act = this._a2BottomTab == "spriteframes";
            this.StyleActionToggleButton(this._btnA2TabSpriteFrames, act);
            this.SetDualIconButtonContent(this._btnA2TabSpriteFrames, "sprite", "TabA2SpriteFrames", "SpriteFrames", "Theme.AccentHover", act ? "Theme.TextPrimary" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnA2TabAnimPlayer != null) {
            bool act = this._a2BottomTab == "player";
            this.StyleActionToggleButton(this._btnA2TabAnimPlayer, act);
            this.SetDualIconButtonContent(this._btnA2TabAnimPlayer, "play", "TabA2AnimPlayer", "AnimationPlayer", "Theme.Success", act ? "Theme.TextPrimary" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnA2TabAnimTree != null) {
            bool act = this._a2BottomTab == "tree";
            this.StyleActionToggleButton(this._btnA2TabAnimTree, act);
            this.SetDualIconButtonContent(this._btnA2TabAnimTree, "graph", "TabA2AnimTree", "AnimationTree", "Theme.Purple", act ? "Theme.TextPrimary" : "Theme.TextSecondary", 11.5f);
        }
        if (this._btnA2PinDock != null) {
            this._btnA2PinDock.Visibility = isSceneAnim ? Visibility.Visible : Visibility.Collapsed;
            this.StyleActionToggleButton(this._btnA2PinDock, this._sceneAnimPinned);
            this._btnA2PinDock.SetContent(this._sceneAnimPinned ? "Pinned" : "Pin");
        }
        if (this._a2BottomTabMetaText != null) {
            if (isSceneAnim) {
                string tname = this._a2BottomTab == "spriteframes" ? "SpriteFrames" : (this._a2BottomTab == "tree" ? "AnimationTree" : "AnimationPlayer");
                this._a2BottomTabMetaText.Text = tname + ": " + this._sceneAnimNodeName + (this._sceneAnimCurAnim.Length > 0 ? (" · " + this._sceneAnimCurAnim) : "");
            } else {
                string clipLbl = this.FormatClipDisplayLabel(this._mSmActiveClipIdx, "Clip");
                string partLbl = this._a2SelectedPartKey.Length > 0 ? this._a2SelectedPartKey : this._anim2dNavActorName;
                this._a2BottomTabMetaText.Text = partLbl + "  ·  " + clipLbl + "  ·  Dir " + EditorMath.IntToStr(this._motionAnim2dDir32);
            }
        }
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
                string maskLbl = (capLi == 0) ? "Mask: [ActorRoot, Body, Sockets]" : "Mask: [Overlays / FX, Hitboxes]";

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

    // 32-Direction Interactive Compass Popup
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

        var title = new TextBlock("32-Direction Compass (SCV / Tank)");
        title.FontSize = 11.0f;
        title.FontWeight = "SemiBold";
        title.HorizontalAlignment = HorizontalAlignment.Center;
        this.BindThemeForeground(title, "Theme.TextPrimary");

        this._anim2dCompassCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnim2dCompass(dc);
        });
        this._anim2dCompassCanvas.Width = 176.0f;
        this._anim2dCompassCanvas.Height = 176.0f;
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
        float cx = 88.0f;
        float cy = 88.0f;
        float rOuter = 66.0f;
        uint bgCol = this.ThemeRgba("Theme.BgDeep", 255u);
        uint ringCol = this.ThemeRgba("Theme.Border", 200u);
        uint tickCol = this.ThemeRgba("Theme.TextMuted", 170u);
        uint accCol = this.ThemeRgba("Theme.Accent", 255u);
        uint txtPri = this.ThemeRgba("Theme.TextPrimary", 255u);

        dc.FillRect(0.0f, 0.0f, 176.0f, 176.0f, bgCol);
        dc.StrokeEllipse(cx, cy, rOuter, rOuter, ringCol, 1.5f);
        dc.StrokeEllipse(cx, cy, 24.0f, 24.0f, ringCol, 1.0f);

        for (int d = 0; d < 32; d += 1) {
            float rad = ((float)d / 32.0f) * 6.283185f - 1.570796f;
            float rx = Math.Cosf(rad);
            float ry = Math.Sinf(rad);
            float r0 = (d % 4 == 0) ? (rOuter - 12.0f) : (rOuter - 6.0f);
            bool isCur = (d == this._motionAnim2dDir32);
            dc.DrawLine(cx + rx * r0, cy + ry * r0, cx + rx * rOuter, cy + ry * rOuter,
                isCur ? accCol : tickCol, isCur ? 2.5f : ((d % 4 == 0) ? 1.5f : 1.0f));
            if (isCur) {
                dc.DrawLine(cx, cy, cx + rx * (rOuter - 4.0f), cy + ry * (rOuter - 4.0f), accCol, 2.2f);
                dc.FillEllipse(cx + rx * (rOuter - 4.0f), cy + ry * (rOuter - 4.0f), 4.5f, 4.5f, accCol, -1);
            }
        }
        dc.DrawText("N", cx - 10.0f, 2.0f, 20.0f, 14.0f, "", 10.0f, txtPri, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText("S", cx - 10.0f, 160.0f, 20.0f, 14.0f, "", 10.0f, txtPri, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText("W", 2.0f, cy - 8.0f, 16.0f, 16.0f, "", 10.0f, txtPri, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText("E", 158.0f, cy - 8.0f, 16.0f, 16.0f, "", 10.0f, txtPri, HorizontalAlignment.Center, VerticalAlignment.Center);
        dc.DrawText(EditorMath.IntToStr(this._motionAnim2dDir32), cx - 14.0f, cy - 10.0f, 28.0f, 20.0f, "", 12.0f, accCol, HorizontalAlignment.Center, VerticalAlignment.Center);
    }

    internal void OnAnim2dCompassClick(MouseButtonEventArgs e) {
        if (e == null || this._anim2dCompassCanvas == null) { return; }
        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._anim2dCompassCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._anim2dCompassCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._anim2dCompassCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float dx = lx - 88.0f;
        float dy = ly - 88.0f;
        float len = Math.Sqrtf(dx * dx + dy * dy);
        if (len < 4.0f) { return; }
        float nx = dx / len;
        float ny = dy / len;
        int bestDir = 0;
        float bestDot = -9.0f;
        for (int d = 0; d < 32; d += 1) {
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
