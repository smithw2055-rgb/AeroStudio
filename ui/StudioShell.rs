module AeroStudio.Shell;

import Aero.UI;
import Aero.Native;

public partial class StudioShell : Window {
    public ViewportSurface SceneViewport;
    public CodeEditorView CodeWorkbench;
    public Grid XamlSplitPane;
    public Border XamlLiveCanvasHost;
    public CodeEditorView XamlCodeWorkbench;
    public PropertyGrid EntityInspector;
    public NodeGraphCanvas StateMachineGraph;
    public StackPanel OutlinerList;
    public TextBlock ConsoleOutput;
    public TextBlock ProfilerStatsText;
    private CodeDiagnosticItem[] _cachedDiags;

    // C++ <-> Aero.UI Host Command Mailbox
    public int CommandSeq = 0;
    public string PendingCommand = "";
    public string PendingPropPath = "";
    public float PendingFloatVal = 0.0f;
    public string PendingTextPayload = "";
    public float LastViewportClickX = 0.0f;
    public float LastViewportClickY = 0.0f;
    public int SelectedEntityId = 0;

    public StudioShell() {
        this.InitializeComponent();
        var self = this;
        this._cachedDiags = new CodeDiagnosticItem[0];

        this.SceneViewport = new ViewportSurface();
        this.SceneViewport.TextureUri = "viewport://scene_main";
        this.SceneViewport.OverlayBadgeText = "3D Perspective | Edit Mode";
        this.SceneViewport.ViewportPointerDown += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerDown(e);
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
        this.EntityInspector.PropertyCommitted += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorCommitted(e);
        };
        this.EntityInspector.PropertyRevertRequested += (object s, ValueEditLifecycleEventArgs e) => {
            self.OnInspectorRevert(e);
        };

        this.StateMachineGraph = new NodeGraphCanvas();

        var outlinerScroll = new ScrollViewer();
        this.OutlinerList = new StackPanel();
        this.OutlinerList.Orientation = Orientation.Vertical;
        this.OutlinerList.Spacing = 4.0f;
        this.OutlinerList.Margin = new Thickness(6.0f);
        outlinerScroll.Content = this.OutlinerList;

        var consoleBorder = new Border();
        consoleBorder.Background = new SolidColorBrush("#FF0B1120");
        consoleBorder.Padding = new Thickness(8.0f);
        this.ConsoleOutput = new TextBlock();
        this.ConsoleOutput.FontSize = 12.0f;
        this.ConsoleOutput.Foreground = new SolidColorBrush("#FFCBD5E1");
        this.ConsoleOutput.Text = "[AeroStudio] Initialized dual-domain workbench.";
        consoleBorder.Child = this.ConsoleOutput;

        var profilerBorder = new Border();
        profilerBorder.Background = new SolidColorBrush("#FF0B1120");
        profilerBorder.Padding = new Thickness(8.0f);
        this.ProfilerStatsText = new TextBlock();
        this.ProfilerStatsText.FontSize = 12.0f;
        this.ProfilerStatsText.Foreground = new SolidColorBrush("#FF38BDF8");
        this.ProfilerStatsText.Text = "Frame Profiler & RSBS Time-Travel Rewind Ring Ready";
        profilerBorder.Child = this.ProfilerStatsText;

        this.MainDock.RegisterPane("outliner", "Outliner", outlinerScroll, DockZone.Left);
        this.MainDock.RegisterPane("viewport", "Scene Viewport", this.SceneViewport, DockZone.Center);
        this.MainDock.RegisterPane("script", "Code (.rs)", this.CodeWorkbench, DockZone.Center);
        this.MainDock.RegisterPane("xaml", "XAML Split Designer", this.XamlSplitPane, DockZone.Center);
        this.MainDock.RegisterPane("inspector", "Inspector", this.EntityInspector, DockZone.Right);
        this.MainDock.RegisterPane("console", "Console & Diagnostics", consoleBorder, DockZone.Bottom);
        this.MainDock.RegisterPane("agraph", "Visual Graph (.agraph)", this.StateMachineGraph, DockZone.Bottom);
        this.MainDock.RegisterPane("profiler", "Profiler & Rewind", profilerBorder, DockZone.Bottom);
        this.MainDock.ActivatePane("viewport");

        this.BtnUndo.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("undo"); };
        this.BtnRedo.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("redo"); };
        this.BtnSave.Click += (object s, RoutedEventArgs e) => { self.RequestSaveScript(); };
        this.BtnPlay.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("play"); };
        this.BtnPause.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("pause"); };
        this.BtnStep.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("step"); };
        this.BtnStop.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("stop"); };
        this.BtnKeepStop.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("stop_keep"); };
        this.BtnToggle2D3D.Click += (object s, RoutedEventArgs e) => { self.EnqueueCommand("toggle_2d_3d"); };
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
        this.EnqueueCommand("viewport_pick");
    }

    public void OnInspectorCommitted(ValueEditLifecycleEventArgs e) {
        this.PendingPropPath = e.PropertyPath;
        this.PendingFloatVal = e.NewValue;
        this.PendingTextPayload = e.NewText;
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
        var lbl = new TextBlock();
        lbl.Text = displayName;
        lbl.FontSize = 12.0f;
        lbl.Foreground = new SolidColorBrush("#FFF8FAFC");
        btn.Content = lbl;
        btn.Height = 26.0f;
        btn.HorizontalAlignment = HorizontalAlignment.Stretch;
        btn.Background = new SolidColorBrush(isSelected ? "#FF1D4ED8" : "#FF1E293B");
        btn.Foreground = new SolidColorBrush("#FFF8FAFC");
        btn.Click += (object s, RoutedEventArgs e) => {
            self.SelectEntityFromOutliner(capturedId);
        };
        this.OutlinerList.AddChild(btn);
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
