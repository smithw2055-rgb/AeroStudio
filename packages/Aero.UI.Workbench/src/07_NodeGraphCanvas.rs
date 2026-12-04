module Aero.UI.Workbench;
import Aero.UI;
import Aero.Native;
import RealScript.Math;

// ============================================================================
// 6. NodeGraphCanvas (Infinite Pan/Zoom Graph + Cubic Bezier SDF Wires)
// ============================================================================

public class NodeGraphNodeData : DependencyObject {
    public string NodeId { get; set; } = "";
    public string Title { get; set; } = "State";
    public float X { get; set; } = 80.0f;
    public float Y { get; set; } = 80.0f;
    public float Width { get; set; } = 160.0f;
    public float Height { get; set; } = 76.0f;
    public uint AccentRgba { get; set; } = 4278355143u;
    public string[] Inputs { get; set; }
    public string[] Outputs { get; set; }

    public NodeGraphNodeData() {
        AccentRgba = ParseUtil.PackArgb(255u, 2u, 132u, 199u);
        Inputs = new string[0];
        Outputs = new string[0];
    }
    public NodeGraphNodeData(string id, string title, float x, float y) {
        AccentRgba = ParseUtil.PackArgb(255u, 2u, 132u, 199u);
        Inputs = new string[0];
        Outputs = new string[0];
        NodeId = id == null ? "" : id;
        Title = title == null ? "Node" : title;
        X = x;
        Y = y;
    }
}

public class NodeGraphLinkData : DependencyObject {
    public string FromNodeId { get; set; } = "";
    public int FromPinIndex { get; set; } = 0;
    public string ToNodeId { get; set; } = "";
    public int ToPinIndex { get; set; } = 0;
    public uint WireRgba { get; set; } = 4281908728u;

    public NodeGraphLinkData() {
        WireRgba = ParseUtil.PackArgb(255u, 56u, 189u, 248u);
    }
    public NodeGraphLinkData(string fromNode, int fromPin, string toNode, int toPin) {
        WireRgba = ParseUtil.PackArgb(255u, 56u, 189u, 248u);
        FromNodeId = fromNode == null ? "" : fromNode;
        FromPinIndex = fromPin;
        ToNodeId = toNode == null ? "" : toNode;
        ToPinIndex = toPin;
    }
}

public class NodeGraphCanvas : Control {
    private NodeGraphNodeData[] _nodes;
    private NodeGraphLinkData[] _links;
    private string _themeMode = "DarkSlate";
    private float _panX = 0.0f;
    private float _panY = 0.0f;
    private float _zoom = 1.0f;
    private int _selectedNodeIdx = -1;
    private bool _draggingNode = false;
    private bool _panning = false;
    private float _lastMouseX = 0.0f;
    private float _lastMouseY = 0.0f;
    private CustomDrawElement _canvas;

    public event EventHandler GraphModified;

    public NodeGraphCanvas() : base() {
        Focusable = true;
        ClipToBounds = true;
        Background = new SolidColorBrush("#FF141416");
        SetResourceReference("Background", "Theme.BgDeep");
        _nodes = new NodeGraphNodeData[0];
        _links = new NodeGraphLinkData[0];

        NodeGraphCanvas self = this;
        _canvas = new CustomDrawElement((DrawingContext dc) => { self.RenderGraph(dc); });
        _canvas.IsHitTestVisible = false;
        AddChild(_canvas);
    }

    public override string GetTypeName() { return "NodeGraphCanvas"; }

    public void SetThemeMode(string themeId) {
        _themeMode = (themeId == null || themeId.Length == 0) ? "DarkSlate" : themeId;
        InvalidateGraph();
    }

    public float PanX { get { return _panX; } set { _panX = value; InvalidateGraph(); } }
    public float PanY { get { return _panY; } set { _panY = value; InvalidateGraph(); } }
    public float Zoom { get { return _zoom; } set { _zoom = Math.Clampf(value, 0.25f, 2.5f); InvalidateGraph(); } }
    public int SelectedNodeIndex { get { return _selectedNodeIdx; } }

    public void SetGraph(NodeGraphNodeData[] nodes, NodeGraphLinkData[] links) {
        _nodes = nodes == null ? new NodeGraphNodeData[0] : nodes;
        _links = links == null ? new NodeGraphLinkData[0] : links;
        InvalidateGraph();
    }

    public void AddNode(NodeGraphNodeData node) {
        if (node == null) { return; }
        _nodes.Push(node);
        InvalidateGraph();
    }

    public void AddLink(NodeGraphLinkData link) {
        if (link == null) { return; }
        _links.Push(link);
        InvalidateGraph();
    }

    public void InvalidateGraph() {
        if (_canvas != null) { _canvas.InvalidateDraw(); }
    }

    private NodeGraphNodeData FindNode(string id) {
        for (int i = 0; i < _nodes.Length; i += 1) {
            if (_nodes[i].NodeId == id) { return _nodes[i]; }
        }
        return null;
    }

    private void DrawBezierWire(DrawingContext dc, float x0, float y0, float x3, float y3, uint rgba) {
        float dist = Math.Maxf(40.0f, Math.Absf(x3 - x0) * 0.5f);
        float x1 = x0 + dist;
        float y1 = y0;
        float x2 = x3 - dist;
        float y2 = y3;
        int segs = 16;
        float prevX = x0;
        float prevY = y0;
        for (int s = 1; s <= segs; s += 1) {
            float t = (float)s / (float)segs;
            float u = 1.0f - t;
            float bx = u * u * u * x0 + 3.0f * u * u * t * x1 + 3.0f * u * t * t * x2 + t * t * t * x3;
            float by = u * u * u * y0 + 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t * y3;
            dc.DrawLine(prevX, prevY, bx, by, rgba, 2.2f);
            prevX = bx;
            prevY = by;
        }
    }

    internal void RenderGraph(DrawingContext dc) {
        float w = Math.Maxf(100.0f, ActualWidth > 0.0f ? ActualWidth : 640.0f);
        float h = Math.Maxf(100.0f, ActualHeight > 0.0f ? ActualHeight : 360.0f);

        bool isLight = (_themeMode == "Light");
        bool isMid = (_themeMode == "Midnight");
        bool isHc = (_themeMode == "HighContrast");

        uint colBg = isLight ? ParseUtil.PackArgb(255u, 226u, 232u, 240u)
                   : (isMid ? ParseUtil.PackArgb(255u, 5u, 8u, 17u)
                   : (isHc ? ParseUtil.PackArgb(255u, 0u, 0u, 0u)
                   : ParseUtil.PackArgb(255u, 20u, 20u, 22u)));
        uint colGrid = isLight ? ParseUtil.PackArgb(255u, 203u, 213u, 225u)
                     : (isMid ? ParseUtil.PackArgb(255u, 19u, 28u, 46u)
                     : (isHc ? ParseUtil.PackArgb(255u, 48u, 48u, 48u)
                     : ParseUtil.PackArgb(255u, 32u, 32u, 36u)));
        uint colNodeBg = isLight ? ParseUtil.PackArgb(248u, 255u, 255u, 255u)
                       : (isMid ? ParseUtil.PackArgb(242u, 15u, 23u, 42u)
                       : (isHc ? ParseUtil.PackArgb(255u, 16u, 16u, 16u)
                       : ParseUtil.PackArgb(242u, 30u, 30u, 34u)));
        uint colSel = isLight ? ParseUtil.PackArgb(255u, 37u, 99u, 235u)
                    : (isHc ? ParseUtil.PackArgb(255u, 0u, 229u, 255u)
                    : ParseUtil.PackArgb(255u, 56u, 189u, 248u));
        uint colBorder = isLight ? ParseUtil.PackArgb(255u, 148u, 163u, 184u)
                       : (isHc ? ParseUtil.PackArgb(255u, 255u, 255u, 255u)
                       : ParseUtil.PackArgb(255u, 62u, 62u, 68u));
        uint colTitle = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
        uint colPinOut = isLight ? ParseUtil.PackArgb(255u, 22u, 163u, 74u) : ParseUtil.PackArgb(255u, 52u, 211u, 153u);
        uint colPinText = isLight ? ParseUtil.PackArgb(255u, 30u, 41u, 59u)
                        : (isHc ? ParseUtil.PackArgb(255u, 255u, 255u, 255u)
                        : ParseUtil.PackArgb(255u, 203u, 213u, 225u));

        dc.FillRect(0.0f, 0.0f, w, h, colBg);

        float step = 32.0f * _zoom;
        if (step >= 8.0f) {
            float ox = _panX - EditorMath.Floorf(_panX / step) * step;
            float oy = _panY - EditorMath.Floorf(_panY / step) * step;
            for (float gx = ox; gx < w; gx += step) {
                dc.DrawLine(gx, 0.0f, gx, h, colGrid, 1.0f);
            }
            for (float gy = oy; gy < h; gy += step) {
                dc.DrawLine(0.0f, gy, w, gy, colGrid, 1.0f);
            }
        }

        dc.PushTransform(_panX, _panY, _zoom, _zoom, 0.0f);

        for (int li = 0; li < _links.Length; li += 1) {
            NodeGraphLinkData lnk = _links[li];
            NodeGraphNodeData src = FindNode(lnk.FromNodeId);
            NodeGraphNodeData dst = FindNode(lnk.ToNodeId);
            if (src != null && dst != null) {
                float sx = src.X + src.Width;
                float sy = src.Y + 38.0f + (float)lnk.FromPinIndex * 18.0f;
                float dx = dst.X;
                float dy = dst.Y + 38.0f + (float)lnk.ToPinIndex * 18.0f;
                DrawBezierWire(dc, sx, sy, dx, dy, lnk.WireRgba);
            }
        }

        float viewMinX = (-_panX) / _zoom - 40.0f;
        float viewMinY = (-_panY) / _zoom - 40.0f;
        float viewMaxX = (w - _panX) / _zoom + 40.0f;
        float viewMaxY = (h - _panY) / _zoom + 40.0f;

        for (int ni = 0; ni < _nodes.Length; ni += 1) {
            NodeGraphNodeData nd = _nodes[ni];
            if (nd.X + nd.Width < viewMinX || nd.X > viewMaxX ||
                nd.Y + nd.Height < viewMinY || nd.Y > viewMaxY) {
                continue;
            }
            bool sel = (ni == _selectedNodeIdx);
            dc.FillRoundedRect(nd.X, nd.Y, nd.Width, nd.Height, 6.0f, 6.0f, colNodeBg);
            dc.FillRoundedRect(nd.X, nd.Y, nd.Width, 24.0f, 6.0f, 6.0f, nd.AccentRgba);
            dc.StrokeRoundedRect(nd.X, nd.Y, nd.Width, nd.Height, 6.0f, 6.0f, sel ? colSel : colBorder, sel ? 2.0f : 1.0f);
            dc.DrawText(nd.Title, nd.X + 8.0f, nd.Y + 4.0f, nd.Width - 16.0f, 20.0f, FontFamily, 12.0f, colTitle);

            for (int pi = 0; pi < nd.Inputs.Length; pi += 1) {
                float py = nd.Y + 38.0f + (float)pi * 18.0f;
                dc.FillEllipse(nd.X, py, 4.5f, 4.5f, colSel);
                dc.DrawText(nd.Inputs[pi], nd.X + 8.0f, py - 7.0f, nd.Width * 0.5f, 16.0f, FontFamily, 11.0f, colPinText);
            }
            for (int po = 0; po < nd.Outputs.Length; po += 1) {
                float py = nd.Y + 38.0f + (float)po * 18.0f;
                dc.FillEllipse(nd.X + nd.Width, py, 4.5f, 4.5f, colPinOut);
                dc.DrawText(nd.Outputs[po], nd.X + nd.Width * 0.45f, py - 7.0f, nd.Width * 0.5f - 8.0f, 16.0f, FontFamily, 11.0f, colPinText, HorizontalAlignment.Right);
            }
        }

        dc.PopTransform();
    }

    public override void OnMouseLeftButtonDown(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonDown(e);
        Focus();
        float lx = ParseUtil.IsValidHandle(__nativeHandle) ? Visual_ScreenToLocal(__nativeHandle, e.X, e.Y, 0) : e.X;
        float ly = ParseUtil.IsValidHandle(__nativeHandle) ? Visual_ScreenToLocal(__nativeHandle, e.X, e.Y, 1) : e.Y;
        float gx = (lx - _panX) / _zoom;
        float gy = (ly - _panY) / _zoom;

        _selectedNodeIdx = -1;
        for (int i = _nodes.Length - 1; i >= 0; i -= 1) {
            NodeGraphNodeData nd = _nodes[i];
            if (gx >= nd.X && gx <= nd.X + nd.Width && gy >= nd.Y && gy <= nd.Y + nd.Height) {
                _selectedNodeIdx = i;
                break;
            }
        }
        _lastMouseX = e.X;
        _lastMouseY = e.Y;
        if (_selectedNodeIdx >= 0) {
            _draggingNode = true;
        } else {
            _panning = true;
        }
        CaptureMouse();
        InvalidateGraph();
        e.Handled = true;
    }

    public override void OnMouseRightButtonDown(MouseButtonEventArgs e) {
        base.OnMouseRightButtonDown(e);
        _panning = true;
        _lastMouseX = e.X;
        _lastMouseY = e.Y;
        CaptureMouse();
        e.Handled = true;
    }

    public override void OnMouseMove(MouseEventArgs e) {
        base.OnMouseMove(e);
        float dx = e.X - _lastMouseX;
        float dy = e.Y - _lastMouseY;
        _lastMouseX = e.X;
        _lastMouseY = e.Y;
        if (_draggingNode && _selectedNodeIdx >= 0 && _selectedNodeIdx < _nodes.Length) {
            _nodes[_selectedNodeIdx].X += dx / _zoom;
            _nodes[_selectedNodeIdx].Y += dy / _zoom;
            InvalidateGraph();
            GraphModified(this, EventArgs.Empty());
        } else if (_panning) {
            _panX += dx;
            _panY += dy;
            InvalidateGraph();
        }
    }

    public override void OnMouseLeftButtonUp(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonUp(e);
        _draggingNode = false;
        _panning = false;
        ReleaseMouseCapture();
    }

    public override void OnMouseRightButtonUp(MouseButtonEventArgs e) {
        base.OnMouseRightButtonUp(e);
        _panning = false;
        ReleaseMouseCapture();
    }

    public override void OnMouseWheel(MouseWheelEventArgs e) {
        base.OnMouseWheel(e);
        float rawDelta = e.Delta;
        if (Math.Absf(rawDelta) < 0.0001f) { return; }
        float normWheel = Math.Absf(rawDelta) >= 20.0f ? (rawDelta / 120.0f) : rawDelta;
        normWheel = Math.Clampf(normWheel, -4.0f, 4.0f);
        float lx = ParseUtil.IsValidHandle(__nativeHandle) ? Visual_ScreenToLocal(__nativeHandle, e.X, e.Y, 0) : e.X;
        float ly = ParseUtil.IsValidHandle(__nativeHandle) ? Visual_ScreenToLocal(__nativeHandle, e.X, e.Y, 1) : e.Y;
        float oldZoom = _zoom;
        float gx = (lx - _panX) / oldZoom;
        float gy = (ly - _panY) / oldZoom;
        float factor = normWheel > 0.0f ? (1.0f + 0.1f * normWheel) : (1.0f / (1.0f - 0.1f * normWheel));
        float newZoom = Math.Clampf(oldZoom * factor, 0.25f, 2.5f);
        _zoom = newZoom;
        _panX = lx - gx * newZoom;
        _panY = ly - gy * newZoom;
        InvalidateGraph();
        e.Handled = true;
    }
}

