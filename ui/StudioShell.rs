module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

[Observable]
public class StudioLanguage : ObservableObject {
    private string _code = "en";
    private string _name = "English";
    private string _source = "Language-en.xaml";
    private string _flowDirection = "LeftToRight";

    public string Code {
        get { return this._code; }
        set { this.SetProperty(ref this._code, value, "Code"); }
    }

    public string Name {
        get { return this._name; }
        set { this.SetProperty(ref this._name, value, "Name"); }
    }

    public string Source {
        get { return this._source; }
        set { this.SetProperty(ref this._source, value, "Source"); }
    }

    public string FlowDirection {
        get { return this._flowDirection; }
        set { this.SetProperty(ref this._flowDirection, value, "FlowDirection"); }
    }

    public StudioLanguage() {}

    public StudioLanguage(string code, string name, string source, string flowDir) {
        this._code = code == null ? "en" : code;
        this._name = name == null ? "English" : name;
        this._source = source == null ? "Language-en.xaml" : source;
        this._flowDirection = flowDir == null ? "LeftToRight" : flowDir;
    }
}

[Observable]
public class StudioShellViewModel : ViewModelBase {
    private StudioLanguage _selectedLanguage = null;
    private ObservableList<StudioLanguage> _languages;

    public ObservableList<StudioLanguage> Languages { get { return this._languages; } }

    public StudioLanguage SelectedLanguage {
        get { return this._selectedLanguage; }
        set {
            if (this._selectedLanguage != value && value != null) {
                this._selectedLanguage = value;
                this.NotifyPropertyChanged("SelectedLanguage");
            }
        }
    }

    public StudioShellViewModel() {
        this._languages = new ObservableList<StudioLanguage>();
        this._languages.Add(new StudioLanguage("en", "English", "Language-en.xaml", "LeftToRight"));
        this._languages.Add(new StudioLanguage("zh", "简体中文", "Language-zh.xaml", "LeftToRight"));
        this._languages.Add(new StudioLanguage("jp", "日本語", "Language-jp.xaml", "LeftToRight"));
        this._languages.Add(new StudioLanguage("ar", "عربي", "Language-ar.xaml", "RightToLeft"));
        this._selectedLanguage = this._languages.Get(0);
    }

    public bool SelectLanguageByIndex(int index) {
        if (this._languages == null) { return false; }
        if (index >= 0 && index < this._languages.Count()) {
            this.SelectedLanguage = this._languages.Get(index);
            return true;
        }
        return false;
    }

    public bool SelectLanguageByCode(string code) {
        if (this._languages == null || code == null) { return false; }
        string target = code.Trim().ToLower();
        for (int i = 0; i < this._languages.Count(); i += 1) {
            StudioLanguage lang = this._languages.Get(i);
            if (lang != null && lang.Code == target) {
                this.SelectedLanguage = lang;
                return true;
            }
        }
        return false;
    }

    public void NextLanguage() {
        if (this._languages == null || this._languages.Count() == 0) { return; }
        int cur = this._languages.IndexOf(this._selectedLanguage);
        int next = (cur + 1) % this._languages.Count();
        this.SelectedLanguage = this._languages.Get(next);
    }
}

public class PluginHostUiProxy {
    private string _summary = "";
    public void SetSummary(string text) {
        this._summary = text == null ? "" : text;
    }
    public string GetPluginListSummary() {
        return this._summary;
    }
}

public partial class StudioShell : Window {
    public StudioShellViewModel _vm;
    public StudioShellViewModel VM { get { return this._vm; } }
    public PluginHostUiProxy PluginHostUi;

    // Viewports & overlays
    public ViewportSurface SceneViewport;
    public ViewportSurface GameViewport;
    public Grid GameViewportStage;
    public Border GameHudOverlayHost;
    public Border GameStatsHudOverlay;
    public TextBlock GameStatsHudText;
    public TextBlock GamePresetResolutionText;
    private Button _btnGamePreset;
    private Button _btnGameMute;
    private Button _btnGameStats;
    private Button _btnGameMaxOnPlay;
    private string _gamePresetLabel = "Free Aspect";
    private bool _gameMutedUi = false;
    private bool _gameStatsUi = false;
    private bool _gameMaxOnPlayUi = false;
    private bool _maximizedByPlay = false;
    private string _prePlayMaximizedPaneId = "";
    private UIElement _previewReturnFocus;
    private string _previewReturnPane = "";
    private bool _previewReturnPending = false;
    private int _preInlinePreviewSplitMode = -1;
    public Border CameraPipOverlay;
    public TextBlock CameraPipTitleText;
    public Image CameraPipImage;
    private Button _btnVpShading;
    private Button _btnVpGrid;
    private Button _btnVpColliders2D;
    private Button _btnVpCollidersAll;
    private Button _btnVpCamGizmos;
    private Button _btnVpLightGizmos;
    private Button _btnVpSpace;
    private Button _btnVpPivot;
    private Button _btnVpSurfaceSnap;
    private Button _btnVpSnapStep;
    private Button _btnVpFlySpeed;
    private Button _btnVpKeymap;
    public ContextMenu ViewportContextMenu;
    public Border TilemapToolStrip;
    private Button _btnTmOff;
    private Button _btnTmBrush;
    private Button _btnTmEraser;
    private Button _btnTmRect;
    private Button _btnTmFlood;
    private Button _btnTmEyedropper;
    private Button _btnTmTile1;
    private Button _btnTmTile2;
    private Button _btnTmPalette;
    private int _shadingMode = 0;
    private bool _oriCubeVisible = true;
    private float _oriR0 = 1.0f; private float _oriR1 = 0.0f; private float _oriR2 = 0.0f;
    private float _oriU0 = 0.0f; private float _oriU1 = 1.0f; private float _oriU2 = 0.0f;
    private float _oriF0 = 0.0f; private float _oriF1 = 0.0f; private float _oriF2 = 1.0f;
    private bool _marqueeVisible = false;
    private float _marqueeX0 = 0.0f;
    private float _marqueeY0 = 0.0f;
    private float _marqueeX1 = 0.0f;
    private float _marqueeY1 = 0.0f;
    private int _gizmoPivotMode = 0;
    private bool _surfaceSnapEnabled = false;
    private float _snapTranslateStep = 0.5f;
    private float _snapRotateStep = 15.0f;
    private float _snapScaleStep = 0.25f;
    private float _flySpeed = 8.0f;
    internal bool _selectToolOnly = false;

    // Code & XAML Editors
    public CodeEditorView CodeWorkbench;
    public StackPanel CodeTabStrip;
    public TextBlock CodeHoverStatusText;
    public Grid XamlSplitPane;
    public Border XamlLiveCanvasHost;
    public CustomDrawElement XamlAdornerCanvas;
    public CodeEditorView XamlCodeWorkbench;
    private Button _btnXamlSave;
    public bool _suppressXamlCaretEvents = false;
    private bool _xamlAdornerVisible = false;
    private int _xamlAdornerElemId = -1;
    private string _xamlAdornerTag = "";
    private float _xamlAdornerX = 0.0f;
    private float _xamlAdornerY = 0.0f;
    private float _xamlAdornerW = 0.0f;
    private float _xamlAdornerH = 0.0f;
    public int XamlAdornerDrawCount = 0;
    private Button _btnCodeComplete;
    private Button _btnCodeFormat;
    private Button _btnCodeSave;
    private string[] _scriptTabPaths;
    private string[] _scriptTabTitles;
    private bool[] _scriptTabActive;
    internal string _lastActiveScriptTabPath = "";
    internal string _lastActiveXamlDocPath = "";
    private string[] _stagingCompletions;
    public int LastCompletionCount = 0;
    private int _lastHoverLine = -1;
    private int _lastHoverCol = -1;

    // Inspector & Phase 6.2 controls
    public Grid EntityInspectorPanel;
    public PropertyGrid EntityInspector;
    public Border PrefabActionBar;
    public TextBlock PrefabInfoText;
    private Button _btnPrefabApply;
    private Button _btnPrefabRevert;
    private Button _btnPrefabOpen;
    private Button _btnAddComponent;
    private Button _btnAttachScript;
    public Popup AddComponentPopup;
    public StackPanel AddComponentList;
    public Popup AttachScriptPopup;
    public StackPanel AttachScriptList;
    public Expander EnumPickersExpander;
    public StackPanel EnumPickersPanel;
    public Expander SignalsExpander;
    public StackPanel SignalsPanel;
    private string[] _availScriptTypes;
    private bool[] _availScriptAttached;
    private string[] _builtInCompNames;
    private bool[] _builtInCompPresent;

    // Outliner & Phase 8.1 Visual Graph Editor
    public NodeGraphCanvas StateMachineGraph;
    public Border GraphDomainBadgeBorder;
    public TextBlock GraphDomainBadgeText;
    public Border GraphShaderPreviewBox;
    public Image GraphShaderPreviewImage;
    private Button _btnGraphAddNode;
    private Button _btnGraphConnect;
    private Button _btnGraphDelNode;
    private Button _btnGraphSaveCompile;
    public int GraphNodeCount = 0;
    public int GraphLinkCount = 0;
    public int GraphActiveRuntimeCount = 0;
    public string GraphDomainName = "FSM";
    public TreeView OutlinerTree;
    public StackPanel OutlinerList;
    public TextBox OutlinerSearchBox;
    public ContextMenu OutlinerContextMenu;
    private int[] _outlinerIds;
    private int[] _outlinerParentIds;
    private string[] _outlinerNames;
    private string[] _outlinerUniqueNames;
    private bool[] _outlinerActive;
    private bool[] _outlinerLocked;
    private bool[] _outlinerSelected;
    private bool[] _outlinerIsPrefab;
    private string[] _outlinerCompTags;
    private string[] _outlinerPrefabPaths;
    private string[] _outlinerScriptNames;
    private string[] _outlinerKindTags;
    private UIElement[] _outlinerItemHeaders;
    private int[] _outlinerItemIds;
    public Dictionary<int, bool> _outlinerCollapsed;
    public string _outlinerFilterText = "";
    public int _renamingEntityId = 0;
    private string _outlinerRenameOriginal = "";
    public TextBox _outlinerRenameBox;
    public bool _renamingCommitSent = false;
    internal Button _btnOutlinerPieLocal;
    internal Button _btnOutlinerPieRemote;
    public bool _outlinerPieToggleVisible = false;
    public bool _outlinerPieRemoteActive = true;
    internal Button _btnStageEjectCam;
    internal Button _btnStageStopKeep;
    public bool _pieEjected = false;
    private bool _inPlacePlayExternal = false;
    private int[] _hwGizmoKinds;
    private float[] _hwGizmoX0;
    private float[] _hwGizmoY0;
    private float[] _hwGizmoX1;
    private float[] _hwGizmoY1;
    private int[] _hwGizmoA;
    private int[] _hwGizmoR;
    private int[] _hwGizmoG;
    private int[] _hwGizmoB;
    private float[] _hwGizmoThick;
    private string _hwGizmoReadout = "";
    private float _hwGizmoReadoutX = 0.5f;
    private float _hwGizmoReadoutY = 0.5f;

    // Assets & Content Drawer
    public TreeView AssetFolderTree;
    public Border AssetTreeBorder;
    public StackPanel AssetBreadcrumbPanel;
    public TextBlock AssetBreadcrumbs;
    public Slider AssetTileSizeSlider;
    public WrapPanel AssetListPanel;
    public TextBox AssetSearchBox;
    public TextBlock PrefabIsolationBanner;
    public TextBlock AssetImpactBanner;
    private string[] _assetFolders;
    private UIElement[] _folderItemHeaders;
    private string[] _folderItemPaths;
    private UIElement[] _assetItemHeaders;
    private string[] _assetItemPaths;
    private int _visibleAssetRowCount = 0;
    public Dictionary<string, bool> _assetFolderCollapsed;
    public string _currentAssetFolder = "";
    public float _assetTileSize = 80.0f;
    public string _renamingAssetPath = "";
    public TextBox _assetRenameBox;
    public bool _assetRenameCommitSent = false;
    private string[] _assetPaths;
    private string[] _assetKinds;
    private bool[] _assetIsPrefab;
    private string[] _assetVcsBadges;
    private string[] _assetGuids;
    private string[] _assetThumbUris;
    public string _assetFilterText = "";
    public string _assetCategoryFilter = "All";
    private Button _btnCatAll;
    private Button _btnCatScenes;
    private Button _btnCatPrefabs;
    private Button _btnCatScripts;
    private Button _btnCatXaml;
    private Button _btnCatGraphs;
    private Button _btnCatMaterials;
    private Button _btnCatSeqs;
    private Button _btnCatTex;
    private Button _btnCatGltf;
    private Button _btnCatAudio;
    public string _selectedAssetPath = "";
    public string _pendingAssetClickPath = "";
    private Button _btnNewFolder;
    private Button _btnNewScript;
    private Button _btnNewScene;
    private Button _btnNewMaterial;
    private Button _btnNewSequencer;
    private Button _btnTileS;
    private Button _btnTileM;
    private Button _btnTileL;

    // Delete Impact Confirmation Modal
    public Popup DeleteImpactPopup;
    public TextBlock DeleteImpactTitleText;
    public TextBlock DeleteImpactTargetText;
    public StackPanel DeleteImpactRefsList;
    private Button _btnDeleteImpactCancel;
    private Button _btnDeleteImpactConfirm;
    public string _pendingDeleteAssetPath = "";

    // Inspector Drop Slots & Cross-Panel DnD Overlay
    private string[] _inspectorSlotPaths;
    private string[] _inspectorSlotKinds;
    private string[] _inspectorSlotFilters;
    private string[] _materialSlotPaths;
    private UIElement[] _materialSlotElements;
    private string[] _materialSlotFilters;
    private Canvas _dndOverlayCanvas;
    private Border _dndDropHighlight;
    private Border _dndGhost;
    private TextBlock _dndGhostText;
    private TextBlock _dndStatusText;
    private bool _dndCandidate = false;
    private bool _dndActive = false;
    private float _dndStartX = 0.0f;
    private float _dndStartY = 0.0f;
    private string _dndKind = "";
    private string _dndSourcePane = "";
    private int _dndEntityId = 0;
    private string _dndAssetPath = "";
    private string _dndAssetKind = "";
    private string _dndLabel = "";
    private string _dndLastTargetKind = "";
    private string _dndLastTargetPane = "";
    private int _dndLastTargetEntityId = 0;
    private string _dndLastTargetPath = "";
    private float _dndLastNormX = -1.0f;
    private float _dndLastNormY = -1.0f;
    private float _dndLastLocalX = 0.0f;
    private float _dndLastLocalY = 0.0f;
    private bool _dndHasLocal = false;
    private bool _dndFeedbackAllowed = false;
    private string _dndFeedbackReason = "";
    public int _pendingOutlinerClickId = 0;
    public bool _pendingOutlinerClickCtrl = false;
    public bool _pendingOutlinerClickShift = false;
    public bool _pendingOutlinerSlowRename = false;
    public int _lastOutlinerSelectEntityId = 0;
    public int _lastOutlinerSelectTimeMs = -99999;
    public int _dndOutlinerZoneMode = 0;
    public int _dndOutlinerSiblingId = 0;
    public int _dndOutlinerInsertIdx = -1;
    public int _dndOutlinerNewParentId = 0;
    private bool _frameTickHookInstalled = false;
    public int _pendingXamlDomClickId = -1;
    public bool _pendingXamlDomClickCtrl = false;
    public bool _pendingXamlDomClickShift = false;
    public int _dndXamlDropParentId = -1;
    public int _dndXamlDropInsertIdx = 0;
    public int _dndXamlDropZoneMode = 0;
    public string _dndXamlDropDesc = "";
    public string _xamlStatusDocName = "";
    public int _xamlStatusElemCount = 0;
    public int _xamlStatusSelCount = 0;
    public string _xamlStatusPrimarySel = "";
    public string _last3DStatusMsg = "";

    // Structured Console
    public TextBlock ConsoleOutput;
    public StackPanel ConsoleLogList;
    public TextBox ConsoleSearchBox;
    private int[] _consoleSevs;
    private string[] _consoleSources;
    private string[] _consoleMsgs;
    public int _consoleSeverityFilter = -1;
    public bool _consoleCollapse = false;
    public string _consoleSearchText = "";
    private Button _btnConAll;
    private Button _btnConInfo;
    private Button _btnConWarn;
    private Button _btnConError;
    private Button _btnConCollapse;
    private Button _btnConClear;

    // Quick Open & Command Palette
    public Popup QuickOpenPopup;
    public TextBlock QuickOpenHeaderText;
    public TextBox QuickOpenSearchBox;
    public StackPanel QuickOpenResultsList;
    private bool _quickOpenCommandOnly = false;
    private string[] _qoMatchKinds;
    private string[] _qoMatchPayloads;
    private int[] _qoMatchEntityIds;

    // Profiler & Sequencer
    public CustomDrawElement ProfilerChartCanvas;
    public TextBlock ProfilerStatsText;
    public TextBlock ProfilerDiffText;
    public Slider ProfilerRewindSlider;
    public TextBlock SequencerStatsText;
    public Slider SequencerTimeSlider;
    public CustomDrawElement SequencerCurveCanvas;
    private string _seqTrackLabel = "No Track";
    private float _seqDuration = 2.0f;
    private float _seqCurTime = 0.0f;
    private bool _seqAutoKeyOn = false;
    private float[] _seqSampleTimes;
    private float[] _seqSampleValues;
    private float[] _seqKeyTimes;
    private float[] _seqKeyValues;
    private int[] _seqKeyModes;
    private float[] _seqEventTimes;
    private string[] _seqEventNames;
    public int SequencerCurveDrawCount = 0;
    private float[] _profSimMs;
    private float[] _profWorldMs;
    private float[] _profUiMs;
    private float[] _profTailMs;
    private int _profSampleCount = 0;
    public int ProfilerChartDrawCount = 0;

    // Script Debugger Pane
    public TextBlock DebugStatusText;
    public TextBox DebugWatchBox;
    public TextBlock DebugWatchResultText;
    public StackPanel DebugCallStackList;
    public StackPanel DebugLocalsList;
    private Button _btnDbgContinue;
    private Button _btnDbgPause;
    private Button _btnDbgStepOver;
    private Button _btnDbgStepInto;
    private Button _btnDbgStepOut;
    private Button _btnDbgDap;
    private Button _btnDbgEval;
    public bool _suppressBreakpointEvents = false;
    private bool _dapRunning = false;

    // Project Hub & Settings Modals
    public Popup ProjectHubPopup;
    public StackPanel ProjectHubRecentList;
    public TextBox HubProjectNameBox;
    public TextBox HubProjectDirBox;
    private string[] _recentProjNames;
    private string[] _recentProjDirs;
    private string[] _recentProjHints;
    public Popup ProjectSettingsPopup;
    public Popup EditorPreferencesPopup;
    public Popup SaveCustomLayoutPopup;
    public bool _pieTintEnabled = true;
    internal string[] _customLayoutNames = new string[0];
    internal Grid _projectDockSlot;
    internal Border _projectDockPlaceholder;
    internal Grid _contentDrawerOverlayLayer;
    internal Border _contentDrawerOverlayCard;
    internal Grid _contentDrawerOverlayBody;
    internal bool _overlayContentDrawerOpen = false;
    internal bool _overlayContentDrawerPinned = false;
    internal StackPanel _toastOverlayStack;
    internal Border[] _activeToastCards = new Border[0];
    internal int[] _activeToastExpireMs = new int[0];
    internal string _entityEyedropperPropPath = "";
    internal string _pendingEntityPickPropPath = "";
    internal int _pingedOutlinerEntityId = 0;
    internal string _recordingKbActionId = "";
    internal string _recordingKbContext = "";
    public TextBox ProjSettingsNameBox;
    public TextBox ProjSettingsStartupSceneBox;
    public Button ProjSettingsOfpaToggle;
    public StackPanel ProjSettingsInputList;
    public StackPanel ProjSettingsPhysicsLayersList;
    public bool _projSettingsOfpaEnabled = false;

    // Editor Plugins UI State (8 Extension Points)
    public MenuItem ToolsMenu;
    public MenuItem PluginsMenu;
    private string[] _pluginMenuPaths;
    private string[] _pluginMenuShortcuts;
    private string[] _pluginToolbarIds;
    private string[] _pluginToolbarLabels;
    private string[] _pluginToolbarTips;
    private string[] _pluginToolbarIcons;
    private string[] _pluginCtxTargets;
    private string[] _pluginCtxIds;
    private string[] _pluginCtxLabels;
    private string[] _pluginCtxPaths;
    private string[] _pluginCtxShortcuts;
    private bool _hasSyncedPluginCtxItems = false;
    private string[] _pluginPaneIds;
    private string[] _pluginPaneTitles;
    private string[] _pluginPaneZones;
    private string[] _pluginPaneXamls;

    private CodeDiagnosticItem[] _cachedDiags;
    private InspectorPropertyItem[] _stagingInspector;
    private bool _viewportRightDown = false;
    private int _flyKeysMask = 0;
    public bool _isPlayMode = false;
    public bool _isPlayStarting = false;
    public bool _isPausedMode = false;
    private bool _localGizmoSpace = false;
    public bool _suppressSliderEvents = false;
    public string _activeKeybindingPreset = "UnityUe";
    private string[] _kbActionIds;
    private int[] _kbKeyCodes;
    private int[] _kbModifiers;
    private string[] _kbContexts;

    // Top Menu items
    private MenuItem _miFile;
    private MenuItem _miEdit;
    private MenuItem _miEntity;
    private MenuItem _miView;
    private MenuItem _miWindow;
    private MenuItem _miBuild;
    private MenuItem _miHelp;

    // .aeroproj Capability Manifest state
    public string _capabilitiesSummary = "scene3d,scene2d,ui,motion,script";
    public string _projectRenderMode = "3D";
    public bool _capScene3D = true;
    public bool _capScene2D = true;
    public bool _capUi = true;
    public bool _capMotion = true;
    public bool _capScript = true;

    // Dynamic localized buttons + dock panes
    private Button _btnAddCube;
    private Button _btnAddSprite;
    private Button _btnDupEnt;
    private Button _btnDelEnt;
    private Button _btnReparentEnt;
    private Button _btnExtractPrefab;
    private Button _btnAssetRefresh;
    private Button _btnExitIsolation;
    private Button _btnProfCapture;
    private Button _btnProfPrev;
    private Button _btnProfLatest;
    private Button _btnProfClear;
    private Button _btnProfSetBaseline;
    private Button _btnProfDiff;
    private Button _btnSeqPlay;
    private Button _btnSeqPause;
    private Button _btnSeqStop;
    private Button _btnSeqAddKey;
    private Button _btnSeqAutoKey;
    private Button _btnSeqAddEvent;
    private Button _btnSeqSave;

    private DockPane _paneHierarchy;
    private DockPane _paneProject;
    private DockPane _paneDocumentStage;
    private DockPane _paneInspector;
    private DockPane _paneAnimation;
    private DockPane _paneDiagnostics;
    private DockPane _paneProfiler;
    private DockPane _paneDebugger;
    private DockPane _paneTilemapPalette;
    public string _rightContextModeUi = "Entity";
    public bool _suppressCenterTabSync = false;

    public UIElement PaneRootOutliner;
    public UIElement PaneRootViewport;
    public UIElement PaneRootGameViewport;
    public UIElement PaneRootScript;
    public UIElement PaneRootXaml;
    public UIElement PaneRootInspector;
    public UIElement PaneRootAssets;
    public UIElement PaneRootConsole;
    public UIElement PaneRootGraph;
    public UIElement PaneRootSequencer;
    public UIElement PaneRootProfiler;
    public UIElement PaneRootDebugger;
    public UIElement PaneRootHistory;
    public UIElement PaneRootValidator;
    public UIElement PaneRootTilemapPalette;

    // W3-C Safety Net UI (Undo History, Project Validator, AutoSave Crash Recovery)
    public TextBlock HistorySummaryText;
    public StackPanel HistoryEntriesList;
    private Button _btnHistUndo;
    private Button _btnHistRedo;
    private Button _btnHistClear;
    private int _histCurrentUndoCount = 0;
    private int _histTotalCount = 0;
    private bool _histSceneDirty = false;
    private int[] _histIndices;
    private string[] _histDescs;
    private int[] _histRevs;
    private string[] _histTimes;
    private bool[] _histUndone;
    private bool[] _histCurrent;

    public TextBlock ValidatorSummaryText;
    public StackPanel ValidatorIssuesList;
    private Button _btnValScan;
    private Button _btnValFixAll;
    private Button _btnValAll;
    private Button _btnValErr;
    private Button _btnValWarn;
    private int _valSeverityFilter = -1;
    private int _valErrorCount = 0;
    private int _valWarningCount = 0;
    private int _valInfoCount = 0;
    private int _valSceneCount = 0;
    private int _valAssetCount = 0;
    private string[] _valIds;
    private int[] _valSevs;
    private string[] _valCats;
    private string[] _valSources;
    private int[] _valEntIds;
    private string[] _valEntNames;
    private string[] _valProps;
    private string[] _valTargets;
    private bool[] _valCanFix;
    private string[] _valFixLabels;
    private string[] _valMsgs;

    public Popup CrashRecoveryPopup;
    public TextBlock CrashRecoveryTitleText;
    public TextBlock CrashRecoveryInfoText;
    private Button _btnCrashRecover;
    private Button _btnCrashDiscard;
    internal bool _autoSaveEnabledUi = true;
    internal float _autoSaveIntervalSecUi = 300.0f;
    private bool _autoSaveDirtyUi = false;
    private string _autoSaveStatusText = "";
    public string _lastInteractedPaneId = "document_stage";
    private DockTabGroup[] _wiredDockGroups;
    private string[] _paneMetaIds;
    private string[] _paneMetaTitles;
    private string[] _paneMetaDefaultZones;
    private string[] _paneMetaSavedZones;
    private UIElement[] _paneMetaContents;
    private bool _tearOffCodeActive = false;
    private int _activeToolbarGizmoMode = 0;
    private bool _activeToolbarSnap = false;
    private bool _gamePlayStateSynced = false;
    private bool _gameToolbarSynced = false;
    private bool _gizmoToolbarSynced = false;
    private string _lastGameHudXaml = "";
    private bool _lastGameHudVisible = false;

    // FIFO EditorCommandBus Queue + Staged Payload Bag (replaces legacy Pending* fields)
    private string[] _cmdQueueNames;
    private string[] _cmdQueuePayloads;
    private string[] _stagedKeys;
    private string[] _stagedValues;
    public string ActiveLanguageCode = "en";

    // Global Header Runtime Telemetry & Root Modal Scrim State
    private string _runtimeStatusLabel = "";
    private string _runtimeRhiLabel = "Auto";
    private bool _runtimeHostOnline = true;
    private bool _runtimeAotReady = true;
    private ContextMenu _runtimeStatusMenu;
    internal string _activeStudioModalId = "";
    internal bool _activeModalAllowBackdropClose = false;

    public StudioShell() {
        this._assetFilterText = "";
        this._assetCategoryFilter = "All";
        this._currentAssetFolder = "";
        this._assetTileSize = 80.0f;
        this._renamingAssetPath = "";
        this._assetRenameCommitSent = false;
        this._pendingDeleteAssetPath = "";
        this._outlinerFilterText = "";
        this._renamingEntityId = 0;
        this._outlinerRenameOriginal = "";
        this._renamingCommitSent = false;
        this._dndCandidate = false;
        this._dndActive = false;
        this._dndKind = "";
        this._dndSourcePane = "";
        this._dndEntityId = 0;
        this._dndAssetPath = "";
        this._dndAssetKind = "";
        this._dndLabel = "";
        this._dndLastTargetKind = "";
        this._dndLastTargetPane = "";
        this._dndLastTargetEntityId = 0;
        this._dndLastTargetPath = "";
        this._dndLastNormX = -1.0f;
        this._dndLastNormY = -1.0f;
        this._dndFeedbackAllowed = false;
        this._dndFeedbackReason = "";
        this._pendingOutlinerClickId = 0;
        this._pendingOutlinerClickCtrl = false;
        this._pendingOutlinerClickShift = false;
        this._pendingOutlinerSlowRename = false;
        this._lastOutlinerSelectEntityId = 0;
        this._lastOutlinerSelectTimeMs = -99999;
        this._dndOutlinerZoneMode = 0;
        this._dndOutlinerSiblingId = 0;
        this._dndOutlinerInsertIdx = -1;
        this._dndOutlinerNewParentId = 0;
        this._pendingXamlDomClickId = -1;
        this._pendingXamlDomClickCtrl = false;
        this._pendingXamlDomClickShift = false;
        this._dndXamlDropParentId = -1;
        this._dndXamlDropInsertIdx = 0;
        this._dndXamlDropZoneMode = 0;
        this._dndXamlDropDesc = "";
        this._renamingXamlElemId = -1;
        this._renamingXamlOriginal = "";
        this._renamingXamlCommitSent = false;
        this._xamlStatusDocName = "";
        this._xamlStatusElemCount = 0;
        this._xamlStatusSelCount = 0;
        this._xamlStatusPrimarySel = "";
        this._last3DStatusMsg = "";
        this._consoleSearchText = "";
        this.GraphDomainName = "FSM";
        this._xamlAdornerTag = "";
        this._xamlSampleDataOn = true;
        this._xamlInspTopMode = "Properties";
        this._xamlInspBrushTarget = "Background";
        this._xamlInspBrushMode = "Solid";
        this._xamlInspParentTag = "";
        this._xamlVsmRecording = false;
        this._xamlActiveVsmGroup = "CommonStates";
        this._xamlActiveVsmState = "Normal";
        this._xamlVsmTransitionSec = "0.25s";
        this._xamlSbName = "Normal_Transition";
        this._xamlSbEasingPreset = "CubicOut";
        this._sbBezX1 = 0.22f;
        this._sbBezY1 = 1.00f;
        this._sbBezX2 = 0.36f;
        this._sbBezY2 = 1.00f;
        this.InitXamlInspectorFields();
        this.InitMotionAndAnimationDeckFields();
        this._seqTrackLabel = "No Track";
        this.ActiveLanguageCode = "en";
        this._runtimeStatusLabel = "";
        this._runtimeRhiLabel = "Auto";
        this._runtimeHostOnline = true;
        this._runtimeAotReady = true;
        this._activeStudioModalId = "";
        this._activeModalAllowBackdropClose = false;
        this._consoleSeverityFilter = -1;
        this._valSeverityFilter = -1;
        this._capabilitiesSummary = "scene3d,scene2d,ui,motion,script";
        this._projectRenderMode = "3D";
        this._capScene3D = true;
        this._capScene2D = true;
        this._capUi = true;
        this._capMotion = true;
        this._capScript = true;
        this._activeKeybindingPreset = "UnityUe";
        this._lastInteractedPaneId = "document_stage";
        this._rightContextModeUi = "Entity";
        this._selectedAssetPath = "";
        this._pendingAssetClickPath = "";
        this._gamePresetLabel = "Free Aspect";
        this._prePlayMaximizedPaneId = "";
        this._hwGizmoReadout = "";
        this._autoSaveStatusText = "";
        this._lastGameHudXaml = "";

        ToolTipService.EnsureInstalled();
        this._vm = new StudioShellViewModel();
        this.PluginHostUi = new PluginHostUiProxy();
        this.DataContext = this._vm;
        this.InitializeComponent();
        BindingEngine.Flush();

        var self = this;
        this._cmdQueueNames = new string[0];
        this._cmdQueuePayloads = new string[0];
        this._stagedKeys = new string[0];
        this._stagedValues = new string[0];
        this._cachedDiags = new CodeDiagnosticItem[0];
        this._stagingInspector = new InspectorPropertyItem[0];
        this._stagingCompletions = new string[0];
        this._scriptTabPaths = new string[0];
        this._scriptTabTitles = new string[0];
        this._scriptTabActive = new bool[0];
        this._assetFolders = new string[0];
        this._folderItemHeaders = new UIElement[0];
        this._folderItemPaths = new string[0];
        this._assetItemHeaders = new UIElement[0];
        this._assetItemPaths = new string[0];
        this._assetFolderCollapsed = new Dictionary<string, bool>();
        this._assetPaths = new string[0];
        this._assetKinds = new string[0];
        this._assetIsPrefab = new bool[0];
        this._assetVcsBadges = new string[0];
        this._assetGuids = new string[0];
        this._assetThumbUris = new string[0];
        this._inspectorSlotPaths = new string[0];
        this._inspectorSlotKinds = new string[0];
        this._inspectorSlotFilters = new string[0];
        this._materialSlotPaths = new string[0];
        this._materialSlotElements = new UIElement[0];
        this._materialSlotFilters = new string[0];
        this._outlinerIds = new int[0];
        this._outlinerParentIds = new int[0];
        this._outlinerNames = new string[0];
        this._outlinerUniqueNames = new string[0];
        this._outlinerActive = new bool[0];
        this._outlinerLocked = new bool[0];
        this._outlinerSelected = new bool[0];
        this._outlinerIsPrefab = new bool[0];
        this._outlinerCompTags = new string[0];
        this._outlinerPrefabPaths = new string[0];
        this._outlinerScriptNames = new string[0];
        this._outlinerKindTags = new string[0];
        this._outlinerItemHeaders = new UIElement[0];
        this._outlinerItemIds = new int[0];
        this._outlinerCollapsed = new Dictionary<int, bool>();
        this._hwGizmoKinds = new int[0];
        this._hwGizmoX0 = new float[0];
        this._hwGizmoY0 = new float[0];
        this._hwGizmoX1 = new float[0];
        this._hwGizmoY1 = new float[0];
        this._hwGizmoA = new int[0];
        this._hwGizmoR = new int[0];
        this._hwGizmoG = new int[0];
        this._hwGizmoB = new int[0];
        this._hwGizmoThick = new float[0];
        this._consoleSevs = new int[0];
        this._consoleSources = new string[0];
        this._consoleMsgs = new string[0];
        this._availScriptTypes = new string[0];
        this._availScriptAttached = new bool[0];
        this._builtInCompNames = new string[0];
        this._builtInCompPresent = new bool[0];
        this._qoMatchKinds = new string[0];
        this._qoMatchPayloads = new string[0];
        this._qoMatchEntityIds = new int[0];
        this._profSimMs = new float[0];
        this._profWorldMs = new float[0];
        this._profUiMs = new float[0];
        this._profTailMs = new float[0];
        this._seqSampleTimes = new float[0];
        this._seqSampleValues = new float[0];
        this._seqKeyTimes = new float[0];
        this._seqKeyValues = new float[0];
        this._seqKeyModes = new int[0];
        this._seqEventTimes = new float[0];
        this._seqEventNames = new string[0];
        this._recentProjNames = new string[0];
        this._recentProjDirs = new string[0];
        this._recentProjHints = new string[0];
        this._pluginMenuPaths = new string[0];
        this._pluginMenuShortcuts = new string[0];
        this._pluginToolbarIds = new string[0];
        this._pluginToolbarLabels = new string[0];
        this._pluginToolbarTips = new string[0];
        this._pluginToolbarIcons = new string[0];
        this._pluginCtxTargets = new string[0];
        this._pluginCtxIds = new string[0];
        this._pluginCtxLabels = new string[0];
        this._pluginCtxPaths = new string[0];
        this._pluginCtxShortcuts = new string[0];
        this._pluginPaneIds = new string[0];
        this._pluginPaneTitles = new string[0];
        this._pluginPaneZones = new string[0];
        this._pluginPaneXamls = new string[0];
        this._kbActionIds = new string[0];
        this._kbKeyCodes = new int[0];
        this._kbModifiers = new int[0];
        this._kbContexts = new string[0];
        this._wiredDockGroups = new DockTabGroup[0];
        this._paneMetaIds = new string[0];
        this._paneMetaTitles = new string[0];
        this._paneMetaDefaultZones = new string[0];
        this._paneMetaSavedZones = new string[0];
        this._paneMetaContents = new UIElement[0];
        this._histIndices = new int[0];
        this._histDescs = new string[0];
        this._histRevs = new int[0];
        this._histTimes = new string[0];
        this._histUndone = new bool[0];
        this._histCurrent = new bool[0];
        this._valIds = new string[0];
        this._valSevs = new int[0];
        this._valCats = new string[0];
        this._valSources = new string[0];
        this._valEntIds = new int[0];
        this._valEntNames = new string[0];
        this._valProps = new string[0];
        this._valTargets = new string[0];
        this._valCanFix = new bool[0];
        this._valFixLabels = new string[0];
        this._valMsgs = new string[0];

        this.PopulateThemeResources();
        this.EnsurePrefabAccentThemeToken();
        this.BuildTopMenuBar();
        this.EnsureWideShelfLayoutMenuOption();

        Grid sceneVpHost = this.BuildSceneViewportPane();
        Grid gameVpHost = this.BuildGameViewportPane();
        Grid codePaneHost = this.BuildCodeEditorPane();
        Grid xamlHost = this.BuildXamlDesignerPane();
        Grid inspectorHost = this.BuildInspectorPane();
        Grid graphHost = this.BuildVisualGraphPane();
        Grid outlinerHost = this.BuildOutlinerPane();
        Grid assetHost = this.BuildContentDrawerPane();
        Grid consoleHost = this.BuildConsolePane();
        Grid seqHost = this.BuildSequencerPane();
        Grid profilerHost = this.BuildProfilerPane();
        Grid dbgHost = this.BuildDebuggerPane();
        Grid historyHost = this.BuildHistoryPane();
        Grid validatorHost = this.BuildValidatorPane();
        Grid tilemapPaletteHost = this.BuildTilemapPalettePane();
        Grid xamlObjectsHost = this.BuildXamlObjectsPane();
        Grid xamlStatesHost = this.BuildXamlStatesPane();
        Grid xamlStoryboardHost = this.BuildXamlStoryboardPane();
        this.SetXamlStoryboardEasing("CubicOut");

        this.PaneRootViewport = sceneVpHost;
        this.PaneRootGameViewport = gameVpHost;
        this.PaneRootScript = codePaneHost;
        this.PaneRootXaml = xamlHost;
        this.PaneRootInspector = inspectorHost;
        this.PaneRootGraph = graphHost;
        this.PaneRootOutliner = outlinerHost;
        this.PaneRootAssets = assetHost;
        this.PaneRootConsole = consoleHost;
        this.PaneRootSequencer = seqHost;
        this.PaneRootProfiler = profilerHost;
        this.PaneRootDebugger = dbgHost;
        this.PaneRootHistory = historyHost;
        this.PaneRootValidator = validatorHost;
        this.PaneRootTilemapPalette = tilemapPaletteHost;
        this.PaneRootXamlObjects = xamlObjectsHost;
        this.PaneRootXamlStates = xamlStatesHost;
        this.PaneRootXamlStoryboard = xamlStoryboardHost;

        Grid hierarchyHost = this.BuildHierarchyPane();
        Grid documentStageHost = this.BuildDocumentStagePane();
        Grid animationHost = this.BuildAnimationDeckPane();
        Grid diagnosticsHost = this.BuildDiagnosticsPane();

        this._projectDockSlot = new Grid();
        this._projectDockPlaceholder = new Border();
        this._projectDockPlaceholder.Visibility = Visibility.Collapsed;
        this._projectDockPlaceholder.Padding = new Thickness(12.0f);
        this.BindThemeBackground(this._projectDockPlaceholder, "Theme.BgPanel");
        var phText = new TextBlock("Content Drawer is open in Bottom Overlay (Ctrl+Space)");
        phText.FontSize = 11.0f;
        phText.TextWrapping = TextWrapping.Wrap;
        phText.HorizontalAlignment = HorizontalAlignment.Center;
        phText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(phText, "Theme.TextMuted");
        this._projectDockPlaceholder.Child = phText;
        this._projectDockSlot.AddChild(this._projectDockPlaceholder);
        this._projectDockSlot.AddChild(assetHost);

        this.PaneRootHierarchy = hierarchyHost;
        this.PaneRootProject = this._projectDockSlot;
        this.PaneRootDocumentStage = documentStageHost;
        this.PaneRootAnimation = animationHost;
        this.PaneRootDiagnostics = diagnosticsHost;

        this.BuildQuickOpenPalette();
        this.BuildProjectHubModal();
        this.BuildProjectSettingsModal();
        this.BuildEditorPreferencesModal();
        this.BuildSaveCustomLayoutModal();
        this.BuildDeleteImpactModal();
        this.BuildCrashRecoveryModal();
        this.BuildUndoHistoryModal();
        this.BuildDirtyCloseConfirmModal();
        this.BuildBuildAndPublishModal();
        this.BuildAboutModal();
        this.BuildDragDropOverlay();
        this.BuildOverlayDrawerAndToastStack();

        if (this.ModalScrimLayer != null) {
            this.ModalScrimLayer.ZIndex = 5000;
        }
        if (this.ModalBackdropScrim != null) {
            this.ModalBackdropScrim.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                self.OnModalBackdropClicked(e);
            };
        }

        if (this.MainDock != null) {
            this.MainDock.Focusable = true;
        }
        this._paneHierarchy = this.MainDock.RegisterPane("hierarchy", this.LocText("PaneHierarchy", "Hierarchy"), hierarchyHost, DockZone.Left);
        this._paneProject = this.MainDock.RegisterPane("project", this.LocText("LocDockProject", this.LocText("PaneProject", "Project")), this._projectDockSlot, DockZone.Left);
        this._paneDocumentStage = this.MainDock.RegisterPane("document_stage", this.LocText("PaneDocumentStage", "Document Stage"), documentStageHost, DockZone.Center);
        if (this._paneDocumentStage != null) {
            this._paneDocumentStage.SuppressSingleHeader = true;
        }
        this._paneInspector = this.MainDock.RegisterPane("inspector", this.LocText("PaneInspector", "Inspector"), inspectorHost, DockZone.Right);
        this._paneAnimation = this.MainDock.RegisterPane("animation", this.LocText("PaneAnimation", "Animation"), animationHost, DockZone.Bottom);
        this._paneDiagnostics = this.MainDock.RegisterPane("diagnostics", this.LocText("PaneDiagnostics", "Diagnostics"), diagnosticsHost, DockZone.Bottom);

        this.RegisterPaneMetadata("hierarchy", "Hierarchy", hierarchyHost, "L");
        this.RegisterPaneMetadata("project", "Project", this._projectDockSlot, "L");
        this.RegisterPaneMetadata("document_stage", "Document Stage", documentStageHost, "C");
        this.RegisterPaneMetadata("inspector", "Inspector", inspectorHost, "R");
        this.RegisterPaneMetadata("animation", "Animation", animationHost, "B");
        this.RegisterPaneMetadata("diagnostics", "Diagnostics", diagnosticsHost, "B");
        this.RegisterPaneMetadata("profiler", "Profiler & Rewind", profilerHost, "B");
        this.RegisterPaneMetadata("debugger", "Debugger", dbgHost, "B");
        this.RegisterPaneMetadata("tilemap_palette", "Tilemap Brushes", tilemapPaletteHost, "B");
        this.RegisterPaneMetadata("game_viewport", "Game View", gameVpHost, "C");

        this.HostResetDockLayout();
        this.WireAllDockGroupEvents();
        this.MainDock.MaximizedStateChanged += (object s, EventArgs e) => { self.ApplyThemeToBuiltInControls(); };
        this.InitializeToolbarVectorIcons();
        this.PinLtrNonMirroringSubtrees();
        this.ApplyThemeToBuiltInControls();

        this.BtnUndo.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("undo", ""); };
        this.BtnRedo.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("redo", ""); };
        this.BtnSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveActiveDocument(); };
        this.BtnPlay.Click += (object s, RoutedEventArgs e) => {
            if (self._isPlayStarting) {
                self.DispatchCommand("stop", "");
            } else if (self._isPlayMode) {
                self.DispatchCommand("pause", "");
            } else {
                self.DispatchCommand("play", "");
            }
        };
        this.BtnPause.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("pause", ""); };
        this.BtnStep.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("step", ""); };
        this.BtnStop.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("stop", ""); };
        this.BtnKeepStop.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("stop_keep", ""); };
        if (this.BtnHeaderEjectCam != null) {
            this.BtnHeaderEjectCam.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("eject_camera", ""); };
        }
        if (this.BtnHeaderSplitGame != null) {
            this.BtnHeaderSplitGame.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_split_game_view", ""); };
        }
        if (this.BtnQuickSearchPill != null) {
            this.BtnQuickSearchPill.Click += (object s, RoutedEventArgs e) => { self.HostOpenQuickOpen(false); };
        }
        if (this.RuntimeHostStatusPill != null) {
            this.RuntimeHostStatusPill.Click += (object s, RoutedEventArgs e) => { self.OpenRuntimeStatusMenu(); };
        }
        this.BtnExportAot.Click += (object s, RoutedEventArgs e) => { self.HostRequestOpenBuildPublishModal(); };
        if (this.BtnEditorPreferences != null) {
            this.BtnEditorPreferences.Click += (object s, RoutedEventArgs e) => { self.HostOpenEditorPreferences(); };
        }
        if (this.BtnStatusContentDrawer != null) {
            this.BtnStatusContentDrawer.Click += (object s, RoutedEventArgs e) => { self.ToggleOverlayContentDrawer(); };
        }

        if (this.LanguageSelector != null) {
            this.LanguageSelector.SelectionChanged += (object s, SelectionChangedEventArgs e) => {
                StudioLanguage picked = self.LanguageSelector.SelectedItem as StudioLanguage;
                if (picked == null && self._vm != null) {
                    picked = self._vm.SelectedLanguage;
                }
                if (picked != null) {
                    if (self._vm != null && self._vm.SelectedLanguage != picked) {
                        self._vm.SelectedLanguage = picked;
                    }
                    if (picked.Code != null && picked.Code.Length > 0 && picked.Code != self.ActiveLanguageCode) {
                        self.OnLanguageSwitched(true);
                    }
                }
            };
        }

        this.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._xamlSuppressArtboardClickInsert = self._xamlPopupDismissedOnPointerDown;
            self._xamlPopupDismissedOnPointerDown = false;
            self._pendingOutlinerClickId = 0;
            self._pendingOutlinerClickCtrl = false;
            self._pendingOutlinerClickShift = false;
            self._pendingOutlinerSlowRename = false;
            self._pendingXamlDomClickId = -1;
            self._pendingXamlDomClickCtrl = false;
            self._pendingXamlDomClickShift = false;
        };
        this.PreviewKeyDown += (object s, KeyEventArgs e) => {
            self.OnShellPreviewKeyDown(e);
        };
        this.KeyUp += (object s, KeyEventArgs e) => {
            if (e != null && e.Key == KeyCode.Space) {
                self._motionSpaceHeld = false;
            }
            // Runtime releases belong to the focused runtime surface, not the editor shell.
            self.OnViewportKeyUp(e);
        };
        this.MouseMove += (object s, MouseEventArgs e) => {
            self.OnShellDragMouseMove(e);
        };
        this.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnShellDragMouseLeftUp(e);
            self.WireAllDockGroupEvents();
        };
        if (!this._frameTickHookInstalled) {
            this._frameTickHookInstalled = true;
            BindingEngine.AddFrameTickHook((float dt) => {
                self.TickViewportToastTimer(dt);
                self.TickGlobalToastStack(dt);
                self.TickDocumentTabReveal();
                self.TickXamlOutlineSelection();
                self.TickXamlDataReveal(dt);
                self.SyncXamlTimelineDraftChrome();
                self.SyncXamlStageFitAfterLayout();
                self.SyncXamlAnimationNavigatorWidth();
                self.TickTemplateHierarchyRestore();
            });
        }
        this.RefreshLocalizedDynamicUi();
        this.DispatchCommand("sync_user_workbench_state", "");
    }

    public int GetWallClockMs() {
        int hr = Host_GetLocalTimePart(3);
        int mn = Host_GetLocalTimePart(4);
        int sc = Host_GetLocalTimePart(5);
        int ms = Host_GetLocalTimePart(6);
        return ((hr * 3600 + mn * 60 + sc) * 1000) + ms;
    }

    public int ElapsedSinceMs(int startMs) {
        if (startMs < 0) { return 999999; }
        int d = this.GetWallClockMs() - startMs;
        if (d < 0) { d = d + 86400000; }
        return d;
    }

    internal void EnsurePrefabAccentThemeToken() {
        string hex = this._activeThemeId == "Light" ? "#FF0066CC" : "#FF4FC1FF";
        if (this.Resources != null && this.Resources.GetBox("Theme.PrefabAccent") == null) {
            this.Resources.Set("Theme.PrefabAccent", new SolidColorBrush(hex));
        }
        ResourceDictionary appRes = ResourceDictionary.GlobalApplicationResources();
        if (appRes != null && appRes.GetBox("Theme.PrefabAccent") == null) {
            appRes.Set("Theme.PrefabAccent", new SolidColorBrush(hex));
        }
    }

    internal void EnsureWideShelfLayoutMenuOption() {
        if (this._miWindow == null || this._miWindow.ItemCount() <= 0) { return; }
        DependencyObject firstBox = this._miWindow.GetItemBoxAt(0);
        if (!(firstBox is MenuItem)) { return; }
        MenuItem presetSub = firstBox as MenuItem;
        if (presetSub == null) { return; }
        string wideLbl = this.LocText("MenuLayoutWideShelf", "Wide Shelf Layout (Unity)");
        int cnt = presetSub.ItemCount();
        for (int i = 0; i < cnt; i += 1) {
            DependencyObject ib = presetSub.GetItemBoxAt(i);
            if (ib is MenuItem) {
                MenuItem existing = ib as MenuItem;
                string hdrTxt = DependencyObject.UnboxString(existing.GetPropertyValue("Header"), "");
                if (hdrTxt == wideLbl || hdrTxt.Contains("Wide Shelf") || hdrTxt.Contains("Unity")) {
                    return;
                }
            }
        }
        var self = this;
        MenuItem miWide = this.MakeStudioMenuItem("layout_dock", wideLbl, "", false, false, "Theme.TextSecondary");
        miWide.Click += (object s, RoutedEventArgs e) => {
            self.HostApplyLayoutPreset("wide_shelf");
        };
        presetSub.AddItem(miWide);
    }

    private TextBlock _contentDrawerButtonLabel;

    private void InitializeToolbarVectorIcons() {
        this.SetPureIconButtonContent(this.BtnSave, "save", "Theme.Success", 14.0f);
        this.SetPureIconButtonContent(this.BtnUndo, "undo", "Theme.TextSecondary", 13.0f);
        this.SetPureIconButtonContent(this.BtnRedo, "redo", "Theme.TextSecondary", 13.0f);
        if (this.BtnQuickSearchPill != null) {
            this.MarkButtonLocalChrome(this.BtnQuickSearchPill);
            this.BindThemeBackground(this.BtnQuickSearchPill, "Theme.BgInput");
            this.BindThemeBorder(this.BtnQuickSearchPill, "Theme.BorderSubtle");
            this.SetIconChipContent(
                this.BtnQuickSearchPill,
                "search_scan",
                this.LocText("SearchOrCmd", "Search / Command... Ctrl+P"),
                "Theme.TextMuted",
                "Theme.TextMuted",
                11.5f);
            this.BtnQuickSearchPill.SetToolTip(this.LocText("TipSearchOrCmd", "Quick Open Asset, Entity or Command (Ctrl+P)"));
        }
        if (this.BtnExportAot != null) {
            this.MarkButtonLocalChrome(this.BtnExportAot);
            this.BindThemeBackground(this.BtnExportAot, "Theme.BgInput");
            this.BindThemeBorder(this.BtnExportAot, "Theme.Border");
            this.SetIconChipContent(
                this.BtnExportAot,
                "package_export",
                this.LocText("BtnBuildPublish", "Build..."),
                "Theme.AccentHover",
                "Theme.TextPrimary",
                12.0f);
            this.BtnExportAot.SetToolTip(this.LocText("TipBuildPublish", "Open Build & Publish Center"));
        }
        if (this.BtnEditorPreferences != null) {
            this.MarkButtonLocalChrome(this.BtnEditorPreferences);
            this.BindThemeBackground(this.BtnEditorPreferences, "Theme.BgInput");
            this.BindThemeBorder(this.BtnEditorPreferences, "Theme.BorderSubtle");
            this.SetPureIconButtonContent(this.BtnEditorPreferences, "wrench", "Theme.TextSecondary", 12.5f);
            this.BtnEditorPreferences.SetToolTip(this.BpLoc("TipEditorPreferences", "Editor Preferences & Keybindings (Ctrl+Alt+S)", "编辑器首选项与快捷键重绑 (Ctrl+Alt+S)"));
        }
        if (this.BtnStatusContentDrawer != null) {
            this.MarkButtonLocalChrome(this.BtnStatusContentDrawer);
            var drawerButtonContent = this.MakeDualIconLabelContent(
                "folder_open", "", this.BpLoc("BtnContentDrawer", "Content Drawer", "资产抽屉"),
                "Theme.AccentHover", "Theme.TextSecondary", 10.5f);
            this._contentDrawerButtonLabel = drawerButtonContent.Children()[1] as TextBlock;
            this.ReplaceButtonContentSafely(this.BtnStatusContentDrawer, drawerButtonContent);
            this.UpdateContentDrawerButtonAppearance();
            this.BtnStatusContentDrawer.SetToolTip(this.BpLoc("TipContentDrawer", "Summon Overlay Content Drawer (Ctrl+Space)", "呼出底部资产抽屉 (Ctrl+Space)"));
        }
        this.RefreshRuntimeTelemetryPillVisual();
        this.SyncToolbarDynamicThemeBrushes();
    }

    private void UpdateContentDrawerButtonAppearance() {
        if (this.BtnStatusContentDrawer == null) { return; }
        this.BindThemeBackground(this.BtnStatusContentDrawer, this._overlayContentDrawerOpen ? "Theme.BgToggleActive" : "Theme.BgInput");
        this.BindThemeBorder(this.BtnStatusContentDrawer, this._overlayContentDrawerOpen ? "Theme.BorderToggleActive" : "Theme.Border");
        this.BindThemeForeground(this._contentDrawerButtonLabel, this._overlayContentDrawerOpen ? "Theme.TextPrimary" : "Theme.TextSecondary");
    }

    public void HostSetRuntimeTelemetryPill(string statusLabel, string rhiLabel, bool hostOnline, bool aotReady) {
        this._runtimeStatusLabel = statusLabel == null ? "" : statusLabel;
        this._runtimeRhiLabel = (rhiLabel == null || rhiLabel.Length == 0) ? "Auto" : rhiLabel;
        this._runtimeHostOnline = hostOnline;
        this._runtimeAotReady = aotReady;
        this._runtimeStatusMenu = null;
        if (this.StatusPerfText != null && this._runtimeStatusLabel.Length > 0) {
            string perfStr = this._runtimeStatusLabel + " | RHI: " + this._runtimeRhiLabel;
            if (aotReady && !perfStr.Contains("AOT")) {
                perfStr = perfStr + " | " + this.LocText("AotReady", "AOT Ready");
            }
            this.StatusPerfText.Text = perfStr;
        }
        this.RefreshRuntimeTelemetryPillVisual();
    }

    internal void RefreshRuntimeTelemetryPillVisual() {
        if (this.RuntimeHostStatusPill == null) { return; }
        bool needsSceneHost = this._capScene2D || this._capScene3D;
        bool showWarn = needsSceneHost && !this._runtimeHostOnline;
        string borderTok = showWarn ? "Theme.Warning" : "Theme.BorderSubtle";
        string dotTok = this._runtimeHostOnline ? "Theme.Success" : (showWarn ? "Theme.Warning" : "Theme.Info");
        string fgTok = showWarn ? "Theme.Warning" : "Theme.TextSecondary";

        this.MarkButtonLocalChrome(this.RuntimeHostStatusPill);
        this.BindThemeBackground(this.RuntimeHostStatusPill, "Theme.BgToolbarGroup");
        this.BindThemeBorder(this.RuntimeHostStatusPill, borderTok);
        this.RuntimeHostStatusPill.Padding = new Thickness(7.0f, 0.0f, 8.0f, 0.0f);
        this.RuntimeHostStatusPill.MaxWidth = 96.0f;

        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 5.0f;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.IsHitTestVisible = false;

        var dot = new Border();
        dot.Width = 7.0f;
        dot.Height = 7.0f;
        dot.CornerRadius = new CornerRadius(3.5f);
        dot.VerticalAlignment = VerticalAlignment.Center;
        if (showWarn) {
            dot.BorderThickness = new Thickness(1.5f);
            this.BindThemeBackground(dot, "Theme.Transparent");
            this.BindThemeBorder(dot, dotTok);
        } else {
            dot.BorderThickness = new Thickness(0.0f);
            this.BindThemeBackground(dot, dotTok);
        }
        row.AddChild(dot);

        string statusLbl = this._runtimeStatusLabel == null ? "" : this._runtimeStatusLabel;
        string rhiLbl = this._runtimeRhiLabel == null ? "Auto" : this._runtimeRhiLabel;
        string hostPart = statusLbl.Length > 0
            ? statusLbl
            : (this._runtimeHostOnline ? this.LocText("HostReady", "Host Ready") : (needsSceneHost ? this.LocText("HostOffline", "Host Offline") : "UI Sandbox"));
        if (hostPart == null) { hostPart = "Host Ready"; }
        string fullTelemetry = rhiLbl.Length > 0
            ? (rhiLbl + " · " + hostPart)
            : hostPart;
        if (fullTelemetry == null) { fullTelemetry = "Auto · Host Ready"; }
        if (this._runtimeAotReady && !fullTelemetry.Contains("AOT")) {
            fullTelemetry = fullTelemetry + " · " + this.LocText("AotReady", "AOT Ready");
        }

        string compactLabel = "Auto";
        if (showWarn) {
            compactLabel = "Offline";
        } else {
            string upRhi = rhiLbl.Trim();
            string lowRhi = upRhi.ToLower();
            if (lowRhi.StartsWith("d3d11")) { compactLabel = "D3D11"; }
            else if (lowRhi == "software" || lowRhi.StartsWith("sw")) { compactLabel = "SW"; }
            else if (lowRhi.StartsWith("vulkan")) { compactLabel = "Vulkan"; }
            else if (lowRhi.StartsWith("opengl")) { compactLabel = "GL"; }
            else if (upRhi.Length > 7) { compactLabel = upRhi.Substring(0, 7); }
            else if (upRhi.Length > 0) { compactLabel = upRhi; }
        }

        var lbl = new TextBlock(compactLabel);
        lbl.FontSize = 10.5f;
        lbl.FontWeight = "SemiBold";
        lbl.VerticalAlignment = VerticalAlignment.Center;
        lbl.IsHitTestVisible = false;
        this.BindThemeForeground(lbl, fgTok);
        row.AddChild(lbl);

        UIElement oldContent = this.RuntimeHostStatusPill.Content as UIElement;
        this.RuntimeHostStatusPill.SetContent(row);
        if (oldContent != null) {
            oldContent.DisposeSubtree();
        }
        this.RuntimeHostStatusPill.SetToolTip(this.LocText("TipRuntimeHostPill", "Engine Runtime Telemetry & Build Actions") + " — " + fullTelemetry);
    }

    internal void OpenRuntimeStatusMenu() {
        if (this.RuntimeHostStatusPill == null) { return; }
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        string rhiLbl = this._runtimeRhiLabel == null ? "Auto" : this._runtimeRhiLabel;
        string st = (this._runtimeHostOnline ? "● Host Online — " : "▲ Host Fallback — ") + rhiLbl;
        var miInfo = this.MakeStudioMenuItem("info", st, "", false, false, this._runtimeHostOnline ? "Theme.Success" : "Theme.Warning");
        miInfo.IsEnabled = false;
        cm.AddItem(miInfo);
        cm.AddItem(new Separator());
        var miVal = this.MakeStudioMenuItem("validator", this.LocText("BtnScanProject", "Validate Project"), "", false, false, "Theme.AccentHover");
        miVal.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("validate_project", ""); self.HostActivateDockPane("diagnostics"); };
        cm.AddItem(miVal);
        var miBuild = this.MakeStudioMenuItem("package_export", this.LocText("BuildPublishTitle", "Build & Publish Center..."), "", false, false, "Theme.Success");
        miBuild.Click += (object s, RoutedEventArgs e) => { self.HostRequestOpenBuildPublishModal(); };
        cm.AddItem(miBuild);
        this._runtimeStatusMenu = cm;
        cm.PlacementTarget = this.RuntimeHostStatusPill;
        cm.IsOpen = true;
    }

    public void SyncToolbarDynamicThemeBrushes() {
        bool playOrPaused = this._isPlayMode || this._isPausedMode;
        bool showPieTint = playOrPaused && this._pieTintEnabled;
        string pieTintTok = (this._pieEjected || this._isPausedMode) ? "Theme.Warning" : "Theme.Success";
        if (this.GlobalHeaderBar != null) {
            this.GlobalHeaderBar.BorderThickness = showPieTint ? new Thickness(0.0f, 0.0f, 0.0f, 2.0f) : new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
            this.BindThemeBorder(this.GlobalHeaderBar, showPieTint ? pieTintTok : "Theme.Border");
        }
        if (this._inspectorIdentityHeader != null) {
            this._inspectorIdentityHeader.BorderThickness = showPieTint ? new Thickness(0.0f, 2.0f, 0.0f, 1.0f) : new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
            this.BindThemeBorder(this._inspectorIdentityHeader, showPieTint ? pieTintTok : "Theme.Border");
        }
        if (this.PieTransportPod != null) {
            string podBorder = playOrPaused ? ((this._pieEjected || this._isPausedMode) ? "Theme.Warning" : "Theme.Success") : "Theme.Border";
            this.BindThemeBorder(this.PieTransportPod, podBorder);
        }
        if (this.BtnPlay != null) {
            if (this._isPlayStarting) {
                this.ApplyFlatIconToggleVisualWithColor(this.BtnPlay, "stop", true, "Theme.TextOnAccent", "Theme.Warning", 12.5f);
                this.BindThemeBackground(this.BtnPlay, "Theme.Warning");
                this.BtnPlay.SetToolTip(this.BpLoc("", "Cancel preview startup", "取消启动预览"));
            } else if (!this._isPlayMode) {
                this.ApplyFlatIconToggleVisualWithColor(this.BtnPlay, "play", false, "Theme.TextOnAccent", "Theme.Success", 13.0f);
                this.BindThemeBackground(this.BtnPlay, "Theme.Transparent");
                this.BtnPlay.SetToolTip(this.BpLoc("TipPlay", "Play (F5)", "运行 (F5)"));
            } else if (this._isPausedMode) {
                this.ApplyFlatIconToggleVisualWithColor(this.BtnPlay, "play", true, "Theme.TextOnAccent", "Theme.Warning", 13.0f);
                this.BindThemeBackground(this.BtnPlay, "Theme.Warning");
                this.BtnPlay.SetToolTip(this.BpLoc("TipResumePlay", "Resume Simulation", "继续运行"));
            } else {
                this.ApplyFlatIconToggleVisualWithColor(this.BtnPlay, "pause", true, "Theme.TextOnAccent", "Theme.Success", 12.5f);
                this.BindThemeBackground(this.BtnPlay, "Theme.Success");
                this.BtnPlay.SetToolTip(this.BpLoc("TipPause", "Pause Simulation", "暂停运行"));
            }
            this.BtnPlay.Opacity = 1.0f;
        }
        float playSubOp = playOrPaused ? 1.0f : 0.40f;
        if (this.BtnPause != null) {
            this.BtnPause.Visibility = Visibility.Collapsed;
            this.BtnPause.IsEnabled = false;
        }
        if (this.BtnStep != null) {
            this.ApplyFlatIconToggleVisualWithColor(this.BtnStep, "step", false, "Theme.AccentHover", "Theme.AccentHover", 12.0f);
            this.BtnStep.Opacity = playSubOp;
            this.BtnStep.IsEnabled = playOrPaused;
        }
        if (this.BtnStop != null) {
            this.ApplyFlatIconToggleVisualWithColor(this.BtnStop, "stop", false, "Theme.Danger", "Theme.Danger", 11.5f);
            this.BtnStop.Opacity = this._isPlayStarting ? 1.0f : playSubOp;
            this.BtnStop.IsEnabled = playOrPaused || this._isPlayStarting;
        }
        if (this.BtnKeepStop != null) {
            this.ApplyFlatIconToggleVisualWithColor(this.BtnKeepStop, "keep", false, "Theme.Purple", "Theme.Purple", 12.0f);
            this.BtnKeepStop.Opacity = playSubOp;
            this.BtnKeepStop.IsEnabled = playOrPaused;
        }
        if (this.BtnHeaderEjectCam != null) {
            this.MarkButtonLocalChrome(this.BtnHeaderEjectCam);
            this.BindThemeBackground(this.BtnHeaderEjectCam, this._pieEjected ? "Theme.Warning" : "Theme.Transparent");
            this.BindThemeBorder(this.BtnHeaderEjectCam, "Theme.Transparent");
            string ejFg = this._pieEjected ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetIconChipContent(this.BtnHeaderEjectCam, "eject", this.LocText("BtnEjectCam", "F8"), ejFg, ejFg, 11.0f);
            this.BtnHeaderEjectCam.Opacity = playOrPaused ? 1.0f : 0.55f;
            this.BtnHeaderEjectCam.IsEnabled = playOrPaused;
            this.BtnHeaderEjectCam.SetToolTip(this.LocText("TipEjectCam", "Detach Free Editor Camera while Simulation Continues (F8)"));
        }
        if (this.BtnHeaderSplitGame != null) {
            this.MarkButtonLocalChrome(this.BtnHeaderSplitGame);
            this.BindThemeBackground(this.BtnHeaderSplitGame, this._splitGameViewActive ? "Theme.AccentSubtle" : "Theme.Transparent");
            this.BindThemeBorder(this.BtnHeaderSplitGame, "Theme.Transparent");
            this.SetPureIconButtonContent(
                this.BtnHeaderSplitGame,
                "split_v",
                this._splitGameViewActive ? "Theme.AccentHover" : "Theme.TextSecondary",
                12.0f);
            this.BtnHeaderSplitGame.SetToolTip(this.LocText("BtnSplitGameView", "Split Game View"));
        }
        this.SyncViewportContextBarAndRail();
    }

    private void PinLtrNonMirroringSubtrees() {
        if (this.SceneViewport != null) { this.SceneViewport.FlowDirection = "LeftToRight"; }
        if (this.MotionViewport != null) { this.MotionViewport.FlowDirection = "LeftToRight"; }
        if (this.SequencerViewport != null) { this.SequencerViewport.FlowDirection = "LeftToRight"; }
        if (this.GameViewportStage != null) { this.GameViewportStage.FlowDirection = "LeftToRight"; }
        if (this.GameViewport != null) { this.GameViewport.FlowDirection = "LeftToRight"; }
        if (this.GameStatsHudOverlay != null) { this.GameStatsHudOverlay.FlowDirection = "LeftToRight"; }
        if (this.CameraPipImage != null) { this.CameraPipImage.FlowDirection = "LeftToRight"; }
        if (this.GraphShaderPreviewImage != null) { this.GraphShaderPreviewImage.FlowDirection = "LeftToRight"; }
        if (this.CodeWorkbench != null) { this.CodeWorkbench.FlowDirection = "LeftToRight"; }
        if (this.XamlSplitPane != null) { this.XamlSplitPane.FlowDirection = "LeftToRight"; }
        this.ApplyXamlLocalePreviewFlow();
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.FlowDirection = "LeftToRight"; }
        if (this.StateMachineGraph != null) { this.StateMachineGraph.FlowDirection = "LeftToRight"; }
        if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.FlowDirection = "LeftToRight"; }
        if (this.MotionSmGraph != null) { this.MotionSmGraph.FlowDirection = "LeftToRight"; }
        if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.FlowDirection = "LeftToRight"; }
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.FlowDirection = "LeftToRight"; }
        if (this._animEasingCanvas != null) { this._animEasingCanvas.FlowDirection = "LeftToRight"; }
        if (this.TilemapPaletteCanvas != null) { this.TilemapPaletteCanvas.FlowDirection = "LeftToRight"; }
        if (this.SequencerCurveCanvas != null) { this.SequencerCurveCanvas.FlowDirection = "LeftToRight"; }
        if (this.ProfilerChartCanvas != null) { this.ProfilerChartCanvas.FlowDirection = "LeftToRight"; }
        if (this.AssetPreviewImage != null) { this.AssetPreviewImage.FlowDirection = "LeftToRight"; }
        if (this.TexturePreviewImage != null) { this.TexturePreviewImage.FlowDirection = "LeftToRight"; }
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.FlowDirection = "LeftToRight"; }
        if (this.AudioWaveformCanvas != null) { this.AudioWaveformCanvas.FlowDirection = "LeftToRight"; }
        if (this.GltfPreviewImage != null) { this.GltfPreviewImage.FlowDirection = "LeftToRight"; }
        if (this._assetStagePreviewImage != null) { this._assetStagePreviewImage.FlowDirection = "LeftToRight"; }
        if (this._assetStageSliceCanvas != null) { this._assetStageSliceCanvas.FlowDirection = "LeftToRight"; }
        if (this._assetStageWaveformCanvas != null) { this._assetStageWaveformCanvas.FlowDirection = "LeftToRight"; }
        if (this.StatusPerfText != null) { this.StatusPerfText.FlowDirection = "LeftToRight"; }
        if (this.HubProjectDirBox != null) { this.HubProjectDirBox.FlowDirection = "LeftToRight"; }
        if (this.HubOpenPathBox != null) { this.HubOpenPathBox.FlowDirection = "LeftToRight"; }
        if (this.ProjSettingsStartupSceneBox != null) { this.ProjSettingsStartupSceneBox.FlowDirection = "LeftToRight"; }
        if (this.ProjSettingsStartupXamlBox != null) { this.ProjSettingsStartupXamlBox.FlowDirection = "LeftToRight"; }
        if (this.BuildOutputDirBox != null) { this.BuildOutputDirBox.FlowDirection = "LeftToRight"; }
        if (this.BuildExeNameBox != null) { this.BuildExeNameBox.FlowDirection = "LeftToRight"; }
    }

    public string FloatToStr(float v) {
        if (v != v) {
            return "NaN";
        }
        if (!ParseUtil.IsFinite(v) && !((v - v) == 0.0f)) {
            return v < 0.0f ? "-Inf" : "Inf";
        }
        if (v <= -2147483648.0f && v > -2147484000.0f) {
            return "-2147483648";
        }
        bool neg = v < 0.0f;
        float absV = neg ? -v : v;
        if (absV >= 2147483584.0f) {
            if (absV < 2147484000.0f) {
                return (neg ? "-" : "") + "2147483648";
            }
            float millions = absV / 1000000.0f;
            if (millions < 2147483000.0f) {
                float scaledDown = EditorMath.Floorf(millions);
                int hi = (int)scaledDown;
                int lo = EditorMath.RoundToInt(absV - scaledDown * 1000000.0f);
                if (lo < 0) { lo = 0; }
                if (lo >= 1000000) { hi += 1; lo -= 1000000; }
                string loStr = EditorMath.IntToStr(lo);
                while (loStr.Length < 6) { loStr = "0" + loStr; }
                return (neg ? "-" : "") + EditorMath.IntToStr(hi) + loStr;
            }
            int exp = 0;
            float m = absV;
            while (m >= 10.0f && exp < 45) {
                m = m / 10.0f;
                exp += 1;
            }
            int mScaled = EditorMath.RoundToInt(m * 1000.0f);
            if (mScaled >= 10000) {
                mScaled = mScaled / 10;
                exp += 1;
            }
            int mWhole = mScaled / 1000;
            int mFrac = mScaled % 1000;
            string mFracStr = EditorMath.IntToStr(mFrac);
            while (mFracStr.Length < 3) { mFracStr = "0" + mFracStr; }
            return (neg ? "-" : "") + EditorMath.IntToStr(mWhole) + "." + mFracStr + "e+" + EditorMath.IntToStr(exp);
        }
        if (absV >= 200000.0f) {
            return (neg ? "-" : "") + EditorMath.IntToStr(EditorMath.RoundToInt(absV));
        }
        int scaled = EditorMath.RoundToInt(absV * 10000.0f);
        int whole = scaled / 10000;
        int frac = scaled % 10000;
        string fracStr = EditorMath.IntToStr(frac);
        while (fracStr.Length < 4) { fracStr = "0" + fracStr; }
        return (neg ? "-" : "") + EditorMath.IntToStr(whole) + "." + fracStr;
    }

    public string EscapePayloadValue(string val) {
        if (val == null || val.Length == 0) { return ""; }
        string s = val.Replace("\\", "\\\\");
        s = s.Replace("\r", "\\r");
        s = s.Replace("\n", "\\n");
        return s;
    }

    public string EncodePayloadPair(string key, string val) {
        return key + "=" + this.EscapePayloadValue(val) + "\n";
    }

    public void StagePayloadField(string key, string val) {
        if (key == null || key.Length == 0) { return; }
        string safeVal = val == null ? "" : val;
        if (this._stagedKeys == null) {
            this._stagedKeys = new string[0];
            this._stagedValues = new string[0];
        }
        for (int i = 0; i < this._stagedKeys.Length; i += 1) {
            if (this._stagedKeys[i] == key) {
                this._stagedValues[i] = safeVal;
                return;
            }
        }
        this._stagedKeys.Push(key);
        this._stagedValues.Push(safeVal);
    }

    public string HostConsumeStagedPayload() {
        if (this._stagedKeys == null || this._stagedKeys.Length == 0) { return ""; }
        string acc = "";
        for (int i = 0; i < this._stagedKeys.Length; i += 1) {
            acc = acc + this._stagedKeys[i] + "=" + this.EscapePayloadValue(this._stagedValues[i]) + "\n";
        }
        this._stagedKeys = new string[0];
        this._stagedValues = new string[0];
        return acc;
    }

    public void DispatchCommand(string cmd, string encodedPayload) {
        if (cmd == null || cmd.Length == 0) { return; }
        if (this._activeStageDocKind == "xaml" && this._timingTrackDraftDirty &&
            (cmd == "select_document_tab" || cmd == "open_asset" || cmd == "close_document_tab" ||
             cmd == "close_other_document_tabs" || cmd == "close_all_document_tabs" || cmd == "close_saved_document_tabs" ||
             cmd == "breadcrumb_pop" || cmd == "breadcrumb_pop_to" || cmd == "xaml_enter_template_scope" ||
             cmd == "xaml_exit_template_scope" || cmd == "xaml_open_template_original" ||
             cmd == "xaml_edit_template_copy" || cmd == "xaml_edit_data_template_copy" ||
             cmd == "toggle_play" || cmd.StartsWith("hub_open_") || cmd.StartsWith("hub_create_"))) {
            if (!this.CanLeaveStoryboardDraft()) { return; }
        }
        if (cmd == "layout_preset_wide_shelf") {
            this.HostApplyLayoutPreset("wide_shelf");
            return;
        }
        if (this._cmdQueueNames == null) {
            this._cmdQueueNames = new string[0];
            this._cmdQueuePayloads = new string[0];
        }
        this._cmdQueueNames.Push(cmd);
        this._cmdQueuePayloads.Push(encodedPayload == null ? "" : encodedPayload);
    }

    public void EnqueueCommand(string cmd) {
        this.DispatchCommand(cmd, this.HostConsumeStagedPayload());
    }

    public int HostQueuedCommandCount() {
        return this._cmdQueueNames != null ? this._cmdQueueNames.Length : 0;
    }

    public string HostGetQueuedCommandName(int idx) {
        if (this._cmdQueueNames == null || idx < 0 || idx >= this._cmdQueueNames.Length) { return ""; }
        return this._cmdQueueNames[idx];
    }

    public string HostGetQueuedCommandPayload(int idx) {
        if (this._cmdQueuePayloads == null || idx < 0 || idx >= this._cmdQueuePayloads.Length) { return ""; }
        return this._cmdQueuePayloads[idx];
    }

    public void HostClearQueuedCommands() {
        this._cmdQueueNames = new string[0];
        this._cmdQueuePayloads = new string[0];
    }

    public void HostSetPendingAssetPath(string p) {
        this.StagePayloadField("assetPath", p == null ? "" : p);
    }
    public void HostSetPendingSequencerTime(float t) {
        this.StagePayloadField("sequencerTime", this.FloatToStr(t));
    }
    public void HostSetPendingRewindIndex(int idx) {
        this.StagePayloadField("rewindIndex", EditorMath.IntToStr(idx));
    }
    public void HostSetPendingComponentName(string c) {
        this.StagePayloadField("componentName", c == null ? "" : c);
    }
    public void HostSetPendingCodePos(int line0, int col0) {
        this.StagePayloadField("codeLine", EditorMath.IntToStr(line0));
        this.StagePayloadField("codeCol", EditorMath.IntToStr(col0));
    }
    public void HostSetPendingReparent(int entityId, int newParentId) {
        this.StagePayloadField("entityId", EditorMath.IntToStr(entityId));
        this.StagePayloadField("parentEntityId", EditorMath.IntToStr(newParentId));
    }
    public void HostSetPendingInputAction(string act) {
        this.StagePayloadField("keyCode", "0");
        this.StagePayloadField("inputAction", act == null ? "" : act);
    }
    public void HostSetPendingInputKey(int aeroKeyCode) {
        this.StagePayloadField("inputAction", "");
        this.StagePayloadField("keyCode", EditorMath.IntToStr(aeroKeyCode));
    }
    public void HostSetPendingBreakpointLine(int line1Based) {
        this.StagePayloadField("breakpointLine", EditorMath.IntToStr(line1Based));
    }
    public void HostSetPendingWatchExpr(string expr) {
        string safe = expr == null ? "" : expr;
        this.StagePayloadField("watchExpr", safe);
        if (this.DebugWatchBox != null) { this.DebugWatchBox.Text = safe; }
    }
    public void HostSetPendingDapPort(int port) {
        this.StagePayloadField("dapPort", EditorMath.IntToStr(port));
    }
    public void HostSetPendingNewProject(string name, string dir) {
        string safeName = name == null ? "" : name;
        string safeDir = dir == null ? "" : dir;
        this.StagePayloadField("projectName", safeName);
        this.StagePayloadField("projectDir", safeDir);
        if (this.HubProjectNameBox != null) { this.HubProjectNameBox.Text = safeName; }
        if (this.HubProjectDirBox != null) { this.HubProjectDirBox.Text = safeDir; }
    }
    public void HostSetPendingProjectSettings(string name, string startupScene, bool useOfpa) {
        string safeName = name == null ? "" : name;
        string safeScene = startupScene == null ? "" : startupScene;
        this.StagePayloadField("projectName", safeName);
        this.StagePayloadField("startupScene", safeScene);
        this.StagePayloadField("useOfpa", useOfpa ? "1" : "0");
        this.StagePayloadField("extra.hasUseOfpa", "1");
        this._projSettingsOfpaEnabled = useOfpa;
        if (this.ProjSettingsNameBox != null) { this.ProjSettingsNameBox.Text = safeName; }
        if (this.ProjSettingsStartupSceneBox != null) { this.ProjSettingsStartupSceneBox.Text = safeScene; }
        this.UpdateOfpaToggleVisual();
    }
    public void HostSetPendingPropertyEdit(string propPath, float fv, bool bv, string txt) {
        this.StagePayloadField("propPath", propPath == null ? "" : propPath);
        this.StagePayloadField("floatVal", this.FloatToStr(fv));
        this.StagePayloadField("boolVal", bv ? "1" : "0");
        this.StagePayloadField("textPayload", txt == null ? "" : txt);
    }
    public void HostSetPendingGraphNode(string kind, string nodeId) {
        this.StagePayloadField("graphNodeKind", kind == null ? "" : kind);
        this.StagePayloadField("graphNodeId", nodeId == null ? "" : nodeId);
    }
    public void HostSetPendingGraphLink(string fromNode, string fromPin, string toNode, string toPin, string label) {
        this.StagePayloadField("graphFromNode", fromNode == null ? "" : fromNode);
        this.StagePayloadField("graphFromPin", fromPin == null ? "" : fromPin);
        this.StagePayloadField("graphToNode", toNode == null ? "" : toNode);
        this.StagePayloadField("graphToPin", toPin == null ? "" : toPin);
        this.StagePayloadField("graphLinkLabel", label == null ? "" : label);
    }
    public void HostSetPendingXamlClick(float x, float y) {
        this.StagePayloadField("xamlClickX", this.FloatToStr(x));
        this.StagePayloadField("xamlClickY", this.FloatToStr(y));
    }
    public void HostSetPendingXamlResize(float dx, float dy, int handleIndex) {
        this.StagePayloadField("xamlResizeDx", this.FloatToStr(dx));
        this.StagePayloadField("xamlResizeDy", this.FloatToStr(dy));
        this.StagePayloadField("xamlHandleIndex", EditorMath.IntToStr(handleIndex));
    }

    public string LocText(string key, string fallback) {
        string src = "Language-en.xaml";
        if (this._vm != null && this._vm.SelectedLanguage != null &&
            this._vm.SelectedLanguage.Source != null && this._vm.SelectedLanguage.Source.Length > 0) {
            src = this._vm.SelectedLanguage.Source;
        }
        ResourceDictionary dict = ResourceDictionary.GetLocSource(src);
        if (dict != null) {
            DependencyObject box = dict.GetBox(key);
            if (box != null) {
                string s = DependencyObject.UnboxString(box, "");
                if (s != null && s.Length > 0) { return s; }
            }
        }
        return fallback;
    }

    private void RefreshDockTabGroupInstance(DockTabGroup grp) {
        if (grp == null) { return; }
        grp.RefreshTabTitles();
    }

    private void WalkAndRefreshDockTabHeaders(UIElement node) {
        if (node == null) { return; }
        if (node is DockSplitNode) {
            DockSplitNode sp = node as DockSplitNode;
            if (sp != null) {
                this.WalkAndRefreshDockTabHeaders(sp.First);
                this.WalkAndRefreshDockTabHeaders(sp.Second);
            }
            return;
        }
        if (node is DockTabGroup) {
            this.RefreshDockTabGroupInstance(node as DockTabGroup);
        }
    }

    private void RefreshDockGroupTabHeaders(DockZone zone) {
        if (this.MainDock == null) { return; }
        this.RefreshDockTabGroupInstance(this.MainDock.ZoneGroup(zone));
    }

    public void ApplyLocalizedChrome() {
        this.RefreshLocalizedDynamicUi();
    }

    private void ApplyLocButton(Button btn, string textKey, string textFallback, string tipKey, string tipFallback) {
        if (btn == null) { return; }
        btn.SetContent(this.LocText(textKey, textFallback));
        btn.SetToolTip(this.LocText(tipKey, tipFallback));
    }

    private void ApplyLocIconButton(Button btn, string iconName, string iconBrushKey, float iconSize, string tipKey, string tipFallback) {
        if (btn == null) { return; }
        this.SetPureIconButtonContent(btn, iconName, iconBrushKey, iconSize);
        btn.SetToolTip(this.LocText(tipKey, tipFallback));
    }

    private void ApplyLocIconChipButton(Button btn, string iconName, string iconBrushKey, string textKey, string textFallback, string textBrushKey, float iconSize, string tipKey, string tipFallback) {
        if (btn == null) { return; }
        this.SetDualIconButtonContent(btn, iconName, textKey, textFallback, iconBrushKey, textBrushKey, iconSize);
        btn.SetToolTip(this.LocText(tipKey, tipFallback));
    }

    public void RefreshLocalizedDynamicUi() {
        this.InvalidateAssetContextMenu();
        this._newDocTabMenu = null;
        this.EnsurePrefabAccentThemeToken();
        this.BuildTopMenuBar();
        this.EnsureWideShelfLayoutMenuOption();
        this.BuildOutlinerContextMenu();
        if (this.OutlinerTree != null) { this.OutlinerTree.ContextMenu = this.OutlinerContextMenu; }
        this.BuildViewportContextMenu();
        if (this.AssetFolderTree != null) {
            this.AssetFolderTree.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        }
        if (this.AssetListPanel != null) {
            this.AssetListPanel.ContextMenu = this.BuildFolderBackgroundContextMenu(this._currentAssetFolder);
        }
        this.InitializeToolbarVectorIcons();

        this.ApplyLocIconButton(this._btnAddCube, "cube_add", "Theme.AccentHover", 12.0f, "TipAddCube", "Create New 3D Cube Entity");
        this.ApplyLocIconButton(this._btnAddSprite, "sprite_add", "Theme.Success", 12.0f, "TipAddSprite", "Create New 2D Sprite Entity");
        if (this._btnOutlinerAddMenu != null) {
            this._btnOutlinerAddMenu.SetContent(this.BpLoc("BtnOutlinerAdd", "+ Add ▾", "+ 新建 ▾"));
            this._btnOutlinerAddMenu.SetToolTip(this.BpLoc("TipOutlinerAdd", "Create Entity / Light / Camera / UI", "新建实体、光源、摄像机或 UI 挂载"));
        }
        if (this._btnOutlinerCollapseAll != null) {
            this._btnOutlinerCollapseAll.SetToolTip(this.BpLoc("TipOutlinerCollapseAll", "Collapse / Expand All Hierarchy Nodes", "折叠 / 展开全部层级节点"));
        }
        this.ApplyLocIconButton(this._btnDupEnt, "duplicate", "Theme.TextSecondary", 12.0f, "TipDup", "Duplicate Selected Entity (Ctrl+D)");
        this.ApplyLocIconButton(this._btnDelEnt, "trash", "Theme.Danger", 12.0f, "TipDel", "Delete Selected Entity (Delete)");
        this.ApplyLocIconButton(this._btnReparentEnt, "reparent", "Theme.TextSecondary", 12.0f, "TipReparent", "Reparent Selected Entities");
        this.ApplyLocIconButton(this._btnExtractPrefab, "prefab", "Theme.Info", 12.0f, "TipExtractPrefab", "Extract Selected Subtree into a Reusable Prefab");

        this.ApplyLocIconChipButton(this._btnExitIsolation, "exit_iso", "Theme.Purple", "BtnExitIsolation", "Exit Isolation", "Theme.TextSecondary", 11.5f, "TipExitIsolation", "Exit Prefab Isolation & Return to Active Scene");
        if (this._btnDeleteImpactCancel != null) { this._btnDeleteImpactCancel.SetContent(this.LocText("BtnCancel", "Cancel")); }
        if (this._btnDeleteImpactConfirm != null) { this._btnDeleteImpactConfirm.SetContent(this.LocText("BtnConfirmDelete", "Delete")); }

        this.ApplyLocIconChipButton(this._btnProfCapture, "capture", "Theme.Success", "BtnCapture", "Capture", "Theme.TextSecondary", 11.5f, "TipCapture", "Capture World State Snapshot Now");
        this.ApplyLocIconButton(this._btnProfPrev, "rewind", "Theme.TextSecondary", 13.0f, "TipRewindPrev", "Rewind to Previous Snapshot");
        this.ApplyLocIconButton(this._btnProfLatest, "latest", "Theme.TextSecondary", 13.0f, "TipRewindLatest", "Jump to Latest Captured Snapshot");
        this.ApplyLocIconButton(this._btnProfClear, "trash", "Theme.Danger", 13.0f, "TipClear", "Clear All Recorded Rewind Snapshots");
        this.ApplyLocIconChipButton(this._btnProfSetBaseline, "baseline", "Theme.AccentHover", "BtnSetBaselineA", "Set Baseline A", "Theme.TextSecondary", 11.5f, "TipSetBaselineA", "Pin Current RSBS Snapshot as Diff Baseline A");
        this.ApplyLocIconChipButton(this._btnProfDiff, "diff", "Theme.Purple", "BtnDiffSnapshots", "Diff A -> Cur", "Theme.TextSecondary", 11.5f, "TipDiffSnapshots", "Compare RSBS Snapshot A Against Current Snapshot");

        this.ApplyLocIconButton(this._btnDbgContinue, "continue", "Theme.Success", 13.0f, "TipDbgContinue", "Resume Script Execution");
        this.ApplyLocIconButton(this._btnDbgPause, "pause", "Theme.Warning", 13.0f, "TipDbgPause", "Break / Pause Execution");
        this.ApplyLocIconButton(this._btnDbgStepOver, "step_over", "Theme.AccentHover", 13.0f, "TipDbgStepOver", "Step Over Next Line");
        this.ApplyLocIconButton(this._btnDbgStepInto, "step_into", "Theme.AccentHover", 13.0f, "TipDbgStepInto", "Step Into Function Call");
        this.ApplyLocIconButton(this._btnDbgStepOut, "step_out", "Theme.AccentHover", 13.0f, "TipDbgStepOut", "Step Out of Current Frame");
        this.ApplyLocIconChipButton(this._btnDbgEval, "eval", "Theme.AccentHover", "BtnDbgEval", "Evaluate", "Theme.TextSecondary", 11.5f, "TipDbgEval", "Evaluate Watch Expression");

        this.ApplyLocIconButton(this._btnSeqPlay, "play", "Theme.Success", 12.0f, "TipSeqPlay", "Play Sequencer Timeline");
        this.ApplyLocIconButton(this._btnSeqPause, "pause", "Theme.Warning", 12.0f, "TipSeqPause", "Pause Sequencer Timeline");
        this.ApplyLocIconButton(this._btnSeqStop, "stop", "Theme.Danger", 12.0f, "TipSeqStop", "Stop Sequencer & Rewind to Start");
        this.ApplyLocIconChipButton(this._btnSeqAddKey, "keyframe", "Theme.AccentHover", "BtnSeqAddKey", "+Key Pos.X", "Theme.TextSecondary", 11.0f, "TipSeqAddKey", "Insert Transform Position.X Keyframe at Current Time");
        this.ApplyLocIconButton(this._btnSeqAutoKey, "autokey", this._seqAutoKeyOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f, "TipSeqAutoKey", "Toggle Auto-Key Recording on Property Edits");
        this.ApplyLocIconButton(this._btnSeqAddEvent, "event_flag", "Theme.Purple", 12.0f, "TipSeqAddEvent", "Insert Script Event Key at Current Time");
        this.ApplyLocIconButton(this._btnSeqSave, "save", "Theme.Success", 12.0f, "TipSeqSave", "Save Active Sequencer Clip (.aseq)");

        this.ApplyLocIconChipButton(this._btnGraphAddNode, "node_add", "Theme.AccentHover", "BtnGraphAddNode", "+Node", "Theme.TextSecondary", 11.5f, "TipGraphAddNode", "Add Node to Active Visual Graph");
        this.ApplyLocIconButton(this._btnGraphConnect, "connect", "Theme.TextSecondary", 13.0f, "TipGraphConnect", "Connect Visual Graph Nodes");
        this.ApplyLocIconButton(this._btnGraphDelNode, "trash", "Theme.Danger", 13.0f, "TipGraphDelNode", "Remove Selected Visual Graph Node");
        this.ApplyLocIconChipButton(this._btnGraphSaveCompile, "compile", "Theme.Success", "BtnGraphSaveCompile", "Save & Compile", "Theme.TextSecondary", 11.5f, "TipGraphSaveCompile", "Save .agraph and Compile Output");

        this.ApplyLocIconButton(this._btnTmOff, "close", "Theme.TextSecondary", 11.5f, "TipTmOff", "Disable 2D Tilemap Paint Tool");
        this.ApplyLocIconButton(this._btnTmBrush, "brush", "Theme.TextSecondary", 12.0f, "TipTmBrush", "2D Tilemap Brush Paint Mode");
        this.ApplyLocIconButton(this._btnTmEraser, "eraser", "Theme.Danger", 12.0f, "TipTmEraser", "2D Tilemap Eraser Mode");
        this.ApplyLocIconButton(this._btnTmRect, "rect_fill", "Theme.TextSecondary", 12.0f, "TipTmRect", "2D Tilemap Rectangle Fill Mode");
        this.ApplyLocIconButton(this._btnTmFlood, "flood_fill", "Theme.TextSecondary", 12.0f, "TipTmFlood", "2D Tilemap Flood Fill Mode");
        this.ApplyLocIconButton(this._btnTmEyedropper, "eyedropper", "Theme.TextSecondary", 12.0f, "TipTmEyedropper", "2D Tilemap Eyedropper Mode");

        this.ApplyLocIconButton(this._btnXamlSave, "save", "Theme.Success", 12.5f, "TipXamlSave", "Save Active XAML Document to Disk (Ctrl+S)");

        this.ApplyLocIconChipButton(this._btnPrefabApply, "apply", "Theme.Success", "BtnApplyAll", "Apply All", "Theme.TextSecondary", 11.5f, "TipApplyAll", "Apply All Prefab Instance Overrides Back to Source Prefab");
        this.ApplyLocIconChipButton(this._btnPrefabRevert, "reset", "Theme.Danger", "BtnRevertAll", "Revert All", "Theme.TextSecondary", 11.5f, "TipRevertAll", "Revert All Overrides on This Prefab Instance");
        this.ApplyLocIconChipButton(this._btnPrefabOpen, "open_external", "Theme.AccentHover", "BtnOpenPrefab", "Open Prefab", "Theme.TextSecondary", 11.5f, "TipOpenPrefab", "Open Source Prefab in Isolation Stage");
        this.RefreshInspectorAddButtonLabel();
        string cleanScrLbl = this.LocText("BtnAttachScript", "Script");
        if (cleanScrLbl.StartsWith("+ ")) { cleanScrLbl = cleanScrLbl.Substring(2); }
        else if (cleanScrLbl.StartsWith("+")) { cleanScrLbl = cleanScrLbl.Substring(1).Trim(); }
        if (this._btnAttachScript != null) {
            this.SetIconChipContent(this._btnAttachScript, "script", cleanScrLbl, "Theme.Success", "Theme.TextSecondary", 11.0f);
            this._btnAttachScript.SetToolTip(this.LocText("TipAttachScript", "Attach or Detach RealScript Components"));
        }
        this.ApplyLocIconButton(this._btnCodeComplete, "complete", "Theme.AccentHover", 12.5f, "TipComplete", "Trigger IntelliSense Completion (Ctrl+Space)");
        this.ApplyLocIconButton(this._btnCodeFormat, "format", "Theme.TextSecondary", 12.5f, "TipFormat", "Format Active Script (Shift+Alt+F)");
        this.ApplyLocIconChipButton(this._btnCodeSave, "save", "Theme.Success", "BtnSave", "Save", "Theme.TextSecondary", 11.5f, "TipSave", "Save Script & Trigger Hot-Reload (Ctrl+S)");

        if (this._btnVpGrid != null) { this._btnVpGrid.SetToolTip(this.LocText("TipGrid", "Toggle Scene Viewport World Grid")); }
        if (this._btnVpColliders2D != null) { this._btnVpColliders2D.SetToolTip(this.LocText("TipColliders2D", "Toggle 2D Collider Gizmo Overlays")); }
        if (this._btnVpCollidersAll != null) { this._btnVpCollidersAll.SetToolTip(this.LocText("TipCollidersAll", "Toggle 2D & 3D Collider Wireframes")); }
        if (this._btnVpCamGizmos != null) { this._btnVpCamGizmos.SetToolTip(this.LocText("TipCamGizmos", "Toggle Camera Frustum Gizmos")); }
        if (this._btnVpLightGizmos != null) { this._btnVpLightGizmos.SetToolTip(this.LocText("TipLightGizmos", "Toggle Light Gizmos")); }
        if (this._btnVpSurfaceSnap != null) { this._btnVpSurfaceSnap.SetToolTip(this.LocText("TipSurfaceSnap", "Toggle Surface Snap (V)")); }
        if (this._btnRailSelect != null) { this._btnRailSelect.SetToolTip(this.LocText("TipGizmoSelect", "Select Tool (Q)")); }
        if (this._btnRailMove != null) { this._btnRailMove.SetToolTip(this.LocText("TipGizmoMove", "Move Gizmo (W)")); }
        if (this._btnRailRotate != null) { this._btnRailRotate.SetToolTip(this.LocText("TipGizmoRotate", "Rotate Gizmo (E)")); }
        if (this._btnRailScale != null) { this._btnRailScale.SetToolTip(this.LocText("TipGizmoScale", "Scale Gizmo (R)")); }
        if (this._btnRailRect2D != null) { this._btnRailRect2D.SetToolTip(this.LocText("TipGizmoRect", "Rect Transform 2D (T)")); }
        if (this._btnRailFrame != null) { this._btnRailFrame.SetToolTip(this.LocText("MenuFocusSelected", "Focus Selected (F)")); }
        if (this._btnRailTilemapPaint != null) { this._btnRailTilemapPaint.SetToolTip(this.LocText("TipTmBrush", "Tilemap Paint & Brushes")); }
        if (this._btnProjViewTree != null) { this._btnProjViewTree.SetToolTip(this.LocText("TipProjTreeMode", "Compact Hierarchy Tree Mode")); }
        if (this._btnProjViewList != null) { this._btnProjViewList.SetToolTip(this.LocText("LocViewList", "Details List")); }
        if (this._btnProjViewGrid != null) { this._btnProjViewGrid.SetToolTip(this.LocText("TipProjGridMode", "Two-Column Folder & Thumbnail Grid")); }
        if (this._btnXamlExitScope != null) { this._btnXamlExitScope.SetContent(this.LocText("BtnExitTemplateScope", "← Exit Template Scope")); }
        this.ApplyLocIconChipButton(this._btnVpSpace, this._localGizmoSpace ? "local" : "world", this._localGizmoSpace ? "Theme.TextOnAccent" : "Theme.TextSecondary", this._localGizmoSpace ? "BtnSpaceLocal" : "BtnSpaceWorld", this._localGizmoSpace ? "Local" : "World", this._localGizmoSpace ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f, "TipGizmoSpace", "Toggle World / Local Transform Gizmo Space (X)");
        this.ApplyLocIconChipButton(this._btnVpPivot, this._gizmoPivotMode == 1 ? "center" : "pivot", this._gizmoPivotMode == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary", this._gizmoPivotMode == 1 ? "BtnPivotModeCenter" : "BtnPivotModePivot", this._gizmoPivotMode == 1 ? "Center" : "Pivot", this._gizmoPivotMode == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f, "TipPivotMode", "Toggle Pivot / Center Gizmo Origin (Z)");
        this.ApplyLocalizedViewportUi();
        if (this._btnConCollapse != null) { this._btnConCollapse.SetToolTip(this.LocText("TipCollapse", "Collapse Identical Console Entries")); }
        if (this._btnConClear != null) { this._btnConClear.SetToolTip(this.LocText("TipClear", "Clear Console Log")); }

        if (this._btnCatAll != null) { this._btnCatAll.SetContent(this.LocText("FilterAll", "All")); }
        if (this._btnCatScenes != null) { this._btnCatScenes.SetContent(this.LocText("FilterScenes", "Scenes")); }
        if (this._btnCatPrefabs != null) { this._btnCatPrefabs.SetContent(this.LocText("FilterPrefabs", "Prefabs")); }
        if (this._btnCatScripts != null) { this._btnCatScripts.SetContent(this.LocText("FilterScripts", "Scripts")); }
        if (this._btnCatXaml != null) { this._btnCatXaml.SetContent(this.LocText("FilterXaml", "XAML")); }
        if (this._btnCatGraphs != null) { this._btnCatGraphs.SetContent(this.LocText("FilterGraphs", "Graphs")); }
        if (this._btnCatMaterials != null) { this._btnCatMaterials.SetContent(this.LocText("FilterMaterials", "Materials")); }
        if (this._btnCatSeqs != null) { this._btnCatSeqs.SetContent(this.LocText("FilterSeqs", "Seqs")); }
        if (this._btnCatTex != null) { this._btnCatTex.SetContent(this.LocText("FilterTextures", "Tex")); }
        if (this._btnCatGltf != null) { this._btnCatGltf.SetContent(this.LocText("FilterGltf", "glTF")); }
        if (this._btnCatAudio != null) { this._btnCatAudio.SetContent(this.LocText("FilterAudio", "Audio")); }
        this.ApplyLocalizedAssetInspectorUi();
        this.ApplyLocalizedContextInspectorUi();
        this.ApplyLocalizedTilemapPaletteUi();
        this.ApplyLocalizedProjectSettingsUi();
        this.ApplyLocalizedProjectHubUi();
        this.ApplyLocalizedModalsAndSafetyUi();
        if (this.EnumPickersExpander != null) { this.EnumPickersExpander.SetHeader(this.LocText("HdrComponentTools", "Component & Enum Pickers")); }
        if (this.SignalsExpander != null) { this.SignalsExpander.SetHeader(this.LocText("HdrSignals", "Signals")); }

        if (this._paneHierarchy != null) { this._paneHierarchy.Title = this.LocText("PaneHierarchy", "Hierarchy"); }
        if (this._paneProject != null) { this._paneProject.Title = this.LocText("LocDockProject", this.LocText("PaneProject", "Project")); }
        if (this._paneDocumentStage != null) { this._paneDocumentStage.Title = this.LocText("PaneDocumentStage", "Document Stage"); }
        if (this._paneInspector != null) { this._paneInspector.Title = this.LocText("PaneInspector", "Inspector"); }
        if (this._paneAnimation != null) { this._paneAnimation.Title = this.LocText("PaneAnimation", "Animation"); }
        if (this._paneDiagnostics != null) { this._paneDiagnostics.Title = this.LocText("PaneDiagnostics", "Diagnostics"); }
        if (this._paneProfiler != null) { this._paneProfiler.Title = this.LocText("PaneProfiler", "Profiler & Rewind"); }
        if (this._paneDebugger != null) { this._paneDebugger.Title = this.LocText("PaneDebugger", "Debugger"); }
        if (this._paneTilemapPalette != null) { this._paneTilemapPalette.Title = this.LocText("PaneTilemapPalette", "Tilemap Brushes"); }
        if (this._btnSeqCopy != null) { this._btnSeqCopy.SetToolTip(this.LocText("TipSeqCopy", "Copy Selected Keyframes")); }
        if (this._btnSeqPaste != null) { this._btnSeqPaste.SetToolTip(this.LocText("TipSeqPaste", "Paste Keyframes at Playhead")); }
        if (this._btnSeqDelKey != null) { this._btnSeqDelKey.SetToolTip(this.LocText("TipSeqDelete", "Delete Selected Keyframes")); }
        if (this._btnSeqZoomFit != null) { this._btnSeqZoomFit.SetToolTip(this.LocText("TipSeqZoomFit", "Fit Sequencer Curve View")); }
        if (this._btnSeqBezier != null) { this._btnSeqBezier.SetToolTip(this.LocText("TipSeqTangent", "Set Selected Keys to Cubic Bezier")); }
        if (this._btnHistUndo != null) { this._btnHistUndo.SetToolTip(this.LocText("TipUndo", "Undo Last Edit (Ctrl+Z)")); }
        if (this._btnHistRedo != null) { this._btnHistRedo.SetToolTip(this.LocText("TipRedo", "Redo Last Edit (Ctrl+Y)")); }
        if (this._btnHistClear != null) { this._btnHistClear.SetToolTip(this.LocText("TipHistoryClear", "Clear Undo History")); }
        this.ApplyLocIconChipButton(this._btnValScan, "search_scan", "Theme.AccentHover", "BtnScanProject", "Scan Project", "Theme.TextSecondary", 11.5f, "TipScanProject", "Scan Scenes, Materials, Scripts & Asset References");
        this.ApplyLocIconChipButton(this._btnValFixAll, "wrench", "Theme.Success", "BtnFixAll", "Fix All", "Theme.TextSecondary", 11.5f, "TipFixAll", "Apply All Available Quick Fixes (Undoable)");
        if (this._btnValAll != null) { this._btnValAll.SetContent(this.LocText("FilterAll", "All")); }
        if (this._btnValErr != null) { this._btnValErr.SetToolTip(this.LocText("FilterErrors", "Errors")); }
        if (this._btnValWarn != null) { this._btnValWarn.SetToolTip(this.LocText("FilterWarnings", "Warnings")); }
        if (this._btnCrashRecover != null) { this._btnCrashRecover.SetContent(this.LocText("BtnRecover", "Recover")); }
        if (this._btnCrashDiscard != null) { this._btnCrashDiscard.SetContent(this.LocText("BtnDiscard", "Discard")); }
        this.SyncGameToolbarThemeBrushes();

        if (this.OutlinerSearchBox != null) {
            this.OutlinerSearchBox.PlaceholderText = this.LocText("FilterHierarchyPlaceholder", "Filter hierarchy...");
        }
        if (this.AssetSearchBox != null) {
            this.AssetSearchBox.PlaceholderText = this.LocText("FilterAssetsPlaceholder", "Filter assets...");
        }
        if (this._motionHierSearchBox != null) {
            this._motionHierSearchBox.PlaceholderText = this.LocText("MotHierFilterPlaceholder", "Filter bones, vectors, hitboxes...");
        }
        if (this._anim2dHierSearchBox != null) {
            this._anim2dHierSearchBox.PlaceholderText = this.BpLoc("FilterNodesPlaceholder", "Filter Nodes...", "过滤节点...");
        }
        if (this._btnProjModeAssets != null) { this._btnProjModeAssets.SetContent(this.LocText("TabProjectAssets", "Assets")); }
        if (this._btnProjModeResources != null) {
            int resCnt = this._xamlResKeys != null ? this._xamlResKeys.Length : 0;
            this._btnProjModeResources.SetContent(
                this.LocText("TabProjectResources", "Resources") + " (" + EditorMath.IntToStr(resCnt) + ")");
        }
        if (this.ConsoleSearchBox != null) {
            this.ConsoleSearchBox.PlaceholderText = this.LocText("FilterLogsPlaceholder", "Filter logs...");
        }
        this.ApplyLocalizedContentDrawerUi();
        if (this.MainDock != null) {
            this.WalkAndRefreshDockTabHeaders(this.MainDock.RootDockNode());
        }
        this.SyncRtlLayoutDetails();
        this.RebuildOutlinerTree();
        if (this._mHierIds != null && this._mHierIds.Length > 0) {
            this.RefreshMotionHierarchyChrome();
        } else {
            this.RebuildMotionHierarchyTree();
        }
        this.RebuildProjectXamlResourcesList();
        this.RefreshMotionStageChrome();
        this.RefreshDesignDataPresetButtons();
        this.SyncAllSplitRsStageButtons();
        this.RefreshSplitRsPaneChrome();
        if (this._btnXamlBackdropPill != null) {
            this._btnXamlBackdropPill.SetContent(this.LocText("BtnLiveBackdrop", "Live Backdrop"));
        }
        this.RefreshSequencerStageChrome();
        this.RefreshAnimTimelineChrome();
        this.RefreshAnimEasingChrome();
        this.RebuildConsoleRows();
        this.RebuildHistoryRows();
        this.RebuildValidatorRows();
        this.RefreshDiagnosticsHeaderLocalization();
        this.RefreshBuildAndPublishModalLocalization();
        this.ApplyThemeToBuiltInControls();
    }

    private void SyncRtlLayoutDetails() {
        if (this.AssetTreeBorder != null) {
            this.AssetTreeBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        }
    }

    public void OnLanguageSwitched(bool notifyHost) {
        UIElement prevFocused = InputDispatcher.FocusedElement();
        if (this._vm != null && this._vm.SelectedLanguage != null) {
            this.ActiveLanguageCode = this._vm.SelectedLanguage.Code;
            if (this._vm.SelectedLanguage.Source != null && this._vm.SelectedLanguage.Source.Length > 0) {
                this.SetPropertyValue("aero:Loc.Source", DependencyObject.BoxString(this._vm.SelectedLanguage.Source));
            }
            if (this.LanguageSelector != null && (this.LanguageSelector.SelectedItem as StudioLanguage) != this._vm.SelectedLanguage) {
                this.LanguageSelector.SelectedItem = this._vm.SelectedLanguage;
            }
        }
        BindingEngine.Flush();
        this.RefreshLocalizedDynamicUi();
        if (prevFocused != null && prevFocused is TextBox && InputDispatcher.FocusedElement() != prevFocused) {
            prevFocused.Focus();
        }
        if (notifyHost) {
            this.DispatchCommand("language_changed", this.EncodePayloadPair("textPayload", this.ActiveLanguageCode));
        }
    }

    public bool SelectLanguageByIndex(int index) {
        if (this._vm != null && this._vm.SelectLanguageByIndex(index)) {
            this.OnLanguageSwitched(false);
            return true;
        }
        return false;
    }

    public bool SelectLanguageByCode(string code) {
        if (this._vm != null && this._vm.SelectLanguageByCode(code)) {
            this.OnLanguageSwitched(false);
            return true;
        }
        return false;
    }

    public void NextLanguage() {
        if (this._vm != null) {
            this._vm.NextLanguage();
            this.OnLanguageSwitched(false);
        }
    }

    public void HostBeginKeybindings(string presetName) {
        this._activeKeybindingPreset = (presetName != null && presetName.Length > 0) ? presetName : "UnityUe";
        this._kbActionIds = new string[0];
        this._kbKeyCodes = new int[0];
        this._kbModifiers = new int[0];
        this._kbContexts = new string[0];
    }

    public void HostAddKeybinding(string actionId, int keyCode, int modifiers, string context) {
        if (actionId == null || actionId.Length == 0 || keyCode <= 0) { return; }
        this._kbActionIds.Push(actionId);
        this._kbKeyCodes.Push(keyCode);
        this._kbModifiers.Push(modifiers);
        this._kbContexts.Push(context == null || context.Length == 0 ? "global" : context);
    }

    public void HostCommitKeybindings() {
        this.UpdateViewportToolbarDynamicText();
        this.BuildViewportContextMenu();
        if (this.EditorPreferencesPopup != null && this.EditorPreferencesPopup.IsOpen) {
            this.RefreshEditorPreferencesModalUi();
        }
    }

    public string ActiveKeybindingPreset() {
        return this._activeKeybindingPreset;
    }

    public void HostSelectKeybindingPreset(string presetName) {
        string p = (presetName == null || presetName.Length == 0) ? "UnityUe" : presetName;
        this.DispatchCommand("set_keybinding_preset", this.EncodePayloadPair("textPayload", p));
    }

    public bool IsTextInputFocused() {
        UIElement el = InputDispatcher.FocusedElement();
        int guard = 0;
        while (el != null && guard < 32) {
            if (el is TextBox || el is PasswordBox || el is CodeEditorView) {
                return true;
            }
            el = el.Parent;
            guard += 1;
        }
        return false;
    }

    private bool IsAnyModalOpen() {
        if (this.ModalScrimLayer != null && this.ModalScrimLayer.Visibility == Visibility.Visible) { return true; }
        if (this.IsBuildPublishModalOpen()) { return true; }
        if (this.QuickOpenPopup != null && this.QuickOpenPopup.IsOpen) { return true; }
        if (this.ProjectHubPopup != null && this.ProjectHubPopup.IsOpen) { return true; }
        if (this.ProjectSettingsPopup != null && this.ProjectSettingsPopup.IsOpen) { return true; }
        if (this.EditorPreferencesPopup != null && this.EditorPreferencesPopup.IsOpen) { return true; }
        if (this.SaveCustomLayoutPopup != null && this.SaveCustomLayoutPopup.IsOpen) { return true; }
        if (this.DeleteImpactPopup != null && this.DeleteImpactPopup.IsOpen) { return true; }
        if (this.CrashRecoveryPopup != null && this.CrashRecoveryPopup.IsOpen) { return true; }
        if (this.XamlBindingBuilderPopup != null && this.XamlBindingBuilderPopup.IsOpen) { return true; }
        if (this.UndoHistoryPopup != null && this.UndoHistoryPopup.IsOpen) { return true; }
        if (this.DirtyCloseConfirmPopup != null && this.DirtyCloseConfirmPopup.IsOpen) { return true; }
        return false;
    }

    public bool IsSameElement(UIElement a, UIElement b) {
        if (a == null || b == null) { return false; }
        if (ParseUtil.IsValidHandle(a.__nativeHandle) && ParseUtil.IsValidHandle(b.__nativeHandle)) {
            return a.__nativeHandle == b.__nativeHandle;
        }
        return false;
    }

    private bool IsElementInside(UIElement child, UIElement ancestor) {
        if (child == null || ancestor == null) { return false; }
        UIElement cur = child;
        int guard = 0;
        while (cur != null && guard < 40) {
            if (this.IsSameElement(cur, ancestor)) { return true; }
            cur = cur.Parent;
            guard += 1;
        }
        return false;
    }

    private string ActiveShortcutContext() {
        if (this._viewportRightDown) { return "viewport_fly"; }
        UIElement focused = InputDispatcher.FocusedElement();
        if (this._isPlayMode && this.IsElementInside(focused, this.GameViewport)) { return ""; }
        if (this.IsElementInside(focused, this.StateMachineGraph) ||
            this.IsElementInside(focused, this.GraphOverlayCanvas) ||
            this.IsElementInside(focused, this.MotionViewport) ||
            this.IsElementInside(focused, this.MotionSmGraph) ||
            this.IsElementInside(focused, this.SequencerCurveCanvas) ||
            this.IsElementInside(focused, this.TilemapPaletteCanvas) ||
            this.IsElementInside(focused, this.XamlAdornerCanvas) ||
            this.IsElementInside(focused, this.CodeWorkbench) ||
            this.IsElementInside(focused, this.XamlCodeWorkbench)) {
            return "authoring";
        }
        if (this.IsElementInside(focused, this.SceneViewport)) { return "viewport"; }
        if (this.IsElementInside(focused, this.OutlinerTree) || this._lastInteractedPaneId == "hierarchy" || this._lastInteractedPaneId == "outliner") { return "outliner"; }
        if (this._activeStageDocKind == "motion") { return "authoring"; }
        if (this._lastInteractedPaneId == "document_stage" || this._lastInteractedPaneId == "viewport" || this._activeStageDocKind == "scene") { return "viewport"; }
        return "global";
    }

    public string MatchKeybindingAction(int aeroKeyCode, int modifiers, string context) {
        if (aeroKeyCode <= 0 || this._kbActionIds == null) { return ""; }
        if (context != null && context.Length > 0 && context != "global") {
            for (int i = 0; i < this._kbActionIds.Length; i += 1) {
                if (this._kbContexts[i] == context &&
                    this._kbKeyCodes[i] == aeroKeyCode &&
                    this._kbModifiers[i] == modifiers) {
                    return this._kbActionIds[i];
                }
            }
        }
        for (int i = 0; i < this._kbActionIds.Length; i += 1) {
            if (this._kbContexts[i] == "global" &&
                this._kbKeyCodes[i] == aeroKeyCode &&
                this._kbModifiers[i] == modifiers) {
                return this._kbActionIds[i];
            }
        }
        return "";
    }

    private bool DispatchMatchedKeyAction(string actionId) {
        if (actionId == null || actionId.Length == 0) { return false; }
        if (actionId == "edit.undo") { this.DispatchCommand("undo", ""); return true; }
        if (actionId == "edit.redo") { this.DispatchCommand("redo", ""); return true; }
        if (actionId == "file.save") { this.RequestSaveActiveDocument(); return true; }
        if (actionId == "file.save_all") { this.RequestSaveAll(); return true; }
        if (actionId == "doc.close_tab") { return this.CloseActiveDocumentTabShortcut(); }
        if (actionId == "doc.next_tab") { return this.CycleDocumentTabShortcut(1); }
        if (actionId == "doc.prev_tab") { return this.CycleDocumentTabShortcut(-1); }
        if (actionId == "edit.preferences") { this.HostOpenEditorPreferences(); return true; }
        if (actionId == "pane.maximize") { this.HostToggleMaximizeActivePane(); return true; }
        if (actionId == "pie.toggle_play") { this.DispatchCommand("toggle_play", ""); return true; }
        if (actionId == "pie.eject_camera") { this.DispatchCommand("eject_camera", ""); return true; }
        if (actionId == "outliner.rename") { this.BeginOutlinerRenameSelected(); return true; }
        if (actionId == "edit.duplicate") { this.DispatchCommand("duplicate_entity", ""); return true; }
        if (actionId == "edit.delete") { this.DispatchCommand("delete_entity", ""); return true; }
        if (actionId == "viewport.gizmo_select") { this.DispatchCommand("gizmo_select", ""); return true; }
        if (actionId == "viewport.gizmo_translate") { this.DispatchCommand("gizmo_translate", ""); return true; }
        if (actionId == "viewport.gizmo_rotate") { this.DispatchCommand("gizmo_rotate", ""); return true; }
        if (actionId == "viewport.gizmo_scale") { this.DispatchCommand("gizmo_scale", ""); return true; }
        if (actionId == "viewport.gizmo_rect" || actionId == "viewport.gizmo_rect2d") {
            this._vpRect2DToolActive = true;
            this._selectToolOnly = false;
            this.DispatchCommand("gizmo_rect2d", "");
            this.SyncViewportContextBarAndRail();
            return true;
        }
        if (actionId == "viewport.focus") { this.DispatchCommand("focus_selected", ""); return true; }
        if (actionId == "viewport.toggle_space") { this.DispatchCommand("toggle_gizmo_space", ""); return true; }
        if (actionId == "viewport.toggle_snap") { this.DispatchCommand("gizmo_toggle_snap", ""); return true; }
        if (actionId == "viewport.toggle_2d_3d") { this.DispatchCommand("toggle_2d_3d", ""); return true; }
        if (actionId == "viewport.toggle_grid") { this.DispatchCommand("toggle_grid", ""); return true; }
        if (actionId == "viewport.toggle_pivot_mode") { this.DispatchCommand("toggle_gizmo_pivot_mode", ""); return true; }
        if (actionId == "viewport.toggle_surface_snap") { this.DispatchCommand("gizmo_toggle_surface_snap", ""); return true; }
        if (actionId.StartsWith("viewport.bookmark_set_")) {
            string s = actionId.Substring(22);
            this.DispatchCommand("viewport_bookmark_set", this.EncodePayloadPair("rewindIndex", s));
            return true;
        }
        if (actionId.StartsWith("viewport.bookmark_goto_")) {
            string s = actionId.Substring(23);
            this.DispatchCommand("viewport_bookmark_goto", this.EncodePayloadPair("rewindIndex", s));
            return true;
        }
        return false;
    }

    private string FindFocusedDockPaneId() {
        UIElement cur = InputDispatcher.FocusedElement();
        int guard = 0;
        while (cur != null && guard < 40) {
            if (cur is DockPane) {
                DockPane dp = cur as DockPane;
                if (dp != null && dp.PaneId != null && dp.PaneId.Length > 0) {
                    return dp.PaneId;
                }
            }
            if (this.IsSameElement(cur, this.SceneViewport) || this.IsSameElement(cur, this.MotionViewport) ||
                this.IsSameElement(cur, this.SequencerViewport) || this.IsSameElement(cur, this.GameViewport) ||
                this.IsSameElement(cur, this.CodeWorkbench) || this.IsSameElement(cur, this.PaneRootXaml) ||
                this.IsSameElement(cur, this.XamlSplitPane) || this.IsSameElement(cur, this.StateMachineGraph) ||
                this.IsSameElement(cur, this.PaneRootMotionStage) || this.IsSameElement(cur, this.PaneRootSequencerStage) ||
                this.IsSameElement(cur, this.PaneRootDocumentStage)) { return "document_stage"; }
            if (this.IsSameElement(cur, this.PaneRootXamlObjects) || this.IsSameElement(cur, this.OutlinerTree) ||
                this.IsSameElement(cur, this.OutlinerSearchBox) || this.IsSameElement(cur, this._hierarchyMotionView) ||
                this.IsSameElement(cur, this._motionHierSearchBox) || this.IsSameElement(cur, this._anim2dNavTree) ||
                this.IsSameElement(cur, this._anim2dHierSearchBox) || this.IsSameElement(cur, this.PaneRootHierarchy)) { return "hierarchy"; }
            if ((this._motionStageMode != "statemachine" && this.IsSameElement(cur, this.MotionSmGraph)) || this.IsSameElement(cur, this._animTimelineDopeCanvas) ||
                this.IsSameElement(cur, this._animEasingCanvas)) { return "animation"; }
            if (this.IsSameElement(cur, this.EntityInspector)) { return "inspector"; }
            if (this.IsSameElement(cur, this.AssetFolderTree) || this.IsSameElement(cur, this.AssetListPanel) || this.IsSameElement(cur, this.AssetSearchBox)) { return "project"; }
            if (this.IsSameElement(cur, this.ConsoleLogList) || this.IsSameElement(cur, this.ConsoleSearchBox) ||
                this.IsSameElement(cur, this.ValidatorIssuesList) || this.IsSameElement(cur, this.PaneRootDiagnostics)) { return "diagnostics"; }
            if (this.IsSameElement(cur, this.PaneRootXamlStoryboard) || this.IsSameElement(cur, this.PaneRootSequencer) ||
                this.IsSameElement(cur, this.PaneRootAnimation)) { return "animation"; }
            cur = cur.Parent;
            guard += 1;
        }
        return "";
    }

    public void HostSetLastInteractedPaneId(string paneId) {
        if (paneId != null && paneId.Length > 0) {
            this._lastInteractedPaneId = paneId;
        }
    }

    public void HostClearViewportFlyInput() {
        this._viewportRightDown = false;
        this._flyKeysMask = 0;
    }

    public string LastInteractedPaneId() {
        return this._lastInteractedPaneId;
    }

    public bool HostToggleMaximizeActivePane() {
        if (this.MainDock == null) { return false; }
        bool ok = false;
        if (this.MainDock.IsPaneMaximized) {
            ok = this.MainDock.RestoreMaximizedPane();
        } else {
            string targetPane = this._lastInteractedPaneId;
            if (targetPane == null || targetPane.Length == 0) {
                targetPane = this.FindFocusedDockPaneId();
            }
            if (targetPane != null && targetPane.Length > 0) {
                ok = this.MainDock.MaximizePane(targetPane);
            } else {
                ok = this.MainDock.ToggleMaximizeActivePane();
            }
        }
        this.ApplyThemeToBuiltInControls();
        this.DispatchCommand("layout_dirty", "");
        return ok;
    }

    public bool IsAnyPaneMaximized() {
        return this.MainDock != null && this.MainDock.IsPaneMaximized;
    }

    public bool CloseActiveDocumentTabShortcut() {
        if (this._docTabPaths == null || this._docTabPaths.Length == 0) { return false; }
        string targetPath = this._activeStageDocPath;
        if (targetPath == null || targetPath.Length == 0) {
            for (int i = 0; i < this._docTabPaths.Length && i < this._docTabActive.Length; i += 1) {
                if (this._docTabActive[i]) {
                    targetPath = this._docTabPaths[i];
                    break;
                }
            }
        }
        if (targetPath == null || targetPath.Length == 0) { return false; }
        string enc = this.EncodePayloadPair("assetPath", targetPath) +
                     this.EncodePayloadPair("textPayload", targetPath);
        this.DispatchCommand("close_document_tab", enc);
        return true;
    }

    public bool CycleDocumentTabShortcut(int stepDelta) {
        if (this._docTabPaths == null || this._docTabPaths.Length <= 1) { return false; }
        int count = this._docTabPaths.Length;
        int curIdx = 0;
        for (int i = 0; i < count && i < this._docTabActive.Length; i += 1) {
            if (this._docTabActive[i]) {
                curIdx = i;
                break;
            }
        }
        int nextIdx = ((curIdx + stepDelta) % count + count) % count;
        string nextPath = this._docTabPaths[nextIdx];
        if (nextPath == null || nextPath.Length == 0) { return false; }
        string enc = this.EncodePayloadPair("assetPath", nextPath) +
                     this.EncodePayloadPair("textPayload", nextPath);
        this.DispatchCommand("select_document_tab", enc);
        return true;
    }

    public string MaximizedPaneId() {
        return this.MainDock != null ? this.MainDock.MaximizedPaneId : "";
    }

    public bool IsPreviewStopChord(KeyEventArgs e) {
        if (e == null) { return false; }
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
        return !ctrl && !alt && ((shift && e.Key == KeyCode.Escape) || (!shift && e.Key == KeyCode.F5));
    }

    public bool HasRuntimeSurfaceKeyboardFocus() {
        UIElement f = InputDispatcher.FocusedElement();
        if (this._xamlInlinePreviewOn && this.IsElementInside(f, this.XamlInlinePreviewSurface)) { return true; }
        return this._inPlacePlayActive && !this._pieEjected && this.IsElementInside(f, this.GameViewport);
    }

    public void HostRememberPreviewEditFocus() {
        if (this._previewReturnPending) { return; }
        this._previewReturnPending = true;
        this._previewReturnFocus = InputDispatcher.FocusedElement();
        this._previewReturnPane = this._lastInteractedPaneId;
    }

    public void HostRestorePreviewEditFocus() {
        if (!this._previewReturnPending) { return; }
        this._previewReturnPending = false;
        UIElement previous = this._previewReturnFocus;
        this._previewReturnFocus = null;
        if (this._previewReturnPane != null && this._previewReturnPane.Length > 0) {
            this._lastInteractedPaneId = this._previewReturnPane;
        }
        this._previewReturnPane = "";
        if (previous != null && previous.Focusable && this.IsElementAttachedToWindow(previous)) {
            previous.Focus();
        } else if (this._activeStageDocKind == "xaml" && this.XamlAdornerCanvas != null &&
                   this.IsElementAttachedToWindow(this.XamlAdornerCanvas)) {
            this.XamlAdornerCanvas.Focus();
        } else {
            this.RecoverDetachedFocus(null);
        }
    }

    public void OnShellPreviewKeyDown(KeyEventArgs e) {
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());

        if (this._recordingKbActionId != null && this._recordingKbActionId.Length > 0) {
            if (e.Key == KeyCode.Escape) {
                this._recordingKbActionId = "";
                this._recordingKbContext = "";
                this.RebuildEditorPreferencesKeybindingRows();
                e.Handled = true;
                return;
            }
            int recKey = this.KeyCodeToAeroInt(e.Key);
            if (recKey > 0) {
                string actId = this._recordingKbActionId;
                string actCtx = (this._recordingKbContext != null && this._recordingKbContext.Length > 0) ? this._recordingKbContext : "global";
                this._recordingKbActionId = "";
                this._recordingKbContext = "";
                string kbPayload = this.EncodePayloadPair("inputAction", actId)
                    + this.EncodePayloadPair("keyCode", EditorMath.IntToStr(recKey))
                    + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                    + this.EncodePayloadPair("extra.context", actCtx);
                this.DispatchCommand("set_keybinding", kbPayload);
                this.RebuildEditorPreferencesKeybindingRows();
                e.Handled = true;
                return;
            }
        }

        if (this._xamlPreviewEnvMenu != null && this._xamlPreviewEnvMenu.IsOpen) {
            if (e.Key == KeyCode.Escape) {
                this._xamlPreviewEnvMenu.IsOpen = false;
                if (this._btnXamlPreviewEnvMenu != null) { this._btnXamlPreviewEnvMenu.Focus(); }
            }
            // The ContextMenu is an overlay. Do not send its navigation keys to
            // the artboard underneath even if the popup has not taken focus.
            e.Handled = true;
            return;
        }
        bool ownsRuntimeInput = this.HasRuntimeSurfaceKeyboardFocus();
        bool previewActive = this._xamlInlinePreviewOn || this._inPlacePlayActive || this._isPlayStarting;
        if (!ctrl && !alt && shift && e.Key == KeyCode.Escape && previewActive) {
            if (!e.IsRepeat) { this.DispatchCommand("stop", ""); }
            e.Handled = true;
            return;
        }
        if (!ctrl && !alt && !shift && e.Key == KeyCode.F5 &&
            (this._activeStageDocKind == "xaml" || previewActive) && !this.IsAnyModalOpen()) {
            if (!e.IsRepeat) { this.DispatchCommand("toggle_play", ""); }
            e.Handled = true;
            return;
        }
        // Let the focused runtime receive ordinary keys, including Escape, before
        // editor navigation, tool shortcuts, or any document-level mutation.
        if (ownsRuntimeInput) { return; }
        if (this.XamlDataOwnsShortcut(e, ctrl, shift, alt)) { e.Handled = true; return; }
        if (e.Key == KeyCode.Escape && this._dndKind == "xaml_data_field" &&
            (this._dndCandidate || this._dndActive)) {
            this.ClearDragVisuals();
            this.ReleaseMouseCapture();
            e.Handled = true;
            return;
        }

        // A captured timeline gesture owns Esc before template breadcrumbs.
        if (e.Key == KeyCode.Escape && this._activeStageDocKind == "xaml" &&
            this._sbTimelineDragKeySpecs != null) {
            this.OnStoryboardDopeKeyDown(e);
            if (e.Handled) { return; }
        }

        if (e.Key == KeyCode.Escape) {
            if (this._entityEyedropperPropPath != null && this._entityEyedropperPropPath.Length > 0) {
                this._entityEyedropperPropPath = "";
                this.HostShowViewportToast(this.BpLoc("ToastEyedropperCancelled", "Entity eyedropper cancelled", "已取消实体吸管拾取"));
                e.Handled = true;
                return;
            }
            if (this._dndActive || this._dndCandidate) {
                this.CancelActiveDrag();
                e.Handled = true;
                return;
            }
            if (this._renamingEntityId != 0) {
                this.CancelOutlinerRename();
                e.Handled = true;
                return;
            }
            if (this._renamingXamlElemId >= 0) {
                this.CancelXamlElementRename();
                e.Handled = true;
                return;
            }
            if (this.XamlBindingBuilderPopup != null && this.XamlBindingBuilderPopup.IsOpen) {
                this.XamlBindingBuilderPopup.IsOpen = false;
                e.Handled = true;
                return;
            }
            if (this._renamingAssetPath != null && this._renamingAssetPath.Length > 0) {
                this.CancelAssetRename();
                e.Handled = true;
                return;
            }
            if (this.DeleteImpactPopup != null && this.DeleteImpactPopup.IsOpen) {
                this.HostCloseDeleteImpactModal();
                e.Handled = true;
                return;
            }
            if (this.QuickOpenPopup != null && this.QuickOpenPopup.IsOpen) {
                this.HostCloseQuickOpen();
                e.Handled = true;
                return;
            }
            if (this.IsProjectHubVisible()) {
                this.DismissProjectHub();
                e.Handled = true;
                return;
            }
            if (this.ProjectSettingsPopup != null && this.ProjectSettingsPopup.IsOpen) {
                this.HostCloseProjectSettings();
                e.Handled = true;
                return;
            }
            if (this.EditorPreferencesPopup != null && this.EditorPreferencesPopup.IsOpen) {
                this.HostCloseEditorPreferences();
                e.Handled = true;
                return;
            }
            if (this.SaveCustomLayoutPopup != null && this.SaveCustomLayoutPopup.IsOpen) {
                this.HostCloseSaveCustomLayoutModal();
                e.Handled = true;
                return;
            }
            if (this._overlayContentDrawerOpen) {
                this.CloseOverlayContentDrawer();
                e.Handled = true;
                return;
            }
            if (this.UndoHistoryPopup != null && this.UndoHistoryPopup.IsOpen) {
                this.HostCloseUndoHistoryDialog();
                e.Handled = true;
                return;
            }
            if (this.DirtyCloseConfirmPopup != null && this.DirtyCloseConfirmPopup.IsOpen) {
                this.HostCloseDirtyCloseConfirmModal();
                e.Handled = true;
                return;
            }
            if (this.IsBuildPublishModalOpen()) {
                this.HostCloseBuildPublishModal();
                e.Handled = true;
                return;
            }
            if (this._activeStudioModalId != null && this._activeStudioModalId.Length > 0 && this._activeStudioModalId != "crash_recovery") {
                this.CloseStudioModal(this._activeStudioModalId);
                e.Handled = true;
                return;
            }
            if (this._vpGizmoDragActive) {
                this._vpGizmoDragActive = false;
                this.DispatchCommand("cancel_gizmo_drag", "");
                e.Handled = true;
                return;
            }
            if (this._marqueeVisible) {
                this.HostSetViewportMarqueeRect(false, 0.0f, 0.0f, 0.0f, 0.0f);
                this.DispatchCommand("cancel_viewport_marquee", "");
                e.Handled = true;
                return;
            }
        }
        if (this.IsAnyModalOpen()) {
            return;
        }
        if (e.Key == KeyCode.Escape && !this.IsTextInputFocused() &&
            !this._isPlayMode && !this._xamlInlinePreviewOn &&
            this._breadcrumbLabels != null && this._breadcrumbLabels.Length > 1) {
            this.DispatchCommand("breadcrumb_pop", "");
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.P) {
            this.HostOpenQuickOpen(shift);
            e.Handled = true;
            return;
        }
        if (ctrl && alt && !shift && e.Key == KeyCode.S) {
            this.HostOpenEditorPreferences();
            e.Handled = true;
            return;
        }
        if (ctrl && !alt && !shift && e.Key == KeyCode.Space) {
            UIElement foc = InputDispatcher.FocusedElement();
            if (!this.IsElementInside(foc, this.CodeWorkbench) && !this.IsElementInside(foc, this.XamlCodeWorkbench)) {
                this.ToggleOverlayContentDrawer();
                e.Handled = true;
                return;
            }
        }
        if (ctrl && !shift && !alt && e.Key == KeyCode.W) {
            if (this.CloseActiveDocumentTabShortcut()) {
                e.Handled = true;
                return;
            }
        }
        if (ctrl && !alt && e.Key == KeyCode.Tab) {
            if (this.CycleDocumentTabShortcut(shift ? -1 : 1)) {
                e.Handled = true;
                return;
            }
        }
        if (shift && alt && e.Key == KeyCode.F) {
            this.RequestCodeFormat();
            e.Handled = true;
            return;
        }

        if (shift && !ctrl && !alt && e.Key == KeyCode.A && !this.IsTextInputFocused()) {
            if (this._activeStageDocKind == "xaml") {
                this.OpenXamlQuickInsertPopup();
                e.Handled = true;
                return;
            } else if (this._activeStageDocKind == "motion") {
                this.OpenMotionHierarchyQuickAddMenu(this._btnMHierAddBone);
                e.Handled = true;
                return;
            } else if (this._activeStageDocKind == "scene" && (this._capScene3D || this._capScene2D)) {
                this.OpenOutlinerQuickAddMenu();
                e.Handled = true;
                return;
            } else if (this._activeStageDocKind == "graph") {
                this.DispatchCommand("graph_add_node", "");
                e.Handled = true;
                return;
            }
        }

        if (alt && !ctrl && !shift && this._activeStageDocKind == "xaml") {
            if (e.Key == KeyCode.D1 || e.Key == KeyCode.D2 || e.Key == KeyCode.D3 || e.Key == KeyCode.D4) {
                this.OnXamlArtboardKeyDown(e);
                if (e.Handled) { return; }
            }
        }

        if (this.IsTextInputFocused()) {
            if (this._viewportRightDown || this._flyKeysMask != 0) {
                this._viewportRightDown = false;
                this._flyKeysMask = 0;
                this.DispatchCommand("viewport_fly_state", this.EncodePayloadPair("modifiers", "0"));
                this.DispatchCommand("clear_viewport_fly", "");
            }
            if (ctrl && !alt && e.Key == KeyCode.S) {
                if (shift) { this.RequestSaveAll(); }
                else { this.RequestSaveActiveDocument(); }
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.F5) {
                this.DispatchCommand("toggle_play", "");
                e.Handled = true;
                return;
            }
            // Let focused CodeEditorView / TextBox handle Ctrl+Z / Ctrl+Y / Ctrl+X/C/V/A locally without leaking to scene undo!
            return;
        }

        int aeroKey = this.KeyCodeToAeroInt(e.Key);
        if (this._viewportRightDown) {
            string flyAct = this.MatchKeybindingAction(aeroKey, 0, "viewport_fly");
            if (flyAct.Length > 0) {
                int bit = 0;
                if (flyAct == "viewport.fly_forward") { bit = 1; }
                else if (flyAct == "viewport.fly_backward") { bit = 2; }
                else if (flyAct == "viewport.fly_left") { bit = 4; }
                else if (flyAct == "viewport.fly_right") { bit = 8; }
                else if (flyAct == "viewport.fly_up") { bit = 16; }
                else if (flyAct == "viewport.fly_down") { bit = 32; }
                if (bit > 0) {
                    if ((this._flyKeysMask / bit) % 2 == 0) {
                        this._flyKeysMask = this._flyKeysMask + bit;
                    }
                    string flyPayload = this.EncodePayloadPair("modifiers", EditorMath.IntToStr(this._flyKeysMask))
                        + this.EncodePayloadPair("extra.shift", shift ? "1" : "0");
                    this.DispatchCommand("viewport_fly_state", flyPayload);
                    e.Handled = true;
                    return;
                }
            }
        }

        string ctx = this.ActiveShortcutContext();
        if (ctx.Length > 0) {
            string act = this.MatchKeybindingAction(aeroKey, e.Modifiers, ctx);
            if (ctx == "authoring" && (act == "edit.delete" || act == "edit.duplicate")) {
                act = "";
            }
            if (act.Length > 0 && this.DispatchMatchedKeyAction(act)) {
                e.Handled = true;
                return;
            }
        }

        if (this._activeStageDocKind == "motion" &&
            (this.IsElementInside(InputDispatcher.FocusedElement(), this.MotionViewport) ||
             this._lastInteractedPaneId == "document_stage")) {
            this.OnMotionViewportKeyDown(e);
            if (e.Handled) { return; }
        }
        if (this._activeStageDocKind == "xaml" &&
            (this._lastInteractedPaneId == "hierarchy" || this._lastInteractedPaneId == "document_stage" || this._lastInteractedPaneId == "xaml_objects" || this._lastInteractedPaneId == "xaml") &&
            e.Key == KeyCode.F2 && !this.IsTextInputFocused()) {
            this.BeginXamlElementRenameSelected();
            e.Handled = true;
            return;
        }
        if (this._activeStageDocKind == "xaml" && !previewActive &&
            (this._lastInteractedPaneId == "document_stage" ||
             this._lastInteractedPaneId == "hierarchy" ||
             this._lastInteractedPaneId == "animation" ||
             this._lastInteractedPaneId == "xaml" ||
             this._lastInteractedPaneId == "xaml_objects" ||
             this._lastInteractedPaneId == "xaml_states" ||
             this._lastInteractedPaneId == "xaml_storyboard")) {
            this.OnXamlArtboardKeyDown(e);
            if (e.Handled) { return; }
        }

        if (ctrl && e.Key == KeyCode.Z) {
            this.DispatchCommand(shift ? "redo" : "undo", "");
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.Y) {
            this.DispatchCommand("redo", "");
            e.Handled = true;
            return;
        }
        if (ctrl && !alt && e.Key == KeyCode.S) {
            if (shift) { this.RequestSaveAll(); }
            else { this.RequestSaveActiveDocument(); }
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.F5) {
            this.DispatchCommand("toggle_play", "");
            e.Handled = true;
            return;
        }
        if ((this._activeStageDocKind == "scene" || this._activeStageDocKind == "seq") &&
            (this._lastInteractedPaneId == "hierarchy" || this._lastInteractedPaneId == "outliner" ||
             this.IsElementInside(InputDispatcher.FocusedElement(), this.OutlinerTree)) &&
            e.Key == KeyCode.F2 && !this.IsTextInputFocused()) {
            this.BeginOutlinerRenameSelected();
            e.Handled = true;
            return;
        }
        if ((this._lastInteractedPaneId == "project" || this._lastInteractedPaneId == "assets") && !this.IsTextInputFocused()) {
            bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
            if ((e.Key == KeyCode.Backspace && e.Modifiers == 0) || (e.Key == KeyCode.Up && alt)) {
                if (this.NavigateAssetFolderUp()) {
                    e.Handled = true;
                    return;
                }
            }
            if (this._selectedFolderCardPath != null && this._selectedFolderCardPath.Length > 0 &&
                (this._selectedAssetPath == null || this._selectedAssetPath.Length == 0)) {
                if (e.Key == KeyCode.Enter) {
                    string enterFolder = this._selectedFolderCardPath;
                    this._selectedFolderCardPath = "";
                    if (enterFolder == "..") { this.NavigateAssetFolderUp(); }
                    else { this.SelectAssetFolder(enterFolder); }
                    e.Handled = true;
                    return;
                }
                if (e.Key == KeyCode.F2 && this._selectedFolderCardPath != "..") {
                    this.BeginAssetRename(this._selectedFolderCardPath);
                    e.Handled = true;
                    return;
                }
            }
        }
        if ((this._lastInteractedPaneId == "project" || this._lastInteractedPaneId == "assets") && this._selectedAssetPath != null && this._selectedAssetPath.Length > 0) {
            if (e.Key == KeyCode.Enter) {
                this.DispatchCommand("open_asset", this.EncodePayloadPair("assetPath", this._selectedAssetPath));
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.F2) {
                this.BeginAssetRename(this._selectedAssetPath);
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.Delete) {
                this.DispatchCommand("request_delete_asset", this.EncodePayloadPair("assetPath", this._selectedAssetPath));
                e.Handled = true;
                return;
            }
        }
    }

    private void RegisterPaneMetadata(string paneId, string title, UIElement content, string defaultZone) {
        this.RemovePaneMetadata(paneId);
        this._paneMetaIds.Push(paneId);
        this._paneMetaTitles.Push(title);
        this._paneMetaDefaultZones.Push(defaultZone);
        this._paneMetaSavedZones.Push(defaultZone);
        this._paneMetaContents.Push(content);
    }

    private void RemovePaneMetadata(string paneId) {
        if (paneId == null || this._paneMetaIds == null) { return; }
        string[] nextIds = new string[0];
        string[] nextTitles = new string[0];
        string[] nextDef = new string[0];
        string[] nextSaved = new string[0];
        UIElement[] nextContents = new UIElement[0];
        for (int i = 0; i < this._paneMetaIds.Length; i += 1) {
            if (this._paneMetaIds[i] != paneId) {
                nextIds.Push(this._paneMetaIds[i]);
                nextTitles.Push(this._paneMetaTitles[i]);
                nextDef.Push(this._paneMetaDefaultZones[i]);
                nextSaved.Push(this._paneMetaSavedZones[i]);
                nextContents.Push(this._paneMetaContents[i]);
            }
        }
        this._paneMetaIds = nextIds;
        this._paneMetaTitles = nextTitles;
        this._paneMetaDefaultZones = nextDef;
        this._paneMetaSavedZones = nextSaved;
        this._paneMetaContents = nextContents;
    }

    private int FindPaneMetaIndex(string paneId) {
        if (paneId == null || this._paneMetaIds == null) { return -1; }
        for (int i = 0; i < this._paneMetaIds.Length; i += 1) {
            if (this._paneMetaIds[i] == paneId) { return i; }
        }
        return -1;
    }

    private DockZone ZoneFromTag(string tag) {
        if (tag == "L") { return DockZone.Left; }
        if (tag == "R") { return DockZone.Right; }
        if (tag == "B") { return DockZone.Bottom; }
        return DockZone.Center;
    }

    private string FindZoneTagForPane(UIElement node, string paneId) {
        if (node == null) { return ""; }
        if (node is DockTabGroup) {
            var grp = node as DockTabGroup;
            if (grp != null && grp.IndexOfPane(paneId) >= 0) {
                if (this.MainDock != null) {
                    if (this.IsSameElement(grp, this.MainDock.ZoneGroup(DockZone.Left))) { return "L"; }
                    if (this.IsSameElement(grp, this.MainDock.ZoneGroup(DockZone.Right))) { return "R"; }
                    if (this.IsSameElement(grp, this.MainDock.ZoneGroup(DockZone.Bottom))) { return "B"; }
                }
                return "C";
            }
            return "";
        }
        if (node is DockSplitNode) {
            var sp = node as DockSplitNode;
            if (sp != null) {
                string f = this.FindZoneTagForPane(sp.First, paneId);
                if (f.Length > 0) { return f; }
                return this.FindZoneTagForPane(sp.Second, paneId);
            }
        }
        return "";
    }

    private string NormalizeDockPaneId(string paneId) {
        if (paneId == null) { return ""; }
        if (paneId == "outliner" || paneId == "xaml_objects" || paneId == "xaml_states") { return "hierarchy"; }
        if (paneId == "assets") { return "project"; }
        if (paneId == "viewport" || paneId == "xaml" || paneId == "script" || paneId == "agraph") { return "document_stage"; }
        if (paneId == "console" || paneId == "validator") { return "diagnostics"; }
        if (paneId == "sequencer" || paneId == "xaml_storyboard") { return "animation"; }
        return paneId;
    }

    public bool HostCanTearOffPane(string paneId) {
        string norm = this.NormalizeDockPaneId(paneId);
        return this.FindPaneMetaIndex(norm) >= 0 || this.FindPaneMetaIndex(paneId) >= 0;
    }

    public string HostGetPaneTitle(string paneId) {
        string norm = this.NormalizeDockPaneId(paneId);
        if (norm == "hierarchy") { return this.LocText("PaneHierarchy", "Hierarchy"); }
        if (norm == "project") { return this.LocText("LocDockProject", this.LocText("PaneProject", "Project")); }
        if (norm == "document_stage") { return this.LocText("PaneDocumentStage", "Document Stage"); }
        if (norm == "inspector") { return this.LocText("PaneInspector", "Inspector"); }
        if (norm == "animation") { return this.LocText("PaneAnimation", "Animation"); }
        if (norm == "diagnostics") { return this.LocText("PaneDiagnostics", "Diagnostics"); }
        if (norm == "profiler") { return this.LocText("PaneProfiler", "Profiler & Rewind"); }
        if (norm == "debugger") { return this.LocText("PaneDebugger", "Debugger"); }
        if (norm == "tilemap_palette") { return this.LocText("PaneTilemapPalette", "Tilemap Brushes"); }
        if (paneId == "game_viewport") { return this.LocText("PaneGameViewport", "Game View"); }
        int idx = this.FindPaneMetaIndex(norm);
        if (idx >= 0) { return this._paneMetaTitles[idx]; }
        return paneId == null ? "" : paneId;
    }

    public bool HostTearOffPane(string paneId) {
        if (this.MainDock == null || paneId == null || paneId.Length == 0) { return false; }
        if (paneId == "game_viewport") { return true; }
        string norm = this.NormalizeDockPaneId(paneId);
        int idx = this.FindPaneMetaIndex(norm);
        if (idx < 0) { return false; }
        string curZone = this.FindZoneTagForPane(this.MainDock.RootDockNode(), norm);
        if (curZone.Length > 0) {
            this._paneMetaSavedZones[idx] = curZone;
        }
        if (this.MainDock.IsPaneMaximized && this.MainDock.MaximizedPaneId == norm) {
            this.MainDock.RestoreMaximizedPane();
        }
        bool ok = this.MainDock.UnregisterPane(norm);
        if (this._lastInteractedPaneId == norm || this._lastInteractedPaneId == paneId) {
            string fallback = this.ActivePaneIdForZone(DockZone.Center);
            this._lastInteractedPaneId = fallback.Length > 0 ? fallback : "document_stage";
        }
        this.RecoverDetachedFocus(null);
        this.WireAllDockGroupEvents();
        this.ApplyThemeToBuiltInControls();
        return ok;
    }

    public bool HostRedockPane(string paneId) {
        if (this.MainDock == null || paneId == null || paneId.Length == 0) { return false; }
        if (paneId == "game_viewport") { return true; }
        string norm = this.NormalizeDockPaneId(paneId);
        int idx = this.FindPaneMetaIndex(norm);
        if (idx < 0) { return false; }
        string zTag = this._paneMetaSavedZones[idx];
        if (zTag == null || zTag.Length == 0) { zTag = this._paneMetaDefaultZones[idx]; }
        DockPane dp = this.MainDock.RegisterPane(
            norm, this.HostGetPaneTitle(norm), this._paneMetaContents[idx], this.ZoneFromTag(zTag));
        if (dp == null) { return false; }
        if (norm == "hierarchy") { this._paneHierarchy = dp; }
        else if (norm == "project") { this._paneProject = dp; }
        else if (norm == "document_stage") { this._paneDocumentStage = dp; dp.SuppressSingleHeader = true; }
        else if (norm == "inspector") { this._paneInspector = dp; }
        else if (norm == "animation") { this._paneAnimation = dp; }
        else if (norm == "diagnostics") { this._paneDiagnostics = dp; }
        else if (norm == "profiler") { this._paneProfiler = dp; }
        else if (norm == "debugger") { this._paneDebugger = dp; }
        else if (norm == "tilemap_palette") { this._paneTilemapPalette = dp; }
        this.MainDock.ActivatePane(norm);
        this._lastInteractedPaneId = norm;
        this.WireAllDockGroupEvents();
        this.ApplyThemeToBuiltInControls();
        return true;
    }

    private UIElement FocusTargetForPane(string paneId) {
        string norm = this.NormalizeDockPaneId(paneId);
        if (norm == "document_stage") {
            if (this._inPlacePlayActive) { return this.GameViewport; }
            if (this._activeStageDocKind == "xaml") { return this.XamlCodeWorkbench; }
            if (this._activeStageDocKind == "script") { return this.CodeWorkbench; }
            if (this._activeStageDocKind == "graph") { return this.StateMachineGraph; }
            if (this._activeStageDocKind == "motion") { return this.MotionViewport; }
            if (this._activeStageDocKind == "seq") { return this.SequencerViewport; }
            return this.SceneViewport;
        }
        if (norm == "hierarchy") {
            if (this._activeStageDocKind == "xaml") { return this.XamlDomTree as UIElement; }
            if (this._activeStageDocKind == "motion") { return this._hierarchyMotionView as UIElement; }
            return this.OutlinerTree as UIElement;
        }
        if (norm == "inspector") { return this.EntityInspector; }
        if (norm == "project") { return this.AssetFolderTree; }
        if (norm == "diagnostics") { return this.ConsoleSearchBox; }
        if (paneId == "history") { return this.HistoryEntriesList; }
        if (paneId == "tilemap_palette") { return this.TilemapPaletteCanvas; }
        return this.MainDock;
    }

    public void RecoverDetachedFocus(DockPane activePane) {
        UIElement focused = InputDispatcher.FocusedElement();
        if (focused != null && !this.IsElementAttachedToWindow(focused)) {
            string pid = activePane != null && activePane.PaneId != null && activePane.PaneId.Length > 0
                ? activePane.PaneId
                : (this._lastInteractedPaneId != null && this._lastInteractedPaneId.Length > 0 ? this._lastInteractedPaneId : "viewport");
            UIElement target = this.FocusTargetForPane(pid);
            if (target != null && this.IsElementAttachedToWindow(target)) {
                target.Focus();
            } else if (this.MainDock != null) {
                this.MainDock.Focus();
            }
            UIElement after = InputDispatcher.FocusedElement();
            if (after != null && !this.IsElementAttachedToWindow(after)) {
                if (this.MainDock != null && this.MainDock.Focusable && this.IsElementAttachedToWindow(this.MainDock)) {
                    this.MainDock.Focus();
                } else {
                    InputDispatcher.SetFocus(null);
                }
            }
        }
    }

    private bool IsDockGroupAlreadyWired(DockTabGroup grp) {
        if (grp == null || this._wiredDockGroups == null) { return false; }
        for (int i = 0; i < this._wiredDockGroups.Length; i += 1) {
            if (this.IsSameElement(this._wiredDockGroups[i], grp)) {
                return true;
            }
        }
        return false;
    }

    private void WalkAndWireDockNode(UIElement node) {
        if (node == null) { return; }
        if (node is DockSplitNode) {
            DockSplitNode sp = node as DockSplitNode;
            if (sp != null) {
                this.WalkAndWireDockNode(sp.First);
                this.WalkAndWireDockNode(sp.Second);
            }
            return;
        }
        if (node is DockTabGroup) {
            DockTabGroup grp = node as DockTabGroup;
            if (grp != null && !this.IsDockGroupAlreadyWired(grp)) {
                this._wiredDockGroups.Push(grp);
                var self = this;
                DockTabGroup capturedGrp = grp;
                grp.ActivePaneChanged += (object s, EventArgs e) => {
                    DockPane ap = capturedGrp.ActivePane();
                    if (ap != null && ap.PaneId != null && ap.PaneId.Length > 0) {
                        if (!self._suppressCenterTabSync) {
                            if (self.MainDock == null || !self.MainDock.IsPaneMaximized) {
                                self._lastInteractedPaneId = ap.PaneId;
                            }
                            if (self.MainDock != null &&
                                self.IsSameElement(capturedGrp, self.MainDock.ZoneGroup(DockZone.Center))) {
                                self.DispatchCommand("center_pane_activated", self.EncodePayloadPair("textPayload", ap.PaneId));
                            }
                            self.RecoverDetachedFocus(ap);
                            self.ApplyThemeToDockOnly();
                            self.SyncToolbarDynamicThemeBrushes();
                            self.RefreshStatusBarForActiveContext();
                        }
                    }
                };
            }
        }
    }

    public void WireAllDockGroupEvents() {
        if (this.MainDock == null) { return; }
        this.WalkAndWireDockNode(this.MainDock.RootDockNode());
    }

    private string ActivePaneIdForZone(DockZone zone) {
        DockTabGroup grp = this.MainDock.ZoneGroup(zone);
        if (grp == null) { return ""; }
        DockPane ap = grp.ActivePane();
        return ap != null && ap.PaneId != null ? ap.PaneId : "";
    }

    public string HostSerializeFullLayout() {
        string baseSpec = this.MainDock.SerializeLayout();
        return baseSpec +
            "|left=" + this.ActivePaneIdForZone(DockZone.Left) +
            "|center=" + this.ActivePaneIdForZone(DockZone.Center) +
            "|right=" + this.ActivePaneIdForZone(DockZone.Right) +
            "|bottom=" + this.ActivePaneIdForZone(DockZone.Bottom) +
            "|active=" + (this._lastInteractedPaneId == null ? "document_stage" : this._lastInteractedPaneId);
    }

    private bool ContainsLegacyLayoutIds(string spec) {
        if (spec == null) { return false; }
        return spec.Contains(",outliner") || spec.Contains(",assets") ||
               spec.Contains(",viewport") || spec.Contains(",game_viewport") ||
               spec.Contains(",xaml_objects") || spec.Contains(",xaml_states") ||
               spec.Contains(",xaml_storyboard") ||
               (spec.Contains(",tilemap_palette") && !spec.Contains("G(B,")) ||
               spec.Contains(",history") || spec.Contains(",validator") ||
               spec.Contains(",console") || spec.Contains(",sequencer") ||
               spec.Contains(",script") || spec.Contains(",xaml") || spec.Contains(",agraph");
    }

    public bool HostDeserializeFullLayout(string fullSpec) {
        if (fullSpec == null || fullSpec.Length == 0 || this.MainDock == null) { return false; }
        string[] parts = fullSpec.Split("|");
        if (parts.Length == 0) { return false; }
        string treeSpec = parts[0];
        if (!this.MainDock.IsValidLayoutSpec(treeSpec)) {
            return false;
        }
        this._suppressCenterTabSync = true;
        bool ok = false;
        if (treeSpec.StartsWith("aero-dock-v2:") && this.ContainsLegacyLayoutIds(treeSpec)) {
            string defaultFiveSlot = "aero-dock-v2:S(H,195,S(V,540,G(L,hierarchy,hierarchy),G(LB,project,project)),S(H,736,S(V,700,G(C,document_stage,document_stage),G(B,diagnostics,animation,diagnostics)),G(R,inspector,inspector)))";
            ok = this.MainDock.DeserializeLayout(defaultFiveSlot);
        } else {
            ok = this.MainDock.DeserializeLayout(treeSpec);
        }
        if (!ok) {
            this._suppressCenterTabSync = false;
            return false;
        }
        string explicitActive = "";
        for (int i = 1; i < parts.Length; i += 1) {
            string seg = parts[i];
            if (seg.StartsWith("left=")) { string id = this.NormalizeDockPaneId(seg.Substring(5)); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("center=")) { string id = this.NormalizeDockPaneId(seg.Substring(7)); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("right=")) { string id = this.NormalizeDockPaneId(seg.Substring(6)); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("bottom=")) { string id = this.NormalizeDockPaneId(seg.Substring(7)); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("active=")) { explicitActive = this.NormalizeDockPaneId(seg.Substring(7)); }
        }
        this._suppressCenterTabSync = false;
        this.WireAllDockGroupEvents();
        if (explicitActive.Length > 0 && this.FindPaneMetaIndex(explicitActive) >= 0) {
            this._lastInteractedPaneId = explicitActive;
        } else if (this.MainDock.IsPaneMaximized && this.MainDock.MaximizedPaneId.Length > 0) {
            this._lastInteractedPaneId = this.MainDock.MaximizedPaneId;
        } else {
            string centerId = this.ActivePaneIdForZone(DockZone.Center);
            this._lastInteractedPaneId = centerId.Length > 0 ? centerId : "document_stage";
        }
        this.RecoverDetachedFocus(null);
        this.ApplyThemeToDockOnly();
        return true;
    }

    private string BuildBottomDeckTabListForSpec() {
        string tabs = "animation,diagnostics";
        if (this.IsPaneRegisteredInDock("profiler")) {
            tabs = tabs + ",profiler";
        }
        if (this.IsPaneRegisteredInDock("debugger")) {
            tabs = tabs + ",debugger";
        }
        return tabs;
    }

    public void HostResetDockLayout() {
        if (this.MainDock == null) { return; }
        if (this.MainDock.IsPaneMaximized) {
            this.MainDock.RestoreMaximizedPane();
        }
        string bottomTabs = this.BuildBottomDeckTabListForSpec();
        this._suppressCenterTabSync = true;
        string defaultSpec = "aero-dock-v2:S(H,195,S(V,540,G(L,hierarchy,hierarchy),G(LB,project,project)),S(H,736,S(V,700,G(C,document_stage,document_stage),G(B,diagnostics," + bottomTabs + ")),G(R,inspector,inspector)))";
        if (!this.MainDock.DeserializeLayout(defaultSpec)) {
            this.MainDock.ResetDefaultIdeLayout();
            this.MainDock.LeftSplitRatio = 0.195f;
            this.MainDock.RightSplitRatio = 0.736f;
            this.MainDock.BottomSplitRatio = 0.70f;
            this.MainDock.ActivatePane("hierarchy");
            this.MainDock.ActivatePane("document_stage");
            this.MainDock.ActivatePane("inspector");
            this.MainDock.ActivatePane("diagnostics");
        }
        this._suppressCenterTabSync = false;
        this._lastInteractedPaneId = "document_stage";
        this.WireAllDockGroupEvents();
        this.RecoverDetachedFocus(null);
        this.ApplyThemeToDockOnly();
        this.ApplyProjectViewModeVisuals();
    }

    public bool HostApplyLayoutPreset(string presetName) {
        if (this.MainDock == null || presetName == null || presetName.Length == 0) { return false; }
        string p = presetName.Trim().ToLower();
        string bottomTabs = this.BuildBottomDeckTabListForSpec();
        string spec = "";
        string active = "document_stage";
        if (p == "default") {
            spec = "aero-dock-v2:S(H,195,S(V,540,G(L,hierarchy,hierarchy),G(LB,project,project)),S(H,736,S(V,700,G(C,document_stage,document_stage),G(B,diagnostics," + bottomTabs + ")),G(R,inspector,inspector)))";
            active = "document_stage";
        } else if (p == "2d") {
            spec = "aero-dock-v2:S(H,195,S(V,540,G(L,hierarchy,hierarchy),G(LB,project,project)),S(H,736,S(V,640,G(C,document_stage,document_stage),G(B,diagnostics," + bottomTabs + ")),G(R,inspector,inspector)))";
            active = "document_stage";
        } else if (p == "animation") {
            spec = "aero-dock-v2:S(H,190,S(V,520,G(L,hierarchy,hierarchy),G(LB,project,project)),S(H,736,S(V,550,G(C,document_stage,document_stage),G(B,animation," + bottomTabs + ")),G(R,inspector,inspector)))";
            active = "animation";
        } else if (p == "scripting") {
            spec = "aero-dock-v2:S(H,195,S(V,540,G(L,hierarchy,hierarchy),G(LB,project,project)),S(H,745,S(V,680,G(C,document_stage,document_stage),G(B,diagnostics," + bottomTabs + ")),G(R,inspector,inspector)))";
            active = "document_stage";
        } else if (p == "tall") {
            spec = "aero-dock-v2:S(H,600,G(C,document_stage,document_stage),S(H,520,S(V,480,G(L,hierarchy,hierarchy,project),G(B,diagnostics," + bottomTabs + ")),G(R,inspector,inspector)))";
            active = "document_stage";
        } else if (p == "ui" || p == "xaml") {
            // Keep a single left function surface in the UI authoring preset.
            // Hierarchy and Project (Assets/Resources/Data) switch as peers.
            spec = "aero-dock-v2:S(H,195,G(L,hierarchy,hierarchy,project),S(H,736,S(V,700,G(C,document_stage,document_stage),G(B,animation," + bottomTabs + ")),G(R,inspector,inspector)))";
            active = "document_stage";
        } else if (p == "wide_shelf" || p == "wideshelf" || p == "unity" || p == "layout_preset_wide_shelf") {
            string wideBottomTabs = "project," + bottomTabs;
            spec = "aero-dock-v2:S(H,195,G(L,hierarchy,hierarchy),S(H,736,S(V,680,G(C,document_stage,document_stage),G(B,project," + wideBottomTabs + ")),G(R,inspector,inspector)))";
            active = "document_stage";
        } else {
            return false;
        }
        this._suppressCenterTabSync = true;
        bool ok = this.MainDock.DeserializeLayout(spec);
        this._suppressCenterTabSync = false;
        if (ok) {
            this._lastInteractedPaneId = active;
            this.WireAllDockGroupEvents();
            this.RecoverDetachedFocus(null);
            this.ApplyThemeToDockOnly();
            this.ApplyProjectViewModeVisuals();
            if (p == "wide_shelf" || p == "wideshelf" || p == "unity" || p == "layout_preset_wide_shelf") {
                this.RebuildAssetTree();
            }
            if (this._activeStageDocKind == "xaml" && this.MainDock != null) {
                this.MainDock.SetBottomZoneCollapsed(this._xamlWorkspaceMode != "Animate");
            }
        }
        return ok;
    }

    public string HostGetCapabilitiesSummary() {
        return this._capabilitiesSummary == null ? "" : this._capabilitiesSummary;
    }

    public void HostSetProjectCapabilities(
        string summary,
        string renderMode,
        bool cap3d,
        bool cap2d,
        bool capUi,
        bool capMotion,
        bool capScript) {
        this._capabilitiesSummary = summary == null ? "" : summary;
        this._projectRenderMode = renderMode == null ? "UI" : renderMode;
        this._capScene3D = cap3d;
        this._capScene2D = cap2d;
        this._capUi = capUi;
        this._capMotion = capMotion;
        this._capScript = capScript;
        this.InvalidateAssetContextMenu();
        this._newDocTabMenu = null;
        this.BuildTopMenuBar();
        this.EnsureWideShelfLayoutMenuOption();
        this.BuildOutlinerContextMenu();
        if (this.OutlinerTree != null) { this.OutlinerTree.ContextMenu = this.OutlinerContextMenu; }
        this.BuildViewportContextMenu();
        if (this.AssetFolderTree != null) {
            this.AssetFolderTree.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        }
        if (this._btnAddCube != null) {
            this._btnAddCube.Visibility = this._capScene3D ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnAddSprite != null) {
            this._btnAddSprite.Visibility = this._capScene2D ? Visibility.Visible : Visibility.Collapsed;
        }
        this.RefreshRuntimeTelemetryPillVisual();
        this.SyncViewportContextBarAndRail();
    }

    public string HostGetActiveCenterPaneId() {
        return this.ActivePaneIdForZone(DockZone.Center);
    }

    public bool IsXamlStatusContextActive() {
        if (this._isPlayMode) { return false; }
        return this._activeStageDocKind == "xaml";
    }

    public string FormatXamlStatusSummaryText() {
        string doc = (this._xamlStatusDocName != null && this._xamlStatusDocName.Length > 0)
            ? this._xamlStatusDocName
            : "Active XAML";
        string selPart = "Sel: " + EditorMath.IntToStr(this._xamlStatusSelCount);
        if (this._xamlStatusSelCount > 0 && this._xamlStatusPrimarySel != null && this._xamlStatusPrimarySel.Length > 0) {
            selPart = selPart + " " + this._xamlStatusPrimarySel;
        }
        string modeLbl = (this._xamlWorkspaceMode == "Animate") ? "Animate Mode" : "Design Mode";
        string recPart = this._xamlVsmRecording ? ("  |  ● REC [" + this.BuildRecordingStateLabel() + "]") : "";
        return "XAML: " + doc + "  ·  " + modeLbl + "  |  Elems: " + EditorMath.IntToStr(this._xamlStatusElemCount) + " (" + selPart + ")" + recPart;
    }

    public void HostSetXamlStatusSummary(string docName, int elemCount, int selCount, string primarySelLabel) {
        this._xamlStatusDocName = docName == null ? "" : docName;
        this._xamlStatusElemCount = elemCount >= 0 ? elemCount : 0;
        this._xamlStatusSelCount = selCount >= 0 ? selCount : 0;
        this._xamlStatusPrimarySel = primarySelLabel == null ? "" : primarySelLabel;
        this.RefreshStatusBarForActiveContext();
    }

    public void RefreshStatusBarForActiveContext() {
        if (this.StatusText == null) { return; }
        if (this.IsXamlStatusContextActive()) {
            this.StatusText.Text = this.FormatXamlStatusSummaryText();
        } else if (this._last3DStatusMsg != null && this._last3DStatusMsg.Length > 0) {
            this.StatusText.Text = this._last3DStatusMsg;
        }
    }

    public void HostSetPlayStarting(bool starting) {
        if (this._isPlayStarting == starting) { return; }
        this._isPlayStarting = starting;
        this.SyncToolbarDynamicThemeBrushes();
    }

    public void HostSetStatusAndMode(string statusMsg, string modeLabel, string viewportBadge) {
        this._last3DStatusMsg = statusMsg == null ? "" : statusMsg;
        bool nextPaused = (modeLabel != null && modeLabel == "PAUSED");
        if (nextPaused != this._isPausedMode) {
            this._isPausedMode = nextPaused;
            this.SyncToolbarDynamicThemeBrushes();
        }
        if (this._isPlayStarting) {
            this.StatusText.Text = modeLabel + " | " + statusMsg;
        } else if (this.IsXamlStatusContextActive()) {
            this.StatusText.Text = this.FormatXamlStatusSummaryText();
        } else {
            this.StatusText.Text = statusMsg;
        }
        string vpBadge = viewportBadge == null ? "" : viewportBadge;
        this.SceneViewport.OverlayBadgeText = vpBadge;
        bool next2D = vpBadge.StartsWith("2D");
        if (next2D != this._vpIs2DMode) {
            this._vpIs2DMode = next2D;
            this.SyncViewportContextBarAndRail();
        }
    }

    public void HostSetTearOffState(bool isTornOff) {
        this._tearOffCodeActive = isTornOff;
    }

    public string GetToolbarToolTip(string controlName) {
        UIElement el = null;
        if (controlName == "BtnGizmoMove") { el = this._btnVpGizmoMove; }
        else if (controlName == "BtnSave") { el = this.BtnSave; }
        else if (controlName == "LanguageSelector") { el = this.LanguageSelector; }
        else if (controlName == "BtnPopOutGameView") { el = this._btnGamePopOut; }
        if (el == null) { return ""; }
        return DependencyObject.UnboxString(el.ToolTipBox, "");
    }

    public void HostActivateDockPane(string paneId) {
        if (paneId == null || paneId.Length == 0) { return; }
        if (paneId == "history") {
            this.DispatchCommand("open_undo_history", "");
            return;
        }
        if (paneId == "tilemap_palette") {
            this.HostSetTilemapDrawerOpen(this._tmHasTilemap);
            return;
        }
        if (paneId == "debugger" || paneId == "profiler") {
            this.HostEnsureBottomDeckTabVisible(paneId, true);
            this.SyncToolbarDynamicThemeBrushes();
            this.RefreshStatusBarForActiveContext();
            return;
        }
        string norm = this.NormalizeDockPaneId(paneId);
        if (norm.Length > 0) {
            this._lastInteractedPaneId = norm;
        }
        if (paneId == "console") { this.HostSetDiagnosticsFilter("console"); }
        else if (paneId == "validator") { this.HostSetDiagnosticsFilter("validator"); }
        if (paneId == "viewport") { this.HostSetDocumentStageMode("scene", this._activeStageDocPath, this._activeStageDocTitle); }
        else if (paneId == "xaml") { this.HostSetDocumentStageMode("xaml", this._activeStageDocPath, this._activeStageDocTitle); }
        else if (paneId == "script") { this.HostSetDocumentStageMode("script", this._activeStageDocPath, this._activeStageDocTitle); }
        else if (paneId == "agraph") { this.HostSetDocumentStageMode("graph", this._activeStageDocPath, this._activeStageDocTitle); }
        this.MainDock.ActivatePane(norm);
        if (paneId == "console" && this.ConsoleSearchBox != null) {
            this.ConsoleSearchBox.Focus();
        }
        this.SyncToolbarDynamicThemeBrushes();
        this.RefreshStatusBarForActiveContext();
    }

    public void HostFocusPane(string paneId) {
        this.HostActivateDockPane(paneId);
    }

    public bool IsInsideButtonOrTextBox(object orig) {
        UIElement cur = orig as UIElement;
        int guard = 0;
        while (cur != null && guard < 10) {
            if (cur is Button || cur is TextBox) { return true; }
            cur = cur.Parent;
            guard += 1;
        }
        return false;
    }

    private bool IsElementAttachedToWindow(UIElement el) {
        if (el == null) { return false; }
        UIElement cur = el;
        UIElement rootReached = null;
        int guard = 0;
        while (cur != null && guard < 128) {
            if (cur.Visibility != Visibility.Visible) { return false; }
            rootReached = cur;
            cur = cur.Parent;
            guard += 1;
        }
        if (cur != null || rootReached == null) { return false; }
        return this.IsSameElement(rootReached, this) ||
               (this.LayoutRoot != null && this.IsSameElement(rootReached, this.LayoutRoot));
    }

    private bool IsElementEffectivelyVisible(UIElement el) {
        if (!this.IsElementAttachedToWindow(el)) { return false; }
        return el.ActualWidth > 1.0f || el.ScreenBoundsWidth > 1.0f;
    }

    private bool IsPointInElement(UIElement el, float screenX, float screenY) {
        if (!this.IsElementEffectivelyVisible(el)) { return false; }
        if (!ParseUtil.IsValidHandle(el.__nativeHandle)) { return false; }
        float lx = Visual_ScreenToLocal(el.__nativeHandle, screenX, screenY, 0);
        float ly = Visual_ScreenToLocal(el.__nativeHandle, screenX, screenY, 1);
        float w = el.ActualWidth > 1.0f ? el.ActualWidth : el.ScreenBoundsWidth;
        float h = el.ActualHeight > 1.0f ? el.ActualHeight : el.ScreenBoundsHeight;
        return lx >= 0.0f && ly >= 0.0f && lx <= w && ly <= h;
    }

    private void BuildDragDropOverlay() {
        this._dndOverlayCanvas = new Canvas();
        this._dndOverlayCanvas.IsHitTestVisible = false;
        this._dndOverlayCanvas.ZIndex = 9500;
        this._dndOverlayCanvas.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this._dndOverlayCanvas, 0);
        UIElement.SetGridRowSpan(this._dndOverlayCanvas, 3);

        this._dndDropHighlight = new Border();
        this._dndDropHighlight.IsHitTestVisible = false;
        this._dndDropHighlight.Visibility = Visibility.Collapsed;
        this._dndDropHighlight.BorderThickness = new Thickness(2.0f);
        this._dndDropHighlight.CornerRadius = new CornerRadius(3.0f);
        this.BindThemeBorder(this._dndDropHighlight, "Theme.BorderStrong");
        this.BindThemeBackground(this._dndDropHighlight, "Theme.AccentSubtle");
        this._dndOverlayCanvas.AddChild(this._dndDropHighlight);

        this._dndGhost = new Border();
        this._dndGhost.IsHitTestVisible = false;
        this.BindThemeBackground(this._dndGhost, "Theme.OverlayBg");
        this.BindThemeBorder(this._dndGhost, "Theme.BorderStrong");
        this._dndGhost.BorderThickness = new Thickness(1.0f);
        this._dndGhost.CornerRadius = new CornerRadius(4.0f);
        this._dndGhost.Padding = new Thickness(8.0f, 4.0f, 8.0f, 4.0f);
        var stack = new StackPanel();
        stack.Orientation = Orientation.Vertical;
        stack.Spacing = 2.0f;
        this._dndGhostText = new TextBlock("");
        this._dndGhostText.FontSize = 11.5f;
        this._dndGhostText.FontWeight = "Bold";
        this.BindThemeForeground(this._dndGhostText, "Theme.TextPrimary");
        this._dndStatusText = new TextBlock("");
        this._dndStatusText.FontSize = 10.0f;
        this.BindThemeForeground(this._dndStatusText, "Theme.AccentHover");
        stack.AddChild(this._dndGhostText);
        stack.AddChild(this._dndStatusText);
        this._dndGhost.Child = stack;
        this._dndOverlayCanvas.AddChild(this._dndGhost);

        if (this.LayoutRoot != null) {
            this.LayoutRoot.AddChild(this._dndOverlayCanvas);
        }
    }

    internal Button _btnOverlayDrawerPin;
    internal TextBlock _lblOverlayDrawerTitle;

    private void BuildOverlayDrawerAndToastStack() {
        var self = this;
        this._contentDrawerOverlayLayer = new Grid();
        this._contentDrawerOverlayLayer.Visibility = Visibility.Collapsed;
        this._contentDrawerOverlayLayer.ZIndex = 4200;
        UIElement.SetGridRow(this._contentDrawerOverlayLayer, 1);

        var backdrop = new Border();
        this.BindThemeBackground(backdrop, "Theme.Transparent");
        backdrop.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (!self._overlayContentDrawerPinned) {
                self.CloseOverlayContentDrawer();
                if (e != null) { e.Handled = true; }
            }
        };
        this._contentDrawerOverlayLayer.AddChild(backdrop);

        var card = new Border();
        this._contentDrawerOverlayCard = card;
        card.Height = 310.0f;
        card.VerticalAlignment = VerticalAlignment.Bottom;
        card.HorizontalAlignment = HorizontalAlignment.Stretch;
        card.Margin = new Thickness(8.0f, 0.0f, 8.0f, 4.0f);
        card.CornerRadius = new CornerRadius(7.0f, 7.0f, 4.0f, 4.0f);
        card.BorderThickness = new Thickness(1.5f);
        this.BindThemeBackground(card, "Theme.BgPanel");
        this.BindThemeBorder(card, "Theme.BorderFocus");

        var inner = new Grid();
        inner.SetRowDefinitions("28,*");

        var hdr = new Border();
        this.BindThemeBackground(hdr, "Theme.BgHeader");
        this.BindThemeBorder(hdr, "Theme.BorderSubtle");
        hdr.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        hdr.Padding = new Thickness(10.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(hdr, 0);

        var hdrGrid = new Grid();
        hdrGrid.SetColumnDefinitions("Auto,*,Auto,Auto,Auto");
        hdrGrid.ColumnSpacing = 8.0f;
        Path ic = this.MakeVectorIcon("folder_open", 13.5f, "Theme.AccentHover");
        UIElement.SetGridColumn(ic, 0);
        this._lblOverlayDrawerTitle = new TextBlock(this.BpLoc("OverlayContentDrawerTitle", "Content Drawer  (Ctrl+Space)", "底部资产抽屉  (Ctrl+Space)"));
        this._lblOverlayDrawerTitle.FontSize = 12.0f;
        this._lblOverlayDrawerTitle.FontWeight = "SemiBold";
        this._lblOverlayDrawerTitle.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._lblOverlayDrawerTitle, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._lblOverlayDrawerTitle, 1);

        this._btnOverlayDrawerPin = this.MakeTinyButton(this.BpLoc("BtnPinDrawer", "Pin Open", "固定展开"), "Keep Overlay Drawer Open During Drag & Clicks", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnOverlayDrawerPin.Click += (object s, RoutedEventArgs e) => {
            self._overlayContentDrawerPinned = !self._overlayContentDrawerPinned;
            self.BindThemeBackground(self._btnOverlayDrawerPin, self._overlayContentDrawerPinned ? "Theme.Accent" : "Theme.BgInput");
            self.BindThemeForeground(self._btnOverlayDrawerPin, self._overlayContentDrawerPinned ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        };
        UIElement.SetGridColumn(this._btnOverlayDrawerPin, 2);

        var btnDockLayout = this.MakeTinyButton(this.BpLoc("BtnDockInLayout", "Dock in Layout", "停靠回布局"), "Close Overlay and Activate Project Pane in Dock Layout", "Theme.BgInput", "Theme.AccentHover", "");
        btnDockLayout.Click += (object s, RoutedEventArgs e) => {
            self.CloseOverlayContentDrawer();
            self.HostActivateDockPane("project");
        };
        UIElement.SetGridColumn(btnDockLayout, 3);

        var btnClose = this.MakeIconCloseButton(this.LocText("BtnClose", "Close (Esc)"));
        btnClose.Click += (object s, RoutedEventArgs e) => { self.CloseOverlayContentDrawer(); };
        UIElement.SetGridColumn(btnClose, 4);

        hdrGrid.AddChild(ic);
        hdrGrid.AddChild(this._lblOverlayDrawerTitle);
        hdrGrid.AddChild(this._btnOverlayDrawerPin);
        hdrGrid.AddChild(btnDockLayout);
        hdrGrid.AddChild(btnClose);
        hdr.Child = hdrGrid;

        this._contentDrawerOverlayBody = new Grid();
        UIElement.SetGridRow(this._contentDrawerOverlayBody, 1);

        inner.AddChild(hdr);
        inner.AddChild(this._contentDrawerOverlayBody);
        card.Child = inner;
        this._contentDrawerOverlayLayer.AddChild(card);

        this._toastOverlayStack = new StackPanel();
        this._toastOverlayStack.Orientation = Orientation.Vertical;
        this._toastOverlayStack.Spacing = 6.0f;
        this._toastOverlayStack.HorizontalAlignment = HorizontalAlignment.Right;
        this._toastOverlayStack.VerticalAlignment = VerticalAlignment.Bottom;
        this._toastOverlayStack.Margin = new Thickness(0.0f, 0.0f, 14.0f, 12.0f);
        this._toastOverlayStack.IsHitTestVisible = false;
        this._toastOverlayStack.ZIndex = 4600;
        UIElement.SetGridRow(this._toastOverlayStack, 1);

        if (this.LayoutRoot != null) {
            this.LayoutRoot.AddChild(this._contentDrawerOverlayLayer);
            this.LayoutRoot.AddChild(this._toastOverlayStack);
            this.EnsureXamlEyedropperOverlayMounted();
        }
    }

    public void OpenOverlayContentDrawer() {
        if (this._contentDrawerOverlayLayer == null || this._contentDrawerOverlayBody == null || this.PaneRootAssets == null) { return; }
        if (this._overlayContentDrawerOpen) {
            this._contentDrawerOverlayLayer.Visibility = Visibility.Visible;
            if (this.AssetSearchBox != null) { this.AssetSearchBox.Focus(); }
            return;
        }
        this._overlayContentDrawerOpen = true;
        if (this.PaneRootAssets.Parent != null) {
            this.PaneRootAssets.Parent.RemoveChild(this.PaneRootAssets);
        }
        if (this._projectDockPlaceholder != null) {
            this._projectDockPlaceholder.Visibility = Visibility.Visible;
        }
        this._contentDrawerOverlayBody.AddChild(this.PaneRootAssets);
        this._contentDrawerOverlayLayer.Visibility = Visibility.Visible;
        this.UpdateContentDrawerButtonAppearance();
        if (this.AssetSearchBox != null) {
            this.AssetSearchBox.Focus();
        }
    }

    public void CloseOverlayContentDrawer() {
        if (!this._overlayContentDrawerOpen) { return; }
        this._overlayContentDrawerOpen = false;
        if (this._contentDrawerOverlayLayer != null) {
            this._contentDrawerOverlayLayer.Visibility = Visibility.Collapsed;
        }
        if (this.PaneRootAssets != null && this._projectDockSlot != null) {
            if (this.PaneRootAssets.Parent != null) {
                this.PaneRootAssets.Parent.RemoveChild(this.PaneRootAssets);
            }
            this._projectDockSlot.AddChild(this.PaneRootAssets);
        }
        if (this._projectDockPlaceholder != null) {
            this._projectDockPlaceholder.Visibility = Visibility.Collapsed;
        }
        this.UpdateContentDrawerButtonAppearance();
    }

    public void ToggleOverlayContentDrawer() {
        if (this._overlayContentDrawerOpen) {
            this.CloseOverlayContentDrawer();
        } else {
            this.OpenOverlayContentDrawer();
        }
    }

    public void HostShowToast(string severity, string message) {
        if (this._toastOverlayStack == null || message == null) { return; }
        string clean = message.Trim();
        if (clean.Length == 0) { return; }
        while (this._activeToastCards.Length >= 4) {
            Border oldest = this._activeToastCards[0];
            this._activeToastCards.RemoveAt(0);
            this._activeToastExpireMs.RemoveAt(0);
            if (oldest != null) {
                this._toastOverlayStack.RemoveChild(oldest);
                oldest.DisposeSubtree();
            }
        }
        string sev = severity == null ? "info" : severity.ToLower();
        string accentTok = "Theme.AccentHover";
        string iconNm = "info";
        if (sev == "success") { accentTok = "Theme.Success"; iconNm = "apply"; }
        else if (sev == "warning" || sev == "warn") { accentTok = "Theme.Warning"; iconNm = "info"; }
        else if (sev == "error" || sev == "danger") { accentTok = "Theme.Danger"; iconNm = "close"; }

        var card = new Border();
        card.CornerRadius = new CornerRadius(5.0f);
        card.BorderThickness = new Thickness(1.0f);
        card.Padding = new Thickness(10.0f, 6.0f, 12.0f, 6.0f);
        card.MaxWidth = 360.0f;
        this.BindThemeBackground(card, "Theme.OverlayBg");
        this.BindThemeBorder(card, accentTok);

        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 7.0f;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.AddChild(this.MakeVectorIcon(iconNm, 12.5f, accentTok));
        var txt = new TextBlock(clean);
        txt.FontSize = 11.5f;
        txt.TextWrapping = TextWrapping.Wrap;
        txt.MaxWidth = 318.0f;
        this.BindThemeForeground(txt, "Theme.TextPrimary");
        row.AddChild(txt);
        card.Child = row;

        this._toastOverlayStack.AddChild(card);
        this._activeToastCards.Push(card);
        int exp = (this.GetWallClockMs() + 2600) % 86400000;
        this._activeToastExpireMs.Push(exp);
        Host_RequestWakeAfterMs(2650);
    }

    internal void TickGlobalToastStack(float dt) {
        if (this._toastOverlayStack == null || this._activeToastCards == null || this._activeToastCards.Length == 0) {
            return;
        }
        int now = this.GetWallClockMs();
        int i = 0;
        while (i < this._activeToastCards.Length) {
            int diff = this._activeToastExpireMs[i] - now;
            if (diff < -43200000) { diff = diff + 86400000; }
            else if (diff > 43200000) { diff = diff - 86400000; }
            if (diff <= 0) {
                Border expired = this._activeToastCards[i];
                this._activeToastCards.RemoveAt(i);
                this._activeToastExpireMs.RemoveAt(i);
                if (expired != null) {
                    this._toastOverlayStack.RemoveChild(expired);
                    expired.DisposeSubtree();
                }
            } else {
                i += 1;
            }
        }
    }

    public void BeginDragCandidate(string kind, string sourcePane, int entityId, string assetPath, string assetKind, string label, float screenX, float screenY) {
        if (this._dndActive) { return; }
        this._dndCandidate = true;
        this.CaptureMouse();
        this._dndStartX = screenX;
        this._dndStartY = screenY;
        this._dndKind = kind == null ? "" : kind;
        this._dndSourcePane = sourcePane == null ? "" : sourcePane;
        this._dndEntityId = entityId;
        this._dndAssetPath = assetPath == null ? "" : assetPath;
        this._dndAssetKind = assetKind == null ? "" : assetKind;
        this._dndLabel = (label != null && label.Length > 0) ? label : (this._dndAssetPath.Length > 0 ? this._dndAssetPath : ("Entity #" + EditorMath.IntToStr(entityId)));
        this._dndLastTargetKind = "";
        this._dndLastTargetPane = "";
        this._dndLastTargetEntityId = 0;
        this._dndLastTargetPath = "";
        this._dndLastNormX = -1.0f;
        this._dndLastNormY = -1.0f;
        this._dndFeedbackAllowed = false;
        this._dndFeedbackReason = "";
    }

    private void ClearDragVisuals() {
        this._dndCandidate = false;
        this._dndActive = false;
        this._pendingOutlinerClickId = 0;
        this._pendingOutlinerClickCtrl = false;
        this._pendingOutlinerClickShift = false;
        this._pendingOutlinerSlowRename = false;
        this._dndOutlinerZoneMode = 0;
        this._dndOutlinerSiblingId = 0;
        this._dndOutlinerInsertIdx = -1;
        this._dndOutlinerNewParentId = 0;
        this._pendingXamlDomClickId = -1;
        this._pendingXamlDomClickCtrl = false;
        this._pendingXamlDomClickShift = false;
        this._pendingAssetClickPath = "";
        this._dndXamlDropParentId = -1;
        this._dndXamlDropInsertIdx = 0;
        this._dndXamlDropZoneMode = 0;
        this._dndXamlDropDesc = "";
        if (this._dndDropHighlight != null) { this._dndDropHighlight.Visibility = Visibility.Collapsed; }
        if (this._dndOverlayCanvas != null) { this._dndOverlayCanvas.Visibility = Visibility.Collapsed; }
        if (this._overlayContentDrawerOpen && !this._overlayContentDrawerPinned &&
            this._contentDrawerOverlayLayer != null && this._contentDrawerOverlayLayer.Visibility != Visibility.Visible) {
            this.CloseOverlayContentDrawer();
        }
    }

    public void CancelActiveDrag() {
        bool wasActive = this._dndActive;
        string prevKind = this._dndKind;
        this.ClearDragVisuals();
        this.ReleaseMouseCapture();
        if (wasActive && prevKind != "xaml_dom_node") {
            this.DispatchCommand("dnd_cancel", "");
        }
    }

    public void HostEnsurePointerUpDragReset() {
        this._pendingOutlinerClickId = 0;
        this._pendingOutlinerClickCtrl = false;
        this._pendingOutlinerClickShift = false;
        this._pendingOutlinerSlowRename = false;
        this._pendingXamlDomClickId = -1;
        this._pendingXamlDomClickCtrl = false;
        this._pendingXamlDomClickShift = false;
        this._pendingAssetClickPath = "";
        if (this._dndActive) {
            this.CancelActiveDrag();
        } else if (this._dndCandidate) {
            this._dndCandidate = false;
            this.ReleaseMouseCapture();
        }
    }

    public bool IsDragActive() {
        return this._dndActive;
    }

    public void HostSetDragDropFeedback(bool allowed, string rejectReason) {
        this._dndFeedbackAllowed = allowed;
        this._dndFeedbackReason = rejectReason == null ? "" : rejectReason;
        if (!this._dndActive) { return; }
        if (this._dndDropHighlight != null && this._dndDropHighlight.Visibility == Visibility.Visible) {
            this.BindThemeBorder(this._dndDropHighlight, allowed ? "Theme.BorderStrong" : "Theme.Danger");
            this.BindThemeBackground(this._dndDropHighlight, allowed ? "Theme.AccentSubtle" : "Theme.OverlayBg");
        }
        if (this._dndGhost != null) {
            this.BindThemeBorder(this._dndGhost, allowed ? "Theme.BorderStrong" : "Theme.Danger");
        }
        if (this._dndStatusText != null) {
            if (allowed) {
                if (this._dndLastTargetKind == "SequencerTimeline") {
                    this._dndStatusText.Text = this.BpLoc("DropBindSeqTrack", "Release to choose an animation property", "松开后选择动画属性");
                } else if (this._dndLastTargetKind == "Viewport" && this.IsSpritePlacementDrag()) {
                    this._dndStatusText.Text = this.BpLoc("DropPlaceSprite", "Release to place a new sprite", "松开以放置新精灵");
                } else {
                    this._dndStatusText.Text = "Drop onto " + (this._dndLastTargetPane.Length > 0 ? this._dndLastTargetPane : "target");
                }
                this.BindThemeForeground(this._dndStatusText, "Theme.AccentHover");
            } else {
                this._dndStatusText.Text = this._dndFeedbackReason.Length > 0 ? this._dndFeedbackReason : "Invalid drop target";
                this.BindThemeForeground(this._dndStatusText, "Theme.Danger");
            }
        }
    }

    private int GetOutlinerParentId(int entityId) {
        if (entityId == 0 || this._outlinerIds == null || this._outlinerParentIds == null) { return 0; }
        for (int i = 0; i < this._outlinerIds.Length && i < this._outlinerParentIds.Length; i += 1) {
            if (this._outlinerIds[i] == entityId) {
                return this._outlinerParentIds[i];
            }
        }
        return 0;
    }

    private string GetOutlinerEntityName(int entityId) {
        if (entityId == 0 || this._outlinerIds == null || this._outlinerNames == null) { return ""; }
        for (int i = 0; i < this._outlinerIds.Length && i < this._outlinerNames.Length; i += 1) {
            if (this._outlinerIds[i] == entityId) {
                return this._outlinerNames[i] == null ? "" : this._outlinerNames[i];
            }
        }
        return "";
    }

    private int GetOutlinerSiblingIndex(int parentId, int entityId) {
        if (this._outlinerIds == null || this._outlinerParentIds == null) { return 0; }
        int sibIdx = 0;
        for (int i = 0; i < this._outlinerIds.Length && i < this._outlinerParentIds.Length; i += 1) {
            if (this._outlinerParentIds[i] == parentId) {
                if (this._outlinerIds[i] == entityId) { return sibIdx; }
                sibIdx += 1;
            }
        }
        return sibIdx;
    }

    private bool IsOutlinerEntityOrDescendant(int ancestorId, int candidateId) {
        if (ancestorId == 0 || candidateId == 0) { return false; }
        if (ancestorId == candidateId) { return true; }
        int cur = candidateId;
        int guard = 0;
        while (cur != 0 && guard < 64) {
            guard += 1;
            cur = this.GetOutlinerParentId(cur);
            if (cur == ancestorId) { return true; }
        }
        return false;
    }

    private bool IsSpritePlacementDrag() {
        if (!this._vpIs2DMode || this._dndKind != "asset" || this._dndAssetKind == null) { return false; }
        string kind = this._dndAssetKind.ToLower();
        return kind == "tex" || kind == "texture" || kind == "sprite" || kind == "spriteslice";
    }

    private bool CheckLocalDropAllowed(string targetKind, int targetEntId, string targetPath) {
        if (this._dndKind == "entity") {
            if (targetKind == "SequencerTimeline") { return this._dndEntityId != 0 && !this._isPlayMode; }
            if (targetKind == "OutlinerRoot") {
                if (this._dndOutlinerZoneMode != 0 && this._dndOutlinerSiblingId != 0) {
                    return !this.IsOutlinerEntityOrDescendant(this._dndEntityId, this._dndOutlinerSiblingId);
                }
                return true;
            }
            if (targetKind == "OutlinerEntity") {
                if (targetEntId == 0 || this.IsOutlinerEntityOrDescendant(this._dndEntityId, targetEntId)) {
                    return false;
                }
                if (this._dndOutlinerZoneMode != 0 && this._dndOutlinerSiblingId != 0 &&
                    this.IsOutlinerEntityOrDescendant(this._dndEntityId, this._dndOutlinerSiblingId)) {
                    return false;
                }
                return true;
            }
            if (targetKind == "Inspector") {
                for (int i = 0; i < this._inspectorSlotPaths.Length; i += 1) {
                    if (this._inspectorSlotPaths[i] == targetPath) {
                        return this._inspectorSlotKinds[i] == "entity_ref";
                    }
                }
            }
            return false;
        }
        if (this._dndKind == "asset") {
            if (targetKind == "Viewport" || targetKind == "OutlinerRoot" || targetKind == "OutlinerEntity") {
                return true;
            }
            if (targetKind == "ContentDrawerFolder") {
                return targetPath != null && targetPath.Length > 0;
            }
            if (targetKind == "Inspector") {
                for (int i = 0; i < this._inspectorSlotPaths.Length; i += 1) {
                    if (this._inspectorSlotPaths[i] == targetPath && this._inspectorSlotKinds[i] == "asset") {
                        string flt = this._inspectorSlotFilters[i];
                        if (flt == null || flt.Length == 0) { return true; }
                        string lowPath = this._dndAssetPath.ToLower();
                        string[] exts = flt.ToLower().Split(",");
                        for (int ei = 0; ei < exts.Length; ei += 1) {
                            string tok = exts[ei].Trim();
                            if (tok.Length > 0 && lowPath.EndsWith(tok)) { return true; }
                        }
                        return false;
                    }
                }
                if (targetPath == "tilemap:tileset") {
                    string lowTm = this._dndAssetPath != null ? this._dndAssetPath.ToLower() : "";
                    return lowTm.EndsWith(".atileset") || lowTm.EndsWith(".png") || lowTm.EndsWith(".jpg") || lowTm.EndsWith(".jpeg") || lowTm.EndsWith(".bmp") || lowTm.EndsWith(".tga");
                }
                if (targetPath == "anim2d:timeline" || targetPath == "anim2d:events" || targetPath == "anim2d:stage" || targetPath == "anim2d:outliner") {
                    string lowA2 = this._dndAssetPath != null ? this._dndAssetPath.ToLower() : "";
                    return lowA2.EndsWith(".anim2d") || lowA2.EndsWith(".ascene") || lowA2.EndsWith(".wav") || lowA2.EndsWith(".ogg") || lowA2.EndsWith(".rs");
                }
                if (this._materialSlotPaths != null) {
                    for (int mi = 0; mi < this._materialSlotPaths.Length; mi += 1) {
                        if (this._materialSlotPaths[mi] == targetPath) {
                            string flt = this._materialSlotFilters[mi];
                            if (flt == null || flt.Length == 0) { return true; }
                            string lowPath = this._dndAssetPath.ToLower();
                            string[] exts = flt.ToLower().Split(",");
                            for (int ei = 0; ei < exts.Length; ei += 1) {
                                string tok = exts[ei].Trim();
                                if (tok.Length > 0 && lowPath.EndsWith(tok)) { return true; }
                            }
                            return false;
                        }
                    }
                }
            }
        }
        if (this._dndKind == "xaml_control") {
            return targetKind == "XamlCanvas";
        }
        if (this._dndKind == "xaml_dom_node") {
            return targetKind == "XamlDomTreeItem" || targetKind == "XamlDomTreeRoot";
        }
        if (this._dndKind == "graph_node") {
            return targetKind == "GraphCanvas";
        }
        return false;
    }

    private void PositionInsertionBarForElement(UIElement targetEl, bool topEdge, bool allowed) {
        if (this._dndOverlayCanvas == null || this._dndDropHighlight == null) { return; }
        if (targetEl == null || !ParseUtil.IsValidHandle(this._dndOverlayCanvas.__nativeHandle)) {
            this._dndDropHighlight.Visibility = Visibility.Collapsed;
            return;
        }
        float lx = Visual_ScreenToLocal(this._dndOverlayCanvas.__nativeHandle, targetEl.ViewportX, targetEl.ViewportY, 0);
        float ly = Visual_ScreenToLocal(this._dndOverlayCanvas.__nativeHandle, targetEl.ViewportX, targetEl.ViewportY, 1);
        float w = targetEl.ActualWidth > 1.0f ? targetEl.ActualWidth : targetEl.ScreenBoundsWidth;
        float h = targetEl.ActualHeight > 1.0f ? targetEl.ActualHeight : targetEl.ScreenBoundsHeight;
        UIElement.SetCanvasLeft(this._dndDropHighlight, lx);
        UIElement.SetCanvasTop(this._dndDropHighlight, topEdge ? (ly - 1.5f) : (ly + h - 1.5f));
        this._dndDropHighlight.Width = Math.Maxf(24.0f, w);
        this._dndDropHighlight.Height = 3.0f;
        this._dndDropHighlight.BorderBrush = this.ThemeBrush(allowed ? "Theme.AccentHover" : "Theme.Danger");
        this._dndDropHighlight.Background = this.ThemeBrush(allowed ? "Theme.Accent" : "Theme.Danger");
        this._dndDropHighlight.Visibility = Visibility.Visible;
    }

    private void PositionHighlightForElement(UIElement targetEl, bool allowed) {
        if (this._dndOverlayCanvas == null || this._dndDropHighlight == null) { return; }
        if (targetEl == null || !ParseUtil.IsValidHandle(this._dndOverlayCanvas.__nativeHandle)) {
            this._dndDropHighlight.Visibility = Visibility.Collapsed;
            return;
        }
        float lx = Visual_ScreenToLocal(this._dndOverlayCanvas.__nativeHandle, targetEl.ViewportX, targetEl.ViewportY, 0);
        float ly = Visual_ScreenToLocal(this._dndOverlayCanvas.__nativeHandle, targetEl.ViewportX, targetEl.ViewportY, 1);
        float w = targetEl.ActualWidth > 1.0f ? targetEl.ActualWidth : targetEl.ScreenBoundsWidth;
        float h = targetEl.ActualHeight > 1.0f ? targetEl.ActualHeight : targetEl.ScreenBoundsHeight;
        UIElement.SetCanvasLeft(this._dndDropHighlight, lx);
        UIElement.SetCanvasTop(this._dndDropHighlight, ly);
        this._dndDropHighlight.Width = Math.Maxf(12.0f, w);
        this._dndDropHighlight.Height = Math.Maxf(12.0f, h);
        this._dndDropHighlight.BorderBrush = this.ThemeBrush(allowed ? "Theme.BorderStrong" : "Theme.Danger");
        this._dndDropHighlight.Background = this.ThemeBrush(allowed ? "Theme.AccentSubtle" : "Theme.OverlayBg");
        this._dndDropHighlight.Visibility = Visibility.Visible;
    }

    private void PositionXamlDataDropHighlight(int index, bool allowed) {
        var canvas = this.XamlAdornerCanvas;
        var overlay = this._dndOverlayCanvas;
        var outline = this._dndDropHighlight;
        if (canvas == null || overlay == null || outline == null || !ParseUtil.IsValidHandle(overlay.__nativeHandle)) { return; }
        float zoom = this._xamlArtboardZoom > 0.05f ? this._xamlArtboardZoom : 1.0f;
        float x = Visual_ScreenToLocal(overlay.__nativeHandle, canvas.ViewportX, canvas.ViewportY, 0);
        float y = Visual_ScreenToLocal(overlay.__nativeHandle, canvas.ViewportX, canvas.ViewportY, 1);
        UIElement.SetCanvasLeft(outline, x + this._xamlPanX + this._xamlElXs[index] * zoom);
        UIElement.SetCanvasTop(outline, y + this._xamlPanY + this._xamlElYs[index] * zoom);
        outline.Width = Math.Maxf(2.0f, this._xamlElWs[index] * zoom);
        outline.Height = Math.Maxf(2.0f, this._xamlElHs[index] * zoom);
        outline.BorderBrush = this.ThemeBrush(allowed ? "Theme.AccentHover" : "Theme.BorderSubtle");
        outline.Background = this.ThemeBrush(allowed ? "Theme.AccentSubtle" : "Theme.Transparent");
        outline.Visibility = Visibility.Visible;
    }

    public int _dndBrushDropElemId = -1;
    public float _dndDataDropArtX = 0.0f;
    public float _dndDataDropArtY = 0.0f;
    private void EvaluateDragTargetAt(float screenX, float screenY, bool forceSend) {
        if (this._dndKind == "xaml_data_field") {
            this._dndBrushDropElemId = -1;
            this._dndLastTargetPath = "";
            if (this.EvaluateXamlDataReorderAt(screenX, screenY)) {
                if (this._dndStatusText != null) {
                    this._dndStatusText.Text = "Reorder row in this array";
                    this._dndStatusText.Foreground = this.ThemeBrush("Theme.AccentHover");
                }
                return;
            }
            this.PositionHighlightForElement(null, false);
            string hint = "Drop onto a compatible design control";
            bool ok = false;
            if (this.XamlAdornerCanvas != null && this.IsPointInElement(this.XamlAdornerCanvas, screenX, screenY)) {
                float clx = Visual_ScreenToLocal(this.XamlAdornerCanvas.__nativeHandle, screenX, screenY, 0);
                float cly = Visual_ScreenToLocal(this.XamlAdornerCanvas.__nativeHandle, screenX, screenY, 1);
                float lx = this.XamlScreenToArtboardX(clx);
                float ly = this.XamlScreenToArtboardY(cly);
                this._dndDataDropArtX = lx;
                this._dndDataDropArtY = ly;
                int artIdx = this.FindDeepestArtboardElemIndexAt(lx, ly);
                if (this._dndAssetKind == "Object" || this._dndAssetKind == "Null") {
                    hint = "Drag a compatible field from the record";
                } else if (!this.XamlDataBindingScopeMatches(this._dndEntityId)) {
                    hint = "This field needs its matching ItemTemplate";
                } else if (artIdx >= 0 && artIdx < this._xamlElIds.Length) {
                    string tag = this._xamlElTags[artIdx];
                    string property = this.XamlDataDropProperty(tag, this._dndAssetKind, this._dndEntityId);
                    ok = property.Length > 0;
                    if (ok) {
                        this._dndBrushDropElemId = this._xamlElIds[artIdx];
                        this._dndLastTargetPath = property;
                        hint = this._dndAssetPath + " → " + tag + "." + property;
                    } else if (this.XamlDataIsInsertContainer(tag) && this._dndAssetKind != "Object") {
                        hint = "Alt+drop to insert a bound control";
                    } else {
                        hint = "No compatible field on " + tag;
                    }
                    this.PositionXamlDataDropHighlight(artIdx, ok);
                }
            }
            if (this._dndStatusText != null) {
                this._dndStatusText.Text = hint;
                this._dndStatusText.Foreground = this.ThemeBrush(ok ? "Theme.AccentHover" : "Theme.TextMuted");
            }
            return;
        }
        if (this._dndKind == "xaml_brush_resource" || this._dndKind == "xaml_style_resource") {
            bool isStyleDrag = (this._dndKind == "xaml_style_resource");
            this._dndBrushDropElemId = this._dndEntityId;
            int hit = isStyleDrag ? -1 : this.FindXamlBrushDropSlot(screenX, screenY, this._dndEntityId, this._dndAssetKind);
            if (hit >= 0) {
                this._dndLastTargetPath = this._xamlBrushDropProps[hit];
                this.PositionHighlightForElement(this._xamlBrushDropSlots[hit], true);
            } else if (this.XamlAdornerCanvas != null && this.IsPointInElement(this.XamlAdornerCanvas, screenX, screenY)) {
                float clx = Visual_ScreenToLocal(this.XamlAdornerCanvas.__nativeHandle, screenX, screenY, 0);
                float cly = Visual_ScreenToLocal(this.XamlAdornerCanvas.__nativeHandle, screenX, screenY, 1);
                float lx = this.XamlScreenToArtboardX(clx);
                float ly = this.XamlScreenToArtboardY(cly);
                int artIdx = this.FindDeepestArtboardElemIndexAt(lx, ly);
                if (artIdx >= 0 && artIdx < this._xamlElIds.Length) {
                    this._dndBrushDropElemId = this._xamlElIds[artIdx];
                    string tag = this._xamlElTags[artIdx];
                    this._dndLastTargetPath = isStyleDrag ? "Style"
                        : ((tag == "Rectangle" || tag == "Ellipse" || tag == "Path" || tag == "Polygon") ? "Fill" : "Background");
                    this.PositionHighlightForElement(this.XamlAdornerCanvas, true);
                    hit = 0;
                } else {
                    this._dndLastTargetPath = "";
                    this.PositionHighlightForElement(null, false);
                }
            } else {
                this._dndLastTargetPath = "";
                this.PositionHighlightForElement(null, false);
            }
            if (this._dndStatusText != null) {
                this._dndStatusText.Text = hit >= 0 ? this.LocText("XamlBrushDropApplyTo", "Apply to") + " " + this._dndLastTargetPath
                    : (isStyleDrag ? "Drop on a XAML element to apply Style" : this.LocText("XamlBrushDropHint", "Drop on an Inspector Brush slot or Artboard element"));
                this._dndStatusText.Foreground = this.ThemeBrush(hit >= 0 ? "Theme.AccentHover" : "Theme.TextMuted");
            }
            return;
        }
        if (this._dndKind == "xaml_dom_node") {
            this._dndXamlDropParentId = -1;
            this._dndXamlDropInsertIdx = 0;
            this._dndXamlDropZoneMode = 0;
            this._dndXamlDropDesc = "Cannot drop here";
            this._dndFeedbackAllowed = false;
            UIElement hitHdr = null;

            if (this._xamlDomItemHeaders != null) {
                for (int i = 0; i < this._xamlDomItemHeaders.Length; i += 1) {
                    UIElement xhdr = this._xamlDomItemHeaders[i];
                    if (xhdr != null && this.IsPointInElement(xhdr, screenX, screenY)) {
                        int candId = this._xamlDomItemIds[i];
                        int candParentId = this._xamlDomItemParentIds[i];
                        string candTag = this._xamlDomItemTags[i];
                        int candSibIdx = this._xamlDomItemSiblingIndices[i];
                        hitHdr = xhdr;

                        if (this.IsXamlDomNodeOrDescendant(this._dndEntityId, candId)) {
                            this._dndFeedbackAllowed = false;
                            this._dndXamlDropDesc = "Cannot reparent into self/descendant";
                            this.PositionHighlightForElement(xhdr, false);
                            break;
                        }

                        float ly = Visual_ScreenToLocal(xhdr.__nativeHandle, screenX, screenY, 1);
                        float hh = Math.Maxf(16.0f, xhdr.ActualHeight > 1.0f ? xhdr.ActualHeight : xhdr.ScreenBoundsHeight);
                        bool canContain = this.CanXamlTagAcceptChildren(candTag);

                        if (candParentId >= 0 && ly < hh * 0.28f) {
                            this._dndFeedbackAllowed = true;
                            this._dndXamlDropParentId = candParentId;
                            this._dndXamlDropInsertIdx = candSibIdx;
                            this._dndXamlDropZoneMode = -1;
                            this._dndXamlDropDesc = "Insert before <" + candTag + ">";
                            this.PositionInsertionBarForElement(xhdr, true, true);
                        } else if (candParentId >= 0 && ly > hh * 0.72f) {
                            this._dndFeedbackAllowed = true;
                            this._dndXamlDropParentId = candParentId;
                            this._dndXamlDropInsertIdx = candSibIdx + 1;
                            this._dndXamlDropZoneMode = 1;
                            this._dndXamlDropDesc = "Insert after <" + candTag + ">";
                            this.PositionInsertionBarForElement(xhdr, false, true);
                        } else if (canContain) {
                            this._dndFeedbackAllowed = true;
                            this._dndXamlDropParentId = candId;
                            this._dndXamlDropInsertIdx = this.CountXamlDomDirectChildren(candId);
                            this._dndXamlDropZoneMode = 0;
                            this._dndXamlDropDesc = "Reparent into <" + candTag + ">";
                            this.PositionHighlightForElement(xhdr, true);
                        } else if (candParentId >= 0) {
                            this._dndFeedbackAllowed = true;
                            this._dndXamlDropParentId = candParentId;
                            this._dndXamlDropInsertIdx = candSibIdx + 1;
                            this._dndXamlDropZoneMode = 1;
                            this._dndXamlDropDesc = "Insert after <" + candTag + ">";
                            this.PositionInsertionBarForElement(xhdr, false, true);
                        }
                        break;
                    }
                }
            }

            if (hitHdr == null && this.XamlDomTree != null && this.IsPointInElement(this.XamlDomTree, screenX, screenY) &&
                this._xamlDomNodeIds != null && this._xamlDomNodeIds.Length > 0) {
                int rootId = this._xamlDomNodeIds[0];
                string rootTag = this._xamlDomNodeTags[0];
                if (rootId != this._dndEntityId && this.CanXamlTagAcceptChildren(rootTag)) {
                    this._dndFeedbackAllowed = true;
                    this._dndXamlDropParentId = rootId;
                    this._dndXamlDropInsertIdx = this.CountXamlDomDirectChildren(rootId);
                    this._dndXamlDropZoneMode = 0;
                    this._dndXamlDropDesc = "Append into <" + rootTag + ">";
                    this.PositionHighlightForElement(this.XamlDomTree, true);
                } else if (this._dndDropHighlight != null) {
                    this._dndDropHighlight.Visibility = Visibility.Collapsed;
                }
            } else if (hitHdr == null && this._dndDropHighlight != null) {
                this._dndDropHighlight.Visibility = Visibility.Collapsed;
            }

            if (this._dndStatusText != null) {
                this._dndStatusText.Text = this._dndXamlDropDesc;
                this._dndStatusText.Foreground = this.ThemeBrush(this._dndFeedbackAllowed ? "Theme.AccentHover" : "Theme.Danger");
            }
            if (this._dndGhost != null) {
                this._dndGhost.BorderBrush = this.ThemeBrush(this._dndFeedbackAllowed ? "Theme.BorderStrong" : "Theme.Danger");
            }
            return;
        }

        string tk = "Unknown";
        string tp = "";
        int te = 0;
        string tpath = "";
        float normX = 0.0f;
        float normY = 0.0f;
        bool hasNorm = false;
        UIElement highlightEl = null;

        if (this._materialSlotPaths != null && this.AssetInspectorHost != null && this.AssetInspectorHost.Visibility == Visibility.Visible) {
            for (int mi = 0; mi < this._materialSlotPaths.Length; mi += 1) {
                UIElement slotEl = this._materialSlotElements[mi];
                if (slotEl != null && this.IsPointInElement(slotEl, screenX, screenY)) {
                    tk = "Inspector";
                    tp = "inspector";
                    tpath = this._materialSlotPaths[mi];
                    highlightEl = slotEl;
                    break;
                }
            }
        }
        if (tk == "Unknown" && this._inspectorSlotPaths != null) {
            for (int i = 0; i < this._inspectorSlotPaths.Length; i += 1) {
                string sp = this._inspectorSlotPaths[i];
                UIElement rowEl = this.EntityInspector != null ? this.EntityInspector.GetRowEditor(sp) : null;
                if (rowEl != null && this.IsPointInElement(rowEl, screenX, screenY)) {
                    tk = "Inspector";
                    tp = "inspector";
                    tpath = sp;
                    highlightEl = rowEl;
                    break;
                }
            }
        }
        if (tk == "Unknown" && this._dndKind == "asset" && this.EntityInspector != null &&
            this.IsPointInElement(this.EntityInspector, screenX, screenY) &&
            this._inspectorSlotPaths != null) {
            string lowPath = this._dndAssetPath != null ? this._dndAssetPath.ToLower() : "";
            for (int i = 0; i < this._inspectorSlotPaths.Length; i += 1) {
                if (this._inspectorSlotKinds[i] != "asset") { continue; }
                string flt = this._inspectorSlotFilters[i];
                bool matched = (flt == null || flt.Length == 0);
                if (!matched && lowPath.Length > 0) {
                    string[] exts = flt.ToLower().Split(",");
                    for (int ei = 0; ei < exts.Length; ei += 1) {
                        string tok = exts[ei].Trim();
                        if (tok.Length > 0 && lowPath.EndsWith(tok)) { matched = true; break; }
                    }
                }
                if (matched) {
                    tk = "Inspector";
                    tp = "inspector";
                    tpath = this._inspectorSlotPaths[i];
                    highlightEl = this.EntityInspector;
                    break;
                }
            }
        }
        int nextOutlinerZone = 0;
        int nextOutlinerSibId = 0;
        int nextOutlinerInsIdx = -1;
        int nextOutlinerNewParent = 0;
        string customStatusLabel = "";

        if (tk == "Unknown" && this._outlinerItemHeaders != null) {
            for (int i = 0; i < this._outlinerItemHeaders.Length; i += 1) {
                UIElement hdr = this._outlinerItemHeaders[i];
                if (hdr != null && this.IsPointInElement(hdr, screenX, screenY)) {
                    int candId = this._outlinerItemIds[i];
                    highlightEl = hdr;
                    if (this._dndKind == "entity") {
                        if (this.IsOutlinerEntityOrDescendant(this._dndEntityId, candId)) {
                            tk = "OutlinerEntity";
                            tp = "outliner";
                            te = candId;
                            nextOutlinerZone = 0;
                            customStatusLabel = "Cannot reparent into self/descendant";
                        } else {
                            float ly = Visual_ScreenToLocal(hdr.__nativeHandle, screenX, screenY, 1);
                            float hh = Math.Maxf(18.0f, hdr.ActualHeight > 1.0f ? hdr.ActualHeight : hdr.ScreenBoundsHeight);
                            int candParentId = this.GetOutlinerParentId(candId);
                            int candSibIdx = this.GetOutlinerSiblingIndex(candParentId, candId);
                            string candNm = this.GetOutlinerEntityName(candId);
                            if (ly < hh * 0.25f) {
                                tk = candParentId == 0 ? "OutlinerRoot" : "OutlinerEntity";
                                tp = "outliner";
                                te = candParentId;
                                nextOutlinerZone = -1;
                                nextOutlinerSibId = candId;
                                nextOutlinerInsIdx = candSibIdx;
                                nextOutlinerNewParent = candParentId;
                                customStatusLabel = "Insert above " + candNm;
                            } else if (ly > hh * 0.75f) {
                                tk = candParentId == 0 ? "OutlinerRoot" : "OutlinerEntity";
                                tp = "outliner";
                                te = candParentId;
                                nextOutlinerZone = 1;
                                nextOutlinerSibId = candId;
                                nextOutlinerInsIdx = candSibIdx + 1;
                                nextOutlinerNewParent = candParentId;
                                customStatusLabel = "Insert below " + candNm;
                            } else {
                                tk = "OutlinerEntity";
                                tp = "outliner";
                                te = candId;
                                nextOutlinerZone = 0;
                                nextOutlinerSibId = candId;
                                nextOutlinerInsIdx = -1;
                                nextOutlinerNewParent = candId;
                                customStatusLabel = "Reparent into " + candNm;
                            }
                        }
                    } else {
                        tk = "OutlinerEntity";
                        tp = "outliner";
                        te = candId;
                    }
                    break;
                }
            }
            if (tk == "Unknown" && this.IsPointInElement(this.OutlinerTree, screenX, screenY)) {
                tk = "OutlinerRoot";
                tp = "outliner";
                highlightEl = this.OutlinerTree;
            }
        }
        if (tk == "Unknown" && this._dndKind == "asset" && this._activeStageDocKind == "motion" && this._motionAnim2dActive) {
            string lowDrop = this._dndAssetPath != null ? this._dndAssetPath.ToLower() : "";
            if (this._animTimelineDopeCanvas != null && this.IsPointInElement(this._animTimelineDopeCanvas, screenX, screenY)) {
                float tlx = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, screenX, screenY, 0);
                float tly = Visual_ScreenToLocal(this._animTimelineDopeCanvas.__nativeHandle, screenX, screenY, 1);
                float tlw = Math.Maxf(40.0f, (this._animTimelineDopeCanvas.ActualWidth > 40.0f ? this._animTimelineDopeCanvas.ActualWidth : 480.0f) - 162.0f);
                float tlh = Math.Maxf(80.0f, this._animTimelineDopeCanvas.ActualHeight > 40.0f ? this._animTimelineDopeCanvas.ActualHeight : 180.0f);
                float dropT = this.AnimTimelineXToTime(tlx, 148.0f, tlw);
                bool inEventsLane = (tly > tlh - 46.0f);
                tk = "Inspector";
                tp = "anim2d";
                tpath = inEventsLane ? "anim2d:events" : "anim2d:timeline";
                this._dndLastLocalX = dropT;
                this._dndLastLocalY = tly;
                this._dndHasLocal = true;
                highlightEl = this._animTimelineDopeCanvas;
                if (lowDrop.EndsWith(".anim2d")) {
                    customStatusLabel = inEventsLane ? "Drop -> Spawn Projectile (.anim2d)" : "Drop -> Sub-Anim Track (.anim2d)";
                } else if (lowDrop.EndsWith(".ascene")) {
                    customStatusLabel = "Drop -> Spawn Prefab (.ascene)";
                } else if (lowDrop.EndsWith(".wav") || lowDrop.EndsWith(".ogg")) {
                    customStatusLabel = "Drop -> PlaySound Event";
                } else if (lowDrop.EndsWith(".rs")) {
                    customStatusLabel = "Drop -> Bind Controller Script (.rs)";
                }
            } else if (this.MotionViewport != null && this.IsPointInElement(this.MotionViewport, screenX, screenY)) {
                tk = "Inspector";
                tp = "anim2d";
                tpath = "anim2d:stage";
                this._dndLastLocalX = this._animCurTime;
                this._dndHasLocal = true;
                highlightEl = this.MotionViewport;
                if (lowDrop.EndsWith(".anim2d")) { customStatusLabel = "Drop -> Attach Sub-Anim Track"; }
                else if (lowDrop.EndsWith(".rs")) { customStatusLabel = "Drop -> Bind Controller Script (.rs)"; }
                else if (lowDrop.EndsWith(".wav") || lowDrop.EndsWith(".ogg")) { customStatusLabel = "Drop -> Add Audio Event"; }
            } else if (this._anim2dNavTree != null && this.IsPointInElement(this._anim2dNavTree, screenX, screenY)) {
                tk = "Inspector";
                tp = "anim2d";
                tpath = "anim2d:outliner";
                this._dndLastLocalX = this._animCurTime;
                this._dndHasLocal = true;
                highlightEl = this._anim2dNavTree;
                if (lowDrop.EndsWith(".rs")) { customStatusLabel = "Drop -> Bind Controller Script (.rs)"; }
                else if (lowDrop.EndsWith(".anim2d")) { customStatusLabel = "Drop -> Add Sub-Anim Track"; }
            }
        }
        if (tk == "Unknown" && this._activeStageDocKind == "seq" && this._animTimelineMode == "seq") {
            UIElement timeline = this._animTimelineDopeWrap;
            if (this._animCurveView && this.PaneRootSequencer != null) { timeline = this.PaneRootSequencer; }
            if (timeline != null && timeline.Visibility == Visibility.Visible && this.IsPointInElement(timeline, screenX, screenY)) {
                tk = "SequencerTimeline";
                tp = "sequencer";
                highlightEl = timeline;
                if (this._dndKind == "entity") {
                    customStatusLabel = this.BpLoc("DropBindSeqTrack", "Release to choose an animation property", "松开后选择动画属性");
                }
            }
        }
        if (tk == "Unknown" && this.IsPointInElement(this.SceneViewport, screenX, screenY)) {
            tk = "Viewport";
            tp = "viewport";
            float lx = Visual_ScreenToLocal(this.SceneViewport.__nativeHandle, screenX, screenY, 0);
            float ly = Visual_ScreenToLocal(this.SceneViewport.__nativeHandle, screenX, screenY, 1);
            float vw = Math.Maxf(1.0f, this.SceneViewport.ActualWidth > 1.0f ? this.SceneViewport.ActualWidth : this.SceneViewport.ScreenBoundsWidth);
            float vh = Math.Maxf(1.0f, this.SceneViewport.ActualHeight > 1.0f ? this.SceneViewport.ActualHeight : this.SceneViewport.ScreenBoundsHeight);
            normX = Math.Clampf(lx / vw, 0.0f, 1.0f);
            normY = Math.Clampf(ly / vh, 0.0f, 1.0f);
            hasNorm = true;
            highlightEl = this.SceneViewport;
            if (this.IsSpritePlacementDrag()) {
                customStatusLabel = this.BpLoc("DropPlaceSprite", "Release to place a new sprite", "松开以放置新精灵");
            }
        }
        if (tk == "Unknown" && this._folderItemHeaders != null) {
            for (int i = 0; i < this._folderItemHeaders.Length; i += 1) {
                UIElement fhdr = this._folderItemHeaders[i];
                if (this.IsPointInElement(fhdr, screenX, screenY)) {
                    tk = "ContentDrawerFolder";
                    tp = "assets";
                    tpath = this._folderItemPaths[i];
                    highlightEl = fhdr;
                    break;
                }
            }
        }

        if (tk == "Unknown" && this.IsPointInElement(this.XamlAdornerCanvas, screenX, screenY)) {
            tk = "XamlCanvas";
            tp = "xaml";
            float lx = Visual_ScreenToLocal(this.XamlAdornerCanvas.__nativeHandle, screenX, screenY, 0);
            float ly = Visual_ScreenToLocal(this.XamlAdornerCanvas.__nativeHandle, screenX, screenY, 1);
            float cw = Math.Maxf(1.0f, this.XamlAdornerCanvas.ActualWidth > 1.0f ? this.XamlAdornerCanvas.ActualWidth : this.XamlAdornerCanvas.ScreenBoundsWidth);
            float ch = Math.Maxf(1.0f, this.XamlAdornerCanvas.ActualHeight > 1.0f ? this.XamlAdornerCanvas.ActualHeight : this.XamlAdornerCanvas.ScreenBoundsHeight);
            normX = Math.Clampf(lx / cw, 0.0f, 1.0f);
            normY = Math.Clampf(ly / ch, 0.0f, 1.0f);
            this._dndLastLocalX = this.XamlScreenToArtboardX(lx);
            this._dndLastLocalY = this.XamlScreenToArtboardY(ly);
            this._dndHasLocal = true;
            hasNorm = true;
            highlightEl = this.XamlAdornerCanvas;
        }
        if (tk == "Unknown" && this.IsPointInElement(this.StateMachineGraph, screenX, screenY)) {
            tk = "GraphCanvas";
            tp = "agraph";
            float lx = Visual_ScreenToLocal(this.StateMachineGraph.__nativeHandle, screenX, screenY, 0);
            float ly = Visual_ScreenToLocal(this.StateMachineGraph.__nativeHandle, screenX, screenY, 1);
            float gw = Math.Maxf(1.0f, this.StateMachineGraph.ActualWidth > 1.0f ? this.StateMachineGraph.ActualWidth : this.StateMachineGraph.ScreenBoundsWidth);
            float gh = Math.Maxf(1.0f, this.StateMachineGraph.ActualHeight > 1.0f ? this.StateMachineGraph.ActualHeight : this.StateMachineGraph.ScreenBoundsHeight);
            normX = Math.Clampf(lx / gw, 0.0f, 1.0f);
            normY = Math.Clampf(ly / gh, 0.0f, 1.0f);
            float wx = 0.0f;
            float wy = 0.0f;
            this.GraphLocalToWorld(lx, ly, ref wx, ref wy);
            this._dndLastLocalX = wx;
            this._dndLastLocalY = wy;
            this._dndHasLocal = true;
            hasNorm = true;
            highlightEl = this.StateMachineGraph;
        }

        bool zoneChanged = (nextOutlinerZone != this._dndOutlinerZoneMode ||
                            nextOutlinerSibId != this._dndOutlinerSiblingId ||
                            nextOutlinerInsIdx != this._dndOutlinerInsertIdx);
        this._dndOutlinerZoneMode = nextOutlinerZone;
        this._dndOutlinerSiblingId = nextOutlinerSibId;
        this._dndOutlinerInsertIdx = nextOutlinerInsIdx;
        this._dndOutlinerNewParentId = nextOutlinerNewParent;

        bool localAllowed = this.CheckLocalDropAllowed(tk, te, tpath);
        if (nextOutlinerZone == -1 && highlightEl != null) {
            this.PositionInsertionBarForElement(highlightEl, true, localAllowed);
        } else if (nextOutlinerZone == 1 && highlightEl != null) {
            this.PositionInsertionBarForElement(highlightEl, false, localAllowed);
        } else {
            this.PositionHighlightForElement(highlightEl, localAllowed);
            if (tk == "Viewport" && this.IsSpritePlacementDrag() && this._dndDropHighlight != null &&
                this._dndOverlayCanvas != null && ParseUtil.IsValidHandle(this._dndOverlayCanvas.__nativeHandle)) {
                float px = Visual_ScreenToLocal(this._dndOverlayCanvas.__nativeHandle, screenX, screenY, 0);
                float py = Visual_ScreenToLocal(this._dndOverlayCanvas.__nativeHandle, screenX, screenY, 1);
                UIElement.SetCanvasLeft(this._dndDropHighlight, px - 9.0f);
                UIElement.SetCanvasTop(this._dndDropHighlight, py - 9.0f);
                this._dndDropHighlight.Width = 18.0f;
                this._dndDropHighlight.Height = 18.0f;
            }
        }
        if (this._dndStatusText != null) {
            if (customStatusLabel.Length > 0) {
                this._dndStatusText.Text = customStatusLabel;
            } else {
                this._dndStatusText.Text = localAllowed ? ("Drop -> " + tp) : "Cannot drop here";
            }
            this._dndStatusText.Foreground = this.ThemeBrush(localAllowed ? "Theme.AccentHover" : "Theme.Danger");
        }
        if (this._dndGhost != null) {
            this._dndGhost.BorderBrush = this.ThemeBrush(localAllowed ? "Theme.BorderStrong" : "Theme.Danger");
        }

        bool changed = forceSend || zoneChanged || tk != this._dndLastTargetKind || tp != this._dndLastTargetPane ||
                       te != this._dndLastTargetEntityId || tpath != this._dndLastTargetPath ||
                       (hasNorm && (Math.Absf(normX - this._dndLastNormX) > 0.005f || Math.Absf(normY - this._dndLastNormY) > 0.005f));
        this._dndLastTargetKind = tk;
        this._dndLastTargetPane = tp;
        this._dndLastTargetEntityId = te;
        this._dndLastTargetPath = tpath;
        if (hasNorm) {
            this._dndLastNormX = normX;
            this._dndLastNormY = normY;
        } else {
            this._dndHasLocal = false;
        }

        if (changed) {
            string enc = this.EncodePayloadPair("extra.targetKind", tk) +
                         this.EncodePayloadPair("extra.targetPane", tp) +
                         this.EncodePayloadPair("entityId", EditorMath.IntToStr(te)) +
                         this.EncodePayloadPair("propPath", tpath);
            if (this._dndKind == "entity" && (tk == "OutlinerEntity" || tk == "OutlinerRoot")) {
                string zTag = nextOutlinerZone < 0 ? "above" : (nextOutlinerZone > 0 ? "below" : "inside");
                enc = enc +
                      this.EncodePayloadPair("extra.dropZone", zTag) +
                      this.EncodePayloadPair("extra.newParentId", EditorMath.IntToStr(nextOutlinerNewParent)) +
                      this.EncodePayloadPair("extra.siblingEntityId", EditorMath.IntToStr(nextOutlinerSibId)) +
                      this.EncodePayloadPair("extra.insertIndex", EditorMath.IntToStr(nextOutlinerInsIdx));
                if (nextOutlinerZone < 0) {
                    enc = enc + this.EncodePayloadPair("extra.insertBeforeId", EditorMath.IntToStr(nextOutlinerSibId));
                } else if (nextOutlinerZone > 0) {
                    enc = enc + this.EncodePayloadPair("extra.insertAfterId", EditorMath.IntToStr(nextOutlinerSibId));
                }
            }
            if (hasNorm) {
                enc = enc + this.EncodePayloadPair("pointerX", this.FloatToStr(normX)) +
                      this.EncodePayloadPair("pointerY", this.FloatToStr(normY)) +
                      this.EncodePayloadPair("extra.hasPointer", "1");
            }
            this.DispatchCommand("dnd_update", enc);
        }
    }

    public void OnShellDragMouseMove(MouseEventArgs e) {
        if (e == null || (!this._dndCandidate && !this._dndActive)) { return; }
        if (!this._dndActive) {
            float dx = e.X - this._dndStartX;
            float dy = e.Y - this._dndStartY;
            if (dx * dx + dy * dy < 25.0f) { return; }
            this._dndActive = true;
            this.CaptureMouse();
            if (this._dndGhostText != null) { this._dndGhostText.Text = this._dndLabel; }
            if (this._dndOverlayCanvas != null) { this._dndOverlayCanvas.Visibility = Visibility.Visible; }

            if (this._dndKind != "xaml_dom_node" && this._dndKind != "xaml_brush_resource" && this._dndKind != "xaml_style_resource" && this._dndKind != "xaml_data_field") {
                string beginEnc = this.EncodePayloadPair("extra.kind", this._dndKind) +
                                  this.EncodePayloadPair("extra.sourcePane", this._dndSourcePane) +
                                  this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._dndEntityId)) +
                                  this.EncodePayloadPair("assetPath", this._dndAssetPath) +
                                  this.EncodePayloadPair("extra.assetKind", this._dndAssetKind) +
                                  this.EncodePayloadPair("extra.identifier", this._dndLabel) +
                                  this.EncodePayloadPair("textPayload", this._dndLabel);
                this.DispatchCommand("dnd_begin", beginEnc);
            }
        }

        if (this._dndOverlayCanvas != null && this._dndGhost != null && ParseUtil.IsValidHandle(this._dndOverlayCanvas.__nativeHandle)) {
            float gx = Visual_ScreenToLocal(this._dndOverlayCanvas.__nativeHandle, e.X, e.Y, 0);
            float gy = Visual_ScreenToLocal(this._dndOverlayCanvas.__nativeHandle, e.X, e.Y, 1);
            UIElement.SetCanvasLeft(this._dndGhost, gx + 12.0f);
            UIElement.SetCanvasTop(this._dndGhost, gy + 12.0f);
        }
        if (this._overlayContentDrawerOpen && !this._overlayContentDrawerPinned &&
            this._dndActive && this._dndKind == "asset" &&
            this._contentDrawerOverlayLayer != null && this._contentDrawerOverlayLayer.Visibility == Visibility.Visible &&
            !this.IsPointInElement(this._contentDrawerOverlayCard, e.X, e.Y)) {
            this._contentDrawerOverlayLayer.Visibility = Visibility.Collapsed;
        }
        this.EvaluateDragTargetAt(e.X, e.Y, false);
    }

    public void OnShellDragMouseLeftUp(MouseButtonEventArgs e) {
        this._docTabDragIndex = -1;
        this._docTabDragging = false;
        int pendingId = this._pendingOutlinerClickId;
        bool pendingCtrl = this._pendingOutlinerClickCtrl;
        bool pendingShift = this._pendingOutlinerClickShift;
        bool pendingSlowRename = this._pendingOutlinerSlowRename;
        int pendingXamlId = this._pendingXamlDomClickId;
        bool pendingXamlCtrl = this._pendingXamlDomClickCtrl;
        bool pendingXamlShift = this._pendingXamlDomClickShift;
        string pendingAsset = this._pendingAssetClickPath;
        this._pendingOutlinerClickId = 0;
        this._pendingOutlinerClickCtrl = false;
        this._pendingOutlinerClickShift = false;
        this._pendingOutlinerSlowRename = false;
        this._pendingXamlDomClickId = -1;
        this._pendingXamlDomClickCtrl = false;
        this._pendingXamlDomClickShift = false;
        this._pendingAssetClickPath = "";

        if (!this._dndCandidate && !this._dndActive) {
            if (pendingXamlId >= 0) {
                bool ctrl = pendingXamlCtrl || (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
                bool shift = pendingXamlShift || (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()));
                string xSelEnc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(pendingXamlId)) +
                                 this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(pendingXamlId)) +
                                 this.EncodePayloadPair("extra.ctrlToggle", ctrl ? "1" : "0") +
                                 this.EncodePayloadPair("extra.shiftRange", shift ? "1" : "0");
                this.DispatchCommand("xaml_select_element", xSelEnc);
            } else if (pendingId != 0) {
                bool ctrl = pendingCtrl || (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
                bool shift = pendingShift || (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()));
                if (!ctrl && !shift && pendingSlowRename) {
                    this.BeginOutlinerRename(pendingId);
                } else {
                    this.SelectEntityFromOutlinerEx(pendingId, ctrl, shift);
                }
            } else if (pendingAsset != null && pendingAsset.Length > 0) {
                this.HostSelectAssetPath(pendingAsset);
                this.DispatchCommand("select_asset", this.EncodePayloadPair("assetPath", pendingAsset));
            }
            return;
        }
        if (!this._dndActive) {
            this._dndCandidate = false;
            this.ReleaseMouseCapture();
            if (pendingXamlId >= 0) {
                bool ctrl = pendingXamlCtrl || (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
                bool shift = pendingXamlShift || (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()));
                string xSelEnc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(pendingXamlId)) +
                                 this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(pendingXamlId)) +
                                 this.EncodePayloadPair("extra.ctrlToggle", ctrl ? "1" : "0") +
                                 this.EncodePayloadPair("extra.shiftRange", shift ? "1" : "0");
                this.DispatchCommand("xaml_select_element", xSelEnc);
            } else if (pendingId != 0) {
                bool ctrl = pendingCtrl || (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl()));
                bool shift = pendingShift || (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()));
                if (!ctrl && !shift && pendingSlowRename) {
                    this.BeginOutlinerRename(pendingId);
                } else {
                    this.SelectEntityFromOutlinerEx(pendingId, ctrl, shift);
                }
            } else if (pendingAsset != null && pendingAsset.Length > 0) {
                this.HostSelectAssetPath(pendingAsset);
                this.DispatchCommand("select_asset", this.EncodePayloadPair("assetPath", pendingAsset));
            }
            return;
        }
        if (this._dndKind == "xaml_data_field") {
            if (e != null) {
                this.EvaluateDragTargetAt(e.X, e.Y, true);
                int target = this._dndBrushDropElemId;
                bool insert = false;
                // Inserting a new XAML node is explicit; an ordinary drop on
                // an empty/unsupported control never rewrites the page.
                if (target < 0 && this._dataDragToIndex < 0 &&
                    KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt()) && this.XamlAdornerCanvas != null &&
                    this.IsPointInElement(this.XamlAdornerCanvas, e.X, e.Y) &&
                    this.XamlDataBindingScopeMatches(this._dndEntityId) &&
                    this._dndAssetKind != "Object" && this._dndAssetKind != "Null") {
                    int index = this.FindDeepestArtboardElemIndexAt(this._dndDataDropArtX, this._dndDataDropArtY);
                    if (index >= 0 && index < this._xamlElIds.Length && this.XamlDataIsInsertContainer(this._xamlElTags[index])) {
                        target = this._xamlElIds[index];
                        insert = true;
                    }
                }
                if (target < 0 && this._dataDragToIndex < 0 && this.XamlAdornerCanvas != null &&
                    this.IsPointInElement(this.XamlAdornerCanvas, e.X, e.Y)) {
                    this.HostShowViewportToast(this._dndStatusText != null ? this._dndStatusText.Text : "No compatible binding target");
                } else {
                    this.CommitXamlDataGesture(this._dndEntityId, target, this._dndAssetKind,
                        insert, this._dndDataDropArtX, this._dndDataDropArtY);
                }
                e.Handled = true;
            }
            this._dndBrushDropElemId = -1;
            this.ClearDragVisuals();
            this.ReleaseMouseCapture();
            return;
        }
        if (this._dndKind == "xaml_brush_resource" || this._dndKind == "xaml_style_resource") {
            if (e != null) { this.EvaluateDragTargetAt(e.X, e.Y, true); }
            string resource = this._dndAssetPath;
            string docToken = this._dndAssetKind;
            bool onArtboard = this._dndBrushDropElemId >= 0 && this._dndBrushDropElemId != this._dndEntityId;
            int element = this._dndBrushDropElemId >= 0 ? this._dndBrushDropElemId : this._dndEntityId;
            string prop = this._dndLastTargetPath;
            this._dndBrushDropElemId = -1;
            this.ClearDragVisuals();
            this.ReleaseMouseCapture();
            if (e != null && prop != null && prop.Length > 0) {
                this.ApplyXamlResourceRowEx(resource, docToken, element, prop, onArtboard || this._dndKind == "xaml_style_resource");
            }
            if (e != null) { e.Handled = true; }
            return;
        }
        if (this._dndKind == "xaml_dom_node") {
            if (e != null) {
                this.EvaluateDragTargetAt(e.X, e.Y, true);
            }
            int draggedElemId = this._dndEntityId;
            int dropParentId = this._dndXamlDropParentId;
            int dropInsertIdx = this._dndXamlDropInsertIdx;
            bool dropAllowed = this._dndFeedbackAllowed;
            this.ClearDragVisuals();
            this.ReleaseMouseCapture();
            if (dropAllowed && draggedElemId >= 0 && dropParentId >= 0) {
                string repEnc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(draggedElemId)) +
                                this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(draggedElemId)) +
                                this.EncodePayloadPair("parentEntityId", EditorMath.IntToStr(dropParentId)) +
                                this.EncodePayloadPair("extra.parentEntityId", EditorMath.IntToStr(dropParentId)) +
                                this.EncodePayloadPair("extra.newParentId", EditorMath.IntToStr(dropParentId)) +
                                this.EncodePayloadPair("extra.insertIndex", EditorMath.IntToStr(dropInsertIdx));
                this.DispatchCommand("xaml_reparent_or_reorder", repEnc);
            }
            if (e != null) { e.Handled = true; }
            return;
        }
        if (e != null) {
            this.EvaluateDragTargetAt(e.X, e.Y, true);
        }
        string commitEnc = this.EncodePayloadPair("extra.targetKind", this._dndLastTargetKind) +
                           this.EncodePayloadPair("extra.targetPane", this._dndLastTargetPane) +
                           this.EncodePayloadPair("entityId", EditorMath.IntToStr(this._dndLastTargetEntityId)) +
                           this.EncodePayloadPair("propPath", this._dndLastTargetPath);
        if (this._dndKind == "entity" && (this._dndLastTargetKind == "OutlinerEntity" || this._dndLastTargetKind == "OutlinerRoot")) {
            string zTag = this._dndOutlinerZoneMode < 0 ? "above" : (this._dndOutlinerZoneMode > 0 ? "below" : "inside");
            commitEnc = commitEnc +
                        this.EncodePayloadPair("extra.dropZone", zTag) +
                        this.EncodePayloadPair("extra.newParentId", EditorMath.IntToStr(this._dndOutlinerNewParentId)) +
                        this.EncodePayloadPair("extra.siblingEntityId", EditorMath.IntToStr(this._dndOutlinerSiblingId)) +
                        this.EncodePayloadPair("extra.insertIndex", EditorMath.IntToStr(this._dndOutlinerInsertIdx));
            if (this._dndOutlinerZoneMode < 0) {
                commitEnc = commitEnc + this.EncodePayloadPair("extra.insertBeforeId", EditorMath.IntToStr(this._dndOutlinerSiblingId));
            } else if (this._dndOutlinerZoneMode > 0) {
                commitEnc = commitEnc + this.EncodePayloadPair("extra.insertAfterId", EditorMath.IntToStr(this._dndOutlinerSiblingId));
            }
        }
        if (this._dndLastNormX >= 0.0f) {
            commitEnc = commitEnc +
                        this.EncodePayloadPair("pointerX", this.FloatToStr(this._dndLastNormX)) +
                        this.EncodePayloadPair("pointerY", this.FloatToStr(this._dndLastNormY)) +
                        this.EncodePayloadPair("extra.hasPointer", "1");
        }
        if (this._dndHasLocal) {
            commitEnc = commitEnc +
                        this.EncodePayloadPair("extra.hasLocalPos", "1") +
                        this.EncodePayloadPair("extra.localX", this.FloatToStr(this._dndLastLocalX)) +
                        this.EncodePayloadPair("extra.localY", this.FloatToStr(this._dndLastLocalY)) +
                        this.EncodePayloadPair("extra.canvasX", this.FloatToStr(this._dndLastLocalX)) +
                        this.EncodePayloadPair("extra.canvasY", this.FloatToStr(this._dndLastLocalY));
        }
        string droppedAssetPath = this._dndAssetPath;
        string droppedTargetPath = this._dndLastTargetPath;
        bool droppedLocalAllowed = this.CheckLocalDropAllowed(this._dndLastTargetKind, this._dndLastTargetEntityId, droppedTargetPath);
        this.ClearDragVisuals();
        this.ReleaseMouseCapture();
        if (droppedTargetPath == "tilemap:tileset") {
            if (droppedLocalAllowed && droppedAssetPath != null && droppedAssetPath.Length > 0) {
                this.CommitTilemapTilesetPath(droppedAssetPath);
            }
            if (e != null) { e.Handled = true; }
            return;
        }
        if (droppedTargetPath == "anim2d:timeline" || droppedTargetPath == "anim2d:events" || droppedTargetPath == "anim2d:stage" || droppedTargetPath == "anim2d:outliner") {
            if (droppedLocalAllowed && droppedAssetPath != null && droppedAssetPath.Length > 0) {
                string zoneTag = droppedTargetPath == "anim2d:events" ? "events" : (droppedTargetPath == "anim2d:timeline" ? "timeline" : "stage");
                string a2DropEnc = this.EncodePayloadPair("assetPath", droppedAssetPath)
                                 + this.EncodePayloadPair("extra.zone", zoneTag)
                                 + this.EncodePayloadPair("extra.timeSec", this.FloatToStr(this._dndHasLocal ? this._dndLastLocalX : this._animCurTime));
                this.DispatchCommand("anim2d_drop_asset", a2DropEnc);
            }
            if (e != null) { e.Handled = true; }
            return;
        }
        this.DispatchCommand("dnd_commit", commitEnc);
        if (e != null) { e.Handled = true; }
    }
}
