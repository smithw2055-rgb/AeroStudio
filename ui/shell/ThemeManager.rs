module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    public string _activeThemeId = "DarkSlate";
    private ContextMenu[] _hookedContextMenus;
    private ComboBox[] _hookedComboBoxes;
    public ScrollViewer[] _autoHideScrollViewers;
    public ScrollViewer[] _pendingScrollBarInit;
    public bool _autoHideScrollPostLayoutHooked = false;
    public bool _autoHideScrollNeedsRescan = false;

    public string ThemeHex(string key) {
        string th = this._activeThemeId;
        if (th == "Midnight") {
            if (key == "Theme.BgDeep") { return "#FF090D16"; }
            if (key == "Theme.BgCanvas") { return "#FF050811"; }
            if (key == "Theme.BgPanel") { return "#FF070C1A"; }
            if (key == "Theme.BgHeader") { return "#FF0B1224"; }
            if (key == "Theme.BgSurface") { return "#FF0F172A"; }
            if (key == "Theme.BgInput") { return "#FF162038"; }
            if (key == "Theme.BgHover") { return "#FF1E293B"; }
            if (key == "Theme.BgToggleActive") { return "#FF25324C"; }
            if (key == "Theme.BorderToggleActive") { return "#FF475569"; }
            if (key == "Theme.BgSelected") { return "#FF3730A3"; }
            if (key == "Theme.BgToolbarGroup") { return "#FF080D1B"; }
            if (key == "Theme.BgCard") { return "#FF0A1020"; }
            if (key == "Theme.BgCardHeader") { return "#FF0F172A"; }
            if (key == "Theme.BgModalScrim") { return "#AA020617"; }
            if (key == "Theme.Border") { return "#FF1E293B"; }
            if (key == "Theme.BorderSubtle") { return "#FF1A2438"; }
            if (key == "Theme.BorderPopup") { return "#FF334155"; }
            if (key == "Theme.BorderStrong") { return "#FF4F46E5"; }
            if (key == "Theme.BorderFocus") { return "#FF38BDF8"; }
            if (key == "Theme.TextPrimary") { return "#FFF1F5F9"; }
            if (key == "Theme.TextSecondary") { return "#FFCBD5E1"; }
            if (key == "Theme.TextMuted") { return "#FF94A3B8"; }
            if (key == "Theme.TextOnAccent") { return "#FFFFFFFF"; }
            if (key == "Theme.Accent") { return "#FF4F46E5"; }
            if (key == "Theme.AccentHover") { return "#FF818CF8"; }
            if (key == "Theme.AccentSubtle") { return "#264F46E5"; }
            if (key == "Theme.Success") { return "#FF059669"; }
            if (key == "Theme.Warning") { return "#FFD97706"; }
            if (key == "Theme.Danger") { return "#FFE11D48"; }
            if (key == "Theme.Info") { return "#FF4338CA"; }
            if (key == "Theme.Purple") { return "#FF7C3AED"; }
            if (key == "Theme.BadgeScene") { return "#FF10B981"; }
            if (key == "Theme.BadgeXaml") { return "#FF38BDF8"; }
            if (key == "Theme.BadgeMotion") { return "#FFA855F7"; }
            if (key == "Theme.BadgeScript") { return "#FFF59E0B"; }
            if (key == "Theme.OverlayBg") { return "#EE090E1C"; }
            if (key == "Theme.Transparent") { return "#00000000"; }
            if (key == "Theme.AnimInterpBg") { return "#26F59E0B"; }
            if (key == "Theme.AnimInterpBorder") { return "#FFD97706"; }
            if (key == "Theme.AnimKeyBg") { return "#30E11D48"; }
            if (key == "Theme.AnimKeyBorder") { return "#FFE11D48"; }
            if (key == "Theme.RecBannerBg") { return "#FFD62839"; }
            if (key == "Theme.PrefabAccent") { return "#FF4FC1FF"; }
            if (key == "Theme.IconMuted") { return "#FFC5C5C8"; }
            if (key == "Theme.AxisX") { return "#FFF87171"; }
            if (key == "Theme.AxisY") { return "#FF34D399"; }
            if (key == "Theme.AxisZ") { return "#FF60A5FA"; }
            return "#FFF1F5F9";
        }
        if (th == "Light") {
            if (key == "Theme.BgDeep") { return "#FFE6E8EE"; }
            if (key == "Theme.BgCanvas") { return "#FFE2E8F0"; }
            if (key == "Theme.BgPanel") { return "#FFF1F5F9"; }
            if (key == "Theme.BgHeader") { return "#FFE2E8F0"; }
            if (key == "Theme.BgSurface") { return "#FFFFFFFF"; }
            if (key == "Theme.BgInput") { return "#FFFFFFFF"; }
            if (key == "Theme.BgHover") { return "#FFCBD5E1"; }
            if (key == "Theme.BgToggleActive") { return "#FFDCE4F0"; }
            if (key == "Theme.BorderToggleActive") { return "#FF94A3B8"; }
            if (key == "Theme.BgSelected") { return "#FFDBEAFE"; }
            if (key == "Theme.BgToolbarGroup") { return "#FFDCE3EC"; }
            if (key == "Theme.BgCard") { return "#FFFFFFFF"; }
            if (key == "Theme.BgCardHeader") { return "#FFE2E8F0"; }
            if (key == "Theme.BgModalScrim") { return "#770F172A"; }
            if (key == "Theme.Border") { return "#FFCBD5E1"; }
            if (key == "Theme.BorderSubtle") { return "#FFE2E8F0"; }
            if (key == "Theme.BorderPopup") { return "#FF94A3B8"; }
            if (key == "Theme.BorderStrong") { return "#FF0284C7"; }
            if (key == "Theme.BorderFocus") { return "#FF005FB8"; }
            if (key == "Theme.TextPrimary") { return "#FF0F172A"; }
            if (key == "Theme.TextSecondary") { return "#FF334155"; }
            if (key == "Theme.TextMuted") { return "#FF475569"; }
            if (key == "Theme.TextOnAccent") { return "#FFFFFFFF"; }
            if (key == "Theme.Accent") { return "#FF2563EB"; }
            if (key == "Theme.AccentHover") { return "#FF0284C7"; }
            if (key == "Theme.AccentSubtle") { return "#262563EB"; }
            if (key == "Theme.Success") { return "#FF16A34A"; }
            if (key == "Theme.Warning") { return "#FFD97706"; }
            if (key == "Theme.Danger") { return "#FFDC2626"; }
            if (key == "Theme.Info") { return "#FF0284C7"; }
            if (key == "Theme.Purple") { return "#FF7C3AED"; }
            if (key == "Theme.BadgeScene") { return "#FF16A34A"; }
            if (key == "Theme.BadgeXaml") { return "#FF2563EB"; }
            if (key == "Theme.BadgeMotion") { return "#FF7C3AED"; }
            if (key == "Theme.BadgeScript") { return "#FFD97706"; }
            if (key == "Theme.OverlayBg") { return "#F2FFFFFF"; }
            if (key == "Theme.Transparent") { return "#00000000"; }
            if (key == "Theme.AnimInterpBg") { return "#26D97706"; }
            if (key == "Theme.AnimInterpBorder") { return "#FFD97706"; }
            if (key == "Theme.AnimKeyBg") { return "#2AD92626"; }
            if (key == "Theme.AnimKeyBorder") { return "#FFDC2626"; }
            if (key == "Theme.RecBannerBg") { return "#FFDC2626"; }
            if (key == "Theme.PrefabAccent") { return "#FF0284C7"; }
            if (key == "Theme.IconMuted") { return "#FF475569"; }
            if (key == "Theme.AxisX") { return "#FFDC2626"; }
            if (key == "Theme.AxisY") { return "#FF16A34A"; }
            if (key == "Theme.AxisZ") { return "#FF2563EB"; }
            return "#FF0F172A";
        }
        if (th == "HighContrast") {
            if (key == "Theme.BgDeep") { return "#FF000000"; }
            if (key == "Theme.BgCanvas") { return "#FF000000"; }
            if (key == "Theme.BgPanel") { return "#FF050505"; }
            if (key == "Theme.BgHeader") { return "#FF0F0F0F"; }
            if (key == "Theme.BgSurface") { return "#FF121212"; }
            if (key == "Theme.BgInput") { return "#FF181818"; }
            if (key == "Theme.BgHover") { return "#FF262626"; }
            if (key == "Theme.BgToggleActive") { return "#FF1F2937"; }
            if (key == "Theme.BorderToggleActive") { return "#FF00E5FF"; }
            if (key == "Theme.BgSelected") { return "#FF004D60"; }
            if (key == "Theme.BgToolbarGroup") { return "#FF0A0A0A"; }
            if (key == "Theme.BgCard") { return "#FF0A0A0A"; }
            if (key == "Theme.BgCardHeader") { return "#FF141414"; }
            if (key == "Theme.BgModalScrim") { return "#CC000000"; }
            if (key == "Theme.Border") { return "#FFFFFFFF"; }
            if (key == "Theme.BorderSubtle") { return "#FF888888"; }
            if (key == "Theme.BorderPopup") { return "#FFFFFFFF"; }
            if (key == "Theme.BorderStrong") { return "#FF00E5FF"; }
            if (key == "Theme.BorderFocus") { return "#FFFFFF00"; }
            if (key == "Theme.TextPrimary") { return "#FFFFFFFF"; }
            if (key == "Theme.TextSecondary") { return "#FFFFFFFF"; }
            if (key == "Theme.TextMuted") { return "#FFFFEA00"; }
            if (key == "Theme.TextOnAccent") { return "#FF000000"; }
            if (key == "Theme.Accent") { return "#FF00E5FF"; }
            if (key == "Theme.AccentHover") { return "#FF00FFFF"; }
            if (key == "Theme.AccentSubtle") { return "#3300E5FF"; }
            if (key == "Theme.Success") { return "#FF00FF66"; }
            if (key == "Theme.Warning") { return "#FFFFEA00"; }
            if (key == "Theme.Danger") { return "#FFFF3366"; }
            if (key == "Theme.Info") { return "#FF00E5FF"; }
            if (key == "Theme.Purple") { return "#FFE066FF"; }
            if (key == "Theme.BadgeScene") { return "#FF00FF66"; }
            if (key == "Theme.BadgeXaml") { return "#FF00E5FF"; }
            if (key == "Theme.BadgeMotion") { return "#FFE066FF"; }
            if (key == "Theme.BadgeScript") { return "#FFFFEA00"; }
            if (key == "Theme.OverlayBg") { return "#F5000000"; }
            if (key == "Theme.Transparent") { return "#00000000"; }
            if (key == "Theme.AnimInterpBg") { return "#33FFEA00"; }
            if (key == "Theme.AnimInterpBorder") { return "#FFFFEA00"; }
            if (key == "Theme.AnimKeyBg") { return "#33FF3366"; }
            if (key == "Theme.AnimKeyBorder") { return "#FFFF3366"; }
            if (key == "Theme.RecBannerBg") { return "#FFFF3366"; }
            if (key == "Theme.PrefabAccent") { return "#FF00E5FF"; }
            if (key == "Theme.IconMuted") { return "#FFFFFFFF"; }
            if (key == "Theme.AxisX") { return "#FFFF3366"; }
            if (key == "Theme.AxisY") { return "#FF00FF66"; }
            if (key == "Theme.AxisZ") { return "#FF00E5FF"; }
            return "#FFFFFFFF";
        }
        // DarkSlate (Style A Default — UE5.5 + JetBrains New UI Cool-Charcoal Elevation)
        if (key == "Theme.BgDeep") { return "#FF0F1013"; }
        if (key == "Theme.BgCanvas") { return "#FF131519"; }
        if (key == "Theme.BgPanel") { return "#FF1A1C20"; }
        if (key == "Theme.BgHeader") { return "#FF212429"; }
        if (key == "Theme.BgSurface") { return "#FF22252C"; }
        if (key == "Theme.BgInput") { return "#FF262932"; }
        if (key == "Theme.BgHover") { return "#FF2E323C"; }
        if (key == "Theme.BgToggleActive") { return "#FF323641"; }
        if (key == "Theme.BorderToggleActive") { return "#FF474D5C"; }
        if (key == "Theme.BgSelected") { return "#FF213554"; }
        if (key == "Theme.BgToolbarGroup") { return "#FF16181D"; }
        if (key == "Theme.BgCard") { return "#FF1F2227"; }
        if (key == "Theme.BgCardHeader") { return "#FF252830"; }
        if (key == "Theme.BgModalScrim") { return "#AA07080B"; }
        if (key == "Theme.Border") { return "#FF2C303A"; }
        if (key == "Theme.BorderSubtle") { return "#FF242730"; }
        if (key == "Theme.BorderPopup") { return "#FF393E4A"; }
        if (key == "Theme.BorderStrong") { return "#FF3574F0"; }
        if (key == "Theme.BorderFocus") { return "#FF3574F0"; }
        if (key == "Theme.TextPrimary") { return "#FFECEEF2"; }
        if (key == "Theme.TextSecondary") { return "#FFB8BDC7"; }
        if (key == "Theme.TextMuted") { return "#FF767C89"; }
        if (key == "Theme.TextOnAccent") { return "#FFFFFFFF"; }
        if (key == "Theme.Accent") { return "#FF3574F0"; }
        if (key == "Theme.AccentHover") { return "#FF6CA0FF"; }
        if (key == "Theme.AccentSubtle") { return "#263574F0"; }
        if (key == "Theme.Success") { return "#FF3FB950"; }
        if (key == "Theme.Warning") { return "#FFD29922"; }
        if (key == "Theme.Danger") { return "#FFF14C4C"; }
        if (key == "Theme.Info") { return "#FF75BEFF"; }
        if (key == "Theme.Purple") { return "#FFB180D7"; }
        if (key == "Theme.BadgeScene") { return "#FF3FB950"; }
        if (key == "Theme.BadgeXaml") { return "#FF6CA0FF"; }
        if (key == "Theme.BadgeMotion") { return "#FFB180D7"; }
        if (key == "Theme.BadgeScript") { return "#FFD29922"; }
        if (key == "Theme.OverlayBg") { return "#EE1A1C20"; }
        if (key == "Theme.Transparent") { return "#00000000"; }
        if (key == "Theme.AnimInterpBg") { return "#26D29922"; }
        if (key == "Theme.AnimInterpBorder") { return "#FFD29922"; }
        if (key == "Theme.AnimKeyBg") { return "#30E04343"; }
        if (key == "Theme.AnimKeyBorder") { return "#FFE04343"; }
        if (key == "Theme.RecBannerBg") { return "#FFD93838"; }
        if (key == "Theme.PrefabAccent") { return "#FF4FC1FF"; }
        if (key == "Theme.IconMuted") { return "#FFB8BDC7"; }
        if (key == "Theme.AxisX") { return "#FFE05252"; }
        if (key == "Theme.AxisY") { return "#FF4CAF50"; }
        if (key == "Theme.AxisZ") { return "#FF3B82F6"; }
        return "#FFB8BDC7";
    }

    public SolidColorBrush ThemeBrush(string key) {
        return new SolidColorBrush(this.ThemeHex(key));
    }

    public uint ThemeRgba(string key, uint alphaOverride) {
        string hex = this.ThemeHex(key);
        if (hex == null || hex.Length != 9) {
            return ParseUtil.PackArgb(alphaOverride, 226u, 232u, 240u);
        }
        uint a = alphaOverride > 0u ? alphaOverride : this.ParseHexByte(hex.Substring(1, 2));
        uint r = this.ParseHexByte(hex.Substring(3, 2));
        uint g = this.ParseHexByte(hex.Substring(5, 2));
        uint b = this.ParseHexByte(hex.Substring(7, 2));
        return ParseUtil.PackArgb(a, r, g, b);
    }

    private uint ParseHexNibble(string ch) {
        if (ch == "0") { return 0u; }
        if (ch == "1") { return 1u; }
        if (ch == "2") { return 2u; }
        if (ch == "3") { return 3u; }
        if (ch == "4") { return 4u; }
        if (ch == "5") { return 5u; }
        if (ch == "6") { return 6u; }
        if (ch == "7") { return 7u; }
        if (ch == "8") { return 8u; }
        if (ch == "9") { return 9u; }
        if (ch == "A" || ch == "a") { return 10u; }
        if (ch == "B" || ch == "b") { return 11u; }
        if (ch == "C" || ch == "c") { return 12u; }
        if (ch == "D" || ch == "d") { return 13u; }
        if (ch == "E" || ch == "e") { return 14u; }
        if (ch == "F" || ch == "f") { return 15u; }
        return 0u;
    }

    private uint ParseHexByte(string two) {
        if (two == null || two.Length < 2) { return 255u; }
        return this.ParseHexNibble(two.Substring(0, 1)) * 16u + this.ParseHexNibble(two.Substring(1, 1));
    }

    public void BindThemeBackground(UIElement el, string key) {
        if (el == null) { return; }
        el.SetResourceReference("Background", key);
    }

    public void BindThemeForeground(UIElement el, string key) {
        if (el == null) { return; }
        el.SetResourceReference("Foreground", key);
    }

    public void BindThemeBorder(UIElement el, string key) {
        if (el == null) { return; }
        el.SetResourceReference("BorderBrush", key);
    }

    private string[] AllThemeTokenKeys() {
        string[] keys = new string[47];
        keys[0] = "Theme.BgDeep";
        keys[1] = "Theme.BgCanvas";
        keys[2] = "Theme.BgPanel";
        keys[3] = "Theme.BgHeader";
        keys[4] = "Theme.BgSurface";
        keys[5] = "Theme.BgInput";
        keys[6] = "Theme.BgHover";
        keys[7] = "Theme.BgSelected";
        keys[8] = "Theme.BgToolbarGroup";
        keys[9] = "Theme.BgCard";
        keys[10] = "Theme.BgCardHeader";
        keys[11] = "Theme.BgModalScrim";
        keys[12] = "Theme.Border";
        keys[13] = "Theme.BorderSubtle";
        keys[14] = "Theme.BorderStrong";
        keys[15] = "Theme.BorderFocus";
        keys[16] = "Theme.TextPrimary";
        keys[17] = "Theme.TextSecondary";
        keys[18] = "Theme.TextMuted";
        keys[19] = "Theme.TextOnAccent";
        keys[20] = "Theme.Accent";
        keys[21] = "Theme.AccentHover";
        keys[22] = "Theme.AccentSubtle";
        keys[23] = "Theme.Success";
        keys[24] = "Theme.Warning";
        keys[25] = "Theme.Danger";
        keys[26] = "Theme.Info";
        keys[27] = "Theme.Purple";
        keys[28] = "Theme.BadgeScene";
        keys[29] = "Theme.BadgeXaml";
        keys[30] = "Theme.BadgeMotion";
        keys[31] = "Theme.BadgeScript";
        keys[32] = "Theme.OverlayBg";
        keys[33] = "Theme.Transparent";
        keys[34] = "Theme.AnimInterpBg";
        keys[35] = "Theme.AnimInterpBorder";
        keys[36] = "Theme.AnimKeyBg";
        keys[37] = "Theme.AnimKeyBorder";
        keys[38] = "Theme.RecBannerBg";
        keys[39] = "Theme.PrefabAccent";
        keys[40] = "Theme.IconMuted";
        keys[41] = "Theme.BgToggleActive";
        keys[42] = "Theme.BorderToggleActive";
        keys[43] = "Theme.BorderPopup";
        keys[44] = "Theme.AxisX";
        keys[45] = "Theme.AxisY";
        keys[46] = "Theme.AxisZ";
        return keys;
    }

    public void ApplyThemePaletteTokens(ResourceDictionary winRes, ResourceDictionary appRes) {
        string[] keys = this.AllThemeTokenKeys();
        for (int i = 0; i < keys.Length; i += 1) {
            string k = keys[i];
            SolidColorBrush b = this.ThemeBrush(k);
            if (winRes != null) {
                winRes.Set(k, b);
            }
            if (appRes != null) {
                appRes.Set(k, b);
            }
        }
        string layerActiveHex = this.ThemeHex("Theme.BgToggleActive");
        SolidColorBrush layerActiveBrush = new SolidColorBrush(layerActiveHex);
        SolidColorBrush surfBrush = this.ThemeBrush("Theme.BgPanel");
        SolidColorBrush bdrBrush = this.ThemeBrush("Theme.Border");
        SolidColorBrush accBrush = this.ThemeBrush("Theme.AccentHover");
        if (winRes != null) {
            winRes.Set("Aero.Workbench.LayerActiveBrush", layerActiveBrush);
            winRes.Set("Aero.Workbench.SurfaceBrush", surfBrush);
            winRes.Set("Aero.Workbench.BorderBrush", bdrBrush);
            winRes.Set("Aero.Workbench.AccentBrush", accBrush);
        }
        if (appRes != null) {
            appRes.Set("Aero.Workbench.LayerActiveBrush", layerActiveBrush);
            appRes.Set("Aero.Workbench.SurfaceBrush", surfBrush);
            appRes.Set("Aero.Workbench.BorderBrush", bdrBrush);
            appRes.Set("Aero.Workbench.AccentBrush", accBrush);
        }
    }

    public void PopulateThemeResources() {
        ResourceDictionary winRes = this.Resources;
        if (winRes == null) {
            winRes = new ResourceDictionary();
            this.Resources = winRes;
        }
        ResourceDictionary appRes = ResourceDictionary.GlobalApplicationResources();
        this.ApplyThemePaletteTokens(winRes, appRes);
        string popBgHex = this.ThemeHex("Theme.BgSurface");
        string popBorderHex = this.ThemeHex("Theme.BorderPopup");

        string ttFgHex = this.ThemeHex("Theme.TextPrimary");
        var ttTpl = new DataTemplate((object data) => {
            var tb = new TextBlock(DependencyObject.UnboxString(DependencyObject.BoxObject(data), ""));
            tb.FontSize = 12.0f;
            tb.Foreground = new SolidColorBrush(ttFgHex);
            tb.SetResourceReference("Foreground", "Theme.TextPrimary");
            tb.TextWrapping = TextWrapping.Wrap;
            tb.MaxWidth = 344.0f;
            return tb;
        });
        var ttStyle = new Style("ToolTip");
        ttStyle.AddSetter("Background", popBgHex);
        ttStyle.AddSetter("Foreground", ttFgHex);
        ttStyle.AddSetter("BorderBrush", popBorderHex);
        ttStyle.AddSetter("BorderThickness", "1");
        ttStyle.AddSetter("CornerRadius", "5");
        ttStyle.AddSetter("Padding", "8,4,8,4");
        ttStyle.AddSetter("FontSize", 12.0f);
        ttStyle.AddSetter("MaxWidth", 360.0f);
        ttStyle.AddSetter("TextWrapping", "Wrap");
        ttStyle.AddSetter("ContentTemplate", ttTpl);
        winRes.Set("ToolTip", ttStyle);
        if (appRes != null) {
            appRes.Set("ToolTip", ttStyle);
        }

        var cmStyle = new Style("ContextMenu");
        cmStyle.AddSetter("Background", popBgHex);
        cmStyle.AddSetter("BorderBrush", popBorderHex);
        cmStyle.AddSetter("BorderThickness", "1");
        cmStyle.AddSetter("CornerRadius", "6");
        cmStyle.AddSetter("Padding", "4");
        cmStyle.AddSetter("MinWidth", 164.0f);
        winRes.Set("ContextMenu", cmStyle);
        if (appRes != null) {
            appRes.Set("ContextMenu", cmStyle);
        }

        var miStyle = new Style("MenuItem");
        miStyle.AddSetter("Background", this.ThemeHex("Theme.Transparent"));
        miStyle.AddSetter("Foreground", this.ThemeHex("Theme.TextPrimary"));
        miStyle.AddSetter("FontSize", 12.0f);
        miStyle.AddSetter("Padding", "8,4,10,4");
        miStyle.AddSetter("CornerRadius", "4");
        var miHover = new Trigger("IsMouseOver", true);
        miHover.AddSetter("Background", this.ThemeHex("Theme.BgHover"));
        miStyle.AddTrigger(miHover);
        var miOpen = new Trigger("IsSubmenuOpen", true);
        miOpen.AddSetter("Background", this.ThemeHex("Theme.BgHover"));
        miStyle.AddTrigger(miOpen);
        var miDis = new Trigger("IsEnabled", false);
        miDis.AddSetter("Opacity", 0.45f);
        miStyle.AddTrigger(miDis);
        winRes.Set("MenuItem", miStyle);
        if (appRes != null) {
            appRes.Set("MenuItem", miStyle);
        }

        var menuSepStyle = new Style("Separator");
        menuSepStyle.AddSetter("Height", 1.0f);
        menuSepStyle.AddSetter("Margin", "6,4,6,4");
        menuSepStyle.AddSetter("HorizontalAlignment", "Stretch");
        menuSepStyle.AddSetter("Background", this.ThemeHex("Theme.Border"));
        winRes.Set("MenuItem.SeparatorStyleKey", menuSepStyle);
        if (appRes != null) {
            appRes.Set("MenuItem.SeparatorStyleKey", menuSepStyle);
        }

        var tbSepStyle = new Style("Separator");
        tbSepStyle.AddSetter("Width", 1.0f);
        tbSepStyle.AddSetter("Height", 16.0f);
        tbSepStyle.AddSetter("Margin", "4,0,4,0");
        tbSepStyle.AddSetter("VerticalAlignment", "Center");
        tbSepStyle.AddSetter("HorizontalAlignment", "Center");
        tbSepStyle.AddSetter("Background", this.ThemeHex("Theme.Border"));
        winRes.Set("ToolBar.SeparatorStyleKey", tbSepStyle);
        if (appRes != null) {
            appRes.Set("ToolBar.SeparatorStyleKey", tbSepStyle);
        }
        this.Resources = winRes;
    }

    private void ApplyThemeToDockTabGroup(DockTabGroup grp) {
        if (grp == null) { return; }
        grp.Background = this.ThemeBrush("Theme.BgPanel");
        grp.BorderBrush = this.ThemeBrush("Theme.Border");
        UIElement[] children = grp.Children();
        if (children != null) {
            for (int i = 0; i < children.Length; i += 1) {
                UIElement ch = children[i];
                if (ch is Border) {
                    Border b = ch as Border;
                    if (b != null) {
                        b.Background = this.ThemeBrush("Theme.BgHeader");
                        b.BorderBrush = this.ThemeBrush("Theme.Border");
                    }
                }
            }
        }
        UIElement[] tabs = grp.TabButtons();
        int selIdx = grp.SelectedIndex;
        if (tabs != null) {
            for (int i = 0; i < tabs.Length; i += 1) {
                Border tb = tabs[i] as Border;
                if (tb == null) { continue; }
                bool isSel = (i == selIdx);
                tb.Background = this.ThemeBrush(isSel ? "Theme.BgPanel" : "Theme.Transparent");
                tb.BorderBrush = this.ThemeBrush(isSel ? "Theme.Accent" : "Theme.Transparent");
                TextBlock lbl = tb.Child as TextBlock;
                if (lbl != null) {
                    lbl.Foreground = this.ThemeBrush(isSel ? "Theme.TextPrimary" : "Theme.TextMuted");
                }
            }
        }
    }

    private void WalkAndThemeDockNode(UIElement node) {
        if (node == null) { return; }
        if (node is DockTabGroup) {
            this.ApplyThemeToDockTabGroup(node as DockTabGroup);
            return;
        }
        if (node is DockSplitNode) {
            DockSplitNode sp = node as DockSplitNode;
            if (sp != null) {
                sp.Background = this.ThemeBrush("Theme.BgCanvas");
                this.WalkAndThemeDockNode(sp.First);
                this.WalkAndThemeDockNode(sp.Second);
            }
        }
    }

    public void StyleStudioTextBox(TextBox box) {
        if (box == null) { return; }
        var self = this;
        TextBox capBox = box;
        box.MinWidth = 0.0f;
        box.MinHeight = 0.0f;
        box.CornerRadius = new CornerRadius(3.0f);
        box.MarkLocalProperty("CornerRadius");
        box.BorderThickness = new Thickness(1.0f);
        box.MarkLocalProperty("BorderThickness");
        box.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        box.MarkLocalProperty("Padding");
        box.HorizontalAlignment = HorizontalAlignment.Stretch;
        box.HorizontalContentAlignment = HorizontalAlignment.Left;
        box.VerticalContentAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(box, "Theme.BgCanvas");
        box.MarkLocalProperty("Background");
        this.BindThemeForeground(box, "Theme.TextPrimary");
        box.MarkLocalProperty("Foreground");
        this.BindThemeBorder(box, "Theme.Border");
        box.MarkLocalProperty("BorderBrush");
        box.CaretBrush = this.ThemeBrush("Theme.AccentHover");
        box.SelectionBrush = this.ThemeBrush("Theme.Accent");
        box.GotFocus += (object s, RoutedEventArgs e) => {
            self.BindThemeBorder(capBox, "Theme.BorderFocus");
        };
        box.LostFocus += (object s, RoutedEventArgs e) => {
            self.BindThemeBorder(capBox, "Theme.Border");
        };
        box.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e != null && e.ClickCount >= 2) {
                capBox.Focus();
                capBox.SelectAll();
                e.Handled = true;
            }
        };
        TextBoxUndoHelper.Attach(box);
    }

    public void WalkAndThemeInspectorSubtree(UIElement node) {
        if (node == null) { return; }
        node.RefreshDynamicResourcesRecursive();
    }

    private void RestyleViewportOverlayBadge(ViewportSurface vp, bool bottomLeft) {
        if (vp == null) { return; }
        UIElement[] vpChildren = vp.Children();
        if (vpChildren == null) { return; }
        for (int i = 0; i < vpChildren.Length; i += 1) {
            Grid hostGrid = vpChildren[i] as Grid;
            if (hostGrid == null) { continue; }
            UIElement[] gridChildren = hostGrid.Children();
            if (gridChildren == null) { continue; }
            for (int j = 0; j < gridChildren.Length; j += 1) {
                Border b = gridChildren[j] as Border;
                if (b == null) { continue; }
                TextBlock tb = b.Child as TextBlock;
                if (tb == null) { continue; }
                this.BindThemeBackground(b, "Theme.OverlayBg");
                this.BindThemeBorder(b, "Theme.Border");
                this.BindThemeForeground(tb, "Theme.TextMuted");
                b.CornerRadius = new CornerRadius(4.0f);
                b.Padding = new Thickness(7.0f, 2.0f, 7.0f, 2.0f);
                b.Margin = new Thickness(8.0f);
                b.Opacity = 0.80f;
                if (bottomLeft) {
                    b.HorizontalAlignment = HorizontalAlignment.Left;
                    b.VerticalAlignment = VerticalAlignment.Bottom;
                }
            }
        }
    }

    public void CloseMenuItemSubmenus(MenuItem mi) {
        if (mi == null) { return; }
        int n = mi.ItemCount();
        for (int i = 0; i < n; i += 1) {
            DependencyObject box = mi.GetItemBoxAt(i);
            if (box is MenuItem) {
                this.CloseMenuItemSubmenus(box as MenuItem);
            }
        }
        int cn = mi.ContainerCount();
        for (int i = 0; i < cn; i += 1) {
            UIElement c = mi.ContainerAt(i);
            if (c is MenuItem) {
                this.CloseMenuItemSubmenus(c as MenuItem);
            }
        }
        if (mi.IsSubmenuOpen) {
            mi.IsSubmenuOpen = false;
        }
    }

    public void CloseContextMenuSubmenus(ContextMenu cm) {
        if (cm == null) { return; }
        int n = cm.ItemCount();
        for (int i = 0; i < n; i += 1) {
            DependencyObject box = cm.GetItemBoxAt(i);
            if (box is MenuItem) {
                this.CloseMenuItemSubmenus(box as MenuItem);
            }
        }
        int cn = cm.ContainerCount();
        for (int i = 0; i < cn; i += 1) {
            UIElement c = cm.ContainerAt(i);
            if (c is MenuItem) {
                this.CloseMenuItemSubmenus(c as MenuItem);
            }
        }
    }

    internal ContextMenu[] _openStudioContextMenus;
    internal bool _contextMenuDismissHookRegistered = false;

    internal bool IsInsideContextMenuOrSubmenu(ContextMenu cm, UIElement target) {
        if (cm == null || target == null) { return false; }
        UIElement cmEl = cm;
        UIElement anchorEl = cm.PlacementTarget;
        UIElement cur = target;
        int guard = 0;
        while (cur != null && guard < 128) {
            guard += 1;
            if (this.IsSameElement(cur, cmEl)) { return true; }
            if (anchorEl != null && this.IsSameElement(cur, anchorEl)) { return false; }
            cur = BindingEngine.StepAncestor(cur);
        }
        return false;
    }

    internal void EnsureContextMenuDismissHook() {
        if (this._contextMenuDismissHookRegistered) { return; }
        this._contextMenuDismissHookRegistered = true;
        if (this._openStudioContextMenus == null) {
            this._openStudioContextMenus = new ContextMenu[0];
        }
        var self = this;
        InputDispatcher.RegisterPopupDismissHook((UIElement target, bool isEscape) => {
            if (self._openStudioContextMenus == null || self._openStudioContextMenus.Length == 0) {
                return;
            }
            ContextMenu[] snap = new ContextMenu[0];
            for (int i = 0; i < self._openStudioContextMenus.Length; i += 1) {
                snap.Push(self._openStudioContextMenus[i]);
            }
            for (int i = 0; i < snap.Length; i += 1) {
                ContextMenu cm = snap[i];
                if (cm == null || !cm.IsOpen) { continue; }
                if (isEscape) {
                    cm.IsOpen = false;
                    continue;
                }
                if (target != null && self.IsInsideContextMenuOrSubmenu(cm, target)) {
                    continue;
                }
                UIElement anchor = cm.PlacementTarget;
                if (target != null && anchor is Button && !self.IsSameElement(anchor.ContextMenu, cm)) {
                    if (self.IsSameElement(anchor, target) || anchor.IsAncestorOf(target)) {
                        continue;
                    }
                }
                cm.IsOpen = false;
            }
        });
    }

    public void PrepareCleanContextMenu(ContextMenu cm, bool restyleOnOpen = true) {
        if (cm == null) { return; }
        this.EnsureContextMenuDismissHook();
        cm.Effect = null;
        cm.MarkLocalProperty("Effect");
        this.BindThemeBackground(cm, "Theme.BgSurface");
        this.BindThemeBorder(cm, "Theme.BorderPopup");
        cm.BorderThickness = new Thickness(1.0f);
        cm.MarkLocalProperty("BorderThickness");
        cm.CornerRadius = new CornerRadius(6.0f);
        cm.MarkLocalProperty("CornerRadius");
        cm.Padding = new Thickness(4.0f);
        cm.MarkLocalProperty("Padding");
        if (cm.Tag == null) {
            cm.Tag = cm;
            var self = this;
            ContextMenu capturedCm = cm;
            bool firstOpen = true;
            cm.Opened += (object s, RoutedEventArgs e) => {
                if (self._openStudioContextMenus == null) {
                    self._openStudioContextMenus = new ContextMenu[0];
                }
                bool exists = false;
                for (int i = 0; i < self._openStudioContextMenus.Length; i += 1) {
                    if (self.IsSameElement(self._openStudioContextMenus[i], capturedCm)) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) {
                    self._openStudioContextMenus.Push(capturedCm);
                }
                if (firstOpen || restyleOnOpen) {
                    self.CleanContextMenuChildren(capturedCm);
                    firstOpen = false;
                }
            };
            cm.Closed += (object s, RoutedEventArgs e) => {
                if (self._openStudioContextMenus != null) {
                    for (int i = self._openStudioContextMenus.Length - 1; i >= 0; i -= 1) {
                        if (self._openStudioContextMenus[i] == null ||
                            !self._openStudioContextMenus[i].IsOpen ||
                            self.IsSameElement(self._openStudioContextMenus[i], capturedCm)) {
                            self._openStudioContextMenus.RemoveAt(i);
                        }
                    }
                }
                self.CloseContextMenuSubmenus(capturedCm);
            };
        }
        this.CleanContextMenuChildren(cm);
    }

    public MenuItem MakeStudioMenuItem(
        string iconName,
        string label,
        string shortcutText,
        bool isCheckable,
        bool isChecked,
        string iconBrushKey) {
        var mi = new MenuItem();
        mi.Padding = new Thickness(6.0f, 4.0f, 8.0f, 4.0f);
        mi.CornerRadius = new CornerRadius(4.0f);
        mi.FontSize = 11.5f;
        mi.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        if (shortcutText != null && shortcutText.Length > 0) {
            mi.InputGestureText = shortcutText;
        }

        var row = new Grid();
        bool hasIcon = (iconName != null && iconName.Length > 0);
        // Always reserve uniform 18px leading icon/check gutter so every menu label aligns on a straight vertical axis!
        string colSpec = isCheckable ? "14,18,Auto" : "18,Auto";
        int iconCol = isCheckable ? 1 : 0;
        int labelCol = isCheckable ? 2 : 1;
        row.SetColumnDefinitions(colSpec);
        row.ColumnSpacing = 6.0f;
        row.HorizontalAlignment = HorizontalAlignment.Stretch;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.IsHitTestVisible = false;

        if (isCheckable && isChecked) {
            Path chkIc = this.MakeVectorIcon("check", 10.5f, "Theme.AccentHover");
            chkIc.HorizontalAlignment = HorizontalAlignment.Center;
            chkIc.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(chkIc, 0);
            row.AddChild(chkIc);
        }

        if (hasIcon) {
            string icCol = (iconBrushKey != null && iconBrushKey.Length > 0)
                ? iconBrushKey
                : (isChecked ? "Theme.AccentHover" : "Theme.TextSecondary");
            Path ic = this.MakeVectorIcon(iconName, 12.5f, icCol);
            ic.HorizontalAlignment = HorizontalAlignment.Center;
            ic.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(ic, iconCol);
            row.AddChild(ic);
        }

        var lbl = new TextBlock(label == null ? "" : label);
        lbl.FontSize = 11.5f;
        lbl.FontWeight = isChecked ? "SemiBold" : "Normal";
        lbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lbl, isChecked ? "Theme.TextPrimary" : "Theme.TextSecondary");
        UIElement.SetGridColumn(lbl, labelCol);
        row.AddChild(lbl);

        mi.SetHeader(row);
        return mi;
    }

    public Separator MakeStudioMenuSeparator() {
        var sep = new Separator();
        sep.Height = 1.0f;
        sep.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        sep.HorizontalAlignment = HorizontalAlignment.Stretch;
        this.BindThemeBackground(sep, "Theme.Border");
        return sep;
    }

    public void PolishStudioTreeViewChrome(TreeView tree, float rowSpacing) {
        if (tree == null) { return; }
        UIElement[] tCh = tree.Children();
        if (tCh == null || tCh.Length == 0) {
            tree.ApplyTemplate();
            tCh = tree.Children();
        }
        tree.BorderThickness = new Thickness(0.0f);
        tree.MarkLocalProperty("BorderThickness");
        tree.CornerRadius = new CornerRadius(0.0f);
        tree.MarkLocalProperty("CornerRadius");
        this.BindThemeBackground(tree, "Theme.BgPanel");
        tree.MarkLocalProperty("Background");

        if (tCh != null && tCh.Length > 0) {
            ScrollViewer sv = tCh[0] as ScrollViewer;
            if (sv != null) {
                sv.BorderThickness = new Thickness(0.0f);
                sv.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
                sv.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
                this.HookAutoHideScrollViewer(sv);
                ItemsPresenter ip = sv.Content as ItemsPresenter;
                if (ip != null) {
                    StackPanel rootPanel = ip.EnsurePanel() as StackPanel;
                    if (rootPanel != null) {
                        rootPanel.Spacing = rowSpacing;
                    }
                }
            }
        }
    }

    public void PolishStudioTreeView(TreeView tree, float rowPadV, float indentPx, float rowSpacing) {
        if (tree == null) { return; }
        this.PolishStudioTreeViewChrome(tree, rowSpacing);

        int n = tree.ItemCount();
        for (int i = 0; i < n; i += 1) {
            DependencyObject box = tree.GetItemBoxAt(i);
            if (box is TreeViewItem) {
                this.PolishStudioTreeItemRecursive(box as TreeViewItem, rowPadV, indentPx, rowSpacing);
            }
        }
    }

    public void SyncPolishedTreeRowBackground(TreeViewItem tvi, Border rowHost) {
        if (tvi == null || rowHost == null) { return; }
        if (tvi.IsSelected) {
            rowHost.Background = this.ThemeBrush("Theme.BgSelected");
            rowHost.BorderBrush = this.ThemeBrush("Theme.Accent");
            rowHost.BorderThickness = new Thickness(2.0f, 0.0f, 0.0f, 0.0f);
        } else if (rowHost.IsMouseOver) {
            rowHost.Background = this.ThemeBrush("Theme.BgHover");
            rowHost.BorderBrush = Brushes.Transparent();
            rowHost.BorderThickness = new Thickness(2.0f, 0.0f, 0.0f, 0.0f);
        } else {
            rowHost.Background = Brushes.Transparent();
            rowHost.BorderBrush = Brushes.Transparent();
            rowHost.BorderThickness = new Thickness(2.0f, 0.0f, 0.0f, 0.0f);
        }
    }

    public void SyncPolishedTreeItemVisual(TreeViewItem tvi, Border expBtn, Border guideWrap) {
        if (tvi == null) { return; }
        bool hasKids = tvi.ItemCount() > 0;
        bool exp = tvi.IsExpanded;
        bool sel = tvi.IsSelected;
        if (expBtn != null) {
            if (hasKids) {
                expBtn.Opacity = 0.92f;
                expBtn.IsHitTestVisible = true;
                UIElement oldIc = expBtn.Child;
                Path ic = this.MakeVectorIcon(
                    exp ? "chevron_down" : "chevron_right",
                    8.5f,
                    sel ? "Theme.TextOnAccent" : "Theme.TextMuted");
                ic.HorizontalAlignment = HorizontalAlignment.Center;
                ic.VerticalAlignment = VerticalAlignment.Center;
                expBtn.Child = ic;
                if (oldIc != null) { oldIc.DisposeSubtree(); }
            } else {
                expBtn.Opacity = 0.0f;
                expBtn.IsHitTestVisible = false;
            }
        }
        if (guideWrap != null) {
            guideWrap.Visibility = (hasKids && exp) ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void PolishStudioTreeItemRecursive(TreeViewItem tvi, float rowPadV, float indentPx, float rowSpacing, int outlineDepth = -1) {
        if (tvi == null) { return; }
        UIElement[] tviCh = tvi.Children();
        if (tviCh == null || tviCh.Length == 0) {
            tvi.ApplyTemplate();
            tviCh = tvi.Children();
        }
        tvi.Background = Brushes.Transparent();

        var self = this;
        TreeViewItem capTvi = tvi;
        float capPadV = rowPadV;
        float capIndent = indentPx;
        float capSpace = rowSpacing;
        int childOutlineDepth = outlineDepth < 0 ? -1 : outlineDepth + 1;

        if (tviCh != null && tviCh.Length > 0) {
            StackPanel root = tviCh[0] as StackPanel;
            UIElement[] rootCh = root != null ? root.Children() : null;
            if (root != null && rootCh != null && rootCh.Length >= 2) {
                root.Spacing = 0.0f;
                Border rowHost = rootCh[0] as Border;
                UIElement secondSlot = rootCh[1];

                Border expBtn = null;
                if (rowHost != null) {
                    rowHost.CornerRadius = new CornerRadius(2.0f);
                    rowHost.Padding = new Thickness(3.0f, rowPadV, 6.0f, rowPadV);
                    StackPanel row = rowHost.Child as StackPanel;
                    UIElement[] rowKids = row != null ? row.Children() : null;
                    if (row != null && rowKids != null && rowKids.Length >= 2) {
                        row.Spacing = 2.0f;
                        if (rowKids.Length == 2 && (rowKids[0] is TextBlock)) {
                            TextBlock oldGlyph = rowKids[0] as TextBlock;
                            UIElement hdrPres = rowKids[1];
                            oldGlyph.Visibility = Visibility.Collapsed;
                            row.RemoveChild(hdrPres);

                            expBtn = new Border();
                            expBtn.Width = 15.0f;
                            expBtn.Height = 15.0f;
                            expBtn.CornerRadius = new CornerRadius(3.0f);
                            expBtn.VerticalAlignment = VerticalAlignment.Center;
                            this.BindThemeBackground(expBtn, "Theme.Transparent");
                            expBtn.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                                if (capTvi.ItemCount() > 0) {
                                    capTvi.IsExpanded = !capTvi.IsExpanded;
                                }
                                if (e != null) { e.Handled = true; }
                            };

                            row.AddChild(expBtn);
                            row.AddChild(hdrPres);
                        } else if (rowKids.Length >= 3 && (rowKids[1] is Border)) {
                            expBtn = rowKids[1] as Border;
                        }
                    }
                }

                Border guideWrap = null;
                if (secondSlot is ItemsPresenter) {
                    ItemsPresenter ip = secondSlot as ItemsPresenter;
                    StackPanel kidsPanel = ip.EnsurePanel() as StackPanel;
                    if (kidsPanel != null) {
                        kidsPanel.Spacing = rowSpacing;
                        kidsPanel.Margin = new Thickness(0.0f, rowSpacing, 0.0f, 0.0f);
                    }
                    root.RemoveChild(ip);
                    guideWrap = new Border();
                    if (outlineDepth >= 0) {
                        // XAML outline only. Leave scene and asset tree indent behavior unchanged.
                        guideWrap.Margin = new Thickness(outlineDepth < 3 ? 4.0f : 0.0f, 0.0f, 0.0f, 0.0f);
                        guideWrap.Padding = new Thickness(outlineDepth < 3 ? 3.0f : 0.0f, 0.0f, 0.0f, 0.0f);
                        guideWrap.BorderThickness = new Thickness(outlineDepth < 3 ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
                    } else {
                        guideWrap.Margin = new Thickness(9.5f, 0.0f, 0.0f, 0.0f);
                        guideWrap.Padding = new Thickness(Math.Maxf(4.0f, indentPx - 9.5f), 0.0f, 0.0f, 0.0f);
                        guideWrap.BorderThickness = new Thickness(1.0f, 0.0f, 0.0f, 0.0f);
                    }
                    this.BindThemeBorder(guideWrap, "Theme.BorderSubtle");
                    guideWrap.Child = ip;
                    root.AddChild(guideWrap);

                    Border capBtn = expBtn;
                    Border capGuide = guideWrap;
                    Border capRowHost = rowHost;
                    if (capRowHost != null) {
                        capTvi.AddStateInvalidatedHook(() => {
                            self.SyncPolishedTreeRowBackground(capTvi, capRowHost);
                        });
                        capRowHost.AddStateInvalidatedHook(() => {
                            self.SyncPolishedTreeRowBackground(capTvi, capRowHost);
                        });
                    }
                    tvi.Expanded += (object s, RoutedEventArgs e) => {
                        self.SyncPolishedTreeItemVisual(capTvi, capBtn, capGuide);
                        int kc = capTvi.ItemCount();
                        for (int ki = 0; ki < kc; ki += 1) {
                            DependencyObject kbox = capTvi.GetItemBoxAt(ki);
                            if (kbox is TreeViewItem) {
                                self.PolishStudioTreeItemRecursive(kbox as TreeViewItem, capPadV, capIndent, capSpace, childOutlineDepth);
                            }
                        }
                    };
                    tvi.Collapsed += (object s, RoutedEventArgs e) => {
                        self.SyncPolishedTreeItemVisual(capTvi, capBtn, capGuide);
                    };
                    tvi.Selected += (object s, RoutedEventArgs e) => {
                        self.SyncPolishedTreeItemVisual(capTvi, capBtn, capGuide);
                        self.SyncPolishedTreeRowBackground(capTvi, capRowHost);
                    };
                    tvi.Unselected += (object s, RoutedEventArgs e) => {
                        self.SyncPolishedTreeItemVisual(capTvi, capBtn, capGuide);
                        self.SyncPolishedTreeRowBackground(capTvi, capRowHost);
                    };
                } else if (secondSlot is Border) {
                    guideWrap = secondSlot as Border;
                }

                this.SyncPolishedTreeItemVisual(tvi, expBtn, guideWrap);
                this.SyncPolishedTreeRowBackground(tvi, rowHost);
            }
        }

        if (tvi.IsExpanded) {
            int subCount = tvi.ItemCount();
            for (int ci = 0; ci < subCount; ci += 1) {
                DependencyObject cbox = tvi.GetItemBoxAt(ci);
                if (cbox is TreeViewItem) {
                    this.PolishStudioTreeItemRecursive(cbox as TreeViewItem, rowPadV, indentPx, rowSpacing, childOutlineDepth);
                }
            }
        }
    }

    public void CleanContextMenuChildren(ContextMenu cm) {
        if (cm == null) { return; }
        int n = cm.ItemCount();
        for (int i = 0; i < n; i += 1) {
            DependencyObject box = cm.GetItemBoxAt(i);
            if (box is MenuItem) {
                this.CleanSingleMenuItemVisuals(box as MenuItem, false);
            } else if (box is Separator) {
                Separator sep = box as Separator;
                sep.Height = 1.0f;
                sep.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
                this.BindThemeBackground(sep, "Theme.Border");
            }
        }
        int cn = cm.ContainerCount();
        for (int i = 0; i < cn; i += 1) {
            UIElement c = cm.ContainerAt(i);
            if (c is MenuItem) {
                this.CleanSingleMenuItemVisuals(c as MenuItem, false);
            } else if (c is Separator) {
                Separator sep = c as Separator;
                sep.Height = 1.0f;
                sep.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
                this.BindThemeBackground(sep, "Theme.Border");
            }
        }
    }

    public void CleanPopupCardBorder(Popup p) {
        if (p == null || !(p.Child is Border)) { return; }
        Border subCard = p.Child as Border;
        if (subCard == null) { return; }
        subCard.Effect = null;
        subCard.MarkLocalProperty("Effect");
        this.BindThemeBackground(subCard, "Theme.BgSurface");
        this.BindThemeBorder(subCard, "Theme.BorderPopup");
        subCard.BorderThickness = new Thickness(1.0f);
        subCard.CornerRadius = new CornerRadius(6.0f);
        subCard.Padding = new Thickness(4.0f);
        var q = new UIElement[0];
        q.Push(subCard);
        int qi = 0;
        while (qi < q.Length) {
            UIElement cur = q[qi];
            qi += 1;
            if (cur == null) { continue; }
            if (cur is MenuItem) {
                this.CleanSingleMenuItemVisuals(cur as MenuItem, false);
                continue;
            }
            if (cur is Separator) {
                Separator sep = cur as Separator;
                sep.Height = 1.0f;
                sep.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
                this.BindThemeBackground(sep, "Theme.Border");
                continue;
            }
            UIElement[] ch = cur.Children();
            if (ch != null) {
                for (int i = 0; i < ch.Length; i += 1) {
                    if (ch[i] != null) { q.Push(ch[i]); }
                }
            }
        }
    }

    public void CleanSingleMenuItemVisuals(MenuItem mi, bool isTopLevel) {
        if (mi == null) { return; }
        if (isTopLevel) {
            mi.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            mi.MarkLocalProperty("Padding");
            mi.FontSize = 12.0f;
        } else {
            mi.Padding = new Thickness(7.0f, 4.0f, 9.0f, 4.0f);
            mi.MarkLocalProperty("Padding");
            mi.CornerRadius = new CornerRadius(4.0f);
            mi.MarkLocalProperty("CornerRadius");
            mi.FontSize = 12.0f;
        }
        bool showSubmenuArrow = !isTopLevel && mi.ItemCount() > 0;
        UIElement customGridHeader = mi.GetPropertyValue("Header") as Grid;
        bool hasCustomGridHeader = (customGridHeader != null);
        var q = new UIElement[0];
        q.Push(mi);
        int qi = 0;
        while (qi < q.Length) {
            UIElement cur = q[qi];
            qi += 1;
            if (cur == null) { continue; }
            if (cur is Popup) {
                this.CleanPopupCardBorder(cur as Popup);
            } else if (cur is TextBlock) {
                TextBlock tb = cur as TextBlock;
                if (tb != null) {
                    if (tb.Text == "▸" || tb.Text == ">" || tb.Name == "PART_SubmenuArrowHidden") {
                        tb.Name = "PART_SubmenuArrowHidden";
                        tb.Text = "";
                        tb.Width = 0.0f;
                        tb.Margin = new Thickness(0.0f);
                        Grid parentGrid = tb.Parent as Grid;
                        if (parentGrid != null) {
                            Path existingChev = null;
                            UIElement[] gCh = parentGrid.Children();
                            if (gCh != null) {
                                for (int gi = 0; gi < gCh.Length; gi += 1) {
                                    if (gCh[gi] is Path && gCh[gi].Name == "PART_SubmenuChevronPath") {
                                        existingChev = gCh[gi] as Path;
                                        break;
                                    }
                                }
                            }
                            if (existingChev == null) {
                                existingChev = this.MakeVectorIcon("chevron_right", 8.5f, "Theme.TextMuted");
                                existingChev.Name = "PART_SubmenuChevronPath";
                                existingChev.Margin = new Thickness(8.0f, 0.0f, 2.0f, 0.0f);
                                existingChev.VerticalAlignment = VerticalAlignment.Center;
                                UIElement.SetGridColumn(existingChev, 3);
                                parentGrid.AddChild(existingChev);
                            } else {
                                existingChev.Stroke = this.ThemeBrush("Theme.TextMuted");
                                existingChev.SetResourceReference("Stroke", "Theme.TextMuted");
                            }
                            existingChev.Visibility = showSubmenuArrow ? Visibility.Visible : Visibility.Collapsed;
                        }
                    } else if ((isTopLevel || hasCustomGridHeader) && (tb.Parent is Grid) && UIElement.GetGridColumn(tb) == 0 && !this.IsSameElement(tb.Parent, customGridHeader)) {
                        tb.Visibility = Visibility.Collapsed;
                        tb.Width = 0.0f;
                        tb.Margin = new Thickness(0.0f);
                    } else if (isTopLevel && (tb.Parent is Grid) && UIElement.GetGridColumn(tb) == 2) {
                        tb.Visibility = Visibility.Collapsed;
                        tb.Margin = new Thickness(0.0f);
                    } else if (!isTopLevel && UIElement.GetGridColumn(tb) == 2) {
                        if (tb.Text == null || tb.Text.Length == 0) {
                            tb.Margin = new Thickness(0.0f);
                        } else {
                            tb.FontSize = 10.5f;
                            tb.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
                            tb.Margin = new Thickness(18.0f, 0.0f, 2.0f, 0.0f);
                            tb.HorizontalAlignment = HorizontalAlignment.Right;
                            tb.VerticalAlignment = VerticalAlignment.Center;
                            this.BindThemeForeground(tb, "Theme.TextMuted");
                        }
                    }
                }
            }
            UIElement[] ch = cur.Children();
            if (ch != null) {
                for (int i = 0; i < ch.Length; i += 1) {
                    if (ch[i] != null && !(ch[i] is MenuItem)) {
                        q.Push(ch[i]);
                    }
                }
            }
        }
    }

    public void StripMenuItemSubCardShadow(MenuItem mi) {
        if (mi == null) { return; }
        this.CleanSingleMenuItemVisuals(mi, mi.IsTopLevel);
        int n = mi.ItemCount();
        for (int i = 0; i < n; i += 1) {
            DependencyObject box = mi.GetItemBoxAt(i);
            if (box is MenuItem) {
                this.CleanSingleMenuItemVisuals(box as MenuItem, false);
            }
        }
        int cn = mi.ContainerCount();
        for (int i = 0; i < cn; i += 1) {
            UIElement c = mi.ContainerAt(i);
            if (c is MenuItem) {
                this.CleanSingleMenuItemVisuals(c as MenuItem, false);
            }
        }
        UIElement[] winCh = this.Children();
        if (winCh != null) {
            for (int i = 0; i < winCh.Length; i += 1) {
                if (winCh[i] is Popup) {
                    Popup op = winCh[i] as Popup;
                    if (op != null && (op.PlacementTarget is MenuItem)) {
                        this.CleanPopupCardBorder(op);
                    }
                }
            }
        }
        Canvas ov = PopupService.ResolveOverlayCanvas(mi);
        if (ov != null) {
            UIElement[] ovCh = ov.Children();
            if (ovCh != null) {
                for (int i = 0; i < ovCh.Length; i += 1) {
                    if (ovCh[i] is Popup) {
                        Popup op2 = ovCh[i] as Popup;
                        if (op2 != null && (op2.PlacementTarget is MenuItem)) {
                            this.CleanPopupCardBorder(op2);
                        }
                    }
                }
            }
        }
    }

    public void PolishTopMenuBarImmediate() {
        if (this.TopMenuBar == null) { return; }
        this.TopMenuBar.ApplyTemplate();
        int n = this.TopMenuBar.ItemCount();
        for (int i = 0; i < n; i += 1) {
            DependencyObject box = this.TopMenuBar.GetItemBoxAt(i);
            if (box is MenuItem) {
                MenuItem mi = box as MenuItem;
                mi.IsTopLevel = true;
                mi.ApplyTemplate();
                this.CleanSingleMenuItemVisuals(mi, true);
            }
        }
        this.StripMenuTreeShadows(this.TopMenuBar);
    }

    public void StripMenuTreeShadows(UIElement root) {
        if (root == null) { return; }
        if (root is MenuItem) {
            MenuItem mi = root as MenuItem;
            this.StripMenuItemSubCardShadow(mi);
        }
        if (root is Menu) {
            Menu m = root as Menu;
            int n = m.ItemCount();
            for (int i = 0; i < n; i += 1) {
                DependencyObject box = m.GetItemBoxAt(i);
                if (box is MenuItem) {
                    this.CleanSingleMenuItemVisuals(box as MenuItem, true);
                    this.StripMenuItemSubCardShadow(box as MenuItem);
                }
            }
        }
        UIElement[] ch = root.Children();
        if (ch != null) {
            for (int i = 0; i < ch.Length; i += 1) {
                this.StripMenuTreeShadows(ch[i]);
            }
        }
    }

    private Border FindComboBoxDropBorder(ComboBox cb) {
        if (cb == null) { return null; }
        var q = new UIElement[0];
        q.Push(cb);
        int qi = 0;
        while (qi < q.Length) {
            UIElement cur = q[qi];
            qi += 1;
            if (cur == null) { continue; }
            if (cur is Popup) {
                Popup pop = cur as Popup;
                if (pop != null && pop.Child is Border) {
                    return pop.Child as Border;
                }
            }
            UIElement[] ch = cur.Children();
            if (ch != null) {
                for (int i = 0; i < ch.Length; i += 1) {
                    if (ch[i] != null) { q.Push(ch[i]); }
                }
            }
        }
        Canvas ov = PopupService.ResolveOverlayCanvas(cb);
        if (ov != null) {
            UIElement[] ovCh = ov.Children();
            if (ovCh != null) {
                for (int i = 0; i < ovCh.Length; i += 1) {
                    if (ovCh[i] is Popup) {
                        Popup op = ovCh[i] as Popup;
                        if (op != null && this.IsSameElement(op.PlacementTarget, cb) && op.Child is Border) {
                            return op.Child as Border;
                        }
                    }
                }
            }
        }
        return null;
    }

    public void SyncComboBoxDropDownChromeWidth(ComboBox cb) {
        if (cb == null) { return; }
        float matchW = cb.ActualWidth > 1.0f ? cb.ActualWidth : (cb.Width > 1.0f ? cb.Width : 120.0f);
        Border dropB = this.FindComboBoxDropBorder(cb);
        if (dropB != null) {
            dropB.Effect = null;
            dropB.MarkLocalProperty("Effect");
            dropB.Width = matchW;
            dropB.MinWidth = matchW;
            dropB.MaxWidth = matchW;
            dropB.CornerRadius = new CornerRadius(6.0f);
            this.BindThemeBackground(dropB, "Theme.BgSurface");
            this.BindThemeBorder(dropB, "Theme.BorderPopup");
        }
    }

    public float LanguageSelectorDropDownWidth() {
        Border dropB = this.FindComboBoxDropBorder(this.LanguageSelector);
        if (dropB == null) { return 0.0f; }
        return dropB.ActualWidth > 1.0f ? dropB.ActualWidth : dropB.Width;
    }

    private void CleanComboBoxChrome(ComboBox cb) {
        if (cb == null) { return; }
        float targetH = (cb.Height > 1.0f && !ParseUtil.IsNaN(cb.Height)) ? cb.Height : 22.0f;
        var q = new UIElement[0];
        q.Push(cb);
        int qi = 0;
        while (qi < q.Length) {
            UIElement cur = q[qi];
            qi += 1;
            if (cur == null) { continue; }
            if (cur is Border) {
                Border b = cur as Border;
                if (b != null && (b.MinHeight >= 22.0f || b.MinWidth >= 90.0f)) {
                    b.MinHeight = targetH;
                    b.CornerRadius = new CornerRadius(3.0f);
                    this.BindThemeBackground(b, "Theme.BgInput");
                    this.BindThemeBorder(b, "Theme.Border");
                }
            } else if (cur is Path) {
                Path p = cur as Path;
                if (p != null) {
                    p.Data = "M 3.5 6 L 8 10.5 L 12.5 6";
                    p.Width = 8.5f;
                    p.Height = 8.5f;
                    p.Stretch = Stretch.Uniform;
                    p.StrokeThickness = 1.4f;
                    p.HorizontalAlignment = HorizontalAlignment.Center;
                    p.VerticalAlignment = VerticalAlignment.Center;
                    p.Stroke = this.ThemeBrush("Theme.TextMuted");
                    p.SetResourceReference("Stroke", "Theme.TextMuted");
                }
            }
            UIElement[] ch = cur.Children();
            if (ch != null) {
                for (int i = 0; i < ch.Length; i += 1) {
                    if (ch[i] != null) { q.Push(ch[i]); }
                }
            }
        }
        this.SyncComboBoxDropDownChromeWidth(cb);
        if (this._hookedComboBoxes == null) { this._hookedComboBoxes = new ComboBox[0]; }
        bool hooked = false;
        for (int i = 0; i < this._hookedComboBoxes.Length; i += 1) {
            if (this.IsSameElement(this._hookedComboBoxes[i], cb)) {
                hooked = true;
                break;
            }
        }
        if (!hooked) {
            this._hookedComboBoxes.Push(cb);
            var self = this;
            ComboBox capturedCb = cb;
            cb.DropDownOpened += (object s, EventArgs e) => {
                self.SyncComboBoxDropDownChromeWidth(capturedCb);
            };
        }
    }

    public void AttachCleanMenuSubmenuHook(MenuItem mi) {
        if (mi == null) { return; }
        var self = this;
        MenuItem capturedMi = mi;
        mi.SubmenuOpened += (object s, RoutedEventArgs e) => {
            self.StripMenuItemSubCardShadow(capturedMi);
        };
        mi.SubmenuClosed += (object s, RoutedEventArgs e) => {
            int n = capturedMi.ItemCount();
            for (int i = 0; i < n; i += 1) {
                DependencyObject box = capturedMi.GetItemBoxAt(i);
                if (box is MenuItem) {
                    self.CloseMenuItemSubmenus(box as MenuItem);
                }
            }
            int cn = capturedMi.ContainerCount();
            for (int i = 0; i < cn; i += 1) {
                UIElement c = capturedMi.ContainerAt(i);
                if (c is MenuItem) {
                    self.CloseMenuItemSubmenus(c as MenuItem);
                }
            }
        };
    }

    public void ApplyThemeToDockOnly() {
        if (this.MainDock != null) {
            this.MainDock.Background = this.ThemeBrush("Theme.BgCanvas");
            this.WalkAndThemeDockNode(this.MainDock.RootDockNode());
        }
    }

    public ScrollViewer _activeHoveredScrollViewer;

    public int SetScrollViewerBarsOpacity(ScrollViewer sv, float alpha, bool animate) {
        if (sv == null) { return 0; }
        if (alpha > 0.5f) {
            if (this._activeHoveredScrollViewer != null && !this.IsSameElement(this._activeHoveredScrollViewer, sv)) {
                ScrollViewer prev = this._activeHoveredScrollViewer;
                this._activeHoveredScrollViewer = sv;
                this.SetScrollViewerBarsOpacity(prev, 0.0f, true);
            } else {
                this._activeHoveredScrollViewer = sv;
            }
        } else if (this._activeHoveredScrollViewer != null && this.IsSameElement(this._activeHoveredScrollViewer, sv)) {
            this._activeHoveredScrollViewer = null;
        }
        int barCount = 0;
        var q = new UIElement[0];
        q.Push(sv);
        int qi = 0;
        while (qi < q.Length) {
            UIElement cur = q[qi];
            qi += 1;
            if (cur == null) { continue; }
            if (!this.IsSameElement(cur, sv) && cur is ScrollViewer) { continue; }
            if (cur is ScrollBar) {
                ScrollBar sb = cur as ScrollBar;
                barCount += 1;
                sb.Opacity = alpha;
                if (animate && ParseUtil.IsValidHandle(sb.__nativeHandle)) {
                    Anim_StartFloatTo(sb.__nativeHandle, 0, alpha, 0.14f, 0, 0, 0.0f, false, 1);
                }
                continue;
            }
            UIElement[] ch = cur.Children();
            if (ch != null) {
                for (int i = 0; i < ch.Length; i += 1) {
                    if (ch[i] != null) { q.Push(ch[i]); }
                }
            }
        }
        return barCount;
    }

    public void FlushAutoHideScrollPostLayout() {
        if (this._autoHideScrollNeedsRescan) {
            this._autoHideScrollNeedsRescan = false;
            this.HookAutoHideScrollBarsSubtree(this);
        }
        if (this._pendingScrollBarInit != null && this._pendingScrollBarInit.Length > 0) {
            for (int i = this._pendingScrollBarInit.Length - 1; i >= 0; i -= 1) {
                ScrollViewer psv = this._pendingScrollBarInit[i];
                if (psv == null) {
                    this._pendingScrollBarInit.RemoveAt(i);
                    continue;
                }
                int found = this.SetScrollViewerBarsOpacity(psv, psv.IsMouseOver ? 1.0f : 0.0f, false);
                if (found > 0) {
                    this._pendingScrollBarInit.RemoveAt(i);
                }
            }
        }
    }

    private void EnsureAutoHideScrollPostLayoutHook() {
        if (this._autoHideScrollPostLayoutHooked) { return; }
        this._autoHideScrollPostLayoutHooked = true;
        var self = this;
        BindingEngine.AddPostLayoutHook(() => {
            self.FlushAutoHideScrollPostLayout();
        });
        this.MouseMove += (object s, MouseEventArgs e) => {
            ScrollViewer activeSv = self._activeHoveredScrollViewer;
            if (activeSv != null && e != null) {
                Point lp = e.GetPosition(activeSv);
                float sw = activeSv.ActualWidth > 1.0f ? activeSv.ActualWidth : activeSv.ScreenBoundsWidth;
                float sh = activeSv.ActualHeight > 1.0f ? activeSv.ActualHeight : activeSv.ScreenBoundsHeight;
                if (lp.X < 0.0f || lp.Y < 0.0f || lp.X > sw || lp.Y > sh) {
                    self.SetScrollViewerBarsOpacity(activeSv, 0.0f, true);
                }
            }
        };
    }

    public void HookAutoHideScrollViewer(ScrollViewer sv) {
        if (sv == null) { return; }
        if (this._autoHideScrollViewers == null) { this._autoHideScrollViewers = new ScrollViewer[0]; }
        if (this._pendingScrollBarInit == null) { this._pendingScrollBarInit = new ScrollViewer[0]; }
        for (int i = 0; i < this._autoHideScrollViewers.Length; i += 1) {
            if (this.IsSameElement(this._autoHideScrollViewers[i], sv)) {
                return;
            }
        }
        this._autoHideScrollViewers.Push(sv);
        var self = this;
        ScrollViewer capSv = sv;
        sv.MouseEnter += (object s, MouseEventArgs e) => {
            self.SetScrollViewerBarsOpacity(capSv, 1.0f, true);
        };
        sv.MouseLeave += (object s, MouseEventArgs e) => {
            self.SetScrollViewerBarsOpacity(capSv, 0.0f, true);
        };
        sv.MouseWheel += (object s, MouseWheelEventArgs e) => {
            if (capSv.IsMouseOver) {
                self.SetScrollViewerBarsOpacity(capSv, 1.0f, true);
            }
        };
        int found = this.SetScrollViewerBarsOpacity(sv, sv.IsMouseOver ? 1.0f : 0.0f, false);
        if (found == 0) {
            this._pendingScrollBarInit.Push(sv);
        }
        this.EnsureAutoHideScrollPostLayoutHook();
    }

    public void HookAutoHideScrollBarsSubtree(UIElement root) {
        if (root == null) { return; }
        var q = new UIElement[0];
        q.Push(root);
        int qi = 0;
        while (qi < q.Length) {
            UIElement cur = q[qi];
            qi += 1;
            if (cur == null) { continue; }
            if (cur is ScrollViewer) {
                this.HookAutoHideScrollViewer(cur as ScrollViewer);
            }
            UIElement[] ch = cur.Children();
            if (ch != null) {
                for (int i = 0; i < ch.Length; i += 1) {
                    if (ch[i] != null) { q.Push(ch[i]); }
                }
            }
        }
    }

    public void ApplyThemeToBuiltInControls() {
        this.ApplyThemeToDockOnly();
        this.HookAutoHideScrollBarsSubtree(this);
        this._autoHideScrollNeedsRescan = true;
        this.EnsureAutoHideScrollPostLayoutHook();
        if (this.EntityInspector != null) {
            this.EntityInspector.Background = this.ThemeBrush("Theme.BgPanel");
            this.WalkAndThemeInspectorSubtree(this.EntityInspector);
        }
        if (this.CodeWorkbench != null) {
            this.CodeWorkbench.SetThemeMode(this._activeThemeId);
        }
        if (this.XamlCodeWorkbench != null) {
            this.XamlCodeWorkbench.SetThemeMode(this._activeThemeId);
        }
        if (this.StateMachineGraph != null) {
            this.StateMachineGraph.SetThemeMode(this._activeThemeId);
        }
        if (this.MotionSmGraph != null) {
            this.MotionSmGraph.SetThemeMode(this._activeThemeId);
        }
        if (this.TopMenuBar != null) {
            this.StripMenuTreeShadows(this.TopMenuBar);
        }
        this.CleanComboBoxChrome(this.LanguageSelector);
        this.PrepareCleanContextMenu(this.OutlinerContextMenu);
        this.PrepareCleanContextMenu(this.ViewportContextMenu);
        if (this._btnGamePreset != null && this._btnGamePreset.ContextMenu != null) {
            this.PrepareCleanContextMenu(this._btnGamePreset.ContextMenu);
        }
        if (this.AssetFolderTree != null && this.AssetFolderTree.ContextMenu != null) {
            this.PrepareCleanContextMenu(this.AssetFolderTree.ContextMenu);
        }
        if (this.AssetListPanel != null && this.AssetListPanel.ContextMenu != null) {
            this.PrepareCleanContextMenu(this.AssetListPanel.ContextMenu);
        }
        this.RestyleViewportOverlayBadge(this.SceneViewport, true);
        this.RestyleViewportOverlayBadge(this.MotionViewport, true);
        this.RestyleViewportOverlayBadge(this.SequencerViewport, true);
        this.RestyleViewportOverlayBadge(this.GameViewport, false);
    }

    public bool HostSetTheme(string themeId) {
        if (themeId != "DarkSlate" && themeId != "Midnight" && themeId != "Light" && themeId != "HighContrast") {
            return false;
        }
        this._activeThemeId = themeId;
        this.PopulateThemeResources();
        this.RefreshDynamicResourcesRecursive();

        if (this.AddComponentPopup != null && this.AddComponentPopup.Child != null) {
            this.AddComponentPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.AttachScriptPopup != null && this.AttachScriptPopup.Child != null) {
            this.AttachScriptPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.QuickOpenPopup != null && this.QuickOpenPopup.Child != null) {
            this.QuickOpenPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.ProjectHubPopup != null && this.ProjectHubPopup.Child != null) {
            this.ProjectHubPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.ProjectSettingsPopup != null && this.ProjectSettingsPopup.Child != null) {
            this.ProjectSettingsPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.DeleteImpactPopup != null && this.DeleteImpactPopup.Child != null) {
            this.DeleteImpactPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.CrashRecoveryPopup != null && this.CrashRecoveryPopup.Child != null) {
            this.CrashRecoveryPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.PaneRootHistory != null) { this.PaneRootHistory.RefreshDynamicResourcesRecursive(); }
        if (this.PaneRootValidator != null) { this.PaneRootValidator.RefreshDynamicResourcesRecursive(); }
        if (this.PaneRootGameViewport != null) { this.PaneRootGameViewport.RefreshDynamicResourcesRecursive(); }
        if (this.PaneRootTilemapPalette != null) { this.PaneRootTilemapPalette.RefreshDynamicResourcesRecursive(); }
        if (this.PaneRootHierarchy != null) { this.PaneRootHierarchy.RefreshDynamicResourcesRecursive(); }
        if (this.PaneRootDocumentStage != null) { this.PaneRootDocumentStage.RefreshDynamicResourcesRecursive(); }
        if (this.PaneRootAnimation != null) { this.PaneRootAnimation.RefreshDynamicResourcesRecursive(); }
        if (this.PaneRootDiagnostics != null) { this.PaneRootDiagnostics.RefreshDynamicResourcesRecursive(); }
        if (this.TilemapBrushesDrawer != null) { this.TilemapBrushesDrawer.RefreshDynamicResourcesRecursive(); }
        if (this.UndoHistoryPopup != null && this.UndoHistoryPopup.Child != null) {
            this.UndoHistoryPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.DirtyCloseConfirmPopup != null && this.DirtyCloseConfirmPopup.Child != null) {
            this.DirtyCloseConfirmPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.GraphSearchPopup != null && this.GraphSearchPopup.Child != null) {
            this.GraphSearchPopup.Child.RefreshDynamicResourcesRecursive();
        }
        if (this.AssetInspectorHost != null) { this.AssetInspectorHost.RefreshDynamicResourcesRecursive(); }
        if (this.ContextInspectorHost != null) { this.ContextInspectorHost.RefreshDynamicResourcesRecursive(); }
        if (this.OutlinerContextMenu != null) { this.OutlinerContextMenu.RefreshDynamicResourcesRecursive(); }
        if (this.ViewportContextMenu != null) { this.ViewportContextMenu.RefreshDynamicResourcesRecursive(); }
        if (this._btnGamePreset != null && this._btnGamePreset.ContextMenu != null) {
            this._btnGamePreset.ContextMenu.RefreshDynamicResourcesRecursive();
        }
        if (this.AssetFolderTree != null && this.AssetFolderTree.ContextMenu != null) {
            this.AssetFolderTree.ContextMenu.RefreshDynamicResourcesRecursive();
        }
        if (this.AssetListPanel != null && this.AssetListPanel.ContextMenu != null) {
            this.AssetListPanel.ContextMenu.RefreshDynamicResourcesRecursive();
        }
        if (this._dndOverlayCanvas != null) {
            this._dndOverlayCanvas.RefreshDynamicResourcesRecursive();
        }

        if (this.ModalCardContainer != null) {
            this.ModalCardContainer.RefreshDynamicResourcesRecursive();
        }
        if (this._projectHubModalCard != null) { this._projectHubModalCard.RefreshDynamicResourcesRecursive(); }
        if (this._projectSettingsModalCard != null) { this._projectSettingsModalCard.RefreshDynamicResourcesRecursive(); }
        if (this._editorPreferencesCard != null) { this._editorPreferencesCard.RefreshDynamicResourcesRecursive(); }
        if (this._saveCustomLayoutCard != null) { this._saveCustomLayoutCard.RefreshDynamicResourcesRecursive(); }
        if (this._contentDrawerOverlayCard != null) { this._contentDrawerOverlayCard.RefreshDynamicResourcesRecursive(); }
        if (this._toastOverlayStack != null) { this._toastOverlayStack.RefreshDynamicResourcesRecursive(); }
        if (this._quickOpenModalCard != null) { this._quickOpenModalCard.RefreshDynamicResourcesRecursive(); }
        if (this._buildPublishModalCard != null) { this._buildPublishModalCard.RefreshDynamicResourcesRecursive(); }
        this.SyncBuildPublishVisuals();
        if (this._projectHubModalCard != null) { this._projectHubModalCard.RefreshDynamicResourcesRecursive(); }
        this.SyncProjectSettingsSelectorsVisual();

        this.ApplyThemeToBuiltInControls();
        this.UpdateOfpaToggleVisual();
        this.RebuildAddComponentPopup();
        this.RebuildAttachScriptPopup();
        this.RebuildOutlinerTree();
        this.RebuildFolderTree();
        this.RebuildBreadcrumbs();
        this.UpdateTilePresetButtonColors();
        this.HostSetAssetCategoryFilter(this._assetCategoryFilter);
        this.HostCommitScriptTabs();
        this.HostCommitDocumentTabs();
        if (this._btnLockInspector != null) {
            this.ApplyFlatIconToggleVisualWithColor(this._btnLockInspector, this._inspectorLockedUi ? "lock" : "unlock", this._inspectorLockedUi, "Theme.Warning", "Theme.TextSecondary", 13.0f);
        }
        this.RebuildConsoleRows();
        this.RebuildHistoryRows();
        this.RebuildValidatorRows();
        this.SyncGameToolbarThemeBrushes();
        this.SyncToolbarDynamicThemeBrushes();
        this.SyncTilemapPaletteToolbarBrushes();
        this.SyncXamlPreviewToggleVisual();
        this.RefreshGraphThemeColors();
        this.RefreshMotionStageChrome();
        this.RefreshSequencerStageChrome();
        this.RefreshAnimTimelineChrome();
        this.RefreshAnimEasingChrome();
        this.RebuildMotionHierarchyTree();
        this.RebuildProjectXamlResourcesList();

        if (this.SceneViewport != null) { this.SceneViewport.InvalidateGizmos(); }
        if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
        if (this.MotionSmGraph != null) { this.MotionSmGraph.InvalidateGraph(); }
        if (this.MotionSmOverlayCanvas != null) { this.MotionSmOverlayCanvas.InvalidateDraw(); }
        if (this._animTimelineDopeCanvas != null) { this._animTimelineDopeCanvas.InvalidateDraw(); }
        if (this._animEasingCanvas != null) { this._animEasingCanvas.InvalidateDraw(); }
        if (this.TilemapPaletteCanvas != null) { this.TilemapPaletteCanvas.InvalidateDraw(); }
        if (this.SequencerCurveCanvas != null) { this.SequencerCurveCanvas.InvalidateDraw(); }
        if (this.ProfilerChartCanvas != null) { this.ProfilerChartCanvas.InvalidateDraw(); }
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.InvalidateDraw(); }
        if (this.AudioWaveformCanvas != null) { this.AudioWaveformCanvas.InvalidateDraw(); }
        return true;
    }

    public string HostGetTheme() {
        return this._activeThemeId;
    }
}
