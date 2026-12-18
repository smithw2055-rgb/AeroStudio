module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public string _xamlPenTargetToken = "";
    public int _xamlPenTargetElemId = -1;
    public string _xamlPenTargetTag = "";
    public float _xamlPenTargetX;
    public float _xamlPenTargetY;
    public float _xamlPenTargetW;
    public float _xamlPenTargetH;
    public float[] _xamlPenXs;
    public float[] _xamlPenYs;
    public float[] _xamlPenInXs;
    public float[] _xamlPenInYs;
    public float[] _xamlPenOutXs;
    public float[] _xamlPenOutYs;
    private float _xamlPenHoverX;
    private float _xamlPenHoverY;
    private bool _xamlPenHoverClose = false;
    private bool _xamlPenHandleDrag = false;
    private bool _xamlPenClosingDrag = false;

    public string _xamlGradEditToken = "";
    public int _xamlGradEditElem = -1;
    public float _xamlGradEditX0;
    public float _xamlGradEditY0;
    public float _xamlGradEditX1;
    public float _xamlGradEditY1;
    public float[] _xamlGradOffsets;
    public uint[] _xamlGradColors;
    public int _xamlGradPicked = -1;
    public int _xamlGradDrag = -1;
    public int _xamlGradAxisDrag = 0; // 0=none, 1=start, 2=end
    private float _xamlGradAxisLiveX;
    private float _xamlGradAxisLiveY;
    private float _xamlGradDragX;
    private float _xamlGradDragY;
    private float _xamlGradDragOffset;
    public string _xamlGradCreateToken = "";
    public int _xamlGradCreateElem = -1;
    public float _xamlGradCreateX;
    public float _xamlGradCreateY;
    public float _xamlGradCreateW;
    public float _xamlGradCreateH;
    private bool _xamlGradCreateDrag = false;
    private float _xamlGradCreateX0;
    private float _xamlGradCreateY0;
    private float _xamlGradCreateX1;
    private float _xamlGradCreateY1;

    public void HostSetXamlPenTarget(string token, float x, float y, float w, float h, int elemId, string tagName) {
        string next = token == null ? "" : token;
        string nextTag = tagName == null ? "" : tagName;
        bool hadDraft = this._xamlPenXs != null && this._xamlPenXs.Length > 0;
        // Preserve in-progress Pen draft across zoom/pan/resize token refreshes as long as the document target remains valid.
        if (hadDraft && (next.Length == 0 || (this._xamlPenTargetElemId >= 0 && elemId != this._xamlPenTargetElemId))) {
            this.CancelXamlPenDraft();
        }
        this._xamlPenTargetToken = next;
        this._xamlPenTargetElemId = elemId;
        this._xamlPenTargetTag = nextTag;
        this._xamlPenTargetX = x; this._xamlPenTargetY = y;
        this._xamlPenTargetW = w; this._xamlPenTargetH = h;
        this.SyncXamlContextSubBar();
    }

    public void HostSetXamlGradientTarget(int elem, string token, float x0, float y0, float x1, float y1) {
        string next = token == null ? "" : token;
        if (next != this._xamlGradEditToken) {
            this.CancelXamlGradientDrag();
            this._xamlGradPicked = -1;
        }
        this._xamlGradEditToken = next;
        this._xamlGradEditElem = elem;
        this._xamlGradEditX0 = x0; this._xamlGradEditY0 = y0;
        this._xamlGradEditX1 = x1; this._xamlGradEditY1 = y1;
        this._xamlGradOffsets = new float[0];
        this._xamlGradColors = new uint[0];
        this.SyncXamlContextSubBar();
    }

    public void HostAddXamlGradientStop(float offset, int a, int r, int g, int b) {
        this._xamlGradOffsets.Push(offset);
        this._xamlGradColors.Push(ParseUtil.PackArgb((uint)a, (uint)r, (uint)g, (uint)b));
    }

    public void HostSetXamlGradientCreateTarget(int elem, string token, float x, float y, float w, float h) {
        string next = token == null ? "" : token;
        if (next != this._xamlGradCreateToken) { this.CancelXamlGradientDrag(); }
        this._xamlGradCreateToken = next;
        this._xamlGradCreateElem = elem;
        this._xamlGradCreateX = x; this._xamlGradCreateY = y;
        this._xamlGradCreateW = w; this._xamlGradCreateH = h;
        this.SyncXamlContextSubBar();
    }

    public void ApplyPresetXamlCanvasGradient(int dir) {
        if (this._xamlGradCreateToken == null || this._xamlGradCreateToken.Length == 0 ||
            this._xamlGradCreateElem < 0 || this._xamlGradCreateW < 8.0f || this._xamlGradCreateH < 8.0f) { return; }
        float x0 = this._xamlGradCreateX;
        float y0 = this._xamlGradCreateY + this._xamlGradCreateH * 0.5f;
        float x1 = this._xamlGradCreateX + this._xamlGradCreateW;
        float y1 = y0;
        if (dir == 1) {
            x0 = this._xamlGradCreateX + this._xamlGradCreateW * 0.5f;
            y0 = this._xamlGradCreateY;
            x1 = x0;
            y1 = this._xamlGradCreateY + this._xamlGradCreateH;
        } else if (dir == 2) {
            x0 = this._xamlGradCreateX;
            y0 = this._xamlGradCreateY;
            x1 = this._xamlGradCreateX + this._xamlGradCreateW;
            y1 = this._xamlGradCreateY + this._xamlGradCreateH;
        }
        string payload = this.EncodePayloadPair("extra.drawingToken", this._xamlGradCreateToken) +
            this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlGradCreateElem)) +
            this.EncodePayloadPair("extra.x0", this.FloatToStr(x0)) +
            this.EncodePayloadPair("extra.y0", this.FloatToStr(y0)) +
            this.EncodePayloadPair("extra.x1", this.FloatToStr(x1)) +
            this.EncodePayloadPair("extra.y1", this.FloatToStr(y1));
        this.DispatchCommand("xaml_create_canvas_gradient", payload);
    }

    public void CancelXamlPenDraft() {
        bool wasDragging = this._xamlPenHandleDrag || this._xamlPenClosingDrag;
        this._xamlPenHandleDrag = false;
        this._xamlPenClosingDrag = false;
        this._xamlPenHoverClose = false;
        if (wasDragging && this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.ReleaseMouseCapture();
        }
        if (this._xamlPenXs == null || this._xamlPenXs.Length == 0) { return; }
        this._xamlPenXs = new float[0];
        this._xamlPenYs = new float[0];
        this._xamlPenInXs = new float[0];
        this._xamlPenInYs = new float[0];
        this._xamlPenOutXs = new float[0];
        this._xamlPenOutYs = new float[0];
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
        this.SyncXamlContextSubBar();
    }

    public bool UndoLastXamlPenAnchor() {
        if (this._xamlPenXs == null || this._xamlPenXs.Length == 0) { return false; }
        int keep = this._xamlPenXs.Length - 1;
        if (keep <= 0) {
            this.CancelXamlPenDraft();
            return true;
        }
        float[] nx = new float[0]; float[] ny = new float[0];
        float[] nix = new float[0]; float[] niy = new float[0];
        float[] nox = new float[0]; float[] noy = new float[0];
        for (int i = 0; i < keep; i += 1) {
            nx.Push(this._xamlPenXs[i]); ny.Push(this._xamlPenYs[i]);
            nix.Push(this._xamlPenInXs[i]); niy.Push(this._xamlPenInYs[i]);
            nox.Push(this._xamlPenOutXs[i]); noy.Push(this._xamlPenOutYs[i]);
        }
        this._xamlPenXs = nx; this._xamlPenYs = ny;
        this._xamlPenInXs = nix; this._xamlPenInYs = niy;
        this._xamlPenOutXs = nox; this._xamlPenOutYs = noy;
        this._xamlPenHandleDrag = false;
        this._xamlPenClosingDrag = false;
        if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.InvalidateDraw(); }
        this.SyncXamlContextSubBar();
        return true;
    }

    public void CancelXamlGradientDrag() {
        if (this._xamlGradDrag < 0 && this._xamlGradAxisDrag == 0 && !this._xamlGradCreateDrag) { return; }
        this._xamlGradDrag = -1;
        this._xamlGradAxisDrag = 0;
        this._xamlGradCreateDrag = false;
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.ReleaseMouseCapture();
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public bool XamlDrawingUiAvailable() {
        return !this._xamlLocaleRtl && !this._xamlInlinePreviewOn && !this._xamlVsmRecording &&
            !this._xamlSbScrubPreviewActive && !this._isPlayMode;
    }

    public bool XamlGradientHandlesAvailable() {
        return this.XamlDrawingUiAvailable() && this._xamlGradEditToken != null && this._xamlGradEditToken.Length > 0 &&
            this._xamlGradOffsets != null && this._xamlGradOffsets.Length >= 2;
    }

    private bool XamlPenHasBezierHandles() {
        if (this._xamlPenXs == null || this._xamlPenInXs == null || this._xamlPenOutXs == null) { return false; }
        for (int i = 0; i < this._xamlPenXs.Length; i += 1) {
            if (Math.Absf(this._xamlPenInXs[i] - this._xamlPenXs[i]) > 0.25f ||
                Math.Absf(this._xamlPenInYs[i] - this._xamlPenYs[i]) > 0.25f ||
                Math.Absf(this._xamlPenOutXs[i] - this._xamlPenXs[i]) > 0.25f ||
                Math.Absf(this._xamlPenOutYs[i] - this._xamlPenYs[i]) > 0.25f) {
                return true;
            }
        }
        return false;
    }

    public void CommitXamlPenDraft(bool closedPath) {
        int minPts = (closedPath && !this.XamlPenHasBezierHandles()) ? 3 : 2;
        if (this._xamlPenXs == null || this._xamlPenXs.Length < minPts ||
            !this.XamlDrawingUiAvailable() || this._xamlPenTargetToken == null || this._xamlPenTargetToken.Length == 0) { return; }
        string points = "";
        for (int i = 0; i < this._xamlPenXs.Length; i += 1) {
            if (i > 0) { points += ";"; }
            float ax = this._xamlPenXs[i];
            float ay = this._xamlPenYs[i];
            float ix = (this._xamlPenInXs != null && i < this._xamlPenInXs.Length) ? this._xamlPenInXs[i] : ax;
            float iy = (this._xamlPenInYs != null && i < this._xamlPenInYs.Length) ? this._xamlPenInYs[i] : ay;
            float ox = (this._xamlPenOutXs != null && i < this._xamlPenOutXs.Length) ? this._xamlPenOutXs[i] : ax;
            float oy = (this._xamlPenOutYs != null && i < this._xamlPenOutYs.Length) ? this._xamlPenOutYs[i] : ay;
            bool curved = Math.Absf(ix - ax) > 0.25f || Math.Absf(iy - ay) > 0.25f ||
                          Math.Absf(ox - ax) > 0.25f || Math.Absf(oy - ay) > 0.25f;
            if (curved) {
                points += this.FloatToStr(ax) + "," + this.FloatToStr(ay) + "," +
                          this.FloatToStr(ix) + "," + this.FloatToStr(iy) + "," +
                          this.FloatToStr(ox) + "," + this.FloatToStr(oy);
            } else {
                points += this.FloatToStr(ax) + "," + this.FloatToStr(ay);
            }
        }
        string payload = this.EncodePayloadPair("textPayload", points) +
            this.EncodePayloadPair("extra.drawingToken", this._xamlPenTargetToken) +
            this.EncodePayloadPair("extra.close", closedPath ? "1" : "0");
        this.CancelXamlPenDraft();
        this.DispatchCommand("xaml_pen_add_path", payload);
    }

    public bool HandleXamlPenRightClick() {
        if (this._xamlActiveTool != "pen_draw" || this._xamlPenXs == null || this._xamlPenXs.Length == 0) { return false; }
        if (this._xamlPenXs.Length >= 2) {
            this.CommitXamlPenDraft(false);
        } else {
            this.CancelXamlPenDraft();
        }
        return true;
    }

    public bool HandleXamlDrawingKey(KeyEventArgs e) {
        if (e.Key == KeyCode.Escape &&
            (this._xamlGradDrag >= 0 || this._xamlGradAxisDrag != 0 || this._xamlGradCreateDrag || (this._xamlPenXs != null && this._xamlPenXs.Length > 0))) {
            this.CancelXamlPenDraft(); this.CancelXamlGradientDrag(); return true;
        }
        if (this._xamlActiveTool == "pen_draw") {
            if (e.Key == KeyCode.Enter) {
                this.CommitXamlPenDraft(false); return true;
            }
            if ((e.Key == KeyCode.Backspace || e.Key == KeyCode.Delete) && this._xamlPenXs != null && this._xamlPenXs.Length > 0) {
                return this.UndoLastXamlPenAnchor();
            }
        }
        if (this._xamlActiveTool == "gradient" && e.Key == KeyCode.Delete) {
            if (this._xamlGradPicked >= 0 && this.XamlGradientHandlesAvailable()) {
                this.RequestXamlGradientStop("remove", this._xamlGradPicked, 0.0f, 0.0f);
            }
            return true;
        }
        return false;
    }

    public void RequestXamlGradientStop(string action, int index, float x, float y) {
        if (!this.XamlGradientHandlesAvailable()) { return; }
        string payload = this.EncodePayloadPair("extra.drawingToken", this._xamlGradEditToken) +
            this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlGradEditElem)) +
            this.EncodePayloadPair("extra.action", action) + this.EncodePayloadPair("extra.stopIndex", EditorMath.IntToStr(index)) +
            this.EncodePayloadPair("extra.x", this.FloatToStr(x)) + this.EncodePayloadPair("extra.y", this.FloatToStr(y));
        this.DispatchCommand("xaml_edit_gradient_stop", payload);
    }

    public float XamlGradientAxisOffset(float x, float y) {
        float dx = this._xamlGradEditX1 - this._xamlGradEditX0;
        float dy = this._xamlGradEditY1 - this._xamlGradEditY0;
        return ((x - this._xamlGradEditX0) * dx + (y - this._xamlGradEditY0) * dy) / (dx * dx + dy * dy);
    }

    public bool BeginXamlDrawingPointer(float x, float y, float zoom, bool shiftDown, bool altDown, int clickCount) {
        if (this._xamlActiveTool != "pen_draw" && this._xamlActiveTool != "gradient") { return false; }
        if (!this.XamlDrawingUiAvailable()) { return true; }
        if (this._xamlActiveTool == "pen_draw") {
            if (this._xamlPenTargetToken == null || this._xamlPenTargetToken.Length == 0) {
                this.HostShowToast("warning", this.LocText("TipXamlPenTarget", "Pen needs an unlocked, untransformed Canvas or Grid container."));
                return true;
            }
            float stageW = this.GetEffectiveXamlStageWidth();
            float stageH = this.GetEffectiveXamlStageHeight();
            bool inTarget = x >= this._xamlPenTargetX + 2.0f && y >= this._xamlPenTargetY + 2.0f &&
                            x <= this._xamlPenTargetX + this._xamlPenTargetW - 2.0f &&
                            y <= this._xamlPenTargetY + this._xamlPenTargetH - 2.0f;
            bool inArtboard = x >= 2.0f && y >= 2.0f && x <= stageW - 2.0f && y <= stageH - 2.0f;
            if (!inTarget && !inArtboard) { return true; }

            if (this._xamlPenXs != null && this._xamlPenXs.Length > 0) {
                int count = this._xamlPenXs.Length;
                // Double-click finishes open path (Blend / Noesis Studio muscle memory)
                if (clickCount >= 2 && count >= 2) {
                    this.CommitXamlPenDraft(false);
                    return true;
                }
                float fx = (x - this._xamlPenXs[0]) * zoom;
                float fy = (y - this._xamlPenYs[0]) * zoom;
                int minClose = this.XamlPenHasBezierHandles() ? 2 : 3;
                if (count >= minClose && fx * fx + fy * fy <= 64.0f) {
                    // Allow drag-on-first-anchor to shape closing curve handles; release commits closed path.
                    this._xamlPenClosingDrag = true;
                    this._xamlPenHoverX = this._xamlPenXs[0];
                    this._xamlPenHoverY = this._xamlPenYs[0];
                    this.XamlAdornerCanvas.CaptureMouse();
                    this.XamlAdornerCanvas.InvalidateDraw();
                    return true;
                }
                float dx = (x - this._xamlPenXs[count - 1]) * zoom;
                float dy = (y - this._xamlPenYs[count - 1]) * zoom;
                if (dx * dx + dy * dy < 4.0f || count >= 128) { return true; }
            } else {
                this._xamlPenXs = new float[0]; this._xamlPenYs = new float[0];
                this._xamlPenInXs = new float[0]; this._xamlPenInYs = new float[0];
                this._xamlPenOutXs = new float[0]; this._xamlPenOutYs = new float[0];
            }
            this._xamlPenXs.Push(x); this._xamlPenYs.Push(y);
            this._xamlPenInXs.Push(x); this._xamlPenInYs.Push(y);
            this._xamlPenOutXs.Push(x); this._xamlPenOutYs.Push(y);
            this._xamlPenHoverX = x; this._xamlPenHoverY = y;
            this._xamlPenHandleDrag = true;
            this.XamlAdornerCanvas.CaptureMouse();
            this.XamlAdornerCanvas.InvalidateDraw();
            this.SyncXamlContextSubBar();
            return true;
        }

        if (this.XamlGradientHandlesAvailable()) {
            // Shift+Click near StartPoint or EndPoint drags the gradient axis handle directly.
            if (shiftDown) {
                float d0x = (x - this._xamlGradEditX0) * zoom;
                float d0y = (y - this._xamlGradEditY0) * zoom;
                float d1x = (x - this._xamlGradEditX1) * zoom;
                float d1y = (y - this._xamlGradEditY1) * zoom;
                if (d0x * d0x + d0y * d0y <= 100.0f) {
                    this._xamlGradAxisDrag = 1;
                    this._xamlGradAxisLiveX = x; this._xamlGradAxisLiveY = y;
                    this._xamlGradDragX = x; this._xamlGradDragY = y;
                    this.XamlAdornerCanvas.CaptureMouse();
                    this.XamlAdornerCanvas.InvalidateDraw();
                    return true;
                }
                if (d1x * d1x + d1y * d1y <= 100.0f) {
                    this._xamlGradAxisDrag = 2;
                    this._xamlGradAxisLiveX = x; this._xamlGradAxisLiveY = y;
                    this._xamlGradDragX = x; this._xamlGradDragY = y;
                    this.XamlAdornerCanvas.CaptureMouse();
                    this.XamlAdornerCanvas.InvalidateDraw();
                    return true;
                }
            }
            float ax = this._xamlGradEditX1 - this._xamlGradEditX0;
            float ay = this._xamlGradEditY1 - this._xamlGradEditY0;
            float t = Math.Clampf(this.XamlGradientAxisOffset(x, y), 0.0f, 1.0f);
            int hit = -1;
            float best = 49.0f;
            bool tie = false;
            for (int i = 0; i < this._xamlGradOffsets.Length; i += 1) {
                float dx = (x - (this._xamlGradEditX0 + this._xamlGradOffsets[i] * ax)) * zoom;
                float dy = (y - (this._xamlGradEditY0 + this._xamlGradOffsets[i] * ay)) * zoom;
                float d = dx * dx + dy * dy;
                if (d < best - 0.01f) { best = d; hit = i; tie = false; }
                else if (hit >= 0 && Math.Absf(d - best) < 0.01f) { tie = true; }
            }
            if (tie) { return true; }
            if (hit >= 0) {
                this._xamlGradPicked = hit; this._xamlGradDrag = hit;
                this._xamlGradDragX = x; this._xamlGradDragY = y;
                this._xamlGradDragOffset = this._xamlGradOffsets[hit];
                this.SyncXamlContextSubBar();
                this.XamlAdornerCanvas.CaptureMouse();
                this.XamlAdornerCanvas.InvalidateDraw();
                return true;
            }
            // Also allow dragging StartPoint/EndPoint squares directly when no stop sits on top of them.
            float e0x = (x - this._xamlGradEditX0) * zoom;
            float e0y = (y - this._xamlGradEditY0) * zoom;
            float e1x = (x - this._xamlGradEditX1) * zoom;
            float e1y = (y - this._xamlGradEditY1) * zoom;
            if (e0x * e0x + e0y * e0y <= 81.0f) {
                this._xamlGradAxisDrag = 1;
                this._xamlGradAxisLiveX = x; this._xamlGradAxisLiveY = y;
                this._xamlGradDragX = x; this._xamlGradDragY = y;
                this.XamlAdornerCanvas.CaptureMouse();
                this.XamlAdornerCanvas.InvalidateDraw();
                return true;
            }
            if (e1x * e1x + e1y * e1y <= 81.0f) {
                this._xamlGradAxisDrag = 2;
                this._xamlGradAxisLiveX = x; this._xamlGradAxisLiveY = y;
                this._xamlGradDragX = x; this._xamlGradDragY = y;
                this.XamlAdornerCanvas.CaptureMouse();
                this.XamlAdornerCanvas.InvalidateDraw();
                return true;
            }
            float dx = (x - (this._xamlGradEditX0 + t * ax)) * zoom;
            float dy = (y - (this._xamlGradEditY0 + t * ay)) * zoom;
            if (dx * dx + dy * dy <= 25.0f) {
                this.RequestXamlGradientStop("add", -1, this._xamlGradEditX0 + t * ax, this._xamlGradEditY0 + t * ay);
                return true;
            }
        }
        // Blend / Noesis workflow: dragging inside a solid-filled Border / Rectangle / Ellipse creates a new LinearGradientBrush.
        if (this._xamlGradCreateToken != null && this._xamlGradCreateToken.Length > 0 &&
            x >= this._xamlGradCreateX && y >= this._xamlGradCreateY &&
            x <= this._xamlGradCreateX + this._xamlGradCreateW && y <= this._xamlGradCreateY + this._xamlGradCreateH) {
            this._xamlGradCreateDrag = true;
            this._xamlGradCreateX0 = x; this._xamlGradCreateY0 = y;
            this._xamlGradCreateX1 = x; this._xamlGradCreateY1 = y;
            this.XamlAdornerCanvas.CaptureMouse();
            this.XamlAdornerCanvas.InvalidateDraw();
            return true;
        }
        string pick = this.EncodePayloadPair("xamlClickX", this.FloatToStr(x)) +
            this.EncodePayloadPair("xamlClickY", this.FloatToStr(y)) + this.EncodePayloadPair("extra.directLeaf", "1");
        this.DispatchCommand("xaml_canvas_click", pick);
        return true;
    }

    public void MoveXamlDrawingPointer(float x, float y, float zoom, bool altDown) {
        if (this.XamlAdornerCanvas == null || !this.XamlDrawingUiAvailable()) { return; }
        if (this._xamlActiveTool == "pen_draw") {
            this._xamlPenHoverX = x; this._xamlPenHoverY = y;
            if (this._xamlPenClosingDrag && this._xamlPenXs != null && this._xamlPenXs.Length >= 2) {
                float ax = this._xamlPenXs[0];
                float ay = this._xamlPenYs[0];
                float dx = x - ax;
                float dy = y - ay;
                if ((dx * dx + dy * dy) * zoom * zoom >= 9.0f) {
                    this._xamlPenOutXs[0] = x;
                    this._xamlPenOutYs[0] = y;
                    if (!altDown) {
                        this._xamlPenInXs[0] = ax - dx;
                        this._xamlPenInYs[0] = ay - dy;
                    }
                }
                this.XamlAdornerCanvas.InvalidateDraw();
                return;
            }
            if (this._xamlPenHandleDrag && this._xamlPenXs != null && this._xamlPenXs.Length > 0) {
                int last = this._xamlPenXs.Length - 1;
                float ax = this._xamlPenXs[last];
                float ay = this._xamlPenYs[last];
                float dx = x - ax;
                float dy = y - ay;
                if ((dx * dx + dy * dy) * zoom * zoom >= 9.0f) {
                    this._xamlPenOutXs[last] = x;
                    this._xamlPenOutYs[last] = y;
                    if (!altDown) {
                        this._xamlPenInXs[last] = ax - dx;
                        this._xamlPenInYs[last] = ay - dy;
                    }
                }
                this.XamlAdornerCanvas.InvalidateDraw();
                return;
            }
            if (this._xamlPenXs != null && this._xamlPenXs.Length > 0) {
                int minClose = this.XamlPenHasBezierHandles() ? 2 : 3;
                float fx = (x - this._xamlPenXs[0]) * zoom;
                float fy = (y - this._xamlPenYs[0]) * zoom;
                this._xamlPenHoverClose = this._xamlPenXs.Length >= minClose && (fx * fx + fy * fy <= 64.0f);
                this.XamlAdornerCanvas.InvalidateDraw();
            }
        }
        if (this._xamlGradCreateDrag) {
            this._xamlGradCreateX1 = x;
            this._xamlGradCreateY1 = y;
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }
        if (this._xamlGradAxisDrag != 0 && this.XamlGradientHandlesAvailable()) {
            this._xamlGradAxisLiveX = x;
            this._xamlGradAxisLiveY = y;
            this.XamlAdornerCanvas.InvalidateDraw();
            return;
        }
        if (this._xamlGradDrag >= 0 && this.XamlGradientHandlesAvailable()) {
            this._xamlGradDragOffset = Math.Clampf(this._xamlGradOffsets[this._xamlGradDrag] +
                this.XamlGradientAxisOffset(x, y) - this.XamlGradientAxisOffset(this._xamlGradDragX, this._xamlGradDragY),
                this._xamlGradDrag > 0 ? this._xamlGradOffsets[this._xamlGradDrag - 1] : 0.0f,
                this._xamlGradDrag + 1 < this._xamlGradOffsets.Length ? this._xamlGradOffsets[this._xamlGradDrag + 1] : 1.0f);
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public bool EndXamlDrawingPointer(float x, float y, float zoom) {
        if (this._xamlPenClosingDrag) {
            this._xamlPenClosingDrag = false;
            if (this.XamlAdornerCanvas != null) { this.XamlAdornerCanvas.ReleaseMouseCapture(); }
            this.CommitXamlPenDraft(true);
            return true;
        }
        if (this._xamlPenHandleDrag) {
            this._xamlPenHandleDrag = false;
            if (this.XamlAdornerCanvas != null) {
                this.XamlAdornerCanvas.ReleaseMouseCapture();
                this.XamlAdornerCanvas.InvalidateDraw();
            }
            return true;
        }
        if (this._xamlGradCreateDrag) {
            float x0 = this._xamlGradCreateX0; float y0 = this._xamlGradCreateY0;
            this.CancelXamlGradientDrag();
            float dx = (x - x0) * zoom; float dy = (y - y0) * zoom;
            if (dx * dx + dy * dy >= 64.0f && this._xamlGradCreateToken != null && this._xamlGradCreateToken.Length > 0) {
                string payload = this.EncodePayloadPair("extra.drawingToken", this._xamlGradCreateToken) +
                    this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(this._xamlGradCreateElem)) +
                    this.EncodePayloadPair("extra.x0", this.FloatToStr(x0)) +
                    this.EncodePayloadPair("extra.y0", this.FloatToStr(y0)) +
                    this.EncodePayloadPair("extra.x1", this.FloatToStr(x)) +
                    this.EncodePayloadPair("extra.y1", this.FloatToStr(y));
                this.DispatchCommand("xaml_create_canvas_gradient", payload);
            } else {
                string pick = this.EncodePayloadPair("xamlClickX", this.FloatToStr(x)) +
                    this.EncodePayloadPair("xamlClickY", this.FloatToStr(y)) + this.EncodePayloadPair("extra.directLeaf", "1");
                this.DispatchCommand("xaml_canvas_click", pick);
            }
            return true;
        }
        if (this._xamlGradAxisDrag != 0) {
            int which = this._xamlGradAxisDrag;
            float dx = (x - this._xamlGradDragX) * zoom;
            float dy = (y - this._xamlGradDragY) * zoom;
            this.CancelXamlGradientDrag();
            if (dx * dx + dy * dy >= 1.0f) {
                this.RequestXamlGradientStop(which == 1 ? "move_start" : "move_end", -1, x, y);
            }
            return true;
        }
        if (this._xamlGradDrag >= 0) {
            int index = this._xamlGradDrag;
            this.MoveXamlDrawingPointer(x, y, zoom, false);
            float dx = (x - this._xamlGradDragX) * zoom;
            float dy = (y - this._xamlGradDragY) * zoom;
            float t = this._xamlGradDragOffset;
            this.CancelXamlGradientDrag();
            if (dx * dx + dy * dy >= 1.0f) {
                this.RequestXamlGradientStop("move", index,
                    this._xamlGradEditX0 + t * (this._xamlGradEditX1 - this._xamlGradEditX0),
                    this._xamlGradEditY0 + t * (this._xamlGradEditY1 - this._xamlGradEditY0));
            }
            return true;
        }
        return this._xamlActiveTool == "pen_draw" || this._xamlActiveTool == "gradient";
    }

    private void DrawPenCubicSegment(DrawingContext dc, float x0, float y0, float c1x, float c1y,
                                     float c2x, float c2y, float x1, float y1, uint color, float thickness) {
        if (Math.Absf(c1x - x0) < 0.25f && Math.Absf(c1y - y0) < 0.25f &&
            Math.Absf(c2x - x1) < 0.25f && Math.Absf(c2y - y1) < 0.25f) {
            dc.DrawLine(x0, y0, x1, y1, color, thickness);
            return;
        }
        int steps = 16;
        float px = x0;
        float py = y0;
        for (int s = 1; s <= steps; s += 1) {
            float t = (float)s / (float)steps;
            float u = 1.0f - t;
            float u2 = u * u;
            float t2 = t * t;
            float nx = u2 * u * x0 + 3.0f * u2 * t * c1x + 3.0f * u * t2 * c2x + t2 * t * x1;
            float ny = u2 * u * y0 + 3.0f * u2 * t * c1y + 3.0f * u * t2 * c2y + t2 * t * y1;
            dc.DrawLine(px, py, nx, ny, color, thickness);
            px = nx; py = ny;
        }
    }

    public void RenderXamlNativeDrawing(DrawingContext dc, float zoom) {
        if (!this.XamlDrawingUiAvailable()) { return; }
        uint tint = this.ThemeRgba("Theme.AccentHover", 255u);
        uint handleCol = ParseUtil.PackArgb(225u, 125u, 211u, 252u);
        uint closeCol = ParseUtil.PackArgb(255u, 52u, 211u, 153u);
        uint dark = ParseUtil.PackArgb(225u, 20u, 24u, 29u);
        uint white = ParseUtil.PackArgb(255u, 245u, 248u, 255u);
        float r = 4.0f / zoom;
        if (this._xamlActiveTool == "pen_draw") {
            // Always show subtle Pen target container bounds so the user sees where Path will be inserted.
            if (this._xamlPenTargetToken != null && this._xamlPenTargetToken.Length > 0 &&
                this._xamlPenTargetW > 4.0f && this._xamlPenTargetH > 4.0f) {
                uint targetFrame = ParseUtil.PackArgb(135u, 56u, 189u, 248u);
                dc.StrokeRect(this._xamlPenTargetX, this._xamlPenTargetY, this._xamlPenTargetW, this._xamlPenTargetH, targetFrame, 1.0f / zoom);
                string tagLbl = this._xamlPenTargetTag != null && this._xamlPenTargetTag.Length > 0 ? this._xamlPenTargetTag : "Canvas";
                string badgeTxt = "Pen → " + tagLbl;
                float bw = (float)(badgeTxt.Length * 6 + 12) / zoom;
                float bh = 15.0f / zoom;
                dc.FillRoundedRect(this._xamlPenTargetX + 3.0f / zoom, this._xamlPenTargetY + 3.0f / zoom, bw, bh, 3.0f / zoom, 3.0f / zoom, dark, -1);
                dc.DrawText(badgeTxt, this._xamlPenTargetX + 8.0f / zoom, this._xamlPenTargetY + 3.0f / zoom,
                    bw - 6.0f / zoom, bh, "", 9.5f / zoom, handleCol, HorizontalAlignment.Left, VerticalAlignment.Center);
            }
            if (this._xamlPenXs != null && this._xamlPenXs.Length > 0) {
                for (int i = 1; i < this._xamlPenXs.Length; i += 1) {
                    this.DrawPenCubicSegment(dc,
                        this._xamlPenXs[i - 1], this._xamlPenYs[i - 1],
                        this._xamlPenOutXs[i - 1], this._xamlPenOutYs[i - 1],
                        this._xamlPenInXs[i], this._xamlPenInYs[i],
                        this._xamlPenXs[i], this._xamlPenYs[i],
                        tint, 1.6f / zoom);
                }
                int last = this._xamlPenXs.Length - 1;
                if (this._xamlPenClosingDrag) {
                    this.DrawPenCubicSegment(dc,
                        this._xamlPenXs[last], this._xamlPenYs[last],
                        this._xamlPenOutXs[last], this._xamlPenOutYs[last],
                        this._xamlPenInXs[0], this._xamlPenInYs[0],
                        this._xamlPenXs[0], this._xamlPenYs[0],
                        closeCol, 1.6f / zoom);
                } else if (!this._xamlPenHandleDrag) {
                    float previewTx = this._xamlPenHoverClose ? this._xamlPenXs[0] : this._xamlPenHoverX;
                    float previewTy = this._xamlPenHoverClose ? this._xamlPenYs[0] : this._xamlPenHoverY;
                    float previewInX = this._xamlPenHoverClose ? this._xamlPenInXs[0] : previewTx;
                    float previewInY = this._xamlPenHoverClose ? this._xamlPenInYs[0] : previewTy;
                    this.DrawPenCubicSegment(dc,
                        this._xamlPenXs[last], this._xamlPenYs[last],
                        this._xamlPenOutXs[last], this._xamlPenOutYs[last],
                        previewInX, previewInY,
                        previewTx, previewTy,
                        this._xamlPenHoverClose ? closeCol : handleCol, 1.15f / zoom);
                }
                // Draw Bézier handle arms & circular knobs + crisp square anchor nodes.
                float hr = 3.0f / zoom;
                for (int i = 0; i < this._xamlPenXs.Length; i += 1) {
                    float ax = this._xamlPenXs[i];
                    float ay = this._xamlPenYs[i];
                    float ix = this._xamlPenInXs[i];
                    float iy = this._xamlPenInYs[i];
                    float ox = this._xamlPenOutXs[i];
                    float oy = this._xamlPenOutYs[i];
                    if (Math.Absf(ix - ax) > 0.25f || Math.Absf(iy - ay) > 0.25f) {
                        dc.DrawLine(ax, ay, ix, iy, handleCol, 0.9f / zoom);
                        dc.FillEllipse(ix, iy, hr, hr, dark, -1);
                        dc.StrokeEllipse(ix, iy, hr, hr, handleCol, 1.1f / zoom);
                    }
                    if (Math.Absf(ox - ax) > 0.25f || Math.Absf(oy - ay) > 0.25f) {
                        dc.DrawLine(ax, ay, ox, oy, handleCol, 0.9f / zoom);
                        dc.FillEllipse(ox, oy, hr, hr, handleCol, -1);
                        dc.StrokeEllipse(ox, oy, hr, hr, white, 1.0f / zoom);
                    }
                    bool isFirstClose = (i == 0 && this._xamlPenHoverClose);
                    float ar = (i == last || isFirstClose) ? (4.0f / zoom) : (3.3f / zoom);
                    if (isFirstClose) {
                        dc.StrokeEllipse(ax, ay, 8.5f / zoom, 8.5f / zoom, closeCol, 1.6f / zoom);
                    }
                    dc.FillRect(ax - ar, ay - ar, ar * 2.0f, ar * 2.0f, i == last ? tint : white, -1);
                    dc.StrokeRect(ax - ar, ay - ar, ar * 2.0f, ar * 2.0f, isFirstClose ? closeCol : dark, 1.2f / zoom);
                }
            }
        } else if (this._xamlActiveTool == "gradient" && this._xamlGradCreateDrag) {
            dc.DrawLine(this._xamlGradCreateX0, this._xamlGradCreateY0, this._xamlGradCreateX1, this._xamlGradCreateY1, dark, 3.0f / zoom);
            dc.DrawLine(this._xamlGradCreateX0, this._xamlGradCreateY0, this._xamlGradCreateX1, this._xamlGradCreateY1, tint, 1.4f / zoom);
            dc.FillEllipse(this._xamlGradCreateX0, this._xamlGradCreateY0, r, r, white, -1);
            dc.StrokeEllipse(this._xamlGradCreateX0, this._xamlGradCreateY0, r, r, tint, 1.4f / zoom);
            dc.FillEllipse(this._xamlGradCreateX1, this._xamlGradCreateY1, r, r, tint, -1);
            dc.StrokeEllipse(this._xamlGradCreateX1, this._xamlGradCreateY1, r, r, white, 1.2f / zoom);
        } else if (this._xamlActiveTool == "gradient" && this.XamlGradientHandlesAvailable()) {
            float gx0 = this._xamlGradAxisDrag == 1 ? this._xamlGradAxisLiveX : this._xamlGradEditX0;
            float gy0 = this._xamlGradAxisDrag == 1 ? this._xamlGradAxisLiveY : this._xamlGradEditY0;
            float gx1 = this._xamlGradAxisDrag == 2 ? this._xamlGradAxisLiveX : this._xamlGradEditX1;
            float gy1 = this._xamlGradAxisDrag == 2 ? this._xamlGradAxisLiveY : this._xamlGradEditY1;
            dc.DrawLine(gx0, gy0, gx1, gy1, dark, 3.0f / zoom);
            dc.DrawLine(gx0, gy0, gx1, gy1, tint, 1.0f / zoom);
            float endHalf = 5.5f / zoom;
            dc.StrokeRoundedRect(gx0 - endHalf, gy0 - endHalf, endHalf * 2.0f, endHalf * 2.0f, 1.0f / zoom, 1.0f / zoom, tint, 1.1f / zoom);
            dc.StrokeRoundedRect(gx1 - endHalf, gy1 - endHalf, endHalf * 2.0f, endHalf * 2.0f, 1.0f / zoom, 1.0f / zoom, tint, 1.1f / zoom);
            for (int i = 0; i < this._xamlGradOffsets.Length; i += 1) {
                float t = i == this._xamlGradDrag ? this._xamlGradDragOffset : this._xamlGradOffsets[i];
                float x = gx0 + (gx1 - gx0) * t;
                float y = gy0 + (gy1 - gy0) * t;
                dc.FillEllipse(x, y, r, r, dark, -1);
                dc.FillEllipse(x, y, r, r, this._xamlGradColors[i], -1);
                dc.StrokeEllipse(x, y, r, r, tint, (i == this._xamlGradPicked ? 2.0f : 1.0f) / zoom);
            }
        } else if (this._xamlActiveTool == "gradient" && this._xamlGradCreateToken != null && this._xamlGradCreateToken.Length > 0 &&
                   this._xamlGradCreateW >= 4.0f && this._xamlGradCreateH >= 4.0f) {
            uint readyBox = ParseUtil.PackArgb(180u, 86u, 219u, 255u);
            uint readyGuide = ParseUtil.PackArgb(130u, 86u, 219u, 255u);
            dc.StrokeRect(this._xamlGradCreateX, this._xamlGradCreateY, this._xamlGradCreateW, this._xamlGradCreateH, readyBox, 1.4f / zoom);
            float gx0 = this._xamlGradCreateX + this._xamlGradCreateW * 0.15f;
            float gy0 = this._xamlGradCreateY + this._xamlGradCreateH * 0.5f;
            float gx1 = this._xamlGradCreateX + this._xamlGradCreateW * 0.85f;
            float gy1 = gy0;
            dc.DrawLine(gx0, gy0, gx1, gy1, readyGuide, 1.2f / zoom);
            dc.FillEllipse(gx0, gy0, 3.0f / zoom, 3.0f / zoom, white, -1);
            dc.StrokeEllipse(gx0, gy0, 3.0f / zoom, 3.0f / zoom, tint, 1.0f / zoom);
            dc.FillEllipse(gx1, gy1, 3.0f / zoom, 3.0f / zoom, tint, -1);
            dc.StrokeEllipse(gx1, gy1, 3.0f / zoom, 3.0f / zoom, white, 1.0f / zoom);
        }
    }
}
