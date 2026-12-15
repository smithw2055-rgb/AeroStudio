module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    private Grid BuildOutlinerPane() {
        var self = this;
        var outlinerHost = new Grid();
        outlinerHost.SetRowDefinitions("34,30,*");
        var outlinerHeader = this.MakeStandardToolBar();
        var headerFrame = new Grid();
        headerFrame.SetColumnDefinitions("*");
        headerFrame.HorizontalAlignment = HorizontalAlignment.Stretch;
        UIElement.SetGridRow(headerFrame, 0);
        headerFrame.AddChild(outlinerHeader);
        this._btnSceneSettings = this.MakeCompactIconButton("scene_settings",
            this.BpLoc("TipSceneSettings", "Scene Settings", "场景设置"),
            "Theme.BgInput", "Theme.AccentHover", "open_scene_settings");
        this._btnSceneSettings.Margin = new Thickness(0.0f, 0.0f, 7.0f, 0.0f);
        this._btnSceneSettings.HorizontalAlignment = HorizontalAlignment.Right;
        this._btnSceneSettings.VerticalAlignment = VerticalAlignment.Center;
        headerFrame.AddChild(this._btnSceneSettings);
        this.RefreshSceneSettingsButton();

        this._btnAddCube = this.MakeCompactIconButton("cube_add", "Create New 3D Cube Entity", "Theme.BgInput", "Theme.AccentHover", "create_cube");
        this._btnAddSprite = this.MakeCompactIconButton("sprite_add", "Create New 2D Sprite Entity", "Theme.BgInput", "Theme.Success", "create_sprite");
        this._btnDupEnt = this.MakeCompactIconButton("duplicate", "Duplicate Selected Entity (Ctrl+D)", "Theme.BgInput", "Theme.TextSecondary", "duplicate_entity");
        this._btnReparentEnt = this.MakeCompactIconButton("reparent", "Reparent Selected Entities (or Unparent to Root)", "Theme.BgInput", "Theme.TextSecondary", "reparent_to_primary");
        this._btnExtractPrefab = this.MakeCompactIconButton("prefab", "Extract Selected Subtree into a Reusable Prefab", "Theme.BgInput", "Theme.Info", "extract_prefab");
        this._btnDelEnt = this.MakeCompactIconButton("trash", "Delete Selected Entity (Delete)", "Theme.BgInput", "Theme.Danger", "delete_entity");

        this._btnOutlinerAddMenu = this.MakeIconDropdownButton("add", this.BpLoc("BtnHierAddShort", "Add", "添加"), "Create Entity / Actor / Light / UI (Shift+A)", "Theme.BgInput", "Theme.AccentHover", "Theme.TextPrimary");
        this._btnOutlinerAddMenu.Height = 22.0f;
        this._btnOutlinerAddMenu.Padding = new Thickness(7.0f, 0.0f, 6.0f, 0.0f);
        this.MarkButtonLocalChrome(this._btnOutlinerAddMenu);
        this._btnOutlinerAddMenu.Click += (object s, RoutedEventArgs e) => {
            self.OpenOutlinerQuickAddMenu();
        };

        this._btnOutlinerCollapseAll = this.MakeCompactIconButton("tree_view", "Collapse / Expand All Hierarchy Nodes", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnOutlinerCollapseAll.Click += (object s, RoutedEventArgs e) => {
            self.ToggleCollapseAllOutlinerNodes();
        };

        outlinerHeader.AddItem(this._btnOutlinerAddMenu);
        outlinerHeader.AddItem(this._btnOutlinerCollapseAll);
        outlinerHeader.AddItem(this.MakeToolbarSeparator());
        outlinerHeader.AddItem(this._btnDupEnt);
        outlinerHeader.AddItem(this._btnExtractPrefab);
        outlinerHeader.AddItem(this._btnDelEnt);

        this._btnOutlinerPieLocal = this.MakeTinyButton("Local", "Show Authored Scene Hierarchy", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnOutlinerPieLocal.Visibility = Visibility.Collapsed;
        this._btnOutlinerPieLocal.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("set_outliner_pie_mode", self.EncodePayloadPair("textPayload", "local"));
        };
        this._btnOutlinerPieRemote = this.MakeTinyButton("Remote", "Show Live PIE Engine World Hierarchy", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnOutlinerPieRemote.Visibility = Visibility.Collapsed;
        this._btnOutlinerPieRemote.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("set_outliner_pie_mode", self.EncodePayloadPair("textPayload", "remote"));
        };
        outlinerHeader.AddItem(this._btnOutlinerPieLocal);
        outlinerHeader.AddItem(this._btnOutlinerPieRemote);

        var searchRowGrid = new Grid();
        searchRowGrid.SetColumnDefinitions("*,Auto");
        searchRowGrid.ColumnSpacing = 4.0f;
        searchRowGrid.Margin = new Thickness(6.0f, 3.0f, 6.0f, 2.0f);
        UIElement.SetGridRow(searchRowGrid, 1);

        this.OutlinerSearchBox = new TextBox();
        Border outlinerSearchWrap = this.WrapStudioSearchBox(
            this.OutlinerSearchBox,
            this.LocText("FilterHierarchyPlaceholder", "Filter hierarchy... (t: c: p: s:)"));
        UIElement.SetGridColumn(outlinerSearchWrap, 0);
        this.OutlinerSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._outlinerFilterText = self.OutlinerSearchBox.Text == null ? "" : self.OutlinerSearchBox.Text.Trim().ToLower();
            self.SyncOutlinerFilterButtonVisual();
            if (self._outlinerFilterText.Length > 0 && self.MainDock != null) {
                self.MainDock.ActivatePane("hierarchy");
            }
            self.RebuildOutlinerTree();
        };

        this._btnOutlinerFilterFunnel = this.MakeTinyButton("▾", "Filter Hierarchy by Type / Component / Prefab / Script", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnOutlinerFilterFunnel.Width = 24.0f;
        this._btnOutlinerFilterFunnel.Height = 24.0f;
        this._btnOutlinerFilterFunnel.Padding = new Thickness(0.0f);
        this.SetPureIconButtonContent(this._btnOutlinerFilterFunnel, "filter", "Theme.TextMuted", 11.5f);
        this._btnOutlinerFilterFunnel.SetToolTip(this.BpLoc("TipOutlinerFilterFunnel", "Quick Hierarchy Filters (t:type, c:component, p:prefab, s:script)", "快速筛选层级（类型 t: / 组件 c: / 预制体 p: / 脚本 s:）"));
        UIElement.SetGridColumn(this._btnOutlinerFilterFunnel, 1);
        this._btnOutlinerFilterFunnel.Click += (object s, RoutedEventArgs e) => {
            self.OpenOutlinerFilterMenu();
        };

        searchRowGrid.AddChild(outlinerSearchWrap);
        searchRowGrid.AddChild(this._btnOutlinerFilterFunnel);

        this.OutlinerTree = new TreeView();
        this.OutlinerTree.Focusable = true;
        this.OutlinerTree.Margin = new Thickness(4.0f);
        this.OutlinerTree.Padding = new Thickness(2.0f, 4.0f, 2.0f, 6.0f);
        UIElement.SetGridRow(this.OutlinerTree, 2);
        this.OutlinerTree.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "hierarchy";
        };
        this.OutlinerTree.SizeChanged += (object s, SizeChangedEventArgs e) => {
            if (e != null && e.WidthChanged) {
                self.SyncOutlinerRowHeaderWidths();
            }
        };
        this.OutlinerList = new StackPanel();
        this.OutlinerList.Orientation = Orientation.Vertical;
        this.BuildOutlinerContextMenu();
        this.OutlinerTree.ContextMenu = this.OutlinerContextMenu;
        outlinerHost.AddChild(headerFrame);
        outlinerHost.AddChild(searchRowGrid);
        outlinerHost.AddChild(this.OutlinerTree);
        return outlinerHost;
    }

    internal Button _btnOutlinerAddMenu;
    internal Button _btnOutlinerCollapseAll;
    internal Button _btnSceneSettings;

    internal void RefreshSceneSettingsButton() {
        if (this._btnSceneSettings != null) {
            bool visible = this._hierarchyMode == "scene" && !this._outlinerPieToggleVisible;
            this._btnSceneSettings.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
        }
    }
    internal ContextMenu _outlinerQuickAddMenu;
    private MenuItem[] _outlinerStructuralContextActions;
    internal bool _outlinerAllCollapsedState = false;
    internal Button _btnOutlinerFilterFunnel;
    internal ContextMenu _outlinerFilterMenu;
    internal Dictionary<int, TreeViewItem> _outlinerRows;
    private bool _outlinerSelectionSnapshotReady = false;

    internal void OpenOutlinerQuickAddMenu() {
        if (this._outlinerQuickAddMenu == null) { this.BuildOutlinerQuickAddMenu(); }
        this._outlinerQuickAddMenu.IsOpen = !this._outlinerQuickAddMenu.IsOpen;
    }

    internal void BuildOutlinerQuickAddMenu() {
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateEmpty", "Create Empty"), "", "create_empty"));
        if (this._capScene3D) {
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
            cm.AddItem(this.MakeActorsAndLighting3DSubmenu());
        }
        if (this._capScene2D) {
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite_2d"));
            cm.AddItem(this.MakeMenuAction("Create Collision2D", "", "create_collision_2d"));
            cm.AddItem(this.MakeMenuAction("Create Socket2D", "", "create_socket_2d"));
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemap", "Create 2D Tilemap"), "", "create_tilemap"));
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemapLayer", "Create 2D Tilemap Layer"), "", "create_tilemap_layer"));
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight2D", "Create 2D Point Light"), "", "create_point_light_2d"));
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateParticle2D", "Create 2D Particle Emitter"), "", "create_particle_2d"));
        }
        if (this._capScene3D || this._capScene2D) {
            cm.AddItem(new Separator());
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
            cm.AddItem(this.MakeMenuAction(this.LocText("MenuCreateAudioSource", "Create Audio Source"), "", "create_audio_source"));
        }
        this._outlinerQuickAddMenu = cm;
        if (this._btnOutlinerAddMenu != null) {
            cm.PlacementTarget = this._btnOutlinerAddMenu;
        }
    }

    internal void ToggleCollapseAllOutlinerNodes() {
        if (this._outlinerIds == null) { return; }
        this._outlinerAllCollapsedState = !this._outlinerAllCollapsedState;
        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            this._outlinerCollapsed[this._outlinerIds[i]] = this._outlinerAllCollapsedState;
        }
        this.RebuildOutlinerTree();
    }

    internal void SyncOutlinerFilterButtonVisual() {
        if (this._btnOutlinerFilterFunnel == null) { return; }
        bool active = this._outlinerFilterText != null && this._outlinerFilterText.Length > 0;
        this.BindThemeBackground(this._btnOutlinerFilterFunnel, active ? "Theme.AccentSubtle" : "Theme.BgInput");
        this.BindThemeBorder(this._btnOutlinerFilterFunnel, active ? "Theme.BorderFocus" : "Theme.BorderSubtle");
        this.SetPureIconButtonContent(this._btnOutlinerFilterFunnel, "search_scan", active ? "Theme.AccentHover" : "Theme.TextSecondary", 11.5f);
    }

    internal void AddOutlinerFilterMenuItem(ContextMenu cm, string iconName, string label, string query) {
        var self = this;
        string capQ = query;
        bool isCur = (this._outlinerFilterText == query.ToLower());
        MenuItem mi = this.MakeStudioMenuItem(
            iconName,
            label,
            query,
            true,
            isCur,
            isCur ? "Theme.AccentHover" : "Theme.TextSecondary");
        mi.Click += (object s, RoutedEventArgs e) => {
            self.HostSetOutlinerFilter(capQ);
        };
        cm.AddItem(mi);
    }

    internal void OpenOutlinerFilterMenu() {
        if (this._outlinerFilterMenu != null && this._outlinerFilterMenu.IsOpen) {
            this._outlinerFilterMenu.IsOpen = false;
            return;
        }
        if (this._outlinerFilterMenu != null) {
            this._outlinerFilterMenu.IsOpen = false;
            this._outlinerFilterMenu.DisposeSubtree();
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        this.AddOutlinerFilterMenuItem(cm, "layers", this.BpLoc("OutFilterAll", "Show All Entities", "显示全部实体"), "");
        cm.AddItem(new Separator());
        this.AddOutlinerFilterMenuItem(cm, "mesh_3d", this.BpLoc("OutFilterMeshes", "3D Meshes", "3D 网格渲染器"), "t:mesh");
        this.AddOutlinerFilterMenuItem(cm, "sprite", this.BpLoc("OutFilterSprites", "2D Sprites", "2D 精灵"), "t:sprite");
        this.AddOutlinerFilterMenuItem(cm, "tilemap", this.BpLoc("OutFilterTilemaps", "2D Tilemap Grids & Layers", "2D 瓦片网格与图层"), "t:tilemap");
        this.AddOutlinerFilterMenuItem(cm, "light", this.BpLoc("OutFilterLights", "Lights (2D & 3D)", "光源（2D / 3D）"), "t:light");
        this.AddOutlinerFilterMenuItem(cm, "camera", this.BpLoc("OutFilterCameras", "Cameras", "摄像机"), "t:camera");
        this.AddOutlinerFilterMenuItem(cm, "collider", this.BpLoc("OutFilterColliders", "Colliders", "碰撞体组件"), "c:collider");
        this.AddOutlinerFilterMenuItem(cm, "ui_mount", this.BpLoc("OutFilterUi", "UI Mounts", "UI 挂载节点"), "t:ui");
        cm.AddItem(new Separator());
        this.AddOutlinerFilterMenuItem(cm, "prefab", this.BpLoc("OutFilterPrefabs", "Prefab Instances", "预制体实例"), "p:");
        this.AddOutlinerFilterMenuItem(cm, "script", this.BpLoc("OutFilterScripts", "Scripted Entities", "挂载脚本的实体"), "s:");
        this._outlinerFilterMenu = cm;
        if (this._btnOutlinerFilterFunnel != null) {
            cm.PlacementTarget = this._btnOutlinerFilterFunnel;
        }
        cm.IsOpen = true;
    }

    public void SetOutlinerSubtreeCollapsed(int rootEntityId, bool collapsed) {
        if (rootEntityId <= 0 || this._outlinerIds == null || this._outlinerParentIds == null) { return; }
        this._outlinerCollapsed[rootEntityId] = collapsed;
        var visited = new Dictionary<int, bool>();
        visited[rootEntityId] = true;
        bool added = true;
        int guard = 0;
        while (added && guard < 32) {
            added = false;
            guard += 1;
            for (int i = 0; i < this._outlinerIds.Length && i < this._outlinerParentIds.Length; i += 1) {
                int eid = this._outlinerIds[i];
                int pid = this._outlinerParentIds[i];
                if (pid != 0 && visited.ContainsKey(pid) && !visited.ContainsKey(eid)) {
                    visited[eid] = true;
                    this._outlinerCollapsed[eid] = collapsed;
                    added = true;
                }
            }
        }
    }

    public void PingOutlinerEntity(int entityId) {
        if (entityId <= 0 || this._outlinerIds == null) { return; }
        string foundName = "";
        int cur = entityId;
        int guard = 0;
        while (cur != 0 && guard < 32) {
            guard += 1;
            int pid = 0;
            for (int i = 0; i < this._outlinerIds.Length; i += 1) {
                if (this._outlinerIds[i] == cur) {
                    if (cur == entityId) { foundName = this._outlinerNames[i]; }
                    pid = this._outlinerParentIds[i];
                    break;
                }
            }
            if (pid != 0) {
                this._outlinerCollapsed[pid] = false;
            }
            cur = pid;
        }
        if (foundName.Length == 0) {
            this.HostShowViewportToast(this.BpLoc("ToastEntityMissing", "Referenced entity not found in active scene", "当前场景未找到引用的实体"));
            return;
        }
        this._pingedOutlinerEntityId = entityId;
        this.HostActivateDockPane("hierarchy");
        this.RebuildOutlinerTree();
        this.HostShowViewportToast(this.BpLoc("ToastPingEntity", "Located entity: #", "已定位实体: #") + EditorMath.IntToStr(entityId) + " (" + foundName + ")");
    }

    internal MenuItem MakeActorsAndLighting3DSubmenu() {
        MenuItem actorsSub = this.MakeStudioSubmenuItem("light", this.LocText("MenuActorsAndLighting3D", "3D Actors & Lighting"), "Theme.Warning");
        actorsSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight3D", "Create Point Light 3D"), "", "create_point_light"));
        actorsSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSpotLight3D", "Create Spot Light 3D"), "", "create_spot_light"));
        actorsSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateWorldEnv", "Create World Environment"), "", "create_world_env"));
        actorsSub.AddItem(new Separator());
        actorsSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCharacter3D", "Create 3D Character"), "", "create_character_3d"));
        actorsSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateNavAgent3D", "Create 3D NavAgent"), "", "create_nav_agent_3d"));
        actorsSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateParticle3D", "Create 3D Particle Emitter"), "", "create_particle_3d"));
        actorsSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateWorldSpaceUi", "Create World-Space 3D UI"), "", "create_world_space_ui"));
        return actorsSub;
    }

    private void BuildOutlinerContextMenu() {
        if (this._outlinerQuickAddMenu != null) {
            this._outlinerQuickAddMenu.IsOpen = false;
            this._outlinerQuickAddMenu.DisposeSubtree();
            this._outlinerQuickAddMenu = null;
        }
        this._outlinerStructuralContextActions = new MenuItem[0];
        this.OutlinerContextMenu = new ContextMenu();
        this.PrepareCleanContextMenu(this.OutlinerContextMenu, false);
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateEmpty", "Create Empty"), "", "create_empty"));
        if (this._capScene3D) {
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
            this.OutlinerContextMenu.AddItem(this.MakeActorsAndLighting3DSubmenu());
        }
        if (this._capScene2D) {
            var selfMenu = this;
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite_2d"));
            MenuItem child2dSub = this.MakeStudioSubmenuItem("sprite", "Add Child 2D Node", "Theme.Success");
            MenuItem chSpr = this.MakeMenuAction("Sprite2D", "", "");
            chSpr.Click += (object s, RoutedEventArgs e) => { selfMenu.DispatchCommand("create_sprite_2d", selfMenu.EncodePayloadPair("extra.asChild", "1")); };
            MenuItem chCol = this.MakeMenuAction("Collision2D", "", "");
            chCol.Click += (object s, RoutedEventArgs e) => { selfMenu.DispatchCommand("create_collision_2d", selfMenu.EncodePayloadPair("extra.asChild", "1")); };
            MenuItem chSock = this.MakeMenuAction("Socket2D", "", "");
            chSock.Click += (object s, RoutedEventArgs e) => { selfMenu.DispatchCommand("create_socket_2d", selfMenu.EncodePayloadPair("extra.asChild", "1")); };
            child2dSub.AddItem(chSpr);
            child2dSub.AddItem(chCol);
            child2dSub.AddItem(chSock);
            this.OutlinerContextMenu.AddItem(child2dSub);
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemap", "Create 2D Tilemap"), "", "create_tilemap"));
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemapLayer", "Create 2D Tilemap Layer"), "", "create_tilemap_layer"));
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight2D", "Create 2D Point Light"), "", "create_point_light_2d"));
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateParticle2D", "Create 2D Particle Emitter"), "", "create_particle_2d"));
        }
        if (this._capScene3D || this._capScene2D) {
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
            this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateAudioSource", "Create Audio Source"), "", "create_audio_source"));
        }
        if (this._capScene2D && !this._capScene3D) {
            MenuItem primSub = this.MakeStudioSubmenuItem("cube", this.LocText("MenuPrimitives3D", "3D Primitives"), "Theme.AccentHover");
            primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
            primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
            primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
            primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
            this.OutlinerContextMenu.AddItem(primSub);
        }
        this.OutlinerContextMenu.AddItem(new Separator());
        this.AddOutlinerStructuralAction(this.MakeMenuAction(this.LocText("BtnReparent", "Parent"), "", "reparent_to_primary"));
        this.AddOutlinerStructuralAction(this.MakeMenuAction(this.LocText("MenuUnparentToRoot", "Unparent to Root"), "", "unparent_selected"));
        MenuItem renameItem = this.MakeStudioMenuItem("pen", this.LocText("MenuRename", "Rename"), "F2", false, false, "Theme.TextSecondary");
        var self = this;
        renameItem.Click += (object s, RoutedEventArgs e) => {
            self.BeginOutlinerRenameSelected();
        };
        this.AddOutlinerStructuralAction(renameItem);
        this.AddOutlinerStructuralAction(this.MakeMenuAction(this.LocText("BtnDup", "Duplicate"), "Ctrl+D", "duplicate_entity"));
        this.AddOutlinerStructuralAction(this.MakeMenuAction(this.LocText("BtnDel", "Delete"), "Del", "delete_entity"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuFocusSelected", "Focus Selected"), "F", "focus_selected"));
        this.OutlinerContextMenu.AddItem(new Separator());
        this.AddOutlinerStructuralAction(this.MakeMenuAction(this.LocText("MenuExtractPrefab", "Extract Subtree to Prefab"), "", "extract_prefab"));
        this.AddOutlinerStructuralAction(this.MakeMenuAction(this.LocText("MenuToggleShardLock", "Toggle OFPA Shard Lock"), "", "toggle_shard_lock"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuShowSceneDiff", "Show Scene Diff Summary"), "", "show_scene_diff"));
        this.AppendPluginContextMenuItems(this.OutlinerContextMenu, "Outliner", "");
    }

    private void AddOutlinerStructuralAction(MenuItem item) {
        this._outlinerStructuralContextActions.Push(item);
        this.OutlinerContextMenu.AddItem(item);
    }

    internal void RefreshOutlinerContextActions(bool sceneRoot) {
        if (this._outlinerStructuralContextActions == null) { return; }
        for (int i = 0; i < this._outlinerStructuralContextActions.Length; i += 1) {
            this._outlinerStructuralContextActions[i].Visibility = sceneRoot ? Visibility.Collapsed : Visibility.Visible;
        }
    }

    internal bool IsEntitySelectedInOutliner(int entityId) {
        if (entityId == 0 || this._outlinerIds == null || this._outlinerSelected == null) { return false; }
        for (int i = 0; i < this._outlinerIds.Length && i < this._outlinerSelected.Length; i += 1) {
            if (this._outlinerIds[i] == entityId) {
                return this._outlinerSelected[i];
            }
        }
        return false;
    }

    internal string OutlinerNameBrush(int entityId, bool active, bool prefab, bool selected) {
        if (this._pingedOutlinerEntityId == entityId) { return "Theme.Warning"; }
        if (prefab) { return "Theme.PrefabAccent"; }
        if (!active) { return "Theme.TextMuted"; }
        return selected ? "Theme.TextOnAccent" : "Theme.TextPrimary";
    }

    internal void RefreshOutlinerSelectionVisual(int index) {
        int id = this._outlinerIds[index];
        if (this._outlinerRows == null || !this._outlinerRows.ContainsKey(id)) { return; }
        TreeViewItem row = this._outlinerRows[id];
        bool selected = this._outlinerSelected[index];
        if (row.IsSelected != selected) { row.IsSelected = selected; }
        UIElement header = row.Header as UIElement;
        if (header == null) { return; }
        UIElement[] children = header.Children();
        // The inline rename editor owns this slot while editing. Leave it untouched.
        if (children == null || children.Length < 2 || !(children[1] is TextBlock)) { return; }
        TextBlock label = children[1] as TextBlock;
        label.FontWeight = this._pingedOutlinerEntityId == id ? "Bold" : "Medium";
        this.BindThemeForeground(label,
            this.OutlinerNameBrush(id, this._outlinerActive[index], this._outlinerIsPrefab[index], selected));
    }

    internal void ClearOutlinerPing() {
        int oldPing = this._pingedOutlinerEntityId;
        if (oldPing == 0) { return; }
        this._pingedOutlinerEntityId = 0;
        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            if (this._outlinerIds[i] == oldPing) {
                this.RefreshOutlinerSelectionVisual(i);
                return;
            }
        }
    }

    // Only selection state changes here. Structure/filter changes still use HostCommitOutliner.
    public bool HostApplyOutlinerSelection(string selectedIds) {
        if (!this._outlinerSelectionSnapshotReady || this._hierarchyMode != "scene" ||
            this.OutlinerTree == null || this._outlinerIds == null || this._outlinerSelected == null ||
            this._outlinerIds.Length != this._outlinerSelected.Length) { return false; }

        var desired = new Dictionary<int, bool>();
        int wanted = 0;
        if (selectedIds != null && selectedIds.Length > 0) {
            string[] tokens = selectedIds.Split(",");
            for (int i = 0; i < tokens.Length; i += 1) {
                int id = ParseUtil.ParseInt(tokens[i], 0);
                if (id <= 0 || EditorMath.IntToStr(id) != tokens[i] || desired.ContainsKey(id)) { return false; }
                desired[id] = true;
                wanted += 1;
            }
        }
        int found = 0;
        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            if (desired.ContainsKey(this._outlinerIds[i])) { found += 1; }
        }
        if (found != wanted) { return false; } // New/missing entity: fall back before changing rows.

        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            bool selected = desired.ContainsKey(this._outlinerIds[i]);
            if (this._outlinerSelected[i] != selected) {
                this._outlinerSelected[i] = selected;
                this.RefreshOutlinerSelectionVisual(i);
            }
        }
        return true;
    }

    internal void SelectOutlinerContextTarget(int entityId) {
        if (this.IsEntitySelectedInOutliner(entityId)) { return; }
        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            bool selected = this._outlinerIds[i] == entityId;
            if (this._outlinerSelected[i] == selected) { continue; }
            this._outlinerSelected[i] = selected;
            this.RefreshOutlinerSelectionVisual(i);
        }
        this.DispatchCommand("select_entity",
            this.EncodePayloadPair("entityId", EditorMath.IntToStr(entityId)) +
            this.EncodePayloadPair("extra.outlinerContext", "1"));
    }

    internal int SelectedOutlinerEntityCount() {
        if (this._outlinerSelected == null) { return 0; }
        int cnt = 0;
        for (int i = 0; i < this._outlinerSelected.Length; i += 1) {
            if (this._outlinerSelected[i]) { cnt += 1; }
        }
        return cnt;
    }

    public void SelectEntityFromOutliner(int entityId) {
        this.SelectEntityFromOutlinerEx(entityId, false, false);
    }

    public void SelectEntityFromOutlinerEx(int entityId, bool ctrlToggle, bool shiftRange) {
        this._lastInteractedPaneId = "hierarchy";
        if (this._renamingEntityId == 0 && this.OutlinerTree != null && !this.IsTextInputFocused()) {
            this.OutlinerTree.Focus();
        }
        if (ctrlToggle && !shiftRange) {
            this._lastOutlinerSelectEntityId = 0;
            this._lastOutlinerSelectTimeMs = -99999;
            this.ToggleSelectEntityFromOutliner(entityId);
            return;
        }
        if (!shiftRange) {
            this._lastOutlinerSelectEntityId = entityId;
            this._lastOutlinerSelectTimeMs = this.GetWallClockMs();
        } else {
            this._lastOutlinerSelectEntityId = 0;
            this._lastOutlinerSelectTimeMs = -99999;
        }
        string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(entityId)) +
                     this.EncodePayloadPair("extra.shiftRange", shiftRange ? "1" : "0") +
                     this.EncodePayloadPair("extra.ctrlToggle", ctrlToggle ? "1" : "0");
        this.DispatchCommand("select_entity", enc);
    }

    public void ToggleSelectEntityFromOutliner(int entityId) {
        this._lastInteractedPaneId = "hierarchy";
        if (this._renamingEntityId == 0 && this.OutlinerTree != null && !this.IsTextInputFocused()) {
            this.OutlinerTree.Focus();
        }
        this._lastOutlinerSelectEntityId = 0;
        this._lastOutlinerSelectTimeMs = -99999;
        this.DispatchCommand("toggle_select_entity", this.EncodePayloadPair("entityId", EditorMath.IntToStr(entityId)));
    }

    public void BeginOutlinerRenameSelected() {
        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            if (this._outlinerSelected[i]) {
                this.BeginOutlinerRename(this._outlinerIds[i]);
                return;
            }
        }
    }

    public void BeginOutlinerRename(int entityId) {
        if (entityId == 0) { return; }
        string rawName = "";
        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            if (this._outlinerIds[i] == entityId) {
                if (i < this._outlinerKindTags.Length && this._outlinerKindTags[i] == "SceneRoot") { return; }
                rawName = this._outlinerNames[i];
                break;
            }
        }
        this._renamingEntityId = entityId;
        this._outlinerRenameOriginal = rawName;
        this._renamingCommitSent = false;
        this.RebuildOutlinerTree();
        if (this._outlinerRenameBox != null) {
            this._outlinerRenameBox.Focus();
            this._outlinerRenameBox.SelectAll();
        }
    }

    public void CommitOutlinerRename() {
        if (this._renamingEntityId == 0 || this._renamingCommitSent) { return; }
        int targetId = this._renamingEntityId;
        string nextName = this._outlinerRenameBox != null && this._outlinerRenameBox.Text != null
            ? this._outlinerRenameBox.Text.Trim()
            : "";
        this._renamingCommitSent = true;
        this._renamingEntityId = 0;
        this._outlinerRenameBox = null;
        if (nextName.Length > 0 && nextName != this._outlinerRenameOriginal) {
            string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(targetId)) +
                         this.EncodePayloadPair("textPayload", nextName);
            this.DispatchCommand("rename_entity", enc);
        } else {
            this.RebuildOutlinerTree();
        }
        if (this.OutlinerTree != null) { this.OutlinerTree.Focus(); }
    }

    public void CancelOutlinerRename() {
        if (this._renamingEntityId == 0) { return; }
        this._renamingCommitSent = true;
        this._renamingEntityId = 0;
        this._outlinerRenameBox = null;
        this.RebuildOutlinerTree();
        if (this.OutlinerTree != null) { this.OutlinerTree.Focus(); }
    }

    public bool IsOutlinerRenaming() {
        return this._renamingEntityId != 0;
    }

    public bool IsOutlinerContextMenuOpen() {
        return this.OutlinerContextMenu != null && this.OutlinerContextMenu.IsOpen;
    }

    public UIElement OutlinerRowHeaderForEntity(int entityId) {
        if (this._outlinerItemIds == null || this._outlinerItemHeaders == null) { return null; }
        for (int i = 0; i < this._outlinerItemIds.Length && i < this._outlinerItemHeaders.Length; i += 1) {
            if (this._outlinerItemIds[i] == entityId) {
                return this._outlinerItemHeaders[i];
            }
        }
        return null;
    }

    public void HostClearOutliner() {
        this._outlinerSelectionSnapshotReady = false;
        // RebuildOutlinerTree needs the mounted rows so it can dispose them at commit.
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
    }

    public void HostAddOutlinerEntity(int entityId, string displayName, bool isSelected) {
        this.HostAddOutlinerNode(entityId, 0, displayName, true, isSelected, false);
    }

    public void HostAddOutlinerNode(int entityId, int parentId, string displayName, bool isActive, bool isSelected, bool isPrefab) {
        this.HostAddOutlinerNodeEx(entityId, parentId, displayName, "", isActive, false, isSelected, isPrefab, "", "", "", "Entity");
    }

    public void HostAddOutlinerNodeEx(
        int entityId,
        int parentId,
        string rawName,
        string uniqueName,
        bool isActive,
        bool isLocked,
        bool isSelected,
        bool isPrefab,
        string compTags,
        string prefabPath,
        string scriptNames,
        string kindTag) {
        this._outlinerIds.Push(entityId);
        this._outlinerParentIds.Push(parentId);
        this._outlinerNames.Push(rawName == null ? "" : rawName);
        this._outlinerUniqueNames.Push(uniqueName == null ? "" : uniqueName);
        this._outlinerActive.Push(isActive);
        this._outlinerLocked.Push(isLocked);
        this._outlinerSelected.Push(isSelected);
        this._outlinerIsPrefab.Push(isPrefab);
        this._outlinerCompTags.Push(compTags == null ? "" : compTags);
        this._outlinerPrefabPaths.Push(prefabPath == null ? "" : prefabPath);
        this._outlinerScriptNames.Push(scriptNames == null ? "" : scriptNames);
        this._outlinerKindTags.Push(kindTag == null ? "Entity" : kindTag);
    }

    public void HostCommitOutliner() {
        this.RebuildOutlinerTree();
    }

    public void HostSetOutlinerPieMode(bool showToggle, bool remoteActive) {
        this._outlinerPieToggleVisible = showToggle;
        this._outlinerPieRemoteActive = remoteActive;
        this.RefreshSceneSettingsButton();
        if (this._btnOutlinerPieLocal != null) {
            this._btnOutlinerPieLocal.Visibility = showToggle ? Visibility.Visible : Visibility.Collapsed;
            this.BindThemeBackground(this._btnOutlinerPieLocal, !remoteActive ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnOutlinerPieLocal, !remoteActive ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnOutlinerPieRemote != null) {
            this._btnOutlinerPieRemote.Visibility = showToggle ? Visibility.Visible : Visibility.Collapsed;
            this.BindThemeBackground(this._btnOutlinerPieRemote, remoteActive ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnOutlinerPieRemote, remoteActive ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
    }

    public void HostSetOutlinerFilter(string filterText) {
        this._outlinerFilterText = filterText == null ? "" : filterText.Trim().ToLower();
        if (this.OutlinerSearchBox != null) {
            this.OutlinerSearchBox.Text = filterText == null ? "" : filterText;
        }
        this.RebuildOutlinerTree();
    }

    public int OutlinerRootCount() {
        return this.OutlinerTree != null ? this.OutlinerTree.ItemCount() : 0;
    }

    public int OutlinerTotalNodeCount() {
        return this._outlinerIds != null ? this._outlinerIds.Length : 0;
    }

    private bool OutlinerRowMatchesFilter(int idx, string filter) {
        if (filter == null || filter.Length == 0) { return true; }
        string nm = (this._outlinerNames[idx] == null ? "" : this._outlinerNames[idx]).ToLower();
        string uq = (idx < this._outlinerUniqueNames.Length && this._outlinerUniqueNames[idx] != null) ? this._outlinerUniqueNames[idx].ToLower() : "";
        string comps = (idx < this._outlinerCompTags.Length && this._outlinerCompTags[idx] != null) ? this._outlinerCompTags[idx].ToLower() : "";
        string pf = (idx < this._outlinerPrefabPaths.Length && this._outlinerPrefabPaths[idx] != null) ? this._outlinerPrefabPaths[idx].ToLower() : "";
        string scr = (idx < this._outlinerScriptNames.Length && this._outlinerScriptNames[idx] != null) ? this._outlinerScriptNames[idx].ToLower() : "";
        string kind = (idx < this._outlinerKindTags.Length && this._outlinerKindTags[idx] != null) ? this._outlinerKindTags[idx].ToLower() : "";
        bool isPf = this._outlinerIsPrefab[idx];

        string[] tokens = filter.Split(" ");
        for (int ti = 0; ti < tokens.Length; ti += 1) {
            string tok = tokens[ti].Trim();
            if (tok.Length == 0) { continue; }
            if (tok.StartsWith("t:")) {
                string arg = tok.Substring(2);
                if (arg.Length > 0 && !kind.Contains(arg) && !comps.Contains(arg)) { return false; }
            } else if (tok.StartsWith("c:")) {
                string arg = tok.Substring(2);
                if (arg.Length > 0 && !comps.Contains(arg)) { return false; }
            } else if (tok.StartsWith("p:")) {
                string arg = tok.Substring(2);
                if (!isPf) { return false; }
                if (arg.Length > 0 && !pf.Contains(arg) && !nm.Contains(arg)) { return false; }
            } else if (tok.StartsWith("s:")) {
                string arg = tok.Substring(2);
                if (arg.Length == 0) {
                    if (scr.Length == 0 && !comps.Contains("script")) { return false; }
                } else if (!scr.Contains(arg)) {
                    return false;
                }
            } else {
                bool matchText = nm.Contains(tok) || uq.Contains(tok) || (isPf && "prefab".Contains(tok));
                if (!matchText) { return false; }
            }
        }
        return true;
    }

    private int ComputeOutlinerEntityDepth(int entityId) {
        if (entityId == 0 || this._outlinerIds == null || this._outlinerParentIds == null) { return 0; }
        int depth = 0;
        int cur = entityId;
        int guard = 0;
        while (cur != 0 && guard < 32) {
            guard += 1;
            int pid = 0;
            for (int i = 0; i < this._outlinerIds.Length && i < this._outlinerParentIds.Length; i += 1) {
                if (this._outlinerIds[i] == cur) {
                    pid = this._outlinerParentIds[i];
                    break;
                }
            }
            if (pid == 0) { break; }
            depth += 1;
            cur = pid;
        }
        return depth;
    }

    internal void SyncOutlinerRowHeaderWidths() {
        if (this.OutlinerTree == null || this._outlinerItemHeaders == null || this._outlinerItemIds == null) { return; }
        float treeW = this.OutlinerTree.ActualWidth > 60.0f
            ? this.OutlinerTree.ActualWidth
            : (this.OutlinerTree.ScreenBoundsWidth > 60.0f ? this.OutlinerTree.ScreenBoundsWidth : 268.0f);
        for (int i = 0; i < this._outlinerItemHeaders.Length && i < this._outlinerItemIds.Length; i += 1) {
            UIElement hEl = this._outlinerItemHeaders[i];
            if (hEl != null) {
                int depth = this.ComputeOutlinerEntityDepth(this._outlinerItemIds[i]);
                hEl.Width = Math.Maxf(110.0f, treeW - (float)depth * 15.0f - 46.0f);
            }
        }
    }

    private string ResolveOutlinerPrimaryIcon(string compTags, string kindTag, bool isPrefab, bool hasChildren, bool expanded) {
        string c = compTags == null ? "" : compTags.ToLower();
        string k = kindTag == null ? "" : kindTag.ToLower();
        if (k == "sceneroot") { return "scene"; }
        if (c.Contains("camera") || k == "camera") { return "camera"; }
        if (c.Contains("light_dir") || c.Contains("directionallight") || k == "light_dir" || k == "directionallight") { return "light_dir"; }
        if (c.Contains("light_point") || c.Contains("pointlight") || k == "light_point" || k == "pointlight") { return "light_point"; }
        if (c.Contains("light_spot") || c.Contains("spotlight") || k == "light_spot" || k == "spotlight") { return "light_spot"; }
        if (c.Contains("light") || k.Contains("light")) { return "light"; }
        if (c.Contains("world_env") || c.Contains("worldenvironment") || k == "world_env" || k == "worldenvironment") { return "world_env"; }
        if (c.Contains("character_3d") || c.Contains("charactercontroller") || k == "character_3d" || k == "charactercontroller") { return "character_3d"; }
        if (c.Contains("ui_mount") || c.Contains("uidocumentmount") || c.Contains("uihost") || c.Contains("xaml") || k == "ui_mount" || k == "xaml") { return "ui_mount"; }
        if (c.Contains("amob") || c.Contains("motionscene") || c.Contains("motioncomponent") || k == "amob" || k == "motion") { return "motion_amob"; }
        if (c.Contains("tilemap_layer") || k == "tilemaplayer") { return "layers"; }
        if (c.Contains("tilemap_grid") || k == "tilemapgrid" || c.Contains("tilemap") || k == "tilemap") { return "tilemap"; }
        if (c.Contains("sprite") || k == "sprite") { return "sprite"; }
        if (c.Contains("mesh") || k == "mesh" || k == "mesh_3d") { return "mesh_3d"; }
        if (c.Contains("particle") || k.Contains("particle")) { return "particle"; }
        if (c.Contains("nav_agent") || c.Contains("navagent") || c.Contains("nav") || k.Contains("nav")) { return "nav_agent"; }
        if (c.Contains("audio") || k == "audio") { return "audio"; }
        if (c.Contains("rigidbody") || k.Contains("rigidbody")) { return "rigidbody"; }
        if (c.Contains("collider") || k.Contains("collider")) { return "collider"; }
        if (isPrefab || c.Contains("prefab") || k == "prefab") { return "prefab"; }
        // Plain organizational parents stay folders even when a script is attached.
        // The script badge is independent of the primary entity icon.
        if (hasChildren && (k == "entity" || k == "node" || c.Length == 0 || ("," + c + ",").Contains(",empty,"))) {
            return expanded ? "folder_open" : "folder";
        }
        return "entity_anchor";
    }

    public void RebuildOutlinerTree() {
        this._outlinerSelectionSnapshotReady = false;
        if (this.OutlinerTree == null) { return; }
        bool hadTreeFocus = this.IsElementInside(InputDispatcher.FocusedElement(), this.OutlinerTree);
        int oldOutCnt = this.OutlinerTree.ItemCount();
        var oldOutItems = new UIElement[0];
        for (int oi = 0; oi < oldOutCnt; oi += 1) {
            DependencyObject obox = this.OutlinerTree.GetItemBoxAt(oi);
            if (obox is UIElement) {
                oldOutItems.Push(obox as UIElement);
            }
        }
        this.OutlinerTree.ClearItems();
        for (int oi = 0; oi < oldOutItems.Length; oi += 1) {
            if (oldOutItems[oi] != null) {
                oldOutItems[oi].DisposeSubtree();
            }
        }
        this._outlinerItemHeaders = new UIElement[0];
        this._outlinerItemIds = new int[0];
        this._outlinerRenameBox = null;
        var self = this;
        string filter = this._outlinerFilterText == null ? "" : this._outlinerFilterText;

        var idToItem = new Dictionary<int, TreeViewItem>();
        this._outlinerRows = idToItem;
        var matchedIds = new Dictionary<int, bool>();
        var parentsWithChildren = new Dictionary<int, bool>();

        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            int pid = this._outlinerParentIds[i];
            if (pid != 0) { parentsWithChildren[pid] = true; }
            int eid = this._outlinerIds[i];
            if (this.OutlinerRowMatchesFilter(i, filter)) {
                matchedIds[eid] = true;
            }
        }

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

        string tipShow = this.LocText("TipShowEntity", "Inactive (Click to Show)");
        string tipHide = this.LocText("TipHideEntity", "Active (Click to Hide)");
        string tipLock = this.LocText("TipLockEntity", "Unlocked (Click to Lock)");
        string tipUnlock = this.LocText("TipUnlockEntity", "Locked (Click to Unlock)");

        float treeW = this.OutlinerTree.ActualWidth > 60.0f
            ? this.OutlinerTree.ActualWidth
            : (this.OutlinerTree.ScreenBoundsWidth > 60.0f ? this.OutlinerTree.ScreenBoundsWidth : 268.0f);

        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
            int eid = this._outlinerIds[i];
            if (!matchedIds.ContainsKey(eid)) { continue; }
            string rawNm = this._outlinerNames[i];
            string uqNm = i < this._outlinerUniqueNames.Length ? this._outlinerUniqueNames[i] : "";
            bool act = this._outlinerActive[i];
            bool lck = i < this._outlinerLocked.Length ? this._outlinerLocked[i] : false;
            bool sel = this._outlinerSelected[i];
            bool isPf = this._outlinerIsPrefab[i];
            string comps = i < this._outlinerCompTags.Length ? this._outlinerCompTags[i] : "";
            string scrNames = i < this._outlinerScriptNames.Length ? this._outlinerScriptNames[i] : "";
            string kindTag = i < this._outlinerKindTags.Length ? this._outlinerKindTags[i] : "Entity";
            int capturedId = eid;
            bool capturedSceneRoot = kindTag == "SceneRoot";
            string capturedRawName = rawNm;
            bool capturedAct = act;
            bool capturedLck = lck;
            int depth = this.ComputeOutlinerEntityDepth(eid);

            var tvi = new TreeViewItem();
            var hdr = new Grid();
            // Explicit spacer: dynamic TreeView headers do not apply Grid.ColumnSpacing.
            hdr.SetColumnDefinitions("Auto,5,*,Auto");
            hdr.Height = 24.0f;
            hdr.Width = Math.Maxf(110.0f, treeW - (float)depth * 15.0f - 46.0f);

            bool collapsed = this._outlinerCollapsed.ContainsKey(eid) && this._outlinerCollapsed[eid];
            string primaryIconName = this.ResolveOutlinerPrimaryIcon(comps, kindTag, isPf, parentsWithChildren.ContainsKey(eid), !collapsed);
            bool folderIcon = primaryIconName == "folder" || primaryIconName == "folder_open";
            string iconBrushKey = isPf ? "Theme.PrefabAccent" : (!act ? "Theme.TextMuted" : "Theme.TextSecondary");
            Path primaryIcon = this.MakeVectorIcon(primaryIconName, 13.5f, iconBrushKey);
            primaryIcon.VerticalAlignment = VerticalAlignment.Center;
            if (!act) { primaryIcon.Opacity = 0.65f; }
            UIElement.SetGridColumn(primaryIcon, 0);
            hdr.AddChild(primaryIcon);

            if (this._renamingEntityId == eid) {
                var box = new TextBox();
                this.StyleStudioTextBox(box);
                box.Text = rawNm;
                box.Height = 20.0f;
                box.FontSize = 12.0f;
                box.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
                box.VerticalAlignment = VerticalAlignment.Center;
                box.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        self.CommitOutlinerRename();
                        ke.Handled = true;
                    } else if (ke.Key == KeyCode.Escape) {
                        self.CancelOutlinerRename();
                        ke.Handled = true;
                    }
                };
                box.LostFocus += (object s, RoutedEventArgs re) => {
                    if (self._renamingEntityId == capturedId && !self._renamingCommitSent) {
                        self.CommitOutlinerRename();
                    }
                };
                UIElement.SetGridColumn(box, 2);
                this._outlinerRenameBox = box;
                hdr.AddChild(box);
            } else {
                string disp = rawNm == null ? "" : rawNm;
                var lbl = new TextBlock(disp);
                if (!capturedSceneRoot && uqNm != null && uqNm.Length > 0) {
                    lbl.SetToolTip(disp + " (%" + uqNm + ")");
                }
                lbl.FontSize = 12.5f;
                lbl.FontWeight = (this._pingedOutlinerEntityId == eid) ? "Bold" : "Medium";
                lbl.TextTrimming = TextTrimming.CharacterEllipsis;
                this.BindThemeForeground(lbl, this.OutlinerNameBrush(eid, act, isPf, sel));
                if (!act) { lbl.Opacity = 0.65f; }
                lbl.VerticalAlignment = VerticalAlignment.Center;
                UIElement.SetGridColumn(lbl, 2);
                hdr.AddChild(lbl);
            }

            var rightGutter = new StackPanel();
            rightGutter.Orientation = Orientation.Horizontal;
            rightGutter.Spacing = 2.0f;
            rightGutter.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(rightGutter, 3);

            Button scriptBtn = null;
            if (scrNames != null && scrNames.Length > 0) {
                string editLabel = scrNames.Contains(",")
                    ? this.BpLoc("OpenFirstHierarchyScript", "Open first attached script", "打开首个附加脚本")
                    : this.BpLoc("OpenHierarchyScript", "Open attached script", "打开附加脚本");
                scriptBtn = this.MakeTinyButton("", editLabel + ": " + scrNames, "Theme.Transparent", "Theme.TextSecondary", "");
                scriptBtn.Width = 18.0f;
                scriptBtn.Height = 18.0f;
                scriptBtn.Padding = new Thickness(0.0f);
                scriptBtn.BorderThickness = new Thickness(0.0f);
                scriptBtn.VerticalAlignment = VerticalAlignment.Center;
                scriptBtn.Focusable = false;
                scriptBtn.IsHitTestVisible = false;
                scriptBtn.Opacity = 0.0f;
                this.MarkButtonLocalChrome(scriptBtn);
                this.SetPureIconButtonContent(scriptBtn, "script_scroll", "Theme.TextSecondary", 12.0f);
                scriptBtn.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("open_outliner_entity_script", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capturedId)));
                };
                rightGutter.AddChild(scriptBtn);
            }

            var lockBtn = new Button();
            lockBtn.Width = 18.0f;
            lockBtn.Height = 18.0f;
            lockBtn.Padding = new Thickness(0.0f);
            lockBtn.BorderThickness = new Thickness(0.0f);
            lockBtn.CornerRadius = new CornerRadius(3.0f);
            lockBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            lockBtn.VerticalContentAlignment = VerticalAlignment.Center;
            this.BindThemeBackground(lockBtn, "Theme.Transparent");
            this.BindThemeBorder(lockBtn, "Theme.Transparent");
            lockBtn.Opacity = lck ? 1.0f : 0.0f;
            lockBtn.SetToolTip(lck ? tipUnlock : tipLock);
            this.MarkButtonLocalChrome(lockBtn);
            this.SetPureIconButtonContent(lockBtn, lck ? "lock" : "unlock", lck ? "Theme.Warning" : "Theme.TextMuted", 11.0f);
            lockBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("toggle_entity_locked", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capturedId)));
            };

            var visBtn = new Button();
            visBtn.Width = 18.0f;
            visBtn.Height = 18.0f;
            visBtn.Padding = new Thickness(0.0f);
            visBtn.BorderThickness = new Thickness(0.0f);
            visBtn.CornerRadius = new CornerRadius(3.0f);
            visBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            visBtn.VerticalContentAlignment = VerticalAlignment.Center;
            this.BindThemeBackground(visBtn, "Theme.Transparent");
            this.BindThemeBorder(visBtn, "Theme.Transparent");
            visBtn.Opacity = !act ? 1.0f : 0.0f;
            visBtn.SetToolTip(act ? tipHide : tipShow);
            this.MarkButtonLocalChrome(visBtn);
            this.SetPureIconButtonContent(visBtn, act ? "eye" : "eye_off", act ? "Theme.TextMuted" : "Theme.Warning", 12.0f);
            visBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("toggle_entity_active", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capturedId)));
            };

            if (capturedSceneRoot) {
                lockBtn.Visibility = Visibility.Collapsed;
                visBtn.Visibility = Visibility.Collapsed;
            }
            rightGutter.AddChild(lockBtn);
            rightGutter.AddChild(visBtn);
            hdr.AddChild(rightGutter);

            Button capLockBtn = lockBtn;
            Button capVisBtn = visBtn;
            Button capScriptBtn = scriptBtn;
            TreeViewItem capTvi = tvi;
            Grid capHdr = hdr;
            tvi.MouseEnter += (object s, MouseEventArgs e) => {
                capLockBtn.Opacity = capturedLck ? 1.0f : 0.85f;
                capVisBtn.Opacity = !capturedAct ? 1.0f : 0.85f;
            };
            tvi.MouseLeave += (object s, MouseEventArgs e) => {
                if (!capTvi.IsMouseOver && !capHdr.IsMouseOver) {
                    capLockBtn.Opacity = capturedLck ? 1.0f : 0.0f;
                    capVisBtn.Opacity = !capturedAct ? 1.0f : 0.0f;
                }
            };
            hdr.MouseEnter += (object s, MouseEventArgs e) => {
                capLockBtn.Opacity = capturedLck ? 1.0f : 0.85f;
                capVisBtn.Opacity = !capturedAct ? 1.0f : 0.85f;
                if (capScriptBtn != null) {
                    capScriptBtn.Opacity = 1.0f;
                    capScriptBtn.IsHitTestVisible = true;
                }
            };
            hdr.MouseLeave += (object s, MouseEventArgs e) => {
                if (!capHdr.IsMouseOver) {
                    capLockBtn.Opacity = capturedLck ? 1.0f : 0.0f;
                    capVisBtn.Opacity = !capturedAct ? 1.0f : 0.0f;
                    if (capScriptBtn != null) {
                        capScriptBtn.Opacity = 0.0f;
                        capScriptBtn.IsHitTestVisible = false;
                    }
                }
            };

            this._outlinerItemHeaders.Push(hdr);
            this._outlinerItemIds.Push(eid);
            tvi.SetHeader(hdr);

            tvi.IsExpanded = !collapsed;
            tvi.IsSelected = sel;

            Path capPrimaryIcon = primaryIcon;
            bool capFolderIcon = folderIcon;
            tvi.Expanded += (object s, RoutedEventArgs e) => {
                if (e == null || !self.IsSameElement(e.OriginalSource as UIElement, capTvi)) { return; }
                self._outlinerCollapsed[capturedId] = false;
                if (capFolderIcon) { capPrimaryIcon.Data = self.VectorIconSvg("folder_open"); }
            };
            tvi.Collapsed += (object s, RoutedEventArgs e) => {
                if (e == null || !self.IsSameElement(e.OriginalSource as UIElement, capTvi)) { return; }
                self._outlinerCollapsed[capturedId] = true;
                if (capFolderIcon) { capPrimaryIcon.Data = self.VectorIconSvg("folder"); }
            };
            tvi.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                if (self._renamingEntityId == capturedId || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                    return;
                }
                self.ClearOutlinerPing();
                if (self._entityEyedropperPropPath != null && self._entityEyedropperPropPath.Length > 0) {
                    self._pendingOutlinerClickId = 0;
                    self.CompleteEntityEyedropperPick(capturedId, capturedRawName);
                    e.Handled = true;
                    return;
                }
                self._lastInteractedPaneId = "hierarchy";
                bool shiftMod = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
                bool ctrlMod = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
                bool altMod = KeyModifiers.Has(e.Modifiers, KeyModifiers.Alt());
                if (altMod && !ctrlMod && !shiftMod) {
                    bool curCollapsed = self._outlinerCollapsed.ContainsKey(capturedId) && self._outlinerCollapsed[capturedId];
                    self.SetOutlinerSubtreeCollapsed(capturedId, !curCollapsed);
                    self._pendingOutlinerClickId = 0;
                    self.RebuildOutlinerTree();
                    e.Handled = true;
                    return;
                }
                if (e.ClickCount >= 2) {
                    self._pendingOutlinerClickId = 0;
                    self._pendingOutlinerSlowRename = false;
                    self.DispatchCommand("focus_or_open_entity", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capturedId)));
                    e.Handled = true;
                    return;
                }
                bool slowRename = false;
                if (e.ClickCount == 1 && !ctrlMod && !shiftMod && self.IsEntitySelectedInOutliner(capturedId) &&
                    self.SelectedOutlinerEntityCount() == 1) {
                    int elapsedMs = self.ElapsedSinceMs(self._lastOutlinerSelectTimeMs);
                    if (self._lastOutlinerSelectEntityId == capturedId && elapsedMs >= 400 && elapsedMs <= 950) {
                        slowRename = true;
                    }
                }
                self._pendingOutlinerClickId = capturedId;
                self._pendingOutlinerClickCtrl = ctrlMod;
                self._pendingOutlinerClickShift = shiftMod;
                self._pendingOutlinerSlowRename = slowRename;
                if (!capturedSceneRoot) {
                    self.BeginDragCandidate("entity", "hierarchy", capturedId, "", "", capturedRawName, e.X, e.Y);
                }
            };
            tvi.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
                self._lastInteractedPaneId = "hierarchy";
                self.SelectOutlinerContextTarget(capturedId);
                self.RefreshOutlinerContextActions(capturedSceneRoot);
                self.OutlinerContextMenu.Open(self.OutlinerTree, e.X, e.Y);
                e.Handled = true;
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
        this.PolishStudioTreeView(this.OutlinerTree, 1.0f, 15.0f, 1.0f);
        this._outlinerSelectionSnapshotReady = true;

        if (this._renamingEntityId == 0 && !this.IsTextInputFocused() &&
            (hadTreeFocus || (this._lastInteractedPaneId == "outliner" && InputDispatcher.FocusedElement() == null))) {
            this.OutlinerTree.Focus();
        }
    }
}
