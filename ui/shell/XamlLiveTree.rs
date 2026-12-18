module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

// Read-only native tree for the in-process XAML sandbox. The shell carries
// the mount token and visual instance token, never an authored name as an ID.
public partial class StudioShell {
    public Button _btnInlineXamlLiveTree;
    public Button _btnGameXamlLiveTree;
    public Popup _liveXamlTreePopup;
    public StackPanel _liveXamlTreeRows;
    public TextBlock _liveXamlTreeStatus;
    public TextBlock _liveXamlTreeSelection;
    public Button _liveXamlTreePickButton;
    public Button _liveXamlTreeGoButton;
    public Button[] _liveXamlTreeRowButtons;
    public string[] _liveXamlTreeRowKeys;
    public string _liveXamlTreeWorld = "";
    public string _liveXamlTreeSurface = "";
    public string _liveXamlTreeArmed = "";
    public int _liveXamlTreeCount = 0;
    public int _liveXamlTreeSelected = -1;
    public int _liveXamlTreeSelectedGen = -1;
    public int _liveXamlTreeSourceLine = 0;
    public string _liveXamlTreeSelectedName = "";
    public string _liveXamlTreeSuppressUp = "";

    public Button MakeLiveXamlTreeButton(string surface) {
        var self = this;
        var btn = this.MakeTinyButton("Live Tree", "Inspect the live XAML tree (read-only)", "Theme.BgInput", "Theme.TextSecondary", "");
        btn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_live_tree_refresh", self.LiveXamlTreeSurfacePayload(surface));
        };
        return btn;
    }

    public string LiveXamlTreeSurfacePayload(string surface) {
        return this.EncodePayloadPair("extra.surface", surface) +
            this.EncodePayloadPair("extra.world", this._liveXamlTreeWorld);
    }

    public string LiveXamlTreeNodePayload(int node, int gen) {
        return this.LiveXamlTreeSurfacePayload(this._liveXamlTreeSurface) +
            this.EncodePayloadPair("extra.node", EditorMath.IntToStr(node)) +
            this.EncodePayloadPair("extra.nodeGen", EditorMath.IntToStr(gen));
    }

    public void EnsureLiveXamlTreePopup() {
        if (this._liveXamlTreePopup != null) { return; }
        var self = this;
        this._liveXamlTreePopup = new Popup();
        this._liveXamlTreePopup.Placement = "Bottom";
        this._liveXamlTreePopup.StaysOpen = false;
        var card = new Border();
        card.Width = 332.0f;
        card.Padding = new Thickness(9.0f);
        this.StyleFloatingOverlaySurface(card, 6.0f);
        var stack = new StackPanel();
        stack.Spacing = 5.0f;
        stack.AddChild(new TextBlock("Live XAML Visual Tree"));
        var actions = new StackPanel();
        actions.Orientation = Orientation.Horizontal;
        actions.Spacing = 5.0f;
        this._liveXamlTreePickButton = this.MakeTinyButton("Pick on surface", "Inspect a click without sending it to the running app", "Theme.BgInput", "Theme.TextSecondary", "");
        this._liveXamlTreePickButton.Click += (object s, RoutedEventArgs e) => {
            if (self._liveXamlTreeWorld.Length == 0) { return; }
            self._liveXamlTreeArmed = self._liveXamlTreeSurface;
            self._liveXamlTreeSuppressUp = "";
            self.SyncLiveXamlPickButton();
            self._liveXamlTreePopup.IsOpen = false;
        };
        var refresh = this.MakeTinyButton("Refresh", "Read the current mounted tree", "Theme.BgInput", "Theme.TextSecondary", "");
        refresh.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_live_tree_refresh", self.LiveXamlTreeSurfacePayload(self._liveXamlTreeSurface));
        };
        this._liveXamlTreeGoButton = this.MakeTinyButton("Go to source", "Reveal the proven source location", "Theme.BgInput", "Theme.TextSecondary", "");
        this._liveXamlTreeGoButton.IsEnabled = false;
        this._liveXamlTreeGoButton.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_live_tree_reveal",
                self.LiveXamlTreeNodePayload(self._liveXamlTreeSelected, self._liveXamlTreeSelectedGen));
        };
        actions.AddChild(this._liveXamlTreePickButton);
        actions.AddChild(refresh);
        actions.AddChild(this._liveXamlTreeGoButton);
        stack.AddChild(actions);
        this._liveXamlTreeStatus = new TextBlock("");
        this._liveXamlTreeStatus.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._liveXamlTreeStatus, "Theme.TextMuted");
        stack.AddChild(this._liveXamlTreeStatus);
        this._liveXamlTreeSelection = new TextBlock("");
        this._liveXamlTreeSelection.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._liveXamlTreeSelection, "Theme.TextPrimary");
        stack.AddChild(this._liveXamlTreeSelection);
        var scroll = new ScrollViewer();
        scroll.Height = 260.0f;
        scroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._liveXamlTreeRows = new StackPanel();
        scroll.Content = this._liveXamlTreeRows;
        stack.AddChild(scroll);
        card.Child = stack;
        this._liveXamlTreePopup.Child = card;
    }

    public void HostBeginLiveXamlTree(string surface, string world, string status, bool open) {
        this.EnsureLiveXamlTreePopup();
        if (this._liveXamlTreeWorld != world || this._liveXamlTreeSurface != surface) {
            this._liveXamlTreeArmed = "";
            this.SyncLiveXamlPickButton();
        }
        this._liveXamlTreeWorld = world;
        this._liveXamlTreeSurface = surface;
        this._liveXamlTreeStatus.Text = status;
        this._liveXamlTreeRows.ClearChildren();
        this._liveXamlTreeRowButtons = new Button[0];
        this._liveXamlTreeRowKeys = new string[0];
        this._liveXamlTreeCount = 0;
        this._liveXamlTreeSelected = -1;
        this._liveXamlTreeSelectedGen = -1;
        this._liveXamlTreeSelectedName = "";
        this._liveXamlTreeSourceLine = 0;
        this._liveXamlTreeSelection.Text = "";
        this._liveXamlTreeGoButton.IsEnabled = false;
        this._liveXamlTreePickButton.IsEnabled = world.Length > 0;
        if (open) {
            this._liveXamlTreePopup.PlacementTarget = surface == "inline" ? this._btnInlineXamlLiveTree : this._btnGameXamlLiveTree;
        }
    }

    public void HostAddLiveXamlNode(int node, int gen, int depth, string kind, string name, int line) {
        var self = this;
        string caption = kind + (name.Length > 0 ? "  #" + name : "") + (line > 0 ? "  (line " + EditorMath.IntToStr(line) + ")" : "");
        var row = this.MakeTinyButton(caption, "Inspect this runtime instance", "Theme.Transparent", "Theme.TextSecondary", "");
        row.HorizontalAlignment = HorizontalAlignment.Stretch;
        row.HorizontalContentAlignment = HorizontalAlignment.Left;
        row.Padding = new Thickness(5.0f + (float)EditorMath.Mini(depth, 10) * 11.0f, 2.0f, 4.0f, 2.0f);
        int capNode = node;
        int capGen = gen;
        // Bind the row to the exact displayed mount, even if a delayed event
        // runs after a refresh has replaced the contents.
        string payload = this.LiveXamlTreeNodePayload(capNode, capGen);
        row.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("xaml_live_tree_select", payload); };
        this._liveXamlTreeRows.AddChild(row);
        this._liveXamlTreeRowButtons.Push(row);
        this._liveXamlTreeRowKeys.Push(EditorMath.IntToStr(node) + ":" + EditorMath.IntToStr(gen));
        this._liveXamlTreeCount += 1;
    }

    public void HostSetLiveXamlSelection(int node, int gen, string kind, string name,
                                        float width, float height, bool hitTest, int line, string runtimeSummary) {
        this._liveXamlTreeSelected = node;
        this._liveXamlTreeSelectedGen = gen;
        this._liveXamlTreeSelectedName = name;
        this._liveXamlTreeSourceLine = line;
        string key = EditorMath.IntToStr(node) + ":" + EditorMath.IntToStr(gen);
        string summarySuffix = (runtimeSummary != null && runtimeSummary.Length > 0) ? ("\n" + runtimeSummary) : "";
        this._liveXamlTreeSelection.Text = kind + (name.Length > 0 ? "  #" + name : "") +
            "  [" + key + "]  " + this.FormatFixed2(width) + " x " + this.FormatFixed2(height) +
            (hitTest ? "  |  hit-test on" : "  |  hit-test off") +
            (line > 0 ? "  |  XAML line " + EditorMath.IntToStr(line) : "  |  Source not verified") +
            summarySuffix;
        this._liveXamlTreeGoButton.IsEnabled = line > 0;
        for (int i = 0; i < this._liveXamlTreeRowKeys.Length; i += 1) {
            if (this._liveXamlTreeRowKeys[i] == key) {
                this.BindThemeBackground(this._liveXamlTreeRowButtons[i], "Theme.BgSelected");
                break;
            }
        }
    }

    public void HostLiveXamlTreeLimited() {
        this._liveXamlTreeStatus.Text = "Showing first 180 visuals. Pick on the surface to inspect any visible visual.";
    }

    public void HostCommitLiveXamlTree() {
        if (this._liveXamlTreePopup.PlacementTarget != null) { this._liveXamlTreePopup.IsOpen = true; }
    }

    public void SyncLiveXamlPickButton() {
        if (this._btnInlineXamlLiveTree != null) {
            this._btnInlineXamlLiveTree.SetContent(this._liveXamlTreeArmed == "inline" ? "Picking..." : "Live Tree");
        }
        if (this._btnGameXamlLiveTree != null) {
            this._btnGameXamlLiveTree.SetContent(this._liveXamlTreeArmed == "game" ? "Picking..." : "Live Tree");
        }
    }

    public bool CancelLiveXamlPick(string surface) {
        if (this._liveXamlTreeArmed != surface) { return false; }
        this._liveXamlTreeArmed = "";
        this.SyncLiveXamlPickButton();
        return true;
    }

    public bool InterceptLiveXamlPointer(string surface, string phase, ViewportInputEventArgs e) {
        if (phase == "up" && this._liveXamlTreeSuppressUp == surface) {
            this._liveXamlTreeSuppressUp = "";
            return true;
        }
        if (phase == "down") { this._liveXamlTreeSuppressUp = ""; }
        if (this._liveXamlTreeArmed != surface) { return false; }
        if (phase == "down" && e.Button == 0) {
            this._liveXamlTreeSuppressUp = surface;
            this.CancelLiveXamlPick(surface);
            string payload = this.LiveXamlTreeSurfacePayload(surface) +
                this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX)) +
                this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY));
            this.DispatchCommand("xaml_live_tree_pick", payload);
        }
        return true;
    }

    public void HostLiveXamlPreviewChanged(string surface) {
        if (this._liveXamlTreeSurface != surface) { return; }
        bool reopen = this._liveXamlTreePopup != null && this._liveXamlTreePopup.IsOpen;
        this.HostResetLiveXamlTree(surface);
        if (reopen) { this.DispatchCommand("xaml_live_tree_refresh", this.LiveXamlTreeSurfacePayload(surface)); }
    }

    public void HostResetLiveXamlTree(string surface) {
        this.CancelLiveXamlPick(surface);
        if (this._liveXamlTreeSuppressUp == surface) { this._liveXamlTreeSuppressUp = ""; }
        if (this._liveXamlTreeSurface != surface) { return; }
        this._liveXamlTreeWorld = "";
        this._liveXamlTreeSelected = -1;
        this._liveXamlTreeCount = 0;
        this._liveXamlTreeSourceLine = 0;
        if (this._liveXamlTreePopup != null) { this._liveXamlTreePopup.IsOpen = false; }
    }

    public void HostRevealLiveXamlSource(int line, int column) {
        if (this._liveXamlTreePopup != null) { this._liveXamlTreePopup.IsOpen = false; }
        if (this._xamlSplitMode == 0) { this.SetXamlSplitViewMode(1); }
        this.HostGotoXamlLine(line, column);
    }
}
