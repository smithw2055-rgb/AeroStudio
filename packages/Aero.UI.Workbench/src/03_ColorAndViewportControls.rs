module Aero.UI.Workbench;
import Aero.UI;
import Aero.Native;
import RealScript.Math;

public class ColorPicker : Control {
    internal float _r = 1.0f;
    internal float _g = 1.0f;
    internal float _b = 1.0f;
    internal float _a = 1.0f;
    internal float _hue = 215.0f;
    internal float _sat = 0.0f;
    internal float _val = 1.0f;
    internal float _origR = 1.0f;
    internal float _origG = 1.0f;
    internal float _origB = 1.0f;
    internal float _origA = 1.0f;
    internal bool _isHdr = false;
    internal bool _isMixed = false;
    internal bool _showInlineSpectrum = false;
    internal bool _isReadOnly = false;
    private string _propertyPath = "";
    internal bool _syncing = false;
    internal string _hexFocusStartText = "";

    internal bool _dragPopSv = false;
    internal bool _dragPopHue = false;
    internal bool _dragPopAlpha = false;
    internal bool _dragInlineSv = false;
    internal bool _dragInlineHue = false;
    internal bool _dragInlineAlpha = false;

    private StackPanel _outerStack;
    private Grid _inlineSpectrumGrid;
    internal CustomDrawElement _inlineSvCanvas;
    internal CustomDrawElement _inlineHueCanvas;
    internal CustomDrawElement _inlineAlphaCanvas;
    private Grid _rootGrid;
    private Border _swatchBtn;
    internal CustomDrawElement _swatchCanvas;
    private TextBlock _hdrBadge;
    internal TextBox _hexBox;
    private Button _expandBtn;
    private Path _expandChevron;
    private Popup _popup;
    internal CustomDrawElement _popSvCanvas;
    internal CustomDrawElement _popHueCanvas;
    internal CustomDrawElement _popAlphaCanvas;
    internal CustomDrawElement _popCompareCanvas;
    private Slider[] _sliders;
    private NumericScrubber[] _scrubbers;

    public event ValueEditEventHandler ColorChanged;
    public event ValueEditEventHandler EditCommitted;

    public ColorPicker() : base() {
        Height = 26.0f;
        _sliders = new Slider[4];
        _scrubbers = new NumericScrubber[4];
        SyncHsvFromRgb();
        BuildVisuals();
        RefreshVisuals();
    }

    public override string GetTypeName() { return "ColorPicker"; }

    public static void HsvToRgb(float hDeg, float s, float v, ref float outR, ref float outG, ref float outB) {
        float sc = Math.Clampf(s, 0.0f, 1.0f);
        float vc = Math.Clampf(v, 0.0f, 1.0f);
        if (sc <= 0.0001f) {
            outR = vc; outG = vc; outB = vc;
            return;
        }
        float hh = hDeg;
        while (hh < 0.0f) { hh = hh + 360.0f; }
        while (hh >= 360.0f) { hh = hh - 360.0f; }
        float sector = hh / 60.0f;
        int i = EditorMath.Clampi((int)EditorMath.Floorf(sector), 0, 5);
        float f = sector - (float)i;
        float p = vc * (1.0f - sc);
        float q = vc * (1.0f - sc * f);
        float t = vc * (1.0f - sc * (1.0f - f));
        if (i == 0) { outR = vc; outG = t; outB = p; }
        else if (i == 1) { outR = q; outG = vc; outB = p; }
        else if (i == 2) { outR = p; outG = vc; outB = t; }
        else if (i == 3) { outR = p; outG = q; outB = vc; }
        else if (i == 4) { outR = t; outG = p; outB = vc; }
        else { outR = vc; outG = p; outB = q; }
    }

    private void SyncHsvFromRgb() {
        float rc = Math.Clampf(_r, 0.0f, 1.0f);
        float gc = Math.Clampf(_g, 0.0f, 1.0f);
        float bc = Math.Clampf(_b, 0.0f, 1.0f);
        float maxC = Math.Maxf(rc, Math.Maxf(gc, bc));
        float minC = Math.Minf(rc, Math.Minf(gc, bc));
        float delta = maxC - minC;
        _val = maxC;
        if (maxC > 0.0001f) {
            _sat = delta / maxC;
        } else if (rc == 0.0f && gc == 0.0f && bc == 0.0f) {
            // Preserve _sat when dragging value down to pure black unless explicitly set
            _sat = Math.Clampf(_sat, 0.0f, 1.0f);
        }
        if (delta > 0.0001f) {
            float h = 0.0f;
            if (maxC == rc) {
                h = 60.0f * ((gc - bc) / delta);
                if (h < 0.0f) { h = h + 360.0f; }
            } else if (maxC == gc) {
                h = 60.0f * (((bc - rc) / delta) + 2.0f);
            } else {
                h = 60.0f * (((rc - gc) / delta) + 4.0f);
            }
            _hue = Math.Clampf(h, 0.0f, 360.0f);
        }
    }

    private static uint PackRgb01(float r, float g, float b, uint aByte) {
        uint rB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(r, 0.0f, 1.0f) * 255.0f), 0, 255);
        uint gB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(g, 0.0f, 1.0f) * 255.0f), 0, 255);
        uint bB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(b, 0.0f, 1.0f) * 255.0f), 0, 255);
        return ParseUtil.PackArgb(aByte, rB, gB, bB);
    }

    internal static void DrawCheckerRect(DrawingContext dc, float x, float y, float w, float h, float cell) {
        uint cDark = ParseUtil.PackArgb(255u, 24u, 32u, 46u);
        uint cLight = ParseUtil.PackArgb(255u, 58u, 70u, 90u);
        dc.FillRect(x, y, w, h, cDark, -1);
        int cols = EditorMath.Maxi(1, (int)EditorMath.Floorf(w / cell) + 1);
        int rows = EditorMath.Maxi(1, (int)EditorMath.Floorf(h / cell) + 1);
        for (int ry = 0; ry < rows; ry += 1) {
            float cy = y + (float)ry * cell;
            if (cy >= y + h) { break; }
            float ch = Math.Minf(cell, y + h - cy);
            for (int cx = 0; cx < cols; cx += 1) {
                if (((cx + ry) % 2) == 0) { continue; }
                float px = x + (float)cx * cell;
                if (px >= x + w) { break; }
                float cw = Math.Minf(cell, x + w - px);
                dc.FillRect(px, cy, cw, ch, cLight, -1);
            }
        }
    }

    internal void RenderSplitSwatch(DrawingContext dc, CustomDrawElement host, float rL, float gL, float bL, float aL, float rR, float gR, float bR, float aR, bool singleColor) {
        if (dc == null) { return; }
        float w = (host != null && host.ActualWidth > 4.0f) ? host.ActualWidth : 42.0f;
        float h = (host != null && host.ActualHeight > 4.0f) ? host.ActualHeight : 22.0f;
        if (_isMixed && singleColor) {
            dc.FillRect(0.0f, 0.0f, w, h, ParseUtil.PackArgb(255u, 30u, 41u, 59u), -1);
            dc.DrawLine(4.0f, h * 0.5f, w - 4.0f, h * 0.5f, ParseUtil.PackArgb(220u, 148u, 163u, 184u), 1.5f);
            return;
        }
        DrawCheckerRect(dc, 0.0f, 0.0f, w, h, 4.5f);
        float halfW = w * 0.5f;
        if (singleColor) {
            // Left half: solid opaque RGB; Right half: true alpha over checkerboard
            dc.FillRect(0.0f, 0.0f, halfW, h, PackRgb01(rL, gL, bL, 255u), -1);
            uint aByte = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(aL, 0.0f, 1.0f) * 255.0f), 0, 255);
            dc.FillRect(halfW, 0.0f, w - halfW, h, PackRgb01(rL, gL, bL, aByte), -1);
            // Thin bottom alpha bar indicator when alpha < 0.995
            if (aL < 0.995f) {
                dc.FillRect(0.0f, h - 2.5f, w, 2.5f, ParseUtil.PackArgb(200u, 9u, 13u, 22u), -1);
                dc.FillRect(0.0f, h - 2.5f, w * Math.Clampf(aL, 0.0f, 1.0f), 2.5f, ParseUtil.PackArgb(255u, 56u, 189u, 248u), -1);
            }
        } else {
            uint aOld = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(aL, 0.0f, 1.0f) * 255.0f), 0, 255);
            uint aNew = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(aR, 0.0f, 1.0f) * 255.0f), 0, 255);
            dc.FillRect(0.0f, 0.0f, halfW, h, PackRgb01(rL, gL, bL, aOld), -1);
            dc.FillRect(halfW, 0.0f, w - halfW, h, PackRgb01(rR, gR, bR, aNew), -1);
            dc.DrawLine(halfW, 0.0f, halfW, h, ParseUtil.PackArgb(140u, 255u, 255u, 255u), 1.0f);
        }
        dc.StrokeRect(0.5f, 0.5f, w - 1.0f, h - 1.0f, ParseUtil.PackArgb(48u, 255u, 255u, 255u), 1.0f);
    }

    internal void RenderSvSquare(DrawingContext dc, CustomDrawElement host, float fallbackW, float fallbackH) {
        if (dc == null) { return; }
        float w = (host != null && host.ActualWidth > 12.0f) ? host.ActualWidth : fallbackW;
        float h = (host != null && host.ActualHeight > 12.0f) ? host.ActualHeight : fallbackH;
        int nx = 16;
        int ny = 10;
        float cw = w / (float)nx;
        float ch = h / (float)ny;
        float hr = 1.0f; float hg = 0.0f; float hb = 0.0f;
        HsvToRgb(_hue, 1.0f, 1.0f, ref hr, ref hg, ref hb);
        for (int iy = 0; iy < ny; iy += 1) {
            float v = 1.0f - ((float)iy + 0.5f) / (float)ny;
            float py = (float)iy * ch;
            for (int ix = 0; ix < nx; ix += 1) {
                float s = ((float)ix + 0.5f) / (float)nx;
                float invS = 1.0f - s;
                dc.FillRect(
                    (float)ix * cw,
                    py,
                    cw + 0.9f,
                    ch + 0.9f,
                    PackRgb01(v * (invS + s * hr), v * (invS + s * hg), v * (invS + s * hb), 255u),
                    -1);
            }
        }
        float rx = Math.Clampf(_sat, 0.0f, 1.0f) * w;
        float ry = (1.0f - Math.Clampf(_val, 0.0f, 1.0f)) * h;
        dc.StrokeEllipse(rx, ry, 5.2f, 5.2f, ParseUtil.PackArgb(220u, 9u, 13u, 22u), 2.2f);
        dc.StrokeEllipse(rx, ry, 4.4f, 4.4f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), 1.6f);
    }

    internal void RenderHueBar(DrawingContext dc, CustomDrawElement host, bool vertical, float fallbackW, float fallbackH) {
        if (dc == null) { return; }
        float w = (host != null && host.ActualWidth > 4.0f) ? host.ActualWidth : fallbackW;
        float h = (host != null && host.ActualHeight > 4.0f) ? host.ActualHeight : fallbackH;
        int segs = 30;
        float rr = 0.0f; float gg = 0.0f; float bb = 0.0f;
        if (vertical) {
            float sh = h / (float)segs;
            for (int i = 0; i < segs; i += 1) {
                float hd = ((float)i + 0.5f) / (float)segs * 360.0f;
                HsvToRgb(hd, 1.0f, 1.0f, ref rr, ref gg, ref bb);
                dc.FillRect(0.0f, (float)i * sh, w, sh + 0.8f, PackRgb01(rr, gg, bb, 255u), -1);
            }
            float ty = Math.Clampf(_hue / 360.0f, 0.0f, 1.0f) * h;
            dc.FillRect(0.0f, ty - 2.2f, w, 4.4f, ParseUtil.PackArgb(230u, 9u, 13u, 22u), -1);
            dc.StrokeRect(0.5f, ty - 1.8f, w - 1.0f, 3.6f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), 1.4f);
        } else {
            float sw = w / (float)segs;
            for (int i = 0; i < segs; i += 1) {
                float hd = ((float)i + 0.5f) / (float)segs * 360.0f;
                HsvToRgb(hd, 1.0f, 1.0f, ref rr, ref gg, ref bb);
                dc.FillRect((float)i * sw, 0.0f, sw + 0.8f, h, PackRgb01(rr, gg, bb, 255u), -1);
            }
            float tx = Math.Clampf(_hue / 360.0f, 0.0f, 1.0f) * w;
            dc.FillRect(tx - 2.2f, 0.0f, 4.4f, h, ParseUtil.PackArgb(230u, 9u, 13u, 22u), -1);
            dc.StrokeRect(tx - 1.8f, 0.5f, 3.6f, h - 1.0f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), 1.4f);
        }
    }

    internal void RenderAlphaBar(DrawingContext dc, CustomDrawElement host, bool vertical, float fallbackW, float fallbackH) {
        if (dc == null) { return; }
        float w = (host != null && host.ActualWidth > 4.0f) ? host.ActualWidth : fallbackW;
        float h = (host != null && host.ActualHeight > 4.0f) ? host.ActualHeight : fallbackH;
        DrawCheckerRect(dc, 0.0f, 0.0f, w, h, 4.0f);
        int segs = 20;
        if (vertical) {
            float sh = h / (float)segs;
            for (int i = 0; i < segs; i += 1) {
                float al = 1.0f - ((float)i + 0.5f) / (float)segs;
                uint aB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(al * 255.0f), 0, 255);
                dc.FillRect(0.0f, (float)i * sh, w, sh + 0.8f, PackRgb01(_r, _g, _b, aB), -1);
            }
            float ty = (1.0f - Math.Clampf(_a, 0.0f, 1.0f)) * h;
            dc.FillRect(0.0f, ty - 2.2f, w, 4.4f, ParseUtil.PackArgb(230u, 9u, 13u, 22u), -1);
            dc.StrokeRect(0.5f, ty - 1.8f, w - 1.0f, 3.6f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), 1.4f);
        } else {
            float sw = w / (float)segs;
            for (int i = 0; i < segs; i += 1) {
                float al = ((float)i + 0.5f) / (float)segs;
                uint aB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(al * 255.0f), 0, 255);
                dc.FillRect((float)i * sw, 0.0f, sw + 0.8f, h, PackRgb01(_r, _g, _b, aB), -1);
            }
            float tx = Math.Clampf(_a, 0.0f, 1.0f) * w;
            dc.FillRect(tx - 2.2f, 0.0f, 4.4f, h, ParseUtil.PackArgb(230u, 9u, 13u, 22u), -1);
            dc.StrokeRect(tx - 1.8f, 0.5f, 3.6f, h - 1.0f, ParseUtil.PackArgb(255u, 255u, 255u, 255u), 1.4f);
        }
    }

    internal void ApplySvPointer(CustomDrawElement host, float fallbackW, float fallbackH, MouseEventArgs e, bool commit) {
        if (_isReadOnly || host == null || e == null) { return; }
        Point pt = e.GetPosition(host);
        float w = host.ActualWidth > 12.0f ? host.ActualWidth : fallbackW;
        float h = host.ActualHeight > 12.0f ? host.ActualHeight : fallbackH;
        _sat = Math.Clampf(pt.X / w, 0.0f, 1.0f);
        _val = Math.Clampf(1.0f - (pt.Y / h), 0.0f, 1.0f);
        float nr = _r; float ng = _g; float nb = _b;
        HsvToRgb(_hue, _sat, _val, ref nr, ref ng, ref nb);
        _r = nr; _g = ng; _b = nb;
        _isMixed = false;
        RefreshVisualsPreserveHsv();
        RaiseEdit();
        if (commit) { RaiseCommit(); }
    }

    internal void ApplyHuePointer(CustomDrawElement host, bool vertical, float fallbackLen, MouseEventArgs e, bool commit) {
        if (_isReadOnly || host == null || e == null) { return; }
        Point pt = e.GetPosition(host);
        float len = vertical
            ? (host.ActualHeight > 4.0f ? host.ActualHeight : fallbackLen)
            : (host.ActualWidth > 4.0f ? host.ActualWidth : fallbackLen);
        float u = Math.Clampf((vertical ? pt.Y : pt.X) / len, 0.0f, 1.0f);
        _hue = u * 360.0f;
        if (_sat < 0.02f && _val < 0.02f) { _sat = 1.0f; _val = 1.0f; }
        float nr = _r; float ng = _g; float nb = _b;
        HsvToRgb(_hue, _sat, _val, ref nr, ref ng, ref nb);
        _r = nr; _g = ng; _b = nb;
        _isMixed = false;
        RefreshVisualsPreserveHsv();
        RaiseEdit();
        if (commit) { RaiseCommit(); }
    }

    internal void ApplyAlphaPointer(CustomDrawElement host, bool vertical, float fallbackLen, MouseEventArgs e, bool commit) {
        if (_isReadOnly || host == null || e == null) { return; }
        Point pt = e.GetPosition(host);
        float len = vertical
            ? (host.ActualHeight > 4.0f ? host.ActualHeight : fallbackLen)
            : (host.ActualWidth > 4.0f ? host.ActualWidth : fallbackLen);
        float u = Math.Clampf((vertical ? pt.Y : pt.X) / len, 0.0f, 1.0f);
        _a = vertical ? (1.0f - u) : u;
        _isMixed = false;
        RefreshVisualsPreserveHsv();
        RaiseEdit();
        if (commit) { RaiseCommit(); }
    }

    private void BuildVisuals() {
        ColorPicker self = this;

        _outerStack = new StackPanel();
        _outerStack.Orientation = Orientation.Vertical;
        _outerStack.Spacing = 5.0f;
        AddChild(_outerStack);

        // Optional inline HSV Spectrum + Vertical Hue + Vertical Alpha studio (for Inspector Brushes)
        _inlineSpectrumGrid = new Grid();
        _inlineSpectrumGrid.Height = 86.0f;
        _inlineSpectrumGrid.SetColumnDefinitions("*,13,13");
        _inlineSpectrumGrid.ColumnSpacing = 5.0f;
        _inlineSpectrumGrid.Visibility = Visibility.Collapsed;

        var inSvWrap = new Border();
        inSvWrap.CornerRadius = new CornerRadius(4.0f);
        inSvWrap.BorderBrush = new SolidColorBrush("#FF333337");
        inSvWrap.SetResourceReference("BorderBrush", "Theme.Border");
        inSvWrap.BorderThickness = new Thickness(1.0f);
        inSvWrap.ClipToBounds = true;
        _inlineSvCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderSvSquare(dc, self._inlineSvCanvas, 176.0f, 84.0f);
        });
        _inlineSvCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._isReadOnly) { return; }
            self._dragInlineSv = true;
            self._inlineSvCanvas.CaptureMouse();
            self.ApplySvPointer(self._inlineSvCanvas, 176.0f, 84.0f, e, false);
            e.Handled = true;
        };
        _inlineSvCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (self._dragInlineSv) { self.ApplySvPointer(self._inlineSvCanvas, 176.0f, 84.0f, e, false); }
        };
        _inlineSvCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._dragInlineSv) {
                self._dragInlineSv = false;
                self._inlineSvCanvas.ReleaseMouseCapture();
                self.ApplySvPointer(self._inlineSvCanvas, 176.0f, 84.0f, e, true);
                e.Handled = true;
            }
        };
        inSvWrap.Child = _inlineSvCanvas;
        UIElement.SetGridColumn(inSvWrap, 0);
        _inlineSpectrumGrid.AddChild(inSvWrap);

        var inHueWrap = new Border();
        inHueWrap.CornerRadius = new CornerRadius(4.0f);
        inHueWrap.BorderBrush = new SolidColorBrush("#FF333337");
        inHueWrap.SetResourceReference("BorderBrush", "Theme.Border");
        inHueWrap.BorderThickness = new Thickness(1.0f);
        inHueWrap.ClipToBounds = true;
        _inlineHueCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderHueBar(dc, self._inlineHueCanvas, true, 12.0f, 84.0f);
        });
        _inlineHueCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._isReadOnly) { return; }
            self._dragInlineHue = true;
            self._inlineHueCanvas.CaptureMouse();
            self.ApplyHuePointer(self._inlineHueCanvas, true, 84.0f, e, false);
            e.Handled = true;
        };
        _inlineHueCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (self._dragInlineHue) { self.ApplyHuePointer(self._inlineHueCanvas, true, 84.0f, e, false); }
        };
        _inlineHueCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._dragInlineHue) {
                self._dragInlineHue = false;
                self._inlineHueCanvas.ReleaseMouseCapture();
                self.ApplyHuePointer(self._inlineHueCanvas, true, 84.0f, e, true);
                e.Handled = true;
            }
        };
        inHueWrap.Child = _inlineHueCanvas;
        UIElement.SetGridColumn(inHueWrap, 1);
        _inlineSpectrumGrid.AddChild(inHueWrap);

        var inAlphaWrap = new Border();
        inAlphaWrap.CornerRadius = new CornerRadius(4.0f);
        inAlphaWrap.BorderBrush = new SolidColorBrush("#FF333337");
        inAlphaWrap.SetResourceReference("BorderBrush", "Theme.Border");
        inAlphaWrap.BorderThickness = new Thickness(1.0f);
        inAlphaWrap.ClipToBounds = true;
        _inlineAlphaCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAlphaBar(dc, self._inlineAlphaCanvas, true, 12.0f, 84.0f);
        });
        _inlineAlphaCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._isReadOnly) { return; }
            self._dragInlineAlpha = true;
            self._inlineAlphaCanvas.CaptureMouse();
            self.ApplyAlphaPointer(self._inlineAlphaCanvas, true, 84.0f, e, false);
            e.Handled = true;
        };
        _inlineAlphaCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (self._dragInlineAlpha) { self.ApplyAlphaPointer(self._inlineAlphaCanvas, true, 84.0f, e, false); }
        };
        _inlineAlphaCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._dragInlineAlpha) {
                self._dragInlineAlpha = false;
                self._inlineAlphaCanvas.ReleaseMouseCapture();
                self.ApplyAlphaPointer(self._inlineAlphaCanvas, true, 84.0f, e, true);
                e.Handled = true;
            }
        };
        inAlphaWrap.Child = _inlineAlphaCanvas;
        UIElement.SetGridColumn(inAlphaWrap, 2);
        _inlineSpectrumGrid.AddChild(inAlphaWrap);

        _outerStack.AddChild(_inlineSpectrumGrid);

        // Compact Swatch + Hex Box + Expand Button Bar
        _rootGrid = new Grid();
        _rootGrid.Height = 24.0f;
        _rootGrid.ColumnSpacing = 4.0f;
        _rootGrid.SetColumnDefinitions("44,*,24");
        _outerStack.AddChild(_rootGrid);

        _swatchBtn = new Border();
        _swatchBtn.Height = 24.0f;
        _swatchBtn.CornerRadius = new CornerRadius(4.0f);
        _swatchBtn.BorderBrush = new SolidColorBrush("#FF333337");
        _swatchBtn.SetResourceReference("BorderBrush", "Theme.Border");
        _swatchBtn.BorderThickness = new Thickness(1.0f);
        _swatchBtn.ClipToBounds = true;

        var swInner = new Grid();
        _swatchCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderSplitSwatch(dc, self._swatchCanvas, self._r, self._g, self._b, self._a, self._r, self._g, self._b, self._a, true);
        });
        _swatchCanvas.IsHitTestVisible = false;
        swInner.AddChild(_swatchCanvas);

        _hdrBadge = new TextBlock();
        _hdrBadge.Text = "HDR";
        _hdrBadge.FontSize = 8.5f;
        _hdrBadge.FontWeight = "Bold";
        _hdrBadge.Foreground = new SolidColorBrush("#FFFFFFFF");
        _hdrBadge.HorizontalAlignment = HorizontalAlignment.Center;
        _hdrBadge.VerticalAlignment = VerticalAlignment.Center;
        _hdrBadge.Visibility = Visibility.Collapsed;
        _hdrBadge.IsHitTestVisible = false;
        swInner.AddChild(_hdrBadge);

        _swatchBtn.Child = swInner;
        UIElement.SetGridColumn(_swatchBtn, 0);
        _rootGrid.AddChild(_swatchBtn);

        _hexBox = new TextBox();
        _hexBox.MinWidth = 0.0f;
        _hexBox.MinHeight = 0.0f;
        _hexBox.Height = 24.0f;
        _hexBox.FontSize = 11.5f;
        _hexBox.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        _hexBox.Background = new SolidColorBrush("#FF303034");
        _hexBox.SetResourceReference("Background", "Theme.BgInput");
        _hexBox.Foreground = new SolidColorBrush("#FFECECEC");
        _hexBox.SetResourceReference("Foreground", "Theme.TextPrimary");
        _hexBox.BorderBrush = new SolidColorBrush("#FF333337");
        _hexBox.SetResourceReference("BorderBrush", "Theme.Border");
        _hexBox.BorderThickness = new Thickness(1.0f);
        _hexBox.MarkLocalProperty("BorderThickness");
        _hexBox.CornerRadius = new CornerRadius(4.0f);
        _hexBox.MarkLocalProperty("CornerRadius");
        _hexBox.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        _hexBox.MarkLocalProperty("Padding");
        _hexBox.MarkLocalProperty("Background");
        _hexBox.MarkLocalProperty("Foreground");
        _hexBox.MarkLocalProperty("BorderBrush");
        UIElement.SetGridColumn(_hexBox, 1);
        _rootGrid.AddChild(_hexBox);

        _expandBtn = new Button();
        _expandChevron = new Path("M5.5,8.5 L12,15.5 L18.5,8.5 L17,7 L12,12.5 L7,7 Z");
        _expandChevron.Width = 10.0f;
        _expandChevron.Height = 10.0f;
        _expandChevron.Stretch = Stretch.Uniform;
        _expandChevron.Fill = new SolidColorBrush("#FF85858A");
        _expandChevron.SetResourceReference("Fill", "Theme.TextMuted");
        _expandChevron.HorizontalAlignment = HorizontalAlignment.Center;
        _expandChevron.VerticalAlignment = VerticalAlignment.Center;
        _expandChevron.IsHitTestVisible = false;
        _expandBtn.Content = _expandChevron;
        _expandBtn.Width = 24.0f;
        _expandBtn.Height = 24.0f;
        _expandBtn.Padding = new Thickness(0.0f);
        _expandBtn.Background = new SolidColorBrush("#FF2A2A2D");
        _expandBtn.SetResourceReference("Background", "Theme.BgSurface");
        _expandBtn.BorderBrush = new SolidColorBrush("#FF333337");
        _expandBtn.SetResourceReference("BorderBrush", "Theme.Border");
        _expandBtn.BorderThickness = new Thickness(1.0f);
        _expandBtn.CornerRadius = new CornerRadius(4.0f);
        UIElement.SetGridColumn(_expandBtn, 2);
        _rootGrid.AddChild(_expandBtn);

        _swatchBtn.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (!self._isReadOnly) {
                self.TogglePopup();
                e.Handled = true;
            }
        };
        _expandBtn.Click += (object s, RoutedEventArgs e) => {
            if (!self._isReadOnly) {
                self.TogglePopup();
            }
        };
        _hexBox.GotFocus += (object s, RoutedEventArgs re) => {
            self._hexFocusStartText = self._hexBox.Text == null ? "" : self._hexBox.Text.Trim();
        };
        _hexBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                self.CommitHexInput(false);
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                self._syncing = true;
                self._hexBox.Text = self._isMixed ? "" : self.FormatColorPayload();
                self._hexFocusStartText = self._hexBox.Text == null ? "" : self._hexBox.Text.Trim();
                self._syncing = false;
                self.Focus();
                ke.Handled = true;
            }
        };
        _hexBox.LostFocus += (object s, RoutedEventArgs re) => {
            self.CommitHexInput(true);
        };
    }

    private void EnsurePopupBuilt() {
        if (_popup != null) { return; }
        ColorPicker self = this;

        _popup = new Popup();
        _popup.PlacementTarget = _swatchBtn;
        _popup.Placement = "Bottom";
        _popup.StaysOpen = false;

        var popPanel = new Border();
        popPanel.Width = 252.0f;
        popPanel.Background = new SolidColorBrush("#FF2A2A2D");
        popPanel.SetResourceReference("Background", "Theme.BgSurface");
        popPanel.BorderBrush = new SolidColorBrush("#FF333337");
        popPanel.SetResourceReference("BorderBrush", "Theme.Border");
        popPanel.BorderThickness = new Thickness(1.0f);
        popPanel.CornerRadius = new CornerRadius(6.0f);
        popPanel.Padding = new Thickness(8.0f);

        var chStack = new StackPanel();
        chStack.Orientation = Orientation.Vertical;
        chStack.Spacing = 6.0f;

        // 1. Popup Header + Old vs Current Split Comparison Swatch
        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,68");
        var hdrTitle = new TextBlock("HSV / RGBA Color");
        hdrTitle.FontSize = 10.5f;
        hdrTitle.FontWeight = "Bold";
        hdrTitle.Foreground = new SolidColorBrush("#FFC5C5C8");
        hdrTitle.SetResourceReference("Foreground", "Theme.TextSecondary");
        hdrTitle.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(hdrTitle, 0);
        hdrRow.AddChild(hdrTitle);

        var cmpBorder = new Border();
        cmpBorder.Height = 18.0f;
        cmpBorder.CornerRadius = new CornerRadius(3.0f);
        cmpBorder.BorderBrush = new SolidColorBrush("#FF333337");
        cmpBorder.SetResourceReference("BorderBrush", "Theme.Border");
        cmpBorder.BorderThickness = new Thickness(1.0f);
        cmpBorder.ClipToBounds = true;
        _popCompareCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderSplitSwatch(dc, self._popCompareCanvas, self._origR, self._origG, self._origB, self._origA, self._r, self._g, self._b, self._a, false);
        });
        _popCompareCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._isReadOnly) { return; }
            Point cpt = e.GetPosition(self._popCompareCanvas);
            float cw = self._popCompareCanvas.ActualWidth > 8.0f ? self._popCompareCanvas.ActualWidth : 66.0f;
            if (cpt.X <= cw * 0.5f) {
                self.SetColor(self._origR, self._origG, self._origB, self._origA, true);
                e.Handled = true;
            }
        };
        cmpBorder.Child = _popCompareCanvas;
        UIElement.SetGridColumn(cmpBorder, 1);
        hdrRow.AddChild(cmpBorder);
        chStack.AddChild(hdrRow);

        // 2. 2D Saturation-Value Canvas
        var svBorder = new Border();
        svBorder.Height = 112.0f;
        svBorder.CornerRadius = new CornerRadius(4.0f);
        svBorder.BorderBrush = new SolidColorBrush("#FF333337");
        svBorder.SetResourceReference("BorderBrush", "Theme.Border");
        svBorder.BorderThickness = new Thickness(1.0f);
        svBorder.ClipToBounds = true;
        _popSvCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderSvSquare(dc, self._popSvCanvas, 234.0f, 110.0f);
        });
        _popSvCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._isReadOnly) { return; }
            self._dragPopSv = true;
            self._popSvCanvas.CaptureMouse();
            self.ApplySvPointer(self._popSvCanvas, 234.0f, 110.0f, e, false);
            e.Handled = true;
        };
        _popSvCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (self._dragPopSv) { self.ApplySvPointer(self._popSvCanvas, 234.0f, 110.0f, e, false); }
        };
        _popSvCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._dragPopSv) {
                self._dragPopSv = false;
                self._popSvCanvas.ReleaseMouseCapture();
                self.ApplySvPointer(self._popSvCanvas, 234.0f, 110.0f, e, true);
                e.Handled = true;
            }
        };
        svBorder.Child = _popSvCanvas;
        chStack.AddChild(svBorder);

        // 3. Horizontal Hue Rainbow Bar
        var hueBorder = new Border();
        hueBorder.Height = 13.0f;
        hueBorder.CornerRadius = new CornerRadius(3.0f);
        hueBorder.BorderBrush = new SolidColorBrush("#FF333337");
        hueBorder.SetResourceReference("BorderBrush", "Theme.Border");
        hueBorder.BorderThickness = new Thickness(1.0f);
        hueBorder.ClipToBounds = true;
        _popHueCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderHueBar(dc, self._popHueCanvas, false, 234.0f, 11.0f);
        });
        _popHueCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._isReadOnly) { return; }
            self._dragPopHue = true;
            self._popHueCanvas.CaptureMouse();
            self.ApplyHuePointer(self._popHueCanvas, false, 234.0f, e, false);
            e.Handled = true;
        };
        _popHueCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (self._dragPopHue) { self.ApplyHuePointer(self._popHueCanvas, false, 234.0f, e, false); }
        };
        _popHueCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._dragPopHue) {
                self._dragPopHue = false;
                self._popHueCanvas.ReleaseMouseCapture();
                self.ApplyHuePointer(self._popHueCanvas, false, 234.0f, e, true);
                e.Handled = true;
            }
        };
        hueBorder.Child = _popHueCanvas;
        chStack.AddChild(hueBorder);

        // 4. Horizontal Alpha Checkerboard Bar
        var alphaBorder = new Border();
        alphaBorder.Height = 13.0f;
        alphaBorder.CornerRadius = new CornerRadius(3.0f);
        alphaBorder.BorderBrush = new SolidColorBrush("#FF333337");
        alphaBorder.SetResourceReference("BorderBrush", "Theme.Border");
        alphaBorder.BorderThickness = new Thickness(1.0f);
        alphaBorder.ClipToBounds = true;
        _popAlphaCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAlphaBar(dc, self._popAlphaCanvas, false, 234.0f, 11.0f);
        });
        _popAlphaCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._isReadOnly) { return; }
            self._dragPopAlpha = true;
            self._popAlphaCanvas.CaptureMouse();
            self.ApplyAlphaPointer(self._popAlphaCanvas, false, 234.0f, e, false);
            e.Handled = true;
        };
        _popAlphaCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (self._dragPopAlpha) { self.ApplyAlphaPointer(self._popAlphaCanvas, false, 234.0f, e, false); }
        };
        _popAlphaCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._dragPopAlpha) {
                self._dragPopAlpha = false;
                self._popAlphaCanvas.ReleaseMouseCapture();
                self.ApplyAlphaPointer(self._popAlphaCanvas, false, 234.0f, e, true);
                e.Handled = true;
            }
        };
        alphaBorder.Child = _popAlphaCanvas;
        chStack.AddChild(alphaBorder);

        // 5. RGBA Channel Scrubbers (2x2 clean grid + hidden backing Sliders for range state)
        var rgbaGrid = new Grid();
        rgbaGrid.SetRowDefinitions("24,24");
        rgbaGrid.SetColumnDefinitions("*,*");
        rgbaGrid.RowSpacing = 4.0f;
        rgbaGrid.ColumnSpacing = 5.0f;

        string[] labels = new string[4];
        labels[0] = "R"; labels[1] = "G"; labels[2] = "B"; labels[3] = "A";
        string[] colors = new string[4];
        colors[0] = "#FFEF4444"; colors[1] = "#FF22C55E"; colors[2] = "#FF3B82F6"; colors[3] = "#FF94A3B8";

        for (int i = 0; i < 4; i += 1) {
            int chIdx = i;
            var sl = new Slider();
            sl.Minimum = 0.0f;
            sl.Maximum = (i < 3 && _isHdr) ? 16.0f : 1.0f;
            sl.SmallChange = 0.01f;
            sl.LargeChange = 0.1f;

            var sc = new NumericScrubber();
            sc.MinWidth = 52.0f;
            sc.Height = 23.0f;
            sc.Label = labels[i];
            sc.LabelBrush = new SolidColorBrush(colors[i]);
            sc.Minimum = 0.0f;
            sc.Maximum = (i < 3 && _isHdr) ? 16.0f : 1.0f;
            sc.Step = 0.01f;
            sc.Decimals = 2;
            sc.IsReadOnly = _isReadOnly;
            UIElement.SetGridRow(sc, i / 2);
            UIElement.SetGridColumn(sc, i % 2);

            sl.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
                self.OnChannelChangedFromSlider(chIdx, e.NewValue);
            };
            sc.ValueChanged += (object s, ValueEditLifecycleEventArgs e) => {
                self.OnChannelChangedFromScrubber(chIdx, e.NewValue, false);
            };
            sc.EditCommitted += (object s, ValueEditLifecycleEventArgs e) => {
                self.OnChannelChangedFromScrubber(chIdx, e.NewValue, true);
            };

            _sliders[i] = sl;
            _scrubbers[i] = sc;
            rgbaGrid.AddChild(sc);
        }
        chStack.AddChild(rgbaGrid);

        // 6. Quick 12-Swatch Preset Row inside Popup
        var popSwGrid = new Grid();
        popSwGrid.SetColumnDefinitions("*,*,*,*,*,*,*,*,*,*,*,*");
        popSwGrid.ColumnSpacing = 2.0f;
        string[] popPalette = new string[12];
        popPalette[0] = "#00000000"; popPalette[1] = "#FF18181A"; popPalette[2] = "#FF3A3A3F"; popPalette[3] = "#FF85858A";
        popPalette[4] = "#FFFFFFFF"; popPalette[5] = "#FFEF4444"; popPalette[6] = "#FFF59E0B"; popPalette[7] = "#FF22C55E";
        popPalette[8] = "#FF06B6D4"; popPalette[9] = "#FF38BDF8"; popPalette[10] = "#FF2563EB"; popPalette[11] = "#FFA855F7";
        for (int pi = 0; pi < 12; pi += 1) {
            string capSw = popPalette[pi];
            var pBtn = new Button();
            pBtn.Height = 16.0f;
            pBtn.Padding = new Thickness(0.0f);
            pBtn.CornerRadius = new CornerRadius(3.0f);
            pBtn.BorderThickness = new Thickness(1.0f);
            pBtn.BorderBrush = new SolidColorBrush("#FF333337");
            pBtn.SetResourceReference("BorderBrush", "Theme.Border");
            pBtn.Background = new SolidColorBrush(capSw == "#00000000" ? "#FF1E1E1E" : capSw);
            if (capSw == "#00000000") {
                pBtn.Background = Brushes.Transparent();
                CustomDrawElement transSw = null;
                transSw = new CustomDrawElement((DrawingContext dc) => {
                    float tw = (transSw != null && transSw.ActualWidth > 2.0f) ? transSw.ActualWidth : 24.0f;
                    float th = (transSw != null && transSw.ActualHeight > 2.0f) ? transSw.ActualHeight : 14.0f;
                    ColorPicker.DrawCheckerRect(dc, 0.0f, 0.0f, tw, th, 4.0f);
                });
                transSw.HorizontalAlignment = HorizontalAlignment.Stretch;
                transSw.VerticalAlignment = VerticalAlignment.Stretch;
                transSw.ClipToBounds = true;
                transSw.IsHitTestVisible = false;
                pBtn.HorizontalContentAlignment = HorizontalAlignment.Stretch;
                pBtn.VerticalContentAlignment = VerticalAlignment.Stretch;
                pBtn.Content = transSw;
            }
            pBtn.Click += (object s, RoutedEventArgs e) => {
                if (!self._isReadOnly) {
                    self.SetHexColor(capSw, true);
                }
            };
            UIElement.SetGridColumn(pBtn, pi);
            popSwGrid.AddChild(pBtn);
        }
        chStack.AddChild(popSwGrid);

        popPanel.Child = chStack;
        _popup.Child = popPanel;
        RefreshVisualsPreserveHsv();
    }

    public bool ShowInlineSpectrum {
        get { return _showInlineSpectrum; }
        set {
            if (_showInlineSpectrum == value) { return; }
            _showInlineSpectrum = value;
            if (_inlineSpectrumGrid != null) {
                _inlineSpectrumGrid.Visibility = value ? Visibility.Visible : Visibility.Collapsed;
            }
            Height = value ? 116.0f : 26.0f;
            RefreshVisualsPreserveHsv();
        }
    }

    public void TogglePopup() {
        EnsurePopupBuilt();
        if (_popup == null) { return; }
        if (!_popup.IsOpen) {
            _origR = _r; _origG = _g; _origB = _b; _origA = _a;
            if (_popup.Child != null) {
                _popup.Child.RefreshDynamicResourcesRecursive();
            }
            SyncHsvFromRgb();
            RefreshVisualsPreserveHsv();
        }
        _popup.IsOpen = !_popup.IsOpen;
    }

    public bool IsPickerPopupOpen() {
        return _popup != null && _popup.IsOpen;
    }

    public void ClosePopup() {
        if (_popup != null) { _popup.IsOpen = false; }
    }

    public TextBox HexTextBox() { return _hexBox; }
    public Border SwatchBorder() { return _swatchBtn; }
    public Button ExpandButton() { return _expandBtn; }
    public NumericScrubber ChannelScrubber(int idx) {
        if (idx < 0 || idx >= 4) { return null; }
        EnsurePopupBuilt();
        return _scrubbers[idx];
    }

    public float R { get { return _r; } set { _r = Math.Maxf(0.0f, value); RefreshVisuals(); } }
    public float G { get { return _g; } set { _g = Math.Maxf(0.0f, value); RefreshVisuals(); } }
    public float B { get { return _b; } set { _b = Math.Maxf(0.0f, value); RefreshVisuals(); } }
    public float A { get { return _a; } set { _a = Math.Clampf(value, 0.0f, 1.0f); RefreshVisuals(); } }
    public bool IsHdr {
        get { return _isHdr; }
        set {
            if (_isHdr == value) { return; }
            _isHdr = value;
            UpdateChannelRanges();
            RefreshVisuals();
        }
    }
    public bool IsMixed {
        get { return _isMixed; }
        set {
            if (_isMixed == value) { return; }
            _isMixed = value;
            RefreshVisuals();
        }
    }
    public bool IsReadOnly {
        get { return _isReadOnly; }
        set {
            _isReadOnly = value;
            if (_hexBox != null) { _hexBox.IsReadOnly = value; }
            for (int i = 0; i < 4; i += 1) {
                if (_scrubbers[i] != null) { _scrubbers[i].IsReadOnly = value; }
            }
        }
    }
    public string PropertyPath {
        get { return _propertyPath; }
        set { _propertyPath = value == null ? "" : value; }
    }

    public void SetColor(float r, float g, float b, float a, bool emit = false) {
        float maxC = _isHdr ? 64.0f : 1.0f;
        _r = Math.Clampf(r, 0.0f, maxC);
        _g = Math.Clampf(g, 0.0f, maxC);
        _b = Math.Clampf(b, 0.0f, maxC);
        _a = Math.Clampf(a, 0.0f, 1.0f);
        if (emit) { _isMixed = false; }
        RefreshVisuals();
        if (emit) {
            RaiseEdit();
            RaiseCommit();
        }
    }

    public string GetHexColor() {
        uint rB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(_r, 0.0f, 1.0f) * 255.0f), 0, 255);
        uint gB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(_g, 0.0f, 1.0f) * 255.0f), 0, 255);
        uint bB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(_b, 0.0f, 1.0f) * 255.0f), 0, 255);
        uint aB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(_a, 0.0f, 1.0f) * 255.0f), 0, 255);
        return ParseUtil.FormatArgbHex(ParseUtil.PackArgb(aB, rB, gB, bB));
    }

    public void SetHexColor(string hex, bool emit = false) {
        if (hex == null) { return; }
        string s = hex.Trim();
        if (s.Length == 0) { return; }
        string candidate = s.StartsWith("#") ? s : ("#" + s);
        uint p0 = ParseUtil.ParseHexColor(candidate, 0u);
        uint p1 = ParseUtil.ParseHexColor(candidate, 1u);
        uint parsed = 0u;
        bool ok = false;
        if (p0 == p1) {
            parsed = p0;
            ok = true;
        } else if (!s.StartsWith("#")) {
            string low = s.ToLower();
            if (low == "transparent") {
                parsed = 0u;
                ok = true;
            } else {
                uint named = ParseUtil.ParseColor(s);
                if (named != 0u) {
                    parsed = named;
                    ok = true;
                }
            }
        }
        if (!ok) {
            RefreshVisuals();
            return;
        }
        uint aB = (parsed / 16777216u) % 256u;
        uint bB = (parsed / 65536u) % 256u;
        uint gB = (parsed / 256u) % 256u;
        uint rB = parsed % 256u;
        _r = (float)rB / 255.0f;
        _g = (float)gB / 255.0f;
        _b = (float)bB / 255.0f;
        _a = (float)aB / 255.0f;
        _isMixed = false;
        RefreshVisuals();
        if (_hexBox != null) {
            _syncing = true;
            _hexBox.Text = FormatColorPayload();
            _syncing = false;
        }
        BumpPropEpoch();
        NotifyBoundPropertyChanged("HexColor", DependencyObject.BoxString(GetHexColor()));
        if (emit) {
            RaiseEdit();
            RaiseCommit();
        }
    }

    public string HexColor {
        get { return GetHexColor(); }
        set { SetHexColor(value, false); }
    }

    private void UpdateChannelRanges() {
        float maxRgb = _isHdr ? 16.0f : 1.0f;
        for (int i = 0; i < 3; i += 1) {
            if (_sliders[i] != null) { _sliders[i].Maximum = maxRgb; }
            if (_scrubbers[i] != null) { _scrubbers[i].Maximum = maxRgb; }
        }
    }

    private static string FormatF2(float v) {
        bool neg = v < 0.0f;
        float av = neg ? -v : v;
        int scaled = EditorMath.RoundToInt(av * 100.0f);
        int whole = scaled / 100;
        int frac = scaled % 100;
        string fs = EditorMath.IntToStr(frac);
        if (fs.Length < 2) { fs = "0" + fs; }
        return (neg ? "-" : "") + EditorMath.IntToStr(whole) + "." + fs;
    }

    public string FormatColorPayload() {
        if (_isHdr || _r > 1.001f || _g > 1.001f || _b > 1.001f) {
            return FormatF2(_r) + "," + FormatF2(_g) + "," + FormatF2(_b) + "," + FormatF2(_a);
        }
        uint rB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(_r * 255.0f), 0, 255);
        uint gB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(_g * 255.0f), 0, 255);
        uint bB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(_b * 255.0f), 0, 255);
        uint aB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(_a * 255.0f), 0, 255);
        return ParseUtil.FormatArgbHex(ParseUtil.PackArgb(aB, rB, gB, bB));
    }

    private void RefreshVisuals() {
        SyncHsvFromRgb();
        RefreshVisualsPreserveHsv();
    }

    private void RefreshVisualsPreserveHsv() {
        _syncing = true;
        uint rB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(_r, 0.0f, 1.0f) * 255.0f), 0, 255);
        uint gB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(_g, 0.0f, 1.0f) * 255.0f), 0, 255);
        uint bB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(_b, 0.0f, 1.0f) * 255.0f), 0, 255);
        uint aB = (uint)EditorMath.Clampi(EditorMath.RoundToInt(Math.Clampf(_a, 0.0f, 1.0f) * 255.0f), 0, 255);
        if (_swatchBtn != null) {
            if (_isMixed) {
                _swatchBtn.Background = new SolidColorBrush("#FF303034");
            } else {
                _swatchBtn.Background = new SolidColorBrush(ParseUtil.PackArgb(aB, rB, gB, bB));
            }
        }
        if (_swatchCanvas != null) { _swatchCanvas.InvalidateDraw(); }
        if (_popup != null && _popup.IsOpen) {
            if (_popCompareCanvas != null) { _popCompareCanvas.InvalidateDraw(); }
            if (_popSvCanvas != null) { _popSvCanvas.InvalidateDraw(); }
            if (_popHueCanvas != null) { _popHueCanvas.InvalidateDraw(); }
            if (_popAlphaCanvas != null) { _popAlphaCanvas.InvalidateDraw(); }
        }
        if (_showInlineSpectrum) {
            if (_inlineSvCanvas != null) { _inlineSvCanvas.InvalidateDraw(); }
            if (_inlineHueCanvas != null) { _inlineHueCanvas.InvalidateDraw(); }
            if (_inlineAlphaCanvas != null) { _inlineAlphaCanvas.InvalidateDraw(); }
        }
        if (_hdrBadge != null) {
            _hdrBadge.Visibility = _isHdr ? Visibility.Visible : Visibility.Collapsed;
        }
        if (_hexBox != null && !_hexBox.IsFocused) {
            _hexBox.PlaceholderText = _isMixed ? "—" : "#AARRGGBB";
            string targetHex = _isMixed ? "" : FormatColorPayload();
            if (_hexBox.Text != targetHex) {
                _hexBox.Text = targetHex;
            }
        }
        float[] vals = new float[4];
        vals[0] = _r; vals[1] = _g; vals[2] = _b; vals[3] = _a;
        for (int i = 0; i < 4; i += 1) {
            if (_sliders[i] != null) { _sliders[i].Value = Math.Clampf(vals[i], _sliders[i].Minimum, _sliders[i].Maximum); }
            if (_scrubbers[i] != null) {
                _scrubbers[i].IsMixed = _isMixed;
                _scrubbers[i].Value = vals[i];
            }
        }
        _syncing = false;
    }

    private ValueEditLifecycleEventArgs MakeArgs(EditLifecyclePhase phase) {
        var ev = new ValueEditLifecycleEventArgs(_propertyPath, 0.0f, _r, phase, this);
        ev.NewText = FormatColorPayload();
        ev.ColorR = _r;
        ev.ColorG = _g;
        ev.ColorB = _b;
        ev.ColorA = _a;
        ev.ValueY = _g;
        ev.ValueZ = _b;
        ev.ValueW = _a;
        ev.FloatW = _a;
        return ev;
    }

    internal void RaiseEdit() { ColorChanged(this, MakeArgs(EditLifecyclePhase.Change)); }
    internal void RaiseCommit() { EditCommitted(this, MakeArgs(EditLifecyclePhase.Commit)); }

    internal void OnChannelChangedFromSlider(int chIdx, float val) {
        if (_syncing || _isReadOnly) { return; }
        _isMixed = false;
        if (chIdx == 0) { _r = val; }
        else if (chIdx == 1) { _g = val; }
        else if (chIdx == 2) { _b = val; }
        else { _a = Math.Clampf(val, 0.0f, 1.0f); }
        RefreshVisuals();
        RaiseEdit();
    }

    internal void OnChannelChangedFromScrubber(int chIdx, float val, bool commit) {
        if (_syncing || _isReadOnly) { return; }
        _isMixed = false;
        if (chIdx == 0) { _r = Math.Maxf(0.0f, val); }
        else if (chIdx == 1) { _g = Math.Maxf(0.0f, val); }
        else if (chIdx == 2) { _b = Math.Maxf(0.0f, val); }
        else { _a = Math.Clampf(val, 0.0f, 1.0f); }
        RefreshVisuals();
        if (commit) {
            RaiseEdit();
            RaiseCommit();
        } else {
            RaiseEdit();
        }
    }

    internal void CommitHexInput(bool fromLostFocus = false) {
        if (_syncing || _isReadOnly || _hexBox == null) { return; }
        string txt = _hexBox.Text == null ? "" : _hexBox.Text.Trim();
        if (txt.Length == 0 || txt == "—") {
            RefreshVisuals();
            return;
        }
        if (fromLostFocus && txt == _hexFocusStartText) {
            RefreshVisuals();
            return;
        }
        if (txt.StartsWith("#")) {
            uint parsed = ParseUtil.ParseHexColor(txt, 0u);
            if (parsed == 0u && txt != "#00000000" && txt != "#0000") {
                RefreshVisuals();
                return;
            }
            uint aB = (parsed / 16777216u) % 256u;
            uint bB = (parsed / 65536u) % 256u;
            uint gB = (parsed / 256u) % 256u;
            uint rB = parsed % 256u;
            _r = (float)rB / 255.0f;
            _g = (float)gB / 255.0f;
            _b = (float)bB / 255.0f;
            _a = (float)aB / 255.0f;
            _isMixed = false;
            RefreshVisuals();
            _hexFocusStartText = FormatColorPayload();
            RaiseEdit();
            RaiseCommit();
            return;
        }
        string[] parts = txt.Split(",");
        if (parts.Length >= 3) {
            float maxC = _isHdr ? 64.0f : 1.0f;
            _r = Math.Clampf(ParseUtil.ParseFloat(parts[0], _r), 0.0f, maxC);
            _g = Math.Clampf(ParseUtil.ParseFloat(parts[1], _g), 0.0f, maxC);
            _b = Math.Clampf(ParseUtil.ParseFloat(parts[2], _b), 0.0f, maxC);
            if (parts.Length >= 4) {
                _a = Math.Clampf(ParseUtil.ParseFloat(parts[3], _a), 0.0f, 1.0f);
            }
            _isMixed = false;
            RefreshVisuals();
            _hexFocusStartText = FormatColorPayload();
            RaiseEdit();
            RaiseCommit();
            return;
        }
        RefreshVisuals();
    }

    public override bool SetPropertyValue(string propName, DependencyObject value) {
        if (propName == "HexColor") { SetHexColor(DependencyObject.UnboxString(value, "#FFFFFFFF"), false); return true; }
        if (propName == "R") { R = DependencyObject.UnboxFloat(value, 1.0f); return true; }
        if (propName == "G") { G = DependencyObject.UnboxFloat(value, 1.0f); return true; }
        if (propName == "B") { B = DependencyObject.UnboxFloat(value, 1.0f); return true; }
        if (propName == "A") { A = DependencyObject.UnboxFloat(value, 1.0f); return true; }
        if (propName == "IsHdr") { IsHdr = DependencyObject.UnboxBool(value, false); return true; }
        if (propName == "IsMixed") { IsMixed = DependencyObject.UnboxBool(value, false); return true; }
        if (propName == "IsReadOnly") { IsReadOnly = DependencyObject.UnboxBool(value, false); return true; }
        if (propName == "PropertyPath") { PropertyPath = DependencyObject.UnboxString(value, ""); return true; }
        return base.SetPropertyValue(propName, value);
    }

    public override DependencyObject GetPropertyValue(string propName) {
        if (propName == "HexColor") { return DependencyObject.BoxString(GetHexColor()); }
        if (propName == "R") { return DependencyObject.BoxFloat(_r); }
        if (propName == "G") { return DependencyObject.BoxFloat(_g); }
        if (propName == "B") { return DependencyObject.BoxFloat(_b); }
        if (propName == "A") { return DependencyObject.BoxFloat(_a); }
        if (propName == "IsHdr") { return DependencyObject.BoxBool(_isHdr); }
        if (propName == "IsMixed") { return DependencyObject.BoxBool(_isMixed); }
        if (propName == "IsReadOnly") { return DependencyObject.BoxBool(_isReadOnly); }
        if (propName == "PropertyPath") { return DependencyObject.BoxString(_propertyPath); }
        return base.GetPropertyValue(propName);
    }
}

// ============================================================================
// 2. ViewportSurface (Zero-Copy External FBO Texture Host + Gizmo Canvas)
// ============================================================================

public class ViewportSurface : ContentControl {
    private string _textureUri = "viewport://scene";
    private Stretch _stretch = Stretch.Fill;
    private string _overlayBadgeText = "";
    private Grid _hostGrid;
    private Image _fboImage;
    private CustomDrawElement _gizmoLayer;
    private Border _badgeBorder;
    private TextBlock _badgeText;
    private ContentPresenter _overlayPresenter;
    private bool _isPointerCaptured = false;

    public event ViewportInputEventHandler ViewportPointerDown;
    public event ViewportInputEventHandler ViewportPointerMove;
    public event ViewportInputEventHandler ViewportPointerUp;
    public event ViewportInputEventHandler ViewportWheel;

    public ViewportSurface() : base() {
        Focusable = true;
        ClipToBounds = true;
        Background = new SolidColorBrush("#FF141416");
        SetResourceReference("Background", "Theme.BgDeep");

        _hostGrid = new Grid();
        _hostGrid.IsHitTestVisible = false;
        AddChild(_hostGrid);

        _fboImage = new Image();
        _fboImage.Stretch = _stretch;
        _fboImage.Source = _textureUri;
        _fboImage.IsHitTestVisible = false;
        _hostGrid.AddChild(_fboImage);

        _gizmoLayer = new CustomDrawElement();
        _gizmoLayer.IsHitTestVisible = false;
        _hostGrid.AddChild(_gizmoLayer);

        _overlayPresenter = new ContentPresenter();
        _overlayPresenter.IsHitTestVisible = false;
        _hostGrid.AddChild(_overlayPresenter);

        _badgeBorder = new Border();
        _badgeBorder.Background = new SolidColorBrush("#E81E1E1E");
        _badgeBorder.SetResourceReference("Background", "Theme.OverlayBg");
        _badgeBorder.BorderBrush = new SolidColorBrush("#FF333337");
        _badgeBorder.SetResourceReference("BorderBrush", "Theme.Border");
        _badgeBorder.BorderThickness = new Thickness(1.0f);
        _badgeBorder.CornerRadius = new CornerRadius(4.0f);
        _badgeBorder.Padding = new Thickness(8.0f, 3.0f, 8.0f, 3.0f);
        _badgeBorder.Margin = new Thickness(8.0f);
        _badgeBorder.HorizontalAlignment = HorizontalAlignment.Right;
        _badgeBorder.VerticalAlignment = VerticalAlignment.Top;
        _badgeBorder.IsHitTestVisible = false;
        _badgeBorder.Visibility = Visibility.Collapsed;

        _badgeText = new TextBlock();
        _badgeText.FontSize = 11.0f;
        _badgeText.Foreground = new SolidColorBrush("#FF85858A");
        _badgeText.SetResourceReference("Foreground", "Theme.TextMuted");
        _badgeBorder.Child = _badgeText;
        _hostGrid.AddChild(_badgeBorder);
    }

    public override string GetTypeName() { return "ViewportSurface"; }

    protected override void OnContentChanged(object oldVal, object newVal) {
        bool hasOverlay = (newVal != null);
        if (_hostGrid != null) { _hostGrid.IsHitTestVisible = hasOverlay; }
        if (_overlayPresenter != null) {
            _overlayPresenter.IsHitTestVisible = hasOverlay;
            _overlayPresenter.Content = newVal;
        }
    }

    public string TextureUri {
        get { return _textureUri; }
        set {
            _textureUri = value == null ? "" : value;
            if (_fboImage != null) { _fboImage.Source = _textureUri; }
            BumpPropEpoch();
        }
    }

    public Stretch Stretch {
        get { return _stretch; }
        set {
            _stretch = value;
            if (_fboImage != null) { _fboImage.Stretch = _stretch; }
        }
    }

    public string OverlayBadgeText {
        get { return _overlayBadgeText; }
        set {
            _overlayBadgeText = value == null ? "" : value;
            if (_badgeText != null) { _badgeText.Text = _overlayBadgeText; }
            if (_badgeBorder != null) {
                _badgeBorder.Visibility = _overlayBadgeText.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
            }
        }
    }

    public CustomDrawElement GizmoLayer() { return _gizmoLayer; }

    public Action<DrawingContext> GizmoRenderCallback {
        get { return _gizmoLayer != null ? _gizmoLayer.RenderCallback : null; }
        set { if (_gizmoLayer != null) { _gizmoLayer.RenderCallback = value; } }
    }

    public void InvalidateGizmos() {
        if (_gizmoLayer != null) { _gizmoLayer.InvalidateDraw(); }
    }

    public void InvalidateTexture() {
        if (_fboImage != null && _textureUri != null && _textureUri.Length > 0) {
            _fboImage.Source = _textureUri;
        }
        if (_gizmoLayer != null) { _gizmoLayer.InvalidateDraw(); }
        BumpPropEpoch();
    }

    private ViewportInputEventArgs MakeViewportArgs(float screenX, float screenY, int button, int mods, float wheelY, float wheelX = 0.0f) {
        float lx = screenX;
        float ly = screenY;
        if (ParseUtil.IsValidHandle(__nativeHandle)) {
            lx = Visual_ScreenToLocal(__nativeHandle, screenX, screenY, 0);
            ly = Visual_ScreenToLocal(__nativeHandle, screenX, screenY, 1);
        }
        float vw = Math.Maxf(1.0f, ActualWidth);
        float vh = Math.Maxf(1.0f, ActualHeight);
        var ev = new ViewportInputEventArgs();
        ev.Source = this;
        ev.LocalX = lx;
        ev.LocalY = ly;
        ev.NormalizedX = Math.Clampf(lx / vw, 0.0f, 1.0f);
        ev.NormalizedY = Math.Clampf(ly / vh, 0.0f, 1.0f);
        float normWheel = Math.Absf(wheelY) >= 20.0f ? (wheelY / 120.0f) : wheelY;
        float normWheelX = Math.Absf(wheelX) >= 20.0f ? (wheelX / 120.0f) : wheelX;
        ev.Button = button;
        ev.Modifiers = mods;
        ev.WheelDelta = normWheel;
        ev.WheelDeltaX = normWheelX;
        return ev;
    }

    public override void OnMouseLeftButtonDown(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonDown(e);
        if (e != null && e.Handled) { return; }
        Focus();
        _isPointerCaptured = true;
        CaptureMouse();
        ViewportInputEventArgs args = MakeViewportArgs(e.X, e.Y, 0, e.Modifiers, 0.0f);
        args.ClickCount = e.ClickCount;
        ViewportPointerDown(this, args);
        if (e != null) { e.Handled = true; }
    }

    public override void OnMouseRightButtonDown(MouseButtonEventArgs e) {
        base.OnMouseRightButtonDown(e);
        if (e != null && e.Handled) { return; }
        Focus();
        _isPointerCaptured = true;
        CaptureMouse();
        ViewportInputEventArgs args = MakeViewportArgs(e.X, e.Y, 1, e.Modifiers, 0.0f);
        args.ClickCount = e.ClickCount;
        ViewportPointerDown(this, args);
        if (e != null) { e.Handled = true; }
    }

    public override void OnMouseMiddleButtonDown(MouseButtonEventArgs e) {
        base.OnMouseMiddleButtonDown(e);
        if (e != null && e.Handled) { return; }
        Focus();
        _isPointerCaptured = true;
        CaptureMouse();
        ViewportInputEventArgs args = MakeViewportArgs(e.X, e.Y, 2, e.Modifiers, 0.0f);
        args.ClickCount = e.ClickCount;
        ViewportPointerDown(this, args);
        if (e != null) { e.Handled = true; }
    }

    public override void OnMouseMove(MouseEventArgs e) {
        base.OnMouseMove(e);
        if (e != null && e.Handled) { return; }
        ViewportPointerMove(this, MakeViewportArgs(e.X, e.Y, 0, e.Modifiers, 0.0f));
        if (e != null && _isPointerCaptured) { e.Handled = true; }
    }

    // Hosts may end a captured editing gesture at the surface boundary.
    public void EndPointerCapture() {
        if (!_isPointerCaptured) { return; }
        _isPointerCaptured = false;
        ReleaseMouseCapture();
    }

    public override void OnMouseLeftButtonUp(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonUp(e);
        EndPointerCapture();
        if (e != null && e.Handled) { return; }
        ViewportPointerUp(this, MakeViewportArgs(e.X, e.Y, 0, e.Modifiers, 0.0f));
    }

    public override void OnMouseRightButtonUp(MouseButtonEventArgs e) {
        base.OnMouseRightButtonUp(e);
        EndPointerCapture();
        if (e != null && e.Handled) { return; }
        ViewportPointerUp(this, MakeViewportArgs(e.X, e.Y, 1, e.Modifiers, 0.0f));
    }

    public override void OnMouseMiddleButtonUp(MouseButtonEventArgs e) {
        base.OnMouseMiddleButtonUp(e);
        EndPointerCapture();
        if (e != null && e.Handled) { return; }
        ViewportPointerUp(this, MakeViewportArgs(e.X, e.Y, 2, e.Modifiers, 0.0f));
    }

    public override void OnMouseWheel(MouseWheelEventArgs e) {
        base.OnMouseWheel(e);
        if (e != null && e.Handled) { return; }
        float rawDeltaY = e.DeltaY;
        if (Math.Absf(rawDeltaY) < 0.0001f) { rawDeltaY = e.Delta; }
        float rawDeltaX = e.DeltaX;
        ViewportWheel(this, MakeViewportArgs(e.X, e.Y, 0, e.Modifiers, rawDeltaY, rawDeltaX));
        if (e != null) { e.Handled = true; }
    }

    public override bool SetPropertyValue(string propName, DependencyObject value) {
        if (propName == "TextureUri") { TextureUri = DependencyObject.UnboxString(value, ""); return true; }
        if (propName == "OverlayBadgeText") { OverlayBadgeText = DependencyObject.UnboxString(value, ""); return true; }
        return base.SetPropertyValue(propName, value);
    }

    public override DependencyObject GetPropertyValue(string propName) {
        if (propName == "TextureUri") { return DependencyObject.BoxString(_textureUri); }
        if (propName == "OverlayBadgeText") { return DependencyObject.BoxString(_overlayBadgeText); }
        return base.GetPropertyValue(propName);
    }
}

// ============================================================================
// 3. DockingWorkspace / DockSplitNode / DockTabGroup / DockPane
// ============================================================================

public enum DockZone {
    Center = 0,
    Left = 1,
    Right = 2,
    Top = 3,
    Bottom = 4
}
