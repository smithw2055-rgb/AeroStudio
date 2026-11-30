module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    private Grid BuildSceneViewportPane() {
        var self = this;
        this.SceneViewport = new ViewportSurface();
        this.SceneViewport.TextureUri = "viewport://scene_main";
        this.SceneViewport.OverlayBadgeText = "3D Perspective | Lit | Edit Mode";
        this.SceneViewport.GizmoRenderCallback = (DrawingContext dc) => {
            self.RenderOrientationCubeOverlay(dc);
        };
        this.SceneViewport.ViewportPointerDown += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerDown(e);
        };
        this.SceneViewport.ViewportPointerMove += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerMove(e);
        };
        this.SceneViewport.ViewportPointerUp += (object s, ViewportInputEventArgs e) => {
            self.OnViewportPointerUp(e);
        };
        this.SceneViewport.ViewportWheel += (object s, ViewportInputEventArgs e) => {
            self.OnViewportWheel(e);
        };
        this.SceneViewport.KeyDown += (object s, KeyEventArgs e) => {
            self.OnViewportKeyDown(e);
        };
        this.SceneViewport.KeyUp += (object s, KeyEventArgs e) => {
            self.OnViewportKeyUp(e);
        };
        this.BuildViewportContextMenu();

        var outerVpHost = new Grid();
        outerVpHost.SetRowDefinitions("34,*");

        var vpHeaderBar = new Border();
        this.BindThemeBackground(vpHeaderBar, "Theme.BgHeader");
        this.BindThemeBorder(vpHeaderBar, "Theme.Border");
        vpHeaderBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        UIElement.SetGridRow(vpHeaderBar, 0);

        var vpHeaderGrid = new Grid();
        vpHeaderGrid.SetColumnDefinitions("*,Auto");
        vpHeaderGrid.ColumnSpacing = 6.0f;

        var vpLeftBar = this.MakeStandardToolBar();
        vpLeftBar.BorderThickness = new Thickness(0.0f);
        UIElement.SetGridColumn(vpLeftBar, 0);

        this._btnVpSpace = this.MakeTinyButton("World", "Toggle World / Local Transform Gizmo Space (X)", "Theme.BgInput", "Theme.TextSecondary", "toggle_gizmo_space");
        this.SetDualIconButtonContent(this._btnVpSpace, "world", "BtnSpaceWorld", "World", "Theme.TextSecondary", "Theme.TextSecondary", 11.5f);
        this._btnVpPivot = this.MakeTinyButton("Pivot", "Toggle Pivot / Center Gizmo Origin (Z)", "Theme.BgInput", "Theme.TextSecondary", "toggle_gizmo_pivot_mode");
        this.SetDualIconButtonContent(this._btnVpPivot, "pivot", "BtnPivotModePivot", "Pivot", "Theme.TextSecondary", "Theme.TextSecondary", 11.5f);
        this._btnVpSurfaceSnap = this.MakeCompactIconButton("surface_snap", "Toggle Surface Snap (V)", "Theme.BgInput", "Theme.TextSecondary", "gizmo_toggle_surface_snap");
        this._btnVpSnapStep = this.MakeTinyButton("0.5", "Cycle Translate / Rotate / Scale Snap Steps", "Theme.BgInput", "Theme.TextSecondary", "cycle_snap_step");
        this.SetIconChipContent(this._btnVpSnapStep, "snap", "0.5", "Theme.TextMuted", "Theme.TextSecondary", 11.0f);
        this._btnVpGrid = this.MakeCompactIconButton("grid", "Toggle Scene Viewport World Grid", "Theme.Accent", "Theme.TextOnAccent", "toggle_grid");
        this._btnVpColliders2D = this.MakeCompactIconButton("collider_2d", "Toggle 2D Collider Gizmo Overlays", "Theme.BgInput", "Theme.TextSecondary", "toggle_2d_colliders");
        this._btnVpCollidersAll = this.MakeCompactIconButton("collider", "Toggle 2D & 3D Collider Wireframes", "Theme.BgInput", "Theme.TextSecondary", "toggle_collider_gizmos");
        this._btnVpCamGizmos = this.MakeCompactIconButton("camera", "Toggle Camera Frustum Gizmos", "Theme.BgInput", "Theme.TextSecondary", "toggle_camera_gizmos");
        this._btnVpLightGizmos = this.MakeCompactIconButton("light", "Toggle Light Gizmos", "Theme.BgInput", "Theme.TextSecondary", "toggle_light_gizmos");

        vpLeftBar.AddItem(this._btnVpSpace);
        vpLeftBar.AddItem(this._btnVpPivot);
        vpLeftBar.AddItem(this._btnVpSurfaceSnap);
        vpLeftBar.AddItem(this._btnVpSnapStep);
        vpLeftBar.AddItem(this.MakeToolbarSeparator());
        vpLeftBar.AddItem(this._btnVpGrid);
        vpLeftBar.AddItem(this._btnVpColliders2D);
        vpLeftBar.AddItem(this._btnVpCollidersAll);
        vpLeftBar.AddItem(this._btnVpCamGizmos);
        vpLeftBar.AddItem(this._btnVpLightGizmos);

        var vpRightBar = this.MakeStandardToolBar();
        vpRightBar.BorderThickness = new Thickness(0.0f);
        vpRightBar.HorizontalAlignment = HorizontalAlignment.Right;
        UIElement.SetGridColumn(vpRightBar, 1);

        this._btnVpShading = this.MakeTinyButton("Lit", "Cycle Viewport Shading Mode (Lit/Unlit/Wire/Normals/ID)", "Theme.BgInput", "Theme.TextSecondary", "shading_cycle");
        this.SetDualIconButtonContent(this._btnVpShading, "shading", "ShadeLit", "Lit", "Theme.AccentHover", "Theme.TextPrimary", 11.5f);
        this._btnVpFlySpeed = this.MakeTinyButton("8.0", "Viewport Fly Speed (RMB + Wheel to Adjust, Click to Reset)", "Theme.BgInput", "Theme.TextSecondary", "set_fly_speed");
        this.SetIconChipContent(this._btnVpFlySpeed, "speed", "8.0", "Theme.TextMuted", "Theme.TextSecondary", 11.0f);
        this._btnVpKeymap = this.MakeTinyButton("Unity", "Cycle Keybinding Preset (Unity/UE, Godot, Blender)", "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetIconChipContent(this._btnVpKeymap, "keyboard", "Unity", "Theme.TextMuted", "Theme.TextSecondary", 11.5f);
        this._btnVpKeymap.Click += (object s, RoutedEventArgs e) => {
            string nextP = "Godot";
            if (self._activeKeybindingPreset == "Godot") { nextP = "Blender"; }
            else if (self._activeKeybindingPreset == "Blender") { nextP = "UnityUe"; }
            self.HostSelectKeybindingPreset(nextP);
        };
        vpRightBar.AddItem(this._btnVpShading);
        vpRightBar.AddItem(this._btnVpFlySpeed);
        vpRightBar.AddItem(this._btnVpKeymap);

        vpHeaderGrid.AddChild(vpLeftBar);
        vpHeaderGrid.AddChild(vpRightBar);
        vpHeaderBar.Child = vpHeaderGrid;
        outerVpHost.AddChild(vpHeaderBar);

        var sceneVpHost = new Grid();
        UIElement.SetGridRow(sceneVpHost, 1);
        sceneVpHost.AddChild(this.SceneViewport);
        this.RestyleViewportOverlayBadge(this.SceneViewport, true);

        this.TilemapToolStrip = new Border();
        this.BindThemeBackground(this.TilemapToolStrip, "Theme.OverlayBg");
        this.BindThemeBorder(this.TilemapToolStrip, "Theme.Border");
        this.TilemapToolStrip.BorderThickness = new Thickness(1.0f);
        this.TilemapToolStrip.CornerRadius = new CornerRadius(5.0f);
        this.TilemapToolStrip.Padding = new Thickness(4.0f, 3.0f, 4.0f, 3.0f);
        this.TilemapToolStrip.Margin = new Thickness(8.0f);
        this.TilemapToolStrip.HorizontalAlignment = HorizontalAlignment.Left;
        this.TilemapToolStrip.VerticalAlignment = VerticalAlignment.Top;
        this.TilemapToolStrip.Visibility = Visibility.Collapsed;
        var tmStack = new StackPanel();
        tmStack.Orientation = Orientation.Horizontal;
        tmStack.Spacing = 2.0f;
        this._btnTmOff = this.MakeCompactIconButton("close", "Disable 2D Tilemap Paint Tool", "Theme.BgHover", "Theme.TextSecondary", "tilemap_mode_off");
        this._btnTmBrush = this.MakeCompactIconButton("brush", "2D Tilemap Brush Paint Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_brush");
        this._btnTmEraser = this.MakeCompactIconButton("eraser", "2D Tilemap Eraser Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_eraser");
        this._btnTmRect = this.MakeCompactIconButton("rect_fill", "2D Tilemap Rectangle Fill Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_rect");
        this._btnTmFlood = this.MakeCompactIconButton("flood_fill", "2D Tilemap Flood Fill Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_flood");
        this._btnTmEyedropper = this.MakeCompactIconButton("eyedropper", "2D Tilemap Eyedropper Mode", "Theme.BgInput", "Theme.TextSecondary", "tilemap_mode_eyedropper");
        this._btnTmTile1 = this.MakeTinyButton("T1", "Select Tile ID 1", "Theme.Accent", "Theme.TextOnAccent", "tilemap_tile_1");
        this._btnTmTile2 = this.MakeTinyButton("T2", "Select Tile ID 2", "Theme.BgInput", "Theme.TextSecondary", "tilemap_tile_2");
        this._btnTmPalette = this.MakeTinyButton("Palette", "Open Tilemap Palette Pane", "Theme.BgInput", "Theme.TextSecondary", "focus_pane_tilemap_palette");
        this.SetDualIconButtonContent(this._btnTmPalette, "tilemap", "PaneTilemapPalette", "Palette", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
        tmStack.AddChild(this._btnTmOff);
        tmStack.AddChild(this._btnTmBrush);
        tmStack.AddChild(this._btnTmEraser);
        tmStack.AddChild(this._btnTmRect);
        tmStack.AddChild(this._btnTmFlood);
        tmStack.AddChild(this._btnTmEyedropper);
        tmStack.AddChild(this.MakeToolbarSeparator());
        tmStack.AddChild(this._btnTmTile1);
        tmStack.AddChild(this._btnTmTile2);
        tmStack.AddChild(this._btnTmPalette);
        this.TilemapToolStrip.Child = tmStack;
        sceneVpHost.AddChild(this.TilemapToolStrip);

        this.CameraPipOverlay = new Border();
        this.BindThemeBackground(this.CameraPipOverlay, "Theme.OverlayBg");
        this.BindThemeBorder(this.CameraPipOverlay, "Theme.BorderStrong");
        this.CameraPipOverlay.BorderThickness = new Thickness(1.0f);
        this.CameraPipOverlay.CornerRadius = new CornerRadius(6.0f);
        this.CameraPipOverlay.Padding = new Thickness(5.0f);
        this.CameraPipOverlay.Margin = new Thickness(10.0f);
        this.CameraPipOverlay.Width = 192.0f;
        this.CameraPipOverlay.HorizontalAlignment = HorizontalAlignment.Right;
        this.CameraPipOverlay.VerticalAlignment = VerticalAlignment.Bottom;
        this.CameraPipOverlay.IsHitTestVisible = false;
        this.CameraPipOverlay.Visibility = Visibility.Collapsed;
        var pipStack = new StackPanel();
        pipStack.Orientation = Orientation.Vertical;
        pipStack.Spacing = 3.0f;
        var pipHdrGrid = new Grid();
        pipHdrGrid.SetColumnDefinitions("*,Auto");
        this.CameraPipTitleText = new TextBlock("Camera Preview");
        this.CameraPipTitleText.FontSize = 10.5f;
        this.CameraPipTitleText.FontWeight = "Bold";
        this.BindThemeForeground(this.CameraPipTitleText, "Theme.AccentHover");
        UIElement.SetGridColumn(this.CameraPipTitleText, 0);
        var pipMetaBadge = new TextBlock("FOV 55° · 16:9");
        pipMetaBadge.FontSize = 9.5f;
        pipMetaBadge.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this.BindThemeForeground(pipMetaBadge, "Theme.TextMuted");
        pipMetaBadge.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(pipMetaBadge, 1);
        pipHdrGrid.AddChild(this.CameraPipTitleText);
        pipHdrGrid.AddChild(pipMetaBadge);
        this.CameraPipImage = new Image();
        this.CameraPipImage.FlowDirection = "LeftToRight";
        this.CameraPipImage.Source = "viewport://game_main";
        this.CameraPipImage.Stretch = Stretch.Fill;
        this.CameraPipImage.Width = 180.0f;
        this.CameraPipImage.Height = 101.0f;
        pipStack.AddChild(pipHdrGrid);
        pipStack.AddChild(this.CameraPipImage);
        this.CameraPipOverlay.Child = pipStack;
        sceneVpHost.AddChild(this.CameraPipOverlay);
        outerVpHost.AddChild(sceneVpHost);
        return outerVpHost;
    }

    private Grid BuildGameViewportPane() {
        var self = this;
        var outer = new Grid();
        outer.SetRowDefinitions("32,*");

        var gameBar = this.MakeStandardToolBar();
        UIElement.SetGridRow(gameBar, 0);

        this._btnGamePreset = this.MakeTinyButton(this.LocText("GamePresetFree", "Free Aspect"), this.LocText("TipGamePreset", "Cycle Game Viewport Aspect / Resolution Preset"), "Theme.BgInput", "Theme.TextSecondary", "game_preset_cycle");
        this.SetIconChipContent(this._btnGamePreset, "scene", this.LocText("GamePresetFree", "Free Aspect"), "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        var presetMenu = new ContextMenu();
        this.PrepareCleanContextMenu(presetMenu);
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePresetFree", "Free Aspect"), "", "game_preset_free"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset1080p", "16:9 (1920x1080)"), "", "game_preset_1080p"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset720p", "1280x720"), "", "game_preset_720p"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset16x10", "16:10"), "", "game_preset_16_10"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset4x3", "4:3"), "", "game_preset_4_3"));
        presetMenu.AddItem(this.MakeMenuAction(this.LocText("GamePreset9x16", "9:16"), "", "game_preset_9_16"));
        this._btnGamePreset.ContextMenu = presetMenu;

        this._btnGameMute = this.MakeTinyButton(this.LocText("BtnMuteAudio", "Mute"), this.LocText("TipMuteAudio", "Mute / Unmute Play Audio"), "Theme.BgInput", "Theme.TextSecondary", "toggle_game_mute");
        this._btnGameStats = this.MakeTinyButton(this.LocText("BtnStatsHud", "Stats"), this.LocText("TipStatsHud", "Toggle Live Game Viewport Stats HUD"), "Theme.BgInput", "Theme.TextSecondary", "toggle_game_stats_hud");
        this._btnGameMaxOnPlay = this.MakeTinyButton(this.LocText("BtnMaximizeOnPlay", "Max on Play"), this.LocText("TipMaximizeOnPlay", "Maximize Game Viewport on Play"), "Theme.BgInput", "Theme.TextSecondary", "toggle_game_maximize_on_play");

        this.GamePresetResolutionText = new TextBlock("");
        this.GamePresetResolutionText.FontSize = 10.5f;
        this.GamePresetResolutionText.VerticalAlignment = VerticalAlignment.Center;
        this.GamePresetResolutionText.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);
        this.BindThemeForeground(this.GamePresetResolutionText, "Theme.TextMuted");

        gameBar.AddItem(this._btnGamePreset);
        gameBar.AddItem(this.MakeToolbarSeparator());
        gameBar.AddItem(this._btnGameMute);
        gameBar.AddItem(this._btnGameStats);
        gameBar.AddItem(this._btnGameMaxOnPlay);
        gameBar.AddItem(this.GamePresetResolutionText);
        outer.AddChild(gameBar);

        this.GameViewportStage = new Grid();
        this.GameViewportStage.ClipToBounds = true;
        this.GameViewportStage.FlowDirection = "LeftToRight";
        this.BindThemeBackground(this.GameViewportStage, "Theme.BgCanvas");
        UIElement.SetGridRow(this.GameViewportStage, 1);

        this.GameViewport = new ViewportSurface();
        this.GameViewport.TextureUri = "viewport://game_main";
        this.GameViewport.OverlayBadgeText = "Interactive UI Preview | Edit Mode";
        this.GameViewport.FlowDirection = "LeftToRight";
        this.GameViewport.HorizontalAlignment = HorizontalAlignment.Stretch;
        this.GameViewport.VerticalAlignment = VerticalAlignment.Stretch;
        this.GameViewport.ViewportPointerDown += (object s, ViewportInputEventArgs e) => {
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX))
                + self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY))
                + self.EncodePayloadPair("button", EditorMath.IntToStr(e.Button))
                + self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_down", pl);
        };
        this.GameViewport.ViewportPointerMove += (object s, ViewportInputEventArgs e) => {
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX))
                + self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY))
                + self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_move", pl);
        };
        this.GameViewport.ViewportPointerUp += (object s, ViewportInputEventArgs e) => {
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX))
                + self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY))
                + self.EncodePayloadPair("button", EditorMath.IntToStr(e.Button))
                + self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_pointer_up", pl);
        };
        this.GameViewport.ViewportWheel += (object s, ViewportInputEventArgs e) => {
            string pl = self.EncodePayloadPair("pointerX", self.FloatToStr(e.NormalizedX))
                + self.EncodePayloadPair("pointerY", self.FloatToStr(e.NormalizedY))
                + self.EncodePayloadPair("wheelDelta", self.FloatToStr(e.WheelDelta))
                + self.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
                + self.EncodePayloadPair("extra.hasPointer", "1");
            self.DispatchCommand("game_viewport_wheel", pl);
        };
        this.GameViewport.KeyDown += (object s, KeyEventArgs e) => {
            self.OnGameViewportKey(e, true);
        };
        this.GameViewport.KeyUp += (object s, KeyEventArgs e) => {
            self.OnGameViewportKey(e, false);
        };
        this.GameViewportStage.AddChild(this.GameViewport);

        this.GameHudOverlayHost = new Border();
        this.GameHudOverlayHost.HorizontalAlignment = HorizontalAlignment.Left;
        this.GameHudOverlayHost.VerticalAlignment = VerticalAlignment.Top;
        this.GameHudOverlayHost.Margin = new Thickness(12.0f);
        this.GameHudOverlayHost.IsHitTestVisible = false;
        this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
        this.GameViewportStage.AddChild(this.GameHudOverlayHost);

        this.GameStatsHudOverlay = new Border();
        this.BindThemeBackground(this.GameStatsHudOverlay, "Theme.OverlayBg");
        this.BindThemeBorder(this.GameStatsHudOverlay, "Theme.BorderStrong");
        this.GameStatsHudOverlay.BorderThickness = new Thickness(1.0f);
        this.GameStatsHudOverlay.CornerRadius = new CornerRadius(4.0f);
        this.GameStatsHudOverlay.Padding = new Thickness(8.0f, 4.0f, 8.0f, 4.0f);
        this.GameStatsHudOverlay.Margin = new Thickness(10.0f);
        this.GameStatsHudOverlay.HorizontalAlignment = HorizontalAlignment.Right;
        this.GameStatsHudOverlay.VerticalAlignment = VerticalAlignment.Top;
        this.GameStatsHudOverlay.FlowDirection = "LeftToRight";
        this.GameStatsHudOverlay.IsHitTestVisible = false;
        this.GameStatsHudOverlay.Visibility = Visibility.Collapsed;
        this.GameStatsHudText = new TextBlock("FPS: 60.0 | Frame: 16.67 ms");
        this.GameStatsHudText.FontSize = 10.5f;
        this.BindThemeForeground(this.GameStatsHudText, "Theme.TextPrimary");
        this.GameStatsHudOverlay.Child = this.GameStatsHudText;
        this.GameViewportStage.AddChild(this.GameStatsHudOverlay);

        outer.AddChild(this.GameViewportStage);
        return outer;
    }

    public void OnViewportPointerDown(ViewportInputEventArgs e) {
        if (e.Button == 1) {
            this._viewportRightDown = true;
        }
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("button", EditorMath.IntToStr(e.Button))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_pointer_down", payload);
    }

    public void OnViewportPointerMove(ViewportInputEventArgs e) {
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_pointer_move", payload);
    }

    public void OnViewportPointerUp(ViewportInputEventArgs e) {
        if (e.Button == 1) {
            this._viewportRightDown = false;
            if (this._flyKeysMask != 0) {
                this._flyKeysMask = 0;
                this.DispatchCommand("viewport_fly_state", this.EncodePayloadPair("modifiers", "0"));
            }
        }
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("button", EditorMath.IntToStr(e.Button))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_pointer_up", payload);
    }

    public void OnViewportWheel(ViewportInputEventArgs e) {
        string payload = this.EncodePayloadPair("pointerX", this.FloatToStr(e.NormalizedX))
            + this.EncodePayloadPair("pointerY", this.FloatToStr(e.NormalizedY))
            + this.EncodePayloadPair("wheelDelta", this.FloatToStr(e.WheelDelta))
            + this.EncodePayloadPair("modifiers", EditorMath.IntToStr(e.Modifiers))
            + this.EncodePayloadPair("extra.hasPointer", "1");
        this.DispatchCommand("viewport_wheel", payload);
    }

    private int KeyCodeToAeroInt(KeyCode key) {
        if (key == KeyCode.Tab) { return 1; }
        if (key == KeyCode.Enter) { return 2; }
        if (key == KeyCode.Space) { return 3; }
        if (key == KeyCode.Escape) { return 4; }
        if (key == KeyCode.Backspace) { return 5; }
        if (key == KeyCode.Delete) { return 6; }
        if (key == KeyCode.Left) { return 7; }
        if (key == KeyCode.Right) { return 8; }
        if (key == KeyCode.Up) { return 9; }
        if (key == KeyCode.Down) { return 10; }
        if (key == KeyCode.Home) { return 11; }
        if (key == KeyCode.End) { return 12; }
        if (key == KeyCode.PageUp) { return 13; }
        if (key == KeyCode.PageDown) { return 14; }
        if (key == KeyCode.A) { return 15; }
        if (key == KeyCode.B) { return 16; }
        if (key == KeyCode.C) { return 17; }
        if (key == KeyCode.D) { return 18; }
        if (key == KeyCode.E) { return 19; }
        if (key == KeyCode.F) { return 20; }
        if (key == KeyCode.G) { return 21; }
        if (key == KeyCode.H) { return 22; }
        if (key == KeyCode.I) { return 23; }
        if (key == KeyCode.J) { return 24; }
        if (key == KeyCode.K) { return 25; }
        if (key == KeyCode.L) { return 26; }
        if (key == KeyCode.M) { return 27; }
        if (key == KeyCode.N) { return 28; }
        if (key == KeyCode.O) { return 29; }
        if (key == KeyCode.P) { return 30; }
        if (key == KeyCode.Q) { return 31; }
        if (key == KeyCode.R) { return 32; }
        if (key == KeyCode.S) { return 33; }
        if (key == KeyCode.T) { return 34; }
        if (key == KeyCode.U) { return 35; }
        if (key == KeyCode.V) { return 36; }
        if (key == KeyCode.W) { return 37; }
        if (key == KeyCode.X) { return 38; }
        if (key == KeyCode.Y) { return 39; }
        if (key == KeyCode.Z) { return 40; }
        if (key == KeyCode.D0) { return 41; }
        if (key == KeyCode.D1) { return 42; }
        if (key == KeyCode.D2) { return 43; }
        if (key == KeyCode.D3) { return 44; }
        if (key == KeyCode.D4) { return 45; }
        if (key == KeyCode.D5) { return 46; }
        if (key == KeyCode.D6) { return 47; }
        if (key == KeyCode.D7) { return 48; }
        if (key == KeyCode.D8) { return 49; }
        if (key == KeyCode.D9) { return 50; }
        if (key == KeyCode.F1) { return 51; }
        if (key == KeyCode.F2) { return 52; }
        if (key == KeyCode.F3) { return 53; }
        if (key == KeyCode.F4) { return 54; }
        if (key == KeyCode.F5) { return 55; }
        if (key == KeyCode.F6) { return 56; }
        if (key == KeyCode.F7) { return 57; }
        if (key == KeyCode.F8) { return 58; }
        if (key == KeyCode.F9) { return 59; }
        if (key == KeyCode.F10) { return 60; }
        if (key == KeyCode.F11) { return 61; }
        if (key == KeyCode.F12) { return 62; }
        return 0;
    }

    private string MapKeyToGameAction(KeyCode key) {
        if (key == KeyCode.W || key == KeyCode.Up) { return "MoveUp"; }
        if (key == KeyCode.S || key == KeyCode.Down) { return "MoveDown"; }
        if (key == KeyCode.A || key == KeyCode.Left) { return "MoveLeft"; }
        if (key == KeyCode.D || key == KeyCode.Right) { return "MoveRight"; }
        if (key == KeyCode.Space) { return "Jump"; }
        return "";
    }

    public void OnGameViewportKey(KeyEventArgs e, bool isDown) {
        int kc = this.KeyCodeToAeroInt(e.Key);
        string act = this.MapKeyToGameAction(e.Key);
        if (kc == 0 && act.Length == 0) { return; }
        string payload = this.EncodePayloadPair("keyCode", EditorMath.IntToStr(kc))
            + this.EncodePayloadPair("inputAction", act);
        this.DispatchCommand(isDown ? "game_input_down" : "game_input_up", payload);
        e.Handled = true;
    }

    public void OnViewportKeyDown(KeyEventArgs e) {
        if (this.IsTextInputFocused()) { return; }
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        int aeroKey = this.KeyCodeToAeroInt(e.Key);
        if (this._viewportRightDown) {
            string flyAct = this.MatchKeybindingAction(aeroKey, 0, "viewport_fly");
            if (flyAct.Length > 0) {
                int bit = 0;
                if (flyAct == "viewport.fly_forward") { bit = 1; }
                else if (flyAct == "viewport.fly_backward") { bit = 2; }
                else if (flyAct == "viewport.fly_left") { bit = 4; }
                else if (flyAct == "viewport.fly_right") { bit = 8; }
                else if (flyAct == "viewport.fly_up") { bit = 16; }
                else if (flyAct == "viewport.fly_down") { bit = 32; }
                if (bit > 0) {
                    if ((this._flyKeysMask / bit) % 2 == 0) {
                        this._flyKeysMask = this._flyKeysMask + bit;
                    }
                    string flyPayload = this.EncodePayloadPair("modifiers", EditorMath.IntToStr(this._flyKeysMask))
                        + this.EncodePayloadPair("extra.shift", shift ? "1" : "0");
                    this.DispatchCommand("viewport_fly_state", flyPayload);
                    e.Handled = true;
                    return;
                }
            }
        }
        string act = this.MatchKeybindingAction(aeroKey, e.Modifiers, "viewport");
        if (act.Length > 0 && this.DispatchMatchedKeyAction(act)) {
            e.Handled = true;
            return;
        }
        if (e.Key == KeyCode.Up) { this.DispatchCommand("cam_fly_fwd", ""); e.Handled = true; return; }
        if (e.Key == KeyCode.Down) { this.DispatchCommand("cam_fly_back", ""); e.Handled = true; return; }
        if (e.Key == KeyCode.Left) { this.DispatchCommand("cam_fly_left", ""); e.Handled = true; return; }
        if (e.Key == KeyCode.Right) { this.DispatchCommand("cam_fly_right", ""); e.Handled = true; return; }
    }

    public void OnViewportKeyUp(KeyEventArgs e) {
        int aeroKey = this.KeyCodeToAeroInt(e.Key);
        if (aeroKey <= 0) { return; }
        string flyAct = this.MatchKeybindingAction(aeroKey, 0, "viewport_fly");
        if (flyAct.Length == 0) { return; }
        int bit = 0;
        if (flyAct == "viewport.fly_forward") { bit = 1; }
        else if (flyAct == "viewport.fly_backward") { bit = 2; }
        else if (flyAct == "viewport.fly_left") { bit = 4; }
        else if (flyAct == "viewport.fly_right") { bit = 8; }
        else if (flyAct == "viewport.fly_up") { bit = 16; }
        else if (flyAct == "viewport.fly_down") { bit = 32; }
        if (bit > 0 && (this._flyKeysMask / bit) % 2 == 1) {
            this._flyKeysMask = this._flyKeysMask - bit;
            bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
            string flyPayload = this.EncodePayloadPair("modifiers", EditorMath.IntToStr(this._flyKeysMask))
                + this.EncodePayloadPair("extra.shift", shift ? "1" : "0");
            this.DispatchCommand("viewport_fly_state", flyPayload);
        }
    }

    public void HostSetGizmoToolbarState(int mode, bool snapEnabled) {
        if (this._gizmoToolbarSynced && mode == this._activeToolbarGizmoMode && snapEnabled == this._activeToolbarSnap) {
            return;
        }
        this._gizmoToolbarSynced = true;
        this._activeToolbarGizmoMode = mode;
        this._activeToolbarSnap = snapEnabled;
        this.SyncToolbarDynamicThemeBrushes();
    }

    private void UpdateViewportToolbarDynamicText() {
        if (this._btnVpSnapStep != null) {
            int sTenths = EditorMath.RoundToInt(this._snapTranslateStep * 100.0f);
            string sLbl = EditorMath.IntToStr(sTenths / 100) + "." + EditorMath.IntToStr((sTenths % 100) / 10);
            if (sTenths % 10 != 0) { sLbl = sLbl + EditorMath.IntToStr(sTenths % 10); }
            this.SetIconChipContent(this._btnVpSnapStep, "snap", sLbl, "Theme.TextMuted", "Theme.TextSecondary", 11.0f);
            this._btnVpSnapStep.SetToolTip(this.LocText("TipSnapStep", "Cycle Translate / Rotate / Scale Snap Steps"));
        }
        if (this._btnVpFlySpeed != null) {
            int fTenths = EditorMath.RoundToInt(this._flySpeed * 10.0f);
            string fLbl = EditorMath.IntToStr(fTenths / 10) + "." + EditorMath.IntToStr(fTenths % 10);
            this.SetIconChipContent(this._btnVpFlySpeed, "speed", fLbl, "Theme.TextMuted", "Theme.TextSecondary", 11.0f);
            this._btnVpFlySpeed.SetToolTip(this.LocText("TipFlySpeed", "Viewport Fly Speed (RMB + Wheel to Adjust, Click to Reset)"));
        }
        if (this._btnVpKeymap != null) {
            string pShort = "Unity";
            if (this._activeKeybindingPreset == "Godot") { pShort = "Godot"; }
            else if (this._activeKeybindingPreset == "Blender") { pShort = "Blender"; }
            this.SetIconChipContent(this._btnVpKeymap, "keyboard", pShort, "Theme.TextMuted", "Theme.TextSecondary", 11.5f);
            this._btnVpKeymap.SetToolTip(this.LocText("TipKeymap", "Cycle Keybinding Preset (Unity/UE, Godot, Blender)"));
        }
    }

    public void HostSetViewportToolOptions(
        int pivotMode,
        bool surfaceSnap,
        float snapTrans,
        float snapRot,
        float snapScale,
        float flySpeed,
        bool selectOnly) {
        this._gizmoPivotMode = pivotMode;
        this._surfaceSnapEnabled = surfaceSnap;
        this._snapTranslateStep = snapTrans;
        this._snapRotateStep = snapRot;
        this._snapScaleStep = snapScale;
        this._flySpeed = flySpeed;
        this._selectToolOnly = selectOnly;
        if (this._btnVpPivot != null) {
            bool isCenter = (pivotMode == 1);
            this.BindThemeBackground(this._btnVpPivot, isCenter ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = isCenter ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(
                this._btnVpPivot,
                isCenter ? "center" : "pivot",
                isCenter ? "BtnPivotModeCenter" : "BtnPivotModePivot",
                isCenter ? "Center" : "Pivot",
                fgTok,
                fgTok,
                11.5f);
        }
        if (this._btnVpSurfaceSnap != null) {
            this.BindThemeBackground(this._btnVpSurfaceSnap, surfaceSnap ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpSurfaceSnap, "surface_snap", surfaceSnap ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        this.UpdateViewportToolbarDynamicText();
    }

    public void HostSetViewportMarqueeRect(bool visible, float x0, float y0, float x1, float y1) {
        this._marqueeVisible = visible;
        this._marqueeX0 = x0;
        this._marqueeY0 = y0;
        this._marqueeX1 = x1;
        this._marqueeY1 = y1;
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    public bool IsViewportMarqueeVisible() {
        return this._marqueeVisible;
    }

    private string AeroKeyIntToDisplayName(int code) {
        if (code == 1) { return "Tab"; }
        if (code == 2) { return "Enter"; }
        if (code == 3) { return "Space"; }
        if (code == 4) { return "Esc"; }
        if (code == 5) { return "Backspace"; }
        if (code == 6) { return "Del"; }
        if (code == 7) { return "Left"; }
        if (code == 8) { return "Right"; }
        if (code == 9) { return "Up"; }
        if (code == 10) { return "Down"; }
        if (code == 11) { return "Home"; }
        if (code == 12) { return "End"; }
        if (code == 13) { return "PageUp"; }
        if (code == 14) { return "PageDown"; }
        if (code >= 15 && code <= 40) {
            string alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
            return alpha.Substring(code - 15, 1);
        }
        if (code >= 41 && code <= 50) {
            string digits = "0123456789";
            return digits.Substring(code - 41, 1);
        }
        if (code >= 51 && code <= 62) {
            return "F" + EditorMath.IntToStr(code - 50);
        }
        return "";
    }

    private string FormatKeybindingGesture(string actionId, string fallback) {
        if (this._kbActionIds != null && actionId != null && actionId.Length > 0) {
            for (int i = 0; i < this._kbActionIds.Length; i += 1) {
                if (this._kbActionIds[i] == actionId) {
                    string keyName = this.AeroKeyIntToDisplayName(this._kbKeyCodes[i]);
                    if (keyName.Length > 0) {
                        int m = this._kbModifiers[i];
                        string prefix = "";
                        if ((m / 2) % 2 == 1) { prefix = prefix + "Ctrl+"; }
                        if ((m / 4) % 2 == 1) { prefix = prefix + "Alt+"; }
                        if (m % 2 == 1) { prefix = prefix + "Shift+"; }
                        return prefix + keyName;
                    }
                }
            }
        }
        return fallback;
    }

    public string GetViewportContextMenuGesture(string actionId) {
        if (actionId == "viewport.focus") { return this.FormatKeybindingGesture(actionId, "F"); }
        if (actionId == "edit.duplicate") { return this.FormatKeybindingGesture(actionId, "Ctrl+D"); }
        if (actionId == "edit.delete") { return this.FormatKeybindingGesture(actionId, "Del"); }
        if (actionId == "viewport.toggle_snap") { return this.FormatKeybindingGesture(actionId, "G"); }
        if (actionId == "viewport.toggle_grid") { return this.FormatKeybindingGesture(actionId, "Ctrl+G"); }
        if (actionId == "viewport.toggle_space") { return this.FormatKeybindingGesture(actionId, "X"); }
        if (actionId == "viewport.toggle_pivot_mode") { return this.FormatKeybindingGesture(actionId, "Z"); }
        return this.FormatKeybindingGesture(actionId, "");
    }

    private void BuildViewportContextMenu() {
        if (this.ViewportContextMenu == null) {
            this.ViewportContextMenu = new ContextMenu();
        } else {
            this.ViewportContextMenu.ClearItems();
        }
        this.PrepareCleanContextMenu(this.ViewportContextMenu);
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateEmpty", "Create Empty"), "", "create_empty"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCube", "Create 3D Cube"), "", "create_cube"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSphere", "Create 3D Sphere"), "", "create_sphere"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreatePlane", "Create 3D Plane"), "", "create_plane"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateCamera", "Create Camera"), "", "create_camera"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateLight", "Create Directional Light"), "", "create_light"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuCreateSprite", "Create 2D Sprite"), "", "create_sprite"));
        this.ViewportContextMenu.AddItem(new Separator());
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuFocusSelected", "Focus Selected"), this.FormatKeybindingGesture("viewport.focus", "F"), "focus_selected"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuFrameAll", "Frame All"), "", "frame_all"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnDup", "Duplicate"), this.FormatKeybindingGesture("edit.duplicate", "Ctrl+D"), "duplicate_entity"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("BtnDel", "Delete"), this.FormatKeybindingGesture("edit.delete", "Del"), "delete_entity"));
        this.ViewportContextMenu.AddItem(new Separator());
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuSnapToSurface", "Snap to Surface Below"), "", "snap_selected_to_surface"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuToggleSnap", "Toggle Snap"), this.FormatKeybindingGesture("viewport.toggle_snap", "G"), "gizmo_toggle_snap"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuToggleGrid", "Toggle Grid"), this.FormatKeybindingGesture("viewport.toggle_grid", "Ctrl+G"), "toggle_grid"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuToggleGizmoSpace", "Toggle Local / World"), this.FormatKeybindingGesture("viewport.toggle_space", "X"), "toggle_gizmo_space"));
        this.ViewportContextMenu.AddItem(this.MakeMenuAction(this.LocText("MenuTogglePivotMode", "Toggle Pivot / Center"), this.FormatKeybindingGesture("viewport.toggle_pivot_mode", "Z"), "toggle_gizmo_pivot_mode"));
        this.AppendPluginContextMenuItems(this.ViewportContextMenu, "Viewport", "");
    }

    public void HostOpenViewportContextMenu(float normX, float normY) {
        if (this.ViewportContextMenu == null || this.SceneViewport == null) { return; }
        float vw = this.SceneViewport.ActualWidth > 1.0f ? this.SceneViewport.ActualWidth : 640.0f;
        float vh = this.SceneViewport.ActualHeight > 1.0f ? this.SceneViewport.ActualHeight : 400.0f;
        float rootX = this.SceneViewport.ViewportX + normX * vw;
        float rootY = this.SceneViewport.ViewportY + normY * vh;
        this.ViewportContextMenu.Open(this.SceneViewport, rootX, rootY);
    }

    public bool IsViewportContextMenuOpen() {
        return this.ViewportContextMenu != null && this.ViewportContextMenu.IsOpen;
    }

    public void HostSetSceneViewportOverlayState(bool gridOn, bool colliders2DOn, bool localSpace, bool showCameraPip, string camName) {
        this._localGizmoSpace = localSpace;
        if (this._btnVpGrid != null) {
            this.BindThemeBackground(this._btnVpGrid, gridOn ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpGrid, "grid", gridOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnVpColliders2D != null) {
            this.BindThemeBackground(this._btnVpColliders2D, colliders2DOn ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpColliders2D, "collider_2d", colliders2DOn ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnVpSpace != null) {
            this.BindThemeBackground(this._btnVpSpace, localSpace ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = localSpace ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(
                this._btnVpSpace,
                localSpace ? "local" : "world",
                localSpace ? "BtnSpaceLocal" : "BtnSpaceWorld",
                localSpace ? "Local" : "World",
                fgTok,
                fgTok,
                11.5f);
        }
        if (this.CameraPipOverlay != null) {
            this.CameraPipOverlay.Visibility = showCameraPip ? Visibility.Visible : Visibility.Collapsed;
            if (showCameraPip && this.CameraPipTitleText != null) {
                string baseLbl = this.LocText("CameraPipTitle", "Camera Preview");
                this.CameraPipTitleText.Text = (camName != null && camName.Length > 0) ? (baseLbl + ": " + camName) : baseLbl;
            }
        }
    }

    public void HostSetSceneViewportExtendedOverlays(int shadingMode, bool collidersAll, bool cameraGizmos, bool lightGizmos, bool showOriCube) {
        this._shadingMode = shadingMode;
        this._oriCubeVisible = showOriCube;
        if (this._btnVpShading != null) {
            string sKey = "ShadeLit";
            string sFb = "Lit";
            string iconTok = "Theme.AccentHover";
            if (shadingMode == 1) { sKey = "ShadeUnlit"; sFb = "Unlit"; iconTok = "Theme.TextSecondary"; }
            else if (shadingMode == 2) { sKey = "ShadeWireframe"; sFb = "Wireframe"; iconTok = "Theme.Purple"; }
            else if (shadingMode == 3) { sKey = "ShadeNormals"; sFb = "Normals"; iconTok = "Theme.Success"; }
            else if (shadingMode == 4) { sKey = "ShadeEntityId"; sFb = "Entity ID"; iconTok = "Theme.Warning"; }
            this.BindThemeBackground(this._btnVpShading, "Theme.BgInput");
            this.SetDualIconButtonContent(this._btnVpShading, "shading", sKey, sFb, iconTok, "Theme.TextPrimary", 11.5f);
        }
        if (this._btnVpCollidersAll != null) {
            this.BindThemeBackground(this._btnVpCollidersAll, collidersAll ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpCollidersAll, "collider", collidersAll ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnVpCamGizmos != null) {
            this.BindThemeBackground(this._btnVpCamGizmos, cameraGizmos ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpCamGizmos, "camera", cameraGizmos ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this._btnVpLightGizmos != null) {
            this.BindThemeBackground(this._btnVpLightGizmos, lightGizmos ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnVpLightGizmos, "light", lightGizmos ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    public void HostSetOrientationCubeBasis(
        float r0, float r1, float r2,
        float u0, float u1, float u2,
        float f0, float f1, float f2,
        bool visible) {
        this._oriR0 = r0; this._oriR1 = r1; this._oriR2 = r2;
        this._oriU0 = u0; this._oriU1 = u1; this._oriU2 = u2;
        this._oriF0 = f0; this._oriF1 = f1; this._oriF2 = f2;
        this._oriCubeVisible = visible;
        if (this.SceneViewport != null) {
            this.SceneViewport.InvalidateGizmos();
        }
    }

    public void RenderOrientationCubeOverlay(DrawingContext dc) {
        if (this.SceneViewport == null) { return; }
        if (this._marqueeVisible) {
            float mvw = this.SceneViewport.ActualWidth > 1.0f ? this.SceneViewport.ActualWidth : 640.0f;
            float mvh = this.SceneViewport.ActualHeight > 1.0f ? this.SceneViewport.ActualHeight : 400.0f;
            float rx = this._marqueeX0 * mvw;
            float ry = this._marqueeY0 * mvh;
            float rw = Math.Maxf(2.0f, (this._marqueeX1 - this._marqueeX0) * mvw);
            float rh = Math.Maxf(2.0f, (this._marqueeY1 - this._marqueeY0) * mvh);
            uint mFill = this.ThemeRgba("Theme.AccentHover", 52u);
            uint mBorder = this.ThemeRgba("Theme.AccentHover", 230u);
            dc.FillRect(rx, ry, rw, rh, mFill);
            dc.StrokeRect(rx, ry, rw, rh, mBorder, 1.5f);
        }
        if (!this._oriCubeVisible) { return; }
        float vw = this.SceneViewport.ActualWidth > 120.0f ? this.SceneViewport.ActualWidth : 640.0f;
        float size = 76.0f;
        float margin = 14.0f;
        float left = vw - margin - size;
        float top = margin;
        float cx = left + size * 0.5f;
        float cy = top + size * 0.5f;
        float half = size * 0.34f;

        uint cardBg = this.ThemeRgba("Theme.OverlayBg", 200u);
        uint cardBorder = this.ThemeRgba("Theme.Border", 210u);
        uint colX = ParseUtil.PackArgb(255u, 244u, 63u, 94u);
        uint colY = ParseUtil.PackArgb(255u, 34u, 197u, 94u);
        uint colZ = ParseUtil.PackArgb(255u, 59u, 130u, 246u);
        uint colWhite = this.ThemeRgba("Theme.TextPrimary", 255u);

        dc.FillRoundedRect(left, top, size, size, 8.0f, 8.0f, cardBg);
        dc.StrokeRoundedRect(left, top, size, size, 8.0f, 8.0f, cardBorder, 1.0f);

        float xx = cx + this._oriR0 * half;
        float xy = cy - this._oriU0 * half;
        float yx = cx + this._oriR1 * half;
        float yy = cy - this._oriU1 * half;
        float zx = cx + this._oriR2 * half;
        float zy = cy - this._oriU2 * half;

        dc.DrawLine(cx, cy, xx, xy, colX, 2.2f);
        dc.DrawLine(cx, cy, yx, yy, colY, 2.2f);
        dc.DrawLine(cx, cy, zx, zy, colZ, 2.2f);

        dc.FillEllipse(xx, xy, 7.0f, 7.0f, colX);
        dc.FillEllipse(yx, yy, 7.0f, 7.0f, colY);
        dc.FillEllipse(zx, zy, 7.0f, 7.0f, colZ);
        dc.DrawText("X", xx - 4.0f, xy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.DrawText("Y", yx - 4.0f, yy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
        dc.DrawText("Z", zx - 4.0f, zy - 6.0f, 12.0f, 12.0f, "", 9.5f, colWhite, HorizontalAlignment.Left, VerticalAlignment.Top);
    }

    public void HostSetGameViewportState(string badgeText, bool isPlaying) {
        string nextBadge = badgeText == null ? "" : badgeText;
        if (this.GameViewport != null && this.GameViewport.OverlayBadgeText != nextBadge) {
            this.GameViewport.OverlayBadgeText = nextBadge;
        }
        if (!this._gamePlayStateSynced || this._isPlayMode != isPlaying) {
            this._gamePlayStateSynced = true;
            this._isPlayMode = isPlaying;
            this.SyncToolbarDynamicThemeBrushes();
        }
    }

    public void HostSetGameViewportFrame(float uiW, float uiH, bool isFreeAspect, string presetLabel, int rhiW, int rhiH) {
        this._gamePresetLabel = presetLabel == null ? "Free Aspect" : presetLabel;
        if (this.GameViewport != null) {
            if (isFreeAspect) {
                this.GameViewport.HorizontalAlignment = HorizontalAlignment.Stretch;
                this.GameViewport.VerticalAlignment = VerticalAlignment.Stretch;
                this.GameViewport.Width = ParseUtil.NaN();
                this.GameViewport.Height = ParseUtil.NaN();
            } else {
                this.GameViewport.HorizontalAlignment = HorizontalAlignment.Center;
                this.GameViewport.VerticalAlignment = VerticalAlignment.Center;
                this.GameViewport.Width = Math.Maxf(64.0f, uiW);
                this.GameViewport.Height = Math.Maxf(64.0f, uiH);
            }
        }
        if (this.GamePresetResolutionText != null) {
            this.GamePresetResolutionText.Text = EditorMath.IntToStr(rhiW) + "x" + EditorMath.IntToStr(rhiH);
        }
        if (this._btnGamePreset != null) {
            this.SetIconChipContent(this._btnGamePreset, "scene", this._gamePresetLabel, "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        }
    }

    public void SyncGameToolbarThemeBrushes() {
        if (this._btnGameMute != null) {
            this.BindThemeBackground(this._btnGameMute, this._gameMutedUi ? "Theme.Danger" : "Theme.BgInput");
            string muteKey = this._gameMutedUi ? "BtnMutedAudio" : "BtnMuteAudio";
            string muteFb = this._gameMutedUi ? "Muted" : "Mute";
            string iconTok = this._gameMutedUi ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            string txtTok = this._gameMutedUi ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(this._btnGameMute, this._gameMutedUi ? "mute" : "audio", muteKey, muteFb, iconTok, txtTok, 11.5f);
        }
        if (this._btnGameStats != null) {
            this.BindThemeBackground(this._btnGameStats, this._gameStatsUi ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = this._gameStatsUi ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(this._btnGameStats, "stats", "BtnStatsHud", "Stats", fgTok, fgTok, 11.5f);
        }
        if (this._btnGameMaxOnPlay != null) {
            this.BindThemeBackground(this._btnGameMaxOnPlay, this._gameMaxOnPlayUi ? "Theme.Accent" : "Theme.BgInput");
            string fgTok = this._gameMaxOnPlayUi ? "Theme.TextOnAccent" : "Theme.TextSecondary";
            this.SetDualIconButtonContent(this._btnGameMaxOnPlay, "maximize", "BtnMaximizeOnPlay", "Max on Play", fgTok, fgTok, 11.5f);
        }
        if (this._btnGamePreset != null) {
            this.BindThemeBackground(this._btnGamePreset, "Theme.BgInput");
            this.SetIconChipContent(this._btnGamePreset, "scene", this._gamePresetLabel, "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        }
    }

    public void HostSetGameViewportToolbarState(string presetLabel, bool muted, bool showStats, bool maxOnPlay) {
        string nextPreset = presetLabel == null ? "Free Aspect" : presetLabel;
        if (this._gameToolbarSynced &&
            nextPreset == this._gamePresetLabel &&
            muted == this._gameMutedUi &&
            showStats == this._gameStatsUi &&
            maxOnPlay == this._gameMaxOnPlayUi) {
            return;
        }
        this._gameToolbarSynced = true;
        this._gamePresetLabel = nextPreset;
        this._gameMutedUi = muted;
        this._gameStatsUi = showStats;
        this._gameMaxOnPlayUi = maxOnPlay;
        this.SyncGameToolbarThemeBrushes();
    }

    public void HostSetGameStatsHud(bool visible, string statsText) {
        if (this.GameStatsHudText != null) {
            this.GameStatsHudText.Text = statsText == null ? "" : statsText;
        }
        if (this.GameStatsHudOverlay != null) {
            this.GameStatsHudOverlay.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public bool IsGameStatsHudVisible() {
        return this.GameStatsHudOverlay != null && this.GameStatsHudOverlay.Visibility == Visibility.Visible;
    }

    public string GameStatsHudTextValue() {
        return this.GameStatsHudText != null ? this.GameStatsHudText.Text : "";
    }

    public void HostOnPlayStartedMaximize() {
        if (this.MainDock == null) { return; }
        this._prePlayMaximizedPaneId = this.MainDock.IsPaneMaximized ? this.MainDock.MaximizedPaneId : "";
        if (this._prePlayMaximizedPaneId == "game_viewport") {
            this._maximizedByPlay = false;
            this._lastInteractedPaneId = "game_viewport";
            if (this.GameViewport != null && this.IsElementAttachedToWindow(this.GameViewport)) {
                this.GameViewport.Focus();
            }
            return;
        }
        if (this.MainDock.MaximizePane("game_viewport")) {
            this._maximizedByPlay = true;
            this._lastInteractedPaneId = "game_viewport";
            if (this.GameViewport != null && this.IsElementAttachedToWindow(this.GameViewport)) {
                this.GameViewport.Focus();
            }
        }
    }

    public void HostOnPlayStoppedRestore() {
        if (this.MainDock == null || !this._maximizedByPlay) { return; }
        this._maximizedByPlay = false;
        if (this.MainDock.IsPaneMaximized && this.MainDock.MaximizedPaneId == "game_viewport") {
            if (this._prePlayMaximizedPaneId != null && this._prePlayMaximizedPaneId.Length > 0 &&
                this._prePlayMaximizedPaneId != "game_viewport") {
                this.MainDock.MaximizePane(this._prePlayMaximizedPaneId);
            } else {
                this.MainDock.RestoreMaximizedPane();
            }
        }
        this._prePlayMaximizedPaneId = "";
        this.RecoverDetachedFocus(null);
    }

    public void HostSetGameHudXaml(string xamlCode, bool visible) {
        if (this.GameHudOverlayHost == null) { return; }
        string nextXaml = xamlCode == null ? "" : xamlCode;
        if (this._lastGameHudVisible == visible && this._lastGameHudXaml == nextXaml) {
            return;
        }
        this._lastGameHudVisible = visible;
        this._lastGameHudXaml = nextXaml;
        if (!visible || nextXaml.Length == 0) {
            UIElement oldHud = this.GameHudOverlayHost.Child;
            this.GameHudOverlayHost.Child = null;
            if (oldHud != null) { oldHud.DisposeSubtree(); }
            this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
            return;
        }
        UIElement parsed = XamlReader.Parse(nextXaml);
        if (parsed != null) {
            UIElement prevHud = this.GameHudOverlayHost.Child;
            this.GameHudOverlayHost.Child = parsed;
            if (prevHud != null) { prevHud.DisposeSubtree(); }
            this.GameHudOverlayHost.Visibility = Visibility.Visible;
        } else {
            UIElement prevHud2 = this.GameHudOverlayHost.Child;
            this.GameHudOverlayHost.Child = null;
            if (prevHud2 != null) { prevHud2.DisposeSubtree(); }
            this.GameHudOverlayHost.Visibility = Visibility.Collapsed;
        }
    }

    public bool GameHudOverlayActive() {
        return this.GameHudOverlayHost != null &&
               this.GameHudOverlayHost.Visibility == Visibility.Visible &&
               this.GameHudOverlayHost.Child != null;
    }

    public void HostSetTilemapToolbarState(bool enabled, int mode, int activeTileId, bool showStrip) {
        this._tmEnabled = enabled;
        this._tmMode = mode;
        this._tmActiveTileId = activeTileId > 0 ? activeTileId : 1;
        if (this.TilemapToolStrip != null) {
            this.TilemapToolStrip.Visibility = showStrip ? Visibility.Visible : Visibility.Collapsed;
        }
        this.BindThemeBackground(this._btnTmOff, !enabled ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmOff, "close", !enabled ? "Theme.TextOnAccent" : "Theme.TextSecondary", 11.5f);
        this.BindThemeBackground(this._btnTmBrush, (enabled && mode == 0) ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmBrush, "brush", (enabled && mode == 0) ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        this.BindThemeBackground(this._btnTmEraser, (enabled && mode == 1) ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmEraser, "eraser", (enabled && mode == 1) ? "Theme.TextOnAccent" : "Theme.Danger", 12.0f);
        this.BindThemeBackground(this._btnTmRect, (enabled && mode == 2) ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmRect, "rect_fill", (enabled && mode == 2) ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        this.BindThemeBackground(this._btnTmFlood, (enabled && mode == 3) ? "Theme.Accent" : "Theme.BgInput");
        this.SetPureIconButtonContent(this._btnTmFlood, "flood_fill", (enabled && mode == 3) ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        if (this._btnTmEyedropper != null) {
            this.BindThemeBackground(this._btnTmEyedropper, (enabled && mode == 4) ? "Theme.Accent" : "Theme.BgInput");
            this.SetPureIconButtonContent(this._btnTmEyedropper, "eyedropper", (enabled && mode == 4) ? "Theme.TextOnAccent" : "Theme.TextSecondary", 12.0f);
        }
        this.BindThemeBackground(this._btnTmTile1, activeTileId == 1 ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(this._btnTmTile1, activeTileId == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.BindThemeBackground(this._btnTmTile2, activeTileId == 2 ? "Theme.Accent" : "Theme.BgInput");
        this.BindThemeForeground(this._btnTmTile2, activeTileId == 2 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.SyncTilemapPaletteToolbarBrushes();
    }

    public bool IsTilemapStripVisible() {
        return this.TilemapToolStrip != null && this.TilemapToolStrip.Visibility == Visibility.Visible;
    }
}
