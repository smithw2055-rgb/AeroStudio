module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

// ============================================================================
// DesignSystem.rs — Style A (UE5.5 + JetBrains New UI) Single-Source Primitives
// Enforces monochrome elevation, restrained active toggles, 3-column menus,
// unified search inputs with clear [x], and non-intrusive popup/rail borders.
// ============================================================================
public partial class StudioShell {

    // Style a toggle or segmented pill button using restrained elevation (#323641 + #474D5C)
    // instead of loud full-bleed bright blue blocks.
    public void StyleRestrainedTogglePill(Button btn, bool isActive, bool transparentWhenIdle) {
        if (btn == null) { return; }
        btn.CornerRadius = new CornerRadius(3.5f);
        btn.BorderThickness = new Thickness(1.0f);
        if (isActive) {
            this.BindThemeBackground(btn, "Theme.BgToggleActive");
            this.BindThemeBorder(btn, "Theme.BorderToggleActive");
            this.BindThemeForeground(btn, "Theme.TextPrimary");
        } else {
            this.BindThemeBackground(btn, transparentWhenIdle ? "Theme.Transparent" : "Theme.BgInput");
            this.BindThemeBorder(btn, transparentWhenIdle ? "Theme.Transparent" : "Theme.BorderSubtle");
            this.BindThemeForeground(btn, "Theme.TextMuted");
        }
        this.MarkButtonLocalChrome(btn);
    }

    // Style a segmented capsule group container (recessed Theme.BgDeep well)
    public Border MakeSegmentedCapsuleHost(StackPanel innerRow) {
        var host = new Border();
        host.Padding = new Thickness(2.0f);
        host.CornerRadius = new CornerRadius(4.5f);
        host.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(host, "Theme.BgDeep");
        this.BindThemeBorder(host, "Theme.BorderSubtle");
        if (innerRow != null) {
            innerRow.Orientation = Orientation.Horizontal;
            innerRow.Spacing = 2.0f;
            innerRow.VerticalAlignment = VerticalAlignment.Center;
            host.Child = innerRow;
        }
        return host;
    }

    // Style a floating overlay card / tool rail without loud focus-blue border
    public void StyleFloatingOverlaySurface(Border card, float radius) {
        if (card == null) { return; }
        card.CornerRadius = new CornerRadius(radius);
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.BorderPopup");
        card.MarkLocalProperty("Background");
        card.MarkLocalProperty("BorderBrush");
        card.MarkLocalProperty("BorderThickness");
        card.MarkLocalProperty("CornerRadius");
    }

    // Create a 3-column aligned submenu parent item (18px icon gutter + label + automatic right chevron)
    public MenuItem MakeStudioSubmenuItem(string iconName, string label, string iconBrushKey) {
        MenuItem mi = this.MakeStudioMenuItem(iconName, label, "", false, false, iconBrushKey);
        this.AttachCleanMenuSubmenuHook(mi);
        return mi;
    }

    // Infer clean semantic icon name for command IDs used in top/context menus
    public string ResolveMenuCommandIcon(string cmd) {
        if (cmd == null || cmd.Length == 0) { return ""; }
        if (cmd == "save_scene" || cmd == "save_xaml" || cmd == "save_all" || cmd == "save_hotreload" || cmd == "save_layout" || cmd == "autosave_now") { return "save"; }
        if (cmd == "undo") { return "undo"; }
        if (cmd == "redo") { return "redo"; }
        if (cmd == "duplicate_entity" || cmd == "duplicate_asset" || cmd == "xaml_duplicate_selected") { return "duplicate"; }
        if (cmd == "delete_entity" || cmd == "request_delete_asset" || cmd == "xaml_delete_selected") { return "trash"; }
        if (cmd == "open_quick_open" || cmd == "open_command_palette") { return "search_scan"; }
        if (cmd == "open_build_publish_modal") { return "package_export"; }
        if (cmd == "export_aot") { return "export"; }
        if (cmd == "open_editor_preferences" || cmd == "open_project_settings") { return "wrench"; }
        if (cmd == "open_project_hub" || cmd == "hub_browse_folder" || cmd == "create_folder" || cmd == "show_in_explorer" || cmd == "focus_pane_project" || cmd == "tearoff_pane:project") { return "folder_open"; }
        if (cmd == "refresh_assets" || cmd == "plugin_rescan") { return "refresh"; }
        if (cmd == "new_scene" || cmd == "focus_pane_document_stage" || cmd == "tearoff_pane:document_stage") { return "scene"; }
        if (cmd == "new_xaml" || cmd == "layout_preset_ui") { return "xaml"; }
        if (cmd == "new_motion") { return "motion_amob"; }
        if (cmd == "new_anim2d") { return "autokey"; }
        if (cmd == "new_script") { return "script"; }
        if (cmd == "layout_preset_scripting") { return "script_rs"; }
        if (cmd == "new_graph") { return "graph"; }
        if (cmd == "new_material") { return "material"; }
        if (cmd == "new_sequencer" || cmd == "focus_pane_animation" || cmd == "tearoff_pane:animation" || cmd == "layout_preset_animation") { return "seq"; }
        if (cmd == "new_prefab" || cmd == "extract_prefab") { return "prefab"; }
        if (cmd == "code_format") { return "format"; }
        // Entity creation
        if (cmd == "create_empty") { return "entity_empty"; }
        if (cmd == "create_cube") { return "cube"; }
        if (cmd == "create_sphere") { return "shading"; }
        if (cmd == "create_plane") { return "grid"; }
        if (cmd == "create_light") { return "light_dir"; }
        if (cmd == "create_point_light" || cmd == "create_point_light_2d") { return "light_point"; }
        if (cmd == "create_spot_light") { return "light_spot"; }
        if (cmd == "create_world_env") { return "world_env"; }
        if (cmd == "create_character_3d") { return "character_3d"; }
        if (cmd == "create_nav_agent_3d" || cmd == "toggle_navmesh_gizmos" || cmd == "bake_navmesh_3d") { return "nav_agent"; }
        if (cmd == "create_particle_2d" || cmd == "create_particle_3d") { return "particle"; }
        if (cmd == "create_world_space_ui") { return "ui_mount"; }
        if (cmd == "create_sprite" || cmd == "layout_preset_2d") { return "sprite"; }
        if (cmd == "create_tilemap" || cmd == "focus_pane_tilemap_palette") { return "tilemap"; }
        if (cmd == "create_camera" || cmd == "align_camera_with_view" || cmd == "toggle_camera_gizmos") { return "camera"; }
        if (cmd == "create_audio_source") { return "audio"; }
        // Hierarchy & Viewport actions
        if (cmd == "reparent_to_primary") { return "reparent"; }
        if (cmd == "unparent_selected") { return "unwrap"; }
        if (cmd == "focus_selected") { return "fit_view"; }
        if (cmd == "frame_all") { return "zoom_fit"; }
        if (cmd == "toggle_shard_lock") { return "lock"; }
        if (cmd == "show_scene_diff") { return "diff"; }
        if (cmd == "snap_selected_to_surface") { return "surface_snap"; }
        if (cmd == "gizmo_toggle_snap") { return "snap"; }
        if (cmd == "toggle_grid") { return "grid"; }
        if (cmd == "toggle_gizmo_space") { return "world"; }
        if (cmd == "toggle_gizmo_pivot_mode") { return "pivot"; }
        if (cmd == "toggle_2d_3d") { return "backdrop_3d"; }
        if (cmd == "shading_lit" || cmd == "shading_unlit") { return "shading"; }
        if (cmd == "shading_wireframe") { return "mesh"; }
        if (cmd == "shading_normals") { return "layers"; }
        if (cmd == "shading_entity_id") { return "search_scan"; }
        if (cmd == "toggle_2d_colliders") { return "collider_2d"; }
        if (cmd == "toggle_collider_gizmos") { return "collider"; }
        if (cmd == "toggle_light_gizmos") { return "light"; }
        // Window, Dock & Build/Run
        if (cmd == "focus_pane_hierarchy" || cmd == "tearoff_pane:hierarchy") { return "hierarchy"; }
        if (cmd == "focus_pane_inspector" || cmd == "tearoff_pane:inspector") { return "sliders"; }
        if (cmd == "focus_pane_diagnostics" || cmd == "tearoff_pane:diagnostics") { return "info"; }
        if (cmd == "toggle_debugger_tab" || cmd == "tearoff_pane:debugger") { return "dap"; }
        if (cmd == "toggle_profiler_tab" || cmd == "tearoff_pane:profiler") { return "stats"; }
        if (cmd == "tearoff_pane:game_viewport" || cmd == "toggle_play") { return "play"; }
        if (cmd == "pause") { return "pause"; }
        if (cmd == "step") { return "step"; }
        if (cmd == "stop") { return "stop"; }
        if (cmd == "open_undo_history") { return "history"; }
        if (cmd == "pane_maximize") { return "maximize"; }
        if (cmd == "reset_layout") { return "reset"; }
        if (cmd == "layout_preset_default") { return "dock_center"; }
        if (cmd == "layout_preset_tall") { return "split_v"; }
        if (cmd == "toggle_tearoff_pane") { return "tearoff"; }
        if (cmd == "redock_all_panes") { return "restore_pane"; }
        if (cmd == "validate_project") { return "validator"; }
        if (cmd == "show_about") { return "aero_logo"; }
        if (cmd.StartsWith("plugin_run:") || cmd.StartsWith("plugin_ctx:")) { return "plugin"; }
        return "";
    }

    public string ResolveMenuCommandBrush(string cmd) {
        if (cmd == null || cmd.Length == 0) { return "Theme.TextSecondary"; }
        if (cmd.Contains("delete") || cmd == "stop") { return "Theme.Danger"; }
        if (cmd == "toggle_play" || cmd == "save_scene" || cmd == "save_xaml" || cmd == "save_all" || cmd == "save_hotreload" || cmd == "open_build_publish_modal") { return "Theme.Success"; }
        if (cmd == "create_light" || cmd == "create_point_light" || cmd == "create_point_light_2d" || cmd == "create_spot_light" || cmd == "toggle_light_gizmos" || cmd == "toggle_shard_lock") { return "Theme.Warning"; }
        if (cmd == "extract_prefab" || cmd == "new_prefab" || cmd == "new_xaml" || cmd == "create_world_space_ui") { return "Theme.Info"; }
        if (cmd == "new_motion" || cmd == "new_anim2d" || cmd.StartsWith("plugin_")) { return "Theme.Purple"; }
        if (cmd.StartsWith("create_") || cmd.StartsWith("new_")) { return "Theme.AccentHover"; }
        return "Theme.TextSecondary";
    }

    // Wrap a styled TextBox inside a unified Studio Search Bar with leading lens icon and auto-hiding [x] clear button
    public Border WrapStudioSearchBox(TextBox box, string placeholder) {
        var self = this;
        TextBox capBox = box;
        this.StyleStudioTextBox(box);
        if (placeholder != null && placeholder.Length > 0) {
            box.PlaceholderText = placeholder;
        }
        box.BorderThickness = new Thickness(0.0f);
        box.MarkLocalProperty("BorderThickness");
        this.BindThemeBackground(box, "Theme.Transparent");
        box.MarkLocalProperty("Background");
        box.Height = 22.0f;
        box.Padding = new Thickness(2.0f, 2.0f, 2.0f, 2.0f);
        box.MarkLocalProperty("Padding");
        box.FontSize = 11.5f;
        box.VerticalContentAlignment = VerticalAlignment.Center;

        var wrap = new Border();
        wrap.Height = 24.0f;
        wrap.CornerRadius = new CornerRadius(3.5f);
        wrap.BorderThickness = new Thickness(1.0f);
        wrap.Padding = new Thickness(6.0f, 0.0f, 4.0f, 0.0f);
        this.BindThemeBackground(wrap, "Theme.BgInput");
        this.BindThemeBorder(wrap, "Theme.Border");

        var g = new Grid();
        g.SetColumnDefinitions("14,*,18");
        g.ColumnSpacing = 4.0f;
        g.VerticalAlignment = VerticalAlignment.Center;

        Path lens = this.MakeVectorIcon("search", 11.0f, "Theme.TextMuted");
        lens.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lens, 0);
        g.AddChild(lens);

        UIElement.SetGridColumn(box, 1);
        g.AddChild(box);

        Button btnClear = this.MakeIconCloseButton(this.BpLoc("TipClearFilter", "Clear filter (Esc)", "清空过滤 (Esc)"));
        btnClear.Width = 16.0f;
        btnClear.Height = 16.0f;
        btnClear.Visibility = (box.Text != null && box.Text.Length > 0) ? Visibility.Visible : Visibility.Collapsed;
        UIElement.SetGridColumn(btnClear, 2);
        btnClear.Click += (object s, RoutedEventArgs e) => {
            capBox.Text = "";
            btnClear.Visibility = Visibility.Collapsed;
        };
        box.TextChanged += (object s, TextChangedEventArgs e) => {
            bool hasTxt = (capBox.Text != null && capBox.Text.Length > 0);
            btnClear.Visibility = hasTxt ? Visibility.Visible : Visibility.Collapsed;
        };
        box.GotFocus += (object s, RoutedEventArgs e) => {
            self.BindThemeBorder(wrap, "Theme.BorderFocus");
        };
        box.LostFocus += (object s, RoutedEventArgs e) => {
            self.BindThemeBorder(wrap, "Theme.Border");
        };
        g.AddChild(btnClear);

        wrap.Child = g;
        return wrap;
    }
}
