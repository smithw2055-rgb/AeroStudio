module Aero.UI.Workbench;
import Aero.UI;
import Aero.Native;
import RealScript.Math;

// ============================================================================
// Aero.UI Workbench & EditorKit Controls (Sorted after VisualPrimitives.rs)
//   1. EditorMath & ValueEditLifecycleEventArgs
//   2. NumericScrubber, Vector2Field, Vector3Field
//   3. ViewportSurface (Zero-Copy External GPU FBO Texture Host + Gizmo Layer)
//   4. DockingWorkspace, DockSplitNode, DockTabGroup, DockPane
//   5. CodeEditorView (Virtualized Multi-Color Syntax Code Workbench + Gutter/IME)
//   6. PropertyGrid & InspectorPropertyItem (Reflection Inspector + Override Bar)
//   7. NodeGraphCanvas (Infinite Pan/Zoom Graph + Cubic Bezier SDF Wires)
// ============================================================================

public static class EditorMath {
    public static int Maxi(int a, int b) { return a > b ? a : b; }
    public static int Mini(int a, int b) { return a < b ? a : b; }
    public static int Clampi(int v, int lo, int hi) {
        if (v < lo) { return lo; }
        if (v > hi) { return hi; }
        return v;
    }
    public static int RoundToInt(float v) {
        if (v >= 0.0f) { return (int)(v + 0.5f); }
        return (int)(v - 0.5f);
    }
    public static float Floorf(float v) {
        int iv = (int)v;
        if ((float)iv > v) { return (float)(iv - 1); }
        return (float)iv;
    }
    public static string DigitChar(int d) {
        int r = d % 10;
        if (r == 0) { return "0"; }
        if (r == 1) { return "1"; }
        if (r == 2) { return "2"; }
        if (r == 3) { return "3"; }
        if (r == 4) { return "4"; }
        if (r == 5) { return "5"; }
        if (r == 6) { return "6"; }
        if (r == 7) { return "7"; }
        if (r == 8) { return "8"; }
        return "9";
    }
    public static string IntToStr(int v) {
        if (v == 0) { return "0"; }
        if (v <= (-2147483647 - 1)) { return "-2147483648"; }
        bool neg = v < 0;
        int n = neg ? -v : v;
        string res = "";
        while (n > 0) {
            res = DigitChar(n % 10) + res;
            n = n / 10;
        }
        return neg ? ("-" + res) : res;
    }
    public static string JoinLines(string[] lines) {
        if (lines == null || lines.Length == 0) { return ""; }
        string acc = lines[0] == null ? "" : lines[0];
        for (int i = 1; i < lines.Length; i += 1) {
            acc = acc + "\n" + (lines[i] == null ? "" : lines[i]);
        }
        return acc;
    }
}

public enum EditLifecyclePhase {
    Begin = 0,
    Change = 1,
    Commit = 2,
    Cancel = 3
}

public class ValueEditLifecycleEventArgs : RoutedEventArgs {
    public string PropertyPath { get; set; } = "";
    public float OldValue { get; set; } = 0.0f;
    public float NewValue { get; set; } = 0.0f;
    public string OldText { get; set; } = "";
    public string NewText { get; set; } = "";
    public EditLifecyclePhase Phase { get; set; } = EditLifecyclePhase.Change;
    public float FloatW { get; set; } = 0.0f;
    public float ValueY { get; set; } = 0.0f;
    public float ValueZ { get; set; } = 0.0f;
    public float ValueW { get; set; } = 0.0f;
    public float ColorR { get; set; } = 0.0f;
    public float ColorG { get; set; } = 0.0f;
    public float ColorB { get; set; } = 0.0f;
    public float ColorA { get; set; } = 1.0f;
    public int IntValue { get; set; } = 0;

    public ValueEditLifecycleEventArgs() : base("ValueEdit") {}
    public ValueEditLifecycleEventArgs(
        string propPath,
        float oldVal,
        float newVal,
        EditLifecyclePhase phase,
        object source = null) : base("ValueEdit", source) {
        PropertyPath = propPath == null ? "" : propPath;
        OldValue = oldVal;
        NewValue = newVal;
        Phase = phase;
    }
}

public delegate void ValueEditEventHandler(object sender, ValueEditLifecycleEventArgs e);

public class PropertyCardActionEventArgs : RoutedEventArgs {
    public string GroupKey { get; set; } = "";
    public string Category { get; set; } = "";
    public string Action { get; set; } = "";
    public bool IsEnabled { get; set; } = true;

    public PropertyCardActionEventArgs() : base("PropertyCardAction") {}
    public PropertyCardActionEventArgs(string groupKey, string category, string action, object source = null)
        : base("PropertyCardAction", source) {
        GroupKey = groupKey == null ? "" : groupKey;
        Category = category == null ? "" : category;
        Action = action == null ? "" : action;
    }
}

public delegate void PropertyCardActionEventHandler(object sender, PropertyCardActionEventArgs e);

public class PropertyCardEnabledEventArgs : RoutedEventArgs {
    public string GroupKey { get; set; } = "";
    public string Category { get; set; } = "";
    public bool IsEnabled { get; set; } = true;

    public PropertyCardEnabledEventArgs() : base("PropertyCardEnabled") {}
    public PropertyCardEnabledEventArgs(string groupKey, string category, bool enabled, object source = null)
        : base("PropertyCardEnabled", source) {
        GroupKey = groupKey == null ? "" : groupKey;
        Category = category == null ? "" : category;
        IsEnabled = enabled;
    }
}

public delegate void PropertyCardEnabledEventHandler(object sender, PropertyCardEnabledEventArgs e);

public class DockPaneCloseEventArgs : RoutedEventArgs {
    public string PaneId { get; set; } = "";
    public bool Cancel { get; set; } = false;

    public DockPaneCloseEventArgs() : base("DockPaneClose") {}
    public DockPaneCloseEventArgs(string paneId, bool cancel = false, object source = null)
        : base("DockPaneClose", source) {
        PaneId = paneId == null ? "" : paneId;
        Cancel = cancel;
    }
}

public delegate void DockPaneCloseEventHandler(object sender, DockPaneCloseEventArgs e);

public class PropertyAssetActionEventArgs : RoutedEventArgs {
    public string PropertyPath { get; set; } = "";
    public string Action { get; set; } = "";
    public string AssetFilter { get; set; } = "";
    public string AssetPath { get; set; } = "";

    public PropertyAssetActionEventArgs() : base("PropertyAssetAction") {}
    public PropertyAssetActionEventArgs(string propPath, string action, string filter, string path, object source = null)
        : base("PropertyAssetAction", source) {
        PropertyPath = propPath == null ? "" : propPath;
        Action = action == null ? "" : action;
        AssetFilter = filter == null ? "" : filter;
        AssetPath = path == null ? "" : path;
    }
}

public delegate void PropertyAssetActionEventHandler(object sender, PropertyAssetActionEventArgs e);

public class ViewportInputEventArgs : RoutedEventArgs {
    public float LocalX { get; set; } = 0.0f;
    public float LocalY { get; set; } = 0.0f;
    public float NormalizedX { get; set; } = 0.0f;
    public float NormalizedY { get; set; } = 0.0f;
    public float WheelDelta { get; set; } = 0.0f;
    public float WheelDeltaX { get; set; } = 0.0f;
    public int Button { get; set; } = 0;
    public int Modifiers { get; set; } = 0;
    public int ClickCount { get; set; } = 1;

    public ViewportInputEventArgs() : base("ViewportInput") {}
}

public delegate void ViewportInputEventHandler(object sender, ViewportInputEventArgs e);

// ============================================================================
// 1. NumericScrubber, Vector2Field, Vector3Field & TextBoxUndoHelper
// ============================================================================

internal class TextBoxUndoSlot {
    private TextBox _box;
    private string[] _undoStack;
    private string[] _redoStack;
    private string _curText = "";
    private bool _applying = false;
    private bool _initialized = false;
    private int _lastEditKind = 0;

    public TextBoxUndoSlot(TextBox box) {
        _box = box;
        _undoStack = new string[0];
        _redoStack = new string[0];
        _curText = (box != null && box.Text != null) ? box.Text : "";
    }

    private static bool IsWordChar(string ch) {
        if (ch == null || ch.Length == 0) { return false; }
        return "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_".Contains(ch);
    }

    public void OnGotFocus() {
        if (_box == null) { return; }
        string now = _box.Text == null ? "" : _box.Text;
        if (!_initialized || (_undoStack.Length == 0 && _redoStack.Length == 0)) {
            _curText = now;
            _initialized = true;
            _lastEditKind = 0;
        } else if (now != _curText) {
            _curText = now;
            _lastEditKind = 0;
        }
    }

    public void OnTextChanged() {
        if (_applying || _box == null) { return; }
        string next = _box.Text == null ? "" : _box.Text;
        if (!_initialized) {
            _curText = next;
            _initialized = true;
            return;
        }
        if (next == _curText) { return; }

        int nextKind = 2;
        if (next.Length == _curText.Length + 1 && next.StartsWith(_curText)) {
            string added = next.Substring(_curText.Length, 1);
            nextKind = IsWordChar(added) ? 1 : 2;
        } else if (_curText.Length == next.Length + 1 && _curText.StartsWith(next)) {
            nextKind = 3;
        }

        bool coalesce = (nextKind == 1 && _lastEditKind == 1 && _undoStack.Length > 0 && _redoStack.Length == 0);
        if (!coalesce) {
            if (_undoStack.Length >= 64) {
                string[] trimmed = new string[0];
                for (int i = 1; i < _undoStack.Length; i += 1) {
                    trimmed.Push(_undoStack[i]);
                }
                _undoStack = trimmed;
            }
            _undoStack.Push(_curText);
        }
        _redoStack = new string[0];
        _curText = next;
        _lastEditKind = nextKind;
    }

    public bool Undo() {
        if (_box == null || _box.IsReadOnly) { return false; }
        if (_undoStack.Length == 0) { return true; }
        int topIdx = _undoStack.Length - 1;
        string prev = _undoStack[topIdx];
        string[] nextUndo = new string[0];
        for (int i = 0; i < topIdx; i += 1) {
            nextUndo.Push(_undoStack[i]);
        }
        _undoStack = nextUndo;
        _redoStack.Push(_curText);
        _curText = prev;
        _lastEditKind = 0;
        _applying = true;
        _box.Text = prev;
        _applying = false;
        return true;
    }

    public bool Redo() {
        if (_box == null || _box.IsReadOnly) { return false; }
        if (_redoStack.Length == 0) { return true; }
        int topIdx = _redoStack.Length - 1;
        string nxt = _redoStack[topIdx];
        string[] nextRedo = new string[0];
        for (int i = 0; i < topIdx; i += 1) {
            nextRedo.Push(_redoStack[i]);
        }
        _redoStack = nextRedo;
        _undoStack.Push(_curText);
        _curText = nxt;
        _lastEditKind = 0;
        _applying = true;
        _box.Text = nxt;
        _applying = false;
        return true;
    }
}

public class TextBoxUndoHelper {
    public static void Attach(TextBox box) {
        if (box == null) { return; }
        var slot = new TextBoxUndoSlot(box);
        box.GotFocus += (object s, RoutedEventArgs e) => {
            slot.OnGotFocus();
        };
        box.TextChanged += (object s, TextChangedEventArgs e) => {
            slot.OnTextChanged();
        };
        box.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke == null || ke.Handled) { return; }
            if (ke.IsControlDown && ke.Key == KeyCode.Z) {
                if (ke.IsShiftDown) { slot.Redo(); }
                else { slot.Undo(); }
                ke.Handled = true;
            } else if (ke.IsControlDown && ke.Key == KeyCode.Y) {
                slot.Redo();
                ke.Handled = true;
            }
        };
    }
}
