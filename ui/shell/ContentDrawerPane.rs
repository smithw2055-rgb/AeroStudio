module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    public bool _assetShowThumbGrid = false;
    public Button _btnAssetToggleGrid;
    public Border _assetGridHostBorder;

    public void HostSetAssetGridView(bool show) {
        this._assetShowThumbGrid = show;
        if (this._btnAssetToggleGrid != null) {
            this.BindThemeBackground(this._btnAssetToggleGrid, show ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnAssetToggleGrid, show ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._assetGridHostBorder != null) {
            this._assetGridHostBorder.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    private Grid BuildContentDrawerPane() {
        var self = this;
        this._assetShowThumbGrid = false;
        var assetHost = new Grid();
        assetHost.SetRowDefinitions("32,28,Auto,24,*,22");

        // Row 0: Compact Create / Refresh / Isolation Toolbar
        var assetHeader = this.MakeStandardToolBar();
        UIElement.SetGridRow(assetHeader, 0);

        this._btnNewFolder = this.MakeCompactIconButton("folder_add", "Create New Folder", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnNewFolder.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("create_folder", self.EncodePayloadPair("assetPath", self._currentAssetFolder));
        };
        this._btnNewScript = this.MakeCompactIconButton("script_add", "Create New RealScript (.rs) Asset", "Theme.BgInput", "Theme.Success", "");
        this._btnNewScript.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("new_script", self.EncodePayloadPair("assetPath", self._currentAssetFolder));
        };
        this._btnNewScene = this.MakeCompactIconButton("scene_add", "Create New Scene (.ascene) Asset", "Theme.BgInput", "Theme.AccentHover", "");
        this._btnNewScene.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("new_scene", self.EncodePayloadPair("assetPath", self._currentAssetFolder));
        };
        this._btnNewMaterial = this.MakeCompactIconButton("material_add", "Create New Material (.amat) Asset", "Theme.BgInput", "Theme.Info", "");
        this._btnNewMaterial.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("new_material", self.EncodePayloadPair("assetPath", self._currentAssetFolder));
        };
        this._btnNewSequencer = this.MakeCompactIconButton("seq_add", "Create New Sequencer Clip (.aseq) Asset", "Theme.BgInput", "Theme.Purple", "");
        this._btnNewSequencer.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("new_sequencer", self.EncodePayloadPair("assetPath", self._currentAssetFolder));
        };
        this._btnAssetRefresh = this.MakeCompactIconButton("refresh", "Rescan Project Assets Folder", "Theme.BgInput", "Theme.TextSecondary", "refresh_assets");
        this._btnExitIsolation = this.MakeTinyButton("Exit Isolation", "Exit Prefab Isolation & Return to Active Scene", "Theme.BgInput", "Theme.TextSecondary", "exit_prefab_isolation");
        this.SetDualIconButtonContent(this._btnExitIsolation, "exit_iso", "BtnExitIsolation", "Exit Isolation", "Theme.Purple", "Theme.TextSecondary", 11.5f);
        this._btnExitIsolation.Visibility = Visibility.Collapsed;

        this.PrefabIsolationBanner = new TextBlock();
        this.PrefabIsolationBanner.Text = "";
        this.PrefabIsolationBanner.FontSize = 11.0f;
        this.BindThemeForeground(this.PrefabIsolationBanner, "Theme.Warning");
        this.PrefabIsolationBanner.VerticalAlignment = VerticalAlignment.Center;
        this.PrefabIsolationBanner.Visibility = Visibility.Collapsed;

        this._btnAssetToggleGrid = this.MakeCompactIconButton("tilemap", "Toggle Dual Tree + Thumbnail Card Grid View", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnAssetToggleGrid.Click += (object s, RoutedEventArgs e) => {
            self.HostSetAssetGridView(!self._assetShowThumbGrid);
        };

        assetHeader.AddItem(this._btnNewFolder);
        assetHeader.AddItem(this._btnNewScript);
        assetHeader.AddItem(this._btnNewScene);
        assetHeader.AddItem(this._btnNewMaterial);
        assetHeader.AddItem(this._btnNewSequencer);
        assetHeader.AddItem(this.MakeToolbarSeparator());
        assetHeader.AddItem(this._btnAssetToggleGrid);
        assetHeader.AddItem(this._btnAssetRefresh);
        assetHeader.AddItem(this._btnExitIsolation);
        assetHeader.AddItem(this.PrefabIsolationBanner);

        // Row 1: Full-width Search Filter
        this.AssetSearchBox = new TextBox();
        this.AssetSearchBox.PlaceholderText = this.LocText("FilterAssetsPlaceholder", "Filter assets...");
        this.AssetSearchBox.MinWidth = 0.0f;
        this.AssetSearchBox.MinHeight = 0.0f;
        this.AssetSearchBox.Height = 24.0f;
        this.AssetSearchBox.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        this.AssetSearchBox.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this.AssetSearchBox.FontSize = 11.5f;
        UIElement.SetGridRow(this.AssetSearchBox, 1);
        this.AssetSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._assetFilterText = self.AssetSearchBox.Text == null ? "" : self.AssetSearchBox.Text.Trim().ToLower();
            if (self._assetFilterText.Length > 0 && self.MainDock != null) {
                self.MainDock.ActivatePane("assets");
            }
            self.RebuildAssetTree();
        };

        // Row 2: Clean WrapPanel Category Filter Chips (no horizontal scrollbar overlap!)
        var assetCatBar = new WrapPanel();
        assetCatBar.Orientation = Orientation.Horizontal;
        assetCatBar.Spacing = 2.5f;
        assetCatBar.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        UIElement.SetGridRow(assetCatBar, 2);
        this._btnCatAll = this.MakeCategoryTabButton("All", "All");
        this._btnCatScenes = this.MakeCategoryTabButton("Scenes", "Scene");
        this._btnCatPrefabs = this.MakeCategoryTabButton("Prefabs", "Prefab");
        this._btnCatScripts = this.MakeCategoryTabButton("Scripts", "Script");
        this._btnCatXaml = this.MakeCategoryTabButton("XAML", "XAML");
        this._btnCatGraphs = this.MakeCategoryTabButton("Graphs", "Graph");
        this._btnCatMaterials = this.MakeCategoryTabButton("Materials", "Material");
        this._btnCatSeqs = this.MakeCategoryTabButton("Seqs", "Seq");
        this._btnCatTex = this.MakeCategoryTabButton("Tex", "Tex");
        this._btnCatGltf = this.MakeCategoryTabButton("glTF", "glTF");
        this._btnCatAudio = this.MakeCategoryTabButton("Audio", "Audio");
        assetCatBar.AddChild(this._btnCatAll);
        assetCatBar.AddChild(this._btnCatScenes);
        assetCatBar.AddChild(this._btnCatPrefabs);
        assetCatBar.AddChild(this._btnCatScripts);
        assetCatBar.AddChild(this._btnCatXaml);
        assetCatBar.AddChild(this._btnCatGraphs);
        assetCatBar.AddChild(this._btnCatMaterials);
        assetCatBar.AddChild(this._btnCatSeqs);
        assetCatBar.AddChild(this._btnCatTex);
        assetCatBar.AddChild(this._btnCatGltf);
        assetCatBar.AddChild(this._btnCatAudio);

        // Row 3: Breadcrumb Strip
        var breadScroll = new ScrollViewer();
        breadScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
        breadScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        UIElement.SetGridRow(breadScroll, 3);

        var breadRow = new StackPanel();
        breadRow.Orientation = Orientation.Horizontal;
        breadRow.Spacing = 4.0f;
        breadRow.Margin = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
        this.AssetBreadcrumbPanel = new StackPanel();
        this.AssetBreadcrumbPanel.Orientation = Orientation.Horizontal;
        this.AssetBreadcrumbPanel.Spacing = 3.0f;
        this.AssetBreadcrumbPanel.VerticalAlignment = VerticalAlignment.Center;
        this.AssetBreadcrumbs = new TextBlock("Assets");
        this.AssetBreadcrumbs.Visibility = Visibility.Collapsed;
        breadRow.AddChild(this.AssetBreadcrumbPanel);
        breadRow.AddChild(this.AssetBreadcrumbs);
        breadScroll.Content = breadRow;

        // Hidden compatibility fields for legacy tile-size APIs & test introspection
        this._btnTileS = this.MakeTinyButton("S", "Small Thumbnails (56px)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnTileS);
        this._btnTileS.Click += (object s, RoutedEventArgs e) => { self.SetAssetTileSize(56.0f); };
        this._btnTileM = this.MakeTinyButton("M", "Medium Thumbnails (80px)", "Theme.Accent", "Theme.TextOnAccent", "");
        this.MarkButtonLocalChrome(this._btnTileM);
        this._btnTileM.Click += (object s, RoutedEventArgs e) => { self.SetAssetTileSize(80.0f); };
        this._btnTileL = this.MakeTinyButton("L", "Large Thumbnails (112px)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnTileL);
        this._btnTileL.Click += (object s, RoutedEventArgs e) => { self.SetAssetTileSize(112.0f); };
        this.AssetTileSizeSlider = new Slider();
        this.AssetTileSizeSlider.Minimum = 48.0f;
        this.AssetTileSizeSlider.Maximum = 128.0f;
        this.AssetTileSizeSlider.Value = this._assetTileSize;
        this.AssetListPanel = new WrapPanel();
        this.AssetListPanel.Orientation = Orientation.Horizontal;
        this.AssetListPanel.Margin = new Thickness(4.0f);
        this.UpdateTilePresetButtonColors();

        // Row 4: Dual Folder Tree + Async Thumbnail Card Grid
        var treeBorder = new Border();
        this.AssetTreeBorder = treeBorder;
        this.BindThemeBackground(treeBorder, "Theme.BgPanel");
        this.BindThemeBorder(treeBorder, "Theme.Border");
        treeBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        UIElement.SetGridRow(treeBorder, 4);

        var dualGrid = new Grid();
        dualGrid.SetRowDefinitions("*,Auto");

        var treeScroll = new ScrollViewer();
        UIElement.SetGridRow(treeScroll, 0);
        this.AssetFolderTree = new TreeView();
        this.AssetFolderTree.Focusable = true;
        this.AssetFolderTree.Margin = new Thickness(3.0f);
        this.AssetFolderTree.Padding = new Thickness(2.0f, 4.0f, 2.0f, 4.0f);
        this.AssetFolderTree.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        this.AssetFolderTree.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "assets";
        };
        treeScroll.Content = this.AssetFolderTree;

        this._assetGridHostBorder = new Border();
        this.BindThemeBackground(this._assetGridHostBorder, "Theme.BgCanvas");
        this.BindThemeBorder(this._assetGridHostBorder, "Theme.BorderSubtle");
        this._assetGridHostBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        this._assetGridHostBorder.MaxHeight = 148.0f;
        this._assetGridHostBorder.Visibility = this._assetShowThumbGrid ? Visibility.Visible : Visibility.Collapsed;
        UIElement.SetGridRow(this._assetGridHostBorder, 1);
        var cardScroll = new ScrollViewer();
        cardScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        cardScroll.Content = this.AssetListPanel;
        this._assetGridHostBorder.Child = cardScroll;

        dualGrid.AddChild(treeScroll);
        dualGrid.AddChild(this._assetGridHostBorder);
        treeBorder.Child = dualGrid;

        // Row 5: Status / Impact Footer
        var impactBorder = new Border();
        this.BindThemeBackground(impactBorder, "Theme.BgPanel");
        this.BindThemeBorder(impactBorder, "Theme.Border");
        impactBorder.BorderThickness = new Thickness(0.0f, 1.0f, 0.0f, 0.0f);
        impactBorder.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        UIElement.SetGridRow(impactBorder, 5);
        this.AssetImpactBanner = new TextBlock("Assets Ready");
        this.AssetImpactBanner.FontSize = 11.0f;
        this.BindThemeForeground(this.AssetImpactBanner, "Theme.TextMuted");
        this.AssetImpactBanner.VerticalAlignment = VerticalAlignment.Center;
        impactBorder.Child = this.AssetImpactBanner;

        assetHost.AddChild(assetHeader);
        assetHost.AddChild(this.AssetSearchBox);
        assetHost.AddChild(assetCatBar);
        assetHost.AddChild(breadScroll);
        assetHost.AddChild(treeBorder);
        assetHost.AddChild(impactBorder);
        this.RebuildBreadcrumbs();
        return assetHost;
    }

    private ContextMenu BuildFolderBackgroundContextMenu() {
        return this.BuildFolderBackgroundContextMenu("");
    }

    private ContextMenu BuildFolderBackgroundContextMenu(string targetFolder) {
        var self = this;
        string capFolder = targetFolder == null ? "" : targetFolder;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        var createMenu = new MenuItem(this.LocText("MenuCreate", "Create"));
        this.AttachCleanMenuSubmenuHook(createMenu);
        var miFolder = new MenuItem(this.LocText("MenuCreateFolder", "Folder"));
        miFolder.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("create_folder", self.EncodePayloadPair("assetPath", capFolder)); };
        var miMat = new MenuItem(this.LocText("MenuCreateMaterial", "Material (.amat)"));
        miMat.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_material", self.EncodePayloadPair("assetPath", capFolder)); };
        var miScr = new MenuItem(this.LocText("MenuCreateScript", "Script (.rs)"));
        miScr.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_script", self.EncodePayloadPair("assetPath", capFolder)); };
        var miScn = new MenuItem(this.LocText("MenuCreateScene", "Scene (.ascene)"));
        miScn.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_scene", self.EncodePayloadPair("assetPath", capFolder)); };
        var miPref = new MenuItem(this.LocText("MenuCreatePrefab", "Prefab"));
        miPref.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_prefab", self.EncodePayloadPair("assetPath", capFolder)); };
        var miSeq = new MenuItem("Sequencer (.aseq)");
        miSeq.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_sequencer", self.EncodePayloadPair("assetPath", capFolder)); };
        createMenu.AddItem(miFolder);
        createMenu.AddItem(miMat);
        createMenu.AddItem(miScr);
        createMenu.AddItem(miScn);
        createMenu.AddItem(miPref);
        createMenu.AddItem(miSeq);
        cm.AddItem(createMenu);
        cm.AddItem(this.MakeMenuAction(this.LocText("BtnRefresh", "Refresh"), "", "refresh_assets"));
        this.AppendPluginContextMenuItems(cm, "ContentDrawer", capFolder);
        return cm;
    }

    private ContextMenu BuildAssetTileContextMenu(string assetPath, bool isPrefab) {
        var self = this;
        string capPath = assetPath;
        int slash = capPath.LastIndexOf("/");
        string parentFolder = slash > 0 ? capPath.Substring(0, slash) : this._currentAssetFolder;
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        var miOpen = new MenuItem(this.LocText("BtnOpen", "Open"));
        miOpen.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", capPath)); };
        cm.AddItem(miOpen);

        if (isPrefab) {
            var miSpawn = new MenuItem(this.LocText("BtnSpawn", "+Spawn"));
            miSpawn.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("instantiate_prefab", self.EncodePayloadPair("assetPath", capPath)); };
            cm.AddItem(miSpawn);
            var miIso = new MenuItem(this.LocText("BtnIsolate", "Isolate"));
            miIso.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("enter_prefab_isolation", self.EncodePayloadPair("assetPath", capPath)); };
            cm.AddItem(miIso);
        }

        var createMenu = new MenuItem(this.LocText("MenuCreate", "Create"));
        this.AttachCleanMenuSubmenuHook(createMenu);
        var miFolder = new MenuItem(this.LocText("MenuCreateFolder", "Folder"));
        miFolder.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("create_folder", self.EncodePayloadPair("assetPath", parentFolder)); };
        var miMat = new MenuItem(this.LocText("MenuCreateMaterial", "Material (.amat)"));
        miMat.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_material", self.EncodePayloadPair("assetPath", parentFolder)); };
        var miScr = new MenuItem(this.LocText("MenuCreateScript", "Script (.rs)"));
        miScr.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_script", self.EncodePayloadPair("assetPath", parentFolder)); };
        var miScn = new MenuItem(this.LocText("MenuCreateScene", "Scene (.ascene)"));
        miScn.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_scene", self.EncodePayloadPair("assetPath", parentFolder)); };
        var miPref = new MenuItem(this.LocText("MenuCreatePrefab", "Prefab"));
        miPref.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("new_prefab", self.EncodePayloadPair("assetPath", parentFolder)); };
        createMenu.AddItem(miFolder);
        createMenu.AddItem(miMat);
        createMenu.AddItem(miScr);
        createMenu.AddItem(miScn);
        createMenu.AddItem(miPref);
        cm.AddItem(createMenu);
        cm.AddItem(new Separator());

        var miRename = new MenuItem(this.LocText("MenuRename", "Rename"));
        miRename.Click += (object s, RoutedEventArgs e) => { self.BeginAssetRename(capPath); };
        cm.AddItem(miRename);

        var miDup = new MenuItem(this.LocText("MenuDuplicate", "Duplicate"));
        miDup.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("duplicate_asset", self.EncodePayloadPair("assetPath", capPath)); };
        cm.AddItem(miDup);

        var miCopy = new MenuItem(this.LocText("MenuCopyPath", "Copy Path"));
        miCopy.Click += (object s, RoutedEventArgs e) => {
            Host_SetClipboardText(capPath);
            self.HostSetAssetImpactText("Copied path: " + capPath, false);
        };
        cm.AddItem(miCopy);

        var miRefs = new MenuItem(this.LocText("MenuFindReferences", "Find References"));
        miRefs.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("inspect_asset_refs", self.EncodePayloadPair("assetPath", capPath)); };
        cm.AddItem(miRefs);

        cm.AddItem(new Separator());
        var miDel = new MenuItem(this.LocText("MenuDelete", "Delete"));
        miDel.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("request_delete_asset", self.EncodePayloadPair("assetPath", capPath)); };
        cm.AddItem(miDel);
        this.AppendPluginContextMenuItems(cm, "ContentDrawer", capPath);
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
        if (this._currentAssetFolder.Length > 0 && this._assetFolderCollapsed != null) {
            this._assetFolderCollapsed[this._currentAssetFolder] = false;
        }
        this.RebuildBreadcrumbs();
        this.RebuildAssetTree();
    }

    public string CurrentAssetFolder() {
        return this._currentAssetFolder;
    }

    public void BeginAssetRename(string relPath) {
        if (relPath == null || relPath.Length == 0) { return; }
        this._renamingAssetPath = relPath;
        this._assetRenameCommitSent = false;
        if (this._assetFolderCollapsed != null) {
            string[] segs = relPath.Split("/");
            string acc = "";
            for (int si = 0; si < segs.Length - 1; si += 1) {
                string seg = segs[si];
                if (seg.Length == 0) { continue; }
                acc = acc.Length == 0 ? seg : (acc + "/" + seg);
                this._assetFolderCollapsed[acc] = false;
            }
        }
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

    public void HostClearAssetFolders() {
        this._assetFolders = new string[0];
    }

    public void HostAddAssetFolder(string relFolder) {
        if (relFolder == null || relFolder.Length == 0) { return; }
        this._assetFolders.Push(relFolder);
    }

    public void HostCommitAssetFolders() {
        this.RebuildBreadcrumbs();
        this.RebuildAssetTree();
    }

    public void HostClearAssets() {
        this._assetPaths = new string[0];
        this._assetKinds = new string[0];
        this._assetIsPrefab = new bool[0];
        this._assetVcsBadges = new string[0];
        this._assetGuids = new string[0];
        this._assetThumbUris = new string[0];
    }

    public void HostAddAsset(string relPath, string kindTag, bool isPrefab) {
        this.HostAddAssetWithVcs(relPath, kindTag, isPrefab, "");
    }

    public void HostAddAssetWithVcs(string relPath, string kindTag, bool isPrefab, string vcsBadge) {
        this.HostAddAssetEx(relPath, kindTag, isPrefab, vcsBadge, "", "");
    }

    public void HostAddAssetEx(string relPath, string kindTag, bool isPrefab, string vcsBadge, string guidStr, string thumbUri) {
        this._assetPaths.Push(relPath == null ? "" : relPath);
        this._assetKinds.Push(kindTag == null ? "Asset" : kindTag);
        this._assetIsPrefab.Push(isPrefab);
        this._assetVcsBadges.Push(vcsBadge == null ? "" : vcsBadge);
        this._assetGuids.Push(guidStr == null ? "" : guidStr);
        this._assetThumbUris.Push(thumbUri == null ? "" : thumbUri);
    }

    public void HostCommitAssets() {
        this.RebuildBreadcrumbs();
        this.RebuildAssetTree();
    }

    public void HostSetPrefabIsolationBanner(bool active, string prefabPath) {
        if (this._btnExitIsolation != null) {
            this._btnExitIsolation.Visibility = active ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.PrefabIsolationBanner != null) {
            this.PrefabIsolationBanner.Text = active ? ("[ISO: " + (prefabPath == null ? "" : prefabPath) + "]") : "";
            this.PrefabIsolationBanner.Visibility = active ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void HostSetAssetImpactText(string msg, bool isWarning) {
        if (this.AssetImpactBanner != null) {
            this.AssetImpactBanner.Text = msg == null ? "" : msg;
            this.BindThemeForeground(this.AssetImpactBanner, isWarning ? "Theme.Warning" : "Theme.AccentHover");
        }
    }

    private void ApplyCategoryButtonTheme(Button btn, bool active) {
        if (btn == null) { return; }
        this.BindThemeBackground(btn, active ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(btn, active ? "Theme.TextOnAccent" : "Theme.TextSecondary");
    }

    public void HostSetAssetCategoryFilter(string cat) {
        this._assetCategoryFilter = (cat == null || cat.Length == 0) ? "All" : cat;
        this.ApplyCategoryButtonTheme(this._btnCatAll, this._assetCategoryFilter == "All");
        this.ApplyCategoryButtonTheme(this._btnCatScenes, this._assetCategoryFilter == "Scene");
        this.ApplyCategoryButtonTheme(this._btnCatPrefabs, this._assetCategoryFilter == "Prefab");
        this.ApplyCategoryButtonTheme(this._btnCatScripts, this._assetCategoryFilter == "Script");
        this.ApplyCategoryButtonTheme(this._btnCatXaml, this._assetCategoryFilter == "XAML");
        this.ApplyCategoryButtonTheme(this._btnCatGraphs, this._assetCategoryFilter == "Graph");
        this.ApplyCategoryButtonTheme(this._btnCatMaterials, this._assetCategoryFilter == "Material");
        this.ApplyCategoryButtonTheme(this._btnCatSeqs, this._assetCategoryFilter == "Seq");
        this.ApplyCategoryButtonTheme(this._btnCatTex, this._assetCategoryFilter == "Tex");
        this.ApplyCategoryButtonTheme(this._btnCatGltf, this._assetCategoryFilter == "glTF");
        this.ApplyCategoryButtonTheme(this._btnCatAudio, this._assetCategoryFilter == "Audio");
        this.RebuildAssetTree();
    }

    public void HostSelectAssetPath(string assetPath) {
        this._selectedAssetPath = assetPath == null ? "" : assetPath;
        this.RebuildAssetTree();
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
        if (this.AssetBreadcrumbPanel == null) { return; }
        this.AssetBreadcrumbPanel.ClearChildren();
        var self = this;

        string curFolder = this._currentAssetFolder == null ? "" : this._currentAssetFolder;
        string rootLabel = this.LocText("AssetsRoot", "Assets");
        if (this.AssetBreadcrumbs != null) {
            this.AssetBreadcrumbs.Text = curFolder.Length == 0 ? rootLabel : (rootLabel + " / " + curFolder);
        }
        var rootBtn = new Button();
        rootBtn.SetContent(rootLabel);
        rootBtn.Height = 20.0f;
        rootBtn.FontSize = 10.5f;
        rootBtn.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        rootBtn.CornerRadius = new CornerRadius(4.0f);
        rootBtn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(rootBtn, "Theme.BorderSubtle");
        this.BindThemeBackground(rootBtn, curFolder.Length == 0 ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(rootBtn, curFolder.Length == 0 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.MarkButtonLocalChrome(rootBtn);
        rootBtn.Click += (object s, RoutedEventArgs e) => { self.SelectAssetFolder(""); };
        this.AssetBreadcrumbPanel.AddChild(rootBtn);

        if (curFolder.Length > 0) {
            string[] segs = curFolder.Split("/");
            string acc = "";
            for (int i = 0; i < segs.Length; i += 1) {
                string seg = segs[i];
                if (seg.Length == 0) { continue; }
                acc = acc.Length == 0 ? seg : (acc + "/" + seg);
                string capAcc = acc;

                var sep = new TextBlock(">");
                sep.FontSize = 10.5f;
                this.BindThemeForeground(sep, "Theme.TextMuted");
                sep.VerticalAlignment = VerticalAlignment.Center;
                this.AssetBreadcrumbPanel.AddChild(sep);

                var segBtn = new Button();
                segBtn.SetContent(seg);
                segBtn.Height = 20.0f;
                segBtn.FontSize = 10.5f;
                segBtn.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
                segBtn.CornerRadius = new CornerRadius(4.0f);
                segBtn.BorderThickness = new Thickness(1.0f);
                this.BindThemeBorder(segBtn, "Theme.BorderSubtle");
                this.BindThemeBackground(segBtn, capAcc == curFolder ? "Theme.Accent" : "Theme.BgInput");
                this.BindThemeForeground(segBtn, capAcc == curFolder ? "Theme.TextOnAccent" : "Theme.TextSecondary");
                this.MarkButtonLocalChrome(segBtn);
                segBtn.Click += (object s, RoutedEventArgs e) => { self.SelectAssetFolder(capAcc); };
                this.AssetBreadcrumbPanel.AddChild(segBtn);
            }
        }
    }

    private string AssetIconBrushKeyForKind(string kindTag) {
        if (kindTag == "Scene") { return "Theme.AccentHover"; }
        if (kindTag == "Prefab") { return "Theme.Info"; }
        if (kindTag == "Script") { return "Theme.Success"; }
        if (kindTag == "XAML") { return "Theme.Info"; }
        if (kindTag == "Material") { return "Theme.Accent"; }
        if (kindTag == "Graph") { return "Theme.Purple"; }
        if (kindTag == "Seq") { return "Theme.Danger"; }
        if (kindTag == "Tex") { return "Theme.Warning"; }
        if (kindTag == "glTF") { return "Theme.Warning"; }
        if (kindTag == "Audio") { return "Theme.Success"; }
        return "Theme.TextMuted";
    }

    private string VectorIconNameForAssetKind(string kindTag) {
        if (kindTag == "Scene") { return "scene"; }
        if (kindTag == "Prefab") { return "prefab"; }
        if (kindTag == "Script") { return "script"; }
        if (kindTag == "XAML") { return "xaml"; }
        if (kindTag == "Material") { return "material"; }
        if (kindTag == "Graph") { return "graph"; }
        if (kindTag == "Seq") { return "seq"; }
        if (kindTag == "Tex") { return "sprite"; }
        if (kindTag == "glTF") { return "cube"; }
        if (kindTag == "Audio") { return "audio"; }
        return "file";
    }

    private void SortStringsLex(string[] arr) {
        if (arr == null || arr.Length <= 1) { return; }
        for (int i = 0; i < arr.Length - 1; i += 1) {
            for (int j = i + 1; j < arr.Length; j += 1) {
                if (arr[i].StartsWith(arr[j] + "/")) {
                    string tmp = arr[i];
                    arr[i] = arr[j];
                    arr[j] = tmp;
                }
            }
        }
    }

    public void RebuildFolderTree() {
        this.RebuildAssetTree();
    }

    public void RebuildAssetRows() {
        this.RebuildAssetTree();
    }

    public void RebuildAssetTree() {
        if (this.AssetFolderTree == null) { return; }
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
        this._folderItemHeaders = new UIElement[0];
        this._folderItemPaths = new string[0];
        this._assetItemHeaders = new UIElement[0];
        this._assetItemPaths = new string[0];
        this._assetRenameBox = null;
        this._visibleAssetRowCount = 0;
        var self = this;

        string filter = this._assetFilterText == null ? "" : this._assetFilterText;
        string cat = this._assetCategoryFilter == null ? "All" : this._assetCategoryFilter;
        string curFolder = this._currentAssetFolder == null ? "" : this._currentAssetFolder;
        bool isFiltering = (filter.Length > 0 || (cat != "All" && cat.Length > 0));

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

        // 2. Filter files and collect matched folders
        var matchedAssetIndices = new int[0];
        var matchedFolders = new Dictionary<string, bool>();
        if (this._assetPaths != null) {
            for (int i = 0; i < this._assetPaths.Length; i += 1) {
                string p = this._assetPaths[i] == null ? "" : this._assetPaths[i];
                string k = (this._assetKinds != null && i < this._assetKinds.Length && this._assetKinds[i] != null) ? this._assetKinds[i] : "Asset";
                if (cat != "All" && k != cat) { continue; }
                if (filter.Length > 0) {
                    if (!p.ToLower().Contains(filter) && !k.ToLower().Contains(filter)) {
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

        this.SortStringsLex(allFolders);

        // 3. Build Root "Assets" Node
        var rootItem = new TreeViewItem();
        var rootHdr = new StackPanel();
        rootHdr.Orientation = Orientation.Horizontal;
        rootHdr.Spacing = 5.0f;
        rootHdr.Height = 21.0f;
        rootHdr.AddChild(this.MakeVectorIcon("folder", 12.0f, curFolder.Length == 0 ? "Theme.AccentHover" : "Theme.TextMuted"));
        var rootTxt = new TextBlock(this.LocText("AssetsRoot", "Assets"));
        rootTxt.FontSize = 11.5f;
        rootTxt.FontWeight = curFolder.Length == 0 ? "Bold" : "Normal";
        this.BindThemeForeground(rootTxt, curFolder.Length == 0 ? "Theme.AccentHover" : "Theme.TextSecondary");
        rootTxt.VerticalAlignment = VerticalAlignment.Center;
        rootHdr.AddChild(rootTxt);
        rootItem.SetHeader(rootHdr);
        rootItem.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        bool rootCollapsed = !isFiltering && this._assetFolderCollapsed != null && this._assetFolderCollapsed.ContainsKey("") && this._assetFolderCollapsed[""];
        rootItem.IsExpanded = !rootCollapsed;
        rootItem.IsSelected = (curFolder.Length == 0 && (this._selectedAssetPath == null || this._selectedAssetPath.Length == 0));
        rootItem.Expanded += (object s, RoutedEventArgs e) => {
            if (self._assetFolderCollapsed != null) { self._assetFolderCollapsed[""] = false; }
        };
        rootItem.Collapsed += (object s, RoutedEventArgs e) => {
            if (self._assetFolderCollapsed != null) { self._assetFolderCollapsed[""] = true; }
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

            var tvi = new TreeViewItem();
            var hdr = new StackPanel();
            hdr.Orientation = Orientation.Horizontal;
            hdr.Spacing = 5.0f;
            hdr.Height = 21.0f;
            bool isCur = (curFolder == folderPath);
            hdr.AddChild(this.MakeVectorIcon("folder", 12.0f, isCur ? "Theme.AccentHover" : "Theme.Warning"));
            var lbl = new TextBlock(baseName);
            lbl.FontSize = 11.5f;
            lbl.FontWeight = isCur ? "Bold" : "Normal";
            this.BindThemeForeground(lbl, isCur ? "Theme.AccentHover" : "Theme.TextPrimary");
            lbl.VerticalAlignment = VerticalAlignment.Center;
            hdr.AddChild(lbl);
            tvi.SetHeader(hdr);
            tvi.ContextMenu = this.BuildFolderBackgroundContextMenu(capFolder);
            bool fCollapsed = !isFiltering && this._assetFolderCollapsed != null && this._assetFolderCollapsed.ContainsKey(folderPath) && this._assetFolderCollapsed[folderPath];
            tvi.IsExpanded = !fCollapsed;
            tvi.IsSelected = isCur && (this._selectedAssetPath == null || this._selectedAssetPath.Length == 0);
            tvi.Expanded += (object s, RoutedEventArgs e) => {
                if (self._assetFolderCollapsed != null) { self._assetFolderCollapsed[capFolder] = false; }
            };
            tvi.Collapsed += (object s, RoutedEventArgs e) => {
                if (self._assetFolderCollapsed != null) { self._assetFolderCollapsed[capFolder] = true; }
            };
            hdr.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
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
        for (int mi = 0; mi < matchedAssetIndices.Length; mi += 1) {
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
            fileHdr.Height = 22.0f;

            fileHdr.AddChild(this.MakeVectorIcon(
                this.VectorIconNameForAssetKind(k),
                12.5f,
                isAssetSelected ? "Theme.TextOnAccent" : this.AssetIconBrushKeyForKind(k)));

            if (this._renamingAssetPath == capturedPath) {
                var box = new TextBox();
                box.Text = fileName;
                box.Width = 140.0f;
                box.Height = 20.0f;
                box.FontSize = 11.0f;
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
                lbl.FontSize = 11.5f;
                lbl.FontWeight = isAssetSelected ? "Bold" : "Normal";
                this.BindThemeForeground(lbl, isAssetSelected ? "Theme.TextOnAccent" : "Theme.TextPrimary");
                lbl.VerticalAlignment = VerticalAlignment.Center;
                fileHdr.AddChild(lbl);

                if (vcs.Length > 0) {
                    var vcsLbl = new TextBlock(vcs);
                    vcsLbl.FontSize = 9.5f;
                    vcsLbl.FontWeight = "Bold";
                    string vcsKey = "Theme.Warning";
                    if (vcs == "[A]") { vcsKey = "Theme.Success"; }
                    else if (vcs == "[?]") { vcsKey = "Theme.AccentHover"; }
                    else if (vcs == "[!]") { vcsKey = "Theme.Danger"; }
                    this.BindThemeForeground(vcsLbl, isAssetSelected ? "Theme.TextOnAccent" : vcsKey);
                    vcsLbl.VerticalAlignment = VerticalAlignment.Center;
                    fileHdr.AddChild(vcsLbl);
                }
            }

            fileTvi.SetHeader(fileHdr);
            fileTvi.SetToolTip(capturedPath);
            fileTvi.ContextMenu = this.BuildAssetTileContextMenu(capturedPath, isPref);
            if (isAssetSelected) {
                this.BindThemeBackground(fileTvi, "Theme.BgSelected");
            }
            fileTvi.IsSelected = isAssetSelected;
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

            this._assetItemHeaders.Push(fileHdr);
            this._assetItemPaths.Push(capturedPath);

            if (parentFolder.Length > 0 && folderItems.ContainsKey(parentFolder)) {
                folderItems[parentFolder].AddItem(fileTvi);
            } else {
                rootItem.AddItem(fileTvi);
            }
        }

        this.AssetFolderTree.AddItem(rootItem);
        this.RebuildAssetThumbCards(matchedAssetIndices);
        if (this._renamingAssetPath.Length == 0 && !this.IsTextInputFocused() &&
            (hadTreeFocus || (this._lastInteractedPaneId == "assets" && InputDispatcher.FocusedElement() == null))) {
            this.AssetFolderTree.Focus();
        }
    }

    private void RebuildAssetThumbCards(int[] matchedAssetIndices) {
        if (this.AssetListPanel == null) { return; }
        this.ClearPanelChildrenSafely(this.AssetListPanel);
        if (matchedAssetIndices == null || matchedAssetIndices.Length == 0) { return; }
        var self = this;
        string curFolder = this._currentAssetFolder == null ? "" : this._currentAssetFolder;
        float tileW = Math.Clampf(this._assetTileSize, 62.0f, 116.0f);

        for (int mi = 0; mi < matchedAssetIndices.Length; mi += 1) {
            int i = matchedAssetIndices[mi];
            string p = this._assetPaths[i] == null ? "" : this._assetPaths[i];
            if (curFolder.Length > 0 && !p.StartsWith(curFolder + "/")) { continue; }
            string k = (this._assetKinds != null && i < this._assetKinds.Length && this._assetKinds[i] != null) ? this._assetKinds[i] : "Asset";
            bool isPref = (this._assetIsPrefab != null && i < this._assetIsPrefab.Length) ? this._assetIsPrefab[i] : false;
            string thumbUri = (this._assetThumbUris != null && i < this._assetThumbUris.Length && this._assetThumbUris[i] != null) ? this._assetThumbUris[i] : "";
            int lastSlash = p.LastIndexOf("/");
            string fileName = lastSlash >= 0 ? p.Substring(lastSlash + 1) : p;
            string shortLabel = fileName.Length > 13 ? (fileName.Substring(0, 11) + "..") : fileName;
            bool isSel = (this._selectedAssetPath != null && this._selectedAssetPath == p);
            string capPath = p;
            string capKind = k;

            var card = new Border();
            card.Width = tileW;
            card.Margin = new Thickness(3.0f);
            card.Padding = new Thickness(4.0f);
            card.CornerRadius = new CornerRadius(5.0f);
            card.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(card, isSel ? "Theme.BgSelected" : "Theme.BgSurface");
            this.BindThemeBorder(card, isSel ? "Theme.BorderStrong" : "Theme.Border");
            card.SetToolTip(p);
            card.ContextMenu = this.BuildAssetTileContextMenu(capPath, isPref);

            var col = new StackPanel();
            col.Orientation = Orientation.Vertical;
            col.Spacing = 3.0f;

            var previewBox = new Border();
            previewBox.Height = Math.Maxf(38.0f, tileW - 30.0f);
            previewBox.CornerRadius = new CornerRadius(4.0f);
            this.BindThemeBackground(previewBox, "Theme.BgCanvas");
            if (thumbUri.Length > 0) {
                var img = new Image();
                img.Source = thumbUri;
                img.Stretch = Stretch.Uniform;
                img.Width = previewBox.Height - 4.0f;
                img.Height = previewBox.Height - 4.0f;
                previewBox.Child = img;
            } else {
                previewBox.Child = this.MakeVectorIcon(this.VectorIconNameForAssetKind(k), 20.0f, this.AssetIconBrushKeyForKind(k));
            }
            col.AddChild(previewBox);

            var nameTb = new TextBlock(shortLabel);
            nameTb.FontSize = 10.0f;
            nameTb.HorizontalAlignment = HorizontalAlignment.Center;
            this.BindThemeForeground(nameTb, isSel ? "Theme.TextOnAccent" : "Theme.TextPrimary");
            col.AddChild(nameTb);

            var kindPill = new TextBlock(k);
            kindPill.FontSize = 9.0f;
            kindPill.FontWeight = "Bold";
            kindPill.HorizontalAlignment = HorizontalAlignment.Center;
            this.BindThemeForeground(kindPill, isSel ? "Theme.TextOnAccent" : this.AssetIconBrushKeyForKind(k));
            col.AddChild(kindPill);

            card.Child = col;
            card.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                self._lastInteractedPaneId = "assets";
                if (e.ClickCount >= 2) {
                    self.HostSelectAssetPath(capPath);
                    self.DispatchCommand("open_asset", self.EncodePayloadPair("assetPath", capPath));
                    e.Handled = true;
                    return;
                }
                self.HostSelectAssetPath(capPath);
                self.BeginDragCandidate("asset", "assets", 0, capPath, capKind, fileName, e.X, e.Y);
            };
            this.AssetListPanel.AddChild(card);
        }
    }
}
