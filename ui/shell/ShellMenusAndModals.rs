module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    private void ApplyColorOrThemeBg(UIElement el, string colorOrThemeKey) {
        if (el == null || colorOrThemeKey == null || colorOrThemeKey.Length == 0) { return; }
        if (colorOrThemeKey.StartsWith("Theme.")) {
            this.BindThemeBackground(el, colorOrThemeKey);
        } else {
            el.Background = new SolidColorBrush(colorOrThemeKey);
        }
    }

    private void ApplyColorOrThemeFg(UIElement el, string colorOrThemeKey) {
        if (el == null || colorOrThemeKey == null || colorOrThemeKey.Length == 0) { return; }
        if (colorOrThemeKey.StartsWith("Theme.")) {
            this.BindThemeForeground(el, colorOrThemeKey);
        } else if (el is Control) {
            (el as Control).Foreground = new SolidColorBrush(colorOrThemeKey);
        } else if (el is TextBlock) {
            (el as TextBlock).Foreground = new SolidColorBrush(colorOrThemeKey);
        }
    }

    public void MarkButtonLocalChrome(Button btn) {
        if (btn == null) { return; }
        btn.MarkLocalProperty("Padding");
        btn.MarkLocalProperty("CornerRadius");
        btn.MarkLocalProperty("BorderThickness");
        btn.MarkLocalProperty("Background");
        btn.MarkLocalProperty("BorderBrush");
        btn.MarkLocalProperty("Foreground");
    }

    private Button MakeMiniButton(string fallbackText, string fallbackTip, string bgHex, string fgHex, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var btn = new Button();
        btn.SetContent(fallbackText);
        if (fallbackTip != null && fallbackTip.Length > 0) { btn.SetToolTip(fallbackTip); }
        btn.FontSize = 11.0f;
        btn.Height = 23.0f;
        btn.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        btn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(btn, "Theme.Border");
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        this.ApplyColorOrThemeBg(btn, bgHex);
        this.ApplyColorOrThemeFg(btn, fgHex);
        this.MarkButtonLocalChrome(btn);
        if (capturedCmd != null && capturedCmd.Length > 0) {
            btn.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand(capturedCmd, ""); };
        }
        return btn;
    }

    private Button MakeTinyButton(string fallbackText, string fallbackTip, string bgHex, string fgHex, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var btn = new Button();
        btn.SetContent(fallbackText);
        if (fallbackTip != null && fallbackTip.Length > 0) { btn.SetToolTip(fallbackTip); }
        btn.FontSize = 10.5f;
        btn.Height = 22.0f;
        btn.Padding = new Thickness(7.0f, 1.0f, 7.0f, 1.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        btn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(btn, "Theme.Border");
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        this.ApplyColorOrThemeBg(btn, bgHex);
        this.ApplyColorOrThemeFg(btn, fgHex);
        this.MarkButtonLocalChrome(btn);
        if (capturedCmd != null && capturedCmd.Length > 0) {
            btn.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand(capturedCmd, ""); };
        }
        return btn;
    }

    public Button MakeDropdownButton(string label, string tip, string bgTok, string fgTok) {
        var btn = new Button();
        if (tip != null && tip.Length > 0) { btn.SetToolTip(tip); }
        btn.FontSize = 10.5f;
        btn.Height = 22.0f;
        btn.Padding = new Thickness(7.0f, 1.0f, 6.0f, 1.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        btn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(btn, "Theme.Border");
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        string resolvedBg = (bgTok == null || bgTok.Length == 0) ? "Theme.BgInput" : bgTok;
        string resolvedFg = (fgTok == null || fgTok.Length == 0) ? "Theme.TextSecondary" : fgTok;
        this.ApplyColorOrThemeBg(btn, resolvedBg);
        this.ApplyColorOrThemeFg(btn, resolvedFg);
        this.MarkButtonLocalChrome(btn);
        this.SetDropdownButtonLabel(btn, label, resolvedFg);
        return btn;
    }

    public void ApplyFlatIconToggleVisual(Button btn, string iconName, bool isActive, float iconSize) {
        this.ApplyFlatIconToggleVisualWithColor(btn, iconName, isActive, "Theme.AccentHover", "Theme.TextSecondary", iconSize);
    }

    public void ApplyFlatIconToggleVisualWithColor(Button btn, string iconName, bool isActive, string activeIconTok, string idleIconTok, float iconSize) {
        if (btn == null) { return; }
        btn.BorderThickness = new Thickness(0.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        this.BindThemeBorder(btn, "Theme.Transparent");
        this.BindThemeBackground(btn, "Theme.Transparent");
        this.MarkButtonLocalChrome(btn);
        this.SetPureIconButtonContent(btn, iconName, isActive ? activeIconTok : idleIconTok, iconSize);
    }

    private Button MakeIconButton(string iconName, string tipText, string bgTok, string iconTok, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var btn = new Button();
        btn.SetToolTip(tipText);
        btn.Width = 26.0f;
        btn.Height = 24.0f;
        btn.Padding = new Thickness(0.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        btn.BorderThickness = new Thickness(0.0f);
        this.BindThemeBorder(btn, "Theme.Transparent");
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        string resolvedBg = (bgTok == null || bgTok.Length == 0 || bgTok == "Theme.BgInput") ? "Theme.Transparent" : bgTok;
        this.ApplyColorOrThemeBg(btn, resolvedBg);
        this.MarkButtonLocalChrome(btn);
        this.SetPureIconButtonContent(btn, iconName, iconTok, 13.0f);
        if (capturedCmd != null && capturedCmd.Length > 0) {
            btn.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand(capturedCmd, ""); };
        }
        return btn;
    }

    private Button MakeCompactIconButton(string iconName, string tipText, string bgTok, string iconTok, string cmd) {
        Button btn = this.MakeIconButton(iconName, tipText, bgTok, iconTok, cmd);
        btn.Width = 24.0f;
        btn.Height = 22.0f;
        this.MarkButtonLocalChrome(btn);
        this.SetPureIconButtonContent(btn, iconName, iconTok, 12.0f);
        return btn;
    }

    private ToolBar MakeStandardToolBar() {
        var tb = new ToolBar();
        tb.Orientation = Orientation.Horizontal;
        this.BindThemeBackground(tb, "Theme.BgHeader");
        this.BindThemeBorder(tb, "Theme.Border");
        tb.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        tb.Padding = new Thickness(2.0f, 2.0f, 6.0f, 2.0f);
        tb.ClipToBounds = true;
        tb.VerticalAlignment = VerticalAlignment.Stretch;
        return tb;
    }

    private Separator MakeToolbarSeparator() {
        var sep = new Separator();
        sep.Width = 1.0f;
        sep.Height = 14.0f;
        sep.Margin = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        sep.HorizontalAlignment = HorizontalAlignment.Center;
        sep.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(sep, "Theme.Border");
        sep.MarkLocalProperty("Width");
        sep.MarkLocalProperty("Height");
        sep.MarkLocalProperty("Margin");
        sep.MarkLocalProperty("HorizontalAlignment");
        sep.MarkLocalProperty("VerticalAlignment");
        sep.MarkLocalProperty("Background");
        return sep;
    }

    private Button MakeIconCloseButton(string tip) {
        var btn = new Button();
        btn.SetToolTip(tip);
        btn.Width = 20.0f;
        btn.Height = 20.0f;
        btn.Padding = new Thickness(0.0f);
        btn.CornerRadius = new CornerRadius(3.0f);
        btn.BorderThickness = new Thickness(0.0f);
        this.BindThemeBorder(btn, "Theme.Transparent");
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(btn, "Theme.Transparent");
        this.MarkButtonLocalChrome(btn);
        this.SetPureIconButtonContent(btn, "close", "Theme.TextMuted", 9.5f);
        return btn;
    }

    public MenuItem MakeMenuAction(string label, string gesture, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        string iconName = this.ResolveMenuCommandIcon(cmd);
        string iconBrush = this.ResolveMenuCommandBrush(cmd);
        MenuItem mi = this.MakeStudioMenuItem(iconName, label, gesture, false, false, iconBrush);
        this.AttachCleanMenuSubmenuHook(mi);
        if (capturedCmd != null && capturedCmd.Length > 0) {
            mi.Click += (object s, RoutedEventArgs e) => {
                if (capturedCmd == "save_hotreload") { self.RequestSaveScript(); }
                else if (capturedCmd == "save_active_document") { self.RequestSaveActiveDocument(); }
                else if (capturedCmd == "new_scene") { self.OpenNewSceneModal(""); }
                else if (capturedCmd == "save_xaml") { self.RequestSaveXaml(); }
                else if (capturedCmd == "save_all") { self.RequestSaveAll(); }
                else if (capturedCmd == "open_quick_open") { self.HostOpenQuickOpen(false); }
                else if (capturedCmd == "open_command_palette") { self.HostOpenQuickOpen(true); }
                else if (capturedCmd == "open_build_publish_modal") { self.HostRequestOpenBuildPublishModal(); }
                else if (capturedCmd == "code_format") { self.RequestCodeFormat(); }
                else { self.DispatchCommand(capturedCmd, ""); }
            };
        }
        return mi;
    }

    internal UIElement _quickOpenModalCard;
    internal UIElement _projectHubModalCard;
    internal UIElement _projectSettingsModalCard;
    internal UIElement _deleteImpactModalCard;
    internal UIElement _undoHistoryModalCard;
    internal UIElement _dirtyCloseModalCard;
    internal UIElement _crashRecoveryModalCard;
    internal UIElement _aboutModalCard;
    public Popup AboutPopup;
    private TextBlock _aboutTitleText;
    private TextBlock _aboutSubtitleText;
    private TextBlock _aboutBodyText;
    private Button _btnAboutClose;
    internal TextBlock _undoHistoryTitleText;
    internal Popup _activeModalSyncPopup;

    internal Popup MakeModalPopupCompatShim() {
        var p = new Popup();
        p.StaysOpen = true;
        p.IsHitTestVisible = false;
        p.Width = 0.0f;
        p.Height = 0.0f;
        return p;
    }

    public void ShowStudioModal(string modalId, UIElement card, Popup syncPopup, bool allowBackdropClose) {
        if (card == null) { return; }
        if (this._activeStudioModalId != null && this._activeStudioModalId.Length > 0 && this._activeStudioModalId != modalId) {
            if (this._activeModalSyncPopup != null && this._activeModalSyncPopup != syncPopup) {
                this._activeModalSyncPopup.IsOpen = false;
            }
            if (this._activeStudioModalId == "build_publish") {
                this._buildPublishModalOpen = false;
            }
        }
        this._activeStudioModalId = modalId == null ? "" : modalId;
        this._activeModalAllowBackdropClose = allowBackdropClose;
        this._activeModalSyncPopup = syncPopup;
        if (syncPopup != null) {
            syncPopup.IsOpen = true;
        }
        if (this.ModalCardContainer != null) {
            this.ModalCardContainer.ClearChildren();
            if (card.Parent != null) {
                card.Parent.RemoveChild(card);
            }
            this.ModalCardContainer.AddChild(card);
            card.RefreshDynamicResourcesRecursive();
        }
        if (this.ModalScrimLayer != null) {
            this.ModalScrimLayer.Visibility = Visibility.Visible;
        }
        this.ApplyThemeToBuiltInControls();
    }

    public void CloseStudioModal(string modalId) {
        string target = modalId == null ? "" : modalId;
        if (target == "quick_open" && this.QuickOpenPopup != null) { this.QuickOpenPopup.IsOpen = false; }
        else if (target == "project_hub" && this.ProjectHubPopup != null) { this.ProjectHubPopup.IsOpen = false; }
        else if (target == "project_settings" && this.ProjectSettingsPopup != null) { this.ProjectSettingsPopup.IsOpen = false; }
        else if (target == "editor_preferences" && this.EditorPreferencesPopup != null) {
            this._recordingKbActionId = "";
            this._recordingKbContext = "";
            this.EditorPreferencesPopup.IsOpen = false;
        }
        else if (target == "save_custom_layout" && this.SaveCustomLayoutPopup != null) {
            this.SaveCustomLayoutPopup.IsOpen = false;
        }
        else if (target == "delete_impact" && this.DeleteImpactPopup != null) { this.DeleteImpactPopup.IsOpen = false; }
        else if (target == "undo_history" && this.UndoHistoryPopup != null) { this.UndoHistoryPopup.IsOpen = false; }
        else if (target == "dirty_close" && this.DirtyCloseConfirmPopup != null) { this.DirtyCloseConfirmPopup.IsOpen = false; }
        else if (target == "crash_recovery" && this.CrashRecoveryPopup != null) { this.CrashRecoveryPopup.IsOpen = false; }
        else if (target == "about" && this.AboutPopup != null) { this.AboutPopup.IsOpen = false; }
        else if (target == "build_publish") {
            this._buildPublishModalOpen = false;
            if (this.BuildPublishPopup != null) { this.BuildPublishPopup.IsOpen = false; }
        }

        if (target.Length == 0 || this._activeStudioModalId == target) {
            if (this._activeModalSyncPopup != null) {
                this._activeModalSyncPopup.IsOpen = false;
                this._activeModalSyncPopup = null;
            }
            this._activeStudioModalId = "";
            this._activeModalAllowBackdropClose = false;
            if (this.ModalCardContainer != null) {
                this.ModalCardContainer.ClearChildren();
            }
            if (this.ModalScrimLayer != null) {
                this.ModalScrimLayer.Visibility = Visibility.Collapsed;
            }
        }
    }

    public void OnModalBackdropClicked(MouseButtonEventArgs e) {
        if (e != null) { e.Handled = true; }
        if (!this._activeModalAllowBackdropClose) {
            return;
        }
        string id = this._activeStudioModalId;
        if (id == "quick_open") { this.HostCloseQuickOpen(); }
        else if (id == "undo_history") { this.HostCloseUndoHistoryDialog(); }
        else if (id != null && id.Length > 0) { this.CloseStudioModal(id); }
    }

    private MenuItem MakeTopMenu(string label) {
        var mi = new MenuItem(label);
        mi.FontSize = 12.0f;
        mi.Height = 22.0f;
        mi.VerticalAlignment = VerticalAlignment.Center;
        mi.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        mi.MarkLocalProperty("Padding");
        this.BindThemeForeground(mi, "Theme.TextSecondary");
        this.AttachCleanMenuSubmenuHook(mi);
        return mi;
    }

    private void BuildTopMenuBar() {
        if (this.TopMenuBar == null) { return; }
        int oldTopCnt = this.TopMenuBar.ItemCount();
        var oldTopItems = new UIElement[0];
        for (int i = 0; i < oldTopCnt; i += 1) {
            DependencyObject box = this.TopMenuBar.GetItemBoxAt(i);
            if (box is UIElement) {
                oldTopItems.Push(box as UIElement);
            }
        }
        this.TopMenuBar.ClearItems();
        for (int i = 0; i < oldTopItems.Length; i += 1) {
            if (oldTopItems[i] != null) {
                oldTopItems[i].DisposeSubtree();
            }
        }
        var self = this;
        bool hasScene = this._capScene3D || this._capScene2D;

        this._miFile = this.MakeTopMenu(this.LocText("MenuFile", "File"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuProjectHub", "Project Hub..."), "", "open_project_hub"));
        this._miFile.AddItem(this.MakeMenuAction(this.BpLoc("MenuOpenProjectFolder", "Open Project Folder...", "打开项目目录..."), "", "hub_browse_folder"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuProjectSettings", "Project Settings..."), "", "open_project_settings"));
        this._miFile.AddItem(new Separator());
        if (hasScene) {
            this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewScene", "New Scene"), "", "new_scene"));
        }
        if (this._capUi) {
            this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewXaml", "New XAML View (.xaml)"), "", "new_xaml"));
        }
        if (this._capMotion) {
            this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewAnim2D", "New 2D Sprite Animation (.anim2d)"), "", "new_anim2d"));
            this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewMotion", "New Vector & Rig Motion (.amob)"), "", "new_motion"));
            this._miFile.AddItem(this.MakeMenuAction("Import Vector Asset (SVG, Rive, AMOB)...", "", "motion_import_vector_browse"));
        }
        if (this._capScript) {
            this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewScript", "New Script"), "", "new_script"));
            this._miFile.AddItem(this.MakeMenuAction(this.BpLoc("MenuNewGraph", "New Visual Graph (.agraph)", "新建可视化图 (.agraph)"), "", "new_graph"));
        }
        if (this._capScene3D) {
            this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewMaterial", "New Material (.amat)"), "", "new_material"));
        }
        if (hasScene) {
            this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewSequencer", "New Scene Sequencer (.aseq)"), "", "new_sequencer"));
        }
        this._miFile.AddItem(new Separator());
        this._miFile.AddItem(this.MakeMenuAction(this.BpLoc("MenuSaveDocument", "Save Active Document", "保存当前文档"), "Ctrl+S", "save_active_document"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveAll", "Save All"), "Ctrl+Shift+S", "save_all"));
        if (hasScene || this._capUi) {
            var targetedSave = this.MakeStudioSubmenuItem("save", this.BpLoc("SaveSpecificItem", "Save Specific Document", "保存指定文档"), "Theme.TextSecondary");
            if (hasScene) {
                targetedSave.AddItem(this.MakeMenuAction(this.LocText("MenuSaveScene", "Save Scene"), "", "save_scene"));
            }
            if (this._capUi) {
                targetedSave.AddItem(this.MakeMenuAction(this.LocText("MenuSaveXaml", "Save XAML"), "", "save_xaml"));
            }
            this._miFile.AddItem(targetedSave);
        }
        this._miFile.AddItem(new Separator());
        var delivery = this.MakeStudioSubmenuItem("package_export", this.BpLoc("MenuDelivery", "Deliver", "交付"), "Theme.Success");
        delivery.AddItem(this.MakeMenuAction(this.LocText("BuildPublishTitle", "Build & Publish..."), "", "open_build_publish_modal"));
        if (this._capMotion) {
            delivery.AddItem(this.MakeMenuAction("Export Motion as Animated SVG", "", "motion_export_svg"));
            delivery.AddItem(this.MakeMenuAction("Export Motion as Lottie JSON", "", "motion_export_lottie"));
            delivery.AddItem(this.MakeMenuAction("Export Motion as Interactive AMOB Copy", "", "motion_export_interactive_copy"));
            delivery.AddItem(this.MakeMenuAction("Publish Motion Runtime Bundle...", "", "motion_publish_runtime_bundle"));
        }
        this._miFile.AddItem(delivery);
        this._miFile.AddItem(new Separator());
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuQuickOpen", "Quick Open..."), "Ctrl+P", "open_quick_open"));

        this._miEdit = this.MakeTopMenu(this.LocText("MenuEdit", "Edit"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnUndo", "Undo"), "Ctrl+Z", "undo"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnRedo", "Redo"), "Ctrl+Y", "redo"));
        this._miEdit.AddItem(new Separator());
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnDup", "Duplicate"), "Ctrl+D", "duplicate_entity"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnDel", "Delete"), "Del", "delete_entity"));
        this._miEdit.AddItem(new Separator());
        MenuItem kbSub = this.MakeStudioSubmenuItem("keyboard", this.LocText("MenuKeybindingPreset", "Keybinding Preset"), "Theme.AccentHover");
        var miUnity = this.MakeStudioMenuItem("keyboard", this.LocText("PresetUnityUe", "Unity / UE"), "", true, this._activeKeybindingPreset == "UnityUe", "Theme.AccentHover");
        miUnity.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("UnityUe"); };
        var miGodot = this.MakeStudioMenuItem("keyboard", this.LocText("PresetGodot", "Godot"), "", true, this._activeKeybindingPreset == "Godot", "Theme.AccentHover");
        miGodot.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("Godot"); };
        var miBlender = this.MakeStudioMenuItem("keyboard", this.LocText("PresetBlender", "Blender"), "", true, this._activeKeybindingPreset == "Blender", "Theme.AccentHover");
        miBlender.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("Blender"); };
        kbSub.AddItem(miUnity);
        kbSub.AddItem(miGodot);
        kbSub.AddItem(miBlender);
        this._miEdit.AddItem(kbSub);
        this._miEdit.AddItem(new Separator());
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("MenuFormatScript", "Format Script"), "Shift+Alt+F", "code_format"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("MenuCommandPalette", "Command Palette..."), "Ctrl+Shift+P", "open_command_palette"));
        this._miEdit.AddItem(new Separator());
        this._miEdit.AddItem(this.MakeMenuAction(this.BpLoc("MenuEditorPreferences", "Editor Preferences...", "编辑器首选项..."), "Ctrl+Alt+S", "open_editor_preferences"));

        if (hasScene) {
            this._miEntity = this.MakeTopMenu(this.LocText("MenuEntity", "Entity"));
            this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateEmpty", "Create Empty"), "", "create_empty"));
            if (this._capScene3D) {
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
                this._miEntity.AddItem(this.MakeActorsAndLighting3DSubmenu());
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateAudioSource", "Create Audio Source"), "", "create_audio_source"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemap", "Create 2D Tilemap"), "", "create_tilemap"));
                if (this._capScene2D) {
                    this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight2D", "Create 2D Point Light"), "", "create_point_light_2d"));
                    this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateParticle2D", "Create 2D Particle Emitter"), "", "create_particle_2d"));
                }
            } else {
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemap", "Create 2D Tilemap"), "", "create_tilemap"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight2D", "Create 2D Point Light"), "", "create_point_light_2d"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateParticle2D", "Create 2D Particle Emitter"), "", "create_particle_2d"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateAudioSource", "Create Audio Source"), "", "create_audio_source"));
                MenuItem primSub = this.MakeStudioSubmenuItem("cube", this.LocText("MenuPrimitives3D", "3D Primitives"), "Theme.AccentHover");
                primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
                primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
                primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
                primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
                primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight", "Create Point Light"), "", "create_point_light"));
                primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSpotLight", "Create Spot Light"), "", "create_spot_light"));
                primSub.AddItem(this.MakeMenuAction(this.LocText("MenuCreateWorldEnv", "Create World Environment"), "", "create_world_env"));
                this._miEntity.AddItem(primSub);
            }
            this._miEntity.AddItem(new Separator());
            this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuExtractPrefab", "Extract Subtree to Prefab"), "", "extract_prefab"));
            this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuFocusSelected", "Focus Selected"), "F", "focus_selected"));
            this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuFrameAll", "Frame All"), "", "frame_all"));
            if (this._capScene3D) {
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuSnapToSurface", "Snap to Surface Below"), "", "snap_selected_to_surface"));
                this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuAlignCameraToView", "Align Selected Camera to View"), "", "align_camera_with_view"));
            }
        } else {
            this._miEntity = null;
        }

        this._miView = this.MakeTopMenu(this.LocText("MenuView", "View"));
        if (hasScene) {
            this._miView.AddItem(this.MakeMenuAction(this.LocText("BtnToggle2D3D", "3D / 2D"), "", "toggle_2d_3d"));
            MenuItem shadeSub = this.MakeStudioSubmenuItem("shading", this.LocText("MenuShadingMode", "Shading Mode"), "Theme.Info");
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
            if (this._capScene3D) {
                this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuToggleNavMeshGizmos", "NavMesh Wireframe"), "", "toggle_navmesh_gizmos"));
                this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuBakeNavMesh3D", "Bake 3D NavMesh"), "", "bake_navmesh_3d"));
            }
            this._miView.AddItem(new Separator());
        }
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneHierarchy", "Hierarchy"), "", "focus_pane_hierarchy"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneProject", "Project"), "", "focus_pane_project"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneDocumentStage", "Document Stage"), "", "focus_pane_document_stage"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneInspector", "Inspector"), "", "focus_pane_inspector"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneAnimation", "Animation / Timeline"), "", "focus_pane_animation"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneDiagnostics", "Diagnostics"), "", "focus_pane_diagnostics"));
        this._miView.AddItem(new Separator());
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneDebugger", "Debugger"), "", "toggle_debugger_tab"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneProfiler", "Profiler & Rewind"), "", "toggle_profiler_tab"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneHistory", "Undo History"), "", "open_undo_history"));
        if (hasScene) {
            this._miView.AddItem(this.MakeMenuAction(this.LocText("TilemapBrushesTitle", "Tilemap Brushes"), "", "focus_pane_tilemap_palette"));
        }
        this._miView.AddItem(new Separator());
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuMaximizePane", "Maximize / Restore Active Pane"), "Shift+Space", "pane_maximize"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuResetLayout", "Reset Dock Layout"), "", "reset_layout"));

        MenuItem langSub = this.MakeStudioSubmenuItem("world", this.LocText("MenuLanguage", "Language"), "Theme.AccentHover");
        var miEn = this.MakeStudioMenuItem("world", "English", "", true, this.ActiveLanguageCode == "en", "Theme.AccentHover");
        miEn.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("en"); self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "en")); };
        var miZh = this.MakeStudioMenuItem("world", "简体中文", "", true, this.ActiveLanguageCode == "zh", "Theme.AccentHover");
        miZh.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("zh"); self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "zh")); };
        var miJp = this.MakeStudioMenuItem("world", "日本語", "", true, this.ActiveLanguageCode == "jp", "Theme.AccentHover");
        miJp.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("jp"); self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "jp")); };
        var miAr = this.MakeStudioMenuItem("world", "عربي", "", true, this.ActiveLanguageCode == "ar", "Theme.AccentHover");
        miAr.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("ar"); self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "ar")); };
        langSub.AddItem(miEn);
        langSub.AddItem(miZh);
        langSub.AddItem(miJp);
        langSub.AddItem(miAr);
        this._miView.AddItem(langSub);

        this._miWindow = this.MakeTopMenu(this.LocText("MenuWindow", "Window"));
        MenuItem presetSub = this.MakeStudioSubmenuItem("layout_dock", this.LocText("MenuLayoutPresets", "Layout Presets"), "Theme.AccentHover");
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetDefault", "Default"), "", "layout_preset_default"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("Preset2D", "2D"), "", "layout_preset_2d"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetUI", "UI Layout"), "", "layout_preset_ui"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetAnimation", "Animation"), "", "layout_preset_animation"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetScripting", "Scripting"), "", "layout_preset_scripting"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetTall", "Tall"), "", "layout_preset_tall"));
        if (this._customLayoutNames != null && this._customLayoutNames.Length > 0) {
            presetSub.AddItem(new Separator());
            for (int li = 0; li < this._customLayoutNames.Length; li += 1) {
                string capLay = this._customLayoutNames[li];
                MenuItem miCustom = this.MakeStudioMenuItem("layout_dock", capLay, "", false, false, "Theme.AccentHover");
                miCustom.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("load_custom_layout", self.EncodePayloadPair("textPayload", capLay));
                };
                presetSub.AddItem(miCustom);
            }
            MenuItem delLaySub = this.MakeStudioSubmenuItem("trash", this.BpLoc("MenuDeleteCustomLayout", "Delete Saved Layout", "删除自定义布局"), "Theme.Danger");
            for (int li = 0; li < this._customLayoutNames.Length; li += 1) {
                string capDelLay = this._customLayoutNames[li];
                MenuItem miDelLay = this.MakeStudioMenuItem("trash", capDelLay, "", false, false, "Theme.Danger");
                miDelLay.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("delete_custom_layout", self.EncodePayloadPair("textPayload", capDelLay));
                };
                delLaySub.AddItem(miDelLay);
            }
            presetSub.AddItem(delLaySub);
        }
        presetSub.AddItem(new Separator());
        MenuItem miSaveAs = this.MakeStudioMenuItem("save", this.BpLoc("MenuSaveLayoutAs", "Save Current Layout As...", "将当前布局另存为..."), "", false, false, "Theme.Success");
        miSaveAs.Click += (object s, RoutedEventArgs e) => {
            self.HostOpenSaveCustomLayoutModal();
        };
        presetSub.AddItem(miSaveAs);
        this._miWindow.AddItem(presetSub);

        MenuItem themeSub = this.MakeStudioSubmenuItem("material", this.LocText("MenuTheme", "Theme"), "Theme.Purple");
        var miDark = this.MakeStudioMenuItem("shading", this.LocText("ThemeDarkSlate", "Dark Slate"), "", true, this._activeThemeId == "DarkSlate", "Theme.AccentHover");
        miDark.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("theme_dark_slate", ""); };
        var miMid = this.MakeStudioMenuItem("shading", this.LocText("ThemeMidnight", "Midnight"), "", true, this._activeThemeId == "Midnight", "Theme.AccentHover");
        miMid.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("theme_midnight", ""); };
        var miLight = this.MakeStudioMenuItem("shading", this.LocText("ThemeLight", "Light"), "", true, this._activeThemeId == "Light", "Theme.AccentHover");
        miLight.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("theme_light", ""); };
        var miHc = this.MakeStudioMenuItem("shading", this.LocText("ThemeHighContrast", "High Contrast"), "", true, this._activeThemeId == "HighContrast", "Theme.AccentHover");
        miHc.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("theme_high_contrast", ""); };
        themeSub.AddItem(miDark);
        themeSub.AddItem(miMid);
        themeSub.AddItem(miLight);
        themeSub.AddItem(miHc);
        this._miWindow.AddItem(themeSub);
        this._miWindow.AddItem(new Separator());
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuSaveLayout", "Save Layout"), "", "save_layout"));
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuResetLayout", "Reset Dock Layout"), "", "reset_layout"));
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuMaximizePane", "Maximize / Restore Active Pane"), "Shift+Space", "pane_maximize"));
        this._miWindow.AddItem(new Separator());
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuTearOffActivePane", "Tear Off Active Pane"), "", "toggle_tearoff_pane"));
        MenuItem tearSub = this.MakeStudioSubmenuItem("tearoff", this.LocText("MenuTearOffPane", "Tear Off Pane"), "Theme.TextSecondary");
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneHierarchy", "Hierarchy"), "", "tearoff_pane:hierarchy"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneProject", "Project"), "", "tearoff_pane:project"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneDocumentStage", "Document Stage"), "", "tearoff_pane:document_stage"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneInspector", "Inspector"), "", "tearoff_pane:inspector"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneAnimation", "Animation / Timeline"), "", "tearoff_pane:animation"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneDiagnostics", "Diagnostics"), "", "tearoff_pane:diagnostics"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneProfiler", "Profiler & Rewind"), "", "tearoff_pane:profiler"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneDebugger", "Debugger"), "", "tearoff_pane:debugger"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneTilemapPalette", "Tilemap Brushes"), "", "tearoff_pane:tilemap_palette"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneGameViewport", "Game View"), "", "tearoff_pane:game_viewport"));
        this._miWindow.AddItem(tearSub);
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuRedockAllPanes", "Redock All Panes"), "", "redock_all_panes"));

        this._miBuild = this.MakeTopMenu(this.LocText("MenuBuild", "Build"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnPlay", "Play"), "F5", "toggle_play"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnPause", "Pause"), "", "pause"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnStep", "Step"), "", "step"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnStop", "Stop"), "", "stop"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnSave", "Save & HotReload"), "", "save_hotreload"));
        this._miBuild.AddItem(new Separator());
        this.ToolsMenu = this.MakeStudioSubmenuItem("wrench", this.LocText("MenuTools", "Tools"), "Theme.TextSecondary");
        this.PluginsMenu = this.MakeStudioSubmenuItem("plugin", this.LocText("MenuPlugins", "Plugins"), "Theme.Purple");
        this.RebuildPluginsMenuItems();
        this.ToolsMenu.AddItem(this.PluginsMenu);
        this.ToolsMenu.AddItem(this.MakeMenuAction(this.LocText("BtnScanProject", "Validate Project"), "", "validate_project"));
        this.ToolsMenu.AddItem(this.MakeMenuAction(this.LocText("MenuAutoSaveNow", "Auto-Save Snapshot Now"), "", "autosave_now"));
        this._miBuild.AddItem(this.ToolsMenu);
        this._miBuild.AddItem(new Separator());
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BuildPublishTitle", "Build & Publish..."), "", "open_build_publish_modal"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnExportAot", "Export Native AOT"), "", "export_aot"));

        this._miHelp = this.MakeTopMenu(this.LocText("MenuHelp", "Help"));
        this._miHelp.AddItem(this.MakeMenuAction(this.LocText("MenuCommandPalette", "Command Palette..."), "Ctrl+Shift+P", "open_command_palette"));
        this._miHelp.AddItem(this.MakeMenuAction(this.LocText("MenuAbout", "About AeroStudio"), "", "show_about"));

        this.TopMenuBar.AddItem(this._miFile);
        this.TopMenuBar.AddItem(this._miEdit);
        if (this._miEntity != null) {
            this.TopMenuBar.AddItem(this._miEntity);
        }
        this.TopMenuBar.AddItem(this._miView);
        if (this._miWindow != null) {
            this.TopMenuBar.AddItem(this._miWindow);
        }
        this.TopMenuBar.AddItem(this._miBuild);
        this.TopMenuBar.AddItem(this._miHelp);
        this.PolishTopMenuBarImmediate();
    }

    private void BuildQuickOpenPalette() {
        var self = this;
        this.QuickOpenPopup = this.MakeModalPopupCompatShim();

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.BorderFocus");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(12.0f);
        card.Width = 540.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("24,32,260");
        layout.RowSpacing = 6.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        this.QuickOpenHeaderText = new TextBlock("Quick Open (Ctrl+P)");
        this.QuickOpenHeaderText.FontSize = 12.0f;
        this.QuickOpenHeaderText.FontWeight = "Bold";
        this.BindThemeForeground(this.QuickOpenHeaderText, "Theme.AccentHover");
        this.QuickOpenHeaderText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this.QuickOpenHeaderText, 0);
        var closeBtn = this.MakeIconCloseButton("Close Palette (Esc)");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self._pendingAssetPickPropPath = ""; self.HostCloseQuickOpen(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(this.QuickOpenHeaderText);
        hdrRow.AddChild(closeBtn);

        this.QuickOpenSearchBox = new TextBox();
        this.StyleStudioTextBox(this.QuickOpenSearchBox);
        this.QuickOpenSearchBox.PlaceholderText = this.LocText("QuickOpenPlaceholder", "Type to search assets, entities, or >commands...");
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
        this._quickOpenModalCard = card;
    }

    private string _pendingProjectAssetPick = "";

    public void OpenProjectAssetPicker(string field) {
        this._pendingAssetPickPropPath = "";
        this._pendingEntityPickPropPath = "";
        this._pendingProjectAssetPick = field;
        this.OpenQuickOpenInternal(false);
    }

    private void OpenQuickOpenInternal(bool commandOnly) {
        this._quickOpenCommandOnly = commandOnly;
        if (this.QuickOpenHeaderText != null) {
            if (this._pendingProjectAssetPick == "scene") {
                this.QuickOpenHeaderText.Text = this.LocText("LblProjStartupScene", "Select Startup Scene");
            } else if (this._pendingProjectAssetPick == "xaml") {
                this.QuickOpenHeaderText.Text = this.LocText("LblProjStartupXaml", "Select Startup XAML HUD");
            } else if (!commandOnly && this._pendingAssetPickPropPath != null && this._pendingAssetPickPropPath.Length > 0) {
                bool isTileset = this._pendingAssetPickPropPath.ToLower().Contains("tileset");
                this.QuickOpenHeaderText.Text = isTileset
                    ? this.LocText("PickTilesetTitle", "Select Tileset")
                    : this.LocText("PickAssetTitle", "Select Asset");
            } else if (!commandOnly && this._pendingEntityPickPropPath != null && this._pendingEntityPickPropPath.Length > 0) {
                this.QuickOpenHeaderText.Text = this.LocText("PickEntityTitle", "Select Entity");
            } else {
                this.QuickOpenHeaderText.Text = commandOnly
                    ? this.LocText("CommandPaletteTitle", "Command Palette (Ctrl+Shift+P)")
                    : this.LocText("QuickOpenTitle", "Quick Open (Ctrl+P)");
            }
        }
        if (this.QuickOpenSearchBox != null) {
            this.QuickOpenSearchBox.Text = commandOnly ? ">" : "";
        }
        this.RebuildQuickOpenResults();
        this.ShowStudioModal("quick_open", this._quickOpenModalCard, this.QuickOpenPopup, true);
        if (this.QuickOpenSearchBox != null) {
            this.QuickOpenSearchBox.PlaceholderText =
                (this._pendingProjectAssetPick != null && this._pendingProjectAssetPick.Length > 0) ||
                (this._pendingAssetPickPropPath != null && this._pendingAssetPickPropPath.Length > 0) ||
                (this._pendingEntityPickPropPath != null && this._pendingEntityPickPropPath.Length > 0)
                ? this.BpLoc("ReferencePickSearch", "Search compatible references...", "搜索可用引用…")
                : this.LocText("QuickOpenPlaceholder", "Type to search assets, entities, or >commands...");
            this.QuickOpenSearchBox.Focus();
        }
    }

    public void HostOpenQuickOpen(bool commandOnly) {
        this._pendingAssetPickPropPath = "";
        this._pendingEntityPickPropPath = "";
        this.OpenQuickOpenInternal(commandOnly);
    }

    public void HostOpenQuickOpenForAssetSlot(string propPath) {
        this._pendingAssetPickPropPath = propPath == null ? "" : propPath;
        this._pendingEntityPickPropPath = "";
        this.OpenQuickOpenInternal(false);
    }

    public void HostOpenQuickOpenForEntitySlot(string propPath) {
        this._pendingEntityPickPropPath = propPath == null ? "" : propPath;
        this._pendingAssetPickPropPath = "";
        this.OpenQuickOpenInternal(false);
    }

    public void HostCloseQuickOpen() {
        bool restoreSettings = this._pendingProjectAssetPick != null && this._pendingProjectAssetPick.Length > 0;
        this._pendingProjectAssetPick = "";
        this._pendingAssetPickPropPath = "";
        this._pendingEntityPickPropPath = "";
        this.CloseStudioModal("quick_open");
        if (restoreSettings) {
            this.ShowStudioModal("project_settings", this._projectSettingsModalCard, this.ProjectSettingsPopup, true);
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
        string targetProp = this._pendingAssetPickPropPath == null ? "" : this._pendingAssetPickPropPath;
        string targetEntProp = this._pendingEntityPickPropPath == null ? "" : this._pendingEntityPickPropPath;
        string projectTarget = this._pendingProjectAssetPick == null ? "" : this._pendingProjectAssetPick;
        this.HostCloseQuickOpen();
        if (kind == "Asset" && projectTarget.Length > 0) {
            if (projectTarget == "scene") { this.ProjSettingsStartupSceneBox.Text = payload; }
            else { this.ProjSettingsStartupXamlBox.Text = payload; }
            return;
        }
        if (kind == "Entity" && targetEntProp.Length > 0) {
            string entNm = payload == null ? "" : payload;
            if (this.EntityInspector != null) {
                this.EntityInspector.AssignEntityRef(targetEntProp, entityId, entNm);
            } else {
                string enc = this.EncodePayloadPair("propPath", targetEntProp) +
                             this.EncodePayloadPair("valueKind", "entity_ref") +
                             this.EncodePayloadPair("floatVal", EditorMath.IntToStr(entityId)) +
                             this.EncodePayloadPair("extra.intVal", EditorMath.IntToStr(entityId)) +
                             this.EncodePayloadPair("textPayload", entNm);
                this.DispatchCommand("commit_prop", enc);
            }
            return;
        }
        if (kind == "Asset" && targetProp.Length > 0) {
            if (targetProp == "tilemap:tileset") {
                this.CommitTilemapTilesetPath(payload == null ? "" : payload);
                return;
            }
            if (targetProp.StartsWith("material:")) {
                string slotName = targetProp.Substring(9);
                string matEnc = this.EncodePayloadPair("propPath", slotName) +
                                this.EncodePayloadPair("assetPath", payload == null ? "" : payload);
                this.DispatchCommand("mat_set_slot", matEnc);
                return;
            }
            if (this.EntityInspector != null) {
                this.EntityInspector.AssignAssetPath(targetProp, payload);
            } else {
                string enc = this.EncodePayloadPair("propPath", targetProp) +
                             this.EncodePayloadPair("valueKind", "asset") +
                             this.EncodePayloadPair("textPayload", payload == null ? "" : payload);
                this.DispatchCommand("commit_prop", enc);
            }
            return;
        }
        if (kind == "Asset") {
            this.DispatchCommand("open_asset", this.EncodePayloadPair("assetPath", payload));
        } else if (kind == "Entity") {
            this.SelectEntityFromOutliner(entityId);
        } else if (kind == "Cmd") {
            if (payload == "save_hotreload") { this.RequestSaveScript(); }
            else if (payload == "save_active_document") { this.RequestSaveActiveDocument(); }
            else if (payload == "new_scene") { this.OpenNewSceneModal(""); }
            else if (payload == "save_xaml") { this.RequestSaveXaml(); }
            else if (payload == "save_all") { this.RequestSaveAll(); }
            else if (payload == "code_format") { this.RequestCodeFormat(); }
            else if (payload == "code_complete") { this.RequestCodeComplete(); }
            else if (payload == "open_build_publish_modal") { this.HostRequestOpenBuildPublishModal(); }
            else if (payload == "open_editor_preferences") { this.HostOpenEditorPreferences(); }
            else { this.DispatchCommand(payload, ""); }
        }
    }

    private string FindAssetThumbUri(string relPath) {
        if (relPath == null || relPath.Length == 0 || this._assetPaths == null || this._assetThumbUris == null) {
            return "";
        }
        int n = EditorMath.Mini(this._assetPaths.Length, this._assetThumbUris.Length);
        for (int i = 0; i < n; i += 1) {
            if (this._assetPaths[i] == relPath) {
                return this._assetThumbUris[i] == null ? "" : this._assetThumbUris[i];
            }
        }
        return "";
    }

    private string FindInspectorAssetFilterForProp(string propPath) {
        if (propPath == null || propPath.Length == 0 || this._inspectorSlotPaths == null || this._inspectorSlotFilters == null) {
            return "";
        }
        int n = EditorMath.Mini(this._inspectorSlotPaths.Length, this._inspectorSlotFilters.Length);
        for (int i = 0; i < n; i += 1) {
            if (this._inspectorSlotPaths[i] == propPath) {
                return this._inspectorSlotFilters[i] == null ? "" : this._inspectorSlotFilters[i];
            }
        }
        return "";
    }

    private void ShowEmptyReferencePickResults() {
        if (this._qoMatchKinds.Length != 0) { return; }
        var empty = new TextBlock(this.BpLoc("NoCompatibleAssets", "No compatible references found.", "未找到匹配的引用。"));
        this.BindThemeForeground(empty, "Theme.TextMuted");
        this.QuickOpenResultsList.AddChild(empty);
    }

    private bool MatchesAssetFilterCsv(string path, string kind, string filterCsv) {
        if (filterCsv == null || filterCsv.Length == 0) { return true; }
        if (path == null) { return false; }
        string low = path.ToLower();
        string[] exts = filterCsv.ToLower().Split(",");
        for (int i = 0; i < exts.Length; i += 1) {
            string tok = exts[i].Trim();
            if (tok.Length > 0 && low.EndsWith(tok)) { return true; }
        }
        if (kind == "Tex" && (filterCsv.ToLower().Contains(".png") || filterCsv.ToLower().Contains(".jpg"))) {
            return true;
        }
        return false;
    }

    private void AddQuickOpenRow(string kind, string label, string payload, int entityId, string tagColor) {
        if (this._qoMatchKinds.Length >= 48) { return; }
        var self = this;
        string capKind = kind;
        string capPayload = payload;
        int capEid = entityId;
        this._qoMatchKinds.Push(kind);
        this._qoMatchPayloads.Push(payload);
        this._qoMatchEntityIds.Push(entityId);

        string thumbUri = (kind == "Asset") ? this.FindAssetThumbUri(payload) : "";
        var btn = new Button();
        btn.FontSize = 11.5f;
        btn.Height = thumbUri.Length > 0 ? 36.0f : 24.0f;
        btn.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        btn.HorizontalAlignment = HorizontalAlignment.Stretch;
        btn.HorizontalContentAlignment = HorizontalAlignment.Left;
        this.BindThemeBackground(btn, "Theme.BgInput");
        this.BindThemeBorder(btn, "Theme.BorderSubtle");
        this.ApplyColorOrThemeFg(btn, tagColor);
        this.MarkButtonLocalChrome(btn);
        if (thumbUri.Length > 0) {
            var rowGrid = new Grid();
            rowGrid.SetColumnDefinitions("30,*");
            rowGrid.ColumnSpacing = 8.0f;
            rowGrid.VerticalAlignment = VerticalAlignment.Center;

            var thumbBox = new Border();
            thumbBox.Width = 28.0f;
            thumbBox.Height = 28.0f;
            thumbBox.CornerRadius = new CornerRadius(3.0f);
            thumbBox.BorderThickness = new Thickness(1.0f);
            thumbBox.ClipToBounds = true;
            this.BindThemeBackground(thumbBox, "Theme.BgCanvas");
            this.BindThemeBorder(thumbBox, "Theme.Border");
            var thumbImg = new Image();
            thumbImg.FlowDirection = "LeftToRight";
            thumbImg.Source = thumbUri;
            thumbImg.Width = 26.0f;
            thumbImg.Height = 26.0f;
            thumbImg.Stretch = Stretch.Uniform;
            thumbImg.HorizontalAlignment = HorizontalAlignment.Center;
            thumbImg.VerticalAlignment = VerticalAlignment.Center;
            thumbBox.Child = thumbImg;
            UIElement.SetGridColumn(thumbBox, 0);

            var txtLbl = new TextBlock("[" + kind + "] " + label);
            txtLbl.FontSize = 11.5f;
            txtLbl.TextTrimming = TextTrimming.CharacterEllipsis;
            txtLbl.VerticalAlignment = VerticalAlignment.Center;
            this.ApplyColorOrThemeFg(txtLbl, tagColor);
            UIElement.SetGridColumn(txtLbl, 1);

            rowGrid.AddChild(thumbBox);
            rowGrid.AddChild(txtLbl);
            btn.SetContent(rowGrid);
        } else {
            btn.SetContent("[" + kind + "] " + label);
        }
        btn.Click += (object s, RoutedEventArgs e) => {
            self.ExecuteQuickOpenItem(capKind, capPayload, capEid);
        };
        this.QuickOpenResultsList.AddChild(btn);
    }

    private bool MatchesMaterialQuickOpenSlot(string path, string kind, string slotName) {
        if (path == null) { return false; }
        string low = path.ToLower();
        if (slotName == "custom_shader_graph") {
            return low.EndsWith(".agraph");
        }
        if (slotName == "base_color_tex" || slotName == "albedo_tex" ||
            slotName == "normal_tex" || slotName == "metallic_roughness_tex" ||
            slotName == "emissive_tex") {
            return kind == "Tex" || low.EndsWith(".png") || low.EndsWith(".jpg") ||
                   low.EndsWith(".jpeg") || low.EndsWith(".bmp") || low.EndsWith(".tga");
        }
        return false;
    }

    public void RebuildQuickOpenResults() {
        if (this.QuickOpenResultsList == null) { return; }
        this.ClearPanelChildrenSafely(this.QuickOpenResultsList);
        this._qoMatchKinds = new string[0];
        this._qoMatchPayloads = new string[0];
        this._qoMatchEntityIds = new int[0];

        string raw = (this.QuickOpenSearchBox != null && this.QuickOpenSearchBox.Text != null) ? this.QuickOpenSearchBox.Text.Trim() : "";
        bool cmdOnly = this._quickOpenCommandOnly;
        bool projectPick = this._pendingProjectAssetPick != null && this._pendingProjectAssetPick.Length > 0;
        bool picking = projectPick ||
            (this._pendingAssetPickPropPath != null && this._pendingAssetPickPropPath.Length > 0) ||
            (this._pendingEntityPickPropPath != null && this._pendingEntityPickPropPath.Length > 0);
        if (!picking && raw.StartsWith(">")) {
            cmdOnly = true;
            raw = raw.Substring(1).Trim();
        }
        string q = raw.ToLower();
        bool entPickMode = !cmdOnly && this._pendingEntityPickPropPath != null && this._pendingEntityPickPropPath.Length > 0;
        if (entPickMode) {
            if (q.Length == 0 || "none".Contains(q) || "clear".Contains(q)) {
                this.AddQuickOpenRow("Entity", this.BpLoc("LblClearEntityRef", "None (Clear Reference)", "无（清空实体引用）"), "", 0, "Theme.TextMuted");
            }
            for (int i = 0; i < this._outlinerIds.Length; i += 1) {
                int eid = this._outlinerIds[i];
                string nm = this._outlinerNames[i];
                string idStr = "#" + EditorMath.IntToStr(eid);
                if (q.Length == 0 || nm.ToLower().Contains(q) || idStr.Contains(q)) {
                    this.AddQuickOpenRow("Entity", idStr + "  " + nm, nm, eid, "Theme.AccentHover");
                }
            }
            return;
        }
        if (projectPick) {
            bool scene = this._pendingProjectAssetPick == "scene";
            for (int i = 0; i < this._assetPaths.Length; i += 1) {
                string path = this._assetPaths[i];
                string low = path.ToLower();
                bool match = scene ? (low.EndsWith(".ascene") && !low.StartsWith("prefabs/")) : low.EndsWith(".xaml");
                if (match && (q.Length == 0 || low.Contains(q))) {
                    this.AddQuickOpenRow("Asset", path, path, 0, "Theme.AccentHover");
                }
            }
            if (!scene && (q.Length == 0 || "none".Contains(q) || "clear".Contains(q))) {
                this.AddQuickOpenRow("Asset", this.BpLoc("LblClearAssetRef", "None (Clear Asset)", "无（清除资源）"), "", 0, "Theme.TextMuted");
            }
            this.ShowEmptyReferencePickResults();
            return;
        }
        bool matPickMode = !cmdOnly && this._pendingAssetPickPropPath != null && this._pendingAssetPickPropPath.StartsWith("material:");
        bool tmPickMode = !cmdOnly && this._pendingAssetPickPropPath == "tilemap:tileset";
        bool inspAssetPickMode = !cmdOnly && !matPickMode && !tmPickMode && this._pendingAssetPickPropPath != null && this._pendingAssetPickPropPath.Length > 0;
        string matPickSlot = matPickMode ? this._pendingAssetPickPropPath.Substring(9) : (tmPickMode ? "base_color_tex" : "");
        string inspAssetFilter = inspAssetPickMode ? this.FindInspectorAssetFilterForProp(this._pendingAssetPickPropPath) : "";

        if (!cmdOnly) {
            if (inspAssetPickMode && (q.Length == 0 || "none".Contains(q) || "clear".Contains(q))) {
                this.AddQuickOpenRow("Asset", this.BpLoc("LblClearAssetRef", "None (Clear Asset)", "无（清空资源）"), "", 0, "Theme.TextMuted");
            }
            for (int i = 0; i < this._assetPaths.Length; i += 1) {
                string p = this._assetPaths[i];
                string k = this._assetKinds[i];
                if ((matPickMode || tmPickMode) &&
                    !(tmPickMode && p.ToLower().EndsWith(".atileset")) &&
                    !this.MatchesMaterialQuickOpenSlot(p, k, matPickSlot)) {
                    continue;
                }
                if (inspAssetPickMode && inspAssetFilter.Length > 0 && !this.MatchesAssetFilterCsv(p, k, inspAssetFilter)) {
                    continue;
                }
                if (q.Length == 0 || p.ToLower().Contains(q) || k.ToLower().Contains(q)) {
                    this.AddQuickOpenRow("Asset", p + " (" + k + ")", p, 0, "Theme.AccentHover");
                }
            }
            if (!matPickMode && !tmPickMode && !inspAssetPickMode) {
                for (int i = 0; i < this._outlinerIds.Length; i += 1) {
                    string nm = this._outlinerNames[i];
                    if (q.Length == 0 || nm.ToLower().Contains(q)) {
                        this.AddQuickOpenRow("Entity", nm, nm, this._outlinerIds[i], "Theme.Success");
                    }
                }
            }
        }
        if (matPickMode || tmPickMode || inspAssetPickMode) {
            this.ShowEmptyReferencePickResults();
            return;
        }

        string[] cmdIds = new string[43];
        string[] cmdLabels = new string[43];
        cmdIds[0] = "save_active_document"; cmdLabels[0] = "File: Save Active Document";
        cmdIds[1] = "save_all"; cmdLabels[1] = "File: Save All";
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
        cmdIds[28] = "layout_preset_default"; cmdLabels[28] = "Window: Layout Preset -> Default";
        cmdIds[29] = "layout_preset_2d"; cmdLabels[29] = "Window: Layout Preset -> 2D";
        cmdIds[30] = "layout_preset_animation"; cmdLabels[30] = "Window: Layout Preset -> Animation";
        cmdIds[31] = "layout_preset_scripting"; cmdLabels[31] = "Window: Layout Preset -> Scripting";
        cmdIds[32] = "layout_preset_tall"; cmdLabels[32] = "Window: Layout Preset -> Tall";
        cmdIds[33] = "theme_dark_slate"; cmdLabels[33] = "Window: Theme -> Dark Slate";
        cmdIds[34] = "theme_midnight"; cmdLabels[34] = "Window: Theme -> Midnight";
        cmdIds[35] = "theme_light"; cmdLabels[35] = "Window: Theme -> Light";
        cmdIds[36] = "theme_high_contrast"; cmdLabels[36] = "Window: Theme -> High Contrast";
        cmdIds[37] = "redock_all_panes"; cmdLabels[37] = "Window: Redock All Torn-Off Panes";
        cmdIds[38] = "open_build_publish_modal"; cmdLabels[38] = "Build: Open Build & Publish Center...";
        cmdIds[39] = "layout_preset_ui"; cmdLabels[39] = "Window: Layout Preset -> UI Layout";
        cmdIds[40] = "create_point_light_2d"; cmdLabels[40] = "Entity: Create 2D Point Light";
        cmdIds[41] = "create_particle_2d"; cmdLabels[41] = "Entity: Create 2D Particle Emitter";
        cmdIds[42] = "open_editor_preferences"; cmdLabels[42] = "Edit: Editor Preferences... (Ctrl+Alt+S)";

        for (int i = 0; i < cmdIds.Length; i += 1) {
            if (q.Length == 0 || cmdLabels[i].ToLower().Contains(q) || cmdIds[i].Contains(q)) {
                this.AddQuickOpenRow("Cmd", cmdLabels[i], cmdIds[i], 0, "Theme.Warning");
            }
        }
        if (this._pluginMenuPaths != null) {
            for (int i = 0; i < this._pluginMenuPaths.Length; i += 1) {
                string mp = this._pluginMenuPaths[i];
                if (q.Length == 0 || mp.ToLower().Contains(q)) {
                    this.AddQuickOpenRow("Cmd", "Plugin: " + mp, "plugin_run:" + mp, 0, "Theme.Purple");
                }
            }
        }
    }

    public TextBox HubOpenPathBox;
    private bool _hubStartup = false;
    private int _hubCreatePage = 0; // 0 entry choices, 1 templates, 2 name/location
    internal string _hubCreateKind = "";
    private TextBlock _hubSubtitle;
    private TextBlock _hubCreateHeader;
    private TextBlock _hubOpenHeader;
    private TextBlock _hubRecentHeader;
    private TextBlock _hubCreateNameLabel;
    private TextBlock _hubCreateFolderLabel;
    private TextBlock _hubCreateFolderHelp;
    private Border _hubStatusBanner;
    private TextBlock _hubStatusText;
    private StackPanel _hubChoices;
    private StackPanel _hubTemplates;
    private StackPanel _hubCreateForm;
    private Button _hubClose;
    private Button _hubBack;
    private Button _hubBlank2D;
    private Button _hubBlank3D;
    private Button _hubFromTemplate;
    private Button _hubTemplate2D;
    private Button _hubTemplate3D;
    private Button _hubTemplateUi;
    private Button _hubBrowseCreate;
    private Button _hubCreateConfirm;
    private Button _hubOpenTyped;
    private Button _hubBrowseOpen;

    private StackPanel HubColumn(float spacing) {
        var panel = new StackPanel();
        panel.Orientation = Orientation.Vertical;
        panel.Spacing = spacing;
        return panel;
    }

    private TextBlock HubText(string text, float size, string brush, string weight) {
        var label = new TextBlock(text);
        label.FontSize = size;
        label.FontWeight = weight;
        this.BindThemeForeground(label, brush);
        return label;
    }

    private Button HubButton(float height, string bg, string fg) {
        var btn = this.MakeMiniButton("", "", bg, fg, "");
        btn.Height = height;
        btn.Padding = new Thickness(10.0f, 4.0f, 10.0f, 4.0f);
        btn.HorizontalAlignment = HorizontalAlignment.Stretch;
        btn.HorizontalContentAlignment = HorizontalAlignment.Left;
        return btn;
    }

    private void HubTile(Button btn, string icon, string title, string description) {
        var row = new Grid();
        row.SetColumnDefinitions("Auto,*");
        row.ColumnSpacing = 10.0f;
        row.IsHitTestVisible = false;
        var iconBox = new Border();
        iconBox.Width = 32.0f;
        iconBox.Height = 32.0f;
        iconBox.CornerRadius = new CornerRadius(6.0f);
        this.BindThemeBackground(iconBox, "Theme.AccentSubtle");
        var glyph = this.MakeVectorIcon(icon, 16.0f, "Theme.AccentHover");
        glyph.HorizontalAlignment = HorizontalAlignment.Center;
        glyph.VerticalAlignment = VerticalAlignment.Center;
        iconBox.Child = glyph;
        UIElement.SetGridColumn(iconBox, 0);
        var labels = this.HubColumn(2.0f);
        var titleText = this.HubText(title, 13.0f, "Theme.TextPrimary", "SemiBold");
        var helpText = this.HubText(description, 11.0f, "Theme.TextSecondary", "Normal");
        titleText.TextTrimming = TextTrimming.CharacterEllipsis;
        helpText.TextTrimming = TextTrimming.CharacterEllipsis;
        labels.AddChild(titleText);
        labels.AddChild(helpText);
        UIElement.SetGridColumn(labels, 1);
        row.AddChild(iconBox);
        row.AddChild(labels);
        btn.SetContent(row);
        btn.SetToolTip(title + " · " + description);
    }

    private Border HubPanel(StackPanel child) {
        var box = new Border();
        this.BindThemeBackground(box, "Theme.BgPanel");
        this.BindThemeBorder(box, "Theme.Border");
        box.BorderThickness = new Thickness(1.0f);
        box.CornerRadius = new CornerRadius(9.0f);
        box.Padding = new Thickness(14.0f);
        box.Child = child;
        return box;
    }

    private void BuildProjectHubModal() {
        var self = this;
        this.ProjectHubPopup = this.MakeModalPopupCompatShim();
        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.Border");
        card.BorderThickness = new Thickness(1.0f);
        card.CornerRadius = new CornerRadius(12.0f);
        card.Padding = new Thickness(24.0f);
        card.Width = 816.0f;
        card.MaxWidth = 816.0f;

        var layout = this.HubColumn(18.0f);
        var header = new Grid();
        header.SetColumnDefinitions("*,Auto");
        var identity = this.HubColumn(5.0f);
        identity.AddChild(this.HubText("AeroStudio", 28.0f, "Theme.TextPrimary", "Bold"));
        this._hubSubtitle = this.HubText("", 12.0f, "Theme.TextSecondary", "Normal");
        this._hubSubtitle.TextTrimming = TextTrimming.CharacterEllipsis;
        identity.AddChild(this._hubSubtitle);
        header.AddChild(identity);
        this._hubClose = this.MakeIconCloseButton(this.LocText("BtnClose", "Close (Esc)"));
        this._hubClose.VerticalAlignment = VerticalAlignment.Top;
        this._hubClose.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectHub(); };
        UIElement.SetGridColumn(this._hubClose, 1);
        header.AddChild(this._hubClose);
        layout.AddChild(header);

        var columns = new Grid();
        columns.SetColumnDefinitions("*,*");
        columns.ColumnSpacing = 14.0f;
        var create = this.HubColumn(10.0f);
        this._hubCreateHeader = this.HubText("", 16.0f, "Theme.TextPrimary", "SemiBold");
        this._hubCreateHeader.TextTrimming = TextTrimming.CharacterEllipsis;
        create.AddChild(this._hubCreateHeader);

        this._hubChoices = this.HubColumn(8.0f);
        this._hubBlank2D = this.HubButton(56.0f, "Theme.BgInput", "Theme.TextPrimary");
        this._hubBlank3D = this.HubButton(56.0f, "Theme.BgInput", "Theme.TextPrimary");
        this._hubFromTemplate = this.HubButton(56.0f, "Theme.BgInput", "Theme.TextPrimary");
        this._hubBlank2D.Click += (object s, RoutedEventArgs e) => { self.ChooseHubCreate("hub_create_blank"); };
        this._hubBlank3D.Click += (object s, RoutedEventArgs e) => { self.ChooseHubCreate("hub_create_blank3d"); };
        this._hubFromTemplate.Click += (object s, RoutedEventArgs e) => { self.ShowHubCreatePage(1); };
        this._hubChoices.AddChild(this._hubBlank2D);
        this._hubChoices.AddChild(this._hubBlank3D);
        this._hubChoices.AddChild(this._hubFromTemplate);
        create.AddChild(this._hubChoices);

        this._hubTemplates = this.HubColumn(8.0f);
        this._hubTemplate2D = this.HubButton(48.0f, "Theme.BgInput", "Theme.TextPrimary");
        this._hubTemplate3D = this.HubButton(48.0f, "Theme.BgInput", "Theme.TextPrimary");
        this._hubTemplateUi = this.HubButton(48.0f, "Theme.BgInput", "Theme.TextPrimary");
        this._hubTemplate2D.Click += (object s, RoutedEventArgs e) => { self.ChooseHubCreate("hub_create_platformer2d"); };
        this._hubTemplate3D.Click += (object s, RoutedEventArgs e) => { self.ChooseHubCreate("hub_create_action3d"); };
        this._hubTemplateUi.Click += (object s, RoutedEventArgs e) => { self.ChooseHubCreate("hub_create_uiapp"); };
        this._hubTemplates.AddChild(this._hubTemplate2D);
        this._hubTemplates.AddChild(this._hubTemplate3D);
        this._hubTemplates.AddChild(this._hubTemplateUi);
        create.AddChild(this._hubTemplates);

        this._hubCreateForm = this.HubColumn(7.0f);
        this._hubCreateNameLabel = this.HubText("", 12.0f, "Theme.TextPrimary", "SemiBold");
        this.HubProjectNameBox = new TextBox();
        this.StyleStudioTextBox(this.HubProjectNameBox);
        this.HubProjectNameBox.Height = 30.0f;
        this._hubCreateForm.AddChild(this._hubCreateNameLabel);
        this._hubCreateForm.AddChild(this.HubProjectNameBox);
        this._hubCreateFolderLabel = this.HubText("", 12.0f, "Theme.TextPrimary", "SemiBold");
        this._hubCreateForm.AddChild(this._hubCreateFolderLabel);

        var folderRow = new Grid();
        folderRow.SetColumnDefinitions("*,Auto");
        folderRow.ColumnSpacing = 6.0f;
        this.HubProjectDirBox = new TextBox();
        this.StyleStudioTextBox(this.HubProjectDirBox);
        this.HubProjectDirBox.FlowDirection = "LeftToRight";
        this.HubProjectDirBox.Height = 30.0f;
        folderRow.AddChild(this.HubProjectDirBox);
        this._hubBrowseCreate = this.HubButton(30.0f, "Theme.BgInput", "Theme.TextPrimary");
        this._hubBrowseCreate.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("hub_browse_create_folder", ""); };
        UIElement.SetGridColumn(this._hubBrowseCreate, 1);
        folderRow.AddChild(this._hubBrowseCreate);
        this._hubCreateForm.AddChild(folderRow);

        this._hubCreateFolderHelp = this.HubText("", 11.0f, "Theme.TextSecondary", "Normal");
        this._hubCreateFolderHelp.TextWrapping = TextWrapping.Wrap;
        this._hubCreateForm.AddChild(this._hubCreateFolderHelp);
        this._hubCreateConfirm = this.HubButton(34.0f, "Theme.Accent", "Theme.TextOnAccent");
        this._hubCreateConfirm.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate(self._hubCreateKind); };
        this._hubCreateForm.AddChild(this._hubCreateConfirm);
        create.AddChild(this._hubCreateForm);
        this._hubBack = this.HubButton(28.0f, "Theme.BgPanel", "Theme.TextSecondary");
        this._hubBack.Click += (object s, RoutedEventArgs e) => { self.BackProjectHubCreate(); };
        create.AddChild(this._hubBack);

        var open = this.HubColumn(10.0f);
        this._hubOpenHeader = this.HubText("", 16.0f, "Theme.TextPrimary", "SemiBold");
        open.AddChild(this._hubOpenHeader);
        this._hubBrowseOpen = this.HubButton(38.0f, "Theme.Accent", "Theme.TextOnAccent");
        this._hubBrowseOpen.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("hub_browse_folder", ""); };
        open.AddChild(this._hubBrowseOpen);

        var pathRow = new Grid();
        pathRow.SetColumnDefinitions("*,Auto");
        pathRow.ColumnSpacing = 6.0f;
        this.HubOpenPathBox = new TextBox();
        this.StyleStudioTextBox(this.HubOpenPathBox);
        this.HubOpenPathBox.FlowDirection = "LeftToRight";
        this.HubOpenPathBox.Height = 30.0f;
        this.HubOpenPathBox.KeyDown += (object s, KeyEventArgs e) => {
            if (e.Key == KeyCode.Enter) { self.OpenHubTypedPath(); e.Handled = true; }
        };
        pathRow.AddChild(this.HubOpenPathBox);
        this._hubOpenTyped = this.HubButton(30.0f, "Theme.BgInput", "Theme.TextPrimary");
        this._hubOpenTyped.Click += (object s, RoutedEventArgs e) => { self.OpenHubTypedPath(); };
        UIElement.SetGridColumn(this._hubOpenTyped, 1);
        pathRow.AddChild(this._hubOpenTyped);
        open.AddChild(pathRow);
        this._hubRecentHeader = this.HubText("", 12.0f, "Theme.TextSecondary", "SemiBold");
        this._hubRecentHeader.Margin = new Thickness(0.0f, 5.0f, 0.0f, 0.0f);
        open.AddChild(this._hubRecentHeader);

        var recentScroll = new ScrollViewer();
        recentScroll.MaxHeight = 174.0f;
        this.ProjectHubRecentList = this.HubColumn(6.0f);
        recentScroll.Content = this.ProjectHubRecentList;
        open.AddChild(recentScroll);

        var createCard = this.HubPanel(create);
        var openCard = this.HubPanel(open);
        UIElement.SetGridColumn(createCard, 0);
        UIElement.SetGridColumn(openCard, 1);
        columns.AddChild(createCard);
        columns.AddChild(openCard);
        layout.AddChild(columns);

        this._hubStatusBanner = new Border();
        this._hubStatusBanner.CornerRadius = new CornerRadius(6.0f);
        this._hubStatusBanner.BorderThickness = new Thickness(1.0f);
        this._hubStatusBanner.Padding = new Thickness(10.0f, 6.0f, 10.0f, 6.0f);
        this._hubStatusBanner.Visibility = Visibility.Collapsed;
        this.BindThemeBackground(this._hubStatusBanner, "Theme.BgInput");
        this._hubStatusText = this.HubText("", 12.0f, "Theme.TextSecondary", "Normal");
        this._hubStatusText.TextWrapping = TextWrapping.Wrap;
        this._hubStatusBanner.Child = this._hubStatusText;
        layout.AddChild(this._hubStatusBanner);

        var scroll = new ScrollViewer();
        scroll.Content = layout;
        card.Child = scroll;
        this._projectHubModalCard = card;
        this.ShowHubCreatePage(0);
        this.ApplyLocalizedProjectHubUi();
    }

    private string HubCreateKindLabel() {
        if (this._hubCreateKind == "hub_create_blank") { return this.LocText("HubBlank2D", "Blank 2D"); }
        if (this._hubCreateKind == "hub_create_blank3d") { return this.LocText("HubBlank3D", "Blank 3D"); }
        if (this._hubCreateKind == "hub_create_platformer2d") { return this.LocText("HubTpl2D", "Platformer 2D"); }
        if (this._hubCreateKind == "hub_create_action3d") { return this.LocText("HubTpl3D", "Action 3D"); }
        return this.LocText("HubTplUi", "UI App");
    }

    internal void ShowHubCreatePage(int page) {
        this._hubCreatePage = page;
        if (this._hubChoices == null || this._hubTemplates == null || this._hubCreateForm == null) { return; }
        this._hubChoices.Visibility = page == 0 ? Visibility.Visible : Visibility.Collapsed;
        this._hubTemplates.Visibility = page == 1 ? Visibility.Visible : Visibility.Collapsed;
        this._hubCreateForm.Visibility = page == 2 ? Visibility.Visible : Visibility.Collapsed;
        this._hubBack.Visibility = page == 0 ? Visibility.Collapsed : Visibility.Visible;
        this._hubCreateHeader.Text = page == 0 ? this.LocText("HubNewAction", "Create")
            : (page == 1 ? this.LocText("HubFromTemplate", "From template") : this.HubCreateKindLabel());
        this.HostSetProjectHubStatus(true, "");
    }

    internal void ChooseHubCreate(string cmd) {
        this._hubCreateKind = cmd;
        this.ShowHubCreatePage(2);
        this.HubProjectNameBox.Focus();
    }

    internal void BackProjectHubCreate() {
        bool templateKind = this._hubCreateKind != "hub_create_blank" && this._hubCreateKind != "hub_create_blank3d";
        this.ShowHubCreatePage(this._hubCreatePage == 2 && templateKind ? 1 : 0);
        if (this._hubCreatePage == 1) { this._hubTemplate2D.Focus(); }
        else { this._hubBlank2D.Focus(); }
    }

    internal void OpenHubTypedPath() {
        string path = this.HubOpenPathBox.Text == null ? "" : this.HubOpenPathBox.Text.Trim();
        if (path.Length > 0) { this.DispatchCommand("hub_open_folder", this.EncodePayloadPair("projectDir", path)); }
        else { this.HubOpenPathBox.Focus(); }
    }

    internal void ApplyLocalizedProjectHubUi() {
        if (this._hubSubtitle == null) { return; }
        this._hubSubtitle.Text = this.LocText("HubIntro", "Create a project or open one to continue.");
        this._hubOpenHeader.Text = this.LocText("HubOpenAction", "Open");
        this._hubRecentHeader.Text = this.LocText("HubRecentsHdr", "Recent Projects");
        this._hubCreateNameLabel.Text = this.LocText("HubFieldName", "Project name");
        this._hubCreateFolderLabel.Text = this.LocText("HubFieldFolder", "Project folder");
        this._hubCreateFolderHelp.Text = this.LocText("HubFolderHelp", "Choose an empty folder or enter a new folder path.");
        this.HubOpenPathBox.PlaceholderText = this.LocText("HubPathCompact", "Project folder or .aeroproj");
        this.HubProjectNameBox.PlaceholderText = "MyAeroGame";
        this.HubProjectDirBox.PlaceholderText = this.LocText("HubFieldFolder", "Project folder");
        this._hubOpenTyped.SetContent(this.LocText("BtnOpen", "Open"));
        this._hubBrowseCreate.SetContent(this.LocText("HubBtnBrowse", "Browse..."));
        this._hubBack.SetContent(this.LocText("HubBack", "Back"));
        this.SetIconChipContent(this._hubBrowseOpen, "folder_open", this.LocText("HubOpenDirectory", "Open from folder"), "Theme.TextOnAccent", "Theme.TextOnAccent", 13.0f);
        this.SetIconChipContent(this._hubCreateConfirm, "add", this.LocText("HubBtnCreate", "Create Project"), "Theme.TextOnAccent", "Theme.TextOnAccent", 12.0f);
        this.HubTile(this._hubBlank2D, "sprite", this.LocText("HubBlank2D", "Blank 2D"), this.LocText("HubBlank2DHelp", "An empty 2D scene"));
        this.HubTile(this._hubBlank3D, "cube", this.LocText("HubBlank3D", "Blank 3D"), this.LocText("HubBlank3DHelp", "An empty 3D scene"));
        this.HubTile(this._hubFromTemplate, "template", this.LocText("HubFromTemplate", "From template"), this.LocText("HubTemplateHelp", "2D, 3D and UI starters"));
        this.HubTile(this._hubTemplate2D, "sprite", this.LocText("HubTpl2D", "Platformer 2D"), "2D");
        this.HubTile(this._hubTemplate3D, "cube", this.LocText("HubTpl3D", "Action 3D"), "3D");
        this.HubTile(this._hubTemplateUi, "layout_grid", this.LocText("HubTplUi", "UI App"), "XAML");
        this.ShowHubCreatePage(this._hubCreatePage);
        this.HostCommitRecentProjects();
    }

    public void TriggerHubCreate(string cmd) {
        if (cmd == null || cmd.Length == 0 || this._hubCreatePage != 2) { return; }
        string name = this.HubProjectNameBox.Text == null ? "" : this.HubProjectNameBox.Text.Trim();
        string path = this.HubProjectDirBox.Text == null ? "" : this.HubProjectDirBox.Text.Trim();
        if (name.Length == 0 || path.Length == 0) {
            this.HostSetProjectHubStatus(false, this.LocText("HubMissingFields", "Enter the project name and folder."));
            if (name.Length == 0) { this.HubProjectNameBox.Focus(); }
            else { this.HubProjectDirBox.Focus(); }
            return;
        }
        this.DispatchCommand(cmd, this.EncodePayloadPair("projectName", name) + this.EncodePayloadPair("projectDir", path));
    }

    public void HostSetNewProjectFolder(string dir) {
        if (this.HubProjectDirBox != null) { this.HubProjectDirBox.Text = dir == null ? "" : dir; }
    }

    public TextBox ProjSettingsStartupXamlBox;
    public TextBox ProjSettingsNewActionBox;
    public TextBox ProjSettingsNewKeyBox;
    public Button ProjSettingsAddBindingBtn;
    internal string _projSettingsRenderMode = "3D";
    internal string _projSettingsPhysics2D = "Deterministic";
    internal string _projSettingsPhysics3D = "Deterministic";
    internal string _projSettingsStartupXaml = "";
    internal TextBlock _lblProjHeader;
    internal TextBlock _lblProjName;
    internal TextBlock _lblProjStartupScene;
    internal TextBlock _lblProjStartupXaml;
    internal TextBlock _lblProjRenderMode;
    internal TextBlock _lblProjPhysics2D;
    internal TextBlock _lblProjPhysics3D;
    internal TextBlock _lblProjInputHdr;
    internal TextBlock _lblProjPhysicsHdr;
    internal Button _btnProjRender2D;
    internal Button _btnProjRender3D;
    internal Button _btnProjPhysDet;
    internal Button _btnProjPhysBox2D;
    internal Button _btnProjPhys3DDet;
    internal Button _btnProjPhys3DJolt;
    internal Button _btnProjSaveSettings;
    internal Button _btnProjCloseSettings;
    internal int _projInputBindingCount = 0;
    internal string[] _projPhysLayerNames = new string[0];
    internal Dictionary<int, bool> _projPhysPairCollide;

    private void BuildProjectSettingsModal() {
        var self = this;
        this._projSettingsRenderMode = "3D";
        this._projSettingsPhysics2D = "Deterministic";
        this._projSettingsPhysics3D = "Deterministic";
        this._projSettingsStartupXaml = "";
        this._projInputBindingCount = 0;
        this._projPhysLayerNames = new string[0];
        this._projPhysPairCollide = new Dictionary<int, bool>();
        this.ProjectSettingsPopup = this.MakeModalPopupCompatShim();

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.BorderFocus");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(16.0f);
        card.Width = 650.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("26,Auto,210,30");
        layout.RowSpacing = 8.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("Auto,*,Auto");
        hdrRow.ColumnSpacing = 8.0f;
        UIElement.SetGridRow(hdrRow, 0);
        Path setIcon = this.MakeVectorIcon("wrench", 15.0f, "Theme.AccentHover");
        UIElement.SetGridColumn(setIcon, 0);
        this._lblProjHeader = new TextBlock(this.LocText("ProjectSettingsTitle", "Project Settings"));
        this._lblProjHeader.FontSize = 14.0f;
        this._lblProjHeader.FontWeight = "Bold";
        this.BindThemeForeground(this._lblProjHeader, "Theme.TextPrimary");
        this._lblProjHeader.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._lblProjHeader, 1);
        var closeBtn = this.MakeIconCloseButton(this.LocText("BtnClose", "Close (Esc)"));
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectSettings(); };
        UIElement.SetGridColumn(closeBtn, 2);
        hdrRow.AddChild(setIcon);
        hdrRow.AddChild(this._lblProjHeader);
        hdrRow.AddChild(closeBtn);

        var genStack = new StackPanel();
        genStack.Orientation = Orientation.Vertical;
        genStack.Spacing = 5.0f;
        UIElement.SetGridRow(genStack, 1);

        var r1 = new StackPanel();
        r1.Orientation = Orientation.Horizontal;
        r1.Spacing = 8.0f;
        this._lblProjName = new TextBlock(this.LocText("LblProjName", "Project Name:"));
        this._lblProjName.FontSize = 11.5f;
        this._lblProjName.Width = 126.0f;
        this.BindThemeForeground(this._lblProjName, "Theme.TextSecondary");
        this._lblProjName.VerticalAlignment = VerticalAlignment.Center;
        this.ProjSettingsNameBox = new TextBox();
        this.StyleStudioTextBox(this.ProjSettingsNameBox);
        this.ProjSettingsNameBox.Width = 240.0f;
        this.ProjSettingsNameBox.Height = 24.0f;
        this.ProjSettingsNameBox.FontSize = 11.5f;
        r1.AddChild(this._lblProjName);
        r1.AddChild(this.ProjSettingsNameBox);

        var r2 = new StackPanel();
        r2.Orientation = Orientation.Horizontal;
        r2.Spacing = 8.0f;
        this._lblProjStartupScene = new TextBlock(this.LocText("LblProjStartupScene", "Startup Scene:"));
        this._lblProjStartupScene.FontSize = 11.5f;
        this._lblProjStartupScene.Width = 126.0f;
        this.BindThemeForeground(this._lblProjStartupScene, "Theme.TextSecondary");
        this._lblProjStartupScene.VerticalAlignment = VerticalAlignment.Center;
        this.ProjSettingsStartupSceneBox = new TextBox();
        this.StyleStudioTextBox(this.ProjSettingsStartupSceneBox);
        this.ProjSettingsStartupSceneBox.Width = 256.0f;
        this.ProjSettingsStartupSceneBox.Height = 24.0f;
        this.ProjSettingsStartupSceneBox.FontSize = 11.5f;
        r2.AddChild(this._lblProjStartupScene);
        r2.AddChild(this.ProjSettingsStartupSceneBox);
        var pickScene = this.MakeMiniButton(this.BpLoc("BtnPickReference", "Pick...", "选择…"), "", "Theme.BgInput", "Theme.TextSecondary", "");
        pickScene.Click += (object sender, RoutedEventArgs e) => { self.OpenProjectAssetPicker("scene"); };
        r2.AddChild(pickScene);

        var rXaml = new StackPanel();
        rXaml.Orientation = Orientation.Horizontal;
        rXaml.Spacing = 8.0f;
        this._lblProjStartupXaml = new TextBlock(this.LocText("LblProjStartupXaml", "Startup XAML HUD:"));
        this._lblProjStartupXaml.FontSize = 11.5f;
        this._lblProjStartupXaml.Width = 126.0f;
        this.BindThemeForeground(this._lblProjStartupXaml, "Theme.TextSecondary");
        this._lblProjStartupXaml.VerticalAlignment = VerticalAlignment.Center;
        this.ProjSettingsStartupXamlBox = new TextBox();
        this.StyleStudioTextBox(this.ProjSettingsStartupXamlBox);
        this.ProjSettingsStartupXamlBox.PlaceholderText = "ui/MainHud.xaml";
        this.ProjSettingsStartupXamlBox.Width = 256.0f;
        this.ProjSettingsStartupXamlBox.Height = 24.0f;
        this.ProjSettingsStartupXamlBox.FontSize = 11.5f;
        rXaml.AddChild(this._lblProjStartupXaml);
        rXaml.AddChild(this.ProjSettingsStartupXamlBox);
        var pickHud = this.MakeMiniButton(this.BpLoc("BtnPickReference", "Pick...", "选择…"), "", "Theme.BgInput", "Theme.TextSecondary", "");
        pickHud.Click += (object sender, RoutedEventArgs e) => { self.OpenProjectAssetPicker("xaml"); };
        rXaml.AddChild(pickHud);

        var rMode = new StackPanel();
        rMode.Orientation = Orientation.Horizontal;
        rMode.Spacing = 6.0f;
        this._lblProjRenderMode = new TextBlock(this.LocText("LblProjRenderMode", "Default Render Mode:"));
        this._lblProjRenderMode.FontSize = 11.5f;
        this._lblProjRenderMode.Width = 126.0f;
        this.BindThemeForeground(this._lblProjRenderMode, "Theme.TextSecondary");
        this._lblProjRenderMode.VerticalAlignment = VerticalAlignment.Center;

        this._btnProjRender2D = this.MakeTinyButton("2D", "Default 2D Orthographic Mode", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnProjRender2D.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsRenderMode = "2D";
            self.SyncProjectSettingsSelectorsVisual();
        };
        this._btnProjRender3D = this.MakeTinyButton("3D", "Default 3D Perspective Mode", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnProjRender3D.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsRenderMode = "3D";
            self.SyncProjectSettingsSelectorsVisual();
        };

        this._lblProjPhysics2D = new TextBlock(this.LocText("LblProjPhysics2D", "2D Physics:"));
        this._lblProjPhysics2D.FontSize = 11.5f;
        this._lblProjPhysics2D.Margin = new Thickness(12.0f, 0.0f, 0.0f, 0.0f);
        this.BindThemeForeground(this._lblProjPhysics2D, "Theme.TextSecondary");
        this._lblProjPhysics2D.VerticalAlignment = VerticalAlignment.Center;

        this._btnProjPhysDet = this.MakeTinyButton(this.LocText("BtnPhysDeterministic", "Deterministic"), this.LocText("TipProjPhys2DDet", "Built-in Deterministic 2D Physics"), "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnProjPhysDet.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsPhysics2D = "Deterministic";
            self.SyncProjectSettingsSelectorsVisual();
        };
        this._btnProjPhysBox2D = this.MakeTinyButton(this.LocText("BtnPhysBox2D", "Box2D"), this.LocText("TipProjPhysBox2D", "Box2D RigidBody Backend"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnProjPhysBox2D.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsPhysics2D = "Box2D";
            self.SyncProjectSettingsSelectorsVisual();
        };

        rMode.AddChild(this._lblProjRenderMode);
        rMode.AddChild(this._btnProjRender2D);
        rMode.AddChild(this._btnProjRender3D);
        rMode.AddChild(this._lblProjPhysics2D);
        rMode.AddChild(this._btnProjPhysDet);
        rMode.AddChild(this._btnProjPhysBox2D);

        var r3 = new StackPanel();
        r3.Orientation = Orientation.Horizontal;
        r3.Spacing = 6.0f;
        this._lblProjPhysics3D = new TextBlock(this.LocText("LblProjPhysics3D", "3D Physics:"));
        this._lblProjPhysics3D.FontSize = 11.5f;
        this._lblProjPhysics3D.Width = 126.0f;
        this.BindThemeForeground(this._lblProjPhysics3D, "Theme.TextSecondary");
        this._lblProjPhysics3D.VerticalAlignment = VerticalAlignment.Center;

        this._btnProjPhys3DDet = this.MakeTinyButton(this.LocText("BtnPhysDeterministic", "Deterministic"), this.LocText("TipProjPhys3DDet", "Built-in Deterministic 3D Physics"), "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnProjPhys3DDet.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsPhysics3D = "Deterministic";
            self.SyncProjectSettingsSelectorsVisual();
        };
        this._btnProjPhys3DJolt = this.MakeTinyButton(this.LocText("BtnPhysJolt", "Jolt"), this.LocText("TipProjPhys3DJolt", "Jolt 3D RigidBody & Character Physics Backend"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnProjPhys3DJolt.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsPhysics3D = "Jolt";
            self.SyncProjectSettingsSelectorsVisual();
        };

        this.ProjSettingsOfpaToggle = this.MakeMiniButton(this.LocText("BtnProjOfpaOff", "Text-OFPA Shards: OFF"), "Save Scenes as One-File-Per-Actor Shards (entities/<id>.aent)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.ProjSettingsOfpaToggle.Margin = new Thickness(12.0f, 0.0f, 0.0f, 0.0f);
        this.ProjSettingsOfpaToggle.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsOfpaEnabled = !self._projSettingsOfpaEnabled;
            self.UpdateOfpaToggleVisual();
        };
        r3.AddChild(this._lblProjPhysics3D);
        r3.AddChild(this._btnProjPhys3DDet);
        r3.AddChild(this._btnProjPhys3DJolt);
        r3.AddChild(this.ProjSettingsOfpaToggle);

        genStack.AddChild(r1);
        genStack.AddChild(r2);
        genStack.AddChild(rXaml);
        genStack.AddChild(rMode);
        genStack.AddChild(r3);

        var cols = new Grid();
        cols.SetColumnDefinitions("*,*");
        cols.ColumnSpacing = 8.0f;
        UIElement.SetGridRow(cols, 2);

        // Left Column: Interactive InputMap Bindings (+ Add + Remove)
        var inCard = new Border();
        this.BindThemeBackground(inCard, "Theme.BgPanel");
        this.BindThemeBorder(inCard, "Theme.Border");
        inCard.BorderThickness = new Thickness(1.0f);
        inCard.CornerRadius = new CornerRadius(4.0f);
        inCard.Padding = new Thickness(6.0f);
        UIElement.SetGridColumn(inCard, 0);

        var inGrid = new Grid();
        inGrid.SetRowDefinitions("Auto,Auto,*");
        inGrid.RowSpacing = 4.0f;

        this._lblProjInputHdr = new TextBlock(this.LocText("LblProjInputMap", "InputMap Bindings"));
        this._lblProjInputHdr.FontSize = 11.0f;
        this._lblProjInputHdr.FontWeight = "Bold";
        this.BindThemeForeground(this._lblProjInputHdr, "Theme.AccentHover");
        UIElement.SetGridRow(this._lblProjInputHdr, 0);

        var addBindRow = new Grid();
        addBindRow.SetColumnDefinitions("*,*,Auto");
        addBindRow.ColumnSpacing = 4.0f;
        UIElement.SetGridRow(addBindRow, 1);

        this.ProjSettingsNewActionBox = new TextBox();
        this.StyleStudioTextBox(this.ProjSettingsNewActionBox);
        this.ProjSettingsNewActionBox.PlaceholderText = this.LocText("HintProjInputAction", "Action (Dash)");
        this.ProjSettingsNewActionBox.Height = 22.0f;
        this.ProjSettingsNewActionBox.FontSize = 10.5f;
        UIElement.SetGridColumn(this.ProjSettingsNewActionBox, 0);

        this.ProjSettingsNewKeyBox = new TextBox();
        this.StyleStudioTextBox(this.ProjSettingsNewKeyBox);
        this.ProjSettingsNewKeyBox.PlaceholderText = this.LocText("HintProjInputKey", "Keys (Shift, K)");
        this.ProjSettingsNewKeyBox.Height = 22.0f;
        this.ProjSettingsNewKeyBox.FontSize = 10.5f;
        UIElement.SetGridColumn(this.ProjSettingsNewKeyBox, 1);

        this.ProjSettingsAddBindingBtn = this.MakeTinyButton(this.LocText("BtnProjAddBinding", "+ Add"), "Add Input Action Binding", "Theme.Accent", "Theme.TextOnAccent", "");
        this.ProjSettingsAddBindingBtn.Height = 22.0f;
        this.ProjSettingsAddBindingBtn.Click += (object s, RoutedEventArgs e) => {
            string act = self.ProjSettingsNewActionBox.Text == null ? "" : self.ProjSettingsNewActionBox.Text.Trim();
            string keys = self.ProjSettingsNewKeyBox.Text == null ? "" : self.ProjSettingsNewKeyBox.Text.Trim();
            if (act.Length > 0) {
                if (keys.Length == 0) { keys = "Space"; }
                string enc = self.EncodePayloadPair("newInputAction", act) +
                             self.EncodePayloadPair("newInputKeys", keys) +
                             self.EncodePayloadPair("extra.actionName", act) +
                             self.EncodePayloadPair("extra.keysCsv", keys);
                self.DispatchCommand("proj_add_input_binding", enc);
                self.ProjSettingsNewActionBox.Text = "";
                self.ProjSettingsNewKeyBox.Text = "";
            }
        };
        UIElement.SetGridColumn(this.ProjSettingsAddBindingBtn, 2);

        addBindRow.AddChild(this.ProjSettingsNewActionBox);
        addBindRow.AddChild(this.ProjSettingsNewKeyBox);
        addBindRow.AddChild(this.ProjSettingsAddBindingBtn);

        var inScroll = new ScrollViewer();
        UIElement.SetGridRow(inScroll, 2);
        this.ProjSettingsInputList = new StackPanel();
        this.ProjSettingsInputList.Orientation = Orientation.Vertical;
        this.ProjSettingsInputList.Spacing = 3.0f;
        inScroll.Content = this.ProjSettingsInputList;

        inGrid.AddChild(this._lblProjInputHdr);
        inGrid.AddChild(addBindRow);
        inGrid.AddChild(inScroll);
        inCard.Child = inGrid;

        // Right Column: Interactive Physics Layers & Collision Matrix Pairs
        var physCard = new Border();
        this.BindThemeBackground(physCard, "Theme.BgPanel");
        this.BindThemeBorder(physCard, "Theme.Border");
        physCard.BorderThickness = new Thickness(1.0f);
        physCard.CornerRadius = new CornerRadius(4.0f);
        physCard.Padding = new Thickness(6.0f);
        UIElement.SetGridColumn(physCard, 1);

        var physGrid = new Grid();
        physGrid.SetRowDefinitions("Auto,*");
        physGrid.RowSpacing = 4.0f;

        this._lblProjPhysicsHdr = new TextBlock(this.LocText("LblProjPhysicsLayers", "Physics Layers & Matrix"));
        this._lblProjPhysicsHdr.FontSize = 11.0f;
        this._lblProjPhysicsHdr.FontWeight = "Bold";
        this.BindThemeForeground(this._lblProjPhysicsHdr, "Theme.AccentHover");
        UIElement.SetGridRow(this._lblProjPhysicsHdr, 0);

        var physScroll = new ScrollViewer();
        UIElement.SetGridRow(physScroll, 1);
        this.ProjSettingsPhysicsLayersList = new StackPanel();
        this.ProjSettingsPhysicsLayersList.Orientation = Orientation.Vertical;
        this.ProjSettingsPhysicsLayersList.Spacing = 3.0f;
        physScroll.Content = this.ProjSettingsPhysicsLayersList;

        physGrid.AddChild(this._lblProjPhysicsHdr);
        physGrid.AddChild(physScroll);
        physCard.Child = physGrid;

        cols.AddChild(inCard);
        cols.AddChild(physCard);

        var footBar = new StackPanel();
        footBar.Orientation = Orientation.Horizontal;
        footBar.Spacing = 8.0f;
        footBar.HorizontalAlignment = HorizontalAlignment.Right;
        UIElement.SetGridRow(footBar, 3);
        this._btnProjCloseSettings = this.MakeMiniButton(this.LocText("BtnClose", "Close"), "Close Settings Dialog", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnProjCloseSettings.Height = 26.0f;
        this._btnProjCloseSettings.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectSettings(); };
        this._btnProjSaveSettings = this.MakeMiniButton(this.LocText("BtnSaveProjectSettings", "Save project.aeroproj"), "Save Project Settings to project.aeroproj", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnProjSaveSettings.Height = 26.0f;
        this._btnProjSaveSettings.Padding = new Thickness(12.0f, 2.0f, 12.0f, 2.0f);
        this._btnProjSaveSettings.Click += (object s, RoutedEventArgs e) => {
            string pName = self.ProjSettingsNameBox.Text == null ? "" : self.ProjSettingsNameBox.Text.Trim();
            string sc = self.ProjSettingsStartupSceneBox.Text == null ? "" : self.ProjSettingsStartupSceneBox.Text.Trim();
            string sx = (self.ProjSettingsStartupXamlBox != null && self.ProjSettingsStartupXamlBox.Text != null)
                ? self.ProjSettingsStartupXamlBox.Text.Trim()
                : self._projSettingsStartupXaml;
            string payload = self.EncodePayloadPair("projectName", pName)
                + self.EncodePayloadPair("startupScene", sc)
                + self.EncodePayloadPair("extra.hasStartupScene", "1")
                + self.EncodePayloadPair("useOfpa", self._projSettingsOfpaEnabled ? "1" : "0")
                + self.EncodePayloadPair("extra.hasUseOfpa", "1")
                + self.EncodePayloadPair("extra.renderMode", self._projSettingsRenderMode)
                + self.EncodePayloadPair("extra.physicsBackend2D", self._projSettingsPhysics2D)
                + self.EncodePayloadPair("extra.physicsBackend3D", self._projSettingsPhysics3D)
                + self.EncodePayloadPair("extra.startupXaml", sx);
            self.DispatchCommand("save_project_settings", payload);
        };
        footBar.AddChild(this._btnProjCloseSettings);
        footBar.AddChild(this._btnProjSaveSettings);

        layout.AddChild(hdrRow);
        layout.AddChild(genStack);
        layout.AddChild(cols);
        layout.AddChild(footBar);
        card.Child = layout;
        this._projectSettingsModalCard = card;
        this.SyncProjectSettingsSelectorsVisual();
    }

    internal void SyncProjectSettingsSelectorsVisual() {
        bool is2D = (this._projSettingsRenderMode == "2D");
        if (this._btnProjRender2D != null) {
            this.BindThemeBackground(this._btnProjRender2D, is2D ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnProjRender2D, is2D ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnProjRender3D != null) {
            this.BindThemeBackground(this._btnProjRender3D, !is2D ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnProjRender3D, !is2D ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        bool isBox = (this._projSettingsPhysics2D == "Box2D");
        if (this._btnProjPhysDet != null) {
            this.BindThemeBackground(this._btnProjPhysDet, !isBox ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnProjPhysDet, !isBox ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnProjPhysBox2D != null) {
            this.BindThemeBackground(this._btnProjPhysBox2D, isBox ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnProjPhysBox2D, isBox ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        bool isJolt = (this._projSettingsPhysics3D == "Jolt");
        if (this._btnProjPhys3DDet != null) {
            this.BindThemeBackground(this._btnProjPhys3DDet, !isJolt ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnProjPhys3DDet, !isJolt ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnProjPhys3DJolt != null) {
            this.BindThemeBackground(this._btnProjPhys3DJolt, isJolt ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnProjPhys3DJolt, isJolt ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
    }

    public void UpdateOfpaToggleVisual() {
        if (this.ProjSettingsOfpaToggle == null) { return; }
        this.ProjSettingsOfpaToggle.SetContent(this._projSettingsOfpaEnabled
            ? this.LocText("BtnProjOfpaOn", "Text-OFPA Shards: ON")
            : this.LocText("BtnProjOfpaOff", "Text-OFPA Shards: OFF"));
        this.BindThemeBackground(this.ProjSettingsOfpaToggle, this._projSettingsOfpaEnabled ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(this.ProjSettingsOfpaToggle, this._projSettingsOfpaEnabled ? "Theme.TextOnAccent" : "Theme.TextSecondary");
    }

    public void HostOpenProjectHub(bool startup) {
        this._hubStartup = startup;
        this._hubClose.Visibility = startup ? Visibility.Collapsed : Visibility.Visible;
        this.HubProjectNameBox.Text = "";
        this.HubProjectDirBox.Text = "";
        this.HubOpenPathBox.Text = "";
        this.ShowHubCreatePage(0);
        float width = this.LayoutRoot != null ? this.LayoutRoot.ActualWidth : this.ActualWidth;
        float height = this.LayoutRoot != null ? this.LayoutRoot.ActualHeight : this.ActualHeight;
        if (width > 160.0f) { this._projectHubModalCard.Width = width < 864.0f ? width - 48.0f : 816.0f; }
        if (height > 180.0f) { this._projectHubModalCard.MaxHeight = height - 48.0f; }
        this.ShowStudioModal("project_hub", this._projectHubModalCard, this.ProjectHubPopup, !startup);
        if (this.ModalBackdropScrim != null) {
            this.BindThemeBackground(this.ModalBackdropScrim, startup ? "Theme.BgCanvas" : "Theme.BgModalScrim");
        }
        this._hubBlank2D.Focus();
    }
    public void DismissProjectHub() {
        if (this._hubCreatePage != 0) { this.BackProjectHubCreate(); }
        else if (!this._hubStartup) { this.HostCloseProjectHub(); }
    }
    public void HostCloseProjectHub() {
        this._hubStartup = false;
        if (this.ModalBackdropScrim != null) { this.BindThemeBackground(this.ModalBackdropScrim, "Theme.BgModalScrim"); }
        this.CloseStudioModal("project_hub");
    }
    public bool IsProjectHubVisible() {
        return this._activeStudioModalId == "project_hub" && this.ModalScrimLayer != null &&
            this.ModalScrimLayer.Visibility == Visibility.Visible;
    }

    private Border _projectSwitchCard;
    private TextBlock _projectSwitchStatus;
    private TextBlock _projectSwitchDetail;
    private ProgressBar _projectSwitchProgress;

    public bool IsProjectSwitchOverlayVisible() {
        return this._activeStudioModalId == "project_switch_loading";
    }

    public void HostSetProjectSwitchOverlay(int phase, string detail) {
        if (phase == 0) {
            if (this._projectSwitchProgress != null) { this._projectSwitchProgress.IsIndeterminate = false; }
            this.CloseStudioModal("project_switch_loading");
            return;
        }
        if (this._projectSwitchCard == null) {
            this._projectSwitchCard = new Border();
            this._projectSwitchCard.Width = 370.0f;
            this._projectSwitchCard.Padding = new Thickness(20.0f);
            this._projectSwitchCard.CornerRadius = new CornerRadius(8.0f);
            this._projectSwitchCard.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(this._projectSwitchCard, "Theme.BgCard");
            this.BindThemeBorder(this._projectSwitchCard, "Theme.Border");
            var body = this.HubColumn(9.0f);
            body.AddChild(this.HubText(this.BpLoc("ProjectSwitchTitle", "Opening project", "正在打开项目"), 17.0f, "Theme.TextPrimary", "SemiBold"));
            this._projectSwitchStatus = this.HubText("", 12.0f, "Theme.TextSecondary", "Normal");
            this._projectSwitchDetail = this.HubText("", 11.0f, "Theme.TextMuted", "Normal");
            this._projectSwitchDetail.TextTrimming = TextTrimming.CharacterEllipsis;
            body.AddChild(this._projectSwitchStatus);
            body.AddChild(this._projectSwitchDetail);
            this._projectSwitchProgress = new ProgressBar();
            this._projectSwitchProgress.Height = 4.0f;
            this.BindThemeForeground(this._projectSwitchProgress, "Theme.Accent");
            this.BindThemeBackground(this._projectSwitchProgress, "Theme.BgInput");
            body.AddChild(this._projectSwitchProgress);
            this._projectSwitchCard.Child = body;
        }
        string status = phase == 1 ? this.BpLoc("ProjectSwitchScan", "Reading project and assets...", "正在读取项目与资源…")
            : phase == 2 ? this.BpLoc("ProjectSwitchMount", "Opening the startup scene...", "正在打开启动场景…")
            : phase == 3 ? this.BpLoc("ProjectSwitchCompile", "Preparing project scripts...", "正在准备项目脚本…")
            : this.BpLoc("ProjectSwitchFrame", "Preparing the editor viewport...", "正在准备编辑视口…");
        this._projectSwitchStatus.Text = status;
        this._projectSwitchDetail.Text = detail == null ? "" : detail;
        this._projectSwitchProgress.IsIndeterminate = true;
        if (!this.IsProjectSwitchOverlayVisible()) {
            this.ShowStudioModal("project_switch_loading", this._projectSwitchCard, null, false);
        }
    }

    public void HostSetProjectHubStatus(bool ok, string msg) {
        if (this._hubStatusBanner == null || this._hubStatusText == null) { return; }
        string txt = msg == null ? "" : msg;
        this._hubStatusBanner.Visibility = txt.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
        this.BindThemeBorder(this._hubStatusBanner, ok ? "Theme.Success" : "Theme.Danger");
        this.BindThemeForeground(this._hubStatusText, ok ? "Theme.Success" : "Theme.Danger");
        this._hubStatusText.Text = txt;
    }

    public void HostClearRecentProjects() {
        this._recentProjNames = new string[0];
        this._recentProjDirs = new string[0];
        this._recentProjHints = new string[0];
    }

    public void HostAddRecentProject(string name, string dirPath, string hint) {
        this._recentProjNames.Push(name == null ? "Project" : name);
        this._recentProjDirs.Push(dirPath == null ? "" : dirPath);
        this._recentProjHints.Push(hint == null ? "" : hint);
    }

    public void HostCommitRecentProjects() {
        if (this.ProjectHubRecentList == null) { return; }
        this.ClearPanelChildrenSafely(this.ProjectHubRecentList);
        var self = this;
        if (this._recentProjNames == null || this._recentProjNames.Length == 0) {
            var empty = this.HubText(this.LocText("HubEmptyRecent", "No recent projects. Open a project folder to get started."), 12.0f, "Theme.TextSecondary", "Normal");
            empty.Margin = new Thickness(0.0f, 3.0f, 0.0f, 0.0f);
            empty.TextWrapping = TextWrapping.Wrap;
            this.ProjectHubRecentList.AddChild(empty);
            return;
        }
        for (int i = 0; i < this._recentProjNames.Length; i += 1) {
            string pName = this._recentProjNames[i];
            string pDir = this._recentProjDirs[i];
            string capDir = pDir;

            var rowGrid = new Grid();
            rowGrid.SetColumnDefinitions("*,Auto");
            rowGrid.ColumnSpacing = 4.0f;

            var btn = this.HubButton(44.0f, "Theme.BgInput", "Theme.TextPrimary");
            var innerRow = new Grid();
            innerRow.SetColumnDefinitions("Auto,*");
            innerRow.ColumnSpacing = 8.0f;
            innerRow.IsHitTestVisible = false;
            Path fIcon = this.MakeVectorIcon("folder", 14.0f, "Theme.AccentHover");
            fIcon.VerticalAlignment = VerticalAlignment.Center;
            innerRow.AddChild(fIcon);
            var labels = this.HubColumn(1.0f);
            var nmTb = this.HubText(pName, 12.0f, "Theme.TextPrimary", "SemiBold");
            string hint = (i < this._recentProjHints.Length && this._recentProjHints[i].Length > 0)
                ? this._recentProjHints[i] : pDir;
            var dirTb = this.HubText(hint, 10.5f, "Theme.TextSecondary", "Normal");
            nmTb.TextTrimming = TextTrimming.CharacterEllipsis;
            dirTb.TextTrimming = TextTrimming.CharacterEllipsis;
            dirTb.FlowDirection = "LeftToRight";
            labels.AddChild(nmTb);
            labels.AddChild(dirTb);
            UIElement.SetGridColumn(labels, 1);
            innerRow.AddChild(labels);
            btn.SetContent(innerRow);
            btn.SetToolTip(pDir);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("hub_open_recent", self.EncodePayloadPair("projectDir", capDir));
            };
            UIElement.SetGridColumn(btn, 0);

            var remBtn = this.MakeCompactIconButton("close", this.BpLoc("HubRemoveRecent", "Remove from Recent Projects", "从最近列表移除"), "Theme.Transparent", "Theme.TextMuted", "");
            remBtn.Width = 22.0f;
            remBtn.Height = 44.0f;
            remBtn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("hub_remove_recent", self.EncodePayloadPair("projectDir", capDir));
            };
            UIElement.SetGridColumn(remBtn, 1);

            rowGrid.AddChild(btn);
            rowGrid.AddChild(remBtn);
            this.ProjectHubRecentList.AddChild(rowGrid);
        }
    }

    public void HostOpenProjectSettings() {
        this.ShowStudioModal("project_settings", this._projectSettingsModalCard, this.ProjectSettingsPopup, true);
    }
    public void HostCloseProjectSettings() {
        this.CloseStudioModal("project_settings");
    }
    public bool IsProjectSettingsVisible() {
        return this.ProjectSettingsPopup != null && this.ProjectSettingsPopup.IsOpen;
    }

    public void HostSetProjectSettings(string name, string startupScene, bool useOfpa, string renderMode) {
        this._projSettingsOfpaEnabled = useOfpa;
        if (renderMode != null && renderMode.Length > 0) {
            this._projSettingsRenderMode = (renderMode == "2D") ? "2D" : "3D";
        }
        if (this.ProjSettingsNameBox != null) { this.ProjSettingsNameBox.Text = name == null ? "" : name; }
        if (this.ProjSettingsStartupSceneBox != null) { this.ProjSettingsStartupSceneBox.Text = startupScene == null ? "" : startupScene; }
        this.UpdateOfpaToggleVisual();
        this.SyncProjectSettingsSelectorsVisual();
    }

    public void HostSetProjectSettingsExtended(string renderMode, string physics2D, string startupXaml) {
        if (renderMode != null && renderMode.Length > 0) {
            this._projSettingsRenderMode = (renderMode == "2D") ? "2D" : "3D";
        }
        if (physics2D != null && physics2D.Length > 0) {
            this._projSettingsPhysics2D = (physics2D == "Box2D") ? "Box2D" : "Deterministic";
        }
        this._projSettingsStartupXaml = startupXaml == null ? "" : startupXaml;
        if (this.ProjSettingsStartupXamlBox != null) {
            this.ProjSettingsStartupXamlBox.Text = this._projSettingsStartupXaml;
        }
        this.SyncProjectSettingsSelectorsVisual();
    }

    public void HostSetProjectSettings3D(string physics3D) {
        if (physics3D != null && physics3D.Length > 0) {
            this._projSettingsPhysics3D = (physics3D == "Jolt" || physics3D == "jolt") ? "Jolt" : "Deterministic";
        } else {
            this._projSettingsPhysics3D = "Deterministic";
        }
        this.SyncProjectSettingsSelectorsVisual();
    }

    public string HostGetProjectSettingsPhysics3D() {
        return this._projSettingsPhysics3D;
    }

    public void HostClearProjectInputBindings() {
        this._projInputBindingCount = 0;
        if (this.ProjSettingsInputList != null) {
            this.ClearPanelChildrenSafely(this.ProjSettingsInputList);
        }
    }

    public void HostAddProjectInputBinding(string actionName, string keysCsv, string axisName) {
        if (this.ProjSettingsInputList == null) { return; }
        var self = this;
        string capAct = actionName == null ? "" : actionName;
        int capIdx = this._projInputBindingCount;
        this._projInputBindingCount += 1;

        var row = new Grid();
        row.SetColumnDefinitions("*,Auto");
        row.ColumnSpacing = 4.0f;

        string txt = capAct + " : [" + (keysCsv == null ? "" : keysCsv) + "]";
        if (axisName != null && axisName.Length > 0) { txt = txt + " -> " + axisName; }
        var tb = new TextBlock(txt);
        tb.FontSize = 10.5f;
        tb.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(tb, "Theme.TextSecondary");
        UIElement.SetGridColumn(tb, 0);

        var remBtn = this.MakeCompactIconButton("close", this.LocText("TipProjRemoveBinding", "Remove Input Binding"), "Theme.BgInput", "Theme.Danger", "");
        remBtn.Width = 18.0f;
        remBtn.Height = 18.0f;
        remBtn.Click += (object s, RoutedEventArgs e) => {
            string remEnc = self.EncodePayloadPair("newInputAction", capAct) +
                            self.EncodePayloadPair("inputAction", capAct) +
                            self.EncodePayloadPair("textPayload", capAct) +
                            self.EncodePayloadPair("extra.actionName", capAct) +
                            self.EncodePayloadPair("extra.index", EditorMath.IntToStr(capIdx));
            self.DispatchCommand("proj_remove_input_binding", remEnc);
        };
        UIElement.SetGridColumn(remBtn, 1);

        row.AddChild(tb);
        row.AddChild(remBtn);
        this.ProjSettingsInputList.AddChild(row);
    }

    public void HostCommitProjectInputBindings() {}

    public void HostClearPhysicsLayers() {
        this._projPhysLayerNames = new string[0];
        if (this._projPhysPairCollide == null) {
            this._projPhysPairCollide = new Dictionary<int, bool>();
        }
        if (this.ProjSettingsPhysicsLayersList != null) {
            this.ClearPanelChildrenSafely(this.ProjSettingsPhysicsLayersList);
        }
    }

    public void HostAddPhysicsLayer(int idx, string name) {
        while (this._projPhysLayerNames.Length <= idx) {
            this._projPhysLayerNames.Push("Layer " + EditorMath.IntToStr(this._projPhysLayerNames.Length));
        }
        this._projPhysLayerNames[idx] = (name != null && name.Length > 0) ? name : ("Layer " + EditorMath.IntToStr(idx));
    }

    public void HostSetPhysicsLayerPair(int layerA, int layerB, bool collide) {
        if (this._projPhysPairCollide == null) {
            this._projPhysPairCollide = new Dictionary<int, bool>();
        }
        int a = EditorMath.Mini(layerA, layerB);
        int b = EditorMath.Maxi(layerA, layerB);
        this._projPhysPairCollide[a * 16 + b] = collide;
    }

    public void HostCommitPhysicsLayers() {
        if (this.ProjSettingsPhysicsLayersList == null) { return; }
        this.ClearPanelChildrenSafely(this.ProjSettingsPhysicsLayersList);
        var self = this;
        if (this._projPhysPairCollide == null) {
            this._projPhysPairCollide = new Dictionary<int, bool>();
        }

        // Common Collision Matrix Pair Toggles
        int[] pairAs = new int[6];
        int[] pairBs = new int[6];
        pairAs[0] = 1; pairBs[0] = 3;
        pairAs[1] = 1; pairBs[1] = 2;
        pairAs[2] = 1; pairBs[2] = 4;
        pairAs[3] = 1; pairBs[3] = 5;
        pairAs[4] = 2; pairBs[4] = 3;
        pairAs[5] = 2; pairBs[5] = 6;

        for (int pi = 0; pi < 6; pi += 1) {
            int la = pairAs[pi];
            int lb = pairBs[pi];
            if (la >= this._projPhysLayerNames.Length || lb >= this._projPhysLayerNames.Length) { continue; }
            int pKey = EditorMath.Mini(la, lb) * 16 + EditorMath.Maxi(la, lb);
            bool curCol = !this._projPhysPairCollide.ContainsKey(pKey) || this._projPhysPairCollide[pKey];
            string na = this._projPhysLayerNames[la];
            string nb = this._projPhysLayerNames[lb];
            int capA = la;
            int capB = lb;
            int capKey = pKey;
            string capNa = na;
            string capNb = nb;

            var pBtn = this.MakeTinyButton(
                (curCol ? "✓ " : "✕ ") + na + " ↔ " + nb,
                "Toggle Collision Between " + na + " and " + nb,
                curCol ? "Theme.AccentSubtle" : "Theme.BgInput",
                curCol ? "Theme.Success" : "Theme.TextMuted",
                "");
            pBtn.Height = 20.0f;
            pBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
            pBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            pBtn.Click += (object s, RoutedEventArgs e) => {
                bool wasCol = !self._projPhysPairCollide.ContainsKey(capKey) || self._projPhysPairCollide[capKey];
                bool nextCol = !wasCol;
                self._projPhysPairCollide[capKey] = nextCol;
                pBtn.SetContent((nextCol ? "✓ " : "✕ ") + capNa + " ↔ " + capNb);
                self.BindThemeBackground(pBtn, nextCol ? "Theme.AccentSubtle" : "Theme.BgInput");
                self.BindThemeForeground(pBtn, nextCol ? "Theme.Success" : "Theme.TextMuted");
                string pairEnc = self.EncodePayloadPair("physicsLayerIndex", EditorMath.IntToStr(capA)) +
                                 self.EncodePayloadPair("extra.layerA", EditorMath.IntToStr(capA)) +
                                 self.EncodePayloadPair("extra.layerB", EditorMath.IntToStr(capB)) +
                                 self.EncodePayloadPair("extra.collide", nextCol ? "1" : "0") +
                                 self.EncodePayloadPair("boolVal", nextCol ? "1" : "0");
                self.DispatchCommand("proj_set_physics_layer", pairEnc);
            };
            this.ProjSettingsPhysicsLayersList.AddChild(pBtn);
        }

        // Editable Layer Name Rows (0..7)
        for (int li = 0; li < this._projPhysLayerNames.Length; li += 1) {
            int capIdx = li;
            string curName = this._projPhysLayerNames[li];
            var lRow = new Grid();
            lRow.SetColumnDefinitions("48,*");
            lRow.ColumnSpacing = 4.0f;

            var idxLbl = new TextBlock("L" + EditorMath.IntToStr(li) + ":");
            idxLbl.FontSize = 10.5f;
            idxLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(idxLbl, "Theme.TextMuted");
            UIElement.SetGridColumn(idxLbl, 0);

            var nameBox = new TextBox();
            this.StyleStudioTextBox(nameBox);
            nameBox.Text = curName;
            nameBox.Height = 20.0f;
            nameBox.FontSize = 10.5f;
            nameBox.KeyDown += (object s, KeyEventArgs ke) => {
                if (ke.Key == KeyCode.Enter) {
                    string nextNm = nameBox.Text == null ? "" : nameBox.Text.Trim();
                    if (nextNm.Length > 0 && nextNm != self._projPhysLayerNames[capIdx]) {
                        self._projPhysLayerNames[capIdx] = nextNm;
                        string lEnc = self.EncodePayloadPair("physicsLayerIndex", EditorMath.IntToStr(capIdx)) +
                                      self.EncodePayloadPair("physicsLayerName", nextNm);
                        self.DispatchCommand("proj_set_physics_layer", lEnc);
                    }
                    ke.Handled = true;
                }
            };
            nameBox.LostFocus += (object s, RoutedEventArgs re) => {
                string nextNm = nameBox.Text == null ? "" : nameBox.Text.Trim();
                if (nextNm.Length > 0 && capIdx < self._projPhysLayerNames.Length && nextNm != self._projPhysLayerNames[capIdx]) {
                    self._projPhysLayerNames[capIdx] = nextNm;
                    string lEnc = self.EncodePayloadPair("physicsLayerIndex", EditorMath.IntToStr(capIdx)) +
                                  self.EncodePayloadPair("physicsLayerName", nextNm);
                    self.DispatchCommand("proj_set_physics_layer", lEnc);
                }
            };
            UIElement.SetGridColumn(nameBox, 1);

            lRow.AddChild(idxLbl);
            lRow.AddChild(nameBox);
            this.ProjSettingsPhysicsLayersList.AddChild(lRow);
        }
    }

    internal void ApplyLocalizedProjectSettingsUi() {
        if (this._lblProjHeader != null) { this._lblProjHeader.Text = this.LocText("ProjectSettingsTitle", "Project Settings"); }
        if (this._lblProjName != null) { this._lblProjName.Text = this.LocText("LblProjName", "Project Name:"); }
        if (this._lblProjStartupScene != null) { this._lblProjStartupScene.Text = this.LocText("LblProjStartupScene", "Startup Scene:"); }
        if (this._lblProjStartupXaml != null) { this._lblProjStartupXaml.Text = this.LocText("LblProjStartupXaml", "Startup XAML HUD:"); }
        if (this._lblProjRenderMode != null) { this._lblProjRenderMode.Text = this.LocText("LblProjRenderMode", "Default Render Mode:"); }
        if (this._lblProjPhysics2D != null) { this._lblProjPhysics2D.Text = this.LocText("LblProjPhysics2D", "2D Physics:"); }
        if (this._lblProjPhysics3D != null) { this._lblProjPhysics3D.Text = this.LocText("LblProjPhysics3D", "3D Physics:"); }
        if (this._btnProjPhysDet != null) {
            this._btnProjPhysDet.SetContent(this.LocText("BtnPhysDeterministic", "Deterministic"));
            this._btnProjPhysDet.SetToolTip(this.LocText("TipProjPhys2DDet", "Built-in Deterministic 2D Physics"));
        }
        if (this._btnProjPhysBox2D != null) {
            this._btnProjPhysBox2D.SetContent(this.LocText("BtnPhysBox2D", "Box2D"));
            this._btnProjPhysBox2D.SetToolTip(this.LocText("TipProjPhysBox2D", "Box2D RigidBody Backend"));
        }
        if (this._btnProjPhys3DDet != null) {
            this._btnProjPhys3DDet.SetContent(this.LocText("BtnPhysDeterministic", "Deterministic"));
            this._btnProjPhys3DDet.SetToolTip(this.LocText("TipProjPhys3DDet", "Built-in Deterministic 3D Physics"));
        }
        if (this._btnProjPhys3DJolt != null) {
            this._btnProjPhys3DJolt.SetContent(this.LocText("BtnPhysJolt", "Jolt"));
            this._btnProjPhys3DJolt.SetToolTip(this.LocText("TipProjPhys3DJolt", "Jolt 3D RigidBody & Character Physics Backend"));
        }
        if (this._lblProjInputHdr != null) { this._lblProjInputHdr.Text = this.LocText("LblProjInputMap", "InputMap Bindings"); }
        if (this._lblProjPhysicsHdr != null) { this._lblProjPhysicsHdr.Text = this.LocText("LblProjPhysicsLayers", "Physics Layers & Matrix"); }
        if (this.ProjSettingsNewActionBox != null) { this.ProjSettingsNewActionBox.PlaceholderText = this.LocText("HintProjInputAction", "Action (Dash)"); }
        if (this.ProjSettingsNewKeyBox != null) { this.ProjSettingsNewKeyBox.PlaceholderText = this.LocText("HintProjInputKey", "Keys (Shift, K)"); }
        if (this.ProjSettingsAddBindingBtn != null) { this.ProjSettingsAddBindingBtn.SetContent(this.LocText("BtnProjAddBinding", "+ Add")); }
        if (this._btnProjSaveSettings != null) { this._btnProjSaveSettings.SetContent(this.LocText("BtnSaveProjectSettings", "Save project.aeroproj")); }
        if (this._btnProjCloseSettings != null) { this._btnProjCloseSettings.SetContent(this.LocText("BtnClose", "Close")); }
        this.UpdateOfpaToggleVisual();
        this.SyncProjectSettingsSelectorsVisual();
    }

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
            MenuItem none = this.MakeStudioMenuItem("info", this.LocText("MenuNoPlugins", "(No plugins discovered)"), "", false, false, "Theme.TextMuted");
            none.IsEnabled = false;
            this.PluginsMenu.AddItem(none);
            return;
        }

        string[] folderKeys = new string[0];
        MenuItem[] folderMenus = new MenuItem[0];

        for (int i = 0; i < this._pluginMenuPaths.Length; i += 1) {
            string mp = this._pluginMenuPaths[i];
            if (mp == null || mp.Length == 0) { continue; }
            string sc = (this._pluginMenuShortcuts != null && i < this._pluginMenuShortcuts.Length) ? this._pluginMenuShortcuts[i] : "";
            string[] segs = mp.Split("/");
            MenuItem parentMenu = this.PluginsMenu;
            string prefix = "";
            for (int s = 0; s < segs.Length - 1; s += 1) {
                string seg = segs[s];
                if (seg.Length == 0) { continue; }
                prefix = prefix.Length == 0 ? seg : (prefix + "/" + seg);
                int foundIdx = -1;
                for (int k = 0; k < folderKeys.Length; k += 1) {
                    if (folderKeys[k] == prefix) {
                        foundIdx = k;
                        break;
                    }
                }
                if (foundIdx >= 0) {
                    parentMenu = folderMenus[foundIdx];
                } else {
                    MenuItem sub = this.MakeStudioSubmenuItem("folder", seg, "Theme.AccentHover");
                    parentMenu.AddItem(sub);
                    folderKeys.Push(prefix);
                    folderMenus.Push(sub);
                    parentMenu = sub;
                }
            }
            string leafLabel = segs.Length > 0 ? segs[segs.Length - 1] : mp;
            if (leafLabel.Length == 0) { leafLabel = mp; }
            parentMenu.AddItem(this.MakeMenuAction(leafLabel, sc, "plugin_run:" + mp));
        }
    }

    public void HostClearPluginToolbarButtons() {
        this._pluginToolbarIds = new string[0];
        this._pluginToolbarLabels = new string[0];
        this._pluginToolbarTips = new string[0];
        this._pluginToolbarIcons = new string[0];
        if (this.PluginToolbarPanel != null) {
            this.ClearPanelChildrenSafely(this.PluginToolbarPanel);
        }
    }

    public void HostAddPluginToolbarButton(string id, string label, string tip, string iconName) {
        this._pluginToolbarIds.Push(id == null ? "" : id);
        this._pluginToolbarLabels.Push(label == null ? "" : label);
        this._pluginToolbarTips.Push(tip == null ? "" : tip);
        this._pluginToolbarIcons.Push(iconName == null ? "" : iconName);
    }

    public void HostCommitPluginToolbarButtons() {
        if (this.PluginToolbarPanel == null) { return; }
        this.ClearPanelChildrenSafely(this.PluginToolbarPanel);
        if (this._pluginToolbarIds == null) { return; }
        var self = this;
        for (int i = 0; i < this._pluginToolbarIds.Length; i += 1) {
            string bid = this._pluginToolbarIds[i];
            string lbl = (this._pluginToolbarLabels != null && i < this._pluginToolbarLabels.Length && this._pluginToolbarLabels[i].Length > 0)
                ? this._pluginToolbarLabels[i] : bid;
            string tip = (this._pluginToolbarTips != null && i < this._pluginToolbarTips.Length && this._pluginToolbarTips[i].Length > 0)
                ? this._pluginToolbarTips[i] : lbl;
            string icon = (this._pluginToolbarIcons != null && i < this._pluginToolbarIcons.Length && this._pluginToolbarIcons[i].Length > 0)
                ? this._pluginToolbarIcons[i] : "plugin";
            var btn = this.MakeMiniButton(lbl, tip, "Theme.BgInput", "Theme.TextSecondary", "plugin_toolbar:" + bid);
            if (tip != null && tip.Length > 0) { btn.SetToolTip(tip); }
            this.SetIconButtonContent(btn, icon, "", lbl, "Theme.TextSecondary", 11.0f);
            this.PluginToolbarPanel.AddChild(btn);
        }
    }

    public int PluginToolbarButtonCount() {
        return this._pluginToolbarIds != null ? this._pluginToolbarIds.Length : 0;
    }

    public void HostClearPluginContextMenus() {
        this._pluginCtxTargets = new string[0];
        this._pluginCtxIds = new string[0];
        this._pluginCtxLabels = new string[0];
        this._pluginCtxPaths = new string[0];
        this._pluginCtxShortcuts = new string[0];
    }

    public void HostAddPluginContextMenu(string target, string id, string label, string menuPath, string shortcut) {
        this._pluginCtxTargets.Push(target == null ? "Viewport" : target);
        this._pluginCtxIds.Push(id == null ? "" : id);
        this._pluginCtxLabels.Push(label == null ? "" : label);
        this._pluginCtxPaths.Push(menuPath == null ? "" : menuPath);
        this._pluginCtxShortcuts.Push(shortcut == null ? "" : shortcut);
    }

    public void HostCommitPluginContextMenus() {
        int curCnt = this._pluginCtxTargets != null ? this._pluginCtxTargets.Length : 0;
        if (curCnt == 0 && !this._hasSyncedPluginCtxItems) { return; }
        this._hasSyncedPluginCtxItems = (curCnt > 0);
        this.InvalidateAssetContextMenu();
        this.BuildOutlinerContextMenu();
        if (this.OutlinerTree != null) {
            this.OutlinerTree.ContextMenu = this.OutlinerContextMenu;
        }
        if (this.AssetFolderTree != null) {
            this.AssetFolderTree.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        }
        if (this.AssetListPanel != null) {
            this.AssetListPanel.ContextMenu = this.BuildFolderBackgroundContextMenu("");
        }
        this.RebuildAssetRows();
        this.BuildViewportContextMenu();
    }

    public void AppendPluginContextMenuItems(ContextMenu cm, string targetName, string assetPathPayload, bool useAssetMenuTarget = false) {
        if (cm == null || this._pluginCtxTargets == null || this._pluginCtxTargets.Length == 0) { return; }
        var self = this;
        bool addedSep = false;
        for (int i = 0; i < this._pluginCtxTargets.Length; i += 1) {
            string t = this._pluginCtxTargets[i];
            if (t != targetName && t != "All") { continue; }
            if (!addedSep) {
                cm.AddItem(new Separator());
                addedSep = true;
            }
            string cid = this._pluginCtxIds[i];
            string lbl = (this._pluginCtxLabels[i] != null && this._pluginCtxLabels[i].Length > 0)
                ? this._pluginCtxLabels[i] : this._pluginCtxPaths[i];
            string sc = (this._pluginCtxShortcuts != null && i < this._pluginCtxShortcuts.Length)
                ? this._pluginCtxShortcuts[i] : "";
            string capCmd = "plugin_ctx:" + targetName + "|" + cid;
            string capAsset = assetPathPayload == null ? "" : assetPathPayload;
            MenuItem mi = this.MakeStudioMenuItem("plugin", lbl, sc, false, false, "Theme.Purple");
            mi.Click += (object s, RoutedEventArgs e) => {
                string assetPath = useAssetMenuTarget ? self._assetContextPath : capAsset;
                string payload = assetPath.Length > 0 ? self.EncodePayloadPair("assetPath", assetPath) : "";
                self.DispatchCommand(capCmd, payload);
            };
            cm.AddItem(mi);
        }
    }

    public int PluginContextMenuCount(string targetName) {
        if (this._pluginCtxTargets == null) { return 0; }
        int cnt = 0;
        for (int i = 0; i < this._pluginCtxTargets.Length; i += 1) {
            string t = this._pluginCtxTargets[i];
            if (targetName == null || targetName.Length == 0 || t == targetName || t == "All") {
                cnt += 1;
            }
        }
        return cnt;
    }

    private string NormalizePluginZoneTag(string zone) {
        if (zone == "Left" || zone == "L" || zone == "left") { return "L"; }
        if (zone == "Bottom" || zone == "B" || zone == "bottom") { return "B"; }
        if (zone == "Center" || zone == "C" || zone == "center") { return "C"; }
        return "R";
    }

    public void HostClearPluginPanes() {
        if (this.MainDock != null && this._pluginPaneIds != null) {
            for (int i = 0; i < this._pluginPaneIds.Length; i += 1) {
                string pid = this._pluginPaneIds[i];
                if (pid != null && pid.Length > 0) {
                    if (this.MainDock.IsPaneMaximized && this.MainDock.MaximizedPaneId == pid) {
                        this.MainDock.RestoreMaximizedPane();
                    }
                    this.MainDock.UnregisterPane(pid);
                    this.RemovePaneMetadata(pid);
                    if (this._lastInteractedPaneId == pid) {
                        string fallback = this.ActivePaneIdForZone(DockZone.Center);
                        this._lastInteractedPaneId = fallback.Length > 0 ? fallback : "viewport";
                    }
                }
            }
        }
        this._pluginPaneIds = new string[0];
        this._pluginPaneTitles = new string[0];
        this._pluginPaneZones = new string[0];
        this._pluginPaneXamls = new string[0];
        this.WireAllDockGroupEvents();
    }

    public void HostSetPluginSummaryList(string summary) {
        if (this.PluginHostUi != null) {
            this.PluginHostUi.SetSummary(summary);
        }
    }

    public void HostAddPluginPane(string paneId, string title, string zone, string xamlOrSummary) {
        this._pluginPaneIds.Push(paneId == null ? "" : paneId);
        this._pluginPaneTitles.Push(title == null ? "" : title);
        this._pluginPaneZones.Push(zone == null ? "Right" : zone);
        this._pluginPaneXamls.Push(xamlOrSummary == null ? "" : xamlOrSummary);
    }

    public void HostCommitPluginPanes() {
        if (this.MainDock == null || this._pluginPaneIds == null || this._pluginPaneIds.Length == 0) { return; }
        bool addedRightPane = false;
        for (int i = 0; i < this._pluginPaneIds.Length; i += 1) {
            string pid = this._pluginPaneIds[i];
            if (pid == null || pid.Length == 0) { continue; }
            string title = (this._pluginPaneTitles != null && i < this._pluginPaneTitles.Length && this._pluginPaneTitles[i].Length > 0)
                ? this._pluginPaneTitles[i] : pid;
            string rawZone = (this._pluginPaneZones != null && i < this._pluginPaneZones.Length) ? this._pluginPaneZones[i] : "Right";
            string zTag = this.NormalizePluginZoneTag(rawZone);
            if (zTag == "R") { addedRightPane = true; }
            string xaml = (this._pluginPaneXamls != null && i < this._pluginPaneXamls.Length) ? this._pluginPaneXamls[i] : "";

            var host = new Border();
            this.BindThemeBackground(host, "Theme.BgPanel");
            host.Padding = new Thickness(6.0f);
            UIElement content = null;
            if (xaml != null && xaml.Length > 0 && xaml.StartsWith("<")) {
                content = XamlReader.Parse(xaml);
            }
            if (content == null) {
                var box = new StackPanel();
                box.Orientation = Orientation.Vertical;
                box.Spacing = 4.0f;
                var hdr = new TextBlock(title);
                hdr.FontSize = 12.0f;
                hdr.FontWeight = "Bold";
                this.BindThemeForeground(hdr, "Theme.TextPrimary");
                box.AddChild(hdr);
                if (xaml != null && xaml.Length > 0) {
                    var sub = new TextBlock(xaml);
                    sub.FontSize = 11.0f;
                    this.BindThemeForeground(sub, "Theme.TextSecondary");
                    box.AddChild(sub);
                }
                content = box;
            }
            host.Child = content;
            host.RefreshDynamicResourcesRecursive();
            this.MainDock.RegisterPane(pid, title, host, this.ZoneFromTag(zTag));
            this.RegisterPaneMetadata(pid, title, host, zTag);
        }
        if (addedRightPane) {
            this.MainDock.ActivatePane("inspector");
        }
        this.WireAllDockGroupEvents();
        this.ApplyThemeToBuiltInControls();
    }

    public int PluginPaneCount() {
        return this._pluginPaneIds != null ? this._pluginPaneIds.Length : 0;
    }

    private void BuildDeleteImpactModal() {
        var self = this;
        this.DeleteImpactPopup = this.MakeModalPopupCompatShim();

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.Danger");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(14.0f);
        card.Width = 480.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("26,Auto,150,30");
        layout.RowSpacing = 8.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        this.DeleteImpactTitleText = new TextBlock(this.LocText("DeleteModalTitle", "Confirm Asset Deletion"));
        this.DeleteImpactTitleText.FontSize = 13.0f;
        this.DeleteImpactTitleText.FontWeight = "Bold";
        this.BindThemeForeground(this.DeleteImpactTitleText, "Theme.Danger");
        this.DeleteImpactTitleText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this.DeleteImpactTitleText, 0);
        var closeBtn = this.MakeIconCloseButton("Close (Esc)");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseDeleteImpactModal(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(this.DeleteImpactTitleText);
        hdrRow.AddChild(closeBtn);

        this.DeleteImpactTargetText = new TextBlock("");
        this.DeleteImpactTargetText.FontSize = 11.5f;
        this.BindThemeForeground(this.DeleteImpactTargetText, "Theme.TextSecondary");
        UIElement.SetGridRow(this.DeleteImpactTargetText, 1);

        var refsBorder = new Border();
        this.BindThemeBackground(refsBorder, "Theme.BgPanel");
        this.BindThemeBorder(refsBorder, "Theme.Border");
        refsBorder.BorderThickness = new Thickness(1.0f);
        refsBorder.Padding = new Thickness(6.0f);
        UIElement.SetGridRow(refsBorder, 2);
        var refsScroll = new ScrollViewer();
        this.DeleteImpactRefsList = new StackPanel();
        this.DeleteImpactRefsList.Orientation = Orientation.Vertical;
        this.DeleteImpactRefsList.Spacing = 3.0f;
        refsScroll.Content = this.DeleteImpactRefsList;
        refsBorder.Child = refsScroll;

        var footBar = new StackPanel();
        footBar.Orientation = Orientation.Horizontal;
        footBar.Spacing = 8.0f;
        UIElement.SetGridRow(footBar, 3);
        this._btnDeleteImpactCancel = this.MakeMiniButton(this.LocText("BtnCancel", "Cancel"), "Cancel Deletion", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnDeleteImpactCancel.Click += (object s, RoutedEventArgs e) => { self.HostCloseDeleteImpactModal(); };
        this._btnDeleteImpactConfirm = this.MakeMiniButton(this.LocText("BtnConfirmDelete", "Delete"), "Confirm Asset Deletion", "Theme.Danger", "Theme.TextOnAccent", "");
        this._btnDeleteImpactConfirm.Click += (object s, RoutedEventArgs e) => {
            string target = self._pendingDeleteAssetPath;
            self.HostCloseDeleteImpactModal();
            if (target != null && target.Length > 0) {
                self.DispatchCommand("confirm_delete_asset", self.EncodePayloadPair("assetPath", target));
            }
        };
        footBar.AddChild(this._btnDeleteImpactCancel);
        footBar.AddChild(this._btnDeleteImpactConfirm);

        layout.AddChild(hdrRow);
        layout.AddChild(this.DeleteImpactTargetText);
        layout.AddChild(refsBorder);
        layout.AddChild(footBar);
        card.Child = layout;
        this._deleteImpactModalCard = card;
    }

    public void HostOpenDeleteImpactModal(string relPath, string guidStr, string pipeSeparatedRefs) {
        this._pendingDeleteAssetPath = relPath == null ? "" : relPath;
        if (this.DeleteImpactTitleText != null) {
            this.DeleteImpactTitleText.Text = this.LocText("DeleteModalTitle", "Confirm Asset Deletion");
        }
        if (this.DeleteImpactRefsList != null) {
            this.ClearPanelChildrenSafely(this.DeleteImpactRefsList);
            if (pipeSeparatedRefs == null || pipeSeparatedRefs.Length == 0) {
                if (this.DeleteImpactTargetText != null) {
                    this.DeleteImpactTargetText.Text = this.LocText("DeleteModalSafeMsg", "No references found — safe to delete:") + " " + this._pendingDeleteAssetPath;
                }
                var safeTb = new TextBlock(this.LocText("DeleteModalSafeMsg", "No references found — safe to delete."));
                safeTb.FontSize = 11.0f;
                this.BindThemeForeground(safeTb, "Theme.Success");
                this.DeleteImpactRefsList.AddChild(safeTb);
            } else {
                if (this.DeleteImpactTargetText != null) {
                    this.DeleteImpactTargetText.Text = this.LocText("DeleteModalWarnMsg", "Warning: asset is referenced by the following assets:") + " " + this._pendingDeleteAssetPath;
                }
                string[] refs = pipeSeparatedRefs.Split("|");
                for (int i = 0; i < refs.Length; i += 1) {
                    string r = refs[i].Trim();
                    if (r.Length == 0) { continue; }
                    var refTb = new TextBlock("• " + r);
                    refTb.FontSize = 11.0f;
                    this.BindThemeForeground(refTb, "Theme.Warning");
                    this.DeleteImpactRefsList.AddChild(refTb);
                }
            }
        }
        this.ShowStudioModal("delete_impact", this._deleteImpactModalCard, this.DeleteImpactPopup, false);
    }

    public void HostCloseDeleteImpactModal() {
        this.CloseStudioModal("delete_impact");
    }

    public bool IsDeleteImpactModalVisible() {
        return this.DeleteImpactPopup != null && this.DeleteImpactPopup.IsOpen;
    }

    public int DeleteImpactReferencerCount() {
        return this.DeleteImpactRefsList != null ? this.DeleteImpactRefsList.Children().Length : 0;
    }

    public Popup UndoHistoryPopup;

    private void BuildUndoHistoryModal() {
        var self = this;
        this.UndoHistoryPopup = this.MakeModalPopupCompatShim();

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.BorderFocus");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(12.0f);
        card.Width = 460.0f;
        card.Height = 380.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("26,*");
        layout.RowSpacing = 6.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        this._undoHistoryTitleText = new TextBlock(this.LocText("PaneHistory", "Undo History"));
        this._undoHistoryTitleText.FontSize = 13.0f;
        this._undoHistoryTitleText.FontWeight = "Bold";
        this.BindThemeForeground(this._undoHistoryTitleText, "Theme.AccentHover");
        this._undoHistoryTitleText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._undoHistoryTitleText, 0);
        var closeBtn = this.MakeIconCloseButton(this.LocText("BtnClose", "Close (Esc)"));
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseUndoHistoryDialog(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(this._undoHistoryTitleText);
        hdrRow.AddChild(closeBtn);
        layout.AddChild(hdrRow);

        if (this.PaneRootHistory != null) {
            UIElement.SetGridRow(this.PaneRootHistory, 1);
            layout.AddChild(this.PaneRootHistory);
        }
        card.Child = layout;
        this._undoHistoryModalCard = card;
    }

    public void HostOpenUndoHistoryDialog() {
        this.ShowStudioModal("undo_history", this._undoHistoryModalCard, this.UndoHistoryPopup, true);
    }

    public void HostCloseUndoHistoryDialog() {
        this.CloseStudioModal("undo_history");
    }

    public bool IsUndoHistoryDialogOpen() {
        return this.UndoHistoryPopup != null && this.UndoHistoryPopup.IsOpen;
    }

    internal void BuildAboutModal() {
        var self = this;
        this.AboutPopup = this.MakeModalPopupCompatShim();

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.BorderFocus");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(18.0f);
        card.Width = 460.0f;

        var layout = new StackPanel();
        layout.Orientation = Orientation.Vertical;
        layout.Spacing = 10.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("Auto,*,Auto");
        hdrRow.ColumnSpacing = 8.0f;
        var badge = new Border();
        badge.Width = 24.0f;
        badge.Height = 24.0f;
        badge.CornerRadius = new CornerRadius(5.0f);
        this.BindThemeBackground(badge, "Theme.Accent");
        var badgeTb = new TextBlock("A");
        badgeTb.FontSize = 12.5f;
        badgeTb.FontWeight = "Bold";
        badgeTb.HorizontalAlignment = HorizontalAlignment.Center;
        badgeTb.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(badgeTb, "Theme.TextOnAccent");
        badge.Child = badgeTb;
        UIElement.SetGridColumn(badge, 0);

        this._aboutTitleText = new TextBlock(this.LocText("MenuAbout", "About AeroStudio"));
        this._aboutTitleText.FontSize = 14.0f;
        this._aboutTitleText.FontWeight = "Bold";
        this._aboutTitleText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._aboutTitleText, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._aboutTitleText, 1);

        var closeBtn = this.MakeIconCloseButton(this.LocText("BtnClose", "Close (Esc)"));
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseAboutModal(); };
        UIElement.SetGridColumn(closeBtn, 2);
        hdrRow.AddChild(badge);
        hdrRow.AddChild(this._aboutTitleText);
        hdrRow.AddChild(closeBtn);

        this._aboutSubtitleText = new TextBlock(this.BpLoc(
            "AboutSubtitle",
            "AeroStudio v3.0 — Unified 2D / 3D / UI Game & Authoring Workbench",
            "AeroStudio v3.0 — 一体化 2D / 3D / UI 游戏与创作工作台"));
        this._aboutSubtitleText.FontSize = 11.5f;
        this._aboutSubtitleText.FontWeight = "SemiBold";
        this.BindThemeForeground(this._aboutSubtitleText, "Theme.AccentHover");

        this._aboutBodyText = new TextBlock(this.BpLoc(
            "AboutBody",
            "• Decoupled Zero-RTTI (/GR-) AeroEngine 2D/3D Runtime + DXGI Zero-Copy IPC\n• Self-Hosted AeroGUI2 XAML Designer 4.0 + RealScript Live Sandbox & LSP\n• Vector Skeletal Motion Deck (.amob), Sequencer (.aseq) & Visual Graph (.agraph)\n• One-Click Standalone Player Bundle & Native C++17 AOT Shipping Pipeline",
            "• 零 RTTI (/GR-) AeroEngine 2D/3D 双后端运行时 + DXGI 零拷贝共享纹理\n• 自举 AeroGUI2 XAML Designer 4.0 + RealScript 实时热重载与语言服务\n• 矢量骨骼状态机动效台 (.amob)、过场时间轴 (.aseq) 与状态/着色器图 (.agraph)\n• 一键导出独立运行包 (.aeropak) 与原生 C++17 AOT 发行工程"));
        this._aboutBodyText.FontSize = 11.0f;
        this._aboutBodyText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._aboutBodyText, "Theme.TextSecondary");

        var footRow = new StackPanel();
        footRow.Orientation = Orientation.Horizontal;
        footRow.HorizontalAlignment = HorizontalAlignment.Right;
        this._btnAboutClose = this.MakeMiniButton(this.LocText("BtnClose", "Close"), "Close", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnAboutClose.Height = 26.0f;
        this._btnAboutClose.Padding = new Thickness(14.0f, 2.0f, 14.0f, 2.0f);
        this._btnAboutClose.Click += (object s, RoutedEventArgs e) => { self.HostCloseAboutModal(); };
        footRow.AddChild(this._btnAboutClose);

        layout.AddChild(hdrRow);
        layout.AddChild(this._aboutSubtitleText);
        layout.AddChild(this._aboutBodyText);
        layout.AddChild(footRow);
        card.Child = layout;
        this._aboutModalCard = card;
    }

    public void HostOpenAboutModal() {
        if (this._aboutModalCard == null) { this.BuildAboutModal(); }
        this.ShowStudioModal("about", this._aboutModalCard, this.AboutPopup, true);
    }

    public void HostCloseAboutModal() {
        this.CloseStudioModal("about");
    }

    private Border _editorPreferencesCard;
    private TextBlock _lblEditorPrefHeader;
    private TextBlock _lblEditorPrefSubtitle;
    private Button _btnPrefThemeDark;
    private Button _btnPrefThemeMidnight;
    private Button _btnPrefThemeLight;
    private Button _btnPrefThemeHC;
    private Button _btnPrefLangEn;
    private Button _btnPrefLangZh;
    private Button _btnPrefPieTintToggle;
    private Button _btnPrefAutoSaveToggle;
    private Button _btnPrefAutoSave30;
    private Button _btnPrefAutoSave60;
    private Button _btnPrefAutoSave120;
    private Button _btnPrefAutoSave300;
    private Button _btnPrefFly4;
    private Button _btnPrefFly8;
    private Button _btnPrefFly16;
    private Button _btnPrefFly32;
    private Button _btnPrefPresetUnity;
    private Button _btnPrefPresetGodot;
    private Button _btnPrefPresetBlender;
    private TextBox _prefKbSearchBox;
    private StackPanel _prefKbRowsPanel;
    private TextBlock _lblPrefConflictSummary;
    private Button _btnEditorPrefClose;

    internal void DispatchAutoSaveConfigFromPrefs(bool enabled, float intervalSec) {
        string enc = this.EncodePayloadPair("boolVal", enabled ? "1" : "0") +
                     this.EncodePayloadPair("extra.enabled", enabled ? "1" : "0") +
                     this.EncodePayloadPair("floatVal", this.FloatToStr(intervalSec)) +
                     this.EncodePayloadPair("extra.intervalSeconds", this.FloatToStr(intervalSec));
        this.DispatchCommand("autosave_set_config", enc);
    }

    internal void DispatchFlySpeedFromPrefs(float spd) {
        this._flySpeed = spd;
        this.DispatchCommand("set_fly_speed", this.EncodePayloadPair("floatVal", this.FloatToStr(spd)));
        this.RefreshEditorPreferencesModalUi();
    }

    private void BuildEditorPreferencesModal() {
        var self = this;
        this.EditorPreferencesPopup = this.MakeModalPopupCompatShim();

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.BorderFocus");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(16.0f);
        card.Width = 680.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("26,18,Auto,235,30");
        layout.RowSpacing = 8.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("Auto,*,Auto");
        hdrRow.ColumnSpacing = 8.0f;
        UIElement.SetGridRow(hdrRow, 0);
        Path prefIcon = this.MakeVectorIcon("wrench", 15.0f, "Theme.AccentHover");
        UIElement.SetGridColumn(prefIcon, 0);
        this._lblEditorPrefHeader = new TextBlock(this.BpLoc("EditorPreferencesTitle", "Editor Preferences", "编辑器首选项"));
        this._lblEditorPrefHeader.FontSize = 14.0f;
        this._lblEditorPrefHeader.FontWeight = "Bold";
        this.BindThemeForeground(this._lblEditorPrefHeader, "Theme.TextPrimary");
        this._lblEditorPrefHeader.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._lblEditorPrefHeader, 1);
        var closeBtn = this.MakeIconCloseButton(this.LocText("BtnClose", "Close (Esc)"));
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseEditorPreferences(); };
        UIElement.SetGridColumn(closeBtn, 2);
        hdrRow.AddChild(prefIcon);
        hdrRow.AddChild(this._lblEditorPrefHeader);
        hdrRow.AddChild(closeBtn);

        this._lblEditorPrefSubtitle = new TextBlock(this.BpLoc(
            "EditorPreferencesSubtitle",
            "Per-user workbench settings (.aerocache/preferences.json & keybindings.json — never pollutes Git project.aeroproj)",
            "个人工作台偏好设置（保存于 .aerocache/preferences.json 与 keybindings.json，不污染 Git 项目配置）"));
        this._lblEditorPrefSubtitle.FontSize = 10.5f;
        this.BindThemeForeground(this._lblEditorPrefSubtitle, "Theme.TextMuted");
        UIElement.SetGridRow(this._lblEditorPrefSubtitle, 1);

        var genStack = new StackPanel();
        genStack.Orientation = Orientation.Vertical;
        genStack.Spacing = 6.0f;
        UIElement.SetGridRow(genStack, 2);

        // Row 1: Theme
        var rTheme = new StackPanel();
        rTheme.Orientation = Orientation.Horizontal;
        rTheme.Spacing = 6.0f;
        var lblTheme = new TextBlock(this.BpLoc("LblPrefTheme", "Color Theme:", "界面主题:"));
        lblTheme.FontSize = 11.5f;
        lblTheme.Width = 132.0f;
        lblTheme.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lblTheme, "Theme.TextSecondary");
        this._btnPrefThemeDark = this.MakeTinyButton("Dark Slate", "Dark Slate Theme", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnPrefThemeDark.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("theme_dark_slate", ""); self.RefreshEditorPreferencesModalUi(); };
        this._btnPrefThemeMidnight = this.MakeTinyButton("Midnight", "Midnight Indigo Theme", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefThemeMidnight.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("theme_midnight", ""); self.RefreshEditorPreferencesModalUi(); };
        this._btnPrefThemeLight = this.MakeTinyButton("Light", "Daylight Light Theme", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefThemeLight.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("theme_light", ""); self.RefreshEditorPreferencesModalUi(); };
        this._btnPrefThemeHC = this.MakeTinyButton("High Contrast", "High Contrast Accessibility Theme", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefThemeHC.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("theme_high_contrast", ""); self.RefreshEditorPreferencesModalUi(); };
        rTheme.AddChild(lblTheme);
        rTheme.AddChild(this._btnPrefThemeDark);
        rTheme.AddChild(this._btnPrefThemeMidnight);
        rTheme.AddChild(this._btnPrefThemeLight);
        rTheme.AddChild(this._btnPrefThemeHC);

        // Row 2: Language & PIE Tint
        var rLang = new StackPanel();
        rLang.Orientation = Orientation.Horizontal;
        rLang.Spacing = 6.0f;
        var lblLang = new TextBlock(this.BpLoc("LblPrefLanguage", "UI Language:", "界面语言:"));
        lblLang.FontSize = 11.5f;
        lblLang.Width = 132.0f;
        lblLang.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lblLang, "Theme.TextSecondary");
        this._btnPrefLangEn = this.MakeTinyButton("English", "Switch to English", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnPrefLangEn.Click += (object s, RoutedEventArgs e) => {
            self.SelectLanguageByCode("en");
            self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "en"));
            self.RefreshEditorPreferencesModalUi();
        };
        this._btnPrefLangZh = this.MakeTinyButton("简体中文", "切换为简体中文", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefLangZh.Click += (object s, RoutedEventArgs e) => {
            self.SelectLanguageByCode("zh");
            self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "zh"));
            self.RefreshEditorPreferencesModalUi();
        };
        var lblPie = new TextBlock(this.BpLoc("LblPrefPieTint", "PIE Play Tint:", "运行态着色提示:"));
        lblPie.FontSize = 11.5f;
        lblPie.Margin = new Thickness(16.0f, 0.0f, 0.0f, 0.0f);
        lblPie.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lblPie, "Theme.TextSecondary");
        this._btnPrefPieTintToggle = this.MakeTinyButton("Enabled", "Highlight Header & Inspector during Play Mode", "Theme.Success", "Theme.TextOnAccent", "");
        this._btnPrefPieTintToggle.Click += (object s, RoutedEventArgs e) => {
            self._pieTintEnabled = !self._pieTintEnabled;
            self.SyncToolbarDynamicThemeBrushes();
            self.RefreshEditorPreferencesModalUi();
        };
        rLang.AddChild(lblLang);
        rLang.AddChild(this._btnPrefLangEn);
        rLang.AddChild(this._btnPrefLangZh);
        rLang.AddChild(lblPie);
        rLang.AddChild(this._btnPrefPieTintToggle);

        // Row 3: Auto-Save
        var rAuto = new StackPanel();
        rAuto.Orientation = Orientation.Horizontal;
        rAuto.Spacing = 6.0f;
        var lblAuto = new TextBlock(this.BpLoc("LblPrefAutoSave", "Auto-Save Recovery:", "自动保存恢复:"));
        lblAuto.FontSize = 11.5f;
        lblAuto.Width = 132.0f;
        lblAuto.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lblAuto, "Theme.TextSecondary");
        this._btnPrefAutoSaveToggle = this.MakeTinyButton("Enabled", "Toggle Background Auto-Save Snapshots", "Theme.Success", "Theme.TextOnAccent", "");
        this._btnPrefAutoSaveToggle.Click += (object s, RoutedEventArgs e) => {
            self.DispatchAutoSaveConfigFromPrefs(!self._autoSaveEnabledUi, self._autoSaveIntervalSecUi);
        };
        this._btnPrefAutoSave30 = this.MakeTinyButton("30s", "Auto-Save Every 30 Seconds", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefAutoSave30.Click += (object s, RoutedEventArgs e) => { self.DispatchAutoSaveConfigFromPrefs(true, 30.0f); };
        this._btnPrefAutoSave60 = this.MakeTinyButton("60s", "Auto-Save Every 60 Seconds", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefAutoSave60.Click += (object s, RoutedEventArgs e) => { self.DispatchAutoSaveConfigFromPrefs(true, 60.0f); };
        this._btnPrefAutoSave120 = this.MakeTinyButton("120s", "Auto-Save Every 2 Minutes", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefAutoSave120.Click += (object s, RoutedEventArgs e) => { self.DispatchAutoSaveConfigFromPrefs(true, 120.0f); };
        this._btnPrefAutoSave300 = this.MakeTinyButton("300s", "Auto-Save Every 5 Minutes", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefAutoSave300.Click += (object s, RoutedEventArgs e) => { self.DispatchAutoSaveConfigFromPrefs(true, 300.0f); };
        rAuto.AddChild(lblAuto);
        rAuto.AddChild(this._btnPrefAutoSaveToggle);
        rAuto.AddChild(this._btnPrefAutoSave30);
        rAuto.AddChild(this._btnPrefAutoSave60);
        rAuto.AddChild(this._btnPrefAutoSave120);
        rAuto.AddChild(this._btnPrefAutoSave300);

        // Row 4: Fly Speed
        var rFly = new StackPanel();
        rFly.Orientation = Orientation.Horizontal;
        rFly.Spacing = 6.0f;
        var lblFly = new TextBlock(this.BpLoc("LblPrefFlySpeed", "Camera Fly Speed:", "默认漫游速度:"));
        lblFly.FontSize = 11.5f;
        lblFly.Width = 132.0f;
        lblFly.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lblFly, "Theme.TextSecondary");
        this._btnPrefFly4 = this.MakeTinyButton("4 m/s", "Slow Precision Camera Fly Speed", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefFly4.Click += (object s, RoutedEventArgs e) => { self.DispatchFlySpeedFromPrefs(4.0f); };
        this._btnPrefFly8 = this.MakeTinyButton("8 m/s", "Default Camera Fly Speed", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnPrefFly8.Click += (object s, RoutedEventArgs e) => { self.DispatchFlySpeedFromPrefs(8.0f); };
        this._btnPrefFly16 = this.MakeTinyButton("16 m/s", "Fast Camera Fly Speed", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefFly16.Click += (object s, RoutedEventArgs e) => { self.DispatchFlySpeedFromPrefs(16.0f); };
        this._btnPrefFly32 = this.MakeTinyButton("32 m/s", "Large World Camera Fly Speed", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefFly32.Click += (object s, RoutedEventArgs e) => { self.DispatchFlySpeedFromPrefs(32.0f); };
        rFly.AddChild(lblFly);
        rFly.AddChild(this._btnPrefFly4);
        rFly.AddChild(this._btnPrefFly8);
        rFly.AddChild(this._btnPrefFly16);
        rFly.AddChild(this._btnPrefFly32);

        genStack.AddChild(rTheme);
        genStack.AddChild(rLang);
        genStack.AddChild(rAuto);
        genStack.AddChild(rFly);

        // Keybindings Remapper Box
        var kbBox = new Border();
        this.BindThemeBackground(kbBox, "Theme.BgSurface");
        this.BindThemeBorder(kbBox, "Theme.BorderSubtle");
        kbBox.BorderThickness = new Thickness(1.0f);
        kbBox.CornerRadius = new CornerRadius(6.0f);
        kbBox.Padding = new Thickness(8.0f);
        UIElement.SetGridRow(kbBox, 3);

        var kbGrid = new Grid();
        kbGrid.SetRowDefinitions("26,*");
        kbGrid.RowSpacing = 6.0f;

        var kbTopBar = new Grid();
        kbTopBar.SetColumnDefinitions("Auto,Auto,Auto,Auto,*,Auto");
        kbTopBar.ColumnSpacing = 5.0f;
        UIElement.SetGridRow(kbTopBar, 0);

        var lblPreset = new TextBlock(this.BpLoc("LblPrefKeyPreset", "Keymap:", "键位预设:"));
        lblPreset.FontSize = 11.0f;
        lblPreset.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lblPreset, "Theme.TextSecondary");
        UIElement.SetGridColumn(lblPreset, 0);

        this._btnPrefPresetUnity = this.MakeTinyButton("Unity / UE", "Apply Unity / Unreal Keymap Preset", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnPrefPresetUnity.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("UnityUe"); };
        UIElement.SetGridColumn(this._btnPrefPresetUnity, 1);

        this._btnPrefPresetGodot = this.MakeTinyButton("Godot", "Apply Godot Keymap Preset", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefPresetGodot.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("Godot"); };
        UIElement.SetGridColumn(this._btnPrefPresetGodot, 2);

        this._btnPrefPresetBlender = this.MakeTinyButton("Blender", "Apply Blender Keymap Preset", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnPrefPresetBlender.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("Blender"); };
        UIElement.SetGridColumn(this._btnPrefPresetBlender, 3);

        this._prefKbSearchBox = new TextBox();
        this.StyleStudioTextBox(this._prefKbSearchBox);
        this._prefKbSearchBox.Height = 23.0f;
        this._prefKbSearchBox.FontSize = 11.0f;
        this._prefKbSearchBox.PlaceholderText = this.BpLoc("PrefKbSearchPlaceholder", "Search shortcut actions or keys...", "搜索动作或快捷键...");
        this._prefKbSearchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.RebuildEditorPreferencesKeybindingRows();
        };
        UIElement.SetGridColumn(this._prefKbSearchBox, 4);

        this._lblPrefConflictSummary = new TextBlock("");
        this._lblPrefConflictSummary.FontSize = 10.5f;
        this._lblPrefConflictSummary.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._lblPrefConflictSummary, "Theme.Warning");
        UIElement.SetGridColumn(this._lblPrefConflictSummary, 5);

        kbTopBar.AddChild(lblPreset);
        kbTopBar.AddChild(this._btnPrefPresetUnity);
        kbTopBar.AddChild(this._btnPrefPresetGodot);
        kbTopBar.AddChild(this._btnPrefPresetBlender);
        kbTopBar.AddChild(this._prefKbSearchBox);
        kbTopBar.AddChild(this._lblPrefConflictSummary);

        var kbScroll = new ScrollViewer();
        kbScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        UIElement.SetGridRow(kbScroll, 1);
        this._prefKbRowsPanel = new StackPanel();
        this._prefKbRowsPanel.Orientation = Orientation.Vertical;
        this._prefKbRowsPanel.Spacing = 3.0f;
        kbScroll.Content = this._prefKbRowsPanel;

        kbGrid.AddChild(kbTopBar);
        kbGrid.AddChild(kbScroll);
        kbBox.Child = kbGrid;

        var footRow = new StackPanel();
        footRow.Orientation = Orientation.Horizontal;
        footRow.HorizontalAlignment = HorizontalAlignment.Right;
        UIElement.SetGridRow(footRow, 4);
        this._btnEditorPrefClose = this.MakeMiniButton(this.LocText("BtnClose", "Done"), "Close Editor Preferences", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnEditorPrefClose.Height = 26.0f;
        this._btnEditorPrefClose.Padding = new Thickness(16.0f, 2.0f, 16.0f, 2.0f);
        this._btnEditorPrefClose.Click += (object s, RoutedEventArgs e) => { self.HostCloseEditorPreferences(); };
        footRow.AddChild(this._btnEditorPrefClose);

        layout.AddChild(hdrRow);
        layout.AddChild(this._lblEditorPrefSubtitle);
        layout.AddChild(genStack);
        layout.AddChild(kbBox);
        layout.AddChild(footRow);
        card.Child = layout;
        this._editorPreferencesCard = card;
    }

    private void StylePrefTogglePill(Button btn, bool active) {
        if (btn == null) { return; }
        this.BindThemeBackground(btn, active ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(btn, active ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.BindThemeBorder(btn, active ? "Theme.BorderFocus" : "Theme.BorderSubtle");
    }

    private bool HasKeybindingConflictAt(int idx) {
        if (this._kbActionIds == null || idx < 0 || idx >= this._kbActionIds.Length) { return false; }
        int kc = this._kbKeyCodes[idx];
        int md = this._kbModifiers[idx];
        string ctx = this._kbContexts[idx];
        if (kc <= 0) { return false; }
        for (int j = 0; j < this._kbActionIds.Length; j += 1) {
            if (j == idx) { continue; }
            if (this._kbKeyCodes[j] == kc && this._kbModifiers[j] == md) {
                string otherCtx = this._kbContexts[j];
                if (otherCtx == ctx || ctx == "global" || otherCtx == "global") {
                    return true;
                }
            }
        }
        return false;
    }

    public void RebuildEditorPreferencesKeybindingRows() {
        if (this._prefKbRowsPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._prefKbRowsPanel);
        if (this._kbActionIds == null) { return; }
        var self = this;
        string q = (this._prefKbSearchBox != null && this._prefKbSearchBox.Text != null)
            ? this._prefKbSearchBox.Text.Trim().ToLower()
            : "";

        int conflictCount = 0;
        for (int i = 0; i < this._kbActionIds.Length; i += 1) {
            string actId = this._kbActionIds[i];
            string ctx = this._kbContexts[i];
            string chordDisp = this.FormatChordDisplay(this._kbKeyCodes[i], this._kbModifiers[i]);
            bool hasConflict = this.HasKeybindingConflictAt(i);
            if (hasConflict) { conflictCount += 1; }
            if (q.Length > 0 &&
                !actId.ToLower().Contains(q) &&
                !ctx.ToLower().Contains(q) &&
                !chordDisp.ToLower().Contains(q)) {
                continue;
            }

            var rowBorder = new Border();
            rowBorder.CornerRadius = new CornerRadius(4.0f);
            rowBorder.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
            rowBorder.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(rowBorder, hasConflict ? "Theme.AnimKeyBg" : "Theme.BgCard");
            this.BindThemeBorder(rowBorder, hasConflict ? "Theme.Warning" : "Theme.BorderSubtle");

            var rowGrid = new Grid();
            rowGrid.SetColumnDefinitions("*,Auto,Auto,136");
            rowGrid.ColumnSpacing = 8.0f;

            var lblAct = new TextBlock(actId);
            lblAct.FontSize = 11.5f;
            lblAct.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lblAct, "Theme.TextPrimary");
            UIElement.SetGridColumn(lblAct, 0);
            rowGrid.AddChild(lblAct);

            var lblCtx = new TextBlock("[" + ctx + "]");
            lblCtx.FontSize = 10.5f;
            lblCtx.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lblCtx, "Theme.TextMuted");
            UIElement.SetGridColumn(lblCtx, 1);
            rowGrid.AddChild(lblCtx);

            if (hasConflict) {
                var warnTxt = new TextBlock(this.BpLoc("LblKbConflict", "Conflict", "键位冲突"));
                warnTxt.FontSize = 10.5f;
                warnTxt.FontWeight = "SemiBold";
                warnTxt.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(warnTxt, "Theme.Warning");
                UIElement.SetGridColumn(warnTxt, 2);
                rowGrid.AddChild(warnTxt);
            }

            bool isRec = (this._recordingKbActionId == actId && this._recordingKbContext == ctx);
            string btnTxt = isRec
                ? this.BpLoc("LblPressShortcut", "Press Key... (Esc)", "请按键... (Esc)")
                : (chordDisp.Length > 0 ? chordDisp : "Unbound");
            var bindBtn = this.MakeTinyButton(
                btnTxt,
                "Click then press new key chord to rebind",
                isRec ? "Theme.Warning" : "Theme.BgInput",
                isRec ? "Theme.TextOnAccent" : "Theme.AccentHover",
                "");
            bindBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
            string capAct = actId;
            string capCtx = ctx;
            bindBtn.Click += (object s, RoutedEventArgs e) => {
                if (self._recordingKbActionId == capAct && self._recordingKbContext == capCtx) {
                    self._recordingKbActionId = "";
                    self._recordingKbContext = "";
                } else {
                    self._recordingKbActionId = capAct;
                    self._recordingKbContext = capCtx;
                }
                self.RebuildEditorPreferencesKeybindingRows();
            };
            UIElement.SetGridColumn(bindBtn, 3);
            rowGrid.AddChild(bindBtn);

            rowBorder.Child = rowGrid;
            this._prefKbRowsPanel.AddChild(rowBorder);
        }

        if (this._lblPrefConflictSummary != null) {
            this._lblPrefConflictSummary.Text = conflictCount > 0
                ? (EditorMath.IntToStr(conflictCount) + " " + this.BpLoc("LblConflictsSuffix", "conflicts", "处冲突"))
                : this.BpLoc("LblNoKbConflicts", "0 conflicts", "无冲突");
            this.BindThemeForeground(this._lblPrefConflictSummary, conflictCount > 0 ? "Theme.Warning" : "Theme.Success");
        }
    }

    public void RefreshEditorPreferencesModalUi() {
        if (this._editorPreferencesCard == null) { return; }
        this.StylePrefTogglePill(this._btnPrefThemeDark, this._activeThemeId == "DarkSlate");
        this.StylePrefTogglePill(this._btnPrefThemeMidnight, this._activeThemeId == "Midnight");
        this.StylePrefTogglePill(this._btnPrefThemeLight, this._activeThemeId == "Light");
        this.StylePrefTogglePill(this._btnPrefThemeHC, this._activeThemeId == "HighContrast");

        bool isZh = this.ActiveLanguageCode != null && this.ActiveLanguageCode.StartsWith("zh");
        this.StylePrefTogglePill(this._btnPrefLangEn, !isZh);
        this.StylePrefTogglePill(this._btnPrefLangZh, isZh);

        if (this._btnPrefPieTintToggle != null) {
            this._btnPrefPieTintToggle.SetContent(this._pieTintEnabled
                ? this.BpLoc("LblEnabled", "Enabled", "已开启")
                : this.BpLoc("LblDisabled", "Off", "已关闭"));
            this.BindThemeBackground(this._btnPrefPieTintToggle, this._pieTintEnabled ? "Theme.Success" : "Theme.BgInput");
            this.BindThemeForeground(this._btnPrefPieTintToggle, this._pieTintEnabled ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }

        if (this._btnPrefAutoSaveToggle != null) {
            this._btnPrefAutoSaveToggle.SetContent(this._autoSaveEnabledUi
                ? this.BpLoc("LblEnabled", "Enabled", "已启用")
                : this.BpLoc("LblDisabled", "Disabled", "已停用"));
            this.BindThemeBackground(this._btnPrefAutoSaveToggle, this._autoSaveEnabledUi ? "Theme.Success" : "Theme.BgInput");
            this.BindThemeForeground(this._btnPrefAutoSaveToggle, this._autoSaveEnabledUi ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        int curSec = EditorMath.RoundToInt(this._autoSaveIntervalSecUi);
        this.StylePrefTogglePill(this._btnPrefAutoSave30, this._autoSaveEnabledUi && curSec == 30);
        this.StylePrefTogglePill(this._btnPrefAutoSave60, this._autoSaveEnabledUi && curSec == 60);
        this.StylePrefTogglePill(this._btnPrefAutoSave120, this._autoSaveEnabledUi && curSec == 120);
        this.StylePrefTogglePill(this._btnPrefAutoSave300, this._autoSaveEnabledUi && curSec == 300);

        int curFly = EditorMath.RoundToInt(this._flySpeed);
        this.StylePrefTogglePill(this._btnPrefFly4, curFly == 4);
        this.StylePrefTogglePill(this._btnPrefFly8, curFly == 8);
        this.StylePrefTogglePill(this._btnPrefFly16, curFly == 16);
        this.StylePrefTogglePill(this._btnPrefFly32, curFly == 32);

        this.StylePrefTogglePill(this._btnPrefPresetUnity, this._activeKeybindingPreset == "UnityUe");
        this.StylePrefTogglePill(this._btnPrefPresetGodot, this._activeKeybindingPreset == "Godot");
        this.StylePrefTogglePill(this._btnPrefPresetBlender, this._activeKeybindingPreset == "Blender");

        this.RebuildEditorPreferencesKeybindingRows();
    }

    public void HostOpenEditorPreferences() {
        if (this._editorPreferencesCard == null) {
            this.BuildEditorPreferencesModal();
        }
        this._recordingKbActionId = "";
        this._recordingKbContext = "";
        this.RefreshEditorPreferencesModalUi();
        this.ShowStudioModal("editor_preferences", this._editorPreferencesCard, this.EditorPreferencesPopup, true);
    }

    public void HostCloseEditorPreferences() {
        this._recordingKbActionId = "";
        this._recordingKbContext = "";
        this.CloseStudioModal("editor_preferences");
    }

    public bool IsEditorPreferencesVisible() {
        return this.EditorPreferencesPopup != null && this.EditorPreferencesPopup.IsOpen;
    }

    internal Border _saveCustomLayoutCard;
    internal TextBox _saveLayoutNameBox;

    public void HostSetCustomLayouts(string newlineList) {
        var next = new string[0];
        if (newlineList != null && newlineList.Length > 0) {
            string[] lines = newlineList.Replace("\r", "").Split("\n");
            for (int i = 0; i < lines.Length; i += 1) {
                string t = lines[i].Trim();
                if (t.Length > 0) { next.Push(t); }
            }
        }
        this._customLayoutNames = next;
        this.BuildTopMenuBar();
        this.EnsureWideShelfLayoutMenuOption();
    }

    private Border _seqTrackPickerCard;

    public void HostOpenSequencerTrackPicker(int entityId, string entityName, string clipPath, int channels) {
        var self = this;
        if (this._seqTrackPickerCard != null) {
            this.CloseStudioModal("seq_track_picker");
            this._seqTrackPickerCard.DisposeSubtree();
        }
        var card = new Border();
        this._seqTrackPickerCard = card;
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.BorderFocus");
        card.BorderThickness = new Thickness(1.0f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(16.0f);
        card.Width = 400.0f;
        var layout = new StackPanel();
        layout.Spacing = 8.0f;
        var title = new TextBlock(this.BpLoc("BindSeqProperty", "Choose animation property", "选择动画属性"));
        title.FontWeight = "Bold";
        title.FontSize = 14.0f;
        this.BindThemeForeground(title, "Theme.TextPrimary");
        var target = new TextBlock(entityName + "  /  " + clipPath);
        target.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(target, "Theme.TextSecondary");
        layout.AddChild(title);
        layout.AddChild(target);

        string[] groups = new string[3];
        groups[0] = "Position"; groups[1] = "Rotation"; groups[2] = "Scale";
        string[] names = new string[3];
        names[0] = this.BpLoc("SeqBindPosition", "Position", "位置");
        names[1] = this.BpLoc("SeqBindRotation", "Rotation", "旋转");
        names[2] = this.BpLoc("SeqBindScale", "Scale", "缩放");
        string[] axes = new string[3];
        axes[0] = "X"; axes[1] = "Y"; axes[2] = "Z";
        int bit = 1;
        Button first = null;
        for (int group = 0; group < 3; group += 1) {
            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 8.0f;
            for (int axis = 0; axis < 3; axis += 1) {
                if ((channels / bit) % 2 == 1) {
                    string prop = "Transform/" + groups[group] + "." + axes[axis];
                    var choice = this.MakeMiniButton(names[group] + " " + axes[axis], prop,
                        "Theme.BgInput", "Theme.TextPrimary", "");
                    choice.Width = 100.0f;
                    choice.Height = 24.0f;
                    choice.Click += (object sender, RoutedEventArgs e) => {
                        self.CloseStudioModal("seq_track_picker");
                        self.DispatchCommand("seq_bind_track", self.EncodePayloadPair("entityId", EditorMath.IntToStr(entityId)) +
                            self.EncodePayloadPair("assetPath", clipPath) + self.EncodePayloadPair("propPath", prop));
                    };
                    row.AddChild(choice);
                    if (first == null) { first = choice; }
                }
                bit *= 2;
            }
            layout.AddChild(row);
        }
        var cancel = this.MakeMiniButton(this.LocText("BtnCancel", "Cancel"), "", "Theme.BgInput", "Theme.TextSecondary", "");
        cancel.HorizontalAlignment = HorizontalAlignment.Right;
        cancel.Click += (object sender, RoutedEventArgs e) => { self.CloseStudioModal("seq_track_picker"); };
        layout.AddChild(cancel);
        card.Child = layout;
        this.ShowStudioModal("seq_track_picker", card, null, true);
        if (first != null) { first.Focus(); }
    }

    private TextBox _newSceneName;
    private TextBlock _newSceneError;
    private string _newSceneFolder = "";

    public void OpenNewSceneModal(string folder) {
        var self = this;
        this._newSceneFolder = folder == null ? "" : folder;
        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.BorderFocus");
        card.BorderThickness = new Thickness(1.0f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(16.0f);
        card.Width = 390.0f;
        var layout = new StackPanel();
        layout.Spacing = 10.0f;
        var title = new TextBlock(this.LocText("MenuNewScene", "New Scene"));
        title.FontSize = 14.0f;
        title.FontWeight = "Bold";
        this.BindThemeForeground(title, "Theme.TextPrimary");
        layout.AddChild(title);
        this._newSceneName = new TextBox();
        this.StyleStudioTextBox(this._newSceneName);
        this._newSceneName.Height = 26.0f;
        this._newSceneName.PlaceholderText = this.BpLoc("NewScenePlaceholder",
            "Scene name (optional)", "场景名称（可留空）");
        this._newSceneName.KeyDown += (object sender, KeyEventArgs e) => {
            if (e.Key == KeyCode.Enter) { self.CommitNewSceneModal(); e.Handled = true; }
        };
        layout.AddChild(this._newSceneName);
        this._newSceneError = new TextBlock("");
        this.BindThemeForeground(this._newSceneError, "Theme.Danger");
        this._newSceneError.TextWrapping = TextWrapping.Wrap;
        this._newSceneError.Visibility = Visibility.Collapsed;
        layout.AddChild(this._newSceneError);
        var actions = new StackPanel();
        actions.Orientation = Orientation.Horizontal;
        actions.HorizontalAlignment = HorizontalAlignment.Right;
        actions.Spacing = 8.0f;
        var cancel = this.MakeMiniButton(this.LocText("BtnCancel", "Cancel"), "", "Theme.BgInput", "Theme.TextSecondary", "");
        cancel.Click += (object sender, RoutedEventArgs e) => { self.CloseStudioModal("new_scene"); };
        var create = this.MakeMiniButton(this.BpLoc("BtnCreateScene", "Create", "创建"), "", "Theme.Accent", "Theme.TextOnAccent", "");
        create.Click += (object sender, RoutedEventArgs e) => { self.CommitNewSceneModal(); };
        actions.AddChild(cancel);
        actions.AddChild(create);
        layout.AddChild(actions);
        card.Child = layout;
        this.ShowStudioModal("new_scene", card, null, true);
        this._newSceneName.Focus();
    }

    internal void CommitNewSceneModal() {
        string name = this._newSceneName.Text == null ? "" : this._newSceneName.Text.Trim();
        this.DispatchCommand("new_scene", this.EncodePayloadPair("assetPath", this._newSceneFolder) +
            this.EncodePayloadPair("extra.sceneName", name));
    }

    public void HostNewSceneResult(string error) {
        if (this._activeStudioModalId != "new_scene") { return; }
        if (error == null || error.Length == 0) {
            this.CloseStudioModal("new_scene");
        } else {
            this._newSceneError.Text = error;
            this._newSceneError.Visibility = Visibility.Visible;
            this._newSceneName.Focus();
            this._newSceneName.SelectAll();
        }
    }

    private void BuildSaveCustomLayoutModal() {
        var self = this;
        this.SaveCustomLayoutPopup = this.MakeModalPopupCompatShim();
        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgCard");
        this.BindThemeBorder(card, "Theme.BorderFocus");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(16.0f);
        card.Width = 400.0f;

        var layout = new StackPanel();
        layout.Orientation = Orientation.Vertical;
        layout.Spacing = 10.0f;

        var hdr = new TextBlock(this.BpLoc("SaveLayoutModalTitle", "Save Current Layout As...", "另存当前工作区布局"));
        hdr.FontSize = 13.5f;
        hdr.FontWeight = "Bold";
        this.BindThemeForeground(hdr, "Theme.TextPrimary");

        this._saveLayoutNameBox = new TextBox();
        this.StyleStudioTextBox(this._saveLayoutNameBox);
        this._saveLayoutNameBox.Height = 26.0f;
        this._saveLayoutNameBox.FontSize = 12.0f;
        this._saveLayoutNameBox.PlaceholderText = "My_Level_Art_Layout";
        this._saveLayoutNameBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                self.CommitSaveCustomLayoutFromModal();
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                self.HostCloseSaveCustomLayoutModal();
                ke.Handled = true;
            }
        };

        var foot = new StackPanel();
        foot.Orientation = Orientation.Horizontal;
        foot.HorizontalAlignment = HorizontalAlignment.Right;
        foot.Spacing = 8.0f;

        var btnCancel = this.MakeMiniButton(this.LocText("BtnCancel", "Cancel"), "Cancel", "Theme.BgInput", "Theme.TextSecondary", "");
        btnCancel.Height = 26.0f;
        btnCancel.Padding = new Thickness(12.0f, 2.0f, 12.0f, 2.0f);
        btnCancel.Click += (object s, RoutedEventArgs e) => { self.HostCloseSaveCustomLayoutModal(); };

        var btnSave = this.MakeMiniButton(this.BpLoc("BtnSaveShort", "Save", "保存"), "Save Named Layout", "Theme.Accent", "Theme.TextOnAccent", "");
        btnSave.Height = 26.0f;
        btnSave.Padding = new Thickness(14.0f, 2.0f, 14.0f, 2.0f);
        btnSave.Click += (object s, RoutedEventArgs e) => { self.CommitSaveCustomLayoutFromModal(); };

        foot.AddChild(btnCancel);
        foot.AddChild(btnSave);

        layout.AddChild(hdr);
        layout.AddChild(this._saveLayoutNameBox);
        layout.AddChild(foot);
        card.Child = layout;
        this._saveCustomLayoutCard = card;
    }

    internal void CommitSaveCustomLayoutFromModal() {
        string nm = (this._saveLayoutNameBox != null && this._saveLayoutNameBox.Text != null)
            ? this._saveLayoutNameBox.Text.Trim()
            : "";
        if (nm.Length == 0) { nm = "Custom_Layout"; }
        this.HostCloseSaveCustomLayoutModal();
        this.DispatchCommand("save_custom_layout", this.EncodePayloadPair("textPayload", nm));
    }

    public void HostOpenSaveCustomLayoutModal() {
        if (this._saveCustomLayoutCard == null) {
            this.BuildSaveCustomLayoutModal();
        }
        if (this._saveLayoutNameBox != null) {
            this._saveLayoutNameBox.Text = "Custom_Layout";
        }
        this.ShowStudioModal("save_custom_layout", this._saveCustomLayoutCard, this.SaveCustomLayoutPopup, true);
        if (this._saveLayoutNameBox != null) {
            this._saveLayoutNameBox.Focus();
            this._saveLayoutNameBox.SelectAll();
        }
    }

    public void HostCloseSaveCustomLayoutModal() {
        this.CloseStudioModal("save_custom_layout");
    }

    internal void ApplyLocalizedModalsAndSafetyUi() {
        if (this.QuickOpenSearchBox != null) {
            this.QuickOpenSearchBox.PlaceholderText = this.LocText("QuickOpenPlaceholder", "Type to search assets, entities, or >commands...");
        }
        if (this.QuickOpenHeaderText != null) {
            this.QuickOpenHeaderText.Text = this._quickOpenCommandOnly
                ? this.LocText("CommandPaletteTitle", "Command Palette (Ctrl+Shift+P)")
                : this.LocText("QuickOpenTitle", "Quick Open (Ctrl+P)");
        }
        if (this._undoHistoryTitleText != null) {
            this._undoHistoryTitleText.Text = this.LocText("PaneHistory", "Undo History");
        }
        if (this.DeleteImpactTitleText != null) {
            this.DeleteImpactTitleText.Text = this.LocText("DeleteModalTitle", "Confirm Asset Deletion");
        }
        if (this._dirtyCloseTitleText != null) {
            this._dirtyCloseTitleText.Text = this.LocText("DirtyCloseTitle", "Unsaved Document Changes");
        }
        if (this._btnDirtyCloseSave != null) {
            this._btnDirtyCloseSave.SetContent(this.BpLoc("BtnSaveShort", "Save", "保存"));
        }
        if (this._btnDirtyCloseDiscard != null) {
            this._btnDirtyCloseDiscard.SetContent(this.LocText("BtnDontSave", "Don't Save"));
        }
        if (this._btnDirtyCloseCancel != null) {
            this._btnDirtyCloseCancel.SetContent(this.LocText("BtnCancel", "Cancel"));
        }
        if (this.CrashRecoveryTitleText != null) {
            this.CrashRecoveryTitleText.Text = this.LocText("CrashRecoveryTitle", "Auto-Save Recovery Available");
        }
        if (this._aboutTitleText != null) {
            this._aboutTitleText.Text = this.LocText("MenuAbout", "About AeroStudio");
        }
        if (this._aboutSubtitleText != null) {
            this._aboutSubtitleText.Text = this.BpLoc(
                "AboutSubtitle",
                "AeroStudio v3.0 — Unified 2D / 3D / UI Game & Authoring Workbench",
                "AeroStudio v3.0 — 一体化 2D / 3D / UI 游戏与创作工作台");
        }
        if (this._aboutBodyText != null) {
            this._aboutBodyText.Text = this.BpLoc(
                "AboutBody",
                "• Decoupled Zero-RTTI (/GR-) AeroEngine 2D/3D Runtime + DXGI Zero-Copy IPC\n• Self-Hosted AeroGUI2 XAML Designer 4.0 + RealScript Live Sandbox & LSP\n• Vector Skeletal Motion Deck (.amob), Sequencer (.aseq) & Visual Graph (.agraph)\n• One-Click Standalone Player Bundle & Native C++17 AOT Shipping Pipeline",
                "• 零 RTTI (/GR-) AeroEngine 2D/3D 双后端运行时 + DXGI 零拷贝共享纹理\n• 自举 AeroGUI2 XAML Designer 4.0 + RealScript 实时热重载与语言服务\n• 矢量骨骼状态机动效台 (.amob)、过场时间轴 (.aseq) 与状态/着色器图 (.agraph)\n• 一键导出独立运行包 (.aeropak) 与原生 C++17 AOT 发行工程");
        }
        if (this._btnAboutClose != null) {
            this._btnAboutClose.SetContent(this.LocText("BtnClose", "Close"));
        }
    }
}
