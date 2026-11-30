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
        UIElement.SetGridRow(outlinerHeader, 0);

        this._btnAddCube = this.MakeCompactIconButton("cube_add", "Create New 3D Cube Entity", "Theme.BgInput", "Theme.AccentHover", "create_cube");
        this._btnAddSprite = this.MakeCompactIconButton("sprite_add", "Create New 2D Sprite Entity", "Theme.BgInput", "Theme.Success", "create_sprite");
        this._btnDupEnt = this.MakeCompactIconButton("duplicate", "Duplicate Selected Entity (Ctrl+D)", "Theme.BgInput", "Theme.TextSecondary", "duplicate_entity");
        this._btnReparentEnt = this.MakeCompactIconButton("reparent", "Reparent Selected Entities (or Unparent to Root)", "Theme.BgInput", "Theme.TextSecondary", "reparent_to_primary");
        this._btnExtractPrefab = this.MakeCompactIconButton("prefab", "Extract Selected Subtree into a Reusable Prefab", "Theme.BgInput", "Theme.Info", "extract_prefab");
        this._btnDelEnt = this.MakeCompactIconButton("trash", "Delete Selected Entity (Delete)", "Theme.BgInput", "Theme.Danger", "delete_entity");

        outlinerHeader.AddItem(this._btnAddCube);
        outlinerHeader.AddItem(this._btnAddSprite);
        outlinerHeader.AddItem(this.MakeToolbarSeparator());
        outlinerHeader.AddItem(this._btnDupEnt);
        outlinerHeader.AddItem(this._btnReparentEnt);
        outlinerHeader.AddItem(this._btnExtractPrefab);
        outlinerHeader.AddItem(this.MakeToolbarSeparator());
        outlinerHeader.AddItem(this._btnDelEnt);

        this.OutlinerSearchBox = new TextBox();
        this.OutlinerSearchBox.PlaceholderText = this.LocText("FilterHierarchyPlaceholder", "Filter hierarchy...");
        this.OutlinerSearchBox.Height = 24.0f;
        this.OutlinerSearchBox.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        this.OutlinerSearchBox.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this.OutlinerSearchBox.FontSize = 11.5f;
        UIElement.SetGridRow(this.OutlinerSearchBox, 1);
        this.OutlinerSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self._outlinerFilterText = self.OutlinerSearchBox.Text == null ? "" : self.OutlinerSearchBox.Text.Trim().ToLower();
            if (self._outlinerFilterText.Length > 0 && self.MainDock != null) {
                self.MainDock.ActivatePane("outliner");
            }
            self.RebuildOutlinerTree();
        };

        var outlinerScroll = new ScrollViewer();
        UIElement.SetGridRow(outlinerScroll, 2);
        this.OutlinerTree = new TreeView();
        this.OutlinerTree.Focusable = true;
        this.OutlinerTree.Margin = new Thickness(4.0f);
        this.OutlinerTree.Padding = new Thickness(2.0f, 6.0f, 2.0f, 6.0f);
        this.OutlinerTree.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._lastInteractedPaneId = "outliner";
        };
        this.OutlinerList = new StackPanel();
        this.OutlinerList.Orientation = Orientation.Vertical;
        this.BuildOutlinerContextMenu();
        this.OutlinerTree.ContextMenu = this.OutlinerContextMenu;
        outlinerScroll.Content = this.OutlinerTree;
        outlinerHost.AddChild(outlinerHeader);
        outlinerHost.AddChild(this.OutlinerSearchBox);
        outlinerHost.AddChild(outlinerScroll);
        return outlinerHost;
    }

    private void BuildOutlinerContextMenu() {
        this.OutlinerContextMenu = new ContextMenu();
        this.PrepareCleanContextMenu(this.OutlinerContextMenu);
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
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuUnparentToRoot", "Unparent to Root"), "", "unparent_selected"));
        var renameItem = new MenuItem(this.LocText("MenuRename", "Rename"));
        renameItem.InputGestureText = "F2";
        var self = this;
        renameItem.Click += (object s, RoutedEventArgs e) => {
            self.BeginOutlinerRenameSelected();
        };
        this.OutlinerContextMenu.AddItem(renameItem);
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnDup", "Duplicate"), "Ctrl+D", "duplicate_entity"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnDel", "Delete"), "Del", "delete_entity"));
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuFocusSelected", "Focus Selected"), "F", "focus_selected"));
        this.OutlinerContextMenu.AddItem(new Separator());
        this.OutlinerContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuExtractPrefab", "Extract Subtree to Prefab"), "", "extract_prefab"));
        this.AppendPluginContextMenuItems(this.OutlinerContextMenu, "Outliner", "");
    }

    public void SelectEntityFromOutliner(int entityId) {
        this._lastInteractedPaneId = "outliner";
        if (this._renamingEntityId == 0 && this.OutlinerTree != null && !this.IsTextInputFocused()) {
            this.OutlinerTree.Focus();
        }
        this.DispatchCommand("select_entity", this.EncodePayloadPair("entityId", EditorMath.IntToStr(entityId)));
    }

    public void ToggleSelectEntityFromOutliner(int entityId) {
        this._lastInteractedPaneId = "outliner";
        if (this._renamingEntityId == 0 && this.OutlinerTree != null && !this.IsTextInputFocused()) {
            this.OutlinerTree.Focus();
        }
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
        if (this.OutlinerTree != null) { this.OutlinerTree.ClearItems(); }
        if (this.OutlinerList != null) { this.OutlinerList.ClearChildren(); }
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
                if (arg.Length > 0 && !scr.Contains(arg)) { return false; }
            } else {
                bool matchText = nm.Contains(tok) || uq.Contains(tok) || (isPf && "prefab".Contains(tok));
                if (!matchText) { return false; }
            }
        }
        return true;
    }

    private Border MakeOutlinerBadge(string iconName, string bgThemeKey, string tipText) {
        var b = new Border();
        this.BindThemeBackground(b, bgThemeKey);
        b.CornerRadius = new CornerRadius(3.0f);
        b.Padding = new Thickness(3.0f, 2.0f, 3.0f, 2.0f);
        b.VerticalAlignment = VerticalAlignment.Center;
        b.SetToolTip(tipText);
        b.Child = this.MakeVectorIcon(iconName, 10.0f, "Theme.TextOnAccent");
        return b;
    }

    public void RebuildOutlinerTree() {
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
        var matchedIds = new Dictionary<int, bool>();

        for (int i = 0; i < this._outlinerIds.Length; i += 1) {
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
            int capturedId = eid;
            string capturedRawName = rawNm;

            var tvi = new TreeViewItem();
            var hdr = new StackPanel();
            hdr.Orientation = Orientation.Horizontal;
            hdr.Spacing = 3.0f;
            hdr.Height = 22.0f;

            var visBtn = new Button();
            visBtn.SetToolTip(act ? tipHide : tipShow);
            visBtn.Width = 18.0f;
            visBtn.Height = 18.0f;
            visBtn.Padding = new Thickness(0.0f);
            visBtn.BorderThickness = new Thickness(0.0f);
            visBtn.CornerRadius = new CornerRadius(3.0f);
            visBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            visBtn.VerticalContentAlignment = VerticalAlignment.Center;
            this.BindThemeBackground(visBtn, "Theme.Transparent");
            this.BindThemeBorder(visBtn, "Theme.Transparent");
            this.MarkButtonLocalChrome(visBtn);
            this.SetPureIconButtonContent(visBtn, act ? "eye" : "eye_off", act ? "Theme.TextMuted" : "Theme.Warning", 12.0f);
            visBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("toggle_entity_active", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capturedId)));
            };

            var lockBtn = new Button();
            lockBtn.SetToolTip(lck ? tipUnlock : tipLock);
            lockBtn.Width = 18.0f;
            lockBtn.Height = 18.0f;
            lockBtn.Padding = new Thickness(0.0f);
            lockBtn.BorderThickness = new Thickness(0.0f);
            lockBtn.CornerRadius = new CornerRadius(3.0f);
            lockBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            lockBtn.VerticalContentAlignment = VerticalAlignment.Center;
            this.BindThemeBackground(lockBtn, lck ? "Theme.BgHover" : "Theme.Transparent");
            this.BindThemeBorder(lockBtn, "Theme.Transparent");
            if (!lck) {
                lockBtn.Opacity = 0.65f;
            }
            this.MarkButtonLocalChrome(lockBtn);
            this.SetPureIconButtonContent(lockBtn, lck ? "lock" : "unlock", lck ? "Theme.Warning" : "Theme.TextMuted", 11.0f);
            lockBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("toggle_entity_locked", self.EncodePayloadPair("entityId", EditorMath.IntToStr(capturedId)));
            };

            hdr.AddChild(visBtn);
            hdr.AddChild(lockBtn);

            if (comps.Contains("camera")) { hdr.AddChild(this.MakeOutlinerBadge("camera", "Theme.Info", "CameraComponent")); }
            if (comps.Contains("light")) { hdr.AddChild(this.MakeOutlinerBadge("light", "Theme.Warning", "Light")); }
            if (comps.Contains("mesh")) { hdr.AddChild(this.MakeOutlinerBadge("cube", "Theme.Accent", "MeshRenderer3D")); }
            if (comps.Contains("sprite")) { hdr.AddChild(this.MakeOutlinerBadge("sprite", "Theme.Success", "SpriteRenderer2D")); }
            if (comps.Contains("tilemap")) { hdr.AddChild(this.MakeOutlinerBadge("tilemap", "Theme.Success", "Tilemap2D")); }
            if (comps.Contains("collider")) { hdr.AddChild(this.MakeOutlinerBadge("collider", "Theme.Success", "Collider")); }
            if (comps.Contains("script")) { hdr.AddChild(this.MakeOutlinerBadge("script", "Theme.Purple", "RealScript")); }
            if (isPf || comps.Contains("prefab")) { hdr.AddChild(this.MakeOutlinerBadge("prefab", "Theme.Info", "Prefab Instance")); }

            if (this._renamingEntityId == eid) {
                var box = new TextBox();
                box.Text = rawNm;
                box.Width = 150.0f;
                box.Height = 20.0f;
                box.FontSize = 11.5f;
                box.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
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
                this._outlinerRenameBox = box;
                hdr.AddChild(box);
            } else {
                string disp = rawNm;
                if (uqNm.Length > 0) { disp = disp + " (%" + uqNm + ")"; }
                if (isPf) { disp = disp + " [Prefab]"; }
                if (lck) { disp = disp + " [Locked]"; }
                var lbl = new TextBlock(disp);
                lbl.FontSize = 12.0f;
                lbl.FontWeight = sel ? "Bold" : "Normal";
                string fgKey = sel ? "Theme.TextOnAccent" : (!act ? "Theme.TextMuted" : (lck ? "Theme.Warning" : (isPf ? "Theme.AccentHover" : "Theme.TextPrimary")));
                this.BindThemeForeground(lbl, fgKey);
                lbl.VerticalAlignment = VerticalAlignment.Center;
                hdr.AddChild(lbl);
            }

            this._outlinerItemHeaders.Push(hdr);
            this._outlinerItemIds.Push(eid);
            tvi.SetHeader(hdr);

            if (sel) {
                this.BindThemeBackground(tvi, "Theme.BgSelected");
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
                if (self._renamingEntityId == capturedId || self.IsInsideButtonOrTextBox(e.OriginalSource)) {
                    return;
                }
                self._lastInteractedPaneId = "outliner";
                self._pendingOutlinerClickId = capturedId;
                self._pendingOutlinerClickCtrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
                self.BeginDragCandidate("entity", "outliner", capturedId, "", "", capturedRawName, e.X, e.Y);
            };
            tvi.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
                self._lastInteractedPaneId = "outliner";
                self.SelectEntityFromOutliner(capturedId);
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

        if (this._renamingEntityId == 0 && !this.IsTextInputFocused() &&
            (hadTreeFocus || (this._lastInteractedPaneId == "outliner" && InputDispatcher.FocusedElement() == null))) {
            this.OutlinerTree.Focus();
        }
    }
}
