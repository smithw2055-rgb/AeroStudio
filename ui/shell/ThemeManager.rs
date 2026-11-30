module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    public string _activeThemeId = "DarkSlate";
    private ContextMenu[] _hookedContextMenus;
    private ComboBox[] _hookedComboBoxes;

    public string ThemeHex(string key) {
        string th = this._activeThemeId;
        if (th == "Midnight") {
            if (key == "Theme.BgCanvas") { return "#FF050811"; }
            if (key == "Theme.BgPanel") { return "#FF070C1A"; }
            if (key == "Theme.BgHeader") { return "#FF0B1224"; }
            if (key == "Theme.BgSurface") { return "#FF0F172A"; }
            if (key == "Theme.BgInput") { return "#FF162038"; }
            if (key == "Theme.BgHover") { return "#FF1E293B"; }
            if (key == "Theme.BgSelected") { return "#FF3730A3"; }
            if (key == "Theme.BgToolbarGroup") { return "#FF080D1B"; }
            if (key == "Theme.Border") { return "#FF1E293B"; }
            if (key == "Theme.BorderSubtle") { return "#FF1A2438"; }
            if (key == "Theme.BorderStrong") { return "#FF4F46E5"; }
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
            if (key == "Theme.OverlayBg") { return "#EE090E1C"; }
            if (key == "Theme.Transparent") { return "#00000000"; }
            return "#FFF1F5F9";
        }
        if (th == "Light") {
            if (key == "Theme.BgCanvas") { return "#FFE2E8F0"; }
            if (key == "Theme.BgPanel") { return "#FFF1F5F9"; }
            if (key == "Theme.BgHeader") { return "#FFE2E8F0"; }
            if (key == "Theme.BgSurface") { return "#FFFFFFFF"; }
            if (key == "Theme.BgInput") { return "#FFFFFFFF"; }
            if (key == "Theme.BgHover") { return "#FFCBD5E1"; }
            if (key == "Theme.BgSelected") { return "#FF2563EB"; }
            if (key == "Theme.BgToolbarGroup") { return "#FFDCE3EC"; }
            if (key == "Theme.Border") { return "#FFCBD5E1"; }
            if (key == "Theme.BorderSubtle") { return "#FFCBD5E1"; }
            if (key == "Theme.BorderStrong") { return "#FF0284C7"; }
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
            if (key == "Theme.OverlayBg") { return "#F2FFFFFF"; }
            if (key == "Theme.Transparent") { return "#00000000"; }
            return "#FF0F172A";
        }
        if (th == "HighContrast") {
            if (key == "Theme.BgCanvas") { return "#FF000000"; }
            if (key == "Theme.BgPanel") { return "#FF050505"; }
            if (key == "Theme.BgHeader") { return "#FF0F0F0F"; }
            if (key == "Theme.BgSurface") { return "#FF121212"; }
            if (key == "Theme.BgInput") { return "#FF181818"; }
            if (key == "Theme.BgHover") { return "#FF262626"; }
            if (key == "Theme.BgSelected") { return "#FF00E5FF"; }
            if (key == "Theme.BgToolbarGroup") { return "#FF0A0A0A"; }
            if (key == "Theme.Border") { return "#FFFFFFFF"; }
            if (key == "Theme.BorderSubtle") { return "#FF888888"; }
            if (key == "Theme.BorderStrong") { return "#FF00E5FF"; }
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
            if (key == "Theme.OverlayBg") { return "#F5000000"; }
            if (key == "Theme.Transparent") { return "#00000000"; }
            return "#FFFFFFFF";
        }
        // DarkSlate (Default — Elevated 3-Tier Next-Gen Workbench)
        if (key == "Theme.BgCanvas") { return "#FF0D1017"; }
        if (key == "Theme.BgPanel") { return "#FF141923"; }
        if (key == "Theme.BgHeader") { return "#FF19202E"; }
        if (key == "Theme.BgSurface") { return "#FF1E2636"; }
        if (key == "Theme.BgInput") { return "#FF252F42"; }
        if (key == "Theme.BgHover") { return "#FF2F3C54"; }
        if (key == "Theme.BgSelected") { return "#FF2563EB"; }
        if (key == "Theme.BgToolbarGroup") { return "#FF111620"; }
        if (key == "Theme.Border") { return "#FF293448"; }
        if (key == "Theme.BorderSubtle") { return "#FF20293A"; }
        if (key == "Theme.BorderStrong") { return "#FF3B82F6"; }
        if (key == "Theme.TextPrimary") { return "#FFF3F4F6"; }
        if (key == "Theme.TextSecondary") { return "#FFD1D5DB"; }
        if (key == "Theme.TextMuted") { return "#FF8B93A5"; }
        if (key == "Theme.TextOnAccent") { return "#FFFFFFFF"; }
        if (key == "Theme.Accent") { return "#FF2563EB"; }
        if (key == "Theme.AccentHover") { return "#FF60A5FA"; }
        if (key == "Theme.AccentSubtle") { return "#263B82F6"; }
        if (key == "Theme.Success") { return "#FF22C55E"; }
        if (key == "Theme.Warning") { return "#FFF59E0B"; }
        if (key == "Theme.Danger") { return "#FFEF4444"; }
        if (key == "Theme.Info") { return "#FF6366F1"; }
        if (key == "Theme.Purple") { return "#FFA855F7"; }
        if (key == "Theme.OverlayBg") { return "#E6141923"; }
        if (key == "Theme.Transparent") { return "#00000000"; }
        return "#FFD1D5DB";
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
        string[] keys = new string[25];
        keys[0] = "Theme.BgCanvas";
        keys[1] = "Theme.BgPanel";
        keys[2] = "Theme.BgHeader";
        keys[3] = "Theme.BgSurface";
        keys[4] = "Theme.BgInput";
        keys[5] = "Theme.BgHover";
        keys[6] = "Theme.BgSelected";
        keys[7] = "Theme.BgToolbarGroup";
        keys[8] = "Theme.Border";
        keys[9] = "Theme.BorderSubtle";
        keys[10] = "Theme.BorderStrong";
        keys[11] = "Theme.TextPrimary";
        keys[12] = "Theme.TextSecondary";
        keys[13] = "Theme.TextMuted";
        keys[14] = "Theme.TextOnAccent";
        keys[15] = "Theme.Accent";
        keys[16] = "Theme.AccentHover";
        keys[17] = "Theme.AccentSubtle";
        keys[18] = "Theme.Success";
        keys[19] = "Theme.Warning";
        keys[20] = "Theme.Danger";
        keys[21] = "Theme.Info";
        keys[22] = "Theme.Purple";
        keys[23] = "Theme.OverlayBg";
        keys[24] = "Theme.Transparent";
        return keys;
    }

    public void PopulateThemeResources() {
        ResourceDictionary winRes = this.Resources;
        if (winRes == null) {
            winRes = new ResourceDictionary();
            this.Resources = winRes;
        }
        ResourceDictionary appRes = ResourceDictionary.GlobalApplicationResources();
        string[] keys = this.AllThemeTokenKeys();
        for (int i = 0; i < keys.Length; i += 1) {
            string k = keys[i];
            SolidColorBrush b = this.ThemeBrush(k);
            winRes.Set(k, b);
            if (appRes != null) {
                appRes.Set(k, b);
            }
        }
        var ttStyle = new Style("ToolTip");
        ttStyle.AddSetter("Background", this.ThemeHex("Theme.BgSurface"));
        ttStyle.AddSetter("Foreground", this.ThemeHex("Theme.TextPrimary"));
        ttStyle.AddSetter("BorderBrush", this.ThemeHex("Theme.Border"));
        ttStyle.AddSetter("BorderThickness", "1");
        ttStyle.AddSetter("CornerRadius", "4");
        ttStyle.AddSetter("Padding", "8,4,8,4");
        ttStyle.AddSetter("FontSize", 11.5f);
        winRes.Set("ToolTip", ttStyle);
        if (appRes != null) {
            appRes.Set("ToolTip", ttStyle);
        }

        var cmStyle = new Style("ContextMenu");
        cmStyle.AddSetter("Background", this.ThemeHex("Theme.BgSurface"));
        cmStyle.AddSetter("BorderBrush", this.ThemeHex("Theme.Border"));
        cmStyle.AddSetter("BorderThickness", "1");
        cmStyle.AddSetter("CornerRadius", "5");
        cmStyle.AddSetter("Padding", "4");
        cmStyle.AddSetter("MinWidth", 170.0f);
        winRes.Set("ContextMenu", cmStyle);
        if (appRes != null) {
            appRes.Set("ContextMenu", cmStyle);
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
                tb.Background = this.ThemeBrush(isSel ? "Theme.BgInput" : "Theme.BgHeader");
                tb.BorderBrush = this.ThemeBrush(isSel ? "Theme.BorderStrong" : "Theme.Border");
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

    private void WalkAndThemeInspectorSubtree(UIElement node) {
        if (node == null || node is ColorPicker || node is CheckBox) { return; }
        if (node is Button) {
            Button btn = node as Button;
            if (btn != null) {
                string rawTxt = btn.ContentBox != null ? DependencyObject.UnboxString(btn.ContentBox, "") : "";
                if ((rawTxt == null || rawTxt.Length == 0) && (btn.Content is TextBlock)) {
                    TextBlock ctb = btn.Content as TextBlock;
                    if (ctb != null && ctb.Text != null) { rawTxt = ctb.Text; }
                }
                if (rawTxt == "Reset" || rawTxt == "Copy" || rawTxt == "Paste" || rawTxt == "×") {
                    string iconName = "reset";
                    string fgTok = "Theme.TextMuted";
                    string tipTxt = "Reset Component";
                    if (rawTxt == "Copy") {
                        iconName = "copy";
                        tipTxt = "Copy Component";
                    } else if (rawTxt == "Paste") {
                        iconName = "paste";
                        tipTxt = "Paste Component";
                    } else if (rawTxt == "×") {
                        iconName = "close";
                        fgTok = "Theme.Danger";
                        tipTxt = "Remove Component";
                    }
                    btn.Width = 22.0f;
                    btn.Height = 20.0f;
                    btn.Padding = new Thickness(0.0f);
                    btn.CornerRadius = new CornerRadius(3.0f);
                    btn.BorderThickness = new Thickness(1.0f);
                    btn.HorizontalContentAlignment = HorizontalAlignment.Center;
                    btn.VerticalContentAlignment = VerticalAlignment.Center;
                    this.BindThemeBackground(btn, "Theme.BgInput");
                    this.BindThemeBorder(btn, "Theme.BorderSubtle");
                    this.MarkButtonLocalChrome(btn);
                    btn.SetToolTip(tipTxt);
                    this.SetPureIconButtonContent(btn, iconName, fgTok, 11.0f);
                }
            }
            return;
        }
        if (node is Border) {
            Border b = node as Border;
            if (b != null) {
                if (b.BorderThickness.Top > 0.5f || b.BorderThickness.Left > 0.5f) {
                    b.Background = this.ThemeBrush("Theme.BgSurface");
                    b.BorderBrush = this.ThemeBrush("Theme.Border");
                } else {
                    b.Background = this.ThemeBrush("Theme.BgHeader");
                }
            }
        } else if (node is TextBlock) {
            TextBlock tb = node as TextBlock;
            if (tb != null) {
                tb.Foreground = this.ThemeBrush("Theme.TextPrimary");
            }
        } else if (node is TextBox) {
            TextBox txb = node as TextBox;
            if (txb != null) {
                txb.Background = this.ThemeBrush("Theme.BgInput");
                txb.Foreground = this.ThemeBrush("Theme.TextPrimary");
                txb.BorderBrush = this.ThemeBrush("Theme.Border");
            }
        }
        UIElement[] ch = node.Children();
        if (ch != null) {
            for (int i = 0; i < ch.Length; i += 1) {
                this.WalkAndThemeInspectorSubtree(ch[i]);
            }
        }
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

    public void PrepareCleanContextMenu(ContextMenu cm) {
        if (cm == null) { return; }
        cm.Effect = null;
        cm.MarkLocalProperty("Effect");
        this.BindThemeBackground(cm, "Theme.BgSurface");
        this.BindThemeBorder(cm, "Theme.Border");
        cm.BorderThickness = new Thickness(1.0f);
        cm.MarkLocalProperty("BorderThickness");
        cm.CornerRadius = new CornerRadius(5.0f);
        cm.MarkLocalProperty("CornerRadius");
        cm.Padding = new Thickness(4.0f);
        cm.MarkLocalProperty("Padding");
        if (this._hookedContextMenus == null) { this._hookedContextMenus = new ContextMenu[0]; }
        bool alreadyHooked = false;
        for (int i = 0; i < this._hookedContextMenus.Length; i += 1) {
            if (this.IsSameElement(this._hookedContextMenus[i], cm)) {
                alreadyHooked = true;
                break;
            }
        }
        if (!alreadyHooked) {
            this._hookedContextMenus.Push(cm);
            var self = this;
            ContextMenu capturedCm = cm;
            cm.Opened += (object s, RoutedEventArgs e) => {
                self.CleanContextMenuChildren(capturedCm);
            };
        }
        this.CleanContextMenuChildren(cm);
    }

    public void CleanContextMenuChildren(ContextMenu cm) {
        if (cm == null) { return; }
        int n = cm.ItemCount();
        for (int i = 0; i < n; i += 1) {
            DependencyObject box = cm.GetItemBoxAt(i);
            if (box is MenuItem) {
                this.CleanSingleMenuItemVisuals(box as MenuItem, false);
            }
        }
        int cn = cm.ContainerCount();
        for (int i = 0; i < cn; i += 1) {
            UIElement c = cm.ContainerAt(i);
            if (c is MenuItem) {
                this.CleanSingleMenuItemVisuals(c as MenuItem, false);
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
        this.BindThemeBorder(subCard, "Theme.Border");
        subCard.BorderThickness = new Thickness(1.0f);
        subCard.CornerRadius = new CornerRadius(5.0f);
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
        }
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
                    if (tb.Text == "▸") {
                        tb.Text = ">";
                        tb.FontSize = 11.0f;
                        tb.Margin = new Thickness(8.0f, 0.0f, 2.0f, 0.0f);
                        this.BindThemeForeground(tb, "Theme.TextMuted");
                    } else if (isTopLevel && UIElement.GetGridColumn(tb) == 2) {
                        tb.Visibility = Visibility.Collapsed;
                        tb.Margin = new Thickness(0.0f);
                    } else if (!isTopLevel && UIElement.GetGridColumn(tb) == 2 && (tb.Text == null || tb.Text.Length == 0)) {
                        tb.Margin = new Thickness(0.0f);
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
            dropB.CornerRadius = new CornerRadius(4.0f);
            this.BindThemeBackground(dropB, "Theme.BgSurface");
            this.BindThemeBorder(dropB, "Theme.Border");
        }
    }

    public float LanguageSelectorDropDownWidth() {
        Border dropB = this.FindComboBoxDropBorder(this.LanguageSelector);
        if (dropB == null) { return 0.0f; }
        return dropB.ActualWidth > 1.0f ? dropB.ActualWidth : dropB.Width;
    }

    private void CleanComboBoxChrome(ComboBox cb) {
        if (cb == null) { return; }
        float targetH = (cb.Height > 1.0f && !ParseUtil.IsNaN(cb.Height)) ? cb.Height : 24.0f;
        var q = new UIElement[0];
        q.Push(cb);
        int qi = 0;
        while (qi < q.Length) {
            UIElement cur = q[qi];
            qi += 1;
            if (cur == null) { continue; }
            if (cur is Border) {
                Border b = cur as Border;
                if (b != null && (b.MinHeight >= 24.0f || b.MinWidth >= 90.0f)) {
                    b.MinHeight = targetH;
                    b.CornerRadius = new CornerRadius(4.0f);
                    this.BindThemeBackground(b, "Theme.BgInput");
                    this.BindThemeBorder(b, "Theme.Border");
                }
            } else if (cur is Path) {
                Path p = cur as Path;
                if (p != null) {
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
    }

    public void ApplyThemeToBuiltInControls() {
        if (this.MainDock != null) {
            this.MainDock.Background = this.ThemeBrush("Theme.BgCanvas");
            this.WalkAndThemeDockNode(this.MainDock.RootDockNode());
        }
        if (this.EntityInspector != null) {
            this.EntityInspector.Background = this.ThemeBrush("Theme.BgPanel");
            this.WalkAndThemeInspectorSubtree(this.EntityInspector);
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
        if (this._btnLockInspector != null) {
            this.BindThemeBackground(this._btnLockInspector, this._inspectorLockedUi ? "Theme.Warning" : "Theme.BgInput");
        }
        this.RebuildConsoleRows();
        this.RebuildHistoryRows();
        this.RebuildValidatorRows();
        this.SyncGameToolbarThemeBrushes();
        this.SyncToolbarDynamicThemeBrushes();
        this.SyncTilemapPaletteToolbarBrushes();
        this.RebuildTilemapLayerButtons();
        this.RefreshGraphThemeColors();

        if (this.SceneViewport != null) { this.SceneViewport.InvalidateGizmos(); }
        if (this.GraphOverlayCanvas != null) { this.GraphOverlayCanvas.InvalidateDraw(); }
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
