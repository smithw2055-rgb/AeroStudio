module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public class Xaml3DMovePoint {
    public float X;
    public float Y;
    public float W;
}

public class Xaml3DMoveAxis {
    public float X;
    public float Y;
    public float W;
    public float DeltaX;
    public float DeltaY;
    public float DeltaW;
    public float Value;
    public bool Editable;
    public float Speed;
    public float DirectionX;
    public float DirectionY;
}

public partial class StudioShell {
    private string _move3DToken = "";
    private int _move3DOwner = -1;
    private Xaml3DMovePoint[] _move3DCorners;
    private Xaml3DMoveAxis[] _move3DAxes;

    private int _move3DDragAxis = -1;
    private Xaml3DMoveAxis _move3DFrozenAxis = null;
    private Xaml3DMovePoint[] _move3DFrozenCorners;
    private float _move3DStartX;
    private float _move3DStartY;
    private float _move3DZoom;
    private float _move3DProjectedDistance;
    private float _move3DDip;
    private bool _move3DValid;
    private bool _move3DSnap;

    public void HostResetXaml3DMove(string token, int owner) {
        if (token != this._move3DToken || owner != this._move3DOwner) { this.CancelXaml3DMove(); }
        this._move3DToken = token;
        this._move3DOwner = owner;
        this._move3DCorners = new Xaml3DMovePoint[0];
        this._move3DAxes = new Xaml3DMoveAxis[0];
    }

    public void HostAddXaml3DMoveCorner(float x, float y, float w) {
        var p = new Xaml3DMovePoint();
        p.X = x; p.Y = y; p.W = w;
        this._move3DCorners.Push(p);
    }

    public void HostAddXaml3DMoveAxis(float x, float y, float w, float dx, float dy, float dw, float value, bool editable) {
        var axis = new Xaml3DMoveAxis();
        axis.X = x; axis.Y = y; axis.W = w;
        axis.DeltaX = dx; axis.DeltaY = dy; axis.DeltaW = dw;
        axis.Value = value; axis.Editable = editable;
        float vx = dx / w - (x / w) * (dw / w);
        float vy = dy / w - (y / w) * (dw / w);
        axis.Speed = Math.Sqrtf(vx * vx + vy * vy);
        if (axis.Speed > 0.001f) {
            axis.DirectionX = vx / axis.Speed;
            axis.DirectionY = vy / axis.Speed;
        }
        this._move3DAxes.Push(axis);
    }

    private bool CanDisplayXaml3DMove() {
        return this._xamlActiveTool == "move3d" && !this._xamlLocaleRtl && !this._xamlAdornerLocked &&
            !this._xamlSbScrubPreviewActive && !this._xamlSbPlaying && !this._xamlVsmRecording &&
            !this._xamlArtboardRecActive && this._xamlAdornerVisible &&
            this._move3DOwner >= 0 && this._move3DOwner == this._xamlAdornerElemId &&
            this._move3DToken.Length > 0 && this._move3DAxes != null && this._move3DAxes.Length == 3 &&
            this._move3DCorners != null && this._move3DCorners.Length == 4;
    }

    private float Xaml3DMoveHandleLength(int axis) {
        return axis == 2 ? 67.0f : 44.0f;
    }

    private string Xaml3DMoveAxisName(int axis) {
        return axis == 0 ? "X" : (axis == 1 ? "Y" : "Z");
    }

    private uint Xaml3DMoveInk(int axis) {
        if (axis == 0) { return ParseUtil.PackArgb(255u, 248u, 107u, 111u); }
        if (axis == 1) { return ParseUtil.PackArgb(255u, 106u, 223u, 151u); }
        return ParseUtil.PackArgb(255u, 103u, 178u, 255u);
    }

    public bool TryBeginXaml3DMove(float px, float py, float lx, float ly, float zoom) {
        if (!this.CanDisplayXaml3DMove()) { return false; }
        int hit = -1;
        float best = 11.5f * 11.5f;
        for (int i = 0; i < 3; i += 1) {
            var axis = this._move3DAxes[i];
            if (axis.Speed < 0.001f) { continue; }
            float length = this.Xaml3DMoveHandleLength(i);
            float dx = (lx - axis.X / axis.W) * zoom - axis.DirectionX * length;
            float dy = (ly - axis.Y / axis.W) * zoom - axis.DirectionY * length;
            float d = dx * dx + dy * dy;
            if (d <= best) { hit = i; best = d; }
        }
        if (hit < 0) { return false; }
        if (!this._move3DAxes[hit].Editable) {
            this.HostShowToast("warning", "This axis is bound, animated in the current pose, or not editable.");
            return true;
        }
        this._move3DDragAxis = hit;
        this._move3DFrozenAxis = this._move3DAxes[hit];
        this._move3DFrozenCorners = this._move3DCorners;
        this._move3DStartX = px; this._move3DStartY = py; this._move3DZoom = zoom;
        this._move3DProjectedDistance = 0.0f; this._move3DDip = 0.0f;
        this._move3DValid = false; this._move3DSnap = false;
        this.XamlAdornerCanvas.CaptureMouse();
        this.XamlAdornerCanvas.InvalidateDraw();
        return true;
    }

    public bool CancelXaml3DMove() {
        if (this._move3DDragAxis < 0) { return false; }
        this._move3DDragAxis = -1;
        this._move3DFrozenAxis = null;
        this._move3DFrozenCorners = null;
        this._move3DValid = false;
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.ReleaseMouseCapture();
            this.XamlAdornerCanvas.InvalidateDraw();
        }
        return true;
    }

    public bool UpdateXaml3DMove(float px, float py, bool snap) {
        if (this._move3DDragAxis < 0) { return false; }
        if (!this.CanDisplayXaml3DMove()) { this.CancelXaml3DMove(); return true; }
        var axis = this._move3DFrozenAxis;
        float along = (px - this._move3DStartX) * axis.DirectionX + (py - this._move3DStartY) * axis.DirectionY;
        this._move3DProjectedDistance = along / this._move3DZoom;
        this._move3DSnap = snap;
        this._move3DValid = false;
        this._move3DDip = 0.0f;
        float s = this._move3DProjectedDistance / axis.Speed;
        float denom = 1.0f - (axis.DeltaW / axis.W) * s;
        if (Math.Absf(along) >= 3.0f && denom > 0.01f) {
            float delta = s / denom;
            if (snap) { delta = (float)EditorMath.RoundToInt(Math.Clampf(delta, -200000.0f, 200000.0f) / 10.0f) * 10.0f; }
            this._move3DValid = Math.Absf(delta) >= 0.01f && Math.Absf(delta + axis.Value) <= 100000.0f;
            if (this._move3DValid) {
                for (int i = 0; i < 4; i += 1) {
                    var corner = this._move3DFrozenCorners[i];
                    float w = corner.W + delta * axis.DeltaW;
                    if (w < Math.Maxf(0.001f, corner.W * 0.05f)) { this._move3DValid = false; }
                    else {
                        float x = (corner.X + delta * axis.DeltaX) / w;
                        float y = (corner.Y + delta * axis.DeltaY) / w;
                        if (Math.Absf(x) > 1000000.0f || Math.Absf(y) > 1000000.0f) { this._move3DValid = false; }
                    }
                }
            }
            if (this._move3DValid) { this._move3DDip = delta; }
        }
        this.XamlAdornerCanvas.InvalidateDraw();
        return true;
    }

    public bool FinishXaml3DMove(float px, float py, bool snap) {
        if (this._move3DDragAxis < 0) { return false; }
        this.UpdateXaml3DMove(px, py, snap);
        int axis = this._move3DDragAxis;
        bool valid = axis >= 0 && this._move3DValid;
        string token = this._move3DToken;
        float projected = this._move3DProjectedDistance;
        bool didSnap = this._move3DSnap;
        this.CancelXaml3DMove();
        if (valid) {
            this.DispatchCommand("xaml_commit_3d_move",
                this.EncodePayloadPair("extra.gizmo3DToken", token) +
                this.EncodePayloadPair("propPath", "Translate" + this.Xaml3DMoveAxisName(axis)) +
                this.EncodePayloadPair("extra.projectedDistance", this.FloatToStr(projected)) +
                this.EncodePayloadPair("extra.snap3D", didSnap ? "1" : "0"));
        }
        return true;
    }

    public void RenderXaml3DMoveGizmo(DrawingContext dc, float zoom) {
        if (!this.CanDisplayXaml3DMove()) { return; }
        uint white = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
        uint muted = ParseUtil.PackArgb(240u, 121u, 130u, 147u);
        uint dark = ParseUtil.PackArgb(238u, 18u, 25u, 35u);
        if (this._move3DDragAxis >= 0 && this._move3DValid) {
            var lone = this._move3DFrozenAxis;
            float t = this._move3DDip;
            uint line = this.Xaml3DMoveInk(this._move3DDragAxis);
            for (int i = 0; i < 4; i += 1) {
                var a = this._move3DFrozenCorners[i];
                var b = this._move3DFrozenCorners[(i + 1) % 4];
                float aw = a.W + t * lone.DeltaW;
                float bw = b.W + t * lone.DeltaW;
                dc.DrawLine((a.X + t * lone.DeltaX) / aw, (a.Y + t * lone.DeltaY) / aw,
                    (b.X + t * lone.DeltaX) / bw, (b.Y + t * lone.DeltaY) / bw, line, 1.6f / zoom);
            }
        }
        for (int i = 0; i < 3; i += 1) {
            var axis = this._move3DAxes[i];
            if (axis.Speed < 0.001f) { continue; }
            float x = axis.X / axis.W;
            float y = axis.Y / axis.W;
            float length = this.Xaml3DMoveHandleLength(i) / zoom;
            float endX = x + axis.DirectionX * length;
            float endY = y + axis.DirectionY * length;
            bool active = this._move3DDragAxis == i;
            uint ink = axis.Editable ? this.Xaml3DMoveInk(i) : muted;
            float r = (active ? 10.0f : 8.5f) / zoom;
            dc.DrawLine(x, y, endX, endY, dark, 3.8f / zoom);
            dc.DrawLine(x, y, endX, endY, ink, 1.6f / zoom);
            dc.FillEllipse(endX, endY, r, r, active ? ink : dark, -1);
            dc.StrokeEllipse(endX, endY, r, r, ink, 1.25f / zoom);
            dc.DrawText(this.Xaml3DMoveAxisName(i), endX - r, endY - r, r * 2.0f, r * 2.0f, "", 9.0f / zoom,
                active ? dark : ink, HorizontalAlignment.Center, VerticalAlignment.Center);
            if (active && this._move3DValid) {
                string change = "Translate" + this.Xaml3DMoveAxisName(i) + ": " +
                    this.FloatToStr(axis.Value + this._move3DDip) + " DIP";
                float w = 130.0f / zoom;
                float h = 18.0f / zoom;
                float bx = endX - w * 0.5f;
                float by = endY - r - h - 4.0f / zoom;
                dc.FillRoundedRect(bx, by, w, h, 4.0f / zoom, 4.0f / zoom, dark, -1);
                dc.DrawText(change, bx, by, w, h, "", 10.0f / zoom, white,
                    HorizontalAlignment.Center, VerticalAlignment.Center);
            }
        }
    }
}
