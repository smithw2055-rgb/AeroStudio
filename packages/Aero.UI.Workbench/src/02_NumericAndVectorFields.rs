module Aero.UI.Workbench;
import Aero.UI;
import Aero.Native;
import RealScript.Math;

public class NumericScrubber : Control {
    private string _label = "";
    private string _unitSuffix = "";
    private Brush _labelBrush;
    internal float _value = 0.0f;
    private float _min = -1000000.0f;
    private float _max = 1000000.0f;
    private float _step = 0.1f;
    private int _decimals = 2;
    private bool _isReadOnly = false;
    private bool _isMixed = false;
    private bool _isAutoPlaceholder = false;
    private bool _allowAutoReset = false;
    private bool _isCompact = false;
    private string _propertyPath = "";

    private bool _scrubbing = false;
    private bool _dragMoved = false;
    private float _dragStartX = 0.0f;
    private float _dragLastX = 0.0f;
    internal float _editStartValue = 0.0f;
    internal bool _editStartWasAuto = false;
    internal bool _editStartWasMixed = false;
    internal string _editStartText = "";
    internal bool _inlineEditing = false;
    internal NumericScrubber _prevTabPeer = null;
    internal NumericScrubber _nextTabPeer = null;

    private Grid _rootGrid;
    private Border _labelBadge;
    private TextBlock _labelText;
    private TextBlock _valueText;
    private TextBlock _unitText;
    internal TextBox _inlineBox;

    public event ValueEditEventHandler ValueChanged;
    public event ValueEditEventHandler EditCommitted;
    public event ValueEditEventHandler AutoResetRequested;

    public NumericScrubber() : base() {
        Focusable = true;
        MinWidth = 64.0f;
        Height = 24.0f;
        Background = new SolidColorBrush("#FF262932");
        SetResourceReference("Background", "Theme.BgInput");
        BorderBrush = new SolidColorBrush("#FF2C303A");
        SetResourceReference("BorderBrush", "Theme.Border");
        BorderThickness = new Thickness(1.0f);
        CornerRadius = new CornerRadius(3.5f);
        _labelBrush = null;
        BuildVisuals();
        RefreshVisuals();
    }

    public override string GetTypeName() { return "NumericScrubber"; }

    private string ComputeRootColumnSpec() {
        bool hasLbl = (_label != null && _label.Length > 0);
        if (!hasLbl) {
            return "0,*,Auto";
        }
        return _isCompact ? "15,*,Auto" : "20,*,Auto";
    }

    private void BuildVisuals() {
        _rootGrid = new Grid();
        _rootGrid.SetColumnDefinitions(ComputeRootColumnSpec());
        AddChild(_rootGrid);

        _labelBadge = new Border();
        _labelBadge.Background = new SolidColorBrush("#FF212429");
        _labelBadge.SetResourceReference("Background", "Theme.BgHeader");
        _labelBadge.CornerRadius = new CornerRadius(2.5f, 0.0f, 0.0f, 2.5f);
        _labelBadge.Cursor = CursorKind.SizeWE;
        UIElement.SetGridColumn(_labelBadge, 0);

        _labelText = new TextBlock();
        _labelText.FontSize = 10.0f;
        _labelText.FontWeight = "SemiBold";
        _labelText.Foreground = new SolidColorBrush("#FF767C89");
        _labelText.SetResourceReference("Foreground", "Theme.TextMuted");
        _labelText.HorizontalAlignment = HorizontalAlignment.Center;
        _labelText.VerticalAlignment = VerticalAlignment.Center;
        _labelBadge.Child = _labelText;
        _rootGrid.AddChild(_labelBadge);

        _valueText = new TextBlock();
        _valueText.FontSize = 11.5f;
        _valueText.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        _valueText.Foreground = new SolidColorBrush("#FFECEEF2");
        _valueText.SetResourceReference("Foreground", "Theme.TextPrimary");
        _valueText.Margin = new Thickness(6.0f, 0.0f, 4.0f, 0.0f);
        _valueText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(_valueText, 1);
        _rootGrid.AddChild(_valueText);

        _unitText = new TextBlock();
        _unitText.FontSize = 10.0f;
        _unitText.Foreground = new SolidColorBrush("#FF767C89");
        _unitText.SetResourceReference("Foreground", "Theme.TextMuted");
        _unitText.Margin = new Thickness(0.0f, 0.0f, 6.0f, 0.0f);
        _unitText.VerticalAlignment = VerticalAlignment.Center;
        _unitText.Visibility = Visibility.Collapsed;
        UIElement.SetGridColumn(_unitText, 2);
        _rootGrid.AddChild(_unitText);

        _inlineBox = new TextBox();
        _inlineBox.MinWidth = 0.0f;
        _inlineBox.MinHeight = 0.0f;
        _inlineBox.FontSize = 11.5f;
        _inlineBox.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        _inlineBox.Background = new SolidColorBrush("#FF0F1013");
        _inlineBox.SetResourceReference("Background", "Theme.BgDeep");
        _inlineBox.Foreground = new SolidColorBrush("#FFECEEF2");
        _inlineBox.SetResourceReference("Foreground", "Theme.TextPrimary");
        _inlineBox.CaretBrush = new SolidColorBrush("#FF6CA0FF");
        _inlineBox.SelectionBrush = new SolidColorBrush("#88213554");
        _inlineBox.Padding = new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
        _inlineBox.MarkLocalProperty("Padding");
        _inlineBox.BorderThickness = new Thickness(0.0f);
        _inlineBox.MarkLocalProperty("BorderThickness");
        _inlineBox.CornerRadius = new CornerRadius(0.0f, 3.0f, 3.0f, 0.0f);
        _inlineBox.MarkLocalProperty("CornerRadius");
        _inlineBox.MarkLocalProperty("Background");
        _inlineBox.MarkLocalProperty("Foreground");
        _inlineBox.HorizontalAlignment = HorizontalAlignment.Stretch;
        _inlineBox.HorizontalContentAlignment = HorizontalAlignment.Left;
        _inlineBox.VerticalContentAlignment = VerticalAlignment.Center;
        _inlineBox.Visibility = Visibility.Collapsed;
        UIElement.SetGridColumn(_inlineBox, 1);
        UIElement.SetGridColumnSpan(_inlineBox, 2);
        NumericScrubber self = this;
        _inlineBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                self.CommitInlineText();
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                self.CancelInlineText();
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Tab && !ke.IsControlDown && !ke.IsAltDown) {
                NumericScrubber peer = ke.IsShiftDown ? self._prevTabPeer : self._nextTabPeer;
                if (peer != null && !peer.IsReadOnly) {
                    self.CommitInlineText();
                    peer.EnterInlineEditPublic();
                    ke.Handled = true;
                }
            } else if (ke.Key == KeyCode.Up) {
                self.ScrubByPixels(1.0f, ke.Modifiers);
                if (self._inlineEditing) {
                    string nxt = self.FormatFloat(self._value);
                    self._editStartWasAuto = false;
                    self._editStartWasMixed = false;
                    self._editStartValue = self._value;
                    self._editStartText = nxt;
                    self._inlineBox.Text = nxt;
                    self._inlineBox.SelectAll();
                }
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Down) {
                self.ScrubByPixels(-1.0f, ke.Modifiers);
                if (self._inlineEditing) {
                    string nxt = self.FormatFloat(self._value);
                    self._editStartWasAuto = false;
                    self._editStartWasMixed = false;
                    self._editStartValue = self._value;
                    self._editStartText = nxt;
                    self._inlineBox.Text = nxt;
                    self._inlineBox.SelectAll();
                }
                ke.Handled = true;
            }
        };
        _inlineBox.LostFocus += (object s, RoutedEventArgs re) => {
            self.CommitInlineText();
        };
        TextBoxUndoHelper.Attach(_inlineBox);
        _rootGrid.AddChild(_inlineBox);
    }

    internal string FormatFloat(float v) {
        int dec = EditorMath.Clampi(_decimals, 0, 4);
        if (dec == 0) {
            return EditorMath.IntToStr(EditorMath.RoundToInt(v));
        }
        float scale = 1.0f;
        for (int i = 0; i < dec; i += 1) { scale *= 10.0f; }
        bool neg = v < 0.0f;
        float absV = neg ? -v : v;
        int scaled = EditorMath.RoundToInt(absV * scale);
        int intScale = EditorMath.RoundToInt(scale);
        int whole = scaled / intScale;
        int frac = scaled % intScale;
        string fracStr = EditorMath.IntToStr(frac);
        while (fracStr.Length < dec) { fracStr = "0" + fracStr; }
        return (neg ? "-" : "") + EditorMath.IntToStr(whole) + "." + fracStr;
    }

    private void RefreshVisuals() {
        bool hasLbl = (_label != null && _label.Length > 0);
        if (_rootGrid != null) {
            _rootGrid.SetColumnDefinitions(ComputeRootColumnSpec());
        }
        if (_labelBadge != null) {
            _labelBadge.Visibility = hasLbl ? Visibility.Visible : Visibility.Collapsed;
        }
        if (_labelText != null) {
            _labelText.Text = hasLbl ? _label : "";
            if (_labelBrush != null && hasLbl) {
                _labelText.Foreground = _labelBrush;
                if (_labelBadge != null) {
                    _labelBadge.BorderBrush = _labelBrush;
                    _labelBadge.BorderThickness = new Thickness(2.0f, 0.0f, 0.0f, 0.0f);
                }
            } else {
                _labelText.Foreground = new SolidColorBrush("#FF767C89");
                _labelText.SetResourceReference("Foreground", "Theme.TextMuted");
                if (_labelBadge != null) {
                    _labelBadge.BorderThickness = new Thickness(0.0f);
                }
            }
        }
        if (_valueText != null) {
            _valueText.Text = _isMixed ? "—" : (_isAutoPlaceholder ? "Auto" : FormatFloat(_value));
            _valueText.Foreground = new SolidColorBrush(_isAutoPlaceholder ? "#FF767C89" : "#FFECEEF2");
            _valueText.SetResourceReference("Foreground", _isAutoPlaceholder ? "Theme.TextMuted" : "Theme.TextPrimary");
            _valueText.Margin = _isCompact
                ? new Thickness(hasLbl ? 3.0f : 5.0f, 0.0f, 2.0f, 0.0f)
                : new Thickness(hasLbl ? 5.0f : 7.0f, 0.0f, 4.0f, 0.0f);
            _valueText.Visibility = _inlineEditing ? Visibility.Collapsed : Visibility.Visible;
        }
        if (_unitText != null) {
            bool showUnit = (!_inlineEditing && _unitSuffix != null && _unitSuffix.Length > 0 && !_isAutoPlaceholder && !_isMixed);
            _unitText.Text = showUnit ? _unitSuffix : "";
            _unitText.Visibility = showUnit ? Visibility.Visible : Visibility.Collapsed;
        }
        if (_inlineBox != null) {
            _inlineBox.Visibility = _inlineEditing ? Visibility.Visible : Visibility.Collapsed;
        }
        SyncBorderVisualState();
    }

    private void SyncBorderVisualState() {
        if (_inlineEditing || IsFocused) {
            BorderBrush = new SolidColorBrush("#FF3574F0");
            SetResourceReference("BorderBrush", "Theme.BorderFocus");
        } else if (IsMouseOver) {
            BorderBrush = new SolidColorBrush("#FF474D5C");
            SetResourceReference("BorderBrush", "Theme.BorderToggleActive");
        } else {
            BorderBrush = new SolidColorBrush("#FF2C303A");
            SetResourceReference("BorderBrush", "Theme.Border");
        }
    }

    protected override void OnVisualStatePropertyChanged() {
        base.OnVisualStatePropertyChanged();
        SyncBorderVisualState();
    }

    public bool IsCompact {
        get { return _isCompact; }
        set {
            if (_isCompact == value) { return; }
            _isCompact = value;
            if (_labelText != null) {
                _labelText.FontSize = value ? 9.5f : 10.5f;
            }
            if (_valueText != null) {
                _valueText.FontSize = value ? 10.5f : 11.5f;
            }
            if (_inlineBox != null) {
                _inlineBox.FontSize = value ? 10.5f : 11.5f;
                _inlineBox.Padding = value ? new Thickness(3.0f, 0.0f, 2.0f, 0.0f) : new Thickness(5.0f, 1.0f, 4.0f, 1.0f);
            }
            RefreshVisuals();
        }
    }

    public string Label {
        get { return _label; }
        set { _label = value == null ? "" : value; RefreshVisuals(); }
    }
    public string UnitSuffix {
        get { return _unitSuffix; }
        set { _unitSuffix = value == null ? "" : value; RefreshVisuals(); }
    }
    public void BeginExternalLabelScrub() {
        if (!IsEnabled || _isReadOnly || _inlineEditing) { return; }
        _editStartValue = _value;
        ValueChanged(this, new ValueEditLifecycleEventArgs(_propertyPath, _value, _value, EditLifecyclePhase.Begin, this));
    }
    public void StepExternalLabelScrub(float dx, int modifiers) {
        if (!IsEnabled || _isReadOnly || _inlineEditing || Math.Absf(dx) <= 0.001f) { return; }
        float mult = 1.0f;
        if (KeyModifiers.Has(modifiers, KeyModifiers.Shift())) { mult = 0.1f; }
        else if (KeyModifiers.Has(modifiers, KeyModifiers.Ctrl())) { mult = 10.0f; }
        SetValueInternal(_value + dx * _step * mult, true, EditLifecyclePhase.Change);
    }
    public void CommitExternalLabelScrub() {
        if (!IsEnabled || _isReadOnly || _inlineEditing) { return; }
        EditCommitted(this, new ValueEditLifecycleEventArgs(_propertyPath, _editStartValue, _value, EditLifecyclePhase.Commit, this));
    }
    public Brush LabelBrush {
        get { return _labelBrush; }
        set { _labelBrush = value; RefreshVisuals(); }
    }
    public float Minimum {
        get { return _min; }
        set { _min = value; if (_value < _min) { Value = _min; } }
    }
    public float Maximum {
        get { return _max; }
        set { _max = value; if (_value > _max) { Value = _max; } }
    }
    public float Step {
        get { return _step; }
        set { _step = value > 0.00001f ? value : 0.00001f; }
    }
    public int Decimals {
        get { return _decimals; }
        set { _decimals = value; RefreshVisuals(); }
    }
    public bool IsReadOnly {
        get { return _isReadOnly; }
        set { _isReadOnly = value; }
    }
    public bool IsMixed {
        get { return _isMixed; }
        set {
            if (_isMixed == value) { return; }
            _isMixed = value;
            RefreshVisuals();
        }
    }
    public bool IsAutoPlaceholder {
        get { return _isAutoPlaceholder; }
        set {
            if (_isAutoPlaceholder == value) { return; }
            _isAutoPlaceholder = value;
            RefreshVisuals();
        }
    }
    public bool AllowAutoReset {
        get { return _allowAutoReset; }
        set { _allowAutoReset = value; }
    }
    public bool IsInlineEditing() { return _inlineEditing; }
    public TextBox InlineTextBox() { return _inlineBox; }
    public string DisplayedValueText() { return _valueText != null ? _valueText.Text : ""; }
    public string PropertyPath {
        get { return _propertyPath; }
        set { _propertyPath = value == null ? "" : value; }
    }

    public float Value {
        get { return _value; }
        set { SetValueInternal(value, false, EditLifecyclePhase.Change); }
    }

    private void SetValueInternal(float nextVal, bool emitEvents, EditLifecyclePhase phase) {
        float clamped = Math.Clampf(nextVal, _min, _max);
        float prev = _value;
        _value = clamped;
        if (emitEvents) {
            _isMixed = false;
            _isAutoPlaceholder = false;
        }
        BumpPropEpoch();
        NotifyBoundPropertyChanged("Value", DependencyObject.BoxFloat(_value));
        RefreshVisuals();
        if (emitEvents) {
            var ev = new ValueEditLifecycleEventArgs(_propertyPath, prev, _value, phase, this);
            ev.IntValue = EditorMath.RoundToInt(_value);
            ValueChanged(this, ev);
            if (phase == EditLifecyclePhase.Commit) {
                var cev = new ValueEditLifecycleEventArgs(_propertyPath, _editStartValue, _value, EditLifecyclePhase.Commit, this);
                cev.IntValue = EditorMath.RoundToInt(_value);
                EditCommitted(this, cev);
            }
        }
    }

    public void ScrubByPixels(float deltaPixels, int modifiers = 0) {
        if (_isReadOnly) { return; }
        float mult = 1.0f;
        if (KeyModifiers.Has(modifiers, KeyModifiers.Shift())) { mult = 0.1f; }
        else if (KeyModifiers.Has(modifiers, KeyModifiers.Ctrl())) { mult = 10.0f; }
        float oldV = _value;
        _editStartValue = oldV;
        SetValueInternal(oldV + deltaPixels * _step * mult, true, EditLifecyclePhase.Commit);
    }

    public void EnterInlineEditPublic() {
        EnterInlineEdit();
    }

    private void EnterInlineEdit() {
        if (_isReadOnly || _inlineEditing) { return; }
        _inlineEditing = true;
        _editStartValue = _value;
        _editStartWasAuto = _isAutoPlaceholder;
        _editStartWasMixed = _isMixed;
        if (_isMixed) {
            _inlineBox.PlaceholderText = "—";
            _inlineBox.Text = "";
            _editStartText = "";
        } else if (_isAutoPlaceholder) {
            _inlineBox.PlaceholderText = "Auto";
            _inlineBox.Text = "";
            _editStartText = "";
        } else {
            _inlineBox.PlaceholderText = _allowAutoReset ? "Auto" : "";
            string initTxt = FormatFloat(_value);
            _inlineBox.Text = initTxt;
            _editStartText = initTxt;
        }
        RefreshVisuals();
        _inlineBox.Focus();
        _inlineBox.SelectAll();
    }

    private static bool TryParseStrictFloat(string tok, ref float outVal) {
        if (tok == null) { return false; }
        string s = tok.Trim();
        if (s.Length == 0) { return false; }
        float p0 = ParseUtil.ParseFloat(s, -9876543.25f);
        float p1 = ParseUtil.ParseFloat(s, 9876543.25f);
        if (Math.Absf(p0 - p1) > 0.0001f) { return false; }
        outVal = p0;
        return true;
    }

    private static bool TryEvalSimpleMathExpr(string raw, ref float outVal) {
        if (raw == null) { return false; }
        string s = raw.Replace(" ", "");
        if (s.Length == 0) { return false; }
        // Support binary +, -, *, / (e.g. "120+24", "800/2", "64*1.5", "200-16")
        int plusIdx = -1;
        int minusIdx = -1;
        int mulIdx = -1;
        int divIdx = -1;
        for (int i = 1; i < s.Length; i += 1) {
            string ch = s.Substring(i, 1);
            string prev = s.Substring(i - 1, 1);
            bool prevOp = (prev == "+" || prev == "-" || prev == "*" || prev == "/" || prev == "e" || prev == "E");
            if (ch == "+" && !prevOp) { plusIdx = i; }
            else if (ch == "-" && !prevOp) { minusIdx = i; }
            else if (ch == "*") { mulIdx = i; }
            else if (ch == "/") { divIdx = i; }
        }
        int addSub = plusIdx > minusIdx ? plusIdx : minusIdx;
        if (addSub > 0 && addSub + 1 < s.Length) {
            float lhs = 0.0f;
            float rhs = 0.0f;
            if (!TryEvalSimpleMathExpr(s.Substring(0, addSub), ref lhs)) { return false; }
            if (!TryEvalSimpleMathExpr(s.Substring(addSub + 1), ref rhs)) { return false; }
            outVal = s.Substring(addSub, 1) == "+" ? (lhs + rhs) : (lhs - rhs);
            return true;
        }
        int mulDiv = mulIdx > divIdx ? mulIdx : divIdx;
        if (mulDiv > 0 && mulDiv + 1 < s.Length) {
            float lhs2 = 0.0f;
            float rhs2 = 1.0f;
            if (!TryEvalSimpleMathExpr(s.Substring(0, mulDiv), ref lhs2)) { return false; }
            if (!TryEvalSimpleMathExpr(s.Substring(mulDiv + 1), ref rhs2)) { return false; }
            if (s.Substring(mulDiv, 1) == "*") { outVal = lhs2 * rhs2; return true; }
            if (Math.Absf(rhs2) <= 0.00001f) { return false; }
            outVal = lhs2 / rhs2;
            return true;
        }
        return TryParseStrictFloat(s, ref outVal);
    }

    public void CommitInlineText() {
        if (!_inlineEditing) { return; }
        _inlineEditing = false;
        string raw = _inlineBox.Text == null ? "" : _inlineBox.Text.Trim();
        string low = raw.ToLower();
        // 1. Preserve Mixed state if untouched
        if (_editStartWasMixed && (raw.Length == 0 || raw == "—")) {
            _isMixed = true;
            RefreshVisuals();
            return;
        }
        // 2. Preserve Auto placeholder state if focus simply moved in & out (or user typed Auto/NaN)
        if (_editStartWasAuto && (raw.Length == 0 || low == "auto" || low == "nan")) {
            _isAutoPlaceholder = true;
            RefreshVisuals();
            return;
        }
        // 3. Explicit reset to Auto when clearing a concrete value on an Auto-capable field
        if (!_editStartWasAuto && _allowAutoReset && (raw.Length == 0 || low == "auto" || low == "nan")) {
            _isAutoPlaceholder = true;
            _isMixed = false;
            RefreshVisuals();
            var aev = new ValueEditLifecycleEventArgs(_propertyPath, _editStartValue, _value, EditLifecyclePhase.Commit, this);
            aev.NewText = "Auto";
            AutoResetRequested(this, aev);
            return;
        }
        // 4. Do NOT emit spurious edits when text was not modified during focus switch
        if (!_editStartWasAuto && !_editStartWasMixed && raw == _editStartText) {
            RefreshVisuals();
            return;
        }
        // 5. Parse strictly so invalid/empty input reverts cleanly instead of overwriting Auto -> 0
        float parsed = _value;
        if (!TryEvalSimpleMathExpr(raw, ref parsed)) {
            _isAutoPlaceholder = _editStartWasAuto;
            _isMixed = _editStartWasMixed;
            RefreshVisuals();
            return;
        }
        float clamped = Math.Clampf(parsed, _min, _max);
        if (!_editStartWasAuto && !_editStartWasMixed && Math.Absf(clamped - _editStartValue) < 0.00001f) {
            RefreshVisuals();
            return;
        }
        SetValueInternal(clamped, true, EditLifecyclePhase.Commit);
    }

    public override void OnKeyDown(KeyEventArgs e) {
        base.OnKeyDown(e);
        if (e == null || e.Handled || !IsEnabled || _isReadOnly || _inlineEditing) { return; }
        if (e.Key == KeyCode.Up) {
            ScrubByPixels(1.0f, e.Modifiers);
            e.Handled = true;
        } else if (e.Key == KeyCode.Down) {
            ScrubByPixels(-1.0f, e.Modifiers);
            e.Handled = true;
        } else if (e.Key == KeyCode.Enter || e.Key == KeyCode.F2) {
            EnterInlineEdit();
            e.Handled = true;
        }
    }

    public void CancelInlineText() {
        if (!_inlineEditing) { return; }
        _inlineEditing = false;
        _value = _editStartValue;
        _isAutoPlaceholder = _editStartWasAuto;
        _isMixed = _editStartWasMixed;
        RefreshVisuals();
    }

    public override void OnMouseLeftButtonDown(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonDown(e);
        if (!IsEnabled || _isReadOnly || _inlineEditing) { return; }
        Focus();
        _scrubbing = true;
        _dragMoved = false;
        _dragStartX = e.X;
        _dragLastX = e.X;
        _editStartValue = _value;
        CaptureMouse();
        ValueChanged(this, new ValueEditLifecycleEventArgs(_propertyPath, _value, _value, EditLifecyclePhase.Begin, this));
        e.Handled = true;
    }

    public override void OnMouseMove(MouseEventArgs e) {
        base.OnMouseMove(e);
        if (!_scrubbing) { return; }
        float dx = e.X - _dragLastX;
        if (Math.Absf(e.X - _dragStartX) > 2.0f) {
            _dragMoved = true;
        }
        if (_dragMoved && Math.Absf(dx) > 0.001f) {
            _dragLastX = e.X;
            float mult = 1.0f;
            if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Shift())) { mult = 0.1f; }
            else if (KeyModifiers.Has(e.Modifiers, KeyModifiers.Ctrl())) { mult = 10.0f; }
            SetValueInternal(_value + dx * _step * mult, true, EditLifecyclePhase.Change);
        }
    }

    public override void OnMouseLeftButtonUp(MouseButtonEventArgs e) {
        base.OnMouseLeftButtonUp(e);
        if (!_scrubbing) { return; }
        _scrubbing = false;
        ReleaseMouseCapture();
        if (!_dragMoved) {
            EnterInlineEdit();
        } else {
            EditCommitted(this, new ValueEditLifecycleEventArgs(_propertyPath, _editStartValue, _value, EditLifecyclePhase.Commit, this));
        }
        e.Handled = true;
    }

    public override bool SetPropertyValue(string propName, DependencyObject value) {
        if (propName == "Label") { Label = DependencyObject.UnboxString(value, ""); return true; }
        if (propName == "Value") { Value = DependencyObject.UnboxFloat(value, 0.0f); return true; }
        if (propName == "Minimum") { Minimum = DependencyObject.UnboxFloat(value, -1000000.0f); return true; }
        if (propName == "Maximum") { Maximum = DependencyObject.UnboxFloat(value, 1000000.0f); return true; }
        if (propName == "Step") { Step = DependencyObject.UnboxFloat(value, 0.1f); return true; }
        if (propName == "Decimals") { Decimals = DependencyObject.UnboxInt(value, 2); return true; }
        if (propName == "IsReadOnly") { IsReadOnly = DependencyObject.UnboxBool(value, false); return true; }
        if (propName == "IsMixed") { IsMixed = DependencyObject.UnboxBool(value, false); return true; }
        if (propName == "PropertyPath") { PropertyPath = DependencyObject.UnboxString(value, ""); return true; }
        return base.SetPropertyValue(propName, value);
    }

    public override DependencyObject GetPropertyValue(string propName) {
        if (propName == "Label") { return DependencyObject.BoxString(_label); }
        if (propName == "Value") { return DependencyObject.BoxFloat(_value); }
        if (propName == "Minimum") { return DependencyObject.BoxFloat(_min); }
        if (propName == "Maximum") { return DependencyObject.BoxFloat(_max); }
        if (propName == "Step") { return DependencyObject.BoxFloat(_step); }
        if (propName == "Decimals") { return DependencyObject.BoxInt(_decimals); }
        if (propName == "IsReadOnly") { return DependencyObject.BoxBool(_isReadOnly); }
        if (propName == "IsMixed") { return DependencyObject.BoxBool(_isMixed); }
        if (propName == "PropertyPath") { return DependencyObject.BoxString(_propertyPath); }
        return base.GetPropertyValue(propName);
    }
}

public class Vector2Field : Control {
    private NumericScrubber _xBox;
    private NumericScrubber _yBox;

    public event EventHandler VectorChanged;
    public event EventHandler EditCommitted;

    public Vector2Field() : base() {
        Height = 24.0f;
        var g = new Grid();
        g.ColumnSpacing = 4.0f;
        g.SetColumnDefinitions("*,*");
        AddChild(g);

        _xBox = new NumericScrubber();
        _xBox.Label = "X";
        _xBox.LabelBrush = new SolidColorBrush("#FFE05252");
        UIElement.SetGridColumn(_xBox, 0);
        g.AddChild(_xBox);

        _yBox = new NumericScrubber();
        _yBox.Label = "Y";
        _yBox.LabelBrush = new SolidColorBrush("#FF4EC96F");
        UIElement.SetGridColumn(_yBox, 1);
        g.AddChild(_yBox);

        Vector2Field self = this;
        _xBox.ValueChanged += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseVectorChanged(); };
        _yBox.ValueChanged += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseVectorChanged(); };
        _xBox.EditCommitted += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseEditCommitted(); };
        _yBox.EditCommitted += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseEditCommitted(); };
        _xBox._nextTabPeer = _yBox;
        _yBox._prevTabPeer = _xBox;
    }

    public override string GetTypeName() { return "Vector2Field"; }

    internal void RaiseVectorChanged() { VectorChanged(this, EventArgs.Empty()); }
    internal void RaiseEditCommitted() { EditCommitted(this, EventArgs.Empty()); }

    public NumericScrubber ScrubberX() { return _xBox; }
    public NumericScrubber ScrubberY() { return _yBox; }

    public float X { get { return _xBox.Value; } set { _xBox.Value = value; } }
    public float Y { get { return _yBox.Value; } set { _yBox.Value = value; } }
    public float Step {
        get { return _xBox.Step; }
        set { _xBox.Step = value; _yBox.Step = value; }
    }
    public bool IsMixed {
        get { return _xBox.IsMixed || _yBox.IsMixed; }
        set { _xBox.IsMixed = value; _yBox.IsMixed = value; }
    }
    public bool IsReadOnly {
        get { return _xBox.IsReadOnly; }
        set { _xBox.IsReadOnly = value; _yBox.IsReadOnly = value; }
    }

    public override bool SetPropertyValue(string propName, DependencyObject value) {
        if (propName == "X") { X = DependencyObject.UnboxFloat(value, 0.0f); return true; }
        if (propName == "Y") { Y = DependencyObject.UnboxFloat(value, 0.0f); return true; }
        if (propName == "Step") { Step = DependencyObject.UnboxFloat(value, 0.1f); return true; }
        return base.SetPropertyValue(propName, value);
    }

    public override DependencyObject GetPropertyValue(string propName) {
        if (propName == "X") { return DependencyObject.BoxFloat(X); }
        if (propName == "Y") { return DependencyObject.BoxFloat(Y); }
        if (propName == "Step") { return DependencyObject.BoxFloat(Step); }
        return base.GetPropertyValue(propName);
    }
}

public class Vector3Field : Control {
    private NumericScrubber _xBox;
    private NumericScrubber _yBox;
    private NumericScrubber _zBox;

    public event EventHandler VectorChanged;
    public event EventHandler EditCommitted;

    public Vector3Field() : base() {
        Height = 24.0f;
        var g = new Grid();
        g.ColumnSpacing = 3.0f;
        g.SetColumnDefinitions("*,*,*");
        AddChild(g);

        _xBox = new NumericScrubber();
        _xBox.IsCompact = true;
        _xBox.Label = "X";
        _xBox.LabelBrush = new SolidColorBrush("#FFE05252");
        UIElement.SetGridColumn(_xBox, 0);
        g.AddChild(_xBox);

        _yBox = new NumericScrubber();
        _yBox.IsCompact = true;
        _yBox.Label = "Y";
        _yBox.LabelBrush = new SolidColorBrush("#FF4EC96F");
        UIElement.SetGridColumn(_yBox, 1);
        g.AddChild(_yBox);

        _zBox = new NumericScrubber();
        _zBox.IsCompact = true;
        _zBox.Label = "Z";
        _zBox.LabelBrush = new SolidColorBrush("#FF4C9AFF");
        UIElement.SetGridColumn(_zBox, 2);
        g.AddChild(_zBox);

        Vector3Field self = this;
        _xBox.ValueChanged += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseVectorChanged(); };
        _yBox.ValueChanged += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseVectorChanged(); };
        _zBox.ValueChanged += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseVectorChanged(); };
        _xBox.EditCommitted += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseEditCommitted(); };
        _yBox.EditCommitted += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseEditCommitted(); };
        _zBox.EditCommitted += (object s, ValueEditLifecycleEventArgs e) => { self.RaiseEditCommitted(); };
        _xBox._nextTabPeer = _yBox;
        _yBox._prevTabPeer = _xBox;
        _yBox._nextTabPeer = _zBox;
        _zBox._prevTabPeer = _yBox;
    }

    public override string GetTypeName() { return "Vector3Field"; }

    internal void RaiseVectorChanged() { VectorChanged(this, EventArgs.Empty()); }
    internal void RaiseEditCommitted() { EditCommitted(this, EventArgs.Empty()); }

    public NumericScrubber ScrubberX() { return _xBox; }
    public NumericScrubber ScrubberY() { return _yBox; }
    public NumericScrubber ScrubberZ() { return _zBox; }

    public float X { get { return _xBox.Value; } set { _xBox.Value = value; } }
    public float Y { get { return _yBox.Value; } set { _yBox.Value = value; } }
    public float Z { get { return _zBox.Value; } set { _zBox.Value = value; } }
    public float Step {
        get { return _xBox.Step; }
        set { _xBox.Step = value; _yBox.Step = value; _zBox.Step = value; }
    }
    public bool IsMixed {
        get { return _xBox.IsMixed || _yBox.IsMixed || _zBox.IsMixed; }
        set { _xBox.IsMixed = value; _yBox.IsMixed = value; _zBox.IsMixed = value; }
    }
    public bool IsReadOnly {
        get { return _xBox.IsReadOnly; }
        set { _xBox.IsReadOnly = value; _yBox.IsReadOnly = value; _zBox.IsReadOnly = value; }
    }

    public override bool SetPropertyValue(string propName, DependencyObject value) {
        if (propName == "X") { X = DependencyObject.UnboxFloat(value, 0.0f); return true; }
        if (propName == "Y") { Y = DependencyObject.UnboxFloat(value, 0.0f); return true; }
        if (propName == "Z") { Z = DependencyObject.UnboxFloat(value, 0.0f); return true; }
        if (propName == "Step") { Step = DependencyObject.UnboxFloat(value, 0.1f); return true; }
        return base.SetPropertyValue(propName, value);
    }

    public override DependencyObject GetPropertyValue(string propName) {
        if (propName == "X") { return DependencyObject.BoxFloat(X); }
        if (propName == "Y") { return DependencyObject.BoxFloat(Y); }
        if (propName == "Z") { return DependencyObject.BoxFloat(Z); }
        if (propName == "Step") { return DependencyObject.BoxFloat(Step); }
        return base.GetPropertyValue(propName);
    }
}
