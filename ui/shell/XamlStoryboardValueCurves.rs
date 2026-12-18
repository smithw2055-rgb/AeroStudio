module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

public partial class StudioShell {
    public bool _xamlValueCurvesOn;
    public Button _btnXamlValueCurves;
    public string _xamlValueCurveToken;
    public float _xamlValueCurveLastTime;
    public float _xamlValueCurveLastValue;
    public int _xamlValueCurveLastTrack;
    public bool _xamlValueCurveHasValue;
    private bool _xamlValueCurveCompact;
    private int[] _xamlValueCurveIds;
    private string[] _xamlValueCurveKeys;
    private string[] _xamlValueCurvePaths;
    private string[] _xamlValueCurveNotes;
    private int _xamlValueCurveParsed;
    private float[] _xamlValueCurveKeyTimes;
    private float[] _xamlValueCurveKeyValues;
    private float[] _xamlValueCurveSampleTimes;
    private float[] _xamlValueCurveSampleValues;
    private float _xamlValueCurveMin;
    private float _xamlValueCurveMax;
    private int _xamlValueCurveRequestedTrack;
    private float _xamlValueCurveRequestedTime;

    public void BuildXamlValueCurveSwitch(StackPanel commands) {
        var self = this;
        this._xamlValueCurvesOn = false;
        this._xamlValueCurveCompact = false;
        this.HostBeginXamlValueCurve("");
        var modes = new StackPanel();
        modes.Orientation = Orientation.Horizontal;
        this._btnSbTracks = this.MakeTinyButton("Keyframes", "Show keys on the timeline", "Theme.BgInput", "Theme.TextPrimary", "");
        this._btnSbTracks.Name = "XamlTracksTab";
        this._btnSbTracks.Click += (object s, RoutedEventArgs e) => { self.SetXamlValueCurvesMode(false); };
        modes.AddChild(this._btnSbTracks);
        this._btnXamlValueCurves = this.MakeTinyButton("Value Curves", "Graph the selected numeric channel in true property units", "Theme.BgInput", "Theme.TextPrimary", "");
        this._btnXamlValueCurves.Name = "XamlValueCurvesTab";
        this._btnXamlValueCurves.Click += (object s, RoutedEventArgs e) => { self.SetXamlValueCurvesMode(true); };
        modes.AddChild(this._btnXamlValueCurves);
        commands.AddChild(this.MakeSegmentedCapsuleHost(modes));
        this.SyncXamlValueCurveSwitch();
    }

    public void SetXamlValueCurvesMode(bool curves) {
        if (this._sbKeyDragging || this._sbScrubDragging || this._sbPanDragging ||
            this._sbMarqueeActive || this._sbMultiDragActive ||
            this._sbTimelineSplitDragging || this._sbTimelineScrollDragging) { return; }
        this.CloseXamlTimelineTools();
        this._xamlValueCurvesOn = curves;
        this.SetStoryboardCurveDrawerExpanded(false);
        this.RequestSelectedXamlValueCurveSample();
    }

    public void SyncXamlValueCurveSwitch() {
        if (this._btnSbTracks == null || this._btnXamlValueCurves == null) { return; }
        this.StyleRestrainedTogglePill(this._btnSbTracks, !this._xamlValueCurvesOn && !this._xamlSbCurveExpanded, true);
        this.StyleRestrainedTogglePill(this._btnXamlValueCurves, this._xamlValueCurvesOn && !this._xamlSbCurveExpanded, true);
    }

    public void FitXamlValueCurveSwitch(float w) {
        if (this._btnSbTracks == null || this._btnXamlValueCurves == null) { return; }
        bool narrow = w < 390.0f;
        if (narrow == this._xamlValueCurveCompact) { return; }
        this._xamlValueCurveCompact = narrow;
        this._btnSbTracks.SetContent(narrow ? "Keys" : "Keyframes");
        this._btnXamlValueCurves.SetContent(narrow ? "Curves" : "Value Curves");
    }

    public void HostBeginXamlValueCurve(string scopeToken) {
        this._xamlValueCurveToken = scopeToken;
        this._xamlValueCurveIds = new int[0];
        this._xamlValueCurveKeys = new string[0];
        this._xamlValueCurvePaths = new string[0];
        this._xamlValueCurveNotes = new string[0];
        this._xamlValueCurveParsed = -1;
        this._xamlValueCurveRequestedTrack = -1;
        this._xamlValueCurveLastTrack = -1;
        this._xamlValueCurveHasValue = false;
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
    }

    public void HostAddXamlValueCurveChannel(int trackId, string target, string property, string pointsSpec, string samplesSpec, string note) {
        this._xamlValueCurveIds.Push(trackId);
        this._xamlValueCurveKeys.Push(pointsSpec);
        this._xamlValueCurvePaths.Push(samplesSpec);
        this._xamlValueCurveNotes.Push(note);
    }

    public int XamlValueCurveRow() {
        if (this._timingTrackDraftDirty || this._sbTimelineApplying || this._xamlValueCurveIds == null ||
            this._xamlValueCurveToken == null || this._xamlValueCurveToken.Length == 0 ||
            this._xamlValueCurveToken != this._sbTimelineDraftToken ||
            this._sbTimelineTrackIds == null || this._sbSelectedTrackIdx < 0 ||
            this._sbSelectedTrackIdx >= this._sbTimelineTrackIds.Length) { return -1; }
        int id = this._sbTimelineTrackIds[this._sbSelectedTrackIdx];
        for (int i = 0; i < this._xamlValueCurveIds.Length; i += 1) {
            if (this._xamlValueCurveIds[i] == id) { return i; }
        }
        return -1;
    }

    public void ParseXamlValueCurvePairs(string spec, ref float[] times, ref float[] values) {
        if (spec == null || spec.Length == 0) { return; }
        string[] pairs = spec.Split(",");
        for (int i = 0; i < pairs.Length; i += 1) {
            int point = pairs[i].IndexOf(":");
            if (point <= 0 || point + 1 >= pairs[i].Length) { continue; }
            times.Push(ParseUtil.ParseFloat(pairs[i].Substring(0, point), 0.0f));
            values.Push(ParseUtil.ParseFloat(pairs[i].Substring(point + 1), 0.0f));
        }
    }

    public bool ResolveXamlValueCurvePlot() {
        int row = this.XamlValueCurveRow();
        if (row < 0) { return false; }
        if (row != this._xamlValueCurveParsed) {
            this._xamlValueCurveParsed = row;
            this._xamlValueCurveKeyTimes = new float[0];
            this._xamlValueCurveKeyValues = new float[0];
            this._xamlValueCurveSampleTimes = new float[0];
            this._xamlValueCurveSampleValues = new float[0];
            this.ParseXamlValueCurvePairs(this._xamlValueCurveKeys[row], ref this._xamlValueCurveKeyTimes, ref this._xamlValueCurveKeyValues);
            this.ParseXamlValueCurvePairs(this._xamlValueCurvePaths[row], ref this._xamlValueCurveSampleTimes, ref this._xamlValueCurveSampleValues);
            if (this._xamlValueCurveSampleValues.Length == 0) { return false; }
            float lo = this._xamlValueCurveSampleValues[0];
            float hi = lo;
            for (int i = 1; i < this._xamlValueCurveSampleValues.Length; i += 1) {
                lo = Math.Minf(lo, this._xamlValueCurveSampleValues[i]);
                hi = Math.Maxf(hi, this._xamlValueCurveSampleValues[i]);
            }
            float spread = hi - lo;
            float pad = spread > 0.00001f ? spread * 0.09f : Math.Maxf(0.001f, Math.Absf(hi) * 0.05f);
            this._xamlValueCurveMin = lo - pad;
            this._xamlValueCurveMax = hi + pad;
        }
        return this._xamlValueCurveSampleTimes.Length > 0 && this._xamlValueCurveKeyTimes.Length > 0;
    }

    public int XamlValueCurveMarkerCount() {
        return this.ResolveXamlValueCurvePlot() ? this._xamlValueCurveKeyTimes.Length : 0;
    }
    public float XamlValueCurvePlotTop() { return this.StoryboardRulerHeight() + 22.0f; }
    public float XamlValueCurvePlotBottom() { return Math.Maxf(this.XamlValueCurvePlotTop() + 1.0f, this.StoryboardCanvasHeight() - 9.0f); }
    public float XamlValueCurveY(float v) {
        float lo = this._xamlValueCurveMin;
        float f = (v - lo) / Math.Maxf(0.00000001f, this._xamlValueCurveMax - lo);
        float top = this.XamlValueCurvePlotTop();
        float bottom = this.XamlValueCurvePlotBottom();
        return bottom - f * (bottom - top);
    }
    public string FormatXamlCurveValue(float value) {
        if (Math.Absf(value) < 0.000001f) { return "0"; }
        return this.FloatToStr(value);
    }

    public void RequestSelectedXamlValueCurveSample() {
        if (!this._xamlValueCurvesOn || this._xamlSbCurveExpanded || this._xamlSbPlaying ||
            this._isPlayMode || this._xamlInlinePreviewOn || this._inPlacePlayActive ||
            !this.ResolveXamlValueCurvePlot()) { return; }
        int id = this._sbTimelineTrackIds[this._sbSelectedTrackIdx];
        float t = this._xamlSbPlayheadSec;
        if (id == this._xamlValueCurveRequestedTrack && Math.Absf(t - this._xamlValueCurveRequestedTime) < 0.00005f) { return; }
        this._xamlValueCurveRequestedTrack = id;
        this._xamlValueCurveRequestedTime = t;
        this._xamlValueCurveHasValue = false;
        this.DispatchCommand("xaml_value_curve_sample",
            this.EncodePayloadPair("extra.curveToken", this._xamlValueCurveToken) +
            this.EncodePayloadPair("extra.boardId", EditorMath.IntToStr(this._sbTimelineBoardId)) +
            this.EncodePayloadPair("extra.stateId", EditorMath.IntToStr(this._sbTimelineStateId)) +
            this.EncodePayloadPair("extra.trackId", EditorMath.IntToStr(id)) +
            this.EncodePayloadPair("extra.seconds", this.FloatToStr(t)));
    }

    public void HostXamlValueCurveSample(string scopeToken, int trackId, float seconds, float value) {
        if (!this._xamlValueCurvesOn || this._xamlSbCurveExpanded || this._isPlayMode ||
            this._xamlInlinePreviewOn || this._inPlacePlayActive ||
            this._xamlSbPlaying || scopeToken != this._xamlValueCurveToken || this.XamlValueCurveRow() < 0 ||
            trackId != this._sbTimelineTrackIds[this._sbSelectedTrackIdx] ||
            Math.Absf(seconds - this._xamlSbPlayheadSec) > 0.00015f) { return; }
        this._xamlValueCurveLastTrack = trackId;
        this._xamlValueCurveLastTime = seconds;
        this._xamlValueCurveLastValue = value;
        this._xamlValueCurveHasValue = true;
        this.ApplySelectedXamlValueCurveStageSample();
        if (this._xamlSbDopeCanvas != null) { this._xamlSbDopeCanvas.InvalidateDraw(); }
    }

    public void ApplySelectedXamlValueCurveStageSample() {
        if (!this._xamlValueCurvesOn || this._xamlSbCurveExpanded || this._xamlSbPlaying ||
            this._isPlayMode || this._xamlInlinePreviewOn || this._inPlacePlayActive ||
            !this._xamlSbScrubPreviewActive || this.XamlValueCurveRow() < 0 || !this._xamlValueCurveHasValue ||
            this._xamlValueCurveLastTrack != this._sbTimelineTrackIds[this._sbSelectedTrackIdx] ||
            Math.Absf(this._xamlValueCurveLastTime - this._xamlSbPlayheadSec) > 0.00015f ||
            this.IsStoryboardTrackMuted(this._sbSelectedTrackIdx) ||
            this.XamlLiveCanvasHost == null || this.XamlLiveCanvasHost.Child == null) { return; }
        string prop = this._sbTrackProps[this._sbSelectedTrackIdx];
        string name = this._sbTrackTargets[this._sbSelectedTrackIdx];
        if ((prop == "Opacity" || prop == "(UIElement.Opacity)" || prop == "UIElement.Opacity") &&
            name != null && name.Length > 0) {
            // A single exact channel does not override another track that writes
            // this same property; the graph still shows the individual channel.
            for (int i = 0; i < this._sbTrackTargets.Length; i += 1) {
                if (i == this._sbSelectedTrackIdx || this._sbTrackTargets[i] != name || this.IsStoryboardTrackMuted(i)) { continue; }
                string other = this._sbTrackProps[i];
                if (other == "Opacity" || other == "(UIElement.Opacity)" || other == "UIElement.Opacity") { return; }
            }
            UIElement target = this.XamlLiveCanvasHost.Child.FindName(name);
            if (target != null) { target.Opacity = Math.Clampf(this._xamlValueCurveLastValue, 0.0f, 1.0f); }
        }
    }

    public void HandleXamlValueCurvePointer(MouseButtonEventArgs e, Point pt, float w) {
        float origin = this.DopeTimeOriginX();
        if (pt.X < origin - 5.0f || pt.X > origin + this.DopeTimeSpanPx(w) + 5.0f) { return; }
        if (this._isPlayMode || this._xamlInlinePreviewOn || this._inPlacePlayActive) { return; }
        int marker = -1;
        float best = 50.0f;
        if (this.ResolveXamlValueCurvePlot() && pt.Y >= this.StoryboardRulerHeight()) {
            for (int i = 0; i < this._xamlValueCurveKeyTimes.Length; i += 1) {
                float x = this.SecToDopeX(this._xamlValueCurveKeyTimes[i], w);
                if (x < origin - 0.01f || x > origin + this.DopeTimeSpanPx(w) + 0.01f) { continue; }
                float dx = pt.X - x;
                float dy = pt.Y - this.XamlValueCurveY(this._xamlValueCurveKeyValues[i]);
                float d = dx * dx + dy * dy;
                if (d < best) { best = d; marker = i; }
            }
        }
        float t = this.SnapStoryboardTime(this.DopeXToSec(pt.X, w));
        if (marker >= 0) {
            float exact = this._xamlValueCurveKeyTimes[marker];
            float[] keyTimes = new float[0];
            string[] keyValues = new string[0];
            this.ParseTrackKeys(this._sbTrackKeysSpecs[this._sbSelectedTrackIdx], this._sbTrackKinds[this._sbSelectedTrackIdx], ref keyTimes, ref keyValues);
            for (int i = 0; i < keyTimes.Length; i += 1) {
                if (Math.Absf(exact - keyTimes[i]) < 0.0006f) {
                    this._sbSelectedKeyIdx = i;
                    this.ClearStoryboardMultiSelection();
                    this.SyncStoryboardKeyValueBox();
                    break;
                }
            }
            t = exact;
        } else {
            this._sbScrubDragging = true;
            this._xamlSbDopeCanvas.CaptureMouse();
        }
        this._xamlSbDopeCanvas.Focus();
        this._xamlSbScrubPreviewActive = true;
        this._xamlSbPlayheadSec = t;
        this.UpdateStoryboardTimeReadout();
        this.ApplyXamlStoryboardPreviewAtTime(t);
        this.SyncAllRecordingChrome();
        this.SyncXamlInspectorPlayheadValues();
        this._xamlSbDopeCanvas.InvalidateDraw();
        e.Handled = true;
    }

    public void RenderXamlValueCurvePlot(DrawingContext dc, float w, float h) {
        float left = this.StoryboardHeaderWidth(w);
        float origin = this.DopeTimeOriginX();
        float right = origin + this.DopeTimeSpanPx(w);
        float ruler = this.StoryboardRulerHeight();
        if (right - origin < 20.0f || h - ruler < 20.0f) { return; }
        uint muted = this.ThemeRgba("Theme.TextMuted", 230u);
        uint text = this.ThemeRgba("Theme.TextSecondary", 245u);
        if (!this.ResolveXamlValueCurvePlot()) {
            int row = this.XamlValueCurveRow();
            string msg = row >= 0 && this._xamlValueCurveNotes[row].Length > 0 ? this._xamlValueCurveNotes[row] :
                "Select a supported numeric channel.";
            if (this._timingTrackDraftDirty || this._sbTimelineApplying) { msg = "Apply or cancel the draft to inspect the authored curve."; }
            dc.PushClip(left + 1.0f, ruler, w - left - 13.0f, h - ruler);
            dc.DrawText(msg, origin + 5.0f, ruler + 6.0f, right - origin - 6.0f, 36.0f, "", 11.0f, text,
                HorizontalAlignment.Left, VerticalAlignment.Center);
            dc.PopClip();
            return;
        }
        float top = this.XamlValueCurvePlotTop();
        float bottom = this.XamlValueCurvePlotBottom();
        if (bottom - top < 5.0f) { return; }
        dc.PushClip(left + 1.0f, ruler, w - left - 13.0f, h - ruler);
        dc.DrawText("Authored value  /  " + this.FormatStoryboardPropertyLabel(this._sbTrackProps[this._sbSelectedTrackIdx]) +
            (this.IsStoryboardTrackMuted(this._sbSelectedTrackIdx) ? "  ·  Muted" : ""),
            origin + 4.0f, ruler + 2.0f, right - origin - 10.0f, 14.0f, "", 10.5f, text,
            HorizontalAlignment.Left, VerticalAlignment.Center);
        dc.PopClip();
        // Leave the exact time projection unchanged. Labels overlay the plot
        // rather than reserving a different horizontal axis or risking drift.
        dc.PushClip(origin - 5.0f, top - 5.0f, right - origin + 10.0f, bottom - top + 10.0f);
        int ticks = bottom - top >= 72.0f ? 4 : 2;
        for (int i = 0; i <= ticks; i += 1) {
            float f = (float)i / (float)ticks;
            float value = this._xamlValueCurveMin + f * (this._xamlValueCurveMax - this._xamlValueCurveMin);
            float y = this.XamlValueCurveY(value);
            dc.DrawLine(origin, y, right, y, this.ThemeRgba("Theme.BorderSubtle", 180u), 1.0f);
            dc.DrawText(this.FormatXamlCurveValue(value), origin + 4.0f, Math.Clampf(y - 13.0f, top, bottom - 12.0f), 73.0f,
                12.0f, "", 9.0f, muted, HorizontalAlignment.Left, VerticalAlignment.Center);
        }
        uint curve = this.ThemeRgba("Theme.AccentHover", 255u);
        float latest = this.DopeViewStartSec() + this.DopeVisibleSpanSec();
        for (int i = 1; i < this._xamlValueCurveSampleTimes.Length; i += 1) {
            float a = this._xamlValueCurveSampleTimes[i - 1];
            float b = this._xamlValueCurveSampleTimes[i];
            if (b < this.DopeViewStartSec() || a > latest) { continue; }
            dc.DrawLine(this.SecToDopeX(a, w), this.XamlValueCurveY(this._xamlValueCurveSampleValues[i - 1]),
                this.SecToDopeX(b, w), this.XamlValueCurveY(this._xamlValueCurveSampleValues[i]), curve, 1.8f);
        }
        float selectedTime = -1000.0f;
        float[] keyTimes = new float[0];
        string[] keyValues = new string[0];
        this.ParseTrackKeys(this._sbTrackKeysSpecs[this._sbSelectedTrackIdx], this._sbTrackKinds[this._sbSelectedTrackIdx], ref keyTimes, ref keyValues);
        if (this._sbSelectedKeyIdx >= 0 && this._sbSelectedKeyIdx < keyTimes.Length) { selectedTime = keyTimes[this._sbSelectedKeyIdx]; }
        if (this._xamlValueCurveHasValue && this._xamlValueCurveLastTrack == this._sbTimelineTrackIds[this._sbSelectedTrackIdx] &&
            Math.Absf(this._xamlValueCurveLastTime - this._xamlSbPlayheadSec) < 0.00015f) {
            float x = this.SecToDopeX(this._xamlValueCurveLastTime, w);
            float y = this.XamlValueCurveY(this._xamlValueCurveLastValue);
            string label = this.FormatXamlCurveValue(this._xamlValueCurveLastValue);
            float lx = Math.Clampf(x + 8.0f, origin + 3.0f, Math.Maxf(origin + 3.0f, right - 60.0f));
            float ly = Math.Clampf(y - 19.0f, top, Math.Maxf(top, bottom - 17.0f));
            dc.FillRoundedRect(lx, ly, 56.0f, 15.0f, 3.0f, 3.0f, this.ThemeRgba("Theme.BgDeep", 235u), -1);
            dc.DrawText(label, lx + 3.0f, ly, 50.0f, 15.0f, "", 9.5f, text, HorizontalAlignment.Left, VerticalAlignment.Center);
        }
        for (int i = 0; i < this._xamlValueCurveKeyTimes.Length; i += 1) {
            float x = this.SecToDopeX(this._xamlValueCurveKeyTimes[i], w);
            if (x < origin - 0.01f || x > right + 0.01f) { continue; }
            float y = this.XamlValueCurveY(this._xamlValueCurveKeyValues[i]);
            bool selected = Math.Absf(selectedTime - this._xamlValueCurveKeyTimes[i]) < 0.0006f;
            dc.DrawPath("M 5 0 L 10 5 L 5 10 L 0 5 Z", x - 5.0f, y - 5.0f, 10.0f, 10.0f, curve,
                selected ? this.ThemeRgba("Theme.TextPrimary", 255u) : this.ThemeRgba("Theme.BgDeep", 255u), selected ? 1.8f : 1.2f);
        }
        dc.PopClip();
    }
}
