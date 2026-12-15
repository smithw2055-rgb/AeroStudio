module Aero.UI.Workbench;
import Aero.UI;
import Aero.Native;
import RealScript.Math;

// ============================================================================
// 5. PropertyGrid & InspectorPropertyItem (Reflection Inspector + Override Bar)
// ============================================================================

public class InspectorPropertyItem : DependencyObject {
    public string Category { get; set; } = "General";
    public string PropertyPath { get; set; } = "";
    public string DisplayName { get; set; } = "";
    public string TypeKind { get; set; } = "float";
    public float FloatX { get; set; } = 0.0f;
    public float FloatY { get; set; } = 0.0f;
    public float FloatZ { get; set; } = 0.0f;
    public float FloatW { get; set; } = 1.0f;
    public bool BoolValue { get; set; } = false;
    public string StringValue { get; set; } = "";
    public float MinValue { get; set; } = -1000000.0f;
    public float MaxValue { get; set; } = 1000000.0f;
    public float Step { get; set; } = 0.1f;
    public bool IsOverridden { get; set; } = false;
    public bool IsMixedValue { get; set; } = false;
    public bool IsReadOnly { get; set; } = false;

    public float ColorR { get; set; } = 1.0f;
    public float ColorG { get; set; } = 1.0f;
    public float ColorB { get; set; } = 1.0f;
    public float ColorA { get; set; } = 1.0f;
    public bool ColorHdr { get; set; } = false;
    public int IntValue { get; set; } = 0;
    public string[] EnumOptions { get; set; }
    public string AssetFilter { get; set; } = "";
    public string CustomHostId { get; set; } = "";
    public string GroupKey { get; set; } = "";
    public string HeaderText { get; set; } = "";
    public bool CanRemoveCard { get; set; } = false;
    public bool IsCardEnabled { get; set; } = true;

    public InspectorPropertyItem() {
        EnumOptions = new string[0];
    }
    public InspectorPropertyItem(string category, string path, string displayName, string typeKind) {
        EnumOptions = new string[0];
        Category = category == null ? "General" : category;
        PropertyPath = path == null ? "" : path;
        DisplayName = displayName == null ? PropertyPath : displayName;
        TypeKind = typeKind == null ? "float" : typeKind;
    }
}

internal class PropertyGridRowEntry {
    public string Key = "";
    public string CardKey = "";
    public string TypeKind = "float";
    public InspectorPropertyItem Item;

    public StackPanel WrapperPanel;
    public Border HeaderBorder;
    public TextBlock HeaderLabel;
    public Border RowRoot;
    public Grid RowGrid;
    public TextBlock NameLabel;
    public Border ColResizer;
    public Button RevertButton;

    public UIElement EditorRoot;
    public NumericScrubber Scrubber;
    public Slider RangeSlider;
    public NumericScrubber RangeScrubber;
    public Vector2Field Vec2;
    public Vector3Field Vec3;
    public ColorPicker ColorEd;
    public ComboBox Combo;
    public CheckBox Check;
    public TextBox TextEd;
    public TextBox AssetText;
    public Button EntityRefBtn;
    public TextBlock EntityRefText;
    public WrapPanel LayerWrap;
    public Button[] LayerButtons;
    public TextBlock LayerSummary;
    public Border CustomHostBox;
    public bool IsFullSpanCustomHost = false;

    public string[] EnumNames;
    public int[] EnumValues;
    public string CachedEnumSig = "";
    public string CachedLayerSig = "";
    public bool Syncing = false;
    public bool PendingFocusedSync = false;

    public PropertyGridRowEntry() {
        LayerButtons = new Button[0];
        EnumNames = new string[0];
        EnumValues = new int[0];
    }

    public bool HasActiveFocus() {
        if (TextEd != null && TextEd.IsKeyboardFocusWithin) { return true; }
        if (AssetText != null && AssetText.IsKeyboardFocusWithin) { return true; }
        if (Scrubber != null && (Scrubber.IsInlineEditing() || Scrubber.IsKeyboardFocusWithin)) { return true; }
        if (RangeScrubber != null && (RangeScrubber.IsInlineEditing() || RangeScrubber.IsKeyboardFocusWithin)) { return true; }
        if (Vec2 != null && Vec2.IsKeyboardFocusWithin) { return true; }
        if (Vec3 != null && Vec3.IsKeyboardFocusWithin) { return true; }
        if (ColorEd != null && (ColorEd.IsPickerPopupOpen() || ColorEd.IsKeyboardFocusWithin)) { return true; }
        if (Combo != null && Combo.IsDropDownOpen) { return true; }
        return false;
    }
}

internal class PropertyGridElementList {
    public UIElement[] Items;
    public PropertyGridElementList() {
        Items = new UIElement[0];
    }
}

internal class PropertyGridCardEntry {
    public string CardKey = "";
    public string Category = "";
    public bool IsExpanded = true;
    public bool CanRemove = false;
    public bool IsCardEnabled = true;
    public bool SyncingCardEnabled = false;

    public Border CardRoot;
    public StackPanel CardStack;
    public Border HeaderBorder;
    public Button ToggleBtn;
    public Path ChevronPath;
    public CheckBox EnabledCheckBox;
    public Path IconPath;
    public TextBlock TitleLabel;
    public Button ResetBtn;
    public Button CopyBtn;
    public Button PasteBtn;
    public Button RemoveBtn;
    public Button MoreMenuBtn;
    public ContextMenu OverflowMenu;
    public Separator RemoveMenuSep;
    public MenuItem RemoveMenuItem;
    public StackPanel BodyPanel;
}

public class PropertyGrid : Control {
    private InspectorPropertyItem[] _items;
    private string _filterText = "";
    private Grid _rootGrid;
    private TextBox _searchBox;
    private ScrollViewer _scrollViewer;
    private StackPanel _rowsPanel;

    private Dictionary<string, PropertyGridRowEntry> _rowsByKey;
    private Dictionary<string, PropertyGridCardEntry> _cardsByKey;
    private Dictionary<string, bool> _cardCollapsedState;
    internal Dictionary<string, bool> _cardEnabledState;
    private Dictionary<string, Border> _customHostsById;
    private Dictionary<string, UIElement> _customHostContentById;
    private string[] _orderedRowKeys;
    private int _visibleRowCount = 0;
    private int _structureReconcileCount = 0;
    private int _stableSnapshotCount = 0;
    private int _rowUpdateCount = 0;
    private bool _inspectorValuesInvalidated = false;
    internal float _labelColRatio = 0.37f;
    internal float _labelColWidth = 114.0f;
    internal ContextMenu _activeRowContextMenu = null;

    public event ValueEditEventHandler PropertyEdited;
    public event ValueEditEventHandler PropertyCommitted;
    public event ValueEditEventHandler PropertyRevertRequested;
    public event PropertyCardActionEventHandler PropertyCardActionRequested;
    public event PropertyCardEnabledEventHandler CardEnabledChanged;
    public event PropertyAssetActionEventHandler PropertyAssetPickRequested;
    public Action<string, bool> OnCardEnabledToggled { get; set; }

    public PropertyGrid() : base() {
        _items = new InspectorPropertyItem[0];
        _rowsByKey = new Dictionary<string, PropertyGridRowEntry>();
        _cardsByKey = new Dictionary<string, PropertyGridCardEntry>();
        _cardCollapsedState = new Dictionary<string, bool>();
        _cardEnabledState = new Dictionary<string, bool>();
        _customHostsById = new Dictionary<string, Border>();
        _customHostContentById = new Dictionary<string, UIElement>();
        _orderedRowKeys = new string[0];

        Background = new SolidColorBrush("#FF1A1C20");
        SetResourceReference("Background", "Theme.BgPanel");

        _rootGrid = new Grid();
        _rootGrid.SetRowDefinitions("34,*");
        AddChild(_rootGrid);

        var searchWrap = new Border();
        searchWrap.Padding = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        searchWrap.Background = new SolidColorBrush("#FF212429");
        searchWrap.SetResourceReference("Background", "Theme.BgHeader");
        searchWrap.BorderBrush = new SolidColorBrush("#FF2C303A");
        searchWrap.SetResourceReference("BorderBrush", "Theme.Border");
        searchWrap.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        UIElement.SetGridRow(searchWrap, 0);

        var searchFieldBox = new Border();
        searchFieldBox.Height = 24.0f;
        searchFieldBox.CornerRadius = new CornerRadius(3.5f);
        searchFieldBox.BorderThickness = new Thickness(1.0f);
        searchFieldBox.Padding = new Thickness(6.0f, 0.0f, 4.0f, 0.0f);
        searchFieldBox.Background = new SolidColorBrush("#FF262932");
        searchFieldBox.SetResourceReference("Background", "Theme.BgInput");
        searchFieldBox.BorderBrush = new SolidColorBrush("#FF2C303A");
        searchFieldBox.SetResourceReference("BorderBrush", "Theme.Border");

        var searchFieldGrid = new Grid();
        searchFieldGrid.SetColumnDefinitions("14,*,18");
        searchFieldGrid.ColumnSpacing = 4.0f;
        searchFieldGrid.VerticalAlignment = VerticalAlignment.Center;

        var searchIcon = new Path("M10,3 A7,7 0 1,0 10,17 A7,7 0 1,0 10,3 Z M10,5.5 A4.5,4.5 0 1,1 10,14.5 A4.5,4.5 0 1,1 10,5.5 Z M15.5,14 L21,19.5 L19.5,21 L14,15.5 Z");
        searchIcon.Width = 11.0f;
        searchIcon.Height = 11.0f;
        searchIcon.Stretch = Stretch.Uniform;
        searchIcon.VerticalAlignment = VerticalAlignment.Center;
        searchIcon.Fill = new SolidColorBrush("#FF767C89");
        searchIcon.SetResourceReference("Fill", "Theme.TextMuted");
        searchIcon.IsHitTestVisible = false;
        UIElement.SetGridColumn(searchIcon, 0);
        searchFieldGrid.AddChild(searchIcon);

        _searchBox = new TextBox();
        _searchBox.MinWidth = 0.0f;
        _searchBox.MinHeight = 0.0f;
        _searchBox.PlaceholderText = "Filter properties...";
        _searchBox.FontSize = 11.5f;
        _searchBox.Height = 22.0f;
        _searchBox.Padding = new Thickness(2.0f, 2.0f, 2.0f, 2.0f);
        _searchBox.MarkLocalProperty("Padding");
        _searchBox.CornerRadius = new CornerRadius(0.0f);
        _searchBox.MarkLocalProperty("CornerRadius");
        _searchBox.BorderThickness = new Thickness(0.0f);
        _searchBox.MarkLocalProperty("BorderThickness");
        _searchBox.Background = new SolidColorBrush("#00000000");
        _searchBox.SetResourceReference("Background", "Theme.Transparent");
        _searchBox.MarkLocalProperty("Background");
        _searchBox.Foreground = new SolidColorBrush("#FFECEEF2");
        _searchBox.SetResourceReference("Foreground", "Theme.TextPrimary");
        _searchBox.MarkLocalProperty("Foreground");
        _searchBox.VerticalContentAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(_searchBox, 1);

        var clearBtn = new Button();
        clearBtn.Width = 16.0f;
        clearBtn.Height = 16.0f;
        clearBtn.Padding = new Thickness(0.0f);
        clearBtn.MarkLocalProperty("Padding");
        clearBtn.BorderThickness = new Thickness(0.0f);
        clearBtn.MarkLocalProperty("BorderThickness");
        clearBtn.CornerRadius = new CornerRadius(3.0f);
        clearBtn.MarkLocalProperty("CornerRadius");
        clearBtn.Background = new SolidColorBrush("#00000000");
        clearBtn.SetResourceReference("Background", "Theme.Transparent");
        clearBtn.MarkLocalProperty("Background");
        clearBtn.Visibility = Visibility.Collapsed;
        var clearGlyph = new Path("M5,7 L7,5 L12,10 L17,5 L19,7 L14,12 L19,17 L17,19 L12,14 L7,19 L5,17 L10,12 Z");
        clearGlyph.Width = 9.0f;
        clearGlyph.Height = 9.0f;
        clearGlyph.Stretch = Stretch.Uniform;
        clearGlyph.Fill = new SolidColorBrush("#FF767C89");
        clearGlyph.SetResourceReference("Fill", "Theme.TextMuted");
        clearGlyph.IsHitTestVisible = false;
        clearBtn.SetContent(clearGlyph);
        UIElement.SetGridColumn(clearBtn, 2);

        PropertyGrid self = this;
        TextBox sb = _searchBox;
        Button capClear = clearBtn;
        Border capFieldBox = searchFieldBox;
        clearBtn.Click += (object s, RoutedEventArgs e) => {
            sb.Text = "";
            capClear.Visibility = Visibility.Collapsed;
        };
        _searchBox.TextChanged += (object s, TextChangedEventArgs e) => {
            capClear.Visibility = (sb.Text != null && sb.Text.Length > 0) ? Visibility.Visible : Visibility.Collapsed;
            self.ApplySearchFilterText(sb.Text);
        };
        _searchBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Escape && sb.Text != null && sb.Text.Length > 0) {
                sb.Text = "";
                capClear.Visibility = Visibility.Collapsed;
                ke.Handled = true;
            }
        };
        _searchBox.GotFocus += (object s, RoutedEventArgs e) => {
            capFieldBox.BorderBrush = new SolidColorBrush("#FF3574F0");
            capFieldBox.SetResourceReference("BorderBrush", "Theme.BorderFocus");
        };
        _searchBox.LostFocus += (object s, RoutedEventArgs e) => {
            capFieldBox.BorderBrush = new SolidColorBrush("#FF2C303A");
            capFieldBox.SetResourceReference("BorderBrush", "Theme.Border");
        };
        TextBoxUndoHelper.Attach(_searchBox);
        searchFieldGrid.AddChild(_searchBox);
        searchFieldGrid.AddChild(clearBtn);
        searchFieldBox.Child = searchFieldGrid;
        searchWrap.Child = searchFieldBox;
        _rootGrid.AddChild(searchWrap);

        _scrollViewer = new ScrollViewer();
        UIElement.SetGridRow(_scrollViewer, 1);
        _rowsPanel = new StackPanel();
        _rowsPanel.Orientation = Orientation.Vertical;
        _rowsPanel.Spacing = 4.0f;
        _rowsPanel.Margin = new Thickness(4.0f);
        _scrollViewer.Content = _rowsPanel;
        _rootGrid.AddChild(_scrollViewer);

        SizeChanged += (object s, SizeChangedEventArgs se) => {
            if (se != null && se.WidthChanged) {
                self.SyncLabelColumnWidthToGrid();
            }
        };
    }

    public override string GetTypeName() { return "PropertyGrid"; }

    internal void ApplySearchFilterText(string txt) {
        _filterText = txt == null ? "" : txt.Trim().ToLower();
        ReconcileRows();
    }

    internal void RaisePropertyEdited(ValueEditLifecycleEventArgs ev) { PropertyEdited(this, ev); }
    internal void RaisePropertyCommitted(ValueEditLifecycleEventArgs ev) { PropertyCommitted(this, ev); }
    internal void RaisePropertyRevert(ValueEditLifecycleEventArgs ev) { PropertyRevertRequested(this, ev); }
    internal void RaiseAssetAction(PropertyAssetActionEventArgs ev) { PropertyAssetPickRequested(this, ev); }
    internal void RaiseCardEnabledChanged(PropertyCardEnabledEventArgs ev) { CardEnabledChanged(this, ev); }
    internal void RaiseCardAction(PropertyCardActionEventArgs ev) { PropertyCardActionRequested(this, ev); }

    public string FilterText {
        get { return _filterText; }
        set {
            string raw = value == null ? "" : value;
            _filterText = raw.Trim().ToLower();
            if (_searchBox != null && _searchBox.Text != raw) {
                _searchBox.Text = raw;
            } else {
                ReconcileRows();
            }
        }
    }

    public int VisibleRowCount() {
        return _visibleRowCount;
    }

    public int GetCardBodyChildCount(string groupOrCategoryKey) {
        if (groupOrCategoryKey == null || groupOrCategoryKey.Length == 0) { return 0; }
        if (_cardsByKey.ContainsKey(groupOrCategoryKey)) {
            PropertyGridCardEntry card = _cardsByKey[groupOrCategoryKey];
            if (card != null && card.BodyPanel != null) {
                return card.BodyPanel.ChildCount();
            }
        }
        return 0;
    }

    public void SetProperties(InspectorPropertyItem[] items) {
        _items = items == null ? new InspectorPropertyItem[0] : items;
        _inspectorValuesInvalidated = false;
        ReconcileRows();
    }

    public int GetStructureReconcileCount() { return _structureReconcileCount; }
    public int GetStableSnapshotCount() { return _stableSnapshotCount; }
    public int GetRowUpdateCount() { return _rowUpdateCount; }

    public void InvalidateInspectorValues() { _inspectorValuesInvalidated = true; }

    // Workbench sends fresh, ordered snapshots. Keep general SetProperties behavior
    // for other clients, and keep the full filtered/structural reconciliation path.
    public void SetInspectorSnapshot(InspectorPropertyItem[] items) {
        if (!TryApplyStableSnapshot(items)) { SetProperties(items); }
    }

    private static bool SameInspectorRowShape(InspectorPropertyItem a, InspectorPropertyItem b) {
        return a != null && b != null &&
            a.Category == b.Category && a.PropertyPath == b.PropertyPath &&
            a.DisplayName == b.DisplayName && a.TypeKind == b.TypeKind &&
            a.CustomHostId == b.CustomHostId && a.GroupKey == b.GroupKey &&
            a.HeaderText == b.HeaderText && a.CanRemoveCard == b.CanRemoveCard;
    }

    private static bool SameInspectorOptions(string[] a, string[] b) {
        if (a == null) { return b == null; }
        if (b == null || a.Length != b.Length) { return false; }
        for (int i = 0; i < a.Length; i += 1) {
            if (a[i] != b[i]) { return false; }
        }
        return true;
    }

    private static bool SameInspectorRowValues(InspectorPropertyItem a, InspectorPropertyItem b) {
        return a.FloatX == b.FloatX && a.FloatY == b.FloatY && a.FloatZ == b.FloatZ && a.FloatW == b.FloatW &&
            a.BoolValue == b.BoolValue && a.StringValue == b.StringValue &&
            a.MinValue == b.MinValue && a.MaxValue == b.MaxValue && a.Step == b.Step &&
            a.IsOverridden == b.IsOverridden && a.IsMixedValue == b.IsMixedValue && a.IsReadOnly == b.IsReadOnly &&
            a.ColorR == b.ColorR && a.ColorG == b.ColorG && a.ColorB == b.ColorB && a.ColorA == b.ColorA &&
            a.ColorHdr == b.ColorHdr && a.IntValue == b.IntValue && a.AssetFilter == b.AssetFilter &&
            a.IsCardEnabled == b.IsCardEnabled && SameInspectorOptions(a.EnumOptions, b.EnumOptions);
    }

    private bool TryApplyStableSnapshot(InspectorPropertyItem[] items) {
        if (items == null || _filterText.Length != 0 || items.Length != _items.Length ||
            items.Length != _orderedRowKeys.Length) { return false; }
        for (int i = 0; i < items.Length; i += 1) {
            if (!SameInspectorRowShape(_items[i], items[i])) { return false; }
        }
        bool force = _inspectorValuesInvalidated;
        _inspectorValuesInvalidated = false;
        _items = items;
        _stableSnapshotCount += 1;
        for (int i = 0; i < items.Length; i += 1) {
            PropertyGridRowEntry entry = _rowsByKey[_orderedRowKeys[i]];
            InspectorPropertyItem item = items[i];
            if (force || !SameInspectorRowValues(entry.Item, item) ||
                (entry.PendingFocusedSync && !entry.HasActiveFocus())) {
                UpdateRowFromItem(entry, item);
            } else {
                entry.Item = item;
            }
        }
        return true;
    }

    public UIElement GetRowEditor(string propertyPath) {
        if (propertyPath == null || propertyPath.Length == 0) { return null; }
        for (int i = 0; i < _orderedRowKeys.Length; i += 1) {
            string k = _orderedRowKeys[i];
            if (_rowsByKey.ContainsKey(k)) {
                PropertyGridRowEntry e = _rowsByKey[k];
                if (e.Item != null && e.Item.PropertyPath == propertyPath) {
                    return e.EditorRoot;
                }
            }
        }
        return null;
    }

    public UIElement GetCustomHostContainer(string customHostId) {
        if (customHostId == null || customHostId.Length == 0) { return null; }
        if (_customHostsById.ContainsKey(customHostId)) {
            return _customHostsById[customHostId];
        }
        return null;
    }

    public void SetCustomHostContent(string customHostId, UIElement content) {
        if (customHostId == null || customHostId.Length == 0) { return; }
        if (content == null) {
            if (_customHostContentById.ContainsKey(customHostId)) {
                _customHostContentById.Remove(customHostId);
            }
        } else {
            _customHostContentById[customHostId] = content;
        }
        if (_customHostsById.ContainsKey(customHostId)) {
            Border b = _customHostsById[customHostId];
            if (b != null) {
                b.Child = content;
            }
        }
    }

    public bool IsCardExpanded(string groupOrCategoryKey) {
        if (groupOrCategoryKey == null || groupOrCategoryKey.Length == 0) { return true; }
        if (_cardCollapsedState.ContainsKey(groupOrCategoryKey)) {
            return !_cardCollapsedState[groupOrCategoryKey];
        }
        return true;
    }

    public void SetCardExpanded(string groupOrCategoryKey, bool expanded) {
        if (groupOrCategoryKey == null || groupOrCategoryKey.Length == 0) { return; }
        _cardCollapsedState[groupOrCategoryKey] = !expanded;
        if (_cardsByKey.ContainsKey(groupOrCategoryKey)) {
            ApplyCardExpandedVisual(_cardsByKey[groupOrCategoryKey], expanded);
        }
        RecountVisibleRows();
    }

    internal static string ExtractAssetFileName(string relPath) {
        if (relPath == null || relPath.Length == 0) { return ""; }
        int lastSlash = -1;
        for (int i = relPath.Length - 1; i >= 0; i -= 1) {
            string ch = relPath.Substring(i, 1);
            if (ch == "/" || ch == "\\") {
                lastSlash = i;
                break;
            }
        }
        if (lastSlash >= 0 && lastSlash + 1 < relPath.Length) {
            return relPath.Substring(lastSlash + 1);
        }
        return relPath;
    }

    public bool IsCardEnabled(string groupOrCategoryKey) {
        if (groupOrCategoryKey == null || groupOrCategoryKey.Length == 0) { return true; }
        if (_cardEnabledState.ContainsKey(groupOrCategoryKey)) {
            return _cardEnabledState[groupOrCategoryKey];
        }
        return true;
    }

    public void SetCardEnabled(string groupOrCategoryKey, bool enabled) {
        if (groupOrCategoryKey == null || groupOrCategoryKey.Length == 0) { return; }
        _cardEnabledState[groupOrCategoryKey] = enabled;
        if (_cardsByKey.ContainsKey(groupOrCategoryKey)) {
            PropertyGridCardEntry card = _cardsByKey[groupOrCategoryKey];
            card.IsCardEnabled = enabled;
            if (card.EnabledCheckBox != null) {
                card.SyncingCardEnabled = true;
                card.EnabledCheckBox.IsChecked = enabled;
                card.SyncingCardEnabled = false;
            }
            if (card.TitleLabel != null) { card.TitleLabel.Opacity = enabled ? 1.0f : 0.55f; }
            if (card.IconPath != null) { card.IconPath.Opacity = enabled ? 1.0f : 0.5f; }
        }
    }

    public void TriggerCardAction(string groupOrCategoryKey, string action) {
        if (groupOrCategoryKey == null || action == null) { return; }
        string cat = groupOrCategoryKey;
        if (_cardsByKey.ContainsKey(groupOrCategoryKey)) {
            cat = _cardsByKey[groupOrCategoryKey].Category;
        }
        PropertyCardActionRequested(this, new PropertyCardActionEventArgs(groupOrCategoryKey, cat, action, this));
    }

    private string ComputeRowColumnSpec() {
        int px = EditorMath.Clampi(EditorMath.RoundToInt(_labelColWidth), 86, 240);
        return EditorMath.IntToStr(px) + ",5,*,Auto";
    }

    internal void SyncLabelColumnWidthToGrid() {
        float avail = ActualWidth > 160.0f ? ActualWidth : (ScreenBoundsWidth > 160.0f ? ScreenBoundsWidth : 310.0f);
        float maxLbl = Math.Maxf(96.0f, avail - 138.0f);
        float nextW = Math.Clampf(avail * _labelColRatio, 88.0f, Math.Minf(240.0f, maxLbl));
        if (Math.Absf(nextW - _labelColWidth) < 0.5f) { return; }
        _labelColWidth = nextW;
        string spec = ComputeRowColumnSpec();
        for (int i = 0; i < _orderedRowKeys.Length; i += 1) {
            string rk = _orderedRowKeys[i];
            if (_rowsByKey.ContainsKey(rk)) {
                PropertyGridRowEntry re = _rowsByKey[rk];
                if (re != null && re.RowGrid != null && !re.IsFullSpanCustomHost) {
                    re.RowGrid.SetColumnDefinitions(spec);
                }
            }
        }
    }

    internal void SetLabelColumnWidthInteractive(float requestedWidthPx) {
        float avail = ActualWidth > 160.0f ? ActualWidth : (ScreenBoundsWidth > 160.0f ? ScreenBoundsWidth : 310.0f);
        float maxLbl = Math.Maxf(96.0f, avail - 138.0f);
        float clamped = Math.Clampf(requestedWidthPx, 88.0f, Math.Minf(240.0f, maxLbl));
        _labelColRatio = Math.Clampf(clamped / Math.Maxf(160.0f, avail), 0.22f, 0.65f);
        if (Math.Absf(clamped - _labelColWidth) < 0.5f) { return; }
        _labelColWidth = clamped;
        string spec = ComputeRowColumnSpec();
        for (int i = 0; i < _orderedRowKeys.Length; i += 1) {
            string rk = _orderedRowKeys[i];
            if (_rowsByKey.ContainsKey(rk)) {
                PropertyGridRowEntry re = _rowsByKey[rk];
                if (re != null && re.RowGrid != null && !re.IsFullSpanCustomHost) {
                    re.RowGrid.SetColumnDefinitions(spec);
                }
            }
        }
    }

    internal string FormatRowClipboardValue(PropertyGridRowEntry entry) {
        if (entry == null || entry.Item == null) { return ""; }
        InspectorPropertyItem it = entry.Item;
        string tk = entry.TypeKind;
        if (tk == "vec2") {
            return FormatCompactFloat(it.FloatX) + "," + FormatCompactFloat(it.FloatY);
        }
        if (tk == "vec3") {
            return FormatCompactFloat(it.FloatX) + "," + FormatCompactFloat(it.FloatY) + "," + FormatCompactFloat(it.FloatZ);
        }
        if (tk == "int" || tk == "int_range" || tk == "layermask" || tk == "entity_ref") {
            return EditorMath.IntToStr(it.IntValue);
        }
        if (tk == "float" || tk == "float_range") {
            return FormatCompactFloat(it.FloatX);
        }
        if (tk == "bool") {
            return it.BoolValue ? "true" : "false";
        }
        if (tk == "color" && entry.ColorEd != null) {
            return it.StringValue != null && it.StringValue.Length > 0
                ? it.StringValue
                : (FormatCompactFloat(it.ColorR) + "," + FormatCompactFloat(it.ColorG) + "," + FormatCompactFloat(it.ColorB) + "," + FormatCompactFloat(it.ColorA));
        }
        return it.StringValue == null ? "" : it.StringValue;
    }

    internal void ApplyRowClipboardPaste(PropertyGridRowEntry entry, string rawClip) {
        if (entry == null || entry.Item == null || entry.Item.IsReadOnly || rawClip == null) { return; }
        string s = rawClip.Trim();
        if (s.Length == 0) { return; }
        string tk = entry.TypeKind;
        if (tk == "float" || tk == "float_range") {
            float fv = ParseUtil.ParseFloat(s, entry.Item.FloatX);
            entry.Item.FloatX = fv;
            entry.Item.IsMixedValue = false;
            UpdateRowFromItem(entry, entry.Item);
            var ev = new ValueEditLifecycleEventArgs(entry.Item.PropertyPath, 0.0f, fv, EditLifecyclePhase.Commit, this);
            RaisePropertyEdited(ev);
            RaisePropertyCommitted(ev);
        } else if (tk == "int" || tk == "int_range" || tk == "layermask" || tk == "entity_ref") {
            int iv = ParseUtil.ParseInt(s, entry.Item.IntValue);
            entry.Item.IntValue = iv;
            entry.Item.FloatX = (float)iv;
            entry.Item.IsMixedValue = false;
            UpdateRowFromItem(entry, entry.Item);
            var ev = new ValueEditLifecycleEventArgs(entry.Item.PropertyPath, 0.0f, (float)iv, EditLifecyclePhase.Commit, this);
            ev.IntValue = iv;
            ev.NewText = EditorMath.IntToStr(iv);
            RaisePropertyEdited(ev);
            RaisePropertyCommitted(ev);
        } else if (tk == "vec2" || tk == "vec3") {
            string[] parts = s.Split(",");
            if (parts.Length >= 2) {
                float vx = ParseUtil.ParseFloat(parts[0].Trim(), entry.Item.FloatX);
                float vy = ParseUtil.ParseFloat(parts[1].Trim(), entry.Item.FloatY);
                float vz = (tk == "vec3" && parts.Length >= 3) ? ParseUtil.ParseFloat(parts[2].Trim(), entry.Item.FloatZ) : entry.Item.FloatZ;
                entry.Item.FloatX = vx;
                entry.Item.FloatY = vy;
                entry.Item.FloatZ = vz;
                entry.Item.IsMixedValue = false;
                UpdateRowFromItem(entry, entry.Item);
                var ev = new ValueEditLifecycleEventArgs(entry.Item.PropertyPath, 0.0f, vx, EditLifecyclePhase.Commit, this);
                ev.ValueY = vy;
                ev.ValueZ = vz;
                ev.NewText = tk == "vec3"
                    ? (FormatCompactFloat(vx) + "," + FormatCompactFloat(vy) + "," + FormatCompactFloat(vz))
                    : (FormatCompactFloat(vx) + "," + FormatCompactFloat(vy));
                RaisePropertyEdited(ev);
                RaisePropertyCommitted(ev);
            }
        } else if (tk == "bool") {
            string low = s.ToLower();
            bool bv = (low == "true" || low == "1" || low == "yes");
            entry.Item.BoolValue = bv;
            entry.Item.IsMixedValue = false;
            UpdateRowFromItem(entry, entry.Item);
            var ev = new ValueEditLifecycleEventArgs(entry.Item.PropertyPath, bv ? 0.0f : 1.0f, bv ? 1.0f : 0.0f, EditLifecyclePhase.Commit, this);
            RaisePropertyEdited(ev);
            RaisePropertyCommitted(ev);
        } else if (tk == "asset") {
            AssignAssetPath(entry.Item.PropertyPath, s);
        } else {
            string oldTxt = entry.Item.StringValue;
            entry.Item.StringValue = s;
            entry.Item.IsMixedValue = false;
            UpdateRowFromItem(entry, entry.Item);
            var ev = new ValueEditLifecycleEventArgs(entry.Item.PropertyPath, 0.0f, 0.0f, EditLifecyclePhase.Commit, this);
            ev.OldText = oldTxt;
            ev.NewText = s;
            RaisePropertyEdited(ev);
            RaisePropertyCommitted(ev);
        }
    }

    internal void OpenRowContextMenu(PropertyGridRowEntry entry, UIElement anchor, float x, float y) {
        if (entry == null || entry.Item == null) { return; }
        if (_activeRowContextMenu != null) {
            _activeRowContextMenu.IsOpen = false;
            _activeRowContextMenu.DisposeSubtree();
            _activeRowContextMenu = null;
        }
        PropertyGrid self = this;
        PropertyGridRowEntry capEntry = entry;
        var cm = new ContextMenu();
        cm.Background = new SolidColorBrush("#FF252526");
        cm.SetResourceReference("Background", "Theme.BgSurface");
        cm.BorderBrush = new SolidColorBrush("#FF3794FF");
        cm.SetResourceReference("BorderBrush", "Theme.BorderStrong");
        cm.BorderThickness = new Thickness(1.0f);

        var miReset = new MenuItem("Reset / Revert Property");
        miReset.FontSize = 11.5f;
        miReset.Click += (object s, RoutedEventArgs e) => {
            self.RaisePropertyRevert(new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, 0.0f, EditLifecyclePhase.Cancel, self));
        };
        cm.AddItem(miReset);

        cm.AddItem(new Separator());

        var miCopyVal = new MenuItem("Copy Value");
        miCopyVal.FontSize = 11.5f;
        miCopyVal.Click += (object s, RoutedEventArgs e) => {
            string valStr = self.FormatRowClipboardValue(capEntry);
            Host_SetClipboardText(valStr);
        };
        cm.AddItem(miCopyVal);

        var miPasteVal = new MenuItem("Paste Value");
        miPasteVal.FontSize = 11.5f;
        miPasteVal.IsEnabled = !capEntry.Item.IsReadOnly;
        miPasteVal.Click += (object s, RoutedEventArgs e) => {
            string clip = Host_GetClipboardText();
            if (clip != null && clip.Length > 0) {
                self.ApplyRowClipboardPaste(capEntry, clip);
            }
        };
        cm.AddItem(miPasteVal);

        var miCopyPath = new MenuItem("Copy Property Path");
        miCopyPath.FontSize = 11.5f;
        miCopyPath.Click += (object s, RoutedEventArgs e) => {
            if (capEntry.Item.PropertyPath != null) {
                Host_SetClipboardText(capEntry.Item.PropertyPath);
            }
        };
        cm.AddItem(miCopyPath);

        _activeRowContextMenu = cm;
        cm.Open(anchor, x, y);
    }

    public void AssignEntityRef(string propertyPath, int entityId, string entityName) {
        if (propertyPath == null || propertyPath.Length == 0) { return; }
        for (int i = 0; i < _orderedRowKeys.Length; i += 1) {
            string k = _orderedRowKeys[i];
            if (!_rowsByKey.ContainsKey(k)) { continue; }
            PropertyGridRowEntry entry = _rowsByKey[k];
            if (entry.Item == null || entry.Item.PropertyPath != propertyPath) { continue; }
            if (entry.Item.IsReadOnly) { return; }
            int prevId = entry.Item.IntValue;
            entry.Item.IntValue = entityId;
            entry.Item.FloatX = (float)entityId;
            entry.Item.StringValue = entityName == null ? "" : entityName;
            entry.Item.IsMixedValue = false;
            UpdateRowFromItem(entry, entry.Item);
            var outEv = new ValueEditLifecycleEventArgs(propertyPath, (float)prevId, (float)entityId, EditLifecyclePhase.Commit, this);
            outEv.IntValue = entityId;
            outEv.NewText = EditorMath.IntToStr(entityId);
            RaisePropertyEdited(outEv);
            RaisePropertyCommitted(outEv);
            break;
        }
    }

    public void AssignAssetPath(string propertyPath, string assetPath) {
        if (propertyPath == null || propertyPath.Length == 0) { return; }
        string nextPath = assetPath == null ? "" : assetPath;
        for (int i = 0; i < _orderedRowKeys.Length; i += 1) {
            string k = _orderedRowKeys[i];
            if (!_rowsByKey.ContainsKey(k)) { continue; }
            PropertyGridRowEntry entry = _rowsByKey[k];
            if (entry.Item == null || entry.Item.PropertyPath != propertyPath) { continue; }
            if (entry.Item.IsReadOnly) { return; }
            string oldTxt = entry.Item.StringValue;
            entry.Item.StringValue = nextPath;
            entry.Item.IsMixedValue = false;
            if (entry.AssetText != null) {
                entry.Syncing = true;
                entry.AssetText.Text = ExtractAssetFileName(nextPath);
                entry.AssetText.PlaceholderText = entry.Item.AssetFilter.Length > 0 ? ("Asset (" + entry.Item.AssetFilter + ")") : "None (Asset)";
                entry.AssetText.SetToolTip(nextPath.Length > 0 ? nextPath : "None");
                entry.Syncing = false;
            }
            PropertyAssetPickRequested(this, new PropertyAssetActionEventArgs(propertyPath, "Drop", entry.Item.AssetFilter, nextPath, this));
            var outEv = new ValueEditLifecycleEventArgs(propertyPath, 0.0f, 0.0f, EditLifecyclePhase.Commit, this);
            outEv.OldText = oldTxt;
            outEv.NewText = nextPath;
            RaisePropertyEdited(outEv);
            RaisePropertyCommitted(outEv);
            break;
        }
    }

    private bool MatchesFilter(InspectorPropertyItem item) {
        if (_filterText.Length == 0) { return true; }
        if (item.DisplayName != null && item.DisplayName.ToLower().Contains(_filterText)) { return true; }
        if (item.PropertyPath != null && item.PropertyPath.ToLower().Contains(_filterText)) { return true; }
        if (item.Category != null && item.Category.ToLower().Contains(_filterText)) { return true; }
        if (item.GroupKey != null && item.GroupKey.ToLower().Contains(_filterText)) { return true; }
        if (item.HeaderText != null && item.HeaderText.ToLower().Contains(_filterText)) { return true; }
        return false;
    }

    private static string ResolveCardKey(InspectorPropertyItem item) {
        if (item.GroupKey != null && item.GroupKey.Length > 0) { return item.GroupKey; }
        if (item.Category != null && item.Category.Length > 0) { return item.Category; }
        return "General";
    }

    private static string MakeBaseRowKey(InspectorPropertyItem item) {
        string tk = item.TypeKind == null ? "float" : item.TypeKind;
        if (item.PropertyPath != null && item.PropertyPath.Length > 0) {
            return item.PropertyPath + "\n" + tk;
        }
        string hdr = item.HeaderText == null ? "" : item.HeaderText;
        string cat = item.Category == null ? "General" : item.Category;
        return "__hdr__\n" + cat + "\n" + hdr + "\n" + tk;
    }

    private static int Pow2Int(int bit) {
        int p = 1;
        for (int i = 0; i < bit; i += 1) { p = p * 2; }
        return p;
    }

    private static bool HasMaskBit(int mask, int bit) {
        if (bit < 0 || bit > 31) { return false; }
        if (bit == 31) { return mask < 0; }
        int low31 = mask < 0 ? ((mask + 2147483647) + 1) : mask;
        int p = Pow2Int(bit);
        return ((low31 / p) % 2) != 0;
    }

    internal static int ToggleMaskBit(int mask, int bit) {
        if (bit < 0 || bit > 31) { return mask; }
        if (bit == 31) {
            return mask < 0 ? ((mask + 2147483647) + 1) : ((mask - 2147483647) - 1);
        }
        int low31 = mask < 0 ? ((mask + 2147483647) + 1) : mask;
        int p = Pow2Int(bit);
        if (((low31 / p) % 2) != 0) {
            return mask - p;
        }
        return mask + p;
    }

    internal static string FormatCompactFloat(float v) {
        bool neg = v < 0.0f;
        float av = neg ? -v : v;
        int scaled = EditorMath.RoundToInt(av * 100.0f);
        int whole = scaled / 100;
        int frac = scaled % 100;
        string fs = EditorMath.IntToStr(frac);
        if (fs.Length < 2) { fs = "0" + fs; }
        return (neg ? "-" : "") + EditorMath.IntToStr(whole) + "." + fs;
    }

    private static void ApplyCardExpandedVisual(PropertyGridCardEntry card, bool expanded) {
        if (card == null) { return; }
        card.IsExpanded = expanded;
        if (card.ChevronPath != null) {
            card.ChevronPath.Data = expanded
                ? "M3,5 L8,10 L13,5 L14.5,6.5 L8,13 L1.5,6.5 Z"
                : "M5,3 L10,8 L5,13 L6.5,14.5 L13,8 L6.5,1.5 Z";
        }
        if (card.BodyPanel != null) {
            card.BodyPanel.Visibility = expanded ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    private Button MakeHiddenCompatCardActionButton() {
        var btn = new Button();
        btn.Width = 2.0f;
        btn.Height = 6.0f;
        btn.Opacity = 0.01f;
        btn.Padding = new Thickness(0.0f);
        btn.MarkLocalProperty("Padding");
        btn.BorderThickness = new Thickness(0.0f);
        btn.MarkLocalProperty("BorderThickness");
        btn.Background = new SolidColorBrush("#00000000");
        btn.MarkLocalProperty("Background");
        btn.BorderBrush = new SolidColorBrush("#00000000");
        btn.MarkLocalProperty("BorderBrush");
        return btn;
    }

    private MenuItem MakeCardMenuItem(string iconSvg, string fallbackLabel, string locKey, string fgToken, string fgFallbackHex) {
        var mi = new MenuItem();
        mi.Padding = new Thickness(8.0f, 4.0f, 10.0f, 4.0f);
        mi.MarkLocalProperty("Padding");
        mi.CornerRadius = new CornerRadius(4.0f);
        mi.MarkLocalProperty("CornerRadius");
        mi.FontSize = 12.0f;

        var row = new Grid();
        row.SetColumnDefinitions("16,*");
        row.ColumnSpacing = 6.0f;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.IsHitTestVisible = false;

        var ic = new Path(iconSvg);
        ic.Width = 12.0f;
        ic.Height = 12.0f;
        ic.Stretch = Stretch.Uniform;
        ic.HorizontalAlignment = HorizontalAlignment.Center;
        ic.VerticalAlignment = VerticalAlignment.Center;
        ic.Fill = new SolidColorBrush(fgFallbackHex);
        ic.SetResourceReference("Fill", fgToken);
        ic.IsHitTestVisible = false;
        UIElement.SetGridColumn(ic, 0);
        row.AddChild(ic);

        var txt = new TextBlock(fallbackLabel);
        txt.SetResourceReference("Text", locKey);
        txt.FontSize = 12.0f;
        txt.VerticalAlignment = VerticalAlignment.Center;
        txt.Foreground = new SolidColorBrush(fgFallbackHex);
        txt.SetResourceReference("Foreground", fgToken);
        txt.IsHitTestVisible = false;
        UIElement.SetGridColumn(txt, 1);
        row.AddChild(txt);

        mi.SetHeader(row);
        return mi;
    }

    private static bool IsTransformCard(string cardKey, string category) {
        string ck = cardKey == null ? "" : cardKey.Trim().ToLower();
        string cat = category == null ? "" : category.Trim().ToLower();
        return cat == "transform" || ck == "transform" || ck == "comp_transform" || ck == "card_transform";
    }

    private static string ResolveCardIconSvg(string cardKey, string category) {
        string key = ((category == null ? "" : category) + " " + (cardKey == null ? "" : cardKey)).ToLower();
        if (key.Contains("transform")) {
            return "M12,2 L15,5 H13 V11 H19 V9 L22,12 L19,15 V13 H13 V19 H15 L12,22 L9,19 H11 V13 H5 V15 L2,12 L5,9 V11 H11 V5 H9 Z";
        }
        if (key.Contains("camera")) {
            return "M3,7 H15 V17 H3 Z M15,10 L21,7 V17 L15,14 Z";
        }
        if (key.Contains("light")) {
            return "M12,3 L14,7 H10 Z M12,17 L14,21 H10 Z M3,12 L7,10 V14 Z M17,10 L21,12 L17,14 Z M12,8 A4,4 0 1,0 12,16 A4,4 0 1,0 12,8 Z";
        }
        if (key.Contains("mesh")) {
            return "M12,2 L21,7.5 L18,19.5 L6,19.5 L3,7.5 Z M11.2,4.8 L5.4,8.4 L11.2,11.4 Z M12.8,4.8 V11.4 L18.6,8.4 Z M5.3,10.2 L7.1,17.4 L10.9,13.1 Z M18.7,10.2 L13.1,13.1 L16.9,17.4 Z M12,14.2 L8.6,18.0 H15.4 Z";
        }
        if (key.Contains("sprite")) {
            return "M3,4 H21 V20 H3 Z M6,16 H19 L16,10 L13,14 L10,11 Z";
        }
        if (key.Contains("tilemap")) {
            return "M3,3 H11 V11 H3 Z M13,3 H21 V11 H13 Z M3,13 H11 V21 H3 Z M13,13 H21 V21 H13 Z";
        }
        if (key.Contains("collider")) {
            return "M4,4 H20 V20 H4 Z M7,7 V17 H17 V7 Z";
        }
        if (key.Contains("rigidbody") || key.Contains("rigid_body")) {
            return "M12,2 L19,5.8 V12.2 L12,16 L5,12.2 V5.8 Z M12,4.1 L7,6.8 L12,9.5 L17,6.8 Z M11,16.5 H13 V19.5 H15.5 L12,23 L8.5,19.5 H11 Z";
        }
        if (key.Contains("audio")) {
            return "M11,5 L6,9 H2 V15 H6 L11,19 Z M14.5,8.2 A4.8,4.8 0 0,1 14.5,15.8 L13.3,14.5 A3.1,3.1 0 0,0 13.3,9.5 Z M17.2,5.3 A8.8,8.8 0 0,1 17.2,18.7 L15.9,17.4 A7.0,7.0 0 0,0 15.9,6.6 Z";
        }
        if (key.Contains("particle")) {
            return "M10,2 L12.2,7.8 L18,10 L12.2,12.2 L10,18 L7.8,12.2 L2,10 L7.8,7.8 Z M18.5,2 L19.5,4.5 L22,5.5 L19.5,6.5 L18.5,9 L17.5,6.5 L15,5.5 L17.5,4.5 Z M18,14.5 L19,17 L21.5,18 L19,19 L18,21.5 L17,19 L14.5,18 L17,17 Z";
        }
        if (key.Contains("navagent") || key.Contains("nav_agent")) {
            return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M12,2 L20,21 L12,17 L4,21 Z";
        }
        if (key.Contains("uidocument") || key.Contains("ui_document") || key.Contains("uimount") || key.Contains("ui_mount")) {
            return "M2,4 H22 V20 H2 Z M4,6 V18 H20 V6 Z M6,8 H10 V9.6 H7.6 V12 H6 Z M14,8 H18 V12 H16.4 V9.6 H14 Z M6,12.8 H7.6 V14.4 H10 V16 H6 Z M16.4,12.8 H18 V16 H14 V14.4 H16.4 Z";
        }
        if (key.Contains("animator") || key.Contains("motion")) {
            return "M14.5,2.5 A2.2,2.2 0 1,0 14.5,6.9 A2.2,2.2 0 1,0 14.5,2.5 Z M9.5,7.2 L14.2,7.8 L18.5,10.5 L17.4,12.1 L14,10 L12.5,13.5 L16.5,16.5 L15,21.5 L13.1,20.9 L14.2,17.3 L10.8,14.8 L8.5,18.5 L4.5,19.5 L4,17.6 L7.2,16.8 L10.5,11.5 L8.8,9.4 L6.2,11.2 L5,9.6 Z";
        }
        if (key.Contains("script") || key.Contains("behavior")) {
            return "M9,6 L3,12 L9,18 L10.5,16.5 L6,12 L10.5,7.5 Z M15,6 L21,12 L15,18 L13.5,16.5 L18,12 L13.5,7.5 Z";
        }
        if (key.Contains("worldenvironment") || key.Contains("world_environment") || key.Contains("world_env")) {
            return "M12,3 A9,9 0 1,0 12,21 A9,9 0 1,0 12,3 Z M12,5 A7,7 0 0,1 18.7,10 H5.3 A7,7 0 0,1 12,5 Z M2,11.2 H22 V12.8 H2 Z M6.5,15 H17.5 V16.6 H6.5 Z M9,18 H15 V19.5 H9 Z";
        }
        return "M12,2 L21,7 V17 L12,22 L3,17 V7 Z M12,4.3 L5.2,8.1 L12,11.9 L18.8,8.1 Z";
    }

    private PropertyGridCardEntry GetOrCreateCard(string cardKey, string category) {
        if (_cardsByKey.ContainsKey(cardKey)) {
            PropertyGridCardEntry existing = _cardsByKey[cardKey];
            existing.Category = category;
            if (existing.TitleLabel != null) {
                existing.TitleLabel.Text = category;
                existing.TitleLabel.SetToolTip(category);
            }
            if (existing.IconPath != null) {
                existing.IconPath.Data = ResolveCardIconSvg(cardKey, category);
            }
            if (existing.EnabledCheckBox != null) {
                existing.EnabledCheckBox.Visibility = IsTransformCard(cardKey, category) ? Visibility.Collapsed : Visibility.Visible;
            }
            return existing;
        }

        var card = new PropertyGridCardEntry();
        card.CardKey = cardKey;
        card.Category = category;
        card.IsExpanded = !_cardCollapsedState.ContainsKey(cardKey) || !_cardCollapsedState[cardKey];
        card.IsCardEnabled = !_cardEnabledState.ContainsKey(cardKey) || _cardEnabledState[cardKey];

        card.CardRoot = new Border();
        card.CardRoot.Background = new SolidColorBrush("#FF1E1E1E");
        card.CardRoot.SetResourceReference("Background", "Theme.BgCard");
        card.CardRoot.BorderBrush = new SolidColorBrush("#FF2B2B2F");
        card.CardRoot.SetResourceReference("BorderBrush", "Theme.BorderSubtle");
        card.CardRoot.BorderThickness = new Thickness(1.0f);
        card.CardRoot.CornerRadius = new CornerRadius(4.0f);

        card.CardStack = new StackPanel();
        card.CardStack.Orientation = Orientation.Vertical;
        card.CardRoot.Child = card.CardStack;

        card.HeaderBorder = new Border();
        card.HeaderBorder.Background = new SolidColorBrush("#FF252526");
        card.HeaderBorder.SetResourceReference("Background", "Theme.BgCardHeader");
        card.HeaderBorder.BorderBrush = new SolidColorBrush("#FF2B2B2F");
        card.HeaderBorder.SetResourceReference("BorderBrush", "Theme.BorderSubtle");
        card.HeaderBorder.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 1.0f);
        card.HeaderBorder.Padding = new Thickness(6.0f, 3.0f, 4.0f, 3.0f);
        card.CardStack.AddChild(card.HeaderBorder);

        var headerGrid = new Grid();
        headerGrid.SetColumnDefinitions("20,*,Auto,24");
        headerGrid.ColumnSpacing = 4.0f;
        card.HeaderBorder.Child = headerGrid;

        card.ToggleBtn = new Button();
        card.ChevronPath = new Path(card.IsExpanded
            ? "M3,5 L8,10 L13,5 L14.5,6.5 L8,13 L1.5,6.5 Z"
            : "M5,3 L10,8 L5,13 L6.5,14.5 L13,8 L6.5,1.5 Z");
        card.ChevronPath.Width = 8.5f;
        card.ChevronPath.Height = 8.5f;
        card.ChevronPath.Stretch = Stretch.Uniform;
        card.ChevronPath.Fill = new SolidColorBrush("#FF85858A");
        card.ChevronPath.SetResourceReference("Fill", "Theme.TextMuted");
        card.ChevronPath.HorizontalAlignment = HorizontalAlignment.Center;
        card.ChevronPath.VerticalAlignment = VerticalAlignment.Center;
        card.ChevronPath.IsHitTestVisible = false;
        card.ToggleBtn.Content = card.ChevronPath;
        card.ToggleBtn.Width = 20.0f;
        card.ToggleBtn.Height = 20.0f;
        card.ToggleBtn.Padding = new Thickness(0.0f);
        card.ToggleBtn.MarkLocalProperty("Padding");
        card.ToggleBtn.Background = new SolidColorBrush("#00000000");
        card.ToggleBtn.SetResourceReference("Background", "Theme.Transparent");
        card.ToggleBtn.MarkLocalProperty("Background");
        card.ToggleBtn.BorderBrush = new SolidColorBrush("#00000000");
        card.ToggleBtn.SetResourceReference("BorderBrush", "Theme.Transparent");
        card.ToggleBtn.MarkLocalProperty("BorderBrush");
        card.ToggleBtn.BorderThickness = new Thickness(0.0f);
        card.ToggleBtn.MarkLocalProperty("BorderThickness");
        UIElement.SetGridColumn(card.ToggleBtn, 0);
        headerGrid.AddChild(card.ToggleBtn);

        var titleCluster = new Grid();
        titleCluster.SetColumnDefinitions("Auto,Auto,*");
        titleCluster.ColumnSpacing = 5.0f;
        titleCluster.VerticalAlignment = VerticalAlignment.Center;

        card.EnabledCheckBox = new CheckBox();
        card.EnabledCheckBox.Width = 16.0f;
        card.EnabledCheckBox.Height = 16.0f;
        card.EnabledCheckBox.IsChecked = card.IsCardEnabled;
        card.EnabledCheckBox.VerticalAlignment = VerticalAlignment.Center;
        card.EnabledCheckBox.SetToolTip("Enable / Disable Component");
        card.EnabledCheckBox.Visibility = IsTransformCard(cardKey, category) ? Visibility.Collapsed : Visibility.Visible;
        UIElement.SetGridColumn(card.EnabledCheckBox, 0);
        titleCluster.AddChild(card.EnabledCheckBox);

        card.IconPath = new Path(ResolveCardIconSvg(cardKey, category));
        card.IconPath.Width = 14.0f;
        card.IconPath.Height = 14.0f;
        card.IconPath.Stretch = Stretch.Uniform;
        card.IconPath.Fill = new SolidColorBrush("#FFC5C5C8");
        card.IconPath.SetResourceReference("Fill", "Theme.TextSecondary");
        card.IconPath.HorizontalAlignment = HorizontalAlignment.Center;
        card.IconPath.VerticalAlignment = VerticalAlignment.Center;
        card.IconPath.Margin = new Thickness(2.0f, 0.0f, 6.0f, 0.0f);
        card.IconPath.IsHitTestVisible = false;
        card.IconPath.Opacity = card.IsCardEnabled ? 1.0f : 0.5f;
        UIElement.SetGridColumn(card.IconPath, 1);
        titleCluster.AddChild(card.IconPath);

        card.TitleLabel = new TextBlock();
        card.TitleLabel.Text = category;
        card.TitleLabel.FontSize = 12.5f;
        card.TitleLabel.FontWeight = "SemiBold";
        card.TitleLabel.TextTrimming = TextTrimming.CharacterEllipsis;
        card.TitleLabel.Foreground = new SolidColorBrush("#FFECECEC");
        card.TitleLabel.SetResourceReference("Foreground", "Theme.TextPrimary");
        card.TitleLabel.VerticalAlignment = VerticalAlignment.Center;
        card.TitleLabel.Opacity = card.IsCardEnabled ? 1.0f : 0.55f;
        card.TitleLabel.SetToolTip(category);
        UIElement.SetGridColumn(card.TitleLabel, 2);
        titleCluster.AddChild(card.TitleLabel);

        UIElement.SetGridColumn(titleCluster, 1);
        headerGrid.AddChild(titleCluster);

        // Keep ChildAt(2) StackPanel with wired Reset/Copy/Paste/Remove handles for E2E & CTest compatibility
        var actions = new StackPanel();
        actions.Orientation = Orientation.Horizontal;
        actions.Spacing = 0.0f;
        actions.VerticalAlignment = VerticalAlignment.Center;
        card.ResetBtn = MakeHiddenCompatCardActionButton();
        card.CopyBtn = MakeHiddenCompatCardActionButton();
        card.PasteBtn = MakeHiddenCompatCardActionButton();
        card.RemoveBtn = MakeHiddenCompatCardActionButton();
        card.RemoveBtn.Visibility = Visibility.Collapsed;
        actions.AddChild(card.ResetBtn);
        actions.AddChild(card.CopyBtn);
        actions.AddChild(card.PasteBtn);
        actions.AddChild(card.RemoveBtn);
        UIElement.SetGridColumn(actions, 2);
        headerGrid.AddChild(actions);

        // Compact component actions dropdown.
        card.MoreMenuBtn = new Button();
        card.MoreMenuBtn.Width = 22.0f;
        card.MoreMenuBtn.Height = 20.0f;
        card.MoreMenuBtn.Padding = new Thickness(0.0f);
        card.MoreMenuBtn.MarkLocalProperty("Padding");
        card.MoreMenuBtn.CornerRadius = new CornerRadius(3.0f);
        card.MoreMenuBtn.MarkLocalProperty("CornerRadius");
        card.MoreMenuBtn.BorderThickness = new Thickness(0.0f);
        card.MoreMenuBtn.MarkLocalProperty("BorderThickness");
        card.MoreMenuBtn.Background = new SolidColorBrush("#00000000");
        card.MoreMenuBtn.SetResourceReference("Background", "Theme.Transparent");
        card.MoreMenuBtn.MarkLocalProperty("Background");
        card.MoreMenuBtn.BorderBrush = new SolidColorBrush("#00000000");
        card.MoreMenuBtn.SetResourceReference("BorderBrush", "Theme.Transparent");
        card.MoreMenuBtn.MarkLocalProperty("BorderBrush");
        card.MoreMenuBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
        card.MoreMenuBtn.VerticalContentAlignment = VerticalAlignment.Center;
        card.MoreMenuBtn.SetToolTip("Component Options");
        var moreDots = new Path("M10.4,4 H13.6 V7.2 H10.4 Z M10.4,10.4 H13.6 V13.6 H10.4 Z M10.4,16.8 H13.6 V20 H10.4 Z");
        moreDots.Width = 12.0f;
        moreDots.Height = 12.0f;
        moreDots.Stretch = Stretch.Uniform;
        moreDots.Margin = new Thickness(3.0f, 0.0f, 3.0f, 0.0f);
        moreDots.Fill = new SolidColorBrush("#FFC5C5C8");
        moreDots.SetResourceReference("Fill", "Theme.TextSecondary");
        moreDots.HorizontalAlignment = HorizontalAlignment.Center;
        moreDots.VerticalAlignment = VerticalAlignment.Center;
        moreDots.IsHitTestVisible = false;
        card.MoreMenuBtn.Content = moreDots;
        UIElement.SetGridColumn(card.MoreMenuBtn, 3);
        headerGrid.AddChild(card.MoreMenuBtn);

        var overflowMenu = new ContextMenu();
        overflowMenu.Effect = null;
        overflowMenu.MarkLocalProperty("Effect");
        overflowMenu.Background = new SolidColorBrush("#FF2A2A2D");
        overflowMenu.SetResourceReference("Background", "Theme.BgSurface");
        overflowMenu.BorderBrush = new SolidColorBrush("#FF333337");
        overflowMenu.SetResourceReference("BorderBrush", "Theme.Border");
        overflowMenu.BorderThickness = new Thickness(1.0f);
        overflowMenu.MarkLocalProperty("BorderThickness");
        overflowMenu.CornerRadius = new CornerRadius(6.0f);
        overflowMenu.MarkLocalProperty("CornerRadius");
        overflowMenu.Padding = new Thickness(4.0f);
        overflowMenu.MarkLocalProperty("Padding");

        MenuItem miReset = MakeCardMenuItem(
            "M12,5 A7,7 0 1,1 5.5,14.5 H7.7 A5,5 0 1,0 12,7 V10 L7.5,6.5 L12,3 Z",
            "Reset Component",
            "CardResetComponent",
            "Theme.TextPrimary",
            "#FFECECEC");
        MenuItem miCopy = MakeCardMenuItem(
            "M8,8 H19 V20 H8 Z M5,4 H15 V6 H7 V16 H5 Z",
            "Copy Component",
            "CardCopyComponent",
            "Theme.TextPrimary",
            "#FFECECEC");
        MenuItem miPaste = MakeCardMenuItem(
            "M9,3 H15 V6 H19 V21 H5 V6 H9 Z M11,4 V5 H13 V4 Z",
            "Paste Values",
            "CardPasteValues",
            "Theme.TextPrimary",
            "#FFECECEC");
        var sepRemove = new Separator();
        sepRemove.Height = 1.0f;
        sepRemove.Margin = new Thickness(6.0f, 4.0f, 6.0f, 4.0f);
        sepRemove.Background = new SolidColorBrush("#FF333337");
        sepRemove.SetResourceReference("Background", "Theme.Border");
        sepRemove.Visibility = Visibility.Collapsed;
        MenuItem miRemove = MakeCardMenuItem(
            "M6,7 H18 V20 A1,1 0 0,1 17,21 H7 A1,1 0 0,1 6,20 Z M4,4 H9 L10,2.5 H14 L15,4 H20 V6 H4 Z M9,9 V18 H11 V9 Z M13,9 V18 H15 V9 Z",
            "Remove Component",
            "CardRemoveComponent",
            "Theme.Danger",
            "#FFF14C4C");
        miRemove.Visibility = Visibility.Collapsed;

        overflowMenu.AddItem(miReset);
        overflowMenu.AddItem(miCopy);
        overflowMenu.AddItem(miPaste);
        overflowMenu.AddItem(sepRemove);
        overflowMenu.AddItem(miRemove);

        card.OverflowMenu = overflowMenu;
        card.RemoveMenuSep = sepRemove;
        card.RemoveMenuItem = miRemove;
        card.MoreMenuBtn.ContextMenu = overflowMenu;

        card.BodyPanel = new StackPanel();
        card.BodyPanel.Orientation = Orientation.Vertical;
        card.BodyPanel.Spacing = 2.0f;
        card.BodyPanel.Margin = new Thickness(2.0f);
        card.CardStack.AddChild(card.BodyPanel);

        ApplyCardExpandedVisual(card, card.IsExpanded);

        PropertyGrid self = this;
        PropertyGridCardEntry capturedCard = card;
        card.ToggleBtn.Click += (object s, RoutedEventArgs e) => {
            self.SetCardExpanded(capturedCard.CardKey, !capturedCard.IsExpanded);
        };
        card.EnabledCheckBox.Click += (object s, RoutedEventArgs e) => {
            if (capturedCard.SyncingCardEnabled) { return; }
            bool nextEn = capturedCard.EnabledCheckBox.IsChecked;
            capturedCard.IsCardEnabled = nextEn;
            self._cardEnabledState[capturedCard.CardKey] = nextEn;
            if (capturedCard.TitleLabel != null) { capturedCard.TitleLabel.Opacity = nextEn ? 1.0f : 0.55f; }
            if (capturedCard.IconPath != null) { capturedCard.IconPath.Opacity = nextEn ? 1.0f : 0.5f; }
            self.RaiseCardEnabledChanged(new PropertyCardEnabledEventArgs(capturedCard.CardKey, capturedCard.Category, nextEn, self));
            if (self.OnCardEnabledToggled != null) {
                var cb = self.OnCardEnabledToggled;
                cb(capturedCard.CardKey, nextEn);
            }
            var actEv = new PropertyCardActionEventArgs(capturedCard.CardKey, capturedCard.Category, nextEn ? "Enable" : "Disable", self);
            actEv.IsEnabled = nextEn;
            self.RaiseCardAction(actEv);
        };
        card.ResetBtn.Click += (object s, RoutedEventArgs e) => {
            self.TriggerCardAction(capturedCard.CardKey, "Reset");
        };
        card.CopyBtn.Click += (object s, RoutedEventArgs e) => {
            self.TriggerCardAction(capturedCard.CardKey, "Copy");
        };
        card.PasteBtn.Click += (object s, RoutedEventArgs e) => {
            self.TriggerCardAction(capturedCard.CardKey, "Paste");
        };
        card.RemoveBtn.Click += (object s, RoutedEventArgs e) => {
            self.TriggerCardAction(capturedCard.CardKey, "Remove");
        };
        miReset.Click += (object s, RoutedEventArgs e) => {
            self.TriggerCardAction(capturedCard.CardKey, "Reset");
        };
        miCopy.Click += (object s, RoutedEventArgs e) => {
            self.TriggerCardAction(capturedCard.CardKey, "Copy");
        };
        miPaste.Click += (object s, RoutedEventArgs e) => {
            self.TriggerCardAction(capturedCard.CardKey, "Paste");
        };
        miRemove.Click += (object s, RoutedEventArgs e) => {
            self.TriggerCardAction(capturedCard.CardKey, "Remove");
        };
        card.MoreMenuBtn.Click += (object s, RoutedEventArgs e) => {
            if (capturedCard.OverflowMenu == null) { return; }
            if (capturedCard.OverflowMenu.IsOpen) {
                capturedCard.OverflowMenu.IsOpen = false;
                return;
            }
            capturedCard.OverflowMenu.RefreshDynamicResourcesRecursive();
            capturedCard.OverflowMenu.PlacementTarget = capturedCard.MoreMenuBtn;
            capturedCard.OverflowMenu.IsOpen = true;
        };

        _cardsByKey[cardKey] = card;
        return card;
    }

    private static void ParseEnumOptionsIntoEntry(PropertyGridRowEntry entry, string[] opts) {
        int n = opts == null ? 0 : opts.Length;
        var names = new string[n];
        var vals = new int[n];
        string sig = "";
        for (int i = 0; i < n; i += 1) {
            string raw = opts[i] == null ? "" : opts[i];
            int eq = raw.IndexOf("=");
            if (eq > 0) {
                names[i] = raw.Substring(0, eq);
                vals[i] = ParseUtil.ParseInt(raw.Substring(eq + 1), i);
            } else {
                names[i] = raw;
                vals[i] = i;
            }
            sig = sig + raw + "\n";
        }
        entry.EnumNames = names;
        entry.EnumValues = vals;
        entry.CachedEnumSig = sig;
    }

    private void SyncColorPickerFromItem(ColorPicker cp, InspectorPropertyItem item) {
        if (cp == null || item == null) { return; }
        float r = item.ColorR;
        float g = item.ColorG;
        float b = item.ColorB;
        float a = item.ColorA;
        if (r == 1.0f && g == 1.0f && b == 1.0f && a == 1.0f && item.StringValue != null && item.StringValue.StartsWith("#")) {
            uint parsed = ParseUtil.ParseHexColor(item.StringValue, 0u);
            if (parsed != 0u || item.StringValue == "#00000000" || item.StringValue == "#0000") {
                a = (float)((parsed / 16777216u) % 256u) / 255.0f;
                b = (float)((parsed / 65536u) % 256u) / 255.0f;
                g = (float)((parsed / 256u) % 256u) / 255.0f;
                r = (float)(parsed % 256u) / 255.0f;
            }
        }
        cp.IsHdr = item.ColorHdr;
        cp.IsReadOnly = item.IsReadOnly;
        cp.PropertyPath = item.PropertyPath;
        cp.IsMixed = item.IsMixedValue;
        cp.SetColor(r, g, b, a, false);
    }

    internal void RefreshLayerMaskButtons(PropertyGridRowEntry entry, int maskVal, bool isMixed) {
        if (entry == null || entry.LayerButtons == null) { return; }
        for (int i = 0; i < entry.LayerButtons.Length; i += 1) {
            Button btn = entry.LayerButtons[i];
            if (btn == null) { continue; }
            bool active = !isMixed && HasMaskBit(maskVal, i);
            btn.Background = new SolidColorBrush(active ? "#FF323641" : "#FF262932");
            btn.SetResourceReference("Background", active ? "Theme.BgToggleActive" : "Theme.BgInput");
            btn.BorderBrush = new SolidColorBrush(active ? "#FF474D5C" : "#FF2C303A");
            btn.SetResourceReference("BorderBrush", active ? "Theme.BorderToggleActive" : "Theme.Border");
        }
        if (entry.LayerSummary != null) {
            entry.LayerSummary.Text = isMixed ? "—" : ("0x" + EditorMath.IntToStr(maskVal));
        }
    }

    private PropertyGridRowEntry CreateRowEntry(string rowKey, string cardKey, InspectorPropertyItem item) {
        var entry = new PropertyGridRowEntry();
        entry.Key = rowKey;
        entry.CardKey = cardKey;
        entry.TypeKind = item.TypeKind == null ? "float" : item.TypeKind;
        entry.Item = item;

        entry.WrapperPanel = new StackPanel();
        entry.WrapperPanel.Orientation = Orientation.Vertical;
        entry.WrapperPanel.Spacing = 2.0f;

        entry.HeaderBorder = new Border();
        entry.HeaderBorder.Padding = new Thickness(6.0f, 4.0f, 6.0f, 2.0f);
        entry.HeaderBorder.Background = new SolidColorBrush("#FF252526");
        entry.HeaderBorder.SetResourceReference("Background", "Theme.BgCardHeader");
        entry.HeaderBorder.CornerRadius = new CornerRadius(2.0f);
        entry.HeaderLabel = new TextBlock();
        entry.HeaderLabel.FontSize = 11.0f;
        entry.HeaderLabel.FontWeight = "Bold";
        entry.HeaderLabel.Foreground = new SolidColorBrush("#FF3794FF");
        entry.HeaderLabel.SetResourceReference("Foreground", "Theme.AccentHover");
        entry.HeaderBorder.Child = entry.HeaderLabel;
        entry.HeaderBorder.Visibility = Visibility.Collapsed;
        entry.WrapperPanel.AddChild(entry.HeaderBorder);

        entry.RowRoot = new Border();
        entry.RowRoot.Padding = new Thickness(6.0f, 3.0f, 4.0f, 3.0f);
        entry.RowRoot.Background = new SolidColorBrush("#FF1E1E1E");
        entry.RowRoot.SetResourceReference("Background", "Theme.BgCard");
        entry.RowRoot.BorderThickness = new Thickness(3.0f, 0.0f, 0.0f, 0.0f);
        entry.WrapperPanel.AddChild(entry.RowRoot);

        string tk = entry.TypeKind;
        bool fullSpanCustom = (tk == "custom_host" && (item.DisplayName == null || item.DisplayName.Length == 0));
        entry.IsFullSpanCustomHost = fullSpanCustom;

        entry.RowGrid = new Grid();
        entry.RowGrid.SetColumnDefinitions(fullSpanCustom ? "*" : ComputeRowColumnSpec());
        entry.RowGrid.ColumnSpacing = fullSpanCustom ? 0.0f : 3.0f;
        entry.RowRoot.Child = entry.RowGrid;

        PropertyGrid self = this;
        PropertyGridRowEntry capEntry = entry;

        entry.NameLabel = new TextBlock();
        entry.NameLabel.FontSize = 12.0f;
        entry.NameLabel.TextTrimming = TextTrimming.CharacterEllipsis;
        entry.NameLabel.Foreground = new SolidColorBrush("#FFC5C5C8");
        entry.NameLabel.SetResourceReference("Foreground", "Theme.TextSecondary");
        entry.NameLabel.VerticalAlignment = VerticalAlignment.Center;
        entry.NameLabel.MouseRightButtonUp += (object s, MouseButtonEventArgs me) => {
            if (me != null && !me.Handled) {
                self.OpenRowContextMenu(capEntry, capEntry.RowRoot, me.X, me.Y);
                me.Handled = true;
            }
        };
        entry.RowRoot.MouseRightButtonUp += (object s, MouseButtonEventArgs me) => {
            if (me != null && !me.Handled && !(InputDispatcher.FocusedElement() is TextBox)) {
                self.OpenRowContextMenu(capEntry, capEntry.RowRoot, me.X, me.Y);
                me.Handled = true;
            }
        };
        if (!fullSpanCustom) {
            UIElement.SetGridColumn(entry.NameLabel, 0);
            entry.RowGrid.AddChild(entry.NameLabel);
        }

        var colGrip = new Border();
        colGrip.Width = 5.0f;
        colGrip.Background = new SolidColorBrush("#01000000");
        colGrip.Cursor = CursorKind.SizeWE;
        var gripLine = new Border();
        gripLine.Width = 1.0f;
        gripLine.HorizontalAlignment = HorizontalAlignment.Center;
        gripLine.Background = new SolidColorBrush("#2285858A");
        colGrip.Child = gripLine;
        bool draggingCol = false;
        float dragStartX = 0.0f;
        float dragStartW = 114.0f;
        Border capGrip = colGrip;
        Border capGripLine = gripLine;
        colGrip.MouseEnter += (object s, MouseEventArgs me) => {
            capGripLine.Background = new SolidColorBrush("#FF3794FF");
        };
        colGrip.MouseLeave += (object s, MouseEventArgs me) => {
            if (!draggingCol) {
                capGripLine.Background = new SolidColorBrush("#2285858A");
            }
        };
        colGrip.MouseLeftButtonDown += (object s, MouseButtonEventArgs me) => {
            if (me == null) { return; }
            draggingCol = true;
            dragStartX = me.X;
            dragStartW = self._labelColWidth;
            capGrip.CaptureMouse();
            me.Handled = true;
        };
        colGrip.MouseMove += (object s, MouseEventArgs me) => {
            if (!draggingCol || me == null) { return; }
            self.SetLabelColumnWidthInteractive(dragStartW + (me.X - dragStartX));
        };
        colGrip.MouseLeftButtonUp += (object s, MouseButtonEventArgs me) => {
            if (!draggingCol) { return; }
            draggingCol = false;
            capGrip.ReleaseMouseCapture();
            capGripLine.Background = new SolidColorBrush("#2285858A");
            if (me != null) { me.Handled = true; }
        };
        entry.ColResizer = colGrip;
        if (!fullSpanCustom) {
            UIElement.SetGridColumn(colGrip, 1);
            entry.RowGrid.AddChild(colGrip);
        }

        if (tk == "float" || tk == "int") {
            var scrub = new NumericScrubber();
            scrub.Label = "";
            scrub.Decimals = tk == "int" ? 0 : 2;
            string dispLow = item.DisplayName != null ? item.DisplayName.ToLower() : "";
            string pathLow = item.PropertyPath != null ? item.PropertyPath.ToLower() : "";
            if (dispLow.Contains("(deg)") || dispLow.EndsWith(" angle") || dispLow == "fov" || dispLow == "rotation" || pathLow.Contains("rotationdeg") || pathLow.EndsWith("angle")) {
                scrub.UnitSuffix = "deg";
            } else if (dispLow.Contains("(sec)") || dispLow.Contains("duration") || pathLow.EndsWith("duration")) {
                scrub.UnitSuffix = "s";
            } else if (dispLow.Contains("(px)")) {
                scrub.UnitSuffix = "px";
            }
            // Enable industry-standard horizontal drag-scrubbing directly on the property NameLabel!
            entry.NameLabel.Cursor = CursorKind.SizeWE;
            bool lblScrubbing = false;
            bool lblMoved = false;
            float lblStartX = 0.0f;
            float lblLastX = 0.0f;
            TextBlock capNameLbl = entry.NameLabel;
            NumericScrubber capScrub = scrub;
            entry.NameLabel.MouseLeftButtonDown += (object s, MouseButtonEventArgs me) => {
                if (me == null || capScrub.IsReadOnly) { return; }
                lblScrubbing = true;
                lblMoved = false;
                lblStartX = me.X;
                lblLastX = me.X;
                capNameLbl.CaptureMouse();
                capScrub.BeginExternalLabelScrub();
                me.Handled = true;
            };
            entry.NameLabel.MouseMove += (object s, MouseEventArgs me) => {
                if (!lblScrubbing || me == null) { return; }
                if (Math.Absf(me.X - lblStartX) > 2.0f) { lblMoved = true; }
                float dx = me.X - lblLastX;
                if (lblMoved && Math.Absf(dx) > 0.001f) {
                    lblLastX = me.X;
                    capScrub.StepExternalLabelScrub(dx, me.Modifiers);
                }
            };
            entry.NameLabel.MouseLeftButtonUp += (object s, MouseButtonEventArgs me) => {
                if (!lblScrubbing) { return; }
                lblScrubbing = false;
                capNameLbl.ReleaseMouseCapture();
                if (lblMoved) {
                    capScrub.CommitExternalLabelScrub();
                }
                if (me != null) { me.Handled = true; }
            };
            scrub.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Item.FloatX = ev.NewValue;
                capEntry.Item.IntValue = EditorMath.RoundToInt(ev.NewValue);
                capEntry.Item.IsMixedValue = false;
                ev.IntValue = capEntry.Item.IntValue;
                self.RaisePropertyEdited(ev);
            };
            scrub.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Item.FloatX = ev.NewValue;
                capEntry.Item.IntValue = EditorMath.RoundToInt(ev.NewValue);
                capEntry.Item.IsMixedValue = false;
                ev.IntValue = capEntry.Item.IntValue;
                self.RaisePropertyCommitted(ev);
            };
            entry.Scrubber = scrub;
            entry.EditorRoot = scrub;
        } else if (tk == "float_range" || tk == "int_range") {
            var rangeGrid = new Grid();
            rangeGrid.SetColumnDefinitions("*,64");
            rangeGrid.ColumnSpacing = 6.0f;

            var slider = new Slider();
            slider.VerticalAlignment = VerticalAlignment.Center;
            slider.IsSnapToTickEnabled = (tk == "int_range");
            UIElement.SetGridColumn(slider, 0);
            rangeGrid.AddChild(slider);

            var scrub = new NumericScrubber();
            scrub.Label = "";
            scrub.Decimals = tk == "int_range" ? 0 : 2;
            UIElement.SetGridColumn(scrub, 1);
            rangeGrid.AddChild(scrub);

            slider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> ev) => {
                if (capEntry.Syncing || capEntry.Item.IsReadOnly) { return; }
                float nv = tk == "int_range" ? (float)EditorMath.RoundToInt(ev.NewValue) : ev.NewValue;
                capEntry.Syncing = true;
                scrub.IsMixed = false;
                scrub.Value = nv;
                capEntry.Syncing = false;
                float oldV = capEntry.Item.FloatX;
                capEntry.Item.FloatX = nv;
                capEntry.Item.IntValue = EditorMath.RoundToInt(nv);
                capEntry.Item.IsMixedValue = false;
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, oldV, nv, EditLifecyclePhase.Change, self);
                outEv.IntValue = capEntry.Item.IntValue;
                self.RaisePropertyEdited(outEv);
            };
            slider.MouseLeftButtonUp += (object s, MouseButtonEventArgs ev) => {
                if (capEntry.Syncing || capEntry.Item.IsReadOnly) { return; }
                float nv = capEntry.Item.FloatX;
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, nv, nv, EditLifecyclePhase.Commit, self);
                outEv.IntValue = capEntry.Item.IntValue;
                self.RaisePropertyCommitted(outEv);
            };
            scrub.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Syncing = true;
                slider.Value = Math.Clampf(ev.NewValue, slider.Minimum, slider.Maximum);
                capEntry.Syncing = false;
                capEntry.Item.FloatX = ev.NewValue;
                capEntry.Item.IntValue = EditorMath.RoundToInt(ev.NewValue);
                capEntry.Item.IsMixedValue = false;
                ev.IntValue = capEntry.Item.IntValue;
                self.RaisePropertyEdited(ev);
            };
            scrub.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Syncing = true;
                slider.Value = Math.Clampf(ev.NewValue, slider.Minimum, slider.Maximum);
                capEntry.Syncing = false;
                capEntry.Item.FloatX = ev.NewValue;
                capEntry.Item.IntValue = EditorMath.RoundToInt(ev.NewValue);
                capEntry.Item.IsMixedValue = false;
                ev.IntValue = capEntry.Item.IntValue;
                self.RaisePropertyCommitted(ev);
            };

            entry.RangeSlider = slider;
            entry.RangeScrubber = scrub;
            entry.EditorRoot = rangeGrid;
        } else if (tk == "vec2") {
            var v2 = new Vector2Field();
            v2.VectorChanged += (object s, EventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Item.FloatX = v2.X;
                capEntry.Item.FloatY = v2.Y;
                capEntry.Item.IsMixedValue = false;
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, v2.X, EditLifecyclePhase.Change, self);
                outEv.ValueY = v2.Y;
                outEv.NewText = PropertyGrid.FormatCompactFloat(v2.X) + "," + PropertyGrid.FormatCompactFloat(v2.Y);
                self.RaisePropertyEdited(outEv);
            };
            v2.EditCommitted += (object s, EventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Item.FloatX = v2.X;
                capEntry.Item.FloatY = v2.Y;
                capEntry.Item.IsMixedValue = false;
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, v2.X, EditLifecyclePhase.Commit, self);
                outEv.ValueY = v2.Y;
                outEv.NewText = PropertyGrid.FormatCompactFloat(v2.X) + "," + PropertyGrid.FormatCompactFloat(v2.Y);
                self.RaisePropertyCommitted(outEv);
            };
            entry.Vec2 = v2;
            entry.EditorRoot = v2;
        } else if (tk == "vec3") {
            var v3 = new Vector3Field();
            v3.VectorChanged += (object s, EventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Item.FloatX = v3.X;
                capEntry.Item.FloatY = v3.Y;
                capEntry.Item.FloatZ = v3.Z;
                capEntry.Item.IsMixedValue = false;
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, v3.X, EditLifecyclePhase.Change, self);
                outEv.ValueY = v3.Y;
                outEv.ValueZ = v3.Z;
                outEv.NewText = PropertyGrid.FormatCompactFloat(v3.X) + "," + PropertyGrid.FormatCompactFloat(v3.Y) + "," + PropertyGrid.FormatCompactFloat(v3.Z);
                self.RaisePropertyEdited(outEv);
            };
            v3.EditCommitted += (object s, EventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Item.FloatX = v3.X;
                capEntry.Item.FloatY = v3.Y;
                capEntry.Item.FloatZ = v3.Z;
                capEntry.Item.IsMixedValue = false;
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, v3.X, EditLifecyclePhase.Commit, self);
                outEv.ValueY = v3.Y;
                outEv.ValueZ = v3.Z;
                outEv.NewText = PropertyGrid.FormatCompactFloat(v3.X) + "," + PropertyGrid.FormatCompactFloat(v3.Y) + "," + PropertyGrid.FormatCompactFloat(v3.Z);
                self.RaisePropertyCommitted(outEv);
            };
            entry.Vec3 = v3;
            entry.EditorRoot = v3;
        } else if (tk == "color") {
            var cp = new ColorPicker();
            cp.ColorChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Item.ColorR = ev.ColorR;
                capEntry.Item.ColorG = ev.ColorG;
                capEntry.Item.ColorB = ev.ColorB;
                capEntry.Item.ColorA = ev.ColorA;
                capEntry.Item.FloatX = ev.ColorR;
                capEntry.Item.FloatY = ev.ColorG;
                capEntry.Item.FloatZ = ev.ColorB;
                capEntry.Item.FloatW = ev.ColorA;
                capEntry.Item.StringValue = ev.NewText;
                capEntry.Item.IsMixedValue = false;
                self.RaisePropertyEdited(ev);
            };
            cp.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                if (capEntry.Syncing) { return; }
                capEntry.Item.ColorR = ev.ColorR;
                capEntry.Item.ColorG = ev.ColorG;
                capEntry.Item.ColorB = ev.ColorB;
                capEntry.Item.ColorA = ev.ColorA;
                capEntry.Item.FloatX = ev.ColorR;
                capEntry.Item.FloatY = ev.ColorG;
                capEntry.Item.FloatZ = ev.ColorB;
                capEntry.Item.FloatW = ev.ColorA;
                capEntry.Item.StringValue = ev.NewText;
                capEntry.Item.IsMixedValue = false;
                self.RaisePropertyCommitted(ev);
            };
            entry.ColorEd = cp;
            entry.EditorRoot = cp;
        } else if (tk == "enum") {
            var combo = new ComboBox();
            combo.Height = 24.0f;
            combo.FontSize = 12.0f;
            combo.SelectionChanged += (object s, SelectionChangedEventArgs ev) => {
                if (capEntry.Syncing || capEntry.Item.IsReadOnly) { return; }
                int idx = combo.SelectedIndex;
                if (idx < 0 || idx >= capEntry.EnumNames.Length) { return; }
                string optName = capEntry.EnumNames[idx];
                int optVal = capEntry.EnumValues[idx];
                float oldV = capEntry.Item.FloatX;
                string oldTxt = capEntry.Item.StringValue;
                capEntry.Item.IntValue = optVal;
                capEntry.Item.FloatX = (float)optVal;
                capEntry.Item.StringValue = optName;
                capEntry.Item.IsMixedValue = false;
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, oldV, (float)optVal, EditLifecyclePhase.Commit, self);
                outEv.IntValue = optVal;
                outEv.OldText = oldTxt;
                outEv.NewText = optName;
                self.RaisePropertyEdited(outEv);
                self.RaisePropertyCommitted(outEv);
            };
            entry.Combo = combo;
            entry.EditorRoot = combo;
        } else if (tk == "asset") {
            var assetGrid = new Grid();
            assetGrid.SetColumnDefinitions("Auto,*,Auto,Auto");
            assetGrid.ColumnSpacing = 3.0f;

            var pingBtn = new Button();
            var pingIc = new Path("M14,3 H21 V10 H19 V6.4 L10.4,15 L9,13.6 L17.6,5 H14 Z M5,5 H11 V7 H7 V17 H17 V13 H19 V19 H5 Z");
            pingIc.Width = 11.0f;
            pingIc.Height = 11.0f;
            pingIc.Stretch = Stretch.Uniform;
            pingIc.Fill = new SolidColorBrush("#FF3794FF");
            pingIc.SetResourceReference("Fill", "Theme.AccentHover");
            pingIc.HorizontalAlignment = HorizontalAlignment.Center;
            pingIc.VerticalAlignment = VerticalAlignment.Center;
            pingIc.IsHitTestVisible = false;
            pingBtn.Content = pingIc;
            pingBtn.Width = 20.0f;
            pingBtn.Height = 20.0f;
            pingBtn.VerticalAlignment = VerticalAlignment.Center;
            pingBtn.Padding = new Thickness(0.0f);
            pingBtn.MarkLocalProperty("Padding");
            pingBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            pingBtn.VerticalContentAlignment = VerticalAlignment.Center;
            pingBtn.CornerRadius = new CornerRadius(3.0f);
            pingBtn.SetToolTip("Click to Locate in Content Drawer · Double-Click to Open");
            pingBtn.Background = new SolidColorBrush("#FF2A2A2D");
            pingBtn.SetResourceReference("Background", "Theme.BgSurface");
            pingBtn.BorderBrush = new SolidColorBrush("#FF333337");
            pingBtn.SetResourceReference("BorderBrush", "Theme.Border");
            pingBtn.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs me) => {
                if (me != null && me.ClickCount >= 2) {
                    string pth = capEntry.Item != null && capEntry.Item.StringValue != null ? capEntry.Item.StringValue : "";
                    if (pth.Length > 0) {
                        self.RaiseAssetAction(new PropertyAssetActionEventArgs(
                            capEntry.Item.PropertyPath, "Open", capEntry.Item.AssetFilter, pth, self));
                    }
                    me.Handled = true;
                }
            };
            pingBtn.Click += (object s, RoutedEventArgs ev) => {
                string pth = capEntry.Item != null && capEntry.Item.StringValue != null ? capEntry.Item.StringValue : "";
                if (pth.Length > 0) {
                    self.RaiseAssetAction(new PropertyAssetActionEventArgs(
                        capEntry.Item.PropertyPath, "Ping", capEntry.Item.AssetFilter, pth, self));
                }
            };
            UIElement.SetGridColumn(pingBtn, 0);

            var tb = new TextBox();
            tb.MinWidth = 0.0f;
            tb.MinHeight = 0.0f;
            tb.Height = 24.0f;
            tb.FontSize = 12.0f;
            tb.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
            tb.MarkLocalProperty("Padding");
            tb.CornerRadius = new CornerRadius(4.0f);
            tb.MarkLocalProperty("CornerRadius");
            tb.BorderThickness = new Thickness(1.0f);
            tb.MarkLocalProperty("BorderThickness");
            tb.Background = new SolidColorBrush("#FF303034");
            tb.SetResourceReference("Background", "Theme.BgInput");
            tb.MarkLocalProperty("Background");
            tb.Foreground = new SolidColorBrush("#FFECECEC");
            tb.SetResourceReference("Foreground", "Theme.TextPrimary");
            tb.MarkLocalProperty("Foreground");
            tb.BorderBrush = new SolidColorBrush("#FF333337");
            tb.SetResourceReference("BorderBrush", "Theme.Border");
            tb.MarkLocalProperty("BorderBrush");
            UIElement.SetGridColumn(tb, 1);
            assetGrid.AddChild(tb);

            var pickBtn = new Button();
            var pickIc = new Path("M11,1.5 H13 V4 H11 Z M11,20 H13 V22.5 H11 Z M1.5,11 H4 V13 H1.5 Z M20,11 H22.5 V13 H20 Z M12,4 A8,8 0 1,0 12,20 A8,8 0 1,0 12,4 Z M12,6.2 A5.8,5.8 0 1,1 12,17.8 A5.8,5.8 0 1,1 12,6.2 Z M12,9 A3,3 0 1,0 12,15 A3,3 0 1,0 12,9 Z");
            pickIc.Width = 12.0f;
            pickIc.Height = 12.0f;
            pickIc.Stretch = Stretch.Uniform;
            pickIc.Fill = new SolidColorBrush("#FFC5C5C8");
            pickIc.SetResourceReference("Fill", "Theme.TextSecondary");
            pickIc.HorizontalAlignment = HorizontalAlignment.Center;
            pickIc.VerticalAlignment = VerticalAlignment.Center;
            pickIc.IsHitTestVisible = false;
            pickBtn.Content = pickIc;
            pickBtn.Width = 20.0f;
            pickBtn.Height = 20.0f;
            pickBtn.VerticalAlignment = VerticalAlignment.Center;
            pickBtn.Padding = new Thickness(0.0f);
            pickBtn.MarkLocalProperty("Padding");
            pickBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            pickBtn.VerticalContentAlignment = VerticalAlignment.Center;
            pickBtn.CornerRadius = new CornerRadius(3.0f);
            pickBtn.SetToolTip("Pick Asset");
            pickBtn.SetResourceReference("ToolTip", "TipInspectorPickAsset");
            pickBtn.Background = new SolidColorBrush("#FF2A2A2D");
            pickBtn.SetResourceReference("Background", "Theme.BgSurface");
            pickBtn.BorderBrush = new SolidColorBrush("#FF333337");
            pickBtn.SetResourceReference("BorderBrush", "Theme.Border");
            UIElement.SetGridColumn(pickBtn, 2);
            assetGrid.AddChild(pickBtn);

            var clrBtn = new Button();
            var clrIc = new Path("M5,7 L7,5 L12,10 L17,5 L19,7 L14,12 L19,17 L17,19 L12,14 L7,19 L5,17 L10,12 Z");
            clrIc.Width = 12.0f;
            clrIc.Height = 12.0f;
            clrIc.Stretch = Stretch.Uniform;
            clrIc.Fill = new SolidColorBrush("#FF85858A");
            clrIc.SetResourceReference("Fill", "Theme.TextSecondary");
            clrIc.HorizontalAlignment = HorizontalAlignment.Center;
            clrIc.VerticalAlignment = VerticalAlignment.Center;
            clrIc.IsHitTestVisible = false;
            clrBtn.Content = clrIc;
            clrBtn.Width = 20.0f;
            clrBtn.Height = 20.0f;
            clrBtn.VerticalAlignment = VerticalAlignment.Center;
            clrBtn.Padding = new Thickness(0.0f);
            clrBtn.MarkLocalProperty("Padding");
            clrBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            clrBtn.VerticalContentAlignment = VerticalAlignment.Center;
            clrBtn.CornerRadius = new CornerRadius(3.0f);
            clrBtn.SetToolTip("Clear Asset");
            clrBtn.SetResourceReference("ToolTip", "TipInspectorClearAsset");
            clrBtn.Background = new SolidColorBrush("#FF2A2A2D");
            clrBtn.SetResourceReference("Background", "Theme.BgSurface");
            clrBtn.BorderBrush = new SolidColorBrush("#FF333337");
            clrBtn.SetResourceReference("BorderBrush", "Theme.Border");
            UIElement.SetGridColumn(clrBtn, 3);
            assetGrid.AddChild(clrBtn);
            assetGrid.AddChild(pingBtn);

            tb.GotFocus += (object s, RoutedEventArgs ge) => {
                if (capEntry.Syncing || capEntry.Item == null || capEntry.Item.IsReadOnly || capEntry.Item.IsMixedValue) { return; }
                string full = capEntry.Item.StringValue == null ? "" : capEntry.Item.StringValue;
                if (tb.Text != full) {
                    capEntry.Syncing = true;
                    tb.Text = full;
                    capEntry.Syncing = false;
                }
            };
            tb.KeyDown += (object s, KeyEventArgs ke) => {
                if (ke.Key == KeyCode.Enter && !capEntry.Syncing && !capEntry.Item.IsReadOnly) {
                    string oldTxt = capEntry.Item.StringValue;
                    string rawVal = tb.Text == null ? "" : tb.Text;
                    capEntry.Item.StringValue = rawVal;
                    capEntry.Item.IsMixedValue = false;
                    tb.SetToolTip(rawVal.Length > 0 ? rawVal : "None");
                    var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, 0.0f, EditLifecyclePhase.Commit, self);
                    outEv.OldText = oldTxt;
                    outEv.NewText = capEntry.Item.StringValue;
                    self.RaisePropertyEdited(outEv);
                    self.RaisePropertyCommitted(outEv);
                    ke.Handled = true;
                }
            };
            tb.LostFocus += (object s, RoutedEventArgs re) => {
                if (capEntry.Syncing || capEntry.Item == null || capEntry.Item.IsReadOnly) { return; }
                string nxt = tb.Text == null ? "" : tb.Text;
                string curFull = capEntry.Item.StringValue == null ? "" : capEntry.Item.StringValue;
                string curShort = PropertyGrid.ExtractAssetFileName(curFull);
                if (nxt != curFull && nxt != curShort && !(capEntry.Item.IsMixedValue && nxt.Length == 0)) {
                    string oldTxt = curFull;
                    capEntry.Item.StringValue = nxt;
                    capEntry.Item.IsMixedValue = false;
                    curFull = nxt;
                    curShort = PropertyGrid.ExtractAssetFileName(nxt);
                    var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, 0.0f, EditLifecyclePhase.Commit, self);
                    outEv.OldText = oldTxt;
                    outEv.NewText = nxt;
                    self.RaisePropertyEdited(outEv);
                    self.RaisePropertyCommitted(outEv);
                }
                if (!capEntry.Item.IsMixedValue) {
                    capEntry.Syncing = true;
                    tb.Text = curShort;
                    tb.SetToolTip(curFull.Length > 0 ? curFull : "None");
                    capEntry.Syncing = false;
                }
            };
            pickBtn.Click += (object s, RoutedEventArgs ev) => {
                if (capEntry.Item.IsReadOnly) { return; }
                self.RaiseAssetAction(new PropertyAssetActionEventArgs(
                    capEntry.Item.PropertyPath, "Pick", capEntry.Item.AssetFilter, capEntry.Item.StringValue, self));
            };
            clrBtn.Click += (object s, RoutedEventArgs ev) => {
                if (capEntry.Item.IsReadOnly) { return; }
                string oldTxt = capEntry.Item.StringValue;
                capEntry.Syncing = true;
                tb.Text = "";
                tb.SetToolTip("None");
                capEntry.Syncing = false;
                capEntry.Item.StringValue = "";
                capEntry.Item.IsMixedValue = false;
                self.RaiseAssetAction(new PropertyAssetActionEventArgs(
                    capEntry.Item.PropertyPath, "Clear", capEntry.Item.AssetFilter, "", self));
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, 0.0f, EditLifecyclePhase.Commit, self);
                outEv.OldText = oldTxt;
                outEv.NewText = "";
                self.RaisePropertyEdited(outEv);
                self.RaisePropertyCommitted(outEv);
            };

            entry.AssetText = tb;
            TextBoxUndoHelper.Attach(tb);
            entry.EditorRoot = assetGrid;
        } else if (tk == "entity_ref") {
            var entGrid = new Grid();
            entGrid.SetColumnDefinitions("*,Auto,Auto,Auto");
            entGrid.ColumnSpacing = 3.0f;

            var badgeBtn = new Button();
            badgeBtn.Height = 24.0f;
            badgeBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
            badgeBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            badgeBtn.VerticalContentAlignment = VerticalAlignment.Center;
            badgeBtn.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
            badgeBtn.CornerRadius = new CornerRadius(4.0f);
            badgeBtn.BorderThickness = new Thickness(1.0f);
            badgeBtn.Background = new SolidColorBrush("#FF303034");
            badgeBtn.SetResourceReference("Background", "Theme.BgInput");
            badgeBtn.BorderBrush = new SolidColorBrush("#FF333337");
            badgeBtn.SetResourceReference("BorderBrush", "Theme.Border");
            badgeBtn.SetToolTip("Drag an Entity from Outliner here, or click to Ping in Outliner");

            var badgeRow = new StackPanel();
            badgeRow.Orientation = Orientation.Horizontal;
            badgeRow.Spacing = 5.0f;
            badgeRow.VerticalAlignment = VerticalAlignment.Center;

            var entIc = new Path("M12,2 L21,7 V17 L12,22 L3,17 V7 Z M12,4.3 L5.2,8.1 L12,11.9 L18.8,8.1 Z");
            entIc.Width = 11.5f;
            entIc.Height = 11.5f;
            entIc.Stretch = Stretch.Uniform;
            entIc.Fill = new SolidColorBrush("#FF3FB950");
            entIc.SetResourceReference("Fill", "Theme.Success");
            entIc.VerticalAlignment = VerticalAlignment.Center;
            entIc.IsHitTestVisible = false;

            var entTxt = new TextBlock("None (Entity)");
            entTxt.FontSize = 11.5f;
            entTxt.TextTrimming = TextTrimming.CharacterEllipsis;
            entTxt.VerticalAlignment = VerticalAlignment.Center;
            entTxt.Foreground = new SolidColorBrush("#FF85858A");
            entTxt.SetResourceReference("Foreground", "Theme.TextMuted");

            badgeRow.AddChild(entIc);
            badgeRow.AddChild(entTxt);
            badgeBtn.Content = badgeRow;
            badgeBtn.Click += (object s, RoutedEventArgs ev) => {
                if (capEntry.Item == null) { return; }
                int eid = capEntry.Item.IntValue;
                if (eid > 0) {
                    self.RaiseAssetAction(new PropertyAssetActionEventArgs(
                        capEntry.Item.PropertyPath, "PingEntity", capEntry.Item.AssetFilter, EditorMath.IntToStr(eid), self));
                } else if (!capEntry.Item.IsReadOnly) {
                    self.RaiseAssetAction(new PropertyAssetActionEventArgs(
                        capEntry.Item.PropertyPath, "PickEntity", capEntry.Item.AssetFilter, "", self));
                }
            };
            UIElement.SetGridColumn(badgeBtn, 0);
            entGrid.AddChild(badgeBtn);

            var pickEntBtn = new Button();
            var pickEntIc = new Path("M11,1.5 H13 V4 H11 Z M11,20 H13 V22.5 H11 Z M1.5,11 H4 V13 H1.5 Z M20,11 H22.5 V13 H20 Z M12,4 A8,8 0 1,0 12,20 A8,8 0 1,0 12,4 Z M12,9 A3,3 0 1,0 12,15 A3,3 0 1,0 12,9 Z");
            pickEntIc.Width = 11.5f;
            pickEntIc.Height = 11.5f;
            pickEntIc.Stretch = Stretch.Uniform;
            pickEntIc.Fill = new SolidColorBrush("#FFC5C5C8");
            pickEntIc.SetResourceReference("Fill", "Theme.TextSecondary");
            pickEntIc.HorizontalAlignment = HorizontalAlignment.Center;
            pickEntIc.VerticalAlignment = VerticalAlignment.Center;
            pickEntIc.IsHitTestVisible = false;
            pickEntBtn.Content = pickEntIc;
            pickEntBtn.Width = 20.0f;
            pickEntBtn.Height = 20.0f;
            pickEntBtn.VerticalAlignment = VerticalAlignment.Center;
            pickEntBtn.Padding = new Thickness(0.0f);
            pickEntBtn.MarkLocalProperty("Padding");
            pickEntBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            pickEntBtn.VerticalContentAlignment = VerticalAlignment.Center;
            pickEntBtn.CornerRadius = new CornerRadius(3.0f);
            pickEntBtn.SetToolTip("Select Entity from Scene List");
            pickEntBtn.SetResourceReference("ToolTip", "TipInspectorPickEntity");
            pickEntBtn.Background = new SolidColorBrush("#FF2A2A2D");
            pickEntBtn.SetResourceReference("Background", "Theme.BgSurface");
            pickEntBtn.BorderBrush = new SolidColorBrush("#FF333337");
            pickEntBtn.SetResourceReference("BorderBrush", "Theme.Border");
            pickEntBtn.Click += (object s, RoutedEventArgs ev) => {
                if (capEntry.Item == null || capEntry.Item.IsReadOnly) { return; }
                self.RaiseAssetAction(new PropertyAssetActionEventArgs(
                    capEntry.Item.PropertyPath, "PickEntity", capEntry.Item.AssetFilter, EditorMath.IntToStr(capEntry.Item.IntValue), self));
            };
            UIElement.SetGridColumn(pickEntBtn, 1);
            entGrid.AddChild(pickEntBtn);

            var eyeEntBtn = new Button();
            var eyeEntIc = new Path("M20.7,5.6 L18.4,3.3 C17.6,2.5 16.4,2.5 15.6,3.3 L12.5,6.4 L11.1,5 L9.7,6.4 L11.1,7.8 L4,14.9 V20 H9.1 L16.2,12.9 L17.6,14.3 L19,12.9 L17.6,11.5 L20.7,8.4 C21.5,7.6 21.5,6.4 20.7,5.6 Z M8.3,18 H6 V15.7 L12.5,9.2 L14.8,11.5 Z");
            eyeEntIc.Width = 11.5f;
            eyeEntIc.Height = 11.5f;
            eyeEntIc.Stretch = Stretch.Uniform;
            eyeEntIc.Fill = new SolidColorBrush("#FF3794FF");
            eyeEntIc.SetResourceReference("Fill", "Theme.AccentHover");
            eyeEntIc.HorizontalAlignment = HorizontalAlignment.Center;
            eyeEntIc.VerticalAlignment = VerticalAlignment.Center;
            eyeEntIc.IsHitTestVisible = false;
            eyeEntBtn.Content = eyeEntIc;
            eyeEntBtn.Width = 20.0f;
            eyeEntBtn.Height = 20.0f;
            eyeEntBtn.VerticalAlignment = VerticalAlignment.Center;
            eyeEntBtn.Padding = new Thickness(0.0f);
            eyeEntBtn.MarkLocalProperty("Padding");
            eyeEntBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            eyeEntBtn.VerticalContentAlignment = VerticalAlignment.Center;
            eyeEntBtn.CornerRadius = new CornerRadius(3.0f);
            eyeEntBtn.SetToolTip("Pick Entity in Viewport or Outliner (Eyedropper)");
            eyeEntBtn.SetResourceReference("ToolTip", "TipInspectorEyedropper");
            eyeEntBtn.Background = new SolidColorBrush("#FF2A2A2D");
            eyeEntBtn.SetResourceReference("Background", "Theme.BgSurface");
            eyeEntBtn.BorderBrush = new SolidColorBrush("#FF333337");
            eyeEntBtn.SetResourceReference("BorderBrush", "Theme.Border");
            eyeEntBtn.Click += (object s, RoutedEventArgs ev) => {
                if (capEntry.Item == null || capEntry.Item.IsReadOnly) { return; }
                self.RaiseAssetAction(new PropertyAssetActionEventArgs(
                    capEntry.Item.PropertyPath, "EyedropperEntity", capEntry.Item.AssetFilter, "", self));
            };
            UIElement.SetGridColumn(eyeEntBtn, 2);
            entGrid.AddChild(eyeEntBtn);

            var clrEntBtn = new Button();
            var clrEntIc = new Path("M5,7 L7,5 L12,10 L17,5 L19,7 L14,12 L19,17 L17,19 L12,14 L7,19 L5,17 L10,12 Z");
            clrEntIc.Width = 9.5f;
            clrEntIc.Height = 9.5f;
            clrEntIc.Stretch = Stretch.Uniform;
            clrEntIc.Fill = new SolidColorBrush("#FF85858A");
            clrEntIc.SetResourceReference("Fill", "Theme.TextMuted");
            clrEntIc.HorizontalAlignment = HorizontalAlignment.Center;
            clrEntIc.VerticalAlignment = VerticalAlignment.Center;
            clrEntIc.IsHitTestVisible = false;
            clrEntBtn.Content = clrEntIc;
            clrEntBtn.Width = 20.0f;
            clrEntBtn.Height = 20.0f;
            clrEntBtn.VerticalAlignment = VerticalAlignment.Center;
            clrEntBtn.Padding = new Thickness(0.0f);
            clrEntBtn.MarkLocalProperty("Padding");
            clrEntBtn.HorizontalContentAlignment = HorizontalAlignment.Center;
            clrEntBtn.VerticalContentAlignment = VerticalAlignment.Center;
            clrEntBtn.CornerRadius = new CornerRadius(3.0f);
            clrEntBtn.SetToolTip("Clear Entity Reference");
            clrEntBtn.SetResourceReference("ToolTip", "TipInspectorClearEntity");
            clrEntBtn.Background = new SolidColorBrush("#FF2A2A2D");
            clrEntBtn.SetResourceReference("Background", "Theme.BgSurface");
            clrEntBtn.BorderBrush = new SolidColorBrush("#FF333337");
            clrEntBtn.SetResourceReference("BorderBrush", "Theme.Border");
            clrEntBtn.Click += (object s, RoutedEventArgs ev) => {
                if (capEntry.Item == null || capEntry.Item.IsReadOnly) { return; }
                int prevId = capEntry.Item.IntValue;
                capEntry.Item.IntValue = 0;
                capEntry.Item.FloatX = 0.0f;
                capEntry.Item.StringValue = "";
                capEntry.Item.IsMixedValue = false;
                self.UpdateRowFromItem(capEntry, capEntry.Item);
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, (float)prevId, 0.0f, EditLifecyclePhase.Commit, self);
                outEv.IntValue = 0;
                outEv.NewText = "0";
                self.RaisePropertyEdited(outEv);
                self.RaisePropertyCommitted(outEv);
            };
            UIElement.SetGridColumn(clrEntBtn, 3);
            entGrid.AddChild(clrEntBtn);

            entry.EntityRefBtn = badgeBtn;
            entry.EntityRefText = entTxt;
            entry.EditorRoot = entGrid;
        } else if (tk == "layermask") {
            var wrap = new WrapPanel();
            wrap.Orientation = Orientation.Horizontal;
            entry.LayerWrap = wrap;
            entry.EditorRoot = wrap;
        } else if (tk == "custom_host") {
            var hostBorder = new Border();
            hostBorder.MinHeight = 26.0f;
            hostBorder.Background = new SolidColorBrush("#FF161618");
            hostBorder.SetResourceReference("Background", "Theme.BgCanvas");
            hostBorder.BorderBrush = new SolidColorBrush("#FF2B2B2F");
            hostBorder.SetResourceReference("BorderBrush", "Theme.BorderSubtle");
            hostBorder.BorderThickness = new Thickness(1.0f);
            hostBorder.CornerRadius = new CornerRadius(3.0f);
            hostBorder.Padding = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
            entry.CustomHostBox = hostBorder;
            entry.EditorRoot = hostBorder;
        } else if (tk == "bool") {
            var cb = new CheckBox();
            cb.Click += (object s, RoutedEventArgs ev) => {
                if (capEntry.Syncing || capEntry.Item.IsReadOnly) { return; }
                capEntry.Item.BoolValue = cb.IsChecked;
                capEntry.Item.IsMixedValue = false;
                var outEv = new ValueEditLifecycleEventArgs(
                    capEntry.Item.PropertyPath,
                    capEntry.Item.BoolValue ? 0.0f : 1.0f,
                    capEntry.Item.BoolValue ? 1.0f : 0.0f,
                    EditLifecyclePhase.Commit,
                    self);
                self.RaisePropertyEdited(outEv);
                self.RaisePropertyCommitted(outEv);
            };
            entry.Check = cb;
            entry.EditorRoot = cb;
        } else {
            var tb = new TextBox();
            tb.MinWidth = 0.0f;
            tb.MinHeight = 0.0f;
            tb.Height = 24.0f;
            tb.FontSize = 12.0f;
            tb.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
            tb.MarkLocalProperty("Padding");
            tb.CornerRadius = new CornerRadius(4.0f);
            tb.MarkLocalProperty("CornerRadius");
            tb.BorderThickness = new Thickness(1.0f);
            tb.MarkLocalProperty("BorderThickness");
            tb.Background = new SolidColorBrush("#FF303034");
            tb.SetResourceReference("Background", "Theme.BgInput");
            tb.MarkLocalProperty("Background");
            tb.Foreground = new SolidColorBrush("#FFECECEC");
            tb.SetResourceReference("Foreground", "Theme.TextPrimary");
            tb.MarkLocalProperty("Foreground");
            tb.BorderBrush = new SolidColorBrush("#FF333337");
            tb.SetResourceReference("BorderBrush", "Theme.Border");
            tb.MarkLocalProperty("BorderBrush");
            tb.TextChanged += (object s, TextChangedEventArgs ev) => {
                if (capEntry.Syncing) { return; }
                string oldTxt = capEntry.Item.StringValue;
                capEntry.Item.StringValue = tb.Text;
                capEntry.Item.IsMixedValue = false;
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, 0.0f, EditLifecyclePhase.Commit, self);
                outEv.OldText = oldTxt;
                outEv.NewText = capEntry.Item.StringValue;
                self.RaisePropertyEdited(outEv);
                self.RaisePropertyCommitted(outEv);
            };
            entry.TextEd = tb;
            TextBoxUndoHelper.Attach(tb);
            entry.EditorRoot = tb;
        }

        if (entry.EditorRoot != null) {
            UIElement.SetGridColumn(entry.EditorRoot, fullSpanCustom ? 0 : 2);
            entry.RowGrid.AddChild(entry.EditorRoot);
        }

        entry.RevertButton = new Button();
        var revIc = new Path("M12,5 A7,7 0 1,1 5.5,14.5 H7.7 A5,5 0 1,0 12,7 V10 L7.5,6.5 L12,3 Z");
        revIc.Width = 12.0f;
        revIc.Height = 12.0f;
        revIc.Stretch = Stretch.Uniform;
        revIc.Fill = new SolidColorBrush("#FF3794FF");
        revIc.SetResourceReference("Fill", "Theme.AccentHover");
        revIc.HorizontalAlignment = HorizontalAlignment.Center;
        revIc.VerticalAlignment = VerticalAlignment.Center;
        revIc.IsHitTestVisible = false;
        entry.RevertButton.Content = revIc;
        entry.RevertButton.Width = 22.0f;
        entry.RevertButton.Height = 22.0f;
        entry.RevertButton.VerticalAlignment = VerticalAlignment.Center;
        entry.RevertButton.Padding = new Thickness(0.0f);
        entry.RevertButton.MarkLocalProperty("Padding");
        entry.RevertButton.HorizontalContentAlignment = HorizontalAlignment.Center;
        entry.RevertButton.VerticalContentAlignment = VerticalAlignment.Center;
        entry.RevertButton.CornerRadius = new CornerRadius(3.0f);
        entry.RevertButton.SetToolTip("Revert Prefab Override");
        entry.RevertButton.SetResourceReference("ToolTip", "TipInspectorRevertOverride");
        entry.RevertButton.Background = new SolidColorBrush("#FF2A2A2D");
        entry.RevertButton.SetResourceReference("Background", "Theme.BgSurface");
        entry.RevertButton.BorderBrush = new SolidColorBrush("#FF333337");
        entry.RevertButton.SetResourceReference("BorderBrush", "Theme.Border");
        entry.RevertButton.Click += (object s, RoutedEventArgs ev) => {
            self.RaisePropertyRevert(new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, 0.0f, 0.0f, EditLifecyclePhase.Cancel, self));
        };
        if (!fullSpanCustom) {
            UIElement.SetGridColumn(entry.RevertButton, 3);
            entry.RowGrid.AddChild(entry.RevertButton);
        }

        return entry;
    }

    private void RebuildLayerMaskChildren(PropertyGridRowEntry entry, InspectorPropertyItem item) {
        if (entry.LayerWrap == null) { return; }
        int count = 8;
        if (item.EnumOptions != null && item.EnumOptions.Length > 0) {
            count = EditorMath.Clampi(item.EnumOptions.Length, 1, 16);
        }
        string sig = EditorMath.IntToStr(count) + ":";
        for (int i = 0; i < count; i += 1) {
            string lbl = (item.EnumOptions != null && i < item.EnumOptions.Length && item.EnumOptions[i] != null && item.EnumOptions[i].Length > 0)
                ? item.EnumOptions[i]
                : EditorMath.IntToStr(i);
            sig = sig + lbl + "\n";
        }
        if (entry.CachedLayerSig == sig && entry.LayerButtons.Length == count) { return; }
        entry.CachedLayerSig = sig;
        entry.LayerWrap.ClearChildren();
        entry.LayerButtons = new Button[count];

        PropertyGrid self = this;
        PropertyGridRowEntry capEntry = entry;
        for (int i = 0; i < count; i += 1) {
            int bitIdx = i;
            string lbl = (item.EnumOptions != null && i < item.EnumOptions.Length && item.EnumOptions[i] != null && item.EnumOptions[i].Length > 0)
                ? item.EnumOptions[i]
                : EditorMath.IntToStr(i);
            var b = new Button();
            var bt = new TextBlock();
            bt.Text = lbl;
            bt.FontSize = 10.0f;
            bt.Foreground = new SolidColorBrush("#FFECECEC");
            bt.SetResourceReference("Foreground", "Theme.TextPrimary");
            b.Content = bt;
            b.MinWidth = 22.0f;
            b.Height = 20.0f;
            b.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
            b.Margin = new Thickness(0.0f, 0.0f, 2.0f, 2.0f);
            b.Click += (object s, RoutedEventArgs ev) => {
                if (capEntry.Syncing || capEntry.Item.IsReadOnly) { return; }
                int curMask = capEntry.Item.IntValue != 0 ? capEntry.Item.IntValue : EditorMath.RoundToInt(capEntry.Item.FloatX);
                int nextMask = PropertyGrid.ToggleMaskBit(curMask, bitIdx);
                capEntry.Item.IntValue = nextMask;
                capEntry.Item.FloatX = (float)nextMask;
                capEntry.Item.IsMixedValue = false;
                self.RefreshLayerMaskButtons(capEntry, nextMask, false);
                var outEv = new ValueEditLifecycleEventArgs(capEntry.Item.PropertyPath, (float)curMask, (float)nextMask, EditLifecyclePhase.Commit, self);
                outEv.IntValue = nextMask;
                outEv.NewText = EditorMath.IntToStr(nextMask);
                self.RaisePropertyEdited(outEv);
                self.RaisePropertyCommitted(outEv);
            };
            entry.LayerButtons[i] = b;
            entry.LayerWrap.AddChild(b);
        }
        entry.LayerSummary = new TextBlock();
        entry.LayerSummary.FontSize = 11.0f;
        entry.LayerSummary.Foreground = new SolidColorBrush("#FF85858A");
        entry.LayerSummary.SetResourceReference("Foreground", "Theme.TextMuted");
        entry.LayerSummary.VerticalAlignment = VerticalAlignment.Center;
        entry.LayerSummary.Margin = new Thickness(4.0f, 0.0f, 0.0f, 0.0f);
        entry.LayerWrap.AddChild(entry.LayerSummary);
    }

    internal void UpdateRowFromItem(PropertyGridRowEntry entry, InspectorPropertyItem next) {
        if (entry == null || next == null) { return; }
        _rowUpdateCount += 1;
        entry.Item = next;

        if (entry.HeaderBorder != null && entry.HeaderLabel != null) {
            if (next.HeaderText != null && next.HeaderText.Length > 0) {
                entry.HeaderLabel.Text = next.HeaderText;
                entry.HeaderBorder.Visibility = Visibility.Visible;
            } else {
                entry.HeaderBorder.Visibility = Visibility.Collapsed;
            }
        }

        if (entry.RowRoot != null) {
            entry.RowRoot.BorderBrush = new SolidColorBrush(next.IsOverridden ? "#FF4FC1FF" : "#00000000");
            entry.RowRoot.SetResourceReference("BorderBrush", next.IsOverridden ? "Theme.PrefabAccent" : "Theme.Transparent");
        }
        if (entry.NameLabel != null) {
            if (entry.IsFullSpanCustomHost) {
                entry.NameLabel.Visibility = Visibility.Collapsed;
            } else {
                entry.NameLabel.Visibility = Visibility.Visible;
                string dispLabel = next.DisplayName == null ? "" : next.DisplayName;
                entry.NameLabel.Text = next.IsMixedValue ? (dispLabel + " (—)") : dispLabel;
                entry.NameLabel.FontWeight = next.IsOverridden ? "SemiBold" : "Normal";
                entry.NameLabel.Foreground = new SolidColorBrush(next.IsOverridden ? "#FFECECEC" : "#FFC5C5C8");
                entry.NameLabel.SetResourceReference("Foreground", next.IsOverridden ? "Theme.TextPrimary" : "Theme.TextSecondary");
                string fullTip = (next.PropertyPath != null && next.PropertyPath.Length > 0 && next.PropertyPath != dispLabel)
                    ? (dispLabel + " (" + next.PropertyPath + ")")
                    : dispLabel;
                entry.NameLabel.SetToolTip(fullTip);
            }
        }
        if (entry.RevertButton != null) {
            entry.RevertButton.Visibility = (!entry.IsFullSpanCustomHost && next.IsOverridden) ? Visibility.Visible : Visibility.Collapsed;
        }

        // Remember skipped editor values so a later unchanged snapshot can apply
        // them once focus leaves, without overwriting an active inline edit.
        entry.PendingFocusedSync = entry.HasActiveFocus();
        if (entry.PendingFocusedSync) { return; }

        entry.Syncing = true;
        string tk = entry.TypeKind;
        if (tk == "float" || tk == "int") {
            NumericScrubber sc = entry.Scrubber;
            if (sc != null) {
                sc.Minimum = next.MinValue;
                sc.Maximum = next.MaxValue;
                sc.Step = tk == "int" ? 1.0f : next.Step;
                sc.IsReadOnly = next.IsReadOnly;
                sc.PropertyPath = next.PropertyPath;
                float val = (tk == "int" && next.IntValue != 0 && next.FloatX == 0.0f) ? (float)next.IntValue : next.FloatX;
                sc.Value = val;
                sc.IsMixed = next.IsMixedValue;
            }
        } else if (tk == "float_range" || tk == "int_range") {
            float mn = next.MinValue;
            float mx = next.MaxValue;
            if (mn <= -999999.0f && mx >= 999999.0f) {
                mn = 0.0f;
                mx = tk == "int_range" ? 100.0f : 1.0f;
            }
            float val = (tk == "int_range" && next.IntValue != 0 && next.FloatX == 0.0f) ? (float)next.IntValue : next.FloatX;
            if (entry.RangeSlider != null) {
                entry.RangeSlider.Minimum = mn;
                entry.RangeSlider.Maximum = mx;
                entry.RangeSlider.SmallChange = tk == "int_range" ? 1.0f : next.Step;
                entry.RangeSlider.TickFrequency = tk == "int_range" ? 1.0f : next.Step;
                entry.RangeSlider.IsEnabled = !next.IsReadOnly;
                entry.RangeSlider.Value = Math.Clampf(val, mn, mx);
            }
            if (entry.RangeScrubber != null) {
                entry.RangeScrubber.Minimum = mn;
                entry.RangeScrubber.Maximum = mx;
                entry.RangeScrubber.Step = tk == "int_range" ? 1.0f : next.Step;
                entry.RangeScrubber.IsReadOnly = next.IsReadOnly;
                entry.RangeScrubber.PropertyPath = next.PropertyPath;
                entry.RangeScrubber.Value = val;
                entry.RangeScrubber.IsMixed = next.IsMixedValue;
            }
        } else if (tk == "vec2") {
            if (entry.Vec2 != null) {
                entry.Vec2.Step = next.Step;
                entry.Vec2.IsReadOnly = next.IsReadOnly;
                entry.Vec2.X = next.FloatX;
                entry.Vec2.Y = next.FloatY;
                entry.Vec2.IsMixed = next.IsMixedValue;
            }
        } else if (tk == "vec3") {
            if (entry.Vec3 != null) {
                entry.Vec3.Step = next.Step;
                entry.Vec3.IsReadOnly = next.IsReadOnly;
                entry.Vec3.X = next.FloatX;
                entry.Vec3.Y = next.FloatY;
                entry.Vec3.Z = next.FloatZ;
                entry.Vec3.IsMixed = next.IsMixedValue;
            }
        } else if (tk == "color") {
            SyncColorPickerFromItem(entry.ColorEd, next);
        } else if (tk == "enum") {
            ComboBox cb = entry.Combo;
            if (cb != null) {
                string nextSig = "";
                if (next.EnumOptions != null) {
                    for (int i = 0; i < next.EnumOptions.Length; i += 1) {
                        nextSig = nextSig + (next.EnumOptions[i] == null ? "" : next.EnumOptions[i]) + "\n";
                    }
                }
                if (entry.CachedEnumSig != nextSig) {
                    ParseEnumOptionsIntoEntry(entry, next.EnumOptions);
                    cb.ClearItems();
                    for (int i = 0; i < entry.EnumNames.Length; i += 1) {
                        cb.AddItem(entry.EnumNames[i]);
                    }
                }
                cb.IsEnabled = !next.IsReadOnly;
                if (next.IsMixedValue) {
                    cb.Placeholder = "—";
                    cb.SelectedIndex = -1;
                } else {
                    cb.Placeholder = "";
                    int targetVal = next.IntValue != 0 ? next.IntValue : EditorMath.RoundToInt(next.FloatX);
                    int matchIdx = -1;
                    for (int i = 0; i < entry.EnumValues.Length; i += 1) {
                        if (next.StringValue != null && next.StringValue.Length > 0 && entry.EnumNames[i] == next.StringValue) {
                            matchIdx = i;
                            break;
                        }
                        if (entry.EnumValues[i] == targetVal) {
                            matchIdx = i;
                            break;
                        }
                    }
                    cb.SelectedIndex = matchIdx;
                }
            }
        } else if (tk == "asset") {
            if (entry.AssetText != null) {
                entry.AssetText.IsReadOnly = next.IsReadOnly;
                entry.AssetText.PlaceholderText = next.IsMixedValue
                    ? "—"
                    : (next.AssetFilter != null && next.AssetFilter.Length > 0 ? ("Asset (" + next.AssetFilter + ")") : "None (Asset)");
                string fullPath = next.IsMixedValue ? "" : (next.StringValue == null ? "" : next.StringValue);
                string shortName = PropertyGrid.ExtractAssetFileName(fullPath);
                if (entry.AssetText.Text != shortName) {
                    entry.AssetText.Text = shortName;
                }
                entry.AssetText.SetToolTip(next.IsMixedValue ? "Mixed Values" : (fullPath.Length > 0 ? fullPath : "None"));
            }
        } else if (tk == "entity_ref") {
            if (entry.EntityRefText != null) {
                if (next.IsMixedValue) {
                    entry.EntityRefText.Text = "— (Mixed)";
                    entry.EntityRefText.SetResourceReference("Foreground", "Theme.TextMuted");
                } else if (next.IntValue > 0) {
                    string enm = (next.StringValue != null && next.StringValue.Length > 0) ? next.StringValue : "Entity";
                    entry.EntityRefText.Text = enm + " (#" + EditorMath.IntToStr(next.IntValue) + ")";
                    entry.EntityRefText.SetResourceReference("Foreground", "Theme.TextPrimary");
                } else {
                    entry.EntityRefText.Text = "None (Entity)";
                    entry.EntityRefText.SetResourceReference("Foreground", "Theme.TextMuted");
                }
            }
            if (entry.EntityRefBtn != null) {
                entry.EntityRefBtn.SetToolTip(next.IntValue > 0
                    ? ("Referenced Entity #" + EditorMath.IntToStr(next.IntValue) + " — Click to Ping, or Drag from Outliner")
                    : "None — Drag an Entity from Outliner or click Pick / Eyedropper");
            }
        } else if (tk == "layermask") {
            RebuildLayerMaskChildren(entry, next);
            int maskVal = next.IntValue != 0 ? next.IntValue : EditorMath.RoundToInt(next.FloatX);
            RefreshLayerMaskButtons(entry, maskVal, next.IsMixedValue);
        } else if (tk == "custom_host") {
            if (entry.CustomHostBox != null) {
                string cid = next.CustomHostId == null ? "" : next.CustomHostId;
                entry.CustomHostBox.Name = "PART_CustomHost_" + cid;
                if (cid.Length > 0) {
                    _customHostsById[cid] = entry.CustomHostBox;
                    if (_customHostContentById.ContainsKey(cid)) {
                        UIElement customEl = _customHostContentById[cid];
                        if (entry.CustomHostBox.Child != customEl) {
                            entry.CustomHostBox.Child = customEl;
                        }
                    } else if (entry.CustomHostBox.Child == null) {
                        var ph = new TextBlock();
                        ph.Text = cid;
                        ph.FontSize = 11.0f;
                        ph.Foreground = new SolidColorBrush("#FF85858A");
                        ph.SetResourceReference("Foreground", "Theme.TextMuted");
                        entry.CustomHostBox.Child = ph;
                    }
                }
            }
        } else if (tk == "bool") {
            if (entry.Check != null) {
                entry.Check.IsEnabled = !next.IsReadOnly;
                entry.Check.IsIndeterminate = next.IsMixedValue;
                if (!next.IsMixedValue) {
                    entry.Check.IsChecked = next.BoolValue;
                }
            }
        } else {
            if (entry.TextEd != null) {
                entry.TextEd.IsReadOnly = next.IsReadOnly;
                entry.TextEd.PlaceholderText = next.IsMixedValue ? "—" : "";
                string txt = next.IsMixedValue ? "" : (next.StringValue == null ? "" : next.StringValue);
                if (entry.TextEd.Text != txt) {
                    entry.TextEd.Text = txt;
                }
            }
        }
        entry.Syncing = false;
    }

    private static bool SameElement(UIElement a, UIElement b) {
        if (a == null && b == null) { return true; }
        if (a == null || b == null) { return false; }
        return a.__nativeHandle == b.__nativeHandle;
    }

    private static bool ArrayContainsElement(UIElement[] arr, UIElement target) {
        for (int i = 0; i < arr.Length; i += 1) {
            if (SameElement(arr[i], target)) { return true; }
        }
        return false;
    }

    private static int FindChildIndexInPanel(StackPanel panel, UIElement target) {
        UIElement[] ch = panel.Children();
        for (int i = 0; i < ch.Length; i += 1) {
            if (SameElement(ch[i], target)) { return i; }
        }
        return -1;
    }

    private static void ReconcilePanelChildren(StackPanel panel, UIElement[] desired) {
        if (panel == null) { return; }
        // 1. Remove obsolete children not in desired (reverse order to avoid index-shift skipping)
        UIElement[] existing = panel.Children();
        for (int i = existing.Length - 1; i >= 0; i -= 1) {
            if (!ArrayContainsElement(desired, existing[i])) {
                panel.RemoveChild(existing[i]);
            }
        }
        // 2. Reconcile order without detaching focused elements
        for (int idx = 0; idx < desired.Length; idx += 1) {
            UIElement want = desired[idx];
            if (idx < panel.ChildCount() && SameElement(panel.ChildAt(idx), want)) {
                continue;
            }
            int curPos = FindChildIndexInPanel(panel, want);
            if (curPos < 0) {
                panel.InsertChild(idx, want);
            } else if (!want.IsKeyboardFocusWithin) {
                panel.RemoveChild(want);
                panel.InsertChild(idx, want);
            } else {
                // Keep focused subtree mounted in place; shift preceding non-focused sibling past it
                while (idx < panel.ChildCount() && !SameElement(panel.ChildAt(idx), want)) {
                    UIElement displace = panel.ChildAt(idx);
                    if (displace.IsKeyboardFocusWithin) { break; }
                    panel.RemoveChild(displace);
                    int wantPos = FindChildIndexInPanel(panel, want);
                    panel.InsertChild(wantPos + 1, displace);
                }
            }
        }
    }

    private void RecountVisibleRows() {
        int cnt = 0;
        for (int i = 0; i < _orderedRowKeys.Length; i += 1) {
            string rk = _orderedRowKeys[i];
            if (_rowsByKey.ContainsKey(rk)) {
                PropertyGridRowEntry re = _rowsByKey[rk];
                if (_cardsByKey.ContainsKey(re.CardKey) && _cardsByKey[re.CardKey].IsExpanded) {
                    cnt += 1;
                }
            }
        }
        _visibleRowCount = cnt;
    }

    private void ReconcileRows() {
        if (_rowsPanel == null) { return; }
        _structureReconcileCount += 1;

        var nextCardOrder = new string[0];
        var cardCategoryByKey = new Dictionary<string, string>();
        var cardCanRemoveByKey = new Dictionary<string, bool>();
        var cardRowLists = new Dictionary<string, PropertyGridElementList>();
        var nextRowsByKey = new Dictionary<string, PropertyGridRowEntry>();
        var nextRowOrder = new string[0];
        var dupCount = new Dictionary<string, int>();

        for (int i = 0; i < _items.Length; i += 1) {
            InspectorPropertyItem item = _items[i];
            if (!MatchesFilter(item)) { continue; }

            string cardKey = ResolveCardKey(item);
            string cardCat = (item.Category != null && item.Category.Length > 0) ? item.Category : cardKey;
            if (!cardCategoryByKey.ContainsKey(cardKey)) {
                cardCategoryByKey[cardKey] = cardCat;
                cardCanRemoveByKey[cardKey] = item.CanRemoveCard;
                cardRowLists[cardKey] = new PropertyGridElementList();
                nextCardOrder.Push(cardKey);
            } else if (item.CanRemoveCard) {
                cardCanRemoveByKey[cardKey] = true;
            }

            string baseKey = MakeBaseRowKey(item);
            int seen = dupCount.ContainsKey(baseKey) ? dupCount[baseKey] : 0;
            dupCount[baseKey] = seen + 1;
            string rowKey = seen == 0 ? baseKey : (baseKey + "#dup" + EditorMath.IntToStr(seen));

            PropertyGridRowEntry entry = null;
            if (_rowsByKey.ContainsKey(rowKey)) {
                entry = _rowsByKey[rowKey];
                entry.CardKey = cardKey;
            } else {
                entry = CreateRowEntry(rowKey, cardKey, item);
            }
            UpdateRowFromItem(entry, item);

            nextRowsByKey[rowKey] = entry;
            nextRowOrder.Push(rowKey);
            cardRowLists[cardKey].Items.Push(entry.WrapperPanel);
        }

        // Remove cards no longer visible
        var nextCardsByKey = new Dictionary<string, PropertyGridCardEntry>();
        var desiredCardRoots = new UIElement[0];
        for (int ci = 0; ci < nextCardOrder.Length; ci += 1) {
            string ck = nextCardOrder[ci];
            PropertyGridCardEntry card = GetOrCreateCard(ck, cardCategoryByKey[ck]);
            card.CanRemove = cardCanRemoveByKey[ck];
            Visibility remVis = card.CanRemove ? Visibility.Visible : Visibility.Collapsed;
            if (card.RemoveBtn != null) {
                card.RemoveBtn.Visibility = remVis;
            }
            if (card.RemoveMenuSep != null) {
                card.RemoveMenuSep.Visibility = remVis;
            }
            if (card.RemoveMenuItem != null) {
                card.RemoveMenuItem.Visibility = remVis;
            }
            ReconcilePanelChildren(card.BodyPanel, cardRowLists[ck].Items);
            nextCardsByKey[ck] = card;
            desiredCardRoots.Push(card.CardRoot);
        }

        ReconcilePanelChildren(_rowsPanel, desiredCardRoots);

        _rowsByKey = nextRowsByKey;
        _cardsByKey = nextCardsByKey;
        _orderedRowKeys = nextRowOrder;
        RecountVisibleRows();
    }
}
