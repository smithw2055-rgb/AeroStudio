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
    private bool _selectToolOnly = false;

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
    public Popup ProjectSettingsPopup;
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
    private string[] _pluginPaneIds;
    private string[] _pluginPaneTitles;
    private string[] _pluginPaneZones;
    private string[] _pluginPaneXamls;

    private CodeDiagnosticItem[] _cachedDiags;
    private InspectorPropertyItem[] _stagingInspector;
    private bool _viewportRightDown = false;
    private int _flyKeysMask = 0;
    public bool _isPlayMode = false;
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

    private DockPane _paneOutliner;
    private DockPane _paneViewport;
    private DockPane _paneGameViewport;
    private DockPane _paneScript;
    private DockPane _paneXaml;
    private DockPane _paneInspector;
    private DockPane _paneAssets;
    private DockPane _paneConsole;
    private DockPane _paneGraph;
    private DockPane _paneSequencer;
    private DockPane _paneProfiler;
    private DockPane _paneDebugger;
    private DockPane _paneHistory;
    private DockPane _paneValidator;
    private DockPane _paneTilemapPalette;
    public string _saved3DDockSpec = "";
    public bool _xamlWorkflowDockActive = false;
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
    private bool _autoSaveEnabledUi = true;
    private float _autoSaveIntervalSecUi = 300.0f;
    private bool _autoSaveDirtyUi = false;
    private string _autoSaveStatusText = "";
    public string _lastInteractedPaneId = "viewport";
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
        this._saved3DDockSpec = "";
        this._xamlWorkflowDockActive = false;
        this._seqTrackLabel = "No Track";
        this.ActiveLanguageCode = "en";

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
        this._seqSampleTimes = new float[0];
        this._seqSampleValues = new float[0];
        this._seqKeyTimes = new float[0];
        this._seqKeyValues = new float[0];
        this._seqKeyModes = new int[0];
        this._seqEventTimes = new float[0];
        this._seqEventNames = new string[0];
        this._recentProjNames = new string[0];
        this._recentProjDirs = new string[0];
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
        this.BuildTopMenuBar();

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

        this.BuildQuickOpenPalette();
        this.BuildProjectHubModal();
        this.BuildProjectSettingsModal();
        this.BuildDeleteImpactModal();
        this.BuildCrashRecoveryModal();
        this.BuildDragDropOverlay();

        if (this.MainDock != null) {
            this.MainDock.Focusable = true;
        }
        this._paneAssets = this.MainDock.RegisterPane("assets", "Assets", assetHost, DockZone.Left);
        this._paneOutliner = this.MainDock.RegisterPane("outliner", "Outliner", outlinerHost, DockZone.Left);
        this._paneXamlObjects = this.MainDock.RegisterPane("xaml_objects", "Objects & Timeline", xamlObjectsHost, DockZone.Left);
        this._paneXamlStates = this.MainDock.RegisterPane("xaml_states", "States & Resources", xamlStatesHost, DockZone.Left);
        this._paneViewport = this.MainDock.RegisterPane("viewport", "Scene Viewport", sceneVpHost, DockZone.Center);
        this._paneGameViewport = this.MainDock.RegisterPane("game_viewport", "Game Viewport", gameVpHost, DockZone.Center);
        this._paneScript = this.MainDock.RegisterPane("script", "Code (.rs)", codePaneHost, DockZone.Center);
        this._paneXaml = this.MainDock.RegisterPane("xaml", "XAML Split Designer", xamlHost, DockZone.Center);
        this._paneGraph = this.MainDock.RegisterPane("agraph", "Visual Graph (.agraph)", graphHost, DockZone.Center);
        this._paneInspector = this.MainDock.RegisterPane("inspector", "Inspector", inspectorHost, DockZone.Right);
        this._paneHistory = this.MainDock.RegisterPane("history", "Undo History", historyHost, DockZone.Right);
        this._paneTilemapPalette = this.MainDock.RegisterPane("tilemap_palette", "Tilemap Palette", tilemapPaletteHost, DockZone.Right);
        this._paneConsole = this.MainDock.RegisterPane("console", "Console & Diagnostics", consoleHost, DockZone.Bottom);
        this._paneSequencer = this.MainDock.RegisterPane("sequencer", "Sequencer", seqHost, DockZone.Bottom);
        this._paneXamlStoryboard = this.MainDock.RegisterPane("xaml_storyboard", "UI Storyboard", xamlStoryboardHost, DockZone.Bottom);
        this._paneProfiler = this.MainDock.RegisterPane("profiler", "Profiler & Rewind", profilerHost, DockZone.Bottom);
        this._paneDebugger = this.MainDock.RegisterPane("debugger", "Debugger", dbgHost, DockZone.Bottom);
        this._paneValidator = this.MainDock.RegisterPane("validator", "Validator", validatorHost, DockZone.Bottom);

        this.RegisterPaneMetadata("assets", "Assets", assetHost, "L");
        this.RegisterPaneMetadata("outliner", "Outliner", outlinerHost, "L");
        this.RegisterPaneMetadata("xaml_objects", "Objects & Timeline", xamlObjectsHost, "L");
        this.RegisterPaneMetadata("xaml_states", "States & Resources", xamlStatesHost, "L");
        this.RegisterPaneMetadata("viewport", "Scene Viewport", sceneVpHost, "C");
        this.RegisterPaneMetadata("game_viewport", "Game Viewport", gameVpHost, "C");
        this.RegisterPaneMetadata("script", "Code (.rs)", codePaneHost, "C");
        this.RegisterPaneMetadata("xaml", "XAML Split Designer", xamlHost, "C");
        this.RegisterPaneMetadata("agraph", "Visual Graph (.agraph)", graphHost, "C");
        this.RegisterPaneMetadata("inspector", "Inspector", inspectorHost, "R");
        this.RegisterPaneMetadata("history", "Undo History", historyHost, "R");
        this.RegisterPaneMetadata("tilemap_palette", "Tilemap Palette", tilemapPaletteHost, "R");
        this.RegisterPaneMetadata("console", "Console & Diagnostics", consoleHost, "B");
        this.RegisterPaneMetadata("sequencer", "Sequencer", seqHost, "B");
        this.RegisterPaneMetadata("xaml_storyboard", "UI Storyboard", xamlStoryboardHost, "B");
        this.RegisterPaneMetadata("profiler", "Profiler & Rewind", profilerHost, "B");
        this.RegisterPaneMetadata("debugger", "Debugger", dbgHost, "B");
        this.RegisterPaneMetadata("validator", "Validator", validatorHost, "B");

        this.MainDock.LeftSplitRatio = 0.22f;
        this._suppressCenterTabSync = true;
        this.MainDock.ActivatePane("assets");
        this.MainDock.ActivatePane("viewport");
        this.MainDock.ActivatePane("inspector");
        this.MainDock.ActivatePane("console");
        this._suppressCenterTabSync = false;
        this.WireAllDockGroupEvents();
        this.MainDock.MaximizedStateChanged += (object s, EventArgs e) => { self.ApplyThemeToBuiltInControls(); };
        this.InitializeToolbarVectorIcons();
        this.PinLtrNonMirroringSubtrees();
        this.ApplyThemeToBuiltInControls();

        this.BtnGizmoMove.Click += (object s, RoutedEventArgs e) => {
            if (self.IsXamlToolbarContextActive()) {
                self.SelectXamlModalTool("select");
                self.SyncToolbarDynamicThemeBrushes();
            } else {
                self.DispatchCommand("gizmo_translate", "");
            }
        };
        this.BtnGizmoRotate.Click += (object s, RoutedEventArgs e) => {
            if (self.IsXamlToolbarContextActive()) {
                self.SelectXamlModalTool("pan");
                self.SyncToolbarDynamicThemeBrushes();
            } else {
                self.DispatchCommand("gizmo_rotate", "");
            }
        };
        this.BtnGizmoScale.Click += (object s, RoutedEventArgs e) => {
            if (self.IsXamlToolbarContextActive()) {
                self.SelectXamlModalTool("shape");
                self.SyncToolbarDynamicThemeBrushes();
            } else {
                self.DispatchCommand("gizmo_scale", "");
            }
        };
        this.BtnGizmoSnap.Click += (object s, RoutedEventArgs e) => {
            if (self.IsXamlToolbarContextActive()) {
                self._xamlSnapGuidesOn = !self._xamlSnapGuidesOn;
                if (self._btnXamlSnapGuides != null) {
                    self.BindThemeBackground(self._btnXamlSnapGuides, self._xamlSnapGuidesOn ? "Theme.AccentSubtle" : "Theme.BgInput");
                    self.BindThemeForeground(self._btnXamlSnapGuides, self._xamlSnapGuidesOn ? "Theme.AccentHover" : "Theme.TextMuted");
                }
                self.SyncToolbarDynamicThemeBrushes();
            } else {
                self.DispatchCommand("gizmo_toggle_snap", "");
            }
        };
        this.BtnUndo.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("undo", ""); };
        this.BtnRedo.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("redo", ""); };
        this.BtnSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveScript(); };
        this.BtnPlay.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("play", ""); };
        this.BtnPause.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("pause", ""); };
        this.BtnStep.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("step", ""); };
        this.BtnStop.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("stop", ""); };
        this.BtnKeepStop.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("stop_keep", ""); };
        this.BtnToggle2D3D.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_2d_3d", ""); };
        this.BtnTearOff.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("toggle_tearoff_code", ""); };
        this.BtnExportAot.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("export_aot", ""); };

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
            self._pendingOutlinerClickId = 0;
            self._pendingOutlinerClickCtrl = false;
            self._pendingXamlDomClickId = -1;
            self._pendingXamlDomClickCtrl = false;
            self._pendingXamlDomClickShift = false;
        };
        this.PreviewKeyDown += (object s, KeyEventArgs e) => {
            self.OnShellPreviewKeyDown(e);
        };
        this.KeyUp += (object s, KeyEventArgs e) => {
            if (self._isPlayMode) {
                self.OnGameViewportKey(e, false);
            }
            self.OnViewportKeyUp(e);
        };
        this.MouseMove += (object s, MouseEventArgs e) => {
            self.OnShellDragMouseMove(e);
        };
        this.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnShellDragMouseLeftUp(e);
            self.WireAllDockGroupEvents();
        };
        this.RefreshLocalizedDynamicUi();
    }

    private void InitializeToolbarVectorIcons() {
        this.SetPureIconButtonContent(this.BtnSave, "save", "Theme.Success", 13.0f);
        this.SetPureIconButtonContent(this.BtnUndo, "undo", "Theme.TextSecondary", 13.0f);
        this.SetPureIconButtonContent(this.BtnRedo, "redo", "Theme.TextSecondary", 13.0f);
        this.SetDualIconButtonContent(this.BtnToggle2D3D, "cube", "BtnToggle2D3D", "3D / 2D", "Theme.AccentHover", "Theme.TextSecondary", 12.0f);
        this.SetDualIconButtonContent(this.BtnExportAot, "export", "BtnExportAot", "AOT", "Theme.AccentHover", "Theme.TextSecondary", 12.0f);
        this.SyncToolbarDynamicThemeBrushes();
    }

    public bool IsXamlToolbarContextActive() {
        if (this._isPlayMode) { return false; }
        if (this._lastInteractedPaneId == "xaml") { return true; }
        if (this.MainDock != null && this.ActivePaneIdForZone(DockZone.Center) == "xaml" &&
            (this._lastInteractedPaneId == "xaml_objects" ||
             this._lastInteractedPaneId == "xaml_states" ||
             this._lastInteractedPaneId == "xaml_storyboard")) {
            return true;
        }
        return false;
    }

    public void SyncToolbarDynamicThemeBrushes() {
        bool xamlCtx = this.IsXamlToolbarContextActive();
        bool moveOn = xamlCtx
            ? (this._xamlActiveTool == "select" || this._xamlActiveTool == "direct")
            : (this._activeToolbarGizmoMode == 0 && !this._selectToolOnly);
        bool rotOn = xamlCtx
            ? (this._xamlActiveTool == "pan")
            : (this._activeToolbarGizmoMode == 1 && !this._selectToolOnly);
        bool scaleOn = xamlCtx
            ? (this._xamlActiveTool == "shape")
            : (this._activeToolbarGizmoMode == 2 && !this._selectToolOnly);
        bool snapOn = xamlCtx ? this._xamlSnapGuidesOn : this._activeToolbarSnap;
        if (this.BtnGizmoMove != null) {
            this.BindThemeBackground(this.BtnGizmoMove, moveOn ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnGizmoMove, "move", moveOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
        }
        if (this.BtnGizmoRotate != null) {
            this.BindThemeBackground(this.BtnGizmoRotate, rotOn ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnGizmoRotate, "rotate", rotOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
        }
        if (this.BtnGizmoScale != null) {
            this.BindThemeBackground(this.BtnGizmoScale, scaleOn ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnGizmoScale, "scale", scaleOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
        }
        if (this.BtnGizmoSnap != null) {
            this.BindThemeBackground(this.BtnGizmoSnap, snapOn ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnGizmoSnap, "snap", snapOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
        }
        if (this.BtnPlay != null) {
            this.BindThemeBackground(this.BtnPlay, this._isPlayMode ? "Theme.Success" : "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnPlay, "play", this._isPlayMode ? "Theme.TextOnAccent" : "Theme.Success", 13.0f);
            this.BtnPlay.Opacity = 1.0f;
        }
        float playSubOp = this._isPlayMode ? 1.0f : 0.55f;
        if (this.BtnPause != null) {
            this.BindThemeBackground(this.BtnPause, "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnPause, "pause", "Theme.Warning", 12.5f);
            this.BtnPause.Opacity = playSubOp;
        }
        if (this.BtnStep != null) {
            this.BindThemeBackground(this.BtnStep, "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnStep, "step", "Theme.AccentHover", 12.5f);
            this.BtnStep.Opacity = playSubOp;
        }
        if (this.BtnStop != null) {
            this.BindThemeBackground(this.BtnStop, "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnStop, "stop", "Theme.Danger", 12.0f);
            this.BtnStop.Opacity = playSubOp;
        }
        if (this.BtnKeepStop != null) {
            this.BindThemeBackground(this.BtnKeepStop, "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnKeepStop, "keep", "Theme.Purple", 12.5f);
            this.BtnKeepStop.Opacity = playSubOp;
        }
        if (this.BtnTearOff != null) {
            this.BindThemeBackground(this.BtnTearOff, this._tearOffCodeActive ? "Theme.Warning" : "Theme.BgInput");
            this.SetPureIconButtonContent(this.BtnTearOff, "tearoff", this._tearOffCodeActive ? "Theme.TextOnAccent" : "Theme.TextSecondary", 13.0f);
        }
    }

    private void PinLtrNonMirroringSubtrees() {
        if (this.SceneViewport != null) { this.SceneViewport.FlowDirection = "LeftToRight"; }
        if (this.GameViewportStage != null) { this.GameViewportStage.FlowDirection = "LeftToRight"; }
        if (this.GameViewport != null) { this.GameViewport.FlowDirection = "LeftToRight"; }
        if (this.GameStatsHudOverlay != null) { this.GameStatsHudOverlay.FlowDirection = "LeftToRight"; }
        if (this.CameraPipImage != null) { this.CameraPipImage.FlowDirection = "LeftToRight"; }
        if (this.GraphShaderPreviewImage != null) { this.GraphShaderPreviewImage.FlowDirection = "LeftToRight"; }
        if (this.CodeWorkbench != null) { this.CodeWorkbench.FlowDirection = "LeftToRight"; }
        if (this.XamlSplitPane != null) { this.XamlSplitPane.FlowDirection = "LeftToRight"; }
        if (this.XamlLiveCanvasHost != null) { this.XamlLiveCanvasHost.FlowDirection = "LeftToRight"; }
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.FlowDirection = "LeftToRight"; }
        if (this.StateMachineGraph != null) { this.StateMachineGraph.FlowDirection = "LeftToRight"; }
        if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.FlowDirection = "LeftToRight"; }
        if (this.TilemapPaletteCanvas != null) { this.TilemapPaletteCanvas.FlowDirection = "LeftToRight"; }
        if (this.SequencerCurveCanvas != null) { this.SequencerCurveCanvas.FlowDirection = "LeftToRight"; }
        if (this.ProfilerChartCanvas != null) { this.ProfilerChartCanvas.FlowDirection = "LeftToRight"; }
        if (this.AssetPreviewImage != null) { this.AssetPreviewImage.FlowDirection = "LeftToRight"; }
        if (this.TexturePreviewImage != null) { this.TexturePreviewImage.FlowDirection = "LeftToRight"; }
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.FlowDirection = "LeftToRight"; }
        if (this.AudioWaveformCanvas != null) { this.AudioWaveformCanvas.FlowDirection = "LeftToRight"; }
        if (this.GltfPreviewImage != null) { this.GltfPreviewImage.FlowDirection = "LeftToRight"; }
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
        return acc;
    }

    public void DispatchCommand(string cmd, string encodedPayload) {
        if (cmd == null || cmd.Length == 0) { return; }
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

    private void RefreshDockGroupTabHeaders(DockZone zone) {
        DockTabGroup grp = this.MainDock.ZoneGroup(zone);
        if (grp == null) { return; }
        int cnt = grp.PaneCount();
        if (cnt <= 0) { return; }
        if (cnt == 1) {
            DockPane only = grp.ActivePane();
            if (only != null) {
                grp.RemovePaneById(only.PaneId);
                grp.AddPane(only, true);
            }
            return;
        }
        int saved = grp.SelectedIndex;
        int temp = saved == 0 ? 1 : 0;
        grp.SelectedIndex = temp;
        grp.SelectedIndex = saved;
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
        this.BuildTopMenuBar();
        this.BuildOutlinerContextMenu();
        if (this.OutlinerTree != null) { this.OutlinerTree.ContextMenu = this.OutlinerContextMenu; }
        this.BuildViewportContextMenu();
        this.InitializeToolbarVectorIcons();

        this.ApplyLocIconButton(this._btnAddCube, "cube_add", "Theme.AccentHover", 12.0f, "TipAddCube", "Create New 3D Cube Entity");
        this.ApplyLocIconButton(this._btnAddSprite, "sprite_add", "Theme.Success", 12.0f, "TipAddSprite", "Create New 2D Sprite Entity");
        this.ApplyLocIconButton(this._btnDupEnt, "duplicate", "Theme.TextSecondary", 12.0f, "TipDup", "Duplicate Selected Entity (Ctrl+D)");
        this.ApplyLocIconButton(this._btnDelEnt, "trash", "Theme.Danger", 12.0f, "TipDel", "Delete Selected Entity (Delete)");
        this.ApplyLocIconButton(this._btnReparentEnt, "reparent", "Theme.TextSecondary", 12.0f, "TipReparent", "Reparent Selected Entities");
        this.ApplyLocIconButton(this._btnExtractPrefab, "prefab", "Theme.Info", 12.0f, "TipExtractPrefab", "Extract Selected Subtree into a Reusable Prefab");

        this.ApplyLocIconButton(this._btnNewFolder, "folder_add", "Theme.TextSecondary", 12.0f, "TipNewFolder", "Create New Folder in Current Directory");
        this.ApplyLocIconButton(this._btnNewScript, "script_add", "Theme.Success", 12.0f, "TipNewScript", "Create New RealScript (.rs) Asset");
        this.ApplyLocIconButton(this._btnNewScene, "scene_add", "Theme.AccentHover", 12.0f, "TipNewScene", "Create New Scene (.ascene) Asset");
        this.ApplyLocIconButton(this._btnNewMaterial, "material_add", "Theme.Info", 12.0f, "TipNewMaterial", "Create New Material (.amat) Asset");
        this.ApplyLocIconButton(this._btnNewSequencer, "seq_add", "Theme.Purple", 12.0f, "TipNewSequencer", "Create New Sequencer Clip (.aseq) Asset");
        this.ApplyLocIconButton(this._btnAssetRefresh, "refresh", "Theme.TextSecondary", 12.0f, "TipRefresh", "Rescan Project Assets Folder");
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

        this.ApplyLocIconChipButton(this._btnXamlSave, "save", "Theme.Success", "MenuSaveXaml", "Save XAML", "Theme.TextSecondary", 11.5f, "TipXamlSave", "Save Active XAML Document to Disk");

        this.ApplyLocIconChipButton(this._btnPrefabApply, "apply", "Theme.Success", "BtnApplyAll", "Apply All", "Theme.TextSecondary", 11.5f, "TipApplyAll", "Apply All Prefab Instance Overrides Back to Source Prefab");
        this.ApplyLocIconChipButton(this._btnPrefabRevert, "reset", "Theme.Danger", "BtnRevertAll", "Revert All", "Theme.TextSecondary", 11.5f, "TipRevertAll", "Revert All Overrides on This Prefab Instance");
        this.ApplyLocIconChipButton(this._btnPrefabOpen, "open_external", "Theme.AccentHover", "BtnOpenPrefab", "Open Prefab", "Theme.TextSecondary", 11.5f, "TipOpenPrefab", "Open Source Prefab in Isolation Stage");
        this.ApplyLocIconChipButton(this._btnAddComponent, "add", "Theme.AccentHover", "BtnAddComponent", "+ Component", "Theme.TextSecondary", 11.0f, "TipAddComponent", "Add or Remove Built-In Engine Components");
        this.ApplyLocIconChipButton(this._btnAttachScript, "script", "Theme.Success", "BtnAttachScript", "+ Script", "Theme.TextSecondary", 11.0f, "TipAttachScript", "Attach or Detach RealScript Components");
        this.ApplyLocIconChipButton(this._btnCodeComplete, "complete", "Theme.AccentHover", "BtnComplete", "Complete", "Theme.TextSecondary", 11.5f, "TipComplete", "Trigger IntelliSense Completion (Ctrl+Space)");
        this.ApplyLocIconChipButton(this._btnCodeFormat, "format", "Theme.TextSecondary", "BtnFormat", "Format", "Theme.TextSecondary", 11.5f, "TipFormat", "Format Active Script (Shift+Alt+F)");
        this.ApplyLocIconChipButton(this._btnCodeSave, "save", "Theme.Success", "BtnSave", "Save & HotReload", "Theme.TextSecondary", 11.5f, "TipSave", "Save Script & Trigger Hot-Reload (Ctrl+S)");

        if (this._btnVpGrid != null) { this._btnVpGrid.SetToolTip(this.LocText("TipGrid", "Toggle Scene Viewport World Grid")); }
        if (this._btnVpColliders2D != null) { this._btnVpColliders2D.SetToolTip(this.LocText("TipColliders2D", "Toggle 2D Collider Gizmo Overlays")); }
        if (this._btnVpCollidersAll != null) { this._btnVpCollidersAll.SetToolTip(this.LocText("TipCollidersAll", "Toggle 2D & 3D Collider Wireframes")); }
        if (this._btnVpCamGizmos != null) { this._btnVpCamGizmos.SetToolTip(this.LocText("TipCamGizmos", "Toggle Camera Frustum Gizmos")); }
        if (this._btnVpLightGizmos != null) { this._btnVpLightGizmos.SetToolTip(this.LocText("TipLightGizmos", "Toggle Light Gizmos")); }
        if (this._btnVpSurfaceSnap != null) { this._btnVpSurfaceSnap.SetToolTip(this.LocText("TipSurfaceSnap", "Toggle Surface Snap (V)")); }
        this.ApplyLocIconChipButton(this._btnVpSpace, this._localGizmoSpace ? "local" : "world", this._localGizmoSpace ? "Theme.TextOnAccent" : "Theme.TextSecondary", this._localGizmoSpace ? "BtnSpaceLocal" : "BtnSpaceWorld", this._localGizmoSpace ? "Local" : "World", this._localGizmoSpace ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f, "TipGizmoSpace", "Toggle World / Local Transform Gizmo Space (X)");
        this.ApplyLocIconChipButton(this._btnVpPivot, this._gizmoPivotMode == 1 ? "center" : "pivot", this._gizmoPivotMode == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary", this._gizmoPivotMode == 1 ? "BtnPivotModeCenter" : "BtnPivotModePivot", this._gizmoPivotMode == 1 ? "Center" : "Pivot", this._gizmoPivotMode == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f, "TipPivotMode", "Toggle Pivot / Center Gizmo Origin (Z)");
        this.UpdateViewportToolbarDynamicText();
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
        if (this.EnumPickersExpander != null) { this.EnumPickersExpander.SetHeader(this.LocText("HdrComponentTools", "Component & Enum Pickers")); }
        if (this.SignalsExpander != null) { this.SignalsExpander.SetHeader(this.LocText("HdrSignals", "Signals")); }

        if (this._paneOutliner != null) { this._paneOutliner.Title = this.LocText("PaneOutliner", "Outliner"); }
        if (this._paneViewport != null) { this._paneViewport.Title = this.LocText("PaneViewport", "Scene Viewport"); }
        if (this._paneGameViewport != null) { this._paneGameViewport.Title = this.LocText("PaneGameViewport", "Game Viewport"); }
        if (this._paneScript != null) { this._paneScript.Title = this.LocText("PaneScript", "Code (.rs)"); }
        if (this._paneXaml != null) { this._paneXaml.Title = this.LocText("PaneXaml", "XAML Split Designer"); }
        if (this._paneInspector != null) { this._paneInspector.Title = this.LocText("PaneInspector", "Inspector"); }
        if (this._paneAssets != null) { this._paneAssets.Title = this.LocText("PaneAssets", "Assets"); }
        if (this._paneConsole != null) { this._paneConsole.Title = this.LocText("PaneConsole", "Console & Diagnostics"); }
        if (this._paneGraph != null) { this._paneGraph.Title = this.LocText("PaneGraph", "Visual Graph (.agraph)"); }
        if (this._paneSequencer != null) { this._paneSequencer.Title = this.LocText("PaneSequencer", "Sequencer"); }
        if (this._paneProfiler != null) { this._paneProfiler.Title = this.LocText("PaneProfiler", "Profiler & Rewind"); }
        if (this._paneDebugger != null) { this._paneDebugger.Title = this.LocText("PaneDebugger", "Debugger"); }
        if (this._paneHistory != null) { this._paneHistory.Title = this.LocText("PaneHistory", "Undo History"); }
        if (this._paneValidator != null) { this._paneValidator.Title = this.LocText("PaneValidator", "Validator"); }
        if (this._paneTilemapPalette != null) { this._paneTilemapPalette.Title = this.LocText("PaneTilemapPalette", "Tilemap Palette"); }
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
        if (this.ConsoleSearchBox != null) {
            this.ConsoleSearchBox.PlaceholderText = this.LocText("FilterLogsPlaceholder", "Filter logs...");
        }
        this.RefreshDockGroupTabHeaders(DockZone.Left);
        this.RefreshDockGroupTabHeaders(DockZone.Center);
        this.RefreshDockGroupTabHeaders(DockZone.Right);
        this.RefreshDockGroupTabHeaders(DockZone.Bottom);
        this.SyncRtlLayoutDetails();
        this.RebuildOutlinerTree();
        this.RebuildBreadcrumbs();
        this.RebuildAssetRows();
        this.RebuildConsoleRows();
        this.RebuildHistoryRows();
        this.RebuildValidatorRows();
        this.ApplyThemeToBuiltInControls();
    }

    private void SyncRtlLayoutDetails() {
        bool isRtl = this.ActiveLanguageCode == "ar";
        if (this.AssetTreeBorder != null) {
            this.AssetTreeBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        }
        float popOffset = isRtl ? -320.0f : 320.0f;
        float hubOffset = isRtl ? -260.0f : 260.0f;
        float setOffset = isRtl ? -240.0f : 240.0f;
        float delOffset = isRtl ? -300.0f : 300.0f;
        if (this.QuickOpenPopup != null) { this.QuickOpenPopup.HorizontalOffset = popOffset; }
        if (this.ProjectHubPopup != null) { this.ProjectHubPopup.HorizontalOffset = hubOffset; }
        if (this.ProjectSettingsPopup != null) { this.ProjectSettingsPopup.HorizontalOffset = setOffset; }
        if (this.DeleteImpactPopup != null) { this.DeleteImpactPopup.HorizontalOffset = delOffset; }
        if (this.CrashRecoveryPopup != null) { this.CrashRecoveryPopup.HorizontalOffset = delOffset; }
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
        if (this.QuickOpenPopup != null && this.QuickOpenPopup.IsOpen) { return true; }
        if (this.ProjectHubPopup != null && this.ProjectHubPopup.IsOpen) { return true; }
        if (this.ProjectSettingsPopup != null && this.ProjectSettingsPopup.IsOpen) { return true; }
        if (this.DeleteImpactPopup != null && this.DeleteImpactPopup.IsOpen) { return true; }
        if (this.CrashRecoveryPopup != null && this.CrashRecoveryPopup.IsOpen) { return true; }
        if (this.XamlBindingBuilderPopup != null && this.XamlBindingBuilderPopup.IsOpen) { return true; }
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
            this.IsElementInside(focused, this.SequencerCurveCanvas) ||
            this.IsElementInside(focused, this.TilemapPaletteCanvas) ||
            this.IsElementInside(focused, this.XamlAdornerCanvas) ||
            this.IsElementInside(focused, this.CodeWorkbench) ||
            this.IsElementInside(focused, this.XamlCodeWorkbench)) {
            return "authoring";
        }
        if (this.IsElementInside(focused, this.SceneViewport)) { return "viewport"; }
        if (this.IsElementInside(focused, this.OutlinerTree) || this._lastInteractedPaneId == "outliner") { return "outliner"; }
        if (this._lastInteractedPaneId == "viewport" || this.HostGetActiveCenterPaneId() == "viewport") { return "viewport"; }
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
        if (actionId == "file.save_all") { this.RequestSaveAll(); return true; }
        if (actionId == "pane.maximize") { this.HostToggleMaximizeActivePane(); return true; }
        if (actionId == "pie.toggle_play") { this.DispatchCommand("toggle_play", ""); return true; }
        if (actionId == "outliner.rename") { this.BeginOutlinerRenameSelected(); return true; }
        if (actionId == "edit.duplicate") { this.DispatchCommand("duplicate_entity", ""); return true; }
        if (actionId == "edit.delete") { this.DispatchCommand("delete_entity", ""); return true; }
        if (actionId == "viewport.gizmo_select") { this.DispatchCommand("gizmo_select", ""); return true; }
        if (actionId == "viewport.gizmo_translate") { this.DispatchCommand("gizmo_translate", ""); return true; }
        if (actionId == "viewport.gizmo_rotate") { this.DispatchCommand("gizmo_rotate", ""); return true; }
        if (actionId == "viewport.gizmo_scale") { this.DispatchCommand("gizmo_scale", ""); return true; }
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
            if (this.IsSameElement(cur, this.SceneViewport)) { return "viewport"; }
            if (this.IsSameElement(cur, this.GameViewport)) { return "game_viewport"; }
            if (this.IsSameElement(cur, this.CodeWorkbench)) { return "script"; }
            if (this.IsSameElement(cur, this.PaneRootXaml) || this.IsSameElement(cur, this.XamlSplitPane)) { return "xaml"; }
            if (this.IsSameElement(cur, this.PaneRootXamlObjects)) { return "xaml_objects"; }
            if (this.IsSameElement(cur, this.PaneRootXamlStates)) { return "xaml_states"; }
            if (this.IsSameElement(cur, this.PaneRootXamlStoryboard)) { return "xaml_storyboard"; }
            if (this.IsSameElement(cur, this.OutlinerTree) || this.IsSameElement(cur, this.OutlinerSearchBox)) { return "outliner"; }
            if (this.IsSameElement(cur, this.EntityInspector)) { return "inspector"; }
            if (this.IsSameElement(cur, this.AssetFolderTree) || this.IsSameElement(cur, this.AssetListPanel) || this.IsSameElement(cur, this.AssetSearchBox)) { return "assets"; }
            if (this.IsSameElement(cur, this.ConsoleLogList) || this.IsSameElement(cur, this.ConsoleSearchBox)) { return "console"; }
            if (this.IsSameElement(cur, this.StateMachineGraph)) { return "agraph"; }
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

    public string MaximizedPaneId() {
        return this.MainDock != null ? this.MainDock.MaximizedPaneId : "";
    }

    public void OnShellPreviewKeyDown(KeyEventArgs e) {
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());

        if (e.Key == KeyCode.Escape) {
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
            if (this.ProjectHubPopup != null && this.ProjectHubPopup.IsOpen) {
                this.HostCloseProjectHub();
                e.Handled = true;
                return;
            }
            if (this.ProjectSettingsPopup != null && this.ProjectSettingsPopup.IsOpen) {
                this.HostCloseProjectSettings();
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
        if (ctrl && e.Key == KeyCode.P) {
            this.HostOpenQuickOpen(shift);
            e.Handled = true;
            return;
        }
        if (shift && alt && e.Key == KeyCode.F) {
            this.RequestCodeFormat();
            e.Handled = true;
            return;
        }

        if (alt && !ctrl && !shift && this.ActivePaneIdForZone(DockZone.Center) == "xaml") {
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
            if (ctrl && e.Key == KeyCode.S) {
                this.RequestSaveAll();
                e.Handled = true;
                return;
            }
            if (e.Key == KeyCode.F5) {
                this.DispatchCommand("toggle_play", "");
                e.Handled = true;
                return;
            }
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

        if ((this._lastInteractedPaneId == "xaml_objects" || this._lastInteractedPaneId == "xaml") &&
            e.Key == KeyCode.F2 && !this.IsTextInputFocused()) {
            this.BeginXamlElementRenameSelected();
            e.Handled = true;
            return;
        }
        if (this.ActivePaneIdForZone(DockZone.Center) == "xaml" &&
            (this._lastInteractedPaneId == "xaml" ||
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
        if (ctrl && e.Key == KeyCode.S) {
            this.RequestSaveAll();
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.F5) {
            this.DispatchCommand("toggle_play", "");
            e.Handled = true;
            return;
        }
        if (this._lastInteractedPaneId == "assets" && this._selectedAssetPath != null && this._selectedAssetPath.Length > 0) {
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

    public bool HostCanTearOffPane(string paneId) {
        return this.FindPaneMetaIndex(paneId) >= 0;
    }

    public string HostGetPaneTitle(string paneId) {
        int idx = this.FindPaneMetaIndex(paneId);
        if (idx < 0) { return paneId == null ? "" : paneId; }
        if (paneId == "outliner") { return this.LocText("PaneOutliner", "Outliner"); }
        if (paneId == "viewport") { return this.LocText("PaneViewport", "Scene Viewport"); }
        if (paneId == "game_viewport") { return this.LocText("PaneGameViewport", "Game Viewport"); }
        if (paneId == "script") { return this.LocText("PaneScript", "Code (.rs)"); }
        if (paneId == "xaml") { return this.LocText("PaneXaml", "XAML Split Designer"); }
        if (paneId == "inspector") { return this.LocText("PaneInspector", "Inspector"); }
        if (paneId == "assets") { return this.LocText("PaneAssets", "Assets"); }
        if (paneId == "console") { return this.LocText("PaneConsole", "Console & Diagnostics"); }
        if (paneId == "agraph") { return this.LocText("PaneGraph", "Visual Graph (.agraph)"); }
        if (paneId == "sequencer") { return this.LocText("PaneSequencer", "Sequencer"); }
        if (paneId == "profiler") { return this.LocText("PaneProfiler", "Profiler & Rewind"); }
        if (paneId == "debugger") { return this.LocText("PaneDebugger", "Debugger"); }
        if (paneId == "history") { return this.LocText("PaneHistory", "Undo History"); }
        if (paneId == "validator") { return this.LocText("PaneValidator", "Validator"); }
        if (paneId == "tilemap_palette") { return this.LocText("PaneTilemapPalette", "Tilemap Palette"); }
        if (paneId == "xaml_objects") { return "Objects & Timeline"; }
        if (paneId == "xaml_states") { return "States & Resources"; }
        if (paneId == "xaml_storyboard") { return "UI Storyboard"; }
        return this._paneMetaTitles[idx];
    }

    public bool HostTearOffPane(string paneId) {
        if (this.MainDock == null || paneId == null || paneId.Length == 0) { return false; }
        int idx = this.FindPaneMetaIndex(paneId);
        if (idx < 0) { return false; }
        string curZone = this.FindZoneTagForPane(this.MainDock.RootDockNode(), paneId);
        if (curZone.Length > 0) {
            this._paneMetaSavedZones[idx] = curZone;
        }
        if (this.MainDock.IsPaneMaximized && this.MainDock.MaximizedPaneId == paneId) {
            this.MainDock.RestoreMaximizedPane();
        }
        bool ok = this.MainDock.UnregisterPane(paneId);
        if (this._lastInteractedPaneId == paneId) {
            string fallback = this.ActivePaneIdForZone(DockZone.Center);
            this._lastInteractedPaneId = fallback.Length > 0 ? fallback : "viewport";
        }
        this.RecoverDetachedFocus(null);
        this.WireAllDockGroupEvents();
        this.ApplyThemeToBuiltInControls();
        return ok;
    }

    public bool HostRedockPane(string paneId) {
        if (this.MainDock == null || paneId == null || paneId.Length == 0) { return false; }
        int idx = this.FindPaneMetaIndex(paneId);
        if (idx < 0) { return false; }
        string zTag = this._paneMetaSavedZones[idx];
        if (zTag == null || zTag.Length == 0) { zTag = this._paneMetaDefaultZones[idx]; }
        DockPane dp = this.MainDock.RegisterPane(
            paneId, this.HostGetPaneTitle(paneId), this._paneMetaContents[idx], this.ZoneFromTag(zTag));
        if (dp == null) { return false; }
        if (paneId == "outliner") { this._paneOutliner = dp; }
        else if (paneId == "viewport") { this._paneViewport = dp; }
        else if (paneId == "game_viewport") { this._paneGameViewport = dp; }
        else if (paneId == "script") { this._paneScript = dp; }
        else if (paneId == "xaml") { this._paneXaml = dp; }
        else if (paneId == "inspector") { this._paneInspector = dp; }
        else if (paneId == "assets") { this._paneAssets = dp; }
        else if (paneId == "console") { this._paneConsole = dp; }
        else if (paneId == "agraph") { this._paneGraph = dp; }
        else if (paneId == "sequencer") { this._paneSequencer = dp; }
        else if (paneId == "profiler") { this._paneProfiler = dp; }
        else if (paneId == "debugger") { this._paneDebugger = dp; }
        else if (paneId == "history") { this._paneHistory = dp; }
        else if (paneId == "validator") { this._paneValidator = dp; }
        else if (paneId == "tilemap_palette") { this._paneTilemapPalette = dp; }
        else if (paneId == "xaml_objects") { this._paneXamlObjects = dp; }
        else if (paneId == "xaml_states") { this._paneXamlStates = dp; }
        else if (paneId == "xaml_storyboard") { this._paneXamlStoryboard = dp; }
        this.MainDock.ActivatePane(paneId);
        this._lastInteractedPaneId = paneId;
        this.WireAllDockGroupEvents();
        this.ApplyThemeToBuiltInControls();
        return true;
    }

    private UIElement FocusTargetForPane(string paneId) {
        if (paneId == "viewport") { return this.SceneViewport; }
        if (paneId == "game_viewport") { return this.GameViewport; }
        if (paneId == "outliner") { return this.OutlinerTree; }
        if (paneId == "inspector") { return this.EntityInspector; }
        if (paneId == "assets") { return this.AssetFolderTree; }
        if (paneId == "script") { return this.CodeWorkbench; }
        if (paneId == "xaml") { return this.XamlCodeWorkbench; }
        if (paneId == "agraph") { return this.StateMachineGraph; }
        if (paneId == "history") { return this.HistoryEntriesList; }
        if (paneId == "validator") { return this.ValidatorIssuesList; }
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
                        if (!self._suppressCenterTabSync && (self.MainDock == null || !self.MainDock.IsPaneMaximized)) {
                            self._lastInteractedPaneId = ap.PaneId;
                        }
                        if (!self._suppressCenterTabSync && self.MainDock != null &&
                            self.IsSameElement(capturedGrp, self.MainDock.ZoneGroup(DockZone.Center))) {
                            self.DispatchCommand("center_pane_activated", self.EncodePayloadPair("textPayload", ap.PaneId));
                        }
                        self.RecoverDetachedFocus(ap);
                        self.ApplyThemeToBuiltInControls();
                        self.SyncToolbarDynamicThemeBrushes();
                        self.RefreshStatusBarForActiveContext();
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
            "|active=" + (this._lastInteractedPaneId == null ? "viewport" : this._lastInteractedPaneId);
    }

    public bool HostDeserializeFullLayout(string fullSpec) {
        if (fullSpec == null || fullSpec.Length == 0) { return false; }
        string[] parts = fullSpec.Split("|");
        if (parts.Length == 0) { return false; }
        this._suppressCenterTabSync = true;
        bool ok = this.MainDock.DeserializeLayout(parts[0]);
        if (!ok) {
            this._suppressCenterTabSync = false;
            return false;
        }
        string explicitActive = "";
        for (int i = 1; i < parts.Length; i += 1) {
            string seg = parts[i];
            if (seg.StartsWith("left=")) { string id = seg.Substring(5); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("center=")) { string id = seg.Substring(7); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("right=")) { string id = seg.Substring(6); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("bottom=")) { string id = seg.Substring(7); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("active=")) { explicitActive = seg.Substring(7); }
        }
        this._suppressCenterTabSync = false;
        this.WireAllDockGroupEvents();
        if (explicitActive.Length > 0 && this.FindPaneMetaIndex(explicitActive) >= 0) {
            this._lastInteractedPaneId = explicitActive;
        } else if (this.MainDock.IsPaneMaximized && this.MainDock.MaximizedPaneId.Length > 0) {
            this._lastInteractedPaneId = this.MainDock.MaximizedPaneId;
        } else {
            string centerId = this.ActivePaneIdForZone(DockZone.Center);
            this._lastInteractedPaneId = centerId.Length > 0 ? centerId : "viewport";
        }
        this.RecoverDetachedFocus(null);
        this.ApplyThemeToBuiltInControls();
        return true;
    }

    public void HostResetDockLayout() {
        if (this.MainDock == null) { return; }
        if (this.MainDock.IsPaneMaximized) {
            this.MainDock.RestoreMaximizedPane();
        }
        this._xamlWorkflowDockActive = false;
        this._saved3DDockSpec = "";
        this._suppressCenterTabSync = true;
        string defaultSpec = "aero-dock-v2:S(H,220,G(L,assets,assets,outliner,xaml_objects,xaml_states),S(H,740,S(V,720,G(C,viewport,viewport,game_viewport,script,xaml,agraph),G(B,console,console,sequencer,xaml_storyboard,profiler,debugger,validator)),G(R,inspector,inspector,history,tilemap_palette)))";
        if (!this.MainDock.DeserializeLayout(defaultSpec)) {
            this.MainDock.ResetDefaultIdeLayout();
            this.MainDock.LeftSplitRatio = 0.22f;
            this.MainDock.RightSplitRatio = 0.74f;
            this.MainDock.BottomSplitRatio = 0.72f;
            this.MainDock.ActivatePane("assets");
            this.MainDock.ActivatePane("viewport");
            this.MainDock.ActivatePane("inspector");
            this.MainDock.ActivatePane("console");
        }
        this._suppressCenterTabSync = false;
        this._lastInteractedPaneId = "viewport";
        this.WireAllDockGroupEvents();
        this.RecoverDetachedFocus(null);
        this.ApplyThemeToBuiltInControls();
    }

    public bool HostApplyLayoutPreset(string presetName) {
        if (this.MainDock == null || presetName == null || presetName.Length == 0) { return false; }
        string p = presetName.Trim().ToLower();
        string spec = "";
        string active = "viewport";
        bool xamlPreset = false;
        if (p == "default") {
            spec = "aero-dock-v2:S(H,220,G(L,assets,assets,outliner,xaml_objects,xaml_states),S(H,740,S(V,720,G(C,viewport,viewport,game_viewport,script,xaml,agraph),G(B,console,console,sequencer,xaml_storyboard,profiler,debugger,validator)),G(R,inspector,inspector,history,tilemap_palette)))";
            active = "viewport";
        } else if (p == "2d") {
            spec = "aero-dock-v2:S(H,200,G(L,assets,assets,outliner,xaml_objects,xaml_states),S(H,750,S(V,620,G(C,viewport,viewport,game_viewport,script,xaml,agraph),G(B,console,sequencer,console,xaml_storyboard,profiler,debugger,validator)),G(R,tilemap_palette,tilemap_palette,inspector,history)))";
            active = "viewport";
        } else if (p == "animation") {
            spec = "aero-dock-v2:S(H,180,G(L,assets,assets,outliner,xaml_objects,xaml_states),S(H,760,S(V,550,G(C,viewport,viewport,game_viewport),G(B,sequencer,sequencer,agraph,console,xaml_storyboard,profiler,debugger,validator,script,xaml)),G(R,inspector,inspector,history,tilemap_palette)))";
            active = "sequencer";
        } else if (p == "scripting") {
            spec = "aero-dock-v2:S(H,200,G(L,assets,assets,outliner,xaml_objects,xaml_states),S(H,780,S(V,680,G(C,script,script,xaml,agraph,viewport,game_viewport),G(B,debugger,debugger,console,profiler,sequencer,xaml_storyboard,validator)),G(R,inspector,inspector,history,tilemap_palette)))";
            active = "script";
        } else if (p == "tall") {
            spec = "aero-dock-v2:S(H,600,G(C,viewport,viewport,game_viewport,script,xaml,agraph),S(H,520,S(V,480,G(L,assets,assets,outliner,xaml_objects,xaml_states),G(B,console,console,sequencer,xaml_storyboard,profiler,debugger,validator)),G(R,inspector,inspector,history,tilemap_palette)))";
            active = "viewport";
        } else if (p == "ui" || p == "xaml") {
            spec = "aero-dock-v2:S(H,220,S(V,480,G(L,xaml_objects,xaml_objects,outliner),G(LB,xaml_states,xaml_states,assets)),S(H,740,S(V,720,G(C,xaml,viewport,game_viewport,script,xaml,agraph),G(B,xaml_storyboard,console,sequencer,xaml_storyboard,profiler,debugger,validator)),G(R,inspector,inspector,history,tilemap_palette)))";
            active = "xaml";
            xamlPreset = true;
        } else {
            return false;
        }
        this._xamlWorkflowDockActive = xamlPreset;
        if (!xamlPreset) { this._saved3DDockSpec = ""; }
        this._suppressCenterTabSync = true;
        bool ok = this.MainDock.DeserializeLayout(spec);
        this._suppressCenterTabSync = false;
        if (ok) {
            this._lastInteractedPaneId = active;
            this.WireAllDockGroupEvents();
            this.RecoverDetachedFocus(null);
            this.ApplyThemeToBuiltInControls();
        }
        return ok;
    }

    public void HostSyncWorkflowDockContext(string mode) {
        if (this.MainDock == null || this.MainDock.IsPaneMaximized) { return; }
        string m = mode == null ? "" : mode.Trim().ToLower();
        if (m == "xaml") {
            if (!this._xamlWorkflowDockActive) {
                string prevActive = this._lastInteractedPaneId;
                this._saved3DDockSpec = this.MainDock.SerializeLayout();
                this._xamlWorkflowDockActive = true;
                string xamlSpec = "aero-dock-v2:S(H,220,S(V,480,G(L,xaml_objects,xaml_objects,outliner),G(LB,xaml_states,xaml_states,assets)),S(H,740,S(V,720,G(C,xaml,viewport,game_viewport,script,xaml,agraph),G(B,xaml_storyboard,console,sequencer,xaml_storyboard,profiler,debugger,validator)),G(R,inspector,inspector,history,tilemap_palette)))";
                this._suppressCenterTabSync = true;
                bool ok = this.MainDock.DeserializeLayout(xamlSpec);
                this._suppressCenterTabSync = false;
                if (ok) {
                    this._lastInteractedPaneId = (prevActive != null && prevActive.Length > 0) ? prevActive : "xaml";
                    this.WireAllDockGroupEvents();
                    this.RecoverDetachedFocus(null);
                    this.ApplyThemeToBuiltInControls();
                }
            }
            return;
        }
        if (m == "viewport" || m == "game_viewport" || m == "scene") {
            if (this._xamlWorkflowDockActive) {
                this._xamlWorkflowDockActive = false;
                string restoreSpec = this._saved3DDockSpec != null && this._saved3DDockSpec.Length > 0
                    ? this._saved3DDockSpec
                    : "aero-dock-v2:S(H,220,G(L,assets,assets,outliner,xaml_objects,xaml_states),S(H,740,S(V,720,G(C,viewport,viewport,game_viewport,script,xaml,agraph),G(B,console,console,sequencer,xaml_storyboard,profiler,debugger,validator)),G(R,inspector,inspector,history,tilemap_palette)))";
                this._saved3DDockSpec = "";
                string targetCenter = (m == "game_viewport") ? "game_viewport" : "viewport";
                this._suppressCenterTabSync = true;
                bool ok = this.MainDock.DeserializeLayout(restoreSpec);
                if (ok) {
                    this.MainDock.ActivatePane(targetCenter);
                }
                this._suppressCenterTabSync = false;
                if (ok) {
                    this._lastInteractedPaneId = targetCenter;
                    this.WireAllDockGroupEvents();
                    this.RecoverDetachedFocus(null);
                    this.ApplyThemeToBuiltInControls();
                }
            }
        }
    }

    public string HostGetActiveCenterPaneId() {
        return this.ActivePaneIdForZone(DockZone.Center);
    }

    public bool IsXamlStatusContextActive() {
        if (this._isPlayMode) { return false; }
        if (this._lastInteractedPaneId == "xaml" ||
            this._lastInteractedPaneId == "xaml_objects" ||
            this._lastInteractedPaneId == "xaml_states" ||
            this._lastInteractedPaneId == "xaml_storyboard") {
            return true;
        }
        return this.MainDock != null && this.ActivePaneIdForZone(DockZone.Center) == "xaml";
    }

    public string FormatXamlStatusSummaryText() {
        string doc = (this._xamlStatusDocName != null && this._xamlStatusDocName.Length > 0)
            ? this._xamlStatusDocName
            : "Active XAML";
        string selPart = "Sel: " + EditorMath.IntToStr(this._xamlStatusSelCount);
        if (this._xamlStatusSelCount > 0 && this._xamlStatusPrimarySel != null && this._xamlStatusPrimarySel.Length > 0) {
            selPart = selPart + " " + this._xamlStatusPrimarySel;
        }
        string recPart = this._xamlVsmRecording ? ("  |  ● REC [" + this._xamlActiveVsmState + "]") : "";
        return "XAML: " + doc + "  |  Elems: " + EditorMath.IntToStr(this._xamlStatusElemCount) + " (" + selPart + ")" + recPart;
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

    public void HostSetStatusAndMode(string statusMsg, string modeLabel, string viewportBadge) {
        this._last3DStatusMsg = statusMsg == null ? "" : statusMsg;
        if (this.IsXamlStatusContextActive()) {
            this.StatusText.Text = this.FormatXamlStatusSummaryText();
        } else {
            this.StatusText.Text = statusMsg;
        }
        if (this.ModeBadgeBorder != null) {
            this.BindThemeBorder(this.ModeBadgeBorder, this._isPlayMode ? "Theme.Success" : "Theme.Border");
        }
        if (this.ModeBadge != null) {
            if (modeLabel == "PLAYING (ISOLATED HEAP)") {
                this.ModeBadge.Text = this.LocText("ModePlaying", modeLabel);
                this.ModeBadge.SetResourceReference("Text", "ModePlaying");
            } else if (modeLabel == "PAUSED") {
                this.ModeBadge.Text = this.LocText("ModePaused", modeLabel);
                this.ModeBadge.SetResourceReference("Text", "ModePaused");
            } else if (modeLabel == "EDIT MODE") {
                this.ModeBadge.Text = this.LocText("ModeEdit", modeLabel);
                this.ModeBadge.SetResourceReference("Text", "ModeEdit");
            } else {
                this.ModeBadge.Text = modeLabel;
            }
            this.BindThemeForeground(this.ModeBadge, this._isPlayMode ? "Theme.Success" : "Theme.TextMuted");
        }
        this.SceneViewport.OverlayBadgeText = viewportBadge;
    }

    public void HostSetTearOffState(bool isTornOff) {
        this._tearOffCodeActive = isTornOff;
        this.BindThemeBackground(this.BtnTearOff, isTornOff ? "Theme.Warning" : "Theme.BgInput");
        string fgKey = isTornOff ? "Theme.TextOnAccent" : "Theme.TextSecondary";
        this.SetPureIconButtonContent(this.BtnTearOff, "tearoff", fgKey, 13.0f);
        this.BtnTearOff.SetResourceReference("ToolTip", isTornOff ? "TipRedock" : "TipTearOff");
    }

    public string GetToolbarToolTip(string controlName) {
        UIElement el = null;
        if (controlName == "BtnGizmoMove") { el = this.BtnGizmoMove; }
        else if (controlName == "BtnSave") { el = this.BtnSave; }
        else if (controlName == "LanguageSelector") { el = this.LanguageSelector; }
        else if (controlName == "BtnTearOff") { el = this.BtnTearOff; }
        if (el == null) { return ""; }
        return DependencyObject.UnboxString(el.ToolTipBox, "");
    }

    public void HostActivateDockPane(string paneId) {
        if (paneId != null && paneId.Length > 0) {
            this._lastInteractedPaneId = paneId;
        }
        this.MainDock.ActivatePane(paneId);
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
        UIElement.SetGridRowSpan(this._dndOverlayCanvas, 4);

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
                this._dndStatusText.Text = "Drop onto " + (this._dndLastTargetPane.Length > 0 ? this._dndLastTargetPane : "target");
                this.BindThemeForeground(this._dndStatusText, "Theme.AccentHover");
            } else {
                this._dndStatusText.Text = this._dndFeedbackReason.Length > 0 ? this._dndFeedbackReason : "Invalid drop target";
                this.BindThemeForeground(this._dndStatusText, "Theme.Danger");
            }
        }
    }

    private bool CheckLocalDropAllowed(string targetKind, int targetEntId, string targetPath) {
        if (this._dndKind == "entity") {
            if (targetKind == "OutlinerRoot") { return true; }
            if (targetKind == "OutlinerEntity") { return targetEntId != 0 && targetEntId != this._dndEntityId; }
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

    private void EvaluateDragTargetAt(float screenX, float screenY, bool forceSend) {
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
        if (tk == "Unknown" && this._outlinerItemHeaders != null) {
            for (int i = 0; i < this._outlinerItemHeaders.Length; i += 1) {
                UIElement hdr = this._outlinerItemHeaders[i];
                if (this.IsPointInElement(hdr, screenX, screenY)) {
                    tk = "OutlinerEntity";
                    tp = "outliner";
                    te = this._outlinerItemIds[i];
                    highlightEl = hdr;
                    break;
                }
            }
            if (tk == "Unknown" && this.IsPointInElement(this.OutlinerTree, screenX, screenY)) {
                tk = "OutlinerRoot";
                tp = "outliner";
                highlightEl = this.OutlinerTree;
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
            this._dndLastLocalX = lx;
            this._dndLastLocalY = ly;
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

        bool localAllowed = this.CheckLocalDropAllowed(tk, te, tpath);
        this.PositionHighlightForElement(highlightEl, localAllowed);
        if (this._dndStatusText != null) {
            this._dndStatusText.Text = localAllowed ? ("Drop -> " + tp) : "Cannot drop here";
            this._dndStatusText.Foreground = this.ThemeBrush(localAllowed ? "Theme.AccentHover" : "Theme.Danger");
        }
        if (this._dndGhost != null) {
            this._dndGhost.BorderBrush = this.ThemeBrush(localAllowed ? "Theme.BorderStrong" : "Theme.Danger");
        }

        bool changed = forceSend || tk != this._dndLastTargetKind || tp != this._dndLastTargetPane ||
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

            if (this._dndKind != "xaml_dom_node") {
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
        this.EvaluateDragTargetAt(e.X, e.Y, false);
    }

    public void OnShellDragMouseLeftUp(MouseButtonEventArgs e) {
        int pendingId = this._pendingOutlinerClickId;
        bool pendingCtrl = this._pendingOutlinerClickCtrl;
        int pendingXamlId = this._pendingXamlDomClickId;
        bool pendingXamlCtrl = this._pendingXamlDomClickCtrl;
        bool pendingXamlShift = this._pendingXamlDomClickShift;
        string pendingAsset = this._pendingAssetClickPath;
        this._pendingOutlinerClickId = 0;
        this._pendingOutlinerClickCtrl = false;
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
                if (ctrl) { this.ToggleSelectEntityFromOutliner(pendingId); }
                else { this.SelectEntityFromOutliner(pendingId); }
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
                if (ctrl) { this.ToggleSelectEntityFromOutliner(pendingId); }
                else { this.SelectEntityFromOutliner(pendingId); }
            } else if (pendingAsset != null && pendingAsset.Length > 0) {
                this.HostSelectAssetPath(pendingAsset);
                this.DispatchCommand("select_asset", this.EncodePayloadPair("assetPath", pendingAsset));
            }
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
        this.ClearDragVisuals();
        this.ReleaseMouseCapture();
        this.DispatchCommand("dnd_commit", commitEnc);
        if (e != null) { e.Handled = true; }
    }
}
