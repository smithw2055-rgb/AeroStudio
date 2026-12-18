module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public int _xamlPathEditElem = -1;
    public string _xamlPathEditToken = "";
    public float[] _xamlPathEditXs;
    public float[] _xamlPathEditYs;
    public float[] _xamlPathCtrlXs;
    public float[] _xamlPathCtrlYs;
    public int[] _xamlPathCtrlAnchors;
    public int _xamlPathSelectedVertex = -1;
    public bool _xamlPathIsClosed = false;
    private int _xamlPathHoverSeg = -1;
    private float _xamlPathHoverT = 0.5f;
    private float _xamlPathHoverX = 0.0f;
    private float _xamlPathHoverY = 0.0f;
    public int _xamlPathDragIndex = -1;
    public bool _xamlPathDragIsControl = false;
    private int _xamlPathPendingDblClickVertex = -1;
    private string _xamlPathDragToken = "";
    private float _xamlPathDragStartX;
    private float _xamlPathDragStartY;
    private float _xamlPathDragDX;
    private float _xamlPathDragDY;
    private float _xamlPathDragZoom;
    private float _xamlPathDragPanX;
    private float _xamlPathDragPanY;
    private float _xamlPathMappedZoom = 1.0f;
    private float _xamlPathMappedPanX;
    private float _xamlPathMappedPanY;
    private bool _xamlPathMapRefreshPending;

    public void HostResetXamlPathVertexHandles(int elemId, string token) {
        this._xamlPathMapRefreshPending = false;
        bool elemChanged = (this._xamlPathEditElem != elemId);
        this._xamlPathEditElem = elemId;
        this._xamlPathEditToken = token == null ? "" : token;
        if (elemChanged) {
            this._xamlPathSelectedVertex = -1;
            this._xamlPathIsClosed = false;
        }
        this._xamlPathHoverSeg = -1;
        if (this._xamlPathDragIndex >= 0 && this._xamlPathDragToken != this._xamlPathEditToken) {
            this.CancelXamlPathVertexDrag();
        }
        this._xamlPathEditXs = new float[0];
        this._xamlPathEditYs = new float[0];
        this._xamlPathCtrlXs = new float[0];
        this._xamlPathCtrlYs = new float[0];
        this._xamlPathCtrlAnchors = new int[0];
    }

    public void HostSetXamlPathClosed(bool closed) {
        this._xamlPathIsClosed = closed;
        this.SyncXamlContextSubBar();
    }

    public void HostAddXamlPathVertexHandle(float artboardX, float artboardY) {
        this._xamlPathEditXs.Push(artboardX);
        this._xamlPathEditYs.Push(artboardY);
    }

    public void HostAddXamlPathControlHandle(float artboardX, float artboardY, int anchorIndex) {
        if (this._xamlPathCtrlXs == null) {
            this._xamlPathCtrlXs = new float[0];
            this._xamlPathCtrlYs = new float[0];
            this._xamlPathCtrlAnchors = new int[0];
        }
        this._xamlPathCtrlXs.Push(artboardX);
        this._xamlPathCtrlYs.Push(artboardY);
        this._xamlPathCtrlAnchors.Push(anchorIndex);
    }

    public bool IsSelectedPathEditable() {
        return !this._xamlLocaleRtl && this._xamlAdornerVisible &&
            this._xamlAdornerTag == "Path" && !this._xamlAdornerLocked &&
            this._xamlPathEditElem == this._xamlAdornerElemId &&
            this._xamlPathEditToken.Length > 0 && this._xamlPathEditXs != null && this._xamlPathEditXs.Length > 0;
    }

    public bool HasXamlPathVertexHandles() {
        return !this._xamlLocaleRtl && this._xamlActiveTool == "direct" && this._xamlAdornerVisible &&
            this._xamlAdornerTag == "Path" && !this._xamlAdornerLocked &&
            !this._xamlVsmRecording && !this._xamlSbScrubPreviewActive && !this._xamlInlinePreviewOn &&
            this._xamlPathEditElem == this._xamlAdornerElemId &&
            this._xamlPathEditToken.Length > 0 && this._xamlPathEditXs != null && this._xamlPathEditXs.Length > 0;
    }

    public void RequestXamlPathOp(string op, int vertexIdx, int segIdx, float t) {
        if (!this.HasXamlPathVertexHandles()) { return; }
        string payload = this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlPathEditElem)) +
            this.EncodePayloadPair("extra.pathToken", this._xamlPathEditToken) +
            this.EncodePayloadPair("extra.operation", op) +
            this.EncodePayloadPair("extra.vertexIndex", EditorMath.IntToStr(vertexIdx)) +
            this.EncodePayloadPair("extra.segmentIndex", EditorMath.IntToStr(segIdx)) +
            this.EncodePayloadPair("extra.t", this.FloatToStr(t));
        this.DispatchCommand("xaml_edit_path_geometry", payload);
    }

    public void RequestMakeXamlPathEditable() {
        if (this._xamlAdornerElemId < 0 || this._xamlAdornerTag != "Path") { return; }
        string payload = this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlAdornerElemId)) +
            this.EncodePayloadPair("extra.operation", "make_editable");
        this.DispatchCommand("xaml_edit_path_geometry", payload);
        this.SelectXamlModalTool("direct");
    }

    public bool HandleXamlPathEditKey(KeyEventArgs e) {
        if (e == null || !this.HasXamlPathVertexHandles()) { return false; }
        if ((e.Key == KeyCode.Delete || e.Key == KeyCode.Backspace) &&
            this._xamlPathSelectedVertex >= 0 && this._xamlPathSelectedVertex < this._xamlPathEditXs.Length &&
            this._xamlPathEditXs.Length > 2) {
            int delIdx = this._xamlPathSelectedVertex;
            this._xamlPathSelectedVertex = delIdx > 0 ? (delIdx - 1) : 0;
            this.RequestXamlPathOp("delete_vertex", delIdx, -1, 0.5f);
            return true;
        }
        if (e.Key == KeyCode.Enter) {
            this.SelectXamlModalTool("select");
            return true;
        }
        return false;
    }

    private bool HasXamlPathViewportTransform() {
        return Math.Absf(this._xamlArtboardZoom - 1.0f) >= 0.005f ||
            Math.Absf(this._xamlPanX) >= 0.2f || Math.Absf(this._xamlPanY) >= 0.2f;
    }

    public void OnXamlPathViewportApplied() {
        bool transformed = this.HasXamlPathViewportTransform();
        float zoom = transformed ? this._xamlArtboardZoom : 1.0f;
        float px = transformed ? this._xamlPanX : 0.0f;
        float py = transformed ? this._xamlPanY : 0.0f;
        if (zoom == this._xamlPathMappedZoom && px == this._xamlPathMappedPanX && py == this._xamlPathMappedPanY) { return; }
        this._xamlPathMappedZoom = zoom;
        this._xamlPathMappedPanX = px;
        this._xamlPathMappedPanY = py;
        this.CancelXamlPathVertexDrag();
        this._xamlPathEditToken = "";
        bool needDrawingRefresh = (this._xamlAdornerTag == "Path") ||
            (this._xamlActiveTool == "pen_draw") ||
            (this._xamlActiveTool == "gradient") ||
            (this._xamlPenTargetToken != null && this._xamlPenTargetToken.Length > 0) ||
            (this._xamlGradEditToken != null && this._xamlGradEditToken.Length > 0) ||
            (this._xamlGradCreateToken != null && this._xamlGradCreateToken.Length > 0);
        if (this._xamlGradDrag >= 0 || this._xamlGradAxisDrag != 0 || this._xamlGradCreateDrag) { this.CancelXamlGradientDrag(); }
        if (needDrawingRefresh && !this._xamlPathMapRefreshPending) {
            this._xamlPathMapRefreshPending = true;
            this.DispatchCommand("xaml_refresh_bounds", "");
        }
    }

    private int FindHoverPathSegment(float canvasX, float canvasY, float zm, float panX, float panY, ref float outT, ref float outArtX, ref float outArtY) {
        if (this._xamlPathEditXs == null || this._xamlPathEditXs.Length < 2) { return -1; }
        int n = this._xamlPathEditXs.Length;
        int totalSegs = this._xamlPathIsClosed ? n : (n - 1);
        float bestDist2 = 36.0f; // 6px screen threshold
        int bestSeg = -1;
        for (int s = 1; s <= totalSegs; s += 1) {
            int i0 = s - 1;
            int i1 = (s < n) ? s : 0;
            float ax = this._xamlPathEditXs[i0] * zm + panX;
            float ay = this._xamlPathEditYs[i0] * zm + panY;
            float bx = this._xamlPathEditXs[i1] * zm + panX;
            float by = this._xamlPathEditYs[i1] * zm + panY;
            float dx = bx - ax;
            float dy = by - ay;
            float len2 = dx * dx + dy * dy;
            if (len2 < 144.0f) { continue; }
            float t = ((canvasX - ax) * dx + (canvasY - ay) * dy) / len2;
            if (t < 0.12f || t > 0.88f) { continue; }
            float px = ax + dx * t;
            float py = ay + dy * t;
            float d2 = (canvasX - px) * (canvasX - px) + (canvasY - py) * (canvasY - py);
            if (d2 < bestDist2) {
                bestDist2 = d2;
                bestSeg = s;
                outT = t;
                outArtX = this._xamlPathEditXs[i0] + (this._xamlPathEditXs[i1] - this._xamlPathEditXs[i0]) * t;
                outArtY = this._xamlPathEditYs[i0] + (this._xamlPathEditYs[i1] - this._xamlPathEditYs[i0]) * t;
            }
        }
        return bestSeg;
    }

    public void HoverXamlPathSegment(float canvasX, float canvasY) {
        if (!this.HasXamlPathVertexHandles() || this._xamlPathDragIndex >= 0) {
            if (this._xamlPathHoverSeg >= 0) {
                this._xamlPathHoverSeg = -1;
                if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
            }
            return;
        }
        float zm = this.HasXamlPathViewportTransform() ? this._xamlArtboardZoom : 1.0f;
        float panX = this.HasXamlPathViewportTransform() ? this._xamlPanX : 0.0f;
        float panY = this.HasXamlPathViewportTransform() ? this._xamlPanY : 0.0f;
        // Skip segment highlight when directly over an anchor or control handle.
        for (int i = 0; i < this._xamlPathEditXs.Length; i += 1) {
            float dx = canvasX - (this._xamlPathEditXs[i] * zm + panX);
            float dy = canvasY - (this._xamlPathEditYs[i] * zm + panY);
            if (dx * dx + dy * dy <= 49.0f) {
                if (this._xamlPathHoverSeg >= 0) { this._xamlPathHoverSeg = -1; this.XamlAdornerCanvas.InvalidateDraw(); }
                return;
            }
        }
        float t = 0.5f; float hx = 0.0f; float hy = 0.0f;
        int seg = this.FindHoverPathSegment(canvasX, canvasY, zm, panX, panY, ref t, ref hx, ref hy);
        if (seg != this._xamlPathHoverSeg || (seg >= 0 && (Math.Absf(hx - this._xamlPathHoverX) > 1.0f || Math.Absf(hy - this._xamlPathHoverY) > 1.0f))) {
            this._xamlPathHoverSeg = seg;
            this._xamlPathHoverT = t;
            this._xamlPathHoverX = hx;
            this._xamlPathHoverY = hy;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
        }
    }

    public bool BeginXamlPathVertexDrag(float canvasX, float canvasY, int clickCount) {
        if (this._xamlPathDragIndex >= 0) { this.CancelXamlPathVertexDrag(); }
        if (!this.HasXamlPathVertexHandles() || this.XamlAdornerCanvas == null) { return false; }
        float zm = this.HasXamlPathViewportTransform() ? this._xamlArtboardZoom : 1.0f;
        float panX = this.HasXamlPathViewportTransform() ? this._xamlPanX : 0.0f;
        float panY = this.HasXamlPathViewportTransform() ? this._xamlPanY : 0.0f;
        int hit = -1;
        bool hitIsCtrl = false;
        float best = 36.0f;
        bool tie = false;
        // Anchor vertices take priority over control handles when coinciding.
        for (int i = 0; i < this._xamlPathEditXs.Length; i += 1) {
            float dx = canvasX - (this._xamlPathEditXs[i] * zm + panX);
            float dy = canvasY - (this._xamlPathEditYs[i] * zm + panY);
            float d = dx * dx + dy * dy;
            if (d < best - 0.01f) { hit = i; hitIsCtrl = false; best = d; tie = false; }
            else if (hit >= 0 && Math.Absf(d - best) < 0.01f) { tie = true; }
        }
        if (hit < 0 && this._xamlPathCtrlXs != null) {
            for (int ci = 0; ci < this._xamlPathCtrlXs.Length; ci += 1) {
                float dx = canvasX - (this._xamlPathCtrlXs[ci] * zm + panX);
                float dy = canvasY - (this._xamlPathCtrlYs[ci] * zm + panY);
                float d = dx * dx + dy * dy;
                if (d < best - 0.01f) { hit = ci; hitIsCtrl = true; best = d; tie = false; }
                else if (hit >= 0 && Math.Absf(d - best) < 0.01f) { tie = true; }
            }
        }
        if (hit < 0 || tie) {
            // Click directly on a segment to insert a new vertex (Blend / Noesis / Figma workflow).
            float segT = 0.5f; float hx = 0.0f; float hy = 0.0f;
            int seg = this.FindHoverPathSegment(canvasX, canvasY, zm, panX, panY, ref segT, ref hx, ref hy);
            if (seg >= 1) {
                this._xamlPathHoverSeg = -1;
                this._xamlPathSelectedVertex = seg;
                this.RequestXamlPathOp("insert_vertex", -1, seg, segT);
                return true;
            }
            return false;
        }
        if (!hitIsCtrl) {
            this._xamlPathSelectedVertex = hit;
            this.SyncXamlContextSubBar();
        }
        this._xamlPathPendingDblClickVertex = (!hitIsCtrl && clickCount >= 2) ? hit : -1;
        this._xamlPathDragIndex = hit;
        this._xamlPathDragIsControl = hitIsCtrl;
        this._xamlPathDragToken = this._xamlPathEditToken;
        this._xamlPathDragStartX = canvasX;
        this._xamlPathDragStartY = canvasY;
        this._xamlPathDragZoom = zm;
        this._xamlPathDragPanX = panX;
        this._xamlPathDragPanY = panY;
        this._xamlPathDragDX = 0.0f;
        this._xamlPathDragDY = 0.0f;
        this.XamlAdornerCanvas.CaptureMouse();
        this.XamlAdornerCanvas.InvalidateDraw();
        return true;
    }

    public bool UpdateXamlPathVertexDrag(float canvasX, float canvasY) {
        if (this._xamlPathDragIndex < 0) { return false; }
        bool mapped = this.HasXamlPathViewportTransform();
        float zm = mapped ? this._xamlArtboardZoom : 1.0f;
        float px = mapped ? this._xamlPanX : 0.0f;
        float py = mapped ? this._xamlPanY : 0.0f;
        if (!this.HasXamlPathVertexHandles() || this._xamlPathEditToken != this._xamlPathDragToken ||
            zm != this._xamlPathDragZoom || px != this._xamlPathDragPanX || py != this._xamlPathDragPanY) {
            this.CancelXamlPathVertexDrag();
            return true;
        }
        this._xamlPathDragDX = (canvasX - this._xamlPathDragStartX) / zm;
        this._xamlPathDragDY = (canvasY - this._xamlPathDragStartY) / zm;
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
        return true;
    }

    // Encode any practical pointer delta exactly as its binary32 mantissa/exponent.
    private string EncodeXamlPathDelta(string axis, float value) {
        int exponent = 0;
        float mantissa = Math.Absf(value);
        if (mantissa > 0.0f) {
            while (mantissa < 8388608.0f && exponent > -150) {
                mantissa *= 2.0f;
                exponent -= 1;
            }
            while (mantissa >= 16777216.0f && exponent < 0) {
                mantissa *= 0.5f;
                exponent += 1;
            }
        }
        int count = (int)mantissa;
        if (value < 0.0f) { count = -count; }
        return this.EncodePayloadPair("extra.d" + axis + "Mantissa", EditorMath.IntToStr(count)) +
            this.EncodePayloadPair("extra.d" + axis + "Exponent", EditorMath.IntToStr(exponent));
    }

    public bool FinishXamlPathVertexDrag(float canvasX, float canvasY) {
        if (!this.UpdateXamlPathVertexDrag(canvasX, canvasY)) { return false; }
        if (this._xamlPathDragIndex < 0) { return true; }
        float dx = this._xamlPathDragDX;
        float dy = this._xamlPathDragDY;
        float screenDx = canvasX - this._xamlPathDragStartX;
        float screenDy = canvasY - this._xamlPathDragStartY;
        if (screenDx * screenDx + screenDy * screenDy >= 1.0f && ParseUtil.IsFinite(dx) && ParseUtil.IsFinite(dy)
            && Math.Absf(dx) <= 100000.0f && Math.Absf(dy) <= 100000.0f) {
            string idxPair = this._xamlPathDragIsControl
                ? this.EncodePayloadPair("extra.controlIndex", EditorMath.IntToStr(this._xamlPathDragIndex))
                : this.EncodePayloadPair("extra.vertexIndex", EditorMath.IntToStr(this._xamlPathDragIndex));
            string payload = this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlPathEditElem)) +
                idxPair +
                this.EncodePayloadPair("extra.pathToken", this._xamlPathDragToken) +
                this.EncodeXamlPathDelta("x", dx) + this.EncodeXamlPathDelta("y", dy);
            this.DispatchCommand("xaml_move_path_vertex", payload);
        } else if (this._xamlPathPendingDblClickVertex >= 0) {
            int dblIdx = this._xamlPathPendingDblClickVertex;
            this.CancelXamlPathVertexDrag();
            this.RequestXamlPathOp("toggle_smooth", dblIdx, -1, 0.5f);
            return true;
        }
        this.CancelXamlPathVertexDrag();
        return true;
    }

    public void CancelXamlPathVertexDrag() {
        this._xamlPathPendingDblClickVertex = -1;
        if (this._xamlPathDragIndex < 0) { return; }
        this._xamlPathDragIndex = -1;
        this._xamlPathDragIsControl = false;
        this._xamlPathDragToken = "";
        this._xamlPathDragDX = 0.0f;
        this._xamlPathDragDY = 0.0f;
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.ReleaseMouseCapture();
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void DrawXamlPathVertexHandles(DrawingContext dc, float zoom) {
        if (!this.HasXamlPathVertexHandles()) { return; }
        float radius = 3.8f / zoom;
        float ctrlR = 3.1f / zoom;
        uint fill = ParseUtil.PackArgb(255u, 28u, 32u, 39u);
        uint border = ParseUtil.PackArgb(255u, 86u, 219u, 255u);
        uint selRing = ParseUtil.PackArgb(255u, 250u, 204u, 21u);
        uint addCol = ParseUtil.PackArgb(255u, 52u, 211u, 153u);
        uint ctrlLine = ParseUtil.PackArgb(185u, 125u, 211u, 252u);
        uint ctrlFill = ParseUtil.PackArgb(255u, 168u, 85u, 247u);
        uint white = ParseUtil.PackArgb(255u, 245u, 248u, 255u);
        // Hover preview dot on a path segment indicating click-to-insert vertex.
        if (this._xamlPathHoverSeg >= 1 && this._xamlPathDragIndex < 0) {
            float pr = 4.2f / zoom;
            dc.FillEllipse(this._xamlPathHoverX, this._xamlPathHoverY, pr, pr, addCol, -1);
            dc.StrokeEllipse(this._xamlPathHoverX, this._xamlPathHoverY, pr, pr, white, 1.2f / zoom);
        }
        // Draw Bézier control handles and tangent arms underneath anchor squares.
        if (this._xamlPathCtrlXs != null) {
            for (int ci = 0; ci < this._xamlPathCtrlXs.Length; ci += 1) {
                bool dragC = this._xamlPathDragIsControl && ci == this._xamlPathDragIndex;
                float cx = this._xamlPathCtrlXs[ci] + (dragC ? this._xamlPathDragDX : 0.0f);
                float cy = this._xamlPathCtrlYs[ci] + (dragC ? this._xamlPathDragDY : 0.0f);
                int ai = (this._xamlPathCtrlAnchors != null && ci < this._xamlPathCtrlAnchors.Length) ? this._xamlPathCtrlAnchors[ci] : -1;
                if (ai >= 0 && ai < this._xamlPathEditXs.Length) {
                    bool dragA = !this._xamlPathDragIsControl && ai == this._xamlPathDragIndex;
                    float ax = this._xamlPathEditXs[ai] + (dragA ? this._xamlPathDragDX : 0.0f);
                    float ay = this._xamlPathEditYs[ai] + (dragA ? this._xamlPathDragDY : 0.0f);
                    dc.DrawLine(ax, ay, cx, cy, ctrlLine, 1.0f / zoom);
                }
                dc.FillEllipse(cx, cy, ctrlR, ctrlR, dragC ? white : ctrlFill, -1);
                dc.StrokeEllipse(cx, cy, ctrlR, ctrlR, border, 1.1f / zoom);
            }
        }
        // Draw anchor vertices as crisp Blend/Noesis squares (highlighted ring for selected vertex).
        for (int i = 0; i < this._xamlPathEditXs.Length; i += 1) {
            bool dragging = !this._xamlPathDragIsControl && i == this._xamlPathDragIndex;
            bool selected = i == this._xamlPathSelectedVertex;
            float x = this._xamlPathEditXs[i] + (dragging ? this._xamlPathDragDX : 0.0f);
            float y = this._xamlPathEditYs[i] + (dragging ? this._xamlPathDragDY : 0.0f);
            if (selected) {
                dc.StrokeRect(x - radius * 1.6f, y - radius * 1.6f, radius * 3.2f, radius * 3.2f, selRing, 1.3f / zoom);
            }
            dc.FillRect(x - radius, y - radius, radius * 2.0f, radius * 2.0f, (dragging || selected) ? border : fill, -1);
            dc.StrokeRect(x - radius, y - radius, radius * 2.0f, radius * 2.0f, selected ? white : border, 1.2f / zoom);
        }
    }
}
