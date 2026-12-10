// =============================================================================
// AeroStudio Shell — Anim2D v4 Pro Tools (F-Curves, RootMotion, Bulk Pivot/Retime,
// Slot x Skin x Equip Matrix Actions, A/B Work-Area Loop, Audio Preview & SM v4)
// Modular partial class auto-discovered by SessionLifecycle.cpp
// =============================================================================

module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    internal Button _btnA2V4Curves;
    internal Button _btnA2V4Bulk;
    internal Button _btnA2V4Matrix;
    internal Button _btnA2V4WorkArea;
    internal Button _btnA2V4AudioPlay;
    internal bool _a2V4WorkAreaEnabled = false;
    internal string _a2V4CurveChannel = "Opacity";

    // Stage Guides & Onion Skin Config local mirror for popover controls
    internal bool _a2GuideGpuPreview = true;
    internal bool _a2GuideLit2d = true;
    internal bool _a2GuideChecker = true;
    internal bool _a2GuideGrid = true;
    internal bool _a2GuideGround = true;
    internal bool _a2GuidePivot = true;
    internal bool _a2GuideRootTrail = true;
    internal int _a2OnionPrevFrames = 2;
    internal int _a2OnionNextFrames = 1;
    internal bool _a2OnionWrapLoop = true;
    internal bool _a2OnionInFront = false;

    // Live Slot x Skin x Equip Matrix state pushed from C++
    internal string[] _a2MatSlotNames = new string[0];
    internal string[] _a2MatSlotTex = new string[0];
    internal int[] _a2MatSlotBlend = new int[0];
    internal bool[] _a2MatSlotLit = new bool[0];
    internal string[] _a2MatSkinNames = new string[0];
    internal bool[] _a2MatSkinActive = new bool[0];
    internal string[] _a2MatOvSkin = new string[0];
    internal string[] _a2MatOvSlot = new string[0];
    internal string[] _a2MatOvTex = new string[0];
    internal bool[] _a2MatOvHasTint = new bool[0];
    internal string[] _a2MatEqMount = new string[0];
    internal string[] _a2MatEqAsset = new string[0];
    internal string[] _a2MatEqSlice = new string[0];
    internal int[] _a2MatEqOrder = new int[0];
    internal bool[] _a2MatEqVis = new bool[0];

    public void HostClearAnim2dMatrix() {
        this._a2MatSlotNames = new string[0];
        this._a2MatSlotTex = new string[0];
        this._a2MatSlotBlend = new int[0];
        this._a2MatSlotLit = new bool[0];
        this._a2MatSkinNames = new string[0];
        this._a2MatSkinActive = new bool[0];
        this._a2MatOvSkin = new string[0];
        this._a2MatOvSlot = new string[0];
        this._a2MatOvTex = new string[0];
        this._a2MatOvHasTint = new bool[0];
        this._a2MatEqMount = new string[0];
        this._a2MatEqAsset = new string[0];
        this._a2MatEqSlice = new string[0];
        this._a2MatEqOrder = new int[0];
        this._a2MatEqVis = new bool[0];
    }

    public void HostAddAnim2dMatrixSlot(string name, string texPath, int blendMode, bool lit2d) {
        this._a2MatSlotNames.Push(name == null ? "body" : name);
        this._a2MatSlotTex.Push(texPath == null ? "" : texPath);
        this._a2MatSlotBlend.Push(blendMode);
        this._a2MatSlotLit.Push(lit2d);
    }

    public void HostAddAnim2dMatrixSkin(string name, bool isActive) {
        this._a2MatSkinNames.Push(name == null ? "Skin" : name);
        this._a2MatSkinActive.Push(isActive);
    }

    public void HostAddAnim2dMatrixSkinOverride(string skinName, string slotName, string texPath, bool hasTint, float r, float g, float b, float a) {
        this._a2MatOvSkin.Push(skinName == null ? "" : skinName);
        this._a2MatOvSlot.Push(slotName == null ? "" : slotName);
        this._a2MatOvTex.Push(texPath == null ? "" : texPath);
        this._a2MatOvHasTint.Push(hasTint);
    }

    public void HostAddAnim2dMatrixEquip(string mountName, string assetPath, string sliceName, int order, bool visible) {
        this._a2MatEqMount.Push(mountName == null ? "" : mountName);
        this._a2MatEqAsset.Push(assetPath == null ? "" : assetPath);
        this._a2MatEqSlice.Push(sliceName == null ? "" : sliceName);
        this._a2MatEqOrder.Push(order);
        this._a2MatEqVis.Push(visible);
    }

    public void HostCommitAnim2dMatrix() {
    }

    internal Popup _a2V4ToolsPopup;
    internal StackPanel _a2V4ToolsPopupList;

    internal Button _animSmAddBs1dBtn;
    internal Button _animSmAddSubSmBtn;
    internal Button _animSmExitSubSmBtn;
    internal Button _animSmAddWinCondBtn;

    internal void EnsureAnim2dV4Popup() {
        if (this._a2V4ToolsPopup != null) {
            return;
        }
        this._a2V4ToolsPopup = new Popup();
        this._a2V4ToolsPopup.StaysOpen = false;
        this._a2V4ToolsPopup.Placement = "Bottom";
        var br = new Border();
        br.Padding = new Thickness(6.0f);
        br.CornerRadius = new CornerRadius(6.0f);
        br.BorderThickness = new Thickness(1.0f);
        br.MinWidth = 210.0f;
        this.BindThemeBackground(br, "Theme.BgPanel");
        this.BindThemeBorder(br, "Theme.Border");
        this._a2V4ToolsPopupList = new StackPanel();
        this._a2V4ToolsPopupList.Orientation = Orientation.Vertical;
        this._a2V4ToolsPopupList.Spacing = 3.0f;
        br.Child = this._a2V4ToolsPopupList;
        this._a2V4ToolsPopup.Child = br;
    }

    internal void AddAnim2dV4PopupItem(string label, string cmd, string payload) {
        if (this._a2V4ToolsPopupList == null) {
            return;
        }
        var self = this;
        var btn = new Button();
        btn.Height = 24.0f;
        btn.FontSize = 11.0f;
        btn.HorizontalContentAlignment = HorizontalAlignment.Left;
        btn.Padding = new Thickness(8.0f, 0.0f, 8.0f, 0.0f);
        btn.SetContent(label);
        this.StyleFlatButton(btn);
        string c = cmd;
        string p = payload;
        btn.Click += (object s, RoutedEventArgs e) => {
            if (self._a2V4ToolsPopup != null) {
                self._a2V4ToolsPopup.IsOpen = false;
            }
            self.DispatchCommand(c, p);
        };
        this._a2V4ToolsPopupList.AddChild(btn);
    }

    internal void OpenAnim2dV4CurvesMenu(UIElement target) {
        this.EnsureAnim2dV4Popup();
        this._a2V4ToolsPopupList.ClearChildren();
        string tStr = this.FloatToStr(this._animCurTime);

        this.AddAnim2dV4PopupItem(
            "Key Opacity = 1.0 (Bezier)",
            "anim2d_upsert_curve_key",
            this.EncodePayloadPair("extra.channel", "Opacity")
                + this.EncodePayloadPair("extra.time", tStr)
                + this.EncodePayloadPair("extra.value", "1.0")
                + this.EncodePayloadPair("extra.interp", "Bezier"));
        this.AddAnim2dV4PopupItem(
            "Key Opacity = 0.0 (Fade Out)",
            "anim2d_upsert_curve_key",
            this.EncodePayloadPair("extra.channel", "Opacity")
                + this.EncodePayloadPair("extra.time", tStr)
                + this.EncodePayloadPair("extra.value", "0.0")
                + this.EncodePayloadPair("extra.interp", "EaseOut"));
        this.AddAnim2dV4PopupItem(
            "Key Emissive = 2.0 (Hit Flash)",
            "anim2d_upsert_curve_key",
            this.EncodePayloadPair("extra.channel", "EmissiveIntensity")
                + this.EncodePayloadPair("extra.time", tStr)
                + this.EncodePayloadPair("extra.value", "2.0")
                + this.EncodePayloadPair("extra.interp", "Bezier"));
        this.AddAnim2dV4PopupItem(
            "Key Emissive = 1.0 (Normal)",
            "anim2d_upsert_curve_key",
            this.EncodePayloadPair("extra.channel", "EmissiveIntensity")
                + this.EncodePayloadPair("extra.time", tStr)
                + this.EncodePayloadPair("extra.value", "1.0")
                + this.EncodePayloadPair("extra.interp", "EaseOut"));
        this.AddAnim2dV4PopupItem(
            "Key ScaleX = 1.15 (Squash/Stretch)",
            "anim2d_upsert_curve_key",
            this.EncodePayloadPair("extra.channel", "ScaleX")
                + this.EncodePayloadPair("extra.time", tStr)
                + this.EncodePayloadPair("extra.value", "1.15")
                + this.EncodePayloadPair("extra.interp", "EaseOut"));
        this.AddAnim2dV4PopupItem(
            "Key TintR = 1.5 (Damage Tint Flash)",
            "anim2d_upsert_curve_key",
            this.EncodePayloadPair("extra.channel", "TintR")
                + this.EncodePayloadPair("extra.time", tStr)
                + this.EncodePayloadPair("extra.value", "1.5")
                + this.EncodePayloadPair("extra.interp", "EaseOut"));
        this.AddAnim2dV4PopupItem(
            "Key RootMotion X +0.6m (Lunge)",
            "anim2d_upsert_root_motion_key",
            this.EncodePayloadPair("extra.channel", "RootX")
                + this.EncodePayloadPair("extra.time", tStr)
                + this.EncodePayloadPair("extra.value", "0.6")
                + this.EncodePayloadPair("extra.interp", "EaseOut"));
        this.AddAnim2dV4PopupItem(
            "Key RootMotion X = 0.0m (Origin)",
            "anim2d_upsert_root_motion_key",
            this.EncodePayloadPair("extra.channel", "RootX")
                + this.EncodePayloadPair("extra.time", tStr)
                + this.EncodePayloadPair("extra.value", "0.0")
                + this.EncodePayloadPair("extra.interp", "Linear"));

        this._a2V4ToolsPopup.PlacementTarget = target;
        this._a2V4ToolsPopup.IsOpen = true;
    }

    internal void OpenAnim2dV4BulkMenu(UIElement target) {
        this.EnsureAnim2dV4Popup();
        this._a2V4ToolsPopupList.ClearChildren();

        this.AddAnim2dV4PopupItem(
            "Align Track Pivots -> Bottom-Center (0.5, 0.0)",
            "anim2d_bulk_align_pivot",
            this.EncodePayloadPair("extra.pivotX", "0.5") + this.EncodePayloadPair("extra.pivotY", "0.0"));
        this.AddAnim2dV4PopupItem(
            "Align Track Pivots -> Center (0.5, 0.5)",
            "anim2d_bulk_align_pivot",
            this.EncodePayloadPair("extra.pivotX", "0.5") + this.EncodePayloadPair("extra.pivotY", "0.5"));
        this.AddAnim2dV4PopupItem(
            "Nudge All Track Frames Up (+0.05m)",
            "anim2d_bulk_offset_frames",
            this.EncodePayloadPair("extra.deltaX", "0.0") + this.EncodePayloadPair("extra.deltaY", "0.05"));
        this.AddAnim2dV4PopupItem(
            "Nudge All Track Frames Down (-0.05m)",
            "anim2d_bulk_offset_frames",
            this.EncodePayloadPair("extra.deltaX", "0.0") + this.EncodePayloadPair("extra.deltaY", "-0.05"));
        this.AddAnim2dV4PopupItem(
            "Retime Active Clip 0.8x (Faster)",
            "anim2d_bulk_retime_clip",
            this.EncodePayloadPair("extra.timeScale", "0.8"));
        this.AddAnim2dV4PopupItem(
            "Retime Active Clip 1.25x (Slower)",
            "anim2d_bulk_retime_clip",
            this.EncodePayloadPair("extra.timeScale", "1.25"));
        if (this._a2MarkerPlayEnd > this._a2MarkerPlayStart + 0.01f) {
            this.AddAnim2dV4PopupItem(
                "Retime A/B Range 0.75x (Faster)",
                "anim2d_retime_range",
                this.EncodePayloadPair("extra.startSec", this.FloatToStr(this._a2MarkerPlayStart))
                    + this.EncodePayloadPair("extra.endSec", this.FloatToStr(this._a2MarkerPlayEnd))
                    + this.EncodePayloadPair("extra.timeScale", "0.75"));
            this.AddAnim2dV4PopupItem(
                "Retime A/B Range 1.25x (Slower)",
                "anim2d_retime_range",
                this.EncodePayloadPair("extra.startSec", this.FloatToStr(this._a2MarkerPlayStart))
                    + this.EncodePayloadPair("extra.endSec", this.FloatToStr(this._a2MarkerPlayEnd))
                    + this.EncodePayloadPair("extra.timeScale", "1.25"));
        }

        this._a2V4ToolsPopup.PlacementTarget = target;
        this._a2V4ToolsPopup.IsOpen = true;
    }

    internal void OpenAnim2dV4MatrixMenu(UIElement target) {
        this.EnsureAnim2dV4Popup();
        this._a2V4ToolsPopupList.ClearChildren();
        var self = this;

        var slotHdr = new TextBlock("SLOTS (" + EditorMath.IntToStr(this._a2MatSlotNames.Length) + ")");
        slotHdr.FontSize = 10.0f;
        slotHdr.FontWeight = "Bold";
        this.BindThemeForeground(slotHdr, "Theme.AccentHover");
        this._a2V4ToolsPopupList.AddChild(slotHdr);
        for (int si = 0; si < this._a2MatSlotNames.Length; si += 1) {
            string sn = this._a2MatSlotNames[si];
            string bm = (this._a2MatSlotBlend[si] == 1) ? "Add" : (this._a2MatSlotBlend[si] == 2 ? "Mul" : "Alpha");
            var row = new StackPanel();
            row.Orientation = Orientation.Horizontal;
            row.Spacing = 4.0f;
            var lbl = new TextBlock("• " + sn + " [" + bm + (this._a2MatSlotLit[si] ? " · Lit" : "") + "]");
            lbl.FontSize = 10.5f;
            lbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lbl, "Theme.TextPrimary");
            row.AddChild(lbl);
            if (si > 0) {
                string capSn = sn;
                var rmBtn = this.MakeTinyButton("✕", "Remove Slot " + sn, "Theme.BgInput", "Theme.Danger", "");
                rmBtn.Height = 18.0f;
                rmBtn.Click += (object s, RoutedEventArgs e) => {
                    if (self._a2V4ToolsPopup != null) { self._a2V4ToolsPopup.IsOpen = false; }
                    self.DispatchCommand("anim2d_remove_slot", self.EncodePayloadPair("extra.name", capSn));
                };
                row.AddChild(rmBtn);
            }
            this._a2V4ToolsPopupList.AddChild(row);
        }
        this.AddAnim2dV4PopupItem(
            "+ Add Material Slot (VFX Additive)",
            "anim2d_add_slot",
            this.EncodePayloadPair("extra.name", "Slot_" + EditorMath.IntToStr(this._a2MatSlotNames.Length + 1))
                + this.EncodePayloadPair("extra.blendMode", "1"));

        var skinHdr = new TextBlock("SKINS (" + EditorMath.IntToStr(this._a2MatSkinNames.Length) + ")");
        skinHdr.FontSize = 10.0f;
        skinHdr.FontWeight = "Bold";
        skinHdr.Margin = new Thickness(0.0f, 4.0f, 0.0f, 0.0f);
        this.BindThemeForeground(skinHdr, "Theme.Warning");
        this._a2V4ToolsPopupList.AddChild(skinHdr);
        string firstSlot = this._a2MatSlotNames.Length > 0 ? this._a2MatSlotNames[0] : "body";
        for (int ski = 0; ski < this._a2MatSkinNames.Length; ski += 1) {
            string skn = this._a2MatSkinNames[ski];
            bool act = this._a2MatSkinActive[ski];
            int ovCnt = 0;
            for (int oi = 0; oi < this._a2MatOvSkin.Length; oi += 1) {
                if (this._a2MatOvSkin[oi] == skn) { ovCnt += 1; }
            }
            var sRow = new StackPanel();
            sRow.Orientation = Orientation.Horizontal;
            sRow.Spacing = 4.0f;
            string capSkn = skn;
            var prevBtn = this.MakeTinyButton((act ? "★ " : "") + skn + " (" + EditorMath.IntToStr(ovCnt) + " ov)", "Preview Skin " + skn, act ? "Theme.AccentSubtle" : "Theme.BgInput", act ? "Theme.AccentHover" : "Theme.TextPrimary", "");
            prevBtn.Height = 20.0f;
            prevBtn.Click += (object s, RoutedEventArgs e) => {
                if (self._a2V4ToolsPopup != null) { self._a2V4ToolsPopup.IsOpen = false; }
                self.DispatchCommand("anim2d_set_preview_skin", self.EncodePayloadPair("textPayload", capSkn));
            };
            var delSkBtn = this.MakeTinyButton("✕", "Remove Skin " + skn, "Theme.BgInput", "Theme.Danger", "");
            delSkBtn.Height = 20.0f;
            delSkBtn.Click += (object s, RoutedEventArgs e) => {
                if (self._a2V4ToolsPopup != null) { self._a2V4ToolsPopup.IsOpen = false; }
                self.DispatchCommand("anim2d_remove_skin", self.EncodePayloadPair("extra.name", capSkn));
            };
            sRow.AddChild(prevBtn);
            sRow.AddChild(delSkBtn);
            this._a2V4ToolsPopupList.AddChild(sRow);
        }
        this.AddAnim2dV4PopupItem(
            "+ Add Skin Tint on [" + firstSlot + "]",
            "anim2d_upsert_skin_override",
            this.EncodePayloadPair("extra.skin", "Skin_" + EditorMath.IntToStr(this._a2MatSkinNames.Length + 1))
                + this.EncodePayloadPair("extra.slot", firstSlot)
                + this.EncodePayloadPair("extra.hasTint", "1")
                + this.EncodePayloadPair("extra.tintR", "1.0")
                + this.EncodePayloadPair("extra.tintG", "0.86")
                + this.EncodePayloadPair("extra.tintB", "0.45")
                + this.EncodePayloadPair("extra.tintA", "1.0"));

        var eqHdr = new TextBlock("EQUIPS (" + EditorMath.IntToStr(this._a2MatEqMount.Length) + ")");
        eqHdr.FontSize = 10.0f;
        eqHdr.FontWeight = "Bold";
        eqHdr.Margin = new Thickness(0.0f, 4.0f, 0.0f, 0.0f);
        this.BindThemeForeground(eqHdr, "Theme.Success");
        this._a2V4ToolsPopupList.AddChild(eqHdr);
        for (int ei = 0; ei < this._a2MatEqMount.Length; ei += 1) {
            string em = this._a2MatEqMount[ei];
            var eRow = new StackPanel();
            eRow.Orientation = Orientation.Horizontal;
            eRow.Spacing = 4.0f;
            var eLbl = new TextBlock("• @" + em + " -> " + (this._a2MatEqAsset[ei].Length > 0 ? this._a2MatEqAsset[ei] : "<empty>"));
            eLbl.FontSize = 10.5f;
            eLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(eLbl, "Theme.TextPrimary");
            string capEm = em;
            var rmEq = this.MakeTinyButton("✕", "Remove Equip " + em, "Theme.BgInput", "Theme.Danger", "");
            rmEq.Height = 18.0f;
            rmEq.Click += (object s, RoutedEventArgs e) => {
                if (self._a2V4ToolsPopup != null) { self._a2V4ToolsPopup.IsOpen = false; }
                self.DispatchCommand("anim2d_remove_equip", self.EncodePayloadPair("extra.mount", capEm));
            };
            eRow.AddChild(eLbl);
            eRow.AddChild(rmEq);
            this._a2V4ToolsPopupList.AddChild(eRow);
        }
        this.AddAnim2dV4PopupItem(
            "+ Add Equip Attachment",
            "anim2d_add_equip",
            this.EncodePayloadPair("extra.mount", "hand_r")
                + this.EncodePayloadPair("extra.sortingOrder", "2")
                + this.EncodePayloadPair("extra.visible", "1"));

        this._a2V4ToolsPopup.PlacementTarget = target;
        this._a2V4ToolsPopup.IsOpen = true;
    }

    internal void BuildAnim2dV4TimelineButtons(StackPanel rightControls) {
        if (rightControls == null) {
            return;
        }
        var self = this;

        this._btnA2V4Curves = new Button();
        this._btnA2V4Curves.Height = 22.0f;
        this._btnA2V4Curves.FontSize = 10.5f;
        this._btnA2V4Curves.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnA2V4Curves.CornerRadius = new CornerRadius(4.0f);
        this._btnA2V4Curves.Visibility = Visibility.Collapsed;
        this._btnA2V4Curves.SetContent("Curves");
        this._btnA2V4Curves.SetToolTip("Toggle Interactive Bezier F-Curve Graph Editor");
        this.StyleFlatButton(this._btnA2V4Curves);
        this._btnA2V4Curves.Click += (object s, RoutedEventArgs e) => {
            self._animCurveView = !self._animCurveView;
            self.StyleActionToggleButton(self._btnA2V4Curves, self._animCurveView);
            self.RefreshAnimTimelineChrome();
        };

        this._btnA2V4Bulk = new Button();
        this._btnA2V4Bulk.Height = 22.0f;
        this._btnA2V4Bulk.FontSize = 10.5f;
        this._btnA2V4Bulk.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnA2V4Bulk.CornerRadius = new CornerRadius(4.0f);
        this._btnA2V4Bulk.Visibility = Visibility.Collapsed;
        this._btnA2V4Bulk.SetContent("Bulk");
        this._btnA2V4Bulk.SetToolTip("Bulk Align Pivots, Nudge Frames & Retime Active Clip");
        this.StyleFlatButton(this._btnA2V4Bulk);
        this._btnA2V4Bulk.Click += (object s, RoutedEventArgs e) => {
            self.OpenAnim2dV4BulkMenu(self._btnA2V4Bulk);
        };

        this._btnA2V4Matrix = new Button();
        this._btnA2V4Matrix.Height = 22.0f;
        this._btnA2V4Matrix.FontSize = 10.5f;
        this._btnA2V4Matrix.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnA2V4Matrix.CornerRadius = new CornerRadius(4.0f);
        this._btnA2V4Matrix.Visibility = Visibility.Collapsed;
        this._btnA2V4Matrix.SetContent("Matrix");
        this._btnA2V4Matrix.SetToolTip("Slot x Skin Tint x Equip Matrix Quick Actions");
        this.StyleFlatButton(this._btnA2V4Matrix);
        this._btnA2V4Matrix.Click += (object s, RoutedEventArgs e) => {
            self.OpenAnim2dV4MatrixMenu(self._btnA2V4Matrix);
        };

        this._btnA2V4WorkArea = new Button();
        this._btnA2V4WorkArea.Height = 22.0f;
        this._btnA2V4WorkArea.FontSize = 10.5f;
        this._btnA2V4WorkArea.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnA2V4WorkArea.CornerRadius = new CornerRadius(4.0f);
        this._btnA2V4WorkArea.Visibility = Visibility.Collapsed;
        this._btnA2V4WorkArea.SetContent("A/B");
        this._btnA2V4WorkArea.SetToolTip("Toggle A/B Work-Area Loop Range around Active Clip");
        this.StyleFlatButton(this._btnA2V4WorkArea);
        this._btnA2V4WorkArea.Click += (object s, RoutedEventArgs e) => {
            self._a2V4WorkAreaEnabled = !self._a2V4WorkAreaEnabled;
            float dur = self._animDuration > 0.05f ? self._animDuration : 1.0f;
            float st = self._a2V4WorkAreaEnabled ? (dur * 0.15f) : 0.0f;
            float en = self._a2V4WorkAreaEnabled ? (dur * 0.85f) : dur;
            string enc = self.EncodePayloadPair("extra.enabled", self._a2V4WorkAreaEnabled ? "1" : "0")
                       + self.EncodePayloadPair("extra.startSec", self.FloatToStr(st))
                       + self.EncodePayloadPair("extra.endSec", self.FloatToStr(en));
            self.StyleActionToggleButton(self._btnA2V4WorkArea, self._a2V4WorkAreaEnabled);
            self.DispatchCommand("anim2d_set_work_area", enc);
        };

        this._btnA2V4AudioPlay = new Button();
        this._btnA2V4AudioPlay.Height = 22.0f;
        this._btnA2V4AudioPlay.FontSize = 10.5f;
        this._btnA2V4AudioPlay.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this._btnA2V4AudioPlay.CornerRadius = new CornerRadius(4.0f);
        this._btnA2V4AudioPlay.Visibility = Visibility.Collapsed;
        this._btnA2V4AudioPlay.SetContent("SFX");
        this._btnA2V4AudioPlay.SetToolTip("Preview Selected Audio Track Sound");
        this.StyleFlatButton(this._btnA2V4AudioPlay);
        this._btnA2V4AudioPlay.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_play_audio_preview", "");
        };

        rightControls.AddChild(this._btnA2V4Curves);
        rightControls.AddChild(this._btnA2V4Bulk);
        rightControls.AddChild(this._btnA2V4Matrix);
        rightControls.AddChild(this._btnA2V4WorkArea);
        rightControls.AddChild(this._btnA2V4AudioPlay);
    }

    internal void RefreshAnim2dV4TimelineButtons(bool isA2Motion) {
        Visibility vis = isA2Motion ? Visibility.Visible : Visibility.Collapsed;
        if (this._btnA2V4Curves != null) { this._btnA2V4Curves.Visibility = vis; }
        if (this._btnA2V4Bulk != null) { this._btnA2V4Bulk.Visibility = vis; }
        if (this._btnA2V4Matrix != null) { this._btnA2V4Matrix.Visibility = vis; }
        if (this._btnA2V4WorkArea != null) { this._btnA2V4WorkArea.Visibility = vis; }
        if (this._btnA2V4AudioPlay != null) { this._btnA2V4AudioPlay.Visibility = vis; }
    }

    internal void BuildAnim2dV4SmButtons(StackPanel hBtns) {
        if (hBtns == null) {
            return;
        }
        var self = this;

        this._animSmAddBs1dBtn = new Button();
        this._animSmAddBs1dBtn.Height = 22.0f;
        this._animSmAddBs1dBtn.FontSize = 10.5f;
        this._animSmAddBs1dBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmAddBs1dBtn.Visibility = Visibility.Collapsed;
        this._animSmAddBs1dBtn.SetContent("+BS1D");
        this._animSmAddBs1dBtn.SetToolTip("Add 1D BlendSpace State (e.g. Speed Walk/Run)");
        this.StyleFlatButton(this._animSmAddBs1dBtn);
        this._animSmAddBs1dBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_add_blendspace1d", self.EncodePayloadPair("textPayload", "Locomotion1D"));
        };

        this._animSmAddSubSmBtn = new Button();
        this._animSmAddSubSmBtn.Height = 22.0f;
        this._animSmAddSubSmBtn.FontSize = 10.5f;
        this._animSmAddSubSmBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmAddSubSmBtn.Visibility = Visibility.Collapsed;
        this._animSmAddSubSmBtn.SetContent("+SubSM");
        this._animSmAddSubSmBtn.SetToolTip("Add Nested Sub-State Machine Container");
        this.StyleFlatButton(this._animSmAddSubSmBtn);
        this._animSmAddSubSmBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_add_subsm", self.EncodePayloadPair("textPayload", "CombatSubSM"));
        };

        this._animSmExitSubSmBtn = new Button();
        this._animSmExitSubSmBtn.Height = 22.0f;
        this._animSmExitSubSmBtn.FontSize = 10.5f;
        this._animSmExitSubSmBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmExitSubSmBtn.Visibility = Visibility.Collapsed;
        this._animSmExitSubSmBtn.SetContent("↑Root");
        this._animSmExitSubSmBtn.SetToolTip("Return to Root State Machine Layer from Sub-StateMachine");
        this.StyleFlatButton(this._animSmExitSubSmBtn);
        this._animSmExitSubSmBtn.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("anim2d_exit_subsm", "");
        };

        this._animSmAddWinCondBtn = new Button();
        this._animSmAddWinCondBtn.Height = 22.0f;
        this._animSmAddWinCondBtn.FontSize = 10.5f;
        this._animSmAddWinCondBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        this._animSmAddWinCondBtn.Visibility = Visibility.Collapsed;
        this._animSmAddWinCondBtn.SetContent("+WinC");
        this._animSmAddWinCondBtn.SetToolTip("Add Combat Window Condition window(Cancel) to Selected Transition");
        this.StyleFlatButton(this._animSmAddWinCondBtn);
        this._animSmAddWinCondBtn.Click += (object s, RoutedEventArgs e) => {
            int trIdx = 0;
            if (self._smTransGlobalIdx != null && self._smTransGlobalIdx.Length > 0) {
                trIdx = self._smTransGlobalIdx[0];
            }
            string enc = self.EncodePayloadPair("extra.transitionIndex", EditorMath.IntToStr(trIdx))
                       + self.EncodePayloadPair("extra.windowKind", "Cancel")
                       + self.EncodePayloadPair("extra.tag", "");
            self.DispatchCommand("anim2d_add_window_cond", enc);
        };

        hBtns.AddChild(this._animSmAddBs1dBtn);
        hBtns.AddChild(this._animSmAddSubSmBtn);
        hBtns.AddChild(this._animSmExitSubSmBtn);
        hBtns.AddChild(this._animSmAddWinCondBtn);
    }

    internal void OpenAnim2dStageGuidesMenu(UIElement target) {
        if (target == null) { return; }
        this.EnsureAnim2dV4Popup();
        this._a2V4ToolsPopupList.ClearChildren();
        var self = this;

        var hdr1 = new TextBlock("Stage Rendering & Guides (v5)");
        hdr1.FontSize = 11.0f;
        hdr1.FontWeight = "SemiBold";
        hdr1.Margin = new Thickness(4.0f, 2.0f, 4.0f, 4.0f);
        this.BindThemeForeground(hdr1, "Theme.TextSecondary");
        this._a2V4ToolsPopupList.AddChild(hdr1);

        var btnGpu = new Button();
        btnGpu.Height = 24.0f;
        btnGpu.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnGpu.FontSize = 11.0f;
        btnGpu.SetContent((this._a2GuideGpuPreview ? "✓ " : "  ") + "GPU / Normal+Emissive Preview");
        this.StyleActionToggleButton(btnGpu, this._a2GuideGpuPreview);
        btnGpu.Click += (object s, RoutedEventArgs e) => {
            self._a2GuideGpuPreview = !self._a2GuideGpuPreview;
            self.DispatchCommand("anim2d_set_stage_guides", self.EncodePayloadPair("extra.gpuPreview", self._a2GuideGpuPreview ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnGpu);

        var btnLit = new Button();
        btnLit.Height = 24.0f;
        btnLit.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnLit.FontSize = 11.0f;
        btnLit.SetContent((this._a2GuideLit2d ? "✓ " : "  ") + "2D Normal-Map Lighting");
        this.StyleActionToggleButton(btnLit, this._a2GuideLit2d);
        btnLit.Click += (object s, RoutedEventArgs e) => {
            self._a2GuideLit2d = !self._a2GuideLit2d;
            self.DispatchCommand("anim2d_set_stage_guides", self.EncodePayloadPair("extra.previewLighting", self._a2GuideLit2d ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnLit);

        var btnChk = new Button();
        btnChk.Height = 24.0f;
        btnChk.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnChk.FontSize = 11.0f;
        btnChk.SetContent((this._a2GuideChecker ? "✓ " : "  ") + "Checkerboard Backdrop");
        this.StyleFlatButton(btnChk);
        btnChk.Click += (object s, RoutedEventArgs e) => {
            self._a2GuideChecker = !self._a2GuideChecker;
            self.DispatchCommand("anim2d_set_stage_guides", self.EncodePayloadPair("extra.checkerboard", self._a2GuideChecker ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnChk);

        var btnGrid = new Button();
        btnGrid.Height = 24.0f;
        btnGrid.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnGrid.FontSize = 11.0f;
        btnGrid.SetContent((this._a2GuideGrid ? "✓ " : "  ") + "World 1-Unit / PPU Grid");
        this.StyleFlatButton(btnGrid);
        btnGrid.Click += (object s, RoutedEventArgs e) => {
            self._a2GuideGrid = !self._a2GuideGrid;
            self.DispatchCommand("anim2d_set_stage_guides", self.EncodePayloadPair("extra.pixelGrid", self._a2GuideGrid ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnGrid);

        var btnGround = new Button();
        btnGround.Height = 24.0f;
        btnGround.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnGround.FontSize = 11.0f;
        btnGround.SetContent((this._a2GuideGround ? "✓ " : "  ") + "Ground Baseline (Y=0)");
        this.StyleFlatButton(btnGround);
        btnGround.Click += (object s, RoutedEventArgs e) => {
            self._a2GuideGround = !self._a2GuideGround;
            self.DispatchCommand("anim2d_set_stage_guides", self.EncodePayloadPair("extra.groundLine", self._a2GuideGround ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnGround);

        var btnPivot = new Button();
        btnPivot.Height = 24.0f;
        btnPivot.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnPivot.FontSize = 11.0f;
        btnPivot.SetContent((this._a2GuidePivot ? "✓ " : "  ") + "Origin Pivot Crosshair");
        this.StyleFlatButton(btnPivot);
        btnPivot.Click += (object s, RoutedEventArgs e) => {
            self._a2GuidePivot = !self._a2GuidePivot;
            self.DispatchCommand("anim2d_set_stage_guides", self.EncodePayloadPair("extra.pivotCrosshair", self._a2GuidePivot ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnPivot);

        var btnRm = new Button();
        btnRm.Height = 24.0f;
        btnRm.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnRm.FontSize = 11.0f;
        btnRm.SetContent((this._a2GuideRootTrail ? "✓ " : "  ") + "Root Motion Trajectory");
        this.StyleFlatButton(btnRm);
        btnRm.Click += (object s, RoutedEventArgs e) => {
            self._a2GuideRootTrail = !self._a2GuideRootTrail;
            self.DispatchCommand("anim2d_set_stage_guides", self.EncodePayloadPair("extra.rootMotionTrail", self._a2GuideRootTrail ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnRm);

        var hdr2 = new TextBlock("Onion Skin Config");
        hdr2.FontSize = 11.0f;
        hdr2.FontWeight = "SemiBold";
        hdr2.Margin = new Thickness(4.0f, 6.0f, 4.0f, 3.0f);
        this.BindThemeForeground(hdr2, "Theme.TextSecondary");
        this._a2V4ToolsPopupList.AddChild(hdr2);

        var prevRow = new StackPanel();
        prevRow.Orientation = Orientation.Horizontal;
        prevRow.Spacing = 4.0f;
        var prevLbl = new TextBlock("Prev: " + EditorMath.IntToStr(this._a2OnionPrevFrames));
        prevLbl.FontSize = 10.5f;
        prevLbl.Width = 76.0f;
        prevLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(prevLbl, "Theme.TextPrimary");
        var btnPrevDec = new Button();
        btnPrevDec.Width = 24.0f; btnPrevDec.Height = 22.0f; btnPrevDec.SetContent("-");
        this.StyleFlatButton(btnPrevDec);
        btnPrevDec.Click += (object s, RoutedEventArgs e) => {
            if (self._a2OnionPrevFrames > 0) { self._a2OnionPrevFrames = self._a2OnionPrevFrames - 1; }
            self.DispatchCommand("anim2d_set_onion_skin_config", self.EncodePayloadPair("extra.prevFrames", EditorMath.IntToStr(self._a2OnionPrevFrames)));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        var btnPrevInc = new Button();
        btnPrevInc.Width = 24.0f; btnPrevInc.Height = 22.0f; btnPrevInc.SetContent("+");
        this.StyleFlatButton(btnPrevInc);
        btnPrevInc.Click += (object s, RoutedEventArgs e) => {
            if (self._a2OnionPrevFrames < 5) { self._a2OnionPrevFrames = self._a2OnionPrevFrames + 1; }
            self.DispatchCommand("anim2d_set_onion_skin_config", self.EncodePayloadPair("extra.prevFrames", EditorMath.IntToStr(self._a2OnionPrevFrames)));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        prevRow.AddChild(prevLbl); prevRow.AddChild(btnPrevDec); prevRow.AddChild(btnPrevInc);
        this._a2V4ToolsPopupList.AddChild(prevRow);

        var nextRow = new StackPanel();
        nextRow.Orientation = Orientation.Horizontal;
        nextRow.Spacing = 4.0f;
        var nextLbl = new TextBlock("Next: " + EditorMath.IntToStr(this._a2OnionNextFrames));
        nextLbl.FontSize = 10.5f;
        nextLbl.Width = 76.0f;
        nextLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(nextLbl, "Theme.TextPrimary");
        var btnNextDec = new Button();
        btnNextDec.Width = 24.0f; btnNextDec.Height = 22.0f; btnNextDec.SetContent("-");
        this.StyleFlatButton(btnNextDec);
        btnNextDec.Click += (object s, RoutedEventArgs e) => {
            if (self._a2OnionNextFrames > 0) { self._a2OnionNextFrames = self._a2OnionNextFrames - 1; }
            self.DispatchCommand("anim2d_set_onion_skin_config", self.EncodePayloadPair("extra.nextFrames", EditorMath.IntToStr(self._a2OnionNextFrames)));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        var btnNextInc = new Button();
        btnNextInc.Width = 24.0f; btnNextInc.Height = 22.0f; btnNextInc.SetContent("+");
        this.StyleFlatButton(btnNextInc);
        btnNextInc.Click += (object s, RoutedEventArgs e) => {
            if (self._a2OnionNextFrames < 5) { self._a2OnionNextFrames = self._a2OnionNextFrames + 1; }
            self.DispatchCommand("anim2d_set_onion_skin_config", self.EncodePayloadPair("extra.nextFrames", EditorMath.IntToStr(self._a2OnionNextFrames)));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        nextRow.AddChild(nextLbl); nextRow.AddChild(btnNextDec); nextRow.AddChild(btnNextInc);
        this._a2V4ToolsPopupList.AddChild(nextRow);

        var btnFront = new Button();
        btnFront.Height = 24.0f;
        btnFront.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnFront.FontSize = 11.0f;
        btnFront.SetContent((this._a2OnionInFront ? "✓ " : "  ") + "Onion Ghosts In Front");
        this.StyleFlatButton(btnFront);
        btnFront.Click += (object s, RoutedEventArgs e) => {
            self._a2OnionInFront = !self._a2OnionInFront;
            self.DispatchCommand("anim2d_set_onion_skin_config", self.EncodePayloadPair("extra.drawInFront", self._a2OnionInFront ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnFront);

        var btnWrap = new Button();
        btnWrap.Height = 24.0f;
        btnWrap.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnWrap.FontSize = 11.0f;
        btnWrap.SetContent((this._a2OnionWrapLoop ? "✓ " : "  ") + "Onion Wrap Loop");
        this.StyleFlatButton(btnWrap);
        btnWrap.Click += (object s, RoutedEventArgs e) => {
            self._a2OnionWrapLoop = !self._a2OnionWrapLoop;
            self.DispatchCommand("anim2d_set_onion_skin_config", self.EncodePayloadPair("extra.wrapLoop", self._a2OnionWrapLoop ? "1" : "0"));
            self.OpenAnim2dStageGuidesMenu(target);
        };
        this._a2V4ToolsPopupList.AddChild(btnWrap);

        this._a2V4ToolsPopup.PlacementTarget = target;
        this._a2V4ToolsPopup.IsOpen = true;
    }

    internal void RefreshAnim2dV4SmButtons(bool isA2Motion) {
        Visibility vis = isA2Motion ? Visibility.Visible : Visibility.Collapsed;
        if (this._animSmAddBs1dBtn != null) { this._animSmAddBs1dBtn.Visibility = vis; }
        if (this._animSmAddSubSmBtn != null) { this._animSmAddSubSmBtn.Visibility = vis; }
        if (this._animSmExitSubSmBtn != null) { this._animSmExitSubSmBtn.Visibility = vis; }
        if (this._animSmAddWinCondBtn != null) { this._animSmAddWinCondBtn.Visibility = vis; }
    }
}
