module AeroStudio.Shell;

import Aero.UI;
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

public partial class StudioShell : Window {
    public StudioShellViewModel _vm;
    public StudioShellViewModel VM { get { return this._vm; } }

    // Viewports & overlays
    public ViewportSurface SceneViewport;
    public ViewportSurface GameViewport;
    public Border GameHudOverlayHost;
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
    public Border TilemapToolStrip;
    private Button _btnTmOff;
    private Button _btnTmBrush;
    private Button _btnTmEraser;
    private Button _btnTmRect;
    private Button _btnTmFlood;
    private Button _btnTmTile1;
    private Button _btnTmTile2;
    private int _shadingMode = 0;
    private bool _oriCubeVisible = true;
    private float _oriR0 = 1.0f; private float _oriR1 = 0.0f; private float _oriR2 = 0.0f;
    private float _oriU0 = 0.0f; private float _oriU1 = 1.0f; private float _oriU2 = 0.0f;
    private float _oriF0 = 0.0f; private float _oriF1 = 0.0f; private float _oriF2 = 1.0f;

    // Code & XAML Editors
    public CodeEditorView CodeWorkbench;
    public StackPanel CodeTabStrip;
    public TextBlock CodeHoverStatusText;
    public Grid XamlSplitPane;
    public Border XamlLiveCanvasHost;
    public CustomDrawElement XamlAdornerCanvas;
    public CodeEditorView XamlCodeWorkbench;
    private Button _btnXamlAddButton;
    private Button _btnXamlAddTextBlock;
    private Button _btnXamlAddStackPanel;
    private Button _btnXamlAddSlider;
    private Button _btnXamlAddCheckBox;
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

    // Outliner & Phase 6.1 TreeView + ContextMenu + Phase 8.1 Visual Graph Editor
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
    private bool[] _outlinerActive;
    private bool[] _outlinerSelected;
    private bool[] _outlinerIsPrefab;
    public Dictionary<int, bool> _outlinerCollapsed;
    public string _outlinerFilterText = "";

    // Assets & Phase 6.4 / 7.2 / 9.2 Content Drawer 2.0 + Git VCS Badges
    public StackPanel AssetListPanel;
    public TextBox AssetSearchBox;
    public TextBlock PrefabIsolationBanner;
    public TextBlock AssetImpactBanner;
    private string[] _assetPaths;
    private string[] _assetKinds;
    private bool[] _assetIsPrefab;
    private string[] _assetVcsBadges;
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
    private Button _btnNewScript;
    private Button _btnNewScene;
    private Button _btnNewMaterial;
    private Button _btnNewSequencer;

    // Structured Console (Phase 5.4)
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

    // Quick Open & Command Palette (Phase 6.4)
    public Popup QuickOpenPopup;
    public TextBlock QuickOpenHeaderText;
    public TextBox QuickOpenSearchBox;
    public StackPanel QuickOpenResultsList;
    private bool _quickOpenCommandOnly = false;
    private string[] _qoMatchKinds;
    private string[] _qoMatchPayloads;
    private int[] _qoMatchEntityIds;

    // Profiler (Phase 9.1 Stacked Chart + RSBS Snapshot Diff) & Sequencer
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

    // Phase 8.3 Integrated Script Debugger Pane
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

    // Phase 9.2 Project Hub & Project Settings Modal Popups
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

    // Phase 9.3 Self-Hosted Editor Plugins (Tools -> Plugins)
    public MenuItem ToolsMenu;
    public MenuItem PluginsMenu;
    private string[] _pluginMenuPaths;
    private string[] _pluginMenuShortcuts;

    private CodeDiagnosticItem[] _cachedDiags;
    private InspectorPropertyItem[] _stagingInspector;
    private bool _viewportRightDown = false;
    public bool _isPlayMode = false;
    private bool _localGizmoSpace = false;
    public bool _suppressSliderEvents = false;

    // Top Menu items
    private MenuItem _miFile;
    private MenuItem _miEdit;
    private MenuItem _miEntity;
    private MenuItem _miView;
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

    // C++ <-> Aero.UI Host Command Mailbox
    public int CommandSeq = 0;
    public string PendingCommand = "";
    public string PendingPropPath = "";
    public float PendingFloatVal = 0.0f;
    public bool PendingBoolVal = false;
    public string PendingValueKind = "float";
    public int PendingEditPhase = 1;
    public string PendingTextPayload = "";
    public string PendingXamlPayload = "";
    public string PendingAssetPath = "";
    public string PendingComponentName = "";
    public string PendingSignalName = "";
    public string PendingInputAction = "";
    public int PendingInputKeyCode = 0;
    public int PendingCodeLine = 0;
    public int PendingCodeCol = 0;
    public int PendingEntityId = 0;
    public int PendingParentEntityId = 0;
    public int PendingRewindIndex = 0;
    public float PendingSequencerTime = 0.0f;
    public int PendingBreakpointLine = 0;
    public string PendingBreakpointLines = "";
    public string PendingWatchExpr = "";
    public int PendingDapPort = 4711;
    public string PendingProjectName = "";
    public string PendingProjectDir = "";
    public string PendingStartupScene = "";
    public bool PendingUseOfpa = false;
    public int PendingPhysicsLayerIndex = -1;
    public string PendingPhysicsLayerName = "";
    public string PendingNewInputAction = "";
    public string PendingNewInputKeys = "";
    public string PendingGraphNodeKind = "";
    public string PendingGraphNodeId = "";
    public string PendingGraphFromNode = "";
    public string PendingGraphToNode = "";
    public string PendingGraphFromPin = "";
    public string PendingGraphToPin = "";
    public string PendingGraphLinkLabel = "";
    public float PendingXamlClickX = 0.0f;
    public float PendingXamlClickY = 0.0f;
    public float PendingXamlResizeDx = 0.0f;
    public float PendingXamlResizeDy = 0.0f;
    public int PendingXamlHandleIndex = 7;
    public string ActiveLanguageCode = "en";
    public float LastViewportClickX = 0.0f;
    public float LastViewportClickY = 0.0f;
    public float ViewportPointerX = 0.0f;
    public float ViewportPointerY = 0.0f;
    public int ViewportButton = 0;
    public int ViewportModifiers = 0;
    public float ViewportWheelDelta = 0.0f;
    public int SelectedEntityId = 0;

    public StudioShell() {
        this._assetFilterText = "";
        this._assetCategoryFilter = "All";
        this._outlinerFilterText = "";
        this._consoleSearchText = "";
        this.PendingCommand = "";
        this.PendingPropPath = "";
        this.PendingValueKind = "float";
        this.PendingTextPayload = "";
        this.PendingXamlPayload = "";
        this.PendingAssetPath = "";
        this.PendingComponentName = "";
        this.PendingSignalName = "";
        this.PendingInputAction = "";
        this.PendingBreakpointLines = "";
        this.PendingWatchExpr = "";
        this.PendingProjectName = "";
        this.PendingProjectDir = "";
        this.PendingStartupScene = "";
        this.PendingPhysicsLayerName = "";
        this.PendingNewInputAction = "";
        this.PendingNewInputKeys = "";
        this.PendingGraphNodeKind = "";
        this.PendingGraphNodeId = "";
        this.PendingGraphFromNode = "";
        this.PendingGraphToNode = "";
        this.PendingGraphFromPin = "";
        this.PendingGraphToPin = "";
        this.PendingGraphLinkLabel = "";
        this.GraphDomainName = "FSM";
        this._xamlAdornerTag = "";
        this._seqTrackLabel = "No Track";
        this.ActiveLanguageCode = "en";

        ToolTipService.EnsureInstalled();
        this._vm = new StudioShellViewModel();
        this.DataContext = this._vm;
        this.InitializeComponent();
        BindingEngine.Flush();

        var self = this;
        this._cachedDiags = new CodeDiagnosticItem[0];
        this._stagingInspector = new InspectorPropertyItem[0];
        this._stagingCompletions = new string[0];
        this._scriptTabPaths = new string[0];
        this._scriptTabTitles = new string[0];
        this._scriptTabActive = new bool[0];
        this._assetPaths = new string[0];
        this._assetKinds = new string[0];
        this._assetIsPrefab = new bool[0];
        this._assetVcsBadges = new string[0];
        this._outlinerIds = new int[0];
        this._outlinerParentIds = new int[0];
        this._outlinerNames = new string[0];
        this._outlinerActive = new bool[0];
        this._outlinerSelected = new bool[0];
        this._outlinerIsPrefab = new bool[0];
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

        // 0. Build Top Menu Bar
        this.BuildTopMenuBar();

        // 1. Scene Viewport + Quick Overlay Bar + 3D Orientation Cube Overlay + Camera PiP Indicator
        this.SceneViewport = new ViewportSurface();
        this.SceneViewport.TextureUri = "viewport://scene_main";
        this.SceneViewport.OverlayBadgeText = "3D Perspective | Lit | Edit Mode";
        this.SceneViewport.GizmoRenderCallback = (DrawingContext dc) => {
            self.RenderOrientationCubeOverlay(dc);
        };
        this.SceneViewport.ViewportPointerDown += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerDown(e);
        };
        this.SceneViewport.ViewportPointerMove += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerMove(e);
        };
        this.SceneViewport.ViewportPointerUp += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerUp(e);
        };
        this.SceneViewport.ViewportWheel += (object s, ViewportInputEventArgs e) => {
            self.OnViewportWheel(e);
        };
        this.SceneViewport.KeyDown += (object s, KeyEventArgs e) => {
            self.OnViewportKeyDown(e);
        };

        var sceneVpHost = new Grid();
        sceneVpHost.AddChild(this.SceneViewport);

        var vpOverlayBorder = new Border();
        vpOverlayBorder.Background = new SolidColorBrush("#CC0F172A");
        vpOverlayBorder.BorderBrush = new SolidColorBrush("#FF334155");
        vpOverlayBorder.BorderThickness = new Thickness(1.0f);
        vpOverlayBorder.CornerRadius = new CornerRadius(5.0f);
        vpOverlayBorder.Padding = new Thickness(5.0f, 3.0f, 5.0f, 3.0f);
        vpOverlayBorder.Margin = new Thickness(8.0f);
        vpOverlayBorder.HorizontalAlignment = HorizontalAlignment.Left;
        vpOverlayBorder.VerticalAlignment = VerticalAlignment.Bottom;
        var vpOverlayStack = new StackPanel();
        vpOverlayStack.Orientation = Orientation.Horizontal;
        vpOverlayStack.Spacing = 4.0f;
        this._btnVpShading = this.MakeTinyButton("Lit", "Cycle Viewport Shading Mode (Lit/Unlit/Wire/Normals/ID)", "#FF1D4ED8", "#FFFFFFFF", "shading_cycle");
        this._btnVpGrid = this.MakeTinyButton("Grid", "Toggle Scene Viewport World Grid", "#FF2563EB", "#FFFFFFFF", "toggle_grid");
        this._btnVpColliders2D = this.MakeTinyButton("2D Colliders", "Toggle 2D Collider Gizmo Overlays", "#FF1E293B", "#FFE2E8F0", "toggle_2d_colliders");
        this._btnVpCollidersAll = this.MakeTinyButton("Colliders", "Toggle 2D & 3D Collider Wireframes", "#FF1E293B", "#FFE2E8F0", "toggle_collider_gizmos");
        this._btnVpCamGizmos = this.MakeTinyButton("Cams", "Toggle Camera Frustum Gizmos", "#FF1E293B", "#FFE2E8F0", "toggle_camera_gizmos");
        this._btnVpLightGizmos = this.MakeTinyButton("Lights", "Toggle Light Gizmos", "#FF1E293B", "#FFE2E8F0", "toggle_light_gizmos");
        this._btnVpSpace = this.MakeTinyButton("World", "Toggle World / Local Transform Gizmo Space (X)", "#FF1E293B", "#FFE2E8F0", "toggle_gizmo_space");
        vpOverlayStack.AddChild(this._btnVpShading);
        vpOverlayStack.AddChild(this._btnVpGrid);
        vpOverlayStack.AddChild(this._btnVpColliders2D);
        vpOverlayStack.AddChild(this._btnVpCollidersAll);
        vpOverlayStack.AddChild(this._btnVpCamGizmos);
        vpOverlayStack.AddChild(this._btnVpLightGizmos);
        vpOverlayStack.AddChild(this._btnVpSpace);
        vpOverlayBorder.Child = vpOverlayStack;
        sceneVpHost.AddChild(vpOverlayBorder);

        // Phase 7.3 Compact 2D Tilemap Tool Strip Overlay
        this.TilemapToolStrip = new Border();
        this.TilemapToolStrip.Background = new SolidColorBrush("#CC0F172A");
        this.TilemapToolStrip.BorderBrush = new SolidColorBrush("#FF334155");
        this.TilemapToolStrip.BorderThickness = new Thickness(1.0f);
        this.TilemapToolStrip.CornerRadius = new CornerRadius(5.0f);
        this.TilemapToolStrip.Padding = new Thickness(5.0f, 3.0f, 5.0f, 3.0f);
        this.TilemapToolStrip.Margin = new Thickness(8.0f, 32.0f, 8.0f, 8.0f);
        this.TilemapToolStrip.HorizontalAlignment = HorizontalAlignment.Left;
        this.TilemapToolStrip.VerticalAlignment = VerticalAlignment.Top;
        this.TilemapToolStrip.Visibility = Visibility.Collapsed;
        var tmStack = new StackPanel();
        tmStack.Orientation = Orientation.Horizontal;
        tmStack.Spacing = 3.0f;
        this._btnTmOff = this.MakeTinyButton("Off", "Disable 2D Tilemap Paint Tool", "#FF334155", "#FFFFFFFF", "tilemap_mode_off");
        this._btnTmBrush = this.MakeTinyButton("Brush", "2D Tilemap Brush Paint Mode", "#FF1E293B", "#FFE2E8F0", "tilemap_mode_brush");
        this._btnTmEraser = this.MakeTinyButton("Eraser", "2D Tilemap Eraser Mode", "#FF1E293B", "#FFE2E8F0", "tilemap_mode_eraser");
        this._btnTmRect = this.MakeTinyButton("Rect", "2D Tilemap Rectangle Fill Mode", "#FF1E293B", "#FFE2E8F0", "tilemap_mode_rect");
        this._btnTmFlood = this.MakeTinyButton("Flood", "2D Tilemap Flood Fill Mode", "#FF1E293B", "#FFE2E8F0", "tilemap_mode_flood");
        this._btnTmTile1 = this.MakeTinyButton("T1", "Select Tile ID 1", "#FF0F766E", "#FFFFFFFF", "tilemap_tile_1");
        this._btnTmTile2 = this.MakeTinyButton("T2", "Select Tile ID 2", "#FF1E293B", "#FFE2E8F0", "tilemap_tile_2");
        tmStack.AddChild(this._btnTmOff);
        tmStack.AddChild(this._btnTmBrush);
        tmStack.AddChild(this._btnTmEraser);
        tmStack.AddChild(this._btnTmRect);
        tmStack.AddChild(this._btnTmFlood);
        tmStack.AddChild(this._btnTmTile1);
        tmStack.AddChild(this._btnTmTile2);
        this.TilemapToolStrip.Child = tmStack;
        sceneVpHost.AddChild(this.TilemapToolStrip);

        this.CameraPipOverlay = new Border();
        this.CameraPipOverlay.Background = new SolidColorBrush("#EE0B1120");
        this.CameraPipOverlay.BorderBrush = new SolidColorBrush("#FF38BDF8");
        this.CameraPipOverlay.BorderThickness = new Thickness(1.0f);
        this.CameraPipOverlay.CornerRadius = new CornerRadius(5.0f);
        this.CameraPipOverlay.Padding = new Thickness(4.0f);
        this.CameraPipOverlay.Margin = new Thickness(8.0f);
        this.CameraPipOverlay.Width = 184.0f;
        this.CameraPipOverlay.HorizontalAlignment = HorizontalAlignment.Right;
        this.CameraPipOverlay.VerticalAlignment = VerticalAlignment.Bottom;
        this.CameraPipOverlay.IsHitTestVisible = false;
        this.CameraPipOverlay.Visibility = Visibility.Collapsed;
        var pipStack = new StackPanel();
        pipStack.Orientation = Orientation.Vertical;
        pipStack.Spacing = 3.0f;
        this.CameraPipTitleText = new TextBlock("Camera Preview");
        this.CameraPipTitleText.FontSize = 10.5f;
        this.CameraPipTitleText.FontWeight = "Bold";
        this.CameraPipTitleText.Foreground = new SolidColorBrush("#FF38BDF8");
        this.CameraPipImage = new Image();
        this.CameraPipImage.Source = "viewport://game_main";
        this.CameraPipImage.Stretch = Stretch.Fill;
        this.CameraPipImage.Width = 174.0f;
        this.CameraPipImage.Height = 98.0f;
        pipStack.AddChild(this.CameraPipTitleText);
        pipStack.AddChild(this.CameraPipImage);
        this.CameraPipOverlay.Child = pipStack;
        sceneVpHost.AddChild(this.CameraPipOverlay);

        // 2. Game Viewport + Live PIE XAML HUD Overlay (Phase 6.3)
        this.GameViewport = new ViewportSurface();
        this.GameViewport.TextureUri = "viewport://game_main";
        this.GameViewport.OverlayBadgeText = "Game Camera | Edit Preview";
        this.GameViewport.KeyDown += (object s, KeyEventArgs e) => {
            self.OnGameViewportKey(e, true);
        };
        this.GameViewport.KeyUp += (object s, KeyEventArgs e) => {
            self.OnGameViewportKey(e, false);
        };
        var gameVpHost = new Grid();
        gameVpHost.AddChild(this.GameViewport);

        this.GameHudOverlayHost = new Border();
        this.GameHudOverlayHost.HorizontalAlignment = HorizontalAlignment.Left;
        this.GameHudOverlayHost.VerticalAlignment = VerticalAlignment.Top;
        this.GameHudOverlayHost.Margin = new Thickness(12.0f);
        this.GameHudOverlayHost.IsHitTestVisible = false;
        this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
        gameVpHost.AddChild(this.GameHudOverlayHost);

        // 3. Code Editor Workbench + Multi-Tab Strip + LSP IntelliSense & Hover Bar (Phase 5.4)
        var codePaneHost = new Grid();
        codePaneHost.SetRowDefinitions("28,*,22");

        var codeHeaderGrid = new Grid();
        codeHeaderGrid.SetColumnDefinitions("*,Auto");
        codeHeaderGrid.Background = new SolidColorBrush("#FF0F172A");
        UIElement.SetGridRow(codeHeaderGrid, 0);

        this.CodeTabStrip = new StackPanel();
        this.CodeTabStrip.Orientation = Orientation.Horizontal;
        this.CodeTabStrip.Spacing = 4.0f;
        this.CodeTabStrip.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        UIElement.SetGridColumn(this.CodeTabStrip, 0);

        var codeActBar = new StackPanel();
        codeActBar.Orientation = Orientation.Horizontal;
        codeActBar.Spacing = 4.0f;
        codeActBar.Margin = new Thickness(4.0f, 2.0f, 6.0f, 2.0f);
        UIElement.SetGridColumn(codeActBar, 1);

        this._btnCodeComplete = this.MakeTinyButton("Complete", "Trigger IntelliSense Completion (Ctrl+Space)", "#FF1E293B", "#FFE2E8F0", "");
        this._btnCodeComplete.Click += (object s, RoutedEventArgs e) => { self.RequestCodeComplete(); };
        this._btnCodeFormat = this.MakeTinyButton("Format", "Format Active Script (Shift+Alt+F)", "#FF1E293B", "#FFE2E8F0", "");
        this._btnCodeFormat.Click += (object s, RoutedEventArgs e) => { self.RequestCodeFormat(); };
        this._btnCodeSave = this.MakeTinyButton("Save", "Save Active Script & Hot-Reload (Ctrl+S)", "#FF0F766E", "#FFFFFFFF", "");
        this._btnCodeSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveScript(); };
        codeActBar.AddChild(this._btnCodeComplete);
        codeActBar.AddChild(this._btnCodeFormat);
        codeActBar.AddChild(this._btnCodeSave);

        codeHeaderGrid.AddChild(this.CodeTabStrip);
        codeHeaderGrid.AddChild(codeActBar);

        this.CodeWorkbench = new CodeEditorView();
        this.CodeWorkbench.Language = "rs";
        UIElement.SetGridRow(this.CodeWorkbench, 1);
        this.CodeWorkbench.SaveRequested += (object s, EventArgs e) => {
            self.RequestSaveScript();
        };
        this.CodeWorkbench.PreviewKeyDown += (object s, KeyEventArgs e) => {
            self.OnCodeWorkbenchKeyDown(e);
        };
        this.CodeWorkbench.CaretMoved += (object s, EventArgs e) => {
            self.UpdateCodeCaretStatus();
        };
        this.CodeWorkbench.BreakpointsChanged += (object s, EventArgs e) => {
            if (!self._suppressBreakpointEvents) {
                self.OnCodeBreakpointsChanged();
            }
        };
        this.CodeWorkbench.MouseMove += (object s, MouseEventArgs e) => {
            self.OnCodeWorkbenchMouseMove(e);
        };

        var codeStatusBorder = new Border();
        codeStatusBorder.Background = new SolidColorBrush("#FF0B1120");
        codeStatusBorder.BorderBrush = new SolidColorBrush("#FF1E293B");
        codeStatusBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        codeStatusBorder.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(codeStatusBorder, 2);
        this.CodeHoverStatusText = new TextBlock("Ln 1, Col 1 | LSP Ready (Ctrl+Space: Complete, Shift+Alt+F: Format)");
        this.CodeHoverStatusText.FontSize = 11.0f;
        this.CodeHoverStatusText.Foreground = new SolidColorBrush("#FF94A3B8");
        this.CodeHoverStatusText.VerticalAlignment = VerticalAlignment.Center;
        codeStatusBorder.Child = this.CodeHoverStatusText;

        codePaneHost.AddChild(codeHeaderGrid);
        codePaneHost.AddChild(this.CodeWorkbench);
        codePaneHost.AddChild(codeStatusBorder);

        // 4. Split-Screen Live XAML Designer 2.0 (Phase 8.4 Palette + Selection Adorner + Hit-Test)
        this.XamlCodeWorkbench = new CodeEditorView();
        this.XamlCodeWorkbench.Language = "xaml";
        this.XamlCodeWorkbench.SaveRequested += (object s, EventArgs e) => {
            self.RequestSaveXaml();
        };
        this.XamlCodeWorkbench.CaretMoved += (object s, EventArgs e) => {
            if (!self._suppressXamlCaretEvents && self.XamlCodeWorkbench != null) {
                self.PendingCodeLine = self.XamlCodeWorkbench.CaretLine;
                self.PendingCodeCol = self.XamlCodeWorkbench.CaretColumn;
                self.EnqueueCommand("xaml_code_cursor_sync");
            }
        };

        this.XamlSplitPane = new Grid();
        this.XamlSplitPane.SetColumnDefinitions("*,*");
        this.XamlSplitPane.ColumnSpacing = 6.0f;

        var xamlLeftPanel = new Grid();
        xamlLeftPanel.SetRowDefinitions("30,*");
        UIElement.SetGridColumn(xamlLeftPanel, 0);

        var xamlPaletteBar = new StackPanel();
        xamlPaletteBar.Orientation = Orientation.Horizontal;
        xamlPaletteBar.Spacing = 4.0f;
        xamlPaletteBar.Margin = new Thickness(4.0f, 3.0f, 4.0f, 3.0f);
        UIElement.SetGridRow(xamlPaletteBar, 0);

        this._btnXamlAddButton = this.MakeTinyButton("+Button", "Insert Button Control into Active XAML", "#FF1E293B", "#FFE2E8F0", "xaml_insert_button");
        this._btnXamlAddTextBlock = this.MakeTinyButton("+TextBlock", "Insert TextBlock Control into Active XAML", "#FF1E293B", "#FFE2E8F0", "xaml_insert_textblock");
        this._btnXamlAddStackPanel = this.MakeTinyButton("+StackPanel", "Insert StackPanel Container into Active XAML", "#FF1E293B", "#FFE2E8F0", "xaml_insert_stackpanel");
        this._btnXamlAddSlider = this.MakeTinyButton("+Slider", "Insert Slider Control into Active XAML", "#FF1E293B", "#FFE2E8F0", "xaml_insert_slider");
        this._btnXamlAddCheckBox = this.MakeTinyButton("+CheckBox", "Insert CheckBox Control into Active XAML", "#FF1E293B", "#FFE2E8F0", "xaml_insert_checkbox");
        this._btnXamlSave = this.MakeTinyButton("Save XAML", "Save Active XAML Document to Disk", "#FF0F766E", "#FFFFFFFF", "");
        this._btnXamlSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveXaml(); };
        xamlPaletteBar.AddChild(this._btnXamlAddButton);
        xamlPaletteBar.AddChild(this._btnXamlAddTextBlock);
        xamlPaletteBar.AddChild(this._btnXamlAddStackPanel);
        xamlPaletteBar.AddChild(this._btnXamlAddSlider);
        xamlPaletteBar.AddChild(this._btnXamlAddCheckBox);
        xamlPaletteBar.AddChild(this._btnXamlSave);

        var xamlCanvasFrame = new Border();
        xamlCanvasFrame.Background = new SolidColorBrush("#FF0F172A");
        xamlCanvasFrame.BorderBrush = new SolidColorBrush("#FF334155");
        xamlCanvasFrame.BorderThickness = new Thickness(1.0f);
        xamlCanvasFrame.Padding = new Thickness(10.0f);
        UIElement.SetGridRow(xamlCanvasFrame, 1);

        var xamlCanvasLayer = new Grid();
        this.XamlLiveCanvasHost = new Border();
        this.XamlLiveCanvasHost.Background = new SolidColorBrush("#00000000");
        this.XamlLiveCanvasHost.BorderThickness = new Thickness(0.0f);
        this.XamlLiveCanvasHost.Padding = new Thickness(0.0f);
        this.XamlAdornerCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderXamlSelectionAdorner(dc);
        });
        this.XamlAdornerCanvas.HorizontalAlignment = HorizontalAlignment.Stretch;
        this.XamlAdornerCanvas.VerticalAlignment = VerticalAlignment.Stretch;
        this.XamlAdornerCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            Point pt = e.GetPosition(self.XamlAdornerCanvas);
            self.PendingXamlClickX = pt.X;
            self.PendingXamlClickY = pt.Y;
            self.EnqueueCommand("xaml_canvas_click");
            e.Handled = true;
        };
        xamlCanvasLayer.AddChild(this.XamlLiveCanvasHost);
        xamlCanvasLayer.AddChild(this.XamlAdornerCanvas);
        xamlCanvasFrame.Child = xamlCanvasLayer;

        xamlLeftPanel.AddChild(xamlPaletteBar);
        xamlLeftPanel.AddChild(xamlCanvasFrame);

        UIElement.SetGridColumn(this.XamlCodeWorkbench, 1);
        this.XamlSplitPane.AddChild(xamlLeftPanel);
        this.XamlSplitPane.AddChild(this.XamlCodeWorkbench);

        // 5. Inspector Pane (Prefab Overrides Bar + Add Component / Attach Script + PropertyGrid + Enum/Signals Extras)
        var inspectorHost = new Grid();
        inspectorHost.SetRowDefinitions("Auto,Auto,*,Auto");

        this.PrefabActionBar = new Border();
        this.PrefabActionBar.Background = new SolidColorBrush("#FF1E1B4B");
        this.PrefabActionBar.BorderBrush = new SolidColorBrush("#FF4F46E5");
        this.PrefabActionBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.PrefabActionBar.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        this.PrefabActionBar.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this.PrefabActionBar, 0);
        var pfStack = new StackPanel();
        pfStack.Orientation = Orientation.Vertical;
        pfStack.Spacing = 4.0f;
        this.PrefabInfoText = new TextBlock("Prefab Instance (0 overrides)");
        this.PrefabInfoText.FontSize = 11.0f;
        this.PrefabInfoText.FontWeight = "Bold";
        this.PrefabInfoText.Foreground = new SolidColorBrush("#FFC7D2FE");
        var pfBtns = new StackPanel();
        pfBtns.Orientation = Orientation.Horizontal;
        pfBtns.Spacing = 4.0f;
        this._btnPrefabApply = this.MakeTinyButton("Apply All", "Apply All Prefab Instance Overrides Back to Source Prefab", "#FF0F766E", "#FFFFFFFF", "prefab_apply_all");
        this._btnPrefabRevert = this.MakeTinyButton("Revert All", "Revert All Overrides on This Prefab Instance", "#FF7F1D1D", "#FFFEE2E2", "prefab_revert_all");
        this._btnPrefabOpen = this.MakeTinyButton("Open Prefab", "Open Source Prefab in Isolation Stage", "#FF4338CA", "#FFFFFFFF", "prefab_open_isolated");
        pfBtns.AddChild(this._btnPrefabApply);
        pfBtns.AddChild(this._btnPrefabRevert);
        pfBtns.AddChild(this._btnPrefabOpen);
        pfStack.AddChild(this.PrefabInfoText);
        pfStack.AddChild(pfBtns);
        this.PrefabActionBar.Child = pfStack;

        var inspActionBorder = new Border();
        inspActionBorder.Background = new SolidColorBrush("#FF0F172A");
        inspActionBorder.BorderBrush = new SolidColorBrush("#FF1E293B");
        inspActionBorder.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        inspActionBorder.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridRow(inspActionBorder, 1);
        var inspActBar = new StackPanel();
        inspActBar.Orientation = Orientation.Horizontal;
        inspActBar.Spacing = 6.0f;
        this._btnAddComponent = this.MakeMiniButton("+ Component", "Add or Remove Built-In Engine Components", "#FF1D4ED8", "#FFFFFFFF", "");
        this._btnAttachScript = this.MakeMiniButton("+ Script", "Attach or Detach RealScript Components", "#FF0F766E", "#FFFFFFFF", "");
        inspActBar.AddChild(this._btnAddComponent);
        inspActBar.AddChild(this._btnAttachScript);
        inspActionBorder.Child = inspActBar;

        // Add Component Popup (scrollable for all 15 SceneDocument built-in components)
        this.AddComponentPopup = new Popup();
        this.AddComponentPopup.PlacementTarget = this._btnAddComponent;
        this.AddComponentPopup.Placement = "Bottom";
        this.AddComponentPopup.StaysOpen = false;
        var addCompCard = new Border();
        addCompCard.Background = new SolidColorBrush("#FF111827");
        addCompCard.BorderBrush = new SolidColorBrush("#FF38BDF8");
        addCompCard.BorderThickness = new Thickness(1.0f);
        addCompCard.CornerRadius = new CornerRadius(6.0f);
        addCompCard.Padding = new Thickness(6.0f);
        addCompCard.MinWidth = 230.0f;
        addCompCard.MaxHeight = 320.0f;
        var addCompScroll = new ScrollViewer();
        addCompScroll.MaxHeight = 304.0f;
        this.AddComponentList = new StackPanel();
        this.AddComponentList.Orientation = Orientation.Vertical;
        this.AddComponentList.Spacing = 4.0f;
        addCompScroll.Content = this.AddComponentList;
        addCompCard.Child = addCompScroll;
        this.AddComponentPopup.Child = addCompCard;

        this._btnAddComponent.Click += (object s, RoutedEventArgs e) => {
            self.RebuildAddComponentPopup();
            self.AddComponentPopup.IsOpen = !self.AddComponentPopup.IsOpen;
        };

        // Attach Script Popup
        this.AttachScriptPopup = new Popup();
        this.AttachScriptPopup.PlacementTarget = this._btnAttachScript;
        this.AttachScriptPopup.Placement = "Bottom";
        this.AttachScriptPopup.StaysOpen = false;
        var attachScrCard = new Border();
        attachScrCard.Background = new SolidColorBrush("#FF111827");
        attachScrCard.BorderBrush = new SolidColorBrush("#FF10B981");
        attachScrCard.BorderThickness = new Thickness(1.0f);
        attachScrCard.CornerRadius = new CornerRadius(6.0f);
        attachScrCard.Padding = new Thickness(6.0f);
        attachScrCard.MinWidth = 240.0f;
        this.AttachScriptList = new StackPanel();
        this.AttachScriptList.Orientation = Orientation.Vertical;
        this.AttachScriptList.Spacing = 4.0f;
        attachScrCard.Child = this.AttachScriptList;
        this.AttachScriptPopup.Child = attachScrCard;

        this._btnAttachScript.Click += (object s, RoutedEventArgs e) => {
            self.RebuildAttachScriptPopup();
            self.AttachScriptPopup.IsOpen = !self.AttachScriptPopup.IsOpen;
        };

        this.EntityInspector = new PropertyGrid();
        UIElement.SetGridRow(this.EntityInspector, 2);
        this.EntityInspector.PropertyEdited += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorEdited(e);
        };
        this.EntityInspector.PropertyCommitted += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorCommitted(e);
        };
        this.EntityInspector.PropertyRevertRequested += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorRevert(e);
        };

        var extrasStack = new StackPanel();
        extrasStack.Orientation = Orientation.Vertical;
        extrasStack.Spacing = 4.0f;
        extrasStack.Margin = new Thickness(4.0f);
        UIElement.SetGridRow(extrasStack, 3);

        this.EnumPickersExpander = new Expander();
        this.EnumPickersExpander.SetHeader("Component & Enum Pickers");
        this.EnumPickersExpander.IsExpanded = false;
        this.EnumPickersExpander.Visibility = Visibility.Collapsed;
        this.EnumPickersPanel = new StackPanel();
        this.EnumPickersPanel.Orientation = Orientation.Vertical;
        this.EnumPickersPanel.Spacing = 4.0f;
        this.EnumPickersExpander.Content = this.EnumPickersPanel;

        this.SignalsExpander = new Expander();
        this.SignalsExpander.SetHeader("Signals");
        this.SignalsExpander.IsExpanded = false;
        this.SignalsExpander.Visibility = Visibility.Collapsed;
        this.SignalsPanel = new StackPanel();
        this.SignalsPanel.Orientation = Orientation.Vertical;
        this.SignalsPanel.Spacing = 4.0f;
        this.SignalsExpander.Content = this.SignalsPanel;

        extrasStack.AddChild(this.EnumPickersExpander);
        extrasStack.AddChild(this.SignalsExpander);

        inspectorHost.AddChild(this.PrefabActionBar);
        inspectorHost.AddChild(inspActionBorder);
        inspectorHost.AddChild(this.EntityInspector);
        inspectorHost.AddChild(extrasStack);

        // 5b. Phase 8.1 Visual Graph Editor Pane (Toolbar + Domain Badge + NodeGraphCanvas + Shader Preview)
        var graphHost = new Grid();
        graphHost.SetRowDefinitions("32,*");
        var graphBar = new StackPanel();
        graphBar.Orientation = Orientation.Horizontal;
        graphBar.Spacing = 5.0f;
        graphBar.Margin = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        UIElement.SetGridRow(graphBar, 0);

        this._btnGraphAddNode = this.MakeTinyButton("+Node", "Add Node to Active Visual Graph", "#FF2563EB", "#FFFFFFFF", "graph_add_node");
        this._btnGraphConnect = this.MakeTinyButton("Connect", "Connect Visual Graph Nodes", "#FF0E7490", "#FFFFFFFF", "graph_connect");
        this._btnGraphDelNode = this.MakeTinyButton("Del Node", "Remove Selected Visual Graph Node", "#FF7F1D1D", "#FFFEE2E2", "graph_remove_node");
        this._btnGraphSaveCompile = this.MakeTinyButton("Save & Compile", "Save .agraph and Compile Output (.g.rs / GLSL)", "#FF0F766E", "#FFFFFFFF", "graph_save_compile");

        this.GraphDomainBadgeBorder = new Border();
        this.GraphDomainBadgeBorder.Background = new SolidColorBrush("#FF1E3A8A");
        this.GraphDomainBadgeBorder.BorderBrush = new SolidColorBrush("#FF38BDF8");
        this.GraphDomainBadgeBorder.BorderThickness = new Thickness(1.0f);
        this.GraphDomainBadgeBorder.CornerRadius = new CornerRadius(4.0f);
        this.GraphDomainBadgeBorder.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        this.GraphDomainBadgeBorder.VerticalAlignment = VerticalAlignment.Center;
        this.GraphDomainBadgeText = new TextBlock("FSM");
        this.GraphDomainBadgeText.FontSize = 11.0f;
        this.GraphDomainBadgeText.FontWeight = "Bold";
        this.GraphDomainBadgeText.Foreground = new SolidColorBrush("#FFE0F2FE");
        this.GraphDomainBadgeBorder.Child = this.GraphDomainBadgeText;

        graphBar.AddChild(this._btnGraphAddNode);
        graphBar.AddChild(this._btnGraphConnect);
        graphBar.AddChild(this._btnGraphDelNode);
        graphBar.AddChild(this._btnGraphSaveCompile);
        graphBar.AddChild(this.GraphDomainBadgeBorder);

        var graphBody = new Grid();
        graphBody.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(graphBody, 1);

        this.StateMachineGraph = new NodeGraphCanvas();
        UIElement.SetGridColumn(this.StateMachineGraph, 0);

        this.GraphShaderPreviewBox = new Border();
        this.GraphShaderPreviewBox.Background = new SolidColorBrush("#FF0B1120");
        this.GraphShaderPreviewBox.BorderBrush = new SolidColorBrush("#FF334155");
        this.GraphShaderPreviewBox.BorderThickness = new Thickness(1.0f, 0.0f, 0.0f, 0.0f);
        this.GraphShaderPreviewBox.Padding = new Thickness(6.0f);
        this.GraphShaderPreviewBox.Width = 132.0f;
        this.GraphShaderPreviewBox.Visibility = Visibility.Collapsed;
        UIElement.SetGridColumn(this.GraphShaderPreviewBox, 1);
        var shaderPrevStack = new StackPanel();
        shaderPrevStack.Orientation = Orientation.Vertical;
        shaderPrevStack.Spacing = 4.0f;
        var shaderPrevLbl = new TextBlock("Shader Preview");
        shaderPrevLbl.FontSize = 10.5f;
        shaderPrevLbl.FontWeight = "Bold";
        shaderPrevLbl.Foreground = new SolidColorBrush("#FFF59E0B");
        this.GraphShaderPreviewImage = new Image();
        this.GraphShaderPreviewImage.Source = "viewport://shader_preview";
        this.GraphShaderPreviewImage.Width = 116.0f;
        this.GraphShaderPreviewImage.Height = 116.0f;
        this.GraphShaderPreviewImage.Stretch = Stretch.Fill;
        shaderPrevStack.AddChild(shaderPrevLbl);
        shaderPrevStack.AddChild(this.GraphShaderPreviewImage);
        this.GraphShaderPreviewBox.Child = shaderPrevStack;

        graphBody.AddChild(this.StateMachineGraph);
        graphBody.AddChild(this.GraphShaderPreviewBox);
        graphHost.AddChild(graphBar);
        graphHost.AddChild(graphBody);

        // 6. Outliner Pane (CRUD Bar + Search + Hierarchical TreeView + ContextMenu)
        var outlinerHost = new Grid();
        outlinerHost.SetRowDefinitions("32,30,*");
        var outlinerBar = new StackPanel();
        outlinerBar.Orientation = Orientation.Horizontal;
        outlinerBar.Spacing = 3.0f;
        outlinerBar.Margin = new Thickness(4.0f, 3.0f, 4.0f, 3.0f);
        UIElement.SetGridRow(outlinerBar, 0);

        this._btnAddCube = this.MakeTinyButton("+Cube", "Create New 3D Cube Entity", "#FF1E293B", "#FFE2E8F0", "create_cube");
        this._btnAddSprite = this.MakeTinyButton("+Sprite", "Create New 2D Sprite Entity", "#FF1E293B", "#FFE2E8F0", "create_sprite");
        this._btnDupEnt = this.MakeTinyButton("Dup", "Duplicate Selected Entity (Ctrl+D)", "#FF1E293B", "#FFE2E8F0", "duplicate_entity");
        this._btnDelEnt = this.MakeTinyButton("Del", "Delete Selected Entity (Delete)", "#FF7F1D1D", "#FFFEE2E2", "delete_entity");
        this._btnReparentEnt = this.MakeTinyButton("Parent", "Reparent Selected Entities (or Unparent to Root)", "#FF1E293B", "#FFE2E8F0", "reparent_to_primary");
        this._btnExtractPrefab = this.MakeTinyButton("Prefab", "Extract Selected Subtree into a Reusable Prefab", "#FF4338CA", "#FFFFFFFF", "extract_prefab");
        outlinerBar.AddChild(this._btnAddCube);
        outlinerBar.AddChild(this._btnAddSprite);
        outlinerBar.AddChild(this._btnDupEnt);
        outlinerBar.AddChild(this._btnDelEnt);
        outlinerBar.AddChild(this._btnReparentEnt);
        outlinerBar.AddChild(this._btnExtractPrefab);

        this.OutlinerSearchBox = new TextBox();
        this.OutlinerSearchBox.PlaceholderText = "Filter hierarchy...";
        this.OutlinerSearchBox.Height = 24.0f;
        this.OutlinerSearchBox.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        this.OutlinerSearchBox.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this.OutlinerSearchBox.FontSize = 11.5f;
        UIElement.SetGridRow(this.OutlinerSearchBox, 1);
        this.OutlinerSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._outlinerFilterText = self.OutlinerSearchBox.Text == null ? "" : self.OutlinerSearchBox.Text.Trim().ToLower();
            self.RebuildOutlinerTree();
        };

        var outlinerScroll = new ScrollViewer();
        UIElement.SetGridRow(outlinerScroll, 2);
        this.OutlinerTree = new TreeView();
        this.OutlinerTree.Margin = new Thickness(4.0f);
        this.OutlinerList = new StackPanel();
        this.OutlinerList.Orientation = Orientation.Vertical;
        this.BuildOutlinerContextMenu();
        this.OutlinerTree.ContextMenu = this.OutlinerContextMenu;
        outlinerScroll.Content = this.OutlinerTree;
        outlinerHost.AddChild(outlinerBar);
        outlinerHost.AddChild(this.OutlinerSearchBox);
        outlinerHost.AddChild(outlinerScroll);

        // 7. Asset Browser Pane (Content Drawer 2.0: Search + New + Category Tabs + Safe Delete / Refs)
        var assetHost = new Grid();
        assetHost.SetRowDefinitions("32,26,*,22");
        var assetBar = new StackPanel();
        assetBar.Orientation = Orientation.Horizontal;
        assetBar.Spacing = 5.0f;
        assetBar.Margin = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        UIElement.SetGridRow(assetBar, 0);

        this.AssetSearchBox = new TextBox();
        this.AssetSearchBox.PlaceholderText = "Filter assets...";
        this.AssetSearchBox.Width = 170.0f;
        this.AssetSearchBox.Height = 24.0f;
        this.AssetSearchBox.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this.AssetSearchBox.FontSize = 11.5f;
        this.AssetSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._assetFilterText = self.AssetSearchBox.Text == null ? "" : self.AssetSearchBox.Text.Trim().ToLower();
            self.RebuildAssetRows();
        };
        assetBar.AddChild(this.AssetSearchBox);

        this._btnNewScript = this.MakeTinyButton("+Script", "Create New RealScript (.rs) Asset", "#FF0F766E", "#FFFFFFFF", "new_script");
        this._btnNewScene = this.MakeTinyButton("+Scene", "Create New Scene (.ascene) Asset", "#FF1D4ED8", "#FFFFFFFF", "new_scene");
        this._btnNewMaterial = this.MakeTinyButton("+Mat", "Create New Material (.amat) Asset", "#FF0E7490", "#FFFFFFFF", "new_material");
        this._btnNewSequencer = this.MakeTinyButton("+Seq", "Create New Sequencer Clip (.aseq) Asset", "#FF9D174D", "#FFFFFFFF", "new_sequencer");
        this._btnAssetRefresh = this.MakeTinyButton("Refresh", "Rescan Project Assets Folder", "#FF1E293B", "#FFE2E8F0", "refresh_assets");
        this._btnExitIsolation = this.MakeTinyButton("Exit Isolation", "Exit Prefab Isolation & Return to Active Scene", "#FF7C3AED", "#FFFFFFFF", "exit_prefab_isolation");
        assetBar.AddChild(this._btnNewScript);
        assetBar.AddChild(this._btnNewScene);
        assetBar.AddChild(this._btnNewMaterial);
        assetBar.AddChild(this._btnNewSequencer);
        assetBar.AddChild(this._btnAssetRefresh);
        assetBar.AddChild(this._btnExitIsolation);

        this.PrefabIsolationBanner = new TextBlock();
        this.PrefabIsolationBanner.Text = "";
        this.PrefabIsolationBanner.FontSize = 11.0f;
        this.PrefabIsolationBanner.Foreground = new SolidColorBrush("#FFFBBF24");
        this.PrefabIsolationBanner.VerticalAlignment = VerticalAlignment.Center;
        assetBar.AddChild(this.PrefabIsolationBanner);

        var assetCatBar = new StackPanel();
        assetCatBar.Orientation = Orientation.Horizontal;
        assetCatBar.Spacing = 4.0f;
        assetCatBar.Margin = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        UIElement.SetGridRow(assetCatBar, 1);
        this._btnCatAll = this.MakeCategoryTabButton("All", "All");
        this._btnCatScenes = this.MakeCategoryTabButton("Scenes", "Scene");
        this._btnCatPrefabs = this.MakeCategoryTabButton("Prefabs", "Prefab");
        this._btnCatScripts = this.MakeCategoryTabButton("Scripts", "Script");
        this._btnCatXaml = this.MakeCategoryTabButton("XAML", "XAML");
        this._btnCatGraphs = this.MakeCategoryTabButton("Graphs", "Graph");
        this._btnCatMaterials = this.MakeCategoryTabButton("Materials", "Material");
        this._btnCatSeqs = this.MakeCategoryTabButton("Seqs", "Seq");
        assetCatBar.AddChild(this._btnCatAll);
        assetCatBar.AddChild(this._btnCatScenes);
        assetCatBar.AddChild(this._btnCatPrefabs);
        assetCatBar.AddChild(this._btnCatScripts);
        assetCatBar.AddChild(this._btnCatXaml);
        assetCatBar.AddChild(this._btnCatGraphs);
        assetCatBar.AddChild(this._btnCatMaterials);
        assetCatBar.AddChild(this._btnCatSeqs);

        var assetScroll = new ScrollViewer();
        UIElement.SetGridRow(assetScroll, 2);
        this.AssetListPanel = new StackPanel();
        this.AssetListPanel.Orientation = Orientation.Vertical;
        this.AssetListPanel.Spacing = 3.0f;
        this.AssetListPanel.Margin = new Thickness(6.0f);
        assetScroll.Content = this.AssetListPanel;

        var impactBorder = new Border();
        impactBorder.Background = new SolidColorBrush("#FF0B1120");
        impactBorder.BorderBrush = new SolidColorBrush("#FF1E293B");
        impactBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        impactBorder.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(impactBorder, 3);
        this.AssetImpactBanner = new TextBlock("Content Drawer Ready");
        this.AssetImpactBanner.FontSize = 11.0f;
        this.AssetImpactBanner.Foreground = new SolidColorBrush("#FF94A3B8");
        this.AssetImpactBanner.VerticalAlignment = VerticalAlignment.Center;
        impactBorder.Child = this.AssetImpactBanner;

        assetHost.AddChild(assetBar);
        assetHost.AddChild(assetCatBar);
        assetHost.AddChild(assetScroll);
        assetHost.AddChild(impactBorder);

        // 8. Structured Multi-Line Console Pane (Phase 5.4 Unity-style)
        var consoleHost = new Grid();
        consoleHost.SetRowDefinitions("32,*,20");
        consoleHost.Background = new SolidColorBrush("#FF0B1120");

        var consoleBar = new StackPanel();
        consoleBar.Orientation = Orientation.Horizontal;
        consoleBar.Spacing = 4.0f;
        consoleBar.Margin = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        UIElement.SetGridRow(consoleBar, 0);

        this._btnConAll = this.MakeTinyButton("All (0)", "Show All Console Entries", "#FF2563EB", "#FFFFFFFF", "");
        this._btnConAll.Click += (object s, RoutedEventArgs e) => { self.SetConsoleFilter(-1); };
        this._btnConInfo = this.MakeTinyButton("Info (0)", "Filter Info Messages", "#FF1E293B", "#FFCBD5E1", "");
        this._btnConInfo.Click += (object s, RoutedEventArgs e) => { self.SetConsoleFilter(0); };
        this._btnConWarn = this.MakeTinyButton("Warn (0)", "Filter Warnings", "#FF1E293B", "#FFFBBF24", "");
        this._btnConWarn.Click += (object s, RoutedEventArgs e) => { self.SetConsoleFilter(1); };
        this._btnConError = this.MakeTinyButton("Error (0)", "Filter Errors", "#FF1E293B", "#FFF87171", "");
        this._btnConError.Click += (object s, RoutedEventArgs e) => { self.SetConsoleFilter(2); };
        this._btnConCollapse = this.MakeTinyButton("Collapse", "Collapse Identical Console Entries", "#FF1E293B", "#FFE2E8F0", "");
        this._btnConCollapse.Click += (object s, RoutedEventArgs e) => {
            self._consoleCollapse = !self._consoleCollapse;
            self.RebuildConsoleRows();
        };
        this._btnConClear = this.MakeTinyButton("Clear", "Clear Console Log", "#FF7F1D1D", "#FFFEE2E2", "");
        this._btnConClear.Click += (object s, RoutedEventArgs e) => {
            self.HostClearConsole();
            self.EnqueueCommand("console_clear");
        };

        this.ConsoleSearchBox = new TextBox();
        this.ConsoleSearchBox.PlaceholderText = "Search console...";
        this.ConsoleSearchBox.Width = 170.0f;
        this.ConsoleSearchBox.Height = 22.0f;
        this.ConsoleSearchBox.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        this.ConsoleSearchBox.FontSize = 11.0f;
        this.ConsoleSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._consoleSearchText = self.ConsoleSearchBox.Text == null ? "" : self.ConsoleSearchBox.Text.Trim().ToLower();
            self.RebuildConsoleRows();
        };

        consoleBar.AddChild(this._btnConAll);
        consoleBar.AddChild(this._btnConInfo);
        consoleBar.AddChild(this._btnConWarn);
        consoleBar.AddChild(this._btnConError);
        consoleBar.AddChild(this._btnConCollapse);
        consoleBar.AddChild(this._btnConClear);
        consoleBar.AddChild(this.ConsoleSearchBox);

        var consoleScroll = new ScrollViewer();
        UIElement.SetGridRow(consoleScroll, 1);
        this.ConsoleLogList = new StackPanel();
        this.ConsoleLogList.Orientation = Orientation.Vertical;
        this.ConsoleLogList.Spacing = 2.0f;
        this.ConsoleLogList.Margin = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        consoleScroll.Content = this.ConsoleLogList;

        var consoleLatestBorder = new Border();
        consoleLatestBorder.Background = new SolidColorBrush("#FF0F172A");
        consoleLatestBorder.BorderBrush = new SolidColorBrush("#FF1E293B");
        consoleLatestBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        consoleLatestBorder.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        UIElement.SetGridRow(consoleLatestBorder, 2);
        this.ConsoleOutput = new TextBlock();
        this.ConsoleOutput.FontSize = 11.0f;
        this.ConsoleOutput.Foreground = new SolidColorBrush("#FFCBD5E1");
        this.ConsoleOutput.Text = "[AeroStudio] Initialized dual-domain workbench.";
        consoleLatestBorder.Child = this.ConsoleOutput;

        consoleHost.AddChild(consoleBar);
        consoleHost.AddChild(consoleScroll);
        consoleHost.AddChild(consoleLatestBorder);

        // 9. Sequencer Timeline Pane (Phase 8.2 Auto-Key + Dope Sheet & Bezier Curve Canvas)
        var seqHost = new Grid();
        seqHost.SetRowDefinitions("32,22,*,22");
        var seqBar = new StackPanel();
        seqBar.Orientation = Orientation.Horizontal;
        seqBar.Spacing = 5.0f;
        seqBar.Margin = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        UIElement.SetGridRow(seqBar, 0);

        this._btnSeqPlay = this.MakeTinyButton("Seq Play", "Play Sequencer Timeline", "#FF16A34A", "#FFFFFFFF", "seq_play");
        this._btnSeqPause = this.MakeTinyButton("Seq Pause", "Pause Sequencer Timeline", "#FFD97706", "#FFFFFFFF", "seq_pause");
        this._btnSeqStop = this.MakeTinyButton("Seq Stop", "Stop Sequencer & Rewind to Start", "#FF7F1D1D", "#FFFEE2E2", "seq_stop");
        this._btnSeqAddKey = this.MakeTinyButton("+Key Pos.X", "Insert Transform Position.X Keyframe at Current Time", "#FF2563EB", "#FFFFFFFF", "seq_add_key_pos_x");
        this._btnSeqAutoKey = this.MakeTinyButton("Auto-Key", "Toggle Auto-Key Recording on Property Edits", "#FF1E293B", "#FFFCA5A5", "seq_toggle_autokey");
        this._btnSeqAddEvent = this.MakeTinyButton("+Event", "Insert Script Event Key at Current Time", "#FF6D28D9", "#FFFFFFFF", "seq_add_event");
        this._btnSeqSave = this.MakeTinyButton("Save .aseq", "Save Active Sequencer Clip (.aseq)", "#FF0F766E", "#FFFFFFFF", "seq_save");
        seqBar.AddChild(this._btnSeqPlay);
        seqBar.AddChild(this._btnSeqPause);
        seqBar.AddChild(this._btnSeqStop);
        seqBar.AddChild(this._btnSeqAddKey);
        seqBar.AddChild(this._btnSeqAutoKey);
        seqBar.AddChild(this._btnSeqAddEvent);
        seqBar.AddChild(this._btnSeqSave);

        this.SequencerTimeSlider = new Slider();
        this.SequencerTimeSlider.Minimum = 0.0f;
        this.SequencerTimeSlider.Maximum = 2.0f;
        this.SequencerTimeSlider.Value = 0.0f;
        this.SequencerTimeSlider.Margin = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        UIElement.SetGridRow(this.SequencerTimeSlider, 1);
        this.SequencerTimeSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressSliderEvents) {
                self.PendingSequencerTime = e.NewValue;
                self.EnqueueCommand("seq_seek");
            }
        };

        var seqCurveBorder = new Border();
        seqCurveBorder.Background = new SolidColorBrush("#FF070B14");
        seqCurveBorder.BorderBrush = new SolidColorBrush("#FF1E293B");
        seqCurveBorder.BorderThickness = new Thickness(1.0f);
        seqCurveBorder.Margin = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(seqCurveBorder, 2);
        this.SequencerCurveCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderSequencerCurveCanvas(dc);
        });
        this.SequencerCurveCanvas.HorizontalAlignment = HorizontalAlignment.Stretch;
        this.SequencerCurveCanvas.VerticalAlignment = VerticalAlignment.Stretch;
        seqCurveBorder.Child = this.SequencerCurveCanvas;

        var seqStatsBorder = new Border();
        seqStatsBorder.Background = new SolidColorBrush("#FF0B1120");
        seqStatsBorder.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(seqStatsBorder, 3);
        this.SequencerStatsText = new TextBlock();
        this.SequencerStatsText.FontSize = 11.0f;
        this.SequencerStatsText.Foreground = new SolidColorBrush("#FF94A3B8");
        this.SequencerStatsText.Text = "Sequencer Ready (0.00s / 2.00s)";
        seqStatsBorder.Child = this.SequencerStatsText;
        seqHost.AddChild(seqBar);
        seqHost.AddChild(this.SequencerTimeSlider);
        seqHost.AddChild(seqCurveBorder);
        seqHost.AddChild(seqStatsBorder);

        // 10. Profiler (Phase 9.1 Stacked Bar Chart + RSBS Snapshot Diff) & Rewind Pane
        var profilerHost = new Grid();
        profilerHost.SetRowDefinitions("32,22,92,*");
        var profBar = new StackPanel();
        profBar.Orientation = Orientation.Horizontal;
        profBar.Spacing = 5.0f;
        profBar.Margin = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        UIElement.SetGridRow(profBar, 0);

        this._btnProfCapture = this.MakeTinyButton("Capture", "Capture World State Snapshot Now", "#FF0F766E", "#FFFFFFFF", "profiler_capture");
        this._btnProfPrev = this.MakeTinyButton("<< Rewind", "Rewind to Previous Snapshot", "#FF2563EB", "#FFFFFFFF", "profiler_rewind_prev");
        this._btnProfLatest = this.MakeTinyButton("Latest", "Jump to Latest Captured Snapshot", "#FF1E293B", "#FFE2E8F0", "profiler_rewind_latest");
        this._btnProfClear = this.MakeTinyButton("Clear", "Clear All Recorded Rewind Snapshots", "#FF7F1D1D", "#FFFEE2E2", "profiler_clear");
        this._btnProfSetBaseline = this.MakeTinyButton("Set Baseline A", "Pin Current RSBS Snapshot as Diff Baseline A", "#FF4338CA", "#FFFFFFFF", "profiler_set_baseline_a");
        this._btnProfDiff = this.MakeTinyButton("Diff A -> Cur", "Compare RSBS Snapshot A Against Current Snapshot", "#FF0E7490", "#FFFFFFFF", "profiler_diff_a_to_current");
        profBar.AddChild(this._btnProfCapture);
        profBar.AddChild(this._btnProfPrev);
        profBar.AddChild(this._btnProfLatest);
        profBar.AddChild(this._btnProfClear);
        profBar.AddChild(this._btnProfSetBaseline);
        profBar.AddChild(this._btnProfDiff);

        this.ProfilerRewindSlider = new Slider();
        this.ProfilerRewindSlider.Minimum = 0.0f;
        this.ProfilerRewindSlider.Maximum = 1.0f;
        this.ProfilerRewindSlider.Value = 0.0f;
        this.ProfilerRewindSlider.Margin = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        UIElement.SetGridRow(this.ProfilerRewindSlider, 1);
        this.ProfilerRewindSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressSliderEvents) {
                self.PendingRewindIndex = EditorMath.RoundToInt(e.NewValue);
                self.EnqueueCommand("profiler_rewind_index");
            }
        };

        var profChartBorder = new Border();
        profChartBorder.Background = new SolidColorBrush("#FF070B14");
        profChartBorder.BorderBrush = new SolidColorBrush("#FF1E293B");
        profChartBorder.BorderThickness = new Thickness(1.0f);
        profChartBorder.Margin = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(profChartBorder, 2);
        this.ProfilerChartCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderProfilerChart(dc);
        });
        this.ProfilerChartCanvas.Height = 86.0f;
        this.ProfilerChartCanvas.HorizontalAlignment = HorizontalAlignment.Stretch;
        profChartBorder.Child = this.ProfilerChartCanvas;

        var profilerScroll = new ScrollViewer();
        UIElement.SetGridRow(profilerScroll, 3);
        var profilerBorder = new Border();
        profilerBorder.Background = new SolidColorBrush("#FF0B1120");
        profilerBorder.Padding = new Thickness(8.0f, 4.0f, 8.0f, 4.0f);
        var profInfoStack = new StackPanel();
        profInfoStack.Orientation = Orientation.Vertical;
        profInfoStack.Spacing = 4.0f;
        this.ProfilerStatsText = new TextBlock();
        this.ProfilerStatsText.FontSize = 11.5f;
        this.ProfilerStatsText.Foreground = new SolidColorBrush("#FF38BDF8");
        this.ProfilerStatsText.Text = "Frame Profiler & RSBS Time-Travel Rewind Ring Ready";
        this.ProfilerDiffText = new TextBlock();
        this.ProfilerDiffText.FontSize = 11.5f;
        this.ProfilerDiffText.Foreground = new SolidColorBrush("#FF4ADE80");
        this.ProfilerDiffText.Text = "RSBS Diff: Pin Baseline A and click 'Diff A -> Cur' to inspect field deltas.";
        profInfoStack.AddChild(this.ProfilerStatsText);
        profInfoStack.AddChild(this.ProfilerDiffText);
        profilerBorder.Child = profInfoStack;
        profilerScroll.Content = profilerBorder;

        profilerHost.AddChild(profBar);
        profilerHost.AddChild(this.ProfilerRewindSlider);
        profilerHost.AddChild(profChartBorder);
        profilerHost.AddChild(profilerScroll);

        // 10b. Phase 8.3 Integrated Script Debugger Pane (paneId="debugger")
        var dbgHost = new Grid();
        dbgHost.SetRowDefinitions("32,28,*");
        dbgHost.Background = new SolidColorBrush("#FF0B1120");

        var dbgBar = new StackPanel();
        dbgBar.Orientation = Orientation.Horizontal;
        dbgBar.Spacing = 4.0f;
        dbgBar.Margin = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        UIElement.SetGridRow(dbgBar, 0);
        this._btnDbgContinue = this.MakeTinyButton("Continue", "Resume Script Execution", "#FF16A34A", "#FFFFFFFF", "dbg_continue");
        this._btnDbgPause = this.MakeTinyButton("Pause", "Break / Pause Execution", "#FFD97706", "#FFFFFFFF", "dbg_pause");
        this._btnDbgStepOver = this.MakeTinyButton("Step Over", "Step Over Next Line", "#FF2563EB", "#FFFFFFFF", "dbg_step_over");
        this._btnDbgStepInto = this.MakeTinyButton("Step Into", "Step Into Function Call", "#FF2563EB", "#FFFFFFFF", "dbg_step_into");
        this._btnDbgStepOut = this.MakeTinyButton("Step Out", "Step Out of Current Frame", "#FF2563EB", "#FFFFFFFF", "dbg_step_out");
        this._btnDbgDap = this.MakeTinyButton("DAP :4711", "Start / Stop Embedded DAP TCP Server (:4711)", "#FF334155", "#FFE2E8F0", "dbg_toggle_dap");
        this.DebugStatusText = new TextBlock("IDLE | BPs: 0");
        this.DebugStatusText.FontSize = 11.0f;
        this.DebugStatusText.Foreground = new SolidColorBrush("#FF94A3B8");
        this.DebugStatusText.VerticalAlignment = VerticalAlignment.Center;
        this.DebugStatusText.Margin = new Thickness(6.0f, 0.0f, 0.0f, 0.0f);
        dbgBar.AddChild(this._btnDbgContinue);
        dbgBar.AddChild(this._btnDbgPause);
        dbgBar.AddChild(this._btnDbgStepOver);
        dbgBar.AddChild(this._btnDbgStepInto);
        dbgBar.AddChild(this._btnDbgStepOut);
        dbgBar.AddChild(this._btnDbgDap);
        dbgBar.AddChild(this.DebugStatusText);

        var dbgWatchBar = new StackPanel();
        dbgWatchBar.Orientation = Orientation.Horizontal;
        dbgWatchBar.Spacing = 5.0f;
        dbgWatchBar.Margin = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(dbgWatchBar, 1);
        this.DebugWatchBox = new TextBox();
        this.DebugWatchBox.PlaceholderText = "Watch expression (e.g. Ticks + 1)...";
        this.DebugWatchBox.Width = 220.0f;
        this.DebugWatchBox.Height = 22.0f;
        this.DebugWatchBox.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        this.DebugWatchBox.FontSize = 11.0f;
        this.DebugWatchBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Enter) {
                self.PendingWatchExpr = self.DebugWatchBox.Text == null ? "" : self.DebugWatchBox.Text.Trim();
                self.EnqueueCommand("dbg_eval_watch");
                e.Handled = true;
            }
        };
        this._btnDbgEval = this.MakeTinyButton("Evaluate", "Evaluate Watch Expression in Active Stack Frame", "#FF0F766E", "#FFFFFFFF", "");
        this._btnDbgEval.Click += (object s, RoutedEventArgs e) => {
            self.PendingWatchExpr = self.DebugWatchBox.Text == null ? "" : self.DebugWatchBox.Text.Trim();
            self.EnqueueCommand("dbg_eval_watch");
        };
        this.DebugWatchResultText = new TextBlock("Watch: (ready)");
        this.DebugWatchResultText.FontSize = 11.5f;
        this.DebugWatchResultText.Foreground = new SolidColorBrush("#FF38BDF8");
        this.DebugWatchResultText.VerticalAlignment = VerticalAlignment.Center;
        dbgWatchBar.AddChild(this.DebugWatchBox);
        dbgWatchBar.AddChild(this._btnDbgEval);
        dbgWatchBar.AddChild(this.DebugWatchResultText);

        var dbgSplit = new Grid();
        dbgSplit.SetColumnDefinitions("*,*");
        dbgSplit.ColumnSpacing = 6.0f;
        dbgSplit.Margin = new Thickness(6.0f, 2.0f, 6.0f, 4.0f);
        UIElement.SetGridRow(dbgSplit, 2);

        var stackCard = new Border();
        stackCard.Background = new SolidColorBrush("#FF0F172A");
        stackCard.BorderBrush = new SolidColorBrush("#FF1E293B");
        stackCard.BorderThickness = new Thickness(1.0f);
        stackCard.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridColumn(stackCard, 0);
        var stackScroll = new ScrollViewer();
        this.DebugCallStackList = new StackPanel();
        this.DebugCallStackList.Orientation = Orientation.Vertical;
        this.DebugCallStackList.Spacing = 2.0f;
        var emptyStackTxt = new TextBlock("Call Stack (empty)");
        emptyStackTxt.FontSize = 11.0f;
        emptyStackTxt.Foreground = new SolidColorBrush("#FF64748B");
        this.DebugCallStackList.AddChild(emptyStackTxt);
        stackScroll.Content = this.DebugCallStackList;
        stackCard.Child = stackScroll;

        var localsCard = new Border();
        localsCard.Background = new SolidColorBrush("#FF0F172A");
        localsCard.BorderBrush = new SolidColorBrush("#FF1E293B");
        localsCard.BorderThickness = new Thickness(1.0f);
        localsCard.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridColumn(localsCard, 1);
        var localsScroll = new ScrollViewer();
        this.DebugLocalsList = new StackPanel();
        this.DebugLocalsList.Orientation = Orientation.Vertical;
        this.DebugLocalsList.Spacing = 2.0f;
        var emptyLocTxt = new TextBlock("Locals (empty)");
        emptyLocTxt.FontSize = 11.0f;
        emptyLocTxt.Foreground = new SolidColorBrush("#FF64748B");
        this.DebugLocalsList.AddChild(emptyLocTxt);
        localsScroll.Content = this.DebugLocalsList;
        localsCard.Child = localsScroll;

        dbgSplit.AddChild(stackCard);
        dbgSplit.AddChild(localsCard);
        dbgHost.AddChild(dbgBar);
        dbgHost.AddChild(dbgWatchBar);
        dbgHost.AddChild(dbgSplit);

        // 11. Quick Open, Command Palette, Project Hub & Project Settings Modal Popups
        this.BuildQuickOpenPalette();
        this.BuildProjectHubModal();
        this.BuildProjectSettingsModal();

        // 12. Register all DockingWorkspace Panes
        this._paneOutliner = this.MainDock.RegisterPane("outliner", "Outliner", outlinerHost, DockZone.Left);
        this._paneViewport = this.MainDock.RegisterPane("viewport", "Scene Viewport", sceneVpHost, DockZone.Center);
        this._paneGameViewport = this.MainDock.RegisterPane("game_viewport", "Game Viewport", gameVpHost, DockZone.Center);
        this._paneScript = this.MainDock.RegisterPane("script", "Code (.rs)", codePaneHost, DockZone.Center);
        this._paneXaml = this.MainDock.RegisterPane("xaml", "XAML Split Designer", this.XamlSplitPane, DockZone.Center);
        this._paneInspector = this.MainDock.RegisterPane("inspector", "Inspector", inspectorHost, DockZone.Right);
        this._paneAssets = this.MainDock.RegisterPane("assets", "Assets", assetHost, DockZone.Bottom);
        this._paneConsole = this.MainDock.RegisterPane("console", "Console & Diagnostics", consoleHost, DockZone.Bottom);
        this._paneGraph = this.MainDock.RegisterPane("agraph", "Visual Graph (.agraph)", graphHost, DockZone.Bottom);
        this._paneSequencer = this.MainDock.RegisterPane("sequencer", "Sequencer", seqHost, DockZone.Bottom);
        this._paneProfiler = this.MainDock.RegisterPane("profiler", "Profiler & Rewind", profilerHost, DockZone.Bottom);
        this._paneDebugger = this.MainDock.RegisterPane("debugger", "Debugger", dbgHost, DockZone.Bottom);
        this.MainDock.LeftSplitRatio = 0.22f;
        this.MainDock.ActivatePane("viewport");
        this.MainDock.ActivatePane("console");

        // 13. Toolbar Event Wiring
        this.BtnGizmoMove.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("gizmo_translate"); };
        this.BtnGizmoRotate.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("gizmo_rotate"); };
        this.BtnGizmoScale.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("gizmo_scale"); };
        this.BtnGizmoSnap.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("gizmo_toggle_snap"); };
        this.BtnUndo.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("undo"); };
        this.BtnRedo.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("redo"); };
        this.BtnSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveScript(); };
        this.BtnPlay.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("play"); };
        this.BtnPause.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("pause"); };
        this.BtnStep.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("step"); };
        this.BtnStop.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("stop"); };
        this.BtnKeepStop.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("stop_keep"); };
        this.BtnToggle2D3D.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("toggle_2d_3d"); };
        this.BtnTearOff.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("toggle_tearoff_code"); };
        this.BtnExportAot.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("export_aot"); };

        if (this.LanguageSelector != null) {
            this.LanguageSelector.SelectionChanged += (object s, SelectionChangedEventArgs e) => {
                if (self._vm != null && self._vm.SelectedLanguage != null) {
                    self.OnLanguageSwitched(true);
                }
            };
        }

        this.PreviewKeyDown += (object s, KeyEventArgs e) => {
            self.OnShellPreviewKeyDown(e);
        };
        this.KeyUp += (object s, KeyEventArgs e) => {
            if (self._isPlayMode) {
                self.OnGameViewportKey(e, false);
            }
        };
        this.RefreshLocalizedDynamicUi();
    }

    private Button MakeMiniButton(string fallbackText, string fallbackTip, string bgHex, string fgHex, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var btn = new Button();
        btn.SetContent(fallbackText);
        btn.SetToolTip(fallbackTip);
        btn.FontSize = 11.5f;
        btn.Height = 24.0f;
        btn.Padding = new Thickness(7.0f, 2.0f, 7.0f, 2.0f);
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        btn.Background = new SolidColorBrush(bgHex);
        btn.Foreground = new SolidColorBrush(fgHex);
        if (capturedCmd != null && capturedCmd.Length > 0) {
            btn.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand(capturedCmd); };
        }
        return btn;
    }

    private Button MakeTinyButton(string fallbackText, string fallbackTip, string bgHex, string fgHex, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var btn = new Button();
        btn.SetContent(fallbackText);
        btn.SetToolTip(fallbackTip);
        btn.FontSize = 10.5f;
        btn.Height = 22.0f;
        btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        btn.Background = new SolidColorBrush(bgHex);
        btn.Foreground = new SolidColorBrush(fgHex);
        if (capturedCmd != null && capturedCmd.Length > 0) {
            btn.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand(capturedCmd); };
        }
        return btn;
    }

    private Button MakeCategoryTabButton(string label, string catKey) {
        var self = this;
        string capturedCat = catKey;
        var btn = new Button();
        btn.SetContent(label);
        btn.FontSize = 10.5f;
        btn.Height = 20.0f;
        btn.Padding = new Thickness(7.0f, 1.0f, 7.0f, 1.0f);
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        btn.Background = new SolidColorBrush(catKey == "All" ? "#FF2563EB" : "#FF1E293B");
        btn.Foreground = new SolidColorBrush("#FFE2E8F0");
        btn.Click += (object s, RoutedEventArgs e) => {
            self.HostSetAssetCategoryFilter(capturedCat);
        };
        return btn;
    }

    private MenuItem MakeMenuAction(string label, string gesture, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var mi = new MenuItem(label);
        mi.FontSize = 11.5f;
        mi.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        mi.Foreground = new SolidColorBrush("#FFE2E8F0");
        if (gesture != null && gesture.Length > 0) {
            mi.InputGestureText = gesture;
        }
        if (capturedCmd != null && capturedCmd.Length > 0) {
            mi.Click += (object s, RoutedEventArgs e) => {
                if (capturedCmd == "save_hotreload") { self.RequestSaveScript(); }
                else if (capturedCmd == "save_xaml") { self.RequestSaveXaml(); }
                else if (capturedCmd == "save_all") { self.RequestSaveAll(); }
                else if (capturedCmd == "open_quick_open") { self.HostOpenQuickOpen(false); }
                else if (capturedCmd == "open_command_palette") { self.HostOpenQuickOpen(true); }
                else if (capturedCmd == "code_format") { self.RequestCodeFormat(); }
                else { self.EnqueueCommand(capturedCmd); }
            };
        }
        return mi;
    }

    private MenuItem MakeTopMenu(string label) {
        var mi = new MenuItem(label);
        mi.FontSize = 11.5f;
        mi.Height = 18.0f;
        mi.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        mi.Foreground = new SolidColorBrush("#FFE2E8F0");
        return mi;
    }

    private void BuildTopMenuBar() {
        if (this.TopMenuBar == null) { return; }
        this.TopMenuBar.ClearItems();
        var self = this;

        this._miFile = this.MakeTopMenu(this.LocText("MenuFile", "File"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuProjectHub", "Project Hub..."), "", "open_project_hub"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuProjectSettings", "Project Settings..."), "", "open_project_settings"));
        this._miFile.AddItem(new Separator());
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewScene", "New Scene"), "", "new_scene"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewScript", "New Script"), "", "new_script"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewMaterial", "New Material (.amat)"), "", "new_material"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewSequencer", "New Sequencer (.aseq)"), "", "new_sequencer"));
        this._miFile.AddItem(new Separator());
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveScene", "Save Scene"), "Ctrl+S", "save_scene"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveXaml", "Save XAML"), "", "save_xaml"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveAll", "Save All"), "Ctrl+Shift+S", "save_all"));
        this._miFile.AddItem(new Separator());
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveLayout", "Save Layout"), "", "save_layout"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuQuickOpen", "Quick Open..."), "Ctrl+P", "open_quick_open"));

        this._miEdit = this.MakeTopMenu(this.LocText("MenuEdit", "Edit"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnUndo", "Undo"), "Ctrl+Z", "undo"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnRedo", "Redo"), "Ctrl+Y", "redo"));
        this._miEdit.AddItem(new Separator());
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnDup", "Duplicate"), "Ctrl+D", "duplicate_entity"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnDel", "Delete"), "Del", "delete_entity"));
        this._miEdit.AddItem(new Separator());
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("MenuFormatScript", "Format Script"), "Shift+Alt+F", "code_format"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("MenuCommandPalette", "Command Palette..."), "Ctrl+Shift+P", "open_command_palette"));

        this._miEntity = this.MakeTopMenu(this.LocText("MenuEntity", "Entity"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateEmpty", "Create Empty"), "", "create_empty"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight", "Create Point Light"), "", "create_point_light"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSpotLight", "Create Spot Light"), "", "create_spot_light"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateWorldEnv", "Create World Environment"), "", "create_world_env"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateAudioSource", "Create Audio Source"), "", "create_audio_source"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemap", "Create 2D Tilemap"), "", "create_tilemap"));
        this._miEntity.AddItem(new Separator());
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuExtractPrefab", "Extract Subtree to Prefab"), "", "extract_prefab"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuFocusSelected", "Focus Selected"), "F", "focus_selected"));

        this._miView = this.MakeTopMenu(this.LocText("MenuView", "View"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("BtnToggle2D3D", "3D / 2D"), "", "toggle_2d_3d"));
        var shadeSub = new MenuItem(this.LocText("MenuShadingMode", "Shading Mode"));
        shadeSub.FontSize = 11.5f;
        shadeSub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        shadeSub.AddItem(this.MakeMenuAction(this.LocText("ShadeLit", "Lit"), "", "shading_lit"));
        shadeSub.AddItem(this.MakeMenuAction(this.LocText("ShadeUnlit", "Unlit"), "", "shading_unlit"));
        shadeSub.AddItem(this.MakeMenuAction(this.LocText("ShadeWireframe", "Wireframe"), "", "shading_wireframe"));
        shadeSub.AddItem(this.MakeMenuAction(this.LocText("ShadeNormals", "Normals"), "", "shading_normals"));
        shadeSub.AddItem(this.MakeMenuAction(this.LocText("ShadeEntityId", "Entity ID"), "", "shading_entity_id"));
        this._miView.AddItem(shadeSub);
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuToggleGrid", "Toggle Grid"), "", "toggle_grid"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuToggleColliders2D", "Toggle 2D Colliders"), "", "toggle_2d_colliders"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuToggleCollidersAll", "Toggle All Colliders"), "", "toggle_collider_gizmos"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuToggleCameraGizmos", "Toggle Camera Gizmos"), "", "toggle_camera_gizmos"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuToggleLightGizmos", "Toggle Light Gizmos"), "", "toggle_light_gizmos"));
        this._miView.AddItem(new Separator());
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneViewport", "Scene Viewport"), "", "focus_pane_viewport"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneGameViewport", "Game Viewport"), "", "focus_pane_game_viewport"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneScript", "Code (.rs)"), "", "focus_pane_script"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneXaml", "XAML Split Designer"), "", "focus_pane_xaml"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneConsole", "Console & Diagnostics"), "", "focus_pane_console"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneDebugger", "Debugger"), "", "focus_pane_debugger"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneProfiler", "Profiler & Rewind"), "", "focus_pane_profiler"));
        this._miView.AddItem(new Separator());
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuResetLayout", "Reset Dock Layout"), "", "reset_layout"));

        var langSub = new MenuItem(this.LocText("MenuLanguage", "Language"));
        langSub.FontSize = 11.5f;
        langSub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        var miEn = new MenuItem("English"); miEn.FontSize = 11.5f; miEn.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("en"); self.EnqueueCommand("language_changed"); };
        var miZh = new MenuItem("简体中文"); miZh.FontSize = 11.5f; miZh.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("zh"); self.EnqueueCommand("language_changed"); };
        var miJp = new MenuItem("日本語"); miJp.FontSize = 11.5f; miJp.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("jp"); self.EnqueueCommand("language_changed"); };
        var miAr = new MenuItem("عربي"); miAr.FontSize = 11.5f; miAr.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("ar"); self.EnqueueCommand("language_changed"); };
        langSub.AddItem(miEn);
        langSub.AddItem(miZh);
        langSub.AddItem(miJp);
        langSub.AddItem(miAr);
        this._miView.AddItem(langSub);

        this._miBuild = this.MakeTopMenu(this.LocText("MenuBuild", "Build"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnPlay", "Play"), "F5", "toggle_play"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnPause", "Pause"), "", "pause"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnStep", "Step"), "", "step"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnStop", "Stop"), "", "stop"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnSave", "Save & HotReload"), "", "save_hotreload"));
        this._miBuild.AddItem(new Separator());
        this.ToolsMenu = new MenuItem(this.LocText("MenuTools", "Tools"));
        this.ToolsMenu.FontSize = 11.5f;
        this.ToolsMenu.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.PluginsMenu = new MenuItem(this.LocText("MenuPlugins", "Plugins"));
        this.PluginsMenu.FontSize = 11.5f;
        this.PluginsMenu.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.RebuildPluginsMenuItems();
        this.ToolsMenu.AddItem(this.PluginsMenu);
        this._miBuild.AddItem(this.ToolsMenu);
        this._miBuild.AddItem(new Separator());
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnExportAot", "AOT"), "", "export_aot"));

        this._miHelp = this.MakeTopMenu(this.LocText("MenuHelp", "Help"));
        this._miHelp.AddItem(this.MakeMenuAction(this.LocText("MenuCommandPalette", "Command Palette..."), "Ctrl+Shift+P", "open_command_palette"));
        this._miHelp.AddItem(this.MakeMenuAction(this.LocText("MenuAbout", "About AeroStudio"), "", "show_about"));

        this.TopMenuBar.AddItem(this._miFile);
        this.TopMenuBar.AddItem(this._miEdit);
        this.TopMenuBar.AddItem(this._miEntity);
        this.TopMenuBar.AddItem(this._miView);
        this.TopMenuBar.AddItem(this._miBuild);
        this.TopMenuBar.AddItem(this._miHelp);
    }

    private void BuildOutlinerContextMenu() {
        this.OutlinerContextMenu = new ContextMenu();
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateEmpty", "Create Empty"), "", "create_empty"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemap", "Create 2D Tilemap"), "", "create_tilemap"));
        this.OutlinerContextMenu.AddItem(new Separator());
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnReparent", "Parent"), "", "reparent_to_primary"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction("Unparent to Root", "", "unparent_selected"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnDup", "Duplicate"), "Ctrl+D", "duplicate_entity"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnDel", "Delete"), "Del", "delete_entity"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuFocusSelected", "Focus Selected"), "F", "focus_selected"));
        this.OutlinerContextMenu.AddItem(new Separator());
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuExtractPrefab", "Extract Subtree to Prefab"), "", "extract_prefab"));
    }

    private void BuildQuickOpenPalette() {
        var self = this;
        this.QuickOpenPopup = new Popup();
        this.QuickOpenPopup.PlacementTarget = this.LayoutRoot;
        this.QuickOpenPopup.Placement = "Bottom";
        this.QuickOpenPopup.HorizontalOffset = 320.0f;
        this.QuickOpenPopup.VerticalOffset = -560.0f;
        this.QuickOpenPopup.StaysOpen = false;

        var card = new Border();
        card.Background = new SolidColorBrush("#FF0F172A");
        card.BorderBrush = new SolidColorBrush("#FF38BDF8");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(10.0f);
        card.Width = 520.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("24,32,260");
        layout.RowSpacing = 6.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        this.QuickOpenHeaderText = new TextBlock("Quick Open (Ctrl+P)");
        this.QuickOpenHeaderText.FontSize = 12.0f;
        this.QuickOpenHeaderText.FontWeight = "Bold";
        this.QuickOpenHeaderText.Foreground = new SolidColorBrush("#FF38BDF8");
        this.QuickOpenHeaderText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this.QuickOpenHeaderText, 0);
        var closeBtn = this.MakeTinyButton("X", "Close Palette (Esc)", "#FF1E293B", "#FFE2E8F0", "");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseQuickOpen(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(this.QuickOpenHeaderText);
        hdrRow.AddChild(closeBtn);

        this.QuickOpenSearchBox = new TextBox();
        this.QuickOpenSearchBox.PlaceholderText = "Type to search assets, entities, or >commands...";
        this.QuickOpenSearchBox.Height = 28.0f;
        this.QuickOpenSearchBox.FontSize = 12.5f;
        this.QuickOpenSearchBox.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        UIElement.SetGridRow(this.QuickOpenSearchBox, 1);
        this.QuickOpenSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.RebuildQuickOpenResults();
        };
        this.QuickOpenSearchBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Enter) {
                self.HostExecuteTopQuickOpenResult();
                e.Handled = true;
            } else if (e.Key == KeyCode.Escape) {
                self.HostCloseQuickOpen();
                e.Handled = true;
            }
        };

        var resultsScroll = new ScrollViewer();
        UIElement.SetGridRow(resultsScroll, 2);
        this.QuickOpenResultsList = new StackPanel();
        this.QuickOpenResultsList.Orientation = Orientation.Vertical;
        this.QuickOpenResultsList.Spacing = 3.0f;
        resultsScroll.Content = this.QuickOpenResultsList;

        layout.AddChild(hdrRow);
        layout.AddChild(this.QuickOpenSearchBox);
        layout.AddChild(resultsScroll);
        card.Child = layout;
        this.QuickOpenPopup.Child = card;
    }

    private void BuildProjectHubModal() {
        var self = this;
        this.ProjectHubPopup = new Popup();
        this.ProjectHubPopup.PlacementTarget = this.LayoutRoot;
        this.ProjectHubPopup.Placement = "Bottom";
        this.ProjectHubPopup.HorizontalOffset = 260.0f;
        this.ProjectHubPopup.VerticalOffset = -560.0f;
        this.ProjectHubPopup.StaysOpen = false;

        var card = new Border();
        card.Background = new SolidColorBrush("#FF0F172A");
        card.BorderBrush = new SolidColorBrush("#FF38BDF8");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(12.0f);
        card.Width = 560.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("26,Auto,Auto,170");
        layout.RowSpacing = 8.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        var hdrTxt = new TextBlock("Project Hub — Recent Projects & Templates");
        hdrTxt.FontSize = 13.0f;
        hdrTxt.FontWeight = "Bold";
        hdrTxt.Foreground = new SolidColorBrush("#FF38BDF8");
        hdrTxt.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(hdrTxt, 0);
        var closeBtn = this.MakeTinyButton("X", "Close Project Hub (Esc)", "#FF1E293B", "#FFE2E8F0", "");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectHub(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(hdrTxt);
        hdrRow.AddChild(closeBtn);

        var createStack = new StackPanel();
        createStack.Orientation = Orientation.Vertical;
        createStack.Spacing = 5.0f;
        UIElement.SetGridRow(createStack, 1);
        var newLbl = new TextBlock("Create New Project from Template:");
        newLbl.FontSize = 11.5f;
        newLbl.FontWeight = "Bold";
        newLbl.Foreground = new SolidColorBrush("#FFE2E8F0");
        var nameRow = new StackPanel();
        nameRow.Orientation = Orientation.Horizontal;
        nameRow.Spacing = 6.0f;
        this.HubProjectNameBox = new TextBox();
        this.HubProjectNameBox.PlaceholderText = "Project Name (e.g. MyAeroGame)";
        this.HubProjectNameBox.Text = "MyAeroGame";
        this.HubProjectNameBox.Width = 220.0f;
        this.HubProjectNameBox.Height = 24.0f;
        this.HubProjectNameBox.FontSize = 11.5f;
        this.HubProjectDirBox = new TextBox();
        this.HubProjectDirBox.PlaceholderText = "Optional target folder path...";
        this.HubProjectDirBox.Width = 290.0f;
        this.HubProjectDirBox.Height = 24.0f;
        this.HubProjectDirBox.FontSize = 11.5f;
        nameRow.AddChild(this.HubProjectNameBox);
        nameRow.AddChild(this.HubProjectDirBox);

        var tplBtns = new StackPanel();
        tplBtns.Orientation = Orientation.Horizontal;
        tplBtns.Spacing = 6.0f;
        var btnBlank = this.MakeMiniButton("Blank", "Create Blank Project", "#FF1E293B", "#FFE2E8F0", "");
        btnBlank.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate("hub_create_blank"); };
        var btn2D = this.MakeMiniButton("Platformer 2D", "Create 2D Platformer Template Project", "#FF0F766E", "#FFFFFFFF", "");
        btn2D.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate("hub_create_platformer2d"); };
        var btn3D = this.MakeMiniButton("Action 3D", "Create 3D Action Template Project", "#FF1D4ED8", "#FFFFFFFF", "");
        btn3D.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate("hub_create_action3d"); };
        var btnUi = this.MakeMiniButton("UI App", "Create AeroGUI2 UI App Template Project", "#FF7C3AED", "#FFFFFFFF", "");
        btnUi.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate("hub_create_uiapp"); };
        tplBtns.AddChild(btnBlank);
        tplBtns.AddChild(btn2D);
        tplBtns.AddChild(btn3D);
        tplBtns.AddChild(btnUi);
        createStack.AddChild(newLbl);
        createStack.AddChild(nameRow);
        createStack.AddChild(tplBtns);

        var recLbl = new TextBlock("Recent Projects:");
        recLbl.FontSize = 11.5f;
        recLbl.FontWeight = "Bold";
        recLbl.Foreground = new SolidColorBrush("#FF94A3B8");
        UIElement.SetGridRow(recLbl, 2);

        var recScroll = new ScrollViewer();
        UIElement.SetGridRow(recScroll, 3);
        this.ProjectHubRecentList = new StackPanel();
        this.ProjectHubRecentList.Orientation = Orientation.Vertical;
        this.ProjectHubRecentList.Spacing = 4.0f;
        recScroll.Content = this.ProjectHubRecentList;

        layout.AddChild(hdrRow);
        layout.AddChild(createStack);
        layout.AddChild(recLbl);
        layout.AddChild(recScroll);
        card.Child = layout;
        this.ProjectHubPopup.Child = card;
    }

    public void TriggerHubCreate(string cmd) {
        this.PendingProjectName = (this.HubProjectNameBox != null && this.HubProjectNameBox.Text != null) ? this.HubProjectNameBox.Text.Trim() : "MyAeroGame";
        this.PendingProjectDir = (this.HubProjectDirBox != null && this.HubProjectDirBox.Text != null) ? this.HubProjectDirBox.Text.Trim() : "";
        this.EnqueueCommand(cmd);
    }

    private void BuildProjectSettingsModal() {
        var self = this;
        this.ProjectSettingsPopup = new Popup();
        this.ProjectSettingsPopup.PlacementTarget = this.LayoutRoot;
        this.ProjectSettingsPopup.Placement = "Bottom";
        this.ProjectSettingsPopup.HorizontalOffset = 240.0f;
        this.ProjectSettingsPopup.VerticalOffset = -570.0f;
        this.ProjectSettingsPopup.StaysOpen = false;

        var card = new Border();
        card.Background = new SolidColorBrush("#FF0F172A");
        card.BorderBrush = new SolidColorBrush("#FF10B981");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(12.0f);
        card.Width = 580.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("26,Auto,160,30");
        layout.RowSpacing = 8.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        var hdrTxt = new TextBlock("Project Settings (project.aeroproj)");
        hdrTxt.FontSize = 13.0f;
        hdrTxt.FontWeight = "Bold";
        hdrTxt.Foreground = new SolidColorBrush("#FF34D399");
        hdrTxt.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(hdrTxt, 0);
        var closeBtn = this.MakeTinyButton("X", "Close Project Settings (Esc)", "#FF1E293B", "#FFE2E8F0", "");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectSettings(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(hdrTxt);
        hdrRow.AddChild(closeBtn);

        var genStack = new StackPanel();
        genStack.Orientation = Orientation.Vertical;
        genStack.Spacing = 5.0f;
        UIElement.SetGridRow(genStack, 1);

        var r1 = new StackPanel();
        r1.Orientation = Orientation.Horizontal;
        r1.Spacing = 8.0f;
        var lName = new TextBlock("Project Name:"); lName.FontSize = 11.5f; lName.Width = 110.0f; lName.Foreground = new SolidColorBrush("#FFCBD5E1"); lName.VerticalAlignment = VerticalAlignment.Center;
        this.ProjSettingsNameBox = new TextBox();
        this.ProjSettingsNameBox.Width = 220.0f;
        this.ProjSettingsNameBox.Height = 24.0f;
        this.ProjSettingsNameBox.FontSize = 11.5f;
        r1.AddChild(lName);
        r1.AddChild(this.ProjSettingsNameBox);

        var r2 = new StackPanel();
        r2.Orientation = Orientation.Horizontal;
        r2.Spacing = 8.0f;
        var lScene = new TextBlock("Startup Scene:"); lScene.FontSize = 11.5f; lScene.Width = 110.0f; lScene.Foreground = new SolidColorBrush("#FFCBD5E1"); lScene.VerticalAlignment = VerticalAlignment.Center;
        this.ProjSettingsStartupSceneBox = new TextBox();
        this.ProjSettingsStartupSceneBox.Width = 300.0f;
        this.ProjSettingsStartupSceneBox.Height = 24.0f;
        this.ProjSettingsStartupSceneBox.FontSize = 11.5f;
        r2.AddChild(lScene);
        r2.AddChild(this.ProjSettingsStartupSceneBox);

        var r3 = new StackPanel();
        r3.Orientation = Orientation.Horizontal;
        r3.Spacing = 8.0f;
        this.ProjSettingsOfpaToggle = this.MakeMiniButton("Text-OFPA Shards: OFF", "Save Scenes as One-File-Per-Actor Shards (entities/<id>.aent)", "#FF1E293B", "#FFE2E8F0", "");
        this.ProjSettingsOfpaToggle.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsOfpaEnabled = !self._projSettingsOfpaEnabled;
            self.UpdateOfpaToggleVisual();
        };
        r3.AddChild(this.ProjSettingsOfpaToggle);

        genStack.AddChild(r1);
        genStack.AddChild(r2);
        genStack.AddChild(r3);

        var cols = new Grid();
        cols.SetColumnDefinitions("*,*");
        cols.ColumnSpacing = 8.0f;
        UIElement.SetGridRow(cols, 2);

        var inCard = new Border();
        inCard.Background = new SolidColorBrush("#FF0B1120");
        inCard.BorderBrush = new SolidColorBrush("#FF1E293B");
        inCard.BorderThickness = new Thickness(1.0f);
        inCard.Padding = new Thickness(6.0f);
        UIElement.SetGridColumn(inCard, 0);
        var inScroll = new ScrollViewer();
        this.ProjSettingsInputList = new StackPanel();
        this.ProjSettingsInputList.Orientation = Orientation.Vertical;
        this.ProjSettingsInputList.Spacing = 3.0f;
        inScroll.Content = this.ProjSettingsInputList;
        inCard.Child = inScroll;

        var physCard = new Border();
        physCard.Background = new SolidColorBrush("#FF0B1120");
        physCard.BorderBrush = new SolidColorBrush("#FF1E293B");
        physCard.BorderThickness = new Thickness(1.0f);
        physCard.Padding = new Thickness(6.0f);
        UIElement.SetGridColumn(physCard, 1);
        var physScroll = new ScrollViewer();
        this.ProjSettingsPhysicsLayersList = new StackPanel();
        this.ProjSettingsPhysicsLayersList.Orientation = Orientation.Vertical;
        this.ProjSettingsPhysicsLayersList.Spacing = 3.0f;
        physScroll.Content = this.ProjSettingsPhysicsLayersList;
        physCard.Child = physScroll;

        cols.AddChild(inCard);
        cols.AddChild(physCard);

        var footBar = new StackPanel();
        footBar.Orientation = Orientation.Horizontal;
        footBar.Spacing = 8.0f;
        UIElement.SetGridRow(footBar, 3);
        var saveBtn = this.MakeMiniButton("Save project.aeroproj", "Save Project Settings to project.aeroproj", "#FF0F766E", "#FFFFFFFF", "");
        saveBtn.Click += (object s, RoutedEventArgs e) => {
            self.PendingProjectName = self.ProjSettingsNameBox.Text == null ? "" : self.ProjSettingsNameBox.Text.Trim();
            self.PendingStartupScene = self.ProjSettingsStartupSceneBox.Text == null ? "" : self.ProjSettingsStartupSceneBox.Text.Trim();
            self.PendingUseOfpa = self._projSettingsOfpaEnabled;
            self.EnqueueCommand("save_project_settings");
        };
        var doneBtn = this.MakeMiniButton("Close", "Close Settings Dialog", "#FF1E293B", "#FFE2E8F0", "");
        doneBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectSettings(); };
        footBar.AddChild(saveBtn);
        footBar.AddChild(doneBtn);

        layout.AddChild(hdrRow);
        layout.AddChild(genStack);
        layout.AddChild(cols);
        layout.AddChild(footBar);
        card.Child = layout;
        this.ProjectSettingsPopup.Child = card;
    }

    public void UpdateOfpaToggleVisual() {
        if (this.ProjSettingsOfpaToggle == null) { return; }
        this.ProjSettingsOfpaToggle.SetContent(this._projSettingsOfpaEnabled ? "Text-OFPA Shards: ON" : "Text-OFPA Shards: OFF");
        this.ProjSettingsOfpaToggle.Background = new SolidColorBrush(this._projSettingsOfpaEnabled ? "#FF0F766E" : "#FF1E293B");
        this.ProjSettingsOfpaToggle.Foreground = new SolidColorBrush("#FFFFFFFF");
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

    public void RefreshLocalizedDynamicUi() {
        this.BuildTopMenuBar();
        this.BuildOutlinerContextMenu();
        if (this.OutlinerTree != null) { this.OutlinerTree.ContextMenu = this.OutlinerContextMenu; }

        this.ApplyLocButton(this._btnAddCube, "BtnAddCube", "+Cube", "TipAddCube", "Create New 3D Cube Entity");
        this.ApplyLocButton(this._btnAddSprite, "BtnAddSprite", "+Sprite", "TipAddSprite", "Create New 2D Sprite Entity");
        this.ApplyLocButton(this._btnDupEnt, "BtnDup", "Dup", "TipDup", "Duplicate Selected Entity (Ctrl+D)");
        this.ApplyLocButton(this._btnDelEnt, "BtnDel", "Del", "TipDel", "Delete Selected Entity (Delete)");
        this.ApplyLocButton(this._btnReparentEnt, "BtnReparent", "Parent", "TipReparent", "Reparent Selected Entities");
        this.ApplyLocButton(this._btnExtractPrefab, "BtnExtractPrefab", "Prefab", "TipExtractPrefab", "Extract Selected Subtree into a Reusable Prefab");
        this.ApplyLocButton(this._btnNewScript, "BtnNewScript", "+Script", "TipNewScript", "Create New RealScript (.rs) Asset");
        this.ApplyLocButton(this._btnNewScene, "BtnNewScene", "+Scene", "TipNewScene", "Create New Scene (.ascene) Asset");
        this.ApplyLocButton(this._btnNewMaterial, "BtnNewMaterial", "+Mat", "TipNewMaterial", "Create New Material (.amat) Asset");
        this.ApplyLocButton(this._btnNewSequencer, "BtnNewSequencer", "+Seq", "TipNewSequencer", "Create New Sequencer Clip (.aseq) Asset");
        this.ApplyLocButton(this._btnAssetRefresh, "BtnRefresh", "Refresh", "TipRefresh", "Rescan Project Assets Folder");
        this.ApplyLocButton(this._btnExitIsolation, "BtnExitIsolation", "Exit Isolation", "TipExitIsolation", "Exit Prefab Isolation & Return to Active Scene");
        this.ApplyLocButton(this._btnProfCapture, "BtnCapture", "Capture", "TipCapture", "Capture World State Snapshot Now");
        this.ApplyLocButton(this._btnProfPrev, "BtnRewindPrev", "<< Rewind", "TipRewindPrev", "Rewind to Previous Snapshot");
        this.ApplyLocButton(this._btnProfLatest, "BtnRewindLatest", "Latest", "TipRewindLatest", "Jump to Latest Captured Snapshot");
        this.ApplyLocButton(this._btnProfClear, "BtnClear", "Clear", "TipClear", "Clear All Recorded Rewind Snapshots");
        this.ApplyLocButton(this._btnProfSetBaseline, "BtnSetBaselineA", "Set Baseline A", "TipSetBaselineA", "Pin Current RSBS Snapshot as Diff Baseline A");
        this.ApplyLocButton(this._btnProfDiff, "BtnDiffSnapshots", "Diff A -> Cur", "TipDiffSnapshots", "Compare RSBS Snapshot A Against Current Snapshot");
        this.ApplyLocButton(this._btnDbgContinue, "BtnDbgContinue", "Continue", "TipDbgContinue", "Resume Script Execution");
        this.ApplyLocButton(this._btnDbgPause, "BtnDbgPause", "Pause", "TipDbgPause", "Break / Pause Execution");
        this.ApplyLocButton(this._btnDbgStepOver, "BtnDbgStepOver", "Step Over", "TipDbgStepOver", "Step Over Next Line");
        this.ApplyLocButton(this._btnDbgStepInto, "BtnDbgStepInto", "Step Into", "TipDbgStepInto", "Step Into Function Call");
        this.ApplyLocButton(this._btnDbgStepOut, "BtnDbgStepOut", "Step Out", "TipDbgStepOut", "Step Out of Current Frame");
        this.ApplyLocButton(this._btnDbgEval, "BtnDbgEval", "Evaluate", "TipDbgEval", "Evaluate Watch Expression");
        this.ApplyLocButton(this._btnSeqPlay, "BtnSeqPlay", "Seq Play", "TipSeqPlay", "Play Sequencer Timeline");
        this.ApplyLocButton(this._btnSeqPause, "BtnSeqPause", "Seq Pause", "TipSeqPause", "Pause Sequencer Timeline");
        this.ApplyLocButton(this._btnSeqStop, "BtnSeqStop", "Seq Stop", "TipSeqStop", "Stop Sequencer & Rewind to Start");
        this.ApplyLocButton(this._btnSeqAddKey, "BtnSeqAddKey", "+Key Pos.X", "TipSeqAddKey", "Insert Transform Position.X Keyframe at Current Time");
        this.ApplyLocButton(this._btnSeqAutoKey, "BtnSeqAutoKey", "Auto-Key", "TipSeqAutoKey", "Toggle Auto-Key Recording on Property Edits");
        this.ApplyLocButton(this._btnSeqAddEvent, "BtnSeqAddEvent", "+Event", "TipSeqAddEvent", "Insert Script Event Key at Current Time");
        this.ApplyLocButton(this._btnSeqSave, "BtnSeqSave", "Save .aseq", "TipSeqSave", "Save Active Sequencer Clip (.aseq)");
        this.ApplyLocButton(this._btnGraphAddNode, "BtnGraphAddNode", "+Node", "TipGraphAddNode", "Add Node to Active Visual Graph");
        this.ApplyLocButton(this._btnGraphConnect, "BtnGraphConnect", "Connect", "TipGraphConnect", "Connect Visual Graph Nodes");
        this.ApplyLocButton(this._btnGraphDelNode, "BtnGraphDelNode", "Del Node", "TipGraphDelNode", "Remove Selected Visual Graph Node");
        this.ApplyLocButton(this._btnGraphSaveCompile, "BtnGraphSaveCompile", "Save & Compile", "TipGraphSaveCompile", "Save .agraph and Compile Output");
        this.ApplyLocButton(this._btnTmOff, "BtnTmOff", "Off", "TipTmOff", "Disable 2D Tilemap Paint Tool");
        this.ApplyLocButton(this._btnTmBrush, "BtnTmBrush", "Brush", "TipTmBrush", "2D Tilemap Brush Paint Mode");
        this.ApplyLocButton(this._btnTmEraser, "BtnTmEraser", "Eraser", "TipTmEraser", "2D Tilemap Eraser Mode");
        this.ApplyLocButton(this._btnTmRect, "BtnTmRect", "Rect", "TipTmRect", "2D Tilemap Rectangle Fill Mode");
        this.ApplyLocButton(this._btnTmFlood, "BtnTmFlood", "Flood", "TipTmFlood", "2D Tilemap Flood Fill Mode");
        this.ApplyLocButton(this._btnXamlAddButton, "BtnXamlAddButton", "+Button", "TipXamlAddButton", "Insert Button Control into Active XAML");
        this.ApplyLocButton(this._btnXamlAddTextBlock, "BtnXamlAddTextBlock", "+TextBlock", "TipXamlAddTextBlock", "Insert TextBlock Control into Active XAML");
        this.ApplyLocButton(this._btnXamlAddStackPanel, "BtnXamlAddStackPanel", "+StackPanel", "TipXamlAddStackPanel", "Insert StackPanel Container into Active XAML");
        this.ApplyLocButton(this._btnXamlAddSlider, "BtnXamlAddSlider", "+Slider", "TipXamlAddSlider", "Insert Slider Control into Active XAML");
        this.ApplyLocButton(this._btnXamlAddCheckBox, "BtnXamlAddCheckBox", "+CheckBox", "TipXamlAddCheckBox", "Insert CheckBox Control into Active XAML");
        this.ApplyLocButton(this._btnXamlSave, "MenuSaveXaml", "Save XAML", "TipXamlSave", "Save Active XAML Document to Disk");
        this.ApplyLocButton(this._btnPrefabApply, "BtnApplyAll", "Apply All", "TipApplyAll", "Apply All Prefab Instance Overrides Back to Source Prefab");
        this.ApplyLocButton(this._btnPrefabRevert, "BtnRevertAll", "Revert All", "TipRevertAll", "Revert All Overrides on This Prefab Instance");
        this.ApplyLocButton(this._btnPrefabOpen, "BtnOpenPrefab", "Open Prefab", "TipOpenPrefab", "Open Source Prefab in Isolation Stage");
        this.ApplyLocButton(this._btnAddComponent, "BtnAddComponent", "+ Component", "TipAddComponent", "Add or Remove Built-In Engine Components");
        this.ApplyLocButton(this._btnAttachScript, "BtnAttachScript", "+ Script", "TipAttachScript", "Attach or Detach RealScript Components");
        this.ApplyLocButton(this._btnCodeComplete, "BtnComplete", "Complete", "TipComplete", "Trigger IntelliSense Completion (Ctrl+Space)");
        this.ApplyLocButton(this._btnCodeFormat, "BtnFormat", "Format", "TipFormat", "Format Active Script (Shift+Alt+F)");
        this.ApplyLocButton(this._btnVpGrid, "BtnGrid", "Grid", "TipGrid", "Toggle Scene Viewport World Grid");
        this.ApplyLocButton(this._btnVpColliders2D, "BtnColliders2D", "2D Colliders", "TipColliders2D", "Toggle 2D Collider Gizmo Overlays");
        this.ApplyLocButton(this._btnVpCollidersAll, "BtnCollidersAll", "Colliders", "TipCollidersAll", "Toggle 2D & 3D Collider Wireframes");
        this.ApplyLocButton(this._btnVpCamGizmos, "BtnCamGizmos", "Cams", "TipCamGizmos", "Toggle Camera Frustum Gizmos");
        this.ApplyLocButton(this._btnVpLightGizmos, "BtnLightGizmos", "Lights", "TipLightGizmos", "Toggle Light Gizmos");
        this.ApplyLocButton(this._btnVpSpace, this._localGizmoSpace ? "BtnSpaceLocal" : "BtnSpaceWorld", this._localGizmoSpace ? "Local" : "World", "TipGizmoSpace", "Toggle World / Local Transform Gizmo Space (X)");
        this.ApplyLocButton(this._btnConCollapse, "BtnCollapse", "Collapse", "TipCollapse", "Collapse Identical Console Entries");
        this.ApplyLocButton(this._btnConClear, "BtnClear", "Clear", "TipClear", "Clear Console Log");

        if (this._btnCatAll != null) { this._btnCatAll.SetContent(this.LocText("FilterAll", "All")); }
        if (this._btnCatScenes != null) { this._btnCatScenes.SetContent(this.LocText("FilterScenes", "Scenes")); }
        if (this._btnCatPrefabs != null) { this._btnCatPrefabs.SetContent(this.LocText("FilterPrefabs", "Prefabs")); }
        if (this._btnCatScripts != null) { this._btnCatScripts.SetContent(this.LocText("FilterScripts", "Scripts")); }
        if (this._btnCatXaml != null) { this._btnCatXaml.SetContent(this.LocText("FilterXaml", "XAML")); }
        if (this._btnCatGraphs != null) { this._btnCatGraphs.SetContent(this.LocText("FilterGraphs", "Graphs")); }
        if (this._btnCatMaterials != null) { this._btnCatMaterials.SetContent(this.LocText("FilterMaterials", "Materials")); }
        if (this._btnCatSeqs != null) { this._btnCatSeqs.SetContent(this.LocText("FilterSeqs", "Seqs")); }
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

        this.RefreshDockGroupTabHeaders(DockZone.Left);
        this.RefreshDockGroupTabHeaders(DockZone.Center);
        this.RefreshDockGroupTabHeaders(DockZone.Right);
        this.RefreshDockGroupTabHeaders(DockZone.Bottom);
        this.RebuildAssetRows();
        this.RebuildConsoleRows();
    }

    public void OnLanguageSwitched(bool notifyHost) {
        if (this._vm != null && this._vm.SelectedLanguage != null) {
            this.ActiveLanguageCode = this._vm.SelectedLanguage.Code;
        }
        BindingEngine.Flush();
        this.RefreshLocalizedDynamicUi();
        if (notifyHost) {
            this.EnqueueCommand("language_changed");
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

    public void EnqueueCommand(string cmd) {
        this.PendingCommand = cmd;
        this.CommandSeq = this.CommandSeq + 1;
    }

    public void RequestSaveScript() {
        this.PendingTextPayload = this.CodeWorkbench.Text;
        this.EnqueueCommand("save_hotreload");
    }

    public void RequestSaveXaml() {
        this.PendingXamlPayload = this.XamlCodeWorkbench.Text;
        this.PendingTextPayload = this.XamlCodeWorkbench.Text;
        this.EnqueueCommand("save_xaml");
    }

    public void RequestSaveAll() {
        this.PendingTextPayload = this.CodeWorkbench.Text;
        this.PendingXamlPayload = this.XamlCodeWorkbench.Text;
        this.EnqueueCommand("save_all");
    }

    public void RequestCodeComplete() {
        this.PendingCodeLine = this.CodeWorkbench.CaretLine;
        this.PendingCodeCol = this.CodeWorkbench.CaretColumn;
        this.PendingTextPayload = this.CodeWorkbench.Text;
        this.EnqueueCommand("code_complete");
    }

    public void RequestCodeFormat() {
        this.PendingTextPayload = this.CodeWorkbench.Text;
        this.EnqueueCommand("code_format");
    }

    public void UpdateCodeCaretStatus() {
        if (this.CodeHoverStatusText != null && this.CodeWorkbench != null) {
            int ln = this.CodeWorkbench.CaretLine + 1;
            int col = this.CodeWorkbench.CaretColumn + 1;
            this.CodeHoverStatusText.Text = "Ln " + EditorMath.IntToStr(ln) + ", Col " + EditorMath.IntToStr(col) + " | Ctrl+Space: Complete | Shift+Alt+F: Format";
        }
    }

    public void OnCodeWorkbenchKeyDown(KeyEventArgs e) {
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
        if (ctrl && e.Key == KeyCode.Space) {
            this.RequestCodeComplete();
            e.Handled = true;
            return;
        }
        if (shift && alt && e.Key == KeyCode.F) {
            this.RequestCodeFormat();
            e.Handled = true;
            return;
        }
    }

    public void OnCodeWorkbenchMouseMove(MouseEventArgs e) {
        if (this.CodeWorkbench == null || this.CodeWorkbench.LineCount() <= 0) { return; }
        float lx = ParseUtil.IsValidHandle(this.CodeWorkbench.__nativeHandle)
            ? Visual_ScreenToLocal(this.CodeWorkbench.__nativeHandle, e.X, e.Y, 0) : e.X;
        float ly = ParseUtil.IsValidHandle(this.CodeWorkbench.__nativeHandle)
            ? Visual_ScreenToLocal(this.CodeWorkbench.__nativeHandle, e.X, e.Y, 1) : e.Y;
        if (lx < 50.0f) { return; }
        int line = this.CodeWorkbench.ScrollFirstLine + (int)((ly - 4.0f) / 19.0f);
        line = EditorMath.Clampi(line, 0, this.CodeWorkbench.LineCount() - 1);
        int col = (int)((lx - 58.0f) / 7.2f);
        if (col < 0) { col = 0; }
        int dCol = col - this._lastHoverCol;
        if (dCol < 0) { dCol = -dCol; }
        if (line != this._lastHoverLine || dCol >= 3) {
            this._lastHoverLine = line;
            this._lastHoverCol = col;
            this.PendingCodeLine = line;
            this.PendingCodeCol = col;
            this.EnqueueCommand("code_hover");
        }
    }

    public void OnViewportPointerDown(ViewportInputEventArgs e) {
        this.LastViewportClickX = e.NormalizedX;
        this.LastViewportClickY = e.NormalizedY;
        this.ViewportPointerX = e.NormalizedX;
        this.ViewportPointerY = e.NormalizedY;
        this.ViewportButton = e.Button;
        this.ViewportModifiers = e.Modifiers;
        if (e.Button == 1) {
            this._viewportRightDown = true;
        }
        this.EnqueueCommand("viewport_pointer_down");
    }

    public void OnViewportPointerMove(ViewportInputEventArgs e) {
        this.ViewportPointerX = e.NormalizedX;
        this.ViewportPointerY = e.NormalizedY;
        this.ViewportModifiers = e.Modifiers;
        this.EnqueueCommand("viewport_pointer_move");
    }

    public void OnViewportPointerUp(ViewportInputEventArgs e) {
        this.ViewportPointerX = e.NormalizedX;
        this.ViewportPointerY = e.NormalizedY;
        this.ViewportButton = e.Button;
        this.ViewportModifiers = e.Modifiers;
        if (e.Button == 1) {
            this._viewportRightDown = false;
        }
        this.EnqueueCommand("viewport_pointer_up");
    }

    public void OnViewportWheel(ViewportInputEventArgs e) {
        this.ViewportPointerX = e.NormalizedX;
        this.ViewportPointerY = e.NormalizedY;
        this.ViewportWheelDelta = e.WheelDelta;
        this.ViewportModifiers = e.Modifiers;
        this.EnqueueCommand("viewport_wheel");
    }

    private int KeyCodeToAeroInt(KeyCode key) {
        if (key == KeyCode.Tab) { return 1; }
        if (key == KeyCode.Enter) { return 2; }
        if (key == KeyCode.Space) { return 3; }
        if (key == KeyCode.Escape) { return 4; }
        if (key == KeyCode.Left) { return 7; }
        if (key == KeyCode.Right) { return 8; }
        if (key == KeyCode.Up) { return 9; }
        if (key == KeyCode.Down) { return 10; }
        if (key == KeyCode.A) { return 15; }
        if (key == KeyCode.B) { return 16; }
        if (key == KeyCode.C) { return 17; }
        if (key == KeyCode.D) { return 18; }
        if (key == KeyCode.E) { return 19; }
        if (key == KeyCode.F) { return 20; }
        if (key == KeyCode.G) { return 21; }
        if (key == KeyCode.H) { return 22; }
        if (key == KeyCode.I) { return 23; }
        if (key == KeyCode.J) { return 24; }
        if (key == KeyCode.K) { return 25; }
        if (key == KeyCode.L) { return 26; }
        if (key == KeyCode.M) { return 27; }
        if (key == KeyCode.N) { return 28; }
        if (key == KeyCode.O) { return 29; }
        if (key == KeyCode.P) { return 30; }
        if (key == KeyCode.Q) { return 31; }
        if (key == KeyCode.R) { return 32; }
        if (key == KeyCode.S) { return 33; }
        if (key == KeyCode.T) { return 34; }
        if (key == KeyCode.U) { return 35; }
        if (key == KeyCode.V) { return 36; }
        if (key == KeyCode.W) { return 37; }
        if (key == KeyCode.X) { return 38; }
        if (key == KeyCode.Y) { return 39; }
        if (key == KeyCode.Z) { return 40; }
        if (key == KeyCode.D0) { return 41; }
        if (key == KeyCode.D1) { return 42; }
        if (key == KeyCode.D2) { return 43; }
        if (key == KeyCode.D3) { return 44; }
        if (key == KeyCode.D4) { return 45; }
        if (key == KeyCode.D5) { return 46; }
        if (key == KeyCode.D6) { return 47; }
        if (key == KeyCode.D7) { return 48; }
        if (key == KeyCode.D8) { return 49; }
        if (key == KeyCode.D9) { return 50; }
        return 0;
    }

    private string MapKeyToGameAction(KeyCode key) {
        if (key == KeyCode.W || key == KeyCode.Up) { return "MoveUp"; }
        if (key == KeyCode.S || key == KeyCode.Down) { return "MoveDown"; }
        if (key == KeyCode.A || key == KeyCode.Left) { return "MoveLeft"; }
        if (key == KeyCode.D || key == KeyCode.Right) { return "MoveRight"; }
        if (key == KeyCode.Space) { return "Jump"; }
        return "";
    }

    public void OnGameViewportKey(KeyEventArgs e, bool isDown) {
        int kc = this.KeyCodeToAeroInt(e.Key);
        string act = this.MapKeyToGameAction(e.Key);
        if (kc == 0 && act.Length == 0) { return; }
        this.PendingInputKeyCode = kc;
        this.PendingInputAction = act;
        this.EnqueueCommand(isDown ? "game_input_down" : "game_input_up");
        e.Handled = true;
    }

    public void OnCodeBreakpointsChanged() {
        if (this.CodeWorkbench == null) { return; }
        string acc = "";
        int cnt = this.CodeWorkbench.LineCount();
        for (int ln = 1; ln <= cnt; ln += 1) {
            if (this.CodeWorkbench.HasBreakpoint(ln)) {
                if (acc.Length > 0) { acc = acc + ","; }
                acc = acc + EditorMath.IntToStr(ln);
            }
        }
        this.PendingBreakpointLines = acc;
        this.EnqueueCommand("dbg_sync_breakpoints");
    }

    public void OnShellPreviewKeyDown(KeyEventArgs e) {
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());

        if (e.Key == KeyCode.Escape) {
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
        }
        if (ctrl && e.Key == KeyCode.P) {
            this.HostOpenQuickOpen(shift);
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.Z) {
            this.EnqueueCommand(shift ? "redo" : "undo");
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.Y) {
            this.EnqueueCommand("redo");
            e.Handled = true;
            return;
        }
        if (ctrl && e.Key == KeyCode.S) {
            this.RequestSaveAll();
            e.Handled = true;
            return;
        }
        if (shift && alt && e.Key == KeyCode.F) {
            this.RequestCodeFormat();
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.F5) {
            this.EnqueueCommand("toggle_play");
            e.Handled = true;
            return;
        }
    }

    public void OnViewportKeyDown(KeyEventArgs e) {
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        if (this._viewportRightDown) {
            if (e.Key == KeyCode.W) { this.EnqueueCommand("cam_fly_fwd"); e.Handled = true; return; }
            if (e.Key == KeyCode.S) { this.EnqueueCommand("cam_fly_back"); e.Handled = true; return; }
            if (e.Key == KeyCode.A) { this.EnqueueCommand("cam_fly_left"); e.Handled = true; return; }
            if (e.Key == KeyCode.D) { this.EnqueueCommand("cam_fly_right"); e.Handled = true; return; }
            if (e.Key == KeyCode.E) { this.EnqueueCommand("cam_fly_up"); e.Handled = true; return; }
            if (e.Key == KeyCode.Q) { this.EnqueueCommand("cam_fly_down"); e.Handled = true; return; }
        }
        if (ctrl && e.Key == KeyCode.D) { this.EnqueueCommand("duplicate_entity"); e.Handled = true; return; }
        if (e.Key == KeyCode.W) { this.EnqueueCommand("gizmo_translate"); e.Handled = true; return; }
        if (e.Key == KeyCode.E) { this.EnqueueCommand("gizmo_rotate"); e.Handled = true; return; }
        if (e.Key == KeyCode.R) { this.EnqueueCommand("gizmo_scale"); e.Handled = true; return; }
        if (e.Key == KeyCode.X) { this.EnqueueCommand("toggle_gizmo_space"); e.Handled = true; return; }
        if (e.Key == KeyCode.G) { this.EnqueueCommand("gizmo_toggle_snap"); e.Handled = true; return; }
        if (e.Key == KeyCode.F) { this.EnqueueCommand("focus_selected"); e.Handled = true; return; }
        if (e.Key == KeyCode.Delete) { this.EnqueueCommand("delete_entity"); e.Handled = true; return; }
        if (e.Key == KeyCode.Up) { this.EnqueueCommand("cam_fly_fwd"); e.Handled = true; return; }
        if (e.Key == KeyCode.Down) { this.EnqueueCommand("cam_fly_back"); e.Handled = true; return; }
        if (e.Key == KeyCode.Left) { this.EnqueueCommand("cam_fly_left"); e.Handled = true; return; }
        if (e.Key == KeyCode.Right) { this.EnqueueCommand("cam_fly_right"); e.Handled = true; return; }
    }

    public void OnInspectorEdited(ValueEditLifecycleEventArgs e) {
        this.PendingPropPath = e.PropertyPath;
        this.PendingFloatVal = e.NewValue;
        this.PendingBoolVal = e.NewValue > 0.5f;
        this.PendingTextPayload = e.NewText;
        this.PendingEditPhase = 0;
        this.EnqueueCommand("edit_prop");
    }

    public void OnInspectorCommitted(ValueEditLifecycleEventArgs e) {
        this.PendingPropPath = e.PropertyPath;
        this.PendingFloatVal = e.NewValue;
        this.PendingBoolVal = e.NewValue > 0.5f;
        this.PendingTextPayload = e.NewText;
        this.PendingEditPhase = 1;
        this.EnqueueCommand("commit_prop");
    }

    public void OnInspectorRevert(ValueEditLifecycleEventArgs e) {
        this.PendingPropPath = e.PropertyPath;
        this.EnqueueCommand("revert_override");
    }

    public void SelectEntityFromOutliner(int entityId) {
        this.SelectedEntityId = entityId;
        this.PendingEntityId = entityId;
        this.EnqueueCommand("select_entity");
    }

    public void ToggleSelectEntityFromOutliner(int entityId) {
        this.SelectedEntityId = entityId;
        this.PendingEntityId = entityId;
        this.EnqueueCommand("toggle_select_entity");
    }

    // =========================================================================
    // Dock Layout Serialization / Restore (Phase 5.4)
    // =========================================================================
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
            "|bottom=" + this.ActivePaneIdForZone(DockZone.Bottom);
    }

    public bool HostDeserializeFullLayout(string fullSpec) {
        if (fullSpec == null || fullSpec.Length == 0) { return false; }
        string[] parts = fullSpec.Split("|");
        if (parts.Length == 0) { return false; }
        bool ok = this.MainDock.DeserializeLayout(parts[0]);
        for (int i = 1; i < parts.Length; i += 1) {
            string seg = parts[i];
            if (seg.StartsWith("left=")) { string id = seg.Substring(5); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("center=")) { string id = seg.Substring(7); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("right=")) { string id = seg.Substring(6); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
            else if (seg.StartsWith("bottom=")) { string id = seg.Substring(7); if (id.Length > 0) { this.MainDock.ActivatePane(id); } }
        }
        return ok;
    }

    public void HostResetDockLayout() {
        this.MainDock.LeftSplitRatio = 0.22f;
        this.MainDock.RightSplitRatio = 0.74f;
        this.MainDock.BottomSplitRatio = 0.72f;
        this.MainDock.ActivatePane("outliner");
        this.MainDock.ActivatePane("viewport");
        this.MainDock.ActivatePane("inspector");
        this.MainDock.ActivatePane("console");
    }

    public string HostGetActiveCenterPaneId() {
        return this.ActivePaneIdForZone(DockZone.Center);
    }

    // =========================================================================
    // Host -> UI synchronization entry points invoked by StudioWorkbenchSession
    // =========================================================================
    public void HostSetStatusAndMode(string statusMsg, string modeLabel, string viewportBadge) {
        this.StatusText.Text = statusMsg;
        this.ModeBadge.Text = modeLabel;
        this.SceneViewport.OverlayBadgeText = viewportBadge;
    }

    public void HostSetGizmoToolbarState(int mode, bool snapEnabled) {
        this.BtnGizmoMove.Background = new SolidColorBrush(mode == 0 ? "#FF2563EB" : "#FF1E293B");
        this.BtnGizmoRotate.Background = new SolidColorBrush(mode == 1 ? "#FF2563EB" : "#FF1E293B");
        this.BtnGizmoScale.Background = new SolidColorBrush(mode == 2 ? "#FF2563EB" : "#FF1E293B");
        this.BtnGizmoSnap.Background = new SolidColorBrush(snapEnabled ? "#FF0F766E" : "#FF1E293B");
    }

    public void HostSetSceneViewportOverlayState(bool gridOn, bool colliders2DOn, bool localSpace, bool showCameraPip, string camName) {
        this._localGizmoSpace = localSpace;
        if (this._btnVpGrid != null) {
            this._btnVpGrid.Background = new SolidColorBrush(gridOn ? "#FF2563EB" : "#FF1E293B");
        }
        if (this._btnVpColliders2D != null) {
            this._btnVpColliders2D.Background = new SolidColorBrush(colliders2DOn ? "#FF0F766E" : "#FF1E293B");
        }
        if (this._btnVpSpace != null) {
            this._btnVpSpace.Background = new SolidColorBrush(localSpace ? "#FF7C3AED" : "#FF1E293B");
            this._btnVpSpace.SetContent(this.LocText(localSpace ? "BtnSpaceLocal" : "BtnSpaceWorld", localSpace ? "Local" : "World"));
        }
        if (this.CameraPipOverlay != null) {
            this.CameraPipOverlay.Visibility = showCameraPip ? Visibility.Visible : Visibility.Collapsed;
            if (showCameraPip && this.CameraPipTitleText != null) {
                string baseLbl = this.LocText("CameraPipTitle", "Camera Preview");
                this.CameraPipTitleText.Text = (camName != null && camName.Length > 0) ? (baseLbl + ": " + camName) : baseLbl;
            }
        }
    }

    public void HostSetSceneViewportExtendedOverlays(int shadingMode, bool collidersAll, bool cameraGizmos, bool lightGizmos, bool showOriCube) {
        this._shadingMode = shadingMode;
        this._oriCubeVisible = showOriCube;
        if (this._btnVpShading != null) {
            string sLbl = "Lit";
            string sBg = "#FF1D4ED8";
            if (shadingMode == 1) { sLbl = this.LocText("ShadeUnlit", "Unlit"); sBg = "#FF0E7490"; }
            else if (shadingMode == 2) { sLbl = this.LocText("ShadeWireframe", "Wireframe"); sBg = "#FF7C3AED"; }
            else if (shadingMode == 3) { sLbl = this.LocText("ShadeNormals", "Normals"); sBg = "#FF0F766E"; }
            else if (shadingMode == 4) { sLbl = this.LocText("ShadeEntityId", "Entity ID"); sBg = "#FFB45309"; }
            else { sLbl = this.LocText("ShadeLit", "Lit"); }
            this._btnVpShading.SetContent(sLbl);
            this._btnVpShading.Background = new SolidColorBrush(sBg);
        }
        if (this._btnVpCollidersAll != null) {
            this._btnVpCollidersAll.Background = new SolidColorBrush(collidersAll ? "#FF0F766E" : "#FF1E293B");
        }
        if (this._btnVpCamGizmos != null) {
            this._btnVpCamGizmos.Background = new SolidColorBrush(cameraGizmos ? "#FF0284C7" : "#FF1E293B");
        }
        if (this._btnVpLightGizmos != null) {
            this._btnVpLightGizmos.Background = new SolidColorBrush(lightGizmos ? "#FFD97706" : "#FF1E293B");
        }
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    public void HostSetOrientationCubeBasis(
        float r0, float r1, float r2,
        float u0, float u1, float u2,
        float f0, float f1, float f2,
        bool visible) {
        this._oriR0 = r0; this._oriR1 = r1; this._oriR2 = r2;
        this._oriU0 = u0; this._oriU1 = u1; this._oriU2 = u2;
        this._oriF0 = f0; this._oriF1 = f1; this._oriF2 = f2;
        this._oriCubeVisible = visible;
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    public void RenderOrientationCubeOverlay(DrawingContext dc) {
        if (!this._oriCubeVisible || this.SceneViewport == null) { return; }
        float vw = this.SceneViewport.ActualWidth > 120.0f ? this.SceneViewport.ActualWidth : 640.0f;
        float size = 76.0f;
        float margin = 14.0f;
        float left = vw - margin - size;
        float top = margin;
        float cx = left + size * 0.5f;
        float cy = top + size * 0.5f;
        float half = size * 0.34f;

        uint cardBg = ParseUtil.PackArgb(185u, 15u, 23u, 42u);
        uint cardBorder = ParseUtil.PackArgb(210u, 51u, 65u, 85u);
        uint colX = ParseUtil.PackArgb(255u, 244u, 63u, 94u);
        uint colY = ParseUtil.PackArgb(255u, 34u, 197u, 94u);
        uint colZ = ParseUtil.PackArgb(255u, 59u, 130u, 246u);
        uint colWhite = ParseUtil.PackArgb(255u, 248u, 250u, 252u);

        dc.FillRoundedRect(left, top, size, size, 8.0f, 8.0f, cardBg);
        dc.StrokeRoundedRect(left, top, size, size, 8.0f, 8.0f, cardBorder, 1.0f);

        float xx = cx + this._oriR0 * half;
        float xy = cy - this._oriU0 * half;
        float yx = cx + this._oriR1 * half;
        float yy = cy - this._oriU1 * half;
        float zx = cx + this._oriR2 * half;
        float zy = cy - this._oriU2 * half;

        dc.DrawLine(cx, cy, xx, xy, colX, 2.2f);
        dc.DrawLine(cx, cy, yx, yy, colY, 2.2f);
        dc.DrawLine(cx, cy, zx, zy, colZ, 2.2f);

        dc.FillEllipse(xx, xy, 7.0f, 7.0f, colX);
        dc.FillEllipse(yx, yy, 7.0f, 7.0f, colY);
        dc.FillEllipse(zx, zy, 7.0f, 7.0f, colZ);
        dc.DrawText("X", xx - 4.0f, xy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.DrawText("Y", yx - 4.0f, yy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.DrawText("Z", zx - 4.0f, zy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
    }

    public void HostSetGameViewportState(string badgeText, bool isPlaying) {
        this._isPlayMode = isPlaying;
        if (this.GameViewport != null) {
            this.GameViewport.OverlayBadgeText = badgeText == null ? "" : badgeText;
        }
    }

    public void HostSetGameHudXaml(string xamlCode, bool visible) {
        if (this.GameHudOverlayHost == null) { return; }
        if (!visible || xamlCode == null || xamlCode.Length == 0) {
            this.GameHudOverlayHost.Child = null;
            this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
            return;
        }
        UIElement parsed = XamlReader.Parse(xamlCode);
        if (parsed != null) {
            this.GameHudOverlayHost.Child = parsed;
            this.GameHudOverlayHost.Visibility = Visibility.Visible;
        } else {
            this.GameHudOverlayHost.Child = null;
            this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
        }
    }

    public bool GameHudOverlayActive() {
        return this.GameHudOverlayHost != null &&
               this.GameHudOverlayHost.Visibility == Visibility.Visible &&
               this.GameHudOverlayHost.Child != null;
    }

    public void HostSetTearOffState(bool isTornOff) {
        this.BtnTearOff.Background = new SolidColorBrush(isTornOff ? "#FFD97706" : "#FF1E293B");
        this.BtnTearOff.SetResourceReference("Content", isTornOff ? "BtnRedock" : "BtnTearOff");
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

    public void HostSetPendingAssetPath(string p) { this.PendingAssetPath = p == null ? "" : p; }
    public void HostSetPendingSequencerTime(float t) { this.PendingSequencerTime = t; }
    public void HostSetPendingRewindIndex(int idx) { this.PendingRewindIndex = idx; }
    public void HostSetPendingComponentName(string c) { this.PendingComponentName = c == null ? "" : c; }
    public void HostSetPendingCodePos(int line0, int col0) { this.PendingCodeLine = line0; this.PendingCodeCol = col0; }
    public void HostSetPendingReparent(int entityId, int newParentId) { this.PendingEntityId = entityId; this.PendingParentEntityId = newParentId; }
    public void HostSetPendingInputAction(string act) {
        this.PendingInputKeyCode = 0;
        this.PendingInputAction = act == null ? "" : act;
    }
    public void HostSetPendingInputKey(int aeroKeyCode) {
        this.PendingInputAction = "";
        this.PendingInputKeyCode = aeroKeyCode;
    }
    public void HostSetPendingBreakpointLine(int line1Based) { this.PendingBreakpointLine = line1Based; }
    public void HostSetPendingWatchExpr(string expr) {
        this.PendingWatchExpr = expr == null ? "" : expr;
        if (this.DebugWatchBox != null) { this.DebugWatchBox.Text = this.PendingWatchExpr; }
    }
    public void HostSetPendingDapPort(int port) { this.PendingDapPort = port; }
    public void HostSetPendingNewProject(string name, string dir) {
        this.PendingProjectName = name == null ? "" : name;
        this.PendingProjectDir = dir == null ? "" : dir;
        if (this.HubProjectNameBox != null) { this.HubProjectNameBox.Text = this.PendingProjectName; }
        if (this.HubProjectDirBox != null) { this.HubProjectDirBox.Text = this.PendingProjectDir; }
    }
    public void HostSetPendingProjectSettings(string name, string startupScene, bool useOfpa) {
        this.PendingProjectName = name == null ? "" : name;
        this.PendingStartupScene = startupScene == null ? "" : startupScene;
        this.PendingUseOfpa = useOfpa;
        this._projSettingsOfpaEnabled = useOfpa;
        if (this.ProjSettingsNameBox != null) { this.ProjSettingsNameBox.Text = this.PendingProjectName; }
        if (this.ProjSettingsStartupSceneBox != null) { this.ProjSettingsStartupSceneBox.Text = this.PendingStartupScene; }
        this.UpdateOfpaToggleVisual();
    }
    public void HostSetPendingPropertyEdit(string propPath, float fv, bool bv, string txt) {
        this.PendingPropPath = propPath == null ? "" : propPath;
        this.PendingFloatVal = fv;
        this.PendingBoolVal = bv;
        this.PendingTextPayload = txt == null ? "" : txt;
    }
    public void HostSetPendingGraphNode(string kind, string nodeId) {
        this.PendingGraphNodeKind = kind == null ? "" : kind;
        this.PendingGraphNodeId = nodeId == null ? "" : nodeId;
    }
    public void HostSetPendingGraphLink(string fromNode, string fromPin, string toNode, string toPin, string label) {
        this.PendingGraphFromNode = fromNode == null ? "" : fromNode;
        this.PendingGraphFromPin = fromPin == null ? "" : fromPin;
        this.PendingGraphToNode = toNode == null ? "" : toNode;
        this.PendingGraphToPin = toPin == null ? "" : toPin;
        this.PendingGraphLinkLabel = label == null ? "" : label;
    }
    public void HostSetPendingXamlClick(float x, float y) {
        this.PendingXamlClickX = x;
        this.PendingXamlClickY = y;
    }
    public void HostSetPendingXamlResize(float dx, float dy, int handleIndex) {
        this.PendingXamlResizeDx = dx;
        this.PendingXamlResizeDy = dy;
        this.PendingXamlHandleIndex = handleIndex;
    }

    public void HostSetTilemapToolbarState(bool enabled, int mode, int activeTileId, bool showStrip) {
        if (this.TilemapToolStrip != null) {
            this.TilemapToolStrip.Visibility = showStrip ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnTmOff != null) {
            this._btnTmOff.Background = new SolidColorBrush(!enabled ? "#FF334155" : "#FF1E293B");
        }
        if (this._btnTmBrush != null) {
            this._btnTmBrush.Background = new SolidColorBrush((enabled && mode == 0) ? "#FF2563EB" : "#FF1E293B");
        }
        if (this._btnTmEraser != null) {
            this._btnTmEraser.Background = new SolidColorBrush((enabled && mode == 1) ? "#FFDC2626" : "#FF1E293B");
        }
        if (this._btnTmRect != null) {
            this._btnTmRect.Background = new SolidColorBrush((enabled && mode == 2) ? "#FF7C3AED" : "#FF1E293B");
        }
        if (this._btnTmFlood != null) {
            this._btnTmFlood.Background = new SolidColorBrush((enabled && mode == 3) ? "#FF0E7490" : "#FF1E293B");
        }
        if (this._btnTmTile1 != null) {
            this._btnTmTile1.Background = new SolidColorBrush(activeTileId == 1 ? "#FF0F766E" : "#FF1E293B");
        }
        if (this._btnTmTile2 != null) {
            this._btnTmTile2.Background = new SolidColorBrush(activeTileId == 2 ? "#FFD97706" : "#FF1E293B");
        }
    }

    public bool IsTilemapStripVisible() {
        return this.TilemapToolStrip != null && this.TilemapToolStrip.Visibility == Visibility.Visible;
    }

    // =========================================================================
    // Structured Multi-Line Console (Phase 5.4)
    // =========================================================================
    public void HostSetConsoleText(string text) {
        string safe = text == null ? "" : text;
        this.ConsoleOutput.Text = safe;
        this.AppendConsoleInternal(0, "Studio", safe);
    }

    public void HostAddConsoleEntry(int severity, string source, string message) {
        string src = source == null ? "Studio" : source;
        string msg = message == null ? "" : message;
        this.ConsoleOutput.Text = "[" + src + "] " + msg;
        this.AppendConsoleInternal(severity, src, msg);
    }

    private void AppendConsoleInternal(int severity, string source, string message) {
        if (this._consoleMsgs.Length >= 500) {
            this._consoleSevs.RemoveAt(0);
            this._consoleSources.RemoveAt(0);
            this._consoleMsgs.RemoveAt(0);
        }
        this._consoleSevs.Push(severity);
        this._consoleSources.Push(source);
        this._consoleMsgs.Push(message);
        this.RebuildConsoleRows();
    }

    public void HostClearConsole() {
        this._consoleSevs = new int[0];
        this._consoleSources = new string[0];
        this._consoleMsgs = new string[0];
        if (this.ConsoleOutput != null) { this.ConsoleOutput.Text = ""; }
        this.RebuildConsoleRows();
    }

    public void SetConsoleFilter(int sevFilter) {
        this._consoleSeverityFilter = sevFilter;
        this.RebuildConsoleRows();
    }

    public void HostSetConsoleFilter(int sevFilter, bool collapse, string searchText) {
        this._consoleSeverityFilter = sevFilter;
        this._consoleCollapse = collapse;
        this._consoleSearchText = searchText == null ? "" : searchText.Trim().ToLower();
        if (this.ConsoleSearchBox != null) {
            this.ConsoleSearchBox.Text = searchText == null ? "" : searchText;
        }
        this.RebuildConsoleRows();
    }

    public int ConsoleEntryCount() {
        return this._consoleMsgs != null ? this._consoleMsgs.Length : 0;
    }

    public int ConsoleVisibleRowCount() {
        return this.ConsoleLogList != null ? this.ConsoleLogList.Children().Length : 0;
    }

    public void RebuildConsoleRows() {
        if (this.ConsoleLogList == null) { return; }
        this.ConsoleLogList.ClearChildren();

        int infoCnt = 0;
        int warnCnt = 0;
        int errCnt = 0;
        for (int i = 0; i < this._consoleSevs.Length; i += 1) {
            int sv = this._consoleSevs[i];
            if (sv == 1) { warnCnt += 1; }
            else if (sv >= 2) { errCnt += 1; }
            else { infoCnt += 1; }
        }
        int totalCnt = this._consoleSevs.Length;
        if (this._btnConAll != null) {
            this._btnConAll.SetContent(this.LocText("FilterAll", "All") + " (" + EditorMath.IntToStr(totalCnt) + ")");
            this._btnConAll.Background = new SolidColorBrush(this._consoleSeverityFilter == -1 ? "#FF2563EB" : "#FF1E293B");
        }
        if (this._btnConInfo != null) {
            this._btnConInfo.SetContent(this.LocText("FilterInfo", "Info") + " (" + EditorMath.IntToStr(infoCnt) + ")");
            this._btnConInfo.Background = new SolidColorBrush(this._consoleSeverityFilter == 0 ? "#FF0284C7" : "#FF1E293B");
        }
        if (this._btnConWarn != null) {
            this._btnConWarn.SetContent(this.LocText("FilterWarn", "Warn") + " (" + EditorMath.IntToStr(warnCnt) + ")");
            this._btnConWarn.Background = new SolidColorBrush(this._consoleSeverityFilter == 1 ? "#FFB45309" : "#FF1E293B");
        }
        if (this._btnConError != null) {
            this._btnConError.SetContent(this.LocText("FilterError", "Error") + " (" + EditorMath.IntToStr(errCnt) + ")");
            this._btnConError.Background = new SolidColorBrush(this._consoleSeverityFilter == 2 ? "#FFB91C1C" : "#FF1E293B");
        }
        if (this._btnConCollapse != null) {
            this._btnConCollapse.Background = new SolidColorBrush(this._consoleCollapse ? "#FF7C3AED" : "#FF1E293B");
        }

        string q = this._consoleSearchText == null ? "" : this._consoleSearchText;
        var seenKeyToRow = new Dictionary<string, int>();
        var dispSev = new int[0];
        var dispText = new string[0];
        var dispCount = new int[0];

        for (int i = 0; i < this._consoleMsgs.Length; i += 1) {
            int sv = this._consoleSevs[i];
            if (this._consoleSeverityFilter >= 0 && sv != this._consoleSeverityFilter) { continue; }
            string src = this._consoleSources[i];
            string msg = this._consoleMsgs[i];
            string full = "[" + src + "] " + msg;
            if (q.Length > 0 && !full.ToLower().Contains(q)) { continue; }

            if (this._consoleCollapse) {
                string key = EditorMath.IntToStr(sv) + "|" + full;
                if (seenKeyToRow.ContainsKey(key)) {
                    int idx = seenKeyToRow[key];
                    dispCount[idx] = dispCount[idx] + 1;
                    continue;
                }
                seenKeyToRow[key] = dispText.Length;
            }
            dispSev.Push(sv);
            dispText.Push(full);
            dispCount.Push(1);
        }

        int startIdx = dispText.Length > 120 ? (dispText.Length - 120) : 0;
        for (int i = startIdx; i < dispText.Length; i += 1) {
            int sv = dispSev[i];
            string fg = sv >= 2 ? "#FFF87171" : (sv == 1 ? "#FFFBBF24" : "#FFCBD5E1");
            string tag = sv >= 2 ? "[ERR] " : (sv == 1 ? "[WRN] " : "[INF] ");
            string lineText = tag + dispText[i];
            if (this._consoleCollapse && dispCount[i] > 1) {
                lineText = lineText + "  [x" + EditorMath.IntToStr(dispCount[i]) + "]";
            }
            var row = new Border();
            row.Background = new SolidColorBrush(sv >= 2 ? "#22EF4444" : (sv == 1 ? "#22F59E0B" : "#111E293B"));
            row.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
            row.CornerRadius = new CornerRadius(3.0f);
            var tb = new TextBlock(lineText);
            tb.FontSize = 11.5f;
            tb.Foreground = new SolidColorBrush(fg);
            row.Child = tb;
            this.ConsoleLogList.AddChild(row);
        }
    }

    // =========================================================================
    // Code Editor Buffers, Multi-Tabs & IntelliSense (Phase 5.4)
    // =========================================================================
    public void HostSetScriptBuffer(string code) {
        this.CodeWorkbench.Text = code == null ? "" : code;
        this.UpdateCodeCaretStatus();
    }

    public string HostGetScriptBuffer() {
        return this.CodeWorkbench.Text;
    }

    public void HostClearScriptTabs() {
        this._scriptTabPaths = new string[0];
        this._scriptTabTitles = new string[0];
        this._scriptTabActive = new bool[0];
    }

    public void HostAddScriptTab(string relPath, string title, bool isActive) {
        this._scriptTabPaths.Push(relPath == null ? "" : relPath);
        this._scriptTabTitles.Push(title == null ? "Script.rs" : title);
        this._scriptTabActive.Push(isActive);
    }

    public void HostCommitScriptTabs() {
        if (this.CodeTabStrip == null) { return; }
        this.CodeTabStrip.ClearChildren();
        var self = this;
        for (int i = 0; i < this._scriptTabPaths.Length; i += 1) {
            string p = this._scriptTabPaths[i];
            string t = this._scriptTabTitles[i];
            bool act = this._scriptTabActive[i];
            string capPath = p;

            var tabWrap = new StackPanel();
            tabWrap.Orientation = Orientation.Horizontal;
            tabWrap.Spacing = 2.0f;

            var tabBtn = new Button();
            tabBtn.SetContent(t);
            tabBtn.FontSize = 11.0f;
            tabBtn.Height = 22.0f;
            tabBtn.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
            tabBtn.Background = new SolidColorBrush(act ? "#FF2563EB" : "#FF1E293B");
            tabBtn.Foreground = new SolidColorBrush(act ? "#FFFFFFFF" : "#FFCBD5E1");
            tabBtn.Click += (object s, RoutedEventArgs e) => {
                self.PendingAssetPath = capPath;
                self.EnqueueCommand("open_script_tab");
            };
            tabWrap.AddChild(tabBtn);

            if (this._scriptTabPaths.Length > 1) {
                var closeTab = new Button();
                closeTab.SetContent("x");
                closeTab.FontSize = 10.0f;
                closeTab.Width = 18.0f;
                closeTab.Height = 22.0f;
                closeTab.Padding = new Thickness(0.0f);
                closeTab.Background = new SolidColorBrush("#FF1E293B");
                closeTab.Foreground = new SolidColorBrush("#FF94A3B8");
                closeTab.Click += (object s, RoutedEventArgs e) => {
                    self.PendingAssetPath = capPath;
                    self.EnqueueCommand("close_script_tab");
                };
                tabWrap.AddChild(closeTab);
            }
            this.CodeTabStrip.AddChild(tabWrap);
        }
    }

    public void HostBeginCodeCompletions() {
        this._stagingCompletions = new string[0];
    }

    public void HostAddCodeCompletion(string label) {
        if (label != null && label.Length > 0) {
            this._stagingCompletions.Push(label);
        }
    }

    public void HostCommitCodeCompletions() {
        this.LastCompletionCount = this._stagingCompletions.Length;
        if (this.CodeWorkbench != null) {
            if (this._stagingCompletions.Length > 0) {
                this.CodeWorkbench.ShowCompletions(this._stagingCompletions);
            } else {
                this.CodeWorkbench.HideCompletions();
            }
        }
    }

    public void HostSetCodeHoverText(string hoverText) {
        if (this.CodeHoverStatusText != null) {
            this.CodeHoverStatusText.Text = hoverText == null ? "" : hoverText;
        }
    }

    public void HostSetXamlBuffer(string xamlCode) {
        this._suppressXamlCaretEvents = true;
        this.XamlCodeWorkbench.Text = xamlCode == null ? "" : xamlCode;
        this._suppressXamlCaretEvents = false;
        if (xamlCode != null && xamlCode.Length > 0) {
            UIElement parsedPreview = XamlReader.Parse(xamlCode);
            if (parsedPreview != null) {
                this.XamlLiveCanvasHost.Child = parsedPreview;
            }
        }
    }

    public string HostGetXamlBuffer() {
        return this.XamlCodeWorkbench != null ? this.XamlCodeWorkbench.Text : "";
    }

    public void HostSetXamlSelectionAdorner(int elemId, string tagName, int line1Based, float x, float y, float w, float h, bool visible) {
        this._xamlAdornerElemId = elemId;
        this._xamlAdornerTag = tagName == null ? "" : tagName;
        this._xamlAdornerX = x;
        this._xamlAdornerY = y;
        this._xamlAdornerW = w;
        this._xamlAdornerH = h;
        this._xamlAdornerVisible = visible && w > 0.5f && h > 0.5f;
        if (visible && line1Based >= 1 && this.XamlCodeWorkbench != null) {
            this._suppressXamlCaretEvents = true;
            this.XamlCodeWorkbench.SetCaretPosition(line1Based - 1, 0);
            this._suppressXamlCaretEvents = false;
        }
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void RenderXamlSelectionAdorner(DrawingContext dc) {
        this.XamlAdornerDrawCount = this.XamlAdornerDrawCount + 1;
        if (!this._xamlAdornerVisible) { return; }

        float x = this._xamlAdornerX;
        float y = this._xamlAdornerY;
        float w = this._xamlAdornerW;
        float h = this._xamlAdornerH;

        uint colBox = ParseUtil.PackArgb(255u, 56u, 189u, 248u);
        uint colTint = ParseUtil.PackArgb(36u, 56u, 189u, 248u);
        uint colHandleFill = ParseUtil.PackArgb(255u, 248u, 250u, 252u);
        uint colHandleBorder = ParseUtil.PackArgb(255u, 37u, 99u, 235u);
        uint colTagBg = ParseUtil.PackArgb(225u, 29u, 78u, 216u);
        uint colWhite = ParseUtil.PackArgb(255u, 248u, 250u, 252u);

        dc.FillRect(x, y, w, h, colTint);
        dc.StrokeRect(x, y, w, h, colBox, 1.8f);

        // Tag pill header
        if (this._xamlAdornerTag != null && this._xamlAdornerTag.Length > 0) {
            float tagY = y >= 18.0f ? (y - 16.0f) : y;
            dc.FillRoundedRect(x, tagY, 96.0f, 15.0f, 3.0f, 3.0f, colTagBg);
            dc.DrawText("<" + this._xamlAdornerTag + ">", x + 4.0f, tagY + 1.0f, 88.0f, 13.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
        }

        // 8 Corner + Edge Resize Handles
        float hs = 8.0f;
        float half = 4.0f;
        float mx = x + w * 0.5f;
        float my = y + h * 0.5f;
        float rx = x + w;
        float by = y + h;

        float[] hxs = new float[8];
        float[] hys = new float[8];
        hxs[0] = x - half;  hys[0] = y - half;
        hxs[1] = mx - half; hys[1] = y - half;
        hxs[2] = rx - half; hys[2] = y - half;
        hxs[3] = x - half;  hys[3] = my - half;
        hxs[4] = rx - half; hys[4] = my - half;
        hxs[5] = x - half;  hys[5] = by - half;
        hxs[6] = mx - half; hys[6] = by - half;
        hxs[7] = rx - half; hys[7] = by - half;
        for (int i = 0; i < 8; i += 1) {
            dc.FillRect(hxs[i], hys[i], hs, hs, colHandleFill);
            dc.StrokeRect(hxs[i], hys[i], hs, hs, colHandleBorder, 1.2f);
        }
    }

    public bool IsXamlAdornerVisible() { return this._xamlAdornerVisible; }
    public int GetXamlAdornerDrawCount() { return this.XamlAdornerDrawCount; }
    public int GetXamlCaretLine1Based() {
        return this.XamlCodeWorkbench != null ? (this.XamlCodeWorkbench.CaretLine + 1) : 0;
    }

    public void HostClearDiagnostics() {
        this._cachedDiags = new CodeDiagnosticItem[0];
        this.CodeWorkbench.SetDiagnostics(this._cachedDiags);
    }

    public void HostAddDiagnostic(int line1Based, int col1Based, int severity, string message) {
        var d = new CodeDiagnosticItem();
        d.Line = line1Based;
        d.Column = col1Based;
        d.Severity = severity;
        d.Message = message;
        if (this._cachedDiags == null) {
            this._cachedDiags = new CodeDiagnosticItem[0];
        }
        this._cachedDiags.Push(d);
        this.CodeWorkbench.SetDiagnostics(this._cachedDiags);
    }

    // =========================================================================
    // Hierarchical TreeView Outliner + Multi-Selection (Phase 6.1)
    // =========================================================================
    public void HostClearOutliner() {
        this._outlinerIds = new int[0];
        this._outlinerParentIds = new int[0];
        this._outlinerNames = new string[0];
        this._outlinerActive = new bool[0];
        this._outlinerSelected = new bool[0];
        this._outlinerIsPrefab = new bool[0];
        if (this.OutlinerTree != null) { this.OutlinerTree.ClearItems(); }
        if (this.OutlinerList != null) { this.OutlinerList.ClearChildren(); }
    }

    public void HostAddOutlinerEntity(int entityId, string displayName, bool isSelected) {
        this.HostAddOutlinerNode(entityId, 0, displayName, true, isSelected, false);
    }

    public void HostAddOutlinerNode(int entityId, int parentId, string displayName, bool isActive, bool isSelected, bool isPrefab) {
        this._outlinerIds.Push(entityId);
        this._outlinerParentIds.Push(parentId);
        this._outlinerNames.Push(displayName == null ? "" : displayName);
        this._outlinerActive.Push(isActive);
        this._outlinerSelected.Push(isSelected);
        this._outlinerIsPrefab.Push(isPrefab);
    }

    public void HostCommitOutliner() {
        this.RebuildOutlinerTree();
    }

    public int OutlinerRootCount() {
        return this.OutlinerTree != null ? this.OutlinerTree.ItemCount() : 0;
    }

    public int OutlinerTotalNodeCount() {
        return this._outlinerIds != null ? this._outlinerIds.Length : 0;
    }

    public void RebuildOutlinerTree() {
        if (this.OutlinerTree == null) { return; }
        this.OutlinerTree.ClearItems();
        var self = this;
        string filter = this._outlinerFilterText == null ? "" : this._outlinerFilterText;

        var idToItem = new Dictionary<int, TreeViewItem>();
        var matchedIds = new Dictionary<int, bool>();

        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            int eid = this._outlinerIds[i];
            string nm = this._outlinerNames[i];
            if (filter.Length == 0 || nm.ToLower().Contains(filter)) {
                matchedIds[eid] = true;
            }
        }

        // Also keep ancestors of matched nodes when filtering
        if (filter.Length > 0) {
            bool changed = true;
            int guard = 0;
            while (changed && guard < 16) {
                changed = false;
                guard += 1;
                for (int i = 0; i < this._outlinerIds.Length; i += 1) {
                    int eid = this._outlinerIds[i];
                    int pid = this._outlinerParentIds[i];
                    if (matchedIds.ContainsKey(eid) && pid != 0 && !matchedIds.ContainsKey(pid)) {
                        matchedIds[pid] = true;
                        changed = true;
                    }
                }
            }
        }

        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            int eid = this._outlinerIds[i];
            if (!matchedIds.ContainsKey(eid)) { continue; }
            string nm = this._outlinerNames[i];
            bool act = this._outlinerActive[i];
            bool sel = this._outlinerSelected[i];
            bool isPf = this._outlinerIsPrefab[i];
            int capturedId = eid;

            var tvi = new TreeViewItem();
            var hdr = new StackPanel();
            hdr.Orientation = Orientation.Horizontal;
            hdr.Spacing = 5.0f;

            var visBtn = new Button();
            visBtn.SetContent(act ? "O" : "-");
            visBtn.SetToolTip(act ? "Active (Click to Hide)" : "Inactive (Click to Show)");
            visBtn.FontSize = 10.0f;
            visBtn.Width = 18.0f;
            visBtn.Height = 18.0f;
            visBtn.Padding = new Thickness(0.0f);
            visBtn.Background = new SolidColorBrush(act ? "#FF1E293B" : "#FF0F172A");
            visBtn.Foreground = new SolidColorBrush(act ? "#FF38BDF8" : "#FF64748B");
            visBtn.Click += (object s, RoutedEventArgs e) => {
                self.SelectedEntityId = capturedId;
                self.PendingEntityId = capturedId;
                self.EnqueueCommand("toggle_entity_active");
            };

            var lbl = new TextBlock(nm);
            lbl.FontSize = 12.0f;
            lbl.FontWeight = sel ? "Bold" : "Normal";
            string fg = !act ? "#FF64748B" : (isPf ? "#FF38BDF8" : "#FFF8FAFC");
            lbl.Foreground = new SolidColorBrush(fg);
            lbl.VerticalAlignment = VerticalAlignment.Center;

            hdr.AddChild(visBtn);
            hdr.AddChild(lbl);
            tvi.SetHeader(hdr);

            if (sel) {
                tvi.Background = new SolidColorBrush("#FF1D4ED8");
            }
            bool collapsed = this._outlinerCollapsed.ContainsKey(eid) && this._outlinerCollapsed[eid];
            tvi.IsExpanded = !collapsed;
            tvi.IsSelected = sel;

            tvi.Expanded += (object s, RoutedEventArgs e) => {
                self._outlinerCollapsed[capturedId] = false;
            };
            tvi.Collapsed += (object s, RoutedEventArgs e) => {
                self._outlinerCollapsed[capturedId] = true;
            };
            tvi.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl())) {
                    self.ToggleSelectEntityFromOutliner(capturedId);
                } else {
                    self.SelectEntityFromOutliner(capturedId);
                }
            };
            tvi.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
                self.SelectedEntityId = capturedId;
                self.PendingEntityId = capturedId;
                self.EnqueueCommand("select_entity");
            };

            idToItem[eid] = tvi;
        }

        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            int eid = this._outlinerIds[i];
            if (!idToItem.ContainsKey(eid)) { continue; }
            int pid = this._outlinerParentIds[i];
            TreeViewItem node = idToItem[eid];
            if (pid != 0 && idToItem.ContainsKey(pid)) {
                idToItem[pid].AddItem(node);
            } else {
                this.OutlinerTree.AddItem(node);
            }
        }
    }

    // =========================================================================
    // Content Drawer 2.0 + Git VCS Badges (Phase 6.4 + 7.2 + 9.2)
    // =========================================================================
    public void HostClearAssets() {
        this._assetPaths = new string[0];
        this._assetKinds = new string[0];
        this._assetIsPrefab = new bool[0];
        this._assetVcsBadges = new string[0];
    }

    public void HostAddAsset(string relPath, string kindTag, bool isPrefab) {
        this.HostAddAssetWithVcs(relPath, kindTag, isPrefab, "");
    }

    public void HostAddAssetWithVcs(string relPath, string kindTag, bool isPrefab, string vcsBadge) {
        this._assetPaths.Push(relPath == null ? "" : relPath);
        this._assetKinds.Push(kindTag == null ? "Asset" : kindTag);
        this._assetIsPrefab.Push(isPrefab);
        this._assetVcsBadges.Push(vcsBadge == null ? "" : vcsBadge);
    }

    public void HostCommitAssets() {
        this.RebuildAssetRows();
    }

    public void HostSetPrefabIsolationBanner(bool active, string prefabPath) {
        if (this.PrefabIsolationBanner != null) {
            this.PrefabIsolationBanner.Text = active ? ("[ISOLATION: " + (prefabPath == null ? "" : prefabPath) + "]") : "";
        }
    }

    public void HostSetAssetImpactText(string msg, bool isWarning) {
        if (this.AssetImpactBanner != null) {
            this.AssetImpactBanner.Text = msg == null ? "" : msg;
            this.AssetImpactBanner.Foreground = new SolidColorBrush(isWarning ? "#FFFBBF24" : "#FF38BDF8");
        }
    }

    public void HostSetAssetCategoryFilter(string cat) {
        this._assetCategoryFilter = (cat == null || cat.Length == 0) ? "All" : cat;
        if (this._btnCatAll != null) { this._btnCatAll.Background = new SolidColorBrush(this._assetCategoryFilter == "All" ? "#FF2563EB" : "#FF1E293B"); }
        if (this._btnCatScenes != null) { this._btnCatScenes.Background = new SolidColorBrush(this._assetCategoryFilter == "Scene" ? "#FF2563EB" : "#FF1E293B"); }
        if (this._btnCatPrefabs != null) { this._btnCatPrefabs.Background = new SolidColorBrush(this._assetCategoryFilter == "Prefab" ? "#FF2563EB" : "#FF1E293B"); }
        if (this._btnCatScripts != null) { this._btnCatScripts.Background = new SolidColorBrush(this._assetCategoryFilter == "Script" ? "#FF2563EB" : "#FF1E293B"); }
        if (this._btnCatXaml != null) { this._btnCatXaml.Background = new SolidColorBrush(this._assetCategoryFilter == "XAML" ? "#FF2563EB" : "#FF1E293B"); }
        if (this._btnCatGraphs != null) { this._btnCatGraphs.Background = new SolidColorBrush(this._assetCategoryFilter == "Graph" ? "#FF2563EB" : "#FF1E293B"); }
        if (this._btnCatMaterials != null) { this._btnCatMaterials.Background = new SolidColorBrush(this._assetCategoryFilter == "Material" ? "#FF2563EB" : "#FF1E293B"); }
        if (this._btnCatSeqs != null) { this._btnCatSeqs.Background = new SolidColorBrush(this._assetCategoryFilter == "Seq" ? "#FF2563EB" : "#FF1E293B"); }
        this.RebuildAssetRows();
    }

    public int AssetRowCount() {
        return this.AssetListPanel != null ? this.AssetListPanel.Children().Length : 0;
    }

    public void RebuildAssetRows() {
        if (this.AssetListPanel == null || this._assetPaths == null) { return; }
        this.AssetListPanel.ClearChildren();
        var self = this;
        string openLbl = this.LocText("BtnOpen", "Open");
        string openTip = this.LocText("TipOpen", "Open Asset in Corresponding Editor");
        string spawnLbl = this.LocText("BtnSpawn", "+Spawn");
        string spawnTip = this.LocText("TipSpawn", "Instantiate Prefab into Current Scene");
        string isolateLbl = this.LocText("BtnIsolate", "Isolate");
        string isolateTip = this.LocText("TipIsolate", "Edit Prefab in Isolated Stage");
        string refsLbl = this.LocText("BtnRefs", "Refs");
        string refsTip = this.LocText("TipRefs", "Inspect Assets Referencing This Asset");
        string delLbl = this.LocText("BtnSafeDelete", "Safe Del");
        string delTip = this.LocText("TipSafeDelete", "Safe Delete Asset (Blocks if Referenced)");

        string filter = this._assetFilterText == null ? "" : this._assetFilterText;
        string cat = this._assetCategoryFilter == null ? "All" : this._assetCategoryFilter;
        for (int i = 0; i < this._assetPaths.Length; i += 1) {
            string p = this._assetPaths[i] == null ? "" : this._assetPaths[i];
            string k = this._assetKinds[i] == null ? "Asset" : this._assetKinds[i];
            bool isPref = this._assetIsPrefab[i];
            string vcs = (this._assetVcsBadges != null && i < this._assetVcsBadges.Length && this._assetVcsBadges[i] != null)
                ? this._assetVcsBadges[i] : "";
            if (cat != "All" && k != cat) { continue; }
            if (filter.Length > 0) {
                if (!p.ToLower().Contains(filter) && !k.ToLower().Contains(filter)) {
                    continue;
                }
            }
            string capturedPath = p;
            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 5.0f;

            var tag = new TextBlock();
            tag.Text = "[" + k + "] " + p;
            tag.FontSize = 11.5f;
            tag.Width = 240.0f;
            tag.Foreground = new SolidColorBrush("#FFE2E8F0");
            tag.VerticalAlignment = VerticalAlignment.Center;
            row.AddChild(tag);

            if (vcs.Length > 0) {
                var vcsLbl = new TextBlock(vcs);
                vcsLbl.FontSize = 10.5f;
                vcsLbl.FontWeight = "Bold";
                string vcsCol = "#FFFBBF24";
                if (vcs == "[A]") { vcsCol = "#FF4ADE80"; }
                else if (vcs == "[?]") { vcsCol = "#FF38BDF8"; }
                else if (vcs == "[!]") { vcsCol = "#FFF87171"; }
                vcsLbl.Foreground = new SolidColorBrush(vcsCol);
                vcsLbl.VerticalAlignment = VerticalAlignment.Center;
                row.AddChild(vcsLbl);
            }

            row.AddChild(this.MakeAssetRowButton(openLbl, openTip, "#FF1E293B", "#FFE2E8F0", capturedPath, "open_asset"));
            if (isPref) {
                row.AddChild(this.MakeAssetRowButton(spawnLbl, spawnTip, "#FF0F766E", "#FFFFFFFF", capturedPath, "instantiate_prefab"));
                row.AddChild(this.MakeAssetRowButton(isolateLbl, isolateTip, "#FF7C3AED", "#FFFFFFFF", capturedPath, "enter_prefab_isolation"));
            }
            row.AddChild(this.MakeAssetRowButton(refsLbl, refsTip, "#FF334155", "#FFE2E8F0", capturedPath, "inspect_asset_refs"));
            row.AddChild(this.MakeAssetRowButton(delLbl, delTip, "#FF7F1D1D", "#FFFEE2E2", capturedPath, "safe_delete_asset"));
            this.AssetListPanel.AddChild(row);
        }
    }

    private Button MakeAssetRowButton(string text, string tipText, string bgHex, string fgHex, string assetPath, string cmd) {
        var self = this;
        string p = assetPath;
        string c = cmd;
        var btn = new Button();
        btn.SetContent(text);
        btn.SetToolTip(tipText);
        btn.FontSize = 11.0f;
        btn.Height = 22.0f;
        btn.Padding = new Thickness(7.0f, 1.0f, 7.0f, 1.0f);
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        btn.Background = new SolidColorBrush(bgHex);
        btn.Foreground = new SolidColorBrush(fgHex);
        btn.Click += (object s, RoutedEventArgs e) => {
            self.PendingAssetPath = p;
            self.EnqueueCommand(c);
        };
        return btn;
    }

    // =========================================================================
    // Quick Open & Command Palette (Phase 6.4)
    // =========================================================================
    public void HostOpenQuickOpen(bool commandOnly) {
        this._quickOpenCommandOnly = commandOnly;
        if (this.QuickOpenHeaderText != null) {
            this.QuickOpenHeaderText.Text = commandOnly
                ? this.LocText("CommandPaletteTitle", "Command Palette (Ctrl+Shift+P)")
                : this.LocText("QuickOpenTitle", "Quick Open (Ctrl+P)");
        }
        if (this.QuickOpenSearchBox != null) {
            this.QuickOpenSearchBox.Text = commandOnly ? ">" : "";
        }
        this.RebuildQuickOpenResults();
        if (this.QuickOpenPopup != null) {
            this.QuickOpenPopup.IsOpen = true;
        }
        if (this.QuickOpenSearchBox != null) {
            this.QuickOpenSearchBox.Focus();
        }
    }

    public void HostCloseQuickOpen() {
        if (this.QuickOpenPopup != null) {
            this.QuickOpenPopup.IsOpen = false;
        }
    }

    public bool IsQuickOpenVisible() {
        return this.QuickOpenPopup != null && this.QuickOpenPopup.IsOpen;
    }

    public void HostSetQuickOpenQuery(string query) {
        if (this.QuickOpenSearchBox != null) {
            this.QuickOpenSearchBox.Text = query == null ? "" : query;
        }
        this.RebuildQuickOpenResults();
    }

    public int QuickOpenResultCount() {
        return this._qoMatchKinds != null ? this._qoMatchKinds.Length : 0;
    }

    public bool HostExecuteTopQuickOpenResult() {
        if (this._qoMatchKinds == null || this._qoMatchKinds.Length == 0) { return false; }
        this.ExecuteQuickOpenItem(this._qoMatchKinds[0], this._qoMatchPayloads[0], this._qoMatchEntityIds[0]);
        return true;
    }

    public void ExecuteQuickOpenItem(string kind, string payload, int entityId) {
        this.HostCloseQuickOpen();
        if (kind == "Asset") {
            this.PendingAssetPath = payload;
            this.EnqueueCommand("open_asset");
        } else if (kind == "Entity") {
            this.SelectEntityFromOutliner(entityId);
        } else if (kind == "Cmd") {
            if (payload == "save_hotreload") { this.RequestSaveScript(); }
            else if (payload == "save_xaml") { this.RequestSaveXaml(); }
            else if (payload == "save_all") { this.RequestSaveAll(); }
            else if (payload == "code_format") { this.RequestCodeFormat(); }
            else if (payload == "code_complete") { this.RequestCodeComplete(); }
            else { this.EnqueueCommand(payload); }
        }
    }

    private void AddQuickOpenRow(string kind, string label, string payload, int entityId, string tagColor) {
        if (this._qoMatchKinds.Length >= 24) { return; }
        var self = this;
        string capKind = kind;
        string capPayload = payload;
        int capEid = entityId;
        this._qoMatchKinds.Push(kind);
        this._qoMatchPayloads.Push(payload);
        this._qoMatchEntityIds.Push(entityId);

        var btn = new Button();
        btn.SetContent("[" + kind + "] " + label);
        btn.FontSize = 11.5f;
        btn.Height = 24.0f;
        btn.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        btn.HorizontalAlignment = HorizontalAlignment.Stretch;
        btn.HorizontalContentAlignment = HorizontalAlignment.Left;
        btn.Background = new SolidColorBrush("#FF1E293B");
        btn.Foreground = new SolidColorBrush(tagColor);
        btn.Click += (object s, RoutedEventArgs e) => {
            self.ExecuteQuickOpenItem(capKind, capPayload, capEid);
        };
        this.QuickOpenResultsList.AddChild(btn);
    }

    public void RebuildQuickOpenResults() {
        if (this.QuickOpenResultsList == null) { return; }
        this.QuickOpenResultsList.ClearChildren();
        this._qoMatchKinds = new string[0];
        this._qoMatchPayloads = new string[0];
        this._qoMatchEntityIds = new int[0];

        string raw = (this.QuickOpenSearchBox != null && this.QuickOpenSearchBox.Text != null) ? this.QuickOpenSearchBox.Text.Trim() : "";
        bool cmdOnly = this._quickOpenCommandOnly;
        if (raw.StartsWith(">")) {
            cmdOnly = true;
            raw = raw.Substring(1).Trim();
        }
        string q = raw.ToLower();

        if (!cmdOnly) {
            for (int i = 0; i < this._assetPaths.Length; i += 1) {
                string p = this._assetPaths[i];
                string k = this._assetKinds[i];
                if (q.Length == 0 || p.ToLower().Contains(q) || k.ToLower().Contains(q)) {
                    this.AddQuickOpenRow("Asset", p + " (" + k + ")", p, 0, "#FF38BDF8");
                }
            }
            for (int i = 0; i < this._outlinerIds.Length; i += 1) {
                string nm = this._outlinerNames[i];
                if (q.Length == 0 || nm.ToLower().Contains(q)) {
                    this.AddQuickOpenRow("Entity", nm, nm, this._outlinerIds[i], "#FF4ADE80");
                }
            }
        }

        string[] cmdIds = new string[28];
        string[] cmdLabels = new string[28];
        cmdIds[0] = "save_scene"; cmdLabels[0] = "File: Save Active Scene";
        cmdIds[1] = "save_all"; cmdLabels[1] = "File: Save All (Scene + Script + XAML)";
        cmdIds[2] = "save_xaml"; cmdLabels[2] = "File: Save Active XAML";
        cmdIds[3] = "save_hotreload"; cmdLabels[3] = "Build: Save & Hot-Reload Script";
        cmdIds[4] = "save_layout"; cmdLabels[4] = "View: Save Dock Layout";
        cmdIds[5] = "reset_layout"; cmdLabels[5] = "View: Reset Dock Layout";
        cmdIds[6] = "play"; cmdLabels[6] = "PIE: Play Scene";
        cmdIds[7] = "stop"; cmdLabels[7] = "PIE: Stop Play Mode";
        cmdIds[8] = "stop_keep"; cmdLabels[8] = "PIE: Stop & Keep Changes";
        cmdIds[9] = "undo"; cmdLabels[9] = "Edit: Undo";
        cmdIds[10] = "redo"; cmdLabels[10] = "Edit: Redo";
        cmdIds[11] = "toggle_2d_3d"; cmdLabels[11] = "View: Toggle 3D / 2D Projection";
        cmdIds[12] = "toggle_grid"; cmdLabels[12] = "View: Toggle World Grid";
        cmdIds[13] = "toggle_2d_colliders"; cmdLabels[13] = "View: Toggle 2D Collider Gizmos";
        cmdIds[14] = "create_empty"; cmdLabels[14] = "Entity: Create Empty";
        cmdIds[15] = "create_cube"; cmdLabels[15] = "Entity: Create 3D Cube";
        cmdIds[16] = "create_sphere"; cmdLabels[16] = "Entity: Create 3D Sphere";
        cmdIds[17] = "create_plane"; cmdLabels[17] = "Entity: Create 3D Plane";
        cmdIds[18] = "create_camera"; cmdLabels[18] = "Entity: Create Camera";
        cmdIds[19] = "create_light"; cmdLabels[19] = "Entity: Create Directional Light";
        cmdIds[20] = "create_sprite"; cmdLabels[20] = "Entity: Create 2D Sprite";
        cmdIds[21] = "create_tilemap"; cmdLabels[21] = "Entity: Create 2D Tilemap";
        cmdIds[22] = "extract_prefab"; cmdLabels[22] = "Prefab: Extract Subtree to Prefab";
        cmdIds[23] = "focus_selected"; cmdLabels[23] = "Camera: Focus Selected Entity";
        cmdIds[24] = "code_format"; cmdLabels[24] = "Code: Format Active Script";
        cmdIds[25] = "new_script"; cmdLabels[25] = "Asset: New RealScript (.rs)";
        cmdIds[26] = "new_scene"; cmdLabels[26] = "Asset: New Scene (.ascene)";
        cmdIds[27] = "export_aot"; cmdLabels[27] = "Build: Export Native C++17 AOT";

        for (int i = 0; i < cmdIds.Length; i += 1) {
            if (q.Length == 0 || cmdLabels[i].ToLower().Contains(q) || cmdIds[i].Contains(q)) {
                this.AddQuickOpenRow("Cmd", cmdLabels[i], cmdIds[i], 0, "#FFFBBF24");
            }
        }
        if (this._pluginMenuPaths != null) {
            for (int i = 0; i < this._pluginMenuPaths.Length; i += 1) {
                string mp = this._pluginMenuPaths[i];
                if (q.Length == 0 || mp.ToLower().Contains(q)) {
                    this.AddQuickOpenRow("Cmd", "Plugin: " + mp, "plugin_run:" + mp, 0, "#FFC084FC");
                }
            }
        }
    }

    // =========================================================================
    // Profiler Chart, RSBS Snapshot Diff & Sequencer Sync (Phase 9.1)
    // =========================================================================
    public void HostBeginProfilerChart() {
        this._profSimMs = new float[0];
        this._profWorldMs = new float[0];
        this._profUiMs = new float[0];
    }

    public void HostAddProfilerSample(float simMs, float worldMs, float uiMs) {
        this._profSimMs.Push(simMs);
        this._profWorldMs.Push(worldMs);
        this._profUiMs.Push(uiMs);
    }

    public void HostCommitProfilerChart() {
        if (this.ProfilerChartCanvas != null) {
            this.ProfilerChartCanvas.InvalidateDraw();
        }
    }

    public void RenderProfilerChart(DrawingContext dc) {
        this.ProfilerChartDrawCount = this.ProfilerChartDrawCount + 1;
        float w = (this.ProfilerChartCanvas != null && this.ProfilerChartCanvas.ActualWidth > 40.0f)
            ? this.ProfilerChartCanvas.ActualWidth : 520.0f;
        float h = (this.ProfilerChartCanvas != null && this.ProfilerChartCanvas.ActualHeight > 20.0f)
            ? this.ProfilerChartCanvas.ActualHeight : 86.0f;

        uint colBg = ParseUtil.PackArgb(255u, 7u, 11u, 20u);
        uint colGrid = ParseUtil.PackArgb(90u, 51u, 65u, 85u);
        uint colGreen = ParseUtil.PackArgb(230u, 34u, 197u, 94u);
        uint colRed = ParseUtil.PackArgb(230u, 239u, 68u, 68u);
        uint colSim = ParseUtil.PackArgb(255u, 59u, 130u, 246u);
        uint colWorld = ParseUtil.PackArgb(255u, 16u, 185u, 129u);
        uint colUi = ParseUtil.PackArgb(255u, 245u, 158u, 11u);
        uint colMuted = ParseUtil.PackArgb(220u, 148u, 163u, 184u);

        dc.FillRect(0.0f, 0.0f, w, h, colBg);

        float maxMs = 40.0f;
        int n = this._profSimMs != null ? this._profSimMs.Length : 0;
        for (int i = 0; i < n; i += 1) {
            float tot = this._profSimMs[i] + this._profWorldMs[i] + this._profUiMs[i];
            if (tot * 1.15f > maxMs) { maxMs = tot * 1.15f; }
        }

        float chartTop = 14.0f;
        float chartH = h - chartTop - 4.0f;
        if (chartH < 10.0f) { chartH = 10.0f; }

        // 16.6ms (60fps green) & 33.3ms (30fps red) horizontal budget lines
        float y16 = chartTop + chartH * (1.0f - (16.6f / maxMs));
        float y33 = chartTop + chartH * (1.0f - (33.3f / maxMs));
        dc.DrawLine(0.0f, chartTop, w, chartTop, colGrid, 1.0f);
        dc.DrawLine(0.0f, y16, w, y16, colGreen, 1.2f);
        dc.DrawLine(0.0f, y33, w, y33, colRed, 1.2f);

        // Legend & budget labels
        dc.FillRect(6.0f, 3.0f, 8.0f, 8.0f, colSim);
        dc.DrawText("Sim", 16.0f, 1.0f, 34.0f, 12.0f, "", 9.5f, colMuted, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.FillRect(52.0f, 3.0f, 8.0f, 8.0f, colWorld);
        dc.DrawText("World", 62.0f, 1.0f, 44.0f, 12.0f, "", 9.5f, colMuted, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.FillRect(108.0f, 3.0f, 8.0f, 8.0f, colUi);
        dc.DrawText("UI", 118.0f, 1.0f, 24.0f, 12.0f, "", 9.5f, colMuted, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.DrawText("16.6ms", w - 48.0f, y16 - 11.0f, 46.0f, 12.0f, "", 9.0f, colGreen, HorizontalAlignment.Right, VerticalAlignment.Top);
        dc.DrawText("33.3ms", w - 48.0f, y33 - 11.0f, 46.0f, 12.0f, "", 9.0f, colRed, HorizontalAlignment.Right, VerticalAlignment.Top);

        if (n <= 0) { return; }
        int slots = 60;
        float barSlotW = (w - 12.0f) / (float)slots;
        float barW = barSlotW > 2.5f ? (barSlotW - 1.5f) : 1.5f;
        int startOffset = slots - n;
        if (startOffset < 0) { startOffset = 0; }

        for (int i = 0; i < n; i += 1) {
            float simH = (this._profSimMs[i] / maxMs) * chartH;
            float wrdH = (this._profWorldMs[i] / maxMs) * chartH;
            float uiH = (this._profUiMs[i] / maxMs) * chartH;
            if (simH < 1.0f && this._profSimMs[i] > 0.0f) { simH = 1.0f; }
            if (wrdH < 1.0f && this._profWorldMs[i] > 0.0f) { wrdH = 1.0f; }
            if (uiH < 1.0f && this._profUiMs[i] > 0.0f) { uiH = 1.0f; }

            float bx = 6.0f + (float)(startOffset + i) * barSlotW;
            float curY = chartTop + chartH;
            if (simH > 0.0f) {
                curY = curY - simH;
                dc.FillRect(bx, curY, barW, simH, colSim);
            }
            if (wrdH > 0.0f) {
                curY = curY - wrdH;
                dc.FillRect(bx, curY, barW, wrdH, colWorld);
            }
            if (uiH > 0.0f) {
                curY = curY - uiH;
                dc.FillRect(bx, curY, barW, uiH, colUi);
            }
        }
    }

    public void HostSetProfilerDiffReport(int baseIdx, int curIdx, string diffSummary) {
        if (this.ProfilerDiffText != null) {
            this.ProfilerDiffText.Text = diffSummary == null ? "" : diffSummary;
        }
    }

    // =========================================================================
    // Phase 8.3 Integrated Script Debugger Sync
    // =========================================================================
    public void HostSetCodeBreakpoints(string linesCsv) {
        if (this.CodeWorkbench == null) { return; }
        this._suppressBreakpointEvents = true;
        var desired = new Dictionary<int, bool>();
        if (linesCsv != null && linesCsv.Length > 0) {
            string[] parts = linesCsv.Split(",");
            for (int i = 0; i < parts.Length; i += 1) {
                int ln = EditorMath.RoundToInt(ParseUtil.ParseFloat(parts[i], 0.0f));
                if (ln > 0) { desired[ln] = true; }
            }
        }
        int cnt = this.CodeWorkbench.LineCount();
        for (int ln = 1; ln <= cnt; ln += 1) {
            bool want = desired.ContainsKey(ln) && desired[ln];
            if (this.CodeWorkbench.HasBreakpoint(ln) != want) {
                this.CodeWorkbench.ToggleBreakpoint(ln);
            }
        }
        this._suppressBreakpointEvents = false;
    }

    public void HostSetDebuggerState(bool isPaused, bool dapRunning, int dapPort, string statusText, int activeExecLine) {
        this._dapRunning = dapRunning;
        if (this.DebugStatusText != null) {
            this.DebugStatusText.Text = statusText == null ? "" : statusText;
            this.DebugStatusText.Foreground = new SolidColorBrush(isPaused ? "#FFFBBF24" : "#FF94A3B8");
        }
        if (this._btnDbgDap != null) {
            this._btnDbgDap.Background = new SolidColorBrush(dapRunning ? "#FF0F766E" : "#FF334155");
            string lbl = dapRunning ? ("DAP :" + EditorMath.IntToStr(dapPort) + " ON") : "DAP :4711";
            this._btnDbgDap.SetContent(lbl);
        }
        if (this.CodeWorkbench != null) {
            this.CodeWorkbench.ActiveExecutionLine = activeExecLine;
        }
    }

    public void HostClearDebugCallStack() {
        if (this.DebugCallStackList != null) { this.DebugCallStackList.ClearChildren(); }
    }

    public void HostAddDebugFrame(int frameId, string funcName, string filePath, int line1Based) {
        if (this.DebugCallStackList == null) { return; }
        string fn = funcName == null ? "?" : funcName;
        string fp = filePath == null ? "" : filePath;
        var tb = new TextBlock("#" + EditorMath.IntToStr(frameId) + " " + fn + " (" + fp + ":" + EditorMath.IntToStr(line1Based) + ")");
        tb.FontSize = 11.0f;
        tb.Foreground = new SolidColorBrush("#FF38BDF8");
        this.DebugCallStackList.AddChild(tb);
    }

    public void HostCommitDebugCallStack() {
        if (this.DebugCallStackList != null && this.DebugCallStackList.Children().Length == 0) {
            var tb = new TextBlock("Call Stack (empty)");
            tb.FontSize = 11.0f;
            tb.Foreground = new SolidColorBrush("#FF64748B");
            this.DebugCallStackList.AddChild(tb);
        }
    }

    public void HostClearDebugLocals() {
        if (this.DebugLocalsList != null) { this.DebugLocalsList.ClearChildren(); }
    }

    public void HostAddDebugLocal(string name, string typeName, string valueText, bool isArg) {
        if (this.DebugLocalsList == null) { return; }
        string prefix = isArg ? "[arg] " : "";
        var tb = new TextBlock(prefix + name + " : " + typeName + " = " + valueText);
        tb.FontSize = 11.0f;
        tb.Foreground = new SolidColorBrush("#FFE2E8F0");
        this.DebugLocalsList.AddChild(tb);
    }

    public void HostCommitDebugLocals() {
        if (this.DebugLocalsList != null && this.DebugLocalsList.Children().Length == 0) {
            var tb = new TextBlock("Locals (empty)");
            tb.FontSize = 11.0f;
            tb.Foreground = new SolidColorBrush("#FF64748B");
            this.DebugLocalsList.AddChild(tb);
        }
    }

    public void HostSetDebugWatchResult(string expr, string resultText, bool isError) {
        if (this.DebugWatchResultText != null) {
            this.DebugWatchResultText.Text = (expr == null ? "" : expr) + " => " + (resultText == null ? "" : resultText);
            this.DebugWatchResultText.Foreground = new SolidColorBrush(isError ? "#FFF87171" : "#FF4ADE80");
        }
    }

    // =========================================================================
    // Phase 9.2 Project Hub & Project Settings Sync
    // =========================================================================
    public void HostOpenProjectHub() {
        if (this.ProjectHubPopup != null) { this.ProjectHubPopup.IsOpen = true; }
    }
    public void HostCloseProjectHub() {
        if (this.ProjectHubPopup != null) { this.ProjectHubPopup.IsOpen = false; }
    }
    public bool IsProjectHubVisible() {
        return this.ProjectHubPopup != null && this.ProjectHubPopup.IsOpen;
    }

    public void HostClearRecentProjects() {
        this._recentProjNames = new string[0];
        this._recentProjDirs = new string[0];
    }

    public void HostAddRecentProject(string name, string dirPath) {
        this._recentProjNames.Push(name == null ? "Project" : name);
        this._recentProjDirs.Push(dirPath == null ? "" : dirPath);
    }

    public void HostCommitRecentProjects() {
        if (this.ProjectHubRecentList == null) { return; }
        this.ProjectHubRecentList.ClearChildren();
        var self = this;
        if (this._recentProjNames.Length == 0) {
            var empty = new TextBlock("No recent projects recorded yet.");
            empty.FontSize = 11.0f;
            empty.Foreground = new SolidColorBrush("#FF64748B");
            this.ProjectHubRecentList.AddChild(empty);
            return;
        }
        for (int i = 0; i < this._recentProjNames.Length; i += 1) {
            string pName = this._recentProjNames[i];
            string pDir = this._recentProjDirs[i];
            string capDir = pDir;
            var btn = new Button();
            btn.SetContent(pName + "  (" + pDir + ")");
            btn.FontSize = 11.0f;
            btn.Height = 24.0f;
            btn.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
            btn.HorizontalAlignment = HorizontalAlignment.Stretch;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Background = new SolidColorBrush("#FF1E293B");
            btn.Foreground = new SolidColorBrush("#FFE2E8F0");
            btn.Click += (object s, RoutedEventArgs e) => {
                self.HostCloseProjectHub();
                self.PendingProjectDir = capDir;
                self.EnqueueCommand("hub_open_recent");
            };
            this.ProjectHubRecentList.AddChild(btn);
        }
    }

    public void HostOpenProjectSettings() {
        if (this.ProjectSettingsPopup != null) { this.ProjectSettingsPopup.IsOpen = true; }
    }
    public void HostCloseProjectSettings() {
        if (this.ProjectSettingsPopup != null) { this.ProjectSettingsPopup.IsOpen = false; }
    }
    public bool IsProjectSettingsVisible() {
        return this.ProjectSettingsPopup != null && this.ProjectSettingsPopup.IsOpen;
    }

    public void HostSetProjectSettings(string name, string startupScene, bool useOfpa, string renderMode) {
        this._projSettingsOfpaEnabled = useOfpa;
        this.PendingUseOfpa = useOfpa;
        if (this.ProjSettingsNameBox != null) { this.ProjSettingsNameBox.Text = name == null ? "" : name; }
        if (this.ProjSettingsStartupSceneBox != null) { this.ProjSettingsStartupSceneBox.Text = startupScene == null ? "" : startupScene; }
        this.UpdateOfpaToggleVisual();
    }

    public void HostClearProjectInputBindings() {
        if (this.ProjSettingsInputList != null) {
            this.ProjSettingsInputList.ClearChildren();
            var hdr = new TextBlock("InputMap Bindings:");
            hdr.FontSize = 11.0f;
            hdr.FontWeight = "Bold";
            hdr.Foreground = new SolidColorBrush("#FF38BDF8");
            this.ProjSettingsInputList.AddChild(hdr);
        }
    }

    public void HostAddProjectInputBinding(string actionName, string keysCsv, string axisName) {
        if (this.ProjSettingsInputList == null) { return; }
        string txt = actionName + " : [" + (keysCsv == null ? "" : keysCsv) + "]";
        if (axisName != null && axisName.Length > 0) { txt = txt + " -> " + axisName; }
        var tb = new TextBlock(txt);
        tb.FontSize = 10.5f;
        tb.Foreground = new SolidColorBrush("#FFE2E8F0");
        this.ProjSettingsInputList.AddChild(tb);
    }

    public void HostCommitProjectInputBindings() {}

    public void HostClearPhysicsLayers() {
        if (this.ProjSettingsPhysicsLayersList != null) {
            this.ProjSettingsPhysicsLayersList.ClearChildren();
            var hdr = new TextBlock("Physics Layers (0..7):");
            hdr.FontSize = 11.0f;
            hdr.FontWeight = "Bold";
            hdr.Foreground = new SolidColorBrush("#FF34D399");
            this.ProjSettingsPhysicsLayersList.AddChild(hdr);
        }
    }

    public void HostAddPhysicsLayer(int idx, string name) {
        if (this.ProjSettingsPhysicsLayersList == null) { return; }
        var tb = new TextBlock("Layer " + EditorMath.IntToStr(idx) + ": " + (name == null ? "" : name));
        tb.FontSize = 10.5f;
        tb.Foreground = new SolidColorBrush("#FFE2E8F0");
        this.ProjSettingsPhysicsLayersList.AddChild(tb);
    }

    public void HostCommitPhysicsLayers() {}

    // =========================================================================
    // Phase 9.3 Self-Hosted Editor Plugins (Tools -> Plugins)
    // =========================================================================
    public void HostClearPluginMenus() {
        this._pluginMenuPaths = new string[0];
        this._pluginMenuShortcuts = new string[0];
    }

    public void HostAddPluginMenu(string menuPath, string shortcut) {
        this._pluginMenuPaths.Push(menuPath == null ? "" : menuPath);
        this._pluginMenuShortcuts.Push(shortcut == null ? "" : shortcut);
    }

    public void HostCommitPluginMenus() {
        this.RebuildPluginsMenuItems();
    }

    public int PluginMenuItemCount() {
        return this._pluginMenuPaths != null ? this._pluginMenuPaths.Length : 0;
    }

    public void RebuildPluginsMenuItems() {
        if (this.PluginsMenu == null) { return; }
        this.PluginsMenu.ClearItems();
        this.PluginsMenu.AddItem(this.MakeMenuAction(this.LocText("MenuRescanPlugins", "Rescan Plugins"), "", "plugin_rescan"));
        this.PluginsMenu.AddItem(new Separator());
        if (this._pluginMenuPaths == null || this._pluginMenuPaths.Length == 0) {
            var none = new MenuItem(this.LocText("MenuNoPlugins", "(No plugins discovered)"));
            none.FontSize = 11.0f;
            none.IsEnabled = false;
            this.PluginsMenu.AddItem(none);
            return;
        }
        for (int i = 0; i < this._pluginMenuPaths.Length; i += 1) {
            string mp = this._pluginMenuPaths[i];
            string sc = (this._pluginMenuShortcuts != null && i < this._pluginMenuShortcuts.Length) ? this._pluginMenuShortcuts[i] : "";
            this.PluginsMenu.AddItem(this.MakeMenuAction(mp, sc, "plugin_run:" + mp));
        }
    }
    public void HostSetProfilerState(string summary, int snapshotCount, int currentIndex) {
        if (this.ProfilerStatsText != null) {
            this.ProfilerStatsText.Text = summary;
        }
        if (this.ProfilerRewindSlider != null) {
            this._suppressSliderEvents = true;
            this.ProfilerRewindSlider.Minimum = 0.0f;
            this.ProfilerRewindSlider.Maximum = snapshotCount > 1 ? (float)(snapshotCount - 1) : 1.0f;
            this.ProfilerRewindSlider.Value = (float)EditorMath.Clampi(currentIndex, 0, snapshotCount > 0 ? snapshotCount - 1 : 0);
            this._suppressSliderEvents = false;
        }
    }

    public void HostSetSequencerState(float curTime, float duration, bool isPlaying, string summary) {
        this._seqCurTime = curTime;
        this._seqDuration = duration > 0.05f ? duration : 2.0f;
        if (this.SequencerStatsText != null) {
            this.SequencerStatsText.Text = summary;
        }
        if (this.SequencerTimeSlider != null) {
            float maxT = duration > 0.05f ? duration : 2.0f;
            float clampedT = curTime < 0.0f ? 0.0f : (curTime > maxT ? maxT : curTime);
            this._suppressSliderEvents = true;
            this.SequencerTimeSlider.Minimum = 0.0f;
            this.SequencerTimeSlider.Maximum = maxT;
            this.SequencerTimeSlider.Value = clampedT;
            this._suppressSliderEvents = false;
        }
        if (this.SequencerCurveCanvas != null) {
            this.SequencerCurveCanvas.InvalidateDraw();
        }
    }

    public void HostBeginSequencerCurve(string trackLabel, float duration, float curTime, bool autoKeyEnabled) {
        this._seqTrackLabel = trackLabel == null ? "No Track" : trackLabel;
        this._seqDuration = duration > 0.05f ? duration : 2.0f;
        this._seqCurTime = curTime;
        this._seqAutoKeyOn = autoKeyEnabled;
        this._seqSampleTimes = new float[0];
        this._seqSampleValues = new float[0];
        this._seqKeyTimes = new float[0];
        this._seqKeyValues = new float[0];
        this._seqKeyModes = new int[0];
        this._seqEventTimes = new float[0];
        this._seqEventNames = new string[0];
        if (this._btnSeqAutoKey != null) {
            this._btnSeqAutoKey.Background = new SolidColorBrush(autoKeyEnabled ? "#FFDC2626" : "#FF1E293B");
            this._btnSeqAutoKey.Foreground = new SolidColorBrush(autoKeyEnabled ? "#FFFFFFFF" : "#FFFCA5A5");
        }
    }

    public void HostAddSequencerCurveSample(float t, float v) {
        this._seqSampleTimes.Push(t);
        this._seqSampleValues.Push(v);
    }

    public void HostAddSequencerKeyMarker(float t, float v, int mode) {
        this._seqKeyTimes.Push(t);
        this._seqKeyValues.Push(v);
        this._seqKeyModes.Push(mode);
    }

    public void HostAddSequencerEventMarker(float t, string label) {
        this._seqEventTimes.Push(t);
        this._seqEventNames.Push(label == null ? "Event" : label);
    }

    public void HostCommitSequencerCurve() {
        if (this.SequencerCurveCanvas != null) {
            this.SequencerCurveCanvas.InvalidateDraw();
        }
    }

    public void RenderSequencerCurveCanvas(DrawingContext dc) {
        this.SequencerCurveDrawCount = this.SequencerCurveDrawCount + 1;
        float w = (this.SequencerCurveCanvas != null && this.SequencerCurveCanvas.ActualWidth > 40.0f)
            ? this.SequencerCurveCanvas.ActualWidth : 540.0f;
        float h = (this.SequencerCurveCanvas != null && this.SequencerCurveCanvas.ActualHeight > 24.0f)
            ? this.SequencerCurveCanvas.ActualHeight : 92.0f;

        uint colBg = ParseUtil.PackArgb(255u, 7u, 11u, 20u);
        uint colDopeBg = ParseUtil.PackArgb(255u, 15u, 23u, 42u);
        uint colGrid = ParseUtil.PackArgb(100u, 51u, 65u, 85u);
        uint colCurve = ParseUtil.PackArgb(255u, 56u, 189u, 248u);
        uint colKeyFill = ParseUtil.PackArgb(255u, 245u, 158u, 11u);
        uint colKeyEdge = ParseUtil.PackArgb(255u, 254u, 240u, 138u);
        uint colEvent = ParseUtil.PackArgb(255u, 168u, 85u, 247u);
        uint colPlayhead = ParseUtil.PackArgb(255u, 239u, 68u, 68u);
        uint colText = ParseUtil.PackArgb(230u, 203u, 213u, 225u);
        uint colMuted = ParseUtil.PackArgb(200u, 148u, 163u, 184u);

        dc.FillRect(0.0f, 0.0f, w, h, colBg);

        float dopeH = 18.0f;
        dc.FillRect(0.0f, 0.0f, w, dopeH, colDopeBg);
        dc.DrawLine(0.0f, dopeH, w, dopeH, colGrid, 1.0f);
        dc.DrawText(this._seqTrackLabel, 8.0f, 2.0f, 220.0f, 14.0f, "", 10.0f, colText, HorizontalAlignment.Left, VerticalAlignment.Top);

        float marginL = 10.0f;
        float marginR = 10.0f;
        float plotTop = dopeH + 8.0f;
        float plotBottom = h - 8.0f;
        float plotW = w - marginL - marginR;
        float plotH = plotBottom - plotTop;
        if (plotW < 20.0f) { plotW = 20.0f; }
        if (plotH < 16.0f) { plotH = 16.0f; }

        float dur = this._seqDuration > 0.05f ? this._seqDuration : 2.0f;

        // Horizontal value grid lines (4 lanes) + Vertical time grid lines (0%, 25%, 50%, 75%, 100%)
        for (int r = 0; r <= 3; r += 1) {
            float gy = plotTop + plotH * ((float)r / 3.0f);
            dc.DrawLine(marginL, gy, marginL + plotW, gy, colGrid, 1.0f);
        }
        for (int c = 0; c <= 4; c += 1) {
            float frac = (float)c / 4.0f;
            float gx = marginL + plotW * frac;
            dc.DrawLine(gx, dopeH, gx, plotBottom, colGrid, 1.0f);
        }

        // Compute value range from samples + keys
        int sn = this._seqSampleTimes != null ? this._seqSampleTimes.Length : 0;
        int kn = this._seqKeyTimes != null ? this._seqKeyTimes.Length : 0;
        float minV = 0.0f;
        float maxV = 1.0f;
        bool hasVal = false;
        for (int i = 0; i < sn; i += 1) {
            float v = this._seqSampleValues[i];
            if (!hasVal || v < minV) { minV = v; }
            if (!hasVal || v > maxV) { maxV = v; }
            hasVal = true;
        }
        for (int i = 0; i < kn; i += 1) {
            float v = this._seqKeyValues[i];
            if (!hasVal || v < minV) { minV = v; }
            if (!hasVal || v > maxV) { maxV = v; }
            hasVal = true;
        }
        if (!hasVal) { minV = 0.0f; maxV = 1.0f; }
        float spanV = maxV - minV;
        if (spanV < 0.05f) {
            minV = minV - 0.5f;
            maxV = maxV + 0.5f;
            spanV = maxV - minV;
        }

        // Smooth sampled Bezier curve polyline
        if (sn >= 2) {
            for (int i = 1; i < sn; i += 1) {
                float x0 = marginL + (this._seqSampleTimes[i - 1] / dur) * plotW;
                float y0 = plotBottom - ((this._seqSampleValues[i - 1] - minV) / spanV) * plotH;
                float x1 = marginL + (this._seqSampleTimes[i] / dur) * plotW;
                float y1 = plotBottom - ((this._seqSampleValues[i] - minV) / spanV) * plotH;
                dc.DrawLine(x0, y0, x1, y1, colCurve, 2.0f);
            }
        } else if (kn == 0) {
            dc.DrawText("No keyframes on track 0 — toggle Auto-Key or click +Key Pos.X", marginL + 8.0f, plotTop + 4.0f, plotW - 16.0f, 16.0f, "", 10.0f, colMuted, HorizontalAlignment.Left, VerticalAlignment.Top);
        }

        // Diamond keyframe markers (curve + dope sheet top lane)
        for (int i = 0; i < kn; i += 1) {
            float kx = marginL + (this._seqKeyTimes[i] / dur) * plotW;
            float ky = plotBottom - ((this._seqKeyValues[i] - minV) / spanV) * plotH;
            float d = 5.0f;
            dc.FillRect(kx - 3.0f, ky - 3.0f, 6.0f, 6.0f, colKeyFill);
            dc.DrawLine(kx, ky - d, kx + d, ky, colKeyEdge, 1.5f);
            dc.DrawLine(kx + d, ky, kx, ky + d, colKeyEdge, 1.5f);
            dc.DrawLine(kx, ky + d, kx - d, ky, colKeyEdge, 1.5f);
            dc.DrawLine(kx - d, ky, kx, ky - d, colKeyEdge, 1.5f);

            // Dope-sheet strip diamond
            float dy = dopeH * 0.5f;
            float ds = 3.5f;
            dc.DrawLine(kx, dy - ds, kx + ds, dy, colKeyFill, 1.5f);
            dc.DrawLine(kx + ds, dy, kx, dy + ds, colKeyFill, 1.5f);
            dc.DrawLine(kx, dy + ds, kx - ds, dy, colKeyFill, 1.5f);
            dc.DrawLine(kx - ds, dy, kx, dy - ds, colKeyFill, 1.5f);
        }

        // Script event markers on dope-sheet bar
        int en = this._seqEventTimes != null ? this._seqEventTimes.Length : 0;
        for (int i = 0; i < en; i += 1) {
            float ex = marginL + (this._seqEventTimes[i] / dur) * plotW;
            dc.DrawLine(ex, 2.0f, ex, dopeH - 2.0f, colEvent, 2.0f);
            dc.FillEllipse(ex, dopeH * 0.5f, 3.0f, 3.0f, colEvent);
        }

        // Vertical red playhead line at CurrentTime()
        float tNorm = this._seqCurTime / dur;
        if (tNorm < 0.0f) { tNorm = 0.0f; }
        if (tNorm > 1.0f) { tNorm = 1.0f; }
        float px = marginL + tNorm * plotW;
        dc.FillRect(px - 4.0f, 0.0f, 8.0f, 7.0f, colPlayhead);
        dc.DrawLine(px, 0.0f, px, h, colPlayhead, 2.0f);
    }

    public int GetSequencerCurveDrawCount() { return this.SequencerCurveDrawCount; }

    // =========================================================================
    // Inspector Sync (Phase 6.2: Prefab Bar + Add Component + Attach Script + Enum/Signals)
    // =========================================================================
    public void HostSetPrefabActionBar(bool isPrefabInst, string prefabPath, int overrideCount) {
        if (this.PrefabActionBar == null) { return; }
        this.PrefabActionBar.Visibility = isPrefabInst ? Visibility.Visible : Visibility.Collapsed;
        if (isPrefabInst && this.PrefabInfoText != null) {
            string p = prefabPath == null ? "" : prefabPath;
            this.PrefabInfoText.Text = "Prefab: " + p + " (" + EditorMath.IntToStr(overrideCount) + " overrides)";
        }
    }

    public void HostClearBuiltInComponents() {
        this._builtInCompNames = new string[0];
        this._builtInCompPresent = new bool[0];
    }

    public void HostAddBuiltInComponent(string name, bool present) {
        this._builtInCompNames.Push(name == null ? "" : name);
        this._builtInCompPresent.Push(present);
    }

    public void HostSetBuiltInComponentPresence(bool hasMesh, bool hasSprite, bool hasTilemap, bool hasCam, bool hasLight, bool hasCol2D, bool hasCol3D) {
        this.HostClearBuiltInComponents();
        this.HostAddBuiltInComponent("MeshRenderer3D", hasMesh);
        this.HostAddBuiltInComponent("SpriteRenderer2D", hasSprite);
        this.HostAddBuiltInComponent("Tilemap2D", hasTilemap);
        this.HostAddBuiltInComponent("Camera", hasCam);
        this.HostAddBuiltInComponent("DirectionalLight3D", hasLight);
        this.HostAddBuiltInComponent("Collider2D", hasCol2D);
        this.HostAddBuiltInComponent("Collider3D", hasCol3D);
    }

    public void RebuildAddComponentPopup() {
        if (this.AddComponentList == null) { return; }
        this.AddComponentList.ClearChildren();
        var self = this;
        for (int i = 0; i < this._builtInCompNames.Length; i += 1) {
            string cname = this._builtInCompNames[i];
            bool present = this._builtInCompPresent[i];
            string capName = cname;
            string capCmd = present ? "remove_component" : "add_component";
            var btn = new Button();
            btn.SetContent((present ? "- Remove " : "+ Add ") + cname);
            btn.FontSize = 11.5f;
            btn.Height = 24.0f;
            btn.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
            btn.HorizontalAlignment = HorizontalAlignment.Stretch;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Background = new SolidColorBrush(present ? "#FF7F1D1D" : "#FF1E293B");
            btn.Foreground = new SolidColorBrush("#FFF8FAFC");
            btn.Click += (object s, RoutedEventArgs e) => {
                self.AddComponentPopup.IsOpen = false;
                self.PendingComponentName = capName;
                self.EnqueueCommand(capCmd);
            };
            this.AddComponentList.AddChild(btn);
        }
    }

    public void HostClearAvailableScripts() {
        this._availScriptTypes = new string[0];
        this._availScriptAttached = new bool[0];
    }

    public void HostAddAvailableScript(string canonicalType, bool isAttached) {
        this._availScriptTypes.Push(canonicalType == null ? "" : canonicalType);
        this._availScriptAttached.Push(isAttached);
    }

    public void RebuildAttachScriptPopup() {
        if (this.AttachScriptList == null) { return; }
        this.AttachScriptList.ClearChildren();
        var self = this;
        if (this._availScriptTypes.Length == 0) {
            var emptyLbl = new TextBlock("No compiled scripts discovered");
            emptyLbl.FontSize = 11.0f;
            emptyLbl.Foreground = new SolidColorBrush("#FF94A3B8");
            this.AttachScriptList.AddChild(emptyLbl);
            return;
        }
        for (int i = 0; i < this._availScriptTypes.Length; i += 1) {
            string stype = this._availScriptTypes[i];
            bool attached = this._availScriptAttached[i];
            string capType = stype;
            string capCmd = attached ? "detach_script" : "attach_script";
            var btn = new Button();
            btn.SetContent((attached ? "- Detach " : "+ Attach ") + stype);
            btn.FontSize = 11.5f;
            btn.Height = 24.0f;
            btn.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
            btn.HorizontalAlignment = HorizontalAlignment.Stretch;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            btn.Background = new SolidColorBrush(attached ? "#FF7F1D1D" : "#FF0F766E");
            btn.Foreground = new SolidColorBrush("#FFF8FAFC");
            btn.Click += (object s, RoutedEventArgs e) => {
                self.AttachScriptPopup.IsOpen = false;
                self.PendingComponentName = capType;
                self.EnqueueCommand(capCmd);
            };
            this.AttachScriptList.AddChild(btn);
        }
    }

    public void HostClearInspectorExtras() {
        if (this.EnumPickersPanel != null) { this.EnumPickersPanel.ClearChildren(); }
        if (this.EnumPickersExpander != null) { this.EnumPickersExpander.Visibility = Visibility.Collapsed; }
        if (this.SignalsPanel != null) { this.SignalsPanel.ClearChildren(); }
        if (this.SignalsExpander != null) { this.SignalsExpander.Visibility = Visibility.Collapsed; }
    }

    public void HostAddInspectorEnumPicker(string propPath, string label, string optionsCsv, int selectedValue) {
        if (this.EnumPickersPanel == null || optionsCsv == null || optionsCsv.Length == 0) { return; }
        this.EnumPickersExpander.Visibility = Visibility.Visible;
        var self = this;
        string capPath = propPath;
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 4.0f;
        var lbl = new TextBlock(label + ":");
        lbl.FontSize = 11.0f;
        lbl.Foreground = new SolidColorBrush("#FFCBD5E1");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        row.AddChild(lbl);

        string[] pairs = optionsCsv.Split(";");
        for (int i = 0; i < pairs.Length; i += 1) {
            string pair = pairs[i];
            if (pair.Length == 0) { continue; }
            string[] kv = pair.Split("=");
            string optName = kv[0];
            int optVal = kv.Length >= 2 ? EditorMath.RoundToInt(ParseUtil.ParseFloat(kv[1], (float)i)) : i;
            int capVal = optVal;
            var btn = new Button();
            btn.SetContent(optName);
            btn.FontSize = 10.5f;
            btn.Height = 20.0f;
            btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            btn.Background = new SolidColorBrush(optVal == selectedValue ? "#FF2563EB" : "#FF1E293B");
            btn.Foreground = new SolidColorBrush("#FFFFFFFF");
            btn.Click += (object s, RoutedEventArgs e) => {
                self.PendingPropPath = capPath;
                self.PendingFloatVal = (float)capVal;
                self.PendingBoolVal = capVal != 0;
                self.PendingTextPayload = optName;
                self.EnqueueCommand("commit_prop");
            };
            row.AddChild(btn);
        }
        this.EnumPickersPanel.AddChild(row);
    }

    public void HostAddInspectorSignal(string ownerType, string signalName, string signatureSummary) {
        if (this.SignalsPanel == null) { return; }
        this.SignalsExpander.Visibility = Visibility.Visible;
        var self = this;
        string capSig = ownerType + "::" + signalName;
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 6.0f;
        var lbl = new TextBlock(signalName + "(" + (signatureSummary == null ? "" : signatureSummary) + ")");
        lbl.FontSize = 11.0f;
        lbl.Foreground = new SolidColorBrush("#FF38BDF8");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        var btn = new Button();
        btn.SetContent("Connect");
        btn.FontSize = 10.5f;
        btn.Height = 20.0f;
        btn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        btn.Background = new SolidColorBrush("#FF334155");
        btn.Foreground = new SolidColorBrush("#FFE2E8F0");
        btn.Click += (object s, RoutedEventArgs e) => {
            self.PendingSignalName = capSig;
            self.EnqueueCommand("connect_signal");
        };
        row.AddChild(lbl);
        row.AddChild(btn);
        this.SignalsPanel.AddChild(row);
    }

    public void HostSetInspectorFloatItems(
        string propPath0, string label0, float val0, bool ov0,
        string propPath1, string label1, float val1, bool ov1,
        string propPath2, string label2, float val2, bool ov2,
        string scriptPropPath, string scriptLabel, float scriptVal, bool scriptOv) {
        int count = scriptPropPath != null && scriptPropPath.Length > 0 ? 4 : 3;
        var items = new InspectorPropertyItem[count];

        var p0 = new InspectorPropertyItem("Transform", propPath0, label0, "float");
        p0.FloatX = val0;
        p0.Step = 0.25f;
        p0.IsOverridden = ov0;
        items[0] = p0;

        var p1 = new InspectorPropertyItem("Transform", propPath1, label1, "float");
        p1.FloatX = val1;
        p1.Step = 0.25f;
        p1.IsOverridden = ov1;
        items[1] = p1;

        var p2 = new InspectorPropertyItem("Transform", propPath2, label2, "float");
        p2.FloatX = val2;
        p2.Step = 0.25f;
        p2.IsOverridden = ov2;
        items[2] = p2;

        if (count == 4) {
            var ps = new InspectorPropertyItem("Script", scriptPropPath, scriptLabel, "float");
            ps.FloatX = scriptVal;
            ps.Step = 0.5f;
            ps.IsOverridden = scriptOv;
            items[3] = ps;
        }
        this.EntityInspector.SetProperties(items);
    }

    public void HostBeginInspector() {
        this._stagingInspector = new InspectorPropertyItem[0];
    }

    public void HostAddInspectorFloat(string category, string propPath, string label, float val, float step, bool ov) {
        var item = new InspectorPropertyItem(category, propPath, label, "float");
        item.FloatX = val;
        item.Step = step;
        item.IsOverridden = ov;
        this._stagingInspector.Push(item);
    }

    public void HostAddInspectorFloatRange(string category, string propPath, string label, float val, float step, float minVal, float maxVal, bool ov) {
        var item = new InspectorPropertyItem(category, propPath, label, "float");
        item.FloatX = val;
        item.Step = step;
        item.MinValue = minVal;
        item.MaxValue = maxVal;
        item.IsOverridden = ov;
        this._stagingInspector.Push(item);
    }

    public void HostAddInspectorInt(string category, string propPath, string label, int val, bool ov) {
        var item = new InspectorPropertyItem(category, propPath, label, "int");
        item.FloatX = (float)val;
        item.Step = 1.0f;
        item.IsOverridden = ov;
        this._stagingInspector.Push(item);
    }

    public void HostAddInspectorIntRange(string category, string propPath, string label, int val, int minVal, int maxVal, bool ov) {
        var item = new InspectorPropertyItem(category, propPath, label, "int");
        item.FloatX = (float)val;
        item.Step = 1.0f;
        item.MinValue = (float)minVal;
        item.MaxValue = (float)maxVal;
        item.IsOverridden = ov;
        this._stagingInspector.Push(item);
    }

    public void HostAddInspectorBool(string category, string propPath, string label, bool val, bool ov) {
        var item = new InspectorPropertyItem(category, propPath, label, "bool");
        item.BoolValue = val;
        item.IsOverridden = ov;
        this._stagingInspector.Push(item);
    }

    public void HostAddInspectorString(string category, string propPath, string label, string val, bool ov) {
        var item = new InspectorPropertyItem(category, propPath, label, "string");
        item.StringValue = val == null ? "" : val;
        item.IsOverridden = ov;
        this._stagingInspector.Push(item);
    }

    public void HostCommitInspector() {
        if (this._stagingInspector == null) {
            this._stagingInspector = new InspectorPropertyItem[0];
        }
        this.EntityInspector.SetProperties(this._stagingInspector);
    }

    public void HostSetGraphDomain(int domainIdx, string badgeText, bool showShaderPreview) {
        this.GraphDomainName = (badgeText == null || badgeText.Length == 0) ? "FSM" : badgeText;
        if (this.GraphDomainBadgeText != null) {
            this.GraphDomainBadgeText.Text = this.GraphDomainName;
        }
        if (this.GraphDomainBadgeBorder != null) {
            string bg = "#FF1E3A8A";
            string brd = "#FF38BDF8";
            if (domainIdx == 1) { bg = "#FF4C1D95"; brd = "#FFA78BFA"; }
            else if (domainIdx == 2) { bg = "#FF7C2D12"; brd = "#FFFB923C"; }
            this.GraphDomainBadgeBorder.Background = new SolidColorBrush(bg);
            this.GraphDomainBadgeBorder.BorderBrush = new SolidColorBrush(brd);
        }
        if (this.GraphShaderPreviewBox != null) {
            this.GraphShaderPreviewBox.Visibility = showShaderPreview ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void HostClearStateGraph() {
        this.GraphNodeCount = 0;
        this.GraphLinkCount = 0;
        this.GraphActiveRuntimeCount = 0;
        this.StateMachineGraph.SetGraph(new NodeGraphNodeData[0], new NodeGraphLinkData[0]);
    }

    public void HostAddStateGraphNode(string id, string title, float x, float y) {
        var nd = new NodeGraphNodeData(id, title, x, y);
        var ins = new string[1];
        ins[0] = "Enter";
        var outs = new string[1];
        outs[0] = "Transition";
        nd.Inputs = ins;
        nd.Outputs = outs;
        this.StateMachineGraph.AddNode(nd);
        this.GraphNodeCount = this.GraphNodeCount + 1;
    }

    public void HostAddVisualGraphNode(string id, string title, float x, float y, string inputsCsv, string outputsCsv, string accentHex, bool isActiveRuntime) {
        var nd = new NodeGraphNodeData(id, isActiveRuntime ? ("* " + title) : title, x, y);
        if (accentHex != null && accentHex.Length > 0) {
            nd.AccentRgba = ParseUtil.ParseColor(accentHex);
        }
        string[] ins = (inputsCsv != null && inputsCsv.Length > 0) ? inputsCsv.Split(",") : new string[0];
        string[] outs = (outputsCsv != null && outputsCsv.Length > 0) ? outputsCsv.Split(",") : new string[0];
        nd.Inputs = ins;
        nd.Outputs = outs;
        int maxPins = ins.Length > outs.Length ? ins.Length : outs.Length;
        if (maxPins > 2) {
            nd.Height = 46.0f + (float)maxPins * 18.0f;
        }
        this.StateMachineGraph.AddNode(nd);
        this.GraphNodeCount = this.GraphNodeCount + 1;
        if (isActiveRuntime) {
            this.GraphActiveRuntimeCount = this.GraphActiveRuntimeCount + 1;
        }
    }

    public void HostAddStateGraphLink(string fromId, string toId) {
        this.StateMachineGraph.AddLink(new NodeGraphLinkData(fromId, 0, toId, 0));
        this.GraphLinkCount = this.GraphLinkCount + 1;
    }

    public void HostAddVisualGraphLink(string fromId, int fromPinIdx, string toId, int toPinIdx, string wireHex, bool isHotRuntime) {
        var lnk = new NodeGraphLinkData(fromId, fromPinIdx, toId, toPinIdx);
        if (wireHex != null && wireHex.Length > 0) {
            lnk.WireRgba = ParseUtil.ParseColor(wireHex);
        }
        this.StateMachineGraph.AddLink(lnk);
        this.GraphLinkCount = this.GraphLinkCount + 1;
    }

    public int GraphVisibleNodeCount() { return this.GraphNodeCount; }
    public int GraphVisibleLinkCount() { return this.GraphLinkCount; }
    public int GraphActiveRuntimeNodeCount() { return this.GraphActiveRuntimeCount; }
    public bool IsGraphShaderPreviewVisible() {
        return this.GraphShaderPreviewBox != null && this.GraphShaderPreviewBox.Visibility == Visibility.Visible;
    }
    public string GetGraphDomainBadgeText() { return this.GraphDomainName; }

    public void HostActivateDockPane(string paneId) {
        this.MainDock.ActivatePane(paneId);
    }
}
