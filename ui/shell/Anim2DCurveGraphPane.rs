// =============================================================================
// AeroStudio Shell — Anim2D v5 Interactive Bezier F-Curve Graph Editor
// Modular partial class auto-discovered by SessionLifecycle.cpp
// Single-source-of-truth Graph view paired with Anim2D Dope Sheet
// =============================================================================

module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    internal Grid _a2CurveGraphRoot;
    internal StackPanel _a2CurveChanList;
    internal TextBlock _a2CurveHeaderLbl;
    internal TextBlock _a2CurveReadoutLbl;
    internal CustomDrawElement _a2CurveCanvas;

    internal int _a2CurveTrackIdx = 0;
    internal string _a2CurveTrackName = "Body";
    internal string _a2CurveActiveChannel = "Opacity";
    internal int _a2CurveSelectedKeyIdx = -1;

    // Flat curve key arrays pushed from C++ HostAddAnim2dCurveKey
    internal string[] _a2CkChannel = new string[0];
    internal int[] _a2CkKeyIdx = new int[0];
    internal float[] _a2CkTime = new float[0];
    internal float[] _a2CkVal = new float[0];
    internal int[] _a2CkInterp = new int[0];
    internal float[] _a2CkOutTx = new float[0];
    internal float[] _a2CkOutTy = new float[0];
    internal float[] _a2CkInTx = new float[0];
    internal float[] _a2CkInTy = new float[0];

    // Interactive drag state: 0=none, 1=move key, 2=out tangent, 3=in tangent
    internal int _a2CkDragMode = 0;
    internal int _a2CkDragFlatIdx = -1;
    internal int _a2CkDragKeyIdx = -1;
    internal float _a2CkDragTime = 0.0f;
    internal float _a2CkDragVal = 0.0f;
    internal float _a2CkDragOutTx = 0.33f;
    internal float _a2CkDragOutTy = 0.33f;
    internal float _a2CkDragInTx = 0.67f;
    internal float _a2CkDragInTy = 0.67f;

    internal bool _amobCurveDragMoved = false;
    internal float _amobGroupStartX = 0.0f;
    internal float _amobGroupDelta = 0.0f;
    internal string _amobGroupRefs = "";
    internal int _amobGroupClip = -1;

    internal bool IsAmobCurveKeySelected(string ch, int key) {
        for (int i = 0; i < this._aKeyTrIdx.Length; i += 1) {
            int tr = this._aKeyTrIdx[i];
            if (this._aKeySel[i] && this._aKeyLocalIdx[i] == key && this.AmobCurveChannelId(tr) == ch) { return true; }
        }
        return false;
    }

    internal float ValueCurveTimeStart() {
        return this.IsAmobCurveSource() && this._animViewInitialized ? this._animViewStart : 0.0f;
    }

    internal float ValueCurveTimeSpan(float clipDuration) {
        return this.IsAmobCurveSource() && this._animViewInitialized
            ? Math.Maxf(0.008f, this._animViewEnd - this._animViewStart) : clipDuration;
    }

    internal float ValueCurveX(float time, float left, float width, float clipDuration) {
        return left + ((time - this.ValueCurveTimeStart()) / this.ValueCurveTimeSpan(clipDuration)) * width;
    }

    internal float ValueCurveTimeAt(float x, float left, float width, float clipDuration) {
        return Math.Clampf(this.ValueCurveTimeStart() + ((x - left) / width) * this.ValueCurveTimeSpan(clipDuration), 0.0f, clipDuration);
    }

    internal bool BeginAmobCurveGroup(MouseButtonEventArgs e, float lx, float ly, float padL, float padT,
        float plotW, float plotH, float dur, float yMin, float ySpan) {
        int hit = -1;
        float nearest = 64.0f;
        for (int i = 0; i < this._a2CkChannel.Length; i += 1) {
            float x = this.ValueCurveX(this._a2CkTime[i], padL, plotW, dur);
            if (x < padL || x > padL + plotW || lx < padL || lx > padL + plotW) { continue; }
            float dx = lx - x;
            float dy = ly - (padT + (1.0f - (this._a2CkVal[i] - yMin) / ySpan) * plotH);
            float distance = dx * dx + dy * dy;
            if (distance < nearest) { nearest = distance; hit = i; }
        }
        if (hit < 0) { return false; }
        string channel = this._a2CkChannel[hit];
        int key = this._a2CkKeyIdx[hit];
        bool toggle = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool hitSelected = this.IsAmobCurveKeySelected(channel, key);
        string spec = "";
        int count = 0;
        for (int i = 0; i < this._aKeyTrIdx.Length; i += 1) {
            int tr = this._aKeyTrIdx[i];
            if (tr < 0 || tr >= this._amobCurveTrackEnabled.Length || !this._amobCurveTrackEnabled[tr]) { continue; }
            bool current = this._aKeyLocalIdx[i] == key && this.AmobCurveChannelId(tr) == channel;
            bool include = toggle ? (current ? !this._aKeySel[i] : this._aKeySel[i]) :
                (hitSelected ? this._aKeySel[i] : current);
            if (!include) { continue; }
            if (count > 0) { spec = spec + ","; }
            spec = spec + EditorMath.IntToStr(tr) + ":" + EditorMath.IntToStr(this._aKeyLocalIdx[i]);
            count += 1;
        }
        if (toggle || (channel != this._a2CurveActiveChannel && (!hitSelected || count < 2))) {
            string payload = this.EncodePayloadPair("extra.keys", spec);
            if (count == 0) { payload = payload + this.EncodePayloadPair("extra.clear", "1"); }
            this.DispatchCommand("seq_select_keys", payload);
            e.Handled = true;
            return true;
        }
        if (!hitSelected || count < 2) { return false; }
        this._amobGroupRefs = spec;
        this._amobGroupClip = this._amobCurveClip;
        this._amobGroupStartX = lx;
        this._amobGroupDelta = 0.0f;
        this._a2CkDragMode = 4;
        this._a2CurveCanvas.CaptureMouse();
        if (this._a2CurveReadoutLbl != null) { this._a2CurveReadoutLbl.Text = "Move selected keys in time"; }
        e.Handled = true;
        return true;
    }



    internal bool IsAmobCurveSource() {
        return this._animTimelineMode == "motion" && !this._motionAnim2dActive &&
               this._motionStageMode == "animate" && this._amobCurveClip >= 0;
    }

    public float HostAnimTimelineFrameStepSeconds(bool shift) {
        float fps = (this._animTimelineMode == "motion" && this._animClipFps > 0.5f) ? this._animClipFps : 60.0f;
        return (shift ? 3.0f : 1.0f) / fps;
    }

    internal int ActiveAmobCurveTrack() {
        return this.IsAmobCurveSource() ? this._a2CurveTrackIdx : -1;
    }

    internal void SyncAmobValueCurves() {
        if (this._a2CkDragMode != 0) { return; }
        int first = -1;
        int active = -1;
        for (int i = 0; i < this._amobCurveTrackEnabled.Length; i += 1) {
            if (!this._amobCurveTrackEnabled[i]) { continue; }
            if (first < 0) { first = i; }
            if (this._aTrActive[i]) { active = i; }
        }
        if (active < 0) { active = first; }
        this.HostClearAnim2dCurves(active, active >= 0 ? this._aTrLabels[active] : "No numeric tracks");
        this._a2CurveTrackIdx = active;
        this._a2CurveActiveChannel = active >= 0 ? this.AmobCurveChannelId(active) : "";
        this._a2CurveSelectedKeyIdx = -1;
        if (active >= 0) {
            for (int i = 0; i < this._aKeyTrIdx.Length; i += 1) {
                int track = this._aKeyTrIdx[i];
                if (track < 0 || track >= this._amobCurveTrackEnabled.Length || !this._amobCurveTrackEnabled[track]) { continue; }
                int interp = this._aKeyInterp[i];
                bool bezier = (interp == 2);
                this.HostAddAnim2dCurveKey(this.AmobCurveChannelId(track), this._aKeyLocalIdx[i],
                    this._aKeyTimes[i], this._aKeyVals[i],
                    bezier ? 5 : (interp <= 1 ? interp : 6),
                    bezier ? this._aKeyP0[i] : 0.33f, bezier ? this._aKeyP1[i] : 0.33f,
                    bezier ? this._aKeyP2[i] : 0.67f, bezier ? this._aKeyP3[i] : 0.67f);
                if (track == active && this._aKeySel[i]) { this._a2CurveSelectedKeyIdx = this._aKeyLocalIdx[i]; }
            }
        }
        this.HostCommitAnim2dCurves();
        if (this._a2CurveReadoutLbl != null) {
            this._a2CurveReadoutLbl.Text = active < 0
                ? "Create a numeric track in the timeline first"
                : "Shift+click to add | Ctrl+click to select | Drag a group to retime";
        }
    }

    internal void DispatchCurveEdit(string payload, bool remove) {
        if (!this.IsAmobCurveSource()) {
            this.DispatchCommand(remove ? "anim2d_remove_curve_key" : "anim2d_upsert_curve_key", payload);
            return;
        }
        int track = this.ActiveAmobCurveTrack();
        if (track < 0 || this._animPlaying) { return; }
        string enc = payload + this.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(this._amobCurveClip))
                   + this.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(track));
        if (remove) { enc = enc + this.EncodePayloadPair("extra.remove", "1"); }
        this.DispatchCommand("motion_edit_value_curve", enc);
    }

    internal float SampleDisplayedCurveAt(float time, float fallback) {
        int previous = -1;
        for (int i = 0; i < this._a2CkTime.Length; i += 1) {
            if (this._a2CkChannel[i] != this._a2CurveActiveChannel) { continue; }
            if (this._a2CkTime[i] > time) {
                if (previous < 0) { return this._a2CkVal[i]; }
                float u = (time - this._a2CkTime[previous]) / Math.Maxf(0.0001f, this._a2CkTime[i] - this._a2CkTime[previous]);
                float f = this.EvalAnim2dCurveSegment(this._a2CkInterp[previous], u, this._a2CkOutTx[previous],
                    this._a2CkOutTy[previous], this._a2CkInTx[previous], this._a2CkInTy[previous]);
                return this._a2CkVal[previous] + f * (this._a2CkVal[i] - this._a2CkVal[previous]);
            }
            previous = i;
        }
        return previous >= 0 ? this._a2CkVal[previous] : fallback;
    }

    public void HostClearAnim2dCurves(int vtIdx, string trackName) {
        this._a2CurveTrackIdx = vtIdx >= 0 ? vtIdx : 0;
        this._a2CurveTrackName = (trackName != null && trackName.Length > 0) ? trackName : "Body";
        this._a2CkChannel = new string[0];
        this._a2CkKeyIdx = new int[0];
        this._a2CkTime = new float[0];
        this._a2CkVal = new float[0];
        this._a2CkInterp = new int[0];
        this._a2CkOutTx = new float[0];
        this._a2CkOutTy = new float[0];
        this._a2CkInTx = new float[0];
        this._a2CkInTy = new float[0];
    }

    public void HostAddAnim2dCurveKey(
        string channel,
        int keyIdx,
        float timeSec,
        float value,
        int interp,
        float outTx,
        float outTy,
        float inTx,
        float inTy) {
        this._a2CkChannel.Push(channel == null ? "Opacity" : channel);
        this._a2CkKeyIdx.Push(keyIdx);
        this._a2CkTime.Push(timeSec);
        this._a2CkVal.Push(value);
        this._a2CkInterp.Push(interp);
        this._a2CkOutTx.Push(outTx);
        this._a2CkOutTy.Push(outTy);
        this._a2CkInTx.Push(inTx);
        this._a2CkInTy.Push(inTy);
    }

    public void HostCommitAnim2dCurves() {
        // Auto-pick a channel that has keys if current active channel has none
        if (!this.IsAmobCurveSource() && this.CountAnim2dCurveKeys(this._a2CurveActiveChannel) == 0 && this._a2CkChannel.Length > 0) {
            this._a2CurveActiveChannel = this._a2CkChannel[0];
        }
        this.RebuildAnim2dCurveChannelList();
        if (this._a2CurveCanvas != null) {
            this._a2CurveCanvas.InvalidateDraw();
        }
    }

    public int HostVisibleNumericCurveCount() {
        string[] visible = new string[0];
        for (int i = 0; i < this._a2CkChannel.Length; i += 1) {
            string ch = this._a2CkChannel[i];
            bool found = false;
            for (int j = 0; j < visible.Length; j += 1) {
                if (visible[j] == ch) { found = true; break; }
            }
            if (!found) { visible.Push(ch); }
        }
        return visible.Length;
    }

    internal int CountAnim2dCurveKeys(string ch) {
        int n = 0;
        for (int i = 0; i < this._a2CkChannel.Length; i += 1) {
            if (this._a2CkChannel[i] == ch) { n += 1; }
        }
        return n;
    }

    internal string Anim2dInterpName(int interp) {
        if (interp == 1) { return "Step"; }
        if (interp == 2) { return "EaseIn"; }
        if (interp == 3) { return "EaseOut"; }
        if (interp == 4) { return "EaseInOut"; }
        if (interp == 5) { return "Bezier"; }
        if (interp == 6) { return "Runtime easing (simplified graph)"; }
        return "Linear";
    }

    // Identity is track position rather than label: separate objects can both expose X or Scale.
    internal string AmobCurveChannelId(int track) {
        return "#" + EditorMath.IntToStr(track);
    }

    internal string AmobCurveColorToken(int track) {
        int slot = track % 6;
        if (slot == 0) { return "Theme.Info"; }
        if (slot == 1) { return "Theme.Success"; }
        if (slot == 2) { return "Theme.Warning"; }
        if (slot == 3) { return "Theme.Purple"; }
        if (slot == 4) { return "Theme.Danger"; }
        return "Theme.AccentHover";
    }

    internal uint CurvePlotColor(string ch) {
        if (this.IsAmobCurveSource()) {
            for (int i = 0; i < this._amobCurveTrackEnabled.Length; i += 1) {
                if (this.AmobCurveChannelId(i) == ch) { return this.ThemeRgba(this.AmobCurveColorToken(i), 255u); }
            }
        }
        return this.Anim2dCurveChannelColor(ch);
    }

    internal uint Anim2dCurveChannelColor(string ch) {
        if (ch == "PosX" || ch == "RootX" || ch == "TintR") { return this.ThemeRgba("Theme.Danger", 255u); }
        if (ch == "PosY" || ch == "RootY" || ch == "TintG") { return this.ThemeRgba("Theme.Success", 255u); }
        if (ch == "RotationDeg" || ch == "TintB") { return this.ThemeRgba("Theme.AccentHover", 255u); }
        if (ch == "EmissiveIntensity") { return this.ThemeRgba("Theme.Warning", 255u); }
        if (ch == "ScaleX" || ch == "ScaleY") { return this.ThemeRgba("Theme.Purple", 255u); }
        return this.ThemeRgba("Theme.Info", 255u);
    }

    internal void ComputeAnim2dCurveYBounds(string ch, float[] outMinMax) {
        float yMin = 0.0f;
        float yMax = 1.15f;
        if (this.IsAmobCurveSource() && this._a2CkVal.Length > 0) {
            yMin = this._a2CkVal[0];
            yMax = yMin;
            for (int i = 1; i < this._a2CkVal.Length; i += 1) {
                yMin = Math.Minf(yMin, this._a2CkVal[i]);
                yMax = Math.Maxf(yMax, this._a2CkVal[i]);
            }
            float pad = Math.Maxf(0.15f, (yMax - yMin) * 0.18f);
            outMinMax[0] = yMin - pad;
            outMinMax[1] = yMax + pad;
            return;
        }
        if (ch == "EmissiveIntensity") { yMin = 0.0f; yMax = 3.2f; }
        else if (ch == "ScaleX" || ch == "ScaleY") { yMin = 0.0f; yMax = 2.2f; }
        else if (ch == "RotationDeg") { yMin = -90.0f; yMax = 90.0f; }
        else if (ch == "PosX" || ch == "PosY" || ch == "RootX" || ch == "RootY") { yMin = -1.0f; yMax = 1.5f; }

        for (int i = 0; i < this._a2CkChannel.Length; i += 1) {
            // Include reference-channel values too so all visible curves share this scale.
            float v = this._a2CkVal[i];
            if (v < yMin) { yMin = v - 0.2f; }
            if (v > yMax) { yMax = v + 0.2f; }
        }
        if (yMax - yMin < 0.2f) { yMax = yMin + 1.0f; }
        outMinMax[0] = yMin;
        outMinMax[1] = yMax;
    }

    internal float EvalAnim2dCurveSegment(int interp, float rawT, float p1x, float p1y, float p2x, float p2y) {
        float t = Math.Clampf(rawT, 0.0f, 1.0f);
        if (interp == 1) { return 0.0f; }
        if (interp == 2) { return t * t; }
        if (interp == 3) { float u = 1.0f - t; return 1.0f - u * u; }
        if (interp == 4) { return t * t * (3.0f - 2.0f * t); }
        if (interp == 5) {
            float x1 = Math.Clampf(p1x, 0.0f, 1.0f);
            float x2 = Math.Clampf(p2x, 0.0f, 1.0f);
            float s = t;
            for (int it = 0; it < 6; it += 1) {
                float u = 1.0f - s;
                float bx = 3.0f * u * u * s * x1 + 3.0f * u * s * s * x2 + s * s * s;
                float dx = 3.0f * u * u * x1 + 6.0f * u * s * (x2 - x1) + 3.0f * s * s * (1.0f - x2);
                if (Math.Absf(dx) < 0.0001f) { break; }
                s = Math.Clampf(s - (bx - t) / dx, 0.0f, 1.0f);
            }
            float u2 = 1.0f - s;
            return 3.0f * u2 * u2 * s * p1y + 3.0f * u2 * s * s * p2y + s * s * s;
        }
        return t;
    }

    internal Grid BuildAnim2dCurveGraphPanel() {
        var self = this;
        var root = new Grid();
        root.Name = "MotionValueCurveGraph";
        root.SetColumnDefinitions("156,1,*");
        root.SetRowDefinitions("28,*");
        root.SizeChanged += (object s, SizeChangedEventArgs e) => {
            if (e == null || !e.WidthChanged) { return; }
            float w = root.ActualWidth;
            if (w < 10.0f) { return; }
            int rail = EditorMath.RoundToInt(Math.Clampf(w * 0.28f, 72.0f, 156.0f));
            root.SetColumnDefinitions(EditorMath.IntToStr(rail) + ",1,*");
        };
        this.BindThemeBackground(root, "Theme.BgBase");

        // Top toolbar spanning right graph column
        var topBar = new Border();
        topBar.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        topBar.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        this.BindThemeBackground(topBar, "Theme.BgPanel");
        this.BindThemeBorder(topBar, "Theme.Border");
        UIElement.SetGridRow(topBar, 0);
        UIElement.SetGridColumn(topBar, 0);
        UIElement.SetGridColumnSpan(topBar, 3);

        var tbRow = new StackPanel();
        tbRow.Orientation = Orientation.Horizontal;
        tbRow.Spacing = 4.0f;
        tbRow.VerticalAlignment = VerticalAlignment.Center;

        this._a2CurveHeaderLbl = new TextBlock("F-Curve · Body");
        this._a2CurveHeaderLbl.FontSize = 11.0f;
        this._a2CurveHeaderLbl.FontWeight = "SemiBold";
        this._a2CurveHeaderLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._a2CurveHeaderLbl, "Theme.TextPrimary");
        tbRow.AddChild(this._a2CurveHeaderLbl);

        var addKeyBtn = this.MakeTinyButton("+ Key", "Insert F-Curve Key at Playhead", "Theme.Accent", "Theme.TextOnAccent", "");
        addKeyBtn.Height = 20.0f;
        addKeyBtn.Click += (object s, RoutedEventArgs e) => {
            float defVal = (self._a2CurveActiveChannel == "Opacity" || self._a2CurveActiveChannel == "ScaleX" || self._a2CurveActiveChannel == "ScaleY" || self._a2CurveActiveChannel == "EmissiveIntensity") ? 1.0f : 0.0f;
            bool amob = self.IsAmobCurveSource();
            float val = amob ? self.SampleDisplayedCurveAt(self._animCurTime, defVal) : defVal;
            string enc = self.EncodePayloadPair("extra.channel", self._a2CurveActiveChannel)
                       + self.EncodePayloadPair("extra.time", self.FloatToStr(self._animCurTime))
                       + self.EncodePayloadPair("extra.value", self.FloatToStr(val))
                       + self.EncodePayloadPair("extra.interp", amob ? "" : "Bezier");
            self.DispatchCurveEdit(enc, false);
        };
        tbRow.AddChild(addKeyBtn);

        var delKeyBtn = this.MakeTinyButton("Del Key", "Delete Selected F-Curve Key", "Theme.BgInput", "Theme.Danger", "");
        delKeyBtn.Height = 20.0f;
        delKeyBtn.Click += (object s, RoutedEventArgs e) => {
            if (self._a2CurveSelectedKeyIdx >= 0) {
                string enc = self.EncodePayloadPair("extra.channel", self._a2CurveActiveChannel)
                           + self.EncodePayloadPair("extra.keyIndex", EditorMath.IntToStr(self._a2CurveSelectedKeyIdx));
                self._a2CurveSelectedKeyIdx = -1;
                self.DispatchCurveEdit(enc, true);
            }
        };
        tbRow.AddChild(delKeyBtn);

        string[] interpNames = new string[6];
        interpNames[0] = "Linear";
        interpNames[1] = "Step";
        interpNames[2] = "EaseIn";
        interpNames[3] = "EaseOut";
        interpNames[4] = "EaseInOut";
        interpNames[5] = "Bezier";
        for (int ii = 0; ii < 6; ii += 1) {
            string capInterp = interpNames[ii];
            var iBtn = this.MakeTinyButton(capInterp, "Set Selected Key Interpolation", "Theme.BgInput", "Theme.TextSecondary", "");
            iBtn.Height = 20.0f;
            iBtn.Click += (object s, RoutedEventArgs e) => {
                self.ApplyAnim2dSelectedCurveInterp(capInterp);
            };
            tbRow.AddChild(iBtn);
        }

        this._a2CurveReadoutLbl = new TextBlock("Shift+Click plot to add · Drag diamond or Bezier handle");
        this._a2CurveReadoutLbl.FontSize = 10.0f;
        this._a2CurveReadoutLbl.VerticalAlignment = VerticalAlignment.Center;
        this._a2CurveReadoutLbl.Margin = new Thickness(8.0f, 0.0f, 0.0f, 0.0f);
        this.BindThemeForeground(this._a2CurveReadoutLbl, "Theme.TextMuted");
        tbRow.AddChild(this._a2CurveReadoutLbl);

        var tbScroll = new ScrollViewer();
        tbScroll.ClipToBounds = true;
        tbScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
        tbScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Disabled;
        tbScroll.Content = tbRow;
        topBar.Child = tbScroll;
        root.AddChild(topBar);

        // Left channel selector rail
        var leftScroll = new ScrollViewer();
        leftScroll.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        leftScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this.BindThemeBackground(leftScroll, "Theme.BgPanel");
        UIElement.SetGridRow(leftScroll, 1);
        UIElement.SetGridColumn(leftScroll, 0);

        this._a2CurveChanList = new StackPanel();
        this._a2CurveChanList.Orientation = Orientation.Vertical;
        this._a2CurveChanList.Spacing = 2.0f;
        this._a2CurveChanList.Margin = new Thickness(4.0f);
        leftScroll.Content = this._a2CurveChanList;
        root.AddChild(leftScroll);

        var vSep = new Border();
        this.BindThemeBackground(vSep, "Theme.Border");
        UIElement.SetGridRow(vSep, 1);
        UIElement.SetGridColumn(vSep, 1);
        root.AddChild(vSep);

        // Interactive Curve Graph Canvas
        this._a2CurveCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAnim2dCurveGraph(dc);
        });
        this._a2CurveCanvas.Focusable = true;
        this._a2CurveCanvas.MouseWheel += (object s, MouseWheelEventArgs e) => { self.OnAmobValueCurveWheel(e); };
        this._a2CurveCanvas.ClipToBounds = true;
        this._a2CurveCanvas.FlowDirection = "LeftToRight";
        this._a2CurveCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.OnAnim2dCurvePointerDown(e);
        };
        this._a2CurveCanvas.MouseMove += (object s, MouseEventArgs e) => {
            self.OnAnim2dCurvePointerMove(e);
        };
        this._a2CurveCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            self.OnAnim2dCurvePointerUp(e);
        };
        UIElement.SetGridRow(this._a2CurveCanvas, 1);
        UIElement.SetGridColumn(this._a2CurveCanvas, 2);
        root.AddChild(this._a2CurveCanvas);

        this._a2CurveGraphRoot = root;
        this.RebuildAnim2dCurveChannelList();
        return root;
    }

    internal void ApplyAnim2dSelectedCurveInterp(string interpName) {
        if (this._a2CurveSelectedKeyIdx < 0) { return; }
        for (int i = 0; i < this._a2CkChannel.Length; i += 1) {
            if (this._a2CkChannel[i] == this._a2CurveActiveChannel && this._a2CkKeyIdx[i] == this._a2CurveSelectedKeyIdx) {
                string enc = this.EncodePayloadPair("extra.channel", this._a2CurveActiveChannel)
                           + this.EncodePayloadPair("extra.keyIndex", EditorMath.IntToStr(this._a2CkKeyIdx[i]))
                           + this.EncodePayloadPair("extra.time", this.FloatToStr(this._a2CkTime[i]))
                           + this.EncodePayloadPair("extra.value", this.FloatToStr(this._a2CkVal[i]))
                           + this.EncodePayloadPair("extra.interp", interpName)
                           + this.EncodePayloadPair("extra.outTx", this.FloatToStr(this._a2CkOutTx[i]))
                           + this.EncodePayloadPair("extra.outTy", this.FloatToStr(this._a2CkOutTy[i]))
                           + this.EncodePayloadPair("extra.inTx", this.FloatToStr(this._a2CkInTx[i]))
                           + this.EncodePayloadPair("extra.inTy", this.FloatToStr(this._a2CkInTy[i]));
                this.DispatchCurveEdit(enc, false);
                return;
            }
        }
    }

    internal void RebuildAnim2dCurveChannelList() {
        if (this._a2CurveHeaderLbl != null) {
            this._a2CurveHeaderLbl.Text = "F-Curve · " + this._a2CurveTrackName + (this.IsAmobCurveSource() ? " (active)" : " [" + this._a2CurveActiveChannel + "]");
        }
        if (this._a2CurveChanList == null) { return; }
        var self = this;
        this.ClearPanelChildrenSafely(this._a2CurveChanList);

        if (this.IsAmobCurveSource()) {
            for (int i = 0; i < this._amobCurveTrackEnabled.Length; i += 1) {
                if (!this._amobCurveTrackEnabled[i]) { continue; }
                int capTrack = i;
                bool selected = (i == this._a2CurveTrackIdx);
                var trackBtn = this.MakeTinyButton(EditorMath.IntToStr(i + 1) + ". " + this._aTrLabels[i], "Edit this track. Ctrl+click any curve key to select across tracks.", selected ? "Theme.AccentSubtle" : "Theme.BgCard", this.AmobCurveColorToken(i), "");
                trackBtn.Height = 22.0f;
                trackBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
                trackBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
                trackBtn.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("motion_select_track", self.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(capTrack)));
                };
                this._a2CurveChanList.AddChild(trackBtn);
            }
            return;
        }

        string[] chans = new string[12];
        chans[0] = "Opacity";
        chans[1] = "EmissiveIntensity";
        chans[2] = "PosX";
        chans[3] = "PosY";
        chans[4] = "RotationDeg";
        chans[5] = "ScaleX";
        chans[6] = "ScaleY";
        chans[7] = "TintR";
        chans[8] = "TintG";
        chans[9] = "TintB";
        chans[10] = "RootX";
        chans[11] = "RootY";

        for (int ci = 0; ci < 12; ci += 1) {
            string ch = chans[ci];
            int cnt = this.CountAnim2dCurveKeys(ch);
            bool isSel = (ch == this._a2CurveActiveChannel);
            string lbl = cnt > 0 ? (ch + " (" + EditorMath.IntToStr(cnt) + ")") : ch;
            var btn = this.MakeTinyButton(lbl, "Edit F-Curve Channel " + ch, isSel ? "Theme.AccentSubtle" : "Theme.BgCard", isSel ? "Theme.TextPrimary" : (cnt > 0 ? "Theme.AccentHover" : "Theme.TextMuted"), "");
            btn.Height = 22.0f;
            btn.HorizontalAlignment = HorizontalAlignment.Stretch;
            btn.HorizontalContentAlignment = HorizontalAlignment.Left;
            string capCh = ch;
            btn.Click += (object s, RoutedEventArgs e) => {
                self._a2CurveActiveChannel = capCh;
                self._a2CurveSelectedKeyIdx = -1;
                self.RebuildAnim2dCurveChannelList();
                if (self._a2CurveCanvas != null) { self._a2CurveCanvas.InvalidateDraw(); }
            };
            this._a2CurveChanList.AddChild(btn);
        }
    }

    internal void DrawCurveSegments(DrawingContext dc, int[] idxs, uint curveCol, float thickness,
                                    float padL, float padT, float plotW, float plotH, float dur, float yMin, float ySpan) {
        // Draw cubic Bezier / eased spline segments
        if (idxs.Length >= 2) {
            for (int k = 0; k + 1 < idxs.Length; k += 1) {
                int i0 = idxs[k];
                int i1 = idxs[k + 1];
                float t0 = (this._a2CkDragMode == 1 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragTime : this._a2CkTime[i0];
                float v0 = (this._a2CkDragMode == 1 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragVal : this._a2CkVal[i0];
                float t1 = (this._a2CkDragMode == 1 && i1 == this._a2CkDragFlatIdx) ? this._a2CkDragTime : this._a2CkTime[i1];
                float v1 = (this._a2CkDragMode == 1 && i1 == this._a2CkDragFlatIdx) ? this._a2CkDragVal : this._a2CkVal[i1];
                float otx = (this._a2CkDragMode == 2 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragOutTx : this._a2CkOutTx[i0];
                float oty = (this._a2CkDragMode == 2 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragOutTy : this._a2CkOutTy[i0];
                float itx = (this._a2CkDragMode == 3 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragInTx : this._a2CkInTx[i0];
                float ity = (this._a2CkDragMode == 3 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragInTy : this._a2CkInTy[i0];
                int interp = (this._a2CkDragMode >= 2 && i0 == this._a2CkDragFlatIdx) ? 5 : this._a2CkInterp[i0];

                int steps = (interp == 1) ? 2 : 24;
                float prevX = this.ValueCurveX(t0, padL, plotW, dur);
                float prevY = padT + (1.0f - (v0 - yMin) / ySpan) * plotH;
                if (interp == 1) {
                    float endX = this.ValueCurveX(t1, padL, plotW, dur);
                    float endY = padT + (1.0f - (v1 - yMin) / ySpan) * plotH;
                    dc.DrawLine(prevX, prevY, endX, prevY, curveCol, thickness);
                    dc.DrawLine(endX, prevY, endX, endY, curveCol, thickness);
                } else {
                    for (int st = 1; st <= steps; st += 1) {
                        float f = (float)st / (float)steps;
                        float u = this.EvalAnim2dCurveSegment(interp, f, otx, oty, itx, ity);
                        float ct = t0 + (t1 - t0) * f;
                        float cv = v0 + (v1 - v0) * u;
                        float cx = this.ValueCurveX(ct, padL, plotW, dur);
                        float cy = padT + (1.0f - (cv - yMin) / ySpan) * plotH;
                        dc.DrawLine(prevX, prevY, cx, cy, curveCol, thickness);
                        prevX = cx;
                        prevY = cy;
                    }
                }
            }
        }

    }

    internal void RenderAnim2dCurveGraph(DrawingContext dc) {
        if (this._a2CurveCanvas == null) { return; }
        float w = this._a2CurveCanvas.ActualWidth;
        float h = this._a2CurveCanvas.ActualHeight;
        if (w < 40.0f || h < 40.0f) { return; }

        uint bgCol = this.ThemeRgba("Theme.BgDeep", 255u);
        uint gridCol = this.ThemeRgba("Theme.Border", 180u);
        uint subGridCol = this.ThemeRgba("Theme.BorderSubtle", 110u);
        uint txtMut = this.ThemeRgba("Theme.TextMuted", 255u);
        uint accCol = this.ThemeRgba("Theme.Accent", 255u);
        uint phCol = this.ThemeRgba("Theme.Danger", 255u);
        uint warnCol = this.ThemeRgba("Theme.Warning", 255u);
        uint infoCol = this.ThemeRgba("Theme.Info", 255u);
        uint whiteCol = this.ThemeRgba("Theme.TextPrimary", 255u);
        uint curveCol = this.CurvePlotColor(this._a2CurveActiveChannel);

        dc.FillRect(0.0f, 0.0f, w, h, bgCol);

        float padL = 44.0f;
        float padR = 16.0f;
        float padT = 14.0f;
        float padB = 22.0f;
        float plotW = Math.Maxf(20.0f, w - padL - padR);
        float plotH = Math.Maxf(20.0f, h - padT - padB);
        float dur = this._animDuration > 0.05f ? this._animDuration : 1.0f;

        float[] yBounds = new float[2];
        this.ComputeAnim2dCurveYBounds(this._a2CurveActiveChannel, yBounds);
        float yMin = yBounds[0];
        float yMax = yBounds[1];
        float ySpan = Math.Maxf(0.001f, yMax - yMin);

        // Horizontal value grid
        for (int gy = 0; gy <= 4; gy += 1) {
            float frac = (float)gy / 4.0f;
            float py = padT + (1.0f - frac) * plotH;
            float val = yMin + frac * ySpan;
            dc.DrawLine(padL, py, padL + plotW, py, gy == 0 ? gridCol : subGridCol, 1.0f);
            dc.DrawText(this.FormatFixed2(val), 2.0f, py - 7.0f, padL - 6.0f, 14.0f, "", 9.5f, txtMut, HorizontalAlignment.Right, VerticalAlignment.Center);
        }
        // Use the same unit as Keyframes, and spend at least 48 DIP per label.
        int divisions = EditorMath.Clampi((int)EditorMath.Floorf(plotW / 48.0f), 1, 8);
        float fps = this._animClipFps > 0.5f ? this._animClipFps : 60.0f;
        for (int gx = 0; gx <= divisions; gx += 1) {
            float frac = (float)gx / (float)divisions;
            float px = padL + frac * plotW;
            float tTick = this.ValueCurveTimeStart() + frac * this.ValueCurveTimeSpan(dur);
            dc.DrawLine(px, padT, px, padT + plotH, subGridCol, 1.0f);
            if (plotW < 40.0f && gx == divisions) { continue; }
            string tLabel = this._animShowFrames
                ? (EditorMath.IntToStr(EditorMath.RoundToInt(tTick * fps)) + "f") : (this.FormatFixed2(tTick) + "s");
            dc.DrawText(tLabel, px - 18.0f, padT + plotH + 3.0f, 36.0f, 15.0f, "", 9.5f, txtMut, HorizontalAlignment.Center, VerticalAlignment.Center);
        }
        dc.DrawLine(padL, padT, padL, padT + plotH, gridCol, 1.0f);
        dc.DrawLine(padL, padT + plotH, padL + plotW, padT + plotH, gridCol, 1.0f);

        dc.PushClip(padL, padT, plotW, plotH);
        // Gather active channel keys in sorted order
        int[] idxs = new int[0];
        for (int i = 0; i < this._a2CkChannel.Length; i += 1) {
            if (this._a2CkChannel[i] == this._a2CurveActiveChannel) {
                idxs.Push(i);
            }
        }

        // Draw reference curves first. Handles and pointer hit tests remain active-channel only.
        string[] drawn = new string[0];
        for (int ri = 0; ri < this._a2CkChannel.Length; ri += 1) {
            string reference = this._a2CkChannel[ri];
            if (reference == this._a2CurveActiveChannel) { continue; }
            bool alreadyDrawn = false;
            for (int j = 0; j < drawn.Length; j += 1) {
                if (drawn[j] == reference) { alreadyDrawn = true; break; }
            }
            if (alreadyDrawn) { continue; }
            drawn.Push(reference);
            int[] referenceKeys = new int[0];
            for (int j = ri; j < this._a2CkChannel.Length; j += 1) {
                if (this._a2CkChannel[j] == reference) { referenceKeys.Push(j); }
            }
            uint referenceColor = this.CurvePlotColor(reference);
            if (referenceKeys.Length == 1) {
                int onlyKey = referenceKeys[0];
                float cx = this.ValueCurveX(this._a2CkTime[onlyKey], padL, plotW, dur);
                float cy = padT + (1.0f - (this._a2CkVal[onlyKey] - yMin) / ySpan) * plotH;
                dc.FillRect(cx - 2.0f, cy - 2.0f, 4.0f, 4.0f, referenceColor);
            }
            this.DrawCurveSegments(dc, referenceKeys, referenceColor, 1.25f,
                padL, padT, plotW, plotH, dur, yMin, ySpan);
        }
        this.DrawCurveSegments(dc, idxs, curveCol, 2.2f, padL, padT, plotW, plotH, dur, yMin, ySpan);
        if (this.IsAmobCurveSource()) {
            uint selectionColor = this.ThemeRgba("Theme.TextPrimary", 255u);
            for (int k = 0; k < this._a2CkChannel.Length; k += 1) {
                bool selected = this.IsAmobCurveKeySelected(this._a2CkChannel[k], this._a2CkKeyIdx[k]);
                if (this._a2CkChannel[k] == this._a2CurveActiveChannel && (!selected || this._a2CkDragMode != 4)) { continue; }
                float previewT = this._a2CkTime[k];
                if (selected && this._a2CkDragMode == 4) { previewT = Math.Clampf(previewT + this._amobGroupDelta, 0.0f, dur); }
                float x = this.ValueCurveX(previewT, padL, plotW, dur);
                float y = padT + (1.0f - (this._a2CkVal[k] - yMin) / ySpan) * plotH;
                float size = selected ? 8.0f : 4.0f;
                uint color = selected ? selectionColor : this.CurvePlotColor(this._a2CkChannel[k]);
                dc.FillRect(x - size * 0.5f, y - size * 0.5f, size, size, color);
            }
        }

        // Draw Bezier tangent handles for selected key (if next key exists)
        for (int k = 0; k < idxs.Length; k += 1) {
            int i0 = idxs[k];
            bool isSel = (this._a2CkKeyIdx[i0] == this._a2CurveSelectedKeyIdx);
            float t0 = (this._a2CkDragMode == 1 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragTime : this._a2CkTime[i0];
            float v0 = (this._a2CkDragMode == 1 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragVal : this._a2CkVal[i0];
            float kx = this.ValueCurveX(t0, padL, plotW, dur);
            float ky = padT + (1.0f - (v0 - yMin) / ySpan) * plotH;

            if (isSel && k + 1 < idxs.Length) {
                int i1 = idxs[k + 1];
                float t1 = this._a2CkTime[i1];
                float v1 = this._a2CkVal[i1];
                float otx = (this._a2CkDragMode == 2 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragOutTx : this._a2CkOutTx[i0];
                float oty = (this._a2CkDragMode == 2 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragOutTy : this._a2CkOutTy[i0];
                float itx = (this._a2CkDragMode == 3 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragInTx : this._a2CkInTx[i0];
                float ity = (this._a2CkDragMode == 3 && i0 == this._a2CkDragFlatIdx) ? this._a2CkDragInTy : this._a2CkInTy[i0];
                float hx1 = this.ValueCurveX(t0 + (t1 - t0) * otx, padL, plotW, dur);
                float hy1 = padT + (1.0f - ((v0 + (v1 - v0) * oty) - yMin) / ySpan) * plotH;
                float kx1 = this.ValueCurveX(t1, padL, plotW, dur);
                float ky1 = padT + (1.0f - (v1 - yMin) / ySpan) * plotH;
                float hx2 = this.ValueCurveX(t0 + (t1 - t0) * itx, padL, plotW, dur);
                float hy2 = padT + (1.0f - ((v0 + (v1 - v0) * ity) - yMin) / ySpan) * plotH;
                dc.DrawLine(kx, ky, hx1, hy1, warnCol, 1.3f);
                dc.FillEllipse(hx1, hy1, 4.5f, 4.5f, warnCol, -1);
                dc.DrawLine(kx1, ky1, hx2, hy2, infoCol, 1.3f);
                dc.FillEllipse(hx2, hy2, 4.5f, 4.5f, infoCol, -1);
            }

            float r = isSel ? 5.5f : 4.2f;
            uint kCol = isSel ? whiteCol : curveCol;
            dc.FillEllipse(kx, ky, r, r, kCol, -1);
            if (isSel) {
                dc.FillEllipse(kx, ky, 3.0f, 3.0f, accCol, -1);
            }
        }

        // Playhead line
        float phX = this.ValueCurveX(this._animCurTime, padL, plotW, dur);
        dc.DrawLine(phX, padT, phX, padT + plotH, phCol, 1.6f);
        dc.PopClip();
    }

    internal void OnAmobValueCurveWheel(MouseWheelEventArgs e) {
        if (e == null || !this.IsAmobCurveSource() || this._a2CurveCanvas == null || this._a2CkDragMode != 0) { return; }
        bool ctrl = KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl());
        bool shift = KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift());
        float dy = Math.Absf(e.DeltaY) >= 20.0f ? (e.DeltaY / 120.0f) : e.DeltaY;
        float dx = Math.Absf(e.DeltaX) >= 20.0f ? (e.DeltaX / 120.0f) : e.DeltaX;
        if (!ctrl && !shift && Math.Absf(dx) < 0.001f) { return; }
        float lx = ParseUtil.IsValidHandle(this._a2CurveCanvas.__nativeHandle)
            ? Visual_ScreenToLocal(this._a2CurveCanvas.__nativeHandle, e.X, e.Y, 0) : e.X;
        float u = Math.Clampf((lx - 44.0f) / Math.Maxf(20.0f, this._a2CurveCanvas.ActualWidth - 60.0f), 0.0f, 1.0f);
        float w = this._animTimelineDopeCanvas != null && this._animTimelineDopeCanvas.ActualWidth > 40.0f
            ? this._animTimelineDopeCanvas.ActualWidth : 480.0f;
        this.ApplyAnimTimelineWheelDeltaAt(dy, dx, ctrl, shift, 148.0f + u * Math.Maxf(40.0f, w - 162.0f), 25.0f);
        this._a2CurveCanvas.InvalidateDraw();
        e.Handled = true;
    }

    internal void OnAnim2dCurvePointerDown(MouseButtonEventArgs e) {
        if (this._a2CurveCanvas == null || (this.IsAmobCurveSource() && (this._a2CurveTrackIdx < 0 || this._animPlaying))) { return; }
        this._amobCurveDragMoved = false;
        float w = this._a2CurveCanvas.ActualWidth;
        float h = this._a2CurveCanvas.ActualHeight;
        float padL = 44.0f;
        float padR = 16.0f;
        float padT = 14.0f;
        float padB = 22.0f;
        float plotW = Math.Maxf(20.0f, w - padL - padR);
        float plotH = Math.Maxf(20.0f, h - padT - padB);
        float dur = this._animDuration > 0.05f ? this._animDuration : 1.0f;

        float[] yBounds = new float[2];
        this.ComputeAnim2dCurveYBounds(this._a2CurveActiveChannel, yBounds);
        float yMin = yBounds[0];
        float yMax = yBounds[1];
        float ySpan = Math.Maxf(0.001f, yMax - yMin);

        float lx = e.X;
        float ly = e.Y;
        if (ParseUtil.IsValidHandle(this._a2CurveCanvas.__nativeHandle)) {
            lx = Visual_ScreenToLocal(this._a2CurveCanvas.__nativeHandle, e.X, e.Y, 0);
            ly = Visual_ScreenToLocal(this._a2CurveCanvas.__nativeHandle, e.X, e.Y, 1);
        }

        int[] idxs = new int[0];
        for (int i = 0; i < this._a2CkChannel.Length; i += 1) {
            if (this._a2CkChannel[i] == this._a2CurveActiveChannel) { idxs.Push(i); }
        }

        if (this.IsAmobCurveSource() && this.BeginAmobCurveGroup(e,lx,ly,padL,padT,plotW,plotH,dur,yMin,ySpan)) { return; }
        // 1. Hit-test Bezier handles of currently selected key first
        for (int k = 0; k + 1 < idxs.Length; k += 1) {
            int i0 = idxs[k];
            if (this._a2CkKeyIdx[i0] != this._a2CurveSelectedKeyIdx) { continue; }
            int i1 = idxs[k + 1];
            float t0 = this._a2CkTime[i0];
            float v0 = this._a2CkVal[i0];
            float t1 = this._a2CkTime[i1];
            float v1 = this._a2CkVal[i1];
            float hx1 = this.ValueCurveX(t0 + (t1 - t0) * this._a2CkOutTx[i0], padL, plotW, dur);
            float hy1 = padT + (1.0f - ((v0 + (v1 - v0) * this._a2CkOutTy[i0]) - yMin) / ySpan) * plotH;
            float hx2 = this.ValueCurveX(t0 + (t1 - t0) * this._a2CkInTx[i0], padL, plotW, dur);
            float hy2 = padT + (1.0f - ((v0 + (v1 - v0) * this._a2CkInTy[i0]) - yMin) / ySpan) * plotH;
            if (Math.Absf(lx - hx1) <= 9.0f && Math.Absf(ly - hy1) <= 9.0f) {
                this._a2CkDragMode = 2;
                this._a2CkDragFlatIdx = i0;
                this._a2CkDragKeyIdx = this._a2CkKeyIdx[i0];
                this._a2CkDragTime = t0;
                this._a2CkDragVal = v0;
                this._a2CkDragOutTx = this._a2CkOutTx[i0];
                this._a2CkDragOutTy = this._a2CkOutTy[i0];
                this._a2CkDragInTx = this._a2CkInTx[i0];
                this._a2CkDragInTy = this._a2CkInTy[i0];
                this._a2CurveCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
            if (Math.Absf(lx - hx2) <= 9.0f && Math.Absf(ly - hy2) <= 9.0f) {
                this._a2CkDragMode = 3;
                this._a2CkDragFlatIdx = i0;
                this._a2CkDragKeyIdx = this._a2CkKeyIdx[i0];
                this._a2CkDragTime = t0;
                this._a2CkDragVal = v0;
                this._a2CkDragOutTx = this._a2CkOutTx[i0];
                this._a2CkDragOutTy = this._a2CkOutTy[i0];
                this._a2CkDragInTx = this._a2CkInTx[i0];
                this._a2CkDragInTy = this._a2CkInTy[i0];
                this._a2CurveCanvas.CaptureMouse();
                e.Handled = true;
                return;
            }
        }

        // 2. Hit-test keyframe diamonds
        for (int k = 0; k < idxs.Length; k += 1) {
            int i0 = idxs[k];
            float kx = this.ValueCurveX(this._a2CkTime[i0], padL, plotW, dur);
            float ky = padT + (1.0f - (this._a2CkVal[i0] - yMin) / ySpan) * plotH;
            if (Math.Absf(lx - kx) <= 9.0f && Math.Absf(ly - ky) <= 9.0f) {
                this._a2CurveSelectedKeyIdx = this._a2CkKeyIdx[i0];
                this._a2CkDragMode = 1;
                this._a2CkDragFlatIdx = i0;
                this._a2CkDragKeyIdx = this._a2CkKeyIdx[i0];
                this._a2CkDragTime = this._a2CkTime[i0];
                this._a2CkDragVal = this._a2CkVal[i0];
                this._a2CkDragOutTx = this._a2CkOutTx[i0];
                this._a2CkDragOutTy = this._a2CkOutTy[i0];
                this._a2CkDragInTx = this._a2CkInTx[i0];
                this._a2CkDragInTy = this._a2CkInTy[i0];
                if (this._a2CurveReadoutLbl != null) {
                    this._a2CurveReadoutLbl.Text = "Key #" + EditorMath.IntToStr(this._a2CkKeyIdx[i0])
                        + "  t=" + this.FormatFixed2(this._a2CkTime[i0]) + "s  v=" + this.FormatFixed2(this._a2CkVal[i0])
                        + " (" + this.Anim2dInterpName(this._a2CkInterp[i0]) + ")";
                }
                this._a2CurveCanvas.CaptureMouse();
                this._a2CurveCanvas.InvalidateDraw();
                e.Handled = true;
                return;
            }
        }

        // 3. Shift+Click inside plot inserts a new key directly at (time, value)
        if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift()) && lx >= padL && lx <= padL + plotW && ly >= padT && ly <= padT + plotH) {
            float nt = this.ValueCurveTimeAt(lx, padL, plotW, dur);
            float nv = yMin + (1.0f - (ly - padT) / plotH) * ySpan;
            string enc = this.EncodePayloadPair("extra.channel", this._a2CurveActiveChannel)
                       + this.EncodePayloadPair("extra.time", this.FloatToStr(nt))
                       + this.EncodePayloadPair("extra.value", this.FloatToStr(nv))
                       + this.EncodePayloadPair("extra.interp", "Bezier");
            this.DispatchCurveEdit(enc, false);
            e.Handled = true;
            return;
        }
        if (this.IsAmobCurveSource() && lx >= padL && lx <= padL + plotW) {
            float time = this.ValueCurveTimeAt(lx, padL, plotW, dur);
            this.DispatchCommand("motion_scrub", this.EncodePayloadPair("extra.timeSec", this.FloatToStr(time)));
            e.Handled = true;
        }
    }

    internal void OnAnim2dCurvePointerMove(MouseEventArgs e) {
        if (this._a2CkDragMode == 4 && this._a2CurveCanvas != null) {
            float x = e.X;
            if (ParseUtil.IsValidHandle(this._a2CurveCanvas.__nativeHandle)) {
                x = Visual_ScreenToLocal(this._a2CurveCanvas.__nativeHandle, e.X, e.Y, 0);
            }
            float w = Math.Maxf(20.0f,this._a2CurveCanvas.ActualWidth - 60.0f);
            this._amobGroupDelta = (x - this._amobGroupStartX) / w * this.ValueCurveTimeSpan(Math.Maxf(0.05f, this._animDuration));
            if (this._a2CurveReadoutLbl != null) { this._a2CurveReadoutLbl.Text = "Move selected keys: " + this.FormatFixed2(this._amobGroupDelta) + "s"; }
            this._a2CurveCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        if (this._a2CkDragMode == 0 || this._a2CkDragFlatIdx < 0 || this._a2CurveCanvas == null) { return; }
        float w = this._a2CurveCanvas.ActualWidth;
        float h = this._a2CurveCanvas.ActualHeight;
        float padL = 44.0f;
        float padR = 16.0f;
        float padT = 14.0f;
        float padB = 22.0f;
        float plotW = Math.Maxf(20.0f, w - padL - padR);
        float plotH = Math.Maxf(20.0f, h - padT - padB);
        float dur = this._animDuration > 0.05f ? this._animDuration : 1.0f;

        float[] yBounds = new float[2];
        this.ComputeAnim2dCurveYBounds(this._a2CurveActiveChannel, yBounds);
        float yMin = yBounds[0];
        float yMax = yBounds[1];
        float ySpan = Math.Maxf(0.001f, yMax - yMin);

        float mlX = e.X;
        float mlY = e.Y;
        if (ParseUtil.IsValidHandle(this._a2CurveCanvas.__nativeHandle)) {
            mlX = Visual_ScreenToLocal(this._a2CurveCanvas.__nativeHandle, e.X, e.Y, 0);
            mlY = Visual_ScreenToLocal(this._a2CurveCanvas.__nativeHandle, e.X, e.Y, 1);
        }
        float curT = this.ValueCurveTimeAt(mlX, padL, plotW, dur);
        float curV = yMin + (1.0f - (mlY - padT) / plotH) * ySpan;
        string interpStr = (this._a2CkDragMode >= 2) ? "Bezier" : this.Anim2dInterpName(this._a2CkInterp[this._a2CkDragFlatIdx]);

        if (this._a2CkDragMode == 1) {
            this._a2CkDragTime = curT;
            this._a2CkDragVal = curV;
        } else {
            // Find next key on same channel to normalize tangent handle
            int nextFlat = -1;
            for (int i = 0; i < this._a2CkChannel.Length; i += 1) {
                if (this._a2CkChannel[i] == this._a2CurveActiveChannel && this._a2CkKeyIdx[i] == this._a2CkDragKeyIdx + 1) {
                    nextFlat = i;
                    break;
                }
            }
            if (nextFlat >= 0) {
                float dtSpan = Math.Maxf(0.005f, this._a2CkTime[nextFlat] - this._a2CkDragTime);
                float dvSpan = this._a2CkVal[nextFlat] - this._a2CkDragVal;
                if (Math.Absf(dvSpan) < 0.01f) { dvSpan = dvSpan >= 0.0f ? 0.01f : -0.01f; }
                float nx = Math.Clampf((curT - this._a2CkDragTime) / dtSpan, 0.02f, 0.98f);
                float ny = Math.Clampf((curV - this._a2CkDragVal) / dvSpan, -1.5f, 2.5f);
                if (this._a2CkDragMode == 2) {
                    this._a2CkDragOutTx = nx;
                    this._a2CkDragOutTy = ny;
                } else {
                    this._a2CkDragInTx = nx;
                    this._a2CkDragInTy = ny;
                }
            }
        }

        if (this._a2CurveReadoutLbl != null) {
            this._a2CurveReadoutLbl.Text = "Key #" + EditorMath.IntToStr(this._a2CkDragKeyIdx)
                + "  t=" + this.FormatFixed2(this._a2CkDragTime) + "s  v=" + this.FormatFixed2(this._a2CkDragVal);
        }

        if (this.IsAmobCurveSource()) {
            this._amobCurveDragMoved = true;
            this._a2CurveCanvas.InvalidateDraw();
            e.Handled = true;
            return;
        }
        string enc = this.EncodePayloadPair("extra.channel", this._a2CurveActiveChannel)
                   + this.EncodePayloadPair("extra.keyIndex", EditorMath.IntToStr(this._a2CkDragKeyIdx))
                   + this.EncodePayloadPair("extra.time", this.FloatToStr(this._a2CkDragTime))
                   + this.EncodePayloadPair("extra.value", this.FloatToStr(this._a2CkDragVal))
                   + this.EncodePayloadPair("extra.interp", interpStr)
                   + this.EncodePayloadPair("extra.outTx", this.FloatToStr(this._a2CkDragOutTx))
                   + this.EncodePayloadPair("extra.outTy", this.FloatToStr(this._a2CkDragOutTy))
                   + this.EncodePayloadPair("extra.inTx", this.FloatToStr(this._a2CkDragInTx))
                   + this.EncodePayloadPair("extra.inTy", this.FloatToStr(this._a2CkDragInTy))
                   + this.EncodePayloadPair("extra.editPhase", "1");
        this.DispatchCommand("anim2d_upsert_curve_key", enc);
        this._a2CurveCanvas.InvalidateDraw();
        e.Handled = true;
    }

    internal void OnAnim2dCurvePointerUp(MouseButtonEventArgs e) {
        if (this._a2CkDragMode == 4) {
            this._a2CkDragMode = 0;
            if (this._a2CurveCanvas != null) { this._a2CurveCanvas.ReleaseMouseCapture(); }
            if (Math.Absf(this._amobGroupDelta) > 0.0001f) {
                string data = this.EncodePayloadPair("extra.keys", this._amobGroupRefs)
                    + this.EncodePayloadPair("extra.clipIndex", EditorMath.IntToStr(this._amobGroupClip))
                    + this.EncodePayloadPair("extra.dt", this.FloatToStr(this._amobGroupDelta));
                this.DispatchCommand("motion_move_value_curve_keys", data);
            }
            this._amobGroupRefs = "";
            if (this._a2CurveCanvas != null) { this._a2CurveCanvas.InvalidateDraw(); }
            e.Handled = true;
            return;
        }
        if (this._a2CurveCanvas != null) { this._a2CurveCanvas.ReleaseMouseCapture(); }
        if (this._a2CkDragMode > 0 && this._a2CkDragFlatIdx >= 0) {
            string interpStr = (this._a2CkDragMode >= 2) ? "Bezier" : this.Anim2dInterpName(this._a2CkInterp[this._a2CkDragFlatIdx]);
            string enc = this.EncodePayloadPair("extra.channel", this._a2CurveActiveChannel)
                       + this.EncodePayloadPair("extra.keyIndex", EditorMath.IntToStr(this._a2CkDragKeyIdx))
                       + this.EncodePayloadPair("extra.time", this.FloatToStr(this._a2CkDragTime))
                       + this.EncodePayloadPair("extra.value", this.FloatToStr(this._a2CkDragVal))
                       + this.EncodePayloadPair("extra.interp", interpStr)
                       + this.EncodePayloadPair("extra.outTx", this.FloatToStr(this._a2CkDragOutTx))
                       + this.EncodePayloadPair("extra.outTy", this.FloatToStr(this._a2CkDragOutTy))
                       + this.EncodePayloadPair("extra.inTx", this.FloatToStr(this._a2CkDragInTx))
                       + this.EncodePayloadPair("extra.inTy", this.FloatToStr(this._a2CkDragInTy))
                       + this.EncodePayloadPair("extra.editPhase", "2");
            if (!this.IsAmobCurveSource()) {
                this.DispatchCommand("anim2d_upsert_curve_key", enc);
            } else {
                int mode = this._a2CkDragMode;
                int track = this._a2CurveTrackIdx;
                int key = this._a2CkDragKeyIdx;
                float expected = this._a2CkTime[this._a2CkDragFlatIdx];
                this._a2CkDragMode = 0;
                if (this._amobCurveDragMoved) {
                    // Moving a point preserves its native interpolation; only tangent editing converts to Bézier.
                    string patch = this.EncodePayloadPair("extra.keyIndex", EditorMath.IntToStr(key))
                        + this.EncodePayloadPair("extra.expectedTime", this.FloatToStr(expected))
                        + this.EncodePayloadPair("extra.time", this.FloatToStr(this._a2CkDragTime))
                        + this.EncodePayloadPair("extra.value", this.FloatToStr(this._a2CkDragVal))
                        + this.EncodePayloadPair("extra.interp", mode >= 2 ? "Bezier" : "")
                        + this.EncodePayloadPair("extra.outTx", this.FloatToStr(this._a2CkDragOutTx))
                        + this.EncodePayloadPair("extra.outTy", this.FloatToStr(this._a2CkDragOutTy))
                        + this.EncodePayloadPair("extra.inTx", this.FloatToStr(this._a2CkDragInTx))
                        + this.EncodePayloadPair("extra.inTy", this.FloatToStr(this._a2CkDragInTy));
                    this.DispatchCurveEdit(patch, false);
                } else {
                    string spec = EditorMath.IntToStr(track) + ":" + EditorMath.IntToStr(key);
                    this.DispatchCommand("seq_select_keys", this.EncodePayloadPair("extra.keys", spec));
                }
                if (this._a2CurveCanvas != null) { this._a2CurveCanvas.InvalidateDraw(); }
            }
        }
        this._a2CkDragMode = 0;
        this._a2CkDragFlatIdx = -1;
        this._a2CkDragKeyIdx = -1;
        e.Handled = true;
    }
}
