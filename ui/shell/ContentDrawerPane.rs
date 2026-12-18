module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    public Button _btnAssetCategoryDrop;
    public ContextMenu _assetCategoryMenu;
    public ContextMenu _activeAssetDynamicMenu;
    private string _assetContextMenuKind = "";
    internal string _assetContextPath = "";
    internal string _assetContextParentFolder = "";
    public Border _prefabIsolationBar;
    internal string _projectBrowserMode = "assets";
    internal string _projectViewMode = "tree";
    internal bool _projectViewModeManual = false;
    internal Button _btnProjModeAssets;
    internal Button _btnProjModeResources;
    internal Button _btnProjModeData;
    internal Border _projectDataHost;
    internal Button _btnProjViewTree;
    internal Button _btnProjViewList;
    internal Button _btnProjViewGrid;
    internal StackPanel _projViewModeGroup;
    internal Grid _projectSplitGrid;
    internal Thumb _projectColumnSplitter;
    internal Grid _projectGridRightPane;
    internal ScrollViewer _projectGridScroll;
    internal Grid _projectRightContentHost;
    internal StackPanel _assetDetailsListPanel;
    internal StackPanel _assetTileFooterHost;
    internal float _projectFolderPaneW = 166.0f;
    internal string _selectedFolderCardPath = "";
    private Dictionary<string, Action<bool>> _assetSelectionVisuals;
    private Dictionary<string, Action<bool>> _folderSelectionVisuals;
    private bool _projectViewVisualsInitialized;
    private string _appliedProjectBrowserMode;
    private string _appliedProjectViewMode;
    private bool _appliedProjectTwoColumn;
    private bool _appliedProjectTileSlider;
    private int _appliedProjectFolderPaneWidth;
    private string _lastLocalizedAssetsReady = "Assets Ready";
    internal Dictionary<string, string> _assetSubLabelsMap;
    internal Dictionary<string, string> _assetSubKindsMap;
    internal Dictionary<string, bool> _assetSubExpanded;
    internal bool _assetsBatchInProgress = false;
    private bool _hasNativeAssetCatalog = false;
    public int AssetCatalogPublishCount = 0;
    private int _assetThumbnailCardGeneration = 0;
    private Grid[] _assetThumbnailSlots = new Grid[0];
    private string[] _assetThumbnailGuids = new string[0];
    private Dictionary<string, int> _assetThumbnailIndex = new Dictionary<string, int>();
    internal Grid _assetRootHost;
    internal ScrollViewer _projectResourcesScroll;
    internal StackPanel _projectResourcesList;
    internal TextBlock _assetTreeRootText;
    internal string[] _favoriteAssetFolders = new string[0];

    public bool IsFavoriteAssetFolder(string folderRel) {
        if (folderRel == null || folderRel.Length == 0 || this._favoriteAssetFolders == null) { return false; }
        for (int i = 0; i < this._favoriteAssetFolders.Length; i += 1) {
            if (this._favoriteAssetFolders[i] == folderRel) { return true; }
        }
        return false;
    }

    public void ToggleFavoriteAssetFolder(string folderRel) {
        if (folderRel == null || folderRel.Length == 0) { return; }
        var next = new string[0];
        bool removed = false;
        if (this._favoriteAssetFolders != null) {
            for (int i = 0; i < this._favoriteAssetFolders.Length; i += 1) {
                if (this._favoriteAssetFolders[i] == folderRel) {
                    removed = true;
                } else if (this._favoriteAssetFolders[i] != null && this._favoriteAssetFolders[i].Length > 0) {
                    next.Push(this._favoriteAssetFolders[i]);
                }
            }
        }
        if (!removed) {
            next.Push(folderRel);
        }
        this._favoriteAssetFolders = next;
        string serialized = EditorMath.JoinLines(this._favoriteAssetFolders);
        this.DispatchCommand("set_favorite_folders", this.EncodePayloadPair("textPayload", serialized));
        this.RebuildAssetTree();
    }

    public void HostSetFavoriteFolders(string newlineList) {
        var next = new string[0];
        if (newlineList != null && newlineList.Length > 0) {
            string[] lines = newlineList.Replace("\r", "").Split("\n");
            for (int i = 0; i < lines.Length; i += 1) {
                string t = lines[i].Trim();
                if (t.Length > 0) { next.Push(t); }
            }
        }
        this._favoriteAssetFolders = next;
        this.RebuildAssetTree();
    }

    private void InvalidateAssetContextMenu() {
        if (this._activeAssetDynamicMenu == null) { return; }
        this.CloseContextMenuSubmenus(this._activeAssetDynamicMenu);
        this._activeAssetDynamicMenu.IsOpen = false;
        this._activeAssetDynamicMenu.DisposeSubtree();
        this._activeAssetDynamicMenu = null;
    }

    internal void OpenAssetContextMenu(string path, bool isFolder, bool isPrefab, float x, float y) {
        bool hasImportInspector = false;
        bool isSpriteTex = false;
        string menuKind = "folder";
        if (isFolder) {
            // Folder commands capture their path and the current favorite label.
            menuKind += "|" + path + (this.IsFavoriteAssetFolder(path) ? "|favorite" : "");
        } else {
            hasImportInspector = this.AssetHasImportInspector(path);
            string lowP = path.ToLower();
            isSpriteTex = lowP.EndsWith(".png") || lowP.EndsWith(".jpg") || lowP.EndsWith(".jpeg");
            menuKind = (isPrefab ? "prefab" : "asset") + (hasImportInspector ? "|import" : "") + (isSpriteTex ? "|tex" : "");
        }

        if (this._assetContextMenuKind != menuKind) { this.InvalidateAssetContextMenu(); }
        if (this._activeAssetDynamicMenu != null && this._activeAssetDynamicMenu.IsOpen) {
            this.CloseContextMenuSubmenus(this._activeAssetDynamicMenu);
            this._activeAssetDynamicMenu.IsOpen = false;
        }
        this._assetContextPath = path;
        int slash = path.LastIndexOf("/");
        this._assetContextParentFolder = slash > 0 ? path.Substring(0, slash) : this._currentAssetFolder;
        if (this._activeAssetDynamicMenu == null) {
            this._activeAssetDynamicMenu = isFolder ? this.BuildFolderItemContextMenu(path) :
                this.BuildAssetTileContextMenu(isPrefab, hasImportInspector, isSpriteTex);
            this._assetContextMenuKind = menuKind;
        }
        this._activeAssetDynamicMenu.Open(this, x, y);
    }

    internal Grid BuildContentDrawerPane() {
        var self = this;
        this._projectBrowserMode = "assets";
        this._projectViewMode = "tree";
        this._projectViewModeManual = false;
        this._projectFolderPaneW = 166.0f;
        this._selectedFolderCardPath = "";
        this._assetsBatchInProgress = false;
        this._hasNativeAssetCatalog = false;
        this._assetSubLabelsMap = new Dictionary<string, string>();
        this._assetSubKindsMap = new Dictionary<string, string>();
        this._assetSubExpanded = new Dictionary<string, bool>();

        var assetHost = new Grid();
        this._assetRootHost = assetHost;
        assetHost.SetRowDefinitions("Auto,Auto,30,*,Auto");
        assetHost.SizeChanged += (object s, SizeChangedEventArgs e) => {
            if (e != null && e.WidthChanged) {
                self.SyncProjectResponsiveViewMode();
            }
        };
        assetHost.KeyDown += (object s, KeyEventArgs e) => {
            if (e == null || self.IsTextInputFocused()) { return; }
            bool alt = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
            if ((e.Key == KeyCode.Backspace && e.Modifiers == 0) || (e.Key == KeyCode.Up && alt)) {
                if (self.NavigateAssetFolderUp()) {
                    e.Handled = true;
                }
            }
        };

        // Row 0: Conditional Prefab Isolation Strip (collapsed unless isolating a prefab)
        this._prefabIsolationBar = new Border();
        this.BindThemeBackground(this._prefabIsolationBar, "Theme.BgHeader");
        this.BindThemeBorder(this._prefabIsolationBar, "Theme.Border");
        this._prefabIsolationBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this._prefabIsolationBar.Padding = new Thickness(4.0f, 3.0f, 4.0f, 3.0f);
        this._prefabIsolationBar.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(this._prefabIsolationBar, 0);

        var isoRow = new StackPanel();
        isoRow.Orientation = Orientation.Horizontal;
        isoRow.Spacing = 6.0f;
        isoRow.VerticalAlignment = VerticalAlignment.Center;

        this._btnExitIsolation = this.MakeTinyButton("Exit Isolation", "Exit Prefab Isolation & Return to Active Scene", "Theme.BgInput", "Theme.TextSecondary", "exit_prefab_isolation");
        this.SetDualIconButtonContent(this._btnExitIsolation, "exit_iso", "BtnExitIsolation", "Exit Isolation", "Theme.Purple", "Theme.TextSecondary", 11.5f);
        this._btnExitIsolation.Visibility = Visibility.Collapsed;

        this.PrefabIsolationBanner = new TextBlock();
        this.PrefabIsolationBanner.Text = "";
        this.PrefabIsolationBanner.FontSize = 11.0f;
        this.BindThemeForeground(this.PrefabIsolationBanner, "Theme.Warning");
        this.PrefabIsolationBanner.VerticalAlignment = VerticalAlignment.Center;
        this.PrefabIsolationBanner.Visibility = Visibility.Collapsed;

        isoRow.AddChild(this._btnExitIsolation);
        isoRow.AddChild(this.PrefabIsolationBanner);
        this._prefabIsolationBar.Child = isoRow;

        // Project navigation never competes with asset-only actions at narrow widths.
        var projTabBar = new Border();
        this.BindThemeBackground(projTabBar, "Theme.BgHeader");
        this.BindThemeBorder(projTabBar, "Theme.BorderSubtle");
        projTabBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        projTabBar.Padding = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        UIElement.SetGridRow(projTabBar, 1);

        var projTabGrid = new Grid();
        projTabGrid.SetRowDefinitions("Auto,Auto");
        projTabGrid.RowSpacing = 2.0f;

        var projSwitch = new StackPanel();
        projSwitch.Orientation = Orientation.Horizontal;
        projSwitch.Spacing = 2.0f;
        projSwitch.VerticalAlignment = VerticalAlignment.Center;

        this._btnProjModeAssets = this.MakeTinyButton(this.LocText("TabProjectAssets", "Assets"), "Browse Project Files & Assets", "Theme.BgToggleActive", "Theme.TextPrimary", "");
        this._btnProjModeAssets.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnProjModeAssets, true, true);
        this._btnProjModeAssets.Click += (object s, RoutedEventArgs e) => { self.SetProjectBrowserMode("assets"); };

        this._btnProjModeResources = this.MakeTinyButton(this.LocText("TabProjectResources", "Resources"), "Browse XAML Resources (Local / App.xaml / Merged)", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnProjModeResources.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnProjModeResources, false, true);
        this._btnProjModeResources.Click += (object s, RoutedEventArgs e) => { self.SetProjectBrowserMode("resources"); };

        this._btnProjModeData = this.MakeTinyButton(this.LocText("TabProjectData", "Data"), "Author Design Data Presets & Drag Fields onto Canvas to Bind", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnProjModeData.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnProjModeData, false, true);
        this._btnProjModeData.Click += (object s, RoutedEventArgs e) => { self.OpenDockedXamlDataTab(); };

        projSwitch.AddChild(this._btnProjModeAssets);
        projSwitch.AddChild(this._btnProjModeResources);
        projSwitch.AddChild(this._btnProjModeData);
        Border projSwitchWell = this.MakeSegmentedCapsuleHost(projSwitch);
        projSwitchWell.HorizontalAlignment = HorizontalAlignment.Left;
        UIElement.SetGridRow(projSwitchWell, 0);

        this._projViewModeGroup = new StackPanel();
        this._projViewModeGroup.Orientation = Orientation.Horizontal;
        this._projViewModeGroup.Spacing = 2.0f;
        this._projViewModeGroup.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridRow(this._projViewModeGroup, 1);

        this._btnProjViewTree = this.MakeCompactIconButton(
            "tree_view",
            this.LocText("TipProjTreeMode", "Compact Hierarchy Tree Mode"),
            "Theme.BgToggleActive", "Theme.TextPrimary", "");
        this._btnProjViewTree.Width = 24.0f;
        this._btnProjViewTree.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnProjViewTree, true, false);
        this._btnProjViewTree.Click += (object s, RoutedEventArgs e) => {
            self.SetProjectViewMode("tree", true);
        };

        this._btnProjViewList = this.MakeCompactIconButton(
            "list_columns",
            this.LocText("LocViewList", "Details List"),
            "Theme.BgInput", "Theme.TextMuted", "");
        this._btnProjViewList.Width = 24.0f;
        this._btnProjViewList.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnProjViewList, false, false);
        this._btnProjViewList.Click += (object s, RoutedEventArgs e) => {
            self.SetProjectViewMode("list", true);
        };

        this._btnProjViewGrid = this.MakeCompactIconButton(
            "grid_view",
            this.LocText("TipProjGridMode", "Two-Column Folder & Thumbnail Grid"),
            "Theme.BgInput", "Theme.TextMuted", "");
        this._btnProjViewGrid.Width = 24.0f;
        this._btnProjViewGrid.Height = 20.0f;
        this.StyleRestrainedTogglePill(this._btnProjViewGrid, false, false);
        this._btnProjViewGrid.Click += (object s, RoutedEventArgs e) => {
            self.SetProjectViewMode("grid", true);
        };

        var btnImportTexture = this.MakeTinyButton(this.BpLoc("BtnImportTexture", "Import Image", "导入图片"), "Import a PNG or JPEG into the current folder", "Theme.BgInput", "Theme.AccentHover", "");
        btnImportTexture.Height = 20.0f;
        btnImportTexture.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("import_texture", self.EncodePayloadPair("assetPath", self._currentAssetFolder));
        };
        this._projViewModeGroup.AddChild(btnImportTexture);
        this._projViewModeGroup.AddChild(this._btnProjViewTree);
        this._projViewModeGroup.AddChild(this._btnProjViewList);
        this._projViewModeGroup.AddChild(this._btnProjViewGrid);

        projTabGrid.AddChild(projSwitchWell);
        projTabGrid.AddChild(this._projViewModeGroup);
        projTabBar.Child = projTabGrid;

        // Row 2: Search Filter + Compact Category Dropdown on one clean row
        var filterRow = new Grid();
        filterRow.SetColumnDefinitions("*,Auto");
        filterRow.ColumnSpacing = 4.0f;
        filterRow.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        UIElement.SetGridRow(filterRow, 2);

        this.AssetSearchBox = new TextBox();
        this.StyleStudioTextBox(this.AssetSearchBox);
        this.AssetSearchBox.PlaceholderText = this.LocText("FilterAssetsPlaceholder", "Filter assets...");
        this.AssetSearchBox.MinWidth = 0.0f;
        this.AssetSearchBox.MinHeight = 0.0f;
        this.AssetSearchBox.Height = 23.0f;
        this.AssetSearchBox.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        this.AssetSearchBox.FontSize = 11.0f;
        UIElement.SetGridColumn(this.AssetSearchBox, 0);
        this.AssetSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            string filter = self.AssetSearchBox.Text == null ? "" : self.AssetSearchBox.Text.Trim().ToLower();
            if (self._assetFilterText == filter) { return; }
            self._assetFilterText = filter;
            if (self._assetFilterText.Length > 0 && self.MainDock != null) {
                self.MainDock.ActivatePane("project");
            }
            if (self._projectBrowserMode == "resources") {
                self.RebuildProjectXamlResourcesList();
            } else {
                self.RebuildAssetTree();
            }
        };

        this._btnAssetCategoryDrop = this.MakeDropdownButton("All", "Filter Assets by Category", "Theme.BgInput", "Theme.TextSecondary");
        this._btnAssetCategoryDrop.Height = 23.0f;
        this._btnAssetCategoryDrop.FontSize = 10.5f;
        this.SetDropdownButtonLabel(this._btnAssetCategoryDrop, "All", "Theme.TextSecondary");
        this.MarkButtonLocalChrome(this._btnAssetCategoryDrop);
        this._btnAssetCategoryDrop.Click += (object s, RoutedEventArgs e) => {
            if (self._assetCategoryMenu != null && self._assetCategoryMenu.IsOpen &&
                self.IsSameElement(self._assetCategoryMenu.PlacementTarget, self._btnAssetCategoryDrop)) {
                self._assetCategoryMenu.IsOpen = false;
                return;
            }
            if (self._assetCategoryMenu == null) {
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string[] labels = new string[12];
                string[] keys = new string[12];
                labels[0] = "All"; keys[0] = "All";
                labels[1] = "Scenes"; keys[1] = "Scene";
                labels[2] = "Prefabs"; keys[2] = "Prefab";
                labels[3] = "Scripts"; keys[3] = "Script";
                labels[4] = "XAML"; keys[4] = "XAML";
                labels[5] = "Motion (.amob)"; keys[5] = "Motion";
                labels[6] = "Graphs"; keys[6] = "Graph";
                labels[7] = "Materials"; keys[7] = "Material";
                labels[8] = "Sequencers"; keys[8] = "Seq";
                labels[9] = "Textures"; keys[9] = "Tex";
                labels[10] = "glTF Meshes"; keys[10] = "glTF";
                labels[11] = "Audio"; keys[11] = "Audio";
                string[] catIcons = new string[12];
                catIcons[0] = "layers"; catIcons[1] = "scene"; catIcons[2] = "prefab"; catIcons[3] = "script";
                catIcons[4] = "xaml"; catIcons[5] = "motion_amob"; catIcons[6] = "graph"; catIcons[7] = "material";
                catIcons[8] = "seq"; catIcons[9] = "image_tex"; catIcons[10] = "mesh_3d"; catIcons[11] = "audio";
                for (int ci = 0; ci < 12; ci += 1) {
                    string capK = keys[ci];
                    MenuItem mi = self.MakeStudioMenuItem(catIcons[ci], labels[ci], "", false, false, "Theme.TextSecondary");
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        self.HostSetAssetCategoryFilter(capK);
                    };
                    cm.AddItem(mi);
                }
                self._assetCategoryMenu = cm;
            }
            self._assetCategoryMenu.PlacementTarget = self._btnAssetCategoryDrop;
            self._assetCategoryMenu.IsOpen = true;
        };
        UIElement.SetGridColumn(this._btnAssetCategoryDrop, 1);

        filterRow.AddChild(this.AssetSearchBox);
        filterRow.AddChild(this._btnAssetCategoryDrop);

        // Row 3: Dual-Mode Project Browser (Compact Tree OR Two-Column Folder Tree + Thumbnail Grid) + XAML Resources Drawer
        var treeBorder = new Border();
        this.AssetTreeBorder = treeBorder;
        this.BindThemeBackground(treeBorder, "Theme.BgPanel");
        this.BindThemeBorder(treeBorder, "Theme.Border");
        treeBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        UIElement.SetGridRow(treeBorder, 3);

        var treeContentHost = new Grid();
        this._projectSplitGrid = new Grid();
        this._projectSplitGrid.SetColumnDefinitions("*,0,0");

        this.AssetFolderTree = new TreeView();
        this.AssetFolderTree.Focusable = true;
        this.AssetFolderTree.Margin = new Thickness(2.0f);
        this.AssetFolderTree.Padding = new Thickness(2.0f, 2.0f, 2.0f, 4.0f);
        this.AssetFolderTree.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        this.AssetFolderTree.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "project";
        };
        UIElement.SetGridColumn(this.AssetFolderTree, 0);

        this._projectColumnSplitter = new Thumb();
        this._projectColumnSplitter.Width = 4.0f;
        this.BindThemeBackground(this._projectColumnSplitter, "Theme.Border");
        this._projectColumnSplitter.Visibility = Visibility.Collapsed;
        this._projectColumnSplitter.DragDelta += (object s, DragDeltaEventArgs e) => {
            self._projectFolderPaneW = Math.Clampf(self._projectFolderPaneW + e.HorizontalChange, 120.0f, 320.0f);
            self.ApplyProjectViewModeVisuals();
        };
        UIElement.SetGridColumn(this._projectColumnSplitter, 1);

        this._projectGridRightPane = new Grid();
        this._projectGridRightPane.SetRowDefinitions("24,*");
        this._projectGridRightPane.Visibility = Visibility.Collapsed;
        UIElement.SetGridColumn(this._projectGridRightPane, 2);

        var crumbBorder = new Border();
        this.BindThemeBackground(crumbBorder, "Theme.BgHeader");
        this.BindThemeBorder(crumbBorder, "Theme.BorderSubtle");
        crumbBorder.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        crumbBorder.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(crumbBorder, 0);

        this.AssetBreadcrumbPanel = new StackPanel();
        this.AssetBreadcrumbPanel.Orientation = Orientation.Horizontal;
        this.AssetBreadcrumbPanel.Spacing = 3.0f;
        this.AssetBreadcrumbPanel.VerticalAlignment = VerticalAlignment.Center;
        this.AssetBreadcrumbs = new TextBlock("Assets");
        this.AssetBreadcrumbs.FontSize = 10.5f;
        this.AssetBreadcrumbs.Visibility = Visibility.Collapsed;
        crumbBorder.Child = this.AssetBreadcrumbPanel;
        this._projectGridRightPane.AddChild(crumbBorder);

        this._projectGridScroll = new ScrollViewer();
        this._projectGridScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._projectGridScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        this._projectGridScroll.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        this._projectGridScroll.MouseWheel += (object s, MouseWheelEventArgs e) => {
            if (e != null && KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl())) {
                float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
                if (Math.Absf(dy) > 0.01f) {
                    self.SetAssetTileSize(self._assetTileSize + (dy > 0.0f ? 12.0f : -12.0f));
                    e.Handled = true;
                }
            }
        };
        UIElement.SetGridRow(this._projectGridScroll, 1);

        this._projectRightContentHost = new Grid();

        this.AssetListPanel = new WrapPanel();
        this.AssetListPanel.Orientation = Orientation.Horizontal;
        this.AssetListPanel.Spacing = 6.0f;
        this.AssetListPanel.Margin = new Thickness(6.0f);
        this.AssetListPanel.Visibility = Visibility.Collapsed;
        this.AssetListPanel.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        this.AssetListPanel.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "project";
        };

        this._assetDetailsListPanel = new StackPanel();
        this._assetDetailsListPanel.Orientation = Orientation.Vertical;
        this._assetDetailsListPanel.Spacing = 1.0f;
        this._assetDetailsListPanel.Margin = new Thickness(4.0f, 3.0f, 4.0f, 4.0f);
        this._assetDetailsListPanel.Visibility = Visibility.Collapsed;
        this._assetDetailsListPanel.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        this._assetDetailsListPanel.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "project";
        };

        this._projectRightContentHost.AddChild(this.AssetListPanel);
        this._projectRightContentHost.AddChild(this._assetDetailsListPanel);
        this._projectGridScroll.Content = this._projectRightContentHost;
        this._projectGridRightPane.AddChild(this._projectGridScroll);

        this._projectSplitGrid.AddChild(this.AssetFolderTree);
        this._projectSplitGrid.AddChild(this._projectColumnSplitter);
        this._projectSplitGrid.AddChild(this._projectGridRightPane);
        treeContentHost.AddChild(this._projectSplitGrid);

        this._projectResourcesScroll = new ScrollViewer();
        this._projectResourcesScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._projectResourcesScroll.Visibility = Visibility.Collapsed;
        this._projectResourcesList = new StackPanel();
        this._projectResourcesList.Orientation = Orientation.Vertical;
        this._projectResourcesList.Spacing = 3.0f;
        this._projectResourcesList.Margin = new Thickness(6.0f);
        this._projectResourcesScroll.Content = this._projectResourcesList;
        treeContentHost.AddChild(this._projectResourcesScroll);

        this._projectDataHost = new Border();
        this._projectDataHost.Visibility = Visibility.Collapsed;
        if (this._xamlDockedDataBody == null) { this._xamlDockedDataBody = new Grid(); }
        this._xamlDockedDataBody.Margin = new Thickness(4.0f);
        this._xamlDockedDataBody.ClipToBounds = true;
        this._projectDataHost.Child = this._xamlDockedDataBody;
        treeContentHost.AddChild(this._projectDataHost);

        treeBorder.Child = treeContentHost;

        // Row 4: Deduplicated inner footer (collapsed by default so MainStatusBar is the single source of truth;
        // AssetImpactBanner stays alive for E2E & Grid-mode tile size controls)
        var impactBorder = new Border();
        this.BindThemeBackground(impactBorder, "Theme.BgPanel");
        this.BindThemeBorder(impactBorder, "Theme.Border");
        impactBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        impactBorder.Padding = new Thickness(8.0f, 2.0f, 6.0f, 2.0f);
        impactBorder.Visibility = Visibility.Collapsed;
        UIElement.SetGridRow(impactBorder, 4);

        var footerGrid = new Grid();
        footerGrid.SetColumnDefinitions("*,Auto");
        footerGrid.ColumnSpacing = 6.0f;

        this._lastLocalizedAssetsReady = this.LocText("LocAssetsReady", "Assets Ready");
        this.AssetImpactBanner = new TextBlock(this._lastLocalizedAssetsReady);
        this.AssetImpactBanner.FontSize = 11.0f;
        this.AssetImpactBanner.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(this.AssetImpactBanner, "Theme.TextMuted");
        this.AssetImpactBanner.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this.AssetImpactBanner, 0);

        this._assetTileFooterHost = new StackPanel();
        this._assetTileFooterHost.Orientation = Orientation.Horizontal;
        this._assetTileFooterHost.Spacing = 2.0f;
        this._assetTileFooterHost.VerticalAlignment = VerticalAlignment.Center;
        this._assetTileFooterHost.Visibility = Visibility.Collapsed;
        UIElement.SetGridColumn(this._assetTileFooterHost, 1);

        this._btnTileS = this.MakeTinyButton("S", "Small Tiles (56px)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTileS.Width = 18.0f;
        this._btnTileS.Height = 18.0f;
        this.MarkButtonLocalChrome(this._btnTileS);
        this._btnTileS.Click += (object s, RoutedEventArgs e) => { self.SetAssetTileSize(56.0f); };

        this._btnTileM = this.MakeTinyButton("M", "Medium Tiles (80px)", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTileM.Width = 18.0f;
        this._btnTileM.Height = 18.0f;
        this.MarkButtonLocalChrome(this._btnTileM);
        this._btnTileM.Click += (object s, RoutedEventArgs e) => { self.SetAssetTileSize(80.0f); };

        this._btnTileL = this.MakeTinyButton("L", "Large Tiles (112px)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTileL.Width = 18.0f;
        this._btnTileL.Height = 18.0f;
        this.MarkButtonLocalChrome(this._btnTileL);
        this._btnTileL.Click += (object s, RoutedEventArgs e) => { self.SetAssetTileSize(112.0f); };

        this.AssetTileSizeSlider = new Slider();
        this.AssetTileSizeSlider.Minimum = 48.0f;
        this.AssetTileSizeSlider.Maximum = 128.0f;
        this.AssetTileSizeSlider.Value = this._assetTileSize;
        this.AssetTileSizeSlider.Width = 54.0f;
        this.AssetTileSizeSlider.VerticalAlignment = VerticalAlignment.Center;
        this.AssetTileSizeSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressSliderEvents) {
                self.SetAssetTileSize(e.NewValue);
            }
        };

        this._assetTileFooterHost.AddChild(this._btnTileS);
        this._assetTileFooterHost.AddChild(this._btnTileM);
        this._assetTileFooterHost.AddChild(this._btnTileL);
        this._assetTileFooterHost.AddChild(this.AssetTileSizeSlider);

        footerGrid.AddChild(this.AssetImpactBanner);
        footerGrid.AddChild(this._assetTileFooterHost);
        impactBorder.Child = footerGrid;

        assetHost.AddChild(this._prefabIsolationBar);
        assetHost.AddChild(projTabBar);
        assetHost.AddChild(filterRow);
        assetHost.AddChild(treeBorder);
        assetHost.AddChild(impactBorder);
        this.UpdateTilePresetButtonColors();
        this.ApplyProjectViewModeVisuals();
        this.RebuildBreadcrumbs();
        return assetHost;
    }

    public void HostSetProjectViewMode(string mode) {
        this.SetProjectViewMode(mode, true);
    }

    public void SetProjectViewMode(string mode, bool isManual) {
        string m = mode == null ? "tree" : mode.Trim().ToLower();
        string nextMode = "tree";
        if (m == "grid") { nextMode = "grid"; }
        else if (m == "list") { nextMode = "list"; }
        if (isManual) {
            this._projectViewModeManual = true;
        }
        bool changed = (this._projectViewMode != nextMode);
        this._projectViewMode = nextMode;
        this.ApplyProjectViewModeVisuals();
        if (changed && this._projectBrowserMode == "assets") {
            this.RebuildAssetTree();
        }
    }

    internal float CurrentProjectPaneWidth() {
        if (this._assetRootHost == null) { return 280.0f; }
        if (this._assetRootHost.ActualWidth > 1.0f) { return this._assetRootHost.ActualWidth; }
        if (this._assetRootHost.ScreenBoundsWidth > 1.0f) { return this._assetRootHost.ScreenBoundsWidth; }
        return 280.0f;
    }

    internal void SyncProjectResponsiveViewMode() {
        if (this._projectBrowserMode != "assets" || this._assetRootHost == null) {
            return;
        }
        float w = this.CurrentProjectPaneWidth();
        if (w <= 10.0f) { return; }
        if (!this._projectViewModeManual) {
            string autoMode = (w >= 420.0f) ? "grid" : "tree";
            if (this._projectViewMode != autoMode) {
                this._projectViewMode = autoMode;
                this.RebuildAssetTree();
                return;
            }
        }
        this.ApplyProjectViewModeVisuals();
    }

    internal void ApplyProjectViewModeVisuals() {
        bool isRes = (this._projectBrowserMode == "resources");
        bool isData = (this._projectBrowserMode == "data");
        bool isNonAsset = (isRes || isData);
        bool isList = (!isNonAsset && this._projectViewMode == "list");
        bool isGrid = (!isNonAsset && this._projectViewMode == "grid");
        bool isRightView = (isGrid || isList);
        float w = this.CurrentProjectPaneWidth();
        bool showTwoColumn = isRightView && (w >= 420.0f);
        bool showTileSlider = isGrid && w >= 340.0f;
        int folderPaneWidth = showTwoColumn ? EditorMath.RoundToInt(this._projectFolderPaneW) : 0;
        if (this._projectViewVisualsInitialized &&
            this._appliedProjectBrowserMode == this._projectBrowserMode &&
            this._appliedProjectViewMode == this._projectViewMode &&
            this._appliedProjectTwoColumn == showTwoColumn &&
            this._appliedProjectTileSlider == showTileSlider &&
            this._appliedProjectFolderPaneWidth == folderPaneWidth) {
            return;
        }
        this._projectViewVisualsInitialized = true;
        this._appliedProjectBrowserMode = this._projectBrowserMode;
        this._appliedProjectViewMode = this._projectViewMode;
        this._appliedProjectTwoColumn = showTwoColumn;
        this._appliedProjectTileSlider = showTileSlider;
        this._appliedProjectFolderPaneWidth = folderPaneWidth;

        if (this._projViewModeGroup != null) {
            this._projViewModeGroup.Visibility = isNonAsset ? Visibility.Collapsed : Visibility.Visible;
        }
        if (this._btnProjViewTree != null) {
            bool treeAct = (!isNonAsset && !isRightView);
            this.StyleRestrainedTogglePill(this._btnProjViewTree, treeAct, false);
            this.SetPureIconButtonContent(this._btnProjViewTree, "tree_view", treeAct ? "Theme.TextPrimary" : "Theme.TextMuted", 11.5f);
        }
        if (this._btnProjViewList != null) {
            this.StyleRestrainedTogglePill(this._btnProjViewList, isList, false);
            this.SetPureIconButtonContent(this._btnProjViewList, "list_columns", isList ? "Theme.TextPrimary" : "Theme.TextMuted", 11.5f);
        }
        if (this._btnProjViewGrid != null) {
            this.StyleRestrainedTogglePill(this._btnProjViewGrid, isGrid, false);
            this.SetPureIconButtonContent(this._btnProjViewGrid, "grid_view", isGrid ? "Theme.TextPrimary" : "Theme.TextMuted", 11.5f);
        }
        if (this._projectSplitGrid != null) {
            this._projectSplitGrid.Visibility = isNonAsset ? Visibility.Collapsed : Visibility.Visible;
            if (isRightView) {
                if (showTwoColumn) {
                    this._projectSplitGrid.SetColumnDefinitions(
                        EditorMath.IntToStr(folderPaneWidth) + ",4,*");
                } else {
                    this._projectSplitGrid.SetColumnDefinitions("0,0,*");
                }
            } else {
                this._projectSplitGrid.SetColumnDefinitions("*,0,0");
            }
        }
        if (this.AssetFolderTree != null) {
            if (isRes) {
                this.AssetFolderTree.Visibility = Visibility.Collapsed;
            } else if (isRightView) {
                this.AssetFolderTree.Visibility = showTwoColumn ? Visibility.Visible : Visibility.Collapsed;
            } else {
                this.AssetFolderTree.Visibility = Visibility.Visible;
            }
        }
        if (this._projectColumnSplitter != null) {
            this._projectColumnSplitter.Visibility = showTwoColumn ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._projectGridRightPane != null) {
            this._projectGridRightPane.Visibility = isRightView ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.AssetListPanel != null) {
            this.AssetListPanel.Visibility = isGrid ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._assetDetailsListPanel != null) {
            this._assetDetailsListPanel.Visibility = isList ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._assetTileFooterHost != null) {
            this._assetTileFooterHost.Visibility = isGrid ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.AssetTileSizeSlider != null) {
            this.AssetTileSizeSlider.Visibility = showTileSlider ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    internal void ApplyLocalizedContentDrawerUi() {
        this._assetCategoryMenu = null;
        if (this._btnProjViewTree != null) {
            this._btnProjViewTree.SetToolTip(this.LocText("TipProjTreeMode", "Compact Hierarchy Tree Mode"));
        }
        if (this._btnProjViewList != null) {
            this._btnProjViewList.SetToolTip(this.LocText("LocViewList", "Details List"));
        }
        if (this._btnProjViewGrid != null) {
            this._btnProjViewGrid.SetToolTip(this.LocText("TipProjGridMode", "Two-Column Folder & Thumbnail Grid"));
        }
        string nextReady = this.LocText("LocAssetsReady", "Assets Ready");
        if (this.AssetImpactBanner != null) {
            string curTxt = this.AssetImpactBanner.Text == null ? "" : this.AssetImpactBanner.Text;
            if (curTxt.Length == 0 || curTxt == "Assets Ready" || curTxt == this._lastLocalizedAssetsReady) {
                this.AssetImpactBanner.Text = nextReady;
            }
        }
        this._lastLocalizedAssetsReady = nextReady;
        this.ApplyProjectViewModeVisuals();
        this.RebuildBreadcrumbs();
        this.RebuildAssetTree();
    }

    public void HostSetProjectBrowserMode(string mode) {
        this.SetProjectBrowserMode(mode);
    }

    public void SetProjectBrowserMode(string mode) {
        string m = (mode == "resources") ? "resources" : ((mode == "data") ? "data" : "assets");
        this._projectBrowserMode = m;
        bool isAssets = (m == "assets");
        bool isRes = (m == "resources");
        bool isData = (m == "data");
        if (this._btnProjModeAssets != null) {
            this.StyleRestrainedTogglePill(this._btnProjModeAssets, isAssets, true);
        }
        if (this._btnProjModeResources != null) {
            this.StyleRestrainedTogglePill(this._btnProjModeResources, isRes, true);
        }
        if (this._btnProjModeData != null) {
            this.StyleRestrainedTogglePill(this._btnProjModeData, isData, true);
        }
        if (this._btnAssetCategoryDrop != null) {
            this._btnAssetCategoryDrop.Visibility = isAssets ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._projViewModeGroup != null) {
            this._projViewModeGroup.Visibility = isAssets ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.AssetSearchBox != null) {
            this.AssetSearchBox.Visibility = isData ? Visibility.Collapsed : Visibility.Visible;
            this.AssetSearchBox.PlaceholderText = isRes
                ? this.LocText("FilterResourcesPlaceholder", "Filter resources...")
                : this.LocText("FilterAssetsPlaceholder", "Filter assets...");
        }
        if (this.AssetFolderTree != null) {
            this.AssetFolderTree.Visibility = isAssets ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._projectResourcesScroll != null) {
            this._projectResourcesScroll.Visibility = isRes ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._projectDataHost != null) {
            this._projectDataHost.Visibility = isData ? Visibility.Visible : Visibility.Collapsed;
        }
        this.ApplyProjectViewModeVisuals();
        if (isRes) {
            this.RebuildProjectXamlResourcesList();
        } else if (isData) {
            if (this._xamlDockedDataBody != null) { this._xamlDockedDataBody.Visibility = Visibility.Visible; }
            this.RebuildDockedXamlDataTab();
        } else {
            this.RebuildAssetTree();
        }
    }

    public void HostCommitXamlResources() {
        int resCnt = this._xamlResKeys != null ? this._xamlResKeys.Length : 0;
        if (this._btnProjModeResources != null) {
            this._btnProjModeResources.SetContent(
                this.LocText("TabProjectResources", "Resources") + " (" + EditorMath.IntToStr(resCnt) + ")");
        }
        this.RebuildProjectXamlResourcesList();
    }

    public void RebuildProjectXamlResourcesList() {
        if (this._projectResourcesList == null) { return; }
        this.ClearPanelChildrenSafely(this._projectResourcesList);
        var self = this;
        string flt = this._assetFilterText == null ? "" : this._assetFilterText.Trim().ToLower();
        if (this._xamlResKeys == null || this._xamlResKeys.Length == 0) {
            var emptyTb = new TextBlock("No XAML resources indexed.");
            emptyTb.FontSize = 10.5f;
            emptyTb.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            this._projectResourcesList.AddChild(emptyTb);
            return;
        }
        int shown = 0;
        for (int pass = 0; pass < 2; pass += 1) {
            bool wantColorGroup = (pass == 0);
            bool addedGroupHdr = false;
            for (int ri = 0; ri < this._xamlResKeys.Length; ri += 1) {
                string rKey = this._xamlResKeys[ri];
                string rKind = this._xamlResKinds[ri];
                string rVal = this._xamlResValues[ri];
                bool isCol = this.IsColorOrBrushResourceItem(rKind, rVal);
                if (isCol != wantColorGroup) { continue; }
                string rScope = (this._xamlResScopes != null && ri < this._xamlResScopes.Length) ? this._xamlResScopes[ri] : "Local";
                string rFile = (this._xamlResFiles != null && ri < this._xamlResFiles.Length) ? this._xamlResFiles[ri] : "";
                int rLine = (this._xamlResLines != null && ri < this._xamlResLines.Length) ? this._xamlResLines[ri] : 1;
                int useCnt = (this._xamlResUsageCounts != null && ri < this._xamlResUsageCounts.Length) ? this._xamlResUsageCounts[ri] : 0;
                if (flt.Length > 0) {
                    string hay = (rKey + " " + rKind + " " + rScope + " " + rVal).ToLower();
                    if (!hay.Contains(flt)) { continue; }
                }
                if (!addedGroupHdr) {
                    var grpHdr = new TextBlock(wantColorGroup ? "COLORS & BRUSH TOKENS" : "STYLES, TEMPLATES & METRICS");
                    grpHdr.FontSize = 9.5f;
                    grpHdr.FontWeight = "SemiBold";
                    grpHdr.Margin = new Thickness(2.0f, shown == 0 ? 1.0f : 5.0f, 0.0f, 2.0f);
                    this.BindThemeForeground(grpHdr, "Theme.TextMuted");
                    this._projectResourcesList.AddChild(grpHdr);
                    addedGroupHdr = true;
                }
                shown += 1;
                string capKey = rKey;
                string capKind = rKind;
                string identity = this._xamlResIdentities != null && ri < this._xamlResIdentities.Length ? this._xamlResIdentities[ri] : "";
                string docToken = this._xamlResourceDocumentToken;
                bool canApply = this.CanApplyXamlResourceRow(rScope, rKind, identity);

                var rowWrap = new Border();
                rowWrap.CornerRadius = new CornerRadius(3.0f);
                rowWrap.Padding = new Thickness(4.0f, 3.0f, 4.0f, 3.0f);
                this.BindThemeBackground(rowWrap, "Theme.BgSurface");

                var resRow = new Grid();
                resRow.SetColumnDefinitions("14,Auto,*,Auto,Auto,Auto");
                resRow.ColumnSpacing = 4.0f;

                var swatch = new Border();
                swatch.Width = 12.0f;
                swatch.Height = 12.0f;
                swatch.CornerRadius = new CornerRadius(3.0f);
                swatch.BorderThickness = new Thickness(1.0f);
                this.BindThemeBorder(swatch, "Theme.Border");
                if (rVal.StartsWith("#") && (rVal.Length == 7 || rVal.Length == 9)) {
                    swatch.Background = new SolidColorBrush(rVal);
                } else {
                    this.BindThemeBackground(swatch, isCol ? "Theme.Accent" : "Theme.Purple");
                }
                swatch.VerticalAlignment = VerticalAlignment.Center;
                if (rScope == "Local" && identity.Length > 0 && (rKind == "SolidColorBrush" || rKind == "Color") &&
                    !rVal.Trim().StartsWith("{")) {
                    swatch.SetToolTip("Click to edit Design Token '" + rKey + "' color");
                    swatch.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                        self.OpenResourceTokenColorMenu(swatch, capKey, identity);
                        if (e != null) { e.Handled = true; }
                    };
                }
                UIElement.SetGridColumn(swatch, 0);

                string scopeFg = "Theme.AccentHover";
                if (rScope == "App") { scopeFg = "Theme.Purple"; }
                else if (rScope == "Merged") { scopeFg = "Theme.Warning"; }
                else if (rScope == "Theme") { scopeFg = "Theme.Info"; }
                var scopePill = new Border();
                scopePill.CornerRadius = new CornerRadius(3.0f);
                scopePill.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
                scopePill.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeBackground(scopePill, "Theme.BgInput");
                var scopeBadge = new TextBlock(rScope);
                scopeBadge.FontSize = 9.0f;
                scopeBadge.FontWeight = "SemiBold";
                scopeBadge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(scopeBadge, scopeFg);
                scopePill.Child = scopeBadge;
                UIElement.SetGridColumn(scopePill, 1);

                var lbl = new TextBlock(rKey + (rVal.StartsWith("#") ? (" " + rVal) : (" · " + rKind)));
                lbl.FontSize = 10.5f;
                lbl.TextTrimming = TextTrimming.CharacterEllipsis;
                lbl.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(lbl, "Theme.TextPrimary");
                lbl.SetToolTip(rFile + ":" + EditorMath.IntToStr(rLine) +
                    (canApply ? " | Drag to a Brush property in the Inspector" : " | Reference-only in this view"));
                if (canApply) { this.AttachXamlResourceDrag(lbl, rKey, identity, docToken); }
                UIElement.SetGridColumn(lbl, 2);

                var useBadge = new TextBlock("×" + EditorMath.IntToStr(useCnt));
                useBadge.FontSize = 9.5f;
                useBadge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(useBadge, useCnt > 0 ? "Theme.Info" : "Theme.TextMuted");
                UIElement.SetGridColumn(useBadge, 3);

                var gotoBtn = this.MakeCompactIconButton("open_external", "Jump to Resource Definition '" + rKey + "'", "Theme.BgInput", "Theme.AccentHover", "");
                gotoBtn.Width = 20.0f;
                gotoBtn.Height = 18.0f;
                gotoBtn.IsEnabled = identity.Length > 0;
                this.MarkButtonLocalChrome(gotoBtn);
                gotoBtn.Click += (object s, RoutedEventArgs e) => {
                    self.GoToXamlResourceRow(identity);
                };
                UIElement.SetGridColumn(gotoBtn, 4);

                var applyBtn = this.MakeTinyButton(this.LocText("BtnApply", "Apply"), "Apply '" + rKey + "' to Selected Element", "Theme.BgInput", "Theme.Success", "");
                applyBtn.Height = 18.0f;
                this.MarkButtonLocalChrome(applyBtn);
                applyBtn.IsEnabled = canApply && this._activeStageDocKind == "xaml" && this._xamlCtxSelectedId >= 0;
                applyBtn.SetToolTip(canApply ? "Apply the exact definition to the active Inspector Brush slot"
                    : "Read-only: only local or merged Brush definitions support Apply");
                applyBtn.Click += (object s, RoutedEventArgs e) => {
                    if (self._activeStageDocKind == "xaml" && self._xamlCtxSelectedId >= 0) {
                        self.ApplyXamlResourceRow(identity, docToken, self._xamlCtxSelectedId, self._xamlInspBrushTarget);
                    }
                };
                UIElement.SetGridColumn(applyBtn, 5);

                resRow.AddChild(swatch);
                resRow.AddChild(scopePill);
                resRow.AddChild(lbl);
                resRow.AddChild(useBadge);
                resRow.AddChild(gotoBtn);
                resRow.AddChild(applyBtn);
                rowWrap.Child = resRow;
                this._projectResourcesList.AddChild(rowWrap);
            }
        }
        if (shown == 0) {
            var noneTb = new TextBlock("No matching XAML resources.");
            noneTb.FontSize = 10.5f;
            this.BindThemeForeground(noneTb, "Theme.TextMuted");
            this._projectResourcesList.AddChild(noneTb);
        }
    }

    public ContextMenu BuildFolderBackgroundContextMenu() {
        return this.BuildFolderBackgroundContextMenu(this._currentAssetFolder);
    }

    private void PopulateCreateAssetSubmenu(MenuItem createMenu, string targetFolder, bool useAssetMenuFolder = false) {
        var self = this;
        string capFolder = targetFolder == null ? "" : targetFolder;
        bool hasScene = this._capScene3D || this._capScene2D;

        var miFolder = this.MakeStudioMenuItem("folder_add", this.LocText("MenuCreateFolder", "Folder"), "", false, false, "Theme.TextSecondary");
        miFolder.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("create_folder", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
        createMenu.AddItem(miFolder);
        createMenu.AddItem(this.MakeStudioMenuSeparator());

        if (this._capUi) {
            var miXaml = this.MakeStudioMenuItem("xaml", this.LocText("MenuCreateXaml", "XAML View (.xaml)"), "", false, false, "Theme.BadgeXaml");
            miXaml.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_xaml", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
            createMenu.AddItem(miXaml);
        }
        if (this._capMotion) {
            var miA2 = this.MakeStudioMenuItem("autokey", this.LocText("MenuCreateAnim2D", "2D Sprite Animation (.anim2d)"), "", false, false, "Theme.BadgeMotion");
            miA2.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_anim2d", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
            createMenu.AddItem(miA2);
            var miMot = this.MakeStudioMenuItem("motion_amob", this.LocText("MenuCreateMotion", "Vector & Rig Motion (.amob)"), "", false, false, "Theme.BadgeMotion");
            miMot.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_motion", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
            createMenu.AddItem(miMot);
        }
        if (this._capScript) {
            var miScr = this.MakeStudioMenuItem("script", this.LocText("MenuCreateScript", "Script (.rs)"), "", false, false, "Theme.BadgeScript");
            miScr.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_script", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
            createMenu.AddItem(miScr);
            var miGrp = this.MakeStudioMenuItem("graph", this.BpLoc("MenuCreateGraph", "Visual Graph (.agraph)", "可视化节点图 (.agraph)"), "", false, false, "Theme.Warning");
            miGrp.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_graph", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
            createMenu.AddItem(miGrp);
        }
        if (this._capScene3D) {
            var miMat = this.MakeStudioMenuItem("material", this.LocText("MenuCreateMaterial", "Material (.amat)"), "", false, false, "Theme.Info");
            miMat.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_material", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
            createMenu.AddItem(miMat);
        }
        if (hasScene) {
            var miScn = this.MakeStudioMenuItem("scene", this.LocText("MenuCreateScene", "Scene (.ascene)"), "", false, false, "Theme.BadgeScene");
            miScn.Click += (object s, RoutedEventArgs e) => { self.OpenNewSceneModal(useAssetMenuFolder ? self._assetContextParentFolder : capFolder); };
            createMenu.AddItem(miScn);
            var miPref = this.MakeStudioMenuItem("prefab", this.LocText("MenuCreatePrefab", "Prefab (.aprefab)"), "", false, false, "Theme.PrefabAccent");
            miPref.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_prefab", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
            createMenu.AddItem(miPref);
            var miSeq = this.MakeStudioMenuItem("seq", this.LocText("MenuCreateSequencer", "Scene Sequencer (.aseq)"), "", false, false, "Theme.Danger");
            miSeq.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_sequencer", self.EncodePayloadPair("assetPath", useAssetMenuFolder ? self._assetContextParentFolder : capFolder)); };
            createMenu.AddItem(miSeq);
        }
    }

    private MenuItem MakeTextureImportMenuItem(string folder) {
        var self = this;
        var item = this.MakeStudioMenuItem("add", this.BpLoc("MenuImportTexture", "Import Image / Atlas...", "导入图片 / 图集…"), "", false, false, "Theme.AccentHover");
        item.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("import_texture", self.EncodePayloadPair("assetPath", folder));
        };
        return item;
    }

    public ContextMenu BuildFolderBackgroundContextMenu(string targetFolder) {
        string capFolder = targetFolder == null ? "" : targetFolder;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        var createMenu = this.MakeStudioSubmenuItem("add", this.LocText("MenuCreate", "Create"), "Theme.AccentHover");
        this.PopulateCreateAssetSubmenu(createMenu, capFolder);
        cm.AddItem(createMenu);
        cm.AddItem(this.MakeTextureImportMenuItem(capFolder));
        cm.AddItem(this.MakeMenuAction(this.LocText("BtnRefresh", "Refresh"), "", "refresh_assets"));
        var selfBg = this;
        var miRevealBg = this.MakeStudioMenuItem("open_external", this.BpLoc("MenuShowInExplorer", "Show in Explorer", "在资源管理器中显示"), "", false, false, "Theme.TextSecondary");
        miRevealBg.Click += (object s, RoutedEventArgs e) => {
            selfBg.DispatchCommand("show_in_explorer", selfBg.EncodePayloadPair("assetPath", capFolder));
        };
        cm.AddItem(miRevealBg);
        this.AppendPluginContextMenuItems(cm, "ContentDrawer", capFolder);
        return cm;
    }

    public ContextMenu BuildFolderItemContextMenu(string folderPath) {
        string capFolder = folderPath == null ? "" : folderPath;
        if (capFolder.Length == 0) {
            return this.BuildFolderBackgroundContextMenu("");
        }
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        var miOpen = this.MakeStudioMenuItem("folder_open", this.LocText("BtnOpen", "Open"), "", false, false, "Theme.AccentHover");
        miOpen.Click += (object s, RoutedEventArgs e) => {
            self._selectedFolderCardPath = "";
            self.SelectAssetFolder(capFolder);
        };
        cm.AddItem(miOpen);

        bool isFav = this.IsFavoriteAssetFolder(capFolder);
        var miFav = this.MakeStudioMenuItem(
            "particle",
            isFav
                ? this.BpLoc("MenuRemoveFavoriteFolderClean", "Remove from Favorites", "取消收藏文件夹")
                : this.BpLoc("MenuAddFavoriteFolderClean", "Add to Favorites", "收藏此文件夹"),
            "",
            false,
            false,
            "Theme.Warning");
        miFav.Click += (object s, RoutedEventArgs e) => {
            self.ToggleFavoriteAssetFolder(capFolder);
        };
        cm.AddItem(miFav);

        var miRevealF = this.MakeStudioMenuItem("open_external", this.BpLoc("MenuShowInExplorer", "Show in Explorer", "在资源管理器中显示"), "", false, false, "Theme.TextSecondary");
        miRevealF.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("show_in_explorer", self.EncodePayloadPair("assetPath", capFolder));
        };
        cm.AddItem(miRevealF);

        var createMenu = this.MakeStudioSubmenuItem("add", this.LocText("MenuCreate", "Create"), "Theme.AccentHover");
        this.PopulateCreateAssetSubmenu(createMenu, capFolder);
        cm.AddItem(createMenu);
        cm.AddItem(this.MakeTextureImportMenuItem(capFolder));
        cm.AddItem(this.MakeMenuAction(this.LocText("BtnRefresh", "Refresh"), "", "refresh_assets"));
        cm.AddItem(this.MakeStudioMenuSeparator());

        var miRename = this.MakeStudioMenuItem("pen", this.LocText("MenuRename", "Rename"), "F2", false, false, "Theme.TextSecondary");
        miRename.Click += (object s, RoutedEventArgs e) => { self.BeginAssetRename(capFolder); };
        cm.AddItem(miRename);

        var miCopy = this.MakeStudioMenuItem("copy", this.LocText("MenuCopyPath", "Copy Path"), "", false, false, "Theme.TextSecondary");
        miCopy.Click += (object s, RoutedEventArgs e) => {
            Host_SetClipboardText(capFolder);
            self.HostSetAssetImpactText("Copied path: " + capFolder, false);
        };
        cm.AddItem(miCopy);

        cm.AddItem(this.MakeStudioMenuSeparator());
        var miDel = this.MakeStudioMenuItem("trash", this.LocText("MenuDelete", "Delete"), "Del", false, false, "Theme.Danger");
        miDel.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("request_delete_asset", self.EncodePayloadPair("assetPath", capFolder));
        };
        cm.AddItem(miDel);
        this.AppendPluginContextMenuItems(cm, "ContentDrawer", capFolder);
        return cm;
    }

    private bool AssetHasImportInspector(string assetPath) {
        string lowPath = assetPath.ToLower();
        return lowPath.EndsWith(".png") || lowPath.EndsWith(".jpg") || lowPath.EndsWith(".jpeg") ||
                                  lowPath.EndsWith(".glb") || lowPath.EndsWith(".gltf") || lowPath.EndsWith(".amat") ||
                                  lowPath.EndsWith(".wav") || lowPath.EndsWith(".ogg") || lowPath.EndsWith(".ascene");
    }

    private ContextMenu BuildAssetTileContextMenu(bool isPrefab, bool hasImportInspector, bool isSpriteTex) {
        var self = this;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        var miOpen = this.MakeStudioMenuItem("file", this.LocText("BtnOpen", "Open"), "Enter", false, false, "Theme.AccentHover");
        miOpen.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", self._assetContextPath)); };
        cm.AddItem(miOpen);

        if (hasImportInspector) {
            var miInspect = this.MakeStudioMenuItem("sliders", this.LocText("MenuInspectAsset", "Inspect Import Settings"), "", false, false, "Theme.Info");
            miInspect.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("inspect_asset", self.EncodePayloadPair("assetPath", self._assetContextPath)); };
            cm.AddItem(miInspect);
        }
        if (isSpriteTex && this._capMotion) {
            var miToAnim2d = this.MakeStudioMenuItem("autokey", this.LocText("MenuCreateAnim2dFromSlices", "Create 2D Animation (.anim2d)"), "", false, false, "Theme.BadgeMotion");
            miToAnim2d.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("textPayload", self._assetContextPath)
                    + self.EncodePayloadPair("extra.texturePath", self._assetContextPath)
                    + self.EncodePayloadPair("extra.format", "anim2d")
                    + self.EncodePayloadPair("extra.createNew", "1")
                    + self.EncodePayloadPair("extra.addState", "1");
                self.DispatchCommand("motion_import_atlas_slices", enc);
            };
            cm.AddItem(miToAnim2d);
        }

        if (isPrefab) {
            var miSpawn = this.MakeStudioMenuItem("prefab", this.LocText("BtnSpawn", "Spawn in Scene"), "", false, false, "Theme.PrefabAccent");
            miSpawn.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("instantiate_prefab", self.EncodePayloadPair("assetPath", self._assetContextPath)); };
            cm.AddItem(miSpawn);
            var miIso = this.MakeStudioMenuItem("layers", this.LocText("BtnIsolate", "Isolate Prefab"), "", false, false, "Theme.Purple");
            miIso.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("enter_prefab_isolation", self.EncodePayloadPair("assetPath", self._assetContextPath)); };
            cm.AddItem(miIso);
        }

        var createMenu = this.MakeStudioSubmenuItem("add", this.LocText("MenuCreate", "Create"), "Theme.AccentHover");
        this.PopulateCreateAssetSubmenu(createMenu, "", true);
        cm.AddItem(createMenu);
        cm.AddItem(this.MakeStudioMenuSeparator());

        var miRename = this.MakeStudioMenuItem("pen", this.LocText("MenuRename", "Rename"), "F2", false, false, "Theme.TextSecondary");
        miRename.Click += (object s, RoutedEventArgs e) => { self.BeginAssetRename(self._assetContextPath); };
        cm.AddItem(miRename);

        var miDup = this.MakeStudioMenuItem("duplicate", this.LocText("MenuDuplicate", "Duplicate"), "Ctrl+D", false, false, "Theme.TextSecondary");
        miDup.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("duplicate_asset", self.EncodePayloadPair("assetPath", self._assetContextPath)); };
        cm.AddItem(miDup);

        var miCopy = this.MakeStudioMenuItem("copy", this.LocText("MenuCopyPath", "Copy Path"), "", false, false, "Theme.TextSecondary");
        miCopy.Click += (object s, RoutedEventArgs e) => {
            Host_SetClipboardText(self._assetContextPath);
            self.HostSetAssetImpactText("Copied path: " + self._assetContextPath, false);
        };
        cm.AddItem(miCopy);

        var miRevealA = this.MakeStudioMenuItem("open_external", this.BpLoc("MenuShowInExplorer", "Show in Explorer", "在资源管理器中显示"), "", false, false, "Theme.TextSecondary");
        miRevealA.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("show_in_explorer", self.EncodePayloadPair("assetPath", self._assetContextPath));
        };
        cm.AddItem(miRevealA);

        var miRefs = this.MakeStudioMenuItem("search_scan", this.LocText("MenuFindReferences", "Find References"), "", false, false, "Theme.TextSecondary");
        miRefs.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("inspect_asset_refs", self.EncodePayloadPair("assetPath", self._assetContextPath)); };
        cm.AddItem(miRefs);

        cm.AddItem(this.MakeStudioMenuSeparator());
        var miDel = this.MakeStudioMenuItem("trash", this.LocText("MenuDelete", "Delete"), "Del", false, false, "Theme.Danger");
        miDel.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("request_delete_asset", self.EncodePayloadPair("assetPath", self._assetContextPath)); };
        cm.AddItem(miDel);
        this.AppendPluginContextMenuItems(cm, "ContentDrawer", "", true);
        return cm;
    }

    public void UpdateTilePresetButtonColors() {
        bool isS = this._assetTileSize <= 64.0f;
        bool isM = this._assetTileSize > 64.0f && this._assetTileSize < 100.0f;
        bool isL = this._assetTileSize >= 100.0f;
        if (this._btnTileS != null) {
            this.BindThemeBackground(this._btnTileS, isS ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTileS, isS ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTileM != null) {
            this.BindThemeBackground(this._btnTileM, isM ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTileM, isM ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTileL != null) {
            this.BindThemeBackground(this._btnTileL, isL ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTileL, isL ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
    }

    public void SetAssetTileSize(float sz) {
        this._assetTileSize = Math.Clampf(sz, 48.0f, 128.0f);
        if (this.AssetTileSizeSlider != null) {
            this._suppressSliderEvents = true;
            this.AssetTileSizeSlider.Value = this._assetTileSize;
            this._suppressSliderEvents = false;
        }
        this.UpdateTilePresetButtonColors();
        this.RebuildAssetTree();
    }

    public float AssetTileSize() {
        return this._assetTileSize;
    }

    public void SelectAssetFolder(string folderRel) {
        this._currentAssetFolder = folderRel == null ? "" : folderRel;
        this._selectedFolderCardPath = "";
        if (this.AssetListPanel != null) {
            this.AssetListPanel.ContextMenu = this.BuildFolderBackgroundContextMenu(this._currentAssetFolder);
        }
        if (this._assetDetailsListPanel != null) {
            this._assetDetailsListPanel.ContextMenu = this.BuildFolderBackgroundContextMenu(this._currentAssetFolder);
        }
        if (this._projectGridScroll != null) {
            this._projectGridScroll.ContextMenu = this.BuildFolderBackgroundContextMenu(this._currentAssetFolder);
        }
        this.RebuildBreadcrumbs();
        this.RebuildAssetTree();
    }

    public bool NavigateAssetFolderUp() {
        if (this._currentAssetFolder == null || this._currentAssetFolder.Length == 0) {
            return false;
        }
        int slash = this._currentAssetFolder.LastIndexOf("/");
        string parentFolder = slash > 0 ? this._currentAssetFolder.Substring(0, slash) : "";
        this._selectedFolderCardPath = "";
        this.SelectAssetFolder(parentFolder);
        return true;
    }

    public string CurrentAssetFolder() {
        return this._currentAssetFolder;
    }

    public void BeginAssetRename(string relPath) {
        if (relPath == null || relPath.Length == 0) { return; }
        this._renamingAssetPath = relPath;
        this._assetRenameCommitSent = false;
        this.RebuildAssetTree();
        if (this._assetRenameBox != null) {
            this._assetRenameBox.Focus();
            this._assetRenameBox.SelectAll();
        }
    }

    public void CommitAssetRename() {
        if (this._renamingAssetPath == null || this._renamingAssetPath.Length == 0 || this._assetRenameCommitSent) { return; }
        string oldPath = this._renamingAssetPath;
        string nextName = this._assetRenameBox != null && this._assetRenameBox.Text != null
            ? this._assetRenameBox.Text.Trim()
            : "";
        this._assetRenameCommitSent = true;
        this._renamingAssetPath = "";
        this._assetRenameBox = null;
        if (nextName.Length > 0) {
            string enc = this.EncodePayloadPair("assetPath", oldPath) +
                         this.EncodePayloadPair("textPayload", nextName);
            this.DispatchCommand("rename_asset", enc);
        } else {
            this.RebuildAssetTree();
        }
        if (this.AssetFolderTree != null) { this.AssetFolderTree.Focus(); }
    }

    public void CancelAssetRename() {
        if (this._renamingAssetPath == null || this._renamingAssetPath.Length == 0) { return; }
        this._assetRenameCommitSent = true;
        this._renamingAssetPath = "";
        this._assetRenameBox = null;
        this.RebuildAssetTree();
        if (this.AssetFolderTree != null) { this.AssetFolderTree.Focus(); }
    }

    private Button MakeCategoryTabButton(string label, string catKey) {
        var self = this;
        string capturedCat = catKey;
        var btn = new Button();
        btn.SetContent(label);
        btn.FontSize = 10.5f;
        btn.Height = 21.0f;
        btn.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        bool isActive = (this._assetCategoryFilter == null || this._assetCategoryFilter.Length == 0) ? (catKey == "All") : (this._assetCategoryFilter == catKey);
        this.BindThemeBorder(btn, "Theme.BorderSubtle");
        this.BindThemeBackground(btn, isActive ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(btn, isActive ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.MarkButtonLocalChrome(btn);
        btn.Click += (object s, RoutedEventArgs e) => {
            self.HostSetAssetCategoryFilter(capturedCat);
        };
        return btn;
    }

    public bool HostHasNativeAssetCatalog() {
        return this._hasNativeAssetCatalog;
    }

    public void HostMarkNativeAssetCatalog() {
        this._hasNativeAssetCatalog = true;
        this.AssetCatalogPublishCount += 1;
    }

    public void HostClearAssetFolders() {
        this._hasNativeAssetCatalog = false;
        this._assetFolders = new string[0];
    }

    public void HostAddAssetFolder(string relFolder) {
        if (relFolder == null || relFolder.Length == 0) { return; }
        this._hasNativeAssetCatalog = false;
        this._assetFolders.Push(relFolder);
    }

    public void HostCommitAssetFolders() {
        this.RebuildBreadcrumbs();
        this.RebuildAssetTree();
    }

    public void HostClearAssets() {
        this._hasNativeAssetCatalog = false;
        this._assetsBatchInProgress = true;
        this._assetPaths = new string[0];
        this._assetKinds = new string[0];
        this._assetIsPrefab = new bool[0];
        this._assetVcsBadges = new string[0];
        this._assetGuids = new string[0];
        this._assetThumbUris = new string[0];
        this._assetSubLabelsMap = new Dictionary<string, string>();
        this._assetSubKindsMap = new Dictionary<string, string>();
    }

    public void HostAddAsset(string relPath, string kindTag, bool isPrefab) {
        this.HostAddAssetWithVcs(relPath, kindTag, isPrefab, "");
    }

    public void HostAddAssetWithVcs(string relPath, string kindTag, bool isPrefab, string vcsBadge) {
        this.HostAddAssetEx(relPath, kindTag, isPrefab, vcsBadge, "", "");
    }

    public void HostAddAssetEx(string relPath, string kindTag, bool isPrefab, string vcsBadge, string guidStr, string thumbUri) {
        // Import sidecars belong to the source asset, not to the browser catalog.
        if (relPath != null && relPath.ToLower().EndsWith(".import")) { return; }
        this._hasNativeAssetCatalog = false;
        this._assetPaths.Push(relPath == null ? "" : relPath);
        this._assetKinds.Push(kindTag == null ? "Asset" : kindTag);
        this._assetIsPrefab.Push(isPrefab);
        this._assetVcsBadges.Push(vcsBadge == null ? "" : vcsBadge);
        this._assetGuids.Push(guidStr == null ? "" : guidStr);
        this._assetThumbUris.Push(thumbUri == null ? "" : thumbUri);
    }

    public void HostSetAssetSubItems(string parentRelPath, string subLabelsPipe, string subKindsPipe) {
        if (parentRelPath == null || parentRelPath.Length == 0) { return; }
        this._hasNativeAssetCatalog = false;
        if (this._assetSubLabelsMap == null) { this._assetSubLabelsMap = new Dictionary<string, string>(); }
        if (this._assetSubKindsMap == null) { this._assetSubKindsMap = new Dictionary<string, string>(); }
        string normPath = parentRelPath.Replace("\\", "/");
        this._assetSubLabelsMap[normPath] = subLabelsPipe == null ? "" : subLabelsPipe;
        this._assetSubKindsMap[normPath] = subKindsPipe == null ? "" : subKindsPipe;
        if (!this._assetsBatchInProgress) {
            this.RebuildAssetTree();
        }
    }

    public void HostCommitAssets() {
        this._assetsBatchInProgress = false;
        this.RebuildBreadcrumbs();
        this.RebuildAssetTree();
    }

    public void HostSetPrefabIsolationBanner(bool active, string prefabPath) {
        if (this._prefabIsolationBar != null) {
            this._prefabIsolationBar.Visibility = active ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._btnExitIsolation != null) {
            this._btnExitIsolation.Visibility = active ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.PrefabIsolationBanner != null) {
            this.PrefabIsolationBanner.Text = active ? ("[ISO: " + (prefabPath == null ? "" : prefabPath) + "]") : "";
            this.PrefabIsolationBanner.Visibility = active ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void HostSetAssetImpactText(string msg, bool isWarning) {
        string clean = msg == null ? "" : msg;
        if (this.AssetImpactBanner != null) {
            this.AssetImpactBanner.Text = clean;
            this.BindThemeForeground(this.AssetImpactBanner, isWarning ? "Theme.Warning" : "Theme.AccentHover");
        }
        if (clean.Length > 0 && clean != this._lastLocalizedAssetsReady && clean != "Assets Ready" && this.StatusText != null) {
            this.StatusText.Text = clean;
        }
    }

    private void ApplyCategoryButtonTheme(Button btn, bool active) {
        if (btn == null) { return; }
        this.BindThemeBackground(btn, active ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(btn, active ? "Theme.TextOnAccent" : "Theme.TextSecondary");
    }

    public void HostSetAssetCategoryFilter(string cat) {
        this._assetCategoryFilter = (cat == null || cat.Length == 0) ? "All" : cat;
        if (this._btnAssetCategoryDrop != null) {
            bool filtered = this._assetCategoryFilter != "All";
            string fgTok = filtered ? "Theme.AccentHover" : "Theme.TextSecondary";
            this.BindThemeBackground(this._btnAssetCategoryDrop, filtered ? "Theme.AccentSubtle" : "Theme.BgInput");
            this.BindThemeForeground(this._btnAssetCategoryDrop, fgTok);
            this.SetDropdownButtonLabel(this._btnAssetCategoryDrop, this._assetCategoryFilter, fgTok);
        }
        this.RebuildAssetTree();
    }

    public void HostSelectAssetPath(string assetPath) {
        string nextPath = assetPath == null ? "" : assetPath;
        this.SetAssetBrowserSelection(nextPath, nextPath.Length == 0 ? this._selectedFolderCardPath : "");
    }

    internal void SelectAssetFolderCard(string folderPath) {
        this.SetAssetBrowserSelection("", folderPath);
    }

    private void SetAssetBrowserSelection(string assetPath, string folderPath) {
        string oldAsset = this._selectedAssetPath;
        string oldFolder = this._selectedFolderCardPath;
        this._selectedAssetPath = assetPath;
        this._selectedFolderCardPath = folderPath;
        if (this._assetsBatchInProgress) { return; }
        this.UpdateAssetSelectionVisuals(this._assetSelectionVisuals, oldAsset, assetPath);
        this.UpdateAssetSelectionVisuals(this._folderSelectionVisuals, oldFolder, folderPath);
    }

    private void UpdateAssetSelectionVisuals(Dictionary<string, Action<bool>> visuals, string oldPath, string newPath) {
        if (visuals == null || oldPath == newPath) { return; }
        if (oldPath != null && oldPath.Length > 0 && visuals.ContainsKey(oldPath)) {
            var updateOld = visuals[oldPath];
            updateOld(false);
        }
        if (newPath.Length > 0 && visuals.ContainsKey(newPath)) {
            var updateNew = visuals[newPath];
            updateNew(true);
        }
    }

    internal void SetAssetCardBackground(Border card, bool grid, bool selected) {
        string idleKey = grid ? "Theme.BgSurface" : "Theme.Transparent";
        string selectedKey = grid ? "Theme.AccentSubtle" : "Theme.BgSelected";
        this.BindThemeBackground(card, selected ? selectedKey : (card.IsMouseOver ? "Theme.BgHover" : idleKey));
    }

    // Only the laid-out grid needs RGBA. Tree/List use the existing vector type icons.
    public string HostAssetThumbnailDemand(int limit) {
        if (limit <= 0 || this._projectBrowserMode != "assets" || this._projectViewMode != "grid" ||
            this._projectGridScroll == null || !this.IsElementEffectivelyVisible(this._projectGridScroll) ||
            this._assetThumbnailSlots.Length == 0) { return ""; }
        float width = this._projectGridScroll.ViewportWidth;
        float height = this._projectGridScroll.ViewportHeight;
        if (width <= 1.0f || height <= 1.0f) { return ""; }

        float left = this._projectGridScroll.ViewportX;
        float top = this._projectGridScroll.ViewportY;
        float right = left + width;
        float bottom = top + height;
        // A WrapPanel arranges these equal-sized slots top to bottom. Find the first
        // intersecting row without querying bounds on every off-screen card.
        int lo = 0;
        int hi = this._assetThumbnailSlots.Length;
        while (lo < hi) {
            int mid = lo + (hi - lo) / 2;
            Grid slot = this._assetThumbnailSlots[mid];
            if (slot.ActualHeight <= 0.0f) { return ""; } // Layout not ready.
            if (slot.ViewportY + slot.ActualHeight <= top) { lo = mid + 1; }
            else { hi = mid; }
        }

        int count = 0;
        string demand = EditorMath.IntToStr(this._assetThumbnailCardGeneration);
        for (int i = lo; i < this._assetThumbnailSlots.Length && count < limit; i += 1) {
            Grid slot = this._assetThumbnailSlots[i];
            if (slot.ViewportY >= bottom) { break; }
            if (slot.ActualHeight <= 0.0f || slot.ActualWidth <= 0.0f ||
                slot.ViewportY + slot.ActualHeight <= top ||
                slot.ViewportX >= right || slot.ViewportX + slot.ActualWidth <= left) { continue; }
            demand = demand + "|" + this._assetThumbnailGuids[i];
            count += 1;
        }
        return count > 0 ? demand : "";
    }

    public void HostSetVisibleAssetThumbnail(string guid, string uri) {
        if (guid == null || !this._assetThumbnailIndex.ContainsKey(guid)) { return; }
        Grid slot = this._assetThumbnailSlots[this._assetThumbnailIndex[guid]];
        UIElement[] children = slot.Children();
        if (children == null || children.Length == 0) { return; }
        Image existing = children.Length > 1 ? children[1] as Image : null;
        if (uri == null || uri.Length == 0) {
            if (existing != null) {
                slot.RemoveChild(existing);
                existing.DisposeSubtree();
            }
            children[0].Visibility = Visibility.Visible;
            return;
        }
        if (existing == null) {
            existing = new Image();
            existing.FlowDirection = "LeftToRight";
            existing.Width = slot.Width;
            existing.Height = slot.Height;
            existing.Stretch = Stretch.Uniform;
            existing.HorizontalAlignment = HorizontalAlignment.Center;
            existing.VerticalAlignment = VerticalAlignment.Center;
            existing.IsHitTestVisible = false;
            slot.AddChild(existing);
        }
        if (existing.Source != uri) { existing.Source = uri; }
        children[0].Visibility = Visibility.Collapsed;
    }

    public int AssetRowCount() {
        return this._visibleAssetRowCount;
    }

    public int AssetFolderCount() {
        return this._assetFolders != null ? this._assetFolders.Length : 0;
    }

    public UIElement AssetRowHeaderForPath(string relPath) {
        if (relPath == null || this._assetItemPaths == null || this._assetItemHeaders == null) { return null; }
        for (int i = 0; i < this._assetItemPaths.Length && i < this._assetItemHeaders.Length; i += 1) {
            if (this._assetItemPaths[i] == relPath) {
                return this._assetItemHeaders[i];
            }
        }
        return null;
    }

    public UIElement FirstVisibleAssetRowHeader() {
        if (this._assetItemHeaders != null && this._assetItemHeaders.Length > 0) {
            return this._assetItemHeaders[0];
        }
        return null;
    }

    public void RebuildBreadcrumbs() {
        var self = this;
        string curFolder = this._currentAssetFolder == null ? "" : this._currentAssetFolder;
        string rootLabel = this.LocText("AssetsRoot", "Assets");
        if (this.AssetBreadcrumbs != null) {
            this.AssetBreadcrumbs.Text = curFolder.Length == 0 ? rootLabel : (rootLabel + " / " + curFolder);
        }
        if (this.AssetBreadcrumbPanel == null) { return; }
        this.ClearPanelChildrenSafely(this.AssetBreadcrumbPanel);

        var rootBtn = this.MakeTinyButton(rootLabel, "Show Assets Root",
            curFolder.Length == 0 ? "Theme.AccentSubtle" : "Theme.BgInput",
            curFolder.Length == 0 ? "Theme.AccentHover" : "Theme.TextSecondary", "");
        rootBtn.Height = 19.0f;
        rootBtn.FontSize = 10.2f;
        this.MarkButtonLocalChrome(rootBtn);
        rootBtn.Click += (object s, RoutedEventArgs e) => { self.SelectAssetFolder(""); };
        this.AssetBreadcrumbPanel.AddChild(rootBtn);

        if (curFolder.Length > 0) {
            string[] segs = curFolder.Split("/");
            string acc = "";
            for (int si = 0; si < segs.Length; si += 1) {
                string seg = segs[si];
                if (seg.Length == 0) { continue; }
                acc = acc.Length == 0 ? seg : (acc + "/" + seg);
                string capAcc = acc;
                bool isLast = (si == segs.Length - 1);

                var sepTb = new TextBlock("›");
                sepTb.FontSize = 10.5f;
                sepTb.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(sepTb, "Theme.TextMuted");
                this.AssetBreadcrumbPanel.AddChild(sepTb);

                var segBtn = this.MakeTinyButton(seg, "Open Folder '" + capAcc + "'",
                    isLast ? "Theme.AccentSubtle" : "Theme.BgInput",
                    isLast ? "Theme.AccentHover" : "Theme.TextSecondary", "");
                segBtn.Height = 19.0f;
                segBtn.FontSize = 10.2f;
                this.MarkButtonLocalChrome(segBtn);
                segBtn.Click += (object s, RoutedEventArgs e) => { self.SelectAssetFolder(capAcc); };
                this.AssetBreadcrumbPanel.AddChild(segBtn);
            }
        }
    }

    internal string AssetBadgeBgForKind(string kindTag) {
        if (kindTag == "Scene" || kindTag == "Prefab") { return "Theme.BadgeScene"; }
        if (kindTag == "XAML") { return "Theme.BadgeXaml"; }
        if (kindTag == "Motion" || kindTag == "Graph") { return "Theme.BadgeMotion"; }
        if (kindTag == "Script") { return "Theme.BadgeScript"; }
        return "Theme.BgInput";
    }

    internal string SubAssetIconName(string subKind) {
        if (subKind == null) { return "layers"; }
        string low = subKind.ToLower();
        if (low.Contains("sprite") || low.Contains("slice") || low.Contains("tex")) { return "image_tex"; }
        if (low.Contains("mesh") || low.Contains("gltf") || low.Contains("submesh")) { return "mesh_3d"; }
        if (low.Contains("anim") || low.Contains("clip") || low.Contains("motion")) { return "motion_amob"; }
        if (low.Contains("mat")) { return "material"; }
        return "layers";
    }

    private string AssetIconBrushKeyForKind(string kindTag) {
        if (kindTag == "Scene") { return "Theme.AccentHover"; }
        if (kindTag == "Prefab") { return "Theme.PrefabAccent"; }
        if (kindTag == "Script") { return "Theme.Success"; }
        if (kindTag == "XAML") { return "Theme.Info"; }
        if (kindTag == "Motion") { return "Theme.Purple"; }
        if (kindTag == "Material") { return "Theme.Accent"; }
        if (kindTag == "Graph") { return "Theme.Purple"; }
        if (kindTag == "Seq") { return "Theme.Danger"; }
        if (kindTag == "Tex") { return "Theme.Warning"; }
        if (kindTag == "glTF") { return "Theme.Warning"; }
        if (kindTag == "Audio") { return "Theme.Success"; }
        return "Theme.TextSecondary";
    }

    private string VectorIconNameForAssetKind(string kindTag) {
        if (kindTag == "Scene") { return "scene"; }
        if (kindTag == "Prefab") { return "prefab"; }
        if (kindTag == "Script") { return "script"; }
        if (kindTag == "XAML") { return "xaml"; }
        if (kindTag == "Motion") { return "motion_amob"; }
        if (kindTag == "Material") { return "material"; }
        if (kindTag == "Graph") { return "graph"; }
        if (kindTag == "Seq") { return "seq"; }
        if (kindTag == "Tex" || kindTag == "Texture" || kindTag == "Image") { return "image_tex"; }
        if (kindTag == "glTF" || kindTag == "Mesh" || kindTag == "MeshGltf") { return "mesh_3d"; }
        if (kindTag == "Audio") { return "audio"; }
        if (kindTag == "Data" || kindTag == "Json" || kindTag == "JSON") { return "data_json"; }
        if (kindTag == "Font") { return "font_asset"; }
        if (kindTag == "Project" || kindTag == "AeroProj") { return "aeroproj"; }
        return "file";
    }

    private string VectorIconNameForAsset(string kindTag, string relPath) {
        string baseIcon = this.VectorIconNameForAssetKind(kindTag);
        if (baseIcon != "file") { return baseIcon; }
        string low = relPath == null ? "" : relPath.ToLower();
        if (low.EndsWith(".json")) { return "data_json"; }
        if (low.EndsWith(".ttf") || low.EndsWith(".otf") || low.EndsWith(".woff") || low.EndsWith(".woff2")) { return "font_asset"; }
        if (low.EndsWith(".aeroproj")) { return "aeroproj"; }
        if (low.EndsWith(".amob")) { return "motion_amob"; }
        if (low.EndsWith(".png") || low.EndsWith(".jpg") || low.EndsWith(".jpeg") || low.EndsWith(".tga") || low.EndsWith(".bmp")) { return "image_tex"; }
        if (low.EndsWith(".glb") || low.EndsWith(".gltf") || low.EndsWith(".obj")) { return "mesh_3d"; }
        return "file";
    }

    private Border MakeVcsStatusDot(string vcsBadge) {
        if (vcsBadge == null || vcsBadge.Length == 0) { return null; }
        string v = vcsBadge.Trim();
        string colorKey = "Theme.Warning";
        string tip = "Modified";
        if (v == "[A]" || v == "A" || v == "+") { colorKey = "Theme.Success"; tip = "Added"; }
        else if (v == "[?]" || v == "?") { colorKey = "Theme.Info"; tip = "Untracked"; }
        else if (v == "[!]" || v == "!") { colorKey = "Theme.Danger"; tip = "Conflict / Missing"; }
        var dotWrap = new Border();
        dotWrap.Width = 10.0f;
        dotWrap.Height = 10.0f;
        dotWrap.VerticalAlignment = VerticalAlignment.Center;
        dotWrap.HorizontalAlignment = HorizontalAlignment.Center;
        dotWrap.SetToolTip("VCS: " + tip);
        dotWrap.Child = this.MakeVectorIcon("vcs_dot", 7.5f, colorKey);
        return dotWrap;
    }

    public void RebuildFolderTree() {
        this.RebuildAssetTree();
    }

    public void RebuildAssetRows() {
        this.RebuildAssetTree();
    }

    private bool IsAssetFolderCollapsed(string folderPath, bool defaultCollapsed) {
        if (this._assetFolderCollapsed != null && this._assetFolderCollapsed.ContainsKey(folderPath)) {
            return this._assetFolderCollapsed[folderPath];
        }
        return defaultCollapsed;
    }

    public void RebuildAssetTree() {
        if (this.AssetFolderTree == null) { return; }
        if (this._projectBrowserMode == "assets" && this._assetRootHost != null) {
            float rw = this.CurrentProjectPaneWidth();
            if (!this._projectViewModeManual && rw > 10.0f) {
                string autoM = (rw >= 420.0f) ? "grid" : "tree";
                if (this._projectViewMode != autoM) {
                    this._projectViewMode = autoM;
                }
            }
            this.ApplyProjectViewModeVisuals();
        }
        if (this._activeAssetDynamicMenu != null && this._activeAssetDynamicMenu.IsOpen) {
            this.CloseContextMenuSubmenus(this._activeAssetDynamicMenu);
            this._activeAssetDynamicMenu.IsOpen = false;
        }
        bool hadTreeFocus = this.IsElementInside(InputDispatcher.FocusedElement(), this.AssetFolderTree);
        int oldCnt = this.AssetFolderTree.ItemCount();
        var oldItems = new UIElement[0];
        for (int oi = 0; oi < oldCnt; oi += 1) {
            DependencyObject obox = this.AssetFolderTree.GetItemBoxAt(oi);
            if (obox is UIElement) {
                oldItems.Push(obox as UIElement);
            }
        }
        this.AssetFolderTree.ClearItems();
        for (int oi = 0; oi < oldItems.Length; oi += 1) {
            if (oldItems[oi] != null) {
                oldItems[oi].DisposeSubtree();
            }
        }
        if (this.AssetListPanel != null) {
            this.ClearPanelChildrenSafely(this.AssetListPanel);
        }
        if (this._assetDetailsListPanel != null) {
            this.ClearPanelChildrenSafely(this._assetDetailsListPanel);
        }
        this._folderItemHeaders = new UIElement[0];
        this._folderItemPaths = new string[0];
        this._assetItemHeaders = new UIElement[0];
        this._assetItemPaths = new string[0];
        this._assetThumbnailCardGeneration += 1;
        this._assetThumbnailSlots = new Grid[0];
        this._assetThumbnailGuids = new string[0];
        this._assetThumbnailIndex = new Dictionary<string, int>();
        this._assetSelectionVisuals = new Dictionary<string, Action<bool>>();
        this._folderSelectionVisuals = new Dictionary<string, Action<bool>>();
        this._assetRenameBox = null;
        this._visibleAssetRowCount = 0;
        var self = this;

        string filter = this._assetFilterText == null ? "" : this._assetFilterText;
        string cat = this._assetCategoryFilter == null ? "All" : this._assetCategoryFilter;
        string curFolder = this._currentAssetFolder == null ? "" : this._currentAssetFolder;
        bool isFiltering = (filter.Length > 0 || (cat != "All" && cat.Length > 0));
        bool isListMode = (this._projectViewMode == "list");
        bool isGridMode = (this._projectViewMode == "grid");
        bool isRightViewMode = (isGridMode || isListMode);

        if (this.AssetListPanel != null) {
            this.AssetListPanel.ContextMenu = this.BuildFolderBackgroundContextMenu(curFolder);
        }
        if (this._assetDetailsListPanel != null) {
            this._assetDetailsListPanel.ContextMenu = this.BuildFolderBackgroundContextMenu(curFolder);
        }
        if (this._projectGridScroll != null) {
            this._projectGridScroll.ContextMenu = this.BuildFolderBackgroundContextMenu(curFolder);
        }

        // 1. Collect all folder paths from _assetFolders and implied file ancestors
        var folderSeen = new Dictionary<string, bool>();
        var allFolders = new string[0];
        if (this._assetFolders != null) {
            for (int i = 0; i < this._assetFolders.Length; i += 1) {
                string fp = this._assetFolders[i];
                if (fp == null || fp.Length == 0) { continue; }
                string[] fSegs = fp.Split("/");
                string acc = "";
                for (int si = 0; si < fSegs.Length; si += 1) {
                    string seg = fSegs[si];
                    if (seg.Length == 0) { continue; }
                    acc = acc.Length == 0 ? seg : (acc + "/" + seg);
                    if (!folderSeen.ContainsKey(acc)) {
                        folderSeen[acc] = true;
                        allFolders.Push(acc);
                    }
                }
            }
        }

        // 2. Filter files (including sub-asset label match) and collect matched folders
        var matchedAssetIndices = new int[0];
        var matchedFolders = new Dictionary<string, bool>();
        if (this._assetPaths != null) {
            for (int i = 0; i < this._assetPaths.Length; i += 1) {
                string p = this._assetPaths[i] == null ? "" : this._assetPaths[i];
                string k = (this._assetKinds != null && i < this._assetKinds.Length && this._assetKinds[i] != null) ? this._assetKinds[i] : "Asset";
                if (cat != "All" && k != cat) { continue; }
                if (filter.Length > 0) {
                    string subHay = (this._assetSubLabelsMap != null && this._assetSubLabelsMap.ContainsKey(p))
                        ? this._assetSubLabelsMap[p].ToLower()
                        : "";
                    if (!p.ToLower().Contains(filter) && !k.ToLower().Contains(filter) && !subHay.Contains(filter)) {
                        continue;
                    }
                }
                matchedAssetIndices.Push(i);

                int lastSlash = p.LastIndexOf("/");
                if (lastSlash > 0) {
                    string parentF = p.Substring(0, lastSlash);
                    string[] pSegs = parentF.Split("/");
                    string acc = "";
                    for (int si = 0; si < pSegs.Length; si += 1) {
                        string seg = pSegs[si];
                        if (seg.Length == 0) { continue; }
                        acc = acc.Length == 0 ? seg : (acc + "/" + seg);
                        if (!folderSeen.ContainsKey(acc)) {
                            folderSeen[acc] = true;
                            allFolders.Push(acc);
                        }
                        matchedFolders[acc] = true;
                    }
                }

                if (curFolder.Length == 0 || p.StartsWith(curFolder + "/")) {
                    this._visibleAssetRowCount += 1;
                }
            }
        }

        // 2b. Optional ★ Favorites Pinned Folders Root Node
        if (this._favoriteAssetFolders != null && this._favoriteAssetFolders.Length > 0) {
            var favRoot = new TreeViewItem();
            var favHdr = new StackPanel();
            favHdr.Orientation = Orientation.Horizontal;
            favHdr.Spacing = 5.0f;
            favHdr.Height = 22.0f;
            var favStar = new TextBlock("★");
            favStar.FontSize = 11.5f;
            favStar.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(favStar, "Theme.Warning");
            favHdr.AddChild(favStar);
            var favTitle = new TextBlock(this.BpLoc("LblFavoritesRoot", "Favorites", "收藏夹"));
            favTitle.FontSize = 11.5f;
            favTitle.FontWeight = "SemiBold";
            favTitle.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(favTitle, "Theme.Warning");
            favHdr.AddChild(favTitle);
            favRoot.SetHeader(favHdr);
            // Favorites is a synthetic group, not a project-relative path.
            string favoritesExpansionKey = "/@favorites";
            favRoot.IsExpanded = !this.IsAssetFolderCollapsed(favoritesExpansionKey, false);
            favRoot.Expanded += (object s, RoutedEventArgs e) => {
                if (e != null && self.IsSameElement(e.OriginalSource as UIElement, favRoot as UIElement) &&
                    self._assetFolderCollapsed != null) {
                    self._assetFolderCollapsed[favoritesExpansionKey] = false;
                }
            };
            favRoot.Collapsed += (object s, RoutedEventArgs e) => {
                if (e != null && self.IsSameElement(e.OriginalSource as UIElement, favRoot as UIElement) &&
                    self._assetFolderCollapsed != null) {
                    self._assetFolderCollapsed[favoritesExpansionKey] = true;
                }
            };

            int addedFavs = 0;
            for (int fi = 0; fi < this._favoriteAssetFolders.Length; fi += 1) {
                string favPath = this._favoriteAssetFolders[fi];
                if (favPath == null || favPath.Length == 0 || !folderSeen.ContainsKey(favPath)) { continue; }
                string capFav = favPath;
                int slashIdx = favPath.LastIndexOf("/");
                string favLeaf = slashIdx >= 0 ? favPath.Substring(slashIdx + 1) : favPath;
                bool isFavCur = (curFolder == favPath);
                var favNode = new TreeViewItem();
                var fnHdr = new StackPanel();
                fnHdr.Orientation = Orientation.Horizontal;
                fnHdr.Spacing = 5.0f;
                fnHdr.Height = 21.0f;
                fnHdr.AddChild(this.MakeVectorIcon("folder", 12.0f, isFavCur ? "Theme.AccentHover" : "Theme.Warning"));
                var fnLbl = new TextBlock(favLeaf);
                fnLbl.FontSize = 11.5f;
                fnLbl.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(fnLbl, isFavCur ? "Theme.AccentHover" : "Theme.TextPrimary");
                fnHdr.AddChild(fnLbl);
                favNode.SetHeader(fnHdr);
                favNode.SetToolTip(favPath);
                fnHdr.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                    self._lastInteractedPaneId = "assets";
                    self.SelectAssetFolder(capFav);
                };
                favNode.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                    if (e != null && !e.Handled) {
                        self.OpenAssetContextMenu(capFav, true, false, e.X, e.Y);
                        e.Handled = true;
                    }
                };
                favRoot.AddItem(favNode);
                addedFavs += 1;
            }
            if (addedFavs > 0) {
                this.AssetFolderTree.AddItem(favRoot);
            }
        }

        // 3. Build Root "Assets" Node
        bool rootSel = (curFolder.Length == 0 && (this._selectedAssetPath == null || this._selectedAssetPath.Length == 0));
        // Leave the synthetic Assets root open initially so its real folders are discoverable.
        // Inline rename can reveal its ancestors temporarily without changing saved expansion.
        bool renamingAsset = this._renamingAssetPath != null && this._renamingAssetPath.Length > 0;
        bool rootCollapsed = !renamingAsset && this.IsAssetFolderCollapsed("", false);
        string rootIconBrush = rootSel ? "Theme.TextOnAccent" : (curFolder.Length == 0 ? "Theme.AccentHover" : "Theme.TextSecondary");
        var rootItem = new TreeViewItem();
        var rootHdr = new StackPanel();
        rootHdr.Orientation = Orientation.Horizontal;
        rootHdr.Spacing = 5.0f;
        rootHdr.Height = 22.0f;
        var rootIconHost = new Border();
        rootIconHost.Width = 14.0f;
        rootIconHost.Height = 14.0f;
        rootIconHost.VerticalAlignment = VerticalAlignment.Center;
        rootIconHost.Child = this.MakeVectorIcon(!rootCollapsed ? "folder_open" : "folder", 13.0f, rootIconBrush);
        rootHdr.AddChild(rootIconHost);
        var rootTxt = new TextBlock(this.LocText("AssetsRoot", "Assets"));
        this._assetTreeRootText = rootTxt;
        rootTxt.FontSize = 12.0f;
        rootTxt.FontWeight = "Medium";
        this.BindThemeForeground(rootTxt, rootSel ? "Theme.TextOnAccent" : (curFolder.Length == 0 ? "Theme.TextPrimary" : "Theme.TextSecondary"));
        rootTxt.VerticalAlignment = VerticalAlignment.Center;
        rootHdr.AddChild(rootTxt);
        rootItem.SetHeader(rootHdr);
        rootItem.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            if (e != null && !e.Handled) {
                self.OpenAssetContextMenu("", true, false, e.X, e.Y);
                e.Handled = true;
            }
        };
        rootItem.IsExpanded = !rootCollapsed;
        rootItem.IsSelected = rootSel;
        Border capRootIconHost = rootIconHost;
        string capRootBrush = rootIconBrush;
        rootItem.Expanded += (object s, RoutedEventArgs e) => {
            if (e == null || !self.IsSameElement(e.OriginalSource as UIElement, rootItem as UIElement)) { return; }
            if (self._assetFolderCollapsed != null) { self._assetFolderCollapsed[""] = false; }
            UIElement oldIc = capRootIconHost.Child;
            capRootIconHost.Child = self.MakeVectorIcon("folder_open", 13.0f, capRootBrush);
            if (oldIc != null) { oldIc.DisposeSubtree(); }
        };
        rootItem.Collapsed += (object s, RoutedEventArgs e) => {
            if (e == null || !self.IsSameElement(e.OriginalSource as UIElement, rootItem as UIElement)) { return; }
            if (self._assetFolderCollapsed != null) { self._assetFolderCollapsed[""] = true; }
            UIElement oldIc = capRootIconHost.Child;
            capRootIconHost.Child = self.MakeVectorIcon("folder", 13.0f, capRootBrush);
            if (oldIc != null) { oldIc.DisposeSubtree(); }
        };
        rootHdr.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "assets";
            self.SelectAssetFolder("");
        };
        this._folderItemHeaders.Push(rootHdr);
        this._folderItemPaths.Push(".");

        // 4. Build Folder Nodes
        var folderItems = new Dictionary<string, TreeViewItem>();
        for (int i = 0; i < allFolders.Length; i += 1) {
            string folderPath = allFolders[i];
            if (isFiltering && !matchedFolders.ContainsKey(folderPath)) { continue; }
            string capFolder = folderPath;
            int lastSlash = folderPath.LastIndexOf("/");
            string baseName = lastSlash >= 0 ? folderPath.Substring(lastSlash + 1) : folderPath;

            bool isCur = (curFolder == folderPath);
            bool isFolderSel = isCur && (this._selectedAssetPath == null || this._selectedAssetPath.Length == 0);
            bool revealForRename = renamingAsset && this._renamingAssetPath.StartsWith(folderPath + "/");
            bool fCollapsed = !revealForRename && this.IsAssetFolderCollapsed(folderPath, true);
            string fIconBrush = isFolderSel ? "Theme.TextOnAccent" : (isCur ? "Theme.AccentHover" : "Theme.TextSecondary");

            var tvi = new TreeViewItem();
            var hdr = new StackPanel();
            hdr.Orientation = Orientation.Horizontal;
            hdr.Spacing = 5.0f;
            hdr.Height = 22.0f;

            var fIconHost = new Border();
            fIconHost.Width = 14.0f;
            fIconHost.Height = 14.0f;
            fIconHost.VerticalAlignment = VerticalAlignment.Center;
            fIconHost.Child = this.MakeVectorIcon(!fCollapsed ? "folder_open" : "folder", 13.0f, fIconBrush);
            hdr.AddChild(fIconHost);

            if (!isRightViewMode && this._renamingAssetPath == capFolder) {
                var fRenBox = new TextBox();
                this.StyleStudioTextBox(fRenBox);
                fRenBox.Text = baseName;
                fRenBox.Width = 140.0f;
                fRenBox.Height = 20.0f;
                fRenBox.FontSize = 11.5f;
                fRenBox.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
                fRenBox.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        self.CommitAssetRename();
                        ke.Handled = true;
                    } else if (ke.Key == KeyCode.Escape) {
                        self.CancelAssetRename();
                        ke.Handled = true;
                    }
                };
                fRenBox.LostFocus += (object s, RoutedEventArgs re) => {
                    if (self._renamingAssetPath == capFolder && !self._assetRenameCommitSent) {
                        self.CommitAssetRename();
                    }
                };
                this._assetRenameBox = fRenBox;
                hdr.AddChild(fRenBox);
            } else {
                var lbl = new TextBlock(baseName);
                lbl.FontSize = 12.0f;
                lbl.FontWeight = "Medium";
                lbl.TextTrimming = TextTrimming.CharacterEllipsis;
                this.BindThemeForeground(lbl, isFolderSel ? "Theme.TextOnAccent" : "Theme.TextPrimary");
                lbl.VerticalAlignment = VerticalAlignment.Center;
                hdr.AddChild(lbl);
            }

            tvi.SetHeader(hdr);
            tvi.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                if (e != null && !e.Handled) {
                    self.OpenAssetContextMenu(capFolder, true, false, e.X, e.Y);
                    e.Handled = true;
                }
            };
            tvi.IsExpanded = !fCollapsed;
            tvi.IsSelected = isFolderSel;
            Border capFIconHost = fIconHost;
            string capFBrush = fIconBrush;
            tvi.Expanded += (object s, RoutedEventArgs e) => {
                if (e == null || !self.IsSameElement(e.OriginalSource as UIElement, tvi as UIElement)) { return; }
                if (self._assetFolderCollapsed != null) { self._assetFolderCollapsed[capFolder] = false; }
                UIElement oldIc = capFIconHost.Child;
                capFIconHost.Child = self.MakeVectorIcon("folder_open", 13.0f, capFBrush);
                if (oldIc != null) { oldIc.DisposeSubtree(); }
            };
            tvi.Collapsed += (object s, RoutedEventArgs e) => {
                if (e == null || !self.IsSameElement(e.OriginalSource as UIElement, tvi as UIElement)) { return; }
                if (self._assetFolderCollapsed != null) { self._assetFolderCollapsed[capFolder] = true; }
                UIElement oldIc = capFIconHost.Child;
                capFIconHost.Child = self.MakeVectorIcon("folder", 13.0f, capFBrush);
                if (oldIc != null) { oldIc.DisposeSubtree(); }
            };
            hdr.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (self._renamingAssetPath == capFolder || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                    return;
                }
                self._lastInteractedPaneId = "assets";
                self.SelectAssetFolder(capFolder);
            };
            this._folderItemHeaders.Push(hdr);
            this._folderItemPaths.Push(capFolder);
            folderItems[folderPath] = tvi;
        }

        for (int i = 0; i < allFolders.Length; i += 1) {
            string folderPath = allFolders[i];
            if (!folderItems.ContainsKey(folderPath)) { continue; }
            int lastSlash = folderPath.LastIndexOf("/");
            string parentPath = lastSlash > 0 ? folderPath.Substring(0, lastSlash) : "";
            if (parentPath.Length > 0 && folderItems.ContainsKey(parentPath)) {
                folderItems[parentPath].AddItem(folderItems[folderPath]);
            } else {
                rootItem.AddItem(folderItems[folderPath]);
            }
        }

        // 5. Attach matched File TreeViewItems under folders (AssetDatabase::AllAssets is already sorted)
        for (int mi = 0; !isRightViewMode && mi < matchedAssetIndices.Length; mi += 1) {
            int i = matchedAssetIndices[mi];
            string p = this._assetPaths[i] == null ? "" : this._assetPaths[i];
            string k = (this._assetKinds != null && i < this._assetKinds.Length && this._assetKinds[i] != null) ? this._assetKinds[i] : "Asset";
            bool isPref = (this._assetIsPrefab != null && i < this._assetIsPrefab.Length) ? this._assetIsPrefab[i] : false;
            string vcs = (this._assetVcsBadges != null && i < this._assetVcsBadges.Length && this._assetVcsBadges[i] != null)
                ? this._assetVcsBadges[i] : "";

            string capturedPath = p;
            string capturedKind = k;
            int lastSlash = p.LastIndexOf("/");
            string fileName = lastSlash >= 0 ? p.Substring(lastSlash + 1) : p;
            string parentFolder = lastSlash > 0 ? p.Substring(0, lastSlash) : "";

            bool isAssetSelected = (this._selectedAssetPath != null && this._selectedAssetPath == capturedPath);
            var fileTvi = new TreeViewItem();
            var fileHdr = new StackPanel();
            fileHdr.Orientation = Orientation.Horizontal;
            fileHdr.Spacing = 5.0f;
            fileHdr.Height = 23.0f;

            string treeIconBrush = isAssetSelected ? "Theme.TextOnAccent" : (isPref ? "Theme.PrefabAccent" : "Theme.TextSecondary");
            string treeIconName = this.VectorIconNameForAsset(k, capturedPath);
            var treeIcon = this.MakeVectorIcon(treeIconName, 13.5f, treeIconBrush);
            fileHdr.AddChild(treeIcon);
            TextBlock treeLabel = null;

            if (this._renamingAssetPath == capturedPath) {
                var box = new TextBox();
                this.StyleStudioTextBox(box);
                box.Text = fileName;
                box.Width = 140.0f;
                box.Height = 20.0f;
                box.FontSize = 11.5f;
                box.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
                box.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        self.CommitAssetRename();
                        ke.Handled = true;
                    } else if (ke.Key == KeyCode.Escape) {
                        self.CancelAssetRename();
                        ke.Handled = true;
                    }
                };
                box.LostFocus += (object s, RoutedEventArgs re) => {
                    if (self._renamingAssetPath == capturedPath && !self._assetRenameCommitSent) {
                        self.CommitAssetRename();
                    }
                };
                this._assetRenameBox = box;
                fileHdr.AddChild(box);
            } else {
                var lbl = new TextBlock(fileName);
                treeLabel = lbl;
                lbl.FontSize = 12.0f;
                lbl.FontWeight = "Medium";
                lbl.TextTrimming = TextTrimming.CharacterEllipsis;
                this.BindThemeForeground(lbl, isAssetSelected ? "Theme.TextOnAccent" : (isPref ? "Theme.PrefabAccent" : "Theme.TextPrimary"));
                lbl.VerticalAlignment = VerticalAlignment.Center;
                fileHdr.AddChild(lbl);

                Border vcsDot = this.MakeVcsStatusDot(vcs);
                if (vcsDot != null) {
                    fileHdr.AddChild(vcsDot);
                }
            }

            fileTvi.SetHeader(fileHdr);
            fileTvi.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                if (e != null && !e.Handled) {
                    self.OpenAssetContextMenu(capturedPath, false, isPref, e.X, e.Y);
                    e.Handled = true;
                }
            };
            fileTvi.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
                self._lastInteractedPaneId = "assets";
                self.HostSelectAssetPath(capturedPath);
                self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", capturedPath));
                if (e != null) { e.Handled = true; }
            };
            fileTvi.IsSelected = isAssetSelected;
            Action<bool> updateSelection = (bool selected) => {
                fileTvi.IsSelected = selected;
                treeIcon.SetResourceReference(self.IsStrokedIcon(treeIconName) ? "Stroke" : "Fill",
                    selected ? "Theme.TextOnAccent" : (isPref ? "Theme.PrefabAccent" : "Theme.TextSecondary"));
                self.BindThemeForeground(treeLabel,
                    selected ? "Theme.TextOnAccent" : (isPref ? "Theme.PrefabAccent" : "Theme.TextPrimary"));
            };
            this._assetSelectionVisuals[capturedPath] = updateSelection;
            fileTvi.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (self._renamingAssetPath == capturedPath || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                    return;
                }
                self._lastInteractedPaneId = "assets";
                if (e.ClickCount >= 2) {
                    self._pendingAssetClickPath = "";
                    self.HostSelectAssetPath(capturedPath);
                    self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", capturedPath));
                    e.Handled = true;
                    return;
                }
                self._pendingAssetClickPath = capturedPath;
                self.BeginDragCandidate("asset", "assets", 0, capturedPath, capturedKind, fileName, e.X, e.Y);
            };
            fileTvi.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
                self._lastInteractedPaneId = "assets";
                self.HostSelectAssetPath(capturedPath);
            };

            // Attach expandable sub-asset child TreeViewItems (.png SpriteSlices, .glb meshes/clips)
            if (this._assetSubLabelsMap != null && this._assetSubLabelsMap.ContainsKey(capturedPath)) {
                string rawSubLabels = this._assetSubLabelsMap[capturedPath];
                string rawSubKinds = (this._assetSubKindsMap != null && this._assetSubKindsMap.ContainsKey(capturedPath))
                    ? this._assetSubKindsMap[capturedPath]
                    : "";
                if (rawSubLabels != null && rawSubLabels.Length > 0) {
                    string[] subLabels = rawSubLabels.Split("|");
                    string[] subKinds = rawSubKinds.Split("|");
                    bool anySubAdded = false;
                    bool subMatchFilter = false;
                    for (int sbi = 0; sbi < subLabels.Length; sbi += 1) {
                        string subLbl = subLabels[sbi] == null ? "" : subLabels[sbi].Trim();
                        if (subLbl.Length == 0) { continue; }
                        string subK = (sbi < subKinds.Length && subKinds[sbi] != null && subKinds[sbi].Trim().Length > 0)
                            ? subKinds[sbi].Trim()
                            : "SubAsset";
                        if (filter.Length > 0 && subLbl.ToLower().Contains(filter)) {
                            subMatchFilter = true;
                        }
                        string capSubLbl = subLbl;
                        string capSubKind = subK;
                        var subTvi = new TreeViewItem();
                        var subHdr = new StackPanel();
                        subHdr.Orientation = Orientation.Horizontal;
                        subHdr.Spacing = 4.0f;
                        subHdr.Height = 20.0f;
                        subHdr.AddChild(this.MakeVectorIcon(this.SubAssetIconName(subK), 11.0f, this.AssetIconBrushKeyForKind(k)));
                        var subTxt = new TextBlock(subLbl);
                        subTxt.FontSize = 10.6f;
                        subTxt.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeForeground(subTxt, "Theme.TextSecondary");
                        subHdr.AddChild(subTxt);

                        var subPill = new Border();
                        subPill.CornerRadius = new CornerRadius(2.5f);
                        subPill.Padding = new Thickness(3.5f, 0.5f, 3.5f, 0.5f);
                        subPill.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeBackground(subPill, "Theme.BgInput");
                        var subPillTb = new TextBlock(subK);
                        subPillTb.FontSize = 8.6f;
                        this.BindThemeForeground(subPillTb, "Theme.TextMuted");
                        subPill.Child = subPillTb;
                        subHdr.AddChild(subPill);

                        subTvi.SetHeader(subHdr);
                        subTvi.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                            self._lastInteractedPaneId = "assets";
                            self._pendingAssetClickPath = capturedPath;
                            self.BeginDragCandidate("asset", "assets", 0, capturedPath, capSubKind, capSubLbl, e.X, e.Y);
                        };
                        fileTvi.AddItem(subTvi);
                        anySubAdded = true;
                    }
                    if (anySubAdded) {
                        bool expDefault = subMatchFilter ||
                            (this._assetSubExpanded != null && this._assetSubExpanded.ContainsKey(capturedPath) && this._assetSubExpanded[capturedPath]);
                        fileTvi.IsExpanded = expDefault;
                        fileTvi.Expanded += (object s, RoutedEventArgs e) => {
                            if (self._assetSubExpanded != null) { self._assetSubExpanded[capturedPath] = true; }
                        };
                        fileTvi.Collapsed += (object s, RoutedEventArgs e) => {
                            if (self._assetSubExpanded != null) { self._assetSubExpanded[capturedPath] = false; }
                        };
                    }
                }
            }

            this._assetItemHeaders.Push(fileHdr);
            this._assetItemPaths.Push(capturedPath);

            if (parentFolder.Length > 0 && folderItems.ContainsKey(parentFolder)) {
                folderItems[parentFolder].AddItem(fileTvi);
            } else {
                rootItem.AddItem(fileTvi);
            }
        }

        // 6. Populate the active right-column view.
        if (isRightViewMode && this.AssetListPanel != null) {
            float tileSz = Math.Clampf(this._assetTileSize, 48.0f, 128.0f);
            float previewH = Math.Maxf(30.0f, tileSz - 24.0f);
            string parentDirLbl = this.LocText("LocParentDir", "..");

            // In unfiltered Grid/List Mode, show ".." parent folder (when inside a subfolder) + immediate child folders
            if (!isFiltering) {
                if (curFolder.Length > 0) {
                    bool upSel = (this._selectedFolderCardPath == "..");
                    if (isGridMode) {
                        var upCard = new Border();
                        upCard.Width = tileSz;
                        upCard.CornerRadius = new CornerRadius(5.0f);
                        upCard.BorderThickness = new Thickness(1.0f);
                        upCard.Padding = new Thickness(4.0f, 5.0f, 4.0f, 4.0f);
                        this.BindThemeBackground(upCard, upSel ? "Theme.AccentSubtle" : "Theme.BgSurface");
                        this.BindThemeBorder(upCard, upSel ? "Theme.BorderFocus" : "Theme.BorderSubtle");
                        upCard.SetToolTip(parentDirLbl);
                        upCard.AddStateInvalidatedHook(() => {
                            self.SetAssetCardBackground(upCard, true, self._selectedFolderCardPath == "..");
                        });
                        upCard.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                            self._lastInteractedPaneId = "assets";
                            if ((e != null && e.ClickCount >= 2) || self._selectedFolderCardPath == "..") {
                                self.NavigateAssetFolderUp();
                            } else {
                                self.SelectAssetFolderCard("..");
                            }
                            if (e != null) { e.Handled = true; }
                        };
                        var upStack = new StackPanel();
                        upStack.Orientation = Orientation.Vertical;
                        upStack.Spacing = 3.0f;
                        var upIconBox = new Border();
                        upIconBox.Height = previewH;
                        upIconBox.CornerRadius = new CornerRadius(3.5f);
                        this.BindThemeBackground(upIconBox, "Theme.BgCanvas");
                        var upIcon = this.MakeVectorIcon("folder_open", Math.Clampf(tileSz * 0.30f, 16.0f, 28.0f), "Theme.TextSecondary");
                        upIcon.HorizontalAlignment = HorizontalAlignment.Center;
                        upIcon.VerticalAlignment = VerticalAlignment.Center;
                        upIconBox.Child = upIcon;
                        upStack.AddChild(upIconBox);
                        var upLbl = new TextBlock("..");
                        upLbl.FontSize = 11.0f;
                        upLbl.FontWeight = "SemiBold";
                        upLbl.HorizontalAlignment = HorizontalAlignment.Center;
                        this.BindThemeForeground(upLbl, upSel ? "Theme.AccentHover" : "Theme.TextSecondary");
                        upStack.AddChild(upLbl);
                        upCard.Child = upStack;
                        Action<bool> updateSelection = (bool selected) => {
                            self.SetAssetCardBackground(upCard, true, selected);
                            self.BindThemeBorder(upCard, selected ? "Theme.BorderFocus" : "Theme.BorderSubtle");
                            self.BindThemeForeground(upLbl, selected ? "Theme.AccentHover" : "Theme.TextSecondary");
                        };
                        this._folderSelectionVisuals[".."] = updateSelection;
                        this.AssetListPanel.AddChild(upCard);
                    }

                    if (isListMode && this._assetDetailsListPanel != null) {
                        var upRow = new Border();
                        upRow.Height = 24.0f;
                        upRow.CornerRadius = new CornerRadius(3.0f);
                        upRow.Padding = new Thickness(6.0f, 0.0f, 8.0f, 0.0f);
                        this.BindThemeBackground(upRow, upSel ? "Theme.BgSelected" : "Theme.Transparent");
                        upRow.SetToolTip(parentDirLbl);
                        upRow.AddStateInvalidatedHook(() => {
                            self.SetAssetCardBackground(upRow, false, self._selectedFolderCardPath == "..");
                        });
                        upRow.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                            self._lastInteractedPaneId = "assets";
                            if ((e != null && e.ClickCount >= 2) || self._selectedFolderCardPath == "..") {
                                self.NavigateAssetFolderUp();
                            } else {
                                self.SelectAssetFolderCard("..");
                            }
                            if (e != null) { e.Handled = true; }
                        };
                        var upGrid = new Grid();
                        upGrid.SetColumnDefinitions("18,*,Auto");
                        upGrid.ColumnSpacing = 6.0f;
                        var upRowIc = this.MakeVectorIcon("folder_open", 14.0f, "Theme.TextSecondary");
                        upRowIc.VerticalAlignment = VerticalAlignment.Center;
                        UIElement.SetGridColumn(upRowIc, 0);
                        var upRowNm = new TextBlock("..");
                        upRowNm.FontSize = 12.0f;
                        upRowNm.FontWeight = "SemiBold";
                        upRowNm.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeForeground(upRowNm, upSel ? "Theme.TextOnAccent" : "Theme.TextSecondary");
                        UIElement.SetGridColumn(upRowNm, 1);
                        var upRowKind = new TextBlock(parentDirLbl);
                        upRowKind.FontSize = 10.5f;
                        upRowKind.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeForeground(upRowKind, "Theme.TextMuted");
                        UIElement.SetGridColumn(upRowKind, 2);
                        upGrid.AddChild(upRowIc);
                        upGrid.AddChild(upRowNm);
                        upGrid.AddChild(upRowKind);
                        upRow.Child = upGrid;
                        if (isListMode) {
                            Action<bool> updateSelection = (bool selected) => {
                                self.SetAssetCardBackground(upRow, false, selected);
                                self.BindThemeForeground(upRowNm, selected ? "Theme.TextOnAccent" : "Theme.TextSecondary");
                            };
                            this._folderSelectionVisuals[".."] = updateSelection;
                        }
                        this._assetDetailsListPanel.AddChild(upRow);
                    }
                }

                for (int fi = 0; fi < allFolders.Length; fi += 1) {
                    string fp = allFolders[fi];
                    int slash = fp.LastIndexOf("/");
                    string fParent = slash > 0 ? fp.Substring(0, slash) : "";
                    if (fParent != curFolder) { continue; }
                    string fBase = slash >= 0 ? fp.Substring(slash + 1) : fp;
                    string capSubFolder = fp;
                    bool fCardSel = (this._selectedFolderCardPath == capSubFolder && (this._selectedAssetPath == null || this._selectedAssetPath.Length == 0));

                    if (isGridMode) {
                        var fCard = new Border();
                        fCard.Width = tileSz;
                        fCard.CornerRadius = new CornerRadius(5.0f);
                        fCard.BorderThickness = new Thickness(1.0f);
                        fCard.Padding = new Thickness(4.0f, 5.0f, 4.0f, 4.0f);
                        this.BindThemeBackground(fCard, fCardSel ? "Theme.AccentSubtle" : "Theme.BgSurface");
                        this.BindThemeBorder(fCard, fCardSel ? "Theme.BorderFocus" : "Theme.BorderSubtle");
                        fCard.AddStateInvalidatedHook(() => {
                            self.SetAssetCardBackground(fCard, true, self._selectedFolderCardPath == capSubFolder);
                        });
                        fCard.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                            if (self._renamingAssetPath == capSubFolder || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                                return;
                            }
                            self._lastInteractedPaneId = "assets";
                            if (e != null && e.ClickCount >= 2) {
                                self._selectedFolderCardPath = "";
                                self.SelectAssetFolder(capSubFolder);
                            } else {
                                self.SelectAssetFolderCard(capSubFolder);
                            }
                            if (e != null) { e.Handled = true; }
                        };
                        fCard.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
                            self._lastInteractedPaneId = "assets";
                            if (self._selectedFolderCardPath != capSubFolder) {
                                self.SelectAssetFolderCard(capSubFolder);
                            }
                        };
                        fCard.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                            if (e != null && !e.Handled) {
                                self.OpenAssetContextMenu(capSubFolder, true, false, e.X, e.Y);
                                e.Handled = true;
                            }
                        };

                        var fStack = new StackPanel();
                        fStack.Orientation = Orientation.Vertical;
                        fStack.Spacing = 3.0f;

                        var fIconBox = new Border();
                        fIconBox.Height = previewH;
                        fIconBox.CornerRadius = new CornerRadius(3.5f);
                        this.BindThemeBackground(fIconBox, "Theme.BgCanvas");
                        var fIcon = this.MakeVectorIcon("folder", Math.Clampf(tileSz * 0.34f, 18.0f, 32.0f), "Theme.Warning");
                        fIcon.HorizontalAlignment = HorizontalAlignment.Center;
                        fIcon.VerticalAlignment = VerticalAlignment.Center;
                        fIconBox.Child = fIcon;
                        fStack.AddChild(fIconBox);

                        TextBlock folderLabel = null;
                        if (this._renamingAssetPath == capSubFolder) {
                            var gfBox = new TextBox();
                            this.StyleStudioTextBox(gfBox);
                            gfBox.Text = fBase;
                            gfBox.Height = 19.0f;
                            gfBox.FontSize = 10.5f;
                            gfBox.Padding = new Thickness(3.0f, 1.0f, 3.0f, 1.0f);
                            gfBox.KeyDown += (object s, KeyEventArgs ke) => {
                                if (ke.Key == KeyCode.Enter) { self.CommitAssetRename(); ke.Handled = true; }
                                else if (ke.Key == KeyCode.Escape) { self.CancelAssetRename(); ke.Handled = true; }
                            };
                            gfBox.LostFocus += (object s, RoutedEventArgs re) => {
                                if (self._renamingAssetPath == capSubFolder && !self._assetRenameCommitSent) { self.CommitAssetRename(); }
                            };
                            this._assetRenameBox = gfBox;
                            fStack.AddChild(gfBox);
                        } else {
                            var fLbl = new TextBlock(fBase);
                            folderLabel = fLbl;
                            fLbl.FontSize = 10.5f;
                            fLbl.FontWeight = "Medium";
                            fLbl.HorizontalAlignment = HorizontalAlignment.Center;
                            fLbl.TextTrimming = TextTrimming.CharacterEllipsis;
                            this.BindThemeForeground(fLbl, fCardSel ? "Theme.AccentHover" : "Theme.TextPrimary");
                            fStack.AddChild(fLbl);
                        }

                        fCard.Child = fStack;
                        Action<bool> updateSelection = (bool selected) => {
                            self.SetAssetCardBackground(fCard, true, selected);
                            self.BindThemeBorder(fCard, selected ? "Theme.BorderFocus" : "Theme.BorderSubtle");
                            self.BindThemeForeground(folderLabel, selected ? "Theme.AccentHover" : "Theme.TextPrimary");
                        };
                        this._folderSelectionVisuals[capSubFolder] = updateSelection;
                        this._folderItemHeaders.Push(fCard);
                        this._folderItemPaths.Push(capSubFolder);
                        this.AssetListPanel.AddChild(fCard);
                    }

                    if (isListMode && this._assetDetailsListPanel != null) {
                        var fRow = new Border();
                        fRow.Height = 24.0f;
                        fRow.CornerRadius = new CornerRadius(3.0f);
                        fRow.Padding = new Thickness(6.0f, 0.0f, 8.0f, 0.0f);
                        this.BindThemeBackground(fRow, fCardSel ? "Theme.BgSelected" : "Theme.Transparent");
                        fRow.AddStateInvalidatedHook(() => {
                            self.SetAssetCardBackground(fRow, false, self._selectedFolderCardPath == capSubFolder);
                        });
                        fRow.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                            if (self._renamingAssetPath == capSubFolder || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                                return;
                            }
                            self._lastInteractedPaneId = "assets";
                            if (e != null && e.ClickCount >= 2) {
                                self._selectedFolderCardPath = "";
                                self.SelectAssetFolder(capSubFolder);
                            } else {
                                self.SelectAssetFolderCard(capSubFolder);
                            }
                            if (e != null) { e.Handled = true; }
                        };
                        fRow.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                            if (e != null && !e.Handled) {
                                self.OpenAssetContextMenu(capSubFolder, true, false, e.X, e.Y);
                                e.Handled = true;
                            }
                        };
                        var fRowGrid = new Grid();
                        fRowGrid.SetColumnDefinitions("18,*,Auto");
                        fRowGrid.ColumnSpacing = 6.0f;
                        var fRowIc = this.MakeVectorIcon("folder", 14.0f, "Theme.TextSecondary");
                        fRowIc.VerticalAlignment = VerticalAlignment.Center;
                        UIElement.SetGridColumn(fRowIc, 0);
                        fRowGrid.AddChild(fRowIc);

                        TextBlock folderRowLabel = null;
                        if (this._renamingAssetPath == capSubFolder) {
                            var lfBox = new TextBox();
                            this.StyleStudioTextBox(lfBox);
                            lfBox.Text = fBase;
                            lfBox.Height = 20.0f;
                            lfBox.FontSize = 11.5f;
                            lfBox.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
                            lfBox.VerticalAlignment = VerticalAlignment.Center;
                            lfBox.KeyDown += (object s, KeyEventArgs ke) => {
                                if (ke.Key == KeyCode.Enter) { self.CommitAssetRename(); ke.Handled = true; }
                                else if (ke.Key == KeyCode.Escape) { self.CancelAssetRename(); ke.Handled = true; }
                            };
                            lfBox.LostFocus += (object s, RoutedEventArgs re) => {
                                if (self._renamingAssetPath == capSubFolder && !self._assetRenameCommitSent) { self.CommitAssetRename(); }
                            };
                            UIElement.SetGridColumn(lfBox, 1);
                            this._assetRenameBox = lfBox;
                            fRowGrid.AddChild(lfBox);
                        } else {
                            var fRowNm = new TextBlock(fBase);
                            folderRowLabel = fRowNm;
                            fRowNm.FontSize = 12.0f;
                            fRowNm.FontWeight = "Medium";
                            fRowNm.TextTrimming = TextTrimming.CharacterEllipsis;
                            fRowNm.VerticalAlignment = VerticalAlignment.Center;
                            this.BindThemeForeground(fRowNm, fCardSel ? "Theme.TextOnAccent" : "Theme.TextPrimary");
                            UIElement.SetGridColumn(fRowNm, 1);
                            fRowGrid.AddChild(fRowNm);
                        }

                        var fRowKind = new TextBlock(this.LocText("MenuCreateFolder", "Folder"));
                        fRowKind.FontSize = 10.5f;
                        fRowKind.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeForeground(fRowKind, "Theme.TextMuted");
                        UIElement.SetGridColumn(fRowKind, 2);
                        fRowGrid.AddChild(fRowKind);

                        fRow.Child = fRowGrid;
                        if (isListMode) {
                            Action<bool> updateSelection = (bool selected) => {
                                self.SetAssetCardBackground(fRow, false, selected);
                                self.BindThemeForeground(folderRowLabel, selected ? "Theme.TextOnAccent" : "Theme.TextPrimary");
                            };
                            this._folderSelectionVisuals[capSubFolder] = updateSelection;
                            this._folderItemHeaders.Push(fRow);
                            this._folderItemPaths.Push(capSubFolder);
                        }
                        this._assetDetailsListPanel.AddChild(fRow);
                    }
                }
            }

            // Asset thumbnail cards & Details List rows
            for (int mi = 0; mi < matchedAssetIndices.Length; mi += 1) {
                int i = matchedAssetIndices[mi];
                string p = this._assetPaths[i] == null ? "" : this._assetPaths[i];
                int lastSlash = p.LastIndexOf("/");
                string parentFolder = lastSlash > 0 ? p.Substring(0, lastSlash) : "";
                if (!isFiltering && parentFolder != curFolder) {
                    continue;
                }

                string k = (this._assetKinds != null && i < this._assetKinds.Length && this._assetKinds[i] != null) ? this._assetKinds[i] : "Asset";
                bool isPref = (this._assetIsPrefab != null && i < this._assetIsPrefab.Length) ? this._assetIsPrefab[i] : false;
                string vcs = (this._assetVcsBadges != null && i < this._assetVcsBadges.Length && this._assetVcsBadges[i] != null)
                    ? this._assetVcsBadges[i] : "";
                string thumbUri = (this._assetThumbUris != null && i < this._assetThumbUris.Length && this._assetThumbUris[i] != null)
                    ? this._assetThumbUris[i] : "";

                string capturedPath = p;
                string capturedKind = k;
                string fileName = lastSlash >= 0 ? p.Substring(lastSlash + 1) : p;
                bool isAssetSelected = (this._selectedAssetPath != null && this._selectedAssetPath == capturedPath);
                string assetVecIcon = this.VectorIconNameForAsset(k, capturedPath);

                if (isGridMode) {
                    var card = new Border();
                    card.Width = tileSz;
                    card.CornerRadius = new CornerRadius(5.0f);
                    card.BorderThickness = new Thickness(1.0f);
                    card.Padding = new Thickness(4.0f, 4.0f, 4.0f, 4.0f);
                    this.BindThemeBackground(card, isAssetSelected ? "Theme.AccentSubtle" : "Theme.BgSurface");
                    this.BindThemeBorder(card, isAssetSelected ? "Theme.BorderFocus" : "Theme.BorderSubtle");
                    card.AddStateInvalidatedHook(() => {
                        self.SetAssetCardBackground(card, true, self._selectedAssetPath == capturedPath);
                    });

                    var cardStack = new StackPanel();
                    cardStack.Orientation = Orientation.Vertical;
                    cardStack.Spacing = 3.0f;

                    var thumbFrame = new Border();
                    thumbFrame.Height = previewH;
                    thumbFrame.CornerRadius = new CornerRadius(3.5f);
                    this.BindThemeBackground(thumbFrame, "Theme.BgCanvas");

                    var thumbOverlayGrid = new Grid();
                    if (thumbUri.Length > 0) {
                        var thumbImg = new Image();
                        thumbImg.FlowDirection = "LeftToRight";
                        thumbImg.Source = thumbUri;
                        thumbImg.Width = Math.Maxf(24.0f, tileSz - 12.0f);
                        thumbImg.Height = Math.Maxf(24.0f, previewH - 4.0f);
                        thumbImg.Stretch = Stretch.Uniform;
                        thumbImg.HorizontalAlignment = HorizontalAlignment.Center;
                        thumbImg.VerticalAlignment = VerticalAlignment.Center;
                        thumbOverlayGrid.AddChild(thumbImg);
                    } else {
                        var vIcon = this.MakeVectorIcon(
                            assetVecIcon,
                            Math.Clampf(tileSz * 0.34f, 18.0f, 34.0f),
                            isPref ? "Theme.PrefabAccent" : this.AssetIconBrushKeyForKind(k));
                        vIcon.HorizontalAlignment = HorizontalAlignment.Center;
                        vIcon.VerticalAlignment = VerticalAlignment.Center;
                        string guid = (this._assetGuids != null && i < this._assetGuids.Length && this._assetGuids[i] != null)
                            ? this._assetGuids[i] : "";
                        if (guid.Length > 0 && !this._assetThumbnailIndex.ContainsKey(guid)) {
                            var previewSlot = new Grid();
                            previewSlot.Width = Math.Maxf(24.0f, tileSz - 12.0f);
                            previewSlot.Height = Math.Maxf(24.0f, previewH - 4.0f);
                            previewSlot.HorizontalAlignment = HorizontalAlignment.Center;
                            previewSlot.VerticalAlignment = VerticalAlignment.Center;
                            previewSlot.IsHitTestVisible = false;
                            previewSlot.AddChild(vIcon);
                            thumbOverlayGrid.AddChild(previewSlot);
                            this._assetThumbnailIndex[guid] = this._assetThumbnailSlots.Length;
                            this._assetThumbnailSlots.Push(previewSlot);
                            this._assetThumbnailGuids.Push(guid);
                        } else {
                            thumbOverlayGrid.AddChild(vIcon);
                        }
                    }

                    var kindPill = new Border();
                    kindPill.HorizontalAlignment = HorizontalAlignment.Right;
                    kindPill.VerticalAlignment = VerticalAlignment.Top;
                    kindPill.Margin = new Thickness(2.0f);
                    kindPill.CornerRadius = new CornerRadius(2.5f);
                    kindPill.Padding = new Thickness(3.5f, 0.5f, 3.5f, 0.5f);
                    this.BindThemeBackground(kindPill, this.AssetBadgeBgForKind(k));
                    var kindPillTb = new TextBlock(k);
                    kindPillTb.FontSize = 8.4f;
                    kindPillTb.FontWeight = "SemiBold";
                    this.BindThemeForeground(kindPillTb, isPref ? "Theme.PrefabAccent" : this.AssetIconBrushKeyForKind(k));
                    kindPill.Child = kindPillTb;
                    thumbOverlayGrid.AddChild(kindPill);

                    Border cardVcsDot = this.MakeVcsStatusDot(vcs);
                    if (cardVcsDot != null) {
                        cardVcsDot.HorizontalAlignment = HorizontalAlignment.Left;
                        cardVcsDot.VerticalAlignment = VerticalAlignment.Top;
                        cardVcsDot.Margin = new Thickness(3.0f, 3.0f, 0.0f, 0.0f);
                        thumbOverlayGrid.AddChild(cardVcsDot);
                    }

                    thumbFrame.Child = thumbOverlayGrid;
                    cardStack.AddChild(thumbFrame);

                    TextBlock cardLabel = null;
                    if (this._renamingAssetPath == capturedPath) {
                        var gBox = new TextBox();
                        this.StyleStudioTextBox(gBox);
                        gBox.Text = fileName;
                        gBox.Height = 19.0f;
                        gBox.FontSize = 10.5f;
                        gBox.Padding = new Thickness(3.0f, 1.0f, 3.0f, 1.0f);
                        gBox.KeyDown += (object s, KeyEventArgs ke) => {
                            if (ke.Key == KeyCode.Enter) {
                                self.CommitAssetRename();
                                ke.Handled = true;
                            } else if (ke.Key == KeyCode.Escape) {
                                self.CancelAssetRename();
                                ke.Handled = true;
                            }
                        };
                        gBox.LostFocus += (object s, RoutedEventArgs re) => {
                            if (self._renamingAssetPath == capturedPath && !self._assetRenameCommitSent) {
                                self.CommitAssetRename();
                            }
                        };
                        this._assetRenameBox = gBox;
                        cardStack.AddChild(gBox);
                    } else {
                        var cardLbl = new TextBlock(fileName);
                        cardLabel = cardLbl;
                        cardLbl.FontSize = 10.5f;
                        cardLbl.FontWeight = "Medium";
                        cardLbl.HorizontalAlignment = HorizontalAlignment.Center;
                        cardLbl.TextTrimming = TextTrimming.CharacterEllipsis;
                        this.BindThemeForeground(cardLbl, isAssetSelected ? "Theme.AccentHover" : (isPref ? "Theme.PrefabAccent" : "Theme.TextPrimary"));
                        cardStack.AddChild(cardLbl);
                    }

                    card.Child = cardStack;
                    card.SetToolTip(capturedPath + " (" + k + ")");
                    card.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                        if (e != null && !e.Handled) {
                            self.OpenAssetContextMenu(capturedPath, false, isPref, e.X, e.Y);
                            e.Handled = true;
                        }
                    };
                    card.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
                        self._lastInteractedPaneId = "assets";
                        self.HostSelectAssetPath(capturedPath);
                    };
                    card.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
                        self._lastInteractedPaneId = "assets";
                        self.HostSelectAssetPath(capturedPath);
                        self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", capturedPath));
                        if (e != null) { e.Handled = true; }
                    };
                    card.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                        if (self._renamingAssetPath == capturedPath || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                            return;
                        }
                        self._lastInteractedPaneId = "assets";
                        if (e.ClickCount >= 2) {
                            self._pendingAssetClickPath = "";
                            self.HostSelectAssetPath(capturedPath);
                            self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", capturedPath));
                            e.Handled = true;
                            return;
                        }
                        self._pendingAssetClickPath = capturedPath;
                        self.BeginDragCandidate("asset", "assets", 0, capturedPath, capturedKind, fileName, e.X, e.Y);
                    };

                    Action<bool> updateSelection = (bool selected) => {
                        self.SetAssetCardBackground(card, true, selected);
                        self.BindThemeBorder(card, selected ? "Theme.BorderFocus" : "Theme.BorderSubtle");
                        self.BindThemeForeground(cardLabel,
                            selected ? "Theme.AccentHover" : (isPref ? "Theme.PrefabAccent" : "Theme.TextPrimary"));
                    };
                    this._assetSelectionVisuals[capturedPath] = updateSelection;
                    this._assetItemHeaders.Push(card);
                    this._assetItemPaths.Push(capturedPath);
                    this.AssetListPanel.AddChild(card);
                }

                // Clean 24px single-line Details List row: [14px monochrome icon] [Name 12px] [Kind muted] [VCS dot]
                if (isListMode && this._assetDetailsListPanel != null) {
                    var lRow = new Border();
                    lRow.Height = 24.0f;
                    lRow.CornerRadius = new CornerRadius(3.0f);
                    lRow.Padding = new Thickness(6.0f, 0.0f, 8.0f, 0.0f);
                    this.BindThemeBackground(lRow, isAssetSelected ? "Theme.BgSelected" : "Theme.Transparent");
                    lRow.SetToolTip(capturedPath + " (" + k + ")");
                    lRow.AddStateInvalidatedHook(() => {
                        self.SetAssetCardBackground(lRow, false, self._selectedAssetPath == capturedPath);
                    });

                    var lGrid = new Grid();
                    lGrid.SetColumnDefinitions("18,*,Auto,Auto");
                    lGrid.ColumnSpacing = 6.0f;

                    string monoBrush = isPref ? "Theme.PrefabAccent" : (isAssetSelected ? "Theme.TextOnAccent" : "Theme.TextSecondary");
                    var lIc = this.MakeVectorIcon(assetVecIcon, 14.0f, monoBrush);
                    lIc.VerticalAlignment = VerticalAlignment.Center;
                    UIElement.SetGridColumn(lIc, 0);
                    lGrid.AddChild(lIc);

                    TextBlock rowLabel = null;
                    if (this._renamingAssetPath == capturedPath) {
                        var lBox = new TextBox();
                        this.StyleStudioTextBox(lBox);
                        lBox.Text = fileName;
                        lBox.Height = 20.0f;
                        lBox.FontSize = 11.5f;
                        lBox.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
                        lBox.VerticalAlignment = VerticalAlignment.Center;
                        lBox.KeyDown += (object s, KeyEventArgs ke) => {
                            if (ke.Key == KeyCode.Enter) { self.CommitAssetRename(); ke.Handled = true; }
                            else if (ke.Key == KeyCode.Escape) { self.CancelAssetRename(); ke.Handled = true; }
                        };
                        lBox.LostFocus += (object s, RoutedEventArgs re) => {
                            if (self._renamingAssetPath == capturedPath && !self._assetRenameCommitSent) { self.CommitAssetRename(); }
                        };
                        UIElement.SetGridColumn(lBox, 1);
                        this._assetRenameBox = lBox;
                        lGrid.AddChild(lBox);
                    } else {
                        var lName = new TextBlock(fileName);
                        rowLabel = lName;
                        lName.FontSize = 12.0f;
                        lName.FontWeight = "Medium";
                        lName.TextTrimming = TextTrimming.CharacterEllipsis;
                        lName.VerticalAlignment = VerticalAlignment.Center;
                        this.BindThemeForeground(lName, isAssetSelected ? "Theme.TextOnAccent" : (isPref ? "Theme.PrefabAccent" : "Theme.TextPrimary"));
                        UIElement.SetGridColumn(lName, 1);
                        lGrid.AddChild(lName);
                    }

                    var lKind = new TextBlock(k);
                    lKind.FontSize = 10.5f;
                    lKind.VerticalAlignment = VerticalAlignment.Center;
                    this.BindThemeForeground(lKind, isAssetSelected ? "Theme.TextSecondary" : "Theme.TextMuted");
                    UIElement.SetGridColumn(lKind, 2);
                    lGrid.AddChild(lKind);

                    Border listVcsDot = this.MakeVcsStatusDot(vcs);
                    if (listVcsDot != null) {
                        UIElement.SetGridColumn(listVcsDot, 3);
                        lGrid.AddChild(listVcsDot);
                    }

                    lRow.Child = lGrid;
                    lRow.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                        if (e != null && !e.Handled) {
                            self.OpenAssetContextMenu(capturedPath, false, isPref, e.X, e.Y);
                            e.Handled = true;
                        }
                    };
                    lRow.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
                        self._lastInteractedPaneId = "assets";
                        self.HostSelectAssetPath(capturedPath);
                    };
                    lRow.MouseMiddleButtonUp += (object s, MouseButtonEventArgs e) => {
                        self._lastInteractedPaneId = "assets";
                        self.HostSelectAssetPath(capturedPath);
                        self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", capturedPath));
                        if (e != null) { e.Handled = true; }
                    };
                    lRow.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                        if (self._renamingAssetPath == capturedPath || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                            return;
                        }
                        self._lastInteractedPaneId = "assets";
                        if (e.ClickCount >= 2) {
                            self._pendingAssetClickPath = "";
                            self.HostSelectAssetPath(capturedPath);
                            self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", capturedPath));
                            e.Handled = true;
                            return;
                        }
                        self._pendingAssetClickPath = capturedPath;
                        self.BeginDragCandidate("asset", "assets", 0, capturedPath, capturedKind, fileName, e.X, e.Y);
                    };

                    if (isListMode) {
                        Action<bool> updateSelection = (bool selected) => {
                            self.SetAssetCardBackground(lRow, false, selected);
                            lIc.SetResourceReference(self.IsStrokedIcon(assetVecIcon) ? "Stroke" : "Fill",
                                isPref ? "Theme.PrefabAccent" : (selected ? "Theme.TextOnAccent" : "Theme.TextSecondary"));
                            self.BindThemeForeground(rowLabel,
                                selected ? "Theme.TextOnAccent" : (isPref ? "Theme.PrefabAccent" : "Theme.TextPrimary"));
                            self.BindThemeForeground(lKind, selected ? "Theme.TextSecondary" : "Theme.TextMuted");
                        };
                        this._assetSelectionVisuals[capturedPath] = updateSelection;
                        this._assetItemHeaders.Push(lRow);
                        this._assetItemPaths.Push(capturedPath);
                    }
                    this._assetDetailsListPanel.AddChild(lRow);
                }
            }
        }

        this.AssetFolderTree.AddItem(rootItem);
        this.PolishStudioTreeView(this.AssetFolderTree, 1.0f, 14.0f, 1.0f);
        string renPath = this._renamingAssetPath == null ? "" : this._renamingAssetPath;
        if (renPath.Length == 0 && !this.IsTextInputFocused() &&
            (hadTreeFocus || (this._lastInteractedPaneId == "assets" && InputDispatcher.FocusedElement() == null))) {
            this.AssetFolderTree.Focus();
        }
    }
}
