module Aero.UI.Workbench;
import Aero.UI;
import Aero.Native;
import RealScript.Math;

public class DockPane : ContentControl {
    public string PaneId { get; set; } = "";
    public string Title { get; set; } = "Pane";
    public bool CanClose { get; set; } = true;
    public bool SuppressSingleHeader { get; set; } = false;

    public DockPane() : base() {}
    public DockPane(string id, string title, UIElement content = null) : base() {
        PaneId = id == null ? "" : id;
        Title = title == null ? "Pane" : title;
        if (content != null) { Content = content; }
    }

    public override string GetTypeName() { return "DockPane"; }

    public override bool SetPropertyValue(string propName, DependencyObject value) {
        if (propName == "PaneId") { PaneId = DependencyObject.UnboxString(value, ""); return true; }
        if (propName == "Title") { Title = DependencyObject.UnboxString(value, "Pane"); return true; }
        if (propName == "CanClose") { CanClose = DependencyObject.UnboxBool(value, true); return true; }
        if (propName == "SuppressSingleHeader") { SuppressSingleHeader = DependencyObject.UnboxBool(value, false); return true; }
        return base.SetPropertyValue(propName, value);
    }

    public override DependencyObject GetPropertyValue(string propName) {
        if (propName == "PaneId") { return DependencyObject.BoxString(PaneId); }
        if (propName == "Title") { return DependencyObject.BoxString(Title); }
        if (propName == "CanClose") { return DependencyObject.BoxBool(CanClose); }
        if (propName == "SuppressSingleHeader") { return DependencyObject.BoxBool(SuppressSingleHeader); }
        return base.GetPropertyValue(propName);
    }
}

public class DockTabGroup : Control {
    private static int _nextGroupSeqId = 1;
    internal int _groupSeqId = 0;
    private DockPane[] _panes;
    private int _selectedIndex = -1;
    private Grid _rootGrid;
    private Border _headerBar;
    private StackPanel _tabStrip;
    private Border _contentHost;
    internal DockingWorkspace _ownerWorkspace;
    internal string _zoneTag = "D";
    private bool _maximizedDetached = false;
    private bool _headerSuppressed = false;

    public event EventHandler ActivePaneChanged;

    public DockTabGroup() : base() {
        _groupSeqId = _nextGroupSeqId;
        _nextGroupSeqId += 1;
        _panes = new DockPane[0];
        Background = new SolidColorBrush("#FF1E1E1E");
        SetResourceReference("Background", "Theme.BgPanel");
        BorderBrush = new SolidColorBrush("#FF333337");
        SetResourceReference("BorderBrush", "Theme.Border");
        BorderThickness = new Thickness(1.0f);

        _rootGrid = new Grid();
        _rootGrid.SetRowDefinitions("26,*");
        AddChild(_rootGrid);

        var headerBar = new Border();
        this._headerBar = headerBar;
        headerBar.Background = new SolidColorBrush("#FF252526");
        headerBar.SetResourceReference("Background", "Theme.BgHeader");
        headerBar.BorderBrush = new SolidColorBrush("#FF333337");
        headerBar.SetResourceReference("BorderBrush", "Theme.Border");
        headerBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        UIElement.SetGridRow(headerBar, 0);

        _tabStrip = new StackPanel();
        _tabStrip.Orientation = Orientation.Horizontal;
        _tabStrip.Spacing = 0.0f;
        headerBar.Child = _tabStrip;
        _rootGrid.AddChild(headerBar);

        _contentHost = new Border();
        _contentHost.Background = new SolidColorBrush("#FF1E1E1E");
        _contentHost.SetResourceReference("Background", "Theme.BgPanel");
        UIElement.SetGridRow(_contentHost, 1);
        _rootGrid.AddChild(_contentHost);
    }

    private Border[] _tabBorders = new Border[0];
    private TextBlock[] _tabLabels = new TextBlock[0];

    public override string GetTypeName() { return "DockTabGroup"; }

    public int PaneCount() { return _panes.Length; }
    public DockPane[] Panes() { return _panes; }
    internal float TabSpacing() { return _tabStrip != null ? _tabStrip.Spacing : 0.0f; }
    internal UIElement TabStripPanel() { return _tabStrip; }
    public UIElement[] TabButtons() { return _tabStrip != null ? _tabStrip.Children() : new UIElement[0]; }

    public int IndexOfPane(string paneId) {
        if (paneId == null || paneId.Length == 0) { return -1; }
        for (int i = 0; i < _panes.Length; i += 1) {
            if (_panes[i].PaneId == paneId) { return i; }
        }
        return -1;
    }

    public bool MovePaneToIndex(int fromIdx, int toIdx) {
        if (fromIdx < 0 || fromIdx >= _panes.Length || toIdx < 0 || toIdx >= _panes.Length || fromIdx == toIdx) {
            return false;
        }
        DockPane active = ActivePane();
        DockPane moved = _panes[fromIdx];
        _panes.RemoveAt(fromIdx);
        _panes.Insert(toIdx, moved);
        if (active != null) {
            for (int i = 0; i < _panes.Length; i += 1) {
                if (_panes[i].PaneId == active.PaneId) {
                    _selectedIndex = i;
                    break;
                }
            }
        }
        RebuildTabStrip();
        return true;
    }

    internal void ClearAllPanesSilent() {
        _panes.Clear();
        _selectedIndex = -1;
        RebuildTabStrip();
    }

    internal void SetPanesBatch(DockPane[] panes, string activePaneId) {
        _panes.Clear();
        _selectedIndex = -1;
        if (panes != null) {
            for (int i = 0; i < panes.Length; i += 1) {
                DockPane p = panes[i];
                if (p == null) { continue; }
                _panes.Push(p);
                if (activePaneId != null && activePaneId.Length > 0 && p.PaneId == activePaneId) {
                    _selectedIndex = _panes.Length - 1;
                }
            }
        }
        if (_selectedIndex < 0 && _panes.Length > 0) {
            _selectedIndex = 0;
        }
        RebuildTabStrip();
    }

    internal void SetMaximizedDetached(bool detached) {
        _maximizedDetached = detached;
        SyncTabSelectionAndContent();
    }

    public int SelectedIndex {
        get { return _selectedIndex; }
        set {
            int next = _panes.Length == 0 ? -1 : EditorMath.Clampi(value, 0, _panes.Length - 1);
            if (_selectedIndex == next) { return; }
            _selectedIndex = next;
            SyncTabSelectionAndContent();
            ActivePaneChanged(this, EventArgs.Empty());
        }
    }

    public DockPane ActivePane() {
        if (_selectedIndex >= 0 && _selectedIndex < _panes.Length) {
            return _panes[_selectedIndex];
        }
        return null;
    }

    public void AddPane(DockPane pane, bool selectIt = true) {
        if (pane == null) { return; }
        int existing = IndexOfPane(pane.PaneId);
        if (existing >= 0) {
            if (selectIt) { SelectedIndex = existing; }
            return;
        }
        _panes.Push(pane);
        bool selChanged = false;
        if (_selectedIndex < 0 || selectIt) {
            _selectedIndex = _panes.Length - 1;
            selChanged = true;
        }
        RebuildTabStrip();
        if (selChanged) {
            ActivePaneChanged(this, EventArgs.Empty());
        }
    }

    public bool RemovePaneById(string paneId) {
        if (paneId == null || paneId.Length == 0) { return false; }
        for (int i = 0; i < _panes.Length; i += 1) {
            if (_panes[i].PaneId == paneId) {
                _panes.RemoveAt(i);
                if (i < _selectedIndex) {
                    _selectedIndex -= 1;
                } else if (_selectedIndex >= _panes.Length) {
                    _selectedIndex = _panes.Length - 1;
                }
                RebuildTabStrip();
                return true;
            }
        }
        return false;
    }

    public bool SelectPaneById(string paneId) {
        for (int i = 0; i < _panes.Length; i += 1) {
            if (_panes[i].PaneId == paneId) {
                if (_selectedIndex == i) {
                    ActivePaneChanged(this, EventArgs.Empty());
                } else {
                    SelectedIndex = i;
                }
                return true;
            }
        }
        return false;
    }

    private void RebuildTabStrip() {
        if (_tabStrip == null || _contentHost == null) { return; }
        _tabStrip.ClearChildren();
        _tabBorders.Clear();
        _tabLabels.Clear();
        DockTabGroup self = this;
        var pad = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        var topBorder = new Thickness(0.0f, 2.0f, 0.0f, 0.0f);
        for (int i = 0; i < _panes.Length; i += 1) {
            int capturedIdx = i;
            DockPane p = _panes[i];

            var tabBtn = new Border();
            tabBtn.Height = 26.0f;
            tabBtn.Padding = pad;
            tabBtn.BorderThickness = topBorder;

            var lbl = new TextBlock();
            lbl.Text = p.Title;
            lbl.FontSize = 12.0f;
            lbl.FontWeight = "Normal";
            lbl.TextTrimming = TextTrimming.CharacterEllipsis;
            lbl.VerticalAlignment = VerticalAlignment.Center;
            tabBtn.Child = lbl;

            tabBtn.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (self._ownerWorkspace != null && e != null && e.ClickCount >= 2 && self._ownerWorkspace.IsPaneMaximized) {
                    self.SelectedIndex = capturedIdx;
                    self._ownerWorkspace.ToggleMaximizePane(p.PaneId);
                    e.Handled = true;
                    return;
                }
                if (self._ownerWorkspace != null) {
                    self._ownerWorkspace.PrepareTabDragSlots(self);
                }
                self.SelectedIndex = capturedIdx;
                if (self._ownerWorkspace != null) {
                    self._ownerWorkspace.BeginTabDragCandidate(self, p, e.X, e.Y);
                    if (e != null && e.ClickCount >= 2) {
                        self._ownerWorkspace.MarkTabDoubleClickCandidate();
                    }
                }
                e.Handled = true;
            };
            tabBtn.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
                if (p != null && p.CanClose) {
                    if (self._ownerWorkspace != null) {
                        self._ownerWorkspace.RequestClosePane(p.PaneId);
                    } else {
                        self.RemovePaneById(p.PaneId);
                    }
                }
                if (e != null) { e.Handled = true; }
            };
            Border capturedTabBtn = tabBtn;
            tabBtn.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                self.SelectedIndex = capturedIdx;
                var cm = new ContextMenu();
                cm.Effect = null;
                cm.MarkLocalProperty("Effect");
                cm.Background = new SolidColorBrush("#FF2A2A2D");
                cm.SetResourceReference("Background", "Theme.BgSurface");
                cm.BorderBrush = new SolidColorBrush("#FF333337");
                cm.SetResourceReference("BorderBrush", "Theme.Border");
                cm.BorderThickness = new Thickness(1.0f);
                cm.MarkLocalProperty("BorderThickness");
                cm.CornerRadius = new CornerRadius(6.0f);
                cm.MarkLocalProperty("CornerRadius");
                cm.Padding = new Thickness(4.0f);
                cm.MarkLocalProperty("Padding");

                var miClose = new MenuItem();
                miClose.SetHeader("Close");
                miClose.FontSize = 12.0f;
                miClose.Padding = new Thickness(8.0f, 4.0f, 10.0f, 4.0f);
                miClose.MarkLocalProperty("Padding");
                miClose.CornerRadius = new CornerRadius(4.0f);
                miClose.MarkLocalProperty("CornerRadius");
                miClose.IsEnabled = p != null && p.CanClose;
                miClose.Click += (object ms, RoutedEventArgs me) => {
                    if (p == null || !p.CanClose) { return; }
                    if (self._ownerWorkspace != null) {
                        self._ownerWorkspace.RequestClosePane(p.PaneId);
                    } else {
                        self.RemovePaneById(p.PaneId);
                    }
                };

                var miMax = new MenuItem();
                miMax.SetHeader("Maximize / Restore");
                miMax.FontSize = 12.0f;
                miMax.Padding = new Thickness(8.0f, 4.0f, 10.0f, 4.0f);
                miMax.MarkLocalProperty("Padding");
                miMax.CornerRadius = new CornerRadius(4.0f);
                miMax.MarkLocalProperty("CornerRadius");
                miMax.Click += (object ms, RoutedEventArgs me) => {
                    self.SelectedIndex = capturedIdx;
                    if (self._ownerWorkspace != null && p != null) {
                        self._ownerWorkspace.ToggleMaximizePane(p.PaneId);
                    }
                };

                cm.AddItem(miClose);
                cm.AddItem(miMax);
                cm.RefreshDynamicResourcesRecursive();
                cm.Open(capturedTabBtn, e != null ? e.X : 0.0f, e != null ? e.Y : 0.0f);
                if (e != null) { e.Handled = true; }
            };
            _tabBorders.Push(tabBtn);
            _tabLabels.Push(lbl);
            _tabStrip.AddChild(tabBtn);
        }
        SyncTabSelectionAndContent();
    }

    public void RefreshTabTitles() {
        for (int i = 0; i < _panes.Length && i < _tabLabels.Length; i += 1) {
            if (_panes[i] != null && _tabLabels[i] != null) {
                _tabLabels[i].Text = _panes[i].Title;
            }
        }
    }

    private void SyncTabSelectionAndContent() {
        if (_tabStrip == null || _contentHost == null) { return; }
        if (_tabBorders.Length != _panes.Length) {
            RebuildTabStrip();
            return;
        }
        for (int i = 0; i < _panes.Length; i += 1) {
            bool active = (i == _selectedIndex);
            _tabBorders[i].Background = active ? new SolidColorBrush("#FF1E1E1E") : ThemePalette.Transparent();
            _tabBorders[i].SetResourceReference("Background", active ? "Theme.BgPanel" : "Theme.Transparent");
            _tabBorders[i].BorderBrush = active ? new SolidColorBrush("#FF007ACC") : ThemePalette.Transparent();
            _tabBorders[i].SetResourceReference("BorderBrush", active ? "Theme.Accent" : "Theme.Transparent");
            _tabLabels[i].Foreground = active ? new SolidColorBrush("#FFECECEC") : new SolidColorBrush("#FF85858A");
            _tabLabels[i].SetResourceReference("Foreground", active ? "Theme.TextPrimary" : "Theme.TextMuted");
            _tabLabels[i].Text = _panes[i].Title;
        }

        UIElement nextChild = null;
        if (!_maximizedDetached) {
            DockPane cur = ActivePane();
            if (cur != null) {
                object rawContent = cur.Content;
                if (rawContent is UIElement) {
                    nextChild = rawContent as UIElement;
                } else {
                    nextChild = cur;
                }
            }
        }
        bool wantSuppress = (!_maximizedDetached && _panes.Length == 1 && _panes[0] != null && _panes[0].SuppressSingleHeader);
        if (wantSuppress != _headerSuppressed) {
            _headerSuppressed = wantSuppress;
            if (_rootGrid != null) {
                _rootGrid.SetRowDefinitions(wantSuppress ? "0,*" : "26,*");
            }
            if (_headerBar != null) {
                _headerBar.Visibility = wantSuppress ? Visibility.Collapsed : Visibility.Visible;
            }
        }
        if (_contentHost.Child != nextChild) {
            _contentHost.Child = nextChild;
        }
    }
}

public class DockSplitNode : Control {
    private static int _nextSplitSeqId = 1;
    internal int _splitSeqId = 0;
    private Orientation _orientation = Orientation.Horizontal;
    private float _splitRatio = 0.5f;
    private UIElement _first;
    private UIElement _second;
    private Grid _grid;
    private Thumb _splitter;
    private bool _secondCollapsed = false;

    public bool IsSecondCollapsed { get { return _secondCollapsed; } }

    internal void SetSecondCollapsed(bool collapsed) {
        if (_secondCollapsed == collapsed) { return; }
        _secondCollapsed = collapsed;
        UpdateStarWeights();
    }

    public DockSplitNode() : base() {
        _splitSeqId = _nextSplitSeqId;
        _nextSplitSeqId += 1;
        InitSplitVisuals();
        RebuildSplitLayout();
    }

    public DockSplitNode(Orientation orientation, float ratio, UIElement first, UIElement second) : base() {
        _splitSeqId = _nextSplitSeqId;
        _nextSplitSeqId += 1;
        _orientation = orientation;
        _splitRatio = Math.Clampf(ratio, 0.1f, 0.9f);
        _first = first;
        _second = second;
        InitSplitVisuals();
        RebuildSplitLayout();
    }

    private void InitSplitVisuals() {
        _grid = new Grid();
        AddChild(_grid);

        _splitter = new Thumb();
        _splitter.Background = new SolidColorBrush("#FF161618");
        _splitter.SetResourceReference("Background", "Theme.BgCanvas");
        DockSplitNode self = this;
        _splitter.DragDelta += (object s, DragDeltaEventArgs e) => {
            self.HandleSplitterDrag(e.HorizontalChange, e.VerticalChange);
        };
    }

    internal void HandleSplitterDrag(float dx, float dy) {
        if (_orientation == Orientation.Horizontal) {
            float totalW = Math.Maxf(100.0f, ActualWidth);
            SplitRatio = Math.Clampf(_splitRatio + (dx / totalW), 0.1f, 0.9f);
        } else {
            float totalH = Math.Maxf(100.0f, ActualHeight);
            SplitRatio = Math.Clampf(_splitRatio + (dy / totalH), 0.1f, 0.9f);
        }
    }

    public override string GetTypeName() { return "DockSplitNode"; }

    public Orientation Orientation {
        get { return _orientation; }
        set { _orientation = value; RebuildSplitLayout(); }
    }
    public float SplitRatio {
        get { return _splitRatio; }
        set { _splitRatio = Math.Clampf(value, 0.1f, 0.9f); UpdateStarWeights(); }
    }
    public UIElement First {
        get { return _first; }
        set { _first = value; RebuildSplitLayout(); }
    }
    public UIElement Second {
        get { return _second; }
        set { _second = value; RebuildSplitLayout(); }
    }

    private static bool SameSplitChild(UIElement a, UIElement b) {
        if (a == null && b == null) { return true; }
        if (a == null || b == null) { return false; }
        if (a is DockTabGroup && b is DockTabGroup) {
            return (a as DockTabGroup)._groupSeqId == (b as DockTabGroup)._groupSeqId;
        }
        if (a is DockSplitNode && b is DockSplitNode) {
            return (a as DockSplitNode)._splitSeqId == (b as DockSplitNode)._splitSeqId;
        }
        return a.__nativeHandle == b.__nativeHandle;
    }

    internal bool ReplaceChild(UIElement oldChild, UIElement newChild) {
        if (SameSplitChild(_first, oldChild)) {
            _first = newChild;
            RebuildSplitLayout();
            return true;
        }
        if (SameSplitChild(_second, oldChild)) {
            _second = newChild;
            RebuildSplitLayout();
            return true;
        }
        return false;
    }

    internal void ReplaceFirstInPlace(UIElement newFirst) {
        if (SameSplitChild(_first, newFirst)) { return; }
        if (_grid != null && _first != null) {
            _grid.RemoveChild(_first);
        }
        _first = newFirst;
        if (_grid != null && _first != null) {
            UIElement.SetGridRow(_first, 0);
            UIElement.SetGridColumn(_first, 0);
            _grid.AddChild(_first);
        }
    }

    internal void DetachChildrenForCollapse() {
        _first = null;
        _second = null;
        if (_grid != null) {
            _grid.ClearChildren();
        }
    }

    private void UpdateStarWeights() {
        if (_grid == null) { return; }
        float r0 = Math.Maxf(0.05f, _splitRatio);
        float r1 = Math.Maxf(0.05f, 1.0f - _splitRatio);
        if (_splitter != null) {
            _splitter.Visibility = _secondCollapsed ? Visibility.Collapsed : Visibility.Visible;
        }
        if (_second != null) {
            _second.Visibility = _secondCollapsed ? Visibility.Collapsed : Visibility.Visible;
        }
        if (_orientation == Orientation.Horizontal) {
            if (_grid.ColumnDefinitions.Count() == 3) {
                if (_secondCollapsed) {
                    _grid.ColumnDefinitions.Get(0).Width = GridLength.FromStar(1.0f);
                    _grid.ColumnDefinitions.Get(1).Width = GridLength.FromPixel(0.0f);
                    _grid.ColumnDefinitions.Get(2).Width = GridLength.FromPixel(0.0f);
                } else {
                    _grid.ColumnDefinitions.Get(0).Width = GridLength.FromStar(r0);
                    _grid.ColumnDefinitions.Get(1).Width = GridLength.FromPixel(4.0f);
                    _grid.ColumnDefinitions.Get(2).Width = GridLength.FromStar(r1);
                }
                _grid.SyncGridTracks();
            }
        } else {
            if (_grid.RowDefinitions.Count() == 3) {
                if (_secondCollapsed) {
                    _grid.RowDefinitions.Get(0).Height = GridLength.FromStar(1.0f);
                    _grid.RowDefinitions.Get(1).Height = GridLength.FromPixel(0.0f);
                    _grid.RowDefinitions.Get(2).Height = GridLength.FromPixel(0.0f);
                } else {
                    _grid.RowDefinitions.Get(0).Height = GridLength.FromStar(r0);
                    _grid.RowDefinitions.Get(1).Height = GridLength.FromPixel(4.0f);
                    _grid.RowDefinitions.Get(2).Height = GridLength.FromStar(r1);
                }
                _grid.SyncGridTracks();
            }
        }
    }

    private void RebuildSplitLayout() {
        if (_grid == null) { return; }
        _grid.ClearChildren();
        _grid.ClearRowDefinitions();
        _grid.ClearColumnDefinitions();

        float r0 = Math.Maxf(0.05f, _splitRatio);
        float r1 = Math.Maxf(0.05f, 1.0f - _splitRatio);

        if (_orientation == Orientation.Horizontal) {
            _grid.ColumnDefinitions.AddNoSync(ColumnDefinition.Star(r0));
            _grid.ColumnDefinitions.AddNoSync(ColumnDefinition.Pixel(4.0f));
            _grid.ColumnDefinitions.AddNoSync(ColumnDefinition.Star(r1));
            _grid.SyncGridTracks();
            _splitter.Width = 4.0f;
            _splitter.Height = ParseUtil.NaN();
            if (_first != null) { UIElement.SetGridRow(_first, 0); UIElement.SetGridColumn(_first, 0); _grid.AddChild(_first); }
            UIElement.SetGridRow(_splitter, 0); UIElement.SetGridColumn(_splitter, 1);
            _grid.AddChild(_splitter);
            if (_second != null) { UIElement.SetGridRow(_second, 0); UIElement.SetGridColumn(_second, 2); _grid.AddChild(_second); }
        } else {
            _grid.RowDefinitions.AddNoSync(RowDefinition.Star(r0));
            _grid.RowDefinitions.AddNoSync(RowDefinition.Pixel(4.0f));
            _grid.RowDefinitions.AddNoSync(RowDefinition.Star(r1));
            _grid.SyncGridTracks();
            _splitter.Height = 4.0f;
            _splitter.Width = ParseUtil.NaN();
            if (_first != null) { UIElement.SetGridRow(_first, 0); UIElement.SetGridColumn(_first, 0); _grid.AddChild(_first); }
            UIElement.SetGridRow(_splitter, 1); UIElement.SetGridColumn(_splitter, 0);
            _grid.AddChild(_splitter);
            if (_second != null) { UIElement.SetGridRow(_second, 2); UIElement.SetGridColumn(_second, 0); _grid.AddChild(_second); }
        }
        if (_secondCollapsed) {
            UpdateStarWeights();
        }
    }
}

internal class DockLayoutNodeDesc {
    public bool IsSplit = false;
    public Orientation Orient = Orientation.Horizontal;
    public float Ratio = 0.5f;
    public DockLayoutNodeDesc First;
    public DockLayoutNodeDesc Second;
    public string ZoneTag = "D";
    public string ActivePaneId = "";
    public string[] PaneIds;

    public DockLayoutNodeDesc() {
        PaneIds = new string[0];
    }
}

internal class DockParseCursor {
    public string Src = "";
    public int Pos = 0;
    public bool Failed = false;
}

public class DockingWorkspace : Control {
    private static int _nextWorkspaceSeqId = 1;
    internal int _workspaceSeqId = 0;
    private Grid _hostGrid;
    private UIElement _rootNode;
    private DockTabGroup _leftGroup;
    private DockTabGroup _centerGroup;
    private DockTabGroup _rightGroup;
    private DockTabGroup _bottomGroup;
    private DockSplitNode _mainHorizSplit;
    private DockSplitNode _centerBottomSplit;
    private DockSplitNode _centerRightSplit;
    private Dictionary<string, DockPane> _panesById;
    private Dictionary<string, int> _paneDefaultZones;

    private float _savedLeftRatio = 0.20f;
    private float _savedRightRatio = 0.74f;
    private float _savedBottomRatio = 0.72f;

    // Maximize / Restore host
    private string _maximizedPaneId = "";
    internal string _lastActivatedPaneId = "";
    private Border _maximizedHost;
    private TextBlock _maximizedTitle;
    private Border _maximizedContentHost;

    // Tab DnD & Dock Hints Overlay
    private Canvas _dockOverlayCanvas;
    private Border _dropPreviewBox;
    private Border _hintCenter;
    private Border _hintLeft;
    private Border _hintRight;
    private Border _hintTop;
    private Border _hintBottom;
    private Border _dragGhost;
    private TextBlock _dragGhostText;

    private bool _dragCandidateActive = false;
    private bool _isDraggingPane = false;
    private bool _dragDoubleClickCandidate = false;
    private bool _lastTabClickWasDrag = false;
    private DockTabGroup _dragSourceGroup;
    private DockPane _dragPane;
    private string _dragPaneId = "";
    private float _dragStartX = 0.0f;
    private float _dragStartY = 0.0f;
    private DockTabGroup _dropTargetGroup;
    private DockZone _hoveredDropZone = DockZone.Center;
    private float _dragTabStripOriginX = 0.0f;
    private float _dragGrabOffsetX = 0.0f;
    private float[] _dragTabSlotWidths;
    private bool _dragTabSlotValid = false;
    private int _dragTabSlotGroupSeqId = -1;

    public event EventHandler MaximizedStateChanged;
    public event DockPaneCloseEventHandler PaneCloseRequested;

    public DockingWorkspace() : base() {
        _workspaceSeqId = _nextWorkspaceSeqId;
        _nextWorkspaceSeqId += 1;
        Background = new SolidColorBrush("#FF161618");
        SetResourceReference("Background", "Theme.BgCanvas");
        _panesById = new Dictionary<string, DockPane>();
        _paneDefaultZones = new Dictionary<string, int>();
        _dragTabSlotWidths = new float[0];

        _hostGrid = new Grid();
        AddChild(_hostGrid);

        BuildMaximizeAndOverlayLayers();
        ResetDefaultIdeLayout();
    }

    public override string GetTypeName() { return "DockingWorkspace"; }

    private Border CreateHintBadge(string svgData) {
        var b = new Border();
        b.Width = 28.0f;
        b.Height = 28.0f;
        b.CornerRadius = new CornerRadius(5.0f);
        b.Background = new SolidColorBrush("#E81E1E1E");
        b.SetResourceReference("Background", "Theme.OverlayBg");
        b.BorderBrush = new SolidColorBrush("#FF3794FF");
        b.SetResourceReference("BorderBrush", "Theme.BorderFocus");
        b.BorderThickness = new Thickness(1.5f);
        b.IsHitTestVisible = false;
        var ic = new Path(svgData);
        ic.Width = 14.0f;
        ic.Height = 14.0f;
        ic.Stretch = Stretch.Uniform;
        ic.Fill = new SolidColorBrush("#FFECECEC");
        ic.SetResourceReference("Fill", "Theme.TextPrimary");
        ic.HorizontalAlignment = HorizontalAlignment.Center;
        ic.VerticalAlignment = VerticalAlignment.Center;
        ic.IsHitTestVisible = false;
        b.Child = ic;
        return b;
    }

    private void BuildMaximizeAndOverlayLayers() {
        DockingWorkspace self = this;
        _maximizedHost = new Border();
        _maximizedHost.Background = new SolidColorBrush("#FF1E1E1E");
        _maximizedHost.SetResourceReference("Background", "Theme.BgPanel");
        _maximizedHost.BorderBrush = new SolidColorBrush("#FF3794FF");
        _maximizedHost.SetResourceReference("BorderBrush", "Theme.BorderFocus");
        _maximizedHost.BorderThickness = new Thickness(1.0f);
        _maximizedHost.Visibility = Visibility.Collapsed;
        _maximizedHost.ZIndex = 100;
        UIElement.SetGridRow(_maximizedHost, 0);
        UIElement.SetGridColumn(_maximizedHost, 0);

        var maxGrid = new Grid();
        maxGrid.SetRowDefinitions("26,*");
        _maximizedHost.Child = maxGrid;

        var maxBar = new Border();
        maxBar.Background = new SolidColorBrush("#FF252526");
        maxBar.SetResourceReference("Background", "Theme.BgHeader");
        maxBar.BorderBrush = new SolidColorBrush("#FF333337");
        maxBar.SetResourceReference("BorderBrush", "Theme.Border");
        maxBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        maxBar.Padding = new Thickness(8.0f, 2.0f, 6.0f, 2.0f);
        maxBar.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e != null && e.ClickCount >= 2) {
                self.RestoreMaximizedPane();
                e.Handled = true;
            }
        };
        UIElement.SetGridRow(maxBar, 0);

        var maxBarGrid = new Grid();
        maxBarGrid.SetColumnDefinitions("*,Auto");
        _maximizedTitle = new TextBlock();
        _maximizedTitle.Text = "";
        _maximizedTitle.FontSize = 12.0f;
        _maximizedTitle.FontWeight = "SemiBold";
        _maximizedTitle.TextTrimming = TextTrimming.CharacterEllipsis;
        _maximizedTitle.Foreground = new SolidColorBrush("#FFECECEC");
        _maximizedTitle.SetResourceReference("Foreground", "Theme.TextPrimary");
        _maximizedTitle.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(_maximizedTitle, 0);
        maxBarGrid.AddChild(_maximizedTitle);

        var restoreBtn = new Button();
        var restoreIc = new Path("M8,3 H21 V16 H17 V14 H19 V5 H10 V7 H8 Z M3,8 H16 V21 H3 Z M5,10 V19 H14 V10 Z");
        restoreIc.Width = 13.0f;
        restoreIc.Height = 13.0f;
        restoreIc.Stretch = Stretch.Uniform;
        restoreIc.Fill = new SolidColorBrush("#FFC5C5C8");
        restoreIc.SetResourceReference("Fill", "Theme.TextSecondary");
        restoreIc.HorizontalAlignment = HorizontalAlignment.Center;
        restoreIc.VerticalAlignment = VerticalAlignment.Center;
        restoreIc.IsHitTestVisible = false;
        restoreBtn.Content = restoreIc;
        restoreBtn.Width = 24.0f;
        restoreBtn.Height = 22.0f;
        restoreBtn.Padding = new Thickness(0.0f);
        restoreBtn.CornerRadius = new CornerRadius(3.0f);
        restoreBtn.SetToolTip("Restore Pane");
        restoreBtn.Background = new SolidColorBrush("#FF303034");
        restoreBtn.SetResourceReference("Background", "Theme.BgInput");
        restoreBtn.BorderBrush = new SolidColorBrush("#FF333337");
        restoreBtn.SetResourceReference("BorderBrush", "Theme.Border");
        restoreBtn.Click += (object s, RoutedEventArgs e) => {
            self.RestoreMaximizedPane();
        };
        UIElement.SetGridColumn(restoreBtn, 1);
        maxBarGrid.AddChild(restoreBtn);
        maxBar.Child = maxBarGrid;
        maxGrid.AddChild(maxBar);

        _maximizedContentHost = new Border();
        _maximizedContentHost.Background = new SolidColorBrush("#FF1E1E1E");
        _maximizedContentHost.SetResourceReference("Background", "Theme.BgPanel");
        UIElement.SetGridRow(_maximizedContentHost, 1);
        maxGrid.AddChild(_maximizedContentHost);

        _dockOverlayCanvas = new Canvas();
        _dockOverlayCanvas.IsHitTestVisible = false;
        _dockOverlayCanvas.Visibility = Visibility.Collapsed;
        _dockOverlayCanvas.ZIndex = 9000;
        UIElement.SetGridRow(_dockOverlayCanvas, 0);
        UIElement.SetGridColumn(_dockOverlayCanvas, 0);

        _dropPreviewBox = new Border();
        _dropPreviewBox.Background = new SolidColorBrush("#223794FF");
        _dropPreviewBox.SetResourceReference("Background", "Theme.AccentSubtle");
        _dropPreviewBox.BorderBrush = new SolidColorBrush("#FF3794FF");
        _dropPreviewBox.SetResourceReference("BorderBrush", "Theme.BorderFocus");
        _dropPreviewBox.BorderThickness = new Thickness(2.0f);
        _dropPreviewBox.CornerRadius = new CornerRadius(3.0f);
        _dropPreviewBox.IsHitTestVisible = false;
        _dropPreviewBox.Visibility = Visibility.Collapsed;
        _dockOverlayCanvas.AddChild(_dropPreviewBox);

        _hintCenter = CreateHintBadge("M3,3 H21 V21 H3 Z M5,5 V19 H19 V5 Z M8,8 H16 V16 H8 Z");
        _hintLeft = CreateHintBadge("M3,3 H21 V21 H3 Z M11,5 V19 H19 V5 Z");
        _hintRight = CreateHintBadge("M3,3 H21 V21 H3 Z M5,5 V19 H13 V5 Z");
        _hintTop = CreateHintBadge("M3,3 H21 V21 H3 Z M5,11 V19 H19 V11 Z");
        _hintBottom = CreateHintBadge("M3,3 H21 V21 H3 Z M5,5 V13 H19 V5 Z");
        _dockOverlayCanvas.AddChild(_hintCenter);
        _dockOverlayCanvas.AddChild(_hintLeft);
        _dockOverlayCanvas.AddChild(_hintRight);
        _dockOverlayCanvas.AddChild(_hintTop);
        _dockOverlayCanvas.AddChild(_hintBottom);

        _dragGhost = new Border();
        _dragGhost.Background = new SolidColorBrush("#E81E1E1E");
        _dragGhost.SetResourceReference("Background", "Theme.OverlayBg");
        _dragGhost.BorderBrush = new SolidColorBrush("#FF3794FF");
        _dragGhost.SetResourceReference("BorderBrush", "Theme.BorderFocus");
        _dragGhost.BorderThickness = new Thickness(1.0f);
        _dragGhost.CornerRadius = new CornerRadius(3.0f);
        _dragGhost.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        _dragGhost.IsHitTestVisible = false;
        _dragGhostText = new TextBlock();
        _dragGhostText.FontSize = 11.0f;
        _dragGhostText.Foreground = new SolidColorBrush("#FFECECEC");
        _dragGhostText.SetResourceReference("Foreground", "Theme.TextPrimary");
        _dragGhost.Child = _dragGhostText;
        _dockOverlayCanvas.AddChild(_dragGhost);

        _hostGrid.AddChild(_maximizedHost);
        _hostGrid.AddChild(_dockOverlayCanvas);
    }

    private void WireGroup(DockTabGroup grp, string zoneTag) {
        if (grp == null) { return; }
        grp._ownerWorkspace = this;
        grp._zoneTag = zoneTag;
        DockingWorkspace self = this;
        DockTabGroup capturedGrp = grp;
        grp.ActivePaneChanged += (object s, EventArgs e) => {
            DockPane ap = capturedGrp.ActivePane();
            if (ap != null && ap.PaneId != null && ap.PaneId.Length > 0) {
                self._lastActivatedPaneId = ap.PaneId;
            }
        };
    }

    private static bool SameGroup(DockTabGroup a, DockTabGroup b) {
        if (a == null && b == null) { return true; }
        if (a == null || b == null) { return false; }
        return a._groupSeqId == b._groupSeqId;
    }

    private static bool SameSplit(DockSplitNode a, DockSplitNode b) {
        if (a == null && b == null) { return true; }
        if (a == null || b == null) { return false; }
        return a._splitSeqId == b._splitSeqId;
    }

    private static bool NodeIsGroup(UIElement node, DockTabGroup g) {
        if (node == null || g == null) { return false; }
        if (!(node is DockTabGroup)) { return false; }
        return (node as DockTabGroup)._groupSeqId == g._groupSeqId;
    }

    private static bool NodeIsSplit(UIElement node, DockSplitNode s) {
        if (node == null || s == null) { return false; }
        if (!(node is DockSplitNode)) { return false; }
        return (node as DockSplitNode)._splitSeqId == s._splitSeqId;
    }

    private static bool SameUi(UIElement a, UIElement b) {
        if (a == null && b == null) { return true; }
        if (a == null || b == null) { return false; }
        if (a is DockTabGroup && b is DockTabGroup) {
            return (a as DockTabGroup)._groupSeqId == (b as DockTabGroup)._groupSeqId;
        }
        if (a is DockSplitNode && b is DockSplitNode) {
            return (a as DockSplitNode)._splitSeqId == (b as DockSplitNode)._splitSeqId;
        }
        return a.__nativeHandle == b.__nativeHandle;
    }

    private static int ZoneToInt(DockZone zone) {
        if (zone == DockZone.Left) { return 1; }
        if (zone == DockZone.Right) { return 2; }
        if (zone == DockZone.Top) { return 3; }
        if (zone == DockZone.Bottom) { return 4; }
        return 0;
    }

    private void WireTreeGroups(UIElement node) {
        if (node == null) { return; }
        if (node is DockTabGroup) {
            var grp = node as DockTabGroup;
            if (grp._ownerWorkspace == null || grp._ownerWorkspace._workspaceSeqId != _workspaceSeqId) {
                WireGroup(grp, grp._zoneTag);
            }
            return;
        }
        if (node is DockSplitNode) {
            var sp = node as DockSplitNode;
            WireTreeGroups(sp.First);
            WireTreeGroups(sp.Second);
        }
    }

    public void ResetDefaultIdeLayout() {
        if (_maximizedPaneId.Length > 0) {
            RestoreMaximizedPane();
        }
        string[] keys = CollectPaneIdKeys();

        _leftGroup = new DockTabGroup();
        _centerGroup = new DockTabGroup();
        _rightGroup = new DockTabGroup();
        _bottomGroup = new DockTabGroup();

        WireGroup(_leftGroup, "L");
        WireGroup(_centerGroup, "C");
        WireGroup(_rightGroup, "R");
        WireGroup(_bottomGroup, "B");

        _centerBottomSplit = new DockSplitNode(Orientation.Vertical, _savedBottomRatio, _centerGroup, _bottomGroup);
        _centerRightSplit = new DockSplitNode(Orientation.Horizontal, _savedRightRatio, _centerBottomSplit, _rightGroup);
        _mainHorizSplit = new DockSplitNode(Orientation.Horizontal, _savedLeftRatio, _leftGroup, _centerRightSplit);
        SetRootDockNode(_mainHorizSplit);

        for (int i = 0; i < keys.Length; i += 1) {
            string pid = keys[i];
            if (!_panesById.ContainsKey(pid)) { continue; }
            DockPane p = _panesById[pid];
            DockZone z = DockZone.Center;
            if (_paneDefaultZones.ContainsKey(pid)) {
                int zi = _paneDefaultZones[pid];
                if (zi == 1) { z = DockZone.Left; }
                else if (zi == 2) { z = DockZone.Right; }
                else if (zi == 3) { z = DockZone.Top; }
                else if (zi == 4) { z = DockZone.Bottom; }
            }
            ZoneGroup(z).AddPane(p, false);
        }
    }

    private string[] CollectPaneIdKeys() {
        var keys = new string[0];
        DockTabGroup[] groups = CollectAllTabGroups();
        for (int gi = 0; gi < groups.Length; gi += 1) {
            DockPane[] ps = groups[gi].Panes();
            for (int pi = 0; pi < ps.Length; pi += 1) {
                if (ps[pi].PaneId != null && ps[pi].PaneId.Length > 0) {
                    keys.Push(ps[pi].PaneId);
                }
            }
        }
        return keys;
    }

    public UIElement RootDockNode() { return _rootNode; }

    public void SetRootDockNode(UIElement node) {
        if (_rootNode != null && _hostGrid != null) {
            _hostGrid.RemoveChild(_rootNode);
        }
        _rootNode = node;
        if (_rootNode != null && _hostGrid != null) {
            UIElement.SetGridRow(_rootNode, 0);
            UIElement.SetGridColumn(_rootNode, 0);
            _hostGrid.InsertChild(0, _rootNode);
            if (_maximizedPaneId.Length > 0) {
                _rootNode.Visibility = Visibility.Collapsed;
            } else {
                _rootNode.Visibility = Visibility.Visible;
            }
            WireTreeGroups(_rootNode);
        }
    }

    public DockTabGroup ZoneGroup(DockZone zone) {
        if (zone == DockZone.Left) { return _leftGroup; }
        if (zone == DockZone.Right) { return _rightGroup; }
        if (zone == DockZone.Bottom) { return _bottomGroup; }
        return _centerGroup;
    }

    private void CollectTabGroupsRecursive(UIElement node, DockTabGroup[] outGroups) {
        if (node == null) { return; }
        if (node is DockTabGroup) {
            outGroups.Push(node as DockTabGroup);
            return;
        }
        if (node is DockSplitNode) {
            var sp = node as DockSplitNode;
            CollectTabGroupsRecursive(sp.First, outGroups);
            CollectTabGroupsRecursive(sp.Second, outGroups);
        }
    }

    private DockTabGroup[] CollectAllTabGroups() {
        var res = new DockTabGroup[0];
        CollectTabGroupsRecursive(_rootNode, res);
        return res;
    }

    private bool IsNodeInTree(UIElement cur, UIElement target) {
        if (cur == null || target == null) { return false; }
        if (SameUi(cur, target)) { return true; }
        if (cur is DockSplitNode) {
            var sp = cur as DockSplitNode;
            return IsNodeInTree(sp.First, target) || IsNodeInTree(sp.Second, target);
        }
        return false;
    }

    private DockSplitNode FindParentSplit(UIElement cur, UIElement target) {
        if (cur == null || target == null) { return null; }
        if (cur is DockSplitNode) {
            var sp = cur as DockSplitNode;
            if (SameUi(sp.First, target) || SameUi(sp.Second, target)) { return sp; }
            DockSplitNode leftFound = FindParentSplit(sp.First, target);
            if (leftFound != null) { return leftFound; }
            return FindParentSplit(sp.Second, target);
        }
        return null;
    }

    private DockTabGroup FindGroupContainingPane(string paneId) {
        if (paneId == null || paneId.Length == 0) { return null; }
        DockTabGroup[] groups = CollectAllTabGroups();
        for (int i = 0; i < groups.Length; i += 1) {
            if (groups[i].IndexOfPane(paneId) >= 0) {
                return groups[i];
            }
        }
        return null;
    }

    private void CollapseEmptyGroup(DockTabGroup emptyGroup) {
        if (emptyGroup == null || NodeIsGroup(_rootNode, emptyGroup)) { return; }
        DockSplitNode parent = FindParentSplit(_rootNode, emptyGroup);
        if (parent == null) { return; }
        UIElement sibling = NodeIsGroup(parent.First, emptyGroup) ? parent.Second : parent.First;
        if (NodeIsSplit(_rootNode, parent)) {
            parent.DetachChildrenForCollapse();
            SetRootDockNode(sibling);
        } else {
            DockSplitNode grand = FindParentSplit(_rootNode, parent);
            parent.DetachChildrenForCollapse();
            if (grand != null) {
                grand.ReplaceChild(parent, sibling);
            }
        }
        if (SameSplit(_mainHorizSplit, parent)) { _mainHorizSplit = null; }
        if (SameSplit(_centerRightSplit, parent)) { _centerRightSplit = null; }
        if (SameSplit(_centerBottomSplit, parent)) { _centerBottomSplit = null; }
    }

    private DockTabGroup EnsureZoneGroupAttached(DockZone zone) {
        DockTabGroup target = ZoneGroup(zone);
        if (target == null) {
            target = new DockTabGroup();
            if (zone == DockZone.Left) { _leftGroup = target; WireGroup(target, "L"); }
            else if (zone == DockZone.Right) { _rightGroup = target; WireGroup(target, "R"); }
            else if (zone == DockZone.Bottom) { _bottomGroup = target; WireGroup(target, "B"); }
            else { _centerGroup = target; WireGroup(target, "C"); }
        }
        if (_rootNode == null) {
            SetRootDockNode(target);
            return target;
        }
        if (IsNodeInTree(_rootNode, target)) {
            return target;
        }
        if (_rootNode is DockTabGroup && (_rootNode as DockTabGroup).PaneCount() == 0) {
            SetRootDockNode(target);
            return target;
        }
        if (zone == DockZone.Left) {
            var sp = new DockSplitNode(Orientation.Horizontal, _savedLeftRatio, target, _rootNode);
            if (_mainHorizSplit == null || !IsNodeInTree(_rootNode, _mainHorizSplit)) {
                _mainHorizSplit = sp;
            }
            SetRootDockNode(sp);
        } else if (zone == DockZone.Right) {
            var sp = new DockSplitNode(Orientation.Horizontal, _savedRightRatio, _rootNode, target);
            if (_centerRightSplit == null || !IsNodeInTree(_rootNode, _centerRightSplit)) {
                _centerRightSplit = sp;
            }
            SetRootDockNode(sp);
        } else if (zone == DockZone.Bottom) {
            var sp = new DockSplitNode(Orientation.Vertical, _savedBottomRatio, _rootNode, target);
            if (_centerBottomSplit == null || !IsNodeInTree(_rootNode, _centerBottomSplit)) {
                _centerBottomSplit = sp;
            }
            SetRootDockNode(sp);
        } else if (zone == DockZone.Top) {
            var sp = new DockSplitNode(Orientation.Vertical, 0.28f, target, _rootNode);
            SetRootDockNode(sp);
        } else {
            // Center was collapsed out: attach to root via split if root is another zone
            if (NodeIsGroup(_rootNode, _leftGroup)) {
                var sp = new DockSplitNode(Orientation.Horizontal, _savedLeftRatio, _leftGroup, target);
                if (_mainHorizSplit == null || !IsNodeInTree(_rootNode, _mainHorizSplit)) {
                    _mainHorizSplit = sp;
                }
                SetRootDockNode(sp);
            } else if (NodeIsGroup(_rootNode, _rightGroup)) {
                var sp = new DockSplitNode(Orientation.Horizontal, _savedRightRatio, target, _rightGroup);
                if (_centerRightSplit == null || !IsNodeInTree(_rootNode, _centerRightSplit)) {
                    _centerRightSplit = sp;
                }
                SetRootDockNode(sp);
            } else if (NodeIsGroup(_rootNode, _bottomGroup)) {
                var sp = new DockSplitNode(Orientation.Vertical, _savedBottomRatio, target, _bottomGroup);
                if (_centerBottomSplit == null || !IsNodeInTree(_rootNode, _centerBottomSplit)) {
                    _centerBottomSplit = sp;
                }
                SetRootDockNode(sp);
            } else if (_mainHorizSplit == null || !IsNodeInTree(_rootNode, _mainHorizSplit)) {
                var sp = new DockSplitNode(Orientation.Horizontal, _savedLeftRatio, _rootNode, target);
                _mainHorizSplit = sp;
                SetRootDockNode(sp);
            } else {
                var sp = new DockSplitNode(Orientation.Horizontal, 0.5f, _rootNode, target);
                SetRootDockNode(sp);
            }
        }
        return target;
    }

    public DockPane RegisterPane(string paneId, string title, UIElement content, DockZone zone = DockZone.Center) {
        if (paneId != null && paneId.Length > 0 && _panesById.ContainsKey(paneId)) {
            UnregisterPane(paneId);
        }
        var pane = new DockPane(paneId, title, content);
        if (paneId != null && paneId.Length > 0) {
            _panesById[paneId] = pane;
            _paneDefaultZones[paneId] = ZoneToInt(zone);
        }
        DockTabGroup grp = EnsureZoneGroupAttached(zone);
        if (grp != null) {
            grp.AddPane(pane, true);
        }
        if (paneId != null && paneId.Length > 0) {
            _lastActivatedPaneId = paneId;
        }
        return pane;
    }

    public bool HasPane(string paneId) {
        return paneId != null && paneId.Length > 0 && _panesById.ContainsKey(paneId);
    }

    public bool RequestClosePane(string paneId) {
        if (paneId == null || paneId.Length == 0 || !_panesById.ContainsKey(paneId)) {
            return false;
        }
        DockPane pane = _panesById[paneId];
        if (pane == null || !pane.CanClose) {
            return false;
        }
        var args = new DockPaneCloseEventArgs(paneId, false, this);
        PaneCloseRequested(this, args);
        if (args.Cancel) {
            return false;
        }
        return UnregisterPane(paneId);
    }

    public bool UnregisterPane(string paneId) {
        if (paneId == null || paneId.Length == 0 || !_panesById.ContainsKey(paneId)) {
            return false;
        }
        if (_maximizedPaneId == paneId) {
            RestoreMaximizedPane();
        }
        DockTabGroup grp = FindGroupContainingPane(paneId);
        _panesById.Remove(paneId);
        if (_paneDefaultZones.ContainsKey(paneId)) {
            _paneDefaultZones.Remove(paneId);
        }
        if (grp != null) {
            grp.RemovePaneById(paneId);
            if (grp.PaneCount() == 0) {
                CollapseEmptyGroup(grp);
            }
        }
        if (_lastActivatedPaneId == paneId) {
            _lastActivatedPaneId = "";
        }
        return true;
    }

    private DockSplitNode ResolveCollapsibleBottomSplit() {
        if (_centerBottomSplit != null && IsNodeInTree(_rootNode, _centerBottomSplit)) {
            return _centerBottomSplit;
        }
        // A restored five-slot layout has a nested left split, so the
        // standard four-zone topology rebinder cannot find the center split.
        // Collapse only the actual bottom tab group below the document Stage,
        // never unrelated panes in an arbitrary custom or floating layout.
        if (_bottomGroup == null || _centerGroup == null) { return null; }
        DockSplitNode parent = FindParentSplit(_rootNode, _bottomGroup);
        if (parent != null && parent.Orientation == Orientation.Vertical &&
            NodeIsGroup(parent.Second, _bottomGroup) && IsNodeInTree(parent.First, _centerGroup)) {
            return parent;
        }
        return null;
    }

    public bool IsBottomZoneCollapsed {
        get {
            DockSplitNode split = ResolveCollapsibleBottomSplit();
            return split != null && split.IsSecondCollapsed;
        }
    }

    public void SetBottomZoneCollapsed(bool collapsed) {
        DockSplitNode split = ResolveCollapsibleBottomSplit();
        if (split != null) { split.SetSecondCollapsed(collapsed); }
    }

    public bool ActivatePane(string paneId) {
        if (paneId == null || paneId.Length == 0) { return false; }
        DockTabGroup[] groups = CollectAllTabGroups();
        for (int i = 0; i < groups.Length; i += 1) {
            if (groups[i].SelectPaneById(paneId)) {
                _lastActivatedPaneId = paneId;
                if (_bottomGroup != null && SameGroup(groups[i], _bottomGroup) && IsBottomZoneCollapsed) {
                    SetBottomZoneCollapsed(false);
                }
                return true;
            }
        }
        return false;
    }

    public bool MovePaneToZone(string paneId, DockZone targetZone) {
        if (paneId == null || paneId.Length == 0 || !_panesById.ContainsKey(paneId)) { return false; }
        if (_maximizedPaneId == paneId) {
            RestoreMaximizedPane();
        }
        DockPane pane = _panesById[paneId];
        DockTabGroup src = FindGroupContainingPane(paneId);
        DockTabGroup dst = EnsureZoneGroupAttached(targetZone);
        if (dst == null) { return false; }
        if (SameGroup(src, dst)) {
            dst.SelectPaneById(paneId);
            return true;
        }
        if (src != null) {
            src.RemovePaneById(paneId);
        }
        dst.AddPane(pane, true);
        if (src != null && src.PaneCount() == 0) {
            CollapseEmptyGroup(src);
        }
        _lastActivatedPaneId = paneId;
        return true;
    }

    private void SplitGroupWithPane(DockTabGroup targetGroup, DockPane pane, DockTabGroup sourceGroup, DockZone side) {
        if (targetGroup == null || pane == null) { return; }
        if (sourceGroup != null) {
            sourceGroup.RemovePaneById(pane.PaneId);
        }
        var newGrp = new DockTabGroup();
        WireGroup(newGrp, "D");
        newGrp.AddPane(pane, true);

        Orientation orient = (side == DockZone.Left || side == DockZone.Right) ? Orientation.Horizontal : Orientation.Vertical;
        UIElement firstChild = (side == DockZone.Left || side == DockZone.Top) ? (UIElement)newGrp : (UIElement)targetGroup;
        UIElement secondChild = (side == DockZone.Left || side == DockZone.Top) ? (UIElement)targetGroup : (UIElement)newGrp;

        DockSplitNode parent = FindParentSplit(_rootNode, targetGroup);
        var newSplit = new DockSplitNode(orient, 0.5f, firstChild, secondChild);
        if (parent == null) {
            SetRootDockNode(newSplit);
        } else {
            parent.ReplaceChild(targetGroup, newSplit);
        }

        if (sourceGroup != null && !SameGroup(sourceGroup, targetGroup) && sourceGroup.PaneCount() == 0) {
            CollapseEmptyGroup(sourceGroup);
        }
        _lastActivatedPaneId = pane.PaneId;
    }

    public bool DockPaneRelativeTo(string paneId, string targetPaneId, DockZone zone) {
        if (paneId == null || paneId.Length == 0 || !_panesById.ContainsKey(paneId)) { return false; }
        DockPane pane = _panesById[paneId];
        DockTabGroup src = FindGroupContainingPane(paneId);
        DockTabGroup dst = FindGroupContainingPane(targetPaneId);
        if (dst == null) { return false; }
        if (_maximizedPaneId == paneId) { RestoreMaximizedPane(); }
        if (zone == DockZone.Center) {
            if (SameGroup(src, dst)) {
                dst.SelectPaneById(paneId);
                return true;
            }
            if (src != null) { src.RemovePaneById(paneId); }
            dst.AddPane(pane, true);
            if (src != null && src.PaneCount() == 0) { CollapseEmptyGroup(src); }
            _lastActivatedPaneId = paneId;
            return true;
        }
        if (SameGroup(src, dst) && src.PaneCount() <= 1) { return false; }
        SplitGroupWithPane(dst, pane, src, zone);
        return true;
    }

    // ---- Maximize / Restore ----

    public string MaximizedPaneId { get { return _maximizedPaneId; } }
    public bool IsPaneMaximized { get { return _maximizedPaneId.Length > 0; } }

    public bool MaximizePane(string paneId) {
        if (paneId == null || paneId.Length == 0 || !_panesById.ContainsKey(paneId)) { return false; }
        if (_maximizedPaneId == paneId) { return true; }
        if (_maximizedPaneId.Length > 0) {
            RestoreMaximizedPane();
        }
        DockPane pane = _panesById[paneId];
        DockTabGroup owner = FindGroupContainingPane(paneId);
        if (owner == null) { return false; }
        owner.SelectPaneById(paneId);
        owner.SetMaximizedDetached(true);

        _maximizedPaneId = paneId;
        _lastActivatedPaneId = paneId;
        if (_maximizedTitle != null) { _maximizedTitle.Text = pane.Title; }
        if (_maximizedContentHost != null) {
            object raw = pane.Content;
            if (raw is UIElement) {
                _maximizedContentHost.Child = raw as UIElement;
            } else {
                _maximizedContentHost.Child = pane;
            }
        }
        if (_rootNode != null) { _rootNode.Visibility = Visibility.Collapsed; }
        if (_maximizedHost != null) { _maximizedHost.Visibility = Visibility.Visible; }
        MaximizedStateChanged(this, EventArgs.Empty());
        return true;
    }

    public bool RestoreMaximizedPane() {
        if (_maximizedPaneId.Length == 0) { return false; }
        string prevId = _maximizedPaneId;
        _maximizedPaneId = "";
        if (_maximizedContentHost != null) { _maximizedContentHost.Child = null; }
        if (_maximizedHost != null) { _maximizedHost.Visibility = Visibility.Collapsed; }
        if (_rootNode != null) { _rootNode.Visibility = Visibility.Visible; }
        DockTabGroup owner = FindGroupContainingPane(prevId);
        if (owner != null) {
            owner.SetMaximizedDetached(false);
        }
        MaximizedStateChanged(this, EventArgs.Empty());
        return true;
    }

    public bool ToggleMaximizePane(string paneId) {
        if (paneId == null || paneId.Length == 0) {
            return ToggleMaximizeActivePane();
        }
        if (_maximizedPaneId == paneId) {
            return RestoreMaximizedPane();
        }
        return MaximizePane(paneId);
    }

    public bool ToggleMaximizeActivePane() {
        if (_maximizedPaneId.Length > 0) {
            return RestoreMaximizedPane();
        }
        string targetId = "";
        if (_lastActivatedPaneId.Length > 0 && _panesById.ContainsKey(_lastActivatedPaneId)) {
            targetId = _lastActivatedPaneId;
        } else if (_centerGroup != null && _centerGroup.ActivePane() != null) {
            targetId = _centerGroup.ActivePane().PaneId;
        } else {
            DockTabGroup[] groups = CollectAllTabGroups();
            for (int i = 0; i < groups.Length; i += 1) {
                DockPane ap = groups[i].ActivePane();
                if (ap != null && ap.PaneId.Length > 0) {
                    targetId = ap.PaneId;
                    break;
                }
            }
        }
        if (targetId.Length == 0) { return false; }
        return MaximizePane(targetId);
    }

    // ---- Tab Drag & Drop + Dock Hints Overlay ----

    public bool IsDraggingPane { get { return _isDraggingPane; } }
    public string DragPaneId { get { return _isDraggingPane ? _dragPaneId : ""; } }
    public DockZone HoveredDropZone { get { return _hoveredDropZone; } }
    public bool IsDockOverlayVisible { get { return _dockOverlayCanvas != null && _dockOverlayCanvas.Visibility == Visibility.Visible; } }

    private bool TryCaptureDragTabSlots(DockTabGroup grp) {
        if (grp == null) { return false; }
        UIElement[] btns = grp.TabButtons();
        if (btns.Length == 0) { return false; }
        float firstW = btns[0].ActualWidth > 1.0f ? btns[0].ActualWidth : btns[0].ScreenBoundsWidth;
        if (firstW <= 1.0f) { return false; }
        var widths = new float[btns.Length];
        for (int i = 0; i < btns.Length; i += 1) {
            float w = btns[i].ActualWidth > 1.0f ? btns[i].ActualWidth : btns[i].ScreenBoundsWidth;
            if (w <= 1.0f) { return false; }
            widths[i] = w;
        }
        _dragTabStripOriginX = btns[0].ViewportX;
        _dragTabSlotWidths = widths;
        _dragTabSlotValid = true;
        _dragTabSlotGroupSeqId = grp._groupSeqId;
        return true;
    }

    internal void PrepareTabDragSlots(DockTabGroup grp) {
        _dragTabSlotValid = false;
        _dragTabSlotWidths = new float[0];
        _dragTabSlotGroupSeqId = -1;
        _dragGrabOffsetX = 0.0f;
        TryCaptureDragTabSlots(grp);
    }

    internal void BeginTabDragCandidate(DockTabGroup srcGroup, DockPane pane, float screenX, float screenY) {
        if (srcGroup == null || pane == null || _maximizedPaneId.Length > 0) { return; }
        _dragCandidateActive = true;
        _isDraggingPane = false;
        _dragDoubleClickCandidate = false;
        _dragSourceGroup = srcGroup;
        _dragPane = pane;
        _dragPaneId = pane.PaneId;
        _dragStartX = screenX;
        _dragStartY = screenY;
        _dropTargetGroup = null;
        _hoveredDropZone = DockZone.Center;
        if (!TryCaptureDragTabSlots(srcGroup)) {
            if (_dragTabSlotGroupSeqId != srcGroup._groupSeqId || _dragTabSlotWidths.Length != srcGroup.PaneCount()) {
                _dragTabSlotValid = false;
                _dragTabSlotWidths = new float[0];
            }
        }
        _dragGrabOffsetX = 0.0f;
        int dragIdx = srcGroup.IndexOfPane(pane.PaneId);
        if (_dragTabSlotValid && dragIdx >= 0 && dragIdx < _dragTabSlotWidths.Length) {
            float slotLeft = _dragTabStripOriginX;
            float tabGap = srcGroup.TabSpacing();
            for (int si = 0; si < dragIdx; si += 1) {
                slotLeft = slotLeft + _dragTabSlotWidths[si] + tabGap;
            }
            _dragGrabOffsetX = Math.Clampf(screenX - slotLeft, 0.0f, _dragTabSlotWidths[dragIdx]);
        }
        CaptureMouse();
    }

    internal void MarkTabDoubleClickCandidate() {
        if (!_lastTabClickWasDrag) {
            _dragDoubleClickCandidate = true;
        }
    }

    private void SetOverlayHintsVisible(bool vis) {
        Visibility v = vis ? Visibility.Visible : Visibility.Collapsed;
        if (_dropPreviewBox != null) { _dropPreviewBox.Visibility = v; }
        if (_hintCenter != null) { _hintCenter.Visibility = v; }
        if (_hintLeft != null) { _hintLeft.Visibility = v; }
        if (_hintRight != null) { _hintRight.Visibility = v; }
        if (_hintTop != null) { _hintTop.Visibility = v; }
        if (_hintBottom != null) { _hintBottom.Visibility = v; }
    }

    private void UpdateOverlayForTarget(DockTabGroup target, DockZone zone) {
        if (_dockOverlayCanvas == null || target == null) {
            SetOverlayHintsVisible(false);
            return;
        }
        SetOverlayHintsVisible(true);

        float gx = target.LayoutX;
        float gy = target.LayoutY;
        if (ParseUtil.IsValidHandle(_dockOverlayCanvas.__nativeHandle)) {
            gx = Visual_ScreenToLocal(_dockOverlayCanvas.__nativeHandle, target.ViewportX, target.ViewportY, 0);
            gy = Visual_ScreenToLocal(_dockOverlayCanvas.__nativeHandle, target.ViewportX, target.ViewportY, 1);
        }
        float gw = Math.Maxf(20.0f, target.ActualWidth > 1.0f ? target.ActualWidth : target.ScreenBoundsWidth);
        float gh = Math.Maxf(20.0f, target.ActualHeight > 1.0f ? target.ActualHeight : target.ScreenBoundsHeight);

        float px = gx;
        float py = gy;
        float pw = gw;
        float ph = gh;
        if (zone == DockZone.Left) { pw = gw * 0.5f; }
        else if (zone == DockZone.Right) { px = gx + gw * 0.5f; pw = gw * 0.5f; }
        else if (zone == DockZone.Top) { ph = gh * 0.5f; }
        else if (zone == DockZone.Bottom) { py = gy + gh * 0.5f; ph = gh * 0.5f; }

        UIElement.SetCanvasLeft(_dropPreviewBox, px);
        UIElement.SetCanvasTop(_dropPreviewBox, py);
        _dropPreviewBox.Width = pw;
        _dropPreviewBox.Height = ph;

        float cx = gx + gw * 0.5f - 13.0f;
        float cy = gy + gh * 0.5f - 13.0f;
        UIElement.SetCanvasLeft(_hintCenter, cx);
        UIElement.SetCanvasTop(_hintCenter, cy);
        UIElement.SetCanvasLeft(_hintLeft, cx - 32.0f);
        UIElement.SetCanvasTop(_hintLeft, cy);
        UIElement.SetCanvasLeft(_hintRight, cx + 32.0f);
        UIElement.SetCanvasTop(_hintRight, cy);
        UIElement.SetCanvasLeft(_hintTop, cx);
        UIElement.SetCanvasTop(_hintTop, cy - 32.0f);
        UIElement.SetCanvasLeft(_hintBottom, cx);
        UIElement.SetCanvasTop(_hintBottom, cy + 32.0f);

        string activeKey = "Theme.Accent";
        string idleKey = "Theme.OverlayBg";
        _hintCenter.Background = new SolidColorBrush(zone == DockZone.Center ? "#FF007ACC" : "#E81E1E1E");
        _hintCenter.SetResourceReference("Background", zone == DockZone.Center ? activeKey : idleKey);
        _hintLeft.Background = new SolidColorBrush(zone == DockZone.Left ? "#FF007ACC" : "#E81E1E1E");
        _hintLeft.SetResourceReference("Background", zone == DockZone.Left ? activeKey : idleKey);
        _hintRight.Background = new SolidColorBrush(zone == DockZone.Right ? "#FF007ACC" : "#E81E1E1E");
        _hintRight.SetResourceReference("Background", zone == DockZone.Right ? activeKey : idleKey);
        _hintTop.Background = new SolidColorBrush(zone == DockZone.Top ? "#FF007ACC" : "#E81E1E1E");
        _hintTop.SetResourceReference("Background", zone == DockZone.Top ? activeKey : idleKey);
        _hintBottom.Background = new SolidColorBrush(zone == DockZone.Bottom ? "#FF007ACC" : "#E81E1E1E");
        _hintBottom.SetResourceReference("Background", zone == DockZone.Bottom ? activeKey : idleKey);
    }

    public override void OnMouseMove(MouseEventArgs e) {
        base.OnMouseMove(e);
        if (!_dragCandidateActive) { return; }
        float dx = e.X - _dragStartX;
        float dy = e.Y - _dragStartY;
        if (!_isDraggingPane) {
            if ((dx * dx + dy * dy) < 25.0f) { return; }
            _isDraggingPane = true;
            if (_dockOverlayCanvas != null) {
                _dockOverlayCanvas.Visibility = Visibility.Visible;
            }
            if (_dragGhostText != null && _dragPane != null) {
                _dragGhostText.Text = _dragPane.Title;
            }
        }
        if (_dragGhost != null && _dockOverlayCanvas != null) {
            float ox = ParseUtil.IsValidHandle(_dockOverlayCanvas.__nativeHandle) ? Visual_ScreenToLocal(_dockOverlayCanvas.__nativeHandle, e.X, e.Y, 0) : e.X;
            float oy = ParseUtil.IsValidHandle(_dockOverlayCanvas.__nativeHandle) ? Visual_ScreenToLocal(_dockOverlayCanvas.__nativeHandle, e.X, e.Y, 1) : e.Y;
            UIElement.SetCanvasLeft(_dragGhost, ox + 12.0f);
            UIElement.SetCanvasTop(_dragGhost, oy + 12.0f);
        }

        // Case A: Intra-group horizontal tab reordering
        if (_dragSourceGroup != null && IsNodeInTree(_rootNode, _dragSourceGroup) && _dragSourceGroup.PaneCount() > 1 && ParseUtil.IsValidHandle(_dragSourceGroup.__nativeHandle)) {
            float sx = Visual_ScreenToLocal(_dragSourceGroup.__nativeHandle, e.X, e.Y, 0);
            float sy = Visual_ScreenToLocal(_dragSourceGroup.__nativeHandle, e.X, e.Y, 1);
            float sw = _dragSourceGroup.ActualWidth > 1.0f ? _dragSourceGroup.ActualWidth : _dragSourceGroup.ScreenBoundsWidth;
            if (sy >= -8.0f && sy <= 34.0f && sx >= -8.0f && sx <= sw + 8.0f) {
                UIElement[] btns = _dragSourceGroup.TabButtons();
                if (btns.Length > 1) {
                    TryCaptureDragTabSlots(_dragSourceGroup);
                    int curIdx = _dragSourceGroup.IndexOfPane(_dragPaneId);
                    if (curIdx >= 0) {
                        int targetIdx = curIdx;
                        if (_dragTabSlotValid && _dragTabSlotWidths.Length == btns.Length) {
                            int nSlots = _dragTabSlotWidths.Length;
                            var slotLefts = new float[nSlots];
                            float accX = _dragTabStripOriginX;
                            float tabGap = _dragSourceGroup.TabSpacing();
                            for (int si = 0; si < nSlots; si += 1) {
                                slotLefts[si] = accX;
                                accX = accX + _dragTabSlotWidths[si] + tabGap;
                            }
                            float ghostLeft = e.X - _dragGrabOffsetX;
                            for (int bi = 0; bi < curIdx; bi += 1) {
                                float bw = _dragTabSlotWidths[bi];
                                float thresh = slotLefts[bi] + bw * 0.5f;
                                if (ghostLeft <= thresh) {
                                    targetIdx = bi;
                                    break;
                                }
                            }
                            if (targetIdx == curIdx) {
                                for (int bi = curIdx + 1; bi < nSlots; bi += 1) {
                                    float bw = _dragTabSlotWidths[bi];
                                    float thresh = slotLefts[bi] + bw * 0.5f;
                                    if (e.X >= thresh) {
                                        targetIdx = bi;
                                    }
                                }
                            }
                        } else {
                            targetIdx = btns.Length - 1;
                            for (int bi = 0; bi < btns.Length; bi += 1) {
                                float bw = btns[bi].ActualWidth > 1.0f ? btns[bi].ActualWidth : btns[bi].ScreenBoundsWidth;
                                float mid = btns[bi].ViewportX + bw * 0.5f;
                                if (e.X < mid) {
                                    targetIdx = bi;
                                    break;
                                }
                            }
                        }
                        if (targetIdx != curIdx && _dragSourceGroup.MovePaneToIndex(curIdx, targetIdx)) {
                            if (_dragTabSlotValid && _dragTabSlotWidths.Length == btns.Length) {
                                float movedW = _dragTabSlotWidths[curIdx];
                                _dragTabSlotWidths.RemoveAt(curIdx);
                                _dragTabSlotWidths.Insert(targetIdx, movedW);
                            }
                        }
                    }
                }
                _dropTargetGroup = null;
                _hoveredDropZone = DockZone.Center;
                SetOverlayHintsVisible(false);
                return;
            }
        }

        // Case B: Cross-zone / split target
        DockTabGroup[] groups = CollectAllTabGroups();
        DockTabGroup hitGroup = null;
        float hitLx = 0.0f;
        float hitLy = 0.0f;
        for (int i = 0; i < groups.Length; i += 1) {
            DockTabGroup g = groups[i];
            if (!ParseUtil.IsValidHandle(g.__nativeHandle)) { continue; }
            float lx = Visual_ScreenToLocal(g.__nativeHandle, e.X, e.Y, 0);
            float ly = Visual_ScreenToLocal(g.__nativeHandle, e.X, e.Y, 1);
            float gw = g.ActualWidth > 1.0f ? g.ActualWidth : g.ScreenBoundsWidth;
            float gh = g.ActualHeight > 1.0f ? g.ActualHeight : g.ScreenBoundsHeight;
            if (lx >= 0.0f && lx <= gw && ly >= 0.0f && ly <= gh) {
                hitGroup = g;
                hitLx = lx;
                hitLy = ly;
                break;
            }
        }

        if (hitGroup == null) {
            _dropTargetGroup = null;
            SetOverlayHintsVisible(false);
            return;
        }

        float w = hitGroup.ActualWidth > 1.0f ? hitGroup.ActualWidth : hitGroup.ScreenBoundsWidth;
        float h = hitGroup.ActualHeight > 1.0f ? hitGroup.ActualHeight : hitGroup.ScreenBoundsHeight;
        DockZone zone = DockZone.Center;
        if (hitLy <= 32.0f) {
            zone = DockZone.Center;
        } else if (hitLx < w * 0.25f) {
            zone = DockZone.Left;
        } else if (hitLx > w * 0.75f) {
            zone = DockZone.Right;
        } else if (hitLy < h * 0.25f) {
            zone = DockZone.Top;
        } else if (hitLy > h * 0.75f) {
            zone = DockZone.Bottom;
        }
        if (SameGroup(hitGroup, _dragSourceGroup) && _dragSourceGroup.PaneCount() <= 1) {
            zone = DockZone.Center;
        }

        _dropTargetGroup = hitGroup;
        _hoveredDropZone = zone;
        UpdateOverlayForTarget(hitGroup, zone);
    }

    public override void OnMouseLeftButtonUp(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonUp(e);
        if (!_dragCandidateActive) { return; }
        bool wasDragging = _isDraggingPane;
        bool wasDblClick = _dragDoubleClickCandidate;
        _dragDoubleClickCandidate = false;
        _lastTabClickWasDrag = wasDragging;
        DockTabGroup srcGrp = _dragSourceGroup;
        DockTabGroup dstGrp = _dropTargetGroup;
        DockPane pane = _dragPane;
        string paneId = _dragPaneId;
        DockZone dropZone = _hoveredDropZone;

        _dragCandidateActive = false;
        _isDraggingPane = false;
        _dragSourceGroup = null;
        _dropTargetGroup = null;
        _dragPane = null;
        _dragPaneId = "";
        _hoveredDropZone = DockZone.Center;
        _dragTabSlotValid = false;
        _dragTabSlotWidths = new float[0];
        _dragTabSlotGroupSeqId = -1;
        _dragGrabOffsetX = 0.0f;
        SetOverlayHintsVisible(false);
        if (_dockOverlayCanvas != null) {
            _dockOverlayCanvas.Visibility = Visibility.Collapsed;
        }
        ReleaseMouseCapture();

        if (!wasDragging) {
            if (wasDblClick && paneId.Length > 0) {
                ToggleMaximizePane(paneId);
            }
            return;
        }
        if (dstGrp == null || pane == null) { return; }
        if (dropZone == DockZone.Center) {
            if (!SameGroup(dstGrp, srcGrp)) {
                if (srcGrp != null) { srcGrp.RemovePaneById(paneId); }
                dstGrp.AddPane(pane, true);
                if (srcGrp != null && srcGrp.PaneCount() == 0) {
                    CollapseEmptyGroup(srcGrp);
                }
                _lastActivatedPaneId = paneId;
            }
        } else {
            if (SameGroup(srcGrp, dstGrp) && srcGrp.PaneCount() <= 1) { return; }
            SplitGroupWithPane(dstGrp, pane, srcGrp, dropZone);
        }
        e.Handled = true;
    }

    public float LeftSplitRatio {
        get { return _mainHorizSplit != null ? _mainHorizSplit.SplitRatio : _savedLeftRatio; }
        set {
            _savedLeftRatio = Math.Clampf(value, 0.1f, 0.9f);
            if (_mainHorizSplit != null) { _mainHorizSplit.SplitRatio = _savedLeftRatio; }
        }
    }
    public float RightSplitRatio {
        get { return _centerRightSplit != null ? _centerRightSplit.SplitRatio : _savedRightRatio; }
        set {
            _savedRightRatio = Math.Clampf(value, 0.1f, 0.9f);
            if (_centerRightSplit != null) { _centerRightSplit.SplitRatio = _savedRightRatio; }
        }
    }
    public float BottomSplitRatio {
        get { return _centerBottomSplit != null ? _centerBottomSplit.SplitRatio : _savedBottomRatio; }
        set {
            _savedBottomRatio = Math.Clampf(value, 0.1f, 0.9f);
            if (_centerBottomSplit != null) { _centerBottomSplit.SplitRatio = _savedBottomRatio; }
        }
    }

    // ---- Serialization (aero-dock-v2: & aero-dock-v1: compatibility; ZERO "|" chars!) ----

    private static string EscapeDockToken(string s) {
        if (s == null || s.Length == 0) { return ""; }
        string outStr = "";
        for (int i = 0; i < s.Length; i += 1) {
            string ch = s.Substring(i, 1);
            if (ch == "%") { outStr = outStr + "%25"; }
            else if (ch == ",") { outStr = outStr + "%2C"; }
            else if (ch == "(") { outStr = outStr + "%28"; }
            else if (ch == ")") { outStr = outStr + "%29"; }
            else if (ch == ";") { outStr = outStr + "%3B"; }
            else if (ch == "|") { outStr = outStr + "%7C"; }
            else if (ch == "=") { outStr = outStr + "%3D"; }
            else { outStr = outStr + ch; }
        }
        return outStr;
    }

    private static string UnescapeDockToken(string s) {
        if (s == null || s.Length == 0) { return ""; }
        string outStr = "";
        int i = 0;
        while (i < s.Length) {
            if (i + 2 < s.Length && s.Substring(i, 1) == "%") {
                string code = s.Substring(i + 1, 2).ToUpper();
                if (code == "25") { outStr = outStr + "%"; i += 3; continue; }
                if (code == "2C") { outStr = outStr + ","; i += 3; continue; }
                if (code == "28") { outStr = outStr + "("; i += 3; continue; }
                if (code == "29") { outStr = outStr + ")"; i += 3; continue; }
                if (code == "3B") { outStr = outStr + ";"; i += 3; continue; }
                if (code == "7C") { outStr = outStr + "|"; i += 3; continue; }
                if (code == "3D") { outStr = outStr + "="; i += 3; continue; }
            }
            outStr = outStr + s.Substring(i, 1);
            i += 1;
        }
        return outStr;
    }

    private string SerializeNodeV2(UIElement node) {
        if (node is DockSplitNode) {
            var sp = node as DockSplitNode;
            string ori = sp.Orientation == Orientation.Horizontal ? "H" : "V";
            int milli = EditorMath.RoundToInt(sp.SplitRatio * 1000.0f);
            return "S(" + ori + "," + EditorMath.IntToStr(milli) + "," + SerializeNodeV2(sp.First) + "," + SerializeNodeV2(sp.Second) + ")";
        }
        if (node is DockTabGroup) {
            var g = node as DockTabGroup;
            string tag = (g._zoneTag != null && g._zoneTag.Length > 0) ? g._zoneTag : "D";
            DockPane ap = g.ActivePane();
            string activeId = ap != null ? EscapeDockToken(ap.PaneId) : "";
            string res = "G(" + tag + "," + activeId;
            DockPane[] ps = g.Panes();
            for (int i = 0; i < ps.Length; i += 1) {
                res = res + "," + EscapeDockToken(ps[i].PaneId);
            }
            res = res + ")";
            return res;
        }
        return "G(D,)";
    }

    public string SerializeLayout() {
        string treeSpec = _rootNode != null ? SerializeNodeV2(_rootNode) : "G(C,)";
        string spec = "aero-dock-v2:" + treeSpec;
        if (_maximizedPaneId.Length > 0) {
            spec = spec + ";max=" + EscapeDockToken(_maximizedPaneId);
        }
        return spec;
    }

    private static string ReadTokenUntil(DockParseCursor c, string stopChars) {
        int start = c.Pos;
        while (c.Pos < c.Src.Length) {
            string ch = c.Src.Substring(c.Pos, 1);
            if (stopChars.Contains(ch)) { break; }
            c.Pos += 1;
        }
        return c.Src.Substring(start, c.Pos - start);
    }

    private static bool ExpectChar(DockParseCursor c, string expected) {
        if (c.Pos >= c.Src.Length || c.Src.Substring(c.Pos, 1) != expected) {
            c.Failed = true;
            return false;
        }
        c.Pos += 1;
        return true;
    }

    private static int ParseStrictNonNegInt(string raw) {
        if (raw == null || raw.Length == 0) { return -1; }
        int acc = 0;
        for (int i = 0; i < raw.Length; i += 1) {
            int d = ParseUtil.DigitValue(raw.Substring(i, 1));
            if (d < 0) { return -1; }
            if (acc > 100000000) { return -1; }
            acc = acc * 10 + d;
        }
        return acc;
    }

    private static float ParseStrictV1RatioMilli(string raw) {
        if (raw == null) { return -1.0f; }
        string s = raw.Trim();
        if (s.Length == 0) { return -1.0f; }
        bool seenDot = false;
        bool anyDigit = false;
        for (int i = 0; i < s.Length; i += 1) {
            string ch = s.Substring(i, 1);
            if (ch == ".") {
                if (seenDot || i == 0 || i == s.Length - 1) { return -1.0f; }
                seenDot = true;
            } else {
                if (ParseUtil.DigitValue(ch) < 0) { return -1.0f; }
                anyDigit = true;
            }
        }
        if (!anyDigit) { return -1.0f; }
        float val = ParseUtil.ParseFloat(s, -1.0f);
        if (val <= 0.0f || val >= 1000.0f) { return -1.0f; }
        return val;
    }

    private static DockLayoutNodeDesc ParseNodeV2(DockParseCursor c) {
        if (c.Failed || c.Pos >= c.Src.Length) { c.Failed = true; return null; }
        string kind = c.Src.Substring(c.Pos, 1);
        c.Pos += 1;
        if (!ExpectChar(c, "(")) { return null; }

        if (kind == "S") {
            var desc = new DockLayoutNodeDesc();
            desc.IsSplit = true;
            string ori = ReadTokenUntil(c, ",");
            if (ori == "H") { desc.Orient = Orientation.Horizontal; }
            else if (ori == "V") { desc.Orient = Orientation.Vertical; }
            else { c.Failed = true; return null; }
            if (!ExpectChar(c, ",")) { return null; }

            string milliStr = ReadTokenUntil(c, ",");
            int milli = ParseStrictNonNegInt(milliStr);
            if (milli <= 0 || milli >= 1000) { c.Failed = true; return null; }
            desc.Ratio = Math.Clampf((float)milli / 1000.0f, 0.1f, 0.9f);
            if (!ExpectChar(c, ",")) { return null; }

            desc.First = ParseNodeV2(c);
            if (c.Failed || !ExpectChar(c, ",")) { c.Failed = true; return null; }
            desc.Second = ParseNodeV2(c);
            if (c.Failed || !ExpectChar(c, ")")) { c.Failed = true; return null; }
            return desc;
        }

        if (kind == "G") {
            var desc = new DockLayoutNodeDesc();
            desc.IsSplit = false;
            desc.ZoneTag = ReadTokenUntil(c, ",");
            if (desc.ZoneTag.Length == 0) { desc.ZoneTag = "D"; }
            if (!ExpectChar(c, ",")) { return null; }

            desc.ActivePaneId = UnescapeDockToken(ReadTokenUntil(c, ",)"));
            while (!c.Failed && c.Pos < c.Src.Length && c.Src.Substring(c.Pos, 1) == ",") {
                c.Pos += 1;
                string pid = UnescapeDockToken(ReadTokenUntil(c, ",)"));
                if (pid.Length > 0) {
                    desc.PaneIds.Push(pid);
                }
            }
            if (!ExpectChar(c, ")")) { return null; }
            return desc;
        }

        c.Failed = true;
        return null;
    }

    private bool IsDefaultFourZoneTopology() {
        return NodeIsSplit(_rootNode, _mainHorizSplit) &&
               _mainHorizSplit != null &&
               NodeIsGroup(_mainHorizSplit.First, _leftGroup) &&
               NodeIsSplit(_mainHorizSplit.Second, _centerRightSplit) &&
               _centerRightSplit != null &&
               NodeIsSplit(_centerRightSplit.First, _centerBottomSplit) &&
               NodeIsGroup(_centerRightSplit.Second, _rightGroup) &&
               _centerBottomSplit != null &&
               NodeIsGroup(_centerBottomSplit.First, _centerGroup) &&
               NodeIsGroup(_centerBottomSplit.Second, _bottomGroup);
    }

    private UIElement MaterializeNodeV2(
        DockLayoutNodeDesc desc,
        Dictionary<string, bool> usedTags,
        Dictionary<string, bool> placedPanes,
        DockTabGroup[] createdGroups) {
        if (desc == null) { return null; }
        if (desc.IsSplit) {
            UIElement first = MaterializeNodeV2(desc.First, usedTags, placedPanes, createdGroups);
            UIElement second = MaterializeNodeV2(desc.Second, usedTags, placedPanes, createdGroups);
            return new DockSplitNode(desc.Orient, desc.Ratio, first, second);
        }

        DockTabGroup grp = null;
        string tag = desc.ZoneTag;
        if ((tag == "L" || tag == "C" || tag == "R" || tag == "B") && !usedTags.ContainsKey(tag)) {
            usedTags[tag] = true;
            if (tag == "L") { grp = _leftGroup; }
            else if (tag == "C") { grp = _centerGroup; }
            else if (tag == "R") { grp = _rightGroup; }
            else if (tag == "B") { grp = _bottomGroup; }
        }
        if (grp == null) {
            grp = new DockTabGroup();
            WireGroup(grp, tag);
        } else {
            grp._zoneTag = tag;
        }
        createdGroups.Push(grp);

        var batch = new DockPane[0];
        for (int i = 0; i < desc.PaneIds.Length; i += 1) {
            string pid = desc.PaneIds[i];
            if (_panesById.ContainsKey(pid) && !placedPanes.ContainsKey(pid)) {
                placedPanes[pid] = true;
                batch.Push(_panesById[pid]);
            }
        }
        grp.SetPanesBatch(batch, desc.ActivePaneId);
        return grp;
    }

    public bool IsValidLayoutSpec(string spec) {
        if (spec == null || spec.Length == 0) { return false; }
        if (spec.StartsWith("aero-dock-v1:")) {
            string body = spec.Substring(13);
            string[] parts = body.Split(",");
            if (parts.Length != 3) { return false; }
            float v0 = ParseStrictV1RatioMilli(parts[0]);
            float v1 = ParseStrictV1RatioMilli(parts[1]);
            float v2 = ParseStrictV1RatioMilli(parts[2]);
            return v0 > 0.0f && v1 > 0.0f && v2 > 0.0f;
        }
        if (!spec.StartsWith("aero-dock-v2:")) { return false; }
        string fullBody = spec.Substring(13);
        string treePart = fullBody;
        int semiIdx = fullBody.IndexOf(";");
        if (semiIdx >= 0) {
            treePart = fullBody.Substring(0, semiIdx);
            string metaPart = fullBody.Substring(semiIdx + 1);
            if (metaPart.Length == 0) { return false; }
            string[] clauses = metaPart.Split(";");
            bool seenMax = false;
            for (int ci = 0; ci < clauses.Length; ci += 1) {
                string cl = clauses[ci];
                if (cl.Length == 0) { return false; }
                if (cl.StartsWith("max=")) {
                    if (seenMax) { return false; }
                    string rawMax = cl.Substring(4);
                    if (rawMax.Length == 0) { return false; }
                    seenMax = true;
                } else {
                    return false;
                }
            }
        }
        if (treePart.Length == 0) { return false; }
        var cursor = new DockParseCursor();
        cursor.Src = treePart;
        cursor.Pos = 0;
        DockLayoutNodeDesc ast = ParseNodeV2(cursor);
        return !cursor.Failed && ast != null && cursor.Pos == treePart.Length;
    }

    public bool DeserializeLayout(string spec) {
        if (spec == null || spec.Length == 0) { return false; }
        if (_rootNode != null && SerializeLayout() == spec) { return true; }

        if (spec.StartsWith("aero-dock-v1:")) {
            string body = spec.Substring(13);
            string[] parts = body.Split(",");
            if (parts.Length != 3) { return false; }
            float v0 = ParseStrictV1RatioMilli(parts[0]);
            float v1 = ParseStrictV1RatioMilli(parts[1]);
            float v2 = ParseStrictV1RatioMilli(parts[2]);
            if (v0 <= 0.0f || v1 <= 0.0f || v2 <= 0.0f) { return false; }

            RestoreMaximizedPane();
            if (!IsDefaultFourZoneTopology()) {
                ResetDefaultIdeLayout();
            }
            LeftSplitRatio = v0 / 1000.0f;
            RightSplitRatio = v1 / 1000.0f;
            BottomSplitRatio = v2 / 1000.0f;
            return true;
        }

        if (!spec.StartsWith("aero-dock-v2:")) { return false; }
        string fullBody = spec.Substring(13);
        string treePart = fullBody;
        string maxPaneId = "";
        int semiIdx = fullBody.IndexOf(";");
        if (semiIdx >= 0) {
            treePart = fullBody.Substring(0, semiIdx);
            string metaPart = fullBody.Substring(semiIdx + 1);
            if (metaPart.Length == 0) { return false; }
            string[] clauses = metaPart.Split(";");
            bool seenMax = false;
            for (int ci = 0; ci < clauses.Length; ci += 1) {
                string cl = clauses[ci];
                if (cl.Length == 0) { return false; }
                if (cl.StartsWith("max=")) {
                    if (seenMax) { return false; }
                    string rawMax = cl.Substring(4);
                    if (rawMax.Length == 0) { return false; }
                    maxPaneId = UnescapeDockToken(rawMax);
                    seenMax = true;
                } else {
                    return false;
                }
            }
        }
        if (treePart.Length == 0) { return false; }

        var cursor = new DockParseCursor();
        cursor.Src = treePart;
        cursor.Pos = 0;
        DockLayoutNodeDesc ast = ParseNodeV2(cursor);
        if (cursor.Failed || ast == null || cursor.Pos != treePart.Length) {
            return false;
        }

        // Validated AST: apply atomically while detached from loaded visual tree
        RestoreMaximizedPane();
        SetRootDockNode(null);
        if (_leftGroup != null && _leftGroup.Parent != null) { _leftGroup.Parent.RemoveChild(_leftGroup); }
        if (_centerGroup != null && _centerGroup.Parent != null) { _centerGroup.Parent.RemoveChild(_centerGroup); }
        if (_rightGroup != null && _rightGroup.Parent != null) { _rightGroup.Parent.RemoveChild(_rightGroup); }
        if (_bottomGroup != null && _bottomGroup.Parent != null) { _bottomGroup.Parent.RemoveChild(_bottomGroup); }

        string[] allKnownIds = CollectPaneIdKeys();
        var usedTags = new Dictionary<string, bool>();
        var placedPanes = new Dictionary<string, bool>();
        var createdGroups = new DockTabGroup[0];

        if (_leftGroup == null) { _leftGroup = new DockTabGroup(); WireGroup(_leftGroup, "L"); }
        if (_centerGroup == null) { _centerGroup = new DockTabGroup(); WireGroup(_centerGroup, "C"); }
        if (_rightGroup == null) { _rightGroup = new DockTabGroup(); WireGroup(_rightGroup, "R"); }
        if (_bottomGroup == null) { _bottomGroup = new DockTabGroup(); WireGroup(_bottomGroup, "B"); }

        UIElement newRoot = MaterializeNodeV2(ast, usedTags, placedPanes, createdGroups);
        if (newRoot == null || createdGroups.Length == 0) { return false; }

        // Ensure no registered pane is lost if it wasn't present in the saved layout
        DockTabGroup fallbackGroup = IsNodeInTree(newRoot, _centerGroup) ? _centerGroup : createdGroups[0];
        for (int i = 0; i < allKnownIds.Length; i += 1) {
            string pid = allKnownIds[i];
            if (!placedPanes.ContainsKey(pid) && _panesById.ContainsKey(pid)) {
                placedPanes[pid] = true;
                fallbackGroup.AddPane(_panesById[pid], false);
            }
        }

        SetRootDockNode(newRoot);

        if (allKnownIds.Length > 0) {
            for (int gi = 0; gi < createdGroups.Length; gi += 1) {
                if (createdGroups[gi].PaneCount() == 0 && !NodeIsGroup(_rootNode, createdGroups[gi])) {
                    CollapseEmptyGroup(createdGroups[gi]);
                }
            }
        }

        // Rebind default 4-zone split pointers if root matches standard topology
        _mainHorizSplit = null;
        _centerRightSplit = null;
        _centerBottomSplit = null;
        if (_rootNode is DockSplitNode) {
            var mh = _rootNode as DockSplitNode;
            if (NodeIsGroup(mh.First, _leftGroup) && mh.Second is DockSplitNode) {
                var cr = mh.Second as DockSplitNode;
                if (NodeIsGroup(cr.Second, _rightGroup) && cr.First is DockSplitNode) {
                    var cb = cr.First as DockSplitNode;
                    if (NodeIsGroup(cb.First, _centerGroup) && NodeIsGroup(cb.Second, _bottomGroup)) {
                        _mainHorizSplit = mh;
                        _centerRightSplit = cr;
                        _centerBottomSplit = cb;
                        _savedLeftRatio = mh.SplitRatio;
                        _savedRightRatio = cr.SplitRatio;
                        _savedBottomRatio = cb.SplitRatio;
                    }
                }
            }
        }

        if (maxPaneId.Length > 0 && _panesById.ContainsKey(maxPaneId)) {
            MaximizePane(maxPaneId);
        }
        return true;
    }

    private void CollectSubtreePaneIds(UIElement node, string[] outIds) {
        if (node == null) { return; }
        if (node is DockTabGroup) {
            DockPane[] ps = (node as DockTabGroup).Panes();
            for (int i = 0; i < ps.Length; i += 1) {
                if (ps[i] != null && ps[i].PaneId != null) {
                    outIds.Push(ps[i].PaneId);
                }
            }
            return;
        }
        if (node is DockSplitNode) {
            var sp = node as DockSplitNode;
            CollectSubtreePaneIds(sp.First, outIds);
            CollectSubtreePaneIds(sp.Second, outIds);
        }
    }

    public bool TrySwapWorkflowLeftZone(bool xamlMode, string targetCenterPane) {
        if (IsPaneMaximized || _rootNode == null || !(_rootNode is DockSplitNode)) { return false; }
        var mh = _rootNode as DockSplitNode;
        if (mh.Orientation != Orientation.Horizontal || !(mh.Second is DockSplitNode)) { return false; }
        var cr = mh.Second as DockSplitNode;
        if (!NodeIsGroup(cr.Second, _rightGroup) || !(cr.First is DockSplitNode)) { return false; }
        var cb = cr.First as DockSplitNode;
        if (!NodeIsGroup(cb.First, _centerGroup) || !NodeIsGroup(cb.Second, _bottomGroup)) { return false; }

        if (!_panesById.ContainsKey("xaml_objects") || !_panesById.ContainsKey("outliner") ||
            !_panesById.ContainsKey("xaml_states") || !_panesById.ContainsKey("assets")) {
            return false;
        }

        var leftIds = new string[0];
        CollectSubtreePaneIds(mh.First, leftIds);
        if (leftIds.Length != 4) { return false; }
        bool hasXo = false; bool hasOut = false; bool hasXs = false; bool hasAss = false;
        for (int i = 0; i < leftIds.Length; i += 1) {
            string id = leftIds[i];
            if (id == "xaml_objects") { hasXo = true; }
            else if (id == "outliner") { hasOut = true; }
            else if (id == "xaml_states") { hasXs = true; }
            else if (id == "assets") { hasAss = true; }
            else { return false; }
        }
        if (!hasXo || !hasOut || !hasXs || !hasAss) { return false; }

        UIElement oldFirst = mh.First;
        mh.ReplaceFirstInPlace(null);
        if (oldFirst is DockSplitNode) {
            (oldFirst as DockSplitNode).DetachChildrenForCollapse();
        }
        if (_leftGroup == null) {
            _leftGroup = new DockTabGroup();
            WireGroup(_leftGroup, "L");
        } else if (_leftGroup.Parent != null) {
            _leftGroup.Parent.RemoveChild(_leftGroup);
        }

        if (xamlMode) {
            var topBatch = new DockPane[2];
            topBatch[0] = _panesById["xaml_objects"];
            topBatch[1] = _panesById["outliner"];
            _leftGroup.SetPanesBatch(topBatch, "xaml_objects");

            var lbGroup = new DockTabGroup();
            WireGroup(lbGroup, "LB");
            var botBatch = new DockPane[2];
            botBatch[0] = _panesById["xaml_states"];
            botBatch[1] = _panesById["assets"];
            lbGroup.SetPanesBatch(botBatch, "xaml_states");

            var leftSplit = new DockSplitNode(Orientation.Vertical, 0.48f, _leftGroup, lbGroup);
            mh.ReplaceFirstInPlace(leftSplit);
            _mainHorizSplit = null;
            _centerRightSplit = null;
            _centerBottomSplit = null;

            ActivatePane("xaml");
            ActivatePane("xaml_storyboard");
            return true;
        }

        var allLeft = new DockPane[4];
        allLeft[0] = _panesById["assets"];
        allLeft[1] = _panesById["outliner"];
        allLeft[2] = _panesById["xaml_objects"];
        allLeft[3] = _panesById["xaml_states"];
        _leftGroup.SetPanesBatch(allLeft, "assets");
        mh.ReplaceFirstInPlace(_leftGroup);
        _mainHorizSplit = mh;
        _centerRightSplit = cr;
        _centerBottomSplit = cb;
        _savedLeftRatio = mh.SplitRatio;
        _savedRightRatio = cr.SplitRatio;
        _savedBottomRatio = cb.SplitRatio;

        string targetC = (targetCenterPane != null && targetCenterPane.Length > 0) ? targetCenterPane : "viewport";
        ActivatePane(targetC);
        ActivatePane("console");
        return true;
    }
}
