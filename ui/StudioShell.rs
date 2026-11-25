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

    public ViewportSurface SceneViewport;
    public CodeEditorView CodeWorkbench;
    public Grid XamlSplitPane;
    public Border XamlLiveCanvasHost;
    public CodeEditorView XamlCodeWorkbench;
    public PropertyGrid EntityInspector;
    public NodeGraphCanvas StateMachineGraph;
    public StackPanel OutlinerList;
    public StackPanel AssetListPanel;
    public TextBox AssetSearchBox;
    public TextBlock PrefabIsolationBanner;
    public TextBlock ConsoleOutput;
    public TextBlock ProfilerStatsText;
    public Slider ProfilerRewindSlider;
    public TextBlock SequencerStatsText;
    public Slider SequencerTimeSlider;

    private CodeDiagnosticItem[] _cachedDiags;
    private InspectorPropertyItem[] _stagingInspector;
    private bool _viewportRightDown = false;
    public bool _suppressSliderEvents = false;

    // Asset Browser staging & filter cache
    private string[] _assetPaths;
    private string[] _assetKinds;
    private bool[] _assetIsPrefab;
    public string _assetFilterText = "";

    // Dynamic localized buttons + dock panes
    private Button _btnAddCube;
    private Button _btnAddSprite;
    private Button _btnDupEnt;
    private Button _btnDelEnt;
    private Button _btnAssetRefresh;
    private Button _btnExitIsolation;
    private Button _btnProfCapture;
    private Button _btnProfPrev;
    private Button _btnProfLatest;
    private Button _btnProfClear;
    private Button _btnSeqPlay;
    private Button _btnSeqPause;
    private Button _btnSeqStop;
    private Button _btnSeqAddKey;

    private DockPane _paneOutliner;
    private DockPane _paneViewport;
    private DockPane _paneScript;
    private DockPane _paneXaml;
    private DockPane _paneInspector;
    private DockPane _paneAssets;
    private DockPane _paneConsole;
    private DockPane _paneGraph;
    private DockPane _paneSequencer;
    private DockPane _paneProfiler;

    // C++ <-> Aero.UI Host Command Mailbox
    public int CommandSeq = 0;
    public string PendingCommand = "";
    public string PendingPropPath = "";
    public float PendingFloatVal = 0.0f;
    public bool PendingBoolVal = false;
    public string PendingValueKind = "float";
    public int PendingEditPhase = 1;
    public string PendingTextPayload = "";
    public string PendingAssetPath = "";
    public int PendingRewindIndex = 0;
    public float PendingSequencerTime = 0.0f;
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
        this.PendingCommand = "";
        this.PendingPropPath = "";
        this.PendingValueKind = "float";
        this.PendingTextPayload = "";
        this.PendingAssetPath = "";
        this.ActiveLanguageCode = "en";

        ToolTipService.EnsureInstalled();
        this._vm = new StudioShellViewModel();
        this.DataContext = this._vm;
        this.InitializeComponent();
        BindingEngine.Flush();

        var self = this;
        this._cachedDiags = new CodeDiagnosticItem[0];
        this._stagingInspector = new InspectorPropertyItem[0];
        this._assetPaths = new string[0];
        this._assetKinds = new string[0];
        this._assetIsPrefab = new bool[0];

        this.SceneViewport = new ViewportSurface();
        this.SceneViewport.TextureUri = "viewport://scene_main";
        this.SceneViewport.OverlayBadgeText = "3D Perspective | Edit Mode";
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

        this.CodeWorkbench = new CodeEditorView();
        this.CodeWorkbench.Language = "rs";
        this.CodeWorkbench.SaveRequested += (object s, EventArgs e) => {
            self.RequestSaveScript();
        };

        this.XamlCodeWorkbench = new CodeEditorView();
        this.XamlCodeWorkbench.Language = "xaml";
        this.XamlCodeWorkbench.SaveRequested += (object s, EventArgs e) => {
            self.EnqueueCommand("save_xaml");
        };

        // Split-Screen Live XAML Designer: Left Live Visual Canvas + Right Lossless XAML Source Editor
        this.XamlSplitPane = new Grid();
        this.XamlSplitPane.SetColumnDefinitions("*,*");
        this.XamlSplitPane.ColumnSpacing = 6.0f;
        this.XamlLiveCanvasHost = new Border();
        this.XamlLiveCanvasHost.Background = new SolidColorBrush("#FF0F172A");
        this.XamlLiveCanvasHost.BorderBrush = new SolidColorBrush("#FF334155");
        this.XamlLiveCanvasHost.BorderThickness = new Thickness(1.0f);
        this.XamlLiveCanvasHost.Padding = new Thickness(12.0f);
        UIElement.SetGridColumn(this.XamlLiveCanvasHost, 0);
        UIElement.SetGridColumn(this.XamlCodeWorkbench, 1);
        this.XamlSplitPane.AddChild(this.XamlLiveCanvasHost);
        this.XamlSplitPane.AddChild(this.XamlCodeWorkbench);

        this.EntityInspector = new PropertyGrid();
        this.EntityInspector.PropertyEdited += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorEdited(e);
        };
        this.EntityInspector.PropertyCommitted += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorCommitted(e);
        };
        this.EntityInspector.PropertyRevertRequested += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorRevert(e);
        };

        this.StateMachineGraph = new NodeGraphCanvas();

        // Outliner Pane (CRUD Bar + Entity List)
        var outlinerHost = new Grid();
        outlinerHost.SetRowDefinitions("36,*");
        var outlinerBar = new StackPanel();
        outlinerBar.Orientation = Orientation.Horizontal;
        outlinerBar.Spacing = 4.0f;
        outlinerBar.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridRow(outlinerBar, 0);

        this._btnAddCube = this.MakeMiniButton("+Cube", "Create New 3D Cube Entity", "#FF1E293B", "#FFE2E8F0", "create_cube");
        this._btnAddSprite = this.MakeMiniButton("+Sprite", "Create New 2D Sprite Entity", "#FF1E293B", "#FFE2E8F0", "create_sprite");
        this._btnDupEnt = this.MakeMiniButton("Dup", "Duplicate Selected Entity (Ctrl+D)", "#FF1E293B", "#FFE2E8F0", "duplicate_entity");
        this._btnDelEnt = this.MakeMiniButton("Del", "Delete Selected Entity (Delete)", "#FF7F1D1D", "#FFFEE2E2", "delete_entity");
        outlinerBar.AddChild(this._btnAddCube);
        outlinerBar.AddChild(this._btnAddSprite);
        outlinerBar.AddChild(this._btnDupEnt);
        outlinerBar.AddChild(this._btnDelEnt);

        var outlinerScroll = new ScrollViewer();
        UIElement.SetGridRow(outlinerScroll, 1);
        this.OutlinerList = new StackPanel();
        this.OutlinerList.Orientation = Orientation.Vertical;
        this.OutlinerList.Spacing = 4.0f;
        this.OutlinerList.Margin = new Thickness(6.0f);
        outlinerScroll.Content = this.OutlinerList;
        outlinerHost.AddChild(outlinerBar);
        outlinerHost.AddChild(outlinerScroll);

        // Asset Browser Pane (Search + Refresh + Prefab Isolation Exit + Scrollable Asset List)
        var assetHost = new Grid();
        assetHost.SetRowDefinitions("36,*");
        var assetBar = new StackPanel();
        assetBar.Orientation = Orientation.Horizontal;
        assetBar.Spacing = 6.0f;
        assetBar.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridRow(assetBar, 0);

        this.AssetSearchBox = new TextBox();
        this.AssetSearchBox.PlaceholderText = "Filter assets...";
        this.AssetSearchBox.Width = 180.0f;
        this.AssetSearchBox.Height = 26.0f;
        this.AssetSearchBox.Padding = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
        this.AssetSearchBox.FontSize = 11.5f;
        this.AssetSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._assetFilterText = self.AssetSearchBox.Text == null ? "" : self.AssetSearchBox.Text.Trim().ToLower();
            self.RebuildAssetRows();
        };
        assetBar.AddChild(this.AssetSearchBox);

        this._btnAssetRefresh = this.MakeMiniButton("Refresh", "Rescan Project Assets Folder", "#FF1E293B", "#FFE2E8F0", "refresh_assets");
        this._btnExitIsolation = this.MakeMiniButton("Exit Isolation", "Exit Prefab Isolation & Return to Active Scene", "#FF7C3AED", "#FFFFFFFF", "exit_prefab_isolation");
        assetBar.AddChild(this._btnAssetRefresh);
        assetBar.AddChild(this._btnExitIsolation);

        this.PrefabIsolationBanner = new TextBlock();
        this.PrefabIsolationBanner.Text = "";
        this.PrefabIsolationBanner.FontSize = 11.0f;
        this.PrefabIsolationBanner.Foreground = new SolidColorBrush("#FFFBBF24");
        this.PrefabIsolationBanner.VerticalAlignment = VerticalAlignment.Center;
        assetBar.AddChild(this.PrefabIsolationBanner);

        var assetScroll = new ScrollViewer();
        UIElement.SetGridRow(assetScroll, 1);
        this.AssetListPanel = new StackPanel();
        this.AssetListPanel.Orientation = Orientation.Vertical;
        this.AssetListPanel.Spacing = 3.0f;
        this.AssetListPanel.Margin = new Thickness(6.0f);
        assetScroll.Content = this.AssetListPanel;
        assetHost.AddChild(assetBar);
        assetHost.AddChild(assetScroll);

        // Console Pane
        var consoleBorder = new Border();
        consoleBorder.Background = new SolidColorBrush("#FF0B1120");
        consoleBorder.Padding = new Thickness(8.0f);
        this.ConsoleOutput = new TextBlock();
        this.ConsoleOutput.FontSize = 12.0f;
        this.ConsoleOutput.Foreground = new SolidColorBrush("#FFCBD5E1");
        this.ConsoleOutput.Text = "[AeroStudio] Initialized dual-domain workbench.";
        consoleBorder.Child = this.ConsoleOutput;

        // Sequencer Timeline Pane
        var seqHost = new Grid();
        seqHost.SetRowDefinitions("36,28,*");
        var seqBar = new StackPanel();
        seqBar.Orientation = Orientation.Horizontal;
        seqBar.Spacing = 6.0f;
        seqBar.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridRow(seqBar, 0);

        this._btnSeqPlay = this.MakeMiniButton("Seq Play", "Play Sequencer Timeline", "#FF16A34A", "#FFFFFFFF", "seq_play");
        this._btnSeqPause = this.MakeMiniButton("Seq Pause", "Pause Sequencer Timeline", "#FFD97706", "#FFFFFFFF", "seq_pause");
        this._btnSeqStop = this.MakeMiniButton("Seq Stop", "Stop Sequencer & Rewind to Start", "#FFDC2626", "#FFFFFFFF", "seq_stop");
        this._btnSeqAddKey = this.MakeMiniButton("+Key Pos.X", "Insert Transform Position.X Keyframe at Current Time", "#FF2563EB", "#FFFFFFFF", "seq_add_key_pos_x");
        seqBar.AddChild(this._btnSeqPlay);
        seqBar.AddChild(this._btnSeqPause);
        seqBar.AddChild(this._btnSeqStop);
        seqBar.AddChild(this._btnSeqAddKey);

        this.SequencerTimeSlider = new Slider();
        this.SequencerTimeSlider.Minimum = 0.0f;
        this.SequencerTimeSlider.Maximum = 2.0f;
        this.SequencerTimeSlider.Value = 0.0f;
        this.SequencerTimeSlider.Margin = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(this.SequencerTimeSlider, 1);
        this.SequencerTimeSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressSliderEvents) {
                self.PendingSequencerTime = e.NewValue;
                self.EnqueueCommand("seq_seek");
            }
        };

        var seqStatsBorder = new Border();
        seqStatsBorder.Background = new SolidColorBrush("#FF0B1120");
        seqStatsBorder.Padding = new Thickness(8.0f);
        UIElement.SetGridRow(seqStatsBorder, 2);
        this.SequencerStatsText = new TextBlock();
        this.SequencerStatsText.FontSize = 12.0f;
        this.SequencerStatsText.Foreground = new SolidColorBrush("#FF94A3B8");
        this.SequencerStatsText.Text = "Sequencer Ready (0.00s / 2.00s)";
        seqStatsBorder.Child = this.SequencerStatsText;
        seqHost.AddChild(seqBar);
        seqHost.AddChild(this.SequencerTimeSlider);
        seqHost.AddChild(seqStatsBorder);

        // Profiler & RSBS Time-Travel Rewind Pane
        var profilerHost = new Grid();
        profilerHost.SetRowDefinitions("36,28,*");
        var profBar = new StackPanel();
        profBar.Orientation = Orientation.Horizontal;
        profBar.Spacing = 6.0f;
        profBar.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        UIElement.SetGridRow(profBar, 0);

        this._btnProfCapture = this.MakeMiniButton("Capture", "Capture World State Snapshot Now", "#FF0F766E", "#FFFFFFFF", "profiler_capture");
        this._btnProfPrev = this.MakeMiniButton("<< Rewind", "Rewind to Previous Snapshot", "#FF2563EB", "#FFFFFFFF", "profiler_rewind_prev");
        this._btnProfLatest = this.MakeMiniButton("Latest", "Jump to Latest Captured Snapshot", "#FF1E293B", "#FFE2E8F0", "profiler_rewind_latest");
        this._btnProfClear = this.MakeMiniButton("Clear", "Clear All Recorded Rewind Snapshots", "#FF7F1D1D", "#FFFEE2E2", "profiler_clear");
        profBar.AddChild(this._btnProfCapture);
        profBar.AddChild(this._btnProfPrev);
        profBar.AddChild(this._btnProfLatest);
        profBar.AddChild(this._btnProfClear);

        this.ProfilerRewindSlider = new Slider();
        this.ProfilerRewindSlider.Minimum = 0.0f;
        this.ProfilerRewindSlider.Maximum = 1.0f;
        this.ProfilerRewindSlider.Value = 0.0f;
        this.ProfilerRewindSlider.Margin = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(this.ProfilerRewindSlider, 1);
        this.ProfilerRewindSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressSliderEvents) {
                self.PendingRewindIndex = EditorMath.RoundToInt(e.NewValue);
                self.EnqueueCommand("profiler_rewind_index");
            }
        };

        var profilerBorder = new Border();
        profilerBorder.Background = new SolidColorBrush("#FF0B1120");
        profilerBorder.Padding = new Thickness(8.0f);
        UIElement.SetGridRow(profilerBorder, 2);
        this.ProfilerStatsText = new TextBlock();
        this.ProfilerStatsText.FontSize = 12.0f;
        this.ProfilerStatsText.Foreground = new SolidColorBrush("#FF38BDF8");
        this.ProfilerStatsText.Text = "Frame Profiler & RSBS Time-Travel Rewind Ring Ready";
        profilerBorder.Child = this.ProfilerStatsText;
        profilerHost.AddChild(profBar);
        profilerHost.AddChild(this.ProfilerRewindSlider);
        profilerHost.AddChild(profilerBorder);

        // Register all DockingWorkspace Panes
        this._paneOutliner = this.MainDock.RegisterPane("outliner", "Outliner", outlinerHost, DockZone.Left);
        this._paneViewport = this.MainDock.RegisterPane("viewport", "Scene Viewport", this.SceneViewport, DockZone.Center);
        this._paneScript = this.MainDock.RegisterPane("script", "Code (.rs)", this.CodeWorkbench, DockZone.Center);
        this._paneXaml = this.MainDock.RegisterPane("xaml", "XAML Split Designer", this.XamlSplitPane, DockZone.Center);
        this._paneInspector = this.MainDock.RegisterPane("inspector", "Inspector", this.EntityInspector, DockZone.Right);
        this._paneAssets = this.MainDock.RegisterPane("assets", "Assets", assetHost, DockZone.Bottom);
        this._paneConsole = this.MainDock.RegisterPane("console", "Console & Diagnostics", consoleBorder, DockZone.Bottom);
        this._paneGraph = this.MainDock.RegisterPane("agraph", "Visual Graph (.agraph)", this.StateMachineGraph, DockZone.Bottom);
        this._paneSequencer = this.MainDock.RegisterPane("sequencer", "Sequencer", seqHost, DockZone.Bottom);
        this._paneProfiler = this.MainDock.RegisterPane("profiler", "Profiler & Rewind", profilerHost, DockZone.Bottom);
        this.MainDock.LeftSplitRatio = 0.22f;
        this.MainDock.ActivatePane("viewport");
        this.MainDock.ActivatePane("console");

        // Toolbar Event Wiring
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
        this.RefreshLocalizedDynamicUi();
    }

    private Button MakeMiniButton(string fallbackText, string fallbackTip, string bgHex, string fgHex, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var btn = new Button();
        btn.SetContent(fallbackText);
        btn.SetToolTip(fallbackTip);
        btn.FontSize = 11.5f;
        btn.Height = 26.0f;
        btn.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        btn.Background = new SolidColorBrush(bgHex);
        btn.Foreground = new SolidColorBrush(fgHex);
        btn.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand(capturedCmd); };
        return btn;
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
        this.ApplyLocButton(this._btnAddCube, "BtnAddCube", "+Cube", "TipAddCube", "Create New 3D Cube Entity");
        this.ApplyLocButton(this._btnAddSprite, "BtnAddSprite", "+Sprite", "TipAddSprite", "Create New 2D Sprite Entity");
        this.ApplyLocButton(this._btnDupEnt, "BtnDup", "Dup", "TipDup", "Duplicate Selected Entity (Ctrl+D)");
        this.ApplyLocButton(this._btnDelEnt, "BtnDel", "Del", "TipDel", "Delete Selected Entity (Delete)");
        this.ApplyLocButton(this._btnAssetRefresh, "BtnRefresh", "Refresh", "TipRefresh", "Rescan Project Assets Folder");
        this.ApplyLocButton(this._btnExitIsolation, "BtnExitIsolation", "Exit Isolation", "TipExitIsolation", "Exit Prefab Isolation & Return to Active Scene");
        this.ApplyLocButton(this._btnProfCapture, "BtnCapture", "Capture", "TipCapture", "Capture World State Snapshot Now");
        this.ApplyLocButton(this._btnProfPrev, "BtnRewindPrev", "<< Rewind", "TipRewindPrev", "Rewind to Previous Snapshot");
        this.ApplyLocButton(this._btnProfLatest, "BtnRewindLatest", "Latest", "TipRewindLatest", "Jump to Latest Captured Snapshot");
        this.ApplyLocButton(this._btnProfClear, "BtnClear", "Clear", "TipClear", "Clear All Recorded Rewind Snapshots");
        this.ApplyLocButton(this._btnSeqPlay, "BtnSeqPlay", "Seq Play", "TipSeqPlay", "Play Sequencer Timeline");
        this.ApplyLocButton(this._btnSeqPause, "BtnSeqPause", "Seq Pause", "TipSeqPause", "Pause Sequencer Timeline");
        this.ApplyLocButton(this._btnSeqStop, "BtnSeqStop", "Seq Stop", "TipSeqStop", "Stop Sequencer & Rewind to Start");
        this.ApplyLocButton(this._btnSeqAddKey, "BtnSeqAddKey", "+Key Pos.X", "TipSeqAddKey", "Insert Transform Position.X Keyframe at Current Time");

        if (this._paneOutliner != null) { this._paneOutliner.Title = this.LocText("PaneOutliner", "Outliner"); }
        if (this._paneViewport != null) { this._paneViewport.Title = this.LocText("PaneViewport", "Scene Viewport"); }
        if (this._paneScript != null) { this._paneScript.Title = this.LocText("PaneScript", "Code (.rs)"); }
        if (this._paneXaml != null) { this._paneXaml.Title = this.LocText("PaneXaml", "XAML Split Designer"); }
        if (this._paneInspector != null) { this._paneInspector.Title = this.LocText("PaneInspector", "Inspector"); }
        if (this._paneAssets != null) { this._paneAssets.Title = this.LocText("PaneAssets", "Assets"); }
        if (this._paneConsole != null) { this._paneConsole.Title = this.LocText("PaneConsole", "Console & Diagnostics"); }
        if (this._paneGraph != null) { this._paneGraph.Title = this.LocText("PaneGraph", "Visual Graph (.agraph)"); }
        if (this._paneSequencer != null) { this._paneSequencer.Title = this.LocText("PaneSequencer", "Sequencer"); }
        if (this._paneProfiler != null) { this._paneProfiler.Title = this.LocText("PaneProfiler", "Profiler & Rewind"); }

        this.RefreshDockGroupTabHeaders(DockZone.Left);
        this.RefreshDockGroupTabHeaders(DockZone.Center);
        this.RefreshDockGroupTabHeaders(DockZone.Right);
        this.RefreshDockGroupTabHeaders(DockZone.Bottom);
        this.RebuildAssetRows();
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

    public void OnShellPreviewKeyDown(KeyEventArgs e) {
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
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
            this.PendingTextPayload = this.CodeWorkbench.Text;
            this.EnqueueCommand("save_all");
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
        this.EnqueueCommand("select_entity");
    }

    // Host -> UI synchronization entry points invoked by StudioWorkbenchSession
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

    public void HostSetConsoleText(string text) {
        this.ConsoleOutput.Text = text;
    }

    public void HostSetScriptBuffer(string code) {
        this.CodeWorkbench.Text = code;
    }

    public string HostGetScriptBuffer() {
        return this.CodeWorkbench.Text;
    }

    public void HostSetXamlBuffer(string xamlCode) {
        this.XamlCodeWorkbench.Text = xamlCode;
        if (xamlCode != null && xamlCode.Length > 0) {
            UIElement parsedPreview = XamlReader.Parse(xamlCode);
            if (parsedPreview != null) {
                this.XamlLiveCanvasHost.Child = parsedPreview;
            }
        }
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

    public void HostClearOutliner() {
        this.OutlinerList.ClearChildren();
    }

    public void HostAddOutlinerEntity(int entityId, string displayName, bool isSelected) {
        var self = this;
        int capturedId = entityId;
        var btn = new Button();
        string safeName = displayName == null ? "" : displayName;
        btn.SetContent(safeName);
        btn.SetToolTip(safeName);
        btn.FontSize = 12.0f;
        btn.Height = 28.0f;
        btn.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        btn.HorizontalAlignment = HorizontalAlignment.Stretch;
        btn.HorizontalContentAlignment = HorizontalAlignment.Left;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        btn.Background = new SolidColorBrush(isSelected ? "#FF1D4ED8" : "#FF1E293B");
        btn.Foreground = new SolidColorBrush("#FFF8FAFC");
        btn.Click += (object s, RoutedEventArgs e) => {
            self.SelectEntityFromOutliner(capturedId);
        };
        this.OutlinerList.AddChild(btn);
    }

    public void HostClearAssets() {
        this._assetPaths = new string[0];
        this._assetKinds = new string[0];
        this._assetIsPrefab = new bool[0];
    }

    public void HostAddAsset(string relPath, string kindTag, bool isPrefab) {
        this._assetPaths.Push(relPath == null ? "" : relPath);
        this._assetKinds.Push(kindTag == null ? "Asset" : kindTag);
        this._assetIsPrefab.Push(isPrefab);
    }

    public void HostCommitAssets() {
        this.RebuildAssetRows();
    }

    public void HostSetPrefabIsolationBanner(bool active, string prefabPath) {
        if (this.PrefabIsolationBanner != null) {
            this.PrefabIsolationBanner.Text = active ? ("[ISOLATION: " + (prefabPath == null ? "" : prefabPath) + "]") : "";
        }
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

        string filter = this._assetFilterText == null ? "" : this._assetFilterText;
        for (int i = 0; i < this._assetPaths.Length; i += 1) {
            string p = this._assetPaths[i] == null ? "" : this._assetPaths[i];
            string k = this._assetKinds[i] == null ? "Asset" : this._assetKinds[i];
            bool isPref = this._assetIsPrefab[i];
            if (filter.Length > 0) {
                if (!p.ToLower().Contains(filter) && !k.ToLower().Contains(filter)) {
                    continue;
                }
            }
            string capturedPath = p;
            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 6.0f;

            var tag = new TextBlock();
            tag.Text = "[" + k + "] " + p;
            tag.FontSize = 11.5f;
            tag.Width = 280.0f;
            tag.Foreground = new SolidColorBrush("#FFE2E8F0");
            tag.VerticalAlignment = VerticalAlignment.Center;
            row.AddChild(tag);

            var openBtn = this.MakeAssetRowButton(openLbl, openTip, "#FF1E293B", "#FFE2E8F0", capturedPath, "open_asset");
            row.AddChild(openBtn);
            if (isPref) {
                row.AddChild(this.MakeAssetRowButton(spawnLbl, spawnTip, "#FF0F766E", "#FFFFFFFF", capturedPath, "instantiate_prefab"));
                row.AddChild(this.MakeAssetRowButton(isolateLbl, isolateTip, "#FF7C3AED", "#FFFFFFFF", capturedPath, "enter_prefab_isolation"));
            }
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
        btn.FontSize = 11.5f;
        btn.Height = 24.0f;
        btn.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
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

    public void HostAddInspectorInt(string category, string propPath, string label, int val, bool ov) {
        var item = new InspectorPropertyItem(category, propPath, label, "int");
        item.FloatX = (float)val;
        item.Step = 1.0f;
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

    public void HostClearStateGraph() {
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
    }

    public void HostAddStateGraphLink(string fromId, string toId) {
        this.StateMachineGraph.AddLink(new NodeGraphLinkData(fromId, 0, toId, 0));
    }

    public void HostActivateDockPane(string paneId) {
        this.MainDock.ActivatePane(paneId);
    }
}
