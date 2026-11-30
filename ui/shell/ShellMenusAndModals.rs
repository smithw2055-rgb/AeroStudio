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
        btn.SetToolTip(fallbackTip);
        btn.FontSize = 11.0f;
        btn.Height = 24.0f;
        btn.Padding = new Thickness(8.0f, 1.0f, 8.0f, 1.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(btn, "Theme.BorderSubtle");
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
        btn.SetToolTip(fallbackTip);
        btn.FontSize = 11.0f;
        btn.Height = 24.0f;
        btn.Padding = new Thickness(7.0f, 1.0f, 7.0f, 1.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(btn, "Theme.BorderSubtle");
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

    private Button MakeIconButton(string iconName, string tipText, string bgTok, string iconTok, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var btn = new Button();
        btn.SetToolTip(tipText);
        btn.Width = 26.0f;
        btn.Height = 24.0f;
        btn.Padding = new Thickness(0.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(btn, "Theme.BorderSubtle");
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        this.ApplyColorOrThemeBg(btn, bgTok);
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
        btn.Height = 24.0f;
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
        tb.Padding = new Thickness(0.0f, 2.0f, 6.0f, 2.0f);
        tb.ClipToBounds = true;
        tb.VerticalAlignment = VerticalAlignment.Stretch;
        return tb;
    }

    private Separator MakeToolbarSeparator() {
        var sep = new Separator();
        sep.Width = 1.0f;
        sep.Height = 16.0f;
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
        btn.Width = 22.0f;
        btn.Height = 22.0f;
        btn.Padding = new Thickness(0.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(btn, "Theme.BorderSubtle");
        btn.HorizontalContentAlignment = HorizontalAlignment.Center;
        btn.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(btn, "Theme.BgInput");
        this.MarkButtonLocalChrome(btn);
        this.SetPureIconButtonContent(btn, "close", "Theme.TextSecondary", 10.0f);
        return btn;
    }

    private MenuItem MakeMenuAction(string label, string gesture, string cmd) {
        var self = this;
        string capturedCmd = cmd;
        var mi = new MenuItem(label);
        mi.FontSize = 11.5f;
        mi.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.BindThemeForeground(mi, "Theme.TextSecondary");
        this.AttachCleanMenuSubmenuHook(mi);
        if (gesture != null && gesture.Length > 0) {
            mi.InputGestureText = gesture;
        }
        if (capturedCmd != null && capturedCmd.Length > 0) {
            mi.Click += (object s, RoutedEventArgs e) => {
                if (capturedCmd == "save_hotreload") { self.RequestSaveScript(); }
                else if (capturedCmd == "save_xaml") { self.RequestSaveXaml(); }
                else if (capturedCmd == "save_all") { self.RequestSaveAll(); }
                else if (capturedCmd == "open_quick_open") { self.HostOpenQuickOpen(false); }
                else if (capturedCmd == "open_command_palette") { self.HostOpenQuickOpen(true); }
                else if (capturedCmd == "code_format") { self.RequestCodeFormat(); }
                else { self.DispatchCommand(capturedCmd, ""); }
            };
        }
        return mi;
    }

    private MenuItem MakeTopMenu(string label) {
        var mi = new MenuItem(label);
        mi.FontSize = 11.5f;
        mi.Height = 18.0f;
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

        this._miFile = this.MakeTopMenu(this.LocText("MenuFile", "File"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuProjectHub", "Project Hub..."), "", "open_project_hub"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuProjectSettings", "Project Settings..."), "", "open_project_settings"));
        this._miFile.AddItem(new Separator());
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewScene", "New Scene"), "", "new_scene"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewScript", "New Script"), "", "new_script"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewMaterial", "New Material (.amat)"), "", "new_material"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuNewSequencer", "New Sequencer (.aseq)"), "", "new_sequencer"));
        this._miFile.AddItem(new Separator());
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveScene", "Save Scene"), "Ctrl+S", "save_scene"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveXaml", "Save XAML"), "", "save_xaml"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveAll", "Save All"), "Ctrl+Shift+S", "save_all"));
        this._miFile.AddItem(new Separator());
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuSaveLayout", "Save Layout"), "", "save_layout"));
        this._miFile.AddItem(this.MakeMenuAction(this.LocText("MenuQuickOpen", "Quick Open..."), "Ctrl+P", "open_quick_open"));

        this._miEdit = this.MakeTopMenu(this.LocText("MenuEdit", "Edit"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnUndo", "Undo"), "Ctrl+Z", "undo"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnRedo", "Redo"), "Ctrl+Y", "redo"));
        this._miEdit.AddItem(new Separator());
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnDup", "Duplicate"), "Ctrl+D", "duplicate_entity"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("BtnDel", "Delete"), "Del", "delete_entity"));
        this._miEdit.AddItem(new Separator());
        var kbSub = new MenuItem(this.LocText("MenuKeybindingPreset", "Keybinding Preset"));
        kbSub.FontSize = 11.5f;
        kbSub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.AttachCleanMenuSubmenuHook(kbSub);
        var miUnity = new MenuItem(this.LocText("PresetUnityUe", "Unity / UE")); miUnity.FontSize = 11.5f;
        miUnity.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("UnityUe"); };
        var miGodot = new MenuItem(this.LocText("PresetGodot", "Godot")); miGodot.FontSize = 11.5f;
        miGodot.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("Godot"); };
        var miBlender = new MenuItem(this.LocText("PresetBlender", "Blender")); miBlender.FontSize = 11.5f;
        miBlender.Click += (object s, RoutedEventArgs e) => { self.HostSelectKeybindingPreset("Blender"); };
        kbSub.AddItem(miUnity);
        kbSub.AddItem(miGodot);
        kbSub.AddItem(miBlender);
        this._miEdit.AddItem(kbSub);
        this._miEdit.AddItem(new Separator());
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("MenuFormatScript", "Format Script"), "Shift+Alt+F", "code_format"));
        this._miEdit.AddItem(this.MakeMenuAction(this.LocText("MenuCommandPalette", "Command Palette..."), "Ctrl+Shift+P", "open_command_palette"));

        this._miEntity = this.MakeTopMenu(this.LocText("MenuEntity", "Entity"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateEmpty", "Create Empty"), "", "create_empty"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePointLight", "Create Point Light"), "", "create_point_light"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSpotLight", "Create Spot Light"), "", "create_spot_light"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateWorldEnv", "Create World Environment"), "", "create_world_env"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateAudioSource", "Create Audio Source"), "", "create_audio_source"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuCreateTilemap", "Create 2D Tilemap"), "", "create_tilemap"));
        this._miEntity.AddItem(new Separator());
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuExtractPrefab", "Extract Subtree to Prefab"), "", "extract_prefab"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuFocusSelected", "Focus Selected"), "F", "focus_selected"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuFrameAll", "Frame All"), "", "frame_all"));
        this._miEntity.AddItem(this.MakeMenuAction(this.LocText("MenuSnapToSurface", "Snap to Surface Below"), "", "snap_selected_to_surface"));

        this._miView = this.MakeTopMenu(this.LocText("MenuView", "View"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("BtnToggle2D3D", "3D / 2D"), "", "toggle_2d_3d"));
        var shadeSub = new MenuItem(this.LocText("MenuShadingMode", "Shading Mode"));
        shadeSub.FontSize = 11.5f;
        shadeSub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.AttachCleanMenuSubmenuHook(shadeSub);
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
        this._miView.AddItem(new Separator());
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneOutliner", "Outliner"), "", "focus_pane_outliner"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneInspector", "Inspector"), "", "focus_pane_inspector"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneAssets", "Assets"), "", "focus_pane_assets"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneViewport", "Scene Viewport"), "", "focus_pane_viewport"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneGameViewport", "Game Viewport"), "", "focus_pane_game_viewport"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneScript", "Code (.rs)"), "", "focus_pane_script"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneXaml", "XAML Split Designer"), "", "focus_pane_xaml"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneConsole", "Console & Diagnostics"), "", "focus_pane_console"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneDebugger", "Debugger"), "", "focus_pane_debugger"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneProfiler", "Profiler & Rewind"), "", "focus_pane_profiler"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneHistory", "Undo History"), "", "focus_pane_history"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneValidator", "Project Validator"), "", "focus_pane_validator"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("PaneTilemapPalette", "Tilemap Palette"), "", "focus_pane_tilemap_palette"));
        this._miView.AddItem(new Separator());
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuMaximizePane", "Maximize / Restore Active Pane"), "Shift+Space", "pane_maximize"));
        this._miView.AddItem(this.MakeMenuAction(this.LocText("MenuResetLayout", "Reset Dock Layout"), "", "reset_layout"));

        var langSub = new MenuItem(this.LocText("MenuLanguage", "Language"));
        langSub.FontSize = 11.5f;
        langSub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.AttachCleanMenuSubmenuHook(langSub);
        var miEn = new MenuItem("English"); miEn.FontSize = 11.5f; miEn.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("en"); self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "en")); };
        var miZh = new MenuItem("简体中文"); miZh.FontSize = 11.5f; miZh.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("zh"); self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "zh")); };
        var miJp = new MenuItem("日本語"); miJp.FontSize = 11.5f; miJp.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("jp"); self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "jp")); };
        var miAr = new MenuItem("عربي"); miAr.FontSize = 11.5f; miAr.Click += (object s, RoutedEventArgs e) => { self.SelectLanguageByCode("ar"); self.DispatchCommand("language_changed", self.EncodePayloadPair("textPayload", "ar")); };
        langSub.AddItem(miEn);
        langSub.AddItem(miZh);
        langSub.AddItem(miJp);
        langSub.AddItem(miAr);
        this._miView.AddItem(langSub);

        this._miWindow = new MenuItem(this.LocText("MenuWindow", "Window"));
        this._miWindow.FontSize = 11.5f;
        this._miWindow.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.BindThemeForeground(this._miWindow, "Theme.TextSecondary");
        this.AttachCleanMenuSubmenuHook(this._miWindow);
        var presetSub = new MenuItem(this.LocText("MenuLayoutPresets", "Layout Presets"));
        presetSub.FontSize = 11.5f;
        presetSub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.AttachCleanMenuSubmenuHook(presetSub);
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetDefault", "Default"), "", "layout_preset_default"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("Preset2D", "2D"), "", "layout_preset_2d"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetAnimation", "Animation"), "", "layout_preset_animation"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetScripting", "Scripting"), "", "layout_preset_scripting"));
        presetSub.AddItem(this.MakeMenuAction(this.LocText("PresetTall", "Tall"), "", "layout_preset_tall"));
        this._miWindow.AddItem(presetSub);

        var themeSub = new MenuItem(this.LocText("MenuTheme", "Theme"));
        themeSub.FontSize = 11.5f;
        themeSub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.AttachCleanMenuSubmenuHook(themeSub);
        themeSub.AddItem(this.MakeMenuAction(this.LocText("ThemeDarkSlate", "Dark Slate"), "", "theme_dark_slate"));
        themeSub.AddItem(this.MakeMenuAction(this.LocText("ThemeMidnight", "Midnight"), "", "theme_midnight"));
        themeSub.AddItem(this.MakeMenuAction(this.LocText("ThemeLight", "Light"), "", "theme_light"));
        themeSub.AddItem(this.MakeMenuAction(this.LocText("ThemeHighContrast", "High Contrast"), "", "theme_high_contrast"));
        this._miWindow.AddItem(themeSub);
        this._miWindow.AddItem(new Separator());
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuSaveLayout", "Save Layout"), "", "save_layout"));
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuResetLayout", "Reset Dock Layout"), "", "reset_layout"));
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuMaximizePane", "Maximize / Restore Active Pane"), "Shift+Space", "pane_maximize"));
        this._miWindow.AddItem(new Separator());
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuTearOffActivePane", "Tear Off Active Pane"), "", "toggle_tearoff_pane"));
        var tearSub = new MenuItem(this.LocText("MenuTearOffPane", "Tear Off Pane"));
        tearSub.FontSize = 11.5f;
        tearSub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.AttachCleanMenuSubmenuHook(tearSub);
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneOutliner", "Outliner"), "", "tearoff_pane:outliner"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneInspector", "Inspector"), "", "tearoff_pane:inspector"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneAssets", "Assets"), "", "tearoff_pane:assets"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneViewport", "Scene Viewport"), "", "tearoff_pane:viewport"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneGameViewport", "Game Viewport"), "", "tearoff_pane:game_viewport"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneScript", "Code (.rs)"), "", "tearoff_pane:script"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneXaml", "XAML Split Designer"), "", "tearoff_pane:xaml"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneConsole", "Console & Diagnostics"), "", "tearoff_pane:console"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneGraph", "Visual Graph (.agraph)"), "", "tearoff_pane:agraph"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneSequencer", "Sequencer"), "", "tearoff_pane:sequencer"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneProfiler", "Profiler & Rewind"), "", "tearoff_pane:profiler"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneDebugger", "Debugger"), "", "tearoff_pane:debugger"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneHistory", "Undo History"), "", "tearoff_pane:history"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneValidator", "Project Validator"), "", "tearoff_pane:validator"));
        tearSub.AddItem(this.MakeMenuAction(this.LocText("PaneTilemapPalette", "Tilemap Palette"), "", "tearoff_pane:tilemap_palette"));
        this._miWindow.AddItem(tearSub);
        this._miWindow.AddItem(this.MakeMenuAction(this.LocText("MenuRedockAllPanes", "Redock All Panes"), "", "redock_all_panes"));
        this._miView.AddItem(new Separator());
        this._miView.AddItem(this._miWindow);

        this._miBuild = this.MakeTopMenu(this.LocText("MenuBuild", "Build"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnPlay", "Play"), "F5", "toggle_play"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnPause", "Pause"), "", "pause"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnStep", "Step"), "", "step"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnStop", "Stop"), "", "stop"));
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnSave", "Save & HotReload"), "", "save_hotreload"));
        this._miBuild.AddItem(new Separator());
        this.ToolsMenu = new MenuItem(this.LocText("MenuTools", "Tools"));
        this.ToolsMenu.FontSize = 11.5f;
        this.ToolsMenu.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.AttachCleanMenuSubmenuHook(this.ToolsMenu);
        this.PluginsMenu = new MenuItem(this.LocText("MenuPlugins", "Plugins"));
        this.PluginsMenu.FontSize = 11.5f;
        this.PluginsMenu.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        this.AttachCleanMenuSubmenuHook(this.PluginsMenu);
        this.RebuildPluginsMenuItems();
        this.ToolsMenu.AddItem(this.PluginsMenu);
        this.ToolsMenu.AddItem(this.MakeMenuAction(this.LocText("BtnScanProject", "Validate Project"), "", "validate_project"));
        this.ToolsMenu.AddItem(this.MakeMenuAction(this.LocText("MenuAutoSaveNow", "Auto-Save Snapshot Now"), "", "autosave_now"));
        this._miBuild.AddItem(this.ToolsMenu);
        this._miBuild.AddItem(new Separator());
        this._miBuild.AddItem(this.MakeMenuAction(this.LocText("BtnExportAot", "AOT"), "", "export_aot"));

        this._miHelp = this.MakeTopMenu(this.LocText("MenuHelp", "Help"));
        this._miHelp.AddItem(this.MakeMenuAction(this.LocText("MenuCommandPalette", "Command Palette..."), "Ctrl+Shift+P", "open_command_palette"));
        this._miHelp.AddItem(this.MakeMenuAction(this.LocText("MenuAbout", "About AeroStudio"), "", "show_about"));

        this.TopMenuBar.AddItem(this._miFile);
        this.TopMenuBar.AddItem(this._miEdit);
        this.TopMenuBar.AddItem(this._miEntity);
        this.TopMenuBar.AddItem(this._miView);
        this.TopMenuBar.AddItem(this._miBuild);
        this.TopMenuBar.AddItem(this._miHelp);
    }

    private void BuildQuickOpenPalette() {
        var self = this;
        this.QuickOpenPopup = new Popup();
        this.QuickOpenPopup.PlacementTarget = this.LayoutRoot;
        this.QuickOpenPopup.Placement = "Bottom";
        this.QuickOpenPopup.HorizontalOffset = 320.0f;
        this.QuickOpenPopup.VerticalOffset = -560.0f;
        this.QuickOpenPopup.StaysOpen = false;

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.BorderStrong");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(10.0f);
        card.Width = 520.0f;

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
        this.QuickOpenPopup.Child = card;
    }

    private void OpenQuickOpenInternal(bool commandOnly) {
        this._quickOpenCommandOnly = commandOnly;
        if (this.QuickOpenHeaderText != null) {
            this.QuickOpenHeaderText.Text = commandOnly
                ? this.LocText("CommandPaletteTitle", "Command Palette (Ctrl+Shift+P)")
                : this.LocText("QuickOpenTitle", "Quick Open (Ctrl+P)");
        }
        if (this.QuickOpenSearchBox != null) {
            this.QuickOpenSearchBox.Text = commandOnly ? ">" : "";
        }
        this.RebuildQuickOpenResults();
        if (this.QuickOpenPopup != null) {
            this.QuickOpenPopup.IsOpen = true;
        }
        if (this.QuickOpenSearchBox != null) {
            this.QuickOpenSearchBox.Focus();
        }
    }

    public void HostOpenQuickOpen(bool commandOnly) {
        this._pendingAssetPickPropPath = "";
        this.OpenQuickOpenInternal(commandOnly);
    }

    public void HostOpenQuickOpenForAssetSlot(string propPath) {
        this._pendingAssetPickPropPath = propPath == null ? "" : propPath;
        this.OpenQuickOpenInternal(false);
    }

    public void HostCloseQuickOpen() {
        this._pendingAssetPickPropPath = "";
        if (this.QuickOpenPopup != null) {
            this.QuickOpenPopup.IsOpen = false;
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
        this.HostCloseQuickOpen();
        if (kind == "Asset" && targetProp.Length > 0) {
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
            else if (payload == "save_xaml") { this.RequestSaveXaml(); }
            else if (payload == "save_all") { this.RequestSaveAll(); }
            else if (payload == "code_format") { this.RequestCodeFormat(); }
            else if (payload == "code_complete") { this.RequestCodeComplete(); }
            else { this.DispatchCommand(payload, ""); }
        }
    }

    private void AddQuickOpenRow(string kind, string label, string payload, int entityId, string tagColor) {
        if (this._qoMatchKinds.Length >= 24) { return; }
        var self = this;
        string capKind = kind;
        string capPayload = payload;
        int capEid = entityId;
        this._qoMatchKinds.Push(kind);
        this._qoMatchPayloads.Push(payload);
        this._qoMatchEntityIds.Push(entityId);

        var btn = new Button();
        btn.SetContent("[" + kind + "] " + label);
        btn.FontSize = 11.5f;
        btn.Height = 24.0f;
        btn.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        btn.CornerRadius = new CornerRadius(4.0f);
        btn.BorderThickness = new Thickness(1.0f);
        btn.HorizontalAlignment = HorizontalAlignment.Stretch;
        btn.HorizontalContentAlignment = HorizontalAlignment.Left;
        this.BindThemeBackground(btn, "Theme.BgInput");
        this.BindThemeBorder(btn, "Theme.BorderSubtle");
        this.ApplyColorOrThemeFg(btn, tagColor);
        this.MarkButtonLocalChrome(btn);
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
        this.QuickOpenResultsList.ClearChildren();
        this._qoMatchKinds = new string[0];
        this._qoMatchPayloads = new string[0];
        this._qoMatchEntityIds = new int[0];

        string raw = (this.QuickOpenSearchBox != null && this.QuickOpenSearchBox.Text != null) ? this.QuickOpenSearchBox.Text.Trim() : "";
        bool cmdOnly = this._quickOpenCommandOnly;
        if (raw.StartsWith(">")) {
            cmdOnly = true;
            raw = raw.Substring(1).Trim();
        }
        string q = raw.ToLower();
        bool matPickMode = !cmdOnly && this._pendingAssetPickPropPath != null && this._pendingAssetPickPropPath.StartsWith("material:");
        string matPickSlot = matPickMode ? this._pendingAssetPickPropPath.Substring(9) : "";

        if (!cmdOnly) {
            for (int i = 0; i < this._assetPaths.Length; i += 1) {
                string p = this._assetPaths[i];
                string k = this._assetKinds[i];
                if (matPickMode && !this.MatchesMaterialQuickOpenSlot(p, k, matPickSlot)) {
                    continue;
                }
                if (q.Length == 0 || p.ToLower().Contains(q) || k.ToLower().Contains(q)) {
                    this.AddQuickOpenRow("Asset", p + " (" + k + ")", p, 0, "Theme.AccentHover");
                }
            }
            if (!matPickMode) {
                for (int i = 0; i < this._outlinerIds.Length; i += 1) {
                    string nm = this._outlinerNames[i];
                    if (q.Length == 0 || nm.ToLower().Contains(q)) {
                        this.AddQuickOpenRow("Entity", nm, nm, this._outlinerIds[i], "Theme.Success");
                    }
                }
            }
        }
        if (matPickMode) {
            return;
        }

        string[] cmdIds = new string[38];
        string[] cmdLabels = new string[38];
        cmdIds[0] = "save_scene"; cmdLabels[0] = "File: Save Active Scene";
        cmdIds[1] = "save_all"; cmdLabels[1] = "File: Save All (Scene + Script + XAML)";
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

    private void BuildProjectHubModal() {
        var self = this;
        this.ProjectHubPopup = new Popup();
        this.ProjectHubPopup.PlacementTarget = this.LayoutRoot;
        this.ProjectHubPopup.Placement = "Bottom";
        this.ProjectHubPopup.HorizontalOffset = 260.0f;
        this.ProjectHubPopup.VerticalOffset = -560.0f;
        this.ProjectHubPopup.StaysOpen = false;

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.BorderStrong");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(12.0f);
        card.Width = 560.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("26,Auto,Auto,170");
        layout.RowSpacing = 8.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        var hdrTxt = new TextBlock(this.LocText("ProjectHubTitle", "Project Hub — Recent Projects & Templates"));
        hdrTxt.FontSize = 13.0f;
        hdrTxt.FontWeight = "Bold";
        this.BindThemeForeground(hdrTxt, "Theme.AccentHover");
        hdrTxt.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(hdrTxt, 0);
        var closeBtn = this.MakeIconCloseButton("Close Project Hub (Esc)");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectHub(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(hdrTxt);
        hdrRow.AddChild(closeBtn);

        var createStack = new StackPanel();
        createStack.Orientation = Orientation.Vertical;
        createStack.Spacing = 5.0f;
        UIElement.SetGridRow(createStack, 1);
        var newLbl = new TextBlock("Create New Project from Template:");
        newLbl.FontSize = 11.5f;
        newLbl.FontWeight = "Bold";
        this.BindThemeForeground(newLbl, "Theme.TextSecondary");
        var nameRow = new StackPanel();
        nameRow.Orientation = Orientation.Horizontal;
        nameRow.Spacing = 6.0f;
        this.HubProjectNameBox = new TextBox();
        this.HubProjectNameBox.PlaceholderText = "Project Name (e.g. MyAeroGame)";
        this.HubProjectNameBox.Text = "MyAeroGame";
        this.HubProjectNameBox.Width = 220.0f;
        this.HubProjectNameBox.Height = 24.0f;
        this.HubProjectNameBox.FontSize = 11.5f;
        this.HubProjectDirBox = new TextBox();
        this.HubProjectDirBox.PlaceholderText = "Optional target folder path...";
        this.HubProjectDirBox.Width = 290.0f;
        this.HubProjectDirBox.Height = 24.0f;
        this.HubProjectDirBox.FontSize = 11.5f;
        nameRow.AddChild(this.HubProjectNameBox);
        nameRow.AddChild(this.HubProjectDirBox);

        var tplBtns = new StackPanel();
        tplBtns.Orientation = Orientation.Horizontal;
        tplBtns.Spacing = 6.0f;
        var btnBlank = this.MakeMiniButton("Blank", "Create Blank Project", "Theme.BgInput", "Theme.TextSecondary", "");
        btnBlank.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate("hub_create_blank"); };
        var btn2D = this.MakeMiniButton("Platformer 2D", "Create 2D Platformer Template Project", "Theme.Success", "Theme.TextOnAccent", "");
        btn2D.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate("hub_create_platformer2d"); };
        var btn3D = this.MakeMiniButton("Action 3D", "Create 3D Action Template Project", "Theme.Accent", "Theme.TextOnAccent", "");
        btn3D.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate("hub_create_action3d"); };
        var btnUi = this.MakeMiniButton("UI App", "Create AeroGUI2 UI App Template Project", "Theme.Purple", "Theme.TextOnAccent", "");
        btnUi.Click += (object s, RoutedEventArgs e) => { self.TriggerHubCreate("hub_create_uiapp"); };
        tplBtns.AddChild(btnBlank);
        tplBtns.AddChild(btn2D);
        tplBtns.AddChild(btn3D);
        tplBtns.AddChild(btnUi);
        createStack.AddChild(newLbl);
        createStack.AddChild(nameRow);
        createStack.AddChild(tplBtns);

        var recLbl = new TextBlock("Recent Projects:");
        recLbl.FontSize = 11.5f;
        recLbl.FontWeight = "Bold";
        this.BindThemeForeground(recLbl, "Theme.TextMuted");
        UIElement.SetGridRow(recLbl, 2);

        var recScroll = new ScrollViewer();
        UIElement.SetGridRow(recScroll, 3);
        this.ProjectHubRecentList = new StackPanel();
        this.ProjectHubRecentList.Orientation = Orientation.Vertical;
        this.ProjectHubRecentList.Spacing = 4.0f;
        recScroll.Content = this.ProjectHubRecentList;

        layout.AddChild(hdrRow);
        layout.AddChild(createStack);
        layout.AddChild(recLbl);
        layout.AddChild(recScroll);
        card.Child = layout;
        this.ProjectHubPopup.Child = card;
    }

    public void TriggerHubCreate(string cmd) {
        string pName = (this.HubProjectNameBox != null && this.HubProjectNameBox.Text != null) ? this.HubProjectNameBox.Text.Trim() : "MyAeroGame";
        string pDir = (this.HubProjectDirBox != null && this.HubProjectDirBox.Text != null) ? this.HubProjectDirBox.Text.Trim() : "";
        string payload = this.EncodePayloadPair("projectName", pName) + this.EncodePayloadPair("projectDir", pDir);
        this.DispatchCommand(cmd, payload);
    }

    private void BuildProjectSettingsModal() {
        var self = this;
        this.ProjectSettingsPopup = new Popup();
        this.ProjectSettingsPopup.PlacementTarget = this.LayoutRoot;
        this.ProjectSettingsPopup.Placement = "Bottom";
        this.ProjectSettingsPopup.HorizontalOffset = 240.0f;
        this.ProjectSettingsPopup.VerticalOffset = -570.0f;
        this.ProjectSettingsPopup.StaysOpen = false;

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.Success");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(12.0f);
        card.Width = 580.0f;

        var layout = new Grid();
        layout.SetRowDefinitions("26,Auto,160,30");
        layout.RowSpacing = 8.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        UIElement.SetGridRow(hdrRow, 0);
        var hdrTxt = new TextBlock(this.LocText("ProjectSettingsTitle", "Project Settings (project.aeroproj)"));
        hdrTxt.FontSize = 13.0f;
        hdrTxt.FontWeight = "Bold";
        this.BindThemeForeground(hdrTxt, "Theme.Success");
        hdrTxt.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(hdrTxt, 0);
        var closeBtn = this.MakeIconCloseButton("Close Project Settings (Esc)");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectSettings(); };
        UIElement.SetGridColumn(closeBtn, 1);
        hdrRow.AddChild(hdrTxt);
        hdrRow.AddChild(closeBtn);

        var genStack = new StackPanel();
        genStack.Orientation = Orientation.Vertical;
        genStack.Spacing = 5.0f;
        UIElement.SetGridRow(genStack, 1);

        var r1 = new StackPanel();
        r1.Orientation = Orientation.Horizontal;
        r1.Spacing = 8.0f;
        var lName = new TextBlock("Project Name:"); lName.FontSize = 11.5f; lName.Width = 110.0f; this.BindThemeForeground(lName, "Theme.TextSecondary"); lName.VerticalAlignment = VerticalAlignment.Center;
        this.ProjSettingsNameBox = new TextBox();
        this.ProjSettingsNameBox.Width = 220.0f;
        this.ProjSettingsNameBox.Height = 24.0f;
        this.ProjSettingsNameBox.FontSize = 11.5f;
        r1.AddChild(lName);
        r1.AddChild(this.ProjSettingsNameBox);

        var r2 = new StackPanel();
        r2.Orientation = Orientation.Horizontal;
        r2.Spacing = 8.0f;
        var lScene = new TextBlock("Startup Scene:"); lScene.FontSize = 11.5f; lScene.Width = 110.0f; this.BindThemeForeground(lScene, "Theme.TextSecondary"); lScene.VerticalAlignment = VerticalAlignment.Center;
        this.ProjSettingsStartupSceneBox = new TextBox();
        this.ProjSettingsStartupSceneBox.Width = 300.0f;
        this.ProjSettingsStartupSceneBox.Height = 24.0f;
        this.ProjSettingsStartupSceneBox.FontSize = 11.5f;
        r2.AddChild(lScene);
        r2.AddChild(this.ProjSettingsStartupSceneBox);

        var r3 = new StackPanel();
        r3.Orientation = Orientation.Horizontal;
        r3.Spacing = 8.0f;
        this.ProjSettingsOfpaToggle = this.MakeMiniButton("Text-OFPA Shards: OFF", "Save Scenes as One-File-Per-Actor Shards (entities/<id>.aent)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.ProjSettingsOfpaToggle.Click += (object s, RoutedEventArgs e) => {
            self._projSettingsOfpaEnabled = !self._projSettingsOfpaEnabled;
            self.UpdateOfpaToggleVisual();
        };
        r3.AddChild(this.ProjSettingsOfpaToggle);

        genStack.AddChild(r1);
        genStack.AddChild(r2);
        genStack.AddChild(r3);

        var cols = new Grid();
        cols.SetColumnDefinitions("*,*");
        cols.ColumnSpacing = 8.0f;
        UIElement.SetGridRow(cols, 2);

        var inCard = new Border();
        this.BindThemeBackground(inCard, "Theme.BgPanel");
        this.BindThemeBorder(inCard, "Theme.Border");
        inCard.BorderThickness = new Thickness(1.0f);
        inCard.Padding = new Thickness(6.0f);
        UIElement.SetGridColumn(inCard, 0);
        var inScroll = new ScrollViewer();
        this.ProjSettingsInputList = new StackPanel();
        this.ProjSettingsInputList.Orientation = Orientation.Vertical;
        this.ProjSettingsInputList.Spacing = 3.0f;
        inScroll.Content = this.ProjSettingsInputList;
        inCard.Child = inScroll;

        var physCard = new Border();
        this.BindThemeBackground(physCard, "Theme.BgPanel");
        this.BindThemeBorder(physCard, "Theme.Border");
        physCard.BorderThickness = new Thickness(1.0f);
        physCard.Padding = new Thickness(6.0f);
        UIElement.SetGridColumn(physCard, 1);
        var physScroll = new ScrollViewer();
        this.ProjSettingsPhysicsLayersList = new StackPanel();
        this.ProjSettingsPhysicsLayersList.Orientation = Orientation.Vertical;
        this.ProjSettingsPhysicsLayersList.Spacing = 3.0f;
        physScroll.Content = this.ProjSettingsPhysicsLayersList;
        physCard.Child = physScroll;

        cols.AddChild(inCard);
        cols.AddChild(physCard);

        var footBar = new StackPanel();
        footBar.Orientation = Orientation.Horizontal;
        footBar.Spacing = 8.0f;
        UIElement.SetGridRow(footBar, 3);
        var saveBtn = this.MakeMiniButton("Save project.aeroproj", "Save Project Settings to project.aeroproj", "Theme.Success", "Theme.TextOnAccent", "");
        saveBtn.Click += (object s, RoutedEventArgs e) => {
            string pName = self.ProjSettingsNameBox.Text == null ? "" : self.ProjSettingsNameBox.Text.Trim();
            string sc = self.ProjSettingsStartupSceneBox.Text == null ? "" : self.ProjSettingsStartupSceneBox.Text.Trim();
            string payload = self.EncodePayloadPair("projectName", pName)
                + self.EncodePayloadPair("startupScene", sc)
                + self.EncodePayloadPair("useOfpa", self._projSettingsOfpaEnabled ? "1" : "0")
                + self.EncodePayloadPair("extra.hasUseOfpa", "1");
            self.DispatchCommand("save_project_settings", payload);
        };
        var doneBtn = this.MakeMiniButton(this.LocText("BtnClose", "Close"), "Close Settings Dialog", "Theme.BgInput", "Theme.TextSecondary", "");
        doneBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseProjectSettings(); };
        footBar.AddChild(saveBtn);
        footBar.AddChild(doneBtn);

        layout.AddChild(hdrRow);
        layout.AddChild(genStack);
        layout.AddChild(cols);
        layout.AddChild(footBar);
        card.Child = layout;
        this.ProjectSettingsPopup.Child = card;
    }

    public void UpdateOfpaToggleVisual() {
        if (this.ProjSettingsOfpaToggle == null) { return; }
        this.ProjSettingsOfpaToggle.SetContent(this._projSettingsOfpaEnabled ? "Text-OFPA Shards: ON" : "Text-OFPA Shards: OFF");
        this.BindThemeBackground(this.ProjSettingsOfpaToggle, this._projSettingsOfpaEnabled ? "Theme.Success" : "Theme.BgInput");
        this.BindThemeForeground(this.ProjSettingsOfpaToggle, this._projSettingsOfpaEnabled ? "Theme.TextOnAccent" : "Theme.TextSecondary");
    }

    public void HostOpenProjectHub() {
        if (this.ProjectHubPopup != null) { this.ProjectHubPopup.IsOpen = true; }
    }
    public void HostCloseProjectHub() {
        if (this.ProjectHubPopup != null) { this.ProjectHubPopup.IsOpen = false; }
    }
    public bool IsProjectHubVisible() {
        return this.ProjectHubPopup != null && this.ProjectHubPopup.IsOpen;
    }

    public void HostClearRecentProjects() {
        this._recentProjNames = new string[0];
        this._recentProjDirs = new string[0];
    }

    public void HostAddRecentProject(string name, string dirPath) {
        this._recentProjNames.Push(name == null ? "Project" : name);
        this._recentProjDirs.Push(dirPath == null ? "" : dirPath);
    }

    public void HostCommitRecentProjects() {
        if (this.ProjectHubRecentList == null) { return; }
        this.ProjectHubRecentList.ClearChildren();
        var self = this;
        if (this._recentProjNames.Length == 0) {
            var empty = new TextBlock("No recent projects recorded yet.");
            empty.FontSize = 11.0f;
            this.BindThemeForeground(empty, "Theme.TextMuted");
            this.ProjectHubRecentList.AddChild(empty);
            return;
        }
        for (int i = 0; i < this._recentProjNames.Length; i += 1) {
            string pName = this._recentProjNames[i];
            string pDir = this._recentProjDirs[i];
            string capDir = pDir;
            var btn = new Button();
            btn.SetContent(pName + "  (" + pDir + ")");
            btn.FontSize = 11.0f;
            btn.Height = 24.0f;
            btn.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
            btn.CornerRadius = new CornerRadius(4.0f);
            btn.BorderThickness = new Thickness(1.0f);
            btn.HorizontalAlignment = HorizontalAlignment.Stretch;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            this.BindThemeBackground(btn, "Theme.BgInput");
            this.BindThemeBorder(btn, "Theme.BorderSubtle");
            this.BindThemeForeground(btn, "Theme.TextSecondary");
            this.MarkButtonLocalChrome(btn);
            btn.Click += (object s, RoutedEventArgs e) => {
                self.HostCloseProjectHub();
                self.DispatchCommand("hub_open_recent", self.EncodePayloadPair("projectDir", capDir));
            };
            this.ProjectHubRecentList.AddChild(btn);
        }
    }

    public void HostOpenProjectSettings() {
        if (this.ProjectSettingsPopup != null) { this.ProjectSettingsPopup.IsOpen = true; }
    }
    public void HostCloseProjectSettings() {
        if (this.ProjectSettingsPopup != null) { this.ProjectSettingsPopup.IsOpen = false; }
    }
    public bool IsProjectSettingsVisible() {
        return this.ProjectSettingsPopup != null && this.ProjectSettingsPopup.IsOpen;
    }

    public void HostSetProjectSettings(string name, string startupScene, bool useOfpa, string renderMode) {
        this._projSettingsOfpaEnabled = useOfpa;
        if (this.ProjSettingsNameBox != null) { this.ProjSettingsNameBox.Text = name == null ? "" : name; }
        if (this.ProjSettingsStartupSceneBox != null) { this.ProjSettingsStartupSceneBox.Text = startupScene == null ? "" : startupScene; }
        this.UpdateOfpaToggleVisual();
    }

    public void HostClearProjectInputBindings() {
        if (this.ProjSettingsInputList != null) {
            this.ProjSettingsInputList.ClearChildren();
            var hdr = new TextBlock("InputMap Bindings:");
            hdr.FontSize = 11.0f;
            hdr.FontWeight = "Bold";
            this.BindThemeForeground(hdr, "Theme.AccentHover");
            this.ProjSettingsInputList.AddChild(hdr);
        }
    }

    public void HostAddProjectInputBinding(string actionName, string keysCsv, string axisName) {
        if (this.ProjSettingsInputList == null) { return; }
        string txt = actionName + " : [" + (keysCsv == null ? "" : keysCsv) + "]";
        if (axisName != null && axisName.Length > 0) { txt = txt + " -> " + axisName; }
        var tb = new TextBlock(txt);
        tb.FontSize = 10.5f;
        this.BindThemeForeground(tb, "Theme.TextSecondary");
        this.ProjSettingsInputList.AddChild(tb);
    }

    public void HostCommitProjectInputBindings() {}

    public void HostClearPhysicsLayers() {
        if (this.ProjSettingsPhysicsLayersList != null) {
            this.ProjSettingsPhysicsLayersList.ClearChildren();
            var hdr = new TextBlock("Physics Layers (0..7):");
            hdr.FontSize = 11.0f;
            hdr.FontWeight = "Bold";
            this.BindThemeForeground(hdr, "Theme.Success");
            this.ProjSettingsPhysicsLayersList.AddChild(hdr);
        }
    }

    public void HostAddPhysicsLayer(int idx, string name) {
        if (this.ProjSettingsPhysicsLayersList == null) { return; }
        var tb = new TextBlock("Layer " + EditorMath.IntToStr(idx) + ": " + (name == null ? "" : name));
        tb.FontSize = 10.5f;
        this.BindThemeForeground(tb, "Theme.TextSecondary");
        this.ProjSettingsPhysicsLayersList.AddChild(tb);
    }

    public void HostCommitPhysicsLayers() {}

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
            var none = new MenuItem(this.LocText("MenuNoPlugins", "(No plugins discovered)"));
            none.FontSize = 11.0f;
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
                    var sub = new MenuItem(seg);
                    sub.FontSize = 11.5f;
                    sub.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
                    this.BindThemeForeground(sub, "Theme.TextSecondary");
                    this.AttachCleanMenuSubmenuHook(sub);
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

    public void AppendPluginContextMenuItems(ContextMenu cm, string targetName, string assetPathPayload) {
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
            var mi = new MenuItem(lbl);
            mi.FontSize = 11.5f;
            mi.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
            this.BindThemeForeground(mi, "Theme.TextSecondary");
            if (sc != null && sc.Length > 0) {
                mi.InputGestureText = sc;
            }
            mi.Click += (object s, RoutedEventArgs e) => {
                string payload = capAsset.Length > 0 ? self.EncodePayloadPair("assetPath", capAsset) : "";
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
        if (this.MainDock == null || this._pluginPaneIds == null) { return; }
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
        this.DeleteImpactPopup = new Popup();
        this.DeleteImpactPopup.PlacementTarget = this.LayoutRoot;
        this.DeleteImpactPopup.Placement = "Bottom";
        this.DeleteImpactPopup.HorizontalOffset = 300.0f;
        this.DeleteImpactPopup.VerticalOffset = -520.0f;
        this.DeleteImpactPopup.StaysOpen = false;

        var card = new Border();
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.Danger");
        card.BorderThickness = new Thickness(1.5f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.Padding = new Thickness(12.0f);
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
        this.DeleteImpactPopup.Child = card;
    }

    public void HostOpenDeleteImpactModal(string relPath, string guidStr, string pipeSeparatedRefs) {
        this._pendingDeleteAssetPath = relPath == null ? "" : relPath;
        if (this.DeleteImpactTitleText != null) {
            this.DeleteImpactTitleText.Text = this.LocText("DeleteModalTitle", "Confirm Asset Deletion");
        }
        if (this.DeleteImpactRefsList != null) {
            this.DeleteImpactRefsList.ClearChildren();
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
        if (this.DeleteImpactPopup != null) {
            this.DeleteImpactPopup.IsOpen = true;
        }
    }

    public void HostCloseDeleteImpactModal() {
        if (this.DeleteImpactPopup != null) {
            this.DeleteImpactPopup.IsOpen = false;
        }
    }

    public bool IsDeleteImpactModalVisible() {
        return this.DeleteImpactPopup != null && this.DeleteImpactPopup.IsOpen;
    }

    public int DeleteImpactReferencerCount() {
        return this.DeleteImpactRefsList != null ? this.DeleteImpactRefsList.Children().Length : 0;
    }
}
