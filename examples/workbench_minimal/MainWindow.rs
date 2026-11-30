module AeroStudio;

import Aero.UI;
import Aero.UI.Workbench;

public partial class MainWindow : Window {
    public ViewportSurface SceneViewport;
    public CodeEditorView SourceEditor;
    public PropertyGrid InspectorPane;
    public NodeGraphCanvas GraphCanvas;
    public int SnapshotCount = 0;

    public MainWindow() {
        InitializeComponent();
        var self = this;

        var outliner = new StackPanel();
        outliner.Spacing = 4.0f;
        outliner.Margin = new Thickness(8.0f);
        var rootItem = new TextBlock();
        rootItem.Text = "Window (MainWindow)";
        rootItem.Foreground = new SolidColorBrush("#FFF8FAFC");
        outliner.AddChild(rootItem);
        var dockItem = new TextBlock();
        dockItem.Text = "  DockingWorkspace (Workspace)";
        dockItem.Foreground = new SolidColorBrush("#FF94A3B8");
        outliner.AddChild(dockItem);

        SceneViewport = new ViewportSurface();
        SceneViewport.TextureUri = "viewport://studio_preview";
        SceneViewport.OverlayBadgeText = "AeroStudio | Live Viewport";

        SourceEditor = new CodeEditorView();
        SourceEditor.Language = "xaml";
        SourceEditor.Text = "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\">\n  <Grid />\n</Window>";

        InspectorPane = new PropertyGrid();
        var props = new InspectorPropertyItem[3];
        var p0 = new InspectorPropertyItem("Layout", "Window.Width", "Width", "float");
        p0.FloatX = 1360.0f;
        p0.Step = 10.0f;
        props[0] = p0;

        var p1 = new InspectorPropertyItem("Layout", "Window.Height", "Height", "float");
        p1.FloatX = 820.0f;
        p1.Step = 10.0f;
        props[1] = p1;

        var p2 = new InspectorPropertyItem("Identity", "Window.Title", "Title", "string");
        p2.StringValue = "AeroStudio";
        props[2] = p2;
        InspectorPane.SetProperties(props);
        InspectorPane.PropertyCommitted += (object s, ValueEditLifecycleEventArgs e) => {
            if (self.StatusText != null) {
                self.StatusText.Text = "Updated " + e.PropertyPath;
            }
        };

        GraphCanvas = new NodeGraphCanvas();
        var nSrc = new NodeGraphNodeData("xaml_dom", "XAML DOM", 36.0f, 36.0f);
        var outs = new string[1];
        outs[0] = "VisualTree";
        nSrc.Outputs = outs;
        var nDst = new NodeGraphNodeData("rhi_out", "RHI Frame", 240.0f, 48.0f);
        var ins = new string[1];
        ins[0] = "Present";
        nDst.Inputs = ins;
        GraphCanvas.AddNode(nSrc);
        GraphCanvas.AddNode(nDst);
        GraphCanvas.AddLink(new NodeGraphLinkData("xaml_dom", 0, "rhi_out", 0));

        if (Workspace != null) {
            Workspace.RegisterPane("hierarchy", "Hierarchy", outliner, DockZone.Left);
            Workspace.RegisterPane("viewport", "Scene Viewport", SceneViewport, DockZone.Center);
            Workspace.RegisterPane("xaml_code", "XAML Source", SourceEditor, DockZone.Center);
            Workspace.RegisterPane("inspector", "Inspector", InspectorPane, DockZone.Right);
            Workspace.RegisterPane("pipeline", "Pipeline Graph", GraphCanvas, DockZone.Bottom);
        }
    }

    public void OnSaveSnapshotClick(object sender, RoutedEventArgs e) {
        SnapshotCount = SnapshotCount + 1;
        if (StatusText != null) {
            StatusText.Text = "Saved layout snapshot #" + SnapshotCount;
        }
    }

    public string GetLoadedPaneSummary() {
        return (SceneViewport != null && SourceEditor != null && InspectorPane != null && GraphCanvas != null)
            ? "STUDIO_OK"
            : "STUDIO_INCOMPLETE";
    }
}
